#include "RepositoryTiming.h"
#include "UntrustedInput.h"
#include "AccountIdentity.h"
#include "CallbackLifetime.h"
#include "BackgroundWorkers.h"
#include <windows.h>
#include <string>
#include <vector>
#include <mutex>
#include <thread>
#include <fstream>
#include <filesystem>
#include <chrono>
#include <atomic>
#include <unordered_set>
#include <unordered_map>
#include <algorithm>
#include <set>
#include <memory>
#include <array>
#include <cctype>

#include "imgui.h"
#include "imgui_internal.h"
#include <nlohmann/json.hpp>
#include "GW2API.h"
#include "NativeProgress.h"
#include "AchievementRuntime.h"
#include "LiveVaultPolicy.h"
#include "LiveClearsPolicy.h"
#include "PublicCatalog.h"
#include "LiveRuntime.h"
#include "ObservationTime.h"
#include "ArenaNetTransport.h"
#include "HttpClient.h"
#include "AddonShared.h"
#include "UIControls.h"
#include "Clears.h"
#include "VaultView.h"
#include "VaultReminderUI.h"
#include "CompletionPresentation.h"
#include "CompletionViews.h"
#include "ClearsRotation.h"
#include "WikiRotationCore.h"
#include "ClearsReset.h"
#include "ClearsPublicRuntime.h"
#include "SectionRefresh.h"
#include "AutoRefreshPolicy.h"
#include "RefreshUI.h"
#include "WikiEventRuntime.h"
#include "WikiConsumerRuntime.h"
#include "StoragePaths.h"
#include "CompletionCache.h"

// =========================================================================
// Clears - Data types and module-private state
// =========================================================================

using namespace AlterEgo::ClearsPublicRuntime;
static constexpr uint32_t ACH_WEEKLY_STRIKES = ClearsPublicEpoch::WeeklyStrikeId;

// Module-private state (not accessible outside this TU)
static std::vector<ClearEntry> g_DailyFractals;
static std::vector<ClearEntry> g_DailyBounties;
static std::vector<ClearEntry> g_WeeklyWings;
static ClearEntry g_WeeklyStrikes;
static std::mutex g_ClearsMutex;
static std::string g_ClearsStatusMsg;
static std::chrono::system_clock::time_point g_LastDailyReset{};
static std::chrono::system_clock::time_point g_LastWeeklyReset{};
static std::chrono::steady_clock::time_point g_LastClearsCompletionQuery{};
// Daily rollover verification keeps *old IDs* only, never old-day
// completion values. Cleared daily entries stay unavailable until refreshed.
// These vectors and bools are protected by g_ClearsMutex.
static std::vector<uint32_t> g_ClearsPriorDailyFractalIds;
static std::vector<uint32_t> g_ClearsPriorDailyBountyIds;
// Only yesterday's verified T4 names can seed an offline rotation preview.
static std::vector<std::string> g_ClearsPriorDailyT4Names;
static bool g_ClearsDailyRolloverPending = false;
static std::array<ClearsReset::RetryState,4> g_ClearsSectionRetry,g_ClearsProgressRetry;
static std::array<std::vector<ClearEntry>,2> g_ClearsPriorWeekly;
static std::array<std::time_t,4> g_ClearsSectionSuccess{};
static std::atomic<long long> g_ClearsRetryAtMs{0};
static constexpr const char* ClearKeys[]={"dailyFractals","dailyBounties","weeklyWings","weeklyStrikes"};
static constexpr const char* ClearLabels[]={"Daily Fractals","Daily Raid Bounties","Weekly Raids","Weekly Strikes"};
static void UpdateClearsRetryLocked(){
    g_ClearsDailyRolloverPending=g_DailyFractals.empty()&&!g_ClearsPriorDailyFractalIds.empty()||
                                 g_DailyBounties.empty()&&!g_ClearsPriorDailyBountyIds.empty();
    long long next=0;
    for(const auto* retries:{&g_ClearsSectionRetry,&g_ClearsProgressRetry})
        for(const auto& retry:*retries)if(retry.at>0&&(next==0||retry.at<next))next=retry.at;
    g_ClearsRetryAtMs=next;
}
static bool ClearDefinitionsMissing(size_t i){
    return i==0?g_DailyFractals.empty():i==1?g_DailyBounties.empty():i==2?g_WeeklyWings.empty():!g_WeeklyStrikes.id;
}
static std::time_t g_ClearsLastSuccessTime = 0;
static std::chrono::steady_clock::time_point g_ClearsSuccessUntil{};
// A completion query can be outstanding even though category fetching is done.
// Track it separately so navigating between tabs cannot duplicate API queries.
static std::atomic<uint64_t> g_ClearsGeneration{0},g_VaultGeneration{0};
static std::atomic<bool> g_ClearsCompletionInFlight{false};
// The worker/broker/transport owns completion; no render-thread deadline.

// Public globals — declared extern in Clears.h, accessed from dllmain.cpp
std::atomic<bool> g_ClearsFetched{false};
std::atomic<bool> g_ClearsFetching{false};
std::atomic<bool> g_ClearsNeedRequery{false};
std::atomic<bool> g_ClearsQueryPending{false};
std::atomic<bool> g_ClearsAutoBootPending{false};

// ---- Wizard's Vault state ----
using VaultObjective=AlterEgo::NativeProgress::Objective;
using VaultPeriod=AlterEgo::NativeProgress::Period;

static VaultPeriod g_VaultDaily;
static VaultPeriod g_VaultWeekly;
static VaultPeriod g_VaultSpecial;
static std::atomic<bool> g_VaultFetched{false};
static std::atomic<bool> g_VaultFetching{false};
static bool g_VaultInitialAttempted = false;
static bool g_VaultResponsesOK[3] = {};
static std::array<std::time_t,3> g_VaultSectionSuccess{};
static bool g_VaultTerminal[3]={};
static bool g_VaultBatchFailed=false;
static AlterEgo::NativeProgress::LiveVault::ApiAccess g_VaultApiAccess;
static std::time_t g_VaultLastSuccessTime = 0;
// Protected by g_ClearsMutex; complete only when all periods are verified.
static void UpdateVaultFreshness(){
    g_VaultLastSuccessTime=*std::min_element(g_VaultSectionSuccess.begin(),g_VaultSectionSuccess.end());
    g_VaultFetched=g_VaultLastSuccessTime>0;
}
static std::string g_VaultStatusMessage;
static bool g_VaultLastAttemptFailed = false;
static std::chrono::steady_clock::time_point g_VaultSuccessUntil{};
// steady_clock ms at which to fire a single BUSY backoff retry (0 = none)
// These per-type retry states and the staged responses are protected by
// g_ClearsMutex: the API worker delivers Vault responses from a worker thread.
static long long g_VaultRetryAtMs = 0;
static AlterEgo::AutoRefreshPolicy::RetryIntent g_VaultRetryIntent;
static bool g_VaultRetryNeeded[3] = {};
static int g_VaultRetryAttempts[3] = {};
static std::array<int64_t,2> g_VaultRequestEpochs{};
// Rollover confirmation is separate from rate-limit/BUSY retries above.
static VaultPeriod g_VaultPriorDaily;
static bool g_VaultDailyRolloverPending = false;
// Keep the complete previous week's state: GW2 can reuse weekly objective IDs,
// but their progress and claimed status reset independently.
static VaultPeriod g_VaultPriorWeekly;
static bool g_VaultWeeklyRolloverPending = false;
// Shared rollover retry/backoff; each section publishes independently.
static std::array<ClearsReset::RetryState,3> g_VaultSectionRetry;
static VaultPeriod g_VaultPriorSpecial;
static bool g_VaultSpecialRolloverPending=false;
static int64_t g_VaultSpecialResetEpoch=0;
static bool VaultRolloverPending(uint8_t i){
    return i==0?g_VaultDailyRolloverPending:i==1?g_VaultWeeklyRolloverPending:g_VaultSpecialRolloverPending;
}

static std::string g_VaultRequestAccount;
static AlterEgo::NativeAccounts::LinkedAccount g_VaultRequestCredential;
std::atomic<bool> g_VaultNeedRequery{false};

static std::string g_ClearsCacheAccount; // the account represented by current Clears data
static std::string g_VaultCacheAccount;  // the account represented by current Vault data

// Serialize capture and disk publication per completion dataset. Keep all
// cache SQL outside g_ClearsMutex and all Nexus calls outside both locks.
static std::mutex g_ClearsSaveMutex;
static std::mutex g_VaultSaveMutex;

using AlterEgo::CompletionViews::LoadClearUiSettings;
static std::chrono::system_clock::time_point g_VaultLastDailyReset{};
static std::chrono::system_clock::time_point g_VaultLastWeeklyReset{};
static std::chrono::system_clock::time_point g_VaultSeasonEnd{};
static std::chrono::system_clock::time_point g_PublicVaultSeasonEnd{};
static int64_t g_PublicVaultSeasonSuccess=0,g_PublicVaultSeasonAttempt=0;
static bool g_PublicVaultSeasonPending=false;
static uint64_t g_VaultSeasonRevision=0,g_VaultRequestSeasonRevision=0;
namespace LV=AlterEgo::NativeProgress::LiveVault;
namespace LH=AlterEgo::Live::RuntimeHost;
// Protected by the existing completion owner; never persisted as API data.
static LV::Cadence g_LiveVaultCadence;
static LV::DemandEpoch g_LiveVaultDemand;
static bool g_LiveVaultPending=false;
static std::string g_VaultPendingAccount;
static uint64_t g_VaultPendingDemand=0;
struct LiveVaultEvidence {
    LV::Fence fence;
    GWL_Context context{};
    int64_t stamp=0;
    LV::Progress progress;
};
static LiveVaultEvidence g_LiveVaultEvidence;
static std::array<LV::IndependentGroupState,3> g_IndependentVaultEvidence;
namespace LC=AlterEgo::LiveClears;
static std::array<LC::Category,3> g_LiveClearCategories;
static std::array<int64_t,4> g_ClearApiObservedUs{},g_ClearApiMembershipUs{};
static uint64_t g_LiveClearCredential=0;
static LV::DemandEpoch g_LiveClearDemand;
static AlterEgo::LiveDemand::Cadence<AlterEgo::RefreshEngine::LiveReadScope::Clears> g_LiveClearCadence;
static bool g_LiveClearPending=false;
static std::array<bool,3> g_LiveClearPendingCategories{};
static uint64_t g_LiveClearPendingDemand=0;
static std::string g_LiveClearAccount;
struct VaultDisplayCoverage {
    std::string account;
    std::array<int64_t,3> ends{};
    std::array<bool,3> complete{},admitted{},liveDeadline{};
    std::vector<AlterEgo::EventReminder::ObjectiveBinding> completed;
};

// =========================================================================
// Clears - Backend (reset calculations, fetch, API response)
// =========================================================================

// Forward declarations of private helpers
static nlohmann::json CaptureClearsCacheLocked();
static bool PersistClearsCache(const std::string& account,const nlohmann::json& snapshot);
static void FetchClears(bool manual=false);
static void SendClearsAchQuery(bool skipCompletedSections = false,bool manual=false,
    const AlterEgo::NativeAccounts::LinkedAccount* owner=nullptr,
    std::shared_ptr<const AlterEgo::Cache::AchievementSnapshot> verified={});
static std::atomic<bool> g_ClearsPendingManual{false};
static void FetchVaultData(bool skipClaimedSections = false);
// Sorted IDs are used for a conservative post-reset freshness check.
static std::vector<uint32_t> DailyIds(const std::vector<ClearEntry>& entries) {
    std::vector<uint32_t> ids;
    ids.reserve(entries.size());
    for (const auto& e : entries) if (e.id != 0) ids.push_back(e.id);
    return ClearsReset::SortedIds(std::move(ids));
}
static int64_t ResetEpoch(std::chrono::system_clock::time_point t) {
    return std::chrono::duration_cast<std::chrono::seconds>(
        t.time_since_epoch()).count();
}
static void RequestVaultSection(uint8_t type,const std::string& account,const AlterEgo::NativeAccounts::LinkedAccount& credential,uint64_t generation,bool manual=false);
static nlohmann::json CaptureVaultCacheLocked();
static bool PersistVaultCache(const std::string& account,const nlohmann::json& snapshot);
static void RenderClearsTabContent(const std::string& dailyResetStr, const std::string& weeklyResetStr);
static void RenderVaultTab(const std::string& dailyResetStr, const std::string& weeklyResetStr);

// Calculate the most recent daily reset (00:00 UTC) before 'now'
std::chrono::system_clock::time_point CalcLastDailyReset(std::chrono::system_clock::time_point now) {
    auto tt = std::chrono::system_clock::to_time_t(now);
    struct tm utc{};
#ifdef _WIN32
    gmtime_s(&utc, &tt);
#else
    gmtime_r(&tt, &utc);
#endif
    utc.tm_hour = 0; utc.tm_min = 0; utc.tm_sec = 0;
    auto reset = std::chrono::system_clock::from_time_t(
#ifdef _WIN32
        _mkgmtime(&utc)
#else
        timegm(&utc)
#endif
    );
    if (reset > now) reset -= std::chrono::hours(24);
    return reset;
}

// Calculate the most recent weekly reset (Monday 07:30 UTC) before 'now'
std::chrono::system_clock::time_point CalcLastWeeklyReset(std::chrono::system_clock::time_point now) {
    auto tt = std::chrono::system_clock::to_time_t(now);
    struct tm utc{};
#ifdef _WIN32
    gmtime_s(&utc, &tt);
#else
    gmtime_r(&tt, &utc);
#endif
    // tm_wday: 0=Sun, 1=Mon, ...
    int daysSinceMonday = (utc.tm_wday + 6) % 7; // Mon=0, Tue=1, ... Sun=6
    utc.tm_hour = 7; utc.tm_min = 30; utc.tm_sec = 0;
    utc.tm_mday -= daysSinceMonday;
    auto reset = std::chrono::system_clock::from_time_t(
#ifdef _WIN32
        _mkgmtime(&utc)
#else
        timegm(&utc)
#endif
    );
    if (reset > now) reset -= std::chrono::hours(24 * 7);
    return reset;
}

// Format time until next reset as human-readable string
static std::string FormatTimeUntilReset(std::chrono::system_clock::time_point resetTime,
                                         std::chrono::hours period) {
    auto now = std::chrono::system_clock::now();
    auto nextReset = resetTime + period;
    if (nextReset <= now) return "now";
    auto remaining = std::chrono::duration_cast<std::chrono::seconds>(nextReset - now).count();
    int d = (int)(remaining / 86400);
    int h = (int)((remaining % 86400) / 3600);
    int m = (int)((remaining % 3600) / 60);
    if (d > 0) {
        char buf[32];
        snprintf(buf, sizeof(buf), "%dd %dh", d, h);
        return buf;
    }
    if (h > 0) {
        char buf[32];
        snprintf(buf, sizeof(buf), "%dh %dm", h, m);
        return buf;
    }
    char buf[32];
    snprintf(buf, sizeof(buf), "%dm", m);
    return buf;
}

static std::chrono::system_clock::time_point ParseISO8601(const std::string& s) {
    int year = 0, mon = 0, day = 0, hour = 0, min = 0, sec = 0;
    if (sscanf(s.c_str(), "%d-%d-%dT%d:%d:%d", &year, &mon, &day, &hour, &min, &sec) != 6)
        return {};
    struct tm t{};
    t.tm_year = year - 1900; t.tm_mon = mon - 1; t.tm_mday = day;
    t.tm_hour = hour; t.tm_min = min; t.tm_sec = sec;
#ifdef _WIN32
    return std::chrono::system_clock::from_time_t(_mkgmtime(&t));
#else
    return std::chrono::system_clock::from_time_t(timegm(&t));
#endif
}

// Parse tier from fractal achievement name
static std::string ParseFractalTier(const std::string& name) {
    if (name.find("Tier 4") != std::string::npos) return "T4";
    if (name.find("Tier 3") != std::string::npos) return "T3";
    if (name.find("Tier 2") != std::string::npos) return "T2";
    if (name.find("Tier 1") != std::string::npos) return "T1";
    if (name.find("Recommended") != std::string::npos) return "Rec";
    return "";
}

// Monotonic milliseconds, used to schedule single-shot BUSY backoff retries.
static long long NowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

