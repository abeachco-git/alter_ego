#pragma once
#include "GroupBrowseCore.h"
#include "NativeInventoryCore.h"
#include "CharacterSelectionCore.h"
#include <algorithm>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <vector>
namespace AlterEgo::NativeInventory {
// A restricted selection with zero resolved addresses matches nothing,
// never All. This same projection drives listing, status and manual refresh.
struct CharacterFilter {
    using Key=std::pair<std::string,std::string>;
    bool restricted=false;
    std::map<Key,CharacterIdentity::Address> addresses;
    bool Matches(const std::string& account,const std::string& name)const{
        return !restricted||addresses.count({account,name})!=0;
    }
    bool Accepts(const CharacterIdentity::Address& address)const{
        if(!restricted)return true;
        const auto it=addresses.find({address.account,address.name});
        return it!=addresses.end()&&CharacterIdentity::SameAddress(it->second,address);
    }
    bool empty()const{return !restricted;}
};
inline CharacterFilter ProjectCharacters(CharacterSelections& selections,
    const std::map<std::string,CharacterIdentity::Bindings>& bindings,uint64_t epoch){
    CharacterFilter out;out.restricted=!selections.empty();
    for(auto& [ref,selection]:selections){
        const auto account=bindings.find(ref.account);
        if(account==bindings.end())continue;
        for(const auto& [name,b]:account->second){
            CharacterIdentity::Address address{ref.account,name,b,epoch};
            if(selection.Matches(address)&&selection.Accept(address)){
                out.addresses.emplace(CharacterFilter::Key{ref.account,name},address);break;
            }
        }
    }
    return out;
}
struct GroupPath {
    std::string account,character,storage;
    std::string identity{}; // stable evidence token, not a display name
    bool operator<(const GroupPath& o) const {
        return std::tie(account,character,storage,identity)<std::tie(o.account,o.character,o.storage,o.identity);
    }
};
// Length-prefix each part; names containing separators cannot collide.
inline std::string GroupKey(const GroupPath& p){
    if(!p.character.empty()&&!p.identity.empty())
        return "identity:"+GroupBrowse::PathKey({p.account,p.identity,p.storage});
    return GroupBrowse::PathKey({p.account,p.character,p.storage});
}
// Separate group namespace: a guild GUID never aliases an account GUID.
inline GroupPath GuildGroupPath(const std::string& id){return {"guild:"+id,{},"Guild bank"};}
inline std::string GroupIdentity(const CharacterIdentity::Binding& b){
    return GroupBrowse::PathKey({std::to_string(b.id),b.evidence.created,b.evidence.profession,b.evidence.race});
}
inline int StorageRank(const std::string& s){
    static const std::vector<std::string> order={"Bank","Shared inventory","Materials","Legendary Armory","Delivery box","Wallet","Equipment","Bags"};
    auto it=std::find(order.begin(),order.end(),s);
    return static_cast<int>(it-order.begin());
}
inline std::string StorageGroupLabel(const std::string& s){
    if(s=="Materials")return "Material Storage";
    if(s=="Shared inventory")return "Shared Inventory";
    if(s=="Delivery box")return "Trading Post Delivery";
    return s;
}
// Selected-item presentation only: one physical bag row is one stack,
// regardless of quantity. Equipped containers and installed observations
// must never become bag-stack counts or be grouped as physical bag slots.
inline std::optional<PhysicalPosition> CharacterStorageStack(const Slot& s){
    if(s.character.empty()||s.scope!="Bags"||s.count<=0||!s.id||
        InstalledObservation(s)||EquippedBagObservation(s))return std::nullopt;
    return DecodePhysicalPosition(s);
}
struct LocationBindingEvidence {
    Binding binding=Binding::Unknown;
    std::string boundTo;
    std::optional<ItemBinding::Facts> liveBinding{};
    bool operator==(const LocationBindingEvidence& b)const{
        return binding==b.binding&&boundTo==b.boundTo&&liveBinding==b.liveBinding;
    }
};
struct LocationPresentationSummary {
    size_t stacks=0,otherLocations=0;
    int64_t quantity=0;
    bool includesInstalled=false;
    std::optional<LocationBindingEvidence> commonBinding;
};
inline LocationPresentationSummary SummarizeLocations(const std::vector<const Slot*>& slots){
    LocationPresentationSummary out;
    bool uniform=!slots.empty();
    for(const auto* s:slots){
        out.quantity+=s->count;
        if(CharacterStorageStack(*s))++out.stacks;else ++out.otherLocations;
        if(InstalledObservation(*s)){out.includesInstalled=true;uniform=false;continue;}
        const LocationBindingEvidence binding{s->binding,s->boundTo,s->liveBinding};
        if(!out.commonBinding)out.commonBinding=binding;
        else if(!(*out.commonBinding==binding))uniform=false;
    }
    if(!uniform)out.commonBinding.reset();
    return out;
}
// Aggregate existing per-observation presentation reasons; no freshness policy.
template<class Rows,class Warning>
inline std::map<std::string,size_t> SummarizeLocationWarnings(const Rows& rows,Warning warning){
    std::map<std::string,size_t> counts;
    for(const auto& row:rows){
        const auto* reason=warning(row);
        if(reason&&*reason)++counts[reason];
    }
    return counts;
}
struct GroupLeaf {size_t item=0;int64_t count=0;};
struct GroupNode {
    std::string key,label,account,character;
    std::vector<GroupNode> children;
    std::vector<GroupLeaf> leaves;
};
struct GroupLine {const GroupNode* node=nullptr;const GroupLeaf* leaf=nullptr;int depth=0;};
class GroupTree {
    std::vector<GroupNode> roots_;
    static GroupNode& Ensure(std::vector<GroupNode>& nodes,const GroupPath& path,const std::string& label,bool character){
        auto key=GroupKey(path);
        auto it=std::find_if(nodes.begin(),nodes.end(),[&](const auto& n){return n.key==key;});
        if(it!=nodes.end())return *it;
        nodes.push_back({key,label,path.account,character?path.character:std::string{}, {}, {}});
        return nodes.back();
    }
    static void FlattenNodes(const std::vector<GroupNode>& nodes,const std::set<std::string>& expanded,bool force,int depth,std::vector<GroupLine>& out){
        for(const auto& n:nodes){
            out.push_back({&n,nullptr,depth});
            if(!GroupBrowse::Expanded(expanded,n.key,false,force))continue;
            FlattenNodes(n.children,expanded,force,depth+1,out);
            for(const auto& leaf:n.leaves)out.push_back({&n,&leaf,depth+1});
        }
    }
    static bool ExpandNodes(const std::vector<GroupNode>& nodes,const std::string& key,std::set<std::string>& expanded){
        for(const auto& n:nodes)if(n.key==key||ExpandNodes(n.children,key,expanded)){
            GroupBrowse::Reveal(expanded,n.key,false);return true;
        }
        return false;
    }
public:
    void Clear(){roots_.clear();}
    // Caller supplies buckets in logical sibling order, and leaves in the chosen sort.
    void Add(const GroupPath& path,const std::string& accountLabel,bool accountParent,std::vector<GroupLeaf> leaves,
             const std::string& storageLabel={},bool allowEmpty=false){
        if(leaves.empty()&&!allowEmpty)return;
        auto* nodes=&roots_;
        if(accountParent)nodes=&Ensure(*nodes,{path.account,{},{}},accountLabel,false).children;
        if(!path.character.empty())nodes=&Ensure(*nodes,{path.account,path.character,{},path.identity},path.character,true).children;
        auto& branch=Ensure(*nodes,path,storageLabel.empty()?StorageGroupLabel(path.storage):storageLabel,false);
        branch.leaves=std::move(leaves);
    }
    template<class Eligible>
    bool SetAll(std::set<std::string>& expanded,bool open,const Eligible& eligible)const{
        return GroupBrowse::SetTree(expanded,roots_,open,eligible);
    }
    bool Expand(const std::string& key,std::set<std::string>& expanded)const{return ExpandNodes(roots_,key,expanded);}
    std::vector<GroupLine> Flatten(const std::set<std::string>& expanded,bool force=false)const{
        std::vector<GroupLine> out;FlattenNodes(roots_,expanded,force,0,out);return out;
    }
};
}
