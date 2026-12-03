#include "WeaponSkillRuntime.h"
#include "GW2API.h"
#include "ArenaNetTransport.h"
#include "ApiActivity.h"
#include "NativeInventoryCore.h"
#include "GW2APIMetadataState.h"
#include "HttpSafety.h"
#include "UntrustedInput.h"
#include "BackgroundWorkers.h"
#include "SkinDataCache.h"
#include "SkinCache.h"
#include "ReferenceMetadataCache.h"
#include "ReferenceObservation.h"
#include "ItemMetadataCache.h"
#include "ItemMetadataOwner.h"
#include "PublicCatalog.h"
#include "AutoRefreshPolicy.h"
#include "RefreshEngine.h"
#include "HttpClient.h"
#include "SkillEditCore.h"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <climits>
#include <fstream>
#include <sstream>
#include <thread>
#include <memory>
#include <set>
#include <unordered_set>
#include <atomic>
#include <filesystem>

using json = nlohmann::json;

namespace AlterEgo {
    using namespace GW2APIMetadataState;
    // Increment under s_mutex at both specialization publication paths.
    static std::atomic<uint64_t> specializationNameRevision{1};
    uint64_t GW2API::GetSpecializationNameRevision(){return specializationNameRevision.load();}

    template<class Iterator>
    static json ReferenceBatch(Cache::ReferenceDataset dataset,const std::string& response,Iterator first,Iterator last){
        auto raw=Untrusted::Parse(response,Untrusted::PublicApi);
        const std::set<uint32_t> expected(first,last);
        return PublicSource::Normalize("reference",&expected,raw,[](const json& id){return Cache::ReferenceId(id);},
            [&](const json& row){return ReferenceObservation(dataset,row);}).rows;
    }

    // =========================================================================
    // Cache accessors
    // =========================================================================

    std::shared_ptr<const ItemInfo> GW2API::GetItemInfo(uint32_t item_id) {
        std::lock_guard<std::mutex> lock(s_mutex);
        auto it = s_item_cache.find(item_id);
        return (it != s_item_cache.end()) ? it->second : nullptr;
    }

    uint32_t GW2API::FindItemIdByName(const std::string& name) {
        if (name.empty()) return 0;
        std::lock_guard<std::mutex> lock(s_mutex);
        // The validated catalog wins over legacy seed aliases. If duplicate
        // public names exist, keep a known exact alias only if it is a candidate.
        const auto catalog=PublicCatalog::Get();
        uint32_t match=0;bool ambiguous=false;
        const auto alias=s_item_name_id_cache.find(name);
        for(const auto& e:catalog->entries)if(e.name==name) {
            if(alias!=s_item_name_id_cache.end()&&alias->second==e.item_id)return e.item_id;
            if(match&&match!=e.item_id)ambiguous=true;
            match=e.item_id;
        }
        if(match)return ambiguous?0:match;
        // Check full item cache first
        for (const auto& [id, row] : s_item_cache) {
                const auto& info=*row;
            if (info.name == name) return id;
        }
        // Fallback to persistent name→ID cache
        auto it = s_item_name_id_cache.find(name);
        if (it != s_item_name_id_cache.end()) return it->second;
        return 0;
    }

    std::vector<std::pair<std::string, uint32_t>> GW2API::SearchKnownInfusions(
        const std::string& query, size_t maxResults, bool enrichment) {
        std::vector<std::pair<std::string, uint32_t>> results;
        if (query.empty() || maxResults == 0) return results;
        auto lower = [](std::string str) {
            std::transform(str.begin(), str.end(), str.begin(),
                [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return str;
        };
        const std::string needle = lower(query);
        const auto catalog=PublicCatalog::Get();
        if(catalog->upgrades) {
            for(const auto& e:catalog->entries)if(e.kind==(enrichment?"Enrichment":"Infusion")&&
                (lower(e.name).find(needle)!=std::string::npos||std::to_string(e.item_id).find(needle)!=std::string::npos))
                results.emplace_back(e.name,e.item_id);
            if(results.size()>maxResults)results.resize(maxResults);
            return results;
        }
        std::lock_guard<std::mutex> lock(s_mutex);
        for (const auto& [name, id] : s_item_name_id_cache) {
            const std::string folded = lower(name);
            // Do not treat arbitrary item names as eligible infusions.
            if (folded.find(enrichment?"enrichment":"infusion") == std::string::npos)
                continue;
            if (folded.find(needle) != std::string::npos ||
                std::to_string(id).find(needle) != std::string::npos)
                results.emplace_back(name, id);
        }
        std::sort(results.begin(), results.end(),
            [](const auto& a, const auto& b) {
                if (a.first != b.first) return a.first < b.first;
                return a.second < b.second;
            });
        if (results.size() > maxResults) results.resize(maxResults);
        return results;
    }

    void GW2API::CacheItemNameId(const std::string& name, uint32_t id) {
        if (name.empty() || id == 0) return;
        std::lock_guard<std::mutex> lock(s_mutex);
        auto it = s_item_name_id_cache.find(name);
        if (it == s_item_name_id_cache.end() || it->second != id) {
            s_item_name_id_cache[name] = id;
            s_item_name_cache_dirty = true;
        }
    }

    bool GW2API::LoadItemNameCache() {
        auto snapshot=Cache::ReadItems(GetDataDirectory(),Cache::ItemDataset::Aliases);
        if(!snapshot)return false;
        std::lock_guard<std::mutex> lock(s_mutex);
        for(const auto& [name,id]:snapshot->items())
            s_item_name_id_cache.emplace(name,id.get<uint32_t>());
        return true;
    }

    bool GW2API::SaveItemNameCache() {
        // Serialize saves without holding the API mutex during SQL. A failed
        // write or a concurrent change must leave the dirty flag set.
        static std::mutex saveMutex;
        std::lock_guard<std::mutex> persist(saveMutex);
        std::unordered_map<std::string,uint32_t> snapshot;
        int64_t captured=0;
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            if(!s_item_name_cache_dirty)return true;
            snapshot=s_item_name_id_cache;
            captured=Cache::ReferenceSnapshotTime();
        }
        json data=json::object();
        for(const auto& [name,id]:snapshot)data[name]=id;
        if(!Cache::WriteItems(GetDataDirectory(),Cache::ItemDataset::Aliases,data,captured))
            return false;
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            if(s_item_name_id_cache==snapshot)s_item_name_cache_dirty=false;
        }
        return true;
    }

    std::shared_ptr<const SkinInfo> GW2API::GetSkinInfo(uint32_t skin_id) {
        std::lock_guard<std::mutex> lock(s_mutex);
        auto it = s_skin_cache.find(skin_id);
        return (it != s_skin_cache.end()) ? it->second : nullptr;
    }

    std::shared_ptr<const SpecializationInfo> GW2API::GetSpecInfo(uint32_t spec_id) {
        std::lock_guard<std::mutex> lock(s_mutex);
        auto it = s_spec_cache.find(spec_id);
        return (it != s_spec_cache.end()) ? it->second : nullptr;
    }

    std::shared_ptr<const TraitInfo> GW2API::GetTraitInfo(uint32_t trait_id) {
        std::lock_guard<std::mutex> lock(s_mutex);
        auto it = s_trait_cache.find(trait_id);
        return (it != s_trait_cache.end()) ? it->second : nullptr;
    }

    std::shared_ptr<const SkillInfo> GW2API::GetSkillInfo(uint32_t skill_id) {
        std::lock_guard<std::mutex> lock(s_mutex);
        auto it = s_skill_cache.find(skill_id);
        return (it != s_skill_cache.end()) ? it->second : nullptr;
    }

    std::shared_ptr<const DyeColor> GW2API::GetDyeColor(int color_id) {
        std::lock_guard<std::mutex> lock(s_mutex);
        auto it = s_dye_cache.find(color_id);
        return (it != s_dye_cache.end()) ? it->second : nullptr;
    }

