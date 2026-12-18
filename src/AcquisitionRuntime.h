#pragma once
// Selected-entity runtime adapter. The existing background group, reference
// scope registry, connection owners and status controls remain authoritative.
#include "AcquisitionGraph.h"
#include "RefreshPolicy.h"
#include "ShoppingAcquisitionCore.h"
#include <unordered_map>
#include "RefreshStatusCore.h"
#include "StartupCoordinator.h"
namespace AlterEgo::NativeInventory {struct LiveItemAdmission;struct LiveStockSelection;}
namespace AlterEgo::NativeAccounts::InventorySource {struct ReadModel;}
namespace AlterEgo::Acquisition {
struct Inspection {
    bool selected=false,busy=false,queued=false,canRefresh=false,partial=false;
    RefreshStatus::Aggregate coverage;
    RefreshStatus::DisplayRows freshness,activity;
};
void BeginFrame(Startup::Readiness wiki);
void EndFrame();
void Reset(); // after workers are joined
void Panel(Surface surface,const Target& target,const std::string& account,bool showHeading=true,const std::string& skinWeight={});
void VendorReferenceActions(const std::string& vendorPage,const std::vector<std::string>& locations,
    const std::map<std::string,std::string>& waypoints);
void ManualRefresh(Surface surface);
struct VendorOffer {uint32_t item=0;MethodEvidence method;};
struct ShoppingReference {
    std::map<uint32_t,std::vector<VendorOffer>> bySkin;
    uint64_t generation=0;
    size_t offerCount=0;
    bool unavailable=false,truncated=false;
    bool publicUnavailable=false,wikiMissing=false,wikiUnavailable=false;
};
// Local-only cached reference projection: asynchronous on actual visits and
// manual refresh, independent of search/filter and ordinary row rendering.
std::shared_ptr<const ShoppingReference> ShoppingOffers(uint64_t visit);
using SkinCandidateMap=std::unordered_map<uint32_t,std::vector<uint32_t>>;
const SkinCandidateMap& SkinStockCandidates();
AcquisitionStock SkinStock(uint32_t skin,const std::string& account,const SkinCandidateMap& candidates);
// One coherent account read model and per-resource evidence memo per
// Shopping rebuild. The selected detail uses the same ResourceProgress.
class PurchaseEvaluation {
    std::string account_;
    std::shared_ptr<const NativeAccounts::InventorySource::ReadModel> view_;
    std::shared_ptr<const NativeInventory::LiveStockSelection> liveStock_;
    std::map<ScopeIdentity,StockProgress> resources_;
public:
    explicit PurchaseEvaluation(std::string account);
    PurchaseEvaluation(std::string account,std::shared_ptr<const NativeAccounts::InventorySource::ReadModel> view,
        const NativeInventory::LiveItemAdmission& admission);
    AcquisitionStock Stock(uint32_t skin,const SkinCandidateMap& candidates)const;
    PurchaseOffer Evaluate(const MethodEvidence&,uint32_t,PurchaseSource,bool fresh);
    RefreshEngine::BalanceDemand Balances()const;
    ResourceCoverage Coverage()const{ResourceCoverage out;for(const auto& entry:resources_)out.Add(entry.second);return out;}
};
// Reuse the same complete-coverage and usable-loose-stock qualifier for
// Compare's exact item assistance; target character permits character-bound stock.
StockProgress InspectRequiredItemStock(uint32_t id,int64_t required,const std::string& account,
    const std::string& character,const NativeAccounts::InventorySource::ReadModel& view);
// Same account-scoped Wallet qualification as the selected acquisition graph.
StockProgress InspectCoinBalance(std::optional<int64_t> required,const std::string& account,
    const NativeAccounts::InventorySource::ReadModel& view);
void RenderPurchaseDetails(const PurchaseOffer&);
Inspection Inspect(Surface surface,bool details=false);
}
