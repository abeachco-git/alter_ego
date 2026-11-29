#pragma once
// Runtime admission uses the existing public repository owner before startup
// projections are loaded. No background network source is configured.
#include "PublicCatalog.h"
#include "PublicSeedBootstrap.h"
namespace AlterEgo::PublicCatalog {
inline PublicSeed::Bootstrapper seedBootstrap;
inline std::string seedStatus;
inline bool seedRetryPending=false;
inline std::string SeedStatus(){std::lock_guard<std::mutex> lock(stateMutex);return seedStatus;}
inline void BootstrapSeed(const std::string& root){
    using namespace PublicSeed;
    BootstrapResult result;
    try{
        const Storage::Paths paths(root);
        std::filesystem::create_directories(paths.base);
        const auto base=std::filesystem::canonical(paths.base);
        Storage::CheckMaintenancePath(base,"public-seed");
        Storage::CheckMaintenancePath(base,"cache/public-seed-retained");
        std::optional<SeedInput> supplied;
        const auto input=paths.PublicSeedInput();
        if(SeedPathPresent(input)){
            RequireSeed(std::filesystem::is_directory(std::filesystem::symlink_status(input)),"Invalid supplied seed directory");
            supplied=SeedInput{input/"public.db",input/"manifest.json",{}};
        }
        const SeedCancellation cancel{[](void*)noexcept{return Background::Workers().Stopping();},nullptr};
        // All base definitions are supported; additional endpoint activation
        // remains deferred. The ordinary startup and visible-demand loaders
        // below remain the direct ArenaNet fallback for missing records.
        const std::set<std::string> required(BaseDatasets.begin(),BaseDatasets.end());
        result=seedBootstrap.Run(paths.PublicSeedRetention(),required,
            [&](auto command){WithDb(root,std::move(command));},supplied,{},false,cancel);
    }catch(...){result.failure=BootstrapFailure::Owner;}
    std::lock_guard<std::mutex> lock(stateMutex);
    seedStatus=BootstrapStatus(result);seedRetryPending=false;
}
inline void RequestSeedRetry(const std::string& root){
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        if(seedRetryPending)return;
        seedRetryPending=true;
    }
    Background::Workers().Launch([root]{
        Background::Checkpoint();
        WithDb(root,[](auto& db){Background::Checkpoint();PublicSeed::ScheduleBootstrapRetry(db);});
        std::lock_guard<std::mutex> lock(stateMutex);
        seedRetryPending=false;seedStatus="Public seed retry scheduled for next addon startup";
    },[]{
        std::lock_guard<std::mutex> lock(stateMutex);
        seedRetryPending=false;seedStatus="Could not schedule public seed retry; existing data retained";
    });
}
}
