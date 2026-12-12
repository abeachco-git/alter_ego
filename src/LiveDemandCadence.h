#pragma once
#include "RefreshPolicy.h"
#include "../include/gw2live_validation.hpp"

namespace AlterEgo::LiveDemand {
// No domain values or threads. Owner serializes each independent cadence.
template<RefreshEngine::LiveReadScope Scope> class Cadence {
    using Clock=std::chrono::steady_clock;
    GWL_Context attemptContext_{},receiptContext_{};
    Clock::time_point started_{},receivedStart_{};
    int64_t receivedStamp_=0;
    bool attempted_=false,received_=false;
public:
    bool Due(const GWL_Context& context,bool manual,Clock::time_point now)const{
        if(!gwl_contract::context(context))return false;
        const bool same=attempted_&&gwl_contract::same_context(attemptContext_,context);
        return RefreshEngine::LiveReadDue(Scope,
            {true,true,manual,false,false,true},same?std::optional<Clock::time_point>(started_):std::nullopt,now);
    }
    bool Claim(const GWL_Context& context,bool manual,Clock::time_point now){
        if(!Due(context,manual,now))return false;
        attemptContext_=context;started_=now;attempted_=true;return true;
    }
    void Accepted(const GWL_Context& context,int64_t stamp){
        if(!attempted_||!gwl_contract::same_context(attemptContext_,context)||stamp<=0)return;
        receiptContext_=context;receivedStart_=started_;receivedStamp_=stamp;received_=true;
    }
    bool Current(const GWL_Context& context,int64_t stamp,Clock::time_point now)const{
        return received_&&stamp>0&&stamp==receivedStamp_&&
            gwl_contract::same_context(receiptContext_,context)&&now>=receivedStart_&&
            now-receivedStart_<std::chrono::seconds(RefreshEngine::LiveReadSeconds(Scope));
    }
};
}