static LV::Fence LiveVaultFenceLocked(std::time_t now);
// Caller owns g_ClearsMutex. The same section inspection feeds automatic
// entry/recurring demand and the shared footer; reset validation stays separate.
static AlterEgo::RefreshStatus::Scope InspectVaultSectionLocked(uint8_t i,int64_t now,long long tick,bool manual=false){
    namespace F=AlterEgo::RefreshEngine;
    const auto wall=std::chrono::system_clock::from_time_t(static_cast<std::time_t>(now));
    const auto end=std::chrono::system_clock::to_time_t(g_VaultSeasonEnd);
    const bool expired=end>0&&now>=end;
    const auto reset=i==0?ResetEpoch(CalcLastDailyReset(wall)):
        i==1?ResetEpoch(CalcLastWeeklyReset(wall)):g_VaultSpecialResetEpoch;
    const auto readyAt=reset>0?reset+ClearsReset::kResetBufferSeconds:0;
    const VaultPeriod* periods[]={&g_VaultDaily,&g_VaultWeekly,&g_VaultSpecial};
    const auto& retry=g_VaultSectionRetry[i];
    const bool complete=!g_VaultApiAccess.Denied(i)&&AlterEgo::SectionRefresh::VaultClaimed(*periods[i],i<2)&&(i!=2||(end>now));
    auto scope=AlterEgo::SectionRefresh::Inspect(g_VaultSectionSuccess[i],now,
        i==2?F::BrowseSeconds:F::ObjectiveSeconds(),F::Offset(g_VaultCacheAccount+"/vault/"+std::to_string(i)),
        readyAt,readyAt,complete,VaultRolloverPending(i)||retry.at!=0,retry.Remaining(tick),
        AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::Vault),manual,i==2&&expired);
    if(!manual&&i==2&&!expired&&!VaultRolloverPending(i)&&!retry.at&&LH::Status().enabled){
        if(const auto observed=g_IndependentVaultEvidence[i].SpecialCoverage(LiveVaultFenceLocked(now),*periods[i],
            now,AlterEgo::NativeAccounts::SelectionRevision().credentials))
            return AlterEgo::RefreshStatus::Observed(*observed,false,scope.automatic);
    }
    if(g_VaultApiAccess.Denied(i))scope.access=AlterEgo::RefreshStatus::Access::Denied;
    const bool pending=!manual&&AlterEgo::AutoRefreshPolicy::LiveIncluded(AlterEgo::AutoRefreshPolicy::Dataset::Vault)&&
       (LH::InitializingFor(g_VaultCacheAccount)||(g_LiveVaultPending&&g_VaultPendingAccount==g_VaultCacheAccount&&
        g_LiveVaultDemand.Current(g_VaultPendingDemand)));
    return AlterEgo::RefreshStatus::DeferAutomaticForLive(std::move(scope),pending);
}
// Called only with g_ClearsMutex. Current epoch and API snapshot identity
// fence a display-only receipt across resets, account switches and refresh.
static LV::Fence LiveVaultFenceLocked(std::time_t now=std::time(nullptr)){
    LV::Fence f;f.account=g_VaultCacheAccount;f.generation=g_VaultGeneration.load();
    f.seasonRevision=g_VaultSeasonRevision;
    const auto wall=std::chrono::system_clock::from_time_t(now);
    const auto end=std::chrono::system_clock::to_time_t(g_VaultSeasonEnd);
    f.epochs={ResetEpoch(CalcLastDailyReset(wall)),ResetEpoch(CalcLastWeeklyReset(wall)),end};
    const VaultPeriod* periods[]={&g_VaultDaily,&g_VaultWeekly,&g_VaultSpecial};
    for(size_t i=0;i<3;++i){
        f.success[i]=g_VaultSectionSuccess[i];
        const auto minimum=i==2?g_VaultSpecialResetEpoch:f.epochs[i];
        f.eligible[i]=!g_VaultApiAccess.Denied(i)&&!periods[i]->objectives.empty()&&LV::PeriodCurrent(f,i,now)&&
            !VaultRolloverPending(static_cast<uint8_t>(i))&&
            (i<2?minimum>0&&now>=minimum+ClearsReset::kResetBufferSeconds:end>now)&&
            AlterEgo::SectionRefresh::VerifiedPeriod(f.success[i],now,minimum>0?minimum+ClearsReset::kResetBufferSeconds:0);
    }
    return f;
}
static void PollLiveVault(){
    bool claimed=false;
    try{
        const auto sample=LH::HasCapability(GWL_CAP_VAULT)?LH::CurrentGameplay():std::nullopt;
        if(!sample){
            std::lock_guard<std::mutex> lock(g_ClearsMutex);
            g_LiveVaultDemand.ConsumeManual();
            return;
        }
        const bool independent=LH::HasCapability(GWL_CAP_INDEPENDENT_VAULT);
        const bool canAcquire=LH::CanAcquire(GWL_CAP_VAULT);
        LV::Fence fence;
        uint64_t demand=0;
        bool manual=false;
        std::vector<GWL_VaultExpected> expected;
        {
            std::lock_guard<std::mutex> lock(g_ClearsMutex);
            fence=LiveVaultFenceLocked();
            if(fence.account!=sample->address.account){g_LiveVaultDemand.ConsumeManual();return;}
            manual=g_LiveVaultDemand.Manual(sample->wire);
            if(!manual&&!AlterEgo::AutoRefreshPolicy::LiveIncluded(AlterEgo::AutoRefreshPolicy::Dataset::Vault))return;
            demand=g_LiveVaultDemand.Begin();g_LiveVaultDemand.Observe(sample->wire,std::chrono::steady_clock::now());
            // DemandEpoch and departure retirement already own the demand edge.
            // Auto alarms call once per second, not every ImGui frame.
            if(!canAcquire||g_LiveVaultPending||(!independent&&g_VaultFetching.load()))return;
            if(!LV::AcquisitionAllowed(independent,g_VaultFetching.load(),fence)){
                g_LiveVaultDemand.ConsumeManual();return;
            }
            if(!g_LiveVaultCadence.Claim(sample->wire,manual,std::chrono::steady_clock::now()))return;
            // Construct the objective list only for an admitted poll, not every frame.
            if(!independent)expected=LV::Expected(fence,{&g_VaultDaily,&g_VaultWeekly,&g_VaultSpecial});
            g_LiveVaultDemand.ConsumeManual();
            if(!independent&&expected.empty())return;
            g_VaultPendingAccount=fence.account;g_VaultPendingDemand=demand;
            g_LiveVaultPending=true;claimed=true;
        }
        const auto finish=[] {std::lock_guard<std::mutex> lock(g_ClearsMutex);g_LiveVaultPending=false;};
        AlterEgo::Background::Workers().Launch([sample=*sample,fence,demand,manual,independent,expected=std::move(expected),finish]{
            const auto run=[&]{
                AlterEgo::Background::Checkpoint();
                if(!manual&&!AlterEgo::AutoRefreshPolicy::LiveIncluded(AlterEgo::AutoRefreshPolicy::Dataset::Vault))return;
                const auto account=AlterEgo::NativeAccounts::FindLinked(sample.address.account);
                if(account.generation!=sample.address.credentialGeneration||
                   !LV::SourceAccessAllowed(independent,account.permissions.count("progression")!=0))return;
                const auto request=LH::NewGameplayRequest(sample);
                if(!request)return;
                {
                    std::lock_guard<std::mutex> lock(g_ClearsMutex);
                    if(!LV::PublicationAllowed(independent,g_LiveVaultDemand.Current(demand),fence,
                        LiveVaultFenceLocked(),g_VaultFetching.load()))return;
                }
                const auto stamp=AlterEgo::Cache::ObservationTime();
                const auto result=LH::ReadVaultSelected(*request,expected,[&]()->std::optional<GWL_Context>{
                    const auto fresh=LH::CurrentGameplay();
                    std::lock_guard<std::mutex> lock(g_ClearsMutex);
                    return fresh&&LV::PublicationAllowed(independent,g_LiveVaultDemand.Current(demand),fence,LiveVaultFenceLocked(),g_VaultFetching.load())?std::optional<GWL_Context>(fresh->wire):std::nullopt;
                });
                const auto received=std::chrono::steady_clock::now();
                if(AlterEgo::Live::CaptureDeferred(result)){
                    std::lock_guard<std::mutex> lock(g_ClearsMutex);
                    if(g_LiveVaultDemand.Current(demand)){
                        g_LiveVaultCadence.Deferred(request->context,received);
                        if(manual)g_LiveVaultDemand.RequestManual(request->context);
                    }
                }
                if(result.disposition!=AlterEgo::Live::ReadDisposition::Accepted)return;
                using Admission=AlterEgo::Live::FailurePolicy::HostAdmission;
                const auto report=[&](Admission outcome){LH::ReportAdmission(GWL_CAP_VAULT,*request,outcome);};
                if(bool(result.extensionCapabilities&GWL_CAP_INDEPENDENT_VAULT)!=independent){report(Admission::Withheld);return;}
                LV::Progress progress;
                if(!independent){
                    std::vector<GWL_VaultRow> rows;
                    for(const auto& item:result.rows){
                        const auto* row=std::get_if<GWL_VaultRow>(&item);
                        if(!row){report(Admission::Withheld);return;}rows.push_back(*row);
                    }
                    progress=LV::Qualified(rows,fence,std::time(nullptr));
                    if(progress.empty()){report(Admission::NoFacts);return;}
                }
                bool noFacts=false;
                const auto committed=AlterEgo::NativeAccounts::CommitIfCharacterCurrent(account,sample.address,[&]{
                    const auto fresh=LH::CurrentGameplay();
                    if(!fresh||!gwl_contract::same_context(fresh->wire,request->context))return false;
                    std::lock_guard<std::mutex> lock(g_ClearsMutex);
                    const auto now=std::time(nullptr);
                    const auto current=LiveVaultFenceLocked(now);
                    if(!LV::PublicationAllowed(independent,g_LiveVaultDemand.Current(demand),fence,
                        current,g_VaultFetching.load()))return false;
                    if(independent){
                        const auto groups=LV::QualifiedIndependent(result.rows,current,now);
                        const auto steady=std::chrono::steady_clock::now();
                        const AlterEgo::LiveDemand::Receipt receipt{
                            AlterEgo::RefreshEngine::LiveReadScope::Vault,request->context,received,stamp,0};
                        bool accepted=false;
                        for(size_t i=0;i<groups.size();++i)if(groups[i])
                            accepted=g_IndependentVaultEvidence[i].Accept(*groups[i],current,i,now,receipt,steady)||accepted;
                        if(!accepted){
                            noFacts=std::none_of(groups.begin(),groups.end(),[](const auto& group){return group.has_value();});
                            return false;
                        }
                    }else{
                        g_LiveVaultEvidence={fence,request->context,stamp,std::move(progress)};
                    }
                    g_LiveVaultCadence.Accepted(request->context,stamp,received);
                    return true;
                });
                report(committed?Admission::Admitted:noFacts?Admission::NoFacts:Admission::Withheld);
            };
            run();finish();
        },finish);
    }catch(...){if(claimed){std::lock_guard<std::mutex> lock(g_ClearsMutex);g_LiveVaultPending=false;}}
}
static int64_t ClearEpoch(size_t section,int64_t now){
    const auto wall=std::chrono::system_clock::from_time_t(static_cast<std::time_t>(now));
    return ResetEpoch(section<2?CalcLastDailyReset(wall):CalcLastWeeklyReset(wall));
}
static bool ClearLiveEligibleLocked(size_t section,int64_t now){
    return LH::Status().enabled&&g_LiveClearAccount==g_ClearsCacheAccount&&
        g_LiveClearCredential==AlterEgo::NativeAccounts::SelectionRevision().credentials&&
        g_LiveClearCategories[std::min(section,size_t(2))].epoch==ClearEpoch(section,now);
}
static bool ClearLiveCoveredLocked(size_t section,int64_t now){
    return ClearLiveEligibleLocked(section,now)&&LC::Covered(g_LiveClearCategories[std::min(section,size_t(2))],section,now);
}
static bool ClearLivePendingLocked(size_t section){
    return AlterEgo::AutoRefreshPolicy::LiveIncluded(AlterEgo::AutoRefreshPolicy::Dataset::Clears)&&
        (LH::InitializingFor(g_ClearsCacheAccount)||(g_LiveClearPending&&g_LiveClearAccount==g_ClearsCacheAccount&&
            g_LiveClearDemand.Current(g_LiveClearPendingDemand)&&g_LiveClearPendingCategories[std::min(section,size_t(2))]));
}
static void SortClearWings(std::vector<ClearEntry>& entries){
    static const std::unordered_map<uint32_t,int> order={{9128,1},{9147,2},{9182,3},{9144,4},{9111,5},{9120,6},{9156,7},{9181,8}};
    std::sort(entries.begin(),entries.end(),[](const auto& x,const auto& y){
        const auto a=order.find(x.id),b=order.find(y.id);
        return (a==order.end()?99:a->second)<(b==order.end()?99:b->second);
    });
}
static void PollLiveClears(bool manual=false){
    namespace A=AlterEgo::AutoRefreshPolicy;
    const auto sample=LH::HasCapability(GWL_CAP_ACHIEVEMENTS)?LH::CurrentGameplay():std::nullopt;
    if(!sample)return;
    uint64_t ticket=0;
    const bool canAcquire=LH::CanAcquire(GWL_CAP_ACHIEVEMENTS);
    {
        std::lock_guard<std::mutex> lock(g_ClearsMutex);
        if(sample->address.account!=g_ClearsCacheAccount)return;
        if(manual)g_LiveClearDemand.RequestManual(sample->wire);
        manual=g_LiveClearDemand.Manual(sample->wire);
        if(!manual&&!A::LiveIncluded(A::Dataset::Clears))return;
        ticket=g_LiveClearDemand.Begin();
        if(g_LiveClearAccount!=sample->address.account||g_LiveClearCredential!=sample->address.credentialGeneration){
            g_LiveClearCategories={};g_LiveClearCadence={};
            g_LiveClearAccount=sample->address.account;g_LiveClearCredential=sample->address.credentialGeneration;
        }
        if(!canAcquire||g_LiveClearPending||!g_LiveClearCadence.Claim(sample->wire,manual,std::chrono::steady_clock::now()))return;
        g_LiveClearDemand.ConsumeManual();g_LiveClearPending=true;g_LiveClearPendingDemand=ticket;g_LiveClearPendingCategories.fill(true);
    }
    const auto finish=[] {std::lock_guard<std::mutex> lock(g_ClearsMutex);g_LiveClearPending=false;g_LiveClearPendingCategories={};};
    try{
        AlterEgo::Background::Workers().Launch([sample=*sample,ticket,manual,finish,authorization=A::Admission{}]{
            const auto run=[&]{
                const auto owner=AlterEgo::NativeAccounts::FindLinked(sample.address.account);
                if(owner.generation!=sample.address.credentialGeneration)return;
                const auto current=[&]()->std::optional<GWL_Context>{
                    if(!manual&&!A::LiveIncluded(A::Dataset::Clears))return {};
                    const auto fresh=LH::CurrentGameplay();
                    std::lock_guard<std::mutex> lock(g_ClearsMutex);
                    if(!fresh||!g_LiveClearDemand.Current(ticket)||g_ClearsCacheAccount!=sample.address.account||
                       !gwl_contract::same_context(fresh->wire,sample.wire))return {};
                    return fresh->wire;
                };
                for(size_t i=0;i<LC::Categories.size();++i){
                    AlterEgo::Background::Checkpoint();
                    struct RetireCategory{
                        size_t index;
                        ~RetireCategory(){std::lock_guard<std::mutex> lock(g_ClearsMutex);g_LiveClearPendingCategories[index]=false;}
                    } retire{i};
                    if(!current())return;
                    const auto request=LH::NewGameplayRequest(sample);if(!request)return;
                    const auto stamp=AlterEgo::Cache::ObservationTime();
                    const auto epoch=ClearEpoch(i,stamp/1000000);
                    if(!ClearsReset::GracePassed(epoch,stamp/1000000))continue;
                    const GWL_AchievementQuery query{sizeof(GWL_AchievementQuery),LC::Categories[i],0,GWL_MAX_ACHIEVEMENT_PAGE};
                    const auto reply=LH::ReadAchievements(*request,query,current);
                    const auto received=std::chrono::steady_clock::now();
                    if(AlterEgo::Live::CaptureDeferred(reply)){
                        std::lock_guard<std::mutex> lock(g_ClearsMutex);
                        if(g_LiveClearDemand.Current(ticket)){
                            g_LiveClearCadence.Deferred(request->context,received);
                            if(manual)g_LiveClearDemand.RequestManual(request->context);
                        }
                        return;
                    }
                    if(reply.disposition!=AlterEgo::Live::ReadDisposition::Accepted)continue;
                    using Admission=AlterEgo::Live::FailurePolicy::HostAdmission;
                    std::vector<uint32_t> ids;
                    const bool admitted=AlterEgo::NativeAccounts::CommitIfCharacterCurrent(owner,sample.address,[&]{
                        if(!current())return false;
                        std::lock_guard<std::mutex> lock(g_ClearsMutex);
                        if(!g_LiveClearDemand.Current(ticket)||g_ClearsCacheAccount!=sample.address.account||
                           ClearEpoch(i,std::time(nullptr))!=epoch)return false;
                        auto& cat=g_LiveClearCategories[i];
                        if(!cat.Accept(reply.rows.front(),reply.status,epoch,stamp))return false;
                        for(const auto& [id,row]:cat.rows){(void)row;ids.push_back(id);}
                        g_LiveClearCadence.Accepted(request->context,stamp,received);
                        return true;
                    });
                    const auto& page=reply.rows.front();
                    const bool noFacts=reply.status==GWL_PARTIAL&&std::none_of(page.rows,page.rows+page.count,
                        [](const auto& row){return row.position_state==GWL_SLOT_OCCUPIED;});
                    LH::ReportAdmission(GWL_CAP_ACHIEVEMENTS,*request,admitted?Admission::Admitted:noFacts?Admission::NoFacts:Admission::Withheld);
                    if(!admitted)continue;
                    // Public metadata is not a precondition of native evidence.
                    // Read cached definitions and queue missing metadata without
                    // joining HTTP; the other native categories remain independent.
                    auto definitions=ResolveLiveDefinitions(ids,manual||authorization.Allows(A::Dataset::PublicCatalog),manual);
                    if(!current())return;
                    std::lock_guard<std::mutex> lock(g_ClearsMutex);
                    if(!g_LiveClearDemand.Current(ticket)||ClearEpoch(i,std::time(nullptr))!=epoch||
                        g_ClearsCacheAccount!=sample.address.account)continue;
                    for(auto& e:definitions){
                        if(i==0)e.tier=ParseFractalTier(e.name);
                        g_LiveClearCategories[i].definitions[e.id]=std::move(e);
                    }
                }
            };
            run();finish();
        },finish);
    }catch(...){finish();}
}
static bool ClearSectionProjectedLocked(size_t section,std::vector<ClearEntry>& entries,int64_t now,int64_t& displayStamp){
    if(!ClearLiveEligibleLocked(section,now))return false;
    const auto& cat=g_LiveClearCategories[std::min(section,size_t(2))];
    const auto apiStamp=g_ClearApiObservedUs[section];
    const bool apiQualified=AlterEgo::SectionRefresh::VerifiedPeriod(g_ClearsSectionSuccess[section],now,
        ClearEpoch(section,now)+ClearsReset::kResetBufferSeconds);
    const auto prior=entries;
    const bool useMembership=cat.membership.stamp&&
        AlterEgo::RefreshEngine::PreferInGame(cat.membership.stamp,g_ClearApiMembershipUs[section]);
    if(useMembership){
        entries.clear();
        for(auto id:cat.membership.value){
            const auto it=cat.definitions.find(id);
            if(!LC::InSection(section,id))continue;
            if(it==cat.definitions.end()&&section>=2)continue;
            if(it!=cat.definitions.end()&&!LC::Rendered(section,it->second))continue;
            ClearEntry e;
            if(it!=cat.definitions.end())e=it->second;
            else{e.id=id;e.name="Achievement "+std::to_string(id);}

            if(const auto old=std::find_if(prior.begin(),prior.end(),[&](const auto& x){return x.id==id;});old!=prior.end()&&apiQualified){
                e.done=old->done;e.current=old->current;
                if(e.bitNames==old->bitNames)e.bitDone=old->bitDone;
            }
            entries.push_back(std::move(e));
        }
        if(section==2)SortClearWings(entries);
    }
    bool complete=useMembership?(section<2||LC::MetadataComplete(cat,section)):apiQualified,any=useMembership;
    for(auto& e:entries){
        const bool apiKnown=apiQualified&&std::any_of(prior.begin(),prior.end(),[&](const auto& old){
            return old.id==e.id&&(section<2||old.bitNames==e.bitNames);
        });
        auto row=cat.rows.find(e.id);
        const bool known=row==cat.rows.end()?apiKnown:LC::Overlay(e,row->second,apiStamp,apiKnown,section);
        e.completionKnown=known;
        complete=complete&&known;
        if(row!=cat.rows.end()&&known)any=true;
    }
    if(complete){displayStamp=std::max<int64_t>(g_ClearsSectionSuccess[section],cat.membership.stamp/1000000);}
    else if(any)displayStamp=0;
    return any;
}
static bool ClearSectionCompleteLocked(size_t i){
    const bool apiComplete=i==0?AlterEgo::SectionRefresh::ClearsDone(g_DailyFractals):
        i==1?AlterEgo::SectionRefresh::ClearsDone(g_DailyBounties):
        i==2?AlterEgo::SectionRefresh::ClearsDone(g_WeeklyWings):g_WeeklyStrikes.id!=0&&g_WeeklyStrikes.done;
    if(!apiComplete||!ClearLiveEligibleLocked(i,std::time(nullptr)))return apiComplete;
    // A newer selected native negative must not permanently stop the
    // ordinary API scheduler just because its own older snapshot was done.
    auto rows=i==0?g_DailyFractals:i==1?g_DailyBounties:i==2?g_WeeklyWings:std::vector<ClearEntry>{g_WeeklyStrikes};
    int64_t stamp=g_ClearsSectionSuccess[i];
    if(!ClearSectionProjectedLocked(i,rows,std::time(nullptr),stamp))return apiComplete;
    return stamp>0&&AlterEgo::SectionRefresh::ClearsDone(rows);
}
static AlterEgo::RefreshStatus::Scope InspectClearSectionLocked(size_t i,int64_t now,long long tick,bool inspectShared=true,bool includeDefinitionRetry=true){
    namespace F=AlterEgo::RefreshEngine;
    const auto wall=std::chrono::system_clock::from_time_t(static_cast<std::time_t>(now));
    const auto reset=ResetEpoch(i<2?CalcLastDailyReset(wall):CalcLastWeeklyReset(wall));
    const auto& defs=g_ClearsSectionRetry[i];const auto& progress=g_ClearsProgressRetry[i];
    const bool missing=ClearDefinitionsMissing(i);
    const auto readyAt=reset+ClearsReset::kResetBufferSeconds;
    auto out=AlterEgo::SectionRefresh::Inspect(g_ClearsSectionSuccess[i],now,F::ObjectiveSeconds(),
        F::Offset(g_ClearsCacheAccount+"/achievements"),readyAt,readyAt,
        !missing&&ClearSectionCompleteLocked(i),missing||(includeDefinitionRetry&&defs.at!=0)||progress.at!=0,
        std::max(includeDefinitionRetry?defs.Remaining(tick):int64_t(0),progress.Remaining(tick)),
        AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::Clears));
    if(ClearLiveCoveredLocked(i,now)){
        const auto& cat=g_LiveClearCategories[std::min(i,size_t(2))];
        const auto stamp=LC::CoverageStamp(cat,i,now);
        return AlterEgo::RefreshStatus::Observed(*stamp/1000000,false,out.automatic);
    }
    // Ordinary progress uses the existing shared broker's eligibility. Local
    // rollover/definition retries stay independently owned; do not bypass them.
    if(inspectShared&&!missing&&!out.periodComplete&&(!includeDefinitionRetry||defs.at==0)&&progress.at==0&&now>=readyAt){
        const auto shared=AlterEgo::NativeProgress::InspectAchievementEligibility(
            g_ClearsCacheAccount,out.success,F::ObjectiveSeconds(),readyAt,now);
        out.eligibility=shared.value_or(F::Eligibility{F::WaitReason::Current,0,false});
    }
    return AlterEgo::RefreshStatus::DeferAutomaticForLive(std::move(out),ClearLivePendingLocked(i));
}
static bool ClearsProgressDueLocked(int64_t now,long long tick){
    for(size_t i=0;i<4;++i){
        const auto scope=InspectClearSectionLocked(i,now,tick,true,false);
        if(!scope.periodComplete&&!ClearDefinitionsMissing(i)&&g_ClearsProgressRetry[i].Ready(tick)&&
           scope.eligibility.due)return true;
    }
    return false;
}
// Query incomplete sections only when opportunistically refreshing.
// Manual Refresh and reset fetching continue querying every achievement.
static void SendClearsAchQuery(bool skipCompletedSections,bool manual,
    const AlterEgo::NativeAccounts::LinkedAccount* owner,
    std::shared_ptr<const AlterEgo::Cache::AchievementSnapshot> verified) {
    if (!APIDefs || g_ClearsCompletionInFlight.load()) return;
    const std::string acctName=owner?owner->id:GetEffectiveAccountName();
    const auto credential=owner?*owner:AlterEgo::NativeAccounts::FindLinked(acctName);
    std::vector<uint32_t> allIds;
    std::array<bool,4> requestedSections{};
    std::array<int64_t,4> epochs{};
    bool force=manual;
    int64_t minimumEpoch=0;
    uint64_t generation=0;
    {
        std::lock_guard<std::mutex> lock(g_ClearsMutex);
        if(acctName.empty() || acctName!=g_ClearsCacheAccount||g_ClearsCompletionInFlight||g_ClearsFetching)return;
        const auto now=std::chrono::system_clock::now();
        const int64_t daily=ResetEpoch(CalcLastDailyReset(now)),weekly=ResetEpoch(CalcLastWeeklyReset(now));
        for(size_t i=0;i<4;++i){
            const auto reset=i<2?daily:weekly;epochs[i]=reset;
            if(ClearDefinitionsMissing(i)||!ClearsReset::GracePassed(reset,ResetEpoch(now))||
               !g_ClearsProgressRetry[i].Ready(NowMs(),manual))continue;
            if(!manual&&(ClearLiveCoveredLocked(i,ResetEpoch(now))||ClearLivePendingLocked(i)))continue;
            requestedSections[i]=!skipCompletedSections||InspectClearSectionLocked(i,ResetEpoch(now),NowMs(),false,false).eligibility.due;
            if(!requestedSections[i])continue;
            minimumEpoch=std::max(minimumEpoch,reset+ClearsReset::kResetBufferSeconds);
            if(i>=2&&g_ClearsProgressRetry[i].reason=="Rollover unverified: API returned matching prior weekly progress")force=true;
            if(i==0)for(const auto& e:g_DailyFractals)allIds.push_back(e.id);
            if(i==1)for(const auto& e:g_DailyBounties)allIds.push_back(e.id);
            if(i==2)for(const auto& e:g_WeeklyWings)allIds.push_back(e.id);
            if(i==3)allIds.push_back(g_WeeklyStrikes.id);
        }
        if(allIds.empty()){
            // A definition follow-through retired by independent coverage is
            // neutral, not a lingering retrieval/failure message.
            if(g_ClearsStatusMsg=="Querying completion...")g_ClearsStatusMsg.clear();
            return;
        }
        g_ClearsCompletionInFlight = true;
        generation=++g_ClearsGeneration;
        g_ClearsStatusMsg = skipCompletedSections
            ? "Refreshing incomplete sections..." : "Querying completion...";
    }

    AlterEgo::Background::Workers().Launch([acctName,credential,allIds,generation,force,minimumEpoch,requestedSections,epochs,verified,manual,authorization=AlterEgo::AutoRefreshPolicy::Admission{}]{
        const AlterEgo::AutoRefreshPolicy::Dispatch dispatch(authorization,manual,AlterEgo::AutoRefreshPolicy::Dataset::Clears);
        const auto cancelled=[&]{return generation!=g_ClearsGeneration.load()||!g_ClearsCompletionInFlight.load()||!AlterEgo::NativeAccounts::Current(credential);};
        const auto needed=[&]{
            if(manual||verified)return true;
            std::lock_guard<std::mutex> lock(g_ClearsMutex);
            if(generation!=g_ClearsGeneration||acctName!=g_ClearsCacheAccount)return false;
            const auto now=std::time(nullptr);
            for(size_t i=0;i<4;++i)if(requestedSections[i]&&!ClearLiveCoveredLocked(i,now)&&!ClearLivePendingLocked(i))return true;
            return false;
        };
        const AlterEgo::AutoRefreshPolicy::BeforeSend remainder(needed);
        if(!needed()){
            std::lock_guard<std::mutex> lock(g_ClearsMutex);
            if(generation==g_ClearsGeneration){g_ClearsCompletionInFlight=false;g_ClearsStatusMsg.clear();}
            return;
        }
        auto result=verified?AlterEgo::NativeProgress::AchievementResult{200,{},verified}:
            AlterEgo::NativeProgress::FetchAchievements(AlterEgo::GW2API::GetDataDirectory(),credential,force,AlterEgo::RefreshEngine::ObjectiveSeconds(),minimumEpoch,cancelled);
        AlterEgo::Background::Checkpoint();
        const bool accepted=AlterEgo::NativeAccounts::CommitIfCurrent(credential,[&]{
        std::lock_guard<std::mutex> saving(g_ClearsSaveMutex);
        nlohmann::json snapshot;
        {
            std::lock_guard<std::mutex> lock(g_ClearsMutex);
            if(generation!=g_ClearsGeneration||!g_ClearsCompletionInFlight||acctName!=g_ClearsCacheAccount)return true;
            g_ClearsCompletionInFlight=false;g_ClearsFetching=false;
            if(remainder.Retired()||result.deferred){g_ClearsStatusMsg.clear();return true;}
            if(!result.snapshot){
                g_ClearsStatusMsg=result.error;
                for(size_t i=0;i<4;++i)if(requestedSections[i]){
                    auto& retry=g_ClearsProgressRetry[i];retry.Fail(NowMs(),result.error.empty()?"Progress refresh failed":result.error);
                    // Match the shared account broker's ordinary error cooldown.
                    retry.at=NowMs()+AlterEgo::RefreshEngine::FailureSeconds*1000;
                }
                UpdateClearsRetryLocked();return true;
            }
            const std::set<uint32_t> requested(allIds.begin(),allIds.end());
            auto apply=[&](ClearEntry& e){
                if(!requested.count(e.id))return;
                auto it=result.snapshot->entries.find(e.id);
                e.bitDone.assign(e.bitNames.size(),false);
                if(it==result.snapshot->entries.end()){e.done=false;e.current=0;return;}
                const auto& p=it->second;e.done=p.done;e.current=p.current;if(p.max>0)e.max=p.max;
                if(p.done&&e.max>0&&e.current>=e.max)e.bitDone.assign(e.bitNames.size(),true);
                else for(auto bit:p.completed_bits)if(bit<e.bitDone.size())e.bitDone[bit]=true;
            };
            const auto wall=std::chrono::system_clock::now();
            const auto currentEpoch=[&](size_t i){return ResetEpoch(i<2?CalcLastDailyReset(wall):CalcLastWeeklyReset(wall));};
            const auto qualified=[&](size_t i){return requestedSections[i]&&epochs[i]==currentEpoch(i)&&
                result.snapshot->observedUs/1000000>=epochs[i]+ClearsReset::kResetBufferSeconds&&
                result.snapshot->fetchedAt>=epochs[i]+ClearsReset::kResetBufferSeconds;};
            // Independent proof must come from this same verified full payload,
            // not a public definition, a different observation, or elapsed time.
            bool weeklyEvidence=false;
            for(size_t i=2;i<4;++i)if(qualified(i)){
                auto next=i==2?g_WeeklyWings:std::vector<ClearEntry>{g_WeeklyStrikes};
                for(auto& e:next)apply(e);
                weeklyEvidence=weeklyEvidence||ClearsReset::ClearResetEvidence(g_ClearsPriorWeekly[i-2],next);
            }
            auto applySection=[&](size_t section,std::vector<ClearEntry>& rows){
                if(!requestedSections[section]||rows.empty())return;
                if(!qualified(section)){
                    g_ClearsProgressRetry[section].Fail(NowMs(),"Observation outside current reset epoch");return;
                }
                auto next=rows;
                for(auto& e:next){if(!requested.count(e.id))return;apply(e);}
                if(section>=2&&ClearsReset::HoldClearProgress(g_ClearsPriorWeekly[section-2],next,weeklyEvidence)){
                    g_ClearsProgressRetry[section].Fail(NowMs(),"Rollover unverified: API returned matching prior weekly progress");
                    return;
                }
                rows=std::move(next);g_ClearsSectionSuccess[section]=result.snapshot->fetchedAt;g_ClearApiObservedUs[section]=result.snapshot->observedUs;
                g_ClearsProgressRetry[section].Reset();
                if(section>=2)g_ClearsPriorWeekly[section-2].clear();
            };
            applySection(0,g_DailyFractals);applySection(1,g_DailyBounties);
            applySection(2,g_WeeklyWings);
            if(g_WeeklyStrikes.id){std::vector<ClearEntry> strikes{g_WeeklyStrikes};applySection(3,strikes);g_WeeklyStrikes=std::move(strikes.front());}
            UpdateClearsRetryLocked();
            g_ClearsFetched=std::any_of(g_ClearsSectionSuccess.begin(),g_ClearsSectionSuccess.end(),[](auto stamp){return stamp>0;});
            g_ClearsStatusMsg.clear();g_ClearsLastSuccessTime=result.snapshot->fetchedAt;
            g_LastClearsCompletionQuery=std::chrono::steady_clock::now();g_ClearsSuccessUntil=g_LastClearsCompletionQuery+std::chrono::seconds(4);
            snapshot=CaptureClearsCacheLocked();
        }
        if(!PersistClearsCache(acctName,snapshot)){
            std::lock_guard<std::mutex> lock(g_ClearsMutex);
            if(generation==g_ClearsGeneration&&acctName==g_ClearsCacheAccount)g_ClearsStatusMsg="Completion retrieved; cache write failed.";
        }
        return true;
        });
        if(!accepted){
            std::lock_guard<std::mutex> lock(g_ClearsMutex);
            if(generation==g_ClearsGeneration&&acctName==g_ClearsCacheAccount){g_ClearsCompletionInFlight=false;g_ClearsStatusMsg="Account changed; refresh again.";}
        }
    },[generation]{std::lock_guard<std::mutex> lock(g_ClearsMutex);if(generation==g_ClearsGeneration){g_ClearsCompletionInFlight=false;g_ClearsStatusMsg="Completion refresh cancelled";}});
}

