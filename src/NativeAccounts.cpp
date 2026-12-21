#include "CharacterIdentityStore.h"
#include "CharacterIdentityCache.h"
#include "PrivateObservations.h"
#include "PrivateAccountAcquisition.h"
#include "CharacterBatchCore.h"
#include "NativeAccounts.h"
#include "AccountSettings.h"
#include "CharacterPreferenceStore.h"
#include "CharacterOrderStore.h"
#include "PetOwnership.h"
#include "LivePetPolicy.h"
#include "OwnedSkins.h"
#include <unordered_set>
#include "PublicCatalog.h"
#include "InventorySource.h"
#include "InventoryPublicationCore.h"
#include "StartupPersonalCore.h"
#include "UntrustedInput.h"
#include "AccountCommitGate.h"
#include "NativeInventoryStore.h"
#include "PublicCurrencyOwner.h"
#include "LiveRuntime.h"
#include "LiveWalletPolicy.h"
#include "LiveStorageStore.h"
#include "LiveMaterialsStore.h"
#include "LiveArmoryStore.h"
#include "LiveArmoryPublication.h"
#include "InventoryGroupCore.h"
#include "InventoryPhysicalCore.h"
#include "InventorySearchCore.h"
#include "CharacterOrderCore.h"
#include "ArenaNetTransport.h"
#include "AccountTransportCore.h"
#include "BackgroundWorkers.h"
#include "AddonShared.h"
#include "UIControls.h"
#include "CatalogPresentation.h"
#include "GW2API.h"
#include "AutoRefreshPolicy.h"
#include "CharacterActivity.h"
#include "RefreshUI.h"
#include "Commerce.h"
#include "CommercePriceCore.h"
#include "RefreshProgress.h"
#include "ChatLink.h"
#include <windows.h>
#include "NativeAccountCredentials.h"
#include <atomic>
#include <array>
#include <chrono>
#include <memory>
#include <mutex>
#include <map>
#include <sstream>
#include <utility>

