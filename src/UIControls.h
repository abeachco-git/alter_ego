#pragma once
#include "SearchCore.h"
// Canonical general-purpose Alter Ego UI controls. Read docs/ui-components.md.
// Keep Nexus/ImGui 1.80 compatibility; no request or domain logic belongs here.
#include "imgui.h"
#include "UIControlTypes.h"
#include "imgui_internal.h"
#include "SplitPanelCore.h"
#include "EditorLifecycle.h"
#include "ItemDefinitionTypes.h"
#include <set>
#include <string>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <vector>
#include <functional>
#include <optional>

namespace AlterEgo::UI {
inline constexpr float TooltipWidth = 300.0f;
inline constexpr float ActiveRadius = 3.0f;
inline const ImVec4 DestructiveText(1.0f, 0.5f, 0.5f, 1.0f);
inline const ImVec4 SuccessText(0.48f, 0.82f, 0.52f, 1.0f);
inline const ImVec4 WarningText(1.0f, 0.80f, 0.34f, 1.0f);
inline const ImVec4 DifferenceText(1.0f, 0.58f, 0.50f, 1.0f);
inline const ImVec4 TooltipTitle(1.0f, 0.9f, 0.5f, 1.0f);
inline const ImVec4 TooltipBody(0.8f, 0.8f, 0.8f, 1.0f);
inline const ImVec4 SectionGold(0.70f, 0.58f, 0.20f, 1.0f);

// Ordinary window backgrounds only; never mutate the host style or popup opacity.
// Percentage is additional transparency relative to the current theme.
inline constexpr int MaxWindowTransparency=80;
inline int WindowTransparencyPercent=0;
inline int ClampWindowTransparency(double value){
    if(!(value>=0.0))return 0;
    if(value>=MaxWindowTransparency)return MaxWindowTransparency;
    return static_cast<int>(value);
}
enum class BackgroundRole { Ordinary, Protected, Editor };
inline constexpr float ProtectedBackgroundMinimum=.82f;
inline float BackgroundAlpha(float base,int percent,BackgroundRole role=BackgroundRole::Ordinary){
    if(role==BackgroundRole::Editor)return base;
    const float ordinary=base*(1.f-ClampWindowTransparency(percent)/100.f);
    return role==BackgroundRole::Protected?std::max(ordinary,std::min(base,ProtectedBackgroundMinimum)):ordinary;
}
// Composite a theme-colored local surface over an ordinary window to reach
// the same protected alpha. The zero setting adds no drawing or color changes.
inline float ProtectedOverlayAlpha(float base,int percent){
    const float ordinary=BackgroundAlpha(base,percent);
    const float target=BackgroundAlpha(base,percent,BackgroundRole::Protected);
    return ordinary<target?(target-ordinary)/(1.f-ordinary):0.f;
}
ImVec4 ReadableMetadataColor(ImVec4 color,int percent);
inline ImGuiID EditorBackgroundKey(){return ImHashStr("AlterEgo.EditorBackgroundRole");}
bool PreserveChildBackground(const ImGuiWindow* parent);
inline void ApplyWindowBackground(ImGuiCol color,BackgroundRole role=BackgroundRole::Ordinary){
    if(WindowTransparencyPercent&&role!=BackgroundRole::Editor)
        ImGui::SetNextWindowBgAlpha(BackgroundAlpha(ImGui::GetStyleColorVec4(color).w*ImGui::GetStyle().Alpha,WindowTransparencyPercent,role));
}
bool BeginWindow(const char* name,bool* open=nullptr,ImGuiWindowFlags flags=0,BackgroundRole role=BackgroundRole::Ordinary);
// Persistent draft windows are modeless, protected and non-collapsible.
// Only a real confirmation or transient choice uses the popup stack.
inline bool BeginEditorWindow(const char* name,bool* open=nullptr,ImGuiWindowFlags flags=0){
    return BeginWindow(name,open,flags|ImGuiWindowFlags_NoCollapse,BackgroundRole::Editor);
}
// Local decorative backing for compact status surfaces in ordinary windows.
// No new item, cursor movement, hit target, style override or popup changes.
void DrawProtectedBackground(ImVec2 min,ImVec2 max,float rounding=3.f);
inline bool BeginChild(const char* id,ImVec2 size=ImVec2(0,0),bool border=false,ImGuiWindowFlags flags=0){
    if(!PreserveChildBackground(ImGui::GetCurrentWindowRead()))
        ApplyWindowBackground(ImGuiCol_ChildBg);
    return ImGui::BeginChild(id,size,border,flags);
}

// Anchored list: outer pane owns toolbar; only the inner results scroll.
inline bool BeginAnchoredListPane(const char* id,ImVec2 size=ImVec2(0,0),bool border=true){
    return BeginChild(id,size,border,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
}
inline bool BeginAnchoredListResults(const char* id="##anchored_results"){
    return BeginChild(id,ImVec2(0,0),false);
}
// Presentation only: caller owns the native hit target and all data.
inline float TooltipWrapWidth(float base=TooltipWidth){
    return std::max(1.f,std::min(base*ImGui::GetFontSize()/13.f,ImGui::GetIO().DisplaySize.x-2.f*ImGui::GetStyle().WindowPadding.x-16.f));
}
void TooltipLine(const char* text,ImVec4 color=TooltipBody,float width=TooltipWidth);
inline void TooltipText(const char* title,const char* body){
    TooltipLine(title,TooltipTitle);TooltipLine(body);
}
void DetailTooltip(const char* title,const char* body=nullptr,ImVec4 color=TooltipTitle);
inline void Hint(const char* text){DetailTooltip(text,nullptr,TooltipBody);}
// A structured text tooltip whose first line is a qualified primary title.
void TitledTooltip(const std::string& lines);
enum class CompletionEvidence { Remaining, InProgress, Unclaimed, Complete, Unverified, Failed };
void CompletionEvidenceLine(CompletionEvidence evidence,const char* label=nullptr);
inline void DisabledHint(const char* reason){
    if(reason&&*reason&&ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))Hint(reason);
}
// Native 1.80 ellipsis geometry for manually drawn single-line rows.
// The owner retains its own hit target and full-text tooltip.
bool DrawEllipsizedText(ImDrawList* draw,ImVec2 min,ImVec2 max,ImU32 color,const std::string& text);
// A bounded single-line label with optional right-aligned metadata. The
// caller owns the native row, its ID, leading artwork and tooltip.
bool DrawBoundedRowLabel(ImDrawList* draw,ImVec2 min,ImVec2 max,
    ImU32 color,const std::string& label,const std::string& trailing={},
    std::optional<ImU32> trailingColor=std::nullopt);
// Native disclosure with a bounded title and two independent semantic
// statuses. The native header remains the last item for context actions.
bool StatusDisclosureHeader(const char* id,const std::string& title,const std::string& primary,ImU32 primaryColor,
    const std::string& secondary={},ImU32 secondaryColor=0);
// Render a one-line, full-cell hover target. Draw native artwork/text
// only when the entire measured row fits; otherwise show a bounded preview.
bool BoundedPricePreview(float measuredWidth,const std::string& preview,
    const std::function<void()>& drawFull);
inline void ClippedTextHint(bool hovered,const std::string& label,float available){
    if(hovered&&!label.empty()&&ImGui::CalcTextSize(label.c_str()).x>available)Hint(label.c_str());
}
using TooltipCore::FriendlyAttribute;
inline float ActionButtonHeight() { return std::max(ActionHeight, ImGui::GetFrameHeight()); }
// Retain compact baseline dimensions; grow only when the effective text
// needs the space. The same measured bounds drive drawing and hit geometry.
inline ImVec2 TextBadgeSize(const char* label,ImVec2 padding,float minHeight=0.f){
    const auto text=ImGui::CalcTextSize(label);
    return {text.x+2.f*padding.x,std::max(minHeight,text.y+2.f*padding.y)};
}
inline float TextRowHeight(float minHeight,float tallestContent,float verticalPadding){
    return std::ceil(std::max(minHeight,tallestContent+2.f*verticalPadding));
}
struct RowBadgeLayout {
    float height=0.f,titleHeight=0.f,titleRight=0.f,firstBadgeY=0.f,secondBadgeY=0.f;
    bool below=false,separate=false;
};
inline RowBadgeLayout MeasureRowBadges(float width,float minHeight,float left,float right,
    float minTitleWidth,ImVec2 first,ImVec2 second,float tallestFixed,float verticalPadding,float gap){
    const float line=ImGui::GetTextLineHeight();
    const float badgeH=std::max(first.y,second.y);
    const float badgeW=first.x+second.x+(first.x>0.f&&second.x>0.f?gap:0.f);
    const float available=std::max(0.f,width-left-right);
    RowBadgeLayout out;
    out.below=badgeW>0.f&&badgeW+minTitleWidth+gap>available;
    out.separate=out.below&&first.x>0.f&&second.x>0.f&&badgeW>std::max(0.f,width-right-8.f);
    out.titleHeight=TextRowHeight(minHeight,std::max({line,tallestFixed,out.below?0.f:badgeH}),verticalPadding);
    out.height=out.titleHeight;
    out.titleRight=std::max(left,width-right-(out.below||badgeW<=0.f?0.f:badgeW+gap));
    out.firstBadgeY=out.secondBadgeY=out.titleHeight*.5f;
    if(out.below){
        out.firstBadgeY=out.titleHeight+badgeH*.5f;
        out.secondBadgeY=out.firstBadgeY+(out.separate?badgeH+gap:0.f);
        out.height+=badgeH+(out.separate?badgeH+gap:0.f)+verticalPadding;
    }
    return out;
}
inline float MultilineHeight(float minimum,int lines){
    return std::max(minimum,ImGui::GetTextLineHeight()*std::max(1,lines)+2.f*ImGui::GetStyle().FramePadding.y);
}
// Fixed artwork retains its dimensions. Fit only its annotation, never the
// surrounding UI font, and preserve the native hit target for the exact value.
enum class TileBadgeCorner { BottomLeft, BottomRight, TopRight, Center };
struct TileBadgeLayout { ImVec2 min,max,textPos; float fontSize=0.f; };
TileBadgeLayout MeasureTileBadge(ImVec2 min,ImVec2 max,const char* label,TileBadgeCorner corner);
void DrawTileBadge(ImDrawList* draw,ImVec2 min,ImVec2 max,const char* label,TileBadgeCorner corner,
    ImU32 textColor=IM_COL32_WHITE,ImU32 background=IM_COL32(0,0,0,190));
// Use the native same-line baseline for text next to a custom-height action.
inline void AlignTextToActionHeight(float height){
    auto& dc=ImGui::GetCurrentWindow()->DC;
    dc.CurrLineTextBaseOffset=std::max(dc.CurrLineTextBaseOffset,(height-ImGui::GetTextLineHeight())*.5f);
}

enum class ButtonRole { Standard, Compact, Destructive, CompactDestructive };
bool Button(const char* label, ImVec2 size = ImVec2(0,0),
                   ButtonRole role = ButtonRole::Standard);
// Shared explicit edit footer. Callers own validation, draft and commit.
enum class EditAction { None, Save, Cancel };
inline void WrappedColoredText(const ImVec4& color,const std::string& message){
    ImGui::PushStyleColor(ImGuiCol_Text,color);
    ImGui::TextWrapped("%s",message.c_str());
    ImGui::PopStyleColor();
}
void ActionMessage(const char* message,bool error=false);
inline float ActionButtonWidth(const char* label){
    return std::max(80.f,ImGui::CalcTextSize(label,nullptr,true).x+2*ImGui::GetStyle().FramePadding.x);
}
inline float ActionPairWidth(const char* primary,const char* secondary){
    return ActionButtonWidth(primary)+ActionButtonWidth(secondary)+ImGui::GetStyle().ItemSpacing.x;
}
// Reserve the footer width before the auto-resize modal measures its content.
bool BeginConfirmationModal(const char* popup,const char* primary,const char* secondary="Cancel",ImGuiWindowFlags flags=0);
// Reserve only the actual footer content plus the gap after a scrolling child.
// Identical stack allocation for the two modes of a compact identity header.
inline ImVec2 HeaderActionStackSize(float available){
    const float natural=std::max({ActionButtonWidth("Edit"),ActionButtonWidth("Share"),ActionButtonWidth("Save"),ActionButtonWidth("Cancel")});
    return ImVec2(std::max(1.f,std::min(available,natural)),2.f*ActionButtonHeight()+ImGui::GetStyle().ItemSpacing.y);
}
float ActionFooterReserveForWidth(float width,const char* primary="Save",const char* secondary="Cancel",
    bool pending=false,const char* error=nullptr);
float ActionFooterReserve(const char* primary="Save",const char* secondary="Cancel",
    bool pending=false,const char* error=nullptr);
// Initial content estimate only; subsequent user resizing and scrolling
// remain native. Width and total height are already measured in pixels.
void InitialEditorSize(ImVec2 preferred,ImVec2 minimum,float margin=24.f,ImGuiCond condition=ImGuiCond_Appearing);
// Measure normal window chrome and footer separately from content. Existing
// graphical icon geometry is supplied in pixels, not scaled with the font.
ImVec2 MeasuredEditorSize(float contentWidth,float contentHeight,const char* primary="Save",
    bool pending=false,const char* error=nullptr);
void InitialCatalogSize(float contentWidth,int visibleRows,int formRows=2,float artworkHeight=0.f);
EditAction ActionFooter(const char* scope,bool enabled,const char* primary,
    const char* secondary="Cancel",ButtonRole role=ButtonRole::Standard,
    const char* reason=nullptr,bool pending=false,const char* error=nullptr,bool showStatus=true,float stackWidth=0.f);
inline EditAction SaveCancel(const char* scope,bool canSave=true,const char* saveLabel="Save",
    const char* reason=nullptr,bool pending=false,const char* error=nullptr){
    return ActionFooter(scope,canSave,saveLabel,"Cancel",ButtonRole::Standard,reason,pending,error);
}
inline EditAction ConfirmCancel(const char* scope,bool enabled,const char* confirm,
    const char* reason=nullptr,const char* error=nullptr,bool pending=false){
    return ActionFooter(scope,enabled,confirm,"Cancel",ButtonRole::Destructive,reason,pending,error);
}
// Read only the native ImGui key state, never install or override a host
// keyboard handler. An active field or deeper popup owns Escape first.
bool EditorEscape();
// Call at the owning window's stable ID scope every frame. No data is discarded
// until the caller receives true, including when a nested draft is dirty.
bool DiscardRequested(const char* popup,bool requested,bool dirty,bool pending=false,
    const char* message="Your unsaved changes will be lost.",bool* keptEditing=nullptr);
inline bool SmallButton(const char* label) { return ImGui::SmallButton(label); }
bool DestructiveMenuItem(const char* label, bool enabled = true);
// Original vector menu icons, compiled into the DLL. Keep native MenuItem/
// BeginMenu responsible for navigation, selection, focus and popup closing.
// A font-responsive text gutter reserves space; drawing is non-interactive.
// Muted menu headings are non-interactive; a bounded wrap avoids expanding a
// popup to the length of an arbitrary character/Loadout name.
void MenuSectionHeading(const char* title);
inline std::string MenuObjectHeading(const char* type,const std::string& name){
    return name.empty()?std::string(type):std::string(type)+" - "+name;
}
// Role ID is stable independently of display text, with the enclosing popup
// already scoped to its exact source. Identical action labels never collide.
class MenuSection {
public:
    MenuSection(const char* role,const char* title=nullptr,bool separator=false){
        if(separator)ImGui::Separator();
        ImGui::PushID(role);
        MenuSectionHeading(title);
    }
    ~MenuSection(){ImGui::PopID();}
    MenuSection(const MenuSection&)=delete;
    MenuSection& operator=(const MenuSection&)=delete;
};
enum class MenuIcon { New, Paste, Edit, Rename, Duplicate, Copy, Share, Compare, Preview, Delete, Regenerate, Open, Detach, Link, Save, Search, Filter, Clear, Settings };
std::string MenuIconLabel(const char* label);
void DrawMenuIcon(ImDrawList* draw,ImVec2 pos,MenuIcon icon,ImU32 color,float size);
// Native compact funnel; count and button use the same effective metrics.
bool IconButton(const char* id,MenuIcon icon,const char* hint,bool enabled=true,const char* disabledReason=nullptr);
float FilterButtonWidth(int activeCount);
bool FilterButton(int activeCount);
bool MenuAction(const char* label,MenuIcon icon,bool enabled=true,const char* reason=nullptr,const char* description=nullptr);
// Shared field configuration actions. Entity copying remains separately
// scoped; owners supply typed clipboard evidence and draft mutation adapters.
template<class Copy,class Paste,class Extra,class Clear>
inline void RenderFieldConfigurationMenu(bool entities,bool canCopy,bool canPaste,bool canClear,
    Copy copy,Paste paste,Extra extra,Clear clear){
    MenuSection configuration("configuration",entities?"Configuration":nullptr,entities);
    if(MenuAction("Copy",MenuIcon::Copy,canCopy))copy();
    if(MenuAction("Paste",MenuIcon::Paste,canPaste,"Clipboard configuration is not compatible."))paste();
    extra();
    if(MenuAction("Clear",MenuIcon::Delete,canClear))clear();
}
// Optional native preview: never submit an item or its group divider when unavailable.
inline constexpr const char* NativePreviewLabel="Preview in Game";
inline constexpr const char* NativePreviewHint="Open the native game preview using Pie UI.";
inline bool NativePreviewMenuAction(bool available,bool separate=false){
    if(!available)return false;
    if(separate)ImGui::Separator();
    return MenuAction(NativePreviewLabel,MenuIcon::Preview,true,nullptr,NativePreviewHint);
}
bool BeginActionMenu(const char* label,MenuIcon icon,bool enabled=true,const char* reason=nullptr);
bool AvailableActionButton(const char* label,ButtonRole role,bool enabled=true,const char* reason=nullptr,ImVec2 size=ImVec2(0,0));
// Preserve the nonselecting tab-button identity and native tab geometry.
void UnavailableTabButton(const char* label,const char* reason);
inline void FindInInventoryMenuAction(uint32_t item,void (*navigate)(uint32_t)){
    const bool available=item!=0&&navigate!=nullptr;
    if(MenuAction("Find in Inventory",MenuIcon::Search,available,
        item==0?"Exact item identity is unavailable.":"Inventory navigation is unavailable.")&&available)navigate(item);
}
// Shared outline disclosure geometry for custom collapsible groups.
void DrawDisclosureChevron(ImDrawList* draw,ImVec2 c,bool expanded,ImU32 color,float s=1.f);
bool DisclosureToggle(const char* id,bool expanded,const char* title,float height);
// Compact inline disclosure: shared outline chevron with a plain-text
// clickable heading. Unlike group headings with drag/context actions, both
// targets may toggle. No button fill, indentation or stored expansion policy.
bool DisclosureHeading(const char* id,bool expanded,const char* title);
// Shared split dropdown row: primary label navigates, independent side
// chevron opens a flyout. Caller owns popup contents and close policy.
struct TabFlyoutResult {bool clicked=false;ImVec2 anchor;};
TabFlyoutResult TabFlyoutRow(const char* label,bool selected,const char* arrowId,const char* popup,float labelWidth=190.f);
bool BeginCombo(const char* id, const char* preview,
                       ImGuiComboFlags flags = 0, float width = -1.0f,
                       ComboRole role = ComboRole::Native);
inline bool Combo(const char* label, int* selected, const char* const items[], int count,
                  int height = -1) {
    return ImGui::Combo(label, selected, items, count, height);
}
// Shared direction button; sorting remains a domain decision.
bool SortDirectionButton(const char* id,bool& ascending,float width=24.f);
inline bool SelectableOption(const char* label, bool selected = false) {
    const bool clicked = ImGui::Selectable(label, selected);
    if (selected) ImGui::SetItemDefaultFocus();
    return clicked;
}
// Attach an opt-in menu immediately after the native hit target, before another
// widget or popup changes the current item/window. Callers scope by stable entity ID.
// Context actions only; the caller owns projection and persistence.
template<class Apply>
inline void ExpansionActions(bool all,bool enabled,const Apply& apply) {
    if(ImGui::MenuItem(all?"Expand All":"Expand Group",nullptr,false,enabled))apply(true);
    if(ImGui::MenuItem(all?"Collapse All":"Collapse Group",nullptr,false,enabled))apply(false);
}
template<class Apply>
inline void ExpansionItemContext(const char* id,bool all,bool enabled,const Apply& apply) {
    if(ImGui::BeginPopupContextItem(id)){ExpansionActions(all,enabled,apply);ImGui::EndPopup();}
}
template<class Apply>
inline void ExpansionWindowContext(const char* id,bool enabled,const Apply& apply) {
    // Text-only headings have no HoveredId in the host ImGui. Do not let
    // a background popup displace their (or any existing entity) popup.
    if(ImGui::BeginPopupContextWindow(id,ImGuiPopupFlags_MouseButtonRight|
            ImGuiPopupFlags_NoOpenOverItems|ImGuiPopupFlags_NoOpenOverExistingPopup)){
        ExpansionActions(true,enabled,apply);ImGui::EndPopup();
    }
}
template<class Render>
inline void EntityContext(const char* id, Render render) {
    ImGui::PushID(static_cast<int>(ImGui::GetCurrentWindow()->DC.LastItemId));
    if (ImGui::BeginPopupContextItem(id)) { render(); ImGui::EndPopup(); }
    ImGui::PopID();
}
template<class Render>
inline bool EntityOption(const char* label, bool selected, Render render) {
    const bool clicked = SelectableOption(label, selected);
    EntityContext("##entity_option_actions", render);
    return clicked;
}
// InputTextEx in our vendored ImGui 1.80 already owns the clipboard context
// menu, selection, UTF-8 filtering and callbacks. Never add a second menu here.
inline bool InputText(const char* label, char* buffer, size_t capacity,
                      ImGuiInputTextFlags flags = 0) {
    return ImGui::InputText(label, buffer, capacity, flags);
}
inline bool InputTextWithHint(const char* label, const char* hint, char* buffer,
                              size_t capacity, ImGuiInputTextFlags flags = 0) {
    return ImGui::InputTextWithHint(label, hint, buffer, capacity, flags);
}
inline bool InputTextMultiline(const char* label, char* buffer, size_t capacity,
                               const ImVec2& size, ImGuiInputTextFlags flags = 0) {
    return ImGui::InputTextMultiline(label, buffer, capacity, size, flags);
}
int ResizeString(ImGuiInputTextCallbackData* data);
inline bool InputText(const char* label, std::string& str, ImGuiInputTextFlags flags = 0) {
    return ImGui::InputText(label, str.data(), str.capacity() + 1,
        flags | ImGuiInputTextFlags_CallbackResize, ResizeString, &str);
}
inline bool InputTextWithHint(const char* label, const char* hint, std::string& str,
                              ImGuiInputTextFlags flags = 0) {
    return ImGui::InputTextWithHint(label, hint, str.data(), str.capacity() + 1,
        flags | ImGuiInputTextFlags_CallbackResize, ResizeString, &str);
}
inline bool InputTextMultiline(const char* label, std::string& str, const ImVec2& size,
                               ImGuiInputTextFlags flags = 0) {
    return ImGui::InputTextMultiline(label, str.data(), str.capacity() + 1, size,
        flags | ImGuiInputTextFlags_CallbackResize, ResizeString, &str);
}
// Small forms have a stable responsive width but natural content height.
// At small display heights the window scrolls, including its footer; no
// unconditional child-height or hidden-message reserve is needed.
void ContentSizedWindow(float preferredWidth,float margin=24.f);
// Name-only record operations. The caller owns the stable target, validation
// and commit. Failed transactions leave the modeless draft intact.
template<class Commit>
inline void RenderNameAction(const char* popup,NameActionDraft& draft,bool valid,const char* explanation,Commit commit,
                             const std::function<std::string()>& generate={},const char* category=nullptr){
    if(!draft.open)return;
    if(draft.pending){draft.pending=false;ImGui::SetNextWindowFocus();}
    ContentSizedWindow(std::max(340.f,ImGui::GetFontSize()*26.f));
    bool windowOpen=true;
    if(!BeginEditorWindow(popup,&windowOpen,ImGuiWindowFlags_AlwaysAutoResize)){
        draft.closeRequested=draft.closeRequested||!windowOpen;
        ImGui::End();return;
    }
    ImGui::TextUnformatted(draft.duplicate?"Duplicate record":"Rename record");
    if(category&&*category)ImGui::TextDisabled("%s",category);
    if(explanation&&*explanation)ImGui::TextWrapped("%s",explanation);
    if(!valid)ImGui::TextWrapped("Record changed. Cancel and review again.");
    ImGui::TextUnformatted("Name");
    ImGui::SetNextItemWidth(-1);
    if(InputText("##name",draft.name)&&generate)draft.ManualEdit();
    if(generate){
        if(AvailableActionButton("Regenerate Name",ButtonRole::Standard,valid,"Record changed; reopen this dialog."))draft.Regenerate(generate());
        ImGui::TextDisabled("%s",draft.mode==NameActionDraft::Mode::Automatic?"Automatic":
            draft.mode==NameActionDraft::Mode::Custom?"Custom name":"Existing name");
    }
    const bool dirty=draft.Dirty();
    const bool named=draft.name.find_first_not_of(" \t\r\n")!=std::string::npos;
    const bool canSave=EditorLifecycle::CanSave(valid&&named,dirty,draft.duplicate);
    const char* reason=!valid?"Record changed; reopen this dialog.":!named?"Enter a name.":"No changes to save.";
    const auto action=SaveCancel("name_action",canSave,draft.duplicate?"Duplicate":"Save",reason,false,draft.error.c_str());
    if(action==EditAction::Save){
        if(commit(draft.name,draft.duplicate))draft={};
        else if(draft.error.empty())draft.error="Could not save. Check the name or reopen this record.";
    }else if(DiscardRequested("Discard changes?##name_action",
        action==EditAction::Cancel||!windowOpen||draft.closeRequested||EditorEscape(),dirty)){
        draft={};
    }
    draft.closeRequested=false;
    ImGui::End();
}
// Compact search and filter presentation. All query state and filtering
// semantics remain owned by the caller; these helpers never fetch data.
inline float CompactButtonWidth(const char* label) {
    return ImGui::CalcTextSize(label, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2.0f;
}
inline void SameLineIfActionFits(const char* label){
    if(ImGui::GetWindowPos().x+ImGui::GetContentRegionMax().x-ImGui::GetItemRectMax().x>=CompactButtonWidth(label)+ImGui::GetStyle().ItemSpacing.x)ImGui::SameLine();
}
bool NativePreviewButton(bool available,const char* id="##native_preview");
template<class Edit, class Clear, class HasText>
inline bool SearchFieldCore(const char* id, float width, Edit edit, Clear clear, HasText hasText) {
    ImGui::PushID(id);
    ImGui::BeginGroup();
    const float available = std::max(1.0f, width > 0.0f ? width : ImGui::GetContentRegionAvail().x);
    const float height = ImGui::GetFrameHeight();
    const float clearWidth = std::min(height, available * .4f);
    // One visual frame, two non-overlapping native item rectangles. Keep the
    // reserve even when empty: InputText owns its own clipping, scroll,
    // selection, clipboard menu and keyboard focus, not an overlapping icon.
    const auto origin = ImGui::GetCursorScreenPos();
    const auto& style = ImGui::GetStyle();
    ImGui::RenderFrame(origin, ImVec2(origin.x + available, origin.y + height),
        ImGui::GetColorU32(ImGuiCol_FrameBg), true, style.FrameRounding);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0,0,0,0));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.f);
    ImGui::SetNextItemWidth(std::max(1.f, available - clearWidth));
    bool changed = edit();
    ImGui::PopStyleColor();
    ImGui::SameLine(0.f, 0.f);
    if (hasText()) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0,0,0,0));
        const bool clicked = Button("##clear_search", ImVec2(clearWidth,height), ButtonRole::Compact);
        ImGui::PopStyleColor();
        if (ImGui::IsItemVisible()) {
            const auto a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
            const float size = std::min(ImGui::GetFontSize(), clearWidth);
            DrawMenuIcon(ImGui::GetWindowDrawList(), ImVec2((a.x+b.x-size)*.5f,(a.y+b.y-size)*.5f),
                MenuIcon::Clear, ImGui::GetColorU32(ImGuiCol_Text), size);
        }
        if (ImGui::IsItemHovered()) Hint("Clear search");
        if (clicked) { clear(); changed = true; }
    } else ImGui::Dummy(ImVec2(clearWidth,height));
    ImGui::PopStyleVar();
    ImGui::EndGroup();
    ImGui::PopID();
    return changed;
}
// Two-frame explicit focus: old host ImGui schedules programmatic focus for
// the following frame. Also select existing text when already active.
void PrepareSearchFocus(int focus);
template<size_t N>
inline bool SearchField(const char* id, const char* hint, char (&query)[N], float width = -1.0f, int focus = 0) {
    return SearchFieldCore(id, width,
        [&] { PrepareSearchFocus(focus);return InputTextWithHint("##query", hint, query, N, focus?ImGuiInputTextFlags_AutoSelectAll:0); },
        [&] { query[0] = '\0'; }, [&] { return query[0] != '\0'; });
}
inline bool SearchField(const char* id, const char* hint, std::string& query, float width = -1.0f, int focus = 0) {
    return SearchFieldCore(id, width,
        [&] { PrepareSearchFocus(focus);return InputTextWithHint("##query", hint, query, focus?ImGuiInputTextFlags_AutoSelectAll:0); },
        [&] { query.clear(); }, [&] { return !query.empty(); });
}
// Canonical popup field layout. Label comes first, then an aligned input.
// Hidden widget labels retain stable IDs within each field's own ID scope.
// Label and value share one baseline when space permits; narrow host
// panels wrap rather than clipping the label or forcing horizontal scroll.
float SettingField(const char* label);
// Returns true only on Reset or completion of a slider edit; the caller
// uses its existing preference-save callback.
bool WindowTransparencyControl();
void FilterFieldLabel(const char* label);
inline float FilterFieldWidth() {return ImGui::GetFontSize()*13.f;}
bool FilterChoice(const char* label, int& selected, const char* const options[], int count);
bool FilterChoice(const char* label, std::string& selected, const std::vector<std::string>& options);
bool FilterInt(const char* label,int& value);
// Checkbox multi-select: empty means unrestricted; keep popup open.
bool MultiFilterChoice(const char* label,std::set<std::string>& selected,
    const std::vector<std::pair<std::string,std::string>>& options);
