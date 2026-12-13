#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
#include "EquipmentChoiceCore.h"

namespace AlterEgo { namespace GearEdit {
enum class CopyField { All, Stats, Upgrade, Infusions, Relic, WeaponType, ExactItem };
// A child gear editor works on a private draft. Applying it updates only
// equipment fields, preserving concurrent metadata/build edits on the parent.
template<class Build> void ApplyEquipmentDraft(Build& parent,const Build& draft) {
    parent.gear=draft.gear;
    parent.infusion_totals=draft.infusion_totals;
    parent.infusion_summary_present=draft.infusion_summary_present;
    parent.infusion_ar_total=draft.infusion_ar_total;
    parent.infusion_stat_totals=draft.infusion_stat_totals;
    parent.rune_name=draft.rune_name;parent.rune_id=draft.rune_id;
    parent.relic_name=draft.relic_name;parent.relic_id=draft.relic_id;
}
// Empty placeholders do not count as configured aquatic gear.
template<class Slot> bool HasRecordedGear(const Slot& s) {
    return s.item_id||s.stat_id||s.rune_id||s.sigil_id||s.sigil2_id||
        !s.stat_name.empty()||!s.rune.empty()||!s.sigil.empty()||!s.sigil2.empty()||
        !s.weapon_type.empty()||!s.infusion.empty()||
        std::any_of(s.infusion_ids.begin(),s.infusion_ids.end(),[](auto id){return id!=0;})||
        std::any_of(s.infusion_attributes.begin(),s.infusion_attributes.end(),[](const auto& a){return !a.empty();});
}
// Functional comparison ignores unconfigured placeholders, but an explicit
// empty infusion snapshot is still a recorded requirement.
template<class Slot> bool HasComparisonGearRequirement(const Slot& s){
    return HasRecordedGear(s)||s.infusion_snapshot;
}
// Only an initially absent, still entirely empty inspection slot is provisional.
// Explicit observations (even zero-filled vectors) and existing empty rows
// are real recorded state and must survive child draft cancellation/apply.
template<class Gear> void RemoveProvisionalGearSlot(Gear& gear,const std::string& slot,bool inserted){
    if(!inserted)return;
    const auto it=gear.find(slot);
    if(it!=gear.end()&&!HasRecordedGear(it->second)&&!it->second.infusion_snapshot&&
        it->second.infusion_ids.empty()&&it->second.infusion_attributes.empty())gear.erase(it);
}
template<class Gear> bool HasRecordedAquaticGear(const Gear& gear) {
    for(const auto& [slot,value]:gear)
        if(EquipmentChoice::IsAquaticGearSlot(slot)&&HasRecordedGear(value))return true;
    return false;
}
template<class Gear> std::vector<std::string> BulkSlots(const Gear& gear) {
    std::vector<std::string> slots={"Helm","Shoulders","Coat","Gloves","Leggings","Boots",
        "WeaponA1","WeaponA2","WeaponB1","WeaponB2","Backpack","Accessory1",
        "Accessory2","Amulet","Ring1","Ring2"};
    for(const auto& [slot,value]:gear)
        if(EquipmentChoice::IsAquaticGearSlot(slot)&&HasRecordedGear(value))slots.push_back(slot);
    return slots;
}
template<class Slot> void ApplyWeaponChange(Slot& value,const std::string& next,
    const EquipmentChoice::WeaponChange& plan) {
    if(!plan.changed)return;
    value.weapon_type=next;value.item_id=0;
    if(plan.trimToOne){
        value.sigil2_id=0;value.sigil2.clear();
        if(value.infusion_ids.size()>1)value.infusion_ids.resize(1);
        if(value.infusion_attributes.size()>1)value.infusion_attributes.resize(1);
    }
}
inline int InfusionCapacity(const std::string& slot, bool twoHanded, bool blocked = false) {
    if (blocked || slot == "Amulet" || slot == "Relic") return 0;
    if (slot == "Ring1" || slot == "Ring2") return 3;
    if (slot == "Backpack") return 2;
    if (slot=="WeaponA2"||slot=="WeaponB2")return 1;
    if (EquipmentChoice::IsAquaticWeaponSlot(slot))return 2;
    if (slot.rfind("Weapon",0) == 0) return twoHanded ? 2 : 1;
    return 1;
}
struct SocketCapacity { int limit=0; bool verified=false; };
// Exact socket metadata can reduce, never expand, the physical upper bound.
// No metadata means a bound only, not a license to repeat a copy pattern.
inline SocketCapacity ResolveSocketCapacity(int physical,std::optional<size_t> sockets) {
    if(physical<=0)return {};
    if(!sockets)return {physical,false};
    return {static_cast<int>(std::min(static_cast<size_t>(physical),*sockets)),true};
}
inline int SigilCapacity(const std::string& slot,bool twoHanded,bool blocked=false) {
    if(blocked)return 0;
    if(EquipmentChoice::IsAquaticWeaponSlot(slot))return 2;
    if(slot=="WeaponA2"||slot=="WeaponB2")return 1;
    if(slot=="WeaponA1"||slot=="WeaponB1")return twoHanded?2:1;
    return 0;
}
// Capacity is a physical bound, not proof of an equipped weapon. Retain
// the second recorded position even when it exceeds known capacity.
struct SigilPositionLayout {int possible=0,displayed=0;bool verified=false;};
inline SigilPositionLayout PlanSigilPositions(const std::string& slot,bool typeVerified,bool twoHanded,bool firstRecorded,bool secondRecorded){
    const int possible=SigilCapacity(slot,typeVerified?twoHanded:true);
    return {possible,std::max(possible,secondRecorded?2:firstRecorded?1:0),typeVerified};
}
template<class T> std::vector<T> FillPattern(const std::vector<T>& pattern, int capacity) {
    std::vector<T> result;
    if (pattern.empty()) return result;
    for (int i = 0; i < capacity; ++i)
        result.push_back(pattern[static_cast<size_t>(i) % pattern.size()]);
    return result;
}
// The paired arrays are normalized only on deliberate edits, not inspection.
struct InfusionPosition { uint32_t exactId=0; std::string attribute; };
template<class Slot> size_t InfusionPositionCount(const Slot& s) {
    return std::max(s.infusion_ids.size(),s.infusion_attributes.size());
}
template<class Slot> InfusionPosition InfusionPositionAt(const Slot& s,size_t i) {
    return {i<s.infusion_ids.size()?s.infusion_ids[i]:0,
        i<s.infusion_attributes.size()?s.infusion_attributes[i]:std::string{}};
}
template<class Slot> void NormalizeInfusionPositions(Slot& s) {
    const auto n=InfusionPositionCount(s);
    s.infusion_ids.resize(n);s.infusion_attributes.resize(n);
}
template<class Slot> void MarkInfusionSnapshot(Slot& s) {
    s.infusion_snapshot=true;s.infusion.clear();
}
template<class Slot> bool SetInfusionPosition(Slot& s,size_t i,const InfusionPosition& next) {
    if(i>=InfusionPositionCount(s))return false;
    const auto previous=InfusionPositionAt(s,i);
    if(previous.exactId==next.exactId&&previous.attribute==next.attribute)return false;
    NormalizeInfusionPositions(s);s.infusion_ids[i]=next.exactId;s.infusion_attributes[i]=next.attribute;
    MarkInfusionSnapshot(s);return true;
}
template<class Slot> bool AddInfusionPosition(Slot& s,int capacity) {
    if(capacity<=0||InfusionPositionCount(s)>=static_cast<size_t>(capacity))return false;
    NormalizeInfusionPositions(s);s.infusion_ids.push_back(0);s.infusion_attributes.push_back("Power");
    MarkInfusionSnapshot(s);return true;
}
// Removal is an explicit recorded empty snapshot, not unknown data.
template<class Slot> bool RemoveInfusion(Slot& s,size_t index) {
    if(index>=InfusionPositionCount(s))return false;
    NormalizeInfusionPositions(s);
    s.infusion_ids.erase(s.infusion_ids.begin()+index);
    s.infusion_attributes.erase(s.infusion_attributes.begin()+index);
    MarkInfusionSnapshot(s);return true;
}
// Keep selection on the same surviving requirement where possible.
inline int InfusionSelectionAfterRemoval(int selected,size_t removed,size_t remaining) {
    if(!remaining)return -1;
    if(selected<0)return -1;
    if(static_cast<size_t>(selected)>removed)--selected;
    return std::min(selected,static_cast<int>(remaining-1));
}
// An empty snapshot is an explicit requirement; missing data must not clear
// another slot. An unknown socket count is not permission to fill the maximum.
template<class Slot> bool HasInfusionRequirements(const Slot& source) {
    return source.infusion_snapshot ||
        std::any_of(source.infusion_ids.begin(),source.infusion_ids.end(),[](auto id){return id!=0;}) ||
        std::any_of(source.infusion_attributes.begin(),source.infusion_attributes.end(),[](const auto& a){return !a.empty();});
}
template<class Slot> bool CopyInfusions(Slot& dest, const Slot& source, int capacity, bool capacityVerified=true) {
    if(!HasInfusionRequirements(source))return false;
    using Id = typename decltype(source.infusion_ids)::value_type;
    std::vector<Id> ids;
    std::vector<std::string> attrs;
    const size_t n = std::max(source.infusion_ids.size(), source.infusion_attributes.size());
    for (size_t i = 0; i < n; ++i) {
        const Id id = i < source.infusion_ids.size() ? source.infusion_ids[i] : 0;
        const std::string attr = i < source.infusion_attributes.size() ? source.infusion_attributes[i] : "";
        if (id || !attr.empty()) { ids.push_back(id); attrs.push_back(attr); }
    }
    if(!capacityVerified && ids.size()<static_cast<size_t>(std::max(0,capacity)))
        capacity=static_cast<int>(ids.size());
    dest.infusion_ids = FillPattern(ids, capacity);
    dest.infusion_attributes = FillPattern(attrs, capacity);
    dest.infusion_snapshot = true;
    dest.infusion.clear();
    return true;
}
// A single-position clipboard preserves both exact and flexible evidence.
// It is never interpreted as an instruction to create an unverified socket.
template<class Slot> bool CaptureInfusionPosition(Slot& dest,const Slot& source,size_t index){
    if(index>=InfusionPositionCount(source))return false;
    const auto req=InfusionPositionAt(source,index);
    if(!req.exactId&&req.attribute.empty())return false;
    dest.infusion_ids={req.exactId};dest.infusion_attributes={req.attribute};
    MarkInfusionSnapshot(dest);return true;
}
template<class Slot> bool CanPasteInfusionPosition(const Slot& dest,size_t index,const Slot& source,SocketCapacity capacity){
    if(capacity.limit<=0||index>=static_cast<size_t>(capacity.limit)||index>=InfusionPositionCount(dest)||!InfusionPositionCount(source))return false;
    const auto req=InfusionPositionAt(source,0);
    return req.exactId||!req.attribute.empty();
}
template<class Slot> bool PasteInfusionPosition(Slot& dest,size_t index,const Slot& source,SocketCapacity capacity){
    return CanPasteInfusionPosition(dest,index,source,capacity)&&SetInfusionPosition(dest,index,InfusionPositionAt(source,0));
}
template<class Slot> bool CanFillInfusionPositions(const Slot& dest,const Slot& source,SocketCapacity capacity){
    if(!capacity.verified||capacity.limit<=0||InfusionPositionCount(dest)>static_cast<size_t>(capacity.limit)||InfusionPositionCount(source)!=1)return false;
    const auto req=InfusionPositionAt(source,0);
    return req.exactId||!req.attribute.empty();
}
template<class Slot> bool FillInfusionPositions(Slot& dest,const Slot& source,SocketCapacity capacity){
    return CanFillInfusionPositions(dest,source,capacity)&&CopyInfusions(dest,source,capacity.limit,true);
}
// Group operations may fill only verified sockets, and may update (but not
// create) existing positions when capacity is merely a physical upper bound.
// A legacy-only or out-of-bound destination is not safe for bulk replacement.
template<class Slot> int InfusionGroupTargetCount(const Slot& dest,const Slot& source,SocketCapacity capacity){
    if(capacity.limit<=0||!dest.infusion.empty()||InfusionPositionCount(dest)>static_cast<size_t>(capacity.limit))return 0;
    bool known=false;
    for(size_t i=0;i<InfusionPositionCount(source);++i){
        const auto req=InfusionPositionAt(source,i);if(req.exactId||!req.attribute.empty()){known=true;break;}
    }
    if(!known)return 0; // bulk copy is not an implicit clear
    return capacity.verified?capacity.limit:static_cast<int>(InfusionPositionCount(dest));
}
template<class Slot> bool CopyInfusionGroupSlot(Slot& dest,const Slot& source,SocketCapacity capacity){
    const int count=InfusionGroupTargetCount(dest,source,capacity);
    if(!count)return false;
    // count describes either verified sockets or existing positions; never
    // expand beyond that count, even if the source has additional entries.
    return CopyInfusions(dest,source,count,true);
}
template<class Slot> void CopyStats(Slot& dest,const Slot& source){
    dest.stat_id=source.stat_id;dest.stat_name=source.stat_name;
}
template<class Slot> void CopyRune(Slot& dest,const Slot& source){
    dest.rune_id=source.rune_id;dest.rune=source.rune;
}
// A single field's group action never rewrites the other physical sigil.
template<class Slot> bool CopyUpgradePosition(Slot& dest,const Slot& source,bool armor,size_t index,int capacity){
    if(armor){if(index||(!source.rune_id&&source.rune.empty()))return false;CopyRune(dest,source);return true;}
    if(index>1||capacity<=static_cast<int>(index)||(!source.sigil_id&&source.sigil.empty()))return false;
    if(index==0){dest.sigil_id=source.sigil_id;dest.sigil=source.sigil;}
    else {dest.sigil2_id=source.sigil_id;dest.sigil2=source.sigil;}
    return true;
}
template<class Slot> void ClearInfusions(Slot& dest){
    dest.infusion_ids.clear();dest.infusion_attributes.clear();dest.infusion.clear();dest.infusion_snapshot=true;
}
template<class Slot> void CopySigils(Slot& dest, const Slot& source, int capacity) {
    dest.sigil = capacity > 0 ? source.sigil : "";
    dest.sigil_id = capacity > 0 ? source.sigil_id : 0;
    const bool second = source.sigil2_id || !source.sigil2.empty();
    dest.sigil2 = capacity > 1 ? (second ? source.sigil2 : source.sigil) : "";
    dest.sigil2_id = capacity > 1 ? (second ? source.sigil2_id : source.sigil_id) : 0;
}
} }
