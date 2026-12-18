#include "AchievementRuntime.h"
#include "RepositoryTiming.h"
#include "AddonShared.h"
#include "GW2API.h"
#include "AchievementDefinitionOwner.h"
#include "NativeProgress.h"
#include "ObservationTime.h"
#include "Clears.h"
#include "ClearsReset.h"
#include <limits>
#include "AdditionalCatalogStore.h"
#include "WikiFreshness.h"
#include "WikiMetadataCache.h"
#include "BackgroundWorkers.h"
#include "UntrustedInput.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <ctime>
#include <stdexcept>

namespace AlterEgo::AchievementRuntime {
// Persist progress for the given account to disk. Per-account so that
// switching accounts doesn't clobber the previous account's cache.
void ProgressState::Save(const std::string& account) {
    if (account.empty()) return;
    // Serialize capture and write so two saves of the same fetch timestamp
    // cannot publish their generations in reverse order.
    static std::mutex saveMutex;
    Database::Timing::TimedLock saving(saveMutex,"Private","achievement save ordering wait","achievement save ordering hold");
    AlterEgo::Cache::AchievementSnapshot snapshot;
    uint64_t generation = 0;
    {
        Database::Timing::TimedLock lock(this->mutex,"Private","achievement capture wait","achievement capture hold");
        if (this->cachedAccount != account) return;
        for (const auto& [id, p] : this->progress) snapshot.entries.emplace(id, p);
        snapshot.fetchedAt = this->cacheSavedAt;
        if(this->verifiedProgress)snapshot.observedUs=this->verifiedProgress->observedUs;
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
    int64_t fetchedAt = 0,observedUs=0;
    bool valid = false;
    try {
        auto snapshot = AlterEgo::Cache::ReadAchievements(root, account);
        if (snapshot) {
            fetchedAt = snapshot->fetchedAt;observedUs=snapshot->observedUs;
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

    // The verified broker may have committed a newer full snapshot before
    // the projection save (including during shutdown or an interrupted run).
    if(verified&&Cache::PreferVerifiedAchievement(*verified,fetchedAt,observedUs,valid)){
        restored.clear();
        for(const auto& [id,p]:verified->entries)restored.emplace(id,p);
        fetchedAt=verified->fetchedAt;valid=true;
    }
    {
        Database::Timing::TimedLock lock(this->mutex,"Private","achievement restore publication wait","achievement restore publication hold");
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
        Database::Timing::PersistenceTrace trace;
        Database::Timing::Span elapsed("achievement render account switch","Private");
        {std::lock_guard<std::recursive_mutex> lock(this->mutex);
            this->switchingAccount=true;++this->requestGeneration;}
        // Flush outgoing data before loading another account. Account switching
        // must never overwrite the previous account's progress file.
        if (this->dirty && !this->cachedAccount.empty())
            Save(this->cachedAccount);
        if(!account.empty())Load(account);
        else {std::lock_guard<std::recursive_mutex> lock(this->mutex);this->progress.clear();this->verifiedProgress.reset();this->optimisticTime.clear();this->cachedAccount.clear();this->cacheSavedAt=0;this->loadedSnapshotAt=0;this->dirty=false;++this->generation;}
        {std::lock_guard<std::recursive_mutex> lock(this->mutex);this->switchingAccount=false;this->refreshError.clear();this->refreshSuccessUntil={};this->refreshCredentialGeneration=0;}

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
        if(due){
            Database::Timing::PersistenceTrace trace;
            Database::Timing::Span elapsed("achievement render dirty save","Private");
            Save(this->cachedAccount);
        }
    }
}


void ProgressState::ObserveCompleted(const std::string& loggedIn,uint32_t id,const std::unordered_map<uint32_t,std::shared_ptr<const AchievementView::AchDef>>& definitions) {
    if (id != 0) {
        {
            std::lock_guard<std::recursive_mutex> lock(this->mutex);
            if(this->switchingAccount||this->cachedAccount!=loggedIn)return;
            auto it = this->progress.find(id);
            const auto eventUs=Cache::ObservationTime();
            const auto def=definitions.find(id);
            if(def!=definitions.end()&&AchievementPresentation::Recurring(*def->second)){
                // A notification after reset cannot increment last period's counter.
                const auto baseline=this->verifiedProgress?this->verifiedProgress->observedUs:0;
                if(baseline<=0)return;
                using namespace std::chrono;
                const auto now=system_clock::time_point(duration_cast<system_clock::duration>(microseconds(eventUs)));
                int64_t epoch=0;
                if(AchievementDefinitions::HasFlag(*def->second,"Monthly"))return;
                if(AchievementDefinitions::HasFlag(*def->second,"Daily"))epoch=ClearsReset::DailyEpoch(eventUs/1000000);
                if(AchievementDefinitions::HasFlag(*def->second,"Weekly"))epoch=std::max<int64_t>(epoch,duration_cast<seconds>(CalcLastWeeklyReset(now).time_since_epoch()).count());
                if(!AchievementPresentation::ObservationInPeriod(baseline,eventUs,epoch))return;
            }
            using P=Cache::AchievementProgress;
            if (it != this->progress.end()) {
                if(!it->second.sourceFields||!(*it->second.sourceFields&P::Current))return;
                // Increment progress — handle completion based on achievement type
                if(it->second.current==(std::numeric_limits<int>::max)())return;
                it->second.current++;
                if (it->second.max > 0 && it->second.current >= it->second.max) {
                    // Check if this is a repeatable achievement
                    auto defIt = definitions.find(id);
                    bool isRepeatable = false;
                    bool isDailyOrWeekly = false;
                    if (defIt != definitions.end()) {
                        for (const auto& f : defIt->second->flags) {
                            if (f == "Repeatable") isRepeatable = true;
                            if (f == "Daily" || f == "Weekly" || f == "Monthly") isDailyOrWeekly = true;
                        }
                    }
                    if (isRepeatable && !isDailyOrWeekly) {
                        if(!(*it->second.sourceFields&P::Repeated)||it->second.repeated==(std::numeric_limits<int>::max)()){
                            --it->second.current;return;
                        }
                        // Infinite repeatable — reset to 0, bump repeat count
                        it->second.current = 0;
                        it->second.repeated++;
                        it->second.done = false;
                        it->second.completed_bits.clear();
                        *it->second.sourceFields|=P::Bits;
                    } else {
                        // Non-repeatable or daily/weekly — mark done
                        it->second.done = true;
                    }
                }
            } else {
                // Only a complete verified snapshot establishes sparse absence.
                if(!this->verifiedProgress||this->verifiedProgress->fetchedAt<=0)return;
                AchievementView::AchProgress p;
                p.sourceFields=P::Current|P::Repeated;
                p.id = id;
                p.current = 1;
                this->progress[id] = std::move(p);
            }
            this->generation++;
            this->dirty = true;
            this->optimisticTime[id] = {std::chrono::steady_clock::now(),eventUs};
        }
    }
}
}

namespace AlterEgo::AchievementRuntime {
using namespace AchievementView;
static long long MonotonicMs(){return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();}

// Categories the in-game client lists under "Bonus Events" but the public API
// files elsewhere (usually Historical). Force them into Bonus Events for parity.
// Add new category IDs here as returning bonus events rotate in.
static const std::unordered_set<uint32_t> BONUS_EVENT_CATEGORY_OVERRIDES = {
    452, // Roller Beetle Racing
    401, // World vs. World Rush
    400, // Player vs. Player Rush
    447, // April Fools!
    67,  // Festival of the Four Winds
    231, // Dragon Bash
    386, // Dungeon Rush
    402, // New Hero Jump Start
    342, // Extra Life Donation Drive
    // Already in the Bonus Events group per the API (no relocation needed):
    //   Fractal Rush (393), Fractal Incursion (462), Gnashbash "Birthday" Celebration (473).
};

// Relocate override categories into the "Bonus Events" group. Caller must hold progress.mutex.
void Coordinator::ApplyBonusEventOverrides() {
    if (BONUS_EVENT_CATEGORY_OVERRIDES.empty()) return;
    AchGroupDef* bonus = nullptr;
    for (auto& g : groups_) {
        if (g.name == "Bonus Events") { bonus = &g; break; }
    }
    if (!bonus) return;
    for (uint32_t cid : BONUS_EVENT_CATEGORY_OVERRIDES) {
        // Strip the category out of whatever group the API assigned it to
        for (auto& g : groups_) {
            if (&g == bonus) continue;
            auto& v = g.categories;
            v.erase(std::remove(v.begin(), v.end(), cid), v.end());
        }
        // Add to Bonus Events (only if the category exists and isn't already there)
        if (categories_.count(cid) &&
            std::find(bonus->categories.begin(), bonus->categories.end(), cid) == bonus->categories.end()) {
            bonus->categories.push_back(cid);
        }
    }
}

// Maps wiki "Special event" row titles to achievement category IDs.
// Checked case-insensitively as substrings; list most-specific phrases first.
static const std::vector<std::pair<std::string, uint32_t>> WIKI_EVENT_CATEGORY_KEYWORDS = {
    {"roller beetle",        452},
    {"world vs. world rush", 401}, {"wvw rush", 401},
    {"player vs. player rush",400}, {"pvp rush", 400},
    {"dungeon rush",         386},
    {"fractal incursion",    462},
    {"fractal rush",         393},
    {"dragon bash",          231},
    {"festival of the four winds", 67}, {"four winds", 67},
    {"april fools",          447},
    {"world boss rush",      228}, {"boss rush", 228},
    {"new hero jump start",  402},
    {"extra life",           342},
    {"gnashblade",           473}, {"gnashbash", 473},
};

struct ActiveEventResult { std::string name; uint32_t catId; };

// Lowercase copy for case-insensitive matching.
static std::string AeToLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c){ return (char)std::tolower(c); });
    return s;
}

// Read a single-line wiki template field: "| <key> = <value>" up to end of line.
// Returns "" if not found. Trims surrounding whitespace.
static std::string AeWikiField(const std::string& block, const std::string& key) {
    size_t pos = 0;
    while ((pos = block.find('|', pos)) != std::string::npos) {
        size_t lineEnd = block.find('\n', pos);
        std::string line = block.substr(pos, (lineEnd == std::string::npos ? block.size() : lineEnd) - pos);
        size_t eq = line.find('=');
        if (eq != std::string::npos) {
            std::string name = line.substr(1, eq - 1); // strip leading '|'
            size_t a = name.find_first_not_of(" \t");
            size_t b = name.find_last_not_of(" \t");
            if (a != std::string::npos) name = name.substr(a, b - a + 1);
            if (AeToLower(name) == AeToLower(key)) {
                std::string val = line.substr(eq + 1);
                size_t va = val.find_first_not_of(" \t");
                size_t vb = val.find_last_not_of(" \t\r");
                if (va == std::string::npos) return "";
                return val.substr(va, vb - va + 1);
            }
        }
        pos = (lineEnd == std::string::npos) ? block.size() : lineEnd;
    }
    return "";
}

// Parse "June 30, 2026" -> 20260630. Returns 0 on failure.
static int AeParseWikiDate(const std::string& s) {
    static const char* months[] = {"january","february","march","april","may","june",
        "july","august","september","october","november","december"};
    std::string low = AeToLower(s);
    int mon = 0;
    for (int i = 0; i < 12; ++i) {
        if (low.rfind(months[i], 0) == 0) { mon = i + 1; break; }
    }
    if (!mon) return 0;
    int day = 0, year = 0;
    size_t p = low.find_first_of("0123456789");
    if (p == std::string::npos) return 0;
    day = std::atoi(low.c_str() + p);
    size_t comma = low.find(',');
    if (comma == std::string::npos) return 0;
    size_t yp = low.find_first_of("0123456789", comma);
    if (yp == std::string::npos) return 0;
    year = std::atoi(low.c_str() + yp);
    if (day < 1 || day > 31 || year < 2012) return 0;
    return year * 10000 + mon * 100 + day;
}

// Extract the "== Active events ==" section, find its {{Special event row}} blocks,
// select the one whose [start,end] window contains today, and map its title to a
// category ID. Falls back to the first recognised row if dates are unparseable.
static ActiveEventResult ParseActiveSpecialEvent(const std::string& wikitext, int todayYmd, bool allowUndated) {
    ActiveEventResult empty{"", 0};
    size_t h = wikitext.find("== Active events ==");
    if (h == std::string::npos) return empty;
    size_t sectionStart = h + 19;
    size_t sectionEnd = wikitext.find("\n== ", sectionStart);
    std::string section = wikitext.substr(sectionStart,
        (sectionEnd == std::string::npos ? wikitext.size() : sectionEnd) - sectionStart);

    const std::string ROW = "{{Special event row";
    size_t rp = section.find(ROW);
    if (rp == std::string::npos) return empty; // no active event

    // Return the active row's title even when no keyword matches (catId 0) — the
    // caller resolves the category by name, since some events (e.g. "Return to X")
    // only expose their category in the API while they are live.
    ActiveEventResult firstRow{"", 0};
    bool haveFirst = false;
    while (rp != std::string::npos) {
        size_t next = section.find(ROW, rp + ROW.size());
        std::string block = section.substr(rp,
            (next == std::string::npos ? section.size() : next) - rp);
        rp = next;

        std::string title = AeWikiField(block, "title");
        if (title.empty()) continue;

        std::string lowTitle = AeToLower(title);
        uint32_t catId = 0;
        for (const auto& kv : WIKI_EVENT_CATEGORY_KEYWORDS) {
            if (lowTitle.find(kv.first) != std::string::npos) { catId = kv.second; break; }
        }

        ActiveEventResult r{title, catId};
        int startYmd = AeParseWikiDate(AeWikiField(block, "start date"));
        int endYmd   = AeParseWikiDate(AeWikiField(block, "end date"));
        if (allowUndated && !haveFirst && (!startYmd || !endYmd)) { firstRow=r; haveFirst=true; }
        if (AlterEgo::WikiFreshness::DateMatches(startYmd,endYmd,todayYmd)) {
            return r; // dated window contains today — definitive
        }
    }
    return firstRow; // only an undated row from a fresh source may be a fallback
}
// Persist the validated candidate, never a projection already published to readers.
bool Coordinator::SaveAchGroupCache(nlohmann::json snapshot,int64_t epochSecs,bool complete,nlohmann::json& committed,bool retainCoverage) {
    std::lock_guard<std::mutex> persist(groupPersistMutex_);
    snapshot["fetch_time"]=epochSecs;
    return AlterEgo::Cache::WriteCatalog(AlterEgo::GW2API::GetDataDirectory(),
        AlterEgo::Cache::AchievementDataset::Groups, snapshot,0,complete,&committed,retainCoverage);
}

void Coordinator::LoadAchGroupCache() {
    try {
        auto snapshot = AlterEgo::Cache::ReadCatalog(AlterEgo::GW2API::GetDataDirectory(), AlterEgo::Cache::AchievementDataset::Groups);
        if (!snapshot) return;
        auto& j = *snapshot;

        // Restore the last-known categories immediately, even across the daily
        // reset. A stale snapshot is usable offline and is refreshed in the
        // background without blanking the navigation on every launch.
        const int64_t fetchEpoch = j.value("fetch_time", (int64_t)0);
        std::lock_guard<std::recursive_mutex> lock(progress.mutex);
        ++groupsGeneration_;

        if (j.contains("groups") && j["groups"].is_array()) {
            groups_.clear();
            for (const auto& gj : j["groups"]) {
                AchGroupDef g;
                g.id = gj.value("id", "");
                g.name = gj.value("name", "");
                g.description = gj.value("description", "");
                g.order = gj.value("order", 0);
                if (gj.contains("categories") && gj["categories"].is_array()) {
                    for (const auto& cid : gj["categories"]) g.categories.push_back(cid.get<uint32_t>());
                }
                groups_.push_back(std::move(g));
            }
        }

        if (j.contains("categories") && j["categories"].is_object()) {
            categories_.clear();
            for (auto& [key, cj] : j["categories"].items()) {
                AchCategoryDef c;
                c.id = cj.value("id", 0u);
                c.name = cj.value("name", "");
                c.description = cj.value("description", "");
                c.order = cj.value("order", 0);
                c.icon_url = cj.value("icon_url", "");
                if (cj.contains("achievements") && cj["achievements"].is_array()) {
                    for (const auto& aid : cj["achievements"]) c.achievements.push_back(aid.get<uint32_t>());
                }
                categories_[c.id] = std::move(c);
            }
        }

        // Build reverse lookup
        idToCategory_.clear();
        for (const auto& [catId, cat] : categories_) {
            for (uint32_t achId : cat.achievements) {
                idToCategory_[achId] = catId;
            }
        }

        // Relocate curated bonus-event categories the API misfiles
        ApplyBonusEventOverrides();

        // Build hidden category set
        hiddenCategories_.clear();
        for (const auto& g : groups_) {
            if (g.name == "Character Adventure Guide") {
                for (uint32_t cid : g.categories) hiddenCategories_.insert(cid);
            }
        }

        if (!groups_.empty() && !categories_.empty()) {
            groupsFetched_ = true;
            groupsFetchedAt_ = fetchEpoch;
        }
    } catch (...) {}
}

void Coordinator::LoadAchDefCache() {
    try {
        auto snapshot = AlterEgo::Cache::ReadCatalog(AlterEgo::GW2API::GetDataDirectory(), AlterEgo::Cache::AchievementDataset::Definitions);
        if (!snapshot) return;
        auto& j = *snapshot;
        std::lock_guard<std::recursive_mutex> lock(progress.mutex);
        ++catalogGeneration_;
        for (auto& [key, dj] : j.items()) {
            auto d=AlterEgo::AchievementDefinitions::DecodeStored(dj);
            if (d.id > 0) definitions_[d.id] = std::make_shared<const AchDef>(std::move(d));
        }
    } catch (...) {}
}

void Coordinator::LoadAchRelatedNames(){
    using namespace AlterEgo;
    const auto load=[](const char* dataset,std::map<uint32_t,AchRelatedName>& target){
        try{
            const auto saved=AdditionalCatalog::ReadCached(GW2API::GetDataDirectory(),dataset);
            std::map<uint32_t,AchRelatedName> names;
            for(const auto& def:saved.definitions){
                const auto row=AdditionalCatalog::Decode(dataset,def);
                const auto id=AchievementNames::Id(row.at("id"));
                AchRelatedName entry;
                if(row.contains("name")&&row.at("name").is_string())entry.name=row.at("name").get<std::string>();
                if(row.contains("icon")&&row.at("icon").is_string())entry.icon=row.at("icon").get<std::string>();
                names.emplace(id,std::move(entry));
            }
            target=std::move(names);
        }catch(...){
            if(APIDefs)APIDefs->Log(LOGL_WARNING,"AlterEgo","Optional achievement related metadata unavailable");
        }
    };
    load("titles",titleNames_);load("minis",miniNames_);
}
void Coordinator::LoadAchNameIndex() {
    // Reuse existing cached definitions without any network traffic at startup.
    try {
        auto snapshot = AlterEgo::Cache::ReadCatalog(AlterEgo::GW2API::GetDataDirectory(), AlterEgo::Cache::AchievementDataset::Names);
        if (snapshot) {
            std::unordered_map<uint32_t, std::string> loaded;
            for (const auto& [key, value] : snapshot->items()) {
                const auto id = AlterEgo::Cache::CatalogId(key);
                const auto name = value.get<std::string>();
                AlterEgo::AchievementNames::ObserveCommittedName(loaded,id,name);
            }
            std::lock_guard<std::recursive_mutex> lock(progress.mutex);
            nameIndex_ = std::move(loaded);
            ++catalogGeneration_;
        }
        nameIndexVerifiedAt_ = AlterEgo::Cache::ReadNameIndexVerification(AlterEgo::GW2API::GetDataDirectory());
    } catch (...) {}
    {
        std::lock_guard<std::recursive_mutex> lock(progress.mutex);
        for (const auto& [id, def] : definitions_) {
            if (id) nameIndex_.emplace(id, def->name);
        }
        nameIndexReady_ = !nameIndex_.empty();
        ++catalogGeneration_;
    }
}

// Only the canonical definition owner publishes committed observations. Every accepted definition also
// contributes its name to the shared catalog, including pinned/category fetches.
void Coordinator::PublishAchDefinition(const std::shared_ptr<const AchDef>& def) {
    if(!def||!def->id)return;
    std::lock_guard<std::recursive_mutex> lock(progress.mutex);
    AlterEgo::AchievementNames::ObserveCommittedName(nameIndex_,def->id,def->name);
    nameIndexReady_=true;
    definitions_[def->id]=def;
    ++catalogGeneration_;
}

// =========================================================================
// Achievement Tracker — API Fetch
// =========================================================================

void Coordinator::FetchAchGroups(bool manual) {
    if(!AlterEgo::AutoRefreshPolicy::AllowRequest(manual,AlterEgo::AutoRefreshPolicy::Dataset::PublicCatalog))return;
    if (groupsFetching_.exchange(true)) return;
    std::string priorStatus;
    {
        std::lock_guard<std::recursive_mutex> lock(progress.mutex);
        priorStatus=statusMessage_;
        statusMessage_ = "Fetching achievement groups...";
    }
    const auto restoreStatus=[this,priorStatus]{
        std::lock_guard<std::recursive_mutex> lock(progress.mutex);
        if(statusMessage_=="Fetching achievement groups..."||statusMessage_=="Fetching achievement categories...")statusMessage_=priorStatus;
        groupsFetching_=false;
    };
    AlterEgo::Background::Workers().Launch([this,manual,restoreStatus,priorStatus]() {
        AlterEgo::ApiActivity::ReasonScope reason(manual?AlterEgo::ApiActivity::Reason::Manual:AlterEgo::ApiActivity::Reason::Visible);
        namespace Names = AlterEgo::AchievementNames;
        const int64_t started = std::time(nullptr);
        Names::RetrievalEvidence evidence;
        bool observed=false,neutral=false;
        try {
            const auto get=[&](const std::string& path) {
                AlterEgo::Background::Checkpoint();
                auto reply=Skinventory::HttpClient::GetEx("https://api.guildwars2.com/v2/achievements/"+path);
                const bool accepted=AlterEgo::PublicSource::ResponseStatus(reply.status_code,path.find("?ids=all")!=std::string::npos);
                if(!accepted)evidence.Unqualified(reply);
                AlterEgo::Background::Checkpoint();
                if(!reply.HasFailureEvidence()){neutral=true;return nlohmann::json(nullptr);}
                observed|=reply.CompletedTransportAttempt();
                try{
                    if(!accepted)throw std::runtime_error("Achievement catalog HTTP failure");
                    auto value=AlterEgo::Untrusted::Parse(reply.body,AlterEgo::Untrusted::PublicApi);
                    if(!value.is_array())throw std::runtime_error("Invalid achievement catalog envelope");
                    return value;
                }catch(...){evidence.Unqualified(reply);throw;}
            };
            auto tryGet=[&](const std::string& path){try{return get(path);}catch(const AlterEgo::Background::Cancelled&){throw;}catch(const std::exception&){return nlohmann::json(nullptr);}};
            const auto groupIds=tryGet("groups");
            const auto gi=Names::GroupIndex<std::string>(groupIds,Names::GroupId);
            evidence.failed|=!groupIds.is_null()&&!gi;
            const auto groupRows=tryGet("groups?ids=all");
            const auto qualifiedGroups=Names::NormalizeGroupRows(gi,groupRows);
            evidence.failed|=!groupRows.is_null()&&!qualifiedGroups.complete;
            {
                std::lock_guard<std::recursive_mutex> lock(progress.mutex);
                statusMessage_ = "Fetching achievement categories...";
            }
            const auto categoryIds=tryGet("categories");
            const auto ci=Names::GroupIndex<uint32_t>(categoryIds,Names::Id);
            evidence.failed|=!categoryIds.is_null()&&!ci;
            const auto categoryRows=tryGet("categories?ids=all");
            const auto qualifiedCategories=Names::NormalizeCategoryRows(ci,categoryRows);
            evidence.failed|=!categoryRows.is_null()&&!qualifiedCategories.complete;
            auto normalized=Names::QualifyGroupCatalog(gi,ci,qualifiedGroups,qualifiedCategories,false);
            evidence.failed|=normalized.membershipInvalid;
            const auto stableGroups=[&]{
                const auto closing=tryGet("groups");
                const bool match=gi==Names::GroupIndex<std::string>(closing,Names::GroupId);
                if(!match&&!closing.is_null())evidence.failed=true;
                return match;
            };
            const auto stableCategories=[&]{
                const auto closing=tryGet("categories");
                const bool match=ci==Names::GroupIndex<uint32_t>(closing,Names::Id);
                if(!match&&!closing.is_null())evidence.failed=true;
                return match;
            };
            const bool stable=gi&&ci&&stableGroups()&&stableCategories();
            if(!observed){
                if(evidence.failed)throw std::runtime_error("Achievement catalog retrieval failed locally");
                restoreStatus();return;
            }
            normalized.complete=normalized.sourceComplete&&stable;
            // Row and membership qualification preceded the closing requests.
            // A deferred closing index cannot suppress independent failures.
            evidence.failed|=!normalized.complete&&!neutral;
            nlohmann::json projected;
            AlterEgo::Background::Checkpoint();
            if(!SaveAchGroupCache(normalized.projection,started,normalized.complete,projected,evidence.RetainCoverage(neutral,normalized.complete)))
                throw std::runtime_error("Could not save achievement group/category cache");
            std::vector<AchGroupDef> groups;
            for(const auto& row:projected.at("groups")) {
                AchGroupDef g;
                g.id=row.at("id").get<std::string>();
                g.name=row.at("name").get<std::string>();
                g.description=row.value("description","");
                g.order=row.value("order",0);
                for(const auto& id:row.at("categories")) g.categories.push_back(Names::Id(id));
                groups.push_back(std::move(g));
            }
            std::unordered_map<uint32_t,AchCategoryDef> cats;
            std::unordered_map<uint32_t,uint32_t> idToCat;
            for(const auto& row:projected.at("categories")) {
                AchCategoryDef c;
                c.id=Names::Id(row.at("id"));
                c.name=row.at("name").get<std::string>();
                c.description=row.value("description","");
                c.order=row.value("order",0);
                c.icon_url=row.value("icon_url","");
                for(const auto& id:row.at("achievements")){
                    const auto achievement=Names::Id(id);
                    c.achievements.push_back(achievement);
                    idToCat[achievement]=c.id;
                }
                cats.emplace(c.id,std::move(c));
            }
            AlterEgo::Background::Checkpoint();

            {
                std::lock_guard<std::recursive_mutex> lock(progress.mutex);
                groups_=std::move(groups);
                categories_=std::move(cats);
                idToCategory_=std::move(idToCat);
                ApplyBonusEventOverrides();
                hiddenCategories_.clear();
                for(const auto& g:groups_)
                    if(g.name=="Character Adventure Guide")
                        for(uint32_t cid:g.categories) hiddenCategories_.insert(cid);
                groupsFetchedAt_=projected.value("fetch_time",int64_t(0));
                groupsFetched_=!groups_.empty()&&!categories_.empty();
                ++groupsGeneration_;
                groupsFetching_=false;
                statusMessage_=normalized.complete?"":(neutral&&!evidence.failed?priorStatus:"Achievement group/category refresh incomplete; valid records retained");
                if(normalized.complete)groupsFailed_=false;
                else if(evidence.failed||!neutral)groupsFailed_=true;
            }
            FetchActiveSpecialEvent();
        } catch(const AlterEgo::Background::Cancelled&) {
            if(!evidence.failed){restoreStatus();return;}
            std::lock_guard<std::recursive_mutex> lock(progress.mutex);
            statusMessage_="Achievement group/category refresh incomplete; cached catalog retained";
            groupsFailed_=true;
            groupsFetching_=false;
        } catch(...) {
            std::lock_guard<std::recursive_mutex> lock(progress.mutex);
            statusMessage_="Achievement group/category refresh incomplete; cached catalog retained";
            groupsFailed_=true;
            groupsFetching_=false;
        }
    }, restoreStatus);
}

void Coordinator::FetchActiveSpecialEvent() {
    namespace W=AlterEgo::WikiFreshness;
    const auto now=static_cast<int64_t>(std::time(nullptr));
    const bool automatic=AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::PublicCatalog);
    if(!W::SpecialCheckDue(activeEventNextCheck_.load(),activeEventLastCheck_.load(),now,automatic&&!activeEventLastPolicyEnabled_.load())||activeEventFetching_.exchange(true))return;
    activeEventLastCheck_=now;activeEventLastPolicyEnabled_=automatic;
    // The busy flag is the local admission gate; only actual retrieval
    // evidence may establish a durable or hour-long retry cooldown.
    AlterEgo::Background::Workers().Launch([this]() {
        const auto now=static_cast<int64_t>(std::time(nullptr));
        W::Stamp stamp;
        std::optional<bool> eventOutcome;
        std::string wikitext;
        namespace WC=AlterEgo::Cache::Wiki;
        const auto root=AlterEgo::GW2API::GetDataDirectory();
        try {
            auto snapshot=WC::WithDb(root,[&](auto& db){return WC::ReadSpecialEvent(db,now);});
            stamp=snapshot.stamp;wikitext=std::move(snapshot.body);
        }catch(...){stamp={};wikitext.clear();}
        if(AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::PublicCatalog)&&W::Due(stamp,now,W::SpecialInterval,W::SpecialRetry)){
            const auto cancelled=[]{
                return AlterEgo::Background::Workers().Stopping()||
                    !AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::PublicCatalog);
            };
            auto candidate=stamp;
            bool attempted=false,reportFailure=true;
            const auto record=[&]{
                if(!attempted||cancelled())return;
                stamp.attempt=candidate.attempt;
                WC::WithDb(root,[&](auto& db){
                    if(!cancelled())WC::MarkSpecialEventAttempt(db,stamp.attempt,std::time(nullptr));
                });
            };
            AlterEgo::Background::CompletedAttempt failure(cancelled,record);
            try{
                const auto response=Skinventory::HttpClient::GetWikiEx(
                    "https://wiki.guildwars2.com/api.php?action=parse&page=Special_event&prop=wikitext&format=json",cancelled);
                AlterEgo::Background::Checkpoint();
                if(cancelled()||response.Neutral())throw AlterEgo::Background::Cancelled{};
                attempted=W::ObserveAttempt(candidate,response,now,std::time(nullptr));
                // A successful HTTP reply with a rejected observation clock
                // is not itself a failed retrieval. Real transport/setup or
                // subsequent qualification errors remain explicit evidence.
                reportFailure=response.HasFailureEvidence()&&(attempted||response.status_code!=200);
                if(!attempted||response.status_code!=200)throw std::runtime_error("Wiki special event HTTP failure");
                auto j=AlterEgo::Untrusted::Parse(response.body,AlterEgo::Untrusted::Wiki);
                const auto& parsed=j.at("parse");
                auto body=parsed.at("wikitext").at("*").get<std::string>();
                if(parsed.at("title").get<std::string>()!="Special event"||!W::ValidSpecialBody(body))
                    throw std::runtime_error("Invalid Wiki special event page");
                AlterEgo::Background::Checkpoint();
                if(cancelled())throw AlterEgo::Background::Cancelled{};
                candidate.success=static_cast<int64_t>(std::time(nullptr));
                WC::WithDb(root,[&](auto& db){
                    if(cancelled())throw AlterEgo::Background::Cancelled{};
                    WC::StoreSpecialEventVerified(db,{candidate,body},std::time(nullptr));
                });
                wikitext=std::move(body);stamp=candidate;eventOutcome=false;failure.Dismiss();
            }catch(const AlterEgo::Background::Cancelled&){
                failure.Dismiss();
                AlterEgo::Background::Checkpoint(); // policy deferral retains the cached page
            }
            catch(...){if(reportFailure)eventOutcome=true;failure.Finish(); /* retain original successful observation */ }
        }
        const auto finished=static_cast<int64_t>(std::time(nullptr));
        const bool fresh=W::SpecialFresh(stamp,finished);
        activeEventNextCheck_=W::SpecialNextCheck(stamp,finished,AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::PublicCatalog));
        {
            std::lock_guard<std::recursive_mutex> lock(progress.mutex);
            activeEventSuccess_=stamp.success;activeEventAttempt_=stamp.attempt;
            if(eventOutcome)activeEventFailed_=*eventOutcome;
            // Neutral work preserves explicit session failure; persisted evidence is qualified at inspection.
        }
        if(wikitext.empty()){activeEventFetching_=false;return;}

        // Today's date as YYYYMMDD (local time — event windows are day-granular).
        std::time_t tt = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
        std::tm lt{};
