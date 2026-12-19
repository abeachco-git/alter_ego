#pragma once
// Stable definition-only vocabulary shared by the public formatter and runtime UI.
#include <string>
namespace AlterEgo::TooltipCore {
inline const char* FriendlyAttribute(const std::string& attr){
    if(attr=="CritDamage")return "Ferocity";
    if(attr=="ConditionDamage")return "Condition Damage";
    if(attr=="ConditionDuration")return "Expertise";
    if(attr=="BoonDuration")return "Concentration";
    if(attr=="Healing"||attr=="HealingPower")return "Healing Power";
    if(attr=="AgonyResistance")return "Agony Resistance";
    return attr.c_str();
}
// Definition-only facts. No instance ownership, binding, selected stats or
// inferred effective effects. Consumers choose the parts appropriate to context.
enum ItemDefinitionPart : unsigned {
    ItemType=1u, ItemCombat=2u, ItemAttributes=4u, ItemEffects=8u,
    ItemDescription=16u, ItemAcquisition=32u, ItemUtility=64u, ItemAll=127u
};
inline constexpr char InfusionSlotLabel[]="Infusion slots:";
struct ItemDefinitionLine { unsigned part; std::string text; };
}
