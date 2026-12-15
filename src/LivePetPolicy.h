#pragma once
#include "LiveDemandCadence.h"
#include <set>
#include <map>
#include <utility>
#include <vector>

namespace AlterEgo::PetOwnership::LiveEvidence {
using Cadence=LiveDemand::Cadence<RefreshEngine::LiveReadScope::PetCollection>;
// The durable owner only accumulates verified positive observations. An
// equipped row is not itself an unlock roster, and a negative/unknown flag
// never authorizes clearing previously observed ownership or manual choices.
using Observations=std::map<uint32_t,bool>;
inline Observations QualifiedRoster(const std::vector<GWL_PetRow>& rows,
    bool extended=false){
    if(rows.size()>GWL_MAX_PETS||
       (extended&&!gwl_contract::extended_pets(rows.data(),static_cast<uint32_t>(rows.size()))))return {};
    std::set<std::pair<uint32_t,uint32_t>> positions;
    std::set<uint32_t> rosterIds,positive,negative;
    for(const auto& row:rows){
        if(!gwl_contract::row(row)||row.position>=GWL_MAX_PETS||
           (!extended&&!positions.emplace(row.kind,row.position).second))return {};
        if(row.pet_id.state!=GWL_VALUE_KNOWN||!row.pet_id.value)continue;
        if(row.kind==GWL_PET_ROSTER&&!rosterIds.insert(row.pet_id.value).second)return {};
        if(row.unlocked.state!=GWL_VALUE_KNOWN)continue;
        if(!row.unlocked.value)negative.insert(row.pet_id.value);
        else if(row.kind==GWL_PET_ROSTER)positive.insert(row.pet_id.value);
    }
    Observations out;
    for(auto id:positive)if(!negative.count(id))out.emplace(id,true);
    // Only an actual roster row can establish a negative. Legacy equipped
    // contradictions still exclude an ambiguous positive, not invent false.
    for(const auto& row:rows)if(row.kind==GWL_PET_ROSTER&&row.pet_id.state==GWL_VALUE_KNOWN&&
        row.pet_id.value&&row.unlocked.state==GWL_VALUE_KNOWN&&!row.unlocked.value)
        out.emplace(row.pet_id.value,false);
    return out;
}
inline std::set<uint32_t> PositiveOwnership(const Observations& rows){
    std::set<uint32_t> out;for(const auto& [id,owned]:rows)if(owned)out.insert(id);return out;
}
inline std::set<uint32_t> Qualified(const std::vector<GWL_PetRow>& rows,bool extended=false){
    return PositiveOwnership(QualifiedRoster(rows,extended));
}
}
