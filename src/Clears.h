#pragma once
#include <atomic>
#include <chrono>
#include <string>
#include "LiveAcquisition.h"
#include "RefreshStatusCore.h"
namespace AlterEgo::AchievementRuntime {class Coordinator;}
void SyncAccountProgress(uint64_t epoch,AlterEgo::AchievementRuntime::Coordinator& achievements,AlterEgo::RefreshStatus::Receipt receipt);
#include "../include/gw2live.h"

// UI-only identities, separate from persistent navigation and completion keys.
// The visible tab label is unchanged; the main tab and draft-navigation lookup
// must use exactly the same literal.
namespace AlterEgo::CompletionUIIds {
inline constexpr char ClearsTab[] = "Clears    ##AlterEgo.MainTab.Clears";
inline constexpr char ClearsMenu[] = "##AlterEgo.MainTab.Clears.Menu";
inline constexpr char ClearsResults[] = "##AlterEgo.MainTab.Clears.Results";
inline constexpr char DailyFractals[] = "AlterEgo.Clears.DailyFractals";
inline constexpr char DailyBounties[] = "AlterEgo.Clears.DailyBounties";
inline constexpr char WeeklyStrikes[] = "AlterEgo.Clears.WeeklyStrikes";
inline constexpr char WeeklyRaids[] = "AlterEgo.Clears.WeeklyRaids";
}

// Cross-module globals — read/written from dllmain.cpp event handlers and render loop
extern std::atomic<bool> g_ClearsFetched;
extern std::atomic<bool> g_ClearsFetching;
extern std::atomic<bool> g_ClearsNeedRequery;
extern std::atomic<bool> g_ClearsQueryPending;
// Boot-time completion query is automatic, unlike the pending completion
// phase of a user-requested FetchClears. They must not share a cancellation path.
extern std::atomic<bool> g_ClearsAutoBootPending;
extern std::atomic<bool> g_VaultNeedRequery;

// Public API
void LoadClearsCache();
void ResetClearsPublicEpochCache();
void LoadVaultCache();
void RenderVault();
// Render-thread view transition only; no HTTP, no cancellation of in-flight work.
void EndVaultViewDemand();
void EndClearsViewDemand();
AlterEgo::Live::Continuity VaultLiveObservationStatus(const GWL_Context& context,const std::string& account,bool independent,bool permitted,std::chrono::steady_clock::time_point now);
// Explicit Auto alarm demand, independent of the visible Vault page.
void MaintainVaultAutoAlarms();
void RenderClears();
// Render-thread intrinsic metrics only; no completion/freshness state.
void ResetCompletionMeasurements();
void SyncCompletionAccountCaches(bool render=false);
void RenderVaultStatusRow();
void RenderClearsStatusRow();
bool VaultHideComplete();
bool ShowVaultAssistance();
void ToggleVaultAssistance();
bool ClearsHideComplete();
void ToggleVaultHideComplete();
void ToggleClearsHideComplete();
bool ShowFractalNextResets();
void ToggleFractalNextResets();
bool ShowBountyNextReset();
void ToggleBountyNextReset();
bool RenderCompletionLayoutMenu(bool vault,bool& mouseOverSubmenu);
// Called once when navigating into a tab. Refreshes stale, unfinished
// sections only; the tab's manual Refresh continues to fetch everything.
void RefreshVaultOnEntry();
void RefreshClearsOnEntry();
// Reload restored UI preferences without requiring the next disk write to overwrite them.
void ReloadClearUiSettings();

// Reset time helpers (also used by Achievement Tracker persistence)
std::chrono::system_clock::time_point CalcLastDailyReset(std::chrono::system_clock::time_point now);
std::chrono::system_clock::time_point CalcLastWeeklyReset(std::chrono::system_clock::time_point now);
