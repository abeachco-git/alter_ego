#include <windows.h>
#include <algorithm>
#include "imgui.h"
#include "imgui_internal.h"
#include "AddonShared.h"
#include "UIControls.h"
#include "AddonTheme.h"
#include "ChatBridge.h"
#include <vector>

// Use one height for every compact mode chip, including the editor header.
float CompactGameModeChipHeight() {
    return ImMax(22.0f, ImGui::GetTextLineHeight() + 4.0f);
}

void RenderSectionHeader(const char* label, ImVec4 color, const char* suffix) {
    ImVec2 pos = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x;
    float h = ImMax(kAlterEgoActionButtonHeight, ImGui::GetTextLineHeightWithSpacing() + 8.0f);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    // Gradient background
    ImU32 left = ImGui::ColorConvertFloat4ToU32(
        ImVec4(color.x * 0.22f, color.y * 0.22f, color.z * 0.22f, 0.55f));
    ImU32 right = IM_COL32(0, 0, 0, 0);
    dl->AddRectFilledMultiColor(
        ImVec2(pos.x + 4.0f, pos.y),
        ImVec2(pos.x + w, pos.y + h),
        left, right, right, left);

    // Left gold accent bar (vertical)
    ImU32 barTop = ImGui::ColorConvertFloat4ToU32(ImVec4(
        std::min(1.0f, color.x * 1.30f),
        std::min(1.0f, color.y * 1.30f),
        std::min(1.0f, color.z * 1.30f), 1.0f));
    ImU32 barBot = ImGui::ColorConvertFloat4ToU32(ImVec4(
        color.x * 0.70f, color.y * 0.70f, color.z * 0.70f, 1.0f));
    dl->AddRectFilledMultiColor(
        ImVec2(pos.x, pos.y + 2.0f),
        ImVec2(pos.x + 3.0f, pos.y + h - 2.0f),
        barTop, barTop, barBot, barBot);

    // Accent underline
    dl->AddLine(ImVec2(pos.x + 4.0f, pos.y + h), ImVec2(pos.x + w, pos.y + h),
        ImGui::ColorConvertFloat4ToU32(ImVec4(color.x, color.y, color.z, 0.35f)), 1.0f);

    ImGui::SetCursorScreenPos(ImVec2(pos.x + 10.0f,
        pos.y + (h - ImGui::GetTextLineHeight()) * 0.5f));
    ImGui::TextColored(color, "%s", label);
    if (suffix) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.50f, 0.47f, 0.40f, 1.0f), "%s", suffix);
    }
    ImGui::SetCursorScreenPos(ImVec2(pos.x, pos.y + h + 3.0f));
}

// Same established heading, with a single native compact action in its
// reserved right region. On very narrow panes put the action below.
void RenderSectionHeaderAction(const char* label,ImVec4 color,const std::function<void()>& action){
    const auto p=ImGui::GetCursorScreenPos();
    const auto width=std::max(1.f,ImGui::GetContentRegionAvail().x);
    const float height=std::max(kAlterEgoActionButtonHeight,ImGui::GetTextLineHeightWithSpacing()+8.f);
    const float size=ImGui::GetFrameHeight(),gap=ImGui::GetStyle().ItemSpacing.x;
    RenderSectionHeader(label,color);
    if(!action)return;
    const auto after=ImGui::GetCursorScreenPos();
    if(width>=ImGui::CalcTextSize(label).x+10.f+size+gap&&height>=size){
        ImGui::SetCursorScreenPos(ImVec2(p.x+width-size,p.y+(height-size)*.5f));
        action();
        ImGui::SetCursorScreenPos(after);
    }else action();
}

float CompactGameModeChipWidth(const char* label){return ImGui::CalcTextSize(label,nullptr,true).x+16.f;}

// Standard action button: font-responsive height and centered label.
bool RenderActionButton(const char* label, ImVec2 size) {
    return AlterEgo::UI::Button(label, size);
}