    std::shared_ptr<const ItemStatInfo> GW2API::GetItemStatInfo(uint32_t stat_id) {
        std::lock_guard<std::mutex> lock(s_mutex);
        auto it = s_itemstat_cache.find(stat_id);
        return (it != s_itemstat_cache.end()) ? it->second : nullptr;
    }

    std::unordered_map<uint32_t, std::shared_ptr<const ItemStatInfo>> GW2API::GetAllItemStats() {
        std::lock_guard<std::mutex> lock(s_mutex);
        return s_itemstat_cache;
    }

    void GW2API::FetchAllItemStatsAsync(bool manual) {
        bool missing;{std::lock_guard<std::mutex> lock(s_mutex);missing=s_itemstat_cache.empty();}
        if(!PublicCatalog::BeginDataset("public_stats",manual,missing))return;
        const auto root=GetDataDirectory();
        Background::Workers().Launch([root,manual]{
            ApiActivity::ReasonScope reason(manual?ApiActivity::Reason::Manual:ApiActivity::Reason::Background);
            PublicCatalog::DatasetAttempt attempt(root,"public_stats");
            const std::string path="/v2/itemstats";
            auto index=PublicCatalog::TrySourceIndex<uint32_t>(path,PublicCatalog::Id);
            const auto requestStamp=Cache::ReferenceSnapshotTime();
            auto normalized=PublicSource::Normalize("itemstats",index?&*index:nullptr,PublicCatalog::Fetch(path+"?ids=all"),
                PublicCatalog::Id,[](const json& row){return ReferenceObservation(Cache::ReferenceDataset::ItemStats,row);});
            const bool complete=normalized.complete&&PublicCatalog::StableIndex(path,index,PublicCatalog::Id);
            auto& rows=normalized.rows;
            Background::Checkpoint();
            std::lock_guard<std::mutex> publication(Cache::ReferencePublicationMutex());
            Background::Checkpoint();auto accepted=json::array();
            PublicCatalog::WithDb(root,[&](auto& db){
                Database::Transaction tx(db);
                if(!rows.empty())accepted=Cache::StoreReferenceObservations(db,Cache::ReferenceDataset::ItemStats,rows,requestStamp);
                PublicCatalog::CatalogReadiness(db,"public_stats",requestStamp/1000000,complete);tx.Commit();PublicCatalog::Publish(db);
            });
            AdoptReferenceObservations(static_cast<int>(Cache::ReferenceDataset::ItemStats),accepted);
            attempt.Finish();
            PublicCatalog::EndDataset("public_stats",complete);
        },[]{PublicCatalog::EndDataset("public_stats",false);});
    }

    std::shared_ptr<const ProfessionInfo> GW2API::GetProfessionInfo(const std::string& profession) {
        std::lock_guard<std::mutex> lock(s_mutex);
        auto it = s_profession_cache.find(profession);
        return (it != s_profession_cache.end()) ? it->second : nullptr;
    }

    std::shared_ptr<const std::map<std::string, ProfessionWeaponData>> GW2API::GetProfessionWeapons(const std::string& profession) {
        std::lock_guard<std::mutex> lock(s_mutex);
        auto it = s_profession_weapons.find(profession);
        return (it != s_profession_weapons.end()) ? it->second : nullptr;
    }