namespace AlterEgo::NativeAccounts {
namespace {
using CredentialStore::ReadKey;
using CredentialStore::Key;
using CredentialStore::DeleteKey;
using CredentialStore::SaveKey;
using namespace NativeInventory;
using RefreshEngine::StorageUse;
using InventorySource::Account;
using InventorySource::ReadModel;
using InventorySource::Now;
using InventorySource::ScopePermitted;
using InventorySource::Display;
using InventorySource::SelectedAccounts;
using InventorySource::CurrentPublishedIdentity;
struct View : ReadModel {
    std::map<CharacterIdentity::Ref,std::set<std::string>> aliases;
    struct IdentitySummary {CharacterIdentity::Evidence evidence;std::string name;bool present;};
    std::map<CharacterIdentity::Ref,IdentitySummary> identityRecords;
};
std::atomic<uint64_t> inventoryGeneration{0};
std::string root;
std::mutex viewMutex,publishMutex,credentialMutex;
std::vector<CharacterIdentity::RenameNotice> renameNotices; // viewMutex; consumed outside locks on render thread
std::atomic<bool> renameNoticesPending{false}; // written only under viewMutex
std::atomic<uint64_t> registryGeneration{1};
std::atomic<bool> registryReady{false};
AccountScope::EffectiveSelection effectiveSelection; // viewMutex
PrivateAccountAcquisition::Admission privateAccountAdmission;
std::shared_ptr<const View> view=std::make_shared<View>();
std::shared_ptr<const CharacterLoadout::Projection> loadoutPreferences=std::make_shared<CharacterLoadout::Projection>();
std::shared_ptr<const PetOwnership::Projection> petOwnership=std::make_shared<PetOwnership::Projection>();
std::atomic<uint64_t> loadoutPreferenceRevision{0};
std::shared_ptr<const CharacterOrder::OrderProjection> customOrder=std::make_shared<CharacterOrder::OrderProjection>();
std::atomic<uint64_t> customOrderRevision{0};
std::atomic<bool> busy{false}; // API/account operations only
LiveDemand::Flight liveWalletFlight,liveStorageFlight,livePetsFlight,liveCurrencyMetadataFlight;
std::atomic<bool> metadataPublicationPending{false};
std::mutex liveWalletMutex;
LiveWallet::Cadence liveWalletCadence; // no balances; independent managed acquisition
std::mutex liveStorageMutex;
LiveStorage::Cadences liveStorageCadences; // no items; independent managed acquisition
std::mutex livePetsMutex;
PetOwnership::LiveEvidence::Cadence livePetsCadence;
PetOwnership::LiveEvidence::Roster livePetRows;
// Render-owner only; idle frames never take the cadence mutexes.
bool liveDemandSeen=false,liveDemandPrevious=false;
std::mutex physicalMutex,rosterMutex;
struct PhysicalEntry {uint64_t epoch=0;PhysicalEquipmentResult value;std::chrono::steady_clock::time_point finished{};CharacterIdentity::Binding binding;};
std::map<std::pair<std::string,std::string>,PhysicalEntry> physicalCache,bagCache;
// Identity mutations, admission checks and view publication use credentialMutex.
// Never hold it across HTTP or broker acquisition.
std::map<std::string,CharacterIdentity::State> identityStates;
std::set<std::string> identityRosterBlocked,credentialBlocked;
std::map<std::string,CharacterIdentity::RosterEvidence> verifiedRosters;
struct IdentityProof {CharacterIdentity::Binding binding;uint64_t generation=0;std::chrono::steady_clock::time_point retrieved;};
std::map<std::pair<std::string,std::string>,IdentityProof> identityProofs;
struct AbsenceConfirmation {std::set<CharacterIdentity::Id> pending;std::chrono::steady_clock::time_point since;};
std::map<std::string,AbsenceConfirmation> identityConfirmation;
std::map<std::string,std::chrono::steady_clock::time_point> identityRecoveryAttempts;
std::string message;
RefreshUI::State messageState=RefreshUI::State::Ready;
using ScopeKey=std::tuple<std::string,std::string,std::string>;
// Session-only progress overlay; no database reads or inventory index rebuilds on render.
std::map<ScopeKey,ScopeState> liveScopes;
unsigned processedScopes=0;
std::string activeScope;
std::optional<ScopeKey> activeScopeKey,pendingScopeKey;
uint64_t progressEpoch=0;
// Separate observation lock, never held across broker admission, transport,
// database work or credential gates. Both endpoint consumers report here.
using BrokerKey=std::pair<uint64_t,ScopeKey>;
std::mutex brokerStatusMutex;
RefreshStatus::WorkPhases<BrokerKey> brokerPhases;
class BrokerWork {
    BrokerKey key;
    RefreshStatus::Phase phase=RefreshStatus::Phase::Queued;
public:
    BrokerWork(uint64_t epoch,ScopeKey scope):key{epoch,std::move(scope)}{
        std::lock_guard<std::mutex> lock(brokerStatusMutex);brokerPhases.Queue(key);
    }
    BrokerWork(const BrokerWork&)=delete;
    BrokerWork& operator=(const BrokerWork&)=delete;
    void Start(){
        std::lock_guard<std::mutex> lock(brokerStatusMutex);brokerPhases.Start(key);phase=RefreshStatus::Phase::Working;
    }
    ~BrokerWork(){std::lock_guard<std::mutex> lock(brokerStatusMutex);brokerPhases.Finish(key,phase);}
};
void BeginScope(const ScopeState& state,const std::string& label){
    std::lock_guard<std::mutex> lock(viewMutex);
    auto current=state;current.status="Refreshing";
    auto prior=view->scopes.find({state.account,state.scope,state.character});
    if(prior!=view->scopes.end())current.success=prior->second.success;
    liveScopes[{state.account,state.scope,state.character}]=std::move(current);
    activeScope=label;activeScopeKey=ScopeKey{state.account,state.scope,state.character};
    if(pendingScopeKey==activeScopeKey)pendingScopeKey.reset();
}
void EndScope(ScopeState state,bool deferred=false){
    std::lock_guard<std::mutex> lock(viewMutex);
    auto key=ScopeKey{state.account,state.scope,state.character};
    // Shared endpoint owners already published the authoritative outcome.
    // Do not let a delayed inventory consumer overlay a newer owner result.
    if(deferred||state.scope=="Equipment"||state.scope=="Bags"||state.scope=="Roster"){
        liveScopes.erase(key);++processedScopes;activeScope.clear();activeScopeKey.reset();return;
    }
    auto prior=liveScopes.find(key);
    if(state.status!="Ready"&&prior!=liveScopes.end())state.success=prior->second.success;
    liveScopes[key]=std::move(state);++processedScopes;activeScope.clear();activeScopeKey.reset();
}
void SetActiveScope(const std::string& label,std::optional<ScopeKey> key={}){
    std::lock_guard<std::mutex> lock(viewMutex);activeScope=label;activeScopeKey=std::move(key);
    if(pendingScopeKey==activeScopeKey)pendingScopeKey.reset();
}
void ClearProgress(){
    std::lock_guard<std::mutex> lock(viewMutex);liveScopes.clear();processedScopes=0;activeScope.clear();activeScopeKey.reset();pendingScopeKey.reset();progressEpoch=0;
}
const std::vector<std::string> recommended={"account","characters","inventories","builds","progression","unlocks","wallet","guilds","tradingpost"};
bool ValidGuid(const std::string& s){
    if(s.size()!=36)return false;
    for(size_t i=0;i<s.size();++i)if(i==8||i==13||i==18||i==23){if(s[i]!='-')return false;}
    else if(!std::isxdigit(static_cast<unsigned char>(s[i])))return false;
    return true;
}
struct Secret {
    std::string value;
    explicit Secret(std::string v):value(std::move(v)){}
    ~Secret(){if(!value.empty())SecureZeroMemory(&value[0],value.size());}
    Secret(const Secret&)=delete;Secret& operator=(const Secret&)=delete;
};
std::filesystem::path AccountPath(){return Storage::Paths(root).Accounts();}
std::shared_ptr<const CharacterLoadout::Projection> PreferenceSnapshot(){
    std::lock_guard<std::mutex> lock(viewMutex);return loadoutPreferences;
}
void PublishPreferences(std::shared_ptr<const CharacterLoadout::Projection> next){
    std::lock_guard<std::mutex> lock(viewMutex);loadoutPreferences=std::move(next);++loadoutPreferenceRevision;
}
// Caller holds the credential gate; no transport or callbacks. Only
// evidence-qualified pending records are eligible for automatic adoption.
std::shared_ptr<const CharacterOrder::OrderProjection> OrderSnapshot(){
    std::lock_guard<std::mutex> lock(viewMutex);return customOrder;
}
void PublishOrder(std::shared_ptr<const CharacterOrder::OrderProjection> next){
    std::lock_guard<std::mutex> lock(viewMutex);customOrder=std::move(next);++customOrderRevision;
}
std::shared_ptr<const PetOwnership::Projection> PetSnapshot(){
    std::lock_guard<std::mutex> lock(viewMutex);return petOwnership;
}
void PublishPets(std::shared_ptr<const PetOwnership::Projection> next){
    std::lock_guard<std::mutex> lock(viewMutex);petOwnership=std::move(next);
}
void RefreshCharacterPreferences(){
    if(!std::filesystem::exists(AccountPath()))return;
    auto next=CharacterIdentity::EditRegistryProjection(AccountPath(),Database::Connection::OpenMode::Existing,
        [&](Database::Connection& db){
            for(const auto& [account,state]:identityStates)
                if(!identityRosterBlocked.count(account)){CharacterLoadout::AdoptPortable(db,state);CharacterOrder::AdoptRanks(db,state);PetOwnership::AdoptPortable(db,state);}
            return true;
        },[](Database::Connection& db){
            return std::make_tuple(std::make_shared<CharacterLoadout::Projection>(CharacterLoadout::ReadProjection(db)),
                std::make_shared<CharacterOrder::OrderProjection>(CharacterOrder::ReadOrder(db)),
                std::make_shared<PetOwnership::Projection>(PetOwnership::Read(db)));
        });
    if(next){PublishPreferences(std::move(std::get<0>(*next)));PublishOrder(std::move(std::get<1>(*next)));PublishPets(std::move(std::get<2>(*next)));}
}
// Credential gate is already held. Bootstrap only once, using exact GUID
// and independently verified cached core data. Never replay old cache
// evidence over an initialized durable registry.
CharacterIdentity::State BootstrapIdentity(const std::string& account){
    auto state=CharacterIdentity::WithRegistry(AccountPath(),Database::Connection::OpenMode::Existing,
        [&](Database::Connection& db){return CharacterIdentity::Read(db,account);});
    if(state.initialized)return state;
    // Release the registry command before reading the private cache.
    const auto historical=CharacterIdentity::ReadHistoricalCore(root,account);
    if(historical.names.empty())return state;
    return CharacterIdentity::WithRegistry(AccountPath(),Database::Connection::OpenMode::Existing,[&](Database::Connection& db){
        const auto current=CharacterIdentity::Read(db,account);
        if(current.initialized)return current;
        const auto plan=CharacterIdentity::Commit(db,account,current.revision,historical.names,historical.observations);
        if(!plan||!*plan)throw std::runtime_error("Could not preserve historical character identity");
        return plan->next;
    });
}
std::optional<CharacterIdentity::RosterEvidence> VerifiedRegistryRoster(const std::string& account){
    return CharacterIdentity::WithRegistry(AccountPath(),Database::Connection::OpenMode::Existing,
        [&](Database::Connection& db){return CharacterIdentity::ReadVerifiedRoster(db,account);});
}
// Caller holds credentialMutex. Cache adoption is independently replayable.
using InventorySource::FilterIdentityView;
void InvalidateIdentityProjection(const std::string& account,const std::set<std::string>& affected,bool all=false,bool rosterChanged=false){
    GW2API::DiscardIdentityCache(account,affected,all);
    for(auto it=identityProofs.begin();it!=identityProofs.end();){
        if(it->first.first==account&&(all||affected.count(it->first.second)))it=identityProofs.erase(it);
        else ++it;
    }
    // Keep the outgoing publication alive until the reader mutex is released.
    std::shared_ptr<const View> retired;
    std::lock_guard<std::mutex> lock(viewMutex);
    // Fail closed even if the subsequent disk reread fails.
    if(all||!affected.empty()||rosterChanged){
        // Preserve the generation signal and live-scope cleanup even when
        // the affected evidence was already absent from the published view.
        auto next=InventorySource::PrepareIdentityInvalidation(*view,account,affected,all);
        if(next)retired=std::exchange(view,std::move(next));
        ++inventoryGeneration;
    }
    for(auto it=liveScopes.begin();it!=liveScopes.end();){
        if(std::get<0>(it->first)==account&&!std::get<2>(it->first).empty()&&
           (all||affected.count(std::get<2>(it->first))))it=liveScopes.erase(it);
        else ++it;
    }
}
bool AdoptIdentity(const CharacterIdentity::State& state,
    const std::optional<CharacterIdentity::RosterEvidence>& roster=std::nullopt){
    const auto account=state.account;
    identityRosterBlocked.insert(account);
    const auto previousProof=verifiedRosters.find(account);
    const bool rosterChanged=previousProof==verifiedRosters.end()?roster.has_value():
        !roster||previousProof->second.names!=roster->names||previousProof->second.success!=roster->success;
    verifiedRosters.erase(account);
    try{
        const auto affected=CharacterIdentity::AdoptCache(root,state,roster);
        if(!affected)throw std::runtime_error("Character identity cache recovery failed");
        InvalidateIdentityProjection(account,*affected,false,rosterChanged);
        {
            std::lock_guard<std::mutex> lock(CharacterActivity::Mutex());
            CharacterActivity::State().FenceBindings(account,CharacterIdentity::CurrentBindings(state));
            CharacterActivity::State().AdoptPortableHistory(state);
        }
        // A successful cache adoption, not a raw roster change, authorizes
        // a single live rename notification. Startup has no previous state.
        const auto previous=identityStates.find(account);
        if(previous!=identityStates.end()&&registryReady.load()){
            const auto changes=CharacterIdentity::VerifiedRenames(previous->second,state);
            std::lock_guard<std::mutex> lock(viewMutex);
            for(const auto& change:changes){
                const auto queued=std::find_if(renameNotices.begin(),renameNotices.end(),[&](const auto& n){return n.ref==change.ref;});
                if(queued!=renameNotices.end())queued->after=change.after;
                else if(renameNotices.size()<CharacterIdentity::MaxRoster)renameNotices.push_back(change);
            }
            if(!renameNotices.empty())renameNoticesPending.store(true,std::memory_order_release);
        }
        identityStates[account]=state;
        if(roster)verifiedRosters[account]=*roster;
        identityRosterBlocked.erase(account);
        // Preferences never make authenticated cache adoption fail.
        try{
            const auto pending=PreferenceSnapshot();
            const auto order=OrderSnapshot();
            if(std::any_of(pending->pending.begin(),pending->pending.end(),[&](const auto& p){return p.account==account&&p.HasEvidence();})||
               std::any_of(order->pending.begin(),order->pending.end(),[&](const auto& p){return p.account==account;}))
                RefreshCharacterPreferences();
        }catch(...){}
        return true;
    }catch(...){
        InvalidateIdentityProjection(account,{},true);
        return false;
    }
}
std::vector<Account> Accounts(std::set<std::string>* pending=nullptr){
    std::vector<Account> out;const auto p=AccountPath();if(!std::filesystem::exists(p))return out;
    return CharacterIdentity::WithRegistry(p,Database::Connection::OpenMode::Existing,[&](Database::Connection& db){
        Database::Transaction tx(db,Database::Transaction::Mode::Read);
        if(pending)*pending=CharacterIdentity::PendingCredentialLinks(db);
        auto q=db.Prepare("SELECT id,name,label,permissions FROM accounts ORDER BY name");
        while(q.Step()){
            Account a;a.id=q.Text(0);a.name=q.Text(1);a.label=q.Text(2);
            if(!ValidGuid(a.id)||a.name.empty())throw std::runtime_error("Invalid account registry");
            a.permissions=Json::parse(q.Text(3)).get<std::set<std::string>>();out.push_back(std::move(a));
        }
        tx.Commit();return out;
    });
}
struct PublicationCandidate {
    std::shared_ptr<View> next;
    bool usable=false;
};
// All callers hold the credential gate and publication serializer. Registry
// proof and credential availability are prepared once for the staged startup.
PublicationCandidate PreparePublication(){
    auto next=std::make_shared<View>();next->credentialEpoch=registryGeneration.load();next->blockedCredentials=credentialBlocked;
    try{
        std::set<std::string> pending;
        next->accounts=Accounts(&pending);
        next->blockedCredentials.insert(pending.begin(),pending.end());
    }
    catch(...){
        // No registry proof: do not expose the old account/credential view.
        std::shared_ptr<const View> retired;
        {
            std::lock_guard<std::mutex> lock(viewMutex);
            retired=std::exchange(view,std::move(next));++inventoryGeneration;registryReady=false;AutoRefreshPolicy::SetAccountAvailable(false);
        }
        throw;
    }
    // Registry entries are previously validated links. Check actual local key
    // availability outside registry transactions; blocked links do not qualify.
    bool usable=false;
    for(const auto& a:next->accounts){
        if(next->blockedCredentials.count(a.id)||!a.permissions.count("account"))continue;
        Secret key(Key(a.id));if(!key.value.empty()){usable=true;break;}
    }
    for(const auto& [account,state]:identityStates)
        if(!identityRosterBlocked.count(account)&&!next->blockedCredentials.count(account)){
            next->bindings.emplace(account,CharacterIdentity::CurrentBindings(state));
            for(const auto& [id,r]:state.records){
                const CharacterIdentity::Ref ref{account,id};
                next->identityRecords.emplace(ref,View::IdentitySummary{r.evidence,r.name,r.present});
                if(state.Current(r.name)==&r){
                    auto names=r.names;names.insert(r.name);next->aliases.emplace(ref,std::move(names));
                }
            }
        }
    return {std::move(next),usable};
}
void QualifyRosters(View& next){
    // Raw names (including unresolved names) remain available to
    // Fast Load only when the authoritative registry proof matches.
    auto& rosters=next.inventory.rosters;
    for(auto it=rosters.begin();it!=rosters.end();){
        const auto proof=verifiedRosters.find(it->first);
        const auto stamp=next.inventory.rosterStamps.find(it->first);
        if(next.blockedCredentials.count(it->first)||identityRosterBlocked.count(it->first)||
            proof==verifiedRosters.end()||stamp==next.inventory.rosterStamps.end()||
            !CharacterIdentity::RosterMatches(proof->second,it->second,stamp->second)){
            next.inventory.rosterStamps.erase(it->first);it=rosters.erase(it);
        }else ++it;
    }
}
void CommitPublication(PublicationCandidate& candidate,Projection inventory,const std::string& msg,
                       bool replaceMessage,RefreshUI::State state){
    auto& next=candidate.next;
    next->inventory=std::move(inventory);
    QualifyRosters(*next);
    FilterIdentityView(*next);
    std::shared_ptr<const View> previous;
    {std::lock_guard<std::mutex> lock(viewMutex);previous=view;}
    if(previous)InventorySource::RetainStorageDetails(*next,*previous);
    // The account worker and credential/publication gates serialize row
    // commits. Pair receipt metadata with this generation before exchange.
    // Renderers of the preceding generation keep its own still-fresh receipt.
    {std::lock_guard<std::mutex> lock(liveStorageMutex);next->liveStorageReceipts=liveStorageCadences.Receipts();}
    {std::lock_guard<std::mutex> lock(liveWalletMutex);next->liveWalletReceipt=liveWalletCadence.PublishedReceipt();}
    std::shared_ptr<const View> retired;
    {
        std::lock_guard<std::mutex> lock(viewMutex);
        if(replaceMessage){message=msg;messageState=state;}
        retired=std::exchange(view,std::move(next));++inventoryGeneration;registryReady=true;AutoRefreshPolicy::SetAccountAvailable(candidate.usable);
    }
}
void FailPublication(PublicationCandidate& candidate){
    auto& next=candidate.next;const bool usable=candidate.usable;
    // A successful link/unlink changes the credential epoch even if the
    // private owner is unreadable. Never retain the old accounts in that
    // case. Keep the verified registry available for manual repair.
    if(!next)return;
    // The credential gate and publication serializer exclude other writers.
    // Capture the current source briefly; copy/clear large projections outside
    // the reader mutex. Keep the exact source/epoch qualification at commit.
    std::shared_ptr<const View> before;
    bool replaceRegistry=false;
    {
        std::lock_guard<std::mutex> lock(viewMutex);
        before=view;
        replaceRegistry=view->credentialEpoch!=next->credentialEpoch||!registryReady;
    }
    if(replaceRegistry){
        next->bindings.clear();next->aliases.clear();next->identityRecords.clear();
        next->inventory=Projection{};next->inventory.privateReadFailed=true;
    }else{
        next=InventorySource::PrepareRetainedFailure(*before);
    }
    {
        std::lock_guard<std::mutex> lock(viewMutex);
        if(!InventorySource::CommitRetainedFailure(view,before,next,registryGeneration.load()))return;
        ++inventoryGeneration;
        if(replaceRegistry)registryReady=true;
        AutoRefreshPolicy::SetAccountAvailable(usable);
    }
}
void Publish(const std::string& msg,bool replaceMessage=true,RefreshUI::State state=RefreshUI::State::Ready){
    std::lock_guard<std::mutex> serial(publishMutex);
    auto candidate=PreparePublication();
    try{
        ReadForPublication(root,[&](Projection inventory){
            CommitPublication(candidate,std::move(inventory),msg,replaceMessage,state);
        });
    }catch(...){FailPublication(candidate);throw;}
}
// Never visible to the normal Inventory/Shopping or identity admission APIs.
// The same private projection is moved into the normal join after AE1N opens.
std::optional<PublicationCandidate> startupPublication;
bool startupIdentityPrepared=false;
std::shared_ptr<const View> Snapshot(){
    std::lock_guard<std::mutex> lock(viewMutex);
    // A registry mutation can complete before its replacement projection.
    // No caller may treat the outgoing generation as current during that gap.
    return InventorySource::QualifiedSnapshot(view,registryGeneration.load());
}
void Message(const std::string& msg,RefreshUI::State state=RefreshUI::State::Error){std::lock_guard<std::mutex> lock(viewMutex);message=msg;messageState=state;}
std::string Status(){std::lock_guard<std::mutex> lock(viewMutex);return message;}
template<class Job> bool Launch(Job job,std::optional<ScopeKey> pending={},uint64_t epoch=0,RefreshStatus::Receipt receipt={},bool quiet=false){
    if(busy.exchange(true)){RefreshStatus::Finish(receipt,false);return false;}
    if(!quiet){
        ClearProgress();
        {std::lock_guard<std::mutex> lock(viewMutex);pendingScopeKey=std::move(pending);progressEpoch=epoch;}
        Message("Working...",RefreshUI::State::Working);
    }
    return Background::Workers().Launch([job=std::move(job),receipt,quiet]{
        try{job();}catch(const Background::Cancelled&){if(!quiet)Message("Operation cancelled.");}catch(...){if(!quiet)Message("Operation failed; previous verified data retained.");}
        if(receipt&&receipt->load()==RefreshStatus::Completion::Pending)RefreshStatus::Finish(receipt,false);
        if(!quiet)ClearProgress();
        busy=false;
    },[receipt,quiet]{RefreshStatus::Finish(receipt,false);if(!quiet){Message("Operation cancelled.");ClearProgress();}busy=false;});
}
// Same managed worker registry and cancellation lifecycle as API jobs,
// but no API busy/progress/receipt ownership. Reserve before launching
// so repeated render frames cannot enqueue duplicate local jobs.
template<class Job> bool LaunchLive(LiveDemand::Flight& flight,Job job,GWL_Context context={},uint64_t capabilities=0){
    if(!flight.Claim(context,capabilities))return false;
    auto* lane=&flight;
    return Background::Workers().Launch([lane,job=std::move(job)]{
        job();lane->Release();
    },[lane]{lane->Release();});
}
using AccountTransport::DeferredRequest;
using AccountTransport::Error;
Json Fetch(const std::string& path,const std::string& key){
    Background::Checkpoint();
    auto r=ArenaNet::Get(path,key);
    if(!r.Neutral())Background::Checkpoint();
    return AccountTransport::Decode(r);
}
std::string Encode(const std::string& s){
    constexpr char hex[]="0123456789ABCDEF";std::string out;
    for(unsigned char c:s){if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.')out+=static_cast<char>(c);
        else{out+='%';out+=hex[c>>4];out+=hex[c&15];}}
    return out;
}
struct RosterResult {
    bool deferred=false;
    ScopeState state;
    std::set<std::string> names;
    bool accepted=false;
    bool full=false;
};
struct RosterEntry {
    uint64_t epoch=0;
    RosterResult result;
    std::chrono::steady_clock::time_point finished{};
};
std::map<std::string,RosterEntry> rosterCache;
// One owner for endpoint, durable roster, pruning and status.
RosterResult FetchRoster(const LinkedAccount& a,bool verifyAll=false,bool recovery=false){
    using Clock=std::chrono::steady_clock;
    const auto queued=Clock::now();
    RosterResult result;result.state={a.id,"Roster",{},"Roster retrieval failed",0,0};
    BrokerWork observed(a.generation,ScopeKey{a.id,"Roster",{}});
    std::unique_lock<std::mutex> lock(rosterMutex,std::defer_lock);
    while(!lock.try_lock()){
        if(Background::Workers().Stopping()||!Current(a))return result;
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
    if(Background::Workers().Stopping()||!Current(a))return result;
    const auto previous=rosterCache.find(a.id);
    if(previous!=rosterCache.end()&&previous->second.epoch==a.generation&&
       previous->second.result.accepted&&previous->second.result.state.status=="Ready"&&
       (previous->second.finished>=queued||
        (recovery&&Clock::now()-previous->second.finished<std::chrono::seconds(30)))&&
       (!verifyAll||previous->second.result.full))return previous->second.result;
    observed.Start();
    result.state.attempted=Now();
    CharacterIdentity::State before;
    try{
        if(!CommitIfCurrent(a,[&]{
            before=BootstrapIdentity(a.id);return true;
        }))return result;
        const auto response=Request(a,"/v2/characters",{"characters"},"Cache-Control: no-cache\r\n");
        if(response.Neutral()){result.deferred=true;return result;}
        if(!response||!response.data.is_array()){
            if(!a.permissions.count("characters"))result.state.status="Missing permissions";
            throw std::runtime_error("Roster request failed");
        }
        for(const auto& n:response.data){
            const auto name=n.get<std::string>();
            if(!CharacterIdentity::Text(name)||!result.names.insert(name).second||result.names.size()>CharacterIdentity::MaxRoster)
                throw std::runtime_error("Invalid roster");
        }
        result.state.status="Ready";result.state.success=Now();
    }catch(...){result.names.clear();result.state.success=0;if(result.state.status=="Ready")result.state.status="Roster retrieval failed";}
    try{
        if(result.state.status=="Ready"){
            std::vector<CharacterIdentity::Observation> evidence;
            struct CoreObservation {Json data;int64_t stamp;Clock::time_point retrieved;int64_t observedUs;bool combined;};
            std::map<std::string,CoreObservation> coreResponses;
            std::set<std::string> attempted;
            auto readCore=[&](const std::string& name){
                if(!attempted.insert(name).second)return;
                Background::Checkpoint();
                const auto response=Request(a,"/v2/characters/"+Encode(name)+"/core",{"characters"},"Cache-Control: no-cache\r\n");
                if(!response&&!response.malformed&&response.status!=404)return;
                std::optional<CharacterIdentity::Evidence> observed;
                try{
                    if(response&&response.data.is_object()&&response.data.at("name").get<std::string>()==name)
                        observed=CharacterIdentity::Normalize({response.data.at("created").get<std::string>(),
                            response.data.at("profession").get<std::string>(),response.data.at("race").get<std::string>()});
                }catch(...){}
                evidence.push_back({name,observed.value_or(CharacterIdentity::Evidence{})});
                if(observed)coreResponses.emplace(name,CoreObservation{response.data,Now(),Clock::now(),response.observedUs,false});
            };
            // The name-only roster remains the sole presence/absence authority.
            // Bulk summaries supply identity evidence, never new roster names.
            auto readCores=[&](const std::vector<std::string>& names){
                for(size_t i=0;i<names.size();i+=CharacterBatch::Limit){
                    Background::Checkpoint();
                    const auto end=std::min(i+CharacterBatch::Limit,names.size());
                    std::vector<std::string> batch;
                    for(size_t j=i;j<end;++j)if(!attempted.count(names[j]))batch.push_back(names[j]);
                    if(batch.size()>1){
                        const auto response=Request(a,CharacterBatch::Path(batch,Encode),{"characters"},"Cache-Control: no-cache\r\n",true);
                        const auto received=Clock::now();const auto stamp=Now();
                        if(!response&&!CharacterBatch::NarrowFallback(response.status)&&!CharacterBatch::SplitRequired(response.status)){
                            // A transport failure is not evidence of absence;
                            // do not fan out to individual core requests.
                            attempted.insert(batch.begin(),batch.end());continue;
                        }
                        if(response){
                            auto indexed=CharacterBatch::Index(batch,response.data);
                            if(indexed)for(auto& [name,row]:*indexed){
                                const auto observed=CharacterBatch::Evidence(row);
                                if(!observed)continue; // targeted core preserves existing conflict/failure semantics
                                attempted.insert(name);
                                evidence.push_back({name,*observed});
                                coreResponses.emplace(name,CoreObservation{std::move(row),stamp,received,response.observedUs,true});
                            }
                        }
                    }
                    for(const auto& name:batch)readCore(name);
                }
            };
            std::vector<std::string> initial;
            for(const auto& name:result.names)if(verifyAll||!before.Current(name))initial.push_back(name);
            readCores(initial);
            auto plan=CharacterIdentity::Reconcile(before,result.names,evidence);
            const bool missing=std::any_of(before.records.begin(),before.records.end(),[&](const auto& entry){
                const auto& old=entry.second;
                if(!old.present)return false;
                const auto next=plan.next.records.find(old.id);
                return !plan||next==plan.next.records.end()||
                    (next->second.present&&!result.names.count(next->second.name));
            });
            // Expand only for unresolved ownership or retirement.
            if(missing||!before.pendingAbsence.empty()||(plan&&!plan.next.blocked.empty()))
                readCores(std::vector<std::string>(result.names.begin(),result.names.end()));
            result.full=evidence.size()==result.names.size()&&
                std::all_of(evidence.begin(),evidence.end(),[](const auto& row){return CharacterIdentity::Normalize(row.evidence).has_value();});
            result.accepted=CommitIfCurrent(a,[&]{
                const auto now=Clock::now();
                const auto prior=identityConfirmation.find(a.id);
                // Full scans must be separated by the existing propagation
                // grace. Restart/replay cannot confirm a retirement.
                const bool confirm=result.full&&prior!=identityConfirmation.end()&&
                    prior->second.pending==before.pendingAbsence&&
                    now-prior->second.since>=std::chrono::seconds(RefreshEngine::LogoutGraceSeconds);
                const CharacterIdentity::RosterEvidence verified{result.names,result.state.attempted,result.state.success};
                const auto updated=CharacterIdentity::WithRegistry(AccountPath(),Database::Connection::OpenMode::Existing,
                    [&](Database::Connection& db){return CharacterIdentity::Commit(db,a.id,before.revision,result.names,evidence,confirm,verified);});
                if(!updated||!*updated)return false;
                if(!AdoptIdentity(updated->next,verified)){
                    Publish("",false);return false;
                }
                if(updated->next.pendingAbsence.empty())identityConfirmation.erase(a.id);
                else if(result.full&&(prior==identityConfirmation.end()||prior->second.pending!=updated->next.pendingAbsence))
                    identityConfirmation[a.id]={updated->next.pendingAbsence,now};
                for(const auto& row:evidence){
                    const auto e=CharacterIdentity::Normalize(row.evidence);
                    const auto* bound=updated->next.Current(row.name);
                    if(e&&bound&&bound->evidence==*e){
                        const auto core=coreResponses.find(row.name);
                        if(core!=coreResponses.end()){
                            identityProofs[{a.id,row.name}]={{bound->id,bound->evidence,bound->bindingRevision},a.generation,core->second.retrieved};
                            if(auto address=CharacterIdentity::Capture(updated->next,row.name,a.generation))
                                (void)Cache::PrivateObservations::CaptureCharacter(root,*address,core->second.data,core->second.observedUs,core->second.combined,true);
                            (void)GW2API::PublishDiscoveredCore(a.id,row.name,core->second.data,core->second.stamp);
                        }
                    }
                }
                Publish("",false);return true;
            });
        }else result.accepted=CommitIfCurrent(a,[&]{
            if(!Record(root,result.state))return false;Publish("",false);return true;
        });
    }catch(...){result.accepted=false;}
    if(result.accepted&&result.state.status=="Ready")
        rosterCache[a.id]={a.generation,result,Clock::now()};
    else rosterCache.erase(a.id);
    return result;
}
void Link(const std::shared_ptr<Secret>& key,const std::string& label,const std::string& expected){
    Launch([key,label,expected]{
        try{
            ApiActivity::ReasonScope validation(ApiActivity::Reason::Manual);
            const auto token=Fetch("/v2/tokeninfo",key->value);
            const auto accountStamp=Cache::ObservationTime();
            const auto identity=Fetch("/v2/account",key->value);
            Account a;a.id=identity.at("id").get<std::string>();a.name=identity.at("name").get<std::string>();a.label=label;
            a.permissions=token.at("permissions").get<std::set<std::string>>();
            if(!ValidGuid(a.id)||a.name.empty()||!a.permissions.count("account"))throw std::runtime_error("Invalid account identity");
            if(!expected.empty()&&expected!=a.id){Message("Key belongs to a different account.");return;}
            // Lock order: credential gate before registry database transaction.
            std::unique_lock<std::mutex> credentialLock(credentialMutex);
            Background::Checkpoint(); // unload may have stopped producers while validation waited
            for(const auto& old:Accounts())if(old.id==a.id&&expected.empty()){Message("Account already linked. Select Edit to replace its key.");return;}
            std::filesystem::create_directories(AccountPath().parent_path());
            bool linked=false;
            try{
                linked=CharacterIdentity::WithRegistry(AccountPath(),Database::Connection::OpenMode::Create,[&](Database::Connection& db){
                    Secret previous(ReadKey(a.id)); // read errors must not masquerade as absence
                    return CharacterIdentity::CommitAccountLink(db,a.id,a.name,a.label,Json(a.permissions).dump(),
                        [&]{return SaveKey(a.id,key->value);},
                        [&]{return previous.value.empty()?DeleteKey(a.id):SaveKey(a.id,previous.value);});
                });
            }catch(const CharacterIdentity::CredentialCompensationFailed&){
                credentialBlocked.insert(a.id);AutoRefreshPolicy::SetAccountAvailable(false);++registryGeneration;
                InvalidateIdentityProjection(a.id,{},true);
                try{Publish("",false);}catch(...){}
                Message("Credential rollback failed; account blocked until its key is replaced or unlinked.");
                return;
            }catch(const CharacterIdentity::CredentialIntentRetained&){
                credentialBlocked.insert(a.id);AutoRefreshPolicy::SetAccountAvailable(false);++registryGeneration;
                InvalidateIdentityProjection(a.id,{},true);
                try{Publish("",false);}catch(...){}
                Message("Credential update could not be finalized; replace or unlink the blocked account.");
                return;
            }
            if(!linked){Message("Windows Credential Manager rejected the key.");return;}
            credentialBlocked.erase(a.id);AutoRefreshPolicy::SetAccountAvailable(false);++registryGeneration;
            (void)Cache::PrivateObservations::CaptureAccount(root,a.id,identity,accountStamp);
            try{
                const auto state=BootstrapIdentity(a.id);
                if(state.initialized)(void)AdoptIdentity(state,VerifiedRegistryRoster(a.id));
            }catch(...){identityRosterBlocked.insert(a.id);InvalidateIdentityProjection(a.id,{},true);}
            Publish("Account linked. Inventory can now be refreshed.",true,RefreshUI::State::Success);
            credentialLock.unlock();
            // Network admission never runs under the credential gate.
            // RefreshRoster rechecks the newly published epoch before committing.
            if(AutoRefreshPolicy::Enabled(AutoRefreshPolicy::Dataset::Characters)&&a.permissions.count("characters")){
                ApiActivity::ReasonScope automatic(ApiActivity::Reason::Visible);
                const AutoRefreshPolicy::Admission authorization;
                const AutoRefreshPolicy::Dispatch dispatch(authorization,false,AutoRefreshPolicy::Dataset::Characters);
                for(const auto& linked:Linked())if(linked.id==a.id){
                    std::set<std::string> names;(void)RefreshRoster(linked,names);break;
                }
            }
        }catch(const std::exception& e){
            // Never show arbitrary JSON exception text or HTTP response bodies.
            const std::string s=e.what();
            Message(s.rfind("HTTP ",0)==0||s=="Invalid key or missing permission"||s=="Transport failed or cancelled"||s=="Rate limited; retry later"?s:"Account validation or storage failed.");
        }
    });
}
void Remove(const std::string& id){
    Launch([id]{
        std::lock_guard<std::mutex> credentialLock(credentialMutex);
        Background::Checkpoint();
        CharacterIdentity::WithRegistry(AccountPath(),Database::Connection::OpenMode::Existing,[&](Database::Connection& db){
            Database::Transaction tx(db);auto q=db.Prepare("DELETE FROM accounts WHERE id=?");q.Bind(1,id);q.Execute();
            CharacterIdentity::ClearCredentialLink(db,id);tx.Commit();
        });
        AutoRefreshPolicy::SetAccountAvailable(false);++registryGeneration;
        identityStates.erase(id);identityRosterBlocked.erase(id);identityConfirmation.erase(id);verifiedRosters.erase(id);credentialBlocked.erase(id);
        {
            std::lock_guard<std::mutex> lock(CharacterActivity::Mutex());
            CharacterActivity::State().FenceBindings(id,{});
        }
        for(auto it=identityProofs.begin();it!=identityProofs.end();)
            if(it->first.first==id)it=identityProofs.erase(it);else ++it;
        const bool removed=DeleteKey(id);
        Publish(removed?"Account unlinked. Library unchanged.":"Account unlinked; remove its remaining credential in Windows Credential Manager.",true,removed?RefreshUI::State::Success:RefreshUI::State::Error);
    });
}
AutoRefreshPolicy::Dataset ScopeDataset(const std::string& scope){
    using D=AutoRefreshPolicy::Dataset;
    if(scope==RefreshEngine::AccountProfile)return D::Characters;
    if(scope=="Bank")return D::Bank;
    if(scope=="Shared inventory")return D::SharedInventory;
    if(scope=="Materials")return D::Materials;
    if(scope=="Bags")return D::Bags;
    if(scope=="Equipment")return D::Equipment;
    if(scope=="Legendary Armory")return D::Armory;
    if(scope=="Delivery box")return D::Delivery;
    if(scope=="Wallet")return D::Wallet;
    if(scope=="Guild bank"||scope=="Guild access")return D::Guild;
    return D::Count;
}
bool AutoScope(const std::string& scope,bool local=false){
    if(scope=="Roster")return AutoScope("Bags",local)||AutoScope("Equipment",local);
    const auto d=ScopeDataset(scope);
    return d!=AutoRefreshPolicy::Dataset::Count&&(local?AutoRefreshPolicy::LiveIncluded(d):AutoRefreshPolicy::Enabled(d));
}
bool ActivityScope(const std::string& scope){return RefreshEngine::ActivityInventoryScope(scope);}
bool ScopeFresh(const std::string& account,const std::string& scope,const std::string& character,int64_t success){
    if(ActivityScope(scope))return CharacterActivity::Fresh({account,character},scope,success,scope=="Equipment"&&CharacterActivity::SpecSignal().load());
    return RefreshEngine::TimedFresh(success,Now(),FreshSeconds(scope));
}
namespace LiveHost=AlterEgo::Live::RuntimeHost;
using RefreshEngine::BalanceDemand;
bool InGamePending(const std::string& account,const std::string& scope,const std::string& character){
    if(!AutoScope(scope,true))return false;
    const bool wallet=scope=="Wallet";
    uint64_t bit=wallet?GWL_CAP_WALLET:0;
    for(const auto domain:LiveStorage::Domains)
        if(scope==LiveStorage::Scope(domain))bit=LiveStorage::Capability(domain);
    if(!bit)return false;
    if(LiveHost::InitializingFor(account,character))return true;
    const auto sample=LiveHost::CurrentGameplay();
    if(!sample||sample->address.account!=account||
       (!character.empty()&&sample->address.name!=character))return false;
    return (wallet?liveWalletFlight:liveStorageFlight).Pending(sample->wire,bit);
}
// Polling may use qualified history after a current-action receipt expires.
// Never pass this admission to a stock or spending operation.
std::optional<int64_t> CurrentStorageApiCoverage(const InventorySource::ReadModel& view,const std::string& account,
    const std::string& scope,const std::string& character,StorageUse use=StorageUse::Inventory,
    const BalanceDemand& balances={}){
    namespace I=InventorySource;
    if(!LiveHost::Status().enabled)return {};
    if(scope=="Legendary Armory"){
        const auto stamp=I::ArmoryCoverageStamp(view,account);
        return stamp&&RefreshEngine::InGameFresh(*stamp,Now())?stamp:std::nullopt;
    }
    if(scope=="Wallet"||scope=="Materials")return I::BalanceCoverage(view,account,scope,balances,Now(),use);
    if(scope!="Bags"&&scope!="Bank"&&scope!="Shared inventory")return {};
    LiveItemAdmission admission;
    if(scope=="Bags"){
        std::lock_guard<std::mutex> lock(CharacterActivity::Mutex());
        I::AdmitRetainedBags(view,admission,CharacterActivity::State(),account,character);
        if(admission.retainedBags.empty()){
            const auto binding=view.bindings.find(account);
            if(binding==view.bindings.end()||!binding->second.count(character))return {};
            const auto login=CharacterActivity::State().BrowsingLiveSession({account,character},binding->second.at(character));
            const auto extent=view.inventory.liveBagExtents.find({account,character});
            if(!login||extent==view.inventory.liveBagExtents.end()||extent->second.first/1000000<login)return {};
            admission.history[{account,scope,character}]=extent->second;
        }
    }else{
        const auto extent=view.inventory.liveAccountExtents.find({account,scope});
        if(extent==view.inventory.liveAccountExtents.end())return {};
        admission.history[{account,scope,character}]=extent->second;
    }
    const auto stamp=I::PollingDemand(view,admission,account,scope,character,
        I::StorageRequiredFields(use)).Covered();
    return stamp&&RefreshEngine::InGameFresh(*stamp,Now())?stamp:std::nullopt;
}
bool RetireAutomatic(const std::string& account,const std::string& scope,const std::string& character,
    StorageUse use=StorageUse::Inventory,const BalanceDemand& balances={}){
    // A physical supplement can belong to Characters or Equipment. Its
    // originating worker owns dataset authorization.
    if(scope=="Equipment")return !AutoRefreshPolicy::Dispatch::Allowed();
    return !AutoScope(scope)||InGamePending(account,scope,character)||
        CurrentStorageApiCoverage(*Snapshot(),account,scope,character,use,balances).has_value();
}
// Same eligibility and access evidence for automatic admission and footer
// projection. The inspection is read-only; only admission owns dispatch.
RefreshStatus::Scope InspectStorageScope(const std::string& account,const std::string& scope,
    const std::string& character,const ScopeState* state,bool permitted,int64_t now,
    RefreshStatus::Phase phase=RefreshStatus::Phase::Idle,std::optional<int64_t> liveCoverage={}){
    namespace R=RefreshStatus;
    R::Scope result;
    const auto status=state?state->status:"Not retrieved";
    result.success=state?state->success:0;result.attempt=state?state->attempted:0;
    result.automatic=AutoScope(scope);result.access=permitted?R::Access::Allowed:R::Access::Denied;
    result.phase=phase;
    if(liveCoverage&&RefreshEngine::InGameFresh(*liveCoverage,now))
        return R::Observed(*liveCoverage,!character.empty(),result.automatic);
    const bool pending=InGamePending(account,scope,character);
    const auto unresolved=state&&status!="Ready"?state->attempted:0;
    if(ActivityScope(scope)){
        namespace A=CharacterActivity;
        std::lock_guard<std::mutex> lock(A::Mutex());
        return R::DeferAutomaticForLive(InventorySource::InspectActivityStorage(A::State(),{account,character},scope,state,
            result.automatic,permitted,A::SpecSignal().load(),now,phase,liveCoverage),pending);
    }else{
        result.fresh=RefreshEngine::TimedFresh(result.success,now,FreshSeconds(scope));
        if(RefreshEngine::SharedAccountStorage(scope)){
            // Wallet/Delivery can change independently of observed gameplay;
            // keep timed demand offline, but share active admission and age.
            namespace A=CharacterActivity;
            int64_t login=0;
            {std::lock_guard<std::mutex> lock(A::Mutex());
                if(A::State().ActiveKey().first==account)login=A::State().LastLogin({account,{}});}
            result.eligibility=RefreshEngine::ActiveEligibility(result.success,unresolved,now,login,
                FreshSeconds(scope),RefreshEngine::Offset(account+"//"+scope));
        }else result.eligibility=RefreshEngine::TimedEligibility(result.success,unresolved,now,FreshSeconds(scope));
    }
    if(status!="Ready"&&status!="Not retrieved"&&status!="Refreshing"){
        result.error=status;result.failed=true;
    }
    if(!result.error.empty())result.failed=true;
    // A known storage contradiction invalidates API stock freshness without
    // claiming a failed API attempt or changing the ordinary retry/cadence.
    if(state&&state->liveConflict)result.fresh=false;
    return R::DeferAutomaticForLive(std::move(result),pending);
}
bool ScopeDue(const View& v,const std::string& account,const std::string& scope,const std::string& character={},StorageUse use=StorageUse::Inventory,const BalanceDemand& balances={}){
    auto it=v.scopes.find({account,scope,character});
    if(!AutoScope(scope))return false;
    if(!character.empty()&&(scope=="Bags"||scope=="Equipment")){
        const auto binding=v.bindings.find(account);
        if(binding==v.bindings.end()||!binding->second.count(character))return false;
    }
    const auto a=std::find_if(v.accounts.begin(),v.accounts.end(),[&](const Account& row){return row.id==account;});
    if(a==v.accounts.end()||!ScopePermitted(*a,scope))return false;
    return InspectStorageScope(account,scope,character,it==v.scopes.end()?nullptr:&it->second,true,Now(),
        RefreshStatus::Phase::Idle,CurrentStorageApiCoverage(v,account,scope,character,use,balances)).eligibility.due;
}
// This is the only account-storage planner for the UI trigger and worker admission.
std::set<std::string> AccountStoragePlan(const View& v,const Account& a,const std::string& requested,bool includeWallet,int64_t now,StorageUse use,const BalanceDemand& balances){
    std::vector<RefreshEngine::AccountStorageCandidate> rows;
    const bool stats=requested==RefreshEngine::StatisticsDemand;
    std::vector<std::string> scopes;
    for(const auto* name:RefreshEngine::AccountStorageScopes)scopes.emplace_back(name);
    if(stats)scopes.push_back(RefreshEngine::AccountProfile);
    for(const auto& scope:scopes){
        if(scope=="Wallet"&&requested=="Items"&&!includeWallet)continue;
        const bool seed=requested==scope||requested=="Items"||(stats&&RefreshEngine::StatisticsAccountScope(scope));
        const auto it=v.scopes.find({a.id,scope,{}});
        const auto coverage=CurrentStorageApiCoverage(v,a.id,scope,{},use,balances);
        auto inspected=InspectStorageScope(a.id,scope,{},it==v.scopes.end()?nullptr:&it->second,ScopePermitted(a,scope),now,
            RefreshStatus::Phase::Idle,coverage);
        rows.push_back({scope,!coverage&&inspected.automatic&&inspected.access==RefreshStatus::Access::Allowed,
            seed,inspected.success>0&&inspected.success<=now,inspected.eligibility});
    }
    return RefreshEngine::PlanAccountStorage(rows,now);
}
bool GuildFresh(const GuildRow& g){return g.status=="Ready"&&ScopeFresh(g.id,"Guild bank",{},g.success);}
bool Fresh(const ReadModel& v,const Row& row){
    const auto& s=row.slot;
    if(PhysicalLiveQuantity(s))return RefreshEngine::InGameFresh(row.captured,Now());
    return !InventorySource::HasStorageConflict(v,s)&&
        InventorySource::IsStoredScopeUsable(v,s.account,s.scope,s.character,row.captured);
}

bool CurrentLiveContext(const GWL_Context& expected){
    const auto sample=LiveHost::CurrentGameplay();
    return sample&&gwl_contract::same_context(expected,sample->wire);
}
// Local wallet acquisition generates no API success/failure or HTTP.
// The provider is still optional; credential/publication gates are shared.
bool TryLiveWallet(const LinkedAccount& account,bool manual,
    const std::optional<GWL_Context>& admitted={},uint64_t ticket=0){
    try{
        Background::Checkpoint();
        if((!manual&&!AutoRefreshPolicy::LiveIncluded(AutoRefreshPolicy::Dataset::Wallet))||
           !LiveHost::CanAcquire(GWL_CAP_WALLET))return false;
        const auto sample=LiveHost::CurrentGameplay();
        if(!sample||sample->address.account!=account.id||
           sample->address.credentialGeneration!=account.generation||
           (admitted&&!gwl_contract::same_context(*admitted,sample->wire)))return false;
        const auto request=LiveHost::NewGameplayRequest(*sample);
        if(!request)return false;
        {
            std::lock_guard<std::mutex> lock(liveWalletMutex);
            if(!manual&&!liveWalletCadence.DemandCurrent(request->context,ticket))return false;
            if(!liveWalletCadence.Claim(request->context,manual,std::chrono::steady_clock::now()))return false;
        }
        const auto observedUs=Cache::ObservationTime();
        const auto demanded=[&]{
            if(manual)return true;
            if(!AutoScope("Wallet",true))return false;
            std::lock_guard<std::mutex> lock(liveWalletMutex);
            return liveWalletCadence.DemandCurrent(request->context,ticket);
        };
        const auto result=LiveHost::ReadWallet(*request,GWL_MAX_CURRENCIES,[&]{
            const auto current=LiveHost::CurrentGameplay();
            return current&&demanded()?std::optional<GWL_Context>(current->wire):std::nullopt;
        });
        const auto received=std::chrono::steady_clock::now();
        if(Live::CaptureDeferred(result)){
            std::lock_guard<std::mutex> lock(liveWalletMutex);liveWalletCadence.Deferred(request->context,received);
        }
        if(result.disposition!=Live::ReadDisposition::Accepted)return false;
        using H=Live::FailurePolicy::HostAdmission;
        const auto rows=LiveWallet::Qualified(result.rows);
        const bool complete=LiveWallet::Complete(result.rows,rows,result.status);
        if(rows.empty()&&!complete){LiveHost::ReportAdmission(GWL_CAP_WALLET,*request,H::NoFacts);return false;}
        const auto stillCurrent=[&]{return CurrentLiveContext(request->context)&&demanded();};
        const bool committed=CommitIfCharacterCurrent(account,sample->address,[&]{
            if(!stillCurrent()||!RecordLiveWallet(root,account.id,observedUs,rows,stillCurrent,complete))return false;
            // A successful historical write is not necessarily a current
            // receipt if gameplay changed during the SQLite commit.
            if(stillCurrent()){
                std::lock_guard<std::mutex> lock(liveWalletMutex);
                if(manual||liveWalletCadence.DemandCurrent(request->context,ticket))
                    liveWalletCadence.Accepted(request->context,observedUs,received);
            }
            return true;
        });
        LiveHost::ReportAdmission(GWL_CAP_WALLET,*request,committed?H::Admitted:H::Withheld);
        if(committed){
            std::set<uint32_t> ids;
            for(const auto& row:rows)ids.insert(row.id);
            // The public owner may wait on HTTP; never occupy the Live lane
            // or hold the credential gate while resolving display metadata.
            (void)LaunchLive(liveCurrencyMetadataFlight,[ids=std::move(ids)]{
                RefreshCurrencyDefinitions(root,ids);
            });
        }
        return committed;
    }catch(const Background::Cancelled&){throw;}
    catch(...){Background::Checkpoint();return false;}
}
// The independent local storage lane owns acquisition. Only
// qualified, independently typed observations enter the private repository;
// no API success, failure, transport or second physical-stock projection.
bool TryLiveStorage(const LinkedAccount& account,LiveStorage::Domain domain,bool manual,
    const std::optional<GWL_Context>& admitted={},const std::string& onlyCharacter={},
    const CharacterFilter& characters={},uint64_t ticket=0){
    try{
        Background::Checkpoint();
        const std::string scope=LiveStorage::Scope(domain);
        if((!manual&&!AutoScope(scope,true))||!LiveHost::CanAcquire(LiveStorage::Capability(domain)))return false;
        const auto sample=LiveHost::CurrentGameplay();
        if(!sample||sample->address.account!=account.id||
           sample->address.credentialGeneration!=account.generation||
           (admitted&&!gwl_contract::same_context(*admitted,sample->wire)))return false;
        const bool bags=domain==LiveStorage::Domain::Bags;
        if(bags?((!onlyCharacter.empty()&&onlyCharacter!=sample->address.name)||!characters.Accepts(sample->address)):
            (!onlyCharacter.empty()||characters.restricted))return false;
        const auto request=LiveHost::NewGameplayRequest(*sample);
        if(!request)return false;
        {
            std::lock_guard<std::mutex> lock(liveStorageMutex);
            if(!manual&&!liveStorageCadences.DemandCurrent(domain,request->context,ticket))return false;
            if(!liveStorageCadences.Claim(domain,request->context,manual,std::chrono::steady_clock::now()))return false;
        }
        const auto observedUs=Cache::ObservationTime();
        const auto demanded=[&]{
            if(manual)return true;
            if(!AutoScope(scope,true))return false;
            std::lock_guard<std::mutex> lock(liveStorageMutex);
            return liveStorageCadences.DemandCurrent(domain,request->context,ticket);
        };
        const auto current=[&]()->std::optional<GWL_Context>{
            const auto fresh=LiveHost::CurrentGameplay();
            return fresh&&demanded()?std::optional<GWL_Context>(fresh->wire):std::nullopt;
        };
        using H=Live::FailurePolicy::HostAdmission;
        const auto capability=LiveStorage::Capability(domain);
        if(domain==LiveStorage::Domain::Armory){
            const auto result=LiveHost::ReadArmory(*request,GWL_MAX_ARMORY_ROWS,current);
            const auto received=std::chrono::steady_clock::now();
            if(Live::CaptureDeferred(result)){
                std::lock_guard<std::mutex> lock(liveStorageMutex);liveStorageCadences.Deferred(domain,request->context,received);
            }
            if(result.disposition!=Live::ReadDisposition::Accepted)return false;
            const auto stillCurrent=[&]{return CurrentLiveContext(request->context)&&demanded();};
            const bool committed=CommitIfCharacterCurrent(account,sample->address,[&]{
                if(!Cache::LiveArmoryStore::Capture(root,sample->address,observedUs,result.status,result.rows,stillCurrent))return false;
                if(stillCurrent()){
                    std::lock_guard<std::mutex> lock(liveStorageMutex);
                    if(manual||liveStorageCadences.DemandCurrent(domain,request->context,ticket))
                        liveStorageCadences.Accepted(domain,request->context,observedUs,received);
                }
                return true;
            });
            LiveHost::ReportAdmission(capability,*request,committed?H::Admitted:H::Withheld);
            if(committed){
                std::vector<uint32_t> ids;
                for(const auto& row:result.rows)ids.push_back(row.item_id);
                GW2API::FetchMissingItemDetailsAsync(ids);
            }
            return committed;
        }
        if(domain==LiveStorage::Domain::Materials){
            const auto result=LiveHost::ReadMaterials(*request,GWL_MAX_ITEMS,current);
            const auto received=std::chrono::steady_clock::now();
            if(Live::CaptureDeferred(result)){
                std::lock_guard<std::mutex> lock(liveStorageMutex);liveStorageCadences.Deferred(domain,request->context,received);
            }
            if(result.disposition!=Live::ReadDisposition::Accepted)return false;
            const auto values=LiveMaterials::Qualified(result.rows);
            if(values.empty()){LiveHost::ReportAdmission(capability,*request,H::NoFacts);return false;}
            const auto stillCurrent=[&]{return CurrentLiveContext(request->context)&&demanded();};
            const bool committed=CommitIfCharacterCurrent(account,sample->address,[&]{
                if(!Cache::LiveMaterialsStore::Capture(root,sample->address,observedUs,values,stillCurrent))return false;
                if(stillCurrent()){
                    std::lock_guard<std::mutex> lock(liveStorageMutex);
                    if(manual||liveStorageCadences.DemandCurrent(domain,request->context,ticket))
                        liveStorageCadences.Accepted(domain,request->context,observedUs,received);
                }
                return true;
            });
            LiveHost::ReportAdmission(capability,*request,committed?H::Admitted:H::Withheld);
            if(committed){
                std::vector<uint32_t> ids;
                for(const auto& [id,quantity]:values)ids.push_back(id);
                GW2API::FetchMissingItemDetailsAsync(ids);
            }
            return committed;
        }
        const auto read=bags?LiveHost::ReadBoundInventory:domain==LiveStorage::Domain::Bank?LiveHost::ReadBoundBank:LiveHost::ReadBoundSharedInventory;
        const auto result=read(*request,GWL_MAX_ITEMS,current);
        const auto received=std::chrono::steady_clock::now();
        if(Live::CaptureDeferred(result)){
            std::lock_guard<std::mutex> lock(liveStorageMutex);liveStorageCadences.Deferred(domain,request->context,received);
        }
        if(result.disposition!=Live::ReadDisposition::Accepted)return false;
        const auto bindingBit=bags?GWL_CAP_INVENTORY_BINDING:domain==LiveStorage::Domain::Bank?GWL_CAP_BANK_BINDING:GWL_CAP_SHARED_BINDING;
        const auto qualified=LiveStorage::QualifyBoundReply(domain,account.id,bags?sample->address.name:std::string{},
            result.status,result.rows,(result.extensionCapabilities&bindingBit)!=0);
        if(!qualified){LiveHost::ReportAdmission(capability,*request,result.rows.empty()?H::NoFacts:H::Withheld);return false;}
        const auto stillCurrent=[&]{return CurrentLiveContext(request->context)&&demanded();};
        const bool committed=CommitIfCharacterCurrent(account,sample->address,[&]{
            const auto receipt=Cache::LiveStorageStore::Capture(root,domain,sample->address,observedUs,*qualified,stillCurrent);
            if(receipt.fields.empty())return false;
            if(stillCurrent()){
                std::lock_guard<std::mutex> lock(liveStorageMutex);
                const auto submitted=qualified->values.slots.size()+qualified->values.containers.size();
                // This receipt attests positional extent only; the
                // publication separately evaluates quantities and eligibility.
                const auto complete=receipt.completePositions&&receipt.Complete(submitted)?submitted:0;
                if(manual||liveStorageCadences.DemandCurrent(domain,request->context,ticket))
                    liveStorageCadences.Accepted(domain,request->context,receipt.stamp,received,complete);
            }
            return true;
        });
        LiveHost::ReportAdmission(capability,*request,committed?H::Admitted:H::Withheld);
        if(committed){
            std::set<uint32_t> ids;
            for(const auto& slot:qualified->values.slots)if(slot.id)ids.insert(slot.id);
            for(const auto& bag:qualified->values.containers)if(bag.item&&*bag.item)ids.insert(*bag.item);
            GW2API::FetchMissingItemDetailsAsync(std::vector<uint32_t>(ids.begin(),ids.end()));
        }
        return committed;
    }catch(const Background::Cancelled&){throw;}
    catch(...){Background::Checkpoint();return false;}
}
void Refresh(const std::vector<Account>& accounts,uint64_t epoch,const std::string& onlyScope,bool automatic=false,const std::string& onlyCharacter={},const CharacterFilter& characterFilter={},bool includeWallet=false,bool accountBatch=false,bool includeGuild=false,RefreshStatus::Receipt receipt={},StorageUse use=StorageUse::Inventory,bool fullSync=false,const BalanceDemand& balances={},const std::string& storageSeed={}){
    std::optional<ScopeKey> pending;
    const bool singleKnown=onlyScope=="Wallet"||onlyScope=="Bank"||onlyScope=="Shared inventory"||
        onlyScope=="Materials"||onlyScope=="Legendary Armory"||onlyScope=="Delivery box"||onlyScope=="Roster"||onlyScope=="Guild bank";
    if(!accountBatch&&accounts.size()==1&&(singleKnown||(automatic&&!onlyCharacter.empty()&&(onlyScope=="Bags"||onlyScope=="Equipment"))))
        pending=ScopeKey{accounts.front().id,onlyScope=="Guild bank"?"Guild access":onlyScope,onlyCharacter};
    const auto admitted=Snapshot();
    // Explicit Live demand is admitted independently of the API busy flag.
    // The exact selected gameplay account and the existing lanes coalesce
    // with visible acquisition; the API request retains its own scheduling.
    if(!automatic&&!fullSync&&admitted->credentialEpoch==epoch){
        const auto sample=LiveHost::CurrentGameplay();
        if(sample&&CurrentPublishedIdentity(*admitted,sample->address)&&
           std::any_of(accounts.begin(),accounts.end(),[&](const auto& a){return a.id==sample->address.account;})){
            LinkedAccount linked;linked.id=sample->address.account;linked.generation=epoch;
            if(RefreshEngine::WalletDemand(onlyScope,includeWallet))
                (void)LaunchLive(liveWalletFlight,[linked]{
                    if(TryLiveWallet(linked,true))
                        (void)CommitIfCurrent(linked,[]{Publish("",false);return true;});
                });
            (void)LaunchLive(liveStorageFlight,[linked,onlyScope,onlyCharacter,characterFilter]{
                bool changed=false;
                for(const auto domain:LiveStorage::Domains)
                    if(RefreshEngine::LiveStorageDemand(onlyScope,LiveStorage::Scope(domain),characterFilter.restricted))
                        changed=TryLiveStorage(linked,domain,true,{},onlyCharacter,characterFilter)||changed;
                if(changed)(void)CommitIfCurrent(linked,[]{Publish("",false);return true;});
            });
        }
    }
    Launch([accounts,epoch,onlyScope,automatic,onlyCharacter,characterFilter,includeWallet,accountBatch,includeGuild,admitted,receipt,use,fullSync,balances,storageSeed,authorization=AutoRefreshPolicy::Admission{}]{
        bool statisticsCommitted=false,complete=true;
        ApiActivity::ReasonScope reason(automatic?ApiActivity::Reason::Visible:ApiActivity::Reason::Manual);
        const auto previous=Snapshot();
        if(previous->credentialEpoch!=epoch)throw Background::Cancelled{};
        std::set<uint32_t> ids;std::set<std::string> fetchedGuilds;
        bool currencyMetadataNeeded=false;
        auto lastPublish=std::chrono::steady_clock::time_point{};
        // Scope completion is immediate in the tooltip; full projections are
        // coalesced on the worker to avoid rebuilding the item index per request.
        auto publishProgress=[&](bool force=false){
            const auto now=std::chrono::steady_clock::now();
            if(force||now-lastPublish>=std::chrono::seconds(5)){
                std::lock_guard<std::mutex> gate(credentialMutex);
                Publish("",false);lastPublish=std::chrono::steady_clock::now();
            }
        };
        for(const auto& a:accounts){
            if(admitted->blockedCredentials.count(a.id)){complete=false;continue;}
            const auto accountPlan=accountBatch?AccountStoragePlan(*previous,a,onlyScope,includeWallet,Now(),use,balances):std::set<std::string>{};
            if(accountBatch&&accountPlan.empty())continue;
            // Account selection and permissions came from the same immutable
            // registry view at admission. Never attach a later credential to it.
            LinkedAccount linked;linked.id=a.id;linked.name=a.name;
            linked.permissions=a.permissions;linked.generation=epoch;
            const auto admittedBindings=admitted->bindings.find(a.id);
            if(admittedBindings!=admitted->bindings.end())linked.bindings=admittedBindings->second;
            const auto checkCurrent=[&]{
                Background::Checkpoint();
                if(!Current(linked))throw Background::Cancelled{};
            };
            checkCurrent();
            // Explicit local acquisition is independently scheduled above.
            const bool walletDemand=fullSync?ScopePermitted(a,"Wallet"):RefreshEngine::WalletDemand(onlyScope,includeWallet);
            std::unique_lock<std::mutex> credentialLock(credentialMutex);
            checkCurrent();
            Secret key(Key(a.id));credentialLock.unlock();
            if(key.value.empty()){complete=false;Message("Stored credential unavailable. Replace it in Account Management.");continue;}
            const AutoRefreshPolicy::Dispatch roster(authorization,!automatic,AutoRefreshPolicy::Dataset::Bags,AutoRefreshPolicy::Dataset::Equipment);
            const auto fetchAccount=[&](const std::string& path){
                checkCurrent();
                return Fetch(path,key.value);
            };
            const auto commit=[&](const auto& write){
                if(!CommitIfCurrent(linked,[&]{write();return true;}))
                    throw Background::Cancelled{};
            };
            std::optional<Json> profileResponse;
            int64_t profileUs=0;
            auto scope=[&](const std::string& name,const std::string& character,const std::string& path,bool bags){
                const AutoRefreshPolicy::Dispatch dispatch(authorization,!automatic,ScopeDataset(name));
                if(fullSync){
                    if(!character.empty()||!ScopePermitted(a,name))return;
                }else if(accountBatch){
                    if(!character.empty()||!accountPlan.count(name))return;
                }else{
                    const bool matches=onlyScope==RefreshEngine::StatisticsDemand?
                        character.empty()&&RefreshEngine::StatisticsAccountScope(name):
                        name!=RefreshEngine::AccountProfile&&MatchesStorageView(onlyScope,{},name,character);
                    if(!matches||!characterFilter.Matches(a.id,character))return;
                    if(!onlyCharacter.empty()&&character!=onlyCharacter)return;
                    if(automatic&&!ScopeDue(*(storageSeed.empty()?previous:Snapshot()),a.id,name,character,use,balances))return;
                    if(!storageSeed.empty()&&!authorization.Allows(ScopeDataset(name)))return;
                }
                checkCurrent();
                const bool characterScope=bags||name=="Equipment";
                const auto address=characterScope?EnsureCharacterAddress(linked,character):std::optional<CharacterIdentity::Address>{};
                if(characterScope&&(!address||!characterFilter.Accepts(*address)))return;
                if(automatic&&RetireAutomatic(a.id,name,character,use,balances))return;
                ScopeState state{a.id,name,character,"Ready",Now(),0};
                BeginScope(state,(accounts.size()>1?a.name+" / ":"")+name+(character.empty()?"":" / "+character));
                const bool permitted=ScopePermitted(a,name);
                if(!permitted&&!characterScope){
                    state.status="Missing permissions";
                    const auto write=[&]{if(!Record(root,state))return false;EndScope(state);return true;};
                    if(address){if(!CommitIfCharacterCurrent(linked,*address,write))return;}
                    else commit([&]{if(!write())throw Background::Cancelled{};});
                    publishProgress();return;
                }
                CharacterActivity::CancelOnShutdown attempts({a.id,character});
                CharacterActivity::Ticket ticket{};
                const auto scopeCommit=[&](const auto& write){
                    try{
                        if(address){
                            if(!CommitIfCharacterCurrent(linked,*address,[&]{write();return true;}))
                                throw Background::Cancelled{};
                        }else commit(write);
                    }
                    catch(const Background::Cancelled&){
                        if(ticket.serial)CharacterActivity::Cancel({a.id,character},name,ticket);
                        throw;
                    }
                };
                const AutoRefreshPolicy::BeforeSend needed([&]{
                    return !automatic||characterScope||!RetireAutomatic(a.id,name,character,use,balances);
                });
                auto stage=AccountTransport::StorageStage::Retrieval;
                try{
                    if(characterScope){
                        auto physical=bags?RequestCharacterBags(linked,*address,!automatic,use):RequestPhysicalEquipment(linked,*address,!automatic);
                        checkCurrent();
                        // The physical owner alone records success AND failure.
                        if(physical.coveredByLive||physical.response.Neutral()){EndScope(state,true);return;}
                        if(!physical.started)throw Background::Cancelled{};
                        state.attempted=physical.started;
                        if(physical.response&&physical.inventoryCommitted){
                            state.success=physical.success;
                            if(bags)CollectItemIds(ids,ParseBags(physical.response.data,a.id,character));
                            else CollectItemIds(ids,ParseEquipment(physical.response.data,a.id,character));
                        }else state.status=physical.response?"Invalid or incomplete response":physical.response.error;
                        if(!CommitIfCharacterCurrent(linked,*address,[&]{EndScope(state);return true;}))
                            throw Background::Cancelled{};
                        publishProgress();return;
                    }
                    if(ActivityScope(name)){
                        if(address){
                            if(!CommitIfCharacterCurrent(linked,*address,[&]{ticket=attempts.BeginScope(name);return true;}))
                                throw Background::Cancelled{};
                        }else ticket=attempts.BeginScope(name);
                    }
                    if(CharacterActivity::CancelCoveredUnsent(!automatic,ticket,
                        [&]{return RetireAutomatic(a.id,name,character,use,balances);},
                        [&](const auto& unsent){CharacterActivity::Cancel({a.id,character},name,unsent);})){
                        EndScope(state,true);return;
                    }
                    const bool reuse=profileResponse&&name==RefreshEngine::AccountProfile;
                    const auto observedUs=reuse?profileUs:Cache::ObservationTime();
                    auto j=reuse?std::move(*profileResponse):fetchAccount(path);
                    stage=AccountTransport::StorageStage::Validation;
                    std::vector<Slot> slots;std::optional<DeliveryCoins> deliveryCoins;
                    if(name==RefreshEngine::AccountProfile){
                        const auto profile=Cache::PrivateObservations::Account(a.id,j);
                        if(!profile.count("age")||!profile.count("created"))throw std::runtime_error("Incomplete account profile");
                        Background::Checkpoint();state.success=observedUs/1000000;
                        stage=AccountTransport::StorageStage::Persistence;
                        scopeCommit([&]{
                            if(!Record(root,state,nullptr,nullptr,nullptr,0,nullptr,nullptr,observedUs,&profile))throw Background::Cancelled{};
                        });
                        stage=AccountTransport::StorageStage::Publication;
                        statisticsCommitted=true;EndScope(state);publishProgress();return;
                    }
                    if(name=="Legendary Armory")slots=ParseArmory(j,a.id);
                    else if(name=="Delivery box"){
                        slots=ParseArray(j.at("items"),a.id,name,{},{},false);
                        deliveryCoins=ParseDeliveryCoins(j,observedUs);
                    }
                    else slots=ParseArray(j,a.id,name,character,{},name!="Materials");
                    Background::Checkpoint();state.success=observedUs/RefreshEngine::MicrosPerSecond;
                    stage=AccountTransport::StorageStage::Persistence;
                    scopeCommit([&]{
                        if(!Record(root,state,&slots,nullptr,nullptr,0,nullptr,deliveryCoins?&*deliveryCoins:nullptr,observedUs))throw Background::Cancelled{};
                        if(ActivityScope(name))CharacterActivity::Success({a.id,character},name,ticket,state.success);
                    });
                    stage=AccountTransport::StorageStage::Publication;
                    if(RefreshEngine::StatisticsAccountScope(name))statisticsCommitted=true;
                    CollectItemIds(ids,slots);
                }catch(const DeferredRequest&){
                    complete=false;
                    if(ticket.serial){
                        if(needed.Retired()||!AutoRefreshPolicy::Dispatch::Allowed())CharacterActivity::Cancel({a.id,character},name,ticket);
                        else CharacterActivity::Defer({a.id,character},name,ticket);
                    }
                    EndScope(state,true);return;
                }catch(const Background::Cancelled&){
                    if(ticket.serial)CharacterActivity::Cancel({a.id,character},name,ticket);
                    throw;
                }catch(const std::exception& e){
                    Background::Checkpoint();
                    // Publication failure must not mark a successfully committed
                    // snapshot as rejected; the publication owner retains its view.
                    if(characterScope||stage==AccountTransport::StorageStage::Publication)throw;
                    complete=false;state.status=AccountTransport::StorageFailure(stage,e.what());
                    state.success=0;
                    scopeCommit([&]{
                        if(!Record(root,state))throw Background::Cancelled{};
                        if(ticket.serial){
                            std::lock_guard<std::mutex> lock(CharacterActivity::Mutex());
                            CharacterActivity::State().Failure({a.id,character},name,ticket,state.status);
                        }
                    });
                }
                if(address){
                    if(!CommitIfCharacterCurrent(linked,*address,[&]{EndScope(state);return true;}))
                        throw Background::Cancelled{};
                }else EndScope(state);
                publishProgress();
            };
            // Do not relabel later bag/equipment failures as roster failures.
            const auto targeted=[&](const std::string& ch,bool bags){
                const auto path="/v2/characters/"+Encode(ch);
                scope(bags?"Bags":"Equipment",ch,
                    path+(bags?"/inventory":"/equipment?v=2024-04-01T00:00:00.000Z"),bags);
            };
            const bool summaryPermissions=a.permissions.count("characters")&&
                a.permissions.count("inventories")&&a.permissions.count("builds");
            const auto storageAuthorized=[&]{
                return authorization.Allows(AutoRefreshPolicy::Dataset::Bags)&&
                    authorization.Allows(AutoRefreshPolicy::Dataset::Equipment);
            };
            const auto storageDue=[&](const View& current,const std::string& name){
                return characterFilter.Matches(a.id,name)&&CharacterBatch::StorageSummaryEligible(
                    onlyScope=="Items",summaryPermissions,
                    ScopeDue(current,a.id,"Bags",name,use),ScopeDue(current,a.id,"Equipment",name,use));
            };
            const StorageSummaryAdmission storageAdmission{storageAuthorized,[&](const auto& address){
                return CurrentPublishedIdentity(*Snapshot(),address)&&characterFilter.Accepts(address)&&
                    !RetireAutomatic(a.id,"Bags",address.name,use);
            }};
            std::function<void(const std::vector<CharacterIdentity::Address>&,const std::set<std::string>&)> retrieve;
            retrieve=[&](const auto& batch,const auto& originals){
                if(batch.empty())return;
                checkCurrent();
                SetActiveScope("Character storage / "+std::to_string(batch.size())+
                    (batch.size()==1?" character":" characters"));
                const AutoRefreshPolicy::Dispatch dispatch(authorization,!automatic,
                    AutoRefreshPolicy::Dataset::Bags,AutoRefreshPolicy::Dataset::Equipment);
                auto result=RequestCharacterSummaries(linked,batch,originals,automatic,!automatic,
                    [&](const auto& address){
                        return !automatic||(storageAuthorized()&&storageDue(*Snapshot(),address.name)&&
                            characterFilter.Accepts(address));
                    },automatic?&storageAdmission:nullptr);
                checkCurrent();
                ids.insert(result.itemIds.begin(),result.itemIds.end());
                std::vector<CharacterIdentity::Address> dispatched;
                for(const auto& address:batch)if(result.dispatched.count(address.name))dispatched.push_back(address);
                if(!result.deferred&&CharacterBatch::SplitRequired(result.status)&&dispatched.size()>1){
                    const auto mid=dispatched.begin()+dispatched.size()/2;
                    // After a real size rejection, all actually dispatched
                    // targets had visible independent demand. Re-admit each.
                    retrieve(std::vector<CharacterIdentity::Address>(dispatched.begin(),mid),result.dispatched);
                    retrieve(std::vector<CharacterIdentity::Address>(mid,dispatched.end()),result.dispatched);
                    return;
                }
                for(const auto& address:dispatched){
                    const auto& name=address.name;
                    const bool bagsDone=result.bags.count(name)||result.bagPersistenceFailures.count(name);
                    const bool equipmentDone=result.physical.count(name);
                    // No burst of targeted requests after timeout, rate limit
                    // or cancellation. Automatic narrow repair rechecks its
                    // scope's current eligibility, coverage and authorization.
                    if(CharacterBatch::RepairStorageField(result.status,result.deferred,true,bagsDone))
                        targeted(name,true);
                    if(CharacterBatch::RepairStorageField(result.status,result.deferred,true,equipmentDone))
                        targeted(name,false);
                }
                SetActiveScope("");publishProgress();
            };
            if(!storageSeed.empty()){
                // This job is exclusively an already-triggered Items storage
                // summary. Do not broaden to roster or account-wide demand.
                if(!storageAuthorized()||!storageDue(*Snapshot(),storageSeed))continue;
                const auto roster=previous->inventory.rosters.find(a.id);
                if(roster==previous->inventory.rosters.end()||!roster->second.count(storageSeed))continue;
                const auto seed=EnsureCharacterAddress(linked,storageSeed);
                if(!seed||!characterFilter.Accepts(*seed))continue;
                std::vector<CharacterActivity::Key> eligible;
                const auto current=Snapshot();
                for(const auto& name:roster->second){
                    if(eligible.size()>=CharacterBatch::Limit-1)break;
                    if(name!=storageSeed&&storageDue(*current,name))eligible.emplace_back(a.id,name);
                }
                const auto targets=CharacterBatch::OpportunisticTargets({{a.id,storageSeed}},eligible,{a.id});
                std::vector<CharacterIdentity::Address> addresses{*seed};
                for(const auto& key:targets){
                    if(key.second==storageSeed)continue;
                    checkCurrent();
                    if(auto address=EnsureCharacterAddress(linked,key.second);address&&characterFilter.Accepts(*address))
                        addresses.push_back(*address);
                }
                retrieve(addresses,{storageSeed});
                continue;
            }
            if((accountBatch?accountPlan.count("Wallet")!=0:
                walletDemand&&(!automatic||ScopeDue(*previous,a.id,"Wallet",{},use,balances)))&&
                (!automatic||!RetireAutomatic(a.id,"Wallet",{},use,balances))){
                checkCurrent();
                const AutoRefreshPolicy::Dispatch dispatch(authorization,!automatic,AutoRefreshPolicy::Dataset::Wallet);
                ScopeState state{a.id,"Wallet","","Ready",Now(),0};
                BeginScope(state,"Wallet");
                try{
                    if(!a.permissions.count("wallet"))throw std::runtime_error("Missing wallet permission");
                    const auto observedUs=Cache::ObservationTime();
                    const AutoRefreshPolicy::BeforeSend needed([&]{return !automatic||!RetireAutomatic(a.id,"Wallet",{},use,balances);});
                    auto rows=ParseWallet(fetchAccount("/v2/account/wallet"));state.success=observedUs/RefreshEngine::MicrosPerSecond;
                    commit([&]{RecordWallet(root,state,&rows,observedUs);});currencyMetadataNeeded=true;
                }catch(const DeferredRequest&){EndScope(state,true);state.attempted=0;}
                catch(const Background::Cancelled&){throw;}catch(...){Background::Checkpoint();state.status=a.permissions.count("wallet")?"Wallet request failed":"Missing permissions";commit([&]{RecordWallet(root,state);});}
                if(!state.attempted||state.status!="Ready")complete=false;
                if(state.attempted){EndScope(state);publishProgress();}
            }

            if(!accountBatch&&(!fullSync||ScopePermitted(a,"Guild access"))&&(onlyScope.empty()||onlyScope=="Guild bank"||(includeGuild&&onlyScope=="Items"&&ScopePermitted(a,"Guild access")))&&(!automatic||ScopeDue(*previous,a.id,"Guild access"))){
                checkCurrent();
                const AutoRefreshPolicy::Dispatch dispatch(authorization,!automatic,AutoRefreshPolicy::Dataset::Guild);
                SetActiveScope("Guild access",ScopeKey{a.id,"Guild access",{}});
                try{
                    if(!a.permissions.count("guilds"))throw std::runtime_error("Missing guilds permission");
                    const auto accountStamp=Cache::ObservationTime();
                    auto identity=fetchAccount("/v2/account");
                    if(identity.at("id").get<std::string>()!=a.id)throw std::runtime_error("Account mismatch");
                    if(fullSync){profileResponse=identity;profileUs=accountStamp;}
                    std::set<std::string> guilds;
                    const auto& leaders=identity.at("guild_leader");
                    if(!leaders.is_array()||leaders.size()>4096)throw std::runtime_error("Invalid guild access list");
                    for(const auto& raw:leaders){
                        auto id=raw.get<std::string>();
                        if(!ValidGuid(id)||!guilds.insert(id).second)throw std::runtime_error("Invalid guild ID");
                    }
                    commit([&]{StoreGuildAccess(root,a.id,guilds,Now());if(!fullSync)(void)Cache::PrivateObservations::CaptureAccount(root,a.id,identity,accountStamp);});
                    for(const auto& id:guilds){
                        checkCurrent();
                        if(fetchedGuilds.count(id))continue;
                        auto old=previous->inventory.guilds.find(id);
                        if(automatic&&old!=previous->inventory.guilds.end()&&!Due("Guild bank",old->second.attempted,old->second.success,Now()))continue;
                        GuildRow g;g.id=id;g.attempted=Now();
                        SetActiveScope("Guild bank / "+(old!=previous->inventory.guilds.end()&&!old->second.name.empty()?old->second.name:id),ScopeKey{id,"Guild bank",{}});
                        try{
                            const auto metaStamp=Cache::ObservationTime();
                            auto meta=Fetch("/v2/guild/"+id,{});
                            if(meta.at("id").get<std::string>()!=id)throw std::runtime_error("Guild identity mismatch");
                            commit([&]{(void)Cache::PrivateObservations::CaptureGuild(root,a.id,id,meta,metaStamp);});
                            g.name=meta.at("name").get<std::string>();g.tag=meta.value("tag",std::string{});
                        }catch(const Background::Cancelled&){throw;}catch(...){Background::Checkpoint();}
                        try{
                            const auto stashStamp=Cache::ObservationTime();
                            auto stock=ParseGuild(fetchAccount("/v2/guild/"+id+"/stash"),id);
                            g.status="Ready";g.success=Now();commit([&]{RecordGuild(root,g,&stock,stashStamp);});
                            CollectItemIds(ids,stock.slots);
                            fetchedGuilds.insert(id);
                        }catch(const DeferredRequest&){complete=false;continue;}
                        catch(const Background::Cancelled&){throw;}catch(...){complete=false;Background::Checkpoint();g.status="Guild stash unavailable";commit([&]{RecordGuild(root,g);});}
                        publishProgress(true);
                    }
                }catch(const DeferredRequest&){complete=false;}
                catch(const Background::Cancelled&){throw;}catch(...){complete=false;Background::Checkpoint();
                    ScopeState state{a.id,"Guild access","",a.permissions.count("guilds")?"Guild access request failed":"Missing permissions",Now(),0};commit([&]{Record(root,state);});
                }
                SetActiveScope("");publishProgress(true);
            }
            scope(RefreshEngine::AccountProfile,{},"/v2/account",false);
            scope("Bank",{},"/v2/account/bank",false);
            scope("Shared inventory",{},"/v2/account/inventory",false);
            scope("Materials",{},"/v2/account/materials",false);
            scope("Legendary Armory",{},"/v2/account/legendaryarmory",false);
            scope("Delivery box",{},"/v2/commerce/delivery",false);
            if(!fullSync&&!accountBatch&&(onlyScope.empty()||onlyScope=="Items"||onlyScope=="Bags"||onlyScope=="Equipment"||onlyScope=="Roster")&&(!automatic||AutoScope("Roster"))){
                std::set<std::string> names;
                auto cached=previous->inventory.rosters.find(a.id);
                if(!a.permissions.count("characters")&&automatic&&!ScopeDue(*previous,a.id,"Roster"))continue;
                if(a.permissions.count("characters")&&automatic&&onlyScope!="Roster"&&cached!=previous->inventory.rosters.end())names=cached->second;
                else if(a.permissions.count("characters")&&automatic&&!ScopeDue(*previous,a.id,"Roster")){
                    if(cached!=previous->inventory.rosters.end())names=cached->second;
                }else{
                    ScopeState state{a.id,"Roster","","Ready",Now(),0};BeginScope(state,"Roster");
                    auto result=FetchRoster(linked,automatic||onlyScope=="Roster");
                    if(result.deferred){EndScope(state,true);continue;}
                    if(!result.accepted)throw Background::Cancelled{};
                    EndScope(result.state);publishProgress(true);
                    if(result.state.status!="Ready")continue;
                    names=std::move(result.names);
                    if(onlyCharacter.empty()&&characterFilter.empty())linked.bindings=FindLinked(a.id).bindings;
                }
                // Only exact admitted targets enter a manual combined request.
                // A filtered Items refresh is still full storage demand for
                // those targets, not consent to retrieve any other character.
                std::vector<CharacterIdentity::Address> addresses;
                if(!automatic&&(onlyScope.empty()||onlyScope=="Items")&&summaryPermissions){
                    for(const auto& name:names){
                        if((!onlyCharacter.empty()&&onlyCharacter!=name)||!characterFilter.Matches(a.id,name))continue;
                        checkCurrent();
                        if(auto address=EnsureCharacterAddress(linked,name);address&&characterFilter.Accepts(*address))
                            addresses.push_back(*address);
                    }
                }
                if(!automatic&&CharacterBatch::FullManualStorageBatch(onlyScope.empty()||onlyScope=="Items",
                    summaryPermissions,addresses.size())){
                    for(size_t i=0;i<addresses.size();i+=CharacterBatch::Limit){
                        const auto end=std::min(i+CharacterBatch::Limit,addresses.size());
                        retrieve(std::vector<CharacterIdentity::Address>(addresses.begin()+i,addresses.begin()+end),{});
                    }
                }else for(const auto& ch:names){
                    targeted(ch,true);targeted(ch,false);
                }
            }
        }
        // Resolve names in bounded batches. Missing metadata cannot discard verified slots.
        SetActiveScope("Resolving item and currency metadata");
        publishProgress(true);
        auto cached=Read(root);
        for(const auto& [id,meta]:cached.metadata)if(meta.complete&&cached.flags.count(id))ids.erase(id);
        
        if(currencyMetadataNeeded){
            std::set<uint32_t> currencies;
            for(const auto& w:cached.wallet)if(!w.iconKnown)currencies.insert(w.id);
            if(!currencies.empty())try{
                RefreshCurrencyDefinitions(root,currencies);
            }catch(const Background::Cancelled&){throw;}catch(...){Background::Checkpoint();}
        }
        std::vector<uint32_t> batch;
        size_t metadataDone=0;const auto metadataTotal=ids.size();
        auto flush=[&]{
            if(batch.empty())return;
            SetActiveScope("Item metadata "+std::to_string(metadataDone)+"/"+std::to_string(metadataTotal));
            try{GW2API::EnrichInventoryItems(batch,!automatic);}
            catch(const Background::Cancelled&){throw;}catch(...){Background::Checkpoint();}
            metadataDone+=batch.size();batch.clear();publishProgress();
        };
        for(auto id:ids){Background::Checkpoint();if(batch.size()==RefreshEngine::PublicBulkIdLimit)flush();batch.push_back(id);}flush();
        {std::lock_guard<std::mutex> gate(credentialMutex);
        Publish("Refresh finished. Check individual storage status for failures or stale data.");}
        RefreshStatus::Finish(receipt,fullSync?complete:statisticsCommitted);
    },std::move(pending),epoch,receipt);
}
std::string Active(const View& v,const std::string& ch){
    if(ch.empty())return {};std::string result;
    for(const auto& a:v.accounts){auto it=v.inventory.rosters.find(a.id);
        if(it!=v.inventory.rosters.end()&&it->second.count(ch)){if(!result.empty())return {};result=a.id;}}
    return result;
}
}
std::vector<LinkedAccount> Linked(){
    auto v=Snapshot();std::vector<LinkedAccount> out;const auto gen=v->credentialEpoch;
    if(gen!=registryGeneration.load())return out;
    for(const auto& a:v->accounts){
        if(v->blockedCredentials.count(a.id))continue;
        LinkedAccount row;row.id=a.id;row.name=a.name;row.label=a.label;row.permissions=a.permissions;row.generation=gen;
        const auto bindings=v->bindings.find(a.id);
        if(bindings!=v->bindings.end())row.bindings=bindings->second;
        const auto it=v->inventory.rosters.find(a.id);
        if(it!=v->inventory.rosters.end()){row.rosterKnown=true;row.characters=it->second;}
        out.push_back(std::move(row));
    }
    return out;
}
void SyncAccountStorage(uint64_t epoch,RefreshStatus::Receipt receipt){
    const auto v=Snapshot();
    if(v->credentialEpoch!=epoch||v->accounts.empty()){RefreshStatus::Finish(receipt,false);return;}
    // Character summaries already own both character storage fields.
    Refresh(v->accounts,epoch,{},false,{},{},true,false,true,receipt,StorageUse::Inventory,true);
}
AccountScope::Revision SelectionRevision(){
    return {registryGeneration.load(),inventoryGeneration.load(),0,registryReady.load()};
}
AccountScope::Registry BrowsingRegistry(){
    AccountScope::Registry result;
    const auto v=Snapshot();
    if(!registryReady.load()||v->credentialEpoch!=registryGeneration.load())return result;
    result.available=true;
    for(const auto& a:v->accounts)if(!v->blockedCredentials.count(a.id))
        result.accounts.push_back({a.id,a.name});
    return result;
}
std::vector<std::string> LinkedAccountIds(){
    const auto source=Snapshot();
    const auto epoch=source->credentialEpoch;
    std::vector<std::string> ids;
    if(epoch!=registryGeneration.load())return ids;
    ids.reserve(source->accounts.size());
    for(const auto& account:source->accounts)
        if(!source->blockedCredentials.count(account.id))ids.push_back(account.id);
    if(epoch!=registryGeneration.load())ids.clear();
    return ids;
}
std::size_t LinkedCount(){
    const auto v=Snapshot();
    if(v->credentialEpoch!=registryGeneration.load())return 0;
    return static_cast<std::size_t>(std::count_if(v->accounts.begin(),v->accounts.end(),
        [&](const auto& a){return !v->blockedCredentials.count(a.id);}));
}
std::string EffectiveBrowsingAccount(const std::string& selected){
    // Reuse only a result qualified by the same locked publication. A
    // credential mutation may invalidate the publication independently of
    // viewMutex, so also check readiness and epoch after obtaining the result.
    std::lock_guard<std::mutex> lock(viewMutex);
    const auto epoch=registryGeneration.load();
    if(!registryReady.load()||view->credentialEpoch!=epoch){effectiveSelection.Reset();return {};}
    const auto& result=effectiveSelection.Resolve({epoch,inventoryGeneration.load(),0,true},
        selected,view->accounts,[&](const auto& id){return view->blockedCredentials.count(id)!=0;});
    if(!registryReady.load()||registryGeneration.load()!=epoch){effectiveSelection.Reset();return {};}
    return result;
}
LinkedAccount FindLinked(const std::string& id){
    for(auto& a:Linked())if(a.id==id)return std::move(a);
    return {};
}
bool Ready(){return registryReady.load();}
std::optional<CharacterIdentity::Address> ResolveCharacterAddress(const std::string& account,const std::string& name){
    const auto v=Snapshot();const auto it=v->bindings.find(account);
    if(it==v->bindings.end())return std::nullopt;
    const auto roster=v->inventory.rosters.find(account);
    if(roster==v->inventory.rosters.end()||!roster->second.count(name))return std::nullopt;
    const auto binding=it->second.find(name);
    if(binding==it->second.end())return std::nullopt;
    return CharacterIdentity::Address{account,name,binding->second,v->credentialEpoch};
}
std::optional<CharacterIdentity::Address> ResolveCharacterAddress(const CharacterIdentity::Ref& ref){
    const auto v=Snapshot();const auto it=v->bindings.find(ref.account);
    if(!ref.Valid()||it==v->bindings.end())return std::nullopt;
    const auto roster=v->inventory.rosters.find(ref.account);
    if(roster==v->inventory.rosters.end())return std::nullopt;
    for(const auto& [name,b]:it->second)if(b.id==ref.id&&roster->second.count(name))
        return CharacterIdentity::Address{ref.account,name,b,v->credentialEpoch};
    return std::nullopt;
}
std::optional<CharacterIdentity::Address> ResolveObservedCharacter(const std::string& name){
    const auto v=Snapshot();const auto account=Active(*v,name);
    if(account.empty())return std::nullopt;
    const auto it=v->bindings.find(account);
    if(it==v->bindings.end())return std::nullopt;
    const auto b=it->second.find(name);
    if(b==it->second.end())return std::nullopt;
    return CharacterIdentity::Address{account,name,b->second,v->credentialEpoch};
}
CharacterIdentity::Bindings ObservedCharacterBindings(const CharacterIdentity::Address& active,std::size_t maximum){
    const auto revision=SelectionRevision();
    const auto v=Snapshot();
    const auto epoch=revision.credentials;
    if(!revision.ready||!epoch||v->credentialEpoch!=epoch||active.credentialGeneration!=epoch||
       Active(*v,active.name)!=active.account)return {};
    const auto roster=v->inventory.rosters.find(active.account);
    const auto bindings=v->bindings.find(active.account);
    if(roster==v->inventory.rosters.end()||bindings==v->bindings.end()||
       roster->second.size()>maximum||!CharacterIdentity::AdmittedBinding(bindings->second,active.name,active.binding))return {};
    CharacterIdentity::Bindings result;
    for(const auto& name:roster->second){
        const auto binding=bindings->second.find(name);
        if(binding!=bindings->second.end()&&Active(*v,name)==active.account)
            result.emplace(name,binding->second);
    }
    if(!(SelectionRevision()==revision))return {};
    return result;
}
std::optional<CharacterIdentity::Address> ResolveCharacterEvidence(const std::string& account,const CharacterIdentity::Evidence& evidence){
    const auto v=Snapshot();const View::IdentitySummary* match=nullptr;CharacterIdentity::Id id=0;
    for(const auto& [ref,r]:v->identityRecords)if(ref.account==account&&r.evidence==evidence){
        if(match)return std::nullopt;match=&r;id=ref.id;
    }
    if(!match||!match->present)return std::nullopt;
    const auto bindings=v->bindings.find(account);
    const auto roster=v->inventory.rosters.find(account);
    if(bindings==v->bindings.end()||roster==v->inventory.rosters.end()||!roster->second.count(match->name))return std::nullopt;
    const auto b=bindings->second.find(match->name);
    if(b==bindings->second.end()||b->second.id!=id||!(b->second.evidence==evidence))return std::nullopt;
    return CharacterIdentity::Address{account,match->name,b->second,v->credentialEpoch};
}
bool CharacterReferenceRetired(const CharacterIdentity::Ref& ref,const CharacterIdentity::Evidence& evidence){
    const auto v=Snapshot();const auto it=v->identityRecords.find(ref);
    return it!=v->identityRecords.end()&&it->second.evidence==evidence&&!it->second.present;
}
bool CharacterAccountLinked(const std::string& account){
    const auto v=Snapshot();
    return std::any_of(v->accounts.begin(),v->accounts.end(),[&](const auto& a){return a.id==account;});
}
void AdoptPendingLoginHistory(){
    std::lock_guard<std::mutex> gate(credentialMutex);
    std::lock_guard<std::mutex> activity(CharacterActivity::Mutex());
    for(const auto& [account,state]:identityStates)
        if(!identityRosterBlocked.count(account))CharacterActivity::State().AdoptPortableHistory(state);
}
CharacterOrder::RanksByRef CustomOrderRanks(){return OrderSnapshot()->ranks;}
uint64_t CustomOrderRevision(){return customOrderRevision.load();}
bool StageCustomOrder(const CharacterOrder::PortableRanks& records){
    if(records.empty())return true;
    try{
        std::lock_guard<std::mutex> gate(credentialMutex);
        if(root.empty())return false;
        std::filesystem::create_directories(AccountPath().parent_path());
        auto next=CharacterIdentity::EditRegistryProjection(AccountPath(),Database::Connection::OpenMode::Create,
            [&](Database::Connection& db){
                CharacterOrder::StageRanks(db,records);
                for(const auto& [account,state]:identityStates)
                    if(!identityRosterBlocked.count(account))CharacterOrder::AdoptRanks(db,state);
                return true;
            },[](Database::Connection& db){return std::make_shared<CharacterOrder::OrderProjection>(CharacterOrder::ReadOrder(db));});
        if(!next)return false;
        PublishOrder(std::move(*next));return true;
    }catch(...){return false;}
}
bool SaveCustomOrder(const std::string& account,const std::vector<CharacterIdentity::Address>& ordered){
    try{
        std::lock_guard<std::mutex> gate(credentialMutex);
        const auto state=identityStates.find(account);
        if(state==identityStates.end()||identityRosterBlocked.count(account)||ordered.empty())return false;
        const auto epoch=registryGeneration.load();
        std::vector<CharacterIdentity::Ref> refs;
        for(const auto& address:ordered){
            if(address.account!=account||!CharacterIdentity::Matches(state->second,address,epoch))return false;
            refs.push_back(address.Reference());
        }
        auto next=CharacterIdentity::EditRegistryProjection(AccountPath(),Database::Connection::OpenMode::Existing,
            [&](Database::Connection& db){
                if(!CharacterOrder::Reorder(db,account,refs))return false;
                return true;
            },[](Database::Connection& db){return std::make_shared<CharacterOrder::OrderProjection>(CharacterOrder::ReadOrder(db));});
        if(!next)return false;
        PublishOrder(std::move(*next));return true;
    }catch(...){return false;}
}
PetOwnership::Collection CharacterPets(const CharacterIdentity::Ref& ref){
    const auto snapshot=PetSnapshot();const auto found=snapshot->find(ref);
    return found==snapshot->end()?PetOwnership::Collection{}:found->second;
}
void OverlayCurrentPetOwnership(const CharacterIdentity::Address& address,PetOwnership::Collection& collection){
    if(!LiveHost::HasCapability(GWL_CAP_RANGER_PETS))return;
    const auto sample=LiveHost::CurrentGameplay();
    if(!sample||!CharacterIdentity::SameAddress(address,sample->address))return;
    std::lock_guard<std::mutex> lock(livePetsMutex);
    livePetRows.Overlay(collection,sample->wire,std::chrono::steady_clock::now());
}
bool StagePetOwnership(const PetOwnership::PortablePets& records){
    if(records.empty())return true;
    try{
        std::lock_guard<std::mutex> gate(credentialMutex);
        if(root.empty())return false;
        std::filesystem::create_directories(AccountPath().parent_path());
        auto next=CharacterIdentity::EditRegistryProjection(AccountPath(),Database::Connection::OpenMode::Create,
            [&](Database::Connection& db){
                PetOwnership::Stage(db,records);
                for(const auto& [account,state]:identityStates)
                    if(!identityRosterBlocked.count(account))PetOwnership::AdoptPortable(db,state);
                return true;
            },[](Database::Connection& db){return std::make_shared<PetOwnership::Projection>(PetOwnership::Read(db));});
        if(!next)return false;
        PublishPets(std::move(*next));return true;
    }catch(...){return false;}
}
bool SetCharacterPetOwnership(const CharacterIdentity::Address& address,uint32_t pet,PetOwnership::Manual manual){
    try{return CommitIfCharacterCurrent(FindLinked(address.account),address,[&]{
        auto next=CharacterIdentity::EditRegistryProjection(AccountPath(),Database::Connection::OpenMode::Existing,
            [&](Database::Connection& db){
                if(!PetOwnership::SetManual(db,address.Reference(),pet,manual))return false;
                return true;
            },[](Database::Connection& db){return std::make_shared<PetOwnership::Projection>(PetOwnership::Read(db));});
        if(!next)return false;
        PublishPets(std::move(*next));return true;
    });}catch(...){return false;}
}
bool RecordCommittedPets(const CharacterIdentity::Address& address,const std::set<uint32_t>& pets,const std::function<bool()>& stillCurrent){
    if(stillCurrent&&!stillCurrent())return false;
    if(address.binding.evidence.profession!="Ranger"||pets.empty())return true;
    const auto existing=CharacterPets(address.Reference());
    if(std::all_of(pets.begin(),pets.end(),[&](uint32_t id){return PetOwnership::Get(existing,id).observed;}))return true;
    try{
        auto next=CharacterIdentity::EditRegistryProjection(AccountPath(),Database::Connection::OpenMode::Existing,
            [&](Database::Connection& db){
                if(stillCurrent&&!stillCurrent())return false;
                if(!PetOwnership::Observe(db,address.Reference(),pets))return false;
                return !stillCurrent||stillCurrent();
            },[](Database::Connection& db){return std::make_shared<PetOwnership::Projection>(PetOwnership::Read(db));});
        if(!next)return false;
        PublishPets(std::move(*next));return true;
    }catch(...){return false;}
}
CharacterLoadout::Choice ExpectedLoadout(const CharacterIdentity::Ref& ref){return PreferenceSnapshot()->Get(ref);}
uint64_t LoadoutPreferenceRevision(){return loadoutPreferenceRevision.load();}
bool StageLoadoutPreferences(const CharacterLoadout::PortableChoices& records){
    if(records.empty())return true;
    try{
        std::lock_guard<std::mutex> gate(credentialMutex);
        if(root.empty())return false;
        std::filesystem::create_directories(AccountPath().parent_path());
        auto next=CharacterIdentity::EditRegistryProjection(AccountPath(),Database::Connection::OpenMode::Create,
            [&](Database::Connection& db){
                CharacterLoadout::Stage(db,records);
                for(const auto& [account,state]:identityStates)
                    if(!identityRosterBlocked.count(account))CharacterLoadout::AdoptPortable(db,state);
                return true;
            },[](Database::Connection& db){return std::make_shared<CharacterLoadout::Projection>(CharacterLoadout::ReadProjection(db));});
        if(!next)return false;
        PublishPreferences(std::move(*next));return true;
    }catch(...){return false;}
}
bool SetExpectedLoadout(const CharacterIdentity::Address& address,const CharacterLoadout::Choice& choice){
    try{return CommitIfCharacterCurrent(FindLinked(address.account),address,[&]{
        auto next=CharacterIdentity::EditRegistryProjection(AccountPath(),Database::Connection::OpenMode::Existing,
            [&](Database::Connection& db){
                if(!CharacterLoadout::SaveChoice(db,address.Reference(),choice))return false;
                return true;
            },[](Database::Connection& db){return std::make_shared<CharacterLoadout::Projection>(CharacterLoadout::ReadProjection(db));});
        if(!next)return false;
        PublishPreferences(std::move(*next));return true;
    });}catch(...){return false;}
}
CharacterLoadout::PortableChoices RecoverableLoadoutPreferences(const CharacterIdentity::Address& address){
    CharacterLoadout::PortableChoices out;
    const auto current=ResolveCharacterAddress(address.Reference());
    if(!current||current->binding!=address.binding||current->name!=address.name)return out;
    const auto v=Snapshot();const auto aliases=v->aliases.find(address.Reference());
    const auto preferences=PreferenceSnapshot();
    for(const auto& record:preferences->pending)if(record.account==address.account){
        if(record.HasEvidence()?record.evidence==address.binding.evidence:
           (record.name==address.name||(aliases!=v->aliases.end()&&aliases->second.count(record.name))))
            out.insert(record);
    }
    return out;
}
bool RecoverLoadoutPreference(const CharacterIdentity::Address& address,const CharacterLoadout::PortableChoice& record){
    try{return CommitIfCharacterCurrent(FindLinked(address.account),address,[&]{
        auto next=CharacterIdentity::EditRegistryProjection(AccountPath(),Database::Connection::OpenMode::Existing,
            [&](Database::Connection& db){
                const auto it=identityStates.find(address.account);
                if(it==identityStates.end()||!CharacterLoadout::Recover(db,it->second,address.Reference(),record))return false;
                return true;
            },[](Database::Connection& db){return std::make_shared<CharacterLoadout::Projection>(CharacterLoadout::ReadProjection(db));});
        if(!next)return false;
        PublishPreferences(std::move(*next));return true;
    });}catch(...){return false;}
}
bool Current(const LinkedAccount& a){
    if(a.id.empty()||a.generation!=registryGeneration.load())return false;
    auto v=Snapshot();
    return v->credentialEpoch==a.generation&&!v->blockedCredentials.count(a.id)&&std::any_of(v->accounts.begin(),v->accounts.end(),[&](const Account& b){return b.id==a.id;});
}
bool CommitIfCurrent(const LinkedAccount& a,const std::function<bool()>& commit){
    return AccountCommit::Run(credentialMutex,[&]{return !Background::Workers().Stopping()&&Current(a);},commit);
}
bool CommitIfCurrent(const std::vector<LinkedAccount>& accounts,const std::function<bool()>& commit){
    return AccountCommit::Run(credentialMutex,[&]{
        return !Background::Workers().Stopping()&&!accounts.empty()&&
            std::all_of(accounts.begin(),accounts.end(),[](const auto& a){return Current(a);});
    },commit);
}
// Caller holds the credential gate; private roster names cannot establish
// proof independently of the last adopted durable registry roster.
std::optional<std::set<std::string>> QualifiedRoster(const std::string& account){
    const auto proof=verifiedRosters.find(account);
    if(proof==verifiedRosters.end()||identityRosterBlocked.count(account))return std::nullopt;
    const auto names=ReadRoster(root,account,proof->second.success);
    return CharacterIdentity::RosterMatches(proof->second,names,proof->second.success)?names:std::nullopt;
}
bool CommitIfCharacterCurrent(const LinkedAccount& a,const CharacterIdentity::Address& address,const std::function<bool()>& commit){
    return CommitIfCurrent(a,[&]{
        const auto it=identityStates.find(a.id);
        if(identityRosterBlocked.count(a.id)||it==identityStates.end()||
           !CharacterIdentity::Matches(it->second,address,a.generation))return false;
        const auto names=QualifiedRoster(a.id);
        return names&&names->count(address.name)&&commit();
    });
}
std::optional<CharacterIdentity::Address> EnsureCharacterAddress(const LinkedAccount& a,const std::string& name){
    std::optional<CharacterIdentity::Address> address;
    const auto admitted=a.bindings.find(name);
    auto capture=[&]{
        address.reset();
        return CommitIfCurrent(a,[&]{
            const auto it=identityStates.find(a.id);
            if(identityRosterBlocked.count(a.id)||it==identityStates.end())return false;
            const auto names=QualifiedRoster(a.id);
            if(!names||!names->count(name))return false;
            address=CharacterIdentity::Capture(it->second,name,a.generation);
            return address.has_value();
        });
    };
    try{
        // Discovery can establish a future target but must never authorize
        // work admitted without an exact binding. Whole-roster callers take
        // a new admission snapshot after their verified roster operation.
        if(admitted==a.bindings.end())return std::nullopt;
        if(!capture()||!CharacterIdentity::AdmittedBinding(a.bindings,name,address->binding))return std::nullopt;
        return address;
    }catch(...){return std::nullopt;}
}
// The old address must become unusable before recovery discovers a new
// owner. Failed transport by itself is not conflicting identity evidence.
static bool IsolateCharacterAddress(const LinkedAccount& a,const CharacterIdentity::Address& address,
                                    const CharacterIdentity::Evidence& observed){
    try{return CommitIfCharacterCurrent(a,address,[&]{
        const auto names=QualifiedRoster(a.id);
        if(!names)return false;
        const auto& state=identityStates.at(a.id);
        const auto updated=CharacterIdentity::WithRegistry(AccountPath(),Database::Connection::OpenMode::Existing,
            [&](Database::Connection& db){return CharacterIdentity::Commit(db,a.id,state.revision,*names,{{address.name,observed}});});
        if(!updated||!*updated)return false;
        const bool adopted=AdoptIdentity(updated->next,VerifiedRegistryRoster(a.id));
        Publish("",false);return adopted;
    });}catch(...){return false;}
}
bool RecordIdentityObservation(const LinkedAccount& a,const CharacterIdentity::Address& address,
    const std::string& created,const std::string& profession,const std::string& race,
    std::chrono::steady_clock::time_point retrieved,const Json* observation,int64_t observedUs,bool combined){
    if(retrieved==std::chrono::steady_clock::time_point{})retrieved=std::chrono::steady_clock::now();
    const auto evidence=CharacterIdentity::Normalize({created,profession,race});
    if(evidence&&*evidence==address.binding.evidence)
        return CommitIfCharacterCurrent(a,address,[&]{
            identityProofs[{a.id,address.name}]={address.binding,a.generation,retrieved};
            if(observation)(void)Cache::PrivateObservations::CaptureCharacter(root,address,*observation,observedUs,combined);
            return true;
        });
    if(IsolateCharacterAddress(a,address,evidence.value_or(CharacterIdentity::Evidence{})))
        (void)FetchRoster(a,true,false);
    return false;
}
void RecoverCharacterAddress(const LinkedAccount& a,const CharacterIdentity::Address& address){
    // Preserve the existing recovery cooldown, but a verified 404 must
    // immediately fence the stale address even when recovery is cooling down.
    try{
        if(!IsolateCharacterAddress(a,address,{}))return;
        const bool due=CommitIfCurrent(a,[&]{
            const auto now=std::chrono::steady_clock::now();
            auto& last=identityRecoveryAttempts[a.id];
            if(now-last<std::chrono::seconds(120))return false;
            last=now;return true;
        });
        if(due)(void)FetchRoster(a,false,true);
    }catch(...){}
}
bool VerifyCharacterAddress(const LinkedAccount& a,const CharacterIdentity::Address& address,
    Skinventory::HttpDisposition* disposition,std::string* failure){
    using D=Skinventory::HttpDisposition;
    using Check=CharacterBatch::IdentityCheck;
    if(disposition)*disposition=D::Unspecified;
    if(failure)*failure="Character identity not verified";
    const auto fail=[&](const std::string& reason,D outcome){
        if(failure)*failure=reason;
        if(disposition)*disposition=outcome;
        return false;
    };
    const auto describe=[&](const Result& r){
        if(r.Neutral())return std::string("Request deferred");
        if(r.timedOut)return std::string("Character identity request timed out");
        if(r.malformed)return std::string("Character identity response decoding failed");
        if(r.disposition==D::SetupFailure)return std::string("Character identity local transport setup failed");
        return std::string("Character identity: ")+AccountTransport::Error(r.status);
    };
    try{
        bool recent=false;
        if(!CommitIfCharacterCurrent(a,address,[&]{
            const auto it=identityProofs.find({a.id,address.name});
            recent=it!=identityProofs.end()&&it->second.generation==a.generation&&
                it->second.binding==address.binding&&
                std::chrono::steady_clock::now()-it->second.retrieved<std::chrono::seconds(30);
            return true;
        }))return fail("Character roster changed",D::Cancelled);
        if(recent)return true;
        auto response=Request(a,"/v2/characters/"+Encode(address.name)+"/core",{"characters"},"Cache-Control: no-cache\r\n");
        if(disposition)*disposition=response.disposition;
        if(response.Neutral())return fail("Request deferred",response.disposition);
        if(response.status==404){
            RecoverCharacterAddress(a,address);
            return fail("Character identity: HTTP 404",response.disposition);
        }
        const auto check=response?CharacterBatch::CheckIdentity(response.data,address.name,address.binding.evidence):Check::Missing;
        const auto admit=[&](const Json& row,const Result& source,bool combined){
            const auto evidence=CharacterBatch::Evidence(row);
            if(!evidence)return false;
            return RecordIdentityObservation(a,address,evidence->created,evidence->profession,evidence->race,
                {},combined?nullptr:&row,source.observedUs,combined);
        };
        if(check==Check::Match)
            return admit(response.data,response,false)||fail("Character roster changed",D::Cancelled);
        if(check==Check::Conflict){
            // Preserve the existing conflict fence, including a response for
            // the wrong name. Only a matching name may supply its fingerprint.
            const auto named=response.data.value("name",std::string{})==address.name;
            const auto evidence=named?CharacterBatch::Evidence(response.data):std::nullopt;
            if(evidence)(void)RecordIdentityObservation(a,address,evidence->created,evidence->profession,evidence->race);
            else (void)RecordIdentityObservation(a,address,{},{},{});
            return fail("Character identity evidence changed",response.disposition);
        }
        // A bounded alternate already used by roster discovery. Never retry
        // rate limits, timeouts, cancellation, authentication or server errors.
        // Both sources must satisfy the identical identity and commit gate.
        if(a.permissions.count("characters")&&
           CharacterBatch::IdentityRepairAllowed(response.status,response.malformed,check,response.Neutral())){
            if(!CommitIfCharacterCurrent(a,address,[]{return true;}))
                return fail("Character roster changed",D::Cancelled);
            const auto alternate=Request(a,CharacterBatch::Path({address.name},Encode),{"characters"},
                "Cache-Control: no-cache\r\n",true);
            if(alternate.Neutral())return fail("Request deferred",alternate.disposition);
            if(alternate){
                const auto indexed=CharacterBatch::Index({address.name},alternate.data);
                if(indexed&&indexed->count(address.name)){
                    const auto& row=indexed->at(address.name);
                    const auto alternativeCheck=CharacterBatch::CheckIdentity(row,address.name,address.binding.evidence);
                    if(alternativeCheck==Check::Match)
                        return admit(row,alternate,true)||fail("Character roster changed",D::Cancelled);
                    if(alternativeCheck==Check::Conflict){
                        const auto evidence=CharacterBatch::Evidence(row);
                        if(evidence)(void)RecordIdentityObservation(a,address,evidence->created,evidence->profession,evidence->race);
                        return fail("Character identity evidence changed",alternate.disposition);
                    }
                }
            }
            // An incomplete successful primary retains its original
            // structural rejection when no independently valid repair exists.
            if(response||response.malformed)(void)RecordIdentityObservation(a,address,{},{},{});
            if(!alternate)return fail(describe(alternate),alternate.disposition);
            return fail("Character identity response incomplete",alternate.disposition);
        }
        return fail(describe(response),response.disposition);
    }catch(...){return fail("Character identity verification failed",D::Unspecified);}
}
Result Request(const LinkedAccount& a,const std::string& path,const std::vector<std::string>& permissions,const std::string& headers,bool allowPartial,const Skinventory::HttpClient::Cancellation& cancelled){
    using D=Skinventory::HttpDisposition;
    if(!Current(a))return {0,{},"Account changed",false,0,D::Cancelled};
    for(const auto& p:permissions)if(!a.permissions.count(p))return {403,{},"Missing API permission: "+p};
    std::unique_lock<std::mutex> lock(credentialMutex);
    if(!Current(a))return {0,{},"Account changed",false,0,D::Cancelled};
    Secret key(Key(a.id));lock.unlock();
    if(key.value.empty())return {401,{},"API key unavailable"};
    const auto observedUs=Cache::ObservationTime();
    auto r=ArenaNet::Get(path,key.value,headers,cancelled);
    if(cancelled&&cancelled())return {0,{},"Cancelled",false,0,D::Cancelled,r.attempted};
    if(Background::Workers().Stopping())return {0,{},"Cancelled",false,0,D::Cancelled,r.attempted};
    if(!Current(a))return {0,{},"Account changed",false,0,D::Cancelled,r.attempted};
    if(!CharacterBatch::AcceptStatus(r.status_code,allowPartial))
        return {r.status_code,{},Error(r),false,0,r.disposition,r.attempted,r.timedOut};
    try{
        auto parsed=Untrusted::Parse(r.body,Untrusted::PublicApi);
        if(Background::Workers().Stopping())return {0,{},"Cancelled",false,0,D::Cancelled,r.attempted};
        if(!Current(a))return {0,{},"Account changed",false,0,D::Cancelled,r.attempted};
        return {200,std::move(parsed),{},false,observedUs,r.disposition,r.attempted};
    }catch(...){return {0,{},"Invalid API response",true,0,r.disposition,r.attempted};}
}
Result Request(const std::string& id,const std::string& path,const std::vector<std::string>& permissions){
    for(const auto& a:Linked())if(a.id==id)return Request(a,path,permissions);
    return {401,{},"No linked account"};
}
void RecordVerifiedWardrobe(const std::string& account,const Json& data,int64_t stamp){
    namespace P=Cache::PrivateObservations;
    if(P::CaptureAccountCollection(root,account,P::VerifiedSkinOwnership.field,data,stamp)){
        try{Publish("",false);}catch(const std::exception&){}
    }
}
PrivateAccountAcquisition::Start RequestPrivateAccountData(const std::string& selectedAccount,uint64_t epoch,bool manual,
        std::shared_ptr<PrivateAccountAcquisition::CollectionRun> run,RefreshStatus::Receipt receipt){
    namespace A=PrivateAccountAcquisition;
    namespace P=Cache::PrivateObservations;
    if(!run||!run->visible.load()||!AutoRefreshPolicy::AllowRequest(manual)||
        Background::Workers().Stopping())return A::Start::Unavailable;
    if(!Ready()||busy.load())return A::Start::Deferred;
    const auto admitted=Snapshot();
    if(admitted->credentialEpoch!=epoch)return A::Start::Deferred;
    // Plan only against the immutable account facts, then recheck the exact
    // durable observation on the worker. No per-endpoint thread or render SQL.
    using Work=std::pair<LinkedAccount,std::vector<const A::Endpoint*>>;
    std::vector<Work> work;
    const auto now=Now();
    for(const auto& account:admitted->accounts){
        if((!selectedAccount.empty()&&account.id!=selectedAccount)||admitted->blockedCredentials.count(account.id))continue;
        LinkedAccount credential;credential.id=account.id;credential.name=account.name;
        credential.permissions=account.permissions;credential.generation=epoch;
        std::vector<const A::Endpoint*> endpoints;
        const auto facts=admitted->inventory.accountFacts.find(account.id);
        for(const auto& endpoint:A::Endpoints){
            if(!endpoint.collectionFact||!A::Permitted(endpoint,credential.permissions))continue;
            P::AccountObservationStamp prior;
            if(facts!=admitted->inventory.accountFacts.end()){
                const auto fact=facts->second.find(endpoint.collectionFact);
                if(fact!=facts->second.end())prior.observedUs=fact->second.observedUs;
            }
            if(A::Due(endpoint,account.id,prior,0,now,manual))endpoints.push_back(&endpoint);
        }
        if(!endpoints.empty())work.emplace_back(std::move(credential),std::move(endpoints));
    }
    if(work.empty()){
        if(run->fullSync){RefreshStatus::Finish(receipt,true);return A::Start::Started;}
        return A::Start::Unavailable;
    }
    const bool launched=Launch([work=std::move(work),epoch,manual,run,receipt,authorization=AlterEgo::AutoRefreshPolicy::Admission{}]{
        const AlterEgo::AutoRefreshPolicy::Dispatch dispatch(authorization,manual);
        ApiActivity::ReasonScope reason(manual?ApiActivity::Reason::Manual:ApiActivity::Reason::Visible);
        bool changed=false,stop=false;unsigned failures=0;
        const auto demand=[&]{return run->visible.load()&&AutoRefreshPolicy::AllowRequest(manual);};
        for(const auto& entry:work){
            const auto& credential=entry.first;
            const auto alive=[&]{return !Background::Workers().Stopping()&&Current(credential);};
            for(const auto* endpoint:entry.second){
                if(!alive()||!demand()){stop=true;break;}
                const auto claim=privateAccountAdmission.Claim({credential.id,credential.generation,endpoint->field},Now(),manual);
                if(!claim){run->deferred=true;continue;}
                const auto read=[&]{
                    std::lock_guard<std::mutex> lock(Cache::AccountCacheMutex());
                    const auto path=Storage::Paths(root).AccountCache();
                    if(!std::filesystem::exists(path))return P::AccountObservationStamp{};
                    return Cache::WithAccountCache(path,Database::Connection::OpenMode::Existing,[&](Database::Connection& db){
                        return P::ReadAccountObservationStamp(db,credential.id,endpoint->field,A::Source(*endpoint));
                    });
                };
                int status=0;
                const auto fetch=[&](const A::Endpoint& e){
                    SetActiveScope("Collections / "+std::string(e.field));
                    const auto result=Request(credential,std::string("/v2/account/")+e.path,A::Permissions(e));
                    status=result.status;return result;
                };
                const auto commit=[&](const P::Fields& fields,int64_t stamp,std::optional<P::DailyCraftingEvidence> daily){
                    return CommitIfCurrent(credential,[&]{
                        if(!P::Write(root,credential.id,"",0,0,A::Source(*endpoint),stamp,fields,daily))return false;
                        if(run->fullSync&&std::string(endpoint->field)==P::VerifiedSkinOwnership.field){
                            std::unordered_set<uint32_t> ids;
                            for(const auto& value:fields.at(endpoint->field))ids.insert(static_cast<uint32_t>(value.number.value()));
                            if(!Skinventory::OwnedSkins::PublishVerified(root,credential.id,std::move(ids),stamp))++failures;
                        }
                        return true;
                    });
                };
                // Permission to retrieve is not a claim of prior live
                // qualification. Execute validates the actual authenticated
                // payload and publishes only a successful typed observation.
                const auto outcome=A::Execute(*endpoint,endpoint->liveQualified||endpoint->collectionFact!=nullptr,
                    credential.id,credential.permissions,manual,claim->failure,read,fetch,commit,alive,demand,Cache::ObservationTime);
                claim->Finish(outcome,Now());
                changed|=outcome==A::Outcome::Committed;
                if(outcome==A::Outcome::Failed)++failures;
                if(outcome==A::Outcome::Deferred)run->deferred=true;
                // Authentication rejection is scoped to this credential.
                // Transport cooldown and cancellation halt the batch.
                if(status==401)break;
                if(outcome==A::Outcome::Cancelled||outcome==A::Outcome::Deferred||
                    status==429||status>=500){stop=true;break;}
            }
            if(stop)break;
        }
        if(changed){
            std::lock_guard<std::mutex> gate(credentialMutex);
            if(registryGeneration.load()!=epoch||Background::Workers().Stopping())throw Background::Cancelled{};
            Publish("",false);
        }
        run->failures=failures;
        Message(failures?"Some collections could not be retrieved; verified data retained.":
            run->deferred?"Collection retrieval deferred.":"Collection retrieval finished.",
            failures?RefreshUI::State::Error:RefreshUI::State::Ready);
        RefreshStatus::Finish(receipt,run->fullSync?(!stop&&!failures&&!run->deferred&&changed):changed);
    },{},epoch,receipt);
    return launched?A::Start::Started:A::Start::Deferred;
}
// Shared storage publication: caller holds physicalMutex. Both targeted
// and combined responses go through the identical parsers and durable owner.
static PhysicalEquipmentResult PublishCharacterStorage(const LinkedAccount& a,
    const CharacterIdentity::Address& address,const std::string& scope,Result response,
    const CharacterActivity::Ticket& ticket,int64_t success,bool publish,
    std::set<uint32_t>* itemIds=nullptr,bool recordFailure=true){
    const CharacterActivity::Key k{a.id,address.name};
    auto& cache=scope=="Bags"?bagCache:physicalCache;
    PhysicalEquipmentResult result{std::move(response),ticket.started,success};
    if(result.response.Neutral()){
        CharacterActivity::Defer(k,scope,ticket);
        result.started=0;result.success=0;return result;
    }
    std::vector<Slot> slots;std::vector<BagContainer> bags;bool complete=false;
    std::optional<Cache::PrivateObservations::EquipmentValues> equipmentEvidence;
    if(result.response)try{
        if(scope=="Bags"){auto snapshot=ParseBags(result.response.data,a.id,address.name);slots=std::move(snapshot.slots);bags=std::move(snapshot.containers);}
        else{
            slots=ParseEquipment(result.response.data,a.id,address.name);
            // Extra field malformation cannot invalidate ordinary inventory evidence.
            if(result.response.observedUs>0)try{
                equipmentEvidence=Cache::PrivateObservations::ProjectEquipment(result.response.data.at("equipment"),false);
            }catch(const std::exception&){}
        }
        complete=true;
    }catch(...){}
    const auto cancel=[&](const char* reason){
        CharacterActivity::Cancel(k,scope,ticket);
        return PhysicalEquipmentResult{{0,{},reason},0,0};
    };
    if(Background::Workers().Stopping())return cancel("Cancelled");
    if(!complete&&!recordFailure){
        CharacterActivity::Cancel(k,scope,ticket);
        return result; // missing combined fields may be repaired by a targeted request
    }
    try{
        const bool accepted=CommitIfCharacterCurrent(a,address,[&]{
            ScopeState state{a.id,scope,address.name,complete?"Ready":
                (result.response?"Invalid or incomplete response":result.response.error),ticket.started,complete?result.success:0};
            // A false Record is an obsolete roster/attempt rejection. A
            // thrown transaction error for an admitted owner is a write failure.
            try{
                if(!Record(root,state,complete?&slots:nullptr,complete&&scope=="Bags"?&bags:nullptr,
                    &address,result.response.observedUs,equipmentEvidence?&*equipmentEvidence:nullptr,nullptr,
                    complete?result.response.observedUs:0))return false;
            }catch(const Background::Cancelled&){throw;}catch(...){
                if(Background::Workers().Stopping())return false;
                CharacterActivity::PersistenceFailure(k,scope,ticket);
                result.persistenceFailed=true;result.success=0;
                result.response={0,{},"Could not save verified data"};
                return true;
            }
            if(complete){
                CharacterActivity::Success(k,scope,ticket,result.success);
                result.inventoryCommitted=true;
                if(itemIds)CollectItemIds(*itemIds,slots,bags);
            }else{
                std::lock_guard<std::mutex> lock(CharacterActivity::Mutex());
                CharacterActivity::State().Failure(k,scope,ticket,state.status);
            }
            if(publish)Publish("",false);
            return true;
        });
        if(!accepted)return cancel("Account or character roster changed");
    }catch(...){
        if(result.inventoryCommitted){
            // The committed scope is still authoritative if later projection
            // publication failed; never roll back its activity watermark.
        }else return cancel("Account, character or publication changed");
    }
    if(result.inventoryCommitted)cache[k]={a.generation,result,std::chrono::steady_clock::now(),address.binding};
    else cache.erase(k);
    return result;
}
static PhysicalEquipmentResult RequestCharacterStorage(const LinkedAccount& a,const CharacterIdentity::Address& address,bool manual,bool bags,StorageUse use=StorageUse::Inventory){
    const std::string scope=bags?"Bags":"Equipment";
    const auto& character=address.name;
    using Clock=std::chrono::steady_clock;
    const auto queued=Clock::now();
    BrokerWork observed(a.generation,ScopeKey{a.id,scope,character});
    std::unique_lock<std::mutex> lock(physicalMutex,std::defer_lock);
    while(!lock.try_lock()){if(Background::Workers().Stopping())return {{0,{},"Cancelled"},0,0};std::this_thread::sleep_for(std::chrono::milliseconds(25));}
    if(Background::Workers().Stopping()||!Current(a))return {{0,{},"Account changed"},0,0};
    if(!CommitIfCharacterCurrent(a,address,[]{return true;}))return {{0,{},"Character roster changed"},0,0};
    if(!manual&&RetireAutomatic(a.id,scope,character,use)){
        PhysicalEquipmentResult result;result.coveredByLive=true;return result;
    }
    const CharacterActivity::Key k{a.id,character};
    auto& cache=bags?bagCache:physicalCache;
    const auto e=cache.find(k);
    if(e!=cache.end()&&e->second.epoch==a.generation&&e->second.binding==address.binding&&
       e->second.value.response&&e->second.value.inventoryCommitted&&
       (e->second.finished>=queued||(!manual&&Clock::now()-e->second.finished<std::chrono::seconds(15))))return e->second.value;
    if(Background::Workers().Stopping())return {{0,{},"Cancelled"},0,0};
    CharacterActivity::CancelOnShutdown attempts(k);
    observed.Start();
    CharacterActivity::Ticket ticket;
    if(!CommitIfCharacterCurrent(a,address,[&]{ticket=attempts.BeginScope(scope);return true;}))
        return {{0,{},"Character identity changed"},0,0};
    Skinventory::HttpDisposition identityDisposition{};
    std::string identityFailure;
    const bool verified=VerifyCharacterAddress(a,address,&identityDisposition,&identityFailure);
    if(verified&&CharacterActivity::CancelCoveredUnsent(manual,ticket,
        [&]{return RetireAutomatic(a.id,scope,character,use);},
        [&](const auto& unsent){CharacterActivity::Cancel(k,scope,unsent);})){
        PhysicalEquipmentResult result;result.coveredByLive=true;return result;
    }
    const AutoRefreshPolicy::BeforeSend needed([&]{return manual||!RetireAutomatic(a.id,scope,character,use);});
    auto r=verified?
        Request(a,"/v2/characters/"+Encode(character)+(bags?"/inventory":"/equipment?v=2024-04-01T00:00:00.000Z"),{"characters","inventories"}):
        Result{0,{},identityFailure,false,0,identityDisposition};
    if(needed.Retired()){
        CharacterActivity::Cancel(k,scope,ticket);
        PhysicalEquipmentResult result;result.coveredByLive=true;return result;
    }
    const auto started=r.observedUs/RefreshEngine::MicrosPerSecond;
    return PublishCharacterStorage(a,address,scope,std::move(r),ticket,started,true);
}
PhysicalEquipmentResult RequestPhysicalEquipment(const LinkedAccount& a,const CharacterIdentity::Address& address,bool manual){
    return RequestCharacterStorage(a,address,manual,false);
}
PhysicalEquipmentResult RequestCharacterBags(const LinkedAccount& a,const CharacterIdentity::Address& address,bool manual,StorageUse use){
    return RequestCharacterStorage(a,address,manual,true,use);
}
bool CharacterBagsApiDue(const CharacterIdentity::Address& address){
    const auto view=Snapshot();
    if(!CurrentPublishedIdentity(*view,address))return false;
    return ScopeDue(*view,address.account,"Bags",address.name);
}
CharacterSummaryResult RequestCharacterSummaries(const LinkedAccount& a,const std::vector<CharacterIdentity::Address>& addresses,
        const std::set<std::string>& originalDemand,bool requireOriginal,bool manual,
        const std::function<bool(const CharacterIdentity::Address&)>& admitDetails,
        const StorageSummaryAdmission* storage){
    CharacterSummaryResult out;
    if(storage&&!storage->authorized())return out;
    using Clock=std::chrono::steady_clock;
    struct Admission {
        CharacterIdentity::Address address;
        CharacterActivity::Ticket bags,physical;
        bool keepBags=false,keepPhysical=false;
        std::unique_ptr<BrokerWork> bagWork,physicalWork;
        ~Admission(){
            const CharacterActivity::Key key{address.account,address.name};
            if(!keepBags&&bags.serial)CharacterActivity::Cancel(key,"Bags",bags);
            if(!keepPhysical&&physical.serial)CharacterActivity::Cancel(key,"Equipment",physical);
        }
    };
    std::map<std::string,std::unique_ptr<Admission>> admitted;
    for(const auto& address:addresses){
        if(address.account!=a.id||address.credentialGeneration!=a.generation)continue;
        auto row=std::make_unique<Admission>();row->address=address;
        row->physicalWork=std::make_unique<BrokerWork>(a.generation,ScopeKey{a.id,"Equipment",address.name});
        admitted.emplace(address.name,std::move(row));
    }
    std::unique_lock<std::mutex> lock(physicalMutex,std::defer_lock);
    while(!lock.try_lock()){if(Background::Workers().Stopping())return out;std::this_thread::sleep_for(std::chrono::milliseconds(25));}
    if(!Current(a)||Background::Workers().Stopping())return out;
    std::vector<std::string> candidates;
    for(const auto& address:addresses)
        if(admitted.count(address.name)&&std::find(candidates.begin(),candidates.end(),address.name)==candidates.end())
            candidates.push_back(address.name);
    // Recheck exact identity and original demand AFTER acquiring the shared
    // broker. The callback is memory-only and issues the detail tickets at
    // admission, so their own attempt clocks do not mask original demand.
    const auto names=CharacterBatch::AdmitDispatch(candidates,originalDemand,requireOriginal,[&](const auto& name){
        auto& row=*admitted.at(name);
        return CommitIfCharacterCurrent(a,row.address,[&]{
            if(storage&&(!storage->authorized()||!storage->stillNeeded(row.address)))return false;
            if(!admitDetails(row.address))return false;
            const CharacterActivity::Key key{a.id,name};
            // Incidental bags in a full character response are not an
            // automatic reservation, success or failure for a covered scope.
            if(manual||storage||CharacterBagsApiDue(row.address)){
                row.bagWork=std::make_unique<BrokerWork>(a.generation,ScopeKey{a.id,"Bags",name});
                row.bags=CharacterActivity::Begin(key,"Bags");
            }
            row.physical=CharacterActivity::Begin(key,"Equipment");return true;
        });
    });
    const auto path=CharacterBatch::Path(names,Encode);
    if(path.empty())return out;
    for(const auto& name:names){
        auto& row=*admitted.at(name);
        if(!storage&&row.bags.serial&&CharacterActivity::CancelCoveredUnsent(manual,row.bags,
            [&]{return RetireAutomatic(a.id,"Bags",name);},
            [&](const auto& ticket){CharacterActivity::Cancel({a.id,name},"Bags",ticket);}))row.bagWork.reset();
        if(row.bagWork)row.bagWork->Start();
        row.physicalWork->Start();
    }
    out.dispatched.insert(names.begin(),names.end());
    const AutoRefreshPolicy::BeforeSend needed([&]{
        if(manual)return true;
        if(storage)return CharacterBatch::StorageSummaryStillNeeded(names,storage->authorized(),
            [&](const auto& name){return storage->stillNeeded(admitted.at(name)->address);});
        for(const auto& name:names){
            const auto coverage=LiveHost::ConfigurationCoverage(admitted.at(name)->address);
            if(!CharacterScopes::OpportunisticSummary(coverage.Automatic(CharacterScopes::All)))return false;
        }
        return true;
    });
    const Skinventory::HttpClient::Cancellation cancelled=storage?
        Skinventory::HttpClient::Cancellation([&]{return !storage->authorized();}):Skinventory::HttpClient::Cancellation{};
    auto response=Request(a,path,{"characters","builds","inventories"},"Cache-Control: no-cache\r\n",true,cancelled);
    if(needed.Retired()||(storage&&!storage->authorized())){out.dispatched.clear();return out;}
    out.status=response.status;out.error=response.error;out.stamp=response.observedUs/RefreshEngine::MicrosPerSecond;out.observedUs=response.observedUs;out.received=Clock::now();
    if(response.Neutral()){
        out.deferred=true;
        for(const auto& name:names){
            auto& row=*admitted.at(name);
            const CharacterActivity::Key key{a.id,name};
            if(row.bags.serial)CharacterActivity::Defer(key,"Bags",row.bags);
            CharacterActivity::Defer(key,"Equipment",row.physical);
        }
        return out;
    }
    if(Background::Workers().Stopping())return out;
    bool changed=false;
    const auto failStorage=[&]{
        for(const auto& name:names){
            auto& row=*admitted.at(name);
            PhysicalEquipmentResult bags;
            if(row.bags.serial)bags=PublishCharacterStorage(a,row.address,"Bags",response,row.bags,out.stamp,false);
            auto physical=PublishCharacterStorage(a,row.address,"Equipment",response,row.physical,out.stamp,false);
            row.keepBags=bags.started>0;row.keepPhysical=physical.started>0;changed=true;
        }
    };
    if(!response){
        // Do not turn a failed summary into a burst of narrow requests. A
        // rejected size/unsupported permission path may still be repaired.
        if(!CharacterBatch::SplitRequired(out.status)&&!CharacterBatch::NarrowFallback(out.status))
            failStorage();
    }else{
        auto indexed=CharacterBatch::Index(names,std::move(response.data));
        if(!indexed){
            out.status=0;out.error="Invalid combined character identity";
            if(!storage)return out; // preserve existing character/manual owner behavior
            // An actually attempted automatic storage summary with an
            // untrustworthy envelope is a failed retrieval, not an unsent
            // reservation. Keep previous facts and use ordinary cooldown.
            response.status=0;response.error=out.error;response.malformed=true;
            failStorage();
            if(changed)CommitIfCurrent(a,[&]{Publish("",false);return true;});
            return out;
        }
        for(auto& [name,data]:*indexed){
            auto& row=*admitted.at(name);
            const auto evidence=CharacterBatch::Evidence(data);
            if(!evidence||!(*evidence==row.address.binding.evidence))continue;
            // Exact matching evidence only; conflicts use ordinary core
            // reconciliation outside the storage lock.
            if(!RecordIdentityObservation(a,row.address,evidence->created,evidence->profession,evidence->race,out.received,&data,response.observedUs,true))continue;
            // Only the relevant endpoint-shaped payload lives in each cache.
            PhysicalEquipmentResult bags;
            if(row.bags.serial)bags=PublishCharacterStorage(a,row.address,"Bags",
                {200,Json{{"bags",data.value("bags",Json{})}},{},false,response.observedUs},row.bags,out.stamp,false,&out.itemIds,false);
            auto physical=PublishCharacterStorage(a,row.address,"Equipment",
                {200,Json{{"equipment",data.value("equipment",Json{})}},{},false,response.observedUs},row.physical,out.stamp,false,&out.itemIds,false);
            if(bags.inventoryCommitted){out.bags.insert(name);row.keepBags=true;changed=true;}
            else if(bags.persistenceFailed){out.bagPersistenceFailures.insert(name);row.keepBags=true;}
            if(physical.inventoryCommitted){out.physical.emplace(name,std::move(physical));row.keepPhysical=true;changed=true;}
            else if(physical.persistenceFailed){out.physical.emplace(name,std::move(physical));row.keepPhysical=true;}
            out.rows.emplace(name,std::move(data));
        }
    }
    if(changed)CommitIfCurrent(a,[&]{Publish("",false);return true;});
    return out;
}
bool RefreshRoster(const LinkedAccount& a,std::set<std::string>& names,bool verifyAll,bool* deferred){
    auto result=FetchRoster(a,verifyAll);
    if(deferred)*deferred=result.deferred;
    if(!result.accepted||result.state.status!="Ready")return false;
    names=std::move(result.names);return true;
}
std::vector<CharacterIdentity::RenameNotice> TakeRenameNotices(){
    if(!renameNoticesPending.load(std::memory_order_acquire))return {};
    std::lock_guard<std::mutex> lock(viewMutex);
    std::vector<CharacterIdentity::RenameNotice> out;out.swap(renameNotices);
    renameNoticesPending.store(false,std::memory_order_release);return out;
}
void PollObservedIdentity(const std::string& name,bool inventory){
    using D=AutoRefreshPolicy::Dataset;
    static CharacterIdentity::DiscoveryGate discovery;
    using Clock=std::chrono::steady_clock;
    const auto now=std::chrono::duration_cast<std::chrono::seconds>(Clock::now().time_since_epoch()).count();
    if(!CharacterIdentity::Text(name)){
        (void)discovery.Admit({},false,now);return;
    }
    if(!Ready()||busy.load()||
        !(inventory?(AutoRefreshPolicy::Enabled(D::Bags)||AutoRefreshPolicy::Enabled(D::Equipment)):
                    AutoRefreshPolicy::Enabled(D::Characters)))return;
    auto accounts=Linked();
    if(ResolveObservedCharacter(name)){(void)discovery.Admit(name,true,now);return;}
    accounts.erase(std::remove_if(accounts.begin(),accounts.end(),[](const auto& a){return !a.permissions.count("characters");}),accounts.end());
    if(accounts.empty()||!discovery.Admit(name,false,now))return;
    // Called only from visible demand. The gameplay observer stays local.
    Launch([accounts,inventory,authorization=AutoRefreshPolicy::Admission{}]{
        const AutoRefreshPolicy::Dispatch dispatch(authorization,false,inventory?D::Bags:D::Characters,inventory?D::Equipment:D::Count);
        ApiActivity::ReasonScope reason(ApiActivity::Reason::Visible);
        bool complete=true;
        for(const auto& account:accounts){
            Background::Checkpoint();const auto result=FetchRoster(account,false,true);
            if(!result.accepted||result.state.status!="Ready")complete=false;
        }
        Message(complete?"Character identity checked.":"Character identity check incomplete; refresh again.",
            complete?RefreshUI::State::Ready:RefreshUI::State::Error);
    });
}
std::vector<Location> Locations(uint32_t id){
    auto v=Snapshot();std::vector<Location> out;
    const auto it=v->index.find(id);if(it==v->index.end())return out;
    // Raw snapshot accessor can also be called off the render thread.
    // Only UI presentation reads the character-sort preferences.
    for(auto n:it->second){const auto& row=v->inventory.rows[n];
        const auto& s=row.slot;
        for(const auto& a:v->accounts)if(a.id==s.account){
            out.push_back({a.id,s.scope,s.character,s.position,BindingName(s.binding),s.count});break;
        }
    }
    return out;
}
uint64_t InventoryGeneration(){return inventoryGeneration.load()*2+static_cast<uint64_t>(LiveHost::Status().enabled);}
InventorySource::LiveStockSelection InventorySource::CurrentLiveStockSelection(const ReadModel& v,const std::string& account){
    if(account.empty())return {};
    auto admission=CurrentLiveItemAdmission(v,account);
    if(admission.account!=account)return {};
    return SelectLiveStock(v,std::move(admission));
}
InventorySource::StockAssessment InventorySource::AssessLooseStock(const ReadModel& v,uint32_t id,const std::string& account,
    const std::string& character,int64_t stat,const LiveStockSelection* current,bool checkCoverage){
    const auto owned=current?LiveStockSelection{}:CurrentLiveStockSelection(v,account);
    return EvaluateLooseStock(v,id,account,character,stat,current?*current:owned,
        [&](const std::string& scope,const std::string& name,std::optional<int64_t> stamp){
            return IsStoredScopeUsable(v,account,scope,name,stamp);
        },checkCoverage);
}
int64_t InventorySource::LooseCount(const ReadModel& v,uint32_t id,const std::string& account,const std::string& character,int64_t stat){
    return AssessLooseStock(v,id,account,character,stat,nullptr,false).count;
}
int64_t LooseCount(uint32_t id,const std::string& account,const std::string& character,int64_t stat){
    return InventorySource::LooseCount(*InventorySource::Read(),id,account,character,stat);
}
static void RestoreIdentityLocked(){
    for(const auto& account:Accounts()){
        Background::Checkpoint();
        try{
            const auto state=BootstrapIdentity(account.id);
            if(state.initialized){
                const auto historical=GW2API::GetCharacters();
                if(AdoptIdentity(state,VerifiedRegistryRoster(account.id))){
                    // First adoption invalidates unbound dependent scopes.
                    // Retain matching historical core fields and their
                    // original verification stamp, never invent freshness.
                    for(const auto& ch:*historical){
                        if(ch.account_name!=account.id||ch.scope_stamps[CharacterScopes::Index(CharacterScopes::Core)]<=0)continue;
                        const auto* binding=state.Current(ch.name);
                        const auto evidence=CharacterIdentity::Normalize({ch.created,ch.profession,ch.race});
                        if(!binding||!evidence||!(binding->evidence==*evidence))continue;
                        const Json core={{"name",ch.name},{"created",ch.created},{"profession",ch.profession},
                            {"race",ch.race},{"gender",ch.gender},{"level",ch.level},{"age",ch.age},
                            {"deaths",ch.deaths},{"last_modified",ch.last_modified}};
                        (void)GW2API::PublishDiscoveredCore(account.id,ch.name,core,
                            ch.scope_stamps[CharacterScopes::Index(CharacterScopes::Core)]);
                    }
                }
            }
            else{identityRosterBlocked.insert(account.id);InvalidateIdentityProjection(account.id,{},true);}
        }catch(const Background::Cancelled&){throw;}
        catch(...){identityRosterBlocked.insert(account.id);InvalidateIdentityProjection(account.id,{},true);}
    }
    try{RefreshCharacterPreferences();}catch(...){}
    Background::Checkpoint();
}
static void IdentityInitializationFailed(){
    GW2API::DiscardIdentityCache("",{},true);registryReady=false;AutoRefreshPolicy::SetAccountAvailable(false);
}
void Initialize(const std::string& directory){
    root=directory;registryReady=false;AutoRefreshPolicy::SetAccountAvailable(false);
    // The ordinary backup/repair path retains its complete publication.
    std::lock_guard<std::mutex> gate(credentialMutex);
    try{RestoreIdentityLocked();Publish("");}
    catch(...){IdentityInitializationFailed();}
}
std::shared_ptr<const StartupPersonalSnapshot> PrepareStartupPersonal(const std::string& directory){
    root=directory;registryReady=false;AutoRefreshPolicy::SetAccountAvailable(false);
    std::lock_guard<std::mutex> gate(credentialMutex);
    startupPublication.reset();startupIdentityPrepared=false;
    try{
        RestoreIdentityLocked();startupIdentityPrepared=true;
        std::lock_guard<std::mutex> serial(publishMutex);
        auto candidate=PreparePublication();
        candidate.next->inventory=ReadPrivate(root);
        // Only proof-matched roster names may enter the early projection.
        QualifyRosters(*candidate.next);
        startupPublication=std::move(candidate);
        const auto now=Now();
        return std::make_shared<const StartupPersonalSnapshot>(CaptureStartupPersonal(*startupPublication->next,now,
            [&](const ScopeState& scope){
                const auto evidence=InventorySource::InspectScope(scope.account,scope.scope,scope.character,&scope,true,now);
                const auto warning=RefreshStatus::RetainedWarning(evidence,now);
                return warning?std::string(warning):std::string{};
            },[]{Background::Checkpoint();}));
    }catch(const Background::Cancelled&){throw;}
    catch(...){
        // A failed early read must not erase valid persisted evidence. The
        // normal boundary retries the original initialization/publication.
        if(!startupIdentityPrepared)IdentityInitializationFailed();
        return {};
    }
}
void FinishStartupPersonal(const std::string& directory){
    if(!startupIdentityPrepared){Initialize(directory);return;}
    std::lock_guard<std::mutex> gate(credentialMutex);
    startupIdentityPrepared=false;
    try{
        Background::Checkpoint();
        if(!startupPublication){Publish("");return;}
        std::lock_guard<std::mutex> serial(publishMutex);
        auto candidate=std::move(*startupPublication);startupPublication.reset();
        if(candidate.next->credentialEpoch!=registryGeneration.load())
            throw std::runtime_error("Startup credential epoch changed");
        try{
            EnrichForPublication(root,std::move(candidate.next->inventory),[&](Projection inventory){
                CommitPublication(candidate,std::move(inventory),"",true,RefreshUI::State::Ready);
            });
        }catch(...){FailPublication(candidate);throw;}
    }catch(const Background::Cancelled&){throw;}
    catch(...){IdentityInitializationFailed();}
}
void Shutdown(){
    // Called only after managed workers join.
    startupPublication.reset();startupIdentityPrepared=false;
    {std::lock_guard<std::mutex> lock(liveWalletMutex);liveWalletCadence={};}
    {std::lock_guard<std::mutex> lock(liveStorageMutex);liveStorageCadences={};}
    {std::lock_guard<std::mutex> lock(livePetsMutex);livePetsCadence={};livePetRows={};}
    liveDemandSeen=liveDemandPrevious=false;
    registryReady=false;AutoRefreshPolicy::SetAccountAvailable(false);++registryGeneration;privateAccountAdmission.Reset();physicalCache.clear();bagCache.clear();rosterCache.clear();
    identityStates.clear();identityRosterBlocked.clear();credentialBlocked.clear();verifiedRosters.clear();identityProofs.clear();identityConfirmation.clear();identityRecoveryAttempts.clear();
    std::lock_guard<std::mutex> lock(viewMutex);view=std::make_shared<View>();loadoutPreferences=std::make_shared<CharacterLoadout::Projection>();++loadoutPreferenceRevision;petOwnership=std::make_shared<PetOwnership::Projection>();customOrder=std::make_shared<CharacterOrder::OrderProjection>();++customOrderRevision;renameNotices.clear();renameNoticesPending.store(false,std::memory_order_release);effectiveSelection.Reset();message.clear();root.clear();
}
bool HasLinkedAccounts(){return !Snapshot()->accounts.empty();}
std::string VerifiedAccountForCharacter(const std::string& character){return Active(*Snapshot(),character);}
CharacterAccessInspection InspectCharacterAccess(const std::string& account,const std::string& character){
    const auto v=Snapshot();CharacterAccessInspection out;
    for(const auto& a:v->accounts)if(a.id==account){
        out.linked=true;out.verified=Active(*v,character)==account;
        out.characters=a.permissions.count("characters")!=0;out.builds=a.permissions.count("builds")!=0;
        out.inventories=a.permissions.count("inventories")!=0;out.generation=v->credentialEpoch;
        if(v->accounts.size()>1)out.label=Display(a);
        break;
    }
    return out;
}
void RenderOptions(){
    const auto v=Snapshot();
    AccountSettings::Render(*v,recommended,{
        []{return busy.load();},
        [](char (&key)[256],const std::string& label,const std::string& expected){
            auto secret=std::make_shared<Secret>(std::string(key));SecureZeroMemory(key,sizeof(key));
            Link(secret,label,expected);
        },
        Remove,
        []{
            std::lock_guard<std::mutex> lock(viewMutex);
            return std::make_pair(messageState,message);
        }
    });
}
// Metadata may be committed by a different public consumer. Reconcile
// from the existing local stores on visible demand, even with API refresh
// disabled. This is not a retrieval request and never changes scope stamps.
static void PollPublicProjection(){
    if(!Ready())return;
    const auto current=Snapshot();
    if(current->accounts.empty()||!current->inventory.NeedsLocalProjection(Cache::InventoryPublicGeneration()))return;
    static auto last=std::chrono::steady_clock::time_point{};
    const auto now=std::chrono::steady_clock::now();
    if(now-last<std::chrono::seconds(5)||metadataPublicationPending.exchange(true))return;
    last=now;
    Background::Workers().Launch([]{
        std::lock_guard<std::mutex> gate(credentialMutex);
        Background::Checkpoint();
        if(Ready()&&Snapshot()->inventory.NeedsLocalProjection(Cache::InventoryPublicGeneration()))
            Publish("",false);
        metadataPublicationPending=false;
    },[]{metadataPublicationPending=false;});
}
// Called from the existing visible-demand owner, not a new polling loop.
// The independent local lane coalesces manual and visible work.
static bool PollLiveWallet(const View& v,const std::vector<Account>& accounts,bool launch){
    if(!AutoRefreshPolicy::LiveIncluded(AutoRefreshPolicy::Dataset::Wallet))return false;
    try{
        if(!LiveHost::HasCapability(GWL_CAP_WALLET))return false;
        const auto sample=LiveHost::CurrentGameplay();
        if(!sample||!CurrentPublishedIdentity(v,sample->address))return false;
        const auto a=std::find_if(accounts.begin(),accounts.end(),[&](const auto& row){return row.id==sample->address.account;});
        if(a==accounts.end())return false;
        uint64_t ticket=0;
        {
            std::lock_guard<std::mutex> lock(liveWalletMutex);
            ticket=liveWalletCadence.ObserveDemand(sample->wire,static_cast<uint64_t>(ImGui::GetFrameCount()));
            liveDemandSeen=liveDemandSeen||ticket!=0;
            if(!launch||!ticket||!liveWalletCadence.Due(sample->wire,false,std::chrono::steady_clock::now()))return false;
        }
        if(!LiveHost::CanAcquire(GWL_CAP_WALLET))return false;
        LinkedAccount linked;linked.id=a->id;linked.generation=v.credentialEpoch;
        return LaunchLive(liveWalletFlight,[linked,context=sample->wire,ticket]{
            if(TryLiveWallet(linked,false,context,ticket))
                (void)CommitIfCurrent(linked,[]{Publish("",false);return true;});
        },sample->wire,GWL_CAP_WALLET);
    }catch(...){return false;}
}
static uint64_t LiveStorageDemandMask(const std::string& requested,const CharacterFilter& characters){
    uint64_t bits=0;
    for(const auto domain:LiveStorage::Domains){
        const std::string scope=LiveStorage::Scope(domain);
        const auto capability=LiveStorage::Capability(domain);
        if(RefreshEngine::LiveStorageDemand(requested,scope,characters.restricted)&&AutoScope(scope,true)&&LiveHost::HasCapability(capability))
            bits|=capability;
    }
    return bits;
}
static bool PollLiveStorage(const View& v,const std::vector<Account>& accounts,uint64_t bits,const CharacterFilter& characters,bool launch){
    if(!bits)return false;
    try{
        const auto sample=LiveHost::CurrentGameplay();
        if(!sample||!CurrentPublishedIdentity(v,sample->address))return false;
        const auto a=std::find_if(accounts.begin(),accounts.end(),[&](const auto& row){return row.id==sample->address.account;});
        if(a==accounts.end())return false;
        uint64_t due=0;
        std::array<uint64_t,std::size(LiveStorage::Domains)> tickets{};
        {
            std::lock_guard<std::mutex> lock(liveStorageMutex);
            const auto now=std::chrono::steady_clock::now();
            for(const auto domain:LiveStorage::Domains){
                const auto bit=LiveStorage::Capability(domain);
                if(!(bits&bit)||
                   (domain==LiveStorage::Domain::Bags&&!characters.Accepts(sample->address)))continue;
                const auto ticket=liveStorageCadences.ObserveDemand(domain,sample->wire,static_cast<uint64_t>(ImGui::GetFrameCount()));
                liveDemandSeen=liveDemandSeen||ticket!=0;
                if(launch&&ticket&&liveStorageCadences.Due(domain,sample->wire,false,now)){
                    due|=bit;tickets[static_cast<size_t>(domain)]=ticket;
                }
            }
        }
        // Observe demand during cooldown, but do not launch a cooling read.
        for(auto domain:LiveStorage::Domains)if((due&LiveStorage::Capability(domain))&&!LiveHost::CanAcquire(LiveStorage::Capability(domain)))due&=~LiveStorage::Capability(domain);
        if(!due)return false;
        LinkedAccount linked;linked.id=a->id;linked.generation=v.credentialEpoch;linked.permissions=a->permissions;
        return LaunchLive(liveStorageFlight,[linked,context=sample->wire,due,characters,tickets]{
            bool changed=false;
            for(const auto domain:LiveStorage::Domains)if(due&LiveStorage::Capability(domain))
                changed=TryLiveStorage(linked,domain,false,context,{},characters,tickets[static_cast<size_t>(domain)])||changed;
            if(changed)(void)CommitIfCurrent(linked,[]{Publish("",false);return true;});
        },sample->wire,due);
    }catch(...){return false;}
}
static void PollDemand(const std::string& selectedAccount,const std::string& requested,bool includeWallet=false,bool includeGuild=false,
    const std::string& liveScope={},const CharacterFilter& liveCharacters={},bool liveOnly=false,StorageUse use=StorageUse::Inventory,const BalanceDemand& balances={}){
    if(!liveOnly)PollPublicProjection();
    if(!Ready())return;
    const bool apiEnabled=AutoRefreshPolicy::Enabled();
    static auto last=std::chrono::steady_clock::time_point{};
    const auto now=std::chrono::steady_clock::now();
    const bool apiDue=now-last>=std::chrono::seconds(5);
    const bool localWallet=RefreshEngine::WalletDemand(requested,includeWallet)&&
        AutoRefreshPolicy::LiveIncluded(AutoRefreshPolicy::Dataset::Wallet)&&LiveHost::HasCapability(GWL_CAP_WALLET);
    const auto localStorage=LiveStorageDemandMask(liveScope.empty()?requested:liveScope,liveCharacters);
    if(!localWallet&&!localStorage&&(!apiEnabled||liveOnly||!apiDue||busy.load()))return; // preserve dormant/API-only render pacing
    auto v=Snapshot();auto active=CharacterActivity::ActiveKey();
    auto selected=selectedAccount;
    const bool stats=requested==RefreshEngine::StatisticsDemand;
    if(stats)use=StorageUse::Capacity;
    if(!stats&&selected.empty()&&v->accounts.size()>1){selected=active.first;if(selected.empty())return;}
    const auto accounts=SelectedAccounts(*v,selected);
    // Claim InGame work before planning. Only the claimed context and
    // capabilities defer automatic requests until publication or release.
    if(localStorage)PollLiveStorage(*v,accounts,localStorage,liveCharacters,true);
    if(localWallet)PollLiveWallet(*v,accounts,true);
    if(!apiEnabled||liveOnly||busy.load()||!apiDue)return;
    for(const auto& a:accounts){
        if(v->blockedCredentials.count(a.id))continue;
        auto run=[&](const std::string& scope,const std::string& ch={}){
            if(!ch.empty()&&!liveCharacters.Matches(a.id,ch))return false;
            if(!ScopeDue(*v,a.id,scope,ch,use,balances))return false;
            last=now;
            if(requested=="Items"&&!ch.empty()&&(scope=="Bags"||scope=="Equipment")&&
                CharacterBatch::StorageSummaryEligible(true,a.permissions.count("characters")&&
                    a.permissions.count("inventories")&&a.permissions.count("builds"),
                    scope=="Bags"||ScopeDue(*v,a.id,"Bags",ch,use,balances),
                    scope=="Equipment"||ScopeDue(*v,a.id,"Equipment",ch,use,balances))){
                Refresh({a},v->credentialEpoch,"Items",true,{},liveCharacters,false,false,false,{},use,false,balances,ch);
            }else Refresh({a},v->credentialEpoch,scope=="Guild access"?"Guild bank":scope,true,ch,
                ch.empty()?CharacterFilter{}:liveCharacters,false,false,false,{},use,false,balances);
            return true;
        };
        const auto runAccount=[&]{
            if(liveCharacters.restricted||AccountStoragePlan(*v,a,requested,includeWallet,Now(),use,balances).empty())return false;
            last=now;Refresh({a},v->credentialEpoch,requested,true,{}, {},includeWallet,true,false,{},use,false,balances);return true;
        };
        if(requested=="Wallet"){if(run("Wallet"))return;continue;}
        if(requested=="Guild bank"){if(run("Guild access"))return;continue;}
        if(stats){
            if(runAccount())return;
            const auto roster=v->inventory.rosters.find(a.id);
            if(roster!=v->inventory.rosters.end()){
                if(active.first==a.id&&roster->second.count(active.second)&&run("Bags",active.second))return;
                for(const auto& ch:roster->second)if(run("Bags",ch))return;
            }
            continue;
        }
        const bool items=requested=="Items";
        const bool bags=items||requested=="Bags",equipment=items||requested=="Equipment";
        auto roster=v->inventory.rosters.find(a.id);
        if((bags||equipment)&&roster==v->inventory.rosters.end()&&run("Roster"))return;
        if((bags||equipment)&&roster!=v->inventory.rosters.end()){
            if(active.first==a.id&&roster->second.count(active.second)){
                if(bags&&run("Bags",active.second))return;
                if(equipment&&run("Equipment",active.second))return;
            }
        }
        if((items||RefreshEngine::SharedAccountStorage(requested))&&runAccount())return;
        if((bags||equipment)&&roster!=v->inventory.rosters.end()){
            for(const auto& ch:roster->second){
                if(active.first==a.id&&ch==active.second)continue;
                if(bags&&run("Bags",ch))return;
                if(equipment&&run("Equipment",ch))return;
            }
        }
        if((bags||equipment)&&run("Roster"))return;
        if(items&&includeGuild&&run("Guild access"))return;
    }
    last=now;
}
LiveDemandFrame::~LiveDemandFrame(){
    const bool seen=std::exchange(liveDemandSeen,false);
    const bool previous=std::exchange(liveDemandPrevious,seen);
    if(!seen&&!previous)return;
    const auto frame=static_cast<uint64_t>(ImGui::GetFrameCount());
    {std::lock_guard<std::mutex> lock(liveWalletMutex);liveWalletCadence.RetireUnseen(frame);}
    {std::lock_guard<std::mutex> lock(liveStorageMutex);liveStorageCadences.RetireUnseen(frame);}
    {std::lock_guard<std::mutex> lock(livePetsMutex);livePetsCadence.RetireUnseen(frame);}
}
Live::Continuity LiveObservationStatus(const GWL_Context& context,const CharacterIdentity::Address& address,uint64_t permitted,std::chrono::steady_clock::time_point now){
    Live::Continuity result;
    const auto view=Snapshot();
    const bool identity=CurrentPublishedIdentity(*view,address)&&!view->inventory.privateReadFailed;
    const auto admission=InventorySource::PublishedItemAdmission(*view,address,context,permitted,now);
    {
        std::lock_guard<std::mutex> lock(liveStorageMutex);
        for(auto domain:LiveStorage::Domains){
            const auto bit=LiveStorage::Capability(domain);
            result.Add(bit,liveStorageCadences.Demanded(domain,context)&&AutoScope(LiveStorage::Scope(domain),true),
                liveStorageCadences.CurrentStamp(domain,context,now).has_value(),
                identity&&(domain==LiveStorage::Domain::Armory?
                    ((permitted&bit)&&view->liveStorageReceipts[static_cast<size_t>(domain)].CurrentStamp(context,now).has_value()):
                    admission.receipts.count(LiveStorage::Scope(domain))!=0),
                liveStorageCadences.DemandOverdue(domain,context,now));
        }
    }
    {
        std::lock_guard<std::mutex> lock(liveWalletMutex);
        result.Add(GWL_CAP_WALLET,liveWalletCadence.Demanded(context)&&AutoRefreshPolicy::LiveIncluded(AutoRefreshPolicy::Dataset::Wallet),
            liveWalletCadence.CurrentStamp(context,now).has_value(),
            identity&&(permitted&GWL_CAP_WALLET)&&view->liveWalletReceipt.CurrentStamp(context,now).has_value(),
            liveWalletCadence.DemandOverdue(context,now));
    }
    {
        std::lock_guard<std::mutex> lock(livePetsMutex);
        // Receipt validity is independent of the number or truth of observed ownership facts.
        const bool committed=livePetsCadence.CurrentStamp(context,now).has_value();
        result.Add(GWL_CAP_RANGER_PETS,livePetsCadence.Demanded(context)&&AutoRefreshPolicy::LiveIncluded(AutoRefreshPolicy::Dataset::Characters),
            committed,committed&&identity&&(permitted&GWL_CAP_RANGER_PETS),livePetsCadence.DemandOverdue(context,now));
    }
    return result;
}
void PollItemDemand(const std::string& selectedAccount){PollDemand(selectedAccount,"Items",false,false,{},{},false,StorageUse::UsableStock);}
// Actual visible Pets demand only. A managed independent local lane and
// exact character publication gate own the operation; no new timer or HTTP.
void PollPetDemand(const CharacterIdentity::Address& address){
    try{
        if(!AutoRefreshPolicy::LiveIncluded(AutoRefreshPolicy::Dataset::Characters)||
           !Ready()||address.binding.evidence.profession!="Ranger"||
           !LiveHost::HasCapability(GWL_CAP_RANGER_PETS))return;
        const auto sample=LiveHost::CurrentGameplay();
        if(!sample||!CharacterIdentity::SameAddress(address,sample->address))return;
        uint64_t ticket=0;
        {
            std::lock_guard<std::mutex> lock(livePetsMutex);
            ticket=livePetsCadence.ObserveDemand(sample->wire,static_cast<uint64_t>(ImGui::GetFrameCount()));
            liveDemandSeen=liveDemandSeen||ticket!=0;
            if(!ticket||!livePetsCadence.Due(sample->wire,false,std::chrono::steady_clock::now()))return;
        }
        if(!LiveHost::CanAcquire(GWL_CAP_RANGER_PETS))return;
        LinkedAccount account;account.id=address.account;account.generation=address.credentialGeneration;
        (void)LaunchLive(livePetsFlight,[account,address,context=sample->wire,ticket]{
            Background::Checkpoint();
            if(!AutoRefreshPolicy::LiveIncluded(AutoRefreshPolicy::Dataset::Characters)||!LiveHost::CanAcquire(GWL_CAP_RANGER_PETS))return;
            const auto current=LiveHost::CurrentGameplay();
            if(!current||!CharacterIdentity::SameAddress(address,current->address)||
               !gwl_contract::same_context(context,current->wire))return;
            const auto request=LiveHost::NewGameplayRequest(*current);
            if(!request)return;
            {
                std::lock_guard<std::mutex> lock(livePetsMutex);
                if(!livePetsCadence.DemandCurrent(context,ticket)||!livePetsCadence.Claim(context,false,std::chrono::steady_clock::now()))return;
            }
            const auto catalog=PublicCatalog::Get();
            const auto stamp=Cache::ObservationTime();
            const auto demanded=[&]{
                std::lock_guard<std::mutex> lock(livePetsMutex);
                return livePetsCadence.DemandCurrent(context,ticket);
            };
            const auto result=LiveHost::ReadPets(*request,GWL_MAX_PETS,[&]()->std::optional<GWL_Context>{
                const auto fresh=LiveHost::CurrentGameplay();
                return fresh&&demanded()?std::optional<GWL_Context>(fresh->wire):std::nullopt;
            });
            const auto received=std::chrono::steady_clock::now();
            if(Live::CaptureDeferred(result)){std::lock_guard<std::mutex> lock(livePetsMutex);livePetsCadence.Deferred(context,received);}
            if(result.disposition!=Live::ReadDisposition::Accepted)return;
            const auto pets=PetOwnership::LiveEvidence::QualifiedRoster(result.rows,
                (result.extensionCapabilities&GWL_CAP_RANGER_OWNERSHIP)!=0);
            if(std::any_of(result.rows.begin(),result.rows.end(),[&](const auto& row){
                return row.pet_id.state==GWL_VALUE_KNOWN&&row.pet_id.value&&!PublicCatalog::FindPet(catalog->pets,row.pet_id.value);
            }))GW2API::FetchPetsAsync();
            using H=Live::FailurePolicy::HostAdmission;
            if(pets.empty()){LiveHost::ReportAdmission(GWL_CAP_RANGER_PETS,*request,H::NoFacts);return;}
            const auto stillCurrent=[&]{return CurrentLiveContext(context)&&demanded();};
            const bool committed=CommitIfCharacterCurrent(account,address,[&]{
                if(!stillCurrent())return false;
                const auto positives=PetOwnership::LiveEvidence::PositiveOwnership(pets);
                // Historical ownership is separate from current roster facts.
                // A persistence failure cannot erase independently observed false.
                const bool saved=RecordCommittedPets(address,positives,stillCurrent);
                if(!stillCurrent())return false;
                std::lock_guard<std::mutex> lock(livePetsMutex);
                if(!livePetsCadence.DemandCurrent(context,ticket))return false;
                livePetsCadence.Accepted(context,stamp,received);
                livePetRows.Accept(pets,livePetsCadence.PublishedReceipt());
                (void)saved;
                return true;
            });
            LiveHost::ReportAdmission(GWL_CAP_RANGER_PETS,*request,committed?H::Admitted:H::Withheld);
        });
    }catch(...){}
}
namespace InventorySource {
std::shared_ptr<const ReadModel> Read(){
    const auto base=Snapshot();
    const bool enabled=LiveHost::Status().enabled;
    if(enabled&&base->inventory.liveArmory.empty())return base;
    static std::mutex mutex;
    static std::weak_ptr<const ReadModel> previous;
    static std::shared_ptr<const ReadModel> api;
    static bool lastEnabled=false;
    std::lock_guard<std::mutex> lock(mutex);
    if(previous.lock()!=base||!api||lastEnabled!=enabled){
        auto next=std::make_shared<ReadModel>(*base);
        if(enabled){if(SelectArmoryOwnership(*next))ReindexView(*next);}
        else RemoveLiveConflicts(*next);
        previous=base;lastEnabled=enabled;api=std::move(next);
    }
    return api;
}
std::shared_ptr<const ReadModel> ReadDisplay(const std::string& selectedAccount){
    const auto base=Read();
    // Render-owned derived publication. No private IO or new acquisition.
    // Rebuild only when the immutable base or actual equipment receipt changes.
    using Key=std::tuple<std::string,std::string,int64_t,uint64_t,bool,int64_t>;
    struct Entry {CharacterIdentity::Address address;int64_t stamp;std::shared_ptr<const Character> body;
        std::shared_ptr<const std::vector<GWL_EquipmentInstanceRow>> instances;
        std::shared_ptr<const Live::Configuration::Persistence::BrowsingBodies> bodies;
        std::shared_ptr<const Live::Configuration::Persistence::BrowsingHistory> history;
        int64_t instanceStamp;bool instancePositionsComplete;};
    static std::weak_ptr<const ReadModel> prior;
    static std::shared_ptr<const ReadModel> display;
    static std::vector<Key> previous;
    if(base->inventory.privateReadFailed||!LiveHost::Status().enabled){
        prior.reset();display.reset();previous.clear();return base;
    }
    std::vector<Key> keys;std::vector<Entry> entries;
    uint64_t version=0;
    const auto characters=GW2API::GetCharactersWithRevision(version);
    for(const auto& account:SelectedAccounts(*base,selectedAccount)){
        if(base->blockedCredentials.count(account.id))continue;
        const auto bindings=base->bindings.find(account.id);
        if(bindings==base->bindings.end())continue;
        for(const auto& [name,binding]:bindings->second){
            CharacterIdentity::Address address{account.id,name,binding,base->credentialEpoch};
            Character identity;identity.account_name=account.id;identity.name=name;identity.profession=binding.evidence.profession;
            identity.created=binding.evidence.created;identity.race=binding.evidence.race;
            const Character* ch=&identity;
            if(characters){
                const auto it=std::find_if(characters->begin(),characters->end(),[&](const Character& row){
                    return row.account_name==account.id&&row.name==name;
                });
                if(it!=characters->end())ch=&*it;
            }
            const auto retained=LiveHost::RetainedConfigurationForDisplay(*ch);
            if(!retained||(!retained->body&&!retained->instances&&(!retained->bodies||!retained->bodies->equipmentStamp))||
               !CharacterIdentity::SameAddress(retained->address,address))continue;
            const auto stamp=retained->InventoryDisplayStamp();
            if(stamp<=0)continue;
            keys.emplace_back(account.id,name,stamp,retained->serial,true,ch->api_observed_us[CharacterScopes::Index(CharacterScopes::Tabs)]);
            entries.push_back({address,stamp,retained->body,retained->instances,retained->bodies,retained->history,retained->instanceObservedUs,retained->instancePositionsComplete});
        }
    }
    const bool priorFields=std::any_of(base->inventory.liveItems.begin(),base->inventory.liveItems.end(),
        [](const auto& row){return row.priorCountUs>0||row.priorDetails;});
    std::map<NativeInventory::BagOwner,int64_t> logins;
    if(priorFields){
        std::lock_guard<std::mutex> lock(CharacterActivity::Mutex());
        for(const auto& entry:base->inventory.liveBagLatest){
            const auto login=CharacterActivity::State().LastLogin(entry.first);
            logins.emplace(entry.first,login);
            keys.emplace_back(entry.first.first,entry.first.second,login,0,false,0);
        }
    }
    if(entries.empty()&&!priorFields){prior.reset();display.reset();previous.clear();return base;}
    if(prior.lock()==base&&previous==keys&&display)return display;
    auto next=std::make_shared<ReadModel>(*base);
    if(priorFields)next->operational=base;
    if(priorFields)for(auto& row:next->inventory.liveItems)
        ProjectStorageDetails(row,row.slot.scope=="Bags"?logins[{row.slot.account,row.slot.character}]:0);
    for(const auto& entry:entries){
        if(entry.bodies&&entry.history&&entry.bodies->equipmentStamp)
            ProjectBrowsingEquipmentReferences(*next,entry.address,*entry.bodies,*entry.history,entry.instances.get(),entry.instanceStamp,entry.stamp);
        else if(entry.instances)ProjectEquipmentInstanceReferences(*next,entry.address,*entry.instances,entry.instanceStamp,nullptr,entry.stamp);
        else if(entry.body)ProjectEquipmentReferences(*next,entry.address,*entry.body,entry.stamp);
    }
    for(auto& row:next->inventory.liveItems)if(row.slot.equipmentReference&&row.slot.id){
        if(const auto definition=GW2API::GetItemInfo(row.slot.id)){
            row.name=definition->name;row.rarity=definition->rarity;row.type=definition->type;row.chat=definition->chat_link;
            if(definition->details.is_object()){
                const auto field=[&](const char* name){const auto it=definition->details.find(name);
                    return it!=definition->details.end()&&it->is_string()?it->get<std::string>():std::string{};};
                if(row.type=="Armor"||row.type=="Weapon")row.subtype=field("type");
                if(row.type=="Armor")row.armorWeight=field("weight_class");
            }
        }
    }
    bool reconciledOwnership=ReconcileInstalledEquipment(*next);
    for(const auto& entry:entries)if(entry.instances)
        reconciledOwnership=ReconcileEquipmentOwnership(*next,entry.address,*entry.instances,entry.instanceStamp,entry.instancePositionsComplete)||reconciledOwnership;
    if(reconciledOwnership){next->operational=base;ReindexView(*next);}
    std::sort(next->inventory.liveItems.begin(),next->inventory.liveItems.end(),[](const auto& a,const auto& b){
        return a.slot.id!=b.slot.id?a.slot.id<b.slot.id:LocationLess(a.slot,b.slot);
    });
    prior=base;previous=std::move(keys);display=std::move(next);return display;
}
Progress ReadProgress(uint64_t epoch){
    Progress p;
    {std::lock_guard<std::mutex> lock(viewMutex);if(progressEpoch==epoch){
        p.scopes=liveScopes;p.current=activeScope;p.processed=processedScopes;
        p.active=activeScopeKey;p.pending=pendingScopeKey;}}
    {std::lock_guard<std::mutex> lock(brokerStatusMutex);p.sharedWork=brokerPhases;}
    p.busy=busy.load();return p;
}
bool Busy(){return busy.load();}
bool IsStoredScopeUsable(const ReadModel& v,const std::string& account,const std::string& scope,
    const std::string& character,std::optional<int64_t> observed){
    const auto it=v.scopes.find({account,scope,character});
    return StoredScopeReady(v,account,scope,character)&&ScopeFresh(account,scope,character,observed.value_or(it->second.success));
}
bool IsFresh(const ReadModel& v,const NativeInventory::Row& row){return Fresh(v,row);}
NativeInventory::LiveItemAdmission CurrentLiveItemAdmission(const ReadModel& v,const std::string& selectedAccount){
    if(v.inventory.privateReadFailed)return {};
    try{
        const auto sample=LiveHost::CurrentGameplay();
        if(!sample||!CurrentPublishedIdentity(v,sample->address))return {};
        const auto accounts=SelectedAccounts(v,selectedAccount);
        const auto account=std::find_if(accounts.begin(),accounts.end(),[&](const auto& a){return a.id==sample->address.account;});
        if(account==accounts.end())return {};
        uint64_t permitted=0;
        for(const auto domain:LiveStorage::Domains){
            const auto bit=LiveStorage::Capability(domain);
            if(LiveHost::HasCapability(bit))permitted|=bit;
        }
        auto admission=PublishedItemAdmission(v,sample->address,sample->wire,permitted,std::chrono::steady_clock::now());
        if(LiveHost::HasCapability(GWL_CAP_EQUIPMENT_BINDING)){
            const auto equipment=LiveHost::CurrentConfiguration(sample->address.account,sample->address.name,GW2API::GetCharacterDataRevision());
            if(equipment.activeEquipment&&equipment.equipmentSelection>0&&
               equipment.activeEquipment->active_equipment_tab==equipment.equipmentSelection)
                AdmitEquipmentBindings(v,sample->address,*equipment.activeEquipment,admission);
        }
        return admission;
    }catch(...){return {};}
}
NativeInventory::LiveItemAdmission DisplayLiveItemAdmission(const ReadModel& v,const std::string& selectedAccount){
    auto admission=CurrentLiveItemAdmission(v,selectedAccount);
    if(v.inventory.privateReadFailed||!LiveHost::Status().enabled)return {};
    admission.equipmentReferences=v.displayEquipmentReferences;
    std::lock_guard<std::mutex> lock(CharacterActivity::Mutex());
    const auto& activity=CharacterActivity::State();
    for(const auto& account:SelectedAccounts(v,selectedAccount)){
        const auto bindings=v.bindings.find(account.id);
        if(bindings!=v.bindings.end())
            for(const auto& entry:bindings->second)AdmitRetainedBags(v,admission,activity,account.id,entry.first);
        AdmitStorageHistory(v,admission,activity,account.id);
    }
    return admission;
}
std::vector<NativeInventory::Slot> CurrentLiveItemLocations(const ReadModel& v,uint32_t id,const std::string& selectedAccount){
    return CurrentItemLocations(v,id,CurrentLiveItemAdmission(v,selectedAccount));
}
std::optional<int64_t> CurrentLiveWalletStamp(const ReadModel& v,const std::string& account){
    if(account.empty()||v.inventory.privateReadFailed||v.blockedCredentials.count(account))return {};
    const auto a=std::find_if(v.accounts.begin(),v.accounts.end(),[&](const auto& row){return row.id==account;});
    if(a==v.accounts.end())return {};
    try{
        if(!LiveHost::HasCapability(GWL_CAP_WALLET))return {};
        const auto current=LiveHost::CurrentGameplay();
        if(!current||current->address.account!=account||!CurrentPublishedIdentity(v,current->address))return {};
        return v.liveWalletReceipt.CurrentStamp(current->wire,std::chrono::steady_clock::now());
    }catch(...){return {};}
}
bool IsWalletFresh(const ReadModel& v,const NativeInventory::WalletRow& row){
    if(v.inventory.privateReadFailed||v.blockedCredentials.count(row.account))return false;
    if(row.source!=WalletEvidence::Live)return LiveWallet::ApiEvidence(row)&&IsStoredScopeUsable(v,row.account,"Wallet");
    const auto stamp=CurrentLiveWalletStamp(v,row.account);
    return stamp&&*stamp==row.observedUs;
}
std::optional<int64_t> WalletBalance(const ReadModel& v,const std::string& account,uint32_t currency){
    if(v.inventory.privateReadFailed||v.blockedCredentials.count(account))return {};
    const auto a=std::find_if(v.accounts.begin(),v.accounts.end(),[&](const auto& row){return row.id==account;});
    if(a==v.accounts.end())return {};
    const auto row=std::find_if(v.inventory.wallet.begin(),v.inventory.wallet.end(),[&](const auto& r){return r.account==account&&r.id==currency;});
    const bool api=ScopePermitted(*a,"Wallet")&&IsStoredScopeUsable(v,account,"Wallet");
    if(row==v.inventory.wallet.end()&&gwl_contract::regular_wallet_currency(currency)){
        const auto complete=LiveWallet::CompleteStamp(v.inventory,account);
        const auto current=CurrentLiveWalletStamp(v,account);
        if(complete>0&&current&&*current==complete)return 0;
    }
    return LiveWallet::SelectBalance(row==v.inventory.wallet.end()?nullptr:&*row,api,
        row!=v.inventory.wallet.end()&&row->source==WalletEvidence::Live&&IsWalletFresh(v,*row));
}
const char* RetainedWarning(const ReadModel& v,const std::string& account,const std::string& scope,
    const std::string& character,std::optional<int64_t> observed,uint32_t item){
    const auto a=std::find_if(v.accounts.begin(),v.accounts.end(),[&](const Account& row){return row.id==account;});
    const auto it=v.scopes.find({account,scope,character});
    const auto now=Now();
    if(a==v.accounts.end()||v.blockedCredentials.count(account))return RefreshStatus::AccessLabel(RefreshStatus::Access::Unverified);
    const bool conflict=item?HasStorageConflict(v,account,scope,character,item):it!=v.scopes.end()&&it->second.liveConflict;
    const ScopeState* state=it==v.scopes.end()?nullptr:&it->second;
    std::optional<ScopeState> selected;
    if(state&&state->liveConflict!=conflict){
        selected=*state;selected->liveConflict=conflict;state=&*selected;
    }
    auto evidence=InspectStorageScope(account,scope,character,state,ScopePermitted(*a,scope),now);
    if(observed&&evidence.success>0&&evidence.success<=now){evidence.success=*observed;evidence.fresh=!conflict&&ScopeFresh(account,scope,character,*observed);}
    if(conflict&&evidence.access==RefreshStatus::Access::Allowed&&!evidence.failed)
        return "Storage changed since API retrieval";
    return RefreshStatus::RetainedWarning(evidence,now);
}
const char* RetainedWarning(const NativeInventory::GuildRow& g){
    const ScopeState state{g.id,"Guild bank",{},g.status,g.success,g.attempted};
    const auto now=Now();
    return RefreshStatus::RetainedWarning(InspectStorageScope(g.id,"Guild bank",{},&state,true,now),now);
}
bool IsGuildFresh(const NativeInventory::GuildRow& g){return GuildFresh(g);}
RefreshStatus::Scope InspectScope(const std::string& account,const std::string& scope,const std::string& character,const NativeInventory::ScopeState* state,bool permitted,int64_t now,RefreshStatus::Phase phase){return InspectStorageScope(account,scope,character,state,permitted,now,phase);}
RefreshStatus::Scope InspectPublishedScope(const std::string& account,const std::string& scope,const std::string& character,
    const NativeInventory::ScopeState* stored,const NativeInventory::ScopeState* live,bool permitted,int64_t now,RefreshStatus::Phase phase,
    std::optional<int64_t> coverage){
    auto retained=InspectStorageScope(account,scope,character,stored,permitted,now,phase,coverage);
    if((coverage&&RefreshEngine::InGameFresh(*coverage,now))||retained.phase==RefreshStatus::Phase::Working)return retained;
    // A live terminal result must be demonstrably newer than the stored
    // evidence. Equal-second ambiguous results wait for publication.
    if(phase==RefreshStatus::Phase::Idle&&live&&live->status!="Refreshing"&&
       (!stored||(live->success>=stored->success&&live->attempted>=stored->attempted&&
         (live->success>stored->success||live->attempted>std::max(stored->attempted,stored->success)))))
        retained=RefreshStatus::WithActivityOutcome(std::move(retained),InspectStorageScope(account,scope,character,live,permitted,now,phase));
    return retained;
}
void PollVisibleDemand(const std::string& selectedAccount,const std::string& requested,bool includeWallet,bool includeGuild,
    const std::string& liveScope,const CharacterFilter& liveCharacters,const RefreshEngine::BalanceDemand& balances,StorageUse use){
    PollDemand(selectedAccount,requested,includeWallet,includeGuild,liveScope,liveCharacters,false,use,balances);
}
std::optional<int64_t> AutomaticCoverage(const ReadModel& view,const std::string& account,const std::string& scope,
    const std::string& character,StorageUse use,const BalanceDemand& balances){
    return CurrentStorageApiCoverage(view,account,scope,character,use,balances);
}
void PollVisibleLiveDemand(const std::string& selectedAccount,const std::string& requested){
    PollDemand(selectedAccount,requested,false,false,{},{},true);
}
void RequestManualRefresh(const std::vector<Account>& accounts,uint64_t epoch,const std::string& scope,const NativeInventory::CharacterFilter& characters,bool includeWallet,bool includeGuild,RefreshStatus::Receipt receipt){Refresh(accounts,epoch,scope,false,{},characters,includeWallet,false,includeGuild,receipt);}
}

}
