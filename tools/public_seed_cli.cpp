// Standalone seed command implementation shared by executable and native regression.
#include "public_seed_runner.h"
#include "public_seed_http.h"
#include "public_seed_cli.h"
#include "anet_seed_refresh.h"
#include <csignal>
#include <fstream>
#include <iostream>
namespace fs=std::filesystem;
namespace {
volatile std::sig_atomic_t refreshStopped=0;
void StopRefresh(int){refreshStopped=1;}
struct RefreshSignals {
    decltype(std::signal(SIGTERM,StopRefresh)) term,interrupt;
    RefreshSignals():term(std::signal(SIGTERM,StopRefresh)),interrupt(std::signal(SIGINT,StopRefresh)){refreshStopped=0;}
    ~RefreshSignals(){
        if(term!=SIG_ERR)std::signal(SIGTERM,term);
        if(interrupt!=SIG_ERR)std::signal(SIGINT,interrupt);
    }
    AlterEgo::PublicSeed::SeedCancellation cancellation{[](void*) noexcept{return refreshStopped!=0;},nullptr};
};
}
int SeedToolMain(int argc,char** argv){
    try{
        if(argc==2&&std::string(argv[1])=="--seed-contract"){
            using namespace AlterEgo;
            constexpr auto owner=Storage::Rev1::ArenaNet;
            std::cout<<PublicSeed::Json({{"database",owner.filename},{"application_id",owner.applicationId},
                {"schema",owner.schemaVersion},{"default_profile","standard"},
                {"profiles",{{"full",PublicSeed::FullSeedScope},{"standard",PublicSeed::StandardSeedScope}}}}).dump()<<'\n';
            return 0;
        }
        if(argc==2&&std::string(argv[1])=="--acquisition-plan"){
            using namespace AlterEgo;
            PublicSeed::Json additional=PublicSeed::Json::array();
            for(const auto& spec:AdditionalCatalog::AcquisitionSpecs)
                additional.push_back({{"kind",spec.dataset},{"endpoint",spec.endpoint},{"version",spec.version},{"numeric_batches",spec.numericBatches},{"standard",AdditionalCatalog::IncludedInStandard(spec.dataset)}});
            std::cout<<PublicSeed::Json({{"batch_limit",RefreshEngine::PublicBulkIdLimit},
                {"profession_schema",ProfessionMetadata::Schema},{"legend_schema",PublicCatalog::LegendSchema},
                {"additional",additional}}).dump()<<"\n";
            return 0;
        }
        if((argc==4||argc==5)&&std::string(argv[1])=="--verify"){
            AlterEgo::PublicSeed::AdmissionEvidence evidence;
            if(argc==5){evidence.remote=true;evidence.trustedManifestDigest=argv[4];}
            AlterEgo::PublicSeed::VerifyArenaNetSeed(fs::u8path(argv[2]),fs::u8path(argv[3]),evidence);
            return 0;
        }
        if(argc==3&&std::string(argv[1])=="--verify-db"){
            AlterEgo::PublicSeed::VerifyStandaloneCandidate(fs::u8path(argv[2]));
            return 0;
        }
        if(argc==2&&std::string(argv[1])=="--checksum-selftest"){
            using namespace AlterEgo::PublicSeed;
            if(Digest("")!="e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"||
               Digest("abc")!="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"||
               Digest(std::string(1000000,'a'))!="cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0")
                throw std::runtime_error("SHA-256 known-answer test failed");
            Sha256 split;split.Update("a",1);split.Update("bc",2);
            if(split.Finish()!=Digest("abc"))throw std::runtime_error("SHA-256 streaming test failed");
            bool cancelled=false;
            SeedCancellation stop{[](void*) noexcept{return true;},nullptr};
            try{stop.Checkpoint();}catch(...){cancelled=true;}
            if(!cancelled)throw std::runtime_error("Cancellation test failed");
            return 0;
        }
        using namespace AlterEgo::PublicSeed;
        constexpr auto databaseFilename=AlterEgo::Storage::Rev1::ArenaNet.filename;

        if(argc==4&&std::string(argv[1])=="--import-db"){
            const auto source=fs::u8path(argv[2]),root=fs::u8path(argv[3]);
            RequireSeed(RegularSeedFile(source,MaxSeedDatabaseBytes),"Invalid import fixture");
            fs::create_directories(root/"public-seed");
            fs::copy_file(source,root/"public-seed"/databaseFilename);
            ImportReport report;
            ImportTimings timings;
            const auto started=std::chrono::steady_clock::now();
            RequireSeed(InstallSuppliedSeed(root,{},&report,&timings)==InstallResult::Installed,"Compatible seed import failed");
            const auto elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count();
            Json result=Json::object();bool qualified=true;
            for(const auto& [key,r]:report){
                result[key]={{"supported",r.supported},{"failed",r.failed},{"inserted",r.inserted},{"updated",r.updated},{"retained",r.retained},{"rejected",r.rejected}};
                if(r.failed||r.rejected)qualified=false;
            }
            std::cout<<Json({{"seconds",elapsed},{"source_bytes",fs::file_size(source)},{"database_bytes",fs::file_size(root/"cache"/databaseFilename)},{"datasets",result},{"phase_ms",timings.milliseconds}}).dump()<<"\n";
            RequireSeed(qualified,"Published fixture contains rejected or failed dataset observations");
            return 0;
        }
        if(argc==4&&std::string(argv[1])=="--prepare-mixed-import"){
            using namespace AlterEgo;
            const auto source=fs::u8path(argv[2]),root=fs::u8path(argv[3]);
            fs::create_directories(root/"cache");const auto target=root/"cache"/databaseFilename;
            RequireSeed(!fs::exists(target),"Mixed import fixture already exists");
            Database::Connection input(source.u8string(),Database::Connection::OpenMode::ReadOnly);
            Database::Connection db(target.u8string(),Database::Connection::OpenMode::Create);
            input.BackupTo(db);
            Database::Transaction tx(db);
            db.Exec("DELETE FROM commerce_skin_items; DELETE FROM commerce_item_name_ids; DELETE FROM commerce_vendor_prices; DELETE FROM public_upgrade_items; DELETE FROM public_item_index; DELETE FROM reference_freshness WHERE dataset IN ('public_item_discovery','public_upgrades','commerce_item_map'); DELETE FROM native_item_flags WHERE item_id NOT IN (SELECT id FROM reference_items ORDER BY id LIMIT 1100); DELETE FROM reference_record_watermarks WHERE dataset='native_item_flags' AND id NOT IN (SELECT id FROM reference_items ORDER BY id LIMIT 1100); DELETE FROM reference_items WHERE id NOT IN (SELECT id FROM reference_items ORDER BY id LIMIT 1100)");
            const auto newer=std::max(Cache::ReferenceSnapshotTime(),db.Scalar("SELECT coalesce(max(verified_at),0)+1 FROM reference_items"));
            auto fresh=db.Prepare("UPDATE reference_items SET name='Mixed fixture newer local',verified_at=? WHERE id IN (SELECT id FROM reference_items ORDER BY id LIMIT 1000)");fresh.Bind(1,newer);fresh.Execute();
            db.Exec("UPDATE reference_items SET verified_at=verified_at-1,name='Mixed fixture older local' WHERE id NOT IN (SELECT id FROM reference_items ORDER BY id LIMIT 1000); UPDATE reference_record_watermarks SET request_at=(SELECT verified_at FROM reference_items WHERE reference_items.id=reference_record_watermarks.id) WHERE dataset='native_item_flags'");
            RequireSeed(input.Scalar("SELECT count(*) FROM reference_items WHERE id=4294967295")==0,"Mixed fixture local-only ID collision");
            Cache::StoreItemSnapshot(db,Cache::ItemDataset::Details,Json::array({Json{{"id",4294967295u},{"name","Mixed fixture local-only"},{"type",""},{"flags",Json::array()}}}),newer);
            tx.Commit();db.Verify();
            std::cout<<"Prepared mixed cache with 1000 newer, 100 older, and one local-only item\n";
            return 0;
        }
        if(argc==4&&std::string(argv[1])=="--from-observations-pair"){
            BuildSeedPair(fs::u8path(argv[3]),[&](SeedBuilder& sink){ReadSeedObservations(fs::u8path(argv[2]),sink);});
            return 0;
        }
        if(argc==5&&std::string(argv[1])=="--refresh-from-observations-pair"){
            const RefreshSignals signals;
            const bool changed=RefreshArenaNetPair(fs::u8path(argv[2]),fs::u8path(argv[4]),[&](const fs::path& stage){
                BuildCandidate(stage,[&](SeedBuilder& sink){ReadSeedObservations(fs::u8path(argv[3]),sink);},signals.cancellation);
            },signals.cancellation);
            return changed?0:SeedUnchangedExit;
        }
        if(argc==4&&std::string(argv[1])=="--from-observations"){
            BuildCandidate(fs::u8path(argv[3]),[&](SeedBuilder& sink){ReadSeedObservations(fs::u8path(argv[2]),sink);});
            return 0;
        }
        if(argc==4&&std::string(argv[1])=="--replay"){
            const auto input=fs::u8path(argv[2]);
            RequireSeed(RegularSeedFile(input,MaxSeedDatabaseBytes),"Invalid replay fixture");
            std::ifstream in(input,std::ios::binary);
            std::string body((std::istreambuf_iterator<char>(in)),{});
            auto responses=AlterEgo::Untrusted::Parse(body,AlterEgo::Untrusted::PublicApi);
            auto get=[&](const std::string& path)->SeedResponse{
                if(!responses.contains(path))throw std::runtime_error("Missing fixture response: "+path);
                return {AlterEgo::Cache::ReferenceSnapshotTime(),responses.at(path)};
            };
            BuildCandidate(fs::u8path(argv[3]),[&](SeedBuilder& sink){AcquireSeed(sink,get,[]{return AlterEgo::Cache::ReferenceSnapshotTime();});});
            return 0;
        }
        if(argc==3&&std::string(argv[1])=="--geography-sample"){
#ifdef AE_SEED_LIVE_HTTP
            namespace G=AlterEgo::Geography;
            SeedHttp get;
            StageSeedOutput(fs::u8path(argv[2]),[&](const fs::path& stage){
                const auto baseline=stage/"baseline.db",sample=stage/"sample.db";
                {
                    AlterEgo::Database::Connection db(baseline.u8string(),AlterEgo::Database::Connection::OpenMode::Create);
                    AlterEgo::Database::Migrate(db,AlterEgo::Cache::kPublicApplicationId,AlterEgo::Cache::kPublicSchemaVersion,AlterEgo::Cache::CreatePublicCacheSchema);
                    db.Exec("VACUUM");
                }
                fs::copy_file(baseline,sample);
                {
                    AlterEgo::Database::Connection db(sample.u8string(),AlterEgo::Database::Connection::OpenMode::Existing);
                    const std::vector<G::Scope> scopes={{"continent",1,0},{"continent",2,0},{"map",91,0},{"map",1150,0},
                        {"floor",1,1},{"floor",1,2},{"floor",1,3},{"floor",1,0},{"floor",1,-60},{"floor",2,1},{"floor",2,3},{"floor_map",1,2,5,91}};
                    std::set<std::string> expected;
                    size_t received=0,complete=0,bytes=0,links=0,waypoints=0,anonymous=0;
                    const auto start=std::chrono::steady_clock::now();
                    for(const auto& scope:scopes){
                        expected.insert(scope.Key());
                        SeedResponse response;
                        try{response=get(scope.Path());}catch(const std::exception& e){std::cerr<<scope.Key()<<": "<<e.what()<<"\n";continue;}
                        ++received;bytes+=response.body.dump().size();
                        const auto projection=G::Normalize(scope,response.body);
                        if(projection.complete)++complete;
                        for(const auto& e:projection.entries){if(e.fact.link)++links;if(e.fact.Teleportable())++waypoints;if(e.fact.kind=="hero"&&!e.fact.id)++anonymous;}
                        for(const auto& issue:projection.issues)std::cerr<<issue<<"\n";
                        std::cerr<<"Geography scope "<<scope.Key()<<": "<<projection.entries.size()<<" observations, complete="<<projection.complete<<"\n";
                        AlterEgo::Database::Transaction tx(db);G::Store(db,scope,projection,response.stamp);tx.Commit();
                    }
                    {AlterEgo::Database::Transaction tx(db);G::SetCoverage(db,expected,AlterEgo::Cache::ReferenceSnapshotTime(),false);tx.Commit();}
                    G::Verify(db,AlterEgo::Cache::ReferenceSnapshotTime()+60000000);
                    std::map<std::string,std::string> floorMap,target;
                    for(const auto& e:G::Read(db,G::Scope{"floor",1,2}))if(e.fact.region==5&&e.fact.map==91)floorMap[e.key]=e.fact.Key();
                    for(const auto& e:G::Read(db,G::Scope{"floor_map",1,2,5,91}))target[e.key]=e.fact.Key();
                    std::cerr<<"Geography target parity: floor="<<floorMap.size()<<", targeted="<<target.size()<<", equal="<<(!target.empty()&&floorMap==target)<<"\n";
                    std::cerr<<"Geography sample: "<<received<<"/"<<scopes.size()<<" requests, "<<complete<<" complete scopes, "<<bytes<<" compact JSON bytes, "
                        <<links<<" qualified links, "<<waypoints<<" waypoints, "<<anonymous<<" anonymous hero occurrences, "
                        <<std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()<<" seconds\n";
                    auto q=db.Prepare("SELECT kind,count(*) FROM geography_facts GROUP BY kind ORDER BY kind");
                    while(q.Step())std::cerr<<"Geography unique facts "<<q.Text(0)<<": "<<q.Integer(1)<<"\n";
                    std::cerr<<"Geography total facts: "<<db.Scalar("SELECT count(*) FROM geography_facts")<<", occurrences: "<<db.Scalar("SELECT count(*) FROM geography_occurrences")<<"\n";
                    q.Reset();db.Exec("VACUUM");db.Verify();
                    RequireSeed(received>0,"Geography sample returned no source data");
                }
                std::cerr<<"Geography compacted SQLite growth: "<<fs::file_size(sample)-fs::file_size(baseline)<<" bytes\n";
            });
            return 0;
#else
            throw std::runtime_error("Live HTTP transport not built");
#endif
        }
        if(argc==3&&(std::string(argv[1])=="--live"||std::string(argv[1])=="--live-pair")){
#ifdef AE_SEED_LIVE_HTTP
            SeedHttp get;
            auto generate=[&](SeedBuilder& sink){AcquireSeed(sink,get,[]{return AlterEgo::Cache::ReferenceSnapshotTime();});};
            if(std::string(argv[1])=="--live-pair")BuildSeedPair(fs::u8path(argv[2]),generate);
            else BuildCandidate(fs::u8path(argv[2]),generate);
            return 0;
#else
            throw std::runtime_error("Live HTTP transport not built; configure AE_SEED_LIVE_HTTP=ON");
#endif
        }
        if(argc==4&&std::string(argv[1])=="--refresh-live-pair"){
#ifdef AE_SEED_LIVE_HTTP
            const RefreshSignals signals;
            const bool changed=RefreshArenaNetPair(fs::u8path(argv[2]),fs::u8path(argv[3]),[&](const fs::path& stage){
                SeedHttp get(signals.cancellation);
                BuildCandidate(stage,[&](SeedBuilder& sink){AcquireSeed(sink,get,[]{return AlterEgo::Cache::ReferenceSnapshotTime();});},signals.cancellation);
            },signals.cancellation);
            return changed?0:SeedUnchangedExit;
#else
            throw std::runtime_error("Live HTTP transport not built; configure AE_SEED_LIVE_HTTP=ON");
#endif
        }
        throw std::runtime_error("usage: ae_public_seed_items --live[-pair] OUTPUT | --from-observations[-pair] INPUT OUTPUT | --refresh-live-pair BASELINE OUTPUT | --refresh-from-observations-pair BASELINE INPUT OUTPUT | --verify-db DB | --verify DB MANIFEST");
    }catch(const std::exception& e){std::cerr<<"Seed generation rejected: "<<e.what()<<"\n";return 1;}
}