#ifdef _WIN32
        localtime_s(&lt, &tt);
#else
        lt = *std::localtime(&tt);
#endif
        int todayYmd = (lt.tm_year + 1900) * 10000 + (lt.tm_mon + 1) * 100 + lt.tm_mday;

        ActiveEventResult res = ParseActiveSpecialEvent(wikitext, todayYmd, fresh);

        {
            std::lock_guard<std::recursive_mutex> lock(progress.mutex);
            // Tidy the display name (drop a leading "Bonus Event: ").
            std::string display = res.name;
            const std::string pfx = "Bonus Event: ";
            if (display.rfind(pfx, 0) == 0) display = display.substr(pfx.size());

            uint32_t catId = res.catId;
            // Fallback: resolve the category by name against the live category set.
            // Handles events whose category only appears in the API while active
            // (e.g. "Return to End of Dragons"), and any event the keyword map misses.
            if (catId == 0 && !display.empty()) {
                std::string want = AeToLower(display);
                for (const auto& kv : categories_) {
                    if (AeToLower(kv.second.name) == want) { catId = kv.first; break; }
                }
            }

            if (display.empty()) {
                activeMain_.clear();
                activeEvent_.clear();
            } else {
                activeEvent_ = display;
                if (catId != 0 && categories_.count(catId))
                    activeMain_ = { catId };
                else
                    activeMain_.clear(); // name-only banner (no tracked category)
            }
            activeDaily_.clear(); // wiki path drives main category only
            activeEventFetching_ = false;
        }
    }, [this] {
        // A rejected launch is a local scheduling outcome, not a Wiki attempt.
        activeEventNextCheck_=std::max(activeEventNextCheck_.load(),static_cast<int64_t>(std::time(nullptr))+W::SpecialLocalRetry);
        activeEventFetching_ = false;
    });
}

