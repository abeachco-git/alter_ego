#pragma once
#include "SeedFileValidation.h"

namespace AlterEgo::Database {class Connection;}
namespace AlterEgo::WikiEvents {struct Snapshot;}
namespace AlterEgo::WikiSeed {
struct Coverage {
    int64_t relationships=0,events=0,timers=0,rotations=0,vault=0,scalesCompleteAt=0,walletClasses=0;
    bool Any() const {return relationships||events||timers||rotations||vault||walletClasses;}
};
int64_t Now();
Coverage ReadCoverage(Database::Connection&);
Coverage Verify(const std::filesystem::path&,const PublicSeed::SeedCancellation& cancel={},int64_t generatedAt=0);
WikiEvents::Snapshot ProjectEvents(const std::filesystem::path&,const WikiEvents::Snapshot& baseline,
    const PublicSeed::SeedCancellation& cancel={});
Coverage Import(Database::Connection& destination,const std::filesystem::path& source,
    const PublicSeed::SeedCancellation& cancel={},const WikiEvents::Snapshot* embedded=nullptr);
}
