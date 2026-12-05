#pragma once
// ArenaNet-specific comparisons over the canonical, typed standalone schema.
// Called only with the reconciled private database and verified prior attached.
// SQL values are compared without serialization; structured JSON columns use
// the same parsed representation as admission. Child rows are compared by
// owner and semantic order, not rowid or physical SQLite layout.
#include "seed_difference_report.h"
#include "../src/AdditionalCatalogCore.h"

namespace AlterEgo::PublicSeed {
namespace ArenaNetDifference {
struct Field {
    std::string name,expression;
    bool structured=false;
};
using Fields=std::vector<Field>;

inline Fields Columns(std::initializer_list<const char*> names){
    Fields out;
    for(auto name:names){
        const std::string column="\""+std::string(name)+"\"";
        out.push_back({name,"n."+column+" IS NOT p."+column});
    }
    return out;
}
// Canonical JSON objects compare semantically, not as serialized bytes.
inline Json StructuredValue(const std::string& bytes,const std::string& field){
    auto value=Untrusted::Parse(bytes,Untrusted::PublicApi);
    if(field=="optional_metadata"&&value.is_object())
        for(const char* key:{"flags","restrictions","game_types","categories"}){
            auto it=value.find(key);
            if(it!=value.end()&&it->is_array())std::sort(it->begin(),it->end());
        }
    return value;
}
inline void Structured(Fields& out,const char* name){
    const std::string column="\""+std::string(name)+"\"";
    out.push_back({name,"n."+column+" IS NOT p."+column,true});
}

// Use an explicit relational projection: flags and other sets omit their
// storage ordinal; ordered lists include it. Presence markers are content
// (missing is different from an independently observed empty list).
inline std::string ChildDifference(const std::string& table,const std::string& owner,
        const std::string& columns,const std::string& parent="id",const std::string& filter=""){
    const auto select=[&](const char* schema,const char* alias){
        return "SELECT "+columns+" FROM "+schema+"."+table+" WHERE "+owner+"="+alias+"."+parent+
            (filter.empty()?"":" AND ("+filter+")");
    };
    const auto n=select("main","n"),p=select("prior","p");
    return "(EXISTS("+n+" EXCEPT "+p+") OR EXISTS("+p+" EXCEPT "+n+"))";
}
inline void Child(Fields& out,const char* field,const char* table,const char* owner,
        const char* columns,const char* parent="id",const std::string& filter=""){
    out.push_back({field,ChildDifference(table,owner,columns,parent,filter)});
}
inline std::string IndependentAdvance(const char* table,const char* owner,const char* parent){
    return "EXISTS(SELECT 1 FROM main."+std::string(table)+" e LEFT JOIN prior."+table+
        " b ON b."+owner+"=e."+owner+" AND b.field=e.field WHERE e."+owner+"=n."+parent+
        " AND e.observed_at>coalesce(b.observed_at,0))";
}
inline std::string InSchema(std::string sql,const char* schema){
    for(size_t pos=0;(pos=sql.find('@',pos))!=std::string::npos;){
        sql.replace(pos,1,schema);pos+=std::char_traits<char>::length(schema);
    }
    return sql;
}
inline std::string Table(const char* table,const std::string& stamp){
    return "SELECT a.*,"+stamp+" AS stamp FROM @."+table+" a";
}
inline std::string Watermark(const char* dataset,const char* identity="id"){
    return "coalesce((SELECT w.request_at FROM @.reference_record_watermarks w WHERE w.dataset='"+
        std::string(dataset)+"' AND w.id=a."+identity+"),0)";
}
inline std::string Marker(const std::string& key){
    return "coalesce((SELECT saved_at FROM @.reference_freshness WHERE dataset="+key+"),0)";
}

enum class Identity { Number,Text,Pair };
inline Json ReadIdentity(Database::Statement& q,Identity type){
    if(type==Identity::Number)return q.Integer(0);
    if(type==Identity::Text)return q.Text(0);
    return Json::array({q.Text(0),q.Text(1)});
}

// Both cursors are deterministic and bounded by qualified source sizes.
// Unchanged records require no JSON payload or per-record report storage.
inline void Compare(Database::Connection& db,SeedDifferenceReport& report,const std::string& dataset,
        const std::string& source,const Fields& fields,const SeedCancellation& cancel,
        Identity type=Identity::Number,const std::string& key="id",const std::string& label="name",
        const std::string& advanced="n.stamp>p.stamp"){
    const auto pair=type==Identity::Pair;
    const std::string join="n."+key+"=p."+key+(pair?" AND n.entry_key=p.entry_key":"");
    const auto n="("+InSchema(source,"main")+") n",p="("+InSchema(source,"prior")+") p";
    const auto selectIdentity=[&](const char* alias){
        const std::string a=alias;
        return a+"."+key+(pair?","+a+".entry_key":",NULL")+","+
            (label.empty()?"''":a+".\""+label+"\"");
    };
    std::string select=selectIdentity("n")+",p."+key+" IS NULL,("+advanced+")";
    for(const auto& field:fields){
        select+=",CASE WHEN p."+key+" IS NULL THEN 0 ELSE ("+field.expression+") END";
        if(field.structured){
            const auto col="\""+field.name+"\"";
            // Fetch large values only on a potentially substantive change.
            select+=",CASE WHEN p."+key+" IS NOT NULL AND n."+col+" IS NOT p."+col+" THEN n."+col+" END";
            select+=",CASE WHEN p."+key+" IS NOT NULL AND n."+col+" IS NOT p."+col+" THEN p."+col+" END";
        }
    }
    const auto order=[&](const char* alias){return std::string(alias)+"."+key+(pair?","+std::string(alias)+".entry_key":"");};
    DifferenceCounts counts;
    {
        auto q=db.Prepare(("SELECT "+select+" FROM "+n+" LEFT JOIN "+p+" ON "+join+" ORDER BY "+order("n")).c_str());
        while(q.Step()){
            cancel.Checkpoint();
            if(q.Integer(3)){
                ++counts.added;report.Change(dataset,ReadIdentity(q,type),q.Text(2),"added");continue;
            }
            std::vector<std::string> changed;
            int column=5;
            for(const auto& field:fields){
                bool different=q.Integer(column++)!=0;
                if(field.structured){
                    if(different&&!q.IsNull(column)&&!q.IsNull(column+1))
                        different=StructuredValue(q.Text(column),field.name)!=
                                  StructuredValue(q.Text(column+1),field.name);
                    column+=2;
                }
                if(different)changed.push_back(field.name);
            }
            if(!changed.empty()){
                ++counts.modified;report.Change(dataset,ReadIdentity(q,type),q.Text(2),"modified",changed);
            }else if(q.Integer(4))++counts.reverified;
            else ++counts.retained;
        }
    }
    {
        auto q=db.Prepare(("SELECT "+selectIdentity("p")+" FROM "+p+" LEFT JOIN "+n+" ON "+join+
            " WHERE n."+key+" IS NULL ORDER BY "+order("p")).c_str());
        while(q.Step()){
            cancel.Checkpoint();++counts.removed;
            report.Change(dataset,ReadIdentity(q,type),q.Text(2),"removed");
        }
    }
    report.Dataset(dataset,counts);
}

inline void CompareCatalogs(Database::Connection& db,SeedDifferenceReport& report,const SeedCancellation& cancel){
    {
        auto f=Columns({"name","icon","rarity","type","description","chat_link","default_skin"});
        Structured(f,"details");Structured(f,"optional_metadata");
        Compare(db,report,"items",Table("reference_items","a.verified_at"),f,cancel);
    }
    {
        auto f=Columns({"name","icon","description","type","specialization","no_underwater"});
        Structured(f,"facts");Structured(f,"optional_metadata");
        Child(f,"professions","reference_skills_professions","id","value");
        Compare(db,report,"skills",Table("reference_skills",Watermark("skill_cache")),f,cancel);
    }
    {
        auto f=Columns({"name","icon","description","tier","order","slot"});
        Structured(f,"facts");Structured(f,"optional_metadata");
        Compare(db,report,"traits",Table("reference_traits",Watermark("trait_cache")),f,cancel);
    }
    {
        auto f=Columns({"name","icon","background","profession","profession_icon","profession_icon_big","elite","weapon_trait","weapon_trait_known"});
        Child(f,"minor_traits","reference_specializations_minor_traits","id","ordinal,value");
        Child(f,"major_traits","reference_specializations_major_traits","id","ordinal,value");
        Compare(db,report,"specializations",Table("reference_specializations",Watermark("spec_cache")),f,cancel);
    }
    {
        auto f=Columns({"name","formula_kind"});
        Child(f,"attributes","reference_itemstats_attributes","id","value,multiplier,offset_value,present_mask");
        Compare(db,report,"itemstats",Table("reference_itemstats",Watermark("itemstat_cache")),f,cancel);
    }
    {
        auto f=Columns({"name","base_r","base_g","base_b","cloth_r","cloth_g","cloth_b","leather_r","leather_g","leather_b",
            "metal_r","metal_g","metal_b","item_id","categories_known","materials_known"});
        Child(f,"categories","reference_dye_categories","id","value");
        Child(f,"materials","reference_dye_materials","id","material,brightness,contrast,hue,saturation,lightness,r,g,b");
        Compare(db,report,"colors",Table("reference_dyes",Watermark("dye_cache")),f,cancel);
    }
    {
        auto f=Columns({"name","description","sort_order","icon","icon_known"});
        Compare(db,report,"currencies",Table("native_currencies",Watermark("native_currencies")),f,cancel);
    }
    {
        auto f=Columns({"name","icon","description","skills_known"});
        Child(f,"skills","public_pet_skills","pet_id","ordinal,skill_id");
        Compare(db,report,"pets",Table("public_pets",Watermark("public_pets")),f,cancel);
    }
    {
        auto f=Columns({"swap_skill","name","icon","heal","elite","utilities_known"});
        Child(f,"utilities","public_legend_utilities","code","ordinal,skill_id","code");
        Compare(db,report,"legends",Table("public_legends",Watermark("public_legends","code")),f,cancel,Identity::Text,"api_id");
    }
    Compare(db,report,"vault",Table("public_vault_objectives",Watermark("public_vault")),
        Columns({"title","track","acclaim"}),cancel,Identity::Number,"id","title");
    {
        auto f=Columns({"name","description","requirement","icon_url","type","max_count","total_ap","locked_text","point_cap",
            "tiers_known","rewards_known","bits_state"});
        Child(f,"tiers","achievement_tiers","id","ordinal,required_count,points");
        Child(f,"rewards","achievement_rewards","id","ordinal,type,reward_id,quantity,region");
        Child(f,"flags","achievement_definition_flags","id","flag");
        Child(f,"prerequisites","achievement_prerequisites","id","prerequisite");
        Child(f,"bits","achievement_bits","id","ordinal,type,item_id,text,present_mask");
        Compare(db,report,"achievements",Table("achievement_definitions",Watermark("achievement-definitions")),f,cancel);
    }
    {
        auto f=Columns({"name","description","display_order"});
        Child(f,"categories","achievement_group_categories","group_id","ordinal,category_id");
        Compare(db,report,"achievement_groups",Table("achievement_groups",Marker("'ach_groups'")),f,cancel,Identity::Text,"id","name",
            "n.stamp>p.stamp AND EXISTS(SELECT 1 FROM scan.achievement_groups s WHERE s.id=n.id)");
        f=Columns({"name","description","display_order","icon_url"});
        Child(f,"achievements","achievement_category_members","category_id","ordinal,achievement_id");
        Compare(db,report,"achievement_categories",Table("achievement_categories",Marker("'ach_groups'")),f,cancel,Identity::Number,"id","name",
            "n.stamp>p.stamp AND EXISTS(SELECT 1 FROM scan.achievement_categories s WHERE s.id=n.id)");
    }
    {
        auto f=Columns({"name","type","subtype","weight_class","rarity","icon","dye_slot_count"});
        Child(f,"flags","skin_flags","skin_id","value");
        Child(f,"restrictions","skin_restrictions","skin_id","value");
        Child(f,"dye_materials","skin_dye_materials","skin_id","ordinal,value");
        for(const auto* field:{"description","damage_type","default_dyes","dye_overrides"}){
            const auto filter="field='"+std::string(field)+"'";
            auto expr=ChildDifference("skin_extra_snapshots","skin_id","field,text_value","id",filter);
            if(std::string(field)=="default_dyes"||std::string(field)=="dye_overrides"){
                expr+=" OR "+ChildDifference("skin_dye_layouts","skin_id","variant","id",filter);
                expr+=" OR "+ChildDifference("skin_dye_slots","skin_id","variant,ordinal,usable,color_id,material","id",filter);
            }
            f.push_back({field,std::move(expr)});
        }
        Compare(db,report,"skins",Table("skins","a.catalog_verified_at"),f,cancel,Identity::Number,"id","name",
            "n.stamp>p.stamp OR n.common_verified_at>p.common_verified_at OR n.dye_verified_at>p.dye_verified_at OR "+
            IndependentAdvance("skin_extra_snapshots","skin_id","id"));
    }
    {
        auto f=Columns({"code","name","icon","icon_big"});
        Child(f,"specializations","public_profession_specs","profession","ordinal,spec");
        Child(f,"skills_by_palette","public_profession_palettes","profession","ordinal,palette,skill");
        f.push_back({"weapons",ChildDifference("public_profession_weapons","profession","weapon,specialization")+
            " OR "+ChildDifference("public_profession_weapon_flags","profession","weapon,flag")+
            " OR "+ChildDifference("public_profession_weapon_skills","profession","weapon,skill,slot,offhand,attunement")});
        for(const auto* field:{"flags","skills","training"}){
            auto expr=ChildDifference("public_profession_extra_snapshots","profession","field","id","field='"+std::string(field)+"'");
            if(std::string(field)=="flags")expr+=" OR "+ChildDifference("public_profession_flags","profession","flag");
            else if(std::string(field)=="skills")expr+=" OR "+ChildDifference("public_profession_skills","profession","skill_id,slot,type,source");
            else expr+=" OR "+ChildDifference("public_profession_training","profession","ordinal,training_id,category,name,track_known")+
                " OR "+ChildDifference("public_profession_training_steps","profession","training_ordinal,ordinal,cost,type,skill_id,trait_id");
            f.push_back({field,std::move(expr)});
        }
        Compare(db,report,"professions",Table("public_professions",Marker("'public_profession_'||a.id")),f,cancel,
            Identity::Text,"id","name","n.stamp>p.stamp OR "+IndependentAdvance("public_profession_extra_snapshots","profession","id"));
    }
    // Each occurrence has a stable typed compound identity; shared fact IDs
    // and digests are storage implementation details, not game changes.
    Compare(db,report,"geography",
        "SELECT o.scope,o.entry_key,o.observed_us AS stamp,f.* FROM @.geography_occurrences o JOIN @.geography_facts f USING(fact_id)",
        Columns({"kind","source_id","continent_id","region_id","map_id","source_floor","name","marker_type","detail","chat_link",
            "x","y","level","max_level","map_x1","map_y1","map_x2","map_y2","continent_x1","continent_y1","continent_x2","continent_y2"}),
        cancel,Identity::Pair,"scope");
    // Reuse the canonical additional catalog descriptors. Typed list/member
    // markers preserve nulls, missing fields and ordered structured values.
    // Standard excludes these catalogs; shared base datasets are compared once.
    for(const auto* dataset:AdditionalCatalog::Datasets){
        const std::string key=dataset,filter="dataset='"+key+"'";
        Fields f;
        for(const auto& [field,shape]:AdditionalCatalog::Fields(key)){
            (void)shape;
            f.push_back({field,ChildDifference("public_additional_values","id",
                field=="flags"||field=="disciplines"?"field,kind,number_value,text_value,present_mask":
                    "field,ordinal,kind,number_value,text_value,present_mask","id",
                filter+" AND (field='"+field+"' OR field GLOB '"+field+".*')")});
        }
        const auto sql="SELECT a.id,a.observed_us AS stamp,(SELECT text_value FROM @.public_additional_values v WHERE "+
            std::string("v.dataset=a.dataset AND v.id=a.id AND v.field='name' AND v.ordinal=-1) AS name FROM @.public_additional_definitions a WHERE ")+filter;
        Compare(db,report,key,sql,f,cancel,AdditionalCatalog::StringIdentity(key)?Identity::Text:Identity::Number);
    }
}
}
}