// =========================================================================
// Clears - Wizard's Vault fetch and response
// =========================================================================
static const char* VaultSectionName(uint8_t type) {
    static const char* names[] = {"daily", "weekly", "special"};
    return type < 3 ? names[type] : "unknown";
}
static void AdoptVaultPeriodLocked(uint8_t type,VaultPeriod period,int64_t stamp){
            if(type==0){g_VaultDaily=std::move(period);g_VaultDailyRolloverPending=false;g_VaultPriorDaily={};}
            else if(type==1){g_VaultWeekly=std::move(period);g_VaultWeeklyRolloverPending=false;g_VaultPriorWeekly={};}
            else {g_VaultSpecial=std::move(period);g_VaultSpecialRolloverPending=false;g_VaultPriorSpecial={};g_VaultSpecialResetEpoch=0;}
            g_VaultSectionRetry[type].Reset();
            g_VaultApiAccess.Verified(type);
            g_VaultSectionSuccess[type]=static_cast<std::time_t>(stamp);
}
static void ApplyVaultSection(uint8_t type,const std::string& account,uint64_t generation,int status,VaultPeriod period,std::string error={},bool abandoned=false);
static AlterEgo::NativeAccounts::Result ReadVaultPeriod(uint8_t type,
        const AlterEgo::NativeAccounts::LinkedAccount& credential,
        const Skinventory::HttpClient::Cancellation& cancelled,VaultPeriod& period){
        const auto path=std::string("/v2/account/wizardsvault/")+VaultSectionName(type);
        auto r=AlterEgo::NativeAccounts::Request(credential,ClearsReset::FreshPath(path,ClearsReset::RequestToken()),{"progression"},ClearsReset::NoCacheHeaders,false,cancelled);
        // Authenticated Vault has no documented alternate bulk route. Preserve
        // the canonical route if the service rejects an extra query parameter.
        if(r.status==400||r.status==404)
            r=AlterEgo::NativeAccounts::Request(credential,path,{"progression"},ClearsReset::NoCacheHeaders,false,cancelled);
        if(r.timedOut)r.error="Request timed out";
        if(r){try{period=AlterEgo::NativeProgress::ParseVault(r.data,type==2);period.apiObservedUs=r.observedUs;}
            catch(...){r.status=0;r.error="Invalid Vault objective response";}}
        return r;
}
static void RequestVaultSection(uint8_t type,const std::string& account,const AlterEgo::NativeAccounts::LinkedAccount& credential,uint64_t generation,bool manual){
    AlterEgo::Background::Workers().Launch([type,account,credential,generation,manual,authorization=AlterEgo::AutoRefreshPolicy::Admission{}]{
        const AlterEgo::AutoRefreshPolicy::Dispatch dispatch(authorization,manual,AlterEgo::AutoRefreshPolicy::Dataset::Vault);
        AlterEgo::ApiActivity::ReasonScope reason(manual?AlterEgo::ApiActivity::Reason::Manual:AlterEgo::ApiActivity::Reason::Objective);
        const auto cancelled=[&]{return generation!=g_VaultGeneration.load()||!g_VaultFetching.load()||!AlterEgo::NativeAccounts::Current(credential);};
        VaultPeriod period;
        auto r=ReadVaultPeriod(type,credential,cancelled,period);
        if(!AlterEgo::NativeAccounts::CommitIfCurrent(credential,[&]{
            ApplyVaultSection(type,account,generation,r.status,std::move(period),r.error,!AlterEgo::AutoRefreshPolicy::Dispatch::Allowed());return true;
        }))ApplyVaultSection(type,account,generation,0,{},"Account changed or cancelled");
    },[type,account,generation]{ApplyVaultSection(type,account,generation,0,{});});
}

