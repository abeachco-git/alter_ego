#pragma once
#include "CharacterBuildTypes.h"
#include "BuildCompareCore.h"
#include "EquipmentChoiceCore.h"
#include "InfusionTotalsCore.h"
#include "LiveConfiguration.h"
#include <iterator>

namespace AlterEgo::ConfigurationComparison {
// Preserve a manual retrieved vector index. Automatic selection uses the
// exact semantic active marker, never a fabricated retrieved index.
inline int DetailBuildIndex(const Character& ch,int manual,int observed){
    return ComparisonSelection::BuildIndex(ch,manual,ComparisonSelection::RetrievedBuildIndex(ch),observed);
}
inline int DetailEquipmentTab(int manual,int retrieved,int observed,int maxTab){
    const int active=observed>0?observed:retrieved;
    return manual>0&&manual<=maxTab?manual:active>0&&active<=maxTab?active:1;
}
// The selected Live build owns every supported field, including explicit
// empty selections. Only whole unsupported capabilities may use retrieved
// data: aquatic skill bars, template companion choices and weapon
// proficiency, plus the contextual Revenant stance/skill group. These are
// the currently documented provider projection limits, not zero tests on
// supported skills/traits. Public catalog enrichment is independent.
struct BuildFallback {
    BuildTemplate value;
    bool aquatic=false,pets=false,legends=false,weapons=false;
    bool Any()const{return aquatic||pets||legends||weapons;}
    bool IsApi(const ComparisonRow& row)const{
        if(row.group=="Aquatic skills")return aquatic;
        if(row.group=="Ranger pets")return pets;
        if(row.group=="Revenant stances")return legends;
        if(row.group=="Terrestrial first stance")return legends;
        if(row.group=="Aquatic first stance")return legends&&aquatic;
        return row.group=="Build"&&row.field=="Weapon proficiency IDs"&&weapons;
    }
};
inline bool KnownSkillBar(const SkillBar& b){
    return b.heal||b.elite||b.utilities[0]||b.utilities[1]||b.utilities[2]||b.empty_slots;
}
inline BuildFallback Build(const Character& owner,const BuildTemplate& current,bool selectionConflict,uint32_t protection=0){
    BuildFallback out;out.value=current;
    if(selectionConflict||owner.scope_stamps[CharacterScopes::Index(CharacterScopes::Builds)]<=0||
       current.tab<=0||current.profession!=owner.profession)return out;
    const BuildTemplate* api=nullptr;
    for(const auto& b:owner.build_tabs)if(b.tab==current.tab){
        if(api)return out;
        api=&b;
    }
    if(!api||api->profession!=current.profession)return out;
    // Unsupported dependent groups still require compatible template
    // context. Never copy an old specialization, trait or supported skill
    // to manufacture that compatibility.
    for(int i=0;i<3;++i){
        const auto& dst=current.specializations[i];const auto& src=api->specializations[i];
        const unsigned base=1+4*i;
        if(((protection>>base)&15u)||(dst.spec_id&&dst.spec_id!=src.spec_id)||
           (dst.explicitly_empty&&src.spec_id)||(!dst.spec_id&&!dst.explicitly_empty&&dst.empty_traits))return out;
        if(dst.spec_id&&dst.spec_id==src.spec_id)for(unsigned j=0;j<3;++j){
            const auto bit=1u<<j;
            const bool dstKnown=dst.traits[j]>0||(dst.traits[j]==0&&(dst.empty_traits&bit));
            const bool srcKnown=src.traits[j]>0||(src.traits[j]==0&&(src.empty_traits&bit));
            if(dstKnown&&srcKnown&&dst.traits[j]!=src.traits[j])return out;
        }
    }
    if(current.profession=="Revenant"){
        // Contextual stance palettes are not implemented by the current
        // Live build projector. Borrow the unsupported whole group only.
        if(!(protection>>13)&&!out.value.legends_known&&api->legends_known&&
           !KnownSkillBar(out.value.terrestrial_skills)){
            out.value.terrestrial_skills=api->terrestrial_skills;
            out.value.legends=api->legends;out.value.legends_known=true;
            out.value.legends_empty_slots=api->legends_empty_slots;out.legends=true;
        }
    }else if(current.profession=="Ranger"&&!out.value.pets_known&&api->pets_known){
        out.value.pets=api->pets;out.value.pets_known=true;out.pets=true;
    }
    if(!KnownSkillBar(out.value.aquatic_skills)&&KnownSkillBar(api->aquatic_skills)&&
       (current.profession!="Revenant"||out.legends)){
        out.value.aquatic_skills=api->aquatic_skills;out.aquatic=true;
    }
    if(!out.value.weapons_known&&out.value.weapons.empty()&&(api->weapons_known||!api->weapons.empty())){
        out.value.weapons=api->weapons;out.value.weapons_known=api->weapons_known;out.weapons=true;
    }
    return out;
}

// One authoritative equipment body per selected template. An admitted
// Live body is not supplemented with older item identities, stats, skins,
// upgrades or infusions. Explicit empty positions remain empty, while
// truly unreported positions stay unreported. No Live body means the
// caller uses the retrieved body, except an unmatched selection marker.
struct EquipmentProjection {
    Character value;
    bool missingBody=false;
};
inline std::optional<EquipmentProjection> Equipment(const Character& owner,const Character* current,int tab,bool missingSelected){
    if(current)return EquipmentProjection{*current,false};
    if(!missingSelected)return {};
    EquipmentProjection out;out.missingBody=true;
    out.value.profession=owner.profession;out.value.active_equipment_tab=tab;
    return out;
}
}
