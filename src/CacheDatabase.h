#pragma once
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
struct AchievementProgress {
    uint32_t id = 0;
    int current = 0, max = 0;
    bool done = false;
    int repeated = 0;
    bool unlocked = true;
    std::set<uint32_t> completed_bits;
    // Optional raw-response presence only; projection defaults stay unchanged.
    enum SourceField : uint32_t { Current=1, Max=2, Repeated=4, Unlocked=8, Bits=16 };
    std::optional<uint32_t> sourceFields{};
};
struct AchievementSnapshot {
    int64_t fetchedAt = 0;
    std::map<uint32_t, AchievementProgress> entries;
    int64_t observedUs=0;
};
enum class AchievementSnapshotKind { Projection, Verified };
struct AchievementTables { const char* snapshots; const char* progress; const char* bits; };
inline AchievementTables Tables(AchievementSnapshotKind kind) {
    if(kind==AchievementSnapshotKind::Verified)
        return {"verified_achievement_snapshots","verified_achievement_progress","verified_achievement_bits"};
    return {"achievement_snapshots","achievement_progress","achievement_completed_bits"};
}
struct VaultSeasonSnapshot { int64_t verifiedAt=0, end=0; };
inline std::optional<AchievementSnapshot> ReadAchievements(
    const std::string& root, const std::string& account,
    AchievementSnapshotKind kind=AchievementSnapshotKind::Projection) {
    if (account.empty()) return std::nullopt;
    const auto tables=Tables(kind);
    const bool verified=kind==AchievementSnapshotKind::Verified;
    std::lock_guard<std::mutex> lock(AccountCacheMutex());
    const auto path = Storage::Paths(root).AccountCache();
    if (!std::filesystem::exists(path)) return std::nullopt;
    return WithAccountCache(path,Database::Connection::OpenMode::Existing,[&](Database::Connection& db)->std::optional<AchievementSnapshot>{
    
        Database::Transaction tx(db,Database::Transaction::Mode::Read);
        AchievementSnapshot result;
        {
            auto q = db.Prepare((std::string(verified?"SELECT fetched_at,observed_us FROM ":"SELECT fetched_at FROM ")+tables.snapshots+" WHERE account=?").c_str());
            q.Bind(1, account);
            if (!q.Step()) return std::nullopt;
            result.fetchedAt = q.Integer(0);
            if(verified&&!q.IsNull(1))result.observedUs=q.Integer(1);
        }
        {
            auto q = db.Prepare((std::string(verified?"SELECT id,current_count,max_count,done,repeated,unlocked,source_fields FROM ":"SELECT id,current_count,max_count,done,repeated,unlocked FROM ")+tables.progress+" WHERE account=? ORDER BY id").c_str());
            q.Bind(1, account);
            while (q.Step()) {
                AchievementProgress row;
                row.id = static_cast<uint32_t>(q.Integer(0));
                row.current = static_cast<int>(q.Integer(1));
                row.max = static_cast<int>(q.Integer(2));
                row.done = q.Integer(3) != 0;
                row.repeated = static_cast<int>(q.Integer(4));
                row.unlocked = q.Integer(5) != 0;
                if(verified&&!q.IsNull(6))row.sourceFields=static_cast<uint32_t>(q.Integer(6));
                result.entries.emplace(row.id, std::move(row));
            }
        }
        {
            auto q = db.Prepare((std::string("SELECT achievement_id,bit FROM ")+tables.bits+" WHERE account=? ORDER BY achievement_id,bit").c_str());
            q.Bind(1, account);
            while (q.Step())
                result.entries.at(static_cast<uint32_t>(q.Integer(0))).completed_bits.insert(static_cast<uint32_t>(q.Integer(1)));
        }
        tx.Commit();
        return result;
    });
}
// An older fetch must not replace a newer persisted account snapshot.
// Equal timestamps are allowed for incremental progress/optimistic updates.
inline bool WriteAchievements(const std::string& root, const std::string& account,
                              const AchievementSnapshot& snapshot,
                              AchievementSnapshotKind kind=AchievementSnapshotKind::Projection) {
    if (account.empty() || snapshot.fetchedAt < 0 ||
        (kind==AchievementSnapshotKind::Verified && snapshot.fetchedAt==0)) return false;
    const auto tables=Tables(kind);
    const bool verified=kind==AchievementSnapshotKind::Verified;
    std::lock_guard<std::mutex> lock(AccountCacheMutex());
    const auto path = Storage::Paths(root).AccountCache();
    std::filesystem::create_directories(path.parent_path());
    return WithAccountCache(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db)->bool{
    
        Database::Transaction tx(db);
        {
            auto q = db.Prepare((std::string(verified?"SELECT fetched_at,observed_us FROM ":"SELECT fetched_at FROM ")+tables.snapshots+" WHERE account=?").c_str());
            q.Bind(1, account);
            if(q.Step()){
                if(q.Integer(0)>snapshot.fetchedAt)return false;
                if(verified&&!q.IsNull(1)&&q.Integer(1)>=snapshot.observedUs)return false;
            }
        }
        {
            auto q = db.Prepare((std::string("DELETE FROM ")+tables.snapshots+" WHERE account=?").c_str());
            q.Bind(1, account); q.Execute();
            auto put = db.Prepare((std::string("INSERT INTO ")+tables.snapshots+(verified?" VALUES(?,?,?)":" VALUES(?,?)")).c_str());
            put.Bind(1, account); put.Bind(2, snapshot.fetchedAt);
            if(verified){if(snapshot.observedUs>0)put.Bind(3,snapshot.observedUs);else put.BindNull(3);}
            put.Execute();
        }
        auto row = db.Prepare((std::string("INSERT INTO ")+tables.progress+(verified?" VALUES(?,?,?,?,?,?,?,?)":" VALUES(?,?,?,?,?,?,?)")).c_str());
        auto bit = db.Prepare((std::string("INSERT INTO ")+tables.bits+" VALUES(?,?,?)").c_str());
        for (const auto& [id,p] : snapshot.entries) {
            if (id != p.id) throw std::runtime_error("Achievement identity mismatch");
            row.Bind(1, account); row.Bind(2, id); row.Bind(3, p.current);
            row.Bind(4, p.max); row.Bind(5, p.done); row.Bind(6, p.repeated);
            row.Bind(7, p.unlocked);
            if(verified){if(p.sourceFields)row.Bind(8,*p.sourceFields);else row.BindNull(8);}
            row.Execute(); row.Reset();
            for (const auto b : p.completed_bits) {
                bit.Bind(1, account); bit.Bind(2, id); bit.Bind(3, b);
                bit.Execute(); bit.Reset();
            }
        }
        tx.Commit();
        return true;
    });
}

