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

// Stage, never persist, the same qualified capture used for Complete
// Loadout. Keep the destination's identity and user metadata; the unified
// editor owns reference reuse, shared consent, and revision-checked commit.
// The caller has already admitted the exact selected build/equipment bodies.
template<class Saved,class Build,class Character>
Saved StageLoadoutCapture(const Saved& previous,const Saved& captured,const Build& observed,
                         const Character& equipment,int tab){
    Saved next=previous;
    for(size_t i=0;i<3;++i)next.specializations[i]=captured.specializations[i];
    next.terrestrial_skills=captured.terrestrial_skills;
    next.aquatic_skills=captured.aquatic_skills;
    next.pets=captured.pets;next.pets_recorded=captured.pets_recorded;
    next.pets_source_slots=captured.pets_source_slots;
    for(size_t i=0;i<4;++i)next.legend_codes[i]=captured.legend_codes[i];
    next.legends_recorded=captured.legends_recorded;next.legends_source_slots=captured.legends_source_slots;
    const bool sameStanceContext=previous.specializations[2].spec_id==captured.specializations[2].spec_id&&
        previous.CompanionValues(true)==captured.CompanionValues(true);
    if(!sameStanceContext||captured.inactive_rev_skills){
        next.inactive_rev_skills=captured.inactive_rev_skills;
        next.rev_inactive_context=captured.rev_inactive_context;
    }
    next.rev_active_palettes=captured.rev_active_palettes;
    next.rev_stance_source=captured.rev_stance_source;
    next.staged_stance_selection.reset();
    if(observed.weapons_known||!captured.weapons.empty())next.weapons=captured.weapons;
    next.gear=captured.gear;
    // Missing optional metadata does not clear a requirement for the same
    // identified item. A qualified zero is a real replacement.
    for(auto& [slot,row]:next.gear){
        const auto old=std::find_if(previous.gear.begin(),previous.gear.end(),[&](const auto& entry){
            return CanonicalComparisonSlot(entry.first)==CanonicalComparisonSlot(slot);
        });
        if(old==previous.gear.end()||!row.item_id||old->second.item_id!=row.item_id)continue;
        const auto source=ResolveExactEquipmentRow(equipment.equipment,slot,tab,true);
        if(!row.stat_id&&row.stat_name.empty()&&source.item&&!source.item->stat_explicitly_empty){
            row.stat_id=old->second.stat_id;row.stat_name=old->second.stat_name;
        }
        if(row.stat_id&&row.stat_id==old->second.stat_id&&row.stat_name.empty())row.stat_name=old->second.stat_name;
        if(row.weapon_type.empty())row.weapon_type=old->second.weapon_type;
        if(row.rune_id&&row.rune_id==old->second.rune_id&&row.rune.empty())row.rune=old->second.rune;
        if(row.sigil_id&&row.sigil_id==old->second.sigil_id&&row.sigil.empty())row.sigil=old->second.sigil;
        if(row.sigil2_id&&row.sigil2_id==old->second.sigil2_id&&row.sigil2.empty())row.sigil2=old->second.sigil2;
    }
    next.rune_id=captured.rune_id;next.rune_name=captured.rune_name;
    next.relic_id=captured.relic_id;next.relic_name=captured.relic_name;
    next.infusion_totals=captured.infusion_totals;
    next.infusion_summary_present=captured.infusion_summary_present;
    next.infusion_ar_total=captured.infusion_ar_total;
    next.infusion_stat_totals=captured.infusion_stat_totals;
    next.chat_link=captured.chat_link;next.ae2_code.clear();
    return next;
}
}
