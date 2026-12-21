#pragma once
// Startup-only cache maintenance. No live invalidation, API calls or durable
// database writes. Archive known cache sources before ordinary cache loading.
#include "CacheDatabase.h"
#include "WikiCacheSchema.h"
#include "CachePathGuard.h"
#include <array>
#include <algorithm>

namespace AlterEgo::Storage {
enum class CacheOperation { All, Artwork, Characters, AccountProgress, AchievementCatalog, PublicCatalog, Inventory, Market, ArtworkIndex };
inline const char* OperationName(CacheOperation op) {
    switch(op) {
    case CacheOperation::All: return "all";
    case CacheOperation::Artwork: return "artwork";
    case CacheOperation::Characters: return "characters";
    case CacheOperation::AccountProgress: return "account-progress";
    case CacheOperation::AchievementCatalog: return "achievement-catalog";
    case CacheOperation::PublicCatalog: return "public-catalog";
    case CacheOperation::Inventory: return "inventory";
    case CacheOperation::Market: return "market";
    case CacheOperation::ArtworkIndex: return "artwork-index";
    }
    throw std::runtime_error("Unknown cache operation");
}
inline constexpr std::array<CacheOperation,9> kCacheOperations={
    CacheOperation::All,CacheOperation::Artwork,CacheOperation::Characters,
    CacheOperation::AccountProgress,CacheOperation::AchievementCatalog,CacheOperation::PublicCatalog,CacheOperation::Inventory,CacheOperation::Market,CacheOperation::ArtworkIndex
};
inline std::optional<CacheOperation> ParseCacheOperation(const std::string& name) {
    for(auto op:kCacheOperations)if(name==OperationName(op))return op;
    return std::nullopt;
}
inline bool MaintenancePending(const std::string& root) {
    if(root.empty())return false;
    std::error_code ec;
    return std::filesystem::exists(Paths(root).CacheMaintenanceRequest(),ec);
}
inline bool ScheduleMaintenance(const std::string& root,CacheOperation op,std::string& error) {
    namespace fs=std::filesystem;
    try {
        if(root.empty())throw std::runtime_error("Missing data directory");
        const Paths paths(root);
        fs::create_directories(paths.base);
        const auto base=fs::canonical(paths.base);
        CheckMaintenancePath(base,"config");
        fs::create_directories(paths.ConfigDirectory());
        CheckMaintenancePath(base,"config/cache-maintenance-request");
        // A directory is an exclusive reservation; don't overwrite an existing
        // request. A crash before writing a valid operation fails closed.
        if(!fs::create_directory(paths.CacheMaintenanceRequest()))
            throw std::runtime_error("A maintenance request already exists");
        try {
            WriteMigrationBytes(paths.CacheMaintenanceRequest()/"operation",OperationName(op));
        }catch(...) {
            // Only remove the marker created by this operation, never config/.
            std::error_code ec;
            fs::remove(paths.CacheMaintenanceRequest()/"operation",ec);
            fs::remove(paths.CacheMaintenanceRequest(),ec);
            throw;
        }
        error.clear();return true;
    }catch(const std::exception& e){error=e.what();return false;}
}
struct MaintenanceResult { bool attempted=false,success=false; std::string message; bool publicReset=false; };

namespace MaintenanceDetail {
namespace fs=std::filesystem;
struct Archive {
    fs::path base,destination;
    size_t moved=0;
    void Move(const fs::path& relative) {
        CheckMaintenancePath(base,relative);
        const auto src=base/relative;
        if(!fs::exists(src))return;
        const auto dest=destination/relative;
        fs::create_directories(dest.parent_path());
        fs::rename(src,dest);
        ++moved;
    }
    template<class Match> void Files(const fs::path& relative,Match match) {
        if(!relative.empty())CheckMaintenancePath(base,relative);
        const auto dir=base/relative;
        if(!fs::exists(dir))return;
        std::vector<fs::path> names;
        for(const auto& entry:fs::directory_iterator(dir)) {
            if(match(entry.path().filename().u8string()))names.push_back(entry.path().filename());
        }
        for(const auto& name:names)Move(relative/name);
    }
};
inline void ArtworkIndexFiles(Archive& a) {
    for(const auto* name:{"cache/artwork.db","cache/artwork.db-wal","cache/artwork.db-shm","cache/artwork.db-journal"})
        CheckMaintenancePath(a.base,name);
    for(const auto* name:{"cache/artwork.db","cache/artwork.db-wal","cache/artwork.db-shm","cache/artwork.db-journal"})
        a.Move(name);
}
inline void Artwork(Archive& a) {
    const Paths paths(a.base.u8string());
    ArtworkIndexFiles(a);
    a.Move(paths.Textures().lexically_relative(a.base));
    auto image=[](const std::string& name){
        const auto dot=name.find_last_of('.');
        if(dot==std::string::npos)return false;
        const auto ext=name.substr(dot);
        return ext==".png"||ext==".jpg"||ext==".jpeg"||
            (name.size()>13&&name.compare(name.size()-13,13,".preview.json")==0);
    };
    a.Files(paths.WikiImages().lexically_relative(a.base),image);
}
inline void InvalidateDatabase(const fs::path& path,CacheOperation op) {
    if(!fs::exists(path))return;
    std::lock_guard<std::mutex> lock(Cache::PublicCacheMutex());
    Cache::PublicCacheConnection db(path.u8string(),Database::Connection::OpenMode::Existing);
    Database::Transaction tx(db);
    switch(op) {
    case CacheOperation::AchievementCatalog:
        db.Exec("DELETE FROM achievement_names;"
                "DELETE FROM achievement_definitions; DELETE FROM achievement_groups; DELETE FROM achievement_categories;"
                "DELETE FROM reference_record_watermarks WHERE dataset='achievement-definitions';"
                "DELETE FROM reference_freshness WHERE dataset IN ('ach_name_index','ach_name_index_verified','ach_defs','ach_groups');");break;
    case CacheOperation::PublicCatalog:
        // Item identities are shared by metadata and Commerce. Invalidate them
        // together; account ownership remains independent of catalog records.
        db.Exec("DELETE FROM public_additional_snapshots; DELETE FROM reference_freshness WHERE dataset GLOB 'public_additional_*_attempt'; DELETE FROM public_vault_season; DELETE FROM public_item_index; DELETE FROM public_upgrade_items; DELETE FROM public_vault_objectives; DELETE FROM public_pets; DELETE FROM public_legends; DELETE FROM public_professions; DELETE FROM reference_freshness WHERE dataset GLOB 'public_profession_*';"
                "DELETE FROM reference_freshness WHERE dataset IN ('public_upgrades','public_upgrades_attempt','public_vault','public_vault_attempt','public_pets','public_pets_attempt','public_legends','public_legends_attempt','public_stats','public_stats_attempt','public_dyes','public_dyes_attempt','public_item_discovery','public_item_discovery_attempt','public_skins','public_skins_attempt');"
                "DELETE FROM commerce_skin_items; DELETE FROM commerce_item_name_ids; DELETE FROM commerce_vendor_prices; DELETE FROM public_catalog_failures; DELETE FROM public_reference_failures;"
                "DELETE FROM item_name_aliases; DELETE FROM reference_items; DELETE FROM skins; DELETE FROM native_item_flags; DELETE FROM native_currencies;"
                "DELETE FROM reference_specializations; DELETE FROM reference_traits; DELETE FROM reference_skills;"
                "DELETE FROM reference_itemstats; DELETE FROM reference_dyes; DELETE FROM reference_metadata_snapshots; DELETE FROM reference_record_watermarks WHERE dataset<>'achievement-definitions';"
                "DELETE FROM reference_freshness WHERE dataset IN ('spec_cache','trait_cache','skill_cache','itemstat_cache','dye_cache',"
                "'item_cache','item_name_cache','skin_catalog','skin_fashion','commerce_item_map');");break;
    default: throw std::runtime_error("Invalid selective operation");
    }
    db.Verify();tx.Commit();
}
inline bool PrivateOperation(CacheOperation op){
    return op==CacheOperation::Characters||op==CacheOperation::Inventory||op==CacheOperation::AccountProgress;
}
inline void InvalidateAccountDatabase(const fs::path& path,CacheOperation op){
    if(!fs::exists(path))return;
    std::lock_guard<std::mutex> lock(Cache::AccountCacheMutex());
    Cache::AccountCacheConnection db(path.u8string(),Database::Connection::OpenMode::Existing);
    Database::Transaction tx(db);
    switch(op){
    case CacheOperation::Characters:
        db.Exec("DELETE FROM character_rows; DELETE FROM character_snapshot;"
                "DELETE FROM native_inventory_scopes WHERE scope IN ('Roster','Bags','Equipment'); DELETE FROM native_roster_state;"
                "DELETE FROM private_live_storage_coverage WHERE scope='Bags'; DELETE FROM private_live_storage_values WHERE scope='Bags'; DELETE FROM cache_character_identity_state; DELETE FROM private_observation_snapshots WHERE character<>'';"
                "DELETE FROM activity_scopes WHERE character<>'';");break;
    case CacheOperation::Inventory:
        // Retain the roster, account profile, independent character projections and public catalogs.
        db.Exec("DELETE FROM native_inventory_scopes WHERE scope NOT IN ('Roster','Account profile'); DELETE FROM native_wallet; DELETE FROM native_wallet_live_coverage;"
                "DELETE FROM private_live_armory_members; DELETE FROM private_live_armory_extent; DELETE FROM private_live_material_values; DELETE FROM private_live_storage_coverage; DELETE FROM private_live_storage_values; DELETE FROM native_guild_access; DELETE FROM native_guilds;"
                "DELETE FROM activity_scopes WHERE scope IN ('Bags','Equipment','Bank','Shared inventory','Materials','Legendary Armory');"
                "DELETE FROM private_observation_snapshots WHERE field IN ('equipment_physical','equipment_physical_summary','bags_discovery');");break;
    case CacheOperation::AccountProgress:
        db.Exec("DELETE FROM achievement_snapshots; DELETE FROM verified_achievement_snapshots; DELETE FROM ownership_snapshots; DELETE FROM clears_snapshots; DELETE FROM vault_snapshots; DELETE FROM private_observation_snapshots WHERE character=''; DELETE FROM native_inventory_scopes WHERE scope='Account profile';");break;
    default:throw std::runtime_error("Invalid private cache operation");
    }
    db.Verify();tx.Commit();
}
} // namespace MaintenanceDetail

// Invoke once before any subsystem opens the cache or starts a worker. The
// request is consumed before mutation; partial failures are reported, not
// silently retried against data rebuilt later in the same session.
inline MaintenanceResult RunStartupMaintenance(const std::string& root) {
    namespace fs=std::filesystem;
    MaintenanceResult result;
    if(!MaintenancePending(root))return result;
    result.attempted=true;
    try {
        const Paths paths(root);
        const auto base=fs::canonical(paths.base);
        CheckMaintenancePath(base,"config/cache-maintenance-request/operation");
        const auto op=ParseCacheOperation(ReadMigrationBytes(paths.CacheMaintenanceRequest()/"operation"));
        if(!op)throw std::runtime_error("Invalid maintenance request");
        CheckMaintenancePath(base,"backups/cache-quarantine");
        fs::create_directories(paths.CacheQuarantine());
        fs::path destination;
        for(unsigned n=0;n<100;++n) {
            const auto candidate=paths.CacheQuarantine()/("cache-"+std::to_string(
                std::chrono::system_clock::now().time_since_epoch().count())+"-"+std::to_string(n));
            if(fs::create_directory(candidate)){destination=candidate;break;}
        }
        if(destination.empty())throw std::runtime_error("Cannot allocate cache quarantine");
        fs::rename(paths.CacheMaintenanceRequest(),destination/"request");
        MaintenanceDetail::Archive archive{base,destination};
        try {
            if(*op==CacheOperation::All) {
                // Atomic rename of the canonical cache, including any SQLite
                // rollback/WAL sidecars. Never open a corrupt DB to clear it.
                archive.Move("cache");
            } else if(*op==CacheOperation::Market) {
                // Startup only: quarantine the classified file and its recovery
                // sidecars; no public/private DB is opened or changed.
                for(const auto* name:{"cache/market.db","cache/market.db-wal","cache/market.db-shm","cache/market.db-journal"})
                    CheckMaintenancePath(base,name);
                for(const auto* name:{"cache/market.db","cache/market.db-wal","cache/market.db-shm","cache/market.db-journal"})
                    archive.Move(name);
            } else if(MaintenanceDetail::PrivateOperation(*op)){
                CheckMaintenancePath(base,paths.AccountCache().lexically_relative(paths.base));
                MaintenanceDetail::InvalidateAccountDatabase(paths.AccountCache(),*op);
            } else if(*op==CacheOperation::ArtworkIndex) {
                MaintenanceDetail::ArtworkIndexFiles(archive);
            } else if(*op==CacheOperation::Artwork) {
                CheckMaintenancePath(base,paths.RetiredPublicCache().lexically_relative(paths.base));
                if(fs::exists(paths.RetiredPublicCache())){
                    CheckMaintenancePath(base,paths.RetiredArtworkReset().lexically_relative(paths.base));
                    fs::create_directory(paths.RetiredArtworkReset());
                }
                MaintenanceDetail::Artwork(archive);
            } else {
                CheckMaintenancePath(base,paths.PublicCache().lexically_relative(paths.base));
                MaintenanceDetail::InvalidateDatabase(paths.PublicCache(),*op);
                if(*op==CacheOperation::PublicCatalog){
                    try{
                        CheckMaintenancePath(base,paths.WikiCache().lexically_relative(paths.base));
                        if(fs::exists(paths.WikiCache())){
                            Cache::WikiCacheConnection db(paths.WikiCache().u8string(),Database::Connection::OpenMode::Existing);
                            Database::Transaction tx(db);
                            db.Exec("DELETE FROM wiki_special_event; DELETE FROM wiki_event_starts; DELETE FROM wiki_event_snapshot;"
                                    "DELETE FROM wiki_event_phase_evidence; DELETE FROM wiki_event_observation;"
                                    "DELETE FROM wiki_event_classification; DELETE FROM reference_freshness;");
                            db.Verify();tx.Commit();
                        }
                    }catch(const std::exception& e){
                        throw std::runtime_error(std::string("ArenaNet maintenance completed; Wiki maintenance incomplete: ")+e.what());
                    }
                }
            }
            result.success=true;
            result.publicReset=*op==CacheOperation::All||*op==CacheOperation::PublicCatalog;
            result.message="Cache maintenance completed. Normal fetches will rebuild missing data. ";
        }catch(const std::exception& e) {
            result.message=std::string("Cache maintenance incomplete: ")+e.what()+". Previously moved files were preserved. ";
        }
        result.message+="Quarantine: "+destination.u8string();
        try{WriteMigrationBytes(destination/"result.txt",result.message);}catch(...){}
    }catch(const std::exception& e){result.message=std::string("Cache maintenance not completed: ")+e.what();}
    return result;
}
} // namespace AlterEgo::Storage