// Start one asynchronous batch; each response is delivered separately later.
// Previous successful data and its timestamp remain valid while refreshing.
static void RefreshVaultSeason(bool manual){
    // Public season metadata is independent from account objective progress.
    bool fetchSeason=false;
    {
        std::lock_guard<std::mutex> lock(g_ClearsMutex);
        const auto now=static_cast<int64_t>(std::time(nullptr));
        const auto end=std::chrono::system_clock::to_time_t(g_PublicVaultSeasonEnd);
        if(g_PublicVaultSeasonEnd!=std::chrono::system_clock::time_point{})g_VaultSeasonEnd=g_PublicVaultSeasonEnd;
        fetchSeason=!g_PublicVaultSeasonPending&&AlterEgo::RefreshEngine::Due(
            g_PublicVaultSeasonSuccess,g_PublicVaultSeasonAttempt,now,AlterEgo::RefreshEngine::SeasonSeconds,
            manual,end>0&&now>=end?end:0);
        if(fetchSeason){g_PublicVaultSeasonPending=true;g_PublicVaultSeasonAttempt=now;}
    }
    if(fetchSeason)AlterEgo::Background::Workers().Launch([manual,authorization=AlterEgo::AutoRefreshPolicy::Admission{}]{
        const AlterEgo::AutoRefreshPolicy::Dispatch dispatch(authorization,manual,AlterEgo::AutoRefreshPolicy::Dataset::Vault);
        AlterEgo::ApiActivity::ReasonScope reason(manual?AlterEgo::ApiActivity::Reason::Manual:AlterEgo::ApiActivity::Reason::Objective);
        const auto root=AlterEgo::GW2API::GetDataDirectory();
        const auto apply=[](const AlterEgo::Cache::VaultSeasonSnapshot& season){
            const auto tp=std::chrono::system_clock::from_time_t(static_cast<std::time_t>(season.end));
            std::lock_guard<std::mutex> saving(g_VaultSaveMutex);
            std::string account;
            nlohmann::json snapshot;
            {
            std::lock_guard<std::mutex> lock(g_ClearsMutex);
            if(season.verifiedAt<g_PublicVaultSeasonSuccess)return;
            const auto previous=g_VaultSeasonEnd;
            // A changed verified deadline fences an in-flight Special response,
            // even when metadata arrives before the old deadline expires.
            if(previous!=tp)++g_VaultSeasonRevision;
            if(previous!=std::chrono::system_clock::time_point{}&&previous<=std::chrono::system_clock::now()&&previous!=tp){
                if(!g_VaultSpecialRolloverPending){g_VaultPriorSpecial=g_VaultSpecial;g_VaultSpecialResetEpoch=ResetEpoch(previous);}
                g_VaultSpecialRolloverPending=true;g_VaultSectionRetry[2].ResetVaultPeriod(NowMs());
                g_VaultSpecial={};g_VaultSectionSuccess[2]=0;
                UpdateVaultFreshness();
            }
            g_PublicVaultSeasonEnd=tp;g_PublicVaultSeasonSuccess=season.verifiedAt;
            g_VaultSeasonEnd=tp;
            account=g_VaultCacheAccount;
            snapshot=CaptureVaultCacheLocked();
            }
            if(!account.empty())(void)PersistVaultCache(account,snapshot);
        };
        const auto finish=[](bool success){
            std::lock_guard<std::mutex> lock(g_ClearsMutex);
            g_PublicVaultSeasonPending=false;
            if(success)g_PublicVaultSeasonAttempt=0;
        };
        // Disk work stays on the owned worker. The account Vault projection
        // is not proof of the public season's verification time.
        try{
            const auto cached=AlterEgo::Cache::ReadVaultSeason(root);
            const auto now=static_cast<int64_t>(std::time(nullptr));
            if(cached&&cached->verifiedAt<=now&&cached->end>now){
                apply(*cached);
                if(!manual&&!AlterEgo::RefreshEngine::Due(cached->verifiedAt,0,now,AlterEgo::RefreshEngine::SeasonSeconds)){
                    finish(true);return;
                }
            }
        }catch(...){/* Preserve in-memory metadata; attempt a verified refresh. */}
        auto r=AlterEgo::ArenaNet::Get(ClearsReset::FreshPath("/v2/wizardsvault",ClearsReset::RequestToken()),{},ClearsReset::NoCacheHeaders);
        if(r.status_code==400||r.status_code==404)r=AlterEgo::ArenaNet::Get("/v2/wizardsvault",{},ClearsReset::NoCacheHeaders);
        AlterEgo::Background::Checkpoint();
        std::chrono::system_clock::time_point tp{};
        if(r.status_code==200)try{tp=ParseISO8601(AlterEgo::Untrusted::Parse(r.body,AlterEgo::Untrusted::PublicApi).at("end").get<std::string>());}catch(...){}
        const AlterEgo::Cache::VaultSeasonSnapshot next{
            static_cast<int64_t>(std::time(nullptr)),
            static_cast<int64_t>(std::chrono::system_clock::to_time_t(tp))};
        bool saved=false;
        try{saved=AlterEgo::Cache::WriteVaultSeason(root,next);}catch(...){}
        if(!saved){finish(false);return;}
        apply(next);finish(true);
    },[]{std::lock_guard<std::mutex> lock(g_ClearsMutex);g_PublicVaultSeasonPending=false;
        if(AlterEgo::Background::Workers().Stopping())g_PublicVaultSeasonAttempt=0;});
}

static void FetchVaultData(bool skipClaimedSections) {
    // Covers entry, alarms, rollover and ordinary visible demand.
    if(skipClaimedSections){
        PollLiveVault();
        if(!AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::Vault))return;
    }
    RefreshVaultSeason(!skipClaimedSections);
    if (!APIDefs || g_VaultFetching.load()) return;
    const std::string account = GetEffectiveAccountName();
    const auto credential=AlterEgo::NativeAccounts::FindLinked(account);
    uint64_t generation=0;
    std::array<bool, 3> request = {true, true, true};
    {
        std::lock_guard<std::mutex> lock(g_ClearsMutex);
        if (g_VaultFetching.load() || account.empty() || account!=g_VaultCacheAccount) return;
        // A section is skippable only when all awards are CLAIMED, and the
        // current period hasn't been invalidated by a reset. Never use an
        // unknown/expired season end to suppress a new Special season.
        const auto now=std::time(nullptr);
        const auto seasonEnd=std::chrono::system_clock::to_time_t(g_VaultSeasonEnd);
        const bool expired=seasonEnd>0&&now>=seasonEnd;
        if(expired&&!g_VaultSpecialRolloverPending){
            g_VaultPriorSpecial=g_VaultSpecial;g_VaultSpecialResetEpoch=seasonEnd;
            g_VaultSpecialRolloverPending=true;g_VaultSectionRetry[2].ResetVaultPeriod(NowMs());
            g_VaultSpecial={};g_VaultSectionSuccess[2]=0;++g_VaultSeasonRevision;UpdateVaultFreshness();
        }
        const auto tick=NowMs();
        for(uint8_t i=0;i<3;++i)
            request[i]=InspectVaultSectionLocked(i,now,tick,!skipClaimedSections).eligibility.due;
        if (!request[0] && !request[1] && !request[2]) return;
        generation=++g_VaultGeneration;
        g_VaultRequestCredential=credential;
        g_VaultRetryIntent.manual=!skipClaimedSections;
        g_VaultRequestSeasonRevision=g_VaultSeasonRevision;
        g_VaultFetching = true;
        g_VaultInitialAttempted = true;
        g_VaultLastAttemptFailed = false;
        g_VaultBatchFailed=false;
        g_VaultStatusMessage = skipClaimedSections
            ? "Refreshing unclaimed Vault sections..." : "Fetching Vault objectives (0/3)...";
        const auto wall=std::chrono::system_clock::from_time_t(now);
        g_VaultRequestEpochs={ResetEpoch(CalcLastDailyReset(wall)),ResetEpoch(CalcLastWeeklyReset(wall))};
        g_VaultRequestAccount = account;
        g_VaultRetryAtMs = 0;
        for (int i = 0; i < 3; ++i) {
            g_VaultResponsesOK[i] = !request[i];
            g_VaultTerminal[i]=!request[i];
            g_VaultRetryNeeded[i] = false;
            g_VaultRetryAttempts[i] = 0;
        }
    }

    for (uint8_t type = 0; type < 3; ++type) {
        if (!g_VaultFetching.load()) break;
        if (request[type]) RequestVaultSection(type,account,credential,generation,!skipClaimedSections);
    }


}

static void ApplyVaultSection(uint8_t type,const std::string& account,uint64_t generation,int status,VaultPeriod period,std::string error,bool abandoned){
    // API admission is source-specific; Live membership is reconciled only
    // in the display projection. The caller owns the credential gate.
    std::lock_guard<std::mutex> saving(g_VaultSaveMutex);
    nlohmann::json snapshot;
    bool save=false;
    {
        std::lock_guard<std::mutex> lock(g_ClearsMutex);
        if(type>2||generation!=g_VaultGeneration||!g_VaultFetching.load()||
            account!=g_VaultRequestAccount||account!=g_VaultCacheAccount||g_VaultTerminal[type])return;
        if(abandoned||AlterEgo::Background::Workers().Stopping()){
            g_VaultTerminal[type]=true;g_VaultRetryNeeded[type]=false;
            if(std::all_of(std::begin(g_VaultTerminal),std::end(g_VaultTerminal),[](bool x){return x;}))g_VaultFetching=false;
            return;
        }
        // One wall snapshot after acquiring the owner locks; never resample
        // for rollover age or the committed observation timestamp.
        const auto wall=std::chrono::system_clock::now();
        const auto admission=ClearsReset::AdmitVaultResponse(type,status,ResetEpoch(wall),
            g_VaultRequestEpochs,{ResetEpoch(CalcLastDailyReset(wall)),ResetEpoch(CalcLastWeeklyReset(wall))},
            g_VaultRequestSeasonRevision,g_VaultSeasonRevision,ResetEpoch(g_VaultSeasonEnd),g_VaultSpecialResetEpoch);
        status=admission.status;
        if(admission.periodError)error=admission.periodError;
        if(status==429&&++g_VaultRetryAttempts[type]<=3){
            g_VaultRetryNeeded[type]=true;
            g_VaultRetryAtMs=std::max(g_VaultRetryAtMs,NowMs()+5000LL);
            g_VaultStatusMessage=std::string("ArenaNet rate limited - retrying ")+VaultSectionName(type);
            return;
        }
        g_VaultTerminal[type]=true;g_VaultRetryNeeded[type]=false;
        const auto& prior=type==0?g_VaultPriorDaily:type==1?g_VaultPriorWeekly:g_VaultPriorSpecial;
        const bool held=admission.Successful()&&VaultRolloverPending(type)&&
            ClearsReset::HoldVault(prior,period,admission.Elapsed(),g_VaultSectionRetry[type].failures,type==2);
        if(admission.Successful()&&!held){
            AdoptVaultPeriodLocked(type,std::move(period),admission.now);
            g_VaultResponsesOK[type]=true;UpdateVaultFreshness();save=true;
        }else{
            g_VaultBatchFailed=true;
            g_VaultApiAccess.Failed(type,status);
            const std::string why=held?"Rollover unverified: API returned unchanged prior period":
                !error.empty()?error:status>0?"HTTP "+std::to_string(status):"Refresh failed";
            g_VaultSectionRetry[type].FailVault(NowMs(),admission,why);
            g_VaultStatusMessage=std::string(VaultSectionName(type))+": "+why;
        }
        int terminal=0;for(bool done:g_VaultTerminal)if(done)++terminal;
        if(terminal==3){
            g_VaultFetching=false;g_VaultRetryAtMs=0;
            g_VaultLastAttemptFailed=g_VaultBatchFailed;
            if(!g_VaultBatchFailed){
                g_VaultStatusMessage="Refresh complete";
                g_VaultSuccessUntil=std::chrono::steady_clock::now()+std::chrono::seconds(4);
            }else{
                g_VaultStatusMessage="Partial refresh; see section status";
            }
        }else if(!g_VaultBatchFailed&&g_VaultRetryAtMs==0){
            g_VaultStatusMessage="Fetching Vault objectives ("+std::to_string(terminal)+"/3)...";
        }
        if(save)snapshot=CaptureVaultCacheLocked();
    }
    if(save&&!PersistVaultCache(account,snapshot)){
        std::lock_guard<std::mutex> lock(g_ClearsMutex);
        if(generation==g_VaultGeneration&&account==g_VaultCacheAccount)g_VaultStatusMessage="Objectives retrieved; cache write failed.";
    }
}

// Fetch all clears data (runs on background thread)
static void FetchClears(bool manual) {
    if(g_ClearsFetching||g_ClearsCompletionInFlight.load()||g_ClearsQueryPending.load())return;
    const auto account=GetEffectiveAccountName();
    if(account.empty())return;
    uint64_t generation=0;
    std::array<bool,4> request{},forcePublic{};
    std::array<int64_t,4> epochs{};
    std::array<std::vector<uint32_t>,2> prior;
    {
        std::lock_guard<std::mutex> lock(g_ClearsMutex);
        if(account!=g_ClearsCacheAccount||g_ClearsFetching||g_ClearsCompletionInFlight||g_ClearsQueryPending)return;
        const auto now=std::chrono::system_clock::now();
        for(size_t i=0;i<request.size();++i){
            const auto reset=ResetEpoch(i<2?CalcLastDailyReset(now):CalcLastWeeklyReset(now));
            epochs[i]=reset;
            forcePublic[i]=manual||g_ClearsSectionRetry[i].at!=0;
            request[i]=(manual||(!ClearLiveCoveredLocked(i,ResetEpoch(now))&&!ClearLivePendingLocked(i)))&&ClearsReset::GracePassed(reset,ResetEpoch(now))&&
                (manual||((ClearDefinitionsMissing(i)||g_ClearsSectionRetry[i].at!=0)&&g_ClearsSectionRetry[i].Ready(NowMs())));
        }
        if(std::none_of(request.begin(),request.end(),[](bool x){return x;}))return;
        prior={g_ClearsPriorDailyFractalIds,g_ClearsPriorDailyBountyIds};
        generation=++g_ClearsGeneration;g_ClearsFetching=true;
        g_ClearsStatusMsg="Fetching achievement data...";
    }
    AlterEgo::Background::Workers().Launch([manual,account,generation,request,forcePublic,epochs,prior,authorization=AlterEgo::AutoRefreshPolicy::Admission{}]{
        const AlterEgo::AutoRefreshPolicy::Dispatch dispatch(authorization,manual,AlterEgo::AutoRefreshPolicy::Dataset::Clears);
        AlterEgo::ApiActivity::ReasonScope reason(manual?AlterEgo::ApiActivity::Reason::Manual:AlterEgo::ApiActivity::Reason::Objective);
        bool any=false;
        auto publish=[&](size_t section,std::vector<ClearEntry> entries,const std::string& error,int64_t observed=0){
            AlterEgo::Background::Checkpoint();
            std::lock_guard<std::mutex> lock(g_ClearsMutex);
            if(generation!=g_ClearsGeneration||account!=g_ClearsCacheAccount||!g_ClearsFetching)return false;
            // Do not publish a response that crossed its actual reset, even
            // before the render-thread grace marker has been advanced.
            const auto now=std::chrono::system_clock::now();
            if(epochs[section]!=ResetEpoch(section<2?CalcLastDailyReset(now):CalcLastWeeklyReset(now)))return true;
            if(!error.empty()){
                g_ClearsSectionRetry[section].Fail(NowMs(),error);
                g_ClearsStatusMsg=std::string(ClearLabels[section])+": "+error;
                UpdateClearsRetryLocked();return true;
            }
            // A successful definition refresh does not verify account progress.
            // Keep already-verified progress for unchanged IDs until the shared
            // authenticated completion response commits.
            auto adopt=[&](std::vector<ClearEntry>& old){
                const bool same=DailyIds(old)==DailyIds(entries);
                if(same)for(auto& e:entries){
                    auto it=std::find_if(old.begin(),old.end(),[&](const auto& v){return v.id==e.id;});
                    if(it!=old.end()){e.done=it->done;e.current=it->current;e.max=it->max;
                        if(e.bitNames==it->bitNames)e.bitDone=it->bitDone;
                        else g_ClearsSectionSuccess[section]=0;}
                }
                if(!same)g_ClearsSectionSuccess[section]=0;
                old=std::move(entries);
            };
            if(section==0){adopt(g_DailyFractals);g_ClearsPriorDailyFractalIds.clear();g_ClearsPriorDailyT4Names.clear();}
            else if(section==1){adopt(g_DailyBounties);g_ClearsPriorDailyBountyIds.clear();}
            else if(section==2)adopt(g_WeeklyWings);
            else{
                auto& e=entries.front();
                if(e.id==g_WeeklyStrikes.id){e.done=g_WeeklyStrikes.done;e.current=g_WeeklyStrikes.current;e.max=g_WeeklyStrikes.max;
                    if(e.bitNames==g_WeeklyStrikes.bitNames)e.bitDone=g_WeeklyStrikes.bitDone;else g_ClearsSectionSuccess[3]=0;}
                else g_ClearsSectionSuccess[3]=0;
                g_WeeklyStrikes=std::move(e);
            }
            g_ClearApiMembershipUs[section]=observed*1000000;g_ClearsSectionRetry[section].Reset();UpdateClearsRetryLocked();any=true;return true;
        };
        const auto needed=[&](size_t i){
            if(manual)return true;
            std::lock_guard<std::mutex> lock(g_ClearsMutex);
            return generation==g_ClearsGeneration&&account==g_ClearsCacheAccount&&
                !ClearLiveCoveredLocked(i,std::time(nullptr))&&!ClearLivePendingLocked(i);
        };
        for(size_t i=0;i<2;++i)if(request[i]&&needed(i)){
            AlterEgo::Background::Checkpoint();
            const AlterEgo::AutoRefreshPolicy::BeforeSend categoryRemainder([&]{return needed(i);});
            const auto result=AcquireClearCategory(i,epochs[i],prior[i],forcePublic[i]);
            if(categoryRemainder.Retired())continue;
            if(!result.category){
                if(!publish(i,{},result.error))return;
                continue;
            }
            const auto& ids=result.category->ids;
            const AlterEgo::AutoRefreshPolicy::BeforeSend detailRemainder([&]{return needed(i);});
            auto entries=FetchAchievementDetails(i,*result.category,ids,forcePublic[i]);
            if(detailRemainder.Retired())continue;
            if(!AlterEgo::Identity::ExactIds(ids,DailyIds(entries))){
                if(!publish(i,{},"Incomplete achievement definitions"))return;continue;
            }
            if(i==0)for(auto& e:entries)e.tier=ParseFractalTier(e.name);
            if(!publish(i,std::move(entries),{},result.category->started))return;
        }
        if((request[2]&&needed(2))||(request[3]&&needed(3))){
            AlterEgo::Background::Checkpoint();
            // Weekly raids and strikes share category 477, but neither
            // depends on the other's detail request succeeding.
            const AlterEgo::AutoRefreshPolicy::BeforeSend categoryRemainder([&]{return (request[2]&&needed(2))||(request[3]&&needed(3));});
            const auto result=AcquireClearCategory(2,epochs[2],{},(request[2]&&forcePublic[2])||(request[3]&&forcePublic[3]));
            for(size_t i=2;i<4&&!categoryRemainder.Retired();++i)if(request[i]&&needed(i)){
                if(!result.category){if(!publish(i,{},"Missing weekly category IDs: "+result.error))return;continue;}
                std::vector<uint32_t> wanted;
                for(auto id:result.category->ids)if((id==ACH_WEEKLY_STRIKES)==(i==3))wanted.push_back(id);
                if(wanted.empty()){if(!publish(i,{},"Missing weekly category IDs"))return;continue;}
                const AlterEgo::AutoRefreshPolicy::BeforeSend detailRemainder([&]{return needed(i);});
                auto entries=FetchAchievementDetails(i,*result.category,wanted,forcePublic[i]);
                if(detailRemainder.Retired())continue;
                if(!AlterEgo::Identity::ExactIds(wanted,DailyIds(entries))){
                    if(!publish(i,{},"Incomplete achievement definitions"))return;continue;
                }
                if(i==2){
                    entries.erase(std::remove_if(entries.begin(),entries.end(),[](const auto& e){return e.bitNames.empty();}),entries.end());
                    SortClearWings(entries);
                }
                if(entries.empty()){if(!publish(i,{},"Missing weekly encounter definitions"))return;continue;}
                if(!publish(i,std::move(entries),{},result.category->started))return;
            }
        }
        std::lock_guard<std::mutex> lock(g_ClearsMutex);
        if(generation!=g_ClearsGeneration||account!=g_ClearsCacheAccount)return;
        g_ClearsFetching=false;
        if(any||(manual&&(!g_DailyFractals.empty()||!g_DailyBounties.empty()||!g_WeeklyWings.empty()||g_WeeklyStrikes.id))){
            g_ClearsPendingManual=manual;g_ClearsQueryPending=true;
            g_ClearsStatusMsg="Querying completion...";
        }else if(g_ClearsStatusMsg=="Fetching achievement data...")g_ClearsStatusMsg.clear();
    },[account,generation,request]{
        std::lock_guard<std::mutex> lock(g_ClearsMutex);
        if(generation!=g_ClearsGeneration||account!=g_ClearsCacheAccount)return;
        g_ClearsFetching=false;
        if(!AlterEgo::Background::Workers().Stopping()){
            for(size_t i=0;i<request.size();++i)if(request[i]&&(ClearDefinitionsMissing(i)||g_ClearsSectionRetry[i].at!=0))
                g_ClearsSectionRetry[i].Fail(NowMs(),"Definition refresh interrupted");
            UpdateClearsRetryLocked();
        }
    });
}

