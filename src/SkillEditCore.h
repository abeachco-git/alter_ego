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
#include "ChatLink.h"
namespace AlterEgo::SkillEdit {
enum class SlotEvidence { Unrecorded, Empty, Recorded, Unresolved };
struct DisplaySlot {
    uint32_t id=0;
    SlotEvidence evidence=SlotEvidence::Unrecorded;
};
inline DisplaySlot SlotDisplay(uint32_t id,bool emptyKnown=false) {
    return {id,id?SlotEvidence::Recorded:emptyKnown?SlotEvidence::Empty:SlotEvidence::Unrecorded};
}
inline const char* SlotRole(std::size_t index) {
    return index==0?"Heal":index==4?"Elite":"Utility";
}
inline const char* SlotLabel(std::size_t index) {
    static constexpr const char* labels[]={"Heal","Utility 1","Utility 2","Utility 3","Elite"};
    return index<5?labels[index]:"Skill";
}
inline const char* MissingSlotLabel(SlotEvidence evidence) {
    return evidence==SlotEvidence::Unresolved?"Unresolved selection":evidence==SlotEvidence::Empty?"Empty":"Not recorded";
}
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
struct RetrievedSkillProjection {
    std::array<DisplaySlot,5> slots{};
    std::array<uint16_t,5> sharedPalettes{};
};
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
template<class Bar> void ApplyRetrievedSkillProjection(Bar& bar,const RetrievedSkillProjection& projection){
    bar.heal=projection.slots[0].id;
    for(size_t i=0;i<3;++i)bar.utilities[i]=projection.slots[i+1].id;
    bar.elite=projection.slots[4].id;
}
// Optional aquatic coverage follows recorded selections, including unresolved
// nonzero palette evidence, not an empty or retired row.
inline bool HasSkillSelection(const std::array<DisplaySlot,5>& slots){
    return std::any_of(slots.begin(),slots.end(),[](const auto& slot){
        return slot.id||slot.evidence==SlotEvidence::Unresolved;
    });
}
// Request only exact recorded IDs; unresolved palette evidence is not a skill ID.
template<size_t N> inline std::vector<uint32_t> RecordedSkillIds(const std::array<DisplaySlot,N>& slots) {
    std::vector<uint32_t> ids;
    for(const auto& slot:slots)if(slot.evidence==SlotEvidence::Recorded&&slot.id)ids.push_back(slot.id);
    std::sort(ids.begin(),ids.end());
    ids.erase(std::unique(ids.begin(),ids.end()),ids.end());
    return ids;
}
template<class Json> DisplaySlot JsonDisplaySlot(const Json& value,uint32_t maximum=std::numeric_limits<uint32_t>::max()) {
    if(value.is_number_unsigned()){
        const auto n=value.template get<uint64_t>();
        if(n<=maximum)return SlotDisplay(static_cast<uint32_t>(n),true);
    }else if(value.is_number_integer()){
        const auto n=value.template get<int64_t>();
        if(n>=0&&static_cast<uint64_t>(n)<=maximum)return SlotDisplay(static_cast<uint32_t>(n),true);
    }
    return {};
}
template<class Json> std::array<DisplaySlot,5> JsonDisplayBar(const Json& bar) {
    std::array<DisplaySlot,5> slots{};
    if(!bar.is_object())return slots;
    if(bar.contains("heal"))slots[0]=JsonDisplaySlot(bar.at("heal"));
    if(bar.contains("elite"))slots[4]=JsonDisplaySlot(bar.at("elite"));
    if(bar.contains("utilities")&&bar.at("utilities").is_array())
        for(std::size_t i=0;i<3&&i<bar.at("utilities").size();++i)
            slots[i+1]=JsonDisplaySlot(bar.at("utilities")[i]);
    return slots;
}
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
inline DisplaySlot WithPaletteEvidence(DisplaySlot slot,const std::optional<RevenantActivePaletteEvidence>& evidence,bool aquatic,size_t index,bool typedBar=true){
    if(!evidence||index>=5||slot.id)return slot;
    const auto& row=(*evidence)[(aquatic?5:0)+index];
    // A retired all-zero row is not evidence of an omitted JSON slot.
    // Typed loadout drafts retain their existing explicit-clear presentation.
    if(!typedBar&&!RetainedPaletteRow(row))return slot;
    if(!row[1])slot.evidence=row[0]?SlotEvidence::Unresolved:SlotEvidence::Empty;
    return slot;
}
inline std::array<DisplaySlot,5> WithPaletteBar(std::array<DisplaySlot,5> slots,
    const std::optional<RevenantActivePaletteEvidence>& evidence,bool aquatic,bool typedBar=true){
    for(size_t i=0;i<slots.size();++i)slots[i]=WithPaletteEvidence(slots[i],evidence,aquatic,i,typedBar);
    return slots;
}
template<class Json> std::array<DisplaySlot,5> JsonPaletteDisplayBar(const Json& bar,
    const std::optional<RevenantActivePaletteEvidence>& evidence,bool aquatic){
    return WithPaletteBar(JsonDisplayBar(bar),evidence,aquatic,false);
}
template<class Json> std::optional<RevenantActivePaletteEvidence> ReadPaletteEvidence(const Json& data){
    if(!data.is_object()||!data.contains("rev_active_palettes"))return std::nullopt;
    const auto& rows=data.at("rev_active_palettes");
    if(!rows.is_array()||rows.size()!=10)return std::nullopt;
    RevenantActivePaletteEvidence result{};
    for(size_t i=0;i<10;++i){
        if(!rows[i].is_array()||rows[i].size()!=5)return std::nullopt;
        for(size_t j=0;j<5;++j){
            const auto slot=JsonDisplaySlot(rows[i][j]);
            if(slot.evidence==SlotEvidence::Unrecorded)return std::nullopt;
            result[i][j]=slot.id;
        }
    }
    return ValidRevenantActivePaletteEvidence(result)?std::optional<RevenantActivePaletteEvidence>(result):std::nullopt;
}
template<class Json> std::optional<InactiveLegendContext> ParseInactiveLegendContext(const Json& rows){
    if(!rows.is_array()||rows.size()!=2)return std::nullopt;
    InactiveLegendContext result{};
    for(size_t env=0;env<2;++env){
        if(!rows[env].is_array()||rows[env].size()!=3)return std::nullopt;
        for(size_t i=0;i<3;++i){
            const auto slot=JsonDisplaySlot(rows[env][i],256);
            if(slot.evidence==SlotEvidence::Unrecorded)return std::nullopt;
            result[env][i]=slot.id;
        }
        if(!ValidLegendPaletteContext(result[env]))return std::nullopt;
    }
    return result;
}
template<class Json> std::optional<InactiveLegendContext> ReadInactiveLegendContext(const Json& data){
    if(!data.is_object()||!data.contains("rev_inactive_context"))return std::nullopt;
    return ParseInactiveLegendContext(data.at("rev_inactive_context"));
}
template<class Json> std::optional<InactiveLegendPalettes> ReadInactivePalettes(const Json& data){
    if(!data.is_object()||!data.contains("inactive_rev_skills"))return std::nullopt;
    const auto& rows=data.at("inactive_rev_skills");
    if(!rows.is_array()||rows.size()!=6)return std::nullopt;
    InactiveLegendPalettes values{};
    for(size_t i=0;i<6;++i){
        const auto slot=JsonDisplaySlot(rows[i],65535);
        if(slot.evidence==SlotEvidence::Unrecorded)return std::nullopt;
        values[i]=static_cast<uint16_t>(slot.id);
    }
    return values;
}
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
inline bool RetirePaletteEdits(std::optional<RevenantActivePaletteEvidence>& evidence,bool aquatic,
    const std::array<DisplaySlot,5>& before,const std::array<DisplaySlot,5>& after,uint8_t explicitSlots=0){
    if(!evidence)return false;
    bool changed=false;
    for(size_t i=0;i<5;++i)if(before[i].id!=after[i].id||(explicitSlots&(1u<<i))){
        auto& row=(*evidence)[(aquatic?5:0)+i];
        if(row!=std::array<uint32_t,5>{}){row={};changed=true;}
    }
    return changed;
}
template<class Bar> bool SetSlotWithPaletteEvidence(Bar& bar,
    std::optional<RevenantActivePaletteEvidence>& evidence,bool aquatic,int slot,uint32_t next);
// A present but unrepresentable selection is neither empty nor omitted.
// Transient reference selection evidence. Not serialized into a build,
// component, or share packet. Only a successful draft rebase records it.
struct StanceReferenceContext {
    std::string base,stances;
    std::array<uint32_t,3> specs{};
};
struct CompanionProjection {
    std::array<uint32_t,4> values{};
    uint8_t recorded=0, unresolved=0;
    bool Known(std::size_t i)const{return (recorded&(1u<<i))!=0;}
    bool Unresolved(std::size_t i)const{return (unresolved&(1u<<i))!=0;}
    void Set(std::size_t i,uint32_t id){
        if(i>=values.size())return;
        values[i]=id;recorded|=static_cast<uint8_t>(1u<<i);
        unresolved&=static_cast<uint8_t>(~(1u<<i));
    }
};
template<class Json> CompanionProjection JsonCompanionSlots(const Json& array,uint32_t maximum) {
    CompanionProjection result;
    if(array.is_array())for(std::size_t i=0;i<4&&i<array.size();++i){
        if(array[i].is_null())continue; // explicit gap, not a verified empty choice
        const auto slot=JsonDisplaySlot(array[i],maximum);
        if(slot.evidence==SlotEvidence::Unrecorded)result.unresolved|=static_cast<uint8_t>(1u<<i);
        else result.Set(i,slot.id);
    }
    return result;
}
template<class Json> uint8_t RecordedCompanionSlots(const Json& array,uint32_t maximum) {
    return JsonCompanionSlots(array,maximum).recorded;
}
// Keep trailing and unrepresentable source values until explicitly replaced.
template<class Json> void SetCompanionPayloadSlot(Json& payload,std::size_t i,uint32_t id) {
    if(!payload.is_array()||i>=4)return;
    while(payload.size()<=i)payload.push_back(nullptr);
    payload[i]=id;
}
template<class Json> Json OverlayCompanionSlots(const Json& original,const std::array<uint32_t,4>& values,uint32_t maximum) {
    Json result=original.is_array()?original:Json::array();
    const auto prior=JsonCompanionSlots(result,maximum);
    for(std::size_t i=0;i<values.size();++i)
        if(values[i]!=prior.values[i])SetCompanionPayloadSlot(result,i,values[i]);
    return result;
}
// Existing typed character-cache legend columns store strings. An internal
// control-prefixed marker (invalid as an API identifier) distinguishes a
// newly observed explicit null from old empty-string defaults without
// migrating the rebuildable cache. It is never exposed in the Library.
inline constexpr const char* CachedEmptyLegend="\x01" "AE_EMPTY_LEGEND";
struct RetrievedLegendSlot {std::string identifier;bool explicitlyEmpty=false;};
template<class Json> RetrievedLegendSlot ReadRetrievedLegendSlot(const Json& value,bool cached){
    if(value.is_null())return {{},!cached}; // API documents null as empty, cache null is missing
    if(!value.is_string())return {};
    const auto name=value.template get<std::string>();
    if(cached&&name==CachedEmptyLegend)return {{},true};
    if(name.size()>256||std::any_of(name.begin(),name.end(),[](unsigned char c){return c<32||c==127;}))return {};
    return {name,false};
}
inline std::string EncodeCachedLegendSlot(const std::string& identifier,bool explicitlyEmpty){
    return explicitlyEmpty&&identifier.empty()?std::string(CachedEmptyLegend):identifier;
}
// Build a sparse payload from retrieved evidence. Unknown interior
// slots remain null; nonempty unmapped native legend identifiers are preserved
// verbatim as unresolved strings, not manufactured numeric protocol codes.
template<class Json,class LegendCode> Json CaptureCompanionPayload(
    const std::array<uint32_t,4>& pets,const std::array<std::string,4>& legends,
    bool legend,LegendCode code,uint8_t legendEmpty=0){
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
        }else if(pets[i])SetCompanionPayloadSlot(result,i,pets[i]);
    }
    return result;
}
// The GW2 wire format has no missing-slot marker. Reject a partially
// recorded pair or unresolved selection instead of manufacturing an empty.
// Entirely unrecorded environments retain the existing optional wire default.
inline bool CompanionPairsRepresentable(const CompanionProjection& slots){
    if(slots.unresolved)return false;
    for(size_t env=0;env<2;++env){
        const auto pair=(slots.recorded>>(2*env))&3u;
        if(pair==1||pair==2)return false;
    }
    return true;
}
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
enum class ContextVerdict { Compatible, Incompatible, Unknown };
// Canonical native wire codes, not guessed from display names or API suffixes.
// Documented build template codes and profession specialization mechanics.
inline const char* LegendRequiredElite(uint32_t canonicalCode) {
    switch(canonicalCode){
    case 1:return "Herald";
    case 5:return "Renegade";
    case 7:return "Vindicator";
    case 8:return "Conduit";
    default:return nullptr;
    }
}
// Empty string is a verified non-elite specialization; nullopt is unknown.
using EliteContext=std::optional<std::string>;
inline ContextVerdict LegendSpecialization(uint32_t canonicalCode,const EliteContext& context) {
    if(canonicalCode==2||canonicalCode==3||canonicalCode==4||canonicalCode==6)
        return ContextVerdict::Compatible; // specialization dimension only
    const auto* required=LegendRequiredElite(canonicalCode);
    if(!required||!context)return ContextVerdict::Unknown;
    return *context==required?ContextVerdict::Compatible:ContextVerdict::Incompatible;
}
inline bool LegendChoiceAllowed(uint32_t canonicalCode,const std::vector<EliteContext>& contexts) {
    if(!canonicalCode)return true;
    if(canonicalCode>8)return false;
    return std::all_of(contexts.begin(),contexts.end(),[&](const auto& context){
        return LegendSpecialization(canonicalCode,context)==ContextVerdict::Compatible;
    });
}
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
template<class Json> std::array<uint32_t,3> ContextSpecializations(const Json& raw){
    std::array<uint32_t,3> ids{};
    if(!raw.is_object()||!raw.contains("specializations"))return ids;
    const auto& specs=raw.at("specializations");
    if(!specs.is_array()||specs.size()!=3)return ids;
    for(size_t i=0;i<ids.size();++i)if(specs[i].is_object()&&specs[i].contains("id"))
        ids[i]=JsonDisplaySlot(specs[i].at("id")).id;
    return ids;
}
template<class Json> uint32_t ThirdSpecialization(const Json& raw) {
    if(!raw.is_object()||!raw.contains("specializations"))return 0;
    const auto& specs=raw.at("specializations");
    if(!specs.is_array()||specs.size()<3||!specs[2].is_object()||!specs[2].contains("id"))return 0;
    return JsonDisplaySlot(specs[2].at("id")).id;
}
// Context archive: active projection remains the existing typed skill bars.
// The archive is original contextual evidence owned exclusively by Stances.
// No inferred utility order or wire values are produced on a transition.
// The first bar retains its established flat representation. The second
// is independent typed configuration, never an inactive wire-palette block.
inline const char* StanceBarKey(size_t env,size_t position){
    return position?(env?"rev_second_aquatic_skills":"rev_second_skills"):(env?"aquatic_skills":"skills");
}
template<class Json> std::optional<LegendPaletteContext> ManualSecondStanceContext(const Json& bar){
    if(!bar.is_object()||!bar.contains("context")||!bar.at("context").is_array()||
       bar.at("context").size()!=3||!bar.contains("utilities")||!bar.at("utilities").is_array()||
       bar.at("utilities").size()!=3)return std::nullopt;
    const auto slots=JsonDisplayBar(bar);
    std::array<uint32_t,5> ids{};
    for(size_t i=0;i<5;++i)ids[i]=slots[i].id;
    std::sort(ids.begin(),ids.end());
    if(!ids[0]||std::adjacent_find(ids.begin(),ids.end())!=ids.end())return std::nullopt;
    LegendPaletteContext context{};
    for(size_t i=0;i<3;++i)context[i]=JsonDisplaySlot(bar.at("context")[i],255).id;
    if(!context[2]||!KnownLegendPaletteContext(context))return std::nullopt;
    return context;
}
template<class Json> bool HasManualSecondStance(const Json& data){
    return data.is_object()&&(data.contains(StanceBarKey(0,1))||data.contains(StanceBarKey(1,1)));
}
template<class Json> Json StancePayload(const Json& data){
    Json result=Json::object();
    for(const auto* key:{"legend_codes","skills","aquatic_skills","rev_second_skills","rev_second_aquatic_skills","rev_active_palettes","inactive_rev_skills","rev_inactive_context","rev_stance_archive","rev_unresolved"})
        if(data.contains(key))result[key]=data.at(key);
    return result;
}
template<class Json> unsigned UnresolvedStanceEnvironments(const Json& data){
    return data.contains("rev_unresolved")?JsonDisplaySlot(data.at("rev_unresolved"),3).id:0;
}
template<class Json> Json StancePairContext(const Json& pairs,size_t env,uint32_t third){
    Json result=Json::array();
    for(size_t i=0;i<2;++i)result.push_back(pairs.is_array()&&pairs.size()>env*2+i?pairs[env*2+i]:Json());
    result.push_back(third);
    return result;
}
template<class Json> bool ValidStanceArchive(const Json& data){
    if(HasManualSecondStance(data)){
        const auto pairs=JsonCompanionSlots(data.value("legend_codes",Json::array()),255);
        const auto inactive=ReadInactivePalettes(data);
        if(data.contains("inactive_rev_skills")&&!inactive)return false;
        for(size_t env=0;env<2;++env)if(data.contains(StanceBarKey(env,1))){
            const auto context=ManualSecondStanceContext(data.at(StanceBarKey(env,1)));
            if(!context||(*context)[0]!=pairs.values[env*2]||(*context)[1]!=pairs.values[env*2+1]||
               (inactive&&HasInactivePaletteGroup(*inactive,env)))return false;
        }
    }
    if(data.contains("rev_unresolved")){
        const auto slot=JsonDisplaySlot(data.at("rev_unresolved"),3);
        if(slot.evidence==SlotEvidence::Unrecorded||!slot.id)return false;
        const auto active=ReadPaletteEvidence(data);
        const auto inactive=ReadInactivePalettes(data);
        if((data.contains("rev_active_palettes")&&!active)||(data.contains("inactive_rev_skills")&&!inactive))return false;
        for(size_t env=0;env<2;++env)if(slot.id&(1u<<env)){
            if(HasSkillSelection(JsonDisplayBar(data.value(env?"aquatic_skills":"skills",Json::object()))))return false;
            if(HasPaletteBarEvidence(active,env!=0)||(inactive&&HasInactivePaletteGroup(*inactive,env))||data.contains(StanceBarKey(env,1)))return false;
        }
    }
    if(!data.contains("rev_stance_archive"))return true;
    const auto& archive=data.at("rev_stance_archive");
    if(!archive.is_array()||archive.empty()||archive.size()>128)return false;
    std::set<std::string> keys;
    for(const auto& row:archive){
        if(!row.is_object()||!row.contains("environment")||!row.contains("context")||
            JsonDisplaySlot(row.at("environment"),1).evidence==SlotEvidence::Unrecorded)return false;
        const auto& context=row.at("context");
        if(!context.is_array()||context.size()!=3||!JsonDisplaySlot(context[2],255).id)return false;
        for(size_t i=0;i<2;++i)if(!context[i].is_null()&&
            JsonDisplaySlot(context[i],255).evidence==SlotEvidence::Unrecorded&&
            !(context[i].is_string()&&!context[i].template get_ref<const std::string&>().empty()&&
              context[i].template get_ref<const std::string&>().size()<=256))return false;
        if(!keys.insert(row.at("environment").dump()+":"+context.dump()).second)return false;
        for(auto it=row.begin();it!=row.end();++it){
            if(it.key()=="environment"||it.key()=="context")continue;
            if(it.key()=="bar"){
                if(!it.value().is_object())return false;
                for(const auto* field:{"heal","elite"})if(it.value().contains(field)&&
                    JsonDisplaySlot(it.value().at(field)).evidence==SlotEvidence::Unrecorded)return false;
                if(it.value().contains("utilities")){
                    const auto& utilities=it.value().at("utilities");
                    if(!utilities.is_array()||utilities.size()>32)return false;
                    for(const auto& id:utilities)if(!id.is_null()&&JsonDisplaySlot(id).evidence==SlotEvidence::Unrecorded)return false;
                }
            }else if(it.key()=="second_bar"){
                const auto typed=ManualSecondStanceContext(it.value());
                if(!typed||Json(*typed)!=context)return false;
                if(row.contains("inactive")&&row.at("inactive").is_array()&&
                   std::any_of(row.at("inactive").begin(),row.at("inactive").end(),[](const Json& id){return JsonDisplaySlot(id,UINT16_MAX).id!=0;}))return false;
            }else if(it.key()=="active"){
                if(!it.value().is_array()||it.value().size()!=5)return false;
                Json probe=Json::object();probe["rev_active_palettes"]=RevenantActivePaletteEvidence{};
                for(size_t i=0;i<5;++i)probe["rev_active_palettes"][i]=it.value()[i];
                if(!ReadPaletteEvidence(probe))return false;
            }else if(it.key()=="inactive"){
                if(!it.value().is_array()||it.value().size()!=3)return false;
                for(const auto& id:it.value())if(JsonDisplaySlot(id,UINT16_MAX).evidence==SlotEvidence::Unrecorded)return false;
            }else if(it.key()=="inactive_context"){
                Json rows=Json::array({it.value(),it.value()});
                if(!ParseInactiveLegendContext(rows))return false;
            }else return false;
        }
    }
    return true;
}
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
template<class Json> bool TransitionStanceContext(Json& data,const Json& nextPairs,uint32_t previousThird,uint32_t nextThird){
    if(!data.is_object()||!nextPairs.is_array()||!previousThird||!nextThird||
        previousThird>255||nextThird>255||!ValidStanceArchive(data))return false;
    const auto previousPairs=data.value("legend_codes",Json::array());
    if(!previousPairs.is_array())return false;
    auto next=data;
    auto archive=next.value("rev_stance_archive",Json::array());
    unsigned unresolved=UnresolvedStanceEnvironments(next);
    const auto active=ReadPaletteEvidence(next);
    const auto inactive=ReadInactivePalettes(next);
    const auto inactiveContext=ReadInactiveLegendContext(next);
    if((next.contains("rev_active_palettes")&&!active)||(next.contains("inactive_rev_skills")&&!inactive)||
       (next.contains("rev_inactive_context")&&!inactiveContext))return false;
    for(size_t env=0;env<2;++env){
        const auto oldContext=StancePairContext(previousPairs,env,previousThird);
        const auto newContext=StancePairContext(nextPairs,env,nextThird);
        if(oldContext==newContext)continue;
        const auto bit=1u<<env;
        const auto* key=env?"aquatic_skills":"skills";
        auto matches=[&](const Json& row,const Json& context){
            return JsonDisplaySlot(row.at("environment"),1).id==env&&row.at("context")==context;
        };
        if(!(unresolved&bit)){
            Json row={{"environment",env},{"context",oldContext}};
            if(next.contains(key))row["bar"]=next.at(key);
            if(next.contains(StanceBarKey(env,1)))row["second_bar"]=next.at(StanceBarKey(env,1));
            if(active){
                row["active"]=Json::array();
                for(size_t i=0;i<5;++i)row["active"].push_back((*active)[env*5+i]);
            }
            if(inactive)row["inactive"]=Json::array({(*inactive)[env*3],(*inactive)[env*3+1],(*inactive)[env*3+2]});
            if(inactiveContext)row["inactive_context"]=(*inactiveContext)[env];
            if(row.size()>2){
                const auto old=std::find_if(archive.begin(),archive.end(),[&](const Json& item){return matches(item,oldContext);});
                if(old!=archive.end())*old=std::move(row);else archive.push_back(std::move(row));
            }
        }
        const auto found=std::find_if(archive.begin(),archive.end(),[&](const Json& item){return matches(item,newContext);});
        Json restored=Json::object();
        const LegendPaletteContext target={JsonDisplaySlot(newContext[0],255).id,JsonDisplaySlot(newContext[1],255).id,nextThird};
        if(found!=archive.end()&&KnownLegendPaletteContext(target)){
            // An imported source can contain context-qualified evidence
            // belonging to another pair. Preserve it in the archive rather
            // than presenting that source as the restored current bar.
            bool compatible=true;
            if(found->contains("active"))for(const auto& row:found->at("active")){
                if(!JsonDisplaySlot(row[0],UINT16_MAX).id)continue;
                const LegendPaletteContext recorded={JsonDisplaySlot(row[2],256).id,JsonDisplaySlot(row[3],256).id,JsonDisplaySlot(row[4],255).id};
                if(KnownLegendPaletteContext(recorded)&&recorded!=target)compatible=false;
            }
            if(found->contains("inactive")&&found->contains("inactive_context")){
                const auto& row=found->at("inactive_context");
                const LegendPaletteContext recorded={JsonDisplaySlot(row[0],256).id,JsonDisplaySlot(row[1],256).id,JsonDisplaySlot(row[2],256).id};
                if(KnownLegendPaletteContext(recorded)&&recorded!=target&&
                    std::any_of(found->at("inactive").begin(),found->at("inactive").end(),[](const Json& id){return JsonDisplaySlot(id,UINT16_MAX).id!=0;}))compatible=false;
            }
            if(compatible){restored=*found;archive.erase(found);}
        }
        // Only the archived exact context can restore a bar. New pair
        // selection is valid but its utility order remains unresolved.
        if(restored.contains("second_bar"))next[StanceBarKey(env,1)]=restored.at("second_bar");
        else next.erase(StanceBarKey(env,1));
        if(restored.contains("bar"))next[key]=restored.at("bar");
        else if(restored.contains("second_bar"))next.erase(key);
        else if(next.contains(key)){
            next[key]=Json{{"heal",0},{"utilities",Json::array({0,0,0})},{"elite",0}};
        }
        if(active||restored.contains("active")){
            if(!next.contains("rev_active_palettes"))next["rev_active_palettes"]=RevenantActivePaletteEvidence{};
            for(size_t i=0;i<5;++i)next["rev_active_palettes"][env*5+i]=restored.contains("active")?
                restored.at("active")[i]:Json(std::array<uint32_t,5>{});
        }
        if(inactive||restored.contains("inactive")){
            if(!next.contains("inactive_rev_skills"))next["inactive_rev_skills"]=InactiveLegendPalettes{};
            for(size_t i=0;i<3;++i)next["inactive_rev_skills"][env*3+i]=restored.contains("inactive")?
                restored.at("inactive")[i]:Json(0);
        }
        if(inactiveContext||restored.contains("inactive_context")){
            if(!next.contains("rev_inactive_context"))next["rev_inactive_context"]=UnknownInactiveLegendContext;
            next["rev_inactive_context"][env]=restored.contains("inactive_context")?
                restored.at("inactive_context"):Json(UnknownLegendPaletteContext);
        }
        if(restored.empty())unresolved|=bit;else unresolved&=~bit;
    }
    // Retire only wholly empty generated evidence arrays when no archived
    // source required their presence; retain exact rows on the other side.
    if(archive.empty())next.erase("rev_stance_archive");else{
        std::sort(archive.begin(),archive.end(),[](const Json& a,const Json& b){
            return a.at("environment").dump()+":"+a.at("context").dump()<b.at("environment").dump()+":"+b.at("context").dump();
        });
        next["rev_stance_archive"]=std::move(archive);
    }
    if(unresolved)next["rev_unresolved"]=unresolved;else next.erase("rev_unresolved");
    next["legend_codes"]=nextPairs;
    if(!ValidStanceArchive(next))return false;
    data=std::move(next);return true;
}
// Apply the exact Stances payload to the transient editor/guide projection.
// The typed fields and original sparse arrays are a single projection of
// the payload, not independent persistent owners.
template<class Build,class Json> void ApplyStancePayload(Build& build,const Json& payload){
    for(size_t env=0;env<2;++env){
        auto& bar=env?build.aquatic_skills:build.terrestrial_skills;
        bar={};
        const auto slots=JsonDisplayBar(payload.value(StanceBarKey(env,0),Json::object()));
        bar.heal=slots[0].id;bar.elite=slots[4].id;
        for(size_t i=0;i<3;++i)bar.utilities[i]=slots[i+1].id;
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
using StanceUtilityResolver=std::function<uint32_t(uint16_t,uint32_t,int,int)>;
using StanceCanonical=std::function<uint32_t(uint32_t)>;
using StanceUtilityReverse=std::function<uint16_t(uint32_t,uint32_t,int,int)>;
// Shared complete-bar qualification for either selected stance position.
// Manual qualification does not create captured wire evidence. Exceptional
// partner-dependent variants remain conservative until pair-aware resolution.
template<class Json> bool QualifiedStanceBar(const Json& data,size_t env,size_t position,
    const std::array<uint32_t,5>& ids,const StanceUtilityResolver& resolve,
    const StanceCanonical& canonical,const StanceUtilityReverse& reverse,uint32_t ownerThird){
    if(!data.is_object()||env>1||position>1||!resolve||!canonical||!reverse||!ownerThird)return false;
    const auto pair=JsonCompanionSlots(data.value("legend_codes",Json::array()),255);
    if(!pair.Known(env*2)||!pair.Known(env*2+1))return false;
    const auto first=pair.values[env*2],second=pair.values[env*2+1];
    if(!IndependentlyResolvableStance({first,second,ownerThird},position,canonical))return false;
    const auto stance=position?second:first;
    auto distinct=ids;std::sort(distinct.begin(),distinct.end());
    if(!distinct[0]||std::adjacent_find(distinct.begin(),distinct.end())!=distinct.end())return false;
    for(size_t slot=0;slot<ids.size();++slot){
        const auto palette=reverse(ids[slot],stance,static_cast<int>(env),static_cast<int>(slot));
        if(!palette||resolve(palette,stance,static_cast<int>(env),static_cast<int>(slot))!=ids[slot])return false;
    }
    return true;
}
// An explicit new bar is typed configuration, not recorded wire evidence.
template<class Json> bool ConfigureActiveStanceBar(Json& data,size_t env,const std::array<uint32_t,5>& ids,
    const StanceUtilityResolver& resolve,const StanceCanonical& canonical,const StanceUtilityReverse& reverse,
    uint32_t ownerThird){
    if(!QualifiedStanceBar(data,env,0,ids,resolve,canonical,reverse,ownerThird)||!ValidStanceArchive(data))return false;
    const auto* key=env?"aquatic_skills":"skills";
    if(data.contains(key)&&!data.at(key).is_object())return false;
    if(HasSkillSelection(JsonDisplayBar(data.value(key,Json::object()))))return false;
    const auto evidence=ReadPaletteEvidence(data);
    if((data.contains("rev_active_palettes")&&!evidence)||HasPaletteBarEvidence(evidence,env!=0))return false;
    auto next=data;
    auto bar=next.value(key,Json::object());
    bar["heal"]=ids[0];bar["utilities"]=Json::array({ids[1],ids[2],ids[3]});bar["elite"]=ids[4];
    next[key]=std::move(bar);
    const auto unresolved=UnresolvedStanceEnvironments(next)&~(1u<<env);
    if(unresolved)next["rev_unresolved"]=unresolved;else next.erase("rev_unresolved");
    if(!ValidStanceArchive(next))return false;
    data=std::move(next);return true;
}
// An independently chosen second bar has exact owner context and five
// typed IDs. Original native evidence is neither required nor synthesized.
template<class Json> bool ConfigureStanceBar(Json& data,size_t env,size_t position,const std::array<uint32_t,5>& ids,
    const StanceUtilityResolver& resolve,const StanceCanonical& canonical,const StanceUtilityReverse& reverse,uint32_t ownerThird){
    if(position==0)return ConfigureActiveStanceBar(data,env,ids,resolve,canonical,reverse,ownerThird);
    if(position!=1||!QualifiedStanceBar(data,env,position,ids,resolve,canonical,reverse,ownerThird)||!ValidStanceArchive(data))return false;
    const auto* key=StanceBarKey(env,position);
    if(data.contains(key))return false;
    const auto inactive=ReadInactivePalettes(data);
    if((data.contains("inactive_rev_skills")&&!inactive)||(inactive&&HasInactivePaletteGroup(*inactive,env)))return false;
    const auto pair=JsonCompanionSlots(data.value("legend_codes",Json::array()),255);
    auto next=data;
    next[key]=Json{{"heal",ids[0]},{"utilities",Json::array({ids[1],ids[2],ids[3]})},{"elite",ids[4]},
        {"context",LegendPaletteContext{pair.values[env*2],pair.values[env*2+1],ownerThird}}};
    const auto unresolved=UnresolvedStanceEnvironments(next);
    // The old transition's zero bar is a retirement marker, not a newly
    // verified empty first position. Leave that position unconfigured.
    if(unresolved&(1u<<env))next.erase(StanceBarKey(env,0));
    const auto remaining=unresolved&~(1u<<env);
    if(remaining)next["rev_unresolved"]=remaining;else next.erase("rev_unresolved");
    if(!ValidStanceArchive(next))return false;
    data=std::move(next);return true;
}
// Derived link projection uses temporary palettes only. The saved typed
// bar and the original native inactive fields are not modified.
template<class Json> bool ProjectManualSecondStancePalettes(const Json& data,uint32_t third,
    const StanceUtilityResolver& resolve,const StanceCanonical& canonical,const StanceUtilityReverse& reverse,
    std::optional<InactiveLegendPalettes>& palettes,std::optional<InactiveLegendContext>& provenance){
    if(!HasManualSecondStance(data))return true;
    if(!ValidStanceArchive(data))return false;
    auto values=palettes.value_or(InactiveLegendPalettes{});
    auto contexts=provenance.value_or(UnknownInactiveLegendContext);
    for(size_t env=0;env<2;++env){
        const auto* key=StanceBarKey(env,1);
        if(!data.contains(key))continue;
        const auto context=ManualSecondStanceContext(data.at(key));
        if(!context||(*context)[2]!=third||HasInactivePaletteGroup(values,env))return false;
        const auto slots=JsonDisplayBar(data.at(key));
        std::array<uint32_t,5> ids{};
        for(size_t i=0;i<5;++i)ids[i]=slots[i].id;
        if(!QualifiedStanceBar(data,env,1,ids,resolve,canonical,reverse,third))return false;
        for(size_t i=0;i<3;++i)values[env*3+i]=reverse(ids[i+1],(*context)[1],static_cast<int>(env),static_cast<int>(i+1));
        contexts[env]=*context;
    }
    palettes=values;provenance=contexts;return true;
}
template<class Json> std::optional<LegendPaletteContext> ReorderRecordedStanceUtilities(
    Json& data,size_t env,bool inactive,const std::array<size_t,3>& order,
    const StanceUtilityResolver& resolve,const StanceCanonical& canonical,
    const StanceUtilityReverse& reverse={},std::optional<uint32_t> ownerThird=std::nullopt){
    if(env>1||!resolve||!canonical||!data.is_object())return std::nullopt;
    auto sorted=order;std::sort(sorted.begin(),sorted.end());
    if(sorted!=std::array<size_t,3>{0,1,2}||order==sorted)return std::nullopt;
    const auto pair=JsonCompanionSlots(data.value("legend_codes",Json::array()),255);
    if(!pair.Known(env*2)||!pair.Known(env*2+1))return std::nullopt;
    const auto first=pair.values[env*2],second=pair.values[env*2+1];
    // Only the selected position must have independently resolved membership.
    // Exact source/owner context is still checked below; exceptional selected
    // positions remain unavailable even with an ordinary partner.
    if(!IndependentlyResolvableStance({first,second,ownerThird.value_or(0)},inactive?1:0,canonical))return std::nullopt;
    LegendPaletteContext context{};
    std::array<uint32_t,3> ids{};
    std::array<uint16_t,3> palettes{};
    auto active=ReadPaletteEvidence(data);
    auto inactiveValues=ReadInactivePalettes(data);
    const auto key=env?"aquatic_skills":"skills";
    if(inactive&&data.contains(StanceBarKey(env,1))){
        const auto* typedKey=StanceBarKey(env,1);
        const auto recorded=ManualSecondStanceContext(data.at(typedKey));
        if(!recorded||!ownerThird||*recorded!=LegendPaletteContext{first,second,*ownerThird}||
           !ValidStanceArchive(data))return std::nullopt;
        const auto slots=JsonDisplayBar(data.at(typedKey));
        std::array<uint32_t,5> before{},after{};
        for(size_t i=0;i<5;++i)before[i]=slots[i].id;
        after=before;for(size_t i=0;i<3;++i)after[i+1]=before[order[i]+1];
        if(!QualifiedStanceBar(data,env,1,before,resolve,canonical,reverse,*ownerThird)||
           !QualifiedStanceBar(data,env,1,after,resolve,canonical,reverse,*ownerThird))return std::nullopt;
        data[typedKey]["utilities"]=Json::array({after[1],after[2],after[3]});
        return recorded;
    }
    if(inactive){
        const auto provenance=ReadInactiveLegendContext(data);
        if(!inactiveValues||!provenance)return std::nullopt;
        context=(*provenance)[env];
        for(size_t i=0;i<3;++i){
            palettes[i]=(*inactiveValues)[env*3+i];
            ids[i]=resolve(palettes[i],second,static_cast<int>(env),static_cast<int>(i+1));
        }
    }else{
        if((data.contains("rev_active_palettes")&&!active)||!data.contains(key)||!data.at(key).is_object())return std::nullopt;
        const auto& bar=data.at(key);
        if(!bar.contains("utilities")||!bar.at("utilities").is_array()||bar.at("utilities").size()!=3)return std::nullopt;
        const auto slots=JsonDisplayBar(bar);
        // A captured skill order need not have native wire provenance. Require
        // a known owner, complete distinct membership and positive forward/
        // reverse resolution in every old and new slot. These temporary
        // palettes qualify the edit only; they are never stored as evidence.
        if(!HasPaletteBarEvidence(active,env!=0)){
            if(!reverse||!ownerThird||!*ownerThird)return std::nullopt;
            context={first,second,*ownerThird};
            if(!KnownLegendPaletteContext(context))return std::nullopt;
            for(size_t i=0;i<3;++i)ids[i]=slots[i+1].id;
            auto distinct=ids;std::sort(distinct.begin(),distinct.end());
            if(!distinct[0]||distinct[0]==distinct[1]||distinct[1]==distinct[2])return std::nullopt;
            for(size_t i=0;i<3;++i){
                const auto id=ids[order[i]];
                const int oldSlot=static_cast<int>(order[i]+1),newSlot=static_cast<int>(i+1);
                const auto oldPalette=reverse(id,first,static_cast<int>(env),oldSlot);
                const auto newPalette=reverse(id,first,static_cast<int>(env),newSlot);
                if(!oldPalette||!newPalette||resolve(oldPalette,first,static_cast<int>(env),oldSlot)!=id||
                    resolve(newPalette,first,static_cast<int>(env),newSlot)!=id)return std::nullopt;
            }
            for(size_t i=0;i<3;++i)data[key]["utilities"][i]=ids[order[i]];
            return context;
        }
        const auto& row=(*active)[env*5+1];
        context={row[2],row[3],row[4]};
        for(size_t i=0;i<3;++i){
            const auto& evidence=(*active)[env*5+i+1];
            ids[i]=slots[i+1].id;
            if(!ids[i]||evidence[1]!=ids[i]||LegendPaletteContext{evidence[2],evidence[3],evidence[4]}!=context)return std::nullopt;
            palettes[i]=static_cast<uint16_t>(evidence[0]);
        }
    }
    if(!KnownLegendPaletteContext(context)||!context[2]||context[0]!=first||context[1]!=second)return std::nullopt;
    auto distinct=ids;std::sort(distinct.begin(),distinct.end());
    if(!distinct[0]||distinct[0]==distinct[1]||distinct[1]==distinct[2])return std::nullopt;
    const auto stance=inactive?second:first;
    for(size_t i=0;i<3;++i){
        if(!palettes[i]||resolve(palettes[i],stance,static_cast<int>(env),static_cast<int>(i+1))!=ids[i]||
            resolve(palettes[order[i]],stance,static_cast<int>(env),static_cast<int>(i+1))!=ids[order[i]])return std::nullopt;
    }
    if(inactive){
        for(size_t i=0;i<3;++i)(*inactiveValues)[env*3+i]=palettes[order[i]];
        data["inactive_rev_skills"]=*inactiveValues;
    }else{
        auto reordered=*active;
        for(size_t i=0;i<3;++i){
            data[key]["utilities"][i]=ids[order[i]];
            reordered[env*5+i+1]=(*active)[env*5+order[i]+1];
        }
        data["rev_active_palettes"]=reordered;
    }
    return context;
}
// Recognize only exact permutations of the four independent utility groups.
// Other fields, including original heal/elite and all unrelated wire rows,
// must remain byte-equivalent. Used by final graph admission as well as UI.
template<class Json> bool RecordedStanceUtilityPermutation(const Json& before,const Json& after,
    const StanceUtilityResolver& resolve,const StanceCanonical& canonical,
    std::vector<LegendPaletteContext>& contexts,const StanceUtilityReverse& reverse={},
    std::optional<uint32_t> ownerThird=std::nullopt){
    contexts.clear();
    if(!before.is_object()||!after.is_object()||
        before.value("legend_codes",Json::array())!=after.value("legend_codes",Json::array()))return false;
    auto working=before;
    for(size_t env=0;env<2;++env)for(bool inactive:{false,true}){
        const auto key=env?"aquatic_skills":"skills";
        auto group=[&](const Json& payload)->Json{
            if(inactive){
                if(payload.contains(StanceBarKey(env,1)))return payload.at(StanceBarKey(env,1)).value("utilities",Json());
                const auto values=ReadInactivePalettes(payload);
                if(!values)return Json();
                return Json::array({(*values)[env*3],(*values)[env*3+1],(*values)[env*3+2]});
            }
            const auto bar=payload.find(key);
            if(bar==payload.end()||!bar->is_object()||!bar->contains("utilities"))return Json();
            return bar->at("utilities");
        };
        if(group(working)==group(after))continue;
        bool matched=false;
        std::array<size_t,3> order={0,1,2};
        while(std::next_permutation(order.begin(),order.end())){
            auto candidate=working;
            const auto context=ReorderRecordedStanceUtilities(candidate,env,inactive,order,resolve,canonical,reverse,ownerThird);
            if(context&&group(candidate)==group(after)){
                working=std::move(candidate);contexts.push_back(*context);matched=true;break;
            }
        }
        if(!matched)return false;
    }
    return !contexts.empty()&&working==after;
}
// Replay explicit new active bars and exact utility permutations together.
// Existing bars may only permute verified utilities. Unrelated evidence is
// compared exactly, and every reordered group must match the final owner.
template<class Json> bool ReplayNewStanceBars(Json& expected,const Json& edited,const StanceUtilityResolver& resolve,
    const StanceCanonical& canonical,const StanceUtilityReverse& reverse,uint32_t third,bool transitioned=false){
    auto working=expected;
    bool configured=false;
    // Replay second first so an unresolved first position remains omitted
    // when only the second is configured. A complete final pair is order-independent.
    for(size_t env=0;env<2;++env)for(size_t position:{size_t(1),size_t(0)}){
        const auto* key=StanceBarKey(env,position);
        if(working.value(key,Json::object())==edited.value(key,Json::object()))continue;
        if(position?working.contains(key):(HasSkillSelection(JsonDisplayBar(working.value(key,Json::object())))||
           HasPaletteBarEvidence(ReadPaletteEvidence(working),env!=0)))continue;
        if(!edited.contains(key))continue;
        const auto slots=JsonDisplayBar(edited.at(key));
        std::array<uint32_t,5> ids{};
        for(size_t i=0;i<ids.size();++i)ids[i]=slots[i].id;
        if(!ConfigureStanceBar(working,env,position,ids,resolve,canonical,reverse,third))return false;
        configured=true;
    }
    if(working!=edited){
        // Pure permutations retain the existing source-owner admission path.
        std::vector<LegendPaletteContext> contexts;
        if((!configured&&!transitioned)||!RecordedStanceUtilityPermutation(working,edited,resolve,canonical,contexts,reverse,third)||
           std::any_of(contexts.begin(),contexts.end(),[&](const auto& context){return context[2]!=third;}))return false;
        working=edited;
    }
    expected=std::move(working);return true;
}
// Reconstruct a changed archived environment from the durable source.
// Only the existing transition/configuration/permutation operations may
// produce the desired row. Native bytes must come from that source, never
// from the proposed archive; an intermediate manual bar has no wire evidence.
using StanceArchiveEliteLookup=std::function<EliteContext(uint32_t)>;
template<class Json> bool ReplayArchivedStanceRow(const Json& source,const Json& row,uint32_t oldThird,
    const StanceArchiveEliteLookup& eliteLookup,const StanceUtilityResolver& resolve,
    const StanceCanonical& canonical,const StanceUtilityReverse& reverse){
    if(!eliteLookup||!resolve||!canonical||!reverse||!oldThird)return false;
    const auto env=JsonDisplaySlot(row.at("environment"),1).id;
    const auto& key=row.at("context");
    const LegendPaletteContext ctx={JsonDisplaySlot(key[0],255).id,JsonDisplaySlot(key[1],255).id,
        JsonDisplaySlot(key[2],255).id};
    const auto elite=eliteLookup(ctx[2]);
    if(!ctx[2]||!KnownLegendPaletteContext(ctx)||!elite||
       !LegendChoiceAllowed(canonical(ctx[0]),{elite})||!LegendChoiceAllowed(canonical(ctx[1]),{elite})||
       canonical(ctx[0])==canonical(ctx[1]))return false;
    auto pairs=source.value("legend_codes",Json::array());
    for(size_t i=0;i<2;++i)SetCompanionPayloadSlot(pairs,env*2+i,ctx[i]);
    auto working=source;
    if(!TransitionStanceContext(working,pairs,oldThird,ctx[2]))return false;
    auto desired=working;
    for(size_t position=0;position<2;++position){
        const auto* field=position?"second_bar":"bar";
        const auto* bar=StanceBarKey(env,position);
        if(row.contains(field))desired[bar]=row.at(field);else desired.erase(bar);
    }
    // Presence as well as contents are exact. In particular do not create
    // source arrays merely because an edited archive row contains them.
    for(const auto* field:{"active","inactive","inactive_context"}){
        const std::string name=field;
        const auto* storage=name=="active"?"rev_active_palettes":name=="inactive"?"inactive_rev_skills":"rev_inactive_context";
        if(row.contains(field)!=working.contains(storage))return false;
        if(!row.contains(field))continue;
        if(name=="inactive_context")desired[storage][env]=row.at(field);
        else{
            const size_t count=name=="active"?5:3;
            for(size_t i=0;i<count;++i)desired[storage][env*count+i]=row.at(field)[i];
        }
    }
    // A real configured row leaves the environment resolved. The ordinary
    // replay must independently prove that the mask change is warranted.
    const auto mask=UnresolvedStanceEnvironments(desired)&~(1u<<env);
    if(mask)desired["rev_unresolved"]=mask;else desired.erase("rev_unresolved");
    if(working!=desired&&!ReplayNewStanceBars(working,desired,resolve,canonical,reverse,ctx[2],true))return false;
    if(UnresolvedStanceEnvironments(working)&(1u<<env))return false;
    SetCompanionPayloadSlot(pairs,env*2,0);
    if(!TransitionStanceContext(working,pairs,ctx[2],ctx[2]))return false;
    const auto archive=working.value("rev_stance_archive",Json::array());
    return std::find(archive.begin(),archive.end(),row)!=archive.end();
}
// A final draft can include configurations made in contexts that were
// visited and left before Save. Keep the direct replay as the fast path;
// independently prove each new/modified archived row and preserve all
// remaining rows that a direct transition would retain. Then replay the
// final bar using the same positive qualification as a single transition.
template<class Json> bool ReplayStanceDraftTransitions(Json& expected,const Json& source,const Json& edited,
    const StanceUtilityResolver& resolve,const StanceCanonical& canonical,const StanceUtilityReverse& reverse,
    uint32_t oldThird,uint32_t newThird,bool contextChanged,const StanceArchiveEliteLookup& eliteLookup){
    auto direct=expected;
    if(direct==edited||ReplayNewStanceBars(direct,edited,resolve,canonical,reverse,newThird,contextChanged)){
        expected=std::move(direct);return true;
    }
    if(!oldThird||!ValidStanceArchive(source)||!ValidStanceArchive(edited))return false;
    const auto before=expected.value("rev_stance_archive",Json::array());
    const auto after=edited.value("rev_stance_archive",Json::array());
    if(before==after||after.empty())return false;
    const auto key=[](const Json& row){return row.at("environment").dump()+":"+row.at("context").dump();};
    for(const auto& row:before)
        if(std::none_of(after.begin(),after.end(),[&](const auto& target){return key(target)==key(row);}))return false;
    if(!std::is_sorted(after.begin(),after.end(),[&](const auto& a,const auto& b){return key(a)<key(b);}))return false;
    const auto finalPairs=edited.value("legend_codes",Json::array());
    for(const auto& row:after){
        const auto found=std::find_if(before.begin(),before.end(),[&](const auto& old){return key(old)==key(row);});
        if(found!=before.end()&&*found==row)continue;
        const auto env=JsonDisplaySlot(row.at("environment"),1).id;
        if(row.at("context")==StancePairContext(finalPairs,env,newThird)||
           !ReplayArchivedStanceRow(source,row,oldThird,eliteLookup,resolve,canonical,reverse))return false;
    }
    auto qualified=expected;
    qualified["rev_stance_archive"]=after;
    if(qualified!=edited&&!ReplayNewStanceBars(qualified,edited,resolve,canonical,reverse,newThird,true))return false;
    expected=std::move(qualified);return true;
}
// Use exact native context, not display aliases or inferred legend order.
// The same verdict is consumed by warnings and assignment admission.
struct RecordedPaletteContextIssue {
    bool aquatic=false,inactive=false;
    InactiveContextVerdict verdict=InactiveContextVerdict::Unknown;
};
template<class Json> std::vector<RecordedPaletteContextIssue> RecordedPaletteContextIssues(
    const Json& skills,const Json& legends,uint32_t third){
    std::vector<RecordedPaletteContextIssue> issues;
    const auto selected=JsonCompanionSlots(legends,255);
    const auto active=ReadPaletteEvidence(skills);
    const auto inactive=ReadInactivePalettes(skills);
    const auto context=ReadInactiveLegendContext(skills);
    for(size_t env=0;env<2;++env){
        const LegendPaletteContext current={selected.values[env*2],selected.values[env*2+1],third};
        if(active){
            auto verdict=InactiveContextVerdict::Matches;
            for(size_t i=0;i<5;++i){
                const auto& row=(*active)[env*5+i];
                if(!row[0])continue; // absent/zero evidence is not a nonzero palette
                const InactiveLegendContext original={LegendPaletteContext{row[2],row[3],row[4]},
                    LegendPaletteContext{row[2],row[3],row[4]}};
                const auto check=InactivePaletteContextVerdict(original,env,current);
                if(check==InactiveContextVerdict::Different)verdict=check;
                else if(check==InactiveContextVerdict::Unknown&&verdict==InactiveContextVerdict::Matches)verdict=check;
            }
            if(verdict!=InactiveContextVerdict::Matches)issues.push_back({env!=0,false,verdict});
        }
        if(inactive&&HasInactivePaletteGroup(*inactive,env)){
            const auto verdict=InactivePaletteContextVerdict(context,env,current);
            if(verdict!=InactiveContextVerdict::Matches)issues.push_back({env!=0,true,verdict});
        }
    }
    return issues;
}
// Only saved evidence is qualified here. An inactive source does not
// invalidate an independently recorded first-position configuration.
template<class Json> bool SavedStancePositionContextMatches(const Json& data,const Json& legends,
    uint32_t third,size_t env,size_t position){
    if(env>1||position>1||!third||(UnresolvedStanceEnvironments(data)&(1u<<env)))return false;
    const auto pair=JsonCompanionSlots(legends,255);
    const LegendPaletteContext current={pair.values[env*2],pair.values[env*2+1],third};
    if(!KnownLegendPaletteContext(current))return false;
    if(position&&data.contains(StanceBarKey(env,1))){
        const auto recorded=ManualSecondStanceContext(data.at(StanceBarKey(env,1)));
        if(!recorded||*recorded!=current)return false;
    }
    if(!position&&data.contains("rev_active_palettes")&&!ReadPaletteEvidence(data))return false;
    if(position&&data.contains("inactive_rev_skills")&&!ReadInactivePalettes(data))return false;
    const auto issues=RecordedPaletteContextIssues(data,legends,third);
    return std::none_of(issues.begin(),issues.end(),[&](const auto& issue){
        return issue.aquatic==(env!=0)&&issue.inactive==(position!=0);
    });
}
enum class SavedStanceBarState { Missing, Unresolved, Malformed, Current, Retained, InactiveEvidence };
struct SavedStanceBarProjection {
    SavedStanceBarState state=SavedStanceBarState::Missing;
    std::array<DisplaySlot,5> slots{};
    bool nativeEvidence=false;
};
template<class Json> SavedStanceBarProjection ProjectSavedStanceBar(const Json& data,uint32_t third,size_t env,size_t position){
    SavedStanceBarProjection out;
    if(env>1||position>1||!data.is_object())return out;
    if(UnresolvedStanceEnvironments(data)&(1u<<env)){
        out.state=SavedStanceBarState::Unresolved;return out;
    }
    const auto* key=StanceBarKey(env,position);
    if(position&&!data.contains(key)){
        const auto inactive=ReadInactivePalettes(data);
        if(data.contains("inactive_rev_skills")&&!inactive)out.state=SavedStanceBarState::Malformed;
        else if(inactive&&HasInactivePaletteGroup(*inactive,env))out.state=SavedStanceBarState::InactiveEvidence;
        return out;
    }
    const auto active=ReadPaletteEvidence(data);
    if((data.contains(key)&&!data.at(key).is_object())||
       (!position&&data.contains("rev_active_palettes")&&!active)||
       (position&&data.contains(key)&&!ManualSecondStanceContext(data.at(key)))){
        out.state=SavedStanceBarState::Malformed;return out;
    }
    out.nativeEvidence=!position&&HasPaletteBarEvidence(active,env!=0);
    out.slots=position?JsonDisplayBar(data.value(key,Json::object())):
        JsonPaletteDisplayBar(data.value(key,Json::object()),active,env!=0);
    const bool observed=std::any_of(out.slots.begin(),out.slots.end(),[](const auto& slot){
        return slot.evidence!=SlotEvidence::Unrecorded;
    });
    if(!observed&&!out.nativeEvidence)return out;
    out.state=SavedStancePositionContextMatches(data,data.value("legend_codes",Json::array()),third,env,position)?
        SavedStanceBarState::Current:SavedStanceBarState::Retained;
    return out;
}
// Optional saved environments remain visible for explicit empty slots,
// unresolved selections and archived evidence. Editing and authenticated
// live rendering retain their separate unconditional environment policy.
template<class Json> bool SavedStanceEnvironmentVisible(const Json& data,const CompanionProjection& slots,size_t env){
    if(env>1)return false;
    for(size_t i=env*2;i<env*2+2;++i)if(slots.Known(i)||slots.Unresolved(i)||slots.values[i])return true;
    if(ProjectSavedStanceBar(data,0,env,0).state!=SavedStanceBarState::Missing||
       ProjectSavedStanceBar(data,0,env,1).state!=SavedStanceBarState::Missing)return true;
    if(data.contains("rev_stance_archive")){
        const auto& archive=data.at("rev_stance_archive");
        if(!archive.is_array())return true;
        for(const auto& row:archive){
            if(!row.is_object()||!row.contains("environment"))return true;
            const auto slot=JsonDisplaySlot(row.at("environment"),1);
            if(slot.evidence==SlotEvidence::Unrecorded||slot.id==env)return true;
        }
    }
    return false;
}
template<class Json> bool HasDifferentRecordedPaletteContext(const Json& skills,const Json& legends,uint32_t third){
    const auto issues=RecordedPaletteContextIssues(skills,legends,third);
    return std::any_of(issues.begin(),issues.end(),[](const auto& issue){
        return issue.verdict==InactiveContextVerdict::Different;
    });
}
inline std::string LegendContextWarning(uint32_t canonicalCode,const EliteContext& context) {
    if(LegendSpecialization(canonicalCode,context)!=ContextVerdict::Incompatible)return {};
    return std::string("Legend requires ")+LegendRequiredElite(canonicalCode);
}
template<class Json> std::vector<std::string> RevenantContextWarnings(const Json& raw,
    const EliteContext& elite,std::optional<uint32_t> selectedElite,
    const std::function<uint32_t(uint32_t)>& canonical,
    const std::function<std::optional<uint32_t>(uint32_t)>& requiredElite,
    const std::function<std::optional<bool>(uint32_t)>& noUnderwater) {
    std::vector<std::string> out;
    if(!raw.is_object()||!raw.contains("profession")||raw.at("profession")!="Revenant")return out;
    auto label=[](bool aquatic){return aquatic?"Aquatic":"Terrestrial";};
    for(const auto& issue:RecordedPaletteContextIssues(raw,raw.value("legend_codes",Json::array()),ThirdSpecialization(raw))){
        out.push_back(std::string(label(issue.aquatic))+(issue.inactive?" inactive":" active")+
            (issue.verdict==InactiveContextVerdict::Different?
                " recorded palette belongs to a different legend/specialization context; original evidence retained.":
                " recorded palette context is unverified; original evidence retained."));
    }
    if(raw.contains("legend_codes")){
        const auto slots=JsonCompanionSlots(raw.at("legend_codes"),255);
        for(int i=0;i<4;++i){
            const auto warning=LegendContextWarning(canonical(slots.values[i]),elite);
            if(!warning.empty())out.push_back(std::string(label(i>=2))+" legend "+std::to_string(i%2+1)+": "+warning);
        }
    }
    for(int env=0;env<2;++env){
        const char* key=env?"aquatic_skills":"skills";
        if(!raw.contains(key))continue;
        const auto slots=JsonDisplayBar(raw.at(key));
        for(std::size_t i=0;i<slots.size();++i)if(slots[i].id){
            const auto id=slots[i].id;
            const auto prefix=std::string(label(env!=0))+" "+SlotLabel(i)+": ";
            const auto spec=requiredElite(id);
            if(spec&&SkillSpecialization(*spec,selectedElite)==ContextVerdict::Incompatible)
                out.push_back(prefix+"requires a different elite specialization");
            if(env&&noUnderwater(id).value_or(false))
                out.push_back(prefix+"skill is marked NoUnderwater");
        }
    }
    return out;
}
// One width policy for read-only bars, editable bars and catalog strips.
inline int IconColumns(float available,float size,float spacing,int maximum) {
    if(maximum<1||size<=0||spacing<0||available<=0)return 1;
    const float pitch=size+spacing;
    if(available+spacing>=pitch*maximum)return maximum;
    return std::max(1,static_cast<int>((available+spacing)/pitch));
}

template<class Json> std::optional<bool> NoUnderwaterFlag(const Json& row) {
    if(!row.is_object()||!row.contains("flags")||!row.at("flags").is_array())return std::nullopt;
    bool restricted=false;
    for(const auto& flag:row.at("flags")){
        if(!flag.is_string())return std::nullopt;
        if(flag=="NoUnderwater")restricted=true;
    }
    return restricted;
}
inline bool EnvironmentChoiceAllowed(bool aquatic,std::optional<bool> noUnderwater) {
    return !aquatic||!noUnderwater.value_or(false);
}
// New ordinary selections require positive cached eligibility. Revenant
// is legend-driven and must not use this generic mutation policy.
inline bool OrdinarySkillChoiceAllowed(const std::string& profession,const std::string& role,
    const std::vector<uint32_t>& specializations,bool aquatic,uint32_t id,
    const std::string& skillRole,const std::vector<std::string>& skillProfessions,
    uint32_t requiredElite,std::optional<bool> noUnderwater) {
    if(profession.empty()||profession=="Revenant")return false;
    if(!id)return true; // explicit clear
    if((role!="Heal"&&role!="Utility"&&role!="Elite")||skillRole!=role)return false;
    if(std::find(skillProfessions.begin(),skillProfessions.end(),profession)==skillProfessions.end())return false;
    if(requiredElite&&std::find(specializations.begin(),specializations.end(),requiredElite)==specializations.end())return false;
    return !aquatic||(noUnderwater.has_value()&&!*noUnderwater);
}
// A context transition must distinguish incompatible recorded selections
// from temporarily unavailable metadata. New choices stay strict.
inline ContextVerdict OrdinarySkillContextVerdict(const std::string& profession,const std::string& role,
    std::optional<uint32_t> selectedElite,bool aquatic,uint32_t id,
    const std::string& skillRole,const std::vector<std::string>& skillProfessions,
    uint32_t requiredElite,std::optional<bool> noUnderwater){
    if(!id)return ContextVerdict::Compatible;
    if(profession.empty()||profession=="Revenant"||skillRole.empty())return ContextVerdict::Unknown;
    if(skillRole!=role||std::find(skillProfessions.begin(),skillProfessions.end(),profession)==skillProfessions.end())
        return ContextVerdict::Incompatible;
    if(requiredElite&&selectedElite&&requiredElite!=*selectedElite)return ContextVerdict::Incompatible;
    if(aquatic&&noUnderwater.value_or(false))return ContextVerdict::Incompatible;
    if((requiredElite&&!selectedElite)||(aquatic&&!noUnderwater))return ContextVerdict::Unknown;
    return OrdinarySkillChoiceAllowed(profession,role,EligibleEliteIds(selectedElite),aquatic,id,
        skillRole,skillProfessions,requiredElite,noUnderwater)?ContextVerdict::Compatible:ContextVerdict::Incompatible;
}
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
    for(int i=0;i<3;++i)if(before[i]!=after[i]){lines[i]={};lines[i].spec_id=after[i];}
    return before!=after;
}
template<class Line,class Json> std::array<Line,3> JsonSpecializationLines(const Json& data){
    std::array<Line,3> result{};
    if(!data.is_object()||!data.contains("specializations")||!data.at("specializations").is_array())return result;
    const auto& lines=data.at("specializations");
    for(size_t i=0;i<3&&i<lines.size();++i){
        if(!lines[i].is_object())continue;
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
    if(before==after)return false;
    for(int i=0;i<3;++i)if(before[i]!=after[i]){
        while(lines.size()<=static_cast<size_t>(i))lines.push_back(Json::object());
        if(!lines[i].is_object())return false;
        auto& line=lines[i];
        if(line.contains("traits")&&!line.at("traits").is_array())return false;
        line["id"]=after[i];
        auto traits=line.value("traits",Json::array());
        while(traits.size()<3)traits.push_back(0);
        for(int t=0;t<3;++t)traits[t]=0;
        line["traits"]=std::move(traits);
    }
    data["specializations"]=std::move(lines);return true;
}
template<class Json> bool SetJsonTrait(Json& data,int slot,int tier,int value){
    if(slot<0||slot>=3||tier<0||tier>=3||!data.contains("specializations")||!data.at("specializations").is_array())return false;
    auto& lines=data["specializations"];
    if(lines.size()<=static_cast<size_t>(slot)||!lines[slot].is_object())return false;
    auto& line=lines[slot];
    if(line.contains("traits")&&!line.at("traits").is_array())return false;
    auto traits=line.value("traits",Json::array());
    if(traits.size()>static_cast<size_t>(tier)&&traits[tier]==value)return false;
    while(traits.size()<=static_cast<size_t>(tier))traits.push_back(0);
    traits[tier]=value;line["traits"]=std::move(traits);return true;
}

template<class Utilities> bool SetUtility(Utilities& u,int index,uint32_t next) {
    if(index<0||index>=3)return false;
    const auto previous=u[index];
    if(previous==next)return false;
    if(next)for(int i=0;i<3;++i)if(i!=index&&u[i]==next)u[i]=previous;
    u[index]=next;return true;
}
template<class Bar> bool SetSlot(Bar& bar,int slot,uint32_t next) {
    if(slot>=1&&slot<=3)return SetUtility(bar.utilities,slot-1,next);
    if(slot!=0&&slot!=4)return false;
    auto& field=slot==0?bar.heal:bar.elite;
    if(field==next)return false;
    field=next;return true;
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
            if(marks[i]&&slots[i].id==marks[i])SetSlot(bar,static_cast<int>(i),0);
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
        if(*required&&*required!=*after&&SetSlot(bar,static_cast<int>(i),0))++cleared;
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
    const auto before=DisplayBar(bar);
    const bool changed=SetSlot(bar,slot,next);
    const bool retired=RetirePaletteEdits(evidence,aquatic,before,DisplayBar(bar),
        static_cast<uint8_t>(1u<<slot));
    return changed||retired;
}
// Native JSON adapter: retain sparse and trailing fields; pad only on an
// explicit utility edit, and retire exactly the changed wire positions.
template<class Json> bool SetJsonSlotWithPaletteEvidence(Json& data,bool aquatic,int slot,uint32_t next){
    if(!data.is_object()||slot<0||slot>=5)return false;
    const char* key=aquatic?"aquatic_skills":"skills";
    if(data.contains(key)&&!data.at(key).is_object())return false;
    Json bar=data.value(key,Json::object());
    const auto before=JsonDisplayBar(bar);
    auto evidence=ReadPaletteEvidence(data);
    const auto displayed=WithPaletteEvidence(before[slot],evidence,aquatic,slot,false);
    if(displayed.id==next&&displayed.evidence!=SlotEvidence::Unresolved)return false;
    if(slot==0||slot==4)bar[slot==0?"heal":"elite"]=next;
    else{
        Json utilities=bar.contains("utilities")&&bar.at("utilities").is_array()?bar.at("utilities"):Json::array();
        while(utilities.size()<3)utilities.push_back(0);
        SetUtility(utilities,slot-1,next);
        bar["utilities"]=std::move(utilities);
    }
    if(RetirePaletteEdits(evidence,aquatic,before,JsonDisplayBar(bar),static_cast<uint8_t>(1u<<slot)))
        data["rev_active_palettes"]=*evidence;
    data[key]=std::move(bar);
    return true;
}
}
