#pragma once
// Runtime-only achievement progress coordination. The catalog and progress
// continue to share one recursive mutex; the authenticated cache owner is unchanged.
#include "AchievementView.h"
#include "AchievementNamesCore.h"
#include "RevisionSnapshot.h"
#include "RefreshStatusCore.h"
#include <nlohmann/json.hpp>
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
    std::string refreshError; // coordinator-local timeout/publication error only
    uint64_t refreshCredentialGeneration=0; // request outcome scope, under mutex
    std::chrono::steady_clock::time_point lastSave;
    std::atomic<uint64_t> generation{0};      // incremented when progress updates, triggers popout cache rebuild
    struct OptimisticObservation {std::chrono::steady_clock::time_point received;int64_t observedUs=0;};
    std::unordered_map<uint32_t, OptimisticObservation> optimisticTime;
    std::chrono::steady_clock::time_point lastQuery{};
    void Save(const std::string& account);
    void Load(const std::string& account);
    void PollPersistence(const std::string& account,uint64_t& demandRevision,std::optional<AchievementNames::CategoryDemand>& categoryDemand);
    void ObserveCompleted(const std::string& loggedIn,uint32_t id,const std::unordered_map<uint32_t,std::shared_ptr<const AchievementView::AchDef>>& definitions);
};

 // One DLL-lifetime owner for catalog projection, pin/progress coordination and
 // render-thread demand. All shared catalog/progress data uses progress.mutex;
 // workers are joined before the existing addon lifecycle can reset this owner.