// =========================================================================
// Clears - Persistence
// =========================================================================

// Caller owns g_ClearsMutex and the dataset save lock.
static nlohmann::json CaptureClearsCacheLocked() {

    nlohmann::json j;
    // Store fetch timestamp as seconds since epoch
    auto serializeEntry = [](const ClearEntry& e) -> nlohmann::json {
        nlohmann::json ej;
        ej["id"] = e.id;
        ej["name"] = e.name;
        ej["tier"] = e.tier;
        ej["done"] = e.done;
        ej["current"] = e.current;
        ej["max"] = e.max;
        ej["bitNames"] = e.bitNames;
        std::vector<int> bits;
        for (bool b : e.bitDone) bits.push_back(b ? 1 : 0);
        ej["bitDone"] = bits;
        return ej;
    };

    {
        j["account"]=g_ClearsCacheAccount;
        j["fetch_time"] = (int64_t)g_ClearsLastSuccessTime;

        nlohmann::json fractals = nlohmann::json::array();
        for (const auto& e : g_DailyFractals) fractals.push_back(serializeEntry(e));
        if(g_ClearsSectionSuccess[0]>0&&!fractals.empty()){j["dailyFractals"]=fractals;j["section_stamps"][ClearKeys[0]]=g_ClearsSectionSuccess[0];}

        nlohmann::json bounties = nlohmann::json::array();
        for (const auto& e : g_DailyBounties) bounties.push_back(serializeEntry(e));
        if(g_ClearsSectionSuccess[1]>0&&!bounties.empty()){j["dailyBounties"]=bounties;j["section_stamps"][ClearKeys[1]]=g_ClearsSectionSuccess[1];}

        nlohmann::json wings = nlohmann::json::array();
        for (const auto& e : g_WeeklyWings) wings.push_back(serializeEntry(e));
        if(g_ClearsSectionSuccess[2]>0&&!wings.empty()){j["weeklyWings"]=wings;j["section_stamps"][ClearKeys[2]]=g_ClearsSectionSuccess[2];}

        if(g_ClearsSectionSuccess[3]>0&&g_WeeklyStrikes.id){j["weeklyStrikes"]=serializeEntry(g_WeeklyStrikes);j["section_stamps"][ClearKeys[3]]=g_ClearsSectionSuccess[3];}
    }

    return j;
}
static bool PersistClearsCache(const std::string& account,const nlohmann::json& snapshot){
    return AlterEgo::Cache::WriteClearsSections(AlterEgo::GW2API::GetDataDirectory(),account,snapshot);
}

void LoadClearsCache() {
    const std::string account = GetEffectiveAccountName();
    if (account.empty()) return;
    namespace T=AlterEgo::Database::Timing;
    T::Span elapsed("Clears cache restore",T::persistenceTrace?"Private":nullptr);
    T::TimedLock saving(g_ClearsSaveMutex,"Private","Clears restore ordering wait","Clears restore ordering hold");
    {
        std::lock_guard<std::mutex> lock(g_ClearsMutex);
        g_ClearsCacheAccount=account;
    }
    const auto snapshot=AlterEgo::Cache::ReadCompletion(AlterEgo::GW2API::GetDataDirectory(),
        AlterEgo::Cache::CompletionDataset::Clears,account);
    if(!snapshot)return;

    auto deserializeEntry = [](const nlohmann::json& ej) -> ClearEntry {
        ClearEntry e;
        e.id = ej.value("id", 0u);
        e.name = ej.value("name", "");
        e.tier = ej.value("tier", "");
        e.done = ej.value("done", false);
        e.current = ej.value("current", 0);
        e.max = ej.value("max", 0);
        if (ej.contains("bitNames") && ej["bitNames"].is_array()) {
            for (const auto& bn : ej["bitNames"]) e.bitNames.push_back(bn.get<std::string>());
        }
        if (ej.contains("bitDone") && ej["bitDone"].is_array()) {
            for (const auto& bd : ej["bitDone"]) e.bitDone.push_back(bd.get<int>() != 0);
        }
        return e;
    };

    try {
        const auto& j=*snapshot;

        const int64_t fetchEpoch=j.value("fetch_time",int64_t{0});
        const auto now=std::chrono::system_clock::now();
        const auto dailyReset=CalcLastDailyReset(now),weeklyReset=CalcLastWeeklyReset(now);
        const auto dailyGrace=dailyReset+std::chrono::seconds(ClearsReset::kResetBufferSeconds);
        const auto weeklyGrace=weeklyReset+std::chrono::seconds(ClearsReset::kResetBufferSeconds);
        std::lock_guard<std::mutex> lock(g_ClearsMutex);
        if(g_ClearsCacheAccount!=account)return;
        g_ClearsLastSuccessTime=static_cast<std::time_t>(fetchEpoch);g_ClearsSectionSuccess={};g_ClearApiObservedUs={};g_ClearApiMembershipUs={};
        g_DailyFractals.clear();g_DailyBounties.clear();g_WeeklyWings.clear();g_WeeklyStrikes={};
        g_ClearsPriorDailyFractalIds.clear();g_ClearsPriorDailyBountyIds.clear();g_ClearsPriorDailyT4Names.clear();
        g_ClearsSectionRetry={};g_ClearsProgressRetry={};g_ClearsPriorWeekly={};
        for(size_t i=0;i<4;++i){
            if(!j.contains(ClearKeys[i]))continue;
            const auto stamp=j.contains("section_stamps")?j.at("section_stamps").value(ClearKeys[i],fetchEpoch):fetchEpoch;
            const auto time=std::chrono::system_clock::from_time_t(static_cast<std::time_t>(stamp));
            const auto grace=i<2?dailyGrace:weeklyGrace;
            const bool stale=time<grace&&now>=grace;
            if(i==3){
                auto strike=deserializeEntry(j.at(ClearKeys[i]));
                if(!stale){g_WeeklyStrikes=std::move(strike);if(g_WeeklyStrikes.id)g_ClearsSectionSuccess[i]=stamp;}
                else if(strike.id&&stamp>0&&CalcLastWeeklyReset(time)+std::chrono::hours(168)==weeklyReset)g_ClearsPriorWeekly[1]={std::move(strike)};
                continue;
            }
            std::vector<ClearEntry> entries;std::set<uint32_t> seen;
            for(const auto& ej:j.at(ClearKeys[i])){
                auto e=deserializeEntry(ej);if(e.id&&seen.insert(e.id).second)entries.push_back(std::move(e));
            }
            // The account snapshot can supply an epoch-qualified public
            // comparison fingerprint only, never today's shared membership.
            if(i<2&&stamp>0&&stamp<=ResetEpoch(now)&&!entries.empty()){
                const auto observedReset=CalcLastDailyReset(time);
                const auto observedEpoch=ResetEpoch(observedReset);
                if((observedReset==dailyReset||observedReset+std::chrono::hours(24)==dailyReset)&&
                   ClearsReset::GracePassed(observedEpoch,stamp))
                    AlterEgo::ClearsPublicRuntime::RememberDailyFingerprint(i,observedEpoch,DailyIds(entries));
            }
            if(stale){
                // Only the immediately preceding day's fingerprint can prove
                // a held-over rotation; older rotations may legitimately recur.
                if(i<2&&stamp>0&&CalcLastDailyReset(time)+std::chrono::hours(24)==dailyReset){
                    if(i==0){g_ClearsPriorDailyFractalIds=DailyIds(entries);
                        for(const auto& e:entries)if(e.tier=="T4")g_ClearsPriorDailyT4Names.push_back(ShortenFractalName(e.name));}
                    else g_ClearsPriorDailyBountyIds=DailyIds(entries);
                }
                if(i==2&&stamp>0&&CalcLastWeeklyReset(time)+std::chrono::hours(168)==weeklyReset)g_ClearsPriorWeekly[0]=std::move(entries);
                continue;
            }
            if(entries.empty())continue;
            if(i==0)g_DailyFractals=std::move(entries);
            else if(i==1)g_DailyBounties=std::move(entries);
            else g_WeeklyWings=std::move(entries);
            g_ClearsSectionSuccess[i]=stamp;
        }
        UpdateClearsRetryLocked();
        g_ClearsFetched=std::any_of(g_ClearsSectionSuccess.begin(),g_ClearsSectionSuccess.end(),[](auto stamp){return stamp>0;});
        if(g_ClearsFetched)g_LastClearsCompletionQuery=std::chrono::steady_clock::now();
        // Cache load already applied reset invalidation per section.
        g_LastDailyReset=std::chrono::system_clock::from_time_t(static_cast<std::time_t>(ClearsReset::InitialMarker(ResetEpoch(dailyReset),ResetEpoch(now),86400)));
        g_LastWeeklyReset=std::chrono::system_clock::from_time_t(static_cast<std::time_t>(ClearsReset::InitialMarker(ResetEpoch(weeklyReset),ResetEpoch(now),604800)));

        // Legacy input has already been persisted before reset filtering.
        // Restore the account's disk cache only. Do not launch the HTTP
        // refresh from startup or account-cache synchronization; entering
        // the actual Clears tab (or pressing Refresh) owns that request.
    } catch (...) {}
}

// =========================================================================
// Clears - Wizard's Vault persistence
// =========================================================================

// Caller owns g_ClearsMutex and the dataset save lock.
static nlohmann::json SerializeVaultPeriod(const VaultPeriod& p){
        nlohmann::json j;
        j["meta_progress_current"]  = p.meta_progress_current;
        j["meta_progress_complete"] = p.meta_progress_complete;
        j["meta_reward_astral"]     = p.meta_reward_astral;
        j["meta_reward_claimed"]    = p.meta_reward_claimed;
        nlohmann::json objs = nlohmann::json::array();
        for (const auto& o : p.objectives) {
            nlohmann::json oj;
            oj["id"]               = o.id;
            oj["title"]            = o.title;
            oj["track"]            = o.track;
            oj["acclaim"]          = o.acclaim;
            oj["progress_current"] = o.progress_current;
            oj["progress_complete"]= o.progress_complete;
            oj["claimed"]          = o.claimed;
            objs.push_back(std::move(oj));
        }
        j["objectives"] = std::move(objs);
        return j;
}
static nlohmann::json CaptureVaultCacheLocked() {



    nlohmann::json j;
    {
        j["account"]=g_VaultCacheAccount;
        const VaultPeriod* periods[]={&g_VaultDaily,&g_VaultWeekly,&g_VaultSpecial};
        for(uint8_t i=0;i<3;++i)if(g_VaultSectionSuccess[i]>0){
            auto row=SerializeVaultPeriod(*periods[i]);row["fetched_at"]=static_cast<int64_t>(g_VaultSectionSuccess[i]);
            j[VaultSectionName(i)]=std::move(row);
        }
        j["season_end"] = std::chrono::duration_cast<std::chrono::seconds>(
            g_VaultSeasonEnd.time_since_epoch()).count();
    }

    return j;
}
static bool PersistVaultCache(const std::string& account,const nlohmann::json& snapshot){
    return AlterEgo::Cache::WriteVaultPeriods(AlterEgo::GW2API::GetDataDirectory(),account,snapshot);
}

// Manual all-account acquisition never switches the selected account. The
// section owner still validates each response, including the prior fingerprint.
static bool SyncVaultPeriod(const AlterEgo::NativeAccounts::LinkedAccount& owner,uint8_t type){
    namespace N=AlterEgo::NativeAccounts;
    namespace C=AlterEgo::Cache;
    using Clock=std::chrono::system_clock;
    const auto root=AlterEgo::GW2API::GetDataDirectory();
    const auto saved=C::ReadCompletion(root,C::CompletionDataset::Vault,owner.id);
    const auto key=VaultSectionName(type);
    const auto epochs=[](Clock::time_point t){
        return std::array<int64_t,2>{ResetEpoch(CalcLastDailyReset(t)),ResetEpoch(CalcLastWeeklyReset(t))};
    };
    const auto start=Clock::now();
    const auto requested=epochs(start);
    const auto storedEnd=saved?saved->value("season_end",int64_t{0}):0;
    int64_t end=storedEnd,reset=type<2?requested[type]:0;
    uint64_t revision=0;
    {
        std::lock_guard<std::mutex> lock(g_ClearsMutex);
        revision=g_VaultSeasonRevision;
        end=std::max(end,ResetEpoch(g_PublicVaultSeasonEnd));
        if(owner.id==g_VaultCacheAccount){
            if(g_VaultFetching)return false;
            end=std::max(end,ResetEpoch(g_VaultSeasonEnd));
            if(type==2)reset=g_VaultSpecialResetEpoch;
        }
    }
    if(type==2&&storedEnd>0&&end>storedEnd)reset=std::max(reset,storedEnd);
    if((reset>0&&!ClearsReset::GracePassed(reset,ResetEpoch(start)))||
       (type==2&&end>0&&ResetEpoch(start)>=end))return false;
    VaultPeriod prior;bool rollover=false;
    if(saved&&saved->contains(key)){
        const auto& previous=saved->at(key);
        const auto stamp=previous.value("fetched_at",int64_t{0});
        const auto old=epochs(Clock::from_time_t(static_cast<std::time_t>(stamp)));
        rollover=stamp>0&&(type<2?old[type]+(type?604800:86400)==reset:stamp<reset);
        if(rollover)
            prior=AlterEgo::NativeProgress::ParseVault(previous,type==2);
    }
    const auto cancelled=[&]{return !N::Current(owner)||AlterEgo::Background::Workers().Stopping();};
    VaultPeriod period;
    auto response=ReadVaultPeriod(type,owner,cancelled,period);
    for(int retry=0;response.status==429&&retry<3&&!cancelled();++retry){
        AlterEgo::Background::Workers().WaitFor(std::chrono::seconds(5));
        if(cancelled())return false;
        response=ReadVaultPeriod(type,owner,cancelled,period);
    }
    if(!response)return false;
    return N::CommitIfCurrent(owner,[&]{
        std::lock_guard<std::mutex> saving(g_VaultSaveMutex);
        int64_t stamp=0;
        {
            std::lock_guard<std::mutex> lock(g_ClearsMutex);
            const auto wall=Clock::now();
            const auto fence=ClearsReset::AdmitVaultResponse(type,response.status,ResetEpoch(wall),requested,
                epochs(wall),revision,g_VaultSeasonRevision,end,reset);
            if(!fence.Successful())return false;
            int failures=0;
            if(g_VaultCacheAccount==owner.id){
                if(g_VaultFetching||g_VaultSectionSuccess[type]>ResetEpoch(start))return false;
                if(VaultRolloverPending(type)){
                    rollover=true;
                    prior=type==0?g_VaultPriorDaily:type==1?g_VaultPriorWeekly:g_VaultPriorSpecial;
                    failures=g_VaultSectionRetry[type].failures;
                }
            }
            if(rollover&&ClearsReset::HoldVault(prior,period,fence.Elapsed(),failures,type==2))return false;
            stamp=fence.now;
        }
        auto row=SerializeVaultPeriod(period);row["fetched_at"]=stamp;
        if(!PersistVaultCache(owner.id,{{"account",owner.id},{"season_end",end},{key,std::move(row)}}))return false;
        std::lock_guard<std::mutex> lock(g_ClearsMutex);
        if(g_VaultCacheAccount==owner.id&&!g_VaultFetching&&g_VaultSectionSuccess[type]<=stamp){
            const auto wall=Clock::now();
            if(!ClearsReset::AdmitVaultResponse(type,200,ResetEpoch(wall),requested,epochs(wall),
                revision,g_VaultSeasonRevision,end,reset).Successful())return false;
            AdoptVaultPeriodLocked(type,std::move(period),stamp);
            UpdateVaultFreshness();
        }
        return true;
    });
}
void SyncAccountProgress(uint64_t epoch,AlterEgo::AchievementRuntime::Coordinator& achievements,
        AlterEgo::RefreshStatus::Receipt receipt){
    namespace N=AlterEgo::NativeAccounts;
    namespace R=AlterEgo::RefreshStatus;
    RefreshVaultSeason(true);
    const auto accounts=N::Linked();
    AlterEgo::Background::Workers().Launch([accounts,epoch,&achievements,receipt]{
        AlterEgo::ApiActivity::ReasonScope reason(AlterEgo::ApiActivity::Reason::Manual);
        bool complete=!accounts.empty();
        for(const auto& owner:accounts){
            if(owner.generation!=epoch||!N::Current(owner)){complete=false;break;}
            if(!owner.permissions.count("progression"))continue;
            const auto wall=std::chrono::system_clock::now();
            const auto minimum=ResetEpoch(CalcLastDailyReset(wall))+ClearsReset::kResetBufferSeconds;
            const auto result=AlterEgo::NativeProgress::FetchAchievements(AlterEgo::GW2API::GetDataDirectory(),
                owner,true,AlterEgo::RefreshEngine::ObjectiveSeconds(),minimum);
            if(result.snapshot&&N::CommitIfCurrent(owner,[&]{
                achievements.AdoptVerified(owner.id,result.snapshot);return true;
            }))SendClearsAchQuery(false,true,&owner,result.snapshot);
            else complete=false;
            for(uint8_t type=0;type<3;++type){
                AlterEgo::Background::Checkpoint();
                if(!SyncVaultPeriod(owner,type))complete=false;
            }
        }
        R::Finish(receipt,complete);
    },[receipt]{R::Finish(receipt,false);});
}

