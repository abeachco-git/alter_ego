#pragma once
#include "../include/gw2live_validation.hpp"
#include "BuildCompareCore.h"
#include "CharacterBuildTypes.h"
#include "RefreshPolicy.h"

namespace AlterEgo::Live::Configuration {
// Only positive contradictions invalidate recognition. A partial agreement
// cannot prove a full match or advance API freshness.
inline bool Positive(GWL_U32 id){return id.state==GWL_VALUE_KNOWN&&id.value!=0;}
template<class Catalog>
uint32_t ResolveLine(const GWL_BuildRow& row,unsigned line,const std::string& profession){
    if(line>=3||profession.empty())return 0;
    for(auto id:row.traits[line])if(!Positive(id))return 0;
    uint32_t resolved=0;
    for(auto id:Catalog::GetProfessionSpecIds(profession)){
        const auto spec=Catalog::GetSpecInfo(id);
        if(!spec||spec->verified_at<=0||spec->id!=id||spec->profession!=profession||
           spec->major_traits.size()!=9||(spec->elite&&line!=2))continue;
        bool valid=true;
        for(unsigned tier=0;tier<3;++tier){
            const auto first=spec->major_traits.begin()+3*tier;
            if(std::find(first,first+3,row.traits[line][tier].value)==first+3)valid=false;
        }
        if(!valid)continue;
        if(resolved&&resolved!=id)return 0;
        resolved=id;
    }
    const auto declared=row.specializations[line];
    return Positive(declared)&&declared.value!=resolved?0:resolved;
}
template<class Catalog>
bool BuildChanged(const Character& ch,const GWL_BuildRow& row){
    const int tab=static_cast<int>(row.index)+1;
    if(ch.active_build_tab>0&&ch.active_build_tab!=tab)return true;
    for(const auto& build:ch.build_tabs)if(build.tab==tab){
        for(unsigned line=0;line<3;++line){
            const auto id=ResolveLine<Catalog>(row,line,ch.profession);
            if(!id)continue;
            const auto& old=build.specializations[line];
            if(old.spec_id&&old.spec_id!=id)return true;
            for(unsigned i=0;i<3;++i)
                if(old.traits[i]>0&&static_cast<uint32_t>(old.traits[i])!=row.traits[line][i].value)return true;
        }
        const auto& bar=build.terrestrial_skills;
        const uint32_t skills[]={bar.heal,bar.utilities[0],bar.utilities[1],bar.utilities[2],bar.elite};
        for(unsigned i=0;i<5;++i){
            const auto id=row.skills[i];
            if(!Positive(id)||!skills[i]||id.value==skills[i])continue;
            const auto info=Catalog::GetSkillInfo(id.value);
            if(info&&info->id==id.value&&info->verified_at>0&&info->type==(i==0?"Heal":i==4?"Elite":"Utility")&&
               std::find(info->professions.begin(),info->professions.end(),ch.profession)!=info->professions.end())return true;
        }
    }
    return false;
}
inline bool EquipmentChanged(const Character& ch,const GWL_EquipmentRow& row){
    constexpr const char* slots[]={"","HelmAquatic","Back","Coat","Boots","Gloves","Helm","Leggings","Shoulders",
        "Accessory1","Accessory2","Ring1","Ring2","Amulet","WeaponA1","WeaponA2","WeaponB1","WeaponB2",
        "WeaponAquaticA","WeaponAquaticB","Relic"};
    if(!row.slot||row.slot>=std::size(slots))return false;
    const int tab=static_cast<int>(row.template_index)+1;
    if(ch.active_equipment_tab>0&&ch.active_equipment_tab!=tab)return true;
    const auto* item=FindComparisonEquipment(ch.equipment,slots[row.slot],tab);
    if(!item||!item->id||item->physical_supplement)return false;
    if(row.state==GWL_SLOT_EMPTY)return true;
    if(row.state!=GWL_SLOT_OCCUPIED)return false;
    if(Positive(row.item_id)&&row.item_id.value!=item->id)return true;
    if(Positive(row.stat_id)&&item->stat_id&&row.stat_id.value!=item->stat_id)return true;
    // Compare observed multiplicity, never interpret a gap as removal.
    auto extra=[](const auto& ids,const auto& old){
        for(auto id:ids)if(Positive(id)&&std::count(old.begin(),old.end(),id.value)<
            std::count_if(std::begin(ids),std::end(ids),[&](auto v){return Positive(v)&&v.value==id.value;}))return true;
        return false;
    };
    return (item->upgrades_observed&&extra(row.upgrades,item->upgrades))||
        (item->infusions_observed&&extra(row.infusions,item->infusions));
}
}
