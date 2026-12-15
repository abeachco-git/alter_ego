#pragma once
// Runtime-only cached entity presentation; synchronous callbacks borrow the
// caller's current equipment snapshot and never cross a worker boundary.
#include <functional>
#include <string>
#include "imgui.h"
#include "EntityMenuCore.h"
#include <cstdint>
#include <cstddef>
#include <vector>
namespace AlterEgo::TooltipCore { enum class UpgradeKind; struct UpgradeEntry; }
namespace AlterEgo { struct ItemInfo; struct SkillInfo; struct TraitInfo; struct BuildGearSlot; }
void RenderSpecializationTooltip(const std::string& name,ImVec4 color,const std::string& fallback,bool editable);
void RenderInstalledUpgradeDetails(const AlterEgo::ItemInfo& info);
void RenderConfiguredItemTooltip(const AlterEgo::ItemInfo& info);
void RenderItemPriceFooter(const AlterEgo::ItemInfo& info,bool equipment=false,bool bound=false);
struct EmptyEquipmentSockets {std::size_t upgrades=0,infusions=0,enrichments=0;};
void RenderInstalledUpgradeGroups(const std::vector<AlterEgo::TooltipCore::UpgradeEntry>& entries,
    const AlterEgo::ItemInfo* equipment=nullptr,bool showInfusionCapacity=true,bool infusionObservationComplete=true,
    EmptyEquipmentSockets empty={});
AlterEgo::TooltipCore::UpgradeKind CachedUpgradeKind(uint32_t id);
void RenderSavedGearUpgradeGroups(const AlterEgo::BuildGearSlot& gear,const AlterEgo::ItemInfo* equipment);
// Shared compact tooltip header, body and spacing; cached artwork only.
// A caller may provide its already-resolved transmuted skin artwork.
void BeginEquipmentTooltip(const std::string& name,ImVec4 color,const AlterEgo::ItemInfo* info,
    ImTextureID artwork=nullptr,const char* source=nullptr,bool sourceProblem=false);
void EndEquipmentTooltip();
void RenderEquipmentTooltipBody(const AlterEgo::ItemInfo* info,bool bound,
    const std::function<void()>& stats,const std::function<void()>& upgrades,const std::function<void()>& extras,bool groupedSockets=false,bool resolvedRelicEffect=false);
void RenderSkillTooltip(const AlterEgo::SkillInfo& skill,const char* role=nullptr);
void RenderTraitTooltip(const AlterEgo::TraitInfo& trait);

// Exact cached item menu identity and copy actions shared by gear and skins.
AlterEgo::EntityMenu::Entity ItemMenuEntity(const char* role,uint32_t id,const std::string& stored={});
void RenderMenuEntityCopy(const AlterEgo::EntityMenu::Entity& entity);

using MenuEntity=AlterEgo::EntityMenu::Entity;
namespace AlterEgo { struct BuildGearSlot; }
void RenderMenuEntitySubmenu(const MenuEntity& entity,const std::function<void()>& render);
void AddMenuUpgrade(std::vector<MenuEntity>& rows,const char* role,uint32_t id,const std::string& stored={});
bool RenderGearEntityMenu(const MenuEntity& item,const MenuEntity& skin,
    const std::vector<MenuEntity>& upgrades,const std::string& apiLink={},
    const std::function<void()>& itemActions={},bool configuration=false);
bool RenderSavedGearEntityMenu(const AlterEgo::BuildGearSlot* gear,
    bool relic,uint32_t relicId,const std::string& relicName,bool configuration=false);

// Compact standalone inventory definition; instance evidence stays with Inventory.
void RenderCompactItemInformation(const AlterEgo::ItemInfo& info);