void LoadVaultCache() {
    const std::string account = GetEffectiveAccountName();
    if (account.empty()) return;
    namespace T=AlterEgo::Database::Timing;
    T::Span elapsed("Vault cache restore",T::persistenceTrace?"Private":nullptr);
    T::TimedLock saving(g_VaultSaveMutex,"Private","Vault restore ordering wait","Vault restore ordering hold");
    {
        std::lock_guard<std::mutex> lock(g_ClearsMutex);
        g_VaultCacheAccount=account;
    }
    const auto snapshot=AlterEgo::Cache::ReadCompletion(AlterEgo::GW2API::GetDataDirectory(),
        AlterEgo::Cache::CompletionDataset::Vault,account);
    if(!snapshot)return;

    // The cache reader validates each period independently. Restore with
    // the same typed decoder as the authenticated API response.
    const auto deserializePeriod=[](const nlohmann::json& j,bool special=false){
        return AlterEgo::NativeProgress::ParseVault(j,special);
    };

    try {
        const auto& j=*snapshot;
        std::array<std::time_t,3> stamps{};
        for(uint8_t i=0;i<3;++i)if(j.contains(VaultSectionName(i)))stamps[i]=static_cast<std::time_t>(j.at(VaultSectionName(i)).value("fetched_at",int64_t{0}));
        auto dailyTime=std::chrono::system_clock::from_time_t(stamps[0]);
        auto weeklyTime=std::chrono::system_clock::from_time_t(stamps[1]);
        auto now         = std::chrono::system_clock::now();
        auto dailyReset  = CalcLastDailyReset(now)  + std::chrono::seconds(60);
        auto weeklyReset = CalcLastWeeklyReset(now) + std::chrono::seconds(60);
        bool dailyStale  = dailyTime < dailyReset  && now >= dailyReset;
        bool weeklyStale = weeklyTime < weeklyReset && now >= weeklyReset;

        {
            std::lock_guard<std::mutex> lock(g_ClearsMutex);
            if(g_VaultCacheAccount!=account)return;
            g_VaultSectionSuccess=stamps;
            // Keep a fingerprint of the previous day's objectives for the
            // post-reset API freshness check. Never display stale daily rows.
            if (dailyStale && j.contains("daily")) {
                if(stamps[0]>0&&CalcLastDailyReset(dailyTime)+std::chrono::hours(24)==CalcLastDailyReset(now))g_VaultPriorDaily=deserializePeriod(j["daily"]);
                g_VaultDailyRolloverPending = true;
                g_VaultSectionRetry[0].Reset();
            }
            if (weeklyStale && j.contains("weekly")) {
                if(stamps[1]>0&&CalcLastWeeklyReset(weeklyTime)+std::chrono::hours(168)==CalcLastWeeklyReset(now))g_VaultPriorWeekly=deserializePeriod(j["weekly"]);
                g_VaultWeeklyRolloverPending = true;
                g_VaultSectionRetry[1].Reset();
            }
            if (stamps[0]>0||stamps[1]>0) {
                g_VaultLastDailyReset = CalcLastDailyReset(dailyTime);
                g_VaultLastWeeklyReset = CalcLastWeeklyReset(weeklyTime);
                if (now < dailyReset)
                    g_VaultLastDailyReset = dailyReset
                        - std::chrono::hours(24) - std::chrono::seconds(60);
                if (now < weeklyReset)
                    g_VaultLastWeeklyReset = weeklyReset
                        - std::chrono::hours(24 * 7) - std::chrono::seconds(60);
            }
            if (!dailyStale  && j.contains("daily"))   g_VaultDaily   = deserializePeriod(j["daily"]);
            if (!weeklyStale && j.contains("weekly"))  g_VaultWeekly  = deserializePeriod(j["weekly"]);
            if (j.contains("special"))                 g_VaultSpecial = deserializePeriod(j["special"],true);
            int64_t seasonEndEpoch = j.value("season_end", (int64_t)0);
            if (seasonEndEpoch > 0)
                g_VaultSeasonEnd = std::chrono::system_clock::from_time_t((time_t)seasonEndEpoch);

            if(dailyStale)g_VaultSectionSuccess[0]=0;
            if(weeklyStale)g_VaultSectionSuccess[1]=0;
            if(seasonEndEpoch>0&&now>=g_VaultSeasonEnd){g_VaultPriorSpecial=g_VaultSpecial;g_VaultSpecialResetEpoch=seasonEndEpoch;g_VaultSpecialRolloverPending=true;g_VaultSpecial={};g_VaultSectionSuccess[2]=0;}
            if(g_PublicVaultSeasonEnd>g_VaultSeasonEnd){
                if(seasonEndEpoch>0&&stamps[2]<seasonEndEpoch){if(!g_VaultSpecialRolloverPending)g_VaultPriorSpecial=g_VaultSpecial;g_VaultSpecialResetEpoch=seasonEndEpoch;g_VaultSpecialRolloverPending=true;g_VaultSpecial={};g_VaultSectionSuccess[2]=0;}
                g_VaultSeasonEnd=g_PublicVaultSeasonEnd;
            }
            UpdateVaultFreshness();
        }

    } catch (...) {}
}

// =========================================================================
// Clears - UI rendering helpers
// =========================================================================

// =========================================================================
// Clears - Vault tab rendering
// =========================================================================

static void MaintainVaultDemand()
{
    // The visible Vault page or explicitly enabled Auto alarm dispatches deferred rate-limit retries.
    // A disabled automatic request is settled through the existing failure
    // path, preserving other sections and allowing a subsequent manual click.
    std::vector<uint8_t> dueRetryTypes, suppressedRetryTypes;
    bool retryManual=false;
    std::string retryAccount;
    AlterEgo::NativeAccounts::LinkedAccount retryCredential;
    uint64_t retryGeneration=0;
    {
        std::lock_guard<std::mutex> lock(g_ClearsMutex);
        if (g_VaultFetching.load()) {
            const long long now = NowMs();
            if (g_VaultRetryAtMs != 0) {
                const bool allowed=g_VaultRetryIntent.Allowed(true,AlterEgo::AutoRefreshPolicy::Dataset::Vault);
                if (!allowed || now >= g_VaultRetryAtMs) {
                    for (uint8_t i = 0; i < 3; ++i) {
                        if (g_VaultRetryNeeded[i] && !g_VaultResponsesOK[i]) {
                            g_VaultRetryNeeded[i] = false;
                            (allowed?dueRetryTypes:suppressedRetryTypes).push_back(i);
                        }
                    }
                    retryAccount = g_VaultRequestAccount;
                    retryCredential=g_VaultRequestCredential;retryGeneration=g_VaultGeneration;
                    retryManual=g_VaultRetryIntent.manual;
                    g_VaultRetryAtMs = 0;
                    if(allowed)g_VaultStatusMessage = "Retrying Vault objectives...";
                }
            }
        }
    }
    for (uint8_t type : suppressedRetryTypes)
        ApplyVaultSection(type,retryAccount,retryGeneration,0,{},"Rate limited; automatic refresh disabled");
    for (uint8_t type : dueRetryTypes) {
        if (!g_VaultFetching.load()) break;
        RequestVaultSection(type,retryAccount,retryCredential,retryGeneration,retryManual);
    }

    // Account switches invalidate the old snapshot and cancel pending retries.
    if (g_VaultNeedRequery) {
        g_VaultNeedRequery = false;
        std::lock_guard<std::mutex> lock(g_ClearsMutex);
        g_VaultFetching = false;
        g_VaultRetryAtMs = 0;
        g_VaultDaily = {}; g_VaultWeekly = {}; g_VaultSpecial = {};
        g_LiveVaultDemand.End();g_LiveVaultEvidence={};g_IndependentVaultEvidence={};g_LiveVaultCadence={};
        g_VaultApiAccess={};
        g_VaultFetched = false;
        g_VaultSectionSuccess={};UpdateVaultFreshness();
        g_VaultInitialAttempted = false;
        g_VaultLastAttemptFailed = false;
        g_VaultDailyRolloverPending = false;
        g_VaultWeeklyRolloverPending = false;
        g_VaultPriorDaily={};
        g_VaultPriorWeekly = {};
        g_VaultSectionRetry={};g_VaultSpecialRolloverPending=false;g_VaultPriorSpecial={};g_VaultSpecialResetEpoch=0;
        g_VaultStatusMessage.clear();
    }

    PollLiveVault();
    {
        static auto lastCheck=std::chrono::steady_clock::time_point{};
        const auto now=std::chrono::steady_clock::now();
        if(AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::Vault)&&
            !g_VaultFetching.load()&&now-lastCheck>=std::chrono::seconds(2)){
            lastCheck=now;FetchVaultData(true);
        }
    }

}

static void CaptureVaultDisplay(VaultPeriod& daily,VaultPeriod& weekly,VaultPeriod& special,
        std::chrono::system_clock::time_point& seasonEnd,VaultDisplayCoverage* coverage=nullptr,bool reminders=false){
    const auto enabled=LH::Status().enabled;
    const auto credentials=AlterEgo::NativeAccounts::SelectionRevision().credentials;

    const auto liveSample=LH::HasCapability(GWL_CAP_VAULT)?LH::CurrentGameplay():std::nullopt;
    const bool hasIndependent=LH::HasCapability(GWL_CAP_INDEPENDENT_VAULT);
    const auto catalog=AlterEgo::PublicCatalog::Get();
    {
        std::lock_guard<std::mutex> lock(g_ClearsMutex);
        daily=g_VaultDaily;weekly=g_VaultWeekly;special=g_VaultSpecial;seasonEnd=g_VaultSeasonEnd;
        const auto now=std::time(nullptr);
        const auto fence=LiveVaultFenceLocked(now);
        if(coverage)coverage->account=fence.account;
        VaultPeriod* periods[]={&daily,&weekly,&special};
        const VaultPeriod* api[]={&g_VaultDaily,&g_VaultWeekly,&g_VaultSpecial};
        const bool independent=liveSample&&hasIndependent&&liveSample->address.account==fence.account;
        const auto steady=std::chrono::steady_clock::now();
        const auto resolve=[&](auto& o){
            if(!catalog)return;
            const auto it=catalog->objectives.find(o.id);
            if(it==catalog->objectives.end())return;
            if(!it->second.title.empty()){o.title=it->second.title;o.track=it->second.track;o.metadataKnown=true;}
            if(it->second.acclaim>=0&&it->second.acclaim<=10000){
                o.acclaim=static_cast<int32_t>(it->second.acclaim);o.rewardKnown=true;
            }
        };
        const auto collectCompleted=[&](size_t i,const VaultPeriod& period,const LV::GroupDisplayCoverage& scope){
            if(!reminders||!coverage||!LV::ReminderPeriodCurrent(scope.admitted,scope.end,now)||fence.account.empty())return;
            for(const auto& obj:period.objectives)if(obj.id&&((obj.claimKnown&&obj.claimed)||obj.isDone())){
                const AlterEgo::EventReminder::ObjectiveBinding binding{fence.account,obj.id,static_cast<uint32_t>(i),scope.end};
                if(std::find(coverage->completed.begin(),coverage->completed.end(),binding)==coverage->completed.end())
                    coverage->completed.push_back(binding);
            }
        };
        for(size_t i=0;i<3;++i){
            const bool apiDisplay=LV::ApiDisplayCurrent(fence,i,now,VaultRolloverPending(static_cast<uint8_t>(i)));
            const bool apiCurrent=apiDisplay&&!g_VaultApiAccess.Denied(i);
            const auto& source=g_IndependentVaultEvidence[i];
            const auto select=[&](auto raw){
                if(!raw||!apiCurrent||!LV::ApiPeriodCompatible(*raw,fence,i))return raw;
                return source.Select(std::move(raw),*api[i]);
            };
            const auto history=enabled?select(source.Display(fence,i,now,credentials)):std::nullopt;
            const auto evidence=reminders?(independent?
                select(source.Current(fence,i,now,liveSample->wire,steady)):std::nullopt):history;
            const auto scope=LV::ProjectDisplay(*periods[i],*api[i],evidence,fence,i,now,apiDisplay,apiCurrent,resolve);
            if(reminders&&history){
                // History cannot create a candidate. Do not revive removed
                // or completed objectives through independent API fallback.
                VaultPeriod visible;
                const auto visibleScope=LV::ProjectDisplay(visible,*api[i],history,fence,i,now,apiDisplay,apiCurrent,resolve);
                collectCompleted(i,visible,visibleScope);
                auto& rows=periods[i]->objectives;
                rows.erase(std::remove_if(rows.begin(),rows.end(),[&](const auto& row){
                    const auto it=std::find_if(visible.objectives.begin(),visible.objectives.end(),
                        [&](const auto& item){return item.id==row.id;});
                    return it==visible.objectives.end()||it->isDone()||(it->claimKnown&&it->claimed);
                }),rows.end());
            }
            if(!history||!reminders)collectCompleted(i,*periods[i],scope);
            if(coverage){
                coverage->ends[i]=scope.end;
                coverage->admitted[i]=scope.admitted;
                coverage->complete[i]=scope.complete;
                coverage->liveDeadline[i]=scope.liveDeadline;
            }
            if(i==2&&scope.liveDeadline)seasonEnd=std::chrono::system_clock::from_time_t(static_cast<std::time_t>(scope.end));
        }
        if(!independent&&liveSample&&liveSample->address.account==g_VaultCacheAccount&&
           g_LiveVaultEvidence.fence==fence&&
           gwl_contract::same_context(g_LiveVaultEvidence.context,liveSample->wire)&&
           g_LiveVaultCadence.Current(liveSample->wire,g_LiveVaultEvidence.stamp,std::chrono::steady_clock::now())){
            for(size_t i=0;i<3;++i)if(g_LiveVaultEvidence.fence.eligible[i]){
                const auto group=static_cast<uint32_t>(i)+GWL_VAULT_DAILY;
                if(!AlterEgo::RefreshEngine::PreferInGame(g_LiveVaultEvidence.stamp,api[i]->apiObservedUs))continue;
                LV::Overlay(*periods[i],group,g_LiveVaultEvidence.progress);
                LV::AppendUnresolved(*periods[i],group,g_LiveVaultEvidence.progress,resolve);
                // A newer qualified legacy observation takes precedence over
                // the API completion projection for this group.
                if(reminders&&coverage){
                    auto& completed=coverage->completed;
                    completed.erase(std::remove_if(completed.begin(),completed.end(),[&](const auto& b){return b.period==i;}),completed.end());
                    collectCompleted(i,*periods[i],{coverage->ends[i],coverage->admitted[i],coverage->complete[i],coverage->liveDeadline[i]});
                }
            }
        }
    }

}

