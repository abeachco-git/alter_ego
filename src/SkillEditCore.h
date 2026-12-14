#pragma once
#include <set>
#include <cstdint>
#include <optional>
#include <array>
#include <algorithm>
#include <limits>
#include <cstddef>
#include <string>
#include <vector>
#include <functional>
#include <type_traits>
#include "ChatLink.h"
#include "SkillEditTypes.h"
#include "SkillFlagEvidence.h"
#include <nlohmann/json_fwd.hpp>
namespace AlterEgo { struct SpecLine; struct SkillBar; }
namespace AlterEgo::SkillEdit {
template<class Bar> std::array<DisplaySlot,5> DisplayBar(const Bar& bar,uint8_t emptyMask=0) {
    const std::array<uint32_t,5> ids={bar.heal,bar.utilities[0],bar.utilities[1],bar.utilities[2],bar.elite};
    std::array<DisplaySlot,5> result{};
    for(std::size_t i=0;i<ids.size();++i)result[i]=SlotDisplay(ids[i],(emptyMask&(1u<<i))!=0);
    return result;
}
// Authenticated pinned-schema paired native exports verified these five
// reported Entity IDs as shared wire roles, including a physical utility swap.
// They are not proof of the actual equipped skill in another legend.
inline uint16_t RetrievedRevenantSharedPalette(uint32_t id){
    constexpr std::array<uint32_t,5> reported={77043,77243,77291,76805,76968};
    const auto it=std::find(reported.begin(),reported.end(),id);
    return it==reported.end()?0:RevenantRolePalettes[static_cast<size_t>(it-reported.begin())];
}
template<class Bar,class Resolve> RetrievedSkillProjection ProjectRetrievedSkillBar(
    const Bar& bar,bool revenant,uint32_t legend,int env,Resolve resolve){
    RetrievedSkillProjection result;
    result.slots=DisplayBar(bar,bar.empty_slots);
    if(!revenant)return result;
    for(size_t i=0;i<result.slots.size();++i){
        auto& slot=result.slots[i];
        const auto palette=RetrievedRevenantSharedPalette(slot.id);
        if(!palette)continue; // do not rewrite unrelated or unknown IDs
        result.sharedPalettes[i]=palette;
        const auto id=RevenantSharedRole(palette,static_cast<int>(i))>=0&&legend?
            resolve(palette,legend,env,static_cast<int>(i)):0u;
        slot={id,id?SlotEvidence::Recorded:SlotEvidence::Unresolved};
    }
    return result;
}
// The fixed native packet cannot distinguish an omitted selection from
// a recorded empty position. Only retrieved-source regeneration needs
// this guard; original wire packets and authored saved builds retain their
// existing independent semantics.
template<class Build> std::string RetrievedSpecializationLinkFailure(const Build& build){
    for(size_t i=0;i<3;++i){
        const auto& line=build.specializations[i];
        const auto label="Specialization line "+std::to_string(i+1);
        if(!line.spec_id){
            if(!line.explicitly_empty)return label+" is not recorded.";
            continue;
        }
        for(size_t tier=0;tier<3;++tier)
            if(!line.traits[tier]&&!(line.empty_traits&(1u<<tier)))
                return label+", trait "+std::to_string(tier+1)+" is not recorded.";
    }
    return {};
}
inline std::string RetrievedSkillLinkFailure(const RetrievedSkillProjection& projection,bool aquatic){
    for(size_t i=0;i<projection.slots.size();++i){
        const auto evidence=projection.slots[i].evidence;
        if(evidence==SlotEvidence::Unrecorded||evidence==SlotEvidence::Unresolved)
            return std::string(aquatic?"Aquatic ":"Terrestrial ")+SlotLabel(i)+
                (evidence==SlotEvidence::Unrecorded?" selection is not recorded.":" selection is unresolved.");
    }
    return {};
}
// The existing saved base and skill components serialize zero-valued
// coordinates without an independent presence bit. Block capture of an
// incomplete owning component, rather than clearing an unrecorded slot.
// Raw positive Revenant role evidence remains capturable and is resolved
// by the existing captured-palette owner; only link regeneration is strict.
template<class Build> std::string RetrievedBuildCaptureFailure(const Build& build,bool base,bool skills){
    if(base){
        const auto failure=RetrievedSpecializationLinkFailure(build);
        if(!failure.empty())return failure;
    }
    if(skills)for(bool aquatic:{false,true}){
        const auto& bar=aquatic?build.aquatic_skills:build.terrestrial_skills;
        RetrievedSkillProjection projection;projection.slots=DisplayBar(bar,bar.empty_slots);
        const auto failure=RetrievedSkillLinkFailure(projection,aquatic);
        if(!failure.empty())return failure;
    }
    return {};
}
inline bool RetrievedCompanionsComplete(const CompanionProjection& slots){
    return slots.recorded==15u&&!slots.unresolved;
}
template<class Bar> void ApplyDisplaySlots(Bar& bar,const std::array<DisplaySlot,5>& slots){
    bar.heal=slots[0].id;
    for(size_t i=0;i<3;++i)bar.utilities[i]=slots[i+1].id;
    bar.elite=slots[4].id;
    bar.empty_slots=0;
    for(unsigned i=0;i<slots.size();++i)
        if(slots[i].evidence==SlotEvidence::Empty)bar.empty_slots|=static_cast<uint8_t>(1u<<i);
}
template<class Bar> void ApplyRetrievedSkillProjection(Bar& bar,const RetrievedSkillProjection& projection){
    ApplyDisplaySlots(bar,projection.slots);
}
// Optional aquatic coverage follows recorded selections, including unresolved
// nonzero palette evidence, not an empty or retired row.
// Request only exact recorded IDs; unresolved palette evidence is not a skill ID.
template<size_t N> inline std::vector<uint32_t> RecordedSkillIds(const std::array<DisplaySlot,N>& slots) {
    std::vector<uint32_t> ids;
    for(const auto& slot:slots)if(slot.evidence==SlotEvidence::Recorded&&slot.id)ids.push_back(slot.id);
    std::sort(ids.begin(),ids.end());
    ids.erase(std::unique(ids.begin(),ids.end()),ids.end());
    return ids;
}
DisplaySlot JsonDisplaySlot(const nlohmann::json& value,uint32_t maximum=std::numeric_limits<uint32_t>::max());
// Raw coordinate payloads can explicitly encode zero; legacy saved numeric
// defaults alone do not prove empty evidence. Both use one bounded parser.
std::array<DisplaySlot,5> JsonDisplayBar(const nlohmann::json& bar,bool requireEmptyEvidence=false);
// Native saved selections carry independent empty evidence. Legacy numeric
// zero alone is not an observed empty selection at the typed boundary.
nlohmann::json EncodeSavedSpecLine(const SpecLine& line);
SpecLine DecodeSavedSpecLine(const nlohmann::json& line);
nlohmann::json EncodeSavedSkillBar(const SkillBar& bar);
SkillBar DecodeSavedSkillBar(const nlohmann::json& bar);
// ArenaNet explicitly reports empty selections using null or numeric zero.
// Missing members and invalid values remain unrecorded.
SpecLine DecodeRetrievedSpecLine(const nlohmann::json& line);
SkillBar DecodeRetrievedSkillBar(const nlohmann::json& bar);
bool SetTrait(SpecLine& line,int tier,int value);
// Keep the typed skill bar authoritative. Raw wire evidence only describes
// the original slot; explicit replacement retires it even for zero -> zero.
inline bool RetainedPaletteRow(const std::array<uint32_t,5>& row){
    return row!=std::array<uint32_t,5>{};
}
inline bool HasPaletteBarEvidence(const std::optional<RevenantActivePaletteEvidence>& evidence,bool aquatic){
    if(!evidence)return false;
    const auto first=evidence->begin()+(aquatic?5:0);
    return std::any_of(first,first+5,RetainedPaletteRow);
}
DisplaySlot WithPaletteEvidence(DisplaySlot slot,const std::optional<RevenantActivePaletteEvidence>& evidence,bool aquatic,size_t index,bool typedBar=true);
inline std::array<DisplaySlot,5> WithPaletteBar(std::array<DisplaySlot,5> slots,
    const std::optional<RevenantActivePaletteEvidence>& evidence,bool aquatic,bool typedBar=true){
    for(size_t i=0;i<slots.size();++i)slots[i]=WithPaletteEvidence(slots[i],evidence,aquatic,i,typedBar);
    return slots;
}
std::array<DisplaySlot,5> JsonPaletteDisplayBar(const nlohmann::json& bar,
    const std::optional<RevenantActivePaletteEvidence>& evidence,bool aquatic,bool requireEmptyEvidence=false);
std::optional<RevenantActivePaletteEvidence> ReadPaletteEvidence(const nlohmann::json& data);
std::optional<InactiveLegendContext> ParseInactiveLegendContext(const nlohmann::json& rows);
std::optional<InactiveLegendContext> ReadInactiveLegendContext(const nlohmann::json& data);
std::optional<InactiveLegendPalettes> ReadInactivePalettes(const nlohmann::json& data);
template<class Resolve> std::array<DisplaySlot,3> InactiveUtilityDisplay(
    const InactiveLegendPalettes& values,const LegendPaletteContext& context,size_t env,Resolve resolve){
    std::array<DisplaySlot,3> slots{};
    if(!KnownLegendPaletteContext(context))return slots;
    for(size_t i=0;i<3;++i){
        const auto palette=values[env*3+i];
        const auto id=palette?resolve(palette,context[1],static_cast<int>(env),static_cast<int>(i+1)):0u;
        slots[i]={id,id?SlotEvidence::Recorded:palette?SlotEvidence::Unresolved:SlotEvidence::Empty};
    }
    return slots;
}
bool RetirePaletteEdits(std::optional<RevenantActivePaletteEvidence>& evidence,bool aquatic,
    const std::array<DisplaySlot,5>& before,const std::array<DisplaySlot,5>& after,uint8_t explicitSlots=0);
template<class Bar> bool SetSlotWithPaletteEvidence(Bar& bar,
    std::optional<RevenantActivePaletteEvidence>& evidence,bool aquatic,int slot,uint32_t next);
// A present but unrepresentable selection is neither empty nor omitted.
// Transient reference selection evidence. Not serialized into a build,
// component, or share packet. Only a successful draft rebase records it.
uint8_t RecordedCompanionSlots(const nlohmann::json& array,uint32_t maximum);
// Keep trailing and unrepresentable source values until explicitly replaced.
void SetCompanionPayloadSlot(nlohmann::json& payload,std::size_t i,uint32_t id);
nlohmann::json OverlayCompanionSlots(const nlohmann::json& original,const std::array<uint32_t,4>& values,uint32_t maximum);
// Existing typed character-cache legend columns store strings. An internal
// control-prefixed marker (invalid as an API identifier) distinguishes a
// newly observed explicit null from old empty-string defaults without
// migrating the rebuildable cache. It is never exposed in the Library.
inline constexpr const char* CachedEmptyLegend="\x01" "AE_EMPTY_LEGEND";
struct RetrievedLegendSlot {std::string identifier;bool explicitlyEmpty=false;};
RetrievedLegendSlot ReadRetrievedLegendSlot(const nlohmann::json& value,bool cached);
inline std::string EncodeCachedLegendSlot(const std::string& identifier,bool explicitlyEmpty){
    return explicitlyEmpty&&identifier.empty()?std::string(CachedEmptyLegend):identifier;
}
// Build a sparse payload from retrieved evidence. Unknown interior
// slots remain null; nonempty unmapped native legend identifiers are preserved
// verbatim as unresolved strings, not manufactured numeric protocol codes.
template<class Json,class LegendCode> Json CaptureCompanionPayload(
    const std::array<uint32_t,4>& pets,const std::array<std::string,4>& legends,
    bool legend,LegendCode code,uint8_t legendEmpty=0,uint8_t petEmpty=0){
    Json result=Json::array();
    for(size_t i=0;i<4;++i){
        if(legend){
            if(legends[i].empty()){
                if(legendEmpty&(1u<<i))SetCompanionPayloadSlot(result,i,0);
                continue;
            }
            const auto id=code(legends[i]);
            if(id)SetCompanionPayloadSlot(result,i,id);
            else{
                while(result.size()<=i)result.push_back(nullptr);
                result[i]=legends[i];
            }
        }else if(pets[i]||(petEmpty&(1u<<i)))SetCompanionPayloadSlot(result,i,pets[i]);
    }
    return result;
}
// Configured legend pair identity is independent of the provider's
// observed order. Align comparison only, never associated skill bars.
template<class Canonical>
CompanionProjection AlignConfiguredLegendPair(const CompanionProjection& expected,
    const CompanionProjection& observed,size_t env,Canonical canonical){
    if(env>=2)return observed;
    const size_t first=env*2;
    CompanionProjection result=observed;
    for(size_t i=first;i<first+2;++i){
        result.values[i]=0;result.recorded&=static_cast<uint8_t>(~(1u<<i));
        result.unresolved&=static_cast<uint8_t>(~(1u<<i));
    }
    const auto known=[&](const CompanionProjection& p,size_t i){
        return p.Known(i)&&!p.Unresolved(i)&&(!p.values[i]||canonical(p.values[i]));
    };
    std::array<bool,2> used{},assigned{};
    for(size_t i=0;i<2;++i)for(size_t j=0;j<2;++j)
        if(!assigned[i]&&!used[j]&&known(expected,first+i)&&known(observed,first+j)&&
            canonical(expected.values[first+i])==canonical(observed.values[first+j])){
            result.Set(first+i,observed.values[first+j]);assigned[i]=used[j]=true;
        }
    // A missing counterpart cannot prove a requested identity absent.
    if(known(observed,first)&&known(observed,first+1))
        for(size_t i=0;i<2;++i)for(size_t j=0;j<2;++j)
            if(!assigned[i]&&!used[j]){
                result.Set(first+i,observed.values[first+j]);assigned[i]=used[j]=true;
            }
    return result;
}
// The GW2 wire format has no missing-slot marker. Reject a partially
// recorded pair or unresolved selection instead of manufacturing an empty.
// Entirely unrecorded environments retain the existing optional wire default.
bool CompanionPairsRepresentable(const CompanionProjection& slots);
inline const char* CompanionMissingLabel(const CompanionProjection& slots,std::size_t i) {
    return slots.Unresolved(i)?"Unresolved selection":slots.Known(i)?"Empty":"Not recorded";
}
// A duplicate is verified incompatible; different positive identities alone
// cannot verify specialization or habitat eligibility.
enum class PairContext { Unknown, Incompatible };
template<class Canonical> PairContext CompanionPairContext(const CompanionProjection& slots,std::size_t env,Canonical canonical) {
    if(env>=2)return PairContext::Unknown;
    const auto a=slots.values[env*2],b=slots.values[env*2+1];
    if(a&&b&&canonical(a)==canonical(b))return PairContext::Incompatible;
    return PairContext::Unknown;
}
// Specialization compatibility is independent of habitat and stance order.
// Canonical native wire codes, not guessed from display names or API suffixes.
// Documented build template codes and profession specialization mechanics.
const char* LegendRequiredElite(uint32_t canonicalCode);
// Empty string is a verified non-elite specialization; nullopt is unknown.
ContextVerdict LegendSpecialization(uint32_t canonicalCode,const EliteContext& context);
bool LegendChoiceAllowed(uint32_t canonicalCode,const std::vector<EliteContext>& contexts);
// Core pairs are profession-wide. Both environments contribute to the
// requirement; unresolved evidence must not be certified as ownership.
struct LegendQualification {
    EliteContext required;
    bool conflict=false;
};
template<class Canonical> LegendQualification QualifyLegends(const CompanionProjection& slots,Canonical canonical){
    LegendQualification result;
    std::string elite;
    bool positive=false,unknown=slots.unresolved!=0;
    for(size_t env=0;env<2;++env){
        const auto first=env*2;
        if(slots.Known(first)!=slots.Known(first+1))unknown=true;
        if(CompanionPairContext(slots,env,canonical)==PairContext::Incompatible)result.conflict=true;
    }
    for(const auto value:slots.values){
        if(!value)continue;
        positive=true;
        const auto code=canonical(value);
        if(code<1||code>8){unknown=true;continue;}
        if(const auto* required=LegendRequiredElite(code)){
            if(!elite.empty()&&elite!=required)result.conflict=true;
            else elite=required;
        }
    }
    if(positive&&!unknown&&!result.conflict)result.required=elite;
    return result;
}
template<class Canonical> bool LegendSlotChoiceAllowed(const CompanionProjection& slots,size_t index,uint32_t next,
    const std::vector<EliteContext>& contexts,Canonical canonical){
    if(index>=slots.values.size())return false;
    const auto code=canonical(next);
    if(!LegendChoiceAllowed(code,contexts))return false;
    if(!code)return true;
    if(canonical(slots.values[index^1u])==code)return false;
    if(const auto* required=LegendRequiredElite(code))
        for(size_t i=0;i<slots.values.size();++i)if(i!=index){
            const auto* existing=LegendRequiredElite(canonical(slots.values[i]));
            if(existing&&std::string(required)!=existing)return false;
        }
    return true;
}
inline ContextVerdict SkillSpecialization(uint32_t required,std::optional<uint32_t> selected) {
    if(!required||!selected)return ContextVerdict::Unknown;
    return required==*selected?ContextVerdict::Compatible:ContextVerdict::Incompatible;
}
// A core or elite conclusion requires all three known specialization records
// and valid placement. An imported earlier elite or duplicate is anomalous;
// do not invent a compatible context or reject an existing choice.
template<class Lookup> EliteContext ResolveEliteContext(const std::array<uint32_t,3>& ids,Lookup lookup){
    if(!ids[0]||!ids[1]||!ids[2]||ids[0]==ids[1]||ids[0]==ids[2]||ids[1]==ids[2])return std::nullopt;
    for(size_t i=0;i<ids.size();++i){
        auto spec=lookup(ids[i]);
        if(!spec||(i<2&&!spec->empty()))return std::nullopt;
        if(i==2)return spec;
    }
    return std::nullopt;
}
// The ID form shares the existing placement/evidence rules. Zero is a
// verified core context, not a missing specialization.
template<class Lookup> std::optional<uint32_t> ResolveEliteId(const std::array<uint32_t,3>& ids,Lookup lookup){
    const auto context=ResolveEliteContext(ids,lookup);
    if(!context)return std::nullopt;
    return context->empty()?0u:ids[2];
}
inline std::vector<uint32_t> EligibleEliteIds(std::optional<uint32_t> id){
    return id&&*id?std::vector<uint32_t>{*id}:std::vector<uint32_t>{};
}
uint32_t ThirdSpecialization(const nlohmann::json& raw);
// Context archive: active projection remains the existing typed skill bars.
// The archive is original contextual evidence owned exclusively by Stances.
// No inferred utility order or wire values are produced on a transition.
// The first bar retains its established flat representation. The second
// is independent typed configuration, never an inactive wire-palette block.
inline const char* StanceBarKey(size_t env,size_t position){
    return position?(env?"rev_second_aquatic_skills":"rev_second_skills"):(env?"aquatic_skills":"skills");
}
std::optional<LegendPaletteContext> ManualSecondStanceContext(const nlohmann::json& bar);
bool HasManualSecondStance(const nlohmann::json& data);
nlohmann::json StancePayload(const nlohmann::json& data);
unsigned UnresolvedStanceEnvironments(const nlohmann::json& data);
nlohmann::json StancePairContext(const nlohmann::json& pairs,size_t env,uint32_t third);
bool ValidStanceArchive(const nlohmann::json& data);
// Preserve core choices and retire only positively incompatible elite
// selections. The original pair and bar are archived by the transition.
template<class Json,class Canonical> Json ReconcileStanceChoices(Json pairs,const EliteContext& elite,Canonical canonical){
    if(!elite||!pairs.is_array())return pairs;
    const auto slots=JsonCompanionSlots(pairs,255);
    for(size_t i=0;i<slots.values.size();++i)
        if(slots.values[i]&&LegendSpecialization(canonical(slots.values[i]),elite)==ContextVerdict::Incompatible)
            SetCompanionPayloadSlot(pairs,i,0);
    return pairs;
}
// Archive only the environment whose exact pair or third specialization
// changes; the other environment is untouched. An unresolved intermediate
// context has no configuration to archive. Restore only an exact prior key.
bool TransitionStanceContext(nlohmann::json& data,const nlohmann::json& nextPairs,uint32_t previousThird,uint32_t nextThird);
// Apply the exact Stances payload to the transient editor/guide projection.
// The typed fields and original sparse arrays are a single projection of
// the payload, not independent persistent owners.
template<class Build,class Json> void ApplyStancePayload(Build& build,const Json& payload){
    for(size_t env=0;env<2;++env){
        auto& bar=env?build.aquatic_skills:build.terrestrial_skills;
        ApplyDisplaySlots(bar,JsonDisplayBar(payload.value(StanceBarKey(env,0),Json::object()),true));
    }
    build.legends_source_slots=payload.value("legend_codes",Json());
    build.legends_recorded=build.legends_source_slots.is_array();
    const auto pair=JsonCompanionSlots(build.legends_source_slots,255);
    for(size_t i=0;i<4;++i)build.legend_codes[i]=static_cast<uint8_t>(pair.values[i]);
    build.rev_active_palettes=ReadPaletteEvidence(payload);
    build.inactive_rev_skills=ReadInactivePalettes(payload);
    build.rev_inactive_context=ReadInactiveLegendContext(payload);
    build.rev_stance_source=payload;
}
// Recorded utility permutations preserve exact palette bytes and their source
// context. The resolver must positively identify the same skill in its new
// physical slot; never infer a default order or edit heal/elite membership.
// The existing resolver is not pair-aware for Alliance/Entity variants.
// Shared complete-bar qualification for either selected stance position.
// Manual qualification does not create captured wire evidence. Exceptional
// partner-dependent variants remain conservative until pair-aware resolution.
bool QualifiedStanceBar(const nlohmann::json& data,size_t env,size_t position,
    const std::array<uint32_t,5>& ids,const StanceUtilityResolver& resolve,
    const StanceCanonical& canonical,const StanceUtilityReverse& reverse,uint32_t ownerThird);
// An explicit new bar is typed configuration, not recorded wire evidence.
bool ConfigureActiveStanceBar(nlohmann::json& data,size_t env,const std::array<uint32_t,5>& ids,
    const StanceUtilityResolver& resolve,const StanceCanonical& canonical,const StanceUtilityReverse& reverse,
    uint32_t ownerThird);
// An independently chosen second bar has exact owner context and five
// typed IDs. Original native evidence is neither required nor synthesized.
bool ConfigureStanceBar(nlohmann::json& data,size_t env,size_t position,const std::array<uint32_t,5>& ids,
    const StanceUtilityResolver& resolve,const StanceCanonical& canonical,const StanceUtilityReverse& reverse,uint32_t ownerThird);
// Derived link projection uses temporary palettes only. The saved typed
// bar and the original native inactive fields are not modified.
bool ProjectManualSecondStancePalettes(const nlohmann::json& data,uint32_t third,
    const StanceUtilityResolver& resolve,const StanceCanonical& canonical,const StanceUtilityReverse& reverse,
    std::optional<InactiveLegendPalettes>& palettes,std::optional<InactiveLegendContext>& provenance);
std::optional<LegendPaletteContext> ReorderRecordedStanceUtilities(
    nlohmann::json& data,size_t env,bool inactive,const std::array<size_t,3>& order,
    const StanceUtilityResolver& resolve,const StanceCanonical& canonical,
    const StanceUtilityReverse& reverse={},std::optional<uint32_t> ownerThird=std::nullopt);
// Recognize only exact permutations of the four independent utility groups.
// Other fields, including original heal/elite and all unrelated wire rows,
// must remain byte-equivalent. Used by final graph admission as well as UI.
bool RecordedStanceUtilityPermutation(const nlohmann::json& before,const nlohmann::json& after,
    const StanceUtilityResolver& resolve,const StanceCanonical& canonical,
    std::vector<LegendPaletteContext>& contexts,const StanceUtilityReverse& reverse={},
    std::optional<uint32_t> ownerThird=std::nullopt);
// Replay explicit new active bars and exact utility permutations together.
// Existing bars may only permute verified utilities. Unrelated evidence is
// compared exactly, and every reordered group must match the final owner.
bool ReplayNewStanceBars(nlohmann::json& expected,const nlohmann::json& edited,const StanceUtilityResolver& resolve,
    const StanceCanonical& canonical,const StanceUtilityReverse& reverse,uint32_t third,bool transitioned=false);
// Reconstruct a changed archived environment from the durable source.
// Only the existing transition/configuration/permutation operations may
// produce the desired row. Native bytes must come from that source, never
// from the proposed archive; an intermediate manual bar has no wire evidence.
using StanceArchiveEliteLookup=std::function<EliteContext(uint32_t)>;
bool ReplayArchivedStanceRow(const nlohmann::json& source,const nlohmann::json& row,uint32_t oldThird,
    const StanceArchiveEliteLookup& eliteLookup,const StanceUtilityResolver& resolve,
    const StanceCanonical& canonical,const StanceUtilityReverse& reverse);
// A final draft can include configurations made in contexts that were
// visited and left before Save. Keep the direct replay as the fast path;
// independently prove each new/modified archived row and preserve all
// remaining rows that a direct transition would retain. Then replay the
// final bar using the same positive qualification as a single transition.
bool ReplayStanceDraftTransitions(nlohmann::json& expected,const nlohmann::json& source,const nlohmann::json& edited,
    const StanceUtilityResolver& resolve,const StanceCanonical& canonical,const StanceUtilityReverse& reverse,
    uint32_t oldThird,uint32_t newThird,bool contextChanged,const StanceArchiveEliteLookup& eliteLookup);
// Use exact native context, not display aliases or inferred legend order.
// The same verdict is consumed by warnings and assignment admission.
struct RecordedPaletteContextIssue {
    bool aquatic=false,inactive=false;
    InactiveContextVerdict verdict=InactiveContextVerdict::Unknown;
};
std::vector<RecordedPaletteContextIssue> RecordedPaletteContextIssues(
    const nlohmann::json& skills,const nlohmann::json& legends,uint32_t third);
// Only saved evidence is qualified here. An inactive source does not
// invalidate an independently recorded first-position configuration.
struct SavedStanceBarProjection {
    SavedStanceBarState state=SavedStanceBarState::Missing;
    std::array<DisplaySlot,5> slots{};
    bool nativeEvidence=false;
};
SavedStanceBarProjection ProjectSavedStanceBar(const nlohmann::json& data,uint32_t third,size_t env,size_t position);
// Optional saved environments remain visible for explicit empty slots,
// unresolved selections and archived evidence. Editing and authenticated
// live rendering retain their separate unconditional environment policy.
bool SavedStanceEnvironmentVisible(const nlohmann::json& data,const CompanionProjection& slots,size_t env);
bool HasDifferentRecordedPaletteContext(const nlohmann::json& skills,const nlohmann::json& legends,uint32_t third);
inline std::string LegendContextWarning(uint32_t canonicalCode,const EliteContext& context) {
    if(LegendSpecialization(canonicalCode,context)!=ContextVerdict::Incompatible)return {};
    return std::string("Legend requires ")+LegendRequiredElite(canonicalCode);
}
std::vector<std::string> RevenantContextWarnings(const nlohmann::json& raw,
    const EliteContext& elite,std::optional<uint32_t> selectedElite,
    const std::function<uint32_t(uint32_t)>& canonical,
    const std::function<std::optional<uint32_t>(uint32_t)>& requiredElite,
    const std::function<std::optional<bool>(uint32_t)>& noUnderwater);
// One width policy for read-only bars, editable bars and catalog strips.
int IconColumns(float available,float size,float spacing,int maximum);

inline bool EnvironmentChoiceAllowed(bool aquatic,std::optional<bool> noUnderwater) {
    return !aquatic||!noUnderwater.value_or(false);
}
// New ordinary selections require positive cached eligibility. Revenant
// is legend-driven and must not use this generic mutation policy.
bool OrdinarySkillChoiceAllowed(const std::string& profession,const std::string& role,
    const std::vector<uint32_t>& specializations,bool aquatic,uint32_t id,
    const std::string& skillRole,const std::vector<std::string>& skillProfessions,
    uint32_t requiredElite,std::optional<bool> noUnderwater);
// A context transition must distinguish incompatible recorded selections
// from temporarily unavailable metadata. New choices stay strict.
ContextVerdict OrdinarySkillContextVerdict(const std::string& profession,const std::string& role,
    std::optional<uint32_t> selectedElite,bool aquatic,uint32_t id,
    const std::string& skillRole,const std::vector<std::string>& skillProfessions,
    uint32_t requiredElite,std::optional<bool> noUnderwater);
template<class Ids> bool SpecializationChoiceAllowed(const Ids& ids,int slot,uint32_t next,bool elite) {
    if(slot<0||slot>=3||(elite&&slot!=2))return false;
    if(next)for(int i=0;i<3;++i)if(i!=slot&&ids[i]==next)return false;
    return true;
}
// Only the other slot of the same environment participates in duplicate
// validation. The caller never mirrors or mutates the other pair.
inline bool PairChoiceAllowed(uint32_t other,uint32_t next) {
    return !next||other!=next;
}
template<class Value> bool SetPairChoice(Value& current,uint32_t other,uint32_t next) {
    if(!PairChoiceAllowed(other,next)||current==next)return false;
    current=next;return true;
}
inline bool TraitSelectionMatches(int value,uint32_t id,int row){
    return value<0?(value>=-3&&value==-(row+1)):(static_cast<uint32_t>(value)==id);
}
// API/saved trait identities are not native chat-link positions. Only saved
// imports may supply an explicitly retained negative wire-choice placeholder.
inline std::optional<int> BuildTraitChoice(int tier,int traitId,
    const std::vector<uint32_t>* majorTraits,bool allowImportedChoice=false){
    if(tier<0||tier>2)return std::nullopt;
    if(!traitId)return 0;
    if(traitId<0)return allowImportedChoice&&traitId>=-3?std::optional<int>(-traitId):std::nullopt;
    if(majorTraits&&majorTraits->size()>=9)
        for(int row=0;row<3;++row)
            if(TraitSelectionMatches(traitId,(*majorTraits)[tier*3+row],row))return row+1;
    return std::nullopt;
}
template<class IsElite> std::array<uint32_t,3> PlanSpecializationSelection(
    std::array<uint32_t,3> ids,int slot,uint32_t next,IsElite elite){
    if(slot<0||slot>=3||ids[slot]==next||!SpecializationChoiceAllowed(ids,slot,next,next&&elite(next)))return ids;
    if(next&&elite(next))for(int i=0;i<3;++i)if(i!=slot&&ids[i]&&elite(ids[i]))ids[i]=0;
    ids[slot]=next;return ids;
}
template<class Lines,class IsElite> bool SetSpecialization(Lines& lines,int slot,uint32_t next,IsElite elite){
    std::array<uint32_t,3> before{};
    for(int i=0;i<3;++i)before[i]=lines[i].spec_id;
    const auto after=PlanSpecializationSelection(before,slot,next,elite);
    bool changed=before!=after;
    for(int i=0;i<3;++i)if(before[i]!=after[i]){
        lines[i]={};lines[i].spec_id=after[i];
        if constexpr(std::is_same_v<std::decay_t<decltype(lines[i])>,SpecLine>){
            lines[i].explicitly_empty=!after[i];
            lines[i].empty_traits=after[i]?7:0;
        }
    }
    if constexpr(std::is_same_v<std::decay_t<decltype(lines[0])>,SpecLine>){
        if(slot>=0&&slot<3&&!next&&!after[slot]&&!lines[slot].explicitly_empty){
            lines[slot]={};lines[slot].explicitly_empty=true;changed=true;
        }
    }
    return changed;
}
template<class Line,class Json> std::array<Line,3> JsonSpecializationLines(const Json& data){
    std::array<Line,3> result{};
    if(!data.is_object()||!data.contains("specializations")||!data.at("specializations").is_array())return result;
    const auto& lines=data.at("specializations");
    for(size_t i=0;i<3&&i<lines.size();++i){
        if(!lines[i].is_object())continue;
        if constexpr(std::is_same_v<Line,SpecLine>){
            result[i]=DecodeSavedSpecLine(lines[i]);continue;
        }
        if(lines[i].contains("id"))result[i].spec_id=JsonDisplaySlot(lines[i].at("id")).id;
        if(lines[i].contains("traits")&&lines[i].at("traits").is_array()){
            const auto& traits=lines[i].at("traits");
            for(size_t t=0;t<3&&t<traits.size();++t)
                if(traits[t].is_number_integer()&&traits[t]>=std::numeric_limits<int>::min()&&traits[t]<=std::numeric_limits<int>::max())
                    result[i].traits[t]=traits[t].template get<int>();
        }
    }
    return result;
}
template<class Json,class IsElite> bool SetJsonSpecialization(Json& data,int slot,uint32_t next,IsElite elite){
    if(slot<0||slot>=3||!data.is_object()||(data.contains("specializations")&&!data.at("specializations").is_array()))return false;
    Json lines=data.value("specializations",Json::array());
    std::array<uint32_t,3> before{};
    for(size_t i=0;i<before.size()&&i<lines.size();++i)
        if(lines[i].is_object()&&lines[i].contains("id"))before[i]=JsonDisplaySlot(lines[i].at("id")).id;
    auto after=PlanSpecializationSelection(before,slot,next,elite);
    const bool markEmpty=!next&&!after[slot]&&
        (lines.size()<=static_cast<size_t>(slot)||!lines[slot].is_object()||
         !lines[slot].contains("explicitly_empty")||lines[slot].at("explicitly_empty")!=true);
    if(before==after&&!markEmpty)return false;
    for(int i=0;i<3;++i)if(before[i]!=after[i]||(i==slot&&markEmpty)){
        while(lines.size()<=static_cast<size_t>(i))lines.push_back(Json::object());
        if(!lines[i].is_object())return false;
        auto& line=lines[i];
        if(line.contains("traits")&&!line.at("traits").is_array())return false;
        line["id"]=after[i];
        auto traits=line.value("traits",Json::array());
        while(traits.size()<3)traits.push_back(0);
        for(int t=0;t<3;++t)traits[t]=0;
        line["traits"]=std::move(traits);
        line["explicitly_empty"]=!after[i];
        line["empty_traits"]=after[i]?7:0;
    }
    data["specializations"]=std::move(lines);return true;
}
bool SetJsonTrait(nlohmann::json& data,int slot,int tier,int value);

// A selection carries its own evidence. Moving an existing utility into a
// different physical position transfers the replaced position's known
// selection (or lack of one), rather than treating every zero as a clear.
// Unresolved native palettes are position-bound; explicit replacement retires
// them, but does not establish an empty selection at the displaced position.
struct SkillSlotEdit {
    std::array<DisplaySlot,5> slots{};
    uint8_t touched=0;
};
inline SkillSlotEdit PlanSkillSlotEdit(const std::array<DisplaySlot,5>& before,
    const std::array<DisplaySlot,5>& displayed,int slot,uint32_t next){
    SkillSlotEdit edit{before,0};
    if(slot<0||slot>=5)return edit;
    const auto selected=SlotDisplay(next,true);
    if(before[slot].id==next&&before[slot].evidence==selected.evidence&&
       displayed[slot].evidence==selected.evidence)return edit;
    edit.slots[slot]=selected;
    edit.touched=static_cast<uint8_t>(1u<<slot);
    if(next&&slot>=1&&slot<=3){
        const auto displaced=SlotDisplay(before[slot].id,displayed[slot].evidence==SlotEvidence::Empty);
        for(int i=1;i<=3;++i)if(i!=slot&&before[i].id==next){
            edit.slots[i]=displaced;
            edit.touched|=static_cast<uint8_t>(1u<<i);
        }
    }
    return edit;
}
inline uint8_t EditedSkillEmptyMask(uint8_t mask,const SkillSlotEdit& edit){
    for(unsigned i=0;i<edit.slots.size();++i)if(edit.touched&(1u<<i)){
        const auto bit=static_cast<uint8_t>(1u<<i);
        if(edit.slots[i].evidence==SlotEvidence::Empty)mask|=bit;
        else mask&=static_cast<uint8_t>(~bit);
    }
    return mask;
}
template<class Bar> std::array<DisplaySlot,5> EditableSkillSlots(const Bar& bar){
    if constexpr(std::is_same_v<std::decay_t<Bar>,SkillBar>)return DisplayBar(bar,bar.empty_slots);
    else return DisplayBar(bar);
}
template<class Utilities> bool SetUtility(Utilities& u,int index,uint32_t next) {
    if(index<0||index>=3)return false;
    std::array<DisplaySlot,5> before{};
    for(int i=0;i<3;++i)before[i+1]=SlotDisplay(static_cast<uint32_t>(u[i]));
    const auto edit=PlanSkillSlotEdit(before,before,index+1,next);
    bool changed=false;
    for(int i=0;i<3;++i)if((edit.touched&(1u<<(i+1)))&&before[i+1].id!=edit.slots[i+1].id){
        u[i]=edit.slots[i+1].id;changed=true;
    }
    return changed;
}
template<class Bar> bool ApplySkillSlotEdit(Bar& bar,const SkillSlotEdit& edit){
    bool changed=false;
    for(int i=0;i<5;++i)if(edit.touched&(1u<<i)){
        auto& field=i==0?bar.heal:i==4?bar.elite:bar.utilities[i-1];
        if(field!=edit.slots[i].id){field=edit.slots[i].id;changed=true;}
    }
    if constexpr(std::is_same_v<std::decay_t<Bar>,SkillBar>){
        const auto mask=EditedSkillEmptyMask(bar.empty_slots,edit);
        changed|=mask!=bar.empty_slots;
        bar.empty_slots=mask;
    }
    return changed;
}
template<class Bar> bool SetSlot(Bar& bar,int slot,uint32_t next){
    const auto before=EditableSkillSlots(bar);
    return ApplySkillSlotEdit(bar,PlanSkillSlotEdit(before,before,slot,next));
}
// An automatic removal is permitted only for a positively identified
// incompatible selection. Its removal establishes a vacant draft slot;
// it must never turn an already unrecorded coordinate into a requirement.
template<class Bar> bool PruneRecordedSkill(Bar& bar,int slot,uint32_t expected){
    if(slot<0||slot>=5||!expected||EditableSkillSlots(bar)[slot].id!=expected)return false;
    return SetSlot(bar,slot,0);
}
// The editor owns transient automatic-clearing evidence, never persisted
// component data. Manual changes (including utility swaps) retire only the
// affected marks. Matching the original recorded ID prevents an automatic
// clear of a manually chosen replacement from masquerading as a source edit.
struct DraftSkillPruning {
    std::array<std::array<uint32_t,5>,2> removed{},pending{};
    bool HasPending()const{
        for(const auto& bar:pending)for(auto id:bar)if(id)return true;
        return false;
    }
    void RecordAutomatic(bool aquatic,const std::array<DisplaySlot,5>& before,
        const std::array<DisplaySlot,5>& after){
        auto& marks=removed[aquatic?1:0];
        for(size_t i=0;i<marks.size();++i)
            if(before[i].id&&!after[i].id)marks[i]=before[i].id;
    }
    void RecordManual(bool aquatic,const std::array<DisplaySlot,5>& before,
        const std::array<DisplaySlot,5>& after){
        auto& marks=removed[aquatic?1:0];
        for(size_t i=0;i<marks.size();++i)
            if(before[i].id!=after[i].id){marks[i]=0;pending[aquatic?1:0][i]=0;}
    }
    template<class Bar> void ApplyToBaseline(Bar& bar,bool aquatic)const{
        const auto slots=DisplayBar(bar);
        const auto& marks=removed[aquatic?1:0];
        for(size_t i=0;i<marks.size();++i)
            if(marks[i]&&slots[i].id==marks[i])PruneRecordedSkill(bar,static_cast<int>(i),marks[i]);
    }
};
// Only original pending physical slot IDs may be rechecked when metadata
// becomes available. Retire a mark on positive evidence or an intervening
// edit; never prune unrelated historical selections.
template<class Bar,class Requirement> unsigned ResolvePendingEliteSkills(Bar& bar,
    std::optional<uint32_t> after,Requirement requirement,std::array<uint32_t,5>& pending){
    const auto slots=DisplayBar(bar);
    unsigned cleared=0;
    for(size_t i=0;i<slots.size();++i){
        if(!pending[i])continue;
        if(slots[i].id!=pending[i]){pending[i]=0;continue;}
        if(!after)continue;
        const auto required=requirement(slots[i].id);
        if(!required)continue;
        pending[i]=0;
        if(*required&&*required!=*after&&PruneRecordedSkill(bar,static_cast<int>(i),slots[i].id))++cleared;
    }
    return cleared;
}
// A deliberate context transition clears only positively incompatible
// ordinary selections. Missing metadata is not permission to discard evidence.
template<class Bar,class Requirement> unsigned ClearIncompatibleEliteSkills(Bar& bar,
    std::optional<uint32_t> before,std::optional<uint32_t> after,Requirement requirement,bool explicitReferenceChange=false,
    std::array<uint32_t,5>* pending=nullptr){
    if(!explicitReferenceChange&&before==after)return 0;
    std::array<uint32_t,5> candidates{};
    const auto slots=DisplayBar(bar);
    for(size_t i=0;i<slots.size();++i)candidates[i]=slots[i].id;
    const auto cleared=ResolvePendingEliteSkills(bar,after,requirement,candidates);
    if(pending)*pending=candidates;
    return cleared;
}
template<class Bar> bool SetSlotWithPaletteEvidence(Bar& bar,
    std::optional<RevenantActivePaletteEvidence>& evidence,bool aquatic,int slot,uint32_t next){
    if(slot<0||slot>=5)return false;
    const auto before=EditableSkillSlots(bar);
    const auto edit=PlanSkillSlotEdit(before,WithPaletteBar(before,evidence,aquatic,false),slot,next);
    const bool changed=ApplySkillSlotEdit(bar,edit);
    const bool retired=RetirePaletteEdits(evidence,aquatic,before,edit.slots,edit.touched);
    return changed||retired;
}
// Native JSON adapter: retain sparse and trailing fields; pad only on an
// explicit utility edit, and retire exactly the changed wire positions.
bool SetJsonSlotWithPaletteEvidence(nlohmann::json& data,bool aquatic,int slot,uint32_t next);
}
