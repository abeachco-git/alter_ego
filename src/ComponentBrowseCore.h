#pragma once
#include <algorithm>
#include <cctype>
#include <set>
#include <string>
#include <tuple>
#include <map>
#include <vector>
#include <cstdint>
#include "SearchCore.h"

namespace AlterEgo::ComponentBrowse {
// Indices borrow no JSON references. Generation identifies the exact
// composable projection, including same-revision page-entry renewal.
class EquipmentSetProjection {
    uint64_t generation_=0;
    bool ready_=false;
    std::vector<std::string> words_;
public:
    std::map<std::string,size_t> byId;
    std::map<std::string,int> usage;
    std::vector<size_t> visible;
    std::map<std::string,std::vector<size_t>> users;
    template<class Doc>
    bool Update(uint64_t generation,const Doc& doc,const std::vector<std::string>& words){
        const bool changed=!ready_||generation_!=generation;
        if(!changed&&words_==words)return false;
        if(changed){
            byId.clear();usage.clear();users.clear();
            const auto& sets=doc.at("equipment_sets");
            for(size_t i=0;i<sets.size();++i)byId[sets[i].value("id",std::string())]=i;
            const auto& loadouts=doc.at("loadouts");
            for(size_t i=0;i<loadouts.size();++i){
                const auto id=loadouts[i].value("equipment_set_id",std::string());
                ++usage[id];users[id].push_back(i);
            }
        }
        visible.clear();
        const auto& sets=doc.at("equipment_sets");
        for(size_t i=0;i<sets.size();++i){
            const auto id=sets[i].value("id",std::string());
            if(AlterEgo::Search::Matches(sets[i].value("name",id),words))visible.push_back(i);
        }
        generation_=generation;words_=words;ready_=true;return true;
    }
};
inline bool MatchesKind(const std::set<std::string>& kinds,const std::string& kind){
    return kinds.empty()||kinds.count(kind)!=0;
}
struct SortKey {
    std::string name,id;
    int loadouts=0;
};
inline SortKey Key(std::string name,std::string id,int loadouts){
    for(char& c:name)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return {std::move(name),std::move(id),loadouts};
}
// Loadout count ties keep alphabetical order in either direction. IDs make
// identical display names deterministic without altering saved identities.
inline bool Less(const SortKey& a,const SortKey& b,bool usage,bool ascending){
    if(usage&&a.loadouts!=b.loadouts)return ascending?a.loadouts<b.loadouts:a.loadouts>b.loadouts;
    if(a.name!=b.name)return !usage&&!ascending?a.name>b.name:a.name<b.name;
    return a.id<b.id;
}
}
