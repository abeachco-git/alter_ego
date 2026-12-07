#pragma once
#include "FastLoadUIState.h"
#include "FontResolve.h"
#include "StartupCoordinator.h"
#include <functional>

namespace AlterEgo::Storage {
enum class CacheOperation;
struct MaintenanceResult;
}
namespace AlterEgo::SettingsView {
struct StorageContext {
    const Storage::MaintenanceResult& result;
    const bool& pending;
    const std::string& message;
    const char* (*activityWarning)();
    void (*scheduleMaintenance)(Storage::CacheOperation);
};
// Synchronous render-thread borrow of the existing preference owners. Host
// integration, persistence, refresh scheduling and callback lifetime remain
// with the caller; no additional settings owner or retained references.
struct Context {
    bool& autoRefreshEnabled;
    bool& autoRefreshOnSpecialization;
    bool& warnStaleSpecialization;
    FastLoadUI::Mode& fastLoadMode;
    bool& showQuickAccess;
    bool& loadoutAlertEnabled;
    bool& showInventoryQuickAccess;
    bool& chatBuildDetection;
    bool& eventReminderSound;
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
    void (*setInventoryQuickAccess)(bool);
    void (*syncChatDetection)(bool);
    void (*resetToastPosition)();
    StorageContext storage;
    Startup::Readiness skinCatalogs=Startup::Readiness::Ready;
    Startup::Readiness wiki=Startup::Readiness::Ready;
    Startup::Readiness wikiFallback=Startup::Readiness::Ready;
};
void RenderShortcutControl(const char* label,bool& visible,const char* hint,const std::function<void(bool)>& changed);
void Render(const Context& view);
}
