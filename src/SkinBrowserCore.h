#pragma once
#include "SkinFilters.h"
#include "GroupBrowseCore.h"

namespace Skinventory::Browser {
// Preserve the persisted List/Grid encodings; absent/invalid preferences default to Groups.
enum Mode { List=0, Grid=1, Groups=2 };
inline int NormalizeMode(int mode){return mode==List||mode==Grid||mode==Groups?mode:Groups;}
inline bool HasFilter(const SkinFilters& f,bool ownershipKnown,bool showOwned,bool showUnowned){
    return !f.category.empty()||!f.weight.empty()||!f.slot.empty()||!f.weapon.empty()||!f.rarity.empty()||
        (ownershipKnown&&(!showOwned||!showUnowned));
}
struct Query {
    std::vector<std::string> words;
    bool show=true,shortQuery=false;
    Search::CatalogLink link;
    bool HasQuery()const{return link.active||!words.empty();}
};
inline Query Prepare(int mode,const std::string& text,bool filtered,uint32_t selected){
    Query q;q.link=Search::ParseCatalogLink(text);
    if(q.link.active)return q;
    q.words=Search::Words(text);
    const bool exactReveal=selected&&q.words.size()==1&&q.words.front()==std::to_string(selected);
    const bool valid=Search::HasMinimumQuery(q.words)||exactReveal;
    q.show=mode!=List||filtered||valid;
    q.shortQuery=mode!=Grid&&!valid&&!q.words.empty();
    if(mode!=Grid&&!valid)q.words.clear();
    return q;
}
// Branches derive exclusively from the existing filtered, ordered result.
// No catalog retrieval, new filters or ownership interpretation.
struct Node {
    std::string key,label;
    SkinCounts count;
    std::vector<Node> children;
    std::vector<size_t> leaves;
};
struct Line {const Node* node=nullptr;size_t leaf=0;int depth=0;bool isLeaf=false;};
inline std::string CategoryLabel(const std::string& type){return type=="Weapon"?"Weapons":type;}
inline std::string SubtypeLabel(const SkinInfo& s){
    if(s.type=="Back")return {};
    const auto type=SkinCategorySubtype(s.type,s.subtype);
    if(type.empty())return "Unknown";
    if(type=="HelmAquatic")return "Aquatic Helm";
    if(s.type=="Gathering"){
        if(type=="Foraging")return "Harvesting Sickle";
        if(type=="Logging")return "Logging Axe";
        if(type=="Mining")return "Mining Pick";
    }
    return type;
}
inline std::vector<Node> BuildGroups(const std::vector<SkinInfo>& rows,const FilterResult& filtered){
    std::unordered_map<uint32_t,const SkinInfo*> byId;
    for(const auto& s:rows)byId.emplace(s.id,&s);
    std::vector<Node> roots;
    for(const std::string category:{"Armor","Weapon","Back","Gathering"}){
        Node root;root.key=AlterEgo::GroupBrowse::PathKey({category});root.label=CategoryLabel(category);
        std::map<std::string,Node> children;
        for(size_t i=0;i<filtered.displayed.size();++i){
            const auto& entry=filtered.displayed[i];const auto it=byId.find(entry.first);
            if(it==byId.end()||it->second->type!=category)continue;
            const auto& skin=*it->second;root.count.Add(entry.second);
            const auto sub=SubtypeLabel(skin);
            if(sub.empty()){root.leaves.push_back(i);continue;}
            auto& branch=children[sub];
            if(branch.key.empty()){branch.key=AlterEgo::GroupBrowse::PathKey({category,sub});branch.label=sub;}
            branch.count.Add(entry.second);branch.leaves.push_back(i);
        }
        if(!root.count.total)continue;
        for(auto& entry:children)root.children.push_back(std::move(entry.second));
        roots.push_back(std::move(root));
    }
    return roots;
}
inline void Flatten(const std::vector<Node>& nodes,const std::set<std::string>& expanded,bool search,
                    std::vector<Line>& out,int depth=0){
    for(const auto& node:nodes){
        out.push_back({&node,0,depth,false});
        if(!AlterEgo::GroupBrowse::Expanded(expanded,node.key,false,search))continue;
        Flatten(node.children,expanded,search,out,depth+1);
        for(const auto i:node.leaves)out.push_back({&node,i,depth+1,true});
    }
}
inline bool Reveal(const std::vector<Node>& nodes,size_t leaf,std::set<std::string>& expanded){
    for(const auto& node:nodes){
        if(std::find(node.leaves.begin(),node.leaves.end(),leaf)!=node.leaves.end()||
            Reveal(node.children,leaf,expanded)){
            AlterEgo::GroupBrowse::Reveal(expanded,node.key,false);return true;
        }
    }
    return false;
}
}
