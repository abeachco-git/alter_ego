#pragma once

#include <string>
#include <vector>
#include <cstddef>
#include <algorithm>
#include <cstdint>
#include <array>
#include <set>
#include <optional>
#include "AscendedStatNames.h"
#include "SkillEditTypes.h"
#include "ChatLink.h"
#include "EquipmentSocketEvidence.h"
#include "CharacterScopes.h"
#include "EquipmentChoiceCore.h"
#include <map>

// UI-independent comparison results. Keys are the canonical values (IDs etc.);
// labels are resolved names and may differ when cache lookups are incomplete.
namespace AlterEgo {
template<class Sequence> inline Sequence CanonicalUtilitySequence(Sequence ids) {
    std::sort(ids.begin(),ids.end());return ids;
}
inline std::array<uint32_t,3> CanonicalUtilityIds(std::array<uint32_t,3> ids){return CanonicalUtilitySequence(ids);}
inline bool CompleteUtilityIds(const std::array<uint32_t,3>& ids) {
    return std::all_of(ids.begin(),ids.end(),[](uint32_t id){return id!=0;});
}
inline std::string CanonicalComparisonSlot(const std::string& slot) {
    if(slot=="AquaticA")return "WeaponAquaticA";
    if(slot=="AquaticB")return "WeaponAquaticB";
    if(slot=="Breather")return "HelmAquatic";
    return slot;
}
// Exact semantic identity is independent of row order.
template<class Item> struct EquipmentRowResolution {
    const Item* item=nullptr;
    bool ambiguous=false;
    bool physicalOnly=false;
};
template<class Items> auto ResolveExactEquipmentRow(const Items& items,const std::string& slot,int tab,
    bool excludePhysical=false)->EquipmentRowResolution<typename Items::value_type>{
    const auto key=CanonicalComparisonSlot(slot);
    EquipmentRowResolution<typename Items::value_type> result;
    for(const auto& eq:items){
        if(eq.tab!=tab||CanonicalComparisonSlot(eq.slot)!=key||(excludePhysical&&eq.physical_supplement))continue;
        if(result.item)return {nullptr,true,false};
        result.item=&eq;
    }
    if(result.item&&result.item->physical_supplement){result.item=nullptr;result.physicalOnly=true;}
    return result;
}
// Exact tab first; only relic has shared fallback. Ambiguous or physical-only
// exact rows must not fall through to a different item.
template<class Items> auto ResolveComparisonEquipment(const Items& items,const std::string& slot,int tab,
    bool excludePhysical=false)->EquipmentRowResolution<typename Items::value_type>{
    if(tab<=0)return {};
    const auto exact=ResolveExactEquipmentRow(items,slot,tab,excludePhysical);
    if(exact.item||exact.ambiguous||exact.physicalOnly||CanonicalComparisonSlot(slot)!="Relic")return exact;
    return ResolveExactEquipmentRow(items,slot,0,excludePhysical);
}
// Read-only comparison may use a positively reported physical relic. Its
// explicit tab association (or shared tab zero) is not a wardrobe/export
// body or proof of an unreported legendary effect. Keep strict capture intact.
template<class Character> auto ResolveObservedComparisonEquipment(const Character& source,const std::string& slot,int tab){
    auto result=ResolveComparisonEquipment(source.equipment,slot,tab);
    if(!result.physicalOnly||CanonicalComparisonSlot(slot)!="Relic"||
       source.scope_stamps[CharacterScopes::Index(CharacterScopes::Physical)]<=0)return result;
    const int physicalTab=ResolveExactEquipmentRow(source.equipment,slot,tab).physicalOnly?tab:0;
    for(const auto& item:source.equipment)
        if(item.tab==physicalTab&&item.slot=="Relic"&&item.physical_supplement&&item.id&&!item.explicitly_empty)
            return decltype(result){&item,false,false};
    return result;
}
// The retrieved equipmenttabs array enumerates equipped positions. Its
// qualified tab can establish absence by omission; a partial Live or mixed
// projection cannot inherit that property from any scope timestamp.
template<class Character> bool RetrievedComparisonTabKnown(const Character& source,int tab,bool partial){
    if(partial||tab<=0||source.scope_stamps[CharacterScopes::Index(CharacterScopes::Tabs)]<=0)return false;
    return source.equipment_tab_names.count(tab)||std::any_of(source.equipment.begin(),source.equipment.end(),
        [&](const auto& item){return item.tab==tab&&!item.physical_supplement&&item.id;});
}
template<class Item> bool KnownEmptyComparisonPosition(const EquipmentRowResolution<Item>& row,bool retrievedTabKnown){
    if(row.ambiguous||row.physicalOnly)return false;
    if(row.item)return !row.item->id&&row.item->explicitly_empty;
    return retrievedTabKnown;
}
template<class Items> inline const typename Items::value_type* FindComparisonEquipment(const Items& items,const std::string& slot,int tab){
    return ResolveComparisonEquipment(items,slot,tab).item;
}
inline bool IsAquaticComparisonSlot(const std::string& slot) {
    const auto key=CanonicalComparisonSlot(slot);
    return key=="WeaponAquaticA"||key=="WeaponAquaticB"||key=="HelmAquatic";
}

// Relics can be shared across equipment tabs (tab 0) in Hoard & Seek's
// /equipment response, while regular gear belongs to one specific tab.
// Do not accidentally save other shared slots, such as gathering tools.
inline bool IsEquipmentInCapturedBuild(const std::string& slot,
                                       int itemTab, int selectedTab) {
    return itemTab == selectedTab || (slot == "Relic" && itemTab == 0);
}

// The capture form and deferred launch share the same exact-source admission.
namespace CaptureSource {
inline constexpr std::array<const char*,6> LandArmorSlots{"Helm","Shoulders","Coat","Gloves","Leggings","Boots"};
inline bool RuneCaptureSlot(const std::string& slot){
    const auto canonical=CanonicalComparisonSlot(slot);
    return canonical=="HelmAquatic"||
        std::any_of(LandArmorSlots.begin(),LandArmorSlots.end(),[&](const char* value){return canonical==value;});
}
inline bool WeaponCaptureSlot(const std::string& slot){
    return CanonicalComparisonSlot(slot).rfind("Weapon",0)==0;
}
// For retrieved positive collections, an exact public physical definition
// supplies the maximum number of rune/sigil positions. Reaching that bound
// establishes completeness without treating an absent array as empty.
template<class Item,class Definition>
std::optional<std::size_t> RetrievedUpgradeCapacity(const Item& item,const Definition& definition){
    if(!item.id||item.physical_supplement||definition.id!=item.id||definition.verified_at<=0)return std::nullopt;
    const auto slot=CanonicalComparisonSlot(item.slot);
    if(RuneCaptureSlot(slot)&&EquipmentChoice::ExactItemDefinitionMatchesSlot(slot,"","",definition))
        return std::size_t{1};
    if(!WeaponCaptureSlot(slot)||!definition.details.is_object())return std::nullopt;
    const auto type=definition.details.find("type");
    if(type==definition.details.end()||!type->is_string())return std::nullopt;
    const auto weapon=type->template get<std::string>();
    const auto* physical=EquipmentChoice::FindPhysicalWeaponType(weapon);
    if(!physical||!EquipmentChoice::ExactItemDefinitionMatchesSlot(slot,weapon,"",definition))return std::nullopt;
    return std::size_t{physical->twoHanded?2u:1u};
}
struct SharedRuneEvidence {uint32_t id=0;std::string name;};
// The legacy shared field is a default for all six armor pieces in
// downstream readers. A first positive slot cannot establish that default.
template<class Gear>
SharedRuneEvidence UniformArmorRune(const Gear& gear){
    SharedRuneEvidence result;
    bool nameConflict=false;
    for(const auto* slot:LandArmorSlots){
        const auto it=gear.find(slot);
        if(it==gear.end()||!it->second.rune_id)return {};
        const auto& row=it->second;
        if(result.id&&result.id!=row.rune_id)return {};
        result.id=row.rune_id;
        if(!row.rune.empty()){
            if(result.name.empty())result.name=row.rune;
            else if(result.name!=row.rune)nameConflict=true;
        }
    }
    if(nameConflict)result.name.clear();
    return result;
}
inline constexpr int UpdateLoadoutTarget=4;
struct Requirements {bool build=false,equipment=false;};
inline Requirements Required(int target,int componentKind){
    const bool fashion=target==3;
    const bool buildComponent=componentKind==0||componentKind==1||componentKind==10||componentKind==11;
    const bool full=target==0||target==UpdateLoadoutTarget;
    return {!fashion&&(full||buildComponent),fashion||full||!buildComponent};
}
template<class Character>
auto FindBuild(const Character& source,int tab)->decltype(&source.build_tabs.front()){
    if(tab<=0)return nullptr;
    decltype(&source.build_tabs.front()) found=nullptr;
    for(const auto& build:source.build_tabs)if(build.tab==tab){
        if(found)return nullptr;
        found=&build;
    }
    return found;
}
template<class Character>
bool HasEquipment(const Character& source,int tab){
    if(tab<=0)return false;
    // A shared relic belongs to every *retrieved* tab, not arbitrary tab IDs.
    // A tab name or exact active-tab identity is positive existence evidence.
    const bool tabKnown=source.active_equipment_tab==tab||source.equipment_tab_names.count(tab)!=0;
    bool shared=false;
    for(const auto& item:source.equipment){
        if(!item.id||item.physical_supplement||!IsEquipmentInCapturedBuild(item.slot,item.tab,tab))continue;
        if(item.tab==tab)return true;
        shared=true;
    }
    return tabKnown&&shared;
}
// A retrieved body and an occupied item are different facts. Preserve
// legacy positive-row admission, but a verified named tab with no gear
// must not be treated as an unavailable selected body.
template<class Character>
bool HasRetrievedEquipmentBody(const Character& source,int tab){
    return RetrievedComparisonTabKnown(source,tab,false)||HasEquipment(source,tab);
}
// One resolved row list for every capture pass. Shared relics require a
// retrieved tab, and physical supplements are not semantic capture rows.
template<class Character>
auto EquipmentRows(const Character& source,int tab)
    ->std::optional<std::vector<decltype(&source.equipment.front())>>{
    if(tab<=0)return std::nullopt;
    std::vector<decltype(&source.equipment.front())> out;
    std::set<std::string> seen;
    const bool tabKnown=source.active_equipment_tab==tab||source.equipment_tab_names.count(tab)!=0||
        std::any_of(source.equipment.begin(),source.equipment.end(),[&](const auto& row){
            return row.tab==tab&&row.id&&!row.physical_supplement;
        });
    for(const auto& row:source.equipment){
        if(row.physical_supplement||!IsEquipmentInCapturedBuild(row.slot,row.tab,tab)||
           (row.tab==0&&!tabKnown))continue;
        const auto slot=CanonicalComparisonSlot(row.slot);
        if(!seen.insert(slot).second)continue;
        const auto resolution=ResolveComparisonEquipment(source.equipment,slot,tab,true);
        if(resolution.ambiguous)return std::nullopt;
        if(resolution.item&&resolution.item->id)out.push_back(resolution.item);
    }
    return out;
}
template<class Character>
bool Qualified(const Character& source,Requirements required,int buildTab,int equipmentTab){
    return (!required.build||FindBuild(source,buildTab))&&
           (!required.equipment||HasRetrievedEquipmentBody(source,equipmentTab));
}
inline bool SameTabs(Requirements required,int buildA,int equipmentA,int buildB,int equipmentB){
    return (!required.build||buildA==buildB)&&(!required.equipment||equipmentA==equipmentB);
}
}
// Read-only comparison selection. A fresh observation identifies a semantic
// tab, not a vector position. Never select a different retrieved tab when
// the observed active tab has no matching retrieved row. Manual selection
// remains explicit and is never silently redirected.
namespace ComparisonSelection {
// Canonical retrieved-only default, independent of any current Live overlay.
// Keep the existing first-row fallback when neither API active marker exists.
template<class Character>
int RetrievedBuildIndex(const Character& ch){
    for(int i=0;i<static_cast<int>(ch.build_tabs.size());++i)
        if(ch.build_tabs[i].is_active)return i;
    if(ch.active_build_tab>0)
        for(int i=0;i<static_cast<int>(ch.build_tabs.size());++i)
            if(ch.build_tabs[i].tab==ch.active_build_tab)return i;
    return ch.build_tabs.empty()?-1:0;
}
template<class Character>
int BuildIndex(const Character& ch,int manualIndex,int retrievedIndex,int observedTab){
    const auto inRange=[&](int i){return i>=0&&i<static_cast<int>(ch.build_tabs.size());};
    const auto valid=[&](int i){return inRange(i)&&CaptureSource::FindBuild(ch,ch.build_tabs[i].tab)==&ch.build_tabs[i];};
    if(inRange(manualIndex))return valid(manualIndex)?manualIndex:-1;
    if(observedTab>0){
        int found=-1;
        for(size_t i=0;i<ch.build_tabs.size();++i)if(ch.build_tabs[i].tab==observedTab){
            if(found>=0)return -1; // ambiguous identity
            found=static_cast<int>(i);
        }
        return found;
    }
    return valid(retrievedIndex)?retrievedIndex:-1;
}
// A qualified current body can stand alone for comparison when its
// retrieved template is missing or ambiguous. Never fabricate a vector
// index or offer that partial body as an export/capture source.
template<class Character,class Build>
const Build* BuildSource(const Character& ch,int index,int observedTab,const Build* current){
    if(index>=0&&index<static_cast<int>(ch.build_tabs.size()))return &ch.build_tabs[index];
    return observedTab>0&&current&&current->tab==observedTab&&current->is_active&&
        current->profession==ch.profession?current:nullptr;
}
inline int EquipmentTab(int manualTab,int retrievedTab,int observedTab){
    return manualTab>0?manualTab:observedTab>0?observedTab:retrievedTab;
}
}
// Distinguish a real equipment mismatch from incomplete or missing API data.
enum class GearMatchStatus {
    NoSavedGear, NoRetrievedGear, NotVerified, Different, MissingItem, Matches
};
inline GearMatchStatus ClassifyGearMatch(
    bool hasSavedGear, bool hasRetrievedGear,
    size_t comparedGearFields, bool fieldsMatch, bool completeSet,
    size_t missingItems = 0, bool requiredDataMissing = false) {
    if (!hasSavedGear) return GearMatchStatus::NoSavedGear;
    if (!hasRetrievedGear) return GearMatchStatus::NoRetrievedGear;
    if (missingItems != 0) return GearMatchStatus::MissingItem;
    if (!fieldsMatch) return GearMatchStatus::Different;
    if (comparedGearFields == 0 || requiredDataMissing || !completeSet)
        return GearMatchStatus::NotVerified;
    return GearMatchStatus::Matches;
}

// Rank gear variants *after* checking that their build templates match.
// A full gear match wins. Otherwise prefer fewer confirmed mismatches over
// incomplete snapshots or missing API data. Ties retain library order.
struct GearMatchCandidate {
    GearMatchStatus status = GearMatchStatus::NotVerified;
    size_t differingFields = 0;
    size_t missingItems = 0;
    size_t comparedFields = 0;
    size_t savedSlots = 0;
};
inline int GearMatchRank(GearMatchStatus status) {
    switch (status) {
        case GearMatchStatus::Matches: return 0;
        case GearMatchStatus::Different:
        case GearMatchStatus::MissingItem: return 1;
        case GearMatchStatus::NotVerified: return 2;
        case GearMatchStatus::NoRetrievedGear: return 3;
        case GearMatchStatus::NoSavedGear: return 4;
    }
    return 5;
}
inline bool PreferGearMatchCandidate(const GearMatchCandidate& candidate,
                                     const GearMatchCandidate& current) {
    const int a = GearMatchRank(candidate.status), b = GearMatchRank(current.status);
    if (a != b) return a < b;
    if (a == 1) {
        // Missing an entire item is more significant than a single changed
        // upgrade or stat; count the missing-field row plus an extra penalty.
        const size_t aDiff = candidate.differingFields + candidate.missingItems * 2;
        const size_t bDiff = current.differingFields + current.missingItems * 2;
        if (aDiff != bDiff) return aDiff < bDiff;
    }
    if (candidate.comparedFields != current.comparedFields)
        return candidate.comparedFields > current.comparedFields;
    if (candidate.savedSlots != current.savedSlots)
        return candidate.savedSlots > current.savedSlots;
    return false;
}

// Itemstat IDs are not canonical across all gear variants. Match different
// IDs only when the public metadata agrees on both name and attributes.
// If that metadata hasn't loaded, do not label identical names as a mismatch
// (or assume the gear is equivalent).
enum class StatEquivalence { Matches, Different, NotVerified };
inline StatEquivalence CompareStatDefinitions(
    uint32_t savedId, uint32_t liveId,
    const std::string& savedName, const std::string& liveName,
    const std::vector<std::string>& savedAttrs,
    const std::vector<std::string>& liveAttrs) {
    if (savedId != 0 && savedId == liveId) return StatEquivalence::Matches;
    // Display-only numeric placeholders are not canonical name evidence.
    if ((!savedName.empty() && savedName.front()=='#') ||
        (!liveName.empty() && liveName.front()=='#'))
        return StatEquivalence::NotVerified;
    const auto savedCanonical = NamedStats::CanonicalStatName(savedName);
    const auto liveCanonical = NamedStats::CanonicalStatName(liveName);
    // Cross-website names and GW2 itemstat labels can differ by prefix
    // (Zojja's vs Berserker's, Yassith's vs Viper's). Do not claim a
    // complete match from names alone unless the numeric ID or attributes
    // corroborate them.
    if (!savedName.empty() && !liveName.empty() &&
        ((savedCanonical.empty() || liveCanonical.empty())
            ? NamedStats::NormalizeKey(savedName) != NamedStats::NormalizeKey(liveName)
            : savedCanonical != liveCanonical))
        return StatEquivalence::Different;
    if (!savedAttrs.empty() && !liveAttrs.empty()) {
        // Empty attribute entries are incomplete metadata, not evidence of
        // matching characteristics.
        if (std::find(savedAttrs.begin(), savedAttrs.end(), std::string()) != savedAttrs.end() ||
            std::find(liveAttrs.begin(), liveAttrs.end(), std::string()) != liveAttrs.end())
            return StatEquivalence::NotVerified;
        auto a = savedAttrs, b = liveAttrs;
        std::sort(a.begin(), a.end());
        std::sort(b.begin(), b.end());
        if (a != b) return StatEquivalence::Different;
        if (!savedName.empty() && !liveName.empty())
            return StatEquivalence::Matches;
    }
    return StatEquivalence::NotVerified;
}

enum class ComparisonSource { RetrievedApi, PartialLive, ApiFallback, MixedApiLive, CompatibleApiLive };
struct ComparisonRow {
    std::string group;
    std::string field;
    std::string saved;
    std::string current;
    bool matches = false;
    bool verified = true; // NotVerified rows are neither matches nor differences
    bool completeSkillIds = false; // typed evidence, never inferred from display labels
    uint8_t linkType=0; // optional presentation only, never participates in verdicts
    std::vector<uint32_t> savedLinks{},liveLinks{};
    uint32_t savedCompanion=0,liveCompanion=0; // presentation identity, never invocation skill ID
    ComparisonSource source=ComparisonSource::RetrievedApi;
};

inline bool IsGearComparisonGroup(const std::string& group);
class BuildComparison {
public:
    void Add(const std::string& group, const std::string& field,
             const std::string& savedKey, const std::string& currentKey,
             const std::string& savedDisplay, const std::string& currentDisplay) {
        rows.push_back({group, field, savedDisplay, currentDisplay,
                        savedKey == currentKey});
        if (savedKey != currentKey) ++differences;
    }

