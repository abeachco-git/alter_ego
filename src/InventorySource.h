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
    // When optional historical fields are materialized for browsing, retain
    // their unmodified publication for coverage and transaction consumers.
    std::shared_ptr<const ReadModel> operational{};
    // Derived only for browsing; never part of physical stock.
    std::map<NativeInventory::BagOwner,int64_t> displayEquipmentReferences{};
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
std::shared_ptr<const ReadModel> ReadDisplay(const std::string& selectedAccount={});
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
    if(!HasStorageConflict(v,s.account,s.scope,s.character,s.id))return false;
    const auto scope=v.scopes.find({s.account,s.scope,s.character});
    if(scope!=v.scopes.end()&&scope->second.liveConflict&&!scope->second.liveConflictScoped)return true;
    const auto rows=v.inventory.positionConflictRows.find({s.account,s.scope,s.character,s.id});
    return rows==v.inventory.positionConflictRows.end()||rows->second.count(s.position)!=0;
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
// Browsing can retain qualified last-session bag facts. Gameplay and
// transaction eligibility still use the explicitly current admission.
NativeInventory::LiveItemAdmission DisplayLiveItemAdmission(const ReadModel& v,const std::string& selectedAccount);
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
using LiveStockSelection=NativeInventory::LiveStockSelection;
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
    bool permitted,int64_t now,RefreshStatus::Phase phase,std::optional<int64_t> coverage={});
void PollVisibleDemand(const std::string& selectedAccount,const std::string& requested,bool includeWallet,bool includeGuild,
    const std::string& liveScope={},const NativeInventory::CharacterFilter& liveCharacters={},
    const RefreshEngine::BalanceDemand& balances={},RefreshEngine::StorageUse use=RefreshEngine::StorageUse::Inventory);
// The same automatic coverage gate used at planning, worker admission and
// dispatch. It describes retrieval activity, not displayed provenance.
std::optional<int64_t> AutomaticCoverage(const ReadModel& view,const std::string& account,const std::string& scope,
    const std::string& character,RefreshEngine::StorageUse use,const RefreshEngine::BalanceDemand& balances={});
// Actual visible frame: independently schedule Live work, without API dispatch.
void PollVisibleLiveDemand(const std::string& selectedAccount,const std::string& requested);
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
