#include <windows.h>
#include <shellapi.h>
#include "imgui.h"
#include "imgui_internal.h"
#include "AddonShared.h"
#include "UIControls.h"
#include "UIContentMeasurementImGui.h"
#include <array>
#include "SkinventoryView.h"
#include "SkinBrowserPresentation.h"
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
#include "PublicCatalog.h"
#include "InventorySource.h"
#include <algorithm>
#include <chrono>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <sstream>

using namespace AlterEgo::SkinBrowserPresentation;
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
        ImGui::TextColored(AlterEgo::UI::TooltipTitle, "%s", label);
        ImGui::Separator();
    };

    std::string subtitle=skin.rarity;
    if(!skin.type.empty())subtitle+="  /  "+AlterEgo::CatalogEquipment::CategoryDisplayLabel(skin.type);
    if(!skin.subtype.empty())subtitle+=" "+AlterEgo::CatalogEquipment::SubtypeDisplayLabel(skin.type,skin.subtype);
    if(!skin.weight_class.empty())subtitle+="  /  "+skin.weight_class;
    namespace UI=AlterEgo::UI;
    namespace R=AlterEgo::RefreshStatus;
    const auto ownership=Skinventory::OwnedSkins::InspectRefresh(static_cast<int64_t>(std::time(nullptr)),true);
    const bool observed=Skinventory::OwnedSkins::HasData()&&Skinventory::OwnedSkins::IsOwned(state.selectedId);
    const bool qualified=Skinventory::OwnedSkins::HasData()&&ownership.access==R::Access::Allowed&&ownership.fresh&&!ownership.failed;
    const char* unlock=qualified?(observed?"Unlocked":"Locked"):(observed?"Previously unlocked / unverified":"Unlock status unverified");
    UI::CatalogBanner(skin.name,subtitle,skin.rarity,unlock,
        AlterEgo::ArtworkRequest::SkinKey(skin.id),skin.icon_url,
        qualified?(observed?UI::SuccessText:UI::TooltipBody):UI::WarningText);
    namespace A=AlterEgo::Acquisition;
    const auto stock=A::SkinStock(skin.id,runtime.account(),A::SkinStockCandidates());
    ImGui::PushID((int)skin.id);RenderSkinContextMenu(runtime,skin,stock.item);ImGui::PopID();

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
                    AlterEgo::UI::FindInInventoryMenuAction(stock.item,runtime.openInventory);
                });
                ImGui::Text("Additional purchase cost:");ImGui::SameLine();RenderCoins(0);
            }

            if (price && Skinventory::HasExactPriceObservation(*price,price->item_id) && price->tradeable) {
                auto itemName = Skinventory::Commerce::GetItemName(price->item_id);
                if(itemName.empty())itemName="Item #"+std::to_string(price->item_id);
                if(itemName != skin.name) {
                    ImGui::TextDisabled("TP item:"); ImGui::SameLine();
                    ImGui::TextWrapped("%s", itemName.c_str());
                }
                RenderItemMarketQuote(*price,price->item_id,false,true);
            }
            ImGui::TextDisabled("%s",inspection.detail.c_str());
        }
    }

    sectionHeader("Acquisition");
    A::Panel(A::Surface::Skins,{A::ScopeIdentity::Numeric(A::EntityType::Skin,skin.id),A::EntityType::Skin,skin.name},
        runtime.account(),false,skin.weight_class);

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


