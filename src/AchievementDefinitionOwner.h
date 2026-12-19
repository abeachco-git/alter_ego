#pragma once
// Public definitions only; private progress and rotating membership retain
// their independent owners. Configure once after loading the existing cache.
#include "AchievementCatalogCache.h"
#include "AchievementNamesCore.h"
#include "AutoRefreshPolicy.h"
#include "AchievementDefinitionCore.h"
#include "PublicSourceRows.h"
#include "BackgroundWorkers.h"
#include "HttpClient.h"
#include "RefreshEngine.h"
#include "RefreshStatusCore.h"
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
    std::set<uint32_t> failedIds; // exact unresolved qualified failures
    std::function<void(const Ptr&)> publish;
    std::function<void(const std::string&)> warn;
};
inline State& Owner(){static State s;return s;}
inline void Configure(const std::string& root,const std::unordered_map<uint32_t,Ptr>& initial,
                      std::function<void(const Ptr&)> publish,std::function<void(const std::string&)> warn={}){
    auto& s=Owner();std::map<uint32_t,int64_t> stamps;
    try{stamps=Cache::ReadAchievementWatermarks(root);}catch(...){}
    std::lock_guard<std::mutex> lock(s.mutex);
    s.root=root;s.publish=std::move(publish);s.warn=std::move(warn);s.records.clear();s.failedIds.clear();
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
// Inspect only the supplied category or pin IDs; a missing definition is
// not a failed retrieval. No claim, persistence, or transport is performed.
inline RefreshStatus::Aggregate Inspect(std::vector<uint32_t> ids,int64_t now){
    std::sort(ids.begin(),ids.end());ids.erase(std::unique(ids.begin(),ids.end()),ids.end());
    const auto claims=RefreshEngine::InspectIds(Cache::AchievementDefinitionWatermark,ids);
    const bool automatic=AutoRefreshPolicy::Enabled(AutoRefreshPolicy::Dataset::PublicCatalog);
    RefreshStatus::Aggregate result;
    auto& owner=Owner();std::lock_guard<std::mutex> lock(owner.mutex);
    for(size_t i=0;i<ids.size();++i){
        if(!ids[i])continue;
        const auto it=owner.records.find(ids[i]);
        const auto stamp=it==owner.records.end()?0:it->second.stamp/1000000;
        result.Add(RefreshStatus::IdScope(stamp,now,AchievementNames::DefinitionFreshness,automatic,
            claims[i].pending,owner.failedIds.count(ids[i])>0,claims[i].retrySeconds,"Achievement definition retrieval failed"),now);
    }
    return result;
}
// Every actual producer shares the per-ID claim and durable publication path.
template<class Send>
inline void Fetch(const Plan& plan,const std::shared_ptr<RefreshEngine::IdBatch>& claim,Send&& send,AchievementNames::RetrievalEvidence* evidence=nullptr){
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
        if(reply.Neutral()){
            claim->ReleaseIds(batch.begin(),batch.end());
            break;
        }
        std::set<uint32_t> committed;
        std::vector<std::string> issues;
        try{
            if(!PublicSource::ResponseStatus(reply.status_code,true))throw std::runtime_error("Achievement HTTP or admission failure");
            const auto raw=Untrusted::Parse(reply.body,Untrusted::PublicApi);
            const std::set<uint32_t> expected(batch.begin(),batch.end());
            std::map<uint32_t,Ptr> parsed;
            auto normalized=NormalizeApiBatch(expected,raw,&parsed);
            issues=std::move(normalized.issues);
            Json rows=Json::object();
            for(auto& row:normalized.rows){
                const auto id=AchievementNames::Id(row.at("id"));
                rows[std::to_string(id)]=std::move(row);
            }
            std::lock_guard<std::mutex> publication(s.publication);
            Background::Checkpoint();
            Json accepted=Json::object();
            if(!rows.empty()&&Cache::WriteAchievementObservations(s.root,rows,stamp,accepted)){
                for(const auto& [key,row]:accepted.items()){
                    (void)key;const auto id=AchievementNames::Id(row.at("id"));const auto def=parsed.at(id);
                    {std::lock_guard<std::mutex> lock(s.mutex);s.records[id]={def,stamp};}
                    if(s.publish)s.publish(def);
                }
                for(const auto& [id,def]:parsed){(void)def;committed.insert(id);}
            }else if(!rows.empty())issues.push_back("Achievement database publication failed");
        }catch(const Background::Cancelled&){throw;}
        catch(const nlohmann::json::exception&){issues.push_back("Invalid achievement response JSON");}
        catch(const std::exception& e){issues.push_back(e.what());}
        catch(...){issues.push_back("Unknown achievement definition failure");}
        Background::Checkpoint();
        // Only an actual failed transport attempt imposes ordinary cooldown.
        std::vector<uint32_t> failed;for(auto id:batch)if(!committed.count(id))failed.push_back(id);
        // Log only failed observations, after releasing publication/owner locks.
        if(evidence&&(!failed.empty()||!issues.empty()))evidence->Unqualified(reply);
        if(s.warn&&reply.HasFailureEvidence()&&(!failed.empty()||!issues.empty())){
            std::string message="Achievement definitions: HTTP "+std::to_string(reply.status_code)+
                ", requested "+std::to_string(batch.size())+", failed "+std::to_string(failed.size());
            if(!failed.empty()){
                message+="; IDs:";
                for(auto id:failed)message+=" "+std::to_string(id);
            }
            try{
                s.warn(message);
                for(const auto& issue:issues)s.warn(issue.substr(0,256));
            }catch(...){}
        }
        {
            std::lock_guard<std::mutex> lock(s.mutex);
            for(auto id:committed)s.failedIds.erase(id);
            if(reply.HasFailureEvidence())s.failedIds.insert(failed.begin(),failed.end());
        }
        if(reply.CompletedTransportAttempt())claim->MarkAttempted(failed.begin(),failed.end());
        claim->ReleaseIds(committed.begin(),committed.end(),true);
        claim->ReleaseIds(failed.begin(),failed.end(),false,reply.HasFailureEvidence());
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
inline std::vector<Ptr> AcquirePlanned(const std::vector<uint32_t>& ids,const Plan& baseline,bool bypassCooldown,Send&& send,AchievementNames::RetrievalEvidence* evidence=nullptr){
    Plan plan;for(auto id:ids){auto it=baseline.find(id);if(it!=baseline.end())plan.emplace(*it);}
    const auto wanted=Ids(plan);
    // The shared claim reports new failure evidence even for local setup
    // failures that must not establish a transport cooldown.
    std::map<uint32_t,RefreshEngine::MetadataRegistry::Clock::time_point> priorFailures;
    if(evidence)for(auto id:wanted)priorFailures.emplace(id,RefreshEngine::IdFailureObservation(Cache::AchievementDefinitionWatermark,id));
    auto claim=RefreshEngine::ClaimIds(Cache::AchievementDefinitionWatermark,wanted,bypassCooldown);
    if(!claim->ids.empty())Fetch(plan,claim,send,evidence);
    // Fetch may have stopped after a neutral batch; release unstarted IDs
    // before joining to avoid waiting on our own outstanding claim.
    claim.reset();
    if(!RefreshEngine::WaitForIds(Cache::AchievementDefinitionWatermark,wanted,[]{return Background::Workers().Stopping();}))
        return {};
    Background::Checkpoint();
    if(evidence)for(const auto& [id,previous]:priorFailures)
        if(RefreshEngine::IdFailureObservation(Cache::AchievementDefinitionWatermark,id)>previous)evidence->failed=true;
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
