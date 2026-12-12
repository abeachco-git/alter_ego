#pragma once
#include "LiveDemandCadence.h"
#include <map>
#include <set>
#include <limits>
#include <vector>

namespace AlterEgo::NativeInventory::LiveMaterials {
using Quantities=std::map<uint32_t,int64_t>;
// A material quantity is keyed by public item identity, not an array index.
// Missing/unknown values never become zero. Explicit zero is evidence.
inline Quantities Qualified(const std::vector<GWL_MaterialRow>& rows,const std::set<uint32_t>& publicIds){
    if(rows.size()>GWL_MAX_ITEMS)return {};
    std::set<uint32_t> seen;
    Quantities result;
    for(const auto& row:rows){
        if(!gwl_contract::row(row)||!seen.insert(row.item_id).second)return {};
        if(row.quantity.state!=GWL_VALUE_KNOWN||!publicIds.count(row.item_id)||
           row.quantity.value>static_cast<uint64_t>((std::numeric_limits<int64_t>::max)()))continue;
        result.emplace(row.item_id,static_cast<int64_t>(row.quantity.value));
    }
    return result;
}
}