AlterEgo::Live::Continuity VaultLiveObservationStatus(const GWL_Context& context,const std::string& account,bool independent,bool permitted,std::chrono::steady_clock::time_point steady){
    AlterEgo::Live::Continuity result;
    std::lock_guard<std::mutex> lock(g_ClearsMutex);
    const auto now=std::time(nullptr);
    const auto fence=LiveVaultFenceLocked(now);
    const bool demand=fence.account==account&&g_LiveVaultDemand.Demanded(context)&&AlterEgo::AutoRefreshPolicy::LiveIncluded(AlterEgo::AutoRefreshPolicy::Dataset::Vault);
    const bool committed=g_LiveVaultCadence.CurrentStamp(context,steady).has_value();
    bool published=false;
    if(permitted&&fence.account==account){
        if(independent){for(size_t i=0;i<3;++i)if(g_IndependentVaultEvidence[i].Current(fence,i,now,context,steady))published=true;}
        else published=g_LiveVaultEvidence.fence==fence&&g_LiveVaultCadence.Current(context,g_LiveVaultEvidence.stamp,steady);
    }
    result.Add(GWL_CAP_VAULT,demand,committed,published,g_LiveVaultDemand.Overdue(context,steady));
    return result;
}
static void RenderVaultTab(const std::string& dailyResetStr,const std::string& weeklyResetStr){
    MaintainVaultDemand();
    LoadClearUiSettings();
    if(!BeginCompletionResults("##VaultContentScroll")){
        ImGui::EndChild();return;
    }
    VaultPeriod daily,weekly,special;
    std::chrono::system_clock::time_point seasonEnd;
    VaultDisplayCoverage coverage;
    CaptureVaultDisplay(daily,weekly,special,seasonEnd,&coverage);
    const auto countdown=[&](size_t index,const std::string& fallback){
        if(!coverage.liveDeadline[index]||coverage.ends[index]<=0)return fallback;
        const auto end=std::chrono::system_clock::from_time_t(static_cast<std::time_t>(coverage.ends[index]));
        return FormatTimeUntilReset(end,std::chrono::hours(0));
    };
    AlterEgo::CompletionViews::RenderVaultPeriods(countdown(0,dailyResetStr),
        countdown(1,weeklyResetStr),daily,weekly,special,seasonEnd,coverage.account,coverage.ends);
    ImGui::EndChild();
}

// =========================================================================
// Clears - Main render function
// =========================================================================

static void RenderClearsTabContent(const std::string& dailyResetStr, const std::string& weeklyResetStr)
{
    LoadClearUiSettings();

    if(!BeginCompletionResults(AlterEgo::CompletionUIIds::ClearsResults)){
        ImGui::EndChild();
        return;
    }

    std::vector<ClearEntry> dailyFractals,dailyBounties,weeklyWings;
    ClearEntry weeklyStrikes;
    std::vector<std::string> priorT4Names;
    std::array<std::time_t,4> sectionSuccess{};
    bool rolloverPending;
    {
        std::lock_guard<std::mutex> lock(g_ClearsMutex);
        dailyFractals=g_DailyFractals;dailyBounties=g_DailyBounties;
        weeklyWings=g_WeeklyWings;weeklyStrikes=g_WeeklyStrikes;
        priorT4Names=g_ClearsPriorDailyT4Names;
        sectionSuccess=g_ClearsSectionSuccess;rolloverPending=g_ClearsDailyRolloverPending;
        const auto now=std::time(nullptr);
        int64_t stamp=0;
        for(size_t i=0;i<3;++i){
            auto& rows=i==0?dailyFractals:i==1?dailyBounties:weeklyWings;
            stamp=sectionSuccess[i];ClearSectionProjectedLocked(i,rows,now,stamp);sectionSuccess[i]=stamp;
        }
        std::vector<ClearEntry> strikes;if(weeklyStrikes.id)strikes.push_back(weeklyStrikes);
        stamp=sectionSuccess[3];ClearSectionProjectedLocked(3,strikes,now,stamp);sectionSuccess[3]=stamp;
        weeklyStrikes=strikes.empty()?ClearEntry{}:std::move(strikes.front());

    }
    const auto wallNow = std::chrono::system_clock::now();
    const int64_t utcNow = ResetEpoch(wallNow);
    const int64_t dailyEpoch = ResetEpoch(CalcLastDailyReset(wallNow));
    const int64_t weeklyEpoch = ResetEpoch(CalcLastWeeklyReset(wallNow));
    AlterEgo::CompletionViews::RenderClearsSections(dailyResetStr,weeklyResetStr,dailyFractals,dailyBounties,weeklyWings,weeklyStrikes,
        priorT4Names,sectionSuccess,rolloverPending,utcNow,dailyEpoch,weeklyEpoch);
    ImGui::EndChild();
}

static void MaintainVaultReset(std::chrono::system_clock::time_point now,bool demand){
    const auto dailyReset=CalcLastDailyReset(now),weeklyReset=CalcLastWeeklyReset(now);
    const auto nowEpoch=ResetEpoch(now),dailyEpoch=ResetEpoch(dailyReset),weeklyEpoch=ResetEpoch(weeklyReset);
    // ---- Vault reset detection ----
    if (g_VaultLastDailyReset == std::chrono::system_clock::time_point{})
        g_VaultLastDailyReset = std::chrono::system_clock::from_time_t(
            (time_t)ClearsReset::InitialMarker(dailyEpoch, nowEpoch, 86400));
    if (g_VaultLastWeeklyReset == std::chrono::system_clock::time_point{})
        g_VaultLastWeeklyReset = std::chrono::system_clock::from_time_t(
            (time_t)ClearsReset::InitialMarker(weeklyEpoch, nowEpoch, 7 * 86400));

    bool vaultResetTriggered = false;
    if (ClearsReset::Due(ResetEpoch(g_VaultLastDailyReset), dailyEpoch, nowEpoch)) {
        std::lock_guard<std::mutex> lock(g_ClearsMutex);
        if (!g_VaultDailyRolloverPending) {
            g_VaultPriorDaily = g_VaultDaily;
            g_VaultSectionRetry[0].ResetVaultPeriod(NowMs());
        }
        ++g_VaultGeneration;g_VaultFetching=false;g_VaultRetryAtMs=0;
        g_VaultDailyRolloverPending = true;
        g_VaultDaily = {};  // do not display previous-day daily objectives
        g_VaultSectionSuccess[0]=0;UpdateVaultFreshness();
        g_VaultInitialAttempted = true; // explicit FetchVaultData/retry owns this batch
        g_VaultStatusMessage = AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::Vault)
            ? "New daily reset detected; fetching current Vault..."
            : "Daily reset detected - click Refresh for current Vault";
        g_VaultLastDailyReset = dailyReset;
        vaultResetTriggered = true;
    }
    if (ClearsReset::Due(ResetEpoch(g_VaultLastWeeklyReset), weeklyEpoch, nowEpoch)) {
        std::lock_guard<std::mutex> lock(g_ClearsMutex);
        if (!g_VaultWeeklyRolloverPending) {
            g_VaultPriorWeekly = g_VaultWeekly;
            g_VaultSectionRetry[1].ResetVaultPeriod(NowMs());
        }
        ++g_VaultGeneration;g_VaultFetching=false;g_VaultRetryAtMs=0;
        g_VaultWeeklyRolloverPending = true;
        g_VaultWeekly = {};  // never display the previous week's claimed objectives
        g_VaultSectionSuccess[1]=0;UpdateVaultFreshness();
        g_VaultInitialAttempted = true; // explicit FetchVaultData/retry owns this batch
        g_VaultStatusMessage = AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::Vault)
            ? "New weekly reset detected; fetching current Vault..."
            : "Weekly reset detected - click Refresh for current Vault";
        g_VaultLastWeeklyReset = weeklyReset;
        vaultResetTriggered = true;
    }
    // Fetch only for visible Vault or explicitly enabled alarm demand.
    if (demand && AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::Vault) &&
        vaultResetTriggered && !g_VaultFetching.load())
        FetchVaultData(true);

}

void MaintainVaultAutoAlarms(){
    namespace VR=AlterEgo::VaultReminderUI;
    static std::string lastAccount;
    static int64_t last=0;
    static bool wasEnabled=false,wasDemanded=false;
    const auto now=VR::Utc();
    const bool enabled=VR::AutoEnabled()&&VR::Persistence().qualified;
    const auto account=(enabled||!VR::Reminders().Empty())?GetEffectiveAccountName():std::string{};
    const bool demanded=enabled||VR::Reminders().HasBoundManual(account,now);
    if(now==last&&enabled==wasEnabled&&demanded==wasDemanded&&account==lastAccount)return;
    if(wasDemanded&&!demanded)EndVaultViewDemand();
    last=now;wasEnabled=enabled;wasDemanded=demanded;lastAccount=account;
    std::vector<AlterEgo::VaultAutoAlarm::Candidate> candidates;
    bool complete=false;
    std::vector<AlterEgo::EventReminder::ObjectiveBinding> completed;
    if(demanded&&!account.empty()){
        MaintainVaultReset(std::chrono::system_clock::from_time_t(static_cast<std::time_t>(now)),true);
        MaintainVaultDemand();
        VaultPeriod daily,weekly,special;
        std::chrono::system_clock::time_point seasonEnd;
        VaultDisplayCoverage coverage;
        CaptureVaultDisplay(daily,weekly,special,seasonEnd,&coverage,true);
        const VaultPeriod* periods[]={&daily,&weekly,&special};
        // A verified empty Special period is also positive coverage. When
        // a period is unavailable, retain but suspend old automatic records.
        complete=coverage.account==account;
        if(complete)completed=std::move(coverage.completed);
        if(enabled&&complete)for(uint32_t i=0;i<3;++i){
            const auto end=coverage.ends[i];
            if(!coverage.complete[i])complete=false;
            if(!LV::ReminderPeriodCurrent(coverage.admitted[i],end,now)){complete=false;continue;}
            for(const auto& obj:periods[i]->objectives){
                if((obj.claimKnown&&obj.claimed)||obj.isDone())continue;
                if(!LV::ReminderObjective(obj)){complete=false;continue;}
                auto occurrence=AlterEgo::VaultAssist::AutomaticSchedule(obj.title,AlterEgo::VaultView::VaultOptions(obj,true),now,end);
                if(!occurrence)continue;
                candidates.push_back({{account,occurrence->label,obj.id,i,end},std::move(*occurrence)});
            }
        }
    }
    // Explicit positive completion applies to both arm origins, even with
    // Auto alarm disabled, and precedes the nonvisual reminder delivery pass.
    VR::Reminders().CompleteObjectives(completed,now);
    VR::AutoAlarm().Sync(VR::Reminders(),std::move(candidates),now,account,complete);
}

static void RenderClearsShared(bool showVault) {
    AlterEgo::WikiRotations::ReadScope rotation;
    auto now = std::chrono::system_clock::now();

    auto dailyReset  = CalcLastDailyReset(now);
    auto weeklyReset = CalcLastWeeklyReset(now);
    // ---- Clears reset detection ----
    // Do not consume a reset before its API grace period has elapsed. A
    // timestamp recorded during those 60 seconds used to lose the event.
    const int64_t nowEpoch = ResetEpoch(now);
    const int64_t dailyEpoch = ResetEpoch(dailyReset);
    const int64_t weeklyEpoch = ResetEpoch(weeklyReset);
    if (g_LastDailyReset == std::chrono::system_clock::time_point{})
        g_LastDailyReset = std::chrono::system_clock::from_time_t(
            (time_t)ClearsReset::InitialMarker(dailyEpoch, nowEpoch, 86400));
    if (g_LastWeeklyReset == std::chrono::system_clock::time_point{})
        g_LastWeeklyReset = std::chrono::system_clock::from_time_t(
            (time_t)ClearsReset::InitialMarker(weeklyEpoch, nowEpoch, 7 * 86400));

    bool resetTriggered = false;
    if (ClearsReset::Due(ResetEpoch(g_LastDailyReset), dailyEpoch, nowEpoch)) {
        std::lock_guard<std::mutex> lock(g_ClearsMutex);
        ++g_ClearsGeneration;g_ClearsFetching=false;g_ClearsPendingManual=false;
        // Preserve verified prior-day public ID hints independently of the
        // selected account, including when its data was restored from disk.
        for(size_t i=0;i<2;++i)if(g_ClearsSectionSuccess[i]>0){
            const auto stamp=static_cast<int64_t>(g_ClearsSectionSuccess[i]);
            const auto observed=ResetEpoch(CalcLastDailyReset(std::chrono::system_clock::from_time_t(g_ClearsSectionSuccess[i])));
            if(observed==dailyEpoch-ClearsPublicEpoch::Day&&ClearsReset::GracePassed(observed,stamp))
                AlterEgo::ClearsPublicRuntime::RememberDailyFingerprint(i,observed,DailyIds(i==0?g_DailyFractals:g_DailyBounties));
        }
        if (!g_ClearsDailyRolloverPending) {
            g_ClearsPriorDailyFractalIds = DailyIds(g_DailyFractals);
            g_ClearsPriorDailyBountyIds = DailyIds(g_DailyBounties);
            g_ClearsPriorDailyT4Names.clear();
            for (const auto& e : g_DailyFractals) {
                if (e.tier == "T4")
                    g_ClearsPriorDailyT4Names.push_back(ShortenFractalName(e.name));
            }
        }
        g_ClearsSectionRetry[0].Reset();g_ClearsSectionRetry[1].Reset();
        g_ClearsProgressRetry[0].Reset();g_ClearsProgressRetry[1].Reset();
        g_ClearsSectionSuccess[0]=0;g_ClearsSectionSuccess[1]=0;g_ClearApiObservedUs[0]=g_ClearApiObservedUs[1]=0;g_ClearApiMembershipUs[0]=g_ClearApiMembershipUs[1]=0;
        g_DailyFractals.clear();
        g_DailyBounties.clear();UpdateClearsRetryLocked();
        // Preserve the existing weekly state and its completion colors.
        g_ClearsFetched = !g_WeeklyWings.empty() || g_WeeklyStrikes.id != 0;
        g_ClearsQueryPending = false;
        g_ClearsCompletionInFlight = false;
        g_ClearsStatusMsg = AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::Clears)
            ? "New daily reset detected; fetching current objectives..."
            : "Daily reset detected - click Refresh for current objectives";
        g_LastDailyReset = dailyReset;
        resetTriggered = true;
    }
    if (ClearsReset::Due(ResetEpoch(g_LastWeeklyReset), weeklyEpoch, nowEpoch)) {
        std::lock_guard<std::mutex> lock(g_ClearsMutex);
        ++g_ClearsGeneration;g_ClearsFetching=false;g_ClearsPendingManual=false;
        if(g_ClearsSectionSuccess[2]>0)g_ClearsPriorWeekly[0]=g_WeeklyWings;
        if(g_ClearsSectionSuccess[3]>0&&g_WeeklyStrikes.id)g_ClearsPriorWeekly[1]={g_WeeklyStrikes};
        g_WeeklyWings.clear();
        g_WeeklyStrikes = ClearEntry{};
        g_ClearsSectionRetry[2].Reset();g_ClearsSectionRetry[3].Reset();
        g_ClearsProgressRetry[2].Reset();g_ClearsProgressRetry[3].Reset();
        g_ClearsSectionSuccess[2]=0;g_ClearsSectionSuccess[3]=0;g_ClearApiObservedUs[2]=g_ClearApiObservedUs[3]=0;g_ClearApiMembershipUs[2]=g_ClearApiMembershipUs[3]=0;UpdateClearsRetryLocked();
        g_ClearsFetched = !g_DailyFractals.empty() || !g_DailyBounties.empty();
        g_ClearsQueryPending = false;
        g_ClearsCompletionInFlight = false;
        g_LastWeeklyReset = weeklyReset;
        resetTriggered = true;
    }
    if(!showVault)PollLiveClears();
    if (!showVault && AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::Clears) &&
        resetTriggered && !g_ClearsFetching)
        FetchClears();

    MaintainVaultReset(now,showVault||AlterEgo::VaultReminderUI::AutoEnabled());

    // Delayed retries run on the render thread (the only thread allowed to
    // submit Nexus events), and never overlap with an in-flight fetch.
    // Vault retries are dispatched by its visible section scheduler.


    // ---- Clears deferred logic ----
    if (!showVault && g_ClearsNeedRequery && !g_ClearsFetching) {
        g_ClearsNeedRequery = false;
        {
            std::lock_guard<std::mutex> lock(g_ClearsMutex);
            ++g_ClearsGeneration;g_ClearsQueryPending=false;g_ClearsPendingManual=false;
            g_ClearsCompletionInFlight = false;
                for (auto& e : g_DailyFractals) { e.done = false; e.current = 0; e.bitDone.assign(e.bitDone.size(), false); }
            for (auto& e : g_DailyBounties) { e.done = false; e.current = 0; e.bitDone.assign(e.bitDone.size(), false); }
            for (auto& e : g_WeeklyWings)   { e.done = false; e.current = 0; e.bitDone.assign(e.bitDone.size(), false); }
            g_WeeklyStrikes.done = false; g_WeeklyStrikes.current = 0;
            g_WeeklyStrikes.bitDone.assign(g_WeeklyStrikes.bitDone.size(), false);
            // Never display completion counts from the previous account,
            // even if the global automatic API refresh option is disabled.
            g_ClearsLastSuccessTime = 0;g_ClearsSectionSuccess={};g_ClearApiObservedUs={};g_ClearApiMembershipUs={};
            g_ClearsStatusMsg = AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::Clears)
                ? "Refreshing completion for new account..."
                : "Account changed - click Refresh to update completions";
        }
        if (AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::Clears)) {
            if (g_ClearsFetched) SendClearsAchQuery();
            else FetchClears();
        }
    }
    // Boot synchronization is automatic. Manual FetchClears follow-through
    // uses g_ClearsQueryPending and must run regardless of the policy setting.
    // Boot-time account registry only confirms availability. Never query Clears
    // before this tab is opened, even when a cached account is selected.
    if (!showVault) g_ClearsAutoBootPending = false;
    if (!showVault && !g_ClearsFetching && g_ClearsQueryPending.exchange(false))
        SendClearsAchQuery(false,g_ClearsPendingManual.exchange(false));
    auto steadyNow = std::chrono::steady_clock::now();
    if(!showVault&&AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::Clears)&&
        !g_ClearsFetching&&!g_ClearsQueryPending.load()&&!g_ClearsCompletionInFlight.load()){
        bool missing=false,progressDue=false;
        {std::lock_guard<std::mutex> lock(g_ClearsMutex);
            for(size_t i=0;i<4;++i){
                if(ClearLiveCoveredLocked(i,std::time(nullptr))||ClearLivePendingLocked(i))continue;
                if((ClearDefinitionsMissing(i)||g_ClearsSectionRetry[i].at!=0)&&g_ClearsSectionRetry[i].Ready(NowMs()))missing=true;
                if(!ClearDefinitionsMissing(i)&&(g_ClearsSectionSuccess[i]==0||g_ClearsProgressRetry[i].at!=0)&&g_ClearsProgressRetry[i].Ready(NowMs()))progressDue=true;
            }}
        if(progressDue)SendClearsAchQuery(true);
        else if(missing)FetchClears(); // only due definition sections
    }
    if (AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::Clears) &&
        !showVault && g_ClearsFetched && !g_ClearsFetching &&
        !g_ClearsCompletionInFlight.load() && !g_ClearsQueryPending.load() &&
        ([&]() {
            std::lock_guard<std::mutex> lock(g_ClearsMutex);
            if((g_LastClearsCompletionQuery!=std::chrono::steady_clock::time_point{}&&steadyNow-g_LastClearsCompletionQuery<std::chrono::seconds(2)))return false;
            return ClearsProgressDueLocked(std::time(nullptr),NowMs());
        })()) {
        {std::lock_guard<std::mutex> lock(g_ClearsMutex);g_LastClearsCompletionQuery=steadyNow;}
        SendClearsAchQuery(true);
    }

    std::string dailyResetStr = FormatTimeUntilReset(dailyReset, std::chrono::hours(24));
    std::string weeklyResetStr = FormatTimeUntilReset(weeklyReset, std::chrono::hours(24 * 7));
    if (showVault)
        RenderVaultTab(dailyResetStr, weeklyResetStr);
    else
        RenderClearsTabContent(dailyResetStr, weeklyResetStr);
}
void EndVaultViewDemand() {
    namespace VR=AlterEgo::VaultReminderUI;
    if(VR::AutoEnabled()&&VR::Persistence().qualified)return;
    if(!VR::Reminders().Empty()&&VR::Reminders().HasBoundManual(GetEffectiveAccountName(),VR::Utc()))return; // independent reminder demand
    std::lock_guard<std::mutex> lock(g_ClearsMutex);
    g_VaultRetryIntent.EndDemand();
    g_LiveVaultDemand.End();g_LiveVaultEvidence={};g_LiveVaultCadence={};
    for(auto& group:g_IndependentVaultEvidence)group.EndDemand();
    // The in-flight worker alone releases its pending claim.
}

