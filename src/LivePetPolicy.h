#pragma once
#include "LiveDemandCadence.h"
#include <set>
#include <utility>
#include <vector>

namespace AlterEgo::PetOwnership::LiveEvidence {
using Cadence=LiveDemand::Cadence<RefreshEngine::LiveReadScope::PetCollection>;
// The durable owner only accumulates verified positive observations. An
// equipped row is not itself an unlock roster, and a negative/unknown flag
// never authorizes clearing previously observed ownership or manual choices.
inline std::set<uint32_t> Qualified(const std::vector<GWL_PetRow>& rows,
    const std::set<uint32_t>& publicIds,bool extended=false){
    if(rows.size()>GWL_MAX_PETS||
       (extended&&!gwl_contract::extended_pets(rows.data(),static_cast<uint32_t>(rows.size()))))return {};
    std::set<std::pair<uint32_t,uint32_t>> positions;
    std::set<uint32_t> rosterIds,positive,negative;
    for(const auto& row:rows){
        if(!gwl_contract::row(row)||row.position>=GWL_MAX_PETS||
           (!extended&&!positions.emplace(row.kind,row.position).second))return {};
        if(row.pet_id.state!=GWL_VALUE_KNOWN||!publicIds.count(row.pet_id.value))continue;
        if(row.kind==GWL_PET_ROSTER&&!rosterIds.insert(row.pet_id.value).second)return {};
        if(row.unlocked.state!=GWL_VALUE_KNOWN)continue;
        if(!row.unlocked.value)negative.insert(row.pet_id.value);
        else if(row.kind==GWL_PET_ROSTER)positive.insert(row.pet_id.value);
    }
    for(auto id:negative)positive.erase(id);
    return positive;
}
}
