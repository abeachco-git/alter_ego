#pragma once
#include "AccountCacheSchema.h"
#include "CharacterIdentityRuntime.h"
#include "ObservationTime.h"
#include <nlohmann/json.hpp>
#include <optional>
#include <limits>
#include <vector>
#include <map>
#include <set>
namespace AlterEgo::Cache::PrivateObservations {
using Json=nlohmann::json;
struct Value {
    std::string type;
    std::optional<int64_t> number{},rank{},done{};
    std::optional<std::string> text{};
};
using Fields=std::map<std::string,std::vector<Value>>;
inline int64_t Number(const Json& j){
    if(!j.is_number_integer()||(j.is_number_unsigned()&&j.get<uint64_t>()>uint64_t((std::numeric_limits<int64_t>::max)())))
        throw std::runtime_error("Invalid observation number");
    auto n=j.get<int64_t>();if(n<0)throw std::runtime_error("Negative observation number");return n;
}
inline int64_t Id(const Json& j){auto n=Number(j);if(n>UINT32_MAX)throw std::runtime_error("Invalid observation ID");return n;}
inline std::string Text(const Json& j){
    if(!j.is_string()||j.get_ref<const std::string&>().size()>1024)throw std::runtime_error("Invalid observation text");
    return j.get<std::string>();
}
inline int64_t Bool(const Json& j){if(!j.is_boolean())throw std::runtime_error("Invalid observation boolean");return j.get<bool>()?1:0;}
inline Value Scalar(const Json& j,const std::string& type,bool nullable=false){
    if(j.is_null()&&nullable)return {"null"};
    if(type=="text"){Value v{"text"};v.text=Text(j);return v;}
    if(type=="boolean")return {"boolean",Bool(j)};
    return {"number",type=="id"?Id(j):Number(j)};
}
// Each independent field is all-or-nothing. A malformed optional field
// does not invalidate a different field or erase the previously saved value.
template<class Fn> inline void Field(Fields& out,const Json& raw,const char* key,const char* name,Fn parse){
    if(!raw.is_object()||!raw.contains(key))return;
    try{out.emplace(name,parse(raw.at(key)));}catch(const std::exception&){}
}
inline void Single(Fields& out,const Json& raw,const char* key,const char* name,const std::string& type,bool nullable=false){
    Field(out,raw,key,name,[&](const Json& j){return std::vector<Value>{Scalar(j,type,nullable)};});
}
template<class Fn> inline void List(Fields& out,const Json& raw,const char* key,const char* name,size_t maximum,Fn parse){
    Field(out,raw,key,name,[&](const Json& j){
        if(!j.is_array()||j.size()>maximum)throw std::runtime_error("Invalid observation array");
        std::vector<Value> rows;rows.reserve(j.size());for(const auto& row:j)rows.push_back(parse(row));return rows;
    });
}
inline Fields Account(const std::string& account,const Json& raw){
    if(!raw.is_object()||raw.value("id",std::string{})!=account)throw std::runtime_error("Account observation mismatch");
    Fields out;
    for(auto key:{"created","last_modified"})Single(out,raw,key,key,"text");
    for(auto key:{"age","world","fractal_level","daily_ap","monthly_ap","wvw_rank","build_storage_slots"})Single(out,raw,key,key,"number");
    Single(out,raw,"commander","commander","boolean");
    for(auto key:{"access","guilds","guild_leader"})List(out,raw,key,key,4096,[](const Json& j){return Scalar(j,"text");});
    if(raw.contains("wvw")&&raw.at("wvw").is_object()){
        // Modern nested rank wins when present and valid.
        Fields wvw;Single(wvw,raw.at("wvw"),"rank","wvw_rank","number");
        Single(wvw,raw.at("wvw"),"team_id","wvw_team_id","number",true);
        for(auto& [name,rows]:wvw)out[name]=std::move(rows);
    }
    return out;
}
inline void Crafting(Fields& out,const Json& raw){
    List(out,raw,"crafting","crafting",256,[](const Json& j){
        Value v{"crafting"};v.text=Text(j.at("discipline"));if(v.text->empty())throw std::runtime_error("Missing crafting discipline");
        v.rank=Number(j.at("rating"));v.done=Bool(j.at("active"));return v;
    });
}
inline Fields Character(const CharacterIdentity::Address& address,const Json& raw,bool combined){
    if(!raw.is_object()||raw.value("name",std::string{})!=address.name)
        throw std::runtime_error("Character observation mismatch");
    const auto evidence=CharacterIdentity::Normalize({raw.at("created").get<std::string>(),raw.at("profession").get<std::string>(),raw.at("race").get<std::string>()});
    if(!evidence||!(*evidence==address.binding.evidence))throw std::runtime_error("Character observation identity changed");
    Fields out;
    Single(out,raw,"guild","guild","text",true);Single(out,raw,"title","title","id",true);
    List(out,raw,"flags","flags",256,[](const Json& j){return Scalar(j,"text");});
    if(!combined)return out;
    List(out,raw,"backstory","backstory",4096,[](const Json& j){return Scalar(j,"text");});
    List(out,raw,"recipes","recipes",100000,[](const Json& j){return Scalar(j,"id");});
    List(out,raw,"training","training",4096,[](const Json& j){return Value{"training",Id(j.at("id")),Number(j.at("spent")),Bool(j.at("done"))};});
    List(out,raw,"wvw_abilities","wvw_abilities",4096,[](const Json& j){return Value{"rank",Id(j.at("id")),Number(j.at("rank"))};});
    for(auto key:{"build_tabs_unlocked","equipment_tabs_unlocked"})Single(out,raw,key,key,"number");
    if(raw.contains("equipment_pvp")&&raw.at("equipment_pvp").is_object()){
        const auto& p=raw.at("equipment_pvp");
        Single(out,p,"amulet","pvp_amulet","id",true);Single(out,p,"rune","pvp_rune","id",true);
        Single(out,p,"relic","pvp_relic","id",true);
        List(out,p,"sigils","pvp_sigils",16,[](const Json& j){return Scalar(j,"id",true);});
    }
    Crafting(out,raw);
    // No hero-point list or unrecognized/raw/private extension is retained.
    return out;
}
template<class T> inline void BindOptional(Database::Statement& q,int index,const std::optional<T>& value){
    if(value)q.Bind(index,*value);else q.BindNull(index);
}
// Caller owns transaction and (in runtime) credential/identity commit gate.
// Separate fields from replace-all CharacterRows to preserve narrow captures.
inline bool Store(Database::Connection& db,const std::string& account,const std::string& character,
                  int64_t binding,int64_t revision,const std::string& source,int64_t stamp,const Fields& fields){
    if(account.empty()||stamp<=0)return false;
    if(!character.empty()){
        auto match=db.Prepare("SELECT 1 FROM cache_character_bindings WHERE account=? AND name=? AND local_id=? AND binding_revision=?");
        match.Bind(1,account);match.Bind(2,character);match.Bind(3,binding);match.Bind(4,revision);
        if(!match.Step())return false;
    }else if(binding||revision)return false;
    auto prior=db.Prepare("SELECT observed_us,binding_id,binding_revision FROM private_observation_snapshots WHERE account=? AND character=? AND field=?");
    auto erase=db.Prepare("DELETE FROM private_observation_snapshots WHERE account=? AND character=? AND field=?");
    auto head=db.Prepare("INSERT INTO private_observation_snapshots(account,character,field,observed_us,binding_id,binding_revision,source) VALUES(?,?,?,?,?,?,?)");
    auto child=db.Prepare("INSERT INTO private_observation_values(account,character,field,ordinal,value_type,number_value,text_value,rank_value,done_value) VALUES(?,?,?,?,?,?,?,?,?)");
    auto key=[&](Database::Statement& q,const std::string& field){q.Bind(1,account);q.Bind(2,character);q.Bind(3,field);};
    for(const auto& [name,rows]:fields){
        key(prior,name);
        bool skip=false;
        if(prior.Step()){
            if(prior.Integer(1)!=binding||prior.Integer(2)!=revision)throw std::runtime_error("Unfenced observation binding");
            skip=prior.Integer(0)>=stamp;
        }
        prior.Reset();if(skip)continue;
        key(erase,name);erase.Execute();erase.Reset();
        key(head,name);head.Bind(4,stamp);head.Bind(5,binding);head.Bind(6,revision);head.Bind(7,source);head.Execute();head.Reset();
        int64_t ordinal=0;
        for(const auto& v:rows){
            key(child,name);child.Bind(4,ordinal++);child.Bind(5,v.type);BindOptional(child,6,v.number);BindOptional(child,7,v.text);BindOptional(child,8,v.rank);BindOptional(child,9,v.done);
            child.Execute();child.Reset();
        }
    }
    return true;
}
inline bool Write(const std::string& root,const std::string& account,const std::string& character,
                  int64_t binding,int64_t revision,const std::string& source,int64_t stamp,const Fields& fields){
    if(fields.empty())return true;
    if(root.empty())return false;
    try{
        std::lock_guard<std::mutex> lock(AccountCacheMutex());
        const auto path=Storage::Paths(root).AccountCache();std::filesystem::create_directories(path.parent_path());
        return WithAccountCache(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db){
            Database::Transaction tx(db);if(!Store(db,account,character,binding,revision,source,stamp,fields))return false;
            tx.Commit();return true;
        });
    }catch(...){return false;}
}
// Preserve source row order, explicit field/array presence and exact slot/tab
// relationships. These are evidence only: never add them to inventory stock.
struct EquipmentValue {
    int64_t tab=0,row=-1,ordinal=-1;
    std::string key,kind;
    std::optional<int64_t> number;
    std::optional<std::string> text;
};
using EquipmentValues=std::vector<EquipmentValue>;
inline void EquipmentScalar(EquipmentValues& out,int64_t tab,int64_t row,const std::string& key,
                            const Json& j,const std::string& type,int64_t ordinal=-1){
    EquipmentValue v{tab,row,ordinal,key,"null",{},{}};
    if(!j.is_null()){
        if(type=="text"){v.kind="text";v.text=Text(j);}
        else if(type=="boolean"){v.kind="boolean";v.number=Bool(j);}
        else if(type=="signed"){
            if(!j.is_number_integer()||(j.is_number_unsigned()&&j.get<uint64_t>()>uint64_t(INT64_MAX)))
                throw std::runtime_error("Invalid attribute");
            v.kind="number";v.number=j.get<int64_t>();
        }else{v.kind="number";v.number=type=="id"?Id(j):Number(j);}
    }
    out.push_back(std::move(v));
}
inline void EquipmentField(EquipmentValues& out,int64_t tab,int64_t row,const Json& raw,const char* key,const char* type,const std::string& prefix={}){
    if(raw.contains(key))EquipmentScalar(out,tab,row,prefix+key,raw.at(key),type);
}
inline void EquipmentList(EquipmentValues& out,int64_t tab,int64_t row,const Json& raw,const char* key,const std::string& prefix={}){
    if(!raw.contains(key))return;
    const auto& j=raw.at(key);const auto name=prefix+key;
    if(j.is_null()){EquipmentScalar(out,tab,row,name,j,"id");return;}
    if(!j.is_array()||j.size()>256)throw std::runtime_error("Invalid equipment list");
    out.push_back({tab,row,-1,name,"array",{},{}});
    int64_t ordinal=0;for(const auto& value:j)EquipmentScalar(out,tab,row,name,value,"id",ordinal++);
}
inline void EquipmentRows(EquipmentValues& out,int64_t tab,const Json& items){
    if(!items.is_array()||items.size()>4096)throw std::runtime_error("Invalid equipment rows");
    int64_t row=0;
    for(const auto& item:items){
        if(!item.is_object()||!Id(item.at("id")))throw std::runtime_error("Invalid equipment identity");
        for(auto key:{"id","skin","tab"})EquipmentField(out,tab,row,item,key,"id");
        for(auto key:{"count","charges"})EquipmentField(out,tab,row,item,key,"number");
        for(auto key:{"slot","location","binding","bound_to"})EquipmentField(out,tab,row,item,key,"text");
        for(auto key:{"upgrades","infusions","dyes","tabs"})EquipmentList(out,tab,row,item,key);
        if(item.contains("stats")){
            const auto& stats=item.at("stats");
            if(stats.is_null())EquipmentScalar(out,tab,row,"stats",stats,"id");
            else{
                if(!stats.is_object())throw std::runtime_error("Invalid equipment stats");
                out.push_back({tab,row,-1,"stats","object",{},{}});
                EquipmentField(out,tab,row,stats,"id","id","stats.");
                if(stats.contains("attributes")){
                    const auto& attrs=stats.at("attributes");
                    if(attrs.is_null())EquipmentScalar(out,tab,row,"stats.attributes",attrs,"id");
                    else{
                        if(!attrs.is_object()||attrs.size()>256)throw std::runtime_error("Invalid equipment attributes");
                        out.push_back({tab,row,-1,"stats.attributes","object",{},{}});
                        for(const auto& [key,value]:attrs.items()){
                            if(key.empty()||key.size()>900)throw std::runtime_error("Invalid attribute key");
                            EquipmentScalar(out,tab,row,"stats.attributes."+key,value,"signed");
                        }
                    }
                }
            }
        }
        ++row;
    }
}
inline EquipmentValues ProjectEquipment(const Json& raw,bool tabs){
    EquipmentValues out;
    if(!tabs){EquipmentRows(out,0,raw);return out;}
    if(!raw.is_array()||raw.size()>256)throw std::runtime_error("Invalid equipment tabs");
    std::set<int64_t> seen;
    for(const auto& tab:raw){
        const auto id=Id(tab.at("tab"));
        if(!id||!seen.insert(id).second)throw std::runtime_error("Invalid equipment tab identity");
        out.push_back({id,-1,-1,"equipment","array",{},{}});
        EquipmentField(out,id,-1,tab,"name","text");EquipmentField(out,id,-1,tab,"is_active","boolean");
        EquipmentRows(out,id,tab.at("equipment"));
        if(tab.contains("equipment_pvp")){
            const auto& p=tab.at("equipment_pvp");
            if(p.is_null())EquipmentScalar(out,id,-1,"equipment_pvp",p,"id");
            else{
                if(!p.is_object())throw std::runtime_error("Invalid PvP equipment");
                out.push_back({id,-1,-1,"equipment_pvp","object",{},{}});
                for(auto key:{"amulet","rune","relic"})EquipmentField(out,id,-1,p,key,"id","equipment_pvp.");
                EquipmentList(out,id,-1,p,"sigils","equipment_pvp.");
            }
        }
    }
    return out;
}
inline bool StoreEquipment(Database::Connection& db,const CharacterIdentity::Address& address,bool tabs,int64_t stamp,const EquipmentValues& values){
    const std::string field=tabs?"equipment_tabs":"equipment_physical";
    auto prior=db.Prepare("SELECT observed_us,binding_id,binding_revision FROM private_observation_snapshots WHERE account=? AND character=? AND field=?");
    prior.Bind(1,address.account);prior.Bind(2,address.name);prior.Bind(3,field);
    if(prior.Step()){
        if(prior.Integer(1)!=address.binding.id||prior.Integer(2)!=address.binding.revision)return false;
        if(prior.Integer(0)>=stamp)return true;
    }
    prior.Reset();
    if(!Store(db,address.account,address.name,address.binding.id,address.binding.revision,
              tabs?"character-equipmenttabs":"character-equipment",stamp,Fields{{field,{}}}))return false;
    auto put=db.Prepare("INSERT INTO private_equipment_values VALUES(?,?,?,?,?,?,?,?,?,?)");
    for(const auto& v:values){
        put.Bind(1,address.account);put.Bind(2,address.name);put.Bind(3,field);put.Bind(4,v.tab);put.Bind(5,v.row);
        put.Bind(6,v.key);put.Bind(7,v.ordinal);put.Bind(8,v.kind);BindOptional(put,9,v.number);BindOptional(put,10,v.text);
        put.Execute();put.Reset();
    }
    return true;
}
inline bool CaptureEquipment(const std::string& root,const CharacterIdentity::Address& address,const Json& raw,bool tabs,int64_t stamp){
    try{
        if(root.empty()||stamp<=0)return false;
        const auto values=ProjectEquipment(raw,tabs);
        std::lock_guard<std::mutex> lock(AccountCacheMutex());
        const auto path=Storage::Paths(root).AccountCache();std::filesystem::create_directories(path.parent_path());
        return WithAccountCache(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db){
            Database::Transaction tx(db);if(!StoreEquipment(db,address,tabs,stamp,values))return false;
            tx.Commit();return true;
        });
    }catch(...){return false;}
}
inline bool CaptureAccount(const std::string& root,const std::string& account,const Json& raw,int64_t stamp){
    try{return Write(root,account,"",0,0,"account",stamp,Account(account,raw));}catch(...){return false;}
}
inline bool CaptureCharacter(const std::string& root,const CharacterIdentity::Address& address,const Json& raw,int64_t stamp,bool combined){
    try{return Write(root,address.account,address.name,address.binding.id,address.binding.revision,combined?"character-summary":"character-core",stamp,Character(address,raw,combined));}catch(...){return false;}
}
inline bool CaptureCrafting(const std::string& root,const CharacterIdentity::Address& address,const Json& rows,int64_t stamp){
    try{Fields fields;Crafting(fields,Json{{"crafting",rows}});return Write(root,address.account,address.name,address.binding.id,address.binding.revision,"character-crafting",stamp,fields);}catch(...){return false;}
}
}