int64_t Coordinator::AchievementRefreshInterval(){
    std::lock_guard<std::recursive_mutex> lock(progress.mutex);
    return !pinned.empty()?AlterEgo::RefreshEngine::ObjectiveSeconds():AlterEgo::RefreshEngine::BrowseSeconds;
}
bool Coordinator::IsAchCategoryRefreshDue(AccountProvider getAccount,uint32_t catId) {
    (void)catId;
    return AlterEgo::NativeProgress::AchievementDue(getAccount(),
        progress.cacheSavedAt,AchievementRefreshInterval());
}

std::vector<uint32_t> Coordinator::AchCategoryIds(uint32_t catId){
    std::lock_guard<std::recursive_mutex> lock(progress.mutex);
    const auto it=categories_.find(catId);
    return it==categories_.end()?std::vector<uint32_t>{}:it->second.achievements;
}
void Coordinator::RequestCategoryDefinitions(uint32_t catId,bool manual){
    namespace Definitions=AlterEgo::AchievementDefinitions;
    const auto ids=AchCategoryIds(catId);
    Definitions::Request(ids,manual,manual||AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::PublicCatalog),
        manual?AlterEgo::ApiActivity::Reason::Manual:AlterEgo::ApiActivity::Reason::Visible);
    categoryFetching_=Definitions::Pending(ids);
}
void Coordinator::FetchAchCategoryDefs(AccountProvider getAccount,uint32_t catId,bool automatic){
    const auto account=getAccount();
    const auto credential=AlterEgo::NativeAccounts::FindLinked(account);
    uint64_t catalogRevision;
    {
        std::lock_guard<std::recursive_mutex> lock(progress.mutex);
        if(!categories_.count(catId))return;
        catalogRevision=groupsGeneration_;
    }
    categoryDemand_=AlterEgo::AchievementNames::CategoryDemand{account,credential.generation,++demandRevision_,catalogRevision,catId,automatic};
    RequestCategoryDefinitions(catId,!automatic);
}

