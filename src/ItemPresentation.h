#pragma once
// Runtime-only cached entity presentation; synchronous callbacks borrow the
// caller's current equipment snapshot and never cross a worker boundary.
#include <functional>
#include <string>
#include "imgui.h"
#include "EntityMenuCore.h"
namespace AlterEgo { struct ItemInfo; struct SkillInfo; struct TraitInfo; }
void RenderSpecializationTooltip(const std::string& name,ImVec4 color,const std::string& fallback,bool editable);
void RenderInstalledUpgradeDetails(const AlterEgo::ItemInfo& info);
void RenderItemPriceFooter(const AlterEgo::ItemInfo& info,bool equipment=false,bool bound=false);
void RenderInstalledUpgradeRow(const std::string& name,const AlterEgo::ItemInfo* info);
void RenderEquipmentTooltipBody(const AlterEgo::ItemInfo* info,bool bound,
    const std::function<void()>& stats,const std::function<void()>& upgrades,const std::function<void()>& extras);
void RenderSkillTooltip(const AlterEgo::SkillInfo& skill,const char* role=nullptr);
void RenderTraitTooltip(const AlterEgo::TraitInfo& trait);

// Exact cached item menu identity and copy actions shared by gear and skins.
AlterEgo::EntityMenu::Entity ItemMenuEntity(const char* role,uint32_t id,const std::string& stored={});
void RenderMenuEntityCopy(const AlterEgo::EntityMenu::Entity& entity);
