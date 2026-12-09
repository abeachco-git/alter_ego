#pragma once
// Declarations shared across multiple addon modules.
// Implementations live in runtime translation units.

#include <string>
#include <functional>
#include <cstdint>
#include <set>
#include <vector>
#include <utility>
#include "nexus/Nexus.h"
#include "imgui.h"
#include "UIControlTypes.h"
#include "ItemDefinitionTypes.h"
#include "ChatLink.h"
#include "CharacterSelectionCore.h"

// A non-modal window can remain open behind its launcher. Request focus at
// the launch site and consume it immediately before that window's Begin(),
// which may occur on the next frame. Never steal focus every render frame.
struct AddonWindowFocusRequest {
    bool pending = false;
    void Request() { pending = true; }
    void ApplyBeforeBegin() {
        if (!pending) return;
        pending = false;
        ImGui::SetNextWindowFocus();
    }
};

// The Nexus API handle — defined as a non-static global in dllmain.cpp
extern AddonAPI_t* APIDefs;

// Copy text through the Nexus-owned ImGui clipboard callbacks.
void CopyToClipboard(const std::string& text);
// Explicit verified-name search, shared across game entity menus.
void ReferenceWikiSearchAction(const std::string& name);
void ReferenceGuildJenSearchAction(const std::string& name);
void ReferenceEntityActions(const std::string& name,AlterEgo::ChatLinkType kind,uint32_t id);
void RequestAchievementNavigation(uint32_t achievementId);
// Copy plain names without IDs, formatting or chat-link encoding.
void CopyNameMenuItem(const std::string& name,const char* label="Copy Name",bool icon=true);

// Native link copy is distinct from typed equipment/configuration copy. The
// existing item/simple encoders represent 24-bit IDs; never truncate a target.
inline bool ChatLinkIdValid(uint32_t id) { return AlterEgo::ChatLink::EntityIdValid(id); }
void CopyNativeLinkMenuItem(const std::string& link,const char* label="Copy Chat Link");
void CopyEntityChatLink(AlterEgo::ChatLinkType kind,uint32_t id,const char* label="Copy Chat Link",
                              uint32_t skin=0,uint32_t upgrade1=0,uint32_t upgrade2=0);
// Exact parent identity is independent of a displayed encounter bit or alias.
void AchievementReferenceActions(const std::string& name,uint32_t parentId=0);
void CopyEntityMenu(const std::string& name,AlterEgo::ChatLinkType kind,uint32_t id);
void NameOptionContext(const std::string& name);
// Draw a gradient-backed section header with a colored accent underline.
// Used by equipment panel, clears, and other tabs.
void RenderSectionHeader(const char* label, ImVec4 color, const char* suffix = nullptr);
void RenderSectionHeaderAction(const char* label,ImVec4 color,const std::function<void()>& action);

// Shared height for ordinary actions. Dense completion chips/icon hit targets stay compact.
inline constexpr float kAlterEgoActionButtonHeight = AlterEgo::UI::ActionHeight;
// Neutral full-height button with a font-responsive minimum. Optional fixed width.
bool RenderActionButton(const char* label, ImVec2 size = ImVec2(0, 0));

// Gold-trimmed button matching the RenderSectionHeader primary-action vocabulary.
// Returns true on click. Pass explicit size for fixed-width rows.
bool RenderGoldButton(const char* label, ImVec2 size = ImVec2(0, 0));

// Small chip-style button — secondary action vocabulary.
// active: highlighted when true. accentColor: pass ImVec4(0,0,0,0) for default gold tint.
float CompactGameModeChipHeight();
float CompactGameModeChipWidth(const char* label);
bool RenderChipButton(const char* label, bool active, ImVec4 accentColor = ImVec4(0, 0, 0, 0), bool compact = false);

// Gold-bordered combo box. Wraps ImGui::BeginCombo with themed styling.
// width <= 0: caller sets width via SetNextItemWidth; > 0: sets width here.
// Returns true when open — caller must call ImGui::EndCombo().
bool RenderThemedCombo(const char* id, const char* current, float width = -1.0f);

