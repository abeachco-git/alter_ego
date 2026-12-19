#pragma once
// Portable projection over the existing ArenaNet and Wiki query owners.
// Membership and uncertain associations are information, not unlock proof.
#include "AcquisitionQuery.h"
#include "WikiReferenceStore.h"
#include <charconv>
namespace AlterEgo::Acquisition {
namespace W=WikiReference;
inline Target Numeric(EntityType type,uint32_t id,std::string label={}){
    return {ScopeIdentity::Numeric(type,id),type,std::move(label)};
}
inline Target Endpoint(const W::Identity& i){
    if(W::QualifiedEndpoint(i))return Numeric(i.type,*i.id,i.page);
    return {ScopeIdentity::Page(i.page),i.type,i.page};
}
inline bool MatchesEndpoint(const Target& t,const W::Identity& i){
    if(t.identity.type==EntityType::WikiPage)
        return t.pageType==i.type&&t.identity.text==i.page;
    return W::QualifiedEndpoint(i)&&i.type==t.identity.type&&*i.id==t.identity.id;
}
inline std::optional<int64_t> Quantity(const W::Relationship& r){
    for(const auto& f:r.facts)if(f.field==W::Field::Quantity){
        int64_t n=0;
        const auto parsed=std::from_chars(f.value.data(),f.value.data()+f.value.size(),n);
        if(parsed.ec==std::errc{}&&parsed.ptr==f.value.data()+f.value.size()&&n>0)return n;
    }
    return {};
}
inline std::string Label(const Target& t){
    if(!t.label.empty())return t.label;
    if(t.identity.type==EntityType::WikiPage)return t.identity.text;
    const char* prefix=t.identity.type==EntityType::Currency?"Currency":t.identity.type==EntityType::Skin?"Skin":
        t.identity.type==EntityType::Achievement?"Achievement":"Item";
    return std::string(prefix)+" #"+std::to_string(t.identity.id);
}
inline Component Required(std::string key,Target t,std::optional<int64_t> quantity){
    return {std::move(key),Label(t),std::move(t),quantity};
}
inline Methods LocalMethods(const Target& target,const Discovery& d){
    Methods result;result.localAvailable=true;
    if(target.identity.type==EntityType::Skin){
        for(const auto& [id,item]:d.items){
            const auto append=[&](bool unlock){
                MethodEvidence m;
                m.key=(unlock?"anet:unlock:":"anet:item:")+std::to_string(id);
                m.method=unlock?Method::Unlock:Method::DefaultSkin;
                m.label=(unlock?"Unlock with ":"Associated equipment: ")+Label(Numeric(EntityType::Item,id,item.name));
                m.conditional=true;m.outputQuantity=1;m.componentsComplete=true;
                m.components.push_back(Required("item",Numeric(EntityType::Item,id,item.name),1));
                result.alternatives.push_back(std::move(m));
            };
            if(item.defaultSkin)append(false);
            if(item.explicitUnlock)append(true);
        }
    }else if(target.identity.type==EntityType::Item){
        for(const auto& recipe:d.recipes)if(recipe.itemId==target.identity.id){
            MethodEvidence m;
            m.key="anet:recipe:"+recipe.recipeId;m.label="Recipe #"+recipe.recipeId;
            m.method=Method::Recipe;m.conditional=true;m.observed=recipe.observedUs/1000000;
            m.outputQuantity=recipe.outputQuantity;m.components=recipe.ingredients;
            m.componentsComplete=recipe.ingredientsComplete;
            result.alternatives.push_back(std::move(m));
        }
        for(const auto& reward:d.rewards)if(reward.itemId==target.identity.id){
            MethodEvidence m;
            m.key="anet:reward:"+std::to_string(reward.achievementId)+":"+std::to_string(reward.ordinal);
            const auto achievement=Numeric(EntityType::Achievement,reward.achievementId,reward.name);
            m.label="Achievement reward: "+Label(achievement);m.method=Method::AchievementReward;
            m.outputQuantity=reward.quantity;m.conditional=true;m.componentsComplete=true;
            m.components.push_back(Required("achievement",achievement,1));
            result.alternatives.push_back(std::move(m));
        }
    }
    return result;
}
// Only retain the three eponymous mappings from the legacy curated map
// whose exact name, map, marker type and chat-link identity can be confirmed
// by the local Geography owner. This is a location reference, not a claim
// that a vendor stands at the waypoint. Never use substring or nearest-POI
// matching, and never attach it to another offer.
struct VendorLocationFallback {const char* page;uint32_t id;int64_t map;const char* name;const char* link;};
inline constexpr VendorLocationFallback VendorLocationFallbacks[]={
    {"Trade Commons",902,326,"Trade Commons Waypoint","[&BIYDAAA=]"},
    {"Ligacus Aquilo",937,218,"Ligacus Aquilo Waypoint","[&BKkDAAA=]"},
    {"Fort Marriner",1072,50,"Fort Marriner Waypoint","[&BDAEAAA=]"}
};
template<class Resolve> std::map<std::string,std::string> ReadVendorLocationFallbacks(Resolve resolve){
    std::map<std::string,std::string> out;
    for(const auto& candidate:VendorLocationFallbacks){
        const auto resolved=resolve(candidate.id,candidate.link);
        if(resolved.ambiguous||!resolved.fact)continue;
        const auto& fact=*resolved.fact;
        if(fact.observedUs>0&&fact.map==candidate.map&&fact.kind=="poi"&&
           fact.type&&*fact.type=="waypoint"&&fact.name&&*fact.name==candidate.name)
            out.emplace(candidate.page,candidate.link);
    }
    return out;
}
inline void ApplyVendorLocationFallbacks(MethodEvidence& m,const std::map<std::string,std::string>& qualified){
    m.vendorWaypoints.clear();
    if(m.vendorPage.empty()||!VisibleAcquisition(m.availability))return;
    for(const auto& page:m.vendorLocations)if(const auto it=qualified.find(page);it!=qualified.end())
        m.vendorWaypoints.emplace(page,it->second);
}
inline MethodEvidence WikiMethod(const W::Relationship& r,bool reverse=false){
    MethodEvidence m;
    // The canonical row identity distinguishes independently qualified offers.
    m.key="wiki:"+std::to_string(r.rowId)+(reverse?":reverse":"");
    m.observed=r.observed;m.oldestObserved=r.observed;m.outputQuantity=Quantity(r);m.conditional=true;
    for(const auto& f:r.facts){
        m.oldestObserved=std::min(m.oldestObserved,f.observed);
        if(f.field==W::Field::Notes||f.field==W::Field::Condition||f.field==W::Field::Section)
            m.detail+=(m.detail.empty()?"":"; ")+f.value;
        const char* restriction=nullptr;
        switch(f.field){
        case W::Field::RequirementPage:restriction="Requires: ";break;
        case W::Field::CollectionPage:restriction="During collection: ";break;
        case W::Field::DailyCap:restriction="Daily purchase limit: ";break;
        case W::Field::WeeklyCap:restriction="Weekly purchase limit: ";break;
        case W::Field::SeasonalCap:restriction="Seasonal purchase limit: ";break;
        case W::Field::CharacterCap:restriction="Per-character purchase limit: ";break;
        case W::Field::TotalCap:restriction="Total purchase limit: ";break;
        default:break;
        }
        if(restriction){m.purchaseRestricted=true;m.detail+=(m.detail.empty()?"":"; ")+std::string(restriction)+f.value;}
        if(f.field==W::Field::Condition)m.purchaseRestricted=true;
        if(f.field==W::Field::Quantity&&!m.outputQuantity)m.detail+=(m.detail.empty()?"":"; ")+std::string("Reported quantity: ")+f.value;
    }
    for(const auto& l:r.locations){
        m.oldestObserved=std::min(m.oldestObserved,l.observed);
        m.detail+=(m.detail.empty()?"":"; ")+l.page;
    }
    const auto availability=W::ReadAvailability(r,W::Field::Availability);
    const auto vendor=W::ReadAvailability(r,W::Field::VendorAvailability);
    m.availability=(availability==W::Availability::Historical||vendor==W::Availability::Historical)?Availability::Historical:
        availability==W::Availability::Current&&(r.kind!=W::Kind::Vendor||vendor==W::Availability::Current)?Availability::Current:Availability::Unknown;
    if(r.kind==W::Kind::Vendor&&VisibleAcquisition(m.availability)){
        m.vendorPage=r.subject.page;
        for(const auto& location:r.locations)m.vendorLocations.push_back(location.page);
    }
    const auto appendCosts=[&]{
        m.componentsComplete=W::CoherentCompleteCosts(r);
        for(const auto& cost:r.costs){
            Component c;c.key=reverse?"cost:"+cost.reference:cost.reference;c.label=cost.reference;c.quantity=cost.amount;c.observed=cost.observed;
            m.oldestObserved=std::min(m.oldestObserved,cost.observed);
            if(cost.mapped){
                // All shared stock, total and recursive arithmetic receives
                // canonical amounts, but stored economic evidence stays raw.
                c.quantity=W::CanonicalCostAmount(cost);
                if(c.quantity){
                    const auto label=cost.mapped->type==EntityType::Currency&&cost.mapped->id==1?"Coin":cost.reference;
                    c.label=label;c.target=Target{*cost.mapped,cost.mapped->type,label};
                }else m.componentsComplete=false;
            }
            m.components.push_back(std::move(c));
        }
    };
    if(reverse){
        m.method=Method::RelatedItem;m.label="Used in offer: "+r.object.page;m.informational=true;
        m.components.push_back(Required("offered-item",Endpoint(r.object),m.outputQuantity));
        if(r.kind==W::Kind::Vendor)appendCosts();
        return m;
    }
    switch(r.kind){
    case W::Kind::Vendor:
        m.method=Method::Vendor;m.label="Vendor / exchange: "+r.subject.page;
        appendCosts();
        break;
    case W::Kind::Container:
        m.method=Method::Container;m.label="From container: "+r.subject.page;
        if(W::ReadSelection(r)==W::Selection::Choice)m.selection=Selection::Choice;
        // Unknown selection is not a guaranteed or random probability.
        m.components.push_back(Required("container",Endpoint(r.subject),1));
        m.componentsComplete=true;
        break;
    case W::Kind::SkinAssociation:
        m.method=Method::RelatedItem;m.label="Related item: "+r.subject.page;
        m.informational=true;m.outputQuantity.reset();
        m.components.push_back(Required("related-item",Endpoint(r.subject),{}));
        break;
    case W::Kind::Collection:
        m.method=Method::CollectionMembership;m.label="Collection: "+r.subject.page;
        m.informational=true;m.outputQuantity.reset();
        m.components.push_back(Required("collection",Endpoint(r.subject),{}));
        break;
    default:
        // Reserved relationship vocabulary has no qualified acquisition writer.
        m.informational=true;m.label="Related reference: "+r.subject.page;
        break;
    }
    return m;
}
// The owner has already retained source scope, original component ages,
// and ambiguous evidence. Use the canonical queries, never guess a name join.
inline Target ResolvePageTarget(Database::Connection& db,const Target& target){
    if(target.identity.type!=EntityType::WikiPage||target.pageType!=EntityType::Item)return target;
    std::set<uint32_t> ids;
    bool ambiguous=false;
    for(const auto kind:{W::Kind::Vendor,W::Kind::Container,W::Kind::Collection}){
        for(const auto& row:W::ByEndpoint(db,kind,false,target.identity)){
            if(row.object.type!=EntityType::Item||row.object.page!=target.identity.text)continue;
            if(row.object.association==W::Association::Ambiguous||W::EndpointContradicted(row.object))ambiguous=true;
            if(W::QualifiedEndpoint(row.object))ids.insert(*row.object.id);
        }
    }
    return !ambiguous&&ids.size()==1?Numeric(EntityType::Item,*ids.begin(),target.label):target;
}
inline Methods WikiMethods(Database::Connection& db,const Target& target,const W::SkinPageProofs* skinPages=nullptr){
    Methods result;result.wikiAvailable=true;
    const auto type=target.identity.type==EntityType::WikiPage?target.pageType:target.identity.type;
    auto append=[&](W::Kind kind){
        for(const auto& r:W::ByEndpoint(db,kind,false,target.identity))
            if(MatchesEndpoint(target,r.object)){
                result.exactPages.insert(r.object.page);
                result.alternatives.push_back(WikiMethod(r));
            }
    };
    if(type==EntityType::Item){append(W::Kind::Vendor);append(W::Kind::Container);append(W::Kind::Collection);}
    else if(type==EntityType::Skin){
        append(W::Kind::SkinAssociation);append(W::Kind::Collection);
        if(skinPages&&target.identity.id){
            W::SkinPageProofs selected;
            for(const auto& [page,proof]:*skinPages)if(proof.skin==target.identity.id)selected.emplace(page,proof);
            for(const auto kind:{W::Kind::Vendor,W::Kind::Container,W::Kind::Collection}){
                bool truncated=false;
                for(const auto& entry:W::SkinPageRows(db,kind,selected,256,truncated))
                    {
                    auto method=WikiMethod(entry.second);
                    method.oldestObserved=std::min(method.oldestObserved,selected.at(entry.second.object.page).observed);
                    result.alternatives.push_back(std::move(method));
                }
                result.truncated|=truncated;
            }
        }
    }
    else if(type==EntityType::Collection&&target.identity.type==EntityType::WikiPage){
        for(const auto& r:W::ByEndpoint(db,W::Kind::Collection,true,target.identity)){
            if(!MatchesEndpoint(target,r.subject))continue;
            auto m=WikiMethod(r,true);m.label="Collection member: "+r.object.page;
            result.alternatives.push_back(std::move(m));
        }
    }
    else if(type==EntityType::Currency&&target.identity.id){
        for(const auto& r:W::ByCost(db,target.identity))result.alternatives.push_back(WikiMethod(r,true));
    }
    // The exact page of a container parent can have independent typed ID
    // proof in another canonical relationship. Never use display-name joins.
    std::map<Target,Target> resolved;
    for(auto& method:result.alternatives)for(auto& c:method.components)if(c.target){
        if(skinPages&&c.target->identity.type==EntityType::WikiPage&&c.target->pageType==EntityType::Item){
            const auto proof=skinPages->find(c.target->identity.text);
            if(proof!=skinPages->end()&&proof->second.items.size()>1)continue;
        }
        auto found=resolved.find(*c.target);
        if(found==resolved.end())found=resolved.emplace(*c.target,ResolvePageTarget(db,*c.target)).first;
        c.target=found->second;
    }
    // Source qualification does not yet establish authoritative empty/complete
    // coverage for SMW. Do not promote a partial result to completeness.
    return result;
}
inline void AppendMethods(Methods& out,Methods source){
    out.localAvailable|=source.localAvailable;out.wikiAvailable|=source.wikiAvailable;out.truncated|=source.truncated;
    out.exactPages.insert(source.exactPages.begin(),source.exactPages.end());
    for(auto& m:source.alternatives)out.alternatives.push_back(std::move(m));
}
}
