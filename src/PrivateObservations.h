#pragma once
#include "AccountCacheSchema.h"
#include "PrivateObservationCore.h"
#include "CharacterIdentityRuntime.h"
#include "CharacterBatchCore.h"
#include "ObservationTime.h"
#include "ClearsReset.h"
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
// Existing authenticated skin ownership is not an additional-acquisition
// dataset. Its display cache also contains optimistic local unlock events.
inline constexpr AccountCollectionPolicy VerifiedSkinOwnership{"skin_ownership",false,100000};
inline const AccountCollectionPolicy& CollectionPolicy(const std::string& field){
    if(field==VerifiedSkinOwnership.field)return VerifiedSkinOwnership;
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
// Daily completion IDs deliberately do not enter the ordinary unlock list.
inline constexpr AccountCollectionPolicy DailyCraftingPolicy{"dailycrafting",true,4096};
struct DailyCraftingEvidence {int64_t epoch=0,receivedUs=0;};
inline bool DailyCraftingWindow(int64_t stamp,const DailyCraftingEvidence& evidence){
    return stamp>0&&evidence.receivedUs>=stamp&&
        ClearsReset::DailyWindow(evidence.epoch,stamp/1000000,evidence.receivedUs/1000000);
}
inline Fields ProjectDailyCrafting(const Json& raw){
    if(!raw.is_array()||raw.size()>DailyCraftingPolicy.maximum)throw std::runtime_error("Invalid daily crafting array");
    std::vector<Value> rows;rows.reserve(raw.size());
    for(const auto& member:raw)rows.push_back(Scalar(member,"text"));
    ValidateAccountCollection(DailyCraftingPolicy,rows);
    return {{DailyCraftingPolicy.field,std::move(rows)}};
}
// Rich endpoint rows use dedicated typed tags within the existing observation
// repository. Each endpoint has a single snapshot, including mastery points:
// totals first, then unlocked IDs, preserving both source array orders.
inline size_t ProgressMaximum(const std::string& field){
    if(field=="finishers"||field=="homestead_decorations"||field=="masteries")return 100000;
    if(field=="account_progression")return 4096;
    if(field=="mastery_points")return 104096; // 4096 regions + 100000 unlocked IDs
    throw std::runtime_error("Unknown private progression endpoint");
}
inline void ValidateAccountProgress(const std::string& field,const std::vector<Value>& rows){
    if(rows.size()>ProgressMaximum(field))throw std::runtime_error("Progress collection bound exceeded");
    std::set<int64_t> ids;std::set<std::string> names;
    bool unlocked=false;
    for(const auto& v:rows){
        const bool id=v.number&&*v.number>0&&*v.number<=UINT32_MAX;
        const bool num=v.number&&*v.number>=0;
        const bool rank=v.rank&&*v.rank>=0;
        const bool text=v.text&&CharacterIdentity::Text(*v.text,128);
        bool valid=false;
        if(field=="finishers"){
            valid=v.type=="finisher"&&id&&!v.text&&(!v.rank||rank)&&v.done&&(*v.done==0||*v.done==1);
        }else if(field=="homestead_decorations"){
            valid=v.type=="placed_decoration"&&id&&rank&&!v.text&&!v.done;
        }else if(field=="masteries"){
            valid=v.type=="mastery_level"&&id&&(!v.rank||rank)&&!v.text&&!v.done;
        }else if(field=="account_progression"){
            valid=v.type=="progression_value"&&text&&num&&!v.rank&&!v.done;
        }else if(field=="mastery_points"){
            if(v.type=="mastery_total")valid=!unlocked&&text&&num&&rank&&!v.done;
            else if(v.type=="mastery_unlocked"){
                unlocked=true;valid=id&&!v.text&&!v.rank&&!v.done;
            }
        }
        if(!valid)throw std::runtime_error("Invalid typed progression row");
        if(v.text){
            if(!names.insert(*v.text).second||names.size()>4096)throw std::runtime_error("Duplicate or excessive progression string ID");
        }else if(!ids.insert(*v.number).second||ids.size()>100000)throw std::runtime_error("Duplicate or excessive progression numeric ID");
    }
}
inline Fields ProjectAccountProgress(const std::string& field,const Json& raw){
    const auto maximum=ProgressMaximum(field);
    std::vector<Value> rows;
    auto array=[&](const Json& list,size_t bound,auto parse){
        if(!list.is_array()||list.size()>bound)throw std::runtime_error("Invalid progression array");
        rows.reserve(rows.size()+list.size());
        for(const auto& row:list)rows.push_back(parse(row));
    };
    auto optionalNumber=[](const Json& row,const char* key)->std::optional<int64_t>{
        if(!row.contains(key))return std::nullopt;
        return Number(row.at(key));
    };
    if(field=="mastery_points"){
        if(!raw.is_object())throw std::runtime_error("Invalid mastery points object");
        array(raw.at("totals"),4096,[](const Json& row){
            Value v{"mastery_total",Number(row.at("earned")),Number(row.at("spent"))};
            v.text=Text(row.at("region"));return v;
        });
        array(raw.at("unlocked"),100000,[](const Json& row){return Value{"mastery_unlocked",Id(row)};});
    }else{
        array(raw,maximum,[&](const Json& row){
            if(field=="finishers")return Value{"finisher",Id(row.at("id")),optionalNumber(row,"quantity"),Bool(row.at("permanent"))};
            if(field=="homestead_decorations")return Value{"placed_decoration",Id(row.at("id")),Number(row.at("count"))};
            if(field=="masteries")return Value{"mastery_level",Id(row.at("id")),optionalNumber(row,"level")};
            Value v{"progression_value",Number(row.at("value"))};v.text=Text(row.at("id"));return v;
        });
    }
    ValidateAccountProgress(field,rows);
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
    Single(out,raw,"gender","gender","text");
    for(auto key:{"level","age","deaths"})Single(out,raw,key,key,"number");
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
                  int64_t binding,int64_t revision,const std::string& source,int64_t stamp,const Fields& fields,
                  std::optional<DailyCraftingEvidence> daily={}){
    if(account.empty()||stamp<=0)return false;
    if(source=="account-dailycrafting"){
        if(!CharacterIdentity::Text(account)||!character.empty()||binding||revision||fields.size()!=1||
            !fields.count(DailyCraftingPolicy.field)||!daily||!DailyCraftingWindow(stamp,*daily))return false;
        try{ValidateAccountCollection(DailyCraftingPolicy,fields.at(DailyCraftingPolicy.field));}
        catch(const std::exception&){return false;}
    }else if(daily)return false;
    if(source=="account-collection"||source=="account-progression"){
        if(!CharacterIdentity::Text(account)||!character.empty()||binding||revision||fields.size()!=1)return false;
        try{for(const auto& [name,rows]:fields){
            if(source=="account-collection")ValidateAccountCollection(CollectionPolicy(name),rows);
            else ValidateAccountProgress(name,rows);
        }}catch(const std::exception&){return false;}
    }
    if(!character.empty()){
        auto match=db.Prepare("SELECT 1 FROM cache_character_bindings WHERE account=? AND name=? AND local_id=? AND binding_revision=?");
        match.Bind(1,account);match.Bind(2,character);match.Bind(3,binding);match.Bind(4,revision);
        if(!match.Step())return false;
    }else if(binding||revision)return false;
    auto prior=db.Prepare("SELECT observed_us,binding_id,binding_revision FROM private_observation_snapshots WHERE account=? AND character=? AND field=?");
    auto erase=db.Prepare("DELETE FROM private_observation_snapshots WHERE account=? AND character=? AND field=?");
    auto head=db.Prepare("INSERT INTO private_observation_snapshots(account,character,field,observed_us,binding_id,binding_revision,source,reset_epoch) VALUES(?,?,?,?,?,?,?,?)");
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
        key(head,name);head.Bind(4,stamp);head.Bind(5,binding);head.Bind(6,revision);head.Bind(7,source);if(daily)head.Bind(8,daily->epoch);else head.BindNull(8);head.Execute();head.Reset();
        int64_t ordinal=0;
        for(const auto& v:rows){
            key(child,name);child.Bind(4,ordinal++);child.Bind(5,v.type);BindOptional(child,6,v.number);BindOptional(child,7,v.text);BindOptional(child,8,v.rank);BindOptional(child,9,v.done);
            child.Execute();child.Reset();
        }
    }
    return true;
}
inline bool Write(const std::string& root,const std::string& account,const std::string& character,
                  int64_t binding,int64_t revision,const std::string& source,int64_t stamp,const Fields& fields,
                  std::optional<DailyCraftingEvidence> daily={}){
    if(fields.empty())return source!="account-dailycrafting"&&!daily;
    if(root.empty())return false;
    try{
        std::lock_guard<std::mutex> lock(AccountCacheMutex());
        const auto path=Storage::Paths(root).AccountCache();std::filesystem::create_directories(path.parent_path());
        return WithAccountCache(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db){
            Database::Transaction tx(db);if(!Store(db,account,character,binding,revision,source,stamp,fields,daily))return false;
            tx.Commit();return true;
        });
    }catch(...){return false;}
}
// Worker-only read from the same owner; nullopt is missing, an empty member
// vector with a watermark is a verified empty response.
struct AccountCollectionSnapshot { int64_t observedUs; std::vector<Value> members; std::optional<int64_t> resetEpoch{}; };
struct AccountObservationStamp {int64_t observedUs=0;std::optional<int64_t> resetEpoch{};};
inline AccountObservationStamp ValidateAccountStamp(int64_t stamp,std::optional<int64_t> epoch,const std::string& source){
    if(stamp<=0||(source=="account-dailycrafting"?
        !epoch||!DailyCraftingWindow(stamp,{*epoch,stamp}):epoch.has_value()))
        throw std::runtime_error("Invalid account observation watermark");
    return {stamp,epoch};
}
// Header-only freshness read; never materializes a large member array.
inline AccountObservationStamp ReadAccountObservationStamp(Database::Connection& db,
        const std::string& account,const std::string& field,const std::string& source){
    if(!CharacterIdentity::Text(account))throw std::runtime_error("Invalid account identity");
    auto q=db.Prepare("SELECT observed_us,reset_epoch FROM private_observation_snapshots WHERE account=? AND character='' AND field=? AND source=?");
    q.Bind(1,account);q.Bind(2,field);q.Bind(3,source);
    if(!q.Step())return {};
    return ValidateAccountStamp(q.Integer(0),q.IsNull(1)?std::nullopt:std::optional<int64_t>{q.Integer(1)},source);
}
// Single joined statement keeps header and members on the same SQLite read
// snapshot, including when this helper is called without an outer transaction.
inline std::optional<AccountCollectionSnapshot> ReadAccountObservation(Database::Connection& db,
        const std::string& account,const std::string& field,const std::string& source,size_t maximum){
    if(!CharacterIdentity::Text(account))throw std::runtime_error("Invalid account identity");
    auto rows=db.Prepare("SELECT h.observed_us,v.ordinal,v.value_type,v.number_value,v.text_value,v.rank_value,v.done_value,h.reset_epoch "
        "FROM private_observation_snapshots h LEFT JOIN private_observation_values v USING(account,character,field) "
        "WHERE h.account=? AND h.character='' AND h.field=? AND h.source=? ORDER BY v.ordinal");
    rows.Bind(1,account);rows.Bind(2,field);rows.Bind(3,source);
    if(!rows.Step())return std::nullopt;
    const auto stamp=ValidateAccountStamp(rows.Integer(0),rows.IsNull(7)?std::nullopt:std::optional<int64_t>{rows.Integer(7)},source);
    AccountCollectionSnapshot out{stamp.observedUs,{},stamp.resetEpoch};
    do{
        if(rows.IsNull(1))break;
        if(out.members.size()>=maximum||rows.Integer(1)!=static_cast<int64_t>(out.members.size()))
            throw std::runtime_error("Invalid account observation member");
        Value value{rows.Text(2)};
        if(!rows.IsNull(3))value.number=rows.Integer(3);
        if(!rows.IsNull(4))value.text=rows.Text(4);
        if(!rows.IsNull(5))value.rank=rows.Integer(5);
        if(!rows.IsNull(6))value.done=rows.Integer(6);
        out.members.push_back(std::move(value));
    }while(rows.Step());
    return out;
}
inline std::optional<AccountCollectionSnapshot> ReadAccountCollection(Database::Connection& db,
        const std::string& account,const std::string& field){
    const auto& policy=CollectionPolicy(field);
    auto result=ReadAccountObservation(db,account,field,"account-collection",policy.maximum);
    if(result)ValidateAccountCollection(policy,result->members);
    return result;
}
inline std::optional<AccountCollectionSnapshot> ReadAccountProgress(Database::Connection& db,
        const std::string& account,const std::string& field){
    auto result=ReadAccountObservation(db,account,field,"account-progression",ProgressMaximum(field));
    if(result)ValidateAccountProgress(field,result->members);
    return result;
}
inline std::optional<AccountCollectionSnapshot> ReadDailyCrafting(Database::Connection& db,const std::string& account){
    auto result=ReadAccountObservation(db,account,DailyCraftingPolicy.field,"account-dailycrafting",DailyCraftingPolicy.maximum);
    if(result)ValidateAccountCollection(DailyCraftingPolicy,result->members);
    return result;
}
// Future authenticated callers must hold NativeAccounts::CommitIfCurrent for
// the exact admitted account. This adapter performs no network or admission.
inline bool CaptureAccountCollection(const std::string& root,const std::string& account,
        const std::string& field,const Json& raw,int64_t stamp){
    try{return Write(root,account,"",0,0,"account-collection",stamp,ProjectAccountCollection(field,raw));}
    catch(const std::exception&){return false;}
}
// Future authenticated callers must hold the exact account commit gate.
inline bool CaptureAccountProgress(const std::string& root,const std::string& account,
        const std::string& field,const Json& raw,int64_t stamp){
    try{return Write(root,account,"",0,0,"account-progression",stamp,ProjectAccountProgress(field,raw));}
    catch(const std::exception&){return false;}
}
inline bool StoreStructured(Database::Connection& db,const CharacterIdentity::Address& address,const std::string& field,
                            const std::string& source,int64_t stamp,const EquipmentValues& values){
    if(stamp<=0||address.account.empty()||address.name.empty())return false;
    auto binding=db.Prepare("SELECT 1 FROM cache_character_bindings WHERE account=? AND name=? AND local_id=? AND binding_revision=?");
    binding.Bind(1,address.account);binding.Bind(2,address.name);binding.Bind(3,address.binding.id);binding.Bind(4,address.binding.revision);
    if(!binding.Step())return false;
    binding.Reset();
    auto prior=db.Prepare("SELECT observed_us,binding_id,binding_revision FROM private_observation_snapshots WHERE account=? AND character=? AND field=?");
    prior.Bind(1,address.account);prior.Bind(2,address.name);prior.Bind(3,field);
    if(prior.Step()){
        if(prior.Integer(1)!=address.binding.id||prior.Integer(2)!=address.binding.revision)return false;
        if(prior.Integer(0)>=stamp)return true;
    }
    prior.Reset();
    if(!Store(db,address.account,address.name,address.binding.id,address.binding.revision,
              source,stamp,Fields{{field,{}}}))return false;
    auto put=db.Prepare("INSERT INTO private_equipment_values VALUES(?,?,?,?,?,?,?,?,?,?)");
    for(const auto& v:values){
        put.Bind(1,address.account);put.Bind(2,address.name);put.Bind(3,field);put.Bind(4,v.tab);put.Bind(5,v.row);
        put.Bind(6,v.key);put.Bind(7,v.ordinal);put.Bind(8,v.kind);BindOptional(put,9,v.number);BindOptional(put,10,v.text);
        put.Execute();put.Reset();
    }
    return true;
}
inline bool StoreEquipment(Database::Connection& db,const CharacterIdentity::Address& address,bool tabs,int64_t stamp,const EquipmentValues& values){
    return StoreStructured(db,address,tabs?"equipment_tabs":"equipment_physical",
                           tabs?"character-equipmenttabs":"character-equipment",stamp,values);
}
template<class Project> inline bool CaptureStructured(const std::string& root,const CharacterIdentity::Address& address,
        const Json& raw,const std::string& field,const std::string& source,int64_t stamp,Project project){
    try{
        if(root.empty()||stamp<=0)return false;
        const auto values=project(raw);
        std::lock_guard<std::mutex> lock(AccountCacheMutex());
        const auto path=Storage::Paths(root).AccountCache();std::filesystem::create_directories(path.parent_path());
        return WithAccountCache(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db){
            Database::Transaction tx(db);if(!StoreStructured(db,address,field,source,stamp,values))return false;
            tx.Commit();return true;
        });
    }catch(...){return false;}
}
inline bool CaptureEquipment(const std::string& root,const CharacterIdentity::Address& address,const Json& raw,bool tabs,int64_t stamp){
    return CaptureStructured(root,address,raw,tabs?"equipment_tabs":"equipment_physical",
        tabs?"character-equipmenttabs":"character-equipment",stamp,[&](const Json& j){return ProjectEquipment(j,tabs);});
}
inline bool CaptureBuildTabs(const std::string& root,const CharacterIdentity::Address& address,const Json& raw,int64_t stamp){
    return CaptureStructured(root,address,raw,"build_tabs","character-buildtabs",stamp,ProjectBuildTabs);
}
// A complete tab index must also include the body required by the normal
// projection. A source-only partial observation never supersedes it.
inline bool CompleteSummaryTabs(const Json& raw,CharacterScopes::Scope scope){
    const auto* rows=CharacterBatch::Field(raw,scope);
    if(!rows)return false;
    const bool builds=scope==CharacterScopes::Builds;
    for(const auto& row:*rows){
        const auto it=row.find(builds?"build":"equipment");
        if(it==row.end()||(builds?!it->is_object():!it->is_array()))return false;
    }
    return true;
}
// Partial combined lists are observations of the summary, not authoritative
// replacements for complete independently fetched tab sets. The existing
// completeness policy classifies them without changing admission/freshness.
inline bool CaptureSummaryStructures(const std::string& root,const CharacterIdentity::Address& address,
        const Json& raw,int64_t stamp,bool discovery){
    bool ok=true;
    if(raw.contains("build_tabs")){
        const bool complete=CompleteSummaryTabs(raw,CharacterScopes::Builds);
        ok=CaptureStructured(root,address,raw.at("build_tabs"),complete?"build_tabs":"build_tabs_summary",
            "character-summary",stamp,ProjectBuildTabs)&&ok;
    }
    if(raw.contains("equipment_tabs")){
        const bool complete=CompleteSummaryTabs(raw,CharacterScopes::Tabs);
        ok=CaptureStructured(root,address,raw.at("equipment_tabs"),complete?"equipment_tabs":"equipment_tabs_summary",
            "character-summary",stamp,[&](const Json& j){return ProjectEquipment(j,true,!complete);})&&ok;
    }
    // Normal summary storage uses the broker's existing atomic inventory
    // publisher; discovery never enters that broker or advances its scopes.
    if(raw.contains("equipment_pvp"))
        ok=CaptureStructured(root,address,raw.at("equipment_pvp"),"pvp_summary","character-summary",stamp,ProjectPvp)&&ok;
    if(discovery&&raw.contains("equipment")){
        const auto& physical=raw.at("equipment");
        ok=CaptureStructured(root,address,physical,physical.is_null()?"equipment_physical_summary":"equipment_physical",
            "character-summary",stamp,[](const Json& j){return ProjectEquipment(j,false,true);})&&ok;
    }
    if(discovery&&raw.contains("bags"))
        ok=CaptureStructured(root,address,raw.at("bags"),"bags_discovery","character-summary",stamp,ProjectDiscoveredBags)&&ok;
    return ok;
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
inline bool CaptureCharacter(const std::string& root,const CharacterIdentity::Address& address,const Json& raw,int64_t stamp,bool combined,bool discovery=false){
    try{
        const auto fields=Character(address,raw,combined); // verifies the full exact source identity first
        const bool scalar=Write(root,address.account,address.name,address.binding.id,address.binding.revision,
            combined?"character-summary":"character-core",stamp,fields);
        const bool structured=!combined||CaptureSummaryStructures(root,address,raw,stamp,discovery);
        return scalar&&structured;
    }catch(...){return false;}
}
inline bool CaptureCrafting(const std::string& root,const CharacterIdentity::Address& address,const Json& rows,int64_t stamp){
    try{Fields fields;Crafting(fields,Json{{"crafting",rows}});return Write(root,address.account,address.name,address.binding.id,address.binding.revision,"character-crafting",stamp,fields);}catch(...){return false;}
}
}
