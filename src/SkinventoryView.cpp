#include <windows.h>
#include <shellapi.h>
#include "imgui.h"
#include "imgui_internal.h"
#include "AddonShared.h"
#include "UIControls.h"
#include "SkinventoryView.h"
#include "NavigationHistory.h"
#include "ItemPresentation.h"
#include "CatalogPresentation.h"
#include "AutoRefreshPolicy.h"
#include "OwnedSkins.h"
#include "Commerce.h"
#include "CommercePriceCore.h"
#include "WikiImage.h"
#include "NativeAccounts.h"
#include "RefreshUI.h"
#include "AcquisitionRuntime.h"
#include "WikiAcquisition.h"
#include "InventorySource.h"
#include "PublicCacheSchema.h"
#include <algorithm>
#include <chrono>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <sstream>

// One cached catalog/ownership projection serves Browser and Shopping facets.
struct SkinBrowserData {
    uint64_t catalog=uint64_t(-1), ownership=uint64_t(-1);
    bool hasOwnership=false;
    std::vector<Skinventory::SkinInfo> rows;
    std::unordered_set<uint32_t> owned;
    Skinventory::SkinFacets facets;
};
static const SkinBrowserData& GetSkinBrowserData() {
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
static AlterEgo::UI::FilterChips SkinFilterChips(Skinventory::SkinFilters& filters,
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
static void DrawSkinFilters(Skinventory::SkinFilters& filters,const SkinBrowserData& data,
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
void RevealSkinInBrowser(SkinventoryViewState& state,uint32_t id) {
    const auto skin=Skinventory::SkinCache::GetSkin(id);
    if(skin && !state.browserFilters.Matches(*skin)) state.browserFilters={};
    const auto link=Skinventory::Search::ParseCatalogLink(state.search);
    if(skin&&(link.active?!link.Matches(AlterEgo::LINK_SKIN,id):
        !Skinventory::Search::MatchesId(skin->name,skin->id,Skinventory::Search::Words(state.search))))state.search[0]='\0';
    if(Skinventory::OwnedSkins::HasData()) {
        const bool owned=Skinventory::OwnedSkins::IsOwned(id);
        if((owned&&!state.showOwned)||(!owned&&!state.showUnowned))state.showOwned=state.showUnowned=true;
    }
    // Direct navigation must remain visible in the search-first list.
    if(state.viewMode==Skinventory::Browser::List&&
        !Skinventory::Browser::Prepare(state.viewMode,state.search,
            Skinventory::Browser::HasFilter(state.browserFilters,Skinventory::OwnedSkins::HasData(),
                state.showOwned,state.showUnowned),id).show)
        snprintf(state.search,sizeof(state.search),"%u",id);
}
// All Skinventory surfaces use this same menu, scoped to the actual row/skin.
static void RenderSkinContextMenu(const SkinventoryViewRuntime& runtime,const Skinventory::SkinInfo& skin,uint32_t stockItem=0,uint32_t offerItem=0) {
    if (!ImGui::BeginPopupContextItem("##skin_actions")) return;
    using namespace AlterEgo::UI;
    const auto price=Skinventory::Commerce::GetPrice(skin.id);
    const uint32_t priced=price&&price->tradeable?price->item_id:0;
    if(!stockItem)stockItem=AlterEgo::Acquisition::SkinStock(skin.id,runtime.account(),AlterEgo::Acquisition::SkinStockCandidates()).item;
    const bool separateStock=stockItem&&stockItem!=priced;
    const bool separateOffer=offerItem&&offerItem!=priced&&offerItem!=stockItem;
    const auto wiki=Skinventory::WikiImage::GetWikiData(skin.id);
    const bool vendor=!wiki.vendor_waypoint.empty();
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
        if(MenuAction("Find in Inventory",MenuIcon::Search))runtime.openInventory(priced);
    }
    if(separateStock){
        const auto item=ItemMenuEntity("Owned Item",stockItem);
        const auto heading=MenuObjectHeading("Owned Item",item.name);
        MenuSection section("owned",heading.c_str(),true);
        RenderMenuEntityCopy(item);
        if(MenuAction("Find in Inventory",MenuIcon::Search))runtime.openInventory(stockItem);
    }
    if(separateOffer){
        const auto item=ItemMenuEntity("Acquisition Item",offerItem);
        const auto heading=MenuObjectHeading("Acquisition Item",item.name);
        MenuSection section("offer_item",heading.c_str(),true);
        RenderMenuEntityCopy(item);
        if(MenuAction("Find in Inventory",MenuIcon::Search))runtime.openInventory(offerItem);
    }
    if(vendor){
        MenuSection section("vendor","Vendor",true);
        CopyNativeLinkMenuItem(wiki.vendor_waypoint,"Copy Waypoint");
    }
    ImGui::EndPopup();
}

static void RenderSkinEntityTooltip(const std::string& name,const std::string& rarity,bool hasOwnerData,bool owned){
    using namespace AlterEgo::UI;
    ImGui::BeginTooltipEx(ImGuiWindowFlags_None,ImGuiTooltipFlags_OverridePreviousTooltip);
    TooltipLine(name.c_str(),GetSkinRarityColor(rarity));
    if(hasOwnerData)TooltipLine(owned?"Owned":"Not owned",owned?ImVec4(.35f,.82f,.35f,1.f):ImVec4(.55f,.55f,.55f,1.f));
    ImGui::EndTooltip();
}

static void RenderSkinList(SkinventoryViewState& state,const SkinventoryViewRuntime& runtime,float width,uint64_t visit) {
    AlterEgo::UI::BeginChild("SkinList", ImVec2(width, 0), true);
    const auto& data=GetSkinBrowserData();
    const bool hasOwnerData=data.hasOwnership;
    const auto changed=[&runtime] {runtime.saveSession();};
    AlterEgo::UI::SearchToolbar("skin_browser","Search skins, ID or link...",state.search,
        [&] {
            auto chips=SkinFilterChips(state.browserFilters,changed);
            if(hasOwnerData&&state.showOwned!=state.showUnowned)
                chips.push_back({"ownership",state.showOwned?"Owned":"Unowned",[&state,&runtime]{state.showOwned=state.showUnowned=true;runtime.saveSession();}});
            return chips;
        },
        [&] {
            DrawSkinFilters(state.browserFilters,data,changed);
            int ownership=state.showOwned&&!state.showUnowned?1:!state.showOwned&&state.showUnowned?2:0;
            const char* options[]={"All","Owned","Unowned"};
            if(hasOwnerData) {
                if(AlterEgo::UI::FilterChoice("Ownership",ownership,options,3)) {
                    state.showOwned=ownership!=2;state.showUnowned=ownership!=1;changed();
                }
            } else ImGui::TextDisabled("Ownership data not loaded");
        },[&]{state.browserFilters={};state.showOwned=state.showUnowned=true;changed();});
    struct SkinDisplayEntry {uint32_t id;bool owned;};
    namespace Browser=Skinventory::Browser;
    static std::vector<SkinDisplayEntry> displaySkins;
    static std::vector<Browser::Node> roots;
    static std::vector<Browser::Line> visibleLines;
    static std::set<std::string> visibleExpansion;
    static bool visibleForced=false;
    static int previousMode=-1;
    static bool previousShow=false;
    static std::vector<std::string> previousWords;
    static Skinventory::Search::CatalogLink previousLink;
    static Skinventory::FilterResult result;
    static Skinventory::SkinFilters previous;
    static uint64_t catalog=uint64_t(-1),owner=uint64_t(-1);
    static bool has=false,showOwned=true,showUnowned=true;
    static std::string query;
    const std::string current=state.search;
    static uint64_t lastVisit=0;
    const auto prepared=Browser::Prepare(state.viewMode,current,
        Browser::HasFilter(state.browserFilters,hasOwnerData,state.showOwned,state.showUnowned),state.selectedId);
    const bool projectionChanged=lastVisit!=visit||catalog!=data.catalog||owner!=data.ownership||has!=hasOwnerData||
        previous!=state.browserFilters||query!=current||showOwned!=state.showOwned||showUnowned!=state.showUnowned||
        previousMode!=state.viewMode||previousShow!=prepared.show||previousWords!=prepared.words||previousLink!=prepared.link;
    if(projectionChanged) {
        previousMode=state.viewMode;previousShow=prepared.show;previousWords=prepared.words;previousLink=prepared.link;
        lastVisit=visit;catalog=data.catalog;owner=data.ownership;has=hasOwnerData;previous=state.browserFilters;query=current;
        showOwned=state.showOwned;showUnowned=state.showUnowned;
        result=Skinventory::FilterSkins(data.rows,data.owned,previous,prepared.words,has,showOwned,showUnowned,true,prepared.link);
        displaySkins.clear();
        if(prepared.show){
            displaySkins.reserve(result.displayed.size());
            for(const auto& e:result.displayed)displaySkins.push_back({e.first,e.second});
        }
        visibleLines.clear();roots.clear();
        if(state.viewMode==Browser::Groups)roots=Browser::BuildGroups(data.rows,result);
    }
    const int ownedCount=result.scope.owned,totalCount=result.scope.total;
    const auto eligibleBranch=[](const Browser::Node&){return true;};
    const auto setAllGroups=[&](bool open){
        if(AlterEgo::GroupBrowse::SetTree(state.expandedGroups,roots,open,eligibleBranch))runtime.saveSession();
    };
    if(!prepared.show)ImGui::TextWrapped("Enter at least 3 characters or select a filter to browse skins.");
    else {
        if(prepared.shortQuery)ImGui::TextDisabled("Enter 3 characters to narrow these results.");
        ImGui::TextDisabled("%d matches / %d shown",result.searchMatches,(int)displaySkins.size());
        if(state.viewMode==Browser::Groups)AlterEgo::UI::ExpansionItemContext("##skin_count_expansion",true,!prepared.HasQuery(),setAllGroups);
    }
    ImGui::Separator();

    bool showStatus = hasOwnerData;
    float statusHeight = showStatus ? (ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y) : 0;
    float scrollHeight = ImGui::GetContentRegionAvail().y - statusHeight;

    AlterEgo::UI::BeginChild("SkinListScroll", ImVec2(0, scrollHeight));
    // Grid and compact list share stable activation semantics and domain action.
    const auto selectSkin=[&](const Skinventory::SkinInfo& skin){
        runtime.markNavigation();state.selectedId=skin.id;
        Skinventory::WikiImage::RequestImage(skin.id,skin.name,skin.weight_class);
        Skinventory::Commerce::FetchPriceForSkin(skin.id); // Explicit selection; the owner coalesces with visible detail demand.
    };
    // One compact-row renderer for List and Groups; preserve the existing
    // click, hover, context-menu and selected-skin request semantics.
    const float rowH=AlterEgo::UI::CatalogRowHeight();
    const auto renderSkinRow=[&](int row,size_t index){
        const auto& entry=displaySkins[index];auto skinOpt=Skinventory::SkinCache::GetSkin(entry.id);
        if(!skinOpt){ImGui::Dummy(ImVec2(0,rowH));return;}
        const auto& skin=*skinOpt;
        ImGui::PushID((int)entry.id);
        const auto hit=AlterEgo::UI::CatalogRow(row,state.selectedId==entry.id,AlterEgo::ArtworkRequest::SkinKey(entry.id),skin.icon_url,skin.name,skin.rarity,{},hasOwnerData&&!entry.owned,hasOwnerData?int(entry.owned):-1,[&]{RenderSkinEntityTooltip(skin.name,skin.rarity,hasOwnerData,entry.owned);});
        RenderSkinContextMenu(runtime,skin);ImGui::PopID();
        if(hit.clicked)selectSkin(skin);
    };
    if (state.viewMode == Browser::Grid) {
        // ===== Grid view =====
        const float tileSize = 36.0f;
        const float tileGap  = 3.0f;
        const float pitch=AlterEgo::UI::CatalogGridPitch(tileSize,tileGap);
        float availW = ImGui::GetContentRegionAvail().x;
        int cols = AlterEgo::UI::CatalogGridColumns(availW,tileSize,tileGap);
        int rows = ((int)displaySkins.size() + cols - 1) / cols;

        // Scroll-to-selected
        if (state.scrollToSkin) {
            for (int i = 0; i < (int)displaySkins.size(); i++) {
                if (displaySkins[i].id == state.selectedId) {
                    AlterEgo::UI::CatalogScrollToRow(i/cols,pitch);
                    state.scrollToSkin = false;
                    break;
                }
            }
        }

        ImDrawList* dl = ImGui::GetWindowDrawList();
        AlterEgo::UI::CatalogLines(rows,pitch,tileGap,[&](int r){
                for (int c = 0; c < cols; c++) {
                    int idx = r * cols + c;
                    if (idx >= (int)displaySkins.size()) break;
                    const auto& entry = displaySkins[idx];
                    auto skinOpt = Skinventory::SkinCache::GetSkin(entry.id);
                    if (c > 0) ImGui::SameLine(0, tileGap);
                    // Preserve the tile slot even if metadata is temporarily
                    // unavailable. Every grid line advances exactly pitch.
                    if (!skinOpt){ImGui::Dummy(ImVec2(tileSize,tileSize));continue;}
                    const auto& skin = *skinOpt;

                    bool selected = (state.selectedId == entry.id);
                    bool dim = hasOwnerData && !entry.owned;

                    const uint32_t displayId=AlterEgo::ArtworkRequest::SkinKey(entry.id);
                    const auto tmin=ImGui::GetCursorScreenPos();
                    const ImVec2 tmax(tmin.x+tileSize,tmin.y+tileSize);
                    const auto rc=GetSkinRarityColor(skin.rarity);
                    const auto bg=ImGui::ColorConvertFloat4ToU32(ImVec4(rc.x*.18f,rc.y*.18f,rc.z*.18f,1.f));
                    const auto border=ImGui::ColorConvertFloat4ToU32(dim?ImVec4(rc.x*.55f,rc.y*.55f,rc.z*.55f,.85f):rc);
                    ImGui::PushID(static_cast<int>(entry.id));
                    const auto hit=AlterEgo::UI::CatalogTile("##tile",tileSize,displayId,skin.icon_url,selected,bg,border,
                        dim?IM_COL32(160,160,160,110):IM_COL32_WHITE);

                    // Owned check (small green corner mark)
                    if (hasOwnerData && entry.owned) {
                        float cx = tmax.x - 6.0f;
                        float cy = tmin.y + 6.0f;
                        dl->AddCircleFilled(ImVec2(cx, cy), 4.0f, IM_COL32(0, 0, 0, 200));
                        dl->AddCircle(ImVec2(cx, cy), 4.0f, IM_COL32(111, 204, 122, 255), 12, 1.2f);
                        dl->AddLine(ImVec2(cx - 2, cy + 0), ImVec2(cx - 0.5f, cy + 1.5f),
                            IM_COL32(160, 230, 170, 255), 1.5f);
                        dl->AddLine(ImVec2(cx - 0.5f, cy + 1.5f), ImVec2(cx + 2.5f, cy - 2),
                            IM_COL32(160, 230, 170, 255), 1.5f);
                    }

                    if(hit.hovered)RenderSkinEntityTooltip(skin.name,skin.rarity,hasOwnerData,entry.owned);
                    RenderSkinContextMenu(runtime,skin);
                    ImGui::PopID();
                    if(hit.clicked)selectSkin(skin);
                }
                // The last tile already advances to the next line. An extra
                // Dummy here would add spacing not represented in the clipper.
        });
    } else if(state.viewMode==Browser::Groups) {
        const bool forceExpand=prepared.HasQuery();
        bool revealChanged=false;
        size_t revealIndex=displaySkins.size();
        if(state.scrollToSkin){
            for(size_t i=0;i<displaySkins.size();++i)if(displaySkins[i].id==state.selectedId){revealIndex=i;break;}
            if(revealIndex<displaySkins.size()&&!forceExpand)
                revealChanged=Browser::Reveal(roots,revealIndex,state.expandedGroups);
        }
        if(projectionChanged||revealChanged||visibleExpansion!=state.expandedGroups||visibleForced!=forceExpand){
            visibleExpansion=state.expandedGroups;visibleForced=forceExpand;
            visibleLines.clear();Browser::Flatten(roots,visibleExpansion,forceExpand,visibleLines);
        }
        if(state.scrollToSkin&&revealIndex<displaySkins.size()){
            for(size_t i=0;i<visibleLines.size();++i)if(visibleLines[i].isLeaf&&visibleLines[i].leaf==revealIndex){
                AlterEgo::UI::CatalogScrollToRow(static_cast<int>(i),rowH);state.scrollToSkin=false;break;
            }
        }
        bool expansionChanged=false;
        AlterEgo::UI::CatalogRows(static_cast<int>(visibleLines.size()),[&](int row){
            const auto& line=visibleLines[row];const auto& node=*line.node;
            const float indent=static_cast<float>(line.depth)*14.f;
            if(indent>0)ImGui::Indent(indent);
            ImGui::PushID(node.key.c_str());
            if(line.isLeaf)renderSkinRow(row,line.leaf);
            else {
                const bool open=AlterEgo::GroupBrowse::Expanded(state.expandedGroups,node.key,false,forceExpand);
                const auto label=node.label+(hasOwnerData?" ("+std::to_string(node.count.owned)+"/"+std::to_string(node.count.total)+")":" ("+std::to_string(node.count.total)+")");
                if(AlterEgo::UI::CatalogBranchRow(row,open,label)&&
                    AlterEgo::GroupBrowse::Toggle(state.expandedGroups,node.key,forceExpand))expansionChanged=true;
                AlterEgo::UI::ExpansionItemContext("##skin_group_expansion",false,!forceExpand,[&](bool value){
                    expansionChanged=AlterEgo::GroupBrowse::SetBranch(state.expandedGroups,node,value,eligibleBranch)||expansionChanged;
                });
            }
            ImGui::PopID();
            if(indent>0)ImGui::Unindent(indent);
        });
        if(expansionChanged)runtime.saveSession();
        AlterEgo::UI::ExpansionWindowContext("##skin_groups_expansion",!forceExpand,setAllGroups);
    } else {
        // Compact list retains the same clipper and exact selection behavior.
        if(state.scrollToSkin){
            for(int i=0;i<(int)displaySkins.size();++i)if(displaySkins[i].id==state.selectedId){
                AlterEgo::UI::CatalogScrollToRow(i,rowH);state.scrollToSkin=false;break;
            }
        }
        AlterEgo::UI::CatalogRows(static_cast<int>(displaySkins.size()),[&](int row){renderSkinRow(row,static_cast<size_t>(row));});
    }
    ImGui::EndChild();

    if (showStatus && totalCount > 0) {
        ImGui::Separator();
        float fraction = (float)ownedCount / (float)totalCount;
        char overlay[64];
        snprintf(overlay, sizeof(overlay), "%d / %d owned", ownedCount, totalCount);
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(0.25f, 0.65f, 0.25f, 1.0f));
        ImGui::ProgressBar(fraction, ImVec2(-1, 0), overlay);
        ImGui::PopStyleColor();
    }

    ImGui::EndChild();
}

static void RenderSkinDetailPanel(SkinventoryViewState& state,const SkinventoryViewRuntime& runtime) {
    AlterEgo::UI::BeginChild("SkinDetailPanel", ImVec2(0, 0), true);

    if (state.selectedId == 0) {
        ImGui::TextWrapped("Select a skin to view details.");
        ImGui::EndChild();
        return;
    }

    auto skinOpt = Skinventory::SkinCache::GetSkin(state.selectedId);
    if (!skinOpt) {
        ImGui::Text("Skin not found.");
        ImGui::EndChild();
        return;
    }
    const auto& skin = *skinOpt;

    auto sectionHeader = [](const char* label) {
        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.6f, 0.75f, 0.9f, 1.0f), "%s", label);
        ImGui::Separator();
    };

    std::string subtitle=skin.rarity;
    if(!skin.type.empty())subtitle+="  /  "+skin.type;
    if(!skin.subtype.empty())subtitle+=" "+Skinventory::SkinCategorySubtype(skin.type,skin.subtype);
    if(!skin.weight_class.empty())subtitle+="  /  "+skin.weight_class;
    AlterEgo::UI::CatalogBanner(skin.name,subtitle,skin.rarity,
        Skinventory::OwnedSkins::HasData()?(Skinventory::OwnedSkins::IsOwned(state.selectedId)?"OWNED":"NOT OWNED"):"");
    namespace A=AlterEgo::Acquisition;
    const auto stock=A::SkinStock(skin.id,runtime.account(),A::SkinStockCandidates());
    ImGui::PushID((int)skin.id);RenderSkinContextMenu(runtime,skin,stock.item);ImGui::PopID();
    ImGui::TextColored(ImVec4(0.45f, 0.45f, 0.45f, 1.0f), "ID: %u", skin.id);

    // Pricing (unowned only)
    bool isOwned = Skinventory::OwnedSkins::HasData() &&
                   Skinventory::OwnedSkins::IsOwned(state.selectedId);
    if (!isOwned) {
        // Selection and mapping publication are explicit visible demand, not filtering or hover.
        static uint32_t lastPriceSkin=0;
        static uint64_t lastMapping=uint64_t(-1);
        const auto mapping=Skinventory::Commerce::GetMappingGeneration();
        const bool automatic=AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::TradingPrices);
        if(!automatic)lastPriceSkin=0;
        if(automatic&&Skinventory::Commerce::IsItemMapReady()&&(lastPriceSkin!=skin.id||lastMapping!=mapping)){
            lastPriceSkin=skin.id;lastMapping=mapping;Skinventory::Commerce::FetchPriceForSkin(skin.id);
        }
        int vendorPrice = Skinventory::Commerce::GetVendorPrice(state.selectedId);
        const auto inspection=Skinventory::Commerce::InspectSkinPrice(skin.id);
        const auto& price=inspection.price;
        {
            sectionHeader("Pricing");
            if(stock.item){
                auto name=Skinventory::Commerce::GetItemName(stock.item);
                if(name.empty())name="Item #"+std::to_string(stock.item);
                ImGui::TextWrapped("In personal stock: %s x%lld",name.c_str(),(long long)stock.count);
                AlterEgo::UI::EntityContext("##acquisition_stock",[&]{
                    ReferenceEntityActions(name,AlterEgo::LINK_ITEM,stock.item);
                    if(AlterEgo::UI::MenuAction("Find in Inventory",AlterEgo::UI::MenuIcon::Search))runtime.openInventory(stock.item);
                });
                ImGui::Text("Additional purchase cost:");ImGui::SameLine();RenderCoins(0);
                ImGui::TextDisabled("Unlock eligibility is not verified.");
            }

            if (vendorPrice > 0) {
                ImGui::TextColored(ImVec4(0.4f, 0.8f, 0.4f, 1.0f), "Vendor:");
                ImGui::SameLine();
                RenderCoins(vendorPrice);
            }

            if (price) {
                if (price->tradeable) {
                    const auto itemName = Skinventory::Commerce::GetItemName(price->item_id);
                    if (!itemName.empty() && itemName != skin.name) {
                        ImGui::TextDisabled("TP item:"); ImGui::SameLine();
                        ImGui::TextWrapped("%s", itemName.c_str());
                    }
                    if (price->sell_price > 0 && price->sell_quantity > 0) {
                        ImGui::Text("TP Buy:");
                        ImGui::SameLine();
                        RenderCoins(price->sell_price);
                    }
                    if (price->buy_price > 0 && price->buy_quantity > 0) {
                        ImGui::Text("TP Sell:");
                        ImGui::SameLine();
                        RenderCoins(price->buy_price);
                    }
                }
            }
            ImGui::TextDisabled("%s",inspection.detail.c_str());
        }
    }

    // Acquisition
    {
        auto wikiData = Skinventory::WikiImage::GetWikiData(state.selectedId);
        bool hasAny = !wikiData.acquisition.empty() || !wikiData.collection.empty() ||
                      !wikiData.set_name.empty() || !wikiData.vendor_name.empty();
        if (hasAny) {
            sectionHeader("Acquisition");
            if (!wikiData.acquisition.empty()) {
                ImGui::TextColored(ImVec4(0.8f, 0.8f, 0.6f, 1.0f), "Source:");
                ImGui::SameLine();
                ImGui::TextWrapped("%s", wikiData.acquisition.c_str());
            }
            if (!wikiData.collection.empty()) {
                ImGui::TextColored(ImVec4(0.8f, 0.8f, 0.6f, 1.0f), "Collection:");
                ImGui::SameLine();
                ImGui::TextWrapped("%s", wikiData.collection.c_str());
            }
            if (!wikiData.set_name.empty()) {
                ImGui::TextColored(ImVec4(0.8f, 0.8f, 0.6f, 1.0f), "Set:");
                ImGui::SameLine();
                ImGui::TextWrapped("%s", wikiData.set_name.c_str());
            }
            if (!wikiData.vendor_name.empty()) {
                ImGui::TextColored(ImVec4(0.8f, 0.8f, 0.6f, 1.0f), "Vendor:");
                ImGui::SameLine();
                if (!wikiData.vendor_location.empty()) {
                    ImGui::TextWrapped("%s (%s)", wikiData.vendor_name.c_str(),
                                       wikiData.vendor_location.c_str());
                } else {
                    ImGui::TextWrapped("%s", wikiData.vendor_name.c_str());
                }
            }
            if (!wikiData.vendor_cost.empty()) {
                ImGui::TextColored(ImVec4(0.8f, 0.8f, 0.6f, 1.0f), "Cost:");
                ImGui::SameLine();
                std::string costStr = wikiData.vendor_cost;
                std::string keysStr = wikiData.vendor_cost_keys;
                std::vector<std::string> iconKeys;
                {
                    std::istringstream kss(keysStr);
                    std::string kk;
                    while (std::getline(kss, kk, ',')) {
                        if (!kk.empty()) iconKeys.push_back(kk);
                    }
                }
                std::vector<std::string> costParts;
                {
                    size_t p = 0;
                    while (true) {
                        size_t sep = costStr.find(" + ", p);
                        if (sep == std::string::npos) {
                            costParts.push_back(costStr.substr(p));
                            break;
                        }
                        costParts.push_back(costStr.substr(p, sep - p));
                        p = sep + 3;
                    }
                }
                for (size_t ci = 0; ci < costParts.size(); ci++) {
                    if (ci > 0) {
                        ImGui::SameLine(0, 2);
                        ImGui::TextColored(ImVec4(0.6f, 0.6f, 0.6f, 1.0f), "+");
                        ImGui::SameLine(0, 2);
                    }
                    if (ci < iconKeys.size()) {
                        Texture_t* cIcon = Skinventory::WikiImage::GetCurrencyIcon(iconKeys[ci]);
                        if (cIcon && cIcon->Resource) {
                            float iconH = ImGui::GetTextLineHeight();
                            float iconW = iconH * ((float)cIcon->Width / (float)cIcon->Height);
                            ImGui::Image(cIcon->Resource, ImVec2(iconW, iconH));
                            ImGui::SameLine(0, 3);
                        }
                    }
                    ImGui::TextColored(ImVec4(0.9f, 0.7f, 1.0f, 1.0f), "%s", costParts[ci].c_str());
                }
            }
            if (!wikiData.vendor_waypoint.empty()) {
                static float s_copiedTimer = 0.0f;
                static uint32_t s_copiedSkinId = 0;

                ImGui::TextColored(ImVec4(0.8f, 0.8f, 0.6f, 1.0f), "Waypoint:");
                ImGui::SameLine();
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.4f, 0.7f, 1.0f, 1.0f));
                if (RenderActionButton(wikiData.vendor_waypoint.c_str())) {
                    CopyToClipboard(wikiData.vendor_waypoint);
                    s_copiedTimer = 2.0f;
                    s_copiedSkinId = state.selectedId;
                }
                ImGui::PopStyleColor();

                if (s_copiedTimer > 0.0f && s_copiedSkinId == state.selectedId) {
                    ImGui::SameLine();
                    ImGui::TextColored(ImVec4(0.35f, 0.82f, 0.35f, s_copiedTimer / 2.0f),
                                       "Copied!");
                    s_copiedTimer -= ImGui::GetIO().DeltaTime;
                }
            }
        }
    }

    // Structured methods supplement the existing descriptive fallback.
    {
        namespace A=AlterEgo::Acquisition;
        const auto wikiData=Skinventory::WikiImage::GetWikiData(state.selectedId);
        const bool hasLegacy=!wikiData.acquisition.empty()||!wikiData.collection.empty()||
            !wikiData.set_name.empty()||!wikiData.vendor_name.empty();
        if(!hasLegacy)sectionHeader("Acquisition");
        A::Panel(A::Surface::Skins,{A::ScopeIdentity::Numeric(A::EntityType::Skin,skin.id),A::EntityType::Skin,skin.name},
            runtime.account(),false);
    }

    // Preview
    sectionHeader("Preview");

    using Skinventory::WikiImage;
    // Visible demand, including restored navigation; never scan the catalog.
    static uint32_t previewDemandId=0;
    static auto previewDemandAt=std::chrono::steady_clock::time_point{};
    const auto previewNow=std::chrono::steady_clock::now();
    if(previewDemandId!=state.selectedId||previewNow-previewDemandAt>=std::chrono::seconds(60)){
        previewDemandId=state.selectedId;previewDemandAt=previewNow;
        WikiImage::RequestImage(state.selectedId,skin.name,skin.weight_class);
    }
    ImGui::PushID(static_cast<int>(state.selectedId));
    ImGui::BeginGroup();
    Texture_t* wikiTex = WikiImage::GetImage(state.selectedId);
    if (wikiTex && wikiTex->Resource) {
        float panelWidth = ImGui::GetContentRegionAvail().x;
        float maxHeight = 400.0f;
        float imgW = (float)wikiTex->Width;
        float imgH = (float)wikiTex->Height;

        float scale = panelWidth / imgW;
        if (imgH * scale > maxHeight) {
            scale = maxHeight / imgH;
        }

        float displayW = imgW * scale;
        float displayH = imgH * scale;

        ImGui::Image(wikiTex->Resource, ImVec2(displayW, displayH));
        const auto status=WikiImage::ImageStatus(state.selectedId);
        if(WikiImage::IsLoading(state.selectedId)||status!="Preview cached")ImGui::TextDisabled("%s",status.c_str());
    } else if (Skinventory::WikiImage::IsLoading(state.selectedId)) {
        const auto status=Skinventory::WikiImage::ImageStatus(state.selectedId);
        RenderSpinner(status.c_str(), ImVec4(1.0f, 0.85f, 0.0f, 1.0f));
    } else {
        const auto status=Skinventory::WikiImage::ImageStatus(state.selectedId);
        AlterEgo::RefreshUI::Status(AlterEgo::RefreshUI::State::Waiting,status);
    }
    ImGui::EndGroup();
    if(ImGui::BeginPopupContextItem("##preview_actions")){
        if(AlterEgo::UI::MenuAction("Refresh Preview",AlterEgo::UI::MenuIcon::Regenerate,WikiImage::Ready()&&!WikiImage::IsLoading(state.selectedId)&&WikiImage::ManualRetryRemaining(state.selectedId)==0))
            WikiImage::RequestImage(state.selectedId,skin.name,skin.weight_class,true);
        ImGui::Separator();
        const auto links=WikiImage::GetPreviewLinks(state.selectedId,skin.name);
        if(AlterEgo::UI::MenuAction("Copy Image URL",AlterEgo::UI::MenuIcon::Link,!links.imageUrl.empty()))CopyToClipboard(links.imageUrl);
        if(AlterEgo::UI::MenuAction("Copy Wiki URL",AlterEgo::UI::MenuIcon::Link,!links.wikiUrl.empty()))CopyToClipboard(links.wikiUrl);
        if(AlterEgo::UI::MenuAction("Copy Local File Path",AlterEgo::UI::MenuIcon::Copy,!links.localPath.empty()))CopyToClipboard(links.localPath);
        ImGui::EndPopup();
    }
    if(ImGui::IsItemHovered())AlterEgo::UI::Hint("Right-click for preview refresh and copy actions.");
    ImGui::PopID();

    // Action buttons
    ImGui::Separator();
    const auto remaining=WikiImage::ManualRetryRemaining(state.selectedId);
    const bool loading=WikiImage::IsLoading(state.selectedId);
    if(!wikiTex||!wikiTex->Resource){
        if(AlterEgo::UI::AvailableActionButton("Try again now",AlterEgo::UI::ButtonRole::Standard,
                WikiImage::Ready()&&!loading&&remaining==0,!WikiImage::Ready()?"Wiki preview unavailable.":loading?"Preview request in progress.":"Manual retry cooldown."))
            WikiImage::RequestImage(state.selectedId,skin.name,skin.weight_class,true);
        if(remaining>0){
            ImGui::SameLine();
            ImGui::TextDisabled("Available in %lld:%02lld",static_cast<long long>(remaining/60),static_cast<long long>(remaining%60));
        }
    }
    if (RenderActionButton("Open Wiki Page")) {
        const auto wikiUrl=WikiImage::GetPreviewLinks(state.selectedId,skin.name).wikiUrl;
        if(!wikiUrl.empty())ShellExecuteA(NULL, "open", wikiUrl.c_str(), NULL, NULL, SW_SHOWNORMAL);
    }

    ImGui::EndChild();
}

