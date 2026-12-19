#include "../src/LiveConfigurationPersistence.h"
#include "../src/LiveRuntime.h"
#include "../src/RefreshPolicy.h"
#include "../src/LivePetPolicy.h"
#include "../src/PetOwnership.h"
#include "../src/ConfigurationComparisonCore.h"
#include "../src/PublicReferenceTypes.h"
#include "../src/SkinCache.h"
#include "../src/CharacterLoadoutExpectation.h"
#include "../src/ComposableLoadouts.h"
#include "../src/BuildCompareCore.h"
#include "../src/ComposableSemantics.h"
#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

using namespace AlterEgo::Composable;
namespace fs = std::filesystem;

static const Json kExample = Json::parse(R"({
  "builds": [{
    "id":"one", "name":"Mechanist", "profession":"Engineer",
    "game_mode":"Raid", "game_modes":["Raid","Fractal"], "notes":"Keep this",
    "source_url":"https://example.invalid/source", "source_character":"Hero",
    "chat_link":"[&abc]", "ae2_code":"AE2:abc",
    "created":123,
    "specializations":[{"id":12,"traits":[1,2,3]}],
    "skills":{"heal":123,"utilities":[1,2,3],"elite":99},
    "aquatic_skills":{"heal":4,"utilities":[4,5,6],"elite":77},
    "pets":[0,0,0,0], "legend_codes":[0,0,0,0], "weapons":[7,8],
    "gear":{
      "WeaponA1":{"item_id":10,"stat_id":1130,"weapon_type":"Pistol",
                  "sigil_id":100,"infusion_ids":[999],"infusion_snapshot":true},
      "WeaponA2":{"item_id":11,"stat_id":1130,"sigil_id":101},
      "WeaponB1":{"item_id":20,"stat_id":1118,"sigil_id":200},
      "Helm":{"item_id":1,"stat_id":1130,"rune_id":300,"infusion_ids":[888]},
      "Coat":{"item_id":2,"stat_id":1130,"rune_id":300},
      "Ring1":{"item_id":3,"stat_id":1118,"infusion_ids":[999]},
      "FutureSlot":{"future_field":{"preserve":true}}
    },
    "rune_name":"Test Rune","rune_id":300,
    "relic_name":"Relic A","relic_id":400,
    "infusion_totals":[{"item_id":999,"count":2,"attribute":"Power"}],
    "infusion_summary_present":true, "infusion_ar_total":162,
    "infusion_stat_totals":{"Power":10},
    "future_extension":{"hello":"world"}
  }, {
    "id":"two","name":"Skills only","profession":"Necromancer",
    "skills":{"heal":5,"utilities":[7,8,9],"elite":10}
  }]
})");

