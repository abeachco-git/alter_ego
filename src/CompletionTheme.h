#pragma once
#include "GroupBrowseCore.h"
#include "SectionLayout.h"
#include "UIControls.h"

// Unified progress/completion visual language for Alter Ego.
// Shared by the Characters-independent Achievements, Vault, and Clears views.
//   Complete: distinctly darker cells and muted text + subtle checkmark.
//   Available/incomplete: bright text, no status border or dot.
//   Gold: partial progress, selection/pins, and unclaimed rewards.
//   Green: completed sections and full (only when shown) progress bars.
//   Unknown: never imply completion when account data is missing.
// Keep all completion colors and row primitives here so these tabs stay aligned.
#include "imgui.h"

namespace AlterEgo::CompletionTheme {
// Layered surfaces: dark group = structure, individual cells = actionable work.
inline constexpr ImU32 kGroupBackground = IM_COL32(26, 28, 32, 246);
inline constexpr ImU32 kForecastGroup=IM_COL32(29,48,51,246),kForecastTile=IM_COL32(52,73,75,245),kForecastChip=IM_COL32(37,54,56,245),kForecastHeading=IM_COL32(155,202,197,255);
inline constexpr ImU32 kForecastSubgroup=IM_COL32(37,59,61,246);
inline constexpr ImU32 kAvailableBackground = IM_COL32(58, 61, 68, 245);
// Secondary encounters are still available, but intentionally less prominent.
inline constexpr ImU32 kSecondaryBackground = IM_COL32(43, 46, 51, 245);
inline constexpr ImU32 kCompletedBackground = IM_COL32(32, 35, 39, 245);
inline constexpr ImU32 kAvailableIndicator = IM_COL32(69, 72, 79, 245);
inline constexpr ImU32 kCompletedIndicator = IM_COL32(30, 33, 37, 245);
inline constexpr ImU32 kRowBackground = kAvailableBackground;
inline constexpr ImU32 kCompleteBorder = IM_COL32(105, 194, 126, 240);
inline constexpr ImU32 kCompleteDot = IM_COL32(105, 204, 126, 255);
inline constexpr ImU32 kCompleteMark = IM_COL32(137, 148, 141, 205);
inline constexpr ImU32 kProgressTrack = IM_COL32(47, 49, 55, 200);
inline constexpr ImU32 kBountyToday = IM_COL32(255, 166, 92, 255);
inline constexpr ImU32 kBountyFuture = IM_COL32(101, 207, 203, 255);
inline constexpr ImU32 kMetaText = IM_COL32(162, 163, 160, 230);
inline constexpr float kHeadingScale = 1.18f;
inline constexpr ImU32 kCompleteText = IM_COL32(112, 120, 114, 235);
inline constexpr ImU32 kSecondaryText = IM_COL32(174, 177, 172, 245);
inline constexpr ImU32 kAvailableText = IM_COL32(236, 232, 221, 255);
inline constexpr ImU32 kSelectedGold = IM_COL32(232, 196, 122, 230);
inline constexpr ImU32 kInProgressGold = IM_COL32(244, 196, 122, 230);
inline constexpr ImU32 kUnknownText = IM_COL32(160, 155, 140, 255);

inline ImU32 Text(bool complete, bool secondary = false) {
    // Completion always wins over priority: all completed cells use the exact
    // same shared palette, whether they are bosses or secondary encounters.
    return complete ? kCompleteText : secondary ? kSecondaryText : kAvailableText;
}
inline void DrawRow(ImDrawList* draw, const ImVec2& min, const ImVec2& max,
                    bool complete, float rounding = 3.0f, bool secondary = false) {
    // Group backgrounds never change with completion. A completed cell must
    // remain perceptibly distinct from its group but noticeably darker than
    // unfinished bosses; incomplete secondary cells sit between the two.
    draw->AddRectFilled(min, max,
        complete ? kCompletedBackground :
        secondary ? kSecondaryBackground : kAvailableBackground, rounding);
}
// Group backgrounds visually separate wings and daily fractals from their
// item cells. Never color an outer group based on completion state.
inline void DrawGroup(ImDrawList* draw, const ImVec2& min,
                      const ImVec2& max, float rounding = 3.0f) {
    draw->AddRectFilled(min, max, kGroupBackground, rounding);
}
// Content-sized backdrop, not a child window: all content remains in the
// owning scroll region. Use only outside active ImGui table/column splits.
struct ContentGroupStyle {
    float inset=0.f,pad=6.f; // logical pixels, scaled once
    ImU32 color=kGroupBackground;
};
template<class Render>
inline void RenderContentGroup(Render render,ContentGroupStyle style={}){
    const float scale=ImGui::GetFontSize()/13.f;
    const float inset=std::min(style.inset*scale,std::max(0.f,(ImGui::GetContentRegionAvail().x-2.f)*.5f));
    const float pad=style.pad*scale;
    if(inset>0.f)ImGui::Indent(inset);
    const auto start=ImGui::GetCursorScreenPos();
    const float width=std::max(1.f,ImGui::GetContentRegionAvail().x-inset);
    auto* draw=ImGui::GetWindowDrawList();ImDrawListSplitter layers;
    layers.Split(draw,2);layers.SetCurrentChannel(draw,1);
    ImGui::BeginGroup();
    ImGui::Indent(pad);
    ImGui::SetCursorScreenPos(ImVec2(start.x+pad,start.y+pad));
    render(inset+pad);
    const float bottom=ImGui::GetCursorScreenPos().y;
    ImGui::Unindent(pad);
    ImGui::SetCursorScreenPos(ImVec2(start.x,bottom));
    ImGui::Dummy(ImVec2(width,pad));
    ImGui::EndGroup();
    const auto end=ImGui::GetItemRectMax();
    layers.SetCurrentChannel(draw,0);draw->AddRectFilled(start,ImVec2(start.x+width,end.y),style.color,3.f);
    layers.Merge(draw);
    if(inset>0.f)ImGui::Unindent(inset);
}
// Native measured rows: position only the cells of the current row. ImGui
// owns each row's advancement and the containing window's scroll extent.
// Cell callbacks may submit independent native hit targets (e.g. tier chips).
// Keep this outside tables; never rewind across an entire multi-row group.
template<class Render>
inline void RenderPackedRows(const SectionLayout::Layout& layout,
                             const std::vector<float>& heights,float gap,
                             float leftInset,Render render){
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,
        ImVec2(ImGui::GetStyle().ItemSpacing.x,gap));
    size_t i=0;
    for(int row=0;row<layout.rows;++row){
        const ImVec2 origin=ImGui::GetCursorScreenPos();
        ImGui::BeginGroup();
        while(i<layout.cards.size()&&layout.cards[i].row==row){
            const auto& cell=layout.cards[i];
            ImGui::SetCursorScreenPos(ImVec2(origin.x+leftInset+cell.x,origin.y));
            render(cell,i,heights[row]);
            ++i;
        }
        // Account for any decoration/padding below the last native hit item.
        // A zero-size layout item is not a separate mouse target.
        ImGui::SetCursorScreenPos(ImVec2(origin.x,origin.y+heights[row]));
        ImGui::Dummy(ImVec2(0,0));
        ImGui::EndGroup();
    }
    ImGui::PopStyleVar();
}

