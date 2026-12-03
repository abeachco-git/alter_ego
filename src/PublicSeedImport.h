#pragma once
#include "Database.h"
#include "SeedChecksum.h"
#include <map>

namespace AlterEgo::PublicSeed {
// Compatible dataset import. The caller owns an immutable private
// staged input and an already classified current public destination. This
// does not adopt a database, activate bootstrap, or authenticate a release.
struct ItemImportReport {
    bool supported=false,failed=false;
    size_t inserted=0,updated=0,retained=0,rejected=0;
};
// Report uses dataset keys. A supported but absent/empty dataset contributes
// no rows. Unsupported datasets are never interpreted or written.
using ImportReport=std::map<std::string,ItemImportReport>;
inline bool HasQualifiedImport(const ImportReport& report){
    for(const auto& [key,result]:report){(void)key;if(result.supported&&!result.failed&&(result.inserted||result.updated||result.retained))return true;}
    return false;
}
std::string DescribeImport(const ImportReport& report);
ImportReport ImportCompatibleSeed(Database::Connection& destination,
    const std::filesystem::path& stagedSource,const SeedCancellation& cancel={});
ItemImportReport ImportItemDetails(Database::Connection& destination,
    const std::filesystem::path& stagedSource,const SeedCancellation& cancel={});
}
