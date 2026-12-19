#include "SkinBrowserPresentation.h"
#include "AddonShared.h"
#include "CatalogPresentation.h"
#include "ItemPresentation.h"
#include "OwnedSkins.h"
#include "Commerce.h"
#include "AcquisitionRuntime.h"
#include "ChatLink.h"
#include <algorithm>
#include <map>
#include <string>
#include <vector>

namespace AlterEgo::SkinBrowserPresentation {
// One cached catalog/ownership projection serves Browser and Shopping facets.
const SkinBrowserData& GetSkinBrowserData() {
    static SkinBrowserData data;
    const auto catalog=Skinventory::SkinCache::GetGeneration();
    const auto owner=Skinventory::OwnedSkins::GetGeneration();
    const bool has=Skinventory::OwnedSkins::HasData();
    if(data.catalog!=catalog) {
        data.rows=Skinventory::SkinCache::GetCatalogSnapshot();
        std::sort(data.rows.begin(),data.rows.end(),[](const auto& a,const auto& b){
            return a.name==b.name?a.id<b.id:a.name<b.name;
        });
    }
    if(data.ownership!=owner||data.hasOwnership!=has)
        data.owned=Skinventory::OwnedSkins::GetOwnedSnapshot();
    if(data.catalog!=catalog||data.ownership!=owner||data.hasOwnership!=has) {
        data.facets=Skinventory::CountFacets(data.rows,data.owned,has);
        data.catalog=catalog;data.ownership=owner;data.hasOwnership=has;
    }
    return data;
}
AlterEgo::UI::FilterChips SkinFilterChips(Skinventory::SkinFilters& filters,
    std::function<void()> changed) {
    AlterEgo::UI::FilterChips chips;
    auto add=[&](const char* group,Skinventory::Choices& values) {
        for(const auto& value:values) {
            auto* set=&values;
            std::string label=value=="Weapon"?"Weapons":value;
            chips.push_back({std::string(group)+":"+value,label,[set,value,&filters,changed] {
                set->erase(value);filters.Prune();changed();
            }});
        }
    };
    add("category",filters.category);add("weight",filters.weight);add("slot",filters.slot);
    add("weapon",filters.weapon);add("rarity",filters.rarity);
    return chips;
}
void DrawSkinFilters(Skinventory::SkinFilters& filters,const SkinBrowserData& data,
                            const std::function<void()>& changed) {
    const auto draw=[&](const char* label,Skinventory::Choices& selected,
                        const std::map<std::string,Skinventory::SkinCounts>& counts,
                        const std::vector<std::string>& order) {
        std::vector<std::pair<std::string,std::string>> options;
        auto append=[&](const std::string& value) {
            if(value.empty())return;
            std::string text=value=="Weapon"?"Weapons":value;
            const auto it=counts.find(value);
            if(it!=counts.end())text+=" ("+(data.hasOwnership?std::to_string(it->second.owned)+"/":"")+std::to_string(it->second.total)+")";
            options.emplace_back(value,text);
        };
        for(const auto& v:order)append(v);
        for(const auto& kv:counts)if(std::find(order.begin(),order.end(),kv.first)==order.end())append(kv.first);
        if(AlterEgo::UI::MultiFilterChoice(label,selected,options)) {filters.Prune();changed();}
    };
    draw("Category",filters.category,data.facets.category,{"Armor","Weapon","Back","Gathering"});
    if(Skinventory::Allows(filters.category,"Armor")) {
        draw("Armor weight",filters.weight,data.facets.weight,AlterEgo::CatalogEquipment::ArmorWeights());
        draw("Armor type",filters.slot,data.facets.slot,AlterEgo::CatalogEquipment::ArmorTypes());
    }
    if(Skinventory::Allows(filters.category,"Weapon"))
        draw("Weapon type",filters.weapon,data.facets.weapon,Skinventory::SkinCache::GetWeaponTypes());
    draw("Rarity",filters.rarity,data.facets.rarity,{"Junk","Basic","Fine","Masterwork","Rare","Exotic","Ascended","Legendary"});
}

// All Skinventory surfaces use this same menu, scoped to the actual row/skin.
void RenderSkinContextMenu(const SkinventoryViewRuntime& runtime,const Skinventory::SkinInfo& skin,uint32_t stockItem,uint32_t offerItem,const AlterEgo::Acquisition::PurchaseOffer* offer) {
    if (!ImGui::BeginPopupContextItem("##skin_actions")) return;
    using namespace AlterEgo::UI;
    const auto price=Skinventory::Commerce::GetPrice(skin.id);
    const uint32_t priced=price&&price->tradeable?price->item_id:0;
    if(!stockItem)stockItem=AlterEgo::Acquisition::SkinStock(skin.id,runtime.account(),AlterEgo::Acquisition::SkinStockCandidates()).item;
    const bool separateStock=stockItem&&stockItem!=priced;
    const bool separateOffer=offerItem&&offerItem!=priced&&offerItem!=stockItem;
    const bool vendor=offer&&!offer->historical&&!offer->vendorPage.empty();
    const bool grouped=priced||separateStock||separateOffer||vendor;
    {
        const auto heading=MenuObjectHeading("Skin",skin.name);
        MenuSection section("skin",grouped?heading.c_str():nullptr);
        CopyNameMenuItem(skin.name);
        CopyEntityChatLink(AlterEgo::LINK_SKIN,skin.id);
        if(NativePreviewMenuAction(runtime.canPreview()))
            runtime.preview(AlterEgo::ChatLink::EncodeSkin(skin.id));
        ReferenceWikiSearchAction(AlterEgo::ChatLink::EncodeSkin(skin.id));
    }
    if(priced){
        const auto name=Skinventory::Commerce::GetItemName(priced);
        const auto heading=MenuObjectHeading("Trading Post Item",name);
        MenuSection section("tradingpost",heading.c_str(),true);
        CopyNameMenuItem(name);
        CopyEntityChatLink(AlterEgo::LINK_ITEM,priced);
        FindInInventoryMenuAction(priced,runtime.openInventory);
    }
    if(separateStock){
        const auto item=ItemMenuEntity("Owned Item",stockItem);
        const auto heading=MenuObjectHeading("Owned Item",item.name);
        MenuSection section("owned",heading.c_str(),true);
        RenderMenuEntityCopy(item);
        FindInInventoryMenuAction(stockItem,runtime.openInventory);
    }
    if(separateOffer){
        const auto item=ItemMenuEntity("Acquisition Item",offerItem);
        const auto heading=MenuObjectHeading("Acquisition Item",item.name);
        MenuSection section("offer_item",heading.c_str(),true);
        RenderMenuEntityCopy(item);
        FindInInventoryMenuAction(offerItem,runtime.openInventory);
    }
    if(vendor){
        const auto heading=MenuObjectHeading("Vendor",offer->vendorPage);
        MenuSection section("vendor",heading.c_str(),true);
        AlterEgo::Acquisition::VendorReferenceActions(offer->vendorPage,offer->vendorLocations,offer->vendorWaypoints);
    }
    ImGui::EndPopup();
}

}
