#pragma once
#include "AchievementDefinitionCore.h"
#include <algorithm>
#include <optional>
#include <cstdint>

namespace AlterEgo::AchievementPresentation {
// Raw authenticated evidence only. Defaults from the optimistic browser
// projection are not observations of optional source fields.
struct Progress {
    std::optional<int> current,repeated;
    std::optional<bool> done,unlocked;
};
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
