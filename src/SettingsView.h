#pragma once
#include "FastLoadUIState.h"
#include "FontResolve.h"

namespace AlterEgo::SettingsView {
// Synchronous render-thread borrow of the existing preference owners. Host
// integration, persistence, refresh scheduling and callback lifetime remain
// with the caller; no additional settings owner or retained references.
struct Context {
    bool& autoRefreshEnabled;
    bool& autoRefreshOnSpecialization;
    bool& warnStaleSpecialization;
    FastLoadUI::Mode& fastLoadMode;
    bool& showQuickAccess;
    bool& chatBuildDetection;
    bool& compactCharacterList;
    bool& showCraftingIcons;
    bool& showAge;
    bool& showPlaytime;
    bool& showLastLogin;
    int& birthdayMode;
    Font::Config& font;
    bool (*savePreferences)();
    void (*tickPublicCatalogs)();
    void (*cancelFastLoad)();
    void (*setQuickAccess)(bool);
    void (*syncChatDetection)(bool);
    void (*resetToastPosition)();
    void (*renderStorageDiagnostics)();
};
void Render(const Context& view);
}