void EndClearsViewDemand(){
    std::lock_guard<std::mutex> lock(g_ClearsMutex);
    g_LiveClearDemand.End();g_LiveClearCadence={};
}

void RenderVault() { RenderClearsShared(true); }
void RenderClears() { RenderClearsShared(false); }
// Called only after workers have joined during addon shutdown.
void ResetClearsPublicEpochCache(){
    AlterEgo::ClearsPublicRuntime::Reset();
    std::lock_guard<std::mutex> lock(g_ClearsMutex);
    g_LiveVaultDemand.End();g_LiveVaultEvidence={};g_IndependentVaultEvidence={};g_LiveVaultCadence={};g_LiveVaultPending=false;
    g_LiveClearDemand.End();g_LiveClearCategories={};g_LiveClearCadence={};g_LiveClearPending=false;g_LiveClearAccount.clear();g_ClearApiObservedUs={};g_ClearApiMembershipUs={};
}

// Called globally on startup and whenever the selected account changes, not
// only while Vault/Clears is visible. Each selected account restores its own
// disk cache immediately; the old account's status must never be displayed.
void SyncCompletionAccountCaches(bool render) {
    namespace T=AlterEgo::Database::Timing;
    const std::string account = GetEffectiveAccountName();
    if (account == g_ClearsCacheAccount && account == g_VaultCacheAccount) {
        // At cold startup the active account name can become known before
        // account registry confirms there is exactly one configured account. Retry legacy
        // migration once after that confirmation rather than losing the old
        // disk snapshot until the next successful network refresh.
        static std::string legacyCheckedAccount;
        if (!account.empty() && legacyCheckedAccount != account &&
            AlterEgo::GW2API::HasAccountsData() &&
            AlterEgo::GW2API::GetAccountCount() == 1) {
            T::PersistenceTrace trace(render);
            T::Span elapsed("completion legacy presence check",render?"Private":nullptr);
            legacyCheckedAccount = account;
            const auto root=AlterEgo::GW2API::GetDataDirectory();
            if (!AlterEgo::Cache::HasCompletion(root,AlterEgo::Cache::CompletionDataset::Clears,account))
                LoadClearsCache();
            if (!AlterEgo::Cache::HasCompletion(root,AlterEgo::Cache::CompletionDataset::Vault,account))
                LoadVaultCache();
        }
        return;
    }
    T::PersistenceTrace trace(render);
    T::Span elapsed("completion render account switch",render?"Private":nullptr);
    {
        T::TimedLock lock(g_ClearsMutex,"Private","completion scope fence wait","completion scope fence hold");
        ++g_ClearsGeneration;++g_VaultGeneration;
        g_ClearsCacheAccount = account;
        g_LiveClearDemand.End();g_LiveClearCategories={};g_LiveClearCadence={};g_LiveClearAccount.clear();g_ClearApiObservedUs={};g_ClearApiMembershipUs={};
        g_VaultCacheAccount = account;
        g_ClearsNeedRequery = false;
        g_VaultNeedRequery = false;
        g_ClearsFetched = false;
        g_ClearsFetching = false;
        g_ClearsQueryPending = false;
        g_ClearsAutoBootPending = false;
        g_ClearsCompletionInFlight = false;
        g_ClearsRetryAtMs = 0;
        g_ClearsDailyRolloverPending = false;g_ClearsSectionRetry={};g_ClearsProgressRetry={};g_ClearsPriorWeekly={};g_ClearsSectionSuccess={};
        g_ClearsLastSuccessTime = 0;
        g_ClearsSuccessUntil = {};
        g_LastClearsCompletionQuery = {};
        g_DailyFractals.clear();
        g_DailyBounties.clear();
        g_WeeklyWings.clear();
        g_WeeklyStrikes = {};
        g_ClearsPriorDailyFractalIds.clear();
        g_ClearsPriorDailyBountyIds.clear();
        g_ClearsPriorDailyT4Names.clear();
        g_LastDailyReset = {};
        g_LastWeeklyReset = {};
        g_ClearsStatusMsg.clear();

        g_LiveVaultDemand.End();g_LiveVaultEvidence={};g_IndependentVaultEvidence={};g_LiveVaultCadence={};
        g_VaultApiAccess={};
        g_VaultFetching = false;
        g_VaultFetched = false;
        g_VaultInitialAttempted = false;
        g_VaultRequestAccount.clear();g_VaultRequestCredential={};g_VaultRetryIntent.EndDemand();
        g_VaultRetryAtMs = 0;
        g_VaultRequestEpochs={};
        g_VaultDailyRolloverPending = false;
        g_VaultWeeklyRolloverPending = false;
        g_VaultSectionRetry={};g_VaultSpecialRolloverPending=false;g_VaultPriorSpecial={};g_VaultSpecialResetEpoch=0;
        g_VaultLastAttemptFailed = false;
        g_VaultSectionSuccess={};UpdateVaultFreshness();
        g_VaultSuccessUntil = {};
        g_VaultResponsesOK[0] = g_VaultResponsesOK[1] = g_VaultResponsesOK[2] = false;
        g_VaultDaily = {};
        g_VaultWeekly = {};
        g_VaultSpecial = {};
        g_VaultTerminal[0]=g_VaultTerminal[1]=g_VaultTerminal[2]=false;g_VaultBatchFailed=false;
        g_VaultSeasonEnd = {};
        g_VaultPriorDaily={};
        g_VaultPriorWeekly = {};
        g_VaultLastDailyReset = {};
        g_VaultLastWeeklyReset = {};
        g_VaultStatusMessage.clear();
    }
    if (!account.empty()) {
        LoadClearsCache();
        LoadVaultCache();
        // Account switching restores the correct cache immediately; the
        // active tab's next render or tab-entry refresh performs network work.
        // Never trigger both Clears and Vault from this global cache sync.
    }
}


// Snapshot section/retry observations while holding the owner lock.
// Reuse the public epoch cache, not private completion or a guessed reset.
void RenderVaultStatusRow() {
    namespace R=AlterEgo::RefreshStatus;
    namespace U=AlterEgo::RefreshUI;
    R::Aggregate coverage;const auto now=std::time(nullptr);const auto tick=NowMs();
    bool failed, pending, waitingForRollover, independentRefresh=false;
    const auto independentSample=LH::HasCapability(GWL_CAP_INDEPENDENT_VAULT)?LH::CurrentGameplay():std::nullopt;
    std::string status;
    std::array<R::Scope,3> scopes;
    std::array<std::string,3> retryDetails;
    std::chrono::steady_clock::time_point successUntil;
    {
        std::lock_guard<std::mutex> lock(g_ClearsMutex);
        failed = g_VaultLastAttemptFailed;
        pending = g_VaultFetching.load();
        waitingForRollover = false;
        status = g_VaultStatusMessage;
        const auto fence=LiveVaultFenceLocked(now);
        independentRefresh=independentSample&&independentSample->address.account==fence.account;
        for(uint8_t i=0;i<3;++i){
            auto& scope=scopes[i];scope=InspectVaultSectionLocked(i,now,tick);
            retryDetails[i]=g_VaultSectionRetry[i].Describe(tick);
            if(g_VaultRetryNeeded[i]&&g_VaultRetryAtMs>0)
                retryDetails[i]="Rate limited; retry in "+std::to_string(std::max<long long>(0,(g_VaultRetryAtMs-tick+999)/1000))+"s";
            coverage.Add(scope,now);
            waitingForRollover=waitingForRollover||(scope.automatic&&
                (scope.eligibility.reason==AlterEgo::RefreshEngine::WaitReason::ResetGrace||
                 (VaultRolloverPending(i)&&!scope.eligibility.due)));
        }
        successUntil = g_VaultSuccessUntil;
    }
    const bool recentSuccess=std::chrono::steady_clock::now()<successUntil;
    U::State state = U::State::Ready;
    if(pending)state=U::State::Working;
    else if(waitingForRollover)state=U::State::Waiting;
    else if(failed)state=U::State::Error;
    else if(recentSuccess)state=U::State::Success;
    const auto detailProvider=[&]() -> std::string {
        for(uint8_t i=0;i<3;++i)if(!retryDetails[i].empty())
            return std::string(VaultSectionName(i))+": "+retryDetails[i];
        if(pending)return {};
        if(waitingForRollover)return "Waiting for updated Vault objectives.";
        return failed?status:std::string{};
    };
    const auto label=R::ActivityLabel(coverage.Status(),now,coverage.retryAt);
    if(!pending&&!failed&&!waitingForRollover&&state!=U::State::Success)
        state=U::StatusState(coverage.Status());
    const auto freshnessProvider=[&]{R::DisplayRows rows;for(uint8_t i=0;i<3;++i){
        auto row=R::ScopeRow(VaultSectionName(i),scopes[i],now);
        if(!retryDetails[i].empty()){row.value+="; "+R::CompactIssue(retryDetails[i]);row.tone=R::Tone::Warning;}
        rows.push_back(std::move(row));
    }return rows;};
    // Preserve the compact shared footer; API work must not disable independent manual Live demand.
    if(U::Row("vault",coverage,"Vault",state,{},pending&&!independentRefresh,nullptr,
        !pending&&waitingForRollover?"Awaiting sync":!pending&&!failed&&state!=U::State::Success?label.c_str():nullptr,true,now,
        nullptr,nullptr,nullptr,false,nullptr,U::LazyDetail::From(detailProvider),U::LazyRows::From(freshnessProvider))){
        // Manual refresh requests one selected Live observation; independent
        // providers do not wait for the API batch.
        const auto sample=LH::HasCapability(GWL_CAP_VAULT)?LH::CurrentGameplay():std::nullopt;
        if(sample){
            std::lock_guard<std::mutex> lock(g_ClearsMutex);
            if(sample->address.account==g_VaultCacheAccount)
                g_LiveVaultDemand.RequestManual(sample->wire);
        }
        AlterEgo::WikiConsumers::RefreshVault(AlterEgo::GW2API::GetDataDirectory(),true);
        FetchVaultData();
    }
}

void RenderClearsStatusRow() {
    bool fetching = g_ClearsFetching || g_ClearsQueryPending.load() ||
        g_ClearsCompletionInFlight.load();
    namespace R=AlterEgo::RefreshStatus;
    namespace U=AlterEgo::RefreshUI;
    R::Aggregate coverage;const auto now=std::time(nullptr);const auto tick=NowMs();
    std::string status;
    long long retryAt=0;
    const char* retrySection=nullptr;
    std::string retryDetail;
    std::array<std::string,4> retryDetails;
    bool failed,independentRefresh=false;
    const auto independentSample=LH::HasCapability(GWL_CAP_ACHIEVEMENTS)?LH::CurrentGameplay():std::nullopt;
    std::array<R::Scope,4> scopes;
    std::chrono::steady_clock::time_point successUntil;
    {
        std::lock_guard<std::mutex> lock(g_ClearsMutex);
        status = g_ClearsStatusMsg;failed=!status.empty();
        independentRefresh=independentSample&&independentSample->address.account==g_ClearsCacheAccount;
        fetching=fetching||(g_LiveClearPending&&g_LiveClearDemand.Current(g_LiveClearPendingDemand));
        retryAt=0;bool allLive=true;
        for(size_t i=0;i<4;++i){
            const auto& defs=g_ClearsSectionRetry[i];const auto& progress=g_ClearsProgressRetry[i];
            if(ClearLiveCoveredLocked(i,now)){scopes[i]=InspectClearSectionLocked(i,now,tick);coverage.Add(scopes[i],now);continue;}
            allLive=false;
            retryDetails[i]=defs.Describe(tick);
            if(!progress.reason.empty()){
                if(!retryDetails[i].empty())retryDetails[i]+="; ";
                retryDetails[i]+=progress.Describe(tick);
            }
            for(const auto* retry:{&defs,&progress})if(retry->at>0&&(!retryAt||retry->at<retryAt)){
                retryAt=retry->at;retrySection=ClearLabels[i];retryDetail=retry->Describe(tick);
            }
            auto& scope=scopes[i];scope=InspectClearSectionLocked(i,now,tick);
            coverage.Add(scope,now);
        }
        if(allLive)failed=false;
        successUntil = g_ClearsSuccessUntil;
    }
    const bool waitingForRetry=retryAt!=0&&retrySection!=nullptr;
    const bool recentSuccess=std::chrono::steady_clock::now()<successUntil;
    U::State state = U::State::Ready;
    if(fetching)state=U::State::Working;
    else if(waitingForRetry)state=U::State::Waiting;
    else if(failed)state=U::State::Error;
    else if(recentSuccess)state=U::State::Success;
    const auto detailProvider=[&]() -> std::string {
        if(waitingForRetry&&retrySection)return std::string(retrySection)+": "+retryDetail;
        if(fetching)return {};
        return failed?status:std::string{};
    };
    const auto label=R::ActivityLabel(coverage.Status(),now,coverage.retryAt);
    if(!fetching&&!failed&&!waitingForRetry&&state!=U::State::Success)
        state=U::StatusState(coverage.Status());
    const auto freshnessProvider=[&]{R::DisplayRows rows;for(size_t i=0;i<4;++i){
        auto row=R::ScopeRow(ClearLabels[i],scopes[i],now);
        if(!retryDetails[i].empty()){row.value+="; "+R::CompactIssue(retryDetails[i]);row.tone=R::Tone::Warning;}
        rows.push_back(std::move(row));}return rows;};
    if(U::Row("clears",coverage,"Clears",state,{},fetching&&!independentRefresh,nullptr,
        !fetching&&waitingForRetry?"Awaiting sync":!fetching&&!failed&&state!=U::State::Success?label.c_str():nullptr,true,now,
        nullptr,nullptr,nullptr,false,nullptr,U::LazyDetail::From(detailProvider),U::LazyRows::From(freshnessProvider))){
        AlterEgo::WikiConsumers::RefreshClears(AlterEgo::GW2API::GetDataDirectory(),true,RaidAnchor());
        PollLiveClears(true);
        FetchClears(true);
    }
}

// Called AFTER tab rendering: account changes and UTC reset invalidation
// have already run. Navigation itself is the trigger; manual Refresh
// intentionally continues to force a full request.
void RefreshVaultOnEntry() {
    AlterEgo::WikiConsumers::RefreshVault(AlterEgo::GW2API::GetDataDirectory(),false);
    AlterEgo::WikiEvents::Refresh(AlterEgo::GW2API::GetDataDirectory());
    if (!AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::Vault)) return;
    if (g_VaultNeedRequery || g_VaultFetching.load()) return;
    bool stale = false;
    {
        std::lock_guard<std::mutex> lock(g_ClearsMutex);
        const auto now=std::time(nullptr);const auto tick=NowMs();
        for(uint8_t i=0;i<3;++i)stale=stale||InspectVaultSectionLocked(i,now,tick).eligibility.due;
        stale=stale||g_VaultSeasonEnd==std::chrono::system_clock::time_point{}||
            std::chrono::system_clock::now()>=g_VaultSeasonEnd;
    }
    if (!stale) return;
    FetchVaultData(true);
}

void RefreshClearsOnEntry() {
    PollLiveClears();
    AlterEgo::WikiConsumers::RefreshClears(AlterEgo::GW2API::GetDataDirectory(),false,RaidAnchor());
    if (!AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::Clears)) return;
    if (g_ClearsNeedRequery || g_ClearsFetching ||
        g_ClearsCompletionInFlight.load() ||
        g_ClearsQueryPending.load()) return;
    bool stale = false;
    bool haveData = false;
    {
        std::lock_guard<std::mutex> lock(g_ClearsMutex);
        stale = ClearsProgressDueLocked(std::time(nullptr),NowMs()) ||
            g_ClearsDailyRolloverPending;
        haveData = g_ClearsFetched && !g_ClearsDailyRolloverPending&&
            !g_DailyFractals.empty()&&!g_DailyBounties.empty()&&!g_WeeklyWings.empty()&&g_WeeklyStrikes.id;
        stale=stale||!haveData;
    }
    if (!stale) return;
    if (!haveData) {
        FetchClears(); // no usable IDs yet: retrieve category definitions
    } else {
        {std::lock_guard<std::mutex> lock(g_ClearsMutex);g_LastClearsCompletionQuery=std::chrono::steady_clock::now();}
        SendClearsAchQuery(true);
    }
}
