#pragma once
#include "BuildCompareCore.h"
#include "InfusionTotalsCore.h"

namespace AlterEgo::CaptureSource {
// Saved components are intentionally exact authored requirements. This
// source admission guard prevents an incomplete observed collection from
// becoming one without adding a new durable saved-component format.
inline const std::set<std::string>& ExactSocketKinds(){
    static const std::set<std::string> kinds={"runes","sigils","infusions","aquatic"};
    return kinds;
}
inline bool InfusionCaptureSlot(const std::string& slot){
    using C=InfusionConfiguration;
    return InfusionSlotInConfiguration(slot,C::LandA)||InfusionSlotInConfiguration(slot,C::LandB)||
        InfusionSlotInConfiguration(slot,C::WaterA)||InfusionSlotInConfiguration(slot,C::WaterB);
}
// Exact capture and its regression use this same conversion. Do not
// promote partial positives into the manually authored requirement model.
template<class Slot,class Item,class Capacity>
bool CaptureExactInfusions(Slot& saved,const Item& source,Capacity capacity){
    if(!SocketEvidence::InfusionsComplete(source,capacity))return false;
    CaptureObservedInfusions(saved,source);
    saved.infusion_snapshot=true;
    return true;
}
struct NoUpgradeCapacity {
    template<class Item> std::optional<std::size_t> operator()(const Item&)const{return std::nullopt;}
};
template<class Character,class InfusionCapacity,class UpgradeCapacity=NoUpgradeCapacity>
std::string SocketCaptureFailure(const Character& source,int tab,const std::set<std::string>& kinds,
                                 InfusionCapacity infusionCapacity,UpgradeCapacity upgradeCapacity={}){
    const auto rows=EquipmentRows(source,tab);
    if(!rows)return "Equipment rows are ambiguous.";
    for(const auto* row:*rows){
        const auto& item=*row;
        const bool aquatic=IsAquaticComparisonSlot(item.slot);
        const bool upgrades=aquatic?kinds.count("aquatic")&&(RuneCaptureSlot(item.slot)||WeaponCaptureSlot(item.slot)):
            (kinds.count("runes")&&RuneCaptureSlot(item.slot))||
            (kinds.count("sigils")&&WeaponCaptureSlot(item.slot));
        const bool infusions=(aquatic?kinds.count("aquatic"):kinds.count("infusions"))&&InfusionCaptureSlot(item.slot);
        if(upgrades&&!SocketEvidence::UpgradesComplete(item,upgradeCapacity(item)))
            return CanonicalComparisonSlot(item.slot)+" upgrades are not fully observed.";
        if(infusions&&!SocketEvidence::InfusionsComplete(item,infusionCapacity(item)))
            return CanonicalComparisonSlot(item.slot)+" infusions are not fully observed.";
    }
    return {};
}
}
