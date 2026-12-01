#include "SkinDataCache.h"
#include "AccountCacheSchema.h"

namespace AlterEgo::Cache {
bool WriteOwnership(const std::string& root,const std::string& account,const OwnershipSnapshot& snapshot) {
    if(root.empty() || account.empty() || snapshot.fetchedAt<0) return false;
    std::lock_guard<std::mutex> lock(AccountCacheMutex());
    const auto path=Storage::Paths(root).AccountCache();
    std::filesystem::create_directories(path.parent_path());
    return WithAccountCache(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db)->bool{
    
        Database::Transaction tx(db);
        {
            auto q=db.Prepare("SELECT fetched_at FROM ownership_snapshots WHERE account=?");
            q.Bind(1,account);if(q.Step()&&q.Integer(0)>snapshot.fetchedAt)return false;
        }
        auto del=db.Prepare("DELETE FROM ownership_snapshots WHERE account=?");
        del.Bind(1,account);del.Execute();
        auto put=db.Prepare("INSERT INTO ownership_snapshots VALUES(?,?)");
        put.Bind(1,account);put.Bind(2,snapshot.fetchedAt);put.Execute();
        auto row=db.Prepare("INSERT INTO owned_skins VALUES(?,?)");
        for(auto id:snapshot.ids) {row.Bind(1,account);row.Bind(2,id);row.Execute();row.Reset();}
        tx.Commit();return true;
    });
}
std::optional<OwnershipSnapshot> ReadOwnership(const std::string& root,const std::string& account) {
    if(root.empty() || account.empty())return std::nullopt;
    std::lock_guard<std::mutex> lock(AccountCacheMutex());
    const auto path=Storage::Paths(root).AccountCache();
    if(!std::filesystem::exists(path))return std::nullopt;
    return WithAccountCache(path,Database::Connection::OpenMode::Existing,[&](Database::Connection& db)->std::optional<OwnershipSnapshot>{
    
        Database::Transaction tx(db,Database::Transaction::Mode::Read);
        OwnershipSnapshot snapshot;
        auto q=db.Prepare("SELECT fetched_at FROM ownership_snapshots WHERE account=?");
        q.Bind(1,account);if(!q.Step())return std::nullopt;
        snapshot.fetchedAt=q.Integer(0);
        auto rows=db.Prepare("SELECT skin_id FROM owned_skins WHERE account=?");
        rows.Bind(1,account);
        while(rows.Step())snapshot.ids.insert(static_cast<uint32_t>(rows.Integer(0)));
        tx.Commit();return snapshot;
    });
}
} // namespace AlterEgo::Cache
