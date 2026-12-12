#pragma once
#include "LiveInterface.h"
#include "LiveGameplayContext.h"
#include "CharacterBuildTypes.h"
#include <functional>
#include <memory>
#include <chrono>
#include <tuple>

namespace AlterEgo::Live::RuntimeHost {
// Host callbacks consume a bounded in-memory snapshot only.
enum class Action { Check, Install, Remove, Rollback, Enable, Disable };
struct Snapshot {
    bool provisioned=false,busy=false,installed=false,active=false,restartRequired=false;
    bool updateAvailable=false,rollbackAvailable=false,offline=false,revoked=false;
    bool enabled=true,sharedLayoutSuspended=false;
    bool accountEstablished=false,gameplayReady=false;
    uint64_t capabilities=0,suspendedCapabilities=0,coolingCapabilities=0;
    std::optional<Identity> candidate,rollbackIdentity;
    std::string availableVersion,message;
};
// No production trust is available in this build. Begin must not create
// state, a worker, or a network request in that configuration.
void Begin(const std::string& storageRoot,std::chrono::steady_clock::time_point launched) noexcept;
void Tick() noexcept;
Snapshot Status();
bool HasCapability(uint64_t capability) noexcept;
bool Submit(Action action,const std::optional<Identity>& approved={}) noexcept;
// The existing render-owned one-second gameplay sampler is the sole
// publisher; identity events can only invalidate. No new polling is started.
void ObserveGameplay(const std::optional<CharacterIdentity::Address>& address,const std::string& name,
    uint32_t map,uint32_t profession,uint32_t race,uint32_t specialization) noexcept;
struct ConfigurationEvidence {
    bool buildConflict=false,equipmentConflict=false;
    uint64_t buildSerial=0; // zero means no fresh positive receipt
    std::shared_ptr<const BuildTemplate> activeBuild;
    uint64_t equipmentSerial=0;
    std::shared_ptr<const Character> activeEquipment;
    // Selection is independently qualified by a scoped active marker.
    int buildSelection=0,equipmentSelection=0;
    std::string profession;
    // Independently qualified, demand-scoped inactive display projection.
    std::shared_ptr<const Character> inactiveEquipment;
    bool inactiveEquipmentConflict=false;
    int inactiveEquipmentTab=0;
    // Body and selection are separate receipts. Inactive display evidence
    // additionally belongs to the currently visible, unexpired demand.
    void PublishEquipment(bool activeFresh,bool inactiveFresh,bool demanded,uint64_t serial,int selection,
        const std::shared_ptr<const Character>& active,int inactiveTab,
        const std::shared_ptr<const Character>& inactive,bool inactiveConflict){
        if(activeFresh){
            activeEquipment=active;equipmentSelection=selection;
            if(selection>0||active)equipmentSerial=serial;
        }
        if(demanded&&inactiveTab>0){
            inactiveEquipmentTab=inactiveTab;inactiveEquipmentConflict=inactiveConflict;
            if(inactiveFresh&&inactive&&inactiveTab!=equipmentSelection){inactiveEquipment=inactive;equipmentSerial=serial;}
        }
    }
    const Character* EquipmentFor(const Character& ch,int tab)const{
        if(profession!=ch.profession)return nullptr;
        if(activeEquipment&&activeEquipment->active_equipment_tab==tab&&activeEquipment->profession==ch.profession)
            return activeEquipment.get();
        if(inactiveEquipment&&inactiveEquipment->active_equipment_tab==tab&&inactiveEquipment->profession==ch.profession)
            return inactiveEquipment.get();
        return nullptr;
    }
    bool EquipmentConflictFor(int tab,int retrievedActive=0)const{
        const bool active=tab==retrievedActive||tab==equipmentSelection||
            (activeEquipment&&activeEquipment->active_equipment_tab==tab);
        return (active&&equipmentConflict)||(tab==inactiveEquipmentTab&&inactiveEquipmentConflict);
    }
    int ObservedBuildTab(const Character& ch)const{
        return buildSerial&&profession==ch.profession?buildSelection:0;
    }
    int ObservedEquipmentTab(const Character& ch)const{
        return equipmentSerial&&profession==ch.profession?equipmentSelection:0;
    }
    // A shared receipt serial alone cannot identify independent expiration,
    // rejection or visibility changes of the selected equipment body.
    auto ComparisonKey(const Character& ch,int tab)const{
        const auto* body=EquipmentFor(ch,tab);
        return std::make_tuple(buildSerial,equipmentSerial,ObservedBuildTab(ch),
            ObservedEquipmentTab(ch),bool(activeBuild),body!=nullptr,
            body!=nullptr&&body==inactiveEquipment.get(),buildConflict,
            EquipmentConflictFor(tab,ch.active_equipment_tab));
    }
    // Explicit tab inspection may use an inactive body. Automatic active
    // recognition cannot treat it as evidence of the active template.
    ConfigurationEvidence ActiveRecognition()const{
        auto out=*this;out.inactiveEquipment.reset();
        return out; // retain protective contradictions
    }
    template<class HasRetrievedBody>
    bool MissingSelectedEquipmentBody(const Character& ch,int tab,HasRetrievedBody hasRetrievedBody)const{
        const int observed=ObservedEquipmentTab(ch);
        return observed>0&&tab==observed&&!EquipmentFor(ch,tab)&&!hasRetrievedBody(ch,tab);
    }
};
ConfigurationEvidence CurrentConfiguration(const std::string& account,const std::string& name,uint64_t version);
bool ConfigurationConflict(const std::string& account,const std::string& name,uint64_t version);
// Record visible inactive-tab demand; the existing watcher owns acquisition.
void DemandInactiveEquipment(const std::string& account,const std::string& name,int tab) noexcept;
// Both publication and visible demand use the same verified gameplay target.
inline bool ConfigurationTargetMatches(const std::optional<GameplayContext::Sample>& sample,
    const std::string& account,const std::string& name,bool ready,uint64_t credentials){
    return sample&&ready&&credentials==sample->address.credentialGeneration&&
        sample->address.account==account&&sample->address.name==name;
}
// Render-frame admission, deliberately outside ranking/comparison caches.
// Only an explicit inactive inspection renews demand. The existing owner
// validates identity and generation; reread after renewal retires stale bodies.
template<class Demand,class Read>
ConfigurationEvidence ResolveVisibleEquipmentEvidence(const Character& ch,int tab,bool explicitTab,
    uint64_t version,ConfigurationEvidence evidence,Demand demand,Read read){
    const int observed=evidence.ObservedEquipmentTab(ch);
    const int active=observed>0?observed:ch.active_equipment_tab;
    if(!explicitTab||tab==active)return evidence.ActiveRecognition();
    if(tab<=0||tab>static_cast<int>(GWL_MAX_TEMPLATES))return evidence.ActiveRecognition();
    demand(ch.account_name,ch.name,tab);
    return read(ch.account_name,ch.name,version);
}
inline ConfigurationEvidence ResolveVisibleEquipmentEvidence(const Character& ch,int tab,bool explicitTab,
    uint64_t version,ConfigurationEvidence evidence){
    return ResolveVisibleEquipmentEvidence(ch,tab,explicitTab,version,std::move(evidence),
        DemandInactiveEquipment,CurrentConfiguration);
}
void InvalidateGameplay() noexcept;
void InvalidateChangedGameplay(const std::string& name,uint32_t map,uint32_t profession,uint32_t race,uint32_t specialization) noexcept;
// Worker-only manual refresh preflight. Shares the background configuration
// claim, never issues HTTP or consumes an unrequested domain's cadence.
void RefreshConfigurationBeforeApi(const CharacterIdentity::Address& target,bool build,bool equipment) noexcept;
// Worker-side owned context and request allocation, requalified against the
// current registry before use. These do not establish domain freshness.
std::optional<GameplayContext::Sample> CurrentGameplay();
std::optional<GWL_Request> NewGameplayRequest(const GameplayContext::Sample& expected);
// Render owner only, after the explicit user action. OK means submitted.
GWL_Status ManualLoad(const GameplayContext::Sample& approved,const CharacterIdentity::Address& target);
// Worker-only bounded read entry points for existing domain brokers.
// Current is a synchronized gameplay/identity sample, never a render callback.
// The owner must fence final publication separately. No work is scheduled here.
using CurrentContext=std::function<std::optional<GWL_Context>()>;
Observation<GWL_BuildRow> ReadBuild(const GWL_Request& issued,GWL_ConfigurationScope scope,uint32_t capacity,const CurrentContext& current);
Observation<GWL_EquipmentRow> ReadEquipment(const GWL_Request& issued,GWL_ConfigurationScope scope,uint32_t capacity,const CurrentContext& current);
Observation<GWL_ItemRow> ReadInventory(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current);
Observation<GWL_ItemRow> ReadSharedInventory(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current);
Observation<GWL_ItemRow> ReadBank(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current);
Observation<GWL_MaterialRow> ReadMaterials(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current);
Observation<GWL_CollectionRow> ReadCollections(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current);
Observation<GWL_WalletRow> ReadWallet(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current);
Observation<GWL_VaultRow> ReadVault(const GWL_Request& issued,const std::vector<GWL_VaultExpected>& expected,uint32_t capacity,const CurrentContext& current);
Observation<GWL_PetRow> ReadPets(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current);
// Called only after host callbacks and the shared worker group drain.
void ShutdownAfterDrain() noexcept;
}
