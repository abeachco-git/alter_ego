#pragma once
#include "WikiEventCache.h"
#include "WikiConsumerStore.h"
#include "WikiRotationCache.h"
#include "WikiVaultFactCache.h"
#include "BackgroundWorkers.h"
#include "StartupCoordinator.h"

namespace AlterEgo::WikiEvents {
inline std::atomic<bool> busy{false};
inline std::mutex statusMutex;
inline std::string status;
inline void SetStatus(const std::string& s){std::lock_guard<std::mutex> lock(statusMutex);status=s;}
inline std::string Status(){std::lock_guard<std::mutex> lock(statusMutex);return status;}
inline bool Load(const std::string& root,bool persistent) {
    Publish(Embedded());busy=false;SetStatus("");
    if(!persistent){SetStatus("SQLite unavailable; using embedded timers");return false;}
    try{Publish(LoadBest(root));return true;}
    catch(const Background::Cancelled&){throw;}
    catch(...){SetStatus("SQLite unavailable; using embedded timers");return false;}
}
}
namespace AlterEgo::WikiConsumers {
// View generation is invalidated by actual page departure (including hidden
// and collapsed windows). An old manual request cannot inherit a later visit.
inline std::atomic<uint64_t> demand{0};
inline void SetDemand(int page){
    const auto value=static_cast<uint64_t>(page==3?1:page==6?2:0);
    const auto prior=demand.load();
    if((prior&3)!=value)demand.store(((prior&~uint64_t{3})+4)|value);
}
inline bool Visible(Dataset kind,uint64_t token){
    return token==demand.load()&&(token&3)==(kind==Dataset::VaultReference?1u:2u);
}
inline size_t Index(Dataset kind){
    for(size_t i=0;i<std::size(Sources);++i)if(Sources[i].dataset==kind)return i;
    throw std::invalid_argument("Unknown Wiki consumer dataset");
}
inline std::array<std::atomic<int64_t>,5> success{},attempts{};
inline void PublishAge(Dataset kind,Age age){
    success[Index(kind)]=age.qualified;attempts[Index(kind)]=age.attempt;
}
inline Age CurrentAge(Dataset kind){return {success[Index(kind)].load(),attempts[Index(kind)].load()};}
struct Anchor {int64_t observed=0;std::vector<std::string> names;};
inline void PublishStored(Database::Connection& db,int64_t now){
    auto next=WikiRotations::ReadBest(db,now);
    // Independent evidence remains available without inventing coherent
    // forecast coverage. New disagreement suppresses that forecast.
    for(const auto& f:ReadFacts(db,Dataset::RaidBounties,now))
        if(f.observed>next.raid.observed&&next.raid.names[f.row][f.slot]!=f.name)next.raidForecastSafe=false;
    for(const auto& f:ReadFacts(db,Dataset::DailyFractals,now))
        if(f.observed>next.fractals.observed&&next.fractals.sets[f.row].dailies[f.slot]!=f.name)next.fractalForecastSafe=false;
    for(const auto& f:ReadFacts(db,Dataset::RecommendedFractals,now))
        if(f.observed>next.fractals.observed&&next.fractals.sets[f.row].recScales[f.slot]!=f.scale)next.fractalForecastSafe=false;
    for(const auto& f:ReadFacts(db,Dataset::FractalScales,now)){
        if(f.observed<=next.fractals.observed)continue;
        next.displayScales[f.row]=f.name;
        if(f.name!=next.fractals.scales[f.row])next.fractalForecastSafe=false;
    }
    auto vault=VaultObjectiveFacts::ReadBest(db,now);
    WikiRotations::Publish(std::move(next));
    VaultObjectiveFacts::Publish(std::move(vault));
}
inline bool Load(const std::string& root,bool persistent){
    SetDemand(-1);
    WikiRotations::Publish(WikiRotations::Embedded().raid,WikiRotations::Embedded().fractals);
    VaultObjectiveFacts::Publish(VaultObjectiveFacts::Embedded());
    for(const auto& s:Sources)PublishAge(s.dataset,{});
    if(!persistent)return false;
    try{
        Cache::Wiki::WithDb(root,[](auto& db){
            auto now=PublicCatalog::Now()+300;
            Database::Transaction tx(db);
            WikiRotations::MergeEmbedded(db,now);
            VaultObjectiveFacts::MergeEmbedded(db,now);
            tx.Commit();
            for(const auto& s:Sources){
                auto age=ReadAge(db,s.dataset);
                if(age.qualified>now)age.qualified=0;
                if(age.attempt>now)age.attempt=0;
                PublishAge(s.dataset,age);
            }
            PublishStored(db,now);
        });
        return true;
    }catch(const Background::Cancelled&){throw;}
    catch(...){return false; /* previously loaded embedded fallback */}
}
}
namespace AlterEgo::WikiReferenceStartup {
// Fallback projections never imply a durable owner or network permission.
// Reset before startup or after callback and worker drain.
inline std::atomic<bool> persistent{false};
inline bool PersistentAvailable(){return persistent.load(std::memory_order_acquire);}
inline void Reset(){persistent=false;}
inline bool Restore(const std::string& root,bool qualified){
    Reset();
    Background::Checkpoint();
    const bool events=WikiEvents::Load(root,qualified);
    Background::Checkpoint();
    const bool consumers=WikiConsumers::Load(root,qualified);
    Background::Checkpoint();
    persistent.store(qualified&&events&&consumers,std::memory_order_release);
    return PersistentAvailable();
}
// Use the same publication fence in the host and offline qualification.
inline bool RestoreAndPublish(Startup::Coordinator& startup,const std::string& root,bool qualified){
    try{
        const bool available=Restore(root,qualified);
        Background::Checkpoint();
        if(!startup.Publish(Startup::Domain::WikiFallback,available?Startup::Readiness::Ready:Startup::Readiness::Partial))
            throw std::runtime_error("Wiki fallback publication rejected");
        return available;
    }catch(...){Reset();throw;}
}
inline bool RetrievalAllowed(bool manual){
    return PersistentAvailable()&&!Background::Workers().Stopping()&&
        AutoRefreshPolicy::AllowRequest(manual,AutoRefreshPolicy::Dataset::PublicCatalog);
}
}
