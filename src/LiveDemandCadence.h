#pragma once
#include "RefreshPolicy.h"
#include "../include/gw2live_validation.hpp"

namespace AlterEgo::LiveDemand {
// No domain values or threads. Owner serializes each independent cadence.
template<RefreshEngine::LiveReadScope Scope> class Cadence {
    using Clock=std::chrono::steady_clock;
    GWL_Context attemptContext_{},receiptContext_{},demandContext_{};
    Clock::time_point started_{},receivedStart_{};
    int64_t receivedStamp_=0;
    size_t completeRows_=0; // optional exact committed extent, not an API success clock
    bool attempted_=false,received_=false,newDemand_=false;
    std::optional<uint64_t> lastDemandFrame_;
    uint64_t demandGeneration_=0;
public:
    // Render frame identity, not wall-clock gaps: a low frame rate is
    // continuous demand. Multiple consumers in one frame coalesce. A
    // pending edge survives account-worker contention until a real claim.
    uint64_t ObserveDemand(const GWL_Context& context,uint64_t frame){
        if(!gwl_contract::context(context))return 0;
        const bool same=lastDemandFrame_&&gwl_contract::same_context(demandContext_,context);
        if(!same||frame<*lastDemandFrame_||frame-*lastDemandFrame_>1){
            if(demandGeneration_==UINT64_MAX){lastDemandFrame_.reset();newDemand_=false;return 0;}
            ++demandGeneration_;newDemand_=true;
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
    bool Due(const GWL_Context& context,bool manual,Clock::time_point now)const{
        if(!gwl_contract::context(context))return false;
        const bool same=attempted_&&gwl_contract::same_context(attemptContext_,context);
        const bool edge=newDemand_&&gwl_contract::same_context(demandContext_,context);
        return RefreshEngine::LiveReadDue(Scope,
            {true,true,manual,false,edge,true},same?std::optional<Clock::time_point>(started_):std::nullopt,now);
    }
    bool Claim(const GWL_Context& context,bool manual,Clock::time_point now){
        if(!Due(context,manual,now))return false;
        attemptContext_=context;started_=now;attempted_=true;
        if(gwl_contract::same_context(demandContext_,context))newDemand_=false;
        return true;
    }
    void Accepted(const GWL_Context& context,int64_t stamp,size_t completeRows=0){
        if(!attempted_||!gwl_contract::same_context(attemptContext_,context)||stamp<=0)return;
        receiptContext_=context;receivedStart_=started_;receivedStamp_=stamp;received_=true;
        completeRows_=completeRows;
    }
    std::optional<int64_t> CurrentStamp(const GWL_Context& context,Clock::time_point now)const{
        if(received_&&receivedStamp_>0&&gwl_contract::same_context(receiptContext_,context)&&
            now>=receivedStart_&&now-receivedStart_<std::chrono::seconds(RefreshEngine::LiveReadSeconds(Scope)))
            return receivedStamp_;
        return {};
    }
    size_t CurrentCompleteRows(const GWL_Context& context,Clock::time_point now)const{
        return CurrentStamp(context,now)?completeRows_:0;
    }
    bool Current(const GWL_Context& context,int64_t stamp,Clock::time_point now)const{
        const auto current=CurrentStamp(context,now);
        return current&&*current==stamp;
    }
};
}