inline std::optional<VaultSeasonSnapshot> ReadVaultSeason(const std::string& root) {
    std::lock_guard<std::mutex> lock(PublicCacheMutex());
    const auto path=Storage::Paths(root).PublicCache();
    if(!std::filesystem::exists(path))return std::nullopt;
    return WithPublicCache(path,Database::Connection::OpenMode::Existing,[&](Database::Connection& db)->std::optional<VaultSeasonSnapshot>{
    
        auto q=db.Prepare("SELECT verified_at,season_end FROM public_vault_season WHERE singleton=1");
        if(!q.Step())return std::nullopt;
        return VaultSeasonSnapshot{q.Integer(0),q.Integer(1)};
    });
}
inline bool WriteVaultSeason(const std::string& root,const VaultSeasonSnapshot& season) {
    if(season.verifiedAt<=0||season.end<=season.verifiedAt)return false;
    std::lock_guard<std::mutex> lock(PublicCacheMutex());
    const auto path=Storage::Paths(root).PublicCache();
    std::filesystem::create_directories(path.parent_path());
    return WithPublicCache(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db)->bool{
    
        Database::Transaction tx(db);
        {
            auto q=db.Prepare("SELECT verified_at FROM public_vault_season WHERE singleton=1");
            if(q.Step()&&q.Integer(0)>season.verifiedAt)return false;
        }
        auto q=db.Prepare("INSERT INTO public_vault_season VALUES(1,?,?) ON CONFLICT(singleton) DO UPDATE SET verified_at=excluded.verified_at,season_end=excluded.season_end");
        q.Bind(1,season.verifiedAt);q.Bind(2,season.end);q.Execute();tx.Commit();
        return true;
    });
}
} // namespace AlterEgo::Cache
