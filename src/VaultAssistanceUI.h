#pragma once
#include "VaultAssistance.h"
#include "UIControls.h"
#include "VaultReminderUI.h"

namespace AlterEgo::VaultAssistUI {
// All three periods share a native scroll child. Scope every objective
// control by its period and full source identity, never its array position.
class ObjectiveScope {
public:
    ObjectiveScope(int period,uint32_t id){
        ImGui::PushID("VaultObjective");
        ImGui::PushID(period);
        ImGui::PushID(std::to_string(id).c_str());
    }
    ~ObjectiveScope(){ImGui::PopID();ImGui::PopID();ImGui::PopID();}
    ObjectiveScope(const ObjectiveScope&)=delete;
    ObjectiveScope& operator=(const ObjectiveScope&)=delete;
};
inline constexpr char PopupId[]="##vault_assist_options";
inline constexpr char LocationContextId[]="##vault_location_actions";
// Explicit identity is required for groups (their last item ID can be zero or
// the active child). A changed destination must not retarget an open menu.
template<class Copy,class Whisper>
inline void LocationContext(const char* surface,const VaultAssist::Destination& d,int64_t utc,const Copy& copy,const Whisper& whisper){
    const auto occurrence=VaultAssist::QualifiedReminderStart(d,utc);
    if(d.link.empty()&&!occurrence)return;
    ImGui::PushID(surface);
    ImGui::PushID(d.label.c_str());
    ImGui::PushID(d.link.c_str());
    // An open menu cannot silently acquire the next recurring occurrence.
    ImGui::PushID(static_cast<int>(occurrence/60));
    if(ImGui::BeginPopupContextItem(LocationContextId)){
        if(!d.link.empty()&&UI::MenuAction("Copy Chat Link",UI::MenuIcon::Link))copy(d.link);
        if(!d.link.empty())whisper(d.link);
        VaultReminderUI::Menu(d,utc);
        ImGui::EndPopup();
    }
    ImGui::PopID();
    ImGui::PopID();
    ImGui::PopID();
    ImGui::PopID();
}
inline float ActionWidth(){return 23.f*ImGui::GetFontSize()/13.f;}
inline void EvidenceAges(const VaultAssist::Destination& d,int64_t utc){
    auto days=[utc](int64_t stamp){return static_cast<long long>(std::max<int64_t>(0,utc-stamp)/86400);};
    if(d.scheduleVerified)ImGui::TextDisabled("Schedule verified: %lldd ago",days(d.scheduleVerified));
    if(d.destinationVerified&&d.destinationVerified!=d.scheduleVerified)
        ImGui::TextDisabled("Destination verified separately: %lldd ago",days(d.destinationVerified));
    if(d.geographyVerifiedUs)ImGui::TextDisabled("Geography evidence: %lldd ago",days(d.geographyVerifiedUs/1000000));
}

// Native transient popup with injected explicit-copy action. The caller sorts
// once before rendering the objective and its helper. No retrieval or host
// calls belong to this renderer.
template<class Copy,class Whisper>
inline void Render(const VaultAssist::Options& options,float width,int64_t utc,const Copy& copy,const Whisper& whisper){
    using namespace VaultAssist;
    if(options.empty()||width<=0.f)return;
    const auto& first=options.front();
    const int next=NextSeconds(first,utc);
    const ImU32 color=next>=0&&next<=300?IM_COL32(125,210,150,255):
        next>=0&&next<=1800?IM_COL32(224,190,119,255):IM_COL32(157,175,194,255);
    const std::string hint=next>=0?first.label+" - "+Countdown(next):first.label;
    const float scale=ImGui::GetFontSize()/13.f;
    const float lineH=ImGui::GetTextLineHeight()+8.f*scale;
    const auto p=ImGui::GetCursorScreenPos();
    auto* dl=ImGui::GetWindowDrawList();
    dl->AddRectFilled(p,ImVec2(p.x+width,p.y+lineH),IM_COL32(35,38,44,175),2.f);
    const float actionW=std::min(ActionWidth(),width*.5f);
    const bool hasLink=!first.link.empty()&&width>=90.f*scale;
    const float hintW=std::max(1.f,width-actionW*(hasLink?2:1));
    ImGui::SetCursorScreenPos(p);
    ImGui::BeginGroup();
    const bool open=ImGui::InvisibleButton("##assist_hint",ImVec2(hintW,lineH));
    const bool hovered=ImGui::IsItemHovered();
    const bool marked=VaultReminderUI::Marked(first,utc);
    const float bellW=marked?15.f*scale:0.f;
    UI::DrawEllipsizedText(dl,ImVec2(p.x+8.f*scale,p.y+4.f*scale),
        ImVec2(p.x+std::max(1.f,hintW-bellW-2.f*scale),p.y+lineH),color,hint);
    if(marked&&hintW>=bellW+10.f*scale)VaultReminderUI::Bell(dl,ImVec2(p.x+hintW-bellW,p.y+(lineH-bellW)*.5f),bellW*.8f);
    if(hovered){
        ImGui::BeginTooltip();
        UI::TooltipLine(first.label.c_str(),ImGui::GetStyleColorVec4(ImGuiCol_Text),340.f);
        if(!first.map.empty())ImGui::TextDisabled("%s",first.map.c_str());
        UI::TooltipLine(first.note.c_str(),ImGui::GetStyleColorVec4(ImGuiCol_Text),340.f);
        if(next>=0)UI::TooltipLine("Scheduled start; actual map progress can vary.");
        EvidenceAges(first,utc);
        ImGui::TextDisabled("Click for suggested locations.");
        ImGui::EndTooltip();
    }
    if(hasLink){
        ImGui::SetCursorScreenPos(ImVec2(p.x+width-actionW*2,p.y));
        if(ImGui::InvisibleButton("##assist_copy",ImVec2(actionW,lineH)))copy(first.link);
        const float size=ImGui::GetFontSize();
        UI::DrawMenuIcon(dl,ImVec2(p.x+width-actionW*1.5f-size*.5f,p.y+(lineH-size)*.5f),
            UI::MenuIcon::Copy,ImGui::GetColorU32(ImGuiCol_Text),size);
        if(ImGui::IsItemHovered())ImGui::SetTooltip("Copy chat link: %s",first.label.c_str());
    }
    ImGui::SetCursorScreenPos(ImVec2(p.x+width-actionW,p.y));
    const bool arrow=ImGui::InvisibleButton("##assist_more",ImVec2(actionW,lineH));
    UI::DrawDisclosureChevron(dl,ImVec2(p.x+width-actionW*.5f,p.y+lineH*.5f),true,
        ImGui::GetColorU32(ImGuiCol_Text),scale);
    if(ImGui::IsItemHovered())ImGui::SetTooltip("Suggested locations");
    ImGui::EndGroup();
    LocationContext("helper",first,utc,copy,whisper);
    if(open||arrow)ImGui::OpenPopup(PopupId);
    if(ImGui::BeginPopup(PopupId)){
        ImGui::TextColored(UI::TooltipTitle,"Suggested locations");
        ImGui::Separator();
        for(size_t i=0;i<options.size();++i){
            const auto& option=options[i];
            // Destination identity, not the live timer-sort position, scopes
            // both the direct action and the nested context menu.
            ImGui::PushID(option.label.c_str());
            ImGui::PushID(option.map.c_str());
            ImGui::PushID(option.link.c_str());
            ImGui::BeginGroup();
            const int time=NextSeconds(option,utc);
            const bool markedOption=VaultReminderUI::Marked(option,utc);
            if(!option.link.empty()){
                const std::string padded=markedOption?option.label+"     ###assist_destination_copy":std::string{};
                if(UI::MenuAction(markedOption?padded.c_str():option.label.c_str(),UI::MenuIcon::Copy))copy(option.link);
                if(markedOption)VaultReminderUI::MenuBell();
                if(ImGui::IsItemHovered())ImGui::SetTooltip("Copy chat link: %s",option.label.c_str());
            }else{
                ImGui::TextUnformatted(option.label.c_str());
                if(markedOption)VaultReminderUI::InlineBell();
            }
            if(!option.map.empty())ImGui::TextDisabled("%s",option.map.c_str());
            if(time>=0)ImGui::TextColored(UI::WarningText,"%s%s",time==0?"":"Scheduled ",Countdown(time).c_str());
            UI::TooltipLine(option.note.c_str(),ImGui::GetStyleColorVec4(ImGuiCol_Text),320.f);
            EvidenceAges(option,utc);
            ImGui::EndGroup();
            LocationContext("destination",option,utc,copy,whisper);
            if(i+1<options.size())ImGui::Separator();
            ImGui::PopID();
            ImGui::PopID();
            ImGui::PopID();
        }
        ImGui::EndPopup();
    }
    ImGui::SetCursorScreenPos(ImVec2(p.x,p.y+lineH+ImGui::GetStyle().ItemSpacing.y));
}
}
