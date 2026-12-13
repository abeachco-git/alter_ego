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
    if(item.upgrades_observed)row["upgrades_observed"]=true;
    if(item.infusions_observed)row["infusions_observed"]=true;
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
