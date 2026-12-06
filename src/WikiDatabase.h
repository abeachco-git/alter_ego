#pragma once
#include "Database.h"
namespace AlterEgo::Cache {
void VerifyWikiLayout(Database::Connection&);
void VerifyCurrentWikiLayout(Database::Connection&);
class WikiCacheConnection final : public Database::Connection {
public:
    WikiCacheConnection(const std::string& path,OpenMode mode,JournalMode journal=JournalMode::Wal);
};
}
