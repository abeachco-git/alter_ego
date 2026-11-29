// Standalone native host tool. No addon, credential manager, HTTP or user
// database input. NDJSON from the isolated public fetcher only.
#include "../src/PublicSeedValidation.h"
#include <fstream>
#include <iostream>
namespace fs=std::filesystem;
int main(int argc,char** argv){
    try{
        if(argc==4&&std::string(argv[1])=="--verify"){
            AlterEgo::PublicSeed::VerifyCandidateFile(fs::u8path(argv[2]),fs::u8path(argv[3]));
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
