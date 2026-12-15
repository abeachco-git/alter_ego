#pragma once
#include "NativeInventoryStore.h"
#include "LiveStoragePolicy.h"
#include "InventoryGroupCore.h"
#include "RefreshStatusCore.h"
#include "RefreshEngine.h"
#include <chrono>
#include <memory>
#include <optional>
#include <tuple>

namespace AlterEgo::NativeAccounts::InventorySource {
// Read-only portion of the account owner's existing publication. No second
// inventory cache, credential store, or refresh admission is created.
struct Account {std::string id,name,label;std::set<std::string> permissions;};
using ScopeKey=std::tuple<std::string,std::string,std::string>;
using BrokerKey=std::pair<uint64_t,ScopeKey>;
struct ReadModel {
    std::vector<Account> accounts;NativeInventory::Projection inventory;
    uint64_t credentialEpoch=1;
    std::set<std::string> blockedCredentials;
    std::map<std::string,CharacterIdentity::Bindings> bindings;
    std::map<uint32_t,std::vector<size_t>> index;
    std::map<ScopeKey,NativeInventory::ScopeState> scopes;
    // Matching process-local receipt metadata, copied at the same immutable
    // publication boundary as the committed rows. Never persisted.
    NativeInventory::LiveStorage::PublishedReceipts liveStorageReceipts{};
    LiveDemand::Receipt liveWalletReceipt{};
};
struct Progress {
    std::map<ScopeKey,NativeInventory::ScopeState> scopes;
    std::string current;
    unsigned processed=0;
    std::optional<ScopeKey> active,pending;
    RefreshStatus::WorkPhases<BrokerKey> sharedWork;
    bool busy=false;
};
std::shared_ptr<const ReadModel> Read();
Progress ReadProgress(uint64_t epoch);
bool Busy();
inline bool HasStorageConflict(const ReadModel& v,const std::string& account,const std::string& scope,
    const std::string& character,uint32_t id){
    if(scope=="Materials"&&character.empty())return v.inventory.materialConflicts.count({account,id})!=0;
    const auto it=v.scopes.find({account,scope,character});
    return (it!=v.scopes.end()&&it->second.liveConflict&&!it->second.liveConflictScoped)||
        v.inventory.positionConflicts.count({account,scope,character,id})!=0;
}
inline bool HasStorageConflict(const ReadModel& v,const NativeInventory::Slot& s){
    return HasStorageConflict(v,s.account,s.scope,s.character,s.id);
}
inline bool ScopePermitted(const Account& a,const std::string& scope){
    return RefreshEngine::InventoryPermitted(a.permissions,scope);
}
inline bool StoredScopeReady(const ReadModel& v,const std::string& account,const std::string& scope,const std::string& character){
    const auto it=v.scopes.find({account,scope,character});
    if(v.inventory.privateReadFailed||v.blockedCredentials.count(account)||
        it==v.scopes.end()||(it->second.liveConflict&&!it->second.liveConflictScoped)||it->second.status!="Ready")return false;
    // Retained rows and scope clocks survive a credential change. Current
    // access must still authorize every verified stock consumer.
    const auto a=std::find_if(v.accounts.begin(),v.accounts.end(),[&](const auto& row){return row.id==account;});
    return a!=v.accounts.end()&&ScopePermitted(*a,scope);
}
// Stock eligibility intentionally excludes failed observations; it is not
// the same as retained-data freshness or presence.
bool IsStoredScopeUsable(const ReadModel& v,const std::string& account,const std::string& scope,
    const std::string& character={},std::optional<int64_t> observed={});
bool IsFresh(const ReadModel& v,const NativeInventory::Row& row);
// Current receipt selection for the same immutable publication. No
// per-item runtime calls are required while building the search projection.
NativeInventory::LiveItemAdmission CurrentLiveItemAdmission(const ReadModel& v,const std::string& selectedAccount);
// Exact current receipt and newer than API; display only, never stock.
std::vector<NativeInventory::Slot> CurrentLiveItemLocations(const ReadModel& v,uint32_t id,const std::string& selectedAccount);
// Exact known currency evidence: fresh qualified Live row or API coverage.
// An omitted or expired Live balance cannot borrow API completeness.
std::optional<int64_t> CurrentLiveWalletStamp(const ReadModel& v,const std::string& account);
bool IsWalletFresh(const ReadModel& v,const NativeInventory::WalletRow& row);
std::optional<int64_t> WalletBalance(const ReadModel& v,const std::string& account,uint32_t currency);
const char* RetainedWarning(const ReadModel& v,const std::string& account,const std::string& scope,
    const std::string& character={},std::optional<int64_t> observed={},uint32_t item=0);
const char* RetainedWarning(const NativeInventory::GuildRow& g);
// One evaluation owns a current receipt selection from its immutable source.
// A complete position extent may supersede API quantity, not grant binding.
struct LiveStockSelection {
    NativeInventory::LiveItemAdmission admission;
    std::set<std::pair<std::string,std::string>> fullScopes; // positional only
    std::set<std::pair<std::string,std::string>> quantityScopes;
    // References belong to the same immutable publication. A duplicate
    // material ID invalidates only the Live quantity; it cannot supersede
    // independently qualified API evidence.
    std::map<uint32_t,const NativeInventory::LiveItemEvidence*> materials;
    std::map<std::tuple<std::string,std::string,std::string>,const NativeInventory::LiveItemEvidence*> positions;
    bool Agrees(const NativeInventory::Slot& slot)const{
        const auto it=positions.find({slot.scope,slot.character,slot.position});
        return slot.account==admission.account&&slot.count>0&&it!=positions.end()&&it->second&&
            it->second->slot.id==slot.id&&it->second->slot.count==slot.count;
    }
    std::optional<NativeInventory::Slot> BindingFor(const NativeInventory::Slot& slot)const{
        if(auto equipment=admission.EquipmentBindingFor(slot))return equipment;
        const auto it=positions.find({slot.scope,slot.character,slot.position});
        return slot.account==admission.account&&it!=positions.end()&&it->second?
            NativeInventory::BindingOverride(slot,it->second->slot):std::nullopt;
    }
    bool Replaces(const std::string& scope,const std::string& character)const{
        return fullScopes.count({scope,character})!=0;
    }
    bool CompleteQuantities(const std::string& scope,const std::string& character)const{
        return quantityScopes.count({scope,character})!=0;
    }
    bool Supersedes(const NativeInventory::Slot& slot)const{
        if(admission.account.empty()||slot.account!=admission.account||NativeInventory::InstalledObservation(slot))return false;
        if(slot.scope=="Materials"&&slot.character.empty())return Material(slot.id)!=nullptr;
        const auto it=positions.find({slot.scope,slot.character,slot.position});
        if(it!=positions.end()&&it->second){
            const auto& current=it->second->slot;
            if(!current.id)return true; // explicit empty, even in a partial reply
            // An unknown quantity is not an observed zero. Retain the
            // independently retrieved quantity of a matching occupant.
            if(current.id==slot.id&&!NativeInventory::LiveQuantityKnown(current))return false;
        }
        return Replaces(slot.scope,slot.character)&&!Agrees(slot);
    }
    const NativeInventory::LiveItemEvidence* Material(uint32_t id)const{
        const auto it=materials.find(id);return it==materials.end()?nullptr:it->second;
    }
};
struct StockAssessment {int64_t count=0;bool complete=false;};
LiveStockSelection CurrentLiveStockSelection(const ReadModel& v,const std::string& account);
StockAssessment AssessLooseStock(const ReadModel& v,uint32_t id,const std::string& account,
    const std::string& character={},int64_t stat=-1,const LiveStockSelection* current=nullptr,bool checkCoverage=true);
int64_t LooseCount(const ReadModel& v,uint32_t id,const std::string& account,const std::string& character={},int64_t stat=-1);
bool IsGuildFresh(const NativeInventory::GuildRow& g);
RefreshStatus::Scope InspectScope(const std::string& account,const std::string& scope,
    const std::string& character,const NativeInventory::ScopeState* state,bool permitted,int64_t now,
    RefreshStatus::Phase phase=RefreshStatus::Phase::Idle);
// Retained evidence comes from the same immutable publication as the rows.
// A newer terminal progress observation can update activity only.
RefreshStatus::Scope InspectPublishedScope(const std::string& account,const std::string& scope,
    const std::string& character,const NativeInventory::ScopeState* stored,const NativeInventory::ScopeState* live,
    bool permitted,int64_t now,RefreshStatus::Phase phase);
void PollVisibleDemand(const std::string& selectedAccount,const std::string& requested,bool includeWallet,bool includeGuild,
    const std::string& liveScope={},const NativeInventory::CharacterFilter& liveCharacters={});
// Observe the actual visible frame without dispatching API or Live work.
void ObserveVisibleLiveDemand(const std::string& selectedAccount,const std::string& requested);
void RequestManualRefresh(const std::vector<Account>& accounts,uint64_t epoch,const std::string& scope,
    const NativeInventory::CharacterFilter& characters,bool includeWallet,bool includeGuild,RefreshStatus::Receipt receipt={});
inline int64_t Now(){return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();}
inline std::string Display(const Account& a){return a.label.empty()?a.name:a.label;}
inline std::vector<Account> SelectedAccounts(const ReadModel& v,const std::string& account){
    std::vector<Account> out;
    for(const auto& a:v.accounts)if(account.empty()||v.accounts.size()==1||a.id==account)out.push_back(a);
    return out;
}
}
