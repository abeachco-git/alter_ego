#pragma once
#include "LiveConfiguration.h"
#include "LiveConfigurationStore.h"

namespace AlterEgo::Live::Configuration {
namespace Persistence {
using Cache::LiveConfigurationStore::Field;
using Cache::LiveConfigurationStore::Kind;
// Only the existing catalog-qualified projections are encoded. The
// validated scoped marker may qualify selection independently, but does
// not establish the presence or completeness of any template body.
inline std::vector<Field> BuildFields(int tab,const BuildTemplate* build){
    if(tab<=0||tab>static_cast<int>(GWL_MAX_TEMPLATES)||
       (build&&(build->tab!=tab||!build->is_active)))return {};
    std::vector<Field> out{{Kind::BuildSelection,0,0,0,1,{static_cast<uint32_t>(tab)}}};
    if(!build)return out;
    for(int i=0;i<3;++i){
        const auto& s=build->specializations[i];
        if(s.spec_id&&std::all_of(std::begin(s.traits),std::end(s.traits),[](int v){return v>0;}))
            out.push_back({Kind::Specialization,tab,i,0,4,{s.spec_id,static_cast<uint32_t>(s.traits[0]),
                static_cast<uint32_t>(s.traits[1]),static_cast<uint32_t>(s.traits[2])}});
    }
    const auto& bar=build->terrestrial_skills;
    if(bar.heal)out.push_back({Kind::Heal,tab,0,0,1,{bar.heal}});
    for(int i=0;i<3;++i)if(bar.utilities[i])out.push_back({Kind::Utility,tab,i,0,1,{bar.utilities[i]}});
    if(bar.elite)out.push_back({Kind::Elite,tab,0,0,1,{bar.elite}});
    return out;
}
inline std::vector<Field> EquipmentFields(int tab,const Character* equipment){
    if(tab<=0||tab>static_cast<int>(GWL_MAX_TEMPLATES)||
       (equipment&&equipment->active_equipment_tab!=tab))return {};
    std::vector<Field> out{{Kind::EquipmentSelection,0,0,0,1,{static_cast<uint32_t>(tab)}}};
    if(!equipment)return out;
    for(const auto& item:equipment->equipment){
        if(!item.id||item.tab!=tab||item.physical_supplement)continue;
        int position=0;
        for(uint32_t slot=1;slot<=GWL_EQUIP_RELIC;++slot)
            if(item.slot==EquipmentSlot(slot)){position=static_cast<int>(slot);break;}
        if(!position)continue;
        out.push_back({Kind::Item,tab,position,0,1,{item.id}});
        if(item.stat_id)out.push_back({Kind::Stat,tab,position,item.id,1,{item.stat_id}});
        const auto sockets=[&](Kind kind,const std::vector<uint32_t>& ids,bool complete,size_t maximum){
            if(!complete||ids.empty()||ids.size()>maximum||
                std::any_of(ids.begin(),ids.end(),[](uint32_t id){return id==0;}))return;
            Field field{kind,tab,position,item.id,static_cast<int>(ids.size()),{}};
            std::copy(ids.begin(),ids.end(),field.values.begin());
            out.push_back(field);
        };
        sockets(Kind::Upgrades,item.upgrades,item.upgrades_observed,2);
        sockets(Kind::Infusions,item.infusions,item.infusions_observed,3);
    }
    return out;
}
}
}