class Coordinator {
public:
    using AccountProvider=std::string(*)();
    ProgressState progress;
    std::vector<uint32_t> pinned; // tracker preferences; protected by progress.mutex
    struct Status {
        RefreshStatus::Scope account,names,groups,event;
        bool groupsAvailable=false,definitionsWorking=false,pinnedDefinitionsPending=false,eventWorking=false;
        std::chrono::steady_clock::time_point successUntil{};
    };
    void Restore();
    void ResetEventCheck(){activeEventNextCheck_=0;activeEventLastCheck_=0;activeEventLastPolicyEnabled_=false;activeEventFetching_=false;}
    void ObserveCompleted(const std::string& account,uint32_t id){progress.ObserveCompleted(account,id,definitions_);}
    void PollPersistence(const std::string& account){progress.PollPersistence(account,demandRevision_,categoryDemand_);}
    void EndBrowserDemand(){if(categoryDemand_){++demandRevision_;categoryDemand_.reset();}categoryFetching_=false;}
    const auto& TitleNames()const{return titleNames_;}
    const auto& MiniNames()const{return miniNames_;}
    const auto& NameIndexReady()const{return nameIndexReady_;}
    const auto& NameIndexFetching()const{return nameIndexFetching_;}
    const auto& CategoryFetching()const{return categoryFetching_;}
    bool GroupsFetched()const{return groupsFetched_.load();}
    AchievementView::AchFrame CaptureFrame();
    Status ReadStatus(const std::string& account,int64_t now,int64_t resetEpoch);
    RefreshStatus::Aggregate InspectDefinitions(uint32_t category,int64_t now,bool pins=false);
    void FetchAchNameIndex(bool full=false);
    void FetchAchCategoryDefs(AccountProvider getAccount,uint32_t catId,bool automatic=false);
    void AdoptVerified(const std::string& account,const std::shared_ptr<const Cache::AchievementSnapshot>& snapshot,
        const std::vector<uint32_t>& ids={});
    void SendAchProgressQuery(AccountProvider getAccount,uint32_t selectedCategory,const std::vector<uint32_t>& ids,bool automatic=false,uint32_t categoryId=0,const AchievementNames::CategoryDemand* demand=nullptr);
    void PollBrowser(AccountProvider getAccount,uint32_t selectedCategory,int64_t resetEpoch);
    void ObserveBrowserSelection(AccountProvider getAccount,AccountProvider getCacheAccount,uint32_t selectedCategory,bool searchEmpty);
    void ObservePopoutDemand(bool demand,AccountProvider getAccount,uint32_t selectedCategory);
    void RefreshPinnedProgress(AccountProvider getAccount,uint32_t selectedCategory);
    void ManualRefresh(AccountProvider getAccount,uint32_t selectedCategory);
    void PollTimeout();
private:
    std::vector<AchievementView::AchGroupDef> groups_;
    std::unordered_map<uint32_t,AchievementView::AchCategoryDef> categories_;
    std::unordered_map<uint32_t,std::shared_ptr<const AchievementView::AchDef>> definitions_;
    // Optional related metadata remains seed/cache-only.
    std::map<uint32_t,AchievementView::AchRelatedName> titleNames_,miniNames_;
    std::unordered_map<uint32_t,std::string> nameIndex_;
    std::unordered_map<uint32_t,uint32_t> idToCategory_;
    std::unordered_set<uint32_t> hiddenCategories_;
    std::atomic<bool> groupsFetched_{false},groupsFetching_{false},nameIndexReady_{false},nameIndexFetching_{false},categoryFetching_{false};
    std::atomic<int64_t> groupsFetchedAt_{0},nameIndexVerifiedAt_{0},nameIndexRetryAt_{0};
    uint64_t groupsGeneration_=0;
    std::atomic<uint64_t> catalogGeneration_{0};
    std::mutex groupPersistMutex_;
    std::string nameIndexStatus_,nameIndexError_,statusMessage_;
    bool groupsFailed_=false; // typed completion evidence of the existing group owner
    std::vector<uint32_t> activeMain_,activeDaily_;
    std::string activeEvent_;
    std::atomic<int64_t> activeEventNextCheck_{0},activeEventLastCheck_{0};
    int64_t activeEventSuccess_=0,activeEventAttempt_=0; // under progress.mutex
    bool activeEventFailed_=false; // explicit session failure, independent of persisted attempt
    std::atomic<bool> activeEventFetching_{false},activeEventLastPolicyEnabled_{false};
    // Render-thread only demand; public workers cannot initiate private queries.
    std::optional<AchievementNames::CategoryDemand> categoryDemand_;
    uint64_t demandRevision_=0;
    bool hadPopoutDemand_=false;
    std::chrono::steady_clock::time_point lastPopoutDefinitionCheck_{},lastDemandCheck_{},lastGroupRefreshAttempt_{},lastBrowserDefinitionCheck_{},lastInitialAttempt_{};
    std::string lastInitialAccount_;
    RevisionSnapshot<AchievementView::AchCatalogFrame> catalogSnapshot_;
    RevisionSnapshot<AchievementView::AchGroupsFrame> groupsSnapshot_;
    RevisionSnapshot<decltype(ProgressState::progress)> progressSnapshot_;
    void ApplyBonusEventOverrides();
    bool SaveAchGroupCache(nlohmann::json snapshot,int64_t epochSecs,bool complete,nlohmann::json& committed,bool retainCoverage=false);
    void LoadAchGroupCache();
    void LoadAchDefCache();
    void LoadAchRelatedNames();
    void LoadAchNameIndex();
    void PublishAchDefinition(const std::shared_ptr<const AchievementView::AchDef>& def);
    void FetchAchGroups(bool manual=false);
    void FetchActiveSpecialEvent();
    int64_t AchievementRefreshInterval();
    bool IsAchCategoryRefreshDue(AccountProvider getAccount,uint32_t catId);
    std::vector<uint32_t> AchCategoryIds(uint32_t catId);
    void RequestCategoryDefinitions(uint32_t catId,bool manual);
    void FinishAchNameIndex(const std::string& error,bool cancelled=false);
    void FetchPinnedAchDefs();
    void PollAchievementDemand(AccountProvider getAccount,uint32_t selectedCategory);
};
}
