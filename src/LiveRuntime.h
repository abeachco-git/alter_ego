#pragma once
#include "LiveInterface.h"
#include "LiveFailurePolicy.h"
#include "LiveAcquisition.h"
#include "LiveGameplayContext.h"
#include "LiveDiagnostics.h"
#include "CharacterBuildTypes.h"
#include "LiveConfiguration.h"
#include "LiveConfigurationPersistence.h"
#include <functional>
#include <memory>
#include <chrono>
#include <tuple>
#include <variant>

namespace AlterEgo::Live::RuntimeHost {
// Host callbacks consume a bounded in-memory snapshot only.
enum class Action { Check, Install, ImportManual, OpenFolder, Remove, Enable, Disable };
using Approval=std::variant<std::monostate,ReleaseOffer>;
struct Snapshot {
    bool provisioned=false,busy=false,installed=false,active=false;
    bool checking=false,togglePending=false;
    bool BlocksGameplay()const{return busy&&(!checking||togglePending);}
    bool updateAvailable=false,offline=false,manualSelected=false;
    bool enabled=false,sharedLayoutSuspended=false;
    bool accountEstablished=false,gameplayReady=false;
    uint64_t capabilities=0,suspendedCapabilities=0,coolingCapabilities=0;
    uint64_t degradedOperations=0,acceptedOperations=0,captureWaiting=0;
    Continuity continuity;
    std::array<FailurePolicy::Entry,27> operationHealth{};
    std::optional<uint32_t> abiMinor;
    std::optional<ReleaseOffer> candidate;
    std::optional<Identity> selectedIdentity,mappedIdentity;
    std::optional<GWL_Info> runningInfo;
    std::string availableVersion,message,activationFailure;
};
// Prepare local selection independently of remote discovery.
void Begin(const std::string& storageRoot,std::chrono::steady_clock::time_point launched) noexcept;
void Tick() noexcept;
// Only verified gameplay with local preparation or activation underway.
bool InitializingFor(const std::string& account,const std::string& character={});
Snapshot Status();
Snapshot DiagnosticStatus();
// Copy-only: bounded history and current host lease counters, no source reads.
Diagnostic::Snapshot DiagnosticHistory();
// Diagnostics only, separate from provider operation health and source authority.
void ReportAdmission(uint64_t capability,const GWL_Request& request,FailurePolicy::HostAdmission outcome) noexcept;
// Evidence eligibility (not a permission to initiate a read). Cooldown is
// deliberately excluded; callers still qualify context, receipt age and rows.
bool HasCapability(uint64_t capability) noexcept;
bool CanAcquire(uint64_t capability) noexcept;
bool Submit(Action action,const Approval& approved={}) noexcept;
// The existing render-owned one-second gameplay sampler is the sole
// publisher; identity events can only invalidate. No new polling is started.
void ObserveGameplay(const std::optional<CharacterIdentity::Address>& address,const std::string& name,
    uint32_t map,uint32_t profession,uint32_t race,uint32_t specialization,bool manualPending=false) noexcept;
// Hover only renews a bounded read demand; no direct game access or I/O.
std::string CharacterLocation(const std::string& account,const std::string& name);
void CancelLocationDemand() noexcept;
struct ConfigurationEvidence {
    Configuration::BuildConflicts buildConflicts;
    Configuration::EquipmentConflicts equipmentConflicts;
    uint64_t buildSerial=0; // zero means no fresh positive receipt
    std::shared_ptr<const BuildTemplate> activeBuild,inactiveBuild;
    uint64_t inactiveBuildSerial=0;
    int inactiveBuildTab=0;
    uint64_t equipmentSerial=0;
    int64_t equipmentObservedUs=0;
    int64_t instanceObservedUs=0;
    std::shared_ptr<const std::vector<GWL_EquipmentInstanceRow>> equipmentInstances;
    bool equipmentRetained=false;
    bool browsing=false;
    std::shared_ptr<const Configuration::Persistence::BrowsingBodies> browsingBodies;
    std::shared_ptr<const Character> activeEquipment;
    // Selection is independently qualified by a scoped active marker.
    int buildSelection=0,equipmentSelection=0;
    std::string profession;
    // Independently qualified, demand-scoped inactive display projection.
    std::shared_ptr<const Character> inactiveEquipment;
    int inactiveEquipmentTab=0;
    // Body and selection are separate receipts. Inactive display evidence
    // additionally belongs to the currently visible, unexpired demand.
    void PublishBuild(bool activeFresh,bool inactiveFresh,bool demanded,uint64_t activeSerial,uint64_t inactiveSerial,
        int selection,const std::shared_ptr<const BuildTemplate>& active,int inactiveTab,
        const std::shared_ptr<const BuildTemplate>& inactive,const Configuration::BuildConflicts& conflicts){
        // Protective facts are identity/API scoped, not display-lease scoped.
        buildConflicts=conflicts;
        if(activeFresh){
            activeBuild=active;buildSelection=selection;
            if(selection>0||active)buildSerial=activeSerial;
        }
        if(demanded&&inactiveTab>0&&inactiveTab!=buildSelection){
            inactiveBuildTab=inactiveTab;
            if(inactiveFresh&&inactive&&!inactive->is_active&&inactive->tab==inactiveTab){
                inactiveBuild=inactive;inactiveBuildSerial=inactiveSerial;
            }
        }
    }
    const BuildTemplate* BuildFor(const Character& ch,int tab)const{
        if(profession!=ch.profession)return nullptr;
        if(browsingBodies&&tab>0&&tab<=static_cast<int>(GWL_MAX_TEMPLATES)&&browsingBodies->builds[tab])
            return browsingBodies->builds[tab].get();
        if(activeBuild&&activeBuild->tab==tab&&activeBuild->profession==ch.profession)return activeBuild.get();
        if(inactiveBuild&&inactiveBuild->tab==tab&&inactiveBuild->profession==ch.profession)return inactiveBuild.get();
        return nullptr;
    }
    bool BuildSelectionConflict()const{return buildConflicts.selection.Conflict();}
    uint32_t BuildBodyConflictMask(int tab)const{return buildConflicts.BodyMask(tab);}
    bool BuildSelectionConflictFor(int tab,int retrievedActive=0)const{
        // A verified active marker can distinguish explicit inspection of
        // another tab from an active-selection dispute. Without one, protect
        // the retrieved active fallback (including an unknown active index).
        const bool selectionApplies=buildSelection>0?tab==buildSelection:
            (tab==retrievedActive||retrievedActive<=0||(activeBuild&&activeBuild->tab==tab));
        return selectionApplies&&BuildSelectionConflict();
    }
    bool BuildConflictFor(int tab,int retrievedActive=0)const{
        return BuildBodyConflictMask(tab)||BuildSelectionConflictFor(tab,retrievedActive);
    }
    // The production comparison and recognition paths share the same
    // coverage rule, including selection-only and retired-display receipts.
    void ApplyBuildCoverage(const Character& ch,int tab,BuildComparison& result)const{
        if(BuildFor(ch,tab))result.MarkPartialLiveBuild();
        else if(BuildConflictFor(tab,ch.active_build_tab))result.InvalidateBuild();
    }
    void PublishEquipment(bool activeFresh,bool inactiveFresh,bool demanded,uint64_t serial,int selection,
        const std::shared_ptr<const Character>& active,int inactiveTab,
        const std::shared_ptr<const Character>& inactive,const Configuration::EquipmentConflicts& conflicts){
        equipmentConflicts=conflicts;
        if(activeFresh){
            activeEquipment=active;equipmentSelection=selection;
            if(selection>0||active)equipmentSerial=serial;
        }
        if(demanded&&inactiveTab>0){
            inactiveEquipmentTab=inactiveTab;
            if(inactiveFresh&&inactive&&inactive->active_equipment_tab==inactiveTab&&inactiveTab!=equipmentSelection){
                inactiveEquipment=inactive;equipmentSerial=serial;
            }
        }
    }
    const Character* EquipmentFor(const Character& ch,int tab)const{
        if(profession!=ch.profession)return nullptr;
        if(browsingBodies&&tab>0&&tab<=static_cast<int>(GWL_MAX_TEMPLATES)&&browsingBodies->equipment[tab])
            return browsingBodies->equipment[tab].get();
        if(activeEquipment&&activeEquipment->active_equipment_tab==tab&&activeEquipment->profession==ch.profession)
            return activeEquipment.get();
        if(inactiveEquipment&&inactiveEquipment->active_equipment_tab==tab&&inactiveEquipment->profession==ch.profession)
            return inactiveEquipment.get();
        return nullptr;
    }
    bool EquipmentSelectionConflict()const{return equipmentConflicts.selection.Conflict();}
    bool EquipmentSelectionConflictFor(int tab,int retrievedActive=0)const{
        const bool selectionApplies=equipmentSelection>0?tab==equipmentSelection:
            (tab==retrievedActive||retrievedActive<=0||(activeEquipment&&activeEquipment->active_equipment_tab==tab));
        return selectionApplies&&EquipmentSelectionConflict();
    }
    bool EquipmentConflictFor(int tab,int retrievedActive=0)const{
        return equipmentConflicts.BodyConflict(tab)||EquipmentSelectionConflictFor(tab,retrievedActive);
    }
    void ApplyEquipmentCoverage(const Character& ch,int tab,BuildComparison& result)const{
        if(EquipmentFor(ch,tab))result.MarkPartialLiveEquipment();
        else if(EquipmentConflictFor(tab,ch.active_equipment_tab))result.InvalidateEquipment();
    }
    int ObservedBuildTab(const Character& ch)const{
        if(profession!=ch.profession)return 0;
        return buildSerial&&buildSelection?buildSelection:browsingBodies?browsingBodies->buildSelection:0;
    }
    int ObservedEquipmentTab(const Character& ch)const{
        if(profession!=ch.profession)return 0;
        return equipmentSerial&&equipmentSelection?equipmentSelection:browsingBodies?browsingBodies->equipmentSelection:0;
    }
    // A shared receipt serial alone cannot identify independent expiration,
    // rejection or visibility changes of the selected equipment body.
    auto ComparisonKey(const Character& ch,int tab,int buildTab=0)const{
        const auto* body=EquipmentFor(ch,tab);
        if(buildTab<=0)buildTab=ObservedBuildTab(ch)>0?ObservedBuildTab(ch):ch.active_build_tab;
        const auto* build=BuildFor(ch,buildTab);
        return std::make_tuple(buildSerial,equipmentSerial,ObservedBuildTab(ch),
            ObservedEquipmentTab(ch),bool(activeBuild),body!=nullptr,
            body!=nullptr&&body==inactiveEquipment.get(),BuildSelectionConflict(),
            EquipmentSelectionConflict(),equipmentConflicts.BodyMask(tab),
            EquipmentConflictFor(tab,ch.active_equipment_tab),inactiveBuildSerial,build!=nullptr,
            build!=nullptr&&build==inactiveBuild.get(),BuildBodyConflictMask(buildTab),BuildConflictFor(buildTab,ch.active_build_tab),
            browsingBodies?browsingBodies->buildStamp:0,browsingBodies?browsingBodies->equipmentStamp:0);
    }
    // Explicit tab inspection may use an inactive body. Automatic active
    // recognition cannot treat it as evidence of the active template.
    void ExcludeInactiveBuild(){
        inactiveBuild.reset();inactiveBuildSerial=0;inactiveBuildTab=0;
    }
    ConfigurationEvidence ActiveRecognition()const{
        auto out=*this;out.inactiveEquipment.reset();out.inactiveEquipmentTab=0;out.ExcludeInactiveBuild();
        out.browsingBodies.reset();out.browsing=false;
        if(out.equipmentRetained){
            out.activeEquipment.reset();out.equipmentInstances.reset();out.equipmentSelection=0;
            out.equipmentSerial=0;out.equipmentObservedUs=0;out.instanceObservedUs=0;out.equipmentRetained=false;
        }
        return out; // retain all protective contradictions, not inactive positive evidence
    }
    template<class HasRetrievedBody>
    bool MissingSelectedEquipmentBody(const Character& ch,int tab,HasRetrievedBody hasRetrievedBody)const{
        const int observed=ObservedEquipmentTab(ch);
        return observed>0&&tab==observed&&!EquipmentFor(ch,tab)&&!hasRetrievedBody(ch,tab);
    }
};
// Preserve retrieved vector indices for existing consumers. A Live-only
// selection uses a disjoint semantic index, not an invented retrieved row.
inline constexpr int LiveBuildIndexBase=static_cast<int>(GWL_MAX_TEMPLATES);
inline bool IsLiveBuildIndex(int index){return index>LiveBuildIndexBase&&index<=2*LiveBuildIndexBase;}
inline int BuildTabForIndex(const Character& ch,int index,int observed){
    if(IsLiveBuildIndex(index))return index-LiveBuildIndexBase;
    if(index>=0&&index<static_cast<int>(ch.build_tabs.size()))return ch.build_tabs[index].tab;
    return observed;
}
inline int BrowsingBuildIndex(const Character& ch,int manual,const ConfigurationEvidence& evidence){
    const int observed=evidence.ObservedBuildTab(ch);
    if(IsLiveBuildIndex(manual)){
        const int tab=BuildTabForIndex(ch,manual,observed);
        for(size_t i=0;i<ch.build_tabs.size();++i)
            if(ch.build_tabs[i].tab==tab&&CaptureSource::FindBuild(ch,tab)==&ch.build_tabs[i])return static_cast<int>(i);
        if(evidence.BuildFor(ch,tab)||tab==observed)return manual;
        return -1;
    }
    const int index=ComparisonSelection::BuildIndex(ch,manual,ComparisonSelection::RetrievedBuildIndex(ch),observed);
    return index<0&&observed>0&&observed<=LiveBuildIndexBase?LiveBuildIndexBase+observed:index;
}
inline std::vector<int> BrowsingBuildIndices(const Character& ch,const ConfigurationEvidence& evidence){
    std::vector<int> out;
    for(size_t i=0;i<ch.build_tabs.size();++i)out.push_back(static_cast<int>(i));
    for(int tab=1;tab<=LiveBuildIndexBase;++tab)
        if((evidence.BuildFor(ch,tab)||tab==evidence.ObservedBuildTab(ch))&&
           !CaptureSource::FindBuild(ch,tab))
            out.push_back(LiveBuildIndexBase+tab);
    return out;
}
// Resolve navigation by semantic tab, never by a previous vector index.
inline int BrowsingBuildIndexForTab(const Character& ch,int tab,const ConfigurationEvidence& evidence,bool retrievedVerified){
    if(tab<=0||tab>LiveBuildIndexBase)return -1;
    if(retrievedVerified)for(size_t i=0;i<ch.build_tabs.size();++i)
        if(ch.build_tabs[i].tab==tab&&CaptureSource::FindBuild(ch,tab)==&ch.build_tabs[i])return static_cast<int>(i);
    return evidence.BuildFor(ch,tab)?LiveBuildIndexBase+tab:-1;
}
inline const BuildTemplate* BrowsingBuildSource(const Character& ch,int index,const ConfigurationEvidence& evidence){
    if(IsLiveBuildIndex(index))return evidence.BuildFor(ch,BuildTabForIndex(ch,index,0));
    const int observed=evidence.ObservedBuildTab(ch);
    return ComparisonSelection::BuildSource(ch,index,observed,evidence.BuildFor(ch,observed));
}
ConfigurationEvidence CurrentConfiguration(const std::string& account,const std::string& name,uint64_t version);
enum class CoverageUse { Retrieval, Gameplay };
CharacterScopes::LiveCoverage ConfigurationCoverage(const CharacterIdentity::Address& address,
    const Character* retrieved=nullptr,CoverageUse use=CoverageUse::Retrieval);
// Browsing only: never grant a current gameplay/capture receipt to an
// inactive character. The observation retains its original session identity.
struct RetainedConfigurationObservation {
    CharacterIdentity::Address address;
    int64_t observedUs=0;
    uint64_t serial=0;
    int selection=0;
    std::shared_ptr<const Character> body;
    int64_t selectionObservedUs=0;
    int64_t instanceObservedUs=0;
    GWL_Context instanceContext{};
    std::chrono::steady_clock::time_point instanceReceived{};
    std::shared_ptr<const std::vector<GWL_EquipmentInstanceRow>> instances{};
    std::shared_ptr<const Configuration::Persistence::BrowsingHistory> history{};
    std::shared_ptr<const Configuration::Persistence::BrowsingBodies> bodies{};
    int64_t sessionLogin=0;
    Configuration::Persistence::ScopeReceipt buildScope{},equipmentScope{};
    // Complete ALL position evidence, never inferred from optional fields or groups.
    bool instancePositionsComplete=false;
    CharacterScopes::LiveCoverage Coverage(const CharacterIdentity::Address& current,int64_t login,
        const Character& retrieved)const{
        CharacterScopes::LiveCoverage result;
        if(!bodies||!Eligible(current,login)||(sessionLogin>0&&sessionLogin!=login))return result;
        if(StampEligible(buildScope.stamp,login))
            Configuration::Persistence::ApplyCoverage(result,retrieved,CharacterScopes::Builds,buildScope,true);
        if(StampEligible(equipmentScope.stamp,login))
            Configuration::Persistence::ApplyCoverage(result,retrieved,CharacterScopes::Tabs,equipmentScope,true);
        return result;
    }
    static bool StampEligible(int64_t stamp,int64_t login){
        return login>0&&stamp>0&&stamp/1000000>=login;
    }
    // Browsing-only projection of independently admitted equipment facts.
    // Physical retrieval and configuration API timestamps do not retire them.
    int64_t InventoryDisplayStamp()const{
        return std::max({instances?instanceObservedUs:0,body?observedUs:0,bodies?bodies->equipmentStamp:0});
    }
    bool Eligible(const CharacterIdentity::Address& current,int64_t login)const{
        return CharacterIdentity::SameAddress(address,current)&&
            ((body&&StampEligible(observedUs,login))||
             (selection>0&&StampEligible(selectionObservedUs,login))||
             (instances&&StampEligible(instanceObservedUs,login))||
             (bodies&&(StampEligible(bodies->buildStamp,login)||StampEligible(bodies->equipmentStamp,login))));
    }
};
// The same already admitted ABI 1.7 snapshot used by Inventory also owns
// retained browsing. API refresh does not retire an independently admitted
// body, template rows or their marker.
using RetainedEquipmentObservation=RetainedConfigurationObservation;
inline void AttachRetainedEquipmentDisplay(ConfigurationEvidence& result,const RetainedConfigurationObservation& retained){
    result.profession=retained.address.binding.evidence.profession;
    result.PublishEquipment(true,false,false,retained.serial,retained.selection,retained.body,0,nullptr,{});
    result.equipmentObservedUs=retained.observedUs;result.equipmentRetained=true;
    if(!retained.instances)return;
    result.equipmentInstances=retained.instances;
    result.instanceObservedUs=retained.instanceObservedUs;
    if(!result.equipmentSelection||retained.selectionObservedUs<=retained.instanceObservedUs)
        for(const auto& instance:*retained.instances){
            const auto& row=instance.equipment.appearance.equipment;
            if(row.active.state==GWL_VALUE_KNOWN&&row.active.value){
                result.equipmentSelection=static_cast<int>(row.template_index)+1;break;
            }
        }
    result.equipmentSerial=retained.serial;
}
inline int RetainedEquipmentTabCount(const ConfigurationEvidence& evidence){
    int count=0;
    if(evidence.browsingBodies)
        for(int tab=1;tab<=static_cast<int>(GWL_MAX_TEMPLATES);++tab)
            if(evidence.browsingBodies->equipment[tab])count=tab;
    if(evidence.equipmentRetained&&evidence.equipmentInstances)
        for(const auto& row:*evidence.equipmentInstances)
            count=std::max(count,static_cast<int>(row.equipment.appearance.equipment.template_index)+1);
    return count;
}
template<class Catalog>
void ProjectRetainedEquipmentForDisplay(const Character& ch,int tab,ConfigurationEvidence& evidence){
    if(!evidence.equipmentRetained||!evidence.equipmentInstances||evidence.profession!=ch.profession)return;
    if(evidence.browsingBodies&&tab>0&&tab<=static_cast<int>(GWL_MAX_TEMPLATES)&&evidence.browsingBodies->equipment[tab])return;
    if(evidence.EquipmentFor(ch,tab)&&evidence.equipmentObservedUs>=evidence.instanceObservedUs)return;
    std::vector<GWL_ExtendedEquipmentRow> rows;rows.reserve(evidence.equipmentInstances->size());
    for(const auto& row:*evidence.equipmentInstances)rows.push_back(row.equipment);
    auto projected=Configuration::ProjectExtendedEquipmentTab<Catalog>(rows,
        GWL_CAP_EQUIPMENT_BINDING|GWL_CAP_EQUIPMENT_SOCKETS,ch,GWL_CONFIGURATION_ALL,tab);
    if(!projected)return;
    auto body=std::make_shared<const Character>(std::move(*projected));
    if(tab==evidence.ObservedEquipmentTab(ch))evidence.activeEquipment=std::move(body);
    else{
        if(evidence.activeEquipment&&evidence.activeEquipment->active_equipment_tab==tab)evidence.activeEquipment.reset();
        evidence.inactiveEquipment=std::move(body);evidence.inactiveEquipmentTab=tab;
    }
}
void ResolveRetainedEquipmentDisplay(const Character& ch,int tab,ConfigurationEvidence& evidence);
std::optional<RetainedConfigurationObservation> RetainedConfigurationForDisplay(
    const Character& retrieved);
ConfigurationEvidence DisplayConfiguration(const Character& ch,uint64_t version);
inline ConfigurationEvidence DisplayEquipmentConfiguration(const Character& ch,uint64_t version){
    return DisplayConfiguration(ch,version);
}
bool ConfigurationConflict(const std::string& account,const std::string& name,uint64_t version);
// Record visible inactive-tab demand; the existing watcher owns acquisition.
void DemandInactiveEquipment(const std::string& account,const std::string& name,int tab) noexcept;
// Zero retires a build demand when the visible selector returns to active.
void DemandInactiveBuild(const std::string& account,const std::string& name,int tab) noexcept;
// Frame-end retirement handles hidden, collapsed, navigated-away and missing
// character paths, including a close/reopen shorter than the lease timeout.
struct ConfigurationDemandFrame {
    explicit ConfigurationDemandFrame(const bool& visible) noexcept;
    ConfigurationDemandFrame(const ConfigurationDemandFrame&)=delete;
    ConfigurationDemandFrame& operator=(const ConfigurationDemandFrame&)=delete;
    ~ConfigurationDemandFrame();
private:
    const bool& windowVisible;
};
// Both publication and visible demand use the same verified gameplay target.
inline bool ConfigurationTargetMatches(const std::optional<GameplayContext::Sample>& sample,
    const std::string& account,const std::string& name,bool ready,uint64_t credentials){
    return sample&&ready&&credentials==sample->address.credentialGeneration&&
        sample->address.account==account&&sample->address.name==name;
}
// API compatibility is checked independently for each configuration domain.
inline bool ConfigurationContextMatches(const std::optional<GameplayContext::Sample>& sample,
    const std::string& account,const std::string& name,bool ready,uint64_t credentials,
    const GWL_Context& expected,uint64_t managementRevision,uint64_t configurationRevision){
    return managementRevision==configurationRevision&&
        ConfigurationTargetMatches(sample,account,name,ready,credentials)&&
        gwl_contract::same_context(sample->wire,expected);
}
// Render-frame admission, deliberately outside ranking/comparison caches.
// Only an explicit inactive inspection renews demand. The existing owner
// validates identity and generation; reread after renewal retires stale bodies.
inline int VisibleInactiveTab(int tab,bool explicitTab,int observed,int retrievedActive){
    const int active=observed>0?observed:retrievedActive;
    return explicitTab&&tab!=active&&tab>0&&tab<=static_cast<int>(GWL_MAX_TEMPLATES)?tab:0;
}
template<class Demand,class Read>
ConfigurationEvidence ResolveVisibleEquipmentEvidence(const Character& ch,int tab,bool explicitTab,
    uint64_t version,ConfigurationEvidence evidence,Demand demand,Read read){
    if(!VisibleInactiveTab(tab,explicitTab,evidence.ObservedEquipmentTab(ch),ch.active_equipment_tab)){
        evidence.inactiveEquipment.reset();return evidence;
    }
    demand(ch.account_name,ch.name,tab);
    return read(ch.account_name,ch.name,version);
}
inline ConfigurationEvidence ResolveVisibleEquipmentEvidence(const Character& ch,int tab,bool explicitTab,
    uint64_t version,ConfigurationEvidence evidence){
    if(evidence.browsing){
        if(VisibleInactiveTab(tab,explicitTab,evidence.ObservedEquipmentTab(ch),ch.active_equipment_tab))
            DemandInactiveEquipment(ch.account_name,ch.name,tab);
        auto out=DisplayConfiguration(ch,version);
        ResolveRetainedEquipmentDisplay(ch,tab,out);
        return out;
    }
    return ResolveVisibleEquipmentEvidence(ch,tab,explicitTab,version,std::move(evidence),
        DemandInactiveEquipment,CurrentConfiguration);
}
inline int VisibleInactiveBuildTab(const Character& ch,int tab,bool explicitTab,const ConfigurationEvidence& evidence){
    return VisibleInactiveTab(tab,explicitTab,evidence.ObservedBuildTab(ch),ch.active_build_tab);
}
template<class Demand,class Read>
ConfigurationEvidence ResolveVisibleBuildEvidence(const Character& ch,int tab,bool explicitTab,
    uint64_t version,ConfigurationEvidence evidence,Demand demand,Read read){
    const int requested=VisibleInactiveBuildTab(ch,tab,explicitTab,evidence);
    if(!requested){
        demand(ch.account_name,ch.name,0);
        evidence.ExcludeInactiveBuild();return evidence;
    }
    demand(ch.account_name,ch.name,requested);
    auto out=read(ch.account_name,ch.name,version);
    if(out.inactiveBuildTab!=requested)out.ExcludeInactiveBuild();
    return out;
}
inline ConfigurationEvidence ResolveVisibleBuildEvidence(const Character& ch,int tab,bool explicitTab,
    uint64_t version,ConfigurationEvidence evidence){
    if(evidence.browsing){
        DemandInactiveBuild(ch.account_name,ch.name,VisibleInactiveBuildTab(ch,tab,explicitTab,evidence));
        return DisplayConfiguration(ch,version);
    }
    return ResolveVisibleBuildEvidence(ch,tab,explicitTab,version,std::move(evidence),
        DemandInactiveBuild,CurrentConfiguration);
}
// Combined Compare demand renews both independent selectors before the
// caches are read. A reread of one domain must not revive another's
// excluded display body.
template<class BuildDemand,class EquipmentDemand,class Read>
ConfigurationEvidence ResolveVisibleConfigurationEvidence(const Character& ch,
    int buildTab,bool explicitBuild,int equipmentTab,bool explicitEquipment,uint64_t version,
    ConfigurationEvidence evidence,BuildDemand demandBuild,EquipmentDemand demandEquipment,Read read){
    const int requestedBuild=VisibleInactiveBuildTab(ch,buildTab,explicitBuild,evidence);
    const int requestedEquipment=VisibleInactiveTab(equipmentTab,explicitEquipment,
        evidence.ObservedEquipmentTab(ch),ch.active_equipment_tab);
    demandBuild(ch.account_name,ch.name,requestedBuild);
    if(requestedEquipment)demandEquipment(ch.account_name,ch.name,requestedEquipment);
    if(requestedBuild||requestedEquipment)evidence=read(ch.account_name,ch.name,version);
    if(!requestedBuild||!VisibleInactiveBuildTab(ch,buildTab,explicitBuild,evidence)||evidence.inactiveBuildTab!=buildTab)
        evidence.ExcludeInactiveBuild();
    if(!requestedEquipment||!VisibleInactiveTab(equipmentTab,explicitEquipment,evidence.ObservedEquipmentTab(ch),ch.active_equipment_tab)||
       evidence.inactiveEquipmentTab!=equipmentTab)evidence.inactiveEquipment.reset();
    return evidence;
}
inline ConfigurationEvidence ResolveVisibleConfigurationEvidence(const Character& ch,
    int buildTab,bool explicitBuild,int equipmentTab,bool explicitEquipment,uint64_t version,
    ConfigurationEvidence evidence){
    if(evidence.browsing){
        DemandInactiveBuild(ch.account_name,ch.name,VisibleInactiveBuildTab(ch,buildTab,explicitBuild,evidence));
        if(VisibleInactiveTab(equipmentTab,explicitEquipment,evidence.ObservedEquipmentTab(ch),ch.active_equipment_tab))
            DemandInactiveEquipment(ch.account_name,ch.name,equipmentTab);
        auto out=DisplayConfiguration(ch,version);
        ResolveRetainedEquipmentDisplay(ch,equipmentTab,out);
        return out;
    }
    return ResolveVisibleConfigurationEvidence(ch,buildTab,explicitBuild,equipmentTab,explicitEquipment,version,
        std::move(evidence),DemandInactiveBuild,DemandInactiveEquipment,CurrentConfiguration);
}
void InvalidateGameplay() noexcept;
void InvalidateChangedGameplay(const std::string& name,uint32_t map,uint32_t profession,uint32_t race,uint32_t specialization) noexcept;
// Manual refresh submits independent local acquisition in the existing
// managed worker group. Shares the configuration claim and requested cadence.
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
Observation<GWL_ExtendedBuildRow> ReadExtendedBuild(const GWL_Request& issued,GWL_ConfigurationScope scope,uint32_t capacity,const CurrentContext& current);
Observation<GWL_EquipmentInstanceRow> ReadEquipmentInstances(const GWL_Request& issued,GWL_ConfigurationScope scope,uint32_t capacity,const CurrentContext& current);
Observation<GWL_ExtendedEquipmentRow> ReadExtendedEquipment(const GWL_Request& issued,GWL_ConfigurationScope scope,uint32_t capacity,const CurrentContext& current);
Observation<GWL_BoundItemRow> ReadBoundInventory(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current);
Observation<GWL_BoundItemRow> ReadBoundSharedInventory(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current);
Observation<GWL_BoundItemRow> ReadBoundBank(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current);
Observation<GWL_AchievementPage> ReadAchievements(const GWL_Request& issued,const GWL_AchievementQuery& query,const CurrentContext& current);
Observation<VaultReadRow> ReadVaultSelected(const GWL_Request& issued,const std::vector<GWL_VaultExpected>& expected,const CurrentContext& current);
Observation<GWL_BuildRow> ReadBuild(const GWL_Request& issued,GWL_ConfigurationScope scope,uint32_t capacity,const CurrentContext& current);
Observation<GWL_EquipmentRow> ReadEquipment(const GWL_Request& issued,GWL_ConfigurationScope scope,uint32_t capacity,const CurrentContext& current);
Observation<GWL_EquipmentAppearanceRow> ReadAppearance(const GWL_Request& issued,GWL_ConfigurationScope scope,uint32_t capacity,const CurrentContext& current);
Observation<GWL_ItemRow> ReadInventory(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current);
Observation<GWL_ItemRow> ReadSharedInventory(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current);
Observation<GWL_ItemRow> ReadBank(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current);
Observation<GWL_ArmoryRow> ReadArmory(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current);
Observation<GWL_MaterialRow> ReadMaterials(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current);
Observation<GWL_CollectionRow> ReadCollections(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current);
Observation<GWL_WalletRow> ReadWallet(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current);
Observation<GWL_VaultRow> ReadVault(const GWL_Request& issued,const std::vector<GWL_VaultExpected>& expected,uint32_t capacity,const CurrentContext& current);
Observation<GWL_PetRow> ReadPets(const GWL_Request& issued,uint32_t capacity,const CurrentContext& current);
// Called only after host callbacks and the shared worker group drain.
void ShutdownAfterDrain() noexcept;
}
