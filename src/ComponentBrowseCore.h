#pragma once
#include <algorithm>
#include <cctype>
#include <set>
#include <string>
#include <tuple>

namespace AlterEgo::ComponentBrowse {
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