// Gold-trimmed button — primary-action vocabulary matching RenderSectionHeader.
// size = ImVec2(0,0) auto-sizes to label; pass explicit size for fixed-width rows.
// Returns true on click.
bool RenderGoldButton(const char* label, ImVec2 size) {
    ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.18f, 0.14f, 0.06f, 0.85f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.28f, 0.22f, 0.10f, 0.95f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(0.36f, 0.28f, 0.12f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_Border,        ImVec4(0.70f, 0.58f, 0.20f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_Text,          ImVec4(0.95f, 0.85f, 0.55f, 1.00f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.5f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f, 7.0f));
    bool clicked = RenderActionButton(label, size);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(5);
    return clicked;
}

// Small chip-style button — secondary action vocabulary.
// active: highlighted (gold tint) when true.
// accentColor: optional accent (e.g. profession colour or status colour). Pass ImVec4(0,0,0,0) for default gold.
// Returns true on click.
bool RenderChipButton(const char* label, bool active, ImVec4 accentColor, bool compact) {
    bool hasAccent = (accentColor.w > 0.01f);
    ImVec4 base    = hasAccent ? ImVec4(accentColor.x * 0.30f, accentColor.y * 0.30f, accentColor.z * 0.30f, 0.55f)
                               : ImVec4(0.15f, 0.13f, 0.09f, 0.55f);
    ImVec4 hover   = hasAccent ? ImVec4(accentColor.x * 0.45f, accentColor.y * 0.45f, accentColor.z * 0.45f, 0.75f)
                               : ImVec4(0.25f, 0.20f, 0.10f, 0.75f);
    ImVec4 actVar  = hasAccent ? ImVec4(accentColor.x * 0.55f, accentColor.y * 0.55f, accentColor.z * 0.55f, 0.90f)
                               : ImVec4(0.50f, 0.40f, 0.18f, 0.80f);
    ImVec4 text    = active    ? ImVec4(0.95f, 0.85f, 0.55f, 1.00f)
                               : ImVec4(0.78f, 0.76f, 0.66f, 1.00f);

    ImGui::PushStyleColor(ImGuiCol_Button,        active ? actVar : base);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, hover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  actVar);
    ImGui::PushStyleColor(ImGuiCol_Text,          text);
    bool clicked = false;
    if (compact) {
        // The normal 7px vertical FramePadding is taller than the spare room
        // inside a 22px chip. ImGui clips its text content to the padded rect,
        // placing the glyphs visibly too low. Match padding to compact height.
        // This single renderer serves New, Import, Save and Edit game modes.
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 2.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.5f, 0.5f));
        clicked = AlterEgo::UI::Button(label, ImVec2(0.0f, CompactGameModeChipHeight()), AlterEgo::UI::ButtonRole::Compact);
        ImGui::PopStyleVar(2);
    } else {
        clicked = RenderActionButton(label);
    }
    ImGui::PopStyleColor(4);
    return clicked;
}

// Gold-bordered combo box. Wraps ImGui::BeginCombo with themed styling for both
// the closed combo button and the open popup.
//
// `id`:      ImGui id (e.g. "##AccountSelect").
// `current`: the label shown when collapsed.
// `width`:   <= 0 means caller already used SetNextItemWidth; > 0 sets the width here.
//
// Usage:
//   if (RenderThemedCombo("##acct", currentLabel.c_str(), 180.0f)) {
//       if (ImGui::Selectable("...", isSel)) {...}
//       ImGui::EndCombo();
//   }
//
// Returns true when the combo is open (same contract as ImGui::BeginCombo).
// Caller is responsible for ImGui::EndCombo() when the function returns true.
bool RenderThemedCombo(const char* id, const char* current, float width) {
    return AlterEgo::UI::BeginCombo(id, current, 0, width, AlterEgo::UI::ComboRole::Gold);
}


