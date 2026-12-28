#pragma once
#include "../include/gw2live.h"
#include <array>
#include <chrono>
#include <cstdint>
#include <optional>

namespace AlterEgo::Live {
// Serialized by the existing runtime owner. No threads, I/O or retries.
// A single capability's failure cannot modify another capability's state.
class FailurePolicy {
public:
    using Clock=std::chrono::steady_clock;
    enum class HostAdmission {NotTracked,Pending,NoFacts,Withheld,Admitted};
    struct Entry {
        unsigned consecutive=0;
        Clock::time_point retry{};
        bool suspended=false,inFlight=false;
        bool sampled=false,malformed=false;
        GWL_Status lastStatus=GWL_OK;
        Clock::time_point lastSuccess{},lastFailure{},lastAttempt{};
        GWL_Status lastAttemptOutcome=GWL_OK;
        bool attempted=false;
        uint64_t admissionRequest=0;
        HostAdmission hostAdmission=HostAdmission::NotTracked;
    };
private:
    std::array<Entry,27> entries_{};
    bool sharedSuspended_=false;
    // Extensions share the owning operation's admission/cooldown; they
    // never create a competing acquisition, retry or freshness domain.
    static constexpr uint64_t OperationBits(uint64_t bit){
        switch(bit){
        case GWL_CAP_BUILD:return bit|GWL_CAP_EXTENDED_BUILD;
        case GWL_CAP_EQUIPMENT:return bit|GWL_CAP_EQUIPMENT_DYES|GWL_CAP_EQUIPMENT_BINDING|GWL_CAP_EQUIPMENT_SOCKETS|GWL_CAP_EQUIPMENT_INSTANCES;
        case GWL_CAP_RANGER_PETS:return bit|GWL_CAP_RANGER_OWNERSHIP;
        case GWL_CAP_INVENTORY:return bit|GWL_CAP_INVENTORY_BINDING;
        case GWL_CAP_SHARED_INVENTORY:return bit|GWL_CAP_SHARED_BINDING;
        case GWL_CAP_BANK:return bit|GWL_CAP_BANK_BINDING;
        case GWL_CAP_VAULT:return bit|GWL_CAP_INDEPENDENT_VAULT;
        default:return bit;
        }
    }
    static constexpr uint64_t BaseOperation(uint64_t bit){
        for(unsigned i=1;i<27;++i){
            const auto base=uint64_t{1}<<i;
            if((i<14||base==GWL_CAP_ACHIEVEMENTS||base==GWL_CAP_LEGENDARY_ARMORY)&&base!=GWL_CAP_EQUIPMENT_DYES&&(OperationBits(base)&bit)==bit&&bit)return base;
        }
        return 0;
    }
    Entry* Find(uint64_t bit){
        bit=BaseOperation(bit);
        for(unsigned i=1;i<entries_.size();++i)if(bit==(uint64_t{1}<<i))return &entries_[i];
        return nullptr;
    }
    const Entry* Find(uint64_t bit)const{
        bit=BaseOperation(bit);
        for(unsigned i=1;i<entries_.size();++i)if(bit==(uint64_t{1}<<i))return &entries_[i];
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
            if((i<14||bit==GWL_CAP_ACHIEVEMENTS||bit==GWL_CAP_LEGENDARY_ARMORY)&&bit!=GWL_CAP_EQUIPMENT_DYES&&Admission(bit,now)!=GWL_OK)result&=~OperationBits(bit);
        }
        return result;
    }
    bool SharedSuspended()const{return sharedSuspended_;}
    const std::array<Entry,27>& Entries()const{return entries_;}
    uint64_t Degraded()const{
        uint64_t bits=0;
        for(unsigned i=1;i<entries_.size();++i){
            const auto& e=entries_[i];
            if(e.suspended||e.consecutive>=3||(e.sampled&&e.lastStatus==GWL_INCOMPATIBLE_SHARED_LAYOUT))bits|=uint64_t{1}<<i;
        }
        return bits;
    }
    uint64_t Accepted()const{
        uint64_t bits=0;
        if(sharedSuspended_)return bits;
        for(unsigned i=1;i<entries_.size();++i){
            const auto& e=entries_[i];
            if(e.sampled&&(e.lastStatus==GWL_OK||e.lastStatus==GWL_PARTIAL))bits|=uint64_t{1}<<i;
        }
        return bits;
    }
    static constexpr uint64_t WithExtensions(uint64_t mask){
        uint64_t result=mask;
        for(unsigned i=1;i<27;++i)if((i<14||i==25||i==26)&&(mask&(uint64_t{1}<<i)))result|=OperationBits(uint64_t{1}<<i);
        return result;
    }
    uint64_t Suspended()const{
        if(sharedSuspended_)return (GWL_CAP_KNOWN_V1_1|GWL_CAP_CHARACTER_LOCATION|GWL_CAP_EQUIPMENT_DYES|GWL_CAP_EXTENDED_FIELDS|GWL_CAP_INDEPENDENT_VAULT|GWL_CAP_EQUIPMENT_INSTANCES|GWL_CAP_ACHIEVEMENTS|GWL_CAP_LEGENDARY_ARMORY)&~GWL_CAP_BENIGN_ECHO;
        uint64_t bits=0;
        for(unsigned i=1;i<entries_.size();++i)if(entries_[i].suspended)bits|=uint64_t{1}<<i;
        return bits;
    }
    // Cooldown governs attempts only; existing independently qualified receipts
    // remain eligible until their ordinary context/age checks fail.
    uint64_t EvidenceMask(uint64_t advertised)const{return advertised&~WithExtensions(Suspended());}
    uint64_t Cooling(Clock::time_point now)const{
        if(sharedSuspended_)return 0;
        uint64_t bits=0;
        for(unsigned i=1;i<entries_.size();++i)if(!entries_[i].suspended&&now<entries_[i].retry)bits|=uint64_t{1}<<i;
        return bits;
    }
    // A newly verified gameplay session must not inherit ordinary unavailable
    // read backoff. Preserve structural/malformed failures, action failures,
    // historical diagnostics and in-flight ownership until the old call drains.
    void RecoverGameplay(){
        if(sharedSuspended_)return;
        for(unsigned i=1;i<entries_.size();++i){
            auto& e=entries_[i];
            if((uint64_t{1}<<i)==GWL_CAP_FAST_LOAD||e.suspended||e.malformed||e.lastStatus!=GWL_UNAVAILABLE)continue;
            e.consecutive=0;e.retry={};
        }
    }
    // Retire in-flight claims at a host management revision boundary without
    // discarding actual capability failures unless a new provider initializes.
    void RetireClaims(){for(auto& entry:entries_){if(entry.inFlight)entry.lastAttemptOutcome=GWL_CONTEXT_CHANGED;entry.inFlight=false;entry.admissionRequest=0;entry.hostAdmission=HostAdmission::NotTracked;}}
    // Pure diagnostic tracking. Never changes provider cooldown, receipt
    // validity or any source decision. Stale completion cannot label a later read.
    void AwaitAdmission(uint64_t bit,uint64_t request){
        auto* e=Find(bit);
        if(e&&request&&(e->lastStatus==GWL_OK||e->lastStatus==GWL_PARTIAL)){
            e->admissionRequest=request;e->hostAdmission=HostAdmission::Pending;
        }
    }
    void ReportAdmission(uint64_t bit,uint64_t request,HostAdmission outcome){
        auto* e=Find(bit);
        if(e&&request&&e->admissionRequest==request&&e->hostAdmission==HostAdmission::Pending)
            e->hostAdmission=outcome;
    }
    GWL_Status Claim(uint64_t bit,Clock::time_point now){
        const auto status=Admission(bit,now);
        if(status==GWL_OK){auto* e=Find(bit);e->inFlight=true;e->attempted=true;e->lastAttempt=now;}
        return status;
    }
    void Finish(uint64_t bit,GWL_Status status,Clock::time_point now,bool malformed=false,std::optional<GWL_Status> diagnosticOutcome={}){
        auto* e=Find(bit);if(!e||!e->inFlight)return;
        e->inFlight=false;e->lastAttemptOutcome=diagnosticOutcome.value_or(status);
        if(sharedSuspended_)return;
        // Record only the same admitted outcomes that drive the failure policy.
        if(status==GWL_OK||status==GWL_PARTIAL||status==GWL_UNAVAILABLE||
           status==GWL_INCOMPATIBLE_LAYOUT||status==GWL_INCOMPATIBLE_SHARED_LAYOUT){
            e->sampled=true;e->lastStatus=status;e->malformed=malformed;
            e->admissionRequest=0;e->hostAdmission=HostAdmission::NotTracked;
            if(status==GWL_OK||status==GWL_PARTIAL)e->lastSuccess=now;
            else e->lastFailure=now;
        }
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
