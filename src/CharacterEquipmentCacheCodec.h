#pragma once
#include "CharacterBuildTypes.h"
#include "CharacterCacheNumbers.h"

namespace AlterEgo::Cache::EquipmentSocketCodec {
using Json=nlohmann::json;
// Keep the positive values and their independently observed completeness
// separate. In particular, historical arrays are not proof of completeness.
inline void Encode(Json& row,const EquipmentItem& item){
    if(!item.upgrades.empty())row["upgrades"]=item.upgrades;
    if(!item.infusions.empty())row["infusions"]=item.infusions;
    // New writes retain the explicit observation decision. Missing flags
    // are reserved for older cache rows, which may be corroborated from
    // independent source evidence on read.
    row["upgrades_observed"]=item.upgrades_observed;
    row["infusions_observed"]=item.infusions_observed;
}
inline std::vector<uint32_t> Values(const Json& row,const char* field){
    return row.contains(field)?CharacterCacheNumbers::Ids(row.at(field)):std::vector<uint32_t>{};
}
inline void Decode(const Json& row,EquipmentItem& item){
    item.upgrades=Values(row,"upgrades");
    item.infusions=Values(row,"infusions");
    item.upgrades_observed=row.value("upgrades_observed",false);
    item.infusions_observed=row.value("infusions_observed",false);
}
}