    void GW2API::RefreshProfessionMetadataAsync(){
        for(const auto& prof:ProfessionMetadata::Names())FetchProfessionInfoAsync(prof,true);
    }
    std::string GW2API::ProfessionMetadataStatus(){
        std::lock_guard<std::mutex> lock(s_mutex);
        size_t cached=0,failed=0;
        for(const auto& prof:ProfessionMetadata::Names()){
            if(s_profession_cache.count(prof))++cached;
            const auto it=s_professionStamps.find(prof);
            if(it!=s_professionStamps.end()&&it->second.attempt>0&&
               it->second.attempt>=it->second.success&&!s_professionPending.count(prof))++failed;
        }
        std::string out=std::to_string(cached)+"/9 professions cached";
        if(!s_professionPending.empty())out+="; "+std::to_string(s_professionPending.size())+" refreshing";
        if(failed)out+="; "+std::to_string(failed)+" refresh failed";
        return out;
    }
    void GW2API::FetchProfessionInfoAsync(const std::string& profession,bool manual) {
        namespace P=ProfessionMetadata;
        if(!P::Code(profession)||!AutoRefreshPolicy::AllowRequest(manual,AutoRefreshPolicy::Dataset::PublicCatalog))return;
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            auto& stamp=s_professionStamps[profession];
            if(!P::Due(stamp,PublicCatalog::Now(),manual)||!s_professionPending.insert(profession).second)return;
        }
        const auto prof=profession;
        Background::Workers().Launch([prof,manual]{
            ApiActivity::ReasonScope reason(manual?ApiActivity::Reason::Manual:ApiActivity::Reason::Visible);
            const auto started=PublicCatalog::Now();
            bool attempted=false,committed=false;
            try{
                const auto response=HttpGet("https://api.guildwars2.com/v2/professions/"+prof+"?v="+P::Schema,&attempted);
                Background::Checkpoint();
                auto record=P::Parse(prof,Untrusted::Parse(response,Untrusted::PublicApi));
                const auto info=std::make_shared<const ProfessionInfo>(record.info);
                const auto weapons=std::make_shared<const std::map<std::string,ProfessionWeaponData>>(record.weapons);
                PublicCatalog::WithDb(GetDataDirectory(),[&](auto& db){
                    Background::Checkpoint();Database::Transaction tx(db);P::Store(db,record,started);tx.Commit();
                });
                {
                    std::lock_guard<std::mutex> lock(s_mutex);
                    s_profession_cache[prof]=info;s_profession_weapons[prof]=weapons;
                    s_palette_to_skill[prof]=std::move(record.paletteToSkill);s_skill_to_palette[prof]=std::move(record.skillToPalette);
                    if(prof=="Revenant")s_revenant_palette_pairs=std::move(record.palettes);
                    s_professionStamps[prof]={started,0};
                }
                committed=true;
                if(!info->specialization_ids.empty()&&!Background::Workers().Stopping())FetchSpecDetailsAsync(info->specialization_ids);
            }catch(const Background::Cancelled&){throw;}catch(...){}
            if(!committed&&attempted&&!Background::Workers().Stopping()){
                try{PublicCatalog::WithDb(GetDataDirectory(),[&](auto& db){
                    Background::Checkpoint();PublicCatalog::MarkAttempt(db,P::Key(prof)+"_attempt",started);
                });}catch(const Background::Cancelled&){throw;}catch(...){}
                std::lock_guard<std::mutex> lock(s_mutex);
                s_professionStamps[prof].attempt=started;
            }
            {std::lock_guard<std::mutex> lock(s_mutex);s_professionPending.erase(prof);}
        },[prof]{std::lock_guard<std::mutex> lock(s_mutex);s_professionPending.erase(prof);});
    }

    // =========================================================================
    // Public endpoint fetching (direct HTTP, no auth needed)
    // =========================================================================

    std::string GW2API::HttpGet(const std::string& url,bool* attempted) {
        auto response=Skinventory::HttpClient::GetEx(url);if(attempted)*attempted=response.attempted;
        return PublicSource::ResponseStatusForRequest(response.status_code,url)?std::move(response.body):std::string{};
    }

    // --- Batch fetch: items ---

    void GW2API::AdoptPublicItems(const nlohmann::json& rows,bool recordAliases) {
        decltype(s_item_cache) staged;
        staged.reserve(rows.size());
        for(const auto& item:rows) {
            ItemInfo info;info.id=item.at("id").get<uint32_t>();
            info.verified_at=item.value("verified_at",int64_t(0));
            info.name=item.value("name",std::string{});
            info.icon_url=item.value("icon",std::string{});
            info.rarity=item.value("rarity",std::string{});
            info.type=item.value("type",std::string{});
            info.chat_link=item.value("chat_link",std::string{});
            info.default_skin=item.value("default_skin",0u);
            info.description=StripHtmlTags(item.value("description",std::string{}));
            if(item.contains("details"))info.details=item.at("details");
            info.optional_metadata=ReferenceExtras::ProjectItem(item);
            staged[info.id]=std::make_shared<const ItemInfo>(std::move(info));
        }
        std::lock_guard<std::mutex> lock(s_mutex);
        for(auto& [id,row]:staged){
            if(recordAliases&&!row->name.empty()){s_item_name_id_cache[row->name]=id;s_item_name_cache_dirty=true;}
            s_item_cache[id]=std::move(row);
        }
    }

    // One transport/validation/publication path for direct, Inventory and
    // Commerce detail consumers. The bootstrap catalog retains only upgrades
    // plus ordinary rows explicitly requested by a simultaneous detail consumer.
    static void FetchOwnedItems(ItemMetadata::Work& job){
        const auto root=GW2API::GetDataDirectory();
        ItemMetadata::Fetch(job,
            [](const std::string& path){return ArenaNet::Get(path);},
            [&](const json& rows,int64_t stamp,json& accepted){return Cache::WriteItemObservations(root,rows,stamp,accepted);},
            [](const json& rows,bool aliases){GW2API::AdoptPublicItems(rows,aliases);},
            [&](const auto& requested,const auto& successful,int64_t stamp){
                if(!Background::Workers().Stopping())(void)Cache::PublicRetry::WriteOutcome(root,"items",requested,successful,stamp);
            });
    }
    static bool ItemDefinitionDue(uint32_t id,bool force,bool allowStale){
        if(!id)return false;
        const auto info=GW2API::GetItemInfo(id);
        return PublicCatalog::ReferenceNeedsRefresh(info?info->verified_at:0,static_cast<bool>(info),
            PublicCatalog::Now(),force,allowStale&&AutoRefreshPolicy::Enabled(AutoRefreshPolicy::Dataset::PublicCatalog));
    }
    void GW2API::FetchItemDetails(const std::vector<uint32_t>& item_ids, bool forceRefetch) {
        ApiActivity::ReasonScope reason(ApiActivity::Reason::Manual);
        // A synchronous import only waits for missing/explicitly requested details.
        // Visible asynchronous demand handles ordinary age revalidation.
        std::vector<uint32_t> due;
        for(auto id:item_ids)if(ItemDefinitionDue(id,forceRefetch,false))due.push_back(id);
        if(due.empty())return;
        auto job=ItemMetadata::Admit(due,ItemMetadata::Demand::Details,forceRefetch,
            [forceRefetch](uint32_t id){return ItemDefinitionDue(id,forceRefetch,false);});
        FetchOwnedItems(*job);(void)ItemMetadata::Await(*job);
    }
    void GW2API::EnrichInventoryItems(const std::vector<uint32_t>& ids,bool manual){
        // Recheck the durable full-detail AND binding evidence before each
        // small worker batch; prior batches/other consumers may have filled it.
        const auto missing=Cache::MissingInventoryItemMetadata(GetDataDirectory(),ids);
        auto job=ItemMetadata::Admit(missing,ItemMetadata::Demand::Inventory,manual);
        FetchOwnedItems(*job);(void)ItemMetadata::Await(*job);
    }
    nlohmann::json GW2API::AcquireCatalogItemBatch(const std::vector<uint32_t>& ids,bool incremental,
                                                   std::map<uint32_t,int64_t>& stamps){
        // Catalog cadence already governs this scan. A missing ID must not
        // silently become a completed discovery because a tooltip is cooling down.
        auto job=ItemMetadata::Admit(ids,incremental?ItemMetadata::Demand::Discovery:ItemMetadata::Demand::InitialDiscovery,true);
        FetchOwnedItems(*job);auto result=ItemMetadata::Await(*job);
        if(result.failure.empty())PublicCatalog::ValidateBatch(result.rows,std::set<uint32_t>(ids.begin(),ids.end()));
        stamps.insert(result.stamps.begin(),result.stamps.end());
        return std::move(result.rows);
    }

    void GW2API::FetchSkinDetails(RefreshEngine::IdBatch& claim) {
        const auto& skin_ids=claim.ids;
        if (skin_ids.empty()) return;

        std::vector<uint32_t> to_fetch;
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            for (uint32_t id : skin_ids) {
                // Re-fetch legacy cached armor entries missing the new weight metadata.
                // Otherwise a user updating from older Alter Ego builds could never
                // determine Light/Medium/Heavy for imported wardrobe links.
                if (id == 0) continue;
                auto found = s_skin_cache.find(id);
                if (found == s_skin_cache.end() ||
                    (found->second->type == "Armor" && found->second->weight_class.empty()))
                    to_fetch.push_back(id);
            }
        }
        if (to_fetch.empty()) return;

        std::sort(to_fetch.begin(), to_fetch.end());
        to_fetch.erase(std::unique(to_fetch.begin(), to_fetch.end()), to_fetch.end());

        const size_t BATCH_SIZE = 200;
        for (size_t i = 0; i < to_fetch.size(); i += BATCH_SIZE) {
            if (AlterEgo::Background::Workers().Stopping()) return;
            std::string ids_param;
            size_t end = std::min(i + BATCH_SIZE, to_fetch.size());
            for (size_t j = i; j < end; j++) {
                if (!ids_param.empty()) ids_param += ",";
                ids_param += std::to_string(to_fetch[j]);
            }

            std::string url = "https://api.guildwars2.com/v2/skins?ids=" + ids_param;
            const auto requestStamp=Cache::ReferenceSnapshotTime();
            bool attempted=false;
            std::string response = HttpGet(url,&attempted);
            if (Background::Workers().Stopping()) return;
            if(attempted)claim.MarkAttempted(to_fetch.begin()+i,to_fetch.begin()+end);
            if (response.empty()) continue;

            try {
                auto j=Untrusted::Parse(response,Untrusted::PublicApi);
                if(!j.is_array())continue;
                auto rows=json::array();Cache::SkinRequestStamps stamps;
                for(const auto& raw:j){
                    auto row=Cache::SkinObservation(raw);const auto id=row.at("id").get<uint32_t>();
                    if(!std::binary_search(to_fetch.begin()+i,to_fetch.begin()+end,id)||
                       !stamps.emplace(id,requestStamp).second)throw std::runtime_error("Unexpected skin response");
                    rows.push_back(std::move(row));
                }
                if(rows.empty())continue;
                std::lock_guard<std::mutex> publication(Cache::SkinPublicationMutex());
                if(Background::Workers().Stopping())return;
                auto committed=json::array();
                if(Cache::WriteSkins(GetDataDirectory(),Cache::SkinProjection::Fashion,rows,&stamps,&committed)){
                    AdoptCommittedSkins(committed);
                    Skinventory::SkinCache::AdoptCommittedSkins(committed);
                }
            }catch(...) {}

            if(!Background::Workers().WaitFor(std::chrono::milliseconds(200)))return;
        }
    }

    // --- Async wrappers ---

    void GW2API::FetchItemDetailsAsync(const std::vector<uint32_t>& item_ids, bool forceRefetch) {
        if(!AutoRefreshPolicy::AllowRequest(forceRefetch,AutoRefreshPolicy::Dataset::PublicCatalog))return;
        std::vector<uint32_t> due;
        for(auto id:item_ids)if(ItemDefinitionDue(id,forceRefetch,true))due.push_back(id);
        if(due.empty())return;
        auto job=ItemMetadata::Admit(due,ItemMetadata::Demand::Details,forceRefetch,
            [forceRefetch](uint32_t id){return ItemDefinitionDue(id,forceRefetch,true);});
        // Coalesced asynchronous consumers merge persistence demand into the
        // active observation. They do not need an additional waiting worker.
        if(job->owned.empty())return;
        Background::Workers().Launch([job,forceRefetch]{
            ApiActivity::ReasonScope reason(forceRefetch?ApiActivity::Reason::Manual:ApiActivity::Reason::Visible);
            FetchOwnedItems(*job);
        });
    }

    void GW2API::FetchSkinDetailsAsync(const std::vector<uint32_t>& skin_ids) {
        if(!AutoRefreshPolicy::Enabled(AutoRefreshPolicy::Dataset::PublicCatalog))return;
        std::vector<uint32_t> missing;
        {std::lock_guard<std::mutex> lock(s_mutex);for(auto id:skin_ids){auto it=s_skin_cache.find(id);
            if(id&&(it==s_skin_cache.end()||(it->second->type=="Armor"&&it->second->weight_class.empty())))missing.push_back(id);}}
        auto claim=RefreshEngine::ClaimIds("skins",missing);
        if(claim->ids.empty())return;
        AlterEgo::Background::Workers().Launch([claim]() { ApiActivity::ReasonScope reason(ApiActivity::Reason::Visible);FetchSkinDetails(*claim); });
    }

    // Shared age/completeness policy, used before claim and again on the worker.
    // Immutable payload and request watermark are adopted together; no render SQL.
    std::vector<uint32_t> GW2API::BalanceReferenceDemand(const std::vector<uint32_t>& ids,int dataset,bool environment){
        using D=Cache::ReferenceDataset;
        const auto now=PublicCatalog::Now();
        const bool automatic=AutoRefreshPolicy::Enabled(AutoRefreshPolicy::Dataset::PublicCatalog);
        std::vector<uint32_t> out;
        std::lock_guard<std::mutex> lock(s_mutex);
        auto collect=[&](const auto& cache,auto complete){
            for(auto id:ids)if(id){
                const auto it=cache.find(id);
                if(it==cache.end()||PublicCatalog::ReferenceNeedsRefresh(it->second->verified_at,complete(*it->second),now,false,automatic))
                    out.push_back(id);
            }
        };
        switch(static_cast<D>(dataset)){
        case D::Specializations:collect(s_spec_cache,[](const auto&){return true;});break;
        case D::Traits:collect(s_trait_cache,[](const auto&){return true;});break;
        case D::Skills:collect(s_skill_cache,[environment](const auto& s){return !environment||s.no_underwater.has_value();});break;
        default:break;
        }
        std::sort(out.begin(),out.end());out.erase(std::unique(out.begin(),out.end()),out.end());
        return out;
    }
    void GW2API::DemandSpecializationTraits(const std::vector<uint32_t>& ids){
        std::vector<uint32_t> traits;
        {std::lock_guard<std::mutex> lock(s_mutex);
            for(auto id:ids){auto it=s_spec_cache.find(id);if(it==s_spec_cache.end())continue;
                traits.insert(traits.end(),it->second->minor_traits.begin(),it->second->minor_traits.end());
                traits.insert(traits.end(),it->second->major_traits.begin(),it->second->major_traits.end());
            }
        }
        if(!traits.empty())FetchTraitDetailsAsync(traits);
    }
    void GW2API::FetchClaimedReferenceDetails(RefreshEngine::IdBatch& claim,const std::vector<uint32_t>& ids,int dataset){
        const auto kind=static_cast<Cache::ReferenceDataset>(dataset);
        constexpr size_t batchSize=RefreshEngine::PublicBulkIdLimit;
        for(size_t i=0;i<ids.size();i+=batchSize){
            Background::Checkpoint();
            const size_t end=std::min(i+batchSize,ids.size());
            std::string query;
            for(size_t j=i;j<end;++j){if(!query.empty())query+=",";query+=std::to_string(ids[j]);}
            const auto requestStamp=Cache::ReferenceSnapshotTime();
            bool attempted=false;
            const auto response=HttpGet("https://api.guildwars2.com/v2/"+claim.dataset+"?ids="+query,&attempted);
            Background::Checkpoint();
            if(attempted)claim.MarkAttempted(ids.begin()+i,ids.begin()+end);
            std::set<uint32_t> successful;
            if(!response.empty())try{
                auto rows=ReferenceBatch(kind,response,ids.begin()+i,ids.begin()+end);
                if(!rows.empty()){
                    std::lock_guard<std::mutex> publication(Cache::ReferencePublicationMutex());
                    Background::Checkpoint();
                    auto accepted=json::array();
                    if(Cache::WriteReferenceObservations(GetDataDirectory(),kind,rows,requestStamp,accepted)){
                        for(const auto& row:rows)successful.insert(Cache::ReferenceId(row.at("id")));
                        AdoptReferenceObservations(dataset,accepted,requestStamp);
                    }
                }
            }catch(const Background::Cancelled&){throw;}catch(...){}
            if(attempted&&!Background::Workers().Stopping())
                (void)Cache::PublicRetry::WriteOutcome(GetDataDirectory(),claim.dataset,
                    std::vector<uint32_t>(ids.begin()+i,ids.begin()+end),successful,requestStamp);
            if(!response.empty())Background::Pause(std::chrono::milliseconds(200));
        }
    }
    void GW2API::FetchBalanceReferenceAsync(const std::vector<uint32_t>& ids,int dataset,bool environment,bool manual){
        if(!AutoRefreshPolicy::AllowRequest(manual,AutoRefreshPolicy::Dataset::PublicCatalog))return;
        using D=Cache::ReferenceDataset;
        const auto kind=static_cast<D>(dataset);
        const char* endpoint=kind==D::Skills?"skills":kind==D::Traits?"traits":"specializations";
        auto due=manual?ids:BalanceReferenceDemand(ids,dataset,environment);
        if(due.empty())return;
        auto claim=RefreshEngine::ClaimIds(endpoint,due,manual,PublicCatalog::Retry);
        if(claim->ids.empty())return;
        Background::Workers().Launch([claim,dataset,environment,kind,manual]{
            ApiActivity::ReasonScope reason(manual?ApiActivity::Reason::Manual:ApiActivity::Reason::Visible);
            auto toFetch=manual?claim->ids:BalanceReferenceDemand(claim->ids,dataset,environment);
            FetchClaimedReferenceDetails(*claim,toFetch,dataset);
            if(kind==D::Specializations&&!Background::Workers().Stopping())DemandSpecializationTraits(claim->ids);
        });
    }
    void GW2API::RetryFailedPublicMetadataAsync(){
        Background::Workers().Launch([]{
            std::map<std::string,std::vector<uint32_t>> targets;
            try{PublicCatalog::WithDb(GetDataDirectory(),[&](auto& db){
                for(const auto& failure:Cache::PublicRetry::Read(db)){
                    auto& ids=targets[failure.dataset];
                    if(ids.size()<RefreshEngine::PublicBulkIdLimit)ids.push_back(failure.id);
                }
            });}catch(...){return;}
            Background::Checkpoint();
            using D=Cache::ReferenceDataset;
            FetchItemDetailsAsync(targets["items"],true);
            FetchBalanceReferenceAsync(targets["skills"],static_cast<int>(D::Skills),false,true);
            FetchBalanceReferenceAsync(targets["traits"],static_cast<int>(D::Traits),false,true);
            FetchBalanceReferenceAsync(targets["specializations"],static_cast<int>(D::Specializations),false,true);
        });
    }
    void GW2API::FetchSpecDetailsAsync(const std::vector<uint32_t>& ids){
        FetchBalanceReferenceAsync(ids,static_cast<int>(Cache::ReferenceDataset::Specializations));
        DemandSpecializationTraits(ids);
    }
    void GW2API::FetchTraitDetailsAsync(const std::vector<uint32_t>& ids){
        FetchBalanceReferenceAsync(ids,static_cast<int>(Cache::ReferenceDataset::Traits));
    }
    void GW2API::FetchSkillDetailsAsync(const std::vector<uint32_t>& ids,bool environment){
        FetchBalanceReferenceAsync(ids,static_cast<int>(Cache::ReferenceDataset::Skills),environment);
    }
    nlohmann::json GW2API::AcquireLegendSwapSkills(const std::vector<uint32_t>& skillIds,bool manual){
        // Read coherent durable verification + immutable skill handles. This
        // method is worker-only, never a getter or a render-path SQL query.
        struct Evidence{int64_t stamp=0;std::shared_ptr<const SkillInfo> skill;};
        using EvidenceMap=std::map<uint32_t,Evidence>;
        const auto capture=[&]{
            EvidenceMap result;
            std::lock_guard<std::mutex> publication(Cache::ReferencePublicationMutex());
            Background::Checkpoint();
            {
                std::lock_guard<std::mutex> lock(s_mutex);
                for(auto id:skillIds){
                    auto& value=result[id];
                    auto it=s_skill_cache.find(id);
                    if(it!=s_skill_cache.end()){value.skill=it->second;value.stamp=value.skill->verified_at;}
                }
            }
            return result;
        };
        const auto complete=[](const Evidence& e){return e.skill&&e.stamp>0;};
        const auto before=capture();const auto now=PublicCatalog::Now();
        std::vector<uint32_t> needed;
        for(const auto& [id,e]:before)
            if(PublicCatalog::LegendSkillNeedsRefresh(e.stamp,complete(e),now,manual))needed.push_back(id);
        auto claim=RefreshEngine::ClaimIds("skills",needed,manual,PublicCatalog::Retry);
        if(!claim->ids.empty()){
            const auto current=capture();std::vector<uint32_t> toFetch;
            for(auto id:claim->ids)
                if(!PublicCatalog::LegendSkillCovered(before.at(id).stamp,current.at(id).stamp,complete(current.at(id))))
                    toFetch.push_back(id);
            FetchClaimedReferenceDetails(*claim,toFetch,static_cast<int>(Cache::ReferenceDataset::Skills));
        }
        claim.reset();
        (void)RefreshEngine::WaitForIds("skills",needed,[]{return Background::Workers().Stopping();});
        Background::Checkpoint();
        const auto final=capture();
        auto rows=json::array();
        for(const auto& [id,e]:final){
            const bool requested=std::find(needed.begin(),needed.end(),id)!=needed.end();
            if(!PublicCatalog::LegendSkillUsable(before.at(id).stamp,e.stamp,complete(e),requested))continue;
            rows.push_back({{"id",id},{"name",e.skill->name},{"icon",e.skill->icon_url}});
        }
        return rows;
    }

    void GW2API::FetchItemStatDetailsAsync(const std::vector<uint32_t>& stat_ids) {
        if(!AutoRefreshPolicy::Enabled(AutoRefreshPolicy::Dataset::PublicCatalog))return;
        std::vector<uint32_t> missing;
        {std::lock_guard<std::mutex> lock(s_mutex);for(auto id:stat_ids)if(id&&!s_itemstat_cache.count(id))missing.push_back(id);}
        auto claim=RefreshEngine::ClaimIds("itemstats",missing);
        if(claim->ids.empty())return;
        auto ids=claim->ids;
        AlterEgo::Background::Workers().Launch([ids,claim]() {
            ApiActivity::ReasonScope reason(ApiActivity::Reason::Visible);
            if (ids.empty()) return;
            std::vector<uint32_t> to_fetch;
            {
                std::lock_guard<std::mutex> lock(s_mutex);
                for (uint32_t id : ids) {
                    if (id != 0 && s_itemstat_cache.find(id) == s_itemstat_cache.end())
                        to_fetch.push_back(id);
                }
            }
            if (to_fetch.empty()) return;

            std::sort(to_fetch.begin(), to_fetch.end());
            to_fetch.erase(std::unique(to_fetch.begin(), to_fetch.end()), to_fetch.end());

            const size_t BATCH_SIZE = 200;
            for (size_t i = 0; i < to_fetch.size(); i += BATCH_SIZE) {
            if (AlterEgo::Background::Workers().Stopping()) return;
                std::string ids_param;
                size_t end = std::min(i + BATCH_SIZE, to_fetch.size());
                for (size_t j = i; j < end; j++) {
                    if (!ids_param.empty()) ids_param += ",";
                    ids_param += std::to_string(to_fetch[j]);
                }

                const auto requestStamp=Cache::ReferenceSnapshotTime();
            bool attempted=false;
            std::string response = HttpGet("https://api.guildwars2.com/v2/itemstats?ids=" + ids_param,&attempted);
            if (Background::Workers().Stopping()) return;
            if(attempted)claim->MarkAttempted(to_fetch.begin()+i,to_fetch.begin()+end);
                if (response.empty()) continue;

                try {
                const auto dataset=Cache::ReferenceDataset::ItemStats;
                auto rows=ReferenceBatch(dataset,response,to_fetch.begin()+i,to_fetch.begin()+end);
                if(!rows.empty()){
                    std::lock_guard<std::mutex> publication(Cache::ReferencePublicationMutex());
                    if(Background::Workers().Stopping())return;
                    auto accepted=json::array();
                    if(Cache::WriteReferenceObservations(GetDataDirectory(),dataset,rows,requestStamp,accepted))
                        AdoptReferenceObservations(static_cast<int>(dataset),accepted);
                }
            } catch (...) {}

                if(!Background::Workers().WaitFor(std::chrono::milliseconds(200)))return;
            }
        });
    }

    void GW2API::FetchDyeColorsAsync(bool manual) {
        bool missing;{std::lock_guard<std::mutex> lock(s_mutex);missing=s_dye_cache.empty();}
        if(!PublicCatalog::BeginDataset("public_dyes",manual,missing))return;
        const auto root=GetDataDirectory();
        Background::Workers().Launch([root,manual]{
            ApiActivity::ReasonScope reason(manual?ApiActivity::Reason::Manual:ApiActivity::Reason::Background);
            PublicCatalog::DatasetAttempt attempt(root,"public_dyes");
            const std::string path="/v2/colors";
            auto index=PublicCatalog::TrySourceIndex<uint32_t>(path,Cache::ReferenceId);
            const auto requestStamp=Cache::ReferenceSnapshotTime();
            auto normalized=PublicSource::Normalize("colors",index?&*index:nullptr,PublicCatalog::Fetch(path+"?ids=all"),
                Cache::ReferenceId,[](const json& row){return DyeObservation(row);});
            const bool complete=normalized.complete&&PublicCatalog::StableIndex(path,index,Cache::ReferenceId);
            std::map<int,DyeColor> staged;auto& rows=normalized.rows;
            for(const auto& row:rows){
                DyeColor dc;dc.id=row.at("id").get<int>();dc.name=row.at("name").get<std::string>();
                auto rgb=[&](const char* key,int& x,int& y,int& z){
                    const auto& a=row.at(key);x=a.at(0).get<int>();y=a.at(1).get<int>();z=a.at(2).get<int>();
                };
                rgb("base",dc.r,dc.g,dc.b);
                rgb("cloth",dc.cloth_r,dc.cloth_g,dc.cloth_b);
                rgb("leather",dc.leather_r,dc.leather_g,dc.leather_b);
                rgb("metal",dc.metal_r,dc.metal_g,dc.metal_b);
                staged.emplace(dc.id,dc);
            }
            Background::Checkpoint();
            std::lock_guard<std::mutex> publication(Cache::ReferencePublicationMutex());
            Background::Checkpoint();auto accepted=json::array();
            PublicCatalog::WithDb(root,[&](auto& db){
                Database::Transaction tx(db);
                if(!rows.empty())accepted=Cache::StoreReferenceObservations(db,Cache::ReferenceDataset::Dyes,rows,requestStamp);
                PublicCatalog::CatalogReadiness(db,"public_dyes",requestStamp/1000000,complete);tx.Commit();PublicCatalog::Publish(db);
            });
            {std::lock_guard<std::mutex> lock(s_mutex);for(const auto& row:accepted){
                const auto id=row.at("id").get<int>();
                s_dye_cache[id]=std::make_shared<const DyeColor>(std::move(staged.at(id)));
            }}
            attempt.Finish();
            PublicCatalog::EndDataset("public_dyes",complete);
        },[]{PublicCatalog::EndDataset("public_dyes",false);});
    }

    // =========================================================================
    // Reference data cache persistence
    //
    // Items, skins, specs, traits, skills, itemstats and dye colors are public
    // GW2 API data that changes rarely. We persist these caches to disk so
    // equipment, builds and skinventory render instantly on startup without
    // re-hitting the API, even if the API is rate-limited or unavailable.
    // Saves happen at the end of each fetch batch; loads happen at startup.
    // =========================================================================

    void GW2API::AdoptCommittedSkins(const nlohmann::json& rows) {
        decltype(s_skin_cache) staged;
        for(const auto& row:rows){
            if(!row.value("fashion",false))continue;
            SkinInfo info;
            info.id=row.at("id").get<uint32_t>();
            info.name=row.value("name",std::string{});
            info.type=row.value("type",std::string{});
            info.rarity=row.value("rarity",std::string{});
            info.icon_url=row.value("icon",std::string{});
            info.weight_class=row.value("weight_class",std::string{});
            info.dye_slot_count=row.value("dye_slot_count",-1);
            if(row.contains("dye_slot_materials"))
                info.dye_slot_materials=row.at("dye_slot_materials").get<std::vector<std::string>>();
            staged[info.id]=std::make_shared<const SkinInfo>(std::move(info));
        }
        std::lock_guard<std::mutex> lock(s_mutex);
        for(auto& [id,row]:staged)s_skin_cache[id]=std::move(row);
    }

    void GW2API::AdoptReferenceObservations(int dataset,const json& rows,int64_t stamp) {
        using D=Cache::ReferenceDataset;
        // Rows have passed typed validation and the durable watermark check.
        // No parsing of untrusted network bytes occurs under the domain lock.
        std::lock_guard<std::mutex> lock(s_mutex);
        for(const auto& row:rows){
            const auto id=row.at("id").get<uint32_t>();
            const auto name=row.at("name").get<std::string>();
            switch(static_cast<D>(dataset)){
            case D::Specializations: {
                SpecializationInfo v;v.id=id;v.verified_at=stamp;v.name=name;v.icon_url=row.value("icon",std::string{});
                v.background_url=row.value("background",std::string{});v.profession=row.value("profession",std::string{});
                v.profession_icon_url=row.value("profession_icon",std::string{});
                v.profession_icon_big_url=row.value("profession_icon_big",std::string{});v.elite=row.value("elite",false);
                v.minor_traits=row.at("minor_traits").get<std::vector<uint32_t>>();
                v.major_traits=row.at("major_traits").get<std::vector<uint32_t>>();
                const auto prior=s_spec_cache.find(id);
                const bool changed=prior==s_spec_cache.end()||prior->second->name!=v.name;
                s_spec_cache[id]=std::make_shared<const SpecializationInfo>(std::move(v));
                if(changed)++specializationNameRevision;
                break;
            }
            case D::Traits: {
                TraitInfo v;v.id=id;v.verified_at=stamp;v.name=name;v.icon_url=row.value("icon",std::string{});
                v.description=row.value("description",std::string{});v.tier=row.value("tier",0);v.order=row.value("order",0);
                v.slot=row.value("slot",std::string{});if(row.contains("facts"))v.facts=row.at("facts");
                v.optional_metadata=ReferenceExtras::Project(row,false);
                s_trait_cache[id]=std::make_shared<const TraitInfo>(std::move(v));break;
            }
            case D::Skills: {
                SkillInfo v;v.id=id;v.verified_at=stamp;v.name=name;v.icon_url=row.value("icon",std::string{});
                v.description=row.value("description",std::string{});v.type=row.value("type",std::string{});
                v.specialization=row.value("specialization",0u);v.professions=row.at("professions").get<std::vector<std::string>>();
                if(row.contains("facts"))v.facts=row.at("facts");
                if(row.contains("no_underwater")&&row.at("no_underwater").is_boolean())v.no_underwater=row.at("no_underwater").get<bool>();
                v.optional_metadata=ReferenceExtras::Project(row,true);
                s_skill_cache[id]=std::make_shared<const SkillInfo>(std::move(v));break;
            }
            case D::ItemStats: {
                ItemStatInfo v;v.id=id;v.name=name;v.attributes=row.at("attributes").get<std::vector<std::string>>();
                v.formulas=ReferenceExtras::ProjectStatFormulas(row);
                s_itemstat_cache[id]=std::make_shared<const ItemStatInfo>(std::move(v));break;
            }
            default:break;
            }
        }
    }

    bool GW2API::LoadReferenceCaches() {
        // Restore the nine small durable records without any startup HTTP.
        try{PublicCatalog::WithDb(GetDataDirectory(),[&](auto& db){
            std::map<std::string,ProfessionMetadata::Record> records;
            std::map<std::string,ProfessionMetadata::Stamps> stamps;
            for(const auto& prof:ProfessionMetadata::Names()){
                stamps[prof]=ProfessionMetadata::ReadStamps(db,prof);
                try{if(auto record=ProfessionMetadata::Read(db,prof))records.emplace(prof,std::move(*record));else stamps[prof].success=0;}
                catch(...){stamps[prof].success=0;}
            }
            std::lock_guard<std::mutex> lock(s_mutex);
            s_profession_cache.clear();s_profession_weapons.clear();s_palette_to_skill.clear();s_skill_to_palette.clear();s_revenant_palette_pairs.clear();
            s_professionStamps=std::move(stamps);s_professionPending.clear();
            for(auto& [prof,record]:records){
                s_profession_cache[prof]=std::make_shared<const ProfessionInfo>(std::move(record.info));
                s_profession_weapons[prof]=std::make_shared<const std::map<std::string,ProfessionWeaponData>>(std::move(record.weapons));
                s_palette_to_skill[prof]=std::move(record.paletteToSkill);s_skill_to_palette[prof]=std::move(record.skillToPalette);
                    if(prof=="Revenant")s_revenant_palette_pairs=std::move(record.palettes);
            }
        });}catch(...){}

        auto readReference = [](Cache::ReferenceDataset dataset, json& out) {
            auto snapshot=Cache::ReadReference(GetDataDirectory(),dataset,true);
            if(!snapshot)return false;
            out=std::move(*snapshot);return out.is_array();
        };
        json j;
        if (auto items=Cache::ReadItems(GetDataDirectory(),Cache::ItemDataset::Details,true);items&&items->is_array()) {
            j=std::move(*items);
            std::lock_guard<std::mutex> lock(s_mutex);
            for (const auto& it : j) {
                if (!it.contains("id")) continue;
                ItemInfo info;
                info.verified_at=it.value("verified_at",int64_t(0));
                info.id = it["id"].get<uint32_t>();
                info.name = it.value("name", "");
                info.icon_url = it.value("icon", "");
                info.rarity = it.value("rarity", "");
                info.type = it.value("type", "");
                info.description = it.value("description", "");
                info.chat_link = it.value("chat_link", "");
                info.default_skin = it.value("default_skin", 0u);
                if (it.contains("details")) info.details = it["details"];
                info.optional_metadata=ReferenceExtras::ProjectItem(it);
                if(!info.name.empty())s_item_name_id_cache.emplace(info.name,info.id);
                s_item_cache[info.id]=std::make_shared<const ItemInfo>(std::move(info));
            }
        }
        if ([&]() {
            try {
                auto snapshot=Cache::ReadSkins(GetDataDirectory(),Cache::SkinProjection::Fashion);
                if(!snapshot)return false;
                j=std::move(*snapshot);return j.is_array();
            } catch(...) { return false; }
        }()) {
            std::lock_guard<std::mutex> lock(s_mutex);
            for (const auto& it : j) {
                if (!it.contains("id")) continue;
                SkinInfo info;
                info.id = it["id"].get<uint32_t>();
                info.name = it.value("name", "");
                info.icon_url = it.value("icon", "");
                info.type = it.value("type", "");
                info.rarity = it.value("rarity", "");
                info.weight_class = it.value("weight_class", "");
                info.dye_slot_count = it.value("dye_slot_count", -1);
                if (it.contains("dye_slot_materials") && it["dye_slot_materials"].is_array()) {
                    for (const auto& m : it["dye_slot_materials"])
                        info.dye_slot_materials.push_back(m.get<std::string>());
                }
                s_skin_cache[info.id]=std::make_shared<const SkinInfo>(std::move(info));
            }
        }
        if (readReference(Cache::ReferenceDataset::Specializations, j)) {
            std::lock_guard<std::mutex> lock(s_mutex);
            for (const auto& it : j) {
                if (!it.contains("id")) continue;
                SpecializationInfo info;
                info.verified_at=it.value("verified_at",int64_t(0));
                info.id = it["id"].get<uint32_t>();
                info.name = it.value("name", "");
                info.icon_url = it.value("icon", "");
                info.background_url = it.value("background", "");
                info.profession = it.value("profession", "");
                info.profession_icon_url = it.value("profession_icon", "");
                info.profession_icon_big_url = it.value("profession_icon_big", "");
                info.elite = it.value("elite", false);
                if (it.contains("minor_traits"))
                    for (const auto& t : it["minor_traits"]) info.minor_traits.push_back(t.get<uint32_t>());
                if (it.contains("major_traits"))
                    for (const auto& t : it["major_traits"]) info.major_traits.push_back(t.get<uint32_t>());
                const auto prior=s_spec_cache.find(info.id);
                const bool changed=prior==s_spec_cache.end()||prior->second->name!=info.name;
                s_spec_cache[info.id]=std::make_shared<const SpecializationInfo>(std::move(info));
                if(changed)++specializationNameRevision;
            }
        }
        if (readReference(Cache::ReferenceDataset::Traits, j)) {
            std::lock_guard<std::mutex> lock(s_mutex);
            for (const auto& it : j) {
                if (!it.contains("id")) continue;
                TraitInfo info;
                info.verified_at=it.value("verified_at",int64_t(0));
                info.id = it["id"].get<uint32_t>();
                info.name = it.value("name", "");
                info.icon_url = it.value("icon", "");
                info.description = it.value("description", "");
                info.tier = it.value("tier", 0);
                info.order = it.value("order", 0);
                info.slot = it.value("slot", "");
                if (it.contains("facts")) info.facts = it["facts"];
                info.optional_metadata=ReferenceExtras::Project(it,false);
                s_trait_cache[info.id]=std::make_shared<const TraitInfo>(std::move(info));
            }
        }
        if (readReference(Cache::ReferenceDataset::Skills, j)) {
            std::lock_guard<std::mutex> lock(s_mutex);
            for (const auto& it : j) {
                if (!it.contains("id")) continue;
                // Legacy cache (pre-professions/specialization) is skipped so the skill
                // re-fetches on demand with the new fields — needed for racial filtering
                // and elite-spec gating.
                if (!it.contains("professions")) continue;
                SkillInfo info;
                info.verified_at=it.value("verified_at",int64_t(0));
                info.id = it["id"].get<uint32_t>();
                info.name = it.value("name", "");
                info.icon_url = it.value("icon", "");
                info.description = it.value("description", "");
                info.type = it.value("type", "");
                info.specialization = it.value("specialization", 0u);
                if (it.contains("professions") && it["professions"].is_array())
                    for (const auto& p : it["professions"])
                        if (p.is_string()) info.professions.push_back(p.get<std::string>());
                if (it.contains("facts")) info.facts = it["facts"];
                if(it.contains("no_underwater")&&it.at("no_underwater").is_boolean())info.no_underwater=it.at("no_underwater").get<bool>();
                info.optional_metadata=ReferenceExtras::Project(it,true);
                s_skill_cache[info.id]=std::make_shared<const SkillInfo>(std::move(info));
            }
        }
        if (readReference(Cache::ReferenceDataset::ItemStats, j)) {
            std::lock_guard<std::mutex> lock(s_mutex);
            for (const auto& it : j) {
                if (!it.contains("id")) continue;
                ItemStatInfo info;
                info.id = it["id"].get<uint32_t>();
                info.name = it.value("name", "");
                if (it.contains("attributes") && it["attributes"].is_array())
                    for (const auto& a : it["attributes"]) info.attributes.push_back(a.get<std::string>());
                info.formulas=ReferenceExtras::ProjectStatFormulas(it);
                s_itemstat_cache[info.id]=std::make_shared<const ItemStatInfo>(std::move(info));
            }
        }
        if (readReference(Cache::ReferenceDataset::Dyes, j)) {
            std::lock_guard<std::mutex> lock(s_mutex);
            for (const auto& it : j) {
                if (!it.contains("id")) continue;
                DyeColor dc;
                dc.id = it["id"].get<int>();
                dc.name = it.value("name", "");
                auto readRGB = [&](const char* key, int& r, int& g, int& b) {
                    if (it.contains(key) && it[key].is_array() && it[key].size() >= 3) {
                        r = it[key][0].get<int>(); g = it[key][1].get<int>(); b = it[key][2].get<int>();
                    }
                };
                readRGB("base", dc.r, dc.g, dc.b);
                readRGB("cloth", dc.cloth_r, dc.cloth_g, dc.cloth_b);
                readRGB("leather", dc.leather_r, dc.leather_g, dc.leather_b);
                readRGB("metal", dc.metal_r, dc.metal_g, dc.metal_b);
                s_dye_cache[dc.id]=std::make_shared<const DyeColor>(std::move(dc));
            }
        }
        return true;
    }

    bool GW2API::HasPaletteData(const std::string& profession) {
        std::lock_guard<std::mutex> lock(s_mutex);
        return s_palette_to_skill.find(profession) != s_palette_to_skill.end();
    }

    uint32_t GW2API::GetSkillIdFromPalette(const std::string& profession, uint16_t palette_id) {
        std::lock_guard<std::mutex> lock(s_mutex);
        auto pit = s_palette_to_skill.find(profession);
        if (pit == s_palette_to_skill.end()) return 0;
        auto it = pit->second.find(palette_id);
        return (it != pit->second.end()) ? it->second : 0;
    }

    uint32_t GW2API::ResolveRevenantPalette(uint16_t palette,uint32_t legend,int environment,int slot){
        if(!palette||!legend||legend>255||slot<0||slot>4||environment<0||environment>1)return 0;
        if(IsRevenantSharedRolePalette(palette)&&RevenantSharedRole(palette,slot)<0)return 0;
        const auto catalog=PublicCatalog::Get();
        const auto* def=PublicCatalog::FindLegend(catalog->legends,legend);
        if(!def)return 0;
        std::vector<uint32_t> candidates;
        if(slot==0&&def->heal)candidates.push_back(*def->heal);
        else if(slot==4&&def->elite)candidates.push_back(*def->elite);
        else if(slot>0&&slot<4&&def->utilities)candidates=*def->utilities;
        // The public legend list does not enumerate all aquatic and
        // Alliance/Entity variants. Do not infer a default from membership
        // when the palette still has multiple published skill candidates.
        const auto canonical=PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(legend));
        uint32_t resolved=0;
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            resolved=ResolveLegendPalette(s_revenant_palette_pairs,palette,candidates,
                environment!=0||canonical==7||canonical==8);
            if(!resolved&&environment==0&&canonical>=1&&canonical<=6){
                const auto* anchor=PublicCatalog::FindLegend(catalog->legends,8);
                if(anchor)resolved=ResolveSharedTerrestrialLegendRole(s_revenant_palette_pairs,palette,canonical,environment,slot,
                    CompleteLegendRoles(def->heal,def->utilities,def->elite),
                    CompleteLegendRoles(anchor->heal,anchor->utilities,anchor->elite));
            }
        }
        if(environment&&resolved){
            const auto skill=GetSkillInfo(resolved);
            if(skill&&skill->no_underwater.value_or(false))return 0;
        }
        return resolved;
    }

    uint32_t GW2API::ResolveEditableRevenantPalette(uint16_t palette,uint32_t legend,int environment,int slot){
        const auto id=ResolveRevenantPalette(palette,legend,environment,slot);
        if(!id)return 0;
        if(environment){
            const auto skill=GetSkillInfo(id);
            if(!skill||!skill->no_underwater||*skill->no_underwater)return 0;
        }
        return id;
    }

    uint16_t GW2API::ResolveRevenantSkillPalette(uint32_t skill,uint32_t legend,int environment,int slot){
        if(!skill||!legend||legend>255||slot<0||slot>4||environment<0||environment>1)return 0;
        const auto catalog=PublicCatalog::Get();
        if(!PublicCatalog::FindLegend(catalog->legends,legend))return 0;
        const auto direct=GetPaletteIdFromSkill("Revenant",skill);
        if(environment&&skill){
            const auto info=GetSkillInfo(skill);
            if(info&&info->no_underwater.value_or(false))return 0;
        }
        return ContextualRevenantReverse(skill,direct,[&](uint16_t palette){
            return ResolveRevenantPalette(palette,legend,environment,slot);
        });
    }

    // Contextual protocol resolution is separate from authenticated
    // retrieval/display and manual eligibility. Preserve opaque original
    // packets for exceptional selected stances rather than guessing variants.
    uint32_t GW2API::ResolveContextualRevenantPalette(uint16_t palette,const LegendPaletteContext& context,int environment,int slot){
        if(!IndependentlyResolvableStance(context,0,[](uint32_t id){return PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(id));}))return 0;
        return ResolveRevenantPalette(palette,context[0],environment,slot);
    }
    uint16_t GW2API::ResolveContextualRevenantSkillPalette(uint32_t skill,const LegendPaletteContext& context,int environment,int slot){
        if(!IndependentlyResolvableStance(context,0,[](uint32_t id){return PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(id));}))return 0;
        return ResolveRevenantSkillPalette(skill,context[0],environment,slot);
    }

    SkillEdit::RetrievedSkillProjection GW2API::ProjectLiveSkills(const BuildTemplate& build,bool aquatic){
        const auto catalog=PublicCatalog::Get();
        const auto& legends=aquatic?build.legends.aquatic:build.legends.terrestrial;
        const auto legend=PublicCatalog::LegendCode(catalog->legends,legends[0]);
        return SkillEdit::ProjectRetrievedSkillBar(aquatic?build.aquatic_skills:build.terrestrial_skills,
            build.profession=="Revenant",legend,aquatic?1:0,ResolveRevenantPalette);
    }

    void GW2API::CaptureLiveSkills(const BuildTemplate& build,SavedBuild& saved){
        // Raw authenticated IDs remain in the character snapshot/cache. Capture
        // uses the same cache-only projection as display and comparison.
        saved.terrestrial_skills=build.terrestrial_skills;
        saved.aquatic_skills=build.aquatic_skills;
        for(int env=0;env<2;++env){
            const auto projection=ProjectLiveSkills(build,env!=0);
            auto& bar=env?saved.aquatic_skills:saved.terrestrial_skills;
            SkillEdit::ApplyRetrievedSkillProjection(bar,projection);
            if(build.profession!="Revenant")continue;
            for(size_t i=0;i<5;++i){
                if(projection.slots[i].evidence!=SkillEdit::SlotEvidence::Unresolved||!projection.sharedPalettes[i])continue;
                if(!saved.rev_active_palettes)saved.rev_active_palettes=RevenantActivePaletteEvidence{};
                // An unresolved API role is not a verified native export.
                // Keep its role evidence but deliberately prohibit regeneration
                // until explicitly replaced; do not fabricate an empty slot.
                (*saved.rev_active_palettes)[env*5+i]={projection.sharedPalettes[i],0,256,256,
                    build.specializations[2].spec_id<=255?build.specializations[2].spec_id:0};
            }
        }
    }

    bool GW2API::HasRevenantPalettePair(uint16_t palette,uint32_t skill){
        std::lock_guard<std::mutex> lock(s_mutex);
        return ContainsPalettePair(s_revenant_palette_pairs,palette,skill);
    }

    uint16_t GW2API::GetPaletteIdFromSkill(const std::string& profession, uint32_t skill_id) {
        std::lock_guard<std::mutex> lock(s_mutex);
        if(profession=="Revenant")return UniqueSkillPalette(s_revenant_palette_pairs,skill_id);
        auto pit = s_skill_to_palette.find(profession);
        if (pit == s_skill_to_palette.end()) return 0;
        auto it = pit->second.find(skill_id);
        return (it != pit->second.end()) ? it->second : 0;
    }

    void GW2API::FetchProfessionPaletteAsync(const std::string& profession,bool manual) {
        FetchProfessionInfoAsync(profession,manual);
    }

    std::vector<uint32_t> GW2API::GetProfessionSpecIds(const std::string& profession) {
        std::lock_guard<std::mutex> lock(s_mutex);
        auto it = s_profession_cache.find(profession);
        return it != s_profession_cache.end() ? it->second->specialization_ids
                                              : std::vector<uint32_t>{};
    }

    std::vector<uint32_t> GW2API::GetProfessionSkillIds(const std::string& profession) {
        std::lock_guard<std::mutex> lock(s_mutex);
        std::vector<uint32_t> out;
        auto it = s_palette_to_skill.find(profession);
        if (it == s_palette_to_skill.end()) return out;
        out.reserve(it->second.size());
        if(profession=="Revenant")for(const auto& pair:s_revenant_palette_pairs)out.push_back(pair.second);
        else for (const auto& kv : it->second) out.push_back(kv.second);
        std::sort(out.begin(), out.end());
        out.erase(std::unique(out.begin(), out.end()), out.end());
        return out;
    }

    std::vector<PetInfo> GW2API::GetPets() {
        auto catalog=PublicCatalog::Get();std::vector<PetInfo> out;
        for(const auto& p:catalog->pets)out.push_back({p.id,p.name,p.icon});
        return out;
    }

    void GW2API::FetchPetsAsync() {
        PublicCatalog::RefreshPets(GetDataDirectory(),false,PublicCatalog::Get()->pets.empty());
    }

    uint32_t GW2API::GetLegendSwapSkill(uint8_t code) {
        auto catalog=PublicCatalog::Get();
        if(const auto* legend=PublicCatalog::FindLegend(catalog->legends,code))return legend->swap;
        return 0;
    }

    void GW2API::FetchLegendsAsync() {
        PublicCatalog::RefreshLegends(GetDataDirectory(),false,PublicCatalog::Get()->legends.empty());
    }




} // namespace AlterEgo

