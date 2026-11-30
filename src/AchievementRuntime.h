#pragma once
// Runtime-only achievement progress coordination. The catalog and progress
// continue to share one recursive mutex; the authenticated cache owner is unchanged.
#include "AchievementView.h"
#include "AchievementNamesCore.h"
#include <chrono>
#include <mutex>

namespace AlterEgo::AchievementRuntime {
using AchievementView::AchProgress;
struct ProgressState {
    std::recursive_mutex mutex;
    std::unordered_map<uint32_t, AchProgress> progress;  // account progress
    std::shared_ptr<const AlterEgo::Cache::AchievementSnapshot> verifiedProgress;
    std::atomic<bool> fetching{false}; // fetching account progress
    std::atomic<uint64_t> requestGeneration{0};
    std::atomic<long long> queryStartMs{0}; // watchdog for missing API responses
    bool needRequery = false;      // deferred requery on account change
    std::atomic<bool> dirty{false};
    bool switchingAccount=false; // guarded by mutex
    std::string cachedAccount;     // account whose data is currently in progress
    std::atomic<int64_t> cacheSavedAt{0}; // last successful achievement progress retrieval
    int64_t loadedSnapshotAt = 0;
    std::atomic<bool> needsInitialFullLoad{true};
    std::atomic<bool> manualInitialScan{false};
    std::unordered_map<uint32_t, std::chrono::steady_clock::time_point> categoryRefreshAt;
    std::chrono::steady_clock::time_point refreshSuccessUntil{};
    std::string refreshError;
    std::chrono::steady_clock::time_point lastSave;
    std::atomic<uint64_t> generation{0};      // incremented when progress updates, triggers popout cache rebuild
    std::unordered_map<uint32_t, std::chrono::steady_clock::time_point> optimisticTime;
    std::chrono::steady_clock::time_point lastQuery{};
    void Save(const std::string& account);
    void Load(const std::string& account);
    void PollPersistence(const std::string& account,uint64_t& demandRevision,std::optional<AchievementNames::CategoryDemand>& categoryDemand);
    void ObserveCompleted(const std::string& loggedIn,uint32_t id,const std::unordered_map<uint32_t,std::shared_ptr<const AchievementView::AchDef>>& definitions);
};
}