void RenderSkinventoryStatusRow(SkinventoryViewState& state,std::string (*accountProvider)()) {
    namespace R=AlterEgo::RefreshStatus;
    namespace P=AlterEgo::AutoRefreshPolicy;
    namespace U=AlterEgo::RefreshUI;
    using Skinventory::OwnedSkins;using Skinventory::Commerce;using Skinventory::ItemMapState;
    using Skinventory::CacheStatus;using Skinventory::SkinQuoteCoverage;
    static R::Receipt receipt;
    static auto successUntil=std::chrono::steady_clock::time_point{};
    static std::string statusAccount;
    const auto account=accountProvider();
    if(statusAccount!=account){statusAccount=account;receipt.reset();successUntil={};}
    OwnedSkins::SetAccountName(account);
    const auto now=static_cast<int64_t>(std::time(nullptr));
    const auto ownershipAutomatic=P::Enabled(P::Dataset::SkinOwnership);
    auto ownership=OwnedSkins::InspectRefresh(now,ownershipAutomatic);
    const auto request=[&](bool manual){
        receipt=R::NewReceipt();OwnedSkins::RequestOwnedSkinsViaApi(manual,receipt);
    };
    if(receipt&&receipt->load()!=R::Completion::Pending){
        if(receipt->load()==R::Completion::Updated)successUntil=std::chrono::steady_clock::now()+std::chrono::seconds(4);
        receipt.reset();
    }
    bool canRefresh=ownership.access==R::Access::Allowed&&ownership.phase==R::Phase::Idle;
    // Preserve the existing visible ownership demand; status inspection itself is read-only.
    if(ownershipAutomatic&&canRefresh&&!receipt&&ownership.eligibility.due){
        request(false);ownership=OwnedSkins::InspectRefresh(now,ownershipAutomatic);
        canRefresh=ownership.access==R::Access::Allowed&&ownership.phase==R::Phase::Idle;
    }
    const auto catalog=AlterEgo::PublicCatalog::InspectSkinCatalog(now);
    const auto catalogState=Skinventory::SkinCache::GetStatus();
    const bool catalogMissing=catalogState==CacheStatus::Empty||catalogState==CacheStatus::Error;
    const auto map=Commerce::GetItemMapStatus(false);
    const bool mapBusy=map.state==ItemMapState::Building;
    const bool mapMissing=map.state==ItemMapState::Missing||map.state==ItemMapState::Waiting;
    const bool shop=state.activeTab==1;
    const bool selected=!shop&&state.selectedId&&!OwnedSkins::IsOwned(state.selectedId);
    const auto price=selected?Commerce::InspectSkinPrice(state.selectedId,false):Skinventory::SkinPriceStatus{};
    const bool priceBusy=shop?state.shopPriceActivity.queued>0:price.pending;
    const bool priceMissing=shop?state.shopMissingPrices>0:price.coverage==SkinQuoteCoverage::Missing;
    const bool priceStale=shop?state.shopStalePrices>0:price.coverage==SkinQuoteCoverage::Stale;
    const auto surface=shop?AlterEgo::Acquisition::Surface::Shopping:AlterEgo::Acquisition::Surface::Skins;
    const auto acquisition=AlterEgo::Acquisition::Inspect(surface);
    R::Aggregate required;required.Add(catalog,now);required.Add(ownership,now);
    auto primary=required.Status();
    if(primary==R::Kind::Ready&&std::chrono::steady_clock::now()<successUntil)primary=R::Kind::Complete;
    const auto kind=R::IndependentActivity(primary,mapBusy||acquisition.busy,priceBusy||acquisition.queued);
    const auto label=R::ActivityLabel(kind,now,required.retryAt);
    const auto freshnessProvider=[&]{
        R::DisplayRows rows{R::ScopeRow("Skin catalog",catalog,now),R::ScopeRow("Ownership",ownership,now)};
        if(!catalog.success&&(catalogState==CacheStatus::Ready||catalogState==CacheStatus::Updating))
            rows.push_back({"Catalog coverage","Partial or unverified",R::Tone::Warning});
        rows.push_back({"Item-to-skin mapping",map.available?"Available":"Not available",map.available?R::Tone::Normal:R::Tone::Warning});
        if(shop)rows.push_back({"Shopping prices",!map.available?"Mapping unavailable":ownership.success<=0||ownership.success>now?"Ownership not retrieved":!state.shopPriceActivity.count?"Not applicable":priceMissing||priceStale?
            std::to_string(state.shopMissingPrices)+" missing, "+std::to_string(state.shopStalePrices)+" due":"Available",
            !map.available||ownership.success<=0||ownership.success>now||priceMissing||priceStale?R::Tone::Warning:R::Tone::Normal});
        else if(selected)rows.push_back({"Selected skin price",!map.available?"Mapping unavailable":priceMissing?"Not retrieved":priceStale?"Refresh due":
            price.coverage==SkinQuoteCoverage::NoMapping?"Not applicable":price.price?R::Age(price.price->fetched_at_unix,now):"Available",
            priceMissing||priceStale?R::Tone::Warning:R::Tone::Normal});
        if(shop){const auto& resources=state.shopResourceCoverage;
            rows.push_back({"Mapped resource balances",resources.complete||resources.partial||resources.unknown?
                std::to_string(resources.complete)+" complete, "+std::to_string(resources.partial)+" partial, "+std::to_string(resources.unknown)+" unknown":"No mapped balances evaluated",
                resources.partial||resources.unknown?R::Tone::Warning:R::Tone::Normal});}
        const auto detail=AlterEgo::Acquisition::Inspect(surface,true);
        rows.insert(rows.end(),detail.freshness.begin(),detail.freshness.end());
        return rows;
    };
    const auto activityProvider=[&]{
        auto rows=R::ActivityRows(required,now,kind==R::Kind::Ready);
        rows.push_back(R::ScopeActivityRow("Skin catalog",catalog,now));
        rows.push_back(R::ScopeActivityRow("Ownership",ownership,now));
        if(shop||selected){
            const bool automatic=P::Enabled(P::Dataset::TradingPrices);
            rows.push_back({"Automatic prices",automatic?"Enabled":"Off"});
            if(shop)rows.push_back(R::AggregateActivityRow("Shopping Trading Post",state.shopPriceActivity,now));
            else if(price.mapped){
                auto pricing=R::IdScope(price.price?price.price->fetched_at_unix:0,now,Commerce::PriceTTL,
                    automatic,price.pending,price.failed,std::max<int64_t>(0,price.retry_at-now),"Trading Post price retrieval failed");
                rows.push_back(R::ScopeActivityRow("Selected Trading Post price",pricing,now));
            }else rows.push_back({"Selected Trading Post price",map.available?"Not applicable":"Mapping unavailable"});
        }
        rows.push_back(R::AvailabilityActivityRow("Item mapping",map.available,mapBusy,map.failed,
            P::Enabled(P::Dataset::PublicCatalog),map.retry_at,now,map.failed?Commerce::GetItemMapStatus().detail:std::string{}));
        const auto detail=AlterEgo::Acquisition::Inspect(surface,true);
        rows.insert(rows.end(),detail.activity.begin(),detail.activity.end());
        return rows;
    };
    const bool priceAction=map.state==ItemMapState::Ready&&!(shop?Commerce::IsFetching():priceBusy)&&(shop||(selected&&price.mapped));
    const bool disabled=!(catalogMissing||mapMissing||canRefresh||priceAction||acquisition.canRefresh);
    if(U::Row("skinventory",required,"Skin catalog and ownership",U::StatusState(kind),{},disabled,nullptr,label.c_str(),false,now,
        nullptr,nullptr,nullptr,false,nullptr,{},U::LazyRows::From(freshnessProvider),U::LazyRows::From(activityProvider))){
        AlterEgo::Acquisition::ManualRefresh(surface);
        if(catalogMissing)Skinventory::SkinCache::UpdateCacheAsync(true);
        if(mapMissing)Commerce::BuildItemMapAsync(true);
        if(canRefresh)request(true);
        if(priceAction){
            if(shop){state.shopNeedsPrices=true;state.shopForcePrices=true;state.shopListDirty=true;}
            else Commerce::FetchPriceForSkin(state.selectedId,true);
        }
    }
}