namespace AlterEgo::WeaponSkills {
Definitions ReadCachedDefinitions(const std::vector<uint32_t>& ids){
    Definitions definitions;
    for(auto id:ids){
            const auto skill=AlterEgo::GW2API::GetSkillInfo(id);
            if(!skill||skill->verified_at<=0)continue;
            Definition d;
            d.name=skill->name;d.icon=skill->icon_url;d.specialization=skill->specialization;d.type=skill->type;d.professions=skill->professions;d.noUnderwater=skill->no_underwater;d.verifiedAt=skill->verified_at;
            const auto& m=skill->optional_metadata;
            if(m.is_object()){
                auto str=[&](const char* key){const auto it=m.find(key);return it!=m.end()&&it->is_string()?it->get<std::string>():std::string{};};
                auto number=[&](const char* key){const auto it=m.find(key);return it!=m.end()&&it->is_number_unsigned()?it->get<uint32_t>():0u;};
                auto list=[&](const char* key,std::vector<uint32_t>& out){const auto it=m.find(key);if(it!=m.end()&&it->is_array())for(const auto& v:*it)if(v.is_number_unsigned())out.push_back(v.get<uint32_t>());};
                d.weapon=str("weapon_type");d.slot=str("slot");d.flip=number("flip_skill");d.next=number("next_chain");d.previous=number("prev_chain");
                list("bundle_skills",d.bundles);list("transform_skills",d.transforms);
                if(const auto it=m.find("traited_facts");it!=m.end()&&it->is_array())for(const auto& fact:*it)
                    if(fact.is_object()&&fact.contains("requires_trait")&&fact["requires_trait"].is_number_unsigned())d.traits.push_back(fact["requires_trait"].get<uint32_t>());
            }
            // Only the documented alias pair requires a full comparison;
            // do not serialize every ordinary tooltip on the render path.
            if(RequiresReferenceEquivalence(id)&&!skill->description.empty()&&skill->facts.is_array()&&
               !skill->facts.empty()&&skill->optional_metadata.is_object())
                d.presentationSignature=nlohmann::json::array({skill->description,skill->facts,skill->optional_metadata}).dump();
            definitions.emplace(id,std::move(d));
        }
    return definitions;
}
}
