#include "BackgroundWorkers.h"
#include "RefreshEngine.h"
#include "Commerce.h"
#include "CommercePriceCore.h"
#include "HttpClient.h"
#include "SkinCache.h"
#include "CommerceCache.h"
#include "SkinventoryStartupProjection.h"
#include "ReferenceStartupProjection.h"
#include "CommerceMappingCore.h"
#include "MarketStore.h"
#include "PublicCatalog.h"
#include "SkinDataCache.h"

#include <nlohmann/json.hpp>
#include <thread>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <filesystem>
#include <chrono>
#include <unordered_set>
#include <stdexcept>

using json = nlohmann::json;

namespace Skinventory {

    static int64_t NowUnix() {
        return std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
    }
    namespace {
    constexpr const char* PriceDataset="commerce_item_prices";
    // All price observations share the existing Commerce state mutex. Skin
    // projections derive only from complete exact-item coverage.
    std::unordered_map<uint32_t,PriceInfo> itemPrices;
    AlterEgo::Market::Store market;
    std::string priceStatus;
    PriceRefreshProgress priceProgress;
    std::unordered_map<uint32_t,PriceInfo> FetchItemBatch(const std::vector<uint32_t>& ids,HttpResponse& response){
        if(ids.empty())return {};
        std::string query;
        for(auto id:ids){if(!query.empty())query+=",";query+=std::to_string(id);}
        const auto stamp=NowUnix();
        response=HttpClient::GetEx("https://api.guildwars2.com/v2/commerce/prices?ids="+query);
        AlterEgo::Background::Checkpoint();
        if(response.Neutral())return {};
        return ParseCommercePrices(response.status_code,response.body,ids,stamp);
    }
    }

    std::string Commerce::s_data_dir;
    std::mutex Commerce::s_mutex;
    std::mutex Commerce::s_publication_mutex;
    std::unordered_map<uint32_t, std::vector<uint32_t>> Commerce::s_skin_to_item;
    std::unordered_map<uint32_t, std::string> Commerce::s_item_names;
    std::atomic<uint64_t> Commerce::s_price_generation{0};
    std::atomic<uint64_t> Commerce::s_mapping_generation{0};
    std::unordered_map<uint32_t, int> Commerce::s_vendor_prices;
    std::atomic<unsigned> Commerce::s_fetching{0};
    std::string Commerce::s_fetch_status;
    std::atomic<bool> Commerce::s_item_map_ready{false};
    std::atomic<bool> Commerce::s_item_map_building{false};

    std::string FormatCoins(int copper) {
        if (copper <= 0) return "0c";

        int gold = copper / 10000;
        int silver = (copper % 10000) / 100;
        int cop = copper % 100;

        std::string result;
        if (gold > 0) result += std::to_string(gold) + "g ";
        if (silver > 0 || gold > 0) result += std::to_string(silver) + "s ";
        result += std::to_string(cop) + "c";
        return result;
    }

    void Commerce::SetDataDirectory(const std::string& dir) {
        s_data_dir = dir;
    }