// Group boundaries alone receive 3 extra pixels on each side. The native
// resize-down layout owns width calculation and clipping. Reserve the group
// width before the first tab submits its layout, then restore the available
// rectangle and shift subsequent native offsets before they are submitted.
// No spacer item, additional ID, style mutation or vendored ABI change.
struct TabDropdownState {
    bool pinned = false;
    bool popupOpen = false;
    bool suppressHoverUntilLeave = false;
    bool requestOpen = false;
    bool requestClose = false;
    bool labelClicked = false;
    bool headerHovered = false;
    float hoverSeconds = 0.0f;
    float outsideSeconds = 0.0f;
    ImVec2 anchor{};
};

// All grouped main tabs share one label/chevron interaction. Native tab
// ButtonBehavior already owns the active ID on mouse-down. Checking window
// hover without AllowWhenBlockedByActiveItem rejects that very press.
// Use the actual visible header geometry, not the post-tab content clip.
bool TabDropdownHeaderHovered(const ImGuiTabBar* bar,ImVec2 min,ImVec2 max);
void HandleTabDropdown(TabDropdownState& state, ImGuiTabBar* tabBar,
                              ImGuiID previousTab, ImGuiID currentTab,
                              ImVec2 tabMin, ImVec2 tabMax);

bool TabDropdownMenuHovered();

