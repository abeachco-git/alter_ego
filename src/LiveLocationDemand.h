#pragma once
#include "LiveGameplayContext.h"
#include <vector>

namespace AlterEgo::Live {
// A hover interval owns at most one display receipt. Context changes,
// target replacement, expiration and frame retirement cannot revive it.
class LocationDemand {
    using Clock=std::chrono::steady_clock;
    std::optional<CharacterIdentity::Address> target_;
    GWL_Context context_{};
    uint64_t revision_=0,generation_=0;
    Clock::time_point seen_{},received_{};
    std::optional<GWL_LocationRow> row_;
    bool Matches(const GameplayContext::Sample& sample,uint64_t revision,Clock::time_point now)const{
        return target_&&revision_==revision&&now>=seen_&&now-seen_<std::chrono::seconds(2)&&
            target_->account==sample.address.account&&target_->credentialGeneration==sample.address.credentialGeneration&&
            gwl_contract::same_context(context_,sample.wire);
    }
public:
    struct Issued {CharacterIdentity::Address target;uint64_t generation;};
    void Cancel(){target_.reset();row_.reset();}
    void Renew(const CharacterIdentity::Address& target,const GameplayContext::Sample& sample,uint64_t revision,Clock::time_point now){
        if(target.account!=sample.address.account||target.credentialGeneration!=sample.address.credentialGeneration){Cancel();return;}
        if(!Matches(sample,revision,now)||!CharacterIdentity::SameAddress(*target_,target)){
            Cancel();
            if(generation_==(std::numeric_limits<uint64_t>::max)())return;
            ++generation_;target_=target;context_=sample.wire;revision_=revision;
        }
        seen_=now;
    }
    std::optional<Issued> Issue(const GameplayContext::Sample& sample,uint64_t revision,Clock::time_point now)const{
        if(!Matches(sample,revision,now))return {};
        return Issued{*target_,generation_};
    }
    bool Admits(const Issued& issued,const GameplayContext::Sample& sample,uint64_t revision,Clock::time_point now)const{
        return Matches(sample,revision,now)&&generation_==issued.generation&&CharacterIdentity::SameAddress(*target_,issued.target);
    }
    void Publish(const Issued& issued,const std::vector<GWL_LocationRow>& rows,Clock::time_point now){
        if(!target_||generation_!=issued.generation||!CharacterIdentity::SameAddress(*target_,issued.target))return;
        row_.reset();received_=now;
        for(const auto& row:rows)if(issued.target.name==row.character&&gwl_contract::row(row)){row_=row;break;}
    }
    uint32_t Map(Clock::time_point now)const{
        return row_&&now>=received_&&now-received_<std::chrono::seconds(10)&&row_->state==GWL_LOCATION_KNOWN?row_->map_id:0;
    }
};
}
