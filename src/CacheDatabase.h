#pragma once
#include <atomic>
// Rebuildable account achievement snapshots. No network or UI dependencies.
#include "Database.h"
#include "StoragePaths.h"
#include "AccountCacheSchema.h"
#include "PublicCacheSchema.h"
#include <filesystem>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <vector>

namespace AlterEgo::Cache {
inline std::atomic<uint64_t>& AchievementEpoch(){static std::atomic<uint64_t> epoch{1};return epoch;}
inline uint64_t AchievementGeneration(){return AchievementEpoch().load();}
struct AchievementProgress {
    uint32_t id = 0;
    int current = 0, max = 0;
    bool done = false;
    int repeated = 0;
    bool unlocked = true;
    std::set<uint32_t> completed_bits;
    // Explicit field presence from the source or qualified local projection.
    enum SourceField : uint32_t { Current=1, Max=2, Repeated=4, Unlocked=8, Bits=16 };
    std::optional<uint32_t> sourceFields{};
};
struct AchievementSnapshot {
    int64_t fetchedAt = 0;
    std::map<uint32_t, AchievementProgress> entries;
    // For projections, this is the verified snapshot on which they are based.
    int64_t observedUs=0;
};
// Matching microsecond baselines preserve saved local projections. Legacy
// projections cannot prove precedence over an equal-second verified snapshot.
inline bool PreferVerifiedAchievement(const AchievementSnapshot& verified,int64_t projectionAt,int64_t projectionUs,bool hasProjection){
    if(!hasProjection)return true;
    if(verified.observedUs>0&&projectionUs>0)return verified.observedUs>projectionUs;
    return verified.fetchedAt>=projectionAt;
}
// Shared interpretation of verified account evidence for browser and acquisition.
// A present row can omit optional fields; only absence from a successful full
// snapshot establishes sparse zero/incomplete semantics.
struct VerifiedAchievementFacts {
    bool present=false;
    std::optional<int> current,maximum,repeated;
    std::optional<bool> done,unlocked;
};
inline VerifiedAchievementFacts AchievementFacts(const AchievementSnapshot* snapshot,uint32_t id){
    VerifiedAchievementFacts facts;
    if(!snapshot||snapshot->fetchedAt<=0)return facts;
    const auto it=snapshot->entries.find(id);
    if(it==snapshot->entries.end()){
        facts.current=0;facts.repeated=0;facts.done=false;return facts;
    }
    const auto& p=it->second;
    facts.present=true;facts.done=p.done;
    if(p.sourceFields){
        using P=AchievementProgress;
        if(*p.sourceFields&P::Current)facts.current=p.current;
        if(*p.sourceFields&P::Max)facts.maximum=p.max;
        if(*p.sourceFields&P::Repeated)facts.repeated=p.repeated;
        if(*p.sourceFields&P::Unlocked)facts.unlocked=p.unlocked;
    }
    return facts;
}
enum class AchievementSnapshotKind { Projection, Verified };
struct AchievementTables { const char* snapshots; const char* progress; const char* bits; };
inline AchievementTables Tables(AchievementSnapshotKind kind) {
    if(kind==AchievementSnapshotKind::Verified)
        return {"verified_achievement_snapshots","verified_achievement_progress","verified_achievement_bits"};
    return {"achievement_snapshots","achievement_progress","achievement_completed_bits"};
}
struct VaultSeasonSnapshot { int64_t verifiedAt=0, end=0; };
std::optional<AchievementSnapshot> ReadAchievements(
    const std::string& root, const std::string& account,
    AchievementSnapshotKind kind=AchievementSnapshotKind::Projection);
// An older fetch must not replace a newer persisted account snapshot.
// Equal timestamps are allowed for incremental progress/optimistic updates.
bool WriteAchievements(const std::string& root, const std::string& account,
                              const AchievementSnapshot& snapshot,
                              AchievementSnapshotKind kind=AchievementSnapshotKind::Projection);

std::optional<VaultSeasonSnapshot> ReadVaultSeason(const std::string& root);
bool WriteVaultSeason(const std::string& root,const VaultSeasonSnapshot& season);
} // namespace AlterEgo::Cache
