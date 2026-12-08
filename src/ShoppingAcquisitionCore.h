#pragma once
// Shopping is a projection of the existing acquisition method evidence.
// No fetching, currency conversion, purchasing or persistence.
#include "AcquisitionGraph.h"
#include <functional>
#include <algorithm>
namespace AlterEgo::Acquisition {
// Only an actual selected detail may admit Wiki acquisition. Shopping's
// local projection has no transport or Wiki claim dependency.
enum class Surface { Skins, Inventory, Shopping };
inline constexpr bool SelectedWikiDemand(Surface surface){return surface==Surface::Skins||surface==Surface::Inventory;}
template<class Admit> bool AdmitSelectedWiki(Surface surface,Admit admit){
    if(!SelectedWikiDemand(surface))return false;
    admit();return true;
}
// Shared orchestration used by selected runtime and regression harness.
// All state except the atomic fence is owned by the render thread.
struct SelectedDemand {
    bool seen=false,visible=false,pending=false,manual=false,allowLive=false,activeManual=false;
    uint64_t activeToken=0;
    Surface surface=Surface::Skins;
    SelectionFence fence;
    struct Work {uint64_t token;bool manual,allowLive;};
    void Invalidate(){fence.Advance();pending=manual=allowLive=false;}
    void BeginFrame(){seen=false;}
    void Leave(){if(visible||pending){visible=false;Invalidate();}seen=false;}
    void EndFrame(){if(!seen)Leave();}
    void Observe(Surface s){
        if(!SelectedWikiDemand(s)){Leave();surface=s;return;}
        if(surface!=s)Leave();
        surface=s;seen=visible=true;
    }
    void Queue(bool requestedManual,bool live=true){
        if(!visible||!seen||!SelectedWikiDemand(surface))return;
        fence.Advance();pending=true;manual|=requestedManual;allowLive|=live||requestedManual;
    }
    std::optional<Work> Take(){
        if(!seen||!visible||!pending||!SelectedWikiDemand(surface))return {};
        Work work{fence.Current(),manual,allowLive};pending=manual=allowLive=false;
        activeToken=work.token;activeManual=work.manual;return work;
    }
    void Manual(bool busy){
        if(!seen||!visible||!SelectedWikiDemand(surface)||manual)return;
        if(busy&&fence.Matches(activeToken)){
            if(!activeManual){pending=true;manual=true;allowLive=true;}
            return;
        }
        Queue(true);
    }
    bool Allows(uint64_t token)const{return fence.Matches(token);}
};
enum class PurchaseSource { Stock, TradingPost, Vendor };
enum class Decision { Unknown, Yes, No };
inline const char* AffordabilityLabel(Decision d){return d==Decision::Yes?"Sufficient":d==Decision::No?"Insufficient":"Unknown";}
inline const char* RequirementsLabel(Decision d){return d==Decision::Yes?"Met":d==Decision::No?"Unmet":"Unknown";}
struct AcquisitionStock {uint32_t item=0;int64_t count=0;};
template<class Count> AcquisitionStock FindAcquisitionStock(const std::vector<uint32_t>& items,Count count){
    for(auto id:items)if(id){const auto n=count(id);if(n>0)return {id,n};}
    return {};
}
// Summary of the existing deduplicated resource memo; known zero is
// complete, positive partial stock is not a confirmed total, and missing
// balances never imply shortage or retrieval failure.
struct ResourceCoverage {
    size_t complete=0,partial=0,unknown=0;
    void Add(const StockProgress& p){
        if(!p.available)++unknown;
        else if(p.coverageComplete)++complete;
        else ++partial;
    }
};
struct PurchaseCost {
    Component component;
    StockProgress progress;
    std::optional<int64_t> required;
};
struct PurchaseOffer {
    std::string key,label,detail;
    uint32_t item=0;
    int64_t stockCount=0,observed=0;
    PurchaseSource source=PurchaseSource::Vendor;
    std::vector<PurchaseCost> costs;
    std::optional<int64_t> gold;
    // Most pre-existing Shopping routes are single-coin offers. Keep them
    // compact instead of allocating a full typed cost vector for each skin.
    std::optional<StockProgress> goldProgress;
    bool goldOnly=false,stale=false,historical=false,availabilityUnknown=false;
    Decision affordable=Decision::Unknown,requirements=Decision::Unknown;
    bool purchaseRestricted=false;
    std::optional<int64_t> outputQuantity; // display only; amounts use AmountFor
    std::string vendorPage;
    std::vector<std::string> vendorLocations;
    std::map<std::string,std::string> vendorWaypoints;
};
inline std::string ResourceKey(const Component& c){
    if(c.target&&c.target->identity.id){
        const auto& id=c.target->identity;
        return std::string(id.type==EntityType::Currency?"currency:":"item:")+std::to_string(id.id);
    }
    return "unresolved:"+c.label;
}
// Qualify all simultaneous costs. Coalesce equal typed resources before
// checking stock; distinct unresolved source strings never become IDs.
template<class Stock> PurchaseOffer PurchaseFromMethod(const MethodEvidence& m,uint32_t item,
    PurchaseSource source,bool fresh,Stock stock){
    PurchaseOffer out;out.key=m.key;out.label=m.label;out.detail=m.detail;out.item=item;out.source=source;
    out.stale=!fresh;out.historical=m.availability==Availability::Historical;out.observed=m.observed;
    out.purchaseRestricted=m.purchaseRestricted;
    if(source==PurchaseSource::Vendor&&!out.historical){out.vendorPage=m.vendorPage;out.vendorLocations=m.vendorLocations;out.vendorWaypoints=m.vendorWaypoints;}
    out.outputQuantity=m.outputQuantity;
    out.availabilityUnknown=source==PurchaseSource::Vendor&&m.availability==Availability::Unknown;
    bool known=m.componentsComplete&&!m.components.empty()&&m.outputQuantity&&*m.outputQuantity>0;
    if(known&&m.components.size()==1){
        const auto& c=m.components.front();
        const auto required=AmountFor(m,c,1).required;
        if(required&&c.target&&c.target->identity.type==EntityType::Currency&&c.target->identity.id==1){
            out.gold=required;out.goldOnly=true;out.goldProgress=stock(*c.target,required);
            const auto& p=*out.goldProgress;
            if(fresh)out.affordable=p.shortage?Decision::No:p.available&&*p.available>=*required?Decision::Yes:Decision::Unknown;
            if(fresh&&out.historical)out.requirements=Decision::No;
            return out;
        }
    }
    bool coinOnly=known,unknownGold=!known,unknown=!known,shortage=false;
    int64_t gold=0;
    for(auto& c:CombineResources(m.components)){
        const auto required=AmountFor(m,c,1).required;
        const bool mapped=c.target&&c.target->identity.id&&
            (c.target->identity.type==EntityType::Currency||c.target->identity.type==EntityType::Item);
        const bool coin=mapped&&c.target->identity.type==EntityType::Currency&&c.target->identity.id==1;
        if(!coin)coinOnly=false;
        if(!mapped||!required)unknownGold=true;
        if(coin&&required){if(gold>std::numeric_limits<int64_t>::max()-*required)unknownGold=true;else gold+=*required;}
        PurchaseCost cost{c,{},required};
        if(mapped)cost.progress=stock(*c.target,required);
        if(!required||!cost.progress.available||*cost.progress.available<*required){
            if(required&&cost.progress.shortage)shortage=true;else unknown=true;
        }
        out.costs.push_back(std::move(cost));
    }
    if(!unknownGold)out.gold=gold;
    out.goldOnly=coinOnly&&out.gold.has_value();
    // Stale costs cannot establish present affordability. Historical
    // availability is a known unmet requirement only when current evidence.
    if(fresh)out.affordable=shortage?Decision::No:unknown?Decision::Unknown:Decision::Yes;
    if(fresh&&out.historical)out.requirements=Decision::No;
    // Current vendor availability is not individual purchase eligibility.
    return out;
}
// The racial tier/slot table is a price estimate, not a current offer.
inline MethodEvidence CulturalArmorEstimate(int64_t copper){
    MethodEvidence m;
    m.key="cultural:estimate";m.label="Cultural armor price estimate";
    m.method=Method::Vendor;m.availability=Availability::Unknown;
    m.outputQuantity=1;m.componentsComplete=copper>0;m.conditional=true;m.purchaseRestricted=true;
    m.detail="Derived racial armor price; current vendor availability and character eligibility are not verified.";
    if(copper>0)m.components.push_back({"coin","Coin",Target{ScopeIdentity::Numeric(EntityType::Currency,1),EntityType::Currency,"Coin"},copper});
    return m;
}
inline bool IsCulturalEstimate(const PurchaseOffer& o){return o.key=="cultural:estimate";}
inline bool CanonicalCoinVendor(const PurchaseOffer& o){
    return o.source==PurchaseSource::Vendor&&!o.vendorPage.empty()&&!o.historical&&
        !o.stale&&!o.availabilityUnknown&&o.goldOnly&&o.gold.has_value();
}
inline PurchaseOffer StockOffer(AcquisitionStock s){
    PurchaseOffer o;o.key="stock";o.label="Personal stock";o.item=s.item;o.source=PurchaseSource::Stock;
    o.stockCount=s.count;o.gold=0;o.goldOnly=true;o.affordable=Decision::Yes;return o;
}
struct PurchaseFilters {
    std::set<std::string> resources;
    int affordability=0,requirements=0; // 0 all, 1 yes, 2 no, 3 unknown
    bool operator==(const PurchaseFilters& b)const{return resources==b.resources&&affordability==b.affordability&&requirements==b.requirements;}
};
inline bool MatchesDecision(int filter,Decision d){
    return !filter||(filter==1&&d==Decision::Yes)||(filter==2&&d==Decision::No)||(filter==3&&d==Decision::Unknown);
}
inline bool MatchesOffer(const PurchaseOffer& o,int source,int maxGold,const PurchaseFilters& f){
    if(o.historical)return false;
    if(source==1&&o.source!=PurchaseSource::TradingPost)return false;
    if(source==2&&(o.source!=PurchaseSource::Vendor||IsCulturalEstimate(o)))return false;
    if(source==3&&o.source!=PurchaseSource::Stock)return false;
    if(maxGold>0&&(!o.gold||*o.gold>int64_t(maxGold)*10000))return false;
    if(!MatchesDecision(f.affordability,o.affordable)||!MatchesDecision(f.requirements,o.requirements))return false;
    if(!f.resources.empty()&&!(o.goldProgress&&f.resources.count("currency:1"))&&
       std::none_of(o.costs.begin(),o.costs.end(),[&](const auto& c){return f.resources.count(ResourceKey(c.component));}))return false;
    return true;
}
// Preserve stock-first behaviour for the existing TP and Vendor source
// filters when a matching purchase source exists. Resource facets still
// match only actual offer costs, not a zero-cost stock substitute.
inline bool MatchesSkinOffer(const PurchaseOffer& o,const std::vector<PurchaseOffer>& offers,
                             int source,int maxGold,const PurchaseFilters& filters){
    if(MatchesOffer(o,source,maxGold,filters))return true;
    if(o.source!=PurchaseSource::Stock||(source!=1&&source!=2)||!filters.resources.empty())return false;
    const auto wanted=source==1?PurchaseSource::TradingPost:PurchaseSource::Vendor;
    return MatchesOffer(o,0,maxGold,filters)&&std::any_of(offers.begin(),offers.end(),[&](const auto& route){
        return route.source==wanted&&!route.historical&&!route.availabilityUnknown&&!IsCulturalEstimate(route);
    });
}
// Compare current, fully known copper totals for one needed acquisition
// item (AmountFor charges the whole required bundle). Unknown eligibility
// is not a proof of an explicit purchase restriction being satisfied.
inline bool ComparableGold(const PurchaseOffer& o){
    if(IsCulturalEstimate(o))return false;
    if(o.source==PurchaseSource::Stock)return true;
    return o.goldOnly&&o.gold.has_value()&&!o.stale&&!o.historical&&!o.availabilityUnknown&&
        o.requirements!=Decision::No&&
        !(o.source==PurchaseSource::Vendor&&o.purchaseRestricted&&o.requirements!=Decision::Yes);
}
inline bool PreferGold(const PurchaseOffer& a,const PurchaseOffer& b){
    if(a.source==PurchaseSource::Stock)return b.source!=PurchaseSource::Stock;
    if(b.source==PurchaseSource::Stock)return false;
    if(ComparableGold(a)!=ComparableGold(b))return ComparableGold(a);
    if(!ComparableGold(a))return false;
    if(a.gold!=b.gold)return a.gold<b.gold;
    return a.source==PurchaseSource::TradingPost&&b.source==PurchaseSource::Vendor;
}
// With no comparable current price, retain cached vendor alternatives,
// preferring current observations to uncertain observations.
// Do not compare different resources or imply that a restriction is met.
inline int FallbackRank(const PurchaseOffer& o){
    if(o.source!=PurchaseSource::Vendor)return 0;
    return o.historical?0:o.availabilityUnknown?2:o.stale?3:4;
}
// Presentation classification is independent of the underlying acquisition
// method. Preserve existing source order; estimates are not vendor results.
enum class ShoppingResultSource { TradingPost, Vendor, Stock, Estimate };
inline const char* ShoppingSourceLabel(ShoppingResultSource source){
    switch(source){
    case ShoppingResultSource::TradingPost:return "TP";
    case ShoppingResultSource::Vendor:return "Vendor";
    case ShoppingResultSource::Stock:return "Stock";
    case ShoppingResultSource::Estimate:return "Estimate";
    }
    return "";
}
struct ShoppingResult {
    ShoppingResultSource source=ShoppingResultSource::TradingPost;
    std::optional<int64_t> comparablePrice;
};
inline ShoppingResult ClassifyShoppingResult(const PurchaseOffer& offer,bool counted){
    ShoppingResult result;
    result.source=IsCulturalEstimate(offer)?ShoppingResultSource::Estimate:
        offer.source==PurchaseSource::Stock?ShoppingResultSource::Stock:
        offer.source==PurchaseSource::Vendor?ShoppingResultSource::Vendor:ShoppingResultSource::TradingPost;
    if(counted&&ComparableGold(offer))result.comparablePrice=offer.gold;
    return result;
}
// Noncomparable results always follow priced results, in either direction.
// Their displayed estimates must never become a numeric sort key.
inline int CompareShoppingPrice(const ShoppingResult& a,const ShoppingResult& b,bool ascending){
    if(a.comparablePrice.has_value()!=b.comparablePrice.has_value())return a.comparablePrice?-1:1;
    if(!a.comparablePrice)return 0;
    const int cmp=*a.comparablePrice<*b.comparablePrice?-1:*a.comparablePrice>*b.comparablePrice?1:0;
    return ascending?cmp:-cmp;
}
struct ShoppingSummary {
    int tpCount=0,vendorCount=0,stockCount=0,estimateCount=0;
    int64_t tpTotal=0,vendorTotal=0;
    void Add(const ShoppingResult& result){
        switch(result.source){
        case ShoppingResultSource::TradingPost:++tpCount;tpTotal+=result.comparablePrice.value_or(0);break;
        case ShoppingResultSource::Vendor:++vendorCount;vendorTotal+=result.comparablePrice.value_or(0);break;
        case ShoppingResultSource::Stock:++stockCount;break;
        case ShoppingResultSource::Estimate:++estimateCount;break;
        }
    }
};
struct MatchingOffers {
    std::vector<size_t> indices;
    size_t representative=0;
    bool counted=false;
};
template<class Search> MatchingOffers GroupOffers(const std::vector<PurchaseOffer>& offers,int source,int maxGold,
                                                  const PurchaseFilters& filters,Search search){
    MatchingOffers result;
    for(size_t i=0;i<offers.size();++i){
        const auto& offer=offers[i];
        if(!search(i)||!MatchesSkinOffer(offer,offers,source,maxGold,filters))continue;
        if(result.indices.empty()||(!result.counted&&
            FallbackRank(offer)>FallbackRank(offers[result.representative])))result.representative=i;
        result.indices.push_back(i);
        if(ComparableGold(offer)&&(!result.counted||PreferGold(offer,offers[result.representative]))){
            result.representative=i;result.counted=true;
        }
    }
    return result;
}
}
