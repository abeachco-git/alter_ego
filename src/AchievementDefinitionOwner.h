#pragma once
// Public definitions only; private progress and rotating membership retain
// their independent owners. Configure once after loading the existing cache.
#include "AchievementCatalogCache.h"
#include "AchievementNamesCore.h"
#include "AutoRefreshPolicy.h"
#include "AchievementDefinitionCore.h"
#include "BackgroundWorkers.h"
#include "HttpClient.h"
#include "RefreshEngine.h"
#include "UntrustedInput.h"
#include <ctime>
#include <functional>
#include <limits>
#include <unordered_map>
namespace AlterEgo::AchievementDefinitions {
struct Record{Ptr def;int64_t stamp=0;};
using Plan=std::map<uint32_t,int64_t>;
struct State{
    std::mutex mutex,publication;
    std::string root;
    std::unordered_map<uint32_t,Record> records;
    std::function<void(const Ptr&)> publish;
};
inline State& Owner(){static State s;return s;}
inline void Configure(const std::string& root,const std::unordered_map<uint32_t,Ptr>& initial,
                      std::function<void(const Ptr&)> publish){
    auto& s=Owner();std::map<uint32_t,int64_t> stamps;
    try{stamps=Cache::ReadAchievementWatermarks(root);}catch(...){}
    std::lock_guard<std::mutex> lock(s.mutex);
    s.root=root;s.publish=std::move(publish);s.records.clear();
    for(const auto& [id,def]:initial)if(id&&def)s.records.emplace(id,Record{def,stamps.count(id)?stamps.at(id):0});
}
inline Plan MakePlan(const std::vector<uint32_t>& ids,bool force,bool revalidateStale){
    Plan out;auto& s=Owner();const auto now=std::time(nullptr);
    std::lock_guard<std::mutex> lock(s.mutex);
    for(auto id:ids)if(id){
        const auto it=s.records.find(id);
        const auto stamp=it==s.records.end()?0:it->second.stamp;
        if(force||it==s.records.end()||(revalidateStale&&!AchievementNames::DefinitionFresh(stamp,now)))
            out.emplace(id,stamp);
    }
    return out;
}
inline Plan SnapshotStamps(){
    Plan out;auto& s=Owner();std::lock_guard<std::mutex> lock(s.mutex);
    for(const auto& [id,record]:s.records)out.emplace(id,record.stamp);
    return out;
}
inline std::vector<uint32_t> Ids(const Plan& plan){
    std::vector<uint32_t> ids;ids.reserve(plan.size());
    for(const auto& [id,stamp]:plan){(void)stamp;ids.push_back(id);}
    return ids;
}
inline bool CoveredLocked(const State& s,uint32_t id,int64_t baseline){
    const auto it=s.records.find(id);return it!=s.records.end()&&it->second.stamp>baseline;
}
inline bool Pending(const std::vector<uint32_t>& ids){
    for(auto id:ids)if(RefreshEngine::InspectId(Cache::AchievementDefinitionWatermark,id).pending)return true;
    return false;
}
// Every actual producer shares the per-ID claim and durable publication path.
template<class Send>
inline void Fetch(const Plan& plan,const std::shared_ptr<RefreshEngine::IdBatch>& claim,Send&& send){
    auto& s=Owner();
    for(size_t start=0;start<claim->ids.size();start+=AchievementNames::BatchSize){
        Background::Checkpoint();
        const auto end=std::min(start+AchievementNames::BatchSize,claim->ids.size());
        std::vector<uint32_t> batch,covered;
        {
            std::lock_guard<std::mutex> lock(s.mutex);
            for(size_t i=start;i<end;++i){
                const auto id=claim->ids[i];
                (CoveredLocked(s,id,plan.at(id))?covered:batch).push_back(id);
            }
        }
        claim->ReleaseIds(covered.begin(),covered.end(),true);
        if(batch.empty())continue;
        std::string idStr;
        for(auto id:batch){if(!idStr.empty())idStr+=",";idStr+=std::to_string(id);}
        const auto stamp=Cache::ReferenceSnapshotTime();
        const auto reply=send("https://api.guildwars2.com/v2/achievements?ids="+idStr);
        Background::Checkpoint();
        bool committed=false;
        try{
            if(reply.status_code!=200)throw std::runtime_error("Achievement HTTP failure");
            const auto raw=Untrusted::Parse(reply.body,Untrusted::PublicApi);
            AchievementNames::ValidateBatch(batch,raw);
            Json rows=Json::object();
            std::unordered_map<uint32_t,Ptr> parsed;
            for(const auto& row:raw){
                auto d=std::make_shared<const Definition>(ParseApi(row));
                rows[std::to_string(d->id)]=EncodeObservation(*d,row);parsed.emplace(d->id,d);
            }
            std::lock_guard<std::mutex> publication(s.publication);
            Background::Checkpoint();
            Json accepted=Json::object();
            if(Cache::WriteAchievementObservations(s.root,rows,stamp,accepted)){
                for(const auto& [key,row]:accepted.items()){
                    (void)key;const auto id=AchievementNames::Id(row.at("id"));const auto def=parsed.at(id);
                    {std::lock_guard<std::mutex> lock(s.mutex);s.records[id]={def,stamp};}
                    if(s.publish)s.publish(def);
                }
                committed=true;
            }
        }catch(const Background::Cancelled&){throw;}catch(...){}
        Background::Checkpoint();
        // Only an actual failed transport attempt imposes ordinary cooldown.
        if(!committed&&reply.attempted)claim->MarkAttempted(batch.begin(),batch.end());
        claim->ReleaseIds(batch.begin(),batch.end(),committed);
        if(end<claim->ids.size())Background::Pause(std::chrono::milliseconds(200));
    }
}
inline Skinventory::HttpResponse SendApi(const std::string& url){return Skinventory::HttpClient::GetEx(url);}
inline void Request(const std::vector<uint32_t>& ids,bool manual,bool revalidateStale,ApiActivity::Reason reason){
    if(!AutoRefreshPolicy::AllowRequest(manual,AutoRefreshPolicy::Dataset::PublicCatalog))return;
    const auto plan=MakePlan(ids,false,revalidateStale);
    auto claim=RefreshEngine::ClaimIds(Cache::AchievementDefinitionWatermark,Ids(plan),manual);
    if(claim->ids.empty())return;
    Background::Workers().Launch([plan,claim,reason]{ApiActivity::ReasonScope scope(reason);Fetch(plan,claim,SendApi);});
}
// Synchronous consumers join overlapping requests. A forced observation must
// be newer than the admission baseline; a cached definition cannot prove rollover.
template<class Send>
inline std::vector<Ptr> AcquirePlanned(const std::vector<uint32_t>& ids,const Plan& baseline,bool bypassCooldown,Send&& send){
    Plan plan;for(auto id:ids){auto it=baseline.find(id);if(it!=baseline.end())plan.emplace(*it);}
    const auto wanted=Ids(plan);
    auto claim=RefreshEngine::ClaimIds(Cache::AchievementDefinitionWatermark,wanted,bypassCooldown);
    if(!claim->ids.empty())Fetch(plan,claim,send);
    if(!RefreshEngine::WaitForIds(Cache::AchievementDefinitionWatermark,wanted,[]{return Background::Workers().Stopping();}))
        return {};
    Background::Checkpoint();
    auto& s=Owner();std::lock_guard<std::mutex> lock(s.mutex);
    std::vector<Ptr> out;out.reserve(ids.size());
    for(auto id:ids){
        const auto it=s.records.find(id);const auto baseline=plan.find(id);
        if(it==s.records.end()||(baseline!=plan.end()&&!CoveredLocked(s,id,baseline->second)))return {};
        out.push_back(it->second.def);
    }
    return out;
}
inline std::vector<Ptr> AcquirePlanned(const std::vector<uint32_t>& ids,const Plan& baseline,bool bypassCooldown){
    return AcquirePlanned(ids,baseline,bypassCooldown,SendApi);
}
inline std::vector<Ptr> Acquire(const std::vector<uint32_t>& ids,bool force,bool bypassCooldown){
    return AcquirePlanned(ids,MakePlan(ids,force,true),bypassCooldown);
}
} // namespace AlterEgo::AchievementDefinitions
