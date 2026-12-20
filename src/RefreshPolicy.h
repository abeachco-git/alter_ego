#pragma once
#include "RefreshPrimitives.h"
#include <cstdint>
#include <chrono>
#include <optional>
#include <limits>
#include <string>
#include <set>
#include <vector>
#include <algorithm>
namespace AlterEgo::RefreshEngine {
// Ordinary wall-clock policy; specialized metadata/transport/reset backoffs
// retain their own owners and timing.
inline constexpr int64_t BrowseSeconds=1800, DefaultObjectiveSeconds=900;
inline constexpr int64_t CharacterSeconds=PropagationSeconds, LogoutGraceSeconds=PropagationSeconds, SkinOwnershipSeconds=900;
inline constexpr int64_t RosterSeconds=86400, SeasonSeconds=86400;
inline constexpr int64_t SpecializationDebounceSeconds=8;
// Live observation policy belongs to the same refresh decision engine as
// ArenaNet. These intervals are monotonic attempt pacing, not API clocks.
enum class LiveReadScope { ActiveBuild, ActiveEquipment, InactiveBuild, InactiveEquipment,
    Inventory, SharedInventory, Wallet, Bank, Materials, Vault, PetCollection, SecondaryCollections, Clears, Armory };
inline constexpr int64_t LiveConfigurationSeconds=5, LiveInventorySeconds=10,
    LiveStorageSeconds=15, LivePetCollectionSeconds=30;
inline constexpr auto LiveBusyRetry=std::chrono::seconds(1);
inline constexpr bool LiveBackgroundScope(LiveReadScope scope){
    return scope==LiveReadScope::ActiveBuild||scope==LiveReadScope::ActiveEquipment;
}
// Zero means acquisition on a demand edge or explicit request, never a loop.
inline constexpr int64_t LiveReadSeconds(LiveReadScope scope){
    switch(scope){
    case LiveReadScope::ActiveBuild:case LiveReadScope::ActiveEquipment:return LiveConfigurationSeconds;
    case LiveReadScope::Inventory:case LiveReadScope::SharedInventory:case LiveReadScope::Wallet:return LiveInventorySeconds;
    case LiveReadScope::Bank:case LiveReadScope::Materials:case LiveReadScope::Vault:case LiveReadScope::Clears:case LiveReadScope::Armory:return LiveStorageSeconds;
    case LiveReadScope::PetCollection:return LivePetCollectionSeconds;
    case LiveReadScope::InactiveBuild:case LiveReadScope::InactiveEquipment:case LiveReadScope::SecondaryCollections:return 0;
    }
    return 0;
}
// A receipt outlives the ordinary acquisition boundary by five seconds:
// one second of gameplay sampling jitter plus four seconds of worker/read/
// publication headroom. This is a hard age bound, not a pending-work lease.
// Inactive configuration bodies share the active watcher, but their separate
// demand generation still controls eligibility. Zero-cadence secondary
// collections have no current-receipt policy.
inline constexpr int64_t LiveObservationSeconds(LiveReadScope scope){
    const auto interval=scope==LiveReadScope::InactiveBuild||scope==LiveReadScope::InactiveEquipment
        ?LiveConfigurationSeconds:LiveReadSeconds(scope);
    return interval?interval+5:0;
}
inline bool LiveObservationFresh(LiveReadScope scope,std::chrono::steady_clock::time_point received,
    std::chrono::steady_clock::time_point now){
    return now>=received&&now-received<std::chrono::seconds(LiveObservationSeconds(scope));
}
// The canonical domain owner supplies current identity/capability eligibility,
// combined actual demand and a single claim across all consumers. Reset the
// attempt sample on context change; a remembered tab is not actual demand.
struct LiveReadDemand {
    bool eligible=false, demanded=false, manual=false, pending=false;
    bool newDemand=false, needsObservation=true;
};
inline bool LiveReadDue(LiveReadScope scope,const LiveReadDemand& d,
    std::optional<std::chrono::steady_clock::time_point> lastStart,
    std::chrono::steady_clock::time_point now){
    if(!d.eligible||d.pending||(!LiveBackgroundScope(scope)&&!d.demanded&&!d.manual))return false;
    if(d.manual)return true;
    if(d.newDemand&&d.needsObservation)return true;
    const auto interval=LiveReadSeconds(scope);
    if(!interval)return !lastStart&&d.needsObservation;
    if(!lastStart)return LiveBackgroundScope(scope)||d.needsObservation;
    return now>=*lastStart&&now-*lastStart>=std::chrono::seconds(interval);
}
// The host serializes one configuration job, but a narrow manual request
// must not consume the other domain's background admission interval.
struct ActiveConfigurationCadence {
    using Clock=std::chrono::steady_clock;
    std::optional<Clock::time_point> build,equipment,buildRetry,equipmentRetry;
    void Deferred(bool isBuild,Clock::time_point now){(isBuild?buildRetry:equipmentRetry)=now+LiveBusyRetry;}
    struct Due {bool build=false,equipment=false;};
    Due Claim(bool wantsBuild,bool wantsEquipment,bool manual,Clock::time_point now){
        const LiveReadDemand demand{true,false,manual,false,false,true};
        Due due{wantsBuild&&(buildRetry?now>=*buildRetry:LiveReadDue(LiveReadScope::ActiveBuild,demand,build,now)),
            wantsEquipment&&(equipmentRetry?now>=*equipmentRetry:LiveReadDue(LiveReadScope::ActiveEquipment,demand,equipment,now))};
        if(due.build){build=now;buildRetry.reset();}
        if(due.equipment){equipment=now;equipmentRetry.reset();}
        return due;
    }
};
// Callers qualify evidence for the operation (including session-qualified
// browsing). A remainder is demand, never eligibility or permission to act.
inline constexpr uint64_t ArenaNetApiRemainder(uint64_t required,uint64_t applicable,
    uint64_t reconciliation,bool liveEligible){
    return Outstanding(required,liveEligible?(applicable&~reconciliation):0,0);
}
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
struct BalanceDemand {
    std::set<uint32_t> currencies,materials;
};
enum class StorageUse { Inventory, Capacity, UsableStock, BrowseOwnership, BrowseBinding };
inline constexpr bool BrowsingStorage(StorageUse use){
    return use==StorageUse::BrowseOwnership||use==StorageUse::BrowseBinding;
}
inline constexpr StorageUse InventoryBrowseUse(bool bindingRequired){
    return bindingRequired?StorageUse::BrowseBinding:StorageUse::BrowseOwnership;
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
inline bool WalletDemand(const std::string& scope,bool includeWallet){
    return scope.empty()||scope=="Wallet"||(scope=="Items"&&includeWallet);
}
// Live storage follows actual consumer demand, not the broader opportunistic
// API batch. A character facet never requests account-wide storage.
inline bool LiveStorageDemand(const std::string& requested,const std::string& scope,bool characterRestricted){
    using namespace ScopeName;
    if(scope!=Bags&&scope!=Bank&&scope!=Shared&&scope!=Materials&&scope!=Armory)return false;
    if(scope==Materials&&requested==StatisticsDemand)return false;
    if(characterRestricted&&scope!=Bags)return false;
    return requested.empty()||requested=="Items"||requested==scope||requested==StatisticsDemand;
}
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
// A due seed can share dispatch with eligible cached peers only.
inline std::set<std::string> PlanAccountStorage(const std::vector<AccountStorageCandidate>& rows,int64_t){
    std::set<std::string> out;
    const bool triggered=std::any_of(rows.begin(),rows.end(),[](const auto& r){
        return SharedAccountStorage(r.scope)&&r.allowed&&r.seed&&r.eligibility.due;
    });
    if(!triggered)return out;
    for(const auto& r:rows){
        if(!SharedAccountStorage(r.scope)||!r.allowed||(!r.seed&&!r.previouslyRetrieved))continue;
        if(r.eligibility.due)out.insert(r.scope);
    }
    return out;
}
}
