#include <windows.h>
#include "imgui.h"
#include "imgui_internal.h"
#include "AddonShared.h"
#include "UIControls.h"
#include "CallbackLifetime.h"
#include "NavigationUI.h"
#include <atomic>
#include <tuple>

// The Nexus callback only queues input. Render-thread state and storage
// are never touched from the callback.
static std::atomic<unsigned> g_NavInputMask{0};
static std::atomic<int> g_NavRequest{0};
static std::atomic<unsigned> g_NavConsumedButtons{0};
void ResetNavigationInputScope(){g_NavInputMask.store(0);}
void ClearNavigationInputRequest(){g_NavRequest.store(0);}

bool NavigationSnapshot::SameDestination(const NavigationSnapshot& o) const {
        return ((page!=0&&page!=5)||character.SameIdentity(o.character))&&std::tie(page,collection,sub,buildTab,equipTab,id,kind,second,record,achievement)==
               std::tie(o.page,o.collection,o.sub,o.buildTab,o.equipTab,o.id,o.kind,o.second,o.record,o.achievement);
}

bool MoveNavigationHistory(NavigationUIState& state,int direction,
                           void (*restorePage)(const NavigationSnapshot&)){
    if(state.restore||!state.history.CanMove(direction))return false;
    // Latest filters/scroll are retained in the current entry, not new entries.
    if(const auto* s=state.history.Move(direction)){
        state.restore=*s;state.restoreFrames=6;state.intentFrames=0;
        restorePage(*s);return true;
    }
    return false;
}
ImGuiTabItemFlags NavigationDetailFlags(const NavigationUIState& state,int sub){
    return state.restore&&state.restore->page==0&&state.restore->sub==sub?ImGuiTabItemFlags_SetSelected:0;
}
ImGuiTabItemFlags NavigationTabFlags(const NavigationUIState& state,int page){
    return (state.pageRequest==page||(state.restore&&state.restore->page==page))?ImGuiTabItemFlags_SetSelected:0;
}
UINT NavigationWndProc(HWND,UINT msg,WPARAM wParam,LPARAM){
    AlterEgo::Callbacks::Gate::Lease lease(AlterEgo::Callbacks::Runtime());
    if(!lease)return 1;
    unsigned bit=0;int direction=0;bool up=false;
    if(msg==WM_XBUTTONDOWN||msg==WM_XBUTTONUP||msg==WM_XBUTTONDBLCLK){
        const auto x=HIWORD(wParam);if(x!=XBUTTON1&&x!=XBUTTON2)return 1;
        direction=x==XBUTTON1?-1:1;bit=x==XBUTTON1?1:2;
        up=msg==WM_XBUTTONUP;
    }else if(msg==WM_SYSKEYDOWN||msg==WM_SYSKEYUP||msg==WM_KEYDOWN||msg==WM_KEYUP){
        if(wParam!=VK_LEFT&&wParam!=VK_RIGHT)return 1;
        direction=wParam==VK_LEFT?-1:1;bit=wParam==VK_LEFT?4:8;
        up=msg==WM_SYSKEYUP||msg==WM_KEYUP;
    }else return 1;
    if(up){if(g_NavConsumedButtons.fetch_and(~bit)&bit)return 0;return 1;}
    if(g_NavConsumedButtons.load()&bit)return 0;
    const unsigned scope=g_NavInputMask.load();
    const bool mouse=bit<=2;
    if(!(scope&(direction<0?4:8))||!(scope&(mouse?1:2))||
       (!mouse&&!(GetKeyState(VK_MENU)&0x8000)))return 1;
    g_NavConsumedButtons.fetch_or(bit);g_NavRequest.store(direction);return 0;
}
void RenderNavigationControls(NavigationUIState& state,bool blocked,void (*requestDirection)(int)){
    blocked=blocked||state.restore.has_value();
    int requested=g_NavRequest.exchange(0);
    const auto button=[&](const char* label,const char* tip,int direction){
        const bool enabled=!blocked&&state.history.CanMove(direction);
        if(!enabled){ImGui::PushItemFlag(ImGuiItemFlags_Disabled,true);ImGui::PushStyleVar(ImGuiStyleVar_Alpha,ImGui::GetStyle().Alpha*.45f);}
        if(AlterEgo::UI::Button(label,ImVec2(ImGui::GetFrameHeight(),0),AlterEgo::UI::ButtonRole::Compact)&&enabled)requested=direction;
        if(!enabled){ImGui::PopStyleVar();ImGui::PopItemFlag();}
        if(blocked)AlterEgo::UI::DisabledHint("Finish or cancel the current edit/dialog first.");
        else if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))AlterEgo::UI::Hint(tip);
    };
    button("<##nav_back","Back (mouse back / Alt+Left)",-1);ImGui::SameLine();
    button(">##nav_forward","Forward (mouse forward / Alt+Right)",1);
    if(!blocked&&requested)requestDirection(requested);
    ImGui::SameLine();
}
void EndNavigationFrame(NavigationUIState& state,int page,int skinTab,int characterTab,
                        bool switchingPage,bool (*blocked)(),NavigationSnapshot (*capture)()){
    if(state.pageRequest==page)state.pageRequest=-1;
    if(state.restore){
        const auto& s=*state.restore;
        if(page==s.page&&(s.page!=2||skinTab==s.sub)&&(s.page!=0||characterTab==s.sub)){
            auto* root=ImGui::GetCurrentWindow();
            for(auto* w:GImGui->Windows)
                if(w->RootWindow==root&&w->LastFrameActive==ImGui::GetFrameCount()){
                    const auto it=s.scroll.find(w->ID);if(it!=s.scroll.end())ImGui::SetScrollY(w,it->second);
                }
            state.restore.reset();state.intentFrames=0;
            // Re-snapshot on the next frame after scroll targets are applied.
        }else if(--state.restoreFrames<=0){state.restore.reset();state.intentFrames=0;}
    }else if(!switchingPage){
        auto current=capture();
        const auto* root=ImGui::GetCurrentWindow();
        for(auto* w:GImGui->Windows)
            if(w->RootWindow==root&&w->LastFrameActive==ImGui::GetFrameCount()&&
                (w->Flags&ImGuiWindowFlags_ChildWindow))current.scroll[w->ID]=w->Scroll.y;
        const auto* old=state.history.Current();
        const bool changed=old&&!old->SameDestination(current);
        const bool deliberate=state.intentFrames>0;
        state.history.Observe(std::move(current),deliberate);
        if(changed&&deliberate)state.intentFrames=0;
        else if(state.intentFrames>0)--state.intentFrames;
    }
    unsigned scope=0;
    if(!blocked()&&!state.restore&&!ImGui::IsAnyItemActive()){
        if(ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows))scope|=1;
        if(ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows))scope|=2;
        if(state.history.CanMove(-1))scope|=4;
        if(state.history.CanMove(1))scope|=8;
    }
    g_NavInputMask.store(scope);
}
