#pragma once
#include "SkinventoryView.h"
#include "UIControls.h"
#include "SkinCache.h"
#include "SkinFilters.h"
#include <functional>
#include <unordered_set>

namespace AlterEgo::SkinBrowserPresentation {
// One render-owned snapshot and facet projection shared by both consumers.
struct SkinBrowserData {
    uint64_t catalog=uint64_t(-1), ownership=uint64_t(-1);
    bool hasOwnership=false;
    std::vector<Skinventory::SkinInfo> rows;
    std::unordered_set<uint32_t> owned;
    Skinventory::SkinFacets facets;
};

const SkinBrowserData& GetSkinBrowserData();
UI::FilterChips SkinFilterChips(Skinventory::SkinFilters& filters,std::function<void()> changed);
void DrawSkinFilters(Skinventory::SkinFilters& filters,const SkinBrowserData& data,const std::function<void()>& changed);
void RenderSkinContextMenu(const SkinventoryViewRuntime& runtime,const Skinventory::SkinInfo& skin,
    uint32_t stockItem=0,uint32_t offerItem=0,const Acquisition::PurchaseOffer* offer=nullptr);
void RenderSkinShoppingList(SkinventoryViewState& state,const SkinventoryViewRuntime& runtime,uint64_t visit);
}