void FinishTabDropdown(TabDropdownState& state, bool actionSelected,
                              bool mouseOverMenu, bool mouseOverSubmenu = false);

void SyncTabDropdownOpen(TabDropdownState& state, const char* popup);


inline constexpr float TabGroupExtraGap=6.f;
struct TabGroupGaps {
    ImGuiTabBar* bar=nullptr;
    std::vector<ImGuiID> boundaries;
    float reserved=0.f;
    float originalMaxX=0.f;
    TabGroupGaps(ImGuiTabBar* current,std::initializer_list<ImGuiID> before):bar(current){
        if(!bar||!bar->WantLayout||!(bar->Flags&ImGuiTabBarFlags_FittingPolicyResizeDown))return;
        int live=0;
        for(const auto& tab:bar->Tabs){
            if(tab.LastFrameVisible<bar->PrevFrameVisible||tab.WantClose)continue;
            if(tab.Flags&(ImGuiTabItemFlags_Leading|ImGuiTabItemFlags_Trailing)){boundaries.clear();return;}
            if(live++&&std::find(before.begin(),before.end(),tab.ID)!=before.end())boundaries.push_back(tab.ID);
        }
        reserved=TabGroupExtraGap*static_cast<float>(boundaries.size());
        if(reserved<=0.f||bar->BarRect.GetWidth()<=reserved+1.f){reserved=0;return;}
        originalMaxX=bar->BarRect.Max.x;
        bar->BarRect.Max.x-=reserved;
    }
    TabGroupGaps(const TabGroupGaps&)=delete;
    TabGroupGaps& operator=(const TabGroupGaps&)=delete;
    void AfterFirstTab(){
        if(reserved<=0.f)return;
        bar->BarRect.Max.x=originalMaxX;
        if(!bar->WantLayout){
            float offset=0.f;
            for(auto& tab:bar->Tabs){
                if(std::find(boundaries.begin(),boundaries.end(),tab.ID)!=boundaries.end())offset+=TabGroupExtraGap;
                tab.Offset+=offset;
            }
            bar->ScrollingRectMaxX+=reserved;
            bar->WidthAllTabs+=reserved;
            bar->WidthAllTabsIdeal+=reserved;
            auto* window=ImGui::GetCurrentWindow();
            window->DC.CursorMaxPos.x=std::max(window->DC.CursorMaxPos.x,bar->BarRect.Min.x+bar->WidthAllTabs);
            window->DC.IdealMaxPos.x=std::max(window->DC.IdealMaxPos.x,bar->BarRect.Min.x+bar->WidthAllTabsIdeal);
        }
        reserved=0.f;
    }
    ~TabGroupGaps(){if(reserved>0.f)bar->BarRect.Max.x=originalMaxX;}
};
// Decorative group dividers in the actual enlarged central-tab gaps. Draw
// after all tabs have submitted, with no hit target or navigation stop.
void TabGroupDividerBefore(const ImGuiTabBar* bar,ImGuiID following);
// Splitter owns both SameLine calls. Capture before drawing the left child.
// Persist only explicit drag/reset, not temporary clamping on window resize.
struct SplitPanel {
    float width,height,overhead,left,def,minLeft,minRight,grip;
    SplitPanel(float preferred,float defaultWidth,float minimumLeft=120.f,float minimumRight=200.f)
        :width(ImGui::GetContentRegionAvail().x),height(std::max(1.f,ImGui::GetContentRegionAvail().y)),
         overhead(8.f+2.f*ImGui::GetStyle().ItemSpacing.x),def(defaultWidth),
         minLeft(minimumLeft),minRight(minimumRight),grip(8.f) {
        left=FitSplitWidth(preferred,width,overhead,minLeft,minRight);
    }
    bool Divider(const char* id,float& preferred) const {
        ImGui::SameLine();
        const auto pos=ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton(id,ImVec2(grip,height));
        const bool hover=ImGui::IsItemHovered(), active=ImGui::IsItemActive();
        if(hover||active)ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        bool save=false;
        if(hover&&ImGui::IsMouseDoubleClicked(0)) {preferred=def;save=true;}
        else if(active&&ImGui::GetIO().MouseDelta.x!=0.f)
            preferred=FitSplitWidth(left+ImGui::GetIO().MouseDelta.x,width,overhead,minLeft,minRight);
        if(ImGui::IsItemDeactivated())save=true;
        const float x=pos.x+grip*.5f;
        ImGui::GetWindowDrawList()->AddLine(ImVec2(x,pos.y),ImVec2(x,pos.y+height),
            hover||active?IM_COL32(180,160,80,220):IM_COL32(120,110,90,150),2.f);
        ImGui::SameLine();
        return save;
    }
};
// An empty remove action denotes required context, not an active filter.
struct FilterChip {
    std::string id;
    std::string label;
    std::function<void()> remove;
};
using FilterChips = std::vector<FilterChip>;
inline int ActiveFilterCount(const FilterChips& chips) {
    return static_cast<int>(std::count_if(chips.begin(), chips.end(),
        [](const FilterChip& chip) { return static_cast<bool>(chip.remove); }));
}
// A chip is one compact click target with its removal x on the right.
// Use the real filter key for identity, not the changing display value.
void RenderFilterChips(const FilterChips& chips, const std::function<void()>& reset);
// Shared immediate-apply popup footer. Reset keeps the popup and query;
// Close dismisses without changing caller-owned filter state.
bool FilterPopupFooter(bool canReset);
template<class Query, class CollectFilters, class DrawFilters, class ResetFilters>
inline bool SearchToolbar(const char* id, const char* hint, Query& query,
                          CollectFilters collectFilters,
                          DrawFilters drawFilters, ResetFilters resetFilters,
                          const char* actionLabel = nullptr, bool* actionClicked = nullptr, int focusSearch = 0,
                          std::optional<MenuIcon> actionIcon={},bool actionEnabled=true,const char* disabledReason=nullptr) {
    ImGui::PushID(id);
    const int activeCount = ActiveFilterCount(collectFilters());
    const float avail = std::max(1.0f, ImGui::GetContentRegionAvail().x);
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    // A toolbar containing a normal action (e.g. Refresh Prices) keeps
    // standard action height; align its search/filter controls to that height.
    if (actionLabel && !actionIcon) {
        ImVec2 pad = ImGui::GetStyle().FramePadding;
        pad.y = std::max(pad.y, (ActionButtonHeight() - ImGui::GetFontSize()) * 0.5f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, pad);
    }
    const float fw = FilterButtonWidth(activeCount);
    const float aw = actionLabel ? (actionIcon?ImGui::GetFrameHeight():CompactButtonWidth(actionLabel)) : 0.0f;
    const float reserve = fw + gap + (actionLabel ? aw + gap : 0.0f);
    const bool sameRow = avail >= reserve + ImGui::GetFrameHeight() + gap + ImGui::GetFontSize() * 6.0f;
    bool changed = SearchField("search", hint, query, sameRow ? avail - reserve : avail, focusSearch);
    if (sameRow) ImGui::SameLine();
    if (FilterButton(activeCount)) ImGui::OpenPopup("##filters");
    if (actionLabel) {
        if (sameRow || avail >= fw + gap + aw) ImGui::SameLine();
        const bool clicked = actionIcon?IconButton("##toolbar_action",*actionIcon,actionLabel,actionEnabled,disabledReason):Button(actionLabel);
        if (actionClicked) *actionClicked = clicked;
        if(!actionIcon)ImGui::PopStyleVar();
    } else if (actionClicked) *actionClicked = false;
    if (ImGui::IsPopupOpen("##filters")) {
        const auto& style=ImGui::GetStyle();
        const float minWidth=CompactButtonWidth("Reset filters")+CompactButtonWidth("Close")+
            style.ItemSpacing.x+2.f*(style.WindowPadding.x+style.WindowBorderSize)+2.f;
        const float displayWidth=std::max(1.f,ImGui::GetIO().DisplaySize.x-2.f*style.DisplaySafeAreaPadding.x);
        ImGui::SetNextWindowSizeConstraints(ImVec2(std::min(minWidth,displayWidth),0.f),ImVec2(displayWidth,FLT_MAX));
    }
    if (ImGui::BeginPopup("##filters")) {
        drawFilters();
        if(FilterPopupFooter(ActiveFilterCount(collectFilters())>0))resetFilters();
        ImGui::EndPopup();
    }
    RenderFilterChips(collectFilters(), resetFilters);
    ImGui::PopID();
    return changed;
}
// A catalog entry can be shown as a card in the full gear editor or a
// dropdown option in a standalone component. Both use the same search rules.
inline bool CatalogMatches(const char* name, const char* description, std::string filter) {
    return AlterEgo::Search::MatchesFields(AlterEgo::Search::Words(filter),{name?name:"",description?description:""});
}
bool CatalogCard(const char* id, const char* name, const char* description, bool selected);
inline bool CatalogOption(const char* name, const char* description, bool selected) {
    const bool clicked = SelectableOption(name, selected);
    if(ImGui::IsItemHovered())DetailTooltip(name,description);
    return clicked;
}
// A read-only two-column reference row is one native hit target. Measure both
// cells before submission, and keep the editable frame-padding convention out
// of this path. Table work bounds come from the pinned ImGui 1.80 layout.
struct ReferenceRowLayout {
    float height, labelY, valueY, linkY, wrap;
};
inline ReferenceRowLayout MeasureReferenceRow(float labelHeight,float valueHeight,float lineHeight,float wrap) {
    const float height=std::max(lineHeight,std::max(labelHeight,valueHeight));
    return {height,(height-labelHeight)*.5f,(height-valueHeight)*.5f,height*.5f,wrap};
}
// Compact reference geometry shared by native selectors and read-only rows.
inline constexpr ImGuiTableFlags CompactReferenceTableFlags=ImGuiTableFlags_SizingStretchProp|ImGuiTableFlags_RowBg|ImGuiTableFlags_NoSavedSettings;
void CompactReferenceColumns(float desiredLabelWidth);
void CompactReferenceLabel(const char* label);
bool ReferencePreviewRow(const char* id,const char* label,const std::string& value,
                                bool inherited,const char* hint,bool interactive=true,bool frameAligned=false,
                                ImTextureID valueIcon=nullptr,ImU32 valueColor=0);
inline void ActiveIndicator(ImDrawList* draw, ImVec2 center) {
    draw->AddCircleFilled(center, ActiveRadius, IM_COL32(60, 200, 80, 255));
}
} // namespace AlterEgo::UI
