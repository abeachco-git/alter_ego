#pragma once
#include "PublicSeedReferences.h"
namespace AlterEgo::PublicSeed {
inline Json StoreGroups(Database::Connection& db,const Json& record){
    const auto stamp=RequestStamp(record);
    const auto catStamp=RequestStamp(record,"category_request_us");
    if(catStamp<stamp)throw std::runtime_error("Invalid group/category timestamps");
    const auto& groups=record.at("groups");const auto& categories=record.at("categories");
    const auto& groupIds=record.at("group_ids");const auto& categoryIds=record.at("category_ids");
    AchievementNames::ValidateCatalogIdentities<std::string>(groupIds,groups);
    AchievementNames::ValidateCatalogIdentities<uint32_t>(categoryIds,categories);
    AchievementNames::ValidateGroupCatalog(groups,categories);
    Json groupRows=groups,categoryRows=Json::object();
    std::stable_sort(groupRows.begin(),groupRows.end(),[](const Json& a,const Json& b){return a.value("order",0)<b.value("order",0);});
    for(const auto& row:categories){
        auto id=AchievementNames::Id(row.at("id"));
        categoryRows[std::to_string(id)]={{"id",id},{"name",row.at("name")},{"description",row.value("description",std::string{})},
            {"order",row.value("order",0)},{"icon_url",row.value("icon",std::string{})},{"achievements",row.at("achievements")}};
    }
    Database::Transaction tx(db);
    Cache::WriteCatalogRows(db,Cache::AchievementDataset::Groups,{{"groups",groupRows},{"categories",categoryRows}});
    PublicCatalog::Mark(db,"ach_groups",stamp/1000000);
    tx.Commit();
    return {{"group_ids",groupIds},{"category_ids",categoryIds},{"request_us",stamp},{"category_request_us",catStamp}};
}
// Generator-side exclusion check. Full hostile-file schema/field validation
// is a separate loader requirement; a checksum is not authentication.
inline void VerifyLocalExclusions(Database::Connection& db){
    for(const char* table:{"item_name_aliases","wiki_cache_state","wiki_skin_metadata","wiki_preview_sources",
            "wiki_skin_failures","wiki_currency_failures","wiki_special_event","wiki_event_starts",
            "wiki_event_snapshot","wiki_skin_freshness","public_vault_season"}){
        if(db.Scalar((std::string("SELECT count(*) FROM ")+table).c_str())!=0)
            throw std::runtime_error("Local-only data in public candidate");
    }
    if(db.Scalar("SELECT count(*) FROM skins WHERE fashion<>0")!=0||
       db.Scalar("SELECT count(*) FROM reference_freshness WHERE dataset LIKE '%attempt%' OR dataset IN ('skin_fashion','item_name_cache')")!=0)
        throw std::runtime_error("Local-only freshness or membership in public candidate");
}
}