namespace {
struct ConfigurationCatalog {
    static std::vector<uint32_t> GetProfessionSpecIds(const std::string&){return {7,9};}
    static std::optional<AlterEgo::SpecializationInfo> GetSpecInfo(uint32_t id){
        AlterEgo::SpecializationInfo spec;
        spec.profession="Example";spec.id=id;spec.verified_at=1;spec.elite=id==9;
        spec.major_traits={1,2,3,4,5,6,7,8,9};
        return spec;
    }
    static std::optional<AlterEgo::ItemInfo> GetItemInfo(uint32_t id){
        AlterEgo::ItemInfo item;item.id=id;item.verified_at=1;
        if(id==15){item.type="Armor";item.details={{"type","Helm"},{"weight_class","Light"},{"infusion_slots",nlohmann::json::array({nlohmann::json::object()})}};}
        else if(id==123||id==124){item.type="Armor";item.default_skin=800;
            item.details={{"type","Coat"},{"weight_class","Light"}};}
        else if(id==16){item.type="Back";item.details=nlohmann::json::object();}
        else if(id==17){item.type="Trinket";item.details={{"type","Ring"},{"infusion_slots",nlohmann::json::array({nlohmann::json::object(),nlohmann::json::object(),nlohmann::json::object()})}};}
        else if(id==42){item.type="UpgradeComponent";item.details={{"kind","Infusion"}};}
        else if(id==43||id==74978){item.type="UpgradeComponent";item.details={{"kind","Rune"}};}
        else if(id==103928){item.type="Weapon";item.details={{"type","Greatsword"},{"infusion_slots",nlohmann::json::array({nlohmann::json::object(),nlohmann::json::object()})}};}
        else if(id==108468||id==73580){item.type="Weapon";item.details={{"type","Harpoon"},{"infusion_slots",nlohmann::json::array({nlohmann::json::object(),nlohmann::json::object()})}};}
        else if(id==100001||id==100002){item.type="Weapon";item.details={{"type","Pistol"}};}
        else if(id==100003){item.type="Weapon";item.details={{"type","Speargun"}};}
        // Synthetic catalog definitions for the full equipment-position matrix.
        else if(id>=100010&&id<=100013){
            const char* slots[]={"Boots","Gloves","Leggings","Shoulders"};
            item.type="Armor";item.details={{"type",slots[id-100010]},{"weight_class","Light"}};
        }
        else if(id==100014||id==100015){
            item.type="Trinket";item.details={{"type",id==100014?"Accessory":"Amulet"}};
        }
        else if(id==100016){item.type="Relic";item.rarity="Legendary";item.details=nlohmann::json::object();}
        else if(id==100017){item.type="Relic";item.rarity="Exotic";item.details=nlohmann::json::object();}
        else if(id==100018){item.type="Armor";item.details={{"type","Helm"},{"weight_class","Light"}};item.verified_at=0;}
        else if(id==100019){item.type="Armor";item.details={{"type",17},{"weight_class","Light"}};}
        else if(id==100020){item.type="Armor";item.details={{"type","Helm"},{"weight_class","Light"}};item.id=15;}
        else if(id==79873){item.type="Armor";item.details={{"type","HelmAquatic"},{"weight_class","Light"},{"infusion_slots",nlohmann::json::array({nlohmann::json::object()})}};}
        else if(id==24618||id==24615){item.type="UpgradeComponent";item.details={{"kind","Sigil"}};}
        else if(id==49433||id==49432){item.type="UpgradeComponent";item.details={{"kind","Infusion"}};}
        else return {};
        return item;
    }
    static std::optional<Skinventory::SkinInfo> GetSkinInfo(uint32_t id){
        Skinventory::SkinInfo info;info.id=id;
        if(id==9001){info.type="Armor";info.subtype="Helm";info.weight_class="Light";
            info.dye_geometry.defaults=AlterEgo::DyeChannels::Layout{1,1,0,1};
            info.dye_geometry.overrides.emplace("HumanMale",AlterEgo::DyeChannels::Layout{1,0,1,1});}
        else if(id==800||id==801||id==802){info.type="Armor";info.subtype="Coat";info.weight_class="Light";
            info.dye_geometry.defaults=AlterEgo::DyeChannels::Layout{id==802?0:1,1,1,1};}
        else if(id==9002){info.type="Armor";info.subtype="Coat";info.weight_class="Light";}
        else if(id==9003){info.type="Armor";info.subtype="Helm";info.weight_class="Heavy";}
        else if(id==9004){info.type="Back";}
        else if(id==9005){info.type="Weapon";info.subtype="Greatsword";}
        else if(id==9006){info.type="Armor";info.subtype="HelmAquatic";info.weight_class="Light";}
        else if(id==9007){info.type="Weapon";info.subtype="Sword";}
        else if(id==9008){info.type="Armor";info.subtype="Helm";info.weight_class="Light";}
        else if(id==9009){info.type="Armor";info.subtype="Helm";info.weight_class="Clothing";}
        else if(id==9010){info.type="Weapon";info.subtype="Spear";}
        else return {};
        return info;
    }
    struct DyeColor{int id;};
    static std::optional<DyeColor> GetDyeColor(int id){if(id==10||id==20||id==30||id==40||id==42||id==43)return DyeColor{id};return {};}
    static std::string UpgradeKind(const AlterEgo::ItemInfo& item){return item.details.value("kind",std::string{});}
    static std::optional<AlterEgo::ItemStatInfo> GetItemStatInfo(uint32_t id){
        if(id!=3&&id!=161)return {};
        AlterEgo::ItemStatInfo info;info.id=id;return info;
    }
    static std::optional<AlterEgo::SkillInfo> GetSkillInfo(uint32_t id){
        AlterEgo::SkillInfo skill;skill.id=id;skill.type="Heal";skill.verified_at=1;
        skill.professions={"Example","Revenant"};return skill;
    }
};
// Synthetic, disjoint trait catalogs model the Engineer tab-3 reproduction
// without embedding private observations or depending on network metadata.
struct EngineerBuildCatalog {
    static inline bool metadataAvailable=true;
    static inline unsigned majorTraitCount=9;
    static std::vector<uint32_t> GetProfessionSpecIds(const std::string& profession){
        return profession=="Engineer"?std::vector<uint32_t>{101,102,103}:std::vector<uint32_t>{};
    }
    static std::optional<AlterEgo::SpecializationInfo> GetSpecInfo(uint32_t id){
        if(!metadataAvailable||id<101||id>103)return {};
        AlterEgo::SpecializationInfo spec;spec.id=id;spec.verified_at=1;
        spec.profession="Engineer";spec.elite=id==103;
        for(unsigned i=1;i<=majorTraitCount;++i)spec.major_traits.push_back(id*100+i);
        return spec;
    }
    static std::optional<AlterEgo::SkillInfo> GetSkillInfo(uint32_t id){
        if(id<201||id>206)return {};
        AlterEgo::SkillInfo skill;skill.id=id;skill.verified_at=1;skill.professions={"Engineer"};
        skill.type=id<=202?"Heal":id==206?"Elite":"Utility";
        return skill;
    }
};
void CheckIndependentSpecializationEvidence(){
    using namespace AlterEgo::Live::Configuration;
    const auto known=[](uint32_t id){return GWL_U32{GWL_VALUE_KNOWN,id};};
    GWL_BuildRow row{};row.index=2;
    row.specializations[0]=known(101);
    for(bool active:{true,false}){
        row.active=known(active?1u:0u);
        for(unsigned count:{0u,3u,9u}){
            EngineerBuildCatalog::majorTraitCount=count;
            for(auto& trait:row.traits[0])trait=known(0);
            auto body=ProjectQualifiedBuild<EngineerBuildCatalog>(row,"Engineer");
            assert(body&&body->is_active==active&&body->specializations[0].spec_id==101&&
                body->specializations[0].empty_traits==7&&!body->specializations[0].explicitly_empty);
            row.traits[0][0]=known(10101);row.traits[0][1]={};
            body=ProjectQualifiedBuild<EngineerBuildCatalog>(row,"Engineer");
            assert(body&&body->specializations[0].spec_id==101&&
                body->specializations[0].traits[0]==10101&&
                !body->specializations[0].traits[1]&&body->specializations[0].empty_traits==4);
            row.specializations[0]={};
            assert(ResolveLine<EngineerBuildCatalog>(row,0,"Engineer")== (count==9?101u:0u));
            row.specializations[0]=known(101);
        }
    }
    row.active=known(1);
    EngineerBuildCatalog::majorTraitCount=0;
    assert(BuildMetadata({row},GWL_CONFIGURATION_ACTIVE,3,0).specializations);
    // The host supplies the independently verified profession/context.
    // Direct wire identities are not inferred from that profession's catalog.
    assert(ResolveLine<EngineerBuildCatalog>(row,0,"Warrior")==101);
    row.specializations[0]=known(999);
    assert(ResolveLine<EngineerBuildCatalog>(row,0,"Engineer")==999);
    row.specializations[0]=known(103);
    assert(ResolveLine<EngineerBuildCatalog>(row,0,"Engineer")==103);
    row.specializations[2]=known(103);
    assert(ResolveLine<EngineerBuildCatalog>(row,2,"Engineer")==103);
    row.specializations[0]=known(101);
    EngineerBuildCatalog::metadataAvailable=false;
    assert(ResolveLine<EngineerBuildCatalog>(row,0,"Engineer")==101);
    EngineerBuildCatalog::metadataAvailable=true;
    EngineerBuildCatalog::majorTraitCount=9;
    row.traits[0][0]=known(10201);
    auto rejected=ProjectLine<EngineerBuildCatalog>(row,0,"Engineer");
    assert(rejected.spec_id==101&&rejected.traits[0]==10201&&rejected.empty_traits==4);
    row.traits[0][0]=known(10104); // explicit public ID, not a catalog-inferred coordinate
    assert(ResolveLine<EngineerBuildCatalog>(row,0,"Engineer")==101);
    row.traits[0][0]=known(0);
    row.specializations[0]=known(0);
    assert(ProjectLine<EngineerBuildCatalog>(row,0,"Engineer").explicitly_empty);
}
void CheckEngineerBuildTransitions(){
    using namespace AlterEgo::Live::Configuration;
    namespace CC=AlterEgo::ConfigurationComparison;
    using Kind=AlterEgo::Cache::LiveConfigurationStore::Kind;
    using J=nlohmann::json;
    assert(AlterEgo::ObservedEmptyBuildValue(J(nullptr)));
    assert(AlterEgo::ObservedEmptyBuildValue(J(0))&&AlterEgo::ObservedEmptyBuildValue(J(0u)));
    for(const auto& invalid:{J(false),J("0"),J(0.0),J(-1),J::object(),J::array(),J(1)})
        assert(!AlterEgo::ObservedEmptyBuildValue(invalid));
    AlterEgo::Character api;api.profession="Engineer";api.active_build_tab=3;
    api.scope_stamps[AlterEgo::CharacterScopes::Index(AlterEgo::CharacterScopes::Builds)]=1;
    auto& old=api.build_tabs.emplace_back();old.tab=3;old.is_active=true;old.profession=api.profession;
    for(auto& line:old.specializations)line.explicitly_empty=true;
    old.terrestrial_skills.empty_slots=31;
    GWL_BuildRow wire{};wire.index=2;wire.active={GWL_VALUE_KNOWN,1};
    const auto known=[](uint32_t id){return GWL_U32{GWL_VALUE_KNOWN,id};};
    const auto setLine=[&](unsigned line,uint32_t id,unsigned count){
        for(unsigned i=0;i<3;++i)wire.traits[line][i]=i<count?known(id*100+1+3*i):GWL_U32{};
    };
    BuildConflicts conflicts;
    const auto admit=[&](){
        auto body=ProjectActiveBuild<EngineerBuildCatalog>(wire,api.profession);
        const auto fields=Persistence::BuildFields(3,body?&*body:nullptr);
        for(const auto& field:fields)assert(AlterEgo::Cache::LiveConfigurationStore::Valid(field));
        const Persistence::Receipt receipt{fields};assert(receipt.Selection(Kind::BuildSelection)==3);
        Persistence::ReconcileBuildReceipt(conflicts,BuildDifferences<EngineerBuildCatalog>(api,wire),receipt,3,true);
        return body?Persistence::AdmittedBuild(*body,receipt):std::optional<AlterEgo::BuildTemplate>{};
    };
    assert(!admit()); // selection-only, not a body or an assertion of emptiness
    setLine(0,101,3);wire.skills[0]=known(201);
    for(unsigned cycle=0;cycle<3;++cycle){
        const auto body=admit();assert(body&&body->tab==3&&body->specializations[0].spec_id==101);
        const auto view=CC::Build(api,*body,false,conflicts.BodyMask(3));
        assert(view.value.specializations[0].spec_id==101&&view.value.specializations[0].traits[2]==10107);
        assert(!view.value.specializations[1].explicitly_empty&&!view.value.specializations[2].explicitly_empty);
        assert(!body->specializations[1].explicitly_empty&&!body->specializations[2].explicitly_empty);
    }
    setLine(0,101,1);wire.skills[0]=known(202);
    auto sparse=admit();assert(sparse&&sparse->specializations[0].spec_id==101&&
        !sparse->specializations[0].traits[1]&&sparse->terrestrial_skills.heal==202);
    setLine(1,102,2);auto two=admit();assert(two&&two->specializations[1].spec_id==102);
    setLine(2,103,3);auto three=admit();assert(three&&three->specializations[2].spec_id==103);
    setLine(0,103,3);auto invalidElite=admit();
    assert(invalidElite&&!invalidElite->specializations[0].spec_id&&invalidElite->specializations[0].traits[0]==10301&&invalidElite->specializations[2].spec_id==103);
    setLine(0,101,0);wire.specializations[0]=known(101);
    auto identityOnly=admit();assert(identityOnly&&identityOnly->specializations[0].spec_id==101&&
        !identityOnly->specializations[0].traits[0]);
    EngineerBuildCatalog::metadataAvailable=false;
    auto delayed=admit();assert(delayed&&delayed->terrestrial_skills.heal==202&&delayed->specializations[0].spec_id==101);
    const auto demand=BuildMetadata({wire},GWL_CONFIGURATION_ACTIVE,3,0);
    assert(demand.specializations&&demand.skills==std::vector<uint32_t>{202});
    EngineerBuildCatalog::metadataAvailable=true;
    setLine(0,101,3);auto restored=admit();assert(restored&&restored->specializations[0].spec_id==101);
    old=*restored;auto settled=admit();assert(settled&&!conflicts.Conflict());
    auto wrong=ProjectActiveBuild<EngineerBuildCatalog>(wire,"Warrior");assert(wrong&&wrong->terrestrial_skills.heal==202);
    // Owner-directed zero semantics: the same coordinates transition from
    // positive to observed empty and back, independently of other lines.
    wire.specializations[0]=known(101);
    wire.traits[0][1]=known(0);wire.traits[0][2]=known(0);
    wire.specializations[1]=known(0);
    for(auto& trait:wire.traits[1])trait=known(0);
    wire.skills[0]=known(0);
    auto removed=admit();
    assert(removed&&removed->specializations[0].spec_id==101&&removed->specializations[0].empty_traits==6);
    assert(removed->specializations[1].explicitly_empty&&removed->terrestrial_skills.empty_slots==1);
    auto view=CC::Build(api,*removed,false,conflicts.BodyMask(3));
    assert(!view.value.specializations[0].traits[1]&&!view.value.specializations[0].traits[2]&&
        view.value.specializations[1].explicitly_empty&&!view.value.terrestrial_skills.heal);
    assert(conflicts.BodyMask(3)&(1u<<3));
    assert(conflicts.BodyMask(3)&(1u<<13));
    // All traits observed empty, identity not qualified: never manufacture
    // an empty line or borrow a stale retrieved specialization.
    wire.specializations[0]={};
    for(auto& trait:wire.traits[0])trait=known(0);
    auto unknownIdentity=admit();
    assert(unknownIdentity&&!unknownIdentity->specializations[0].spec_id&&
        !unknownIdentity->specializations[0].explicitly_empty&&unknownIdentity->specializations[0].empty_traits==7);
    view=CC::Build(api,*unknownIdentity,false);
    assert(!view.value.specializations[0].spec_id&&view.value.specializations[0].empty_traits==7);
    wire.specializations[0]=known(101);setLine(0,101,3);
    wire.specializations[1]={};setLine(1,102,2);wire.skills[0]=known(202);
    auto positiveAgain=admit();
    assert(positiveAgain&&positiveAgain->specializations[0].spec_id==101&&
        !positiveAgain->specializations[0].empty_traits&&positiveAgain->specializations[1].spec_id==102&&
        positiveAgain->terrestrial_skills.heal==202&&!positiveAgain->terrestrial_skills.empty_slots);
    // Empty active and inactive bodies are independently admissible.
    for(bool active:{true,false}){
        GWL_BuildRow empty{};empty.index=2;empty.active=known(active?1u:0u);
        for(auto& spec:empty.specializations)spec=known(0);
        for(auto& skill:empty.skills)skill=known(0);
        auto body=ProjectQualifiedBuild<EngineerBuildCatalog>(empty,api.profession);
        assert(body&&body->is_active==active&&body->terrestrial_skills.empty_slots==31);
        const auto fields=Persistence::BuildFields(3,&*body,active);
        const auto projected=Persistence::AdmittedBuild(*body,Persistence::Receipt{fields});
        assert(projected&&projected->specializations[0].explicitly_empty&&projected->specializations[2].explicitly_empty&&
            projected->terrestrial_skills.empty_slots==31);
    }
}
void CheckConfiguration(){
    using namespace AlterEgo::Live::Configuration;
    CheckIndependentSpecializationEvidence();
    CheckEngineerBuildTransitions();
    AlterEgo::Character ch;ch.profession="Example";ch.active_build_tab=1;ch.active_equipment_tab=2;
    auto& build=ch.build_tabs.emplace_back();build.tab=1;
    build.specializations[0].spec_id=7;build.specializations[0].traits[0]=2;
    build.terrestrial_skills.heal=11;
    GWL_BuildRow row{};
    for(unsigned i=0;i<3;++i)row.traits[0][i]={GWL_VALUE_KNOWN,1u+i*3};
    assert(ResolveLine<ConfigurationCatalog>(row,0,ch.profession)==7);
    assert(BuildChanged<ConfigurationCatalog>(ch,row));
    // A known-zero declaration with contradictory positive traits is
    // invalid. It must not become a positive or an empty line, or erase
    // an established contradiction.
    {
        auto wire=row;
        wire.active={GWL_VALUE_KNOWN,1};
        wire.skills[0]={GWL_VALUE_KNOWN,12};
        wire.specializations[0]={GWL_VALUE_KNOWN,7};
        assert(ResolveLine<ConfigurationCatalog>(wire,0,ch.profession)==7);
        wire.specializations[0].value=8;
        assert(ResolveLine<ConfigurationCatalog>(wire,0,ch.profession)==8);
        wire.specializations[0].value=0;
        assert(gwl_contract::row(wire));
        assert(!ResolveLine<ConfigurationCatalog>(wire,0,ch.profession));
        for(bool active:{true,false}){
            wire.active.value=active?1u:0u;
            const auto projectedZero=ProjectQualifiedBuild<ConfigurationCatalog>(wire,ch.profession);
            assert(projectedZero&&projectedZero->is_active==active&&projectedZero->terrestrial_skills.heal==12);
            assert(!projectedZero->specializations[0].spec_id&&!projectedZero->specializations[0].explicitly_empty);
            const auto fields=Persistence::BuildFields(1,&*projectedZero,active);
            using Kind=AlterEgo::Cache::LiveConfigurationStore::Kind;
            for(const auto& field:fields)assert(field.kind!=Kind::Specialization);
            const auto diff=BuildDifferences<ConfigurationCatalog>(ch,wire,active);
            assert(!(diff.comparable&(15u<<1))&&diff.contradictory==(1u<<13));
            auto qualified=wire;qualified.specializations[0]={};
            BuildConflicts owner;
            owner.Reconcile(1,BuildDifferences<ConfigurationCatalog>(ch,qualified,active),active);
            assert(owner.BodyMask(1)&(1u<<2));
            Persistence::ReconcileBuildReceipt(owner,diff,{},1,active);
            assert(owner.BodyMask(1)&(1u<<2));
        }
        wire.specializations[0]={};
        assert(ResolveLine<ConfigurationCatalog>(wire,0,ch.profession)==7);
    }
    // API explicit nulls are comparable to qualified positive Live fields;
    // an unreported field remains unknown; a valid Live zero is empty.
    {
        auto target=ch;auto wire=row;
        auto& old=target.build_tabs.front();
        old.profession=target.profession;
        target.scope_stamps[AlterEgo::CharacterScopes::Index(AlterEgo::CharacterScopes::Builds)]=1;
        wire.active={GWL_VALUE_KNOWN,1};
        wire.skills[0]={GWL_VALUE_KNOWN,12};
        old.specializations[0]={};old.specializations[0].explicitly_empty=true;
        old.terrestrial_skills.heal=0;old.terrestrial_skills.empty_slots=1;
        const auto nulls=BuildDifferences<ConfigurationCatalog>(target,wire);
        assert(nulls.contradictory==((1u<<1)|(1u<<13)));
        assert((nulls.comparable&nulls.contradictory)==nulls.contradictory);
        // Unknown remains incomparable even when other template fields exist.
        old.specializations[0].explicitly_empty=false;old.terrestrial_skills.empty_slots=0;
        assert(!BuildDifferences<ConfigurationCatalog>(target,wire).Conflict());
        old.specializations[0].spec_id=7;old.specializations[0].empty_traits=7;
        const auto emptyTraits=BuildDifferences<ConfigurationCatalog>(target,wire);
        assert(emptyTraits.contradictory==(7u<<2));
        old.specializations[0].empty_traits=0;
        assert(!BuildDifferences<ConfigurationCatalog>(target,wire).Conflict());
        // Same semantic body rules for a demanded inactive template.
        old.terrestrial_skills.empty_slots=1;old.is_active=false;
        wire.active.value=0;
        auto inactive=BuildDifferences<ConfigurationCatalog>(target,wire,false);
        assert(inactive.comparable==(1u<<1|1u<<13)&&inactive.contradictory==(1u<<13));
        BuildConflicts owner;
        Persistence::ReconcileBuildReceipt(owner,inactive,{},1,false);
        assert(owner.BodyMask(1)==(1u<<13)&&!owner.selection.Conflict());
        wire.skills[0]={GWL_VALUE_KNOWN,0};
        const auto unavailable=BuildDifferences<ConfigurationCatalog>(target,wire,false);
        Persistence::ReconcileBuildReceipt(owner,unavailable,{},1,false);
        assert(owner.BodyMask(1)==(1u<<13));
        // Retrieved supplemental evidence cannot be borrowed across that
        // contradiction, even if only aquatic data would have filled a gap.
        old.aquatic_skills.heal=99;wire.skills[0]={GWL_VALUE_KNOWN,12};
        const auto partial=ProjectQualifiedBuild<ConfigurationCatalog>(wire,target.profession);
        assert(partial&&partial->terrestrial_skills.heal==12&&!partial->aquatic_skills.heal);
        assert(AlterEgo::ConfigurationComparison::Build(target,*partial,false).aquatic);
        assert(!AlterEgo::ConfigurationComparison::Build(target,*partial,owner.Conflict()).Any());
    }
    row.traits[0][2].value=4;
    assert(BuildChanged<ConfigurationCatalog>(ch,row));
    row.skills[0]={GWL_VALUE_KNOWN,12};
    assert(BuildChanged<ConfigurationCatalog>(ch,row));
    // A catalogue-qualified direct ID still cannot establish a Revenant
    // stance-palette comparison. The independent active marker remains usable.
    auto revenant=ch;revenant.profession="Revenant";
    assert(!ResolveSkill<ConfigurationCatalog>(row.skills[0],0,revenant.profession));
    assert(BuildChanged<ConfigurationCatalog>(revenant,row)); // independent trait coordinates survive missing parent
    auto ambiguous=ch;ambiguous.build_tabs.push_back(ambiguous.build_tabs.front());
    ambiguous.build_tabs.back().terrestrial_skills.heal=12;
    assert(!BuildChanged<ConfigurationCatalog>(ambiguous,row));
    std::swap(ambiguous.build_tabs[0],ambiguous.build_tabs[1]);
    assert(!BuildChanged<ConfigurationCatalog>(ambiguous,row));
    auto otherTab=row;otherTab.index=1;
    assert(BuildChanged<ConfigurationCatalog>(revenant,otherTab));
    assert(BuildChanged<ConfigurationCatalog>(ambiguous,otherTab));
    row.skills[0]={};row.skills[4]={GWL_VALUE_KNOWN,12};
    assert(BuildChanged<ConfigurationCatalog>(ch,row));
    row.index=1;assert(BuildChanged<ConfigurationCatalog>(ch,row));
    auto& item=ch.equipment.emplace_back();item.tab=2;item.slot="Helm";item.id=15;
    item.stat_id=3;item.infusions={42};item.infusions_observed=true;
    GWL_EquipmentRow gear{};gear.template_index=1;gear.slot=GWL_EQUIP_HELM;
    assert(!EquipmentChanged(ch,gear));
    gear.state=GWL_SLOT_OCCUPIED;gear.item_id={GWL_VALUE_KNOWN,15};
    gear.infusions[1]={GWL_VALUE_KNOWN,42};
    assert(!EquipmentChanged(ch,gear));
    gear.infusions[2]=gear.infusions[1];assert(EquipmentChanged(ch,gear));
    item.infusions_observed=false;assert(!EquipmentChanged(ch,gear));
    gear.stat_id={GWL_VALUE_KNOWN,4};assert(EquipmentChanged(ch,gear));
    // Partial reads, including an accepted read of the other domain,
    // cannot clear an unresolved field contradiction.
    Conflicts retained;
    const auto reconcileGear=[&]{
        EquipmentObservation next;EquipmentDifferences(ch,gear,next);
        retained.equipment.Reconcile(2,next.body,next.equipmentTab);
    };
    const auto anyConflict=[&]{return retained.build.Conflict()||retained.equipment.Conflict();};
    row.index=0;row.skills[4]={};row.skills[0]={GWL_VALUE_KNOWN,12};
    // Isolate skill contradiction retention from the preceding anonymous trait test.
    for(auto& trait:row.traits[0])trait={};
    retained.build.Reconcile(1,BuildDifferences<ConfigurationCatalog>(ch,row),true);
    reconcileGear();assert(retained.build.Conflict()&&retained.equipment.BodyConflict(2));
    row.skills[0]={};
    retained.build.Reconcile(1,BuildDifferences<ConfigurationCatalog>(ch,row),true);
    assert(retained.build.Conflict()&&retained.equipment.BodyConflict(2));
    row.skills[0]={GWL_VALUE_KNOWN,11};
    retained.build.Reconcile(1,BuildDifferences<ConfigurationCatalog>(ch,row),true);
    assert(!retained.build.Conflict()&&anyConflict());
    gear.stat_id={};reconcileGear();assert(anyConflict());
    gear.stat_id={GWL_VALUE_KNOWN,3};reconcileGear();assert(!anyConflict());
    // Partial infusion evidence must not imply a removal, or clear a
    // previously observed excess. Complete known arrays can resolve it.
    item.infusions_observed=true;gear.infusions[1]={GWL_VALUE_KNOWN,42};
    gear.infusions[2]=gear.infusions[1];reconcileGear();assert(anyConflict());
    gear.infusions[2]={};reconcileGear();assert(anyConflict());
    gear.infusions[0]={GWL_VALUE_KNOWN,0};gear.infusions[2]={GWL_VALUE_KNOWN,0};
    reconcileGear();assert(!anyConflict());
    row={};row.active={GWL_VALUE_KNOWN,1};
    for(unsigned i=0;i<3;++i)row.traits[0][i]={GWL_VALUE_KNOWN,1u+i*3};
    row.skills[0]={GWL_VALUE_KNOWN,12};
    // Separately verify a public skill identity survives without a definition
    // or catalog agreement; keep the following sparse fixture unchanged.
    auto independent=row;independent.skills[4]={GWL_VALUE_KNOWN,987654};
    auto unknownSkill=ProjectActiveBuild<ConfigurationCatalog>(independent,ch.profession);
    assert(unknownSkill&&unknownSkill->terrestrial_skills.elite==987654);
    auto projected=ProjectActiveBuild<ConfigurationCatalog>(row,ch.profession);
    assert(projected&&projected->is_active&&projected->tab==1);
    assert(projected->specializations[0].spec_id==7&&projected->specializations[0].traits[2]==7);
    assert(!projected->specializations[1].spec_id&&!projected->specializations[1].explicitly_empty);
    assert(projected->terrestrial_skills.heal==12&&!projected->terrestrial_skills.elite);
    assert(!projected->terrestrial_skills.empty_slots&&!projected->aquatic_skills.heal);
    assert(!projected->pets_known&&!projected->legends_known&&!projected->weapons_known);
    const auto fields=Persistence::BuildFields(1,&*projected);
    using K=AlterEgo::Cache::LiveConfigurationStore::Kind;
    assert(fields.size()==3&&fields[0].kind==K::BuildSelection&&fields[1].kind==K::Specialization&&fields[2].kind==K::Heal);
    assert(fields[1].values[0]==7&&fields[1].values[3]==7&&fields[2].values[0]==12);
    for(const auto& field:fields)assert(AlterEgo::Cache::LiveConfigurationStore::Valid(field));
    assert(Persistence::BuildFields(2,&*projected).empty());
    assert(Persistence::BuildFields(2,nullptr).size()==1);
    const Persistence::Receipt healOnly{{fields[2]}};
    const auto admittedBuild=Persistence::AdmittedBuild(*projected,healOnly);
    assert(admittedBuild&&admittedBuild->tab==1&&admittedBuild->terrestrial_skills.heal==12);
    assert(!admittedBuild->specializations[0].spec_id&&!healOnly.Selection(K::BuildSelection));
    assert(!Persistence::AdmittedBuild(*projected,Persistence::Receipt{{fields[0]}}));
    // D10.5.4: independently qualified line identity and sparse tier
    // observations survive receipt arbitration without inventing empties.
    {
        auto target=ch;target.active_build_tab=3;target.build_tabs.front().tab=3;
        auto& prior=target.build_tabs.front();prior.profession=target.profession;
        prior.specializations[0]={};prior.specializations[0].explicitly_empty=true;
        prior.specializations[1].explicitly_empty=true;prior.specializations[2].explicitly_empty=true;
        GWL_BuildRow wire{};wire.index=2;wire.active={GWL_VALUE_KNOWN,1};
        wire.traits[0][1]={GWL_VALUE_KNOWN,4};
        auto body=ProjectActiveBuild<ConfigurationCatalog>(wire,target.profession);
        assert(body&&body->tab==3&&body->specializations[0].spec_id==7);
        assert(body->specializations[0].traits[1]==4&&!body->specializations[0].traits[0]&&
            !body->specializations[0].empty_traits&&!body->specializations[1].explicitly_empty);
        const auto submitted=Persistence::BuildFields(3,&*body);
        assert(submitted.size()==2&&!submitted[1].partial&&AlterEgo::Cache::LiveConfigurationStore::Valid(submitted[1]));
        const Persistence::Receipt receipt{submitted};
        auto admitted=Persistence::AdmittedBuild(*body,receipt);
        assert(admitted&&admitted->specializations[0].spec_id==7&&admitted->specializations[0].traits[1]==4);
        BuildConflicts owner;
        auto diff=BuildDifferences<ConfigurationCatalog>(target,wire);
        Persistence::ReconcileBuildReceipt(owner,diff,receipt,3,true);
        assert(owner.BodyMask(3)==(1u<<1));
        const auto visible=AlterEgo::ConfigurationComparison::Build(target,*admitted,owner.BodyMask(3)!=0);
        assert(visible.value.specializations[0].spec_id==7&&visible.value.specializations[0].traits[1]==4);
        prior.specializations[0].explicitly_empty=false;prior.specializations[0].spec_id=7;
        prior.specializations[0].traits[0]=2;prior.specializations[0].traits[1]=4;
        diff=BuildDifferences<ConfigurationCatalog>(target,wire);
        assert(!(diff.comparable&(1u<<2))&&(diff.comparable&(1u<<3)));
        wire.specializations[0]={GWL_VALUE_KNOWN,7};wire.traits[0][1]={};
        body=ProjectActiveBuild<ConfigurationCatalog>(wire,target.profession);
        assert(body&&body->specializations[0].spec_id==7&&!body->specializations[0].traits[1]);
        wire.specializations[0]={};assert(!ProjectActiveBuild<ConfigurationCatalog>(wire,target.profession));
    }
    // Scoped selection is semantic, not vector order. Inactive bodies
    // can be admitted separately from the active selection marker.
    auto activeSecond=row;activeSecond.index=1;
    auto inactiveFirst=row;inactiveFirst.active={GWL_VALUE_KNOWN,0};
    auto inactiveThird=inactiveFirst;inactiveThird.index=2;
    const std::vector<GWL_BuildRow> allBuilds{inactiveThird,activeSecond,inactiveFirst};
    const auto firstBody=ProjectBuildTab<ConfigurationCatalog>(allBuilds,ch.profession,GWL_CONFIGURATION_ALL,1);
    const auto secondBody=ProjectBuildTab<ConfigurationCatalog>(allBuilds,ch.profession,GWL_CONFIGURATION_ALL,2);
    const auto thirdBody=ProjectBuildTab<ConfigurationCatalog>(allBuilds,ch.profession,GWL_CONFIGURATION_ALL,3);
    assert(firstBody&&!firstBody->is_active&&firstBody->tab==1);
    assert(secondBody&&secondBody->is_active&&secondBody->tab==2);
    assert(thirdBody&&!thirdBody->is_active&&thirdBody->tab==3);
    assert(!ProjectBuildTab<ConfigurationCatalog>(allBuilds,ch.profession,GWL_CONFIGURATION_ALL,4));
    assert(!ProjectBuildTab<ConfigurationCatalog>(allBuilds,ch.profession,GWL_CONFIGURATION_ACTIVE,1));
    auto duplicateBuilds=allBuilds;duplicateBuilds.push_back(inactiveFirst);
    assert(!ProjectBuildTab<ConfigurationCatalog>(duplicateBuilds,ch.profession,GWL_CONFIGURATION_ALL,1));
    auto ambiguousBuilds=allBuilds;ambiguousBuilds.front().active={GWL_VALUE_KNOWN,1};
    assert(!ProjectBuildTab<ConfigurationCatalog>(ambiguousBuilds,ch.profession,GWL_CONFIGURATION_ALL,1));
    // Catalog demand follows actual scoped rows, including unresolved
    // positive IDs which cannot yet enter the qualified display projection.
    {
        auto demandRows=allBuilds;
        // Explicitly include the second skill coordinate in this metadata fixture.
        for(auto& demand:demandRows)demand.skills[4]={GWL_VALUE_KNOWN,12};
        demandRows[0].skills[0]={GWL_VALUE_KNOWN,999};
        demandRows[1].skills[0]={GWL_VALUE_KNOWN,111};
        demandRows[2].skills[0]={GWL_VALUE_KNOWN,222};
        const auto metadata=BuildMetadata(demandRows,GWL_CONFIGURATION_ALL,2,3);
        assert(metadata.specializations&&(metadata.skills==std::vector<uint32_t>{12,111,999}));
        const auto activeMetadata=BuildMetadata(demandRows,GWL_CONFIGURATION_ALL,2,0);
        assert(activeMetadata.specializations&&(activeMetadata.skills==std::vector<uint32_t>{12,111}));
        assert(!BuildMetadata(duplicateBuilds,GWL_CONFIGURATION_ALL,2,3).specializations);
        assert(BuildMetadata(duplicateBuilds,GWL_CONFIGURATION_ALL,2,3).skills.empty());
    }
    auto missingBody=allBuilds;missingBody.front()={};missingBody.front().index=2;missingBody.front().active={GWL_VALUE_KNOWN,0};
    assert(!ProjectBuildTab<ConfigurationCatalog>(missingBody,ch.profession,GWL_CONFIGURATION_ALL,3));
    assert(ProjectBuildTab<ConfigurationCatalog>(missingBody,ch.profession,GWL_CONFIGURATION_ALL,1));
    assert(Persistence::BuildFields(1,&*firstBody).empty());
    const auto inactiveFields=Persistence::BuildFields(1,&*firstBody,false);
    assert(inactiveFields.size()==2&&inactiveFields[0].kind==K::Specialization&&inactiveFields[1].kind==K::Heal);
    const Persistence::Receipt inactiveReceipt{{inactiveFields[1]}};
    const auto admittedInactive=Persistence::AdmittedBuild(*firstBody,inactiveReceipt);
    assert(admittedInactive&&!admittedInactive->is_active&&admittedInactive->tab==1&&admittedInactive->terrestrial_skills.heal==12);
    assert(!inactiveReceipt.Selection(K::BuildSelection)&&!admittedInactive->specializations[0].spec_id);
    auto differentSelection=ch;differentSelection.active_build_tab=2;
    const auto inactiveDiff=BuildDifferences<ConfigurationCatalog>(differentSelection,inactiveFirst,false);
    assert(!(inactiveDiff.comparable&1u)&&inactiveDiff.Conflict());
    Differences agreements;agreements.Compare(0,false);agreements.Compare(1,false);agreements.Compare(13,false);agreements.Compare(14,true);
    Persistence::RestrictBuildAgreement(agreements,inactiveReceipt,1,false);
    assert(agreements.comparable==((1u<<13)|(1u<<14))&&agreements.contradictory==(1u<<14));
    // D3-F1: one semantic body owner across activation transitions. Use
    // actual wire comparisons, receipt admission, reconciliation and publication.
    {
        using namespace AlterEgo::Live::RuntimeHost;
        auto target=ch;
        target.active_build_tab=1;
        target.build_tabs={*firstBody,*secondBody,*thirdBody};
        for(auto& b:target.build_tabs)b.terrestrial_skills.heal=11;
        target.scope_stamps[AlterEgo::CharacterScopes::Index(AlterEgo::CharacterScopes::Builds)]=1;
        BuildConflicts owner;
        const auto marker=[](int tab){return Persistence::BuildFields(tab,nullptr).front();};
        const auto heal=[](int tab,uint32_t id){return Persistence::Field{K::Heal,tab,0,0,1,{id}};};
        const auto observe=[&](int tab,bool active,uint32_t skill,const Persistence::Receipt& receipt){
            GWL_BuildRow wire{};wire.index=tab-1;wire.active={GWL_VALUE_KNOWN,active?1u:0u};
            if(skill)wire.skills[0]={GWL_VALUE_KNOWN,skill};
            Persistence::ReconcileBuildReceipt(owner,BuildDifferences<ConfigurationCatalog>(target,wire,active),receipt,tab,active);
        };
        const auto publish=[&](int active,bool demanded=false,int inactive=0){
            ConfigurationEvidence result;result.profession=target.profession;
            result.PublishBuild(true,false,demanded,1,1,active,{},inactive,{},owner);
            return result;
        };
        // API 1 active; Live 2 active; inspected 1 has different healing skill.
        observe(2,true,0,Persistence::Receipt{{marker(2)}});
        observe(1,false,12,Persistence::Receipt{{heal(1,12)}});
        auto before=publish(2,true,1);
        assert(before.BuildSelectionConflict()&&before.BuildBodyConflictMask(1)==(1u<<13));
        assert(before.BuildConflictFor(1,1)&&!before.BuildBodyConflictMask(2)&&!before.BuildConflictFor(3,1));
        // Exact lead reproduction: a selection-only receipt clears only selection.
        observe(1,true,0,Persistence::Receipt{{marker(1)}});
        auto activated=publish(1);
        assert(!activated.BuildSelectionConflict()&&activated.BuildConflictFor(1,1));
        assert(!activated.BuildFor(target,1)&&!activated.BuildConflictFor(2,1));
        assert(activated.ActiveRecognition().BuildConflictFor(1,1));
        const auto oldKey=activated.ComparisonKey(target,1,1);
        // Switch back, observe a different contradiction on 2 and leave 1 alone.
        observe(2,true,12,Persistence::Receipt{{marker(2),heal(2,12)}});
        auto swapped=publish(2);
        assert(swapped.BuildBodyConflictMask(1)==(1u<<13)&&swapped.BuildBodyConflictMask(2)==(1u<<13));
        assert(swapped.BuildConflictFor(1,1)&&swapped.BuildConflictFor(2,1)&&!swapped.BuildConflictFor(3,1));
        // Agreement on 2 resolves only 2, even while selection still differs.
        observe(2,true,11,Persistence::Receipt{{heal(2,11)}});
        auto bodyResolved=publish(2);
        assert(bodyResolved.BuildSelectionConflict()&&!bodyResolved.BuildBodyConflictMask(2));
        assert(bodyResolved.BuildConflictFor(2,1)&&bodyResolved.BuildBodyConflictMask(1));
        // An inactive agreement cannot clear the active selection dispute.
        observe(1,false,11,Persistence::Receipt{{heal(1,11)}});
        assert(!publish(2).BuildBodyConflictMask(1)&&publish(2).BuildSelectionConflict());
        // Active body contradiction survives active -> inactive -> active,
        // including closed/expired demand and rejected/unavailable receipts.
        observe(1,true,12,Persistence::Receipt{{marker(1),heal(1,12)}});
        observe(2,true,0,Persistence::Receipt{{marker(2)}});
        auto hidden=publish(2);
        assert(hidden.BuildConflictFor(1,1)&&!hidden.BuildFor(target,1));
        auto reopened=publish(2,true,1);
        assert(reopened.BuildConflictFor(1,1)&&reopened.ActiveRecognition().BuildConflictFor(1,1));
        observe(1,false,11,Persistence::Receipt{}); // failed/rejected matching observation
        observe(1,false,11,Persistence::Receipt{{heal(2,11)}}); // wrong tab
        observe(1,false,11,Persistence::Receipt{{Persistence::Field{K::Elite,1,0,0,1,{55}}}});
        observe(1,false,0,Persistence::Receipt{});
        assert(publish(2).BuildBodyConflictMask(1)==(1u<<13));
        observe(1,true,0,Persistence::Receipt{{marker(1)}});
        assert(publish(1).BuildConflictFor(1,1));
        // Matching admitted field changes the cache key even with unchanged
        // serial/selection/positive body state. Stale API no longer verifies
        // while the unresolved contradiction is present.
        AlterEgo::BuildComparison comparison;comparison.SetCoverage(true,true);
        comparison.Add("Terrestrial skills","Heal","11","11","11","11");
        publish(1).ActiveRecognition().ApplyBuildCoverage(target,1,comparison);
        assert(!AlterEgo::Recognize(comparison).Full()&&!comparison.BuildCovered());
        observe(1,true,11,Persistence::Receipt{{heal(1,11)}});
        auto resolved=publish(1);
        assert(!resolved.BuildConflictFor(1,1)&&!resolved.BuildSelectionConflict());
        assert(resolved.ComparisonKey(target,1,1)!=oldKey);
        // Different field coordinates, independent by semantic template.
        Differences trait;trait.Compare(2,true);
        Persistence::ReconcileBuildReceipt(owner,trait,Persistence::Receipt{},2,false);
        observe(1,true,12,Persistence::Receipt{{heal(1,12)}});
        const auto multiple=publish(1);
        assert(multiple.BuildBodyConflictMask(1)==(1u<<13)&&multiple.BuildBodyConflictMask(2)==(1u<<2));
        assert(!multiple.BuildConflictFor(3,1));
        Differences agrees;agrees.Compare(2,false);
        Persistence::ReconcileBuildReceipt(owner,agrees,Persistence::Receipt{{heal(2,11)}},2,false);
        assert(publish(1).BuildBodyConflictMask(2)==(1u<<2));
        const auto spec=Persistence::Field{K::Specialization,2,0,0,4,{7,1,4,7}};
        Persistence::ReconcileBuildReceipt(owner,agrees,Persistence::Receipt{{spec}},2,false);
        assert(!publish(1).BuildBodyConflictMask(2)&&publish(1).BuildBodyConflictMask(1));
        // Actual publication gate rejects a retained owner outside its
        // identity, gameplay, credential or management revision.
        using namespace AlterEgo::Live;
        GWL_Context ctx{};ctx.size=sizeof(ctx);ctx.session_generation=1;
        ctx.account_generation=1;ctx.character_generation=1;ctx.credential_generation=1;
        ctx.map_id=1;ctx.profession=1;ctx.character[0]='A';
        GameplayContext::Sample sample;sample.address.account="A";sample.address.name="Hero";
        sample.address.credentialGeneration=1;sample.wire=ctx;
        std::optional<GameplayContext::Sample> current=sample;
        const auto qualified=[&](const std::string& account,const std::string& name,bool ready,
            uint64_t credentials,uint64_t management){
            return ConfigurationContextMatches(current,account,name,ready,credentials,ctx,management,1)
                ?publish(1):ConfigurationEvidence{};
        };
        assert(qualified("A","Hero",true,1,1).BuildConflictFor(1,1));
        assert(!qualified("A","Other",true,1,1).BuildConflictFor(1,1));
        assert(!qualified("B","Hero",true,1,1).BuildConflictFor(1,1));
        assert(!qualified("A","Hero",false,1,1).BuildConflictFor(1,1));
        assert(!qualified("A","Hero",true,2,1).BuildConflictFor(1,1));
        assert(!qualified("A","Hero",true,1,2).BuildConflictFor(1,1));
        ++current->wire.character_generation;
        assert(!qualified("A","Hero",true,1,1).BuildConflictFor(1,1));
        current=sample;++current->wire.map_id;
        assert(!qualified("A","Hero",true,1,1).BuildConflictFor(1,1));
        current.reset();
        assert(!qualified("A","Hero",true,1,1).BuildConflictFor(1,1));
        // Owner reset follows the existing context boundary.
        owner={};
        assert(!publish(1).BuildConflictFor(1,1)&&!owner.Conflict());
    }
    // Inactive body receipts have their own freshness, selection, demand,
    // and identity. Exercise the actual frame adapters and watcher claim.
    {
        using namespace AlterEgo::Live;
        using namespace AlterEgo::Live::RuntimeHost;
        using namespace std::chrono_literals;
        auto target=ch;target.account_name="A";target.name="Hero";
        target.active_build_tab=2;target.active_equipment_tab=1;
        target.build_tabs={*thirdBody,*secondBody,*firstBody};
        target.build_tabs.back().terrestrial_skills.elite=55;
        target.scope_stamps[AlterEgo::CharacterScopes::Index(AlterEgo::CharacterScopes::Builds)]=1;
        const auto buildOne=std::make_shared<const AlterEgo::BuildTemplate>(*firstBody);
        const auto buildTwo=std::make_shared<const AlterEgo::BuildTemplate>(*secondBody);
        const auto buildThree=std::make_shared<const AlterEgo::BuildTemplate>(*thirdBody);
        auto eq=target;eq.active_equipment_tab=3;
        const auto gearThree=std::make_shared<const AlterEgo::Character>(eq);
        eq.active_equipment_tab=1;
        const auto gearOne=std::make_shared<const AlterEgo::Character>(eq);
        ConfigurationDemand buildDemand,gearDemand;
        GWL_Context ctx{};ctx.size=sizeof(ctx);ctx.session_generation=1;
        ctx.account_generation=1;ctx.character_generation=1;ctx.credential_generation=1;
        ctx.map_id=1;ctx.profession=1;ctx.character[0]='A';
        GameplayContext::Sample sample;sample.address.account="A";sample.address.name="Hero";
        sample.address.credentialGeneration=1;sample.wire=ctx;
        std::optional<GameplayContext::Sample> current=sample;
        auto clock=ConfigurationDemand::Clock::time_point{};
        uint64_t revision=1,credentials=1,serial=1;
        int buildRenewals=0,gearRenewals=0,reads=0,activeMarker=2;
        bool ready=true,activeFresh=true,buildFresh=true,buildConflict=false;
        std::shared_ptr<const AlterEgo::BuildTemplate> displayBuild;
        std::shared_ptr<const AlterEgo::Character> displayGear;
        const auto demandBuild=[&](const std::string& account,const std::string& name,int tab){
            if(!ConfigurationTargetMatches(current,account,name,ready,credentials))return;
            if(!tab){if(buildDemand.Cancel())displayBuild.reset();return;}
            ++buildRenewals;
            if(buildDemand.Renew(tab,current->wire,revision,clock))displayBuild.reset();
        };
        const auto demandGear=[&](const std::string& account,const std::string& name,int tab){
            if(!ConfigurationTargetMatches(current,account,name,ready,credentials))return;
            ++gearRenewals;
            if(gearDemand.Renew(tab,current->wire,revision,clock))displayGear.reset();
        };
        const auto read=[&](const std::string& account,const std::string& name,uint64_t){
            ++reads;ConfigurationEvidence out;
            if(!ConfigurationTargetMatches(current,account,name,ready,credentials))return out;
            out.profession=target.profession;
            BuildConflicts conflicts;
            Differences observedConflict;
            if(buildConflict)observedConflict.Compare(13,true);
            conflicts.Reconcile(buildDemand.tab,observedConflict,false);
            out.PublishBuild(activeFresh,buildFresh,buildDemand.Matches(current->wire,revision,clock),
                9,serial,activeMarker,activeFresh?buildTwo:nullptr,buildDemand.tab,displayBuild,conflicts);
            out.PublishEquipment(true,true,gearDemand.Matches(current->wire,revision,clock),
                11,1,gearOne,gearDemand.tab,displayGear,{});
            return out;
        };
        const auto characters=[&](const AlterEgo::Character& owner,int tab,bool explicitTab){
            return ResolveVisibleBuildEvidence(owner,tab,explicitTab,1,
                read(owner.account_name,owner.name,1),demandBuild,read);
        };
        const auto compare=[&](const AlterEgo::Character& owner,int bt,bool eb,int et,bool ee){
            return ResolveVisibleConfigurationEvidence(owner,bt,eb,et,ee,1,
                read(owner.account_name,owner.name,1),demandBuild,demandGear,read);
        };
        auto active=characters(target,2,false);
        assert(!buildRenewals&&!gearRenewals&&active.ObservedBuildTab(target)==2&&active.ObservedEquipmentTab(target)==1);
        assert(buildDemand.Issue(true,ctx,revision,clock).Scope()==GWL_CONFIGURATION_ACTIVE);
        assert(gearDemand.Issue(true,ctx,revision,clock).Scope()==GWL_CONFIGURATION_ACTIVE);
        auto pending=characters(target,1,true);
        const auto pendingKey=pending.ComparisonKey(target,1,1);
        const auto firstIssue=buildDemand.Issue(true,ctx,revision,clock);
        assert(firstIssue.tab==1&&firstIssue.Scope()==GWL_CONFIGURATION_ALL&&buildRenewals==1&&!gearRenewals);
        assert(buildDemand.Issue(false,ctx,revision,clock).Scope()==GWL_CONFIGURATION_ACTIVE);
        assert(gearDemand.Issue(true,ctx,revision,clock).Scope()==GWL_CONFIGURATION_ACTIVE);
        clock+=1s;
        auto cached=characters(target,1,true);
        assert(cached.ComparisonKey(target,1,1)==pendingKey&&buildRenewals==2);
        assert(buildDemand.Admits(1,firstIssue.generation,ctx,revision,clock));
        displayBuild=buildOne;
        auto received=characters(target,1,true);
        assert(received.BuildFor(target,1)==buildOne.get()&&received.ComparisonKey(target,1,1)!=pendingKey);
        assert(received.ObservedBuildTab(target)==2&&!received.ActiveRecognition().BuildFor(target,1));
        assert(received.ActiveRecognition().BuildFor(target,2)==buildTwo.get());
        assert(!received.ActiveRecognition().inactiveBuildSerial);
        // Independent selection and body admission, even with no active receipt.
        activeFresh=false;activeMarker=0;
        auto bodyOnly=read("A","Hero",1);
        assert(!bodyOnly.ObservedBuildTab(target)&&!bodyOnly.buildSerial&&bodyOnly.BuildFor(target,1)==buildOne.get());
        activeFresh=true;activeMarker=2;
        const auto mixed=AlterEgo::ConfigurationComparison::Build(target,*received.BuildFor(target,1),false);
        assert(!mixed.value.terrestrial_skills.elite&&!mixed.value.is_active);
        assert(!AlterEgo::ConfigurationComparison::Build(target,*received.BuildFor(target,1),true).Any());
        buildConflict=true;auto contradicted=read("A","Hero",1);
        assert(contradicted.BuildConflictFor(1,2)&&!contradicted.BuildSelectionConflict());
        assert(contradicted.ComparisonKey(target,1,1)!=received.ComparisonKey(target,1,1));
        buildFresh=false;auto stale=read("A","Hero",1);
        assert(!stale.BuildFor(target,1)&&stale.BuildConflictFor(1,2));
        assert(stale.ComparisonKey(target,1,1)!=contradicted.ComparisonKey(target,1,1));
        buildFresh=true;buildConflict=false;
        characters(target,2,false);
        assert(!buildDemand.tab&&!buildDemand.Admits(1,firstIssue.generation,ctx,revision,clock));
        // Compare can independently acquire a build without gear demand.
        auto buildOnly=compare(target,1,true,1,false);
        assert(buildDemand.tab==1&&!gearDemand.tab&&!buildOnly.BuildFor(target,1));
        // Frame-end cancellation retires the interval even before lease expiry.
        const auto closed=buildDemand.generation;
        assert(buildDemand.Cancel()&&!buildDemand.Admits(1,closed,ctx,revision,clock));
        assert(buildDemand.Renew(1,ctx,revision,clock)&&!buildDemand.Admits(1,closed,ctx,revision,clock));
        assert(buildDemand.Cancel());
        // Compare establishes its own simultaneous demand with one shared
        // post-renewal read. Characters need not have inspected either tab.
        const int before=reads;
        auto both=compare(target,3,true,3,true);
        assert(reads==before+2&&buildDemand.tab==3&&gearDemand.tab==3&&gearRenewals==1);
        assert(buildDemand.Issue(true,ctx,revision,clock).Scope()==GWL_CONFIGURATION_ALL);
        assert(gearDemand.Issue(true,ctx,revision,clock).Scope()==GWL_CONFIGURATION_ALL);
        AlterEgo::RefreshEngine::ActiveConfigurationCadence cadence;
        const auto due=cadence.Claim(true,true,false,clock);assert(due.build&&due.equipment);
        const auto manual=cadence.Claim(true,false,true,clock+1s);assert(manual.build&&!manual.equipment);
        const auto background=cadence.Claim(true,true,false,clock+5s);assert(!background.build&&background.equipment);
        assert(buildDemand.tab==3&&gearDemand.tab==3); // narrow manual preflight retains display demand
        displayBuild=buildThree;displayGear=gearThree;
        auto simultaneous=compare(target,3,true,3,true);
        assert(simultaneous.BuildFor(target,3)==buildThree.get()&&simultaneous.EquipmentFor(target,3)==gearThree.get());
        assert(simultaneous.ComparisonKey(target,3,3)!=both.ComparisonKey(target,3,3));
        const auto old=buildDemand.generation;
        auto changed=compare(target,1,true,3,true);
        assert(!changed.BuildFor(target,3)&&changed.EquipmentFor(target,3)==gearThree.get());
        assert(!buildDemand.Admits(3,old,ctx,revision,clock));
        displayBuild=buildOne;++serial;
        auto renewed=compare(target,1,true,3,true);
        assert(renewed.BuildFor(target,1)==buildOne.get()&&renewed.EquipmentFor(target,3)==gearThree.get());
        const auto renewedKey=renewed.ComparisonKey(target,3,1);
        ++serial;
        assert(compare(target,1,true,3,true).ComparisonKey(target,3,1)!=renewedKey);
        const auto beforeActive=gearDemand.generation;
        auto autoBuild=compare(target,2,false,3,true);
        assert(!autoBuild.BuildFor(target,1)&&autoBuild.EquipmentFor(target,3)==gearThree.get());
        assert(gearDemand.generation==beforeActive&&!buildDemand.tab);
        auto reopen=compare(target,1,true,3,true);
        assert(!reopen.BuildFor(target,1));
        const auto opened=buildDemand.generation;
        clock+=2s;
        assert(!buildDemand.Admits(1,opened,ctx,revision,clock));
        assert(!read("A","Hero",1).BuildFor(target,1));
        auto reopened=compare(target,1,true,3,true);
        assert(!reopened.BuildFor(target,1)&&!buildDemand.Admits(1,opened,ctx,revision,clock));
        const auto newGeneration=buildDemand.generation;
        auto changedContext=ctx;++changedContext.character_generation;
        assert(!buildDemand.Admits(1,newGeneration,changedContext,revision,clock));
        changedContext=ctx;++changedContext.account_generation;
        assert(!buildDemand.Admits(1,newGeneration,changedContext,revision,clock));
        changedContext=ctx;++changedContext.credential_generation;
        assert(!buildDemand.Admits(1,newGeneration,changedContext,revision,clock));
        changedContext=ctx;++changedContext.map_id;
        assert(!buildDemand.Admits(1,newGeneration,changedContext,revision,clock));
        assert(!buildDemand.Admits(1,newGeneration,ctx,revision+1,clock));
        const auto count=buildRenewals;
        auto other=target;other.account_name="B";assert(!compare(other,1,true,3,true).BuildFor(other,1));
        other=target;other.name="Other";assert(!characters(other,1,true).BuildFor(other,1));
        credentials=2;assert(!characters(target,1,true).BuildFor(target,1));assert(buildRenewals==count);
        // An independently observed trait survives missing metadata; the
        // parent and missing skill remain unknown, not explicitly empty.
        auto missing=allBuilds;missing.front().traits[0][0].value=9999;missing.front().skills[0]={};
        const auto sparse=ProjectBuildTab<ConfigurationCatalog>(missing,target.profession,GWL_CONFIGURATION_ALL,3);
        assert(sparse&&sparse->tab==3&&!sparse->is_active);
        const auto& line=sparse->specializations[0];
        assert(!line.spec_id&&!line.explicitly_empty&&!line.empty_traits);
        assert(line.traits[0]==9999&&line.traits[1]==4&&line.traits[2]==7);
        assert(!sparse->terrestrial_skills.heal&&!sparse->terrestrial_skills.empty_slots);
        const auto sparseFields=Persistence::BuildFields(3,&*sparse,false);
        const auto sparseAdmitted=Persistence::AdmittedBuild(*sparse,Persistence::Receipt{sparseFields});
        assert(sparseAdmitted&&!sparseAdmitted->specializations[0].spec_id&&
            sparseAdmitted->specializations[0].traits[0]==9999);
        const auto revBuild=ProjectBuildTab<ConfigurationCatalog>(allBuilds,"Revenant",GWL_CONFIGURATION_ALL,1);
        assert(!revBuild||!revBuild->terrestrial_skills.heal);
        AlterEgo::BuildComparison result;result.SetCoverage(true,true);
        result.Add("Terrestrial skills","Heal","11","12","11","12");
        result.InvalidateBuild();
        assert(!result.BuildCovered()&&result.EquipmentCovered()&&result.UnverifiedCount()==1&&
            !result.DifferenceCount()&&!AlterEgo::Recognize(result).Full());
    }
    // Only unsupported capability groups borrow exact retrieved data.
    namespace CC=AlterEgo::ConfigurationComparison;
    const auto liveEquipment=[](const AlterEgo::Character& api,const AlterEgo::Character& live){
        auto selected=CC::Equipment(api,&live,live.active_equipment_tab,false);
        assert(selected&&!selected->missingBody);
        return *selected;
    };
    AlterEgo::Character baseline;baseline.profession="Example";
    baseline.scope_stamps[AlterEgo::CharacterScopes::Index(AlterEgo::CharacterScopes::Builds)]=1;
    auto& api=baseline.build_tabs.emplace_back();api=*projected;
    api.specializations[1].spec_id=8;api.terrestrial_skills.elite=55;
    api.terrestrial_skills.utilities[0]=21;api.terrestrial_skills.utilities[1]=22;api.terrestrial_skills.utilities[2]=23;
    api.aquatic_skills.heal=24;api.weapons={1};api.weapons_known=true;
    auto fallback=CC::Build(baseline,*projected,false);
    assert(fallback.Any()&&fallback.aquatic&&!fallback.value.weapons_known&&fallback.value.weapons.empty());
    assert(fallback.value.terrestrial_skills.heal==12&&!fallback.value.terrestrial_skills.elite);
    assert(!fallback.value.specializations[1].spec_id&&!fallback.value.terrestrial_skills.utilities[0]);
    AlterEgo::ComparisonRow sourceRow;sourceRow.group="Traits";sourceRow.field="Line 2 Adept";
    assert(!fallback.IsApi(sourceRow));sourceRow.field="Line 1 Adept";assert(!fallback.IsApi(sourceRow));
    auto partial=*projected;partial.terrestrial_skills.utilities[0]=31;
    fallback=CC::Build(baseline,partial,false);
    assert(fallback.value.terrestrial_skills.utilities[0]==31&&!fallback.value.terrestrial_skills.utilities[1]);
    assert(!CC::Build(baseline,partial,true).Any());
    auto incompatible=partial;incompatible.specializations[0].spec_id=99;
    auto isolated=CC::Build(baseline,incompatible,false);
    assert(!isolated.Any()&&!isolated.value.specializations[1].spec_id&&!isolated.value.terrestrial_skills.elite);
    assert(isolated.value.specializations[0].spec_id==99);
    auto tierMissing=*projected;tierMissing.specializations[0].traits[1]=0;
    auto tierFallback=CC::Build(baseline,tierMissing,false);
    assert(!tierFallback.value.specializations[0].traits[1]);
    sourceRow.field="Line 1 Master";assert(!tierFallback.IsApi(sourceRow));
    auto protectedTier=CC::Build(baseline,tierMissing,false,1u<<3);
    assert(!protectedTier.Any()&&!protectedTier.value.specializations[0].traits[1]);
    auto protectedSkill=CC::Build(baseline,*projected,false,1u<<17);
    assert(!protectedSkill.value.terrestrial_skills.elite&&protectedSkill.aquatic);
    auto wrongTab=partial;wrongTab.tab=2;assert(!CC::Build(baseline,wrongTab,false).Any());
    baseline.build_tabs.push_back(api);assert(!CC::Build(baseline,partial,false).Any());
    row.active={};assert(!ProjectActiveBuild<ConfigurationCatalog>(row,ch.profession));
    row={};row.active={GWL_VALUE_KNOWN,1};
    assert(!ProjectActiveBuild<ConfigurationCatalog>(row,ch.profession));
    AlterEgo::BuildComparison comparison;comparison.SetCoverage(true,true);
    comparison.MarkPartialLiveBuild();assert(comparison.PartialLiveBuild()&&!comparison.BuildCovered()&&comparison.EquipmentCovered());
    assert(AlterEgo::Recognize(comparison).partialLiveBuild&&!AlterEgo::Recognize(comparison).Full());
    comparison.MarkPartialLiveEquipment();assert(!comparison.EquipmentCovered()&&AlterEgo::Recognize(comparison).partialLiveEquipment);
    gear={};gear.template_index=1;gear.slot=GWL_EQUIP_HELM;gear.active={GWL_VALUE_KNOWN,1};
    gear.state=GWL_SLOT_OCCUPIED;gear.item_id={GWL_VALUE_KNOWN,15};gear.stat_id={GWL_VALUE_KNOWN,3};
    gear.infusions[1]={GWL_VALUE_KNOWN,42};gear.upgrades[0]={GWL_VALUE_KNOWN,43};gear.skin_id={};
    GWL_EquipmentRow back=gear;back.slot=GWL_EQUIP_BACK;back.item_id={GWL_VALUE_KNOWN,16};back.infusions[1]={};back.upgrades[0]={};
    auto equipment=ProjectActiveEquipment<ConfigurationCatalog>({gear,back},"Necromancer");
    assert(equipment&&equipment->active_equipment_tab==2&&equipment->equipment.size()==2);
    const auto& qualified=equipment->equipment.front();
    assert(qualified.id==15&&qualified.stat_id==3&&!qualified.skin&&qualified.upgrades_observed&&qualified.infusions_observed);
    assert(equipment->equipment.back().slot=="Backpack"&&!equipment->equipment.back().infusions_observed);
    assert(!equipment->scope_stamps[AlterEgo::CharacterScopes::Index(AlterEgo::CharacterScopes::Tabs)]);
    const auto gearFields=Persistence::EquipmentFields(2,&*equipment);
    assert(gearFields.size()==7&&gearFields[0].kind==K::EquipmentSelection&&gearFields[1].kind==K::Item);
    assert(gearFields[2].kind==K::Stat&&gearFields[2].dependency==15);
    assert(gearFields[3].kind==K::Upgrades&&gearFields[4].kind==K::Infusions);
    assert(gearFields[5].kind==K::Item&&gearFields[5].position==static_cast<int>(GWL_EQUIP_BACK));
    assert(gearFields[6].kind==K::Stat&&gearFields[6].dependency==16);
    for(const auto& field:gearFields)assert(AlterEgo::Cache::LiveConfigurationStore::Valid(field));
    const Persistence::Receipt acceptedGear{{gearFields[0],gearFields[1],gearFields[3],gearFields[5]}};
    const auto admittedGear=Persistence::AdmittedEquipment(*equipment,acceptedGear);
    assert(admittedGear&&admittedGear->equipment.size()==2&&acceptedGear.Selection(K::EquipmentSelection)==2);
    const auto* acceptedHelm=AlterEgo::FindComparisonEquipment(admittedGear->equipment,"Helm",2);
    assert(acceptedHelm&&acceptedHelm->id==15&&!acceptedHelm->stat_id&&acceptedHelm->upgrades_observed&&!acceptedHelm->infusions_observed);
    assert(!Persistence::AdmittedEquipment(*equipment,Persistence::Receipt{{gearFields[2]}}));
    {
        // Positive, catalog-qualified skin receipt with exact base/position.
        auto wire=gear;wire.skin_id={GWL_VALUE_KNOWN,9001};
        auto appearance=ProjectActiveEquipment<ConfigurationCatalog>({wire},"Necromancer");
        assert(appearance&&appearance->equipment.front().skin==9001);
        const auto fields=Persistence::EquipmentFields(2,&*appearance);
        Persistence::Receipt receipt{fields};
        const auto* skin=receipt.Find(K::Skin,2,GWL_EQUIP_HELM);
        assert(skin&&skin->dependency==15&&skin->values[0]==9001);
        auto admitted=Persistence::AdmittedEquipment(*appearance,receipt);
        assert(admitted&&admitted->equipment.front().skin==9001&&admitted->equipment.front().dyes.empty());
        {
            GWL_EquipmentAppearanceRow ext{};ext.equipment=wire;
            for(size_t i=0;i<4;++i)ext.dyes[i].dye_id={GWL_VALUE_KNOWN,(i%2)?1u:42u};
            AlterEgo::Character owner;owner.profession="Necromancer";owner.race="Human";owner.gender="Male";
            auto projected=ProjectAppearanceTab<ConfigurationCatalog>({ext},owner,GWL_CONFIGURATION_ACTIVE,2);
            assert(projected&&projected->equipment.front().dyes==std::vector<int>({42,-2,42,1}));
            const auto dyeFields=Persistence::EquipmentFields(2,&*projected,true);
            const auto dyeBody=Persistence::AdmittedEquipment(*projected,Persistence::Receipt{dyeFields});
            assert(dyeBody&&dyeBody->equipment.front().dyes==projected->equipment.front().dyes);
            auto noSkin=dyeFields;
            noSkin.erase(std::remove_if(noSkin.begin(),noSkin.end(),[](const auto& f){return f.kind==K::Skin;}),noSkin.end());
            const auto rejectedDyes=Persistence::AdmittedEquipment(*projected,Persistence::Receipt{noSkin});
            assert(rejectedDyes&&rejectedDyes->equipment.front().dyes.empty());
            owner.gender="Female";
            projected=ProjectAppearanceTab<ConfigurationCatalog>({ext},owner,GWL_CONFIGURATION_ACTIVE,2);
            assert(projected&&projected->equipment.front().dyes==std::vector<int>({42,1,-1,1}));
            owner.gender="";
            projected=ProjectAppearanceTab<ConfigurationCatalog>({ext},owner,GWL_CONFIGURATION_ACTIVE,2);
            assert(projected&&projected->equipment.front().dyes.empty());
            owner.gender="Male";ext.dyes[0].dye_id.value=99999;
            projected=ProjectAppearanceTab<ConfigurationCatalog>({ext},owner,GWL_CONFIGURATION_ACTIVE,2);
            assert(projected&&projected->equipment.front().dyes==std::vector<int>({99999,-2,42,1}));
        }
        auto retrieved=*admitted;retrieved.equipment.front().dyes={10,20,30,40};
        const auto effectiveSkin=[](const AlterEgo::EquipmentItem& item){return item.skin;};
        const auto noConflicts=EquipmentBodyConflicts{}.Mask();
        assert(RetrievedWardrobeCompatible(retrieved,2,&*admitted,noConflicts,effectiveSkin));
        {
            // Lead reproductions: tab-zero must never be encoded in place
            // of the exact row or resurrect an explicitly empty position.
            auto source=retrieved;
            auto& exact=source.equipment.front();exact.id=123;exact.skin=800;
            exact.dyes={10,20,30,40};
            auto zero=exact;zero.tab=0;zero.skin=700;zero.dyes={50,60,70,80};
            auto other=exact;other.tab=1;other.skin=701;other.dyes={51,61,71,81};
            source.equipment.insert(source.equipment.begin(),zero);
            source.equipment.push_back(other);
            auto current=*admitted;
            current.equipment.front().id=123;current.equipment.front().skin=800;
            const auto project=[&](const AlterEgo::Character& owner,const AlterEgo::Character* live,int tab=2){
                return ProjectRetrievedWardrobe(owner,tab,live,noConflicts,effectiveSkin);
            };
            auto look=project(source,&current);
            assert(look&&look->helm_skin==800&&look->helm_dyes[0]==10&&look->helm_dyes[3]==40);
            const auto expected=AlterEgo::ChatLink::EncodeWardrobe(*look);
            AlterEgo::DecodedWardrobeLink decoded{};
            assert(AlterEgo::ChatLink::DecodeWardrobe(expected,decoded)&&decoded.helm_skin==800&&decoded.helm_dyes[2]==30);
            std::reverse(source.equipment.begin(),source.equipment.end());
            look=project(source,&current);
            assert(look&&AlterEgo::ChatLink::EncodeWardrobe(*look)==expected);
            auto first=project(source,nullptr,1);
            assert(first&&first->helm_skin==701&&first->helm_dyes[0]==51);
            current.equipment.front().dyes={42,-2,42,1};
            look=project(source,&current);
            assert(look&&look->helm_dyes[0]==42&&look->helm_dyes[1]==1&&look->helm_dyes[2]==42&&look->helm_dyes[3]==1);
            current.equipment.front().dyes={42,-1,42,1};
            auto blocked=noConflicts;blocked[GWL_EQUIP_HELM]=1u<<7;
            assert(!ProjectRetrievedWardrobe(source,2,&current,blocked,effectiveSkin));
            current.equipment.front().dyes.clear();
            current.equipment.front().skin=700;
            assert(!project(source,&current));
            current.equipment.front().skin=0;
            look=project(source,&current);
            assert(look&&AlterEgo::ChatLink::EncodeWardrobe(*look)==expected);
            current.equipment.front().id=0;current.equipment.front().explicitly_empty=true;
            assert(!project(source,&current)); // retrieved exact occupied contradicts empty
            source.equipment.erase(std::remove_if(source.equipment.begin(),source.equipment.end(),
                [](const auto& item){return item.tab==2;}),source.equipment.end());
            look=project(source,&current);
            assert(look&&!look->helm_skin&&look->helm_dyes[0]==1&&!(look->visibility_flags&0x0020));
            auto supplement=other;supplement.tab=2;supplement.physical_supplement=true;
            source.equipment.push_back(supplement);
            look=project(source,&current);
            assert(look&&!look->helm_skin);
            auto exactAgain=other;exactAgain.tab=2;exactAgain.skin=800;exactAgain.dyes={10,20,30,40};
            source.equipment.push_back(exactAgain);
            current.equipment.front().id=123;current.equipment.front().explicitly_empty=false;current.equipment.front().skin=800;
            look=project(source,&current);
            assert(look&&AlterEgo::ChatLink::EncodeWardrobe(*look)==expected);
            source.equipment.push_back(exactAgain);
            assert(!project(source,&current)&&!project(source,nullptr));
            source.equipment.pop_back();
            current.equipment.push_back(current.equipment.front());
            assert(!project(source,&current));
        }
        retrieved.equipment.front().skin=9002;
        assert(!RetrievedWardrobeCompatible(retrieved,2,&*admitted,noConflicts,effectiveSkin));
        auto retained=noConflicts;retained[GWL_EQUIP_HELM]=32;
        assert(!RetrievedWardrobeCompatible(retrieved,2,nullptr,retained,effectiveSkin));
        retrieved.scope_stamps[AlterEgo::CharacterScopes::Index(AlterEgo::CharacterScopes::Tabs)]=1;
        auto overlay=liveEquipment(retrieved,*admitted);
        assert(overlay.value.equipment.front().skin==9001&&overlay.value.equipment.front().dyes.empty());
        auto absent=*admitted;absent.equipment.front().skin=0;
        overlay=liveEquipment(retrieved,absent);
        assert(!overlay.value.equipment.front().skin&&overlay.value.equipment.front().dyes.empty());
        auto old=*admitted;old.equipment.front().skin=9006;
        EquipmentConflicts owner;EquipmentObservation observation;
        Persistence::ReconcileEquipmentReceipt(owner,old,observation,receipt,2,true,&*admitted);
        assert(owner.BodyMask(2)[GWL_EQUIP_HELM]&32u);
        old.equipment.front().skin=9001;
        Persistence::Receipt baseOnly{{*receipt.Find(K::Item,2,GWL_EQUIP_HELM)}};
        auto base=Persistence::AdmittedEquipment(*appearance,baseOnly);
        assert(base&&!base->equipment.front().skin);
        Persistence::ReconcileEquipmentReceipt(owner,old,observation,baseOnly,2,true,&*base);
        assert(owner.BodyMask(2)[GWL_EQUIP_HELM]&32u);
        Persistence::ReconcileEquipmentReceipt(owner,old,observation,receipt,2,true,&*admitted);
        assert(!(owner.BodyMask(2)[GWL_EQUIP_HELM]&32u));
        for(auto id:{9002u,9003u,9004u,9005u,9999u}){
            wire.skin_id.value=id;
            auto observed=ProjectActiveEquipment<ConfigurationCatalog>({wire},"Necromancer");
            assert(observed&&observed->equipment.front().skin==id);
        }
        auto wireBack=back;wireBack.skin_id={GWL_VALUE_KNOWN,9004};
        auto backSkin=ProjectActiveEquipment<ConfigurationCatalog>({wireBack},"Necromancer");
        assert(backSkin&&backSkin->equipment.front().skin==9004);
        auto activeWire=gear;activeWire.skin_id={GWL_VALUE_KNOWN,9001};
        auto inactiveWire=activeWire;inactiveWire.template_index=0;inactiveWire.active.value=0;inactiveWire.skin_id.value=9008;
        auto inactiveProjection=ProjectEquipmentTab<ConfigurationCatalog>({activeWire,inactiveWire},"Necromancer",GWL_CONFIGURATION_ALL,1);
        assert(inactiveProjection&&inactiveProjection->equipment.front().skin==9008);
        const auto inactiveFields=Persistence::EquipmentFields(1,&*inactiveProjection,false);
        auto bothFields=fields;bothFields.insert(bothFields.end(),inactiveFields.begin(),inactiveFields.end());
        Persistence::Receipt both{bothFields};
        auto activeBody=Persistence::AdmittedEquipment(*appearance,both);
        auto inactiveBody=Persistence::AdmittedEquipment(*inactiveProjection,both);
        assert(activeBody&&inactiveBody&&activeBody->equipment.front().skin==9001&&inactiveBody->equipment.front().skin==9008);
        auto mismatched=*skin;mismatched.dependency=99;
        auto rejected=Persistence::AdmittedEquipment(*appearance,Persistence::Receipt{{*receipt.Find(K::Item,2,GWL_EQUIP_HELM),mismatched}});
        assert(rejected&&!rejected->equipment.front().skin);
    }
    // D9.1: exercise the same qualified projection, receipt reconciliation,
    // exact-template wardrobe encoder and decoder used by the host.
    {
        using namespace AlterEgo;
        namespace DC=AlterEgo::DyeChannels;
        constexpr uint32_t coat=GWL_EQUIP_COAT,first=1u<<6,second=1u<<7,third=1u<<8;
        const auto effective=[](const EquipmentItem& row){
            return EffectiveRetrievedSkin(row,ConfigurationCatalog::GetItemInfo);
        };
        const auto makeOwner=[](uint32_t skin,std::vector<int> dyes){
            Character ch;ch.profession="Necromancer";ch.race="Human";ch.gender="Male";ch.active_equipment_tab=2;
            EquipmentItem item;item.id=123;item.tab=2;item.slot="Coat";item.skin=skin;item.dyes=std::move(dyes);
            ch.equipment.push_back(item);item.tab=1;ch.equipment.push_back(item);
            return ch;
        };
        const auto read=[&](const Character& retrieved,EquipmentConflicts& conflicts,int tab,bool active,
                            const std::vector<int>& dyes,uint32_t skin=800,uint32_t base=123,bool reject=false){
            GWL_EquipmentAppearanceRow row{};auto& e=row.equipment;
            e.template_index=static_cast<uint32_t>(tab-1);e.slot=coat;e.active={GWL_VALUE_KNOWN,1};
            if(base){
                e.state=GWL_SLOT_OCCUPIED;e.item_id={GWL_VALUE_KNOWN,base};
                if(skin)e.skin_id={GWL_VALUE_KNOWN,skin};
                for(size_t i=0;i<dyes.size();++i){
                    if(dyes[i]>0)row.dyes[i].dye_id={GWL_VALUE_KNOWN,static_cast<uint32_t>(dyes[i])};
                }
            }else e.state=GWL_SLOT_EMPTY;
            // Single active row is structurally valid; inactive admission
            // uses all-scope with a separate active marker.
            std::vector<GWL_EquipmentAppearanceRow> rows{row};
            auto scope=GWL_CONFIGURATION_ACTIVE;
            if(!active){
                rows[0].equipment.active.value=0;
                auto marker=row;marker.equipment.template_index=static_cast<uint32_t>(retrieved.active_equipment_tab-1);
                marker.equipment.active.value=1;rows.push_back(marker);scope=GWL_CONFIGURATION_ALL;
            }
            auto projected=ProjectAppearanceTab<ConfigurationCatalog>(rows,retrieved,scope,tab);
            assert(projected);
            Persistence::Receipt receipt{reject?std::vector<Persistence::Field>{}:Persistence::EquipmentFields(tab,&*projected,active,true)};
            auto admitted=Persistence::AdmittedEquipment(*projected,receipt);
            EquipmentObservation difference;EquipmentDifferences(retrieved,rows[0].equipment,difference,active);
            Persistence::ReconcileEquipmentReceipt(conflicts,retrieved,difference,receipt,tab,active,admitted?&*admitted:nullptr,effective);
            return admitted;
        };
        const auto exportLook=[&](const Character& owner,const EquipmentConflicts& conflicts,
                                  int tab,const std::optional<Character>& admitted){
            auto result=ProjectRetrievedWardrobe(owner,tab,admitted?&*admitted:nullptr,conflicts.BodyMask(tab),effective);
            if(result){
                DecodedWardrobeLink decoded{};
                assert(ChatLink::DecodeWardrobe(ChatLink::EncodeWardrobe(*result),decoded));
                assert(decoded.chest_skin==result->chest_skin);
                for(size_t i=0;i<4;++i)assert(decoded.chest_dyes[i]==result->chest_dyes[i]);
            }
            return result;
        };
        for(auto explicitSkin:{0u,800u}){
            auto retrieved=makeOwner(explicitSkin,{10,20,30,40});
            EquipmentConflicts conflicts;
            auto live=read(retrieved,conflicts,2,true,{42,20,30,40});
            auto look=exportLook(retrieved,conflicts,2,live);
            assert(look&&look->chest_skin==800&&look->chest_dyes[0]==42);
            assert(conflicts.BodyMask(2)[coat]==first);
            live=read(retrieved,conflicts,2,true,{});
            assert(live&&live->equipment.front().dyes.empty()&&!exportLook(retrieved,conflicts,2,live));
            assert(!exportLook(retrieved,conflicts,2,{})); // expiry never resurrects 10
            assert(exportLook(retrieved,conflicts,1,{})->chest_dyes[0]==10);
            live=read(retrieved,conflicts,1,false,{10,42,42,40});
            assert(conflicts.BodyMask(1)[coat]==(second|third)&&conflicts.BodyMask(2)[coat]==first);
            assert(exportLook(retrieved,conflicts,1,live)->chest_dyes[2]==42);
            live=read(retrieved,conflicts,2,true,{10,20,30,40},800,123,true);
            assert(!live&&conflicts.BodyMask(2)[coat]==first);
            live=read(retrieved,conflicts,2,true,{10});
            assert(conflicts.BodyMask(2)[coat]==0&&exportLook(retrieved,conflicts,2,live)->chest_dyes[0]==10);
            live=read(retrieved,conflicts,2,true,{43,20,30,40});
            assert(exportLook(retrieved,conflicts,2,live)->chest_dyes[0]==43);
            live=read(retrieved,conflicts,2,true,{});
            assert(!exportLook(retrieved,conflicts,2,live));
            live=read(retrieved,conflicts,2,true,{1});
            assert(exportLook(retrieved,conflicts,2,live)->chest_dyes[0]==1);
            live=read(retrieved,conflicts,2,true,{});
            assert(!exportLook(retrieved,conflicts,2,live));
            live=read(retrieved,conflicts,2,true,{},801);
            assert(conflicts.BodyMask(2)[coat]==32u&&!exportLook(retrieved,conflicts,2,live));
            live=read(retrieved,conflicts,2,true,{},800);
            assert(conflicts.BodyMask(2)[coat]==0);
            live=read(retrieved,conflicts,2,true,{42});
            live=read(retrieved,conflicts,2,true,{},800,124);
            assert((conflicts.BodyMask(2)[coat]&960u)==0&&!exportLook(retrieved,conflicts,2,live));
            live=read(retrieved,conflicts,2,true,{},0,0);
            assert((conflicts.BodyMask(2)[coat]&960u)==0&&!exportLook(retrieved,conflicts,2,live));
        }
        for(auto explicitSkin:{0u,800u})for(bool missing:{false,true}){
            auto retrieved=makeOwner(explicitSkin,missing?std::vector<int>{}:std::vector<int>{0,20,30,40});
            EquipmentConflicts conflicts;
            // The retrieved-only/legacy convention is unchanged until
            // a qualified applicable observation establishes protection.
            assert(exportLook(retrieved,conflicts,2,{})->chest_dyes[0]==1);
            auto legacy=read(retrieved,conflicts,2,true,{});
            assert(exportLook(retrieved,conflicts,2,legacy)->chest_dyes[0]==1);
            auto live=read(retrieved,conflicts,2,true,{42,20,30,40});
            assert(exportLook(retrieved,conflicts,2,live)->chest_dyes[0]==42);
            assert(conflicts.BodyMask(2)[coat]&first);
            assert(!conflicts.BodyConflict(2)&&conflicts.BodyProtected(2)); // absent API is not a positive contradiction
            live=read(retrieved,conflicts,2,true,{});
            assert(!exportLook(retrieved,conflicts,2,live));
            live=read(retrieved,conflicts,2,true,{43,20,30,40});
            assert(exportLook(retrieved,conflicts,2,live)->chest_dyes[0]==43);
            live=read(retrieved,conflicts,2,true,{1,20,30,40});
            assert(exportLook(retrieved,conflicts,2,live)->chest_dyes[0]==1);
            live=read(retrieved,conflicts,2,true,{});
            assert(!exportLook(retrieved,conflicts,2,live));
        }
        // Genuinely inapplicable channel has an independently admitted
        // position, and may encode its wire default without guessing.
        auto retrieved=makeOwner(802,{0,20,30,40});
        EquipmentConflicts conflicts;
        auto live=read(retrieved,conflicts,2,true,{0,20,30,40},802);
        assert(live&&live->equipment.front().dyes[0]==DC::Inapplicable);
        assert(exportLook(retrieved,conflicts,2,live)->chest_dyes[0]==1);
        assert(!conflicts.BodyMask(2)[coat]);
        auto unavailable=read(retrieved,conflicts,2,true,{},802);
        assert(exportLook(retrieved,conflicts,2,unavailable)->chest_dyes[0]==1);
        auto unknownSkin=retrieved;unknownSkin.equipment.front().skin=0;
        unknownSkin.equipment.front().skin_unavailable=true;
        assert(!effective(unknownSkin.equipment.front()));
        assert(!exportLook(unknownSkin,conflicts,2,live));
        auto defaultRow=retrieved.equipment.front();defaultRow.skin=0;
        assert(effective(defaultRow)==800);
        assert(!EffectiveRetrievedSkin(defaultRow,[](uint32_t id){
            ItemInfo info;info.id=id;info.default_skin=800;return std::optional<ItemInfo>(info);
        }));
        assert(DC::RetrievedSkin(nlohmann::json::object(),true)==0u&&!DC::RetrievedSkin(nlohmann::json::object(),false));
        assert(!DC::RetrievedSkin(nlohmann::json{{"skin",nullptr}},true)&&!DC::RetrievedSkin(nlohmann::json{{"skin",-1}},true));
    }
    // Positive same-tab fallback; never borrow an incompatible socket
    // array or dependent fields belonging to a replacement base item.
    AlterEgo::Character gearApi;gearApi.profession="Necromancer";
    gearApi.scope_stamps[AlterEgo::CharacterScopes::Index(AlterEgo::CharacterScopes::Tabs)]=1;
    auto apiHelm=*acceptedHelm;apiHelm.stat_id=3;apiHelm.infusions={42};apiHelm.infusions_observed=true;
    gearApi.equipment.push_back(apiHelm);
    AlterEgo::EquipmentItem boots;boots.slot="Boots";boots.id=88;boots.tab=2;boots.upgrades={43};boots.upgrades_observed=true;
    gearApi.equipment.push_back(boots);
    auto wrongGear=boots;wrongGear.slot="Coat";wrongGear.tab=1;gearApi.equipment.push_back(wrongGear);
    wrongGear.tab=2;wrongGear.physical_supplement=true;gearApi.equipment.push_back(wrongGear);
    // Full capacity establishes a complete collection even if unused
    // wire positions are unknown. Receipt qualification is still necessary.
    {
        EquipmentObservation raw;
        gearApi.active_equipment_tab=2;
        EquipmentDifferences(gearApi,gear,raw);
        assert(!(raw.body.slots[GWL_EQUIP_HELM].comparable&(1u<<4)));
        auto complete=Persistence::AdmittedEquipment(*equipment,Persistence::Receipt{gearFields});
        assert(complete);
        Persistence::CompareAdmittedComponents(gearApi,complete.operator->(),raw,true);
        assert((raw.body.slots[GWL_EQUIP_HELM].comparable&(1u<<4))&&!raw.body.slots[GWL_EQUIP_HELM].Conflict());
        EquipmentBodyConflicts prior;prior.slots[GWL_EQUIP_HELM].Compare(4,true);
        prior.Reconcile(raw.body);assert(!prior.slots[GWL_EQUIP_HELM].Conflict());
        EquipmentObservation rejected;
        Persistence::CompareAdmittedComponents(gearApi,admittedGear.operator->(),rejected,true);
        assert(!(rejected.body.slots[GWL_EQUIP_HELM].comparable&(1u<<4)));
        auto changed=gearApi;changed.equipment.front().id=99;
        Persistence::CompareAdmittedComponents(changed,complete.operator->(),rejected,true);
        assert(!(rejected.body.slots[GWL_EQUIP_HELM].comparable&(1u<<4)));
        auto different=gearApi;different.equipment.front().infusions={42,42};
        Persistence::CompareAdmittedComponents(different,complete.operator->(),rejected,true);
        assert(rejected.body.slots[GWL_EQUIP_HELM].Conflict());
    }
    const auto selectedGear=liveEquipment(gearApi,*admittedGear);
    const auto* helmCurrent=AlterEgo::FindComparisonEquipment(selectedGear.value.equipment,"Helm",2);
    assert(helmCurrent&&!helmCurrent->stat_id&&!helmCurrent->infusions_observed&&helmCurrent->infusions.empty());
    assert(!AlterEgo::FindComparisonEquipment(selectedGear.value.equipment,"Boots",2));
    assert(!AlterEgo::FindComparisonEquipment(selectedGear.value.equipment,"Coat",2));
    assert(!selectedGear.value.scope_stamps[AlterEgo::CharacterScopes::Index(AlterEgo::CharacterScopes::Tabs)]);
    // Selection of the full API body remains possible only without a Live body.
    assert(!CC::Equipment(gearApi,nullptr,2,false));
    auto markerOnly=CC::Equipment(gearApi,nullptr,2,true);
    assert(markerOnly&&markerOnly->missingBody&&markerOnly->value.equipment.empty());
    auto missing=*admittedGear;missing.equipment.clear();
    assert(liveEquipment(gearApi,missing).value.equipment.empty());
    auto replacement=*admittedGear;
    auto& replacementHelm=*std::find_if(replacement.equipment.begin(),replacement.equipment.end(),[](const auto& item){return item.slot=="Helm";});
    replacementHelm.id=99;replacementHelm.infusions={99};
    const auto replaced=liveEquipment(gearApi,replacement);
    const auto* selectedHelm=AlterEgo::FindComparisonEquipment(replaced.value.equipment,"Helm",2);
    assert(selectedHelm&&selectedHelm->id==99&&selectedHelm->infusions==std::vector<uint32_t>{99}&&!selectedHelm->stat_id);
    gearApi.equipment.push_back(apiHelm);
    assert(!AlterEgo::FindComparisonEquipment(liveEquipment(gearApi,*admittedGear).value.equipment,"Helm",2)->stat_id);
    // With one authoritative body, verified and unresolved set results
    // retain their independent verdicts, without cross-set API borrowing.
    AlterEgo::BuildComparison sets;
    sets.Add("Sigils","Terrestrial Set I","1","1","1","1");
    sets.AddUnverified("Sigils","Terrestrial Set II","2","Not reported");
    sets.ClassifySources([](const auto&){return AlterEgo::ComparisonSource::PartialLive;});
    assert(sets.Rows()[0].verified&&sets.Rows()[0].source==AlterEgo::ComparisonSource::PartialLive);
    assert(!sets.Rows()[1].verified&&sets.UnverifiedCount()==1);
    assert(!AlterEgo::Recognize(sets).equipmentApiFallback);
    AlterEgo::BuildComparison protective;
    protective.Add("Equipment stats","Helm","3","3","3","3");
    protective.Add("Exact item IDs","Helm","15","16","15","16");
    protective.SetCoverage(true,true);protective.InvalidateEquipment();
    assert(!protective.EquipmentCovered()&&protective.DifferenceCount()==0&&protective.UnverifiedCount()==2);
    assert(protective.Rows()[0].source==AlterEgo::ComparisonSource::RetrievedApi&&!AlterEgo::Recognize(protective).Full());
    gear.infusions[1]={};gear.upgrades[0]={};gear.stat_id={GWL_VALUE_KNOWN,99};
    equipment=ProjectActiveEquipment<ConfigurationCatalog>({gear},"Necromancer");
    assert(equipment&&equipment->equipment.front().stat_id==99&&!equipment->equipment.front().upgrades_observed&&!equipment->equipment.front().infusions_observed);
    gear.item_id={GWL_VALUE_KNOWN,16};
    assert(ProjectActiveEquipment<ConfigurationCatalog>({gear},"Necromancer")->equipment.front().id==16);
    GWL_EquipmentRow ring=back;ring.slot=GWL_EQUIP_RING_1;ring.item_id={GWL_VALUE_KNOWN,17};
    ring.infusions[0]={GWL_VALUE_KNOWN,42};ring.infusions[2]={GWL_VALUE_KNOWN,42};
    equipment=ProjectActiveEquipment<ConfigurationCatalog>({ring},"Necromancer");
    assert(equipment&&equipment->equipment.front().infusions.size()==2&&!equipment->equipment.front().infusions_observed);
    const auto partialFields=Persistence::EquipmentFields(2,&*equipment);
    assert(partialFields.size()==3&&std::none_of(partialFields.begin(),partialFields.end(),[](const auto& field){return field.kind==K::Infusions;}));
    const auto submittedPartial=Persistence::EquipmentFields(2,&*equipment,true,true);
    assert(submittedPartial.size()==4&&submittedPartial.back().partial&&submittedPartial.back().count==2);
    auto admittedPartial=Persistence::AdmittedEquipment(*equipment,Persistence::Receipt{submittedPartial});
    assert(admittedPartial&&admittedPartial->equipment[0].infusions==std::vector<uint32_t>({42,42})&&!admittedPartial->equipment[0].infusions_observed);
    auto withoutSelection=submittedPartial;withoutSelection.erase(withoutSelection.begin());
    auto independentPartial=Persistence::AdmittedEquipment(*equipment,Persistence::Receipt{withoutSelection});
    assert(independentPartial&&independentPartial->equipment[0].infusions==admittedPartial->equipment[0].infusions&&!independentPartial->equipment[0].infusions_observed);
    assert(!Persistence::AdmittedEquipment(*equipment,Persistence::Receipt{}));
    auto partialApi=*equipment;partialApi.scope_stamps[AlterEgo::CharacterScopes::Index(AlterEgo::CharacterScopes::Tabs)]=1;
    partialApi.equipment[0].infusions={42,42,42};partialApi.equipment[0].infusions_observed=true;
    auto compatible=liveEquipment(partialApi,*admittedPartial);
    assert(compatible.value.equipment[0].infusions==std::vector<uint32_t>({42,42})&&!compatible.value.equipment[0].infusions_observed);
    auto wholeCurrent=*admittedPartial;
    wholeCurrent.equipment[0].infusions.clear();
    wholeCurrent.equipment[0].infusions_observed=false;
    const auto whole=liveEquipment(partialApi,wholeCurrent);
    assert(whole.value.equipment[0].infusions.empty()&&!whole.value.equipment[0].infusions_observed);
    AlterEgo::BuildComparison wholeAggregate;
    wholeAggregate.Add("Infusion totals","Terrestrial Set I / Agony Resistance","1","1","1","1");
    wholeAggregate.Add("Infusion totals","Terrestrial Set I / Power","1","2","1","2");
    wholeAggregate.AddUnverified("Infusion totals","Terrestrial Set II / Precision","1","Not reported");
    wholeAggregate.ClassifySources([](const auto&){return AlterEgo::ComparisonSource::PartialLive;});
    assert(wholeAggregate.Rows()[0].verified&&wholeAggregate.Rows()[0].matches);
    assert(wholeAggregate.Rows()[1].verified&&!wholeAggregate.Rows()[1].matches);
    assert(!wholeAggregate.Rows()[2].verified&&wholeAggregate.DifferenceCount()==1&&wholeAggregate.UnverifiedCount()==1);
    assert(!AlterEgo::Recognize(wholeAggregate).equipmentApiFallback);
    partialApi.equipment[0].infusions={42,43,43};
    auto contradictory=liveEquipment(partialApi,*admittedPartial);
    assert(contradictory.value.equipment[0].infusions.size()==2&&!contradictory.value.equipment[0].infusions_observed);
    ring.infusions[1]={GWL_VALUE_KNOWN,42};
    equipment=ProjectActiveEquipment<ConfigurationCatalog>({ring},"Necromancer");
    assert(equipment&&equipment->equipment.front().infusions.size()==3&&equipment->equipment.front().infusions_observed);
    ring.infusions[1]={GWL_VALUE_KNOWN,43}; // a Rune is not an infusion
    equipment=ProjectActiveEquipment<ConfigurationCatalog>({ring},"Necromancer");
    assert(equipment&&equipment->equipment.front().infusions==std::vector<uint32_t>({42,43,42})&&!equipment->equipment.front().infusions_observed);
    // Representative ordinary equipment with a fully populated two-handed
    // weapon and aquatic armor. Reuse the same projection and receipt path.
    {
        const auto known=[](uint32_t id){return GWL_U32{GWL_VALUE_KNOWN,id};};
        GWL_EquipmentRow weapon{};weapon.template_index=1;weapon.active=known(1);
        weapon.slot=GWL_EQUIP_WEAPON_A_MAIN;weapon.state=GWL_SLOT_OCCUPIED;
        weapon.item_id=known(103928);weapon.stat_id=known(161);
        weapon.upgrades[0]=known(24618);weapon.upgrades[1]=known(24615);
        weapon.infusions[0]=known(49433);weapon.infusions[1]=known(49433);
        auto breather=weapon;breather.slot=GWL_EQUIP_HELM_AQUATIC;breather.item_id=known(79873);
        breather.upgrades[0]={};breather.upgrades[1]=known(74978);
        breather.infusions[0]=known(49432);breather.infusions[1]={};
        auto ordinary=ProjectActiveEquipment<ConfigurationCatalog>({weapon,breather},"Necromancer");
        assert(ordinary&&ordinary->equipment.size()==2);
        const auto& sword=ordinary->equipment[0];
        const auto& helm=ordinary->equipment[1];
        assert(sword.stat_id==161&&sword.upgrades_observed&&sword.infusions_observed);
        assert(sword.infusions.size()==2&&sword.infusions[0]==49433&&sword.infusions[1]==49433);
        assert(helm.stat_id==161&&helm.upgrades_observed&&helm.infusions_observed);
        assert(helm.upgrades.size()==1&&helm.upgrades[0]==74978);
        const auto fields=Persistence::EquipmentFields(2,&*ordinary);
        for(const auto& field:fields)assert(AlterEgo::Cache::LiveConfigurationStore::Valid(field));
        const auto admitted=Persistence::AdmittedEquipment(*ordinary,Persistence::Receipt{fields});
        assert(admitted&&admitted->equipment.size()==2);
        const auto* persisted=AlterEgo::FindComparisonEquipment(admitted->equipment,"WeaponA1",2);
        assert(persisted&&persisted->infusions==sword.infusions&&persisted->infusions_observed);
        // Both wire generations must preserve the original base and socket data.
        weapon.skin_id=known(9005);breather.skin_id=known(9006);
        auto withSkins=ProjectActiveEquipment<ConfigurationCatalog>({weapon,breather},"Necromancer");
        assert(withSkins&&withSkins->equipment[0].skin==9005&&withSkins->equipment[1].skin==9006);
        assert(withSkins->equipment[0].infusions==sword.infusions&&withSkins->equipment[1].upgrades==helm.upgrades);
        weapon.skin_id=known(9007); // wrong physical weapon family
        auto wrongSkin=ProjectActiveEquipment<ConfigurationCatalog>({weapon},"Necromancer");
        assert(wrongSkin&&wrongSkin->equipment.front().skin==9007&&wrongSkin->equipment.front().infusions==sword.infusions);
        weapon.skin_id={};breather.skin_id={};
        weapon.infusions[1]={};
        ordinary=ProjectActiveEquipment<ConfigurationCatalog>({weapon},"Necromancer");
        assert(ordinary&&ordinary->equipment.front().infusions.size()==1&&!ordinary->equipment.front().infusions_observed);
        weapon.upgrades[1]={};
        ordinary=ProjectActiveEquipment<ConfigurationCatalog>({weapon},"Necromancer");
        assert(ordinary&&ordinary->equipment[0].upgrades==std::vector<uint32_t>{24618}&&!ordinary->equipment[0].upgrades_observed);
        auto submitted=Persistence::EquipmentFields(2,&*ordinary,true,true);
        auto winner=Persistence::AdmittedEquipment(*ordinary,Persistence::Receipt{submitted});
        assert(winner&&winner->equipment[0].upgrades==ordinary->equipment[0].upgrades&&!winner->equipment[0].upgrades_observed);
        auto old=*ordinary;old.scope_stamps[AlterEgo::CharacterScopes::Index(AlterEgo::CharacterScopes::Tabs)]=1;
        old.equipment[0].upgrades={24615,24618};old.equipment[0].upgrades_observed=true;
        auto fallback=liveEquipment(old,*winner);
        assert(fallback.value.equipment[0].upgrades==std::vector<uint32_t>{24618}&&!fallback.value.equipment[0].upgrades_observed);
        old.equipment[0].upgrades={24615,24615};
        fallback=liveEquipment(old,*winner);
        assert(fallback.value.equipment[0].upgrades==std::vector<uint32_t>{24618}&&!fallback.value.equipment[0].upgrades_observed);
        weapon.upgrades[1]=known(999999);
        ordinary=ProjectActiveEquipment<ConfigurationCatalog>({weapon},"Necromancer");
        assert(ordinary&&ordinary->equipment[0].upgrades==std::vector<uint32_t>({24618,999999})&&ordinary->equipment[0].upgrades_observed);
    }
    // D10.5.3: every public semantic equipment coordinate must support
    // occupied/empty/unavailable transitions and exact receipt isolation.
    {
        const auto known=[](uint32_t id){return GWL_U32{GWL_VALUE_KNOWN,id};};
        const std::array<uint32_t,GWL_EQUIP_RELIC+1> ids={
            0,79873,16,123,100010,100011,15,100012,100013,100014,100014,17,17,100015,
            100001,100002,100001,100002,108468,100003,100016};
        std::vector<GWL_EquipmentRow> rows;
        for(uint32_t slot=1;slot<=GWL_EQUIP_RELIC;++slot){
            GWL_EquipmentRow row{};row.slot=slot;row.template_index=1;row.active=known(1);
            row.state=GWL_SLOT_OCCUPIED;row.item_id=known(ids[slot]);
            if(slot!=GWL_EQUIP_RELIC)row.stat_id=known(161);
            if(slot==GWL_EQUIP_HELM)row.skin_id=known(9001);
            if(slot==GWL_EQUIP_BACK)row.skin_id=known(9004);
            if(slot<=GWL_EQUIP_SHOULDERS&&slot!=GWL_EQUIP_BACK)row.upgrades[0]=known(43);
            if(slot>=GWL_EQUIP_WEAPON_A_MAIN&&slot<=GWL_EQUIP_WEAPON_AQUATIC_B)row.upgrades[0]=known(24618);
            if(slot!=GWL_EQUIP_AMULET&&slot!=GWL_EQUIP_RELIC)row.infusions[0]=known(42);
            rows.push_back(row);
        }
        const auto admit=[&](const auto& input,GWL_ConfigurationScope scope=GWL_CONFIGURATION_ACTIVE,int tab=2,bool active=true){
            const auto projection=ProjectEquipmentTab<ConfigurationCatalog>(input,"Necromancer",scope,tab);
            assert(projection);
            auto fields=Persistence::EquipmentFields(tab,&*projection,active,true);
            for(const auto& field:fields)assert(AlterEgo::Cache::LiveConfigurationStore::Valid(field));
            return Persistence::AdmittedEquipment(*projection,Persistence::Receipt{fields});
        };
        const auto at=[](const AlterEgo::Character& ch,uint32_t slot,int tab=2){
            return AlterEgo::FindComparisonEquipment(ch.equipment,EquipmentSlot(slot),tab);
        };
        const auto initial=admit(rows);assert(initial&&initial->equipment.size()==GWL_EQUIP_RELIC);
        auto api=*initial;api.scope_stamps[AlterEgo::CharacterScopes::Index(AlterEgo::CharacterScopes::Tabs)]=1;
        for(uint32_t slot=1;slot<=GWL_EQUIP_RELIC;++slot){
            const auto* item=at(api,slot);assert(item&&item->id==ids[slot]&&!item->explicitly_empty);
            // A known omitted optional definition must not drop base identity.
            auto unavailable=rows;auto& partial=unavailable[slot-1];partial.stat_id=known(999999);
            partial.skin_id=known(999999);
            auto partialBody=admit(unavailable);assert(partialBody&&at(*partialBody,slot)->id==ids[slot]);
            assert(at(*partialBody,slot)->stat_id==999999);
            assert(at(*partialBody,slot)->skin==(AlterEgo::Cache::LiveConfigurationStore::SkinPosition(slot)?999999u:0u));
            // Explicit removal wins over stale positives. Unknown is not removal.
            auto cleared=rows;auto& empty=cleared[slot-1];empty={};empty.slot=slot;
            empty.template_index=1;empty.active=known(1);empty.state=GWL_SLOT_EMPTY;
            auto removed=admit(cleared);assert(removed&&at(*removed,slot)->explicitly_empty);
            EquipmentObservation delta;EquipmentDifferences(api,empty,delta);
            EquipmentConflicts conflicts;
            auto receipt=Persistence::Receipt{Persistence::EquipmentFields(2,&*removed,true,true)};
            Persistence::ReconcileEquipmentReceipt(conflicts,api,delta,receipt,2,true,&*removed);
            assert((conflicts.BodyMask(2)[slot]&3u)==3u);
            auto unknown=cleared;unknown[slot-1].state=GWL_SLOT_UNKNOWN;
            auto unknownBody=admit(unknown);
            assert(unknownBody&&!at(*unknownBody,slot));
            auto blocked=liveEquipment(api,*unknownBody);
            assert(!at(blocked.value,slot));
            auto returned=admit(rows);
            delta={};EquipmentDifferences(api,rows[slot-1],delta);
            receipt={Persistence::EquipmentFields(2,&*returned,true,true)};
            Persistence::ReconcileEquipmentReceipt(conflicts,api,delta,receipt,2,true,&*returned);
            assert(!(conflicts.BodyMask(2)[slot]&3u));
            assert(at(*returned,slot)->id==ids[slot]&&!at(*returned,slot)->explicitly_empty);
        }
        auto all=rows;
        for(auto row:rows){row.template_index=2;row.active=known(0);
            if(row.slot==GWL_EQUIP_RELIC)row.item_id=known(100017);
            all.push_back(row);}
        auto inactive=admit(all,GWL_CONFIGURATION_ALL,3,false);
        assert(inactive&&inactive->equipment.size()==GWL_EQUIP_RELIC);
        assert(at(*inactive,GWL_EQUIP_RELIC,3)->id==100017&&!at(*inactive,GWL_EQUIP_RELIC,2));
        // Same definition in both ring/accessory positions is not ambiguity.
        assert(at(*inactive,GWL_EQUIP_RING_1,3)->id==at(*inactive,GWL_EQUIP_RING_2,3)->id);
        auto duplicate=all;duplicate.push_back(all.front());
        assert(!ProjectEquipmentTab<ConfigurationCatalog>(duplicate,"Necromancer",GWL_CONFIGURATION_ALL,2));
        for(auto invalid:{100018u,100019u,100020u,999999u,17u}){
            auto wrong=rows;wrong[GWL_EQUIP_HELM-1].item_id=known(invalid);
            auto body=admit(wrong);
            assert(body&&at(*body,GWL_EQUIP_HELM)->id==invalid&&body->equipment.size()==GWL_EQUIP_RELIC);
        }
        // New skin identity is independently observed before its metadata;
        // the underlying item and unrelated slots stay Live.
        auto changed=rows;auto& helm=changed[GWL_EQUIP_HELM-1];helm.skin_id=known(999999);
        auto body=admit(changed);EquipmentObservation delta;
        EquipmentDifferences(api,helm,delta);
        ProtectChangedEquipmentSkin(api,helm,delta,true,ExplicitRetrievedSkin);
        EquipmentConflicts conflicts;
        auto receipt=Persistence::Receipt{Persistence::EquipmentFields(2,&*body,true,true)};
        Persistence::ReconcileEquipmentReceipt(conflicts,api,delta,receipt,2,true,&*body);
        assert(conflicts.BodyMask(2)[GWL_EQUIP_HELM]&32u);
        const auto overlay=liveEquipment(api,*body);
        assert(at(overlay.value,GWL_EQUIP_HELM)->id==15&&at(overlay.value,GWL_EQUIP_HELM)->skin==999999);
        assert(at(overlay.value,GWL_EQUIP_BACK)->skin==9004);
        helm.skin_id=known(9001);body=admit(changed);delta={};
        EquipmentDifferences(api,helm,delta);ProtectChangedEquipmentSkin(api,helm,delta,true,ExplicitRetrievedSkin);
        receipt={Persistence::EquipmentFields(2,&*body,true,true)};
        Persistence::ReconcileEquipmentReceipt(conflicts,api,delta,receipt,2,true,&*body);
        assert(!(conflicts.BodyMask(2)[GWL_EQUIP_HELM]&32u));
    }
    // D10.5.3: a terrestrial spear with the public Harpoon subtype.
    // Exercise the actual projection, receipt and retrieved overlay path.
    {
        const auto known=[](uint32_t id){return GWL_U32{GWL_VALUE_KNOWN,id};};
        const auto make=[&](uint32_t slot,uint32_t id){
            GWL_EquipmentRow row{};row.template_index=1;row.active=known(1);
            row.slot=slot;row.state=id?GWL_SLOT_OCCUPIED:GWL_SLOT_EMPTY;
            if(id)row.item_id=known(id);
            return row;
        };
        auto main=make(GWL_EQUIP_WEAPON_A_MAIN,100001);
        auto off=make(GWL_EQUIP_WEAPON_A_OFF,100002);
        auto spear=make(GWL_EQUIP_WEAPON_B_MAIN,108468);
        auto vacant=make(GWL_EQUIP_WEAPON_B_OFF,0);
        spear.stat_id=known(161);spear.upgrades[0]=known(24618);
        {
            GWL_EquipmentAppearanceRow raw{};raw.equipment=spear;
            raw.equipment.skin_id=known(999998);
            auto other=raw;other.equipment.template_index=2;other.equipment.active=known(0);
            other.equipment.item_id=known(999999);
            auto empty=raw;empty.equipment=vacant;
            auto metadata=EquipmentMetadata({raw,other,empty},GWL_CONFIGURATION_ALL,2,0);
            assert(metadata.items==std::vector<uint32_t>({24618,108468}));
            assert(metadata.stats==std::vector<uint32_t>{161}&&metadata.skins==std::vector<uint32_t>{999998});
            metadata=EquipmentMetadata({raw,other,empty},GWL_CONFIGURATION_ALL,2,3);
            assert(metadata.items==std::vector<uint32_t>({24618,108468,999999}));
            assert(EquipmentMetadata({raw,raw},GWL_CONFIGURATION_ACTIVE,2,0).items.empty());
        }
        const auto admit=[&](const GWL_EquipmentRow& b){
            auto projected=ProjectActiveEquipment<ConfigurationCatalog>({main,off,b,vacant},"Engineer");
            assert(projected&&projected->equipment.size()==4);
            auto fields=Persistence::EquipmentFields(2,&*projected,true,true);
            for(const auto& field:fields)assert(AlterEgo::Cache::LiveConfigurationStore::Valid(field));
            return Persistence::AdmittedEquipment(*projected,Persistence::Receipt{fields});
        };
        auto initial=admit(spear);assert(initial&&initial->equipment.size()==4);
        auto cosmetic=spear;cosmetic.skin_id=known(9010);
        auto transmuted=admit(cosmetic);
        assert(transmuted&&AlterEgo::FindComparisonEquipment(transmuted->equipment,"WeaponB1",2)->skin==9010);
        auto helmet=make(GWL_EQUIP_HELM,15);helmet.skin_id=known(9009);
        auto clothing=ProjectActiveEquipment<ConfigurationCatalog>({helmet},"Necromancer");
        assert(clothing&&clothing->equipment.front().skin==9009);
        assert(ProjectActiveEquipment<ConfigurationCatalog>({helmet},"Engineer")->equipment.front().id==15);
        auto old=*initial;old.scope_stamps[AlterEgo::CharacterScopes::Index(AlterEgo::CharacterScopes::Tabs)]=1;
        auto removed=admit(make(GWL_EQUIP_WEAPON_B_MAIN,0));assert(removed);
        auto removal=liveEquipment(old,*removed);
        const auto* empty=AlterEgo::FindComparisonEquipment(removal.value.equipment,"WeaponB1",2);
        assert(empty&&empty->explicitly_empty&&!empty->id);
        // An unavailable replacement must not revive a removed item; a
        // contradictory weapon pair must not borrow an old opposite hand.
        EquipmentBodyConflicts local;
        local.slots[GWL_EQUIP_WEAPON_B_MAIN].Compare(1,true);
        auto missing=*removed;
        missing.equipment.erase(std::remove_if(missing.equipment.begin(),missing.equipment.end(),[](const auto& item){
            return item.slot=="WeaponB1"||item.slot=="WeaponB2";
        }),missing.equipment.end());
        auto oldPair=old;
        auto* b2=std::find_if(oldPair.equipment.begin(),oldPair.equipment.end(),[](const auto& item){return item.slot=="WeaponB2";}).operator->();
        b2->id=100002;b2->explicitly_empty=false;
        auto protectedOverlay=liveEquipment(oldPair,missing);
        assert(!AlterEgo::FindComparisonEquipment(protectedOverlay.value.equipment,"WeaponB1",2)&&!AlterEgo::FindComparisonEquipment(protectedOverlay.value.equipment,"WeaponB2",2));
        auto reequipped=admit(spear);assert(reequipped);
        auto stale=*removed;stale.scope_stamps=old.scope_stamps;
        for(const auto* api:{&old,&stale}){
            auto current=liveEquipment(*api,*reequipped);
            const auto* item=AlterEgo::FindComparisonEquipment(current.value.equipment,"WeaponB1",2);
            assert(item&&item->id==108468&&!item->explicitly_empty&&item->stat_id==161);
            assert(item->upgrades==std::vector<uint32_t>{24618});
        }
        spear.item_id=known(73580);
        auto replacement=admit(spear);assert(replacement);
        const auto* replaced=AlterEgo::FindComparisonEquipment(replacement->equipment,"WeaponB1",2);
        assert(replaced&&replaced->id==73580);
        // Actual receipt reconciliation of both hands, including a
        // replacement that displaces the old offhand and one that doesn't.
        {
            EquipmentConflicts conflicts;
            const auto observe=[&](const AlterEgo::Character& api,const std::vector<GWL_EquipmentRow>& rows,int tab,bool active){
                auto projected=ProjectEquipmentTab<ConfigurationCatalog>(rows,"Engineer",active?GWL_CONFIGURATION_ACTIVE:GWL_CONFIGURATION_ALL,tab);
                assert(projected);
                auto fields=Persistence::EquipmentFields(tab,&*projected,active,true);
                auto current=Persistence::AdmittedEquipment(*projected,Persistence::Receipt{fields});
                assert(current);
                EquipmentObservation raw;
                for(const auto& row:rows)if(static_cast<int>(row.template_index)+1==tab)
                    EquipmentDifferences(api,row,raw,active);
                Persistence::ReconcileEquipmentReceipt(conflicts,api,raw,Persistence::Receipt{fields},tab,active,&*current);
                return liveEquipment(api,*current);
            };
            auto one=make(GWL_EQUIP_WEAPON_B_MAIN,100001);
            auto two=make(GWL_EQUIP_WEAPON_B_OFF,100002);
            auto dual=observe(old,{main,off,one,two},2,true);
            const auto at=[](const auto& value,const char* slot,int tab=2){
                return AlterEgo::FindComparisonEquipment(value.equipment,slot,tab);
            };
            assert(at(dual.value,"WeaponB1")->id==100001&&at(dual.value,"WeaponB2")->id==100002);
            auto dualApi=dual.value;dualApi.scope_stamps=old.scope_stamps;
            one.item_id=known(100002);
            auto changedMain=observe(dualApi,{main,off,one,two},2,true);
            assert(at(changedMain.value,"WeaponB1")->id==100002&&at(changedMain.value,"WeaponB2")->id==100002);
            auto twoHand=observe(dualApi,{main,off,spear,vacant},2,true);
            assert(at(twoHand.value,"WeaponB1")->id==73580&&at(twoHand.value,"WeaponB2")->explicitly_empty);
            auto noOffhand=observe(dualApi,{main,off,spear},2,true);
            assert(!at(noOffhand.value,"WeaponB2"));
            auto bothEmpty=observe(dualApi,{main,off,make(GWL_EQUIP_WEAPON_B_MAIN,0),vacant},2,true);
            assert(at(bothEmpty.value,"WeaponB1")->explicitly_empty&&at(bothEmpty.value,"WeaponB2")->explicitly_empty);
            auto returned=observe(old,{main,off,make(GWL_EQUIP_WEAPON_B_MAIN,108468),vacant},2,true);
            assert(at(returned.value,"WeaponB1")->id==108468&&!(conflicts.BodyMask(2)[GWL_EQUIP_WEAPON_B_MAIN]&3u));
            // A same-definition replacement can expose a different stat or
            // partial socket set. IDs alone don't establish instance identity.
            auto same=spear;same.item_id=known(108468);same.stat_id=known(3);
            same.upgrades[0]=known(24615);same.upgrades[1]=known(999999);
            auto instance=observe(old,{main,off,same,vacant},2,true);
            assert(at(instance.value,"WeaponB1")->stat_id==3);
            assert(at(instance.value,"WeaponB1")->upgrades==std::vector<uint32_t>({24615,999999}));
            assert(at(instance.value,"WeaponB1")->upgrades_observed);
            auto unknown=make(GWL_EQUIP_WEAPON_B_MAIN,999999);
            auto unresolved=observe(old,{main,off,unknown,vacant},2,true);
            assert(at(unresolved.value,"WeaponB1")->id==999999);
            // Identical base definitions across two templates remain
            // independent: no cross-template stat or socket inference.
            auto other=same;other.template_index=2;other.active=known(0);other.stat_id=known(161);
            other.upgrades[0]=known(24618);other.upgrades[1]={};
            auto api=old;auto priorOther=*at(old,"WeaponB1");priorOther.tab=3;priorOther.stat_id=161;
            api.equipment.push_back(priorOther);
            auto inactive=observe(api,{same,other},3,false);
            assert(at(inactive.value,"WeaponB1",3)->stat_id==161);
            assert(!at(inactive.value,"WeaponB1",2));
            other.active=known(1);same.active=known(0);
            auto switched=observe(api,{other},3,true);
            assert(at(switched.value,"WeaponB1",3)->id==108468&&!at(switched.value,"WeaponB1",2));
            other.item_id=known(73580);
            auto switchedReplacement=observe(api,{other},3,true);
            assert(at(switchedReplacement.value,"WeaponB1",3)->id==73580);
            assert(conflicts.BodyMask(3)[GWL_EQUIP_WEAPON_B_MAIN]&2u);
        }
        auto water=spear;water.slot=GWL_EQUIP_WEAPON_AQUATIC_A;
        assert(ProjectActiveEquipment<ConfigurationCatalog>({water},"Engineer"));
        spear.item_id=known(100003);
        assert(ProjectActiveEquipment<ConfigurationCatalog>({spear},"Engineer")->equipment.front().id==spear.item_id.value);
        spear.item_id=known(108468);spear.slot=GWL_EQUIP_WEAPON_B_OFF;
        assert(ProjectActiveEquipment<ConfigurationCatalog>({spear},"Engineer")->equipment.front().id==spear.item_id.value);
    }
    assert(!ProjectActiveEquipment<ConfigurationCatalog>({back,back},"Necromancer"));
    gear={};gear.slot=GWL_EQUIP_HELM;gear.active={GWL_VALUE_KNOWN,1};gear.state=GWL_SLOT_EMPTY;
    auto empty=ProjectActiveEquipment<ConfigurationCatalog>({gear},"Necromancer");
    assert(empty&&empty->equipment.size()==1&&empty->equipment[0].explicitly_empty&&!empty->equipment[0].id);
    auto emptyFields=Persistence::EquipmentFields(1,&*empty);
    assert(emptyFields.size()==2&&emptyFields[1].kind==K::Item&&emptyFields[1].count==0);
    assert(AlterEgo::Cache::LiveConfigurationStore::Valid(emptyFields[1]));
    auto admittedEmpty=Persistence::AdmittedEquipment(*empty,Persistence::Receipt{emptyFields});
    assert(admittedEmpty&&admittedEmpty->equipment[0].explicitly_empty);
    assert(!Persistence::AdmittedEquipment(*empty,Persistence::Receipt{{emptyFields[0]}}));
    auto oldHelm=gearApi;oldHelm.equipment.clear();auto previousHelm=apiHelm;previousHelm.tab=1;oldHelm.equipment.push_back(previousHelm);
    auto emptyFallback=liveEquipment(oldHelm,*admittedEmpty);
    assert(emptyFallback.value.equipment.size()==1&&emptyFallback.value.equipment[0].explicitly_empty);
    gear.state=GWL_SLOT_OCCUPIED;gear.item_id={GWL_VALUE_KNOWN,15};
    for(auto& v:gear.infusions)v={GWL_VALUE_KNOWN,0};
    for(auto& v:gear.upgrades)v={GWL_VALUE_KNOWN,0};
    auto zero=ProjectActiveEquipment<ConfigurationCatalog>({gear},"Necromancer");
    assert(zero&&zero->equipment[0].infusions_observed&&zero->equipment[0].infusions.empty()&&zero->equipment[0].upgrades_observed);
    auto zeroFields=Persistence::EquipmentFields(1,&*zero);
    assert(zeroFields.size()==4&&zeroFields[2].count==0&&zeroFields[3].count==0);
    auto admittedZero=Persistence::AdmittedEquipment(*zero,Persistence::Receipt{zeroFields});
    assert(admittedZero&&admittedZero->equipment[0].infusions_observed&&admittedZero->equipment[0].infusions.empty());
    auto zeroFallback=liveEquipment(oldHelm,*admittedZero);
    assert(zeroFallback.value.equipment[0].infusions.empty()&&zeroFallback.value.equipment[0].infusions_observed);
    // An all-template reply can be projected independently without
    // turning an inactive view into an active selection observation.
    {
        auto active=gear;active.active={GWL_VALUE_KNOWN,1};active.template_index=0;
        auto inactive=active;inactive.template_index=1;inactive.active.value=0;
        inactive.state=GWL_SLOT_EMPTY;inactive.item_id={};inactive.stat_id={};
        for(auto& v:inactive.upgrades)v={};
        for(auto& v:inactive.infusions)v={};
        auto selected=ProjectEquipmentTab<ConfigurationCatalog>({active,inactive},"Necromancer",GWL_CONFIGURATION_ALL,2);
        assert(selected&&selected->active_equipment_tab==2&&selected->equipment.size()==1&&selected->equipment[0].explicitly_empty);
        const auto fields=Persistence::EquipmentFields(2,&*selected,false);
        assert(fields.size()==1&&fields[0].kind==K::Item&&fields[0].tab==2&&!fields[0].count);
        assert(!Persistence::Receipt{fields}.Selection(K::EquipmentSelection));
        assert(!ProjectActiveEquipment<ConfigurationCatalog>({active,inactive},"Necromancer"));
        assert(!ProjectEquipmentTab<ConfigurationCatalog>({active,inactive},"Necromancer",GWL_CONFIGURATION_ALL,3));
        auto admitted=Persistence::AdmittedEquipment(*selected,Persistence::Receipt{fields});
        assert(admitted&&admitted->equipment[0].explicitly_empty);
        using AlterEgo::Live::RuntimeHost::ConfigurationEvidence;
        const auto inactiveBody=std::make_shared<const AlterEgo::Character>(*admitted);
        ConfigurationEvidence evidence;evidence.profession="Necromancer";
        EquipmentConflicts equipmentConflicts;
        EquipmentBodyConflicts contradiction;contradiction.slots[GWL_EQUIP_HELM].Compare(1,true);
        equipmentConflicts.Reconcile(2,contradiction);
        evidence.PublishEquipment(false,true,true,10,0,{},2,inactiveBody,{});
        assert(evidence.EquipmentFor(*admitted,2)==inactiveBody.get()&&!evidence.ObservedEquipmentTab(*admitted)&&evidence.equipmentSerial==10);
        ConfigurationEvidence expired;expired.profession=evidence.profession;
        expired.PublishEquipment(true,true,false,10,0,{},2,inactiveBody,equipmentConflicts);
        assert(!expired.EquipmentFor(*admitted,2)&&expired.EquipmentConflictFor(2)&&!expired.equipmentSerial);
        ConfigurationEvidence stale;stale.profession=evidence.profession;
        stale.PublishEquipment(false,false,true,10,0,{},2,inactiveBody,equipmentConflicts);
        assert(!stale.EquipmentFor(*admitted,2)&&stale.EquipmentConflictFor(2));
        ConfigurationEvidence selectedOnly;selectedOnly.profession=evidence.profession;
        selectedOnly.PublishEquipment(true,true,true,11,1,{},2,inactiveBody,{});
        assert(selectedOnly.ObservedEquipmentTab(*admitted)==1&&selectedOnly.EquipmentFor(*admitted,2)==inactiveBody.get());
        const auto hasBody=[](const AlterEgo::Character& owner,int tab){return AlterEgo::CaptureSource::HasEquipment(owner,tab);};
        assert(selectedOnly.MissingSelectedEquipmentBody(*admitted,1,hasBody));
        assert(!selectedOnly.MissingSelectedEquipmentBody(*admitted,2,hasBody));
        assert(!selectedOnly.ActiveRecognition().EquipmentFor(*admitted,2));
        auto activeApi=*admitted;activeApi.active_equipment_tab=2;
        assert(!evidence.ActiveRecognition().EquipmentFor(activeApi,2));
        assert(stale.ActiveRecognition().EquipmentConflictFor(2));
        ConfigurationEvidence activeOnly;activeOnly.profession=evidence.profession;
        auto activeBody=std::make_shared<const AlterEgo::Character>(*admittedZero);
        activeOnly.PublishEquipment(true,false,true,12,1,activeBody,2,{},{});
        assert(activeOnly.EquipmentFor(*admittedZero,1)==activeBody.get()&&!activeOnly.EquipmentFor(*admittedZero,2));
        auto different=*admitted;different.profession="Warrior";assert(!evidence.EquipmentFor(different,2));
        using AlterEgo::Live::ConfigurationDemand;
        ConfigurationDemand demand;
        GWL_Context context{};context.size=sizeof(context);context.session_generation=1;
        context.account_generation=1;context.character_generation=1;context.credential_generation=1;
        context.map_id=1;context.profession=1;context.character[0]='A';
        const auto now=ConfigurationDemand::Clock::time_point{};
        using namespace std::chrono_literals;
        assert(demand.Renew(2,context,1,now));
        const auto first=demand.generation;
        assert(!demand.Renew(2,context,1,now+1s)&&demand.Admits(2,first,context,1,now+1s));
        assert(demand.Renew(3,context,1,now+1s)&&!demand.Admits(2,first,context,1,now+1s));
        assert(demand.Renew(2,context,1,now+1s)&&!demand.Admits(2,first,context,1,now+1s));
        const auto reopened=demand.generation;
        assert(!demand.Admits(2,reopened,context,1,now+3s));
        assert(demand.Renew(2,context,1,now+3s)&&!demand.Admits(2,reopened,context,1,now+3s));
        auto changedContext=context;++changedContext.credential_generation;
        assert(!demand.Admits(2,demand.generation,changedContext,1,now+3s));
        assert(!demand.Admits(2,demand.generation,context,2,now+3s));
        // The exact frame adapter used by Compare runs even on cache hits.
        // Model the existing owner and watcher using real demand, admission,
        // evidence publication and cache keys, not a second demand policy.
        {
            using namespace AlterEgo::Live::RuntimeHost;
            auto target=*admitted;target.account_name="A";target.name="Hero";target.active_equipment_tab=1;
            AlterEgo::Live::GameplayContext::Sample sample;
            sample.address.account=target.account_name;sample.address.name=target.name;
            sample.address.credentialGeneration=1;sample.wire=context;
            std::optional<AlterEgo::Live::GameplayContext::Sample> current=sample;
            ConfigurationDemand visible;auto clock=now;uint64_t credentials=1;
            int renewals=0,reads=0;bool ready=true;
            std::shared_ptr<const AlterEgo::Character> body;
            const auto demandFrame=[&](const std::string& account,const std::string& name,int tab){
                if(!ConfigurationTargetMatches(current,account,name,ready,credentials))return;
                ++renewals;
                if(visible.Renew(tab,current->wire,1,clock))body.reset();
            };
            const auto readFrame=[&](const std::string& account,const std::string& name,uint64_t){
                ++reads;ConfigurationEvidence out;
                if(!ConfigurationTargetMatches(current,account,name,ready,credentials))return out;
                out.profession=target.profession;
                out.PublishEquipment(true,true,visible.Matches(current->wire,1,clock),11,1,activeBody,
                    visible.tab,body,{});
                return out;
            };
            const auto frame=[&](const AlterEgo::Character& ch,int tab,bool explicitTab){
                return ResolveVisibleEquipmentEvidence(ch,tab,explicitTab,1,
                    readFrame(ch.account_name,ch.name,1),demandFrame,readFrame);
            };
            auto initial=frame(target,1,false);assert(!renewals&&!initial.EquipmentFor(target,2));
            auto pending=frame(target,2,true);assert(renewals==1&&!pending.EquipmentFor(target,2));
            const auto pendingKey=pending.ComparisonKey(target,2);
            const auto issued=visible.generation;
            clock+=1s;auto cached=frame(target,2,true);
            assert(renewals==2&&cached.ComparisonKey(target,2)==pendingKey&&visible.Admits(2,issued,context,1,clock));
            // Same serial (active receipt still available), new body changes
            // both ranking and detail keys; each receives the post-demand body.
            body=inactiveBody;
            auto received=frame(target,2,true);
            assert(received.EquipmentFor(target,2)==body.get()&&received.ComparisonKey(target,2)!=pendingKey);
            assert(!received.ActiveRecognition().EquipmentFor(target,2));
            auto changed=received;changed.equipmentConflicts.Reconcile(2,contradiction);
            assert(changed.ComparisonKey(target,2)!=received.ComparisonKey(target,2));
            auto switched=frame(target,3,true);
            assert(visible.tab==3&&!visible.Admits(2,issued,context,1,clock)&&!switched.EquipmentFor(target,2));
            auto third=*inactiveBody;third.active_equipment_tab=3;
            for(auto& eq:third.equipment)eq.tab=3;
            body=std::make_shared<const AlterEgo::Character>(third);
            const auto thirdFrame=frame(target,3,true);
            assert(thirdFrame.EquipmentFor(target,3));
            const auto thirdGeneration=visible.generation;
            const auto beforeActive=renewals;
            auto activeFrame=frame(target,1,false);
            assert(renewals==beforeActive&&!activeFrame.EquipmentFor(target,3)&&activeFrame.EquipmentFor(target,1));
            clock+=2s;assert(!visible.Admits(3,thirdGeneration,context,1,clock));
            const auto expiredFrame=readFrame(target.account_name,target.name,1);
            assert(!expiredFrame.EquipmentFor(target,3));
            assert(expiredFrame.equipmentSerial==thirdFrame.equipmentSerial&&
                expiredFrame.ComparisonKey(target,3)!=thirdFrame.ComparisonKey(target,3));
            auto reopenedFrame=frame(target,3,true);
            assert(!reopenedFrame.EquipmentFor(target,3)&&!visible.Admits(3,thirdGeneration,context,1,clock));
            const auto beforeOther=renewals;
            auto other=target;other.account_name="B";assert(!frame(other,2,true).EquipmentFor(other,2));
            other=target;other.name="Other";assert(!frame(other,2,true).EquipmentFor(other,2));
            credentials=2;assert(!frame(target,2,true).EquipmentFor(target,2));
            assert(renewals==beforeOther&&reads>0);
        }
        EquipmentObservation agreement;agreement.equipmentTab.Compare(0,false);
        agreement.body.slots[GWL_EQUIP_HELM].Compare(0,false);
        agreement.body.slots[GWL_EQUIP_HELM].Compare(3,true);
        auto rejected=agreement;
        Persistence::RestrictEquipmentAgreement(rejected,Persistence::Receipt{},2,false);
        assert(rejected.body.slots[GWL_EQUIP_HELM].comparable==8&&rejected.body.slots[GWL_EQUIP_HELM].Conflict());
        Persistence::RestrictEquipmentAgreement(agreement,Persistence::Receipt{fields},2,false);
        assert(agreement.body.slots[GWL_EQUIP_HELM].comparable==9&&agreement.body.slots[GWL_EQUIP_HELM].Conflict());
        auto retrieved=oldHelm;retrieved.active_equipment_tab=1;retrieved.equipment.front().tab=2;
        EquipmentObservation inactiveDiff;
        EquipmentDifferences(retrieved,inactive,inactiveDiff,false);
        assert(!inactiveDiff.equipmentTab.Conflict()&&inactiveDiff.body.slots[GWL_EQUIP_HELM].Conflict());
    }
    // D2.2: exact template + position + field ownership. Exercise production
    // wire comparison, receipt reconciliation, publication, recognition and
    // the shared revision fence, not a parallel implementation.
    {
        using namespace AlterEgo::Live::RuntimeHost;
        using namespace AlterEgo::Live;
        using namespace std::chrono_literals;
        AlterEgo::Character target;target.profession="Necromancer";target.active_equipment_tab=1;
        target.scope_stamps[AlterEgo::CharacterScopes::Index(AlterEgo::CharacterScopes::Tabs)]=1;
        for(int tab=1;tab<=3;++tab)for(const char* slot:{"Helm","Boots"}){
            AlterEgo::EquipmentItem item;item.tab=tab;item.slot=slot;item.id=15;item.stat_id=3;
            item.upgrades={43};item.upgrades_observed=true;item.infusions={42};item.infusions_observed=true;
            target.equipment.push_back(item);
        }
        auto empty=target.equipment.front();empty.slot="Coat";empty.id=0;empty.explicitly_empty=true;
        target.equipment.push_back(empty);
        EquipmentConflicts owner;
        const auto marker=[](int tab){return Persistence::EquipmentFields(tab,nullptr).front();};
        const auto base=[](int tab,int pos,uint32_t id){return Persistence::Field{K::Item,tab,pos,0,id?1:0,{id}};};
        const auto stat=[](int tab,int pos,uint32_t id,uint32_t value){return Persistence::Field{K::Stat,tab,pos,id,1,{value}};};
        const auto wire=[](int tab,uint32_t slot,uint32_t id,bool active){
            GWL_EquipmentRow row{};row.template_index=tab-1;row.slot=slot;row.active={GWL_VALUE_KNOWN,active?1u:0u};
            if(id){row.state=GWL_SLOT_OCCUPIED;row.item_id={GWL_VALUE_KNOWN,id};}
            return row;
        };
        const auto observe=[&](int tab,bool active,const GWL_EquipmentRow& row,const Persistence::Receipt& receipt){
            EquipmentObservation diff;EquipmentDifferences(target,row,diff,active);
            AlterEgo::Character projected;projected.profession=target.profession;projected.active_equipment_tab=tab;
            auto body=Persistence::AdmittedEquipment(projected,receipt);
            Persistence::ReconcileEquipmentReceipt(owner,target,diff,receipt,tab,active,body?&*body:nullptr);
        };
        const auto publish=[&](int active,bool demand=false,int inactive=0){
            ConfigurationEvidence out;out.profession=target.profession;
            out.PublishEquipment(true,false,demand,10,active,{},inactive,{},owner);
            return out;
        };
        constexpr auto H=GWL_EQUIP_HELM,B=GWL_EQUIP_BOOTS;
        auto mask=[&](int tab,int pos){return owner.BodyMask(tab)[pos];};
        observe(2,true,wire(2,H,0,true),Persistence::Receipt{{marker(2)}});
        observe(1,false,wire(1,H,16,false),Persistence::Receipt{{base(1,H,16)}});
        assert(publish(2,true,1).EquipmentConflictFor(1,1)&&owner.selection.Conflict());
        // Lead reproduction: activation/selection-only clears selection, not item.
        observe(1,true,wire(1,H,0,true),Persistence::Receipt{{marker(1)}});
        auto activated=publish(1);
        assert(!activated.EquipmentSelectionConflict()&&activated.EquipmentConflictFor(1,1)&&mask(1,H)==2u);
        assert(!activated.EquipmentConflictFor(2,1)&&!activated.EquipmentFor(target,1));
        const auto initialKey=activated.ComparisonKey(target,1);
        // A different template changes neither the selected mask nor the key.
        auto unrelated=wire(3,B,15,false);unrelated.stat_id={GWL_VALUE_KNOWN,4};
        observe(3,false,unrelated,Persistence::Receipt{{base(3,B,15),stat(3,B,15,4)}});
        assert(mask(3,B)==4u&&publish(1).ComparisonKey(target,1)==initialKey);
        unrelated.stat_id={GWL_VALUE_KNOWN,3};
        observe(3,false,unrelated,Persistence::Receipt{{base(3,B,15),stat(3,B,15,3)}});
        // A change of another position on the same tab invalidates the key
        // even while selection, serial and aggregate conflict are unchanged.
        auto keySlot=wire(1,B,15,false);keySlot.stat_id={GWL_VALUE_KNOWN,4};
        observe(1,false,keySlot,Persistence::Receipt{{base(1,B,15),stat(1,B,15,4)}});
        assert(publish(1).EquipmentConflictFor(1,1)&&publish(1).ComparisonKey(target,1)!=initialKey);
        keySlot.stat_id={GWL_VALUE_KNOWN,3};
        observe(1,false,keySlot,Persistence::Receipt{{base(1,B,15),stat(1,B,15,3)}});
        assert(publish(1).ComparisonKey(target,1)==initialKey);
        // Active to inactive, separate tab and slot conflicts.
        auto other=wire(2,B,15,true);other.stat_id={GWL_VALUE_KNOWN,4};
        observe(2,true,other,Persistence::Receipt{{marker(2),base(2,B,15),stat(2,B,15,4)}});
        assert(mask(1,H)==2u&&mask(2,B)==4u&&!mask(2,H)&&!mask(3,H));
        auto boots=wire(1,B,15,false);boots.stat_id={GWL_VALUE_KNOWN,4};
        observe(1,false,boots,Persistence::Receipt{{base(1,B,15),stat(1,B,15,4)}});
        assert(mask(1,B)==4u&&mask(1,H)==2u&&publish(2).EquipmentConflictFor(1,1));
        observe(1,true,wire(1,H,0,true),Persistence::Receipt{{marker(1)}});
        assert(!owner.selection.Conflict()&&mask(1,H)&&mask(1,B)&&mask(2,B));
        // Resolve body independently of the selection conflict.
        observe(2,true,wire(2,H,0,true),Persistence::Receipt{{marker(2)}});
        observe(1,false,wire(1,H,15,false),Persistence::Receipt{{base(1,H,15)}});
        assert(!mask(1,H)&&mask(1,B)&&owner.selection.Conflict());
        // Dependent contradictions include duplicate multiplicity and excess.
        auto changed=wire(1,H,15,false);changed.stat_id={GWL_VALUE_KNOWN,4};
        changed.upgrades[0]={GWL_VALUE_KNOWN,43};changed.upgrades[1]={GWL_VALUE_KNOWN,43};
        changed.infusions[0]={GWL_VALUE_KNOWN,42};changed.infusions[1]={GWL_VALUE_KNOWN,42};
        const auto u=Persistence::Field{K::Upgrades,1,H,15,2,{43,43}};
        const auto i=Persistence::Field{K::Infusions,1,H,15,2,{42,42},true};
        observe(1,false,changed,Persistence::Receipt{{base(1,H,15),stat(1,H,15,4),u,i}});
        assert(mask(1,H)==28u);
        // A rejected replacement must not retire the old dependencies.
        observe(1,false,wire(1,H,16,false),Persistence::Receipt{});
        assert(mask(1,H)==30u);
        auto agrees=wire(1,H,15,false);agrees.stat_id={GWL_VALUE_KNOWN,3};
        agrees.upgrades[0]={GWL_VALUE_KNOWN,43};agrees.upgrades[1]={GWL_VALUE_KNOWN,0};
        agrees.infusions[0]={GWL_VALUE_KNOWN,42};agrees.infusions[1]={GWL_VALUE_KNOWN,0};agrees.infusions[2]={GWL_VALUE_KNOWN,0};
        observe(1,false,agrees,Persistence::Receipt{});
        observe(1,false,agrees,Persistence::Receipt{{base(2,H,15),stat(2,H,15,3)}});
        observe(1,false,agrees,Persistence::Receipt{{stat(1,H,15,3)}});
        assert(mask(1,H)==30u);
        observe(1,false,agrees,Persistence::Receipt{{base(1,H,15),stat(1,H,16,3)}});
        assert(mask(1,H)==28u);
        // Partial collections, even compatible subsets, cannot prove equality.
        observe(1,false,agrees,Persistence::Receipt{{base(1,H,15),
            Persistence::Field{K::Upgrades,1,H,15,1,{43},true},
            Persistence::Field{K::Infusions,1,H,15,1,{42},true}}});
        assert(mask(1,H)==28u);
        observe(1,false,agrees,Persistence::Receipt{{base(1,H,15),stat(1,H,15,3)}});
        assert(mask(1,H)==24u);
        observe(1,false,agrees,Persistence::Receipt{{base(1,H,15),Persistence::Field{K::Upgrades,1,H,15,1,{43}}}});
        assert(mask(1,H)==16u);
        observe(1,false,agrees,Persistence::Receipt{{base(1,H,15),Persistence::Field{K::Infusions,1,H,15,1,{42}}}});
        assert(!mask(1,H)&&mask(1,B)&&mask(2,B));
        // Independently admitted replacement retires only its own dependencies.
        observe(1,false,changed,Persistence::Receipt{{base(1,H,15),stat(1,H,15,4),u,i}});
        observe(1,false,wire(1,H,16,false),Persistence::Receipt{{base(1,H,16)}});
        assert(mask(1,H)==2u&&mask(1,B)==4u&&mask(2,B)==4u);
        auto cleared=wire(1,H,0,false);cleared.state=GWL_SLOT_EMPTY;
        observe(1,false,cleared,Persistence::Receipt{{base(1,H,0)}});
        assert(mask(1,H)==3u);
        auto coat=wire(1,GWL_EQUIP_COAT,15,false);
        observe(1,false,coat,Persistence::Receipt{{base(1,GWL_EQUIP_COAT,15)}});
        assert(mask(1,GWL_EQUIP_COAT)==3u);
        coat.state=GWL_SLOT_EMPTY;coat.item_id={};
        observe(1,false,coat,Persistence::Receipt{{base(1,GWL_EQUIP_COAT,0)}});
        assert(!mask(1,GWL_EQUIP_COAT));
        // Complete empty collections contradict known nonempty arrays; a
        // complete empty receipt can resolve agreement with empty API arrays.
        auto emptySockets=wire(3,H,15,false);
        for(auto& value:emptySockets.upgrades)value={GWL_VALUE_KNOWN,0};
        for(auto& value:emptySockets.infusions)value={GWL_VALUE_KNOWN,0};
        observe(3,false,emptySockets,Persistence::Receipt{{base(3,H,15),
            Persistence::Field{K::Upgrades,3,H,15,0,{}},Persistence::Field{K::Infusions,3,H,15,0,{}}}});
        assert(mask(3,H)==24u);
        auto oldEmpty=target;
        for(auto& item:oldEmpty.equipment)if(item.tab==3&&item.slot=="Helm"){item.upgrades.clear();item.infusions.clear();}
        EquipmentObservation emptyDiff;EquipmentDifferences(oldEmpty,emptySockets,emptyDiff,false);
        assert((emptyDiff.body.slots[H].comparable&24u)==24u&&!emptyDiff.body.slots[H].Conflict());
        EquipmentConflicts emptyOwner;
        auto nonempty=wire(3,H,15,false);
        nonempty.upgrades[0]={GWL_VALUE_KNOWN,43};nonempty.infusions[0]={GWL_VALUE_KNOWN,42};
        EquipmentObservation nonemptyDiff;EquipmentDifferences(oldEmpty,nonempty,nonemptyDiff,false);
        Persistence::ReconcileEquipmentReceipt(emptyOwner,oldEmpty,nonemptyDiff,Persistence::Receipt{},3,false,nullptr);
        assert(emptyOwner.BodyMask(3)[H]==24u);
        AlterEgo::Character emptyProjected;emptyProjected.profession=target.profession;emptyProjected.active_equipment_tab=3;
        const Persistence::Receipt empties{{base(3,H,15),Persistence::Field{K::Upgrades,3,H,15,0,{}},
            Persistence::Field{K::Infusions,3,H,15,0,{}}}};
        const auto emptyAdmitted=Persistence::AdmittedEquipment(emptyProjected,empties);
        Persistence::ReconcileEquipmentReceipt(emptyOwner,oldEmpty,emptyDiff,Persistence::Receipt{},3,false,nullptr);
        assert(emptyOwner.BodyMask(3)[H]==24u);
        Persistence::ReconcileEquipmentReceipt(emptyOwner,oldEmpty,emptyDiff,empties,3,false,&*emptyAdmitted);
        assert(!emptyOwner.BodyConflict(3));
        // The legacy shared relic is comparable only for its retrieved
        // active template, never for another semantic template.
        auto relic=target.equipment.front();relic.slot="Relic";relic.tab=0;target.equipment.push_back(relic);
        EquipmentObservation shared,unshared;
        EquipmentDifferences(target,wire(1,GWL_EQUIP_RELIC,16,true),shared,true);
        EquipmentDifferences(target,wire(2,GWL_EQUIP_RELIC,16,true),unshared,true);
        assert(shared.body.slots[GWL_EQUIP_RELIC].Conflict()&&!unshared.body.slots[GWL_EQUIP_RELIC].Conflict());
        // Close/expire/reopen the actual demand without losing protection.
        GWL_Context ctx{};ctx.size=sizeof(ctx);ctx.session_generation=1;ctx.account_generation=1;
        ctx.character_generation=1;ctx.credential_generation=1;ctx.map_id=1;ctx.profession=1;ctx.character[0]='A';
        ConfigurationDemand demand;const auto now=ConfigurationDemand::Clock::time_point{};
        assert(demand.Renew(1,ctx,1,now));const auto generation=demand.generation;
        assert(publish(2,demand.Matches(ctx,1,now),1).EquipmentConflictFor(1,1));
        assert(!demand.Matches(ctx,1,now+3s)&&publish(2,false).EquipmentConflictFor(1,1));
        assert(demand.Renew(2,ctx,1,now+3s)&&!demand.Admits(1,generation,ctx,1,now+3s));
        assert(demand.Renew(1,ctx,1,now+3s)&&publish(2,true,1).EquipmentConflictFor(1,1));
        assert(demand.Cancel()&&publish(2).EquipmentConflictFor(1,1));
        // No inactive body is promoted into active recognition.
        auto positive=std::make_shared<const AlterEgo::Character>(target);
        ConfigurationEvidence visible;visible.profession=target.profession;
        visible.PublishEquipment(false,true,true,10,0,{},1,positive,owner);
        assert(visible.EquipmentFor(target,1)&&!visible.ActiveRecognition().EquipmentFor(target,1));
        AlterEgo::BuildComparison partialCoverage;partialCoverage.SetCoverage(true,true);
        visible.ApplyEquipmentCoverage(target,1,partialCoverage);
        assert(partialCoverage.PartialLiveEquipment()&&!partialCoverage.EquipmentCovered());
        AlterEgo::BuildComparison result;result.SetCoverage(true,true);
        result.Add("Exact item IDs","Helm","15","15","15","15");
        visible.ActiveRecognition().ApplyEquipmentCoverage(target,1,result);
        assert(!result.EquipmentCovered()&&!AlterEgo::Recognize(result).Full());
        assert(publish(1).ComparisonKey(target,1)!=initialKey);
        // Same production publication fence as D3.1.
        GameplayContext::Sample sample;sample.address.account="A";sample.address.name="Hero";
        sample.address.credentialGeneration=1;sample.wire=ctx;
        std::optional<GameplayContext::Sample> current=sample;
        const auto qualified=[&](const std::string& account,const std::string& name,uint64_t credentials,uint64_t management){
            return ConfigurationContextMatches(current,account,name,true,credentials,ctx,management,1)
                ?publish(1):ConfigurationEvidence{};
        };
        assert(qualified("A","Hero",1,1).EquipmentConflictFor(1,1));
        assert(!qualified("B","Hero",1,1).EquipmentConflictFor(1,1));
        assert(!qualified("A","Other",1,1).EquipmentConflictFor(1,1));
        assert(!qualified("A","Hero",2,1).EquipmentConflictFor(1,1));
        assert(!qualified("A","Hero",1,2).EquipmentConflictFor(1,1));
        ++current->wire.character_generation;
        assert(!qualified("A","Hero",1,1).EquipmentConflictFor(1,1));
        owner={};assert(!publish(1).EquipmentConflictFor(1,1));
    }
    {
        // Exercise the same cadence, freshness and projection/recognition
        // helpers as the host, with every simulated render frame accounted for.
        namespace R=AlterEgo::RefreshEngine;
        using namespace std::chrono;
        using S=R::LiveReadScope;
        using AlterEgo::Live::RuntimeHost::ConfigurationEvidence;
        AlterEgo::Character ch;ch.profession="Engineer";ch.active_build_tab=ch.active_equipment_tab=1;
        auto gear=std::make_shared<const AlterEgo::Character>(ch);
        AlterEgo::BuildTemplate b;b.profession=ch.profession;b.tab=1;b.is_active=true;
        auto build=std::make_shared<const AlterEgo::BuildTemplate>(b);
        R::ActiveConfigurationCadence cadence;
        const auto t=steady_clock::time_point{}+seconds(100);
        auto received=t+milliseconds(80);
        uint64_t serial=1;
        assert(cadence.Claim(true,true,false,t).build);
        const auto evidence=[&](steady_clock::time_point now,bool enabled=true,bool suspended=false){
            ConfigurationEvidence result;result.profession=ch.profession;
            if(!enabled)return result;
            result.PublishBuild(!suspended&&R::LiveObservationFresh(S::ActiveBuild,received,now),false,false,
                serial,0,1,build,0,{},{});
            result.PublishEquipment(!suspended&&R::LiveObservationFresh(S::ActiveEquipment,received,now),false,false,
                serial,1,gear,0,{},{});
            return result;
        };
        const auto compare=[&](const ConfigurationEvidence& e){
            AlterEgo::BuildComparison result;result.SetCoverage(true,true);
            result.Add("Exact item IDs","Helm","15","15","15","15");
            e.ApplyBuildCoverage(ch,1,result);e.ApplyEquipmentCoverage(ch,1,result);
            return AlterEgo::SummarizeHealth(result);
        };
        const auto baseline=compare(evidence(received).ActiveRecognition());
        assert(baseline.evidence.partialLiveBuild&&baseline.evidence.partialLiveEquipment);
        auto next=t+milliseconds(5800);auto completion=next+milliseconds(80);
        for(auto now=received;now<t+seconds(30);now+=milliseconds(10)){
            if(now==next){const auto due=cadence.Claim(true,true,false,now);assert(due.build&&due.equipment);}
            if(now==completion){received=now;++serial;next+=milliseconds(5800);completion=next+milliseconds(80);}
            const auto e=evidence(now).ActiveRecognition();
            assert(e.BuildFor(ch,1)&&e.EquipmentFor(ch,1));
            const auto h=compare(e);
            assert(h.evidence.partialLiveBuild&&h.evidence.partialLiveEquipment);
            assert(h.evidence.Rank()==baseline.evidence.Rank()&&h.warnings==baseline.warnings&&h.details==baseline.details);
        }
        // Current Live bodies remain selected while retrieved metadata and
        // unrelated publications change. Use the production receipt publisher,
        // compatibility classifier, and comparison source selector together.
        auto api=ch;
        api.account_name="A";api.name="Hero";
        api.api_build_revision=api.api_equipment_revision=1;
        api.scope_stamps[AlterEgo::CharacterScopes::Index(AlterEgo::CharacterScopes::Builds)]=100;
        api.scope_stamps[AlterEgo::CharacterScopes::Index(AlterEgo::CharacterScopes::Tabs)]=100;
        api.build_tabs={b};api.build_tabs[0].name="Original";
        api.equipment_tab_names[1]="Original";
        const auto retained=evidence(received);
        auto changed=api;
        changed.age=100; // unrelated roster publication
        auto compatible=AlterEgo::Live::Configuration::CompatibleRetrievedConfiguration(&api,changed,{});
        assert(compatible.build&&compatible.equipment);
        changed.build_tabs[0].name="Renamed";
        changed.api_build_revision=changed.api_equipment_revision=2;
        compatible=AlterEgo::Live::Configuration::CompatibleRetrievedConfiguration(&api,changed,{});
        assert(compatible.build&&compatible.equipment);
        changed.equipment_tab_names[1]="Renamed";
        compatible=AlterEgo::Live::Configuration::CompatibleRetrievedConfiguration(&api,changed,{});
        assert(compatible.build&&!compatible.equipment);
        changed.build_tabs[0].terrestrial_skills.heal=99;
        changed.scope_stamps[AlterEgo::CharacterScopes::Index(AlterEgo::CharacterScopes::Builds)]=0;
        compatible=AlterEgo::Live::Configuration::CompatibleRetrievedConfiguration(&api,changed,{});
        assert(!compatible.build&&!compatible.equipment);
        // Even incompatible retrieved inputs affect only derived comparison.
        const auto republished=evidence(received);
        assert(republished.BuildFor(changed,1)==retained.BuildFor(api,1)&&
               republished.EquipmentFor(changed,1)==retained.EquipmentFor(api,1)&&
               republished.buildSerial==retained.buildSerial&&republished.equipmentSerial==retained.equipmentSerial);
        assert(AlterEgo::ConfigurationComparison::Build(changed,*republished.BuildFor(changed,1),false).value.terrestrial_skills.heal==0);
        assert(AlterEgo::ConfigurationComparison::Equipment(changed,republished.EquipmentFor(changed,1),1,false).has_value());
        // Neither a late worker nor an acquisition failure extends age.
        const auto expiry=received+seconds(10);
        assert(!evidence(expiry).BuildFor(ch,1)&&!evidence(expiry).EquipmentFor(ch,1));
        assert(!evidence(received,false).BuildFor(ch,1)&&!evidence(received,false).EquipmentFor(ch,1));
        assert(!evidence(received,true,true).BuildFor(ch,1)&&!evidence(received,true,true).EquipmentFor(ch,1));
        // A failed replacement clears positive bodies/markers; retaining the
        // previous receipt's time cannot turn missing fields into evidence.
        ConfigurationEvidence failed;failed.profession=ch.profession;
        failed.PublishBuild(true,false,false,serial+1,0,0,{},0,{},{});
        failed.PublishEquipment(true,false,false,serial+1,0,{},0,{},{});
        assert(!failed.BuildFor(ch,1)&&!failed.EquipmentFor(ch,1)&&!failed.buildSerial&&!failed.equipmentSerial);
    }
    // Active template selection must follow semantic tab identity, including
    // sparse/reordered cached tabs, but never redirect explicit selections.
    using namespace AlterEgo::ComparisonSelection;
    AlterEgo::Character selected;
    selected.build_tabs.resize(2);selected.build_tabs[0].tab=4;selected.build_tabs[1].tab=2;
    assert(BuildIndex(selected,-1,0,2)==1);
    assert(BuildIndex(selected,0,1,2)==0);
    assert(BuildIndex(selected,-1,0,3)==-1);
    assert(BuildIndex(selected,-1,0,0)==0);
    selected.build_tabs[0].tab=2;assert(BuildIndex(selected,-1,0,2)==-1);
    selected.profession="Example";
    AlterEgo::BuildTemplate current;current.tab=3;current.profession="Example";current.is_active=true;
    assert(BuildSource(selected,1,3,&current)==&selected.build_tabs[1]);
    assert(BuildSource(selected,-1,3,&current)==&current);
    assert(!BuildSource(selected,-1,2,&current));
    current.profession="Warrior";assert(!BuildSource(selected,-1,3,&current));
    current.profession="Example";current.is_active=false;assert(!BuildSource(selected,-1,3,&current));
    assert(EquipmentTab(0,1,4)==4&&EquipmentTab(1,1,4)==1&&EquipmentTab(0,2,0)==2);
    selected.build_tabs[0].tab=4;selected.build_tabs[0].is_active=true;
    assert(CC::DetailBuildIndex(selected,-1,2)==1);
    assert(CC::DetailBuildIndex(selected,0,2)==0);
    assert(CC::DetailBuildIndex(selected,-1,3)==-1);
    assert(CC::DetailBuildIndex(selected,-1,0)==0);
    // Retrieved capture and recognition resolve the same sparse active tab.
    selected.build_tabs[0].is_active=false;
    selected.active_build_tab=2;
    assert(RetrievedBuildIndex(selected)==1);
    assert(CC::DetailBuildIndex(selected,-1,0)==1);
    assert(BuildIndex(selected,0,RetrievedBuildIndex(selected),0)==0);
    assert(BuildIndex(selected,99,RetrievedBuildIndex(selected),0)==1);
    assert(CC::DetailBuildIndex(selected,-1,4)==0);
    selected.active_build_tab=9;
    assert(RetrievedBuildIndex(selected)==0);
    selected.build_tabs.clear();
    assert(RetrievedBuildIndex(selected)==-1);
    assert(BuildIndex(selected,0,RetrievedBuildIndex(selected),0)==-1);
    assert(CC::DetailEquipmentTab(0,1,4,4)==4&&CC::DetailEquipmentTab(2,1,4,4)==2);
    assert(CC::DetailEquipmentTab(8,1,4,4)==4);
}
}

