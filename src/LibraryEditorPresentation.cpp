#include "UIControls.h"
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
#include "LibraryView.h"
#include "LibraryEditorPresentation.h"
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
#include "TooltipCore.h"
#include "InfusionTotalsView.h"
#include "EquipmentLayout.h"
#include "CatalogPresentation.h"
#include "CharacterToolsCore.h"
#include "Clears.h"
#include "CompletionTheme.h"
#include "EquipmentTabCore.h"
#include "EquipmentChoiceCore.h"
#include "WeaponSkillRuntime.h"
#include "WeaponSkillPresentation.h"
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
// Strip GW2 markup tags from description text
// Converts <br> to newline, removes <c=@...> and </c> tags
static std::string StripGW2Markup(const std::string& text) {
    return AlterEgo::TooltipCore::StripGW2Markup(text);
}

// GW2 API weapon type → current in-game display name
const char* WeaponDisplayName(const std::string& apiName) {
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
static const float SMALL_ICON_SIZE = 24.0f;
static const float TRAIT_ICON_SIZE = 32.0f;
static const float MINOR_TRAIT_SIZE = 26.0f;
static const float SPEC_PORTRAIT_SIZE = 100.0f;
static const float SPEC_NAME_BADGE_WIDTH = 190.0f;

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
void DrawDottedLine(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 color, float thickness, float dashLen, float gapLen) {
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
                                const char* slotLabel=nullptr,bool emptyKnown=false,bool unresolved=false,
                                bool inspectable=false,const std::function<void()>& related={}) {
    const auto sinfo = skill_id ? AlterEgo::GW2API::GetSkillInfo(skill_id) : nullptr;
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const ImVec2 max(pos.x + size, pos.y + size);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const auto iconKey=AlterEgo::ArtworkRequest::SkillKey(skill_id);
    const auto& iconUrl=sinfo&&!sinfo->icon_url.empty()?sinfo->icon_url:fallbackIconUrl;
    Texture_t* tex = AlterEgo::IconManager::GetOrRequestIcon(iconKey,iconUrl);
    ImGui::PushID((int)(skill_id + 5000000));
    bool clicked = false;
    if (editable||inspectable) {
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
        AlterEgo::UI::DrawTileBadge(dl,pos,max,marker,AlterEgo::UI::TileBadgeCorner::Center,
            ImGui::GetColorU32(ImGuiCol_TextDisabled),0);
    }
    if(nameMenu&&skill_id&&ImGui::BeginPopupContextItem("##skill_name")) {
        ReferenceEntityActions(sinfo?sinfo->name:std::string{},AlterEgo::LINK_SKILL,skill_id);
        if(related)related();
        ImGui::EndPopup();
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
void RenderInactiveRevenantOrder(const AlterEgo::InactiveLegendPalettes& values,
        const std::optional<AlterEgo::InactiveLegendContext>& provenance,float size,
        const std::optional<AlterEgo::InactiveLegendContext>& current,
        std::optional<size_t> onlyEnvironment){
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
// One positive-evidence projection for Characters, Compare, capture and
// native link admission. Cache retains exact positive IDs and legend strings;
// neither zero nor null/omission is treated as a verified API empty.
nlohmann::json LiveCompanionPayload(const AlterEgo::BuildTemplate& bt,bool legend){
    const auto catalog=AlterEgo::PublicCatalog::Get();
    return bt.CompanionPayload(legend,[&](const std::string& name){
        return AlterEgo::PublicCatalog::LegendCode(catalog->legends,name);
    });
}

// Encode a live build template (a character's build tab) to a GW2 build chat link [&...].
// NOTE: BuildTemplate's SpecLine.traits stores choice indices 0-3 directly (see GW2API.h),
// so they map straight into the chat-link trait fields — no major_traits ID lookup.
// Saved view/edit share the same evidence policy; live retrieval has
// its own authoritative renderer and never calls this qualification.
AlterEgo::SkillEdit::SavedStanceBarState RenderSavedStancePosition(const nlohmann::json& data,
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
ImVec2 MeasureSpecializationEditor(const AlterEgo::SpecLine* lines){
    const auto& style=ImGui::GetStyle();
    const float width=SPEC_NAME_BADGE_WIDTH+6.f*TRAIT_ICON_SIZE+64.f+style.ScrollbarSize;
    float height=0.f;
    for(int i=0;i<3;++i){
        const auto spec=AlterEgo::GW2API::GetSpecInfo(lines[i].spec_id);
        if(!lines[i].spec_id)height+=AlterEgo::UI::ActionButtonHeight()+2.f*style.ItemSpacing.y;
        else if(!spec||spec->major_traits.size()<9)height+=AlterEgo::UI::ActionButtonHeight()+ImGui::GetTextLineHeightWithSpacing()*2.f;
        else{
            const float nameHeight=ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize()*1.2f,FLT_MAX,SPEC_NAME_BADGE_WIDTH-12.f,spec->name.c_str()).y;
            height+=std::max(TRAIT_ICON_SIZE*3.f+style.CellPadding.y*6.f,nameHeight+13.f)+2.f*style.ItemSpacing.y;
        }
    }
    return {width,height};
}
void RenderSpecializationGrid(const AlterEgo::SpecLine* lines,const std::string& profession,
        bool editable,const std::function<void(int,uint32_t)>& specEdit,const std::function<void(int,int,int)>& traitEdit,bool stableEditorGeometry){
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
            }else if(stableEditorGeometry){
                const auto pos=ImGui::GetCursorScreenPos();
                const float w=std::min(ImGui::GetContentRegionAvail().x,AlterEgo::UI::CompactButtonWidth("+ Choose specialization"));
                ImGui::Dummy(ImVec2(std::max(1.f,w),AlterEgo::UI::ActionButtonHeight()));
                AlterEgo::UI::DrawBoundedRowLabel(ImGui::GetWindowDrawList(),pos,ImGui::GetItemRectMax(),
                    ImGui::GetColorU32(ImGuiCol_TextDisabled),"(not selected)");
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
            const float nameFont=ImGui::GetFontSize()*1.20f;
            const auto nameText=ImGui::GetFont()->CalcTextSizeA(nameFont,FLT_MAX,SPEC_NAME_BADGE_WIDTH-12.f,specName.c_str());
            // Expand only the text gutter when needed; preserve trait art size.
            float rowH=std::max(iconSz*3+ImGui::GetStyle().CellPadding.y*6,
                nameText.y+13.f);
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
                if(stableEditorGeometry){
                    const auto pos=ImGui::GetCursorScreenPos();
                    const float w=std::max(1.f,std::min(ImGui::GetContentRegionAvail().x,AlterEgo::UI::CompactButtonWidth(specName.c_str())));
                    ImGui::InvisibleButton("##spec_name",ImVec2(w,AlterEgo::UI::ActionButtonHeight()));
                    AlterEgo::UI::DrawBoundedRowLabel(ImGui::GetWindowDrawList(),pos,ImGui::GetItemRectMax(),ImGui::GetColorU32(specColor),specName);
                }else ImGui::TextColored(specColor,"%s",specName.c_str());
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
void RenderSkillSectionHeader(bool aquatic) {
    ImGui::Spacing();
    RenderSectionHeader(aquatic?"Aquatic Healing / Utility / Elite":"Terrestrial Healing / Utility / Elite",
        AlterEgo::UI::SectionGold);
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
void RenderGearCatalogChoices(const std::string& family,const std::string& filter,
    uint32_t currentId,const std::string& currentName,bool cards,const std::function<void(uint32_t,const std::string&)>& choose){
    const auto searchWords=AlterEgo::Search::Words(filter);
    for(const auto& e:GearCatalog(family)){
        const auto info=AlterEgo::GW2API::GetItemInfo(e.item_id);
        // These are equipment choices, not standalone inventory definitions.
        // Use the same compact source-qualified lines as the equipped hover.
        std::string bonus=e.bonus;
        if(info){
            using namespace AlterEgo::TooltipCore;
            bonus.clear();
            for(const auto& line:ItemDefinitionLines(info->type,info->rarity,info->description,info->details,
                ItemAttributes|ItemEffects|ItemDescription,ItemContext::InstalledUpgrade)){
                if(!bonus.empty())bonus+="; ";bonus+=line.text;
            }
        }
        if(!AlterEgo::Search::MatchesFields(searchWords,{e.name,bonus}))continue;
        ImGui::PushID(static_cast<int>(e.item_id));
        const bool selected=currentId?currentId==e.item_id:currentName==e.name;
        bool clicked=cards?AlterEgo::UI::CatalogCard("##gear_option",e.name.c_str(),bonus.c_str(),selected):
            AlterEgo::UI::CatalogOption(e.name.c_str(),bonus.c_str(),selected);
        if(info&&ImGui::IsItemHovered())RenderInstalledUpgradeTooltip(*info);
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

bool IsArmorSlot(const std::string& s) {
    return s == "Helm" || s == "Shoulders" || s == "Coat" ||
           s == "Gloves" || s == "Leggings" || s == "Boots" || s == "HelmAquatic";
}
bool IsWeaponSlot(const std::string& s) {
    return s == "WeaponA1" || s == "WeaponA2" || s == "WeaponB1" || s == "WeaponB2" || AlterEgo::EquipmentChoice::IsAquaticWeaponSlot(s);
}
bool IsMainhandSlot(const std::string& s) {
    return s == "WeaponA1" || s == "WeaponB1";
}
bool IsOffhandSlot(const std::string& s) {
    return s == "WeaponA2" || s == "WeaponB2";
}
bool IsTrinketSlot(const std::string& s) {
    return s == "Backpack" || s == "Accessory1" || s == "Accessory2" ||
           s == "Amulet" || s == "Ring1" || s == "Ring2";
}

// Both gear editors use the same eligibility, descriptions, filtering and catalog controls.
void RenderWeaponTypeChoices(const std::string& profession,const std::string& slot,
    const std::string& current,const std::string& filter,bool cards,const std::function<void(const std::string&,const AlterEgo::ProfessionWeaponData&)>& choose){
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
void FetchChosenWeaponMetadata(const AlterEgo::ProfessionWeaponData& wd){
    std::vector<uint32_t> skillIds;
    for(const auto& [key,ids]:wd.slot_candidates)
        skillIds.insert(skillIds.end(),ids.begin(),ids.end());
    std::sort(skillIds.begin(),skillIds.end());
    skillIds.erase(std::unique(skillIds.begin(),skillIds.end()),skillIds.end());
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
uint32_t GetLegendaryWeaponId(const std::string& rawType) {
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
uint32_t GetGearSlotIconItemId(const AlterEgo::SavedBuild& build, const std::string& slot) {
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
void RenderGearStatChoices(const char* filter,
    uint32_t current,bool cards,const std::function<void(uint32_t,const std::string&)>& choose){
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
    if(!ImGui::IsPopupOpen(popup))return false;
    const float popupWidth=std::max(4.f*46.f+ImGui::GetStyle().ScrollbarSize+2.f*ImGui::GetStyle().WindowPadding.x,
        ImGui::GetFontSize()*19.f);
    AlterEgo::UI::ContentSizedWindow(popupWidth);
    if(!ImGui::BeginPopup(popup))return false;
    bool selected=false;
    AlterEgo::UI::WrappedColoredText(ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),
        (std::string(profession.empty()?"Choose a profession":profession)+" - "+role).c_str());
    const auto choices=SelectableBuildSkillIds(profession,role,specs,allowAnySpec,aquatic,ImGui::IsWindowAppearing());
    if(aquatic){
        AlterEgo::UI::WrappedColoredText(ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),"Only verified underwater choices are selectable.");
        const auto info=AlterEgo::GW2API::GetSkillInfo(current);
        if(info&&info->no_underwater.value_or(false))ImGui::TextWrapped("Current skill is marked NoUnderwater; retained until you change it.");
    }
    if(choices.empty())ImGui::TextDisabled(profession.empty()?"Select a profession first.":
        "No eligible skills available (metadata may be loading).");
    else {
        constexpr float cell=42.0f,gap=4.0f;
        const float width=std::max(1.f,ImGui::GetContentRegionAvail().x);
        const float usable=std::max(1.f,width-ImGui::GetStyle().ScrollbarSize-2.f*ImGui::GetStyle().WindowPadding.x);
        const int columns=AlterEgo::SkillEdit::IconColumns(usable,cell,gap,4);
        const float rows=static_cast<float>((choices.size()+columns-1)/columns);
        const float desired=rows*cell+(rows-1)*gap+2*ImGui::GetStyle().WindowPadding.y;
        const float height=std::min(desired,std::max(cell,std::min(8.f*(cell+gap),
            ImGui::GetIO().DisplaySize.y-6.f*ImGui::GetFrameHeightWithSpacing())));
        if(AlterEgo::UI::BeginChild("##skill_grid",ImVec2(width,height),true)) {
            for(size_t i=0;i<choices.size();++i) {
                if(i%columns)ImGui::SameLine(0,gap);
                ImGui::PushID(static_cast<int>(choices[i]));
                const auto pos=ImGui::GetCursorScreenPos();
                if(RenderEditableSkillIcon(choices[i],cell)){next=choices[i];selected=true;}
                const auto info=AlterEgo::GW2API::GetSkillInfo(choices[i]);
                if(aquatic&&info&&!info->no_underwater.has_value())AlterEgo::UI::DrawTileBadge(
                ImGui::GetWindowDrawList(),pos,ImVec2(pos.x+cell,pos.y+cell),"?",AlterEgo::UI::TileBadgeCorner::TopRight,
                IM_COL32(255,205,90,255),0);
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
void RenderSkillEditorBar(
    const std::array<AlterEgo::SkillEdit::DisplaySlot,5>& slots,float size,
    const std::string& profession,const std::vector<uint32_t>& specs,
    bool allowAnySpec,bool aquatic,bool advanced,const std::function<void(int,uint32_t)>& apply){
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
    if(!current)display.name=unresolved?"Unresolved selection":known?"Empty":"Not recorded";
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
    if(ImGui::IsPopupOpen("##pair_choice"))
        AlterEgo::UI::ContentSizedWindow(std::max(240.f,ImGui::GetFontSize()*17.f+30.f));
    if(!ImGui::BeginPopup("##pair_choice"))return changed;
    AlterEgo::UI::WrappedColoredText(ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),"Environment eligibility not verified by catalog.");
    if(AlterEgo::UI::SelectableOption("(None)",current==0)){next=0;changed=true;ImGui::CloseCurrentPopup();}
    static std::string query;
    if(ImGui::IsWindowAppearing())query.clear();
    AlterEgo::UI::SearchField("companion_picker_search",legend?"Search stances...":"Search pets...",query);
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
        const float cap=std::max(pitch,std::min(10.f*pitch,ImGui::GetIO().DisplaySize.y-6.f*ImGui::GetFrameHeightWithSpacing()));
        if(AlterEgo::UI::BeginChild("##companion_options",ImVec2(0.f,std::min(cap,pitch*static_cast<float>(options.size()))),true)){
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
uint8_t RenderProfessionPairSection(bool legend,AlterEgo::SkillEdit::CompanionProjection& slots,
                                        bool editable,const std::vector<AlterEgo::SkillEdit::EliteContext>& contexts,
                                        const StancePositionRenderer& configuration,bool authoritativeLive,bool showAquatic) {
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
std::optional<uint32_t> QualifiedStanceOwnerThird(const std::array<uint32_t,3>& specs,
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
std::optional<uint32_t> CommonStanceOwnerThird(const std::vector<std::optional<uint32_t>>& thirds){
    if(thirds.empty()||!thirds.front()||!std::all_of(thirds.begin(),thirds.end(),[&](const auto& value){return value==thirds.front();}))
        return std::nullopt;
    return thirds.front();
}
bool RenderConfigureStanceBar(nlohmann::json& data,size_t env,size_t position,
    const std::vector<std::optional<uint32_t>>& ownerThirds,bool editable){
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
    if(UI::AvailableActionButton("Configure utility order",UI::ButtonRole::Standard,editable,"Edit the Loadout to configure utilities."))ImGui::OpenPopup("##configure_order");
    if(!editable){ImGui::PopID();return false;}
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
bool RenderRecordedStanceUtilityActions(nlohmann::json& data,size_t env,bool inactive,
    const std::vector<std::optional<uint32_t>>& ownerThirds,bool editable){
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
    if(UI::AvailableActionButton(label,UI::ButtonRole::Standard,editable,"Edit the Loadout to reorder utilities."))ImGui::OpenPopup("##utility_order");
    if(!editable){ImGui::PopID();ImGui::PopID();return false;}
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


std::string InfusionPositionLabel(const AlterEgo::GearEdit::InfusionPosition& requirement) {
    if(!requirement.attribute.empty())return std::string("Stat: ")+InfusionAttributeLabel(requirement.attribute);
    if(!requirement.exactId)return "Exact: (choose item)";
    const auto item=AlterEgo::GW2API::GetItemInfo(requirement.exactId);
    const auto id="#"+std::to_string(requirement.exactId);
    return item&&!item->name.empty()?"Exact: "+item->name:"Exact: "+id+" (metadata pending)";
}
bool RenderInfusionPositionSelect(const std::string& label,bool selected,const AlterEgo::GearEdit::InfusionPosition& requirement) {
    const float width=std::max(1.0f,ImGui::GetContentRegionAvail().x-
        AlterEgo::UI::CompactButtonWidth("X")-ImGui::GetStyle().ItemSpacing.x);
    const bool clicked=ImGui::Selectable(label.c_str(),selected,0,ImVec2(width,0));
    if(ImGui::IsItemHovered()){
        const auto info=requirement.attribute.empty()&&requirement.exactId?AlterEgo::GW2API::GetItemInfo(requirement.exactId):nullptr;
        if(info&&!info->name.empty())RenderInstalledUpgradeTooltip(*info);
        else if(!requirement.attribute.empty())AlterEgo::UI::DetailTooltip(label.c_str(),"Flexible attribute requirement; no exact item or agony resistance is assumed.");
        else AlterEgo::UI::DetailTooltip(label.c_str());
    }
    return clicked;
}
bool RenderInfusionRemoveButton() {
    ImGui::SameLine();
    const bool clicked=AlterEgo::UI::SmallButton("X##removeInfusion");
    if(ImGui::IsItemHovered())AlterEgo::UI::Hint("Remove infusion");
    return clicked;
}
// Same local catalog, matching mode, full uint32 item IDs and display for both
// private gear customization and native component editors.
void RenderInfusionPositionPicker(AlterEgo::GearEdit::InfusionPosition requirement,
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
            const std::string label=entry.first+"###infusion_option";
            if(ImGui::Selectable(label.c_str(),requirement.exactId==entry.second))setExact(entry.second);
            if(ImGui::IsItemHovered())if(const auto info=AlterEgo::GW2API::GetItemInfo(entry.second))RenderInstalledUpgradeTooltip(*info);
            AlterEgo::UI::EntityContext("##infusion_catalog_actions",[&]{CopyEntityMenu(entry.first,AlterEgo::LINK_ITEM,entry.second);});
            ImGui::PopID();
        }
        if(entries.empty())ImGui::TextDisabled("No cached matches. Enter an item ID instead.");
        ImGui::EndChild();
    }else ImGui::TextDisabled("Use Search to filter cached infusion names.");
}

// Clipboard is typed and local to Alter Ego. Copying across slot types never
// transfers an incompatible exact item ID or overwrites a weapon type.
GearClipboard& Clipboard(){static GearClipboard clipboard;return clipboard;}
bool GearSlotBlocked(const AlterEgo::SavedBuild& b, const std::string& slot) {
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
int GearInfusionCapacity(const AlterEgo::SavedBuild& b,const std::string& slot,
    bool* capacityVerified) {
    if(capacityVerified)*capacityVerified=false;
    if(AlterEgo::GetInfusionMode(b)!=AlterEgo::InfusionMode::Slots)return 0;
    const auto it=b.gear.find(slot);
    const auto capacity=ResolveGearInfusionCapacity(slot,b.profession,
        it==b.gear.end()?std::string{}:it->second.weapon_type,it==b.gear.end()?0:it->second.item_id,GearSlotBlocked(b,slot));
    if(capacityVerified)*capacityVerified=capacity.verified;
    return capacity.limit;
}
int GearSigilCapacity(const AlterEgo::SavedBuild& b,const std::string& slot) {
    if(!IsWeaponSlot(slot)||GearSlotBlocked(b,slot))return 0;
    const auto it=b.gear.find(slot);
    if(it==b.gear.end()||it->second.weapon_type.empty())return 0;
    return AlterEgo::GearEdit::SigilCapacity(slot,IsWeaponTwoHanded(b.profession,it->second.weapon_type));
}
bool GearGroupIncludes(const std::string& group,const std::string& slot){
    return group=="All"||(group=="Armor"&&IsArmorSlot(slot))||(group=="Weapons"&&IsWeaponSlot(slot))||(group=="Trinkets"&&IsTrinketSlot(slot));
}
void RenderInfusionGroupActions(bool valid,const std::function<bool(const char*)>& can,const std::function<void(const char*)>& apply){
    if(!AlterEgo::UI::BeginActionMenu("Copy to Other Slots",AlterEgo::UI::MenuIcon::Copy,valid))return;
    for(const auto* group:{"Armor","Weapons","Trinkets","All"})
        if(AlterEgo::UI::MenuAction(group,AlterEgo::UI::MenuIcon::Copy,can(group),"No compatible recorded positions or verified sockets."))apply(group);
    ImGui::EndMenu();
}
// Both equipment editors share the same physical infusion menu. The
// notification and group callbacks retain their independent draft ownership.
bool RenderInfusionPositionMenu(AlterEgo::BuildGearSlot& value,size_t index,
    const std::string& slot,AlterEgo::GearEdit::SocketCapacity capacity,
    const std::function<void()>& changed,const std::function<bool(const GearClipboard&,const std::string&)>& canGroup,const std::function<void(const GearClipboard&,const std::string&)>& applyGroup){
    using namespace AlterEgo::GearEdit;
    const auto req=InfusionPositionAt(value,index);
    const bool entities=RenderGearEntityMenu(ItemMenuEntity("Infusion",req.exactId),{}, {},{}, {},true);
    GearClipboard snapshot;snapshot.field=CopyField::Infusions;snapshot.slot=slot;
    snapshot.valid=CaptureInfusionPosition(snapshot.data,value,index);
    const bool compatible=Clipboard().valid&&Clipboard().field==CopyField::Infusions&&
        CanPasteInfusionPosition(value,index,Clipboard().data,capacity);
    bool remove=false;
    AlterEgo::UI::RenderFieldConfigurationMenu(entities,snapshot.valid,compatible,true,
        [&]{Clipboard()=snapshot;},
        [&]{if(PasteInfusionPosition(value,index,Clipboard().data,capacity))changed();},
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
bool GearSameGroup(const std::string& a,const std::string& b) {
    return (IsArmorSlot(a) && IsArmorSlot(b)) ||
           (IsWeaponSlot(a) && IsWeaponSlot(b)) ||
           (IsTrinketSlot(a) && IsTrinketSlot(b));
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
bool RenderGearIdentityCard(const char* id,const std::string& label,uint32_t icon,bool selected,
        bool interactive,bool reserveIcon){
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
std::string GearCatalogFieldLabel(const std::string& role,uint32_t id,const std::string& stored){
    const auto info=id?AlterEgo::GW2API::GetItemInfo(id):nullptr;
    const auto name=info&&!info->name.empty()?info->name:!stored.empty()?stored:id?"Item #"+std::to_string(id)+" (metadata pending)":"Choose item";
    return role+": "+name;
}
std::string GearStatFieldLabel(uint32_t id,const std::string& stored){
    const auto info=id?AlterEgo::GW2API::GetItemStatInfo(id):nullptr;
    const auto name=info&&!info->name.empty()?info->name:!stored.empty()?stored:id?"Stat #"+std::to_string(id)+" (metadata pending)":"Choose stats";
    return "Stats: "+name;
}
std::string GearWeaponLabel(const std::string& type){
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
void RenderGearWeaponContext(const std::string& profession,const std::string& slot,
        const std::string& current,const std::function<void(const std::string&,bool)>& apply){
    if(!ImGui::BeginPopupContextItem("##weapon_type_configuration"))return;
    const MenuEntity entity{"Weapon type",current.empty()?std::string{}:WeaponDisplayName(current),{}};
    const bool entities=RenderGearEntityMenu(entity,{}, {},{}, {},true);
    const auto& clip=Clipboard();
    const auto allowed=clip.valid&&clip.field==GearCopyField::WeaponType?
        GearWeaponChoice(profession,slot,clip.data.weapon_type):std::optional<std::pair<std::string,bool>>{};
    AlterEgo::UI::RenderFieldConfigurationMenu(entities,!current.empty(),allowed.has_value(),!current.empty(),
        [&]{GearClipboard next;next.valid=true;next.field=GearCopyField::WeaponType;next.slot=slot;
            next.data.weapon_type=current;Clipboard()=std::move(next);},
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
void RenderExactGearField(const std::string& slot,const std::string& profession,
        const std::string& weapon,uint32_t id,uint32_t stat,const std::string& stored,
        uint32_t& candidate,const std::function<void(uint32_t)>& apply){
    ImGui::PushID("exact_item_field");
    const auto info=id?AlterEgo::GW2API::GetItemInfo(id):nullptr;
    const auto name=info&&!info->name.empty()?info->name:!stored.empty()?stored:id?"Item #"+std::to_string(id)+" (metadata pending)":"Not specified";
    if(RenderGearIdentityCard("##exact_item",std::string("Exact item: ")+name,id,ImGui::IsPopupOpen("##exact_item_picker"),true,true)){
        candidate=id;ImGui::OpenPopup("##exact_item_picker");
    }
    const bool hovered=ImGui::IsItemHovered();
    if(ImGui::BeginPopupContextItem("##exact_item_configuration")){
        const bool entities=RenderGearEntityMenu(ItemMenuEntity("Exact item",id,stored),{}, {},{}, {},true);
        const auto& clip=Clipboard();
        const bool compatible=clip.valid&&clip.field==GearCopyField::ExactItem&&clip.data.item_id&&
            GearExactItemAllowed(clip.data.item_id,slot,profession,weapon);
        AlterEgo::UI::RenderFieldConfigurationMenu(entities,id!=0,compatible,id!=0||!stored.empty(),
            [&]{GearClipboard next;next.valid=true;next.field=GearCopyField::ExactItem;next.slot=slot;
                next.data.item_id=id;Clipboard()=std::move(next);},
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
bool BeginGearCustomizeColumns(float& height){
    const auto& style=ImGui::GetStyle();
    height=std::max(1.f,ImGui::GetContentRegionAvail().y-2*style.CellPadding.y-2*style.ItemSpacing.y-2.f);
    if(!ImGui::BeginTable("##custLayout",2,ImGuiTableFlags_BordersInnerV))return false;
    ImGui::TableSetupColumn("##custLeft",ImGuiTableColumnFlags_WidthFixed,220.f);
    ImGui::TableSetupColumn("##custRight",ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableNextRow();ImGui::TableNextColumn();
    AlterEgo::UI::BeginChild("##gear_fields",ImVec2(0,height),false);
    return true;
}
void NextGearCustomizeColumn(float height){
    ImGui::EndChild();ImGui::TableNextColumn();
    AlterEgo::UI::BeginAnchoredListPane("##gear_catalog_pane",ImVec2(0,height),false);
}
void EndGearCustomizeColumns(){ImGui::EndChild();ImGui::EndTable();}
void RenderGearPickerSearch(char (&query)[128]){
    AlterEgo::UI::SearchField("gear_catalog","Search...",query);
}
void RenderGearPickerSearch(std::string& query){AlterEgo::UI::SearchField("gear_catalog","Search...",query);}
void RenderGearPickerList(const char* id,const std::function<void()>& draw,ImVec2 size){
    if(size.y==0.f)size.y=-std::max(1.f,ImGui::GetStyle().ItemSpacing.y);
    AlterEgo::UI::BeginChild(id,size,true);
    draw();
    ImGui::EndChild();
}
std::array<std::string,4> SavedWeaponTypes(const AlterEgo::SavedBuild& build){
    std::array<std::string,4> types;
    constexpr const char* slots[]={"WeaponA1","WeaponA2","WeaponB1","WeaponB2"};
    for(size_t i=0;i<types.size();++i){
        const auto it=build.gear.find(slots[i]);
        if(it!=build.gear.end())types[i]=it->second.weapon_type;
    }
    return types;
}
std::array<std::string,6> SavedWeaponReferenceTypes(const AlterEgo::SavedBuild& build){
    const auto land=SavedWeaponTypes(build);
    std::array<std::string,6> types{land[0],land[1],land[2],land[3],{},{}};
    for(size_t i=0;i<2;++i){
        auto it=build.gear.find(i?"WeaponAquaticB":"WeaponAquaticA");
        if(it==build.gear.end())it=build.gear.find(i?"AquaticB":"AquaticA");
        if(it!=build.gear.end())types[4+i]=it->second.weapon_type;
    }
    return types;
}
namespace {
namespace WS=AlterEgo::WeaponSkills;
namespace WP=WS::Presentation;
const char* ReferenceEvidenceLabel(WS::Evidence e){
    switch(e){
    case WS::Evidence::Conditional:return "Conditional reference";
    case WS::Evidence::Ambiguous:return "Conflicting reference identities";
    case WS::Evidence::Missing:return "Incomplete reference evidence";
    case WS::Evidence::Inapplicable:return "No applicable skill";
    default:return "Resolved reference";
    }
}
std::string ReferenceCandidateLabel(const WS::Candidate& c){
    std::string label;
    const auto add=[&](const std::string& value){if(value.empty())return;if(!label.empty())label+=" / ";label+=value;};
    if(!c.attunement.empty())add(c.attunement+(c.secondaryAttunement.empty()?std::string{}:" + "+c.secondaryAttunement));
    if(!c.offhand.empty())add("Offhand: "+c.offhand);
    if(!c.elites.empty()){
        std::string names=c.excludesElites?"Except ":"";
        bool first=true;
        for(auto id:c.elites){
            if(!first)names+=" or ";
            first=false;
            const auto spec=GW2API::GetSpecInfo(id);
            names+=spec&&!spec->name.empty()?spec->name:id?"Specialization #"+std::to_string(id):"Core";
        }
        add(names);
    }
    if(c.hammerUnleashed)add(*c.hammerUnleashed?"Unleashed reference":"Non-unleashed reference");
    if(c.trait){
        const auto trait=GW2API::GetTraitInfo(*c.trait);
        const auto name=trait&&!trait->name.empty()?trait->name:"Trait #"+std::to_string(*c.trait);
        add(std::string(c.excludesTrait?"Without ":"With ")+name);
    }
    if(c.environment)add(*c.environment==WS::Environment::Aquatic?"Aquatic":"Terrestrial");
    return label;
}
bool ReferenceDisclosure(const char* id,const char* title){
    auto* storage=ImGui::GetStateStorage();
    const auto key=ImGui::GetID(id);
    bool expanded=storage->GetBool(key,false);
    if(UI::DisclosureHeading(id,expanded,title)){expanded=!expanded;storage->SetBool(key,expanded);}
    return expanded;
}
int ReferenceChoice(const char* id,const char* label,const char* const* items,int count){
    auto* storage=ImGui::GetStateStorage();
    const auto key=ImGui::GetID(id);
    int selected=storage->GetInt(key,0);
    if(selected<0||selected>=count)selected=0;
    ImGui::TextDisabled("%s",label);
    ImGui::SetNextItemWidth(std::max(1.f,std::min(170.f,ImGui::GetContentRegionAvail().x)));
    if(UI::Combo(id,&selected,items,count))storage->SetInt(key,selected);
    return selected;
}
void RenderRelatedReferences(const WS::Definition* definition){
    if(!definition)return;
    const std::array<std::pair<const char*,uint32_t>,3> links={{{"Flip skill",definition->flip},
        {"Next in chain",definition->next},{"Previous in chain",definition->previous}}};
    if(std::none_of(links.begin(),links.end(),[](const auto& e){return e.second!=0;}))return;
    ImGui::Separator();
    for(size_t i=0;i<links.size();++i){
        const auto& link=links[i];if(!link.second)continue;
        ImGui::PushID(static_cast<int>(i));
        if(ImGui::BeginMenu(link.first)){
            GW2API::FetchSkillDetailsAsync({link.second},true);
            const auto skill=GW2API::GetSkillInfo(link.second);
            RenderSkillIconCore(link.second,ICON_SIZE,false,false);
            ImGui::SameLine();ImGui::TextUnformatted(skill&&!skill->name.empty()?skill->name.c_str():"Skill reference");
            ReferenceEntityActions(skill?skill->name:std::string{},LINK_SKILL,link.second);
            ImGui::EndMenu();
        }
        ImGui::PopID();
    }
}
void DrawReferenceCycleMarker(ImVec2 pos,float size){
    auto* draw=ImGui::GetWindowDrawList();
    const float badge=std::min(15.f,size*.42f);
    const ImVec2 a(pos.x+size-badge,pos.y+size-badge),b(pos.x+size,pos.y+size);
    draw->AddRectFilled(a,b,IM_COL32(20,20,20,230));
    const ImVec2 center((a.x+b.x)*.5f,(a.y+b.y)*.5f);
    const float r=badge*.29f;
    const auto color=ImGui::GetColorU32(ImGuiCol_Text);
    // A compact clockwise arrow drawn with host ImGui primitives, no font glyph dependency.
    const ImVec2 points[]={{center.x+r,center.y},{center.x+r*.7f,center.y-r*.7f},
        {center.x,center.y-r},{center.x-r*.7f,center.y-r*.7f},{center.x-r,center.y},
        {center.x-r*.7f,center.y+r*.7f},{center.x,center.y+r},{center.x+r*.7f,center.y+r*.7f}};
    for(size_t i=1;i<sizeof(points)/sizeof(points[0]);++i)draw->AddLine(points[i-1],points[i],color,1.2f);
    draw->AddTriangleFilled(ImVec2(center.x+r,center.y+r*.15f),
        ImVec2(center.x+r*1.2f,center.y+r*1.05f),ImVec2(center.x+r*.2f,center.y+r*.75f),color);
}
void RenderReferenceBar(const WS::Bar& bar,std::vector<uint32_t>& demand){
    const auto columns=SkillEdit::IconColumns(ImGui::GetContentRegionAvail().x,
        ICON_SIZE,ImGui::GetStyle().ItemSpacing.x,5);
    for(size_t i=0;i<bar.size();++i){
        if(i%columns)ImGui::SameLine();
        ImGui::PushID(static_cast<int>(i));
        const auto& slot=bar[i];
        const auto unique=slot.UniqueId();
        const auto root=unique?unique:WP::ConditionalArtworkId(slot);
        const WS::Definition* rootDefinition=nullptr;
        for(const auto& c:slot.candidates)if(c.id==root&&c.reference){rootDefinition=&*c.reference;break;}
        WS::Definitions related;
        const auto lookup=[&](uint32_t id)->std::optional<WS::Definition>{
            if(id==root&&rootDefinition)return *rootDefinition;
            auto defs=WS::ReadCachedDefinitions({id});
            const auto it=defs.find(id);
            if(it==defs.end())return std::nullopt;
            related.emplace(id,it->second);return it->second;
        };
        const auto cycle=root?WP::BuildReferenceCycle(root,lookup):WP::ReferenceCycle{};
        const bool canCycle=cycle.ids.size()>1;
        if(canCycle)WP::MergeDemand(demand,cycle.ids);
        auto* storage=ImGui::GetStateStorage();
        const auto stageKey=ImGui::GetID("##reference_stage"),rootKey=ImGui::GetID("##reference_root");
        const auto frameKey=ImGui::GetID("##reference_frame");
        const int frame=ImGui::GetFrameCount();
        int stage=storage->GetInt(stageKey,0);
        if(static_cast<uint32_t>(storage->GetInt(rootKey,0))!=root||
            storage->GetInt(frameKey,-2)<frame-1||stage<0||static_cast<size_t>(stage)>=cycle.ids.size())stage=0;
        storage->SetInt(rootKey,static_cast<int>(root));storage->SetInt(frameKey,frame);
        storage->SetInt(stageKey,stage);
        const auto icon=canCycle?cycle.ids[static_cast<size_t>(stage)]:root;
        const WS::Definition* definition=rootDefinition;
        if(icon!=root){const auto it=related.find(icon);definition=it==related.end()?nullptr:&it->second;}
        auto idLabel="Weapon skill "+std::to_string(i+1)+(icon&&!unique?" (conditional reference)":"");
        if(canCycle)idLabel+=" - Preview "+std::to_string(stage+1)+" / "+std::to_string(cycle.ids.size())+
            (cycle.pending?"+":"")+" (click to cycle)";
        const bool inspect=!unique&&!slot.candidates.empty();
        bool inspectRequested=false;
        const auto pos=ImGui::GetCursorScreenPos();
        const bool clicked=RenderSkillIconCore(icon,ICON_SIZE,false,true,{},icon?idLabel.c_str():nullptr,
            false,false,inspect||canCycle,[&]{
                if(inspect&&canCycle&&ImGui::MenuItem("Inspect reference candidates"))inspectRequested=true;
                RenderRelatedReferences(definition);
            });
        if(canCycle){
            DrawReferenceCycleMarker(pos,ICON_SIZE);
            if(clicked)storage->SetInt(stageKey,static_cast<int>(cycle.Next(static_cast<size_t>(stage))));
        }
        if(!unique){
            const char* marker=slot.evidence==WS::Evidence::Inapplicable?"-":
                slot.evidence==WS::Evidence::Ambiguous?"!":slot.evidence==WS::Evidence::Missing?"...":"?";
            UI::DrawTileBadge(ImGui::GetWindowDrawList(),pos,ImVec2(pos.x+ICON_SIZE,pos.y+ICON_SIZE),marker,
                icon?UI::TileBadgeCorner::TopRight:UI::TileBadgeCorner::Center,
                ImGui::GetColorU32(icon?ImGuiCol_Text:ImGuiCol_TextDisabled),icon?IM_COL32(20,20,20,230):0);
            if(!icon&&ImGui::IsItemHovered())UI::DetailTooltip(ReferenceEvidenceLabel(slot.evidence),
                inspect?"Inspect reference candidates":nullptr);
            if((clicked&&!canCycle)||inspectRequested)ImGui::OpenPopup("##reference_candidates");
            if(ImGui::BeginPopup("##reference_candidates")){
                ImGui::TextDisabled("%s",ReferenceEvidenceLabel(slot.evidence));
                const auto ids=WP::CandidateIds(slot);
                for(auto candidateId:ids){
                    ImGui::PushID(static_cast<int>(candidateId));
                    const auto info=GW2API::GetSkillInfo(candidateId);
                    const WS::Definition* candidateDefinition=nullptr;
                    std::set<std::string> qualifications;
                    for(const auto& candidate:slot.candidates)if(candidate.id==candidateId){
                        if(candidate.reference)candidateDefinition=&*candidate.reference;
                        const auto q=ReferenceCandidateLabel(candidate);if(!q.empty())qualifications.insert(q);
                    }
                    RenderSkillIconCore(candidateId,ICON_SIZE,false,true,{},nullptr,false,false,false,
                        [&]{RenderRelatedReferences(candidateDefinition);});
                    ImGui::SameLine();ImGui::BeginGroup();
                    const auto name=info&&!info->name.empty()?info->name:"Skill #"+std::to_string(candidateId);
                    ImGui::TextWrapped("%s",name.c_str());
                    ImGui::PushStyleColor(ImGuiCol_Text,ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                    for(const auto& q:qualifications)ImGui::TextWrapped("%s",q.c_str());
                    ImGui::PopStyleColor();
                    ImGui::EndGroup();ImGui::PopID();
                }
                ImGui::EndPopup();
            }
        }
        ImGui::PopID();
    }
}
const char* ConditionalReferenceLabel(WS::ConditionalKind kind){
    switch(kind){
    case WS::ConditionalKind::StealthAttack:return "Stealth attack reference";
    case WS::ConditionalKind::MirageAmbush:return "Mirage ambush reference";
    case WS::ConditionalKind::UnleashedAmbush:return "Unleashed ambush reference";
    case WS::ConditionalKind::Shroud:return "Shroud reference";
    }
    return "Conditional reference";
}
}
void RenderWeaponSkillSection(const std::string& profession,const std::array<std::string,6>& types,
        const SpecLine* lines,const SkillBar* land,const SkillBar* water){
    if(profession.empty()||!WP::HasWeapon(types))return;
    const char* disclosureId="Weapon Skills##reference";
    if(!ReferenceDisclosure(disclosureId,"Weapon Skills"))return;
    ImGui::PushID(disclosureId);ImGui::Indent();
    const auto elite=lines?GW2API::QualifiedEliteId(profession,
        {lines[0].spec_id,lines[1].spec_id,lines[2].spec_id}):std::nullopt;
    if(lines&&!elite)GW2API::FetchSpecDetailsAsync({lines[0].spec_id,lines[1].spec_id,lines[2].spec_id});
    const auto traits=WP::SelectedTraits(lines,[&](uint32_t id)->std::optional<std::vector<uint32_t>>{
        const auto spec=GW2API::GetSpecInfo(id);
        if(!spec||spec->verified_at<=0||spec->profession!=profession)return std::nullopt;
        return spec->major_traits;
    });
    const auto weapons=GW2API::GetProfessionWeapons(profession);
    if(!weapons)GW2API::FetchProfessionPaletteAsync(profession);
    const WS::Weapons empty;
    const auto& source=weapons?*weapons:empty;
    ImGui::PushID(profession.c_str());
    const auto eliteKey=elite?std::to_string(*elite):"unknown";ImGui::PushID(eliteKey.c_str());
    const auto configuration=WP::ConfigurationScope(types);ImGui::PushID(configuration.c_str());
    int primary=0,secondary=0;
    if(!elite)ImGui::TextDisabled("Specialization unverified");
    if(profession=="Elementalist"){
        primary=ReferenceChoice("##primary_attunement",elite==WP::WeaverElite?"Primary attunement reference":"Attunement reference",WP::Attunements,4);
        secondary=elite==WP::WeaverElite?ReferenceChoice("##secondary_attunement","Secondary attunement reference",WP::Attunements,4):primary;
    }
    constexpr const char* setNames[]={"Set I","Set II","Aquatic A","Aquatic B"};
    std::vector<uint32_t> demand;
    const auto supplementary=[&](const WS::Context& context,bool weaponScoped,const SkillBar* parentBar){
        const auto conditionalIds=WS::ConditionalReferenceIds(context);
        WS::ConditionalState state;state.selectedTraits=traits;
        const auto conditional=WS::ResolveConditional(context,state,WS::ReadCachedDefinitions(conditionalIds));
        const bool hasConditional=std::any_of(conditional.begin(),conditional.end(),[&](const auto& bar){
            return WP::WeaponScoped(bar.kind)==weaponScoped;
        });
        const auto parents=WP::ExplicitParents(parentBar);
        const auto parentDefs=WS::ReadCachedDefinitions(parents);
        WP::MergeDemand(demand,parents);
        std::vector<uint32_t> bundleParents;
        for(auto parent:parents)if(!WS::BundleReferenceIds(parent,parentDefs).empty())bundleParents.push_back(parent);
        const char* heading=weaponScoped?"Conditional skills":
            context.environment==WS::Environment::Aquatic?"Aquatic conditional skills":"Terrestrial conditional skills";
        if(!(hasConditional||!bundleParents.empty())||!ReferenceDisclosure("##supplementary",heading))return;
        ImGui::Indent();
        if(hasConditional){
            WP::MergeDemand(demand,conditionalIds);
            for(const auto& bar:conditional){
                if(WP::WeaponScoped(bar.kind)!=weaponScoped)continue;
                ImGui::PushID(static_cast<int>(bar.kind));
                ImGui::TextDisabled("%s",ConditionalReferenceLabel(bar.kind));
                RenderReferenceBar(bar.slots,demand);ImGui::PopID();
            }
        }
        for(auto parent:bundleParents){
            ImGui::PushID(static_cast<int>(parent));
            const auto children=WS::BundleReferenceIds(parent,parentDefs);
            WP::MergeDemand(demand,children);
            auto defs=WS::ReadCachedDefinitions(children);
            defs.insert(parentDefs.begin(),parentDefs.end());
            const auto& parentDef=parentDefs.at(parent);
            const auto name=(parentDef.name.empty()?"Skill #"+std::to_string(parent):parentDef.name)+" reference";
            ImGui::TextDisabled("%s",name.c_str());
            RenderReferenceBar(WS::ResolveBundle(context,parent,std::nullopt,defs),demand);
            ImGui::PopID();
        }
        ImGui::Unindent();
    };
    for(size_t env=0;env<2;++env){
        std::optional<WS::Context> environment;
        for(size_t set=env*2;set<env*2+2;++set){
            auto context=WP::EquipmentContext(profession,types,set,elite);
            if(context.mainhand.empty()&&context.offhand.empty())continue;
            ImGui::PushID(static_cast<int>(set));
            std::string label;
            if(!context.mainhand.empty())label=WeaponDisplayName(context.mainhand);
            if(!context.offhand.empty()){if(!label.empty())label+=" / ";label+=WeaponDisplayName(context.offhand);}
            ImGui::TextColored(UI::SectionGold,"%s - %s",setNames[set],label.c_str());
            WP::SelectAttunements(context,primary,secondary);
            if(profession=="Ranger"&&context.mainhand=="Hammer"){
                const char* choices[]={"Alternatives",elite==WP::UntamedElite?"Untamed / non-unleashed":elite?"Ordinary":"Non-unleashed","Unleashed"};
                if(ReferenceDisclosure("##hammer_variants","Hammer reference")){
                    ImGui::Indent();
                    for(int slot=1;slot<5;++slot){
                        ImGui::PushID(slot);
                        const auto title="Skill "+std::to_string(slot+1);
                        (void)ReferenceChoice("##hammer_slot",title.c_str(),choices,3);
                        ImGui::PopID();
                    }
                    ImGui::Unindent();
                }
                for(int slot=1;slot<5;++slot){
                    ImGui::PushID(slot);
                    WP::SelectHammer(context,slot,ImGui::GetStateStorage()->GetInt(ImGui::GetID("##hammer_slot"),0));
                    ImGui::PopID();
                }
            }
            auto ids=WS::ReferenceIds(source,context);
            WP::MergeDemand(demand,ids);
            RenderReferenceBar(WS::Resolve(source,context,WS::ReadCachedDefinitions(ids)),demand);
            environment=WP::EnvironmentReferenceContext(context);
            supplementary(context,true,nullptr);
            ImGui::PopID();
        }
        if(environment){
            ImGui::PushID(env?"aquatic_reference":"terrestrial_reference");
            supplementary(*environment,false,env?water:land);
            ImGui::PopID();
        }
    }
    WP::Deduplicate(demand);
    if(!demand.empty())GW2API::FetchSkillDetailsAsync(demand,true);
    ImGui::PopID();
    ImGui::PopID();ImGui::PopID();ImGui::Unindent();ImGui::PopID();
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
void RenderSkillBarPreview(const std::array<AlterEgo::SkillEdit::DisplaySlot,5>& slots,float size,bool aquatic,size_t firstSlot){RenderSkillBarPreview<5>(slots,size,aquatic,firstSlot);}
}