void Coordinator::AdoptVerified(const std::string& account,
        const std::shared_ptr<const Cache::AchievementSnapshot>& snapshot,const std::vector<uint32_t>& ids){
        std::lock_guard<std::recursive_mutex> lock(progress.mutex);
        if(!snapshot||progress.cachedAccount!=account||
           (progress.verifiedProgress&&progress.verifiedProgress->observedUs>snapshot->observedUs))return;
        std::unordered_map<uint32_t,AchProgress> next;
        for(const auto& [id,source]:snapshot->entries){
            auto p=source;
            if(p.done&&p.max>0&&p.current<p.max){
                auto def=definitions_.find(id);
                if(def!=definitions_.end()){
                    const auto& flags=def->second->flags;
                    if(std::find(flags.begin(),flags.end(),"Repeatable")!=flags.end()&&
                       !AchievementPresentation::Recurring(*def->second))p.done=false;
                }
            }
            next.emplace(id,std::move(p));
        }
        for(auto it=progress.optimisticTime.begin();it!=progress.optimisticTime.end();){
            auto old=progress.progress.find(it->first);auto incoming=next.find(it->first);
            const AchProgress empty;
            const auto& source=incoming==next.end()?empty:incoming->second;
            if(old!=progress.progress.end()&&std::chrono::steady_clock::now()-it->second.received<std::chrono::minutes(10)&&
               AchievementPresentation::RetainLocalProgress(it->second.observedUs,snapshot->observedUs,
                   old->second.repeated,old->second.current,old->second.done,
                   source.repeated,source.current,source.done)){
                auto p=old->second;
                if(incoming!=next.end()&&source.repeated==p.repeated)
                    p.completed_bits.insert(source.completed_bits.begin(),source.completed_bits.end());
                next[it->first]=std::move(p);++it;
            }else it=progress.optimisticTime.erase(it);
        }
        const auto zero=[&](uint32_t id){if(!next.count(id)){AchProgress p;p.id=id;p.sourceFields=Cache::AchievementProgress::Current|Cache::AchievementProgress::Repeated|Cache::AchievementProgress::Bits;next.emplace(id,p);}};
        for(auto id:ids)zero(id);
        for(const auto& [catId,cat]:categories_){(void)catId;for(auto id:cat.achievements)zero(id);}
        for(auto id:pinned)zero(id);
        const bool newlyVerified=snapshot->observedUs>0&&(!progress.verifiedProgress||
            snapshot->observedUs>progress.verifiedProgress->observedUs);
        progress.verifiedProgress=snapshot;
        progress.progress=std::move(next);progress.needsInitialFullLoad=false;progress.manualInitialScan=false;
        progress.cacheSavedAt=snapshot->fetchedAt;progress.loadedSnapshotAt=snapshot->fetchedAt;
        progress.lastQuery=std::chrono::steady_clock::now();
        if(newlyVerified){progress.refreshSuccessUntil=progress.lastQuery+std::chrono::seconds(4);progress.refreshError.clear();}
        ++progress.generation;progress.dirty=true;
}

