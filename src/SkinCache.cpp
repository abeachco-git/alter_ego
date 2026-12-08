#include "BackgroundWorkers.h"
#include "SkinCache.h"
#include "SkinSearchCore.h"
#include "SkinCategoryIndex.h"
#include "SkinDataCache.h"
#include "SkinventoryStartupProjection.h"
#include "ReferenceStartupProjection.h"
#include "PublicCatalog.h"
#include "HttpClient.h"

#include <nlohmann/json.hpp>
#include <thread>
#include <fstream>
#include <algorithm>
#include <filesystem>
#include <sstream>
#include <windows.h>

using json = nlohmann::json;

namespace Skinventory {

    std::string SkinCache::s_data_dir;
    std::atomic<CacheStatus> SkinCache::s_status{CacheStatus::Empty};
    std::string SkinCache::s_status_message;
    std::mutex SkinCache::s_mutex;
    std::atomic<uint64_t> SkinCache::s_generation{0};
    std::unordered_map<uint32_t, SkinInfo> SkinCache::s_skins;
    CategoryIndex SkinCache::s_category_index;

    void SkinCache::SetDataDirectory(const std::string& dir) {
        s_data_dir = dir;
    }

    CacheStatus SkinCache::GetStatus() {
        return s_status.load();
    }

    std::string SkinCache::GetStatusMessage() {
        std::lock_guard<std::mutex> lock(s_mutex);
        return s_status_message;
    }

    std::optional<SkinInfo> SkinCache::GetSkin(uint32_t id) {
        std::lock_guard<std::mutex> lock(s_mutex);
        auto it = s_skins.find(id);
        if (it != s_skins.end()) return it->second;
        return std::nullopt;
    }

    std::vector<uint32_t> SkinCache::GetSkinsByCategory(const std::string& type,
                                                         const std::string& subtype,
                                                         const std::string& weight_class) {
        std::lock_guard<std::mutex> lock(s_mutex);
        CategoryKey key{type, SkinCategorySubtype(type, subtype), weight_class};
        auto it = s_category_index.find(key);
        if (it != s_category_index.end()) return it->second;
        return {};
    }

    std::vector<std::string> SkinCache::GetArmorWeights() {
        return {"Heavy", "Medium", "Light", "Clothing"};
    }

    std::vector<std::string> SkinCache::GetArmorSlots(const std::string& weight_class) {
        (void)weight_class;
        return {"Helm", "Shoulders", "Coat", "Gloves", "Leggings", "Boots"};
    }

    std::vector<std::string> SkinCache::GetWeaponTypes() {
        return AlterEgo::CatalogEquipment::WeaponTypes();
    }

    size_t SkinCache::GetTotalSkinCount() {
        std::lock_guard<std::mutex> lock(s_mutex);
        return s_skins.size();
    }

    size_t SkinCache::GetCategorySkinCount(const std::string& type,
                                           const std::string& subtype,
                                           const std::string& weight_class) {
        std::lock_guard<std::mutex> lock(s_mutex);
        CategoryKey key{type, SkinCategorySubtype(type, subtype), weight_class};
        auto it = s_category_index.find(key);
        if (it != s_category_index.end()) return it->second.size();
        return 0;
    }

    uint64_t SkinCache::GetGeneration() { return s_generation.load(); }
    std::vector<SkinInfo> SkinCache::GetCatalogSnapshot() {
        std::lock_guard<std::mutex> lock(s_mutex);
        std::vector<SkinInfo> out;out.reserve(s_skins.size());
        for(const auto& kv:s_skins)out.push_back(kv.second);
        return out;
    }
    std::vector<uint32_t> SkinCache::GetAllSkinIds() {
        std::lock_guard<std::mutex> lock(s_mutex);
        std::vector<uint32_t> ids;
        ids.reserve(s_skins.size());
        for (const auto& [id, skin] : s_skins) ids.push_back(id);
        return ids;
    }

    void SkinCache::AdoptCommittedSkins(const json& rows) {
        std::unordered_map<uint32_t,SkinInfo> staged;
        for(const auto& row:rows){
            if(!row.value("catalog",false))continue;
            SkinInfo info;
            info.id=row.at("id").get<uint32_t>();
            info.name=row.value("name",std::string{});
            info.type=row.value("type",std::string{});
            info.subtype=row.value("subtype",std::string{});
            info.weight_class=row.value("weight_class",std::string{});
            info.rarity=row.value("rarity",std::string{});
            info.icon_url=row.value("icon",std::string{});
            info.flags=row.value("flags",std::vector<std::string>{});
            info.restrictions=row.value("restrictions",std::vector<std::string>{});
            staged[info.id]=std::move(info);
        }
        if(staged.empty())return;
        std::lock_guard<std::mutex> lock(s_mutex);
        AdoptCatalogRows(std::move(staged),s_skins,s_category_index,s_generation);
    }

