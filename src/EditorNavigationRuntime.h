#pragma once
#include "EditorLifecycle.h"
namespace AlterEgo::EditorNavigationRuntime {
using EditorLifecycle::NavigationIntent;
// All intents and deferred editor actions have one render-thread owner.
// Page-specific eligibility and application remain synchronous callbacks.
struct Actions {
    bool (*available)(const NavigationIntent&);
    void (*apply)(const NavigationIntent&);
    void (*showWindow)();
};
bool Pending();
bool Blocked();
bool EditorTargetAvailable();
void ApplyEditorSwitch();
bool Request(const NavigationIntent& intent,const Actions& actions);
bool RequestEditorSwitch(std::function<bool()> available,std::function<void()> open,
    EditorLifecycle::EditorSwitchScope scope,bool (*request)(NavigationIntent));
void RenderConfirmation(const Actions& actions);
}
