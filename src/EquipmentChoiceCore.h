#pragma once
// Shared profession weapon eligibility for the original Loadout editor and
// the standalone Weapons component editor.
#include <string>
#include <cstddef>
#include <cstdint>
#include <array>
#include <algorithm>
namespace AlterEgo { namespace EquipmentChoice {
inline const char* SlotDisplayName(const std::string& slot) {
    if (slot == "WeaponA1") return "Main Hand A";
    if (slot == "WeaponA2") return "Off Hand A";
    if (slot == "WeaponB1") return "Main Hand B";
    if (slot == "WeaponB2") return "Off Hand B";
    if (slot == "WeaponAquaticA" || slot=="AquaticA") return "Aquatic A";
    if (slot == "WeaponAquaticB" || slot=="AquaticB") return "Aquatic B";
    if (slot == "HelmAquatic") return "Aquatic Headgear";
    if (slot == "Accessory1") return "Accessory 1";
    if (slot == "Accessory2") return "Accessory 2";
    if (slot == "Ring1") return "Ring 1";
    if (slot == "Ring2") return "Ring 2";
    return slot.c_str();
}
// Keep the existing resolved name separate from the physical item identity.
inline bool SpecificRelicName(const std::string& name){
    return !name.empty()&&name!="Legendary Relic"&&name!="Relic";
}
inline std::string ResolvedRelicName(const std::string& itemName,const std::string& resolvedName,bool legendary){
    if(SpecificRelicName(resolvedName))return resolvedName;
    if(SpecificRelicName(itemName))return itemName;
    return legendary?"Legendary Relic":!itemName.empty()?itemName:!resolvedName.empty()?resolvedName:"Relic";
}
// Canonical display order, also consumed by EquipmentLayout. Stored slot
// keys and eligibility remain independent of presentation.
inline constexpr const char* ArmorDisplaySlots[]={"Helm","Shoulders","Coat","Gloves","Leggings","Boots"};
inline constexpr const char* TrinketDisplaySlots[]={"Backpack","Accessory1","Accessory2","Amulet","Ring1","Ring2"};
inline constexpr const char* WeaponDisplaySlots[]={"WeaponA1","WeaponA2","WeaponB1","WeaponB2"};
inline constexpr const char* AquaticDisplaySlots[]={"HelmAquatic","WeaponAquaticA","WeaponAquaticB"};
struct DisplayField {std::string label;int rank=1000;};
// Recognize exact slot names (including existing friendly names) and the
// known comparison suffixes only. Never change unrelated field text.
inline DisplayField ComparisonDisplayField(const std::string& field){
    int rank=0;
    const auto match=[&](const char* raw)->DisplayField{
        const std::string slot=raw;
        const std::string name=SlotDisplayName(slot);
        for(const auto* suffix:{""," sigils"," infusions"}){
            if(field==slot+suffix||field==name+suffix||
                (slot=="HelmAquatic"&&field==std::string("Breather")+suffix)||
                (slot=="WeaponAquaticA"&&field==std::string("AquaticA")+suffix)||
                (slot=="WeaponAquaticB"&&field==std::string("AquaticB")+suffix))
                return {name+suffix,rank};
        }
        return {field,1000};
    };
    const auto scan=[&](const auto& slots)->DisplayField{
        for(const auto* slot:slots){auto value=match(slot);++rank;if(value.rank!=1000)return value;}
        return {field,1000};
    };
    auto value=scan(ArmorDisplaySlots);if(value.rank!=1000)return value;
    value=scan(TrinketDisplaySlots);if(value.rank!=1000)return value;
    value=scan(WeaponDisplaySlots);if(value.rank!=1000)return value;
    return scan(AquaticDisplaySlots);
}
inline bool IsAquaticWeaponSlot(const std::string& slot) {
    return slot=="WeaponAquaticA"||slot=="WeaponAquaticB"||slot=="AquaticA"||slot=="AquaticB";
}
inline bool IsAquaticGearSlot(const std::string& slot) {
    return slot=="HelmAquatic"||IsAquaticWeaponSlot(slot);
}
inline bool WeaponEligible(const std::string& slot, bool mainhand,
                           bool offhand, bool twoHanded) {
    if (slot == "WeaponA1" || slot == "WeaponB1")
        return mainhand || twoHanded;
    if (slot == "WeaponA2" || slot == "WeaponB2")
        return offhand;
    // Aquatic and future slot classes may have different restrictions.
    return true;
}
inline bool IsSpearWeaponType(const std::string& type){return type=="Harpoon"||type=="Spear";}
inline bool IsAquaticOnlyWeaponType(const std::string& type){return type=="Speargun"||type=="Trident";}
inline bool WeaponEnvironmentAllowed(const std::string& slot,const std::string& type){
    if(type.empty()||IsSpearWeaponType(type))return true;
    return IsAquaticWeaponSlot(slot)==IsAquaticOnlyWeaponType(type);
}
inline bool WeaponTypeEligible(const std::string& slot,const std::string& type,
    bool mainhand,bool offhand,bool twoHanded) {
    if(!WeaponEnvironmentAllowed(slot,type))return false;
    return WeaponEligible(slot,mainhand,offhand,twoHanded);
}
enum EquipmentSections : unsigned {
    ArmorSection=1,TrinketSection=2,WeaponSection=4,RelicSection=8,AquaticSection=16,AllEquipmentSections=31
};
inline unsigned ComponentSections(const std::string& kind){
    if(kind=="armor"||kind=="runes")return ArmorSection;
    if(kind=="trinkets")return TrinketSection;
    if(kind=="weapons"||kind=="sigils")return WeaponSection;
    if(kind=="infusions")return ArmorSection|TrinketSection|WeaponSection;
    if(kind=="aquatic")return AquaticSection;
    if(kind=="relic")return RelicSection;
    return 0;
}
// Exact terrestrial set membership is shared by comparison and provenance.
inline std::array<const char*,2> TerrestrialWeaponSetSlots(unsigned set){
    return set==0?std::array<const char*,2>{"WeaponA1","WeaponA2"}:
        std::array<const char*,2>{"WeaponB1","WeaponB2"};
}
inline const char* TerrestrialWeaponSetLabel(unsigned set){
    return set==0?"Terrestrial Set I":"Terrestrial Set II";
}
inline bool InTerrestrialWeaponSet(const std::string& slot,unsigned set){
    const auto slots=TerrestrialWeaponSetSlots(set);
    return std::any_of(slots.begin(),slots.end(),[&](const char* s){return slot==s;});
}
// Physical weapon families are independent of profession eligibility.
struct PhysicalWeaponType {const char* name;bool mainhand,offhand,twoHanded;};
inline constexpr PhysicalWeaponType PhysicalWeaponTypes[]={
    {"Axe",true,true,false},{"Dagger",true,true,false},{"Focus",false,true,false},
    {"Greatsword",false,false,true},{"Hammer",false,false,true},{"Harpoon",false,false,true},
    {"Longbow",false,false,true},{"Mace",true,true,false},{"Pistol",true,true,false},
    {"Rifle",false,false,true},{"Scepter",true,false,false},{"Shield",false,true,false},
    {"Shortbow",false,false,true},{"Spear",false,false,true},{"Speargun",false,false,true},
    {"Staff",false,false,true},{"Sword",true,true,false},{"Torch",false,true,false},
    {"Trident",false,false,true},{"Warhorn",false,true,false}
};
// Exact equipment identity is not a representative icon or a stat intent.
inline std::string CanonicalWeaponType(std::string type){
    if(type=="LongBow")return "Longbow";
    if(type=="ShortBow")return "Shortbow";
    if(IsSpearWeaponType(type))return "Spear";
    return type;
}
inline const PhysicalWeaponType* FindPhysicalWeaponType(const std::string& type){
    const auto canonical=CanonicalWeaponType(type);
    for(const auto& entry:PhysicalWeaponTypes)if(canonical==entry.name)return &entry;
    return nullptr;
}
inline bool KnownPhysicalWeaponType(const std::string& type){return FindPhysicalWeaponType(type)!=nullptr;}
inline bool PhysicalWeaponAllowed(const std::string& slot,const std::string& type){
    const bool weaponSlot=slot=="WeaponA1"||slot=="WeaponA2"||slot=="WeaponB1"||slot=="WeaponB2"||IsAquaticWeaponSlot(slot);
    const auto* physical=FindPhysicalWeaponType(type);
    return weaponSlot&&physical&&WeaponTypeEligible(slot,type,physical->mainhand,physical->offhand,physical->twoHanded);
}
inline std::string ArmorWeight(const std::string& profession){
    if(profession=="Warrior"||profession=="Guardian"||profession=="Revenant")return "Heavy";
    if(profession=="Ranger"||profession=="Thief"||profession=="Engineer")return "Medium";
    if(profession=="Elementalist"||profession=="Mesmer"||profession=="Necromancer")return "Light";
    return {};
}
inline bool ExactItemMatchesSlot(const std::string& slot,const std::string& weapon,
    const std::string& profession,const std::string& type,const std::string& subtype,
    const std::string& weight){
    if(slot=="Backpack")return type=="Back";
    if(slot=="Amulet"||slot=="Accessory1"||slot=="Accessory2"||slot=="Ring1"||slot=="Ring2")
        return type=="Trinket"&&subtype==(slot=="Amulet"?"Amulet":slot.rfind("Accessory",0)==0?"Accessory":"Ring");
    if(slot=="Helm"||slot=="HelmAquatic"||slot=="Shoulders"||slot=="Coat"||
       slot=="Gloves"||slot=="Leggings"||slot=="Boots"){
        const auto expected=ArmorWeight(profession);
        return type=="Armor"&&subtype==slot&&(expected.empty()||weight==expected);
    }
    if(slot=="WeaponA1"||slot=="WeaponA2"||slot=="WeaponB1"||slot=="WeaponB2"||IsAquaticWeaponSlot(slot)){
        if(type!="Weapon"||weapon.empty()||CanonicalWeaponType(weapon)!=CanonicalWeaponType(subtype))return false;
        return PhysicalWeaponAllowed(slot,weapon);
    }
    return false;
}
// A universal clothing skin can be applied to armor of any weight.
// Its cosmetic eligibility must not relax exact physical item admission.
inline bool ExactSkinMatchesSlot(const std::string& slot,const std::string& weapon,
    const std::string& profession,const std::string& type,const std::string& subtype,const std::string& weight){
    if(type=="Armor"&&weight=="Clothing")
        return ExactItemMatchesSlot(slot,weapon,profession,type,subtype,ArmorWeight(profession));
    return ExactItemMatchesSlot(slot,weapon,profession,type,subtype,weight);
}
// The cache picker and final application check share the identical
// typed metadata predicate. A name match never authorizes a slot.
template<class Item> bool ExactItemDefinitionMatchesSlot(const std::string& slot,const std::string& weapon,
    const std::string& profession,const Item& info){
    const auto field=[&](const char* key){
        if(!info.details.is_object())return std::string{};
        const auto it=info.details.find(key);
        return it!=info.details.end()&&it->is_string()?it->template get<std::string>():std::string{};
    };
    return ExactItemMatchesSlot(slot,weapon,profession,info.type,field("type"),field("weight_class"));
}
// A weapon's functional type is independent of its physical item ID and
// rarity, including ordinary stat-selectable weapons. Never infer it from
// a skin, name, or the requested slot.
template<class Item> std::string VerifiedWeaponType(uint32_t id,const Item& definition){
    if(!id||definition.id!=id||definition.verified_at<=0||
        definition.type!="Weapon"||!definition.details.is_object())return {};
    const auto type=definition.details.find("type");
    if(type==definition.details.end()||!type->is_string())return {};
    return CanonicalWeaponType(type->template get<std::string>());
}
// An absent opposite hand is inapplicable only for a qualified physical
// two-handed main-hand definition. Unknown metadata is not zero capacity.
template<class Item> bool VerifiedTwoHandedMainForOffhand(const std::string& offhand,
    uint32_t mainId,const Item& definition){
    const char* main=offhand=="WeaponA2"?"WeaponA1":offhand=="WeaponB2"?"WeaponB1":nullptr;
    if(!main)return false;
    const auto canonical=VerifiedWeaponType(mainId,definition);
    for(const auto& physical:PhysicalWeaponTypes)
        if(canonical==physical.name)
            return physical.twoHanded&&WeaponTypeEligible(main,canonical,
                physical.mainhand,physical.offhand,physical.twoHanded);
    return false;
}
// A deliberate weapon type change invalidates the old exact physical item.
// Aquatic weapons never remove a terrestrial offhand. A repeated selection
// must not discard captured IDs, upgrades or other recorded fields.
struct WeaponChange {
    bool changed=false;
    bool trimToOne=false;
    std::string displacedOffhand;
};
inline WeaponChange PlanWeaponChange(const std::string& slot,const std::string& current,
    const std::string& next,bool /*twoHanded*/) {
    WeaponChange plan;
    const auto* physical=FindPhysicalWeaponType(next);
    if(!next.empty()&&!PhysicalWeaponAllowed(slot,next))return plan;
    if(CanonicalWeaponType(current)==CanonicalWeaponType(next))return plan;
    plan.changed=true;
    if(next.empty())return plan;
    if(IsAquaticWeaponSlot(slot))return plan;
    const bool twoHanded=physical->twoHanded;
    plan.trimToOne=!twoHanded;
    if(twoHanded&&slot=="WeaponA1")plan.displacedOffhand="WeaponA2";
    if(twoHanded&&slot=="WeaponB1")plan.displacedOffhand="WeaponB2";
    return plan;
}
} }
