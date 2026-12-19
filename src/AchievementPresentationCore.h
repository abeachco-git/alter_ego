#pragma once
#include "AchievementDefinitionCore.h"
#include <algorithm>
#include <optional>
#include <cstdint>
#include <set>
#include <string>

namespace AlterEgo::AchievementPresentation {
// Resolved presentation facts. Optional fields remain unknown except
// for documented sparse full-account absence and positive local observations.
struct Progress {
    std::optional<int> current,repeated;
    std::optional<bool> done,unlocked;
};
// Missing rows in a successful full account response represent unstarted
// achievements, unlike absent fields in a present row or no snapshot.
inline Progress ResolveProgress(bool fullSnapshot,const Progress* verified,const Progress* projected){
    Progress out;
    if(verified)out=*verified;
    else if(fullSnapshot){out.done=false;out.current=0;out.repeated=0;}
    if(projected){
        // Current progress belongs to a repeat cycle, not a lifetime counter.
        // A newer projected cycle may begin at exactly zero. Conversely, an
        // older projected cycle must not contribute progress or completion.
        if(projected->repeated&&*projected->repeated>out.repeated.value_or(0)){
            out.repeated=projected->repeated;
            out.current=projected->current;
            out.done=projected->done;
            return out;
        }
        if(out.repeated&&projected->repeated&&*projected->repeated<*out.repeated)
            return out;
        if(projected->done&&(!out.current||!projected->current||*projected->current>=*out.current||*projected->done))
            out.done=projected->done;
        if(projected->current&&(!out.current||*projected->current>*out.current))
            out.current=projected->current;
        if(!out.repeated&&projected->repeated)out.repeated=projected->repeated;
    }
    return out;
}
inline bool ObservationInPeriod(int64_t baselineUs,int64_t eventUs,int64_t epoch){
    return epoch>0&&baselineUs>0&&eventUs>=baselineUs&&baselineUs/1000000>=epoch;
}
// A local notification can supplement an observation issued before it, not
// override a later authoritative full snapshot (including a period reset).
inline bool RetainLocalProgress(int64_t eventUs,int64_t sourceUs,
                                int localCycle,int localCurrent,bool localDone,
                                int sourceCycle,int sourceCurrent,bool sourceDone){
    if(eventUs<=0||sourceUs<=0||sourceUs>=eventUs)return false;
    if(localCycle!=sourceCycle)return localCycle>sourceCycle;
    return localCurrent>sourceCurrent||(localCurrent==sourceCurrent&&localDone&&!sourceDone);
}
struct Points {
    bool applicable=true;
    std::optional<int64_t> earned,remaining,total;
};
inline bool Recurring(const AchievementDefinitions::Definition& d){
    using AchievementDefinitions::HasFlag;
    return HasFlag(d,"Daily")||HasFlag(d,"Weekly")||HasFlag(d,"Monthly");
}
inline int64_t TierPoints(const AchievementDefinitions::Definition& d,int current){
    int64_t earned=0;
    if(d.tiers)for(const auto& tier:*d.tiers)if(current>=tier.count)earned+=tier.points;
    return earned;
}
inline Points Calculate(const AchievementDefinitions::Definition& d,const Progress& p){
    Points out;
    if(Recurring(d)){out.applicable=false;return out;}
    if(!d.tiers)return out;
    const bool repeatable=AchievementDefinitions::HasFlag(d,"Repeatable");
    if(!repeatable){
        out.total=d.total_ap;
        if(d.total_ap==0||p.done.value_or(false))out.earned=d.total_ap;
        else if(p.current)out.earned=TierPoints(d,*p.current);
    }else{
        // A negative cap is valid source data, not a numerical lifetime total.
        // Repeated cycles and current-tier progress are separate source values.
        if(d.point_cap&&*d.point_cap>=0)out.total=*d.point_cap;
        if(out.total==0)out.earned=0;
        else if(p.repeated&&p.current)
            out.earned=int64_t(*p.repeated)*d.total_ap+TierPoints(d,*p.current);
    }
    if(out.total&&out.earned){
        out.earned=std::clamp<int64_t>(*out.earned,0,*out.total);
        out.remaining=*out.total-*out.earned;
    }
    return out;
}
enum Filter : unsigned {
    Incomplete=1u<<0,InProgress=1u<<1,Mastery=1u<<2,Title=1u<<3,Item=1u<<4,
    Repeatable=1u<<5,Locked=1u<<6,RemainingAP=1u<<7
};
inline constexpr unsigned AllFilters=(1u<<8)-1;
// Stable chip identity and popup labels share the existing AND-mask semantics.
struct FilterOption {unsigned flag;const char* id;const char* label;};
inline constexpr FilterOption FilterOptions[]={
    {Incomplete,"incomplete","Incomplete"},{InProgress,"in_progress","In progress"},
    {Mastery,"mastery","Awards mastery points"},{Title,"title","Awards a title"},
    {Item,"item","Awards items"},{Repeatable,"repeatable","Repeatable"},
    {Locked,"locked","Locked"},{RemainingAP,"remaining_ap","Has remaining AP"}
};
// Adapt the existing persisted AND mask to the shared multiselect control.
inline std::set<std::string> SelectedFilterIds(unsigned mask){
    std::set<std::string> ids;
    for(const auto& option:FilterOptions)if(mask&option.flag)ids.insert(option.id);
    return ids;
}
inline unsigned FilterMaskForIds(const std::set<std::string>& ids){
    unsigned mask=0;
    for(const auto& option:FilterOptions)if(ids.count(option.id))mask|=option.flag;
    return mask;
}
inline bool HasReward(const AchievementDefinitions::Definition& d,const char* type){
    if(!d.rewards)return false;
    return std::any_of(d.rewards->begin(),d.rewards->end(),[&](const auto& r){return r.type==type;});
}
inline bool Matches(unsigned filters,const AchievementDefinitions::Definition* d,const Progress& p,
                    bool projectedComplete,bool completionKnown){
    if(!filters)return true;
    if((filters&Incomplete)&&(!completionKnown||projectedComplete))return false;
    if((filters&InProgress)&&(!p.current||*p.current<=0||projectedComplete))return false;
    if((filters&Locked)&&(!p.unlocked||*p.unlocked))return false;
    const unsigned needsDefinition=Mastery|Title|Item|Repeatable|RemainingAP;
    if((filters&needsDefinition)&&!d)return false;
    if((filters&Mastery)&&!HasReward(*d,"Mastery"))return false;
    if((filters&Title)&&!HasReward(*d,"Title"))return false;
    if((filters&Item)&&!HasReward(*d,"Item"))return false;
    if((filters&Repeatable)&&!AchievementDefinitions::HasFlag(*d,"Repeatable"))return false;
    if((filters&RemainingAP)&&Calculate(*d,p).remaining.value_or(0)<=0)return false;
    return true;
}
enum class ObjectiveKind { Unknown,Text,Item,Skin,Miniature,Recipe,Achievement };
struct Objective {
    ObjectiveKind kind=ObjectiveKind::Unknown;
    uint32_t id=0;
    std::string label,entityName;
};
inline ObjectiveKind BitKind(const std::string& type){
    if(type=="Item")return ObjectiveKind::Item;
    if(type=="Skin")return ObjectiveKind::Skin;
    if(type=="Minipet")return ObjectiveKind::Miniature;
    if(type=="Recipe")return ObjectiveKind::Recipe;
    if(type=="Text")return ObjectiveKind::Text;
    return ObjectiveKind::Unknown;
}
inline const char* KindLabel(ObjectiveKind kind){
    switch(kind){
        case ObjectiveKind::Item:return "Item";
        case ObjectiveKind::Skin:return "Skin";
        case ObjectiveKind::Miniature:return "Miniature";
        case ObjectiveKind::Recipe:return "Recipe";
        default:return "Objective";
    }
}
// Duplicate names are ambiguous, never selected by iteration order.
template<class Map> inline void ObserveName(Map& names,const std::string& name,uint32_t id){
    if(name.empty()||!id)return;
    const auto result=names.emplace(name,id);
    if(!result.second&&result.first->second!=id)result.first->second=0;
}
template<class Map> inline uint32_t UniqueTextMatch(const Map& names,const std::string& name,const std::string& parent){
    if(name.empty()||name==parent)return 0;
    const auto a=names.find(name);
    const auto b=parent.empty()?names.end():names.find(parent+": "+name);
    if((a!=names.end()&&!a->second)||(b!=names.end()&&!b->second))return 0;
    if(a!=names.end()&&b!=names.end()&&a->second!=b->second)return 0;
    return a!=names.end()?a->second:b!=names.end()?b->second:0;
}
template<class Lookup,class TextMatch>
inline Objective ResolveObjective(const AchievementDefinitions::Bit& bit,size_t ordinal,Lookup lookup,TextMatch match){
    Objective out;out.kind=BitKind(bit.type);
    if(out.kind==ObjectiveKind::Text&&!bit.text.empty()){
        out.label=bit.text;out.id=match(bit.text);
        if(out.id)out.kind=ObjectiveKind::Achievement;
        return out;
    }
    if(out.kind!=ObjectiveKind::Unknown&&out.kind!=ObjectiveKind::Text&&bit.item_id){
        out.id=bit.item_id;out.entityName=lookup(out.kind,out.id);
        out.label=!out.entityName.empty()?out.entityName:!bit.text.empty()?bit.text:
            std::string(KindLabel(out.kind))+" #"+std::to_string(out.id);
    }else out.label=bit.text.empty()?"Step "+std::to_string(ordinal+1):bit.text;
    return out;
}
// ArenaNet retains unused text-bit slots for stable account bit indices.
// Hide only a structurally surplus set of explicitly blank text objectives.
// An empty/missing type (e.g. recipe unlocks), a real ID, or a required
// anonymous objective is not evidence of an unused slot.
struct ObjectiveVisibility {
    size_t count=0;
    bool hideBlankText=false;
    static bool BlankText(const AchievementDefinitions::Bit& bit){
        return bit.type=="Text"&&!bit.item_id&&bit.text.empty();
    }
    bool Includes(const AchievementDefinitions::Bit& bit) const{
        return !hideBlankText||!BlankText(bit);
    }
};
inline ObjectiveVisibility VisibleObjectives(const AchievementDefinitions::Definition& d){
    ObjectiveVisibility out{d.bits.size(),false};
    if(d.max_count<=0||static_cast<size_t>(d.max_count)>=d.bits.size())return out;
    const auto blank=static_cast<size_t>(std::count_if(d.bits.begin(),d.bits.end(),ObjectiveVisibility::BlankText));
    if(blank&&d.bits.size()-blank>=static_cast<size_t>(d.max_count)){
        out.count-=blank;out.hideBlankText=true;
    }
    return out;
}
enum class BitState { Unknown,Incomplete,Complete };
inline BitState ObjectiveState(bool reportedComplete,bool listKnown){
    return reportedComplete?BitState::Complete:listKnown?BitState::Incomplete:BitState::Unknown;
}
// Completion is sufficient only for a fixed, all-objective achievement.
// A completed subset achievement may omit its individual source bits.
inline BitState ObjectiveState(const AchievementDefinitions::Definition& d,
                               bool verifiedDone,bool reportedComplete,bool listKnown){
    if(reportedComplete)return BitState::Complete;
    if(verifiedDone&&!Recurring(d)&&!AchievementDefinitions::HasFlag(d,"Repeatable")){
        if(d.max_count>0&&static_cast<size_t>(d.max_count)==d.bits.size())
            return BitState::Complete;
        return BitState::Unknown;
    }
    return ObjectiveState(false,listKnown);
}
inline BitState ResolvedObjectiveState(const AchievementDefinitions::Definition& d,const Progress& p,
                                       bool reportedComplete,bool listKnown){
    const bool zero=p.done.has_value()&&!*p.done&&p.current==0;
    return ObjectiveState(d,p.done.value_or(false),reportedComplete,listKnown||zero);
}
inline std::optional<int> ObjectiveCount(const AchievementDefinitions::Definition& d,const Progress& p,int maximum){
    if(maximum<=0)return std::nullopt;
    if(p.done.value_or(false)&&!AchievementDefinitions::HasFlag(d,"Repeatable"))return maximum;
    if(p.current)return std::clamp(*p.current,0,maximum);
    return std::nullopt;
}
inline BitState TierState(const AchievementDefinitions::Definition& d,const Progress& p,int count){
    if(!AchievementDefinitions::HasFlag(d,"Repeatable")&&p.done.value_or(false))
        return BitState::Complete;
    if(!p.current)return BitState::Unknown;
    return *p.current>=count?BitState::Complete:BitState::Incomplete;
}
struct CategoryPoints {
    int64_t earned=0,remaining=0,total=0;
    size_t known=0,unknown=0,recurring=0;
    void Add(const AchievementDefinitions::Definition* d,const Progress& p){
        if(!d){++unknown;return;}
        const auto points=Calculate(*d,p);
        if(!points.applicable){++recurring;return;}
        if(!points.remaining||!points.earned||!points.total){++unknown;return;}
        earned+=*points.earned;remaining+=*points.remaining;total+=*points.total;++known;
    }
};
}
