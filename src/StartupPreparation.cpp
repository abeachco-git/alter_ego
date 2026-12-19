#include "LifecycleLog.h"
#include "StartupPreparation.h"
#include "RepositoryTiming.h"
#include "AddonShared.h"
#include "CacheDatabase.h"
#include "PublicSeedRuntime.h"
#include "StoragePaths.h"
#include "WikiSeedStartup.h"
#include "WikiEventRuntime.h"
#include "WikiConsumerRuntime.h"
#include "WikiImage.h"
#include "SkinCache.h"
#include "Commerce.h"
#include <stdexcept>

namespace AlterEgo::StartupPreparation {
using Startup::Domain;using Startup::Readiness;
void DrainRepositoryTimings(bool wait){
    if(!AlterEgo::Database::Timing::available.load(std::memory_order_acquire))return;
    const auto batch=AlterEgo::Database::Timing::Drain(wait);
    if(!APIDefs)return;
    for(size_t i=0;i<batch.count;++i){
        const auto& e=batch.events[i];
        const auto message=std::string("Repository timing: ")+e.owner+" / "+e.phase+" ("+
            std::to_string(e.microseconds/1000.0)+" ms; "+(e.success?"completed":"failed")+")";
        APIDefs->Log(LOGL_INFO,"AlterEgo",message.c_str());
    }
    if(batch.dropped)APIDefs->Log(LOGL_WARNING,"AlterEgo","Repository timing buffer overflow; some samples omitted.");
}

void RecordPhase(const char* label,const char* status) noexcept {
    try{LifecycleLog::Mark(std::string("startup phase: ")+label+" / "+status);}catch(...){}
}
void RecordTiming(const char* label,std::chrono::steady_clock::time_point began){
    const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now()-began).count();
    const auto message=std::string("Startup: ")+label+" ("+std::to_string(elapsed)+" ms)";
    if(APIDefs)APIDefs->Log(LOGL_INFO,"AlterEgo",message.c_str());
    LifecycleLog::Mark(message);
}
namespace {
template<class Work>
void Step(Startup::Coordinator& coordinator,Startup::Step step,Work work){
    Background::Checkpoint();
    coordinator.Enter(step);
    StartupTimed(Startup::Label(step),std::move(work));
}
}
bool PrepareArenaNet(Startup::Coordinator& coordinator,const std::string& maintenanceRoot,
    bool arenaReserved,bool publicReset,bool settingsOwnerRegistered){
    bool arenaQualified=false;
    if(arenaReserved)try{Step(coordinator,AlterEgo::Startup::Step::ArenaNet,[&]{
        // Startup-only seed acquisition and merge precede all public consumers.
        StartupTimed("ArenaNet seed check/install",[&]{AlterEgo::PublicSeedRuntime::Initialize(maintenanceRoot,publicReset,settingsOwnerRegistered);});
        AlterEgo::Background::Checkpoint();
        const auto seed=AlterEgo::PublicSeedRuntime::Status().message;
        if(!seed.empty())APIDefs->Log(LOGL_INFO,"AlterEgo",seed.c_str());
        const auto path=AlterEgo::Storage::Paths(maintenanceRoot).PublicCache();
        StartupTimed("ArenaNet worker registration request",[&]{
            if(!AlterEgo::Cache::PublicCacheOwner().Start(path))throw std::runtime_error("Public cache owner unavailable");
        });
        StartupTimed("ArenaNet owner qualification",[&]{
            AlterEgo::Cache::WithPublicCache(path,AlterEgo::Database::Connection::OpenMode::Create,[](auto& db){db.RequireIdle();});
        });
        arenaQualified=true;
    });}catch(const AlterEgo::Background::Cancelled&){throw;}
    catch(...){if(APIDefs)APIDefs->Log(LOGL_WARNING,"AlterEgo","ArenaNet owner unavailable; existing database retained.");}
    coordinator.Publish(Domain::ArenaNet,arenaQualified?Readiness::Ready:Readiness::Unavailable);
    return arenaQualified;
}
void PrepareOptional(Startup::Coordinator& coordinator,std::chrono::steady_clock::time_point origin,
    const std::string& maintenanceRoot,bool arenaQualified,bool wikiReserved,bool wikiAuto,bool marketRestored,
    Startup::Readiness (*restoreAchievements)()){
    // Existing joined startup lane continues optional work. Preserve the
    // existing automatic public batch admission at global activation.
    // Unexpected optional failures must not suppress the other domain.
    bool optionalFailure=!arenaQualified;
    const auto optional=[&](Domain domain,AlterEgo::Startup::Step step,auto work){
        try{
            Readiness result=Readiness::Partial;
            Step(coordinator,step,[&]{result=work();});
            coordinator.Publish(domain,result);
            if(result==Readiness::Unavailable)optionalFailure=true;
            const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-origin).count();
            const auto message=std::string("Startup milestone: ")+AlterEgo::Startup::Label(step)+
                (result==Readiness::Ready?" ready (":result==Readiness::Partial?" partial (":" unavailable (")+std::to_string(elapsed)+" ms since addon load)";
            if(APIDefs)APIDefs->Log(LOGL_INFO,"AlterEgo",message.c_str());
        }catch(const AlterEgo::Background::Cancelled&){throw;}
        catch(...){
            optionalFailure=true;coordinator.Publish(domain,Readiness::Unavailable);
            if(APIDefs)APIDefs->Log(LOGL_WARNING,"AlterEgo","Optional startup domain failed; core remains available.");
        }
    };
    const auto prepareAchievements=[&]{optional(Domain::Achievements,AlterEgo::Startup::Step::Achievements,[&]{
        return restoreAchievements();
    });};
    const auto prepareWiki=[&]{optional(Domain::Wiki,AlterEgo::Startup::Step::Wiki,[&]{
        bool ownerQualified=false;
        if(wikiReserved)try{
        bool ownerStarted=false;
        StartupTimed("Wiki seed check/install",[&]{AlterEgo::PublicSeedRuntime::InitializeWiki(maintenanceRoot,&AlterEgo::WikiEvents::Embedded(),wikiAuto);});
        AlterEgo::Background::Checkpoint();
        const auto wikiSeed=AlterEgo::PublicSeedRuntime::Status().message;
        if(!wikiSeed.empty())APIDefs->Log(LOGL_INFO,"AlterEgo",wikiSeed.c_str());
        StartupTimed("Wiki worker registration request",[&]{
            ownerStarted=AlterEgo::Cache::WikiCacheOwner().Start(AlterEgo::Storage::Paths(maintenanceRoot).WikiCache());
            if(!ownerStarted)APIDefs->Log(LOGL_WARNING,"AlterEgo","Wiki cache owner unavailable; existing database retained.");
        });
        if(ownerStarted){
            StartupTimed("Wiki owner qualification",[&]{AlterEgo::Cache::Wiki::WithDb(maintenanceRoot,[](auto& db){db.RequireIdle();});});
            ownerQualified=true;
        }
        }catch(const AlterEgo::Background::Cancelled&){throw;}
        catch(...){if(APIDefs)APIDefs->Log(LOGL_WARNING,"AlterEgo","Wiki owner qualification failed; existing fallback retained.");}
        coordinator.Enter(AlterEgo::Startup::Step::WikiReferences);
        bool persistent=false;
        StartupTimed("Wiki consumer projection",[&]{persistent=AlterEgo::WikiReferenceStartup::RestoreAndPublish(coordinator,maintenanceRoot,ownerQualified);});
        if(APIDefs)APIDefs->Log(LOGL_INFO,"AlterEgo",persistent?"Startup milestone: Wiki references published":"Startup milestone: embedded Wiki fallback published; durable retrieval unavailable");
        if(!persistent)return Readiness::Unavailable;
        // Artwork has its own publication fence. Its failure cannot retire
        // qualified references or local skin and Commerce projections.
        try{
            StartupTimed("Wiki artwork setup",[&]{Skinventory::WikiImage::Initialize(APIDefs,AlterEgo::Storage::Paths(maintenanceRoot).WikiImages().u8string());});
        }catch(const AlterEgo::Background::Cancelled&){throw;}
        catch(...){optionalFailure=true;}
        if(!Skinventory::WikiImage::Ready())optionalFailure=true;
        AlterEgo::Background::Checkpoint();
        return Readiness::Ready;
    });};
    const auto prepareSkins=[&]{optional(Domain::Skinventory,AlterEgo::Startup::Step::Skinventory,[&]{
        bool catalog=false,mapping=false;
        StartupTimed("Skin catalog and index",[&]{catalog=Skinventory::SkinCache::LoadFromDisk();});
        StartupTimed("Commerce mapping",[&]{mapping=Skinventory::Commerce::LoadItemMap();});
        // Local catalog, Commerce and ownership do not require Wiki artwork
        // or references. Their consumers independently fence those owners.
        return catalog&&mapping&&marketRestored?Readiness::Ready:Readiness::Partial;
    });};
    // Choose only between complete stages. No new lane, wait, preemption,
    // page-triggered install or transport permission is introduced.
    while(true){
        AlterEgo::Background::Checkpoint();
        switch(coordinator.NextOptional()){
        case Domain::Achievements:prepareAchievements();continue;
        case Domain::Wiki:prepareWiki();continue;
        case Domain::Skinventory:prepareSkins();continue;
        default:break;
        }
        break;
    }
    if(optionalFailure)throw std::runtime_error("Optional startup domain failed");
}
}
