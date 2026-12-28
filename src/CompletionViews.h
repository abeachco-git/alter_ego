#pragma once
#include <array>
#include <chrono>
#include <ctime>
#include <string>
#include <vector>
#include <cstdint>
namespace AlterEgo::NativeProgress {struct Period;}
namespace AlterEgo::ClearsPublicRuntime {struct ClearEntry;}
namespace AlterEgo::CompletionViews {
// View preferences are restored before the scroll child and synchronized
// snapshot capture. No acquisition or account-state authority is exposed.
void LoadClearUiSettings();
void RenderVaultPeriods(const std::string& dailyResetStr,const std::string& weeklyResetStr,
    const NativeProgress::Period& daily,const NativeProgress::Period& weekly,const NativeProgress::Period& special,
    std::chrono::system_clock::time_point seasonEnd, const std::string& account,const std::array<int64_t,3>& ends);
void RenderClearsSections(const std::string& dailyResetStr,const std::string& weeklyResetStr,
    const std::vector<ClearsPublicRuntime::ClearEntry>& dailyFractals,
    const std::vector<ClearsPublicRuntime::ClearEntry>& dailyBounties,
    const std::vector<ClearsPublicRuntime::ClearEntry>& weeklyWings,const ClearsPublicRuntime::ClearEntry& weeklyStrikes,
    const std::vector<std::string>& priorT4Names,const std::array<std::time_t,4>& sectionSuccess,
    bool rolloverPending,int64_t utcNow,int64_t dailyEpoch,int64_t weeklyEpoch);
}
