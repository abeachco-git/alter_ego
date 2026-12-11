#pragma once
#include "CharacterBuildTypes.h"
#include "BuildCompareCore.h"
#include "GearEditCore.h"

namespace AlterEgo::ComparisonRuntime {
// Metadata-dependent comparison uses the same cache-only adapters as the
// character/editor UI. The context is synchronous and never retained.
struct Context {
    SkillEdit::CompanionProjection (*liveCompanionSlots)(const BuildTemplate&,bool);
    nlohmann::json (*revenantTypedContext)(const SavedBuild&,const SkillEdit::CompanionProjection&);
    uint32_t (*canonicalCompanionIdentity)(bool,uint32_t);
    std::string (*companionName)(bool,uint32_t);
    const char* (*gearSlotDisplayName)(const std::string&);
    GearEdit::SocketCapacity (*resolveInfusionCapacity)(const std::string&,const std::string&,const std::string&,uint32_t,bool);
};
BuildComparison Calculate(const SavedBuild& saved,const Character& liveCharacter,
    const BuildTemplate& live,int equipmentTab,bool compareExactItems,const Context& context,
    const Character* partialLiveEquipment=nullptr);
}