    static bool CommitCatalog(const std::string& root,const json& rows,const AlterEgo::Cache::SkinRequestStamps& stamps){
        using namespace AlterEgo;
        std::lock_guard<std::mutex> publication(Cache::SkinPublicationMutex());
        Background::Checkpoint();
        auto committed=json::array();
        if(!Cache::WriteSkins(root,Cache::SkinProjection::Catalog,rows,&stamps,&committed))return false;
        SkinCache::AdoptCommittedSkins(committed);
        GW2API::AdoptCommittedSkins(committed);
        return true;
    }

    bool SkinCache::LoadFromDisk() {
        try {
            std::lock_guard<std::mutex> publication(AlterEgo::Cache::SkinPublicationMutex());
            auto parsed=AlterEgo::ReferenceStartup::Load(s_data_dir,[](auto& db){
                return StartupProjection::ReadCatalog(db,[]{AlterEgo::Background::Checkpoint();});
            });
            if(!parsed)return false;
            auto prepared=PrepareCatalog(std::move(*parsed),[]{AlterEgo::Background::Checkpoint();});
            AlterEgo::Background::Checkpoint();
            std::lock_guard<std::mutex> lock(s_mutex);
            return PublishCatalog(std::move(prepared),s_skins,s_category_index,s_status_message,
                s_generation,s_status,[]{return AlterEgo::Background::Workers().Stopping();});
        } catch (...) {
            return false;
        }
    }