void Coordinator::SendAchProgressQuery(AccountProvider getAccount,uint32_t selectedCategory,const std::vector<uint32_t>& ids,bool automatic,uint32_t categoryId,const AlterEgo::AchievementNames::CategoryDemand* demand){
    if(!APIDefs||(automatic&&!AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::Achievements)))return;
    const std::string account=getAccount();
    if(account.empty())return;
    const auto credential=AlterEgo::NativeAccounts::FindLinked(account);
    uint64_t generation;
    {
        std::lock_guard<std::recursive_mutex> lock(progress.mutex);
        if(account!=progress.cachedAccount||progress.fetching)return;
        if(demand&&!demand->Matches(account,credential.generation,demandRevision_,groupsGeneration_,selectedCategory))return;
        if(automatic&&!AlterEgo::NativeProgress::AchievementDue(account,progress.cacheSavedAt,AchievementRefreshInterval()))return;
        if(progress.refreshCredentialGeneration!=credential.generation){
            progress.refreshCredentialGeneration=credential.generation;progress.refreshError.clear();progress.refreshSuccessUntil={};
        }
        generation=++progress.requestGeneration;progress.fetching=true;progress.queryStartMs=MonotonicMs();
        if(categoryId)progress.categoryRefreshAt[categoryId]=std::chrono::steady_clock::now();
    }
    const auto interval=AchievementRefreshInterval();
    AlterEgo::Background::Workers().Launch([this,account,credential,generation,automatic,ids,interval,authorization=AlterEgo::AutoRefreshPolicy::Admission{}]{
        const AlterEgo::AutoRefreshPolicy::Dispatch dispatch(authorization,!automatic,AlterEgo::AutoRefreshPolicy::Dataset::Achievements);
        try{
        auto result=AlterEgo::NativeProgress::FetchAchievements(AlterEgo::GW2API::GetDataDirectory(),credential,!automatic,interval);
        const bool accepted=AlterEgo::NativeAccounts::CommitIfCurrent(credential,[&]{
        std::lock_guard<std::recursive_mutex> lock(progress.mutex);
        if(generation!=progress.requestGeneration||progress.cachedAccount!=account)return true;
        progress.fetching=false;progress.queryStartMs=0;
        if(AlterEgo::Background::Workers().Stopping())return true;
        if(result.deferred||credential.id!=account||!credential.permissions.count("progression"))return true; // admission/access are not failed retrievals.
        if(!result.snapshot){
            // The credential-qualified broker owns retrieval failure and retry.
            // Do not copy its error into the coordinator's local watchdog state.
            return true;
        }
        AdoptVerified(account,result.snapshot,ids);
        return true;
        });
        if(!accepted){std::lock_guard<std::recursive_mutex> lock(progress.mutex);if(generation==progress.requestGeneration&&progress.cachedAccount==account){progress.fetching=false;progress.queryStartMs=0;}}
        }catch(const AlterEgo::Background::Cancelled&){throw;}
        catch(...){
            std::lock_guard<std::recursive_mutex> lock(progress.mutex);
            if(generation==progress.requestGeneration&&progress.cachedAccount==account){
                progress.fetching=false;progress.queryStartMs=0;progress.refreshError="Achievement refresh failed; cached progress retained";
            }
        }
    },[this,generation]{std::lock_guard<std::recursive_mutex> lock(progress.mutex);if(generation==progress.requestGeneration){progress.fetching=false;progress.queryStartMs=0;}});
}

