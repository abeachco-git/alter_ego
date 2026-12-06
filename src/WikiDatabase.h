#pragma once
#include "Database.h"
namespace AlterEgo::Cache {
void VerifyWikiLayout(Database::Connection&);
void VerifyCurrentWikiLayout(Database::Connection&);
// Exact current standalone layout or the prior C3 layout with discovery-only rows.
bool VerifyWikiSeedLayout(Database::Connection&);
class WikiCacheConnection final : public Database::Connection {
public:
    WikiCacheConnection(const std::string& path,OpenMode mode,JournalMode journal=JournalMode::Wal);
};
}
