#pragma once
#include "RefreshPrimitives.h"
#include <cstdint>
#include <limits>
#include <string>
#include <set>
#include <vector>
#include <algorithm>
namespace AlterEgo::RefreshEngine {
// Ordinary wall-clock policy; specialized metadata/transport/reset backoffs
// retain their own owners and timing.
inline constexpr int64_t BrowseSeconds=1800, DefaultObjectiveSeconds=900;
inline constexpr int64_t CharacterSeconds=600, LogoutGraceSeconds=600, SkinOwnershipSeconds=900;
inline constexpr int64_t RosterSeconds=86400, SeasonSeconds=86400;
inline constexpr int64_t SpecializationDebounceSeconds=8;
namespace ScopeName {
inline constexpr char Core[]="Core", Builds[]="BuildTabs", Tabs[]="EquipmentTabs",
    Physical[]="PhysicalSupplement", Crafting[]="Crafting", Bank[]="Bank",
    Shared[]="Shared inventory", Materials[]="Materials", Armory[]="Legendary Armory",
    Bags[]="Bags", Equipment[]="Equipment", Roster[]="Roster";
}
inline bool SharedActivityStorage(const std::string& scope){
    using namespace ScopeName;
    return scope==Bank||scope==Shared||scope==Materials||scope==Armory;
}
inline bool ActivityInventoryScope(const std::string& scope){
    using namespace ScopeName;
    return scope==Bags||scope==Equipment||SharedActivityStorage(scope);
}
inline constexpr char AccountProfile[]="Account profile";
inline constexpr char StatisticsDemand[]="Statistics";
inline bool StatisticsAccountScope(const std::string& scope){
    return scope==AccountProfile||scope==ScopeName::Bank||scope==ScopeName::Shared||scope==ScopeName::Armory;
}
inline bool SharedAccountStorage(const std::string& scope){return SharedActivityStorage(scope)||scope=="Wallet"||scope=="Delivery box"||scope==AccountProfile;}
inline constexpr const char* AccountStorageScopes[]={"Wallet",ScopeName::Bank,ScopeName::Shared,ScopeName::Materials,ScopeName::Armory,"Delivery box"};
inline int64_t ActivitySeconds(bool accountWide,const std::string& scope){
    return !accountWide||(SharedAccountStorage(scope)&&scope!=ScopeName::Armory)?CharacterSeconds:BrowseSeconds;
}
inline int64_t InventorySeconds(const std::string& scope){
    using namespace ScopeName;
    if(scope==Roster)return RosterSeconds;
    if(scope==AccountProfile)return BrowseSeconds;
    return ActivitySeconds(scope!=Bags&&scope!=Equipment,scope);
}
inline bool InventoryPermitted(const std::set<std::string>& permissions,const std::string& scope){
    using namespace ScopeName;
    return scope==AccountProfile?permissions.count("account"):
        scope=="Wallet"?permissions.count("wallet"):
        scope=="Guild access"?permissions.count("guilds"):
        scope==Roster?permissions.count("characters"):
        scope=="Delivery box"?permissions.count("tradingpost"):
        permissions.count("inventories")&&((scope!=Bags&&scope!=Equipment)||permissions.count("characters"))&&(scope!=Armory||permissions.count("unlocks"));
}
// Login activates demand, never freshness. Overdue data at login skips
// ordinary staggering; specialization debounce is an independent earlier trigger.
inline Eligibility ActiveEligibility(int64_t success,int64_t attempt,int64_t now,
    int64_t login,int64_t interval,int64_t offset,int64_t specAt=0){
    const bool overdueAtLogin=login>0&&login<=now&&!TimedFresh(success,login,interval)&&success<=login;
    auto normal=TimedEligibility(success,0,now,interval,false,0,overdueAtLogin?0:offset);
    if(specAt>0&&!normal.due&&specAt<normal.at)
        normal={now>=specAt?WaitReason::Due:WaitReason::SpecDebounce,specAt,now>=specAt};
    if(const auto retry=RetryUntil(success,attempt,now))return {WaitReason::Retry,retry,false};
    return normal;
}
struct AccountStorageCandidate {
    std::string scope;
    bool allowed=false,seed=false,previouslyRetrieved=false;
    Eligibility eligibility;
};
// One visible, actually due seed is required. Existing cached peers may join
// within the ordinary stagger window, never during propagation or retry waits.
inline std::set<std::string> PlanAccountStorage(const std::vector<AccountStorageCandidate>& rows,int64_t now){
    std::set<std::string> out;
    const bool triggered=std::any_of(rows.begin(),rows.end(),[](const auto& r){
        return SharedAccountStorage(r.scope)&&r.allowed&&r.seed&&r.eligibility.due;
    });
    if(!triggered)return out;
    for(const auto& r:rows){
        if(!SharedAccountStorage(r.scope)||!r.allowed||(!r.seed&&!r.previouslyRetrieved))continue;
        const auto& q=r.eligibility;
        const bool nearDue=(q.reason==WaitReason::Current||q.reason==WaitReason::ActiveInterval||q.reason==WaitReason::Stagger)&&
            q.at>now&&q.at-now<=StaggerMaxSeconds;
        if(q.due||nearDue)out.insert(r.scope);
    }
    return out;
}
}
