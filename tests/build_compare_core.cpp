#include "../src/CharacterRosterView.h"
#include "../src/SkillEditCore.h"
#include "../src/BuildCompareCore.h"
#include "../src/EquipmentCaptureCore.h"
#include "../src/CharacterBuildTypes.h"
#include "../src/ComposableSemantics.h"
#include "../src/EquipmentChoiceCore.h"
#include "../src/GearEditCore.h"
#include "../src/LoadoutAlertCore.h"
#include "../src/ConfigurationComparisonCore.h"
#include "../src/LiveConfigurationPersistence.h"
#include "../src/LiveRuntime.h"
#include <cassert>
#include <nlohmann/json.hpp>
#include <vector>
#include <map>
namespace {
#include "SocketCatalog.h"
struct ExtendedBuildCatalog {
    struct Spec {uint32_t id;int verified_at=1;std::string profession;bool elite=false;std::vector<uint32_t> major_traits;};
    struct Skill {uint32_t id;int verified_at=1;std::string type;std::vector<std::string> professions;};
    static std::vector<uint32_t> GetProfessionSpecIds(const std::string&){return {};}
    static std::optional<Spec> GetSpecInfo(uint32_t){return {};}
    static std::optional<Skill> GetSkillInfo(uint32_t id){
        if(id==42)return Skill{id,1,"Utility",{"Ranger"}};
        return {};
    }
};
void ExtendedBuildRegression(){
    using namespace AlterEgo;
    namespace C=Live::Configuration;
    namespace SE=SkillEdit;
    GWL_ExtendedBuildRow row{};row.build.active={GWL_VALUE_KNOWN,1};
    row.aquatic.applicability=GWL_APPLICABLE;
    row.aquatic.skills[0]={GWL_VALUE_KNOWN,0};
    row.aquatic.skills[1]={GWL_VALUE_KNOWN,42};
    row.aquatic.skills[3]={GWL_VALUE_KNOWN,999};
    row.ranger.applicability=GWL_APPLICABLE;
    row.ranger.pets[0]={GWL_VALUE_KNOWN,7};
    row.ranger.pets[1]={GWL_VALUE_KNOWN,0};
    row.ranger.pets[3]={GWL_VALUE_KNOWN,999};
    const auto legends=[](uint32_t id){return id==1||id==2?"Legend"+std::to_string(id):std::string{};};
    const auto project=[&](uint64_t caps,const std::string& profession){
        return C::ProjectExtendedBuildTab<ExtendedBuildCatalog>({row},caps,profession,GWL_CONFIGURATION_ACTIVE,1,legends);
    };
    const auto caps=GWL_CAP_AQUATIC_SKILLS|GWL_CAP_RANGER_SELECTIONS;
    const auto metadata=C::BuildMetadata(std::vector<GWL_ExtendedBuildRow>{row},caps,GWL_CONFIGURATION_ACTIVE,1,0);
    assert((metadata.skills==std::vector<uint32_t>{42,999}));
    assert((metadata.pets==std::vector<uint32_t>{7,999})&&metadata.legends.empty());
    auto inactive=row;inactive.build.index=1;inactive.build.active.value=0;
    inactive.aquatic.skills[1].value=55;
    inactive.ranger.pets[0].value=8;
    auto all=C::BuildMetadata(std::vector<GWL_ExtendedBuildRow>{row,inactive},caps,GWL_CONFIGURATION_ALL,1,0);
    assert(all.skills==metadata.skills&&all.pets==metadata.pets);
    all=C::BuildMetadata(std::vector<GWL_ExtendedBuildRow>{row,inactive},caps,GWL_CONFIGURATION_ALL,1,2);
    assert((all.skills==std::vector<uint32_t>{42,55,999}));
    assert((all.pets==std::vector<uint32_t>{7,8,999}));
    auto ranger=project(caps,"Ranger");
    assert(ranger&&ranger->aquatic_skills.empty_slots==1&&ranger->aquatic_skills.utilities[0]==42);
    assert(ranger->aquatic_skills.utilities[2]==999&&!(ranger->aquatic_skills.empty_slots&8));
    assert(ranger->pets_known&&ranger->pets.terrestrial[0]==7&&ranger->pets_empty_slots==2);
    assert(!ranger->pets.aquatic[0]&&ranger->pets.aquatic[1]==999);
    const auto rangerReceipt=Cache::LiveConfigurationStore::Receipt{C::Persistence::BuildFields(1,&*ranger)};
    const auto admittedRanger=C::Persistence::AdmittedBuild(*ranger,rangerReceipt);
    assert(admittedRanger&&admittedRanger->pets_known&&admittedRanger->pets_empty_slots==2&&
        admittedRanger->pets.terrestrial[0]==7&&admittedRanger->aquatic_skills.empty_slots==1&&
        admittedRanger->aquatic_skills.utilities[0]==42);
    const auto payload=SE::CaptureCompanionPayload<nlohmann::json>(
        {ranger->pets.terrestrial[0],ranger->pets.terrestrial[1],ranger->pets.aquatic[0],ranger->pets.aquatic[1]},
        {},false,[](const std::string&){return 0u;},0,ranger->pets_empty_slots);
    const auto slots=SE::JsonCompanionSlots(payload,UINT32_MAX);
    assert(slots.Known(0)&&slots.values[0]==7&&slots.Known(1)&&!slots.values[1]&&!slots.Known(2)&&slots.Known(3)&&slots.values[3]==999);
    Character owner;owner.profession="Ranger";
    owner.scope_stamps[CharacterScopes::Index(CharacterScopes::Builds)]=1;
    auto retrieved=*ranger;
    retrieved.aquatic_skills.utilities[1]=43;
    retrieved.aquatic_skills.elite=44;
    retrieved.pets.aquatic[0]=8;
    owner.build_tabs={retrieved};
    auto merged=ConfigurationComparison::Build(owner,*ranger,false);
    assert(merged.value.aquatic_skills.empty_slots==1&&merged.value.aquatic_skills.utilities[0]==42);
    assert(merged.value.aquatic_skills.utilities[1]==43&&merged.value.aquatic_skills.elite==44);
    assert(merged.value.pets_empty_slots==2&&merged.value.pets.aquatic[0]==8);
    assert(merged.aquaticApiSlots==20&&merged.petApiSlots==4);
    ComparisonRow comparison;comparison.group="Aquatic skills";comparison.field="Utilities";
    assert(merged.Source(comparison)==ComparisonSource::CompatibleApiLive);
    comparison.field="Heal";assert(merged.Source(comparison)==ComparisonSource::PartialLive);
    comparison.field="Elite";assert(merged.Source(comparison)==ComparisonSource::ApiFallback);
    comparison.group="Ranger pets";comparison.field="Terrestrial 2";
    assert(merged.Source(comparison)==ComparisonSource::PartialLive);
    comparison.field="Aquatic 1";assert(merged.Source(comparison)==ComparisonSource::ApiFallback);
    owner.build_tabs[0].aquatic_skills.heal=55;owner.build_tabs[0].aquatic_skills.empty_slots=0;
    owner.build_tabs[0].pets.terrestrial[1]=9;owner.build_tabs[0].pets_empty_slots=0;
    merged=ConfigurationComparison::Build(owner,*ranger,false);
    assert(!merged.Any()&&merged.value.aquatic_skills.empty_slots==1&&merged.value.pets_empty_slots==2);
    auto other=owner.build_tabs[0];other.tab=2;other.pets.terrestrial[0]=10;
    owner.build_tabs.push_back(other);
    const auto current=[&](int tab)->const BuildTemplate*{return tab==1?&*ranger:nullptr;};
    const auto noSelection=[](int){return false;};
    const auto protectedTab=[](int tab){return tab==2?2u:0u;};
    auto members=ConfigurationComparison::PetMembership(owner,true,true,1,2,current,noSelection,protectedTab);
    assert(members.tabs.size()==1&&members.tabs[0].tab==1&&members.tabs[0].pets.terrestrial[0]==7);
    assert(!members.tabs[0].pets.terrestrial[1]&&!members.tabs[0].pets.aquatic[0]);
    assert(members.Live(1,0)&&!members.Live(1,1)&&!members.Live(2,0));
    const auto noProtection=[](int){return 0u;};
    members=ConfigurationComparison::PetMembership(owner,true,true,1,2,current,noSelection,noProtection);
    assert(members.tabs.size()==2&&members.tabs[1].tab==2&&members.tabs[1].pets.terrestrial[0]==10);
    assert(!members.Live(2,0));
    members=ConfigurationComparison::PetMembership(owner,true,false,1,2,current,noSelection,noProtection);
    assert(members.tabs.size()==1&&members.Live(1,0));
    members=ConfigurationComparison::PetMembership(owner,false,true,1,2,current,noSelection,noProtection);
    assert(members.tabs.empty());
    auto third=*ranger;third.tab=3;third.pets.terrestrial[0]=11;
    const auto allCurrent=[&](int tab)->const BuildTemplate*{return tab==1?&*ranger:tab==3?&third:nullptr;};
    members=ConfigurationComparison::PetMembership(owner,true,false,1,2,allCurrent,noSelection,noProtection);
    assert(members.tabs.size()==2&&members.tabs[1].tab==3&&members.Live(3,0));
    assert(!project(GWL_CAP_AQUATIC_SKILLS,"Ranger"));
    row={};row.build.active={GWL_VALUE_KNOWN,1};
    row.terrestrial_legends.applicability=GWL_APPLICABLE;
    row.terrestrial_legends.legends[0].legend_id={GWL_VALUE_KNOWN,2};
    row.terrestrial_legends.legends[1].legend_id={GWL_VALUE_KNOWN,1};
    auto rev=project(GWL_CAP_REVENANT_LEGENDS,"Revenant");
    assert(rev&&rev->legends_known&&rev->configured_legend_pairs==1);
    assert(rev->legends.terrestrial[0]=="Legend2"&&rev->legends.terrestrial[1]=="Legend1");
    assert(!rev->terrestrial_skills.heal&&!rev->terrestrial_skills.empty_slots);
    const auto revReceipt=Cache::LiveConfigurationStore::Receipt{C::Persistence::BuildFields(1,&*rev)};
    const auto admittedRev=C::Persistence::AdmittedBuild(*rev,revReceipt);
    assert(admittedRev&&admittedRev->legends.terrestrial[0]=="Legend2"&&admittedRev->legends.terrestrial[1]=="Legend1");
    row.terrestrial_legends.legends[0].legend_id.value=3;
    auto uncatalogued=project(GWL_CAP_REVENANT_LEGENDS,"Revenant");
    assert(uncatalogued&&uncatalogued->configured_legend_codes[0]==3&&!uncatalogued->legends_empty_slots);
    auto preserved=C::Persistence::AdmittedBuild(*uncatalogued,Cache::LiveConfigurationStore::Receipt{C::Persistence::BuildFields(1,&*uncatalogued)});
    assert(preserved&&preserved->configured_legend_codes[0]==3&&!preserved->legends_empty_slots);
    row.terrestrial_legends.legends[0].legend_id.value=2;
    auto apiRev=*rev;std::swap(apiRev.legends.terrestrial[0],apiRev.legends.terrestrial[1]);
    C::Differences diff;
    const auto* pair=revReceipt.Find(Cache::LiveConfigurationStore::Kind::LegendPair,1,0);assert(pair);
    C::Persistence::CompareExtendedBuildField(diff,apiRev,*pair,C::Persistence::OriginalLegendCode);
    assert(diff.comparable==(1u<<27)&&!diff.Conflict());
    apiRev.legends.terrestrial[0]="Legend3";
    diff={};C::Persistence::CompareExtendedBuildField(diff,apiRev,*pair,C::Persistence::OriginalLegendCode);
    assert(diff.contradictory==(1u<<27));
    SE::CompanionProjection expected,observed;
    expected.Set(0,1);expected.Set(1,2);observed.Set(0,2);observed.Set(1,1);
    const auto canonical=[](uint32_t id){return id;};
    auto aligned=SE::AlignConfiguredLegendPair(expected,observed,0,canonical);
    assert(aligned.values==expected.values&&aligned.recorded==expected.recorded);
    assert(observed.values[0]==2&&observed.values[1]==1);
    observed={};observed.Set(0,2);
    aligned=SE::AlignConfiguredLegendPair(expected,observed,0,canonical);
    assert(!aligned.Known(0)&&aligned.Known(1)&&aligned.values[1]==2);
    observed.Set(1,3);
    aligned=SE::AlignConfiguredLegendPair(expected,observed,0,canonical);
    assert(aligned.Known(0)&&aligned.values[0]==3&&aligned.values[1]==2);
}
void LiveCompleteCoverageRegression(){
    using namespace AlterEgo;
    namespace C=ConfigurationComparison;
    BuildTemplate build;build.tab=1;build.profession="Warrior";build.is_active=true;
    SavedBuild saved;saved.profession=build.profession;
    for(size_t i=0;i<3;++i){
        build.specializations[i].explicitly_empty=true;
        saved.specializations[i].explicitly_empty=true;
    }
    build.terrestrial_skills.empty_slots=31;
    assert(C::CompleteLiveBuild(build,saved,0)); // qualified zeroes are complete
    build.terrestrial_skills.empty_slots=30;
    assert(!C::CompleteLiveBuild(build,saved,0)); // one unknown is not empty
    build.terrestrial_skills.empty_slots=31;
    saved.aquatic_skills.heal=42;
    assert(!C::CompleteLiveBuild(build,saved,0));
    build.aquatic_skills.empty_slots=31;
    assert(C::CompleteLiveBuild(build,saved,0));
    build.specializations[0]={};build.specializations[0].spec_id=7;
    assert(!C::CompleteLiveBuild(build,saved,0));
    build.specializations[0].empty_traits=7;
    assert(C::CompleteLiveBuild(build,saved,0));
    Character gear;gear.profession="Warrior";gear.active_equipment_tab=1;
    for(uint32_t slot=1;slot<=GWL_EQUIP_RELIC;++slot){
        EquipmentItem row;row.tab=1;row.slot=Live::Configuration::EquipmentSlot(slot);row.explicitly_empty=true;
        gear.equipment.push_back(row);
    }
    assert(C::CompleteLiveEquipment(gear,1));
    gear.equipment.pop_back();assert(!C::CompleteLiveEquipment(gear,1));
    std::vector<std::string> positions;
    for(uint32_t slot=1;slot<=GWL_EQUIP_RELIC;++slot)positions.emplace_back(Live::Configuration::EquipmentSlot(slot));
    assert(CaptureSource::LiveEquipmentPositionFailure(gear,1,{"runes"},positions).empty());
    assert(CaptureSource::LiveEquipmentPositionFailure(gear,1,{"relic"},positions)=="Relic equipment position is not recorded.");
    gear.equipment.erase(std::remove_if(gear.equipment.begin(),gear.equipment.end(),
        [](const auto& row){return row.slot=="HelmAquatic";}),gear.equipment.end());
    assert(CaptureSource::LiveEquipmentPositionFailure(gear,1,{"runes"},positions).empty());
    assert(!CaptureSource::LiveEquipmentPositionFailure(gear,1,{"aquatic"},positions).empty());
    assert(CaptureSource::LiveEquipmentPositionFailure(gear,2,{"runes"},positions)=="Equipment tab does not match the capture.");
    BuildComparison comparison;comparison.MarkLiveBuild(true);comparison.MarkLiveEquipment(true);
    assert(comparison.BuildCovered()&&comparison.EquipmentCovered()&&comparison.UsesLiveBuild()&&comparison.UsesLiveEquipment());
    assert(!comparison.PartialLiveBuild()&&!comparison.PartialLiveEquipment());
    comparison.MarkPartialLiveEquipment();
    assert(!comparison.EquipmentCovered()&&comparison.UsesLiveEquipment());
    BuildTemplate rev;rev.tab=1;rev.profession="Revenant";rev.legends_known=true;rev.configured_legend_pairs=1;
    rev.specializations[2].explicitly_empty=true;
    rev.legends.terrestrial[0]="Legend2";rev.legends.terrestrial[1]="Legend1";
    rev.configured_legend_codes[0]=2;rev.configured_legend_codes[1]=1;
    auto retrieved=rev;retrieved.legends.terrestrial[0]="Legend1";retrieved.legends.terrestrial[1]="Legend2";
    retrieved.terrestrial_skills.heal=123;
    assert(C::FillCompatibleLegendSkills(rev,retrieved,0,0));
    assert(rev.terrestrial_skills.heal==123&&rev.legends.terrestrial[0]=="Legend1"&&rev.configured_legend_codes[0]==1);
    rev.terrestrial_skills={};
    assert(!C::FillCompatibleLegendSkills(rev,retrieved,0,1u<<27));
    retrieved.legends.terrestrial[1]="Legend3";
    assert(!C::FillCompatibleLegendSkills(rev,retrieved,0,0));
}
void SocketHistoryProtectionRegression(){
    using namespace AlterEgo;
    namespace C=Live::Configuration;
    namespace P=C::Persistence;
    namespace S=Cache::LiveConfigurationStore;
    Character old;old.active_equipment_tab=1;old.profession="Necromancer";
    EquipmentItem item;item.tab=1;item.slot="WeaponAquaticB";item.id=100;
    item.upgrades={21,22};item.upgrades_observed=true;old.equipment={item};
    const int slot=GWL_EQUIP_WEAPON_AQUATIC_B;
    const S::Retained base{{S::Kind::Item,1,slot,0,1,{100}},200,100};
    const S::Retained complete{{S::Kind::Upgrades,1,slot,100,1,{21}},200,100};
    C::EquipmentConflicts protection;
    P::RetainEquipmentAttributeProtection(protection,old,{base,complete});
    assert(protection.BodyMask(1)[slot]==8u); // confirmed removal, not partial
    auto newer=base;newer.observedUs=201;
    protection={};P::RetainEquipmentAttributeProtection(protection,old,{newer,complete});
    assert(!protection.BodyProtected(1)); // no new base/old socket blending
    auto newerApi=complete;newerApi.apiUs=200+RefreshEngine::PrecedenceUs-1;
    protection={};P::RetainEquipmentAttributeProtection(protection,old,{base,newerApi});
    assert(protection.BodyProtected(1));
    ++newerApi.apiUs;
    protection={};P::RetainEquipmentAttributeProtection(protection,old,{base,newerApi});
    assert(!protection.BodyProtected(1));
    S::Retained unknown{{S::Kind::Upgrade1,1,slot,100,1,{4}},200,100};
    protection={};P::RetainEquipmentAttributeProtection(protection,old,{base,unknown});
    assert(!protection.BodyProtected(1));
    S::Retained positive{{S::Kind::Upgrade2,1,slot,100,2,{3,42}},200,100};
    P::RetainEquipmentAttributeProtection(protection,old,{base,unknown,positive});
    assert(protection.BodyMask(1)[slot]==8u); // independent positive contradiction
    positive.field.values[1]=21;
    protection={};P::RetainEquipmentAttributeProtection(protection,old,{base,unknown,positive});
    assert(!protection.BodyProtected(1)); // incomplete evidence cannot assert removal
    old.equipment[0].stat_id=61;
    const S::Retained stat{{S::Kind::Stat,1,slot,100,0,{}},200,100};
    protection={};P::RetainEquipmentAttributeProtection(protection,old,{base,stat});
    assert(protection.BodyMask(1)[slot]==4u);
    protection={};P::RetainEquipmentAttributeProtection(protection,old,{newer,stat});
    assert(!protection.BodyProtected(1));
    auto empty=old;empty.equipment[0].stat_id=0;empty.equipment[0].stat_explicitly_empty=true;
    const auto fields=P::EquipmentFields(1,&empty,false);
    const S::Receipt receipt{fields};
    auto admitted=P::AdmittedEquipment(empty,receipt);
    assert(admitted&&admitted->equipment[0].stat_explicitly_empty&&!admitted->equipment[0].stat_id);
    C::EquipmentObservation diff;
    P::CompareAdmittedComponents(old,&*admitted,diff,true);
    assert(diff.body.slots[slot].contradictory==4u);
    P::CompareAdmittedComponents(empty,&*admitted,diff,true);
    assert(!diff.body.slots[slot].contradictory);
    empty.equipment[0].stat_explicitly_empty=false;
    admitted=P::AdmittedEquipment(empty,S::Receipt{P::EquipmentFields(1,&empty,false)});
    assert(admitted&&!admitted->equipment[0].stat_explicitly_empty);
}
void SharedConfigurationBrowsingRegression(){
    using namespace AlterEgo;
    namespace P=Live::Configuration::Persistence;
    namespace R=Live::RuntimeHost;
    Character identity;identity.profession="Warrior";
    BuildTemplate build;build.tab=1;build.profession=identity.profession;build.is_active=true;
    for(auto& spec:build.specializations)spec.explicitly_empty=true;
    build.terrestrial_skills.empty_slots=31;build.aquatic_skills.empty_slots=31;
    P::Receipt active{P::BuildFields(1,&build)};
    assert(P::CompleteBuildFields(active,1,identity.profession));
    auto inactive=build;inactive.tab=2;inactive.is_active=false;
    inactive.terrestrial_skills.heal=42;inactive.terrestrial_skills.empty_slots=30;
    P::Receipt second{P::BuildFields(2,&inactive,false)};
    P::BrowsingHistory history;history.Observe(active,100000000);history.Observe(second,101000000);
    Character gear;gear.profession=identity.profession;gear.active_equipment_tab=2;
    for(uint32_t pos=1;pos<=GWL_EQUIP_RELIC;++pos){
        EquipmentItem item;item.tab=2;item.slot=Live::Configuration::EquipmentSlot(pos);item.explicitly_empty=true;
        gear.equipment.push_back(item);
    }
    P::Receipt complete{P::EquipmentFields(2,&gear)};
    assert(P::CompleteEquipmentFields<SocketCatalog>(complete,identity,2));
    history.Observe(complete,102000000);
    auto partial=complete;partial.fields.pop_back();
    assert(!P::CompleteEquipmentFields<SocketCatalog>(partial,identity,2));
    P::ScopeReceipt coverage;coverage.all=true;coverage.selection=true;coverage.members=3;coverage.complete=3;
    assert(coverage.Covers());coverage.complete=1;assert(!coverage.Covers());
    coverage.complete=3;coverage.all=false;assert(!coverage.Covers());
    // Explicit empty replaces a previous positive, omitted fields do not.
    BuildTemplate clear;clear.tab=2;clear.profession=identity.profession;clear.terrestrial_skills.empty_slots=1;
    history.Observe(P::Receipt{P::BuildFields(2,&clear,false)},103000000);
    history.Observe(P::Receipt{},104000000); // no receipt, no age advance
    auto bodies=history.Project(identity.profession,[](uint32_t){return std::string{};});
    assert(bodies.buildStamp==103000000&&bodies.equipmentStamp==102000000);
    R::ConfigurationEvidence evidence;evidence.profession=identity.profession;evidence.browsing=true;
    evidence.browsingBodies=std::make_shared<const P::BrowsingBodies>(std::move(bodies));
    assert(evidence.ObservedBuildTab(identity)==1&&evidence.ObservedEquipmentTab(identity)==2);
    assert(evidence.BuildFor(identity,1)&&evidence.BuildFor(identity,2));
    assert(R::BrowsingBuildIndices(identity,evidence)==std::vector<int>({R::LiveBuildIndexBase+1,R::LiveBuildIndexBase+2}));
    assert(R::BrowsingBuildIndex(identity,-1,evidence)==R::LiveBuildIndexBase+1);
    assert(R::BrowsingBuildSource(identity,R::LiveBuildIndexBase+2,evidence)==evidence.BuildFor(identity,2));
    assert(R::BrowsingBuildIndexForTab(identity,2,evidence,false)==R::LiveBuildIndexBase+2);
    assert(R::BrowsingBuildIndexForTab(identity,3,evidence,false)==-1);
    assert(R::BuildTabForIndex(identity,R::LiveBuildIndexBase+2,1)==2);
    auto retrieved=identity;retrieved.build_tabs.push_back(inactive);
    assert(R::BrowsingBuildIndex(retrieved,R::LiveBuildIndexBase+2,evidence)==0);
    assert(R::BrowsingBuildIndexForTab(retrieved,2,evidence,true)==0);
    assert(R::BrowsingBuildIndexForTab(retrieved,2,evidence,false)==R::LiveBuildIndexBase+2);
    assert(R::BrowsingBuildIndices(retrieved,evidence)==std::vector<int>({0,R::LiveBuildIndexBase+1}));
    assert(!evidence.BuildFor(identity,2)->terrestrial_skills.heal);
    assert(evidence.BuildFor(identity,2)->terrestrial_skills.empty_slots==31);
    assert(evidence.EquipmentFor(identity,2)->equipment.size()==GWL_EQUIP_RELIC);
    assert(!evidence.ActiveRecognition().BuildFor(identity,1)&&!evidence.ActiveRecognition().EquipmentFor(identity,2));
    // A newer complete empty socket collection may arrive without exact
    // coordinates. It cannot preserve an older installed coordinate.
    Character occupied;occupied.profession=identity.profession;occupied.active_equipment_tab=2;
    EquipmentItem weapon;weapon.tab=2;weapon.slot="WeaponA1";weapon.id=101;
    weapon.upgrades={77};weapon.upgrades_observed=true;
    weapon.upgrade_positions[0]={SocketPositionState::Installed,77};
    occupied.equipment={weapon};
    history.Observe(P::Receipt{P::EquipmentFields(2,&occupied,false)},105000000);
    occupied.equipment[0].upgrades.clear();occupied.equipment[0].upgrade_positions={};
    history.Observe(P::Receipt{P::EquipmentFields(2,&occupied,false)},106000000);
    const auto after=history.Project(identity.profession,[](uint32_t){return std::string{};});
    const auto& equipment=after.equipment[2]->equipment;
    const auto found=std::find_if(equipment.begin(),equipment.end(),[](const auto& item){return item.slot=="WeaponA1";});
    assert(found!=equipment.end()&&found->upgrades_observed&&found->upgrades.empty());
    assert(found->upgrade_positions[0].state!=SocketPositionState::Installed);
}
void ExtendedSocketRegression(){
    using namespace AlterEgo;
    namespace C=Live::Configuration;
    namespace P=C::Persistence;
    Character owner;owner.profession="Necromancer";owner.active_equipment_tab=1;
    GWL_ExtendedEquipmentRow extended{};
    auto& row=extended.appearance.equipment;
    row.slot=GWL_EQUIP_WEAPON_AQUATIC_B;row.active={GWL_VALUE_KNOWN,1};
    row.state=GWL_SLOT_OCCUPIED;row.item_id={GWL_VALUE_KNOWN,100};
    extended.sockets.upgrades[0]=extended.sockets.upgrades[1]=GWL_APPLICABLE;
    for(auto& app:extended.sockets.infusions)app=GWL_INAPPLICABLE;
    extended.binding.account_bound={GWL_VALUE_KNOWN,0};
    extended.binding.character_bound={GWL_VALUE_KNOWN,1};
    extended.binding.owner_state=GWL_OWNER_KNOWN;
    std::memcpy(extended.binding.bound_character,"Other",5);
    {
        // Newer API retrieval retired the legacy projected body, but the
        // independently admitted all-template snapshot is still retained.
        namespace R=Live::RuntimeHost;
        owner.equipment.resize(1);
        owner.equipment[0].tab=1;owner.equipment[0].slot="WeaponAquaticB";
        owner.equipment[0].id=101;owner.equipment[0].stat_id=999;
        GWL_EquipmentInstanceRow active{};active.equipment=extended;
        active.equipment.appearance.equipment.stat_id={GWL_VALUE_KNOWN,123};
        auto inactive=active;
        auto& inactiveRow=inactive.equipment.appearance.equipment;
        inactiveRow.template_index=1;inactiveRow.active={GWL_VALUE_KNOWN,0};
        inactiveRow.stat_id={GWL_VALUE_KNOWN,0};
        R::RetainedEquipmentObservation retained;
        retained.address.binding.evidence.profession=owner.profession;
        retained.serial=7;retained.instanceObservedUs=100000000;
        retained.instances=std::make_shared<const std::vector<GWL_EquipmentInstanceRow>>(
            std::vector<GWL_EquipmentInstanceRow>{active,inactive});
        R::ConfigurationEvidence evidence;
        R::AttachRetainedEquipmentDisplay(evidence,retained);
        assert(evidence.equipmentRetained&&evidence.ObservedEquipmentTab(owner)==1&&R::RetainedEquipmentTabCount(evidence)==2);
        R::ProjectRetainedEquipmentForDisplay<SocketCatalog>(owner,1,evidence);
        const auto* selected=evidence.EquipmentFor(owner,1);
        assert(selected&&selected->equipment.front().id==100&&selected->equipment.front().stat_id==123);
        R::ProjectRetainedEquipmentForDisplay<SocketCatalog>(owner,2,evidence);
        selected=evidence.EquipmentFor(owner,2);
        assert(selected&&selected->equipment.front().id==100&&selected->equipment.front().stat_explicitly_empty);
        assert(evidence.instanceObservedUs==100000000);
        owner.equipment.clear();
    }
    const auto verify=[&](GWL_U32 first,GWL_U32 second,const std::vector<uint32_t>& expected,bool complete){
        row.upgrades[0]=first;row.upgrades[1]=second;
        auto projected=C::ProjectExtendedEquipmentTab<SocketCatalog>({extended},GWL_CAP_EQUIPMENT_SOCKETS|GWL_CAP_EQUIPMENT_BINDING,owner,GWL_CONFIGURATION_ACTIVE,1);
        assert(projected&&projected->equipment.size()==1);
        const auto& item=projected->equipment.front();
        assert(item.slot=="WeaponAquaticB"&&item.id==100);
        assert(item.liveBinding&&item.liveBinding->accountBound==false&&item.binding=="Character"&&item.bound_to=="Other");
        assert(item.upgrades==expected&&item.upgrades_observed==complete);
        assert(item.infusions.empty()&&item.infusions_observed);
        Cache::LiveConfigurationStore::Receipt receipt{P::EquipmentFields(1,&*projected,true,true)};
        auto admitted=P::AdmittedEquipment(*projected,receipt);
        assert(admitted&&admitted->equipment.front().upgrades==expected);
        assert(admitted->equipment.front().liveBinding==item.liveBinding&&admitted->equipment.front().bound_to=="Other");
        assert(admitted->equipment.front().upgrades_observed==complete);
        const auto& positions=admitted->equipment.front().upgrade_positions;
        const size_t explicitUnused=(first.state==GWL_VALUE_KNOWN&&!first.value&&extended.sockets.upgrades[0]==GWL_APPLICABLE?1u:0u)+
            (second.state==GWL_VALUE_KNOWN&&!second.value&&extended.sockets.upgrades[1]==GWL_APPLICABLE?1u:0u);
        assert(SocketEvidence::UnusedPositions(positions,std::nullopt,expected.size(),complete)==explicitUnused);
        if(first.value==77&&first.state==GWL_VALUE_KNOWN)assert(positions[0].state==SocketPositionState::Installed&&positions[0].id==77);
        if(second.state==GWL_VALUE_KNOWN&&!second.value&&extended.sockets.upgrades[1]==GWL_APPLICABLE)
            assert(positions[1].state==SocketPositionState::Unused);
        assert(CaptureSource::SocketCaptureFailure(*admitted,1,{"aquatic"},[](const auto&){return true;}).empty()==complete);
        auto stale=item;stale.upgrades={78};stale.upgrades_observed=true;stale.bound_to="Hero";stale.liveBinding.reset();owner.equipment={stale};
        auto selected=ConfigurationComparison::Equipment(owner,&*admitted,1,false);
        assert(selected&&selected->value.equipment.front().upgrades==expected);
        assert(selected->value.equipment.front().bound_to=="Other");
    };
    const GWL_U32 rage{GWL_VALUE_KNOWN,77},other{GWL_VALUE_KNOWN,78},empty{GWL_VALUE_KNOWN,0},unknown{};
    verify(rage,empty,{77},true);
    verify(empty,rage,{77},true);
    verify(rage,other,{77,78},true);
    verify(empty,empty,{},true);
    verify(rage,unknown,{77},false);
    verify(empty,unknown,{},false);
    verify(unknown,empty,{},false);
    verify(unknown,rage,{77},false);
    verify({GWL_VALUE_KNOWN,999},rage,{999,77},true);
    // A new item absent from reference_items still carries public identity,
    // stat selection, binding and exact socket evidence through persistence.
    row.item_id={GWL_VALUE_KNOWN,123456};row.stat_id={GWL_VALUE_KNOWN,987};
    row.upgrades[0]=rage;row.upgrades[1]=empty;
    auto missing=C::ProjectExtendedEquipmentTab<SocketCatalog>({extended},GWL_CAP_EQUIPMENT_SOCKETS|GWL_CAP_EQUIPMENT_BINDING,owner,GWL_CONFIGURATION_ACTIVE,1);
    assert(missing&&missing->equipment.front().id==123456&&missing->equipment.front().stat_id==987);
    auto retained=P::AdmittedEquipment(*missing,Cache::LiveConfigurationStore::Receipt{P::EquipmentFields(1,&*missing,true,true)});
    assert(retained&&retained->equipment.front().id==123456&&retained->equipment.front().stat_id==987);
    assert(retained->equipment.front().bound_to=="Other"&&retained->equipment.front().upgrade_positions[1].state==SocketPositionState::Unused);
    row.item_id={GWL_VALUE_KNOWN,100};row.stat_id={};
    extended.sockets.upgrades[1]=GWL_INAPPLICABLE;
    verify(rage,unknown,{77},true);
    extended.sockets.upgrades[1]=GWL_APPLICABILITY_UNKNOWN;
    verify(rage,empty,{77},true);
    assert(Live::InterpretSocket(GWL_APPLICABILITY_UNKNOWN,empty)==Live::SocketEvidence::Unknown);
    // Terrestrial single-socket weapons, armor runes and amulet enrichment
    // use the same evidence rule. A physically inapplicable position is
    // not a second empty socket.
    extended={};row.active={GWL_VALUE_KNOWN,1};row.state=GWL_SLOT_OCCUPIED;
    row.slot=GWL_EQUIP_WEAPON_A_MAIN;row.item_id={GWL_VALUE_KNOWN,101};
    row.upgrades[0]=empty;
    extended.sockets.upgrades[0]=GWL_APPLICABLE;
    extended.sockets.upgrades[1]=GWL_INAPPLICABLE;
    row.infusions[0]={GWL_VALUE_KNOWN,80};
    extended.sockets.infusions[0]=GWL_APPLICABLE;
    extended.sockets.infusions[1]=extended.sockets.infusions[2]=GWL_INAPPLICABLE;
    const auto project=[&](){
        return C::ProjectExtendedEquipmentTab<SocketCatalog>({extended},GWL_CAP_EQUIPMENT_SOCKETS,owner,GWL_CONFIGURATION_ACTIVE,1);
    };
    auto land=project();assert(land&&land->equipment.size()==1);
    assert(land->equipment[0].upgrades.empty()&&land->equipment[0].upgrades_observed);
    assert(land->equipment[0].infusions==std::vector<uint32_t>{80}&&land->equipment[0].infusions_observed);
    row.slot=GWL_EQUIP_HELM;row.item_id={GWL_VALUE_KNOWN,102};row.upgrades[0]={GWL_VALUE_KNOWN,79};
    auto armor=project();assert(armor&&armor->equipment[0].upgrades==std::vector<uint32_t>{79});
    assert(armor->equipment[0].upgrades_observed&&armor->equipment[0].infusions_observed);
    row.slot=GWL_EQUIP_AMULET;row.item_id={GWL_VALUE_KNOWN,103};
    row.upgrades[0]=unknown;extended.sockets.upgrades[0]=GWL_INAPPLICABLE;
    row.infusions[0]={GWL_VALUE_KNOWN,81};
    auto amulet=project();assert(amulet&&amulet->equipment[0].infusions==std::vector<uint32_t>{81});
    assert(amulet->equipment[0].infusions_observed);
    row.infusions[0]=empty;amulet=project();
    assert(amulet&&amulet->equipment[0].infusions.empty()&&amulet->equipment[0].infusions_observed);
    row.infusions[0]=unknown;amulet=project();
    assert(amulet&&amulet->equipment[0].infusions.empty()&&!amulet->equipment[0].infusions_observed);
}
}
int case_build_compare_core(int, char**) {
    ExtendedSocketRegression();
    SocketHistoryProtectionRegression();
    ExtendedBuildRegression();
    LiveCompleteCoverageRegression();
    SharedConfigurationBrowsingRegression();
    {
        using namespace AlterEgo;
        Character retrieved;retrieved.profession="Necromancer";
        retrieved.scope_stamps[CharacterScopes::Index(CharacterScopes::Physical)]=100;
        EquipmentItem relic;relic.slot="Relic";relic.id=20;relic.physical_supplement=true;relic.skin=42;
        retrieved.equipment={relic};
        auto observed=ResolveObservedComparisonEquipment(retrieved,"Relic",2);
        assert(observed.item&&observed.item->id==20&&!observed.physicalOnly);
        assert(!FindComparisonEquipment(retrieved.equipment,"Relic",2)); // strict capture unchanged
        assert(Live::Configuration::ComparableEquipment(retrieved,"Relic",2,true)==observed.item);
        GWL_EquipmentRow emptyRelic{};emptyRelic.slot=GWL_EQUIP_RELIC;emptyRelic.template_index=1;emptyRelic.state=GWL_SLOT_EMPTY;
        Live::Configuration::EquipmentObservation difference;
        Live::Configuration::EquipmentDifferences(retrieved,emptyRelic,difference,false);
        assert((difference.body.slots[GWL_EQUIP_RELIC].contradictory&3u)==3u);
        Character live;live.profession=retrieved.profession;live.active_equipment_tab=2;
        // The owner-approved source policy supersedes the former field
        // merge. Positive physical API relics are still valid API evidence,
        // but never supply a missing position in an admitted Live body.
        auto selected=ConfigurationComparison::Equipment(retrieved,&live,2,false);
        assert(selected&&!selected->missingBody&&selected->value.equipment.empty());
        auto positive=relic;positive.tab=2;positive.physical_supplement=false;positive.skin=0;
        retrieved.equipment[0].stat_id=99;retrieved.equipment[0].upgrades={77};
        retrieved.equipment[0].infusions={88};
        live.equipment={positive};
        selected=ConfigurationComparison::Equipment(retrieved,&live,2,false);
        const auto& current=selected->value.equipment[0];
        assert(current.id==20&&!current.skin&&!current.stat_id&&current.upgrades.empty()&&current.infusions.empty());
        live.equipment[0].id=0;live.equipment[0].explicitly_empty=true;
        selected=ConfigurationComparison::Equipment(retrieved,&live,2,false);
        assert(selected->value.equipment[0].explicitly_empty&&!selected->value.equipment[0].id);
        assert(!ConfigurationComparison::Equipment(retrieved,nullptr,2,false)); // API body selected by caller
        selected=ConfigurationComparison::Equipment(retrieved,nullptr,2,true);
        assert(selected&&selected->missingBody&&selected->value.equipment.empty());
        retrieved.equipment[0].tab=2;
        assert(ResolveObservedComparisonEquipment(retrieved,"Relic",2).item);
        assert(!ResolveObservedComparisonEquipment(retrieved,"Relic",3).item);
        retrieved.equipment.push_back(retrieved.equipment[0]);
        assert(ResolveObservedComparisonEquipment(retrieved,"Relic",2).ambiguous);
        retrieved.equipment.pop_back();retrieved.scope_stamps[CharacterScopes::Index(CharacterScopes::Physical)]=0;
        assert(!ResolveObservedComparisonEquipment(retrieved,"Relic",2).item);
    }
    {
        using namespace AlterEgo;
        using namespace Live::Configuration;
        Character prior;prior.name="Nuly";prior.account_name="account";prior.profession="Necromancer";
        prior.api_build_revision=prior.api_equipment_revision=1;
        prior.scope_stamps[CharacterScopes::Index(CharacterScopes::Builds)]=100;
        prior.scope_stamps[CharacterScopes::Index(CharacterScopes::Tabs)]=100;
        prior.active_build_tab=prior.active_equipment_tab=2;
        BuildTemplate build;build.tab=2;build.profession=prior.profession;build.is_active=true;
        build.terrestrial_skills.heal=10;prior.build_tabs={build};
        EquipmentItem item;item.tab=2;item.slot="Relic";item.id=20;prior.equipment={item};
        Conflicts conflicts;
        auto next=prior;next.age=100;
        auto stable=CompatibleRetrievedConfiguration(&prior,next,conflicts);
        assert(stable.build&&stable.equipment);
        next.api_build_revision=next.api_equipment_revision=2;
        next.scope_stamps[CharacterScopes::Index(CharacterScopes::Builds)]=200;
        next.scope_stamps[CharacterScopes::Index(CharacterScopes::Tabs)]=200;
        stable=CompatibleRetrievedConfiguration(&prior,next,conflicts);
        assert(stable.build&&stable.equipment); // unchanged API inputs, not a new Live receipt
        next.build_tabs[0].name="Renamed";
        stable=CompatibleRetrievedConfiguration(&prior,next,conflicts);
        assert(stable.build&&stable.equipment); // API template name is metadata only
        next.build_tabs[0].weapons={12,13};next.build_tabs[0].weapons_known=true;
        stable=CompatibleRetrievedConfiguration(&prior,next,conflicts);
        assert(stable.build&&stable.equipment); // supplemental weapon IDs cannot invalidate a Live build
        next.equipment[0].id=21;stable=CompatibleRetrievedConfiguration(&prior,next,conflicts);
        assert(stable.build&&!stable.equipment);
        next.equipment=prior.equipment;next.build_tabs[0].terrestrial_skills.heal=11;
        stable=CompatibleRetrievedConfiguration(&prior,next,conflicts);
        assert(!stable.build&&stable.equipment);
        next.build_tabs=prior.build_tabs;conflicts.build.selection.Compare(0,true);
        conflicts.equipment.bodies[2].slots[GWL_EQUIP_RELIC].BlockFallback(5);
        stable=CompatibleRetrievedConfiguration(&prior,next,conflicts);
        assert(!stable.build&&stable.equipment); // identical inputs preserve fallback-only protection
        conflicts.equipment.bodies[2].slots[GWL_EQUIP_RELIC].Compare(1,true);
        stable=CompatibleRetrievedConfiguration(&prior,next,conflicts);
        assert(!stable.build&&!stable.equipment); // newer source may settle a contradiction
        next=prior;next.age=100;
        stable=CompatibleRetrievedConfiguration(&prior,next,conflicts);
        assert(stable.build&&stable.equipment); // unrelated publication preserves protection
        next.name="Other";stable=CompatibleRetrievedConfiguration(&prior,next,conflicts);
        assert(!stable.build&&!stable.equipment);
        assert(!CompatibleRetrievedConfiguration(nullptr,prior,conflicts).build);
        // Current receipt comparison uses observed fields, not API revision
        // or request chronology. Recompute against the actual new API body.
        auto live=prior;live.build_tabs[0].terrestrial_skills.heal=0;
        live.build_tabs[0].terrestrial_skills.empty_slots=1;
        live.equipment[0].id=0;live.equipment[0].explicitly_empty=true;
        next=prior;next.api_build_revision=next.api_equipment_revision=2;
        next.active_build_tab=next.active_equipment_tab=1;
        BuildConflicts currentBuild;
        Persistence::CompareCurrentBuild(currentBuild,next,2,&live.build_tabs[0],nullptr);
        assert(currentBuild.selection.Conflict()&&(currentBuild.BodyMask(2)&(1u<<13)));
        EquipmentConflicts currentEquipment;
        Persistence::CompareCurrentEquipment(currentEquipment,next,2,&live,nullptr);
        assert(currentEquipment.selection.Conflict()&&currentEquipment.BodyConflict(2));
        next.active_build_tab=next.active_equipment_tab=2;
        next.build_tabs=live.build_tabs;next.equipment=live.equipment;
        currentBuild={};currentEquipment={};
        Persistence::CompareCurrentBuild(currentBuild,next,2,&live.build_tabs[0],nullptr);
        Persistence::CompareCurrentEquipment(currentEquipment,next,2,&live,nullptr);
        assert(!currentBuild.Conflict()&&!currentEquipment.Conflict());
    }
    {
        using namespace AlterEgo;
        Character retrieved;
        retrieved.scope_stamps[CharacterScopes::Index(CharacterScopes::Tabs)]=100;
        retrieved.equipment_tab_names[2]="Equipment";
        const auto empty=[&](const Character& ch,const char* slot,int tab,bool partial){
            return KnownEmptyComparisonPosition(ResolveComparisonEquipment(ch.equipment,slot,tab),
                RetrievedComparisonTabKnown(ch,tab,partial));
        };
        // A qualified, even completely empty, retrieved tab proves omission.
        // The same metadata cannot give a partial or mixed projection coverage.
        assert(empty(retrieved,"Boots",2,false)&&!empty(retrieved,"Boots",2,true));
        assert(!empty(retrieved,"Boots",3,false));
        using namespace CaptureSource;
        BuildTemplate build;build.tab=1;retrieved.build_tabs={build};
        assert(HasRetrievedEquipmentBody(retrieved,2)&&!HasEquipment(retrieved,2));
        assert(Qualified(retrieved,Required(0,0),1,2));
        assert(Qualified(retrieved,Required(1,12),1,2));
        for(int kind:{2,3,4,5,6,7,8,9,12}){
            assert(Qualified(retrieved,Required(1,kind),0,2));
            assert(!Qualified(retrieved,Required(1,kind),0,3));
        }
        assert(RetrievedSocketCaptureFailure(retrieved,2,ExactSocketKinds()).empty());
        assert(!Qualified(retrieved,Required(0,0),1,3));
        assert(EquipmentRows(retrieved,2)&&EquipmentRows(retrieved,2)->empty());
        assert(!HasRetrievedEquipmentBody(retrieved,3));
        auto unstamped=retrieved;
        unstamped.scope_stamps[CharacterScopes::Index(CharacterScopes::Tabs)]=0;
        assert(!HasRetrievedEquipmentBody(unstamped,2)&&!Qualified(unstamped,Required(0,0),1,2));
        unstamped.scope_stamps[CharacterScopes::Index(CharacterScopes::Tabs)]=-1;
        assert(!HasRetrievedEquipmentBody(unstamped,2));
        assert(SocketEvidence::RetrievedListKnown(std::vector<uint32_t>{},true));
        assert(SocketEvidence::RetrievedListKnown(std::vector<uint32_t>{42},true));
        assert(!SocketEvidence::RetrievedListKnown(std::vector<uint32_t>{},false));
        assert(!SocketEvidence::RetrievedListKnown(std::vector<uint32_t>{0},true));
        nlohmann::json oneRune={{"gear",{{"Coat",{{"rune_id",42}}}}}};
        const std::set<std::string> emptyRunes={"Helm","Shoulders","Gloves","Leggings","Boots"};
        const auto one=Composable::Semantics::Runes(oneRune,emptyRunes);
        assert(one.known&&one.counts.size()==1&&one.counts.begin()->second==1);
        assert(!Composable::Semantics::Runes(oneRune).known);
        EquipmentItem boot;boot.slot="Boots";boot.tab=2;boot.id=100;
        retrieved.equipment.push_back(boot);
        assert(!empty(retrieved,"Boots",2,false));
        retrieved.equipment.back().id=0;
        assert(!empty(retrieved,"Boots",2,false)&&!empty(retrieved,"Boots",2,true));
        retrieved.equipment.back().explicitly_empty=true;
        assert(empty(retrieved,"Boots",2,false)&&empty(retrieved,"Boots",2,true));
        retrieved.equipment.push_back(boot);
        assert(!empty(retrieved,"Boots",2,false)&&!empty(retrieved,"Boots",2,true));
        retrieved.equipment={boot};retrieved.equipment.back().physical_supplement=true;
        assert(!empty(retrieved,"Boots",2,false));
        retrieved.equipment_tab_names.clear();
        assert(!empty(retrieved,"Helm",2,false));
        retrieved.equipment.back().physical_supplement=false;
        assert(empty(retrieved,"Helm",2,false)&&!empty(retrieved,"Helm",2,true));
        retrieved.scope_stamps[CharacterScopes::Index(CharacterScopes::Tabs)]=0;
        assert(!empty(retrieved,"Helm",2,false));
        // A verified missing sigil/rune requirement differs; it is not
        // an incomplete observation merely because no item row exists.
        retrieved.equipment_tab_names[2]="Equipment";
        retrieved.scope_stamps[CharacterScopes::Index(CharacterScopes::Tabs)]=100;
        nlohmann::json expected={{"gear",{{"WeaponA1",{{"sigil_id",42}}}}}};
        nlohmann::json observed={{"gear",nlohmann::json::object()}};
        const auto required=Composable::Semantics::Sigils(expected);
        assert(Composable::Semantics::Compare(required,Composable::Semantics::Sigils(observed,
            empty(retrieved,"WeaponA1",2,false)&&empty(retrieved,"WeaponA2",2,false)))==Composable::Semantics::Verdict::Mismatch);
        assert(Composable::Semantics::Compare(required,Composable::Semantics::Sigils(observed,
            empty(retrieved,"WeaponA1",2,true)&&empty(retrieved,"WeaponA2",2,true)))==Composable::Semantics::Verdict::Unverified);
    }
    {
        using namespace AlterEgo::CaptureSource;
        struct Build{int tab;};
        struct Item{uint32_t id;std::string slot;int tab;bool physical_supplement=false;};
        struct Character{
            std::vector<Build> build_tabs;
            std::vector<Item> equipment;
            std::map<int,std::string> equipment_tab_names;
            int active_equipment_tab=0;
            AlterEgo::CharacterScopes::Stamps scope_stamps{};
        };
        Character ch{{{1},{4}},{{100,"Helm",2},{101,"Relic",0},{102,"Coat",3,true}},{},2};
        for(int kind=0;kind<=12;++kind){
            const auto update=Required(UpdateLoadoutTarget,kind);
            assert(update.build&&update.equipment);
        }
        {
        // Complete update stages only configuration, never metadata/identity.
        AlterEgo::SavedBuild prior,captured;
        prior.id="saved";prior.name="Existing";prior.notes="Keep";prior.game_mode=AlterEgo::GameMode::Raid;
        prior.game_modes={AlterEgo::GameMode::Raid,AlterEgo::GameMode::PvE};
        prior.profession="Engineer";prior.created=123;prior.original_chat_link="original";
        prior.weapons={42};prior.gear["Helm"].item_id=7;prior.gear["Helm"].stat_id=9;
        prior.gear["WeaponA1"].item_id=8;prior.relic_id=5;
        captured.name="New name";captured.profession="Engineer";
        captured.gear["Helm"].item_id=7;captured.terrestrial_skills.empty_slots=31;
        captured.aquatic_skills.heal=12;captured.relic_id=0;
        AlterEgo::BuildTemplate observed;AlterEgo::Character equipment;
        AlterEgo::EquipmentItem helm;helm.id=7;helm.slot="Helm";helm.tab=2;equipment.equipment.push_back(helm);
        auto staged=StageLoadoutCapture(prior,captured,observed,equipment,2);
        assert(staged.id==prior.id&&staged.name==prior.name&&staged.notes==prior.notes&&
            staged.created==prior.created&&staged.game_modes==prior.game_modes&&staged.original_chat_link==prior.original_chat_link);
        assert(staged.gear.at("Helm").stat_id==9&&!staged.gear.count("WeaponA1")&&
            !staged.relic_id&&staged.terrestrial_skills.empty_slots==31&&staged.aquatic_skills.heal==12&&staged.weapons==prior.weapons);
        equipment.equipment.front().stat_explicitly_empty=true;observed.weapons_known=true;
        staged=StageLoadoutCapture(prior,captured,observed,equipment,2);
        assert(!staged.gear.at("Helm").stat_id&&staged.weapons.empty());
        }
        const auto full=Required(0,0),build=Required(1,0),skills=Required(1,1),pet=Required(1,10),
            legends=Required(1,11),gear=Required(1,4),set=Required(1,12),fashion=Required(3,0);
        assert(full.build&&full.equipment&&build.build&&!build.equipment);
        assert(skills.build&&!skills.equipment&&pet.build&&!pet.equipment&&legends.build&&!legends.equipment);
        assert(!gear.build&&gear.equipment&&!set.build&&set.equipment&&!fashion.build&&fashion.equipment);
        assert(Qualified(ch,full,4,2)&&!Qualified(ch,full,3,2)&&!Qualified(ch,full,4,3));
        assert(Qualified(ch,build,4,99)&&Qualified(ch,set,0,2)&&Qualified(ch,gear,99,2));
        assert(!Qualified(ch,set,0,0)&&!Qualified(ch,set,0,3));
        assert(SameTabs(build,4,2,4,9)&&SameTabs(set,1,2,4,2)&&!SameTabs(full,4,2,4,9));
        auto duplicateBuild=ch;
        duplicateBuild.build_tabs.push_back({4});
        assert(!FindBuild(duplicateBuild,4)&&FindBuild(duplicateBuild,1));
        assert(!Qualified(duplicateBuild,full,4,2));
        assert(AlterEgo::ComparisonSelection::BuildIndex(duplicateBuild,1,0,0)==-1);
        assert(AlterEgo::ComparisonSelection::BuildIndex(duplicateBuild,-1,1,0)==-1);
        assert(AlterEgo::ComparisonSelection::BuildIndex(duplicateBuild,-1,0,4)==-1);
        assert(AlterEgo::ComparisonSelection::BuildIndex(duplicateBuild,0,1,0)==0);
        // A named tab with a shared relic is real; an arbitrary missing tab
        // cannot be resurrected by that relic or a physical supplement.
        ch.equipment_tab_names[5]="Other";
        assert(Qualified(ch,gear,0,5)&&!Qualified(ch,gear,0,6));
        ch.equipment_tab_names.erase(5);
        assert(!Qualified(ch,gear,0,5));
        auto exact=ch;
        exact.equipment.push_back({201,"Relic",2});
        exact.equipment.push_back({202,"Coat",2,true});
        const auto verify=[&]{
            const auto rows=EquipmentRows(exact,2);
            assert(rows&&rows->size()==2);
            const auto* relic=AlterEgo::FindComparisonEquipment(exact.equipment,"Relic",2);
            assert(relic&&relic->id==201);
            assert(std::count(rows->begin(),rows->end(),relic)==1);
            assert(std::none_of(rows->begin(),rows->end(),[](const auto* item){return item->id==101||item->id==202;}));
        };
        verify();std::reverse(exact.equipment.begin(),exact.equipment.end());verify();
        exact.equipment.push_back({203,"Relic",2});
        assert(!EquipmentRows(exact,2));
        assert(AlterEgo::ResolveComparisonEquipment(exact.equipment,"Relic",2).ambiguous);
        exact.equipment.pop_back();
        exact.equipment.push_back({301,"AquaticA",2});
        exact.equipment.push_back({302,"WeaponAquaticA",2});
        assert(!EquipmentRows(exact,2));
        bool draftRetained=true;
        const auto deferred=[&]{return Qualified(ch,full,4,2);};
        assert(deferred());
        ch.equipment.erase(ch.equipment.begin());ch.active_equipment_tab=1;
        assert(!deferred()&&draftRetained&&Qualified(ch,build,4,2));
        ch.build_tabs.clear();
        assert(!Qualified(ch,build,4,2)&&Qualified(ch,gear,0,1));
        ch.equipment.clear();
        assert(!Qualified(ch,gear,0,1)&&!Qualified(ch,full,4,2));
    }
    {
        using namespace AlterEgo::CaptureSource;
        struct RuneSlot {uint32_t rune_id=0;std::string rune;};
        std::map<std::string,RuneSlot> gear;
        // One positive rune and five unknown/empty placements are not six
        // copies of the first rune. The explicit per-slot ID is retained.
        for(const auto* slot:LandArmorSlots)gear[slot]={};
        gear["Coat"]={42,"Rune A"};
        assert(!UniformArmorRune(gear).id&&gear.at("Coat").rune_id==42);
        for(auto& [slot,row]:gear)row={42,"Rune A"};
        gear["Helm"].rune.clear();
        auto shared=UniformArmorRune(gear);
        assert(shared.id==42&&shared.name=="Rune A");
        gear["Boots"]={43,"Rune B"};
        assert(!UniformArmorRune(gear).id);
        gear["Boots"]={42,"Rune A"};
        gear.erase("Gloves");
        assert(!UniformArmorRune(gear).id);
        gear["Gloves"]={42,"Conflicting name"};
        shared=UniformArmorRune(gear);
        assert(shared.id==42&&shared.name.empty());
        gear["HelmAquatic"]={99,"Different underwater rune"};
        assert(UniformArmorRune(gear).id==42);
        assert(RuneCaptureSlot("Breather")&&RuneCaptureSlot("HelmAquatic")&&!RuneCaptureSlot("Relic"));
        assert(WeaponCaptureSlot("AquaticA")&&WeaponCaptureSlot("WeaponAquaticB")&&!WeaponCaptureSlot("Breather"));
    }
    {
        using namespace AlterEgo::CaptureSource;
        using namespace AlterEgo::Composable::Semantics;
        AlterEgo::Character ch;ch.active_equipment_tab=2;
        AlterEgo::EquipmentItem ring;ring.id=42;ring.slot="Ring1";ring.tab=2;ring.infusions={9};
        AlterEgo::EquipmentItem weapon;weapon.id=43;weapon.slot="WeaponA1";weapon.tab=2;weapon.upgrades={7};weapon.infusions_observed=true;
        AlterEgo::EquipmentItem helm;helm.id=44;helm.slot="Helm";helm.tab=2;helm.upgrades={8};helm.infusions_observed=true;
        ch.equipment={ring,weapon,helm};
        const auto none=[](const auto&){return false;};
        const auto failure=[&](const std::set<std::string>& kinds){return SocketCaptureFailure(ch,2,kinds,none);};
        assert(!failure(ExactSocketKinds()).empty()&&!failure({"infusions"}).empty());
        assert(!failure({"sigils"}).empty()&&!failure({"runes"}).empty());
        assert(failure({"armor","weapons","trinkets"}).empty());
        assert(ch.equipment[0].infusions==std::vector<uint32_t>{9});
        // Exact capacity recovers the old positive API behavior without
        // treating a genuinely incomplete or omitted collection as empty.
        const auto infusionCapacity=[](const auto& item)->std::optional<std::size_t>{
            return item.id==42?std::optional<std::size_t>{1}:std::nullopt;
        };
        struct Definition {uint32_t id;int verified_at;std::string type;nlohmann::json details;};
        const auto upgradeCapacity=[](const auto& item)->std::optional<std::size_t>{
            if(item.id==43)return RetrievedUpgradeCapacity(item,Definition{43,1,"Weapon",{{"type","Sword"}}});
            if(item.id==44)return RetrievedUpgradeCapacity(item,Definition{44,1,"Armor",{{"type","Helm"}}});
            return std::nullopt;
        };
        assert(SocketCaptureFailure(ch,2,ExactSocketKinds(),infusionCapacity,upgradeCapacity).empty());
        AlterEgo::BuildGearSlot exactCapture;
        assert(CaptureExactInfusions(exactCapture,ch.equipment[0],infusionCapacity(ch.equipment[0])));
        assert(exactCapture.infusion_snapshot&&exactCapture.infusion_ids==std::vector<uint32_t>{9});
        assert(!AlterEgo::SocketEvidence::InfusionsComplete(ch.equipment[0],std::optional<std::size_t>{2}));
        assert(!AlterEgo::SocketEvidence::InfusionsComplete(ch.equipment[0],std::optional<std::size_t>{0}));
        assert(!AlterEgo::SocketEvidence::UpgradesComplete(weapon, std::optional<std::size_t>{2}));
        assert(!RetrievedUpgradeCapacity(weapon,Definition{999,1,"Weapon",{{"type","Sword"}}}));
        assert(!RetrievedUpgradeCapacity(weapon,Definition{43,0,"Weapon",{{"type","Sword"}}}));
        assert(!RetrievedUpgradeCapacity(weapon,Definition{43,1,"Weapon",{{"type","Shield"}}}));
        assert(RetrievedUpgradeCapacity(weapon,Definition{43,1,"Weapon",{{"type","Greatsword"}}})==std::optional<std::size_t>{2});
        auto missing=ring;missing.infusions.clear();
        assert(!AlterEgo::SocketEvidence::InfusionsComplete(missing, std::optional<std::size_t>{1}));
        assert(AlterEgo::SocketEvidence::InfusionsComplete(missing, std::optional<std::size_t>{0}));
        missing.infusions={0};
        assert(!AlterEgo::SocketEvidence::InfusionsComplete(missing,std::optional<std::size_t>{1}));
        // Owner-reported ascended boots: a valid retrieved item with an
        // omitted infusion array and one available socket must not block
        // a complete loadout. The API capture list is not a Live receipt.
        AlterEgo::EquipmentItem boots;boots.id=45;boots.slot="Boots";boots.tab=2;
        boots.upgrades={8};boots.upgrades_observed=true;
        ch.equipment.push_back(boots);
        assert(!SocketCaptureFailure(ch,2,ExactSocketKinds(),infusionCapacity,upgradeCapacity).empty());
        assert(RetrievedSocketCaptureFailure(ch,2,ExactSocketKinds()).empty());
        AlterEgo::BuildGearSlot emptyBoots;
        assert(CaptureRetrievedInfusions(emptyBoots,boots)&&emptyBoots.infusion_snapshot&&emptyBoots.infusion_ids.empty());
        AlterEgo::BuildGearSlot reportedRing;
        assert(CaptureRetrievedInfusions(reportedRing,ring)&&reportedRing.infusion_ids==std::vector<uint32_t>{9});
        auto invalid=boots;invalid.infusions={0};ch.equipment.back()=invalid;
        assert(!RetrievedSocketCaptureFailure(ch,2,ExactSocketKinds()).empty());
        assert(!CaptureRetrievedInfusions(emptyBoots,invalid));
        ch.equipment.back()=boots;ch.equipment.back().physical_supplement=true;
        assert(!CaptureRetrievedInfusions(emptyBoots,ch.equipment.back()));
        ch.equipment.pop_back();
        // The old no-capacity path remains strict for partial Live lists.
        assert(!failure(ExactSocketKinds()).empty());
        // Complete positive and complete empty collections remain admissible.
        ch.equipment[0].infusions_observed=true;
        ch.equipment[1].upgrades_observed=true;
        ch.equipment[2].upgrades_observed=true;
        assert(failure(ExactSocketKinds()).empty());
        ch.equipment[0].infusions.clear();ch.equipment[0].infusions_observed=false;
        assert(!failure({"infusions"}).empty());
        const auto zero=[](const auto& item){return item.id==42;};
        assert(SocketCaptureFailure(ch,2,ExactSocketKinds(),zero).empty());
        AlterEgo::BuildGearSlot zeroCapture;
        assert(CaptureExactInfusions(zeroCapture,ch.equipment[0],true)&&zeroCapture.infusion_snapshot&&zeroCapture.infusion_ids.empty());
        ch.equipment[0].infusions={9}; // contradictory positive is not verified absence
        assert(!SocketCaptureFailure(ch,2,ExactSocketKinds(),zero).empty());
        auto aquatic=weapon;aquatic.slot="AquaticA";aquatic.upgrades_observed=false;
        ch.equipment.push_back(aquatic);
        assert(!failure({"aquatic"}).empty()&&failure({"sigils"}).empty());
        assert(SocketCaptureFailure(ch,3,{"infusions"},none).empty()); // no rows; source admission is independent
        // Ambiguous gear is an equipment export failure, not a failure
        // of the independently selected retrieved build source.
        AlterEgo::BuildTemplate build;build.tab=2;build.profession="Warrior";
        ch.build_tabs={build};
        ch.equipment.push_back(weapon);
        assert(SocketCaptureFailure(ch,2,ExactSocketKinds(),none)=="Equipment rows are ambiguous.");
        assert(RetrievedSocketCaptureFailure(ch,2,ExactSocketKinds())=="Equipment rows are ambiguous.");
        assert(FindBuild(ch,2)==&ch.build_tabs.front());
        ch.equipment.pop_back();
        // The semantic counts retain positive preview information; exact
        // recognition requires the same explicit collection coverage.
        nlohmann::json rune={{"gear",nlohmann::json::object()}};
        for(const char* slot:LandArmorSlots)rune["gear"][slot]["rune_id"]=8;
        auto seenRunes=Runes(rune);
        assert(seenRunes.known&&seenRunes.counts.at("id:8")==6);
        seenRunes.known=AlterEgo::SocketEvidence::UpgradesComplete(aquatic);
        assert(Compare(Runes(rune),seenRunes)==Verdict::Unverified&&seenRunes.counts.at("id:8")==6);
    }
    {
        using namespace AlterEgo::LoadoutAlert;
        assert(Next(false,false,Observation::Difference));
        assert(Next(true,true,Observation::Awaiting));
        assert(!Next(false,true,Observation::Awaiting));
        assert(!Next(true,false,Observation::Awaiting));
        assert(!Next(true,true,Observation::Match));
        assert(!Next(true,true,Observation::Unverified));
        assert(!Next(true,true,Observation::Unavailable));
    }
    {
        using AlterEgo::EquipmentChoice::ComparisonDisplayField;
        std::vector<std::string> slots={"Boots","Coat","Leggings","Gloves","Helm","Shoulders"};
        std::stable_sort(slots.begin(),slots.end(),[](const auto& a,const auto& b){
            return ComparisonDisplayField(a).rank<ComparisonDisplayField(b).rank;
        });
        assert((slots==std::vector<std::string>{"Helm","Shoulders","Coat","Gloves","Leggings","Boots"}));
        assert(ComparisonDisplayField("WeaponA1").label=="Main Hand A");
        assert(ComparisonDisplayField("WeaponAquaticB sigils").label=="Aquatic B sigils");
        assert(ComparisonDisplayField("Ring1").label=="Ring 1");
        assert(ComparisonDisplayField("Breather").label=="Aquatic Headgear");
        assert(ComparisonDisplayField("Main Hand A infusions").label=="Main Hand A infusions");
        assert(ComparisonDisplayField("Main Hand A infusions").rank==ComparisonDisplayField("WeaponA1").rank);
        assert(ComparisonDisplayField("Weapon proficiency IDs").label=="Weapon proficiency IDs");
    }
    const auto key=AlterEgo::CanonicalUtilityIds({1,2,3});
    std::array<uint32_t,3> permutation={1,2,3};
    do{assert(AlterEgo::CanonicalUtilityIds(permutation)==key);}while(std::next_permutation(permutation.begin(),permutation.end()));
    assert(AlterEgo::CanonicalUtilityIds({0,2,2})==AlterEgo::CanonicalUtilityIds({2,0,2}));
    assert(AlterEgo::CanonicalUtilityIds({1,2,2})!=key);
    assert(AlterEgo::CanonicalUtilityIds({0,2,3})!=key);
    AlterEgo::BuildComparison c;
    c.Add("Skills", "Heal", "100", "100", "Skill (name available)", "#100 (name missing)");
    c.Add("Gear", "Helm stat", "161", "168", "Berserker's", "Viper's");
    assert(c.Rows().size() == 2);
    assert(c.DifferenceCount() == 1);
    assert(c.Rows()[0].matches && !c.Rows()[1].matches);
    c.AddUnverified("Equipment stats", "Helm", "Assassin's", "Assassin's (not verified)");
    assert(c.Rows().size() == 3);
    assert(!c.Rows()[2].verified && !c.Rows()[2].matches);
    assert(c.DifferenceCount() == 1); // unknown isn't a mismatch
    assert(c.UnverifiedCount() == 1);
    {
        using namespace AlterEgo;
        using namespace AlterEgo::SkillEdit;
        CompanionProjection a,b;
        for(size_t i=0;i<4;++i){a.Set(i,static_cast<uint32_t>(i+1));b.Set(i,static_cast<uint32_t>(i+1));}
        assert(ComparableStanceContext(a,b,0,34,34));
        assert(ComparableStanceContext(a,b,1,34,34));
        b.Set(1,6);
        assert(!ComparableStanceContext(a,b,0,34,34)&&ComparableStanceContext(a,b,1,34,34));
        assert(!ComparableStanceContext(a,a,0,34,60)&&!ComparableStanceContext(a,a,0,0,0));
        auto missing=b;missing.recorded=0;
        assert(!ComparableStanceContext(a,missing,0,34,34));
        using J=nlohmann::json;
        RevenantActivePaletteEvidence evidence{};
        evidence[0]={4572,100,2,1,34};
        evidence[5]={4572,100,3,4,34};
        const auto pairs=J::array({1,2,3,4});
        J saved={{"rev_active_palettes",evidence}};
        assert(!ComparableSavedStanceContext(saved,pairs,a,a,0,34,34));
        assert(ComparableSavedStanceContext(saved,pairs,a,a,1,34,34));
        evidence[0]={4572,100,1,2,34};
        saved["rev_active_palettes"]=evidence;
        saved["inactive_rev_skills"]=J::array({101,102,103,0,0,0});
        saved["rev_inactive_context"]=J::array({J::array({2,1,34}),J::array({3,4,34})});
        assert(ComparableSavedStanceContext(saved,pairs,a,a,0,34,34));
        assert(!SavedStancePositionContextMatches(saved,pairs,34,0,1));
        evidence[0]={4572,100,256,256,256};
        saved["rev_active_palettes"]=evidence;
        assert(!ComparableSavedStanceContext(saved,pairs,a,a,0,34,34));
        assert(ComparableSavedStanceContext(J::object(),pairs,a,a,0,34,34));
        assert(!ComparableSavedStanceContext(J{{"rev_unresolved",1}},pairs,a,a,0,34,34));
        std::array<DisplaySlot,5> first{},reordered{};
        for(size_t i=0;i<5;++i)first[i]=SlotDisplay(static_cast<uint32_t>(100+i));
        reordered=first;std::swap(reordered[1],reordered[3]);
        auto name=[](uint32_t id){return std::to_string(id);};
        BuildComparison same;
        assert(AddStanceBarComparison(same,0,0,first,reordered,name,true,true));
        assert(same.DifferenceCount()==0&&same.UnverifiedCount()==0);
        BuildComparison differentContext;
        assert(AddStanceBarComparison(differentContext,0,0,first,reordered,name,true,false));
        assert(differentContext.DifferenceCount()==0&&differentContext.UnverifiedCount()==3);
        assert(differentContext.Rows()[0].savedLinks[0]==100&&differentContext.Rows()[0].liveLinks[0]==100);
        assert(HealthCategory(differentContext.Rows()[0])=="Stances");
        assert(!Recognize(differentContext).Full());
        BuildComparison second;
        assert(AddStanceBarComparison(second,0,1,first,reordered,name,true,true));
        assert(second.UnverifiedCount()==3);
        BuildComparison absent;
        assert(!AddStanceBarComparison(absent,1,1,{}, {},name,false,false));
    }
    {
        using namespace AlterEgo;
        for(const auto* group:{"Ranger pets","Revenant stances"}){
            BuildComparison missing;
            missing.SetCoverage(true,true);
            assert(missing.AddCompanion(group,"Terrestrial 1",0,8,true,true,"Unknown","Pet"));
            assert(!missing.AddCompanion(group,"Aquatic 1",0,0,false,false,"Unknown","Unknown"));
            missing.Add("Specializations","Line 1","1","1","Same","Same");
            assert(!Recognize(missing).Full()&&ClassifyTemplateMatch(missing)==TemplateMatchStatus::Different);
            BuildComparison observed;
            observed.SetCoverage(true,true);
            assert(observed.AddCompanion(group,"Terrestrial 1",8,8,true,true,"A","A"));
            assert(Recognize(observed).Full());
            assert(observed.AddCompanion(group,"Terrestrial 2",9,8,true,true,"B","A"));
            assert(!Recognize(observed).Full()&&observed.DifferenceCount()==1);
            assert(observed.AddCompanion(group,"Aquatic 1",4,4,false,false,"A","A"));
            assert(observed.UnverifiedCount()==1);
            assert(observed.Rows()[0].savedCompanion==8&&observed.Rows()[0].liveCompanion==8);
            assert(observed.Rows().back().savedCompanion==4&&observed.Rows().back().liveCompanion==0);
            assert(observed.AddCompanion(group,"Aquatic 2",4,0,true,false,"A","Empty"));
            assert(observed.Rows().back().verified&&!observed.Rows().back().matches&&observed.DifferenceCount()==2);
            assert(observed.AddCompanion(group,"Terrestrial 3",4,0,false,true,"A","Not recorded"));
            assert(!observed.Rows().back().verified&&observed.UnverifiedCount()==2);
        }
    }
    {
        using namespace AlterEgo;
        using namespace AlterEgo::SkillEdit;
        auto name=[](uint32_t id){return std::to_string(id);};
        struct Bar{uint32_t heal=0,utilities[3]={},elite=0;};
        const auto live=DisplayBar(Bar{10,{1,2,3},20});
        BuildComparison absent;
        assert(!AddSkillBarComparison(absent,"Aquatic skills",DisplayBar(Bar{}),live,name,false));
        std::optional<RevenantActivePaletteEvidence> evidence=RevenantActivePaletteEvidence{};
        (*evidence)[7]={123,0,3,4,42};
        const auto sparse=WithPaletteBar(DisplayBar(Bar{}),evidence,true,false);
        BuildComparison unresolved;
        unresolved.SetCoverage(true,true);
        assert(AddSkillBarComparison(unresolved,"Aquatic skills",sparse,live,name,false));
        assert(unresolved.Rows().size()==1&&unresolved.UnverifiedCount()==1);
        assert(unresolved.Rows()[0].saved=="Not recorded, Unresolved selection, Not recorded");
        assert(unresolved.Rows()[0].savedLinks==std::vector<uint32_t>({0,0,0}));
        BuildComparison subset,subsetMissing,subsetDifferent,unconstrained;
        std::array<DisplaySlot,5> partial{};partial[1]=SlotDisplay(2);
        assert(AddSkillBarComparison(subset,"Terrestrial skills",partial,live,name));
        assert(subset.Rows().size()==1&&!subset.DifferenceCount()&&!subset.UnverifiedCount());
        assert(AddSkillBarComparison(subsetMissing,"Terrestrial skills",partial,{},name));
        assert(subsetMissing.UnverifiedCount()==1&&!subsetMissing.DifferenceCount());
        partial[1]=SlotDisplay(99);
        assert(AddSkillBarComparison(subsetDifferent,"Terrestrial skills",partial,live,name));
        assert(subsetDifferent.DifferenceCount()==1&&!subsetDifferent.UnverifiedCount());
        assert(!AddSkillBarComparison(unconstrained,"Terrestrial skills",{},live,name));
        assert(unconstrained.Rows().empty());
        assert(!Recognize(unresolved).Full()&&ClassifyTemplateMatch(unresolved)==TemplateMatchStatus::Different);
        BuildComparison reordered;
        assert(AddSkillBarComparison(reordered,"Terrestrial skills",DisplayBar(Bar{10,{3,1,2},20}),live,name));
        assert(reordered.DifferenceCount()==0&&reordered.UnverifiedCount()==0);
        assert(reordered.Rows()[1].saved=="3, 1, 2"&&reordered.Rows()[1].savedLinks==std::vector<uint32_t>({3,1,2}));
        BuildComparison empty;
        assert(AddSkillBarComparison(empty,"Terrestrial skills",live,DisplayBar(Bar{0,{1,0,3},20},1|4),name));
        assert(empty.DifferenceCount()==2&&empty.UnverifiedCount()==0&&!empty.Rows()[1].completeSkillIds);
        assert(empty.Rows()[0].current=="Empty"&&empty.Rows()[1].current=="1, Empty, 3");
    }
    using AlterEgo::StatEquivalence;
    using AlterEgo::CompareStatDefinitions;
    const std::vector<std::string> assassinStats = {"Power", "Precision", "CritDamage"};
    const std::vector<std::string> assassinReordered = {"CritDamage", "Power", "Precision"};
    const std::vector<std::string> otherStats = {"Power", "Precision", "ConditionDamage"};
    // Different GW2 itemstat IDs with the same name + attributes are equivalent.
    assert(CompareStatDefinitions(1050, 1070, "Assassin's", "Assassin's",
        assassinStats, assassinReordered) == StatEquivalence::Matches);
    assert(CompareStatDefinitions(1050, 1050, "", "", {}, {}) == StatEquivalence::Matches);
    // Attribute mismatches and distinct stat names remain genuine differences.
    assert(CompareStatDefinitions(1050, 1070, "Assassin's", "Assassin's",
        assassinStats, otherStats) == StatEquivalence::Different);
    assert(CompareStatDefinitions(1050, 1070, "Assassin's", "Berserker's",
        assassinStats, assassinStats) == StatEquivalence::Different);
    // Same name is insufficient when itemstat metadata is incomplete.
    assert(CompareStatDefinitions(1050, 1070, "Assassin's", "Assassin's",
        {}, assassinReordered) == StatEquivalence::NotVerified);
    assert(CompareStatDefinitions(1050, 1070, "Assassin's", "Assassin's",
        {}, {}) == StatEquivalence::NotVerified);
    assert(CompareStatDefinitions(1050, 1070, "", "",
        assassinStats, assassinStats) == StatEquivalence::NotVerified);
    assert(CompareStatDefinitions(1050, 0, "Assassin's", "",
        assassinStats, {}) == StatEquivalence::NotVerified);

    {
        AlterEgo::BuildGearSlot optional;
        assert(!AlterEgo::GearEdit::HasComparisonGearRequirement(optional));
        optional.infusion_ids={0};
        assert(!AlterEgo::GearEdit::HasComparisonGearRequirement(optional));
        optional.infusion_snapshot=true;
        assert(AlterEgo::GearEdit::HasComparisonGearRequirement(optional));
        optional={};optional.sigil_id=1;
        assert(AlterEgo::GearEdit::HasComparisonGearRequirement(optional));
        optional={};optional.weapon_type="Spear";
        assert(AlterEgo::GearEdit::HasComparisonGearRequirement(optional));
    }
    // Installed legendary upgrade variants are selected effects, not exact
    // ordinary item IDs. Keep the raw multiset (and link identities) intact.
    {
        using namespace AlterEgo;
        using namespace Composable::Semantics;
        std::map<uint32_t,ItemInfo> items;
        const auto add=[&](uint32_t id,const char* name,const char* kind,const char* rarity){
            ItemInfo item;item.id=id;item.name=name;item.type="UpgradeComponent";
            item.rarity=rarity;item.details={{"type",kind}};item.verified_at=1;
            items.emplace(id,std::move(item));
        };
        add(74978,"Superior Rune of the Dragonhunter","Rune","Exotic");
        add(91432,"Superior Rune of the Dragonhunter","Rune","Legendary");
        add(91595,"Superior Rune of the Scholar","Rune","Legendary");
        add(24618,"Superior Sigil of Accuracy","Sigil","Exotic");
        add(91607,"Superior Sigil of Accuracy","Sigil","Legendary");
        add(24615,"Superior Sigil of Force","Sigil","Exotic");
        add(100,"Legendary Rune","Rune","Legendary");
        add(101,"Major Rune of the Dragonhunter","Rune","Rare");
        const auto compare=[&](const Summary& a,const Summary& b,const std::string& kind){
            return CompareUpgradeEffects(a,b,[&](uint32_t id){
                const auto it=items.find(id);
                return UpgradeEffectKey(id,it==items.end()?nullptr:&it->second,kind);
            });
        };
        nlohmann::json required={{"gear",nlohmann::json::object()}};
        for(const char* slot:CaptureSource::LandArmorSlots)required["gear"][slot]["rune_id"]=74978u;
        auto observed=required;observed["gear"]["Coat"]["rune_id"]=91432u;
        const auto a=Runes(required),b=Runes(observed);
        assert(a.counts.at("id:74978")==6&&b.counts.at("id:74978")==5&&b.counts.at("id:91432")==1);
        assert(Compare(a,b)==Verdict::Mismatch&&compare(a,b,"Rune")==Verdict::Match);
        assert(compare(b,a,"Rune")==Verdict::Match);
        observed["gear"]["Coat"]["rune_id"]=91595u;
        assert(compare(a,Runes(observed),"Rune")==Verdict::Mismatch);
        observed["gear"]["Coat"]["rune_id"]=100u;
        assert(compare(a,Runes(observed),"Rune")==Verdict::Unverified);
        observed["gear"]["Coat"]["rune_id"]=101u;
        assert(compare(a,Runes(observed),"Rune")==Verdict::Mismatch);
        observed["gear"]["Coat"]["rune_id"]=999u;
        assert(compare(a,Runes(observed),"Rune")==Verdict::Unverified);
        observed["gear"].erase("Coat");
        assert(compare(a,Runes(observed),"Rune")==Verdict::Unverified);
        assert(compare(a,Runes(observed,{"Coat"}),"Rune")==Verdict::Mismatch);
        auto water=required;water["gear"]["Helm"]["rune_id"]=91432u;
        assert(compare(a,Runes(water),"Rune")==Verdict::Match);
        assert(compare(UpgradeIds({74978},true),UpgradeIds({91432},true),"Rune")==Verdict::Match);
        assert(compare(UpgradeIds({74978},true),UpgradeIds({91432},false),"Rune")==Verdict::Unverified);
        nlohmann::json sigils={{"gear",{{"WeaponA1",{{"sigil_id",24618u},{"sigil2_id",24615u}}},
            {"WeaponB1",{{"sigil_id",24615u}}}}}};
        auto alternate=sigils;
        alternate["gear"]["WeaponA1"]={{"sigil_id",24615u}};
        alternate["gear"]["WeaponA2"]={{"sigil_id",91607u}};
        assert(compare(Sigils(sigils),Sigils(alternate),"Sigil")==Verdict::Match);
        alternate["gear"]["WeaponA2"]["sigil_id"]=24615u;
        alternate["gear"]["WeaponB1"]["sigil_id"]=91607u;
        assert(compare(Sigils(sigils),Sigils(alternate),"Sigil")==Verdict::Mismatch);
        assert(compare(UpgradeIds({24618,24615},true),UpgradeIds({24615,91607},true),"Sigil")==Verdict::Match);
        assert(compare(UpgradeIds({24618,24615},true),UpgradeIds({91607,91607},true),"Sigil")==Verdict::Mismatch);
        assert(compare(UpgradeIds({24618},true),UpgradeIds({},true),"Sigil")==Verdict::Mismatch);
        assert(compare(UpgradeIds({24618},true),UpgradeIds({91607},false),"Sigil")==Verdict::Unverified);
        assert(compare(UpgradeIds({24618},true),UpgradeIds({91432},true),"Sigil")==Verdict::Unverified);
        items[91607].verified_at=0;
        assert(compare(UpgradeIds({24618},true),UpgradeIds({91607},true),"Sigil")==Verdict::Unverified);
        assert(compare(UpgradeIds({999},true),UpgradeIds({999},true),"Sigil")==Verdict::Match);
    }
    // Weapon type and selected stat are functional requirements, not a
    // rarity or physical ID comparison. Two selectable definitions can
    // share a type while retaining distinct exact IDs.
    {
        AlterEgo::ItemInfo ordinary,legendary;
        ordinary.id=1;ordinary.verified_at=1;ordinary.type="Weapon";ordinary.rarity="Exotic";
        ordinary.details={{"type","Sword"},{"stat_choices",{1050u,1070u}}};
        legendary=ordinary;legendary.id=2;legendary.rarity="Legendary";
        using AlterEgo::EquipmentChoice::VerifiedWeaponType;
        assert(VerifiedWeaponType(1,ordinary)==VerifiedWeaponType(2,legendary));
        assert(ordinary.id!=legendary.id);
        assert(CompareStatDefinitions(1050,1070,"Assassin's","Assassin's",assassinStats,assassinReordered)==StatEquivalence::Matches);
        assert(CompareStatDefinitions(1050,1070,"Assassin's","Berserker's",assassinStats,assassinStats)==StatEquivalence::Different);
        legendary.details["type"]="Axe";
        assert(VerifiedWeaponType(1,ordinary)!=VerifiedWeaponType(2,legendary));
        legendary.details["type"]="Trident";
        assert(VerifiedWeaponType(2,legendary)=="Trident");
        legendary.verified_at=0;
        assert(VerifiedWeaponType(2,legendary).empty());
        assert(VerifiedWeaponType(2,ordinary).empty());
    }
    // Functional relic comparison does not infer a selected legendary
    // effect from the physical ID or an apparently matching display name.
    {
        using K=AlterEgo::RelicEffectIdentity;
        using V=AlterEgo::BuildComparison::Verdict;
        using AlterEgo::CompareRelicRequirement;
        assert(CompareRelicRequirement(1,"Fractal",K::Fixed,1,"Fractal",K::Fixed,false)==V::Match);
        assert(CompareRelicRequirement(1,"Fractal",K::Fixed,2,"Other",K::Fixed,false)==V::Different);
        assert(CompareRelicRequirement(1,"Fractal",K::Fixed,2,"Fractal",K::Fixed,false)==V::Match);
        assert(CompareRelicRequirement(1,"Fractal",K::Fixed,3,"Fractal",K::Configurable,false)==V::Match);
        assert(CompareRelicRequirement(3,"Fractal",K::Configurable,3,"Fractal",K::Configurable,false)==V::Match);
        assert(CompareRelicRequirement(3,"Fractal",K::Configurable,1,"Fractal",K::Fixed,false)==V::Match);
        assert(CompareRelicRequirement(1,"Fractal",K::Fixed,1,"Fractal",K::Unknown,false)==V::Unverified);
        assert(CompareRelicRequirement(1,"Fractal",K::Fixed,0,"",K::Unknown,false)==V::Unverified);
        assert(CompareRelicRequirement(1,"Fractal",K::Fixed,0,"",K::Unknown,true)==V::Different);
        assert(CompareRelicRequirement(0,"Legendary Relic",K::Unknown,1,"Fractal",K::Fixed,false)==V::Unverified);
        assert(CompareRelicRequirement(0,"Fractal",K::Unknown,1,"Fractal",K::Fixed,false)==V::Match);
        assert(CompareRelicRequirement(3,"Legendary Relic",K::Configurable,3,"Legendary Relic",K::Configurable,false)==V::Unverified);
        assert(CompareRelicRequirement(3,"Fractal",K::Configurable,3,"Other",K::Configurable,false)==V::Different);
        assert(CompareRelicRequirement(1,"Fractal",K::Fixed,3,"",K::Configurable,false)==V::Unverified);
        using AlterEgo::EquipmentChoice::ResolvedRelicName;
        assert(ResolvedRelicName("Legendary Relic","Relic of the Fractal",true)=="Relic of the Fractal");
        assert(ResolvedRelicName("Relic of the Fractal","",true)=="Relic of the Fractal");
        assert(ResolvedRelicName("Legendary Relic","",true)=="Legendary Relic");
        assert(ResolvedRelicName("","",true)=="Legendary Relic");
        assert(ResolvedRelicName("Relic of the Fractal","Legendary Relic",true)=="Relic of the Fractal");
    }
    // Regressions: a shared relic is visible in every equipment tab and must
    // be captured there; ordinary gear and gathering tools must not leak in.
    using AlterEgo::IsEquipmentInCapturedBuild;
    assert(IsEquipmentInCapturedBuild("Relic", 0, 1));
    assert(IsEquipmentInCapturedBuild("Relic", 0, 4));
    assert(IsEquipmentInCapturedBuild("Relic", 3, 3));
    assert(!IsEquipmentInCapturedBuild("Relic", 3, 1));
    assert(IsEquipmentInCapturedBuild("Coat", 2, 2));
    assert(!IsEquipmentInCapturedBuild("Coat", 0, 2));
    assert(!IsEquipmentInCapturedBuild("PowerCore", 0, 1));
    assert(!IsEquipmentInCapturedBuild("Sickle", 0, 1));

    // A true mismatch must be explicit; missing or incomplete data must not
    // be presented as an equipment mismatch.
    using AlterEgo::GearMatchStatus;
    using AlterEgo::ClassifyGearMatch;
    assert(ClassifyGearMatch(true, true, 3, false, true) == GearMatchStatus::Different);
    assert(ClassifyGearMatch(true, true, 3, true, true) == GearMatchStatus::Matches);
    assert(ClassifyGearMatch(true, true, 3, true, false) == GearMatchStatus::NotVerified);
    assert(ClassifyGearMatch(true, true, 0, true, false) == GearMatchStatus::NotVerified);
    assert(ClassifyGearMatch(false, true, 0, true, false) == GearMatchStatus::NoSavedGear);
    assert(ClassifyGearMatch(true, false, 0, true, false) == GearMatchStatus::NoRetrievedGear);

    // Missing a recorded equipment slot is a real, visible mismatch.
    assert(ClassifyGearMatch(true, true, 2, false, false, 1) == GearMatchStatus::MissingItem);
    assert(ClassifyGearMatch(true, true, 2, true, true, 1) == GearMatchStatus::MissingItem);
    // Missing API details must be flagged, but not called a verified match.
    assert(ClassifyGearMatch(true, true, 3, true, true, 0, true) == GearMatchStatus::NotVerified);
    assert(ClassifyGearMatch(true, true, 3, false, true, 0, true) == GearMatchStatus::Different);

    // Variant selection: complete match wins even if another candidate is first.
    using AlterEgo::GearMatchCandidate;
    using AlterEgo::PreferGearMatchCandidate;
    GearMatchCandidate full{GearMatchStatus::Matches, 0, 0, 25, 16};
    GearMatchCandidate oneDiff{GearMatchStatus::Different, 1, 0, 25, 16};
    GearMatchCandidate fourDiff{GearMatchStatus::Different, 4, 0, 25, 16};
    GearMatchCandidate missing{GearMatchStatus::MissingItem, 1, 1, 24, 16};
    GearMatchCandidate unknown{GearMatchStatus::NotVerified, 0, 0, 9, 16};
    GearMatchCandidate notSaved{GearMatchStatus::NoSavedGear, 0, 0, 0, 0};
    GearMatchCandidate notFetched{GearMatchStatus::NoRetrievedGear, 0, 0, 0, 16};
    assert(PreferGearMatchCandidate(full, oneDiff));
    assert(!PreferGearMatchCandidate(oneDiff, full));
    assert(PreferGearMatchCandidate(oneDiff, fourDiff));
    assert(PreferGearMatchCandidate(oneDiff, missing));
    assert(PreferGearMatchCandidate(missing, unknown));
    assert(PreferGearMatchCandidate(unknown, notFetched));
    assert(PreferGearMatchCandidate(notFetched, notSaved));
    assert(!PreferGearMatchCandidate(oneDiff, oneDiff)); // stable library order
    assert(PreferGearMatchCandidate(
        GearMatchCandidate{GearMatchStatus::NotVerified, 0, 0, 12, 15}, unknown));


    // Aggregate infusion identity/counts now contribute to full equipment
    // matching. Per-slot positions are ignored before reaching this core.
    assert(AlterEgo::IsGearComparisonGroup("Infusions"));
    assert(AlterEgo::IsCharacterEquipmentMatchGroup("Infusions"));
    assert(AlterEgo::IsCharacterEquipmentMatchGroup("Runes"));
    assert(AlterEgo::IsCharacterEquipmentMatchGroup("Sigils"));
    assert(AlterEgo::IsCharacterEquipmentMatchGroup("Equipment stats"));
    assert(AlterEgo::IsCharacterEquipmentMatchGroup("Upgrades"));
    assert(AlterEgo::IsCharacterEquipmentMatchGroup("Relic"));
    AlterEgo::BuildComparison infusionMismatch;
    infusionMismatch.Add("Equipment stats", "Ring1", "161", "161", "Berserker", "Berserker");
    infusionMismatch.Add("Infusions", "Ring1", "1", "2", "Infusion A", "Infusion B");
    size_t characterMismatches = 0, detailedMismatches = 0;
    for (const auto& row : infusionMismatch.Rows()) {
        if (AlterEgo::IsGearComparisonGroup(row.group) && !row.matches)
            ++detailedMismatches;
        if (AlterEgo::IsCharacterEquipmentMatchGroup(row.group) && !row.matches)
            ++characterMismatches;
    }
    assert(detailedMismatches == 1);
    assert(characterMismatches == 1);

    AlterEgo::BuildComparison unorderedUtilityChange;
    unorderedUtilityChange.AddSkill("Terrestrial skills", "Utilities",
        "1,2,3", "1,2,4", "Skill A, Skill B, Skill C", "Skill A, Skill B, Skill D", true);
    assert(AlterEgo::ClassifyTemplateMatch(unorderedUtilityChange) ==
           AlterEgo::TemplateMatchStatus::SkillsDiffer);

    // Saved Build Library recognition: a confirmed change restricted to
    // heal/utility/elite skills can be a near-match once gear matches.
    using AlterEgo::TemplateMatchStatus;
    using AlterEgo::ClassifyTemplateMatch;
    AlterEgo::BuildComparison exactTemplate;
    exactTemplate.Add("Specializations", "Line 3", "34", "34", "Reaper", "Reaper");
    exactTemplate.Add("Traits", "Line 3 Adept", "111", "111", "A", "A");
    exactTemplate.Add("Terrestrial skills", "Utility 2", "101", "101", "A", "A");
    exactTemplate.Add("Equipment stats", "Helm", "1", "2", "Berserker", "Assassin");
    assert(ClassifyTemplateMatch(exactTemplate) == TemplateMatchStatus::Exact);
    // Gear is classified independently; gear differences alone must never
    // masquerade as changed skills.
    AlterEgo::BuildComparison skillChange;
    skillChange.Add("Specializations", "Line 3", "34", "34", "Reaper", "Reaper");
    skillChange.AddSkill("Terrestrial skills", "Heal", "10", "11", "Heal A", "Heal B", true);
    skillChange.AddSkill("Terrestrial skills", "Utility 1", "100", "200", "A", "B", true);
    skillChange.AddSkill("Terrestrial skills", "Elite", "400", "401", "C", "D", true);
    skillChange.AddSkill("Aquatic skills", "Utility 3", "50", "51", "E", "F", true);
    skillChange.Add("Equipment stats", "Helm", "1", "1", "Same", "Same");
    assert(ClassifyTemplateMatch(skillChange) == TemplateMatchStatus::SkillsDiffer);
    skillChange.Add("Traits", "Line 3 Master", "22", "23", "X", "Y");
    assert(ClassifyTemplateMatch(skillChange) == TemplateMatchStatus::Different);
    AlterEgo::BuildComparison unknownSkill;
    unknownSkill.AddSkill("Terrestrial skills", "Utility 2", "0", "200", "(empty)", "B", false);
    assert(ClassifyTemplateMatch(unknownSkill) == TemplateMatchStatus::Different);
    AlterEgo::BuildComparison nonSkill;
    nonSkill.Add("Specializations", "Line 1", "1", "2", "A", "B");
    assert(ClassifyTemplateMatch(nonSkill) == TemplateMatchStatus::Different);
    AlterEgo::BuildComparison unverifiedTemplate;
    unverifiedTemplate.AddUnverified("Traits", "Line 2 Adept", "?", "?");
    assert(ClassifyTemplateMatch(unverifiedTemplate) == TemplateMatchStatus::Different);

    AlterEgo::BuildComparison partialUtilities;
    partialUtilities.AddSkill("Terrestrial skills","Utilities","0,2,3","1,2,3","Unknown, B, C","A, B, C",false);
    assert(partialUtilities.UnverifiedCount()==1 && partialUtilities.DifferenceCount()==0);
    assert(ClassifyTemplateMatch(partialUtilities)==TemplateMatchStatus::Different);
    assert(CompareStatDefinitions(1050,1070,"#1050","Assassin\'s",{},assassinStats)==StatEquivalence::NotVerified);
    assert(AlterEgo::CanonicalComparisonSlot("AquaticA")=="WeaponAquaticA");
    assert(AlterEgo::CanonicalComparisonSlot("Breather")=="HelmAquatic");
    assert(AlterEgo::IsGearComparisonGroup("Aquatic"));
    AlterEgo::BuildComparison health;
    health.SetCoverage(true,true);
    health.Add("Traits","Line 3","1","2","A","B");
    health.AddSkill("Terrestrial skills","Utilities","1","2","A","B",true);
    health.Add("Equipment stats","Helm","1","2","A","B");
    health.Add("Runes","Types / counts","1","2","A","B");
    health.Add("Infusion totals","AR","enough","low","150","140");
    auto summary=AlterEgo::SummarizeHealth(health);
    assert((summary.warnings==std::vector<std::string>{"Check Build","Check Equipment","Check Infusions"}));
    AlterEgo::BuildComparison armor;armor.SetCoverage(true,true);
    armor.Add("Equipment stats","Helm","1","2","A","B");
    armor.Add("Equipment stats","Coat","1","2","A","B");
    assert((AlterEgo::SummarizeHealth(armor).warnings==std::vector<std::string>{"Check Armor"}));
    AlterEgo::BuildComparison specificUnknown;
    specificUnknown.SetCoverage(true,false);
    specificUnknown.AddUnverified("Infusions","Ring1 infusions","Required","Unavailable");
    specificUnknown.AddUnverified("Infusions","Ring1 infusions","Required","Unavailable");
    specificUnknown.AddUnverified("Infusions","Ring2 infusions","Required","Unavailable");
    const auto specificHealth=AlterEgo::SummarizeHealth(specificUnknown);
    assert((specificHealth.warnings==std::vector<std::string>{"Not verified"}));
    assert((specificHealth.details==std::vector<std::string>{
        "Unverified: Infusions — Ring 1 infusions, Ring 2 infusions"}));
    assert(!specificHealth.evidence.Full());
    AlterEgo::BuildComparison noRows;
    noRows.SetCoverage(true,true);
    assert((AlterEgo::SummarizeHealth(noRows).warnings==std::vector<std::string>{"Not verified"}));
    assert(!AlterEgo::Recognize(noRows).Full());
    AlterEgo::BuildComparison exact;
    exact.SetCoverage(true,true);
    exact.Add("Traits","Line 3","1","1","A","A");
    assert(AlterEgo::Recognize(exact).Full());
    assert(AlterEgo::PreferRecognition(AlterEgo::Recognize(exact),AlterEgo::Recognize(armor)));
    exact.AddUnverified("Aquatic","Breather rune","A","Unknown");
    assert(!AlterEgo::Recognize(exact).Full());
    {
        AlterEgo::BuildComparison scoped;
        scoped.SetCoverage(true,true);
        scoped.MarkPartialLiveBuild();scoped.MarkPartialLiveEquipment();
        scoped.Add("Traits","Line 1","1","1","A","A");
        scoped.Add("Equipment stats","Coat","2","2","B","B");
        assert(!AlterEgo::Recognize(scoped).SavedRequirementsMatch());
        scoped.MarkRequirementsEvaluated();
        const auto verified=AlterEgo::Recognize(scoped);
        assert(verified.SavedRequirementsMatch()&&!verified.Full());
        const std::string rosterId="id",rosterName="Loadout",rosterTooltip="Requirements verified";
        const std::vector<std::string> rosterWarnings;
        const AlterEgo::CharacterRosterView::MatchPresentation presentation{
            rosterId,rosterName,rosterTooltip,rosterWarnings,true,verified.Full(),verified.SavedRequirementsMatch()};
        assert(presentation.show&&!presentation.full&&presentation.requirementsMatch);
        assert(verified.MatchesLoadout()&&presentation.Matches()&&presentation.Label()=="Matches - Loadout");
        const AlterEgo::CharacterRosterView::MatchPresentation incomplete{
            rosterId,rosterName,rosterTooltip,rosterWarnings,true,false,false};
        assert(incomplete.show&&!incomplete.full&&!incomplete.requirementsMatch);
        assert(AlterEgo::SummarizeHealth(scoped).warnings.empty());
        assert(AlterEgo::SummarizeHealth(scoped).details.empty());
        assert(!incomplete.Matches()&&incomplete.Label()=="Loadout");
        // Partial acquisition alone does not identify which sources verified requirements.
        auto onlyLive=scoped;
        onlyLive.ClassifySources([](const auto&){return AlterEgo::ComparisonSource::PartialLive;});
        assert(AlterEgo::Recognize(onlyLive).SourceSummary()=="Source: Live");
        auto onlyFallback=scoped;
        onlyFallback.ClassifySources([](const auto&){return AlterEgo::ComparisonSource::ApiFallback;});
        assert(AlterEgo::Recognize(onlyFallback).SourceSummary()=="Source: API");
        auto split=scoped;
        split.ClassifySources([](const auto& row){return AlterEgo::IsGearComparisonGroup(row.group)?AlterEgo::ComparisonSource::ApiFallback:AlterEgo::ComparisonSource::PartialLive;});
        assert(AlterEgo::Recognize(split).SourceSummary()=="Build: Live; equipment: API");
        auto absent=onlyLive;
        absent.AddUnverified("Aquatic","Breather rune","Required","Unavailable");
        assert(!AlterEgo::Recognize(absent).MatchesLoadout());
        assert(AlterEgo::Recognize(absent).SourceSummary()=="Source: Live");
        assert(AlterEgo::Recognize(AlterEgo::BuildComparison{}).SourceSummary().empty());
        // A resolved saved build must not acquire a generic build warning
        // just because equipment is unresolved or contradicted.
        const std::string genericBuild="Build details not fully available or recorded";
        const auto hasGenericBuild=[&](const auto& c){
            const auto health=AlterEgo::SummarizeHealth(c);
            return std::find(health.details.begin(),health.details.end(),genericBuild)!=health.details.end();
        };
        auto relicUnknown=scoped;
        relicUnknown.AddUnverified("Relic","Relic","Required","Unavailable");
        assert(!hasGenericBuild(relicUnknown));
        assert(!AlterEgo::SummarizeHealth(relicUnknown).warnings.empty());
        assert(!AlterEgo::Recognize(relicUnknown).SavedRequirementsMatch());
        auto gearInvalidated=scoped;
        gearInvalidated.InvalidateEquipment();
        assert(gearInvalidated.RequirementsDomainEvaluated(false));
        assert(!gearInvalidated.RequirementsDomainEvaluated(true));
        assert(!gearInvalidated.RequirementsEvaluated());
        assert(!hasGenericBuild(gearInvalidated));
        auto traitUnknown=scoped;
        traitUnknown.AddUnverified("Traits","Line 1 Master","Required","Unknown");
        const auto traitHealth=AlterEgo::SummarizeHealth(traitUnknown);
        assert(std::find(traitHealth.details.begin(),traitHealth.details.end(),
            "Unverified: Traits — Line 1 Master")!=traitHealth.details.end());
        assert(!traitHealth.warnings.empty());
        auto buildInvalidated=scoped;
        buildInvalidated.InvalidateBuild();
        assert(!buildInvalidated.RequirementsDomainEvaluated(false));
        assert(!AlterEgo::Recognize(buildInvalidated).SavedRequirementsMatch());
        assert(!AlterEgo::SummarizeHealth(buildInvalidated).warnings.empty());
        AlterEgo::BuildComparison unevaluatedBuild;
        unevaluatedBuild.SetCoverage(false,true);
        unevaluatedBuild.Add("Equipment stats","Coat","2","2","B","B");
        assert(hasGenericBuild(unevaluatedBuild));
        auto mixed=scoped;
        mixed.ClassifySources([](const auto& row){
            return AlterEgo::IsGearComparisonGroup(row.group)?AlterEgo::ComparisonSource::MixedApiLive:AlterEgo::ComparisonSource::PartialLive;
        });
        assert(!AlterEgo::Recognize(mixed).SavedRequirementsMatch());
        assert(!AlterEgo::SummarizeHealth(mixed).warnings.empty());
        auto conflict=scoped;conflict.InvalidateEquipment();
        assert(!AlterEgo::Recognize(conflict).SavedRequirementsMatch());
        auto difference=scoped;difference.Add("Sigils","Terrestrial Set II","1","2","A","B");
        assert(!AlterEgo::Recognize(difference).SavedRequirementsMatch());
        assert(!AlterEgo::Recognize(difference).MatchesLoadout());
        assert((AlterEgo::SummarizeHealth(difference).warnings==std::vector<std::string>{"Check Sigils"}));
        auto removed=scoped;removed.Add("Relic","Effect","20","0","Required","(empty)");
        removed.ClassifySources([](const auto&){return AlterEgo::ComparisonSource::PartialLive;});
        auto removedHealth=AlterEgo::SummarizeHealth(removed);
        assert((removedHealth.warnings==std::vector<std::string>{"Check Relic"}));
        assert((removedHealth.details==std::vector<std::string>{"Check Relic"}));
        assert(removedHealth.evidence.SourceSummary()=="Source: Live");
        removed.SetCoverage(false,false,true);
        assert((AlterEgo::SummarizeHealth(removed).warnings==std::vector<std::string>{"Check Relic"}));
        removed.InvalidateEquipment();
        assert(!removed.RequirementsDomainEvaluated(true)&&AlterEgo::SummarizeHealth(removed).evidence.unverified);
        AlterEgo::BuildComparison empty;empty.MarkRequirementsEvaluated();
        assert(!AlterEgo::Recognize(empty).SavedRequirementsMatch());
        auto compatible=scoped;
        compatible.ClassifySources([](const auto& row){
            return AlterEgo::IsGearComparisonGroup(row.group)?AlterEgo::ComparisonSource::CompatibleApiLive:AlterEgo::ComparisonSource::PartialLive;
        });
        assert(AlterEgo::Recognize(compatible).SavedRequirementsMatch()&&!AlterEgo::Recognize(compatible).Full());
        assert(AlterEgo::Recognize(compatible).SourceSummary()=="Build: Live; equipment: Live + API");
        assert(!AlterEgo::Recognize(mixed).MatchesLoadout());
    }
    {
        // Supported Live selections, including explicit empties and
        // unresolved fields, never borrow stale API choices. Independent
        // unsupported groups retain exact-template API attribution.
        using namespace AlterEgo;
        Character owner;owner.profession="Engineer";
        owner.scope_stamps[CharacterScopes::Index(CharacterScopes::Builds)]=1;
        BuildTemplate api;api.tab=3;api.profession=owner.profession;
        api.specializations[0].spec_id=7;api.specializations[0].traits[0]=11;
        api.specializations[1].spec_id=8;api.terrestrial_skills.heal=55;
        api.terrestrial_skills.utilities[0]=56;api.terrestrial_skills.elite=57;
        api.aquatic_skills.heal=90;api.weapons={12};api.weapons_known=true;
        owner.build_tabs.push_back(api);
        auto current=api;current.aquatic_skills={};current.weapons.clear();current.weapons_known=false;
        current.terrestrial_skills={};current.terrestrial_skills.empty_slots=1;
        current.specializations[1]={};current.specializations[0].traits[0]=0;
        current.specializations[0].empty_traits=1;
        auto selected=ConfigurationComparison::Build(owner,current,false);
        assert(selected.value.specializations[0].spec_id==7&&selected.value.specializations[0].empty_traits==1);
        assert(!selected.value.specializations[0].traits[0]&&!selected.value.specializations[1].spec_id);
        assert(!selected.value.terrestrial_skills.heal&&selected.value.terrestrial_skills.empty_slots==1);
        assert(!selected.value.terrestrial_skills.utilities[0]&&!selected.value.terrestrial_skills.elite);
        assert(!selected.Any()); // known contradiction protects dependent unsupported groups
        owner.build_tabs[0].specializations[0].traits[0]=0;owner.build_tabs[0].specializations[0].empty_traits=1;
        selected=ConfigurationComparison::Build(owner,current,false);
        assert(selected.aquatic&&selected.value.aquatic_skills.heal==90&&!selected.value.weapons_known&&selected.value.weapons.empty());
        assert(selected.value.terrestrial_skills.empty_slots==1&&!selected.value.terrestrial_skills.heal);
        assert(!selected.value.specializations[1].spec_id&&!selected.value.specializations[0].traits[0]);
        ComparisonRow aquatic; aquatic.group="Aquatic skills";
        ComparisonRow heal;heal.group="Terrestrial skills";heal.field="Heal";
        assert(selected.IsApi(aquatic)&&!selected.IsApi(heal));
        current.specializations[0].empty_traits=0;current.terrestrial_skills.empty_slots=0;
        selected=ConfigurationComparison::Build(owner,current,false);
        assert(!selected.value.terrestrial_skills.heal&&!selected.value.specializations[1].spec_id);
        assert(!ConfigurationComparison::Build(owner,current,true).Any());
        assert(!ConfigurationComparison::Build(owner,current,false,2u).Any());
        current.aquatic_skills.empty_slots=31;
        selected=ConfigurationComparison::Build(owner,current,false);
        assert(!selected.Any()&&selected.value.aquatic_skills.empty_slots==31&&!selected.value.weapons_known&&selected.value.weapons.empty());
    }
    {
        using namespace AlterEgo::SkillEdit;
        AlterEgo::SkillBar bar;
        bar.empty_slots=31;
        const auto empty=DisplayBar(bar,bar.empty_slots);
        const auto unknown=DisplayBar(bar);
        auto positive=empty;positive[0]=SlotDisplay(9);positive[2]=SlotDisplay(10);
        const auto name=[](uint32_t id){return std::to_string(id);};
        AlterEgo::BuildComparison same,different,reverse,unavailable;
        assert(AlterEgo::AddSkillBarComparison(same,"Terrestrial skills",empty,empty,name));
        assert(same.Rows().size()==3&&!same.UnverifiedCount()&&!same.DifferenceCount());
        assert(AlterEgo::AddSkillBarComparison(different,"Terrestrial skills",positive,empty,name));
        assert(different.DifferenceCount()==2&&!different.UnverifiedCount());
        assert(AlterEgo::AddSkillBarComparison(reverse,"Terrestrial skills",empty,positive,name));
        assert(reverse.DifferenceCount()==2&&!reverse.UnverifiedCount());
        assert(AlterEgo::AddSkillBarComparison(unavailable,"Terrestrial skills",empty,unknown,name));
        assert(unavailable.UnverifiedCount()==3&&!unavailable.DifferenceCount());
    }
    AlterEgo::BuildComparison knownEmpty;
    knownEmpty.AddSkill("Terrestrial skills","Utilities","1,2,3","0,2,3","A,B,C","Empty,B,C",false,true);
    assert(knownEmpty.DifferenceCount()==1 && knownEmpty.UnverifiedCount()==0);
    assert(ClassifyTemplateMatch(knownEmpty)==TemplateMatchStatus::Different);
    AlterEgo::BuildComparison aquaticPartial;aquaticPartial.SetCoverage(true,true,true);
    aquaticPartial.Add("Aquatic","Breather rune","1","1","A","A");
    assert(!AlterEgo::Recognize(aquaticPartial).Full());
    struct Equipment{std::string slot;int tab;bool physical_supplement=false;};
    std::vector<Equipment> slots={{"Helm",0},{"Relic",0},{"AquaticA",2},{"WeaponAquaticA",1}};
    assert(!AlterEgo::FindComparisonEquipment(slots,"Helm",2));
    assert(AlterEgo::FindComparisonEquipment(slots,"Relic",2)==&slots[1]);
    assert(AlterEgo::FindComparisonEquipment(slots,"WeaponAquaticA",2)==&slots[2]);
    slots.push_back({"WeaponAquaticA",2});
    assert(AlterEgo::ResolveComparisonEquipment(slots,"AquaticA",2).ambiguous);
    assert(!AlterEgo::FindComparisonEquipment(slots,"WeaponAquaticA",2));
    slots.push_back({"Relic",2,true});
    assert(AlterEgo::ResolveComparisonEquipment(slots,"Relic",2).physicalOnly);
    assert(!AlterEgo::FindComparisonEquipment(slots,"Relic",2));
    return 0;
}
