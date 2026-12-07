#pragma once
#include "StatisticsDashboard.h"
#include "CompletionTheme.h"
#include <cmath>
#include <cstring>

namespace AlterEgo::StatisticsDashboard::View {
struct Drop {uint32_t moved,target;bool after;};
inline float Gap(){
    const auto& s=ImGui::GetStyle();
    return std::ceil(2*s.CellPadding.x+std::max(s.ItemSpacing.x,std::max(1.f,s.FramePadding.x)));
}
inline float TitleWidth(uint32_t id){
    return ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize()*CompletionTheme::kHeadingScale,
        1.e8f,0.f,Title(id)).x;
}
inline float HeaderWidth(uint32_t id){
    return TitleWidth(id)+21.f*ImGui::GetFontSize()/13.f+2.f;
}
// Same native heading target and independent chevron used by the Library.
// The target is release-only for reordering; never toggle disclosure on drag.
inline CompletionTheme::HeadingTarget Header(uint32_t id,const Preferences& frame,Preferences& next,
        std::optional<Drop>& drop,bool sideBySide){
    const char* title=Title(id);
    if(CompletionTheme::CenteredSectionToggle(frame.Expanded(id),title))
        next.SetExpanded(id,!frame.Expanded(id));
    if(ImGui::GetContentRegionAvail().x>=TitleWidth(id))
        CompletionTheme::SectionHeading(title,nullptr);
    else ImGui::TextWrapped("%s",title);
    const auto heading=CompletionTheme::BeginHeadingTarget("##stat_card_heading");
    if(ImGui::IsItemHovered())ImGui::SetTooltip("%s — drag to reorder; right-click for actions",title);
    if(ImGui::BeginPopupContextItem("##stat_card_actions")){
        if(ImGui::MenuItem("Hide Card"))next.SetVisible(id,false);
        if(ImGui::MenuItem(frame.Expanded(id)?"Collapse Card":"Expand Card"))
            next.SetExpanded(id,!frame.Expanded(id));
        ImGui::Separator();
        const auto earlier=frame.Neighbor(id,false),later=frame.Neighbor(id,true);
        if(ImGui::MenuItem("Move Earlier",nullptr,false,bool(earlier))&&earlier)next.Move(id,*earlier,false);
        if(ImGui::MenuItem("Move Later",nullptr,false,bool(later))&&later)next.Move(id,*later,true);
        ImGui::Separator();
        if(ImGui::MenuItem("Automatic",nullptr,!frame.Full(id)))next.SetFull(id,false);
        if(ImGui::MenuItem("Full Width",nullptr,frame.Full(id)))next.SetFull(id,true);
        ImGui::EndPopup();
    }
    if(ImGui::BeginDragDropSource(ImGuiDragDropFlags_None)){
        ImGui::SetDragDropPayload("AE_STAT_CARD",&id,sizeof(id));
        ImGui::TextUnformatted(title);ImGui::EndDragDropSource();
    }
    if(ImGui::BeginDragDropTarget()){
        const auto* payload=ImGui::AcceptDragDropPayload("AE_STAT_CARD",
            ImGuiDragDropFlags_AcceptBeforeDelivery|ImGuiDragDropFlags_AcceptNoDrawDefaultRect);
        if(payload&&payload->Data&&payload->DataSize==static_cast<int>(sizeof(uint32_t))){
            uint32_t moved=0;std::memcpy(&moved,payload->Data,sizeof(moved));
            if(moved!=id&&frame.Visible(moved)){
                const auto mouse=ImGui::GetMousePos();
                const bool after=sideBySide?mouse.x>=(heading.min.x+heading.max.x)*.5f:
                    mouse.y>=(heading.min.y+heading.max.y)*.5f;
                const ImU32 color=ImGui::GetColorU32(ImGuiCol_DragDropTarget);
                auto* draw=ImGui::GetWindowDrawList();
                if(sideBySide){
                    const float x=after?heading.max.x-1.f:heading.min.x+1.f;
                    draw->AddLine(ImVec2(x,heading.min.y),ImVec2(x,heading.max.y),color,2.f);
                }else{
                    const float y=after?heading.max.y-1.f:heading.min.y+1.f;
                    draw->AddLine(ImVec2(heading.min.x,y),ImVec2(heading.max.x,y),color,2.f);
                }
                if(payload->IsDelivery())drop=Drop{moved,id,after};
            }
        }
        ImGui::EndDragDropTarget();
    }
    CompletionTheme::EndHeadingTarget(heading);
    return heading;
}
inline void LayoutMenu(const Preferences& frame,Preferences& next){
    if(UI::Button("Layout",ImVec2(0,0),UI::ButtonRole::Compact))ImGui::OpenPopup("##statistics_layout");
    if(ImGui::IsItemHovered())ImGui::SetTooltip("Customize Statistics cards");
    if(ImGui::BeginPopup("##statistics_layout")){
        UI::MenuSectionHeading("Visible Cards");
        for(auto id:frame.order){
            ImGui::PushID(static_cast<int>(id));
            if(ImGui::MenuItem(Title(id),nullptr,frame.Visible(id)))next.SetVisible(id,!frame.Visible(id));
            ImGui::PopID();
        }
        ImGui::Separator();
        UI::ExpansionActions(true,true,[&](bool open){next.ExpandAll(open);});
        ImGui::Separator();
        if(ImGui::MenuItem("Restore Default Layout"))next=Preferences{};
        ImGui::EndPopup();
    }
}
// CompletionTheme::RenderPackedRows requires known row heights. Statistics
// includes interactive, variable-height native tables; use a native outer table
// for each packed row and let its cells determine the row height. Stable card
// IDs deliberately override the outer row/table ID, not the host window ID.
template<class Render>
inline void RenderRows(const SectionLayout::Layout& layout,Render render){
    ImGui::PushID("statistics_cards");
    std::array<ImGuiID,12> ids{};
    for(auto id:DefaultOrder){ImGui::PushID(static_cast<int>(id));ids[id]=ImGui::GetID("card");ImGui::PopID();}
    const auto& style=ImGui::GetStyle();
    const float pad=style.CellPadding.x,py=style.CellPadding.y;
    size_t first=0;
    while(first<layout.cards.size()){
        size_t last=first+1;while(last<layout.cards.size()&&layout.cards[last].row==layout.cards[first].row)++last;
        const auto& final=layout.cards[last-1];
        const float rowWidth=final.x+final.width;
        const int count=static_cast<int>(last-first);
        ImGui::PushID(layout.cards[first].row);
        const auto flags=ImGuiTableFlags_SizingFixedFit|ImGuiTableFlags_NoSavedSettings|ImGuiTableFlags_PadOuterX;
        if(ImGui::BeginTable("##stat_card_row",2*count-1,flags,ImVec2(rowWidth,0))){
            for(size_t i=first;i<last;++i){
                const auto& cell=layout.cards[i];
                if(i!=first){
                    const auto& prev=layout.cards[i-1];
                    ImGui::TableSetupColumn("##gap",ImGuiTableColumnFlags_WidthFixed,
                        std::max(1.f,cell.x-prev.x-prev.width-2*pad));
                }
                ImGui::TableSetupColumn("##card",ImGuiTableColumnFlags_WidthFixed,std::max(1.f,cell.width-2*pad));
            }
            ImGui::TableNextRow();
            for(size_t i=first;i<last;++i){
                const auto& cell=layout.cards[i];
                if(!ImGui::TableSetColumnIndex(static_cast<int>(2*(i-first))))continue;
                ImGui::PushOverrideID(ids[cell.index]);
                const auto origin=ImGui::GetCursorScreenPos();
                const float contentWidth=ImGui::GetContentRegionAvail().x;
                ImGui::BeginGroup();
                render(static_cast<uint32_t>(cell.index),count>1);
                ImGui::EndGroup();
                const auto end=ImGui::GetItemRectMax();
                ImGui::GetWindowDrawList()->AddRect(ImVec2(origin.x-pad+.5f,origin.y-py+.5f),
                    ImVec2(origin.x+contentWidth+pad-.5f,end.y+py-.5f),
                    ImGui::GetColorU32(ImGuiCol_Border),style.FrameRounding);
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        ImGui::PopID();first=last;
    }
    ImGui::PopID();
}
}
