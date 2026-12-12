#pragma once
#include "CharacterBuildTypes.h"
#include "BuildCompareCore.h"

namespace AlterEgo::ConfigurationComparison {
// A comparison-only overlay; neither durable source is changed. Unknown
// Live fields may use an exact retrieved tab, but never use an API body
// across an ambiguous tab or contradictory current configuration.
struct BuildFallback {
    BuildTemplate value;
    uint8_t lines=0;
    bool heal=false,utilities=false,elite=false,aquatic=false,pets=false,legends=false,weapons=false;
    bool Any()const{return lines||heal||utilities||elite||aquatic||pets||legends||weapons;}
    bool IsApi(const ComparisonRow& row)const{
        if(row.group=="Specializations"||row.group=="Traits"){
            for(unsigned i=0;i<3;++i)if(lines&(1u<<i)){
                const auto label="Line "+std::to_string(i+1);
                if(row.field==label||row.field.rfind(label+" ",0)==0)return true;
            }
        }
        if(row.group=="Terrestrial skills")return row.field=="Heal"?heal:row.field=="Utilities"?utilities:row.field=="Elite"&&elite;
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
inline bool KnownUtilities(const SkillBar& b){
    return b.utilities[0]||b.utilities[1]||b.utilities[2]||(b.empty_slots&14u);
}
inline BuildFallback Build(const Character& owner,const BuildTemplate& current,bool contradicted){
    BuildFallback out;out.value=current;
    if(contradicted||!owner.scope_stamps[CharacterScopes::Index(CharacterScopes::Builds)]||
       current.tab<=0||current.profession!=owner.profession)return out;
    const BuildTemplate* api=nullptr;
    for(const auto& b:owner.build_tabs)if(b.tab==current.tab){
        if(api)return out;
        api=&b;
    }
    if(!api||api->profession!=current.profession)return out;
    // A known different specialization invalidates borrowing dependent
    // skills or companions even if a coarse conflict signal was absent.
    for(int i=0;i<3;++i){
        const auto& a=current.specializations[i];const auto& b=api->specializations[i];
        if((a.spec_id&&a.spec_id!=b.spec_id)||(a.explicitly_empty&&b.spec_id))return out;
        if(a.spec_id&&a.spec_id==b.spec_id)
            for(int j=0;j<3;++j)if(a.traits[j]>0&&b.traits[j]>0&&a.traits[j]!=b.traits[j])return out;
    }
    for(int i=0;i<3;++i){
        auto& dst=out.value.specializations[i];const auto& src=api->specializations[i];
        if(!dst.spec_id&&!dst.explicitly_empty&&(src.spec_id||src.explicitly_empty)){
            dst=src;out.lines|=static_cast<uint8_t>(1u<<i);
        }
    }
    auto& dst=out.value.terrestrial_skills;const auto& src=api->terrestrial_skills;
    if(current.profession=="Revenant"){
        // Never mix stance palettes or identities from two sources.
        if(!out.value.legends_known&&api->legends_known&&!KnownSkillBar(dst)){
            dst=src;out.value.legends=api->legends;out.value.legends_known=true;
            out.value.legends_empty_slots=api->legends_empty_slots;out.legends=true;
        }
    }else{
        if(!dst.heal&&!(dst.empty_slots&1u)&&(src.heal||(src.empty_slots&1u))){
            dst.heal=src.heal;dst.empty_slots|=src.empty_slots&1u;out.heal=true;
        }
        // All three utility choices are a semantic set. A partial positive
        // set cannot be completed by copying an older slot position.
        if(!KnownUtilities(dst)&&KnownUtilities(src)){
            std::copy(std::begin(src.utilities),std::end(src.utilities),std::begin(dst.utilities));
            dst.empty_slots|=src.empty_slots&14u;out.utilities=true;
        }
        if(!dst.elite&&!(dst.empty_slots&16u)&&(src.elite||(src.empty_slots&16u))){
            dst.elite=src.elite;dst.empty_slots|=src.empty_slots&16u;out.elite=true;
        }
        if(current.profession=="Ranger"&&!out.value.pets_known&&api->pets_known){
            out.value.pets=api->pets;out.value.pets_known=true;out.pets=true;
        }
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
}
