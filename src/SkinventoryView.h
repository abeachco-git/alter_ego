#pragma once
#include "SkinBrowserCore.h"
#include "ShoppingAcquisitionCore.h"
#include "RefreshStatusCore.h"
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// All browser/shopping navigation and presentation state is owned by the
// existing runtime instance and borrowed synchronously by the view.
// Only shopListDirty is written by an existing cross-thread callback.
struct SkinventoryViewState {
    struct ShopEntry {
        uint32_t skinId;
        int64_t price;  // copper, only meaningful when the selected offer has known gold cost
        AlterEgo::Acquisition::ShoppingResult result; // shared row, sort and aggregate classification
        std::string name, subtype;
        uint32_t ownedItem=0;
        size_t candidateIndex=0,representative=0;
        std::vector<size_t> matching;
    };
    int activeTab=0; // Browser, Shopping List
    bool switchToBrowser=false, switchToShopping=false, scrollToSkin=false;
    Skinventory::SkinFilters browserFilters;
    float listWidth=420.f;
    uint32_t selectedId=0;
    char search[256]="";
    bool showOwned=true, showUnowned=true;
    int viewMode=Skinventory::Browser::Groups;
    std::set<std::string> expandedGroups;
    std::vector<ShopEntry> shopList;
    std::atomic<bool> shopListDirty{true};
    bool shopNeedsPrices=true, shopForcePrices=false;
    std::size_t shopMissingPrices=0, shopStalePrices=0;
    std::vector<uint32_t> shopPriceItemIds;
    AlterEgo::RefreshStatus::Aggregate shopPriceActivity;
    int64_t shopPriceSampleAt=0;
    AlterEgo::Acquisition::ResourceCoverage shopResourceCoverage;
    std::string shopQuery;
    Skinventory::SkinFilters shopFilters;
    int shopSource=0, shopMaxGold=0;
    AlterEgo::Acquisition::PurchaseFilters shopPurchases;
    bool shopFilterDirty=true;
};

// Runtime lifecycle/navigation, persistence and game actions remain in the
// coordinator. The view never retains these callbacks beyond this render.
struct SkinventoryViewRuntime {
    void (*markNavigation)();
    bool (*saveSession)();
    bool (*saveSettings)();
    bool (*canPreview)();
    void (*preview)(const std::string&);
    void (*openInventory)(uint32_t);
    void (*openSkin)(uint32_t);
    std::string (*account)();
};

void RevealSkinInBrowser(SkinventoryViewState& state,uint32_t id);
void RenderSkinventoryView(SkinventoryViewState& state,const SkinventoryViewRuntime& runtime,uint64_t visit);
void RenderSkinventoryStatusRow(SkinventoryViewState& state,std::string (*accountProvider)());
