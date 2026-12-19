#pragma once
// Retrieved character cache codec. The numeric columns keep their historical
// meaning; only a separate, bounded mask proves an explicitly empty field.
#include "CharacterBuildTypes.h"
#include "CharacterCacheNumbers.h"
#include "SkillEditCore.h"
#include <stdexcept>

namespace AlterEgo::Cache::BuildCodec {
using Json=nlohmann::json;
inline constexpr uint32_t AllEmptyBits=(1u<<22)-1;
inline constexpr uint32_t LineBit(unsigned line){return 1u<<line;}
inline constexpr uint32_t TraitBit(unsigned line,unsigned tier){return 1u<<(3+3*line+tier);}
inline constexpr uint32_t SkillBit(unsigned env,unsigned slot){return 1u<<(12+5*env+slot);}
inline const Json* At(const Json& row,const std::string& path){
    const Json::json_pointer p(path);
    return row.contains(p)?&row.at(p):nullptr;
}
template<class T> T Value(const Json& row,const std::string& path,T fallback={}){
    const auto* value=At(row,path);
    if(!value||value->is_null())return fallback;
    if constexpr(std::is_integral_v<T>&&!std::is_same_v<T,bool>)
        return CharacterCacheNumbers::Integer<T>(*value);
    else return value->get<T>();
}
inline std::string LinePath(unsigned line){return "/specializations/"+std::to_string(line);}
inline std::string TraitPath(unsigned line,unsigned tier){return LinePath(line)+"/traits/"+std::to_string(tier);}
inline std::string SkillPath(unsigned env,unsigned slot){
    const std::string prefix=env?"/aquatic_skills":"/skills";
    return prefix+(slot==0?"/heal":slot==4?"/elite":"/utilities/"+std::to_string(slot-1));
}
inline uint32_t EmptyMask(const Json& row){
    const auto* value=At(row,"/empty_evidence");
    if(!value)return 0; // legacy records deliberately remain unknown
    if(!value->is_number_integer()||
        (value->is_number_unsigned()?value->get<uint64_t>()>AllEmptyBits:
            value->get<int64_t>()<0||value->get<int64_t>()>AllEmptyBits))
        throw std::runtime_error("Invalid build empty evidence mask");
    const auto mask=value->get<uint32_t>();
    const auto requireZero=[&](const std::string& path){
        const auto* field=At(row,path);
        if(!field||!field->is_number_integer()||*field!=0)
            throw std::runtime_error("Build empty evidence contradicts or lacks a numeric coordinate");
    };
    for(unsigned line=0;line<3;++line){
        if(mask&LineBit(line)){
            requireZero(LinePath(line)+"/id");
            for(unsigned tier=0;tier<3;++tier){
                requireZero(TraitPath(line,tier));
                if(mask&TraitBit(line,tier))throw std::runtime_error("Empty line has separate trait evidence");
            }
        }
        for(unsigned tier=0;tier<3;++tier)
            if(mask&TraitBit(line,tier))requireZero(TraitPath(line,tier));
    }
    for(unsigned env=0;env<2;++env)for(unsigned slot=0;slot<5;++slot)
        if(mask&SkillBit(env,slot))requireZero(SkillPath(env,slot));
    return mask;
}
inline Json Encode(const BuildTemplate& bt){
    Json bj={{"tab",bt.tab},{"is_active",bt.is_active},{"name",bt.name},{"profession",bt.profession}};
    uint32_t mask=0;
    bj["specializations"]=Json::array();
    for(unsigned i=0;i<3;++i){
        const auto& line=bt.specializations[i];
        if(line.empty_traits&~7u)throw std::runtime_error("Invalid trait empty mask");
        if(line.explicitly_empty)mask|=LineBit(i);
        for(unsigned tier=0;tier<3;++tier)if(line.empty_traits&(1u<<tier))mask|=TraitBit(i,tier);
        bj["specializations"].push_back({{"id",line.spec_id},{"traits",{line.traits[0],line.traits[1],line.traits[2]}}});
    }
    for(unsigned env=0;env<2;++env){
        const auto& bar=env?bt.aquatic_skills:bt.terrestrial_skills;
        if(bar.empty_slots&~31u)throw std::runtime_error("Invalid skill empty mask");
        for(unsigned slot=0;slot<5;++slot)if(bar.empty_slots&(1u<<slot))mask|=SkillBit(env,slot);
        bj[env?"aquatic_skills":"skills"]={{"heal",bar.heal},{"utilities",{bar.utilities[0],bar.utilities[1],bar.utilities[2]}},{"elite",bar.elite}};
    }
    if(mask)bj["empty_evidence"]=mask;
    if(bt.pets_known)bj["pets"]={bt.pets.terrestrial[0],bt.pets.terrestrial[1],bt.pets.aquatic[0],bt.pets.aquatic[1]};
    if(bt.legends_known){
        auto values=Json::array();
        for(unsigned i=0;i<4;++i){
            const auto& id=i<2?bt.legends.terrestrial[i]:bt.legends.aquatic[i-2];
            values.push_back(SkillEdit::EncodeCachedLegendSlot(id,(bt.legends_empty_slots&(1u<<i))!=0));
        }
        bj["legends"]=std::move(values);
    }
    if(bt.weapons_known||!bt.weapons.empty())bj["weapons"]=bt.weapons;
    (void)EmptyMask(bj);
    return bj;
}
inline BuildTemplate Decode(const Json& bj){
    if(!bj.is_object())throw std::runtime_error("Invalid cached build");
    const auto mask=EmptyMask(bj);
    BuildTemplate bt;
    bt.tab=Value<int>(bj,"/tab");bt.is_active=Value<bool>(bj,"/is_active");
    bt.name=Value<std::string>(bj,"/name");bt.profession=Value<std::string>(bj,"/profession");
    for(unsigned i=0;i<3;++i){
        auto& line=bt.specializations[i];
        line.spec_id=Value<uint32_t>(bj,LinePath(i)+"/id");
        line.explicitly_empty=(mask&LineBit(i))!=0;
        for(unsigned tier=0;tier<3;++tier){
            line.traits[tier]=Value<int>(bj,TraitPath(i,tier));
            if(mask&TraitBit(i,tier))line.empty_traits|=static_cast<uint8_t>(1u<<tier);
        }
    }
    for(unsigned env=0;env<2;++env){
        auto& bar=env?bt.aquatic_skills:bt.terrestrial_skills;
        uint32_t* slots[]={&bar.heal,&bar.utilities[0],&bar.utilities[1],&bar.utilities[2],&bar.elite};
        for(unsigned slot=0;slot<5;++slot){
            *slots[slot]=Value<uint32_t>(bj,SkillPath(env,slot));
            if(mask&SkillBit(env,slot))bar.empty_slots|=static_cast<uint8_t>(1u<<slot);
        }
    }
    if(bj.contains("pets")&&bj["pets"].is_array()){
        bt.pets_known=true;
        for(size_t i=0;i<4&&i<bj["pets"].size();++i){
            const auto slot=SkillEdit::JsonDisplaySlot(bj["pets"][i]);
            if(i<2)bt.pets.terrestrial[i]=slot.id;else bt.pets.aquatic[i-2]=slot.id;
        }
    }
    if(bj.contains("legends")&&bj["legends"].is_array()){
        bt.legends_known=true;
        for(size_t i=0;i<4&&i<bj["legends"].size();++i){
            const auto slot=SkillEdit::ReadRetrievedLegendSlot(bj["legends"][i],true);
            auto& id=i<2?bt.legends.terrestrial[i]:bt.legends.aquatic[i-2];
            id=slot.identifier;
            if(slot.explicitlyEmpty)bt.legends_empty_slots|=static_cast<uint8_t>(1u<<i);
        }
    }
    if(bj.contains("weapons")&&bj["weapons"].is_array()){
        bt.weapons_known=true;bt.weapons=CharacterCacheNumbers::Ids(bj["weapons"]);
    }
    return bt;
}
}
