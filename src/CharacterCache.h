#pragma once
// Typed character cache. JSON is the runtime codec, never a database payload.
#include "CacheDatabase.h"
#include "CharacterRequest.h"
#include "CharacterBuildCacheCodec.h"
#include "CharacterEquipmentCacheCodec.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <limits>
#include <set>
#include <tuple>

namespace AlterEgo::Cache {
namespace CharacterRows {
using Json = nlohmann::json;
enum class FieldType { Text, Integer, Boolean };
struct Field { const char* path; FieldType type; };
inline constexpr Field kCharacter[] = {
    {"/account_name", FieldType::Text},
    {"/name", FieldType::Text},
    {"/race", FieldType::Text},
    {"/gender", FieldType::Text},
    {"/profession", FieldType::Text},
    {"/level", FieldType::Integer},
    {"/age", FieldType::Integer},
    {"/created", FieldType::Text},
    {"/last_modified", FieldType::Text},
    {"/data_refreshed", FieldType::Integer},
    {"/deaths", FieldType::Integer},
    {"/crafting_cached", FieldType::Boolean},
    {"/active_build_tab", FieldType::Integer},
    {"/active_equipment_tab", FieldType::Integer},
    {"/core_verified",FieldType::Integer},{"/builds_verified",FieldType::Integer},
    {"/tabs_verified",FieldType::Integer},{"/physical_verified",FieldType::Integer},
    {"/crafting_verified",FieldType::Integer}
};
inline constexpr Field kEquipment[] = {
    {"/id", FieldType::Integer},
    {"/slot", FieldType::Text},
    {"/skin", FieldType::Integer},
    {"/tab", FieldType::Integer},
    {"/stat_id", FieldType::Integer},
    {"/binding", FieldType::Text},
    {"/bound_to", FieldType::Text},
    {"/charges", FieldType::Integer},
    {"/physical_supplement",FieldType::Boolean},
    {"/upgrades_observed",FieldType::Boolean},
    {"/infusions_observed",FieldType::Boolean}
};
inline constexpr Field kBuild[] = {
    {"/tab", FieldType::Integer},
    {"/is_active", FieldType::Boolean},
    {"/name", FieldType::Text},
    {"/profession", FieldType::Text},
    {"/specializations/0/id", FieldType::Integer},
    {"/specializations/0/traits/0", FieldType::Integer},
    {"/specializations/0/traits/1", FieldType::Integer},
    {"/specializations/0/traits/2", FieldType::Integer},
    {"/specializations/1/id", FieldType::Integer},
    {"/specializations/1/traits/0", FieldType::Integer},
    {"/specializations/1/traits/1", FieldType::Integer},
    {"/specializations/1/traits/2", FieldType::Integer},
    {"/specializations/2/id", FieldType::Integer},
    {"/specializations/2/traits/0", FieldType::Integer},
    {"/specializations/2/traits/1", FieldType::Integer},
    {"/specializations/2/traits/2", FieldType::Integer},
    {"/skills/heal", FieldType::Integer},
    {"/skills/utilities/0", FieldType::Integer},
    {"/skills/utilities/1", FieldType::Integer},
    {"/skills/utilities/2", FieldType::Integer},
    {"/skills/elite", FieldType::Integer},
    {"/aquatic_skills/heal", FieldType::Integer},
    {"/aquatic_skills/utilities/0", FieldType::Integer},
    {"/aquatic_skills/utilities/1", FieldType::Integer},
    {"/aquatic_skills/utilities/2", FieldType::Integer},
    {"/aquatic_skills/elite", FieldType::Integer},
    {"/pets/0", FieldType::Integer},
    {"/pets/1", FieldType::Integer},
    {"/pets/2", FieldType::Integer},
    {"/pets/3", FieldType::Integer},
    {"/legends/0", FieldType::Text},
    {"/legends/1", FieldType::Text},
    {"/legends/2", FieldType::Text},
    {"/legends/3", FieldType::Text},
    {"/weapons_known", FieldType::Boolean},
    {"/empty_evidence", FieldType::Integer}
};
inline constexpr Field kCrafting[] = {
    {"/discipline",FieldType::Text},{"/rating",FieldType::Integer},{"/active",FieldType::Boolean}
};
template<size_t N> inline void BindFields(Database::Statement& q,int first,const Json& row,const Field (&fields)[N]) {
    if(!row.is_object())throw std::runtime_error("Invalid character record");
    for(const auto& field:fields) {
        const Json::json_pointer p(field.path);
        if(!row.contains(p)||row.at(p).is_null())q.BindNull(first++);
        else {
            const auto& value=row.at(p);
            if(field.type==FieldType::Text)q.Bind(first++,value.get<std::string>());
            else if(field.type==FieldType::Boolean) {
                if(!value.is_boolean())throw std::runtime_error("Invalid character boolean");
                q.Bind(first++,int64_t(value.get<bool>()));
            } else {
                if(!value.is_number_integer())throw std::runtime_error("Invalid character integer");
                q.Bind(first++,value.get<int64_t>());
            }
        }
    }
}
template<size_t N> inline Json ReadFields(Database::Statement& q,int first,const Field (&fields)[N]) {
    Json row=Json::object();
    for(const auto& field:fields) {
        if(!q.IsNull(first)) {
            const Json::json_pointer p(field.path);
            if(field.type==FieldType::Text)row[p]=q.Text(first);
            else if(field.type==FieldType::Boolean)row[p]=q.Integer(first)!=0;
            else row[p]=q.Integer(first);
        }
        ++first;
    }
    return row;
}
inline Json Array(const Json& row,const char* key) {
    auto it=row.find(key);
    if(it==row.end())return Json::array();
    if(!it->is_array())throw std::runtime_error("Invalid character collection");
    return *it;
}
inline Json Object(const Json& row,const char* key) {
    auto it=row.find(key);
    if(it==row.end())return Json::object();
    if(!it->is_object())throw std::runtime_error("Invalid character map");
    return *it;
}
inline int64_t Int(const Json& j) {
    return CharacterCacheNumbers::Integer<int64_t>(j);
}
// Verified Builds must carry the same semantic tab identity as the
// authenticated endpoint. Historical unstamped records may remain partial.
inline bool ValidVerifiedBuildTabs(const Json& ch){
    const auto tabId=[](const Json& row,const char* key)->int64_t{
        if(!row.contains(key))return 0;
        const auto& v=row.at(key);
        if(!v.is_number_integer()||v<=0||v>(std::numeric_limits<int>::max)())return 0;
        return v.get<int64_t>();
    };
    const auto selected=tabId(ch,"active_build_tab");
    if(!selected||!ch.contains("build_tabs")||!ch.at("build_tabs").is_array())return false;
    std::set<int64_t> seen;
    int64_t active=0;
    for(const auto& row:ch.at("build_tabs")){
        if(!row.is_object())return false;
        const auto id=tabId(row,"tab");
        if(!id||!seen.insert(id).second||!row.contains("is_active")||!row.at("is_active").is_boolean())return false;
        if(row.at("is_active").get<bool>()){
            if(active)return false;
            active=id;
        }
    }
    return active==selected;
}
inline void Store(Database::Connection& db,const Json& data,bool incremental=false) {
    if(!data.is_object()||!data.contains("characters"))throw std::runtime_error("Invalid character snapshot");
    const auto stamp=Int(data.at("last_updated"));
    if(stamp<0)throw std::runtime_error("Invalid character snapshot timestamp");
    auto old=db.Prepare("SELECT last_updated FROM character_snapshot WHERE singleton=1");
    const bool present=old.Step();
    const auto oldStamp=present?old.Integer(0):int64_t(0);
    old.Reset();
    if(!incremental && oldStamp>stamp)throw std::runtime_error("Older character snapshot");
    if(incremental && (!present || Array(data,"characters").size()!=1))throw std::runtime_error("Incremental snapshot requires one character and a native baseline");
    // Preserve roster semantics of the existing aggregate projection. The save
    // caller serializes capture and publication; rollback retains the old roster.
    if(!incremental)db.Exec("DELETE FROM character_rows");
    auto lookup=db.Prepare("SELECT character_id,data_refreshed FROM character_rows WHERE account_name=? AND name=?");
    auto remove=db.Prepare("DELETE FROM character_rows WHERE character_id=?");
    int64_t nextId=incremental?db.Scalar("SELECT coalesce(max(character_id),0) FROM character_rows"):0;
    auto character=db.Prepare("INSERT INTO character_rows(character_id,account_name,name,race,gender,profession,level,age,created,last_modified,data_refreshed,deaths,crafting_cached,active_build_tab,active_equipment_tab,core_verified,builds_verified,tabs_verified,physical_verified,crafting_verified) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)");
    auto crafting=db.Prepare("INSERT INTO character_crafting VALUES(?,?,?,?,?)");
    auto eq=db.Prepare("INSERT INTO character_equipment(character_id,ordinal,item_id,slot,skin,tab,stat_id,binding,bound_to,charges,physical_supplement,upgrades_observed,infusions_observed) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?)");
    auto values=db.Prepare("INSERT INTO character_equipment_values VALUES(?,?,?,?,?)");
    auto attrs=db.Prepare("INSERT INTO character_equipment_attributes VALUES(?,?,?,?)");
    auto tabnames=db.Prepare("INSERT INTO character_equipment_tab_names VALUES(?,?,?)");
    auto bt=db.Prepare("INSERT INTO character_build_tabs(character_id,ordinal,tab,is_active,name,profession,spec0_id,spec0_trait0,spec0_trait1,spec0_trait2,spec1_id,spec1_trait0,spec1_trait1,spec1_trait2,spec2_id,spec2_trait0,spec2_trait1,spec2_trait2,bar0_heal,bar0_utility0,bar0_utility1,bar0_utility2,bar0_elite,bar1_heal,bar1_utility0,bar1_utility1,bar1_utility2,bar1_elite,pet0,pet1,pet2,pet3,legend0,legend1,legend2,legend3,weapons_known,empty_evidence) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)");
    auto weapons=db.Prepare("INSERT INTO character_build_weapons VALUES(?,?,?,?)");
    int64_t id=0;
    for(auto ch:Array(data,"characters")) {
        if(!ch.is_object())throw std::runtime_error("Invalid character");
        if(!ch.contains("account_name"))ch["account_name"]="";
        if(incremental) {
            lookup.Bind(1,ch.at("account_name").get<std::string>());
            lookup.Bind(2,ch.at("name").get<std::string>());
            if(lookup.Step()) {
                id=lookup.Integer(0);
                if(!lookup.IsNull(1) && lookup.Integer(1)>ch.value("data_refreshed",int64_t(0)))
                    throw std::runtime_error("Older character record");
                lookup.Reset();
                remove.Bind(1,id);remove.Execute();remove.Reset();
            } else { lookup.Reset();id=++nextId; }
        } else ++id;
        for(const char* key:{"core_verified","builds_verified","tabs_verified","physical_verified","crafting_verified"})
            if(!ch.contains(key)||ch.at(key).is_null())ch[key]=0;
        if(Int(ch.at("builds_verified"))>0&&!ValidVerifiedBuildTabs(ch))
            throw std::runtime_error("Invalid verified build tab identity");
        character.Bind(1,id);BindFields(character,2,ch,kCharacter);character.Execute();character.Reset();
        int64_t n=0;
        for(const auto& row:Array(ch,"crafting")) {
            crafting.Bind(1,id);crafting.Bind(2,n++);BindFields(crafting,3,row,kCrafting);crafting.Execute();crafting.Reset();
        }
        n=0;
        for(const auto& row:Array(ch,"equipment")) {
            (void)EquipmentSocketCodec::Values(row,"upgrades");
            (void)EquipmentSocketCodec::Values(row,"infusions");
            eq.Bind(1,id);eq.Bind(2,n);BindFields(eq,3,row,kEquipment);eq.Execute();eq.Reset();
            for(const char* kind:{"upgrades","infusions","dyes"}) {
                int64_t ordinal=0;
                for(const auto& v:Array(row,kind)) {
                    values.Bind(1,id);values.Bind(2,n);values.Bind(3,std::string(kind));values.Bind(4,ordinal++);values.Bind(5,Int(v));values.Execute();values.Reset();
                }
            }
            const auto attributes=Object(row,"attributes");
            for(const auto& [key,value]:attributes.items()) {
                attrs.Bind(1,id);attrs.Bind(2,n);attrs.Bind(3,key);attrs.Bind(4,Int(value));attrs.Execute();attrs.Reset();
            }
            ++n;
        }
        const auto names=Object(ch,"equipment_tab_names");
        for(const auto& [key,value]:names.items()) {
            size_t end=0;const auto tab=std::stoll(key,&end);
            if(end!=key.size())throw std::runtime_error("Invalid equipment tab");
            tabnames.Bind(1,id);tabnames.Bind(2,static_cast<int64_t>(tab));tabnames.Bind(3,value.get<std::string>());tabnames.Execute();tabnames.Reset();
        }
        n=0;
        for(auto row:Array(ch,"build_tabs")) {
            (void)BuildCodec::Decode(row);
            if(row.contains("weapons"))row["weapons_known"]=true;
            bt.Bind(1,id);bt.Bind(2,n);BindFields(bt,3,row,kBuild);bt.Execute();bt.Reset();
            int64_t ordinal=0;
            for(const auto& value:Array(row,"weapons")) {
                weapons.Bind(1,id);weapons.Bind(2,n);weapons.Bind(3,ordinal++);weapons.Bind(4,Int(value));weapons.Execute();weapons.Reset();
            }
            ++n;
        }
    }
    auto mark=db.Prepare("INSERT INTO character_snapshot VALUES(1,?) ON CONFLICT(singleton) DO UPDATE SET last_updated=excluded.last_updated");
    mark.Bind(1,incremental?std::max(stamp,oldStamp):stamp);mark.Execute();
}
// Legacy normalized API rows lost the collection-presence flags. The
// independently retained exact API array can restore collection completeness
// without reinterpreting arbitrary legacy or partial Live lists. Restrict
// recovery to an exact current binding, verified tab observation second,
// unambiguous source coordinate and identical ordered collection (including
// an explicit source empty array). Omission never proves emptiness.
// No clock, value or explicit false marker is changed.
inline void RecoverRetrievedSocketEvidence(Database::Statement& q,Json& ch){
    const auto stamp=ch.value("tabs_verified",int64_t(0));
    const auto account=ch.value("account_name",std::string{});
    const auto name=ch.value("name",std::string{});
    if(stamp<=0||account.empty()||name.empty())return;
    const auto candidate=[](const Json& row){
        return !row.value("physical_supplement",false)&&row.value("tab",int64_t(0))>0&&
            (!row.contains("upgrades_observed")||!row.contains("infusions_observed"));
    };
    const auto& equipment=ch.at("equipment");
    if(std::none_of(equipment.begin(),equipment.end(),candidate))return;
    using Key=std::pair<int64_t,std::string>;
    struct Collection {bool array=false,valid=true;std::vector<uint32_t> values;};
    struct SourceRow {int64_t id=0;std::string slot;std::map<std::string,Collection> collections;};
    std::map<std::pair<int64_t,int64_t>,SourceRow> source;
    q.Bind(1,account);q.Bind(2,name);q.Bind(3,stamp);
    while(q.Step()){
        auto& row=source[{q.Integer(0),q.Integer(1)}];
        const auto field=q.Text(2),kind=q.Text(4);const auto ordinal=q.Integer(3);
        if(field=="id"){
            if(ordinal==-1&&kind=="number"&&!q.IsNull(5)&&q.Integer(5)>0&&q.Integer(5)<=UINT32_MAX)
                row.id=q.Integer(5);
        }else if(field=="slot"){
            if(ordinal==-1&&kind=="text")row.slot=q.Text(6);
        }else{
            auto& list=row.collections[field];
            if(ordinal==-1)list.array=kind=="array";
            else if(kind!="number"||q.IsNull(5)||q.Integer(5)<=0||q.Integer(5)>UINT32_MAX||
                    ordinal!=static_cast<int64_t>(list.values.size()))list.valid=false;
            else list.values.push_back(static_cast<uint32_t>(q.Integer(5)));
        }
    }
    q.Reset();
    std::map<Key,const SourceRow*> bySlot;
    for(const auto& [coordinate,row]:source){
        if(row.slot.empty())continue;
        auto [it,inserted]=bySlot.emplace(Key{coordinate.first,row.slot},row.id?&row:nullptr);
        if(!inserted)it->second=nullptr;
    }
    std::map<Key,size_t> cachedSlots;
    for(const auto& row:ch.at("equipment"))
        if(!row.value("physical_supplement",false))
            ++cachedSlots[{row.value("tab",int64_t(0)),row.value("slot",std::string{})}];
    for(auto& row:ch.at("equipment")){
        if(row.value("physical_supplement",false))continue;
        const Key key{row.value("tab",int64_t(0)),row.value("slot",std::string{})};
        const auto it=bySlot.find(key);
        if(key.first<=0||cachedSlots[key]!=1||it==bySlot.end()||!it->second||
           row.value("id",int64_t(0))!=it->second->id)continue;
        for(const auto* field:{"upgrades","infusions"}){
            const auto flag=std::string(field)+"_observed";
            if(row.contains(flag))continue;
            const auto list=it->second->collections.find(field);
            if(list==it->second->collections.end()||!list->second.array||!list->second.valid)continue;
            // A legacy codec omitted empty vectors. An independently
            // observed empty array proves absence; a missing raw field does not.
            // Check before the reader strips malformed persisted lists.
            try{
                if(EquipmentSocketCodec::Values(row,field)==list->second.values)row[flag]=true;
            }catch(const std::runtime_error&){}
        }
    }
}
// Recover legacy absent masks only from the independently retained exact
// API tab. Never change an existing mask, a numeric value, or a scope stamp.
// Require the entire normalized spec/skill coordinate set to agree before
// accepting any source-confirmed empty coordinate.
inline void RecoverRetrievedBuildEvidence(Database::Statement& q,Json& ch){
    const auto stamp=ch.value("builds_verified",int64_t(0));
    const auto account=ch.value("account_name",std::string{});
    const auto name=ch.value("name",std::string{});
    if(stamp<=0||account.empty()||name.empty()||!ValidVerifiedBuildTabs(ch))return;
    auto& builds=ch.at("build_tabs");
    if(std::none_of(builds.begin(),builds.end(),[](const auto& b){return !b.contains("empty_evidence");}))return;
    using Key=std::tuple<int64_t,std::string,int64_t>;
    struct Field {std::string kind;std::optional<int64_t> number;std::string text;};
    std::map<int64_t,std::map<Key,Field>> source;
    bool duplicate=false;
    q.Bind(1,account);q.Bind(2,name);q.Bind(3,stamp);
    while(q.Step()){
        Field field{q.Text(4),{},q.IsNull(6)?std::string{}:q.Text(6)};
        if(!q.IsNull(5))field.number=q.Integer(5);
        if(!source[q.Integer(0)].emplace(Key{q.Integer(1),q.Text(2),q.Integer(3)},std::move(field)).second)
            duplicate=true;
    }
    q.Reset();
    if(duplicate||source.size()!=builds.size()||
       std::any_of(builds.begin(),builds.end(),[&](const auto& b){return !source.count(b.value("tab",int64_t(0)));}))return;
    for(auto& cached:builds){
        if(cached.contains("empty_evidence"))continue;
        const auto it=source.find(cached.value("tab",int64_t(0)));
        if(it==source.end())continue;
        const auto& fields=it->second;
        const auto field=[&](int64_t row,const char* key,int64_t ordinal=-1)->const Field*{
            auto f=fields.find(Key{row,key,ordinal});return f==fields.end()?nullptr:&f->second;
        };
        const auto marker=[](const Field* f,const char* kind){return f&&f->kind==kind;};
        const auto sameText=[&](const char* key){
            const auto* f=field(-1,key);
            return marker(f,"text")&&cached.contains(key)&&cached.at(key)==f->text;
        };
        const auto* active=field(-1,"is_active");
        if(!marker(field(-1,"build"),"object")||!sameText("name")||!sameText("profession")||
           !marker(active,"boolean")||!active->number||(*active->number!=0&&*active->number!=1)||
           cached.at("is_active")!=(*active->number==1))continue;
        bool valid=true;
        uint32_t mask=0;
        // Omission matches only the old normalized default, not evidence.
        // Explicit null or numerical zero, when qualified, sets a bit.
        const auto empty=[](const Field* f){return f&&(f->kind=="null"||
            (f->kind=="number"&&f->number&&*f->number==0));};
        const auto match=[&](const std::string& path,const Field* f){
            const auto* v=BuildCodec::At(cached,path);
            if(!v||!v->is_number_integer()){valid=false;return;}
            if(!f||empty(f)){if(*v!=0)valid=false;return;}
            if(f->kind!="number"||!f->number||*f->number<=0||*f->number>UINT32_MAX||*v!=*f->number)valid=false;
        };
        const auto listValid=[&](int64_t row,const char* key,int64_t count){
            const auto* m=field(row,key);
            if(m&&m->kind!="array"&&m->kind!="null")valid=false;
            int64_t expected=0;
            for(const auto& entry:fields){
                const auto& k=entry.first;
                if(std::get<0>(k)!=row||std::get<1>(k)!=key||std::get<2>(k)<0)continue;
                if(!marker(m,"array")||std::get<2>(k)>=count||std::get<2>(k)!=expected++)valid=false;
            }
        };
        const auto* specs=field(-1,"specializations");
        if(specs&&specs->kind!="array"&&specs->kind!="null")valid=false;
        for(unsigned line=0;line<3;++line){
            const auto* spec=field(line,"specialization");
            const auto* id=field(line,"id");
            if(spec&&!marker(specs,"array"))valid=false;
            if(spec&&spec->kind!="object"&&spec->kind!="null")valid=false;
            if(id&&!marker(spec,"object"))valid=false;
            match(BuildCodec::LinePath(line)+"/id",id);
            listValid(line,"traits",3);
            const auto* traits=field(line,"traits");
            if(traits&&!marker(spec,"object"))valid=false;
            bool allEmpty=!traits||marker(traits,"array");
            for(unsigned tier=0;tier<3;++tier){
                const auto* f=field(line,"traits",tier);
                match(BuildCodec::TraitPath(line,tier),f);
                if(f&&!empty(f))allEmpty=false;
            }
            if((marker(spec,"null")||(marker(spec,"object")&&empty(id)&&allEmpty))){
                mask|=BuildCodec::LineBit(line);
            }else if(marker(spec,"object")&&id&&id->kind=="number"&&id->number&&*id->number>0&&marker(traits,"array")){
                for(unsigned tier=0;tier<3;++tier)if(empty(field(line,"traits",tier)))mask|=BuildCodec::TraitBit(line,tier);
            }
        }
        for(unsigned env=0;env<2;++env){
            const std::string bar=env?"aquatic_skills":"skills";
            const auto* body=field(-1,bar.c_str());
            if(body&&body->kind!="object"&&body->kind!="null")valid=false;
            const auto utilities=bar+".utilities";
            listValid(-1,utilities.c_str(),3);
            if(field(-1,utilities.c_str())&&!marker(body,"object"))valid=false;
            for(unsigned slot=0;slot<5;++slot){
                const auto key=slot==0?bar+".heal":slot==4?bar+".elite":utilities;
                const auto* f=field(-1,key.c_str(),slot==0||slot==4?-1:static_cast<int64_t>(slot-1));
                if(f&&!marker(body,"object"))valid=false;
                match(BuildCodec::SkillPath(env,slot),f);
                if(marker(body,"object")&&empty(f))mask|=BuildCodec::SkillBit(env,slot);
            }
        }
        if(!valid||!mask)continue;
        auto recovered=cached;
        recovered["empty_evidence"]=mask;
        try{(void)BuildCodec::Decode(recovered);cached=std::move(recovered);}
        catch(const std::exception&){/* Contradictory source evidence stays unrecorded. */}
    }
}
inline std::optional<Json> Read(Database::Connection& db) {
    auto mark=db.Prepare("SELECT last_updated FROM character_snapshot WHERE singleton=1");
    if(!mark.Step())return std::nullopt;
    Json out={{"last_updated",mark.Integer(0)},{"characters",Json::array()}};
    auto chars=db.Prepare("SELECT character_id,account_name,name,race,gender,profession,level,age,created,last_modified,data_refreshed,deaths,crafting_cached,active_build_tab,active_equipment_tab,core_verified,builds_verified,tabs_verified,physical_verified,crafting_verified FROM character_rows ORDER BY character_id");
    auto crafting=db.Prepare("SELECT discipline,rating,active FROM character_crafting WHERE character_id=? ORDER BY ordinal");
    auto equipment=db.Prepare("SELECT ordinal,item_id,slot,skin,tab,stat_id,binding,bound_to,charges,physical_supplement,upgrades_observed,infusions_observed FROM character_equipment WHERE character_id=? ORDER BY ordinal");
    auto values=db.Prepare("SELECT kind,value FROM character_equipment_values WHERE character_id=? AND equipment_ordinal=? ORDER BY kind,ordinal");
    auto attrs=db.Prepare("SELECT attribute,value FROM character_equipment_attributes WHERE character_id=? AND equipment_ordinal=? ORDER BY attribute");
    // Rejoin request starts to the exact persisted publication. Older
    // completion-only rows have no comparable cross-source watermark.
    auto chronology=db.Prepare(
        "SELECT h.field,h.observed_us FROM private_observation_snapshots h JOIN cache_character_bindings b "
        "ON b.account=h.account AND b.name=h.character AND b.local_id=h.binding_id AND b.binding_revision=h.binding_revision "
        "WHERE h.account=? AND h.character=? AND h.field IN ('build_tabs','equipment_tabs')");
    auto socketEvidence=db.Prepare(
        "SELECT v.tab,v.row_ordinal,v.key,v.ordinal,v.kind,v.number_value,v.text_value "
        "FROM private_observation_snapshots h JOIN cache_character_bindings b "
        "ON b.account=h.account AND b.name=h.character AND b.local_id=h.binding_id AND b.binding_revision=h.binding_revision "
        "JOIN private_equipment_values v ON v.account=h.account AND v.character=h.character AND v.field=h.field "
        "WHERE h.account=? AND h.character=? AND h.field='equipment_tabs' "
        "AND h.source='character-equipmenttabs' AND h.observed_us/1000000=? "
        "AND v.tab>0 AND v.row_ordinal>=0 AND v.key IN ('id','slot','upgrades','infusions') "
        "ORDER BY v.tab,v.row_ordinal,v.key,v.ordinal");
    auto buildEvidence=db.Prepare(
        "SELECT v.tab,v.row_ordinal,v.key,v.ordinal,v.kind,v.number_value,v.text_value "
        "FROM private_observation_snapshots h JOIN cache_character_bindings b "
        "ON b.account=h.account AND b.name=h.character AND b.local_id=h.binding_id AND b.binding_revision=h.binding_revision "
        "JOIN private_equipment_values v ON v.account=h.account AND v.character=h.character AND v.field=h.field "
        "WHERE h.account=? AND h.character=? AND h.field='build_tabs' "
        "AND h.source='character-buildtabs' AND h.observed_us/1000000=? AND v.tab>0 "
        "ORDER BY v.tab,v.row_ordinal,v.key,v.ordinal");
    auto tabnames=db.Prepare("SELECT tab,name FROM character_equipment_tab_names WHERE character_id=? ORDER BY tab");
    auto builds=db.Prepare("SELECT ordinal,tab,is_active,name,profession,spec0_id,spec0_trait0,spec0_trait1,spec0_trait2,spec1_id,spec1_trait0,spec1_trait1,spec1_trait2,spec2_id,spec2_trait0,spec2_trait1,spec2_trait2,bar0_heal,bar0_utility0,bar0_utility1,bar0_utility2,bar0_elite,bar1_heal,bar1_utility0,bar1_utility1,bar1_utility2,bar1_elite,pet0,pet1,pet2,pet3,legend0,legend1,legend2,legend3,weapons_known,empty_evidence FROM character_build_tabs WHERE character_id=? ORDER BY ordinal");
    auto weapons=db.Prepare("SELECT weapon_id FROM character_build_weapons WHERE character_id=? AND build_ordinal=? ORDER BY ordinal");
    while(chars.Step()) {
        const auto id=chars.Integer(0);
        auto ch=ReadFields(chars,1,kCharacter);
        chronology.Bind(1,ch.at("account_name").get<std::string>());
        chronology.Bind(2,ch.at("name").get<std::string>());
        while(chronology.Step()){
            const bool build=chronology.Text(0)=="build_tabs";
            const auto us=chronology.Integer(1);
            if(us>0&&us/1000000==ch.value(build?"builds_verified":"tabs_verified",int64_t{}))
                ch[build?"build_request_us":"equipment_request_us"]=us;
        }
        chronology.Reset();
        // Zero means no independently verified timestamp. Preserve legacy
        // codec omission; the database itself always stores explicit zero.
        for(const char* key:{"core_verified","builds_verified","tabs_verified","physical_verified","crafting_verified"})
            if(ch.value(key,int64_t(0))==0)ch.erase(key);
        crafting.Bind(1,id);
        while(crafting.Step())ch["crafting"].push_back(ReadFields(crafting,0,kCrafting));
        crafting.Reset();
        ch["equipment"]=Json::array();
        equipment.Bind(1,id);
        while(equipment.Step()) {
            auto eq=ReadFields(equipment,1,kEquipment);
            values.Bind(1,id);values.Bind(2,equipment.Integer(0));
            while(values.Step())eq[values.Text(0)].push_back(values.Integer(1));
            values.Reset();
            attrs.Bind(1,id);attrs.Bind(2,equipment.Integer(0));
            while(attrs.Step())eq["attributes"][attrs.Text(0)]=attrs.Integer(1);
            attrs.Reset();
            ch["equipment"].push_back(std::move(eq));
        }
        equipment.Reset();
        // Corroborate against the original cached vectors, before isolating
        // corrupt collections; otherwise a discarded value could appear empty.
        RecoverRetrievedSocketEvidence(socketEvidence,ch);
        for(auto& eq:ch["equipment"]){
            // An invalid socket collection does not disprove the item or
            // the other collection. Never publish its fabricated ID/zero.
            for(const auto* kind:{"upgrades","infusions"}){
                try{(void)EquipmentSocketCodec::Values(eq,kind);}
                catch(const std::runtime_error&){
                    eq.erase(kind);eq.erase(std::string(kind)+"_observed");
                }
            }
        }
        tabnames.Bind(1,id);
        while(tabnames.Step())ch["equipment_tab_names"][std::to_string(tabnames.Integer(0))]=tabnames.Text(1);
        tabnames.Reset();
        ch["build_tabs"]=Json::array();
        builds.Bind(1,id);
        bool validBuildFlags=true,validBuildNumbers=true;
        while(builds.Step()) {
            if(builds.IsNull(2)||builds.Integer(2)<0||builds.Integer(2)>1)validBuildFlags=false;
            auto bt=ReadFields(builds,1,kBuild);
            if(bt.value("weapons_known",false))bt["weapons"]=Json::array();
            bt.erase("weapons_known");
            weapons.Bind(1,id);weapons.Bind(2,builds.Integer(0));
            while(weapons.Step())bt["weapons"].push_back(weapons.Integer(0));
            weapons.Reset();
            try{(void)BuildCodec::Decode(bt);}
            catch(const std::exception&){validBuildNumbers=false;}
            ch["build_tabs"].push_back(std::move(bt));
        }
        builds.Reset();
        if(!validBuildNumbers||(ch.value("builds_verified",int64_t(0))>0&&(!validBuildFlags||!ValidVerifiedBuildTabs(ch)))){
            // Do not publish ambiguous verified bodies or their clock.
            // Core identity, equipment and other scopes remain independent.
            ch.erase("builds_verified");
            ch["active_build_tab"]=0;
            ch["build_tabs"]=Json::array();
        }else RecoverRetrievedBuildEvidence(buildEvidence,ch);
        out["characters"].push_back(std::move(ch));
    }
    return out;
}
// Caller owns the write transaction; shared with the fault-injection fixture.
inline bool DeleteAbsent(Database::Connection& db,const CharacterRequest::Roster& roster){
    if(db.Scalar("SELECT count(*) FROM character_snapshot")==0)return false;
    auto read=db.Prepare("SELECT character_id,name FROM character_rows WHERE account_name=?");
    auto remove=db.Prepare("DELETE FROM character_rows WHERE character_id=? AND account_name=?");
    auto observed=db.Prepare("SELECT DISTINCT character FROM private_observation_snapshots WHERE account=? AND character<>'' UNION SELECT character FROM private_live_configuration_values WHERE account=?");
    auto eraseObserved=db.Prepare("DELETE FROM private_observation_snapshots WHERE account=? AND character=?");
    auto eraseLive=db.Prepare("DELETE FROM private_live_configuration_values WHERE account=? AND character=?");
    for(const auto& [account,names]:roster) {
        if(account.empty())continue;
        std::vector<int64_t> absent;
        read.Bind(1,account);
        while(read.Step())if(!names.count(read.Text(1)))absent.push_back(read.Integer(0));
        read.Reset();
        std::vector<std::string> absentObserved;
        observed.Bind(1,account);observed.Bind(2,account);while(observed.Step())if(!names.count(observed.Text(0)))absentObserved.push_back(observed.Text(0));observed.Reset();
        for(const auto& name:absentObserved){eraseLive.Bind(1,account);eraseLive.Bind(2,name);eraseLive.Execute();eraseLive.Reset();eraseObserved.Bind(1,account);eraseObserved.Bind(2,name);eraseObserved.Execute();eraseObserved.Reset();}
        for(const auto id:absent) {
            remove.Bind(1,id);remove.Bind(2,account);remove.Execute();remove.Reset();
        }
    }
    return true;
}
} // namespace CharacterRows
inline bool WriteCharacters(const std::string& root,const CharacterRows::Json& data,bool incremental=false) {
    if(root.empty())return false;
    try {
        std::lock_guard<std::mutex> lock(AccountCacheMutex());
        const auto path=Storage::Paths(root).AccountCache();
        std::filesystem::create_directories(path.parent_path());
        return WithAccountCache(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db)->bool{
            Database::Transaction tx(db);
            CharacterRows::Store(db,data,incremental);tx.Commit();return true;
        });
    }catch(...){return false;}
}
// Reconcile only accounts for which the request owner received a verified roster.
 // Keep row IDs, ordering, unknown legacy owners and unrelated accounts intact.