    bool SkinCache::LaunchWorker(bool full,bool manual){
        using namespace AlterEgo;
        CacheStatus prior;std::string priorMessage;
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            prior=s_status.load();priorMessage=s_status_message;
            s_status=full?CacheStatus::Loading:CacheStatus::Updating;
            s_status_message=full?"Starting skin fetch...":"Checking for new skins...";
        }
        return PublicCatalog::LaunchCatalog(s_data_dir,"public_skins",[full,manual](PublicCatalog::DatasetAttempt& attempt){
            ApiActivity::ReasonScope reason(manual?ApiActivity::Reason::Manual:ApiActivity::Reason::Background);
            return full?FetchWorker(attempt):UpdateWorker(attempt);
        },[prior,priorMessage,full](PublicCatalog::DatasetOutcome outcome){
            {
                std::lock_guard<std::mutex> lock(s_mutex);
                if(outcome==PublicCatalog::DatasetOutcome::Neutral){
                    s_status_message=priorMessage;s_status=s_skins.empty()?prior:CacheStatus::Ready;
                }else if(outcome==PublicCatalog::DatasetOutcome::Complete)s_status=CacheStatus::Ready;
                else {
                    s_status_message=std::string(full?"Skin fetch failed":"Skin update failed")+
                        (s_skins.empty()?"; no catalog available":"; cached data retained");
                    s_status=s_skins.empty()?CacheStatus::Error:CacheStatus::Ready;
                }
            }
            PublicCatalog::EndDataset("public_skins",outcome);
        });
    }
    void SkinCache::FetchAllSkinsAsync() {
        using namespace AlterEgo;
        if(!PublicCatalog::BeginDataset("public_skins",false,true))return;
        LaunchWorker(true,false);
    }
    bool SkinCache::UpdateCacheAsync(bool manual) {
        using namespace AlterEgo;
        const auto expected=s_status.load();
        if(expected==CacheStatus::Loading||expected==CacheStatus::Updating)return false;
        if(!PublicCatalog::BeginDataset("public_skins",manual))return false;
        return LaunchWorker(expected==CacheStatus::Empty||expected==CacheStatus::Error,manual);
    }

    // Helper: fetch skin IDs from the API. Returns empty vector on failure.
    static std::vector<uint32_t> FetchSkinIdList(AlterEgo::PublicCatalog::DatasetAttempt& attempt) {
        const auto raw=AlterEgo::PublicCatalog::Fetch("/v2/skins",&attempt);
        try{
            const auto ids=AlterEgo::PublicCatalog::Index(raw);
            return {ids.begin(),ids.end()};
        }catch(...){attempt.Unqualified();throw;}
    }

    // Helper: fetch skin details for a batch of IDs, append to 'out'.
    static bool FetchSkinBatch(const std::vector<uint32_t>& ids,size_t start,size_t end,
                               json& out,AlterEgo::Cache::SkinRequestStamps& stamps,AlterEgo::PublicCatalog::DatasetAttempt& attempt){
        using namespace AlterEgo;
        std::string query;
        for(size_t j=start;j<end;++j){if(!query.empty())query+=',';query+=std::to_string(ids[j]);}
        const auto stamp=Cache::ReferenceSnapshotTime();
        const auto batch=PublicCatalog::Fetch("/v2/skins?ids="+query,&attempt);
        const std::set<uint32_t> expected(ids.begin()+start,ids.begin()+end);
        PublicSource::Normalized normalized;
        try{normalized=PublicSource::Normalize("skins",&expected,batch,Cache::ReferenceId,[](const json& raw){return Cache::SkinObservation(raw);});}
        catch(...){attempt.Unqualified();throw;}
        if(!normalized.complete)attempt.Unqualified();
        for(auto& row:normalized.rows){
            const auto id=row.at("id").get<uint32_t>();
            stamps.emplace(id,stamp);out.push_back(std::move(row));
        }
        return normalized.complete;
    }

    bool SkinCache::FetchWorker(AlterEgo::PublicCatalog::DatasetAttempt& attempt) {
        using namespace AlterEgo;
        const auto root=s_data_dir;
        // Step 1: Get all skin IDs
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            s_status_message = "Fetching skin ID list...";
        }
        auto ids = FetchSkinIdList(attempt);
        if(ids.empty())throw std::runtime_error("Missing skin index");

        // Step 2: Fetch skin details in batches of 200
        const size_t BATCH_SIZE = 200;
        size_t total = ids.size();
        auto fetched=json::array();Cache::SkinRequestStamps stamps;bool complete=true;

        for (size_t i = 0; i < total; i += BATCH_SIZE) {
        AlterEgo::Background::Checkpoint();
            size_t end = std::min(i + BATCH_SIZE, total);
            {
                std::lock_guard<std::mutex> lock(s_mutex);
                s_status_message = "Fetching skins " + std::to_string(i) + "/" + std::to_string(total) + "...";
            }
            try{complete=FetchSkinBatch(ids,i,end,fetched,stamps,attempt)&&complete;}catch(const std::exception&){complete=false;}
            Background::Checkpoint(); // Central ArenaNet transport owns pacing.
        }

        AlterEgo::Background::Checkpoint();
        complete=complete&&fetched.size()==ids.size();
        attempt.PublishQualified([&]{
            if(!fetched.empty()&&!CommitCatalog(root,fetched,stamps))throw std::runtime_error("Skin persistence failed");
            if(!complete)PublicCatalog::IncompleteCheck(root,"public_skins",PublicCatalog::Now(),attempt.RetainCoverage());
        });
        if(!complete)return false;
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            s_status_message = "Loaded " + std::to_string(s_skins.size()) + " skins";
        }
        attempt.PublishQualified([&]{PublicCatalog::CompleteCheck(root,"public_skins");});
        return true;
    }

    bool SkinCache::UpdateWorker(AlterEgo::PublicCatalog::DatasetAttempt& attempt) {
        using namespace AlterEgo;
        const auto root=s_data_dir;
        // Step 1: Get current API skin IDs
        auto api_ids = FetchSkinIdList(attempt);
        if(api_ids.empty())throw std::runtime_error("Missing skin index");

        // Step 2: Find IDs not in our cache
        std::vector<uint32_t> new_ids;
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            for (uint32_t id : api_ids) {
                if (s_skins.find(id) == s_skins.end()) {
                    new_ids.push_back(id);
                }
            }
        }

        if (new_ids.empty()) {
            attempt.PublishQualified([&]{PublicCatalog::CompleteCheck(root,"public_skins");});
            {
                std::lock_guard<std::mutex> lock(s_mutex);
                s_status_message = "Cache up to date (" + std::to_string(s_skins.size()) + " skins)";
            }
            return true;
        }

        // Step 3: Fetch only the new skins
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            s_status_message = "Fetching " + std::to_string(new_ids.size()) + " new skins...";
        }

        const size_t BATCH_SIZE = 200;
        auto fetched=json::array();Cache::SkinRequestStamps stamps;bool complete=true;
        for (size_t i = 0; i < new_ids.size(); i += BATCH_SIZE) {
        AlterEgo::Background::Checkpoint();
            size_t end = std::min(i + BATCH_SIZE, new_ids.size());
            try{complete=FetchSkinBatch(new_ids,i,end,fetched,stamps,attempt)&&complete;}catch(const std::exception&){complete=false;}
            Background::Checkpoint(); // Central ArenaNet transport owns pacing.
        }

        AlterEgo::Background::Checkpoint();
        complete=complete&&fetched.size()==new_ids.size();
        // Persist only observations made by this request, not stale copies of existing IDs.
        attempt.PublishQualified([&]{
            if(!fetched.empty()&&!CommitCatalog(root,fetched,stamps))throw std::runtime_error("Skin persistence failed");
            if(!complete)PublicCatalog::IncompleteCheck(root,"public_skins",PublicCatalog::Now(),attempt.RetainCoverage());
        });
        if(!complete)return false;
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            s_status_message="Updated: "+std::to_string(s_skins.size())+" skins ("+
                std::to_string(fetched.size())+" new)";
        }
        attempt.PublishQualified([&]{PublicCatalog::CompleteCheck(root,"public_skins");});
        return true;
    }


}