    void AddUnverified(const std::string& group, const std::string& field,
                       const std::string& savedDisplay, const std::string& currentDisplay) {
        rows.push_back({group, field, savedDisplay, currentDisplay, false, false});
        ++unverified;
    }

    enum class Verdict { Match, Different, Unverified };
    void AddVerdict(const std::string& group,const std::string& field,Verdict verdict,const std::string& saved,const std::string& current){
        if(verdict==Verdict::Unverified)AddUnverified(group,field,saved,current);
        else Add(group,field,"match",verdict==Verdict::Match?"match":"different",saved,current);
    }
    // Positive saved IDs compare against known observed IDs, including
    // a verified explicit live empty. Saved zero remains conservative:
    // legacy padded zeros cannot establish a complete functional match.
    // Unrecorded optional aquatic slots remain directional.
    bool AddCompanion(const std::string& group,const std::string& field,
        uint32_t saved,uint32_t observed,bool observedKnown,bool required,
        const std::string& savedDisplay,const std::string& observedDisplay,bool savedEmpty=false){
        if(!saved&&!savedEmpty&&!required)return false;
        if((!saved&&!savedEmpty)||!observedKnown)
            AddUnverified(group,field,savedDisplay,observedKnown||!observed?observedDisplay:"Unknown");
        else Add(group,field,std::to_string(saved),std::to_string(observed),savedDisplay,observedDisplay);
        rows.back().savedCompanion=saved;rows.back().liveCompanion=observedKnown?observed:0;
        return true;
    }
    void AddSkill(const std::string& group,const std::string& field,
                  const std::string& savedKey,const std::string& currentKey,
                  const std::string& savedDisplay,const std::string& currentDisplay,
                  bool completeIds,bool knownEmptyEvidence=false) {
        if (!completeIds&&!knownEmptyEvidence) { AddUnverified(group,field,savedDisplay,currentDisplay); return; }
        Add(group,field,savedKey,currentKey,savedDisplay,currentDisplay);
        rows.back().completeSkillIds=completeIds;
    }
    void SetLastRowLinks(uint8_t type,std::vector<uint32_t> saved,std::vector<uint32_t> live){
        if(rows.empty())return;
        rows.back().linkType=type;rows.back().savedLinks=std::move(saved);rows.back().liveLinks=std::move(live);
    }
    void SetCoverage(bool build,bool equipment,bool partialAquatic=false) { buildCoverage=build; equipmentCoverage=equipment; aquaticPartial=partialAquatic; }
    // Acquisition coverage is retained independently of the recorded requirement verdicts.
    void MarkRequirementsEvaluated(){requirementsEvaluated=true;}
    bool RequirementsEvaluated()const{return requirementsEvaluated&&!requirementsInvalidated;}
    // A contradiction in one domain must not make the other domain's
    // already evaluated saved requirements appear unevaluated.
    bool RequirementsDomainEvaluated(bool equipment)const{
        return requirementsEvaluated&&!(requirementsInvalidated&(equipment?2u:1u));
    }
    // Source is independent of coverage. A qualified complete Live body
    // must not be labeled partial simply because it did not come from API.
    void MarkLiveBuild(bool complete){liveBuild=true;partialLiveBuild=!complete;buildCoverage=complete;}
    void MarkLiveEquipment(bool complete){liveEquipment=true;partialLiveEquipment=!complete;equipmentCoverage=complete;}
    void MarkPartialLiveBuild(){MarkLiveBuild(false);}
    bool PartialLiveBuild() const {return partialLiveBuild;}
    bool UsesLiveBuild() const {return liveBuild;}
    void MarkPartialLiveEquipment(){MarkLiveEquipment(false);}
    bool PartialLiveEquipment() const {return partialLiveEquipment;}
    bool UsesLiveEquipment() const {return liveEquipment;}
    bool AquaticPartial() const {return aquaticPartial;}
    bool BuildCovered() const { return buildCoverage&&!partialLiveBuild; }
    bool EquipmentCovered() const { return equipmentCoverage&&!partialLiveEquipment; }
    size_t DifferenceCount() const { return differences; }
    size_t UnverifiedCount() const { return unverified; }
    const std::vector<ComparisonRow>& Rows() const { return rows; }
    template<class Classify> void ClassifySources(Classify classify){
        for(auto& row:rows){
            row.source=classify(row);
            // An unsafe aggregate (missing base or a partial positive
            // collection supplemented by old evidence) cannot establish a
            // match or difference. A qualified whole-field fallback is a
            // separate source; it never upgrades an unverified verdict.
            if(row.source==ComparisonSource::MixedApiLive&&row.verified){
                if(!row.matches)--differences;
                row.verified=false;row.matches=false;++unverified;
            }
        }
    }
    // Retrieved values remain visible and correctly labeled, but a
    // protective contradiction without a current body cannot verify gear.
    void InvalidateConfigurationDomain(bool equipment){
        requirementsInvalidated|=equipment?2u:1u;
        if(equipment)equipmentCoverage=false;else buildCoverage=false;
        for(auto& row:rows)if(IsGearComparisonGroup(row.group)==equipment&&row.verified){
            if(!row.matches)--differences;
            row.verified=false;row.matches=false;++unverified;
        }
    }
    void InvalidateBuild(){InvalidateConfigurationDomain(false);}
    void InvalidateEquipment(){InvalidateConfigurationDomain(true);}
    static bool IsApiFallback(ComparisonSource source){
        return source==ComparisonSource::ApiFallback||source==ComparisonSource::MixedApiLive||
            source==ComparisonSource::CompatibleApiLive;
    }
    bool HasApiFallback()const{
        return std::any_of(rows.begin(),rows.end(),[](const auto& row){return IsApiFallback(row.source);});
    }

private:
    std::vector<ComparisonRow> rows;
    size_t differences = 0;
    size_t unverified = 0;
    bool buildCoverage=false, equipmentCoverage=false, aquaticPartial=false,partialLiveBuild=false,partialLiveEquipment=false;
    bool liveBuild=false,liveEquipment=false;
    bool requirementsEvaluated=false;
    unsigned requirementsInvalidated=0;
};

// Item identity is not effect identity for configurable relics. A resolved
// specific name is usable independently of the physical legendary ID.
enum class RelicEffectIdentity { Unknown, Fixed, Configurable };
inline BuildComparison::Verdict CompareRelicRequirement(
    uint32_t savedId,const std::string& savedName,RelicEffectIdentity savedKind,
    uint32_t observedId,const std::string& observedName,RelicEffectIdentity observedKind,
    bool explicitlyEmpty) {
    using V=BuildComparison::Verdict;
    if(!observedId)return explicitlyEmpty?V::Different:V::Unverified;
    if(observedKind==RelicEffectIdentity::Unknown||(savedId&&savedKind==RelicEffectIdentity::Unknown))return V::Unverified;
    if(savedKind==RelicEffectIdentity::Configurable||observedKind==RelicEffectIdentity::Configurable){
        if(!EquipmentChoice::SpecificRelicName(savedName)||!EquipmentChoice::SpecificRelicName(observedName))return V::Unverified;
        return savedName==observedName?V::Match:V::Different;
    }
    if(!savedId&&!EquipmentChoice::SpecificRelicName(savedName))return V::Unverified;
    if(savedId&&savedId==observedId)return V::Match;
    if(!savedName.empty()&&!observedName.empty())return savedName==observedName?V::Match:V::Different;
    return savedId?V::Different:V::Unverified;
}

// Compare, Character health and recognition use identical slot evidence.
template<class Name> bool AddSkillBarComparison(BuildComparison& result,const char* group,
        const std::array<SkillEdit::DisplaySlot,5>& saved,
        const std::array<SkillEdit::DisplaySlot,5>& live,Name name,bool required=true,bool comparable=true){
    using namespace SkillEdit;
    const bool hasRequirement=std::any_of(saved.begin(),saved.end(),[](const auto& slot){return slot.id||slot.evidence!=SlotEvidence::Unrecorded;});
    if(!hasRequirement){
        if(required&&!comparable)result.AddUnverified(group,"Selection","Unresolved selection","Not verified");
        return required&&!comparable;
    }
    const auto known=[](const auto& slot){return slot.id||slot.evidence==SlotEvidence::Empty;};
    const auto label=[&](const DisplaySlot& slot){
        return slot.id?std::string(name(slot.id)):std::string(MissingSlotLabel(slot.evidence));
    };
    const auto single=[&](size_t i){
        const auto& a=saved[i];const auto& b=live[i];
        if(!a.id&&a.evidence==SlotEvidence::Unrecorded)return;
        result.AddSkill(group,SlotLabel(i),std::to_string(a.id),std::to_string(b.id),
            label(a),label(b),comparable&&a.id&&b.id,comparable&&known(a)&&known(b));
        result.SetLastRowLinks(LINK_SKILL,{a.id,0,0},{b.id,0,0});
    };
    single(0);
    const auto utilityIds=[](const auto& slots){
        return std::array<uint32_t,3>{slots[1].id,slots[2].id,slots[3].id};
    };
    const auto key=[](const auto& ids){
        const auto sorted=CanonicalUtilityIds(ids);
        return std::to_string(sorted[0])+","+std::to_string(sorted[1])+","+std::to_string(sorted[2]);
    };
    // Match on unordered utility identities, but present the actual slot
    // order so labels and corresponding icon/context-menu targets agree.
    const auto names=[&](const auto& slots){
        return label(slots[1])+", "+label(slots[2])+", "+label(slots[3]);
    };
    const auto a=utilityIds(saved),b=utilityIds(live);
    const bool savedComplete=CompleteUtilityIds(a),liveComplete=CompleteUtilityIds(b);
    const bool savedKnown=std::all_of(saved.begin()+1,saved.begin()+4,known);
    const bool liveKnown=std::all_of(live.begin()+1,live.begin()+4,known);
    if(std::any_of(saved.begin()+1,saved.begin()+4,[](const auto& slot){return slot.id||slot.evidence!=SlotEvidence::Unrecorded;})){
        // Utilities are unordered. A recorded subset is a directional
        // requirement; missing observed positions only matter if needed
        // to establish that subset. Explicit zero consumes a real slot.
        if(savedKnown&&liveKnown&&comparable)
            result.AddSkill(group,"Utilities",key(a),key(b),names(saved),names(live),savedComplete&&liveComplete,true);
        else {
            std::array<bool,3> consumed{};
            unsigned deficit=0,unknown=0;bool unresolved=false;
            for(size_t i=1;i<=3;++i){
                if(!known(saved[i])){unresolved|=saved[i].evidence==SlotEvidence::Unresolved;continue;}
                bool found=false;
                for(size_t j=1;j<=3;++j)
                    if(!consumed[j-1]&&known(live[j])&&saved[i].id==live[j].id){consumed[j-1]=true;found=true;break;}
                if(!found)++deficit;
            }
            for(size_t j=1;j<=3;++j)if(!known(live[j]))++unknown;
            const auto verdict=!comparable?BuildComparison::Verdict::Unverified:
                deficit>unknown?BuildComparison::Verdict::Different:
                deficit||unresolved?BuildComparison::Verdict::Unverified:BuildComparison::Verdict::Match;
            result.AddVerdict(group,"Utilities",verdict,names(saved),names(live));
        }
        result.SetLastRowLinks(LINK_SKILL,{a[0],a[1],a[2]},{b[0],b[1],b[2]});
    }
    single(4);
    return true;
}

// Functional utility equivalence requires the same physical stance context.
// Exact raw pair codes are deliberate: canonicalizing variant aliases could
// compare different skills or Entity partner-dependent configurations.
// No eligibility inference or metadata check is performed on live choices.
inline bool ComparableStanceContext(const SkillEdit::CompanionProjection& saved,
    const SkillEdit::CompanionProjection& live,size_t env,uint32_t savedThird,uint32_t liveThird){
    if(env>1||!savedThird||savedThird!=liveThird)return false;
    const size_t first=env*2;
    if(!saved.Known(first)||!saved.Known(first+1)||!live.Known(first)||!live.Known(first+1))return false;
    const LegendPaletteContext a={saved.values[first],saved.values[first+1],savedThird};
    const LegendPaletteContext b={live.values[first],live.values[first+1],liveThird};
    return KnownLegendPaletteContext(a)&&a==b;
}
template<class Json> bool ComparableSavedStanceContext(const Json& data,const Json& legends,
    const SkillEdit::CompanionProjection& saved,const SkillEdit::CompanionProjection& live,
    size_t env,uint32_t savedThird,uint32_t liveThird){
    return ComparableStanceContext(saved,live,env,savedThird,liveThird)&&
        SkillEdit::SavedStancePositionContextMatches(data,legends,savedThird,env,0);
}
template<class Name> bool AddStanceBarComparison(BuildComparison& result,size_t env,size_t position,
    const std::array<SkillEdit::DisplaySlot,5>& saved,
    const std::array<SkillEdit::DisplaySlot,5>& live,Name name,bool required,bool comparable){
    if(env>1||position>1)return false;
    static constexpr const char* groups[2][2]={{"Terrestrial first stance","Terrestrial second stance"},
        {"Aquatic first stance","Aquatic second stance"}};
    // The authenticated API reports only the first-position bar projection.
    // Never infer the second bar or present different-context IDs as matches.
    return AddSkillBarComparison(result,groups[env][position],saved,live,name,required,comparable&&position==0);
}
inline bool IsStanceComparisonGroup(const std::string& group){
    return group=="Terrestrial first stance"||group=="Terrestrial second stance"||
           group=="Aquatic first stance"||group=="Aquatic second stance"||group=="Revenant stances";
}

/* Classify the saved-vs-retrieved build template separately from equipment.
   A near-match is credible only when all non-skill fields agree and every
   changed skill slot has a known ID on both sides. The caller must verify
   complete matching gear before showing a skills-only warning. */
enum class TemplateMatchStatus { Different, SkillsDiffer, Exact };

inline bool IsGearComparisonGroup(const std::string& group) {
    return group == "Equipment" || group == "Equipment stats" ||
           group == "Upgrades" || group == "Runes" || group == "Sigils" ||
           group == "Weapon types" ||
           group == "Infusions" || group == "Infusion totals" || group == "Relic" ||
           group == "Exact item IDs" || group == "Aquatic";
}
// Slot infusion requirements affect equipment matching. Aggregate minimums
// remain independent warnings in the Characters summary.
inline bool IsCharacterEquipmentMatchGroup(const std::string& group) {
    return IsGearComparisonGroup(group) && group != "Infusion totals";
}
inline bool IsSkillComparisonGroup(const std::string& group) {
    return group == "Terrestrial skills" || group == "Aquatic skills";
}
inline TemplateMatchStatus ClassifyTemplateMatch(const BuildComparison& comparison) {
    bool skillsDiffer = false;
    for (const auto& row : comparison.Rows()) {
        if (IsGearComparisonGroup(row.group)) continue;
        if (!row.verified) return TemplateMatchStatus::Different;
        if (row.matches) continue;
        const bool isSkillSlot = row.field == "Heal" || row.field == "Elite" ||
                                 row.field.rfind("Utility ", 0) == 0 || row.field == "Utilities";
        // Unknown/empty skill data is not a confirmed skill change.
        if (!IsSkillComparisonGroup(row.group) || !isSkillSlot ||
            !row.completeSkillIds)
            return TemplateMatchStatus::Different;
        skillsDiffer = true;
    }
    return skillsDiffer ? TemplateMatchStatus::SkillsDiffer
                        : TemplateMatchStatus::Exact;
}
// Recognition is a projection of the same evidence, never storage identity.
// Attribute the verdict to the verified comparison rows, not merely to
// the availability of a provider or an unused fallback field.
struct RecognitionSources {
    bool live=false,api=false;
    void Add(ComparisonSource source){
        live=live||source==ComparisonSource::PartialLive||source==ComparisonSource::CompatibleApiLive;
        api=api||source==ComparisonSource::RetrievedApi||source==ComparisonSource::ApiFallback||
            source==ComparisonSource::CompatibleApiLive;
    }
    std::string Label()const{return live?(api?"Live + API":"Live"):(api?"API":"");}
};
struct RecognitionEvidence {
    size_t matches=0, differences=0, unverified=0;
    size_t buildMatches=0, buildDifferences=0;
    bool buildCovered=false,equipmentCovered=false,aquaticPartial=false,partialLiveBuild=false,partialLiveEquipment=false,apiFallback=false;
    bool buildApiFallback=false,equipmentApiFallback=false;
    bool requirementsEvaluated=false;
    RecognitionSources buildSources,equipmentSources;
    std::string SourceSummary()const{
        const auto build=buildSources.Label(),equipment=equipmentSources.Label();
        if(build.empty())return equipment.empty()?"":"Equipment: "+equipment;
        if(equipment.empty())return "Build: "+build;
        if(build==equipment)return "Source: "+build;
        return "Build: "+build+"; equipment: "+equipment;
    }
    bool Full() const {return buildCovered&&equipmentCovered&&!aquaticPartial&&matches>0&&!differences&&!unverified;}
    // A directional match of saved requirements is not a complete character snapshot.
    bool SavedRequirementsMatch()const{return requirementsEvaluated&&matches>0&&!differences&&!unverified;}
    // A complete saved-requirement match is sufficient for loadout recognition.
    // Full() remains a separate, stronger snapshot coverage diagnostic.
    bool MatchesLoadout()const{return Full()||SavedRequirementsMatch();}
    bool Meaningful() const {return matches>0;}
    int Rank() const {
        if(Full())return 0;
        if(!Meaningful())return 4;
        if(SavedRequirementsMatch())return 1;
        return differences?3:2;
    }
};
inline RecognitionEvidence Recognize(const BuildComparison& comparison) {
    RecognitionEvidence r;
    r.buildCovered=comparison.BuildCovered();r.equipmentCovered=comparison.EquipmentCovered();r.aquaticPartial=comparison.AquaticPartial();r.partialLiveBuild=comparison.PartialLiveBuild();r.partialLiveEquipment=comparison.PartialLiveEquipment();r.apiFallback=comparison.HasApiFallback();
    r.requirementsEvaluated=comparison.RequirementsEvaluated();
    for(const auto& row:comparison.Rows()){
        const bool build=!IsGearComparisonGroup(row.group);
        if(BuildComparison::IsApiFallback(row.source)){
            if(build)r.buildApiFallback=true;else r.equipmentApiFallback=true;
        }
        if(!row.verified)++r.unverified;
        else {
            (build?r.buildSources:r.equipmentSources).Add(row.source);
            if(row.matches){++r.matches;if(build)++r.buildMatches;}
            else {++r.differences;if(build)++r.buildDifferences;}
        }
    }
    return r;
}
inline bool PreferRecognition(const RecognitionEvidence& a,const RecognitionEvidence& b,bool sourceA=false,bool sourceB=false) {
    if(a.Rank()!=b.Rank())return a.Rank()<b.Rank();
    if(a.differences!=b.differences)return a.differences<b.differences;
    if(a.matches!=b.matches)return a.matches>b.matches;
    if(a.unverified!=b.unverified)return a.unverified<b.unverified;
    if(a.buildCovered!=b.buildCovered)return a.buildCovered;
    if(a.equipmentCovered!=b.equipmentCovered)return a.equipmentCovered;
    return sourceA&&!sourceB;
}
inline std::string HealthCategory(const ComparisonRow& row) {
    const auto& g=row.group;
    if(g=="Aquatic"||IsAquaticComparisonSlot(row.field))return "Aquatic";
    if(IsSkillComparisonGroup(g))return "Skills";
    if(g=="Traits"||g=="Specializations")return "Traits";
    if(g=="Ranger pets")return "Pets";
    if(IsStanceComparisonGroup(g)||g=="Revenant legends")return "Stances";
    if(g=="Build")return "Build";
    if(g=="Runes")return "Runes";
    if(g=="Sigils")return "Sigils";
    if(g=="Infusions")return "Infusions";
    if(g=="Infusion totals")return "Infusion totals";
    if(g=="Relic"||row.field=="Relic")return "Relic";
    if(g=="Weapon types"||row.field.rfind("Weapon",0)==0)return "Weapons";
    if(g=="Equipment"||g=="Equipment stats"||g=="Exact item IDs"||g=="Upgrades"){
        if(row.field=="Helm"||row.field=="Shoulders"||row.field=="Coat"||row.field=="Gloves"||row.field=="Leggings"||row.field=="Boots")return "Armor";
        return "Trinkets";
    }
    return "Build";
}
struct ConfigurationHealth {
    std::vector<std::string> warnings;
    std::vector<std::string> details;
    RecognitionEvidence evidence;
};
inline ConfigurationHealth SummarizeHealth(const BuildComparison& comparison) {
    ConfigurationHealth h;h.evidence=Recognize(comparison);
    std::set<std::string> build,gear;
    std::map<std::string,std::set<std::string>> unknown;
    bool totals=false,unknownBuild=false,unknownGear=false;
    for(const auto& row:comparison.Rows()){
        if(row.verified&&row.matches)continue;
        const auto label=HealthCategory(row);
        if(!row.verified){
            const auto field=EquipmentChoice::ComparisonDisplayField(row.field).label;
            if(!field.empty()&&field!=label)unknown[label].insert(field);
            else unknown[label];
            if(IsGearComparisonGroup(row.group))unknownGear=true;else unknownBuild=true;
            continue;
        }
        if(label=="Infusion totals"){totals=true;continue;}
        (IsGearComparisonGroup(row.group)?gear:build).insert(label);
    }
    const auto append=[&](const std::set<std::string>& parts,const char* parent){
        if(parts.empty())return;
        h.warnings.push_back(std::string("Check ")+(parts.size()>1?parent:*parts.begin()));
        for(const auto& part:parts)h.details.push_back("Check "+part);
    };
    append(build,"Build");append(gear,"Equipment");
    if(totals){h.warnings.push_back("Check Infusions");h.details.push_back("Check aggregate infusion totals");}
    for(const auto& [category,fields]:unknown){
        std::string detail="Unverified: "+category;
        bool first=true;
        for(const auto& field:fields){detail+=first?" — ":", ";detail+=field;first=false;}
        h.details.push_back(std::move(detail));
    }
    if(h.evidence.MatchesLoadout())return h;
    // Partial acquisition is not itself an unresolved saved build
    // requirement. Specific unverified rows and actual domain invalidation
    // still produce warnings; equipment failures cannot invalidate this scope.
    const bool unresolvedBuildCoverage=!h.evidence.buildCovered&&!comparison.RequirementsDomainEvaluated(false);
    if(unresolvedBuildCoverage&&!unknownBuild)h.details.push_back("Build details not fully available or recorded");
    const bool unresolvedEquipmentCoverage=!h.evidence.equipmentCovered&&!comparison.RequirementsDomainEvaluated(true);
    const bool unresolvedAquatic=h.evidence.aquaticPartial&&!comparison.RequirementsDomainEvaluated(true);
    if(unresolvedEquipmentCoverage&&!unknownGear)h.details.push_back("Equipment details not fully available or recorded");
    if(unresolvedAquatic&&!unknown.count("Aquatic"))h.details.push_back("Aquatic requirements not fully checked");
    const bool empty=comparison.Rows().empty();
    if(empty)h.details.push_back("No comparable requirements");
    if(empty||h.evidence.unverified||unresolvedBuildCoverage||unresolvedEquipmentCoverage||unresolvedAquatic)
        h.warnings.push_back("Not verified");
    return h;
}
} // namespace AlterEgo
