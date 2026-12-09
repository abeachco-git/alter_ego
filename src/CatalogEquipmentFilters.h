#pragma once
// Shared browsing classification; display keys are not equipment-slot eligibility.
#include <set>
#include <string>
#include <tuple>
#include <vector>
namespace AlterEgo::CatalogEquipment {
using Choices=std::set<std::string>;
inline bool Allows(const Choices& values,const std::string& value){return values.empty()||values.count(value)!=0;}
inline std::string TypeKey(const std::string& type, const std::string& subtype) {
    if (type != "Weapon") return subtype;
    if (subtype == "ShortBow" || subtype == "Shortbow" || subtype == "Short Bow") return "Short Bow";
    if (subtype == "Speargun" || subtype == "Harpoon Gun") return "Harpoon Gun";
    if (subtype == "LongBow" || subtype == "Longbow" || subtype == "Long Bow") return "Longbow";
    if (subtype == "Harpoon" || subtype == "Spear") return "Spear";
    return subtype;
}
// Display labels never replace filter keys or API metadata.
inline std::string CategoryDisplayLabel(const std::string& kind){
    if(kind=="CraftingMaterial")return "Crafting Material";
    if(kind=="UpgradeComponent")return "Upgrade Component";
    if(kind=="MiniPet")return "Miniature";
    if(kind=="Gathering")return "Gathering Tool";
    if(kind=="Back")return "Back Item";
    if(kind=="Trait")return "Trait Guide";
    if(kind=="PowerCore")return "Power Core";
    if(kind=="JadeTechModule")return "Jade Tech Module";
    return kind;
}
inline std::string SubtypeDisplayLabel(const std::string& kind,const std::string& subtype){
    if(kind=="Armor"&&subtype=="HelmAquatic")return "Aquatic Headgear";
    return TypeKey(kind,subtype);
}
inline const std::vector<std::string>& ArmorWeights(){static const std::vector<std::string> values={"Heavy","Medium","Light"};return values;}
inline const std::vector<std::string>& ArmorTypes(){static const std::vector<std::string> values={"Helm","HelmAquatic","Shoulders","Coat","Gloves","Leggings","Boots"};return values;}
inline const std::vector<std::string>& WeaponTypes(){static const std::vector<std::string> values={
            "Axe", "Dagger", "Mace", "Pistol", "Scepter", "Sword",
            "Focus", "Shield", "Torch", "Warhorn",
            "Greatsword", "Hammer", "Longbow", "Rifle", "Short Bow", "Staff",
            "Harpoon Gun", "Spear", "Trident"
        };return values;}
inline bool Matches(const Choices& category,const Choices& weight,const Choices& armorType,const Choices& weaponType,
                    const std::string& kind,const std::string& subtype,const std::string& armorWeight){
    if(!Allows(category,kind))return false;
    // With no explicit category, equipment facets select the union of their branches.
    // With explicit categories, constrain each applicable branch independently.
    const bool armor=!weight.empty()||!armorType.empty(),weapons=!weaponType.empty();
    if(category.empty()&&(armor||weapons)&&!((armor&&kind=="Armor")||(weapons&&kind=="Weapon")))return false;
    if(kind=="Armor")return Allows(weight,armorWeight)&&Allows(armorType,subtype);
    if(kind=="Weapon")return Allows(weaponType,TypeKey(kind,subtype));
    return true;
}
inline void Prune(const Choices& category,Choices& weight,Choices& armorType,Choices& weaponType){
    if(!Allows(category,"Armor")){weight.clear();armorType.clear();}
    if(!Allows(category,"Weapon"))weaponType.clear();
}
struct Filters{
    Choices weight,armorType,weaponType;
    bool Active()const{return !weight.empty()||!armorType.empty()||!weaponType.empty();}
    bool operator==(const Filters& other)const{return std::tie(weight,armorType,weaponType)==std::tie(other.weight,other.armorType,other.weaponType);}
    bool Matches(const Choices& category,const std::string& kind,const std::string& subtype={},const std::string& armorWeight={})const{
        return CatalogEquipment::Matches(category,weight,armorType,weaponType,kind,subtype,armorWeight);
    }
    void Prune(const Choices& category){CatalogEquipment::Prune(category,weight,armorType,weaponType);}
};
}
