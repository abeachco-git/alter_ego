#pragma once
#include <algorithm>
#include <cctype>
#include <set>
#include <string>
#include <tuple>
#include <map>
#include <vector>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <utility>
#include "SearchCore.h"

namespace AlterEgo::ComponentBrowse {
// Render-thread-owned preparation. A key is adopted only after construction
// succeeds; unchanged controls and source generations perform no rebuild.
template<class Key,class Value>
class Preparation {
    std::optional<Key> key_;
    Value value_;
public:
    template<class Build>
    bool Update(const Key& key,Build&& build){
        if(key_&&*key_==key)return false;
        auto next=build();
        value_=std::move(next);key_=key;return true;
    }
    const Value& Get()const{return value_;}
};
struct LoadoutGroup {
    std::string profession;
    std::vector<int> visible;
    int total=0;
};
struct LoadoutRows {
    std::vector<LoadoutGroup> groups;
    std::set<std::string> visibleIds;
};
template<class Builds,class ModeMatches,class SearchMatches>
LoadoutRows PrepareLoadouts(const Builds& builds,ModeMatches&& modeMatches,SearchMatches&& searchMatches){
    LoadoutRows rows;
    std::unordered_map<std::string,size_t> lookup;
    for(int i=0;i<static_cast<int>(builds.size());++i){
        const auto& b=builds[i];
        const auto [found,inserted]=lookup.emplace(b.profession,rows.groups.size());
        if(inserted)rows.groups.push_back({b.profession,{},0});
        auto& group=rows.groups[found->second];++group.total;
        if(!modeMatches(b)||!searchMatches(b))continue;
        group.visible.push_back(i);rows.visibleIds.insert(b.id);
    }
    return rows;
}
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
// Index-only selected Used-by preparation. Preserve the document's original
// iteration order and direct/inherited distinction; no JSON ownership.
struct ComponentUsers {
    std::vector<std::pair<size_t,bool>> loadouts;
    std::vector<size_t> sets;
    // Direct references remain evidence when effective graph qualification is unavailable.
    std::vector<size_t> directLoadouts;
};
template<class Doc>
ComponentUsers PrepareComponentUsers(const Doc& doc,const std::string& kind,const std::string& id,
    const std::vector<std::string>& effectiveIds){
    ComponentUsers out;
    const std::set<std::string> effective(effectiveIds.begin(),effectiveIds.end());
    if(!id.empty()&&doc.contains("loadouts")&&doc.at("loadouts").is_array()) {
        const auto& loadouts=doc.at("loadouts");
        for(size_t i=0;i<loadouts.size();++i){
            const auto& loadout=loadouts[i];
            if(!loadout.is_object()||!loadout.contains("refs")||!loadout.at("refs").is_object())continue;
            const bool direct=loadout.at("refs").value(kind,std::string())==id;
            if(direct)out.directLoadouts.push_back(i);
            if(effective.count(loadout.value("id",std::string())))out.loadouts.emplace_back(i,!direct);
        }
    }
    if(doc.contains("equipment_sets")){
        const auto& sets=doc.at("equipment_sets");
        for(size_t i=0;i<sets.size();++i)
            if(sets[i].at("refs").value(kind,std::string())==id)out.sets.push_back(i);
    }
    return out;
}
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
struct ComponentEntry {size_t index=0;SortKey key;};
struct ComponentGroup {std::string kind;std::vector<ComponentEntry> items;};
struct ComponentRows {
    std::vector<ComponentGroup> groups;
    std::set<std::pair<std::string,std::string>> visibleIds;
    size_t count=0;
};
template<class Doc,class Kinds,class Usage,class Effective,class Fields>
ComponentRows PrepareComponents(const Doc& doc,const Kinds& orderedKinds,const std::set<std::string>& kinds,
    const std::vector<std::string>& words,bool unused,bool byUsage,bool ascending,
    Usage&& usage,Effective&& effective,Fields&& fields){
    ComponentRows rows;
    const bool filtered=!words.empty()||unused||!kinds.empty();
    for(const auto& kind:orderedKinds){
        if(!MatchesKind(kinds,kind))continue;
        ComponentGroup group{kind,{}};
        const auto source=doc.at("components").find(kind);
        if(source!=doc.at("components").end()&&source->is_array())for(size_t i=0;i<source->size();++i){
            const auto& item=(*source)[i];
            if(!item.is_object()||!item.contains("data")||!item["data"].is_object())continue;
            const auto id=item.value("id",std::string()),name=item.value("name",id);
            if(unused&&usage(kind,id)>0)continue;
            if(!words.empty()&&!AlterEgo::Search::MatchesFields(words,fields(kind,item,id,name)))continue;
            group.items.push_back({i,Key(name,id,effective(kind,id))});
            rows.visibleIds.emplace(kind,id);
        }
        if(filtered&&group.items.empty())continue;
        std::stable_sort(group.items.begin(),group.items.end(),[&](const auto& a,const auto& b){
            return Less(a.key,b.key,byUsage,ascending);
        });
        rows.count+=group.items.size();rows.groups.push_back(std::move(group));
    }
    return rows;
}
}