void Coordinator::FinishAchNameIndex(const std::string& error,bool cancelled) {
    std::lock_guard<std::recursive_mutex> lock(progress.mutex);
    nameIndexStatus_.clear();
    auto retry=nameIndexRetryAt_.load();
    AlterEgo::AchievementNames::ApplyNameIndexOutcome(nameIndexError_,retry,error,cancelled,std::time(nullptr));
    nameIndexRetryAt_=retry;
    nameIndexFetching_ = false;
}

void Coordinator::FetchAchNameIndex(bool full) {
    if(!AlterEgo::AutoRefreshPolicy::AllowRequest(full,AlterEgo::AutoRefreshPolicy::Dataset::PublicCatalog))return;
    if (nameIndexFetching_.exchange(true)) return;
    {
        std::lock_guard<std::recursive_mutex> lock(progress.mutex);
        nameIndexStatus_ = "Checking achievement IDs...";
    }
    AlterEgo::AchievementDefinitions::Plan baseline;
    try{if(full)baseline=AlterEgo::AchievementDefinitions::SnapshotStamps();}
    catch(...){FinishAchNameIndex({},true);return;}
    AlterEgo::Background::Workers().Launch([this,full,baseline]() {
        namespace Names=AlterEgo::AchievementNames;
        namespace Definitions=AlterEgo::AchievementDefinitions;
        AlterEgo::ApiActivity::ReasonScope reason(full?AlterEgo::ApiActivity::Reason::Manual:AlterEgo::ApiActivity::Reason::Visible);
        bool complete=false;
        Names::RetrievalEvidence evidence;
        Skinventory::HttpResponse indexReply;
        bool indexQualified=false;
        std::string error;
        size_t planned=0,incompleteBatches=0;
        try {
            indexReply=Skinventory::HttpClient::GetEx("https://api.guildwars2.com/v2/achievements");
            AlterEgo::Background::Checkpoint();
            if(indexReply.Neutral())throw AlterEgo::Background::Cancelled{};
            if(!AlterEgo::PublicSource::ResponseStatus(indexReply.status_code,false))throw std::runtime_error("Achievement index HTTP "+std::to_string(indexReply.status_code));
            const auto ids=Names::ParseIds(AlterEgo::Untrusted::Parse(indexReply.body,AlterEgo::Untrusted::PublicApi));
            indexQualified=true;
            std::vector<uint32_t> pending;
            {
                std::lock_guard<std::recursive_mutex> lock(progress.mutex);
                pending=Names::Plan(ids,nameIndex_,full);
                planned=pending.size();
                nameIndexStatus_="Retrieving achievement definitions (0/"+std::to_string(pending.size())+")...";
            }
            Definitions::Plan fullPlan;
            if(full)for(auto id:pending){auto it=baseline.find(id);fullPlan.emplace(id,it==baseline.end()?0:it->second);}
            complete=true;
            for(size_t start=0;start<pending.size();start+=Names::BatchSize){
                AlterEgo::Background::Checkpoint();
                const auto end=std::min(start+Names::BatchSize,pending.size());
                std::vector<uint32_t> batch(pending.begin()+start,pending.begin()+end);
                if(!full){
                    std::lock_guard<std::recursive_mutex> lock(progress.mutex);
                    batch=Names::Plan(batch,nameIndex_,false);
                }
                if(!batch.empty()&&Definitions::AcquirePlanned(batch,full?fullPlan:Definitions::MakePlan(batch,false,true),full,Definitions::SendApi,&evidence).size()!=batch.size()){
                    complete=false;++incompleteBatches;
                }
                {
                    std::lock_guard<std::recursive_mutex> lock(progress.mutex);
                    nameIndexStatus_="Retrieving achievement definitions ("+std::to_string(end)+"/"+std::to_string(pending.size())+")...";
                }
                if(end<pending.size())AlterEgo::Background::Pause(std::chrono::milliseconds(200));
            }
        }catch(const AlterEgo::Background::Cancelled&){
            if(!indexQualified&&!AlterEgo::PublicSource::ResponseStatus(indexReply.status_code,false))evidence.Unqualified(indexReply);
            FinishAchNameIndex(evidence.failed?"Achievement definition check incomplete; cached definitions retained.":std::string{},!evidence.failed);
            return;
        }
        catch(const nlohmann::json::exception&){complete=false;if(APIDefs)APIDefs->Log(LOGL_WARNING,"AlterEgo","Invalid achievement index JSON");}
        catch(const std::exception& e){complete=false;if(APIDefs)APIDefs->Log(LOGL_WARNING,"AlterEgo",std::string(e.what()).substr(0,256).c_str());}
        catch(...){complete=false;}
        if(!indexQualified)evidence.Unqualified(indexReply);
        if(AlterEgo::Background::Workers().Stopping()){
            FinishAchNameIndex(evidence.failed?"Achievement definition check incomplete; cached definitions retained.":std::string{},!evidence.failed);
            return;
        }
        if(complete){
            const int64_t verifiedAt=std::time(nullptr);
            if(AlterEgo::Cache::VerifyAchievementIdIndex(AlterEgo::GW2API::GetDataDirectory(),verifiedAt))
                nameIndexVerifiedAt_=std::max(nameIndexVerifiedAt_.load(),verifiedAt);
            else {evidence.failed=true;error="Could not save achievement catalog verification; retry from the Achievements menu.";}
        }else error="Achievement definition check incomplete; cached definitions retained. Retry from the Achievements menu.";
        const bool paused=!complete&&!evidence.failed;
        if(!paused&&!error.empty()&&APIDefs){
            const auto message=error+" Planned IDs: "+std::to_string(planned)+", incomplete batches: "+std::to_string(incompleteBatches);
            APIDefs->Log(LOGL_WARNING,"AlterEgo",message.c_str());
        }
        FinishAchNameIndex(error,paused);
    }, [this] { FinishAchNameIndex({},true); });
}
void Coordinator::FetchPinnedAchDefs() {
    std::vector<uint32_t> ids;
    {std::lock_guard<std::recursive_mutex> lock(progress.mutex);ids=pinned;}
    AlterEgo::AchievementDefinitions::Request(ids,false,
        AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::PublicCatalog),AlterEgo::ApiActivity::Reason::Objective);
}

