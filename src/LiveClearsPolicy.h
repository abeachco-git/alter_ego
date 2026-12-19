#pragma once
// Current-period category membership and independently stamped native fields.
// Metadata and ArenaNet account completion are separate evidence owners.
#include "ClearsPublicRuntime.h"
#include "RefreshPrimitives.h"
#include "../include/gw2live_validation.hpp"
#include <array>
#include <climits>
#include <map>
#include <optional>
#include <set>

namespace AlterEgo::LiveClears {
using Entry=ClearsPublicRuntime::ClearEntry;
namespace F=RefreshEngine;
inline constexpr std::array<uint32_t,3> Categories{88,475,477};
template<class T> struct Fact {
    T value{};
    int64_t stamp=0;
    void Accept(T next,int64_t when){if(when>0&&when>=stamp){value=std::move(next);stamp=when;}}
    bool Fresh(int64_t now)const{return F::InGameFresh(stamp/F::MicrosPerSecond,now);}
};
struct Row {
    Fact<uint32_t> target,progress,completed;
    Fact<std::vector<bool>> bits;
    void Accept(const GWL_AchievementRow& r,int64_t stamp){
        if(r.required.state)target.Accept(r.required.value,stamp);
        if(r.progress.state)progress.Accept(r.progress.value,stamp);
        if(r.completed.state)completed.Accept(r.completed.value,stamp);
        // Map only the independently observed definition extent, never padding.
        if(r.definition_extent.state&&r.objective_word_count.state&&
           r.definition_extent.value<=r.objective_word_count.value*32u){
            std::vector<bool> next(r.definition_extent.value);
            for(size_t i=0;i<next.size();++i)next[i]=(r.objective_bits[i/32]>>(i%32))&1u;
            bits.Accept(std::move(next),stamp);
        }
    }
};
struct Category {
    int64_t epoch=0;
    Fact<std::vector<uint32_t>> membership;
    std::map<uint32_t,Row> rows;
    std::map<uint32_t,Entry> definitions;
    bool Accept(const GWL_AchievementPage& page,GWL_Status status,int64_t period,int64_t stamp){
        if(period<=0||stamp<=0)return false;
        if(epoch!=period){*this={};epoch=period;}
        std::set<uint32_t> seen;
        std::vector<uint32_t> ids;
        bool complete=status==GWL_OK&&page.start==0&&page.count==page.total;
        for(uint32_t i=0;i<page.count;++i){
            const auto& r=page.rows[i];
            if(r.position_state==GWL_SLOT_UNKNOWN)complete=false;
            if(r.position_state!=GWL_SLOT_OCCUPIED)continue;
            if(!seen.insert(r.achievement_id.value).second)return false;
            ids.push_back(r.achievement_id.value);
        }
        if(complete&&stamp>=membership.stamp){
            membership.Accept(ids,stamp);
            for(auto it=rows.begin();it!=rows.end();)if(!seen.count(it->first))it=rows.erase(it);else ++it;
        }
        for(uint32_t i=0;i<page.count;++i){
            const auto& r=page.rows[i];
            if(r.position_state==GWL_SLOT_OCCUPIED)
                rows[r.achievement_id.value].Accept(r,stamp);
        }
        return complete||!ids.empty();
    }
};
inline bool InSection(size_t section,uint32_t id){
    return section<2||(id==ClearsPublicEpoch::WeeklyStrikeId)==(section==3);
}
inline bool Rendered(size_t section,const Entry& e){
    return InSection(section,e.id)&&(section!=2||!e.bitNames.empty());
}
// All public names must be available before the existing section layout can
// distinguish wing/encounter/recommended positions. Unknown metadata never
// changes native membership or progress.
inline bool MetadataComplete(const Category& cat,size_t section){
    if(!cat.membership.stamp)return false;
    for(auto id:cat.membership.value)if(InSection(section,id)&&!cat.definitions.count(id))return false;
    return true;
}
inline std::optional<int64_t> CoverageStamp(const Category& cat,size_t section,int64_t now){
    if(!cat.membership.Fresh(now)||(section>=2&&!MetadataComplete(cat,section)))return {};
    auto oldest=cat.membership.stamp;
    for(auto id:cat.membership.value){
        if(!InSection(section,id))continue;
        const auto def=cat.definitions.find(id);
        if(section>=2&&(def==cat.definitions.end()||!Rendered(section,def->second)))continue;
        const auto found=cat.rows.find(id);
        if(found==cat.rows.end())return {};
        const auto& r=found->second;
        if(!r.completed.Fresh(now))return {};
        oldest=std::min(oldest,r.completed.stamp);
        if(section>=2){
            if(!r.bits.Fresh(now)||r.bits.value.size()!=def->second.bitNames.size())return {};
            oldest=std::min(oldest,r.bits.stamp);
        }
    }
    return oldest;
}
inline bool Covered(const Category& cat,size_t section,int64_t now){return CoverageStamp(cat,section,now).has_value();}
inline bool Overlay(Entry& e,const Row& row,int64_t apiUs,bool apiKnown,size_t section){
    const auto preferred=[&](int64_t native){return F::PreferInGame(native,apiKnown?apiUs:0);};
    bool doneKnown=apiKnown,bitsKnown=apiKnown;
    if(row.completed.stamp&&preferred(row.completed.stamp)){e.done=row.completed.value!=0;doneKnown=true;}
    if(row.progress.stamp&&row.progress.value<=INT32_MAX&&preferred(row.progress.stamp))e.current=static_cast<int32_t>(row.progress.value);
    // UI max is public final target, not necessarily the native tier target.
    if(section>=2&&row.bits.stamp&&row.bits.value.size()==e.bitNames.size()&&preferred(row.bits.stamp)){
        e.bitDone=row.bits.value;bitsKnown=true;
    }
    return doneKnown&&(section<2||bitsKnown);
}
}
