#pragma once
#include "PublicSeedReferences.h"
namespace AlterEgo::PublicSeed {
inline Json StoreGroups(Database::Connection& db,const Json& record){
    const auto stamp=RequestStamp(record);
    const auto catStamp=RequestStamp(record,"category_request_us");
    if(catStamp<stamp)throw std::runtime_error("Invalid group/category timestamps");
    const auto normalized=AchievementNames::NormalizeGroupCatalog(record.at("group_ids"),record.at("groups"),record.at("category_ids"),record.at("categories"),record.value("stable",true));
    Database::Transaction tx(db);
    Cache::StoreGroupObservation(db,normalized.projection,stamp/1000000,normalized.complete);
    tx.Commit();
    return {{"group_ids",normalized.groupIds},{"category_ids",normalized.categoryIds},{"observed_group_ids",normalized.observedGroups},
        {"observed_category_ids",normalized.observedCategories},{"complete",normalized.complete},{"request_us",stamp},{"category_request_us",catStamp}};
}
// Generator-side exclusion check. Full hostile-file schema/field validation
// is a separate loader requirement; a checksum is not authentication.
inline void VerifyLocalExclusions(Database::Connection& db){
    for(const char* table:{"item_name_aliases","wiki_cache_state","wiki_skin_metadata","wiki_preview_sources",
            "wiki_skin_failures","wiki_currency_failures","wiki_special_event","wiki_event_starts",
            "wiki_event_snapshot","wiki_event_phase_evidence","wiki_event_observation","wiki_skin_freshness","public_vault_season","public_catalog_failures","public_reference_failures"}){
        if(db.Scalar((std::string("SELECT count(*) FROM ")+table).c_str())!=0)
            throw std::runtime_error("Local-only data in public candidate");
    }
    if(db.Scalar("SELECT count(*) FROM skins WHERE fashion<>0")!=0||
       db.Scalar("SELECT count(*) FROM reference_freshness WHERE dataset LIKE '%attempt%' OR dataset IN ('skin_fashion','item_name_cache')")!=0)
        throw std::runtime_error("Local-only freshness or membership in public candidate");
}
}
