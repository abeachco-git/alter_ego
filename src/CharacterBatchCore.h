#pragma once
#include "CharacterIdentityCore.h"
#include "CharacterScopes.h"
#include "CharacterMeasurements.h"
#include <nlohmann/json.hpp>
#include <map>
#include <optional>
#include <vector>

namespace AlterEgo::CharacterBatch {
using Json=nlohmann::json;
// Combined characters are much larger than public item records. Bound each
// request conservatively, independently of the public 200-ID API limit.
inline constexpr size_t Limit=20;
// Expand an already-triggered automatic request, never originate a job.
// Every account keeps its original demand first. Extras can fill only its
// first batch; explicit targets are never truncated.
inline std::vector<CharacterActivity::Key> OpportunisticTargets(
    const std::vector<CharacterActivity::Key>& seeds,
    const std::vector<CharacterActivity::Key>& eligible,
    const std::set<std::string>& batchAccounts){
    std::vector<CharacterActivity::Key> result;
    std::set<CharacterActivity::Key> seen;
    std::map<std::string,size_t> counts;
    for(const auto& key:seeds)if(!key.first.empty()&&!key.second.empty()&&seen.insert(key).second){
        ++counts[key.first];result.push_back(key);
    }
    for(const auto& key:eligible){
        const auto count=counts.find(key.first);
        if(key.second.empty()||!batchAccounts.count(key.first)||count==counts.end()||
           count->second>=Limit||!seen.insert(key).second)continue;
        ++count->second;result.push_back(key);
    }
    return result;
}
// Called at actual broker admission, not when the job is queued. Original
// demand cannot be manufactured from opportunistic cache candidates.
template<class Admit>
inline std::vector<std::string> AdmitDispatch(const std::vector<std::string>& candidates,
        const std::set<std::string>& original,bool requireOriginal,Admit&& admit){
    std::vector<std::string> names;
    for(const auto& name:candidates)if(admit(name))names.push_back(name);
    if(requireOriginal&&std::none_of(names.begin(),names.end(),[&](const auto& name){return original.count(name)!=0;}))
        names.clear();
    return names;
}
// An actual partial response may need narrow repair. Skipped automatic
// candidates may not turn into a second independent request.
inline bool NarrowRepairAllowed(bool restrictedAutomatic,bool original,bool attempted,bool repairable){
    return !restrictedAutomatic||repairable||(original&&!attempted);
}
inline bool Covered(CharacterScopes::Scope scope,CharacterScopes::Mask operation,const CharacterScopes::LiveCoverage& live){
    return !live.Automatic(scope)||((operation&scope)&&!(CharacterScopes::Required(operation,live)&scope));
}
// Existing combined data is parsed independently. Only a missing/rejected
// field would initiate transport; reconsider coverage at that boundary.
template<class Coverage,class CancelTicket>
bool AdmitScopeRequest(const Json* combinedField,bool manual,CharacterScopes::Scope scope,
    CharacterActivity::Ticket& ticket,Coverage coverage,CancelTicket cancel,CharacterScopes::Mask operation=CharacterScopes::All){
    return combinedField||!CharacterActivity::CancelCoveredUnsent(manual,ticket,
        [&]{return Covered(scope,operation,coverage());},cancel);
}
inline constexpr const char* Schema="2024-04-01T00:00:00.000Z";
template<class Encode>
inline std::string Path(const std::vector<std::string>& names,Encode encode){
    if(names.empty()||names.size()>Limit)return {};
    std::set<std::string> unique;
    std::string path="/v2/characters?ids=";
    for(const auto& name:names){
        if(!CharacterIdentity::Text(name)||!unique.insert(name).second)return {};
        if(unique.size()>1)path+=",";
        path+=encode(name);
    }
    return path+"&v="+Schema;
}
inline std::optional<std::map<std::string,Json>> Index(const std::vector<std::string>& names,Json rows){
    if(!rows.is_array()||names.empty()||names.size()>Limit)return std::nullopt;
    const std::set<std::string> expected(names.begin(),names.end());
    if(expected.size()!=names.size()||rows.size()>expected.size())return std::nullopt;
    std::map<std::string,Json> out;
    try{
        for(auto& row:rows){
            const auto name=row.at("name").get<std::string>();
            if(!expected.count(name)||out.count(name))return std::nullopt;
            out.emplace(name,std::move(row));
        }
    }catch(...){return std::nullopt;}
    return out; // absent names require independent targeted retrieval
}
inline std::optional<CharacterIdentity::Evidence> Evidence(const Json& row){
    try{return CharacterIdentity::Normalize({row.at("created").get<std::string>(),
        row.at("profession").get<std::string>(),row.at("race").get<std::string>()});}
    catch(...){return std::nullopt;}
}
// Identity acquisition alternatives must independently corroborate the
// exact same name and durable fingerprint. A contradictory positive is
// not an endpoint-availability problem and must never trigger repair.
enum class IdentityCheck { Missing, Conflict, Match };
inline IdentityCheck CheckIdentity(const Json& row,const std::string& name,
    const CharacterIdentity::Evidence& expected){
    try{
        if(!row.is_object()||!row.contains("name")||!row.at("name").is_string())return IdentityCheck::Missing;
        if(row.at("name").get<std::string>()!=name)return IdentityCheck::Conflict;
        const auto evidence=Evidence(row);
        if(!evidence)return IdentityCheck::Missing;
        return *evidence==expected?IdentityCheck::Match:IdentityCheck::Conflict;
    }catch(...){return IdentityCheck::Missing;}
}
inline bool IdentityRepairAllowed(int status,bool malformed,IdentityCheck check,bool neutral){
    return !neutral&&check==IdentityCheck::Missing&&
        (status==403||status==501||malformed||status==200);
}
inline bool SplitRequired(int status){return status==413||status==414;}
inline bool NarrowFallback(int status){return status==403||status==404||status==501;}
// Inventory summaries are compatible only when both storage scopes are
// independently demanded. No change to either scope's eligibility.
inline bool StorageSummaryEligible(bool fullScope,bool permissions,bool bagsDue,bool equipmentDue){
    return fullScope&&permissions&&bagsDue&&equipmentDue;
}
// Explicit full storage requests may use the combined owner for multiple
// exact admitted targets, including a restricted character selection.
inline bool FullManualStorageBatch(bool fullScope,bool permissions,size_t admittedCount){
    return StorageSummaryEligible(fullScope,permissions,true,true)&&admittedCount>1;
}
// The named URL is already formed by this point. If a member loses its
// required storage demand, retire the unsent request neutrally; the ordinary
// scheduler can reconsider any remaining original demand on its next pass.
template<class Needed>
inline bool StorageSummaryStillNeeded(const std::vector<std::string>& names,bool authorized,Needed&& needed){
    return authorized&&!names.empty()&&std::all_of(names.begin(),names.end(),needed);
}
inline bool RepairStorageField(int status,bool deferred,bool dispatched,bool terminal){
    return !deferred&&dispatched&&!terminal&&(status==200||NarrowFallback(status)||SplitRequired(status));
}
inline bool AcceptStatus(int status,bool bulk){return status==200||(bulk&&status==206);}
inline const Json* Field(const Json& row,CharacterScopes::Scope scope){
    using namespace CharacterScopes;
    if(scope==Core)return &row;
    if(scope==Physical)return nullptr; // shared storage broker validates physical rows
    try{
        if(scope==Crafting){const auto& a=row.at("crafting");return CharacterMeasurements::DecodeCrafting(a).complete?&a:nullptr;}
        if(scope!=Builds&&scope!=Tabs)return nullptr;
        const auto& a=row.at(scope==Builds?"build_tabs":"equipment_tabs");
        const auto& count=row.at(scope==Builds?"build_tabs_unlocked":"equipment_tabs_unlocked");
        const auto& active=row.at(scope==Builds?"active_build_tab":"active_equipment_tab");
        if(!a.is_array()||a.empty()||!count.is_number_integer()||!active.is_number_integer()||
           count.get<int64_t>()!=static_cast<int64_t>(a.size())||active.get<int64_t>()<=0)return nullptr;
        std::set<int64_t> seen;unsigned activeCount=0;
        for(const auto& tab:a){
            const auto& id=tab.at("tab");const auto& selected=tab.at("is_active");
            if(!id.is_number_integer()||id.get<int64_t>()<=0||!seen.insert(id.get<int64_t>()).second||
               !selected.is_boolean())return nullptr;
            if(selected.get<bool>()){
                if(id.get<int64_t>()!=active.get<int64_t>())return nullptr;
                ++activeCount;
            }
        }
        return activeCount==1?&a:nullptr;
    }catch(...){return nullptr;}
}
} // namespace AlterEgo::CharacterBatch
