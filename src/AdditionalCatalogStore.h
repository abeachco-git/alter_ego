#pragma once
#include "AdditionalCatalogCore.h"
#include "PublicCacheSchema.h"
#include "StoragePaths.h"
#include <filesystem>
namespace AlterEgo::AdditionalCatalog {
struct Snapshot{int64_t stamp=0,observed=0;std::vector<Definition> definitions;std::map<std::string,int64_t> recordStamps;};
int64_t Stamp(Database::Connection& db,const std::string& d);
// Compact counts only when every retained definition belongs to the same complete observation.
std::set<std::string> ReadQualifiedIdentities(Database::Connection& db,const std::string& dataset);
// Local-only evidence from a verified older complete imported observation.
void RememberImportedCoverage(Database::Connection& db,const std::string& d,int64_t stamp);
// Caller owns transaction and shared public repository serialization.
bool Store(Database::Connection& db,const std::string& d,const Json& index,const Json& rows,int64_t stamp,bool stable=true,
                  const std::map<std::string,int64_t>* sourceStamps=nullptr,bool importing=false,bool retainCoverage=false);
// The seed importer has already selected independently qualified canonical
// typed records. Validate each record again at this persistence boundary,
// without rebuilding a JSON index/envelope or normalizing the same rows twice.
// Caller owns the transaction/savepoint, as for Store.
bool StoreImportedDefinitions(Database::Connection& db,const std::string& d,
    const std::vector<Definition>& rows,int64_t stamp,bool stable,
    const std::map<std::string,int64_t>& sourceStamps);
// Import may isolate malformed independent definitions; normal reads remain strict.
Snapshot Read(Database::Connection& db,const std::string& d,std::vector<std::string>* rejected=nullptr);
// Startup/background consumers project existing observations through the same owner.
Snapshot ReadCached(const std::string& root,const std::string& dataset);
void Verify(Database::Connection& db,const std::string& d,const Json& index,int64_t stamp);
}
