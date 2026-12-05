#pragma once
#include <initializer_list>
#include <string>
namespace AlterEgo::GroupBrowse {
inline std::string PathKey(std::initializer_list<std::string> parts) {
    std::string key;
    for(const auto& part:parts)key+=std::to_string(part.size())+":"+part;
    return key;
}
template<class Set>
bool Expanded(const Set& overrides,const std::string& key,bool defaultOpen,bool search=false) {
    return search || (defaultOpen != (overrides.count(key)!=0));
}
template<class Set>
bool Toggle(Set& overrides,const std::string& key,bool search=false) {
    if(search)return false;
    if(overrides.erase(key))return true;
    if(overrides.size()>=4096)return false;
    overrides.insert(key);return true;
}
inline bool ConsumeReveal(std::string& pending,const std::string& identity){
    if(pending.empty()||pending!=identity)return false;
    pending.clear();return true;
}
// Explicit expansion respects the existing default and bounded override set.
template<class Set>
bool SetExpanded(Set& overrides,const std::string& key,bool defaultOpen,bool open,bool search=false) {
    if(search||Expanded(overrides,key,defaultOpen)==open)return false;
    return Toggle(overrides,key);
}
template<class Set,class Node,class Eligible>
bool SetBranch(Set& overrides,const Node& node,bool open,const Eligible& eligible) {
    bool changed=eligible(node)&&SetExpanded(overrides,node.key,false,open);
    for(const auto& child:node.children)changed=SetBranch(overrides,child,open,eligible)||changed;
    return changed;
}
template<class Set,class Nodes,class Eligible>
bool SetTree(Set& overrides,const Nodes& nodes,bool open,const Eligible& eligible) {
    bool changed=false;
    for(const auto& node:nodes)changed=SetBranch(overrides,node,open,eligible)||changed;
    return changed;
}
template<class Set>
bool Reveal(Set& overrides,const std::string& key,bool defaultOpen) {
    if(defaultOpen)return overrides.erase(key)!=0;
    if(overrides.count(key)||overrides.size()>=4096)return false;
    overrides.insert(key);return true;
}
}