inline bool DeleteAbsentCharacters(const std::string& root,const CharacterRequest::Roster& roster) {
    if(root.empty())return false;
    if(roster.empty())return true;
    try {
        std::lock_guard<std::mutex> lock(AccountCacheMutex());
        const auto path=Storage::Paths(root).AccountCache();
        if(!std::filesystem::exists(path))return false;
        return WithAccountCache(path,Database::Connection::OpenMode::Existing,[&](Database::Connection& db)->bool{
            Database::Transaction tx(db);
            if(!CharacterRows::DeleteAbsent(db,roster))return false;
            tx.Commit();return true;
        });
    }catch(...){return false;}
}
// False means no native baseline; nullopt means inspection failed. Never
// interpret a corrupt or unreadable native cache as an empty one.
inline std::optional<bool> HasCharacterSnapshot(const std::string& root) {
    if(root.empty())return std::nullopt;
    try {
        std::lock_guard<std::mutex> lock(AccountCacheMutex());
        const auto path=Storage::Paths(root).AccountCache();
        if(!std::filesystem::exists(path))return false;
        return WithAccountCache(path,Database::Connection::OpenMode::Existing,[&](Database::Connection& db)->bool{
        
            return db.Scalar("SELECT count(*) FROM character_snapshot")!=0;
        });
    }catch(...){return std::nullopt;}
}
inline std::optional<CharacterRows::Json> ReadCharacters(const std::string& root) {
    if(root.empty())return std::nullopt;
    try {
        std::lock_guard<std::mutex> lock(AccountCacheMutex());
        const auto path=Storage::Paths(root).AccountCache();
        if(!std::filesystem::exists(path))return std::nullopt;
        return WithAccountCache(path,Database::Connection::OpenMode::Existing,[&](Database::Connection& db){
            Database::Transaction tx(db,Database::Transaction::Mode::Read);
            auto value=CharacterRows::Read(db);tx.Commit();return value;
        });
    }catch(...){return std::nullopt;}
}
} // namespace AlterEgo::Cache