int case_composable_loadouts(int, char**) {
    CheckConfiguration();
    {
        namespace P=AlterEgo::PetOwnership::LiveEvidence;
        const auto known=[](uint32_t v){return GWL_U32{GWL_VALUE_KNOWN,v};};
        GWL_PetRow owned{GWL_PET_ROSTER,0,known(11),known(1)};
        GWL_PetRow unknown{GWL_PET_ROSTER,1,known(12),{}};
        GWL_PetRow negative{GWL_PET_ROSTER,2,known(13),known(0)};
        GWL_PetRow equipped{GWL_PET_EQUIPPED,0,known(14),known(1)};
        GWL_PetRow absentCatalog{GWL_PET_ROSTER,3,known(15),known(1)};
        assert((P::Qualified({owned,unknown,negative,equipped,absentCatalog})==std::set<uint32_t>{11,15}));
        assert(P::Qualified({owned,owned}).empty());
        auto duplicate=owned;duplicate.position=4;
        assert(P::Qualified({owned,duplicate}).empty());
        auto contradictory=equipped;contradictory.pet_id=known(11);contradictory.unlocked=known(0);
        assert(P::Qualified({owned,contradictory}).empty());
        auto malformed=unknown;malformed.unlocked={GWL_VALUE_UNKNOWN,1};
        assert(P::Qualified({owned,malformed}).empty());
        assert(P::Qualified({unknown,negative,equipped}).empty());
        const auto roster=P::QualifiedRoster({owned,unknown,negative,equipped,absentCatalog});
        assert(roster.size()==3&&roster.at(11)&&!roster.at(13)&&roster.at(15)&&!roster.count(12));
        namespace PO=AlterEgo::PetOwnership;
        PO::Evidence historical{true,PO::Manual::Owned};
        historical.live=false;
        assert(historical.State()==PO::Status::NotOwned&&!PO::Matches(PO::Filter::Confirmed,historical,false,false));
        assert(historical.observed&&historical.manual==PO::Manual::Owned);
        historical.live.reset();assert(historical.State()==PO::Status::Owned);
        GWL_Context c{};c.size=sizeof(c);c.map_id=1;c.profession=4;
        c.session_generation=c.account_generation=c.character_generation=c.credential_generation=1;
        std::memcpy(c.character,"Hero",4);
        P::Cadence cadence;
        const auto t=std::chrono::steady_clock::time_point{}+std::chrono::seconds(1);
        assert(cadence.Claim(c,false,t));
        assert(!cadence.Due(c,false,t+std::chrono::seconds(29)));
        assert(cadence.Due(c,false,t+std::chrono::seconds(30)));
        ++c.character_generation;
        assert(cadence.Due(c,false,t+std::chrono::seconds(1)));
    }
    std::string error;
    {
        using AlterEgo::InfusionMode;
        const Json totals={{"infusion_summary_present",true},{"infusion_ar_total",150}};
        const Json water={{"gear",{{"HelmAquatic",{{"infusion_attributes",Json::array({"Power"})}}}}}};
        assert(InfusionPayloadMode(totals)==InfusionMode::Totals);
        assert(InfusionPayloadMode(water)==InfusionMode::Slots);
        auto mixed=totals;mixed["gear"]=water.at("gear");
        assert(InfusionPayloadMode(mixed)==InfusionMode::Conflict);
        Document before;
        before.components["infusions"].push_back({"i","Totals",totals});
        before.components["aquatic"].push_back({"a","Aquatic",Json::object()});
        Loadout l;l.id="L";l.metadata={{"id","L"},{"name","Test"}};l.refs={{"infusions","i"},{"aquatic","a"}};
        before.loadouts.push_back(l);
        before.equipment_sets.push_back({"set","Test Set",{{"infusions","i"},{"aquatic","a"}}});
        auto after=before;
        after.components["aquatic"][0].data=water;
        assert(!ValidateNoNewInfusionConflicts(before,after,error));
        assert(ValidateNoNewInfusionConflicts(after,after,error)); // legacy unchanged
        assert(ValidateNoNewInfusionConflicts(after,before,error)); // resolution allowed
        auto onlySet=before;onlySet.loadouts.clear();
        auto mixedSet=after;mixedSet.loadouts.clear();
        assert(!ValidateNoNewInfusionConflicts(onlySet,mixedSet,error));
    }
    error.clear();
    // Content-derived names are independent of the originating loadout.
    const Json sampleArmor = {{"gear", {{"Helm", {{"stat_name","Berserker"}}},
                                        {"Coat", {{"stat_name","Berserker"}}}}}};
    const Json sampleSigils = {{"gear", {{"WeaponA1", {{"sigil","Superior Sigil of Force"},
                                                       {"sigil2","Superior Sigil of Accuracy"}}}}}};
    const Json sampleRunes = {{"gear", {{"Helm", {{"rune","Superior Rune of the Scholar"}}},
                                        {"Coat", {{"rune","Superior Rune of the Scholar"}}}}}};
    assert(SuggestComponentName("armor", sampleArmor) == "Berserker Armor");
    assert(SuggestComponentName("sigils", sampleSigils) == "Accuracy / Force");
    assert(SuggestComponentName("runes", sampleRunes) == "Scholar x2");
    {
        using AlterEgo::InfusionSummary;
        const ComponentNameLookup names{ComponentNameLookup::Text{},[](uint32_t id)->std::optional<InfusionSummary>{
            if(id<1||id>3)return std::nullopt;
            struct Item { Json details; std::string name,description; };
            Item item;
            const int ar=id==1?10:id==2?9:11;
            item.details["infix_upgrade"]["attributes"]=Json::array({
                Json{{"attribute",id==2?"Precision":"Power"},{"modifier",5}}});
            item.details["infix_upgrade"]["buff"]["description"]="+"+std::to_string(ar)+" Agony Resistance";
            return AlterEgo::SummarizeInfusionItem(item);
        }};
        Json slots;
        slots["gear"]["Helm"]["infusion_ids"]=Json::array({1,1});
        slots["gear"]["WeaponA1"]["infusion_ids"]=Json::array({1,3});
        slots["gear"]["WeaponB1"]["infusion_ids"]=Json::array({2,2});
        slots["gear"]["HelmAquatic"]["infusion_ids"]=Json::array({3,3});
        assert(SuggestComponentName("infusions",slots,names)=="38 AR / Power +10");
        auto single=slots;single["gear"].erase("WeaponB1");
        assert(SuggestComponentName("infusions",single,names)=="41 AR / Power +20");
        const Json aggregate={{"infusion_summary_present",true},{"infusion_ar_total",38},{"infusion_stat_totals",{{"Power",10}}}};
        assert(SuggestComponentName("infusions",aggregate,names)=="38 AR / Power +10");
        auto unknown=slots;unknown["gear"]["Helm"]["infusion_ids"][0]=999;
        bool pending=false;
        assert(SuggestComponentName("infusions",unknown,names,&pending)=="Infusions (metadata pending)"&&pending);
        auto flexible=slots;flexible["gear"]["Helm"]["infusion_attributes"]=Json::array({"Power",""});
        assert(SuggestComponentName("infusions",flexible,names,&pending)=="Infusions (requirements)"&&!pending);
        Document old;
        old.components["infusions"].push_back({"manual","Keep this name",slots,NameOrigin::Manual});
        old.components["infusions"].push_back({"auto","Long automatic item list",slots,NameOrigin::Automatic});
        old.components["infusions"].push_back({"unknown","Keep until metadata arrives",unknown,NameOrigin::Automatic});
        assert(RepairAutomaticInfusionNames(old,names));
        assert(old.components["infusions"][0].name=="Keep this name");
        assert(old.components["infusions"][1].name=="38 AR / Power +10");
        assert(old.components["infusions"][2].name=="Keep until metadata arrives");
        assert(!RepairAutomaticInfusionNames(old,names));
        auto zero=slots;zero["gear"]["WeaponB1"]["infusion_ids"]=Json::array({0,0});
        zero["gear"]["WeaponB1"]["infusion_snapshot"]=true;
        assert(SuggestComponentName("infusions",zero,names)=="20 AR / Power +10");
        auto conflict=slots;conflict["infusion_summary_present"]=true;
        assert(SuggestComponentName("infusions",conflict,names)=="Infusions (mixed requirements)");
        old.components["infusions"].push_back({"legacy","Legacy name",slots,NameOrigin::Unknown});
        assert(!RepairAutomaticInfusionNames(old,names)&&old.components["infusions"].back().name=="Legacy name");
    }
    Document named;
    named.components["armor"].push_back({"armor:one", "Berserker", sampleArmor});
    assert(UniqueComponentName(named, "armor", "Berserker") == "Berserker (2)");
    assert(UniqueComponentName(named, "trinkets", "Berserker") == "Berserker");
    assert(!ComponentNameAvailable(named, "armor", " berserker "));
    assert(ComponentNameAvailable(named, "armor", "BERSERKER", "armor:one"));
    const auto lookup = [](const std::string& category, uint32_t id) -> std::string {
        return category == "spec" && id == 1 ? "Spite" :
               category == "skill" && id == 2 ? "Chilled to the Bone!" : "";
    };
    assert(SuggestComponentName("base_build", Json{{"profession","Necromancer"},
        {"specializations",Json::array({Json{{"id",1}}})}}, lookup) == "[Necromancer] Spite");
    {
        const auto names=[](const std::string& category,uint32_t id)->std::string{
            if(category=="spec_class")return id==34?"Necromancer:elite":id==60?"Engineer:elite":"Necromancer:core";
            if(category!="spec")return {};
            if(id==1)return "Spite";
            if(id==2)return "Soul Reaping";
            if(id==34)return "Reaper";
            if(id==60)return "Other elite";
            return "Curses";
        };
        auto base=[](uint32_t a,uint32_t b,uint32_t c){
            return Json{{"profession","Necromancer"},{"specializations",Json::array({Json{{"id",a}},Json{{"id",b}},Json{{"id",c}}})}};
        };
        assert(SuggestComponentName("base_build",base(1,2,34),names)=="[Reaper] Spite, Soul Reaping");
        assert(SuggestComponentName("base_build",base(1,2,3),names)=="[Necromancer] Spite, Soul Reaping, Curses");
        bool pending=false;
        assert(SuggestComponentName("base_build",base(34,2,1),names,&pending).find("[Necromancer]")==0&&pending);
        assert(SuggestComponentName("base_build",base(1,2,60),names,&pending).find("[Necromancer]")==0&&pending);
        Document collision;collision.components["base_build"].push_back({"one","[Reaper] Spite, Soul Reaping",base(1,2,34)});
        assert(UniqueComponentName(collision,"base_build",SuggestComponentName("base_build",base(1,2,34),names))=="[Reaper] Spite, Soul Reaping (2)");
    }
    assert(SuggestComponentName("skills", Json{{"skills",{{"elite",2}}}}, lookup) ==
        "Chilled to the Bone!");
    const Json unresolved={{"skills",{{"heal",999},{"elite",2}}}};
    assert(SuggestComponentName("skills",unresolved,lookup)=="Chilled to the Bone! (metadata pending)");
    assert(SuggestComponentName("skills",unresolved,[](const std::string&,uint32_t id){return id==999?std::string("Heal"):std::string("Elite");})=="Heal / Elite");
    {
        const Json weapons={{"gear",{{"main",{{"stat_name","Berserker"},{"weapon_type","Sword"}}},
            {"off",{{"stat_name","Berserker"},{"weapon_type","Focus"}}}}}};
        assert(SuggestComponentName("weapons",weapons)=="Berserker Focus / Sword");
        assert(SuggestComponentName("aquatic",weapons)=="Berserker Focus / Sword");
        auto mixed=weapons;mixed["gear"]["off"]["stat_name"]="Viper";
        assert(SuggestComponentName("weapons",mixed)=="Berserker Sword / Viper Focus");
        const auto names=[](const std::string&,uint32_t id){return std::vector<std::string>{
            "","Heal","Utility One","Utility Two","Utility Three","Elite","Water Heal"}.at(id);};
        const Json bar={{"heal",1},{"utilities",Json::array({2,3,4})},{"elite",5}};
        Json data={{"skills",bar},{"aquatic_skills",bar}};
        assert(SuggestComponentName("skills",data,names)=="Utility One / Utility Two / Elite +2");
        data["aquatic_skills"]["heal"]=6;
        assert(SuggestComponentName("skills",data,names)=="Utility One / Utility Two / Elite +2 | Aquatic: Water Heal +4");
        Document before;
        before.components["weapons"].push_back({"manual","Custom",weapons,NameOrigin::Manual});
        before.components["weapons"].push_back({"auto","Old automatic label",weapons,NameOrigin::Automatic});
        auto after=before;
        RefreshEditedAutomaticNames(before,after,{});
        assert(after.components.at("weapons")[1].name=="Old automatic label"); // no migration
        for(auto& component:after.components.at("weapons"))component.data=mixed;
        RefreshEditedAutomaticNames(before,after,{});
        assert(after.components.at("weapons")[0].name=="Custom");
        assert(after.components.at("weapons")[1].name=="Berserker Sword / Viper Focus");
        assert(after.components.at("weapons")[1].id=="auto");
        assert(UniqueComponentName(after,"weapons","Berserker Sword / Viper Focus")=="Berserker Sword / Viper Focus (2)");
    }
    Json bar={{"heal",1},{"elite",2},{"utilities",{3,4,5}}};
    Json skillData={{"skills",bar},{"aquatic_skills",bar}};
    const auto originalSkillData=skillData;
    std::array<int,3> util={3,4,5};
    do{auto reordered=skillData;reordered["skills"]["utilities"]=util;
        assert(ReuseKey("skills",reordered)==ReuseKey("skills",skillData));
        assert(Semantics::SameUtilities(reordered["skills"],bar));
    }while(std::next_permutation(util.begin(),util.end()));
    auto diff=skillData;diff["skills"]["heal"]=2;assert(ReuseKey("skills",diff)!=ReuseKey("skills",skillData));
    diff=skillData;diff["aquatic_skills"]["elite"]=3;assert(ReuseKey("skills",diff)!=ReuseKey("skills",skillData));
    diff=skillData;diff["skills"]["utilities"]={3,4,4};assert(ReuseKey("skills",diff)!=ReuseKey("skills",skillData));
    assert(skillData==originalSkillData);
    assert(ExactReusableComponent(named, "armor", sampleArmor)->id == "armor:one");
    assert(!ExactReusableComponent(named, "armor", Json::object()));
    const Json sigilsA = {{"gear",{{"WeaponA1",{{"sigil_id",100},{"sigil2_id",101}}}}}};
    const Json sigilsB = {{"gear",{{"WeaponA1",{{"sigil_id",101}}},
                                  {"WeaponA2",{{"sigil_id",100}}}}}};
    const Json sigilsOtherSet = {{"gear",{{"WeaponB1",{{"sigil_id",100},{"sigil2_id",101}}}}}};
    assert(Semantics::SimilarRequirements("sigils", sigilsA, sigilsB));
    assert(Semantics::WeaponSet("WeaponAquaticA")==Semantics::WeaponSet("AquaticA"));
    assert(Semantics::WeaponSet("WeaponAquaticA")!=Semantics::WeaponSet("WeaponAquaticB"));
    assert(Semantics::ComparisonComponent("Aquatic","Breather rune")=="aquatic");
    assert(!Semantics::SimilarRequirements("sigils", sigilsA, sigilsOtherSet));
    assert(!Semantics::SimilarRequirements("sigils", sigilsA, sigilsA));
    const Json sigilsReversed = {{"gear",{{"WeaponA1",{{"sigil_id",101},{"sigil2_id",100}}}}}};
    assert(ReuseKey("sigils", sigilsA) == ReuseKey("sigils", sigilsReversed));
    assert(ReuseKey("sigils", sigilsA) != ReuseKey("sigils", sigilsB));
    const Json infusionOrderA = {{"gear",{{"Ring1",{{"infusion_ids",Json::array({44,45})}}}}}};
    const Json infusionOrderB = {{"gear",{{"Ring1",{{"infusion_ids",Json::array({45,44})},
                                              {"infusion_attributes",Json::array({"",""})}}}}}};
    assert(ReuseKey("infusions", infusionOrderA) == ReuseKey("infusions", infusionOrderB));
    Document document;
    assert(SplitLegacy(kExample, document, error));
    assert(document.loadouts.size() == 2);
    assert(document.components.size() == 9);
    for (const auto& kind : Kinds()) {
        if(IsOptionalKind(kind)) {
            assert(!document.components.count(kind));
            for(const auto& l:document.loadouts)assert(!l.refs.count(kind));
        } else assert(document.components.at(kind).size()==2);
    }
    // Bulk removal must leave the whole document unchanged on any invalid target.
    {
        auto candidate=document;
        auto a=candidate.components.at("armor").front();a.id="bulk-unused-armor";a.name="Bulk unused armor";
        auto b=candidate.components.at("weapons").front();b.id="bulk-unused-weapon";b.name="Bulk unused weapon";
        candidate.components.at("armor").push_back(a);
        candidate.components.at("weapons").push_back(b);
        const auto used=candidate.loadouts.front().refs.at("armor");
        assert(!RemoveUnreferenced(candidate,{{"armor",a.id},{"armor",used}},error));
        assert(Find(candidate,"armor",a.id)&&Find(candidate,"armor",used));
        assert(!RemoveUnreferenced(candidate,{{"armor",a.id},{"weapons","missing"}},error));
        assert(Find(candidate,"armor",a.id)&&Find(candidate,"weapons",b.id));
        assert(!RemoveUnreferenced(candidate,{{"armor",a.id},{"armor",a.id}},error));
        candidate.equipment_sets.push_back({"bulk-set","Bulk set",{{"weapons",b.id}}});
        assert(!RemoveUnreferenced(candidate,{{"armor",a.id},{"weapons",b.id}},error));
        assert(Find(candidate,"armor",a.id)&&Find(candidate,"weapons",b.id));
        candidate.equipment_sets.clear();
        assert(RemoveUnreferenced(candidate,{{"armor",a.id},{"weapons",b.id}},error));
        assert(!Find(candidate,"armor",a.id)&&!Find(candidate,"weapons",b.id));
        assert(Find(candidate,"armor",used));
    }
    // Exact independent companion choices, including unused Base Builds,
    // shared owners and wrong-profession legacy fields.
    {
        Json legacy=kExample;
        legacy["builds"][0]["profession"]="Ranger";
        legacy["builds"][0]["pets"]={1,2,3,4};
        legacy["builds"][1]["profession"]="Revenant";
        legacy["builds"][1]["legend_codes"]={1,2,0,3};
        Document companions;
        assert(SplitLegacy(legacy,companions,error));
        assert(companions.loadouts[0].refs.count("pets")&&!companions.loadouts[0].refs.count("legends"));
        assert(companions.loadouts[1].refs.count("legends")&&!companions.loadouts[1].refs.count("pets")&&!companions.loadouts[1].refs.count("skills"));
        assert(!IsEquipmentKind("pets")&&!IsEquipmentKind("legends"));
        // Standalone and composed interchange must preserve partial slots,
        // explicit empty arrays and unknown extensions independently of identity.
        for(const auto& kind:{std::string("pets"),std::string("legends")}){
            const auto field=CompanionField(kind);
            const auto owner=kind=="pets"?std::string("one"):std::string("two");
            const auto other=kind=="pets"?std::string("two"):std::string("one");
            auto graph=companions;
            auto* source=FindLoadout(graph,owner);
            assert(source);
            auto* part=Find(graph,kind,source->refs.at(kind));
            assert(part);
            part->data["future_companion"]={{"source","fixture"},{"ordered",Json::array({3,0,1})}};
            part->data[field]=Json::array({3,0,1});
            const auto exact=part->data;
            const auto packet=ExportComponent(kind,*part);
            Component imported;std::string parsedKind;
            assert(ImportComponent(packet,parsedKind,imported,error));
            assert(parsedKind==kind&&imported.id.empty()&&imported.data==exact);
            auto invalid=packet;invalid["data"][field]=Json::array({-1});
            assert(!ImportComponent(invalid,parsedKind,imported,error));

            Json loadoutPacket;
            assert(ExportPortableLoadout(graph,owner,loadoutPacket,error));
            Document destination;
            assert(ImportPortableLoadout(destination,loadoutPacket,"roundtrip",error));
            const auto* restored=FindLoadout(destination,"roundtrip");
            assert(restored&&Find(destination,kind,restored->refs.at(kind))->data==exact);
            const auto before=ToJson(destination);
            auto incompatible=loadoutPacket;
            incompatible["components"]["base_build"]["data"]["profession"]=
                ProfessionOf(graph,*FindLoadout(graph,other));
            assert(!ImportPortableLoadout(destination,incompatible,"wrong-profession",error));
            assert(ToJson(destination)==before);
            auto setPacket=loadoutPacket;
            setPacket["equipment_set_name"]="Invalid companion set";
            setPacket["equipment_set_kinds"]=Json::array({kind});
            assert(!ImportPortableLoadout(destination,setPacket,"wrong-set",error));
            assert(ToJson(destination)==before);

            auto absent=loadoutPacket;absent["components"].erase(kind);
            if(kind=="legends"){
                assert(!ImportPortableLoadout(destination,absent,"omitted",error));
            }else{
                assert(ImportPortableLoadout(destination,absent,"omitted",error));
                assert(!FindLoadout(destination,"omitted")->refs.count(kind));
            }
            auto explicitEmpty=loadoutPacket;
            explicitEmpty["components"][kind]["data"][field]=Json::array();
            assert(ImportPortableLoadout(destination,explicitEmpty,"empty",error));
            const auto* emptyOwner=FindLoadout(destination,"empty");
            assert(emptyOwner&&emptyOwner->refs.count(kind));
            assert(Find(destination,kind,emptyOwner->refs.at(kind))->data.at(field)==Json::array());
            Document reimported;
            assert(FromJson(ToJson(destination),reimported,error));
            assert(ToJson(reimported)==ToJson(destination));
        }
        assert(!Assign(companions,"two","pets",companions.loadouts[0].refs.at("pets"),error));
        Json flat;assert(ToLegacy(companions,flat,error)&&flat["builds"]==legacy["builds"]);
        // Current graphs reject old companion ownership, rather than converting it.
        auto old=companions;
        auto& owner=old.loadouts[0];
        auto* base=Find(old,"base_build",owner.refs.at("base_build"));
        base->data["pets"]=Find(old,"pets",owner.refs.at("pets"))->data.at("pets");
        owner.refs.erase("pets");
        assert(!ValidateCurrentCompanionOwnership(old,error));
        Document rejected;
        assert(!FromJson(ToJson(old),rejected,error));
        // Shared and unused identities survive current-format round trips.
        auto current=companions;
        auto unused=*Find(current,"base_build","base_build:one");unused.id="unused";unused.name="Unused Base";
        current.components["base_build"].push_back(unused);
        auto shared=current.loadouts[0];shared.id="shared";shared.metadata["id"]="shared";current.loadouts.push_back(shared);
        Document reopened;assert(FromJson(ToJson(current),reopened,error));
        assert(ToJson(current)==ToJson(reopened));
        assert(reopened.loadouts[0].refs.at("pets")==reopened.loadouts.back().refs.at("pets"));
        assert(Find(reopened,"base_build","unused"));
        assert(Semantics::ComparisonComponent("Ranger pets","Terrestrial 1")=="pets");
        assert(Semantics::ComparisonComponent("Revenant legends","Aquatic 2")=="legends");
        for(const auto* group:{"Revenant stances","Terrestrial first stance","Terrestrial second stance",
                               "Aquatic first stance","Aquatic second stance"}){
            assert(AlterEgo::IsStanceComparisonGroup(group));
            assert(Semantics::ComparisonComponent(group,"Utilities","Revenant")=="legends");
        }
    }
    // The new graph has a single Stances owner for both environments and
    // preserves exact native evidence across flat and portable boundaries.
    {
        Json legacy=kExample;
        legacy["builds"][1]["profession"]="Revenant";
        legacy["builds"][1]["legend_codes"]={8,2,3,4};
        legacy["builds"][1]["specializations"]=Json::array({Json{{"id",1}},Json{{"id",2}},Json{{"id",34}}});
        legacy["builds"][1]["inactive_rev_skills"]={1,2,3,0,0,0};
        legacy["builds"][1]["rev_inactive_context"]=Json::array({Json::array({8,2,34}),Json::array({3,4,34})});
        Document source;
        assert(SplitLegacy(legacy,source,error));
        const auto& owner=source.loadouts[1];
        assert(!owner.refs.count("skills")&&owner.refs.count("legends"));
        const auto* stance=Find(source,"legends",owner.refs.at("legends"));
        assert(stance&&stance->data.at("skills")==legacy["builds"][1].at("skills"));
        assert(stance->data.at("inactive_rev_skills")==legacy["builds"][1].at("inactive_rev_skills"));
        assert(stance->data.at("rev_inactive_context")==legacy["builds"][1].at("rev_inactive_context"));
        assert(!stance->data.contains("profession")&&!stance->data.contains("skills_elite_id"));
        Json flat;assert(ToLegacy(source,flat,error)&&flat==legacy);
        auto invalid=source;invalid.loadouts[1].refs["skills"]=source.loadouts[0].refs.at("skills");
        assert(!Validate(invalid,error));
        invalid=source;invalid.loadouts[1].refs.erase("legends");assert(!Validate(invalid,error));
        invalid=source;invalid.components["skills"].push_back({"orphan-rev","Orphan Rev",Json{{"profession","Revenant"}}});
        assert(!Validate(invalid,error));
        Json packet;assert(ExportPortableLoadout(source,owner.id,packet,error));
        Document restored;assert(ImportPortableLoadout(restored,packet,"roundtrip",error));
        assert(Find(restored,"legends",restored.loadouts.front().refs.at("legends"))->data==stance->data);
        assert(Semantics::ComparisonComponent("Terrestrial skills","Heal","Revenant")=="legends");
        assert(Semantics::ComparisonComponent("Aquatic skills","Heal","Ranger")=="skills");
    }
    Json reconstructed;
    assert(ToLegacy(document, reconstructed, error));
    assert(reconstructed["builds"] == kExample["builds"]);
    Document reloaded;
    assert(FromJson(ToJson(document), reloaded, error));
    assert(ToLegacy(reloaded, reconstructed, error));
    assert(reconstructed["builds"] == kExample["builds"]);
    assert(document.loadouts[0].metadata["future_extension"]["hello"] == "world");
    assert(Find(document,"weapons","weapons:one")->data["gear"].contains("WeaponA1"));
    assert(Find(document,"armor","armor:one")->data["gear"].contains("Helm"));
    assert(Find(document,"trinkets","trinkets:one")->data["gear"].contains("FutureSlot"));
    assert(Find(document,"runes","runes:one")->data["gear"]["Helm"]["rune_id"] == 300);
    assert(Find(document,"sigils","sigils:one")->data["gear"]["WeaponA1"]["sigil_id"] == 100);
    assert(Find(document,"infusions","infusions:one")->data["gear"]["Helm"]["infusion_ids"][0] == 888);
    assert(Find(document,"relic","relic:one")->data["relic_id"] == 400);
    assert(Find(document,"base_build","base_build:one")->data["weapons"] == Json::array({7,8}));
    assert(Find(document,"skills","skills:one")->data["skills"]["utilities"] == Json::array({1,2,3}));

    // Fashion is an optional reference, not copied equipment or overwritten
    // by a legacy Save call.
    assert(LinkFashion(document, "one", "look-123", error));
    assert(document.loadouts[0].fashion_id == "look-123");

    // Components can be assigned across Loadouts.
    assert(Assign(document,"two","relic","relic:one",error));
    assert(Find(document, "relic", document.loadouts[1].refs["relic"])->data["relic_id"] == 400);
    assert(CopyForLoadout(document,"two","relic","relic:two-private","Separate relic",error));
    assert(UpdateShared(document,"relic","relic:two-private",
                        Json{{"relic_id",401},{"relic_name","Other Relic"}},error));
    assert(Find(document,"relic","relic:one")->data["relic_id"] == 400);
    assert(Find(document,"relic","relic:two-private")->data["relic_id"] == 401);

    // Copy & Edit must be atomic: an invalid or canceled editor must never
    // alter the Loadout or add orphan private components.
    Document draftCopy = document;
    const Json beforeDraftCopy = ToJson(draftCopy);
    const Json preparedData = Find(draftCopy,"relic","relic:one")->data;
    assert(!CopyEditedForLoadout(draftCopy,"two","relic","relic:one",
                                 "Private", preparedData, error));
    assert(ToJson(draftCopy) == beforeDraftCopy);
    Json newPrivateData = preparedData;
    newPrivateData["relic_id"] = 401;
    assert(CopyEditedForLoadout(draftCopy, "one", "relic", "new:private",
                                "Private Relic", newPrivateData, error));
    assert(Find(draftCopy,"relic","new:private")->data["relic_id"] == 401);
    assert(Find(draftCopy,"relic","relic:one")->data["relic_id"] == 400);
    assert(FindLoadout(draftCopy,"one")->refs.at("relic") == "new:private");
    const Json afterPrivateCopy = ToJson(draftCopy);
    // A stale modal cannot silently clone a different component after the
    // Loadout was reassigned. No orphan or reference change on failure.
    assert(!CopyEditedForLoadout(draftCopy, "one", "relic", "stale:copy",
                                 "Stale", newPrivateData, error, "relic:one"));
    assert(ToJson(draftCopy) == afterPrivateCopy);
    assert(CopyEditedForLoadout(draftCopy, "one", "relic", "valid:copy",
                                "Current", newPrivateData, error, "new:private"));
    assert(FindLoadout(draftCopy, "one")->refs.at("relic") == "valid:copy");
    assert(!CopyEditedForLoadout(draftCopy, "one", "relic", "new:private",
                                 "Duplicate ID", newPrivateData, error));
    assert(FindLoadout(draftCopy,"one")->refs.at("relic") == "valid:copy");

    // Utility positions may be swapped without a semantic mismatch.
    assert(Semantics::SameUtilities(
         Json{{"heal",1},{"elite",3},{"utilities",Json::array({7,8,9})}},
         Json{{"heal",1},{"elite",3},{"utilities",Json::array({9,7,8})}}));
    assert(!Semantics::SameUtilities(
         Json{{"heal",1},{"elite",3},{"utilities",Json::array({7,8,9})}},
         Json{{"heal",2},{"elite",3},{"utilities",Json::array({9,7,8})}}));

    // Infusion locations do not affect aggregate matching.
    auto infA = Find(document,"infusions","infusions:one")->data;
    auto infB = infA;
    infB["gear"]["Helm"]["infusion_ids"] = Json::array({999});
    infB["gear"]["Ring1"]["infusion_ids"] = Json::array({888});
    assert(Semantics::Compare(Semantics::Infusions(infA),
                              Semantics::Infusions(infB)) == Semantics::Verdict::Match);

    // Incomplete armor rune snapshots and name-only IDs remain unverified,
    // even when both incomplete inputs happen to agree.
    Json partialRunes = {{"gear", {{"Helm", {{"rune_id", 300}}}}}};
    assert(Semantics::Compare(Semantics::Runes(partialRunes),
                              Semantics::Runes(partialRunes)) ==
           Semantics::Verdict::Unverified);
    Json fullRunes = {{"gear", Json::object()}};
    for (const char* slot : {"Helm", "Shoulders", "Coat",
                             "Gloves", "Leggings", "Boots"})
        fullRunes["gear"][slot]["rune_id"] = 300;
    assert(Semantics::Compare(Semantics::Runes(fullRunes),
                              Semantics::Runes(fullRunes)) ==
           Semantics::Verdict::Match);
    fullRunes["gear"]["Boots"].erase("rune_id");
    fullRunes["gear"]["Boots"]["rune"] = "Superior Rune";
    assert(Semantics::Compare(Semantics::Runes(fullRunes),
                              Semantics::Runes(fullRunes)) ==
           Semantics::Verdict::Unverified);

    auto sigA = Find(document,"sigils","sigils:one")->data;
    auto sigB = sigA;
    sigB["gear"]["WeaponA1"]["sigil_id"] = 101;
    sigB["gear"]["WeaponA2"]["sigil_id"] = 100;
    assert(Semantics::Compare(Semantics::Sigils(sigA),
                              Semantics::Sigils(sigB)) == Semantics::Verdict::Match);
    sigB["gear"]["WeaponB1"]["sigil_id"] = 101;
    assert(Semantics::Compare(Semantics::Sigils(sigA),
                              Semantics::Sigils(sigB)) == Semantics::Verdict::Mismatch);

    Json unknownSigil = {{"gear", {{"WeaponA1", {{"sigil", "Unresolved sigil"}}}}}};
    assert(Semantics::Compare(Semantics::Sigils(unknownSigil),
                              Semantics::Sigils(unknownSigil)) ==
           Semantics::Verdict::Unverified);

    // Every Compare row is routed to the exact owning v3 component, not
    // the former combined Armor/Trinkets bucket. Relic's *physical* slot is
    // a trinket while its effect/name is the independent Relic component.
    using Semantics::ComparisonComponent;
    assert(ComparisonComponent("Specializations", "Line 1") == "base_build");
    assert(ComparisonComponent("Aquatic skills", "Utilities") == "skills");
    assert(ComparisonComponent("Equipment stats", "WeaponA1") == "weapons");
    assert(ComparisonComponent("Equipment", "Helm") == "armor");
    assert(ComparisonComponent("Equipment stats", "Ring1") == "trinkets");
    assert(ComparisonComponent("Exact item IDs", "Relic") == "relic");
    assert(ComparisonComponent("Relic", "Effect / item name") == "relic");
    assert(ComparisonComponent("Runes", "Types / counts") == "runes");
    assert(ComparisonComponent("Sigils", "By weapon set") == "sigils");
    assert(ComparisonComponent("Infusions", "Types / counts") == "infusions");
    assert(ComparisonComponent("Infusion totals", "Agony Resistance") == "infusions");
    assert(ComparisonComponent("Future group", "unknown").empty());

    // A native editor changes only selected fields; unknown fields are
    // preserved by UpdateShared and by the backwards-compatible projection.
    Json withExtension = Find(document, "armor", "armor:one")->data;
    withExtension["gear"]["Helm"]["future_stat"] = {{"source","third-party"}};
    withExtension["gear"]["Helm"]["stat_name"] = "Berserker";
    assert(UpdateShared(document, "armor", "armor:one", withExtension, error));
    assert(ToLegacy(document, reconstructed, error));
    assert(reconstructed["builds"][0]["gear"]["Helm"]["future_stat"]["source"] ==
           "third-party");
    assert(reconstructed["builds"][0]["gear"]["Helm"]["stat_name"] == "Berserker");

    // Renaming and changing a shared component is one transaction.
    // Failure must not change either its name or its payload.
    Document nameEdit = document;
    const Json originalSnapshot = ToJson(nameEdit);
    const auto* prior = Find(nameEdit,"runes","runes:one");
    assert(prior);
    assert(!UpdateSharedNamed(nameEdit, "runes", "runes:one",
                              "", prior->data, error));
    assert(ToJson(nameEdit) == originalSnapshot);
    Json changedRune = prior->data;
    changedRune["rune_name"] = "Updated Rune";
    assert(UpdateSharedNamed(nameEdit, "runes", "runes:one",
                             "Reusable Rune", changedRune, error));
    const auto* updatedRune = Find(nameEdit,"runes","runes:one");
    assert(updatedRune && updatedRune->name == "Reusable Rune");
    assert(updatedRune->data["rune_name"] == "Updated Rune");
    assert(document.loadouts[0].refs.at("runes") == "runes:one");

    // Assignment must enforce the profession rules even if the UI is bypassed.
    Document assignSafety = document;
    const Json assignBefore = ToJson(assignSafety);
    assert(!Assign(assignSafety, "two", "base_build", "base_build:one", error));
    assert(!Assign(assignSafety, "two", "skills", "skills:one", error));
    assert(ToJson(assignSafety) == assignBefore);
    Json incompatibleBase = Find(document, "base_build", "base_build:one")->data;
    incompatibleBase["profession"] = "Necromancer";
    assert(!UpdateSharedNamed(assignSafety, "base_build", "base_build:one",
                              "Wrong class", incompatibleBase, error));
    assert(!UpdateShared(assignSafety, "base_build", "base_build:one",
                         incompatibleBase, error));
    assert(ToJson(assignSafety) == assignBefore);

    // Never overwrite a shared skill component with another profession's
    // captured skills, even when a future UI bypasses the dropdown filter.
    Document professionSafety = document;
    // Simulate an already-invalid cross-profession graph created by a
    // historical editor to test that capture repair cannot overwrite it.
    FindLoadout(professionSafety, "two")->refs["skills"] = "skills:one";
    assert(!CaptureProfessionCompatible(professionSafety,
        "skills", "skills:one", "Engineer", error));
    assert(CaptureProfessionCompatible(professionSafety,
        "skills", "skills:one", "Necromancer", error) == false);
    assert(!CaptureProfessionCompatible(document,
        "base_build", "base_build:one", "Necromancer", error));
    assert(CaptureProfessionCompatible(document,
        "base_build", "base_build:one", "Engineer", error));
    assert(CaptureProfessionCompatible(document,
        "armor", "armor:one", "Necromancer", error));

    // Save Active replacement drops stale known gear/upgrade fields while
    // retaining foreign extension metadata and preserving other components.
    Json previousCapture = {
        {"gear", {{"Helm", {{"rune_id", 111},
                            {"custom_mod", {{"label", "keep"}}}}}}},
        {"extension", {{"source", "imported"}}}
    };
    Json newCapture = {{"gear", {{"Helm", {{"rune_id", 222}}}}}};
    const Json overlay = ReplaceCapturedFieldsPreservingExtensions(
        previousCapture, newCapture);
    assert(overlay["gear"]["Helm"]["rune_id"] == 222);
    assert(overlay["gear"]["Helm"]["custom_mod"]["label"] == "keep");
    assert(overlay["extension"]["source"] == "imported");
    Json cleared = ReplaceCapturedFieldsPreservingExtensions(
        previousCapture, Json::object());
    assert(cleared["gear"]["Helm"].contains("custom_mod"));
    assert(!cleared["gear"]["Helm"].contains("rune_id"));
    assert(cleared["extension"]["source"] == "imported");

    // Portable component packages have no stable ID. Importing them never
    // overwrites an existing shared component or changes existing references.
    const Component* reference = Find(document, "armor", "armor:one");
    assert(reference);
    Json exported = ExportComponent("armor", *reference);
    assert(exported["format"] == kComponentFormat);
    assert(!exported.contains("id"));
    std::string importedKind;
    Component portable;
    assert(ImportComponent(exported, importedKind, portable, error));
    assert(importedKind == "armor");
    assert(portable.id.empty());
    assert(portable.data == reference->data);
    assert(portable.data["gear"]["Helm"]["future_stat"]["source"] == "third-party");
    Json wrong = exported;
    wrong["kind"] = "weapons";
    assert(!ImportComponent(wrong, importedKind, portable, error));
    wrong = exported;
    wrong["version"] = kComponentVersion + 1;
    assert(!ImportComponent(wrong, importedKind, portable, error));
    wrong = exported;
    wrong["data"]["gear"]["Helm"]["sigil_id"] = 123;
    assert(!ImportComponent(wrong, importedKind, portable, error));
    wrong = exported;
    wrong["data"]["skills"] = Json::object();
    assert(!ImportComponent(wrong, importedKind, portable, error));
    assert(Find(document, "armor", "armor:one")->data == reference->data);
    // Malformed *known* fields are rejected before they can crash native
    // editors. Foreign extension fields are still round-tripped unchanged.
    Json invalidType = exported;
    invalidType["data"]["gear"]["Helm"]["stat_id"] = "broken";
    assert(!ImportComponent(invalidType, importedKind, portable, error));
    invalidType = exported;
    invalidType["data"]["gear"]["Helm"]["infusion_snapshot"] = "yes";
    assert(!ImportComponent(invalidType, importedKind, portable, error));
    invalidType = ExportComponent("base_build",
        *Find(document,"base_build","base_build:one"));
    invalidType["data"]["profession"] = 42;
    assert(!ImportComponent(invalidType, importedKind, portable, error));
    invalidType = ExportComponent("skills",
        *Find(document,"skills","skills:one"));
    invalidType["data"]["skills"]["heal"] = -5;
    assert(!ImportComponent(invalidType, importedKind, portable, error));
    Json extension = exported;
    extension["data"]["future_extension"] = Json{{"strange", Json::array({true,"any",13})}};
    assert(ImportComponent(extension, importedKind, portable, error));
    auto hiddenName=extension;hiddenName["name"]=std::string("valid")+char(0)+"hidden";
    assert(!ImportComponent(hiddenName, importedKind, portable, error));
    assert(portable.data["future_extension"]["strange"].size() == 3);


    // Corruption and broken references fail without damaging caller state.
    Json bad = ToJson(document);
    bad["version"] = 999;
    Document untouched = document;
    assert(!FromJson(bad,untouched,error));
    assert(ToJson(untouched) == ToJson(document));
    bad = ToJson(document);
    bad["loadouts"][0]["refs"]["relic"] = "nonexistent";
    assert(!FromJson(bad,untouched,error));
    assert(ToJson(untouched) == ToJson(document));

    // A Loadout can travel with all of its independent components; import
    // creates fresh IDs and retains precise equipment/upgrade placement.
    const AlterEgo::CharacterIdentity::Provenance source{"A","Hero",{"2020-01-02T03:04:05Z","Necromancer","Asura"}};
    auto portableDoc=document;
    auto* sourceLoadout=FindLoadout(portableDoc,"one");
    assert(sourceLoadout&&sourceLoadout->metadata.at("source_character")=="Hero");
    sourceLoadout->metadata["source_identity"]=AlterEgo::CharacterIdentity::EncodeProvenance(source);
    Json identityPacket;
    assert(ExportPortableLoadout(portableDoc,"one",identityPacket,error));
    assert(!identityPacket["metadata"]["source_identity"].contains("local_id"));
    assert(ImportPortableLoadout(portableDoc,identityPacket,"identity-copy",error));
    assert(FindLoadout(portableDoc,"identity-copy")->metadata.at("source_identity")==AlterEgo::CharacterIdentity::EncodeProvenance(source));
    const auto beforeBadIdentity=ToJson(portableDoc);
    identityPacket["metadata"]["source_identity"]["created"]="not a date";
    assert(!ImportPortableLoadout(portableDoc,identityPacket,"bad-identity",error));
    assert(ToJson(portableDoc)==beforeBadIdentity);
    Json portablePacket;
    assert(ExportPortableLoadout(document, "one", portablePacket, error));
    assert(portablePacket["format"] == kPortableLoadoutFormat);
    assert(portablePacket["components"]["armor"]["data"]["gear"]["Helm"]
           ["future_stat"]["source"] == "third-party");
    assert(!portablePacket["components"]["weapons"].contains("id"));
    const Json beforePortable = ToJson(document);
    auto oldWaterPacket=portablePacket;
    oldWaterPacket["components"]["armor"]["data"]["gear"]["HelmAquatic"]={{"stat_id",1130}};
    assert(!ImportPortableLoadout(document,oldWaterPacket,"old-water",error));
    assert(!FindLoadout(document,"old-water"));
    assert(ImportPortableLoadout(document, portablePacket, "imported-one", error));
    assert(document.loadouts.size() == 3);
    auto* importedLoadout = FindLoadout(document, "imported-one");
    assert(importedLoadout);
    assert(importedLoadout->refs.at("weapons") ==
           FindLoadout(document,"one")->refs.at("weapons"));
    assert(importedLoadout->refs.at("runes") ==
           FindLoadout(document,"one")->refs.at("runes"));
    assert(Find(document, "armor", importedLoadout->refs.at("armor"))->data ==
           Find(document, "armor", FindLoadout(document,"one")->refs.at("armor"))->data);
    assert(ToLegacy(document,reconstructed,error));
    assert(reconstructed["builds"].size() == 3);
    assert(reconstructed["builds"][2]["gear"]["Helm"]["future_stat"]["source"]
           == "third-party");
    Json malformedPacket = portablePacket;
    malformedPacket["components"]["armor"]["data"]["gear"]["Helm"]["sigil_id"] = 789;
    const Json afterPortable = ToJson(document);
    assert(!ImportPortableLoadout(document, malformedPacket, "bad-import", error));
    assert(ToJson(document) == afterPortable);
    assert(!ImportPortableLoadout(document, portablePacket, "imported-one", error));
    assert(ToJson(document) == afterPortable);
    assert(beforePortable["loadouts"].size() == 2);
    // Explicit duplication keeps the source graph and opaque metadata intact.
    {
        auto graph=document;
        auto* source=FindLoadout(graph,"one");assert(source);
        source->metadata["future_field"]={{"value",42}};
        source->fashion_id="fashion:example";
        const auto original=*source;
        assert(DuplicateLoadout(graph,"one","duplicate-one","One - Copy",1234,error));
        auto* duplicate=FindLoadout(graph,"duplicate-one");assert(duplicate);
        assert(duplicate->refs==original.refs&&duplicate->equipment_set_id==original.equipment_set_id);
        assert(duplicate->fashion_id==original.fashion_id&&duplicate->metadata.at("future_field")==original.metadata.at("future_field"));
        assert(duplicate->metadata.at("id")=="duplicate-one"&&duplicate->metadata.at("created")==1234);
        assert(FindLoadout(graph,"one")->metadata==original.metadata);
        const auto beforeRename=duplicate->metadata;
        assert(RenameLoadout(graph,"duplicate-one","Renamed",error));
        auto expected=beforeRename;expected["name"]="Renamed";assert(duplicate->metadata==expected);
        assert(!DuplicateLoadout(graph,"one","duplicate-one","Conflict",0,error));
        assert(!RenameLoadout(graph,"duplicate-one","   ",error));
        assert(FashionUsers(graph,"fashion:example").size()==2);
    }
    // Do not alter downstream persistence fixture, which tests the original
    // two-Loadout upstream library.
    document = untouched;

    // Explicitly observed empty upgrade slots are evidence, unlike omitted slots.
    {
        using namespace AlterEgo::Composable::Semantics;
        const Json empty={{"gear",Json::object()}};
        const std::set<std::string> armor={"Helm","Shoulders","Coat","Gloves","Leggings","Boots"};
        assert(!Runes(empty).known&&Runes(empty,armor).known);
        assert(!Sigils(empty).known&&Sigils(empty,true).known);
        assert(Compare(Runes(empty,armor),Runes(empty))==Verdict::Unverified);
    }
    // Native migration/backup/restart tests live in persistence.native_migration.
    // Character intent belongs to account + character, never observed tabs.
    {
        using namespace AlterEgo::CharacterLoadout;
        Preferences p;Key a{"account-a","Hero"},b{"account-b","Hero"};
        assert(p.Set(a,{Mode::Explicit,"stable-id"}));assert(p.Set(b,{Mode::None,{}}));
        Preferences restored;assert(restored.Decode(p.Encode()));
        assert(restored.Get(a).id=="stable-id"&&restored.Get(b).mode==Mode::None);
        assert(Resolve(restored.Get(a),[](const auto&){return false;}).mode==Mode::Automatic);
        assert(restored.Get(a).mode==Mode::Explicit);
        assert(!restored.Set({"","Hero"},{Mode::None,{}}));
        assert(!restored.Decode(nlohmann::json::array({{{"account","bad"}}})));
        assert(restored.Get(a).id=="stable-id");
        assert(restored.Set(a,{}));assert(restored.Get(a).mode==Mode::Automatic);
    }
    return 0;
}
