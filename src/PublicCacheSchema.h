#pragma once
#include "Database.h"
#include "ConnectionOwner.h"
#include "StoragePaths.h"
#include <mutex>
#include <atomic>
#include <string_view>
namespace AlterEgo::Cache {
// Public reference owner. Locally learned aliases, catalog failure evidence and
// attempt watermarks are LOCAL ONLY, never part of a distributable seed.
// A later seed validator must positively allowlist tables, fields and datasets;
// the runtime schema is not a distribution allowlist.
inline constexpr int kPublicApplicationId=Storage::Rev1::PublicApplicationId;
inline constexpr int kPublicSchemaVersion=Storage::Rev1::SchemaVersion;
void CreatePublicCacheSchema(Database::Connection& db,int version);
void VerifyPublicLayout(Database::Connection& db);
inline std::mutex& PublicCacheMutex(){Database::RequireOutsideRepository();static std::mutex mutex;return mutex;}
// Session-local invalidation token, NOT a verified retrieval watermark.
// All runtime catalog mutation and inventory publication share PublicCacheMutex.
// Rollback or reopening may conservatively invalidate; neither authorizes new
// metadata. No persistent counter, per-row SQL or remote requests are needed.
inline std::atomic<uint64_t>& InventoryPublicEpoch(){
    static std::atomic<uint64_t> epoch{1};return epoch;
}
inline uint64_t InventoryPublicGeneration(){return InventoryPublicEpoch().load();}
inline std::atomic<uint64_t>& AcquisitionPublicEpoch(){static std::atomic<uint64_t> epoch{1};return epoch;}
inline uint64_t AcquisitionPublicGeneration(){return AcquisitionPublicEpoch().load();}
inline void InventoryPublicChanged(void*,int,const char* database,const char* table,sqlite3_int64) noexcept {
    if(!database||!table||std::string_view(database)!="main")return;
    const std::string_view name(table);
    if(name=="reference_items"||name=="native_item_flags"||name=="native_currencies"||
       name=="public_additional_definitions"||name=="public_additional_snapshots"||
       name=="skins"||name=="skin_flags"||name=="reference_dyes")
        ++InventoryPublicEpoch();
    if(name=="reference_items"||name=="public_additional_definitions"||name=="public_additional_values"||
       name=="achievement_definitions"||name=="achievement_rewards"||name=="commerce_skin_items"||
       name=="native_currencies"||name=="item_name_aliases")
        ++AcquisitionPublicEpoch();
}
class PublicCacheConnection final : public Database::Connection {
public:
    explicit PublicCacheConnection(const std::string& path,OpenMode mode)
        :Database::Connection(path,mode,ExpectedSchema{kPublicApplicationId,kPublicSchemaVersion,true,VerifyPublicLayout},JournalMode::Wal,SyncMode::Normal){
        if(Scalar("PRAGMA application_id")==0)
            Database::Migrate(*this,kPublicApplicationId,kPublicSchemaVersion,CreatePublicCacheSchema);
        if(mode!=OpenMode::ReadOnly){
            ObserveRowChanges(InventoryPublicChanged);
            ++InventoryPublicEpoch(); // new owner may reference different committed contents
            ++AcquisitionPublicEpoch();
        }
    }
};
// Runtime SQL shares the same owner for all public reference consumers.
// Direct connections remain available for startup maintenance and offline tools.
Database::ConnectionOwner<PublicCacheConnection>& PublicCacheOwner();
template<class Fn> auto WithPublicCache(const std::filesystem::path& path,
    Database::Connection::OpenMode mode,Fn fn){
    return PublicCacheOwner().Call(path,mode,std::move(fn));
}
} // namespace AlterEgo::Cache
