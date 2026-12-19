#include "UIControls.h"
#include "AccountIdentity.h"
#include "RecordSelectionCore.h"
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
#include "CharacterSelectionCore.h"
#include "EditorLifecycle.h"
#include "IconManager.h"
#include "ChatLink.h"
#include "SpecDescriptions.h"
#include "PublicCatalog.h"
#include "NavigationUI.h"
#include "CharacterDetailView.h"
#include "LibraryView.h"
#include "LibraryEditorPresentation.h"
using AlterEgo::CharacterDetailView::FindEquipment;
using AlterEgo::CharacterDetailView::BuildWardrobeLink;
using AlterEgo::CharacterDetailView::DemandVisibleEquipmentMetadata;
#include "LibraryModeFilter.h"
#include <nlohmann/json.hpp>
#include "AddonShared.h"
#include "ItemPresentation.h"
#include "TooltipCore.h"
#include "InfusionTotalsView.h"
#include "EquipmentLayout.h"
#include "CatalogPresentation.h"
#include "CompletionTheme.h"
#include "EquipmentChoiceCore.h"
#include "LibrarySkillIcon.h"
#include "GearEditCore.h"
#include "ComponentGearEditCore.h"
#include "SkillEditCore.h"
#include "UntrustedInput.h"
#include "RevisionSnapshot.h"
#include "ComposableGearPresentation.h"
#include "ComponentBrowseCore.h"
#include <climits>
namespace AlterEgo::LibraryView {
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
// Trait icon sizes and specialization badge width.
static const float TRAIT_ICON_SIZE = 32.0f;
static const float MINOR_TRAIT_SIZE = 26.0f;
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
bool RenderSkillIconCore(uint32_t skill_id, float size, bool editable,bool nameMenu,
                                const std::string& fallbackIconUrl,
                                const char* slotLabel,bool emptyKnown,bool unresolved,
                                bool inspectable,const std::function<void()>& related) {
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
        bool editable,const std::function<void(int,uint32_t)>& specEdit,const std::function<void(int,int,int)>& traitEdit,
        bool stableEditorGeometry,bool observedEvidence){
    std::array<uint32_t,3> ids{};
    for(int i=0;i<3;++i)ids[i]=lines[i].spec_id;
    auto picker=[&](int i){
        if(editable&&AlterEgo::UI::BeginContainedPopup("##spec_picker")){
            uint32_t next=ids[i];
            if(RenderSpecializationChoices(profession,ids,i,next)){
                if(next!=ids[i]||(!next&&!lines[i].explicitly_empty))specEdit(i,next);
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    };
    auto nameActions=[&](int i,const std::string& name,ImVec4 color,const std::string& fallback){
        if(editable&&ImGui::IsItemClicked())AlterEgo::UI::OpenContainedPopup("##spec_picker");
        const bool hovered=ImGui::IsItemHovered();
        if(ImGui::BeginPopupContextItem("##spec_context")){
            CopyNameMenuItem(name);
            if(editable&&ImGui::MenuItem("Clear Specialization"))specEdit(i,0);
            ImGui::EndPopup();
        }
        if(hovered)RenderSpecializationTooltip(name,color,fallback,editable);
    };
    const float iconSz = TRAIT_ICON_SIZE;
    const auto missingTraits=[&](const AlterEgo::SpecLine& spec,bool includeUnknown){
        if(!observedEvidence)return;
        const char* names[]={"Adept","Master","Grandmaster"};
        std::string status;
        for(int tier=0;tier<3;++tier)if(!spec.traits[tier]){
            const bool empty=(spec.empty_traits&(1u<<tier))!=0;
            if(!empty&&!includeUnknown)continue;
            if(!status.empty())status+="; ";
            status+=names[tier];status+=empty?": not selected":": not recorded";
        }
        if(!status.empty()){
            ImGui::PushStyleColor(ImGuiCol_Text,ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::TextWrapped("%s",status.c_str());
            ImGui::PopStyleColor();
        }
    };

    for (int i = 0; i < 3; i++) {
        const auto spec = lines[i];
        ImGui::PushID(i);
        if (spec.spec_id == 0) {
            const char* emptyLabel=observedEvidence&&!spec.explicitly_empty?
                (spec.empty_traits?"(specialization identity not recorded)":"(not recorded)"):"(not selected)";
            if(editable){
                if(RenderChipButton("+ Choose specialization",false))AlterEgo::UI::OpenContainedPopup("##spec_picker");
                if(ImGui::BeginPopupContextItem("##spec_context")){
                    if(!spec.explicitly_empty&&ImGui::MenuItem("Clear Specialization"))specEdit(i,0);
                    ImGui::EndPopup();
                }
                picker(i);
            }else if(stableEditorGeometry){
                const auto pos=ImGui::GetCursorScreenPos();
                const float w=std::min(ImGui::GetContentRegionAvail().x,AlterEgo::UI::CompactButtonWidth("+ Choose specialization"));
                ImGui::Dummy(ImVec2(std::max(1.f,w),AlterEgo::UI::ActionButtonHeight()));
                AlterEgo::UI::DrawBoundedRowLabel(ImGui::GetWindowDrawList(),pos,ImGui::GetItemRectMax(),
                    ImGui::GetColorU32(ImGuiCol_TextDisabled),emptyLabel);
            }else ImGui::TextDisabled("%s",emptyLabel);
            if(!spec.explicitly_empty)missingTraits(spec,false);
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
        // The same labels distinguish observed empty and unavailable
        // tiers, including when only the specialization identity is missing.
        missingTraits(spec,true);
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

// Render the same GW2 profession image used in the Characters roster in
// Shared profession icon and class color renderer for character selectors and
// build dialogs. Drawn on top of an existing ImGui control so all actions
// retain native focus, hover, accessibility and theme styling.
float DrawProfessionCharacterIcon(ImDrawList* dl,ImVec2 itemMin,float itemHeight,
    const std::string& profession,bool compact,float iconSize,float leading,float gap,uint32_t iconOverride) {
    if(compact)return leading;
    const float reserve=leading+iconSize+gap;
    const ImVec2 iconMin(itemMin.x + leading,
                         itemMin.y + (itemHeight - iconSize) * 0.5f);
    const ImVec2 iconMax(iconMin.x + iconSize, iconMin.y + iconSize);
    const uint32_t iconId = iconOverride?iconOverride:GetProfessionIconId(profession);
    // Fixed class artwork is embedded. Opening a picker must not fetch metadata.
    if (iconId) {
        Texture_t* tex = AlterEgo::IconManager::GetIcon(iconId);
        if (tex && tex->Resource) {
            dl->AddImage(tex->Resource, iconMin, iconMax);
            return reserve;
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
    return reserve;
}
namespace {
struct IdentityMetrics {float icon,leading,gap,trailing;};
IdentityMetrics CharacterEntryMetrics(bool tableRow){
    if(tableRow)return {ImGui::GetTextLineHeight(),0.f,ImGui::GetStyle().ItemInnerSpacing.x,0.f};
    const float scale=ImGui::GetFontSize()/13.f;
    return {17.f*scale,8.f*scale,7.f*scale,6.f*scale};
}
}
float ProfessionCharacterEntryReserve(bool compact,bool tableRow){
    const auto m=CharacterEntryMetrics(tableRow);
    return m.leading+(compact?0.f:m.icon+m.gap)+m.trailing;
}

// Use the same icon and profession color for Characters, Compare and the New
// Build profession choices. Optional prefixes stay neutral.
bool DrawProfessionCharacterEntry(ImDrawList* draw, ImVec2 min, ImVec2 max, const std::string& profession, const std::string& name, const char* prefix, bool preview, uint32_t iconOverride, bool bounded, const std::string& trailing,bool compact,bool tableRow) {
    const float h = max.y - min.y;
    const auto m=CharacterEntryMetrics(tableRow);
    const float y = min.y + (h - ImGui::GetTextLineHeight()) * 0.5f;
    float x = min.x + DrawProfessionCharacterIcon(draw,min,h,profession,compact,m.icon,m.leading,m.gap,iconOverride);
    const float right = max.x - (preview ? ImGui::GetFrameHeight() : m.trailing);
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
        uint32_t current,uint32_t& next,bool aquatic=false,bool opened=false) {
    if(!ImGui::IsPopupOpen(popup))return false;
    const auto choices=SelectableBuildSkillIds(profession,role,specs,allowAnySpec,aquatic,opened);
    constexpr float cell=42.f,gap=4.f;
    const auto& style=ImGui::GetStyle();
    namespace UI=AlterEgo::UI;
    const auto bounds=UI::ContainedFlyoutBounds();
    const float overhead=4.f*style.WindowPadding.x;
    const int preferred=std::max(1,std::min({8,static_cast<int>(choices.size()),static_cast<int>(std::ceil(std::sqrt(static_cast<float>(choices.size())*1.5f)))}));
    const int fit=AlterEgo::SkillEdit::IconColumns(std::max(1.f,bounds.GetWidth()-overhead),cell,gap,preferred);
    const float gridWidth=fit*cell+(fit-1)*gap+overhead;
    const auto heading=std::string(profession.empty()?"Choose a profession":profession)+" - "+role;
    const float popupWidth=std::min(bounds.GetWidth(),std::max({gridWidth,
        UI::ActionPairWidth("Clear slot","Cancel")+2.f*style.WindowPadding.x,
        ImGui::CalcTextSize(heading.c_str()).x+2.f*style.WindowPadding.x}));
    UI::ContentSizedWindow(popupWidth);
    if(!UI::BeginContainedPopup(popup))return false;
    bool selected=false;
    AlterEgo::UI::WrappedColoredText(ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),
        (std::string(profession.empty()?"Choose a profession":profession)+" - "+role).c_str());
    if(aquatic){
        AlterEgo::UI::WrappedColoredText(ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),"Only verified underwater choices are selectable.");
        const auto info=AlterEgo::GW2API::GetSkillInfo(current);
        if(info&&info->no_underwater.value_or(false))ImGui::TextWrapped("Current skill is marked NoUnderwater; retained until you change it.");
    }
    if(choices.empty())ImGui::TextDisabled(profession.empty()?"Select a profession first.":
        "No eligible skills available (metadata may be loading).");
    else {
        const float width=std::max(1.f,ImGui::GetContentRegionAvail().x);
        const float reserved=ImGui::GetCursorScreenPos().y-ImGui::GetWindowPos().y+
            UI::ActionFooterReserveForWidth(width,"Clear slot","Cancel")+style.WindowPadding.y;
        const float availableHeight=std::max(1.f,bounds.GetHeight()-reserved);
        const float usable=std::max(1.f,width-2.f*style.WindowPadding.x);
        int columns=AlterEgo::SkillEdit::IconColumns(usable,cell,gap,fit);
        const auto gridHeight=[&](int n){
            const float rows=static_cast<float>((choices.size()+n-1)/n);
            return rows*cell+(rows-1)*style.ItemSpacing.y+2.f*style.WindowPadding.y;
        };
        if(gridHeight(columns)>availableHeight)
            columns=AlterEgo::SkillEdit::IconColumns(std::max(1.f,usable-style.ScrollbarSize),cell,gap,fit);
        const float height=std::min(gridHeight(columns),availableHeight);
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
    const auto action=UI::ActionFooter("skill_picker_actions",true,"Clear slot","Cancel",UI::ButtonRole::Compact);
    if(action==UI::EditAction::Save){next=0;selected=true;}
    if(selected||action==UI::EditAction::Cancel)ImGui::CloseCurrentPopup();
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
    const bool opened=RenderSkillIconCore(current,size,true,false,{},label,evidence==E::Empty,unresolved);
    if(opened)AlterEgo::UI::OpenContainedPopup("##skill_picker");
    const bool hovered=ImGui::IsItemHovered();
    bool changed=false;
    auto choose=[&](uint32_t id){
        if(id==current&&(id||evidence==E::Empty))return;
        if(!OrdinarySkillChoiceAllowed(profession,role,specs,aquatic,id)){
            if(APIDefs)APIDefs->GUI_SendAlert("Skill is incompatible or its eligibility is not verified.");
            return;
        }
        next=id;changed=true;
    };
    if(ImGui::BeginPopupContextItem("##skill_edit_context")){
        const auto info=AlterEgo::GW2API::GetSkillInfo(current);
        ReferenceEntityActions(info?info->name:std::string{},AlterEgo::LINK_SKILL,current);
        if(AlterEgo::UI::MenuAction("Clear Skill",AlterEgo::UI::MenuIcon::Delete,current!=0||evidence!=E::Empty))choose(0);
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
    if(RenderSkillPickerPopup("##skill_picker",profession,role,specs,allowAnySpec,current,chosen,aquatic,opened))choose(chosen);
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

void RenderLiveSpecializations(const AlterEgo::BuildTemplate& bt){
    RenderSpecializationGrid(bt.specializations,bt.profession,false,[](int,uint32_t){},[](int,int,int){},false,true);
}
void RenderLiveSkills(const AlterEgo::BuildTemplate& bt,bool aquatic){
    RenderSkillSectionHeader(aquatic);
    RenderSkillBarPreview(AlterEgo::GW2API::ProjectLiveSkills(bt,aquatic).slots,ICON_SIZE,aquatic);
}
void DemandBuildReferenceMetadata(const AlterEgo::SavedBuild& build){DemandBuildMetadataFor(build);}
void RenderSkillBarPreview(const std::array<AlterEgo::SkillEdit::DisplaySlot,5>& slots,float size,bool aquatic,size_t firstSlot){RenderSkillBarPreview<5>(slots,size,aquatic,firstSlot);}
}
