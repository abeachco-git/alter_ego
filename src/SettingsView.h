#pragma once
#include "FastLoadUIState.h"
#include "FontResolve.h"
#include "StartupCoordinator.h"
#include <functional>

namespace AlterEgo::Storage {
enum class CacheOperation;
struct MaintenanceResult;
}
namespace AlterEgo::AchievementRuntime {class Coordinator;}
namespace AlterEgo::SettingsView {
void PollFullSync(AchievementRuntime::Coordinator& achievements);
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
    bool& vaultAutoAlarm;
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
// Borrow the canonical roster preferences; the menu and settings form
// differ only in native control presentation, not their state or labels.
struct RosterAppearance {
    bool& compact;
    bool& crafting;
    bool& age;
    bool& playtime;
    bool& lastLogin;
    int& birthday;
};
bool RenderRosterAppearance(const RosterAppearance& prefs,bool menu=false);
void RenderShortcutControl(const char* label,bool& visible,const char* hint,const std::function<void(bool)>& changed);
void Render(const Context& view);
// Compact header and nonvisual alert delivery share the runtime snapshot.
void RenderLiveHeader();
void NotifyLiveHealth();
}
