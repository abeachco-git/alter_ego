#pragma once
// Synchronous acquisition presentation, with explicit render-owned expansion.
// Runtime retains all qualified evidence, worker and snapshot ownership.
#include "AcquisitionGraph.h"
#include "ShoppingAcquisitionCore.h"
#include "StartupCoordinator.h"
#include <functional>
namespace Skinventory {struct ItemMarketQuote;}
namespace AlterEgo::Acquisition::View {
using ResourceInspector=std::function<StockProgress(const Target&,std::optional<int64_t>)>;
using AchievementInspector=std::function<std::string(const Target&)>;
void DrawNode(const Node& node,Expansion& expansion,Startup::Readiness wiki,
              const ResourceInspector& resourceProgress,const AchievementInspector& achievementProgress,
              std::optional<int64_t> needed,bool& changed,bool& opening,bool separateMarket=false);
void DrawInventoryMarketQuote(const Skinventory::ItemMarketQuote& quote,const StockProgress& balance);
void DrawResourceCost(const std::string& name,bool coin,std::optional<int64_t> quantity,
                      std::optional<int64_t> required,bool partial,bool showQuantityState,
                      const StockProgress& progress,float right);
}
