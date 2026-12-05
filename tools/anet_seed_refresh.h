#pragma once
#include "public_seed_runner.h"

namespace AlterEgo::PublicSeed {
inline constexpr int SeedRefreshFormat=2;
inline constexpr int SeedUnchangedExit=3;
void VerifyArenaNetSeed(const fs::path& db,const fs::path& manifest,const AdmissionEvidence& evidence={});
bool ReconcileArenaNetSeed(const fs::path& verifiedBaseline,const fs::path& verifiedObservation,
    const fs::path& output,const SeedCancellation& cancel={});
void DeriveRefreshedStandardSeed(const fs::path& full,const fs::path& output,const SeedCancellation& cancel={});

template<class Obtain>
bool RefreshArenaNetPair(const fs::path& baseline,const fs::path& output,Obtain obtain,
    const SeedCancellation& cancel={}){
    constexpr auto owner=Storage::Rev1::ArenaNet;
    return StageSeedRefresh(baseline,output,owner,[&](const fs::path& prior){
        const auto manifest=prior/"manifest.json";
        VerifyArenaNetSeed(prior/owner.filename,manifest,{false,{},cancel});
        RequireSeed(ReadCandidateManifest(manifest).at("scope")==FullSeedScope,"Refresh requires a verified Full baseline");
    },obtain,[&](const fs::path& prior,const fs::path& observed,const fs::path& stage){
        if(!ReconcileArenaNetSeed(prior,observed,stage/"full",cancel))return false;
        DeriveRefreshedStandardSeed(stage/"full",stage/"standard",cancel);
        return true;
    },cancel);
}
}
