#pragma once
#include "NativeProgressCore.h"
#include "LiveDemandCadence.h"
#include <array>
#include <map>

namespace AlterEgo::NativeProgress::LiveVault {
using Cadence=LiveDemand::Cadence<RefreshEngine::LiveReadScope::Vault>;
// The existing Vault owner defines the verified API period. A provider must
// independently corroborate its current reset period before returning rows;
// receipt time by itself is not proof of objective-period identity.
struct Fence {
    std::string account;
    uint64_t generation=0,seasonRevision=0;
    std::array<int64_t,3> success{},epochs{};
    std::array<bool,3> eligible{};
    bool operator==(const Fence& b)const{
        return account==b.account&&generation==b.generation&&seasonRevision==b.seasonRevision&&
            success==b.success&&epochs==b.epochs&&eligible==b.eligible;
    }
};
using Progress=std::map<std::pair<uint32_t,uint32_t>,std::pair<uint32_t,uint32_t>>;
// Only complete comparable positive counters. Reward, claim and meta state
// remain API-owned. Missing rows do not change the objective list.
inline Progress Qualified(const std::vector<GWL_VaultRow>& rows){
    if(rows.size()>GWL_MAX_OBJECTIVES)return {};
    Progress out;
    std::set<std::pair<uint32_t,uint32_t>> seen;
    for(const auto& r:rows){
        const auto key=std::make_pair(r.group,r.objective_id);
        if(!gwl_contract::row(r)||!seen.insert(key).second)return {};
        if(r.required.state!=GWL_VALUE_KNOWN||r.progress.state!=GWL_VALUE_KNOWN||
           !r.required.value||r.required.value>static_cast<uint32_t>((std::numeric_limits<int32_t>::max)())||
           r.progress.value>r.required.value||
           (r.claimed.state==GWL_VALUE_KNOWN&&r.claimed.value&&r.progress.value<r.required.value))continue;
        out.emplace(key,std::make_pair(r.required.value,r.progress.value));
    }
    return out;
}
inline bool Overlay(Period& period,uint32_t group,const Progress& progress){
    std::map<uint32_t,size_t> counts;
    for(const auto& objective:period.objectives)++counts[objective.id];
    bool changed=false;
    for(auto& objective:period.objectives){
        const auto it=progress.find({group,objective.id});
        if(it==progress.end()||counts[objective.id]!=1||objective.claimed||
           objective.progress_complete<=0||objective.progress_current<0||
           it->second.first!=static_cast<uint32_t>(objective.progress_complete)||
           it->second.second<=static_cast<uint32_t>(objective.progress_current))continue;
        objective.progress_current=static_cast<int32_t>(it->second.second);changed=true;
    }
    return changed;
}
}