AchFrame Coordinator::CaptureFrame() {
    std::lock_guard<std::recursive_mutex> lock(progress.mutex);
    AchFrame frame;
    frame.catalogRevision=catalogGeneration_.load();
    frame.groupsRevision=groupsGeneration_;
    frame.progressRevision=progress.generation.load();
    frame.catalog=catalogSnapshot_.Acquire(frame.catalogRevision,[this]{
        AchCatalogFrame next{definitions_,nameIndex_,{}};
        next.reverseNames.reserve(nameIndex_.size());
        // Exact-name navigation requires a unique candidate.
        for(const auto& [id,name]:nameIndex_)
            if(AlterEgo::AchievementNames::SearchableName(name))AlterEgo::AchievementPresentation::ObserveName(next.reverseNames,name,id);
        return next;
    });
    frame.groups=groupsSnapshot_.Acquire(frame.groupsRevision,[this]{
        return AchGroupsFrame{groups_,categories_,idToCategory_,hiddenCategories_};
    });
    frame.progress=progressSnapshot_.Acquire(frame.progressRevision,[this]{return progress.progress;});
    frame.verifiedProgress=progress.verifiedProgress;
    frame.pinned=pinned;
    frame.activeMain=activeMain_;
    frame.activeDaily=activeDaily_;
    frame.activeEvent=activeEvent_;
    return frame;
}

void Coordinator::ObservePopoutDemand(bool demand,AccountProvider getAccount,uint32_t selectedCategory){
    if(demand){
        const auto now=std::chrono::steady_clock::now();
        if(!hadPopoutDemand_||now-lastPopoutDefinitionCheck_>=std::chrono::seconds(2)){
            lastPopoutDefinitionCheck_=now;FetchPinnedAchDefs();
        }
        PollAchievementDemand(getAccount,selectedCategory);
    }
    hadPopoutDemand_=demand;
}
void Coordinator::RefreshPinnedProgress(AccountProvider getAccount,uint32_t selectedCategory){
    std::vector<uint32_t> pinnedCopy;
    {
        std::lock_guard<std::recursive_mutex> lock(progress.mutex);
        pinnedCopy=pinned;
    }
    if(!pinnedCopy.empty())SendAchProgressQuery(getAccount,selectedCategory,pinnedCopy);
}

// One account-wide tick shared by actual rendered consumers. Never use
// remembered tab IDs or an empty tracker as evidence of current demand.
void Coordinator::PollAchievementDemand(AccountProvider getAccount,uint32_t selectedCategory) {
    const auto now=std::chrono::steady_clock::now();
    if(AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::Achievements)&&
       !progress.fetching&&AlterEgo::GW2API::GetAccountStatus()==AlterEgo::AccountStatus::Ready&&
       now-lastDemandCheck_>=std::chrono::seconds(2)){
        lastDemandCheck_=now;
        if(IsAchCategoryRefreshDue(getAccount,selectedCategory))SendAchProgressQuery(getAccount,selectedCategory,{},true);
    }
}

void Coordinator::Restore(){
    LoadAchGroupCache();
    LoadAchDefCache();
    LoadAchRelatedNames();
    LoadAchNameIndex();
    AlterEgo::AchievementDefinitions::Configure(AlterEgo::GW2API::GetDataDirectory(),definitions_,[this](const std::shared_ptr<const AchDef>& def){PublishAchDefinition(def);},
        [](const std::string& message){if(APIDefs)APIDefs->Log(LOGL_WARNING,"AlterEgo",message.c_str());});
}

void Coordinator::PollBrowser(AccountProvider getAccount,uint32_t selectedCategory,int64_t resetEpoch){
    PollAchievementDemand(getAccount,selectedCategory);
    // Cached groups remain visible immediately on startup. Refresh stale
    // groups/categories after a daily reset instead of discarding the file.
    // Back off failed fetches to avoid retrying on every rendered frame.
    {
        const auto now = std::chrono::steady_clock::now();
        const auto eligibility=AchievementNames::GroupEligibility(groupsFetched_,groupsFetchedAt_,resetEpoch,
            std::time(nullptr),lastGroupRefreshAttempt_,now);
        if (AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::PublicCatalog)&&eligibility.due&&!groupsFetching_) {
            lastGroupRefreshAttempt_ = now;
            FetchAchGroups();
        }
    }
    if (!nameIndexFetching_ && AlterEgo::AchievementNames::Due(
            nameIndexVerifiedAt_.load(), std::time(nullptr), nameIndexRetryAt_.load(),
            AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::PublicCatalog))) {
        FetchAchNameIndex();
    }
    if (groupsFetched_ && !activeEventFetching_ &&
        AlterEgo::WikiFreshness::SpecialCheckDue(activeEventNextCheck_.load(),activeEventLastCheck_.load(),std::time(nullptr),
             AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::PublicCatalog)&&!activeEventLastPolicyEnabled_.load())) {
        FetchActiveSpecialEvent();
    }

    // Cache is restored globally on startup/account selection, regardless of
    // whether this tab is visible. Only schedule the new account's refresh here.
    if (progress.needRequery && !progress.fetching) {
        progress.needRequery = false;
        std::vector<uint32_t> pinnedCopy;
        {
            std::lock_guard<std::recursive_mutex> lock(progress.mutex);
            pinnedCopy = pinned;
        }
        if (AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::Achievements) && !pinnedCopy.empty()) {
            SendAchProgressQuery(getAccount,selectedCategory,pinnedCopy, true);
        }
        // The active category is handled by the 30-minute per-category timer
        // below, after the pinned query finishes. Do not force a global reload.
    }

    // Consume only the current rendered browser's demand, never a worker continuation.
    if(categoryDemand_&&!progress.fetching){
        const auto demand=*categoryDemand_;
        const auto account=getAccount();
        const auto credential=AlterEgo::NativeAccounts::FindLinked(account);
        uint64_t catalogRevision;
        {std::lock_guard<std::recursive_mutex> lock(progress.mutex);catalogRevision=groupsGeneration_;}
        if(!demand.Matches(account,credential.generation,demandRevision_,catalogRevision,selectedCategory))
            categoryDemand_.reset();
        else{
            const auto ids=AchCategoryIds(demand.category);
            if(!AlterEgo::AchievementDefinitions::Pending(ids)){
                categoryDemand_.reset();
                if(!ids.empty()&&(!demand.automatic||IsAchCategoryRefreshDue(getAccount,demand.category)))
                    SendAchProgressQuery(getAccount,selectedCategory,ids,demand.automatic,demand.category,&demand);
            }
        }
    }
}

