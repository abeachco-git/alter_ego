#pragma once
#include "VaultAssistance.h"
#include "UIControls.h"
#include "VaultReminderUI.h"
#include "CompletionTheme.h"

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
inline void LocationContext(const char* surface,const VaultAssist::Destination& d,int64_t utc,const Copy& copy,const Whisper& whisper,const EventReminder::ObjectiveBinding* binding=nullptr){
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
        VaultReminderUI::Menu(d,utc,binding);
        ImGui::EndPopup();
    }
    ImGui::PopID();
    ImGui::PopID();
    ImGui::PopID();
    ImGui::PopID();
}
inline float ActionWidth(){return 23.f*ImGui::GetFontSize()/13.f;}
// Fixed-size native action, shared by the collapsed and expanded location rows.
template<class Action>
inline void LinkAction(const char* id,UI::MenuIcon icon,ImVec2 size,const char* hint,const Action& action){
    const auto p=ImGui::GetCursorScreenPos();
    const bool pressed=ImGui::InvisibleButton(id,size);
    const float glyph=std::min(ImGui::GetFontSize(),std::min(size.x,size.y));
    UI::DrawMenuIcon(ImGui::GetWindowDrawList(),
        ImVec2(p.x+(size.x-glyph)*.5f,p.y+(size.y-glyph)*.5f),
        icon,ImGui::GetColorU32(ImGuiCol_Text),glyph);
    if(ImGui::IsItemHovered()){
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        ImGui::SetTooltip("%s",hint);
    }
    if(pressed)action();
}
inline float CountdownWidth(const std::string& timer,float available,bool bell){
    if(timer.empty()||available<=1.f)return 0.f;
    const float font=ImGui::GetFontSize(),gap=ImGui::GetStyle().ItemInnerSpacing.x;
    const float bellW=bell?font+gap:0.f;
    return std::min(std::max(0.f,available-1.f),
        std::min(std::max(available*.55f,bellW),ImGui::CalcTextSize("in 23h 59m").x+bellW+gap));
}
inline ImU32 CountdownColor(int seconds);
inline void DrawCountdown(ImDrawList* draw,ImVec2 p,float width,float height,
    const std::string& timer,int time,bool reminder,bool marked){
    if(width<=0.f)return;
    const float font=ImGui::GetFontSize(),gap=ImGui::GetStyle().ItemInnerSpacing.x;
    const float line=ImGui::GetTextLineHeight();
    const bool showBell=reminder&&width>=font;
    const float bellW=showBell?font+gap:0.f;
    const float end=p.x+std::max(0.f,width-bellW);
    const float begin=std::max(p.x,end-ImGui::CalcTextSize(timer.c_str()).x);
    const float y=p.y+std::max(0.f,(height-line)*.5f);
    UI::DrawEllipsizedText(draw,ImVec2(begin,y),ImVec2(end,y+line),CountdownColor(time),timer);
    if(showBell)VaultReminderUI::Bell(draw,ImVec2(p.x+width-font,p.y+(height-font)*.5f),font,
        marked?ImGui::GetColorU32(UI::WarningText):ImGui::GetColorU32(ImGuiCol_TextDisabled));
}
// Reuse the Clears bounty palette, with the existing application red for
// imminent events. Boundaries follow exact remaining seconds.
inline ImU32 CountdownColor(int seconds){
    if(seconds<0)return ImGui::GetColorU32(ImGuiCol_TextDisabled);
    if(seconds<=7*60)return ImGui::GetColorU32(UI::DestructiveText);
    if(seconds<=30*60)return CompletionTheme::kBountyToday;
    return CompletionTheme::kBountyFuture;
}
// Use one measured header for all destinations. Reserve the timer and bell
// independently of the copy target; the map stays muted beside the title.
inline float DestinationWidth(const VaultAssist::Options& options){
    const auto& style=ImGui::GetStyle();
    const float font=ImGui::GetFontSize(),gap=style.ItemInnerSpacing.x;
    const float tail=ImGui::CalcTextSize("in 23h 59m").x+font+3.f*gap;
    float width=220.f*font/13.f;
    for(const auto& d:options){
        const float header=ImGui::CalcTextSize(d.label.c_str()).x+
            (d.link.empty()?0.f:font+gap+ActionWidth())+
            (d.map.empty()?0.f:gap+ImGui::CalcTextSize(d.map.c_str()).x)+
            ((!d.starts.empty()||d.period>0)?tail:0.f);
        width=std::max(width,header);
        width=std::max(width,ImGui::CalcTextSize(VaultAssist::PlayerDetails(d).c_str()).x);
    }
    return std::min(width,UI::TooltipWrapWidth(440.f));
}

