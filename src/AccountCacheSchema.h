#pragma once
#include "Database.h"
#include "ConnectionOwner.h"
#include "StoragePaths.h"
namespace AlterEgo::Cache {
// Private retrieved observations only. Stable identity and user-created
// state remain in their durable repositories. No catalog or price tables.
// Immutable Rev 1 baseline and explicit forward-only revision dispatcher.
void CreateAccountCacheSchema(Database::Connection& db,int version);
void UpgradeAccountCacheSchema(Database::Connection& db,int version);
void VerifyAccountCacheLayout(Database::Connection& db);
inline std::mutex& AccountCacheMutex(){Database::RequireOutsideRepository();static std::mutex mutex;return mutex;}
class AccountCacheConnection final : public Database::Connection {
public:
    explicit AccountCacheConnection(const std::string& path,OpenMode mode)
        :Database::Connection(path,mode,ExpectedSchema{Storage::Rev1::AccountCacheApplicationId,
            Storage::Rev1::AccountCacheSchemaVersion,true,VerifyAccountCacheLayout,1},JournalMode::Wal,SyncMode::Normal){
        if(Scalar("PRAGMA user_version")<Storage::Rev1::AccountCacheSchemaVersion)
            Database::Migrate(*this,Storage::Rev1::AccountCacheApplicationId,
                Storage::Rev1::AccountCacheSchemaVersion,UpgradeAccountCacheSchema);
    }
};
// The existing account-cache mutex still fences file-existence probes and
// legacy fallback; the runtime SQL command itself runs only on this owner.
Database::ConnectionOwner<AccountCacheConnection>& AccountCacheOwner();
template<class Fn> auto WithAccountCache(const std::filesystem::path& path,
    Database::Connection::OpenMode mode,Fn fn){
    return AccountCacheOwner().Call(path,mode,std::move(fn));
}
} // namespace AlterEgo::Cache
