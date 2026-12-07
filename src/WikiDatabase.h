#pragma once
#include "Database.h"
#include <atomic>
#include <string_view>
namespace AlterEgo::Cache {
inline std::atomic<uint64_t>& WikiRelationshipEpoch(){static std::atomic<uint64_t> epoch{1};return epoch;}
inline uint64_t WikiRelationshipGeneration(){return WikiRelationshipEpoch().load();}
inline void WikiRelationshipChanged(void*,int,const char* database,const char* table,sqlite3_int64) noexcept{
    if(database&&table&&std::string_view(database)=="main"&&std::string_view(table).rfind("wiki_relationship",0)==0)
        ++WikiRelationshipEpoch();
}
void VerifyWikiLayout(Database::Connection&);
void VerifyCurrentWikiLayout(Database::Connection&);
// Exact current standalone layout or the prior C3 layout with discovery-only rows.
bool VerifyWikiSeedLayout(Database::Connection&);
class WikiCacheConnection final : public Database::Connection {
public:
    WikiCacheConnection(const std::string& path,OpenMode mode,JournalMode journal=JournalMode::Wal);
};
}
