#pragma once
#include "CacheDatabase.h"
#include "WikiCacheSchema.h"
#include "ArtworkIndex.h"
#include "NativeLibrarySchema.h"
#include <chrono>
#include <filesystem>
#include <string>
#include <vector>

namespace AlterEgo::Storage {
struct DatasetDiagnostic {
    std::string label;
    int64_t records=0;
    int64_t refreshedAt=0;
};
struct DatabaseDiagnostic {
    std::string status="Not inspected";
    uintmax_t bytes=0;
    int64_t schema=0;
    bool healthy=false;
};
struct CacheDiagnostics {
    DatabaseDiagnostic library,publicCache,wikiCache,accounts,settings,market,accountCache,artworkIndex;
    uintmax_t durableFileBytes=0,backupBytes=0;
    bool durableFilesComplete=true,backupsComplete=true;
    uintmax_t artworkBytes=0;
    bool artworkComplete=true;
    int64_t inspectedAt=0;
    std::vector<DatasetDiagnostic> datasets;
};
inline uintmax_t ArtworkSize(const std::filesystem::path& path,bool& complete) {
    std::error_code ec;
    if(!std::filesystem::exists(path,ec)) {
        if(ec)complete=false;
        return 0;
    }
    uintmax_t bytes=0;
    // Never follow directory symlinks or count a symlink target as artwork.
    std::filesystem::recursive_directory_iterator it(path,
        std::filesystem::directory_options::skip_permission_denied,ec),end;
    if(ec)complete=false;
    while(it!=end&&!ec) {
        auto status=it->symlink_status(ec);
        if(ec){complete=false;break;}
        if(std::filesystem::is_regular_file(status)) {
            const auto size=it->file_size(ec);
            if(ec){complete=false;break;}
            bytes+=size;
        }
        it.increment(ec);
    }
    if(ec)complete=false;
    return bytes;
}
inline DatabaseDiagnostic InspectDatabase(const std::filesystem::path& path,int identity,int version,
                                        bool cache,std::vector<DatasetDiagnostic>& datasets) {
    DatabaseDiagnostic result;
    try {
        if(!std::filesystem::exists(path)){result.status="Not created";return result;}
        result.bytes=std::filesystem::file_size(path);
        for(const auto* suffix:{"-wal","-shm","-journal"}){
            auto sidecar=path;sidecar+=suffix;std::error_code ec;
            if(std::filesystem::is_regular_file(sidecar,ec))result.bytes+=std::filesystem::file_size(sidecar);
        }
        // Explicit read-only diagnostics must not create, migrate, recover,
        // or change journaling on either database.
        Database::Connection db(path.u8string(),Database::Connection::OpenMode::ReadOnly);
        result.schema=db.Scalar("PRAGMA user_version");
        if(db.Scalar("PRAGMA application_id")!=identity) {
            result.status="Unexpected application identity";return result;
        }
        if(result.schema!=version) {
            result.status="Schema differs from current version";return result;
        }
        db.Exec("BEGIN");
        if(identity==Rev1::PublicApplicationId)Cache::VerifyPublicLayout(db);
        if(identity==Rev1::WikiApplicationId)Cache::VerifyWikiLayout(db);
        if(identity==Rev1::AccountCacheApplicationId)Cache::VerifyAccountCacheLayout(db);
        auto check=db.Prepare("PRAGMA quick_check");
        if(!check.Step()||check.Text(0)!="ok"||check.Step()) {
            result.status="Quick check failed";return result;
        }
        auto foreign=db.Prepare("PRAGMA foreign_key_check");
        if(foreign.Step()){result.status="Foreign key check failed";return result;}
        if(cache) {
            struct Entry { const char* label; const char* count; const char* freshness; };
            const Entry entries[]={
                {"Public Vault season","SELECT count(*) FROM public_vault_season",nullptr},
                {"Achievement definitions","SELECT count(*) FROM achievement_definitions","ach_defs"},
                {"Achievement names","SELECT count(*) FROM achievement_names","ach_name_index_verified"},
                {"Achievement categories","SELECT count(*) FROM achievement_categories","ach_groups"},
                {"Skin catalog","SELECT count(*) FROM skins WHERE catalog=1","skin_catalog"},
                {"Fashion skins","SELECT count(*) FROM skins WHERE fashion=1","skin_fashion"},
                {"Commerce mappings","SELECT count(*) FROM commerce_skin_items","commerce_item_map"},
                {"Items","SELECT count(*) FROM reference_items WHERE complete=1","item_cache"},
                {"Item aliases","SELECT count(*) FROM item_name_aliases","item_name_cache"},
                {"Equipment catalog","SELECT count(*) FROM public_upgrade_items","public_upgrades"},
                {"Discovered public items","SELECT count(*) FROM public_item_index","public_item_discovery"},
                {"Verified skin discovery","SELECT count(*) FROM skins WHERE catalog=1","public_skins"},
                {"Public Vault definitions","SELECT count(*) FROM public_vault_objectives","public_vault"},
                {"Ranger pets","SELECT count(*) FROM public_pets","public_pets"},
                {"Revenant legends","SELECT count(*) FROM public_legends","public_legends"},
                {"Profession metadata","SELECT count(*) FROM public_professions",nullptr},
                {"Profession palette mappings","SELECT count(*) FROM public_profession_palettes",nullptr},
                {"Profession weapon skills","SELECT count(*) FROM public_profession_weapon_skills",nullptr},
                {"Skills","SELECT count(*) FROM reference_skills","skill_cache"},
                {"Traits","SELECT count(*) FROM reference_traits","trait_cache"},
                {"Specializations","SELECT count(*) FROM reference_specializations","spec_cache"},
                {"Item stats","SELECT count(*) FROM reference_itemstats","itemstat_cache"},
                {"Dyes","SELECT count(*) FROM reference_dyes","dye_cache"},
                {"Currency definitions","SELECT count(*) FROM native_currencies",nullptr}
            };
            auto fresh=db.Prepare("SELECT saved_at FROM reference_freshness WHERE dataset=?");
            for(const auto& e:entries) {
                DatasetDiagnostic row;
                row.label=e.label;row.records=db.Scalar(e.count);
                if(e.freshness) {
                    fresh.Bind(1,std::string(e.freshness));
                    if(fresh.Step())row.refreshedAt=fresh.Integer(0);
                    fresh.Reset();
                } else if(row.label=="Public Vault season") {
                    row.refreshedAt=db.Scalar("SELECT COALESCE(MAX(verified_at),0) FROM public_vault_season");
                }
                datasets.push_back(std::move(row));
            }
        }
        if(identity==Rev1::WikiApplicationId){
            datasets.push_back({"Wiki event timer starts",db.Scalar("SELECT count(*) FROM wiki_event_starts"),
                db.Scalar("SELECT COALESCE(MAX(saved_at),0) FROM reference_freshness WHERE dataset='wiki_event_timers'")});
            datasets.push_back({"Wiki special event source",db.Scalar("SELECT count(*) FROM wiki_special_event WHERE success>0"),
                db.Scalar("SELECT COALESCE(MAX(success),0) FROM wiki_special_event")});
            datasets.push_back({"Wiki acquisition metadata",db.Scalar("SELECT count(*) FROM wiki_skin_metadata"),0});
            if(db.Scalar("SELECT count(*) FROM sqlite_schema WHERE type='table' AND name='wiki_relationship'"))
                datasets.push_back({"Wiki reference relationships",db.Scalar("SELECT count(*) FROM wiki_relationship"),0});
        }
        if(identity==Rev1::AccountsApplicationId){
            datasets.push_back({"Pending credential updates",db.Scalar("SELECT count(*) FROM credential_link_pending"),0});
            datasets.push_back({"Activity history",db.Scalar("SELECT count(*) FROM activity_history WHERE detached=0"),0});
            datasets.push_back({"Detached activity history",db.Scalar("SELECT count(*) FROM activity_history WHERE detached=1"),0});
            datasets.push_back({"Pending portable login history",db.Scalar("SELECT count(*) FROM activity_pending_logins"),0});
        }
        if(identity==Rev1::AccountCacheApplicationId){
            struct Entry{const char* label;const char* count;const char* stamp;};
            const Entry entries[]={
                {"Achievement progress","SELECT count(*) FROM achievement_progress","SELECT COALESCE(MAX(fetched_at),0) FROM achievement_snapshots"},
                {"Verified achievement progress","SELECT count(*) FROM verified_achievement_progress","SELECT COALESCE(MAX(fetched_at),0) FROM verified_achievement_snapshots"},
                {"Owned skin records","SELECT count(*) FROM owned_skins","SELECT COALESCE(MAX(fetched_at),0) FROM ownership_snapshots"},
                {"Characters","SELECT count(*) FROM character_rows","SELECT COALESCE(MAX(last_updated),0) FROM character_snapshot"},
                {"Native roster characters","SELECT count(*) FROM native_rosters",nullptr},
                {"Inventory scopes","SELECT count(*) FROM native_inventory_scopes",nullptr},
                {"Activity verification scopes","SELECT count(*) FROM activity_scopes","SELECT COALESCE(MAX(success),0) FROM activity_scopes"},
                {"Inventory item locations","SELECT count(*) FROM native_inventory_slots WHERE quantity>0",nullptr},
                {"Zero-count material/Armory observations","SELECT count(*) FROM native_inventory_slots WHERE quantity=0",nullptr},
                {"Delivery coin observations","SELECT count(*) FROM native_delivery_coins","SELECT COALESCE(MAX(observed_us)/1000000,0) FROM native_delivery_coins"},
                {"Guild stash sections","SELECT count(*) FROM native_guild_sections",nullptr},
                {"Equipped bag containers","SELECT count(*) FROM native_character_bags WHERE item_id IS NOT NULL",nullptr},
                {"Empty bag positions","SELECT count(*) FROM native_character_bags WHERE item_id IS NULL",nullptr},
                {"Inventory sockets","SELECT count(*) FROM native_inventory_sockets",nullptr},
                {"Wallet balances","SELECT count(*) FROM native_wallet",nullptr},
                {"Guild banks","SELECT count(*) FROM native_guilds",nullptr},
                {"Guild bank locations","SELECT count(*) FROM native_guild_slots",nullptr},
                {"Clears entries","SELECT count(*) FROM clears_entries","SELECT COALESCE(MAX(fetch_time),0) FROM clears_snapshots"},
                {"Vault objectives","SELECT count(*) FROM vault_objectives","SELECT COALESCE(MAX(fetch_time),0) FROM vault_snapshots"},
            };
            for(const auto& e:entries)datasets.push_back({e.label,db.Scalar(e.count),e.stamp?db.Scalar(e.stamp):0});
        }
        if(identity==Rev1::MarketApplicationId){
            datasets.push_back({"Trading Post item prices",db.Scalar("SELECT count(*) FROM commerce_latest_prices"),
                db.Scalar("SELECT COALESCE(MAX(fetched_at),0) FROM commerce_latest_prices")});
        }
        if(identity==ArtworkIndex::ApplicationId){
            datasets.push_back({"Indexed icon versions",db.Scalar("SELECT count(*) FROM icon_files"),0});
            datasets.push_back({"Icon retry records",db.Scalar("SELECT count(*) FROM icon_failures"),0});
            datasets.push_back({"Wiki preview sources",db.Scalar("SELECT count(*) FROM wiki_preview_sources"),0});
            datasets.push_back({"Indexed Wiki preview files",db.Scalar("SELECT count(*) FROM wiki_preview_files"),0});
            datasets.push_back({"Indexed Wiki currency files",db.Scalar("SELECT count(*) FROM wiki_currency_files"),0});
            datasets.push_back({"Wiki skin failures",db.Scalar("SELECT count(*) FROM wiki_skin_failures"),0});
            datasets.push_back({"Wiki currency failures",db.Scalar("SELECT count(*) FROM wiki_currency_failures"),0});
        }
        db.Exec("COMMIT");
        result.status="Quick check passed";result.healthy=true;
    }catch(const std::exception& e){result.status=e.what();}
    return result;
}
inline CacheDiagnostics InspectStorage(const std::string& root) {
    CacheDiagnostics out;
    if(root.empty())return out;
    const Paths paths(root);
    out.library=InspectDatabase(paths.Library(),NativeLibrary::kApplicationId,NativeLibrary::kSchemaVersion,false,out.datasets);
    out.accounts=InspectDatabase(paths.Accounts(),kAccountRegistryApplicationId,kAccountRegistrySchemaVersion,false,out.datasets);
    out.settings=InspectDatabase(paths.Settings(),Rev1::SettingsApplicationId,Rev1::SchemaVersion,false,out.datasets);
    for(const auto& dir:{paths.ConfigDirectory(),paths.LibraryDirectory(),paths.Portraits(),paths.Fonts()})
        out.durableFileBytes+=ArtworkSize(dir,out.durableFilesComplete);
    const auto primaryBytes=out.library.bytes+out.accounts.bytes+out.settings.bytes;
    if(out.durableFileBytes>=primaryBytes)out.durableFileBytes-=primaryBytes;
    else out.durableFilesComplete=false;
    out.backupBytes=ArtworkSize(paths.base/"backups",out.backupsComplete);
    {
        std::lock_guard<std::mutex> lock(Cache::PublicCacheMutex());
        out.publicCache=InspectDatabase(paths.PublicCache(),Cache::kPublicApplicationId,Cache::kPublicSchemaVersion,true,out.datasets);
    }
    {
        std::lock_guard<std::mutex> lock(Cache::AccountCacheMutex());
        out.accountCache=InspectDatabase(paths.AccountCache(),Rev1::AccountCacheApplicationId,Rev1::AccountCacheSchemaVersion,false,out.datasets);
    }
    out.wikiCache=InspectDatabase(paths.WikiCache(),Rev1::WikiApplicationId,Rev1::SchemaVersion,false,out.datasets);
    out.market=InspectDatabase(paths.MarketCache(),Rev1::MarketApplicationId,Rev1::SchemaVersion,false,out.datasets);
    out.artworkIndex=InspectDatabase(paths.ArtworkCache(),ArtworkIndex::ApplicationId,ArtworkIndex::SchemaVersion,false,out.datasets);
    out.artworkBytes=ArtworkSize(paths.Textures(),out.artworkComplete)+
        ArtworkSize(paths.WikiImages(),out.artworkComplete);
    out.inspectedAt=std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    return out;
}
} // namespace AlterEgo::Storage