void Coordinator::ObserveBrowserSelection(AccountProvider getAccount,AccountProvider getCacheAccount,uint32_t selectedCategory,bool searchEmpty){
    if(searchEmpty&&selectedCategory){
        const auto now=std::chrono::steady_clock::now();
        if(now-lastBrowserDefinitionCheck_>=std::chrono::seconds(2)){
            lastBrowserDefinitionCheck_=now;RequestCategoryDefinitions(selectedCategory,false);
        }
    }else categoryFetching_=false;

    // A full native account snapshot needs one request, not one per category.
    if(progress.needsInitialFullLoad&&!progress.fetching&&!categoryFetching_&&
       (AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::Achievements)||progress.manualInitialScan)){
        const auto account=getCacheAccount();
        const auto now=std::chrono::steady_clock::now();
        if(!account.empty()&&(lastInitialAccount_!=account||lastInitialAttempt_==std::chrono::steady_clock::time_point{}||
            now-lastInitialAttempt_>=std::chrono::seconds(30))){
            lastInitialAccount_=account;lastInitialAttempt_=now;SendAchProgressQuery(getAccount,selectedCategory,{},!progress.manualInitialScan);
        }
    }
}

void Coordinator::ManualRefresh(AccountProvider getAccount,uint32_t selectedCategory){
        {
            std::lock_guard<std::recursive_mutex> lock(progress.mutex);
            ++progress.requestGeneration;
            progress.fetching = false; // invalidate a replaced request
            progress.queryStartMs = 0;
        }
        // A manual refresh targets the selected category, not every category.
        // Only rebuild public group definitions if they have never been cached.
        if (!groupsFetched_) FetchAchGroups(true);
        if (progress.needsInitialFullLoad) progress.manualInitialScan = true;
        if (selectedCategory > 0) {
            FetchAchCategoryDefs(getAccount,selectedCategory);
        } else {
            std::vector<uint32_t> pinnedCopy;
            {
                std::lock_guard<std::recursive_mutex> lock(progress.mutex);
                pinnedCopy = pinned;
            }
            SendAchProgressQuery(getAccount,selectedCategory,pinnedCopy);
        }
}

void Coordinator::PollTimeout(){
    // native API can drop a progress response (or an addon can be reloaded during a
    // query). Never leave the Achievements Refresh action stuck indefinitely.
    if (progress.fetching) {
        const long long started = progress.queryStartMs.load();
        if (started > 0 && MonotonicMs() - started > 120000) {
            std::lock_guard<std::recursive_mutex> lock(progress.mutex);
            if(progress.fetching&&progress.queryStartMs==started){
                ++progress.requestGeneration;
                progress.fetching = false;
                progress.queryStartMs = 0;
                progress.refreshError = "Achievement progress timed out. Click Refresh to retry.";
            }
        }
    }
}

RefreshStatus::Aggregate Coordinator::InspectDefinitions(uint32_t category,int64_t now,bool pins){
    std::vector<uint32_t> ids;
    {std::lock_guard<std::recursive_mutex> lock(progress.mutex);if(pins)ids=pinned;else if(auto it=categories_.find(category);it!=categories_.end())ids=it->second.achievements;}
    return AchievementDefinitions::Inspect(std::move(ids),now);
}

Coordinator::Status Coordinator::ReadStatus(const std::string& account,int64_t now,int64_t resetEpoch){
    namespace R=AlterEgo::RefreshStatus;
    namespace F=AlterEgo::RefreshEngine;
    namespace P=AlterEgo::AutoRefreshPolicy;
    Status status;
    const auto credential=AlterEgo::NativeAccounts::FindLinked(account);
    const bool ready=AlterEgo::NativeAccounts::Ready();
    int64_t interval=0;
    std::vector<uint32_t> activePins;
    {
        std::lock_guard<std::recursive_mutex> lock(progress.mutex);
        interval=pinned.empty()?F::BrowseSeconds:F::ObjectiveSeconds();
        const bool current=account==progress.cachedAccount&&!progress.switchingAccount;
        status.account=R::TimedScope(current?progress.cacheSavedAt.load():0,0,now,interval,P::Enabled(P::Dataset::Achievements));
        status.account.access=!ready||account.empty()?R::Access::NoAPI:credential.id!=account?R::Access::Unverified:
            !credential.permissions.count("progression")?R::Access::Denied:R::Access::Allowed;
        if(current&&progress.refreshCredentialGeneration==credential.generation){
            status.account.phase=progress.fetching?R::Phase::Working:R::Phase::Idle;
            status.account.error=progress.refreshError;status.account.failed=!status.account.error.empty();
            status.successUntil=progress.refreshSuccessUntil;
        }
        const bool publicAutomatic=P::Enabled(P::Dataset::PublicCatalog);
        status.names=R::TimedScope(nameIndexVerifiedAt_.load(),0,now,AchievementNames::RefreshInterval,publicAutomatic);
        status.names.phase=nameIndexFetching_?R::Phase::Working:R::Phase::Idle;
        status.names.error=nameIndexError_;status.names.failed=!nameIndexError_.empty();
        const auto retry=nameIndexRetryAt_.load();
        if(retry>now)status.names.eligibility={F::WaitReason::Retry,retry,false};
        status.groups.success=groupsFetchedAt_;
        status.groups.fresh=status.groups.success>0&&status.groups.success<=now&&status.groups.success>=resetEpoch;
        status.groups.automatic=publicAutomatic;
        status.groups.phase=groupsFetching_?R::Phase::Working:R::Phase::Idle;
        status.groups.eligibility=AchievementNames::GroupEligibility(groupsFetched_,status.groups.success,resetEpoch,
            now,lastGroupRefreshAttempt_,std::chrono::steady_clock::now());
        status.groups.failed=groupsFailed_;
        if(groupsFailed_)status.groups.error="Achievement group/category refresh incomplete";
        status.groupsAvailable=groupsFetched_;
        status.definitionsWorking=categoryFetching_;
        if(hadPopoutDemand_)activePins=pinned;
        status.eventWorking=activeEventFetching_;
        const WikiFreshness::Stamp eventStamp{activeEventSuccess_,activeEventAttempt_};
        const auto failedAttempt=WikiFreshness::UnresolvedSpecialAttempt(eventStamp,now)?eventStamp.attempt:0;
        status.event=R::TimedScope(eventStamp.success,failedAttempt,now,WikiFreshness::SpecialInterval,publicAutomatic);
        status.event.phase=status.eventWorking?R::Phase::Working:R::Phase::Idle;
        status.event.failed=activeEventFailed_||failedAttempt>0;
        if(status.event.failed)status.event.error="Wiki special-event refresh failed";
        status.event.eligibility=F::TimedEligibility(eventStamp.success,failedAttempt,now,WikiFreshness::SpecialInterval,false,0,0,WikiFreshness::SpecialRetry);
    }
    status.pinnedDefinitionsPending=AchievementDefinitions::Pending(activePins);
    // This owner uses a nonblocking inspection; contention is not failure.
    if(status.account.access==R::Access::Allowed){
        const auto evidence=NativeProgress::InspectAchievementOwner(credential,status.account.success,interval,0,now);
        NativeProgress::ApplyAchievementOwnerEvidence(status.account,evidence);
    }
    return status;
}
}
