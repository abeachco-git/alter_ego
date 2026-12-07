#pragma once
#include "wiki_seed_collection_journal.h"
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <thread>

namespace AlterEgo::WikiSeedHost {
inline bool WikiCheckpointDue(size_t newRecords,size_t newPages,int64_t seconds,bool force){
    return newRecords>0&&(force||newPages>=25||seconds>=300);
}
#ifdef AE_SEED_LIVE_HTTP
// The GitHub supervisor owns artifact transport. The collector requests an
// immutable journal range and waits for its confirmed remote upload.
class CollectionRemoteCheckpoint {
    using Clock=std::chrono::steady_clock;
    CollectionFs::path control_;
    size_t saved_,pages_;
    Clock::time_point last_=Clock::now();
    PublicSeed::SeedCancellation cancel_;
public:
    CollectionRemoteCheckpoint(size_t saved,size_t pages,const PublicSeed::SeedCancellation& cancel):
        saved_(saved),pages_(pages),cancel_(cancel){
        const auto* dir=std::getenv("AE_WIKI_CHECKPOINT_DIR");
        if(dir&&*dir){
            control_=CollectionFs::path(dir);
            PublicSeed::RequireSeed(CollectionFs::is_directory(control_)&&!CollectionFs::is_symlink(control_),
                "Invalid remote checkpoint control directory");
        }
        if(std::getenv("GITHUB_ACTIONS"))PublicSeed::RequireSeed(!control_.empty(),"Remote checkpoint supervisor required");
    }
    void Save(size_t records,size_t accepted,bool force){
        using namespace PublicSeed;
        namespace fs=CollectionFs;
        if(control_.empty())return;
        RequireSeed(records>=saved_&&accepted>=pages_,"Checkpoint cursor regressed");
        const auto elapsed=std::chrono::duration_cast<std::chrono::seconds>(Clock::now()-last_).count();
        if(!WikiCheckpointDue(records-saved_,accepted-pages_,elapsed,force))return;
        const auto request=control_/"request.json",ack=control_/"ack.json";
        RequireSeed(!fs::exists(request)&&!fs::exists(ack),"Unfinished remote checkpoint request");
        const auto temporary=control_/"request.tmp";
        WriteCollectionFile(temporary,Json{{"start",saved_},{"end",records}}.dump());
        fs::rename(temporary,request);
        std::cerr<<"Wiki remote checkpoint requested "<<saved_<<".."<<records<<"\n";
        const auto deadline=Clock::now()+std::chrono::minutes(4);
        while(!fs::exists(ack)){
            cancel_.Checkpoint();
            RequireSeed(Clock::now()<deadline,"Remote checkpoint upload timed out; acquisition stopped");
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        const auto reply=Untrusted::Parse(ReadCollectionFile(ack,4096),{4096,100,1024,8});
        RequireSeed(reply.at("start")==saved_&&reply.at("end")==records&&reply.at("ok")==true&&
            reply.at("artifact_id").is_string()&&reply.at("digest").is_string(),"Remote checkpoint upload failed; acquisition stopped");
        RequireSeed(!fs::exists(request),"Supervisor did not retire checkpoint request");
        fs::remove(ack);
        saved_=records;pages_=accepted;last_=Clock::now();
        std::cerr<<"Wiki remote checkpoint confirmed "<<reply.at("artifact_id")<<" through record "<<records<<"\n";
    }
};
#endif
}