// Small inline loading spinner: rotating partial arc + label.
// Used in place of plain "Loading..." text to signal active work.
void RenderSpinner(const char* label, ImVec4 color) {
    float lineH = ImGui::GetTextLineHeight();
    float radius = lineH * 0.40f;
    ImVec2 cursor = ImGui::GetCursorScreenPos();
    ImVec2 center(cursor.x + radius + 2.0f, cursor.y + lineH * 0.5f);
    float t = (float)ImGui::GetTime();
    float start = t * 6.0f;
    float end = start + IM_PI * 1.5f;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PathClear();
    dl->PathArcTo(center, radius, start, end, 32);
    dl->PathStroke(ImGui::ColorConvertFloat4ToU32(color), false, 2.0f);
    ImGui::Dummy(ImVec2(radius * 2.0f + 6.0f, lineH));
    if (label && *label) {
        ImGui::SameLine(0, 6);
        ImGui::TextColored(color, "%s", label);
    }
}

void CopyNameMenuItem(const std::string& name,const char* label,bool icon) {
    if(!name.empty()&&(icon?AlterEgo::UI::MenuAction(label,AlterEgo::UI::MenuIcon::Copy):ImGui::MenuItem(label)))CopyToClipboard(name);
}

void WhisperSelfMenuItem(const std::string& link) {
    if(link.empty())return;
    const auto* reason=AlterEgo::ChatBridge::WhisperSelfUnavailable(link);
    ImGui::PushID(link.c_str());
    if(AlterEgo::UI::MenuAction("Whisper Self",AlterEgo::UI::MenuIcon::Share,reason==nullptr,reason,
       "Send this link to your active character through native game chat."))
        AlterEgo::ChatBridge::QueueWhisperSelf(link);
    ImGui::PopID();
}
void CopyNativeLinkMenuItem(const std::string& link,const char* label) {
    if(!link.empty()&&AlterEgo::UI::MenuAction(label,AlterEgo::UI::MenuIcon::Link))CopyToClipboard(link);
    ImGui::PushID(label);
    WhisperSelfMenuItem(link);
    ImGui::PopID();
}

void CopyEntityChatLink(AlterEgo::ChatLinkType kind,uint32_t id,const char* label,
                              uint32_t skin,uint32_t upgrade1,uint32_t upgrade2) {
    CopyNativeLinkMenuItem(AlterEgo::ChatLink::EncodeEntity(kind,id,skin,upgrade1,upgrade2),label);
}

void AchievementReferenceActions(const std::string& name,uint32_t parentId) {
    CopyNameMenuItem(name);
    ReferenceWikiSearchAction(name);
    if(parentId && AlterEgo::UI::MenuAction("Open in Achievements",AlterEgo::UI::MenuIcon::Open))
        RequestAchievementNavigation(parentId);
}

void CopyEntityMenu(const std::string& name,AlterEgo::ChatLinkType kind,uint32_t id) {
    CopyNameMenuItem(name,"Copy Name",true);
    CopyEntityChatLink(kind,id);
}

void NameOptionContext(const std::string& name) {
    if(name.empty())return;
    ImGui::PushID(name.c_str());AlterEgo::UI::EntityContext("##name_actions",[&]{CopyNameMenuItem(name,"Copy Name",true);});ImGui::PopID();
}

void RenderCharacterIdentityMenuActions(const std::string& character,const std::string& account,
    bool separateLoad,const char* copyLabel,bool allowLoad) {
    CopyNameMenuItem(character,copyLabel);
    if(allowLoad&&FastLoadActionsEnabled()){
        if(separateLoad&&!character.empty())ImGui::Separator();
        RenderCharacterLoadMenu("Load Character",character,account);
    }
}

