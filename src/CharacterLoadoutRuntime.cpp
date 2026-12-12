#include <windows.h>
#include "CharacterLoadoutRuntime.h"
#include "GW2API.h"
#include "LiveRuntime.h"
#include "NativeAccounts.h"
#include "LibraryHost.h"
#include "LibraryView.h"
#include "ComparisonRuntime.h"
#include "ConfigurationComparisonCore.h"
#include <chrono>
#include <optional>
#include <utility>

namespace AlterEgo::CharacterLoadoutRuntime {
using namespace AlterEgo::LibraryView;
int GetActiveBuildIndex(const AlterEgo::Character& ch) {
    return ComparisonSelection::RetrievedBuildIndex(ch);
}
int GetActiveEquipmentTab(const AlterEgo::Character& ch) {
    return ch.active_equipment_tab > 0 ? ch.active_equipment_tab : 1;
}
static bool ApplicableBuild(const Live::RuntimeHost::ConfigurationEvidence& evidence,
        const Character& ch,const BuildTemplate& tab){
    return evidence.BuildFor(ch,tab.tab)!=nullptr;
}
static bool ApplicableEquipment(const Live::RuntimeHost::ConfigurationEvidence& evidence,
        const Character& ch,int tab){
    return evidence.EquipmentFor(ch,tab)!=nullptr;
}
AlterEgo::BuildComparison CalculateWithEvidence(
    const AlterEgo::SavedBuild& saved, const AlterEgo::Character& liveCharacter,
    const AlterEgo::BuildTemplate& live, int equipmentTab, bool compareExactItems,
    const Live::RuntimeHost::ConfigurationEvidence& evidence) {
    const bool useLive=ApplicableBuild(evidence,liveCharacter,live);
    const bool useEquipment=ApplicableEquipment(evidence,liveCharacter,equipmentTab);
    const bool equipmentConflict=evidence.EquipmentConflictFor(equipmentTab,liveCharacter.active_equipment_tab);
    const bool buildConflict=evidence.BuildConflictFor(live.tab,liveCharacter.active_build_tab);
    std::optional<ConfigurationComparison::BuildFallback> fallback;
    std::optional<ConfigurationComparison::EquipmentFallback> equipmentFallback;
    if(useLive)fallback=ConfigurationComparison::Build(liveCharacter,*evidence.BuildFor(liveCharacter,live.tab),buildConflict);
    if(useEquipment)equipmentFallback=ConfigurationComparison::Equipment(liveCharacter,*evidence.EquipmentFor(liveCharacter,equipmentTab),equipmentConflict);
    // A selection marker alone is not an equipment body. Do not infer
    // missing slots or use a shared relic from an unretrieved template.
    if(evidence.MissingSelectedEquipmentBody(liveCharacter,equipmentTab,
        [](const Character& ch,int tab){return CaptureSource::HasEquipment(ch,tab);})){
        equipmentFallback.emplace();
        equipmentFallback->value.profession=liveCharacter.profession;
        equipmentFallback->value.active_equipment_tab=equipmentTab;
    }
    auto result=AlterEgo::ComparisonRuntime::Calculate(saved,liveCharacter,fallback?fallback->value:live,equipmentTab,compareExactItems,{
        LiveCompanionSlots,RevenantTypedContext,CanonicalCompanionIdentity,
        [](bool legend,uint32_t id){return ResolveProfessionChoice(legend,id).name;},
        GearSlotDisplayName,ResolveGearInfusionCapacity},
        equipmentFallback?&equipmentFallback->value:nullptr);
    evidence.ApplyBuildCoverage(liveCharacter,live.tab,result);
    if(equipmentConflict&&!useEquipment)result.InvalidateEquipment();
    result.ClassifySources([&](const ComparisonRow& row){
        if(IsGearComparisonGroup(row.group))return equipmentFallback?equipmentFallback->Source(row):ComparisonSource::RetrievedApi;
        if(!useLive)return ComparisonSource::RetrievedApi;
        return fallback&&fallback->IsApi(row)?ComparisonSource::ApiFallback:ComparisonSource::PartialLive;
    });
    return result;
}
AlterEgo::BuildComparison CalculateSavedVsLiveComparison(
    const SavedBuild& saved,const Character& ch,const BuildTemplate& tab,int equipmentTab,bool compareExactItems){
    const auto revision=GW2API::GetCharacterDataRevision();
    const auto evidence=Live::RuntimeHost::ResolveVisibleConfigurationEvidence(ch,tab.tab,true,equipmentTab,true,revision,
        Live::RuntimeHost::CurrentConfiguration(ch.account_name,ch.name,revision));
    return CalculateWithEvidence(saved,ch,tab,equipmentTab,compareExactItems,evidence);
}

// Expected identity, actual recognition and evidence are distinct. Both
// Characters and automatic Compare consume the same ranked candidate results.
const AlterEgo::SavedBuild* FindCompatibleLoadout(const AlterEgo::Character& ch,const std::string& id){
    for(const auto& saved:AlterEgo::GW2API::GetSavedBuilds())
        if(saved.id==id&&saved.profession==ch.profession)return &saved;
    return nullptr;
}
AlterEgo::CharacterLoadout::Choice ExpectedLoadout(const AlterEgo::Character& ch){
    using namespace AlterEgo::CharacterLoadout;
    const auto address=CharacterAddressFor(ch);
    if(!address)return {};
    return Resolve(AlterEgo::NativeAccounts::ExpectedLoadout(address->Reference()),[&](const auto& id){
        return FindCompatibleLoadout(ch,id)!=nullptr;
    });
}
struct RankedRecognition {
    std::string candidateId,matchedId;
    AlterEgo::ConfigurationHealth health;
    bool source=false,credible=false;
};
static RankedRecognition RankCharacterLoadouts(const AlterEgo::Character& ch,int buildIndex,int equipTab,bool credibleOnly,
        const Live::RuntimeHost::ConfigurationEvidence& evidence){
    RankedRecognition best;
    const auto* selected=ComparisonSelection::BuildSource(ch,buildIndex,evidence.ObservedBuildTab(ch),evidence.activeBuild.get());
    if(!selected)return best;
    const auto address=CharacterAddressFor(ch);
    const auto unique=address?AlterEgo::NativeAccounts::ResolveCharacterEvidence(address->account,address->binding.evidence):std::nullopt;
    const bool verifiedSource=address&&unique&&AlterEgo::CharacterIdentity::SameAddress(*address,*unique);
    for(const auto& saved:AlterEgo::GW2API::GetSavedBuilds()){
        if(saved.profession!=ch.profession)continue;
        const auto compared=CalculateWithEvidence(saved,ch,*selected,equipTab,false,evidence);
        auto health=AlterEgo::SummarizeHealth(compared);
        const auto& e=health.evidence;
        const bool source=verifiedSource&&saved.source_identity&&saved.source_identity->Matches(*address);
        const auto type=AlterEgo::ClassifyTemplateMatch(compared);
        bool gearVerified=compared.EquipmentCovered();
        for(const auto& row:compared.Rows())
            if(AlterEgo::IsCharacterEquipmentMatchGroup(row.group)&&(!row.verified||!row.matches))gearVerified=false;
        const bool credible=e.Full()||(type==AlterEgo::TemplateMatchStatus::Exact&&e.buildMatches>=3)||
            (type==AlterEgo::TemplateMatchStatus::SkillsDiffer&&gearVerified)||
            (source&&e.buildMatches>=3&&e.buildMatches>e.buildDifferences);
        if(e.Full()&&best.matchedId.empty())best.matchedId=saved.id;
        if(!e.Meaningful()||(credibleOnly&&!credible))continue;
        if(best.candidateId.empty()||AlterEgo::PreferRecognition(e,best.health.evidence,source,best.source)){
            best.candidateId=saved.id;best.health=std::move(health);best.source=source;best.credible=credible;
        }
    }
    return best;
}
std::string RankComparisonCandidate(const Character& ch,int buildIndex,int equipTab,const Live::RuntimeHost::ConfigurationEvidence& evidence){
    return RankCharacterLoadouts(ch,buildIndex,equipTab,false,evidence).candidateId;
}
std::string BestCharacterLoadout(const Character& ch,int buildIndex,int equipTab){
    auto evidence=Live::RuntimeHost::CurrentConfiguration(ch.account_name,ch.name,GW2API::GetCharacterDataRevision());
    evidence.ExcludeInactiveBuild(); // no implicit inactive build demand outside visible inspection
    return RankComparisonCandidate(ch,buildIndex,equipTab,evidence);
}
const ActiveSavedBuildMatch& GetLoggedInSavedBuildMatch(const AlterEgo::Character& ch) {
    static ActiveSavedBuildMatch cached;
    static std::pair<std::string,std::string> key;
    static uint64_t charRevision=0,libraryRevision=0,assignmentRevision=0;
    static bool priorConflict=false;
    static decltype(Live::RuntimeHost::ConfigurationEvidence{}.ComparisonKey(ch,0)) priorEvidenceKey{};
    static int buildTab=-99,equipTab=-99;
    static std::chrono::steady_clock::time_point updated{};
    const auto currentKey=std::make_pair(ch.account_name,ch.name);
    const auto cr=AlterEgo::GW2API::GetCharacterDataRevision(),lr=AlterEgo::GW2API::GetBuildLibraryRevision();
    const auto ar=AlterEgo::NativeAccounts::LoadoutPreferenceRevision();
    const auto now=std::chrono::steady_clock::now();
    const auto evidence=Live::RuntimeHost::CurrentConfiguration(ch.account_name,ch.name,cr).ActiveRecognition();
    const int observedBuild=evidence.ObservedBuildTab(ch),observedEquipment=evidence.ObservedEquipmentTab(ch);
    const int bi=ComparisonSelection::BuildIndex(ch,-1,GetActiveBuildIndex(ch),observedBuild);
    const int et=ComparisonSelection::EquipmentTab(0,GetActiveEquipmentTab(ch),observedEquipment);
    const auto* selectedBuild=ComparisonSelection::BuildSource(ch,bi,observedBuild,evidence.activeBuild.get());
    const bool currentBuild=selectedBuild&&ApplicableBuild(evidence,ch,*selectedBuild);
    const bool currentEquipment=ApplicableEquipment(evidence,ch,et);
    // An inactive display receipt cannot resolve a contradiction about
    // active selection, even when the retrieved active index names that tab.
    const bool activeBody=evidence.activeEquipment&&evidence.activeEquipment->active_equipment_tab==et&&
        evidence.activeEquipment->profession==ch.profession;
    const bool conflict=(observedBuild>0&&!selectedBuild)||(evidence.equipmentConflict&&!activeBody)||
        (evidence.EquipmentConflictFor(et,ch.active_equipment_tab)&&!currentEquipment)||
        (!currentBuild&&(evidence.BuildSelectionConflict()||
            evidence.BuildConflictFor(selectedBuild?selectedBuild->tab:ch.active_build_tab,ch.active_build_tab)));
    const auto evidenceKey=evidence.ComparisonKey(ch,et,selectedBuild?selectedBuild->tab:observedBuild);
    if(priorConflict==conflict&&priorEvidenceKey==evidenceKey&&key==currentKey&&charRevision==cr&&libraryRevision==lr&&assignmentRevision==ar&&
        buildTab==bi&&equipTab==et&&now-updated<std::chrono::milliseconds(500))return cached;
    priorConflict=conflict;priorEvidenceKey=evidenceKey;key=currentKey;charRevision=cr;libraryRevision=lr;assignmentRevision=ar;
    buildTab=bi;equipTab=et;updated=now;cached={};
    using Mode=AlterEgo::CharacterLoadout::Mode;
    const auto choice=ExpectedLoadout(ch);
    if(choice.mode==Mode::None)return cached;
    cached.show=true;
    cached.explicitChoice=choice.mode==Mode::Explicit;
    if(conflict){
        cached.name="Configuration changed";
        cached.tooltip=observedBuild>0&&!selectedBuild?"Active build tab has no unambiguous retrieved template. Refresh the character to reconcile its selection.":"Previously observed Live build or equipment contradicted retrieved API data. Loadout match remains unverified until comparable evidence resolves it.";
        if(cached.explicitChoice)if(const auto* expected=FindCompatibleLoadout(ch,choice.id)){
            cached.id=expected->id;cached.name=expected->name;
        }
        return cached;
    }
    const auto ranked=RankCharacterLoadouts(ch,bi,et,true,evidence);
    cached.matchedId=ranked.matchedId;
    const auto* expected=FindCompatibleLoadout(ch,cached.explicitChoice?choice.id:ranked.candidateId);
    if(!expected){cached.name="No matching Loadout";cached.tooltip=(currentBuild||currentEquipment)?"Automatic recognition found no credible candidate in the available partial Live and retrieved API evidence.":"Automatic recognition found no credible candidate in retrieved data.";return cached;}
    cached.id=expected->id;cached.name=expected->name;
    AlterEgo::ConfigurationHealth health;
    if(cached.explicitChoice){
        if(selectedBuild)health=AlterEgo::SummarizeHealth(CalculateWithEvidence(*expected,ch,*selectedBuild,et,false,evidence));
        else health=AlterEgo::SummarizeHealth(AlterEgo::BuildComparison{});
    }else health=ranked.health;
    cached.evidence=health.evidence;
    cached.full=health.evidence.Full();
    if(cached.full)cached.matchedId=cached.id;
    cached.warnings=health.warnings;
    cached.tooltip=(cached.explicitChoice?"Expected: ":"Automatic candidate: ")+cached.name;
    if(cached.full)cached.tooltip+="\nVerified functional match";
    else for(const auto& detail:health.details)cached.tooltip+="\n"+detail;
    if(!cached.matchedId.empty()&&cached.matchedId!=cached.id)
        if(const auto* match=FindCompatibleLoadout(ch,cached.matchedId))cached.tooltip+="\nMatched: "+match->name;
    cached.tooltip+=health.evidence.partialLiveBuild?
        (health.evidence.buildApiFallback?"\nBuild: partial Live + retrieved API fallback":"\nBuild: partial Live"):
        "\nBuild: retrieved API";
    cached.tooltip+=health.evidence.partialLiveEquipment?
        (health.evidence.equipmentApiFallback?"\nEquipment: partial Live + retrieved API fallback":"\nEquipment: partial Live"):
        "\nEquipment: retrieved API";
    return cached;
}
} // namespace AlterEgo::CharacterLoadoutRuntime
