#include "AccountIdentity.h"
#include "RecordSelectionCore.h"
#include "CallbackLifetime.h"
#include "UiCallbackInbox.h"
#include "BackgroundWorkers.h"
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <string>
#include <vector>
#include <deque>
#include <cstring>
#include <sstream>
#include <algorithm>
#include <numeric>
#include <unordered_set>
#include <set>
#include <mutex>
#include <thread>
#include <fstream>
#include <filesystem>
#include <stdexcept>
#include <chrono>
#include <ctime>
#include <cctype>
#include <atomic>
#include <functional>
#include <memory>

#include "nexus/Nexus.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "GW2API.h"
#include "FashionModel.h"
#include "BuildCompareCore.h"
#include "CharacterLoadoutExpectation.h"
#include "ComposableSemantics.h"
#include "NativeLibraryEditing.h"
#include "InfusionMatchCore.h"
#include "InfusionTotalsCore.h"
#include "SnowCrowsImport.h"
#include "MetaBattleImport.h"
#include "BuildRelayPolicy.h"
#include "CharacterActivityStore.h"
#include "BackupZip.h"
#include "CharacterOrderCore.h"
#include "CharacterSelectionCore.h"
#include "EditorLifecycle.h"
#include "AutoRefreshPolicy.h"
#include "FontResolve.h"
#include "FontManager.h"
#include "IconManager.h"
#include "ChatLink.h"
#include "NativeProgress.h"
#include "SpecDescriptions.h"
#include "SkinCache.h"
#include "OwnedSkins.h"
#include "Commerce.h"
#include "CommercePriceCore.h"
#include "PublicCatalog.h"
#include "PublicSeedRuntime.h"
#include "WikiEventRuntime.h"
#include "SkinSearchCore.h"
#include "SkinFilters.h"
#include "SkinventoryView.h"
#include "NavigationUI.h"
#include "SettingsView.h"
#include "ComparisonRuntime.h"
#include "CharacterDetailView.h"
#include "LibraryDraft.h"
#include "LibraryView.h"
#include "LibraryHost.h"
using AlterEgo::CharacterDetailView::FindEquipment;
using AlterEgo::CharacterDetailView::BuildWardrobeLink;
using AlterEgo::CharacterDetailView::DemandVisibleEquipmentMetadata;
#include "CompareView.h"
#include "LibraryModeFilter.h"
#include "WikiImage.h"
#include "HttpClient.h"
#include "ApiActivity.h"
#include "ArenaNetTransport.h"
#include <nlohmann/json.hpp>
#include "AddonShared.h"
#include "ItemPresentation.h"
#include "InfusionTotalsView.h"
#include "EquipmentLayout.h"
#include "CatalogPresentation.h"
#include "CharacterToolsCore.h"
#include "Clears.h"
#include "CompletionTheme.h"
#include "EquipmentTabCore.h"
#include "EquipmentChoiceCore.h"
#include "GearEditCore.h"
#include "ComponentGearEditCore.h"
#include "SkillEditCore.h"
#include "SourceRefreshCore.h"
#include "RefreshUI.h"
#include "CacheDatabase.h"
#include "AchievementCatalogCache.h"
#include "AchievementNamesCore.h"
#include "AchievementDefinitionOwner.h"
#include "AchievementView.h"
#include "AchievementRuntime.h"
#include "AdditionalCatalogStore.h"
#include "UntrustedInput.h"
#include "RevisionSnapshot.h"
#include "WikiFreshness.h"
#include "WikiMetadataCache.h"
#include "StoragePaths.h"
#include "SettingsStore.h"
#include "ComposableGearPresentation.h"
#include "ComponentBrowseCore.h"
#include <climits>
namespace AlterEgo::LibraryView {
using FashionAction=AlterEgo::FashionView::FashionAction;
BrowseState& Browse(){static BrowseState state;return state;}
// Strip GW2 markup tags from description text
// Converts <br> to newline, removes <c=@...> and </c> tags
static std::string StripGW2Markup(const std::string& text) {
    return AlterEgo::TooltipCore::StripGW2Markup(text);
}

// GW2 API weapon type → current in-game display name
static const char* WeaponDisplayName(const std::string& apiName) {
    return AlterEgo::TooltipCore::WeaponTypeLabel(apiName);
}


// GW2 profession colors
ImVec4 GetProfessionColor(const std::string& prof) {
    if (prof == "Guardian")     return ImVec4(0.47f, 0.71f, 0.86f, 1.0f);
    if (prof == "Warrior")      return ImVec4(1.00f, 0.83f, 0.22f, 1.0f);
    if (prof == "Engineer")     return ImVec4(0.85f, 0.56f, 0.25f, 1.0f);
    if (prof == "Ranger")       return ImVec4(0.55f, 0.80f, 0.28f, 1.0f);
    if (prof == "Thief")        return ImVec4(0.78f, 0.31f, 0.31f, 1.0f);
    if (prof == "Elementalist") return ImVec4(0.94f, 0.42f, 0.42f, 1.0f);
    if (prof == "Mesmer")       return ImVec4(0.71f, 0.31f, 0.71f, 1.0f);
    if (prof == "Necromancer")  return ImVec4(0.32f, 0.75f, 0.54f, 1.0f);
    if (prof == "Revenant")     return ImVec4(0.63f, 0.22f, 0.22f, 1.0f);
    return ImVec4(0.80f, 0.80f, 0.80f, 1.0f);
}

// One name-color palette for the roster, its header, and Compare.
void RenderProfessionCharacterName(const std::string& name, const std::string& profession) {
    ImGui::TextColored(GetProfessionColor(profession), "%s", name.c_str());
}
void DrawProfessionCharacterName(ImDrawList* draw, ImVec2 pos, const std::string& name, const std::string& profession) {
    draw->AddText(pos, ImGui::ColorConvertFloat4ToU32(
        GetProfessionColor(profession)), name.c_str());
}
// Optional URL fallback: fixed profession artwork now comes from DLL resources.
const char* GetProfessionIconUrl(const std::string& prof) {
    const auto info = AlterEgo::GW2API::GetProfessionInfo(prof);
    if (info && !info->icon_url.empty()) return info->icon_url.c_str();
    return nullptr;
}

// Stable icon ID for profession icons (offset to avoid collision with item/skill IDs)
uint32_t GetProfessionIconId(const std::string& prof) {
    static const std::unordered_map<std::string, uint32_t> ids = {
        {"Guardian", 9000001}, {"Warrior", 9000002}, {"Engineer", 9000003},
        {"Ranger", 9000004}, {"Thief", 9000005}, {"Elementalist", 9000006},
        {"Mesmer", 9000007}, {"Necromancer", 9000008}, {"Revenant", 9000009}
    };
    auto it = ids.find(prof);
    return it != ids.end() ? it->second : 0;
}

// Stable large-emblem IDs; never depend on a compiler-specific string hash.
uint32_t GetProfessionBigIconId(const std::string& prof) {
    const uint32_t small = GetProfessionIconId(prof);
    return small ? small + 200000u : 0u;
}
// Icon size for item icons
static const float ICON_SIZE = 40.0f;
static const float SMALL_ICON_SIZE = 24.0f;
static const float TRAIT_ICON_SIZE = 32.0f;
static const float MINOR_TRAIT_SIZE = 26.0f;
static const float SPEC_PORTRAIT_SIZE = 100.0f;
static const float SPEC_NAME_BADGE_WIDTH = 190.0f;

// Equipment slot display order (paper doll layout)
static const char* EQUIPMENT_SLOTS_LEFT[] = {
    "Helm", "Shoulders", "Coat", "Gloves", "Leggings", "Boots"
};
static const char* EQUIPMENT_SLOTS_RIGHT[] = {
    "Backpack", "Accessory1", "Accessory2", "Amulet", "Ring1", "Ring2"
};
static const char* EQUIPMENT_SLOTS_WEAPONS[] = {
    "WeaponA1", "WeaponA2", "WeaponB1", "WeaponB2",
    "WeaponAquaticA", "WeaponAquaticB"
};
static bool g_NewBuildDialogOpen = false;
static AddonWindowFocusRequest g_NewBuildDialogFocus;
static std::string g_NewBuildError;
static std::string g_NewBuildProfessionPending;
static std::vector<AlterEgo::GameMode> g_NewBuildModes{AlterEgo::GameMode::PvE};
static char g_LibImportBuf[4096] = "";
static char g_LibImportName[128] = "";
// Auto-retry pending import once the profession palette finishes loading
static bool g_LibImportPending = false;
static std::string g_LibImportPendingProfession;
static void SelectLoadoutAt(int index){
    if(AlterEgo::LibraryRuntime::Draft().mode)return;
    const auto& builds=AlterEgo::GW2API::GetSavedBuilds();
    Browse().selectedId=index>=0&&index<(int)builds.size()?builds[index].id:std::string{};
    Browse().revealId=Browse().selectedId;
}
static std::vector<AlterEgo::GameMode> g_LibImportModes{AlterEgo::GameMode::PvE};
static bool g_LibShowImport = false;
static std::string g_LibImportError;
// A Snow Crows page is fetched and parsed on a worker; the library is only
// mutated by the main/UI thread after a complete, validated result arrives.
struct BuildSourceFetchResult {
    bool ready = false;
    bool refresh = false;
    std::string targetId;
    uint64_t revision=0;
    AlterEgo::SnowCrows::Page page;
    std::string error;
};
static bool g_BuildSourceBusy = false; // Main thread only
static std::mutex g_BuildSourceResultMutex;
static BuildSourceFetchResult g_BuildSourceResult;
static std::string g_BuildSourceRefreshError;
static void EnterBuildEditMode(const AlterEgo::SavedBuild& build){AlterEgo::LibraryRuntime::Draft().Begin(build);}
static void MarkEditDirty(){AlterEgo::LibraryRuntime::Draft().MarkDirty();}
static bool LoadoutDraftDirty(){return AlterEgo::LibraryRuntime::Draft().Dirty();}
static AlterEgo::RecordSelection::RevisionTarget g_LibDeleteTarget;
static bool g_LibDeletePending=false;
static std::string g_LibDeleteError;
static AlterEgo::UI::NameActionDraft g_LibNameAction;
static AlterEgo::RecordSelection::RevisionTarget g_LibNameTarget;
static std::atomic<bool> g_RelaySending{false};    // relay POST in progress
static std::string g_RelayResultCode;  // 4-char code on success
static std::string g_RelayResultError; // error message on failure
static bool GearDraftDirty(){return AlterEgo::LibraryRuntime::Draft().GearDirty();}
static void CloseLoadoutDraft(){AlterEgo::LibraryRuntime::Draft().Close();}
static bool DiscardProvisionalLoadout(const std::string& id,uint64_t revision){
    if(!AlterEgo::LibraryRuntime::Draft().DiscardProvisional(id,revision))return false;
    Browse().selectedId.clear();return true;
}
static bool g_SaveLibDialogOpen = false;
static std::string g_SaveLibError;
static nlohmann::json g_SaveLibBaseline;
static AddonWindowFocusRequest g_SaveLibDialogFocus;
static char g_SaveLibName[128] = "";
static std::vector<AlterEgo::GameMode> g_SaveLibModes{AlterEgo::GameMode::PvE};
static bool g_SaveLibNameManuallyEdited = false;
static constexpr int kSaveEntireEquipmentSet = AlterEgo::CharacterDetailView::SaveEntireEquipmentSet;
static std::string g_SaveLibAccount;
static constexpr int kSaveFashionTarget=3;
static int g_SaveLibEquipmentMode=0; // offer exact match, independent, new named set
static std::string g_SaveLibSetName;
static std::set<std::string> g_SaveLibSetKinds;
static std::vector<std::pair<std::string,std::string>> g_SaveLibExactSets;
static std::string g_SaveLibSelectedSet;
static int g_SaveLibTarget = 0; // 0 Loadout, 1 new component, 2 replace existing, 3 Fashion
static AlterEgo::Fashion::Look g_SaveLibPendingFashion;
static std::string g_SaveLibFashionError;
static std::string g_SaveLibUpdateId;
static std::string g_ComponentSelectIdPending;
static AlterEgo::SavedBuild g_SaveLibPendingCapture;
static std::string g_SaveLibPendingKind, g_SaveLibPendingId, g_SaveLibPendingName;
static bool g_SaveLibUpdateConfirmPending = false;
static int g_SaveLibComponentKind = 0;
static std::set<std::string> g_ComponentKindFilters; // empty = all categories
static int g_ComponentPendingKind = -1; // typed capture reveal, never a filter
static std::string g_ComponentSelectNamePending; // Newly captured component to highlight

static int g_SaveLibEquipTab = 0;          // Selected equipment tab number (1-based)
static std::string g_SaveLibCharName;      // Original capture label
static std::optional<AlterEgo::CharacterIdentity::Address> g_SaveLibAddress;
static int g_SaveLibBuildTab = 0;       // Live build tab ID being captured
static nlohmann::json CaptureFormSnapshot(){
    return {{"target",g_SaveLibTarget},{"kind",g_SaveLibComponentKind},{"update",g_SaveLibUpdateId},
        {"modes",g_SaveLibModes},{"build",g_SaveLibBuildTab},{"equipment",g_SaveLibEquipTab},
        {"equipment_mode",g_SaveLibEquipmentMode},{"set_name",g_SaveLibSetName},
        {"set_kinds",g_SaveLibSetKinds},{"name",g_SaveLibNameManuallyEdited?std::string(g_SaveLibName):std::string{}}};
}
void RenderSaveLiveBuildAction(const AlterEgo::Character& ch, AlterEgo::CharacterDetailView::State& characterDetail, int preferredEquipTab, bool stacked, float buttonWidth);
// Shared by Characters, Save, and Compare. Saved library data is irrelevant.
int GetRetrievedEquipmentTabCount(const AlterEgo::Character& ch) {
    return AlterEgo::EquipmentTabCore::Count(ch);
}


void OpenSaveLiveBuildDialog(const AlterEgo::Character& ch, const AlterEgo::BuildTemplate& bt, int equipmentTab, int componentKind);
// Shared reference preview; callers supply only observed/configured types.
void RenderWeaponSkillSection(const std::string& profession, const std::array<std::string,4>& types);

// Keep every specialization name readable inside the left trait-art gutter.
// Wrapping avoids hiding longer names such as Soul Reaping and Wilderness
// Survival under the trait icons. Both the live and saved-build views use this.
static ImVec2 DrawSpecializationNameBadge(
    ImDrawList* dl, const std::string& name, ImVec4 color,
    ImVec2 rowOrigin, float rowH, ImVec2& badgePos) {
    const float width = SPEC_NAME_BADGE_WIDTH;
    const float padding = 6.0f;
    const float textWidth = width - 2.0f * padding;
    const float fontSize = ImGui::GetFontSize() * 1.20f;
    ImFont* font = ImGui::GetFont();
    const ImVec2 textSize = font->CalcTextSizeA(
        fontSize, 1.0e8f, textWidth, name.c_str());
    const float height = std::min(rowH - 4.0f, std::max(26.0f, textSize.y + 9.0f));
    badgePos = ImVec2(rowOrigin.x + 5.0f,
        rowOrigin.y + (rowH - height) * 0.5f);
    const ImVec2 badgeEnd(badgePos.x + width, badgePos.y + height);
    dl->AddRectFilled(badgePos, badgeEnd, IM_COL32(13, 16, 22, 217), 4.0f);
    dl->AddRect(badgePos, badgeEnd, IM_COL32(158, 155, 140, 90), 4.0f);
    const ImVec2 textPos(badgePos.x + padding, badgePos.y + (height - textSize.y) * 0.5f);
    dl->PushClipRect(badgePos, badgeEnd, true);
    dl->AddText(font, fontSize, textPos,
        ImGui::ColorConvertFloat4ToU32(color), name.c_str(), nullptr, textWidth);
    dl->PopClipRect();
    return ImVec2(width, height);
}

// Render the build panel
// Draw a marching ants animated line between two points
static void DrawDottedLine(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 color, float thickness = 1.5f, float dashLen = 4.0f, float gapLen = 3.0f) {
    float dx = b.x - a.x, dy = b.y - a.y;
    float len = sqrtf(dx * dx + dy * dy);
    if (len < 1.0f) return;
    float nx = dx / len, ny = dy / len;
    float cycle = dashLen + gapLen;
    float offset = fmodf((float)ImGui::GetTime() * 21.0f, cycle);
    float pos = offset - cycle;
    while (pos < len) {
        float t0 = pos > 0.0f ? pos : 0.0f;
        float t1 = pos + dashLen < len ? pos + dashLen : len;
        if (t1 > t0)
            dl->AddLine(ImVec2(a.x + nx * t0, a.y + ny * t0),
                        ImVec2(a.x + nx * t1, a.y + ny * t1), color, thickness);
        pos += cycle;
    }
}

// Helper: render a single trait icon with selected/dimmed state and tooltip
// Returns the center screen position of the rendered icon
static ImVec2 RenderTraitIcon(uint32_t trait_id, bool selected, bool isMinor, float size,
                              bool editable = false, bool* clicked = nullptr,bool* clearRequested=nullptr) {
    const auto tinfo = AlterEgo::GW2API::GetTraitInfo(trait_id);

    ImGui::PushID((int)(trait_id + 2000000));

    ImVec2 pos = ImGui::GetCursorScreenPos();
    ImVec2 center(pos.x + size * 0.5f, pos.y + size * 0.5f);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    // Editable: an invisible button owns the click; the icon draws via the draw list so
    // the cell layout stays identical to the read-only path. Reset the cursor afterwards.
    bool hovered = false;
    if (editable) {
        if (ImGui::InvisibleButton("##et", ImVec2(size, size)) && clicked) *clicked = true;
        hovered = ImGui::IsItemHovered();
        ImGui::SetCursorScreenPos(pos);
    }

    Texture_t* tex = AlterEgo::IconManager::GetOrRequestIcon(trait_id+2000000,tinfo?tinfo->icon_url:"");
    if (tex && tex->Resource) {
        if (selected) {
            dl->AddRect(
                pos,
                ImVec2(pos.x + size, pos.y + size),
                IM_COL32(100, 220, 255, 255), 0.0f, 0, 1.5f);
        }

        if (editable) {
            int a = (!selected && !isMinor) ? 76 : 255; // 0.3*255 dim for unselected majors
            if (hovered) a = 255;                        // brighten on hover
            dl->AddImage(tex->Resource, pos, ImVec2(pos.x + size, pos.y + size),
                         ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, a));
            if (hovered)
                dl->AddRect(pos, ImVec2(pos.x + size, pos.y + size),
                            IM_COL32(227, 196, 122, 255), 0.0f, 0, 2.0f);
        } else if (!selected && !isMinor) {
            ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 0.3f);
            ImGui::Image(tex->Resource, ImVec2(size, size));
            ImGui::PopStyleVar();
        } else {
            ImGui::Image(tex->Resource, ImVec2(size, size));
        }
    } else {
        ImVec4 col = selected ? ImVec4(0.3f, 0.5f, 0.7f, 0.8f) : ImVec4(0.15f, 0.15f, 0.15f, 0.5f);
        dl->AddRectFilled(pos, ImVec2(pos.x + size, pos.y + size),
            ImGui::ColorConvertFloat4ToU32(col));
        if (!editable) ImGui::Dummy(ImVec2(size, size));


    }

    if(ImGui::IsItemHovered()&&tinfo)RenderTraitTooltip(*tinfo);

    const bool canClear=clearRequested&&selected&&!isMinor;
    if((trait_id||canClear)&&ImGui::BeginPopupContextItem("##trait_name")) {
        ReferenceEntityActions(tinfo?tinfo->name:std::string{},AlterEgo::LINK_TRAIT,trait_id);
        if(canClear){
            if(tinfo)ImGui::Separator();
            if(AlterEgo::UI::MenuAction("Clear Trait",AlterEgo::UI::MenuIcon::Delete))
                *clearRequested=true;
        }
        ImGui::EndPopup();
    }
    ImGui::PopID();
    return center;
}

// Clickable skill icon for the build editor (icon cache = skill_id + 5000000).
// Returns true when clicked. skill_id 0 draws an empty slot.
static bool RenderSkillIconCore(uint32_t skill_id, float size, bool editable,bool nameMenu=true,
                                const std::string& fallbackIconUrl={},
                                const char* slotLabel=nullptr,bool emptyKnown=false,bool unresolved=false) {
    const auto sinfo = skill_id ? AlterEgo::GW2API::GetSkillInfo(skill_id) : nullptr;
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const ImVec2 max(pos.x + size, pos.y + size);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const auto iconKey=AlterEgo::ArtworkRequest::SkillKey(skill_id);
    const auto& iconUrl=sinfo&&!sinfo->icon_url.empty()?sinfo->icon_url:fallbackIconUrl;
    Texture_t* tex = AlterEgo::IconManager::GetOrRequestIcon(iconKey,iconUrl);
    ImGui::PushID((int)(skill_id + 5000000));
    bool clicked = false;
    if (editable) {
        clicked = ImGui::InvisibleButton("##es", ImVec2(size, size));
        if (tex && tex->Resource) dl->AddImage(tex->Resource, pos, max);
    } else if (tex && tex->Resource) {
        ImGui::Image(tex->Resource, ImVec2(size, size));
    } else {
        ImGui::Dummy(ImVec2(size, size));
    }
    if (!tex || !tex->Resource) {
        dl->AddRectFilled(pos, max, editable ? IM_COL32(35,35,35,180) :
            skill_id ? IM_COL32(40,40,60,200) : IM_COL32(30,30,30,200));
        if (editable) dl->AddRect(pos, max, IM_COL32(90,80,50,200));
    }
    if(ImGui::IsItemHovered()){
        if(sinfo&&!sinfo->name.empty())RenderSkillTooltip(*sinfo,slotLabel);
        else if(skill_id)AlterEgo::UI::DetailTooltip(slotLabel?slotLabel:"Skill","Recorded skill; metadata not retrieved.");
        else if(slotLabel)AlterEgo::UI::DetailTooltip(slotLabel,unresolved?"Unresolved imported selection; original palette retained.":emptyKnown?"Empty slot":editable?"Not recorded. Click to choose.":"Not recorded.");
        else if(editable)AlterEgo::UI::Hint("Click to choose a skill");
    }
    if(!skill_id&&slotLabel){
        const char* marker=unresolved?"!":emptyKnown?"-":"?";
        const auto text=ImGui::CalcTextSize(marker);
        dl->AddText(ImVec2(pos.x+(size-text.x)*.5f,pos.y+(size-text.y)*.5f),
            ImGui::GetColorU32(ImGuiCol_TextDisabled),marker);
    }
    if(nameMenu&&skill_id&&ImGui::BeginPopupContextItem("##skill_name")) {
        ReferenceEntityActions(sinfo?sinfo->name:std::string{},AlterEgo::LINK_SKILL,skill_id);ImGui::EndPopup();
    }
    ImGui::PopID();
    return clicked;
}
static bool RenderEditableSkillIcon(uint32_t skill_id, float size,bool nameMenu=true) {
    return RenderSkillIconCore(skill_id, size, true,nameMenu);
}

void RenderSkillIcon(uint32_t skill_id, float size);
// Shared display-only strip. Metadata admission remains with the ordinary
// visible skill owner; no per-view cache, timer or request policy.
template<size_t N> static void DemandSkillBarMetadata(const std::array<AlterEgo::SkillEdit::DisplaySlot,N>& slots,bool aquatic){
    const auto ids=AlterEgo::SkillEdit::RecordedSkillIds(slots);
    if(!ids.empty())AlterEgo::GW2API::FetchSkillDetailsAsync(ids,aquatic);
}
template<size_t N> static void RenderSkillBarPreview(const std::array<AlterEgo::SkillEdit::DisplaySlot,N>& slots,float size,bool aquatic=false,size_t firstSlot=0) {
    namespace SE=AlterEgo::SkillEdit;
    DemandSkillBarMetadata(slots,aquatic);
    const auto columns=SE::IconColumns(ImGui::GetContentRegionAvail().x,size,ImGui::GetStyle().ItemSpacing.x,static_cast<int>(N));
    ImGui::PushID("skill_bar_preview");
    for(size_t i=0;i<slots.size();++i){
        if(i%columns)ImGui::SameLine();
        ImGui::PushID(static_cast<int>(i));
        RenderSkillIconCore(slots[i].id,size,false,true,{},SE::SlotLabel(i+firstSlot),
            slots[i].evidence==SE::SlotEvidence::Empty,slots[i].evidence==SE::SlotEvidence::Unresolved);
        ImGui::PopID();
    }
    ImGui::PopID();
}
// Read-only original wire order, never the catalog order or a live stance.
static void RenderInactiveRevenantOrder(const AlterEgo::InactiveLegendPalettes& values,
        const std::optional<AlterEgo::InactiveLegendContext>& provenance,float size,
        const std::optional<AlterEgo::InactiveLegendContext>& current=std::nullopt,
        std::optional<size_t> onlyEnvironment=std::nullopt){
    using namespace AlterEgo;
    for(size_t env=0;env<2;++env){
        if((onlyEnvironment&&*onlyEnvironment!=env)||!HasInactivePaletteGroup(values,env))continue;
        ImGui::PushID(static_cast<int>(env));
        if(onlyEnvironment)ImGui::TextDisabled("%s",current?"Recorded template utility order":"Original template utility order (owner context unverified)");
        else ImGui::TextDisabled("%s inactive utilities (original template)",env?"Aquatic":"Terrestrial");
        const bool known=provenance&&KnownLegendPaletteContext((*provenance)[env]);
        const auto verdict=current?InactivePaletteContextVerdict(provenance,env,(*current)[env]):
            known?InactiveContextVerdict::Matches:InactiveContextVerdict::Unknown;
        if(verdict==InactiveContextVerdict::Matches){
            const auto slots=SkillEdit::InactiveUtilityDisplay(values,(*provenance)[env],env,GW2API::ResolveRevenantPalette);
            RenderSkillBarPreview(slots,size,env!=0,1);
        }else ImGui::TextDisabled("%s",verdict==InactiveContextVerdict::Different?
            "Stance context changed; original order retained":"Original stance context unverified");
        ImGui::PopID();
    }
}
bool DecodeBuildLink(const std::string& link, const std::string& name, AlterEgo::GameMode mode, AlterEgo::SavedBuild& out);

// One positive-evidence projection for Characters, Compare, capture and
// native link admission. Cache retains exact positive IDs and legend strings;
// neither zero nor null/omission is treated as a verified API empty.
static nlohmann::json LiveCompanionPayload(const AlterEgo::BuildTemplate& bt,bool legend){
    const auto catalog=AlterEgo::PublicCatalog::Get();
    return bt.CompanionPayload(legend,[&](const std::string& name){
        return AlterEgo::PublicCatalog::LegendCode(catalog->legends,name);
    });
}

// Encode a live build template (a character's build tab) to a GW2 build chat link [&...].
// NOTE: BuildTemplate's SpecLine.traits stores choice indices 0-3 directly (see GW2API.h),
// so they map straight into the chat-link trait fields — no major_traits ID lookup.
std::string EncodeBuildTabChatLink(const AlterEgo::BuildTemplate& bt) {
    if(bt.profession=="Ranger"||bt.profession=="Revenant"){
        const bool legend=bt.profession=="Revenant";
        const auto slots=AlterEgo::SkillEdit::JsonCompanionSlots(LiveCompanionPayload(bt,legend),legend?255u:UINT32_MAX);
        if(!AlterEgo::SkillEdit::CompanionPairsRepresentable(slots))return {};
    }
    const auto catalog=AlterEgo::PublicCatalog::Get();
    auto projected=bt;
    for(int env=0;env<2;++env){
        const auto skills=AlterEgo::GW2API::ProjectLiveSkills(bt,env!=0);
        for(const auto& slot:skills.slots)
            if(slot.evidence==AlterEgo::SkillEdit::SlotEvidence::Unresolved)return {};
        AlterEgo::SkillEdit::ApplyRetrievedSkillProjection(env?projected.aquatic_skills:projected.terrestrial_skills,skills);
    }
    const auto link=AlterEgo::ProjectDerivedBuildLink(projected,
        [](uint32_t,int,int choice)->std::optional<int>{return choice;},
        [&](uint32_t id,int env,int slot,const AlterEgo::DecodedBuildLink& decoded)->std::optional<uint32_t>{
            if(!id)return 0u;
            const auto value=bt.profession=="Revenant"?
                AlterEgo::GW2API::ResolveContextualRevenantSkillPalette(id,AlterEgo::WireLegendPaletteContext(decoded,env),env,slot):
                AlterEgo::GW2API::GetPaletteIdFromSkill(bt.profession,id);
            return value?std::optional<uint32_t>(value):std::nullopt;
        },
        [&](int i)->std::optional<uint32_t>{
            const auto& name=i<2?bt.legends.terrestrial[i]:bt.legends.aquatic[i-2];
            if(name.empty())return 0;
            const auto id=AlterEgo::PublicCatalog::LegendCode(catalog->legends,name);
            if(!id)return std::nullopt;
            return id;
        });
    return link?AlterEgo::ChatLink::EncodeBuild(*link):std::string{};
}

// Capture an native API build tab directly rather than round-tripping through a chat link.
// A link is still recorded when the profession palette is available, but missing
// palette data cannot prevent saving the real skill/trait IDs already in memory.
void OpenSaveLiveBuildDialog(const AlterEgo::Character& ch, const AlterEgo::BuildTemplate& bt, int equipmentTab, int componentKind) {
    const int requestedEquipment = equipmentTab > 0 ? equipmentTab :
        (ch.active_equipment_tab > 0 ? ch.active_equipment_tab : 1);
    // Compare the original launch context, not the user's edited form fields.
    // Reopening the same dialog should reveal it without discarding its draft.
    const auto address=CharacterAddressFor(ch);
    static int launchBuildTab = 0, launchEquipmentTab = 0, launchKind = -1;
    g_SaveLibDialogFocus.Request();
    if(g_SaveLibDialogOpen){
        if(!address||!g_SaveLibAddress||!AlterEgo::CharacterIdentity::SameAddress(*address,*g_SaveLibAddress)||launchBuildTab!=bt.tab||
           launchEquipmentTab!=requestedEquipment||launchKind!=componentKind)
            g_SaveLibError="Save or cancel the current capture before starting another.";
        return;
    }
    if(AlterEgo::LibraryRuntime::Draft().mode||OtherLibraryEditorOpen()){
        if(APIDefs)APIDefs->GUI_SendAlert("Finish the current Library editor first.");
        return;
    }
    if(!address){if(APIDefs)APIDefs->GUI_SendAlert("Character identity unavailable. Refresh and try again.");return;}
    g_SaveLibAddress=address;
    g_SaveLibAccount=ch.account_name;
    launchBuildTab = bt.tab;
    launchEquipmentTab = requestedEquipment;
    launchKind = componentKind;
    g_SaveLibCharName = ch.name;
    g_SaveLibBuildTab = bt.tab;
    const auto profession=bt.profession.empty()?ch.profession:bt.profession;
    if(bt.tab>0&&componentKind<2&&!AlterEgo::GW2API::HasPaletteData(profession))
        AlterEgo::GW2API::FetchProfessionPaletteAsync(profession,true);
    std::string defaultName = ch.name + " - " +
        (bt.name.empty() ? ("Tab " + std::to_string(bt.tab)) : bt.name);
    snprintf(g_SaveLibName, sizeof(g_SaveLibName), "%s", defaultName.c_str());
    g_SaveLibModes = {AlterEgo::GameMode::PvE};
    g_SaveLibNameManuallyEdited = false;
    g_SaveLibEquipmentMode=0;g_SaveLibSetName.clear();g_SaveLibSetKinds={"weapons","armor","trinkets","runes","sigils","infusions","relic","aquatic"};g_SaveLibExactSets.clear();g_SaveLibSelectedSet.clear();
    g_SaveLibTarget = componentKind >= 0 ? 1 : 0;
    g_SaveLibComponentKind = componentKind >= 0 ? componentKind : 0;
    g_SaveLibUpdateId.clear();
    g_SaveLibFashionError.clear();
    g_SaveLibEquipTab = requestedEquipment;
    g_SaveLibError.clear();g_SaveLibBaseline=CaptureFormSnapshot();
    g_SaveLibDialogOpen = true;
}

// Capture the same retrieved data for both Save and Share. This is a temporary
// in-memory snapshot; only the Save dialog calls AddSavedBuild and persists it.
static AlterEgo::SavedBuild CaptureRetrievedBuildSnapshot(
    const AlterEgo::Character& character,
    const AlterEgo::BuildTemplate& buildTab,
    int equipTab, bool includeGear, const std::string& name,
    AlterEgo::GameMode gameMode, const std::string& chatLink) {
    AlterEgo::SavedBuild sb;
    const auto* capturedChar = &character;
    const auto* capturedTab = &buildTab;
            sb.name = name;
            sb.source_character = capturedChar->name;
            if(const auto address=CharacterAddressFor(*capturedChar))
                sb.source_identity=AlterEgo::CharacterIdentity::CaptureProvenance(*address);
            sb.profession = capturedTab->profession.empty() ? capturedChar->profession : capturedTab->profession;
            sb.game_mode = gameMode;
            sb.chat_link = chatLink;
            for (int i = 0; i < 3; ++i) sb.specializations[i] = capturedTab->specializations[i];
            AlterEgo::GW2API::CaptureLiveSkills(*capturedTab,sb);
            sb.pets = capturedTab->pets;
            sb.weapons = capturedTab->weapons;
            if(sb.profession=="Ranger"){
                auto payload=LiveCompanionPayload(*capturedTab,false);
                if(!payload.empty())sb.pets_source_slots=std::move(payload);
            }else if(sb.profession=="Revenant"){
                auto payload=LiveCompanionPayload(*capturedTab,true);
                const auto slots=AlterEgo::SkillEdit::JsonCompanionSlots(payload,255u);
                for(size_t i=0;i<4;++i)sb.legend_codes[i]=static_cast<uint8_t>(slots.values[i]);
                if(!payload.empty())sb.legends_source_slots=std::move(payload);
            }
            // Optionally populate gear from character equipment
            if (includeGear) {
                const auto* ch = capturedChar;
                if (ch) {
                    // Pre-fetch any item details not yet cached (weapons, upgrades)
                    std::vector<uint32_t> missingIds;
                    for (const auto& eq : ch->equipment) {
                        if (!AlterEgo::IsEquipmentInCapturedBuild(
                                eq.slot, eq.tab, equipTab)) continue;
                        if (eq.id != 0 && !AlterEgo::GW2API::GetItemInfo(eq.id))
                            missingIds.push_back(eq.id);
                        for (auto uid : eq.upgrades) {
                            if (uid != 0 && !AlterEgo::GW2API::GetItemInfo(uid))
                                missingIds.push_back(uid);
                        }
                    }
                    if (!missingIds.empty())
                        AlterEgo::GW2API::FetchItemDetails(missingIds);

                    std::string sharedRune;
                    for (const auto& eq : ch->equipment) {
                        if (!AlterEgo::IsEquipmentInCapturedBuild(
                                eq.slot, eq.tab, equipTab)) continue;

                        AlterEgo::BuildGearSlot gs;
                        gs.slot = eq.slot;
                        gs.item_id = eq.id;
                        gs.infusion_ids = eq.infusions;
                        gs.infusion_snapshot = true;

                        // Resolve stat name
                        gs.stat_id = eq.stat_id;
                        if (!gs.stat_id && eq.id) {
                            const auto item = AlterEgo::GW2API::GetItemInfo(eq.id);
                            if(item)gs.stat_id=AlterEgo::TooltipCore::FixedStatId(item->details);
                        }
                        if (gs.stat_id) {
                            const auto statInfo = AlterEgo::GW2API::GetItemStatInfo(gs.stat_id);
                            if (statInfo) gs.stat_name = statInfo->name;
                        }

                        // Determine if this is an armor or weapon slot for rune/sigil
                        bool isArmor = (eq.slot == "Helm" || eq.slot == "Shoulders" ||
                                        eq.slot == "Coat" || eq.slot == "Gloves" ||
                                        eq.slot == "Leggings" || eq.slot == "Boots");
                        bool isWeapon = (eq.slot.find("Weapon") == 0);

                        // Resolve upgrades (runes for armor, sigils for weapons)
                        for (size_t ui = 0; ui < eq.upgrades.size(); ui++) {
                            if (eq.upgrades[ui] == 0) continue;
                            const auto upInfo = AlterEgo::GW2API::GetItemInfo(eq.upgrades[ui]);
                            std::string upName = upInfo?upInfo->name:std::string();
                            if(!upName.empty())AlterEgo::GW2API::CacheItemNameId(upName, eq.upgrades[ui]);
                            if (isArmor && ui == 0) {
                                gs.rune = upName;
                                gs.rune_id = eq.upgrades[ui];
                                if (sharedRune.empty()) sharedRune = upName;
                            } else if (isWeapon && ui == 0) {
                                gs.sigil = upName;
                                gs.sigil_id = eq.upgrades[ui];
                            } else if (isWeapon && ui == 1) {
                                gs.sigil2 = upName;
                                gs.sigil2_id = eq.upgrades[ui];
                            }
                        }

                        // Resolve weapon type from item details
                        if (isWeapon && eq.id != 0) {
                            const auto itemInfo = AlterEgo::GW2API::GetItemInfo(eq.id);
                            if (itemInfo && itemInfo->details.contains("type"))
                                gs.weapon_type = itemInfo->details["type"].get<std::string>();
                        }

                        sb.gear[eq.slot] = gs;
                    }
                    sb.rune_name = sharedRune;
                    // Store shared rune ID from first armor piece
                    for (const auto& eq2 : ch->equipment) {
                        if (eq2.tab != equipTab) continue;
                        bool isArmor2 = (eq2.slot == "Helm" || eq2.slot == "Shoulders" ||
                                         eq2.slot == "Coat" || eq2.slot == "Gloves" ||
                                         eq2.slot == "Leggings" || eq2.slot == "Boots");
                        if (isArmor2 && !eq2.upgrades.empty() && eq2.upgrades[0] != 0) {
                            sb.rune_id = eq2.upgrades[0];
                            break;
                        }
                    }

                    // Relics from /equipment can be shared (tab 0) even when
                    // displayed in a numbered tab. Keep the original item ID
                    // if public item details have not loaded yet.
                    for (const auto& eq : ch->equipment) {
                        if (eq.slot == "Relic" &&
                            AlterEgo::IsEquipmentInCapturedBuild(
                                eq.slot, eq.tab, equipTab) &&
                            eq.id != 0) {
                            const auto relicInfo = AlterEgo::GW2API::GetItemInfo(eq.id);
                            if (relicInfo) {
                                sb.relic_name = relicInfo->name;
                                // Use exotic relic ID from name cache (legendary relic has a shared ID)
                                sb.relic_id = AlterEgo::GW2API::FindItemIdByName(relicInfo->name);
                            }
                            if (sb.relic_id == 0) sb.relic_id = eq.id; // fallback
                            break;
                        }
                    }
                }
            }

    return sb;
}

// One Save action, rendered in the same place in both character detail views.
// It always captures the selected build tab (or the currently active build if
// nothing has been selected). Equipment view additionally preselects its
// currently displayed equipment set; the dialog can still change that choice.
static void RenderBuildShareMenuItems(const AlterEgo::SavedBuild& build,
    const AlterEgo::Character* liveCharacter = nullptr);

// Resolve the same live snapshot regardless of which UI entry point was used.
int ActiveBuildIndex(const AlterEgo::Character& ch) {
    for (int i = 0; i < (int)ch.build_tabs.size(); ++i)
        if (ch.build_tabs[i].is_active) return i;
    return ch.build_tabs.empty() ? -1 : 0;
}
int ActiveEquipmentTab(const AlterEgo::Character& ch) {
    return ch.active_equipment_tab > 0 ? ch.active_equipment_tab : 1;
}
AlterEgo::SavedBuild MakeLiveShareSnapshot(const AlterEgo::Character& ch, int buildIndex, int equipmentTab) {
    if (buildIndex < 0 || buildIndex >= (int)ch.build_tabs.size()) return {};
    const auto& bt = ch.build_tabs[buildIndex];
    const std::string profession = bt.profession.empty() ? ch.profession : bt.profession;
    if (!AlterEgo::GW2API::HasPaletteData(profession))
        AlterEgo::GW2API::FetchProfessionPaletteAsync(profession);
    const std::string link = AlterEgo::GW2API::HasPaletteData(profession)
        ? EncodeBuildTabChatLink(bt) : std::string();
    return CaptureRetrievedBuildSnapshot(ch, bt, equipmentTab, true,
        ch.name + " - " + (bt.name.empty() ? "Tab " + std::to_string(bt.tab) : bt.name),
        AlterEgo::GameMode::PvE, link);
}
// Header and row share the same immutable captured source and export contents.
// Late palette availability can resolve the link without replacing the captured build.
void RenderLiveShareMenuItems(AlterEgo::SavedBuild& snapshot, const AlterEgo::Character* source, int buildIndex){
    if(snapshot.chat_link.empty()&&source&&buildIndex>=0&&buildIndex<static_cast<int>(source->build_tabs.size())){
        const auto& bt=source->build_tabs[buildIndex];
        const auto& profession=bt.profession.empty()?source->profession:bt.profession;
        if(AlterEgo::GW2API::HasPaletteData(profession))snapshot.chat_link=EncodeBuildTabChatLink(bt);
    }
    if(snapshot.chat_link.empty())ImGui::TextDisabled("Build link unavailable: missing or unrepresentable data.");
    RenderBuildShareMenuItems(snapshot,source);
}
void RenderSaveLiveBuildAction(const AlterEgo::Character& ch, AlterEgo::CharacterDetailView::State& characterDetail, int preferredEquipTab, bool stacked, float buttonWidth) {
    // Keep a snapshot for the Share popup so it never accidentally uses a
    // similarly named entry from the saved library.
    static AlterEgo::SavedBuild shareSnapshot;
    static int shareBuildIdx = -1;
    static std::optional<AlterEgo::Character> shareSource;

    const bool hasBuilds = !ch.build_tabs.empty();
    int buildIdx = characterDetail.buildTab;
    if (hasBuilds && (buildIdx < 0 || buildIdx >= static_cast<int>(ch.build_tabs.size()))) {
        buildIdx = 0;
        for (int i = 0; i < static_cast<int>(ch.build_tabs.size()); ++i) {
            if (ch.build_tabs[i].is_active) { buildIdx = i; break; }
        }
        MarkNavigation();characterDetail.buildTab = buildIdx;
    }

    if (!hasBuilds) {
        if(!ch.equipment.empty()) {
            if(RenderActionButton("Save##live_save",ImVec2(buttonWidth,0)))
                OpenSaveLiveBuildDialog(ch,AlterEgo::BuildTemplate{},preferredEquipTab,kSaveEntireEquipmentSet);
            if(ImGui::IsItemHovered())ImGui::SetTooltip("Save retrieved equipment to Library.");
        } else ImGui::TextDisabled("No retrieved build or equipment available.");
        return;
    }

    if (RenderActionButton("Save##live_save", ImVec2(buttonWidth, 0))) {
        OpenSaveLiveBuildDialog(ch, ch.build_tabs[ActiveBuildIndex(ch)], preferredEquipTab);
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Save Current Build + Gear to Library...\n"
            "Save a complete Loadout, equipment set, individual component, or Fashion.");

    if (!stacked) ImGui::SameLine();
    if (RenderActionButton("Share##live_share", ImVec2(buttonWidth, 0))) {
        const int equipTab = preferredEquipTab > 0 ? preferredEquipTab :
            (characterDetail.equipmentTab > 0 ? characterDetail.equipmentTab : ActiveEquipmentTab(ch));
        shareSnapshot = MakeLiveShareSnapshot(ch, buildIdx, equipTab);
        shareSource=ch;
        shareBuildIdx = buildIdx;
        ImGui::OpenPopup("##live_share_menu");
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Share the selected character's retrieved build and equipment, not a saved build.");

    if (ImGui::BeginPopup("##live_share_menu")) {
        RenderLiveShareMenuItems(shareSnapshot,shareSource?&*shareSource:nullptr,shareBuildIdx);
        ImGui::EndPopup();
    }
}

// Saved view/edit share the same evidence policy; live retrieval has
// its own authoritative renderer and never calls this qualification.
static AlterEgo::SkillEdit::SavedStanceBarState RenderSavedStancePosition(const nlohmann::json& data,
    size_t env,size_t position,float size,std::optional<uint32_t> third){
    using namespace AlterEgo;
    namespace SE=SkillEdit;
    using State=SE::SavedStanceBarState;
    const auto projection=SE::ProjectSavedStanceBar(data,third.value_or(0),env,position);
    switch(projection.state){
    case State::Missing:
        ImGui::TextDisabled("Skill configuration not recorded");break;
    case State::Unresolved:
        ImGui::TextDisabled("Configuration unresolved; previous context retained.");break;
    case State::Malformed:
        ImGui::TextDisabled("Unrecognized skill evidence; retained.");break;
    case State::Current:
    case State::Retained:
        ImGui::TextDisabled("%s",projection.state==State::Retained?
            "Original skill evidence (current context unverified)":
            position?"Configured stance skills":projection.nativeEvidence?"Recorded template skills":"Saved stance skills");
        RenderSkillBarPreview(projection.slots,size,env!=0);break;
    case State::InactiveEvidence:{
        const auto pair=SE::JsonCompanionSlots(data.value("legend_codes",nlohmann::json::array()),255);
        std::optional<InactiveLegendContext> current;
        if(third)current=InactiveLegendContext{{{pair.values[0],pair.values[1],*third},
            {pair.values[2],pair.values[3],*third}}};
        RenderInactiveRevenantOrder(*SE::ReadInactivePalettes(data),SE::ReadInactiveLegendContext(data),size,current,env);
        break;
    }}
    return projection.state;
}
void RenderLiveProfessionPairs(const AlterEgo::BuildTemplate& bt);
// Canonical specialization presentation for Characters, Library and native Base Build.
static bool RenderSpecializationChoices(const std::string&,const std::array<uint32_t,3>&,int,uint32_t&);
template<class ChooseSpec,class ChooseTrait>
static void RenderSpecializationGrid(const AlterEgo::SpecLine* lines,const std::string& profession,
        bool editable,ChooseSpec specEdit,ChooseTrait traitEdit){
    std::array<uint32_t,3> ids{};
    for(int i=0;i<3;++i)ids[i]=lines[i].spec_id;
    auto picker=[&](int i){
        if(editable&&ImGui::BeginPopup("##spec_picker")){
            uint32_t next=ids[i];
            if(RenderSpecializationChoices(profession,ids,i,next)){
                if(next!=ids[i])specEdit(i,next);
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    };
    auto nameActions=[&](int i,const std::string& name,ImVec4 color,const std::string& fallback){
        if(editable&&ImGui::IsItemClicked())ImGui::OpenPopup("##spec_picker");
        const bool hovered=ImGui::IsItemHovered();
        if(ImGui::BeginPopupContextItem("##spec_context")){
            CopyNameMenuItem(name);
            if(editable&&ImGui::MenuItem("Clear Specialization"))specEdit(i,0);
            ImGui::EndPopup();
        }
        if(hovered)RenderSpecializationTooltip(name,color,fallback,editable);
    };
    const float iconSz = TRAIT_ICON_SIZE;


    for (int i = 0; i < 3; i++) {
        const auto spec = lines[i];
        ImGui::PushID(i);
        if (spec.spec_id == 0) {
            if(editable){
                if(RenderChipButton("+ Choose specialization",false))ImGui::OpenPopup("##spec_picker");
                picker(i);
            }else ImGui::TextDisabled("(not selected)");
            ImGui::PopID();ImGui::Spacing();continue;
        }

        const auto specInfo = AlterEgo::GW2API::GetSpecInfo(spec.spec_id);
        std::string specName = specInfo ? specInfo->name : ("Spec " + std::to_string(spec.spec_id));
        bool isElite = specInfo ? specInfo->elite : false;
        ImVec4 specColor = isElite ? ImVec4(1.0f, 0.8f, 0.2f, 1.0f) : ImVec4(0.8f, 0.8f, 0.8f, 1.0f);

        const float available=ImGui::GetContentRegionAvail().x;
        const float colW=std::min(iconSz*2.f,std::max(iconSz,(available-SPEC_NAME_BADGE_WIDTH-60.f)/6.f));

        if (specInfo && specInfo->major_traits.size() >= 9 && available>=SPEC_NAME_BADGE_WIDTH+6*iconSz+64.f) {
            ImVec2 specCenter(0, 0);
            ImVec2 minorCenters[3] = {};
            ImVec2 selectedCenters[3] = {};
            bool hasSelected[3] = {false, false, false};

            ImVec2 rowOrigin = ImGui::GetCursorScreenPos();
            float rowW = ImGui::GetContentRegionAvail().x;
            float rowH = iconSz * 3 + ImGui::GetStyle().CellPadding.y * 6;
            ImDrawList* dl = ImGui::GetWindowDrawList();

            // Spec background banner behind the trait grid (panoramic art,
            // native aspect, anchored left, fade to dark on the right).
            if (!specInfo->background_url.empty()) {
                uint32_t bgKey = spec.spec_id + 1000000;
                Texture_t* bgTex = AlterEgo::IconManager::GetOrRequestIcon(bgKey,specInfo->background_url);
                if (bgTex && bgTex->Resource && bgTex->Height > 0) {
                    // Zoom the banner and anchor it to the row's bottom-left.
                    // 15 specs ship with banners whose top ~66% is transparent
                    // (opaque art lives only in the bottom band). Those need a
                    // much higher zoom so the opaque content fills the row;
                    // everyone else gets the standard 1.4x.
                    auto IsTransparentTopSpec = [](uint32_t id) {
                        switch (id) {
                            case 4: case 7: case 11: case 20: case 22:
                            case 28: case 35: case 36: case 44: case 51:
                            case 54: case 68: case 70: case 71: case 72:
                            case 73: case 74: case 75: case 76: case 77:
                            case 78: case 79: case 80: case 81:
                                return true;
                            default:
                                return false;
                        }
                    };
                    const float zoom = IsTransparentTopSpec(spec.spec_id) ? 2.94f : 1.4f;
                    float drawH = rowH * zoom;
                    float scale = drawH / (float)bgTex->Height;
                    float drawW = (float)bgTex->Width * scale;
                    float bannerLeft = rowOrigin.x;
                    float bannerTop  = rowOrigin.y + rowH - drawH;
                    dl->PushClipRect(rowOrigin,
                        ImVec2(rowOrigin.x + rowW, rowOrigin.y + rowH), true);
                    dl->AddImage(bgTex->Resource,
                        ImVec2(bannerLeft, bannerTop),
                        ImVec2(bannerLeft + drawW, bannerTop + drawH),
                        ImVec2(0, 0), ImVec2(1, 1),
                        IM_COL32(255, 255, 255, 200));
                    // Fade-to-dark anchored to where the trait grid begins,
                    // not the banner. Trait icons start just past column 0.
                    float fadeStart = rowOrigin.x + SPEC_NAME_BADGE_WIDTH + 12.0f;
                    float fadeEnd   = rowOrigin.x + SPEC_NAME_BADGE_WIDTH + 72.0f;
                    dl->AddRectFilledMultiColor(
                        ImVec2(fadeStart, rowOrigin.y),
                        ImVec2(fadeEnd,   rowOrigin.y + rowH),
                        IM_COL32(15, 17, 23, 0),   IM_COL32(15, 17, 23, 200),
                        IM_COL32(15, 17, 23, 200), IM_COL32(15, 17, 23, 0));
                    if (fadeEnd < rowOrigin.x + rowW) {
                        dl->AddRectFilled(
                            ImVec2(fadeEnd, rowOrigin.y),
                            ImVec2(rowOrigin.x + rowW, rowOrigin.y + rowH),
                            IM_COL32(15, 17, 23, 200));
                    }
                    dl->PopClipRect();
                }
            }

            // Spec name overlay on the banner's left.
            {
                ImVec2 nameAnchor;
                ImVec2 prevPos = ImGui::GetCursorScreenPos();
                const ImVec2 hitSz = DrawSpecializationNameBadge(
                    dl, specName, specColor, rowOrigin, rowH, nameAnchor);
                ImGui::SetCursorScreenPos(nameAnchor);
                ImGui::InvisibleButton("##specname", hitSz);
                nameActions(i,specName,specColor,specInfo->profession+(isElite?" (Elite)":""));
                if(editable&&ImGui::IsItemHovered())
                    dl->AddRect(nameAnchor,ImVec2(nameAnchor.x+hitSz.x,nameAnchor.y+hitSz.y),IM_COL32(227,196,122,200),2.f);
                ImGui::SetCursorScreenPos(prevPos);
            }

            char outerId[32];
            snprintf(outerId, sizeof(outerId), "##lso_%u", spec.spec_id);
            if (ImGui::BeginTable(outerId, 2,
                    ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX)) {
                ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed,
                    SPEC_NAME_BADGE_WIDTH);
                ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableNextRow();

                ImGui::TableNextColumn();
                ImGui::Dummy(ImVec2(SPEC_NAME_BADGE_WIDTH - 8.0f, rowH - 2.0f));

                ImGui::TableNextColumn();
                char innerId[32];
                snprintf(innerId, sizeof(innerId), "##ltr_%u", spec.spec_id);
                if (ImGui::BeginTable(innerId, 6,
                        ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX)) {
                    for (int c = 0; c < 6; c++)
                        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, colW);

                    for (int row = 0; row < 3; row++) {
                        ImGui::TableNextRow();
                        for (int tier = 0; tier < 3; tier++) {
                            ImGui::TableNextColumn();
                            if (row == 1 && tier < (int)specInfo->minor_traits.size()) {
                                minorCenters[tier] = RenderTraitIcon(
                                    specInfo->minor_traits[tier], true, true, iconSz);
                            }

                            ImGui::TableNextColumn();
                            int majorIdx = tier * 3 + row;
                            uint32_t tid = specInfo->major_traits[majorIdx];
                            const bool selected=AlterEgo::SkillEdit::TraitSelectionMatches(spec.traits[tier],tid,row);
                            bool tClicked=false,clearRequested=false;
                            ImVec2 c=RenderTraitIcon(tid,selected,false,iconSz,editable,&tClicked,editable?&clearRequested:nullptr);
                            if(clearRequested)traitEdit(i,tier,0);
                            else if(tClicked&&!selected)traitEdit(i,tier,static_cast<int>(tid));
                            if (selected) {
                                selectedCenters[tier] = c;
                                hasSelected[tier] = true;
                            }
                        }
                    }
                    ImGui::EndTable();
                }

                ImGui::EndTable();
            }

            ImU32 lineCol = IM_COL32(180, 230, 255, 180);
            float minorR = MINOR_TRAIT_SIZE * 0.5f;
            float majorR = iconSz * 0.5f;
            (void)specCenter;

            auto InsetLine = [](ImVec2 a, ImVec2 b, float rA, float rB, ImVec2& outA, ImVec2& outB) {
                float dx = b.x - a.x, dy = b.y - a.y;
                float len = sqrtf(dx * dx + dy * dy);
                if (len < rA + rB) return false;
                float nx = dx / len, ny = dy / len;
                outA = ImVec2(a.x + nx * rA, a.y + ny * rA);
                outB = ImVec2(b.x - nx * rB, b.y - ny * rB);
                return true;
            };

            // Skip the first connector — the hex spec icon is gone.
            ImVec2 prev;
            float prevR = 0;
            bool havePrev = false;
            for (int tier = 0; tier < 3; tier++) {
                if (minorCenters[tier].x > 0) {
                    if (havePrev) {
                        ImVec2 la, lb;
                        if (InsetLine(prev, minorCenters[tier], prevR, minorR, la, lb))
                            DrawDottedLine(dl, la, lb, lineCol);
                    }
                    prev = minorCenters[tier]; prevR = minorR; havePrev = true;
                }
                if (hasSelected[tier]) {
                    if (havePrev) {
                        ImVec2 la, lb;
                        if (InsetLine(prev, selectedCenters[tier], prevR, majorR, la, lb))
                            DrawDottedLine(dl, la, lb, lineCol);
                    }
                    prev = selectedCenters[tier]; prevR = majorR; havePrev = true;
                }
            }
        }else{
            if(editable){
                RenderChipButton(specName.c_str(),false);
                nameActions(i,specName,specColor,specInfo?specInfo->profession:std::string{});
            }else{
                ImGui::TextColored(specColor,"%s",specName.c_str());
                nameActions(i,specName,specColor,specInfo?specInfo->profession:std::string{});
            }
            if(specInfo&&specInfo->major_traits.size()>=9){
                for(int tier=0;tier<3;++tier){
                    ImGui::PushID(tier);
                    const float size=std::min(iconSz,std::max(12.f,(available-3*ImGui::GetStyle().ItemSpacing.x)/4.f));
                    if(tier<static_cast<int>(specInfo->minor_traits.size()))RenderTraitIcon(specInfo->minor_traits[tier],true,true,size);
                    else ImGui::Dummy(ImVec2(size,size));
                    for(int row=0;row<3;++row){
                        ImGui::SameLine();
                        const auto tid=specInfo->major_traits[tier*3+row];
                        const bool selected=AlterEgo::SkillEdit::TraitSelectionMatches(spec.traits[tier],tid,row);
                        bool clicked=false,clear=false;
                        RenderTraitIcon(tid,selected,false,size,editable,&clicked,editable?&clear:nullptr);
                        if(clear)traitEdit(i,tier,0);
                        else if(clicked&&!selected)traitEdit(i,tier,static_cast<int>(tid));
                    }
                    ImGui::PopID();
                }
            }else ImGui::TextDisabled("Specialization metadata pending");
        }
        for(int tier=0;tier<3;++tier){
            const int value=spec.traits[tier];bool shown=value==0;
            if(specInfo&&specInfo->major_traits.size()>=9)
                for(int row=0;row<3;++row)shown=shown||AlterEgo::SkillEdit::TraitSelectionMatches(value,specInfo->major_traits[tier*3+row],row);
            if(!shown){
                ImGui::PushID(tier);
                ImGui::TextDisabled("Tier %d: recorded trait %d (unresolved)",tier+1,value);
                if(editable&&ImGui::BeginPopupContextItem("##unresolved_trait")){
                    if(ImGui::MenuItem("Clear Trait"))traitEdit(i,tier,0);
                    ImGui::EndPopup();
                }
                ImGui::PopID();
            }
        }
        picker(i);ImGui::PopID();ImGui::Spacing();
    }

}

// Shared environment heading for live, saved and native component skill bars.
static void RenderSkillSectionHeader(bool aquatic) {
    ImGui::Spacing();
    RenderSectionHeader(aquatic?"Aquatic Healing / Utility / Elite":"Terrestrial Healing / Utility / Elite",
        AlterEgo::UI::SectionGold);
}

// --- Build Library helpers ---

// Profession code to name mapping
const char* ProfessionFromCode(uint8_t code) {
    switch (code) {
        case 1: return "Guardian";
        case 2: return "Warrior";
        case 3: return "Engineer";
        case 4: return "Ranger";
        case 5: return "Thief";
        case 6: return "Elementalist";
        case 7: return "Mesmer";
        case 8: return "Necromancer";
        case 9: return "Revenant";
        default: return "Unknown";
    }
}


const char* GameModeLabel(AlterEgo::GameMode m);
// Shared across New, Import, Save and saved-build Edit. Always retain at least one mode.

static bool RenderGameModeSelector(const char* id, std::vector<AlterEgo::GameMode>& chosen, bool wrap=false) {
    static const AlterEgo::GameMode modes[] = {
        AlterEgo::GameMode::PvE, AlterEgo::GameMode::WvW,
        AlterEgo::GameMode::PvP, AlterEgo::GameMode::Raid,
        AlterEgo::GameMode::Fractal, AlterEgo::GameMode::Other
    };
    if (chosen.empty()) chosen.push_back(AlterEgo::GameMode::PvE);
    bool changed = false;
    ImGui::PushID(id);
    for (int i = 0; i < IM_ARRAYSIZE(modes); ++i) {
        const auto mode = modes[i];
        if(i){if(wrap)AlterEgo::UI::SameLineIfActionFits(GameModeLabel(mode));else ImGui::SameLine(0.0f,4.0f);}
        const bool active = std::find(chosen.begin(), chosen.end(), mode) != chosen.end();
        if (RenderChipButton(GameModeLabel(mode), active, ImVec4(0,0,0,0), true)) {
            if (active) {
                if (chosen.size() > 1)
                    chosen.erase(std::remove(chosen.begin(), chosen.end(), mode), chosen.end());
            } else chosen.push_back(mode);
            changed = true;
        }
    }
    ImGui::PopID();
    return changed;
}

static bool GameModeMatchesFilter(const AlterEgo::SavedBuild& build,const std::set<std::string>& filters) {
    return AlterEgo::LibraryFilter::Matches(filters,build.game_modes,build.game_mode,GameModeLabel);
}

const char* GameModeLabel(AlterEgo::GameMode m) {
    switch (m) {
        case AlterEgo::GameMode::PvE:     return "PvE";
        case AlterEgo::GameMode::WvW:     return "WvW";
        case AlterEgo::GameMode::PvP:     return "PvP";
        case AlterEgo::GameMode::Raid:    return "Raid";
        case AlterEgo::GameMode::Fractal: return "Fractal";
        default:                          return "Other";
    }
}

// =========================================================================
// AE2: Compact binary build format — fits in GW2 chat (~130-150 chars)
// =========================================================================
//
// Format (all multi-byte values are little-endian):
//   [0]     uint8   version = 2
//   [1]     uint8   flags: bits 0-2 = game_mode (0-5), bit 3 = has_gear,
//                          bit 4 = has_rune, bit 5 = has_relic
//   [2]     uint8   build_link_len (N)
//   [3..3+N-1]     raw build link bytes (base64 payload of [&...])
//   If has_gear:
//     uint16  gear_mask (bitmask of populated slots, see AE2_SLOT_*)
//     For each set bit in gear_mask (in bit order):
//       uint16  stat_id
//   If has_rune:
//     uint32  rune_id (GW2 item ID)
//   If has_relic:
//     uint32  relic_id (GW2 item ID)
//   For each weapon slot set in gear_mask (bits 6-9):
//     uint32  sigil_id (0 if none)
//     uint16  weapon_type_id (see WeaponTypeId enum)

static const int AE2_SLOT_Helm        = 0;
static const int AE2_SLOT_Shoulders   = 1;
static const int AE2_SLOT_Coat        = 2;
static const int AE2_SLOT_Gloves      = 3;
static const int AE2_SLOT_Leggings    = 4;
static const int AE2_SLOT_Boots       = 5;
static const int AE2_SLOT_WeaponA1    = 6;
static const int AE2_SLOT_WeaponA2    = 7;
static const int AE2_SLOT_WeaponB1    = 8;
static const int AE2_SLOT_WeaponB2    = 9;
static const int AE2_SLOT_Back        = 10;
static const int AE2_SLOT_Accessory1  = 11;
static const int AE2_SLOT_Accessory2  = 12;
static const int AE2_SLOT_Amulet      = 13;
static const int AE2_SLOT_Ring1       = 14;
static const int AE2_SLOT_Ring2       = 15;

static int AE2SlotIndex(const std::string& slot) {
    if (slot == "Helm")        return AE2_SLOT_Helm;
    if (slot == "Shoulders")   return AE2_SLOT_Shoulders;
    if (slot == "Coat")        return AE2_SLOT_Coat;
    if (slot == "Gloves")      return AE2_SLOT_Gloves;
    if (slot == "Leggings")    return AE2_SLOT_Leggings;
    if (slot == "Boots")       return AE2_SLOT_Boots;
    if (slot == "WeaponA1")    return AE2_SLOT_WeaponA1;
    if (slot == "WeaponA2")    return AE2_SLOT_WeaponA2;
    if (slot == "WeaponB1")    return AE2_SLOT_WeaponB1;
    if (slot == "WeaponB2")    return AE2_SLOT_WeaponB2;
    if (slot == "Backpack")    return AE2_SLOT_Back;
    if (slot == "Accessory1")  return AE2_SLOT_Accessory1;
    if (slot == "Accessory2")  return AE2_SLOT_Accessory2;
    if (slot == "Amulet")      return AE2_SLOT_Amulet;
    if (slot == "Ring1")       return AE2_SLOT_Ring1;
    if (slot == "Ring2")       return AE2_SLOT_Ring2;
    return -1;
}

static const char* AE2SlotName(int idx) {
    static const char* names[] = {
        "Helm", "Shoulders", "Coat", "Gloves", "Leggings", "Boots",
        "WeaponA1", "WeaponA2", "WeaponB1", "WeaponB2",
        "Backpack", "Accessory1", "Accessory2", "Amulet", "Ring1", "Ring2"
    };
    if (idx >= 0 && idx < 16) return names[idx];
    return "";
}

static uint16_t WeaponTypeToId(const std::string& wtype) {
    if (wtype == "Axe")        return 5;
    if (wtype == "Longbow")    return 35;
    if (wtype == "Dagger")     return 47;
    if (wtype == "Focus")      return 49;
    if (wtype == "Greatsword") return 50;
    if (wtype == "Hammer")     return 51;
    if (wtype == "Mace")       return 53;
    if (wtype == "Pistol")     return 54;
    if (wtype == "Rifle")      return 85;
    if (wtype == "Scepter")    return 86;
    if (wtype == "Shield")     return 87;
    if (wtype == "Staff")      return 89;
    if (wtype == "Sword")      return 90;
    if (wtype == "Torch")      return 102;
    if (wtype == "Warhorn")    return 103;
    if (wtype == "Shortbow")   return 107;
    if (wtype == "Spear")      return 265;
    return 0;
}

static const char* WeaponTypeFromId(uint16_t id) {
    switch (id) {
        case 5:   return "Axe";
        case 35:  return "Longbow";
        case 47:  return "Dagger";
        case 49:  return "Focus";
        case 50:  return "Greatsword";
        case 51:  return "Hammer";
        case 53:  return "Mace";
        case 54:  return "Pistol";
        case 85:  return "Rifle";
        case 86:  return "Scepter";
        case 87:  return "Shield";
        case 89:  return "Staff";
        case 90:  return "Sword";
        case 102: return "Torch";
        case 103: return "Warhorn";
        case 107: return "Shortbow";
        case 265: return "Spear";
        default:  return "";
    }
}

static void PushU16LE(std::vector<uint8_t>& buf, uint16_t v) {
    buf.push_back(v & 0xFF);
    buf.push_back((v >> 8) & 0xFF);
}

static void PushU32LE(std::vector<uint8_t>& buf, uint32_t v) {
    buf.push_back(v & 0xFF);
    buf.push_back((v >> 8) & 0xFF);
    buf.push_back((v >> 16) & 0xFF);
    buf.push_back((v >> 24) & 0xFF);
}

static uint16_t ReadU16LE(const uint8_t* p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t ReadU32LE(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8)
         | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static std::string ExportBuildToAE2(const AlterEgo::SavedBuild& build) {
    std::vector<uint8_t> buf;

    // Extract raw build link bytes from chat link
    std::string payload;
    if (!AlterEgo::ChatLink::ExtractPayload(build.chat_link, payload))
        return "";
    auto linkBytes = AlterEgo::ChatLink::Base64Decode(payload);
    if (linkBytes.empty()) return "";

    // Resolve relic ID from persistent name→ID cache
    uint32_t relicId = build.relic_id;
    if (relicId == 0 && !build.relic_name.empty())
        relicId = AlterEgo::GW2API::FindItemIdByName(build.relic_name);

    // Resolve rune/sigil IDs — try stored IDs first, then persistent name→ID cache
    uint32_t runeId = build.rune_id;
    if (runeId == 0 && !build.rune_name.empty())
        runeId = AlterEgo::GW2API::FindItemIdByName(build.rune_name);

    std::map<std::string, uint32_t> resolvedSigilIds;
    std::map<std::string, uint32_t> resolvedSigil2Ids;
    for (const auto& [slot, gs] : build.gear) {
        if (slot.find("Weapon") == 0) {
            uint32_t sid = gs.sigil_id;
            if (sid == 0 && !gs.sigil.empty())
                sid = AlterEgo::GW2API::FindItemIdByName(gs.sigil);
            resolvedSigilIds[slot] = sid;
            uint32_t sid2 = gs.sigil2_id;
            if (sid2 == 0 && !gs.sigil2.empty())
                sid2 = AlterEgo::GW2API::FindItemIdByName(gs.sigil2);
            resolvedSigil2Ids[slot] = sid2;
        }
    }

    // Determine flags
    bool hasGear = !build.gear.empty();
    bool hasRune = (runeId != 0);
    bool hasRelic = (relicId != 0);
    uint8_t gameMode = (uint8_t)build.game_mode;
    if (gameMode > 5) gameMode = 0;

    uint8_t flags = (gameMode & 0x07);
    if (hasGear)  flags |= (1 << 3);
    if (hasRune)  flags |= (1 << 4);
    if (hasRelic) flags |= (1 << 5);

    // Header
    buf.push_back(3); // version (3 = added sigil2 per weapon slot)
    buf.push_back(flags);
    buf.push_back((uint8_t)linkBytes.size());
    buf.insert(buf.end(), linkBytes.begin(), linkBytes.end());

    // Gear
    if (hasGear) {
        uint16_t gearMask = 0;
        // First pass: determine which slots are present
        for (const auto& [slot, gs] : build.gear) {
            int idx = AE2SlotIndex(slot);
            if (idx >= 0 && gs.stat_id != 0) gearMask |= (1 << idx);
        }
        PushU16LE(buf, gearMask);

        // Second pass: write stat IDs in bit order
        for (int i = 0; i < 16; i++) {
            if (!(gearMask & (1 << i))) continue;
            const char* slotName = AE2SlotName(i);
            auto it = build.gear.find(slotName);
            uint16_t statId = (it != build.gear.end()) ? (uint16_t)it->second.stat_id : 0;
            PushU16LE(buf, statId);
        }
    }

    // Rune
    if (hasRune) PushU32LE(buf, runeId);

    // Relic
    if (hasRelic) PushU32LE(buf, relicId);

    // Sigils + weapon types — for each weapon slot present in gear_mask
    if (hasGear) {
        for (int i = AE2_SLOT_WeaponA1; i <= AE2_SLOT_WeaponB2; i++) {
            const char* slotName = AE2SlotName(i);
            auto it = build.gear.find(slotName);
            if (it != build.gear.end() && it->second.stat_id != 0) {
                auto sigilIt = resolvedSigilIds.find(slotName);
                uint32_t sigilId = (sigilIt != resolvedSigilIds.end()) ? sigilIt->second : 0;
                PushU32LE(buf, sigilId);
                PushU16LE(buf, WeaponTypeToId(it->second.weapon_type));
                // Second sigil for two-handed weapons
                auto sigil2It = resolvedSigil2Ids.find(slotName);
                uint32_t sigil2Id = (sigil2It != resolvedSigil2Ids.end()) ? sigil2It->second : 0;
                PushU32LE(buf, sigil2Id);
            }
        }
    }

    std::string b64 = AlterEgo::ChatLink::Base64Encode(buf.data(), buf.size());
    return "AE2:" + b64;
}

bool ImportBuildFromAE2(const std::string& ae2code, AlterEgo::SavedBuild& out, std::string& error) {
    if (ae2code.size() < 5 || ae2code.size()>4096 || ae2code.substr(0, 4) != "AE2:") {
        error = "Not an AE2 code.";
        return false;
    }

    auto data = AlterEgo::ChatLink::Base64Decode(ae2code.substr(4));
    if (data.size() < 4) { error = "AE2 code too short."; return false; }

    size_t pos = 0;
    uint8_t version = data[pos++];
    if (version != 2 && version != 3) { error = "Unsupported AE2 version."; return false; }

    uint8_t flags = data[pos++];
    uint8_t gameMode = flags & 0x07;
    bool hasGear  = (flags >> 3) & 1;
    bool hasRune  = (flags >> 4) & 1;
    bool hasRelic = (flags >> 5) & 1;

    uint8_t linkLen = data[pos++];
    if (pos + linkLen > data.size()) { error = "AE2 build link truncated."; return false; }

    // Validate the complete AE2 envelope before any metadata lookup or fetch.
    if (gameMode>5 || (flags&0xC0) || linkLen<2) { error="Invalid AE2 flags or build length."; return false; }
    size_t expected=pos+linkLen;
    if(hasGear){
        if(expected+2>data.size()){error="AE2 gear data truncated.";return false;}
        const auto mask=ReadU16LE(&data[expected]);expected+=2;
        for(int i=0;i<16;++i)if(mask&(1u<<i)){
            expected+=2;
            if(i>=AE2_SLOT_WeaponA1&&i<=AE2_SLOT_WeaponB2)expected+=version>=3?10:6;
        }
    }
    if(hasRune)expected+=4;
    if(hasRelic)expected+=4;
    if(expected!=data.size()){error="AE2 payload length does not match its fields.";return false;}

    // Reconstruct chat link from raw bytes
    std::vector<uint8_t> linkBytes(data.begin() + pos, data.begin() + pos + linkLen);
    pos += linkLen;

    std::string b64 = AlterEgo::ChatLink::Base64Encode(linkBytes.data(), linkBytes.size());
    std::string chatLink = "[&" + b64 + "]";

    // Decode build
    AlterEgo::DecodedBuildLink decoded;
    if (!AlterEgo::ChatLink::DecodeBuild(chatLink, decoded)) {
        error = "Failed to decode build from AE2.";
        return false;
    }

    std::string profession = ProfessionFromCode(decoded.profession);
    if (profession == "Unknown") { error = "Unknown profession in AE2."; return false; }

    // Ensure palette data is available
    if (!AlterEgo::GW2API::HasPaletteData(profession)) {
        AlterEgo::GW2API::FetchProfessionPaletteAsync(profession,true);
        error = "Loading " + profession + " skill data... try again in a moment.";
        return false;
    }

    // Use DecodeBuildLink to populate the SavedBuild
    AlterEgo::GameMode mode = (AlterEgo::GameMode)gameMode;
    std::string buildName = profession; // placeholder, caller should set
    if (!DecodeBuildLink(chatLink, buildName, mode, out)) {
        error = "Failed to decode AE2 build data.";
        return false;
    }

    // Preserve the original AE2 code so we can re-resolve missing data later
    // if the GW2 API was unavailable or rate-limited during this import.
    out.ae2_code = ae2code;
    out.original_ae2_code=ae2code;

    // Parse gear
    if (hasGear) {
        if (pos + 2 > data.size()) { error = "AE2 gear data truncated."; return false; }
        uint16_t gearMask = ReadU16LE(&data[pos]); pos += 2;

        int slotCount = 0;
        for (int i = 0; i < 16; i++) {
            if (gearMask & (1 << i)) slotCount++;
        }
        if (pos + slotCount * 2 > data.size()) { error = "AE2 gear stats truncated."; return false; }

        for (int i = 0; i < 16; i++) {
            if (!(gearMask & (1 << i))) continue;
            uint16_t statId = ReadU16LE(&data[pos]); pos += 2;

            AlterEgo::BuildGearSlot gs;
            gs.slot = AE2SlotName(i);
            gs.stat_id = statId;

            // Resolve stat name from cache
            const auto statInfo = AlterEgo::GW2API::GetItemStatInfo(statId);
            if (statInfo) gs.stat_name = statInfo->name;

            out.gear[gs.slot] = gs;
        }

        // Read rune
        if (hasRune) {
            if (pos + 4 > data.size()) { error = "AE2 rune data truncated."; return false; }
            out.rune_id = ReadU32LE(&data[pos]); pos += 4;
            // Resolve rune name from item cache
            const auto runeInfo = AlterEgo::GW2API::GetItemInfo(out.rune_id);
            if (runeInfo) out.rune_name = runeInfo->name;
        }

        // Read relic
        if (hasRelic) {
            if (pos + 4 > data.size()) { error = "AE2 relic data truncated."; return false; }
            out.relic_id = ReadU32LE(&data[pos]); pos += 4;
            const auto relicInfo = AlterEgo::GW2API::GetItemInfo(out.relic_id);
            if (relicInfo) out.relic_name = relicInfo->name;
        }

        // Read sigils + weapon types for weapon slots
        for (int i = AE2_SLOT_WeaponA1; i <= AE2_SLOT_WeaponB2; i++) {
            if (!(gearMask & (1 << i))) continue;
            size_t needed = (version >= 3) ? 10 : 6; // v3: +4 for sigil2
            if (pos + needed > data.size()) break;
            uint32_t sigilId = ReadU32LE(&data[pos]); pos += 4;
            uint16_t weaponTypeId = ReadU16LE(&data[pos]); pos += 2;
            uint32_t sigil2Id = 0;
            if (version >= 3) { sigil2Id = ReadU32LE(&data[pos]); pos += 4; }
            const char* slotName = AE2SlotName(i);
            auto it = out.gear.find(slotName);
            if (it != out.gear.end()) {
                it->second.sigil_id = sigilId;
                it->second.sigil2_id = sigil2Id;
                const char* wt = WeaponTypeFromId(weaponTypeId);
                if (wt[0]) it->second.weapon_type = wt;
            }
        }

        // Fetch item details for rune/relic/sigils synchronously so names are available
        std::vector<uint32_t> fetchIds;
        if (out.rune_id != 0) fetchIds.push_back(out.rune_id);
        if (out.relic_id != 0) fetchIds.push_back(out.relic_id);
        for (const auto& [slot, gs] : out.gear) {
            if (gs.sigil_id != 0) fetchIds.push_back(gs.sigil_id);
            if (gs.sigil2_id != 0) fetchIds.push_back(gs.sigil2_id);
        }
        if (!fetchIds.empty()) AlterEgo::GW2API::FetchItemDetails(fetchIds);

        // Now resolve names from the cache (after sync fetch) and populate name→ID cache
        if (out.rune_id != 0 && out.rune_name.empty()) {
            const auto runeInfo = AlterEgo::GW2API::GetItemInfo(out.rune_id);
            if (runeInfo) out.rune_name = runeInfo->name;
        }
        if (out.rune_id != 0 && !out.rune_name.empty())
            AlterEgo::GW2API::CacheItemNameId(out.rune_name, out.rune_id);
        if (out.relic_id != 0 && out.relic_name.empty()) {
            const auto relicInfo = AlterEgo::GW2API::GetItemInfo(out.relic_id);
            if (relicInfo) out.relic_name = relicInfo->name;
        }
        if (out.relic_id != 0 && !out.relic_name.empty())
            AlterEgo::GW2API::CacheItemNameId(out.relic_name, out.relic_id);
        for (auto& [slot, gs] : out.gear) {
            if (gs.sigil_id != 0 && gs.sigil.empty()) {
                const auto sigilInfo = AlterEgo::GW2API::GetItemInfo(gs.sigil_id);
                if (sigilInfo) gs.sigil = sigilInfo->name;
            }
            if (gs.sigil_id != 0 && !gs.sigil.empty())
                AlterEgo::GW2API::CacheItemNameId(gs.sigil, gs.sigil_id);
            if (gs.sigil2_id != 0 && gs.sigil2.empty()) {
                const auto sigil2Info = AlterEgo::GW2API::GetItemInfo(gs.sigil2_id);
                if (sigil2Info) gs.sigil2 = sigil2Info->name;
            }
            if (gs.sigil2_id != 0 && !gs.sigil2.empty())
                AlterEgo::GW2API::CacheItemNameId(gs.sigil2, gs.sigil2_id);
        }
        // Set rune name on armor gear slots
        if (!out.rune_name.empty()) {
            const char* armorSlots[] = {"Helm","Shoulders","Coat","Gloves","Leggings","Boots"};
            for (const char* s : armorSlots) {
                auto ait = out.gear.find(s);
                if (ait != out.gear.end()) {
                    ait->second.rune = out.rune_name;
                    ait->second.rune_id = out.rune_id;
                }
            }
        }
    } else {
        // No gear — still parse rune/relic if flags set
        if (hasRune && pos + 4 <= data.size()) {
            out.rune_id = ReadU32LE(&data[pos]); pos += 4;
        }
        if (hasRelic && pos + 4 <= data.size()) {
            out.relic_id = ReadU32LE(&data[pos]); pos += 4;
        }
    }

    return true;
}

static AlterEgo::GameMode GameModeFromLabel(const std::string& label) {
    if (label == "PvE")     return AlterEgo::GameMode::PvE;
    if (label == "WvW")     return AlterEgo::GameMode::WvW;
    if (label == "PvP")     return AlterEgo::GameMode::PvP;
    if (label == "Raid")    return AlterEgo::GameMode::Raid;
    if (label == "Fractal") return AlterEgo::GameMode::Fractal;
    return AlterEgo::GameMode::Other;
}

// ---- Mobile relay import ----

static bool IsRelayCode(const std::string& s) {
    return AlterEgo::BuildRelay::AcceptsCode(s);
}

// Cache the last relay response so a retry (e.g. waiting for palette data) doesn't
// consume another single-use code.
static std::string g_RelayCache_Code;
static std::string g_RelayCache_Body;

static bool ImportBuildFromRelay(const std::string& code, AlterEgo::SavedBuild& out, std::string& error) {
    if constexpr (!AlterEgo::BuildRelay::Enabled) {
        error = "Not a recognized build or wardrobe format.";
        return false;
    }
    // Defense in depth: callers validate via IsRelayCode, but reject anything
    // unexpected here too before splicing it into the URL.
    if (!IsRelayCode(code)) {
        error = "Invalid code format.";
        return false;
    }

    std::string body;

    // Use cached response if this is a retry for the same code
    if (code == g_RelayCache_Code && !g_RelayCache_Body.empty()) {
        body = g_RelayCache_Body;
    } else {
        std::string url = "https://pie.rocks.cc/relay.php?code=" + code;
        std::string headers = "X-App-Secret: ae-relay-v1\r\n";
        auto resp = Skinventory::HttpClient::GetEx(url, headers);

        if (resp.status_code == 0) {
            error = "Network error — could not reach relay server.";
            return false;
        }
        if (resp.status_code == 400) { error = "Invalid code format."; return false; }
        if (resp.status_code == 403) { error = "Relay server rejected the request."; return false; }
        if (resp.status_code == 404) { error = "Code not found or expired."; return false; }
        if (resp.status_code != 200) {
            error = "Relay error (HTTP " + std::to_string(resp.status_code) + ")";
            return false;
        }

        body = resp.body;
        // Cache for potential retry
        g_RelayCache_Code = code;
        g_RelayCache_Body = body;
    }

    try {
        auto j = AlterEgo::Untrusted::Parse(body,AlterEgo::Untrusted::Library);

        std::string name = j.value("name", "Mobile Build");
        std::string profession = j.value("profession", "");
        std::string gameMode = j.value("gameMode", "PvE");
        std::string chatLink = j.value("chatLink", "");

        if (chatLink.empty()) {
            error = "Relay response missing chat link.";
            return false;
        }

        // Need palette data to resolve skills — kick off async fetch and ask user to retry
        if (!profession.empty() && !AlterEgo::GW2API::HasPaletteData(profession)) {
            AlterEgo::GW2API::FetchProfessionPaletteAsync(profession,true);
            error = "Loading " + profession + " skill data... click Import again in a moment.";
            return false;
        }

        AlterEgo::GameMode mode = GameModeFromLabel(gameMode);
        if (!DecodeBuildLink(chatLink, name, mode, out)) {
            error = "Failed to decode build from relay.";
            return false;
        }

        // Parse gear from gearJson (JSON string within the response)
        std::string gearJsonStr = j.value("gearJson", "");
        if (!gearJsonStr.empty()) {
            try {
                auto gj = nlohmann::json::parse(gearJsonStr);

                if (gj.contains("slots") && gj["slots"].is_object()) {
                    for (auto& [slot, slotData] : gj["slots"].items()) {
                        AlterEgo::BuildGearSlot gs;
                        gs.slot = slot;
                        gs.stat_id = slotData.value("statId", 0u);
                        gs.stat_name = slotData.value("statName", "");
                        gs.weapon_type = slotData.value("weaponType", "");
                        gs.sigil_id = slotData.value("sigilId", 0u);
                        gs.sigil2_id = slotData.value("sigil2Id", 0u);
                        gs.rune_id = slotData.value("runeId", 0u);
                        out.gear[slot] = gs;
                    }
                }

                // Top-level rune/relic
                out.rune_name = gj.value("rune", "");
                out.rune_id = gj.value("runeId", 0u);
                out.relic_name = gj.value("relic", "");
                out.relic_id = gj.value("relicId", 0u);

                // Fetch item details for rune/relic/sigils so names resolve
                std::vector<uint32_t> fetchIds;
                if (out.rune_id != 0) fetchIds.push_back(out.rune_id);
                if (out.relic_id != 0) fetchIds.push_back(out.relic_id);
                for (const auto& [slot, gs] : out.gear) {
                    if (gs.sigil_id != 0) fetchIds.push_back(gs.sigil_id);
                    if (gs.sigil2_id != 0) fetchIds.push_back(gs.sigil2_id);
                }
                if (!fetchIds.empty()) AlterEgo::GW2API::FetchItemDetails(fetchIds);

                // Resolve names and populate name→ID cache
                if (out.rune_id != 0 && out.rune_name.empty()) {
                    const auto info = AlterEgo::GW2API::GetItemInfo(out.rune_id);
                    if (info) out.rune_name = info->name;
                }
                if (out.rune_id != 0 && !out.rune_name.empty())
                    AlterEgo::GW2API::CacheItemNameId(out.rune_name, out.rune_id);
                if (out.relic_id != 0 && out.relic_name.empty()) {
                    const auto info = AlterEgo::GW2API::GetItemInfo(out.relic_id);
                    if (info) out.relic_name = info->name;
                }
                if (out.relic_id != 0 && !out.relic_name.empty())
                    AlterEgo::GW2API::CacheItemNameId(out.relic_name, out.relic_id);
                for (auto& [slot, gs] : out.gear) {
                    if (gs.sigil_id != 0 && gs.sigil.empty()) {
                        const auto info = AlterEgo::GW2API::GetItemInfo(gs.sigil_id);
                        if (info) gs.sigil = info->name;
                    }
                    if (gs.sigil_id != 0 && !gs.sigil.empty())
                        AlterEgo::GW2API::CacheItemNameId(gs.sigil, gs.sigil_id);
                    if (gs.sigil2_id != 0 && gs.sigil2.empty()) {
                        const auto info = AlterEgo::GW2API::GetItemInfo(gs.sigil2_id);
                        if (info) gs.sigil2 = info->name;
                    }
                    if (gs.sigil2_id != 0 && !gs.sigil2.empty())
                        AlterEgo::GW2API::CacheItemNameId(gs.sigil2, gs.sigil2_id);
                }

                // Set rune name on armor gear slots
                if (!out.rune_name.empty()) {
                    const char* armorSlots[] = {"Helm","Shoulders","Coat","Gloves","Leggings","Boots"};
                    for (const char* s : armorSlots) {
                        auto ait = out.gear.find(s);
                        if (ait != out.gear.end()) {
                            ait->second.rune = out.rune_name;
                            ait->second.rune_id = out.rune_id;
                        }
                    }
                }
            } catch (...) {
                // Gear parsing failed — build still usable without gear
            }
        }

        // Clear cache on successful import
        g_RelayCache_Code.clear();
        g_RelayCache_Body.clear();

        return true;
    } catch (const std::exception& e) {
        error = std::string("Failed to parse relay response: ") + e.what();
        return false;
    }
}

// Send a saved build to the relay server, returning the 4-char code or an error.
static void SendBuildToRelay(const AlterEgo::SavedBuild& build) {
    if constexpr (!AlterEgo::BuildRelay::Enabled) return;
    g_RelaySending = true;
    g_RelayResultCode.clear();
    g_RelayResultError.clear();

    AlterEgo::Background::Workers().Launch([build]() {
        // Build the buildJson string (matches mobile app schema)
        nlohmann::json bj;
        {
            nlohmann::json specs = nlohmann::json::array();
            for (int i = 0; i < 3; i++) {
                if (build.specializations[i].spec_id == 0) continue;
                nlohmann::json s;
                s["specId"] = build.specializations[i].spec_id;
                nlohmann::json traits = nlohmann::json::array();
                for (int t = 0; t < 3; t++)
                    traits.push_back(build.specializations[i].traits[t]);
                s["selectedTraitIds"] = traits;
                specs.push_back(s);
            }
            bj["specializations"] = specs;

            // Skills: reverse-resolve to palette IDs for mobile app compatibility
            auto toPalette = [&](uint32_t skill_id) -> int {
                if (skill_id == 0) return 0;
                uint16_t p = AlterEgo::GW2API::GetPaletteIdFromSkill(build.profession, skill_id);
                return (p != 0) ? (int)p : (int)skill_id;
            };
            bj["healSkillId"] = toPalette(build.terrestrial_skills.heal);
            nlohmann::json utils = nlohmann::json::array();
            for (int i = 0; i < 3; i++)
                utils.push_back(toPalette(build.terrestrial_skills.utilities[i]));
            bj["utilitySkillIds"] = utils;
            bj["eliteSkillId"] = toPalette(build.terrestrial_skills.elite);
        }

        // Build the gearJson string (matches mobile app schema)
        nlohmann::json gj;
        {
            nlohmann::json slots = nlohmann::json::object();
            for (const auto& [slot, gs] : build.gear) {
                nlohmann::json s;
                if (gs.stat_id != 0) s["statId"] = gs.stat_id;
                if (!gs.stat_name.empty()) s["statName"] = gs.stat_name;
                if (!gs.weapon_type.empty()) s["weaponType"] = gs.weapon_type;
                if (gs.sigil_id != 0) s["sigilId"] = gs.sigil_id;
                if (gs.sigil2_id != 0) s["sigil2Id"] = gs.sigil2_id;
                if (gs.rune_id != 0) s["runeId"] = gs.rune_id;
                if (!s.empty()) slots[slot] = s;
            }
            gj["slots"] = slots;
            if (!build.rune_name.empty()) gj["rune"] = build.rune_name;
            if (build.rune_id != 0) gj["runeId"] = build.rune_id;
            if (!build.relic_name.empty()) gj["relic"] = build.relic_name;
            if (build.relic_id != 0) gj["relicId"] = build.relic_id;
        }

        // Assemble relay payload
        nlohmann::json payload;
        payload["name"] = build.name;
        payload["profession"] = build.profession;
        payload["gameMode"] = GameModeLabel(build.game_mode);
        payload["chatLink"] = build.chat_link;
        payload["buildJson"] = bj.dump();
        payload["gearJson"] = gj.dump();

        std::string url = "https://pie.rocks.cc/relay.php";
        std::string headers = "X-App-Secret: ae-relay-v1\r\n";
        auto resp = Skinventory::HttpClient::PostJson(url, payload.dump(), headers);

        if (resp.status_code == 200) {
            try {
                auto r = AlterEgo::Untrusted::Parse(resp.body,AlterEgo::Untrusted::Clipboard);
                std::string code = r.value("code", "");
                if (!code.empty()) {
                    g_RelayResultCode = code;
                } else {
                    g_RelayResultError = "Server returned no code.";
                }
            } catch (...) {
                g_RelayResultError = "Failed to parse server response.";
            }
        } else if (resp.status_code == 0) {
            g_RelayResultError = "Network error — could not reach relay server.";
        } else if (resp.status_code == 429) {
            g_RelayResultError = "Rate limited — try again in a minute.";
        } else if (resp.status_code == 413) {
            g_RelayResultError = "Build data too large to send.";
        } else {
            g_RelayResultError = "Relay error (HTTP " + std::to_string(resp.status_code) + ")";
        }
        g_RelaySending = false;
    }, [] { g_RelayResultError = "Relay request interrupted."; g_RelaySending = false; });
}

// Both saved-library builds and retrieved character snapshots share the same
// export actions. The caller owns the popup and supplies the exact build data.
static void RenderBuildShareMenuItems(const AlterEgo::SavedBuild& build,
    const AlterEgo::Character* liveCharacter) {
                if(build.profession=="Revenant"&&(AlterEgo::SkillEdit::HasManualSecondStance(build.rev_stance_source)||
                    build.rev_stance_source.contains("rev_stance_archive"))){
                    ImGui::TextDisabled("GW2 / AE2 codes omit second stance heal/elite and archived contexts.");
                    ImGui::TextDisabled("Use native Loadout export to preserve the full configuration.");
                }
                if(!liveCharacter&&!build.original_chat_link.empty()&&build.original_chat_link!=build.chat_link){
                    AlterEgo::DecodedBuildLink original{};
                    if(AlterEgo::ChatLink::DecodeBuild(build.original_chat_link,original)&&
                       build.profession==AlterEgo::ChatLink::ProfessionName(original.profession)){
                        ImGui::TextDisabled("Original imported packet may differ from this Loadout.");
                        CopyNativeLinkMenuItem(build.original_chat_link,"Copy Original Imported Build Link");
                        ImGui::Separator();
                    }
                }
                if (AlterEgo::UI::MenuAction("Copy build-only chat link",AlterEgo::UI::MenuIcon::Link,!build.chat_link.empty())) {
                    CopyToClipboard(build.chat_link);
                    if (APIDefs) APIDefs->GUI_SendAlert("Build link copied to clipboard!");
                }
                if (AlterEgo::UI::MenuAction("Copy entire build + equipment code",AlterEgo::UI::MenuIcon::Copy,!build.chat_link.empty())) {
                    std::string ae2 = ExportBuildToAE2(build);
                    if (!ae2.empty()) {
                        CopyToClipboard(ae2);
                        char info[196];
                        snprintf(info, sizeof(info), "Build code copied to clipboard (%d chars). Paste in GW2 chat to share!", (int)ae2.size());
                        if (APIDefs) APIDefs->GUI_SendAlert(info);
                    } else {
                        if (APIDefs) APIDefs->GUI_SendAlert("Failed to generate build code. Build may be missing a chat link.");
                    }
                }
                if (liveCharacter) {
                    if (AlterEgo::UI::MenuAction("Copy active fashion chat link",AlterEgo::UI::MenuIcon::Link)) {
                        // "Active Fashion" is always the active in-game tab,
                        // independent of the equipment tab being viewed.
                        const int tab = liveCharacter->active_equipment_tab > 0
                            ? liveCharacter->active_equipment_tab : 1;
                        const std::string link = BuildWardrobeLink(*liveCharacter, tab);
                        if (!link.empty()) {
                            CopyToClipboard(link);
                            if (APIDefs) APIDefs->GUI_SendAlert("Active fashion chat link copied.");
                        } else if (APIDefs) APIDefs->GUI_SendAlert("Fashion link unavailable; refresh character data.");
                    }
                }
                if constexpr (AlterEgo::BuildRelay::Enabled) {
                    if (!g_RelaySending && AlterEgo::UI::MenuAction("Share complete build via one-time code",AlterEgo::UI::MenuIcon::Share,!build.chat_link.empty())) {
                        if (build.chat_link.empty()) {
                            if (APIDefs) APIDefs->GUI_SendAlert("Cannot send: build has no chat link.");
                        } else {
                            SendBuildToRelay(build);
                        }
                    }
                    if (g_RelaySending) {
                        ImGui::TextColored(ImVec4(0.6f, 0.6f, 0.6f, 1.0f), "Sending...");
                    }
                }
 }

// Returns true if input is a shared build (AE2, chat link, or relay code)
// On success, populates 'out' with the imported build
static bool ImportSharedBuild(const std::string& input, AlterEgo::SavedBuild& out, std::string& error) {
    // AE2 compact binary format
    if (input.size() > 4 && input.substr(0, 4) == "AE2:") {
        return ImportBuildFromAE2(input, out, error);
    }
    // 4-character alphanumeric code — mobile relay import
    if (AlterEgo::BuildRelay::HasCodeShape(input)) {
        if (IsRelayCode(input)) return ImportBuildFromRelay(input, out, error);
        error = "Not a recognized build or wardrobe format.";
        return false;
    }
    // Chat link
    if (input.size() > 4 && input[0] == '[' && input[1] == '&') {
        std::string name = "Imported Build";
        AlterEgo::GameMode mode = AlterEgo::GameMode::PvE;
        // Detect profession for palette data
        AlterEgo::DecodedBuildLink peek;
        if (AlterEgo::ChatLink::DecodeBuild(input, peek)) {
            std::string prof = ProfessionFromCode(peek.profession);
            if (!prof.empty() && prof != "Unknown" && !AlterEgo::GW2API::HasPaletteData(prof)) {
                AlterEgo::GW2API::FetchProfessionPaletteAsync(prof,true);
                error = "Loading " + prof + " skill data... try again in a moment.";
                return false;
            }
        }
        if (!DecodeBuildLink(input, name, mode, out)) {
            error = "Failed to decode build chat link.";
            return false;
        }
        return true;
    }
    return false; // Not a recognized format
}

// Explicit external imports share the same admission and commit-result check.
// Capture and ordinary Library creation continue to use AddSavedBuild directly.
int SaveImportedBuild(AlterEgo::SavedBuild build, std::string& error) {
    error.clear();
    if(!AlterEgo::Composable::ValidateImportedProfession(build.profession,error))return -1;
    const int idx=AlterEgo::GW2API::AddSavedBuild(std::move(build));
    if(idx<0)error="Could not save imported build.";
    return idx;
}

// Decode a build chat link and create a SavedBuild
bool DecodeBuildLink(const std::string& link, const std::string& name, AlterEgo::GameMode mode, AlterEgo::SavedBuild& out) {
    AlterEgo::DecodedBuildLink decoded;
    if (!AlterEgo::ChatLink::DecodeBuild(link, decoded)) return false;

    std::string profession = ProfessionFromCode(decoded.profession);
    if (profession == "Unknown") return false;

    out.name = name;
    out.chat_link = link;
    out.original_chat_link=link;
    out.profession = profession;
    out.game_mode = mode;

    // Copy specializations — trait choices stored as indices (1=top, 2=mid, 3=bot)
    // Need to resolve to actual trait IDs using spec info
    for (int i = 0; i < 3; i++) {
        out.specializations[i].spec_id = decoded.specs[i].spec_id;
        // Store trait choices temporarily as indices; resolve to trait IDs below
        out.specializations[i].traits[0] = 0;
        out.specializations[i].traits[1] = 0;
        out.specializations[i].traits[2] = 0;
    }

    // Resolve trait choices to trait IDs using spec cache
    for (int i = 0; i < 3; i++) {
        if (decoded.specs[i].spec_id == 0) continue;
        const auto specInfo = AlterEgo::GW2API::GetSpecInfo(decoded.specs[i].spec_id);
        if (specInfo && specInfo->major_traits.size() >= 9) {
            for (int tier = 0; tier < 3; tier++) {
                uint8_t choice = decoded.specs[i].traits[tier]; // 1=top, 2=mid, 3=bot
                if (choice >= 1 && choice <= 3) {
                    int majorIdx = tier * 3 + (choice - 1);
                    out.specializations[i].traits[tier] = (int)specInfo->major_traits[majorIdx];
                }
            }
        } else {
            // Spec info not loaded yet — store choice indices negated as placeholder
            for (int tier = 0; tier < 3; tier++) {
                out.specializations[i].traits[tier] = -(int)decoded.specs[i].traits[tier];
            }
        }
    }

    // Preserve the exact original Revenant palette per physical slot.
    // The catalog may not yet resolve a contextual alias; never substitute
    // a skill from an unrelated legend just because its palette matches.
    out.rev_active_palettes=AlterEgo::RecordRevenantActivePalettes(decoded,
        AlterEgo::GW2API::ResolveContextualRevenantPalette);
    auto resolveSkill = [&](uint16_t palette,int env,int slot) -> uint32_t {
        if(!palette)return 0;
        if(profession=="Revenant")
            return out.rev_active_palettes?(*out.rev_active_palettes)[env*5+slot][1]:0;
        return AlterEgo::GW2API::GetSkillIdFromPalette(profession,palette);
    };
    auto bar=[&](AlterEgo::SkillBar& target,const uint16_t (&palettes)[5],int env){
        target.heal=resolveSkill(palettes[0],env,0);
        for(int i=0;i<3;++i)target.utilities[i]=resolveSkill(palettes[i+1],env,i+1);
        target.elite=resolveSkill(palettes[4],env,4);
    };
    bar(out.terrestrial_skills,decoded.terrestrial_skills,0);
    bar(out.aquatic_skills,decoded.aquatic_skills,1);

    // Pets (Ranger)
    out.pets.terrestrial[0] = decoded.pets[0];
    out.pets.terrestrial[1] = decoded.pets[1];
    out.pets.aquatic[0] = decoded.pets[2];
    out.pets.aquatic[1] = decoded.pets[3];

    // Legends (Revenant)
    for (int i = 0; i < 4; i++)
        out.legend_codes[i] = decoded.legends[i];
    out.pets_recorded=decoded.profession==AlterEgo::PROF_RANGER&&decoded.companion_choices_known;
    out.legends_recorded=decoded.profession==AlterEgo::PROF_REVENANT&&decoded.companion_choices_known;
    out.inactive_rev_skills=AlterEgo::RecordedInactiveLegendPalettes(decoded);
    out.rev_inactive_context=AlterEgo::RecordedInactiveLegendContext(decoded);

    // Weapons
    out.weapons.clear();
    for (auto w : decoded.weapons)
        out.weapons.push_back((uint32_t)w);

    return true;
}

// Saved previews and selected Compare inputs share the public reference owners.
// Demand aquatic IDs first so a duplicate terrestrial ID cannot mask incomplete
// environment evidence. Neither raw palette values nor unknown slots are IDs.
template<class Build>
static void DemandBuildMetadataFor(const Build& build){
    using namespace AlterEgo;
    GW2API::FetchSpecDetailsAsync({build.specializations[0].spec_id,build.specializations[1].spec_id,build.specializations[2].spec_id});
    DemandSkillBarMetadata(SkillEdit::DisplayBar(build.aquatic_skills),true);
    DemandSkillBarMetadata(SkillEdit::DisplayBar(build.terrestrial_skills),false);
    GW2API::FetchProfessionInfoAsync(build.profession);
}
void DemandBuildReferenceMetadata(const AlterEgo::BuildTemplate& build){
    using namespace AlterEgo;
    GW2API::FetchSpecDetailsAsync({build.specializations[0].spec_id,build.specializations[1].spec_id,build.specializations[2].spec_id});
    DemandSkillBarMetadata(GW2API::ProjectLiveSkills(build,true).slots,true);
    DemandSkillBarMetadata(GW2API::ProjectLiveSkills(build,false).slots,false);
    GW2API::FetchProfessionInfoAsync(build.profession);
    if(build.profession=="Revenant")GW2API::FetchLegendsAsync();
}
static void FetchDetailsForSavedBuild(const AlterEgo::SavedBuild& build){
    DemandBuildMetadataFor(build);
}
void DemandSavedGearMetadata(const AlterEgo::SavedBuild& build){
    std::vector<uint32_t> ids{build.rune_id,build.relic_id},stats;
    for(const auto& inf:build.infusion_totals)if(inf.item_id)ids.push_back(inf.item_id);
    for(const auto& entry:build.gear){
        const auto& gear=entry.second;
        if(gear.stat_id)stats.push_back(gear.stat_id);
        for(auto id:{gear.item_id,gear.rune_id,gear.sigil_id,gear.sigil2_id})if(id)ids.push_back(id);
        for(auto id:gear.infusion_ids)if(id)ids.push_back(id);
    }
    AlterEgo::GW2API::FetchItemDetailsAsync(ids);
    if(!stats.empty())AlterEgo::GW2API::FetchItemStatDetailsAsync(stats);
}

// Render a skill icon with tooltip
void RenderSkillIcon(uint32_t skill_id, float size) {
    RenderSkillIconCore(skill_id, size, false);
}

// =========================================================================
// Gear Customization Helpers
// =========================================================================

// Friendly attribute name mapping
static const char* FriendlyAttrName(const std::string& attr) {return AlterEgo::UI::FriendlyAttribute(attr);}

// Curated rune list (name + item_id (offline bootstrap only)). IDs from GW2 API.
struct RuneEntry { const char* name; uint32_t item_id; };
static const RuneEntry RUNE_LIST[] = {
    {"Superior Rune of the Scholar",      91595},
    {"Superior Rune of the Eagle",        91433},
    {"Superior Rune of Strength",         91423},
    {"Superior Rune of the Dragonhunter", 91432},
    {"Superior Rune of the Berserker",    91397},
    {"Superior Rune of the Thief",        91579},
    {"Superior Rune of the Firebrand",    91538},
    {"Superior Rune of Balthazar",        91513},
    {"Superior Rune of the Trapper",      91508},
    {"Superior Rune of the Afflicted",    91460},
    {"Superior Rune of Tormenting",       91516},
    {"Superior Rune of the Tempest",      91583},
    {"Superior Rune of Surging",          91591},
    {"Superior Rune of the Pack",         91592},
    {"Superior Rune of Vampirism",        91545},
    {"Superior Rune of the Monk",         91501},
    {"Superior Rune of the Water",        91518},
    {"Superior Rune of Durability",       91444},
    {"Superior Rune of the Defender",     91404},
    {"Superior Rune of the Traveler",     91485},
    {"Superior Rune of the Rebirth",      91627},
    {"Superior Rune of the Nightmare",    91410},
    {"Superior Rune of Thorns",           91381},
    {"Superior Rune of the Citadel",      91588},
    {"Superior Rune of Fireworks",        91482},
    {"Superior Rune of the Grove",        91475},
    {"Superior Rune of Sanctuary",        91605},
    {"Superior Rune of Snowfall",         91512},
    {"Superior Rune of the Sunless",      91515},
    {"Superior Rune of Resistance",       91411},
    {"Superior Rune of the Weaver",       91451},
    {"Superior Rune of Scavenging",       91553},
    {"Superior Rune of Antitoxin",        91641},
    {"Superior Rune of the Aristocracy",  91602},
    {"Superior Rune of Rage",             91503},
    // --- Additional runes ---
    {"Superior Rune of Melandru",         24771},
    {"Superior Rune of the Chronomancer", 73399},
    {"Superior Rune of Hoelbrak",         24729},
    {"Superior Rune of Divinity",         24732},
    {"Superior Rune of Dwayna",           24768},
    {"Superior Rune of the Undead",       24757},
    {"Superior Rune of the Ogre",         24756},
    {"Superior Rune of Altruism",         38206},
    {"Superior Rune of the Warrior",      24821},
    {"Superior Rune of the Engineer",     24812},
    {"Superior Rune of Grenth",           24779},
    {"Superior Rune of the Herald",       76100},
    {"Superior Rune of the Dolyak",       24699},
    {"Superior Rune of the Ranger",       24815},
    {"Superior Rune of Leadership",       70600},
    // --- Remaining superior runes ---
    {"Superior Rune of Evasion",          67344},
    {"Superior Rune of Exuberance",       44951},
    {"Superior Rune of Infiltration",     24703},
    {"Superior Rune of Lyssa",            24776},
    {"Superior Rune of Mercy",            24708},
    {"Superior Rune of Nature's Bounty",  81091},
    {"Superior Rune of Orr",              24860},
    {"Superior Rune of Perplexity",       44957},
    {"Superior Rune of Radiance",         67342},
    {"Superior Rune of Rata Sum",         24726},
    {"Superior Rune of Speed",            24720},
    {"Superior Rune of Svanir",           24794},
    {"Superior Rune of the Adventurer",   24830},
    {"Superior Rune of the Air",          24750},
    {"Superior Rune of the Baelfire",     24854},
    {"Superior Rune of the Brawler",      24833},
    {"Superior Rune of the Cavalier",     83367},
    {"Superior Rune of the Centaur",      24788},
    {"Superior Rune of the Daredevil",    72852},
    {"Superior Rune of the Deadeye",      82791},
    {"Superior Rune of the Druid",        70450},
    {"Superior Rune of the Earth",        24744},
    {"Superior Rune of the Elementalist", 24800},
    {"Superior Rune of the Fire",         24747},
    {"Superior Rune of the Flame Legion", 24797},
    {"Superior Rune of the Flock",        24696},
    {"Superior Rune of the Forgeman",     24851},
    {"Superior Rune of the Golemancer",   24785},
    {"Superior Rune of the Guardian",     24824},
    {"Superior Rune of the Holosmith",    82633},
    {"Superior Rune of the Ice",          24753},
    {"Superior Rune of the Krait",        24762},
    {"Superior Rune of the Lich",         24688},
    {"Superior Rune of the Mad King",     36044},
    {"Superior Rune of the Mesmer",       24803},
    {"Superior Rune of the Mirage",       84127},
    {"Superior Rune of the Necromancer",  24806},
    {"Superior Rune of the Privateer",    24782},
    {"Superior Rune of the Reaper",       70829},
    {"Superior Rune of the Renegade",     83502},
    {"Superior Rune of the Revenant",     69370},
    {"Superior Rune of the Scourge",      83663},
    {"Superior Rune of the Scrapper",     71276},
    {"Superior Rune of the Soulbeast",    83964},
    {"Superior Rune of the Spellbreaker", 84749},
    {"Superior Rune of the Stars",        85713},
    {"Superior Rune of the Trooper",      24827},
    {"Superior Rune of the Wurm",         24791},
    {"Superior Rune of the Zephyrite",    88118},
};
static const int RUNE_COUNT = sizeof(RUNE_LIST) / sizeof(RUNE_LIST[0]);

// Curated sigil list (name + item_id (offline bootstrap only)). IDs from GW2 API.
struct SigilEntry { const char* name; uint32_t item_id; };
static const SigilEntry SIGIL_LIST[] = {
    {"Superior Sigil of Force",           91439},
    {"Superior Sigil of Impact",          91405},
    {"Superior Sigil of Accuracy",        91607},
    {"Superior Sigil of the Night",       91389},
    {"Superior Sigil of Undead Slaying",  91524},
    {"Superior Sigil of Demon Slaying",   91431},
    {"Superior Sigil of Air",             91520},
    {"Superior Sigil of Fire",            91559},
    {"Superior Sigil of Earth",           91531},
    {"Superior Sigil of Geomancy",        91552},
    {"Superior Sigil of Doom",            91480},
    {"Superior Sigil of Torment",         91412},
    {"Superior Sigil of Malice",          91478},
    {"Superior Sigil of Smoldering",      91488},
    {"Superior Sigil of Venom",           91532},
    {"Superior Sigil of Agony",           91534},
    {"Superior Sigil of Bursting",        91416},
    {"Superior Sigil of Concentration",   91473},
    {"Superior Sigil of Transference",    91448},
    {"Superior Sigil of Renewal",         91400},
    {"Superior Sigil of Blood",           91604},
    {"Superior Sigil of Strength",        91561},
    {"Superior Sigil of Severance",       91499},
    {"Superior Sigil of Energy",          91441},
    {"Superior Sigil of Paralyzation",    91398},
    {"Superior Sigil of Absorption",      91589},
    {"Superior Sigil of Cleansing",       91548},
    {"Superior Sigil of Draining",        91544},
    {"Superior Sigil of Demons",          91388},
    {"Superior Sigil of Serpent Slaying", 91456},
    // --- Additional sigils ---
    {"Superior Sigil of Battle",          24601},
    {"Superior Sigil of Vision",          24600},
    {"Superior Sigil of Hydromancy",      24597},
    {"Superior Sigil of Nullification",   24572},
    {"Superior Sigil of Bloodlust",       24575},
    {"Superior Sigil of Corruption",      24578},
    {"Superior Sigil of Ice",             24555},
    {"Superior Sigil of Chilling",        24630},
    {"Superior Sigil of Leeching",        24599},
    {"Superior Sigil of Celerity",        24865},
    // --- Remaining superior sigils ---
    {"Superior Sigil of Agility",         72092},
    {"Superior Sigil of Benevolence",     24584},
    {"Superior Sigil of Blight",          67913},
    {"Superior Sigil of Bounty",          81045},
    {"Superior Sigil of Centaur Slaying", 24645},
    {"Superior Sigil of Cruelty",         67341},
    {"Superior Sigil of Debility",        24636},
    {"Superior Sigil of Destroyer Slaying",24654},
    {"Superior Sigil of Dreams",          24681},
    {"Superior Sigil of Elemental Slaying",24661},
    {"Superior Sigil of Frailty",         24567},
    {"Superior Sigil of Frenzy",          82876},
    {"Superior Sigil of Generosity",      38294},
    {"Superior Sigil of Ghost Slaying",   24809},
    {"Superior Sigil of Grawl Slaying",   24648},
    {"Superior Sigil of Hobbling",        24627},
    {"Superior Sigil of Hologram Slaying",91339},
    {"Superior Sigil of Icebrood Slaying",24651},
    {"Superior Sigil of Incapacitation",  67343},
    {"Superior Sigil of Justice",         24678},
    {"Superior Sigil of Karka Slaying",   37912},
    {"Superior Sigil of Life",            24582},
    {"Superior Sigil of Luck",            24591},
    {"Superior Sigil of Mad Scientists",  24672},
    {"Superior Sigil of Mischief",        68436},
    {"Superior Sigil of Momentum",        49457},
    {"Superior Sigil of Ogre Slaying",    24655},
    {"Superior Sigil of Perception",      24580},
    {"Superior Sigil of Peril",           24621},
    {"Superior Sigil of Purity",          24571},
    {"Superior Sigil of Rage",            24561},
    {"Superior Sigil of Rending",         73532},
    {"Superior Sigil of Restoration",     24594},
    {"Superior Sigil of Ruthlessness",    71130},
    {"Superior Sigil of Smothering",      24675},
    {"Superior Sigil of Sorrow",          24684},
    {"Superior Sigil of Speed",           24589},
    {"Superior Sigil of Stamina",         24592},
    {"Superior Sigil of Water",           24551},
    {"Superior Sigil of Wrath",           24667},
    {"Superior Sigil of the Stars",       86170},
};
static const int SIGIL_COUNT = sizeof(SIGIL_LIST) / sizeof(SIGIL_LIST[0]);

// Curated relic list with exotic item IDs from GW2 API
struct RelicEntry { const char* name; uint32_t item_id; };
static const RelicEntry RELIC_LIST[] = {
    {"Relic of the Eagle",          104241},
    {"Relic of Fireworks",          100947},
    {"Relic of the Thief",          100976},
    {"Relic of Cerus",              100074},
    {"Relic of Isgarren",            99997},
    {"Relic of the Brawler",        100527},
    {"Relic of the Claw",           103574},
    {"Relic of the Deadeye",        100924},
    {"Relic of the Dragonhunter",   100090},
    {"Relic of Mount Balrior",      103872},
    {"Relic of Peitha",             100177},
    {"Relic of Lyhr",               100461},
    {"Relic of Fire",               104501},
    {"Relic of Dagda",              100942},
    {"Relic of the Fractal",        100153},
    {"Relic of Akeem",              100432},
    {"Relic of the Aristocracy",    100849},
    {"Relic of the Afflicted",      100693},
    {"Relic of the Nightmare",      100579},
    {"Relic of the Krait",          100230},
    {"Relic of the Sorcerer",       101863},
    {"Relic of the Mirage",         100158},
    {"Relic of Thorns",             104424},
    {"Relic of the Blightbringer",  102199},
    {"Relic of Nourys",             101191},
    {"Relic of the Scourge",        100368},
    {"Relic of the Demon Queen",    101166},
    {"Relic of Mosyn",              101801},
    {"Relic of the Biomancer",      106364},
    {"Relic of the First Revenant", 105585},
    {"Relic of Durability",         100562},
    {"Relic of the Monk",           100031},
    {"Relic of the Flock",          100633},
    {"Relic of Castora",            105652},
    {"Relic of the Water",          100659},
    {"Relic of the Defender",       100934},
    {"Relic of Vampirism",          100676},
    {"Relic of Dwayna",             100442},
    {"Relic of the Centaur",        100385},
    {"Relic of Mercy",              100429},
    {"Relic of Nayos",              101198},
    {"Relic of Karakosa",           101268},
    {"Relic of the Nautical Beast", 106920},
    {"Relic of the Living City",    104938},
    {"Relic of Leadership",         100625},
    {"Relic of the Herald",         100219},
    {"Relic of the Firebrand",      100453},
    {"Relic of Rivers",             103015},
    {"Relic of the Chronomancer",   100450},
    {"Relic of the Pack",           100752},
    {"Relic of Altruism",           104256},
    {"Relic of the Cavalier",       100542},
    {"Relic of the Twin Generals",  101767},
    {"Relic of Mabon",              100115},
    {"Relic of the Midnight King",  101139},
    {"Relic of Speed",              100148},
    {"Relic of the Wayfinder",      101943},
    {"Relic of Febe",               101116},
    {"Relic of the Adventurer",     100561},
    {"Relic of Evasion",            100886},
    {"Relic of Fog",                107030},
    {"Relic of the Daredevil",      100345},
    {"Relic of Geysers",            103763},
    {"Relic of Resistance",         100794},
    {"Relic of Antitoxin",          100390},
    {"Relic of the Trooper",        100411},
    {"Relic of the Astral Ward",    100388},
    {"Relic of Reunification",      103984},
    {"Relic of Surging",            100063},
    {"Relic of the Earth",          100435},
    {"Relic of the Warrior",        100299},
    {"Relic of the Alliance",       107192},
    {"Relic of Shackles",           106916},
    {"Relic of the Necromancer",    100580},
    {"Relic of the Scoundrel",      106355},
    {"Relic of the Reaper",         100739},
    {"Relic of Atrocity",           102245},
    {"Relic of the Mist Stranger",  106206},
    {"Relic of the Ogre",           100311},
    {"Relic of the Lich",           100238},
    {"Relic of the Golemancer",     100403},
    {"Relic of the Privateer",      100479},
    {"Relic of the Beehive",        103977},
    {"Relic of Sorrow",             103424},
    {"Relic of the Citadel",        100448},
    {"Relic of the Holosmith",      100908},
    {"Relic of the Ice",            100048},
    {"Relic of the Sunless",        100400},
    {"Relic of the Wizard's Tower", 100557},
    {"Relic of the Pirate Queen",   106221},
    {"Relic of the Phenom",         104733},
    {"Relic of the Weaver",         100194},
    {"Relic of Bava Nisos",         104848},
    {"Relic of the Zephyrite",      100893},
    {"Relic of Bloodstone",         104800},
    {"Relic of the Unseen Invasion",100694},
    {"Relic of Mistburn",           104994},
    {"Relic of the Forest Dweller", 107124},
    {"Relic of the Founding",       101737},
    {"Relic of the Mists Tide",     103901},
    {"Relic of the Stormsinger",    102595},
    {"Relic of the Steamshrieker",  104022},
    {"Relic of Vass",               100775},
    {"Relic of Zakiros",            101955},
    {"Relic of the Coral Heart",    107061},
    {"Relic of Agony",              104849},
    {"Relic of Galdra",             109264},
    {"Relic of the Cruel Overseer", 109664},
    {"Relic of the Director",       109351},
    {"Relic of the Doyen",          109522},
    {"Relic of the Sacred Grounds", 109267},
    {"Relic of Watch",              109709},
};
static const int RELIC_COUNT = sizeof(RELIC_LIST) / sizeof(RELIC_LIST[0]);

// Seed the persistent name→ID cache from the curated rune/sigil/relic tables.
// Called once on startup so that even fresh installs can resolve names instantly.
// Prefer validated public rows; legacy identities remain an offline bootstrap only.
static std::vector<AlterEgo::PublicCatalog::Entry> GearCatalog(const std::string& kind) {
    const auto snapshot=AlterEgo::PublicCatalog::Get();
    std::vector<AlterEgo::PublicCatalog::Entry> rows;
    for(const auto& e:snapshot->entries)if(e.kind==kind &&
        ((kind!="Rune"&&kind!="Sigil")||e.rarity=="Exotic") &&
        (kind!="Relic"||e.rarity=="Exotic"))rows.push_back(e);
    if(snapshot->upgrades)return rows;
    // Never present old hand-written effect summaries as current game data.
    if(kind=="Rune")for(const auto& e:RUNE_LIST)rows.push_back({e.name,"Legacy entry (not refreshed)",kind,"",e.item_id});
    if(kind=="Sigil")for(const auto& e:SIGIL_LIST)rows.push_back({e.name,"Legacy entry (not refreshed)",kind,"",e.item_id});
    if(kind=="Relic")for(const auto& e:RELIC_LIST)rows.push_back({e.name,"Legacy entry (not refreshed)",kind,"",e.item_id});
    return rows;
}
// Catalog selection has one eligibility/filter/ID policy. The caller chooses
// card or compact option presentation and retains ownership of its draft.
template<class OnChoose>
static void RenderGearCatalogChoices(const std::string& family,const std::string& filter,
    uint32_t currentId,const std::string& currentName,bool cards,OnChoose choose){
    const auto searchWords=AlterEgo::Search::Words(filter);
    for(const auto& e:GearCatalog(family)){
        const auto info=AlterEgo::GW2API::GetItemInfo(e.item_id);
        const auto bonus=info?AlterEgo::PublicCatalog::Summary(info->details,info->description,info->type,info->rarity):e.bonus;
        if(!AlterEgo::Search::MatchesFields(searchWords,{e.name,bonus}))continue;
        ImGui::PushID(static_cast<int>(e.item_id));
        const bool selected=currentId?currentId==e.item_id:currentName==e.name;
        bool clicked=cards?AlterEgo::UI::CatalogCard("##gear_option",e.name.c_str(),bonus.c_str(),selected):
            AlterEgo::UI::CatalogOption(e.name.c_str(),bonus.c_str(),selected);
        if(info&&ImGui::IsItemHovered())RenderItemDefinitionTooltip(*info);
        AlterEgo::UI::EntityContext("##catalog_item_actions",[&]{CopyEntityMenu(e.name,AlterEgo::LINK_ITEM,e.item_id);});
        if(clicked)choose(e.item_id,e.name);
        ImGui::PopID();
    }
}
void SeedItemNameCache() {
    for (int i = 0; i < RUNE_COUNT; i++)
        if(!AlterEgo::GW2API::FindItemIdByName(RUNE_LIST[i].name))
            AlterEgo::GW2API::CacheItemNameId(RUNE_LIST[i].name, RUNE_LIST[i].item_id);
    for (int i = 0; i < SIGIL_COUNT; i++)
        if(!AlterEgo::GW2API::FindItemIdByName(SIGIL_LIST[i].name))
            AlterEgo::GW2API::CacheItemNameId(SIGIL_LIST[i].name, SIGIL_LIST[i].item_id);
    for (int i = 0; i < RELIC_COUNT; i++)
        if(!AlterEgo::GW2API::FindItemIdByName(RELIC_LIST[i].name))
            AlterEgo::GW2API::CacheItemNameId(RELIC_LIST[i].name, RELIC_LIST[i].item_id);
}

// Slot display name for gear panel
const char* GearSlotDisplayName(const std::string& slot) {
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

static bool IsArmorSlot(const std::string& s) {
    return s == "Helm" || s == "Shoulders" || s == "Coat" ||
           s == "Gloves" || s == "Leggings" || s == "Boots" || s == "HelmAquatic";
}
static bool IsWeaponSlot(const std::string& s) {
    return s == "WeaponA1" || s == "WeaponA2" || s == "WeaponB1" || s == "WeaponB2" || AlterEgo::EquipmentChoice::IsAquaticWeaponSlot(s);
}
static bool IsMainhandSlot(const std::string& s) {
    return s == "WeaponA1" || s == "WeaponB1";
}
static bool IsOffhandSlot(const std::string& s) {
    return s == "WeaponA2" || s == "WeaponB2";
}
static bool IsTrinketSlot(const std::string& s) {
    return s == "Backpack" || s == "Accessory1" || s == "Accessory2" ||
           s == "Amulet" || s == "Ring1" || s == "Ring2";
}

// Both gear editors use the same eligibility, descriptions, filtering and catalog controls.
template<class OnChoose>
static void RenderWeaponTypeChoices(const std::string& profession,const std::string& slot,
    const std::string& current,const std::string& filter,bool cards,OnChoose choose){
    auto weapons=AlterEgo::GW2API::GetProfessionWeapons(profession);
    if(profession.empty()){
        // The map's value type is shared with the profession-qualified path;
        // no profession, specialization or skill identity is invented.
        using Map=std::remove_const_t<typename decltype(weapons)::element_type>;
        auto physical=std::make_shared<Map>();
        for(const auto& type:AlterEgo::EquipmentChoice::PhysicalWeaponTypes){
            auto& wd=(*physical)[type.name];wd.mainhand=type.mainhand;wd.offhand=type.offhand;wd.two_handed=type.twoHanded;
        }
        weapons=physical;
    }
    if(!weapons)return;
    const auto searchWords=AlterEgo::Search::Words(filter);
    for(const auto& [name,wd]:*weapons){
        if(!AlterEgo::EquipmentChoice::WeaponTypeEligible(slot,name,wd.mainhand,wd.offhand,wd.two_handed))continue;
        std::string desc=wd.two_handed?"Two-Handed":wd.mainhand&&wd.offhand?"Main / Off Hand":wd.mainhand?"Main Hand":"Off Hand";
        if(wd.specialization){
            const auto spec=AlterEgo::GW2API::GetSpecInfo(wd.specialization);
            desc+=" ("+(spec?spec->name:"Specialization #"+std::to_string(wd.specialization))+")";
        }
        const auto label=WeaponDisplayName(name);
        if(!AlterEgo::Search::MatchesFields(searchWords,{label,name,desc}))continue;
        ImGui::PushID(name.c_str());
        const bool selected=current==name;
        const bool clicked=cards?AlterEgo::UI::CatalogCard("##weapon_option",label,desc.c_str(),selected):
            AlterEgo::UI::CatalogOption(label,desc.c_str(),selected);
        NameOptionContext(label);
        if(clicked&&!selected)choose(name,wd);
        ImGui::PopID();
    }
}
template<class Definition>
static void FetchChosenWeaponMetadata(const Definition& wd){
    std::vector<uint32_t> skillIds;
    for(auto id:wd.skills)if(id)skillIds.push_back(id);
    for(const auto& [att,skills]:wd.attunement_skills)for(auto id:skills)if(id)skillIds.push_back(id);
    for(const auto& [weapon,id]:wd.dual_wield)if(id)skillIds.push_back(id);
    if(!skillIds.empty())AlterEgo::GW2API::FetchSkillDetailsAsync(skillIds);
}

// Profession -> armor weight class
static int GetArmorWeight(const std::string& profession) {
    // Representative artwork retains its existing heavy fallback.
    const auto weight=AlterEgo::EquipmentChoice::ArmorWeight(profession);
    return weight=="Medium"?1:weight=="Light"?2:0;
}

// Obsidian armor item IDs [weight][slot]: weight 0=Heavy,1=Medium,2=Light, slot 0=Helm..5=Boots
static const uint32_t OBSIDIAN_ARMOR[3][6] = {
    // Heavy: Helmet, Pauldrons, Breastplate, Gauntlets, Cuisses, Greaves
    { 101544, 101551, 101521, 101609, 101568, 101460 },
    // Medium: Mask, Shoulders, Jacket, Gloves, Leggings, Boots
    { 101614, 101645, 101556, 101570, 101579, 101602 },
    // Light: Crown, Mantle, Regalia, Gloves, Pants, Shoes
    { 101516, 101462, 101499, 101536, 101501, 101535 },
};

// Gen1 legendary weapon item IDs by weapon type name
static uint32_t GetLegendaryWeaponId(const std::string& rawType) {
    const auto wtype=AlterEgo::EquipmentChoice::CanonicalWeaponType(rawType);
    if (wtype == "Axe") return 30684;           // Frostfang
    if (wtype == "Dagger") return 30687;         // Incinerator
    if (wtype == "Focus") return 30701;          // The Minstrel
    if (wtype == "Greatsword") return 30703;     // Sunrise
    if (wtype == "Hammer") return 30690;         // The Juggernaut
    if (wtype == "Longbow") return 30685;        // Kudzu
    if (wtype == "Mace") return 30692;           // The Moot
    if (wtype == "Pistol") return 30693;         // Quip
    if (wtype == "Rifle") return 30694;          // The Predator
    if (wtype == "Scepter") return 30695;        // Meteorlogicus
    if (wtype == "Shield") return 30696;         // The Flameseeker Prophecies
    if (wtype == "Shortbow") return 30686;       // The Dreamer
    if (wtype == "Staff") return 30698;          // The Bifrost
    if (wtype == "Sword") return 30699;          // Bolt
    if (wtype == "Torch") return 30700;          // Rodgort
    if (wtype == "Warhorn") return 30702;        // Howler
    if (wtype == "Spear") return 30691;          // Kamohoali'i Kotaki
    return 0;
}

// Legendary trinket item IDs by slot
static uint32_t GetTrinketIconId(const std::string& slot) {
    if (slot == "Backpack") return 74155;        // Ad Infinitum
    if (slot == "Accessory1") return 81908;      // Aurora
    if (slot == "Accessory2") return 91048;      // Vision
    if (slot == "Amulet") return 95380;          // Prismatic Champion's Regalia
    if (slot == "Ring1") return 93105;           // Conflux
    if (slot == "Ring2") return 93105;           // Conflux
    if (slot == "Relic") return 101582;          // Legendary Relic
    return 0;
}

// Get the representative item ID for a build gear slot icon
static uint32_t GetGearSlotIconItemId(const AlterEgo::SavedBuild& build, const std::string& slot) {
    if (slot=="HelmAquatic"||AlterEgo::EquipmentChoice::IsAquaticWeaponSlot(slot)) {
        const auto it=build.gear.find(slot);
        if(it!=build.gear.end()&&it->second.item_id)return it->second.item_id;
        return 0;
    }
    if (IsArmorSlot(slot)) {
        int weight = GetArmorWeight(build.profession);
        int idx = -1;
        if (slot == "Helm") idx = 0;
        else if (slot == "Shoulders") idx = 1;
        else if (slot == "Coat") idx = 2;
        else if (slot == "Gloves") idx = 3;
        else if (slot == "Leggings") idx = 4;
        else if (slot == "Boots") idx = 5;
        if (idx >= 0) return OBSIDIAN_ARMOR[weight][idx];
    } else if (IsWeaponSlot(slot)) {
        auto it = build.gear.find(slot);
        if (it != build.gear.end() && !it->second.weapon_type.empty())
            return GetLegendaryWeaponId(it->second.weapon_type);
    } else {
        return GetTrinketIconId(slot);
    }
    return 0;
}

// Open the gear customize dialog for a specific slot
static bool GearSlotBlocked(const AlterEgo::SavedBuild& b,const std::string& slot);
static void OpenGearDialog(const std::string& buildId, const std::string& slot,
                           const AlterEgo::BuildGearSlot& current) {
    if(!AlterEgo::LibraryRuntime::Draft().mode||AlterEgo::LibraryRuntime::Draft().draft.id!=buildId||GearSlotBlocked(AlterEgo::LibraryRuntime::Draft().draft,slot))return;
    AlterEgo::LibraryRuntime::Draft().gearDialogFocus.Request();
    if(AlterEgo::LibraryRuntime::Draft().gearDialogOpen)return; // Focus the existing draft; never silently replace it.
    AlterEgo::LibraryRuntime::Draft().gearDialogDraft=AlterEgo::LibraryRuntime::Draft().draft;
    AlterEgo::LibraryRuntime::Draft().gearDialogBaseline=AlterEgo::GW2API::EditorBuildSnapshot(AlterEgo::LibraryRuntime::Draft().gearDialogDraft);
    AlterEgo::LibraryRuntime::Draft().gearDialogDirty=false;
    AlterEgo::LibraryRuntime::Draft().gearDialogOpen = true;
    AlterEgo::LibraryRuntime::Draft().gearDialogSlot = slot;
    AlterEgo::LibraryRuntime::Draft().gearExactItemCandidate=current.item_id;
    AlterEgo::LibraryRuntime::Draft().gearDialogBuildId = buildId;
    AlterEgo::LibraryRuntime::Draft().gearSelectedStatId = current.stat_id;
    bool isWeaponSlot = (slot.find("Weapon") == 0);
    AlterEgo::LibraryRuntime::Draft().gearSelectorTab = isWeaponSlot ? 2 : 0;
    AlterEgo::LibraryRuntime::Draft().gearEditingSigil2 = false;
    AlterEgo::LibraryRuntime::Draft().gearEditingInfusionIndex = 0;
    AlterEgo::LibraryRuntime::Draft().gearExactInfusionId = current.infusion_ids.empty()
        ? 0 : current.infusion_ids.front();
    memset(AlterEgo::LibraryRuntime::Draft().gearStatSearch, 0, sizeof(AlterEgo::LibraryRuntime::Draft().gearStatSearch));
}

// Build a sorted list of stat combos for the selection panel
static std::vector<std::shared_ptr<const AlterEgo::ItemStatInfo>> GetSortedStatCombos(const char* filter) {
    std::vector<std::shared_ptr<const AlterEgo::ItemStatInfo>> result;
    const auto& allStats = AlterEgo::GW2API::GetAllItemStats();
    const auto searchWords=AlterEgo::Search::Words(filter?filter:"");
    std::set<std::string> seenNames;
    for (const auto& [id, row] : allStats) {
        const auto& info=*row;
        if (info.name.empty() || info.attributes.empty()) continue;
        // Deduplicate: GW2 API has multiple stat IDs with the same name (different tiers)
        if (!seenNames.insert(info.name).second) continue;
        if (!searchWords.empty()) {
            std::vector<std::string> fields{info.name};
            for(const auto& a:info.attributes)fields.push_back(FriendlyAttrName(a));
            if(!AlterEgo::Search::MatchesFields(searchWords,fields))continue;
        }
        result.push_back(row);
    }
    std::sort(result.begin(), result.end(),
        [](const auto& a, const auto& b) {
            return a->name < b->name;
        });
    return result;
}

// Share the sorted stat catalog, selected ID and attribute presentation.
template<class OnChoose> static void RenderGearStatChoices(const char* filter,
    uint32_t current,bool cards,OnChoose choose){
    for(const auto& stat:GetSortedStatCombos(filter)){
        ImGui::PushID(static_cast<int>(stat->id));
        const bool selected=current==stat->id;
        if(cards){
            const ImVec2 pos=ImGui::GetCursorScreenPos();
            const float width=ImGui::GetContentRegionAvail().x;
            const float line=std::max(14.0f,ImGui::GetTextLineHeight());
            const float height=line*(1+stat->attributes.size())+6.0f;
            auto* dl=ImGui::GetWindowDrawList();
            dl->AddRectFilled(pos,ImVec2(pos.x+width,pos.y+height),selected?IM_COL32(60,80,100,200):IM_COL32(35,35,40,180),3.0f);
            dl->AddRect(pos,ImVec2(pos.x+width,pos.y+height),selected?IM_COL32(100,160,220,255):IM_COL32(80,80,80,180),3.0f);
            if(ImGui::InvisibleButton("##stat_choice",ImVec2(width,height)))choose(stat->id,stat->name);
            ImVec2 text(pos.x+6,pos.y+3);
            dl->PushClipRect(pos,ImVec2(pos.x+width,pos.y+height),true);
            dl->AddText(text,IM_COL32(255,210,80,255),stat->name.c_str());
            for(const auto& attr:stat->attributes){
                text.y+=line;auto label=std::string("+")+FriendlyAttrName(attr);
                dl->AddText(text,IM_COL32(100,200,100,255),label.c_str());
            }
            dl->PopClipRect();
            ImGui::SetCursorScreenPos(ImVec2(pos.x,pos.y+height+2));
        }else{
            if(AlterEgo::UI::SelectableOption(stat->name.c_str(),selected))choose(stat->id,stat->name);
            if(ImGui::IsItemHovered()){
                ImGui::BeginTooltip();
                for(const auto& attr:stat->attributes)ImGui::BulletText("%s",FriendlyAttrName(attr));
                ImGui::EndTooltip();
            }
        }
        NameOptionContext(stat->name);
        ImGui::PopID();
    }
}


// Render the Customize popup dialog
// Profession names in GW2 build-link order (1..9). Shared by the build editor.
static const char* kBuildProfessions[9] = {
    "Guardian", "Warrior", "Engineer", "Ranger", "Thief",
    "Elementalist", "Mesmer", "Necromancer", "Revenant"
};

// Public legend definitions replace the old name-keyword mapping. Known
// protocol labels are retained only for offline display/selection.
struct LegendOption { uint8_t code; std::string name; uint32_t swap=0; std::string icon; };
static std::vector<LegendOption> LegendOptions() {
    const auto catalog=AlterEgo::PublicCatalog::Get();
    std::vector<LegendOption> out;
    for(const auto& l:catalog->legends)out.push_back({l.code,l.name,l.swap,l.icon});
    if(out.empty())out={{1,"Dragon (Herald)",0,{}},{2,"Assassin (Shiro)",0,{}},{3,"Dwarf (Jalis)",0,{}},
        {4,"Demon (Mallyx)",0,{}},{5,"Renegade (Kalla)",0,{}},{6,"Centaur (Ventari)",0,{}},
        {7,"Alliance (Vindicator)",0,{}},{8,"Entity (Conduit)",0,{}}};
    return out;
}
static LegendOption LegendOptionForCode(uint8_t code) {
    const auto catalog=AlterEgo::PublicCatalog::Get();
    if(const auto* l=AlterEgo::PublicCatalog::FindLegend(catalog->legends,code))
        return {l->code,l->name,l->swap,l->icon};
    code=AlterEgo::PublicCatalog::CanonicalLegendCode(code);
    for (const auto& l : LegendOptions()) if (l.code == code) return l;
    return {code,code?"Stance metadata unavailable":"Choose stance",0,{}};
}

// Cache-only presentation resolution shared by slots and Compare. Requests
// remain at the existing visible picker/slot demand boundary.
ProfessionChoiceDisplay ResolveProfessionChoice(bool legend, uint32_t current) {
    ProfessionChoiceDisplay result;
    if(legend){
        const auto option=current<=255?LegendOptionForCode(static_cast<uint8_t>(current)):
            LegendOption{0,"Stance metadata unavailable",0,{}};
        result.name=option.name;result.swap=option.swap;result.icon=option.icon;
        const auto catalog=AlterEgo::PublicCatalog::Get();
        if(const auto* def=AlterEgo::PublicCatalog::FindLegend(catalog->legends,current)){
            result.nameKnown=!def->name.empty();
            result.skills=AlterEgo::PublicCatalog::CompanionSkills(*def);
            result.skillsKnown=def->heal.has_value()&&def->elite.has_value()&&def->utilities.has_value();
        }
        if(const auto skill=result.swap?AlterEgo::GW2API::GetSkillInfo(result.swap):nullptr){
            if(!skill->icon_url.empty())result.icon=skill->icon_url;
            result.description=StripGW2Markup(skill->description);
        }
        result.key=AlterEgo::ArtworkRequest::SkillKey(result.swap);
    }else{
        const auto catalog=AlterEgo::PublicCatalog::Get();
        result.name=current?"Pet metadata unavailable":"Choose pet";
        if(const auto* pet=AlterEgo::PublicCatalog::FindPet(catalog->pets,current)){
            result.name=pet->name;result.icon=pet->icon;result.nameKnown=!pet->name.empty();
            if(pet->description)result.description=StripGW2Markup(*pet->description);
            result.skills=AlterEgo::PublicCatalog::CompanionSkills(*pet);
            result.skillsKnown=pet->skills.has_value();
        }
        result.key=AlterEgo::ArtworkRequest::PetKey(current);
    }
    return result;
}
void ProfessionChoiceActions(bool legend, const ProfessionChoiceDisplay& value){
    using namespace AlterEgo;
    if(value.nameKnown)CopyNameMenuItem(value.name);
    if(legend&&value.swap)CopyEntityChatLink(LINK_SKILL,value.swap,"Copy Invocation Skill Chat Link");
    // The fixed Wiki search endpoint avoids inventing an article title for
    // a verified catalog name (particularly alternate legend names).
    if(value.nameKnown)ReferenceWikiSearchAction(value.name);
}
// Common companion tooltip across icon-and-name, picker, collection and Compare.
// Skill names/roles are cached reference evidence, never actual equipped order.
void RenderCompanionTooltip(const ProfessionChoiceDisplay& choice, const std::string& note){
    using namespace AlterEgo;
    if(choice.name.empty())return;
    ImGui::BeginTooltip();
    UI::TooltipLine(choice.name.c_str(),UI::TooltipTitle);
    if(!choice.description.empty())UI::TooltipLine(choice.description.c_str());
    if(!note.empty())UI::TooltipLine(note.c_str());
    if(!choice.skills.empty()){
        ImGui::Separator();ImGui::TextDisabled("%s",choice.skillsKnown?"Catalog skill references":"Catalog skill references (partial)");
        size_t shown=0,unresolved=0;
        for(const auto& ref:choice.skills){
            const auto skill=GW2API::GetSkillInfo(ref.id);
            if(!skill||skill->name.empty()){++unresolved;continue;}
            if(shown++>=8)continue;
            const auto line=std::string(PublicCatalog::RoleLabel(ref.role))+": "+skill->name;
            UI::TooltipLine(line.c_str());
        }
        if(shown>8)ImGui::TextDisabled("Additional references in details");
        if(unresolved)ImGui::TextDisabled("%zu skill reference(s) not retrieved",unresolved);
    }else if(choice.nameKnown&&!choice.skillsKnown)ImGui::TextDisabled("Associated skills not retrieved");
    ImGui::EndTooltip();
}

// Render the same GW2 profession image used in the Characters roster in
// Shared profession icon and class color renderer for character selectors and
// build dialogs. Drawn on top of an existing ImGui control so all actions
// retain native focus, hover, accessibility and theme styling.
static void DrawCompareCharacterProfessionIcon(ImDrawList* dl,
                                               ImVec2 itemMin, float itemHeight,
                                               const std::string& profession,uint32_t iconOverride=0) {
    constexpr float iconSize = 17.0f;
    const ImVec2 iconMin(itemMin.x + 8.0f,
                         itemMin.y + (itemHeight - iconSize) * 0.5f);
    const ImVec2 iconMax(iconMin.x + iconSize, iconMin.y + iconSize);
    const uint32_t iconId = iconOverride?iconOverride:GetProfessionIconId(profession);
    // Fixed class artwork is embedded. Opening a picker must not fetch metadata.
    if (iconId) {
        Texture_t* tex = AlterEgo::IconManager::GetIcon(iconId);
        if (tex && tex->Resource) {
            dl->AddImage(tex->Resource, iconMin, iconMax);
            return;
        }
        // The DLL image and disk cache both work without metadata.
    }
    // Keep a readable fallback if the embedded texture is not yet available.
    if (!profession.empty()) {
        const std::string initial = profession.substr(0, 1);
        dl->AddText(ImVec2(iconMin.x + 3.0f,
                           itemMin.y + (itemHeight - ImGui::GetTextLineHeight()) * 0.5f),
                    ImGui::ColorConvertFloat4ToU32(GetProfessionColor(profession)),
                    initial.c_str());
    }
}

// Use the same icon and profession color for Characters, Compare and the New
// Build profession choices. Optional prefixes stay neutral.
bool DrawProfessionCharacterEntry(ImDrawList* draw, ImVec2 min, ImVec2 max, const std::string& profession, const std::string& name, const char* prefix, bool preview, uint32_t iconOverride, bool bounded, const std::string& trailing) {
    const float h = max.y - min.y;
    DrawCompareCharacterProfessionIcon(draw, min, h, profession,iconOverride);
    const float y = min.y + (h - ImGui::GetTextLineHeight()) * 0.5f;
    float x = min.x + 32.0f;
    const float right = max.x - (preview ? 29.0f : 6.0f);
    if (right <= x) return !name.empty();
    draw->PushClipRect(ImVec2(x,min.y), ImVec2(right,max.y), true);
    if (prefix && *prefix) {
        draw->AddText(ImVec2(x,y), ImGui::GetColorU32(ImGuiCol_Text), prefix);
        x += ImGui::CalcTextSize(prefix).x;
    }
    bool clipped=false;
    if(bounded)
        clipped=AlterEgo::UI::DrawBoundedRowLabel(draw,ImVec2(x,min.y),ImVec2(right,max.y),
            ImGui::ColorConvertFloat4ToU32(GetProfessionColor(profession)),name,trailing);
    else
        DrawProfessionCharacterName(draw, ImVec2(x,y), name, profession);
    draw->PopClipRect();
    return clipped;
}

std::shared_ptr<const AlterEgo::SpecializationInfo> SavedBuildIdentityElite(const AlterEgo::SavedBuild& build, std::optional<uint32_t>* qualification){
    const auto elite=AlterEgo::GW2API::QualifiedEliteId(build.profession,
        {build.specializations[0].spec_id,build.specializations[1].spec_id,build.specializations[2].spec_id});
    if(qualification)*qualification=elite;
    const auto spec=elite&&*elite?AlterEgo::GW2API::GetSpecInfo(*elite):nullptr;
    return spec&&spec->elite&&spec->profession==build.profession?spec:nullptr;
}
uint32_t IdentityEliteIcon(const std::shared_ptr<const AlterEgo::SpecializationInfo>& elite){
    return elite?2000000u+elite->id:0u;
}
// A native combo still owns keyboard focus, popup and right-click target.
// Decorate only the existing preview rectangle, using the same bounded
// profession row as the popup options; no nested selectable or new hit item.
bool BeginProfessionIdentityCombo(const char* id, const std::string& label, const std::string& profession, uint32_t icon, float width, AlterEgo::UI::ComboRole role){
    const bool decorated=!profession.empty();
    const auto pos=ImGui::GetCursorScreenPos();
    const float actualWidth=width>0.f?width:ImGui::CalcItemWidth(),height=ImGui::GetFrameHeight();
    auto* draw=ImGui::GetWindowDrawList();
    const bool open=AlterEgo::UI::BeginCombo(id,decorated?"":label.c_str(),0,width,role);
    if(decorated){
        const bool clipped=DrawProfessionCharacterEntry(draw,pos,ImVec2(pos.x+actualWidth,pos.y+height),
            profession,label,nullptr,true,icon,true);
        if(!open&&clipped&&ImGui::IsItemHovered())AlterEgo::UI::Hint(label.c_str());
    }else if(!open)AlterEgo::UI::ClippedTextHint(ImGui::IsItemHovered(),label,std::max(1.f,actualWidth-height));
    return open;
}
bool SelectProfessionIdentityEntry(const char* id, bool selected, const std::string& profession, const std::string& name, uint32_t icon, ImGuiSelectableFlags flags, const std::string& trailing, bool focus){
    const auto origin=ImGui::GetCursorScreenPos();
    const bool decorated=!profession.empty();
    const float height=decorated?std::max(20.f,ImGui::GetTextLineHeight()):ImGui::GetTextLineHeight();
    const bool clicked=ImGui::Selectable(id,selected,flags,ImVec2(0,height));
    bool clipped=false;
    if(ImGui::IsItemVisible()){
        const auto min=ImGui::GetItemRectMin(),max=ImGui::GetItemRectMax();
        auto* draw=ImGui::GetWindowDrawList();
        clipped=decorated?DrawProfessionCharacterEntry(draw,min,max,profession,name,nullptr,false,icon,true,trailing):
            AlterEgo::UI::DrawBoundedRowLabel(draw,ImVec2(origin.x,min.y),ImVec2(std::max(origin.x,max.x-6.f),max.y),
                ImGui::GetColorU32(ImGuiCol_Text),name,trailing);
    }
    if(focus&&selected)ImGui::SetItemDefaultFocus();
    if(clipped&&ImGui::IsItemHovered())AlterEgo::UI::Hint(name.c_str());
    return clicked;
}


// New Loadout owns a compact protected form until profession selection
// creates the provisional Loadout and hands ownership to the inline editor.
static bool NewBuildFormDirty(){
    return g_NewBuildDialogOpen&&(g_NewBuildModes.size()!=1||g_NewBuildModes.front()!=AlterEgo::GameMode::PvE);
}
void OpenNewBuildDialog(){
    if(LibraryDraftOpen())return;
    g_NewBuildModes={AlterEgo::GameMode::PvE};g_NewBuildError.clear();
    g_NewBuildDialogOpen=true;g_NewBuildDialogFocus.Request();
}
static void RenderNewBuildDialog() {
    if(!g_NewBuildDialogOpen)return;
    AlterEgo::UI::ContentSizedWindow(std::max(500.f,ImGui::GetFontSize()*38.f));
    g_NewBuildDialogFocus.ApplyBeforeBegin();
    bool windowOpen=true;
    if(AlterEgo::UI::BeginEditorWindow("New Loadout###newbuild",&windowOpen,ImGuiWindowFlags_AlwaysAutoResize)){
        ImGui::TextUnformatted("Game modes");
        RenderGameModeSelector("new-build-modes",g_NewBuildModes,true);

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextUnformatted("Choose a profession");
        // Select a column count using measured labels and icon padding.
        float cellWidth=0.f;
        for(const auto* profession:kBuildProfessions)
            cellWidth=std::max(cellWidth,ImGui::CalcTextSize(profession).x+46.f+2.f*ImGui::GetStyle().FramePadding.x);
        const int columns=std::max(1,std::min(3,static_cast<int>(ImGui::GetContentRegionAvail().x/std::max(1.f,cellWidth))));
        if (ImGui::BeginTable("##newBuildProfessions",columns,ImGuiTableFlags_SizingStretchSame)) {
            for (int i = 0; i < 9; ++i) {
                ImGui::TableNextColumn();
                ImGui::PushID(i);
                const char* profession = kBuildProfessions[i];
                const float width = ImGui::GetContentRegionAvail().x;
                const bool clicked = RenderActionButton("##newProfession",
                    ImVec2(width, ImMax(32.0f, ImGui::GetFrameHeight())));
                DrawProfessionCharacterEntry(ImGui::GetWindowDrawList(),
                    ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                    profession, profession);
                if (clicked) {
                    AlterEgo::SavedBuild blank = AlterEgo::GW2API::CreateBlankBuild(
                        profession, g_NewBuildModes.front());
                    blank.game_modes = g_NewBuildModes;
                    int idx = AlterEgo::GW2API::AddSavedBuild(std::move(blank));
                    if (idx >= 0) {
                        const auto& builds = AlterEgo::GW2API::GetSavedBuilds();
                        SelectLoadoutAt(idx);
                        NavigateToLibraryCollection(0);
                        AlterEgo::LibraryRuntime::Draft().buildId = builds[idx].id;
                        EnterBuildEditMode(builds[idx]);
                        AlterEgo::LibraryRuntime::Draft().isNewBuild = true;
                        AlterEgo::GW2API::FetchProfessionInfoAsync(profession);
                        AlterEgo::GW2API::FetchProfessionPaletteAsync(profession);
                        g_NewBuildDialogOpen=false;
                    }else g_NewBuildError="Could not create Loadout. Try again.";
                }
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        if(g_NewBuildDialogOpen){
            if(!g_NewBuildError.empty())ImGui::TextWrapped("%s",g_NewBuildError.c_str());
            ImGui::Separator();
            const bool cancel=RenderActionButton("Cancel##newBuild");
            if(AlterEgo::UI::DiscardRequested("Discard changes?##new_loadout",
                cancel||!windowOpen||AlterEgo::UI::EditorEscape(),NewBuildFormDirty()))
                g_NewBuildDialogOpen=false;
        }
    }
    ImGui::End();
}

// Specialization picker for the build editor. Lists the profession's specs,
// enforces a single elite spec and no duplicate specs across the 3 slots.
// Common selection rows; modal and inline combo retain their own scope.
static bool RenderSpecializationChoices(const std::string& profession,
    const std::array<uint32_t,3>& ids,int slot,uint32_t& next) {
    if(slot<0||slot>=3)return false;
    bool changed=false;
    if(!profession.empty())AlterEgo::GW2API::FetchProfessionInfoAsync(profession);
    auto specIds=AlterEgo::GW2API::GetProfessionSpecIds(profession);
    // A durable membership record does not prove its dependent detail cache.
    if(!specIds.empty())AlterEgo::GW2API::FetchSpecDetailsAsync(specIds);
    if(specIds.empty()){
        if(!profession.empty()){RenderSpinner("Loading specializations...");}
        else ImGui::TextDisabled("No profession selected.");
    }
    for(bool eliteGroup:{false,true}){
        if(eliteGroup&&slot!=2)continue;
        bool heading=false;
        for(uint32_t sid:specIds){
        const auto si=AlterEgo::GW2API::GetSpecInfo(sid);
        if(!si||si->elite!=eliteGroup||si->profession!=profession)continue;
        if(!heading){
            if(eliteGroup)ImGui::Separator();
            AlterEgo::UI::MenuSectionHeading(eliteGroup?"ELITE SPECIALIZATIONS":"CORE SPECIALIZATIONS");
            heading=true;
        }
        const bool allowed=AlterEgo::SkillEdit::SpecializationChoiceAllowed(ids,slot,sid,si->elite);
        const auto label=si->name+(si->elite?"  (Elite)":"");
        ImGui::PushID(static_cast<int>(sid));
        constexpr float size=22.0f;
        const uint32_t key=sid+1500000u;
        auto* icon=AlterEgo::IconManager::GetOrRequestIcon(key,si->icon_url);
        if(icon&&icon->Resource)ImGui::Image(icon->Resource,ImVec2(size,size),ImVec2(0,0),ImVec2(1,1),
            allowed?ImVec4(1,1,1,1):ImVec4(1,1,1,0.4f));
        else ImGui::Dummy(ImVec2(size,size));
        ImGui::SameLine(0,8);ImGui::AlignTextToFramePadding();
        if(!allowed)ImGui::TextDisabled("%s",label.c_str());
        else if(ImGui::Selectable(label.c_str(),ids[slot]==sid)){next=sid;changed=true;}
        if(ImGui::IsItemHovered()){
            if(!allowed)AlterEgo::UI::Hint("Already selected in another specialization slot.");
            else RenderSpecializationTooltip(si->name,AlterEgo::UI::TooltipTitle,si->profession,false);
        }
        NameOptionContext(si->name);
        ImGui::PopID();
        }
    }
    ImGui::Separator();
    if(ImGui::Selectable("(None)",ids[slot]==0)){next=0;changed=true;}
    return changed;
}
// Both editor mutation paths use the same cached domain admission policy.
static bool OrdinarySkillChoiceAllowed(const std::string& profession,const char* role,
        const std::vector<uint32_t>& specs,bool aquatic,uint32_t id){
    const auto info=id?AlterEgo::GW2API::GetSkillInfo(id):nullptr;
    if(id&&!info)return false;
    return AlterEgo::SkillEdit::OrdinarySkillChoiceAllowed(profession,role,specs,aquatic,id,
        info?info->type:std::string{},info?info->professions:std::vector<std::string>{},
        info?info->specialization:0,info?info->no_underwater:std::nullopt);
}
static std::vector<uint32_t> SelectableBuildSkillIds(
    const std::string& profession, const char* type,
    const std::vector<uint32_t>& specializationIds,
    bool allowAllSpecializations = false,bool aquatic=false,bool refreshEnvironment=false) {
    if (profession.empty()||profession=="Revenant") return {};
    (void)allowAllSpecializations; // unknown context never authorizes every elite
    AlterEgo::GW2API::FetchProfessionPaletteAsync(profession);
    const auto allIds = AlterEgo::GW2API::GetProfessionSkillIds(profession);
    if (allIds.empty()) {
        return {};
    }
    // Catalog admission sees every demanded ID, including stale cached definitions.
    AlterEgo::GW2API::FetchSkillDetailsAsync(allIds);
    std::vector<uint32_t> missing;
    std::vector<uint32_t> matches;
    for (uint32_t id : allIds) {
        const auto skill = AlterEgo::GW2API::GetSkillInfo(id);
        if (!skill) { missing.push_back(id); continue; }
        if(aquatic&&refreshEnvironment&&skill->type==type&&!skill->no_underwater.has_value())missing.push_back(id);
        if(AlterEgo::SkillEdit::OrdinarySkillChoiceAllowed(profession,type,specializationIds,aquatic,id,
            skill->type,skill->professions,skill->specialization,skill->no_underwater))matches.push_back(id);
    }
    if (!missing.empty()) AlterEgo::GW2API::FetchSkillDetailsAsync(missing,aquatic&&refreshEnvironment);
    return matches;
}

// Both editors use a native field-scoped popup; click-away and Escape are
// handled by ImGui instead of a global reopen latch.
static bool RenderSkillPickerPopup(const char* popup,const std::string& profession,
        const char* role,const std::vector<uint32_t>& specs,bool allowAnySpec,
        uint32_t current,uint32_t& next,bool aquatic=false) {
    if(!ImGui::BeginPopup(popup))return false;
    bool selected=false;
    ImGui::TextDisabled("%s - %s",profession.empty()?"Choose a profession":profession.c_str(),role);
    const auto choices=SelectableBuildSkillIds(profession,role,specs,allowAnySpec,aquatic,ImGui::IsWindowAppearing());
    if(aquatic){
        ImGui::TextDisabled("Only verified underwater choices are selectable.");
        const auto info=AlterEgo::GW2API::GetSkillInfo(current);
        if(info&&info->no_underwater.value_or(false))ImGui::TextWrapped("Current skill is marked NoUnderwater; retained until you change it.");
    }
    if(choices.empty())ImGui::TextDisabled(profession.empty()?"Select a profession first.":
        "No eligible skills available (metadata may be loading).");
    else {
        constexpr int columns=4;
        constexpr float cell=42.0f,gap=4.0f;
        const float width=columns*(cell+gap)+gap*2+ImGui::GetStyle().ScrollbarSize;
        const float rows=static_cast<float>((choices.size()+columns-1)/columns);
        const float desired=rows*cell+(rows-1)*gap+2*ImGui::GetStyle().WindowPadding.y;
        const float height=ImMin(desired,ImMin(360.0f,ImMax(80.0f,ImGui::GetIO().DisplaySize.y-100.0f)));
        if(AlterEgo::UI::BeginChild("##skill_grid",ImVec2(width,height),true)) {
            for(size_t i=0;i<choices.size();++i) {
                if(i%columns)ImGui::SameLine(0,gap);
                ImGui::PushID(static_cast<int>(choices[i]));
                const auto pos=ImGui::GetCursorScreenPos();
                if(RenderEditableSkillIcon(choices[i],cell)){next=choices[i];selected=true;}
                const auto info=AlterEgo::GW2API::GetSkillInfo(choices[i]);
                if(aquatic&&info&&!info->no_underwater.has_value())ImGui::GetWindowDrawList()->AddText(ImVec2(pos.x+cell-10,pos.y+2),IM_COL32(255,205,90,255),"?");
                if(choices[i]==current)ImGui::GetWindowDrawList()->AddRect(pos,
                    ImVec2(pos.x+cell,pos.y+cell),IM_COL32(255,255,255,255),0,0,3.0f);
                ImGui::PopID();
            }
        }
        ImGui::EndChild();
    }
    if(AlterEgo::UI::Button("Clear slot",ImVec2(0,0),AlterEgo::UI::ButtonRole::Compact)){
        next=0;selected=true;
    }
    ImGui::SameLine();
    const bool cancel=AlterEgo::UI::Button("Cancel",ImVec2(0,0),AlterEgo::UI::ButtonRole::Compact);
    if(selected||cancel)ImGui::CloseCurrentPopup();
    if(cancel)selected=false;
    ImGui::EndPopup();
    return selected;
}

// Both editors share the slot icon, context actions and picker; the
// caller owns its draft and the standalone editor alone exposes exact IDs.
static bool RenderSkillEditorSlot(uint32_t current,float size,const std::string& profession,
        const char* role,const std::vector<uint32_t>& specs,bool allowAnySpec,bool aquatic,
        bool advanced,uint32_t& next,const char* label=nullptr,
        AlterEgo::SkillEdit::SlotEvidence evidence=AlterEgo::SkillEdit::SlotEvidence::Unrecorded){
    using E=AlterEgo::SkillEdit::SlotEvidence;
    const bool unresolved=evidence==E::Unresolved;
    // Both editors use the canonical demand owner, independent of hover/picker.
    if(current)AlterEgo::GW2API::FetchSkillDetailsAsync({current},aquatic);
    const auto pos=ImGui::GetCursorScreenPos();
    if(RenderSkillIconCore(current,size,true,false,{},label,evidence==E::Empty,unresolved))ImGui::OpenPopup("##skill_picker");
    const bool hovered=ImGui::IsItemHovered();
    bool changed=false;
    auto choose=[&](uint32_t id){
        if(id==current&&!unresolved)return;
        if(!OrdinarySkillChoiceAllowed(profession,role,specs,aquatic,id)){
            if(APIDefs)APIDefs->GUI_SendAlert("Skill is incompatible or its eligibility is not verified.");
            return;
        }
        next=id;changed=true;
    };
    if(ImGui::BeginPopupContextItem("##skill_edit_context")){
        const auto info=AlterEgo::GW2API::GetSkillInfo(current);
        ReferenceEntityActions(info?info->name:std::string{},AlterEgo::LINK_SKILL,current);
        if(AlterEgo::UI::MenuAction("Clear Skill",AlterEgo::UI::MenuIcon::Delete,current!=0||unresolved))choose(0);
        if(advanced){
            ImGui::TextDisabled("Advanced: exact skill ID");
            uint32_t exact=current;
            ImGui::SetNextItemWidth(150.0f);
            if(ImGui::InputScalar("Skill ID",ImGuiDataType_U32,&exact))choose(exact);
        }
        if(aquatic&&info&&info->no_underwater.value_or(false))ImGui::TextDisabled("Existing skill is marked NoUnderwater.");
        ImGui::EndPopup();
    }
    if(hovered)ImGui::GetWindowDrawList()->AddRect(pos,ImVec2(pos.x+size,pos.y+size),IM_COL32(227,196,122,255),0,0,2.0f);
    uint32_t chosen=current;
    if(RenderSkillPickerPopup("##skill_picker",profession,role,specs,allowAnySpec,current,chosen,aquatic))choose(chosen);
    return changed;
}

// Canonical editable skill strip; callers supply evidence and own mutations.
template<class Apply> static void RenderSkillEditorBar(
    const std::array<AlterEgo::SkillEdit::DisplaySlot,5>& slots,float size,
    const std::string& profession,const std::vector<uint32_t>& specs,
    bool allowAnySpec,bool aquatic,bool advanced,Apply apply){
    namespace SE=AlterEgo::SkillEdit;
    if(profession=="Revenant"){RenderSkillBarPreview(slots,size,aquatic);return;}
    DemandSkillBarMetadata(slots,aquatic);
    const auto columns=SE::IconColumns(ImGui::GetContentRegionAvail().x,size,ImGui::GetStyle().ItemSpacing.x,5);
    ImGui::PushID("editable_skill_bar");
    for(size_t i=0;i<slots.size();++i){
        if(i%columns)ImGui::SameLine();
        ImGui::PushID(static_cast<int>(i));
        uint32_t next=slots[i].id;
        if(RenderSkillEditorSlot(next,size,profession,SE::SlotRole(i),specs,allowAnySpec,aquatic,advanced,next,SE::SlotLabel(i),slots[i].evidence))
            apply(static_cast<int>(i),next);
        ImGui::PopID();
    }
    ImGui::PopID();
}

// Both native editors use this field-scoped selector. The catalog does not
// record environment eligibility, so never invent an aquatic restriction.
// Selected slots share geometry and exact entity actions in read and edit modes.
static bool RenderProfessionPairChoice(bool legend,uint32_t current,uint32_t other,uint32_t& next,
                                       bool editable,bool known,bool unresolved,
                                       const std::vector<AlterEgo::SkillEdit::EliteContext>& contexts,
                                       const AlterEgo::SkillEdit::CompanionProjection& slots,size_t index) {
    using AlterEgo::SkillEdit::PairChoiceAllowed;
    const auto catalog=AlterEgo::PublicCatalog::Get();
    const auto& pets=catalog->pets;
    auto display=ResolveProfessionChoice(legend,current);
    if(!current)display.name=unresolved?"Unresolved selection":known?"Empty":editable?"Choose (not recorded)":"Not recorded";
    auto* texture=AlterEgo::IconManager::GetOrRequestIcon(display.key,display.icon);
    // A single hit target spans icon and wrapped label. Center the label
    // against the icon, retaining the existing icon geometry.
    const ImVec2 pos=ImGui::GetCursorScreenPos(), size(ICON_SIZE,ICON_SIZE);
    const float gap=ImGui::GetStyle().ItemInnerSpacing.x;
    const float wrap=std::max(1.0f,ImGui::GetContentRegionAvail().x-size.x-gap);
    const auto labelSize=ImGui::CalcTextSize(display.name.c_str(),nullptr,false,wrap);
    const float rowHeight=std::max(size.y,labelSize.y);
    const bool clicked=ImGui::InvisibleButton("##profession_slot",ImVec2(size.x+gap+std::min(wrap,labelSize.x),rowHeight));
    auto* draw=ImGui::GetWindowDrawList();
    const ImVec2 iconPos(pos.x,pos.y+(rowHeight-size.y)*.5f);
    const ImVec2 end(iconPos.x+size.x,iconPos.y+size.y);
    if(texture&&texture->Resource)draw->AddImage(texture->Resource,iconPos,end);
    else draw->AddRectFilled(iconPos,end,IM_COL32(40,40,60,200));
    if(editable)draw->AddRect(iconPos,end,IM_COL32(90,80,50,200));
    draw->AddText(ImGui::GetFont(),ImGui::GetFontSize(),
        ImVec2(end.x+gap,pos.y+(rowHeight-labelSize.y)*.5f),
        ImGui::GetColorU32(current||editable?ImGuiCol_Text:ImGuiCol_TextDisabled),
        display.name.c_str(),nullptr,wrap);
    if(ImGui::IsItemHovered()){
        RenderCompanionTooltip(display,editable&&display.description.empty()?"Click to choose; right-click for actions.":"");
    }
    if(clicked&&editable)ImGui::OpenPopup("##pair_choice");
    bool changed=false;
    AlterEgo::UI::EntityContext("##pair_context",[&]{
        if(current)ProfessionChoiceActions(legend,display);
        if(editable&&AlterEgo::UI::MenuAction("Clear",AlterEgo::UI::MenuIcon::Delete,current!=0||unresolved)){
            next=0;changed=true;
        }
    });
    if(!editable)return false;
    if(!ImGui::BeginPopup("##pair_choice"))return changed;
    ImGui::TextDisabled("Environment eligibility not verified by catalog.");
    if(AlterEgo::UI::SelectableOption("(None)",current==0)){next=0;changed=true;ImGui::CloseCurrentPopup();}
    static std::string query;
    if(ImGui::IsWindowAppearing())query.clear();
    AlterEgo::UI::SearchField("companion_picker_search",legend?"Search stances...":"Search pets...",query,280.f);
    const auto words=AlterEgo::Search::Words(query);
    struct Option {uint32_t id;std::string label;uint32_t artwork;std::string url;bool disabled,selected;std::string reason;};
    std::vector<Option> options;
    auto add=[&](uint32_t id,const std::string& label,uint32_t artwork,const std::string& url,bool disabled,bool selected,const std::string& reason={}){
        if(AlterEgo::Search::Matches(label,words))options.push_back({id,label,artwork,url,disabled,selected,reason});
    };
    if(legend){
        AlterEgo::GW2API::FetchLegendsAsync();
        auto canonical=[](uint32_t value){return value<=255?static_cast<uint32_t>(
            AlterEgo::PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(value))):value;};
        for(const auto& l:LegendOptions()){
            const bool selected=canonical(current)==l.code;
            const bool duplicate=!PairChoiceAllowed(canonical(other),l.code);
            const bool incompatible=!AlterEgo::SkillEdit::LegendSlotChoiceAllowed(slots,index,l.code,contexts,canonical);
            const auto* required=AlterEgo::SkillEdit::LegendRequiredElite(l.code);
            const std::string reason=duplicate?"Already selected in the other slot.":
                incompatible&&required?std::string("Requires ")+required+" in every affected Loadout.":"";
            add(l.code,l.name,AlterEgo::ArtworkRequest::SkillKey(l.swap),l.icon,
                duplicate||(!selected&&incompatible),selected,reason);
        }
    }else if(pets.empty()){
        RenderSpinner("Loading pets...");AlterEgo::GW2API::FetchPetsAsync();
    }else for(const auto& p:pets)add(p.id,p.name,AlterEgo::ArtworkRequest::PetKey(p.id),p.icon,
        !PairChoiceAllowed(other,p.id),current==p.id);
    if(!options.empty()){
        namespace UI=AlterEgo::UI;
        const float iconSize=30.f,pitch=UI::CatalogRowHeight(iconSize);
        if(AlterEgo::UI::BeginChild("##companion_options",ImVec2(280.f,std::min(360.f,pitch*options.size())),true)){
            UI::CatalogLines(static_cast<int>(options.size()),pitch,0.f,[&](int index){
                const auto& option=options[index];
                ImGui::PushID(static_cast<int>(option.id));
                const auto hit=UI::CatalogRow(index,option.selected,option.artwork,option.url,option.label,"",
                    {},option.disabled,-1,[&]{
                        const auto value=ResolveProfessionChoice(legend,option.id);
                        RenderCompanionTooltip(value,!option.reason.empty()?option.reason:
                            option.disabled?"Already selected in the other slot.":"");
                    },iconSize,true);
                UI::EntityContext("##pair_option_actions",[&]{ProfessionChoiceActions(legend,ResolveProfessionChoice(legend,option.id));});
                if(hit.clicked&&!option.disabled){if(!option.selected){next=option.id;changed=true;}ImGui::CloseCurrentPopup();}
                ImGui::PopID();
            });
        }
        ImGui::EndChild();
    }else if(!query.empty())ImGui::TextDisabled("No matching companions.");
    ImGui::EndPopup();
    return changed;
}

// The catalog defines associated skills, not the equipped bar or active
// stance. No synthesis of character-specific utility order or missing variants.
// The same read-only skill renderer retains tooltips and native links.
void RenderCompanionAssociatedSkills(const ProfessionChoiceDisplay& choice, float size){
    if(choice.skills.empty()){
        ImGui::TextDisabled("%s",choice.skillsKnown?"No associated skills reported":"Associated skills not retrieved");
        return;
    }
    ImGui::TextDisabled("%s",choice.skillsKnown?"Catalog skills (reference)":"Catalog skills (partial)");
    ImGui::PushID("associated_skills");
    const int columns=AlterEgo::SkillEdit::IconColumns(ImGui::GetContentRegionAvail().x,size,ImGui::GetStyle().ItemSpacing.x,static_cast<int>(choice.skills.size()));
    for(size_t i=0;i<choice.skills.size();++i){
        if(i%static_cast<size_t>(columns))ImGui::SameLine();
        ImGui::PushID(static_cast<int>(i));
        const auto& ref=choice.skills[i];
        RenderSkillIconCore(ref.id,size,false,true,{},AlterEgo::PublicCatalog::RoleLabel(ref.role));
        ImGui::PopID();
    }
    ImGui::PopID();
}
// Four positional values: terrestrial 1/2, aquatic 1/2. Each caller owns
// its source projection and commit boundary; rendering does not save data.
uint32_t CanonicalCompanionIdentity(bool legend, uint32_t id){
    return legend&&id<=255?static_cast<uint32_t>(AlterEgo::PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(id))):id;
}
bool CompanionPairConflict(bool legend, const AlterEgo::SkillEdit::CompanionProjection& slots, int env){
    return AlterEgo::SkillEdit::CompanionPairContext(slots,env,[&](uint32_t id){return CanonicalCompanionIdentity(legend,id);})==
        AlterEgo::SkillEdit::PairContext::Incompatible;
}
AlterEgo::SkillEdit::CompanionProjection LiveCompanionSlots(const AlterEgo::BuildTemplate& bt, bool legend){
    return AlterEgo::SkillEdit::JsonCompanionSlots(LiveCompanionPayload(bt,legend),legend?255u:UINT32_MAX);
}
// The optional recorded-configuration renderer belongs inside the same
// position and environment ID scope as its stance, never in a detached bar.
using StancePositionRenderer=std::function<void(size_t,size_t)>;
static uint8_t RenderProfessionPairSection(bool legend,AlterEgo::SkillEdit::CompanionProjection& slots,
                                        bool editable,const std::vector<AlterEgo::SkillEdit::EliteContext>& contexts={},
                                        const StancePositionRenderer& configuration={},bool authoritativeLive=false,bool showAquatic=true) {
    auto& values=slots.values;
    ImGui::PushID(legend?"legend_pairs":"pet_pairs");
    if(legend)AlterEgo::GW2API::FetchLegendsAsync();
    else AlterEgo::GW2API::FetchPetsAsync();
    // Demand only the selected companions' skills; the canonical skill owner
    // handles cache hits, deduplication, existing claims and retry policy.
    std::vector<uint32_t> missing;
    for(auto id:values)if(id){
        const auto choice=ResolveProfessionChoice(legend,id);
        for(const auto& skill:choice.skills)if(skill.id)missing.push_back(skill.id);
    }
    if(!missing.empty()){
        std::sort(missing.begin(),missing.end());missing.erase(std::unique(missing.begin(),missing.end()),missing.end());
        AlterEgo::GW2API::FetchSkillDetailsAsync(missing);
    }
    uint8_t changed=0;
    for(int env=0;env<2;++env){
        if(env&&!showAquatic&&!editable&&!authoritativeLive)continue;
        ImGui::TextDisabled("%s",env?"Aquatic":"Terrestrial");
        if(!authoritativeLive&&CompanionPairConflict(legend,slots,env))
            ImGui::TextColored(AlterEgo::UI::WarningText,"Duplicate companion choices");
        for(int i=0;i<2;++i){
            const int slot=env*2+i,other=env*2+1-i;
            ImGui::PushID(slot);
            auto next=values[slot];
            const auto otherId=CanonicalCompanionIdentity(legend,values[other]);
            if(RenderProfessionPairChoice(legend,values[slot],values[other],next,editable,slots.Known(slot),slots.Unresolved(slot),contexts,slots,static_cast<size_t>(slot))&&
                AlterEgo::SkillEdit::PairChoiceAllowed(otherId,CanonicalCompanionIdentity(legend,next))&&
                (!legend||AlterEgo::SkillEdit::LegendSlotChoiceAllowed(slots,slot,next,contexts,
                    [](uint32_t id){return CanonicalCompanionIdentity(true,id);}))&&
                (values[slot]!=next||!slots.Known(slot)||slots.Unresolved(slot))){
                slots.Set(slot,next);changed|=static_cast<uint8_t>(1u<<slot);
            }
            if(values[slot]||(legend&&configuration)){
                ImGui::Indent(8.0f);
                if(values[slot])RenderCompanionAssociatedSkills(ResolveProfessionChoice(legend,values[slot]),30.0f);
                if(legend&&configuration)configuration(static_cast<size_t>(env),static_cast<size_t>(i));
                ImGui::Unindent(8.0f);
            }
            ImGui::PopID();
        }
    }
    ImGui::PopID();
    return changed;
}

// Cache-only context projection for saved configurations and manual edits.
template<class Build>
static nlohmann::json RevenantContextFor(const Build& build,const AlterEgo::SkillEdit::CompanionProjection& slots){
    using J=nlohmann::json;
    auto bar=[](const auto& b){return J{{"heal",b.heal},{"utilities",{b.utilities[0],b.utilities[1],b.utilities[2]}},{"elite",b.elite}};};
    return J{{"profession",build.profession},{"specializations",J::array({J{{"id",build.specializations[0].spec_id}},
        J{{"id",build.specializations[1].spec_id}},J{{"id",build.specializations[2].spec_id}}})},
        {"legend_codes",slots.values},{"skills",bar(build.terrestrial_skills)},{"aquatic_skills",bar(build.aquatic_skills)}};
}
nlohmann::json RevenantTypedContext(const AlterEgo::SavedBuild& build, const AlterEgo::SkillEdit::CompanionProjection& slots){
    auto result=RevenantContextFor<AlterEgo::SavedBuild>(build,slots);
    result["legend_codes"]=AlterEgo::SkillEdit::OverlayCompanionSlots(build.CompanionPayload(true),slots.values,255);
    if(build.rev_active_palettes)result["rev_active_palettes"]=*build.rev_active_palettes;
    if(build.inactive_rev_skills)result["inactive_rev_skills"]=*build.inactive_rev_skills;
    if(build.rev_inactive_context)result["rev_inactive_context"]=*build.rev_inactive_context;
    for(const auto* key:{"rev_stance_archive","rev_unresolved","rev_second_skills","rev_second_aquatic_skills"})
        if(build.rev_stance_source.contains(key))result[key]=build.rev_stance_source.at(key);
    for(size_t env=0;env<2;++env){
        const auto key=AlterEgo::SkillEdit::StanceBarKey(env,0);
        if(!build.rev_stance_source.is_object())continue;
        if(!build.rev_stance_source.contains(key)){
            if(!AlterEgo::SkillEdit::HasSkillSelection(AlterEgo::SkillEdit::JsonDisplayBar(result.at(key))))result.erase(key);
            continue;
        }
        const auto& raw=build.rev_stance_source.at(key);
        result[key]=AlterEgo::NativeLibrary::OverlayRecordedStanceBar(raw,result.at(key));
    }
    return result;
}
void RenderRevenantContextWarnings(const nlohmann::json& raw, const std::string& owner){
    for(const auto& issue:AlterEgo::GW2API::RevenantContextWarnings(raw)){
        ImGui::PushStyleColor(ImGuiCol_Text,AlterEgo::UI::WarningText);
        ImGui::TextWrapped("%s%s%s",owner.c_str(),owner.empty()?"":": ",issue.c_str());
        ImGui::PopStyleColor();
    }
}
// Shared explicit reorder action for the Loadout and native Stances
// editors. Evaluate cached membership only while the action menu is open.
static std::optional<uint32_t> QualifiedStanceOwnerThird(const std::array<uint32_t,3>& specs,
    const AlterEgo::SkillEdit::CompanionProjection& slots){
    using namespace AlterEgo;
    const auto elite=GW2API::RevenantEliteContext(specs);
    if(!elite)return std::nullopt;
    const auto canonical=[](uint32_t id){return CanonicalCompanionIdentity(true,id);};
    if(SkillEdit::QualifyLegends(slots,canonical).conflict)return std::nullopt;
    for(size_t i=0;i<slots.values.size();++i)
        if(slots.values[i]&&!SkillEdit::LegendSlotChoiceAllowed(slots,i,slots.values[i],{elite},canonical))return std::nullopt;
    return specs[2];
}
// Both manual editors use the same explicit configuration menu. Catalog
// membership supplies candidates; no order is selected until the user acts.
static std::optional<uint32_t> CommonStanceOwnerThird(const std::vector<std::optional<uint32_t>>& thirds){
    if(thirds.empty()||!thirds.front()||!std::all_of(thirds.begin(),thirds.end(),[&](const auto& value){return value==thirds.front();}))
        return std::nullopt;
    return thirds.front();
}
static bool RenderConfigureStanceBar(nlohmann::json& data,size_t env,size_t position,
    const std::vector<std::optional<uint32_t>>& ownerThirds){
    using namespace AlterEgo;
    const auto* key=SkillEdit::StanceBarKey(env,position);
    if(position==0){
        if(SkillEdit::HasSkillSelection(SkillEdit::JsonDisplayBar(data.value(key,nlohmann::json::object())))||
           SkillEdit::HasPaletteBarEvidence(SkillEdit::ReadPaletteEvidence(data),env!=0))return false;
    }else{
        const auto inactive=SkillEdit::ReadInactivePalettes(data);
        if(data.contains(key)||(inactive&&HasInactivePaletteGroup(*inactive,env)))return false;
    }
    if(!CommonStanceOwnerThird(ownerThirds))return false;
    const auto pair=SkillEdit::JsonCompanionSlots(data.value("legend_codes",nlohmann::json::array()),255);
    const auto first=pair.values[env*2],second=pair.values[env*2+1];
    if(!IndependentlyResolvableStance({first,second,*ownerThirds.front()},position,
        [](uint32_t id){return CanonicalCompanionIdentity(true,id);}))return false;
    const auto catalog=PublicCatalog::Get();
    const auto* definition=PublicCatalog::FindLegend(catalog->legends,position?second:first);
    if(!definition||!definition->heal||!definition->elite||!definition->utilities||definition->utilities->size()!=3)return false;
    ImGui::PushID("configure_stance");
    if(RenderActionButton("Configure utility order"))ImGui::OpenPopup("##configure_order");
    bool changed=false;
    if(ImGui::BeginPopup("##configure_order")){
        std::array<uint32_t,3> order={definition->utilities->at(0),definition->utilities->at(1),definition->utilities->at(2)};
        std::sort(order.begin(),order.end());
        auto name=[](uint32_t id){
            const auto skill=GW2API::GetSkillInfo(id);
            return skill&&!skill->name.empty()?skill->name:std::string("#")+std::to_string(id);
        };
        bool any=false;
        do{
            auto candidate=data;
            const std::array<uint32_t,5> ids={*definition->heal,order[0],order[1],order[2],*definition->elite};
            if(!SkillEdit::ConfigureStanceBar(candidate,env,position,ids,GW2API::ResolveEditableRevenantPalette,
                [](uint32_t id){return CanonicalCompanionIdentity(true,id);},GW2API::ResolveRevenantSkillPalette,*ownerThirds.front()))continue;
            any=true;
            const auto label=name(order[0])+" / "+name(order[1])+" / "+name(order[2]);
            if(UI::SelectableOption(label.c_str(),false)){data=std::move(candidate);changed=true;ImGui::CloseCurrentPopup();break;}
        }while(std::next_permutation(order.begin(),order.end()));
        if(!any)ImGui::TextDisabled("No complete context-qualified utility order available.");
        ImGui::EndPopup();
    }
    ImGui::PopID();return changed;
}
static bool RenderRecordedStanceUtilityActions(nlohmann::json& data,size_t env,bool inactive,
    const std::vector<std::optional<uint32_t>>& ownerThirds){
    using namespace AlterEgo;
    if(inactive){
        const auto values=SkillEdit::ReadInactivePalettes(data);
        if(!data.contains(SkillEdit::StanceBarKey(env,1))&&(!values||!HasInactivePaletteGroup(*values,env)))return false;
    }else if(!SkillEdit::HasPaletteBarEvidence(SkillEdit::ReadPaletteEvidence(data),env!=0)){
        const auto slots=SkillEdit::JsonDisplayBar(data.value(env?"aquatic_skills":"skills",nlohmann::json::object()));
        if(!slots[1].id||!slots[2].id||!slots[3].id)return false;
    }
    const auto ownerThird=CommonStanceOwnerThird(ownerThirds);
    ImGui::PushID(static_cast<int>(env));ImGui::PushID(inactive?"inactive_order":"active_order");
    const auto label="Reorder utilities";
    if(RenderActionButton(label))ImGui::OpenPopup("##utility_order");
    bool changed=false;
    if(ImGui::BeginPopup("##utility_order")){
        bool any=false;
        for(size_t swap=0;swap<2;++swap){
            auto candidate=data;
            std::array<size_t,3> order={0,1,2};std::swap(order[swap],order[swap+1]);
            const auto qualified=SkillEdit::ReorderRecordedStanceUtilities(candidate,env,inactive,order,
                GW2API::ResolveEditableRevenantPalette,[](uint32_t id){return CanonicalCompanionIdentity(true,id);},
                GW2API::ResolveRevenantSkillPalette,ownerThird);
            const bool allowed=qualified&&!ownerThirds.empty()&&std::all_of(ownerThirds.begin(),ownerThirds.end(),
                [&](const auto& third){return third&&*third==(*qualified)[2];});
            if(!allowed)continue;
            any=true;
            if(UI::SelectableOption(swap?"Swap utility 2 and 3":"Swap utility 1 and 2",false)){
                data=std::move(candidate);changed=true;ImGui::CloseCurrentPopup();break;
            }
        }
        if(!any)ImGui::TextDisabled("Utility order or owner context is not verified.");
        ImGui::EndPopup();
    }
    ImGui::PopID();ImGui::PopID();return changed;
}
static void RenderLoadoutConfigureStance(AlterEgo::SavedBuild& draft,size_t env,size_t position){
    using namespace AlterEgo;
    auto raw=RevenantTypedContext(draft,draft.CompanionSlots(true));
    raw["legend_codes"]=draft.CompanionPayload(true);
    if(!RenderConfigureStanceBar(raw,env,position,{QualifiedStanceOwnerThird(
        {draft.specializations[0].spec_id,draft.specializations[1].spec_id,draft.specializations[2].spec_id},draft.CompanionSlots(true))}))return;
    const auto* key=SkillEdit::StanceBarKey(env,position);
    if(position==0){
        const auto slots=SkillEdit::JsonDisplayBar(raw.at(key));
        auto& bar=env?draft.aquatic_skills:draft.terrestrial_skills;
        bar.heal=slots[0].id;bar.elite=slots[4].id;
        for(size_t i=0;i<3;++i)bar.utilities[i]=slots[i+1].id;
    }
    if(!draft.rev_stance_source.is_object())draft.rev_stance_source=nlohmann::json::object();
    draft.rev_stance_source[key]=raw.at(key);
    if(position==1&&!raw.contains(SkillEdit::StanceBarKey(env,0)))draft.rev_stance_source.erase(SkillEdit::StanceBarKey(env,0));
    if(raw.contains("rev_unresolved"))draft.rev_stance_source["rev_unresolved"]=raw.at("rev_unresolved");
    else draft.rev_stance_source.erase("rev_unresolved");
    MarkEditDirty();
}
static void RenderLoadoutStanceUtilityActions(AlterEgo::SavedBuild& draft,size_t env,bool inactive){
    using namespace AlterEgo;
    if(inactive&&!draft.rev_stance_source.contains(SkillEdit::StanceBarKey(env,1))&&(!draft.inactive_rev_skills||!HasInactivePaletteGroup(*draft.inactive_rev_skills,env)))return;
    auto raw=RevenantTypedContext(draft,draft.CompanionSlots(true));
    raw["legend_codes"]=draft.CompanionPayload(true);
    if(!RenderRecordedStanceUtilityActions(raw,env,inactive,{QualifiedStanceOwnerThird(
        {draft.specializations[0].spec_id,draft.specializations[1].spec_id,draft.specializations[2].spec_id},draft.CompanionSlots(true))}))return;
    if(inactive){
        const auto key=SkillEdit::StanceBarKey(env,1);
        if(raw.contains(key))draft.rev_stance_source[key]=raw.at(key);
        else draft.inactive_rev_skills=SkillEdit::ReadInactivePalettes(raw);
    }
    else{
        const auto slots=SkillEdit::JsonDisplayBar(raw.at(env?"aquatic_skills":"skills"));
        auto& bar=env?draft.aquatic_skills:draft.terrestrial_skills;
        for(size_t i=0;i<3;++i)bar.utilities[i]=slots[i+1].id;
        draft.rev_active_palettes=SkillEdit::ReadPaletteEvidence(raw);
    }
    MarkEditDirty();
}
void RenderLiveProfessionPairs(const AlterEgo::BuildTemplate& bt) {
    if(bt.profession!="Ranger"&&bt.profession!="Revenant")return;
    const bool legend=bt.profession=="Revenant";
    ImGui::Spacing();RenderSectionHeader(legend?AlterEgo::Composable::kStancesLabel:"Pets",AlterEgo::UI::SectionGold);
    auto slots=LiveCompanionSlots(bt,legend);
    RenderProfessionPairSection(legend,slots,false,{},[&](size_t env,size_t position){
        if(position==0){
            ImGui::TextDisabled("Recorded template skills");
            RenderSkillBarPreview(AlterEgo::GW2API::ProjectLiveSkills(bt,env!=0).slots,ICON_SIZE,env!=0);
        }else ImGui::TextDisabled("Utility order not reported");
    },true);
}


static std::string InfusionPositionLabel(const AlterEgo::GearEdit::InfusionPosition& requirement) {
    if(!requirement.attribute.empty())return std::string("Stat: ")+InfusionAttributeLabel(requirement.attribute);
    if(!requirement.exactId)return "Exact: (choose item)";
    const auto item=AlterEgo::GW2API::GetItemInfo(requirement.exactId);
    const auto id="#"+std::to_string(requirement.exactId);
    return item&&!item->name.empty()?"Exact: "+item->name+" ("+id+")":"Exact: "+id+" (metadata pending)";
}
static bool RenderInfusionPositionSelect(const std::string& label,bool selected) {
    const float width=std::max(1.0f,ImGui::GetContentRegionAvail().x-
        AlterEgo::UI::CompactButtonWidth("X")-ImGui::GetStyle().ItemSpacing.x);
    const bool clicked=ImGui::Selectable(label.c_str(),selected,0,ImVec2(width,0));
    if(ImGui::IsItemHovered())ImGui::SetTooltip("%s",label.c_str());
    return clicked;
}
static bool RenderInfusionRemoveButton() {
    ImGui::SameLine();
    const bool clicked=AlterEgo::UI::SmallButton("X##removeInfusion");
    if(ImGui::IsItemHovered())ImGui::SetTooltip("Remove infusion");
    return clicked;
}
// Same local catalog, matching mode, full uint32 item IDs and display for both
// private gear customization and native component editors.
static void RenderInfusionPositionPicker(AlterEgo::GearEdit::InfusionPosition requirement,
        uint32_t& exactInput,const char* query,float resultsHeight,
        const std::function<void(const AlterEgo::GearEdit::InfusionPosition&)>& apply) {
    if(resultsHeight==0.f)resultsHeight=-std::max(1.f,ImGui::GetStyle().ItemSpacing.y);
    const bool flexible=!requirement.attribute.empty();
    if(ImGui::RadioButton("By Attribute",flexible)&&!flexible){requirement.attribute="Power";apply(requirement);}
    ImGui::SameLine();
    if(ImGui::RadioButton("Exact item",!flexible)&&flexible){
        requirement.attribute.clear();exactInput=requirement.exactId;apply(requirement);
    }
    if(!requirement.attribute.empty()){
        ImGui::TextWrapped("Matches any positive amount of this attribute. Agony resistance and cosmetic appearance are ignored.");
        AlterEgo::UI::BeginChild("##infusionAttributes",ImVec2(0,resultsHeight),true);
        const auto searchWords=AlterEgo::Search::Words(query?query:"");
        for(const auto* key:kInfusionStatNames){
            const auto* label=InfusionAttributeLabel(key);
            if(!AlterEgo::Search::Matches(label,searchWords))continue;
            if(ImGui::Selectable(label,requirement.attribute==key)){requirement.attribute=key;apply(requirement);}
        }
        ImGui::EndChild();
        return;
    }
    ImGui::TextWrapped("%s",InfusionPositionLabel(requirement).c_str());
    ImGui::SetNextItemWidth(130.0f);
    ImGui::InputScalar("Item ID",ImGuiDataType_U32,&exactInput);
    auto setExact=[&](uint32_t id){
        requirement.exactId=id;requirement.attribute.clear();exactInput=id;apply(requirement);
        if(id&&!AlterEgo::GW2API::GetItemInfo(id))AlterEgo::GW2API::FetchItemDetailsAsync({id});
    };
    if(exactInput&&RenderActionButton("Set exact ID"))setExact(exactInput);
    if(query&&*query){
        const auto entries=AlterEgo::GW2API::SearchKnownInfusions(query,100,false);
        AlterEgo::UI::BeginChild("##knownInfusions",ImVec2(0,resultsHeight),true);
        for(const auto& entry:entries){
            ImGui::PushID(static_cast<int>(entry.second));
            const std::string label=entry.first+" (#"+std::to_string(entry.second)+")";
            if(ImGui::Selectable(label.c_str(),requirement.exactId==entry.second))setExact(entry.second);
            AlterEgo::UI::EntityContext("##infusion_catalog_actions",[&]{CopyEntityMenu(entry.first,AlterEgo::LINK_ITEM,entry.second);});
            ImGui::PopID();
        }
        if(entries.empty())ImGui::TextDisabled("No cached matches. Enter an item ID instead.");
        ImGui::EndChild();
    }else ImGui::TextDisabled("Use Search to filter cached infusion names.");
}

// Clipboard is typed and local to Alter Ego. Copying across slot types never
// transfers an incompatible exact item ID or overwrites a weapon type.
using GearCopyField=AlterEgo::GearEdit::CopyField;
struct GearClipboard {
    bool valid = false;
    GearCopyField field = GearCopyField::All;
    std::string slot;
    AlterEgo::BuildGearSlot data;
    uint32_t relicId = 0;
    std::string relicName;
};
static GearClipboard g_GearClipboard;
static bool GearSlotBlocked(const AlterEgo::SavedBuild& b, const std::string& slot) {
    if (!IsOffhandSlot(slot)) return false;
    auto it = b.gear.find(slot == "WeaponA2" ? "WeaponA1" : "WeaponB1");
    return it != b.gear.end() && IsWeaponTwoHanded(b.profession,it->second.weapon_type);
}
// Both native editors use this same exact-item capacity resolver. Local
// metadata only; rendering and clipboard checks never fetch item details.
AlterEgo::GearEdit::SocketCapacity ResolveGearInfusionCapacity(const std::string& slot, const std::string& profession, const std::string& weaponType, uint32_t itemId, bool blocked) {
    using namespace AlterEgo::GearEdit;
    const bool two=weaponType.empty()||IsWeaponTwoHanded(profession,weaponType);
    std::optional<size_t> sockets;
    if(itemId){
        const auto info=AlterEgo::GW2API::GetItemInfo(itemId);
        if(info&&info->details.is_object()&&info->details.contains("infusion_slots")&&
            info->details["infusion_slots"].is_array())sockets=info->details["infusion_slots"].size();
    }
    return ResolveSocketCapacity(InfusionCapacity(slot,two,blocked),sockets);
}
static int GearInfusionCapacity(const AlterEgo::SavedBuild& b,const std::string& slot,
    bool* capacityVerified=nullptr) {
    if(capacityVerified)*capacityVerified=false;
    if(AlterEgo::GetInfusionMode(b)!=AlterEgo::InfusionMode::Slots)return 0;
    const auto it=b.gear.find(slot);
    const auto capacity=ResolveGearInfusionCapacity(slot,b.profession,
        it==b.gear.end()?std::string{}:it->second.weapon_type,it==b.gear.end()?0:it->second.item_id,GearSlotBlocked(b,slot));
    if(capacityVerified)*capacityVerified=capacity.verified;
    return capacity.limit;
}
static int GearSigilCapacity(const AlterEgo::SavedBuild& b,const std::string& slot) {
    if(!IsWeaponSlot(slot)||GearSlotBlocked(b,slot))return 0;
    const auto it=b.gear.find(slot);
    if(it==b.gear.end()||it->second.weapon_type.empty())return 0;
    return AlterEgo::GearEdit::SigilCapacity(slot,IsWeaponTwoHanded(b.profession,it->second.weapon_type));
}
static bool GearGroupIncludes(const std::string& group,const std::string& slot){
    return group=="All"||(group=="Armor"&&IsArmorSlot(slot))||(group=="Weapons"&&IsWeaponSlot(slot))||(group=="Trinkets"&&IsTrinketSlot(slot));
}
template<class Can,class Apply> static void RenderInfusionGroupActions(bool valid,Can can,Apply apply){
    if(!AlterEgo::UI::BeginActionMenu("Copy to Other Slots",AlterEgo::UI::MenuIcon::Copy,valid))return;
    for(const auto* group:{"Armor","Weapons","Trinkets","All"})
        if(AlterEgo::UI::MenuAction(group,AlterEgo::UI::MenuIcon::Copy,can(group),"No compatible recorded positions or verified sockets."))apply(group);
    ImGui::EndMenu();
}
// Both equipment editors share the same physical infusion menu. The
// notification and group callbacks retain their independent draft ownership.
template<class Changed,class CanGroup,class ApplyGroup>
static bool RenderInfusionPositionMenu(AlterEgo::BuildGearSlot& value,size_t index,
    const std::string& slot,AlterEgo::GearEdit::SocketCapacity capacity,
    Changed changed,CanGroup canGroup,ApplyGroup applyGroup){
    using namespace AlterEgo::GearEdit;
    const auto req=InfusionPositionAt(value,index);
    const bool entities=RenderGearEntityMenu(ItemMenuEntity("Infusion",req.exactId),{}, {},{}, {},true);
    GearClipboard snapshot;snapshot.field=CopyField::Infusions;snapshot.slot=slot;
    snapshot.valid=CaptureInfusionPosition(snapshot.data,value,index);
    const bool compatible=g_GearClipboard.valid&&g_GearClipboard.field==CopyField::Infusions&&
        CanPasteInfusionPosition(value,index,g_GearClipboard.data,capacity);
    bool remove=false;
    AlterEgo::UI::RenderFieldConfigurationMenu(entities,snapshot.valid,compatible,true,
        [&]{g_GearClipboard=snapshot;},
        [&]{if(PasteInfusionPosition(value,index,g_GearClipboard.data,capacity))changed();},
        [&]{
            if(AlterEgo::UI::MenuAction("Fill This Item",AlterEgo::UI::MenuIcon::Copy,
                snapshot.valid&&CanFillInfusionPositions(value,snapshot.data,capacity),
                "Requires verified socket capacity and no excess imported positions."))
                if(FillInfusionPositions(value,snapshot.data,capacity))changed();
            RenderInfusionGroupActions(snapshot.valid,
                [&](const auto& group){return canGroup(snapshot,group);},
                [&](const auto& group){applyGroup(snapshot,group);});
        },[&]{remove=true;});
    return remove;
}
static bool GearSameGroup(const std::string& a,const std::string& b) {
    return (IsArmorSlot(a) && IsArmorSlot(b)) ||
           (IsWeaponSlot(a) && IsWeaponSlot(b)) ||
           (IsTrinketSlot(a) && IsTrinketSlot(b));
}
static bool GearCanPaste(const AlterEgo::SavedBuild& b,const std::string& slot,const GearClipboard& c) {
    if (!c.valid || GearSlotBlocked(b,slot)) return false;
    // These deliberate identity edits use field adapters, not whole-slot paste.
    if(c.field==GearCopyField::WeaponType||c.field==GearCopyField::ExactItem)return false;
    if (c.field == GearCopyField::Relic) return slot == "Relic";
    if (!IsArmorSlot(slot) && !IsTrinketSlot(slot) && !IsWeaponSlot(slot)) return false;
    if (c.field == GearCopyField::Stats) return !IsWeaponSlot(slot) || GearSigilCapacity(b,slot) > 0;
    if (c.field == GearCopyField::Infusions) return AlterEgo::GetInfusionMode(b)==AlterEgo::InfusionMode::Slots && GearInfusionCapacity(b,slot) > 0 &&
        (!IsWeaponSlot(slot) || GearSigilCapacity(b,slot) > 0);
    if (c.field == GearCopyField::Upgrade)
        return (IsArmorSlot(c.slot) && IsArmorSlot(slot)) ||
            (IsWeaponSlot(c.slot) && GearSigilCapacity(b,slot) > 0);
    if (!GearSameGroup(slot,c.slot)) return false;
    if (!IsWeaponSlot(slot) || GearSigilCapacity(b,slot) > 0) return true;
    if (c.data.weapon_type.empty()) return false;
    const auto weapons = AlterEgo::GW2API::GetProfessionWeapons(b.profession);
    if (!weapons) return false;
    const auto it = weapons->find(c.data.weapon_type);
    return it != weapons->end() && AlterEgo::EquipmentChoice::WeaponTypeEligible(
        slot,it->first,it->second.mainhand,it->second.offhand,it->second.two_handed);
}
static void ExpandSharedRune(AlterEgo::SavedBuild& b) {
    if (!b.rune_id && b.rune_name.empty()) return;
    bool explicitRunes = false;
    for (const auto& entry : b.gear)
        if (IsArmorSlot(entry.first) && (entry.second.rune_id || !entry.second.rune.empty()))
            explicitRunes = true;
    if (!explicitRunes) for (auto& entry : b.gear) if (IsArmorSlot(entry.first)) {
        entry.second.rune = b.rune_name; entry.second.rune_id = b.rune_id;
    }
    b.rune_id = 0; b.rune_name.clear();
}
static void MarkGearEditDirty(const AlterEgo::SavedBuild& b) {
    if(&b==&AlterEgo::LibraryRuntime::Draft().gearDialogDraft)AlterEgo::LibraryRuntime::Draft().gearDialogDirty=true;
    else MarkEditDirty();
}
static void ApplyGearClipboard(AlterEgo::SavedBuild& b,const std::string& slot,const GearClipboard& c,bool groupCopy=false) {
    if (!GearCanPaste(b,slot,c)) return;
    if (c.field == GearCopyField::Relic) {
        b.relic_id = c.relicId; b.relic_name = c.relicName;
        auto it = b.gear.find("Relic");
        if (it != b.gear.end()) it->second.item_id = c.relicId;
        MarkGearEditDirty(b); return;
    }
    if ((c.field == GearCopyField::All || c.field == GearCopyField::Upgrade) && IsArmorSlot(slot))
        ExpandSharedRune(b);
    auto& dest = b.gear[slot]; dest.slot = slot;
    if (c.field == GearCopyField::All && IsWeaponSlot(slot) && dest.weapon_type.empty()) {
        dest.weapon_type = c.data.weapon_type;
        dest.item_id = 0;
        if (IsMainhandSlot(slot) && IsWeaponTwoHanded(b.profession,dest.weapon_type)) {
            b.gear.erase(slot == "WeaponA1" ? "WeaponA2" : "WeaponB2");
        }
    }
    if (c.field == GearCopyField::All || c.field == GearCopyField::Stats) {
        AlterEgo::GearEdit::CopyStats(dest,c.data);
    }
    if (c.field == GearCopyField::All || c.field == GearCopyField::Upgrade) {
        if (IsArmorSlot(slot)) AlterEgo::GearEdit::CopyRune(dest,c.data);
        if (IsWeaponSlot(slot)) AlterEgo::GearEdit::CopySigils(dest,c.data,GearSigilCapacity(b,slot));
    }
    if ((c.field == GearCopyField::All || c.field == GearCopyField::Infusions) &&
        AlterEgo::GetInfusionMode(b)==AlterEgo::InfusionMode::Slots) {
        bool capacityVerified=false;
        const int capacity=GearInfusionCapacity(b,slot,&capacityVerified);
        if(capacity>0){
            if(groupCopy)AlterEgo::GearEdit::CopyInfusionGroupSlot(dest,c.data,{capacity,capacityVerified});
            else AlterEgo::GearEdit::CopyInfusions(dest,c.data,capacity,capacityVerified);
        }
    }
    MarkGearEditDirty(b);
}
static void ClearGearSlot(AlterEgo::SavedBuild& b,const std::string& slot,GearCopyField field) {
    if(GearSlotBlocked(b,slot))return;
    if (slot == "Relic") { b.relic_id = 0; b.relic_name.clear(); b.gear.erase(slot); MarkGearEditDirty(b); return; }
    if (IsArmorSlot(slot) && (field == GearCopyField::All || field == GearCopyField::Upgrade)) ExpandSharedRune(b);
    auto it = b.gear.find(slot);
    if (it == b.gear.end()) return;
    if (field == GearCopyField::All) {
        // Do not invalidate a pending child draft through an outside clear.
        if (&b!=&AlterEgo::LibraryRuntime::Draft().gearDialogDraft && AlterEgo::LibraryRuntime::Draft().gearDialogOpen && AlterEgo::LibraryRuntime::Draft().gearDialogBuildId == b.id)return;
        b.gear.erase(it);
    } else {
        auto& item = it->second;
        if (field == GearCopyField::Stats) { item.stat_id = 0; item.stat_name.clear(); }
        if (field == GearCopyField::Upgrade) {
            item.rune_id = item.sigil_id = item.sigil2_id = 0;
            item.rune.clear(); item.sigil.clear(); item.sigil2.clear();
        }
        if (field == GearCopyField::Infusions && AlterEgo::GetInfusionMode(b)==AlterEgo::InfusionMode::Slots) {
            AlterEgo::GearEdit::ClearInfusions(item);
        }
    }
    MarkGearEditDirty(b);
}
static GearClipboard CaptureGearClipboard(const AlterEgo::SavedBuild& b,const std::string& slot,GearCopyField field) {
    GearClipboard c; c.valid = true; c.slot = slot; c.field = field;
    auto it = b.gear.find(slot); if (it != b.gear.end()) c.data = it->second;
    if (IsArmorSlot(slot) && c.data.rune.empty() && !c.data.rune_id) {
        bool any = false;
        for (const auto& entry : b.gear) if (IsArmorSlot(entry.first) &&
            (entry.second.rune_id || !entry.second.rune.empty())) any = true;
        if (!any) { c.data.rune = b.rune_name; c.data.rune_id = b.rune_id; }
    }
    c.relicId = b.relic_id; c.relicName = b.relic_name;
    if(field==GearCopyField::Infusions)
        c.valid=AlterEgo::GearEdit::HasInfusionRequirements(c.data);
    return c;
}
static bool GearInfusionGroupEligible(const AlterEgo::SavedBuild& b,const std::string& slot,const GearClipboard& c,const std::string& group){
    if(slot==c.slot||!GearGroupIncludes(group,slot)||!GearCanPaste(b,slot,c))return false;
    const auto it=b.gear.find(slot);if(it==b.gear.end())return false;
    bool verified=false;const int limit=GearInfusionCapacity(b,slot,&verified);
    return AlterEgo::GearEdit::InfusionGroupTargetCount(it->second,c.data,{limit,verified})>0;
}
static bool GearInfusionGroupAvailable(const AlterEgo::SavedBuild& b,const GearClipboard& c,const std::string& group){
    for(const auto& slot:AlterEgo::GearEdit::BulkSlots(b.gear))if(GearInfusionGroupEligible(b,slot,c,group))return true;
    return false;
}
static void CopyGearToGroup(AlterEgo::SavedBuild& b,const GearClipboard& c,const std::string& group) {
    // Terrestrial planning may populate armor/trinkets; optional aquatic
    // slots participate only when they already have recorded equipment.
    std::vector<std::string> slots;
    for (const auto& s : AlterEgo::GearEdit::BulkSlots(b.gear)) {
        if ((c.field == GearCopyField::Infusions || IsWeaponSlot(s)) &&
            !b.gear.count(s)) continue;
        if (IsWeaponSlot(s) && GearSigilCapacity(b,s) == 0) continue;
        if(c.field==GearCopyField::Infusions){
            if(GearInfusionGroupEligible(b,s,c,group))slots.push_back(s);
        }else if(s!=c.slot&&GearGroupIncludes(group,s))slots.push_back(s);
    }
    for (const auto& slot : slots) ApplyGearClipboard(b,slot,c,true);
}
static void CopySingleUpgradeToGroup(AlterEgo::SavedBuild& b,const GearClipboard& clip,size_t index){
    const bool armor=IsArmorSlot(clip.slot);
    if(armor)ExpandSharedRune(b);
    for(const auto& slot:AlterEgo::GearEdit::BulkSlots(b.gear)){
        if(slot==clip.slot||!GearSameGroup(slot,clip.slot)||GearSlotBlocked(b,slot))continue;
        if(!armor&&!b.gear.count(slot))continue;
        const int capacity=armor?1:GearSigilCapacity(b,slot);
        if(capacity<=static_cast<int>(index))continue;
        auto& dest=b.gear[slot];dest.slot=slot;
        if(AlterEgo::GearEdit::CopyUpgradePosition(dest,clip.data,armor,index,capacity))MarkGearEditDirty(b);
    }
}
static void CopyWeaponSetSigils(AlterEgo::SavedBuild& b,const std::string& source) {
    if (!IsWeaponSlot(source)||AlterEgo::EquipmentChoice::IsAquaticWeaponSlot(source)) return;
    const std::string from = source.substr(0,7), to = from == "WeaponA" ? "WeaponB" : "WeaponA";
    std::vector<std::pair<uint32_t,std::string>> pattern;
    for (const auto& suffix : {"1","2"}) {
        const auto slot = from + suffix;
        auto it = b.gear.find(slot);
        if (it == b.gear.end() || !GearSigilCapacity(b,slot)) continue;
        const auto& s = it->second;
        pattern.push_back({s.sigil_id,s.sigil});
        if (GearSigilCapacity(b,slot) == 2) pattern.push_back({s.sigil2_id,s.sigil2});
    }
    if (pattern.empty()) return;
    size_t index = 0;
    for (const auto& suffix : {"1","2"}) {
        const auto slot = to + suffix;
        const int capacity = GearSigilCapacity(b,slot);
        if (!capacity) continue;
        auto& s = b.gear.at(slot);
        auto first = pattern[index++ % pattern.size()];
        s.sigil_id = first.first; s.sigil = first.second;
        s.sigil2_id = 0; s.sigil2.clear();
        if (capacity == 2) {
            auto second = pattern[index++ % pattern.size()];
            s.sigil2_id = second.first; s.sigil2 = second.second;
        }
    }
    MarkGearEditDirty(b);
}
static void RenderGearEditContext(AlterEgo::SavedBuild& b,const std::string& slot,bool& clearAfter) {
    if (!ImGui::BeginPopupContextItem("##gear_edit_context")) return;
    const bool relic = slot == "Relic";
    const auto saved=b.gear.find(slot);
    const bool entities=RenderSavedGearEntityMenu(saved!=b.gear.end()?&saved->second:nullptr,
        relic,b.relic_id,b.relic_name,true);
    {
    AlterEgo::UI::MenuSection config("configuration",entities?"Configuration":nullptr,entities);
    auto capture = [&](GearCopyField field) { return CaptureGearClipboard(b,slot,field); };
    if (AlterEgo::UI::MenuAction("Edit",AlterEgo::UI::MenuIcon::Edit)) {
        auto c = capture(GearCopyField::All); c.data.slot = slot;
        OpenGearDialog(b.id,slot,c.data);
    }
    if (AlterEgo::UI::BeginActionMenu("Copy",AlterEgo::UI::MenuIcon::Copy)) {
        if (ImGui::MenuItem(relic ? "Relic" : "Configuration")) g_GearClipboard = capture(relic ? GearCopyField::Relic : GearCopyField::All);
        if (!relic) {
            if (ImGui::MenuItem("Stats")) g_GearClipboard = capture(GearCopyField::Stats);
            if ((IsArmorSlot(slot) || IsWeaponSlot(slot)) && ImGui::MenuItem("Rune / Sigils")) g_GearClipboard = capture(GearCopyField::Upgrade);
            if (GearInfusionCapacity(b,slot) && ImGui::MenuItem("Infusions")) g_GearClipboard = capture(GearCopyField::Infusions);
        }
        ImGui::EndMenu();
    }
    if (AlterEgo::UI::MenuAction("Paste",AlterEgo::UI::MenuIcon::Paste,GearCanPaste(b,slot,g_GearClipboard)))
        ApplyGearClipboard(b,slot,g_GearClipboard);
    if (!relic) {
        if (AlterEgo::UI::BeginActionMenu("Copy to all slots",AlterEgo::UI::MenuIcon::Copy)) {
            const std::string group = IsArmorSlot(slot) ? "Armor" : IsWeaponSlot(slot) ? "Weapons" : "Trinkets";
            if (ImGui::MenuItem("Configuration")) CopyGearToGroup(b,capture(GearCopyField::All),group);
            if (ImGui::MenuItem("Stats")) CopyGearToGroup(b,capture(GearCopyField::Stats),group);
            if ((IsArmorSlot(slot) || IsWeaponSlot(slot)) && ImGui::MenuItem("Rune / Sigils")) CopyGearToGroup(b,capture(GearCopyField::Upgrade),group);
            if (GearInfusionCapacity(b,slot) && ImGui::BeginMenu("Infusions")) {
                auto clip=capture(GearCopyField::Infusions);
                bool verified=false;const int limit=GearInfusionCapacity(b,slot,&verified);
                const bool canFill=verified&&saved!=b.gear.end()&&AlterEgo::GearEdit::InfusionGroupTargetCount(saved->second,clip.data,{limit,verified})>0;
                if(AlterEgo::UI::MenuAction("This item (fill slots)",AlterEgo::UI::MenuIcon::Copy,canFill,"Requires verified socket capacity and compatible recorded requirements."))
                    ApplyGearClipboard(b,slot,clip,true);
                RenderInfusionGroupActions(clip.valid,[&](const auto& group){return GearInfusionGroupAvailable(b,clip,group);},
                    [&](const auto& group){CopyGearToGroup(b,clip,group);});
                ImGui::EndMenu();
            }
            if (IsWeaponSlot(slot) && !AlterEgo::EquipmentChoice::IsAquaticWeaponSlot(slot) && ImGui::MenuItem("Sigils to other weapon set")) CopyWeaponSetSigils(b,slot);
            ImGui::EndMenu();
        }
    }
    if (AlterEgo::UI::BeginActionMenu("Clear",AlterEgo::UI::MenuIcon::Delete)) {
        if (ImGui::MenuItem(relic ? "Relic" : "Entire slot")) clearAfter = true;
        if (!relic) {
            if (ImGui::MenuItem("Stats")) ClearGearSlot(b,slot,GearCopyField::Stats);
            if ((IsArmorSlot(slot) || IsWeaponSlot(slot)) && ImGui::MenuItem("Rune / Sigils")) ClearGearSlot(b,slot,GearCopyField::Upgrade);
            if (GearInfusionCapacity(b,slot) && ImGui::MenuItem("Infusions")) ClearGearSlot(b,slot,GearCopyField::Infusions);
        }
        ImGui::EndMenu();
    }
    } // configuration ID scope
    ImGui::EndPopup();
}


static bool RenderGearFieldCard(const char* id,ImVec2 pos,float width,float height,bool selected,bool interactive=true){
    auto* draw=ImGui::GetWindowDrawList();
    const ImVec2 end(pos.x+width,pos.y+height);
    draw->AddRectFilled(pos,end,selected?IM_COL32(50,60,70,200):IM_COL32(35,35,40,150),3.f);
    draw->AddRect(pos,end,selected?IM_COL32(100,160,220,255):IM_COL32(60,60,60,180),3.f);
    ImGui::SetCursorScreenPos(pos);
    if(interactive)return ImGui::InvisibleButton(id,ImVec2(width,height));
    ImGui::Dummy(ImVec2(width,height));return false;
}
// Shared field presentation used by both aggregate and standalone drafts.
static bool RenderGearIdentityCard(const char* id,const std::string& label,uint32_t icon,bool selected,
        bool interactive=true,bool reserveIcon=false){
    const auto pos=ImGui::GetCursorScreenPos();
    const float width=std::max(1.f,ImGui::GetContentRegionAvail().x);
    const float iconSize=(icon||reserveIcon)?24.f:0.f;
    const float wrap=std::max(1.f,width-12.f-(iconSize?iconSize+6.f:0.f));
    const float height=std::max(30.f,std::max(iconSize,ImGui::CalcTextSize(label.c_str(),nullptr,false,wrap).y)+8.f);
    const bool clicked=RenderGearFieldCard(id,pos,width,height,selected,interactive);
    auto* draw=ImGui::GetWindowDrawList();
    if(iconSize>0.f){
        const auto info=icon?AlterEgo::GW2API::GetItemInfo(icon):nullptr;
        auto* texture=info?AlterEgo::IconManager::GetOrRequestIcon(icon,info->icon_url):nullptr;
        const ImVec2 at(pos.x+4.f,pos.y+(height-iconSize)*.5f);
        if(texture&&texture->Resource)draw->AddImage(texture->Resource,at,ImVec2(at.x+iconSize,at.y+iconSize));
        else draw->AddRectFilled(at,ImVec2(at.x+iconSize,at.y+iconSize),IM_COL32(55,55,65,220));
    }
    draw->AddText(ImGui::GetFont(),ImGui::GetFontSize(),ImVec2(pos.x+6.f+(iconSize?iconSize+6.f:0.f),pos.y+4.f),
        IM_COL32(220,200,170,255),label.c_str(),nullptr,wrap);
    return clicked;
}
static std::string GearCatalogFieldLabel(const std::string& role,uint32_t id,const std::string& stored){
    const auto info=id?AlterEgo::GW2API::GetItemInfo(id):nullptr;
    const auto name=info&&!info->name.empty()?info->name:!stored.empty()?stored:id?"Item #"+std::to_string(id)+" (metadata pending)":"Choose item";
    return role+": "+name;
}
static std::string GearStatFieldLabel(uint32_t id,const std::string& stored){
    const auto info=id?AlterEgo::GW2API::GetItemStatInfo(id):nullptr;
    const auto name=info&&!info->name.empty()?info->name:!stored.empty()?stored:id?"Stat #"+std::to_string(id)+" (metadata pending)":"Choose stats";
    return "Stats: "+name;
}
static std::string GearWeaponLabel(const std::string& type){
    return type.empty()?"Weapon type: choose":std::string("Weapon type: ")+WeaponDisplayName(type);
}
static std::optional<std::pair<std::string,bool>> GearWeaponChoice(const std::string& profession,const std::string& slot,const std::string& type){
    using namespace AlterEgo::EquipmentChoice;
    if(type.empty())return std::make_pair(std::string{},false);
    if(profession.empty()){
        for(const auto& w:PhysicalWeaponTypes)if(CanonicalWeaponType(type)==w.name)
            return WeaponTypeEligible(slot,type,w.mainhand,w.offhand,w.twoHanded)?
                std::optional<std::pair<std::string,bool>>({w.name,w.twoHanded}):std::nullopt;
    }else if(auto defs=AlterEgo::GW2API::GetProfessionWeapons(profession)){
        for(const auto& [name,w]:*defs)if(CanonicalWeaponType(name)==CanonicalWeaponType(type))
            return WeaponTypeEligible(slot,type,w.mainhand,w.offhand,w.two_handed)?
                std::optional<std::pair<std::string,bool>>({name,w.two_handed}):std::nullopt;
    }
    return std::nullopt;
}
template<class Apply> static void RenderGearWeaponContext(const std::string& profession,const std::string& slot,
        const std::string& current,Apply apply){
    if(!ImGui::BeginPopupContextItem("##weapon_type_configuration"))return;
    const MenuEntity entity{"Weapon type",current.empty()?std::string{}:WeaponDisplayName(current),{}};
    const bool entities=RenderGearEntityMenu(entity,{}, {},{}, {},true);
    const auto& clip=g_GearClipboard;
    const auto allowed=clip.valid&&clip.field==GearCopyField::WeaponType?
        GearWeaponChoice(profession,slot,clip.data.weapon_type):std::optional<std::pair<std::string,bool>>{};
    AlterEgo::UI::RenderFieldConfigurationMenu(entities,!current.empty(),allowed.has_value(),!current.empty(),
        [&]{GearClipboard next;next.valid=true;next.field=GearCopyField::WeaponType;next.slot=slot;
            next.data.weapon_type=current;g_GearClipboard=std::move(next);},
        [&]{apply(allowed->first,allowed->second);},[]{},[&]{apply("",false);});
    ImGui::EndPopup();
}
static bool GearExactItemAllowed(uint32_t id,const std::string& slot,const std::string& profession,const std::string& weapon){
    if(!id)return true;
    const auto info=AlterEgo::GW2API::GetItemInfo(id);
    if(!info)return false;
    const auto field=[&](const char* key){
        if(!info->details.is_object())return std::string{};
        auto it=info->details.find(key);return it!=info->details.end()&&it->is_string()?it->get<std::string>():std::string{};
    };
    if(IsWeaponSlot(slot)&&!GearWeaponChoice(profession,slot,weapon).has_value())return false;
    return AlterEgo::EquipmentChoice::ExactItemMatchesSlot(slot,weapon,profession,info->type,field("type"),field("weight_class"));
}
template<class Apply> static void RenderExactGearField(const std::string& slot,const std::string& profession,
        const std::string& weapon,uint32_t id,uint32_t stat,const std::string& stored,
        uint32_t& candidate,Apply apply){
    ImGui::PushID("exact_item_field");
    const auto info=id?AlterEgo::GW2API::GetItemInfo(id):nullptr;
    const auto name=info&&!info->name.empty()?info->name:!stored.empty()?stored:id?"Item #"+std::to_string(id)+" (metadata pending)":"Not specified";
    if(RenderGearIdentityCard("##exact_item",std::string("Exact item: ")+name,id,ImGui::IsPopupOpen("##exact_item_picker"),true,true)){
        candidate=id;ImGui::OpenPopup("##exact_item_picker");
    }
    const bool hovered=ImGui::IsItemHovered();
    if(ImGui::BeginPopupContextItem("##exact_item_configuration")){
        const bool entities=RenderGearEntityMenu(ItemMenuEntity("Exact item",id,stored),{}, {},{}, {},true);
        const auto& clip=g_GearClipboard;
        const bool compatible=clip.valid&&clip.field==GearCopyField::ExactItem&&clip.data.item_id&&
            GearExactItemAllowed(clip.data.item_id,slot,profession,weapon);
        AlterEgo::UI::RenderFieldConfigurationMenu(entities,id!=0,compatible,id!=0||!stored.empty(),
            [&]{GearClipboard next;next.valid=true;next.field=GearCopyField::ExactItem;next.slot=slot;
                next.data.item_id=id;g_GearClipboard=std::move(next);},
            [&]{apply(clip.data.item_id);},[]{},[&]{apply(0);});
        ImGui::EndPopup();
    }
    if(hovered&&info)RenderSavedItemTooltip(id,stat);
    if(ImGui::BeginPopup("##exact_item_picker")){
        ImGui::SetNextItemWidth(180.f);ImGui::InputScalar("Item ID",ImGuiDataType_U32,&candidate);
        const auto selected=candidate?AlterEgo::GW2API::GetItemInfo(candidate):nullptr;
        if(candidate&&!selected){
            ImGui::TextDisabled("Item metadata is required to verify compatibility.");
            if(RenderActionButton("Fetch item data"))AlterEgo::GW2API::FetchItemDetailsAsync({candidate},true);
        }else if(candidate){
            ImGui::TextWrapped("%s",selected->name.empty()?"Unnamed item":selected->name.c_str());
            if(!GearExactItemAllowed(candidate,slot,profession,weapon))
                ImGui::TextWrapped("Item is not verified compatible with this slot and weapon type.");
        }else ImGui::TextDisabled("Zero clears exact item identity only.");
        const bool allowed=GearExactItemAllowed(candidate,slot,profession,weapon);
        if(AlterEgo::UI::MenuAction("Apply",AlterEgo::UI::MenuIcon::Edit,allowed,"Choose a verified compatible item.")){
            apply(candidate);ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::PopID();
}
// Shared customization layout: the current fields and the active catalog are
// different concepts. Standalone component windows use this same focused
// split when space permits, without exposing aggregate-only fields.
static bool BeginGearCustomizeColumns(float& height){
    const auto& style=ImGui::GetStyle();
    height=std::max(1.f,ImGui::GetContentRegionAvail().y-2*style.CellPadding.y-2*style.ItemSpacing.y-2.f);
    if(!ImGui::BeginTable("##custLayout",2,ImGuiTableFlags_BordersInnerV))return false;
    ImGui::TableSetupColumn("##custLeft",ImGuiTableColumnFlags_WidthFixed,220.f);
    ImGui::TableSetupColumn("##custRight",ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableNextRow();ImGui::TableNextColumn();
    AlterEgo::UI::BeginChild("##gear_fields",ImVec2(0,height),false);
    return true;
}
static void NextGearCustomizeColumn(float height){
    ImGui::EndChild();ImGui::TableNextColumn();
    AlterEgo::UI::BeginAnchoredListPane("##gear_catalog_pane",ImVec2(0,height),false);
}
static void EndGearCustomizeColumns(){ImGui::EndChild();ImGui::EndTable();}
template<class Query> static void RenderGearPickerSearch(Query& query){
    AlterEgo::UI::SearchField("gear_catalog","Search...",query);
}
template<class Draw> static void RenderGearPickerList(const char* id,Draw draw,ImVec2 size=ImVec2(0,0)){
    if(size.y==0.f)size.y=-std::max(1.f,ImGui::GetStyle().ItemSpacing.y);
    AlterEgo::UI::BeginChild(id,size,true);
    draw();
    ImGui::EndChild();
}
static void RenderGearCustomizeDialog() {
    if (!AlterEgo::LibraryRuntime::Draft().gearDialogOpen) return;
    if (!AlterEgo::LibraryRuntime::Draft().mode || AlterEgo::LibraryRuntime::Draft().gearDialogBuildId != AlterEgo::LibraryRuntime::Draft().draft.id) {
        AlterEgo::LibraryRuntime::Draft().gearDialogOpen = false;
        return;
    }

    ImGui::SetNextWindowSize(ImVec2(540, 440), ImGuiCond_FirstUseEver);
    AlterEgo::LibraryRuntime::Draft().gearDialogFocus.ApplyBeforeBegin();
    bool windowOpen=true;
    if (!AlterEgo::UI::BeginEditorWindow("Customize##GearDialog", &windowOpen)) {
        ImGui::End();
        return;
    }

    // The child owns a separate equipment draft; Cancel or the window close
    // button cannot modify the parent Loadout draft.
    AlterEgo::SavedBuild* editBuild=&AlterEgo::LibraryRuntime::Draft().gearDialogDraft;
    auto commitGear = [&]() { MarkGearEditDirty(*editBuild); };

    auto& gs = editBuild->gear[AlterEgo::LibraryRuntime::Draft().gearDialogSlot];
    gs.slot = AlterEgo::LibraryRuntime::Draft().gearDialogSlot;
    bool isArmor = IsArmorSlot(AlterEgo::LibraryRuntime::Draft().gearDialogSlot);
    bool isWeapon = IsWeaponSlot(AlterEgo::LibraryRuntime::Draft().gearDialogSlot);
    bool isRelic = (AlterEgo::LibraryRuntime::Draft().gearDialogSlot == "Relic");

    ImGui::TextDisabled("Save applies to the Loadout draft; save the Loadout to persist.");
    AlterEgo::UI::BeginChild("##gear_customize_body",ImVec2(0,-AlterEgo::UI::ActionFooterReserve("Apply")),false);
    // Two-column layout: left = current item, right = selector
    float columnsHeight=0.f;
    if (BeginGearCustomizeColumns(columnsHeight)) {
        // === LEFT: Current slot info ===
        ImGui::TextColored(ImVec4(0.7f, 0.85f, 1.0f, 1.0f), "%s", GearSlotDisplayName(AlterEgo::LibraryRuntime::Draft().gearDialogSlot));
        ImGui::Separator();

        const auto changeWeapon=[&](const std::string& next,bool twoHanded){
            const auto plan=AlterEgo::EquipmentChoice::PlanWeaponChange(AlterEgo::LibraryRuntime::Draft().gearDialogSlot,gs.weapon_type,next,twoHanded);
            if(!plan.changed)return;
            AlterEgo::GearEdit::ApplyWeaponChange(gs,next,plan);
            if(!plan.displacedOffhand.empty())editBuild->gear.erase(plan.displacedOffhand);
            const auto id=GetLegendaryWeaponId(next);
            if(id)AlterEgo::GW2API::FetchItemDetailsAsync({id});
            commitGear();
        };
        if(isWeapon){
            if(RenderGearIdentityCard("##weaponTypeArea",GearWeaponLabel(gs.weapon_type),GetLegendaryWeaponId(gs.weapon_type),AlterEgo::LibraryRuntime::Draft().gearSelectorTab==2,true,true)){
                AlterEgo::LibraryRuntime::Draft().gearSelectorTab=2;memset(AlterEgo::LibraryRuntime::Draft().gearStatSearch,0,sizeof(AlterEgo::LibraryRuntime::Draft().gearStatSearch));
            }
            RenderGearWeaponContext(editBuild->profession,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,gs.weapon_type,changeWeapon);
        }
        if(!isRelic)RenderExactGearField(AlterEgo::LibraryRuntime::Draft().gearDialogSlot,editBuild->profession,gs.weapon_type,
            gs.item_id,gs.stat_id,{},AlterEgo::LibraryRuntime::Draft().gearExactItemCandidate,[&](uint32_t next){
                if(gs.item_id!=next){gs.item_id=next;commitGear();}
            });

        if (isRelic) {
            if(RenderGearIdentityCard("##relicArea",GearCatalogFieldLabel("Relic",editBuild->relic_id,editBuild->relic_name),
                    editBuild->relic_id,AlterEgo::LibraryRuntime::Draft().gearSelectorTab==0,true,true)){
                AlterEgo::LibraryRuntime::Draft().gearSelectorTab=0;memset(AlterEgo::LibraryRuntime::Draft().gearStatSearch,0,sizeof(AlterEgo::LibraryRuntime::Draft().gearStatSearch));
            }
            const bool relicHovered=ImGui::IsItemHovered();
            if(ImGui::BeginPopupContextItem("##relic_name")){
                const auto entity=ItemMenuEntity("Relic",editBuild->relic_id,editBuild->relic_name);
                const bool entities=RenderGearEntityMenu(entity,{}, {},{}, {},true);
                auto snapshot=CaptureGearClipboard(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,GearCopyField::Relic);
                const bool recorded=snapshot.relicId||!snapshot.relicName.empty();
                const bool compatible=g_GearClipboard.field==GearCopyField::Relic&&
                    GearCanPaste(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,g_GearClipboard);
                AlterEgo::UI::RenderFieldConfigurationMenu(entities,recorded,compatible,recorded,
                    [&]{g_GearClipboard=snapshot;},
                    [&]{ApplyGearClipboard(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,g_GearClipboard);},[]{},[&]{
                        // Keep the child slot reference alive while clearing.
                        GearClipboard empty;empty.valid=true;empty.field=GearCopyField::Relic;empty.slot="Relic";
                        ApplyGearClipboard(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,empty);
                    });
                ImGui::EndPopup();
            }
            if(relicHovered)if(auto info=AlterEgo::GW2API::GetItemInfo(editBuild->relic_id))RenderItemDefinitionTooltip(*info);
        } else {
            if(RenderGearIdentityCard("##statArea",GearStatFieldLabel(gs.stat_id,gs.stat_name),0,AlterEgo::LibraryRuntime::Draft().gearSelectorTab==0)){
                AlterEgo::LibraryRuntime::Draft().gearSelectorTab=0;memset(AlterEgo::LibraryRuntime::Draft().gearStatSearch,0,sizeof(AlterEgo::LibraryRuntime::Draft().gearStatSearch));
            }
            if(ImGui::BeginPopupContextItem("##stat_configuration")){
                const auto info=AlterEgo::GW2API::GetItemStatInfo(gs.stat_id);
                const MenuEntity entity{"Stats",info&&!info->name.empty()?info->name:gs.stat_name,{}};
                const bool entities=RenderGearEntityMenu(entity,{}, {},{}, {},true);
                const auto snapshot=CaptureGearClipboard(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,GearCopyField::Stats);
                const bool recorded=gs.stat_id||!gs.stat_name.empty();
                const bool compatible=g_GearClipboard.field==GearCopyField::Stats&&
                    GearCanPaste(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,g_GearClipboard);
                const bool editable=!GearSlotBlocked(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot);
                AlterEgo::UI::RenderFieldConfigurationMenu(entities,recorded&&editable,compatible,recorded&&editable,
                    [&]{g_GearClipboard=snapshot;},
                    [&]{ApplyGearClipboard(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,g_GearClipboard);AlterEgo::LibraryRuntime::Draft().gearSelectedStatId=gs.stat_id;},
                    [&]{if(AlterEgo::UI::MenuAction("Copy to All Compatible Slots",AlterEgo::UI::MenuIcon::Copy,recorded&&editable))
                        CopyGearToGroup(*editBuild,snapshot,isArmor?"Armor":isWeapon?"Weapons":"Trinkets");},
                    [&]{ClearGearSlot(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,GearCopyField::Stats);AlterEgo::LibraryRuntime::Draft().gearSelectedStatId=0;});
                ImGui::EndPopup();
            }

            RenderSelectedItemStatDetails(gs.item_id,gs.stat_id,false);
        }

        // Rune/Sigil area (clickable to switch to rune/sigil tab)
        if (isArmor || isWeapon) {
            const bool known=isWeapon&&AlterEgo::EquipmentChoice::KnownPhysicalWeaponType(gs.weapon_type)&&
                AlterEgo::EquipmentChoice::WeaponEnvironmentAllowed(AlterEgo::LibraryRuntime::Draft().gearDialogSlot,gs.weapon_type);
            const bool two=known&&IsWeaponTwoHanded(editBuild->profession,gs.weapon_type);
            const int sigilCount=isWeapon?AlterEgo::GearEdit::PlanSigilPositions(AlterEgo::LibraryRuntime::Draft().gearDialogSlot,known,two,
                gs.sigil_id||!gs.sigil.empty(),gs.sigil2_id||!gs.sigil2.empty()).possible:1;
            if(isWeapon&&sigilCount<2&&(gs.sigil2_id||!gs.sigil2.empty())){
                ImGui::TextWrapped("Recorded second sigil exceeds known capacity; retained.");
                if(RenderActionButton("Clear second sigil")){gs.sigil2_id=0;gs.sigil2.clear();commitGear();}
            }

            for (int sigilIdx = 0; sigilIdx < sigilCount; sigilIdx++) {
                const char* upgradeLabel;
                const std::string* upgradeName;
                if (isArmor) {
                    upgradeLabel = "Rune";
                    upgradeName = &gs.rune;
                } else if (sigilIdx == 0) {
                    upgradeLabel = "Sigil 1";
                    upgradeName = &gs.sigil;
                } else {
                    upgradeLabel = known?"Sigil 2":"Sigil 2 (capacity unverified)";
                    upgradeName = &gs.sigil2;
                }

                bool isActiveCard = (AlterEgo::LibraryRuntime::Draft().gearSelectorTab == 1) &&
                    (isArmor || (!AlterEgo::LibraryRuntime::Draft().gearEditingSigil2 && sigilIdx == 0) || (AlterEgo::LibraryRuntime::Draft().gearEditingSigil2 && sigilIdx == 1));

                const uint32_t upgradeId=isArmor?gs.rune_id:sigilIdx==1?gs.sigil2_id:gs.sigil_id;
                ImGui::PushID(sigilIdx);
                if(RenderGearIdentityCard("##upgradeArea",GearCatalogFieldLabel(upgradeLabel,upgradeId,*upgradeName),upgradeId,isActiveCard,true,true)){
                    AlterEgo::LibraryRuntime::Draft().gearSelectorTab = 1;
                    AlterEgo::LibraryRuntime::Draft().gearEditingSigil2 = (sigilIdx == 1);
                    memset(AlterEgo::LibraryRuntime::Draft().gearStatSearch, 0, sizeof(AlterEgo::LibraryRuntime::Draft().gearStatSearch));
                }

                const bool upgradeHovered=ImGui::IsItemHovered();
                // The two physical sigil positions own separate native popup IDs.
                if (ImGui::BeginPopupContextItem("##single_upgrade_edit")) {
                    const auto entity=ItemMenuEntity(upgradeLabel,isArmor?gs.rune_id:sigilIdx==1?gs.sigil2_id:gs.sigil_id,
                        upgradeName?*upgradeName:std::string{});
                    const bool entities=RenderGearEntityMenu(entity,{}, {},{}, {},true);
                    auto snapshot=CaptureGearClipboard(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,GearCopyField::Upgrade);
                    if(isWeapon){
                        if(sigilIdx==1){snapshot.data.sigil=gs.sigil2;snapshot.data.sigil_id=gs.sigil2_id;}
                        snapshot.data.sigil2.clear();snapshot.data.sigil2_id=0;
                    }
                    const bool recorded=isArmor?(snapshot.data.rune_id||!snapshot.data.rune.empty()):
                        (snapshot.data.sigil_id||!snapshot.data.sigil.empty());
                    const bool editable=!GearSlotBlocked(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot);
                    const bool compatible=editable&&g_GearClipboard.valid&&
                        g_GearClipboard.field==GearCopyField::Upgrade&&
                        GearSameGroup(g_GearClipboard.slot,AlterEgo::LibraryRuntime::Draft().gearDialogSlot);
                    AlterEgo::UI::RenderFieldConfigurationMenu(entities,recorded&&editable,compatible,recorded&&editable,
                        [&]{g_GearClipboard=snapshot;},[&]{
                            if(isArmor){
                                ExpandSharedRune(*editBuild);
                                gs.rune=g_GearClipboard.data.rune;gs.rune_id=g_GearClipboard.data.rune_id;
                            }else if(sigilIdx==1){
                                gs.sigil2=g_GearClipboard.data.sigil;gs.sigil2_id=g_GearClipboard.data.sigil_id;
                            }else{
                                gs.sigil=g_GearClipboard.data.sigil;gs.sigil_id=g_GearClipboard.data.sigil_id;
                            }
                            commitGear();
                        },[&]{
                            if(AlterEgo::UI::MenuAction("Copy to All Compatible Slots",AlterEgo::UI::MenuIcon::Copy,recorded&&editable))
                                CopySingleUpgradeToGroup(*editBuild,snapshot,static_cast<size_t>(sigilIdx));
                        },[&]{
                            if(isArmor){ExpandSharedRune(*editBuild);gs.rune.clear();gs.rune_id=0;}
                            else if(sigilIdx==1){gs.sigil2.clear();gs.sigil2_id=0;}
                            else{gs.sigil.clear();gs.sigil_id=0;}
                            commitGear();
                        });
                    ImGui::EndPopup();
                }
                if(upgradeHovered)if(auto info=AlterEgo::GW2API::GetItemInfo(upgradeId))RenderItemDefinitionTooltip(*info);
                ImGui::PopID();
            }
        }

        // Infusion requirements are per physical equipment slot. Captured
        // infusions remain exact by default; newly added requirements default
        // to a stat and leave the exact ID empty.
        if (!isRelic && AlterEgo::LibraryRuntime::Draft().gearDialogSlot != "Amulet" &&
            AlterEgo::GetInfusionMode(*editBuild)==AlterEgo::InfusionMode::Slots) {
            ImGui::Spacing();
            ImGui::TextUnformatted("Infusions");
            for(size_t i=0;i<AlterEgo::GearEdit::InfusionPositionCount(gs);++i){
                const auto req=AlterEgo::GearEdit::InfusionPositionAt(gs,i);
                const auto& attr=req.attribute;const auto id=req.exactId;
                const auto item=id?AlterEgo::GW2API::GetItemInfo(id):nullptr;
                const auto label="Slot "+std::to_string(i+1)+": "+InfusionPositionLabel(req);
                ImGui::PushID(static_cast<int>(i));
                if(RenderInfusionPositionSelect(label,AlterEgo::LibraryRuntime::Draft().gearSelectorTab==3&&AlterEgo::LibraryRuntime::Draft().gearEditingInfusionIndex==static_cast<int>(i))){
                    AlterEgo::LibraryRuntime::Draft().gearSelectorTab = 3;
                    AlterEgo::LibraryRuntime::Draft().gearEditingInfusionIndex = static_cast<int>(i);
                    AlterEgo::LibraryRuntime::Draft().gearExactInfusionId = id;
                    memset(AlterEgo::LibraryRuntime::Draft().gearStatSearch, 0, sizeof(AlterEgo::LibraryRuntime::Draft().gearStatSearch));
                }
                bool removeInfusion = false;
                if (ImGui::BeginPopupContextItem("##single_infusion_edit")) {
                    bool verified=false;
                    const int limit=GearInfusionCapacity(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,&verified);
                    removeInfusion=RenderInfusionPositionMenu(gs,i,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,{limit,verified},commitGear,
                        [&](const auto& snapshot,const auto& group){return GearInfusionGroupAvailable(*editBuild,snapshot,group);},
                        [&](const auto& snapshot,const auto& group){CopyGearToGroup(*editBuild,snapshot,group);});
                    ImGui::EndPopup();
                }
                const bool clickedRemove=RenderInfusionRemoveButton();
                if (clickedRemove || removeInfusion) {
                    if(AlterEgo::GearEdit::RemoveInfusion(gs,i)){
                        AlterEgo::LibraryRuntime::Draft().gearEditingInfusionIndex=AlterEgo::GearEdit::InfusionSelectionAfterRemoval(
                            AlterEgo::LibraryRuntime::Draft().gearEditingInfusionIndex,i,AlterEgo::GearEdit::InfusionPositionCount(gs));
                        AlterEgo::LibraryRuntime::Draft().gearExactInfusionId=AlterEgo::LibraryRuntime::Draft().gearEditingInfusionIndex>=0
                            ?AlterEgo::GearEdit::InfusionPositionAt(gs,AlterEgo::LibraryRuntime::Draft().gearEditingInfusionIndex).exactId:0;
                        if(AlterEgo::LibraryRuntime::Draft().gearEditingInfusionIndex<0&&AlterEgo::LibraryRuntime::Draft().gearSelectorTab==3)AlterEgo::LibraryRuntime::Draft().gearSelectorTab=0;
                        commitGear();
                    }
                    ImGui::PopID();
                    break;
                }
                ImGui::PopID();
            }
            bool socketCountVerified=false;
            const int maxSlots = GearInfusionCapacity(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,&socketCountVerified);
            if(maxSlots>0&&!socketCountVerified)ImGui::TextDisabled("Socket capacity unverified (maximum %d).",maxSlots);
            if(AlterEgo::GearEdit::InfusionPositionCount(gs)>static_cast<size_t>(maxSlots))ImGui::TextDisabled("Recorded requirements exceed capacity; retained.");
            if (AlterEgo::GearEdit::InfusionPositionCount(gs)<static_cast<size_t>(maxSlots)&&
                RenderActionButton("+ Add infusion")&&AlterEgo::GearEdit::AddInfusionPosition(gs,maxSlots)) {
                AlterEgo::LibraryRuntime::Draft().gearEditingInfusionIndex=static_cast<int>(AlterEgo::GearEdit::InfusionPositionCount(gs)-1);
                AlterEgo::LibraryRuntime::Draft().gearExactInfusionId = 0;
                AlterEgo::LibraryRuntime::Draft().gearSelectorTab = 3;
                memset(AlterEgo::LibraryRuntime::Draft().gearStatSearch, 0, sizeof(AlterEgo::LibraryRuntime::Draft().gearStatSearch));
                commitGear();
            }
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        // Visible bulk buttons and context menus share the same operations.
        if (gs.stat_id != 0 && IsArmorSlot(AlterEgo::LibraryRuntime::Draft().gearDialogSlot) &&
            RenderActionButton("Apply Stat to All Armor"))
            CopyGearToGroup(*editBuild,CaptureGearClipboard(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,GearCopyField::Stats),"Armor");
        if (IsArmorSlot(AlterEgo::LibraryRuntime::Draft().gearDialogSlot) && (!gs.rune.empty()||gs.rune_id) &&
            RenderActionButton("Apply Rune to All Armor"))
            CopyGearToGroup(*editBuild,CaptureGearClipboard(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,GearCopyField::Upgrade),"Armor");
        if ((gs.stat_id||!gs.stat_name.empty())&&isWeapon&&RenderActionButton("Apply Stat to All Weapons"))
            CopyGearToGroup(*editBuild,CaptureGearClipboard(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,GearCopyField::Stats),"Weapons");
        if ((gs.stat_id||!gs.stat_name.empty()) && IsTrinketSlot(AlterEgo::LibraryRuntime::Draft().gearDialogSlot) &&
            RenderActionButton("Apply Stat to All Trinkets"))
            CopyGearToGroup(*editBuild,CaptureGearClipboard(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,GearCopyField::Stats),"Trinkets");

        // === RIGHT: Selector panel ===
        NextGearCustomizeColumn(columnsHeight);

        // Search bar (shared between tabs)
        RenderGearPickerSearch(AlterEgo::LibraryRuntime::Draft().gearStatSearch);

        if (AlterEgo::LibraryRuntime::Draft().gearSelectorTab == 0 && isRelic) {
            RenderGearPickerList("##relicList",[&]{
            if(ImGui::Selectable("(none)")){editBuild->relic_id=0;editBuild->relic_name.clear();gs.item_id=0;commitGear();}
            RenderGearCatalogChoices("Relic",AlterEgo::LibraryRuntime::Draft().gearStatSearch,editBuild->relic_id,editBuild->relic_name,true,
                [&](uint32_t id,const std::string& name){editBuild->relic_id=id;editBuild->relic_name=name;commitGear();});
            },ImVec2(0,-30));
        } else if (AlterEgo::LibraryRuntime::Draft().gearSelectorTab == 0) {
            RenderGearPickerList("##statList",[&]{
            if(ImGui::Selectable("(none)")){gs.stat_id=0;gs.stat_name.clear();AlterEgo::LibraryRuntime::Draft().gearSelectedStatId=0;commitGear();}
            RenderGearStatChoices(AlterEgo::LibraryRuntime::Draft().gearStatSearch,AlterEgo::LibraryRuntime::Draft().gearSelectedStatId,true,[&](uint32_t id,const std::string& name){
                AlterEgo::LibraryRuntime::Draft().gearSelectedStatId=id;gs.stat_id=id;gs.stat_name=name;commitGear();
            });
            },ImVec2(0,-30));
        } else if (AlterEgo::LibraryRuntime::Draft().gearSelectorTab == 1) {
            RenderGearPickerList("##upgradeList",[&]{
            if(ImGui::Selectable("(none)")){
                if(isArmor){ExpandSharedRune(*editBuild);gs.rune_id=0;gs.rune.clear();}
                else if(AlterEgo::LibraryRuntime::Draft().gearEditingSigil2){gs.sigil2_id=0;gs.sigil2.clear();}
                else {gs.sigil_id=0;gs.sigil.clear();}
                commitGear();
            }
            if(isArmor)RenderGearCatalogChoices("Rune",AlterEgo::LibraryRuntime::Draft().gearStatSearch,gs.rune_id,gs.rune,true,
                [&](uint32_t id,const std::string& name){ExpandSharedRune(*editBuild);gs.rune_id=id;gs.rune=name;commitGear();});
            else if(isWeapon&&(!AlterEgo::LibraryRuntime::Draft().gearEditingSigil2||
                AlterEgo::GearEdit::PlanSigilPositions(AlterEgo::LibraryRuntime::Draft().gearDialogSlot,
                    AlterEgo::EquipmentChoice::KnownPhysicalWeaponType(gs.weapon_type),
                    IsWeaponTwoHanded(editBuild->profession,gs.weapon_type),false,false).possible>=2))
                RenderGearCatalogChoices("Sigil",AlterEgo::LibraryRuntime::Draft().gearStatSearch,
                AlterEgo::LibraryRuntime::Draft().gearEditingSigil2?gs.sigil2_id:gs.sigil_id,AlterEgo::LibraryRuntime::Draft().gearEditingSigil2?gs.sigil2:gs.sigil,true,
                [&](uint32_t id,const std::string& name){
                    if(AlterEgo::LibraryRuntime::Draft().gearEditingSigil2){gs.sigil2_id=id;gs.sigil2=name;}
                    else{gs.sigil_id=id;gs.sigil=name;}
                    commitGear();
                });
            },ImVec2(0,-30));
        } else if (AlterEgo::LibraryRuntime::Draft().gearSelectorTab == 2 && isWeapon) {
            // --- Weapon type selector ---
            AlterEgo::GW2API::FetchProfessionPaletteAsync(editBuild->profession);
            const auto profWeapons = AlterEgo::GW2API::GetProfessionWeapons(editBuild->profession);
            if (!profWeapons) {
                RenderSpinner("Loading weapon data...");
            } else {
                RenderGearPickerList("##weaponTypeList",[&]{
                if(ImGui::Selectable("(none)",gs.weapon_type.empty()))changeWeapon("",false);
                RenderWeaponTypeChoices(editBuild->profession,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,gs.weapon_type,AlterEgo::LibraryRuntime::Draft().gearStatSearch,true,
                    [&](const std::string& name,const auto& wd){
                        changeWeapon(name,wd.two_handed);FetchChosenWeaponMetadata(wd);
                    });
                },ImVec2(0,-30));
            }
        }

        else if(AlterEgo::LibraryRuntime::Draft().gearSelectorTab==3&&!isRelic&&AlterEgo::LibraryRuntime::Draft().gearEditingInfusionIndex>=0&&
                static_cast<size_t>(AlterEgo::LibraryRuntime::Draft().gearEditingInfusionIndex)<AlterEgo::GearEdit::InfusionPositionCount(gs)){
            const auto index=static_cast<size_t>(AlterEgo::LibraryRuntime::Draft().gearEditingInfusionIndex);
            ImGui::Text("Infusion slot %d",AlterEgo::LibraryRuntime::Draft().gearEditingInfusionIndex+1);
            RenderInfusionPositionPicker(AlterEgo::GearEdit::InfusionPositionAt(gs,index),
                AlterEgo::LibraryRuntime::Draft().gearExactInfusionId,AlterEgo::LibraryRuntime::Draft().gearStatSearch,-30,[&](const auto& req){
                    if(AlterEgo::GearEdit::SetInfusionPosition(gs,index,req))commitGear();
                });
        }

        EndGearCustomizeColumns();
    }
    ImGui::EndChild();
    const bool dirty=GearDraftDirty();
    const auto action=AlterEgo::UI::SaveCancel("gear_customize",dirty,"Apply","No equipment changes to apply.");
    if(action==AlterEgo::UI::EditAction::Save){
        AlterEgo::GearEdit::ApplyEquipmentDraft(AlterEgo::LibraryRuntime::Draft().draft,AlterEgo::LibraryRuntime::Draft().gearDialogDraft);
        MarkEditDirty();
        AlterEgo::LibraryRuntime::Draft().gearDialogOpen=false;
    }else if(AlterEgo::UI::DiscardRequested("Discard gear changes?",!windowOpen||action==AlterEgo::UI::EditAction::Cancel||AlterEgo::UI::EditorEscape(),dirty)){
        AlterEgo::LibraryRuntime::Draft().gearDialogOpen=false;
    }
    ImGui::End();
}

// Save to Library: destination and name precede the relevant source selectors.
static const nlohmann::json& ComponentUISnapshot();
static std::string ComponentUIProfession(const std::string&,const nlohmann::json&,const std::string&);
static std::shared_ptr<const AlterEgo::SpecializationInfo> ComponentUIElite(const std::string&,const nlohmann::json&);
static std::string ComponentUIProfessionName(const std::string&,const nlohmann::json&);
static bool ComponentUISelectable(const std::string&,const nlohmann::json&,const std::string&,const std::string&,bool,bool);
static int ComponentUIEffectiveLoadoutCount(const std::string&,const std::string&);
static int ComponentUIUsage(const nlohmann::json&,const std::string&,const std::string&);
static void ComponentRowMenu(const nlohmann::json&,const std::string&,const nlohmann::json&,bool,bool);
static void RenderSaveToLibraryDialog() {
    if (!g_SaveLibDialogOpen) return;

    AlterEgo::UI::ContentSizedWindow(420.f);
    g_SaveLibDialogFocus.ApplyBeforeBegin();
    bool windowOpen=true;
    if (!AlterEgo::UI::BeginEditorWindow("Save to Library##SaveLibDialog", &windowOpen,ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::End();
        return;
    }

    using namespace AlterEgo;
    auto sourceChar=BoundCharacter(g_SaveLibAddress);
    ImGui::Text("Character: %s (%s)",g_SaveLibCharName.c_str(),
        sourceChar?sourceChar->profession.c_str():"unavailable");
    auto field=[](const char* label) {
        ImGui::AlignTextToFramePadding();ImGui::TextUnformatted(label);ImGui::SameLine(130);
    };
    auto width=[](){return ImMax(1.0f,ImGui::GetContentRegionAvail().x);};
    field("Save as");
    const char* targets[]={"Complete Loadout","New component","Update existing component","Fashion"};
    if(RenderThemedCombo("##save_target",targets[g_SaveLibTarget],width())) {
        for(int i=0;i<IM_ARRAYSIZE(targets);++i)if(UI::SelectableOption(targets[i],g_SaveLibTarget==i)) {
            if(g_SaveLibTarget!=i){g_SaveLibUpdateId.clear();g_SaveLibFashionError.clear();}
            g_SaveLibTarget=i;
            if(i==2&&g_SaveLibComponentKind==kSaveEntireEquipmentSet)g_SaveLibComponentKind=0;
        }
        ImGui::EndCombo();
    }
    static const char* kinds[]={"Base Build","Skills","Weapons","Sigils","Armor","Runes",
        "Trinkets","Relic","Infusions","Aquatic","Pets",AlterEgo::Composable::kStancesLabel,"Equipment Set"};
    static const char* keys[]={"base_build","skills","weapons","sigils","armor","runes",
        "trinkets","relic","infusions","aquatic","pets","legends"};
    const bool fashion=g_SaveLibTarget==kSaveFashionTarget;
    if(g_SaveLibTarget!=0&&!fashion) {
        if(sourceChar&&sourceChar->profession=="Revenant"&&g_SaveLibComponentKind==1){
            g_SaveLibComponentKind=11;g_SaveLibUpdateId.clear();
        }
        field("Component");
        if(RenderThemedCombo("##save_component_type",kinds[g_SaveLibComponentKind],width())) {
            auto option=[&](int i) {
                if(UI::SelectableOption(kinds[i],g_SaveLibComponentKind==i)) {
                    if(i!=g_SaveLibComponentKind)g_SaveLibUpdateId.clear();
                    g_SaveLibComponentKind=i;
                }
            };
            AlterEgo::UI::MenuSectionHeading("BUILD COMPONENTS");option(0);
            if(!sourceChar||Composable::KindApplies("skills",sourceChar->profession))option(1);
            if(sourceChar&&Composable::KindApplies("pets",sourceChar->profession))option(10);
            if(sourceChar&&Composable::KindApplies("legends",sourceChar->profession))option(11);
            ImGui::Separator();AlterEgo::UI::MenuSectionHeading("EQUIPMENT COMPONENTS");
            if(g_SaveLibTarget==1)option(kSaveEntireEquipmentSet);
            for(int i:{2,4,6,5,3,8,7,9})option(i);
            ImGui::EndCombo();
        }
    }
    const bool entireSet=g_SaveLibTarget==1&&g_SaveLibComponentKind==kSaveEntireEquipmentSet;
    const bool componentBuild=g_SaveLibComponentKind<2||g_SaveLibComponentKind==10||g_SaveLibComponentKind==11;
    const bool needsBuild=!fashion&&(g_SaveLibTarget==0||componentBuild);
    const bool needsEquipment=fashion||g_SaveLibTarget==0||!componentBuild;
    auto nameForBuild=[](const BuildTemplate& bt) {
        return bt.name.empty()?"Tab "+std::to_string(bt.tab):bt.name;
    };
    auto equipName=[&](int tab) {
        if(sourceChar) {
            const auto it=sourceChar->equipment_tab_names.find(tab);
            if(it!=sourceChar->equipment_tab_names.end()&&!it->second.empty())return it->second;
        }
        return "Tab "+std::to_string(tab);
    };
    auto currentBuild=[&]() -> const BuildTemplate* {
        if(sourceChar)for(const auto& bt:sourceChar->build_tabs)
            if(bt.tab==g_SaveLibBuildTab)return &bt;
        return nullptr;
    };
    auto hasEquipment=[&](int tab) {
        return sourceChar&&std::any_of(sourceChar->equipment.begin(),sourceChar->equipment.end(),
            [&](const auto& item){return item.id!=0&&IsEquipmentInCapturedBuild(item.slot,item.tab,tab);});
    };
    if(needsBuild&&sourceChar&&g_SaveLibBuildTab==0&&!sourceChar->build_tabs.empty())
        g_SaveLibBuildTab=sourceChar->build_tabs[ActiveBuildIndex(*sourceChar)].tab;
    // Explicitly distinguish creating an independent object from updating a
    // shared one. Display reference usage before allowing replacement.
    std::string existingComponentName;
    int existingComponentUses = 0,existingDirectOwners=0;
    if (g_SaveLibTarget == 2) {
        const auto& snapshot=ComponentUISnapshot();
        if (snapshot.contains("components") && snapshot["components"].is_object()) {
            const std::string kind = keys[g_SaveLibComponentKind];
            auto components = snapshot["components"].find(kind);
            if (components != snapshot["components"].end() && components->is_array()) {
                const nlohmann::json* selectedComponent=nullptr;
                for(const auto& comp:*components)if(comp.value("id",std::string())==g_SaveLibUpdateId){
                    selectedComponent=&comp;
                    existingComponentName=ComponentUIProfessionName(kind,comp);
                    break;
                }
                if(selectedComponent){
                    existingComponentUses=ComponentUIEffectiveLoadoutCount(kind,g_SaveLibUpdateId);
                    existingDirectOwners=ComponentUIUsage(snapshot,kind,g_SaveLibUpdateId);
                }
                const auto selectedProfession=selectedComponent?ComponentUIProfession(kind,selectedComponent->at("data"),g_SaveLibUpdateId):std::string{};
                const auto selectedElite=selectedComponent?ComponentUIElite(kind,selectedComponent->at("data")):nullptr;
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted("Replace");
                ImGui::SameLine(130);
                ImGui::SetNextItemWidth(ImMax(140.f, ImGui::GetContentRegionAvail().x));
                if (BeginProfessionIdentityCombo("##replace_saved_component",
                    existingComponentName.empty()?"(select component)":existingComponentName,selectedProfession,
                    IdentityEliteIcon(selectedElite),ImMax(140.f,ImGui::GetContentRegionAvail().x),UI::ComboRole::Gold)) {
                    for (const auto& component : *components) {
                        if (!component.is_object()) continue;
                        const std::string candidateId = component.value("id", std::string());
                        const std::string candidateName = ComponentUIProfessionName(kind,component);
                        bool compatible = true;
                        const std::string profession = sourceChar ? sourceChar->profession : "";
                        if (kind == "base_build" && component.contains("data") &&
                            component["data"].is_object()) {
                            const std::string prior = component["data"].value(
                                "profession", std::string());
                            if (!prior.empty() && !profession.empty() &&
                                prior != profession) compatible = false;
                        }
                        if (kind == "skills" && !profession.empty() &&
                            snapshot.contains("loadouts") && snapshot["loadouts"].is_array()) {
                            for (const auto& loadout : snapshot["loadouts"]) {
                                if (!loadout.is_object() ||
                                    !loadout.contains("refs") ||
                                    !loadout["refs"].is_object()) continue;
                                const auto& refs = loadout["refs"];
                                if (refs.value("skills", std::string()) != candidateId) continue;
                                const auto base = snapshot["components"].find("base_build");
                                if (base == snapshot["components"].end() || !base->is_array())
                                    continue;
                                for (const auto& item : *base)
                                    if (item.is_object() &&
                                        item.value("id", std::string()) ==
                                            refs.value("base_build", std::string()) &&
                                        item.contains("data") && item["data"].is_object()) {
                                        const std::string prior = item["data"].value(
                                            "profession", std::string());
                                        if (!prior.empty() && prior != profession)
                                            compatible = false;
                                    }
                            }
                        }
                        if (!compatible) continue;
                        ImGui::PushID(candidateId.c_str());
                        const bool clicked=ComponentUISelectable(kind,component,
                            "["+std::to_string(ComponentUIEffectiveLoadoutCount(kind,candidateId))+"]","##capture_component",
                            candidateId==g_SaveLibUpdateId,true);
                        UI::EntityContext("##capture_component_actions",[&]{ComponentRowMenu(snapshot,kind,component,true,false);});
                        if(clicked){
                            g_SaveLibUpdateId=candidateId;
                            existingComponentName=candidateName;
                            existingComponentUses=ComponentUIEffectiveLoadoutCount(kind,candidateId);
                            existingDirectOwners=ComponentUIUsage(snapshot,kind,candidateId);
                        }
                        ImGui::PopID();
                    }
                    ImGui::EndCombo();
                }else if(selectedComponent)UI::EntityContext("##capture_selected_actions",[&]{ComponentRowMenu(snapshot,kind,*selectedComponent,true,false);});
            }
        }
        ImGui::TextDisabled("Updates the stored fields without changing its existing name or ID.");
        if(existingComponentUses>0)
            ImGui::TextColored(ImVec4(.95f,.78f,.40f,1),"Affects %d Loadout%s.",existingComponentUses,existingComponentUses==1?"":"s");
        else if(existingDirectOwners>0)
            ImGui::TextDisabled("Used by an Equipment Set; no linked Loadouts.");
    } else {
        if(sourceChar&&!g_SaveLibNameManuallyEdited) {
            const auto* bt=currentBuild();
            const std::string source=needsBuild?(bt?nameForBuild(*bt):"Build"):equipName(g_SaveLibEquipTab);
            std::string suggested=sourceChar->name+" - "+source;
            if(g_SaveLibTarget==1)suggested+=" - "+std::string(entireSet?"Equipment Set":kinds[g_SaveLibComponentKind]);
            else if(fashion)suggested+=" - Fashion";
            snprintf(g_SaveLibName,sizeof(g_SaveLibName),"%s",suggested.c_str());
        }
        field("Name");
        ImGui::SetNextItemWidth(width());
        if(UI::InputText("##savelib_name",g_SaveLibName,sizeof(g_SaveLibName)))g_SaveLibNameManuallyEdited=true;
    }
    if(g_SaveLibTarget==0) {
        ImGui::TextUnformatted("Game modes");RenderGameModeSelector("live-save-modes",g_SaveLibModes);
    }
    ImGui::Spacing();ImGui::Separator();
    if(needsBuild) {
        field("Build tab");
        const auto* bt=currentBuild();
        const std::string shown=bt?nameForBuild(*bt):"(unavailable)";
        if(RenderThemedCombo("##save_build_tab",shown.c_str(),width())) {
            if(sourceChar)for(const auto& candidate:sourceChar->build_tabs) {
                const std::string label=nameForBuild(candidate)+(candidate.is_active?" (Active)":"")+
                    "##build_"+std::to_string(candidate.tab);
                ImGui::PushID(candidate.tab);
                if(UI::EntityOption(label.c_str(),candidate.tab==g_SaveLibBuildTab,[&]{CopyNameMenuItem(candidate.name,"Copy Name",true);CopyNativeLinkMenuItem(EncodeBuildTabChatLink(candidate),"Copy Build Chat Link");}))g_SaveLibBuildTab=candidate.tab;
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }else if(bt){ImGui::PushID(bt->tab);UI::EntityContext("##save_build_context",[&]{CopyNameMenuItem(bt->name);CopyNativeLinkMenuItem(EncodeBuildTabChatLink(*bt),"Copy Build Chat Link");});ImGui::PopID();}
    }
    if(needsEquipment) {
        field("Equipment tab");
        const std::string shown=equipName(g_SaveLibEquipTab);
        if(RenderThemedCombo("##save_equip_tab",shown.c_str(),width())) {
            if(sourceChar)for(int t=1;t<=GetRetrievedEquipmentTabCount(*sourceChar);++t) {
                const std::string label=equipName(t)+(t==sourceChar->active_equipment_tab?" (Active)":"")+
                    "##equip_"+std::to_string(t);
                ImGui::PushID(t);
                if(UI::EntityOption(label.c_str(),t==g_SaveLibEquipTab,[&]{CopyNameMenuItem(equipName(t),"Copy Name",true);}))g_SaveLibEquipTab=t;
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }else if(sourceChar&&g_SaveLibEquipTab>0)NameOptionContext(shown);
    }
    if(g_SaveLibTarget==0) {
        field("Equipment storage");
        const char* storageModes[]={"Offer matching set","Independent components","Create named set"};
        if(RenderThemedCombo("##equipment_storage",storageModes[g_SaveLibEquipmentMode],width())) {
            for(int i=0;i<3;++i)if(UI::SelectableOption(storageModes[i],g_SaveLibEquipmentMode==i))g_SaveLibEquipmentMode=i;
            ImGui::EndCombo();
        }
        if(g_SaveLibEquipmentMode==2) {
            if(g_SaveLibSetName.empty())g_SaveLibSetName=std::string(g_SaveLibName)+" - Equipment";
            field("Set name");ImGui::SetNextItemWidth(width());UI::InputText("##new_set_name",g_SaveLibSetName);
        }
    }
    if(entireSet||(g_SaveLibTarget==0&&g_SaveLibEquipmentMode==2)) {
        ImGui::TextUnformatted("Included categories");
        for(int i=2;i<10;++i) {
            bool included=g_SaveLibSetKinds.count(keys[i])!=0;
            if(ImGui::Checkbox(kinds[i],&included)){if(included)g_SaveLibSetKinds.insert(keys[i]);else g_SaveLibSetKinds.erase(keys[i]);}
        }
    }
    auto finishLoadout=[&](SavedBuild capture,const std::string& setId,const std::string& newName) {
        const int idx=GW2API::AddSavedBuild(std::move(capture),setId,newName,g_SaveLibSetKinds);
        if(idx>=0){SelectLoadoutAt(idx);Browse().detailsFetched=false;NavigateToLibraryCollection(0);g_SaveLibDialogOpen=false;}
        if(idx<0)g_SaveLibError="Could not save Loadout; review equipment selection. Draft retained.";
        if(APIDefs&&idx>=0)APIDefs->GUI_SendAlert("Loadout saved to library!");
        return idx>=0;
    };
    const bool ready=sourceChar&&(!needsBuild||currentBuild())&&(!needsEquipment||hasEquipment(g_SaveLibEquipTab))&&
        (g_SaveLibTarget==2?!existingComponentName.empty():!Composable::ComponentNameKey(g_SaveLibName).empty())&&
        (g_SaveLibTarget!=0||g_SaveLibEquipmentMode!=2||!Composable::ComponentNameKey(g_SaveLibSetName).empty())&&
        (!(entireSet||(g_SaveLibTarget==0&&g_SaveLibEquipmentMode==2))||!g_SaveLibSetKinds.empty());
    if(!sourceChar)ImGui::TextDisabled("Character source changed or is unavailable. Cancel and reopen capture.");
    else if(needsBuild&&!currentBuild())ImGui::TextDisabled("Select a retrieved build tab.");
    else if(needsEquipment&&!hasEquipment(g_SaveLibEquipTab))ImGui::TextDisabled("No retrieved equipment in this tab.");
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    const auto captureAction=UI::SaveCancel("capture",ready,g_SaveLibTarget==2?"Review Update":"Save",
        "Complete the required capture fields.",false,g_SaveLibError.c_str());
    const bool saveClicked=captureAction==UI::EditAction::Save;
    if(saveClicked&&ready&&fashion) {
        g_SaveLibFashionError.clear();
        if(!FashionController().CaptureLiveFashion(*sourceChar,g_SaveLibEquipTab,g_SaveLibName,g_SaveLibPendingFashion))
            g_SaveLibFashionError="No loaded equipment skins for that tab. Refresh character data and try again.";
        else if(FashionController().FindExact(g_SaveLibPendingFashion.wardrobe_link)>=0)
            ImGui::OpenPopup("Existing Fashion##save_library");
        else if(FashionController().SaveNewFashion(g_SaveLibPendingFashion))g_SaveLibDialogOpen=false;
        else g_SaveLibFashionError="Could not save Fashion. Original library data is preserved.";
    }
    if(saveClicked&&ready&&!fashion) {
        g_SaveLibError.clear();
        std::string name = g_SaveLibName;
        if (name.empty()) name = g_SaveLibTarget == 0 ? "Unnamed Loadout" : "Unnamed Component";

        const auto* capturedTab=currentBuild();
        const BuildTemplate emptyBuild{};
        if(sourceChar&&(!needsBuild||capturedTab)) {
            const std::string profession=capturedTab&&!capturedTab->profession.empty()?capturedTab->profession:sourceChar->profession;
            const std::string chatLink=needsBuild&&capturedTab&&GW2API::HasPaletteData(profession)?
                EncodeBuildTabChatLink(*capturedTab):std::string();
            SavedBuild sb=CaptureRetrievedBuildSnapshot(*sourceChar,needsBuild?*capturedTab:emptyBuild,
                g_SaveLibEquipTab,needsEquipment,name,g_SaveLibModes.front(),chatLink);
            sb.game_modes = g_SaveLibModes;

            if (g_SaveLibTarget == 2) {
                if (g_SaveLibUpdateId.empty()) {
                    if (APIDefs) APIDefs->GUI_SendAlert("Select a component to update.");
                } else {
                    g_SaveLibPendingCapture = std::move(sb);
                    g_SaveLibPendingKind = keys[g_SaveLibComponentKind];
                    g_SaveLibPendingId = g_SaveLibUpdateId;
                    g_SaveLibPendingName = existingComponentName;
                    g_SaveLibUpdateConfirmPending = true;
                }
            } else if(entireSet) {
                std::string savedId;
                if(GW2API::SaveCapturedEquipmentSet(sb,name,&savedId,g_SaveLibSetKinds)) {
                    Browse().setSelectedId=savedId;
                    NavigateToLibraryCollection(3);
                    g_SaveLibDialogOpen=false;
                    if(APIDefs)APIDefs->GUI_SendAlert("Equipment set saved.");
                } else if(APIDefs)APIDefs->GUI_SendAlert("Could not save equipment set.");
            } else if (g_SaveLibTarget == 1) {
                std::string savedId;
                const bool saved = AlterEgo::GW2API::SaveCapturedLoadoutComponent(
                    sb, keys[g_SaveLibComponentKind], name, &savedId,
                    !g_SaveLibNameManuallyEdited);
                if (saved) {
                    g_ComponentPendingKind = g_SaveLibComponentKind;
                    g_ComponentSelectIdPending = savedId;
                    g_ComponentSelectNamePending.clear();
                    NavigateToLibraryCollection(2);
                    g_SaveLibDialogOpen = false;
                    if (APIDefs) APIDefs->GUI_SendAlert("Component saved or existing identical component reused.");
                } else g_SaveLibError="Could not save the selected component. Draft retained.";
            } else {
                if(g_SaveLibEquipmentMode==0) {
                    g_SaveLibExactSets=GW2API::FindCapturedEquipmentSets(sb);
                    if(g_SaveLibExactSets.empty()) {
                        finishLoadout(std::move(sb),"","");
                    } else {
                        g_SaveLibPendingCapture=std::move(sb);
                        g_SaveLibSelectedSet=g_SaveLibExactSets.front().first;
                        ImGui::OpenPopup("Link matching equipment set");
                    }
                } else finishLoadout(std::move(sb),"",g_SaveLibEquipmentMode==2?g_SaveLibSetName:std::string());

            }
        } else {
            ImGui::OpenPopup("Live build unavailable##save");
        }
    }
    if(g_SaveLibDialogOpen&&UI::DiscardRequested("Discard capture changes?",
        !windowOpen||captureAction==UI::EditAction::Cancel||UI::EditorEscape(),
        CaptureFormSnapshot()!=g_SaveLibBaseline))g_SaveLibDialogOpen=false;
    if(ImGui::BeginPopupModal("Link matching equipment set",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
        for(const auto& set:g_SaveLibExactSets){ImGui::PushID(set.first.c_str());
            if(UI::EntityOption((set.second+"##"+set.first).c_str(),set.first==g_SaveLibSelectedSet,[&]{CopyNameMenuItem(set.second,"Copy Name",true);}))g_SaveLibSelectedSet=set.first;
            ImGui::PopID();
        }
        if(UI::AvailableActionButton("Link & Save",UI::ButtonRole::Standard,sourceChar.has_value(),"Character source changed; reopen capture.")&&finishLoadout(g_SaveLibPendingCapture,g_SaveLibSelectedSet,""))ImGui::CloseCurrentPopup();
        ImGui::SameLine();
        if(UI::AvailableActionButton("Use independent components",UI::ButtonRole::Standard,sourceChar.has_value(),"Character source changed; reopen capture.")&&finishLoadout(g_SaveLibPendingCapture,"",""))ImGui::CloseCurrentPopup();
        ImGui::SameLine();if(RenderActionButton("Cancel"))ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if(ImGui::BeginPopupModal("Existing Fashion##save_library",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
        const int duplicate=FashionController().FindExact(g_SaveLibPendingFashion.wardrobe_link);
        if(duplicate>=0) {
            ImGui::TextWrapped("Same appearance saved as '%s'.",FashionController().Looks()[duplicate].name.c_str());
            if(UI::AvailableActionButton("Select Existing",UI::ButtonRole::Standard,sourceChar.has_value(),"Character source changed; reopen capture.")) {
                if(FashionController().SelectExistingFashion(duplicate,g_SaveLibPendingFashion))g_SaveLibDialogOpen=false;
                else g_SaveLibFashionError="Could not save character association.";
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
        }
        if(UI::AvailableActionButton("Save Separate Copy",UI::ButtonRole::Standard,sourceChar.has_value(),"Character source changed; reopen capture.")) {
            if(FashionController().SaveNewFashion(g_SaveLibPendingFashion))g_SaveLibDialogOpen=false;
            else g_SaveLibFashionError="Could not save Fashion.";
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();if(RenderActionButton("Cancel##fashion_duplicate"))ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if(fashion&&!g_SaveLibFashionError.empty())
        ImGui::TextWrapped("%s",g_SaveLibFashionError.c_str());
    if (g_SaveLibUpdateConfirmPending) {
        ImGui::OpenPopup("Replace shared component?##save_component");
        g_SaveLibUpdateConfirmPending = false;
    }
    if (UI::BeginConfirmationModal("Replace shared component?##save_component","Confirm Update")) {
        ImGui::TextWrapped("Replace saved %s: %s",
            g_SaveLibPendingKind.c_str(), g_SaveLibPendingName.c_str());
        ImGui::TextWrapped("This updates saved fields for ALL Loadouts and equipment sets using "
                           "the component. It does not create a private copy.");
        if(Composable::IsCompanionKind(g_SaveLibPendingKind))
            ImGui::TextDisabled("Only reported selections replace slots; omitted slots are retained.");
        const auto action=UI::ConfirmCancel("replace_shared",sourceChar.has_value()&&!g_SaveLibPendingId.empty(),"Confirm Update",sourceChar?"Select the component to replace.":"Character source changed; reopen capture.",g_SaveLibError.c_str());
        if (action==UI::EditAction::Save) {
            std::string captureError;
            const bool applied = AlterEgo::GW2API::ReplaceCapturedLoadoutComponent(
                g_SaveLibPendingCapture, g_SaveLibPendingKind, g_SaveLibPendingId,&captureError);
            if (applied) {
                g_ComponentPendingKind = g_SaveLibComponentKind;
                g_ComponentSelectIdPending = g_SaveLibPendingId;
                NavigateToLibraryCollection(2);
                g_SaveLibDialogOpen = false;
                if (APIDefs) APIDefs->GUI_SendAlert("Saved component replaced.");
                ImGui::CloseCurrentPopup();
            } else g_SaveLibError=captureError.empty()?"Component update failed. Original data is preserved.":captureError+" Original data is preserved.";
        }else if(action==UI::EditAction::Cancel||UI::EditorEscape())ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopup("Live build unavailable##save")) {
        ImGui::TextWrapped("The character's retrieved build tab is no longer available. Refresh character data and try again.");
        ImGui::EndPopup();
    }

    ImGui::End();
}


// Render a single gear slot with icon for the build gear panel
// Native component callers provide their own actions; a display projection
// never becomes an aggregate Loadout editing target.
struct ComponentGearCardActions {
    std::function<void()> choose,context;
    uint32_t icon=0;
    std::string label;
    std::vector<std::string> lines;
    bool recorded=false,selected=false,upgradeOnly=false,separateSigils=false;
};
static void RenderBuildGearSlot(AlterEgo::SavedBuild& build,const char* slot,bool editable,
        const ComponentGearCardActions* component=nullptr) {
    const bool disabled=GearSlotBlocked(build,slot);

    auto it = build.gear.find(slot);
    // Source builds can have an explicit, usable stat name before the item
    // details cache resolves its numeric ID. Don't show an imported trinket
    // as an empty slot just because its itemstat metadata is still loading.
    bool hasStat = it != build.gear.end() &&
        (it->second.stat_id != 0 || !it->second.stat_name.empty());
    bool hasWeaponType = (it != build.gear.end() && !it->second.weapon_type.empty());
    bool hasRelic = (strcmp(slot, "Relic") == 0 &&
                     (build.relic_id != 0 || !build.relic_name.empty() ||
                      (it != build.gear.end() && it->second.item_id != 0)));
    bool hasData = hasStat || hasWeaponType || hasRelic || (component&&component->recorded) || (it!=build.gear.end()&&it->second.item_id);
    const auto* gearSlot = it != build.gear.end() ? &it->second : nullptr;
    size_t infusionCount = 0;
    if (gearSlot) {
        for(size_t i=0;i<AlterEgo::GearEdit::InfusionPositionCount(*gearSlot);++i){
            const auto req=AlterEgo::GearEdit::InfusionPositionAt(*gearSlot,i);
            if(req.exactId||!req.attribute.empty())++infusionCount;
        }
    }

    ImGui::PushID(slot);

    // Draw icon (same size as equipment panel)
    float iconSz = ICON_SIZE;
    ImVec2 pos = ImGui::GetCursorScreenPos();
    AlterEgo::UI::EquipmentText text(pos,iconSz,ImGui::GetContentRegionAvail().x);

    // Try to render a real item icon
    uint32_t iconItemId = component&&(component->icon||component->upgradeOnly||
        (build.profession.empty()&&IsArmorSlot(slot)))?component->icon:GetGearSlotIconItemId(build, slot);
    Texture_t* tex = nullptr;
    if (iconItemId != 0) {
        // The display icon's representative item is not the saved exact item.
        // Let the existing owner retry and revalidate rather than a permanent UI latch.
        AlterEgo::GW2API::FetchItemDetailsAsync({iconItemId});
        const auto itemInfo = AlterEgo::GW2API::GetItemInfo(iconItemId);
        if (itemInfo && !itemInfo->icon_url.empty()) {
            tex = AlterEgo::IconManager::GetOrRequestIcon(iconItemId,itemInfo->icon_url);
        }
    }

    if (tex && tex->Resource) {
        // Render real icon with legendary border (drawn on the icon edge, not outside it,
        // so a flush-left layout doesn't clip the border pixel)
        ImVec4 borderColor = hasData ? ImVec4(1.0f, 0.8f, 0.2f, 1.0f) : ImVec4(0.5f, 0.3f, 0.6f, 0.8f);
        ImGui::GetWindowDrawList()->AddRect(
            pos,
            ImVec2(pos.x + iconSz, pos.y + iconSz),
            ImGui::ColorConvertFloat4ToU32(borderColor), 0.0f, 0, 1.5f);
        ImGui::GetWindowDrawList()->AddImage(tex->Resource,pos,ImVec2(pos.x+iconSz,pos.y+iconSz));
    } else {
        // Fallback: colored placeholder with slot initial
        ImU32 bgCol = disabled ? IM_COL32(30, 30, 30, 120) : (hasData ? IM_COL32(50, 45, 30, 200) : IM_COL32(40, 40, 40, 180));
        ImU32 borderCol = disabled ? IM_COL32(50, 50, 50, 120) : (hasData ? IM_COL32(255, 200, 60, 200) : IM_COL32(80, 80, 80, 200));
        ImGui::GetWindowDrawList()->AddRectFilled(
            pos, ImVec2(pos.x + iconSz, pos.y + iconSz), bgCol);
        ImGui::GetWindowDrawList()->AddRect(
            pos, ImVec2(pos.x + iconSz, pos.y + iconSz), borderCol, 0.0f, 0, 1.5f);

        const char* initial = slot;
        if (strcmp(slot, "Helm") == 0) initial = "H";
        else if (strcmp(slot, "Shoulders") == 0) initial = "S";
        else if (strcmp(slot, "Coat") == 0) initial = "C";
        else if (strcmp(slot, "Gloves") == 0) initial = "G";
        else if (strcmp(slot, "Leggings") == 0) initial = "L";
        else if (strcmp(slot, "Boots") == 0) initial = "B";
        else if (strcmp(slot, "WeaponA1") == 0 || strcmp(slot, "WeaponB1") == 0) initial = "M";
        else if (strcmp(slot, "WeaponA2") == 0 || strcmp(slot, "WeaponB2") == 0) initial = "O";
        else if (strcmp(slot, "Backpack") == 0) initial = "Bk";
        else if (strcmp(slot, "Accessory1") == 0 || strcmp(slot, "Accessory2") == 0) initial = "A";
        else if (strcmp(slot, "Amulet") == 0) initial = "Am";
        else if (strcmp(slot, "Ring1") == 0 || strcmp(slot, "Ring2") == 0) initial = "R";
        else if (strcmp(slot, "Relic") == 0) initial = "Re";
        else if (strcmp(slot, "HelmAquatic") == 0) initial = "AH";
        else if (strcmp(slot, "WeaponAquaticA") == 0) initial = "A";
        else if (strcmp(slot, "WeaponAquaticB") == 0) initial = "B";

        ImVec2 textSz = ImGui::CalcTextSize(initial);
        ImU32 textCol = disabled ? IM_COL32(60, 60, 60, 120) : (hasData ? IM_COL32(255, 210, 80, 200) : IM_COL32(100, 100, 100, 180));
        ImGui::GetWindowDrawList()->AddText(
            ImVec2(pos.x + (iconSz - textSz.x) * 0.5f, pos.y + (iconSz - textSz.y) * 0.5f),
            textCol, initial);
    }

    // Compact infusion count badge; hover over the gear icon for item names.
    if (infusionCount > 0) {
        std::string marker = "Inf " + std::to_string(infusionCount);
        ImVec2 ts = ImGui::CalcTextSize(marker.c_str());
        ImVec2 badgePos(pos.x + iconSz - ts.x - 5.0f,
                        pos.y + iconSz - ts.y - 3.0f);
        ImDrawList* badgeDraw = ImGui::GetWindowDrawList();
        badgeDraw->AddRectFilled(
            ImVec2(badgePos.x - 3.0f, badgePos.y - 1.0f),
            ImVec2(pos.x + iconSz - 1.0f, pos.y + iconSz - 1.0f),
            IM_COL32(22, 27, 34, 235), 2.0f);
        badgeDraw->AddText(badgePos, IM_COL32(160, 225, 255, 255), marker.c_str());
    }

    // Text is wrapped by the same responsive helper as live equipment.
    const bool isRelicSlot = strcmp(slot,"Relic")==0;

    // Line 1: stat/slot name
    char line1[256] = {};
    ImU32 line1Col;
    if(component&&!component->label.empty()){
        snprintf(line1,sizeof(line1),"%s",component->label.c_str());line1Col=hasData?IM_COL32(255,204,51,255):IM_COL32(128,128,128,255);
    }else if (isRelicSlot) {
        if (!build.relic_name.empty()) {
            snprintf(line1, sizeof(line1), "%s", build.relic_name.c_str());
            line1Col = IM_COL32(128, 204, 204, 255);
        } else {
            snprintf(line1, sizeof(line1), "Relic");
            line1Col = IM_COL32(128, 128, 128, 255);
        }
    } else if (hasStat && hasWeaponType) {
        snprintf(line1, sizeof(line1), "%s %s", it->second.stat_name.c_str(), WeaponDisplayName(it->second.weapon_type));
        line1Col = IM_COL32(255, 204, 51, 255);
    } else if (hasStat) {
        snprintf(line1, sizeof(line1), "%s %s", it->second.stat_name.c_str(), GearSlotDisplayName(slot));
        line1Col = IM_COL32(255, 204, 51, 255);
    } else if (hasWeaponType) {
        snprintf(line1, sizeof(line1), "%s %s", WeaponDisplayName(it->second.weapon_type), GearSlotDisplayName(slot));
        line1Col = IM_COL32(204, 191, 128, 255);
    } else if (disabled) {
        snprintf(line1, sizeof(line1), "%s (2H equipped)", GearSlotDisplayName(slot));
        line1Col = IM_COL32(89, 89, 89, 153);
    } else {
        snprintf(line1, sizeof(line1), "%s", GearSlotDisplayName(slot));
        line1Col = IM_COL32(128, 128, 128, 255);
    }
    text.Line(line1,line1Col);
    if (!isRelicSlot && it != build.gear.end()) {
        text.Line(it->second.rune,IM_COL32(153,153,255,255));
        if(!component||!component->separateSigils){
            text.Line(it->second.sigil,IM_COL32(153,153,255,255));
            text.Line(it->second.sigil2,IM_COL32(153,153,255,255));
        }
    }
    if(component)for(const auto& line:component->lines)text.Line(line,IM_COL32(160,225,255,255));
    // One hit target for artwork, placeholder and every wrapped text line.
    const bool canEdit=component?bool(component->choose):editable&&!disabled;
    const bool activated=text.HitTarget("##icon",canEdit);
    const bool hovered=(component||!disabled)&&ImGui::IsItemHovered();
    if(component&&canEdit&&(component->selected||hovered))
        ImGui::GetWindowDrawList()->AddRect(pos,ImVec2(pos.x+iconSz,pos.y+iconSz),IM_COL32(227,196,122,255),0.f,0,2.f);
    if(activated){
        if(component)component->choose();
        else{
            AlterEgo::BuildGearSlot current;
            if(gearSlot)current=*gearSlot;
            current.slot=slot;OpenGearDialog(build.id,slot,current);
        }
    }
    // Keep the native row as the context owner, and do not retain iterators
    // across an action which may erase or replace the recorded slot.
    bool clearAfter=false;
    if(component&&component->context)AlterEgo::UI::EntityContext("##component_slot_context",component->context);
    else if(!component&&!disabled&&editable)RenderGearEditContext(build,slot,clearAfter);
    else if(!component&&!disabled&&(hasData||infusionCount||(gearSlot&&AlterEgo::GearEdit::HasRecordedGear(*gearSlot))))
        AlterEgo::UI::EntityContext("##saved_gear_name",[&]{
            RenderSavedGearEntityMenu(gearSlot,isRelicSlot,build.relic_id,build.relic_name);
        });
    if(clearAfter)ClearGearSlot(build,slot,GearCopyField::All);
    it=build.gear.find(slot);gearSlot=it==build.gear.end()?nullptr:&it->second;
    hasStat=gearSlot&&(gearSlot->stat_id||!gearSlot->stat_name.empty());
    hasWeaponType=gearSlot&&!gearSlot->weapon_type.empty();

    // Tooltip
    if (hovered && isRelicSlot && (!build.relic_name.empty()||build.relic_id)) {
        const auto info=AlterEgo::GW2API::GetItemInfo(build.relic_id);
        const auto label=AlterEgo::TooltipCore::EntityName(info?info->name:std::string{},build.relic_name);
        if(!label.empty()){
        ImGui::BeginTooltipEx(ImGuiWindowFlags_None,ImGuiTooltipFlags_OverridePreviousTooltip);
        AlterEgo::UI::TooltipLine(label.c_str(),ImVec4(.5f,.8f,.8f,1.f));
        if(info){RenderInstalledUpgradeDetails(*info);RenderItemPriceFooter(*info,true);}
        // A name-only catalog entry cannot verify a relic effect.
        ImGui::EndTooltip();
        }
    } else if (hovered && (hasData || infusionCount > 0 || (gearSlot&&gearSlot->item_id))) {
        ImGui::BeginTooltipEx(ImGuiWindowFlags_None,ImGuiTooltipFlags_OverridePreviousTooltip);
        const auto cachedItem=gearSlot&&gearSlot->item_id?AlterEgo::GW2API::GetItemInfo(gearSlot->item_id):nullptr;
        if(cachedItem&&!cachedItem->name.empty())AlterEgo::UI::TooltipLine(cachedItem->name.c_str(),GetRarityColor(cachedItem->rarity));
        else AlterEgo::UI::TooltipLine(GearSlotDisplayName(slot),AlterEgo::UI::TooltipTitle);
        RenderEquipmentTooltipBody(cachedItem.get(),false,[&]{
            if(hasWeaponType)AlterEgo::UI::TooltipLine(WeaponDisplayName(it->second.weapon_type),ImVec4(.8f,.75f,.5f,1.f));
            if(hasStat){
                AlterEgo::UI::TooltipLine(it->second.stat_name.c_str(),ImVec4(1.f,.8f,.2f,1.f));
                RenderSelectedItemStatDetails(it->second.item_id,it->second.stat_id);
            }
        },[&]{
            if(!gearSlot)return;
            const bool hasUpgrade=gearSlot->rune_id||gearSlot->sigil_id||gearSlot->sigil2_id||
                !gearSlot->rune.empty()||!gearSlot->sigil.empty()||!gearSlot->sigil2.empty()||infusionCount;
            if(hasUpgrade)ImGui::Separator();
            const auto upgrade=[](const char* fallback,uint32_t id,const std::string& stored){
                if(!id&&stored.empty())return;
                const auto info=AlterEgo::GW2API::GetItemInfo(id);
                const auto name=AlterEgo::TooltipCore::EntityName(info?info->name:std::string{},stored);
                RenderInstalledUpgradeRow(name.empty()?fallback:name,info.get());
            };
            upgrade("Rune details unavailable",gearSlot->rune_id,gearSlot->rune);
            upgrade("Sigil details unavailable",gearSlot->sigil_id,gearSlot->sigil);
            upgrade("Second sigil details unavailable",gearSlot->sigil2_id,gearSlot->sigil2);
            for(size_t i=0;i<AlterEgo::GearEdit::InfusionPositionCount(*gearSlot);++i){
                const auto req=AlterEgo::GearEdit::InfusionPositionAt(*gearSlot,i);
                if(!req.attribute.empty())RenderInstalledUpgradeRow(std::string("Infusion: ")+InfusionAttributeLabel(req.attribute),nullptr);
                else if(req.exactId)upgrade("Infusion details unavailable",req.exactId,{});
            }
        },[]{});
        ImGui::EndTooltip();
    } else if (hovered) {
        ImGui::BeginTooltip();
        ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f),
            "%s%s", GearSlotDisplayName(slot),
            editable||(component&&component->choose) ? " (click to customize)" : "");
        ImGui::EndTooltip();
    }

    ImGui::PopID();
}

// Extract the existing terrestrial reference resolution without changing
// palette selection (Fire by default for Elementalist; Thief dual wield).
static void ResolveWeaponSkillReference(const std::string& profession,
        const std::string& mhType,const std::string& ohType,
        std::vector<uint32_t>& outSkills,std::string& outLabel){
    outSkills.clear();outLabel.clear();
    const auto profWeapons=AlterEgo::GW2API::GetProfessionWeapons(profession);
    if(!profWeapons)return;
    // Mainhand skills (1-3, or 1-5 for two-handed)
    if (!mhType.empty()) {
        auto wit = profWeapons->find(mhType);
        if (wit != profWeapons->end()) {
            const auto& wd = wit->second;
            int count = wd.two_handed ? 5 : 3;

            // Check for attunement skills (Elementalist) — use Fire by default
            if (!wd.attunement_skills.empty()) {
                auto attIt = wd.attunement_skills.find("Fire");
                if (attIt == wd.attunement_skills.end())
                    attIt = wd.attunement_skills.begin(); // fallback to first
                for (int i = 0; i < count; i++) {
                    outSkills.push_back(attIt->second[i]);
                }
            } else {
                for (int i = 0; i < count; i++) {
                    outSkills.push_back(wd.skills[i]);
                }
            }

            // Thief dual wield: replace Weapon_3 if offhand-specific variant exists
            if (!wd.dual_wield.empty() && !ohType.empty() && count >= 3) {
                auto dwIt = wd.dual_wield.find(ohType);
                if (dwIt != wd.dual_wield.end()) {
                    outSkills[2] = dwIt->second;
                }
            }

            outLabel = WeaponDisplayName(mhType);
            if (wd.two_handed) { return; } // two-handed uses all 5 slots
        }
    }

    // Offhand skills (4-5)
    if (!ohType.empty()) {
        auto wit = profWeapons->find(ohType);
        if (wit != profWeapons->end()) {
            const auto& wd = wit->second;
            // Pad to 3 if mainhand didn't fill
            while (outSkills.size() < 3) outSkills.push_back(0);

            // Check for attunement skills (Elementalist offhand)
            if (!wd.attunement_skills.empty()) {
                auto attIt = wd.attunement_skills.find("Fire");
                if (attIt == wd.attunement_skills.end())
                    attIt = wd.attunement_skills.begin();
                outSkills.push_back(attIt->second[3]);
                outSkills.push_back(attIt->second[4]);
            } else {
                outSkills.push_back(wd.skills[3]);
                outSkills.push_back(wd.skills[4]);
            }

            if (!outLabel.empty()) outLabel += " / ";
            outLabel += WeaponDisplayName(ohType);
        }
    }
}
static std::array<std::string,4> SavedWeaponTypes(const AlterEgo::SavedBuild& build){
    std::array<std::string,4> types;
    constexpr const char* slots[]={"WeaponA1","WeaponA2","WeaponB1","WeaponB2"};
    for(size_t i=0;i<types.size();++i){
        const auto it=build.gear.find(slots[i]);
        if(it!=build.gear.end())types[i]=it->second.weapon_type;
    }
    return types;
}
void RenderWeaponSkillSection(const std::string& profession, const std::array<std::string,4>& types){
    if(profession.empty()||std::none_of(types.begin(),types.end(),[](const auto& t){return !t.empty();}))return;
    std::array<std::vector<uint32_t>,2> skills;
    std::array<std::string,2> labels;
    std::vector<uint32_t> demand;
    for(size_t i=0;i<2;++i){
        ResolveWeaponSkillReference(profession,types[2*i],types[2*i+1],skills[i],labels[i]);
        for(auto id:skills[i])if(id)demand.push_back(id);
    }
    if(!demand.empty())AlterEgo::GW2API::FetchSkillDetailsAsync(demand);
    // Keep native per-window expansion storage and the previous tree ID.
    const char* disclosureId="Weapon Skills##reference";
    auto* storage=ImGui::GetStateStorage();
    const ImGuiID key=ImGui::GetID(disclosureId);
    bool expanded=storage->GetBool(key,false);
    if(AlterEgo::UI::DisclosureHeading(disclosureId,expanded,"Weapon Skills")){
        expanded=!expanded;
        storage->SetBool(key,expanded);
    }
    if(expanded){
        ImGui::PushID(disclosureId);
        ImGui::Indent();
        if(profession=="Elementalist")ImGui::TextDisabled("Fire attunement when available.");
        if(demand.empty())ImGui::TextDisabled("Weapon skill reference unavailable.");
        for(size_t set=0;set<2;++set){
            if(skills[set].empty())continue;
            ImGui::PushID(static_cast<int>(set));
            ImGui::TextColored(AlterEgo::UI::SectionGold,"Set %s - %s",set?"II":"I",labels[set].c_str());
            const auto columns=AlterEgo::SkillEdit::IconColumns(ImGui::GetContentRegionAvail().x,
                ICON_SIZE,ImGui::GetStyle().ItemSpacing.x,static_cast<int>(skills[set].size()));
            for(size_t i=0;i<skills[set].size();++i){
                if(i%columns)ImGui::SameLine();
                ImGui::PushID(static_cast<int>(i));
                RenderSkillIcon(skills[set][i],ICON_SIZE);
                ImGui::PopID();
            }
            ImGui::PopID();
        }
        ImGui::Unindent();
        ImGui::PopID();
    }
}

// Render the full gear section for a saved build
static void RenderBuildGearPanel(AlterEgo::SavedBuild& build,bool editable) {
    AlterEgo::UI::EquipmentLayout("##saved_gear",AlterEgo::LibraryRuntime::Draft().mode||AlterEgo::GearEdit::HasRecordedAquaticGear(build.gear),
        [&](const char* slot){
            // Keep exact historical slot keys until a deliberate data edit.
            if(!build.gear.count(slot)&&std::strcmp(slot,"WeaponAquaticA")==0&&build.gear.count("AquaticA"))
                RenderBuildGearSlot(build,"AquaticA",editable);
            else if(!build.gear.count(slot)&&std::strcmp(slot,"WeaponAquaticB")==0&&build.gear.count("AquaticB"))
                RenderBuildGearSlot(build,"AquaticB",editable);
            else RenderBuildGearSlot(build,slot,editable);
        },
        [](const char* label,int){RenderSectionHeader(label,AlterEgo::UI::SectionGold);},
        AlterEgo::UI::AllEquipmentSections,[&]{
            const auto types=SavedWeaponTypes(build);
            RenderWeaponSkillSection(build.profession,types);
            if(std::none_of(types.begin(),types.end(),[](const auto& t){return !t.empty();})&&!build.weapons.empty()){
                std::string names;
                for(auto id:build.weapons){
                    if(!names.empty())names+=", ";
                    names+=AlterEgo::ChatLink::WeaponName(static_cast<uint16_t>(id));
                }
                ImGui::TextWrapped("Template weapon picks: %s",names.c_str());
            }
        });
}

// Re-resolve item names (rune, relic, sigils, stats) for a saved build from
// the GW2 API cache. If IDs are present but names are missing, queues async
// fetches so the next render attempt can fill them in. Handles the case where
// the GW2 API was unavailable or rate-limited at import time.
static void ResolveBuildItemNames(AlterEgo::SavedBuild& build) {
    bool changed = false;
    std::vector<uint32_t> missingItems;
    std::vector<uint32_t> missingStats;

    auto tryItem = [&](uint32_t id, std::string& name) {
        if (id == 0 || !name.empty()) return;
        const auto info = AlterEgo::GW2API::GetItemInfo(id);
        if (info && !info->name.empty()) {
            name = info->name;
            changed = true;
        } else {
            missingItems.push_back(id);
        }
    };

    tryItem(build.rune_id, build.rune_name);
    tryItem(build.relic_id, build.relic_name);
    // Imported builds specify infusions across the entire equipment set.
    // Resolve their display names after a restart even if the item cache
    // was missing when the build was first imported.
    for (const auto& inf : build.infusion_totals)
        if (inf.item_id && !AlterEgo::GW2API::GetItemInfo(inf.item_id))
            missingItems.push_back(inf.item_id);

    for (auto& [slot, gs] : build.gear) {
        tryItem(gs.sigil_id, gs.sigil);
        tryItem(gs.sigil2_id, gs.sigil2);
        for (uint32_t infId : gs.infusion_ids) {
            if (infId != 0 && !AlterEgo::GW2API::GetItemInfo(infId))
                missingItems.push_back(infId);
        }
        if (gs.rune_id == 0 && build.rune_id != 0) {
            // Propagate shared rune to armor slot if not yet set
            static const char* armorSlots[] = {"Helm","Shoulders","Coat","Gloves","Leggings","Boots"};
            for (const char* s : armorSlots) {
                if (slot == s) { gs.rune_id = build.rune_id; changed = true; break; }
            }
        }
        if (gs.rune_id != 0 && gs.rune.empty() && !build.rune_name.empty()) {
            gs.rune = build.rune_name;
            changed = true;
        }
        if (gs.stat_id == 0 && gs.item_id != 0) {
            const auto item = AlterEgo::GW2API::GetItemInfo(gs.item_id);
            if (!item) {
                missingItems.push_back(gs.item_id);
            } else if (const auto id=AlterEgo::TooltipCore::FixedStatId(item->details)) {
                const auto info = AlterEgo::GW2API::GetItemStatInfo(id);
                if (!info) missingStats.push_back(id);
                // A fixed item's public stats verify the text prefix. If the
                // source requested a different selected stat, do not silently
                // replace it with the item's default.
                if (info && (gs.stat_name.empty() ||
                    AlterEgo::NamedStats::SameCanonicalStat(gs.stat_name, info->name))) {
                    gs.stat_id = id;
                    gs.stat_name = info->name;
                    changed = true;
                }
            }
        }
        if (gs.stat_id != 0 && gs.stat_name.empty()) {
            const auto si = AlterEgo::GW2API::GetItemStatInfo(gs.stat_id);
            if (si && !si->name.empty()) {
                gs.stat_name = si->name;
                changed = true;
            } else {
                missingStats.push_back(gs.stat_id);
            }
        }
    }

    if (!missingItems.empty())
        AlterEgo::GW2API::FetchItemDetailsAsync(missingItems);
    if (!missingStats.empty())
        AlterEgo::GW2API::FetchItemStatDetailsAsync(missingStats);

    (void)changed; // display-only enrichment
}

// Resolve negative trait placeholders in a saved build once spec data is available
static void ResolveBuildTraitPlaceholders(AlterEgo::SavedBuild& build) {
    bool changed = false;
    for (int i = 0; i < 3; i++) {
        if (build.specializations[i].spec_id == 0) continue;
        const auto specInfo = AlterEgo::GW2API::GetSpecInfo(build.specializations[i].spec_id);
        if (!specInfo || specInfo->major_traits.size() < 9) continue;
        for (int tier = 0; tier < 3; tier++) {
            if (build.specializations[i].traits[tier] >= 0) continue;
            int choice = -(build.specializations[i].traits[tier]);
            if (choice >= 1 && choice <= 3) {
                int mIdx = tier * 3 + (choice - 1);
                build.specializations[i].traits[tier] = (int)specInfo->major_traits[mIdx];
                changed = true;
            }
        }
    }
    if (!build.source_url.empty()) {
        // Correct partially specified Snow Crows lines using the canonical
        // specialization metadata once it has arrived from the GW2 API.
        for (int i = 0; i < 3; ++i) {
            const auto spec = AlterEgo::GW2API::GetSpecInfo(build.specializations[i].spec_id);
            if (!spec || spec->major_traits.size() < 9) continue;
            std::array<int, 3> arranged{};
            bool allKnown = true;
            for (int trait : build.specializations[i].traits) {
                if (!trait) continue;
                auto pos = std::find(spec->major_traits.begin(), spec->major_traits.end(), (uint32_t)trait);
                if (pos == spec->major_traits.end()) { allKnown = false; break; }
                arranged[(pos - spec->major_traits.begin()) / 3] = trait;
            }
            if (allKnown)
                for (int tier = 0; tier < 3; ++tier)
                    if (build.specializations[i].traits[tier] != arranged[tier]) {
                        build.specializations[i].traits[tier] = arranged[tier];
                        changed = true;
                    }
        }
    }
    if (!build.source_url.empty() && build.chat_link.empty() &&
        AlterEgo::GW2API::HasPaletteData(build.profession)) {
        build.chat_link = AlterEgo::GW2API::EncodeSavedBuildToChatLink(build);
        changed = true;
    }
    (void)changed; // display-only enrichment
}

// Heal/Utility/Elite icon row for a build. When `editable`, each icon opens the skill
// picker for its slot (0=heal, 1-3=util, 4=elite) and draws a gold hover outline.
static void RenderBuildSkillRow(const AlterEgo::SavedBuild& src,float sz,bool editable,bool aquatic=false) {
    namespace SE=AlterEgo::SkillEdit;
    const auto& bar=aquatic?src.aquatic_skills:src.terrestrial_skills;
    ImGui::PushID(aquatic?"aquatic_bar":"terrestrial_bar");
    const auto slots=SE::WithPaletteBar(SE::DisplayBar(bar),src.rev_active_palettes,aquatic);
    if(!editable){
        RenderSkillBarPreview(slots,sz,aquatic);
    }else{
        const auto specs=SE::EligibleEliteIds(AlterEgo::GW2API::QualifiedEliteId(src.profession,
            {src.specializations[0].spec_id,src.specializations[1].spec_id,src.specializations[2].spec_id}));
        RenderSkillEditorBar(slots,sz,src.profession,specs,false,aquatic,false,[&](int slot,uint32_t next){
            auto& draft=aquatic?AlterEgo::LibraryRuntime::Draft().draft.aquatic_skills:AlterEgo::LibraryRuntime::Draft().draft.terrestrial_skills;
            const auto before=SE::DisplayBar(draft);
            if(SE::SetSlotWithPaletteEvidence(draft,AlterEgo::LibraryRuntime::Draft().draft.rev_active_palettes,aquatic,slot,next)){
                AlterEgo::LibraryRuntime::Draft().automaticSkillPruning.RecordManual(aquatic,before,SE::DisplayBar(draft));
                MarkEditDirty();
            }
        });
    }
    ImGui::PopID();
}

// The saved-build game mode should be legible against both dark and bright
// profession-tinted header backgrounds, without turning it into a button.
static void RenderBuildModeBadge(const char* mode) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const ImVec2 label = ImGui::CalcTextSize(mode);
    const float padX = 7.0f, padY = 2.0f;
    const ImVec2 size(label.x + 2.0f * padX, label.y + 2.0f * padY);
    const ImVec2 end(start.x + size.x, start.y + size.y);
    dl->AddRectFilled(start, end, IM_COL32(54, 65, 62, 235), 3.0f);
    dl->AddRect(start, end, IM_COL32(129, 157, 142, 220), 3.0f);
    dl->AddText(ImVec2(start.x + padX, start.y + padY),
        IM_COL32(237, 240, 233, 255), mode);
    ImGui::Dummy(size);
}

// Render the build preview panel for a saved build (reuses spec/trait rendering logic)
// Fixed build identity and actions; kept outside the scrolling detail child.
// One provider-neutral patch for initial import and later refresh. Initial
// imports can keep unresolved trait IDs in their published order (there is
// no local choice to overwrite); refreshes require known tiers for partial lines.
static int SourceTraitTier(uint32_t specId,uint32_t trait){
    using namespace AlterEgo;
    const auto spec=GW2API::GetSpecInfo(specId);
    if(spec&&spec->major_traits.size()>=9){
        const auto pos=std::find(spec->major_traits.begin(),spec->major_traits.end(),trait);
        return pos==spec->major_traits.end()?-2:static_cast<int>((pos-spec->major_traits.begin())/3);
    }
    const auto info=GW2API::GetTraitInfo(trait);
    return info&&info->tier>=1&&info->tier<=3?info->tier-1:-1;
}
static AlterEgo::SourceRefresh::ItemCompatibility SourceItemCompatibility(const AlterEgo::BuildGearSlot& old,const AlterEgo::SourceRefresh::GearPatch& next){
    using namespace AlterEgo;
    using C=SourceRefresh::ItemCompatibility;
    const auto item=GW2API::GetItemInfo(old.item_id);
    if(!item||!item->details.is_object())return C::Unknown;
    const auto& details=item->details;
    const auto choices=details.find("stat_choices");
    if(choices!=details.end()&&choices->is_array()&&!choices->empty()){
        if(next.stat&&std::find(choices->begin(),choices->end(),nlohmann::json(*next.stat))!=choices->end())return C::Compatible;
        return C::Unknown; // alternate itemstat IDs may represent the same family
    }
    const auto id=TooltipCore::FixedStatId(details);
    if(!id)return C::Unknown;
    if(next.stat&&id==*next.stat)return C::Compatible;
    const auto info=GW2API::GetItemStatInfo(id);
    const auto target=next.stat?GW2API::GetItemStatInfo(*next.stat):nullptr;
    const auto name=next.statName.value_or(target?target->name:std::string{});
    if(info&&!name.empty()&&!NamedStats::CanonicalStatName(info->name).empty()&&!NamedStats::CanonicalStatName(name).empty())
        return NamedStats::SameCanonicalStat(info->name,name)?C::Compatible:C::Incompatible;
    return C::Unknown;
}
static AlterEgo::SourceRefresh::Patch ProjectSourcePage(const AlterEgo::SnowCrows::Page& page,bool initial=false){
    using namespace AlterEgo;
    const auto catalog=PublicCatalog::Get();
    return SourceRefresh::FromPage(page,SourceTraitTier,initial,
        GW2API::ResolveContextualRevenantPalette,GW2API::HasRevenantPalettePair,
        [&](uint32_t code)->uint32_t{
            const auto* legend=PublicCatalog::FindLegend(catalog->legends,code);
            return legend?legend->swap:0;
        });
}
static bool SourcePageToSavedBuild(const AlterEgo::SnowCrows::Page& page,AlterEgo::SavedBuild& result,std::string& error){
    using namespace AlterEgo;
    GameMode mode=page.gameMode=="Raid"?GameMode::Raid:page.gameMode=="Fractal"?GameMode::Fractal:
        page.gameMode=="WvW"?GameMode::WvW:page.gameMode=="PvP"?GameMode::PvP:GameMode::PvE;
    auto blank=GW2API::CreateBlankBuild(page.profession,mode);
    blank.name=page.name;blank.source_url=page.sourceUrl;
    const auto patch=ProjectSourcePage(page,true);
    // Revenant current links are derived from the accepted composition;
    // the original packet is preserved independently even when filtered.
    if(page.profession!="Revenant")blank.chat_link=patch.verifiedTemplate;
    blank.original_chat_link=patch.verifiedTemplate;
    SourceRefresh::Report report;
    return SourceRefresh::Apply(blank,patch,result,report,error,
        [&](const auto& type){return IsWeaponTwoHanded(page.profession,type);},SourceItemCompatibility,true);
}
static void FetchBuildSource(const std::string& url, const std::string& refreshId = "") {
    if (g_BuildSourceBusy) return;
    if(!refreshId.empty()&&LibraryDraftOpen()){g_BuildSourceRefreshError="Finish the current Library editor first.";return;}
    const uint64_t revision=AlterEgo::GW2API::GetBuildLibraryRevision();
    g_BuildSourceBusy = true;
    g_BuildSourceRefreshError.clear();
    std::string normalized = AlterEgo::SnowCrows::NormalizeUrl(url);
    if (normalized.empty()) normalized = AlterEgo::MetaBattle::NormalizeUrl(url);
    AlterEgo::Background::Workers().Launch([normalized, refreshId,revision]() {
        BuildSourceFetchResult result;
        result.refresh = !refreshId.empty();
        result.targetId = refreshId;result.revision=revision;
        if (normalized.empty()) {
            result.error = "Unsupported build URL. Use Snow Crows or MetaBattle.";
        } else {
            const bool metaBattle = normalized.find("https://metabattle.com/") == 0;
            const char* source = metaBattle ? "MetaBattle" : "Snow Crows";
            const auto response = Skinventory::HttpClient::GetEx(normalized,
                "User-Agent: Mozilla/5.0 (compatible; AlterEgo/1.0)\r\n"
                "Accept: text/html\r\n");
            if (response.status_code != 200) {
                result.error = std::string(source) + " download failed (HTTP " +
                    std::to_string(response.status_code) + ").";
            } else {
                // All providers produce one common, validated Page structure.
                // Never write an incomplete result to the build library.
                const bool parsed = metaBattle
                    ? AlterEgo::MetaBattle::Parse(normalized, response.body, result.page, result.error)
                    : AlterEgo::SnowCrows::Parse(normalized, response.body, result.page, result.error);
                (void)parsed; // parser provides the actionable error on failure
            }
        }
        result.ready = true;
        std::lock_guard<std::mutex> lock(g_BuildSourceResultMutex);
        g_BuildSourceResult = std::move(result);
    }, [refreshId,revision] { BuildSourceFetchResult result; result.revision=revision; result.refresh = !refreshId.empty(); result.targetId = refreshId; result.error = "Build download interrupted."; result.ready = true; std::lock_guard<std::mutex> lock(g_BuildSourceResultMutex); g_BuildSourceResult = std::move(result); });
}

void PollBuildSource() {
    BuildSourceFetchResult received;
    {
        std::lock_guard<std::mutex> lock(g_BuildSourceResultMutex);
        if (!g_BuildSourceResult.ready) return;
        received = std::move(g_BuildSourceResult);
        g_BuildSourceResult = {};
    }
    g_BuildSourceBusy = false;
    if (!received.refresh && !g_LibShowImport) return; // dismissed import
    if (!received.error.empty()) {
        if (received.refresh) g_BuildSourceRefreshError = received.error;
        else g_LibImportError = received.error;
        return;
    }
    AlterEgo::SavedBuild build;
    std::string projectionError;
    if(!SourcePageToSavedBuild(received.page,build,projectionError)){
        if(received.refresh)g_BuildSourceRefreshError=projectionError;else g_LibImportError=projectionError;
        return;
    }
    // Opportunistic name/icon resolution; public API calls run asynchronously.
    std::vector<uint32_t> items, stats, traits, specs, skills;
    for (const auto& [slot, gs] : build.gear) {
        if (gs.item_id) items.push_back(gs.item_id);
        if (gs.stat_id) stats.push_back(gs.stat_id);
        if (gs.rune_id) items.push_back(gs.rune_id);
        if (gs.sigil_id) items.push_back(gs.sigil_id);
        if (gs.sigil2_id) items.push_back(gs.sigil2_id);
    }
    if (build.relic_id) items.push_back(build.relic_id);
    if (build.rune_id) items.push_back(build.rune_id);
    for (const auto& req : build.infusion_totals) items.push_back(req.item_id);
    for (const auto& spec : received.page.specs) {
        specs.push_back(spec.id);
        for (auto id : spec.traits) traits.push_back(id);
    }
    for (auto id : received.page.skills) skills.push_back(id);
    AlterEgo::GW2API::FetchItemDetailsAsync(items);
    AlterEgo::GW2API::FetchItemStatDetailsAsync(stats);
    AlterEgo::GW2API::FetchSpecDetailsAsync(specs);
    AlterEgo::GW2API::FetchTraitDetailsAsync(traits);
    AlterEgo::GW2API::FetchSkillDetailsAsync(skills);
    AlterEgo::GW2API::FetchProfessionPaletteAsync(build.profession);
    if (build.chat_link.empty() && AlterEgo::GW2API::HasPaletteData(build.profession))
        build.chat_link = AlterEgo::GW2API::EncodeSavedBuildToChatLink(build);
    if (received.refresh) {
        using namespace AlterEgo;
        auto reject=[&](const std::string& why){g_BuildSourceRefreshError=why;if(APIDefs)APIDefs->GUI_SendAlert(why.c_str());};
        if(received.revision!=GW2API::GetBuildLibraryRevision()||LibraryDraftOpen()){
            reject("Library changed or another editor opened during download. Refresh Source again.");return;
        }
        const auto& builds=GW2API::GetSavedBuilds();
        const auto it=std::find_if(builds.begin(),builds.end(),[&](const auto& b){return b.id==received.targetId;});
        if(it==builds.end()){reject("The source Loadout no longer exists.");return;}
        const auto old=*it;
        const auto patch=ProjectSourcePage(received.page);
        SavedBuild merged;SourceRefresh::Report report;std::string error;
        if(!SourceRefresh::Apply(old,patch,merged,report,error,[&](const auto& type){return IsWeaponTwoHanded(old.profession,type);},SourceItemCompatibility)){
            reject(error);return;
        }
        if(received.revision!=GW2API::GetBuildLibraryRevision()){
            reject("Library changed during source review. Refresh Source again.");return;
        }
        if(GW2API::EditorBuildSnapshot(old)==GW2API::EditorBuildSnapshot(merged)&&!report.offerInfusions){
            if(APIDefs)APIDefs->GUI_SendAlert("No supplied source fields changed this Loadout.");return;
        }
        Browse().selectedId=old.id;AlterEgo::LibraryRuntime::Draft().buildId=old.id;AlterEgo::LibraryRuntime::Draft().isNewBuild=false;
        EnterBuildEditMode(old);
        if(!AlterEgo::LibraryRuntime::Draft().refsReady||AlterEgo::LibraryRuntime::Draft().draftRevision!=received.revision){
            AlterEgo::LibraryRuntime::Draft().mode=false;AlterEgo::LibraryRuntime::Draft().draftId.clear();reject("Source review could not open at the original revision.");return;
        }
        AlterEgo::LibraryRuntime::Draft().draft=std::move(merged);AlterEgo::LibraryRuntime::Draft().sourceRefreshDraft=true;AlterEgo::LibraryRuntime::Draft().sourceRefreshNotes=std::move(report.notes);
        AlterEgo::LibraryRuntime::Draft().sourceRefreshSkillEvidence=GW2API::EditorBuildSnapshot(AlterEgo::LibraryRuntime::Draft().draft);
        if(report.offerInfusions)AlterEgo::LibraryRuntime::Draft().sourceInfusionOffer=patch.infusions;
        MarkEditDirty();Browse().detailsFetched=false;NavigateToLibraryCollection(0);
        if(APIDefs)APIDefs->GUI_SendAlert("Source changes staged. Review the Loadout and Save or Cancel.");
    } else {
        // Optional user-provided import name overrides the page's full title.
        if (g_LibImportName[0]) build.name = g_LibImportName;
        int idx = SaveImportedBuild(std::move(build),g_LibImportError);
        if (idx >= 0) {
            SelectLoadoutAt(idx);
            NavigateToLibraryCollection(0);
            Browse().detailsFetched = false;
            g_LibShowImport = false;
            g_LibImportBuf[0] = '\0';
            g_LibImportName[0] = '\0';
            g_LibImportError.clear();
            if (APIDefs) APIDefs->GUI_SendAlert(
                received.page.sourceUrl.find("metabattle.com") != std::string::npos
                    ? "MetaBattle build imported." : "Snow Crows build imported.");
        }
    }
}


static void CopyPortableLoadout(const std::string& loadoutId);
// Shared domain action wiring for header and context menu.
enum class SavedLoadoutAction { Copy, Compare, Edit, Rename, Duplicate, Delete };
static void ExecuteSavedLoadoutAction(SavedLoadoutAction action,
                                      const AlterEgo::SavedBuild& build) {
    switch (action) {
    case SavedLoadoutAction::Copy:
        CopyPortableLoadout(build.id);
        break;
    case SavedLoadoutAction::Compare:
        RequestUserNavigation(NavigationIntent::Compare(build.id));
        break;
    case SavedLoadoutAction::Edit:
        if(OtherLibraryEditorOpen()){if(APIDefs)APIDefs->GUI_SendAlert("Finish the current Library editor first.");break;}
        Browse().selectedId=build.id;
        AlterEgo::LibraryRuntime::Draft().buildId = build.id;
        EnterBuildEditMode(build);
        break;
    case SavedLoadoutAction::Rename:
    case SavedLoadoutAction::Duplicate:
        if(LibraryDraftOpen()){if(APIDefs)APIDefs->GUI_SendAlert("Finish the current Library editor first.");break;}
        g_LibNameTarget={build.id,build.name,AlterEgo::GW2API::GetBuildLibraryRevision()};
        g_LibNameAction.Start(build.name,action==SavedLoadoutAction::Duplicate);
        break;
    case SavedLoadoutAction::Delete:
        if(LibraryDraftOpen()){if(APIDefs)APIDefs->GUI_SendAlert("Finish the current Library editor first.");break;}
        g_LibDeleteTarget={build.id,build.name,AlterEgo::GW2API::GetBuildLibraryRevision()};g_LibDeletePending=true;g_LibDeleteError.clear();
        break;
    }
}
static void RenderSavedBuildHeader(const AlterEgo::SavedBuild& build, bool showEditButton = true) {
    const auto& display=AlterEgo::LibraryRuntime::Draft().mode&&AlterEgo::LibraryRuntime::Draft().draftId==build.id?AlterEgo::LibraryRuntime::Draft().draft:build;
    ImVec4 profColor = GetProfessionColor(display.profession);
    {
        // Use the same qualified current context as component selectors;
        // an unsaved change must not display the original elite's emblem.
        std::optional<uint32_t> elite;
        const auto eliteSpec=SavedBuildIdentityElite(display,&elite);

        // Build header card: gold accent bar, name in profession color, sub-line with prof + mode
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 pos = ImGui::GetCursorScreenPos();
        float w = ImGui::GetContentRegionAvail().x;
        float lineH = ImGui::GetTextLineHeightWithSpacing();
        const float headerIconSz = 44.0f;
        float h = std::max(lineH * 2.0f + 6.0f,
            AlterEgo::LibraryRuntime::Draft().mode ? 68.0f : headerIconSz + 10.0f);
        // Gradient bg using profession color
        ImU32 left = ImGui::ColorConvertFloat4ToU32(
            ImVec4(profColor.x * 0.24f, profColor.y * 0.24f, profColor.z * 0.24f, 0.55f));
        ImU32 right = IM_COL32(0, 0, 0, 0);
        dl->AddRectFilledMultiColor(
            ImVec2(pos.x + 4, pos.y), ImVec2(pos.x + w, pos.y + h),
            left, right, right, left);
        // Gold left bar
        ImU32 barTop = IM_COL32(227, 196, 122, 255);
        ImU32 barBot = IM_COL32(140, 113, 55, 255);
        dl->AddRectFilledMultiColor(
            ImVec2(pos.x, pos.y + 2),
            ImVec2(pos.x + 3, pos.y + h - 2),
            barTop, barTop, barBot, barBot);
        // Underline
        dl->AddLine(
            ImVec2(pos.x + 4, pos.y + h),
            ImVec2(pos.x + w, pos.y + h),
            ImGui::ColorConvertFloat4ToU32(ImVec4(profColor.x, profColor.y, profColor.z, 0.35f)), 1.0f);

        // Class icon on the left — prefer elite-spec emblem, fall back to profession
        float iconLeft = pos.x + 10.0f;
        float iconTop = pos.y + (h - headerIconSz) * 0.5f;
        Texture_t* iconTex = nullptr;
        if (eliteSpec) {
            uint32_t specIconId = 2000000u + eliteSpec->id;
            iconTex = AlterEgo::IconManager::GetOrRequestIcon(specIconId,eliteSpec->profession_icon_big_url,true);
        }
        if (!iconTex || !iconTex->Resource) {
            uint32_t profIconId = GetProfessionBigIconId(build.profession);
            const auto prof = AlterEgo::GW2API::GetProfessionInfo(build.profession);
            iconTex = AlterEgo::IconManager::GetOrRequestIcon(profIconId,prof?prof->icon_big_url:"",true);
        }
        if (iconTex && iconTex->Resource) {
            dl->AddImage(iconTex->Resource,
                ImVec2(iconLeft, iconTop),
                ImVec2(iconLeft + headerIconSz, iconTop + headerIconSz),
                ImVec2(0,0), ImVec2(1,1), IM_COL32(255, 255, 255, 255));
        }

        // Title + subtitle to the right of the icon. Use elite spec name as the
        // primary identifier when present; profession name as a subtitle line.
        float textX = iconLeft + headerIconSz + 10.0f;
        // An editable name is an input frame (taller than a text line).
        // Calculate both row heights explicitly so its bottom never overlaps
        // the game-mode chips when action controls gain vertical padding.
        const float titleRowH = AlterEgo::LibraryRuntime::Draft().mode ? ImGui::GetFrameHeight()
                                               : ImGui::GetTextLineHeight();
        const float modeRowH = AlterEgo::LibraryRuntime::Draft().mode
            ? ImMax(22.0f, ImGui::GetTextLineHeight() + 4.0f)
            : ImGui::GetTextLineHeight();
        const float headerTextGap = 3.0f;
        float textTop = pos.y + (h - titleRowH - modeRowH - headerTextGap) * 0.5f;

        // Title: build name (editable input while editing). Subtitle: elite spec +
        // profession + mode (mode becomes clickable chips bound to the draft).
        ImGui::SetCursorScreenPos(ImVec2(textX, textTop));
        if (AlterEgo::LibraryRuntime::Draft().mode) {
            const float nameWidth=std::max(1.f,std::min(220.f,ImGui::GetContentRegionAvail().x));
            ImGui::SetNextItemWidth(nameWidth);
            ImGui::PushStyleColor(ImGuiCol_Text, profColor);
            if (AlterEgo::UI::InputText("##edit_name", AlterEgo::LibraryRuntime::Draft().name)) MarkEditDirty();
            ImGui::PopStyleColor();

            // "EDITING" badge with a drawn dot (Nexus's font atlas has no ● glyph).
            const char* badge = "EDITING";
            ImVec2 ts = ImGui::CalcTextSize(badge);
            float dotR = ts.y * 0.26f;
            float bx = textX + nameWidth + 10.0f, by = textTop + 1.0f;
            float gap = dotR * 2.0f + 6.0f;
            if(bx+gap+ts.x+5<=pos.x+w){
            dl->AddRectFilled(ImVec2(bx - 5, by - 2),
                              ImVec2(bx + gap + ts.x + 5, by + ts.y + 2),
                              IM_COL32(120, 90, 30, 230), 3.0f);
            dl->AddCircleFilled(ImVec2(bx + dotR, by + ts.y * 0.5f), dotR,
                                IM_COL32(240, 120, 120, 255));
            dl->AddText(ImVec2(bx + gap, by), IM_COL32(245, 210, 120, 255), badge);
            }
        } else {
            ImGui::TextColored(profColor, "%s", build.name.c_str());
            if(ImGui::IsItemHovered())ImGui::SetTooltip("%s",build.name.c_str());
        }

        ImGui::SetCursorScreenPos(ImVec2(textX, textTop + titleRowH + headerTextGap));
        std::string sub;
        if (eliteSpec) { sub = eliteSpec->name; sub += " "; }
        sub += display.profession;
        if(!elite)sub+=" / Specialization unverified";
        // Brighten the specialization/profession text. Show the read-only mode
        // in a compact high-contrast badge; editing keeps its existing chips.
        ImGui::TextColored(ImVec4(0.87f, 0.86f, 0.79f, 1.0f),
            "%s", sub.c_str());
        ImGui::SetCursorScreenPos(ImVec2(pos.x,pos.y+h+4));
        if(!AlterEgo::LibraryRuntime::Draft().mode){
            const auto displayModes=build.game_modes.empty()?std::vector<AlterEgo::GameMode>{build.game_mode}:build.game_modes;
            for(size_t m=0;m<displayModes.size();++m){
                if(m)AlterEgo::UI::SameLineIfActionFits(GameModeLabel(displayModes[m]));
                RenderBuildModeBadge(GameModeLabel(displayModes[m]));
            }
        }else{
            if(AlterEgo::LibraryRuntime::Draft().draft.game_modes.empty())AlterEgo::LibraryRuntime::Draft().draft.game_modes={AlterEgo::LibraryRuntime::Draft().draft.game_mode};
            if(RenderGameModeSelector("saved-build-edit",AlterEgo::LibraryRuntime::Draft().draft.game_modes,true)){
                AlterEgo::LibraryRuntime::Draft().draft.game_mode=AlterEgo::LibraryRuntime::Draft().draft.game_modes.front();MarkEditDirty();
            }
        }

        // Top-right header buttons. Editing: Save / Cancel. Otherwise: Share / Edit / Delete.
        if (showEditButton) {
            if (AlterEgo::LibraryRuntime::Draft().mode) {
                // Compare the actual editable fields and reference IDs, not sticky activity flags.
                AlterEgo::LibraryRuntime::Draft().dirty=LoadoutDraftDirty();
                const bool stale=AlterEgo::LibraryRuntime::Draft().draftRevision!=AlterEgo::GW2API::GetBuildLibraryRevision();
                const bool valid=AlterEgo::LibraryRuntime::Draft().refsReady&&!stale&&!AlterEgo::LibraryRuntime::Draft().gearDialogOpen&&!AlterEgo::LibraryRuntime::Draft().name.empty();
                const bool canSave=AlterEgo::EditorLifecycle::CanSave(valid,AlterEgo::LibraryRuntime::Draft().dirty,AlterEgo::LibraryRuntime::Draft().isNewBuild,AlterEgo::LibraryRuntime::Draft().savePending);
                const char* why=stale?"Library changed. Reopen the Loadout before saving.":AlterEgo::LibraryRuntime::Draft().gearDialogOpen?"Apply or cancel gear customization first.":!AlterEgo::LibraryRuntime::Draft().refsReady?"References unavailable.":AlterEgo::LibraryRuntime::Draft().name.empty()?"Enter a name.":"No changes to save.";
                const auto action=AlterEgo::UI::SaveCancel("loadout_header",canSave,"Save",why,AlterEgo::LibraryRuntime::Draft().savePending,AlterEgo::LibraryRuntime::Draft().error.c_str());
                if(action==AlterEgo::UI::EditAction::Save){
                    AlterEgo::LibraryRuntime::Draft().draft.name=AlterEgo::LibraryRuntime::Draft().name;AlterEgo::LibraryRuntime::Draft().draft.notes=AlterEgo::LibraryRuntime::Draft().notes;
                    if(AlterEgo::LibraryRuntime::Draft().draft.game_modes.empty())AlterEgo::LibraryRuntime::Draft().draft.game_modes={AlterEgo::LibraryRuntime::Draft().draft.game_mode};
                    AlterEgo::LibraryRuntime::Draft().draft.game_mode=AlterEgo::LibraryRuntime::Draft().draft.game_modes.front();
                    AlterEgo::LibraryRuntime::Draft().reviewPending=true;
                }
                if(AlterEgo::UI::DiscardRequested("Discard changes?##editcancel",
                    action==AlterEgo::UI::EditAction::Cancel,AlterEgo::LibraryRuntime::Draft().dirty||GearDraftDirty(),AlterEgo::LibraryRuntime::Draft().savePending,
                    "Unsaved Loadout and gear changes will be lost.")){
                    if(AlterEgo::LibraryRuntime::Draft().isNewBuild){
                        AlterEgo::LibraryRuntime::Draft().discardNewBuildId=build.id;AlterEgo::LibraryRuntime::Draft().discardNewBuildRevision=AlterEgo::LibraryRuntime::Draft().draftRevision;
                    }else{
                        CloseLoadoutDraft();
                    }
                }
            } else {
            if (RenderActionButton("Edit##headerBuild")) ExecuteSavedLoadoutAction(SavedLoadoutAction::Edit, build);
            AlterEgo::UI::SameLineIfActionFits("Rename");
            if (RenderActionButton("Rename##headerBuild")) ExecuteSavedLoadoutAction(SavedLoadoutAction::Rename, build);
            AlterEgo::UI::SameLineIfActionFits("Duplicate");
            if (RenderActionButton("Duplicate##headerBuild")) ExecuteSavedLoadoutAction(SavedLoadoutAction::Duplicate, build);
            AlterEgo::UI::SameLineIfActionFits("Copy");
            if (RenderActionButton("Copy##headerBuild")) ExecuteSavedLoadoutAction(SavedLoadoutAction::Copy, build);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Copy Portable Loadout");
            AlterEgo::UI::SameLineIfActionFits("Share");
            if (RenderActionButton("Share##headerBuild")) ImGui::OpenPopup("##share_menu");
            AlterEgo::UI::SameLineIfActionFits("Compare");
            if (RenderActionButton("Compare##headerBuild")) ExecuteSavedLoadoutAction(SavedLoadoutAction::Compare, build);
            AlterEgo::UI::SameLineIfActionFits("Delete");
            if (AlterEgo::UI::Button("Delete##headerBuild", ImVec2(0,0), AlterEgo::UI::ButtonRole::Destructive)) ExecuteSavedLoadoutAction(SavedLoadoutAction::Delete, build);

            // Share menu: the three share actions that used to live in the
            // (now-removed) right-click context menu.
            if (ImGui::BeginPopup("##share_menu")) {
                RenderBuildShareMenuItems(build);
                ImGui::EndPopup();
            }

            } // end else (non-edit Share / Edit / Delete cluster)

        }

        // Native layout continues after the mode and action rows.
    }

}

static void RenderLoadoutComponentSelectors(const std::string& loadoutId);
static void RenderSavedBuildPreview(const AlterEgo::SavedBuild& source) {
    RenderLoadoutComponentSelectors(source.id);
    ImGui::Spacing();
    // Same heading, row metrics and full-label hit target as Clears/Vault.
    namespace CT=AlterEgo::CompletionTheme;
    namespace GB=AlterEgo::GroupBrowse;
    ImGui::PushID("##loadout_visual_section");
    bool expanded=GB::Expanded(Browse().detailOverrides,"loadout",true);
    bool toggle=CT::CenteredSectionToggle(expanded,"Loadout");
    CT::SectionHeading("Loadout",nullptr);
    const auto heading=CT::BeginHeadingTarget("##section_heading_target");
    toggle=ImGui::IsItemClicked(ImGuiMouseButton_Left)||toggle;
    CT::EndHeadingTarget(heading);
    ImGui::PopID();
    if(toggle&&GB::Toggle(Browse().detailOverrides,"loadout")){
        expanded=GB::Expanded(Browse().detailOverrides,"loadout",true);
        SaveSession();
    }
    if(!expanded)return;
    auto build=source;
    // Try to resolve any placeholder traits (negative values from import without spec cache)
    // Safe to cast: we only mutate trait values from negative to positive
    ResolveBuildTraitPlaceholders(build);
    // Re-resolve any item/stat names that weren't available at import time
    // (e.g. API rate-limited or offline). Queues async fetches for missing IDs.
    ResolveBuildItemNames(build);
    const auto& metadataSource=AlterEgo::LibraryRuntime::Draft().mode?AlterEgo::LibraryRuntime::Draft().draft:build;
    DemandSavedGearMetadata(metadataSource);
    AlterEgo::GW2API::FetchSpecDetailsAsync({metadataSource.specializations[0].spec_id,metadataSource.specializations[1].spec_id,metadataSource.specializations[2].spec_id});
    AlterEgo::GW2API::FetchProfessionInfoAsync(metadataSource.profession);
    ImGui::Spacing();

    const auto& specSource=AlterEgo::LibraryRuntime::Draft().mode?AlterEgo::LibraryRuntime::Draft().draft:build;
    RenderSpecializationGrid(specSource.specializations,specSource.profession,AlterEgo::LibraryRuntime::Draft().mode,
        [&](int slot,uint32_t next){
            const auto previous=AlterEgo::GW2API::QualifiedEliteId(AlterEgo::LibraryRuntime::Draft().draft.profession,
                {AlterEgo::LibraryRuntime::Draft().draft.specializations[0].spec_id,AlterEgo::LibraryRuntime::Draft().draft.specializations[1].spec_id,AlterEgo::LibraryRuntime::Draft().draft.specializations[2].spec_id});
            if(AlterEgo::LibraryRuntime::Draft().draft.profession=="Revenant"){
                auto candidate=AlterEgo::LibraryRuntime::Draft().draft;
                const auto priorThird=candidate.specializations[2].spec_id;
                if(AlterEgo::SkillEdit::SetSpecialization(candidate.specializations,slot,next,
                    [](uint32_t id){const auto info=AlterEgo::GW2API::GetSpecInfo(id);return info&&info->elite;})){
                    if(AlterEgo::GW2API::ReconcileDraftStanceSpecialization(candidate,priorThird)){
                        AlterEgo::LibraryRuntime::Draft().draft=std::move(candidate);MarkEditDirty();
                    }else if(APIDefs)APIDefs->GUI_SendAlert("Stance context could not be qualified; specialization unchanged.");
                }
                return;
            }
            if(AlterEgo::SkillEdit::SetSpecialization(AlterEgo::LibraryRuntime::Draft().draft.specializations,slot,next,
                [](uint32_t id){const auto info=AlterEgo::GW2API::GetSpecInfo(id);return info&&info->elite;})){
                const auto cleared=AlterEgo::GW2API::ReconcileDraftSkillSpecialization(AlterEgo::LibraryRuntime::Draft().draft,previous,!previous,&AlterEgo::LibraryRuntime::Draft().automaticSkillPruning);
                if(cleared&&APIDefs)APIDefs->GUI_SendAlert("Incompatible skills cleared from the Loadout draft. Choose replacements.");
                MarkEditDirty();
            }
        },[&](int slot,int tier,int next){
            auto& prior=AlterEgo::LibraryRuntime::Draft().draft.specializations[slot].traits[tier];
            if(prior!=next){prior=next;MarkEditDirty();}
        });
    if(AlterEgo::LibraryRuntime::Draft().mode&&AlterEgo::LibraryRuntime::Draft().automaticSkillPruning.HasPending())
        ImGui::TextDisabled("Some recorded skills have unverified eligibility; rechecked before Save.");

    ImGui::Spacing();
    ImGui::Separator();

    const float skillSz=ICON_SIZE;
    const AlterEgo::SavedBuild& skillSrc=AlterEgo::LibraryRuntime::Draft().mode?AlterEgo::LibraryRuntime::Draft().draft:build;
    const bool skillEditable=AlterEgo::LibraryRuntime::Draft().mode&&skillSrc.profession!="Revenant";
    if(skillSrc.profession=="Ranger"||skillSrc.profession=="Revenant"){
        const bool legend=skillSrc.profession=="Revenant";
        ImGui::Spacing();RenderSectionHeader(legend?AlterEgo::Composable::kStancesLabel:"Pets",AlterEgo::UI::SectionGold);
        auto slots=skillSrc.CompanionSlots(legend);
        const std::vector<AlterEgo::SkillEdit::EliteContext> contexts=legend?
            std::vector<AlterEgo::SkillEdit::EliteContext>{AlterEgo::GW2API::RevenantEliteContext({skillSrc.specializations[0].spec_id,skillSrc.specializations[1].spec_id,skillSrc.specializations[2].spec_id})}:
            std::vector<AlterEgo::SkillEdit::EliteContext>{};
        const bool stanceContextKnown=!legend||contexts.front().has_value();
        const auto stanceData=legend?RevenantTypedContext(skillSrc,slots):nlohmann::json::object();
        const auto ownerThird=legend?QualifiedStanceOwnerThird(
            {skillSrc.specializations[0].spec_id,skillSrc.specializations[1].spec_id,skillSrc.specializations[2].spec_id},slots):std::nullopt;
        const auto renderConfiguration=[&](size_t env,size_t position){
            const auto originalSlots=skillSrc.CompanionSlots(true);
            if(slots.values[env*2]!=originalSlots.values[env*2]||slots.values[env*2+1]!=originalSlots.values[env*2+1]){
                ImGui::TextDisabled("Requalifying configuration");return;
            }
            const auto state=RenderSavedStancePosition(stanceData,env,position,skillSz,ownerThird);
            if(!AlterEgo::LibraryRuntime::Draft().mode)return;
            using State=AlterEgo::SkillEdit::SavedStanceBarState;
            if(state==State::Missing||state==State::Unresolved||state==State::Current)
                RenderLoadoutConfigureStance(AlterEgo::LibraryRuntime::Draft().draft,env,position);
            if(state==State::Current||state==State::InactiveEvidence)
                RenderLoadoutStanceUtilityActions(AlterEgo::LibraryRuntime::Draft().draft,env,position!=0);
        };
        const bool aquatic=AlterEgo::LibraryRuntime::Draft().mode||!legend||AlterEgo::SkillEdit::SavedStanceEnvironmentVisible(stanceData,slots,1);
        if(const auto changed=RenderProfessionPairSection(legend,slots,AlterEgo::LibraryRuntime::Draft().mode&&stanceContextKnown,contexts,renderConfiguration,false,aquatic)){
            auto payload=skillSrc.CompanionPayload(legend);
            for(int i=0;i<4;++i)if(changed&(1u<<i)){
                const auto id=slots.values[i];
                AlterEgo::SkillEdit::SetCompanionPayloadSlot(payload,i,id);
                if(!legend&&i<2)AlterEgo::LibraryRuntime::Draft().draft.pets.terrestrial[i]=id;
                else if(!legend)AlterEgo::LibraryRuntime::Draft().draft.pets.aquatic[i-2]=id;
            }
            if(legend){
                if(AlterEgo::GW2API::TransitionDraftStances(AlterEgo::LibraryRuntime::Draft().draft,payload,AlterEgo::LibraryRuntime::Draft().draft.specializations[2].spec_id))MarkEditDirty();
                else if(APIDefs)APIDefs->GUI_SendAlert("Stance context could not be preserved; draft unchanged.");
            }else{AlterEgo::LibraryRuntime::Draft().draft.pets_recorded=true;AlterEgo::LibraryRuntime::Draft().draft.pets_source_slots=std::move(payload);MarkEditDirty();}
        }
        if(legend)RenderRevenantContextWarnings(RevenantTypedContext(skillSrc,slots));
    }

    if(skillSrc.profession!="Revenant"){
        RenderSkillSectionHeader(false);
        RenderBuildSkillRow(skillSrc,skillSz,skillEditable);
        const bool recordedAquatic=AlterEgo::SkillEdit::HasSkillSelection(
            AlterEgo::SkillEdit::WithPaletteBar(AlterEgo::SkillEdit::DisplayBar(skillSrc.aquatic_skills),
                skillSrc.rev_active_palettes,true,false));
        if(AlterEgo::LibraryRuntime::Draft().mode||recordedAquatic){
            RenderSkillSectionHeader(true);
            RenderBuildSkillRow(skillSrc,skillSz,skillEditable,true);
        }
    }

    ImGui::Spacing();
    ImGui::Spacing();

    // Shared equipment layout begins with Weapons and their derived reference.
    if(AlterEgo::LibraryRuntime::Draft().gearDialogOpen)ImGui::TextDisabled("Save or cancel the gear customization draft first.");
    RenderBuildGearPanel(AlterEgo::LibraryRuntime::Draft().mode ? AlterEgo::LibraryRuntime::Draft().draft : build,AlterEgo::LibraryRuntime::Draft().mode&&AlterEgo::LibraryRuntime::Draft().refsReady&&!AlterEgo::LibraryRuntime::Draft().gearDialogOpen&&
        AlterEgo::GetInfusionMode(AlterEgo::LibraryRuntime::Draft().draft)!=AlterEgo::InfusionMode::Conflict);

    // One shared footer for Saved and Edit; notes always follow infusion totals.
    const auto& snapshot = AlterEgo::LibraryRuntime::Draft().mode ? AlterEgo::LibraryRuntime::Draft().draft : build;
    RenderSavedInfusionMode(snapshot,
        AlterEgo::LibraryRuntime::Draft().mode&&AlterEgo::LibraryRuntime::Draft().refsReady&&!AlterEgo::LibraryRuntime::Draft().gearDialogOpen ? &AlterEgo::LibraryRuntime::Draft().draft : nullptr,
        {AlterEgo::LibraryRuntime::Draft().infusionSlotDraft,AlterEgo::LibraryRuntime::Draft().infusionTotalsDraft,MarkEditDirty});
    ImGui::Spacing();
    // Use the standard white, regular-size section label in both modes.
    // Editing previously used muted brown and the read-only view compressed
    // the heading into the notes body.
    if (AlterEgo::LibraryRuntime::Draft().mode || !build.notes.empty()) {
        ImGui::TextUnformatted("Notes");
        if (AlterEgo::LibraryRuntime::Draft().mode) {
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
            if (AlterEgo::UI::InputTextMultiline("##edit_notes", AlterEgo::LibraryRuntime::Draft().notes, ImVec2(0, 50)))
                MarkEditDirty();
            if (ImGui::IsItemDeactivatedAfterEdit()) MarkEditDirty();
        } else {
            ImGui::TextWrapped("%s", build.notes.c_str());
        }
    }

}

static void RenderSavedLoadoutClipboardActions(const AlterEgo::SavedBuild& saved){
    using namespace AlterEgo::UI;
    CopyNameMenuItem(saved.name,"Copy Name",true);
    CopyNativeLinkMenuItem(saved.chat_link,"Copy Build Chat Link");
    if(MenuAction("Copy Portable Loadout",MenuIcon::Copy))ExecuteSavedLoadoutAction(SavedLoadoutAction::Copy,saved);
    if(BeginActionMenu("Share",MenuIcon::Share)){RenderBuildShareMenuItems(saved);ImGui::EndMenu();}
}
void SavedLoadoutSelectorActions(const AlterEgo::SavedBuild& saved, const AlterEgo::Character* ch, bool separateNavigation){
    using namespace AlterEgo::UI;
    RenderSavedLoadoutClipboardActions(saved);
    if(separateNavigation)ImGui::Separator();
    if(MenuAction("Compare",MenuIcon::Compare)){
        if(ch)NavigateToCharacterLoadoutCompare(*ch,saved);else ExecuteSavedLoadoutAction(SavedLoadoutAction::Compare,saved);
    }
    if(MenuAction("Open in Library",MenuIcon::Open)){
        RequestLibraryRecord(0,saved.id);
    }
}


using ComponentJson = nlohmann::json;

static const struct { const char* kind; const char* label; } kComponentKinds[] = {
    {"base_build", "Base Build"},
    {"skills", "Skills"},
    {"weapons", "Weapons"},
    {"sigils", "Sigils"},
    {"armor", "Armor"},
    {"runes", "Runes"},
    {"trinkets", "Trinkets"},
    {"relic", "Relics"},
    {"infusions", "Infusions"},
    {"aquatic", "Aquatic"},
    {"pets", "Pets"},
    {"legends", AlterEgo::Composable::kStancesLabel}
};

static const char* ComponentLabel(const std::string& kind) {
    for (const auto& entry : kComponentKinds)
        if (kind == entry.kind) return entry.label;
    return "Unknown";
}

struct ComponentUICommand {
    enum Type { None, Assign, CopyEditedForLoadout, SetFashion, Create, Duplicate,
                Rename, EditShared, RemoveUnused, ImportPortableLoadout, ImportPortableComponent, Consolidate, ReuseEdited, ApplySet, RenameSet, RemoveSet, DetachSet, SaveSet, DuplicateSet, AssignSetPart, SaveReferences, SaveSetDraft, CreateSet } type = None;
    std::string loadout_id, kind, component_id, name;
    ComponentJson data = ComponentJson::object();
    uint64_t expected_revision = 0;
    std::string candidate_id;
    AlterEgo::Composable::NameOrigin nameOrigin=AlterEgo::Composable::NameOrigin::Unknown;
    bool generateName=false;
    ComponentJson reviewedBaseStances=ComponentJson::array();
};
static ComponentUICommand g_ComponentCommand;
using ReferenceMap=std::map<std::string,std::string>;
struct ReferenceEditorDraft {
    bool open=false, isSet=false, queued=false, confirmed=false, parentDraft=false, newSet=false;
    bool closeRequested=false;
    uint64_t revision=0;
    std::string id,name,setId,fashionId,error;
    ReferenceMap refs,originalRefs,inherited,originalInherited;
    std::string originalName,originalSet,originalFashion;
};
static ReferenceEditorDraft g_ReferenceEditor;
static std::string g_ComponentSearch;
static bool g_ComponentUnusedOnly = false;
static int g_ComponentSort = 0; // Name, Loadout count
static bool g_ComponentSortAscending=true;
static std::string g_ComponentSelectedId,g_ComponentRevealId;
static std::string g_ComponentSelectedKind;
static std::string g_ComponentEditorId;
static std::string g_ComponentEditorKind;
static std::string g_ComponentEditorName;
static bool g_ComponentEditorAutoName = false;
static bool g_ComponentNameRegenerate=false;
static AlterEgo::Composable::NameOrigin g_ComponentEditorNameOrigin=AlterEgo::Composable::NameOrigin::Unknown,
    g_ComponentEditorInitialNameOrigin=AlterEgo::Composable::NameOrigin::Unknown;
static ComponentJson g_ComponentNameRequestedDraft;
static bool g_ComponentNameRequested=false;
static ComponentJson g_ComponentEditorDraft = ComponentJson::object();
static std::optional<ComponentJson> g_ComponentInfusionSlotDraft,g_ComponentInfusionTotalsDraft;
static std::string g_ComponentEditorError;
static bool g_ComponentEditorOpen = false;
static bool g_ComponentCloseRequested=false;
static ComponentJson g_ComponentEditorBaseline;
static std::string g_ComponentEditorInitialName;
static bool g_ComponentEditorNew = false;
static std::string g_ComponentEditorMode; // create, duplicate, edit, copy_for_loadout
static bool g_ComponentEditorSaveQueued = false;
static std::string g_ComponentEditorPrivateLoadoutId;
static std::string g_ComponentStatus;
static uint64_t g_ComponentEditorRevision = 0;
static AlterEgo::UI::NameActionDraft g_ComponentNameAction;
static AlterEgo::RecordSelection::RevisionTarget g_ComponentNameTarget;
static std::string g_ComponentNameKind;
static std::map<std::pair<std::string,std::string>,int> g_ComponentUsageIndex;
static std::map<std::pair<std::string,std::string>,std::vector<std::string>> g_ComponentEffectiveLoadouts;
static std::map<std::string,AlterEgo::Composable::SkillProfessionEvidence> g_ComponentSkillOwners;


// Revision-scoped derived read projection, not a persistent owner.
// Reuse the graph already parsed for usage/ownership indexes to qualify
// reference candidates against exactly the same saved graph as commit.
static AlterEgo::Composable::Document g_ComponentReferenceGraph;
static const ComponentJson& ComponentUISnapshot() {
    static ComponentJson cached = ComponentJson::object();
    static uint64_t previousRevision = 0;
    const uint64_t revision = AlterEgo::GW2API::GetBuildLibraryRevision();
    if (revision != previousRevision || !cached.contains("loadouts")) {
        ComponentJson latest;
        if (AlterEgo::GW2API::GetComposableLoadouts(latest))
            cached = std::move(latest);
        else cached = ComponentJson::object();
        g_ComponentUsageIndex.clear();g_ComponentEffectiveLoadouts.clear();
        g_ComponentReferenceGraph={};std::string error;
        g_ComponentSkillOwners.clear();
        if(AlterEgo::Composable::FromJson(cached,g_ComponentReferenceGraph,error)){
            const auto& graph=g_ComponentReferenceGraph;
            for(const auto& l:graph.loadouts)for(const auto& [kind,id]:AlterEgo::Composable::EffectiveRefs(graph,l))
                g_ComponentEffectiveLoadouts[{kind,id}].push_back(l.id);
            const auto group=graph.components.find("skills");
            if(group!=graph.components.end())for(const auto& part:group->second)
                g_ComponentSkillOwners[part.id]=AlterEgo::Composable::SkillsOwnerEvidence(graph,part.id);
        }else g_ComponentReferenceGraph={};
        if (cached.contains("loadouts")) for (const auto& l : cached.at("loadouts"))
            if (l.contains("refs") && l.at("refs").is_object())
                for (auto ref=l.at("refs").begin(); ref!=l.at("refs").end(); ++ref)
                    if(ref.value().is_string()) ++g_ComponentUsageIndex[{ref.key(),ref.value().get<std::string>()}];
        if(cached.contains("equipment_sets"))for(const auto& set:cached.at("equipment_sets"))
            for(auto ref=set.at("refs").begin();ref!=set.at("refs").end();++ref)
                ++g_ComponentUsageIndex[{ref.key(),ref.value().get<std::string>()}];
        previousRevision = revision;
    }
    return cached;
}

static const ComponentJson* ComponentUIFindLoadout(const ComponentJson& doc,
                                                    const std::string& id) {
    if (!doc.contains("loadouts") || !doc["loadouts"].is_array()) return nullptr;
    for (const auto& item : doc["loadouts"])
        if (item.is_object() && item.value("id", std::string()) == id) return &item;
    return nullptr;
}
static const ComponentJson* ComponentUIFind(const ComponentJson& doc,
                                            const std::string& kind,
                                            const std::string& id) {
    if (!doc.contains("components") || !doc["components"].is_object()) return nullptr;
    auto collection = doc["components"].find(kind);
    if (collection == doc["components"].end() || !collection->is_array())
        return nullptr;
    for (const auto& item : *collection)
        if (item.is_object() && item.value("id", std::string()) == id) return &item;
    return nullptr;
}
// Build references are always direct. Only the three contextual Build
// payloads are needed for preview; no gear or database access.
static ComponentJson ComponentUIRevenantContext(const ComponentJson& doc,const ComponentJson& refs,
    const std::string& overrideKind={},const ComponentJson* overrideData=nullptr){
    ComponentJson raw=ComponentJson::object();
    if(!refs.is_object())return raw;
    for(const auto* kind:{"base_build","skills","legends"}){
        const ComponentJson* payload=nullptr;
        if(overrideData&&overrideKind==kind)payload=overrideData;
        else if(const auto* part=ComponentUIFind(doc,kind,refs.value(kind,std::string())))payload=&part->at("data");
        if(payload&&payload->is_object())for(auto field=payload->begin();field!=payload->end();++field)
            if(std::string(kind)!="skills"||!AlterEgo::Composable::SkillOwnershipField(field.key()))raw[field.key()]=field.value();
    }
    return raw;
}
static std::vector<std::array<uint32_t,3>> ComponentUIStanceOwnerSpecs(const std::string& kind,const std::string& id,bool forEditor=true){
    std::vector<std::array<uint32_t,3>> out;
    if(kind!="legends"||id.empty()||(forEditor&&g_ComponentEditorMode!="edit"&&g_ComponentEditorMode!="copy_for_loadout"))return out;
    const auto& doc=ComponentUISnapshot();
    if(!doc.contains("loadouts"))return out;
    for(const auto& owner:doc.at("loadouts")){
        if(forEditor&&g_ComponentEditorMode=="copy_for_loadout"&&owner.value("id",std::string())!=g_ComponentEditorPrivateLoadoutId)continue;
        const auto refs=owner.value("refs",ComponentJson::object());
        if(refs.value(kind,std::string())!=id)continue;
        const auto* base=ComponentUIFind(doc,"base_build",refs.value("base_build",std::string()));
        out.push_back(base?AlterEgo::SkillEdit::ContextSpecializations(base->at("data")):std::array<uint32_t,3>{});
    }
    return out;
}
static std::vector<AlterEgo::SkillEdit::EliteContext> ComponentUIEliteContexts(const std::string& kind,const std::string& id){
    std::vector<AlterEgo::SkillEdit::EliteContext> out;
    for(const auto& specs:ComponentUIStanceOwnerSpecs(kind,id))out.push_back(AlterEgo::GW2API::RevenantEliteContext(specs));
    return out;
}
// Compute the same exact owner plan using the cached UI graph. No SQL,
// network requests, or whole-Library copy during rendering.
static ComponentJson ComponentBaseStanceReviewPlan(std::string& error){
    using namespace AlterEgo;
    ComponentJson plan=ComponentJson::array();
    if(g_ComponentEditorKind!="base_build"||
       (g_ComponentEditorMode!="edit"&&g_ComponentEditorMode!="copy_for_loadout")||
       SkillEdit::ContextSpecializations(g_ComponentEditorBaseline)[2]==SkillEdit::ContextSpecializations(g_ComponentEditorDraft)[2])return plan;
    const auto& doc=ComponentUISnapshot();
    if(!doc.contains("loadouts"))return plan;
    for(const auto& owner:doc.at("loadouts")){
        const auto id=owner.value("id",std::string());
        if(g_ComponentEditorMode=="copy_for_loadout"&&id!=g_ComponentEditorPrivateLoadoutId)continue;
        const auto refs=owner.value("refs",ComponentJson::object());
        if(refs.value("base_build",std::string())!=g_ComponentEditorId)continue;
        const auto* part=ComponentUIFind(doc,"legends",refs.value("legends",std::string()));
        if(!part)continue;
        if(!NativeLibrary::AppendBaseStanceTransition(plan,id,part->at("id").get<std::string>(),
            g_ComponentEditorBaseline,g_ComponentEditorDraft,part->at("data"),GW2API::RevenantEliteContext,
            [](uint32_t code){return CanonicalCompanionIdentity(true,code);},error)){
            error="Loadout '"+owner.at("metadata").value("name",id)+"': "+error;
            return ComponentJson();
        }
    }
    return plan;
}
static void RenderComponentContextImpact(const ComponentJson& stancePlan,const std::string& stanceError){
    if(!AlterEgo::Composable::IsRevenantContextKind(g_ComponentEditorKind)||
       (g_ComponentEditorMode!="edit"&&g_ComponentEditorMode!="copy_for_loadout")||
       g_ComponentEditorDraft==g_ComponentEditorBaseline)return;
    const auto& doc=ComponentUISnapshot();
    if(!stanceError.empty())AlterEgo::UI::WrappedColoredText(AlterEgo::UI::WarningText,stanceError);
    if(!doc.contains("loadouts"))return;
    for(const auto& owner:doc.at("loadouts")){
        if(g_ComponentEditorMode=="copy_for_loadout"&&owner.value("id",std::string())!=g_ComponentEditorPrivateLoadoutId)continue;
        const auto refs=owner.value("refs",ComponentJson::object());
        if(refs.value(g_ComponentEditorKind,std::string())!=g_ComponentEditorId)continue;
        auto raw=ComponentUIRevenantContext(doc,refs,g_ComponentEditorKind,&g_ComponentEditorDraft);
        const auto id=owner.value("id",std::string()),name=owner.at("metadata").value("name",id);
        if(stancePlan.is_array())for(const auto& row:stancePlan){
            if(row.at("owner")!=id)continue;
            const auto old=AlterEgo::SkillEdit::StancePayload(raw);
            for(auto it=old.begin();it!=old.end();++it)raw.erase(it.key());
            for(auto it=row.at("after").begin();it!=row.at("after").end();++it)raw[it.key()]=it.value();
            AlterEgo::UI::WrappedColoredText(AlterEgo::UI::WarningText,name+
                ": Stances will be requalified; previous context retained. Unaffected owners keep their Stances.");
        }
        RenderRevenantContextWarnings(raw,name);
    }
}
static int ComponentUIUsage(const ComponentJson& doc, const std::string& kind,
                             const std::string& id) {
    (void)doc;
    const auto it=g_ComponentUsageIndex.find({kind,id});
    return it==g_ComponentUsageIndex.end()?0:it->second;
}
static const std::vector<std::string>& ComponentUIEffectiveLoadoutIds(const std::string& kind,const std::string& id) {
    static const std::vector<std::string> empty;
    const auto it=g_ComponentEffectiveLoadouts.find({kind,id});
    return it==g_ComponentEffectiveLoadouts.end()?empty:it->second;
}
static int ComponentUIEffectiveLoadoutCount(const std::string& kind,const std::string& id) {
    return static_cast<int>(ComponentUIEffectiveLoadoutIds(kind,id).size());
}
static std::string ComponentUIProfession(const std::string& kind,const ComponentJson& data,const std::string& id={}){
    if(AlterEgo::Composable::IsCompanionKind(kind))return AlterEgo::Composable::CompanionProfession(kind);
    if(kind=="base_build")return data.value("profession",std::string());
    if(kind!="skills")return {};
    const auto stored=AlterEgo::Composable::StoredSkillsProfession(data);
    if(!stored.empty())return stored;
    const auto it=g_ComponentSkillOwners.find(id);
    return it==g_ComponentSkillOwners.end()?std::string{}:it->second.profession;
}
static AlterEgo::SkillEdit::LegendQualification ComponentUILegendQualification(const ComponentJson& data){
    return AlterEgo::SkillEdit::QualifyLegends(
        AlterEgo::SkillEdit::JsonCompanionSlots(data.value("legend_codes",ComponentJson::array()),255),
        [](uint32_t id){return CanonicalCompanionIdentity(true,id);});
}
static std::shared_ptr<const AlterEgo::SpecializationInfo> ComponentUIElite(const std::string& kind,const ComponentJson& data){
    if(kind=="legends"){
        const auto qualified=ComponentUILegendQualification(data);
        if(!qualified.required||qualified.required->empty())return nullptr;
        for(const auto id:AlterEgo::GW2API::GetProfessionSpecIds("Revenant")){
            const auto spec=AlterEgo::GW2API::GetSpecInfo(id);
            if(spec&&spec->elite&&spec->profession=="Revenant"&&spec->name==*qualified.required)return spec;
        }
        return nullptr;
    }
    const auto profession=data.value("profession",std::string());
    const auto id=kind=="skills"?AlterEgo::Composable::StoredSkillsElite(data):
        kind=="base_build"?AlterEgo::GW2API::QualifiedEliteId(profession,AlterEgo::SkillEdit::ContextSpecializations(data)):std::nullopt;
    const auto spec=id&&*id?AlterEgo::GW2API::GetSpecInfo(*id):nullptr;
    return spec&&spec->elite&&spec->profession==profession?spec:nullptr;
}
static std::string ComponentUIProfessionName(const std::string& kind,const ComponentJson& item) {
    const auto name=item.value("name",item.value("id",std::string()));
    if(kind!="skills"&&kind!="base_build"&&!AlterEgo::Composable::IsCompanionKind(kind))return name;
    const auto profession=ComponentUIProfession(kind,item.at("data"),item.value("id",std::string()));
    const auto elite=ComponentUIElite(kind,item.at("data"));
    const auto stored=kind=="skills"?AlterEgo::Composable::StoredSkillsElite(item.at("data")):std::nullopt;
    const auto legends=kind=="legends"?ComponentUILegendQualification(item.at("data")):AlterEgo::SkillEdit::LegendQualification{};
    const auto qualifier=elite?elite->name:profession.empty()?std::string("Unknown profession"):
        kind=="skills"?profession+(stored?(*stored?" / Unverified":" / Core"):" / Unresolved"):
        kind=="legends"?legends.conflict?profession+" / Conflict":!legends.required?profession+" / Unresolved":
            legends.required->empty()?profession:*legends.required:profession;
    const auto prefix="["+qualifier+"]";
    const auto corePrefix="["+(profession.empty()?std::string("Base Build"):profession)+"]";
    if(name.rfind(prefix+" ",0)==0||name==prefix)return name;
    // A pending automatic name may retain its old core prefix until metadata
    // repair. Present one qualifier without changing the saved name.
    AlterEgo::Composable::NameOrigin origin=AlterEgo::Composable::NameOrigin::Unknown;
    AlterEgo::Composable::DecodeNameOrigin(item,origin);
    if(kind=="base_build"&&AlterEgo::Composable::IsAutomaticName(origin)&&name.rfind(corePrefix+" ",0)==0)
        return prefix+name.substr(corePrefix.size());
    return prefix+" "+name;
}
// Native selectable owns keyboard, click and context-menu behavior. The
// profession artwork and name use the existing shared entry renderer.
static bool ComponentUISelectable(const std::string& kind,const ComponentJson& item,
    const std::string& trailing,const std::string& stableId,bool selected,bool defaultFocus=false){
    const auto profession=ComponentUIProfession(kind,item.at("data"),item.value("id",std::string()));
    return SelectProfessionIdentityEntry(stableId.c_str(),selected,profession,ComponentUIProfessionName(kind,item),
        IdentityEliteIcon(ComponentUIElite(kind,item.at("data"))),ImGuiSelectableFlags_None,trailing,defaultFocus);
}
static void RenderComponentProfessionLabel(const std::string& profession,const std::shared_ptr<const AlterEgo::SpecializationInfo>& elite={}){
    if(profession.empty()){ImGui::TextDisabled("Profession unknown");return;}
    const auto icon=elite?2000000u+elite->id:GetProfessionIconId(profession);
    auto* texture=icon?AlterEgo::IconManager::GetIcon(icon):nullptr;
    if(texture&&texture->Resource){const float size=ImGui::GetTextLineHeight();ImGui::Image(texture->Resource,ImVec2(size,size));ImGui::SameLine();}
    RenderProfessionCharacterName(elite?elite->name:profession,profession);
}
template<class Choose> static void RenderComponentProfessionChoice(const std::string& profession,Choose choose,bool ordinarySkills=false){
    ImGui::TextUnformatted("Profession");
    const float width=std::min(210.f,ImGui::GetContentRegionAvail().x);
    if(BeginProfessionIdentityCombo("##component_profession",profession.empty()?"Choose profession...":profession,profession,0,width)){
        for(const auto& candidate:AlterEgo::ProfessionMetadata::Names()){
            if(ordinarySkills&&candidate=="Revenant")continue;
            ImGui::PushID(candidate.c_str());
            if(SelectProfessionIdentityEntry("##profession",profession==candidate,candidate,candidate,0,ImGuiSelectableFlags_None,{},true))choose(candidate);
            NameOptionContext(candidate);
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
}
static bool ComponentBaseDraftReady(const ComponentJson& data){
    const auto profession=data.value("profession",std::string());
    const auto baseline=g_ComponentEditorBaseline.value("profession",std::string());
    if(!baseline.empty())return profession==baseline;
    const auto names=AlterEgo::ProfessionMetadata::Names();
    return std::find(names.begin(),names.end(),profession)!=names.end();
}
static bool ComponentSkillsDraftReady(const ComponentJson& data){
    const auto profession=AlterEgo::Composable::StoredSkillsProfession(data);
    const auto owner=g_ComponentSkillOwners.find(g_ComponentEditorId);
    if(g_ComponentEditorMode=="edit"&&owner!=g_ComponentSkillOwners.end()&&
       (owner->second.conflict||owner->second.incomplete||
        (!owner->second.profession.empty()&&owner->second.profession!=profession)))return false;
    const auto elite=AlterEgo::Composable::StoredSkillsElite(data);
    return !profession.empty()&&profession!="Revenant"&&elite&&(*elite==0||ComponentUIElite("skills",data))&&
        !AlterEgo::Composable::InferSkillsProfession(data,AlterEgo::GW2API::CachedSkillProfessions,profession).conflict;
}
static std::string ComponentUIShortDescription(const std::string& kind,
                                                const ComponentJson& data) {
    if (!data.is_object()) return "Invalid data";
    if (kind == "relic")
        return data.value("relic_name", std::string("Relic")) +
               (data.contains("relic_id") ? " (#" + data["relic_id"].dump() + ")" : "");
    if (kind == "base_build") {
        const std::string profession = data.value("profession", std::string());
        return profession.empty() ? "Specializations and traits" : profession;
    }
    if (kind == "skills") return "Heal, utility and elite skills";
    if (AlterEgo::Composable::IsCompanionKind(kind)) return "Terrestrial and aquatic selections";
    if(kind=="infusions"){
        const auto mode=AlterEgo::Composable::InfusionPayloadMode(data);
        return mode==AlterEgo::InfusionMode::Conflict?"Mixed legacy requirements":
            mode==AlterEgo::InfusionMode::Totals?"Aggregate AR / stat targets":"Per-slot infusion requirements";
    }
    if (kind == "runes") {
        auto summary = AlterEgo::Composable::Semantics::Runes(data);
        if (summary.known) {
            int count = 0;
            for (const auto& entry : summary.counts) count += entry.second;
            return std::to_string(count) + " recorded runes";
        }
        return data.contains("rune_name") ? data.value("rune_name", std::string("Rune"))
                                           : "Rune requirements unknown";
    }
    if (kind == "sigils") {
        auto summary = AlterEgo::Composable::Semantics::Sigils(data);
        if (summary.known) {
            int count = 0;
            for (const auto& entry : summary.counts) count += entry.second;
            return std::to_string(count) + " sigils in weapon sets";
        }
        return "No recorded sigils";
    }
    if (data.contains("gear") && data["gear"].is_object())
        return std::to_string(data["gear"].size()) + " equipment slots";
    return "No saved fields";
}
// Human-readable inventory before the advanced JSON representation. This
// remains deliberately lossless: it reads the same component payload, without
// interpreting missing item names as empty slots.
static bool ComponentStoredNameActions(const ComponentJson& item,bool configuration=false);
static bool ComponentInfusionProjection(const ComponentJson& data,AlterEgo::SavedBuild& b);
static void DemandComponentItemMetadata(const std::string& kind,const ComponentJson& data){
    const auto ids=AlterEgo::Composable::Presentation::ComponentItemIds(kind,data);
    if(!ids.empty())AlterEgo::GW2API::FetchItemDetailsAsync(ids);
    const auto stats=AlterEgo::Composable::Presentation::ComponentStatIds(kind,data);
    if(!stats.empty())AlterEgo::GW2API::FetchItemStatDetailsAsync(stats);
}
static AlterEgo::SavedBuild ComponentGearDisplay(const std::string& kind,const ComponentJson& data,const std::string& profession={}){
    AlterEgo::SavedBuild build;build.profession=profession;
    if(kind=="relic"){
        build.relic_id=AlterEgo::TooltipCore::FieldId(data,"relic_id");
        if(data.contains("relic_name")&&data.at("relic_name").is_string())build.relic_name=data.at("relic_name").get<std::string>();
        if(build.relic_name.empty()&&build.relic_id){const auto info=AlterEgo::GW2API::GetItemInfo(build.relic_id);if(info)build.relic_name=info->name;}
    }
    if(data.contains("gear")&&data.at("gear").is_object())
        for(auto it=data.at("gear").begin();it!=data.at("gear").end();++it){
            if(!it.value().is_object())continue;
            auto& slot=build.gear[it.key()];slot.slot=it.key();
            const auto& item=it.value();
            using namespace AlterEgo::GearEdit;
            const bool armor=AlterEgo::Composable::SlotKind(it.key())=="armor"||it.key()=="HelmAquatic";
            if(ComponentOwnsField(kind,it.key(),CopyField::Stats)){
                slot.item_id=AlterEgo::TooltipCore::FieldId(item,"item_id");
                if(item.contains("weapon_type")&&item.at("weapon_type").is_string())slot.weapon_type=item.at("weapon_type").get<std::string>();
                ReadComponentField(item,CopyField::Stats,armor,slot,false);
            }
            if(ComponentOwnsField(kind,it.key(),CopyField::Upgrade))ReadComponentField(item,CopyField::Upgrade,armor,slot,false);
            if(ComponentOwnsField(kind,it.key(),CopyField::Infusions))ReadComponentField(item,CopyField::Infusions,armor,slot,false);
            auto name=[](uint32_t id,std::string& value){if(value.empty()&&id){const auto info=AlterEgo::GW2API::GetItemInfo(id);if(info)value=info->name;}};
            name(slot.rune_id,slot.rune);name(slot.sigil_id,slot.sigil);name(slot.sigil2_id,slot.sigil2);
            if(slot.stat_name.empty()&&slot.stat_id){const auto info=AlterEgo::GW2API::GetItemStatInfo(slot.stat_id);if(info)slot.stat_name=info->name;}
        }
    return build;
}
static bool RenderNativeGearFieldCard(const std::string& label,uint32_t icon,bool selected,bool interactive=true,bool reserveIcon=false);
static void RenderComponentSigilPositions(const std::string& slot,const ComponentJson* part,
    const AlterEgo::BuildGearSlot* item,bool ownsWeapon,const std::string& profession,
    const std::function<void(int)>& choose,bool selected){
    using namespace AlterEgo;
    if(part&&!part->is_object()){ImGui::TextDisabled("Unrecognized recorded positions; retained.");return;}
    const auto has=[&](const char* id,const char* name){return part&&(part->contains(id)||part->contains(name));};
    const auto type=ownsWeapon&&item?item->weapon_type:std::string{};
    const bool known=EquipmentChoice::KnownPhysicalWeaponType(type)&&EquipmentChoice::WeaponEnvironmentAllowed(slot,type);
    const auto layout=GearEdit::PlanSigilPositions(slot,known,known&&IsWeaponTwoHanded(profession,type),
        has("sigil_id","sigil"),has("sigil2_id","sigil2"));
    for(int i=0;i<layout.displayed;++i){
        ImGui::PushID(i);
        const char* idField=i?"sigil2_id":"sigil_id";
        const char* nameField=i?"sigil2":"sigil";
        const bool recorded=has(idField,nameField);
        const bool valid=!part||
            ((!part->contains(idField)||(part->at(idField).is_number_integer()&&part->at(idField)>=0&&part->at(idField)<=UINT32_MAX))&&
             (!part->contains(nameField)||part->at(nameField).is_string()));
        const uint32_t id=valid&&part?TooltipCore::FieldId(*part,idField):0;
        const std::string stored=valid&&part?part->value(nameField,std::string{}):std::string{};
        const auto info=id?GW2API::GetItemInfo(id):nullptr;
        const auto name=info&&!info->name.empty()?info->name:stored;
        const bool possible=i<layout.possible;
        std::string label="Sigil "+std::to_string(i+1);
        if(!possible)label+=" (outside capacity)";
        else if(!layout.verified)label+=" (possible)";
        label+=": "+(!valid?std::string("Unresolved stored position"):!name.empty()?name:id?std::string("Item metadata pending"):recorded?std::string("No item recorded"):std::string("Not recorded"));
        const bool editable=possible&&valid&&bool(choose);
        if(RenderNativeGearFieldCard(label,id,selected,editable,true)&&editable)choose(i);
        if(ImGui::IsItemHovered()){
            if(info)RenderInstalledUpgradeTooltip(*info);
            else UI::Hint(!possible?"Recorded outside the physical bound; retained.":!layout.verified?
                "Possible position; equipped weapon capacity is not verified.":label.c_str());
        }
        UI::EntityContext("##sigil_position_actions",[&]{
            const auto entity=ItemMenuEntity(i?"Sigil 2":"Sigil 1",id,stored);
            if(entity.Visible())RenderGearEntityMenu(entity,{}, {},{}, {},editable);
            if(editable&&UI::MenuAction("Edit Position",UI::MenuIcon::Edit))choose(i);
        });
        ImGui::PopID();
    }
}
static void RenderComponentGearCards(const std::string& kind,const ComponentJson& data,const std::string& profession,
        const std::function<void(const std::string&)>& choose={},const std::function<void(const std::string&)>& context={},
        const std::string& selected={},const std::function<void(const std::string&,int)>& chooseSigil={}){
    auto build=ComponentGearDisplay(kind,data,profession);
    AlterEgo::UI::EquipmentLayout("##component_cards",true,[&](const char* raw){
        std::string slot=raw;
        if(kind=="infusions"&&slot=="Amulet"){ImGui::TextDisabled("No infusion slot");return;}
        const auto gear=data.find("gear");
        if(gear!=data.end()&&gear->is_object()&&!gear->contains(slot)){
            if(slot=="WeaponAquaticA"&&gear->contains("AquaticA"))slot="AquaticA";
            if(slot=="WeaponAquaticB"&&gear->contains("AquaticB"))slot="AquaticB";
        }
        const bool recorded=gear!=data.end()&&gear->is_object()&&gear->contains(slot);
        ComponentGearCardActions actions;
        actions.recorded=recorded;actions.selected=slot==selected;
        actions.upgradeOnly=kind=="runes"||kind=="sigils"||kind=="infusions";
        const auto found=build.gear.find(slot);
        if(found!=build.gear.end()){
            const auto& item=found->second;
            if(kind=="runes")actions.icon=item.rune_id;
            else if(kind=="infusions"&&!item.infusion_ids.empty())actions.icon=item.infusion_ids.front();
            else actions.icon=item.item_id;
        }
        const bool blocked=AlterEgo::GearEdit::ComponentPhysicalSlotBlocked(kind,[&]{return GearSlotBlocked(build,slot);});
        if(choose&&!blocked)actions.choose=[&]{choose(slot);};
        if(context)actions.context=[&]{context(slot);};
        else if(recorded)actions.context=[&]{ComponentStoredNameActions(data.at("gear").at(slot));};
        if(actions.upgradeOnly)actions.label=GearSlotDisplayName(slot);
        if(found!=build.gear.end()){
            const auto& item=found->second;
            if(item.item_id&&!item.stat_id&&item.stat_name.empty()&&item.weapon_type.empty()){
                const auto info=AlterEgo::GW2API::GetItemInfo(item.item_id);
                if(info&&!info->name.empty())actions.lines.push_back(info->name);
                else if(recorded&&gear->at(slot).is_object()&&gear->at(slot).contains("item_name")&&gear->at(slot).at("item_name").is_string())
                    actions.lines.push_back(gear->at(slot).at("item_name").get<std::string>());
                else actions.lines.push_back("Item metadata pending");
            }
            if(kind=="infusions")for(size_t i=0;i<AlterEgo::GearEdit::InfusionPositionCount(item);++i)
                actions.lines.push_back(InfusionPositionLabel(AlterEgo::GearEdit::InfusionPositionAt(item,i)));
        }
        if(recorded&&!gear->at(slot).is_object())actions.label=std::string(GearSlotDisplayName(slot))+" (unresolved)";
        if(kind=="relic"){
            actions.icon=build.relic_id;
            if(!context&&(build.relic_id||!build.relic_name.empty()))actions.context=[&]{RenderSavedGearEntityMenu(nullptr,true,build.relic_id,build.relic_name);};
        }
        const bool sigilPositions=kind=="sigils"||(kind=="aquatic"&&AlterEgo::EquipmentChoice::IsAquaticWeaponSlot(slot));
        actions.separateSigils=sigilPositions;
        if(kind=="sigils"){
            ImGui::PushID(slot.c_str());
            ImGui::TextColored(AlterEgo::UI::SectionGold,"%s",actions.label.c_str());
            if(actions.context)AlterEgo::UI::EntityContext("##component_slot_context",actions.context);
            ImGui::PopID();
        }else RenderBuildGearSlot(build,slot.c_str(),false,&actions);
        if(sigilPositions){
            ImGui::PushID(slot.c_str());
            std::function<void(int)> onChoose;
            if(chooseSigil&&!blocked)onChoose=[&](int i){chooseSigil(slot,i);};
            else if(choose&&!blocked)onChoose=[&](int){choose(slot);};
            RenderComponentSigilPositions(slot,recorded?&gear->at(slot):nullptr,
                found!=build.gear.end()?&found->second:nullptr,kind=="aquatic",profession,onChoose,actions.selected);
            ImGui::PopID();
        }
    },[](const char* title,int){RenderSectionHeader(title,AlterEgo::UI::SectionGold);},AlterEgo::EquipmentChoice::ComponentSections(kind),[&]{
        // Weapons are normally profession-neutral standalone components.
        // Only an explicit caller context permits the derived preview.
        if(kind=="weapons"&&!profession.empty())RenderWeaponSkillSection(profession,SavedWeaponTypes(build));
    });
}

static void RenderComponentInventory(const std::string& kind, const ComponentJson& data,const std::string& id) {
    if (!data.is_object()) return;
    DemandComponentItemMetadata(kind,data);
    if(kind=="infusions"){
        AlterEgo::SavedBuild projection;
        if(ComponentInfusionProjection(data,projection)){
            const auto mode=AlterEgo::GetInfusionMode(projection);
            if(mode==AlterEgo::InfusionMode::Conflict)ImGui::TextWrapped("Mixed legacy requirements: resolve in Edit before comparing.");
            else if(mode==AlterEgo::InfusionMode::Totals)RenderInfusionTotals(GetSavedInfusionSummary(projection));
            else RenderSlotInfusionSummaries(projection);
        }else ImGui::TextDisabled("Unsupported infusion data; exact fields preserved.");
    }
    if(kind=="runes"||kind=="sigils"){
        const auto summary=kind=="runes"?AlterEgo::Composable::Semantics::Runes(data):AlterEgo::Composable::Semantics::Sigils(data);
        ImGui::TextDisabled("%s",summary.known?"Functional totals (slot independent where applicable)":"Totals cannot be verified from saved fields");
        for(const auto& entry:summary.counts)ImGui::BulletText("%d x %s",entry.second,entry.first.c_str());
    }
    if(kind=="relic")RenderComponentGearCards(kind,data,{});
    if(kind=="base_build"){
        const auto lines=AlterEgo::SkillEdit::JsonSpecializationLines<AlterEgo::SpecLine>(data);
        AlterEgo::GW2API::FetchSpecDetailsAsync({lines[0].spec_id,lines[1].spec_id,lines[2].spec_id});
        RenderSpecializationGrid(lines.data(),data.value("profession",std::string()),false,[](int,uint32_t){},[](int,int,int){});
    }
    if(AlterEgo::Composable::IsCompanionKind(kind)){
        const bool legend=kind=="legends";
        const auto field=data.find(AlterEgo::Composable::CompanionField(kind));
        const auto payload=field==data.end()?nlohmann::json():*field;
        auto slots=AlterEgo::SkillEdit::JsonCompanionSlots(payload,legend?255u:UINT32_MAX);
        RenderSectionHeader(legend?AlterEgo::Composable::kStancesLabel:"Pets",AlterEgo::UI::SectionGold);
        std::vector<std::optional<uint32_t>> ownerThirds;
        if(legend)for(const auto& specs:ComponentUIStanceOwnerSpecs(kind,id,false))ownerThirds.push_back(QualifiedStanceOwnerThird(specs,slots));
        const auto third=CommonStanceOwnerThird(ownerThirds);
        RenderProfessionPairSection(legend,slots,false,{},[&](size_t env,size_t position){
            RenderSavedStancePosition(data,env,position,ICON_SIZE,third);
        },false,!legend||AlterEgo::SkillEdit::SavedStanceEnvironmentVisible(data,slots,1));
        if(legend&&data.contains("rev_active_palettes"))ImGui::TextDisabled("Original Revenant palette evidence retained");
        if(legend&&data.contains("inactive_rev_skills")&&!AlterEgo::SkillEdit::ReadInactivePalettes(data))
            ImGui::TextDisabled("Unrecognized inactive utility order; retained");
    }
    if (kind == "skills") {
        namespace SE=AlterEgo::SkillEdit;
        const auto evidence=SE::ReadPaletteEvidence(data);
        for (const auto* bar : {"skills", "aquatic_skills"}) {
            const bool aquatic=std::string(bar)=="aquatic_skills";
            const bool malformed=data.contains(bar)&&!data[bar].is_object();
            const auto slots=SE::JsonPaletteDisplayBar(
                malformed?ComponentJson::object():data.value(bar,ComponentJson::object()),evidence,aquatic);
            // An absent/empty aquatic selection may be omitted in a read-only
            // view; unresolved wire or malformed stored evidence remains visible.
            if(aquatic&&!malformed&&!SE::HasSkillSelection(slots))continue;
            ImGui::PushID(bar);
            RenderSkillSectionHeader(aquatic);
            if(malformed)ImGui::TextDisabled("Unrecognized skill data");
            else RenderSkillBarPreview(slots,ICON_SIZE,aquatic);
            ImGui::PopID();
        }
        if(data.contains("rev_active_palettes"))ImGui::TextDisabled("Original Revenant palette evidence retained");
        if(const auto inactive=SE::ReadInactivePalettes(data))
            RenderInactiveRevenantOrder(*inactive,SE::ReadInactiveLegendContext(data),ICON_SIZE);
        else if(data.contains("inactive_rev_skills"))ImGui::TextDisabled("Unrecognized inactive utility order; retained");
    }
    if(AlterEgo::EquipmentChoice::ComponentSections(kind)&&kind!="relic"&&
       (kind!="infusions"||AlterEgo::Composable::InfusionPayloadMode(data)!=AlterEgo::InfusionMode::Totals)){
        RenderComponentGearCards(kind,data,ComponentUIProfession(kind,data));
        if(data.contains("gear")&&!data.at("gear").is_object())ImGui::TextDisabled("Unsupported recorded gear; retained.");
    }
}


// Slot picker state is scoped to the active component draft and reset whenever
// an editor opens. It never lives in canonical v3 component data.
static std::string g_ComponentGearSelectedSlot;
static std::string g_ComponentGearRemovalPending;
static bool g_ComponentGearOpenRequested=false,g_ComponentSlotOpen=false;
static AlterEgo::GearEdit::ComponentSlotDraft g_ComponentSlotDraft;
static std::string g_ComponentGearPickerField,g_ComponentGearPickerSearch;
static uint32_t g_ComponentGearPickerExactInfusion=0,g_ComponentExactItemCandidate=0;
// The frame retains only transient rendering callbacks; the active field and
// search belong to the child draft, never to the parent Loadout or storage.
struct ComponentGearPickerFrame {
    std::string& active;
    std::string& query;
    std::function<void()> draw;
    bool Select(const std::string& key,bool clicked){
        if(active.empty()||clicked){active=key;query.clear();}
        return active==key;
    }
};

static void ComponentNativeNumber(ComponentJson& data, const char* key,
                                  const char* label, int maximum = INT_MAX) {
    int number = 0;
    auto it = data.find(key);
    if (it != data.end() && it->is_number_integer())
        number = static_cast<int>(std::min<int64_t>(
            std::max<int64_t>(0, it->get<int64_t>()), maximum));
    ImGui::SetNextItemWidth(150.0f);
    if (ImGui::InputInt(label, &number))
        data[key] = std::max(0, std::min(number, maximum));
}

static void ComponentNativeText(ComponentJson& data, const char* key,
                                const char* label) {
    const auto it = data.find(key);
    std::string current = it != data.end() && it->is_string()
        ? it->get<std::string>() : std::string();
    ImGui::SetNextItemWidth(ImMax(160.0f, ImGui::GetContentRegionAvail().x * 0.75f));
    if (AlterEgo::UI::InputText(label, current)) data[key] = current;
}

static std::string ComponentNativeProfession(const std::string& kind,
                                              const std::string& id,
                                              const ComponentJson& data) {
    if (kind == "base_build") return data.value("profession", std::string());
    if(AlterEgo::Composable::IsCompanionKind(kind))return AlterEgo::Composable::CompanionProfession(kind);
    if(kind!="skills")return {};
    const auto stored=AlterEgo::Composable::StoredSkillsProfession(data);
    if(!stored.empty())return stored;
    const auto& doc=ComponentUISnapshot();
    if(g_ComponentEditorMode=="copy_for_loadout"){
        const auto* owner=ComponentUIFindLoadout(doc,g_ComponentEditorPrivateLoadoutId);
        if(owner){
            const auto* base=ComponentUIFind(doc,"base_build",owner->at("refs").value("base_build",std::string()));
            if(base)return base->at("data").value("profession",std::string());
        }
    }
    return ComponentUIProfession(kind,data,id);
}

// Explicit specialization ownership for standalone Skills. Reuse the
// existing cached profession catalog, metadata demand and qualification icon.
static void RenderComponentSkillSpecialization(ComponentJson& data,const std::string& profession){
    using namespace AlterEgo;
    const auto selected=Composable::StoredSkillsElite(data);
    const auto fixed=Composable::StoredSkillsElite(g_ComponentEditorBaseline);
    if(profession.empty())return;
    const auto ids=GW2API::GetProfessionSpecIds(profession);
    GW2API::FetchProfessionInfoAsync(profession);
    if(!ids.empty())GW2API::FetchSpecDetailsAsync(ids);
    if(fixed){
        RenderComponentProfessionLabel(profession,ComponentUIElite("skills",data));
        if(*fixed&&!ComponentUIElite("skills",data))ImGui::TextDisabled("Specialization metadata unavailable");
        else if(!*fixed)ImGui::TextDisabled("Core specialization");
        return;
    }
    const auto spec=ComponentUIElite("skills",data);
    const std::string label=selected?(*selected?(spec?spec->name:"Unverified specialization"):"Core "+profession):"Choose specialization...";
    ImGui::TextUnformatted("Specialization");
    const float width=std::min(210.f,ImGui::GetContentRegionAvail().x);
    if(BeginProfessionIdentityCombo("##component_skills_elite",label,profession,IdentityEliteIcon(spec),width)){
        UI::MenuSectionHeading("CORE");
        if(SelectProfessionIdentityEntry("##core",selected&&!*selected,profession,"Core "+profession,0,ImGuiSelectableFlags_None,{},true))data["skills_elite_id"]=0;
        ImGui::Separator();UI::MenuSectionHeading("ELITE SPECIALIZATIONS");
        for(const auto id:ids){
            const auto info=GW2API::GetSpecInfo(id);
            if(!info||!info->elite||info->profession!=profession||info->name.empty())continue;
            ImGui::PushID(static_cast<int>(id));
            if(SelectProfessionIdentityEntry("##elite",selected&&*selected==id,profession,info->name,
                IdentityEliteIcon(info),ImGuiSelectableFlags_None,{},true))data["skills_elite_id"]=id;
            NameOptionContext(info->name);
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
}
static void ComponentNativeSkillBar(ComponentJson& data, const char* key,
                                    const std::string& profession,
                                    const std::vector<uint32_t>& specs,
                                    bool allowAnySpec,bool sectionHeader=true) {
    namespace SE=AlterEgo::SkillEdit;
    const bool aquatic=std::string(key)=="aquatic_skills";
    ImGui::PushID(key);
    if(sectionHeader)RenderSkillSectionHeader(aquatic);
    const auto evidence=SE::ReadPaletteEvidence(data);
    const bool missing=!data.contains(key);
    if(!missing&&!data[key].is_object()){
        ImGui::TextDisabled("Unsupported skill format; existing value preserved.");
    }else{
        const auto slots=SE::JsonPaletteDisplayBar(data.value(key,ComponentJson::object()),evidence,aquatic);
        RenderSkillEditorBar(slots,ICON_SIZE,profession,specs,allowAnySpec,aquatic,true,[&](int slot,uint32_t next){
            SE::SetJsonSlotWithPaletteEvidence(data,aquatic,slot,next);
        });
    }
    ImGui::PopID();
}

static void ComponentNativeSpecializations(ComponentJson& data,const std::string& profession){
    namespace SE=AlterEgo::SkillEdit;
    const auto lines=SE::JsonSpecializationLines<AlterEgo::SpecLine>(data);
    AlterEgo::GW2API::FetchSpecDetailsAsync({lines[0].spec_id,lines[1].spec_id,lines[2].spec_id});
    if(!profession.empty())AlterEgo::GW2API::FetchProfessionInfoAsync(profession);
    if(data.contains("specializations")&&!data.at("specializations").is_array()){
        ImGui::TextDisabled("Unsupported specialization data; preserved.");return;
    }
    RenderSpecializationGrid(lines.data(),profession,true,[&](int slot,uint32_t next){
        SE::SetJsonSpecialization(data,slot,next,[](uint32_t id){
            const auto info=AlterEgo::GW2API::GetSpecInfo(id);return info&&info->elite;
        });
    },[&](int slot,int tier,int value){SE::SetJsonTrait(data,slot,tier,value);});
}

static void ComponentNativeProfessionPair(ComponentJson& data,const char* key,
                                           const char* label,bool legend,bool eligible,
                                           const std::vector<AlterEgo::SkillEdit::EliteContext>& contexts,
                                           const StancePositionRenderer& configuration={}) {
    if(!eligible&&!data.contains(key))return;
    if(!ImGui::TreeNodeEx(key,ImGuiTreeNodeFlags_DefaultOpen,"%s",label))return;
    if(data.contains(key)&&!data[key].is_array()){
        ImGui::TextDisabled("Unrecognized array format; preserved.");ImGui::TreePop();return;
    }
    ComponentJson values=data.contains(key)?data[key]:ComponentJson::array();
    auto set=[&](size_t i,uint32_t value){
        AlterEgo::SkillEdit::SetCompanionPayloadSlot(values,i,value);data[key]=values;
    };
    if(eligible){
        auto slots=AlterEgo::SkillEdit::JsonCompanionSlots(values,legend?255u:UINT32_MAX);
        if(const auto changed=RenderProfessionPairSection(legend,slots,true,contexts,configuration))
            for(size_t i=0;i<slots.values.size();++i)if(changed&(1u<<i))set(i,slots.values[i]);
    }else ImGui::TextDisabled("Not applicable to this profession; exact fields preserved.");
    if(ImGui::TreeNode("##advanced_ids","Advanced recovery")){
        for(size_t i=0;i<4;++i){
            ImGui::PushID(static_cast<int>(i));
            ComponentJson original=i<values.size()?values[i]:ComponentJson(0);
            ComponentJson one={{"value",original}};
            ComponentNativeNumber(one,"value",("Entry "+std::to_string(i+1)).c_str(),legend?255:INT_MAX);
            if(one["value"]!=original){
                const auto next=AlterEgo::SkillEdit::JsonDisplaySlot(one["value"],legend?255u:UINT32_MAX).id;
                const auto slots=AlterEgo::SkillEdit::JsonCompanionSlots(values,legend?255u:UINT32_MAX);
                if(!legend||AlterEgo::SkillEdit::LegendSlotChoiceAllowed(slots,i,next,contexts,
                    [](uint32_t id){return CanonicalCompanionIdentity(true,id);})){
                    while(values.size()<=i)values.push_back(0);values[i]=one["value"];data[key]=values;
                }else if(APIDefs)APIDefs->GUI_SendAlert("Stance is incompatible or its eligibility is unverified.");
            }
            ImGui::PopID();
        }
        ImGui::TreePop();
    }
    ImGui::TreePop();
}

// Physical gear stays per slot. Upgrade-only components own only their
// upgrades; base equipment components own item IDs, stats and weapon types.
static const char* kNativeGearSlots[] = {
    "Helm","Shoulders","Coat","Gloves","Leggings","Boots",
    "WeaponA1","WeaponA2","WeaponB1","WeaponB2",
    "Backpack","Accessory1","Accessory2","Amulet","Ring1","Ring2","Relic",
    "HelmAquatic","WeaponAquaticA","WeaponAquaticB"
};

static bool ComponentNativeSlotAllowed(const std::string& kind,
                                       const std::string& slot) {
    if (kind == "runes") return AlterEgo::Composable::SlotKind(slot) == "armor";
    if (kind == "sigils") return AlterEgo::Composable::SlotKind(slot) == "weapons";
    if (kind == "infusions") return AlterEgo::GearEdit::ComponentOwnsField(kind,slot,GearCopyField::Infusions);
    return AlterEgo::Composable::SlotKind(slot) == kind;
}

static AlterEgo::GearEdit::SocketCapacity ComponentInfusionCapacity(const ComponentJson& part,const std::string& kind,const std::string& slot,const std::string& profession){
    // Only Aquatic owns exact item/weapon evidence as well as infusions.
    if(kind!="aquatic")return ResolveGearInfusionCapacity(slot,profession,{},0);
    const auto exact=part.find("item_id");
    const uint32_t id=exact!=part.end()&&exact->is_number_integer()&&*exact>0&&*exact<=UINT32_MAX?exact->get<uint32_t>():0;
    const auto type=part.find("weapon_type");
    return ResolveGearInfusionCapacity(slot,profession,type!=part.end()&&type->is_string()?type->get<std::string>():std::string{},id);
}
static std::vector<std::string> ComponentInfusionGroupTargets(const ComponentJson& data,const std::string& kind,
    const std::string& source,const std::string& profession,const GearClipboard& clip,const std::string& group){
    using namespace AlterEgo::GearEdit;
    std::vector<std::string> slots;
    const auto gear=data.find("gear");
    if(!clip.valid||clip.field!=CopyField::Infusions||gear==data.end()||!gear->is_object())return slots;
    for(auto it=gear->begin();it!=gear->end();++it){
        const auto& slot=it.key();
        if(slot==source||!GearGroupIncludes(group,slot)||!ComponentOwnsField(kind,slot,CopyField::Infusions))continue;
        AlterEgo::BuildGearSlot value;
        if(ReadComponentField(it.value(),CopyField::Infusions,false,value,false)&&
            InfusionGroupTargetCount(value,clip.data,ComponentInfusionCapacity(it.value(),kind,slot,profession))>0)slots.push_back(slot);
    }
    return slots;
}
static void CopyComponentInfusionGroup(ComponentJson& data,const std::string& kind,const std::string& source,
    const std::string& profession,const GearClipboard& clip,const std::string& group){
    const auto slots=ComponentInfusionGroupTargets(data,kind,source,profession,clip,group);
    AlterEgo::GearEdit::EditComponentSlots(data,slots,[&](const auto& slot,auto& part){
        return AlterEgo::GearEdit::ApplyComponentInfusionGroupSlot(part,kind,slot,clip.data,
            ComponentInfusionCapacity(part,kind,slot,profession));
    });
}
static void ComponentNativeInfusionSlots(ComponentJson& part,ComponentJson& data,const std::string& kind,const std::string& slot,const std::string& profession,ComponentGearPickerFrame* panel=nullptr) {
    using namespace AlterEgo;
    using namespace AlterEgo::GearEdit;
    if(!ComponentOwnsField(kind,slot,CopyField::Infusions))return;
    BuildGearSlot value;
    if(!ReadComponentField(part,CopyField::Infusions,false,value,false)){
        ImGui::TextDisabled("Unsupported infusion fields; preserved.");return;
    }
    bool changed=false;
    const auto socketCapacity=ComponentInfusionCapacity(part,kind,slot,profession);
    static std::string query;
    static uint32_t input=0;
    for(size_t i=0;i<InfusionPositionCount(value);++i){
        ImGui::PushID(static_cast<int>(i));
        const auto req=InfusionPositionAt(value,i);
        const auto label="Slot "+std::to_string(i+1)+": "+InfusionPositionLabel(req);
        const auto key="infusion:"+std::to_string(i);
        const bool clicked=RenderInfusionPositionSelect(label,panel&&panel->active==key);
        if(panel){
            const bool newSelection=panel->active.empty()||clicked;
            if(panel->Select(key,clicked)){
                if(newSelection)g_ComponentGearPickerExactInfusion=req.exactId;
                panel->draw=[&part,panel,i,req]{
                    RenderGearPickerSearch(panel->query);
                    RenderInfusionPositionPicker(req,g_ComponentGearPickerExactInfusion,panel->query.c_str(),0,
                        [&part,i](const auto& next){
                            BuildGearSlot current;
                            if(ReadComponentField(part,CopyField::Infusions,false,current,false)&&SetInfusionPosition(current,i,next))
                                WriteComponentField(part,CopyField::Infusions,false,current);
                        });
                };
            }
        }else if(clicked){
            input=req.exactId;query.clear();ImGui::OpenPopup("##component_infusion_picker");
        }
        bool remove=false;
        if(ImGui::BeginPopupContextItem("##component_infusion_context")){
            remove=RenderInfusionPositionMenu(value,i,slot,socketCapacity,[&]{changed=true;},
                [&](const auto& snapshot,const auto& group){
                    return !ComponentInfusionGroupTargets(data,kind,slot,profession,snapshot,group).empty();
                },[&](const auto& snapshot,const auto& group){
                    CopyComponentInfusionGroup(data,kind,slot,profession,snapshot,group);
                });
            ImGui::EndPopup();
        }
        remove=RenderInfusionRemoveButton()||remove;
        ImGui::SetNextWindowSize(ImVec2(340,0),ImGuiCond_Appearing);
        if(!panel&&ImGui::BeginPopup("##component_infusion_picker")){
            RenderGearPickerSearch(query);
            RenderInfusionPositionPicker(InfusionPositionAt(value,i),input,query.c_str(),180,
                [&](const auto& next){changed=SetInfusionPosition(value,i,next)||changed;});
            ImGui::EndPopup();
        }
        if(remove){
            changed=RemoveInfusion(value,i)||changed;
            if(panel){panel->active.clear();panel->draw={};}
            ImGui::PopID();break;
        }
        ImGui::PopID();
    }
    const int capacity=socketCapacity.limit;
    if(capacity>0&&!socketCapacity.verified)ImGui::TextDisabled("Socket capacity unverified (maximum %d).",capacity);
    if(InfusionPositionCount(value)>static_cast<size_t>(capacity))
        ImGui::TextDisabled("Imported requirements exceed known capacity; preserved.");
    if(InfusionPositionCount(value)<static_cast<size_t>(capacity)&&RenderActionButton("+ Add infusion##component"))
        changed=AddInfusionPosition(value,capacity)||changed;
    if(!value.infusion.empty())ImGui::TextDisabled("Legacy infusion: %s",value.infusion.c_str());
    if(changed)WriteComponentField(part,CopyField::Infusions,false,value);
}

// Reuse the same database-backed upgrade catalogs as the traditional
// customization panel. The text/ID pair is updated together; unfamiliar
// imported items remain editable via the exact-ID fallback fields.
static std::string g_ComponentCatalogSearch;
static std::string g_ComponentStatSearch;
// Same current-field card as Gear Customize. The standalone popup owns
// its catalog and retains native JSON-only mutation and clipboard actions.
static bool RenderNativeGearFieldCard(const std::string& label,uint32_t icon,bool selected,bool interactive,bool reserveIcon){
    return RenderGearIdentityCard("##native_field",label,icon,selected,interactive,reserveIcon);
}
static bool BeginNativeGearField(const char* popup,const std::string& label,uint32_t icon,bool reserveIcon=false){
    if(RenderNativeGearFieldCard(label,icon,ImGui::IsPopupOpen(popup),true,reserveIcon))ImGui::OpenPopup(popup);
    if(ImGui::IsPopupOpen(popup)){
        const auto display=ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowSize(ImVec2(std::min(360.f,std::max(1.f,display.x-24.f)),std::min(380.f,std::max(1.f,display.y-24.f))),ImGuiCond_Appearing);
    }
    return ImGui::BeginPopup(popup);
}
// The same field choice renders into the active right-hand catalog or a
// bounded field popup on narrow displays and single-object editors.
template<class Draw> static bool RenderComponentChoiceField(const char* popup,const char* key,
        const std::string& label,uint32_t icon,std::string& fallback,ComponentGearPickerFrame* panel,Draw draw,bool reserveIcon=false){
    if(panel){
        const bool clicked=RenderNativeGearFieldCard(label,icon,panel->active==key,true,reserveIcon);
        if(panel->Select(key,clicked))panel->draw=[panel,draw]{draw(panel->query,false);};
        return false;
    }
    if(!BeginNativeGearField(popup,label,icon,reserveIcon))return false;
    draw(fallback,true);
    ImGui::EndPopup();
    return true;
}
static bool ComponentCatalogFieldsValid(const ComponentJson& item,const char* idField,const char* nameField){
    return item.is_object()&&
        (!item.contains(idField)||(item.at(idField).is_number_integer()&&item.at(idField)>=0&&item.at(idField)<=UINT32_MAX))&&
        (!item.contains(nameField)||item.at(nameField).is_string());
}
static void RenderComponentCatalogPicker(ComponentJson& item,const char* idField,const char* nameField,
        const char* family,std::string& query,bool popup){
    if(!ComponentCatalogFieldsValid(item,idField,nameField))return;
    const auto selected=item.value(nameField,std::string());
    const auto selectedId=item.value(idField,0u);
        RenderGearPickerSearch(query);
        if(ImGui::Selectable("(none)")){
            item.erase(idField);item.erase(nameField);
            if(popup)ImGui::CloseCurrentPopup();
        }
        const char* kind=std::strcmp(family,"runes")==0?"Rune":std::strcmp(family,"sigils")==0?"Sigil":"Relic";
        RenderGearPickerList("##choices",[&]{
            RenderGearCatalogChoices(kind,query,selectedId,selected,true,
                [&](uint32_t id,const std::string& name){
                    if(id!=selectedId||!selectedId){item[idField]=id;item[nameField]=name;}
                    if(popup){query.clear();ImGui::CloseCurrentPopup();}
                });
        });
}
static void RenderComponentCatalogContext(ComponentJson& item,const char* idField,const char* nameField,const char* family,
        const std::function<void(GearClipboard)>& bulk={}){
    if(!ComponentCatalogFieldsValid(item,idField,nameField))return;
    const auto selected=item.value(nameField,std::string());
    const auto selectedId=item.value(idField,0u);
        using AlterEgo::UI::MenuAction;
        using AlterEgo::UI::MenuIcon;
        const bool rune=std::strcmp(family,"runes")==0,sigil=std::strcmp(family,"sigils")==0;
        const auto entity=ItemMenuEntity(rune?"Rune":sigil?"Sigil":"Relic",selectedId,selected);
        const bool entities=RenderGearEntityMenu(entity,{}, {},{}, {},true);
    const auto field=rune||sigil?GearCopyField::Upgrade:GearCopyField::Relic;
    const bool recorded=item.contains(idField)||item.contains(nameField);
    const auto& clip=g_GearClipboard;
    const bool compatible=clip.valid&&clip.field==field&&
        (rune?IsArmorSlot(clip.slot):sigil?IsWeaponSlot(clip.slot):clip.slot=="Relic");
    GearClipboard snapshot;snapshot.valid=true;snapshot.field=field;
    snapshot.slot=rune?"Helm":sigil?"WeaponA1":"Relic";
    if(rune){snapshot.data.rune_id=selectedId;snapshot.data.rune=selected;}
    else if(sigil){snapshot.data.sigil_id=selectedId;snapshot.data.sigil=selected;}
    else{snapshot.relicId=selectedId;snapshot.relicName=selected;}
    AlterEgo::UI::RenderFieldConfigurationMenu(entities,recorded,compatible,recorded,
        [&]{g_GearClipboard=snapshot;},[&]{
            const uint32_t nextId=rune?clip.data.rune_id:sigil?clip.data.sigil_id:clip.relicId;
            const auto& name=rune?clip.data.rune:sigil?clip.data.sigil:clip.relicName;
            if(nextId)item[idField]=nextId;else item.erase(idField);
            if(!name.empty())item[nameField]=name;else item.erase(nameField);
        },[&]{if(bulk&&MenuAction("Copy to All Compatible Slots",MenuIcon::Copy,selectedId||!selected.empty()))bulk(snapshot);},
        [&]{item.erase(idField);item.erase(nameField);});

}
static void ComponentNativeCatalogChoice(ComponentJson& item,const char* idField,const char* nameField,
        const char* family,ComponentGearPickerFrame* panel=nullptr,const std::function<void(GearClipboard)>& bulk={},
        const char* fieldLabel=nullptr){
    if(!ComponentCatalogFieldsValid(item,idField,nameField)){
        ImGui::TextDisabled("Unrecognized imported selection; retained.");return;
    }
    ImGui::PushID(idField);
    const auto selected=item.value(nameField,std::string());
    const auto selectedId=item.value(idField,0u);
    const auto info=selectedId?AlterEgo::GW2API::GetItemInfo(selectedId):nullptr;
    const char* role=fieldLabel?fieldLabel:std::strcmp(family,"runes")==0?"Rune":std::strcmp(family,"sigils")==0?"Sigil 1":"Relic";
    const auto shown=GearCatalogFieldLabel(role,selectedId,selected);
    auto draw=[&item,idField,nameField,family](std::string& query,bool popup){
        RenderComponentCatalogPicker(item,idField,nameField,family,query,popup);
    };
    if(!RenderComponentChoiceField("##catalog",idField,shown,selectedId,g_ComponentCatalogSearch,panel,draw,true)){
        if(info&&ImGui::IsItemHovered())RenderItemDefinitionTooltip(*info);
        if(ImGui::BeginPopupContextItem("##native_upgrade_context")){
            RenderComponentCatalogContext(item,idField,nameField,family,bulk);
            ImGui::EndPopup();
        }
    }
    ImGui::PopID();
}

static void ComponentNativeStatChoice(ComponentJson& item,ComponentGearPickerFrame* panel=nullptr,
        const std::function<void(GearClipboard)>& bulk={}) {
    AlterEgo::BuildGearSlot validated;
    if(!AlterEgo::GearEdit::ReadComponentField(item,GearCopyField::Stats,true,validated,false)){
        ImGui::TextDisabled("Unrecognized imported stats; retained.");return;
    }
    ImGui::PushID("##native_stats");
    const uint32_t id = AlterEgo::TooltipCore::FieldId(item,"stat_id");
    const auto info = AlterEgo::GW2API::GetItemStatInfo(id);
    const std::string storedName = item.value("stat_name", std::string());
    const auto shown=GearStatFieldLabel(id,storedName);
    auto draw=[&item,id](std::string& query,bool popup){
        RenderGearPickerSearch(query);
        if(ImGui::Selectable("(none)")){item.erase("stat_id");item.erase("stat_name");if(popup)ImGui::CloseCurrentPopup();}
        RenderGearPickerList("##choices",[&]{
            RenderGearStatChoices(query.c_str(),id,true,[&](uint32_t next,const std::string& name){
                if(next!=id||!id){item["stat_id"]=next;item["stat_name"]=name;}
                if(popup){query.clear();ImGui::CloseCurrentPopup();}
            });
        });
    };
    if(!RenderComponentChoiceField("##stats","stats",shown,0,g_ComponentStatSearch,panel,draw)&&
       ImGui::BeginPopupContextItem("##native_stat_context")){
        using AlterEgo::UI::MenuAction;
        using AlterEgo::UI::MenuIcon;
        const MenuEntity entity{"Stats",info&&!info->name.empty()?info->name:storedName,{}};
        const bool entities=RenderGearEntityMenu(entity,{}, {},{}, {},true);
        AlterEgo::BuildGearSlot checked,target;
        using namespace AlterEgo::GearEdit;
        const bool recorded=ReadComponentField(item,CopyField::Stats,true,checked);
        const bool compatible=g_GearClipboard.valid&&g_GearClipboard.field==GearCopyField::Stats&&
            ReadComponentField(item,CopyField::Stats,true,target,false);
        GearClipboard snapshot;snapshot.valid=recorded;snapshot.field=GearCopyField::Stats;snapshot.slot="Helm";snapshot.data=checked;
        AlterEgo::UI::RenderFieldConfigurationMenu(entities,recorded,compatible,recorded,
            [&]{g_GearClipboard=snapshot;},[&]{ApplyComponentField(item,CopyField::Stats,true,g_GearClipboard.data,1);},
            [&]{if(bulk&&MenuAction("Copy to All Compatible Slots",MenuIcon::Copy,recorded))bulk(snapshot);},
            [&]{item.erase("stat_id");item.erase("stat_name");});
        ImGui::EndPopup();
    }
    ImGui::PopID();
}

static void ComponentNativeWeaponChoice(ComponentJson& item,ComponentJson& gear,
                                        const std::string& profession,
                                        const std::string& slot,ComponentGearPickerFrame* panel=nullptr) {
    if(item.contains("weapon_type")&&!item.at("weapon_type").is_string()){
        ImGui::TextDisabled("Unrecognized imported weapon type; retained.");return;
    }
    if(!profession.empty())AlterEgo::GW2API::FetchProfessionPaletteAsync(profession);
    const auto weapons=AlterEgo::GW2API::GetProfessionWeapons(profession);
    if(!profession.empty()&&(!weapons||weapons->empty())){
        ImGui::TextDisabled("Weapon definitions not available.");
        if (RenderActionButton("Fetch weapon data##component"))
            AlterEgo::GW2API::FetchProfessionInfoAsync(profession,true);
    }
    const std::string current = item.value("weapon_type", std::string());
    if(profession.empty())ImGui::TextDisabled("Profession eligibility not verified");
    auto apply=[&gear,slot](const std::string& next,bool twoHanded){
        if(AlterEgo::GearEdit::ApplyComponentWeaponChange(gear,slot,next,twoHanded)){
            const auto id=GetLegendaryWeaponId(next);
            if(id)AlterEgo::GW2API::FetchItemDetailsAsync({id});
        }
    };
    auto draw=[apply,slot,profession,current](std::string& query,bool popup){
        if(popup&&ImGui::IsWindowAppearing())query.clear();
        RenderGearPickerSearch(query);
        if(ImGui::Selectable("(none)",current.empty())&&!current.empty()){
            apply("",false);if(popup)ImGui::CloseCurrentPopup();
        }
        RenderGearPickerList("##choices",[&]{
            RenderWeaponTypeChoices(profession,slot,current,query,true,[&](const auto& name,const auto& wd){
                apply(name,wd.two_handed);if(!profession.empty())FetchChosenWeaponMetadata(wd);
                if(popup)ImGui::CloseCurrentPopup();
            });
        });
    };
    if(!RenderComponentChoiceField("##native_weapon","weapon",GearWeaponLabel(current),GetLegendaryWeaponId(current),
        g_ComponentStatSearch,panel,draw,true))RenderGearWeaponContext(profession,slot,current,apply);
}

// Field-level clipboard adapters use the same typed clipboard and mutation
// functions as the parent Loadout. Exact raw slot copy remains a separate
// same-component/same-position action so extensions cannot cross slot types.
static bool ComponentGearCanPaste(const ComponentJson& part,const std::string& kind,
    const std::string& slot,const GearClipboard& clip,const std::string& profession){
    using namespace AlterEgo::GearEdit;
    if(!clip.valid||!ComponentOwnsField(kind,slot,clip.field))return false;
    if(clip.field==CopyField::Infusions&&ComponentInfusionCapacity(part,kind,slot,profession).limit<=0)return false;
    if(clip.field==GearCopyField::Upgrade&&
       ((IsArmorSlot(slot)!=IsArmorSlot(clip.slot))||(!IsArmorSlot(slot)&&!IsWeaponSlot(slot))))return false;
    AlterEgo::BuildGearSlot checked;
    return ReadComponentField(part,clip.field,IsArmorSlot(slot),checked,false);
}
static GearClipboard ComponentGearCapture(const ComponentJson& part,const std::string& kind,
    const std::string& slot,GearCopyField field){
    using namespace AlterEgo::GearEdit;
    GearClipboard clip;clip.field=field;clip.slot=slot;
    clip.valid=ComponentOwnsField(kind,slot,field)&&ReadComponentField(part,field,IsArmorSlot(slot),clip.data);
    return clip;
}
static bool ComponentGearApply(ComponentJson& part,const std::string& kind,const std::string& slot,
    const std::string& profession,const GearClipboard& clip){
    using namespace AlterEgo::GearEdit;
    if(!ComponentGearCanPaste(part,kind,slot,clip,profession))return false;
    const std::string type=part.contains("weapon_type")&&part["weapon_type"].is_string()?part["weapon_type"].get<std::string>():std::string{};
    const bool weapon=IsWeaponSlot(slot);
    const bool knownWeapon=weapon&&kind=="aquatic"&&AlterEgo::EquipmentChoice::KnownPhysicalWeaponType(type)&&AlterEgo::EquipmentChoice::WeaponEnvironmentAllowed(slot,type);
    const bool knownTwo=knownWeapon&&IsWeaponTwoHanded(profession,type);
    int capacity=1;
    bool capacityVerified=false;
    if(clip.field==GearCopyField::Upgrade&&weapon){
        const bool second=clip.data.sigil2_id||!clip.data.sigil2.empty();
        capacity=SigilCapacity(slot,knownWeapon?knownTwo:second);
        if(!capacity)return false;
    }
    if(clip.field==GearCopyField::Infusions){
        const auto sockets=ComponentInfusionCapacity(part,kind,slot,profession);
        capacity=sockets.limit;capacityVerified=sockets.verified;
    }
    return ApplyComponentField(part,clip.field,IsArmorSlot(slot),clip.data,capacity,capacityVerified);
}

// Standalone weapon drafts own physical main-hand evidence; independent
// Sigils/Infusions do not. Reuse the Loadout blocked-slot policy without
// consulting other components or discarding imported offhand extensions.
static bool ComponentGearSlotBlocked(const ComponentJson& data,const std::string& kind,
    const std::string& slot,const std::string& profession){
    return IsOffhandSlot(slot)&&AlterEgo::GearEdit::ComponentPhysicalSlotBlocked(kind,[&]{
        return GearSlotBlocked(ComponentGearDisplay(kind,data,profession),slot);
    });
}

static void ComponentGearApplyGroup(ComponentJson& data,const std::string& kind,const std::string& source,
    const std::string& profession,const GearClipboard& clip,bool recordedOnly){
    if(clip.field==GearCopyField::Infusions){CopyComponentInfusionGroup(data,kind,source,profession,clip,"All");return;}
    std::vector<std::string> slots;
    if(recordedOnly){
        if(data.contains("gear")&&data.at("gear").is_object())
            for(auto it=data.at("gear").begin();it!=data.at("gear").end();++it)
                if(it.key()!=source)slots.push_back(it.key());
    }else for(const char* slot:kNativeGearSlots)
        if(slot!=source&&ComponentNativeSlotAllowed(kind,slot))slots.emplace_back(slot);
    AlterEgo::GearEdit::EditComponentSlots(data,slots,[&](const auto& slot,auto& item){
        return GearSameGroup(source,slot)&&!ComponentGearSlotBlocked(data,kind,slot,profession)&&ComponentGearApply(item,kind,slot,profession,clip);
    });
}

static void ComponentCopySingleUpgradeToGroup(ComponentJson& data,const std::string& kind,const std::string& source,
        const std::string& profession,const GearClipboard& clip,size_t index){
    using namespace AlterEgo::GearEdit;
    const bool armor=IsArmorSlot(source);
    std::vector<std::string> slots;
    if(armor&&kind=="runes"){
        for(const char* slot:kNativeGearSlots)if(slot!=source&&ComponentNativeSlotAllowed(kind,slot))slots.emplace_back(slot);
    }else if(data.contains("gear")&&data.at("gear").is_object()){
        for(auto it=data.at("gear").begin();it!=data.at("gear").end();++it)
            if(it.key()!=source&&GearSameGroup(source,it.key()))slots.push_back(it.key());
    }
    EditComponentSlots(data,slots,[&](const auto& slot,auto& item){
        if(!item.is_object()||ComponentGearSlotBlocked(data,kind,slot,profession))return false;
        const auto type=item.contains("weapon_type")&&item.at("weapon_type").is_string()?item.at("weapon_type").template get<std::string>():std::string{};
        const bool known=kind=="aquatic"&&AlterEgo::EquipmentChoice::KnownPhysicalWeaponType(type)&&
            AlterEgo::EquipmentChoice::WeaponEnvironmentAllowed(slot,type);
        const bool recordedSecond=item.contains("sigil2_id")||item.contains("sigil2");
        const int capacity=armor?1:PlanSigilPositions(slot,known,known&&IsWeaponTwoHanded(profession,type),true,recordedSecond).possible;
        if(!armor&&index==1&&!known&&!recordedSecond)return false;
        return ApplyComponentUpgradePosition(item,kind,slot,clip.data,armor,index,capacity);
    });
}
// Same canonical slot order and readable details as Components > Inventory.
// Graphical choice controls below reuse the original Loadout's profession,
// stat, item, rune/sigil and relic metadata; all writes target only the draft.
// Read-only presentation action, shared by the editor and component viewer.
// Resolve exact stored names without mutating imported data or inventing IDs.
static bool ComponentStoredNameActions(const ComponentJson& item,bool configuration){
    if(!item.is_object())return false;
    const auto text=[&](const char* field){
        auto it=item.find(field);
        return it!=item.end()&&it->is_string()?it->get<std::string>():std::string{};
    };
    const auto id=[&](const char* field){return AlterEgo::TooltipCore::FieldId(item,field);};
    std::vector<MenuEntity> upgrades;
    AddMenuUpgrade(upgrades,"Rune",id("rune_id"),text("rune"));
    AddMenuUpgrade(upgrades,"Sigil",id("sigil_id"),text("sigil"));
    AddMenuUpgrade(upgrades,"Second sigil",id("sigil2_id"),text("sigil2"));
    const auto infusions=item.find("infusion_ids");
    if(infusions!=item.end()&&infusions->is_array()){
        for(const auto& value:*infusions)if(value.is_number_integer()&&value>0&&value<=UINT32_MAX)
            AddMenuUpgrade(upgrades,"Infusion",value.get<uint32_t>());
    }
    return RenderGearEntityMenu(ItemMenuEntity("Item",id("item_id"),text("item_name")),{},upgrades,{}, {},configuration);
}
static void ComponentNativeGear(ComponentJson& data, const std::string& kind,
                                const std::string& profession) {
    if(data.contains("gear")&&!data.at("gear").is_object()){
        ImGui::TextDisabled("Unrecognized gear data; preserved without alteration.");return;
    }
    static ComponentJson copiedSlot;
    static std::string copiedKind,copiedFrom;
    auto choose=[&](const std::string& slot){
        if(g_ComponentSlotOpen||ComponentGearSlotBlocked(data,kind,slot,profession))return;
        if(!ComponentNativeSlotAllowed(kind,slot)&&!(data.contains("gear")&&data.at("gear").contains(slot)))return;
        g_ComponentGearSelectedSlot=slot;g_ComponentGearRemovalPending.clear();g_ComponentGearOpenRequested=true;
        g_ComponentCatalogSearch.clear();g_ComponentStatSearch.clear();
        g_ComponentGearPickerField.clear();g_ComponentGearPickerSearch.clear();
    };
    auto menu=[&](const std::string& slot){
            if(g_ComponentSlotOpen)return;
            const bool present=data.contains("gear")&&data.at("gear").contains(slot);
            const auto empty=ComponentJson::object();
            const auto& recorded=present?data.at("gear").at(slot):empty;
            const bool blocked=ComponentGearSlotBlocked(data,kind,slot,profession);
            const bool entities=present&&ComponentStoredNameActions(recorded,!blocked);
            if(blocked){ImGui::TextDisabled("Offhand unavailable: two-handed weapon equipped.");return;}
            {
            AlterEgo::UI::MenuSection config("configuration",entities?"Configuration":nullptr,entities);
            auto capture=[&](GearCopyField field){return ComponentGearCapture(recorded,kind,slot,field);};
            if(AlterEgo::UI::BeginActionMenu("Copy",AlterEgo::UI::MenuIcon::Copy)){
                if(ImGui::MenuItem("Exact slot",nullptr,false,present)){
                    copiedSlot=recorded;copiedKind=kind;copiedFrom=slot;
                }
                for(const auto& choice:std::array<std::pair<GearCopyField,const char*>,3>{{
                    {GearCopyField::Stats,"Stats"},{GearCopyField::Upgrade,"Rune / Sigils"},{GearCopyField::Infusions,"Infusions"}}}){
                    auto clip=capture(choice.first);
                    if(ImGui::MenuItem(choice.second,nullptr,false,clip.valid))g_GearClipboard=clip;
                }
                ImGui::EndMenu();
            }
            if(AlterEgo::UI::MenuAction("Paste",AlterEgo::UI::MenuIcon::Paste,ComponentGearCanPaste(recorded,kind,slot,g_GearClipboard,profession))){
                AlterEgo::GearEdit::EditComponentSlots(data,{slot},[&](const auto& target,auto& item){
                    return ComponentGearApply(item,kind,target,profession,g_GearClipboard);
                });
            }
            if(AlterEgo::UI::MenuAction("Paste Exact Slot",AlterEgo::UI::MenuIcon::Paste,copiedKind==kind&&copiedFrom==slot&&copiedSlot.is_object()))
                data["gear"][slot]=copiedSlot;
            if(AlterEgo::UI::BeginActionMenu("Copy to All Recorded Slots",AlterEgo::UI::MenuIcon::Copy)){
                for(const auto& choice:std::array<std::pair<GearCopyField,const char*>,3>{{
                    {GearCopyField::Stats,"Stats"},{GearCopyField::Upgrade,"Rune / Sigils"},{GearCopyField::Infusions,"Infusions"}}}){
                    auto clip=capture(choice.first);
                    if(ImGui::MenuItem(choice.second,nullptr,false,clip.valid)){
                        ComponentGearApplyGroup(data,kind,slot,profession,clip,true);
                    }
                }
                ImGui::EndMenu();
            }
            if (AlterEgo::UI::MenuAction("Remove Recorded Slot...",AlterEgo::UI::MenuIcon::Delete,present)) {
                choose(slot);
                g_ComponentGearRemovalPending = slot;
            }
            } // configuration ID scope

    };
    ImGui::TextDisabled("Select a slot to customize; right-click for actions.");
    RenderComponentGearCards(kind,data,profession,choose,menu,g_ComponentGearSelectedSlot,[&](const std::string& slot,int i){
        choose(slot);
        if(g_ComponentGearOpenRequested)g_ComponentGearPickerField=i?"sigil2_id":"sigil_id";
    });
    if(data.contains("gear")&&data.at("gear").is_object())
        for(const auto& slot:AlterEgo::Composable::Presentation::SortedGearSlots(data.at("gear"))){
            if(std::find(std::begin(kNativeGearSlots),std::end(kNativeGearSlots),slot)!=std::end(kNativeGearSlots))continue;
            ImGui::PushID(slot.c_str());
            if(ImGui::Selectable(slot.c_str(),g_ComponentGearSelectedSlot==slot))choose(slot);
            ImGui::PopID();
        }
    if(g_ComponentGearOpenRequested){
        g_ComponentGearOpenRequested=false;
        if(!ComponentGearSlotBlocked(data,kind,g_ComponentGearSelectedSlot,profession)&&g_ComponentSlotDraft.Begin(data,g_ComponentGearSelectedSlot)){
            g_ComponentSlotOpen=true;
            ImGui::SetWindowFocus("Customize equipment##component_slot");
        }
    }
}
static void RenderComponentSlotEditor(ComponentJson& data,const std::string& kind,const std::string& profession){
    if(!g_ComponentSlotOpen)return;
    const auto display=ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowSize(ImVec2(std::min(540.f,std::max(1.f,display.x-24.f)),std::min(440.f,std::max(1.f,display.y-24.f))),ImGuiCond_Appearing);
    bool windowOpen=true;
    if(!AlterEgo::UI::BeginEditorWindow("Customize equipment##component_slot",&windowOpen)){ImGui::End();return;}
    auto& parent=data;
    {
    auto& data=g_ComponentSlotDraft.working;
    const std::string slot=g_ComponentSlotDraft.slot;
    ImGui::TextColored(AlterEgo::UI::SectionGold,"%s",GearSlotDisplayName(slot));
    ImGui::TextDisabled("Apply updates the component draft; Save persists it.");
    AlterEgo::UI::BeginChild("##component_customize_body",ImVec2(0,-AlterEgo::UI::ActionFooterReserve("Apply")),false);
    ImGui::PushID(slot.c_str());
    float columnsHeight=0.f;
    const bool split=ImGui::GetContentRegionAvail().x>=460.f&&BeginGearCustomizeColumns(columnsHeight);
    ComponentGearPickerFrame picker{g_ComponentGearPickerField,g_ComponentGearPickerSearch,{}};
    auto* panel=split?&picker:nullptr;
    const bool blocked=ComponentGearSlotBlocked(parent,kind,slot,profession);
    if(blocked){
        ImGui::TextDisabled("Offhand unavailable: two-handed weapon equipped.");
        picker.draw={};picker.active.clear();
    }else if(!data.at("gear").contains(slot)){
        ImGui::TextDisabled("Slot removed from draft.");
    }else if (!data.at("gear").at(slot).is_object()) {
        ImGui::TextDisabled("Unknown imported slot representation; retained as-is.");
    } else {
        auto& item = data["gear"][slot];
        const bool water=kind=="aquatic";
        const bool weapon=kind=="weapons"||(water&&AlterEgo::EquipmentChoice::IsAquaticWeaponSlot(slot));
        if (kind == "armor" || kind == "weapons" || kind == "trinkets" || water) {
            if(weapon)ComponentNativeWeaponChoice(item,data["gear"],profession,slot,panel);
            if(AlterEgo::GearEdit::ComponentExactItemEditable(item)){
                const auto type=item.contains("weapon_type")&&item.at("weapon_type").is_string()?item.at("weapon_type").get<std::string>():std::string{};
                RenderExactGearField(slot,profession,type,AlterEgo::TooltipCore::FieldId(item,"item_id"),
                    AlterEgo::TooltipCore::FieldId(item,"stat_id"),item.value("item_name",std::string{}),
                    g_ComponentExactItemCandidate,[&](uint32_t next){AlterEgo::GearEdit::ApplyComponentExactItem(item,next);});
            }else ImGui::TextDisabled("Unrecognized imported exact item; retained.");
            ComponentNativeStatChoice(item,panel,[&](GearClipboard clip){
                clip.slot=slot;ComponentGearApplyGroup(data,kind,slot,profession,clip,water||weapon);
            });
            RenderSelectedItemStatDetails(AlterEgo::TooltipCore::FieldId(item,"item_id"),AlterEgo::TooltipCore::FieldId(item,"stat_id"),false);
        }
        if (kind == "runes" || (water&&slot=="HelmAquatic")) {
            ComponentNativeCatalogChoice(item,"rune_id","rune","runes",panel,[&](GearClipboard clip){
                ComponentCopySingleUpgradeToGroup(data,kind,slot,profession,clip,0);
            });
        }
        if (kind == "sigils" || (water&&weapon)) {
            ComponentNativeCatalogChoice(item,"sigil_id","sigil","sigils",panel,[&](GearClipboard clip){
                ComponentCopySingleUpgradeToGroup(data,kind,slot,profession,clip,0);
            },"Sigil 1");
            const auto type=item.contains("weapon_type")&&item.at("weapon_type").is_string()?item.at("weapon_type").get<std::string>():std::string{};
            const bool known=water&&AlterEgo::EquipmentChoice::KnownPhysicalWeaponType(type)&&AlterEgo::EquipmentChoice::WeaponEnvironmentAllowed(slot,type);
            const int capacity=AlterEgo::GearEdit::PlanSigilPositions(slot,known,known&&IsWeaponTwoHanded(profession,type),false,false).possible;
            if(capacity>=2){
                ComponentNativeCatalogChoice(item,"sigil2_id","sigil2","sigils",panel,[&](GearClipboard clip){
                    ComponentCopySingleUpgradeToGroup(data,kind,slot,profession,clip,1);
                },known?"Sigil 2":"Sigil 2 (capacity unverified)");
            }else if(item.contains("sigil2_id")||item.contains("sigil2")){
                ImGui::TextDisabled("Recorded second sigil exceeds known capacity; retained.");
                if(RenderActionButton("Clear second sigil")){item.erase("sigil2_id");item.erase("sigil2");}
            }
        }
        if (kind == "infusions" || water) {
            ComponentNativeInfusionSlots(item,data,kind,slot,profession,panel);
        }
        if(kind=="armor"||kind=="trinkets"||kind=="runes"||kind=="weapons"||water){
            const auto field=kind=="runes"?GearCopyField::Upgrade:GearCopyField::Stats;
            const auto clip=ComponentGearCapture(item,kind,slot,field);
            const char* label=kind=="runes"?"Apply Rune to All Armor":IsArmorSlot(slot)?"Apply Stat to All Armor":
                IsWeaponSlot(slot)?"Apply Stat to All Weapons":"Apply Stat to All Trinkets";
            if(clip.valid&&RenderActionButton(label))ComponentGearApplyGroup(data,kind,slot,profession,clip,water||weapon);
        }
        if(ImGui::TreeNode("##advanced_recovery","Advanced recovery")){
            if(kind=="armor"||kind=="weapons"||kind=="trinkets"||water){
                ComponentNativeNumber(item, "stat_id", "Stat ID");
                ComponentNativeText(item, "stat_name", "Stat name");
            }
            if(kind=="runes"||(water&&slot=="HelmAquatic")){
                ComponentNativeNumber(item, "rune_id", "Rune ID");
                ComponentNativeText(item, "rune", "Rune name");

            }
            if(kind=="sigils"||(water&&weapon)){
                const auto type=item.contains("weapon_type")&&item.at("weapon_type").is_string()?item.at("weapon_type").get<std::string>():std::string{};
                const bool known=water&&AlterEgo::EquipmentChoice::KnownPhysicalWeaponType(type)&&AlterEgo::EquipmentChoice::WeaponEnvironmentAllowed(slot,type);
            const int capacity=AlterEgo::GearEdit::PlanSigilPositions(slot,known,known&&IsWeaponTwoHanded(profession,type),false,false).possible;
                ComponentNativeNumber(item, "sigil_id", "Sigil 1 ID");
                ComponentNativeText(item, "sigil", "Sigil 1 name");
                if(capacity>=2){
                    ComponentNativeNumber(item,"sigil2_id","Sigil 2 ID");
                    ComponentNativeText(item,"sigil2","Sigil 2 name");
                }

            }
            ImGui::TreePop();
        }
    }
    ImGui::Separator();
    if (!blocked&&g_ComponentGearRemovalPending == slot) {
        ImGui::TextColored(ImVec4(1.0f, 0.67f, 0.47f, 1.0f),
                           "Remove %s from this component draft?", slot.c_str());
        if (RenderActionButton("Confirm remove##component_gear")) {
            data["gear"].erase(slot);
            picker.draw={};picker.active.clear();
            g_ComponentGearRemovalPending.clear();
        }
        ImGui::SameLine();
        if (RenderActionButton("Keep slot##component_gear"))
            g_ComponentGearRemovalPending.clear();
    } else if (!blocked&&data.at("gear").contains(slot)&&!g_ComponentSlotDraft.insertedSlot&&RenderActionButton("Remove recorded slot...##component_gear")) {
        g_ComponentGearRemovalPending = slot;
    }
    if(split){
        NextGearCustomizeColumn(columnsHeight);
        if(picker.draw)picker.draw();
        else{picker.active.clear();ImGui::TextDisabled("Choose a field to customize.");}
        EndGearCustomizeColumns();
    }
    ImGui::PopID();
    ImGui::EndChild();
    }
    const bool dirty=g_ComponentSlotDraft.Changed();
    const bool blocked=ComponentGearSlotBlocked(parent,kind,g_ComponentSlotDraft.slot,profession);
    const auto action=AlterEgo::UI::SaveCancel("component_slot",dirty&&!blocked,"Apply",blocked?"Offhand unavailable.":"No changes to apply.");
    if(action==AlterEgo::UI::EditAction::Save){
        parent=g_ComponentSlotDraft.Result();
        g_ComponentGearSelectedSlot.clear();g_ComponentGearRemovalPending.clear();
        g_ComponentSlotOpen=false;
    }else if(AlterEgo::UI::DiscardRequested("Discard slot changes?",!windowOpen||action==AlterEgo::UI::EditAction::Cancel||AlterEgo::UI::EditorEscape(),dirty)){
        g_ComponentGearSelectedSlot.clear();g_ComponentGearRemovalPending.clear();
        g_ComponentSlotOpen=false;
    }
    ImGui::End();
}

static bool ComponentInfusionProjection(const ComponentJson& data,AlterEgo::SavedBuild& b) {
    try{
        b.infusion_summary_present=data.value("infusion_summary_present",false);
        b.infusion_ar_total=data.value("infusion_ar_total",0);
        if(data.contains("infusion_stat_totals"))b.infusion_stat_totals=data.at("infusion_stat_totals").get<std::map<std::string,int>>();
        if(data.contains("infusion_totals")){
            if(!data.at("infusion_totals").is_array())return false;
            for(const auto& entry:data.at("infusion_totals"))
                b.infusion_totals.push_back({entry.value("item_id",0u),entry.value("count",0),entry.value("attribute",std::string())});
        }
        if(data.contains("gear")){
            if(!data.at("gear").is_object())return false;
            for(auto it=data.at("gear").begin();it!=data.at("gear").end();++it){
                AlterEgo::BuildGearSlot slot;
                if(!AlterEgo::GearEdit::ReadComponentField(it.value(),AlterEgo::GearEdit::CopyField::Infusions,false,slot,false))return false;
                b.gear.emplace(it.key(),std::move(slot));
            }
        }
        return true;
    }catch(...){return false;}
}
static bool ComponentNativeInfusionRequirements(ComponentJson& data) {
    using namespace AlterEgo;
    SavedBuild projection;
    if(!ComponentInfusionProjection(data,projection)){
        ImGui::TextDisabled("Unsupported imported infusion fields; preserved. Inspect exact stored fields.");
        return false;
    }
    const auto mode=GetInfusionMode(projection);
    ImGui::TextUnformatted(mode==InfusionMode::Slots?"Infusions: By Equipment Slot":
        mode==InfusionMode::Totals?"Infusions: By Totals":"Infusions: Mixed legacy requirements");
    if(mode==InfusionMode::Conflict)
        ImGui::TextWrapped("Choose which existing requirements are authoritative; neither is discarded until Save.");
    if(mode!=InfusionMode::Slots&&RenderActionButton("Use equipment slots...##component"))
        ImGui::OpenPopup("##component_slot_mode");
    if(mode!=InfusionMode::Totals){
        if(mode==InfusionMode::Conflict)ImGui::SameLine();
        if(RenderActionButton("Use totals...##component"))ImGui::OpenPopup("##component_total_mode");
    }
    if(UI::BeginConfirmationModal("##component_slot_mode","Switch to slots")){
        ImGui::TextWrapped("Aggregate targets will be removed on Save. No automatic slot assignment.");
        const auto action=UI::SaveCancel("infusion_slot_mode",true,"Switch to slots");
        if(action==UI::EditAction::Save){
            g_ComponentInfusionTotalsDraft=data;
            GearEdit::ClearComponentInfusionTotals(data);
            if(g_ComponentInfusionSlotDraft)
                GearEdit::RestoreComponentInfusionSlots(data,*g_ComponentInfusionSlotDraft);
            ImGui::CloseCurrentPopup();ImGui::EndPopup();
            return false; // render a fresh projection on the next frame
        }
        if(action==UI::EditAction::Cancel)ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if(UI::BeginConfirmationModal("##component_total_mode","Switch to totals")){
        ImGui::TextWrapped("Individual terrestrial infusion requirements will be removed on Save. A linked Aquatic component is not modified here.");
        auto configs=SavedInfusionConfigurations(projection);
        configs.erase(std::remove_if(configs.begin(),configs.end(),[](auto c){
            return c==InfusionConfig::WaterA||c==InfusionConfig::WaterB;
        }),configs.end());
        static int selected=-1;
        if(ImGui::IsWindowAppearing())selected=configs.size()==1?static_cast<int>(configs.front()):-1;
        const bool restore=mode==InfusionMode::Conflict||g_ComponentInfusionTotalsDraft.has_value();
        if(!restore){
            for(auto config:configs)
                if(ImGui::RadioButton(InfusionConfigurationLabel(config),selected==static_cast<int>(config)))selected=static_cast<int>(config);
        }
        const bool picked=std::any_of(configs.begin(),configs.end(),[&](auto c){return static_cast<int>(c)==selected;});
        auto total=picked?ComputeSavedSlotInfusions(projection,static_cast<InfusionConfig>(selected)):InfusionSummary{false,false,0,{}};
        if(!restore&&picked&&!total.complete)ImGui::TextDisabled("Exact amounts or metadata are incomplete.");
        const auto action=UI::SaveCancel("infusion_total_mode",restore||(picked&&total.complete),"Switch to totals","Choose a complete configuration or start blank.");
        const bool calculatedSwitch=action==UI::EditAction::Save;
        const bool blankSwitch=!restore&&RenderActionButton("Start blank manual totals");
        if(calculatedSwitch||blankSwitch){
            g_ComponentInfusionSlotDraft=data;
            GearEdit::ClearComponentInfusionSlots(data);
            if(mode!=InfusionMode::Conflict){
                GearEdit::ClearComponentInfusionTotals(data);
                if(g_ComponentInfusionTotalsDraft){
                    for(const char* key:{"infusion_totals","infusion_summary_present","infusion_ar_total","infusion_stat_totals"})
                        if(g_ComponentInfusionTotalsDraft->contains(key))data[key]=g_ComponentInfusionTotalsDraft->at(key);
                }else{
                    if(blankSwitch)total={true,true,0,{}};
                    data["infusion_summary_present"]=true;data["infusion_ar_total"]=total.agonyResistance;
                    data["infusion_stat_totals"]=total.stats;
                }
            }
            ImGui::CloseCurrentPopup();ImGui::EndPopup();
            return false;
        }
        if(action==UI::EditAction::Cancel)ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if(mode==InfusionMode::Slots){
        ImGui::TextDisabled("Calculated from this terrestrial component only; aquatic upgrades belong to Aquatic.");
        RenderSlotInfusionSummaries(projection);
        if(g_ComponentInfusionTotalsDraft&&ImGui::CollapsingHeader("Previous aggregate targets (unsaved reference)")){
            SavedBuild previous;
            if(ComponentInfusionProjection(*g_ComponentInfusionTotalsDraft,previous)){
                ForgetSlotInfusions(previous);
                ImGui::PushID("previous_targets");RenderInfusionTotals(GetSavedInfusionSummary(previous));ImGui::PopID();
            }
        }
    }else if(mode==InfusionMode::Totals){
        const auto total=GetSavedInfusionSummary(projection);
        std::function<void(const InfusionSummary&)> update;
        if(total.complete)update=[&](const InfusionSummary& next){
            GearEdit::ClearComponentInfusionTotals(data);
            data["infusion_summary_present"]=true;data["infusion_ar_total"]=next.agonyResistance;
            data["infusion_stat_totals"]=next.stats;
        };
        if(!total.complete&&RenderActionButton("Replace with blank manual totals..."))
            ImGui::OpenPopup("##component_manual_targets");
        if(UI::BeginConfirmationModal("##component_manual_targets","Start manual totals")){
            ImGui::TextWrapped("Imported amounts cannot be verified. Starting blank replaces them on Save.");
            const auto action=UI::SaveCancel("infusion_manual_targets",true,"Start manual totals");
            if(action==UI::EditAction::Save){
                GearEdit::ClearComponentInfusionTotals(data);data["infusion_summary_present"]=true;
                data["infusion_ar_total"]=0;data["infusion_stat_totals"]=ComponentJson::object();
                ImGui::CloseCurrentPopup();ImGui::EndPopup();
                return false;
            }
            if(action==UI::EditAction::Cancel)ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        RenderInfusionTotals(total,update);
        if(!projection.infusion_totals.empty())ImGui::TextDisabled("Imported aggregate recommendations; editing converts to numeric targets.");
    }
    return mode==InfusionMode::Slots;
}

static void RenderComponentNativeEditor(const std::string& kind,
                                        const std::string& id,
                                        ComponentJson& data) {
    if (!data.is_object()) data = ComponentJson::object();
    DemandComponentItemMetadata(kind,data);
    std::string profession = ComponentNativeProfession(kind, id, data);
    if (kind == "skills") {
        using namespace AlterEgo;
        const auto owner=g_ComponentSkillOwners.find(id);
        const bool conflictingOwner=g_ComponentEditorMode=="edit"&&owner!=g_ComponentSkillOwners.end()&&
            (owner->second.conflict||owner->second.incomplete);
        const auto fixed=ComponentNativeProfession(kind,id,g_ComponentEditorBaseline);
        const auto inferred=Composable::InferSkillsProfession(data,GW2API::CachedSkillProfessions);
        if(!conflictingOwner&&!data.contains("profession")){
            const auto resolved=!fixed.empty()?fixed:inferred.profession;
            if(!resolved.empty()){profession=resolved;data["profession"]=resolved;}
        }
        const bool editable=fixed.empty()&&(inferred.profession.empty()||inferred.profession!=profession);
        if(conflictingOwner)ImGui::TextWrapped("Conflicting or unknown Loadout ownership. Review the affected Loadouts first.");
        if(editable)RenderComponentProfessionChoice(profession,[&](const std::string& choice){
            if(profession!=choice)data.erase("skills_elite_id");
            profession=choice;data["profession"]=choice;
        },true);
        RenderComponentSkillSpecialization(data,profession);
        if(Composable::InferSkillsProfession(data,GW2API::CachedSkillProfessions,profession).conflict)
            ImGui::TextWrapped("Recorded skills disagree with the selected profession. Review the skill selections.");
        if(!profession.empty())AlterEgo::GW2API::FetchProfessionPaletteAsync(profession);
        if (!profession.empty() &&
            AlterEgo::GW2API::GetProfessionSkillIds(profession).empty()) {
            ImGui::SameLine();
            if (RenderActionButton("Fetch skill options##component"))
                AlterEgo::GW2API::FetchProfessionInfoAsync(profession,true);
        }
    }
    if (kind == "base_build") {
        const auto fixed=ComponentNativeProfession(kind,id,g_ComponentEditorBaseline);
        const bool referenced=(g_ComponentEditorMode=="edit"||g_ComponentEditorMode=="copy_for_loadout")&&
            !id.empty()&&ComponentUIUsage(ComponentUISnapshot(),kind,id)>0;
        if(fixed.empty()&&!referenced&&(!data.contains("specializations")||data.at("specializations").empty())){
            RenderComponentProfessionChoice(profession,[&](const std::string& choice){profession=choice;data["profession"]=choice;});
        }else RenderComponentProfessionLabel(profession,ComponentUIElite(kind,data));
        if(profession.empty())ImGui::TextDisabled("Profession unresolved; recorded fields retained.");
        ComponentNativeSpecializations(data,profession);
    } else if (AlterEgo::Composable::IsCompanionKind(kind)) {
        RenderComponentProfessionLabel(profession,ComponentUIElite(kind,data));
        if(kind=="legends"){
            const auto qualification=ComponentUILegendQualification(data);
            if(qualification.conflict)ImGui::TextDisabled("Conflicting stance requirements");
            else if(!qualification.required)ImGui::TextDisabled("Stance specialization unresolved");
            else if(!qualification.required->empty())ImGui::TextDisabled("Requires %s",qualification.required->c_str());
            else ImGui::TextDisabled("Compatible with all Revenant specializations");
        }
        if(kind=="legends"){
            std::vector<std::optional<uint32_t>> ownerThirds;
            const auto ownerSlots=AlterEgo::SkillEdit::JsonCompanionSlots(data.value("legend_codes",ComponentJson::array()),255);
            for(const auto& specs:ComponentUIStanceOwnerSpecs(kind,id))ownerThirds.push_back(QualifiedStanceOwnerThird(specs,ownerSlots));
            const auto third=CommonStanceOwnerThird(ownerThirds);
            const auto configuration=[&](size_t env,size_t position){
                using State=AlterEgo::SkillEdit::SavedStanceBarState;
                const auto state=RenderSavedStancePosition(data,env,position,ICON_SIZE,third);
                if(state==State::Missing||state==State::Unresolved||state==State::Current)
                    RenderConfigureStanceBar(data,env,position,ownerThirds);
                if(state==State::Current||state==State::InactiveEvidence)
                    RenderRecordedStanceUtilityActions(data,env,position!=0,ownerThirds);
            };
            if(third){
                auto slots=ownerSlots;
                if(const auto changed=RenderProfessionPairSection(true,slots,true,ComponentUIEliteContexts(kind,id),configuration)){
                    auto pairs=data.value("legend_codes",ComponentJson::array());
                    for(size_t i=0;i<4;++i)if(changed&(1u<<i))AlterEgo::SkillEdit::SetCompanionPayloadSlot(pairs,i,slots.values[i]);
                    if(!AlterEgo::SkillEdit::TransitionStanceContext(data,pairs,*third,*third)&&APIDefs)
                        APIDefs->GUI_SendAlert("Stance context could not be preserved; draft unchanged.");
                }
            }else if(AlterEgo::Composable::HasRecordedStanceSkills(data)||data.contains("rev_stance_archive")||data.contains("rev_unresolved")){
                auto slots=ownerSlots;RenderProfessionPairSection(true,slots,false,{},configuration);
                ImGui::TextDisabled("A verified common owner context is required for recorded stance changes.");
            }else ComponentNativeProfessionPair(data,"legend_codes",AlterEgo::Composable::kStancesLabel,true,true,ComponentUIEliteContexts(kind,id),configuration);
            if(data.contains("inactive_rev_skills")&&!AlterEgo::SkillEdit::ReadInactivePalettes(data))
                ImGui::TextDisabled("Unrecognized inactive utility order; retained");
        }else ComponentNativeProfessionPair(data,AlterEgo::Composable::CompanionField(kind),"Pets",false,true,ComponentUIEliteContexts(kind,id));
    } else if (kind == "skills") {
        if (profession.empty())
            ImGui::TextDisabled("Choose the profession to enable its skill choices.");
        if(profession=="Revenant")
            ImGui::TextDisabled("Skills are determined by Stances; recorded selections are read-only.");
        const auto elite=AlterEgo::Composable::StoredSkillsElite(data);
        const bool qualified=elite&&(!*elite||ComponentUIElite("skills",data));
        if(!qualified)ImGui::TextDisabled("Choose a verified specialization to edit skills.");
        const auto specs=AlterEgo::SkillEdit::EligibleEliteIds(qualified?elite:std::nullopt);
        ComponentNativeSkillBar(data, "skills",
                                qualified?profession:std::string{}, specs, false);
        ComponentNativeSkillBar(data, "aquatic_skills",
                                qualified?profession:std::string{}, specs, false);
        if(const auto inactive=AlterEgo::SkillEdit::ReadInactivePalettes(data))
            RenderInactiveRevenantOrder(*inactive,AlterEgo::SkillEdit::ReadInactiveLegendContext(data),ICON_SIZE);
        else if(data.contains("inactive_rev_skills"))ImGui::TextDisabled("Unrecognized inactive utility order; retained");
    } else if (kind == "relic") {
        bool open=false;
        const bool valid=ComponentCatalogFieldsValid(data,"relic_id","relic_name");
        RenderComponentGearCards(kind,data,{},[&](const std::string&){
            if(valid){open=true;g_ComponentCatalogSearch.clear();}
        },[&](const std::string&){
            RenderComponentCatalogContext(data,"relic_id","relic_name","relic");
        },{});
        if(open)ImGui::OpenPopup("Choose relic##component_relic");
        if(ImGui::IsPopupOpen("Choose relic##component_relic")){
            const auto display=ImGui::GetIO().DisplaySize;
            ImGui::SetNextWindowSize(ImVec2(std::min(360.f,std::max(1.f,display.x-24.f)),std::min(380.f,std::max(1.f,display.y-24.f))),ImGuiCond_Appearing);
        }
        if(ImGui::BeginPopup("Choose relic##component_relic")){
            RenderComponentCatalogPicker(data,"relic_id","relic_name","relic",g_ComponentCatalogSearch,true);
            ImGui::EndPopup();
        }
        if(!valid)ImGui::TextDisabled("Unrecognized imported relic; retained.");
        if (ImGui::TreeNode("##advanced_relic", "Advanced recovery")) {
            ComponentNativeNumber(data, "relic_id", "Relic item ID");
            ComponentNativeText(data, "relic_name", "Relic name");
            ImGui::TreePop();
        }
    } else {
        if(kind=="runes"&&(data.contains("rune_id")||data.contains("rune_name"))&&
           ImGui::TreeNode("##legacy_rune","Legacy shared rune (positions unverified)")){
            ComponentNativeCatalogChoice(data,"rune_id","rune_name","runes");
            if(ImGui::TreeNode("##shared_rune_advanced","Advanced recovery")){
                ComponentNativeNumber(data,"rune_id","Shared rune ID");
                ComponentNativeText(data,"rune_name","Shared rune name");
                ImGui::TreePop();
            }
            ImGui::TreePop();
        }
        if(kind!="infusions"||ComponentNativeInfusionRequirements(data))
            ComponentNativeGear(data,kind,profession);
    }
}


static bool ComponentUIStartEditor(const std::string& mode,
                                   const std::string& kind,
                                   const std::string& id,
                                   const ComponentJson* component) {
    if(AlterEgo::LibraryRuntime::Draft().mode||OtherLibraryEditorOpen()){
        if(APIDefs)APIDefs->GUI_SendAlert("Finish the current Library editor first.");
        return false;
    }
    g_ComponentCloseRequested=false;
    g_ComponentEditorMode = mode;
    g_ComponentEditorRevision = AlterEgo::GW2API::GetBuildLibraryRevision();
    using AlterEgo::Composable::NameOrigin;
    g_ComponentEditorNameOrigin=NameOrigin::Unknown;
    if(component)AlterEgo::Composable::DecodeNameOrigin(*component,g_ComponentEditorNameOrigin);
    if(mode=="create")g_ComponentEditorNameOrigin=NameOrigin::Automatic;
    else if(mode=="duplicate"||mode=="copy_for_loadout")g_ComponentEditorNameOrigin=NameOrigin::Manual;
    g_ComponentEditorInitialNameOrigin=g_ComponentEditorNameOrigin;
    g_ComponentEditorAutoName=AlterEgo::Composable::IsAutomaticName(g_ComponentEditorNameOrigin);
    g_ComponentNameRegenerate=(mode=="create");
    g_ComponentNameRequested=false;
    g_ComponentEditorKind = kind;
    g_ComponentEditorId = id;
    g_ComponentEditorPrivateLoadoutId.clear();
    g_ComponentCatalogSearch.clear();
    g_ComponentStatSearch.clear();
    g_ComponentGearSelectedSlot.clear();
    g_ComponentGearRemovalPending.clear();
    g_ComponentGearOpenRequested=false;g_ComponentSlotOpen=false;g_ComponentSlotDraft={};
    g_ComponentInfusionSlotDraft.reset();g_ComponentInfusionTotalsDraft.reset();
    g_ComponentEditorSaveQueued = false;
    g_ComponentEditorName = component
        ? component->value("name", std::string()) : std::string("New ") + ComponentLabel(kind);
    if (mode == "duplicate") g_ComponentEditorName += " (Copy)";
    if (mode == "copy_for_loadout") g_ComponentEditorName += " (Private)";
    g_ComponentEditorDraft = component && component->contains("data") &&
        component->at("data").is_object()
        ? component->at("data") : ComponentJson::object();
    g_ComponentEditorInitialName=g_ComponentEditorName;
    g_ComponentEditorBaseline=g_ComponentEditorDraft;
    g_ComponentEditorError.clear();
    g_ComponentEditorOpen = true;
    return true;
}
static void ComponentUIStartPrivateEditor(const std::string& loadoutId,
                                           const std::string& kind,
                                           const std::string& componentId,
                                           const ComponentJson* component) {
    if(ComponentUIStartEditor("copy_for_loadout", kind, componentId, component))
        g_ComponentEditorPrivateLoadoutId = loadoutId;
}

static void ComponentUIOpenLibrary(const std::string& kind, const std::string& id);
static bool ComponentUIEditorCanCommit() {
    if(g_ComponentEditorMode!="create" && g_ComponentEditorRevision!=AlterEgo::GW2API::GetBuildLibraryRevision()) {
        g_ComponentEditorError="Library changed. Cancel and reopen this editor before saving.";return false;
    }
    if (AlterEgo::Composable::ComponentNameKey(g_ComponentEditorName).empty()) {
        g_ComponentEditorError = "Give the component a name.";
        return false;
    }
    if (!g_ComponentEditorDraft.is_object()) {
        g_ComponentEditorError = "Component data must be an object.";
        return false;
    }
    if(g_ComponentEditorKind=="base_build"&&!ComponentBaseDraftReady(g_ComponentEditorDraft)){
        g_ComponentEditorError="Choose a profession for this Base Build.";return false;
    }
    if(g_ComponentEditorKind=="skills"&&!ComponentSkillsDraftReady(g_ComponentEditorDraft)){
        g_ComponentEditorError="Choose a profession and specialization compatible with the recorded skills and Loadout owners.";return false;
    }
    if(g_ComponentEditorMode=="edit"&&(g_ComponentEditorKind=="infusions"||g_ComponentEditorKind=="aquatic")){
        AlterEgo::Composable::Document before;
        std::string error;
        if(!AlterEgo::Composable::FromJson(ComponentUISnapshot(),before,error)){
            g_ComponentEditorError="Library changed or is unavailable.";return false;
        }
        auto next=before;
        auto* part=AlterEgo::Composable::Find(next,g_ComponentEditorKind,g_ComponentEditorId);
        if(!part){g_ComponentEditorError="Component is no longer available.";return false;}
        part->data=g_ComponentEditorDraft;
        if(!AlterEgo::Composable::ValidateNoNewInfusionConflicts(before,next,error)){
            g_ComponentEditorError=error;return false;
        }
    }
    return true;
}
// Both name-only actions share a revision-qualified draft and generator.
static std::string ComponentUIRegeneratedName(const std::string& kind,const std::string& id,const ComponentJson& item){
    const auto proposed=AlterEgo::GW2API::SuggestLibraryComponentName(kind,item.at("data"),true);
    AlterEgo::Composable::Document doc;std::string error;
    return AlterEgo::Composable::FromJson(ComponentUISnapshot(),doc,error)?
        AlterEgo::Composable::UniqueComponentName(doc,kind,proposed,id):proposed;
}
static bool ComponentEditorDirty(){
    const bool creating=g_ComponentEditorMode=="create"||g_ComponentEditorMode=="duplicate"||g_ComponentEditorMode=="copy_for_loadout";
    return g_ComponentEditorNameOrigin!=g_ComponentEditorInitialNameOrigin||
        g_ComponentEditorDraft!=g_ComponentEditorBaseline||
        (!g_ComponentEditorAutoName&&g_ComponentEditorName!=g_ComponentEditorInitialName)||
        (!creating&&g_ComponentEditorName!=g_ComponentEditorInitialName)||
        (g_ComponentSlotOpen&&g_ComponentSlotDraft.Changed());
}
static void RenderComponentNameEditor() {
    using API=AlterEgo::GW2API;
    if(!g_ComponentNameTarget.id.empty()){
        const auto* item=ComponentUIFind(ComponentUISnapshot(),g_ComponentNameKind,g_ComponentNameTarget.id);
        const bool valid=g_ComponentNameTarget.Current(API::GetBuildLibraryRevision())&&item;
        using Mode=AlterEgo::UI::NameActionDraft::Mode;
        using Origin=AlterEgo::Composable::NameOrigin;
        std::function<std::string()> generate;
        if(!g_ComponentNameAction.duplicate)generate=[&]{
            return item?ComponentUIRegeneratedName(g_ComponentNameKind,g_ComponentNameTarget.id,*item):g_ComponentNameAction.name;
        };
        AlterEgo::UI::RenderNameAction("Name Component##component_name_action",g_ComponentNameAction,valid,
            g_ComponentNameAction.duplicate?"Create an independent exact copy. Existing references stay with the original.":"Only the name will change.",
            [&](const std::string& name,bool duplicate){
                std::string savedId;
                const bool ok=duplicate?API::DuplicateLoadoutComponent(g_ComponentNameKind,g_ComponentNameTarget.id,name,&savedId,g_ComponentNameTarget.revision):
                    API::RenameLoadoutComponent(g_ComponentNameKind,g_ComponentNameTarget.id,name,g_ComponentNameTarget.revision,
                        g_ComponentNameAction.mode==Mode::Automatic?Origin::Automatic:Origin::Manual);
                if(ok&&duplicate)ComponentUIOpenLibrary(g_ComponentNameKind,savedId);
                if(ok)g_ComponentNameTarget={};
                return ok;
            },generate,ComponentLabel(g_ComponentNameKind));
        if(!g_ComponentNameAction.open)g_ComponentNameTarget={};
    }
}
static void RenderComponentUIEditor() {
    using API=AlterEgo::GW2API;
    if(!g_ComponentEditorOpen)return;
    const auto display=ImGui::GetIO().DisplaySize;
    const ImVec2 maxSize(std::max(1.f,display.x-24.f),std::max(1.f,display.y-24.f));
    // Skills now use compact icon strips; retain resizable workspaces for every category.
    const auto& kind=g_ComponentEditorKind;
    // Initial size targets reflect the full visible graphical editor and
    // shared-owner header. Preserve manual resizing and display bounds.
    const ImVec2 base=kind=="relic"?ImVec2(400,390):kind=="skills"?ImVec2(560,410):
        kind=="pets"||kind=="legends"?ImVec2(520,580):kind=="base_build"?ImVec2(700,700):
        kind=="infusions"?ImVec2(670,690):kind=="weapons"||kind=="sigils"?ImVec2(560,530):
        kind=="aquatic"?ImVec2(560,500):ImVec2(480,620);
    const float scale=std::max(1.f,ImGui::GetFontSize()/13.f);
    const ImVec2 natural(base.x*scale,base.y*scale);
    ImGui::SetNextWindowSize(ImVec2(std::min(natural.x,maxSize.x),std::min(natural.y,maxSize.y)),ImGuiCond_Appearing);
    ImGui::SetNextWindowSizeConstraints(ImVec2(std::min(340.f,maxSize.x),std::min(240.f,maxSize.y)),maxSize);
    bool windowOpen=true;
    const bool childOpen=g_ComponentSlotOpen;
    if (!AlterEgo::UI::BeginEditorWindow("Component editor##ae_components",&windowOpen,childOpen?ImGuiWindowFlags_NoInputs:0)){
        if(!windowOpen)g_ComponentCloseRequested=true;
        ImGui::End();
        RenderComponentSlotEditor(g_ComponentEditorDraft,g_ComponentEditorKind,ComponentNativeProfession(g_ComponentEditorKind,g_ComponentEditorId,g_ComponentEditorDraft));
        return;
    }
    if(childOpen)ImGui::PushItemFlag(ImGuiItemFlags_Disabled,true);

    std::string stanceReviewError;
    const auto stanceReview=ComponentBaseStanceReviewPlan(stanceReviewError);
    const int uses = ComponentUIUsage(ComponentUISnapshot(), g_ComponentEditorKind,g_ComponentEditorId);
    const int effective=ComponentUIEffectiveLoadoutCount(g_ComponentEditorKind,g_ComponentEditorId);
    const bool shared=uses>1||effective>1;
    ImGui::Text("%s - %s", ComponentLabel(g_ComponentEditorKind),
                g_ComponentEditorMode == "edit" ? (shared?"Edit shared data":"Edit") :
                g_ComponentEditorMode == "duplicate" ? "Duplicate & edit" :
                g_ComponentEditorMode == "copy_for_loadout" ? "Edit private copy" :
                "Create");
    if (g_ComponentEditorMode == "edit") {
        if(shared)AlterEgo::UI::WrappedColoredText(ImVec4(.95f,.78f,.40f,1.f),
            "SHARED EDIT: "+std::to_string(uses)+" direct owner(s), "+std::to_string(effective)+
            " affected Loadout(s). Make a private copy for an independent edit.");
        else if(uses==0&&effective==0)ImGui::TextDisabled("Unused");
        else if(effective==1)ImGui::TextDisabled("Used by 1 Loadout");
        else ImGui::TextDisabled("Used by 1 Equipment Set");
        if (uses > 0 && ImGui::TreeNode("Affected Loadouts / equipment sets##component_shared_users")) {
            const auto& snapshot = ComponentUISnapshot();
            if (snapshot.contains("loadouts") && snapshot["loadouts"].is_array())
                for (const auto& loadout : snapshot["loadouts"]) {
                    if (!loadout.is_object() || !loadout.contains("refs") ||
                        !loadout["refs"].is_object()) continue;
                    const auto& refs = loadout["refs"];
                    if (refs.value(g_ComponentEditorKind, std::string()) !=
                        g_ComponentEditorId) continue;
                    const auto meta = loadout.value("metadata", ComponentJson::object());
                    const std::string label = meta.is_object()
                        ? meta.value("name", loadout.value("id", std::string()))
                        : loadout.value("id", std::string());
                    ImGui::BulletText("%s", label.c_str());
                }
            if(snapshot.contains("equipment_sets"))for(const auto& set:snapshot.at("equipment_sets"))
                if(set.at("refs").value(g_ComponentEditorKind,std::string())==g_ComponentEditorId) {
                    ImGui::BulletText("%s (Equipment Set)",set.value("name",std::string()).c_str());
                    for(const auto& l:snapshot.at("loadouts"))if(l.value("equipment_set_id",std::string())==set.value("id",std::string()))
                        ImGui::TextDisabled("  %s (via set)",l.at("metadata").value("name",l.value("id",std::string())).c_str());
                }
            ImGui::TreePop();
        }
    } else if (g_ComponentEditorMode == "copy_for_loadout") {
        AlterEgo::UI::WrappedColoredText(ImVec4(.73f,.92f,.76f,1.f),
            "PRIVATE COPY: Save creates a detached component for one Loadout.");
        ImGui::TextDisabled("Cancel keeps the original shared reference unchanged.");
    } else if (g_ComponentEditorMode == "duplicate") {
        ImGui::TextDisabled("Creates an independent component; the source remains unchanged.");
    } else {
        ImGui::TextDisabled("Components may be reused by multiple Loadouts.");
    }
    if(g_ComponentEditorAutoName&&(g_ComponentNameRegenerate||g_ComponentEditorDraft!=g_ComponentEditorBaseline)){
        const bool changed=!g_ComponentNameRequested||g_ComponentNameRequestedDraft!=g_ComponentEditorDraft;
        g_ComponentEditorName=AlterEgo::GW2API::SuggestLibraryComponentName(g_ComponentEditorKind,g_ComponentEditorDraft,changed);
        if(changed){g_ComponentNameRequestedDraft=g_ComponentEditorDraft;g_ComponentNameRequested=true;}
    }
    ImGui::TextUnformatted("Name");
    ImGui::SetNextItemWidth(-1);
    if (AlterEgo::UI::InputText("##component_name", g_ComponentEditorName)){
        g_ComponentEditorAutoName=false;
        g_ComponentEditorNameOrigin=AlterEgo::Composable::NameOrigin::Manual;
    }
    if (RenderActionButton("Regenerate Name##component_editor")) {
        g_ComponentEditorAutoName=true;g_ComponentNameRegenerate=true;
        g_ComponentEditorNameOrigin=AlterEgo::Composable::NameOrigin::Automatic;
        g_ComponentNameRequested=false;
        g_ComponentEditorName = AlterEgo::GW2API::SuggestLibraryComponentName(
            g_ComponentEditorKind, g_ComponentEditorDraft);
    }
    if(ImGui::GetContentRegionAvail().x>180.f){
        ImGui::SameLine();
        ImGui::TextDisabled(g_ComponentEditorAutoName?"Automatic":
            g_ComponentEditorNameOrigin==AlterEgo::Composable::NameOrigin::Manual?"Custom name":"Existing name");
    }
    // Cache candidate results by draft and committed revision. All match
    // checks use native exact equality and verified profession context.
    {
        using namespace AlterEgo;
        static ComponentJson matchedDraft;
        static std::string matchedKind, matchedId, matchedMode, matchedLoadout, similarName;
        static uint64_t matchedRevision = 0;
        static std::vector<NativeLibrary::Match> matches;
        static Composable::Document matchedDocument;
        const auto revision = GW2API::GetBuildLibraryRevision();
        if (revision != matchedRevision || matchedKind != g_ComponentEditorKind ||
            matchedId != g_ComponentEditorId || matchedMode != g_ComponentEditorMode ||
            matchedLoadout != g_ComponentEditorPrivateLoadoutId ||
            !NativeLibrary::ExactContent(matchedDraft, g_ComponentEditorDraft)) {
            matchedRevision = revision;
            matchedKind = g_ComponentEditorKind;
            matchedId = g_ComponentEditorId;
            matchedMode = g_ComponentEditorMode;
            matchedLoadout = g_ComponentEditorPrivateLoadoutId;
            matchedDraft = g_ComponentEditorDraft;
            matches.clear();
            similarName.clear();
            matchedDocument=Composable::Document{};
            auto& document=matchedDocument;
            std::string error;
            if (!matchedDraft.empty() &&
                Composable::FromJson(ComponentUISnapshot(), document, error)) {
                std::string profession;
                if (matchedMode == "copy_for_loadout") {
                    if (const auto* l = Composable::FindLoadout(document, matchedLoadout))
                        profession = Composable::ProfessionOf(document, *l);
                } else if (matchedKind == "skills") {
                    profession = Composable::StoredSkillsProfession(matchedDraft);
                    if(profession.empty())profession=NativeLibrary::VerifiedSkillsProfession(document, matchedId);
                }
                matches = NativeLibrary::EditIndex(document).Matches(matchedKind, matchedDraft, profession,true);
                matches.erase(std::remove_if(matches.begin(), matches.end(),
                    [&](const auto& m){ return m.id == matchedId; }), matches.end());
                if (matches.empty() && matchedMode == "create") {
                    auto group = document.components.find(matchedKind);
                    if (group != document.components.end())
                        for (const auto& item : group->second)
                            if (!NativeLibrary::ExactContent(item.data, matchedDraft) &&
                                Composable::Semantics::SimilarRequirements(matchedKind, item.data, matchedDraft)) {
                                similarName = item.name; break;
                            }
                }
            }
        }
        auto visibleMatches=matches;
        if(matchedMode=="copy_for_loadout"&&(matchedKind=="skills"||matchedKind=="legends"))
            NativeLibrary::FilterCurrentLoadoutMatches(matchedDocument,
                Composable::FindLoadout(matchedDocument,matchedLoadout),matchedKind,visibleMatches,GW2API::QualifiedEliteId);
        if (!visibleMatches.empty()) {
            ImGui::TextDisabled("Exact existing component%s", visibleMatches.size() == 1 ? "" : "s");
            if (AlterEgo::UI::BeginChild("##component_matches", ImVec2(0, std::min(96.0f,
                    ImGui::GetFrameHeightWithSpacing() * static_cast<float>(visibleMatches.size()) + 4.0f)), false)) {
                for (const auto& match : visibleMatches) {
                    ImGui::PushID(match.id.c_str());
                    const auto* part=ComponentUIFind(ComponentUISnapshot(),matchedKind,match.id);
                    const auto label=part?ComponentUIProfessionName(matchedKind,*part):match.name;
                    ImGui::TextWrapped("%s [%d Loadouts]",label.c_str(),ComponentUIEffectiveLoadoutCount(matchedKind,match.id));
                    if(part)NameOptionContext(part->value("name",match.name));
                    if (g_ComponentEditorMode == "create" || g_ComponentEditorMode == "copy_for_loadout") {
                        // Keep the action below the wrapped identity at narrow widths.
                        if (RenderActionButton("Use Existing##component_editor") && !childOpen && stanceReview.is_array() && ComponentUIEditorCanCommit()) {
                            if (g_ComponentEditorMode == "create") {
                                ComponentUIOpenLibrary(g_ComponentEditorKind, match.id);
                            } else {
                                ComponentUICommand cmd;
                                cmd.type = ComponentUICommand::ReuseEdited;
                                cmd.kind = g_ComponentEditorKind;
                                cmd.component_id = g_ComponentEditorId;
                                cmd.loadout_id = g_ComponentEditorPrivateLoadoutId;
                                cmd.candidate_id = match.id;
                                cmd.data = g_ComponentEditorDraft;
                                cmd.expected_revision = g_ComponentEditorRevision;
                                cmd.reviewedBaseStances=stanceReview;
                                g_ComponentCommand = std::move(cmd);
                                g_ComponentEditorSaveQueued = true;
                            }
                            g_ComponentEditorOpen = false;
                            ImGui::PopID();
                            ImGui::EndChild();
                            ImGui::End();
                            return;
                        }
                    }
                    ImGui::PopID();
                }
            }
            ImGui::EndChild();
            if (g_ComponentEditorMode == "edit")
                AlterEgo::UI::WrappedColoredText(ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),"Save keeps this component independent. Consolidate explicitly after saving.");
            else if (g_ComponentEditorMode == "duplicate" || g_ComponentEditorMode == "copy_for_loadout")
                AlterEgo::UI::WrappedColoredText(ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),"Save creates a separate component instead of reusing a match.");
        } else if (!similarName.empty()) {
            ImGui::TextDisabled("Similar functional totals: %s", similarName.c_str());
            if (ImGui::IsItemHovered())
                AlterEgo::UI::Hint("Exact saved fields differ. Both records remain independent.");
        }
    }
    const bool editorStale=g_ComponentEditorMode!="create"&&g_ComponentEditorRevision!=AlterEgo::GW2API::GetBuildLibraryRevision();
    const std::string footerError=editorStale?"Library changed. Cancel and reopen this editor before saving.":g_ComponentEditorError;
    {
        ImGui::Separator();
        AlterEgo::UI::BeginChild("##component_native_editor", ImVec2(0,-AlterEgo::UI::ActionFooterReserve("Save","Cancel",g_ComponentEditorSaveQueued,footerError.c_str())), false);
        RenderComponentNativeEditor(g_ComponentEditorKind, g_ComponentEditorId,
                                    g_ComponentEditorDraft);
        RenderComponentContextImpact(stanceReview,stanceReviewError);
        ImGui::EndChild();
    }
    const bool creating=g_ComponentEditorMode=="create"||g_ComponentEditorMode=="duplicate"||g_ComponentEditorMode=="copy_for_loadout";
    const bool dirty=ComponentEditorDirty();
    const bool named=!AlterEgo::Composable::ComponentNameKey(g_ComponentEditorName).empty();
    const bool skillReady=(g_ComponentEditorKind!="skills"||ComponentSkillsDraftReady(g_ComponentEditorDraft))&&
        (g_ComponentEditorKind!="base_build"||ComponentBaseDraftReady(g_ComponentEditorDraft));
    const bool canSave=AlterEgo::EditorLifecycle::CanSave(!childOpen&&!editorStale&&named&&g_ComponentEditorDraft.is_object()&&skillReady&&stanceReview.is_array(),dirty,creating,g_ComponentEditorSaveQueued);
    const auto editAction=AlterEgo::UI::SaveCancel("component_editor",canSave,"Save",
        editorStale?"Library changed. Cancel and reopen.":!named?"Enter a component name.":!skillReady?"Choose a profession compatible with the recorded component and owners.":"No changes to save.",
        g_ComponentEditorSaveQueued,footerError.c_str());
    if (editAction==AlterEgo::UI::EditAction::Save) {
        if (ComponentUIEditorCanCommit()) {
            ComponentUICommand cmd;
            cmd.kind = g_ComponentEditorKind;
            cmd.expected_revision = g_ComponentEditorMode=="create" ? 0 : g_ComponentEditorRevision;
            cmd.component_id = g_ComponentEditorId;
            cmd.name = g_ComponentEditorName;
            cmd.nameOrigin=g_ComponentEditorNameOrigin;
            cmd.generateName=g_ComponentEditorAutoName;
            cmd.reviewedBaseStances=stanceReview;
            if (g_ComponentEditorMode == "copy_for_loadout") {
                cmd.type = ComponentUICommand::CopyEditedForLoadout;
                cmd.loadout_id = g_ComponentEditorPrivateLoadoutId;
                cmd.data = g_ComponentEditorDraft;
            } else if (g_ComponentEditorMode == "create" ||
                g_ComponentEditorMode == "duplicate") {
                cmd.type = ComponentUICommand::Create;
                cmd.data = g_ComponentEditorDraft;
            } else {
                cmd.type = ComponentUICommand::EditShared;
                cmd.data = g_ComponentEditorDraft;
            }
            g_ComponentCommand = std::move(cmd);
            g_ComponentEditorSaveQueued = true;
            g_ComponentEditorOpen = false;
        }
    }
    if(childOpen)ImGui::PopItemFlag();
    const bool closeRequested=!childOpen&&(!windowOpen||g_ComponentCloseRequested||editAction==AlterEgo::UI::EditAction::Cancel||AlterEgo::UI::EditorEscape());
    g_ComponentCloseRequested=false;
    if(g_ComponentEditorOpen&&AlterEgo::UI::DiscardRequested("Discard component changes?",closeRequested,dirty,g_ComponentEditorSaveQueued)){
        g_ComponentEditorOpen=false;g_ComponentSlotOpen=false;
    }
    ImGui::End();
    if(g_ComponentEditorOpen&&g_ComponentSlotOpen)
        RenderComponentSlotEditor(g_ComponentEditorDraft,g_ComponentEditorKind,ComponentNativeProfession(g_ComponentEditorKind,g_ComponentEditorId,g_ComponentEditorDraft));
}
static bool ComponentUICompatible(const ComponentJson& doc,
                                  const ComponentJson& target,
                                  const std::string& kind,
                                  const ComponentJson& candidate,const AlterEgo::SavedBuild* draft=nullptr) {
    // Restrict cross-profession Build and Skills selection using the same
    // persisted or legacy owner evidence as the native assignment guard.
    const auto& refs = target["refs"];
    auto current = refs.find("base_build");
    if (current == refs.end() || !current->is_string()) return true;
    const auto* base = ComponentUIFind(doc, "base_build", current->get<std::string>());
    if (!base || !base->contains("data")) return true;
    const std::string profession =
        (*base)["data"].value("profession", std::string());
    if(!AlterEgo::Composable::KindApplies(kind,profession))return false;
    if(AlterEgo::Composable::IsCompanionKind(kind)){
        if(kind!="legends")return true;
        const auto* part=AlterEgo::Composable::Find(g_ComponentReferenceGraph,kind,candidate.value("id",std::string()));
        if(!part)return false;
        auto destination=base->at("data");
        if(draft)destination["specializations"]=AlterEgo::GW2API::EditorBuildSnapshot(*draft).value("specializations",ComponentJson::array());
        return AlterEgo::Composable::StancesReferenceAllowed(g_ComponentReferenceGraph,*part,destination,
            AlterEgo::GW2API::RevenantEliteContext,[](uint32_t id){return CanonicalCompanionIdentity(true,id);});
    }
    if (profession.empty()) return true;
    if (kind == "base_build")
        return candidate.contains("data") &&
               candidate["data"].value("profession", std::string()) == profession;
    if (kind != "skills") return true;
    const auto owner=g_ComponentSkillOwners.find(candidate.value("id",std::string()));
    if(owner==g_ComponentSkillOwners.end()||owner->second.conflict||owner->second.incomplete||owner->second.profession!=profession)return false;
    const auto elite=draft?AlterEgo::GW2API::QualifiedEliteId(draft->profession,
        {draft->specializations[0].spec_id,draft->specializations[1].spec_id,draft->specializations[2].spec_id}):
        AlterEgo::Composable::BaseElite(base->at("data"),AlterEgo::GW2API::QualifiedEliteId);
    if(!elite||AlterEgo::Composable::StoredSkillsElite(candidate.at("data"))!=elite)return false;
    if(profession=="Revenant"){
        auto projected=ComponentUIRevenantContext(doc,refs,kind,&candidate.at("data"));
        if(draft){
            projected["specializations"]=AlterEgo::GW2API::EditorBuildSnapshot(*draft).value("specializations",ComponentJson::array());
            const auto currentLegend=AlterEgo::LibraryRuntime::Draft().refs.find("legends");
            if(refs.value("legends",std::string())==(currentLegend==AlterEgo::LibraryRuntime::Draft().refs.end()?std::string{}:currentLegend->second))
                projected["legend_codes"]=draft->CompanionPayload(true);
        }
        if(AlterEgo::SkillEdit::HasDifferentRecordedPaletteContext(candidate.at("data"),
                projected.value("legend_codes",ComponentJson::array()),
                AlterEgo::SkillEdit::ThirdSpecialization(projected)))return false;
    }
    return true;
}

static void ComponentUIOpenLibrary(const std::string& kind, const std::string& id) {
    if(AlterEgo::LibraryRuntime::Draft().mode){if(APIDefs)APIDefs->GUI_SendAlert("Finish the current Loadout edit first.");return;}
    MarkNavigation();
    g_ComponentKindFilters.clear();
    if(AlterEgo::GroupBrowse::Reveal(Browse().collapsedKinds,kind,true))SaveSession();
    g_ComponentPendingKind=-1;
    g_ComponentSelectedKind = kind;
    g_ComponentSelectedId = id;
    g_ComponentRevealId=AlterEgo::GroupBrowse::PathKey({kind,id});
    g_ComponentSearch.clear();g_ComponentUnusedOnly=false;
    Browse().collection = 2;
}

static void PastePortableLoadout() {
    {
        const char* clipboard = ImGui::GetClipboardText();
        if (!clipboard || !*clipboard) {
            if (APIDefs) APIDefs->GUI_SendAlert("Clipboard is empty.");
        } else {
            try {
                const ComponentJson incoming = AlterEgo::Untrusted::ParseClipboard(clipboard);
                if (!incoming.is_object() ||
                    incoming.value("format", std::string()) !=
                        AlterEgo::Composable::kPortableLoadoutFormat) {
                    if (APIDefs) APIDefs->GUI_SendAlert(
                        "Clipboard is not an Alter Ego portable Loadout.");
                } else {
                    g_ComponentCommand = {ComponentUICommand::ImportPortableLoadout,
                        "", "", "", "", incoming};
                }
            } catch (...) {
                if (APIDefs) APIDefs->GUI_SendAlert("Invalid clipboard JSON.");
            }
        }
    }

}

static void CopyPortableLoadout(const std::string& loadoutId) {
    const auto& doc = ComponentUISnapshot();
        AlterEgo::Composable::Document current;
        std::string error;
        ComponentJson packet;
        if (AlterEgo::Composable::FromJson(doc, current, error) &&
            AlterEgo::Composable::ExportPortableLoadout(current, loadoutId,
                                                       packet, error)) {
            const std::string text = packet.dump(2);
            CopyToClipboard(text);
            if (APIDefs) APIDefs->GUI_SendAlert(
                "Portable Loadout copied with all referenced components.");
        } else if (APIDefs) APIDefs->GUI_SendAlert(
            "Could not export portable Loadout.");
}

static const ComponentJson* ComponentUIFindSet(const ComponentJson& doc,const std::string& id) {
    if(!id.empty()&&doc.contains("equipment_sets"))
        for(const auto& s:doc.at("equipment_sets"))if(s.value("id",std::string())==id)return &s;
    return nullptr;
}
static ReferenceMap ComponentUIRefs(const ComponentJson& owner) {
    return owner.at("refs").get<ReferenceMap>();
}
static std::string ComponentUIRef(const ReferenceMap& refs,const std::string& kind) {
    const auto it=refs.find(kind);return it==refs.end()?std::string():it->second;
}
static std::string ComponentUIRefName(const ComponentJson& doc,const std::string& kind,const std::string& id,const char* empty="Not set") {
    if(id.empty())return empty;
    const auto* part=ComponentUIFind(doc,kind,id);
    return part?ComponentUIProfessionName(kind,*part):"(missing)";
}
static bool BeginReferenceEditor(const ComponentJson& owner,bool isSet) {
    const bool parent=AlterEgo::LibraryRuntime::Draft().mode&&!isSet&&AlterEgo::LibraryRuntime::Draft().refsReady&&owner.value("id",std::string())==AlterEgo::LibraryRuntime::Draft().draftId;
    if(OtherLibraryEditorOpen()||(AlterEgo::LibraryRuntime::Draft().mode&&!parent)||AlterEgo::LibraryRuntime::Draft().gearDialogOpen){
        if(APIDefs)APIDefs->GUI_SendAlert("Finish the current Library editor first.");
        return false;
    }
    auto& e=g_ReferenceEditor;e={};
    e.open=true;e.isSet=isSet;e.revision=AlterEgo::GW2API::GetBuildLibraryRevision();
    e.id=owner.value("id",std::string());e.refs=e.originalRefs=ComponentUIRefs(owner);
    if(isSet)e.name=e.originalName=owner.value("name",e.id);
    else {
        e.name=owner.at("metadata").value("name",e.id);
        e.setId=e.originalSet=owner.value("equipment_set_id",std::string());
        e.fashionId=e.originalFashion=owner.value("fashion_id",std::string());
        if(AlterEgo::LibraryRuntime::Draft().mode&&AlterEgo::LibraryRuntime::Draft().refsReady&&e.id==AlterEgo::LibraryRuntime::Draft().draftId){
            e.parentDraft=true;e.revision=AlterEgo::LibraryRuntime::Draft().draftRevision;
            e.refs=e.originalRefs=AlterEgo::LibraryRuntime::Draft().refs;e.inherited=e.originalInherited=AlterEgo::LibraryRuntime::Draft().inheritedRefs;
            e.setId=e.originalSet=AlterEgo::LibraryRuntime::Draft().setId;
            e.fashionId=e.originalFashion=AlterEgo::LibraryRuntime::Draft().fashionId;
        }
    }
    return true;
}
static void BeginNewEquipmentSet(){
    if(LibraryDraftOpen()){if(APIDefs)APIDefs->GUI_SendAlert("Finish the current Library editor first.");return;}
    auto& e=g_ReferenceEditor;e={};
    e.open=true;e.isSet=true;e.newSet=true;
    e.revision=AlterEgo::GW2API::GetBuildLibraryRevision();
}
static void SelectDraftEquipmentSet(ReferenceEditorDraft& e,const ComponentJson& doc,const std::string& id) {
    if(e.setId==id)return;
    if(const auto* old=ComponentUIFindSet(doc,e.setId))
        for(const auto& [kind,ref]:ComponentUIRefs(*old)){
            const auto replacement=e.inherited.find(kind);
            e.refs[kind]=replacement==e.inherited.end()?ref:replacement->second;
        }
    e.inherited.clear();
    if(const auto* next=ComponentUIFindSet(doc,id))
        for(const auto& [kind,ref]:ComponentUIRefs(*next))e.refs.erase(kind);
    e.setId=id;e.confirmed=false;
}
static void DraftSelectEquipmentSet(const ComponentJson& doc,const std::string& id){SelectDraftEquipmentSet(g_ReferenceEditor,doc,id);}
static void RenderReferenceGroupLabel(const char* label) {
    ImGui::Spacing();ImGui::TextUnformatted(label);ImGui::Separator();
}
static void ComponentRowMenu(const ComponentJson& doc,const std::string& kind,const ComponentJson& item,bool reference=false,bool mutableActions=true);
static void ReferenceComponentActions(const ComponentJson& doc,const std::string& kind,const std::string& id,bool mutableActions){
    if(const auto* part=ComponentUIFind(doc,kind,id))
        if(ImGui::BeginPopupContextItem("##ref_actions")){
            ComponentRowMenu(doc,kind,*part,true,mutableActions);
            ImGui::EndPopup();
        }
}
static void RenderReferenceValue(const ComponentJson& doc,const std::string& kind,const std::string& id,bool inherited,bool mutableActions,const char* empty="Not set",bool frameAligned=false){
    const auto name=ComponentUIRefName(doc,kind,id,empty);
    const auto* part=ComponentUIFind(doc,kind,id);
    const bool exists=part!=nullptr;
    const auto profession=part?ComponentUIProfession(kind,part->at("data"),id):std::string{};
    const auto elite=part?ComponentUIElite(kind,part->at("data")):nullptr;
    auto* icon=profession.empty()?nullptr:AlterEgo::IconManager::GetIcon(elite?IdentityEliteIcon(elite):GetProfessionIconId(profession));
    const char* hint=inherited?"From Equipment Set. Right-click for actions.":"Right-click for actions.";
    if(AlterEgo::UI::ReferencePreviewRow("##reference",ComponentLabel(kind),name,inherited&&exists,hint,exists,frameAligned,
        icon&&icon->Resource?icon->Resource:nullptr,profession.empty()?0:ImGui::ColorConvertFloat4ToU32(GetProfessionColor(profession)))&&mutableActions)
        RequestLibraryRecord(2,id,kind);
    if(!exists)return;
    ReferenceComponentActions(doc,kind,id,mutableActions);
}
static bool RenderReferencePicker(const ComponentJson& doc,const ComponentJson* loadout,
    const std::string& kind,ReferenceMap& refs,bool allowOmit,bool inherited=false,bool parentDraft=false) {
    const auto ref=ComponentUIRef(refs,kind);
    auto label=(inherited?std::string("[Linked] "):std::string{})+ComponentUIRefName(doc,kind,ref,allowOmit?"Not included":"Not set");
    const auto* previewDraft=parentDraft&&loadout&&loadout->at("refs").value("base_build",std::string())==
        ComponentUIRef(AlterEgo::LibraryRuntime::Draft().refs,"base_build")?&AlterEgo::LibraryRuntime::Draft().draft:nullptr;
    bool showDraftIdentity=false;
    if((kind=="skills"||kind=="legends")&&loadout&&!ref.empty()){
        const auto* selected=ComponentUIFind(doc,kind,ref);
        const auto* draft=parentDraft&&loadout->at("refs").value("base_build",std::string())==
            ComponentUIRef(AlterEgo::LibraryRuntime::Draft().refs,"base_build")?&AlterEgo::LibraryRuntime::Draft().draft:nullptr;
        if(selected&&!ComponentUICompatible(doc,*loadout,kind,*selected,draft)){
            const auto elite=draft?AlterEgo::GW2API::QualifiedEliteId(draft->profession,
                {draft->specializations[0].spec_id,draft->specializations[1].spec_id,draft->specializations[2].spec_id}):std::nullopt;
            if(kind=="skills"&&draft&&draft->profession!="Revenant"&&elite&&
                ref==ComponentUIRef(AlterEgo::LibraryRuntime::Draft().refs,"skills")){
                // The selected source remains intact; the aggregate draft
                // already contains the pruned bar that will be requalified.
                const auto spec=*elite?AlterEgo::GW2API::GetSpecInfo(*elite):nullptr;
                label="Draft Skills ["+(spec?spec->name:draft->profession+" / Core")+"] (private on Save)";
                showDraftIdentity=true;
            }else if(kind=="legends"&&draft&&draft->profession=="Revenant"&&elite&&ref==ComponentUIRef(AlterEgo::LibraryRuntime::Draft().refs,"legends")&&
                !AlterEgo::NativeLibrary::ExactContent(AlterEgo::SkillEdit::StancePayload(AlterEgo::GW2API::EditorBuildSnapshot(*draft)),selected->at("data"))){
                label="Draft Stances (review on Save)";
                showDraftIdentity=true;
            }else label="Replacement required: "+label;
        }
    }
    bool changed=false;
    const auto* selectedPart=ComponentUIFind(doc,kind,ref);
    const auto profession=selectedPart?ComponentUIProfession(kind,selectedPart->at("data"),ref):std::string{};
    const auto elite=showDraftIdentity&&previewDraft?SavedBuildIdentityElite(*previewDraft):
        selectedPart?ComponentUIElite(kind,selectedPart->at("data")):nullptr;
    ImGui::SetNextItemWidth(-1);
    if(BeginProfessionIdentityCombo("##ref",label,profession,IdentityEliteIcon(elite))){
        if(allowOmit&&AlterEgo::UI::SelectableOption("Not included",ref.empty())&&!ref.empty()){
            refs.erase(kind);changed=true;
        }
        const auto group=doc.at("components").find(kind);
        if(group!=doc.at("components").end())for(const auto& part:*group){
            const auto* draft=parentDraft&&loadout&&loadout->at("refs").value("base_build",std::string())==
                ComponentUIRef(AlterEgo::LibraryRuntime::Draft().refs,"base_build")?&AlterEgo::LibraryRuntime::Draft().draft:nullptr;
            if(loadout&&!ComponentUICompatible(doc,*loadout,kind,part,draft))continue;
            const auto id=part.value("id",std::string());
            ImGui::PushID(id.c_str());
            const bool clicked=ComponentUISelectable(kind,part,"["+std::to_string(ComponentUIEffectiveLoadoutCount(kind,id))+"]","##"+id,id==ref,true);
            AlterEgo::UI::EntityContext("##entity_option_actions",[&]{ComponentRowMenu(doc,kind,part,true,false);});
            if(clicked&&id!=ref){
                refs[kind]=id;changed=true;
            }
            if(loadout&&AlterEgo::Composable::IsRevenantContextKind(kind)&&part.contains("data")&&ImGui::IsItemHovered()){
                auto projected=ComponentUIRevenantContext(doc,loadout->at("refs"),kind,&part.at("data"));
                if(draft&&kind!="base_build")projected["specializations"]=AlterEgo::GW2API::EditorBuildSnapshot(*draft).value("specializations",ComponentJson::array());
                if(draft&&kind!="legends"&&loadout->at("refs").value("legends",std::string())==ComponentUIRef(AlterEgo::LibraryRuntime::Draft().refs,"legends")){
                    const auto current=RevenantTypedContext(*draft,draft->CompanionSlots(true));
                    for(auto it=current.begin();it!=current.end();++it)
                        if(AlterEgo::Composable::RootFieldOwner(it.key(),current)=="legends")projected[it.key()]=it.value();
                }
                const auto warnings=AlterEgo::GW2API::RevenantContextWarnings(projected);
                if(!warnings.empty()){
                    std::string detail;for(const auto& warning:warnings){if(!detail.empty())detail+="\n";detail+=warning;}
                    AlterEgo::UI::DetailTooltip("Context warning",detail.c_str());
                }
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }else if(!ref.empty()){
        ImGui::PushID(ref.c_str());AlterEgo::UI::EntityContext("##ref_actions",[&]{
            if(const auto* part=ComponentUIFind(doc,kind,ref))ComponentRowMenu(doc,kind,*part,true,false);
            if(allowOmit){ImGui::Separator();if(AlterEgo::UI::MenuAction("Not Included",AlterEgo::UI::MenuIcon::Detach)){refs.erase(kind);changed=true;}}
        });ImGui::PopID();
    }
    return changed;
}
static std::string ComponentUIFashionName(const std::string& id){
    if(id.empty())return "None";
    for(const auto& look:FashionController().Looks())if(look.id==id)return look.name;
    return "(missing saved appearance)";
}
static constexpr int kEquipmentReferenceOrder[]={2,4,6,5,3,8,7,9};
static constexpr int kBuildReferenceOrder[]={0,1,10,11};
static void ReferenceTableColumns(){
    ImGui::TableSetupColumn("Category",ImGuiTableColumnFlags_WidthFixed,116.f);
    ImGui::TableSetupColumn("Selection",ImGuiTableColumnFlags_WidthStretch);
}
static void ReferenceLabel(const char* label){
    ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);
    ImGui::AlignTextToFramePadding();ImGui::TextUnformatted(label);
    ImGui::TableSetColumnIndex(1);
}
static void RenderEditableReferenceRows(const ComponentJson& doc,const ComponentJson* owner,ReferenceEditorDraft& e,const int* kinds,int count,bool locked=false){
    const auto* linked=e.isSet?nullptr:ComponentUIFindSet(doc,e.setId);
    ComponentJson candidate=owner?*owner:ComponentJson::object();
    for(int j=0;j<count;++j){
        const std::string kind=kComponentKinds[kinds[j]].kind;
        if(AlterEgo::Composable::IsCompanionKind(kind)){
            const auto* base=ComponentUIFind(doc,"base_build",ComponentUIRef(e.refs,"base_build"));
            if(!base||!AlterEgo::Composable::KindApplies(kind,base->at("data").value("profession",std::string())))continue;
        }
        ImGui::PushID(kind.c_str());
        if(linked&&linked->at("refs").contains(kind)){
            const auto original=linked->at("refs").value(kind,std::string());
            if(locked){
                const auto staged=e.inherited.find(kind);
                RenderReferenceValue(doc,kind,staged==e.inherited.end()?original:staged->second,true,false,"Not set",true);
            }else if(e.parentDraft){
                ReferenceLabel(ComponentLabel(kind));
                const auto staged=e.inherited.find(kind);
                ReferenceMap selection{{kind,staged==e.inherited.end()?original:staged->second}};
                candidate["refs"]=e.refs;
                if(RenderReferencePicker(doc,&candidate,kind,selection,false,true)){
                    if(selection.at(kind)==original)e.inherited.erase(kind);
                    else e.inherited[kind]=selection.at(kind);
                    e.confirmed=false;
                }
            }else RenderReferenceValue(doc,kind,original,true,false);
        }else if(locked){
            RenderReferenceValue(doc,kind,ComponentUIRef(e.refs,kind),false,false,
                e.isSet||AlterEgo::Composable::IsCompanionKind(kind)?"Not included":"Not set",true);
        }else{
            ReferenceLabel(ComponentLabel(kind));
            candidate["refs"]=e.refs;
            if(RenderReferencePicker(doc,e.isSet?nullptr:&candidate,kind,e.refs,e.isSet||AlterEgo::Composable::IsCompanionKind(kind),false,e.parentDraft))e.confirmed=false;
        }
        ImGui::PopID();
    }
}
static void RenderSetReferencePicker(const ComponentJson& doc,ReferenceEditorDraft& e){
    const auto* linked=ComponentUIFindSet(doc,e.setId);
    const auto label=linked?linked->value("name",e.setId):std::string("Independent components");
    ImGui::SetNextItemWidth(-1);
    if(AlterEgo::UI::BeginCombo("##draft_set",label.c_str())){
        if(AlterEgo::UI::SelectableOption("Independent components",e.setId.empty()))SelectDraftEquipmentSet(e,doc,"");
        if(doc.contains("equipment_sets"))for(const auto& set:doc.at("equipment_sets")){
            const auto id=set.value("id",std::string());
            ImGui::PushID(id.c_str());
            if(AlterEgo::UI::EntityOption((set.value("name",id)+"##"+id).c_str(),id==e.setId,[&]{CopyNameMenuItem(set.value("name",std::string{}),"Copy Name",true);}))SelectDraftEquipmentSet(e,doc,id);
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }else if(linked){ImGui::PushID(e.setId.c_str());AlterEgo::UI::EntityContext("##set_ref_copy",[&]{CopyNameMenuItem(label,"Copy Name",true);ImGui::Separator();if(AlterEgo::UI::MenuAction("Detach Set",AlterEgo::UI::MenuIcon::Detach))SelectDraftEquipmentSet(e,doc,"");});ImGui::PopID();}
}
static void RenderFashionReferencePicker(ReferenceEditorDraft& e){
    ImGui::SetNextItemWidth(-1);
    if(AlterEgo::UI::BeginCombo("##draft_fashion",ComponentUIFashionName(e.fashionId).c_str())){
        if(AlterEgo::UI::SelectableOption("None",e.fashionId.empty()))e.fashionId.clear();
        for(const auto& look:FashionController().Looks()){
            ImGui::PushID(look.id.c_str());
            if(AlterEgo::UI::EntityOption((look.name+"##"+look.id).c_str(),look.id==e.fashionId,[&]{FashionController().RenderFashionClipboardActions(look);}))e.fashionId=look.id;
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }else if(!e.fashionId.empty()){
        ImGui::PushID(e.fashionId.c_str());AlterEgo::UI::EntityContext("##fashion_ref_copy",[&]{for(const auto& look:FashionController().Looks())if(look.id==e.fashionId){FashionController().RenderFashionClipboardActions(look);break;}ImGui::Separator();if(AlterEgo::UI::MenuAction("None",AlterEgo::UI::MenuIcon::Detach))e.fashionId.clear();});ImGui::PopID();
    }
}
static void RenderEditableReferences(const ComponentJson& doc,const ComponentJson* owner,ReferenceEditorDraft& e,bool locked=false){
    if(!e.isSet){
        RenderReferenceGroupLabel("Build");
        if(ImGui::BeginTable("##draft_build",2,ImGuiTableFlags_SizingStretchProp)){
            ReferenceTableColumns();RenderEditableReferenceRows(doc,owner,e,kBuildReferenceOrder,IM_ARRAYSIZE(kBuildReferenceOrder),locked);ImGui::EndTable();
        }
    }
    RenderReferenceGroupLabel("Equipment");
    if(ImGui::BeginTable("##draft_equipment",2,ImGuiTableFlags_SizingStretchProp)){
        ReferenceTableColumns();
        if(!e.isSet){
            if(locked){
                const auto* set=ComponentUIFindSet(doc,e.setId);
                AlterEgo::UI::ReferencePreviewRow("##locked_set","Equipment Set",set?set->value("name",e.setId):"Independent components",false,nullptr,false,true);
            }else{ReferenceLabel("Equipment Set");RenderSetReferencePicker(doc,e);}
        }
        RenderEditableReferenceRows(doc,owner,e,kEquipmentReferenceOrder,IM_ARRAYSIZE(kEquipmentReferenceOrder),locked);
        if(!e.isSet){
            if(locked)AlterEgo::UI::ReferencePreviewRow("##locked_fashion","Fashion",ComponentUIFashionName(e.fashionId),false,nullptr,false,true);
            else{ReferenceLabel("Fashion");RenderFashionReferencePicker(e);}
        }
        ImGui::EndTable();
    }
}
static bool ApplyParentReferenceDraft(ReferenceEditorDraft& e){
    if(!AlterEgo::LibraryRuntime::Draft().mode||!AlterEgo::LibraryRuntime::Draft().refsReady||e.id!=AlterEgo::LibraryRuntime::Draft().draftId||AlterEgo::LibraryRuntime::Draft().gearDialogOpen){
        e.error="Parent Loadout draft is unavailable. Close gear editing first.";return false;
    }
    unsigned cleared=0;
    if(!AlterEgo::GW2API::RebaseLoadoutDraft(AlterEgo::LibraryRuntime::Draft().draft,AlterEgo::LibraryRuntime::Draft().setId,AlterEgo::LibraryRuntime::Draft().fashionId,AlterEgo::LibraryRuntime::Draft().refs,e.setId,e.fashionId,e.refs,e.revision,e.error,AlterEgo::LibraryRuntime::Draft().inheritedRefs,e.inherited,&cleared,&AlterEgo::LibraryRuntime::Draft().automaticSkillPruning))return false;
    if(cleared&&APIDefs)APIDefs->GUI_SendAlert("Incompatible skills cleared from the Loadout draft. Choose replacements.");
    AlterEgo::LibraryRuntime::Draft().refs=e.refs;AlterEgo::LibraryRuntime::Draft().inheritedRefs=e.inherited;AlterEgo::LibraryRuntime::Draft().setId=e.setId;AlterEgo::LibraryRuntime::Draft().fashionId=e.fashionId;
    AlterEgo::LibraryRuntime::Draft().infusionSlotDraft.reset();AlterEgo::LibraryRuntime::Draft().infusionTotalsDraft.reset();
    AlterEgo::LibraryRuntime::Draft().sharedKinds.clear();AlterEgo::LibraryRuntime::Draft().sharedReferenceKinds.clear();Browse().detailsFetched=false;MarkEditDirty();return true;
}
static bool ReferenceEditorDirty(const ReferenceEditorDraft& e){
    return e.refs!=e.originalRefs||e.inherited!=e.originalInherited||(e.isSet?e.name!=e.originalName:e.setId!=e.originalSet||e.fashionId!=e.originalFashion);
}
static void RenderReferenceEditor(){
    using namespace AlterEgo;
    auto& e=g_ReferenceEditor;
    if(!e.open)return;
    const char* popup=e.newSet?"New Equipment Set###ae_reference_editor":e.isSet?"Edit Equipment Set###ae_reference_editor":"Edit Loadout Components###ae_reference_editor";
    UI::ContentSizedWindow(580.f);
    bool windowOpen=true;
    if(!UI::BeginEditorWindow(popup,&windowOpen,ImGuiWindowFlags_AlwaysAutoResize)){
        if(!windowOpen)e.closeRequested=true;
        ImGui::End();return;
    }
    const auto& doc=ComponentUISnapshot();
    const auto* owner=e.isSet?ComponentUIFindSet(doc,e.id):ComponentUIFindLoadout(doc,e.id);
    const bool stale=e.revision!=GW2API::GetBuildLibraryRevision()||(!e.newSet&&!owner);
    if(!e.isSet)ImGui::TextWrapped("%s",e.name.c_str());
    if(stale)ImGui::TextWrapped("Library changed. Cancel and reopen to avoid overwriting newer changes.");
    if(e.isSet){ImGui::SetNextItemWidth(-1);UI::InputText("Name",e.name);}
    if((owner||e.newSet)&&doc.contains("components"))RenderEditableReferences(doc,owner,e);
    if(!e.isSet)RenderRevenantContextWarnings(ComponentUIRevenantContext(doc,ComponentJson(e.refs)));
    int users=0;bool adding=false;
    if(e.isSet&&owner){
        for(const auto& l:doc.at("loadouts"))if(l.value("equipment_set_id",std::string())==e.id)++users;
        for(const auto& [kind,id]:e.refs)if(!e.originalRefs.count(kind))adding=true;
        ImGui::Spacing();ImGui::TextWrapped("Save changes the shared set for %d linked Loadout(s). Removing a category preserves its previous selection on each Loadout.",users);
        if(adding&&users)ImGui::Checkbox("Replace independent selections in linked Loadouts",&e.confirmed);
    }
    const bool dirty=ReferenceEditorDirty(e);
    const bool valid=!stale&&dirty&&(!e.isSet||(!e.refs.empty()&&!Composable::ComponentNameKey(e.name).empty()&&(!adding||!users||e.confirmed)));
    if(e.isSet&&e.refs.empty())ImGui::TextDisabled("Include at least one equipment category.");
    if(e.parentDraft)ImGui::TextWrapped("Apply stages selections in the Loadout draft. The top Save commits all changes; Cancel discards them.");
    else if(!e.isSet&&ComponentUIRef(e.refs,"base_build")!=ComponentUIRef(e.originalRefs,"base_build"))
        ImGui::TextWrapped("Changing Base Build clears verified incompatible skills and privately replaces Skills when necessary. Existing saved Skills are preserved.");
    const auto action=UI::SaveCancel("reference_editor",valid,e.parentDraft?"Apply":"Save",
        stale?"Library changed. Cancel and reopen.":!dirty?"No changes to save.":!e.refs.size()&&e.isSet?"Include an equipment category.":"Review the required fields and shared replacement consent.",
        e.queued,e.error.c_str());
    if(action==UI::EditAction::Save){
        if(e.parentDraft){
            if(ApplyParentReferenceDraft(e))e.open=false;
        }else{
            g_ComponentCommand={e.newSet?ComponentUICommand::CreateSet:e.isSet?ComponentUICommand::SaveSetDraft:ComponentUICommand::SaveReferences,e.id,"",e.setId,e.name,
                ComponentJson{{"refs",e.refs},{"fashion",e.fashionId}},e.revision};
            e.queued=true;e.open=false;
        }
    }
    const bool closeRequested=!windowOpen||e.closeRequested||action==UI::EditAction::Cancel||UI::EditorEscape();e.closeRequested=false;
    if(e.open&&UI::DiscardRequested("Discard reference changes?",closeRequested,dirty,e.queued))e={};
    ImGui::End();
}
// Read-only references share the same menu/action dispatcher as the Components collection.
static void RenderReferencePreviewRow(const ComponentJson& doc,const std::string& kind,const std::string& ref,
    const std::string&,bool inherited,bool actions,const char* empty="Not set"){
    ImGui::PushID(kind.c_str());
    RenderReferenceValue(doc,kind,ref,inherited,actions,empty);
    ImGui::PopID();
}
static void RenderLoadoutComponentSelectors(const std::string& loadoutId) {
    using namespace AlterEgo;
    const auto& doc=ComponentUISnapshot();
    const auto* l=ComponentUIFindLoadout(doc,loadoutId);if(!l)return;
    static bool wasEditing=false;
    static std::string lastId,inlineError;
    const bool editing=AlterEgo::LibraryRuntime::Draft().mode&&AlterEgo::LibraryRuntime::Draft().refsReady&&loadoutId==AlterEgo::LibraryRuntime::Draft().draftId;
    if(editing&&(!wasEditing||lastId!=loadoutId))inlineError.clear();
    if(lastId!=loadoutId)inlineError.clear();
    lastId=loadoutId;wasEditing=editing;
    ImGui::PushID(loadoutId.c_str());
    ImGui::PushID("##loadout_selector");
    bool expanded=GroupBrowse::Expanded(Browse().detailOverrides,"components",false);
    bool toggle=CompletionTheme::CenteredSectionToggle(expanded,"Loadout Components");
    CompletionTheme::SectionHeading("Loadout Components",nullptr);
    const auto heading=CompletionTheme::BeginHeadingTarget("##section_heading_target");
    toggle=ImGui::IsItemClicked(ImGuiMouseButton_Left)||toggle;
    CompletionTheme::EndHeadingTarget(heading);
    ImGui::PopID();
    if(toggle&&GroupBrowse::Toggle(Browse().detailOverrides,"components")){
        expanded=GroupBrowse::Expanded(Browse().detailOverrides,"components",false);
        SaveSession();
    }
    if(!expanded){ImGui::PopID();return;}
    if(editing){
        const bool locked=AlterEgo::LibraryRuntime::Draft().gearDialogOpen;
        ReferenceEditorDraft e;e.parentDraft=true;e.id=loadoutId;e.revision=AlterEgo::LibraryRuntime::Draft().draftRevision;e.refs=AlterEgo::LibraryRuntime::Draft().refs;e.inherited=AlterEgo::LibraryRuntime::Draft().inheritedRefs;e.setId=AlterEgo::LibraryRuntime::Draft().setId;e.fashionId=AlterEgo::LibraryRuntime::Draft().fashionId;
        RenderEditableReferences(doc,l,e,locked);
        if(!locked&&(e.refs!=AlterEgo::LibraryRuntime::Draft().refs||e.inherited!=AlterEgo::LibraryRuntime::Draft().inheritedRefs||e.setId!=AlterEgo::LibraryRuntime::Draft().setId||e.fashionId!=AlterEgo::LibraryRuntime::Draft().fashionId)){
            if(ApplyParentReferenceDraft(e))inlineError.clear();
            else inlineError=e.error.empty()?"Cannot apply reference change; review the selected component.":e.error;
        }
        if(AlterEgo::LibraryRuntime::Draft().draft.profession=="Revenant")RenderRevenantContextWarnings(RevenantTypedContext(AlterEgo::LibraryRuntime::Draft().draft,AlterEgo::LibraryRuntime::Draft().draft.CompanionSlots(true)));
        if(!inlineError.empty())ImGui::TextWrapped("%s",inlineError.c_str());
        ImGui::PopID();return;
    }
    const auto direct=editing?AlterEgo::LibraryRuntime::Draft().refs:ComponentUIRefs(*l);
    const auto linkedId=editing?AlterEgo::LibraryRuntime::Draft().setId:l->value("equipment_set_id",std::string());
    const auto* linked=ComponentUIFindSet(doc,linkedId);
    auto inherited=linked?ComponentUIRefs(*linked):ReferenceMap{};
    if(editing)for(const auto& [kind,id]:AlterEgo::LibraryRuntime::Draft().inheritedRefs)inherited[kind]=id;
    const bool actions=!AlterEgo::LibraryRuntime::Draft().mode;
    if(AlterEgo::LibraryRuntime::Draft().mode)ImGui::TextDisabled("Close gear editing or reopen the Loadout draft to change references.");
    RenderReferenceGroupLabel("Build");
    if(ImGui::BeginTable("##loadout_build_refs",2,ImGuiTableFlags_SizingStretchProp)){
        ReferenceTableColumns();
        for(int i:kBuildReferenceOrder){
            const std::string kind=kComponentKinds[i].kind;
            if(AlterEgo::Composable::IsCompanionKind(kind)){
                const auto* base=ComponentUIFind(doc,"base_build",ComponentUIRef(direct,"base_build"));
                if(!base||!AlterEgo::Composable::KindApplies(kind,base->at("data").value("profession",std::string())))continue;
            }
            RenderReferencePreviewRow(doc,kind,ComponentUIRef(direct,kind),loadoutId,false,actions);
        }
        ImGui::EndTable();
    }
    RenderReferenceGroupLabel("Equipment");
    static std::string setName;
    static std::set<std::string> setKinds;
    static uint64_t setDraftRevision=0;
    bool nameSet=false;
    if(ImGui::BeginTable("##loadout_equipment_refs",2,ImGuiTableFlags_SizingStretchProp)){
        ReferenceTableColumns();
        ImGui::PushID("equipment_set");
        const std::string setLabel=linked?linked->value("name",linkedId):"Independent components";
        if(UI::ReferencePreviewRow("##reference","Equipment Set",setLabel,false,"Right-click for Equipment Set actions.")&&actions&&linked){
            RequestLibraryRecord(3,linkedId);
        }
        if(ImGui::BeginPopupContextItem("##set_actions")){
            if(linked){
                if(actions&&AlterEgo::UI::MenuAction("Open in Equipment Sets",AlterEgo::UI::MenuIcon::Open)){RequestLibraryRecord(3,linkedId);}
                if(actions&&AlterEgo::UI::MenuAction("Edit Shared Set",AlterEgo::UI::MenuIcon::Edit))BeginReferenceEditor(*linked,true);
                if(actions&&AlterEgo::UI::MenuAction("Detach Set",AlterEgo::UI::MenuIcon::Detach)){if(BeginReferenceEditor(*l,false))DraftSelectEquipmentSet(doc,"");}
                CopyNameMenuItem(setLabel,"Copy Name",true);
            }
            if(actions&&AlterEgo::UI::MenuAction(linked?"Create Separate Set":"Save as Equipment Set",AlterEgo::UI::MenuIcon::Duplicate)){
                setName=(linked?setLabel:l->at("metadata").value("name",loadoutId))+(linked?" - Copy":" - Equipment");
                setKinds.clear();
                for(const auto& [kind,id]:(linked?inherited:direct))if(Composable::IsEquipmentKind(kind))setKinds.insert(kind);
                setDraftRevision=GW2API::GetBuildLibraryRevision();nameSet=true;
            }
            ImGui::EndPopup();
        }
        ImGui::PopID();
        for(int i:kEquipmentReferenceOrder){
            const std::string kind=kComponentKinds[i].kind;
            const bool shared=inherited.count(kind)!=0;
            RenderReferencePreviewRow(doc,kind,ComponentUIRef(shared?inherited:direct,kind),loadoutId,shared,actions);
        }
        ImGui::PushID("fashion_ref");
        const auto fashionId=editing?AlterEgo::LibraryRuntime::Draft().fashionId:l->value("fashion_id",std::string());
        int index=-1;
        for(int i=0;i<(int)FashionController().Looks().size();++i)if(FashionController().Looks()[i].id==fashionId){index=i;break;}
        if(index<0)UI::ReferencePreviewRow("##reference","Fashion",ComponentUIFashionName(fashionId),false,nullptr,false);
        else{
            const auto& look=FashionController().Looks()[index];
            if(UI::ReferencePreviewRow("##reference","Fashion",look.name,false,"Right-click for Fashion actions.")&&actions){RequestLibraryRecord(1,look.id);}
            if(ImGui::BeginPopupContextItem("##fashion_actions")){
                if(actions&&AlterEgo::UI::MenuAction("Open in Fashion",AlterEgo::UI::MenuIcon::Open)){RequestLibraryRecord(1,look.id);}
                if(actions&&AlterEgo::UI::MenuAction("Edit Fashion",AlterEgo::UI::MenuIcon::Edit,!FashionController().view.dialog,"Save or cancel the current Fashion draft first."))FashionController().RunFashionAction(FashionAction::Edit,look);
                FashionController().RenderFashionClipboardActions(look);ImGui::EndPopup();
            }
        }
        ImGui::PopID();ImGui::EndTable();
    }
    if(nameSet)ImGui::OpenPopup("Name equipment set##loadout");
    if(ImGui::BeginPopupModal("Name equipment set##loadout",nullptr,ImGuiWindowFlags_AlwaysAutoResize)){
        UI::InputText("Name",setName);
        for(const auto& entry:kComponentKinds)if(Composable::IsEquipmentKind(entry.kind)){
            bool included=setKinds.count(entry.kind)!=0;
            if(ImGui::Checkbox(entry.label,&included)){if(included)setKinds.insert(entry.kind);else setKinds.erase(entry.kind);}
        }
        ImGui::TextWrapped("Save creates and links a separate named set. Existing component payloads remain shared.");
        const auto action=UI::SaveCancel("new_set",actions&&!setKinds.empty()&&!Composable::ComponentNameKey(setName).empty()&&setDraftRevision==GW2API::GetBuildLibraryRevision());
        if(action==UI::EditAction::Save){
            g_ComponentCommand={ComponentUICommand::SaveSet,loadoutId,"","",setName,ComponentJson(setKinds),setDraftRevision};
            ImGui::CloseCurrentPopup();
        }else if(action==UI::EditAction::Cancel)ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::PopID();
}

static void SourceReviewChanges(const ComponentJson& before,const ComponentJson& after,
    const std::string& path,std::vector<std::array<std::string,3>>& rows){
    if(before==after)return;
    if(before.is_object()&&after.is_object()){
        std::set<std::string> keys;
        for(auto it=before.begin();it!=before.end();++it)keys.insert(it.key());
        for(auto it=after.begin();it!=after.end();++it)keys.insert(it.key());
        for(const auto& key:keys){
            if(key=="chat_link"||key=="ae2_code")continue;
            SourceReviewChanges(before.contains(key)?before.at(key):ComponentJson(),
                after.contains(key)?after.at(key):ComponentJson(),path.empty()?key:path+" / "+key,rows);
        }
        return;
    }
    auto value=[](const ComponentJson& v){return v.is_null()?std::string("(not recorded)"):v.is_string()?v.get<std::string>():v.dump();};
    rows.push_back({path,value(before),value(after)});
}
static void RenderLoadoutSaveReview(){
    using namespace AlterEgo;
    static ComponentJson review=ComponentJson::array();
    static std::string error;
    static std::vector<std::array<std::string,3>> sourceChanges;
    if(AlterEgo::LibraryRuntime::Draft().reviewPending){
        AlterEgo::LibraryRuntime::Draft().reviewPending=false;
        error.clear();sourceChanges.clear();AlterEgo::LibraryRuntime::Draft().reviewedSkillPlan.clear();
        AlterEgo::LibraryRuntime::Draft().sharedKinds.clear();AlterEgo::LibraryRuntime::Draft().sharedReferenceKinds.clear(); // no implicit consent from an earlier attempt
        if(!AlterEgo::LibraryRuntime::Draft().mode||!AlterEgo::LibraryRuntime::Draft().refsReady||AlterEgo::LibraryRuntime::Draft().gearDialogOpen)return;
        // Resolve late-arriving metadata once at the review boundary, not
        // during the modal or after explicit shared-owner consent.
        if(GW2API::ResolvePendingDraftSkillPruning(AlterEgo::LibraryRuntime::Draft().draft,AlterEgo::LibraryRuntime::Draft().automaticSkillPruning)){
            MarkEditDirty();
            if(APIDefs)APIDefs->GUI_SendAlert("Newly verified incompatible skills cleared before review.");
        }
        if(AlterEgo::LibraryRuntime::Draft().sourceRefreshDraft)SourceReviewChanges(AlterEgo::LibraryRuntime::Draft().baseline,GW2API::EditorBuildSnapshot(AlterEgo::LibraryRuntime::Draft().draft),"",sourceChanges);
        if(!GW2API::ReviewUnifiedLoadout(AlterEgo::LibraryRuntime::Draft().draft,AlterEgo::LibraryRuntime::Draft().setId,AlterEgo::LibraryRuntime::Draft().fashionId,AlterEgo::LibraryRuntime::Draft().refs,AlterEgo::LibraryRuntime::Draft().draftRevision,review,error,AlterEgo::LibraryRuntime::Draft().sourceRefreshDraft,AlterEgo::LibraryRuntime::Draft().inheritedRefs,&AlterEgo::LibraryRuntime::Draft().reviewedSkillPlan)){
            if(error.empty())error="Could not review the Loadout draft.";
            ImGui::OpenPopup("Review Loadout changes##ae_unified_review");
        }else if(review.empty()&&!AlterEgo::LibraryRuntime::Draft().sourceRefreshDraft)AlterEgo::LibraryRuntime::Draft().savePending=true;
        else ImGui::OpenPopup("Review Loadout changes##ae_unified_review");
    }
    if(!ImGui::BeginPopupModal("Review Loadout changes##ae_unified_review",nullptr,ImGuiWindowFlags_AlwaysAutoResize))return;
    const bool valid=AlterEgo::LibraryRuntime::Draft().mode&&AlterEgo::LibraryRuntime::Draft().refsReady&&!AlterEgo::LibraryRuntime::Draft().gearDialogOpen&&
        AlterEgo::LibraryRuntime::Draft().draftRevision==GW2API::GetBuildLibraryRevision()&&error.empty();
    if(!error.empty())ImGui::TextWrapped("%s",error.c_str());
    else if(!valid)ImGui::TextWrapped("Library changed. Cancel this review and reopen the Loadout editor.");
    else{
        if(AlterEgo::LibraryRuntime::Draft().sourceRefreshDraft){
            ImGui::TextWrapped("Confirm the staged source refresh. Omitted fields are retained; no data has been saved yet.");
            ImGui::Text("%zu changed fields",sourceChanges.size());
            if(AlterEgo::UI::BeginChild("##source_review_diff",ImVec2(520,180),true)){
                for(const auto& row:sourceChanges){
                    ImGui::TextWrapped("%s",row[0].c_str());
                    ImGui::TextDisabled("Before: %s",row[1].c_str());ImGui::TextWrapped("After: %s",row[2].c_str());
                    ImGui::Separator();
                }
                for(const auto& note:AlterEgo::LibraryRuntime::Draft().sourceRefreshNotes)ImGui::BulletText("%s",note.c_str());
            }
            ImGui::EndChild();
        }
        ImGui::TextWrapped("Private changes affect only this Loadout. Choose shared editing only if every listed owner should change.");
        for(const auto& row:review){
            const auto kind=row.value("kind",std::string()),name=row.value("name",std::string()),reuse=row.value("reuse",std::string());
            if(kind=="revenant_context"){
                for(const auto& warning:row.at("warnings")){
                    ImGui::PushStyleColor(ImGuiCol_Text,UI::WarningText);
                    ImGui::TextWrapped("%s",warning.get<std::string>().c_str());
                    ImGui::PopStyleColor();
                }
                continue;
            }
            const bool shared=row.value("shared",false);
            ImGui::PushID(kind.c_str());
            RenderSectionHeader(ComponentLabel(kind),UI::SectionGold);
            if(!name.empty())ImGui::TextWrapped("%s",name.c_str());
            const bool reference=row.value("reference",false);
            auto& sharedChoices=reference?AlterEgo::LibraryRuntime::Draft().sharedReferenceKinds:AlterEgo::LibraryRuntime::Draft().sharedKinds;
            const bool useShared=sharedChoices.count(kind)!=0;
            const std::string privateLabel=reference||reuse.empty()?"Only this Loadout":"Reuse "+reuse;
            if(!row.value("shared_blocked",std::string()).empty()){
                sharedChoices.erase(kind);
                ImGui::TextWrapped("Only this Loadout: %s",row.at("shared_blocked").get<std::string>().c_str());
            }else if(row.value("private_only",false)){
                sharedChoices.erase(kind);
                ImGui::TextWrapped("Specialization changed. %s; the original Skills component is preserved.",privateLabel.c_str());
            }else if(shared){
                if(ImGui::RadioButton((privateLabel+"##private").c_str(),!useShared))sharedChoices.erase(kind);
                const auto label=reference
                    ?"Replace shared set reference ("+std::to_string(row.value("loadouts",0))+" Loadouts)"
                    :"Edit shared ("+std::to_string(row.value("loadouts",0))+" Loadouts)";
                if(ImGui::RadioButton((label+"##shared").c_str(),useShared))sharedChoices.insert(kind);
                if(useShared&&row.contains("affected"))for(const auto& owner:row.at("affected")){
                    ImGui::Bullet();ImGui::TextWrapped("%s",owner.get<std::string>().c_str());
                }
                if(row.value("set_users",0)>1&&!useShared)
                    ImGui::TextDisabled("Private changes may copy the linked Equipment Set.");
            }else if(reference)ImGui::TextWrapped("Replace reference for this Loadout.");
            else if(!reuse.empty())ImGui::TextWrapped("Reuse identical component: %s",reuse.c_str());
            ImGui::PopID();
        }
    }
    const auto action=UI::SaveCancel("unified_review",valid,"Save","Resolve the review before saving.");
    if(action==UI::EditAction::Save){AlterEgo::LibraryRuntime::Draft().savePending=true;ImGui::CloseCurrentPopup();}
    else if(action==UI::EditAction::Cancel||UI::EditorEscape()){AlterEgo::LibraryRuntime::Draft().sharedKinds.clear();AlterEgo::LibraryRuntime::Draft().sharedReferenceKinds.clear();ImGui::CloseCurrentPopup();}
    ImGui::EndPopup();
}

// Both surfaces invoke one action dispatcher; destructive confirmation is
// owned by the page rather than a row popup or a transient item pointer.
enum class ComponentAction { Edit, Rename, Regenerate, Duplicate, Copy, Delete };
struct ComponentDeleteDraft {std::string kind,id,name;uint64_t revision=0;bool pending=false;std::string error;};
static ComponentDeleteDraft g_ComponentDelete;
static void RunComponentAction(ComponentAction action,const std::string& kind,const ComponentJson& item){
    const auto id=item.value("id",std::string()),name=item.value("name",id);
    if(action!=ComponentAction::Copy&&LibraryDraftOpen()){
        if(APIDefs)APIDefs->GUI_SendAlert("Finish the current Library editor first.");return;
    }
    switch(action){
    case ComponentAction::Edit:ComponentUIStartEditor("edit",kind,id,&item);break;
    case ComponentAction::Rename:
    case ComponentAction::Regenerate:
    case ComponentAction::Duplicate:{
        using Mode=AlterEgo::UI::NameActionDraft::Mode;
        using Origin=AlterEgo::Composable::NameOrigin;
        auto origin=Origin::Unknown;AlterEgo::Composable::DecodeNameOrigin(item,origin);
        const auto mode=AlterEgo::Composable::IsAutomaticName(origin)?Mode::Automatic:
            origin==Origin::Manual?Mode::Custom:Mode::Existing;
        g_ComponentNameKind=kind;g_ComponentNameTarget={id,name,AlterEgo::GW2API::GetBuildLibraryRevision()};
        g_ComponentNameAction.Start(name,action==ComponentAction::Duplicate,mode);
        if(action==ComponentAction::Regenerate)g_ComponentNameAction.Regenerate(ComponentUIRegeneratedName(kind,id,item));
        break;
    }
    case ComponentAction::Copy:{
        AlterEgo::Composable::Component exported;
        exported.name=name;exported.data=item.at("data");
        AlterEgo::Composable::DecodeNameOrigin(item,exported.nameOrigin);
        const auto portable=AlterEgo::Composable::ExportComponent(kind,exported).dump(2);
        CopyToClipboard(portable);break;
    }
    case ComponentAction::Delete:
        if(!ComponentUIUsage(ComponentUISnapshot(),kind,id))
            g_ComponentDelete={kind,id,name,AlterEgo::GW2API::GetBuildLibraryRevision(),true};
        break;
    }
}
static void ImportComponentClipboard(){
    if(LibraryDraftOpen()){if(APIDefs)APIDefs->GUI_SendAlert("Finish the current Library editor first.");return;}
    const char* clipboard=ImGui::GetClipboardText();
    g_ComponentStatus.clear();
    if(!clipboard||!*clipboard){g_ComponentStatus="Clipboard is empty.";return;}
    try{
        const auto packet=AlterEgo::Untrusted::ParseClipboard(clipboard);
        std::string kind,error;AlterEgo::Composable::Component imported;
        if(!AlterEgo::Composable::ImportComponent(packet,kind,imported,error))g_ComponentStatus=error;
        else{
            g_ComponentCommand={ComponentUICommand::ImportPortableComponent,"",kind,"",imported.name,packet};
        }
    }catch(const std::exception& e){g_ComponentStatus="Invalid or oversized component clipboard.";}
}
static constexpr int kComponentGroupOrder[]={0,1,10,11,4,2,6,5,3,8,7,9};
static void ComponentCreationMenu(const std::string& category={}){
    using namespace AlterEgo::UI;
    if(category.empty()){
        if(BeginActionMenu("New",MenuIcon::New)){
            for(int i:kComponentGroupOrder)if(ImGui::MenuItem(kComponentKinds[i].label))
                ComponentUIStartEditor("create",kComponentKinds[i].kind,"",nullptr);
            ImGui::EndMenu();
        }
    }else if(MenuAction("New",MenuIcon::New))ComponentUIStartEditor("create",category,"",nullptr);
    if(MenuAction("Paste",MenuIcon::Paste))ImportComponentClipboard();
}
static void ComponentRowMenu(const ComponentJson& doc,const std::string& kind,const ComponentJson& item,bool reference,bool mutableActions){
    using namespace AlterEgo::UI;
    const auto id=item.value("id",std::string()),name=item.value("name",id);
    if(!reference&&mutableActions){ComponentCreationMenu(kind);ImGui::Separator();}
    if(mutableActions){
        if(reference)RenderComponentOpenAction(kind,id);
        if(MenuAction(reference?"Edit Shared":"Edit",MenuIcon::Edit))RunComponentAction(ComponentAction::Edit,kind,item);
        if(MenuAction("Rename",MenuIcon::Rename))RunComponentAction(ComponentAction::Rename,kind,item);
        if(MenuAction("Duplicate",MenuIcon::Duplicate))RunComponentAction(ComponentAction::Duplicate,kind,item);
        ImGui::Separator();
    }
    CopyNameMenuItem(name,"Copy Name",true);
    if(MenuAction("Copy Component",MenuIcon::Copy))RunComponentAction(ComponentAction::Copy,kind,item);
    if(mutableActions){
        ImGui::Separator();
        if(MenuAction("Regenerate Name",MenuIcon::Regenerate))RunComponentAction(ComponentAction::Regenerate,kind,item);
    }
    if(!reference&&mutableActions){
        ImGui::Separator();
        const char* reason="Used by a Loadout or Equipment Set. Remove or replace it there first.";
        if(MenuAction("Delete",MenuIcon::Delete,ComponentUIUsage(doc,kind,id)==0,reason))RunComponentAction(ComponentAction::Delete,kind,item);
    }
}
static void RenderComponentDeleteConfirm(const ComponentJson& doc){
    auto& d=g_ComponentDelete;
    if(d.pending){d.pending=false;ImGui::OpenPopup("Delete unused component##ae");}
    if(!AlterEgo::UI::BeginConfirmationModal("Delete unused component##ae","Delete"))return;
    const bool valid=d.revision==AlterEgo::GW2API::GetBuildLibraryRevision()&&
        ComponentUIFind(doc,d.kind,d.id)&&ComponentUIUsage(doc,d.kind,d.id)==0;
    ImGui::TextWrapped("Delete %s?",d.name.c_str());
    if(!valid)ImGui::TextWrapped("Library changed or the component is referenced. Cancel and review again.");
    const auto action=AlterEgo::UI::ConfirmCancel("component_delete",valid,"Delete","Library changed or referenced.",d.error.c_str());
    if(action==AlterEgo::UI::EditAction::Save){
        if(AlterEgo::GW2API::DeleteUnusedLoadoutComponent(d.kind,d.id,d.revision)){
            if(g_ComponentSelectedKind==d.kind&&g_ComponentSelectedId==d.id)g_ComponentSelectedId.clear();
            d={};ImGui::CloseCurrentPopup();
        }else d.error="Could not delete the component. Original data retained.";
    }else if(action==AlterEgo::UI::EditAction::Cancel||AlterEgo::UI::EditorEscape()){d={};ImGui::CloseCurrentPopup();}
    ImGui::EndPopup();
}
static bool SelectComponentOwnerLoadout(const char* id,const ComponentJson& doc,const ComponentJson& loadout,
    const std::string& name,const std::string& trailing={}){
    const auto* base=ComponentUIFind(doc,"base_build",loadout.at("refs").value("base_build",std::string()));
    const auto profession=base?ComponentUIProfession("base_build",base->at("data"),base->value("id",std::string())):std::string{};
    const auto elite=base?ComponentUIElite("base_build",base->at("data")):nullptr;
    const bool clicked=SelectProfessionIdentityEntry(id,false,profession,name,IdentityEliteIcon(elite),ImGuiSelectableFlags_None,trailing);
    const auto targetId=loadout.value("id",std::string());
    AlterEgo::UI::EntityContext("##owner_loadout_actions",[&]{
        for(const auto& b:AlterEgo::GW2API::GetSavedBuilds())if(b.id==targetId){SavedLoadoutSelectorActions(b,nullptr);break;}
    });
    return clicked;
}
static void RenderComponentLibrary() {
    using namespace AlterEgo;
    const auto& doc=ComponentUISnapshot();
    if(!doc.contains("components")||!doc["components"].is_object()){
        ImGui::TextDisabled("Component library is not available.");return;
    }
    if(g_ComponentPendingKind>=0&&g_ComponentPendingKind<IM_ARRAYSIZE(kComponentKinds)){
        const std::string kind=kComponentKinds[g_ComponentPendingKind].kind;
        g_ComponentPendingKind=-1;
        auto id=g_ComponentSelectIdPending;
        if(id.empty()&&!g_ComponentSelectNamePending.empty()){
            const auto group=doc["components"].find(kind);
            if(group!=doc["components"].end())for(auto it=group->rbegin();it!=group->rend();++it)
                if(it->value("name",std::string())==g_ComponentSelectNamePending){id=it->value("id",std::string());break;}
        }
        if(!id.empty())ComponentUIOpenLibrary(kind,id);
        g_ComponentSelectIdPending.clear();g_ComponentSelectNamePending.clear();
    }
    const UI::SplitPanel split(Browse().componentWidth,270.f,160.f,220.f);
    UI::BeginAnchoredListPane("##component_list",ImVec2(split.left,0));
    UI::SearchToolbar("components","Search components...",g_ComponentSearch,
        [&]{
            UI::FilterChips chips;
            for(const auto& kind:g_ComponentKindFilters)
                chips.push_back({"kind/"+kind,ComponentLabel(kind),[kind]{g_ComponentKindFilters.erase(kind);}});
            if(g_ComponentUnusedOnly)chips.push_back({"usage","Unused only",[]{g_ComponentUnusedOnly=false;}});
            return chips;
        },
        [&]{
            std::vector<std::pair<std::string,std::string>> kinds;
            for(int n:kComponentGroupOrder)kinds.emplace_back(kComponentKinds[n].kind,kComponentKinds[n].label);
            UI::MultiFilterChoice("Component type",g_ComponentKindFilters,kinds);
        },
        [&]{g_ComponentKindFilters.clear();g_ComponentUnusedOnly=false;});
    const char* sorts[]={"Name","Loadout count"};
    const float gap=ImGui::GetStyle().ItemSpacing.x;
    const float checkboxWidth=ImGui::GetFrameHeight()+ImGui::CalcTextSize("Unused only").x+ImGui::GetStyle().ItemInnerSpacing.x;
    const float available=ImGui::GetContentRegionAvail().x;
    const bool oneRow=available>=checkboxWidth+24.f+2*gap+75.f;
    ImGui::SetNextItemWidth(std::max(50.f,std::min(120.f,available-24.f-gap-(oneRow?checkboxWidth+gap:0.f))));
    if(UI::Combo("##component_sort",&g_ComponentSort,sorts,IM_ARRAYSIZE(sorts)))g_ComponentSortAscending=true;
    if(ImGui::IsItemHovered()&&g_ComponentSort==1)UI::Hint("Sort by the number of Loadouts using each component.");
    ImGui::SameLine();UI::SortDirectionButton("##component_sortdir",g_ComponentSortAscending);
    if(oneRow)ImGui::SameLine();
    ImGui::Checkbox("Unused only",&g_ComponentUnusedOnly);
    if(ImGui::IsItemHovered())UI::Hint("Only components not used by any Loadout or Equipment Set.");
    if(!g_ComponentStatus.empty())ImGui::TextWrapped("%s",g_ComponentStatus.c_str());
    ImGui::Separator();
    struct Entry {const ComponentJson* item;ComponentBrowse::SortKey key;};
    struct Group {std::string kind;std::vector<Entry> items;};
    std::vector<Group> groups;size_t count=0;
    const auto searchWords=AlterEgo::Search::Words(g_ComponentSearch);
    const bool searching=!searchWords.empty();
    const bool filtered=searching||g_ComponentUnusedOnly||!g_ComponentKindFilters.empty();
    for(int n:kComponentGroupOrder){
        const std::string kind=kComponentKinds[n].kind;
        if(!ComponentBrowse::MatchesKind(g_ComponentKindFilters,kind))continue;
        Group g{kind,{}};
        const auto group=doc["components"].find(kind);
        if(group!=doc["components"].end()&&group->is_array())for(const auto& item:*group){
            if(!item.is_object()||!item.contains("data")||!item["data"].is_object())continue;
            const auto id=item.value("id",std::string()),name=item.value("name",id);
            const int references=ComponentUIUsage(doc,kind,id);
            if(g_ComponentUnusedOnly&&references>0)continue;
            if(!AlterEgo::Search::MatchesFields(searchWords,{name,id,ComponentUIProfession(kind,item["data"],id),ComponentUIShortDescription(kind,item["data"])}))continue;
            g.items.push_back({&item,ComponentBrowse::Key(name,id,ComponentUIEffectiveLoadoutCount(kind,id))});
        }
        if(filtered&&g.items.empty())continue;
        std::stable_sort(g.items.begin(),g.items.end(),[&](const Entry& a,const Entry& b){
            return ComponentBrowse::Less(a.key,b.key,g_ComponentSort==1,g_ComponentSortAscending);
        });
        count+=g.items.size();groups.push_back(std::move(g));
    }
    bool selectedMatches=false;
    for(const auto& group:groups)if(group.kind==g_ComponentSelectedKind)for(const auto& entry:group.items)
        if(entry.item->value("id",std::string())==g_ComponentSelectedId)selectedMatches=true;
    ImGui::TextDisabled("%zu matching component%s",count,count==1?"":"s");
    UI::BeginAnchoredListResults();
    bool first=true;
    const auto revealId=g_ComponentRevealId;
    for(const auto& g:groups){
        const auto& kind=g.kind;ImGui::PushID(kind.c_str());
        if(!first)ImGui::Spacing();
        first=false;
        const bool expanded=AlterEgo::GroupBrowse::Expanded(Browse().collapsedKinds,kind,true,searching);
        const auto summary=std::to_string(g.items.size());
        bool toggle=CompletionTheme::CenteredSectionToggle(expanded,ComponentLabel(kind));
        CompletionTheme::SectionHeading(ComponentLabel(kind),nullptr,summary.c_str(),CompletionTheme::kAvailableText);
        // The canonical heading is drawn with a dummy; add a transparent
        // hit target only over that heading, leaving the chevron alone.
        const auto heading=CompletionTheme::BeginHeadingTarget("##category_actions");
        toggle=ImGui::IsItemClicked(ImGuiMouseButton_Left)||toggle;
        if(ImGui::BeginPopupContextItem("##category_menu")){ComponentCreationMenu(kind);ImGui::EndPopup();}
        CompletionTheme::EndHeadingTarget(heading);
        if(toggle&&AlterEgo::GroupBrowse::Toggle(Browse().collapsedKinds,kind,searching))SaveSession();
        if(expanded)for(const auto& entry:g.items){
            const auto* item=entry.item;
            const auto id=item->value("id",std::string()),name=item->value("name",id);
            const int users=entry.key.loadouts;
            ImGui::PushID(id.c_str());
            const bool selected=g_ComponentSelectedKind==kind&&g_ComponentSelectedId==id;
            const bool clicked=ComponentUISelectable(kind,*item,"["+std::to_string(users)+"]","###row",selected);
            if(selected&&AlterEgo::GroupBrowse::ConsumeReveal(g_ComponentRevealId,AlterEgo::GroupBrowse::PathKey({kind,id})))ImGui::SetScrollHereY(.5f);
            if((clicked||ImGui::IsItemClicked(ImGuiMouseButton_Right))&&!selected){
                MarkNavigation();g_ComponentSelectedKind=kind;g_ComponentSelectedId=id;selectedMatches=true;
            }
            if(ImGui::BeginPopupContextItem("##component_actions")){ComponentRowMenu(doc,kind,*item);ImGui::EndPopup();}
            ImGui::PopID();
        }
        ImGui::PopID();
    }
    if(g_ComponentRevealId==revealId)g_ComponentRevealId.clear();
    if(ImGui::BeginPopupContextWindow("##component_empty_actions",ImGuiPopupFlags_MouseButtonRight|ImGuiPopupFlags_NoOpenOverItems)){
        ComponentCreationMenu();ImGui::EndPopup();
    }
    ImGui::EndChild(); // results
    ImGui::EndChild(); // anchored pane
    if(split.Divider("##component_split",Browse().componentWidth))SaveSettings();
    AlterEgo::UI::BeginChild("##component_detail",ImVec2(0,0),true);
    const std::string kind=g_ComponentSelectedKind;
    const auto* item=ComponentUIFind(doc,kind,g_ComponentSelectedId);
    const auto group=doc["components"].find(kind);
    if(!item){g_ComponentSelectedKind.clear();g_ComponentSelectedId.clear();ImGui::TextDisabled("Choose a saved component to view or edit.");}
    else{
        const auto id=item->value("id",std::string()),name=item->value("name",id);
        const int usage=ComponentUIUsage(doc,kind,id);
        if(!selectedMatches)ImGui::TextDisabled("Selected component is outside current filters.");
        ImGui::TextWrapped("%s",name.c_str());
        const int loadoutCount=ComponentUIEffectiveLoadoutCount(kind,id);
        ImGui::TextDisabled("%s | Used by %d Loadout%s",ComponentLabel(kind),loadoutCount,loadoutCount==1?"":"s");
        if(kind=="base_build"||AlterEgo::Composable::IsCompanionKind(kind))RenderComponentProfessionLabel(ComponentUIProfession(kind,item->at("data"),id),ComponentUIElite(kind,item->at("data")));
        if(kind=="skills"){
            auto profession=ComponentUIProfession(kind,item->at("data"),id);
            const auto owner=g_ComponentSkillOwners.find(id);
            if(profession.empty()&&owner!=g_ComponentSkillOwners.end()&&!owner->second.conflict&&!owner->second.incomplete){
                const auto inferred=AlterEgo::Composable::InferSkillsProfession(item->at("data"),AlterEgo::GW2API::CachedSkillProfessions);
                profession=inferred.profession;
                if(!profession.empty())ImGui::TextDisabled("Inferred from cached skills; open Edit to confirm.");
            }
            RenderComponentProfessionLabel(profession,ComponentUIElite(kind,item->at("data")));
            if(!AlterEgo::Composable::StoredSkillsElite(item->at("data")))ImGui::TextDisabled("Specialization unresolved");
        }
        ImGui::TextWrapped("%s",ComponentUIShortDescription(kind,item->at("data")).c_str());
        ImGui::Separator();
        const auto action=[&](const char* label,ComponentAction command,bool sameLine){
            if(sameLine)UI::SameLineIfActionFits(label);
            if(UI::Button(label,ImVec2(0,0),UI::ButtonRole::Compact))RunComponentAction(command,kind,*item);
        };
        action("Edit",ComponentAction::Edit,false);
        action("Rename",ComponentAction::Rename,true);
        action("Duplicate",ComponentAction::Duplicate,true);
        action("Copy",ComponentAction::Copy,true);
        if(ImGui::IsItemHovered())ImGui::SetTooltip("Copy portable component including preserved imported fields.");
        UI::SameLineIfActionFits("Delete");
        const char* reason="Used by a Loadout or Equipment Set. Remove or replace it there first.";
        if(UI::AvailableActionButton("Delete",UI::ButtonRole::CompactDestructive,usage==0,reason))
            RunComponentAction(ComponentAction::Delete,kind,*item);
        ImGui::Separator();
        AlterEgo::UI::BeginChild("##component_detail_scroll",ImVec2(0,0),false);
        if (ImGui::CollapsingHeader("Exact duplicates##component_duplicates")) {
            static uint64_t duplicateRevision=0;
            static std::string duplicateKind,duplicateId;
            static std::vector<std::string> duplicates;
            static AlterEgo::Composable::Document duplicateGraph;
            static bool duplicateGraphReady=false;
            static std::string pendingSource,pendingSurvivor,pendingKind;
            static uint64_t pendingRevision=0;
            const auto revision=AlterEgo::GW2API::GetBuildLibraryRevision();
            if(duplicateRevision!=revision||duplicateKind!=kind||duplicateId!=id) {
                duplicates.clear();
                std::string graphError;
                duplicateGraphReady=AlterEgo::Composable::FromJson(doc,duplicateGraph,graphError);
                if(group!=doc["components"].end()&&group->is_array())
                    for(const auto& candidate:*group) {
                        const auto other=candidate.value("id",std::string());
                        if(other!=id&&candidate.contains("data")&&
                            AlterEgo::NativeLibrary::ExactContent(candidate.at("data"),item->at("data"))&&
                            (kind!="skills"||AlterEgo::Composable::StoredSkillsElite(item->at("data"))))
                            duplicates.push_back(other);
                    }
                duplicateRevision=revision;duplicateKind=kind;duplicateId=id;
            }
            ImGui::TextWrapped("Keep the selected component; explicitly replace references to an exact duplicate and remove that duplicate.");
            if(kind=="skills") ImGui::TextDisabled("Skills require matching, verified profession and specialization on both components.");
            if(duplicates.empty()) ImGui::TextDisabled("No exact duplicates.");
            for(const auto& other:duplicates) {
                const auto* candidate=ComponentUIFind(doc,kind,other);
                if(!candidate)continue;
                ImGui::PushID(other.c_str());
                const int count=ComponentUIEffectiveLoadoutCount(kind,other);
                ImGui::TextWrapped("%s (%d Loadout%s)",candidate->value("name",other).c_str(),count,count==1?"":"s");
                std::string admissionError;
                const bool allowed=duplicateGraphReady&&AlterEgo::NativeLibrary::ConsolidationAllowed(duplicateGraph,kind,other,id,admissionError,
                    AlterEgo::GW2API::QualifiedEliteId,AlterEgo::GW2API::RevenantEliteContext,
                    [](uint32_t code){return CanonicalCompanionIdentity(true,code);});
                if(!duplicateGraphReady)admissionError="Library context unavailable.";
                if(AlterEgo::UI::AvailableActionButton("Consolidate into selected",AlterEgo::UI::ButtonRole::Destructive,allowed,admissionError.c_str())) {
                    pendingSource=other;pendingSurvivor=id;pendingKind=kind;pendingRevision=revision;
                    ImGui::OpenPopup("Confirm consolidation");
                }
                if(AlterEgo::UI::BeginConfirmationModal("Confirm consolidation","Confirm")) {
                    ImGui::TextWrapped("Remove %s and keep %s?",candidate->value("name",other).c_str(),name.c_str());
                    ImGui::TextDisabled("Affected Loadouts / equipment sets:");
                    for(const auto& l:doc.at("loadouts")) {
                        if(!l.contains("refs")||l.at("refs").value(kind,std::string())!=other)continue;
                        ImGui::BulletText("%s",l.value("metadata",ComponentJson::object()).value("name",l.value("id",std::string())).c_str());
                    }
                    if(doc.contains("equipment_sets"))for(const auto& set:doc.at("equipment_sets"))
                        if(set.at("refs").value(kind,std::string())==other)
                            ImGui::BulletText("%s (Equipment Set)",set.value("name",std::string()).c_str());
                    if(pendingRevision!=revision) ImGui::TextDisabled("Library changed; cancel and review again.");
                    if(!allowed)ImGui::TextWrapped("%s",admissionError.c_str());
                    const auto action=AlterEgo::UI::ConfirmCancel("consolidate",pendingRevision==revision&&allowed,"Confirm","Library or owner context changed; review again.");
                    if(action==AlterEgo::UI::EditAction::Save) {
                        g_ComponentCommand={ComponentUICommand::Consolidate,pendingSurvivor,pendingKind,pendingSource,"",ComponentJson::object(),pendingRevision};
                        ImGui::CloseCurrentPopup();
                    }
                    if(action==AlterEgo::UI::EditAction::Cancel)ImGui::CloseCurrentPopup();
                    ImGui::EndPopup();
                }
                ImGui::PopID();
            }
        }
        ImGui::Spacing();
        RenderComponentInventory(kind, item->at("data"),id);
        ImGui::Spacing();
        ImGui::TextDisabled("Used by (select to open):");
        bool anyUsage=false;
        const auto& effectiveIds=ComponentUIEffectiveLoadoutIds(kind,id);
        if(!effectiveIds.empty()){
            ImGui::TextUnformatted("Loadouts");
            for(const auto& loadout:doc.at("loadouts")){
                const auto loadoutId=loadout.value("id",std::string());
                if(std::find(effectiveIds.begin(),effectiveIds.end(),loadoutId)==effectiveIds.end())continue;
                anyUsage=true;
                const bool inherited=loadout.at("refs").value(kind,std::string())!=id;
                const auto name=loadout.at("metadata").value("name",loadoutId);
                ImGui::PushID("usage_loadout");ImGui::PushID(loadoutId.c_str());
                if(SelectComponentOwnerLoadout("###usage",doc,loadout,name,inherited?"via set":""))
                    RequestLibraryRecord(0,loadoutId);
                ImGui::PopID();ImGui::PopID();
            }
        }
        bool setHeading=false;
        if(doc.contains("equipment_sets"))for(const auto& set:doc.at("equipment_sets")){
            if(set.at("refs").value(kind,std::string())!=id)continue;
            anyUsage=true;
            if(!setHeading){ImGui::TextUnformatted("Equipment Sets");setHeading=true;}
            const auto setId=set.value("id",std::string());
            ImGui::PushID("usage_set");ImGui::PushID(setId.c_str());
            if(UI::SelectableOption((set.value("name",setId)+"###usage").c_str()))
                RequestLibraryRecord(3,setId);
            ImGui::PopID();ImGui::PopID();
        }
        if(!anyUsage)ImGui::TextDisabled("No Loadouts or Equipment Sets use this component.");
        ImGui::Separator();
        if (AlterEgo::UI::BeginCombo("Assign to Loadout##component_attach",
                              "Select Loadout...")) {
            bool offered = false;
            if (doc.contains("loadouts") && doc["loadouts"].is_array())
                for (const auto& loadout : doc["loadouts"]) {
                    if (!loadout.is_object() || !loadout.contains("refs") ||
                        !loadout["refs"].is_object()) continue;
                    bool inherited=false;
                    if(doc.contains("equipment_sets"))for(const auto& set:doc.at("equipment_sets"))
                        if(set.value("id",std::string())==loadout.value("equipment_set_id",std::string())&&set.at("refs").contains(kind))inherited=true;
                    if(inherited)continue;
                    if (!ComponentUICompatible(doc, loadout, kind, *item)) continue;
                    const std::string targetId = loadout.value("id", std::string());
                    if (targetId.empty() ||
                        loadout["refs"].value(kind, std::string()) == id) continue;
                    const auto& meta = loadout.value("metadata", ComponentJson::object());
                    const std::string targetName = meta.is_object()
                        ? meta.value("name", targetId) : targetId;
                    offered = true;
                    ImGui::PushID(targetId.c_str());
                    if(SelectComponentOwnerLoadout("##attach",doc,loadout,targetName)){
                        if(BeginReferenceEditor(loadout,false))g_ReferenceEditor.refs[kind]=id;
                    }
                    ImGui::PopID();
                }
            if (!offered) ImGui::TextDisabled("Already assigned or no compatible Loadouts.");
            ImGui::EndCombo();
        }
        if (usage > 0 &&
            AlterEgo::UI::BeginCombo("Make Private & Edit##component_detach", "Select Loadout...")) {
            for (const auto& loadout : doc["loadouts"]) {
                if (!loadout.is_object() || !loadout.contains("refs") ||
                    !loadout["refs"].is_object() ||
                    loadout["refs"].value(kind, std::string()) != id) continue;
                const std::string targetId = loadout.value("id", std::string());
                const auto& meta = loadout.value("metadata", ComponentJson::object());
                const std::string targetName = meta.is_object()
                    ? meta.value("name", targetId) : targetId;
                ImGui::PushID(targetId.c_str());
                if(SelectComponentOwnerLoadout("##detach",doc,loadout,targetName)) {
                    ComponentUIStartPrivateEditor(targetId, kind, id, item);
                }
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Create a detached copy for one Loadout and edit it immediately.");
        ImGui::EndChild();
    }
    ImGui::EndChild();
    RenderComponentDeleteConfirm(doc);
}

static std::string g_EquipmentSetSearch;
static AlterEgo::UI::NameActionDraft g_SetNameAction;
static AlterEgo::RecordSelection::RevisionTarget g_SetNameTarget,g_SetDeleteTarget;
static bool g_SetDeletePending=false;
static std::string g_SetDeleteError;
enum class EquipmentSetAction {Edit,Rename,Duplicate,Delete};
static void RunEquipmentSetAction(EquipmentSetAction action,const ComponentJson& set,int users){
    const auto id=set.value("id",std::string()),name=set.value("name",id);
    if(LibraryDraftOpen()){if(APIDefs)APIDefs->GUI_SendAlert("Finish the current Library editor first.");return;}
    const AlterEgo::RecordSelection::RevisionTarget target{id,name,AlterEgo::GW2API::GetBuildLibraryRevision()};
    switch(action){
    case EquipmentSetAction::Edit:BeginReferenceEditor(set,true);break;
    case EquipmentSetAction::Rename:
    case EquipmentSetAction::Duplicate:
        g_SetNameTarget=target;g_SetNameAction.Start(name,action==EquipmentSetAction::Duplicate);break;
    case EquipmentSetAction::Delete:
        if(!users){g_SetDeleteTarget=target;g_SetDeletePending=true;g_SetDeleteError.clear();}break;
    }
}
static void EquipmentSetCreationMenu(){
    using namespace AlterEgo::UI;
    if(MenuAction("New",MenuIcon::New))BeginNewEquipmentSet();
}
static void RenderEquipmentSetNameEditor(){
    using namespace AlterEgo;
    if(!g_SetNameTarget.id.empty()){
        const auto& doc=ComponentUISnapshot();
        const auto sets=doc.find("equipment_sets");
        const bool valid=g_SetNameTarget.Current(GW2API::GetBuildLibraryRevision())&&sets!=doc.end()&&sets->is_array()&&
            std::any_of(sets->begin(),sets->end(),[&](const auto& set){return set.value("id",std::string())==g_SetNameTarget.id;});
        UI::RenderNameAction("Name Equipment Set##set_name_action",g_SetNameAction,valid,
            g_SetNameAction.duplicate?"Create a separate set with the same component references.":"Only the name will change.",
            [&](const std::string& name,bool duplicate){
                std::string savedId;
                const bool ok=duplicate?GW2API::DuplicateEquipmentSet(g_SetNameTarget.id,name,&savedId,g_SetNameTarget.revision):
                    GW2API::RenameEquipmentSet(g_SetNameTarget.id,name,g_SetNameTarget.revision);
                if(ok&&duplicate){Browse().setSelectedId=savedId;NavigateToLibraryCollection(3);}
                if(ok)g_SetNameTarget={};
                return ok;
            });
        if(!g_SetNameAction.open)g_SetNameTarget={};
    }
}
static void RenderEquipmentSetLibrary() {
    using namespace AlterEgo;
    const auto& doc=ComponentUISnapshot();
    auto& search=g_EquipmentSetSearch;
    if(!doc.contains("equipment_sets")){ImGui::TextDisabled("Equipment set library unavailable.");return;}
    const ComponentJson* selected=nullptr;
    const auto& sets=doc.at("equipment_sets");
    std::map<std::string,int> usage;
    for(const auto& l:doc.at("loadouts"))++usage[l.value("equipment_set_id",std::string())];
    const UI::SplitPanel split(Browse().equipmentSetWidth,220.f,130.f,220.f);
    UI::BeginAnchoredListPane("##equipment_set_list",ImVec2(split.left,0));
    UI::SearchField("equipment_sets_search","Search equipment sets...",search);ImGui::Separator();
    UI::BeginAnchoredListResults();
    bool selectedVisible=false;
    if(sets.empty())ImGui::TextDisabled("No equipment sets. Right-click to create one.");
    const auto searchWords=AlterEgo::Search::Words(search);
    for(const auto& set:sets) {
        const auto id=set.value("id",std::string()),name=set.value("name",id);
        if(id==Browse().setSelectedId)selected=&set;
        if(!AlterEgo::Search::Matches(name,searchWords))continue;
        ImGui::PushID(id.c_str());
        const bool clicked=UI::SelectableOption((name+"###set_row").c_str(),id==Browse().setSelectedId);
        if((clicked||ImGui::IsItemClicked(ImGuiMouseButton_Right))&&id!=Browse().setSelectedId) {
            MarkNavigation();Browse().setSelectedId=id;selected=&set;
        }
        if(id==Browse().setSelectedId)selectedVisible=true;
        if(ImGui::BeginPopupContextItem("##set_name")){
            using namespace UI;
            EquipmentSetCreationMenu();ImGui::Separator();
            if(MenuAction("Edit",MenuIcon::Edit))RunEquipmentSetAction(EquipmentSetAction::Edit,set,usage[id]);
            if(MenuAction("Rename",MenuIcon::Rename))RunEquipmentSetAction(EquipmentSetAction::Rename,set,usage[id]);
            if(MenuAction("Duplicate",MenuIcon::Duplicate))RunEquipmentSetAction(EquipmentSetAction::Duplicate,set,usage[id]);
            ImGui::Separator();CopyNameMenuItem(name,"Copy Name",true);ImGui::Separator();
            const auto reason="Used by "+std::to_string(usage[id])+" Loadout(s). Detach references first.";
            if(MenuAction("Delete",MenuIcon::Delete,usage[id]==0,reason.c_str()))RunEquipmentSetAction(EquipmentSetAction::Delete,set,usage[id]);
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }
    if(ImGui::BeginPopupContextWindow("##set_empty_actions",ImGuiPopupFlags_MouseButtonRight|ImGuiPopupFlags_NoOpenOverItems)){
        EquipmentSetCreationMenu();ImGui::EndPopup();
    }
    ImGui::EndChild(); // results
    ImGui::EndChild(); // anchored pane
    if(split.Divider("##equipment_set_split",Browse().equipmentSetWidth))SaveSettings();
    AlterEgo::UI::BeginChild("##equipment_set_detail",ImVec2(0,0),true);
    if(!selected){Browse().setSelectedId.clear();ImGui::TextDisabled("Select an equipment set.");}
    else{
    const auto id=selected->value("id",std::string()),name=selected->value("name",id);
    if(!selectedVisible)ImGui::TextDisabled("Selected set is outside current search.");
    ImGui::TextWrapped("%s",name.c_str());
    const int users=usage[id];
    ImGui::TextDisabled("Used by %d Loadout(s)",users);
    if(RenderActionButton("Edit##equipment_set"))RunEquipmentSetAction(EquipmentSetAction::Edit,*selected,users);
    UI::SameLineIfActionFits("Rename");
    if(RenderActionButton("Rename##equipment_set"))RunEquipmentSetAction(EquipmentSetAction::Rename,*selected,users);
    UI::SameLineIfActionFits("Duplicate");
    if(RenderActionButton("Duplicate##equipment_set"))RunEquipmentSetAction(EquipmentSetAction::Duplicate,*selected,users);
    UI::SameLineIfActionFits("Delete");
    const auto reason="Used by "+std::to_string(users)+" Loadout(s). Detach references first.";
    if(UI::AvailableActionButton("Delete##equipment_set",UI::ButtonRole::Destructive,users==0,reason.c_str()))
        RunEquipmentSetAction(EquipmentSetAction::Delete,*selected,users);
    ImGui::Separator();
    AlterEgo::UI::BeginChild("##equipment_set_detail_scroll",ImVec2(0,0),false);
    for(const auto& l:doc.at("loadouts"))if(l.value("equipment_set_id",std::string())==id)
        ImGui::BulletText("%s",l.at("metadata").value("name",l.value("id",std::string())).c_str());
    if(ImGui::BeginTable("##equipment_set_refs",2,ImGuiTableFlags_SizingStretchProp)) {
        ReferenceTableColumns();
        const auto refs=ComponentUIRefs(*selected);
        for(int i:kEquipmentReferenceOrder){
            const std::string kind=kComponentKinds[i].kind;
            RenderReferencePreviewRow(doc,kind,ComponentUIRef(refs,kind),"",false,true,"Not included");
        }
        ImGui::EndTable();
    }
    ImGui::TextWrapped("Not included: linked Loadouts keep their own selections.");
    if(UI::BeginCombo("##equipment_set_apply","Apply to Loadout...")) {
        for(const auto& loadout:doc.at("loadouts")) {
            const auto target=loadout.value("id",std::string());
            ImGui::PushID(target.c_str());
            if(UI::EntityOption((loadout.at("metadata").value("name",target)+"##"+target).c_str(),false,[&]{for(const auto& b:AlterEgo::GW2API::GetSavedBuilds())if(b.id==target){SavedLoadoutSelectorActions(b,nullptr);break;}})){
                if(BeginReferenceEditor(loadout,false))DraftSelectEquipmentSet(doc,id);
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    ImGui::EndChild();
    }
    ImGui::EndChild();
    auto findSet=[&](const std::string& key){return std::find_if(sets.begin(),sets.end(),[&](const auto& set){return set.value("id",std::string())==key;});};
    if(g_SetDeletePending){g_SetDeletePending=false;ImGui::OpenPopup("Delete equipment set?");}
    if(UI::BeginConfirmationModal("Delete equipment set?","Delete")){
        const bool valid=g_SetDeleteTarget.Current(GW2API::GetBuildLibraryRevision())&&usage[g_SetDeleteTarget.id]==0&&findSet(g_SetDeleteTarget.id)!=sets.end();
        ImGui::TextWrapped("Delete unused set '%s'? Its components are retained.",g_SetDeleteTarget.name.c_str());
        if(!valid)ImGui::TextWrapped("Library changed or the set is referenced. Cancel and review again.");
        const auto action=UI::ConfirmCancel("set_delete",valid,"Delete","Library changed or referenced.",g_SetDeleteError.c_str());
        if(action==UI::EditAction::Save){
            if(GW2API::RemoveEquipmentSet(g_SetDeleteTarget.id,g_SetDeleteTarget.revision)){
                if(Browse().setSelectedId==g_SetDeleteTarget.id)Browse().setSelectedId.clear();
                g_SetDeleteTarget={};ImGui::CloseCurrentPopup();
            }else g_SetDeleteError="Could not delete the Equipment Set. Original data retained.";
        }else if(action==UI::EditAction::Cancel||UI::EditorEscape()){g_SetDeleteTarget={};ImGui::CloseCurrentPopup();}
        ImGui::EndPopup();
    }
}

static void ProcessComponentUICommand() {
    if (g_ComponentCommand.type == ComponentUICommand::None) return;
    const auto command = g_ComponentCommand;
    g_ComponentCommand = ComponentUICommand{};
    const bool fromReferenceEditor=g_ReferenceEditor.queued;
    g_ReferenceEditor.queued=false;
    const bool fromEditor = g_ComponentEditorSaveQueued;
    g_ComponentEditorSaveQueued = false;
    bool success = false;
    using API = AlterEgo::GW2API;
    if (command.expected_revision && command.expected_revision!=API::GetBuildLibraryRevision()) {
        g_ComponentStatus="Library changed; reopen the editor or review duplicates again.";
        if(fromEditor) {g_ComponentEditorError=g_ComponentStatus;g_ComponentEditorOpen=true;}
        if(fromReferenceEditor){g_ReferenceEditor.error=g_ComponentStatus;g_ReferenceEditor.open=true;}
        if(APIDefs) APIDefs->GUI_SendAlert(g_ComponentStatus.c_str());
        return;
    }
    switch (command.type) {
    case ComponentUICommand::CreateSet:
        success=API::CreateEquipmentSet(command.name,command.data.at("refs").get<ReferenceMap>(),command.expected_revision,&Browse().setSelectedId);
        if(success){g_EquipmentSetSearch.clear();MarkNavigation();}
        break;
    case ComponentUICommand::SaveSetDraft:
        success=API::SaveEquipmentSetDraft(command.loadout_id,command.name,command.data.at("refs").get<ReferenceMap>(),command.expected_revision);
        break;
    case ComponentUICommand::SaveReferences:
        success=API::SaveLoadoutReferenceDraft(command.loadout_id,command.component_id,command.data.at("fashion").get<std::string>(),command.data.at("refs").get<ReferenceMap>(),command.expected_revision);
        break;
    case ComponentUICommand::ApplySet:
        success=API::ApplyEquipmentSet(command.loadout_id,command.component_id);
        break;
    case ComponentUICommand::DetachSet:
        success=API::DetachEquipmentSet(command.loadout_id);
        break;
    case ComponentUICommand::SaveSet:
        success=API::SaveLoadoutAsEquipmentSet(command.loadout_id,command.name,&Browse().setSelectedId,command.data.get<std::set<std::string>>());
        if(success){Browse().collection=3;MarkNavigation();}
        break;
    case ComponentUICommand::DuplicateSet:
        success=API::DuplicateEquipmentSet(command.component_id,command.name,&Browse().setSelectedId,command.expected_revision);
        break;
    case ComponentUICommand::AssignSetPart:
        success=API::AssignEquipmentSetComponent(command.loadout_id,command.kind,command.component_id,command.expected_revision);
        break;
    case ComponentUICommand::RenameSet:
        success=API::RenameEquipmentSet(command.component_id,command.name);
        break;
    case ComponentUICommand::RemoveSet:
        success=API::RemoveEquipmentSet(command.component_id,command.expected_revision);
        if(success&&Browse().setSelectedId==command.component_id)Browse().setSelectedId.clear();
        break;
    case ComponentUICommand::Consolidate:
        success=API::ConsolidateLoadoutComponent(command.kind,command.component_id,command.loadout_id,command.expected_revision);
        break;
    case ComponentUICommand::Assign:
        success = API::AssignLoadoutComponent(
            command.loadout_id, command.kind, command.component_id);
        break;
    case ComponentUICommand::ReuseEdited:
    case ComponentUICommand::CopyEditedForLoadout:
        if (command.type == ComponentUICommand::ReuseEdited)
            success = API::ReuseEditedLoadoutComponent(command.loadout_id, command.kind,
                command.component_id, command.candidate_id, command.data, command.expected_revision,&command.reviewedBaseStances);
        else
            success = API::CopyEditedLoadoutComponent(
                command.loadout_id, command.kind, command.component_id,
                command.name, command.data,command.expected_revision,command.nameOrigin,&command.reviewedBaseStances);
        if (success && Browse().collection == 2) {
            const auto& latest = ComponentUISnapshot();
            const auto* target = ComponentUIFindLoadout(latest, command.loadout_id);
            if (target && target->contains("refs"))
                ComponentUIOpenLibrary(command.kind,
                    target->at("refs").value(command.kind, std::string()));
        }
        break;
    case ComponentUICommand::SetFashion:
        success = API::SetLoadoutFashion(command.loadout_id, command.component_id);
        break;
    case ComponentUICommand::Create: {
        std::string savedId;
        success = API::CreateLoadoutComponent(command.kind, command.name, command.data,
                                              &savedId,false,{},command.nameOrigin,command.generateName);
        if (success && !savedId.empty()) ComponentUIOpenLibrary(command.kind, savedId);
        break;
    }
    case ComponentUICommand::Duplicate:
        success = API::DuplicateLoadoutComponent(
            command.kind, command.component_id, command.name);
        break;
    case ComponentUICommand::Rename:
        success = API::RenameLoadoutComponent(
            command.kind, command.component_id, command.name,command.expected_revision,command.nameOrigin);
        break;
    case ComponentUICommand::EditShared:
        success = API::EditAndRenameLoadoutComponent(
            command.kind, command.component_id, command.name, command.data,command.expected_revision,command.nameOrigin,&command.reviewedBaseStances);
        break;
    case ComponentUICommand::ImportPortableComponent: {
        std::string savedId;
        success=API::ImportPortableComponent(command.data,&savedId);
        if(success&&!savedId.empty())ComponentUIOpenLibrary(command.kind,savedId);
        break;
    }
    case ComponentUICommand::ImportPortableLoadout:
        success = API::ImportPortableLoadout(command.data);
        if (success) {
            Browse().collection = 0;MarkNavigation();
            const auto& builds = API::GetSavedBuilds();
            if (!builds.empty()) Browse().selectedId=builds.back().id;
            Browse().detailsFetched = false;
        }
        break;
    case ComponentUICommand::RemoveUnused:
        success=API::DeleteUnusedLoadoutComponent(command.kind,command.component_id,command.expected_revision);
        if (success && g_ComponentSelectedKind==command.kind && g_ComponentSelectedId == command.component_id)
            g_ComponentSelectedId.clear();
        break;
    default: break;
    }
    if (success) {
        if(fromReferenceEditor)g_ReferenceEditor={};
        Browse().detailsFetched = false;
        AlterEgo::LibraryRuntime::Draft().draftId.clear();
        g_ComponentStatus.clear();
    } else {
        g_ComponentStatus = "Could not apply component change. Check component compatibility or data fields.";
        // Preserve the draft on a rejected transaction (e.g. the source
        // Loadout was reassigned while Make Private & Edit was open).
        if(fromReferenceEditor){g_ReferenceEditor.error=g_ComponentStatus;g_ReferenceEditor.open=true;}
        if (fromEditor) {
            g_ComponentEditorError = g_ComponentStatus;
            g_ComponentEditorOpen = true;
        }
    }
    if (APIDefs) APIDefs->GUI_SendAlert(success
        ? "Loadout component updated." : g_ComponentStatus.c_str());
}



static void RenderLoadoutNameEditor(){
    if(!g_LibNameTarget.id.empty()){
        using API=AlterEgo::GW2API;
        const bool valid=g_LibNameTarget.Current(API::GetBuildLibraryRevision())&&
            AlterEgo::RecordSelection::ById(API::GetSavedBuilds(),g_LibNameTarget.id)>=0;
        AlterEgo::UI::RenderNameAction("Name Loadout##loadout_name_action",g_LibNameAction,valid,
            g_LibNameAction.duplicate?"Create a separate Loadout with the same component, Equipment Set and Fashion references.":"Only the name will change.",
            [&](const std::string& name,bool duplicate){
                std::string savedId;
                const bool ok=duplicate?API::DuplicateSavedLoadout(g_LibNameTarget.id,name,g_LibNameTarget.revision,&savedId):
                    API::RenameSavedLoadout(g_LibNameTarget.id,name,g_LibNameTarget.revision);
                if(ok){
                    if(duplicate){Browse().selectedId=savedId;Browse().revealId=savedId;NavigateToLibraryCollection(0);}
                    Browse().detailsFetched=false;AlterEgo::LibraryRuntime::Draft().draftId.clear();g_LibNameTarget={};
                }
                return ok;
            });
        if(!g_LibNameAction.open)g_LibNameTarget={};
    }
}
bool OtherLibraryEditorOpen(){
    return FashionController().view.dialog||g_ComponentEditorOpen||g_ComponentEditorSaveQueued||
        !g_ComponentNameTarget.id.empty()||!g_LibNameTarget.id.empty()||!g_SetNameTarget.id.empty()||
        g_ReferenceEditor.open||g_ReferenceEditor.queued||g_SaveLibDialogOpen||g_NewBuildDialogOpen;
}
bool LibraryDraftOpen(){
    return AlterEgo::LibraryRuntime::Draft().mode||AlterEgo::LibraryRuntime::Draft().gearDialogOpen||OtherLibraryEditorOpen()||g_LibShowImport;
}

void RenderLibraryImportDialog() {
    // Keep the import form and its asynchronous palette-data retry inside a
    // modal; it no longer shifts the library list and details while open.
    if (g_LibShowImport && !ImGui::IsPopupOpen("Import to Library##lib"))
        ImGui::OpenPopup("Import to Library##lib");
    const ImVec2 popupDisplay = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(
        ImVec2(popupDisplay.x * 0.5f, popupDisplay.y * 0.5f),
        ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(550.0f, 0.0f), ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal("Import to Library##lib", &g_LibShowImport,
                              ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Build, wardrobe chat link, or URL");
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
        AlterEgo::UI::InputTextMultiline("##import_link", g_LibImportBuf,
            sizeof(g_LibImportBuf), ImVec2(-1.0f, 75.0f));
        if (g_LibImportBuf[0] == '\0') {
            // ImGui 1.80 has no InputTextMultilineWithHint. Draw the hint on
            // top of the *empty* multiline input, with the normal disabled-text
            // color and font; the native input remains the only hit target.
            const ImVec2 from = ImGui::GetItemRectMin();
            const ImVec2 to = ImGui::GetItemRectMax();
            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->PushClipRect(from, to, true);
            const ImVec2 pad = ImGui::GetStyle().FramePadding;
            dl->AddText(ImVec2(from.x + pad.x + 2.0f, from.y + pad.y + 1.0f),
                ImGui::GetColorU32(ImGuiCol_TextDisabled),
                AlterEgo::BuildRelay::ImportHint());
            dl->PopClipRect();
        }

        ImGui::TextUnformatted(AlterEgo::BuildRelay::ImportNameLabel());
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
        AlterEgo::UI::InputText("##import_name", g_LibImportName, sizeof(g_LibImportName));
        const std::string importInput(g_LibImportBuf);
        const bool sourceUrl = importInput.find("://") != std::string::npos;
        const bool wardrobe = AlterEgo::ChatLink::DetectType(importInput) == AlterEgo::LINK_WARDROBE_TMPL;
        if (!sourceUrl && !wardrobe) {
            ImGui::TextUnformatted("Game modes");
            RenderGameModeSelector("import-modes", g_LibImportModes);
        }
        ImGui::Spacing();
        ImGui::TextDisabled("Chat: %s (optional)",
            ChatAddonConnected() ? "Connected" : "Not detected");
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Events: Chat integration is optional. Install it from the Nexus addon library to import links shared in GW2 chat.");

        // Auto-retry once the profession's palette data finishes loading
        bool autoRetry = false;
        if (g_LibImportPending && !g_LibImportPendingProfession.empty() &&
            AlterEgo::GW2API::HasPaletteData(g_LibImportPendingProfession)) {
            g_LibImportPending = false;
            g_LibImportPendingProfession.clear();
            autoRetry = true;
        }

        ImGui::Spacing();
        if ((RenderActionButton("Import##libSnow") || autoRetry) && !g_BuildSourceBusy) {
            std::string input(g_LibImportBuf);
            std::string name(g_LibImportName);
            if (input.empty()) {
                g_LibImportError = AlterEgo::BuildRelay::EmptyImportError();
            } else if (input.find("://") != std::string::npos) {
                std::string url = AlterEgo::SnowCrows::NormalizeUrl(input);
                if (url.empty()) url = AlterEgo::MetaBattle::NormalizeUrl(input);
                if (url.empty())
                    g_LibImportError = "Use a Snow Crows or MetaBattle build-page URL.";
                else {
                    FetchBuildSource(url);
                    g_LibImportError.clear();
                }
            } else if (AlterEgo::ChatLink::DetectType(input) == AlterEgo::LINK_WARDROBE_TMPL) {
                if (FashionController().StartFashionImport(input, name)) {
                    g_LibShowImport = false;
                    ImGui::CloseCurrentPopup();
                    NavigateToLibraryCollection(1);
                    g_LibImportBuf[0] = '\0';
                    g_LibImportName[0] = '\0';
                    g_LibImportError.clear();
                } else {
                    g_LibImportError = "Invalid or truncated Wardrobe Template chat link.";
                }
            } else {
                // Try shared build format (AE2, relay code, or chat link)
                AlterEgo::SavedBuild sharedBuild;
                std::string sharedError;
                if (ImportSharedBuild(input, sharedBuild, sharedError)) {
                    // If the user entered a name, honour it (AE2/relay imports
                    // fall back to the profession as a placeholder otherwise).
                    if (!name.empty()) sharedBuild.name = name;
                    sharedBuild.game_modes = g_LibImportModes;
                    sharedBuild.game_mode = g_LibImportModes.front();
                    int newIdx = SaveImportedBuild(std::move(sharedBuild),g_LibImportError);
                    if(newIdx>=0){
                        g_LibShowImport = false;
                        ImGui::CloseCurrentPopup();
                        g_LibImportBuf[0] = '\0';
                        g_LibImportName[0] = '\0';
                        g_LibImportError.clear();
                        SelectLoadoutAt(newIdx); NavigateToLibraryCollection(0);
                        Browse().detailsFetched = false;
                        if (APIDefs) APIDefs->GUI_SendAlert("Shared build imported!");
                    }
                } else if (!sharedError.empty()) {
                    // Shared format detected but failed. If the failure is just
                    // that the palette is still loading, arm an auto-retry so
                    // the import happens once the data arrives.
                    if (sharedError.rfind("Loading ", 0) == 0) {
                        // Extract profession from "Loading <Prof> skill data..."
                        size_t end = sharedError.find(' ', 8);
                        if (end != std::string::npos) {
                            g_LibImportPendingProfession = sharedError.substr(8, end - 8);
                            g_LibImportPending = true;
                        }
                    }
                    g_LibImportError = sharedError;
                } else {
                    // Not a shared format — try as chat link
                    if (name.empty()) {
                        g_LibImportError = "Enter a build name (required for chat links).";
                    } else {
                        auto linkType = AlterEgo::ChatLink::DetectType(input);
                        if (linkType != AlterEgo::LINK_BUILD) {
                            g_LibImportError = "Not a recognized build or wardrobe format.";
                        } else {
                            AlterEgo::DecodedBuildLink raw;
                            if (!AlterEgo::ChatLink::DecodeBuild(input, raw)) {
                                g_LibImportError = "Failed to decode build link.";
                            } else {
                                std::string prof = ProfessionFromCode(raw.profession);
                                if (prof == "Unknown") {
                                    g_LibImportError = "Unknown profession in link.";
                                } else if (!AlterEgo::GW2API::HasPaletteData(prof)) {
                                    AlterEgo::GW2API::FetchProfessionPaletteAsync(prof,true);
                                    g_LibImportError = "Loading " + prof + " skill data... try again in a moment.";
                                } else {
                                    AlterEgo::SavedBuild build;
                                    if (DecodeBuildLink(input, name,
                                            g_LibImportModes.front(), build)) {
                                        build.game_modes = g_LibImportModes;
                                        int newIdx = SaveImportedBuild(std::move(build),g_LibImportError);
                                        if(newIdx>=0){
                                            g_LibShowImport = false;
                                            ImGui::CloseCurrentPopup();
                                            g_LibImportBuf[0] = '\0';
                                            g_LibImportName[0] = '\0';
                                            g_LibImportError.clear();
                                            SelectLoadoutAt(newIdx); NavigateToLibraryCollection(0);
                                            Browse().detailsFetched = false;
                                            if (APIDefs) APIDefs->GUI_SendAlert("Build imported!");
                                        }
                                    } else {
                                        g_LibImportError = "Failed to decode build.";
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        ImGui::SameLine();
        if (RenderActionButton("Cancel##libSnow")) {
            g_LibShowImport = false;
            g_LibImportPending = false;
            g_LibImportPendingProfession.clear();
            g_LibImportError.clear();
            ImGui::CloseCurrentPopup();
        }
        if (g_BuildSourceBusy)
            ImGui::TextDisabled("Fetching build source...");
        if (!g_LibImportError.empty())
            ImGui::TextColored(ImGui::GetStyleColorVec4(ImGuiCol_Text),
                               "%s", g_LibImportError.c_str());
        ImGui::EndPopup();
    }
    if (!g_LibShowImport) {
        g_LibImportPending = false;
        g_LibImportPendingProfession.clear();
    }

    ImGui::Spacing();


}

static void LoadoutCreationMenu(){
    using namespace AlterEgo::UI;
    const bool ready=!LibraryDraftOpen();
    if(MenuAction("New",MenuIcon::New,ready,"Finish the current Library editor first.")){
        OpenNewBuildDialog();
    }
    if(MenuAction("Paste",MenuIcon::Paste,ready,"Finish the current Library editor first."))PastePortableLoadout();
}
static void RenderBuildLibrary() {
    const auto& builds = AlterEgo::GW2API::GetSavedBuilds();

    // Left panel: build list, Right panel: preview
    const AlterEgo::UI::SplitPanel split(Browse().loadoutWidth,220.f);

    // Defer drag operations until neither pane holds a reference to a build.
    std::string pendingGroup, pendingGroupTarget;
    std::string pendingItemId, pendingItemTarget;
    bool pendingGroupAfter = false, pendingItemAfter = false;
    bool selectedMatches=false;
    AlterEgo::UI::BeginAnchoredListPane("LibList", ImVec2(split.left, 0));
    {
        AlterEgo::UI::SearchToolbar("loadouts", "Search loadouts...", Browse().search,
            [&] {
                AlterEgo::UI::FilterChips chips;
                for(const auto& mode:Browse().modes)
                    chips.push_back({"mode:"+mode,mode,[mode]{Browse().modes.erase(mode);SaveSession();}});
                return chips;
            },
            [&] {
                std::vector<std::pair<std::string,std::string>> options;
                for(const auto& mode:AlterEgo::LibraryFilter::Modes())options.emplace_back(mode,mode);
                if(AlterEgo::UI::MultiFilterChoice("Game mode",Browse().modes,options))SaveSession();
            },
            [&] {Browse().modes.clear();SaveSession();});
        ImGui::Separator();
        AlterEgo::UI::BeginAnchoredListResults();

        if (builds.empty()) {
            ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f),
                "No saved Loadouts.\nUse Library > New or\nImport from Link / URL\nto add one.");
        }
        // Build one visual profession section for every distinct profession.
        // Existing JSON is still a flat array and retains the original order.
        struct LibraryGroup {
            std::string profession;
            std::vector<int> visible;
            int total = 0;
        };
        std::vector<LibraryGroup> groups;
        std::unordered_map<std::string, size_t> groupLookup;
        auto searchWords=AlterEgo::Search::Words(Browse().search);
        const auto matchesSearch=[&](const auto& b){
            if(searchWords.empty())return true;
            std::vector<std::string> fields{b.name,b.profession};
            for(const auto& specialization:b.specializations){
                const auto info=AlterEgo::GW2API::GetSpecInfo(specialization.spec_id);
                if(info)fields.push_back(info->name);
            }
            return AlterEgo::Search::MatchesFields(searchWords,fields);
        };
        // Explicit open/create/duplicate reveals the selected record, but
        // Back/Forward restores the captured scroll and filters instead.
        const auto revealId=Browse().revealId;
        if(!revealId.empty()&&revealId==Browse().selectedId){
            const auto index=AlterEgo::RecordSelection::ById(builds,revealId);
            if(index>=0){
                const auto& target=builds[index];
                bool changed=AlterEgo::GroupBrowse::Reveal(Browse().collapsedProfessions,target.profession,true);
                if(!GameModeMatchesFilter(target,Browse().modes)){Browse().modes.clear();changed=true;}
                if(!matchesSearch(target)){Browse().search[0]='\0';searchWords.clear();}
                if(changed)SaveSession();
            }
        }
        const bool searching=!searchWords.empty();
        for (int i = 0; i < static_cast<int>(builds.size()); ++i) {
            const auto& b = builds[i];
            auto found = groupLookup.find(b.profession);
            if (found == groupLookup.end()) {
                const size_t index = groups.size();
                found = groupLookup.emplace(b.profession, index).first;
                groups.push_back(LibraryGroup{b.profession, {}, 0});
            }
            LibraryGroup& group = groups[found->second];
            ++group.total;
            if (!GameModeMatchesFilter(b, Browse().modes)) continue;
            if(!matchesSearch(b))continue;
            group.visible.push_back(i);
            if(b.id==Browse().selectedId)selectedMatches=true;
        }

        bool anyGroupDrawn = false;
        for (const auto& group : groups) {
            if (group.visible.empty()) continue;
            const std::string& profession = group.profession;
            ImGui::PushID(profession.c_str());
            if (anyGroupDrawn) ImGui::Spacing();
            anyGroupDrawn = true;
            const bool expanded = AlterEgo::GroupBrowse::Expanded(Browse().collapsedProfessions,profession,true,searching);

            // No sidebar font override: same heading scale, disclosure chevron,
            // and vertical metrics as Vault and Clears.
            if (AlterEgo::CompletionTheme::CenteredSectionToggle(
                    expanded, profession.c_str()) && AlterEgo::GroupBrowse::Toggle(Browse().collapsedProfessions,profession,searching)) SaveSession();
            const std::string displayName =
                profession == "Necromancer" ? "Necro" : profession;
            const std::string count = std::to_string(group.visible.size());
            const uint32_t iconId = GetProfessionIconId(profession);
            const char* iconUrl = GetProfessionIconUrl(profession);
            if (iconId && !iconUrl)
                AlterEgo::GW2API::FetchProfessionInfoAsync(profession);
            Texture_t* tex = AlterEgo::IconManager::GetOrRequestIcon(iconId,iconUrl?iconUrl:"",true);
            AlterEgo::CompletionTheme::SectionHeading(displayName.c_str(), nullptr,
                count.c_str(), AlterEgo::CompletionTheme::kAvailableText,
                tex && tex->Resource ? tex->Resource : nullptr, 18.0f);

            // SectionHeading lays out the real row. This overlay makes the
            // title draggable while leaving the disclosure chevron fully clickable.
            const auto heading=AlterEgo::CompletionTheme::BeginHeadingTarget("##moveProfession");
            const auto headerMin=heading.min,headerMax=heading.max;
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Drag to reorder %s and all its builds. Right-click to create a build.",
                    profession.c_str());
            if (!AlterEgo::LibraryRuntime::Draft().mode && ImGui::BeginPopupContextItem("##profession_actions")) {
                if (AlterEgo::UI::MenuAction("New",AlterEgo::UI::MenuIcon::New,!OtherLibraryEditorOpen(),"Finish the current Library editor first.")) g_NewBuildProfessionPending = profession;
                ImGui::EndPopup();
            }
            if (!AlterEgo::LibraryRuntime::Draft().mode && ImGui::BeginDragDropSource(ImGuiDragDropFlags_None)) {
                ImGui::SetDragDropPayload("AE_BUILD_GROUP",
                    profession.c_str(), profession.size()+1);
                ImGui::Text("Move %s (%d builds)", profession.c_str(), group.total);
                ImGui::EndDragDropSource();
            }
            if (!AlterEgo::LibraryRuntime::Draft().mode && ImGui::BeginDragDropTarget()) {
                const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(
                    "AE_BUILD_GROUP", ImGuiDragDropFlags_AcceptBeforeDelivery |
                                      ImGuiDragDropFlags_AcceptNoDrawDefaultRect);
                if (payload && payload->Data && payload->DataSize > 0) {
                    const std::string moved(static_cast<const char*>(payload->Data));
                    if (moved != profession) {
                        const bool after = ImGui::GetMousePos().y >=
                            (headerMin.y+headerMax.y)*0.5f;
                        const float y = after ? headerMax.y : headerMin.y;
                        ImGui::GetWindowDrawList()->AddLine(
                            ImVec2(headerMin.x,y), ImVec2(headerMax.x,y),
                            IM_COL32(100,180,255,240), 2.0f);
                        if (payload->IsDelivery()) {
                            pendingGroup = moved;
                            pendingGroupTarget = profession;
                            pendingGroupAfter = after;
                        }
                    }
                }
                ImGui::EndDragDropTarget();
            }
            AlterEgo::CompletionTheme::EndHeadingTarget(heading);
            if (!expanded) { ImGui::PopID(); continue; }

            for (const int i : group.visible) {
                const auto& b = builds[i];
            ImGui::PushID(b.id.c_str());
            bool selected=(Browse().selectedId==b.id);
            ImVec4 bProfColor = GetProfessionColor(b.profession);

            // ===== Compact row card =====
            float rowH = 30.0f;
            ImVec2 cmin = ImGui::GetCursorScreenPos();
            float availW = ImGui::GetContentRegionAvail().x;
            ImVec2 cmax(cmin.x + availW, cmin.y + rowH);

            ImGui::InvisibleButton("##buildrow", ImVec2(availW, rowH));
            if(selected&&AlterEgo::GroupBrowse::ConsumeReveal(Browse().revealId,b.id))ImGui::SetScrollHereY(.5f);
            bool hovered = ImGui::IsItemHovered();
            bool clicked = ImGui::IsItemClicked()||ImGui::IsItemClicked(ImGuiMouseButton_Right);

            ImDrawList* dl = ImGui::GetWindowDrawList();

            // Background
            if (selected) {
                dl->AddRectFilled(cmin, cmax, IM_COL32(80, 64, 28, 70), 3.0f);
            } else if (hovered) {
                dl->AddRectFilled(cmin, cmax, IM_COL32(255, 255, 255, 18), 3.0f);
            }
            // Selection outline
            if (selected) {
                dl->AddRect(cmin, cmax, IM_COL32(232, 196, 122, 180), 3.0f, 0, 1.0f);
            }

            // Profession-coloured 2px left accent
            ImU32 accentCol = ImGui::ColorConvertFloat4ToU32(
                ImVec4(bProfColor.x, bProfColor.y, bProfColor.z,
                    selected ? 1.0f : (hovered ? 0.8f : 0.55f)));
            dl->AddRectFilled(ImVec2(cmin.x, cmin.y + 2),
                              ImVec2(cmin.x + 2, cmax.y - 2), accentCol);

            // Same qualified saved identity as header and Compare.
            const auto eliteSpec=SavedBuildIdentityElite(b);
            const uint32_t eliteSpecId=eliteSpec?eliteSpec->id:0;
            // If we have a spec id but no info yet, kick off a fetch so we can
            // tell whether it's elite next frame.
            {
                std::vector<uint32_t> toFetch;
                for (int s = 0; s < 3; s++) {
                    uint32_t sid = b.specializations[s].spec_id;
                    if (sid && !AlterEgo::GW2API::GetSpecInfo(sid)) toFetch.push_back(sid);
                }
                if (!toFetch.empty()) AlterEgo::GW2API::FetchSpecDetailsAsync(toFetch);
            }

            // Icon (18px), priority-loaded. Prefer the elite spec's emblem
            // when present; fall back to the profession icon.
            const float iconSz = 18.0f;
            float iconX = cmin.x + 8.0f;
            float iconY = cmin.y + (rowH - iconSz) * 0.5f;
            Texture_t* iconTex = nullptr;
            if (eliteSpecId) {
                uint32_t specIconId = 2000000u + eliteSpecId;
                iconTex = AlterEgo::IconManager::GetOrRequestIcon(specIconId,eliteSpec?eliteSpec->profession_icon_big_url:"",true);
            }
            if (!iconTex || !iconTex->Resource) {
                uint32_t profIconId = GetProfessionBigIconId(b.profession);
                const auto prof = AlterEgo::GW2API::GetProfessionInfo(b.profession);
                iconTex = AlterEgo::IconManager::GetOrRequestIcon(profIconId,prof?prof->icon_big_url:"",true);
            }
            if (iconTex && iconTex->Resource) {
                dl->AddImage(iconTex->Resource,
                    ImVec2(iconX, iconY), ImVec2(iconX + iconSz, iconY + iconSz),
                    ImVec2(0,0), ImVec2(1,1),
                    selected ? IM_COL32(255, 255, 255, 255) : IM_COL32(220, 220, 220, 220));
            } else {
                // Fallback: profession-coloured tile with a dim ring
                dl->AddRectFilled(ImVec2(iconX, iconY), ImVec2(iconX + iconSz, iconY + iconSz),
                    ImGui::ColorConvertFloat4ToU32(ImVec4(bProfColor.x * 0.25f, bProfColor.y * 0.25f, bProfColor.z * 0.25f, 0.7f)), 2.0f);
                dl->AddRect(ImVec2(iconX, iconY), ImVec2(iconX + iconSz, iconY + iconSz),
                    accentCol, 2.0f, 0, 1.0f);
            }

            // Game-mode chip (right side)
            const char* mode = GameModeLabel(b.game_mode);
            const int extraModes = b.game_modes.size() > 1 ? (int)b.game_modes.size() - 1 : 0;
            const std::string modeText = extraModes ? std::string(mode) + " +" + std::to_string(extraModes) : std::string(mode);
            ImU32 chipFg, chipBg, chipBorder;
            switch (b.game_mode) {
                case AlterEgo::GameMode::PvE:
                    chipFg = IM_COL32(160, 220, 170, 255);
                    chipBg = IM_COL32(40, 70, 45, 200);
                    chipBorder = IM_COL32(120, 200, 130, 200);
                    break;
                case AlterEgo::GameMode::WvW:
                    chipFg = IM_COL32(230, 160, 160, 255);
                    chipBg = IM_COL32(70, 30, 30, 200);
                    chipBorder = IM_COL32(200, 110, 110, 200);
                    break;
                case AlterEgo::GameMode::PvP:
                    chipFg = IM_COL32(240, 220, 130, 255);
                    chipBg = IM_COL32(70, 60, 18, 200);
                    chipBorder = IM_COL32(220, 190, 90, 200);
                    break;
                case AlterEgo::GameMode::Raid:
                    chipFg = IM_COL32(232, 196, 122, 255);
                    chipBg = IM_COL32(60, 44, 18, 200);
                    chipBorder = IM_COL32(200, 160, 90, 200);
                    break;
                case AlterEgo::GameMode::Fractal:
                    chipFg = IM_COL32(140, 220, 240, 255);
                    chipBg = IM_COL32(20, 60, 75, 200);
                    chipBorder = IM_COL32(100, 180, 220, 200);
                    break;
                default:
                    chipFg = IM_COL32(190, 180, 160, 230);
                    chipBg = IM_COL32(40, 40, 44, 180);
                    chipBorder = IM_COL32(120, 110, 90, 170);
                    break;
            }
            ImVec2 mSz = ImGui::CalcTextSize(modeText.c_str());
            float chipPadX = 6.0f, chipPadY = 2.0f;
            float chipW = mSz.x + chipPadX * 2;
            float chipH = mSz.y + chipPadY * 2;
            ImVec2 chipMin(cmax.x - 8.0f - chipW, cmin.y + (rowH - chipH) * 0.5f);
            ImVec2 chipMax(chipMin.x + chipW, chipMin.y + chipH);
            dl->AddRectFilled(chipMin, chipMax, chipBg, 3.0f);
            dl->AddRect(chipMin, chipMax, chipBorder, 3.0f, 0, 1.0f);
            dl->AddText(ImVec2(chipMin.x + chipPadX, chipMin.y + chipPadY), chipFg, modeText.c_str());

            // Build name (clipped between icon and chip)
            float nameX = iconX + iconSz + 8.0f;
            float nameEndX = chipMin.x - 8.0f;
            ImU32 nameCol = selected ? IM_COL32(245, 220, 150, 255)
                          : hovered  ? IM_COL32(245, 240, 220, 255)
                                     : IM_COL32(225, 220, 205, 255);
            ImVec2 nSz = ImGui::CalcTextSize(b.name.c_str());
            float nameY = cmin.y + (rowH - nSz.y) * 0.5f;
            dl->PushClipRect(ImVec2(nameX, cmin.y), ImVec2(nameEndX, cmax.y), true);
            dl->AddText(ImVec2(nameX, nameY), nameCol, b.name.c_str());
            dl->PopClipRect();

            // Hover tooltip: full name (if clipped) + elite spec (if any)
            if (hovered) {
                bool nameOverflowed = nSz.x > (nameEndX - nameX);
                bool hasSpec = eliteSpec && !eliteSpec->name.empty();
                if (nameOverflowed || hasSpec) {
                    ImGui::BeginTooltip();
                    ImGui::TextUnformatted(b.name.c_str());
                    if (hasSpec) {
                        ImGui::TextColored(ImVec4(bProfColor.x, bProfColor.y, bProfColor.z, 1.0f),
                            "%s %s", eliteSpec->name.c_str(), b.profession.c_str());
                    } else {
                        ImGui::TextColored(ImVec4(bProfColor.x, bProfColor.y, bProfColor.z, 1.0f),
                            "%s", b.profession.c_str());
                    }
                    ImGui::EndTooltip();
                }
            }

            if (clicked && !AlterEgo::LibraryRuntime::Draft().mode) {
                MarkNavigation();Browse().selectedId=b.id;selectedMatches=true;
                Browse().detailsFetched = false;
            }
            if (!AlterEgo::LibraryRuntime::Draft().mode && ImGui::BeginPopupContextItem("##build_actions")) {
                using namespace AlterEgo::UI;
                LoadoutCreationMenu();ImGui::Separator();
                if(MenuAction("Edit",MenuIcon::Edit))ExecuteSavedLoadoutAction(SavedLoadoutAction::Edit,b);
                if(MenuAction("Rename",MenuIcon::Rename))ExecuteSavedLoadoutAction(SavedLoadoutAction::Rename,b);
                if(MenuAction("Duplicate",MenuIcon::Duplicate))ExecuteSavedLoadoutAction(SavedLoadoutAction::Duplicate,b);
                ImGui::Separator();RenderSavedLoadoutClipboardActions(b);
                ImGui::Separator();
                if(MenuAction("Compare",MenuIcon::Compare))ExecuteSavedLoadoutAction(SavedLoadoutAction::Compare,b);
                ImGui::Separator();
                if(MenuAction("Delete",MenuIcon::Delete))ExecuteSavedLoadoutAction(SavedLoadoutAction::Delete,b);
                ImGui::EndPopup();
            }

            // Drag an item within its own profession only. A completed drop
            // is applied after the preview pane finishes drawing.
            if (!AlterEgo::LibraryRuntime::Draft().mode && ImGui::BeginDragDropSource(ImGuiDragDropFlags_None)) {
                ImGui::SetDragDropPayload("AE_BUILD_ITEM", b.id.c_str(), b.id.size() + 1);
                ImGui::Text("%s", b.name.c_str());
                ImGui::EndDragDropSource();
            }
            if (!AlterEgo::LibraryRuntime::Draft().mode && ImGui::BeginDragDropTarget()) {
                const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(
                    "AE_BUILD_ITEM", ImGuiDragDropFlags_AcceptBeforeDelivery |
                                     ImGuiDragDropFlags_AcceptNoDrawDefaultRect);
                if (payload && payload->Data && payload->DataSize > 0) {
                    const std::string movedId(static_cast<const char*>(payload->Data));
                    const auto dragged = std::find_if(builds.begin(), builds.end(),
                        [&](const AlterEgo::SavedBuild& item) { return item.id == movedId; });
                    if (movedId != b.id && dragged != builds.end() &&
                        dragged->profession == b.profession) {
                        const bool after = ImGui::GetMousePos().y >= (cmin.y+cmax.y)*0.5f;
                        const float y = after ? cmax.y : cmin.y;
                        dl->AddLine(ImVec2(cmin.x, y), ImVec2(cmax.x, y),
                            IM_COL32(100, 180, 255, 240), 2.0f);
                        if (payload->IsDelivery()) {
                            pendingItemId = movedId;
                            pendingItemTarget = b.id;
                            pendingItemAfter = after;
                        }
                    }
                }
                ImGui::EndDragDropTarget();
            }


            ImGui::PopID();
            } // within the profession
            ImGui::PopID();
        } // profession groups
        if(Browse().revealId==revealId)Browse().revealId.clear();
        if (!AlterEgo::LibraryRuntime::Draft().mode&&ImGui::BeginPopupContextWindow("##loadout_empty_actions",
                ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems)) {
            LoadoutCreationMenu();ImGui::EndPopup();
        }
    }

    ImGui::EndChild(); // results
    ImGui::EndChild(); // anchored pane

    if(split.Divider("##liblist_splitter",Browse().loadoutWidth))SaveSettings();

    // Right panel: preview
    AlterEgo::UI::BeginChild("LibDetail", ImVec2(0, 0), true);
    const int selectedIndex=AlterEgo::RecordSelection::ById(builds,Browse().selectedId);
    if(selectedIndex>=0){
        const auto& build=builds[selectedIndex];

        // A change of record identity invalidates the existing detail demand.
        static std::string detailsForId;
        if(detailsForId!=build.id){detailsForId=build.id;Browse().detailsFetched=false;}
        // Fetch details on-demand
        if (!Browse().detailsFetched) {
            FetchDetailsForSavedBuild(build);
            // Ensure palette data for this profession
            if (!AlterEgo::GW2API::HasPaletteData(build.profession)) {
                AlterEgo::GW2API::FetchProfessionPaletteAsync(build.profession);
            }
            // Prefetch all gear-slot icons up front so the preview doesn't
            // sit on letter-badge placeholders waiting for per-slot fetches.
            {
                const char* slots[] = {
                    "Helm","Shoulders","Coat","Gloves","Leggings","Boots",
                    "WeaponA1","WeaponA2","WeaponB1","WeaponB2",
                    "Backpack","Accessory1","Accessory2","Amulet","Ring1","Ring2","Relic"
                };
                std::vector<uint32_t> gearItemIds;
                for (const char* s : slots) {
                    uint32_t id = GetGearSlotIconItemId(build, s);
                    if (id != 0) gearItemIds.push_back(id);
                }
                if (!gearItemIds.empty())
                    AlterEgo::GW2API::FetchItemDetailsAsync(gearItemIds);
            }
            Browse().detailsFetched = true;
        }

        // Inline rename + notes editing
        if (AlterEgo::LibraryRuntime::Draft().buildId != build.id) {
            AlterEgo::LibraryRuntime::Draft().buildId = build.id;
            AlterEgo::LibraryRuntime::Draft().name = build.name;
            AlterEgo::LibraryRuntime::Draft().notes = build.notes;
            // Exit edit mode when switching to a different build
            AlterEgo::LibraryRuntime::Draft().mode = false;
        }
        // Keep the editor draft in sync with the selected build, but never re-seed
        // while actively editing (that would clobber unsaved changes).
        if (!AlterEgo::LibraryRuntime::Draft().mode && AlterEgo::LibraryRuntime::Draft().draftId != build.id) { AlterEgo::LibraryRuntime::Draft().draft = build; AlterEgo::LibraryRuntime::Draft().draftId = build.id; }

        // Build identity and actions never scroll away. Only the detail
        // section below has a scroll bar.
        if(!selectedMatches)ImGui::TextDisabled("Selected Loadout is outside current filters.");
        RenderSavedBuildHeader(build, /*showEditButton=*/true);
        if(AlterEgo::LibraryRuntime::Draft().mode&&AlterEgo::LibraryRuntime::Draft().sourceRefreshDraft){
            ImGui::TextWrapped("Source refresh: proposed changes only. Review this draft before Save.");
            if(ImGui::CollapsingHeader("Source refresh details"))for(const auto& note:AlterEgo::LibraryRuntime::Draft().sourceRefreshNotes)ImGui::BulletText("%s",note.c_str());
            if(AlterEgo::LibraryRuntime::Draft().sourceInfusionOffer&&!AlterEgo::LibraryRuntime::Draft().gearDialogOpen&&RenderActionButton("Use guide infusion totals..."))ImGui::OpenPopup("##source_infusion_offer");
            if(ImGui::BeginPopup("##source_infusion_offer")){
                ImGui::TextWrapped("Replace local infusion requirements with these guide-wide terrestrial targets? Slot placement, including aquatic infusions, is removed only on Save.");
                if(AlterEgo::LibraryRuntime::Draft().sourceInfusionOffer)for(const auto& inf:*AlterEgo::LibraryRuntime::Draft().sourceInfusionOffer){
                    const auto item=AlterEgo::GW2API::GetItemInfo(inf.itemId);
                    ImGui::BulletText("%d x %s (#%u)",inf.count,item?item->name.c_str():"Metadata pending",inf.itemId);
                }
                if(AlterEgo::LibraryRuntime::Draft().sourceInfusionOffer&&RenderActionButton("Adopt guide totals")){
                    if(AlterEgo::SourceRefresh::HasLocalInfusions(AlterEgo::LibraryRuntime::Draft().draft)&&AlterEgo::GetInfusionMode(AlterEgo::LibraryRuntime::Draft().draft)!=AlterEgo::InfusionMode::Totals)
                        AlterEgo::LibraryRuntime::Draft().infusionSlotDraft=AlterEgo::LibraryRuntime::Draft().draft;
                    AlterEgo::SourceRefresh::AdoptInfusions(AlterEgo::LibraryRuntime::Draft().draft,*AlterEgo::LibraryRuntime::Draft().sourceInfusionOffer);
                    AlterEgo::LibraryRuntime::Draft().infusionTotalsDraft=AlterEgo::LibraryRuntime::Draft().draft;
                    AlterEgo::LibraryRuntime::Draft().sourceInfusionOffer.reset();AlterEgo::LibraryRuntime::Draft().sourceRefreshNotes.push_back("Guide infusion targets explicitly selected.");MarkEditDirty();ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
        }
        if (!AlterEgo::LibraryRuntime::Draft().mode && !build.import_warning.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.98f, 0.76f, 0.38f, 1.0f));
            ImGui::TextWrapped("Import needs review: %s", build.import_warning.c_str());
            ImGui::PopStyleColor();
        }
        ImGui::Separator();
        if (!AlterEgo::LibraryRuntime::Draft().mode && !build.source_url.empty()) {
            // Fixed-width adjacent actions. Only the URL consumes flexible
            // space; if the pair cannot physically fit beside it, move the
            // entire pair down together rather than resizing either button.
            const float gap=ImGui::GetStyle().ItemSpacing.x;
            const float buttonWidth=std::max(AlterEgo::UI::ActionButtonWidth("Open Source"),
                AlterEgo::UI::ActionButtonWidth("Refresh Source"));
            const float available=ImGui::GetContentRegionAvail().x;
            const float pairWidth=2*buttonWidth+gap;
            const bool inlineActions=available>=pairWidth+gap+ImGui::CalcTextSize("Source: ...").x;
            const float textWidth=std::max(1.f,inlineActions?available-pairWidth-gap:available);
            const float rowHeight=AlterEgo::UI::ActionButtonHeight();
            const auto pos=ImGui::GetCursorScreenPos();
            const float textY=pos.y+std::max(0.f,(rowHeight-ImGui::GetTextLineHeight())*.5f);
            AlterEgo::UI::DrawEllipsizedText(ImGui::GetWindowDrawList(),ImVec2(pos.x,textY),
                ImVec2(pos.x+textWidth,pos.y+rowHeight),ImGui::GetColorU32(ImGuiCol_Text),
                "Source: "+build.source_url);
            ImGui::InvisibleButton("##source_url",ImVec2(textWidth,rowHeight));
            if(ImGui::IsItemHovered())AlterEgo::UI::Hint(build.source_url.c_str());
            if(ImGui::BeginPopupContextItem("##source_url_menu")){
                if(AlterEgo::UI::MenuAction("Copy Source",AlterEgo::UI::MenuIcon::Copy))
                    CopyToClipboard(build.source_url);
                ImGui::EndPopup();
            }
            if(inlineActions)ImGui::SameLine();
            if (RenderActionButton("Open Source##snow",ImVec2(buttonWidth,0)))
                ShellExecuteA(NULL, "open", build.source_url.c_str(), NULL, NULL, SW_SHOWNORMAL);
            ImGui::SameLine();
            if (RenderActionButton("Refresh Source##snow",ImVec2(buttonWidth,0)) && !g_BuildSourceBusy)
                FetchBuildSource(build.source_url, build.id);
            if (g_BuildSourceBusy) ImGui::TextDisabled("Fetching...");
            if (!g_BuildSourceRefreshError.empty())
                ImGui::TextColored(ImVec4(1, 0.4f, 0.4f, 1), "%s", g_BuildSourceRefreshError.c_str());
            ImGui::Separator();
        }
        // The animated edit outline sits just inside the viewport boundary.
        // Keep a persistent inner gutter so labels, icons and input controls
        // never run under that outline, including in the read-only view.
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 10.0f));
        AlterEgo::UI::BeginChild("##LibDetailScroll", ImVec2(0, 0), false,
                          ImGuiWindowFlags_AlwaysUseWindowPadding);
        ImGui::PopStyleVar();

        if (AlterEgo::LibraryRuntime::Draft().mode) {
            // Resolve draft reference data for the in-place editors.
            if (AlterEgo::GW2API::GetProfessionSpecIds(AlterEgo::LibraryRuntime::Draft().draft.profession).empty())
                AlterEgo::GW2API::FetchProfessionInfoAsync(AlterEgo::LibraryRuntime::Draft().draft.profession);
            std::vector<uint32_t> cur = {
                AlterEgo::LibraryRuntime::Draft().draft.terrestrial_skills.heal,
                AlterEgo::LibraryRuntime::Draft().draft.terrestrial_skills.utilities[0],
                AlterEgo::LibraryRuntime::Draft().draft.terrestrial_skills.utilities[1],
                AlterEgo::LibraryRuntime::Draft().draft.terrestrial_skills.utilities[2],
                AlterEgo::LibraryRuntime::Draft().draft.terrestrial_skills.elite,
            };
            std::vector<uint32_t> need;
            for (uint32_t id : cur)
                if (id) need.push_back(id);
            if (!need.empty()) AlterEgo::GW2API::FetchSkillDetailsAsync(need);
        }

        ImGui::Separator();
        RenderSavedBuildPreview(build);
        ImGui::EndChild(); // ##LibDetailScroll
        // Paint the edit-state outline around the fixed viewport instead of
        // inside its scrolling contents. The 12px inner padding above reserves
        // space, so the dashes cannot overlap section labels or input text.
        if (AlterEgo::LibraryRuntime::Draft().mode) {
            ImVec2 a = ImGui::GetItemRectMin();
            ImVec2 b = ImGui::GetItemRectMax();
            a.x += 2.0f; a.y += 2.0f;
            b.x -= 2.0f; b.y -= 2.0f;
            ImDrawList* outline = ImGui::GetWindowDrawList();
            const ImU32 gold = IM_COL32(227, 196, 122, 255);
            DrawDottedLine(outline, ImVec2(a.x, a.y), ImVec2(b.x, a.y), gold, 2.0f, 6.0f, 4.0f);
            DrawDottedLine(outline, ImVec2(b.x, a.y), ImVec2(b.x, b.y), gold, 2.0f, 6.0f, 4.0f);
            DrawDottedLine(outline, ImVec2(b.x, b.y), ImVec2(a.x, b.y), gold, 2.0f, 6.0f, 4.0f);
            DrawDottedLine(outline, ImVec2(a.x, b.y), ImVec2(a.x, a.y), gold, 2.0f, 6.0f, 4.0f);
        }


        // Deferred: a cancelled brand-new build is removed here, after the preview
        // has finished using `build` (removing it mid-draw would dangle the ref).
        if (!AlterEgo::LibraryRuntime::Draft().discardNewBuildId.empty()) {
            DiscardProvisionalLoadout(AlterEgo::LibraryRuntime::Draft().discardNewBuildId,AlterEgo::LibraryRuntime::Draft().discardNewBuildRevision);
            AlterEgo::LibraryRuntime::Draft().discardNewBuildId.clear();
        }
    } else {
        Browse().selectedId.clear();
        ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "Select a Loadout from the list.");
    }
    ImGui::EndChild();

    if(g_LibDeletePending){g_LibDeletePending=false;ImGui::OpenPopup("Delete Loadout?##ctx");}
    if(AlterEgo::UI::BeginConfirmationModal("Delete Loadout?##ctx","Delete","Cancel",ImGuiWindowFlags_NoMove)){
        const auto target=g_LibDeleteTarget;
        const bool valid=target.Current(AlterEgo::GW2API::GetBuildLibraryRevision())&&AlterEgo::RecordSelection::ById(AlterEgo::GW2API::GetSavedBuilds(),target.id)>=0;
        ImGui::TextWrapped("Delete \"%s\"?",target.name.c_str());
        if(!valid)ImGui::TextWrapped("Library changed. Cancel and review again.");
        const auto action=AlterEgo::UI::ConfirmCancel("loadout_delete",valid,"Delete","Library changed; review again.",g_LibDeleteError.c_str());
        if(action==AlterEgo::UI::EditAction::Save){
            if(AlterEgo::GW2API::RemoveSavedBuild(target.id,target.revision)){
                if(Browse().selectedId==target.id)Browse().selectedId.clear();
                g_LibDeleteTarget={};ImGui::CloseCurrentPopup();
            }else g_LibDeleteError="Could not delete the selected Loadout. Original data retained.";
        }else if(action==AlterEgo::UI::EditAction::Cancel||AlterEgo::UI::EditorEscape()){
            g_LibDeleteTarget={};ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    // Post-render insertion avoids invalidating the list's references.
    if (!g_NewBuildProfessionPending.empty()&&!OtherLibraryEditorOpen()&&!AlterEgo::LibraryRuntime::Draft().mode) {
        const std::string profession = g_NewBuildProfessionPending;
        g_NewBuildProfessionPending.clear();
        auto blank = AlterEgo::GW2API::CreateBlankBuild(profession, AlterEgo::GameMode::PvE);
        const int idx = AlterEgo::GW2API::AddSavedBuild(std::move(blank));
        if (idx >= 0) {
            const auto& updated = AlterEgo::GW2API::GetSavedBuilds();
            SelectLoadoutAt(idx);
            AlterEgo::LibraryRuntime::Draft().buildId = updated[idx].id;
            EnterBuildEditMode(updated[idx]);
            AlterEgo::LibraryRuntime::Draft().isNewBuild = true;
            Browse().detailsFetched = false;
            AlterEgo::GW2API::FetchProfessionInfoAsync(profession);
            AlterEgo::GW2API::FetchProfessionPaletteAsync(profession);
        }
    }

    if (!pendingGroup.empty() || !pendingItemId.empty()) {
        const bool moved = !pendingGroup.empty()
            ? AlterEgo::GW2API::ReorderSavedBuildGroup(
                pendingGroup, pendingGroupTarget, pendingGroupAfter)
            : AlterEgo::GW2API::ReorderSavedBuildInGroup(
                pendingItemId, pendingItemTarget, pendingItemAfter);
        if(moved)SaveSession();
    }
    ProcessComponentUICommand();
}

// Share relay progress/result popups must render regardless of the selected
// main tab, because Share is now also available from Characters.
static void RenderShareRelayPopups() {
    if constexpr (!AlterEgo::BuildRelay::Enabled) return;
    // Relay code result popup (triggered by SendBuildToRelay)
    // The worker publishes strings before clearing the atomic busy flag.
    // Do not read or mutate them while a worker owns the result.
    const bool sending = g_RelaySending.load();
    if (sending) {
        ImGui::OpenPopup("Sending to Mobile...##relay");
    }
    if (!sending && !g_RelayResultCode.empty()) {
        ImGui::OpenPopup("Build Sent##relay_ok");
    }
    if (!sending && !g_RelayResultError.empty()) {
        ImGui::OpenPopup("Send Failed##relay_err");
    }

    // "Sending..." spinner popup
    if (ImGui::BeginPopupModal("Sending to Mobile...##relay", nullptr,
            ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        ImGui::Text("Uploading build to relay...");
        if (!sending) ImGui::CloseCurrentPopup(); // closes when done
        ImGui::EndPopup();
    }

    if (sending) return;
    // Success popup — show the code
    if (ImGui::BeginPopupModal("Build Sent##relay_ok", nullptr,
            ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        ImGui::Text("Enter this code in the Alter Ego mobile app,\nor share it with another player.");
        ImGui::Spacing();

        // Large centered code display
        float codeW = ImGui::CalcTextSize("W").x * 8.0f; // generous width for 4 chars with spacing
        float avail = ImGui::GetContentRegionAvail().x;
        if (avail > codeW) ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (avail - codeW) * 0.5f);
        ImGui::PushFont(nullptr); // default font, scaled below
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.9f, 0.8f, 0.5f, 1.0f));
        ImGui::SetWindowFontScale(2.0f);
        ImGui::Text("  %s", g_RelayResultCode.c_str());
        ImGui::SetWindowFontScale(1.0f);
        ImGui::PopStyleColor();
        ImGui::PopFont();

        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "Code expires in 15 minutes. Single use.");

        ImGui::Spacing();
        if (RenderGoldButton("Copy Code", ImVec2(100, 0))) {
            CopyToClipboard(g_RelayResultCode);
            if (APIDefs) APIDefs->GUI_SendAlert("Relay code copied!");
        }
        ImGui::SameLine();
        if (RenderChipButton("Done", false)) {
            g_RelayResultCode.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    // Error popup
    if (ImGui::BeginPopupModal("Send Failed##relay_err", nullptr,
            ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", g_RelayResultError.c_str());
        ImGui::Spacing();
        if (RenderChipButton("OK", false)) {
            g_RelayResultError.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

bool EditorNavigationSaving(){
    return AlterEgo::LibraryRuntime::Draft().savePending||AlterEgo::LibraryRuntime::Draft().reviewPending||g_ComponentEditorSaveQueued||g_ReferenceEditor.queued||
        g_LibShowImport; // import remains modal until its async ownership audit is complete
}

bool NavigationDraftDirty(){
    return LoadoutDraftDirty()||GearDraftDirty()||
        (g_ComponentEditorOpen&&ComponentEditorDirty())||
        (g_ReferenceEditor.open&&ReferenceEditorDirty(g_ReferenceEditor))||
        (FashionController().view.dialog&&FashionController().Dirty())||
        (g_SaveLibDialogOpen&&CaptureFormSnapshot()!=g_SaveLibBaseline)||
        NewBuildFormDirty()||
        (g_LibNameAction.open&&g_LibNameAction.Dirty())||
        (g_ComponentNameAction.open&&g_ComponentNameAction.Dirty())||
        (g_SetNameAction.open&&g_SetNameAction.Dirty());
}
bool DiscardNavigationDrafts(){
    // Commit/removal is deferred until the page has finished rendering.
    if(AlterEgo::LibraryRuntime::Draft().mode){
        if(AlterEgo::LibraryRuntime::Draft().isNewBuild&&!DiscardProvisionalLoadout(AlterEgo::LibraryRuntime::Draft().draftId,AlterEgo::LibraryRuntime::Draft().draftRevision))return false;
        CloseLoadoutDraft();
    }
    g_ComponentEditorOpen=false;g_ComponentSlotOpen=false;g_ComponentGearOpenRequested=false;
    g_ComponentCloseRequested=false;g_ComponentGearSelectedSlot.clear();g_ComponentGearRemovalPending.clear();
    g_ReferenceEditor={};FashionController().view.dialog=false;g_SaveLibDialogOpen=false;
    g_NewBuildDialogOpen=false;g_NewBuildError.clear();
    g_LibNameTarget={};g_LibNameAction={};
    g_ComponentNameTarget={};g_ComponentNameAction={};
    g_SetNameTarget={};g_SetNameAction={};
    return true;
}
void RenderComponentOpenAction(const std::string& kind, const std::string& id){
    if(AlterEgo::UI::MenuAction("Open in Components",AlterEgo::UI::MenuIcon::Open))
        RequestLibraryRecord(2,id,kind);
}
void RenderLiveSpecializations(const AlterEgo::BuildTemplate& bt){
    RenderSpecializationGrid(bt.specializations,bt.profession,false,[](int,uint32_t){},[](int,int,int){});
}
void RenderLiveSkills(const AlterEgo::BuildTemplate& bt,bool aquatic){
    RenderSkillSectionHeader(aquatic);
    RenderSkillBarPreview(AlterEgo::GW2API::ProjectLiveSkills(bt,aquatic).slots,ICON_SIZE,aquatic);
}
nlohmann::json RevenantTypedContext(const AlterEgo::BuildTemplate& build,const AlterEgo::SkillEdit::CompanionProjection& slots){
    return RevenantContextFor(build,slots);
}
void DemandBuildReferenceMetadata(const AlterEgo::SavedBuild& build){DemandBuildMetadataFor(build);}
bool CaptureOpen(){return g_SaveLibDialogOpen;}
void CaptureLibraryNavigation(NavigationSnapshot& s){
    s.collection=Browse().collection;
    if(s.collection==0){
        s.id=Browse().selectedId;
        s.search=Browse().search;s.modes=Browse().modes;
    }else if(s.collection==1){
        s.id=FashionController().view.selectedId;
        s.search=FashionController().view.search;s.category=FashionController().view.filter;
    }else if(s.collection==2){
        s.id=g_ComponentSelectedId;s.kind=g_ComponentSelectedKind;s.search=g_ComponentSearch;
        s.componentKinds=g_ComponentKindFilters;s.sort=g_ComponentSort;s.first=g_ComponentUnusedOnly;s.other=g_ComponentSortAscending;
    }else{s.id=Browse().setSelectedId;s.search=g_EquipmentSetSearch;}
}
void RestoreLibraryNavigation(const NavigationSnapshot& s){
    Browse().collection=s.collection;
    if(s.collection==0){
        Browse().selectedId=s.id;Browse().revealId.clear();
        Browse().detailsFetched=false;Browse().modes=s.modes;
        snprintf(Browse().search,sizeof(Browse().search),"%s",s.search.c_str());
    }else if(s.collection==1){
        FashionController().view.selectedId=s.id;
        FashionController().view.filter=s.category;snprintf(FashionController().view.search,sizeof(FashionController().view.search),"%s",s.search.c_str());
    }else if(s.collection==2){
        g_ComponentSelectedId=s.id;g_ComponentRevealId.clear();g_ComponentSelectedKind=s.kind;g_ComponentKindFilters=s.componentKinds;
        g_ComponentSearch=s.search;g_ComponentSort=s.sort;g_ComponentUnusedOnly=s.first;g_ComponentSortAscending=s.other;
        g_ComponentSelectIdPending.clear();g_ComponentSelectNamePending.clear();g_ComponentPendingKind=-1;
    }else{Browse().setSelectedId=s.id;g_EquipmentSetSearch=s.search;}
}
bool LibraryRecordExists(int collection,const std::string& kind,const std::string& id){
    if(collection==0)return AlterEgo::RecordSelection::ById(AlterEgo::GW2API::GetSavedBuilds(),id)>=0;
    if(collection==1)return std::any_of(FashionController().Looks().begin(),FashionController().Looks().end(),[&](const auto& look){return look.id==id;});
    const auto& doc=ComponentUISnapshot();
    if(collection==2)return ComponentUIFind(doc,kind,id)!=nullptr;
    const auto sets=doc.find("equipment_sets");
    return sets!=doc.end()&&sets->is_array()&&std::any_of(sets->begin(),sets->end(),[&](const auto& set){return set.value("id",std::string{})==id;});
}
void OpenLibraryRecord(int collection,const std::string& kind,const std::string& id){
    if(collection==0){Browse().selectedId=id;Browse().revealId=id;Browse().detailsFetched=false;}
    else if(collection==1){FashionController().view.selectedId=id;FashionController().view.search[0]=0;}
    else if(collection==2)ComponentUIOpenLibrary(kind,id);
    else if(collection==3)Browse().setSelectedId=id;
}
void OpenLibraryImport(){
    g_LibShowImport = true;
    g_LibImportBuf[0] = '\0';
    g_LibImportName[0] = '\0';
    g_LibImportModes = {AlterEgo::GameMode::PvE};
    g_LibImportError.clear();
    g_LibImportPending = false;
    g_LibImportPendingProfession.clear();
}
void RenderLibraryDialogsBeforeWindow(){
    RenderGearCustomizeDialog();
    RenderNewBuildDialog();
    RenderLoadoutNameEditor();
    RenderComponentNameEditor();
    RenderEquipmentSetNameEditor();
    RenderSaveToLibraryDialog();
    FashionController().RenderFashionDialog();
}
void RenderLibraryCollection(){
    if (Browse().collection == 0) RenderBuildLibrary();
    else if (Browse().collection == 1) FashionController().RenderFashionLibrary();
    else if(Browse().collection==2) { RenderComponentLibrary(); ProcessComponentUICommand(); }
    else { RenderEquipmentSetLibrary(); ProcessComponentUICommand(); }
}
void RenderLibraryEditorsAfterWindow(){
    if constexpr (AlterEgo::BuildRelay::Enabled) RenderShareRelayPopups();
    RenderComponentUIEditor();
    RenderReferenceEditor();
    RenderLoadoutSaveReview();
    ProcessComponentUICommand();
}

}
