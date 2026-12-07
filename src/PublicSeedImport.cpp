#include "PublicSeedImport.h"
#include "PublicSeedValidation.h"
#include "CommerceCache.h"

namespace AlterEgo::PublicSeed {
namespace {
struct Column {const char* name;const char* type;int key=0;bool nonnull=false;};

// All names/projections below are compiled into the client. No SQL is taken
// from the input, and a view or generated column cannot impersonate a field.
bool OrdinaryTable(Database::Connection& db,const char* table){
    auto q=db.Prepare("SELECT type,strict FROM pragma_table_list WHERE schema='main' AND name=?");
    q.Bind(1,std::string(table));
    return q.Step()&&q.Text(0)=="table"&&q.Integer(1)==1&&!q.Step();
}
bool Projection(Database::Connection& db,const char* table,std::initializer_list<Column> required){
    if(!OrdinaryTable(db,table))return false;
    auto q=db.Prepare("SELECT name,type,pk,hidden,[notnull] FROM pragma_table_xinfo(?, 'main')");
    q.Bind(1,std::string(table));
    size_t matched=0;
    while(q.Step()){
        auto name=q.Text(0);
        auto field=std::find_if(required.begin(),required.end(),[&](const Column& c){return name==c.name;});
        if(field==required.end()){if(q.Integer(2)!=0)return false;continue;}
        if(q.Text(1)!=field->type||q.Integer(2)!=field->key||q.Integer(3)!=0||(field->nonnull&&q.Integer(4)!=1))return false;
        ++matched;
    }
    return matched==required.size();
}
// Fixed Rev 1 representations, not introspection-derived source SQL.
bool TableV1(Database::Connection& db,const std::string& table){
    if(table=="reference_specializations")return Projection(db,"reference_specializations",{{"id","INTEGER",1},{"name","TEXT",0,true},{"icon","TEXT",0,true},{"background","TEXT",0,true},{"profession","TEXT",0,true},{"profession_icon","TEXT",0,true},{"profession_icon_big","TEXT",0,true},{"elite","INTEGER",0,true},{"weapon_trait","INTEGER",0},{"weapon_trait_known","INTEGER",0,true}});
    if(table=="reference_specializations_minor_traits")return Projection(db,"reference_specializations_minor_traits",{{"id","INTEGER",1,true},{"ordinal","INTEGER",2,true},{"value","INTEGER",0,true}});
    if(table=="reference_specializations_major_traits")return Projection(db,"reference_specializations_major_traits",{{"id","INTEGER",1,true},{"ordinal","INTEGER",2,true},{"value","INTEGER",0,true}});
    if(table=="reference_traits")return Projection(db,"reference_traits",{{"id","INTEGER",1},{"name","TEXT",0,true},{"icon","TEXT",0,true},{"description","TEXT",0,true},{"tier","INTEGER",0,true},{"order","INTEGER",0,true},{"slot","TEXT",0,true},{"facts","TEXT",0},{"optional_metadata","TEXT",0}});
    if(table=="reference_skills")return Projection(db,"reference_skills",{{"id","INTEGER",1},{"name","TEXT",0,true},{"icon","TEXT",0,true},{"description","TEXT",0,true},{"type","TEXT",0,true},{"specialization","INTEGER",0,true},{"facts","TEXT",0},{"no_underwater","INTEGER",0},{"optional_metadata","TEXT",0}});
    if(table=="reference_skills_professions")return Projection(db,"reference_skills_professions",{{"id","INTEGER",1,true},{"ordinal","INTEGER",2,true},{"value","TEXT",0,true}});
    if(table=="reference_itemstats")return Projection(db,"reference_itemstats",{{"id","INTEGER",1},{"name","TEXT",0,true},{"formula_kind","INTEGER",0,true}});
    if(table=="reference_itemstats_attributes")return Projection(db,"reference_itemstats_attributes",{{"id","INTEGER",1,true},{"ordinal","INTEGER",2,true},{"value","TEXT",0,true},{"multiplier","REAL",0},{"offset_value","REAL",0},{"present_mask","INTEGER",0,true}});
    if(table=="reference_dyes")return Projection(db,"reference_dyes",{{"id","INTEGER",1},{"name","TEXT",0,true},{"base_r","INTEGER",0,true},{"base_g","INTEGER",0,true},{"base_b","INTEGER",0,true},{"cloth_r","INTEGER",0,true},{"cloth_g","INTEGER",0,true},{"cloth_b","INTEGER",0,true},{"leather_r","INTEGER",0,true},{"leather_g","INTEGER",0,true},{"leather_b","INTEGER",0,true},{"metal_r","INTEGER",0,true},{"metal_g","INTEGER",0,true},{"metal_b","INTEGER",0,true},{"item_id","INTEGER",0},{"categories_known","INTEGER",0,true},{"materials_known","INTEGER",0,true}});
    if(table=="reference_dye_categories")return Projection(db,"reference_dye_categories",{{"id","INTEGER",1,true},{"ordinal","INTEGER",2,true},{"value","TEXT",0,true}});
    if(table=="reference_dye_materials")return Projection(db,"reference_dye_materials",{{"id","INTEGER",1,true},{"material","TEXT",2,true},{"brightness","REAL",0},{"contrast","REAL",0},{"hue","REAL",0},{"saturation","REAL",0},{"lightness","REAL",0},{"r","INTEGER",0},{"g","INTEGER",0},{"b","INTEGER",0}});
    if(table=="reference_record_watermarks")return Projection(db,"reference_record_watermarks",{{"dataset","TEXT",1,true},{"id","INTEGER",2,true},{"request_at","INTEGER",0,true}});
    if(table=="reference_freshness")return Projection(db,"reference_freshness",{{"dataset","TEXT",1},{"saved_at","INTEGER",0,true}});
    if(table=="reference_metadata_snapshots")return Projection(db,"reference_metadata_snapshots",{{"dataset","TEXT",1},{"captured_at","INTEGER",0,true}});
    if(table=="achievement_definitions")return Projection(db,"achievement_definitions",{{"id","INTEGER",1},{"name","TEXT",0,true},{"description","TEXT",0,true},{"requirement","TEXT",0,true},{"icon_url","TEXT",0,true},{"type","TEXT",0,true},{"max_count","INTEGER",0,true},{"total_ap","INTEGER",0,true},{"locked_text","TEXT",0},{"point_cap","INTEGER",0},{"tiers_known","INTEGER",0,true},{"rewards_known","INTEGER",0,true},{"bits_state","INTEGER",0,true}});
    if(table=="achievement_names")return Projection(db,"achievement_names",{{"id","INTEGER",1},{"name","TEXT",0,true}});
    if(table=="achievement_tiers")return Projection(db,"achievement_tiers",{{"id","INTEGER",1,true},{"ordinal","INTEGER",2,true},{"required_count","INTEGER",0,true},{"points","INTEGER",0,true}});
    if(table=="achievement_rewards")return Projection(db,"achievement_rewards",{{"id","INTEGER",1,true},{"ordinal","INTEGER",2,true},{"type","TEXT",0,true},{"reward_id","INTEGER",0},{"quantity","INTEGER",0},{"region","TEXT",0}});
    if(table=="achievement_definition_flags")return Projection(db,"achievement_definition_flags",{{"id","INTEGER",1,true},{"ordinal","INTEGER",2,true},{"flag","TEXT",0,true}});
    if(table=="achievement_prerequisites")return Projection(db,"achievement_prerequisites",{{"id","INTEGER",1,true},{"ordinal","INTEGER",2,true},{"prerequisite","INTEGER",0,true}});
    if(table=="achievement_bits")return Projection(db,"achievement_bits",{{"id","INTEGER",1,true},{"ordinal","INTEGER",2,true},{"type","TEXT",0},{"item_id","INTEGER",0},{"text","TEXT",0},{"present_mask","INTEGER",0,true}});
    if(table=="achievement_groups")return Projection(db,"achievement_groups",{{"id","TEXT",1},{"ordinal","INTEGER",0,true},{"name","TEXT",0,true},{"description","TEXT",0,true},{"display_order","INTEGER",0,true}});
    if(table=="achievement_categories")return Projection(db,"achievement_categories",{{"id","INTEGER",1},{"name","TEXT",0,true},{"description","TEXT",0,true},{"display_order","INTEGER",0,true},{"icon_url","TEXT",0,true}});
    if(table=="achievement_group_categories")return Projection(db,"achievement_group_categories",{{"group_id","TEXT",1,true},{"ordinal","INTEGER",2,true},{"category_id","INTEGER",0,true}});
    if(table=="achievement_category_members")return Projection(db,"achievement_category_members",{{"category_id","INTEGER",1,true},{"ordinal","INTEGER",2,true},{"achievement_id","INTEGER",0,true}});
    if(table=="public_additional_snapshots")return Projection(db,"public_additional_snapshots",{{"dataset","TEXT",1},{"observed_us","INTEGER",0,true},{"complete","INTEGER",0,true}});
    if(table=="public_additional_definitions")return Projection(db,"public_additional_definitions",{{"dataset","TEXT",1,true},{"id","TEXT",2,true},{"observed_us","INTEGER",0,true}});
    if(table=="public_additional_values")return Projection(db,"public_additional_values",{{"dataset","TEXT",1,true},{"id","TEXT",2,true},{"field","TEXT",3,true},{"ordinal","INTEGER",4,true},{"kind","TEXT",0,true},{"number_value","INTEGER",0},{"text_value","TEXT",0},{"present_mask","INTEGER",0,true}});
    if(table=="native_currencies")return Projection(db,"native_currencies",{{"id","INTEGER",1},{"name","TEXT",0,true},{"description","TEXT",0,true},{"sort_order","INTEGER",0,true},{"icon","TEXT",0,true},{"icon_known","INTEGER",0,true}});
    if(table=="public_pets")return Projection(db,"public_pets",{{"id","INTEGER",1},{"name","TEXT",0,true},{"icon","TEXT",0,true},{"description","TEXT",0},{"skills_known","INTEGER",0,true}});
    if(table=="public_pet_skills")return Projection(db,"public_pet_skills",{{"pet_id","INTEGER",1,true},{"ordinal","INTEGER",2,true},{"skill_id","INTEGER",0,true}});
    if(table=="public_legends")return Projection(db,"public_legends",{{"code","INTEGER",1},{"api_id","TEXT",0,true},{"swap_skill","INTEGER",0,true},{"name","TEXT",0,true},{"icon","TEXT",0,true},{"heal","INTEGER",0},{"elite","INTEGER",0},{"utilities_known","INTEGER",0,true}});
    if(table=="public_legend_utilities")return Projection(db,"public_legend_utilities",{{"code","INTEGER",1,true},{"ordinal","INTEGER",2,true},{"skill_id","INTEGER",0,true}});
    if(table=="public_vault_objectives")return Projection(db,"public_vault_objectives",{{"id","INTEGER",1},{"title","TEXT",0,true},{"track","TEXT",0,true},{"acclaim","INTEGER",0,true}});
    if(table=="public_item_index")return Projection(db,"public_item_index",{{"id","INTEGER",1}});
    if(table=="public_upgrade_items")return Projection(db,"public_upgrade_items",{{"id","INTEGER",1},{"kind","TEXT",0,true}});
    if(table=="commerce_skin_items")return Projection(db,"commerce_skin_items",{{"skin_id","INTEGER",1,true},{"item_id","INTEGER",2,true},{"ordinal","INTEGER",0,true}});
    if(table=="commerce_vendor_prices")return Projection(db,"commerce_vendor_prices",{{"skin_id","INTEGER",1},{"copper","INTEGER",0,true}});
    if(table=="commerce_item_name_ids")return Projection(db,"commerce_item_name_ids",{{"item_id","INTEGER",1}});
    if(table=="skins")return Projection(db,"skins",{{"id","INTEGER",1},{"name","TEXT",0,true},{"type","TEXT",0,true},{"subtype","TEXT",0,true},{"weight_class","TEXT",0,true},{"rarity","TEXT",0,true},{"icon","TEXT",0,true},{"dye_slot_count","INTEGER",0},{"catalog","INTEGER",0,true},{"fashion","INTEGER",0,true},{"common_verified_at","INTEGER",0,true},{"catalog_verified_at","INTEGER",0,true},{"dye_verified_at","INTEGER",0,true}});
    if(table=="skin_flags")return Projection(db,"skin_flags",{{"skin_id","INTEGER",1,true},{"ordinal","INTEGER",2,true},{"value","TEXT",0,true}});
    if(table=="skin_restrictions")return Projection(db,"skin_restrictions",{{"skin_id","INTEGER",1,true},{"ordinal","INTEGER",2,true},{"value","TEXT",0,true}});
    if(table=="skin_dye_materials")return Projection(db,"skin_dye_materials",{{"skin_id","INTEGER",1,true},{"ordinal","INTEGER",2,true},{"value","TEXT",0,true}});
    if(table=="skin_extra_snapshots")return Projection(db,"skin_extra_snapshots",{{"skin_id","INTEGER",1,true},{"field","TEXT",2,true},{"observed_at","INTEGER",0,true},{"text_value","TEXT",0}});
    if(table=="skin_dye_layouts")return Projection(db,"skin_dye_layouts",{{"skin_id","INTEGER",1,true},{"field","TEXT",2,true},{"variant","TEXT",3,true}});
    if(table=="skin_dye_slots")return Projection(db,"skin_dye_slots",{{"skin_id","INTEGER",1,true},{"field","TEXT",2,true},{"variant","TEXT",3,true},{"ordinal","INTEGER",4,true},{"usable","INTEGER",0,true},{"color_id","INTEGER",0},{"material","TEXT",0}});
    if(table=="public_professions")return Projection(db,"public_professions",{{"id","TEXT",1},{"code","INTEGER",0,true},{"name","TEXT",0,true},{"icon","TEXT",0,true},{"icon_big","TEXT",0,true},{"schema_version","TEXT",0,true}});
    if(table=="public_profession_extra_snapshots")return Projection(db,"public_profession_extra_snapshots",{{"profession","TEXT",1,true},{"field","TEXT",2,true},{"observed_at","INTEGER",0,true}});
    if(table=="public_profession_training")return Projection(db,"public_profession_training",{{"profession","TEXT",1,true},{"ordinal","INTEGER",2,true},{"training_id","INTEGER",0,true},{"category","TEXT",0,true},{"name","TEXT",0,true},{"track_known","INTEGER",0,true}});
    if(table=="public_profession_training_steps")return Projection(db,"public_profession_training_steps",{{"profession","TEXT",1,true},{"training_ordinal","INTEGER",2,true},{"ordinal","INTEGER",3,true},{"cost","INTEGER",0,true},{"type","TEXT",0,true},{"skill_id","INTEGER",0},{"trait_id","INTEGER",0}});
    if(table=="public_profession_flags")return Projection(db,"public_profession_flags",{{"profession","TEXT",1,true},{"ordinal","INTEGER",2,true},{"flag","TEXT",0,true}});
    if(table=="public_profession_skills")return Projection(db,"public_profession_skills",{{"profession","TEXT",1,true},{"ordinal","INTEGER",2,true},{"skill_id","INTEGER",0,true},{"slot","TEXT",0},{"type","TEXT",0},{"source","TEXT",0}});
    if(table=="public_profession_specs")return Projection(db,"public_profession_specs",{{"profession","TEXT",1,true},{"ordinal","INTEGER",2,true},{"spec","INTEGER",0,true}});
    if(table=="public_profession_palettes")return Projection(db,"public_profession_palettes",{{"profession","TEXT",1,true},{"ordinal","INTEGER",2,true},{"palette","INTEGER",0,true},{"skill","INTEGER",0,true}});
    if(table=="public_profession_weapons")return Projection(db,"public_profession_weapons",{{"profession","TEXT",1,true},{"weapon","TEXT",2,true},{"specialization","INTEGER",0,true}});
    if(table=="public_profession_weapon_flags")return Projection(db,"public_profession_weapon_flags",{{"profession","TEXT",1,true},{"weapon","TEXT",2,true},{"ordinal","INTEGER",3,true},{"flag","TEXT",0,true}});
    if(table=="public_profession_weapon_skills")return Projection(db,"public_profession_weapon_skills",{{"profession","TEXT",1,true},{"weapon","TEXT",2,true},{"ordinal","INTEGER",3,true},{"skill","INTEGER",0,true},{"slot","TEXT",0,true},{"offhand","TEXT",0,true},{"attunement","TEXT",0,true}});
    if(table=="geography_scopes")return Projection(db,"geography_scopes",{{"scope","TEXT",1},{"observed_us","INTEGER",0,true},{"success_us","INTEGER",0,true},{"complete","INTEGER",0,true}});
    if(table=="geography_facts")return Projection(db,"geography_facts",{{"fact_id","INTEGER",1},{"digest","TEXT",0,true},{"kind","TEXT",0,true},{"source_id","TEXT",0},{"continent_id","INTEGER",0},{"region_id","INTEGER",0},{"map_id","INTEGER",0},{"source_floor","INTEGER",0},{"name","TEXT",0},{"marker_type","TEXT",0},{"detail","TEXT",0},{"chat_link","TEXT",0},{"x","REAL",0},{"y","REAL",0},{"level","INTEGER",0},{"max_level","INTEGER",0},{"map_x1","REAL",0},{"map_y1","REAL",0},{"map_x2","REAL",0},{"map_y2","REAL",0},{"continent_x1","REAL",0},{"continent_y1","REAL",0},{"continent_x2","REAL",0},{"continent_y2","REAL",0}});
    if(table=="geography_occurrences")return Projection(db,"geography_occurrences",{{"scope","TEXT",1,true},{"entry_key","TEXT",2,true},{"fact_id","INTEGER",0,true},{"observed_us","INTEGER",0,true}});
    if(table=="geography_expected")return Projection(db,"geography_expected",{{"scope","TEXT",1}});
    if(table=="geography_catalog")return Projection(db,"geography_catalog",{{"singleton","INTEGER",1},{"observed_us","INTEGER",0,true},{"stable","INTEGER",0,true}});
    return false;
}
bool DatasetV1(Database::Connection& db,const char* key){
    const auto declared=db.Scalar("SELECT count(*) FROM sqlite_schema WHERE name='public_seed_dataset_revisions'");
    if(!declared)return db.Scalar("PRAGMA user_version")==1;
    if(!Projection(db,"public_seed_dataset_revisions",{{"dataset","TEXT",1},{"revision","INTEGER"}}))return false;
    auto q=db.Prepare("SELECT revision FROM public_seed_dataset_revisions WHERE dataset=?");
    q.Bind(1,std::string(key));
    return q.Step()&&!q.IsNull(0)&&q.Integer(0)==1&&!q.Step();
}
bool TablesV1(Database::Connection& db,std::initializer_list<const char*> tables){
    for(const auto* table:tables)if(!TableV1(db,table))return false;
    return true;
}
bool ItemsV1(Database::Connection& db){
    if(!DatasetV1(db,"item_details"))return false;
    return Projection(db,"reference_items",{
        {"id","INTEGER",1},{"name","TEXT"},{"icon","TEXT"},{"rarity","TEXT"},
        {"type","TEXT"},{"description","TEXT"},{"chat_link","TEXT"},{"default_skin","INTEGER"},
        {"details","TEXT"},{"complete","INTEGER"},{"verified_at","INTEGER"},{"optional_metadata","TEXT"}})
        &&Projection(db,"native_item_flags",{{"item_id","INTEGER",1},{"account_bound","INTEGER"},{"soulbound","INTEGER"},{"bind_on_use","INTEGER"}})
        &&Projection(db,"reference_record_watermarks",{{"dataset","TEXT",1},{"id","INTEGER",2},{"request_at","INTEGER"}});
}
void CheckContainer(Database::Connection& db){
    RequireSeed(db.Scalar("PRAGMA application_id")==Cache::kPublicApplicationId
        &&db.Scalar("PRAGMA user_version")>0,"Foreign seed identity");
    RequireSeed(db.Scalar("SELECT count(*) FROM sqlite_schema WHERE lower(name) GLOB 'wiki_*'")==0,"Retired mixed public seed layout");
    auto journal=db.Prepare("PRAGMA journal_mode");
    RequireSeed(journal.Step()&&journal.Text(0)=="delete"&&!journal.Step(),"Seed must be standalone DELETE journal");
    // Unknown ordinary tables and indexes may be ignored. Executable schema
    // objects and virtual/shadow tables are not supported by this boundary.
    RequireSeed(db.Scalar("SELECT count(*) FROM sqlite_schema WHERE type NOT IN ('table','index')")==0,"Unsupported seed schema object");
    RequireSeed(db.Scalar("SELECT count(*) FROM pragma_table_list WHERE schema='main' AND type NOT IN ('table')")==0,"Unsupported seed table kind");
    db.Verify();
}
bool LosesPresent(const Json& prior,const Json& incoming);

ItemImportReport ImportItems(Database::Connection& source,Database::Connection& destination,const SeedCancellation& cancel,bool refresh){
    ItemImportReport report;
    if(!ItemsV1(source))return report;
    report.supported=true;
    RequireSeed(source.Scalar("SELECT count(*) FROM reference_items")<=static_cast<int64_t>(MaxItems),"Item count exceeds seed limit");
    {
        auto q=source.Prepare(R"SQL(
SELECT i.id,i.name,i.icon,i.rarity,i.type,i.description,i.chat_link,i.default_skin,
       i.details,i.verified_at,i.optional_metadata,f.account_bound,f.soulbound,f.bind_on_use,w.request_at
FROM reference_items i
LEFT JOIN native_item_flags f ON f.item_id=i.id
LEFT JOIN reference_record_watermarks w ON w.dataset='native_item_flags' AND w.id=i.id
WHERE i.complete=1 ORDER BY i.id
)SQL");
        auto previous=destination.Prepare("SELECT complete,verified_at,type,details,optional_metadata FROM reference_items WHERE id=?");
        Json batch=Json::array();
        Cache::ItemRequestStamps stamps;
        std::set<uint32_t> existing;
        int64_t newest=0;
        const auto maximum=Cache::ReferenceSnapshotTime()+60000000;
        auto flush=[&]{
            if(batch.empty())return;
            std::vector<uint32_t> accepted;
            accepted.reserve(batch.size());
            Cache::StoreItemSnapshot(destination,Cache::ItemDataset::Details,batch,newest,&stamps,nullptr,
                Cache::ItemWriteOrigin::SeedImport,&accepted);
            for(const auto id:accepted){
                if(existing.count(id))++report.updated;
                else ++report.inserted;
            }
            report.retained+=batch.size()-accepted.size();
            batch=Json::array();stamps.clear();existing.clear();newest=0;
        };
        while(q.Step()){
            cancel.Checkpoint();
            Json row;
            uint32_t id=0;int64_t stamp=0;
            try{
                for(int i:{0,1,2,3,4,5,6,7,9,10,11,12,13,14})
                    RequireSeed(!q.IsNull(i),"Missing item source evidence");
                id=PublicCatalog::Id(Json(q.Integer(0)));stamp=q.Integer(9);
                RequireSeed(stamp>0&&stamp<=maximum&&q.Integer(14)==stamp,"Invalid item timestamp");
                row={{"id",id},{"name",q.Text(1)},{"icon",q.Text(2)},{"rarity",q.Text(3)},
                     {"type",q.Text(4)},{"description",q.Text(5)},{"chat_link",q.Text(6)},
                     {"default_skin",Cache::ReferenceId(Json(q.Integer(7)))}};
                if(!q.IsNull(8))row["details"]=Untrusted::Parse(q.Text(8),Untrusted::PublicApi);
                const auto rawExtras=Untrusted::Parse(q.Text(10),Untrusted::PublicApi);
                RequireSeed(rawExtras.is_object(),"Invalid item extras");
                const auto extras=ReferenceExtras::ProjectItem(rawExtras);
                const auto flags=NativeInventory::ParseFlags(extras.at("flags"));
                RequireSeed(q.Integer(11)==int(flags.accountBound)&&q.Integer(12)==int(flags.soulbound)
                    &&q.Integer(13)==int(flags.bindOnUse),"Inconsistent item flags");
                ReferenceExtras::Merge(row,extras);
                auto normalized=PublicCatalog::NormalizeItems(Json::array({row}),{id},true);
                RequireSeed(normalized.rows.size()==1,"Invalid item observation");
            }catch(const Database::Error&){throw;}
            catch(const std::runtime_error&){++report.rejected;continue;}
            catch(const Json::exception&){++report.rejected;continue;}
            previous.Bind(1,id);
            bool retainPartial=false;
            if(previous.Step()){
                existing.insert(id);
                if(previous.Integer(0)==1&&stamp>previous.Integer(1)&&row.at("type")==previous.Text(2)){
                    if(!previous.IsNull(3)){
                        if(!row.contains("details"))retainPartial=true;
                        else if(refresh&&LosesPresent(Untrusted::Parse(previous.Text(3),Untrusted::PublicApi),row.at("details")))retainPartial=true;
                    }
                    if(!previous.IsNull(4)){
                        const auto local=Untrusted::Parse(previous.Text(4),Untrusted::PublicApi);
                        if(refresh&&LosesPresent(local,row))retainPartial=true;
                        for(const auto& [key,value]:local.items()){
                            (void)value;
                            if(!row.contains(key))retainPartial=true;
                        }
                    }
                }
            }
            previous.Reset();
            if(retainPartial){++report.retained;continue;}
            stamps.emplace(id,stamp);newest=std::max(newest,stamp);
            batch.push_back(std::move(row));
            if(batch.size()>=BatchLimit)flush();
        }
        flush();
    }
    return report;
}

bool ValidStamp(int64_t stamp,int64_t maximum){return stamp>0&&stamp<=maximum;}
bool LosesPresent(const Json& prior,const Json& incoming){
    if(!prior.is_object()||!incoming.is_object())return false;
    for(const auto& [key,value]:prior.items()){
        if(!incoming.contains(key))return true;
        if(value.is_object()&&incoming.at(key).is_object()&&LosesPresent(value,incoming.at(key)))return true;
    }
    return false;
}
int64_t RecordStamp(Database::Statement& q,const std::string& key,uint32_t id){
    q.Bind(1,key);q.Bind(2,id);const auto at=q.Step()?q.Integer(0):0;q.Reset();return at;
}
void ImportMarker(Database::Connection& source,Database::Connection& destination,const char* key,int64_t maximum){
    if(!TableV1(source,"reference_freshness"))return;
    const auto at=PublicCatalog::Fresh(source,key);
    if(ValidStamp(at,maximum/1000000)&&at>PublicCatalog::Fresh(destination,key))PublicCatalog::Mark(destination,key,at);
}
// These fixed queries require a coherent ordinal sequence. The runtime
// readers normalize ordered children, so verify before projecting them.
std::set<uint32_t> InvalidOrdinals(Database::Connection& source,
    std::initializer_list<std::pair<const char*,size_t>> children){
    std::set<uint32_t> bad;
    for(const auto& [table,bound]:children){
        auto q=source.Prepare((std::string("SELECT id FROM ")+table+
            " GROUP BY id HAVING min(ordinal)<>0 OR max(ordinal)<>count(*)-1 OR count(*)>"+std::to_string(bound)).c_str());
        while(q.Step())bad.insert(Cache::ReferenceId(Json(q.Integer(0))));
    }
    return bad;
}
using D=Cache::ReferenceDataset;
void QualifyReference(D d,const Json& row){
    const auto id=Cache::ReferenceId(row.at("id"));
    RequireSeed(id||d==D::Dyes,"Invalid reference ID");
    (void)row.at("name").get<std::string>();
    if(d==D::Skills||d==D::Traits){
        if(row.contains("facts"))(void)ReferenceExtras::Project(Json{{"traited_facts",row.at("facts")}},d==D::Skills);
        (void)ReferenceExtras::Project(row,d==D::Skills);
        if(d==D::Traits)for(const char* key:{"tier","order"})RequireSeed(Cache::ReferenceInteger(row,key)>=0&&Cache::ReferenceInteger(row,key)<=INT32_MAX,"Invalid trait position");
        else{(void)Cache::ReferenceId(row.at("specialization"));RequireSeed(row.at("professions").is_array()&&row.at("professions").size()<=256,"Invalid skill professions");}
    }else if(d==D::Specializations){
        for(const char* key:{"minor_traits","major_traits"})for(const auto& v:row.at(key))(void)Cache::ReferenceId(v);
        if(row.contains("weapon_trait"))(void)Cache::SpecializationWeaponTrait(row.at("weapon_trait"));
    }else if(d==D::Dyes){
        for(const char* key:{"base","cloth","leather","metal"})for(size_t i=0;i<3;++i)(void)Cache::ReferenceChannel(row,key,i);
        (void)ReferenceExtras::ProjectDye(row);
    }else (void)ReferenceExtras::ProjectStatSource(row);
}
// Existing readers are reused for bounded ranges; when a malformed row
// prevents a range projection, retry only that range as single identities.
template<class Read,class Visit>
void ReadRange(const std::vector<uint32_t>& ids,Read read,Visit visit,ItemImportReport& report){
    if(ids.empty())return;
    Json rows;
    try{rows=read(ids.front(),ids.back());}
    catch(const Database::Error&){throw;}
    catch(const std::exception& e){
        // Do not treat allocation or other system errors as bad data.
        if(dynamic_cast<const std::bad_alloc*>(&e))throw;
        if(ids.size()==1){++report.rejected;return;}
        for(auto id:ids)ReadRange(std::vector<uint32_t>{id},read,visit,report);
        return;
    }
    for(const auto& row:rows)visit(row);
}
ItemImportReport ImportReference(Database::Connection& source,Database::Connection& dest,D d,
    const char* key,const char* table,std::initializer_list<const char*> tables,
    std::initializer_list<std::pair<const char*,size_t>> children,const SeedCancellation& cancel){
    ItemImportReport report;
    if(!DatasetV1(source,key)||!TablesV1(source,tables)||!TableV1(source,"reference_record_watermarks"))return report;
    report.supported=true;
    const auto maximum=Cache::ReferenceSnapshotTime()+60000000;
    RequireSeed(source.Scalar((std::string("SELECT count(*) FROM ")+table).c_str())<=static_cast<int64_t>(MaxItems),"Reference row bound");
    auto bad=InvalidOrdinals(source,children);
    auto ids=source.Prepare((std::string("SELECT id FROM ")+table+" ORDER BY id").c_str());
    auto sourceStamp=source.Prepare("SELECT request_at FROM reference_record_watermarks WHERE dataset=? AND id=?");
    auto localStamp=dest.Prepare("SELECT request_at FROM reference_record_watermarks WHERE dataset=? AND id=?");
    int64_t localSnapshot=0;Cache::HasReferenceSnapshot(dest,d,&localSnapshot);
    const auto watermark=std::string(Cache::ReferenceName(d));
    std::vector<uint32_t> batch;
    auto flush=[&]{
        if(batch.empty())return;
        std::map<uint32_t,Json> prior;
        for(auto& row:Cache::ReadReferenceRows(dest,d,{{batch.front(),batch.back()}}))prior.emplace(Cache::ReferenceId(row.at("id")),std::move(row));
        std::map<int64_t,Json> accepted;
        std::set<uint32_t> observed;
        auto visit=[&](const Json& row){
            cancel.Checkpoint();
            uint32_t id=0;int64_t at=0;
            try{
                QualifyReference(d,row);id=Cache::ReferenceId(row.at("id"));
                if(!std::binary_search(batch.begin(),batch.end(),id))return;
                observed.insert(id);RequireSeed(!bad.count(id),"Invalid reference children");
                at=RecordStamp(sourceStamp,watermark,id);RequireSeed(ValidStamp(at,maximum),"Invalid reference source stamp");
            }catch(const Database::Error&){throw;}
            catch(const std::runtime_error&){++report.rejected;return;}
            catch(const Json::exception&){++report.rejected;return;}
            const auto old=prior.find(id);
            if(old!=prior.end()){
                const auto local=RecordStamp(localStamp,watermark,id);
                if(at<=(local?local:localSnapshot)||LosesPresent(old->second,row)){++report.retained;return;}
                ++report.updated;
            }else ++report.inserted;
            if(!accepted.count(at))accepted[at]=Json::array();
            accepted[at].push_back(row);
        };
        ReadRange(batch,[&](uint32_t first,uint32_t last){return Cache::ReadReferenceRows(source,d,{{first,last}});},visit,report);
        for(const auto& [at,rows]:accepted)Cache::StoreReferenceObservations(dest,d,rows,at,Cache::ObservationWriteOrigin::SeedImport);
        batch.clear();
    };
    while(ids.Step()){
        cancel.Checkpoint();const auto raw=ids.Integer(0);
        if(raw<0||raw>UINT32_MAX||(!raw&&d!=D::Dyes)){++report.rejected;continue;}
        batch.push_back(static_cast<uint32_t>(raw));if(batch.size()>=BatchLimit)flush();
    }
    flush();
    if(!report.rejected&&(report.inserted+report.updated+report.retained)>0){
        if(d==D::Dyes)ImportMarker(source,dest,"public_dyes",maximum);
        if(d==D::ItemStats)ImportMarker(source,dest,"public_stats",maximum);
    }
    return report;
}
ItemImportReport ImportAchievements(Database::Connection& source,Database::Connection& dest,const SeedCancellation& cancel){
    ItemImportReport report;
    if(!DatasetV1(source,"achievements")||!TablesV1(source,{"achievement_definitions","achievement_names","achievement_tiers","achievement_rewards","achievement_definition_flags","achievement_prerequisites","achievement_bits","reference_record_watermarks"}))return report;
    report.supported=true;
    const auto maximum=Cache::ReferenceSnapshotTime()+60000000;
    RequireSeed(source.Scalar("SELECT count(*) FROM achievement_definitions")<=static_cast<int64_t>(MaxItems),"Achievement row bound");
    auto bad=InvalidOrdinals(source,{{"achievement_tiers",4096},{"achievement_rewards",4096},{"achievement_definition_flags",65536},{"achievement_prerequisites",65536},{"achievement_bits",65536}});
    auto ids=source.Prepare("SELECT id FROM achievement_definitions ORDER BY id");
    auto sourceStamp=source.Prepare("SELECT request_at FROM reference_record_watermarks WHERE dataset=? AND id=?");
    auto localStamp=dest.Prepare("SELECT request_at FROM reference_record_watermarks WHERE dataset=? AND id=?");
    auto name=source.Prepare("SELECT name FROM achievement_names WHERE id=?");
    const auto watermark=std::string(Cache::AchievementDefinitionWatermark);
    std::vector<uint32_t> batch;
    auto flush=[&]{
        if(batch.empty())return;
        const auto prior=Cache::ReadCatalogRows(dest,Cache::AchievementDataset::Definitions,0,{{batch.front(),batch.back()}});
        std::map<int64_t,Json> accepted;
        auto visit=[&](const Json& row){
            cancel.Checkpoint();uint32_t id=0;int64_t at=0;
            try{
                id=AchievementNames::Id(row.at("id"));if(!std::binary_search(batch.begin(),batch.end(),id))return;
                (void)AchievementDefinitions::DecodeStored(row);
                RequireSeed(!bad.count(id)&&row.contains("tiers"),"Invalid achievement source evidence");
                int64_t points=0,count=0;for(const auto& tier:row.at("tiers")){points+=tier.at("points").get<int64_t>();count=tier.at("count").get<int64_t>();}
                RequireSeed(points==row.at("total_ap")&&count==row.at("max_count"),"Invalid achievement totals");
                at=RecordStamp(sourceStamp,watermark,id);RequireSeed(ValidStamp(at,maximum),"Invalid achievement source stamp");
                name.Bind(1,id);const bool matches=name.Step()&&name.Text(0)==row.at("name").get<std::string>();name.Reset();RequireSeed(matches,"Invalid achievement name");
                for(const auto& prerequisite:row.at("prerequisites"))(void)AchievementNames::Id(prerequisite);
            }catch(const Database::Error&){throw;}
            catch(const std::runtime_error&){++report.rejected;return;}
            catch(const Json::exception&){++report.rejected;return;}
            const auto key=std::to_string(id);
            if(prior.contains(key)){
                const auto local=RecordStamp(localStamp,watermark,id);
                if(!local||local>=at||LosesPresent(prior.at(key),row)){++report.retained;return;}
                ++report.updated;
            }else ++report.inserted;
            if(!accepted.count(at))accepted[at]=Json::object();
            accepted[at][key]=row;
        };
        ReadRange(batch,[&](uint32_t first,uint32_t last){return Cache::ReadCatalogRows(source,Cache::AchievementDataset::Definitions,0,{{first,last}});},visit,report);
        for(const auto& [at,rows]:accepted)Cache::StoreAchievementObservations(dest,rows,at);
        batch.clear();
    };
    while(ids.Step()){
        cancel.Checkpoint();const auto raw=ids.Integer(0);if(raw<=0||raw>UINT32_MAX){++report.rejected;continue;}
        batch.push_back(static_cast<uint32_t>(raw));if(batch.size()>=BatchLimit)flush();
    }
    flush();
    if(!report.rejected&&(report.inserted+report.updated+report.retained)>0&&source.Scalar("SELECT count(*) FROM achievement_names")==source.Scalar("SELECT count(*) FROM achievement_definitions"))ImportMarker(source,dest,"ach_name_index_verified",maximum);
    return report;
}
ItemImportReport ImportGroups(Database::Connection& source,Database::Connection& dest,const SeedCancellation& cancel){
    ItemImportReport report;
    if(!DatasetV1(source,"achievement_groups")||!TablesV1(source,{"achievement_groups","achievement_categories","achievement_group_categories","achievement_category_members","reference_freshness"}))return report;
    report.supported=true;
    const auto at=PublicCatalog::Fresh(source,"ach_groups"),local=PublicCatalog::Fresh(dest,"ach_groups");
    const auto total=source.Scalar("SELECT (SELECT count(*) FROM achievement_groups)+(SELECT count(*) FROM achievement_categories)");
    if(!total)return report;
    RequireSeed(total<=static_cast<int64_t>(MaxItems),"Group row bound");
    // Legacy partial group snapshots have no persisted acquisition stamp.
    // Keep their qualified missing identities without inventing one, but
    // never splice unknown-age membership into a complete local snapshot.
    const auto maximum=(Cache::ReferenceSnapshotTime()+60000000)/1000000;
    if(at<0||at>maximum){report.rejected=static_cast<size_t>(total);return report;}
    if(local&&(at<=local)){report.retained=static_cast<size_t>(total);return report;}
    cancel.Checkpoint();VerifyStoredGroupRows(source,at>0);
    auto rows=Cache::ReadCatalogRows(source,Cache::AchievementDataset::Groups,at);
    auto prior=Cache::ReadCatalogRows(dest,Cache::AchievementDataset::Groups,local);
    const bool localWins=!local;
    auto merged=AchievementNames::MergeGroupProjection(prior,rows,localWins);
    bool complete=at>0;
    if(localWins&&complete){
        // An unknown-age conflicting local membership cannot establish a
        // single verified hierarchy merely because the seed was complete.
        for(const auto& g:rows.at("groups"))for(const auto& p:prior.at("groups"))
            if(g.at("id")==p.at("id")&&g!=p)complete=false;
        for(const auto& [id,row]:rows.at("categories").items())
            if(prior.at("categories").contains(id)&&prior.at("categories").at(id)!=row)complete=false;
    }
    for(const auto& group:merged.at("groups"))for(const auto& id:group.at("categories"))
        if(!merged.at("categories").contains(std::to_string(AchievementNames::Id(id))))complete=false;
    for(const auto& group:rows.at("groups")){
        const bool exists=std::any_of(prior.at("groups").begin(),prior.at("groups").end(),[&](const Json& old){return old.at("id")==group.at("id");});
        if(!exists)++report.inserted;else if(localWins)++report.retained;else ++report.updated;
    }
    for(const auto& [id,row]:rows.at("categories").items()){
        (void)row;
        if(!prior.at("categories").contains(id))++report.inserted;else if(localWins)++report.retained;else ++report.updated;
    }
    if(complete)Cache::StoreGroupObservation(dest,merged,at,true,false);
    else Cache::WriteCatalogRows(dest,Cache::AchievementDataset::Groups,merged);
    return report;
}
ItemImportReport ImportAdditional(Database::Connection& source,Database::Connection& dest,const std::string& key,const SeedCancellation& cancel,bool refresh){
    ItemImportReport report;
    if(!DatasetV1(source,key.c_str())||!TablesV1(source,{"public_additional_snapshots","public_additional_definitions","public_additional_values"}))return report;
    report.supported=true;
    std::vector<AdditionalCatalog::Definition> rows;
    std::map<std::string,int64_t> stamps;
    int64_t observed=0,priorCoverage=0,sourceCoverage=0;
    bool complete=false;
    {
        std::vector<std::string> rejected;
        auto snap=AdditionalCatalog::Read(source,key,&rejected);report.rejected=rejected.size();
        if(!snap.observed)return report;
        const auto maximum=Cache::ReferenceSnapshotTime()+60000000;
        if(!ValidStamp(snap.observed,maximum)){report.rejected+=snap.definitions.size();return report;}
        auto local=AdditionalCatalog::Read(dest,key);
        priorCoverage=AdditionalCatalog::Stamp(dest,key);
        observed=snap.observed;sourceCoverage=snap.stamp;
        complete=sourceCoverage==observed&&!report.rejected;
        // Read validates exact typed round trips. Move canonical definitions
        // into the selected set; only project overlapping identities to JSON
        // when the existing richer-evidence comparison actually needs it.
        std::map<std::string,AdditionalCatalog::Definition*> prior;
        for(auto& def:local.definitions)prior.emplace(def.id,&def);
        rows.reserve(snap.definitions.size());
        for(auto& def:snap.definitions){
            cancel.Checkpoint();
            const auto at=snap.recordStamps.at(def.id);
            auto old=local.recordStamps.find(def.id);
            if(old!=local.recordStamps.end()){
                auto& localDef=*prior.at(def.id);
                const bool missing=(refresh||old->second<at)&&LosesPresent(
                    AdditionalCatalog::Decode(key,localDef),AdditionalCatalog::Decode(key,def));
                if(old->second>=at||missing){
                    ++report.retained;
                    if(refresh&&missing)complete=false;
                    if(refresh&&old->second>observed){complete=false;continue;}
                    // The selected record retains the original identity and
                    // evidence. Existing Store's timestamp guard still applies.
                    stamps.emplace(def.id,old->second<=observed?old->second:at);
                    rows.push_back(std::move(localDef));
                    continue;
                }
                ++report.updated;
            }else ++report.inserted;
            stamps.emplace(def.id,at);
            rows.push_back(std::move(def));
        }
    } // Release unselected snapshots before the persistence pass.
    if(!rows.empty()){
        AdditionalCatalog::StoreImportedDefinitions(dest,key,rows,observed,complete,stamps);
        AdditionalCatalog::RememberImportedCoverage(dest,key,std::max(priorCoverage,complete?sourceCoverage:int64_t(0)));
    }
    return report;
}

ItemImportReport ImportItemCoverage(Database::Connection& source,Database::Connection& dest,const ItemImportReport& details,const SeedCancellation& cancel){
    ItemImportReport report;
    if(!DatasetV1(source,"item_coverage")||!TablesV1(source,{"public_item_index","public_upgrade_items","commerce_skin_items","commerce_item_name_ids","commerce_vendor_prices","reference_freshness"})||!ItemsV1(source))return report;
    report.supported=true;
    const auto discovery=PublicCatalog::Fresh(source,"public_item_discovery"),upgrades=PublicCatalog::Fresh(source,"public_upgrades"),mapping=PublicCatalog::Fresh(source,"commerce_item_map");
    const auto maximum=(Cache::ReferenceSnapshotTime()+60000000)/1000000;
    // A partial opening index does not establish exact successful coverage.
    // Import details independently, but do not mark the partial scan ready.
    if(!discovery&&!upgrades&&!mapping)return report;
    RequireSeed(ValidStamp(discovery,maximum)&&ValidStamp(upgrades,maximum)&&ValidStamp(mapping,maximum)&&upgrades<=discovery&&mapping<=discovery,"Invalid item coverage times");
    RequireSeed(details.supported&&!details.rejected,"Incomplete qualified item details");
    RequireSeed(source.Scalar("SELECT count(*) FROM public_item_index")<=static_cast<int64_t>(MaxItems)
        &&source.Scalar("SELECT count(*) FROM public_item_index WHERE id NOT IN (SELECT id FROM reference_items WHERE complete=1)")==0
        &&source.Scalar("SELECT count(*) FROM reference_items WHERE complete<>1 OR id NOT IN (SELECT id FROM public_item_index)")==0,
        "Invalid item index membership");
    RequireSeed(source.Scalar("SELECT count(DISTINCT kind) FROM public_upgrade_items")==5&&source.Scalar("SELECT count(*) FROM commerce_skin_items")>0,"Incomplete source item coverage");
    // Check the source's derived classification and coherent Commerce
    // mapping with existing verification, never re-fetch public indexes.
    VerifyStoredCommerce(source);
    auto classified=source.Prepare("SELECT i.id,i.type,i.details,u.kind FROM reference_items i LEFT JOIN public_upgrade_items u ON u.id=i.id WHERE i.complete=1");
    while(classified.Step()){
        cancel.Checkpoint();
        Json row={{"type",classified.Text(1)}};
        if(row.at("type")=="UpgradeComponent"&&!classified.IsNull(2))row["details"]=Untrusted::Parse(classified.Text(2),Untrusted::PublicApi);
        const auto kind=PublicCatalog::Kind(row);
        RequireSeed(kind.empty()?classified.IsNull(3):!classified.IsNull(3)&&classified.Text(3)==kind,"Invalid source upgrade classification");
    }
    RequireSeed(source.Scalar("SELECT count(*) FROM commerce_skin_items WHERE skin_id NOT BETWEEN 1 AND 4294967295 OR ordinal<0 OR item_id NOT IN (SELECT id FROM public_item_index)")==0
        &&source.Scalar("SELECT count(*) FROM commerce_vendor_prices WHERE skin_id NOT BETWEEN 1 AND 4294967295 OR copper NOT BETWEEN 0 AND 2147483647")==0,"Invalid source Commerce mapping");
    std::set<uint32_t> index;auto q=source.Prepare("SELECT id FROM public_item_index ORDER BY id");
    while(q.Step()){cancel.Checkpoint();index.insert(PublicCatalog::Id(Json(q.Integer(0))));}
    const auto oldDiscovery=PublicCatalog::Fresh(dest,"public_item_discovery"),oldUpgrades=PublicCatalog::Fresh(dest,"public_upgrades");
    if(!PublicCatalog::StoreImportedItemCoverage(dest,index,discovery,upgrades)){report.retained=index.size();return report;}
    if(!oldDiscovery)report.inserted=index.size();else if(discovery>oldDiscovery||upgrades>oldUpgrades)report.updated=index.size();else report.retained=index.size();
    if(mapping>PublicCatalog::Fresh(dest,"commerce_item_map")){
        auto data=Cache::ReadCommerceMappingRows(source);
        // Every mapping name is backed by the exact item observation already
        // merged above. Existing full observations retain their own name.
        Cache::StoreCommerceMapping(dest,data,mapping);
    }
    return report;
}
// Small independently watermarked public records use the same typed
// normalization and write paths as live requests. A seed is not a retry
// outcome or a new index observation.
enum class SmallKind { Currency, Pet, Legend, Vault };
ItemImportReport ImportSmall(Database::Connection& source,Database::Connection& dest,SmallKind kind,
    const char* key,const char* table,const char* watermark,std::initializer_list<const char*> tables,const SeedCancellation& cancel){
    ItemImportReport report;
    if(!DatasetV1(source,key)||!TablesV1(source,tables)||!TableV1(source,"reference_record_watermarks"))return report;
    report.supported=true;
    const auto maximum=Cache::ReferenceSnapshotTime()+60000000;
    RequireSeed(source.Scalar((std::string("SELECT count(*) FROM ")+table).c_str())<=static_cast<int64_t>(MaxItems),"Small catalogue row bound");
    const char* sql=kind==SmallKind::Currency?"SELECT id,name,description,sort_order,icon,icon_known FROM native_currencies ORDER BY id":
        kind==SmallKind::Pet?"SELECT id,name,icon,description,skills_known FROM public_pets ORDER BY id":
        kind==SmallKind::Legend?"SELECT code,api_id,swap_skill,name,icon,heal,elite,utilities_known FROM public_legends ORDER BY code":
        "SELECT id,title,track,acclaim FROM public_vault_objectives ORDER BY id";
    auto rows=source.Prepare(sql);
    auto stamps=source.Prepare("SELECT request_at FROM reference_record_watermarks WHERE dataset=? AND id=?");
    auto localStamps=dest.Prepare("SELECT request_at FROM reference_record_watermarks WHERE dataset=? AND id=?");
    const char* localSql=kind==SmallKind::Currency?"SELECT icon_known FROM native_currencies WHERE id=?":
        kind==SmallKind::Pet?"SELECT description,skills_known FROM public_pets WHERE id=?":
        kind==SmallKind::Legend?"SELECT api_id,heal,elite,utilities_known FROM public_legends WHERE code=?":
        "SELECT id FROM public_vault_objectives WHERE id=?";
    auto old=dest.Prepare(localSql);
    while(rows.Step()){
        cancel.Checkpoint();
        uint32_t id=0;int64_t at=0;Json row,skills=Json::array();
        try{
            id=PublicCatalog::Id(Json(rows.Integer(0)));
            at=RecordStamp(stamps,watermark,id);RequireSeed(at>=1000000&&ValidStamp(at,maximum),"Invalid small catalogue timestamp");
            if(kind==SmallKind::Currency){
                RequireSeed(rows.Integer(5)==1,"Unqualified currency icon state");
                row={{"id",id},{"name",rows.Text(1)},{"description",rows.Text(2)},{"order",rows.Integer(3)},{"icon",rows.Text(4)}};
                RequireSeed(NativeInventory::NormalizeCurrencies(Json::array({row})).rows.size()==1,"Invalid currency row");
            }else if(kind==SmallKind::Pet){
                row={{"id",id},{"name",rows.Text(1)},{"icon",rows.Text(2)}};
                if(!rows.IsNull(3))row["description"]=rows.Text(3);
                RequireSeed(rows.Integer(4)==0||rows.Integer(4)==1,"Invalid pet evidence");
                auto child=source.Prepare("SELECT ordinal,skill_id FROM public_pet_skills WHERE pet_id=? ORDER BY ordinal");child.Bind(1,id);
                if(rows.Integer(4))row["skills"]=Json::array();
                while(child.Step()){
                    RequireSeed(row.contains("skills")&&row["skills"].size()<64&&child.Integer(0)==static_cast<int64_t>(row["skills"].size()),"Invalid pet skill evidence");
                    row["skills"].push_back({{"id",PublicCatalog::Id(Json(child.Integer(1)))}});
                }
                (void)PublicCatalog::ParsePets(Json::array({row}));
            }else if(kind==SmallKind::Legend){
                RequireSeed(rows.Integer(7)==0||rows.Integer(7)==1,"Invalid legend evidence");
                const auto swap=PublicCatalog::Id(Json(rows.Integer(2)));
                row={{"code",id},{"id",rows.Text(1)},{"swap",swap}};
                if(!rows.IsNull(5))row["heal"]=Cache::ReferenceId(Json(rows.Integer(5)));
                if(!rows.IsNull(6))row["elite"]=Cache::ReferenceId(Json(rows.Integer(6)));
                if(rows.Integer(7))row["utilities"]=Json::array();
                auto child=source.Prepare("SELECT ordinal,skill_id FROM public_legend_utilities WHERE code=? ORDER BY ordinal");child.Bind(1,id);
                while(child.Step()){
                    RequireSeed(row.contains("utilities")&&row["utilities"].size()<64&&child.Integer(0)==static_cast<int64_t>(row["utilities"].size()),"Invalid legend utility evidence");
                    row["utilities"].push_back(PublicCatalog::Id(Json(child.Integer(1))));
                }
                RequireSeed(PublicCatalog::SourceStringId(row.at("id"))==rows.Text(1),"Invalid legend identity");
                // Invocation name/icon are the values retained with the
                // legend observation, not a potentially newer skill name.
                auto invocation=dest.Prepare("SELECT 1 FROM reference_skills WHERE id=?");invocation.Bind(1,swap);
                RequireSeed(invocation.Step(),"Missing independent legend invocation");
                skills.push_back({{"id",swap},{"name",rows.Text(3)},{"icon",rows.Text(4)}});
                (void)PublicCatalog::ParseLegends(Json::array({row}),skills);
                auto identity=dest.Prepare("SELECT code FROM public_legends WHERE api_id=?");identity.Bind(1,rows.Text(1));
                RequireSeed(!identity.Step()||identity.Integer(0)==id,"Conflicting local legend identity");
            }else{
                row={{"id",id},{"title",rows.Text(1)},{"track",rows.Text(2)},{"acclaim",rows.Integer(3)}};
                (void)PublicCatalog::ParseObjectives(Json::array({row}));
            }
        }catch(const Database::Error&){throw;}
        catch(const std::runtime_error&){++report.rejected;continue;}
        catch(const Json::exception&){++report.rejected;continue;}
        const auto local=RecordStamp(localStamps,watermark,id);
        old.Bind(1,id);const bool exists=old.Step();bool retain=exists&&local>=at;
        if(exists&&kind==SmallKind::Pet)
            retain=retain||(!old.IsNull(0)&&!row.contains("description"))||(old.Integer(1)&&!row.contains("skills"));
        if(exists&&kind==SmallKind::Legend){
            if(old.Text(0)!=row.at("id").get<std::string>()){old.Reset();++report.rejected;continue;}
            retain=retain||(!old.IsNull(1)&&!row.contains("heal"))||(!old.IsNull(2)&&!row.contains("elite"))||(old.Integer(3)&&!row.contains("utilities"));
        }
        // A legacy local currency without a per-record stamp may be filled
        // by an independently verified definition; otherwise unknown-age
        // local observations win rather than being assigned a fictional age.
        if(exists&&!local&&kind!=SmallKind::Currency)retain=true;
        old.Reset();if(retain){++report.retained;continue;}
        const auto batch=Json::array({row});
        using O=Cache::ObservationWriteOrigin;
        if(kind==SmallKind::Currency)NativeInventory::StoreCurrencyRows(dest,batch,at);
        else if(kind==SmallKind::Pet)PublicCatalog::StorePets(dest,PublicCatalog::ParsePets(batch),at/1000000,false,at,O::SeedImport);
        else if(kind==SmallKind::Legend)PublicCatalog::StoreLegends(dest,PublicCatalog::ParseLegends(batch,skills),at/1000000,false,at,O::SeedImport);
        else PublicCatalog::StoreObjectives(dest,PublicCatalog::ParseObjectives(batch),at/1000000,false,at,O::SeedImport);
        if(exists)++report.updated;else ++report.inserted;
    }
    if(kind!=SmallKind::Currency&&!report.rejected&&(report.inserted+report.updated+report.retained)>0)
        ImportMarker(source,dest,watermark,maximum);
    return report;
}

std::set<uint32_t> InvalidOwnedOrdinals(Database::Connection& source,const char* table,const char* owner,const char* group,size_t bound){
    std::set<uint32_t> bad;
    auto q=source.Prepare((std::string("SELECT ")+owner+" FROM "+table+" GROUP BY "+group+
        " HAVING min(ordinal)<>0 OR max(ordinal)<>count(*)-1 OR count(*)>"+std::to_string(bound)).c_str());
    while(q.Step())bad.insert(Cache::ReferenceId(Json(q.Integer(0))));
    return bad;
}
ItemImportReport ImportSkins(Database::Connection& source,Database::Connection& dest,const SeedCancellation& cancel){
    ItemImportReport report;
    if(!DatasetV1(source,"skins")||!TablesV1(source,{"skins","skin_flags","skin_restrictions","skin_dye_materials","skin_extra_snapshots","skin_dye_layouts","skin_dye_slots"}))return report;
    report.supported=true;
    const auto maximum=Cache::ReferenceSnapshotTime()+60000000;
    RequireSeed(source.Scalar("SELECT count(*) FROM skins")<=static_cast<int64_t>(MaxItems),"Skin row bound");
    std::set<uint32_t> bad;
    auto invalid=[&](const char* table,const char* group,size_t bound){auto b=InvalidOwnedOrdinals(source,table,"skin_id",group,bound);bad.insert(b.begin(),b.end());};
    invalid("skin_flags","skin_id",256);invalid("skin_restrictions","skin_id",256);
    invalid("skin_dye_materials","skin_id",4);invalid("skin_dye_slots","skin_id,field,variant",4);
    auto rows=source.Prepare("SELECT id,catalog,fashion,common_verified_at,catalog_verified_at,dye_verified_at FROM skins ORDER BY id");
    auto extraAt=source.Prepare("SELECT field,observed_at FROM skin_extra_snapshots WHERE skin_id=?");
    auto old=dest.Prepare("SELECT common_verified_at,catalog_verified_at,dye_verified_at FROM skins WHERE id=?");
    auto oldExtra=dest.Prepare("SELECT observed_at FROM skin_extra_snapshots WHERE skin_id=? AND field=?");
    auto missingLayout=source.Prepare("SELECT count(*) FROM skin_extra_snapshots s WHERE skin_id=? AND field='default_dyes' AND NOT EXISTS(SELECT 1 FROM skin_dye_layouts l WHERE l.skin_id=s.skin_id AND l.field=s.field AND l.variant='')");
    Json batch=Json::array();Cache::SkinFieldObservations evidence;
    auto flush=[&]{if(!batch.empty())Cache::StoreSkinRows(dest,Cache::SkinProjection::Catalog,batch,nullptr,nullptr,&evidence);batch=Json::array();evidence.clear();};
    while(rows.Step()){
        cancel.Checkpoint();uint32_t id=0;Cache::SkinFieldObservation stamps;Json row;
        try{
            id=PublicCatalog::Id(Json(rows.Integer(0)));RequireSeed(!bad.count(id)&&rows.Integer(1)==1&&rows.Integer(2)==0,"Invalid seed skin membership");
            stamps.common=rows.Integer(3);stamps.catalog=rows.Integer(4);stamps.dye=rows.Integer(5);
            RequireSeed(ValidStamp(stamps.common,maximum)&&ValidStamp(stamps.catalog,maximum)&&stamps.dye>=0&&stamps.dye<=maximum,"Invalid skin stamps");
            row=Cache::CommittedSkin(source,id);
            RequireSeed(!row.contains("dye_slot_count")||(stamps.dye>0&&row.at("dye_slot_count").get<int64_t>()>=0&&row.at("dye_slot_count").get<int64_t>()<=4),"Invalid seed dye count");
            RequireSeed(row.contains("dye_slot_count")||!stamps.dye,"Dye watermark without evidence");
            missingLayout.Bind(1,id);const bool layouts=missingLayout.Step()&&missingLayout.Integer(0)==0;missingLayout.Reset();RequireSeed(layouts,"Missing seed dye layout");
            const auto extras=Cache::ReadSkinExtras(source,id);
            extraAt.Bind(1,id);
            while(extraAt.Step()){
                const auto key=extraAt.Text(0);if(key!="description"&&key!="damage_type"&&key!="default_dyes"&&key!="dye_overrides")continue;
                const auto at=extraAt.Integer(1);RequireSeed(ValidStamp(at,maximum)&&extras.contains(key),"Invalid skin extra stamp");
                auto value=key=="default_dyes"?Cache::SkinDyeSlots(extras.at(key)):key=="dye_overrides"?Cache::SkinDyeOverrides(extras.at(key)):Cache::SkinText(extras.at(key));
                row[key]=std::move(value);stamps.extras.emplace(key,at);
            }
            extraAt.Reset();
        }catch(const Database::Error&){throw;}
        catch(const std::runtime_error&){extraAt.Reset();++report.rejected;continue;}
        catch(const Json::exception&){extraAt.Reset();++report.rejected;continue;}
        old.Bind(1,id);const bool exists=old.Step();
        bool newer=!exists||stamps.common>old.Integer(0)||stamps.catalog>old.Integer(1)||stamps.dye>old.Integer(2);old.Reset();
        for(const auto& [field,at]:stamps.extras){oldExtra.Bind(1,id);oldExtra.Bind(2,field);if(!oldExtra.Step()||at>oldExtra.Integer(0))newer=true;oldExtra.Reset();}
        if(!exists)++report.inserted;else if(newer)++report.updated;else ++report.retained;
        batch.push_back(std::move(row));evidence.emplace(id,std::move(stamps));if(batch.size()>=BatchLimit)flush();
    }
    flush();
    if(!report.rejected&&(report.inserted+report.updated+report.retained)>0){ImportMarker(source,dest,"skin_catalog",maximum);ImportMarker(source,dest,"public_skins",maximum);}
    return report;
}
ItemImportReport ImportProfessions(Database::Connection& source,Database::Connection& dest,const SeedCancellation& cancel){
    ItemImportReport report;
    if(!DatasetV1(source,"professions")||!TablesV1(source,{"public_professions","public_profession_specs","public_profession_palettes","public_profession_weapons","public_profession_weapon_flags","public_profession_weapon_skills","public_profession_extra_snapshots","public_profession_training","public_profession_training_steps","public_profession_flags","public_profession_skills","reference_freshness"}))return report;
    report.supported=true;
    const auto maximum=(Cache::ReferenceSnapshotTime()+60000000)/1000000;
    for(const auto& id:ProfessionMetadata::Names()){
        cancel.Checkpoint();
        const auto at=ProfessionMetadata::ReadStamps(source,id).success;
        if(!at)continue;
        auto extraStamp=source.Prepare("SELECT field,observed_at FROM public_profession_extra_snapshots WHERE profession=?");
        auto prior=dest.Prepare("SELECT observed_at FROM public_profession_extra_snapshots WHERE profession=? AND field=?");
        std::optional<ProfessionMetadata::Record> row;Json extras;std::map<std::string,int64_t> stamps;
        try{
            RequireSeed(ValidStamp(at,maximum),"Invalid profession source stamp");
            row=ProfessionMetadata::Read(source,id);RequireSeed(row.has_value(),"Invalid profession observation");
            extras=ProfessionMetadata::ReadExtras(source,id);
            extraStamp.Bind(1,id);
            while(extraStamp.Step()){
                const auto field=extraStamp.Text(0);if(field!="flags"&&field!="skills"&&field!="training")continue;
                const auto observed=extraStamp.Integer(1);RequireSeed(ValidStamp(observed,maximum)&&extras.contains(field),"Invalid profession field evidence");
                stamps.emplace(field,observed);
            }
        }catch(const Database::Error&){throw;}
        catch(const std::runtime_error&){++report.rejected;continue;}
        catch(const Json::exception&){++report.rejected;continue;}
        const auto local=ProfessionMetadata::ReadStamps(dest,id).success;
        bool changed=false;const bool exists=ProfessionMetadata::Read(dest,id).has_value();
        if(!exists||at>local){ProfessionMetadata::Store(dest,*row,at,Cache::ObservationWriteOrigin::SeedImport);changed=true;}
        for(const auto& [field,observed]:stamps){
            prior.Bind(1,id);prior.Bind(2,field);const bool stale=prior.Step()&&prior.Integer(0)>=observed;prior.Reset();
            if(stale)continue;
            row->extras=Json{{field,extras.at(field)}};ProfessionMetadata::StoreExtras(dest,*row,observed);changed=true;
        }
        if(!exists)++report.inserted;else if(changed)++report.updated;else ++report.retained;
    }
    return report;
}
ItemImportReport ImportGeography(Database::Connection& source,Database::Connection& dest,const SeedCancellation& cancel,bool refresh){
    ItemImportReport report;
    if(!DatasetV1(source,"geography")||!TablesV1(source,{"geography_scopes","geography_facts","geography_occurrences","geography_expected","geography_catalog"}))return report;
    report.supported=true;
    const auto maximum=Cache::ReferenceSnapshotTime()+60000000;
    RequireSeed(source.Scalar("SELECT count(*) FROM geography_scopes")<=static_cast<int64_t>(Geography::MaxScopes),"Geography scope bound");
    auto q=source.Prepare("SELECT scope FROM geography_scopes ORDER BY scope");
    std::set<std::string> accepted;
    while(q.Step()){
        cancel.Checkpoint();Geography::Scope scope;Geography::ScopeEvidence evidence;
        try{scope=Geography::ParseScope(q.Text(0));evidence=Geography::ReadEvidence(source,scope,maximum);}
        catch(const Database::Error&){throw;}
        catch(const std::runtime_error&){++report.rejected;continue;}
        catch(const Json::exception&){++report.rejected;continue;}
        const auto old=Geography::ReadState(dest,scope);
        if(refresh&&old.observed&&evidence.projection.complete&&evidence.state.observed>old.observed){
            const auto existing=Geography::Read(dest,scope);
            std::map<std::string,const Geography::Fact*> fields;
            for(const auto& entry:existing)fields.emplace(entry.key,&entry.fact);
            for(const auto& entry:evidence.projection.entries){
                const auto before=fields.find(entry.key);
                if(before!=fields.end()&&Geography::LosesEvidence(*before->second,entry.fact)){
                    evidence.projection.complete=evidence.state.complete=false;
                    evidence.state.success=0;
                    break;
                }
            }
        }
        if(Geography::Store(dest,scope,evidence.projection,evidence.state.observed,&evidence,Geography::OrphanPrune::DeferWithinTransaction)){
            if(old.observed)++report.updated;else ++report.inserted;
        }else ++report.retained;
        accepted.insert(scope.Key());
    }
    // The dataset savepoint encloses every scope and this final cleanup.
    // Unchanged imports do not scan or write the facts table.
    if(report.inserted||report.updated){cancel.Checkpoint();Geography::PruneOrphanFacts(dest);}
    auto marker=source.Prepare("SELECT observed_us,stable FROM geography_catalog WHERE singleton=1");
    if(marker.Step()){
        const auto at=marker.Integer(0),stable=marker.Integer(1);
        RequireSeed(ValidStamp(at,maximum)&&(stable==0||stable==1),"Invalid geography catalogue evidence");
        auto current=dest.Prepare("SELECT observed_us FROM geography_catalog WHERE singleton=1");
        if(!current.Step()||at>current.Integer(0)){
            std::set<std::string> expected;
            auto e=source.Prepare("SELECT scope FROM geography_expected");
            while(e.Step()){auto scope=Geography::ParseScope(e.Text(0));expected.insert(scope.Key());RequireSeed(expected.size()<=Geography::MaxScopes,"Geography coverage bound");}
            const bool qualified=stable==1&&!report.rejected&&!expected.empty()&&std::includes(accepted.begin(),accepted.end(),expected.begin(),expected.end());
            Geography::SetCoverage(dest,expected,at,qualified);
        }
    }
    return report;
}

ImportReport ImportSession(Database::Connection& destination,const std::filesystem::path& stagedSource,
    const SeedCancellation& cancel,bool itemsOnly,ImportTimings* timings=nullptr,bool refresh=false){
    const auto sourceStarted=ImportTimings::Clock::now();
    cancel.Checkpoint();
    RequireSeed(RegularSeedFile(stagedSource,MaxSeedDatabaseBytes),"Invalid seed file");
    RequireStandaloneSeedFile(stagedSource);
    const auto bytes=std::filesystem::file_size(stagedSource);
    const auto digest=DigestFile(stagedSource,bytes,MaxSeedDatabaseBytes,cancel);
    Database::Connection source(stagedSource.u8string(),Database::Connection::OpenMode::ReadOnly);
    source.BoundUntrustedRead(std::chrono::seconds(90),cancel.cancelled,cancel.context);
    Database::Transaction read(source,Database::Transaction::Mode::Read);
    CheckContainer(source);
    RequireSeed(destination.Scalar("PRAGMA application_id")==Cache::kPublicApplicationId
        &&destination.Scalar("PRAGMA user_version")==Cache::kPublicSchemaVersion,"Foreign destination identity");
    if(timings)timings->Record("source_validation",sourceStarted);
    const auto mergeStarted=ImportTimings::Clock::now();
    const auto before=timings?destination.Scalar("SELECT total_changes()"):0;
    const auto inventory=timings?Cache::InventoryPublicGeneration():0;
    const auto acquisition=timings?Cache::AcquisitionPublicGeneration():0;
    Database::Transaction write(destination);
    ImportReport report;
    auto run=[&](const std::string& key,auto import){
        const auto started=ImportTimings::Clock::now();
        const auto prior=timings?destination.Scalar("SELECT total_changes()"):0;
        cancel.Checkpoint();
        destination.Exec("SAVEPOINT seed_dataset");
        try{report[key]=import();destination.Exec("RELEASE seed_dataset");}
        catch(const Database::Error& e){if((e.code&255)!=SQLITE_CONSTRAINT)throw;destination.Exec("ROLLBACK TO seed_dataset; RELEASE seed_dataset");report[key].failed=true;}
        catch(const std::runtime_error&){cancel.Checkpoint();destination.Exec("ROLLBACK TO seed_dataset; RELEASE seed_dataset");report[key].failed=true;}
        catch(const Json::exception&){destination.Exec("ROLLBACK TO seed_dataset; RELEASE seed_dataset");report[key].failed=true;}
        catch(const std::logic_error&){destination.Exec("ROLLBACK TO seed_dataset; RELEASE seed_dataset");report[key].failed=true;}
        if(timings){
            timings->Record("dataset:"+key,started);
            timings->datasetChanges[key]=destination.Scalar("SELECT total_changes()")-prior;
        }
    };
    run("item_details",[&]{return ImportItems(source,destination,cancel,refresh);});
    if(!itemsOnly){
        auto reference=[&](D d,const char* key,const char* table,std::initializer_list<const char*> tables,
                std::initializer_list<std::pair<const char*,size_t>> children){
            run(key,[&]{return ImportReference(source,destination,d,key,table,tables,children,cancel);});
        };
        reference(D::Specializations,"specializations","reference_specializations",{"reference_specializations","reference_specializations_minor_traits","reference_specializations_major_traits"},{{"reference_specializations_minor_traits",256},{"reference_specializations_major_traits",256}});
        reference(D::Traits,"traits","reference_traits",{"reference_traits"},{});
        reference(D::Skills,"skills","reference_skills",{"reference_skills","reference_skills_professions"},{{"reference_skills_professions",256}});
        reference(D::ItemStats,"itemstats","reference_itemstats",{"reference_itemstats","reference_itemstats_attributes"},{{"reference_itemstats_attributes",128}});
        reference(D::Dyes,"colors","reference_dyes",{"reference_dyes","reference_dye_categories","reference_dye_materials"},{{"reference_dye_categories",256}});
        run("item_coverage",[&]{return ImportItemCoverage(source,destination,report.at("item_details"),cancel);});
        run("currencies",[&]{return ImportSmall(source,destination,SmallKind::Currency,"currencies","native_currencies","native_currencies",{"native_currencies"},cancel);});
        run("pets",[&]{return ImportSmall(source,destination,SmallKind::Pet,"pets","public_pets","public_pets",{"public_pets","public_pet_skills"},cancel);});
        run("legends",[&]{return ImportSmall(source,destination,SmallKind::Legend,"legends","public_legends","public_legends",{"public_legends","public_legend_utilities"},cancel);});
        run("vault",[&]{return ImportSmall(source,destination,SmallKind::Vault,"vault","public_vault_objectives","public_vault",{"public_vault_objectives"},cancel);});
        run("achievements",[&]{return ImportAchievements(source,destination,cancel);});
        run("achievement_groups",[&]{return ImportGroups(source,destination,cancel);});
        run("skins",[&]{return ImportSkins(source,destination,cancel);});
        run("professions",[&]{return ImportProfessions(source,destination,cancel);});
        run("geography",[&]{return ImportGeography(source,destination,cancel,refresh);});
        for(const auto* key:AdditionalCatalog::Datasets)run(key,[&]{return ImportAdditional(source,destination,key,cancel,refresh);});
    }
    if(timings)timings->Record("merge",mergeStarted);
    const auto verificationStarted=ImportTimings::Clock::now();
    cancel.Checkpoint();RequireStandaloneSeedFile(stagedSource);
    RequireSeed(RegularSeedFile(stagedSource,MaxSeedDatabaseBytes)
        &&DigestFile(stagedSource,bytes,MaxSeedDatabaseBytes,cancel)==digest,"Seed changed during import");
    if(!itemsOnly&&!HasQualifiedImport(report))return report;
    destination.Verify();read.Commit();cancel.Checkpoint();write.Commit();
    if(timings){
        timings->Record("final_verification_and_commit",verificationStarted);
        timings->rowChanges=destination.Scalar("SELECT total_changes()")-before;
        timings->inventoryInvalidations=Cache::InventoryPublicGeneration()-inventory;
        timings->acquisitionInvalidations=Cache::AcquisitionPublicGeneration()-acquisition;
    }
    return report;
}
}
void VerifyCompatibleSeedContainer(const std::filesystem::path& file,const SeedCancellation& cancel){
    cancel.Checkpoint();
    RequireSeed(RegularSeedFile(file,MaxSeedDatabaseBytes),"Invalid seed database file");
    RequireStandaloneSeedFile(file);
    const auto bytes=std::filesystem::file_size(file);
    const auto digest=DigestFile(file,bytes,MaxSeedDatabaseBytes,cancel);
    {
        Database::Connection source(file.u8string(),Database::Connection::OpenMode::ReadOnly);
        source.BoundUntrustedRead(std::chrono::seconds(90),cancel.cancelled,cancel.context);
        Database::Transaction read(source,Database::Transaction::Mode::Read);
        CheckContainer(source);
        // At least one recognizable representation must contain observations.
        // Full per-record admission remains the startup importer's job.
        bool candidate=ItemsV1(source)&&source.Scalar("SELECT EXISTS(SELECT 1 FROM reference_items)");
        const std::pair<const char*,const char*> datasets[]={
            {"skills","reference_skills"},{"traits","reference_traits"},{"specializations","reference_specializations"},
            {"itemstats","reference_itemstats"},{"colors","reference_dyes"},{"currencies","native_currencies"},
            {"pets","public_pets"},{"legends","public_legends"},{"vault","public_vault_objectives"},
            {"achievements","achievement_definitions"},{"achievement_groups","achievement_groups"},
            {"skins","skins"},{"professions","public_professions"},{"geography","geography_scopes"}};
        for(const auto& [key,table]:datasets){
            cancel.Checkpoint();
            if(DatasetV1(source,key)&&TableV1(source,table)&&source.Scalar((std::string("SELECT EXISTS(SELECT 1 FROM ")+table+")").c_str()))candidate=true;
        }
        for(const auto* key:AdditionalCatalog::Datasets){
            cancel.Checkpoint();
            if(DatasetV1(source,key)&&TablesV1(source,{"public_additional_definitions","public_additional_values","public_additional_snapshots"})){
                auto q=source.Prepare("SELECT EXISTS(SELECT 1 FROM public_additional_definitions WHERE dataset=?)");
                q.Bind(1,std::string(key));if(q.Step()&&q.Integer(0))candidate=true;
            }
        }
        RequireSeed(candidate,"No recognizable seed observations");
        read.Commit();
    }
    RequireStandaloneSeedFile(file);
    RequireSeed(DigestFile(file,bytes,MaxSeedDatabaseBytes,cancel)==digest,"Seed changed during staging admission");
}
std::string DescribeImport(const ImportReport& report){
    size_t supported=0,skipped=0,failed=0,inserted=0,updated=0,retained=0,rejected=0;
    for(const auto& [key,row]:report){
        // Index coverage is a separate snapshot, not another item record.
        if(key!="item_coverage"){inserted+=row.inserted;updated+=row.updated;retained+=row.retained;rejected+=row.rejected;}
        if(row.failed)++failed;else if(row.supported)++supported;else ++skipped;
    }
    return "Public seed: "+std::to_string(supported)+" compatible datasets, "+std::to_string(skipped)+
        " unsupported, "+std::to_string(failed)+" failed; "+std::to_string(inserted)+" inserted, "+
        std::to_string(updated)+" updated, "+std::to_string(retained)+" retained, "+
        std::to_string(rejected)+" rejected. Original source freshness applies.";
}
ImportReport ImportCompatibleSeed(Database::Connection& destination,const std::filesystem::path& stagedSource,const SeedCancellation& cancel,ImportTimings* timings){
    return ImportSession(destination,stagedSource,cancel,false,timings);
}
ImportReport ImportSeedRefreshObservations(Database::Connection& destination,const std::filesystem::path& stagedSource,const SeedCancellation& cancel){
    return ImportSession(destination,stagedSource,cancel,false,nullptr,true);
}
ItemImportReport ImportItemDetails(Database::Connection& destination,const std::filesystem::path& stagedSource,const SeedCancellation& cancel){
    return ImportSession(destination,stagedSource,cancel,true).at("item_details");
}
}
