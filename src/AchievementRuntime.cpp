#include "AchievementRuntime.h"
#include "AddonShared.h"
#include "GW2API.h"

namespace AlterEgo::AchievementRuntime {
// Persist progress for the given account to disk. Per-account so that
// switching accounts doesn't clobber the previous account's cache.
void ProgressState::Save(const std::string& account) {
    if (account.empty()) return;
    // Serialize capture and write so two saves of the same fetch timestamp
    // cannot publish their generations in reverse order.
    static std::mutex saveMutex;
    std::lock_guard<std::mutex> saving(saveMutex);
    AlterEgo::Cache::AchievementSnapshot snapshot;
    uint64_t generation = 0;
    {
        std::lock_guard<std::recursive_mutex> lock(this->mutex);
        if (this->cachedAccount != account) return;
        for (const auto& [id, p] : this->progress) snapshot.entries.emplace(id, p);
        snapshot.fetchedAt = this->cacheSavedAt;
        generation = this->generation;
    }
    bool saved = false;
    try {
        saved = AlterEgo::Cache::WriteAchievements(
            AlterEgo::GW2API::GetDataDirectory(), account, snapshot);
    } catch (...) {
        saved = false;
    }

    {
        std::lock_guard<std::recursive_mutex> lock(this->mutex);
        this->lastSave = std::chrono::steady_clock::now();
        if (saved && this->cachedAccount == account && this->generation == generation)
            this->dirty = false;
    }
    if (!saved && APIDefs)
        APIDefs->Log(LOGL_WARNING, "AlterEgo",
                     "Could not save achievement progress cache (will retry)");
}

// Load achievement progress for an account from disk. Bumps the progress gen
// so dependent UI caches (rail counts, popout) refresh.
void ProgressState::Load(const std::string& account) {
    if (account.empty()) return;
    const auto root = AlterEgo::GW2API::GetDataDirectory();
    std::unordered_map<uint32_t, AchievementView::AchProgress> restored;
    int64_t fetchedAt = 0;
    bool valid = false;
    try {
        auto snapshot = AlterEgo::Cache::ReadAchievements(root, account);
        if (snapshot) {
            fetchedAt = snapshot->fetchedAt;
            restored.reserve(snapshot->entries.size());
            for (auto& [id,p] : snapshot->entries) restored.emplace(id,std::move(p));
            valid = true;
        }
    } catch (...) {
        if (APIDefs)
            APIDefs->Log(LOGL_WARNING, "AlterEgo",
                         "Achievement progress cache is unreadable; retaining data for recovery");
    }

    std::shared_ptr<const AlterEgo::Cache::AchievementSnapshot> verified;
    try{
        auto raw=AlterEgo::Cache::ReadAchievements(root,account,AlterEgo::Cache::AchievementSnapshotKind::Verified);
        if(raw)verified=std::make_shared<const AlterEgo::Cache::AchievementSnapshot>(std::move(*raw));
    }catch(...){
        if(APIDefs)APIDefs->Log(LOGL_WARNING,"AlterEgo","Verified achievement details are unreadable");
    }

    {
        std::lock_guard<std::recursive_mutex> lock(this->mutex);
        this->progress = std::move(restored);
        this->verifiedProgress=std::move(verified);
        this->optimisticTime.clear();
        this->cachedAccount = account;
        this->cacheSavedAt = valid ? fetchedAt : 0;
        this->loadedSnapshotAt = valid ? fetchedAt : 0;
        this->needsInitialFullLoad = !valid;
        this->manualInitialScan = false;
        this->categoryRefreshAt.clear();
        this->dirty = false;
        ++this->generation;  // invalidate popout and category count caches
    }
}


void ProgressState::PollPersistence(const std::string& account,uint64_t& demandRevision,std::optional<AchievementNames::CategoryDemand>& categoryDemand) {
    if (account != this->cachedAccount) {
        {std::lock_guard<std::recursive_mutex> lock(this->mutex);
            this->switchingAccount=true;++this->requestGeneration;}
        // Flush outgoing data before loading another account. Account switching
        // must never overwrite the previous account's progress file.
        if (this->dirty && !this->cachedAccount.empty())
            Save(this->cachedAccount);
        if(!account.empty())Load(account);
        else {std::lock_guard<std::recursive_mutex> lock(this->mutex);this->progress.clear();this->verifiedProgress.reset();this->optimisticTime.clear();this->cachedAccount.clear();this->cacheSavedAt=0;this->loadedSnapshotAt=0;this->dirty=false;++this->generation;}
        {std::lock_guard<std::recursive_mutex> lock(this->mutex);this->switchingAccount=false;}

        // Responses/retries issued for the old account must not update the new
        // cache. Fresh queries can be scheduled for the selected account.
        this->fetching = false;
        this->queryStartMs = 0;
        ++demandRevision;categoryDemand.reset();
    }

    // Runs even while the Achievements tab (or the whole addon window) is
    // closed, so API replies and alerts are persisted without opening the tab.
    if (this->dirty && !this->cachedAccount.empty()) {
        bool due;
        {std::lock_guard<std::recursive_mutex> lock(this->mutex);due=std::chrono::steady_clock::now()-this->lastSave>=std::chrono::seconds(30);}
        if(due)Save(this->cachedAccount);
    }
}


void ProgressState::ObserveCompleted(const std::string& loggedIn,uint32_t id,const std::unordered_map<uint32_t,std::shared_ptr<const AchievementView::AchDef>>& definitions) {
    if (id != 0) {
        {
            std::lock_guard<std::recursive_mutex> lock(this->mutex);
            if(this->switchingAccount||this->cachedAccount!=loggedIn)return;
            auto it = this->progress.find(id);
            if (it != this->progress.end()) {
                // Increment progress — handle completion based on achievement type
                it->second.current++;
                if (it->second.max > 0 && it->second.current >= it->second.max) {
                    // Check if this is a repeatable achievement
                    auto defIt = definitions.find(id);
                    bool isRepeatable = false;
                    bool isDailyOrWeekly = false;
                    if (defIt != definitions.end()) {
                        for (const auto& f : defIt->second->flags) {
                            if (f == "Repeatable") isRepeatable = true;
                            if (f == "Daily" || f == "Weekly") isDailyOrWeekly = true;
                        }
                    }
                    if (isRepeatable && !isDailyOrWeekly) {
                        // Infinite repeatable — reset to 0, bump repeat count
                        it->second.current = 0;
                        it->second.repeated++;
                        it->second.done = false;
                        it->second.completed_bits.clear();
                    } else {
                        // Non-repeatable or daily/weekly — mark done
                        it->second.done = true;
                    }
                }
            } else {
                // No existing progress — create with current=1, don't assume done
                AchievementView::AchProgress p;
                p.id = id;
                p.current = 1;
                this->progress[id] = std::move(p);
            }
            this->generation++;
            this->dirty = true;
            this->optimisticTime[id] = std::chrono::steady_clock::now();
        }
    }
}
}
