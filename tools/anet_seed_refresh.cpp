#include "anet_seed_refresh.h"
#include "seed_refresh_evidence.h"
#include "anet_seed_difference.h"
#ifdef __linux__
#include <sys/resource.h>
#endif

namespace AlterEgo::PublicSeed {
namespace {
constexpr auto owner=Storage::Rev1::ArenaNet;
void ReportPeakRss(SeedDifferenceReport& report,const char* key){
#ifdef __linux__
    rusage usage{};
    if(getrusage(RUSAGE_SELF,&usage)==0)report.data[key]=usage.ru_maxrss;
#else
    (void)report;(void)key;
#endif
}

Json Rows(Database::Connection& db,const char* sql){
    auto rows=db.Prepare(sql);
    Json result=Json::object();
    while(rows.Step())result[rows.Text(0)]=rows.Integer(1);
    return result;
}

struct DatasetEvidence {
    const char* key;
    const char* query;
};

// This is distribution evidence about the merged database. Each record is
// still read by the canonical standalone validator and startup importer.
Json DurableEvidence(Database::Connection& db,bool standard,const SeedCancellation& cancel,bool legacyStandard=false){
    constexpr DatasetEvidence sets[]={
        {"items","SELECT id,verified_at FROM reference_items ORDER BY id"},
        {"skins","SELECT id,catalog_verified_at FROM skins ORDER BY id"},
        {"professions","SELECT dataset,saved_at FROM reference_freshness WHERE dataset GLOB 'public_profession_*' ORDER BY dataset"},
        {"achievement_groups","SELECT id,ordinal FROM achievement_groups ORDER BY id"},
        {"achievement_categories","SELECT id,0 FROM achievement_categories ORDER BY id"},
        {"geography","SELECT scope||':'||entry_key,observed_us FROM geography_occurrences ORDER BY scope,entry_key"},
        {"skin_fields","SELECT skin_id||':'||field,observed_at FROM skin_extra_snapshots ORDER BY skin_id,field"},
        {"profession_fields","SELECT profession||':'||field,observed_at FROM public_profession_extra_snapshots ORDER BY profession,field"},
    };
    auto inventory=[&](Database::Statement& query){
        size_t count=0;
        Sha256 digest;
        while(query.Step()){
            cancel.Checkpoint();
            const auto line=Json::array({query.Text(0),query.Integer(1)}).dump()+"\n";
            digest.Update(line.data(),line.size());
            ++count;
        }
        return Json{{"observed",count},{"sha256",digest.Finish()}};
    };
    Json coverage=Json::object();
    for(const auto& dataset:sets){
        auto query=db.Prepare(dataset.query);
        coverage[dataset.key]=inventory(query);
    }
    for(const auto* key:{"skill_cache","trait_cache","spec_cache","itemstat_cache","dye_cache",
                         "achievement-definitions","public_pets","public_legends","public_vault","native_currencies"}){
        auto query=db.Prepare("SELECT id,request_at FROM reference_record_watermarks WHERE dataset=? ORDER BY id");
        query.Bind(1,std::string(key));
        coverage[key]=inventory(query);
    }
    for(const auto* dataset:AdditionalCatalog::Datasets){
        cancel.Checkpoint();
        if(standard&&(legacyStandard||!AdditionalCatalog::IncludedInStandard(dataset))){coverage[dataset]={{"excluded",true}};continue;}
        auto query=db.Prepare("SELECT id,observed_us FROM public_additional_definitions WHERE dataset=? ORDER BY id");
        query.Bind(1,std::string(dataset));
        auto entry=inventory(query);
        entry["successful_us"]=AdditionalCatalog::Stamp(db,dataset);
        coverage[dataset]=std::move(entry);
    }
    coverage["success_seconds"]=Rows(db,"SELECT dataset,saved_at FROM reference_freshness ORDER BY dataset");
    coverage["geography_success_us"]=Rows(db,"SELECT scope,success_us FROM geography_scopes WHERE success_us>0 ORDER BY scope");
    return coverage;
}

Json DurableEvidence(const fs::path& file,bool standard,const SeedCancellation& cancel,bool legacyStandard=false){
    Database::Connection db(file.u8string(),Database::Connection::OpenMode::ReadOnly);
    db.BoundUntrustedRead(std::chrono::seconds(90),cancel.cancelled,cancel.context);
    Database::Transaction read(db,Database::Transaction::Mode::Read);
    auto coverage=DurableEvidence(db,standard,cancel,legacyStandard);
    read.Commit();
    return coverage;
}

// Format 2 manifests already bind the database bytes via SHA-256. Keep their
// coverage representation compatible, but include independent skin watermarks
// in the generation decision. A newer common/dye observation can be accepted
// even if the catalog timestamp and every other summary field are unchanged.
bool HasIndependentSkinAdvance(Database::Connection& db){
    return db.Scalar("SELECT EXISTS(SELECT 1 FROM main.skins n JOIN prior.skins p USING(id) "
        "WHERE n.common_verified_at>p.common_verified_at OR n.dye_verified_at>p.dye_verified_at)")!=0;
}

bool Complete(const Json& observation){
    return observation.is_object()&&observation.at("complete")==true;
}

void Attach(Database::Connection& db,const fs::path& file,const char* sql){
    auto attach=db.Prepare(sql);
    attach.Bind(1,file.u8string());
    attach.Execute();
}

void RestoreMarker(Database::Connection& db,const char* key){
    auto clear=db.Prepare("DELETE FROM reference_freshness WHERE dataset=?");
    clear.Bind(1,std::string(key));clear.Execute();
    auto restore=db.Prepare("INSERT INTO reference_freshness SELECT * FROM prior.reference_freshness WHERE dataset=?");
    restore.Bind(1,std::string(key));restore.Execute();
}

// A newer complete index may retire missing members whose individual
// observations predate the opening index. Incomplete indexes only add
// independently qualified IDs. Derived Commerce coverage stays coherent.
void ReconcileItems(Database::Connection& db,const Json& observation){
    const auto discovery=PublicCatalog::Fresh(db,"public_item_discovery");
    const bool newCoverage=Complete(observation)&&db.Scalar(
        "SELECT coalesce((SELECT saved_at FROM prior.reference_freshness WHERE dataset='public_item_discovery'),0)")<discovery;
    if(newCoverage){
        auto erase=db.Prepare("DELETE FROM reference_items WHERE verified_at<? AND id NOT IN (SELECT id FROM scan.public_item_index)");
        erase.Bind(1,observation.at("opened_us").get<int64_t>());
        erase.Execute();
        db.Exec("DELETE FROM native_item_flags WHERE item_id NOT IN (SELECT id FROM reference_items); "
            "DELETE FROM reference_record_watermarks WHERE dataset='native_item_flags' AND id NOT IN (SELECT id FROM reference_items)");
    }
    // A prior incomplete index can contain expected but unobserved IDs.
    // Without a complete replacement keep those IDs and add observed rows.
    if(!newCoverage)db.Exec("INSERT OR IGNORE INTO public_item_index SELECT id FROM prior.public_item_index");
    db.Exec("INSERT OR IGNORE INTO public_item_index SELECT id FROM reference_items");
    if(discovery&&db.Scalar("SELECT count(*) FROM public_item_index")!=db.Scalar("SELECT count(*) FROM reference_items"))
        db.Exec("DELETE FROM reference_freshness WHERE dataset IN ('public_item_discovery','public_upgrades','commerce_item_map')");
    // The typed import only recomputes upgrade kinds on complete coverage.
    // Reclassify changed independent records through the canonical classifier.
    auto rows=db.Prepare("SELECT i.id,i.type,i.details FROM reference_items i LEFT JOIN prior.reference_items p USING(id) "
        "WHERE p.id IS NULL OR p.verified_at<>i.verified_at");
    auto erase=db.Prepare("DELETE FROM public_upgrade_items WHERE id=?");
    auto store=db.Prepare("INSERT INTO public_upgrade_items VALUES(?,?)");
    while(rows.Step()){
        const auto id=rows.Integer(0);
        Json row={{"type",rows.Text(1)}};
        if(rows.Text(1)=="UpgradeComponent"&&!rows.IsNull(2))row["details"]=Untrusted::Parse(rows.Text(2),Untrusted::PublicApi);
        auto kind=PublicCatalog::Kind(row);
        erase.Bind(1,id);erase.Execute();erase.Reset();
        if(!kind.empty()){store.Bind(1,id);store.Bind(2,kind);store.Execute();store.Reset();}
    }
    const bool retainedOutsideIndex=Complete(observation)&&db.Scalar(
        "SELECT EXISTS(SELECT 1 FROM reference_items WHERE id NOT IN (SELECT id FROM scan.public_item_index))");
    const bool addedOutsidePrior=!newCoverage&&db.Scalar(
        "SELECT EXISTS(SELECT 1 FROM public_item_index WHERE id NOT IN (SELECT id FROM prior.public_item_index))");
    if((newCoverage&&retainedOutsideIndex)||addedOutsidePrior||db.Scalar("SELECT count(DISTINCT kind) FROM public_upgrade_items")!=5)
        db.Exec("DELETE FROM reference_freshness WHERE dataset IN ('public_item_discovery','public_upgrades','commerce_item_map')");
}

void ReconcileAdditional(Database::Connection& db,const Json& source){
    for(const auto* key:AdditionalCatalog::Datasets){
        const auto& coverage=source.at(key);
        if(!Complete(coverage))continue;
        // A qualified replacement index can remove only older observations.
        auto retire=db.Prepare("DELETE FROM public_additional_definitions WHERE dataset=? AND observed_us<? "
            "AND NOT EXISTS(SELECT 1 FROM prior.public_additional_snapshots p WHERE p.dataset=public_additional_definitions.dataset AND p.observed_us>=?) "
            "AND NOT EXISTS(SELECT 1 FROM scan.public_additional_definitions s "
            "WHERE s.dataset=public_additional_definitions.dataset AND s.id=public_additional_definitions.id)");
        retire.Bind(1,std::string(key));
        retire.Bind(2,coverage.at("request_us").get<int64_t>());
        retire.Bind(3,coverage.at("request_us").get<int64_t>());
        retire.Execute();
    }
}

void ReconcileGeography(Database::Connection& db,const Json& observation){
    auto before=db.Prepare("SELECT observed_us,stable FROM prior.geography_catalog WHERE singleton=1");
    const bool hasPrior=before.Step();
    const auto previousAt=hasPrior?before.Integer(0):0;
    const bool previousStable=hasPrior&&before.Integer(1)==1;
    auto current=db.Prepare("SELECT observed_us,stable FROM geography_catalog WHERE singleton=1");
    if(!current.Step())return;
    const auto observedAt=current.Integer(0);
    const SeedCoverageEvidence evidence{Complete(observation)?SeedCoverage::Complete:SeedCoverage::Partial,observedAt};
    const bool newerComplete=evidence.CanRetire(previousAt)&&!db.Scalar(
        "SELECT EXISTS(SELECT 1 FROM geography_scopes WHERE complete=0 AND scope IN (SELECT scope FROM geography_expected))");
    if(newerComplete){
        auto retire=db.Prepare("DELETE FROM geography_scopes WHERE observed_us<? AND scope NOT IN (SELECT scope FROM scan.geography_expected) "
            "AND scope NOT IN (SELECT scope FROM scan.geography_scopes)");
        retire.Bind(1,observedAt);retire.Execute();
        db.Exec("DELETE FROM geography_facts WHERE NOT EXISTS(SELECT 1 FROM geography_occurrences o WHERE o.fact_id=geography_facts.fact_id)");
    }else db.Exec("INSERT OR IGNORE INTO geography_expected SELECT scope FROM prior.geography_expected");
    const bool outOfScope=db.Scalar("SELECT EXISTS(SELECT 1 FROM geography_scopes WHERE scope NOT IN (SELECT scope FROM geography_expected))");
    db.Exec("INSERT OR IGNORE INTO geography_expected SELECT scope FROM geography_scopes");
    auto state=db.Prepare("UPDATE geography_catalog SET observed_us=max(observed_us,coalesce((SELECT max(observed_us) FROM geography_scopes),0)),stable=?");
    state.Bind(1,int64_t(!outOfScope&&(newerComplete||(!Complete(observation)&&previousStable&&observedAt==previousAt))));
    state.Execute();
}

void RequireImportQualified(const ImportReport& report){
    for(const auto& [dataset,result]:report)
        if(result.failed||result.rejected)throw std::runtime_error("Unqualified refresh merge for "+dataset);
}

Json PublishedProof(const Json& baseline,const Json& observation,Json coverage){
    return {{"format",SeedRefreshFormat},{"scope",FullSeedScope},{"release_eligible",false},
        {"source",observation.at("source")},{"language",observation.at("language")},
        {"profession_schema",observation.at("profession_schema")},{"observations_sha256",observation.at("observations_sha256")},
        {"baseline_sha256",baseline.at("sha256")},{"observation_database_sha256",observation.at("sha256")},
        {"coverage",std::move(coverage)}};
}
}

void VerifyArenaNetSeed(const fs::path& db,const fs::path& manifest,const AdmissionEvidence& evidence){
    const auto m=ReadCandidateManifest(manifest);
    if(m.at("format")!=SeedRefreshFormat){VerifyCandidateFile(db,manifest,evidence);return;}
    const auto& cancel=evidence.cancellation;
    cancel.Checkpoint();
    ExactKeys(m,{"format","scope","release_eligible","source","language","sha256","bytes","observations_sha256",
        "coverage","profession_schema","baseline_sha256","observation_database_sha256"});
    RequireSeed(m.at("format").is_number_integer()&&(m.at("scope")==FullSeedScope||m.at("scope")==StandardSeedScope)&&
        m.at("release_eligible")==false&&m.at("source")=="https://api.guildwars2.com"&&m.at("language")=="en"&&
        m.at("profession_schema")==ProfessionMetadata::Schema&&HexDigest(m.at("sha256"))&&HexDigest(m.at("observations_sha256"))&&
        HexDigest(m.at("baseline_sha256"))&&HexDigest(m.at("observation_database_sha256")),"Invalid refresh manifest envelope");
    if(evidence.remote||!evidence.trustedManifestDigest.empty())
        RequireSeed(HexDigest(Json(evidence.trustedManifestDigest))&&
            DigestFile(manifest,fs::file_size(manifest),MaxSeedManifestBytes,cancel)==evidence.trustedManifestDigest,
            "Untrusted seed manifest digest");
    RequireSeed(RegularSeedFile(db,MaxSeedDatabaseBytes)&&m.at("bytes").is_number_unsigned()&&m.at("bytes")==fs::file_size(db),
        "Invalid refresh candidate size");
    const auto bytes=fs::file_size(db);
    const auto expected=m.at("sha256").get<std::string>();
    RequireSeed(DigestFile(db,bytes,MaxSeedDatabaseBytes,cancel)==expected,"Refresh candidate checksum mismatch");
    VerifyStandaloneCandidate(db,cancel);
    const bool standard=m.at("scope")==StandardSeedScope;
    const bool legacyStandard=standard&&ExcludedCatalog(m.at("coverage").at("materials"));
    RequireSeed(DurableEvidence(db,standard,cancel,legacyStandard)==m.at("coverage"),"Refresh evidence differs from database");
    if(standard){
        Database::Connection input(db.u8string(),Database::Connection::OpenMode::ReadOnly);
        input.BoundUntrustedRead(std::chrono::seconds(90),cancel.cancelled,cancel.context);
        RequireSeed(input.Scalar(legacyStandard?"SELECT count(*) FROM public_additional_snapshots":
            "SELECT count(*) FROM public_additional_snapshots WHERE dataset<>'materials'")==0&&
            input.Scalar(legacyStandard?"SELECT count(*) FROM reference_metadata_snapshots WHERE dataset GLOB 'seed_additional_coverage:*'":
            "SELECT count(*) FROM reference_metadata_snapshots WHERE dataset GLOB 'seed_additional_coverage:*' AND dataset<>'seed_additional_coverage:materials'")==0,
            "Standard candidate retained additional evidence");
    }
    RequireStandaloneSeedFile(db);
    RequireSeed(DigestFile(db,bytes,MaxSeedDatabaseBytes,cancel)==expected,"Refresh candidate changed during verification");
}

bool ReconcileArenaNetSeed(const fs::path& prior,const fs::path& observed,const fs::path& output,const SeedCancellation& cancel,SeedDifferenceReport* difference){
    return StageSeedOutputIfChanged(output,[&](const fs::path& stage){
        const auto baseline=prior/owner.filename,scan=observed/owner.filename,target=stage/owner.filename;
        const auto priorManifest=ReadCandidateManifest(prior/"manifest.json");
        const auto observation=ReadCandidateManifest(observed/"manifest.json");
        RequireSeed(observation.at("scope")==FullSeedScope,"Refresh requires one Full acquisition");
        VerifyCandidateFile(scan,observed/"manifest.json",{false,{},cancel});
        if(difference)TrySeedReport(*difference,[&]{
            difference->Coverage(SummarizeArenaNetSourceCoverage(observation.at("coverage")));
            difference->data["observations_sha256"]=observation.at("observations_sha256");
            difference->data["observation_database_sha256"]=observation.at("sha256");
        });
        const auto before=DurableEvidence(baseline,false,cancel);
        fs::copy_file(baseline,target);
        Json after;
        {
            Database::Connection db(target.u8string(),Database::Connection::OpenMode::Existing);
            const auto imported=ImportSeedRefreshObservations(db,scan,cancel);
            if(difference)TrySeedReport(*difference,[&]{
                Json counts=Json::object();
                for(const auto& [key,result]:imported)counts[key]={{"supported",result.supported},
                    {"failed",result.failed},{"inserted",result.inserted},{"updated",result.updated},
                    {"retained",result.retained},{"rejected",result.rejected}};
                difference->data["merge_diagnostics"]=std::move(counts);
            });
            RequireImportQualified(imported);
            Attach(db,baseline,"ATTACH DATABASE ? AS prior");
            Attach(db,scan,"ATTACH DATABASE ? AS scan");
            {
                Database::Transaction reconcile(db);
                const auto& source=observation.at("coverage");
                ReconcileItems(db,source.at("items"));
                ReconcileAdditional(db,source);
                ReconcileGeography(db,source.at("geography"));
                // Several stamp-only catalogs have dataset-level successful
                // markers. Restore them if the acquisition proved no coverage.
                for(const auto& [key,marker]:std::initializer_list<std::pair<const char*,const char*>>{
                        {"skins","public_skins"},{"colors","public_dyes"},{"itemstats","public_stats"},
                        {"achievements","ach_name_index_verified"},{"achievement_groups","ach_groups"}})
                    if(!Complete(source.at(key)))RestoreMarker(db,marker);
                cancel.Checkpoint();
                db.Verify();
                reconcile.Commit();
            }
            after=DurableEvidence(db,false,cancel);
            const bool changed=before!=after||HasIndependentSkinAdvance(db);
            if(difference)TrySeedReport(*difference,[&]{
                const auto started=std::chrono::steady_clock::now();
                ReportPeakRss(*difference,"process_peak_rss_kib_before");
                ArenaNetDifference::CompareCatalogs(db,*difference,cancel);
                // A discarded staging database is never the new public state.
                if(!changed)difference->RetainBaseline();
                ReportPeakRss(*difference,"process_peak_rss_kib_after");
                difference->data["historical_comparison"]=true;
                difference->data["comparison_ms"]=std::chrono::duration<double,std::milli>(
                    std::chrono::steady_clock::now()-started).count();
                std::cerr<<"Seed comparison: "<<difference->data.at("comparison_ms")<<" ms\n";
            });
            cancel.Checkpoint();
            db.Exec("DETACH DATABASE scan; DETACH DATABASE prior");
            if(!changed){
                std::cerr<<"No newer qualified ArenaNet evidence; preserve the current publication\n";
                return false;
            }
            db.Exec("VACUUM");
        }
        auto proof=PublishedProof(priorManifest,observation,std::move(after));
        WriteCandidateManifest(stage,owner,proof,cancel);
        VerifyArenaNetSeed(target,stage/"manifest.json",{false,{},cancel});
        return true;
    },cancel);
}

void DeriveRefreshedStandardSeed(const fs::path& full,const fs::path& output,const SeedCancellation& cancel){
    StageSeedOutputIfChanged(output,[&](const fs::path& stage){
        const auto db=stage/owner.filename;
        fs::copy_file(full/owner.filename,db);
        TrimAdditionalCatalogs(db);
        auto proof=ReadCandidateManifest(full/"manifest.json");
        proof["scope"]=StandardSeedScope;
        proof["coverage"]=DurableEvidence(db,true,cancel);
        WriteCandidateManifest(stage,owner,proof,cancel);
        VerifyArenaNetSeed(db,stage/"manifest.json",{false,{},cancel});
        return true;
    },cancel);
}
}
