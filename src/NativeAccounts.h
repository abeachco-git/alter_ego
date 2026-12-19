#pragma once
#include <string>
#include <vector>
#include <set>
#include <cstdint>
#include <chrono>
#include <functional>
#include <atomic>
#include <memory>
#include <map>
#include <optional>
#include <nlohmann/json.hpp>
#include "CharacterIdentityRuntime.h"
#include "AccountCharacterTypes.h"
#include "AccountScopeCore.h"
#include "HttpClient.h"
#include "InventoryNavigationTypes.h"
#include "RefreshStatusCore.h"
#include "LiveAcquisition.h"
#include "../include/gw2live.h"
namespace AlterEgo::PrivateAccountAcquisition {enum class Start;struct CollectionRun;}
namespace AlterEgo::NativeAccounts {
struct LinkedAccount {
    std::string id,name,label;
    std::set<std::string> permissions,characters;
    bool rosterKnown=false;
    uint64_t generation=0;
    CharacterIdentity::Bindings bindings; // immutable queue-admission snapshot
};
struct Result {
    int status=0;
    nlohmann::json data;
    std::string error;
    bool malformed=false; // successful HTTP response rejected by bounded parser
    int64_t observedUs=0; // actual admitted request-start watermark
    Skinventory::HttpDisposition disposition=Skinventory::HttpDisposition::Unspecified;
    bool attempted=false;
    bool timedOut=false;
    bool Neutral() const noexcept {return Skinventory::NeutralHttpDisposition(disposition);}
    explicit operator bool() const {return status==200;}
};
std::vector<LinkedAccount> Linked();
// Lightweight browsing projection: no roster, permissions or binding copies.
AccountScope::Revision SelectionRevision();
AccountScope::Registry BrowsingRegistry();
std::size_t LinkedCount();
std::vector<std::string> LinkedAccountIds(); // lightweight presentation order, no roster copies
std::string EffectiveBrowsingAccount(const std::string& selected);
// Capture the credential generation at request admission, not after queueing.
LinkedAccount FindLinked(const std::string& accountId);
bool Ready();
// Read-only identity projection; no SQL, transport, or native Fast Load changes.
std::optional<CharacterIdentity::Address> ResolveCharacterAddress(const std::string& account,const std::string& name);
std::optional<CharacterIdentity::Address> ResolveCharacterAddress(const CharacterIdentity::Ref& ref);
std::optional<CharacterIdentity::Address> ResolveObservedCharacter(const std::string& name);
// One immutable, bounded roster projection using the same unique-name
// authority as ResolveObservedCharacter. No acquisition or durable writes.
CharacterIdentity::Bindings ObservedCharacterBindings(const CharacterIdentity::Address& active,std::size_t maximum);
// Evidence-only references are portable; resolution requires uniqueness
// across the retained registry, not merely across currently visible rows.
std::optional<CharacterIdentity::Address> ResolveCharacterEvidence(const std::string& account,const CharacterIdentity::Evidence& evidence);
bool CharacterReferenceRetired(const CharacterIdentity::Ref& ref,const CharacterIdentity::Evidence& evidence);
bool CharacterAccountLinked(const std::string& account);
CharacterLoadout::Choice ExpectedLoadout(const CharacterIdentity::Ref& ref);
uint64_t LoadoutPreferenceRevision();
bool SetExpectedLoadout(const CharacterIdentity::Address& address,const CharacterLoadout::Choice& choice);
PetOwnership::Collection CharacterPets(const CharacterIdentity::Ref& ref);
// Overlay only a context-qualified fresh roster, after historical membership.
void OverlayCurrentPetOwnership(const CharacterIdentity::Address& address,PetOwnership::Collection& collection);
bool SetCharacterPetOwnership(const CharacterIdentity::Address& address,uint32_t pet,PetOwnership::Manual manual);
// Worker-only: caller already holds the verified character commit gate.
// Do not reacquire credentialMutex or issue HTTP from this helper.
bool RecordCommittedPets(const CharacterIdentity::Address& address,const std::set<uint32_t>& pets,const std::function<bool()>& stillCurrent={});
// Called only by the visible Ranger Pets panel for its exact selected character.
void PollPetDemand(const CharacterIdentity::Address& address);
// Retire local read demand at the end of the actual rendered frame.
struct LiveDemandFrame {~LiveDemandFrame();};
Live::Continuity LiveObservationStatus(const GWL_Context& context,const CharacterIdentity::Address& address,uint64_t permitted,std::chrono::steady_clock::time_point now);
bool StagePetOwnership(const PetOwnership::PortablePets& records);
bool StageLoadoutPreferences(const CharacterLoadout::PortableChoices& records);
CharacterLoadout::PortableChoices RecoverableLoadoutPreferences(const CharacterIdentity::Address& address);
bool RecoverLoadoutPreference(const CharacterIdentity::Address& address,const CharacterLoadout::PortableChoice& record);
bool Current(const LinkedAccount& account);
// Worker-only final publication guard. Commit must not perform HTTP, call Nexus,
// acquire the credential mutex again, or wait for another worker.
bool CommitIfCurrent(const LinkedAccount& account,const std::function<bool()>& commit);
bool CommitIfCurrent(const std::vector<LinkedAccount>& accounts,const std::function<bool()>& commit);
bool CommitIfCharacterCurrent(const LinkedAccount& account,const CharacterIdentity::Address& address,const std::function<bool()>& commit);
std::optional<CharacterIdentity::Address> EnsureCharacterAddress(const LinkedAccount& account,const std::string& name);
bool VerifyCharacterAddress(const LinkedAccount& account,const CharacterIdentity::Address& address,
    Skinventory::HttpDisposition* disposition=nullptr,std::string* failure=nullptr);
void RecoverCharacterAddress(const LinkedAccount& account,const CharacterIdentity::Address& address);
void PollObservedIdentity(const std::string& name,bool inventory=false);
std::vector<CharacterIdentity::RenameNotice> TakeRenameNotices();
void AdoptPendingLoginHistory();
CharacterOrder::RanksByRef CustomOrderRanks();
uint64_t CustomOrderRevision();
bool StageCustomOrder(const CharacterOrder::PortableRanks& records);
bool SaveCustomOrder(const std::string& account,const std::vector<CharacterIdentity::Address>& ordered);
bool RecordIdentityObservation(const LinkedAccount& account,const CharacterIdentity::Address& address,
    const std::string& created,const std::string& profession,const std::string& race,
    std::chrono::steady_clock::time_point retrieved={},const nlohmann::json* observation=nullptr,int64_t observedUs=0,bool combined=false);
Result Request(const LinkedAccount& account,const std::string& path,
               const std::vector<std::string>& permissions,const std::string& headers={},bool allowPartial=false,
               const Skinventory::HttpClient::Cancellation& cancelled={});
Result Request(const std::string& accountId,const std::string& path,
               const std::vector<std::string>& permissions);
// One bounded visible Statistics demand, using the existing account worker,
// per-endpoint admission, exact codecs and a receipt after publication.
// The consumer clears its token on view closure or scope replacement.
PrivateAccountAcquisition::Start RequestPrivateAccountData(const std::string& selectedAccount,uint64_t epoch,bool manual,
    std::shared_ptr<PrivateAccountAcquisition::CollectionRun> run,RefreshStatus::Receipt receipt);
// Skinventory already owns its authenticated request. The caller holds the
// exact credential commit gate while sharing verified (unmodified) evidence.
void RecordVerifiedWardrobe(const std::string& account,const nlohmann::json& data,int64_t stamp);
bool RefreshRoster(const LinkedAccount& account,std::set<std::string>& names,bool verifyAll=false,bool* deferred=nullptr);
struct PhysicalEquipmentResult {Result response;int64_t started=0,success=0;bool inventoryCommitted=false;bool persistenceFailed=false;bool coveredByLive=false;};
PhysicalEquipmentResult RequestPhysicalEquipment(const LinkedAccount& account,const CharacterIdentity::Address& address,bool manual);
PhysicalEquipmentResult RequestCharacterBags(const LinkedAccount& account,const CharacterIdentity::Address& address,bool manual,RefreshEngine::StorageUse use=RefreshEngine::StorageUse::Inventory);
bool CharacterBagsApiDue(const CharacterIdentity::Address& address);
struct CharacterSummaryResult {
    int status=0;
    std::string error;
    int64_t stamp=0,observedUs=0;
    std::chrono::steady_clock::time_point received{};
    std::map<std::string,nlohmann::json> rows;
    std::map<std::string,PhysicalEquipmentResult> physical;
    std::set<std::string> bags,bagPersistenceFailures,dispatched;
    std::set<uint32_t> itemIds;
    bool deferred=false;
};
// The Inventory-only automatic summary has independently due bags and
// physical equipment, not a full character configuration demand. Both
// authorization and remaining coverage are checked again at dispatch.
struct StorageSummaryAdmission {
    std::function<bool()> authorized;
    std::function<bool(const CharacterIdentity::Address&)> stillNeeded;
};
// Holds the same storage owner as targeted bags/equipment until publication.
// Only exact admitted rows can satisfy Inventory; no credential lock spans HTTP.
CharacterSummaryResult RequestCharacterSummaries(const LinkedAccount& account,
    const std::vector<CharacterIdentity::Address>& addresses,
    const std::set<std::string>& originalDemand,bool requireOriginal,bool manual,
    const std::function<bool(const CharacterIdentity::Address&)>& admitDetails,
    const StorageSummaryAdmission* storage=nullptr);
void PollItemDemand(const std::string& selectedAccount);
struct Location {std::string account,scope,character,position,binding;int64_t count=0;};
std::vector<Location> Locations(uint32_t id);
struct StartupPersonalSnapshot;
std::shared_ptr<const StartupPersonalSnapshot> PrepareStartupPersonal(const std::string& root);
void FinishStartupPersonal(const std::string& root);
void Initialize(const std::string& root);
void Shutdown();
void RenderOptions();
void SyncAccountStorage(uint64_t epoch,RefreshStatus::Receipt receipt);
bool HasLinkedAccounts();
std::string VerifiedAccountForCharacter(const std::string& character);
struct CharacterAccessInspection {
    bool linked=false,verified=false,characters=false,builds=false,inventories=false;
    uint64_t generation=0;
    std::string label;
};
CharacterAccessInspection InspectCharacterAccess(const std::string& account,const std::string& character);
uint64_t InventoryGeneration();
int64_t LooseCount(uint32_t id,const std::string& account,const std::string& character={},int64_t stat=-1);
void RenderItemAvailability(uint32_t id,const std::string& account,const std::string& character,int64_t stat=-1);
void RevealItem(uint32_t id);
struct InventoryPreferences {
    int presentation=0;
    bool walletAlphabetical=false,combineBags=false,combineBank=false;
    bool hideZero=true;
};
InventoryPreferences GetInventoryPreferences();
void SetInventoryPreferences(const InventoryPreferences& value);
std::string InventoryContextStorage();
void RequestInventorySearchFocus();
void CancelInventorySearchFocus();
InventoryNavigation CaptureInventoryNavigation();
void RestoreInventoryNavigation(const InventoryNavigation& state);
std::set<std::string> InventoryExpandedGroups();
void SetInventoryExpandedGroups(const std::set<std::string>& value);
std::string RevealAccount(uint32_t id,const std::string& selectedAccount);
struct StartupInventoryBrowse;
void RenderStartupInventory(const StartupPersonalSnapshot& snapshot,const std::string& selectedAccount,StartupInventoryBrowse& browse,bool focus);
void RenderInventory(const std::string& selectedAccount,const std::function<void()>& saveSettings,float& listWidth,uint64_t visit);
void RenderInventoryStatusRow(const std::string& selectedAccount);
void ResetInventoryPresentation(); // render owner, page departure or joined unload
}
