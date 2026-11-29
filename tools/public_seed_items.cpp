// Standalone native host tool. No addon, credential manager, HTTP or user
// database input. NDJSON from the isolated public fetcher only.
#include "../src/PublicSeedBootstrap.h"
#include <fstream>
#include <iostream>
namespace fs=std::filesystem;
int main(int argc,char** argv){
    try{
        if(argc==2&&std::string(argv[1])=="--acquisition-plan"){
            using namespace AlterEgo;
            PublicSeed::Json additional=PublicSeed::Json::array();
            for(const auto& spec:AdditionalCatalog::AcquisitionSpecs)
                additional.push_back({{"kind",spec.dataset},{"endpoint",spec.endpoint},{"version",spec.version},{"numeric_batches",spec.numericBatches}});
            std::cout<<PublicSeed::Json({{"batch_limit",RefreshEngine::PublicBulkIdLimit},
                {"profession_schema",ProfessionMetadata::Schema},{"legend_schema",PublicCatalog::LegendSchema},
                {"additional",additional}}).dump()<<"\n";
            return 0;
        }
        if((argc==4||argc==5)&&std::string(argv[1])=="--verify"){
            AlterEgo::PublicSeed::AdmissionEvidence evidence;
            if(argc==5){evidence.remote=true;evidence.trustedManifestDigest=argv[4];}
            AlterEgo::PublicSeed::VerifyCandidateFile(fs::u8path(argv[2]),fs::u8path(argv[3]),evidence);
            return 0;
        }
        if(argc==5&&(std::string(argv[1])=="--stage-verify"||std::string(argv[1])=="--stage-cancel")){
            using namespace AlterEgo::PublicSeed;
            AdmissionEvidence evidence;
            unsigned checks=0;
            if(std::string(argv[1])=="--stage-cancel"){
                evidence.cancellation={[](void* ctx) noexcept{return ++*static_cast<unsigned*>(ctx)>=3;},&checks};
            }
            WithValidatedCandidate(fs::u8path(argv[4]),fs::u8path(argv[2]),fs::u8path(argv[3]),evidence,
                [](const fs::path& db,const fs::path& manifest){
                    if(!fs::is_regular_file(db)||!fs::is_regular_file(manifest))
                        throw std::runtime_error("Missing verified stage");
                    std::cout<<"Verified stage admitted\n";
                });
            return 0;
        }
        if(argc==5&&std::string(argv[1])=="--merge-additional-selftest"){
            using namespace AlterEgo;
            using namespace AlterEgo::PublicSeed;
            WithValidatedCandidate(fs::u8path(argv[4]),fs::u8path(argv[2]),fs::u8path(argv[3]),{},
                [](const fs::path& path,const fs::path&){
                    Database::Connection source(path.u8string(),Database::Connection::OpenMode::ReadOnly);
                    source.BoundUntrustedRead(std::chrono::seconds(90));
                    Database::Connection local(":memory:",Database::Connection::OpenMode::Create);
                    Database::Migrate(local,Cache::kPublicApplicationId,Cache::kPublicSchemaVersion,Cache::CreatePublicCacheSchema);
                    std::set<std::string> required{"minis","gliders","recipes"};
                    RequireSeed(MissingAdditionalCatalogs(local,required)==required,"Missing initial coverage");
                    auto mini=ReadAdditionalCandidate(source,"minis");
                    auto glider=ReadAdditionalCandidate(source,"gliders");
                    auto recipe=ReadAdditionalCandidate(source,"recipes");
                    {
                        Database::Transaction tx(local);
                        RequireSeed(AdditionalCatalog::Store(local,"minis",Json::array({9001}),
                            Json::array({{{"id",9001},{"name","Local older mini"}}}),mini.stamp-1),"Local older fixture");
                        tx.Commit();
                    }
                    RequireSeed(!CommitMissingAdditionalCatalog(local,mini),"Older complete local snapshot must win");
                    RequireSeed(AdditionalCatalog::Read(local,"minis").definitions.at(0).id=="9001","Local mini replaced");
                    RequireSeed(CommitMissingAdditionalCatalog(local,glider),"Missing glider not installed");
                    AdditionalCatalog::Verify(local,"gliders",glider.index,glider.stamp);
                    RequireSeed(MissingAdditionalCatalogs(local,required)==std::set<std::string>{"recipes"},"Wrong per-dataset coverage");
                    unsigned checks=0;
                    const SeedCancellation stop{[](void* p) noexcept{return ++*static_cast<unsigned*>(p)>=2;},&checks};
                    bool cancelled=false;
                    try{(void)CommitMissingAdditionalCatalog(local,recipe,stop);}catch(...){cancelled=true;}
                    RequireSeed(cancelled&&!HasLocalAdditionalCatalog(local,"recipes"),"Cancelled merge not rolled back");
                    {
                        Database::Transaction tx(local);
                        RequireSeed(AdditionalCatalog::Store(local,"recipes",recipe.index,recipe.rows,recipe.stamp+1),"Local newer fixture");
                        tx.Commit();
                    }
                    RequireSeed(!CommitMissingAdditionalCatalog(local,recipe),"Newer local snapshot replaced");
                    RequireSeed(AdditionalCatalog::Stamp(local,"recipes")==recipe.stamp+1,"Newer timestamp replaced");
                    RequireSeed(MissingAdditionalCatalogs(local,required).empty(),"Complete local plan not empty");
                    RequireSeed(!HasLocalAdditionalCatalog(local,"outfits"),"Undemanded catalog installed");
                    // Every supported codec round-trips through the shared writer.
                    for(const auto* dataset:AdditionalCatalog::Datasets){
                        if(HasLocalAdditionalCatalog(local,dataset))continue;
                        const auto observation=ReadAdditionalCandidate(source,dataset);
                        RequireSeed(CommitMissingAdditionalCatalog(local,observation),"Missing catalog merge failed");
                        AdditionalCatalog::Verify(local,dataset,observation.index,observation.stamp);
                    }
                    local.Verify();
                });
            return 0;
        }
        if(argc==5&&std::string(argv[1])=="--bootstrap-selftest"){
            using namespace AlterEgo;
            using namespace AlterEgo::PublicSeed;
            const auto temp=fs::u8path(argv[4])/"bootstrap-test";
            fs::create_directory(temp);
            const auto retention=temp/"retained";
            const auto live=temp/"local.db";
            const SeedInput supplied{fs::u8path(argv[2]),fs::u8path(argv[3]),{}};
            const std::set<std::string> required{"skills","pets","gliders"};
            const int64_t now=1700000000;
            auto owner=[&](auto command){
                Database::Connection db(live.u8string(),Database::Connection::OpenMode::Create);
                Database::Migrate(db,Cache::kPublicApplicationId,Cache::kPublicSchemaVersion,Cache::CreatePublicCacheSchema);
                command(db);
            };
            Bootstrapper bootstrap;
            int calls=0;
            SeedTransport unused=[&](const SeedCancellation&)->std::optional<SeedInput>{++calls;return std::nullopt;};
            auto cold=bootstrap.Run(retention,required,owner,supplied,unused,false,{},now);
            RequireSeed(cold.missing.empty()&&cold.attempted&&cold.retained&&cold.failure==BootstrapFailure::None&&calls==0,"Cold supplied bootstrap failed");
            const auto retained=RetainedSeed(retention).Current();
            RequireSeed(retained.has_value(),"Verified candidate not retained");
            const auto pointer=Storage::ReadMigrationBytes(retention/"current");
            const auto skip=bootstrap.Run(retention,required,owner,{},unused,true,{},now+1);
            RequireSeed(skip.missing.empty()&&!skip.attempted&&calls==0,"Complete local coverage retrieved again");
            // Simulate a later selective reset and restart. A failed retrieval
            // must not remove the prior candidate; it can still fill missing rows.
            owner([](auto& db){db.Exec("DELETE FROM reference_skills; DELETE FROM reference_record_watermarks WHERE dataset='skill_cache'; DELETE FROM reference_freshness WHERE dataset='seed_complete_skills'");});
            Bootstrapper restarted;
            SeedTransport failed=[&](const SeedCancellation& cancel)->std::optional<SeedInput>{
                ++calls;cancel.Checkpoint();
                const auto duplicate=restarted.Run(retention,required,owner,{},unused,true,{},now+2);
                RequireSeed(duplicate.coalesced,"Concurrent retrieval not coalesced");
                throw std::runtime_error("Injected retrieval failure");
            };
            const auto recovered=restarted.Run(retention,required,owner,{},failed,true,{},now+2);
            RequireSeed(recovered.missing.empty()&&recovered.retained&&recovered.failure==BootstrapFailure::Retrieval&&calls==1,"Failed retrieval did not reuse retained candidate");
            RequireSeed(Storage::ReadMigrationBytes(retention/"current")==pointer,"Failed retrieval changed active candidate");
            owner([](auto& db){
                RequireSeed(ReadBootstrapFailure(db)==BootstrapFailure::Retrieval,"Missing durable seed failure");
                db.Exec("DELETE FROM public_pets; DELETE FROM reference_freshness WHERE dataset='public_pets'");
            });
            const auto cooldown=restarted.Run(retention,required,owner,{},unused,false,{},now+3);
            RequireSeed(cooldown.missing.empty()&&cooldown.deferred&&calls==1,"Cooldown bypassed or retained data unavailable");
            // A malformed explicit runtime input must not bypass an independent retained candidate.
            owner([](auto& db){db.Exec("DELETE FROM reference_skills; DELETE FROM reference_record_watermarks WHERE dataset='skill_cache'; DELETE FROM reference_freshness WHERE dataset='seed_complete_skills'");});
            RequireSeed(!InspectSuppliedSeed(fs::canonical(temp)), "Absent supplied path treated as invalid");
            Storage::WriteMigrationBytes(temp/"public-seed","not a directory");
            const auto badPath=InspectSuppliedSeed(fs::canonical(temp));
            RequireSeed(badPath&&badPath->rejectedPath,"Malformed supplied path not rejected");
            const auto pathRecovered=restarted.Run(retention,required,owner,badPath,{},true,{},now+4);
            RequireSeed(pathRecovered.missing.empty()&&pathRecovered.retained&&pathRecovered.failure==BootstrapFailure::Admission,"Malformed supplied path bypassed retained fallback");
            RequireSeed(Storage::ReadMigrationBytes(retention/"current")==pointer,"Malformed supplied path changed retained candidate");
            RequireSeed(Storage::ReadMigrationBytes(temp/"public-seed")=="not a directory","Malformed supplied path was modified");
            fs::remove(temp/"public-seed");
            // No retained candidate: direct fallback receives exactly the
            // missing catalog plan. A cancelled attempt does not persist retry.
            const auto emptyRoot=temp/"empty-retention";
            const std::set<std::string> partial{"traits","pets"};
            owner([](auto& db){ScheduleBootstrapRetry(db);});
            bool stopped=false;
            SeedTransport cancelTransport=[&](const SeedCancellation&)->std::optional<SeedInput>{++calls;stopped=true;return std::nullopt;};
            const SeedCancellation cancel{[](void* p)noexcept{return *static_cast<bool*>(p);},&stopped};
            const auto interrupted=restarted.Run(emptyRoot,partial,owner,{},cancelTransport,false,cancel,now+4);
            RequireSeed(interrupted.cancelled&&calls==2,"Injected retrieval not cancelled");
            owner([](auto& db){
                RequireSeed(PublicCatalog::Fresh(db,"public_seed_attempt")==1700000004&&PublicCatalog::Fresh(db,"public_seed_manual")==1,"Cancelled retry consumed");
            });
            stopped=false;
            SeedTransport invalid=[&](const SeedCancellation&)->std::optional<SeedInput>{++calls;return supplied;};
            const auto rejected=restarted.Run(emptyRoot,partial,owner,{},invalid,false,{},now+5);
            RequireSeed(rejected.failure==BootstrapFailure::Admission&&rejected.missing==std::set<std::string>{"traits"}&&calls==3,"Untrusted remote seed admitted or fallback plan wrong");
            owner([](auto& db){RequireSeed(PublicCatalog::Fresh(db,"public_seed_manual")==0,"Manual retry not consumed");});
            const auto digest=DigestFile(supplied.manifest,fs::file_size(supplied.manifest),MaxSeedManifestBytes);
            SeedTransport trusted=[&](const SeedCancellation&)->std::optional<SeedInput>{
                ++calls;return SeedInput{supplied.db,supplied.manifest,digest};
            };
            const auto trustedResult=restarted.Run(emptyRoot,partial,owner,{},trusted,true,{},now+6);
            RequireSeed(trustedResult.missing.empty()&&trustedResult.retained&&trustedResult.failure==BootstrapFailure::None&&calls==4,"Trusted injected retrieval failed");

            // Interrupt after one dataset commits, before pointer publication.
            const auto interruptedDb=temp/"interrupted.db";
            const auto interruptedRoot=temp/"interrupted-retention";
            bool stopAfterFirst=true;
            auto interruptedOwner=[&](auto command){
                Database::Connection db(interruptedDb.u8string(),Database::Connection::OpenMode::Create);
                Database::Migrate(db,Cache::kPublicApplicationId,Cache::kPublicSchemaVersion,Cache::CreatePublicCacheSchema);
                command(db);
                if(stopAfterFirst&&HasLocalAdditionalCatalog(db,"gliders"))stopped=true;
            };
            const std::set<std::string> interruptedRequired{"gliders","skills"};
            auto partialMerge=restarted.Run(interruptedRoot,interruptedRequired,interruptedOwner,supplied,{},false,cancel,now+7);
            RequireSeed(partialMerge.cancelled&&!SeedPathPresent(interruptedRoot/"current"),"Interrupted stage published candidate");
            stopAfterFirst=false;stopped=false;
            interruptedOwner([](auto& db){
                RequireSeed(HasLocalAdditionalCatalog(db,"gliders")&&!HasLocalBaseCatalog(db,"skills"),"Committed partial coverage lost");
                RequireSeed(PublicCatalog::Fresh(db,"public_seed_attempt")==0,"Interrupted merge recorded failure");
            });
            Bootstrapper afterRestart;
            const auto resumed=afterRestart.Run(interruptedRoot,interruptedRequired,interruptedOwner,supplied,{},false,{},now+8);
            RequireSeed(resumed.missing.empty()&&resumed.retained,"Interrupted seed did not resume");

            // A foreign file in the inactive slot must never be removed by
            // retention. Use a distinct valid manifest for a replacement.
            const auto active=Storage::ReadMigrationBytes(emptyRoot/"current");
            const char inactive=active[0]=='a'?'b':'a';
            const auto foreign=emptyRoot/std::string(1,inactive);
            fs::create_directory(foreign);
            Storage::WriteMigrationBytes(foreign/"public.db","foreign database bytes");
            Storage::WriteMigrationBytes(foreign/"manifest.json","foreign manifest");
            const auto changedManifest=temp/"changed-manifest.json";
            auto manifest=Untrusted::Parse(Storage::ReadMigrationBytes(supplied.manifest),Untrusted::PublicApi);
            manifest["observations_sha256"]=std::string(64,'f');
            Storage::WriteMigrationBytes(changedManifest,manifest.dump());
            const SeedInput replacement{supplied.db,changedManifest,{}};
            const auto replacementResult=restarted.Run(emptyRoot,{"specializations"},owner,replacement,{},true,{},now+9);
            RequireSeed(replacementResult.failure==BootstrapFailure::Retention&&replacementResult.missing.empty(),"Foreign inactive slot not rejected");
            RequireSeed(Storage::ReadMigrationBytes(emptyRoot/"current")==active&&Storage::ReadMigrationBytes(foreign/"public.db")=="foreign database bytes","Prior/foreign candidate replaced");

            fs::remove_all(temp); // Test-owned temporary tree only.
            return 0;
        }
        if(argc==5&&std::string(argv[1])=="--merge-base-selftest"){
            using namespace AlterEgo;
            using namespace AlterEgo::PublicSeed;
            WithValidatedCandidate(fs::u8path(argv[4]),fs::u8path(argv[2]),fs::u8path(argv[3]),{},
                [](const fs::path& path,const fs::path&){
                    Database::Connection source(path.u8string(),Database::Connection::OpenMode::ReadOnly);
                    source.BoundUntrustedRead(std::chrono::seconds(90));
                    Database::Connection local(":memory:",Database::Connection::OpenMode::Create);
                    Database::Migrate(local,Cache::kPublicApplicationId,Cache::kPublicSchemaVersion,Cache::CreatePublicCacheSchema);
                    const std::set<std::string> required(BaseDatasets.begin(),BaseDatasets.end());
                    RequireSeed(MissingCatalogs(local,required)==required,"Cold base coverage");
                    const auto skills=ReadBaseCandidate(source,"skills");
                    const auto items=ReadBaseCandidate(source,"items");
                    const auto pets=ReadBaseCandidate(source,"pets");
                    const auto currencies=ReadBaseCandidate(source,"currencies");
                    {
                        Database::Transaction tx(local);
                        Cache::StoreReferenceObservations(local,Cache::ReferenceDataset::Skills,
                            Json::array({{{"id",100},{"name","Newer invocation"},{"professions",Json::array({"Revenant"})}}}),skills.stamps.at(100)+1);
                        Cache::StoreItemSnapshot(local,Cache::ItemDataset::Details,
                            Json::array({{{"id",6},{"name","Newer armor"},{"type","Armor"},{"flags",Json::array()}}}),items.rows.at(5).at("verified_at").get<int64_t>()+1);
                        PublicCatalog::StorePets(local,PublicCatalog::ParsePets(Json::array({{{"id",2},{"name","Older complete local pet"}}})),pets.marks.at("public_pets")-1);
                        NativeInventory::StoreCurrencyRows(local,Json::array({{{"id",1},{"name",""},{"order",0}}}),currencies.stamps.at(1)+1);
                        tx.Commit();
                    }
                    RequireSeed(!HasLocalBaseCatalog(local,"skills")&&!HasLocalBaseCatalog(local,"currencies"),"Partial rows became full coverage");
                    RequireSeed(!CommitMissingBaseCatalog(local,pets),"Complete older local pets replaced");
                    const auto groups=ReadBaseCandidate(source,"achievement_groups");
                    unsigned checks=0;
                    const SeedCancellation stop{[](void* p) noexcept{return ++*static_cast<unsigned*>(p)>=2;},&checks};
                    bool cancelled=false;
                    try{(void)CommitMissingBaseCatalog(local,groups,stop);}catch(...){cancelled=true;}
                    RequireSeed(cancelled&&!HasLocalBaseCatalog(local,"achievement_groups"),"Cancelled base merge not rolled back");
                    for(const auto* key:BaseDatasets){
                        if(HasLocalBaseCatalog(local,key))continue;
                        auto observation=ReadBaseCandidate(source,key);
                        RequireSeed(CommitMissingBaseCatalog(local,observation),"Missing base merge failed");
                        RequireSeed(HasLocalBaseCatalog(local,key),"Base merge did not establish readiness");
                        RequireSeed(!CommitMissingBaseCatalog(local,observation),"Complete local base replaced");
                    }
                    RequireSeed(MissingCatalogs(local,required).empty(),"Missing base coverage after merge");
                    // Preserve a newer complete local opening index, but do
                    // not advertise acquisition or upgrade coverage for IDs
                    // absent from the seed.
                    Database::Connection mixed(":memory:",Database::Connection::OpenMode::Create);
                    Database::Migrate(mixed,Cache::kPublicApplicationId,Cache::kPublicSchemaVersion,Cache::CreatePublicCacheSchema);
                    {
                        Database::Transaction tx(mixed);
                        mixed.Exec("INSERT INTO public_item_index VALUES(9001)");
                        PublicCatalog::Mark(mixed,"public_item_discovery",items.marks.at("public_item_discovery")+1);
                        tx.Commit();
                    }
                    RequireSeed(CommitMissingBaseCatalog(mixed,items),"Mixed item observations not merged");
                    RequireSeed(!HasLocalBaseCatalog(mixed,"items")&&mixed.Scalar("SELECT count(*) FROM public_item_index WHERE id=9001")==1,"Mixed local index replaced");
                    RequireSeed(PublicCatalog::Fresh(mixed,"public_upgrades")==0&&PublicCatalog::Fresh(mixed,"commerce_item_map")==0,"Invented mixed index coverage");
                    RequireSeed(MissingCatalogs(mixed,{"items"})==std::set<std::string>{"items"},"Direct item fallback not required");
                    mixed.Verify();
                    // A newer verified names index may extend beyond an older seed.
                    const auto achievements=ReadBaseCandidate(source,"achievements");
                    {
                        Database::Transaction tx(mixed);
                        mixed.Exec("INSERT INTO achievement_names VALUES(1,'Newer local name'),(2,'Untyped achievement'),(9001,'New local achievement')");
                        PublicCatalog::Mark(mixed,"ach_name_index_verified",achievements.marks.at("ach_name_index_verified")+1);
                        tx.Commit();
                    }
                    RequireSeed(CommitMissingBaseCatalog(mixed,achievements),"Mixed achievements not merged");
                    RequireSeed(mixed.Scalar("SELECT count(*) FROM achievement_names WHERE id=1 AND name='Newer local name'")==1,"Verified local achievement name replaced");
                    RequireSeed(mixed.Scalar("SELECT count(*) FROM achievement_definitions WHERE id=2 AND type=''")==1,"Untyped achievement lost in merge");
                    RequireSeed(!HasLocalBaseCatalog(mixed,"achievements")&&PublicCatalog::Fresh(mixed,SeedCompleteKey("achievements"))==0,"Invented achievement coverage");
                    RequireSeed(MissingCatalogs(mixed,{"achievements"})==std::set<std::string>{"achievements"},"Missing achievement fallback not required");
                    {
                        Database::Transaction tx(mixed);
                        Json row=achievements.rows.at(0);row["id"]=9001;row["name"]="New local achievement";
                        Cache::StoreAchievementObservations(mixed,Json{{"9001",row}},achievements.stamps.at(1)+1000000);
                        tx.Commit();
                    }
                    RequireSeed(HasLocalBaseCatalog(mixed,"achievements"),"Directly completed achievement coverage not recognized");
                    RequireSeed(!CommitMissingBaseCatalog(mixed,achievements),"Complete local achievements replaced");
                    mixed.Verify();
                    RequireSeed(local.Scalar("SELECT count(*) FROM reference_skills WHERE id=100 AND name='Newer invocation'")==1,"Newer skill replaced");
                    RequireSeed(local.Scalar("SELECT count(*) FROM reference_skills WHERE id=102 AND name=''")==1,"Blank skill discarded");
                    RequireSeed(local.Scalar("SELECT count(*) FROM reference_items WHERE id=6 AND name='Newer armor'")==1,"Newer item replaced");
                    RequireSeed(local.Scalar("SELECT count(*) FROM native_currencies WHERE id=1 AND name=''")==1,"Newer blank currency replaced");
                    RequireSeed(local.Scalar("SELECT count(*) FROM public_legends WHERE name='Newer invocation'")==1,"Legend invocation not canonical");
                    RequireSeed(local.Scalar("SELECT count(*) FROM public_pets WHERE id=2")==1,"Complete local pet replaced");
                    RequireSeed(local.Scalar("SELECT count(*) FROM skins WHERE fashion<>0")==0,"Seed fabricated Fashion membership");
                    RequireSeed(local.Scalar((std::string("SELECT count(*) FROM reference_record_watermarks WHERE dataset='skill_cache' AND id=101 AND request_at=")+std::to_string(skills.stamps.at(101))).c_str())==1,"Original skill stamp changed");
                    RequireSeed(local.Scalar("SELECT count(*) FROM public_additional_snapshots")==0,"Undemanded additional data installed");
                    local.Verify();
                });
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
        if(argc!=3)throw std::runtime_error("usage: ae_public_seed_items OBSERVATIONS.ndjson NEW_PUBLIC.db");
        const fs::path input=argv[1],output=argv[2];
        if(!fs::is_regular_file(input)||fs::file_size(input)>256ull*1024*1024||
           fs::exists(output)||fs::is_symlink(output))throw std::runtime_error("Invalid seed staging paths");
        for(const auto* suffix:{"-wal","-shm","-journal"})
            if(fs::exists(output.string()+suffix)||fs::is_symlink(output.string()+suffix))
                throw std::runtime_error("Existing recovery sidecar");
        std::ifstream in(input,std::ios::binary);
        if(!in)throw std::runtime_error("Cannot open staged observations");
        using namespace AlterEgo;
        Database::Connection db(output.u8string(),Database::Connection::OpenMode::Create);
        Database::Migrate(db,Cache::kPublicApplicationId,Cache::kPublicSchemaVersion,Cache::CreatePublicCacheSchema);
        PublicSeed::Items builder(db);
        PublicSeed::Catalogs catalogs(db);
        PublicSeed::References references(db,catalogs.LegendSkills());
        PublicSeed::Json groups;
        std::string line;size_t count=0;
        while(std::getline(in,line)){
            if(++count>PublicSeed::MaxItems*8+24)throw std::runtime_error("Too many staged batches");
            auto row=Untrusted::Parse(line,Untrusted::PublicApi);
            const auto kind=row.at("kind").get<std::string>();
            try{
            if(kind=="begin"&&count==1)builder.Begin(row.at("index"),row.at("market"),row.at("request_us").get<int64_t>());
            else if(kind=="batch")builder.Batch(row);
            else if(kind=="finish"&&!builder.Finished())builder.Finish(row);
            else if(builder.Finished()&&catalogs.Finished()&&kind.compare(0,10,"reference_")==0)references.Store(row);
            else if(builder.Finished()&&!catalogs.Finished())catalogs.Store(row);
            else if(references.Finished()&&groups.is_null()&&kind=="achievement_groups")groups=PublicSeed::StoreGroups(db,row);
            else throw std::runtime_error("Unexpected staged observation");
            }catch(const std::exception& e){
                throw std::runtime_error("Observation "+std::to_string(count)+" ("+kind+"): "+e.what());
            }
        }
        if(!in.eof()||(!builder.Finished()||!catalogs.Finished()||!references.Finished()||groups.is_null()))throw std::runtime_error("Incomplete observation stream");
        PublicSeed::VerifyLocalExclusions(db);
        db.Verify();
        PublicSeed::Json coverage=references.Coverage();
        coverage["items"]=builder.Coverage();
        for(const auto& [key,value]:catalogs.Coverage().items())coverage[key]=value;
        coverage["achievement_groups"]=groups;
        std::cout<<coverage.dump()<<"\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<"Seed generation rejected: "<<e.what()<<"\n";return 1;}
}
