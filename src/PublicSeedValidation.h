#pragma once
// First hostile-file boundary, shared by the portable verifier and future
// bootstrap. No destination database or runtime publication is touched here.
// Checksum integrity and externally qualified authenticity are separate gates.
#include "PublicSeedGroups.h"
#include "SeedChecksum.h"
#include <fstream>
#include <atomic>
namespace AlterEgo::PublicSeed {
inline void RequireSeed(bool ok,const char* reason){
    if(!ok)throw std::runtime_error(reason);
}
inline void ExactKeys(const Json& obj,std::initializer_list<const char*> keys){
    RequireSeed(obj.is_object()&&obj.size()==keys.size(),"Unexpected manifest fields");
    for(auto key:keys)RequireSeed(obj.contains(key),"Missing manifest field");
}
inline bool HexDigest(const Json& v){
    if(!v.is_string())return false;
    const auto& s=v.get_ref<const std::string&>();
    return s.size()==64&&std::all_of(s.begin(),s.end(),[](char c){return(c>='0'&&c<='9')||(c>='a'&&c<='f');});
}
inline void VerifyExactSchema(Database::Connection& db){
    Database::Connection expected(":memory:",Database::Connection::OpenMode::Create);
    Database::Migrate(expected,Cache::kPublicApplicationId,Cache::kPublicSchemaVersion,Cache::CreatePublicCacheSchema);
    constexpr auto sql="SELECT type,name,tbl_name,coalesce(sql,'') FROM sqlite_schema ORDER BY type,name";
    auto actual=db.Prepare(sql),canonical=expected.Prepare(sql);
    while(canonical.Step()){
        RequireSeed(actual.Step(),"Missing seed schema object");
        for(int i=0;i<4;++i)RequireSeed(actual.Text(i)==canonical.Text(i),"Unexpected seed schema object");
    }
    RequireSeed(!actual.Step(),"Extra seed schema object");
}
inline std::set<uint32_t> SeedIds(const Json& rows,bool zero=false,bool empty=false){
    RequireSeed(rows.is_array()&&rows.size()<=MaxItems&&(empty||!rows.empty()),"Invalid manifest IDs");
    std::set<uint32_t> out;
    for(const auto& v:rows){
        auto id=Cache::ReferenceId(v);
        RequireSeed((zero||id!=0)&&out.insert(id).second,"Invalid manifest ID");
    }
    return out;
}
inline void MatchIds(Database::Connection& db,const char* sql,std::set<uint32_t> ids){
    auto q=db.Prepare(sql);
    while(q.Step()){
        auto id=q.Integer(0);
        RequireSeed(id>=0&&id<=UINT32_MAX&&ids.erase(static_cast<uint32_t>(id))==1,"Unexpected stored seed ID");
    }
    RequireSeed(ids.empty(),"Missing stored seed ID");
}
inline void MatchStrings(Database::Connection& db,const char* sql,std::set<std::string> ids){
    auto q=db.Prepare(sql);
    while(q.Step())RequireSeed(ids.erase(q.Text(0))==1,"Unexpected stored string ID");
    RequireSeed(ids.empty(),"Missing stored string ID");
}
inline void VerifyWatermarks(Database::Connection& db,const char* key,std::set<uint32_t> ids,int64_t first,int64_t last){
    auto q=db.Prepare("SELECT id,request_at FROM reference_record_watermarks WHERE dataset=?");
    q.Bind(1,std::string(key));
    while(q.Step()){
        const auto id=q.Integer(0),stamp=q.Integer(1);
        RequireSeed(id>=0&&id<=UINT32_MAX&&ids.erase(static_cast<uint32_t>(id))==1,"Unexpected seed watermark ID");
        RequireSeed(stamp>=first&&stamp<=last,"Seed watermark outside observation window");
    }
    RequireSeed(ids.empty(),"Missing seed watermark");
}
inline void FreshAt(Database::Connection& db,const std::string& key,int64_t first,int64_t last){
    auto q=db.Prepare("SELECT saved_at FROM reference_freshness WHERE dataset=?");
    q.Bind(1,key);
    RequireSeed(q.Step()&&q.Integer(0)>=first/1000000&&q.Integer(0)<=last/1000000,"Invalid seed dataset freshness");
}
inline void SnapshotAt(Database::Connection& db,const char* key,int64_t first,int64_t last){
    auto q=db.Prepare("SELECT captured_at FROM reference_metadata_snapshots WHERE dataset=?");
    q.Bind(1,std::string(key));
    RequireSeed(q.Step()&&q.Integer(0)>=first&&q.Integer(0)<=last,"Invalid seed snapshot timestamp");
}
// Validate stored item observations without constructing an entire catalog in
// memory. Use the same optional-field and upgrade classification as admission.
inline void VerifyStoredItems(Database::Connection& db){
    auto q=db.Prepare(R"SQL(
SELECT i.id,i.type,i.default_skin,i.details,i.optional_metadata,
       f.account_bound,f.soulbound,f.bind_on_use,u.kind
FROM reference_items i JOIN native_item_flags f ON f.item_id=i.id
LEFT JOIN public_upgrade_items u ON u.id=i.id
ORDER BY i.id
)SQL");
    while(q.Step()){
        Json row={{"id",q.Integer(0)},{"type",q.Text(1)}};
        (void)ReferenceExtras::Unsigned(Json(q.Integer(2)));
        if(!q.IsNull(3)){
            auto details=Untrusted::Parse(q.Text(3),Untrusted::PublicApi);
            RequireSeed(details.is_object(),"Invalid stored item details");
            row["details"]=std::move(details);
        }
        RequireSeed(!q.IsNull(4),"Missing stored item source flags");
        auto extras=Untrusted::Parse(q.Text(4),Untrusted::PublicApi);
        RequireSeed(extras.is_object()&&extras==ReferenceExtras::ProjectItem(extras),"Invalid stored item optional metadata");
        const auto flags=NativeInventory::ParseFlags(extras.at("flags"));
        RequireSeed(q.Integer(5)==int(flags.accountBound)&&q.Integer(6)==int(flags.soulbound)&&
                    q.Integer(7)==int(flags.bindOnUse),"Inconsistent stored item binding flags");
        const auto kind=PublicCatalog::Kind(row);
        RequireSeed(kind.empty()?q.IsNull(8):(!q.IsNull(8)&&q.Text(8)==kind),"Inconsistent stored upgrade kind");
    }
}
inline void VerifyStoredCommerce(Database::Connection& db){
    // The market opening index is not persisted. Validate exact mapped-name
    // membership and ordinal structure, not an invented complete market index.
    RequireSeed(db.Scalar("SELECT count(*) FROM commerce_item_name_ids n WHERE NOT EXISTS(SELECT 1 FROM commerce_skin_items c WHERE c.item_id=n.item_id)")==0,
                "Unexpected Commerce name membership");
    RequireSeed(db.Scalar("SELECT count(*) FROM commerce_skin_items c WHERE NOT EXISTS(SELECT 1 FROM commerce_item_name_ids n WHERE n.item_id=c.item_id)")==0,
                "Missing Commerce name membership");
    RequireSeed(db.Scalar("SELECT count(*) FROM (SELECT skin_id FROM commerce_skin_items GROUP BY skin_id HAVING min(ordinal)<>0 OR max(ordinal)<>count(*)-1)")==0,
                "Invalid Commerce mapping ordinals");
    RequireSeed(db.Scalar("SELECT count(*) FROM commerce_vendor_prices WHERE copper>2147483647")==0,
                "Out of range Commerce vendor value");
}
inline void VerifyStoredCompanions(Database::Connection& db){
    RequireSeed(db.Scalar("SELECT count(*) FROM public_pets p WHERE (p.skills_known=0 AND EXISTS(SELECT 1 FROM public_pet_skills s WHERE s.pet_id=p.id)) OR length(CAST(p.description AS BLOB))>8192")==0,
                "Invalid stored pet evidence");
    RequireSeed(db.Scalar("SELECT count(*) FROM public_legends l WHERE l.swap_skill>4294967295 OR (l.utilities_known=0 AND EXISTS(SELECT 1 FROM public_legend_utilities u WHERE u.code=l.code))")==0,
                "Invalid stored legend evidence");
    RequireSeed(db.Scalar("SELECT count(*) FROM (SELECT pet_id FROM public_pet_skills GROUP BY pet_id HAVING min(ordinal)<>0 OR max(ordinal)<>count(*)-1 OR count(*)>64)")==0,
                "Invalid stored pet skill ordinals");
    RequireSeed(db.Scalar("SELECT count(*) FROM (SELECT code FROM public_legend_utilities GROUP BY code HAVING min(ordinal)<>0 OR max(ordinal)<>count(*)-1 OR count(*)>64)")==0,
                "Invalid stored legend utility ordinals");
}
// Validate ordered source children before readers normalize their ordinals.
inline void VerifyChildOrdinals(Database::Connection& db,const char* table,const char* owner,size_t bound){
    // All identifiers come from the fixed call sites below, never a candidate.
    const auto sql=std::string("SELECT count(*) FROM (SELECT ")+owner+" FROM "+table+
        " GROUP BY "+owner+" HAVING min(ordinal)<>0 OR max(ordinal)<>count(*)-1 OR count(*)>"+std::to_string(bound)+")";
    RequireSeed(db.Scalar(sql.c_str())==0,"Invalid stored child ordinals");
}
inline void VerifyStoredReferenceRows(Database::Connection& db){
    for(bool skill:{false,true}){
        auto q=db.Prepare(skill?"SELECT facts,optional_metadata FROM reference_skills":"SELECT facts,optional_metadata FROM reference_traits");
        while(q.Step()){
            if(!q.IsNull(0)){
                const auto facts=Untrusted::Parse(q.Text(0),Untrusted::PublicApi);
                // Ordinary and contextual facts share the bounded heterogeneous
                // fact-object shape; do not invent a schema for individual types.
                (void)ReferenceExtras::Project(Json{{"traited_facts",facts}},skill);
                RequireSeed(facts.is_array(),"Invalid stored reference facts");
            }
            if(!q.IsNull(1)){
                const auto extras=Untrusted::Parse(q.Text(1),Untrusted::PublicApi);
                RequireSeed(extras.is_object()&&!extras.empty()&&extras==ReferenceExtras::Project(extras,skill),
                    "Invalid stored reference extras");
            }
        }
    }
    RequireSeed(db.Scalar("SELECT count(*) FROM reference_traits WHERE tier NOT BETWEEN 0 AND 2147483647 OR \"order\" NOT BETWEEN 0 AND 2147483647")==0,"Invalid stored trait position");
    RequireSeed(db.Scalar("SELECT count(*) FROM reference_skills WHERE specialization NOT BETWEEN 0 AND 4294967295")==0,"Invalid stored skill specialization");
    for(const char* table:{"reference_specializations_minor_traits","reference_specializations_major_traits"}){
        VerifyChildOrdinals(db,table,"id",256);
        const auto sql=std::string("SELECT count(*) FROM ")+table+" WHERE value NOT BETWEEN 0 AND 4294967295";
        RequireSeed(db.Scalar(sql.c_str())==0,"Invalid stored specialization trait");
    }
    VerifyChildOrdinals(db,"reference_skills_professions","id",256);
    VerifyChildOrdinals(db,"reference_itemstats_attributes","id",128);
    RequireSeed(db.Scalar("SELECT count(*) FROM reference_itemstats_attributes WHERE value='' OR length(CAST(value AS BLOB))>512")==0,"Invalid stored stat attribute");
    VerifyChildOrdinals(db,"reference_dye_categories","id",256);
    for(const auto& row:Cache::ReadReferenceRows(db,Cache::ReferenceDataset::Dyes)){
        for(const char* key:{"base","cloth","leather","metal"})
            for(size_t i=0;i<3;++i)(void)Cache::ReferenceChannel(row,key,i);
        (void)ReferenceExtras::ProjectDye(row);
    }
}
inline void VerifyStoredProfessionRows(Database::Connection& db){
    for(const char* table:{"public_profession_specs","public_profession_palettes","public_profession_flags","public_profession_skills","public_profession_training"})
        VerifyChildOrdinals(db,table,"profession",65536);
    for(const char* table:{"public_profession_weapon_flags","public_profession_weapon_skills"})
        VerifyChildOrdinals(db,table,"profession,weapon",65536);
    VerifyChildOrdinals(db,"public_profession_training_steps","profession,training_ordinal",65536);
    auto rows=db.Prepare("SELECT id FROM public_professions");
    while(rows.Step()){
        const auto name=rows.Text(0);
        RequireSeed(ProfessionMetadata::Read(db,name).has_value(),"Invalid stored profession");
        (void)ProfessionMetadata::ReadExtras(db,name);
    }
}
inline void VerifyStoredSkinRows(Database::Connection& db){
    for(const char* table:{"skin_flags","skin_restrictions"})VerifyChildOrdinals(db,table,"skin_id",256);
    VerifyChildOrdinals(db,"skin_dye_materials","skin_id",4);
    VerifyChildOrdinals(db,"skin_dye_slots","skin_id,field,variant",4);
    RequireSeed(db.Scalar("SELECT count(*) FROM skins WHERE type='' OR dye_slot_count NOT BETWEEN 0 AND 4")==0,"Invalid stored skin definition");
    RequireSeed(db.Scalar("SELECT count(*) FROM skin_extra_snapshots s WHERE field='default_dyes' AND NOT EXISTS(SELECT 1 FROM skin_dye_layouts l WHERE l.skin_id=s.skin_id AND l.field=s.field AND l.variant='')")==0,"Missing stored default dye layout");
    auto ids=db.Prepare("SELECT DISTINCT skin_id FROM skin_extra_snapshots ORDER BY skin_id");
    while(ids.Step()){
        const auto extras=Cache::ReadSkinExtras(db,Cache::ReferenceId(Json(ids.Integer(0))));
        for(const auto& [key,value]:extras.items()){
            if(key=="default_dyes")RequireSeed(value==Cache::SkinDyeSlots(value),"Invalid stored default dyes");
            else if(key=="dye_overrides")RequireSeed(value==Cache::SkinDyeOverrides(value),"Invalid stored dye overrides");
            else RequireSeed(value==Cache::SkinText(value),"Invalid stored skin extra text");
        }
    }
}
inline void VerifyStoredAchievementRows(Database::Connection& db){
    for(const char* table:{"achievement_tiers","achievement_rewards"})VerifyChildOrdinals(db,table,"id",4096);
    for(const char* table:{"achievement_definition_flags","achievement_prerequisites","achievement_bits"})
        VerifyChildOrdinals(db,table,"id",65536);
    const auto rows=Cache::ReadCatalogRows(db,Cache::AchievementDataset::Definitions,0);
    for(const auto& [key,row]:rows.items()){
        // An empty top-level type represents an unreported classification.
        // Identity and the independent tier/reward/bit constraints still apply.
        RequireSeed(AchievementNames::Id(row.at("id"))==Cache::CatalogId(key)&&row.at("type").is_string(),
            "Invalid stored achievement identity/type");
        (void)AchievementDefinitions::Nonnegative(row.at("max_count"));
        (void)AchievementDefinitions::Nonnegative(row.at("total_ap"));
        (void)AchievementDefinitions::ExtraFields(row);
        if(row.contains("bits"))RequireSeed(row.at("bits")==AchievementDefinitions::ProjectBits(row.at("bits"),false),"Invalid stored achievement bits");
        for(const auto& id:row.at("prerequisites"))(void)AchievementNames::Id(id);
    }
}
inline void VerifyStoredGroupRows(Database::Connection& db,bool complete){
    RequireSeed(db.Scalar("SELECT count(*) FROM (SELECT count(*) n,min(ordinal) first,max(ordinal) last,count(DISTINCT ordinal) distinct_count FROM achievement_groups) WHERE first<>0 OR last<>n-1 OR distinct_count<>n")==0,"Invalid stored group ordinals");
    VerifyChildOrdinals(db,"achievement_group_categories","group_id",65536);
    VerifyChildOrdinals(db,"achievement_category_members","category_id",65536);
    const auto stored=Cache::ReadCatalogRows(db,Cache::AchievementDataset::Groups,0);
    auto categories=Json::array();
    for(const auto& [key,row]:stored.at("categories").items()){
        RequireSeed(AchievementNames::Id(row.at("id"))==Cache::CatalogId(key),"Invalid stored category identity");
        auto api=row;api["icon"]=api.at("icon_url");api.erase("icon_url");categories.push_back(std::move(api));
    }
    const auto projected=AchievementNames::ProjectGroupCatalog(stored.at("groups"),categories,complete);
    RequireSeed(projected.at("groups")==stored.at("groups")&&projected.at("categories")==stored.at("categories"),"Invalid stored achievement group/category projection");
}
inline constexpr const char* FullSeedScope="public-reference-catalogs";
inline constexpr const char* StandardSeedScope="public-reference-catalogs-standard";
inline bool ExcludedCatalog(const Json& row){return row==Json{{"excluded",true}};}
inline void VerifySeedCoverage(Database::Connection& db,const Json& coverage,bool standard=false){
    static constexpr std::array<const char*,14> baseKeys{{"items","pets","legends","professions","currencies","vault","skills","traits","specializations","itemstats","colors","skins","achievements","achievement_groups"}};
    RequireSeed(coverage.is_object()&&coverage.size()==baseKeys.size()+AdditionalCatalog::Datasets.size(),"Unexpected manifest coverage fields");
    for(const auto* key:baseKeys)RequireSeed(coverage.contains(key),"Missing manifest coverage field");
    for(const auto* key:AdditionalCatalog::Datasets)RequireSeed(coverage.contains(key),"Missing additional manifest coverage field");
    std::set<std::string> fresh;
    std::set<std::string> snapshots,watermarks;
    auto item=coverage.at("items");
    if(!item.is_null()){
    ExactKeys(item,{"ids","observed_ids","complete","opened_us","closed_us"});
    RequireSeed(item.at("complete").is_boolean(),"Invalid item completeness");
    const bool itemsComplete=item.at("complete").get<bool>();
    const auto first=RequestStamp(item,"opened_us"),last=RequestStamp(item,"closed_us");
    RequireSeed(first<=last,"Invalid item window");
    const auto expectedItems=SeedIds(item.at("ids"));auto items=SeedIds(item.at("observed_ids"),false,true);
    RequireSeed(std::includes(expectedItems.begin(),expectedItems.end(),items.begin(),items.end())&&(!itemsComplete||items==expectedItems),"Invalid item coverage claim");
    MatchIds(db,"SELECT id FROM public_item_index",expectedItems);
    MatchIds(db,"SELECT id FROM reference_items WHERE complete=1 AND type<>''",items);
    MatchIds(db,"SELECT id FROM reference_items",items);
    RequireSeed(db.Scalar("SELECT count(*) FROM reference_items WHERE partial_name_us IS NOT NULL")==0,"Local partial-name evidence in seed");
    MatchIds(db,"SELECT item_id FROM native_item_flags WHERE account_bound IN (0,1) AND soulbound IN (0,1) AND bind_on_use IN (0,1)",items);
    RequireSeed(db.Scalar("SELECT count(*) FROM native_item_flags")==static_cast<int64_t>(items.size()),"Invalid item flags");
    auto time=db.Prepare("SELECT min(verified_at),max(verified_at) FROM reference_items");
    RequireSeed(time.Step()&&(items.empty()||(time.Integer(0)>=first&&time.Integer(1)<=last)),"Item timestamp outside scan");
    VerifyWatermarks(db,"native_item_flags",items,first,last);
    RequireSeed(db.Scalar("SELECT count(*) FROM reference_items i JOIN reference_record_watermarks w ON w.dataset='native_item_flags' AND w.id=i.id WHERE w.request_at<>i.verified_at")==0,"Inconsistent item source stamp");
    if(!items.empty()){FreshAt(db,"item_cache",first,last);SnapshotAt(db,"item_cache",first,last);fresh.insert("item_cache");snapshots.insert("item_cache");watermarks.insert("native_item_flags");}
    if(itemsComplete){
        FreshAt(db,"public_item_discovery",last,last);FreshAt(db,"public_upgrades",first,first);FreshAt(db,"commerce_item_map",first,first);
        fresh.insert({"public_item_discovery","public_upgrades","commerce_item_map"});
        RequireSeed(db.Scalar("SELECT count(DISTINCT kind) FROM public_upgrade_items")==5&&db.Scalar("SELECT count(*) FROM commerce_skin_items")>0,"Incomplete item mappings");
    }else RequireSeed(db.Scalar("SELECT count(*) FROM commerce_skin_items")==0&&db.Scalar("SELECT count(*) FROM commerce_vendor_prices")==0,"Unexpected incomplete Commerce mapping");
    RequireSeed(db.Scalar("SELECT count(*) FROM commerce_skin_items c WHERE c.ordinal<0 OR c.skin_id NOT BETWEEN 1 AND 4294967295 OR NOT EXISTS(SELECT 1 FROM public_item_index i WHERE i.id=c.item_id)")==0,"Invalid commerce mapping");
    RequireSeed(db.Scalar("SELECT count(*) FROM commerce_vendor_prices WHERE skin_id NOT BETWEEN 1 AND 4294967295 OR copper<0")==0,"Invalid vendor mapping");
    }else{
        for(const char* table:{"public_item_index","reference_items","native_item_flags","public_upgrade_items","commerce_skin_items","commerce_vendor_prices"})
            RequireSeed(db.Scalar((std::string("SELECT count(*) FROM ")+table).c_str())==0,"Rows in unavailable item catalog");
    }
    VerifyStoredItems(db);VerifyStoredCommerce(db);VerifyStoredCompanions(db);
    VerifyStoredReferenceRows(db);VerifyStoredProfessionRows(db);VerifyStoredSkinRows(db);VerifyStoredAchievementRows(db);
    const auto& legends=coverage.at("legends");
    std::set<uint32_t> swaps;int64_t swapAt=0;
    auto strings=[](const Json& rows){if(rows.is_array()&&rows.empty())return std::set<std::string>{};return StringIndex(rows);};
    auto stringCoverage=[&](const Json& row){const auto expected=StringIndex(row.at("ids"));const auto observed=strings(row.at("observed_ids"));
        RequireSeed(row.at("complete").is_boolean()&&std::includes(expected.begin(),expected.end(),observed.begin(),observed.end())&&
            (!row.at("complete").get<bool>()||expected==observed),"Invalid string catalog coverage");return observed;};
    if(legends.is_null())MatchStrings(db,"SELECT api_id FROM public_legends",{});
    else{
        ExactKeys(legends,{"ids","observed_ids","complete","request_us","skill_ids","skills_request_us"});
        const auto observed=stringCoverage(legends);const auto legendAt=RequestStamp(legends);
        swaps=SeedIds(legends.at("skill_ids"),false,true);
        if(!swaps.empty()){swapAt=RequestStamp(legends,"skills_request_us");RequireSeed(legendAt<=swapAt,"Invalid independent skill window");}
        else RequireSeed(legends.at("skills_request_us")==0,"Unexpected invocation stamp");
        MatchStrings(db,"SELECT api_id FROM public_legends",observed);
        auto q=db.Prepare("SELECT code,swap_skill FROM public_legends");std::set<uint32_t> codes;
        while(q.Step()){RequireSeed(swaps.count(static_cast<uint32_t>(q.Integer(1)))==1,"Missing legend invocation");codes.insert(static_cast<uint32_t>(q.Integer(0)));}
        VerifyWatermarks(db,"public_legends",codes,legendAt,legendAt);if(!codes.empty())watermarks.insert("public_legends");
        if(legends.at("complete")==true){FreshAt(db,"public_legends",legendAt,legendAt);fresh.insert("public_legends");}
    }
    for(const auto* kind:{"pets","vault","currencies","professions"}){
        const std::string key(kind);const auto& row=coverage.at(key);
        if(row.is_null()){
            if(key=="professions")MatchStrings(db,"SELECT id FROM public_professions",{});
            else MatchIds(db,key=="pets"?"SELECT id FROM public_pets":key=="vault"?"SELECT id FROM public_vault_objectives":"SELECT id FROM native_currencies",{});
            continue;
        }
        ExactKeys(row,{"ids","observed_ids","complete","request_us"});
        const auto stamp=RequestStamp(row);
        RequireSeed(row.at("complete").is_boolean(),"Invalid catalog completeness");
        const bool complete=row.at("complete").get<bool>();
        if(key=="professions"){
            const auto& names=ProfessionMetadata::Names();auto ids=stringCoverage(row);
            const std::set<std::string> allowed(names.begin(),names.end());
            RequireSeed(std::includes(allowed.begin(),allowed.end(),ids.begin(),ids.end())&&(!complete||ids==allowed),"Invalid supported profession IDs");
            MatchStrings(db,"SELECT id FROM public_professions WHERE schema_version='2019-12-19T00:00:00.000Z'",ids);
            RequireSeed(db.Scalar("SELECT count(*) FROM public_professions")==static_cast<int64_t>(ids.size()),"Unexpected profession rows");
            for(const auto& id:ids){FreshAt(db,ProfessionMetadata::Key(id),stamp,stamp);fresh.insert(ProfessionMetadata::Key(id));(void)ProfessionMetadata::ReadExtras(db,id);}
            auto extra=db.Prepare("SELECT count(*) FROM public_profession_extra_snapshots WHERE observed_at<>?");
            extra.Bind(1,stamp/1000000);RequireSeed(extra.Step()&&extra.Integer(0)==0,"Invalid profession extra watermark");
            continue;
        }
        const auto expected=SeedIds(row.at("ids"));auto ids=SeedIds(row.at("observed_ids"),false,true);
        RequireSeed(std::includes(expected.begin(),expected.end(),ids.begin(),ids.end())&&(!complete||expected==ids),"Invalid numeric catalog coverage");
        if(key=="currencies"){
            MatchIds(db,"SELECT id FROM native_currencies WHERE icon_known=1",ids);
            RequireSeed(db.Scalar("SELECT count(*) FROM native_currencies")==static_cast<int64_t>(ids.size()),"Unexpected currency rows");
            VerifyWatermarks(db,"native_currencies",ids,stamp,stamp);if(!ids.empty())watermarks.insert("native_currencies");
        }else{
            MatchIds(db,key=="pets"?"SELECT id FROM public_pets":"SELECT id FROM public_vault_objectives",ids);
            const auto name="public_"+key;VerifyWatermarks(db,name.c_str(),ids,stamp,stamp);if(!ids.empty())watermarks.insert(name);
            if(complete){FreshAt(db,name,stamp,stamp);fresh.insert(name);}
        }
    }
    std::set<std::string> additional;
    for(const auto* dataset:AdditionalCatalog::Datasets){
        const auto& row=coverage.at(dataset);
        if(standard){RequireSeed(ExcludedCatalog(row),"Standard seed must exclude additional catalogs");continue;}
        if(row.is_null())continue;
        ExactKeys(row,{"ids","observed_ids","complete","request_us"});
        const auto expected=AdditionalCatalog::Index(dataset,row.at("ids"));const auto& ids=row.at("observed_ids");
        RequireSeed(ids.is_array()&&row.at("complete").is_boolean(),"Invalid additional coverage");
        std::set<std::string> observed;for(const auto& id:ids)RequireSeed(observed.insert(AdditionalCatalog::Id(dataset,id)).second,"Duplicate manifest observation");
        const bool complete=row.at("complete").get<bool>();const auto stamp=RequestStamp(row);
        RequireSeed(std::includes(expected.begin(),expected.end(),observed.begin(),observed.end())&&(!complete||expected==observed),"Invalid additional coverage claim");
        auto snapshot=AdditionalCatalog::Read(db,dataset);
        RequireSeed(snapshot.observed==stamp&&snapshot.stamp==(complete?stamp:0),"Unexpected catalog watermark");
        for(const auto& def:snapshot.definitions)RequireSeed(observed.erase(def.id)==1&&snapshot.recordStamps.at(def.id)==stamp,"Unexpected catalog identity or stamp");
        RequireSeed(observed.empty(),"Missing observed catalog identity");additional.insert(dataset);
    }
    MatchStrings(db,"SELECT dataset FROM public_additional_snapshots",additional);
    struct Ref {const char* kind;const char* table;const char* watermark;};
    for(const auto& ref:std::initializer_list<Ref>{{"skills","reference_skills","skill_cache"},{"traits","reference_traits","trait_cache"},{"specializations","reference_specializations","spec_cache"},{"itemstats","reference_itemstats","itemstat_cache"},{"colors","reference_dyes","dye_cache"},{"skins","skins",nullptr},{"achievements","achievement_definitions","achievement-definitions"}}){
        const std::string key(ref.kind);const auto& row=coverage.at(key);
        if(row.is_null()){
            const auto sql=std::string("SELECT id FROM ")+ref.table;
            const auto ids=key=="skills"?swaps:std::set<uint32_t>{};
            MatchIds(db,sql.c_str(),ids);
            if(ref.watermark)VerifyWatermarks(db,ref.watermark,ids,swapAt,swapAt);
            if(key=="skills"&&!swaps.empty()){FreshAt(db,"skill_cache",swapAt,swapAt);SnapshotAt(db,"skill_cache",swapAt,swapAt);fresh.insert("skill_cache");snapshots.insert("skill_cache");watermarks.insert("skill_cache");}
            if(key=="achievements")MatchIds(db,"SELECT id FROM achievement_names",{});
            continue;
        }
        ExactKeys(row,{"ids","observed_ids","complete","opened_us","closed_us"});
        RequireSeed(row.at("complete").is_boolean(),"Invalid reference completeness");const bool complete=row.at("complete").get<bool>();
        const auto opened=RequestStamp(row,"opened_us"),closed=RequestStamp(row,"closed_us");
        RequireSeed(opened<=closed,"Invalid reference window");
        const auto expected=SeedIds(row.at("ids"),key=="colors");auto ids=SeedIds(row.at("observed_ids"),key=="colors",true);
        auto permitted=expected;if(key=="skills")permitted.insert(swaps.begin(),swaps.end());
        RequireSeed(std::includes(permitted.begin(),permitted.end(),ids.begin(),ids.end())&&(!complete||ids==expected),"Invalid reference coverage claim");
        if(key=="skills")for(auto id:swaps)RequireSeed(ids.count(id)==1,"Missing independent invocation");
        const auto earliest=key=="skills"&&swapAt>0?std::min(opened,swapAt):opened;
        const auto sql=std::string("SELECT id FROM ")+ref.table;
        MatchIds(db,sql.c_str(),ids);
        if(ref.watermark){VerifyWatermarks(db,ref.watermark,ids,earliest,closed);if(!ids.empty())watermarks.insert(ref.watermark);}
        if(key=="skins"){
            auto q=db.Prepare("SELECT count(*) FROM skins WHERE catalog<>1 OR fashion<>0 OR common_verified_at<? OR common_verified_at>? OR catalog_verified_at<? OR catalog_verified_at>? OR (dye_verified_at<>0 AND (dye_verified_at<? OR dye_verified_at>?))");
            for(int i=1;i<=6;++i)q.Bind(i,i%2?opened:closed);
            RequireSeed(q.Step()&&q.Integer(0)==0,"Invalid skin evidence");
            RequireSeed(db.Scalar("SELECT count(*) FROM skins WHERE catalog_verified_at<>common_verified_at OR (dye_verified_at<>0 AND dye_verified_at<>common_verified_at)")==0,"Inconsistent seed skin source stamp");
            RequireSeed(db.Scalar("SELECT count(*) FROM skin_extra_snapshots e JOIN skins s ON s.id=e.skin_id WHERE e.observed_at<>s.common_verified_at")==0,"Inconsistent seed skin extra stamp");
            auto extra=db.Prepare("SELECT count(*) FROM skin_extra_snapshots WHERE observed_at<? OR observed_at>?");
            extra.Bind(1,opened);extra.Bind(2,closed);RequireSeed(extra.Step()&&extra.Integer(0)==0,"Invalid skin extra watermark");
            RequireSeed(db.Scalar("SELECT count(*) FROM skin_dye_layouts WHERE (field='default_dyes' AND variant<>'') OR (field='dye_overrides' AND variant='')")==0,"Invalid skin layout identity");
            if(complete){FreshAt(db,"skin_catalog",opened,opened);FreshAt(db,"public_skins",opened,opened);fresh.insert({"skin_catalog","public_skins"});}
        }else if(key=="achievements"){
            RequireSeed(db.Scalar("SELECT count(*) FROM achievement_definitions d WHERE tiers_known<>1 OR max_count<>coalesce((SELECT max(required_count) FROM achievement_tiers t WHERE t.id=d.id),0) OR total_ap<>coalesce((SELECT sum(points) FROM achievement_tiers t WHERE t.id=d.id),0) OR (rewards_known=0 AND EXISTS(SELECT 1 FROM achievement_rewards r WHERE r.id=d.id))")==0,"Invalid achievement tier/reward coverage");
            RequireSeed(db.Scalar("SELECT count(*) FROM achievement_definitions d WHERE bits_state<>1 AND EXISTS(SELECT 1 FROM achievement_bits b WHERE b.id=d.id)")==0,"Invalid achievement bit coverage");
            RequireSeed(db.Scalar("SELECT count(*) FROM achievement_bits WHERE item_id=0 OR length(type)>8192 OR length(text)>8192")==0,"Invalid achievement bit field");
            RequireSeed(db.Scalar("SELECT count(*) FROM (SELECT id FROM achievement_bits GROUP BY id HAVING min(ordinal)<>0 OR max(ordinal)<>count(*)-1 OR count(*)>65536)")==0,"Invalid achievement bit ordinals");
            MatchIds(db,"SELECT id FROM achievement_names",ids);
            RequireSeed(db.Scalar("SELECT count(*) FROM achievement_names n JOIN achievement_definitions d USING(id) WHERE n.name<>d.name")==0,"Mismatched achievement names");
            if(!ids.empty()){FreshAt(db,"ach_name_index",opened,closed);FreshAt(db,"ach_defs",opened,closed);fresh.insert({"ach_name_index","ach_defs"});}
            if(complete){FreshAt(db,"ach_name_index_verified",closed,closed);fresh.insert("ach_name_index_verified");}
        }else{
            if(!ids.empty()){FreshAt(db,ref.watermark,earliest,closed);SnapshotAt(db,ref.watermark,earliest,closed);fresh.insert(ref.watermark);snapshots.insert(ref.watermark);}
            if(key=="itemstats"){if(complete){FreshAt(db,"public_stats",opened,opened);fresh.insert("public_stats");}
                (void)Cache::ReadReferenceRows(db,Cache::ReferenceDataset::ItemStats);}
            if(key=="colors"){
                RequireSeed(db.Scalar("SELECT count(*) FROM reference_dyes d WHERE materials_known<>1 OR (categories_known=0 AND EXISTS(SELECT 1 FROM reference_dye_categories c WHERE c.id=d.id))")==0,"Invalid dye observation coverage");
                if(complete){FreshAt(db,"public_dyes",opened,opened);fresh.insert("public_dyes");}}
        }
    }
    const auto& groups=coverage.at("achievement_groups");
    ExactKeys(groups,{"group_ids","category_ids","observed_group_ids","observed_category_ids","complete","request_us","category_request_us"});
    const auto groupAt=RequestStamp(groups),categoryAt=RequestStamp(groups,"category_request_us");
    RequireSeed(groupAt<=categoryAt&&groups.at("complete").is_boolean(),"Invalid group observation window");
    const bool groupsComplete=groups.at("complete").get<bool>();
    const auto observedGroups=strings(groups.at("observed_group_ids"));
    const auto observedCategories=SeedIds(groups.at("observed_category_ids"),false,true);
    if(!groups.at("group_ids").is_null()){
        const auto expected=StringIndex(groups.at("group_ids"));
        RequireSeed(std::includes(expected.begin(),expected.end(),observedGroups.begin(),observedGroups.end())&&(!groupsComplete||expected==observedGroups),"Invalid group coverage");
    }else RequireSeed(!groupsComplete,"Missing complete group index");
    if(!groups.at("category_ids").is_null()){
        const auto expected=SeedIds(groups.at("category_ids"));
        RequireSeed(std::includes(expected.begin(),expected.end(),observedCategories.begin(),observedCategories.end())&&(!groupsComplete||expected==observedCategories),"Invalid category coverage");
    }else RequireSeed(!groupsComplete,"Missing complete category index");
    MatchStrings(db,"SELECT id FROM achievement_groups",observedGroups);
    MatchIds(db,"SELECT id FROM achievement_categories",observedCategories);
    VerifyStoredGroupRows(db,groupsComplete);
    if(groupsComplete){FreshAt(db,"ach_groups",groupAt,groupAt);fresh.insert("ach_groups");}

    // Exact positive metadata-key sets, never permit local retry or alias keys.
    MatchStrings(db,"SELECT dataset FROM reference_freshness",fresh);
    MatchStrings(db,"SELECT dataset FROM reference_metadata_snapshots",snapshots);
    MatchStrings(db,"SELECT DISTINCT dataset FROM reference_record_watermarks",watermarks);
}
// Local explicit candidates are validated, never declared authenticated.
// Remote admission requires an independently trusted manifest digest.
// The caller owns a private standalone staged file for verification/merge.
struct AdmissionEvidence{
    bool remote=false;
    std::string trustedManifestDigest;
    SeedCancellation cancellation;
};
inline constexpr uintmax_t MaxSeedDatabaseBytes=256ull*1024*1024,MaxSeedManifestBytes=32ull*1024*1024;
inline bool RegularSeedFile(const std::filesystem::path& p,uintmax_t max){
    namespace fs=std::filesystem;
    return fs::is_regular_file(fs::symlink_status(p))&&fs::file_size(p)>0&&fs::file_size(p)<=max;
}
inline void RequireStandaloneSeedFile(const std::filesystem::path& file){
    namespace fs=std::filesystem;
    for(const auto* suffix:{"-wal","-shm","-journal"}){
        auto side=file;side+=suffix;
        const auto status=fs::symlink_status(side);
        RequireSeed(!fs::exists(status)&&!fs::is_symlink(status),"Unexpected seed sidecar");
    }
}
inline void VerifyCandidateFile(const std::filesystem::path& file,const std::filesystem::path& manifest,
                                const AdmissionEvidence& evidence={}){
    const auto& cancel=evidence.cancellation;cancel.Checkpoint();
    RequireSeed(!evidence.remote||!evidence.trustedManifestDigest.empty(),"Remote seed has no trusted manifest evidence");
    namespace fs=std::filesystem;
    constexpr auto maxDb=MaxSeedDatabaseBytes,maxManifest=MaxSeedManifestBytes;
    RequireSeed(RegularSeedFile(file,maxDb)&&RegularSeedFile(manifest,maxManifest),"Invalid seed file size or path");
    RequireStandaloneSeedFile(file);
    std::ifstream in(manifest,std::ios::binary);
    std::string body(static_cast<size_t>(fs::file_size(manifest)),'\0');
    RequireSeed(static_cast<bool>(in.read(body.data(),static_cast<std::streamsize>(body.size())))&&in.peek()==std::char_traits<char>::eof(),"Cannot read seed manifest");
    cancel.Checkpoint();
    if(!evidence.trustedManifestDigest.empty())
        RequireSeed(HexDigest(Json(evidence.trustedManifestDigest))&&Digest(body)==evidence.trustedManifestDigest,"Untrusted seed manifest digest");
    const auto m=Untrusted::Parse(body,{maxManifest,6000000,4096,24});
    ExactKeys(m,{"format","scope","release_eligible","source","language","sha256","bytes","observations_sha256","coverage","profession_schema"});
    RequireSeed(m.at("format").is_number_integer()&&m.at("format")==1&&(m.at("scope")==FullSeedScope||m.at("scope")==StandardSeedScope)&&
        m.at("release_eligible")==false&&m.at("source")=="https://api.guildwars2.com"&&m.at("language")=="en"&&
        m.at("profession_schema")==ProfessionMetadata::Schema&&m.at("bytes").is_number_unsigned()&&m.at("bytes")==fs::file_size(file)&&
        HexDigest(m.at("sha256"))&&HexDigest(m.at("observations_sha256")),"Invalid seed manifest envelope");
    const auto bytes=m.at("bytes").get<uintmax_t>();
    const auto expectedDigest=m.at("sha256").get<std::string>();
    RequireSeed(DigestFile(file,bytes,maxDb,cancel)==expectedDigest,"Seed checksum mismatch");
    Database::Connection db(file.u8string(),Database::Connection::OpenMode::ReadOnly);
    db.BoundUntrustedRead(std::chrono::seconds(90),cancel.cancelled,cancel.context);
    Database::Transaction tx(db,Database::Transaction::Mode::Read);
    RequireSeed(db.Scalar("PRAGMA application_id")==Cache::kPublicApplicationId&&db.Scalar("PRAGMA user_version")==Cache::kPublicSchemaVersion,"Foreign seed identity");
    {
        auto journal=db.Prepare("PRAGMA journal_mode");
        RequireSeed(journal.Step()&&journal.Text(0)=="delete"&&!journal.Step(),"Seed must be standalone DELETE journal");
    }
    cancel.Checkpoint();VerifyExactSchema(db);
    cancel.Checkpoint();db.Verify();
    cancel.Checkpoint();VerifyLocalExclusions(db);
    cancel.Checkpoint();VerifySeedCoverage(db,m.at("coverage"),m.at("scope")==StandardSeedScope);
    cancel.Checkpoint();
    // Detect unexpected modification while validating the staged input.
    RequireSeed(RegularSeedFile(file,maxDb)&&DigestFile(file,bytes,maxDb,cancel)==expectedDigest,"Seed changed during validation");
    RequireStandaloneSeedFile(file);
    cancel.Checkpoint();tx.Commit();
}

// Runtime verifies standalone cache data, not a release-authentication claim.
inline void VerifyStandaloneCandidate(const std::filesystem::path& file,const SeedCancellation& cancel={}){
    cancel.Checkpoint();
    RequireSeed(RegularSeedFile(file,MaxSeedDatabaseBytes),"Invalid seed file size or path");
    RequireStandaloneSeedFile(file);
    const auto bytes=std::filesystem::file_size(file);
    const auto digest=DigestFile(file,bytes,MaxSeedDatabaseBytes,cancel);
    {
        Database::Connection db(file.u8string(),Database::Connection::OpenMode::ReadOnly);
        db.BoundUntrustedRead(std::chrono::seconds(90),cancel.cancelled,cancel.context);
        Database::Transaction tx(db,Database::Transaction::Mode::Read);
        RequireSeed(db.Scalar("PRAGMA application_id")==Cache::kPublicApplicationId&&db.Scalar("PRAGMA user_version")==Cache::kPublicSchemaVersion,"Foreign seed identity");
        {auto journal=db.Prepare("PRAGMA journal_mode");RequireSeed(journal.Step()&&journal.Text(0)=="delete"&&!journal.Step(),"Seed must be standalone DELETE journal");}
        cancel.Checkpoint();VerifyExactSchema(db);db.Verify();VerifyLocalExclusions(db);
        // Exact source-index coverage is verified by the development tool.
        // Runtime validates the durable data and ordinary freshness evidence.
        cancel.Checkpoint();VerifyStoredItems(db);VerifyStoredCommerce(db);VerifyStoredCompanions(db);
        cancel.Checkpoint();VerifyStoredReferenceRows(db);VerifyStoredProfessionRows(db);VerifyStoredSkinRows(db);VerifyStoredAchievementRows(db);
        VerifyStoredGroupRows(db,PublicCatalog::Fresh(db,"ach_groups")>0);
        const auto maxUs=Cache::ReferenceSnapshotTime()+60000000;
        auto times=[&](const char* sql,int64_t maximum){
            auto q=db.Prepare(sql);q.Bind(1,maximum);
            RequireSeed(q.Step()&&q.Integer(0)==0,"Invalid seed source timestamp");
        };
        times("SELECT count(*) FROM reference_freshness WHERE saved_at<=0 OR saved_at>?",maxUs/1000000);
        times("SELECT count(*) FROM reference_metadata_snapshots WHERE captured_at<=0 OR captured_at>?",maxUs);
        times("SELECT count(*) FROM reference_record_watermarks WHERE request_at<=0 OR request_at>?",maxUs);
        times("SELECT count(*) FROM reference_items WHERE verified_at<=0 OR verified_at>?",maxUs);
        times("SELECT count(*) FROM public_additional_snapshots WHERE observed_us<=0 OR observed_us>?",maxUs);
        std::set<std::string> freshness{"item_cache","public_item_discovery","public_upgrades","commerce_item_map","public_legends","public_pets","public_vault","skill_cache","trait_cache","spec_cache","itemstat_cache","dye_cache","skin_catalog","public_skins","ach_name_index","ach_defs","ach_name_index_verified","public_stats","public_dyes","ach_groups"};
        for(const auto& name:ProfessionMetadata::Names())freshness.insert(ProfessionMetadata::Key(name));
        auto keys=db.Prepare("SELECT dataset FROM reference_freshness");
        while(keys.Step())RequireSeed(freshness.count(keys.Text(0))==1,"Unexpected seed freshness key");
        RequireSeed(db.Scalar("SELECT count(*) FROM reference_items i WHERE i.complete<>1 OR i.type='' OR i.partial_name_us IS NOT NULL OR NOT EXISTS(SELECT 1 FROM native_item_flags f WHERE f.item_id=i.id) OR NOT EXISTS(SELECT 1 FROM public_item_index x WHERE x.id=i.id) OR NOT EXISTS(SELECT 1 FROM reference_record_watermarks w WHERE w.dataset='native_item_flags' AND w.id=i.id AND w.request_at=i.verified_at)")==0,"Invalid seed item membership");
        RequireSeed(db.Scalar("SELECT count(*) FROM native_item_flags f WHERE NOT EXISTS(SELECT 1 FROM reference_items i WHERE i.id=f.item_id)")==0,"Unexpected seed item flags");
        RequireSeed(db.Scalar("SELECT count(*) FROM commerce_skin_items c WHERE c.ordinal<0 OR c.skin_id NOT BETWEEN 1 AND 4294967295 OR NOT EXISTS(SELECT 1 FROM public_item_index i WHERE i.id=c.item_id)")==0,"Invalid commerce mapping");
        RequireSeed(db.Scalar("SELECT count(*) FROM commerce_vendor_prices WHERE skin_id NOT BETWEEN 1 AND 4294967295 OR copper<0")==0,"Invalid vendor mapping");
        if(PublicCatalog::Fresh(db,"public_upgrades")||PublicCatalog::Fresh(db,"commerce_item_map")||PublicCatalog::Fresh(db,"public_item_discovery")){
            RequireSeed(PublicCatalog::Fresh(db,"public_upgrades")&&PublicCatalog::Fresh(db,"commerce_item_map")&&PublicCatalog::Fresh(db,"public_item_discovery")&&db.Scalar("SELECT count(*) FROM public_item_index")==db.Scalar("SELECT count(*) FROM reference_items")&&db.Scalar("SELECT count(DISTINCT kind) FROM public_upgrade_items")==5&&db.Scalar("SELECT count(*) FROM commerce_skin_items")>0,"Invalid complete item coverage");
        }
        RequireSeed(db.Scalar("SELECT count(*) FROM achievement_definitions d WHERE tiers_known<>1 OR max_count<>coalesce((SELECT max(required_count) FROM achievement_tiers t WHERE t.id=d.id),0) OR total_ap<>coalesce((SELECT sum(points) FROM achievement_tiers t WHERE t.id=d.id),0) OR (rewards_known=0 AND EXISTS(SELECT 1 FROM achievement_rewards r WHERE r.id=d.id)) OR (bits_state<>1 AND EXISTS(SELECT 1 FROM achievement_bits b WHERE b.id=d.id))")==0,"Invalid achievement evidence");
        RequireSeed(db.Scalar("SELECT count(*) FROM achievement_names n LEFT JOIN achievement_definitions d USING(id) WHERE d.id IS NULL OR n.name<>d.name")==0&&db.Scalar("SELECT count(*) FROM achievement_names")==db.Scalar("SELECT count(*) FROM achievement_definitions"),"Invalid achievement name membership");
        RequireSeed(db.Scalar("SELECT count(*) FROM public_legends l WHERE NOT EXISTS(SELECT 1 FROM reference_skills s WHERE s.id=l.swap_skill)")==0,"Missing independent legend invocation");
        RequireSeed(db.Scalar("SELECT count(*) FROM native_currencies WHERE icon_known<>1")==0,"Unexpected currency rows");
        for(const auto* dataset:AdditionalCatalog::Datasets){cancel.Checkpoint();(void)AdditionalCatalog::Read(db,dataset);}
        cancel.Checkpoint();tx.Commit();
    }
    RequireStandaloneSeedFile(file);
    RequireSeed(RegularSeedFile(file,MaxSeedDatabaseBytes)&&DigestFile(file,bytes,MaxSeedDatabaseBytes,cancel)==digest,"Seed changed during validation");
}
}