static void RenderSkinShoppingList(SkinventoryViewState& state,const SkinventoryViewRuntime& runtime,uint64_t visit) {
    static uint64_t lastVisit=0;
    const auto references=AlterEgo::Acquisition::ShoppingOffers(visit);
    if(lastVisit!=visit){lastVisit=visit;state.shopListDirty=true;state.shopNeedsPrices=true;}
    if (!Skinventory::OwnedSkins::HasDataForAccount(runtime.account())) {
        state.shopPriceActivity={};state.shopPriceSampleAt=0;state.shopResourceCoverage={};
        ImGui::TextWrapped("No ownership data. Link an API key and refresh.");
        return;
    }

    if (!Skinventory::Commerce::IsItemMapReady()) {
        state.shopPriceActivity={};state.shopPriceSampleAt=0;state.shopResourceCoverage={};
        const auto map=Skinventory::Commerce::GetItemMapStatus();
        ImGui::TextColored(AlterEgo::UI::WarningText,"%s",map.detail.c_str());
        if(map.state==Skinventory::ItemMapState::Building)ImGui::TextWrapped("Building the skin-to-item map from the GW2 API. Verified mappings are cached for future sessions.");
        return;
    }

    auto& s_needsFetch=state.shopNeedsPrices;
    auto& s_forcePriceFetch=state.shopForcePrices;
    auto& query=state.shopQuery;
    auto& filters=state.shopFilters;
    auto& source=state.shopSource;
    auto& maxGold=state.shopMaxGold;
    auto& purchases=state.shopPurchases;
    namespace A=AlterEgo::Acquisition;
    static std::map<std::string,std::string> resourceOptions;
    const auto& data=GetSkinBrowserData();
    auto& filterDirty=state.shopFilterDirty;
    const auto changed = [&] { filterDirty = true; };
    bool refreshClicked = false;
    if (AlterEgo::UI::SearchToolbar("shopping", "Search skins or TP items...", query,
        [&] {
            auto chips=SkinFilterChips(filters,changed);
            if(source) chips.push_back({"source",source==1?"Trading Post":source==2?"Vendor":"Stock",[&]{source=0;changed();}});
            for(const auto& key:purchases.resources){
                const auto found=resourceOptions.find(key);
                chips.push_back({"resource:"+key,found==resourceOptions.end()?key:found->second,[&,key]{purchases.resources.erase(key);changed();}});
            }
            if(purchases.affordability)chips.push_back({"affordability",std::string("Resources: ")+(purchases.affordability==1?"Sufficient":purchases.affordability==2?"Insufficient":"Unknown"),[&]{purchases.affordability=0;changed();}});
            if(purchases.requirements)chips.push_back({"requirements",std::string("Requirements: ")+(purchases.requirements==1?"Met":purchases.requirements==2?"Unmet":"Unknown"),[&]{purchases.requirements=0;changed();}});
            if(maxGold) chips.push_back({"price","Max "+std::to_string(maxGold)+"g",[&] {maxGold=0;changed();}});
            return chips;
        },
        [&] {
            const char* srcs[]={"All","Trading Post","Vendor","Stock"};
            const char* affordable[]={"All","Sufficient","Insufficient","Unknown"};
            const char* requirements[]={"All","Met","Unmet","Unknown"};
            DrawSkinFilters(filters,data,changed);
            if(AlterEgo::UI::FilterChoice("Source",source,srcs,4)) changed();
            std::vector<std::pair<std::string,std::string>> options(resourceOptions.begin(),resourceOptions.end());
            for(const auto& key:purchases.resources)if(!resourceOptions.count(key))options.emplace_back(key,key+" (unavailable)");
            std::sort(options.begin(),options.end(),[](const auto& a,const auto& b){return a.second<b.second;});
            if(AlterEgo::UI::MultiFilterChoice("Currency / material",purchases.resources,options))changed();
            if(AlterEgo::UI::FilterChoice("Resources",purchases.affordability,affordable,4))changed();
            if(AlterEgo::UI::FilterChoice("Requirements",purchases.requirements,requirements,4))changed();
            if(AlterEgo::UI::FilterInt("Max gold (0 = any)",maxGold)) {maxGold=std::max(0,maxGold);changed();}
        },
        [&] {source=maxGold=0;filters={};purchases={};changed();},
        "Refresh Prices", &refreshClicked)) changed();
    if(refreshClicked && !Skinventory::Commerce::IsFetching()) {
        state.shopListDirty=true; s_needsFetch=true; s_forcePriceFetch=true;
        A::ManualRefresh(A::Surface::Shopping);
    }

    static bool s_wasFetching = false;
    bool isFetching = Skinventory::Commerce::IsFetching();
    if (s_wasFetching && !isFetching) {
        state.shopListDirty = true;
    }
    s_wasFetching = isFetching;

    // Build the unfiltered acquisition list only on data changes. Local
    // filters never request prices or restart the ownership/refresh lifecycle.
    static uint64_t lastOwned=0,lastPrice=0,lastCatalog=0,lastMapping=uint64_t(-1);
    static bool priorAutomaticPrices=false;
    const bool automaticPrices=AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::TradingPrices);
    if(automaticPrices&&!priorAutomaticPrices){s_needsFetch=true;state.shopListDirty=true;}
    priorAutomaticPrices=automaticPrices;
    struct ShopCandidate { size_t skinIndex=0; std::vector<A::PurchaseOffer> offers; std::vector<std::string> searchNames; uint32_t ownedItem=0; };
    static uint64_t lastReference=uint64_t(-1);
    const auto referenceGeneration=references?references->generation:0;
    if(lastReference!=referenceGeneration){lastReference=referenceGeneration;state.shopListDirty=true;}
    static std::vector<ShopCandidate> candidates;
    static bool needsInitial=true;
    const auto owned=Skinventory::OwnedSkins::GetGeneration();
    const auto priceGen=Skinventory::Commerce::GetPriceGeneration();
    static uint64_t lastInventory=0;
    static int64_t nextExpiry=0,lastClock=0;
    static uint64_t lastCredentialEpoch=0,lastPublic=0;
    static std::string lastShopAccount;
    const auto inventoryGen=AlterEgo::NativeAccounts::InventoryGeneration();
    const auto shopAccount=runtime.account();
    const auto clockNow=static_cast<int64_t>(std::time(nullptr));
    const auto resourceView=AlterEgo::NativeAccounts::InventorySource::Read();
    const auto publicGeneration=AlterEgo::Cache::InventoryPublicGeneration();
    if(lastInventory!=inventoryGen||lastShopAccount!=shopAccount||lastCredentialEpoch!=resourceView->credentialEpoch||
       lastPublic!=publicGeneration||(nextExpiry&&clockNow>=nextExpiry)||clockNow<lastClock){
        lastInventory=inventoryGen;lastShopAccount=shopAccount;lastCredentialEpoch=resourceView->credentialEpoch;
        lastPublic=publicGeneration;state.shopListDirty=true;
    }
    lastClock=clockNow;
    const auto mapping=Skinventory::Commerce::GetMappingGeneration();
    if(lastMapping!=mapping||lastOwned!=owned||lastCatalog!=data.catalog){lastMapping=mapping;s_needsFetch=true;state.shopListDirty=true;}
    if(lastOwned!=owned || lastPrice!=priceGen || lastCatalog!=data.catalog || needsInitial) {
        lastOwned=owned; lastPrice=priceGen; lastCatalog=data.catalog; needsInitial=false;
        state.shopListDirty=true;
    }
    if(state.shopListDirty.exchange(false)) {
        candidates.clear();resourceOptions.clear();state.shopMissingPrices=state.shopStalePrices=0;
        std::vector<uint32_t> priceIds;
        const auto& acquisitions=A::SkinStockCandidates();
        A::PurchaseEvaluation evaluation(shopAccount);
        const auto now=clockNow;
        nextExpiry=0;
        const auto expiry=[&](int64_t stamp,int64_t interval){
            if(stamp<=0||interval<=0)return;
            const auto at=stamp>now?stamp:AlterEgo::RefreshEngine::AddSeconds(stamp,interval);
            if(at>now&&(!nextExpiry||at<nextExpiry))nextExpiry=at;
        };
        // Consider actual scope and row expiry, not an arbitrary polling bucket.
        const auto account=AlterEgo::NativeAccounts::EffectiveBrowsingAccount(shopAccount);
        if(!shopAccount.empty()){
            for(const auto& [key,scope]:resourceView->scopes)if(std::get<0>(key)==account)
                expiry(scope.success,AlterEgo::NativeInventory::FreshSeconds(scope.scope));
            for(const auto& row:resourceView->inventory.rows)if(row.slot.account==account)
                expiry(row.captured,AlterEgo::NativeInventory::FreshSeconds(row.slot.scope));
        }
        const auto addGold=[&](ShopCandidate& entry,A::PurchaseSource source,int copper,uint32_t item,bool fresh){
            if(copper<=0)return;
            A::MethodEvidence m;
            m.key=source==A::PurchaseSource::TradingPost?"market":"cultural";
            m.label=source==A::PurchaseSource::TradingPost?"Trading Post":"Cultural armor vendor";
            m.method=source==A::PurchaseSource::TradingPost?A::Method::Market:A::Method::Vendor;
            m.outputQuantity=1;m.componentsComplete=true;m.conditional=true;
            m.availability=A::Availability::Current; // existing cultural/TP comparison, not Wiki evidence
            m.components.push_back({"coin","Coin",A::Target{A::ScopeIdentity::Numeric(A::EntityType::Currency,1),A::EntityType::Currency,"Coin"},copper});
            entry.offers.push_back(evaluation.Evaluate(m,item,source,fresh));
        };
        for(size_t skinIndex=0;skinIndex<data.rows.size();++skinIndex) {
            const auto& row=data.rows[skinIndex];
            const auto id=row.id;
            if(data.owned.count(id)||!Skinventory::EligibleSkin(row))continue;
            const auto* skin=&row;
            priceIds.push_back(id);
            const auto p=Skinventory::Commerce::GetPrice(id);
            const auto coverage=Skinventory::ClassifySkinQuote(p,now,Skinventory::Commerce::PriceTTL);
            if(p)expiry(p->fetched_at_unix,Skinventory::Commerce::PriceTTL);
            if(coverage==Skinventory::SkinQuoteCoverage::Missing)++state.shopMissingPrices;
            else if(coverage==Skinventory::SkinQuoteCoverage::Stale)++state.shopStalePrices;
            const int tp=p && p->tradeable && p->sell_quantity>0 ? p->sell_price : 0;
            const int vendor=Skinventory::Commerce::GetVendorPrice(id);
            ShopCandidate entry{skinIndex,{},{},0};
            const auto stock=evaluation.Stock(id,acquisitions);
            entry.ownedItem=stock.item;
            if(stock.item)entry.offers.push_back(A::StockOffer(stock));
            addGold(entry,A::PurchaseSource::TradingPost,tp,p?p->item_id:0,coverage==Skinventory::SkinQuoteCoverage::Current);
            addGold(entry,A::PurchaseSource::Vendor,vendor,0,true);
            if(references){
                const auto found=references->bySkin.find(id);
                if(found!=references->bySkin.end())for(const auto& route:found->second){
                    const auto& method=route.method;
                    expiry(method.oldestObserved,AlterEgo::WikiAcquisition::For(AlterEgo::RefreshEngine::ReferenceDataset::Vendors).interval);
                    auto offer=evaluation.Evaluate(method,route.item,A::PurchaseSource::Vendor,
                        AlterEgo::RefreshEngine::TimedFresh(method.oldestObserved,now,
                            AlterEgo::WikiAcquisition::For(AlterEgo::RefreshEngine::ReferenceDataset::Vendors).interval));
                    entry.offers.push_back(std::move(offer));
                }
            }
            if(!entry.offers.empty()){
                for(const auto& offer:entry.offers){
                    if(offer.goldProgress)resourceOptions.emplace("currency:1","Coin");
                    for(const auto& cost:offer.costs){
                    const auto& c=cost.component;
                    auto label=c.label;
                    if(!c.target||!c.target->identity.id)label+=" (unresolved)";
                    else if(c.target->identity.type==A::EntityType::Item)label+=" (item)";
                    resourceOptions.emplace(A::ResourceKey(c),label);
                    }
                }
                for(const auto& offer:entry.offers)entry.searchNames.push_back(skin->name+" "+(offer.item?Skinventory::Commerce::GetItemName(offer.item):std::string{}));
                candidates.push_back(std::move(entry));
            }
        }
        state.shopResourceCoverage=evaluation.Coverage();
        state.shopPriceItemIds=Skinventory::Commerce::MappedPriceIds(priceIds);
        state.shopPriceSampleAt=0; // exact unfiltered scope changed
        if(!isFetching&&s_needsFetch&&(automaticPrices||s_forcePriceFetch)) {
            s_needsFetch=false;
            Skinventory::Commerce::FetchPricesForSkins(priceIds,s_forcePriceFetch);s_forcePriceFetch=false;
        }
        filterDirty=true;
    }
    if(state.shopPriceSampleAt!=clockNow){
        state.shopPriceActivity=Skinventory::Commerce::InspectPriceActivity(state.shopPriceItemIds,clockNow);
        state.shopPriceSampleAt=clockNow;
    }
    // Shared worker progress is not scoped coverage; show only when this
    // Shopping scope has pending IDs and label the shared worker explicitly.
    if (state.shopPriceActivity.queued&&Skinventory::Commerce::IsFetching()) {
        const auto [curN,totN]=Skinventory::Commerce::PriceProgressCounts();
        float frac = (totN > 0) ? std::min(1.0f, (float)curN / (float)totN) : 0.0f;
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(0.95f, 0.76f, 0.30f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.10f, 0.10f, 0.13f, 1.0f));
        ImGui::ProgressBar(frac, ImVec2(-1, 3.0f), "");
        ImGui::PopStyleColor(2);
        const auto progressLabel=totN>0?"Shared price requests: "+std::to_string(curN)+"/"+std::to_string(totN):std::string("Fetching prices");
        ImGui::TextColored(AlterEgo::UI::WarningText,"%s",progressLabel.c_str());
    }

    ImGui::Separator();

    if(!state.shopPriceActivity.queued&&state.shopPriceActivity.failed)
        ImGui::TextColored(AlterEgo::UI::WarningText,"Some prices could not be retrieved");
    static int sortCol=4;
    static bool ascending=true;
    auto sortRows=[&]() {
        std::sort(state.shopList.begin(),state.shopList.end(),[&](const auto& a,const auto& b) {
            int cmp=0;
            if(sortCol==4){
                // Only comparable gold-only prices have a numeric sort rank.
                if(a.goldOnly!=b.goldOnly)return a.goldOnly;
                if(a.goldOnly)cmp=a.price<b.price?-1:a.price>b.price?1:0;
            }
            else if(sortCol==2) cmp=a.source-b.source;
            else {
                cmp=sortCol==0?a.name.compare(b.name):a.subtype.compare(b.subtype);
            }
            return cmp==0?a.skinId<b.skinId:(ascending?cmp<0:cmp>0);
        });
    };
    static int tpCount=0,vendorCount=0,stockCount=0;
    static int64_t tpTotal=0,vendorTotal=0;
    if(filterDirty) {
        filterDirty=false;
        state.shopList.clear();tpCount=vendorCount=stockCount=0;tpTotal=vendorTotal=0;
        const auto tokens=Skinventory::Search::Words(query);
        for(size_t index=0;index<candidates.size();++index) {
            const auto& entry=candidates[index];
            const auto& skin=data.rows[entry.skinIndex];
            if(!filters.Matches(skin))continue;
            auto match=A::GroupOffers(entry.offers,source,maxGold,purchases,[&](size_t i){
                return tokens.empty()||Skinventory::Search::Matches(entry.searchNames[i],tokens);
            });
            if(match.indices.empty())continue;
            const auto& offer=entry.offers[match.representative];
            const int sourceCode=offer.source==A::PurchaseSource::Stock?2:offer.source==A::PurchaseSource::Vendor?1:0;
            state.shopList.push_back({skin.id,offer.gold.value_or(0),sourceCode,skin.name,
                Skinventory::SkinCategorySubtype(skin.type,skin.subtype),entry.ownedItem,index,match.representative,
                std::move(match.indices),match.counted,match.counted});
            if(sourceCode==0){++tpCount;if(match.counted)tpTotal+=offer.gold.value_or(0);}
            else if(sourceCode==1){++vendorCount;if(match.counted)vendorTotal+=offer.gold.value_or(0);}
            else ++stockCount;
        }
        sortRows();
    }

    ImGui::Text("Matching locked skins: %d TP, %d Vendor, %d in stock",tpCount,vendorCount,stockCount);
    if(stockCount)ImGui::TextDisabled("Stock = cached loose acquisition item; confirm eligibility in game.");
    ImGui::Separator();

    float reserveHeight = ImGui::GetFrameHeightWithSpacing() * 2.0f;
    ImVec2 tableSize(0.0f, -reserveHeight);
    if (ImGui::BeginTable("ShoppingList", 4,
        ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg |
        ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_Sortable,
        tableSize)) {

        ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 0.0f, 0);
        ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthFixed, 80, 1);
        ImGui::TableSetupColumn("Source", ImGuiTableColumnFlags_WidthFixed, 55, 2);
        ImGui::TableSetupColumn("Price", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_DefaultSort, 120, 4);
        ImGui::TableHeadersRow();

        if (ImGuiTableSortSpecs* sortSpecs = ImGui::TableGetSortSpecs()) {
            if (sortSpecs->SpecsDirty && sortSpecs->SpecsCount > 0) {
                const ImGuiTableColumnSortSpecs& spec = sortSpecs->Specs[0];
                ascending = (spec.SortDirection == ImGuiSortDirection_Ascending);
                sortCol = spec.ColumnUserID;
                sortRows();
                sortSpecs->SpecsDirty = false;
            }
        }

        ImGuiListClipper clipper;
        clipper.Begin((int)state.shopList.size());
        while (clipper.Step()) {
            for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; row++) {
                const auto& entry = state.shopList[row];
                auto skinOpt = Skinventory::SkinCache::GetSkin(entry.skinId);
                if (!skinOpt) continue;
                const auto& skin = *skinOpt;

                ImGui::TableNextRow();
                ImGui::TableNextColumn();

                // Rarity-coloured left accent bar in the Name cell
                {
                    ImVec4 rc = GetSkinRarityColor(skin.rarity);
                    ImDrawList* dl = ImGui::GetWindowDrawList();
                    ImVec2 p = ImGui::GetCursorScreenPos();
                    float h = ImGui::GetTextLineHeightWithSpacing();
                    dl->AddRectFilled(ImVec2(p.x, p.y + 2),
                                      ImVec2(p.x + 2, p.y + h - 2),
                                      ImGui::ColorConvertFloat4ToU32(rc));
                    ImGui::Dummy(ImVec2(4.0f, 0.0f));
                    ImGui::SameLine(0, 0);
                }

                const auto& offers=candidates[entry.candidateIndex].offers;
                const auto& offer=offers[entry.representative];
                ImGui::PushID(static_cast<int>(entry.skinId));
                std::string selectLabel = skin.name + "##shop" + std::to_string(entry.skinId);
                ImGui::PushStyleColor(ImGuiCol_Text, GetSkinRarityColor(skin.rarity));
                if (ImGui::Selectable(selectLabel.c_str(), state.selectedId == entry.skinId,
                    ImGuiSelectableFlags_SpanAllColumns)) {
                    runtime.openSkin(entry.skinId);
                }
                ImGui::PopStyleColor();
                ImGui::PushID((int)entry.skinId);
                RenderSkinContextMenu(runtime,skin,entry.ownedItem,offer.item);
                ImGui::PopID();

                ImGui::TableNextColumn();
                ImGui::Text("%s", skin.type=="Back" ? "Back" : Skinventory::SkinCategorySubtype(skin.type,skin.subtype).c_str());
                if (ImGui::IsItemHovered() && skin.type=="Armor") ImGui::SetTooltip("%s",skin.weight_class.c_str());

                ImGui::TableNextColumn();
                const auto hoverOffers=[&]{
                    ImGui::BeginTooltip();
                    const auto limit=std::min<size_t>(entry.matching.size(),12);
                    for(size_t i=0;i<limit;++i){
                        if(i)ImGui::Separator();
                        A::RenderPurchaseDetails(offers[entry.matching[i]]);
                    }
                    if(entry.matching.size()>limit)ImGui::TextDisabled("Additional offers: %zu; inspect skin for details",entry.matching.size()-limit);
                    ImGui::EndTooltip();
                };
                const std::string sourceText=std::string(entry.source==2?"Stock":entry.source==1?"Vendor":"TP")+
                    (entry.matching.size()>1?" +"+std::to_string(entry.matching.size()-1):"");
                ImGui::TextUnformatted(sourceText.c_str());
                if(ImGui::IsItemHovered())hoverOffers();
                ImGui::TableNextColumn();
                if(offer.goldOnly){RenderCoins(entry.price);if(ImGui::IsItemHovered())hoverOffers();}
                else {
                    // Fixed-height compact row; the full mixed cost and
                    // all alternative routes remain visible on hover.
                    std::string summary;
                    if(offer.gold&&*offer.gold>0){RenderCoins(*offer.gold);ImGui::SameLine();summary="+ ";}
                    for(const auto& c:offer.costs){
                        const auto& component=c.component;
                        if(offer.gold&&component.target&&component.target->identity.type==A::EntityType::Currency&&component.target->identity.id==1)continue;
                        if(!summary.empty()&&summary!="+ ")summary+=" + ";
                        const auto amount=c.required?c.required:component.quantity;
                        summary+=(amount?std::to_string(*amount):"?")+" "+component.label;
                        if(!c.required)summary+=" (?)";
                    }
                    ImGui::TextUnformatted(summary.empty()?"Cost unknown":summary.c_str());
                    if(ImGui::IsItemHovered())hoverOffers();
                }
                ImGui::PopID();
            }
        }

        ImGui::EndTable();
    }

    if (state.shopList.empty() && !Skinventory::Commerce::IsFetching()) ImGui::TextDisabled("No matching purchasable skins in cached results.");
    if (!state.shopList.empty()) {
        ImGui::Separator();
        ImGui::Text("TP total:");
        ImGui::SameLine();
        RenderCoins(tpTotal);
        if(ImGui::IsItemHovered())AlterEgo::UI::Hint("Totals count current comparable coin-only offers, with stock first and Trading Post winning ties. Stale, restricted-unverified, mixed and partial offers are alternatives; resources are not reserved across skins.");
        if (vendorTotal > 0) {
            ImGui::SameLine();
            ImGui::Text("  Vendor total:");
            ImGui::SameLine();
            RenderCoins(vendorTotal);
        }
    }
}

