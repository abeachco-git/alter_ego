#pragma once
#include "AchievementView.h"
#include <algorithm>
#include <utility>
namespace AlterEgo::AchievementView {
struct CategoryStats {
    int done=0,total=0;
    bool hasAny=false;
    void Add(CategoryStats other){done+=other.done;total+=other.total;hasAny=hasAny||other.hasAny;}
    bool Complete()const{return total>0&&done==total;}
};
struct BrowserGroup {
    size_t index=0;
    CategoryStats stats;
    std::vector<uint32_t> categories;
};
// Retain immutable publications; cached rows contain only identities.
class BrowserTreeProjection {
    std::shared_ptr<const AchGroupsFrame> groups_;
    std::shared_ptr<const std::unordered_map<uint32_t,AchProgress>> progress_;
    std::shared_ptr<const Cache::AchievementSnapshot> verified_;
    uint64_t visit_=0,groupsRevision_=0,progressRevision_=0;
    bool hide_=false;
    std::vector<uint32_t> main_,daily_;
    std::unordered_map<uint32_t,CategoryStats> stats_;
    CategoryStats StatsFor(uint32_t id,const AchFrame& frame){
        const auto found=stats_.find(id);if(found!=stats_.end())return found->second;
        CategoryStats stats;
        const auto cat=frame.groups->categories.find(id);
        if(cat!=frame.groups->categories.end()){
            stats.total=static_cast<int>(cat->second.achievements.size());
            for(auto aid:cat->second.achievements){
                const auto p=ResolvedAchievementProgress(frame,aid);
                if(p.done){stats.hasAny=true;if(*p.done)++stats.done;}
            }
        }
        stats_.emplace(id,stats);return stats;
    }
public:
    std::vector<BrowserGroup> groups;
    std::vector<uint32_t> activeMain;
    CategoryStats eventStats;
    CategoryStats Stats(uint32_t id)const{
        const auto it=stats_.find(id);return it==stats_.end()?CategoryStats{}:it->second;
    }
    bool Update(const AchFrame& frame,uint64_t visit,bool hide){
        if(groups_==frame.groups&&progress_==frame.progress&&verified_==frame.verifiedProgress&&visit_==visit&&groupsRevision_==frame.groupsRevision&&
           progressRevision_==frame.progressRevision&&hide_==hide&&main_==frame.activeMain&&daily_==frame.activeDaily)return false;
        BrowserTreeProjection next;
        next.groups_=frame.groups;next.progress_=frame.progress;next.verified_=frame.verifiedProgress;next.visit_=visit;
        next.groupsRevision_=frame.groupsRevision;next.progressRevision_=frame.progressRevision;
        next.hide_=hide;next.main_=frame.activeMain;next.daily_=frame.activeDaily;
        const auto visible=[&](uint32_t id){
            const auto cat=frame.groups->categories.find(id);
            return cat!=frame.groups->categories.end()&&!cat->second.name.empty()&&
                (!hide||!next.StatsFor(id,frame).Complete());
        };
        for(auto id:frame.activeMain)if(visible(id)){
            next.activeMain.push_back(id);next.eventStats.Add(next.StatsFor(id,frame));
        }
        const std::unordered_set<uint32_t> activeDailySet(frame.activeDaily.begin(),frame.activeDaily.end());
        for(size_t index=0;index<frame.groups->groups.size();++index){
            const auto& group=frame.groups->groups[index];
            if(group.name.empty()||group.name=="Character Adventure Guide")continue;
            const bool daily=group.name=="Daily";
            BrowserGroup row;row.index=index;
            std::vector<uint32_t> sorted;
            for(auto id:group.categories){
                if(frame.groups->hiddenCats.count(id)||!visible(id))continue;
                sorted.push_back(id);row.stats.Add(next.StatsFor(id,frame));
            }
            if(daily)for(auto id:frame.activeDaily)if(visible(id)){
                row.categories.push_back(id);next.StatsFor(id,frame);
            }
            if(hide&&sorted.empty()&&row.categories.empty())continue;
            std::sort(sorted.begin(),sorted.end(),[&](uint32_t a,uint32_t b){
                return frame.groups->categories.at(a).order<frame.groups->categories.at(b).order;
            });
            for(auto id:sorted)if(!daily||!activeDailySet.count(id))row.categories.push_back(id);
            next.groups.push_back(std::move(row));
        }
        *this=std::move(next);return true;
    }
};
class CategoryMembershipProjection {
    AchFrame source_;
    uint64_t visit_=0;
    uint32_t category_=0;
    unsigned filters_=0;
    bool hide_=false,ready_=false;
public:
    std::vector<uint32_t> ids;
    template<class Matches>
    bool Update(const AchFrame& frame,uint64_t visit,uint32_t category,bool hide,unsigned filters,Matches&& matches){
        if(ready_&&visit_==visit&&category_==category&&hide_==hide&&filters_==filters&&
           source_.catalog==frame.catalog&&source_.groups==frame.groups&&source_.progress==frame.progress&&
           source_.verifiedProgress==frame.verifiedProgress&&source_.catalogRevision==frame.catalogRevision&&
           source_.groupsRevision==frame.groupsRevision&&source_.progressRevision==frame.progressRevision)return false;
        std::vector<uint32_t> next;
        const auto cat=frame.groups->categories.find(category);
        if(cat!=frame.groups->categories.end())for(auto id:cat->second.achievements){
            if(hide&&ResolvedAchievementProgress(frame,id).done.value_or(false))continue;
            if(matches(filters,frame,id))next.push_back(id);
        }
        source_={};source_.catalog=frame.catalog;source_.groups=frame.groups;source_.progress=frame.progress;
        source_.verifiedProgress=frame.verifiedProgress;source_.catalogRevision=frame.catalogRevision;
        source_.groupsRevision=frame.groupsRevision;source_.progressRevision=frame.progressRevision;
        ids=std::move(next);visit_=visit;category_=category;hide_=hide;filters_=filters;ready_=true;return true;
    }
};
}
