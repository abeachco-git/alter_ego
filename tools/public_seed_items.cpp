// Standalone native seed generator and verifier. No addon or player database.
#include "public_seed_runner.h"
#include "public_seed_http.h"
#include "../tests/public_seed_regression.h"
#include <fstream>
#include <iostream>
namespace fs=std::filesystem;
static int SeedToolMain(int argc,char** argv){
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
        if(argc==4&&std::string(argv[1])=="--from-observations-pair"){
            BuildSeedPair(fs::u8path(argv[3]),[&](SeedBuilder& sink){ReadSeedObservations(fs::u8path(argv[2]),sink);});
            return 0;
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
        throw std::runtime_error("usage: ae_public_seed_items --live[-pair] NEW_DIRECTORY | --from-observations[-pair] INPUT NEW_DIRECTORY | --verify-db DB | --verify DB MANIFEST");
    }catch(const std::exception& e){std::cerr<<"Seed generation rejected: "<<e.what()<<"\n";return 1;}
}

int main(int argc,char** argv){
    if(argc==4&&std::string(argv[1])=="--regression"){
        try{AlterEgo::PublicSeed::Regression::Run(fs::u8path(argv[2]),argv[3],SeedToolMain);return 0;}
        catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
    }
    return SeedToolMain(argc,argv);
}
