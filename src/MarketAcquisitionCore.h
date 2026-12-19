#pragma once
// Portable immediate-purchase projection shared by selected items and Shopping.
// Depends only on qualified cached Commerce evidence, never transport/admission.
#include "CommercePriceCore.h"
#include "AcquisitionGraph.h"
namespace AlterEgo::Acquisition {
struct MarketPurchaseEvidence {
    uint32_t item=0;
    bool fresh=false;
    MethodEvidence method;
};
inline std::optional<MarketPurchaseEvidence> ProjectMarketPurchase(const Skinventory::PriceInfo& price,
        uint32_t exactId,int64_t now,int64_t ttl){
    const auto listing=Skinventory::ProjectMarketListing(price,exactId,now,ttl);
    // A future observation is not a qualified acquisition quote; a retained
    // past listing is useful context but does not establish current availability.
    if(!listing||!listing->buyFromTP||listing->future)return std::nullopt;
    MarketPurchaseEvidence result;result.item=listing->item;result.fresh=!listing->stale;
    auto& method=result.method;
    method.key="anet:market";method.label="Trading Post";method.method=Method::Market;
    method.conditional=true;method.observed=listing->observed;
    method.availability=result.fresh?Availability::Current:Availability::Unknown;
    method.outputQuantity=1;method.componentsComplete=true;
    if(!result.fresh){method.label+=" (stale quote)";method.detail="Cached listing; current purchase availability unknown.";}
    method.components.push_back({"coin","Coin",Target{ScopeIdentity::Numeric(EntityType::Currency,1),EntityType::Currency,"Coin"},
        listing->buyFromTP,listing->observed});
    return result;
}
}