template<class Copy,class DirectWhisper>
inline void DestinationRow(const VaultAssist::Destination& d,float width,int64_t utc,const Copy& copy,const DirectWhisper& directWhisper,const EventReminder::ObjectiveBinding* binding=nullptr){
    const float font=ImGui::GetFontSize(),line=ImGui::GetTextLineHeight();
    const float gap=ImGui::GetStyle().ItemInnerSpacing.x;
    const int time=VaultAssist::NextSeconds(d,utc);
    const auto timer=time>=0?VaultAssist::Countdown(time):std::string{};
    const bool reminder=VaultAssist::QualifiedReminderStart(d,utc)!=0;
    const float tail=CountdownWidth(timer,width,reminder);
    const float shareW=d.link.empty()?0.f:std::min(ActionWidth(),std::max(0.f,width-tail-1.f));
    const float mainW=std::max(1.f,width-tail-shareW);
    const auto p=ImGui::GetCursorScreenPos();
    auto* draw=ImGui::GetWindowDrawList();
    bool clicked=false;
    if(!d.link.empty()){
        // Selectable extends by half item spacing; suppress horizontal
        // extension so the neighboring timer has an independent hit target.
        const auto spacing=ImGui::GetStyle().ItemSpacing;
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,ImVec2(0.f,spacing.y));
        clicked=ImGui::Selectable("##assist_destination_copy",false,0,ImVec2(mainW,line));
        ImGui::PopStyleVar();
    }else ImGui::Dummy(ImVec2(mainW,line));
    const bool hovered=ImGui::IsItemHovered();
    if(clicked)copy(d.link);
    if(shareW>0.f){
        ImGui::SameLine(0.f,0.f);
        LinkAction("##assist_destination_whisper",UI::MenuIcon::Share,ImVec2(shareW,line),
            "Whisper Self",[&]{directWhisper(d.link);});
    }
    if(tail>0.f){
        ImGui::SameLine(0.f,0.f);
        VaultReminderUI::CountdownAction(d,utc,ImVec2(tail,line),binding);
    }
    const auto text=ImGui::GetColorU32(ImGuiCol_Text);
    const auto muted=ImGui::GetColorU32(ImGuiCol_TextDisabled);
    float x=p.x;
    if(!d.link.empty()){
        UI::DrawMenuIcon(draw,p,UI::MenuIcon::Copy,text,font);
        x+=font+gap;
    }
    const float right=p.x+mainW;
    const float titleWidth=ImGui::CalcTextSize(d.label.c_str()).x;
    const float mapWidth=ImGui::CalcTextSize(d.map.c_str()).x;
    const float usable=std::max(0.f,right-x);
    const float mapReserve=d.map.empty()?0.f:std::min(mapWidth,usable*.35f)+gap;
    const float titleRight=std::min(right,x+std::min(titleWidth,std::max(0.f,usable-mapReserve)));
    const bool titleClipped=UI::DrawEllipsizedText(draw,ImVec2(x,p.y),ImVec2(titleRight,p.y+line),text,d.label);
    const bool mapClipped=!d.map.empty()&&UI::DrawEllipsizedText(draw,ImVec2(titleRight+gap,p.y),ImVec2(right,p.y+line),muted,d.map);
    if(tail>0.f)DrawCountdown(draw,ImVec2(right+shareW,p.y),tail,line,timer,time,reminder,VaultReminderUI::Marked(d,utc,binding));
    if(hovered&&(!d.link.empty()||titleClipped||mapClipped)){
        ImGui::BeginTooltip();
        if(titleClipped||mapClipped){
            UI::TooltipLine(d.label.c_str(),ImGui::GetStyleColorVec4(ImGuiCol_Text));
            if(!d.map.empty())ImGui::TextDisabled("%s",d.map.c_str());
        }
        if(!d.link.empty())UI::TooltipLine(VaultAssist::CopyHint(d).c_str());
        ImGui::EndTooltip();
    }
    const auto details=VaultAssist::PlayerDetails(d);
    if(!details.empty()){
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+width);
        ImGui::TextDisabled("%s",details.c_str());
        ImGui::PopTextWrapPos();
    }
}

