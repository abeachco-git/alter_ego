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
// The retrieved ArenaNet snapshot is a source of authored requirements,
// not a receipt asserting current physical socket coverage. The qualified
// pre-Live capture used the reported IDs (including an empty list) even
// when optional arrays were omitted. Do not reuse this API-only contract
// for a partial Live projection.
template<class Values> bool ValidRetrievedSocketIds(const Values& ids){
    return SocketEvidence::ValidInstalledIds(ids);
}
template<class Slot,class Item>
bool CaptureRetrievedInfusions(Slot& saved,const Item& source){
    if(!source.id||source.physical_supplement||!ValidRetrievedSocketIds(source.infusions))return false;
    saved.infusion_ids=source.infusions;
    saved.infusion_snapshot=true;
    return true;
}
template<class Character>
std::string RetrievedSocketCaptureFailure(const Character& source,int tab,const std::set<std::string>& kinds){
    const auto rows=EquipmentRows(source,tab);
    if(!rows)return "Equipment rows are ambiguous.";
    for(const auto* row:*rows){
        const auto& item=*row;
        const bool aquatic=IsAquaticComparisonSlot(item.slot);
        const bool upgrades=aquatic?kinds.count("aquatic")&&(RuneCaptureSlot(item.slot)||WeaponCaptureSlot(item.slot)):
            (kinds.count("runes")&&RuneCaptureSlot(item.slot))||
            (kinds.count("sigils")&&WeaponCaptureSlot(item.slot));
        const bool infusions=(aquatic?kinds.count("aquatic"):kinds.count("infusions"))&&InfusionCaptureSlot(item.slot);
        if(upgrades&&!ValidRetrievedSocketIds(item.upgrades))
            return CanonicalComparisonSlot(item.slot)+" has invalid retrieved upgrade IDs.";
        if(infusions&&!ValidRetrievedSocketIds(item.infusions))
            return CanonicalComparisonSlot(item.slot)+" has invalid retrieved infusion IDs.";
    }
    return {};
}
// Scope the completeness guard to the selected owning component(s).
// An unreported aquatic weapon cannot invalidate an independent land
// rune capture. A known empty slot, unlike an omitted row, is sufficient.
inline const std::set<std::string>& AllEquipmentKinds(){
    static const std::set<std::string> kinds={"weapons","armor","trinkets","runes","sigils","infusions","relic","aquatic"};
    return kinds;
}
inline bool EquipmentCapturePosition(const std::string& raw,const std::set<std::string>& kinds){
    const auto slot=CanonicalComparisonSlot(raw);
    if(IsAquaticComparisonSlot(slot))return kinds.count("aquatic")!=0;
    if(slot=="Relic")return kinds.count("relic")!=0;
    if(kinds.count("infusions")&&InfusionCaptureSlot(slot))return true;
    if(RuneCaptureSlot(slot))return kinds.count("armor")||kinds.count("runes");
    if(WeaponCaptureSlot(slot))return kinds.count("weapons")||kinds.count("sigils");
    return kinds.count("trinkets")!=0;
}
template<class Character,class Positions>
std::string LiveEquipmentPositionFailure(const Character& source,int tab,const std::set<std::string>& kinds,const Positions& positions){
    if(tab<=0||source.active_equipment_tab!=tab)return "Equipment tab does not match the capture.";
    for(const auto& slot:positions){
        if(!EquipmentCapturePosition(slot,kinds))continue;
        const auto row=ResolveExactEquipmentRow(source.equipment,slot,tab,true);
        if(row.ambiguous)return std::string(slot)+" equipment is ambiguous.";
        if(!row.item||(!row.item->id&&!row.item->explicitly_empty))
            return std::string(slot)+" equipment position is not recorded.";
    }
    return {};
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
