#pragma once
#include "CharacterBuildTypes.h"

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
inline void Decode(const Json& row,EquipmentItem& item){
    item.upgrades=row.contains("upgrades")?row.at("upgrades").get<std::vector<uint32_t>>():std::vector<uint32_t>{};
    item.infusions=row.contains("infusions")?row.at("infusions").get<std::vector<uint32_t>>():std::vector<uint32_t>{};
    item.upgrades_observed=row.value("upgrades_observed",false);
    item.infusions_observed=row.value("infusions_observed",false);
}
}
