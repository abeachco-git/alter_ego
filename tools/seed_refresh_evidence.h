#pragma once
#include <cstdint>

namespace AlterEgo::PublicSeed {
enum class SeedCoverage { Unknown, Partial, Complete };

struct SeedCoverageEvidence {
    SeedCoverage coverage=SeedCoverage::Unknown;
    int64_t observationStarted=0;

    // Complete coverage includes an explicitly qualified empty result. The
    // source adapter must prove completeness before it constructs this value.
    bool CanRetire(int64_t previousObservation) const noexcept {
        return coverage==SeedCoverage::Complete&&observationStarted>0&&previousObservation<observationStarted;
    }
};

inline bool IsCurrentSeedObservation(int64_t now,int64_t observed,int64_t expires) noexcept {
    return observed>0&&observed<=now&&now<expires;
}
}