namespace AlterEgo::UI {
// --- GW2-Themed UI Style ---

static ImGuiStyle g_GW2Style;
static std::vector<ImGuiStyle> g_StyleStack;

static void PushGW2Theme() {
    g_StyleStack.push_back(ImGui::GetStyle());
    ImGui::GetStyle() = g_GW2Style;
}

static void PopGW2Theme() {
    if (!g_StyleStack.empty()) {
        ImGui::GetStyle() = g_StyleStack.back();
        g_StyleStack.pop_back();
    }
}

void BuildGW2Theme() {
    // Start from the current (Nexus default) style so we inherit base values
    g_GW2Style = ImGui::GetStyle();
    ImGuiStyle& s = g_GW2Style;

    // Rounding
    s.WindowRounding    = 6.0f;
    s.ChildRounding     = 4.0f;
    s.FrameRounding     = 4.0f;
    s.PopupRounding     = 5.0f;
    s.ScrollbarRounding = 6.0f;
    s.GrabRounding      = 3.0f;
    s.TabRounding       = 4.0f;

    // Spacing & padding
    s.WindowPadding     = ImVec2(10, 10);
    // Tabs, buttons and combos share a font-responsive baseline.
    // Toolbars use RenderActionButton instead of SmallButton (which drops Y padding).
    s.FramePadding      = ImVec2(8, 7);
    s.ItemSpacing       = ImVec2(8, 6);
    s.ItemInnerSpacing  = ImVec2(6, 4);
    s.ScrollbarSize     = 12.0f;
    s.GrabMinSize       = 8.0f;
    s.WindowBorderSize  = 1.0f;
    s.ChildBorderSize   = 1.0f;
    s.PopupBorderSize   = 1.5f;
    s.FrameBorderSize   = 0.0f;
    s.TabBorderSize     = 0.0f;

    // Colors — dark slate base with warm gold accents
    ImVec4* c = s.Colors;

    // Backgrounds
    c[ImGuiCol_WindowBg]             = ImVec4(0.08f, 0.08f, 0.10f, 0.96f);
    c[ImGuiCol_ChildBg]              = ImVec4(0.07f, 0.07f, 0.09f, 0.80f);
    c[ImGuiCol_PopupBg]              = ImVec4(0.085f, 0.075f, 0.06f, 0.97f);

    // Borders
    c[ImGuiCol_Border]               = ImVec4(0.28f, 0.25f, 0.18f, 0.50f);
    c[ImGuiCol_BorderShadow]         = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);

    // Frames (input boxes, combos)
    c[ImGuiCol_FrameBg]              = ImVec4(0.14f, 0.13f, 0.11f, 0.80f);
    c[ImGuiCol_FrameBgHovered]       = ImVec4(0.22f, 0.20f, 0.14f, 0.80f);
    c[ImGuiCol_FrameBgActive]        = ImVec4(0.28f, 0.25f, 0.16f, 0.90f);

    // Title bar
    c[ImGuiCol_TitleBg]              = ImVec4(0.10f, 0.09f, 0.07f, 1.00f);
    c[ImGuiCol_TitleBgActive]        = ImVec4(0.16f, 0.14f, 0.08f, 1.00f);
    c[ImGuiCol_TitleBgCollapsed]     = ImVec4(0.08f, 0.07f, 0.05f, 0.75f);

    // Menu bar
    c[ImGuiCol_MenuBarBg]            = ImVec4(0.12f, 0.11f, 0.09f, 1.00f);

