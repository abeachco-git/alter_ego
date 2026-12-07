#pragma once
#include "NativeProgressCore.h"
#include "NativeAccounts.h"
#include "BackgroundWorkers.h"
#include "RefreshEngine.h"
#include "ApiActivity.h"
#include "ClearsReset.h"
#include <chrono>
#include <ctime>
#include <memory>
#include <thread>
#include <optional>
namespace AlterEgo::NativeProgress {
struct AchievementResult {
    int status=0;std::string error;
    std::shared_ptr<const Cache::AchievementSnapshot> snapshot;
    bool deferred=false;
};
struct AchievementEntry {
    uint64_t epoch=0;
    bool loaded=false;
    std::chrono::steady_clock::time_point finished{};
    int64_t failedAt=0,deferredUntil=0;
    int errorStatus=0;
    std::string error;
    std::shared_ptr<const Cache::AchievementSnapshot> snapshot;
};
inline std::mutex& AchievementMutex(){static std::mutex m;return m;}
inline std::map<std::string,AchievementEntry>& AchievementEntries(){static std::map<std::string,AchievementEntry> e;return e;}
// Only after joining all refresh workers, before a subsequent addon load.
inline void Reset(){std::lock_guard<std::mutex> lock(AchievementMutex());AchievementEntries().clear();}
// A failed try-lock is unknown shared-owner state, not proof of stale data.
inline std::optional<RefreshEngine::Eligibility> InspectAchievementEligibility(const std::string& account,
        int64_t localSuccess,int64_t interval,int64_t minimumEpoch,int64_t now){
    std::unique_lock<std::mutex> lock(AchievementMutex(),std::try_to_lock);
    if(!lock.owns_lock())return std::nullopt;
    auto it=AchievementEntries().find(account);
    if(it!=AchievementEntries().end()){
        bool current=false;
        for(const auto& a:NativeAccounts::Linked())if(a.id==account&&a.generation==it->second.epoch){current=true;break;}
        if(!current)return RefreshEngine::Eligibility{RefreshEngine::WaitReason::Due,now,true};
        // Adopt a sufficiently current shared snapshot; a failed refresh must
        // not cause repeated workers trying to adopt an expired one.
        if(it->second.snapshot&&it->second.snapshot->fetchedAt>localSuccess&&
           !RefreshEngine::Due(it->second.snapshot->fetchedAt,0,now,interval,false,minimumEpoch,
               RefreshEngine::Offset(account+"/achievements")))return RefreshEngine::Eligibility{RefreshEngine::WaitReason::Due,now,true};
        const auto ordinary=RefreshEngine::TimedEligibility(localSuccess,it->second.failedAt,now,interval,false,minimumEpoch,RefreshEngine::Offset(account+"/achievements"));
        // Clears always supplies a reset epoch; leave its existing policy unchanged.
        return minimumEpoch>0?ordinary:RefreshEngine::PaceDeferred(ordinary,it->second.deferredUntil,now);
    }
    return RefreshEngine::TimedEligibility(localSuccess,0,now,interval,false,minimumEpoch,RefreshEngine::Offset(account+"/achievements"));
}
inline bool AchievementDue(const std::string& account,int64_t localSuccess,int64_t interval,int64_t minimumEpoch=0){
    const auto inspected=InspectAchievementEligibility(account,localSuccess,interval,minimumEpoch,std::time(nullptr));
    return inspected&&inspected->due;
}
inline AchievementResult FetchAchievements(const std::string& root,const NativeAccounts::LinkedAccount& a,bool force=false,
        int64_t maxAge=RefreshEngine::BrowseSeconds,int64_t minimumEpoch=0,
        const Skinventory::HttpClient::Cancellation& cancelled={}){
    ApiActivity::ReasonScope reason(force?ApiActivity::Reason::Manual:ApiActivity::Reason::Objective);
    using Clock=std::chrono::steady_clock;
    const auto started=Clock::now();
    std::unique_lock<std::mutex> lock(AchievementMutex(),std::defer_lock);
    const auto stopped=[&]{return Background::Workers().Stopping()||(cancelled&&cancelled());};
    if(minimumEpoch>0){
        const auto admission=ClearsReset::WaitForBroker([&]{return lock.try_lock();},stopped,
            []{return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();},
            []{return Background::Workers().WaitFor(std::chrono::milliseconds(25));});
        if(admission!=ClearsReset::BrokerAdmission::Acquired)
            return {0,admission==ClearsReset::BrokerAdmission::TimedOut?"Achievement broker wait timed out":"Cancelled",{}};
    }else while(!lock.try_lock()){
        if(stopped())return {0,"Cancelled",{}};
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
    if(stopped())return {0,"Cancelled",{}};
    const auto& account=a.id;
    if(!NativeAccounts::Current(a))return {401,"Account changed or no linked account",{}};
    if(!a.permissions.count("progression"))return {403,"Missing progression permission",{}};
    auto& e=AchievementEntries()[account];
    if(e.epoch!=a.generation){e={};e.epoch=a.generation;}
    if(!e.loaded){
        e.loaded=true;
        try{
            auto saved=Cache::ReadAchievements(root,account,Cache::AchievementSnapshotKind::Verified);
            if(saved)e.snapshot=std::make_shared<const Cache::AchievementSnapshot>(std::move(*saved));
        }catch(...){/* A damaged cache is not evidence of current progress. */}
    }
    if(!NativeAccounts::Current(a))return {0,"Account changed",{}};
    const auto now=static_cast<int64_t>(std::time(nullptr));
    if(e.snapshot&&e.snapshot->fetchedAt>=minimumEpoch&&
       (minimumEpoch<=0||e.snapshot->observedUs/1000000>=minimumEpoch)&&
       (e.finished>=started||(!force&&!RefreshEngine::Due(e.snapshot->fetchedAt,0,now,maxAge,false,minimumEpoch,RefreshEngine::Offset(account+"/achievements")))))
        {ApiActivity::Session().Shared(e.finished>=started);return {200,{},e.snapshot};}
    if(RefreshEngine::RetryUntil(e.snapshot?e.snapshot->fetchedAt:0,e.failedAt,now,RefreshEngine::FailureSeconds,force))
        return {e.errorStatus,e.error.empty()?"Achievement retry cooldown":e.error,{}};
    auto fail=[&](int status,std::string error){
        e.failedAt=static_cast<int64_t>(std::time(nullptr));e.errorStatus=status;e.error=error;
        return AchievementResult{status,std::move(error),{}};
    };
    const bool resetRefresh=minimumEpoch>0;
    if(!resetRefresh&&!force&&e.deferredUntil>now)return {0,{}, {},true};
    const auto path=std::string("/v2/account/achievements");
    auto r=NativeAccounts::Request(a,resetRefresh?ClearsReset::FreshPath(path,ClearsReset::RequestToken()):path,
        {"progression"},resetRefresh?ClearsReset::NoCacheHeaders:"",false,cancelled);
    if(resetRefresh&&(r.status==400||r.status==404))
        r=NativeAccounts::Request(a,path,{"progression"},ClearsReset::NoCacheHeaders,false,cancelled);
    if(stopped())return {0,"Cancelled",{}};
    if(!NativeAccounts::Current(a))return {0,"Account changed",{}};
    if(!resetRefresh&&r.Neutral()){
        e.deferredUntil=RefreshEngine::AddSeconds(std::time(nullptr),5);
        return {0,{}, {},true};
    }
    if(!r)return fail(r.status,resetRefresh&&r.timedOut?"Request timed out":r.error);
    try{
        auto snapshot=std::make_shared<const Cache::AchievementSnapshot>(ParseAchievements(r.data,std::time(nullptr),r.observedUs));
        bool entered=false;
        const bool committed=NativeAccounts::CommitIfCurrent(a,[&]{
            entered=true;
            if(!Cache::WriteAchievements(root,account,*snapshot,Cache::AchievementSnapshotKind::Verified))return false;
            e.snapshot=snapshot;e.finished=Clock::now();e.failedAt=0;e.deferredUntil=0;e.error.clear();e.errorStatus=0;
            return true;
        });
        if(!committed){
            if(!entered)return {0,Background::Workers().Stopping()?"Cancelled":"Account changed",{}};
            return fail(0,"Could not commit verified achievement snapshot");
        }
        return {200,{},snapshot};
    }catch(...){return fail(0,"Invalid account achievement response or cache write failed");}
}
}
