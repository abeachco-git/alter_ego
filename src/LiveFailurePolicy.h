#pragma once
#include "../include/gw2live.h"
#include <array>
#include <chrono>
#include <cstdint>

namespace AlterEgo::Live {
// Serialized by the existing runtime owner. No threads, I/O or retries.
// A single capability's failure cannot modify another capability's state.
class FailurePolicy {
public:
    using Clock=std::chrono::steady_clock;
    struct Entry {
        unsigned consecutive=0;
        Clock::time_point retry{};
        bool suspended=false,inFlight=false;
    };
private:
    std::array<Entry,14> entries_{};
    bool sharedSuspended_=false;
    Entry* Find(uint64_t bit){
        for(unsigned i=1;i<entries_.size();++i)if(bit!=GWL_CAP_EQUIPMENT_DYES&&bit==(uint64_t{1}<<i))return &entries_[i];
        return nullptr;
    }
    const Entry* Find(uint64_t bit)const{
        for(unsigned i=1;i<entries_.size();++i)if(bit!=GWL_CAP_EQUIPMENT_DYES&&bit==(uint64_t{1}<<i))return &entries_[i];
        return nullptr;
    }
public:
    GWL_Status Admission(uint64_t bit,Clock::time_point now)const{
        const auto* e=Find(bit);
        if(!e)return GWL_INVALID_ARGUMENT;
        if(sharedSuspended_)return GWL_INCOMPATIBLE_SHARED_LAYOUT;
        if(e->suspended)return GWL_INCOMPATIBLE_LAYOUT;
        if(e->inFlight||now<e->retry)return GWL_BUSY;
        return GWL_OK;
    }
    uint64_t Available(uint64_t advertised,Clock::time_point now)const{
        auto result=advertised;
        for(unsigned i=1;i<entries_.size();++i){
            const auto bit=uint64_t{1}<<i;
            if(bit!=GWL_CAP_EQUIPMENT_DYES&&Admission(bit,now)!=GWL_OK)result&=~bit;
        }
        return result;
    }
    bool SharedSuspended()const{return sharedSuspended_;}
    uint64_t Suspended()const{
        if(sharedSuspended_)return (GWL_CAP_KNOWN_V1_1|GWL_CAP_CHARACTER_LOCATION)&~GWL_CAP_BENIGN_ECHO;
        uint64_t bits=0;
        for(unsigned i=1;i<entries_.size();++i)if(entries_[i].suspended)bits|=uint64_t{1}<<i;
        return bits;
    }
    uint64_t Cooling(Clock::time_point now)const{
        if(sharedSuspended_)return 0;
        uint64_t bits=0;
        for(unsigned i=1;i<entries_.size();++i)if(!entries_[i].suspended&&now<entries_[i].retry)bits|=uint64_t{1}<<i;
        return bits;
    }
    // Retire in-flight claims at a host management revision boundary without
    // discarding actual capability failures unless a new provider initializes.
    void RetireClaims(){for(auto& entry:entries_)entry.inFlight=false;}
    GWL_Status Claim(uint64_t bit,Clock::time_point now){
        const auto status=Admission(bit,now);
        if(status==GWL_OK)Find(bit)->inFlight=true;
        return status;
    }
    void Finish(uint64_t bit,GWL_Status status,Clock::time_point now){
        auto* e=Find(bit);if(!e||!e->inFlight)return;
        e->inFlight=false;
        if(sharedSuspended_)return;
        if(status==GWL_INCOMPATIBLE_SHARED_LAYOUT){sharedSuspended_=true;return;}
        if(status==GWL_OK||status==GWL_PARTIAL){e->consecutive=0;e->retry={};return;}
        if(status==GWL_INCOMPATIBLE_LAYOUT){e->suspended=true;e->retry={};return;}
        // Normal context transitions, contention, cancellation, host
        // argument/capacity errors and ambiguous action outcomes are not
        // evidence of an incompatible provider.
        if(status!=GWL_UNAVAILABLE)return;
        if(e->consecutive<6)++e->consecutive;
        if(e->consecutive>=3){
            constexpr int delay[]={30,60,120,300};
            e->retry=now+std::chrono::seconds(delay[e->consecutive-3]);
        }
    }
};
}