void RenderSkinventoryView(SkinventoryViewState& state,const SkinventoryViewRuntime& runtime,uint64_t visit) {
    static AlterEgo::Navigation::VisiblePageVisit childVisit;
    static uint64_t parentVisit=0;
    if(parentVisit!=visit){parentVisit=visit;childVisit.EndFrame(false);}
    struct ChildFrame {AlterEgo::Navigation::VisiblePageVisit& visit;~ChildFrame(){visit.EndFrame();}} frame{childVisit};
    auto cacheStatus = Skinventory::SkinCache::GetStatus();

    if (cacheStatus == Skinventory::CacheStatus::Loading ||
        cacheStatus == Skinventory::CacheStatus::Empty) {
        std::string msg = Skinventory::SkinCache::GetStatusMessage();
        ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.0f, 1.0f), "%s", msg.c_str());
        return;
    }

    if (cacheStatus == Skinventory::CacheStatus::Error) {
        std::string msg = Skinventory::SkinCache::GetStatusMessage();
        ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "Error: %s", msg.c_str());
        return;
    }

    ImGui::Separator();

    using namespace AlterEgo::UI;
    static TabDropdownState browserMenu;
    if (ImGui::BeginTabBar("##skin_tabs")) {
        ImGuiTabItemFlags browserFlags = 0;
        if (state.switchToBrowser) {
            browserFlags = ImGuiTabItemFlags_SetSelected;
            state.switchToBrowser = false;
        }
        auto* bar=GImGui->CurrentTabBar;
        const auto beforeBrowser=bar->SelectedTabId;
        const bool browserVisible=ImGui::BeginTabItem("Browser    ##ae_skin_browser_dropdown",nullptr,browserFlags);
        const auto browserId=bar->LastTabItemIdx>=0?bar->Tabs[bar->LastTabItemIdx].ID:0;
        HandleTabDropdown(browserMenu,bar,beforeBrowser,browserId,ImGui::GetItemRectMin(),ImGui::GetItemRectMax());
        if (browserVisible) {
            if(state.activeTab!=0)runtime.markNavigation();
            state.activeTab = 0;childVisit.Observe(0);
            ImGui::Spacing();
            const AlterEgo::UI::SplitPanel split(state.listWidth,420.f,200.f,240.f);
            RenderSkinList(state,runtime,split.left,childVisit.Generation());
            if(split.Divider("##skin_split",state.listWidth))runtime.saveSettings();
            RenderSkinDetailPanel(state,runtime);
            ImGui::EndTabItem();
        }
        const auto shoppingFlags=state.switchToShopping?ImGuiTabItemFlags_SetSelected:0;
        state.switchToShopping=false;
        if (ImGui::BeginTabItem("Shopping List",nullptr,shoppingFlags)) {
            if(state.activeTab!=1)runtime.markNavigation();
            state.activeTab = 1;childVisit.Observe(1);
            ImGui::Spacing();
            AlterEgo::NativeAccounts::InventorySource::PollVisibleDemand(runtime.account(),"Items",true,false);
            RenderSkinShoppingList(state,runtime,childVisit.Generation());
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
        // Keep the display preference on its owning child tab. The shared
        // chevron handler does not navigate when opened from Shopping List.
        if(browserMenu.requestOpen)ImGui::OpenPopup("Browser menu##ae_skins");
        ImGui::SetNextWindowPos(browserMenu.anchor,ImGuiCond_Appearing);
        if(ImGui::BeginPopup("Browser menu##ae_skins")){
            const bool hovered=TabDropdownMenuHovered();
            namespace Browser=Skinventory::Browser;
            bool chosen=false;
            const auto choose=[&](const char* label,int mode){
                if(ImGui::MenuItem(label,nullptr,state.viewMode==mode)){
                    chosen=true;
                    if(state.viewMode!=mode){
                        state.viewMode=mode;
                        state.scrollToSkin=state.selectedId!=0;
                        runtime.saveSession();
                    }
                }
            };
            choose("View as Groups",Browser::Groups);
            choose("View as List",Browser::List);
            ImGui::Separator();
            choose("View as Grid",Browser::Grid);
            FinishTabDropdown(browserMenu,chosen,hovered);
            ImGui::EndPopup();
        }
        SyncTabDropdownOpen(browserMenu,"Browser menu##ae_skins");
    }
}


