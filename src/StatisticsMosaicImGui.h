#pragma once
#include "StatisticsMosaic.h"
#include "DashboardGridImGui.h"

namespace AlterEgo::StatisticsDashboard::View {
inline float MosaicHeaderWidth(uint32_t id){
    // Permanent two grip slots plus the shared disclosure and title.
    return ImGui::CalcTextSize(Title(id)).x+4.5f*ImGui::GetFontSize()+6.f;
}
inline void MosaicHeader(uint32_t id,float height,const Preferences& frame,Preferences& next){
    const char* title=Title(id);
    if(UI::DisclosureToggle("##section_toggle",frame.Expanded(id),title,height))
        next.SetExpanded(id,!frame.Expanded(id));
    ImGui::SameLine(0.f,3.f*ImGui::GetFontSize()/13.f);
    const auto padding=ImGui::GetStyle().FramePadding;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,ImVec2(padding.x,std::min(padding.y,std::max(0.f,(height-ImGui::GetTextLineHeight())*.5f))));
    ImGui::AlignTextToFramePadding();ImGui::TextUnformatted(title);
    ImGui::PopStyleVar();
    if(ImGui::IsItemHovered())ImGui::SetTooltip("%s - right-click for actions",title);
    if(ImGui::BeginPopupContextItem("##stat_card_actions")){
        if(ImGui::MenuItem("Hide Card"))next.SetVisible(id,false);
        if(ImGui::MenuItem(frame.Expanded(id)?"Collapse Card":"Expand Card"))
            next.SetExpanded(id,!frame.Expanded(id));
        ImGui::Separator();
        if(ImGui::MenuItem("Automatic",nullptr,!frame.Full(id)))next.SetFull(id,false);
        if(ImGui::MenuItem("Full Width",nullptr,frame.Full(id)))next.SetFull(id,true);
        ImGui::EndPopup();
    }
}
inline bool LayoutMenu(const Preferences& frame,Preferences& next){
    bool restored=false;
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
        if(ImGui::MenuItem("Restore Default Layout")){
            next=Preferences{};next.tableColumns=frame.tableColumns;
            next.tableColumnsOpaque=frame.tableColumnsOpaque;restored=true;
        }
        ImGui::EndPopup();
    }
    return restored;
}

} // namespace AlterEgo::StatisticsDashboard::View
