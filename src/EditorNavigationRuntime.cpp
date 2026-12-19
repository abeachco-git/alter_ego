#include "EditorNavigationRuntime.h"
#include "LibraryView.h"
#include "AddonShared.h"
#include "UIControls.h"
#include "imgui_internal.h"

namespace AlterEgo::EditorNavigationRuntime {
using namespace LibraryView;
namespace {
EditorLifecycle::PendingNavigation pending;
EditorLifecycle::PendingEditorAction editorSwitch;
}
bool Pending(){return pending.destination.Valid();}
bool EditorTargetAvailable(){return editorSwitch.Available();}
void ApplyEditorSwitch(){
    if(!editorSwitch.Run()&&APIDefs)APIDefs->GUI_SendAlert("Editor target is no longer available.");
}
bool Blocked(){
    return EditorNavigationSaving()||
        Pending()||
        ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel)||
        ImGui::GetIO().WantTextInput;
}


bool Request(const NavigationIntent& intent,const Actions& actions){
    if(EditorNavigationSaving()){if(APIDefs)APIDefs->GUI_SendAlert("An editor operation is pending. Finish or cancel it before switching.");return false;}
    if(ImGui::GetTopMostPopupModal()||pending.destination.Valid()||!actions.available(intent))return false;
    if(LibraryDraftOpen()){
        if(!pending.Queue(intent,false))return false;
        actions.showWindow();return true;
    }
    actions.apply(intent);return true;
}
bool RequestEditorSwitch(std::function<bool()> available,std::function<void()> open,
    EditorLifecycle::EditorSwitchScope scope,bool (*request)(NavigationIntent)){
    if(pending.destination.Valid())return false;
    editorSwitch={std::move(available),std::move(open),std::move(scope)};
    if(request(NavigationIntent::SwitchEditor()))return true;
    editorSwitch={};return false;
}

void RenderConfirmation(const Actions& actions){
    if(!pending.destination.Valid())return;
    bool keepEditing=false;
    const bool requested=pending.TakeRequest();
    const bool childOnly=pending.destination.target==AlterEgo::EditorLifecycle::NavigationTarget::EditorSwitch&&
        editorSwitch.scope.ChildOnly();
    const bool dirty=childOnly?editorSwitch.scope.dirty():NavigationDraftDirty();
    if(AlterEgo::UI::DiscardRequested("Leave editor?##ae_navigation",requested,dirty,EditorNavigationSaving(),
        childOnly?"Unsaved reference changes will be lost. The parent Loadout draft will be retained.":
        "Unsaved changes in the current editor and its nested drafts will be lost.",&keepEditing)){
        if(!actions.available(pending.destination)){
            pending.Clear();
            if(APIDefs)APIDefs->GUI_SendAlert("Navigation target is no longer available. Draft retained.");
        }else if(childOnly?editorSwitch.scope.discard():DiscardNavigationDrafts())actions.apply(pending.TakeDestination());
        else pending.Clear();
    }else if(keepEditing||EditorNavigationSaving())pending.Clear();
    if(!pending.destination.Valid())editorSwitch={};
}


}
