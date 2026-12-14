#pragma once
#include <functional>
#include <optional>
#include <vector>
#include "GW2API.h"
#include "InfusionTotalsCore.h"

// Runtime projection; existing gear editor owns and borrows draft state.
using InfusionConfig=AlterEgo::InfusionConfiguration;
inline constexpr const char* kInfusionStatNames[] = {
    "Power", "Precision", "ConditionDamage", "ConditionDuration", "BoonDuration",
    "Healing", "Toughness", "Vitality", "CritDamage"
};
struct InfusionEditContext {
    std::optional<AlterEgo::SavedBuild>& slotDraft;
    std::optional<AlterEgo::SavedBuild>& totalsDraft;
    void (*markDirty)();
};
const char* InfusionAttributeLabel(const std::string& attribute);
bool IsWeaponTwoHanded(const std::string& profession,const std::string& weaponType);
std::vector<InfusionConfig> SavedInfusionConfigurations(const AlterEgo::SavedBuild& b);
std::vector<InfusionConfig> LiveInfusionConfigurations(const AlterEgo::Character& ch,int tab);
AlterEgo::InfusionSummary ComputeSavedSlotInfusions(const AlterEgo::SavedBuild& b,InfusionConfig config);
AlterEgo::InfusionSummary ComputeSavedSlotInfusions(const AlterEgo::SavedBuild& b);
AlterEgo::InfusionSummary GetSavedInfusionSummary(const AlterEgo::SavedBuild& b);
// Exact public definition only; absence of a definition/array is unknown.
bool HasVerifiedNoInfusionSockets(const AlterEgo::EquipmentItem& item);
std::optional<std::size_t> VerifiedRetrievedInfusionCapacity(const AlterEgo::EquipmentItem& item);
std::optional<std::size_t> VerifiedRetrievedUpgradeCapacity(const AlterEgo::EquipmentItem& item);
AlterEgo::InfusionSummary GetLiveInfusionSummary(const AlterEgo::Character& ch,int tab,InfusionConfig config,bool partial=false);
AlterEgo::InfusionSummary GetLiveInfusionSummary(const AlterEgo::Character& ch,int tab);
void RenderInfusionTotals(const AlterEgo::InfusionSummary& total,
    const std::function<void(const AlterEgo::InfusionSummary&)>& update = {},
    const std::function<void()>& headerAction = {}, const char* title="Infusion Totals",bool stableEditorGeometry=false);
void RenderSlotInfusionSummaries(const AlterEgo::SavedBuild& b);
void RenderLiveInfusionTotals(const AlterEgo::Character& ch,int tab,const std::function<void()>& headerAction={},bool partial=false);
void RenderSavedInfusionMode(const AlterEgo::SavedBuild& build,AlterEgo::SavedBuild* edit,const InfusionEditContext& context);
