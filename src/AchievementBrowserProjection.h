#pragma once
#include "AchievementView.h"
#include "SearchCore.h"
#include <algorithm>
#include <utility>
namespace AlterEgo::AchievementView {
// Cached callers rebuild this projection only when query, catalog or filters change.
// All eligible candidates compete before the visible limit is applied.
struct AchievementSearchResults {
    std::vector<uint32_t> ids;
    bool truncated=false;
};
inline std::string SearchPhrase(const std::vector<std::string>& words){
    std::string phrase;
    for(const auto& word:words){if(!phrase.empty())phrase+=' ';phrase+=word;}
    return phrase;
}
template<class Matches>
AchievementSearchResults RankAchievementSearch(const AchFrame& frame,const std::vector<std::string>& words,
                                               size_t limit,Matches&& matches){
    AchievementSearchResults result;
    if(words.empty()||!frame.catalog||!frame.groups)return result;
    const auto phrase=SearchPhrase(words);
    struct Candidate {unsigned rank;std::string name;uint32_t id;};
    std::vector<Candidate> candidates;
    for(const auto& [id,name]:frame.catalog->names){
        if(!AchievementNames::SearchableName(name))continue;
        const auto cat=frame.groups->idToCategory.find(id);
        if(cat!=frame.groups->idToCategory.end()&&frame.groups->hiddenCats.count(cat->second))continue;
        const auto normalized=SearchPhrase(Search::Words(name));
        unsigned rank=4;
        if(normalized==phrase)rank=0;
        else if(normalized.rfind(phrase,0)==0)rank=1;
        else if(normalized.find(phrase)!=std::string::npos)rank=2;
        else{
            Search::PreparedField prepared(name);
            const bool literal=std::all_of(words.begin(),words.end(),[&](const auto& word){return prepared.Match(word,false);});
            if(literal)rank=3;
            else if(!std::all_of(words.begin(),words.end(),[&](const auto& word){return prepared.Match(word);})){
                const auto def=frame.catalog->defs.find(id);
                if(def==frame.catalog->defs.end()||!def->second||
                    !Search::MatchesFields(words,{name,def->second->description,def->second->requirement}))continue;
            }
        }
        if(matches(id))candidates.push_back({rank,normalized,id});
    }
    const auto less=[](const Candidate& a,const Candidate& b){
        if(a.rank!=b.rank)return a.rank<b.rank;
        if(a.name!=b.name)return a.name<b.name;
        return a.id<b.id;
    };
    result.truncated=candidates.size()>limit;
    const auto count=std::min(limit,candidates.size());
    std::partial_sort(candidates.begin(),candidates.begin()+count,candidates.end(),less);
    result.ids.reserve(count);
    for(size_t i=0;i<count;++i)result.ids.push_back(candidates[i].id);
    return result;
}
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