// Centered themed empty-state / first-run card.
// iconTex: optional Nexus texture (pass nullptr to skip icon row).
// primaryLabel / secondaryLabel: pass nullptr to omit the respective button.
void RenderEmptyCard(Texture_t* iconTex,
                     const char* headline,
                     const char* body,
                     const char* primaryLabel, std::function<void()> primaryCB,
                     const char* secondaryLabel, std::function<void()> secondaryCB);

// Inline animated loading spinner: rotating arc + label.
void RenderSpinner(const char* label, ImVec4 color = ImVec4(0.7f, 0.85f, 0.95f, 1.0f));

// Canonical Characters sort preference for render-thread-only presentation subsets.
std::vector<std::string> OrderedCharacterAccounts();
std::vector<std::pair<std::string,std::string>> OrderedCharacterKeys(
    const std::set<std::pair<std::string,std::string>>& requested);
std::vector<std::string> OrderedCharacterNames(const std::vector<std::string>& names);

// Character filter shares Compare's profession rows; empty means All.
// Names are limited to the caller's verified roster; unknown class stays selectable.
bool RenderCharacterMultiFilter(const char* label, AlterEgo::NativeInventory::CharacterSelections& selected,
                                const std::vector<AlterEgo::CharacterIdentity::Address>& candidates);

// Shared profession artwork/name for clipped character branch headers.
void DrawInventoryCharacterLabel(ImDrawList* draw,ImVec2 min,ImVec2 max,const std::string& profession,const std::string& name);

// Common item presentation and actions, shared by Skinventory and native Inventory.
ImVec4 GetRarityColor(const std::string& rarity);
ImVec4 GetSkinRarityColor(const std::string& rarity);
float CoinAmountWidth(int64_t copper);
void RenderCoins(int64_t copper, bool muted=false, float wrapRight=0.f,const ImVec4* numberColor=nullptr);
void MarkInventoryNavigation();
bool FastLoadActionsEnabled();
std::string CharacterLoadUnavailable(const std::string& character,const std::string& account);
bool RenderCharacterLoadMenu(const char* label,const std::string& character,const std::string& account);
// Compact identity actions for character headers, rows and inventory holders.
// The caller owns the surrounding menu and chooses whether a local divider is useful.
void RenderCharacterIdentityMenuActions(const std::string& character,const std::string& account,
    bool separateLoad=false,const char* copyLabel="Copy Name",bool allowLoad=true);
void ProcessCharacterLoad();
std::string PlainItemDescription(const std::string& text);
namespace AlterEgo { struct ItemInfo; }
// Shared cached definition rendering, not equipped-instance evidence.
bool HasItemDefinitionDetails(const AlterEgo::ItemInfo& info,unsigned parts,bool omitZeroLevel=false);
void RenderItemDefinitionDetails(const AlterEgo::ItemInfo& info,unsigned parts=AlterEgo::TooltipCore::ItemAll,bool tooltip=true,bool omitZeroLevel=false);
void RenderItemDefinitionTooltip(const AlterEgo::ItemInfo& info);
void RenderInstalledUpgradeTooltip(const AlterEgo::ItemInfo& info);
void RenderItemVendorValue(const AlterEgo::ItemInfo& info,bool equippedLegendary=false);
namespace Skinventory { struct PriceInfo; struct ItemMarketQuote; }
void RenderItemMarketQuote(const Skinventory::ItemMarketQuote& quote,bool includeNet,bool includeAge);
void RenderItemMarketQuote(const Skinventory::PriceInfo& price,uint32_t exactId,bool includeNet,bool includeAge);
void RenderSelectedItemStatDetails(uint32_t itemId,uint32_t statId,bool tooltip=true);
void RenderSavedItemTooltip(uint32_t itemId,uint32_t statId);

// Returns the account GUID to use for per-account API queries.
// Returns an empty string when "All Accounts" is selected.
std::string GetEffectiveAccountName();

// Atomically write `content` to `finalPath` via write-temp-then-rename.
// Returns true on success. Prevents partial-file pollution on crash mid-write.
bool WriteFileAtomic(const std::string& finalPath, const std::string& content);
