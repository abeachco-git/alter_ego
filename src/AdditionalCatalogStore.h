#pragma once
#include "AdditionalCatalogCore.h"
#include "PublicCacheSchema.h"
#include "StoragePaths.h"
#include <filesystem>
namespace AlterEgo::AdditionalCatalog {
struct Snapshot{int64_t stamp=0,observed=0;std::vector<Definition> definitions;std::map<std::string,int64_t> recordStamps;};
int64_t Stamp(Database::Connection& db,const std::string& d);
// Caller owns transaction and shared public repository serialization.
bool Store(Database::Connection& db,const std::string& d,const Json& index,const Json& rows,int64_t stamp,bool stable=true,
                  const std::map<std::string,int64_t>* sourceStamps=nullptr);
// Import may isolate malformed independent definitions; normal reads remain strict.
Snapshot Read(Database::Connection& db,const std::string& d,std::vector<std::string>* rejected=nullptr);
// Startup/background consumers project existing observations through the same owner.
Snapshot ReadCached(const std::string& root,const std::string& dataset);
void Verify(Database::Connection& db,const std::string& d,const Json& index,int64_t stamp);
}
