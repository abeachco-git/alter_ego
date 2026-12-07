#pragma once
#include "StatisticsDashboard.h"
#include "CompletionTheme.h"
#include <cmath>
#include <cstring>

namespace AlterEgo::StatisticsDashboard::View {
struct Drop {uint32_t moved,target;bool after;};
inline float Gap(){
    return std::ceil(std::max(4.f,ImGui::GetStyle().ItemSpacing.x));
}
inline float TitleWidth(uint32_t id){return ImGui::CalcTextSize(Title(id)).x;}
inline float HeaderWidth(uint32_t id){
    return TitleWidth(id)+39.f*ImGui::GetFontSize()/13.f+2.f;
}
inline CompletionTheme::HeadingTarget Header(uint32_t id,const Preferences& frame,Preferences& next){
    const char* title=Title(id);
    const float font=ImGui::GetFontSize(),scale=font/13.f;
    const float height=std::max(ImGui::GetFrameHeight(),ImGui::GetTextLineHeight()+2.f*scale);
    if(UI::DisclosureToggle("##section_toggle",frame.Expanded(id),title,height))
        next.SetExpanded(id,!frame.Expanded(id));
    ImGui::SameLine(0.f,3.f*scale);
    const auto start=ImGui::GetCursorScreenPos();
    const float width=std::max(1.f,ImGui::GetContentRegionAvail().x);
    // One native item, no overlapping Dummy or cursor rewind. The visible grip
    // and title share the actual source ID; the disclosure has its own ID.
    ImGui::InvisibleButton("##stat_card_heading",ImVec2(width,height));
    const CompletionTheme::HeadingTarget heading{ImGui::GetItemRectMin(),ImGui::GetItemRectMax(),ImGui::GetCursorScreenPos()};
    const bool hovered=ImGui::IsItemHovered(),active=ImGui::IsItemActive();
    auto* draw=ImGui::GetWindowDrawList();
    const auto grip=ImGui::GetColorU32(hovered||active?ImGuiCol_Text:ImGuiCol_TextDisabled);
    draw->PushClipRect(heading.min,heading.max,true);
    for(int y=-1;y<=1;++y)for(int x=0;x<2;++x)
        draw->AddCircleFilled(ImVec2(start.x+(3.f+4.f*x)*scale,start.y+height*.5f+y*4.f*scale),std::max(1.f,scale),grip,6);
    draw->AddText(ImVec2(start.x+13.f*scale,start.y+(height-font)*.5f),ImGui::GetColorU32(ImGuiCol_Text),title);
    draw->PopClipRect();
    if(hovered&&!active)ImGui::SetTooltip("%s - drag to reorder; right-click for actions",title);
    // The source must run while the actual header is still the last item.
    if(ImGui::BeginDragDropSource(ImGuiDragDropFlags_None)){
        ImGui::SetDragDropPayload("AE_STAT_CARD",&id,sizeof(id));
        ImGui::TextUnformatted(title);ImGui::EndDragDropSource();
    }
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
    return heading;
}
// A card-sized native drop target is submitted outside its nested table.
// Only this payload can activate it. Body controls remain ordinary native
// items; hovering or clicking them without a card drag never changes layout.
inline void Target(uint32_t id,const Preferences& frame,const ImRect& rect,std::optional<Drop>& drop){
    const auto* current=ImGui::GetDragDropPayload();
    if(!current||!current->IsDataType("AE_STAT_CARD")||!current->Data||
        current->DataSize!=static_cast<int>(sizeof(uint32_t)))return;
    uint32_t moved=0;std::memcpy(&moved,current->Data,sizeof(moved));
    if(moved==id||!frame.Visible(moved))return;
    if(!ImGui::BeginDragDropTargetCustom(rect,ImGui::GetID("##stat_card_target")))return;
    const auto* payload=ImGui::AcceptDragDropPayload("AE_STAT_CARD",
        ImGuiDragDropFlags_AcceptBeforeDelivery|ImGuiDragDropFlags_AcceptNoDrawDefaultRect);
    if(payload){
        const auto mouse=ImGui::GetMousePos();
        const float fx=(mouse.x-rect.Min.x)/std::max(1.f,rect.GetWidth());
        const float fy=(mouse.y-rect.Min.y)/std::max(1.f,rect.GetHeight());
        const bool side=fx<.22f||fx>.78f;
        const bool after=side?fx>=.5f:fy>=.5f;
        const ImU32 color=ImGui::GetColorU32(ImGuiCol_DragDropTarget);
        auto* draw=ImGui::GetWindowDrawList();
        if(side){
            const float x=after?rect.Max.x-1.f:rect.Min.x+1.f;
            draw->AddLine(ImVec2(x,rect.Min.y),ImVec2(x,rect.Max.y),color,2.f);
        }else{
            const float y=after?rect.Max.y-1.f:rect.Min.y+1.f;
            draw->AddLine(ImVec2(rect.Min.x,y),ImVec2(rect.Max.x,y),color,2.f);
        }
        if(payload->IsDelivery())drop=Drop{moved,id,after};
    }
    ImGui::EndDragDropTarget();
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

// Each card owns a single native sizing cell, not a shared row. Its nested
// tables determine its actual height. The outer group owns the entire scroll
// extent; the position is reset once at the end, outside any native table.
template<class Render>
inline void RenderMasonry(const Preferences& frame,const Widths& minimums,std::optional<Drop>& drop,Render render){
    ImGui::PushID("statistics_cards");
    const auto origin=ImGui::GetCursorScreenPos();
    const float width=std::max(1.f,std::floor(ImGui::GetContentRegionAvail().x));
    const auto& style=ImGui::GetStyle();
    const float pad=style.CellPadding.x;
    Masonry layout(width,Gap());
    ImGui::BeginGroup();
    for(auto id:frame.order){
        if(!frame.Visible(id))continue;
        const auto p=layout.Next(id,minimums[id],frame.Full(id));
        const ImVec2 start(origin.x+p.x,origin.y+p.y);
        ImGui::SetCursorScreenPos(start);
        ImGui::PushID(static_cast<int>(id));
        ImGui::BeginGroup();
        const auto flags=ImGuiTableFlags_SizingFixedFit|ImGuiTableFlags_NoSavedSettings|ImGuiTableFlags_PadOuterX;
        if(ImGui::BeginTable("##stat_card",1,flags,ImVec2(p.width,0))){
            ImGui::TableSetupColumn("##content",ImGuiTableColumnFlags_WidthFixed,std::max(1.f,p.width-2*pad));
            ImGui::TableNextRow();
            if(ImGui::TableSetColumnIndex(0))render(id);
            ImGui::EndTable();
        }
        ImGui::EndGroup();
        const auto end=ImGui::GetItemRectMax();
        const float height=std::max(1.f,end.y-start.y);
        layout.Commit(p,height);
        const ImRect bounds(start,ImVec2(start.x+p.width,start.y+height));
        auto* draw=ImGui::GetWindowDrawList();
        draw->AddRect(ImVec2(bounds.Min.x+.5f,bounds.Min.y+.5f),ImVec2(bounds.Max.x-.5f,bounds.Max.y-.5f),
            ImGui::GetColorU32(ImGuiCol_Border,.65f),style.FrameRounding);
        Target(id,frame,bounds,drop);
        ImGui::PopID();
    }
    ImGui::SetCursorScreenPos(ImVec2(origin.x,origin.y+layout.Bottom()));
    ImGui::Dummy(ImVec2(0,0));
    ImGui::EndGroup();
    ImGui::PopID();
}
}
