#pragma once
#include "AccountCacheSchema.h"
#include "PrivateObservationCore.h"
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
inline Value Scalar(const Json& j,const std::string& type,bool nullable=false){
    if(j.is_null()&&nullable)return {"null"};
    if(type=="text"){Value v{"text"};v.text=Text(j);return v;}
    if(type=="boolean")return {"boolean",Bool(j)};
    return {"number",type=="id"?Id(j):Number(j)};
}
// Only approved simple account collections; rich and reset-sensitive records
// have different contracts. No network or public metadata dependency.
struct AccountCollectionPolicy { const char* field; bool text; size_t maximum; };
inline constexpr AccountCollectionPolicy AccountCollections[]={
    {"mount_types",true,4096},{"mount_skins",false,100000},
    {"gliders",false,100000},{"minis",false,100000},{"outfits",false,100000},
    {"dyes",false,100000},{"titles",false,100000},{"novelties",false,100000},
    {"jadebots",false,100000},{"skiffs",false,100000},{"mailcarriers",false,100000},
    {"emotes",true,4096},{"home_nodes",true,4096},{"home_cats",false,100000},
    {"account_recipes",false,100000},{"homestead_glyphs",true,4096}
};
inline const AccountCollectionPolicy& CollectionPolicy(const std::string& field){
    for(const auto& policy:AccountCollections)if(field==policy.field)return policy;
    throw std::runtime_error("Unknown account collection");
}
inline void ValidateAccountCollection(const AccountCollectionPolicy& policy,const std::vector<Value>& rows){
    if(rows.size()>policy.maximum)throw std::runtime_error("Account collection bound exceeded");
    std::set<int64_t> numbers;std::set<std::string> strings;
    for(const auto& row:rows){
        if(row.rank||row.done)throw std::runtime_error("Unexpected account collection value");
        if(policy.text){
            if(row.type!="text"||row.number||!row.text||!CharacterIdentity::Text(*row.text,128)||
                !strings.insert(*row.text).second)throw std::runtime_error("Invalid or duplicate string collection ID");
        }else{
            if(row.type!="number"||row.text||!row.number||*row.number<=0||*row.number>UINT32_MAX||
                !numbers.insert(*row.number).second)throw std::runtime_error("Invalid or duplicate numeric collection ID");
        }
    }
}
inline Fields ProjectAccountCollection(const std::string& field,const Json& raw){
    const auto& policy=CollectionPolicy(field);
    if(!raw.is_array()||raw.size()>policy.maximum)throw std::runtime_error("Invalid account collection array");
    std::vector<Value> rows;rows.reserve(raw.size());
    for(const auto& member:raw)rows.push_back(Scalar(member,policy.text?"text":"id"));
    ValidateAccountCollection(policy,rows);
    return {{field,std::move(rows)}};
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
    for(auto key:{"name","created","last_modified"})Single(out,raw,key,key,"text");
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
    Single(out,raw,"last_modified","last_modified","text",true);
    List(out,raw,"flags","flags",256,[](const Json& j){return Scalar(j,"text");});
    if(!combined)return out;
    List(out,raw,"backstory","backstory",4096,[](const Json& j){return Scalar(j,"text");});
    List(out,raw,"recipes","recipes",100000,[](const Json& j){return Scalar(j,"id");});
    List(out,raw,"training","training",4096,[](const Json& j){return Value{"training",Id(j.at("id")),Number(j.at("spent")),Bool(j.at("done"))};});
    List(out,raw,"wvw_abilities","wvw_abilities",4096,[](const Json& j){return Value{"rank",Id(j.at("id")),Number(j.at("rank"))};});
    for(auto key:{"build_tabs_unlocked","equipment_tabs_unlocked","active_build_tab","active_equipment_tab"})Single(out,raw,key,key,"number");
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
    if(source=="account-collection"){
        if(!CharacterIdentity::Text(account)||!character.empty()||binding||revision||fields.size()!=1)return false;
        try{for(const auto& [name,rows]:fields)ValidateAccountCollection(CollectionPolicy(name),rows);}
        catch(const std::exception&){return false;}
    }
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
// Worker-only read from the same owner; nullopt is missing, an empty member
// vector with a watermark is a verified empty response.
struct AccountCollectionSnapshot { int64_t observedUs; std::vector<Value> members; };
inline std::optional<AccountCollectionSnapshot> ReadAccountCollection(Database::Connection& db,
        const std::string& account,const std::string& field){
    const auto& policy=CollectionPolicy(field);
    if(!CharacterIdentity::Text(account))throw std::runtime_error("Invalid account identity");
    auto head=db.Prepare("SELECT observed_us FROM private_observation_snapshots WHERE account=? AND character='' AND field=? AND source='account-collection'");
    head.Bind(1,account);head.Bind(2,field);
    if(!head.Step())return std::nullopt;
    AccountCollectionSnapshot out{head.Integer(0),{}};
    if(out.observedUs<=0)throw std::runtime_error("Invalid account collection watermark");
    auto rows=db.Prepare("SELECT ordinal,value_type,number_value,text_value,rank_value,done_value FROM private_observation_values WHERE account=? AND character='' AND field=? ORDER BY ordinal");
    rows.Bind(1,account);rows.Bind(2,field);
    while(rows.Step()){
        if(out.members.size()>=policy.maximum||rows.Integer(0)!=static_cast<int64_t>(out.members.size())||
            !rows.IsNull(4)||!rows.IsNull(5))throw std::runtime_error("Invalid account collection member");
        Value value{rows.Text(1)};
        if(!rows.IsNull(2))value.number=rows.Integer(2);
        if(!rows.IsNull(3))value.text=rows.Text(3);
        out.members.push_back(std::move(value));
    }
    ValidateAccountCollection(policy,out.members);
    return out;
}
// Future authenticated callers must hold NativeAccounts::CommitIfCurrent for
// the exact admitted account. This adapter performs no network or admission.
inline bool CaptureAccountCollection(const std::string& root,const std::string& account,
        const std::string& field,const Json& raw,int64_t stamp){
    try{return Write(root,account,"",0,0,"account-collection",stamp,ProjectAccountCollection(field,raw));}
    catch(const std::exception&){return false;}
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
// Guild metadata belongs to the account's verified guild access, not the
// guild-wide stash success. No stash row or success timestamp is required.
inline bool CaptureGuild(const std::string& root,const std::string& account,const std::string& guild,const Json& raw,int64_t stamp){
    try{
        if(account.empty()||stamp<=0)return false;
        const auto fields=ProjectGuild(raw,guild);
        std::lock_guard<std::mutex> lock(AccountCacheMutex());
        const auto path=Storage::Paths(root).AccountCache();std::filesystem::create_directories(path.parent_path());
        return WithAccountCache(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db){
            Database::Transaction tx(db);
            auto access=db.Prepare("SELECT 1 FROM native_guild_access WHERE account=? AND guild_id=?");
            access.Bind(1,account);access.Bind(2,guild);if(!access.Step())return false;
            auto prior=db.Prepare("SELECT observed_us FROM native_guild_metadata_snapshots WHERE account=? AND guild_id=? AND field=?");
            auto erase=db.Prepare("DELETE FROM native_guild_metadata_snapshots WHERE account=? AND guild_id=? AND field=?");
            auto head=db.Prepare("INSERT INTO native_guild_metadata_snapshots VALUES(?,?,?,?)");
            auto child=db.Prepare("INSERT INTO native_guild_metadata_values VALUES(?,?,?,?,?,?,?,?)");
            const auto key=[&](Database::Statement& q,const std::string& field){q.Bind(1,account);q.Bind(2,guild);q.Bind(3,field);};
            for(const auto& [field,values]:fields){
                key(prior,field);const bool stale=prior.Step()&&prior.Integer(0)>=stamp;prior.Reset();if(stale)continue;
                key(erase,field);erase.Execute();erase.Reset();
                key(head,field);head.Bind(4,stamp);head.Execute();head.Reset();
                for(const auto& v:values){
                    key(child,field);child.Bind(4,v.key);child.Bind(5,v.ordinal);child.Bind(6,v.kind);
                    BindOptional(child,7,v.number);BindOptional(child,8,v.text);child.Execute();child.Reset();
                }
            }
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
