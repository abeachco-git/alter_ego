#pragma once
// Source-independent exact socket coverage. A retained positive vector is
// useful evidence but cannot prove absence of any additional component.
namespace AlterEgo::SocketEvidence {
template<class Item> bool UpgradesComplete(const Item& item){
    return item.explicitly_empty||item.upgrades_observed;
}
template<class Item> bool InfusionsComplete(const Item& item,bool verifiedZeroCapacity=false){
    return item.explicitly_empty||item.infusions_observed||
        (verifiedZeroCapacity&&item.infusions.empty());
}
}
