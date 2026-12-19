#pragma once
#include "RefreshPolicy.h"
#include <mutex>
#include "../include/gw2live_validation.hpp"

namespace AlterEgo::LiveDemand {
// Scheduling ownership only: independent single-flight lanes do not
// consume another source's attempt clock or wait for its transport.
class Flight {
    mutable std::mutex mutex_;
    bool busy_=false;
    GWL_Context context_{};
    uint64_t capabilities_=0;
public:
    bool Claim(GWL_Context context={},uint64_t capabilities=0){
        std::lock_guard<std::mutex> lock(mutex_);
        if(busy_)return false;
        context_=context;capabilities_=capabilities;busy_=true;
        return true;
    }
    bool Pending(const GWL_Context& context,uint64_t capability)const{
        std::lock_guard<std::mutex> lock(mutex_);
        return busy_&&(capabilities_&capability)&&gwl_contract::same_context(context_,context);
    }
    void Release(){
        std::lock_guard<std::mutex> lock(mutex_);
        busy_=false;capabilities_=0;
    }
    template<class Job> bool Run(Job job){
        if(!Claim())return false;
        struct Exit {Flight& owner;~Exit(){owner.Release();}} exit{*this};
        return job();
    }
};
// Immutable receipt metadata can travel with the rows it admits. It is
// still subject to the original monotonic age and exact gameplay context.
struct Receipt {
    using Clock=std::chrono::steady_clock;
    RefreshEngine::LiveReadScope scope=RefreshEngine::LiveReadScope::Inventory;
    GWL_Context context{};
    Clock::time_point received{};
    int64_t stamp=0;
    size_t completeRows=0;
    std::optional<int64_t> CurrentStamp(const GWL_Context& current,Clock::time_point now)const{
        if(stamp>0&&gwl_contract::same_context(context,current)&&
            RefreshEngine::LiveObservationFresh(scope,received,now))return stamp;
        return {};
    }
    size_t CurrentCompleteRows(const GWL_Context& current,Clock::time_point now)const{
        return CurrentStamp(current,now)?completeRows:0;
    }
};
// No domain values or threads. Owner serializes each independent cadence.
template<RefreshEngine::LiveReadScope Scope> class Cadence {
    using Clock=std::chrono::steady_clock;
    GWL_Context attemptContext_{},demandContext_{};
    Clock::time_point started_{},demandSince_{};
    std::optional<Clock::time_point> retryAt_;
    Receipt receipt_{Scope};
    bool attempted_=false,newDemand_=false;
    std::optional<uint64_t> lastDemandFrame_;
    uint64_t demandGeneration_=0;
public:
    // Render frame identity, not wall-clock gaps: a low frame rate is
    // continuous demand. Multiple consumers in one frame coalesce. A
    // pending edge survives account-worker contention until a real claim.
    uint64_t ObserveDemand(const GWL_Context& context,uint64_t frame,Clock::time_point now=Clock::now()){
        if(!gwl_contract::context(context))return 0;
        const bool same=lastDemandFrame_&&gwl_contract::same_context(demandContext_,context);
        if(!same||frame<*lastDemandFrame_||frame-*lastDemandFrame_>1){
            if(demandGeneration_==UINT64_MAX){lastDemandFrame_.reset();newDemand_=false;return 0;}
            ++demandGeneration_;newDemand_=true;demandSince_=now;
        }
        demandContext_=context;lastDemandFrame_=frame;
        return demandGeneration_;
    }
    // Called by the visible owner after all consumers have rendered. An
    // unobserved frame ends the lease even if the next view opens immediately.
    void RetireUnseen(uint64_t frame){
        if(lastDemandFrame_&&*lastDemandFrame_!=frame){
            lastDemandFrame_.reset();newDemand_=false;
        }
    }
    bool DemandCurrent(const GWL_Context& context,uint64_t ticket)const{
        return ticket&&lastDemandFrame_&&ticket==demandGeneration_&&
            gwl_contract::same_context(demandContext_,context);
    }
    bool Demanded(const GWL_Context& context)const{return lastDemandFrame_&&gwl_contract::same_context(demandContext_,context);}
    bool DemandOverdue(const GWL_Context& context,Clock::time_point now)const{
        return Demanded(context)&&(now-demandSince_>=std::chrono::seconds(RefreshEngine::LiveObservationSeconds(Scope))||(receipt_.stamp>0&&gwl_contract::same_context(receipt_.context,context)&&!CurrentStamp(context,now)));
    }
    void Deferred(const GWL_Context& context,Clock::time_point now){
        if(attempted_&&gwl_contract::same_context(attemptContext_,context))retryAt_=now+RefreshEngine::LiveBusyRetry;
    }
    bool Due(const GWL_Context& context,bool manual,Clock::time_point now)const{
        if(!gwl_contract::context(context))return false;
        const bool same=attempted_&&gwl_contract::same_context(attemptContext_,context);
        if(same&&retryAt_)return now>=*retryAt_;
        const bool edge=newDemand_&&gwl_contract::same_context(demandContext_,context);
        return RefreshEngine::LiveReadDue(Scope,
            {true,true,manual,false,edge,true},same?std::optional<Clock::time_point>(started_):std::nullopt,now);
    }
    bool Claim(const GWL_Context& context,bool manual,Clock::time_point now){
        if(!Due(context,manual,now))return false;
        attemptContext_=context;started_=now;attempted_=true;retryAt_.reset();
        if(gwl_contract::same_context(demandContext_,context))newDemand_=false;
        return true;
    }
    void Accepted(const GWL_Context& context,int64_t stamp,Clock::time_point received,size_t completeRows=0){
        if(!attempted_||!gwl_contract::same_context(attemptContext_,context)||stamp<=0||received<started_)return;
        receipt_={Scope,context,received,stamp,completeRows};
    }
    Receipt PublishedReceipt()const{return receipt_;}
    std::optional<int64_t> CurrentStamp(const GWL_Context& context,Clock::time_point now)const{
        return receipt_.CurrentStamp(context,now);
    }
    size_t CurrentCompleteRows(const GWL_Context& context,Clock::time_point now)const{
        return receipt_.CurrentCompleteRows(context,now);
    }
    bool Current(const GWL_Context& context,int64_t stamp,Clock::time_point now)const{
        const auto current=CurrentStamp(context,now);
        return current&&*current==stamp;
    }
};
}
