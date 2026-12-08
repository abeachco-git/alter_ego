#pragma once
#include "Database.h"
#include "SeedChecksum.h"
#include <map>
#include <chrono>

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
// Optional host benchmark evidence; not persisted, not a freshness authority.
struct ImportTimings {
    using Clock=std::chrono::steady_clock;
    std::map<std::string,double> milliseconds;
    // Import-only deltas, excluding owner construction/reopen. SQLite total
    // changes includes cascades (and rolled-back writes, if any).
    int64_t rowChanges=0;
    uint64_t inventoryInvalidations=0,acquisitionInvalidations=0,wikiInvalidations=0;
    std::map<std::string,int64_t> datasetChanges;
    // Opt-in offline benchmark failure evidence. No runtime log or persistence.
    std::string failure;
    void Record(const std::string& phase,Clock::time_point started){
        milliseconds[phase]=std::chrono::duration<double,std::milli>(Clock::now()-started).count();
    }
};
inline bool HasQualifiedImport(const ImportReport& report){
    for(const auto& [key,result]:report){(void)key;if(result.supported&&!result.failed&&(result.inserted||result.updated||result.retained))return true;}
    return false;
}
std::string DescribeImport(const ImportReport& report);
// Non-mutating staging admission. Per-dataset observation qualification is
// repeated by the canonical importer at startup, not by an in-session merge.
void VerifyCompatibleSeedContainer(const std::filesystem::path& file,const SeedCancellation& cancel={});
ImportReport ImportCompatibleSeed(Database::Connection& destination,
    const std::filesystem::path& stagedSource,const SeedCancellation& cancel={},ImportTimings* timings=nullptr);
// Host generation only. Preserves older qualified fields when a new source
// row lacks the observations needed to replace them coherently.
ImportReport ImportSeedRefreshObservations(Database::Connection& destination,
    const std::filesystem::path& stagedSource,const SeedCancellation& cancel={});
ItemImportReport ImportItemDetails(Database::Connection& destination,
    const std::filesystem::path& stagedSource,const SeedCancellation& cancel={});
}
