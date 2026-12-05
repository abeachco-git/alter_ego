#pragma once
#include "ConnectionOwner.h"
#include "StoragePaths.h"

namespace AlterEgo::Cache {
void VerifyWikiLayout(Database::Connection& db);
class WikiCacheConnection final : public Database::Connection {
public:
    WikiCacheConnection(const std::string& path,OpenMode mode);
};
Database::ConnectionOwner<WikiCacheConnection>& WikiCacheOwner();
namespace Wiki {
template<class Fn> auto WithDb(const std::string& root,Fn fn) {
    Database::RequireOutsideRepository();
    if(root.empty())throw Database::Error(SQLITE_CANTOPEN,"Missing Wiki cache root");
    const auto path=Storage::Paths(root).WikiCache();
    std::filesystem::create_directories(path.parent_path());
    return WikiCacheOwner().Call(path,Database::Connection::OpenMode::Create,std::move(fn));
}
}
}
