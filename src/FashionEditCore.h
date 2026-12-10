#pragma once
#include "CatalogLinkSearch.h"
#include "EquipmentChoiceCore.h"
#include <optional>
#include <string>
#include <vector>

namespace AlterEgo::Fashion::Edit {
using W=DecodedWardrobeLink;
struct Slot {
    const char* label;
    const char* category;
    const char* subtype;
    uint16_t W::*skin;
    uint16_t (W::*dyes)[4];
};
inline constexpr Slot Slots[]={
    {"Head","Armor","Helm",&W::helm_skin,&W::helm_dyes},
    {"Shoulders","Armor","Shoulders",&W::shoulders_skin,&W::shoulders_dyes},
    {"Chest","Armor","Coat",&W::chest_skin,&W::chest_dyes},
    {"Gloves","Armor","Gloves",&W::gloves_skin,&W::gloves_dyes},
    {"Legs","Armor","Leggings",&W::leggings_skin,&W::leggings_dyes},
    {"Boots","Armor","Boots",&W::boots_skin,&W::boots_dyes},
    {"Back","Back","Backpack",&W::backpack_skin,&W::backpack_dyes},
    {"Outfit","Outfit","",&W::outfit_id,&W::outfit_dyes},
    {"Set 1 main","Weapon","WeaponA1",&W::weapon_a_main,nullptr},
    {"Set 1 off","Weapon","WeaponA2",&W::weapon_a_off,nullptr},
    {"Set 2 main","Weapon","WeaponB1",&W::weapon_b_main,nullptr},
    {"Set 2 off","Weapon","WeaponB2",&W::weapon_b_off,nullptr},
    {"Breather","Armor","HelmAquatic",&W::aquabreather_skin,nullptr},
    {"Aquatic 1","Weapon","WeaponAquaticA",&W::aquatic_weapon_a,nullptr},
    {"Aquatic 2","Weapon","WeaponAquaticB",&W::aquatic_weapon_b,nullptr}
};
inline constexpr bool WireId(uint32_t id){return id>0&&id<=65535;}
inline bool ArmorWeightKnown(const std::string& weight){
    return weight=="Heavy"||weight=="Medium"||weight=="Light";
}
inline bool Compatible(const Slot& slot,const std::string& type,const std::string& subtype,
    const std::string& weight,const std::string& expectedWeight,const std::string& currentWeapon={}){
    if(type!=slot.category)return false;
    if(type=="Armor")return subtype==slot.subtype&&
        (weight=="Clothing"||(ArmorWeightKnown(weight)&&(!ArmorWeightKnown(expectedWeight)||weight==expectedWeight)));
    if(type=="Weapon"){
        const auto candidate=EquipmentChoice::CanonicalWeaponType(subtype);
        if(!currentWeapon.empty()&&candidate!=EquipmentChoice::CanonicalWeaponType(currentWeapon))return false;
        for(const auto& physical:EquipmentChoice::PhysicalWeaponTypes)
            if(candidate==physical.name)return EquipmentChoice::WeaponTypeEligible(slot.subtype,candidate,
                physical.mainhand,physical.offhand,physical.twoHanded);
        return false;
    }
    return type=="Back"||type=="Outfit";
}
// -1 unknown, 0 known absent, 1 supported. Counts alone do not prove positions.
inline int Channel(int count,const std::vector<std::string>& materials,int position){
    if(position<0||position>=4)return 0;
    if(position<(int)materials.size())return materials[position].empty()?0:1;
    if(count<0)return -1;
    if(!materials.empty()||count==0)return 0;
    return -1;
}
inline bool SetSkin(W& w,const Slot& slot,uint32_t id,int count=-1,
    const std::vector<std::string>& materials={}){
    if(id&&!WireId(id))return false;
    if(w.*slot.skin==id)return false;
    w.*slot.skin=static_cast<uint16_t>(id);
    if(slot.dyes)for(int i=0;i<4;++i)
        if(!id||Channel(count,materials,i)==0)(w.*slot.dyes)[i]=0;
    return true;
}
inline bool SetDye(W& w,const Slot& slot,int position,uint32_t id,bool supported){
    if(!slot.dyes||!(w.*slot.skin)||position<0||position>=4||!supported||(id&&!WireId(id)))return false;
    auto& value=(w.*slot.dyes)[position];
    if(value==id)return false;
    value=static_cast<uint16_t>(id);return true;
}
inline std::optional<uint32_t> LinkIdentity(const std::string& input,ChatLinkType expected){
    const auto link=Search::ParseCatalogLink(input,expected==LINK_OUTFIT);
    if(!link.active||link.type!=expected||!WireId(link.id))return {};
    return link.id;
}
}