inline void DrawCompleteMark(ImDrawList* draw, const ImVec2& center,
                             bool complete, float radius = 3.8f) {
    if (!complete) return;
    // A neutral checkmark, rather than a saturated green dot.
    draw->AddLine(ImVec2(center.x-radius, center.y),
                  ImVec2(center.x-radius*0.2f, center.y+radius*0.8f),
                  kCompleteMark, 1.5f);
    draw->AddLine(ImVec2(center.x-radius*0.2f, center.y+radius*0.8f),
                  ImVec2(center.x+radius, center.y-radius*0.8f),
                  kCompleteMark, 1.5f);
}
inline ImU32 ProgressColor(int done, int total) {
    if (total <= 0 || done <= 0) return kProgressTrack;
    return done >= total ? kCompleteDot : kInProgressGold;
}
// Section-level bars: show only when partly complete. Fully complete is
// already represented by the right-hand count; zero is not actionable.
inline void RenderPartialProgress(int done, int total, float height = 4.0f) {
    if (total <= 0 || done <= 0 || done >= total) return;
    const float fraction = static_cast<float>(done) / static_cast<float>(total);
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, kInProgressGold);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, kProgressTrack);
    ImGui::ProgressBar(fraction, ImVec2(-1.0f, height), "");
    ImGui::PopStyleColor(2);
}
// Shared vertical metrics prevent the small expand/collapse control from
// appearing top-aligned next to a larger heading in Vault and Clears.
inline float SectionHeadingRowHeight() {
    const float big = ImGui::GetFontSize() * kHeadingScale;
    const float frame = ImGui::GetFrameHeight();
    return (big > frame ? big : frame) + 4.0f;
}
inline bool CenteredSectionToggle(bool expanded, const char* title) {
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const bool clicked = UI::DisclosureToggle("##section_toggle",expanded,title,SectionHeadingRowHeight());
    ImGui::SameLine(0.0f, 5.0f*ImGui::GetFontSize()/13.0f);
    const ImVec2 labelPos = ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos(ImVec2(labelPos.x, start.y));
    return clicked;
}
// Preserve the native context/drag target over the heading, not the toggle.
struct HeadingTarget {ImVec2 min,max,after;};
inline HeadingTarget BeginHeadingTarget(const char* id){
    HeadingTarget target{ImGui::GetItemRectMin(),ImGui::GetItemRectMax(),ImGui::GetCursorScreenPos()};
    ImGui::SetCursorScreenPos(target.min);
    ImGui::InvisibleButton(id,ImVec2(target.max.x-target.min.x,target.max.y-target.min.y));
    return target;
}
inline void EndHeadingTarget(const HeadingTarget& target){ImGui::SetCursorScreenPos(target.after);}
// Unified section title: large neutral title, small reset text, counts
// right-aligned. Keeps all parts on one line when space allows, otherwise
// places the right-hand summary on a second line rather than clipping.
inline void SectionHeading(const char* title, const char* reset,
                           const char* summary = nullptr,
                           ImU32 summaryColor = kMetaText,
                           ImTextureID leadingIcon = nullptr,
                           float leadingIconSize = 0.0f) {
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float available = ImGui::GetContentRegionAvail().x;
    const ImFont* font = ImGui::GetFont();
    const float small = ImGui::GetFontSize();
    const float big = small * kHeadingScale;
    const ImVec2 titleSize = font->CalcTextSizeA(big, 1.0e8f, 0.0f, title);
    const float resetWidth = (reset && *reset) ? ImGui::CalcTextSize(reset).x : 0.0f;
    const float summaryWidth = (summary && *summary) ? ImGui::CalcTextSize(summary).x : 0.0f;
    const float rowHeight = SectionHeadingRowHeight();
    const float iconWidth = leadingIconSize > 0.0f ? leadingIconSize + 5.0f : 0.0f;
    const bool wrapSummary = summaryWidth > 0 &&
        iconWidth + titleSize.x + resetWidth + summaryWidth + 35.0f > available;
    const float totalHeight = rowHeight + (wrapSummary ? small+4.0f : 0.0f);
    ImGui::Dummy(ImVec2((available > 1.0f ? available : 1.0f), totalHeight));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PushClipRect(start,
        ImVec2(start.x+available, start.y+totalHeight), true);
    if (leadingIconSize > 0.0f) {
        const ImVec2 iconMin(start.x, start.y + (rowHeight-leadingIconSize)*0.5f);
        if (leadingIcon) {
            dl->AddImage(leadingIcon, iconMin,
                ImVec2(iconMin.x + leadingIconSize, iconMin.y + leadingIconSize));
        } else if (title && *title) {
            dl->AddText(ImVec2(iconMin.x+3.0f,iconMin.y),
                kAvailableText, title, title+1);
        }
    }
    dl->AddText(font, big, ImVec2(start.x+iconWidth, start.y+(rowHeight-big)*0.5f),
        kAvailableText, title);
    if (reset && *reset) {
        const float resetX = start.x+iconWidth+titleSize.x+9.0f;
        const float resetLimit = wrapSummary ? start.x+available : start.x+available-summaryWidth-10.0f;
        if (resetX+resetWidth <= resetLimit)
            dl->AddText(ImVec2(resetX, start.y+(rowHeight-small)*0.5f),
                kMetaText, reset);
    }
    if (summary && *summary) {
        const float rightX = start.x+(available > summaryWidth+2.0f ? available-summaryWidth-2.0f : 0.0f);
        const float y = start.y + (wrapSummary ? rowHeight : (rowHeight-small)*0.5f);
        dl->AddText(ImVec2(rightX,y), summaryColor, summary);
    }
    dl->PopClipRect();
}
inline ImVec4 TextColor(bool complete) {
    return ImGui::ColorConvertU32ToFloat4(Text(complete));
}
} // namespace AlterEgo::CompletionTheme