    ItemPriceStatus Commerce::GetItemPriceStatus(uint32_t id){
        ItemPriceStatus s;
        {std::lock_guard<std::mutex> lock(s_mutex);auto it=itemPrices.find(id);if(it!=itemPrices.end())s.price=it->second;s.failed=priceProgress.failedIds.count(id)>0;}
        const auto claim=AlterEgo::RefreshEngine::InspectId(PriceDataset,id);
        s.pending=claim.pending;if(claim.retrySeconds)s.retry_at=NowUnix()+claim.retrySeconds;
        s.failed|=claim.retrySeconds>0; // restored/active owner cooldown is actual failure evidence
        return s;
    }
    void Commerce::RequestItemPrices(const std::vector<uint32_t>& ids,bool manual){
        RequestPrices(ids,manual);
    }
    void Commerce::RequestPrices(const std::vector<uint32_t>& ids,bool manual){
        using namespace AlterEgo;
        if(!AutoRefreshPolicy::AllowRequest(manual,AutoRefreshPolicy::Dataset::TradingPrices)||s_data_dir.empty())return;
        std::vector<uint32_t> due;
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            due=SelectPriceRequests(ids,itemPrices,manual,NowUnix(),PriceTTL);
        }
        if(due.empty())return;
        auto claim=RefreshEngine::ClaimIds(PriceDataset,due,manual);
        if(claim->ids.empty())return;
        // Allocate before publishing busy ownership so an allocation failure
        // cannot leave the activity count stuck.
        auto started=std::make_shared<std::atomic<bool>>(false);
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            priceProgress.Begin(static_cast<unsigned>(claim->ids.size()),s_fetching++==0);
            priceStatus="Fetching prices "+std::to_string(priceProgress.done)+"/"+std::to_string(priceProgress.total);
        }
        auto finish=[](bool failed){
            std::lock_guard<std::mutex> lock(s_mutex);
            const bool last=--s_fetching==0;
            priceProgress.Finish(failed,last);
            if(last){
                priceStatus=priceProgress.retainedFailure?"Some prices could not be retrieved; previous prices retained.":"";
            }
        };
        // The callback also runs on launch rejection; only a started,
        // non-cancelled job can report an unexpected worker failure.
        Background::Workers().Launch([claim,manual,finish,started]{
            *started=true;
            ApiActivity::ReasonScope reason(manual?ApiActivity::Reason::Manual:ApiActivity::Reason::Visible);
            for(size_t i=0;i<claim->ids.size();i+=RefreshEngine::PublicBulkIdLimit){
                Background::Checkpoint();
                if(!AutoRefreshPolicy::AllowRequest(manual,AutoRefreshPolicy::Dataset::TradingPrices))break;
                const auto end=std::min(i+RefreshEngine::PublicBulkIdLimit,claim->ids.size());
                std::vector<uint32_t> batch(claim->ids.begin()+i,claim->ids.begin()+end),needed;
                // Recheck after acquiring ownership to close the read/claim race.
                {std::lock_guard<std::mutex> lock(s_mutex);
                    needed=SelectPriceRequests(batch,itemPrices,manual,NowUnix(),PriceTTL);
                }
                HttpResponse response;auto rows=FetchItemBatch(needed,response);
                Background::Checkpoint();
                const bool saved=rows.empty()||market.Write(rows);
                PriceBatchOutcome outcome;
                {
                    std::lock_guard<std::mutex> lock(s_mutex);
                    outcome=ApplyPriceBatch(batch,needed,response,rows,saved,itemPrices,priceProgress);
                    if(!outcome.published.empty())++s_price_generation;
                    priceStatus="Fetching prices "+std::to_string(priceProgress.done)+"/"+std::to_string(priceProgress.total);
                }
                outcome.Release(*claim,response);
                if(!outcome.neutral.empty())break;
                Background::Checkpoint(); // Central transport owns request pacing.
            }
            finish(false);
        },[finish,started]{finish(started->load()&&!Background::Workers().Stopping());});
    }

    std::optional<PriceInfo> Commerce::GetPrice(uint32_t skin_id,bool) {
        std::lock_guard<std::mutex> lock(s_mutex);
        const auto mapping=s_skin_to_item.find(skin_id);
        if(mapping==s_skin_to_item.end()||mapping->second.empty())
            return s_item_map_ready?std::optional<PriceInfo>(PriceInfo{}):std::nullopt;
        return SelectSkinPrice(mapping->second,itemPrices);
    }

    int Commerce::GetVendorPrice(uint32_t skin_id) {
        std::lock_guard<std::mutex> lock(s_mutex);
        auto it = s_vendor_prices.find(skin_id);
        if (it != s_vendor_prices.end()) return it->second;
        return 0;
    }

    bool Commerce::IsFetching() {
        return s_fetching;
    }

    ItemMapStatus Commerce::GetItemMapStatus(bool includeDetail) {
        const auto catalog=AlterEgo::PublicCatalog::Get();
        const auto retry=AlterEgo::PublicCatalog::MissingCatalogRetrySeconds(AlterEgo::PublicCatalog::ItemMapAttempt(*catalog),AlterEgo::PublicCatalog::Now());
        std::lock_guard<std::mutex> lock(s_mutex);
        const bool failed=!catalog->itemFailures.empty();
        const auto retryAt=retry>0?NowUnix()+retry:0;
        if(s_item_map_building)return {ItemMapState::Building,includeDetail?(s_fetch_status.empty()?"Building item map...":s_fetch_status):std::string{},s_item_map_ready.load(),failed,retryAt};
        if(!includeDetail)return {s_item_map_ready?ItemMapState::Ready:retry>0?ItemMapState::Waiting:ItemMapState::Missing,{},s_item_map_ready.load(),failed,retryAt};
        std::string prior;
        for(const auto& [dataset,failure]:catalog->itemFailures){
            if(!prior.empty())prior+="; ";
            prior+=(dataset=="public_upgrades"?"Upgrades: ":"Discovery: ")+AlterEgo::PublicCatalog::DescribeItemCatalogFailure(failure);
        }
        const auto detail=s_fetch_status.empty()?(prior.empty()?(s_item_map_ready?"Item map available":"Item map not available"):prior):s_fetch_status;
        if(s_item_map_ready)return {ItemMapState::Ready,detail+(prior.empty()||detail==prior?"":"; "+prior),true,failed,retryAt};
        if(retry>0)return {ItemMapState::Waiting,detail+"; automatic retry in "+std::to_string((retry+59)/60)+"m. Click Refresh to retry now.",false,failed,retryAt};
        return {ItemMapState::Missing,detail+"; click Refresh to build.",false,failed,0};
    }
    std::string Commerce::GetFetchStatus() {return GetItemMapStatus().detail;}

    std::string Commerce::GetPriceFetchStatus(){
        std::lock_guard<std::mutex> lock(s_mutex);
        return priceStatus;
    }

    std::pair<unsigned,unsigned> Commerce::PriceProgressCounts(){
        std::lock_guard<std::mutex> lock(s_mutex);
        return {priceProgress.done,priceProgress.total};
    }

    AlterEgo::RefreshStatus::Aggregate Commerce::InspectPriceActivity(const std::vector<uint32_t>& item_ids,int64_t now){
        namespace R=AlterEgo::RefreshStatus;
        const auto claims=AlterEgo::RefreshEngine::InspectIds(PriceDataset,item_ids);
        const bool automatic=AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::TradingPrices);
        R::Aggregate result;
        std::lock_guard<std::mutex> lock(s_mutex);
        for(size_t i=0;i<item_ids.size();++i){
            const auto id=item_ids[i];const auto p=itemPrices.find(id);
            result.Add(R::IdScope(p==itemPrices.end()?0:p->second.fetched_at_unix,now,PriceTTL,automatic,
                claims[i].pending,priceProgress.failedIds.count(id)>0,claims[i].retrySeconds,"Price retrieval failed"),now);
        }
        return result;
    }

    bool Commerce::IsItemMapReady() {
        return s_item_map_ready;
    }

    uint32_t Commerce::GetItemIdForSkin(uint32_t skin_id) {
        const auto price = GetPrice(skin_id);
        return price && price->tradeable ? price->item_id : 0;
    }
    std::unordered_map<uint32_t,std::vector<uint32_t>> Commerce::UniqueSkinCandidates(){
        std::lock_guard<std::mutex> lock(s_mutex);
        std::unordered_map<uint32_t,unsigned> uses;
        for(const auto& [skin,items]:s_skin_to_item)for(auto item:items)++uses[item];
        std::unordered_map<uint32_t,std::vector<uint32_t>> out;
        for(const auto& [skin,items]:s_skin_to_item)for(auto item:items)if(uses[item]==1)out[skin].push_back(item);
        return out;
    }
    std::string Commerce::GetItemName(uint32_t item_id) {
        // Full item metadata is authoritative, even with an explicit blank.
        // Cache-only lookup; release the item mutex before Commerce state.
        if(auto info=AlterEgo::GW2API::GetItemInfo(item_id))return info->name;
        std::lock_guard<std::mutex> lock(s_mutex);
        const auto it=s_item_names.find(item_id);
        return it==s_item_names.end()?std::string():it->second;
    }
    uint64_t Commerce::GetPriceGeneration() { return s_price_generation.load(); }

    uint64_t Commerce::GetMappingGeneration(){return s_mapping_generation.load();}
    void Commerce::FetchPriceForSkin(uint32_t skin_id,bool manual) {
        FetchPricesForSkins({skin_id},manual);
    }
    SkinPriceStatus Commerce::InspectSkinPrice(uint32_t skin_id,bool includeDetail){
        SkinPriceStatus out;
        const auto map=GetItemMapStatus(includeDetail);
        if(!map.available){if(includeDetail)out.detail=map.detail;return out;}
        std::vector<uint32_t> candidates;
        {std::lock_guard<std::mutex> lock(s_mutex);const auto it=s_skin_to_item.find(skin_id);if(it!=s_skin_to_item.end())candidates=it->second;}
        const auto verified=GetPrice(skin_id,true);
        out.price=verified;out.mapped=!candidates.empty();
        if(!out.mapped){if(includeDetail)out.detail="No known Trading Post item";return out;}
        const auto now=NowUnix();
        out.coverage=ClassifySkinQuote(verified,now,PriceTTL);
        for(auto id:candidates){const auto s=GetItemPriceStatus(id);out.pending|=s.pending;out.failed|=s.failed;out.retry_at=std::max(out.retry_at,s.retry_at);}
        if(includeDetail){
            out.detail=DescribePriceStatus(verified,out.pending,out.retry_at,now,PriceTTL);
            if(!out.pending&&out.retry_at<=now&&out.price&&out.price->fetched_at_unix>0){
                if(!out.price->tradeable)out.detail="No tradeable listing; "+out.detail;
                else if(const auto listing=ProjectMarketListing(*out.price,out.price->item_id,now,PriceTTL);listing&&!listing->buyFromTP)
                    out.detail="No sell listings; "+out.detail;
            }
        }
        return out;
    }

    // Caller owns publication mutex; no DB or network operations under s_mutex.
    void Commerce::AdoptMapping(CommerceCandidates skins,std::unordered_map<uint32_t,std::string> names,std::unordered_map<uint32_t,int> vendors) {
        std::lock_guard<std::mutex> lock(s_mutex);
        StartupProjection::PublishMapping({std::move(skins),std::move(names),std::move(vendors)},
            s_skin_to_item,s_item_names,s_vendor_prices,s_price_generation,s_mapping_generation);
    }

    std::vector<uint32_t> Commerce::MappedPriceIds(const std::vector<uint32_t>& skin_ids) {
        std::vector<uint32_t> ids;
        if(!s_item_map_ready)return ids;
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            for(auto skin:skin_ids){auto it=s_skin_to_item.find(skin);if(it!=s_skin_to_item.end())ids.insert(ids.end(),it->second.begin(),it->second.end());}
        }
        std::sort(ids.begin(),ids.end());ids.erase(std::unique(ids.begin(),ids.end()),ids.end());
        return ids;
    }

    void Commerce::FetchPricesForSkins(const std::vector<uint32_t>& skin_ids,bool manual) {
        // Selection and Shopping are lazy automatic demand, not permission
        // to bypass the saved preference. Explicit Refresh remains manual.
        if(!s_item_map_ready)return;
        RequestPrices(MappedPriceIds(skin_ids),manual);
    }

    bool Commerce::LoadPriceCache() {
        std::lock_guard<std::mutex> publication(s_publication_mutex);
        AlterEgo::Market::Prices rows;
        const bool ok=!s_data_dir.empty()&&market.Open(s_data_dir,rows);
        std::lock_guard<std::mutex> lock(s_mutex);
        itemPrices=std::move(rows);++s_price_generation;return ok;
    }
    bool Commerce::Shutdown(){
        const bool ok=market.Close();
        std::lock_guard<std::mutex> lock(s_mutex);
        itemPrices.clear();s_skin_to_item.clear();s_item_names.clear();s_vendor_prices.clear();
        priceProgress={};priceStatus.clear();
        s_item_map_ready=false;++s_price_generation;++s_mapping_generation;
        return ok;
    }

    // Versioned derived cache: legacy one-item/rarity maps must be rebuilt.
    bool Commerce::SaveItemMap() {
        std::lock_guard<std::mutex> publication(s_publication_mutex);
        if(s_data_dir.empty()) return false;
        json skins=json::object(), names=json::object(), vendors=json::object();
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            for(const auto& kv:s_skin_to_item) skins[std::to_string(kv.first)]=kv.second;
            for(const auto& kv:s_item_names) names[std::to_string(kv.first)]=kv.second;
            for(const auto& kv:s_vendor_prices) vendors[std::to_string(kv.first)]=kv.second;
        }
        return AlterEgo::Cache::WriteCommerceMapping(s_data_dir,json{{"version",2},{"skins",skins},{"names",names},{"vendors",vendors}});
    }

    bool Commerce::LoadItemMap() {
        std::lock_guard<std::mutex> publication(s_publication_mutex);
        try {
            auto mapping=AlterEgo::ReferenceStartup::Load(s_data_dir,[](auto& db){
                return StartupProjection::ReadMapping(db,[]{AlterEgo::Background::Checkpoint();});
            });
            std::lock_guard<std::mutex> lock(s_mutex);
            return StartupProjection::PublishStartupMapping(std::move(mapping),s_skin_to_item,s_item_names,
                s_vendor_prices,s_price_generation,s_mapping_generation,s_item_map_ready,
                []{return AlterEgo::Background::Workers().Stopping();});
        } catch(...) { return false; }
    }

    bool Commerce::BuildItemMapAsync(bool manual) {
        using namespace AlterEgo;
        if(!AutoRefreshPolicy::AllowRequest(manual,AutoRefreshPolicy::Dataset::PublicCatalog))return false;
        std::string priorStatus;
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            if(s_item_map_ready||s_item_map_building)return false;
            const auto catalog=PublicCatalog::Get();
            if(!manual&&PublicCatalog::MissingCatalogRetrySeconds(PublicCatalog::ItemMapAttempt(*catalog),PublicCatalog::Now())>0)return false;
            priorStatus=s_fetch_status;s_item_map_building=true;s_fetch_status="Building item map...";
        }
        return Background::Workers().Launch([manual,priorStatus]{ApiActivity::ReasonScope reason(manual?ApiActivity::Reason::Manual:ApiActivity::Reason::Background);ItemMapWorker(priorStatus);},[priorStatus]{
            std::lock_guard<std::mutex> lock(s_mutex);s_fetch_status=priorStatus;s_item_map_building=false;
        });
    }

    bool Commerce::RefreshUpgradeCatalogAsync(bool manual,bool itemsOnly) {
        using namespace AlterEgo;
        if(!s_item_map_ready)return BuildItemMapAsync(manual);
        if(!AutoRefreshPolicy::AllowRequest(manual,AutoRefreshPolicy::Dataset::PublicCatalog))return false;
        auto current=PublicCatalog::Get();
        const auto now=PublicCatalog::Now();
        const bool discover=PublicCatalog::DatasetDue(*current,"public_item_discovery",now,manual&&itemsOnly);
        const bool refresh=PublicCatalog::Due(current->upgrades,current->upgradeAttempt,now,manual&&!itemsOnly,PublicCatalog::BalanceMetadataAge);
        if((!discover&&!refresh)||s_item_map_building.exchange(true))return false;
        std::string priorStatus;
        {std::lock_guard<std::mutex> lock(s_mutex);priorStatus=s_fetch_status;s_fetch_status="Refreshing public item catalogs...";}
        return Background::Workers().Launch([discover,refresh,manual,priorStatus]{
            ApiActivity::ReasonScope reason(manual?ApiActivity::Reason::Manual:ApiActivity::Reason::Background);
            const auto current=PublicCatalog::Get();
            // A mixed local/seed cache may have a verified map but no full
            // upgrade discovery. The incremental plan cannot infer missing
            // upgrade IDs; reuse the existing full discovery path instead.
            if(!s_item_map_ready || current->index.empty() || !current->upgrades || current->upgradeIds.empty()){ItemMapWorker(priorStatus);return;}
            ItemMapWorker(priorStatus,true,discover,refresh);
        },[priorStatus]{std::lock_guard<std::mutex> lock(s_mutex);s_fetch_status=priorStatus;s_item_map_building=false;});
    }

    void Commerce::ItemMapWorker(const std::string& priorStatus,bool incremental,bool discover,bool refresh) {
        using namespace AlterEgo;
        const auto root=s_data_dir;
        PublicCatalog::ItemCatalogFailure diagnostic{Cache::ReferenceSnapshotTime(),PublicCatalog::ItemFailureStage::Index,{}};
        PublicCatalog::DatasetAttempt discovery(root,"public_item_discovery",discover);
        PublicCatalog::DatasetAttempt upgradesAttempt(root,"public_upgrades",refresh);
        PublicCatalog::ItemScopeCompletion discoveryResult(discover),upgradeResult(refresh);
        bool discoveryCommitted=false,upgradesCommitted=false,mappingWriteFailed=false;
        const auto publishDiagnostic=[&]{
            if(Background::Workers().Stopping()||(!discoveryCommitted&&!upgradesCommitted&&
                !(discovery.Observed()&&discoveryResult.failed)&&!(upgradesAttempt.Observed()&&upgradeResult.failed)))return;
            try{
                PublicCatalog::WithDb(root,[&](auto& db){
                    if(Background::Workers().Stopping())return;
                    Database::Transaction tx(db);
                    const auto update=[&](const char* key,const PublicCatalog::DatasetAttempt& attempt,bool committed,const PublicCatalog::ItemScopeCompletion& result){
                        if(committed){PublicCatalog::ClearItemCatalogFailure(db,key,diagnostic.attemptedUs);return;}
                        if(!attempt.Observed()||!result.failed)return;
                        auto row=diagnostic;
                        if(result.firstMissing){row.stage=PublicCatalog::ItemFailureStage::Batch;row.firstId=result.firstMissing;}
                        else if(&attempt==&discovery&&mappingWriteFailed)row.stage=PublicCatalog::ItemFailureStage::MappingWrite;
                        PublicCatalog::StoreItemCatalogFailure(db,key,row);
                    };
                    update("public_item_discovery",discovery,discoveryCommitted,discoveryResult);
                    update("public_upgrades",upgradesAttempt,upgradesCommitted,upgradeResult);
                    tx.Commit();PublicCatalog::Publish(db);
                });
            }catch(...){}
        };
        try {
            const auto old=PublicCatalog::Get();
            const auto index=discover?PublicCatalog::Index(PublicCatalog::Fetch("/v2/items",&discovery)):old->index;
            if(index.empty()||(!old->index.empty()&&index.size()<old->index.size()*9/10))
                throw std::runtime_error("Incomplete item index");
            const auto planned=incremental?PublicCatalog::PlanItems(index,old->index,old->upgradeIds,discover,refresh):index;
            std::vector<uint32_t> ids(planned.begin(),planned.end());
            json upgrades=json::array(),observations=json::array();
            Cache::ItemRequestStamps itemStamps,nameStamps;
            const size_t BATCH_SIZE=RefreshEngine::PublicBulkIdLimit,total=ids.size();
            const auto started=std::chrono::steady_clock::now();
            std::unordered_map<uint32_t,std::vector<uint32_t>> skin_map;
            std::unordered_map<uint32_t,std::string> item_names;
            std::unordered_map<uint32_t,int> vendor_map;
            if(incremental&&discover){
                std::lock_guard<std::mutex> lock(s_mutex);
                skin_map=s_skin_to_item;item_names=s_item_names;vendor_map=s_vendor_prices;
            }
            std::unordered_set<uint32_t> tradeable;
            const bool newItems=discover&&(!incremental||std::any_of(ids.begin(),ids.end(),[&](uint32_t id){return !old->index.count(id);}));
            if(newItems){
                diagnostic.stage=PublicCatalog::ItemFailureStage::MarketIndex;
                const auto market=PublicCatalog::Index(PublicCatalog::Fetch("/v2/commerce/prices",&discovery));
                tradeable.insert(market.begin(),market.end());
            }

            const auto scopes=[&](uint32_t id){return PublicCatalog::ItemScopes(id,old->index,old->upgradeIds,discover,refresh,incremental);};
            for (size_t i = 0; i < total; i += BATCH_SIZE) {
                if(PublicCatalog::RetrievalPaused())throw Background::Cancelled{};
                size_t end = std::min(i + BATCH_SIZE, total);
                {
                    std::lock_guard<std::mutex> lock(s_mutex);
                    const auto elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count();
                    const auto rate=elapsed>=1.0?static_cast<size_t>(i/elapsed):0;
                    s_fetch_status="Building item map "+std::to_string(i*100/total)+"% ("+std::to_string(i)+"/"+std::to_string(total)+" items; "+std::to_string(skin_map.size())+" skins; "+std::to_string(rate)+" items/s)";
                }

                // Full raw observations preserve cultural/vendor and skin
                // mapping fields that are not part of the tooltip projection.
                const std::vector<uint32_t> requested(ids.begin()+i,ids.begin()+end);
                diagnostic.stage=PublicCatalog::ItemFailureStage::Batch;diagnostic.firstId=ids[i];
                Cache::ItemRequestStamps batchStamps,batchAttempts;
                json batch=json::array();
                try{batch=GW2API::AcquireCatalogItemBatch(requested,incremental,batchStamps,&batchAttempts);}
                catch(const Background::Cancelled&){throw;}
                catch(const std::exception&){/* retain any original broker attempt evidence */}
                for(const auto& [id,stamp]:batchAttempts){
                    const auto membership=scopes(id);
                    if(membership.discovery)discovery.ObserveAt(stamp/1000000);
                    if(membership.upgrade)upgradesAttempt.ObserveAt(stamp/1000000);
                }
                for(auto id:requested){
                    const bool qualified=batchStamps.count(id)&&!batch.empty(),entered=batchAttempts.count(id)!=0;
                    const auto membership=scopes(id);
                    if(membership.discovery)discoveryResult.Observe(id,qualified,entered);
                    if(membership.upgrade)upgradeResult.Observe(id,qualified,entered);
                }
                diagnostic.stage=PublicCatalog::ItemFailureStage::Projection;
                try {
                    for (const auto& item : batch) {
                        const uint32_t item_id=item.value("id",uint32_t(0));
                        if(!item_id) continue;
                        if(incremental){observations.push_back(item);itemStamps.emplace(item_id,batchStamps.at(item_id));}
                        else if(!PublicCatalog::Kind(item).empty()){upgrades.push_back(item);itemStamps.emplace(item_id,batchStamps.at(item_id));}
                        if(incremental&&(!discover||old->index.count(item_id)))continue;
                        CommerceMapping::Observe(item,tradeable,skin_map,item_names,vendor_map);
                        if(item_names.count(item_id))nameStamps.emplace(item_id,batchStamps.at(item_id));
                    }
                } catch (...) {
                    throw;
                }

                // The shared ArenaNet admission gate already paces every HTTP request.
                Background::Checkpoint();
            }

            // Full bootstrap still requires the complete index and all item
            // observations. Incremental scopes qualify independently.
            if(!incremental&&(!discoveryResult.complete||!upgradeResult.complete)){
                diagnostic.stage=PublicCatalog::ItemFailureStage::Batch;
                throw std::runtime_error("Partial item acquisition; retained independent observations");
            }
            // Step 3: Store. A price worker cannot commit against an obsolete mapping.
            std::lock_guard<std::mutex> publication(s_publication_mutex);
            AlterEgo::Background::Checkpoint();
            // Persist derived mappings before marking the ID check complete.
            // Repeating a failed discovery is idempotent.
            diagnostic.firstId.reset();
            if(newItems&&discoveryResult.complete){
                diagnostic.stage=PublicCatalog::ItemFailureStage::MappingWrite;
                try{
                if(skin_map.empty())throw std::runtime_error("Empty item-to-skin map");
                json canonicalNames;
                if(!Cache::WriteCommerceMapping(root,CommerceMapping::Encode(skin_map,item_names,vendor_map),&nameStamps,&canonicalNames))
                    throw std::runtime_error("Item mapping persistence failed");
                item_names.clear();
                for(const auto& [id,name]:canonicalNames.items())item_names.emplace(static_cast<uint32_t>(std::stoul(id)),name.get<std::string>());
                AdoptMapping(std::move(skin_map),std::move(item_names),std::move(vendor_map));
                s_item_map_ready=true;
                }catch(const Background::Cancelled&){throw;}
                catch(...){
                    discoveryResult.complete=false;discoveryResult.failed=true;mappingWriteFailed=true;
                    if(!incremental)throw;
                }
            }
            // A failed discovery may not lend an uncommitted new index to
            // an upgrade-only commit; require its original exact upgrade plan.
            if(incremental&&!discoveryResult.complete&&upgradeResult.complete){
                for(auto id:old->upgradeIds)if(old->index.count(id)&&!itemStamps.count(id)){
                    upgradeResult.complete=false;break;
                }
            }
            diagnostic.stage=PublicCatalog::ItemFailureStage::CatalogWrite;
            if(incremental){
                if(discoveryResult.complete||upgradeResult.complete){
                    const auto& qualifiedIndex=discoveryResult.complete?index:old->index;
                    const auto wanted=PublicCatalog::PlanItems(qualifiedIndex,old->index,old->upgradeIds,discoveryResult.complete,upgradeResult.complete);
                    json qualified=json::array();
                    for(auto& row:observations)if(wanted.count(PublicCatalog::ItemIdentity(row)))qualified.push_back(std::move(row));
                    PublicCatalog::CommitIncrementalItems(root,qualifiedIndex,qualified,discoveryResult.complete,upgradeResult.complete,itemStamps);
                    discoveryCommitted=discoveryResult.complete;upgradesCommitted=upgradeResult.complete;
                }
            }else{
                PublicCatalog::CommitUpgrades(root,index,upgrades,itemStamps);
                discoveryCommitted=upgradesCommitted=true;
            }
            discovery.Finish();upgradesAttempt.Finish();
            const bool allComplete=(!discover||discoveryCommitted)&&(!refresh||upgradesCommitted);
            publishDiagnostic();
            {
                std::lock_guard<std::mutex> lock(s_mutex);
                s_fetch_status=allComplete?"Public item catalogs up to date":(discoveryResult.failed||upgradeResult.failed?"Partial item acquisition; cached coverage retained":priorStatus);
            }
            if(allComplete)s_item_map_ready = true;
            s_item_map_building = false;

        } catch (const PublicCatalog::DatasetDeferred&) {
            discoveryResult.failed|=discovery.Failed();upgradeResult.failed|=upgradesAttempt.Failed();
            discovery.Finish();upgradesAttempt.Finish();publishDiagnostic();
            std::lock_guard<std::mutex> lock(s_mutex);
            s_fetch_status=discoveryResult.failed||upgradeResult.failed?"Partial item acquisition; cached coverage retained":priorStatus;
            s_item_map_building=false;
        } catch (const Background::Cancelled&) {
            discoveryResult.failed|=discovery.Failed();upgradeResult.failed|=upgradesAttempt.Failed();
            discovery.Finish();upgradesAttempt.Finish();publishDiagnostic();
            std::lock_guard<std::mutex> lock(s_mutex);
            s_fetch_status=discoveryResult.failed||upgradeResult.failed?"Partial item acquisition; cached coverage retained":priorStatus;
            s_item_map_building=false;
        } catch (const std::exception& e) {
            if(diagnostic.stage!=PublicCatalog::ItemFailureStage::Batch){
                discoveryResult.failed|=discovery.Failed()||(discovery.Observed()&&!discovery.NeutralExit());
                if(diagnostic.stage!=PublicCatalog::ItemFailureStage::Index&&diagnostic.stage!=PublicCatalog::ItemFailureStage::MarketIndex&&diagnostic.stage!=PublicCatalog::ItemFailureStage::MappingWrite)
                    upgradeResult.failed|=upgradesAttempt.Failed()||(upgradesAttempt.Observed()&&!upgradesAttempt.NeutralExit());
            }
            discovery.Finish();upgradesAttempt.Finish();publishDiagnostic();
            std::lock_guard<std::mutex> lock(s_mutex);
            if(diagnostic.stage==PublicCatalog::ItemFailureStage::Batch&&!discoveryResult.failed&&!upgradeResult.failed)s_fetch_status=priorStatus;
            else s_fetch_status=std::string("Item catalog failed: ")+e.what()+(s_item_map_ready?"; cached mapping retained":"; no mapping available");
            s_item_map_building=false;
        } catch (...) {
            discoveryResult.failed|=discovery.Failed()||(discovery.Observed()&&!discovery.NeutralExit());
            upgradeResult.failed|=upgradesAttempt.Failed()||(upgradesAttempt.Observed()&&!upgradesAttempt.NeutralExit());
            discovery.Finish();upgradesAttempt.Finish();publishDiagnostic();
            std::lock_guard<std::mutex> lock(s_mutex);s_fetch_status="Item catalog failed: unknown error";s_item_map_building=false;
        }
    }

}