// Native transient popup with injected explicit-copy action. The caller sorts
// once before rendering the objective and its helper. No retrieval or host
// calls belong to this renderer.
template<class Copy,class Whisper,class DirectWhisper>
inline void Render(const VaultAssist::Options& options,float width,int64_t utc,const Copy& copy,const Whisper& whisper,const DirectWhisper& directWhisper,const EventReminder::ObjectiveBinding* binding=nullptr){
    using namespace VaultAssist;
    if(options.empty()||width<=0.f)return;
    const auto& first=options.front();
    const int next=NextSeconds(first,utc);
    const std::string timer=next>=0?Countdown(next):std::string{};
    const float scale=ImGui::GetFontSize()/13.f;
    const float lineH=ImGui::GetTextLineHeight()+8.f*scale;
    const auto p=ImGui::GetCursorScreenPos();
    auto* dl=ImGui::GetWindowDrawList();
    dl->AddRectFilled(p,ImVec2(p.x+width,p.y+lineH),IM_COL32(35,38,44,175),2.f);
    const bool hasLocations=HasSuggestedLocations(options);
    const bool hasLink=!first.link.empty()&&width>=90.f*scale;
    const int actionCount=(hasLocations?1:0)+(hasLink?2:0);
    const float actionW=std::min(ActionWidth(),width/static_cast<float>(std::max(2,actionCount+1)));
    const float hintW=std::max(1.f,width-actionW*actionCount);
    ImGui::SetCursorScreenPos(p);
    ImGui::BeginGroup();
    const bool reminder=QualifiedReminderStart(first,utc)!=0;
    const float timerW=CountdownWidth(timer,hintW,reminder);
    const float titleW=std::max(1.f,hintW-timerW);
    bool open=false;
    if(hasLocations)open=ImGui::InvisibleButton("##assist_hint",ImVec2(titleW,lineH));
    else ImGui::Dummy(ImVec2(titleW,lineH));
    const bool hovered=ImGui::IsItemHovered();
    UI::DrawBoundedRowLabel(dl,ImVec2(p.x+8.f*scale,p.y),
        ImVec2(p.x+std::max(1.f,titleW-2.f*scale),p.y+lineH),
        ImGui::GetColorU32(ImGuiCol_Text),first.label);
    if(hovered){
        if(hasLocations)ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        ImGui::BeginTooltip();
        UI::TooltipLine(first.label.c_str(),ImGui::GetStyleColorVec4(ImGuiCol_Text),340.f);
        if(!first.map.empty())ImGui::TextDisabled("%s",first.map.c_str());
        UI::TooltipLine(PlayerDetails(first).c_str(),ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),340.f);
        if(next>=0)UI::TooltipLine("Scheduled start; actual map progress can vary.");
        ImGui::EndTooltip();
    }
    if(timerW>0.f){
        ImGui::SetCursorScreenPos(ImVec2(p.x+titleW,p.y));
        VaultReminderUI::CountdownAction(first,utc,ImVec2(timerW,lineH),binding);
        DrawCountdown(dl,ImVec2(p.x+titleW,p.y),timerW,lineH,timer,next,reminder,VaultReminderUI::Marked(first,utc,binding));
    }
    if(hasLink){
        ImGui::SetCursorScreenPos(ImVec2(p.x+hintW,p.y));
        LinkAction("##assist_copy",UI::MenuIcon::Copy,ImVec2(actionW,lineH),CopyHint(first).c_str(),[&]{copy(first.link);});
        ImGui::SetCursorScreenPos(ImVec2(p.x+hintW+actionW,p.y));
        LinkAction("##assist_whisper",UI::MenuIcon::Share,ImVec2(actionW,lineH),"Whisper Self",[&]{directWhisper(first.link);});
    }
    bool arrow=false;
    if(hasLocations){
        ImGui::SetCursorScreenPos(ImVec2(p.x+width-actionW,p.y));
        arrow=ImGui::InvisibleButton("##assist_more",ImVec2(actionW,lineH));
        UI::DrawDisclosureChevron(dl,ImVec2(p.x+width-actionW*.5f,p.y+lineH*.5f),true,
            ImGui::GetColorU32(ImGuiCol_Text),scale);
        if(ImGui::IsItemHovered())ImGui::SetTooltip("Suggested locations");
    }
    ImGui::EndGroup();
    LocationContext("helper",first,utc,copy,whisper,binding);
    if(hasLocations&&(open||arrow))ImGui::OpenPopup(PopupId);
    if(ImGui::BeginPopup(PopupId)){
        if(!hasLocations){ImGui::CloseCurrentPopup();ImGui::EndPopup();
            ImGui::SetCursorScreenPos(ImVec2(p.x,p.y+lineH+ImGui::GetStyle().ItemSpacing.y));return;}
        ImGui::TextColored(UI::TooltipTitle,"Suggested locations");
        ImGui::Separator();
        const float rowWidth=DestinationWidth(options);
        for(size_t i=0;i<options.size();++i){
            const auto& option=options[i];
            // Destination identity, not the live timer-sort position, scopes
            // both the direct action and the nested context menu.
            ImGui::PushID(option.label.c_str());
            ImGui::PushID(option.map.c_str());
            ImGui::PushID(option.link.c_str());
            ImGui::BeginGroup();
            DestinationRow(option,rowWidth,utc,copy,directWhisper,binding);
            ImGui::EndGroup();
            LocationContext("destination",option,utc,copy,whisper,binding);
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
