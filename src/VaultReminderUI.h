#pragma once
#include "VaultAssistance.h"
#include "EventReminderPersistence.h"
#include "UIControls.h"
#include "WindowAttentionCore.h"
#include <atomic>
#include <chrono>
#include <ctime>

namespace AlterEgo::VaultReminderUI {
inline EventReminder::State& Reminders(){static EventReminder::State state;return state;}
inline VaultAutoAlarm::Policy& AutoAlarm(){static VaultAutoAlarm::Policy state;return state;}
inline bool& AutoEnabled(){return AutoAlarm().enabled;}
inline bool SetManual(const VaultAssist::Destination& d,int64_t start,int64_t now,bool armed,
        const EventReminder::ObjectiveBinding* binding=nullptr){
    if(!VaultAssist::SetReminder(Reminders(),d,start,now,armed,binding))return false;
    if(binding)AutoAlarm().SetSuppressed({binding->account,d.label,binding->objective,binding->period,binding->end},!armed);
    else AutoAlarm().SetSuppressed(d.label,!armed);
    return true;
}
inline void Disarm(const EventReminder::Record& record){
    const auto event=record.event;
    AutoAlarm().Disarm(record);
    Reminders().Cancel(event.label,event.start);
}
// Only the admission flag crosses threads; callback drain fences all ordinary state.
inline std::atomic<bool>& Closing(){static std::atomic<bool> closing{true};return closing;}
inline int64_t Utc(){return static_cast<int64_t>(std::time(nullptr));}
inline int64_t Monotonic(){
    return std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}
inline WindowAttention::Pulse& Attention(){static WindowAttention::Pulse state;return state;}
inline double AttentionSeconds(){
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
inline bool Armed(const VaultAssist::Destination& d,int64_t start,const EventReminder::ObjectiveBinding* binding){
    return binding?Reminders().HasFor(d.label,start,*binding):Reminders().Has(d.label,start);
}
inline bool CanArm(int64_t start,const EventReminder::ObjectiveBinding* binding){
    return start&&(!binding||(binding->Valid()&&start<binding->end));
}
inline bool Marked(const VaultAssist::Destination& d,int64_t utc,const EventReminder::ObjectiveBinding* binding=nullptr){
    if(Reminders().Empty())return false;
    const auto start=VaultAssist::QualifiedReminderStart(d,utc);
    return CanArm(start,binding)&&Armed(d,start,binding);
}
inline void Menu(const VaultAssist::Destination& d,int64_t utc,const EventReminder::ObjectiveBinding* binding=nullptr){
    if(Closing().load())return;
    const auto start=VaultAssist::QualifiedReminderStart(d,utc);
    if(!CanArm(start,binding))return;
    const bool armed=Armed(d,start,binding);
    if(UI::MenuAction(armed?"Cancel reminder":"Remind me (10 min before)",
        armed?UI::MenuIcon::Delete:UI::MenuIcon::Open)&&!Closing().load())
        SetManual(d,start,Utc(),!armed,binding);
}
// Draw a tiny bell without relying on an optional glyph in the host font.
inline void Bell(ImDrawList* dl,ImVec2 p,float size,ImU32 c){
    const float x=p.x,y=p.y,s=size;
    dl->AddCircleFilled(ImVec2(x+s*.5f,y+s*.31f),s*.29f,c,12);
    dl->AddRectFilled(ImVec2(x+s*.21f,y+s*.31f),ImVec2(x+s*.79f,y+s*.67f),c);
    dl->AddTriangleFilled(ImVec2(x+s*.21f,y+s*.52f),ImVec2(x+s*.07f,y+s*.76f),ImVec2(x+s*.93f,y+s*.76f),c);
    dl->AddRectFilled(ImVec2(x+s*.45f,y+s*.06f),ImVec2(x+s*.55f,y+s*.16f),c);
    dl->AddCircleFilled(ImVec2(x+s*.5f,y+s*.88f),s*.09f,c,8);
}
inline void Bell(ImDrawList* dl,ImVec2 p,float size){
    Bell(dl,p,size,ImGui::GetColorU32(UI::WarningText));
}
// One native hit target for the entire countdown/bell. Scope by destination
// and occurrence, so a sorted/replaced row cannot inherit a pending click.
inline bool CountdownAction(const VaultAssist::Destination& d,int64_t utc,ImVec2 size,const EventReminder::ObjectiveBinding* binding=nullptr){
    const auto start=VaultAssist::QualifiedReminderStart(d,utc);
    if(!start||Closing().load()||size.x<=0.f||size.y<=0.f){ImGui::Dummy(size);return false;}
    if(!CanArm(start,binding)){
        ImGui::Dummy(size);if(ImGui::IsItemHovered())UI::Hint("No qualified occurrence before this objective resets.");return false;
    }
    ImGui::PushID(d.label.c_str());ImGui::PushID(d.map.c_str());
    ImGui::PushID(d.link.c_str());ImGui::PushID(std::to_string(start).c_str());
    const bool armed=Armed(d,start,binding);
    const bool clicked=ImGui::InvisibleButton("##event_reminder_toggle",size);
    if(ImGui::IsItemHovered()){
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        UI::Hint(armed?"Cancel reminder":"Remind me (10 min before)");
    }
    const bool changed=clicked&&!Closing().load()&&SetManual(d,start,Utc(),!armed,binding);
    ImGui::PopID();ImGui::PopID();ImGui::PopID();ImGui::PopID();
    return changed;
}
// Native menu rows occupy the available width; draw in reserved trailing
// space instead of adding a same-line item that grows the popup every frame.
inline void MenuBell(){
    const auto lo=ImGui::GetItemRectMin(),hi=ImGui::GetItemRectMax();
    const float s=ImGui::GetTextLineHeight()*.8f;
    if(hi.x-lo.x>s)Bell(ImGui::GetWindowDrawList(),ImVec2(hi.x-s-4.f,lo.y+(hi.y-lo.y-s)*.5f),s);
}
inline void InlineBell(){
    const float s=ImGui::GetTextLineHeight()*.8f;
    ImGui::SameLine();const auto p=ImGui::GetCursorScreenPos();
    Bell(ImGui::GetWindowDrawList(),p,s);ImGui::Dummy(ImVec2(s,s));
    if(ImGui::IsItemHovered())UI::Hint("Event reminder scheduled");
}
// Restored on the startup worker before core publication; subsequently
// owned by the render callback and finally the drained unload path.
struct PersistenceState {
    bool qualified=false,pruned=false;
    uint64_t savedRevision=0,savedAutoRevision=0;
    bool savedEnabled=false;
    int64_t retryAt=0;
};
inline PersistenceState& Persistence(){static PersistenceState p;return p;}
inline bool RestorePreferences(const nlohmann::json& doc) noexcept {
    auto& p=Persistence();p.qualified=false;
    try{
        const auto now=Utc();
        EventReminder::State restored;
        VaultAutoAlarm::Policy automatic;
        const auto found=doc.find(EventReminder::PreferenceKey);
        const auto autoFound=doc.find(EventReminder::AutoPreferenceKey);
        p.pruned=EventReminder::Decode(restored,found==doc.end()?nlohmann::json::array():*found,now,Monotonic());
        if(autoFound!=doc.end())p.pruned|=EventReminder::DecodeAuto(automatic,*autoFound,now);
        Reminders().Restore(restored.Records());AutoAlarm()=std::move(automatic);
        p.savedRevision=Reminders().MutationRevision();p.savedAutoRevision=AutoAlarm().Revision();
        p.savedEnabled=AutoEnabled();p.retryAt=0;p.qualified=true;return true;
    }catch(...){AutoEnabled()=false;return false;} // Preserve the prior durable extension on malformed input.
}
inline void RestoreUnavailable(){Persistence().qualified=false;AutoEnabled()=false;}
inline bool Dirty(){
    const auto& p=Persistence();
    return p.qualified&&(p.pruned||p.savedRevision!=Reminders().MutationRevision()||
        p.savedAutoRevision!=AutoAlarm().Revision()||p.savedEnabled!=AutoEnabled());
}
inline void WritePreferences(nlohmann::json& doc){
    if(Persistence().qualified){
        doc[EventReminder::PreferenceKey]=EventReminder::Encode(Reminders());
        doc[EventReminder::AutoPreferenceKey]=EventReminder::EncodeAuto(AutoAlarm());
    }
}
inline void ObserveSave(bool saved){
    if(saved&&Persistence().qualified){
        auto& p=Persistence();p.savedRevision=Reminders().MutationRevision();
        p.savedAutoRevision=AutoAlarm().Revision();p.savedEnabled=AutoEnabled();p.pruned=false;p.retryAt=0;
    }
}
// Only actual state changes (or pruning on restore) trigger an ordinary
// settings save. Failed writes retry at bounded intervals, not each frame.
struct SaveFrame {
    bool (*save)();
    ~SaveFrame(){
        if(!Dirty()||Monotonic()<Persistence().retryAt)return;
        try{if(save())return;}catch(...){}
        Persistence().retryAt=Monotonic()+5;
    }
};
inline void StartSession(){Reminders().StartSession();AutoAlarm()={};Persistence()={};Attention().Reset();Closing().store(false);}
inline void BeginShutdown(){Closing().store(true);}
inline void Shutdown(){BeginShutdown();Reminders().Shutdown();AutoAlarm()={};Persistence()={};Attention().Reset();}
// Nonvisual coordination stays active even while every window is hidden.
template<class Sound>
inline int64_t Poll(bool soundEnabled,const Sound& sound){
    if(Closing().load())return 0;
    auto& state=Reminders();
    if(state.Empty()){Attention().Reset();return 0;}
    const auto now=Utc(),mono=Monotonic();
    if(now<=0)return 0;
    static uint64_t publication=0,added=0;
    const auto currentAdded=state.AddedRevision();
    const auto changed=WikiEvents::ReadChanged(publication,currentAdded!=added);
    if(changed.snapshot){
        state.Reconcile([&](EventReminder::Record& r){
            return VaultAssist::RetainReminder(r,*changed.snapshot);
        });
        publication=changed.revision;added=currentAdded;
    }
    state.Tick(now,mono,[&]{
        Attention().Request();
        if(soundEnabled&&!Closing().load())(void)sound();
    });
    if(Closing().load())return 0;
    const bool visible=std::any_of(state.Records().begin(),state.Records().end(),[](const auto& r){
        return r.Visible();
    });
    if(!visible)Attention().Reset();
    return visible?now:0;
}
// A location chat link need not identify a teleport waypoint. Use the same
// host clipboard and guarded whisper callbacks as the Vault location rows.
template<class Copy,class Whisper>
inline bool LocationActions(const std::string& link,const Copy& copy,const Whisper& whisper){
    if(!WikiEvents::DecodeLocation(link))return false;
    if(UI::IconButton("##reminder_copy",UI::MenuIcon::Copy,"Copy Chat Link"))copy(link);
    ImGui::SameLine();
    if(UI::IconButton("##reminder_whisper",UI::MenuIcon::Share,"Whisper Self"))whisper(link);
    return true;
}
template<class Copy,class Whisper>
inline void RenderVisible(int64_t now,const Copy& copy,const Whisper& whisper){
    if(now<=0||Closing().load())return;
    auto& state=Reminders();
    const auto display=ImGui::GetIO().DisplaySize;
    const float width=std::min(380.f,std::max(1.f,display.x-32.f));
    ImGui::SetNextWindowPos(ImVec2(std::max(0.f,display.x-width-16.f),std::max(0.f,display.y*.15f)),ImGuiCond_Appearing);
    ImGui::SetNextWindowSizeConstraints(ImVec2(width,0),ImVec2(width,std::max(120.f,display.y*.65f)));
    constexpr ImGuiWindowFlags flags=ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoResize|
        ImGuiWindowFlags_NoNav|ImGuiWindowFlags_NoFocusOnAppearing|ImGuiWindowFlags_NoBringToFrontOnFocus|
        ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoSavedSettings;
    bool open=true;
    const auto snapshot=WikiEvents::Get();
    if(UI::BeginAttentionWindow("Event Reminders##AE_EventReminders",&open,flags,UI::BackgroundRole::Protected)){
        const auto pos=ImGui::GetWindowPos(),size=ImGui::GetWindowSize();
        const bool interacting=ImGui::IsMouseHoveringRect(pos,ImVec2(pos.x+size.x,pos.y+size.y),false)||
            (ImGui::IsWindowFocused()&&ImGui::IsMouseDown(ImGuiMouseButton_Left));
        const bool urgent=state.UrgentVisible(now);
        const bool upcoming=std::any_of(state.Records().begin(),state.Records().end(),[&](const auto& record){return record.Visible()&&record.event.start>now;});
        const double interval=urgent?EventReminder::UrgentAttentionInterval:upcoming?EventReminder::NormalAttentionInterval:std::numeric_limits<double>::infinity();
        UI::DrawWindowAttentionFrame(Attention().Update(AttentionSeconds(),open,interacting,interval),
            urgent?UI::DestructiveText:UI::WarningText,urgent);
        // Each row has independent actions. Closing the notification window
        // dismisses visible reminders, not future pending/snoozed ones.
        size_t i=0;bool first=true;
        while(i<state.Records().size()){
            const auto& r=state.Records()[i];
            if(!r.Visible()){++i;continue;}
            const auto& e=r.event;
            if(!first)ImGui::Separator();
            first=false;
            ImGui::PushID(e.label.c_str());
            ImGui::PushID(static_cast<int>(e.start%2147483647));
            // One bounded location line, with the native link actions on its right.
            const bool linked=bool(WikiEvents::DecodeLocation(e.waypoint));
            const float h=ImGui::GetFrameHeight(), gap=ImGui::GetStyle().ItemSpacing.x;
            const float available=ImGui::GetContentRegionAvail().x;
            const float labelWidth=std::max(1.f,available-(linked?2*(h+gap):0.f));
            const auto label=e.map.empty()?e.label:e.label+" - "+e.map;
            const auto pos=ImGui::GetCursorScreenPos();
            ImGui::Dummy(ImVec2(labelWidth,h));
            UI::DrawEllipsizedText(ImGui::GetWindowDrawList(),
                ImVec2(pos.x,pos.y+(h-ImGui::GetTextLineHeight())*.5f),ImVec2(pos.x+labelWidth,pos.y+h),
                ImGui::GetColorU32(UI::TooltipTitle),label);
            UI::ClippedTextHint(ImGui::IsItemHovered(),label,labelWidth);
            if(linked){ImGui::SameLine();LocationActions(e.waypoint,copy,whisper);}
            const auto remaining=e.start-now;
            if(remaining>0)ImGui::TextColored(UI::WarningText,"Scheduled start %s",VaultAssist::Countdown(static_cast<int>(std::min<int64_t>(86400,remaining))).c_str());
            else if(!remaining)ImGui::TextUnformatted("Scheduled start now");
            else ImGui::TextDisabled("Scheduled start %lldm ago",static_cast<long long>((-remaining)/60));
            // Compact inline offset/action strip; allow wrapping only on narrow
            // displays or unusually large fonts, without shrinking hit targets.
            const auto next=VaultAssist::NextReminder(e,*snapshot,now);
            int offset=state.SnoozeOffset(r,now);
            const int minimum=EventReminder::MinimumSnoozeOffset(e.start,now);
            using Role=UI::ButtonRole;
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,ImVec2(4.f,ImGui::GetStyle().ItemSpacing.y));
            if(UI::AvailableActionButton("-##offset",Role::Compact,offset>minimum&&offset<=10,"No earlier future minute.")){
                --offset;state.SelectOffset(e.label,e.start,offset);
            }
            ImGui::SameLine();
            const std::string target=offset>10?"Unavailable":offset==0?"At start":
                std::to_string(std::abs(offset))+(offset<0?"m before":"m after");
            ImGui::AlignTextToFramePadding();ImGui::TextUnformatted(target.c_str());
            if(ImGui::IsItemHovered())UI::Hint("Reminder time relative to the scheduled start");
            ImGui::SameLine();
            if(UI::AvailableActionButton("+##offset",Role::Compact,offset<10,"Maximum is 10 minutes after scheduled start.")){
                ++offset;state.SelectOffset(e.label,e.start,offset);
            }
            UI::SameLineIfActionFits("Snooze");
            const bool snooze=UI::AvailableActionButton("Snooze",Role::Compact,offset<=10,"No future snooze target remains.");
            UI::SameLineIfActionFits("Next");
            const bool advance=UI::AvailableActionButton("Next",Role::Compact,next&&EventReminder::CanAdvance(r,next->start),"No qualified next occurrence before objective reset.");
            if(ImGui::IsItemHovered())UI::Hint("Remind me next occurrence");
            UI::SameLineIfActionFits("Disarm");
            const bool disarm=UI::Button("Disarm",ImVec2(0,0),Role::Compact);
            if(ImGui::IsItemHovered())UI::Hint("Disarm this reminder and automatic reminders for this objective until reset");
            ImGui::PopStyleVar();
            ImGui::PopID();ImGui::PopID();
            if(disarm){Disarm(r);continue;}
            if(advance&&next){
                const auto event=e;
                const auto clickNow=Utc();
                if(state.Next(r,*next,clickNow)){
                    state.Dismiss(event.label,event.start,clickNow);continue;
                }
            }
            if(snooze)state.Snooze(e.label,e.start,Utc(),Monotonic(),offset);
            ++i;
        }
    }
    ImGui::End();
    if(!open){state.DismissVisible(Utc());Attention().Reset();}
}
}
