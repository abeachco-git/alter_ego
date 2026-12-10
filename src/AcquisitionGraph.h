#pragma once
// Portable selected-entity projection. No persistence, transport or account owner.
#include "ReferenceScope.h"
#include <map>
#include <set>
#include <optional>
#include <vector>
#include <string>
#include <memory>
#include <limits>
#include <atomic>
#include <algorithm>

namespace AlterEgo::Acquisition {
using RefreshEngine::EntityType;
using RefreshEngine::ScopeIdentity;
// A numeric identity is typed by ScopeIdentity. An unresolved exact Wiki page
// carries its independently known endpoint type, not a guessed numeric ID.
struct Target {
    ScopeIdentity identity;
    EntityType pageType=EntityType::WikiPage;
    std::string label;
    bool Valid() const {return identity.Valid()&&pageType<EntityType::Count&&
        identity.type!=EntityType::ReferenceContext;}
    auto Key() const {return std::make_tuple(identity,
        identity.type==EntityType::WikiPage?pageType:identity.type);}
    bool operator<(const Target& b) const {return Key()<b.Key();}
};
enum class Method { DefaultSkin, Unlock, Recipe, AchievementReward, Vendor,
    Container, RelatedItem, CollectionMembership, Market };
// Presentation-only grouping; keep the original first-occurrence ordering
// and every individual source index. Small acquisition lists remain flat by default;
// storage disclosures may explicitly group repeated physical slots in smaller lists.
template<class Key> struct PresentationGroup {Key key;std::vector<size_t> indices;};
template<class Key> std::vector<PresentationGroup<Key>> GroupPresentationSources(const std::vector<Key>& keys,size_t flatLimit=3){
    std::vector<PresentationGroup<Key>> groups;
    std::map<Key,size_t> byMethod;
    for(size_t i=0;i<keys.size();++i){
        if(keys.size()<=flatLimit){groups.push_back({keys[i],{i}});continue;}
        const auto entry=byMethod.emplace(keys[i],groups.size());
        if(entry.second)groups.push_back({keys[i],{}});
        groups[entry.first->second].indices.push_back(i);
    }
    return groups;
}
inline const char* MethodHeading(Method method){
    switch(method){
    case Method::DefaultSkin:return "Associated items";
    case Method::Unlock:return "Unlock items";
    case Method::Recipe:return "Recipes";
    case Method::AchievementReward:return "Achievement rewards";
    case Method::Vendor:return "Vendors";
    case Method::Container:return "Containers";
    case Method::RelatedItem:return "Related items";
    case Method::CollectionMembership:return "Collections";
    case Method::Market:return "Trading Post";
    }
    return "Sources";
}
enum class Availability { Unknown, Current, Historical };
enum class Selection { Unknown, Choice, Random, Guaranteed };
struct Component {
    std::string key; // exact source component identity, unique within its method
    std::string label;
    std::optional<Target> target;
    std::optional<int64_t> quantity;
    int64_t observed=0;
    bool quantityPartial=false;
};
struct MethodEvidence {
    std::string key,label; // stable source identity; never a display label or list index
    Method method=Method::RelatedItem;
    Availability availability=Availability::Unknown;
    Selection selection=Selection::Unknown;
    int64_t observed=0;
    std::optional<int64_t> outputQuantity;
    bool componentsComplete=false,conditional=false,informational=false;
    std::vector<Component> components; // jointly required within this alternative
    std::string detail;
    int64_t oldestObserved=0;
    bool purchaseRestricted=false; // independently reported requirement or limit
    std::string vendorPage; // exact relationship subject, not a skin-level guess
    std::vector<std::string> vendorLocations; // exact relationship pages, not inferred waypoints
    std::map<std::string,std::string> vendorWaypoints; // independently qualified location fallback
};
// Presentation policy only: retain source evidence, but never present obsolete offers.
inline bool VisibleAcquisition(Availability availability){return availability!=Availability::Historical;}
inline bool ShowOutputQuantity(std::optional<int64_t> quantity){return quantity&&*quantity>1;}
struct Methods {
    std::vector<MethodEvidence> alternatives;
    std::set<std::string> exactPages; // independently mapped Wiki endpoint pages
    bool localAvailable=false,wikiAvailable=false,coverageComplete=false,truncated=false;
};
using Path=std::vector<std::string>;
struct Limits {
    size_t defaultDepth=4,maxDepth=8,maxNodes=128,maxLookups=32;
};
enum class Boundary { None, Collapsed, FurtherExpansion, Cycle, Budget, Unresolved };
struct Node;
struct RequirementNode {
    Component evidence;
    Path path;
    Boundary boundary=Boundary::None;
    std::unique_ptr<Node> child;
};
struct RouteNode {
    MethodEvidence evidence;
    Path path;
    bool expanded=false,truncated=false;
    std::vector<RequirementNode> requirements;
    std::string exchangeHeading; // display-only, never a purchase identity
};
struct Node {
    Target target;
    Path path;
    bool localAvailable=false,wikiAvailable=false,coverageComplete=false,truncated=false;
    std::vector<RouteNode> alternatives;
};
// Presentation only: the Inventory item root owns its market summary separately.
// Return original route indices, so grouping never changes disclosure identities.
inline std::vector<PresentationGroup<Method>> GroupNodeSources(const Node& node,bool separateMarket=false){
    std::vector<Method> keys;
    std::vector<size_t> indices;
    keys.reserve(node.alternatives.size());indices.reserve(node.alternatives.size());
    for(size_t i=0;i<node.alternatives.size();++i){
        const auto method=node.alternatives[i].evidence.method;
        if(separateMarket&&method==Method::Market)continue;
        keys.push_back(method);indices.push_back(i);
    }
    auto groups=GroupPresentationSources(keys);
    for(auto& group:groups)for(auto& index:group.indices)index=indices[index];
    return groups;
}
// Group exact retained vendor page and location sets, never infer a common
// NPC from similar page names. Keep every offer and its original path.
inline std::vector<PresentationGroup<Path>> GroupVendorSources(const Node& node,const std::vector<size_t>& indices){
    std::vector<Path> keys;
    for(auto index:indices){
        const auto& m=node.alternatives[index].evidence;
        if(m.vendorPage.empty())keys.push_back({"unqualified",m.key});
        else{
            auto locations=m.vendorLocations;
            std::sort(locations.begin(),locations.end());
            locations.erase(std::unique(locations.begin(),locations.end()),locations.end());
            Path key{"vendor",m.vendorPage};
            key.insert(key.end(),locations.begin(),locations.end());
            keys.push_back(std::move(key));
        }
    }
    auto groups=GroupPresentationSources(keys,0);
    for(auto& group:groups)for(auto& index:group.indices)index=indices[index];
    return groups;
}
inline std::string ExchangeHeading(const MethodEvidence& method){
    if(method.method!=Method::Vendor||method.components.size()!=1)return {};
    const auto& cost=method.components.front();
    if(cost.label.empty())return {};
    const bool coin=cost.target&&cost.target->identity.type==EntityType::Currency&&cost.target->identity.id==1;
    if(coin)return "Coin exchange";
    return cost.label+(cost.quantity?" x"+std::to_string(*cost.quantity):"");
}
struct Expansion {
    std::set<Path> open; // independent of current ordering and refresh results
    std::set<Path> further; // explicit approval to continue this path beyond default depth
};
// Do not count a random/choice/conditional route as guaranteed. Even known
// stock is only evidence of availability, not proof of eligibility.
inline std::optional<int64_t> RequiredQuantity(int64_t needed,
    std::optional<int64_t> output,std::optional<int64_t> input){
    if(needed<=0||!output||*output<=0||!input||*input<0)return {};
    const auto batches=needed/ *output+(needed% *output!=0);
    if(*input&&batches>std::numeric_limits<int64_t>::max()/ *input)return {};
    return batches* *input;
}
// One selection/visit fence shared by runtime admission and publication.
// It does not own a worker, retry clock, cache, or transport.
class SelectionFence {
    std::atomic<uint64_t> token_{1};
public:
    uint64_t Current()const{return token_.load();}
    uint64_t Advance(){return ++token_;}
    bool Matches(uint64_t token)const{return Current()==token;}
};
// Only costs sharing a typed resource within one AND method are combined.
inline std::vector<Component> CombineResources(const std::vector<Component>& source){
    std::vector<Component> result;
    std::map<ScopeIdentity,size_t> index;
    for(const auto& c:source){
        if(!c.target||!c.target->identity.id||(c.target->identity.type!=EntityType::Item&&c.target->identity.type!=EntityType::Currency)){
            result.push_back(c);continue;
        }
        const auto [it,inserted]=index.emplace(c.target->identity,result.size());
        if(inserted){result.push_back(c);continue;}
        auto& prior=result[it->second];
        const auto a=prior.quantity,b=c.quantity;
        prior.quantityPartial|=c.quantityPartial||!a||!b||*a<0||*b<0;
        if(a&&b&&*a>=0&&*b>=0){
            if(*a<=std::numeric_limits<int64_t>::max()-*b)prior.quantity=*a+*b;
            else{prior.quantity.reset();prior.quantityPartial=true;}
        }else if(!a&&b&&*b>=0)prior.quantity=b;
        if(c.observed>0)prior.observed=prior.observed>0?std::min(prior.observed,c.observed):c.observed;
    }
    return result;
}
inline bool JointResourceMethod(Method m){return m==Method::Vendor||m==Method::Recipe||m==Method::Market;}
struct ComponentAmount {
    std::optional<int64_t> perMethod,required;
};
inline ComponentAmount AmountFor(const MethodEvidence& method,const Component& component,
                                 std::optional<int64_t> needed){
    ComponentAmount result{component.quantity,{}};
    if(needed&&!component.quantityPartial&&!method.informational&&
       !(method.method==Method::Container&&method.selection!=Selection::Guaranteed))
        result.required=RequiredQuantity(*needed,method.outputQuantity,component.quantity);
    return result;
}
struct StockProgress {
    std::optional<int64_t> available,shortage;
    bool coverageComplete=false;
};
inline StockProgress CompareStock(int64_t verified,std::optional<int64_t> required,bool complete){
    StockProgress result;result.coverageComplete=complete;
    if(verified<0)return result;
    if(verified>0||complete)result.available=verified;
    if(complete&&required&&*required>=0&&verified<*required)result.shortage=*required-verified;
    return result;
}
// Presentation only: the stock qualifier remains authoritative. Partial
// holdings can prove sufficiency but cannot establish a shortage.
enum class ResourceAvailability { Hidden, Known, Sufficient, Shortage, Partial };
inline ResourceAvailability ClassifyResourceAvailability(const StockProgress& p,std::optional<int64_t> required){
    if(!p.available)return ResourceAvailability::Hidden;
    if(p.shortage)return ResourceAvailability::Shortage;
    if(required&&*p.available>=*required)return ResourceAvailability::Sufficient;
    return p.coverageComplete?ResourceAvailability::Known:ResourceAvailability::Partial;
}
// Exact required-item assistance, not equipment equivalence or a buying recommendation.
enum class RequiredStockGroup { Available, Partial, NotFound, Unknown };
inline RequiredStockGroup ClassifyRequiredStock(const StockProgress& p,int64_t required){
    if(!p.available||required<=0)return RequiredStockGroup::Unknown;
    if(*p.available>=required)return RequiredStockGroup::Available;
    if(!p.shortage||!p.coverageComplete)return RequiredStockGroup::Unknown;
    return *p.available>0?RequiredStockGroup::Partial:RequiredStockGroup::NotFound;
}
inline std::string ResourceBalanceText(const StockProgress& p,std::optional<int64_t> required){
    const auto state=ClassifyResourceAvailability(p,required);
    if(state==ResourceAvailability::Hidden)return {};
    auto text=std::string(p.coverageComplete?"(Have ":"(Have at least ")+std::to_string(*p.available);
    if(state==ResourceAvailability::Shortage)text+="; "+std::to_string(*p.shortage)+" short";
    return text+")";
}
inline bool SameTarget(const Target& a,const Target& b){return !(a<b)&&!(b<a);}
// Lookup may read existing owners, but is called at most once per unique
// typed target in this projection. Runtime invokes it only on selected or
// expanded demand, never ordinary list or hover rendering.
template<class Lookup> Node Resolve(const Target& selected,const Expansion& expansion,
    Lookup lookup,Limits limits={}){
    std::map<Target,Methods> memo;
    std::set<Target> ancestry;
    size_t nodes=0,lookups=0;
    limits.maxDepth=std::min<size_t>(limits.maxDepth,32);
    limits.defaultDepth=std::min(limits.defaultDepth,limits.maxDepth);
    const auto take=[&]{if(nodes>=limits.maxNodes)return false;++nodes;return true;};
    const auto visit=[&](auto&& self,const Target& target,const Path& path,size_t depth,
                        size_t depthLimit)->Node{
        Node result;result.target=target;result.path=path;
        if(!target.Valid()||!take()){result.truncated=true;return result;}
        auto found=memo.find(target);
        if(found==memo.end()){
            if(lookups>=limits.maxLookups){result.truncated=true;return result;}
            ++lookups;found=memo.emplace(target,lookup(target)).first;
        }
        const auto& methods=found->second;
        result.localAvailable=methods.localAvailable;result.wikiAvailable=methods.wikiAvailable;
        result.coverageComplete=methods.coverageComplete;result.truncated=methods.truncated;
        ancestry.insert(target);
        std::set<std::string> routeKeys;
        for(const auto& method:methods.alternatives){
            if(!VisibleAcquisition(method.availability)||method.key.empty()||!routeKeys.insert(method.key).second)continue;
            if(!take()){result.truncated=true;break;}
            RouteNode route;route.evidence=method;route.exchangeHeading=ExchangeHeading(method);route.evidence.components.clear();
            route.path=path;route.path.push_back(method.key);
            route.expanded=expansion.open.count(route.path)!=0;
            if(route.expanded){
                std::set<std::string> componentKeys;
                const auto components=JointResourceMethod(method.method)&&!method.informational?CombineResources(method.components):method.components;
                for(const auto& component:components){
                    if(component.key.empty()||!componentKeys.insert(component.key).second){route.truncated=true;continue;}
                    if(!take()){route.truncated=true;break;}
                    RequirementNode child;child.evidence=component;child.path=route.path;
                    child.path.push_back(component.key);
                    if(!component.target||!component.target->Valid())child.boundary=Boundary::Unresolved;
                    else if(ancestry.count(*component.target))child.boundary=Boundary::Cycle;
                    else if(depth+1>=limits.maxDepth)child.boundary=Boundary::Budget;
                    else if(depth+1>=depthLimit&&!expansion.further.count(child.path))child.boundary=Boundary::FurtherExpansion;
                    else if(!expansion.open.count(child.path))child.boundary=Boundary::Collapsed;
                    else if(nodes>=limits.maxNodes||(!memo.count(*component.target)&&lookups>=limits.maxLookups))child.boundary=Boundary::Budget;
                    else{
                        auto nextLimit=depthLimit;
                        if(depth+1>=depthLimit)nextLimit=std::min(limits.maxDepth,depthLimit+limits.defaultDepth);
                        child.child=std::make_unique<Node>(self(self,*component.target,child.path,depth+1,nextLimit));
                    }
                    route.requirements.push_back(std::move(child));
                }
            }
            result.alternatives.push_back(std::move(route));
        }
        ancestry.erase(target);
        return result;
    };
    return visit(visit,selected,{},0,limits.defaultDepth);
}
}