    // Scrollbar
    c[ImGuiCol_ScrollbarBg]          = ImVec4(0.06f, 0.06f, 0.07f, 0.60f);
    c[ImGuiCol_ScrollbarGrab]        = ImVec4(0.30f, 0.27f, 0.18f, 0.80f);
    c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.40f, 0.36f, 0.22f, 0.90f);
    c[ImGuiCol_ScrollbarGrabActive]  = ImVec4(0.50f, 0.44f, 0.26f, 1.00f);

    // Checkmark, slider
    c[ImGuiCol_CheckMark]            = ImVec4(0.90f, 0.75f, 0.25f, 1.00f);
    c[ImGuiCol_SliderGrab]           = ImVec4(0.70f, 0.58f, 0.20f, 1.00f);
    c[ImGuiCol_SliderGrabActive]     = ImVec4(0.85f, 0.70f, 0.25f, 1.00f);

    // Buttons — warm gold
    c[ImGuiCol_Button]               = ImVec4(0.22f, 0.20f, 0.12f, 0.80f);
    c[ImGuiCol_ButtonHovered]        = ImVec4(0.35f, 0.30f, 0.14f, 0.90f);
    c[ImGuiCol_ButtonActive]         = ImVec4(0.45f, 0.38f, 0.16f, 1.00f);

    // Headers (selectables, collapsing headers)
    c[ImGuiCol_Header]               = ImVec4(0.18f, 0.16f, 0.10f, 0.70f);
    c[ImGuiCol_HeaderHovered]        = ImVec4(0.28f, 0.24f, 0.12f, 0.80f);
    c[ImGuiCol_HeaderActive]         = ImVec4(0.35f, 0.30f, 0.14f, 0.90f);

    // Separator
    c[ImGuiCol_Separator]            = ImVec4(0.28f, 0.25f, 0.18f, 0.40f);
    c[ImGuiCol_SeparatorHovered]     = ImVec4(0.50f, 0.42f, 0.20f, 0.70f);
    c[ImGuiCol_SeparatorActive]      = ImVec4(0.65f, 0.55f, 0.25f, 1.00f);

    // Resize grip
    c[ImGuiCol_ResizeGrip]           = ImVec4(0.30f, 0.27f, 0.18f, 0.30f);
    c[ImGuiCol_ResizeGripHovered]    = ImVec4(0.50f, 0.44f, 0.26f, 0.60f);
    c[ImGuiCol_ResizeGripActive]     = ImVec4(0.65f, 0.55f, 0.25f, 0.90f);

    // Tabs — gold accent for active
    c[ImGuiCol_Tab]                  = ImVec4(0.14f, 0.13f, 0.10f, 0.86f);
    c[ImGuiCol_TabHovered]           = ImVec4(0.35f, 0.30f, 0.14f, 0.90f);
    c[ImGuiCol_TabActive]            = ImVec4(0.28f, 0.24f, 0.10f, 1.00f);
    c[ImGuiCol_TabUnfocused]         = ImVec4(0.10f, 0.09f, 0.07f, 0.97f);
    c[ImGuiCol_TabUnfocusedActive]   = ImVec4(0.18f, 0.16f, 0.10f, 1.00f);

    // Text
    c[ImGuiCol_Text]                 = ImVec4(0.90f, 0.87f, 0.78f, 1.00f);
    c[ImGuiCol_TextDisabled]         = ImVec4(0.50f, 0.47f, 0.40f, 1.00f);

    // Modal dim background
    c[ImGuiCol_ModalWindowDimBg]     = ImVec4(0.00f, 0.00f, 0.00f, 0.60f);

    // Nav highlight
    c[ImGuiCol_NavHighlight]         = ImVec4(0.70f, 0.58f, 0.20f, 1.00f);

    // Table
    c[ImGuiCol_TableHeaderBg]        = ImVec4(0.14f, 0.13f, 0.10f, 1.00f);
    c[ImGuiCol_TableBorderStrong]    = ImVec4(0.28f, 0.25f, 0.18f, 0.60f);
    c[ImGuiCol_TableBorderLight]     = ImVec4(0.22f, 0.20f, 0.15f, 0.40f);
    c[ImGuiCol_TableRowBg]           = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    c[ImGuiCol_TableRowBgAlt]        = ImVec4(0.10f, 0.10f, 0.08f, 0.30f);

    // Plot (progress bars)
    c[ImGuiCol_PlotHistogram]        = ImVec4(0.65f, 0.55f, 0.15f, 1.00f);
    c[ImGuiCol_PlotHistogramHovered] = ImVec4(0.80f, 0.68f, 0.20f, 1.00f);
}

ThemeGuard::ThemeGuard(){PushGW2Theme();}
ThemeGuard::~ThemeGuard(){PopGW2Theme();}
}
