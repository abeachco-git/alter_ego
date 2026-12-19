#pragma once
#include "WikiVaultFactStore.h"
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
namespace AlterEgo::VaultObjectiveFacts {
struct Fact { int period; std::string_view track,title; int acclaim; std::string_view expansion; int64_t observed; };
inline constexpr Fact Facts[] = {
#include "WikiVaultObjectiveFacts.inc"
};
#include "WikiVaultFactMetadata.inc"
inline const Snapshot& Embedded(){
    static const Snapshot result=[]{
        Snapshot rows;
        for(const auto& f:Facts)rows.push_back({f.period,std::string(f.track),std::string(f.title),
            f.acclaim,std::string(f.expansion),0,f.observed,0,true});
        return rows;
    }();
    return result;
}
inline std::mutex& StateMutex(){static std::mutex m;return m;}
inline std::shared_ptr<const Snapshot>& State(){
    static auto value=std::make_shared<const Snapshot>(Embedded());return value;
}
inline std::shared_ptr<const Snapshot> Get(){
    std::lock_guard<std::mutex> lock(StateMutex());return State();
}
inline void Publish(Snapshot rows){
    auto next=std::make_shared<const Snapshot>(std::move(rows));
    std::lock_guard<std::mutex> lock(StateMutex());State()=std::move(next);
}
// Reward is an optional discriminator, never a substitute for objective identity.
// With no reward observation, every applicable reward variant must agree.
// An exact source ID still outranks an unkeyed fact for the same reward;
// an unkeyed variant at another reward cannot be ruled out by that ID.
inline std::string Description(const Snapshot& rows,int period,std::string_view track,
        std::string_view title,std::optional<int> acclaim,uint32_t objectiveId=0){
    if(!acclaim){
        std::set<int> rewards;
        for(const auto& fact:rows)
            if(fact.period==period&&fact.track==track&&fact.title==title&&
               (!fact.sourceId||(objectiveId&&fact.sourceId==objectiveId)))
                rewards.insert(fact.acclaim);
        std::string agreed;
        for(const auto reward:rewards){
            const auto candidate=Description(rows,period,track,title,reward,objectiveId);
            if(candidate.empty()||(!agreed.empty()&&agreed!=candidate))return {};
            agreed=candidate;
        }
        return agreed;
    }
    const Observation* exact=nullptr;const Observation* unknown=nullptr;
    bool conflict=false;
    for(const auto& fact:rows){
        if(fact.period!=period||fact.track!=track||fact.title!=title||fact.acclaim!=*acclaim)continue;
        if(fact.sourceId==0){
            if(unknown&&unknown->expansion!=fact.expansion)conflict=true;
            unknown=&fact;
        }else if(objectiveId&&fact.sourceId==objectiveId){
            if(exact&&exact->expansion!=fact.expansion)return {};
            exact=&fact;
        }
    }
    const auto* selected=exact?exact:(conflict?nullptr:unknown);
    return selected?"Requires the "+selected->expansion+" expansion.":std::string{};
}
inline std::string Description(int period,std::string_view track,std::string_view title,std::optional<int> acclaim,uint32_t objectiveId=0){
    const auto snapshot=Get();return Description(*snapshot,period,track,title,acclaim,objectiveId);
}
}
