#pragma once
#include "public_seed_runner.h"

namespace AlterEgo::PublicSeed {
inline constexpr int SeedRefreshFormat=2;
inline constexpr int SeedUnchangedExit=3;
void VerifyArenaNetSeed(const fs::path& db,const fs::path& manifest,const AdmissionEvidence& evidence={});
bool ReconcileArenaNetSeed(const fs::path& verifiedBaseline,const fs::path& verifiedObservation,
    const fs::path& output,const SeedCancellation& cancel={},SeedDifferenceReport* difference=nullptr);
void DeriveRefreshedStandardSeed(const fs::path& full,const fs::path& output,const SeedCancellation& cancel={});

template<class Obtain>
bool RefreshArenaNetPair(const fs::path& baseline,const fs::path& output,Obtain obtain,
    const SeedCancellation& cancel={}){
    constexpr auto owner=Storage::Rev1::ArenaNet;
    SeedDifferenceReport report(owner);
    const char* phase="baseline";
    bool changed=false;
    try{
        changed=StageSeedRefresh(baseline,output,owner,[&](const fs::path& prior){
            const auto manifest=prior/"manifest.json";
            VerifyArenaNetSeed(prior/owner.filename,manifest,{false,{},cancel});
            const auto proof=ReadCandidateManifest(manifest);
            RequireSeed(proof.at("scope")==FullSeedScope,"Refresh requires a verified Full baseline");
            TrySeedReport(report,[&]{report.data["baseline_sha256"]=proof.at("sha256");});
            phase="acquisition";
        },obtain,[&](const fs::path& prior,const fs::path& observed,const fs::path& stage){
            phase="reconciliation";
            if(!ReconcileArenaNetSeed(prior,observed,stage/"full",cancel,&report))return false;
            phase="standard_derivation";
            DeriveRefreshedStandardSeed(stage/"full",stage/"standard",cancel);
            return true;
        },cancel);
    }catch(...){
        report.Failed(phase);
        WriteSeedDifferenceReport(output,report);
        throw;
    }
    TrySeedReport(report,[&]{
        if(changed)RecordArenaNetReportProfiles(report,output);
        else if(report.data.contains("baseline_sha256"))
            report.data["retained_sha256"]=report.data.at("baseline_sha256");
    });
    report.data["outcome"]=changed?"candidate":report.data.value("report_error",false)?"no_candidate":
        report.HasObservations()?"no_newer_evidence":"no_qualified_observations";
    WriteSeedDifferenceReport(output,report);
    return changed;
}
}
