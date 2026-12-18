#include "SkinBrowserPresentation.h"
#include "AddonShared.h"
#include "UIContentMeasurementImGui.h"
#include "CatalogPresentation.h"
#include "AutoRefreshPolicy.h"
#include "OwnedSkins.h"
#include "Commerce.h"
#include "CommercePriceCore.h"
#include "MarketAcquisitionCore.h"
#include "NativeAccounts.h"
#include "AcquisitionRuntime.h"
#include "WikiAcquisition.h"
#include "InventorySource.h"
#include "PublicCacheSchema.h"
#include <algorithm>
#include <array>
#include <ctime>
#include <map>
#include <vector>

namespace AlterEgo::SkinBrowserPresentation {
void RenderSkinShoppingList(SkinventoryViewState& state,const SkinventoryViewRuntime& runtime,uint64_t visit) {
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
        "Refresh Prices", &refreshClicked,0,AlterEgo::UI::MenuIcon::Regenerate,
        !Skinventory::Commerce::IsFetching(),"Prices are already being refreshed.")) changed();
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
    static bool inventoryDemand=false;
    static AlterEgo::RefreshEngine::BalanceDemand balances;
    const auto owned=Skinventory::OwnedSkins::GetGeneration();
    const auto priceGen=Skinventory::Commerce::GetPriceGeneration();
    static uint64_t lastInventory=0;
    static int64_t nextExpiry=0,lastClock=0;
    static uint64_t lastCredentialEpoch=0,lastPublic=0;
    static std::string lastShopAccount;
    static NativeInventory::LiveItemAdmission lastLiveStock;
    static std::optional<int64_t> lastLiveWallet;
    const auto inventoryGen=AlterEgo::NativeAccounts::InventoryGeneration();
    const auto shopAccount=runtime.account();
    const auto clockNow=static_cast<int64_t>(std::time(nullptr));
    const auto resourceView=AlterEgo::NativeAccounts::InventorySource::Read();
    const auto effectiveAccount=AlterEgo::NativeAccounts::EffectiveBrowsingAccount(shopAccount);
    const auto liveStock=shopAccount.empty()?NativeInventory::LiveItemAdmission{}:
        AlterEgo::NativeAccounts::InventorySource::CurrentLiveItemAdmission(*resourceView,effectiveAccount);
    const auto liveWallet=shopAccount.empty()?std::optional<int64_t>{}:
        AlterEgo::NativeAccounts::InventorySource::CurrentLiveWalletStamp(*resourceView,effectiveAccount);
    if(lastLiveStock!=liveStock||lastLiveWallet!=liveWallet){
        lastLiveStock=liveStock;lastLiveWallet=liveWallet;state.shopListDirty=true;
    }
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
        A::PurchaseEvaluation evaluation(shopAccount,resourceView,liveStock);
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
        for(size_t skinIndex=0;skinIndex<data.rows.size();++skinIndex) {
            const auto& row=data.rows[skinIndex];
            const auto id=row.id;
            if(data.owned.count(id)||!Skinventory::EligibleSkin(row))continue;
            const auto* skin=&row;
            priceIds.push_back(id);
            const auto p=Skinventory::Commerce::GetPrice(id);
            const auto coverage=Skinventory::ClassifySkinQuote(p,now,Skinventory::Commerce::PriceTTL);
            if(p){
                expiry(p->fetched_at_unix,Skinventory::Commerce::PriceTTL);
                if(p->newest_candidate_at_unix>now)expiry(p->newest_candidate_at_unix,Skinventory::Commerce::PriceTTL);
            }
            if(coverage==Skinventory::SkinQuoteCoverage::Missing)++state.shopMissingPrices;
            else if(coverage==Skinventory::SkinQuoteCoverage::Stale)++state.shopStalePrices;
            const int vendor=Skinventory::Commerce::GetVendorPrice(id);
            ShopCandidate entry{skinIndex,{},{},0};
            const auto stock=evaluation.Stock(id,acquisitions);
            entry.ownedItem=stock.item;
            if(stock.item)entry.offers.push_back(A::StockOffer(stock));
            if(p)if(const auto market=A::ProjectMarketPurchase(*p,p->item_id,now,Skinventory::Commerce::PriceTTL))
                entry.offers.push_back(evaluation.Evaluate(market->method,market->item,A::PurchaseSource::TradingPost,market->fresh));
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
            if(vendor>0&&std::none_of(entry.offers.begin(),entry.offers.end(),A::CanonicalCoinVendor))
                entry.offers.push_back(evaluation.Evaluate(A::CulturalArmorEstimate(vendor),0,A::PurchaseSource::Vendor,false));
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
        inventoryDemand=!priceIds.empty();
        balances=evaluation.Balances();
        state.shopPriceItemIds=Skinventory::Commerce::MappedPriceIds(priceIds);
        state.shopPriceSampleAt=0; // exact unfiltered scope changed
        if(!isFetching&&s_needsFetch&&(automaticPrices||s_forcePriceFetch)) {
            s_needsFetch=false;
            Skinventory::Commerce::FetchPricesForSkins(priceIds,s_forcePriceFetch);s_forcePriceFetch=false;
        }
        filterDirty=true;
    }
    if(inventoryDemand&&!shopAccount.empty())
        AlterEgo::NativeAccounts::InventorySource::PollVisibleDemand(shopAccount,"Items",!balances.currencies.empty(),false,{},{},balances);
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
                const auto priceOrder=A::CompareShoppingPrice(a.result,b.result,ascending);
                return priceOrder==0?a.skinId<b.skinId:priceOrder<0;
            }
            else if(sortCol==2) cmp=static_cast<int>(a.result.source)-static_cast<int>(b.result.source);
            else {
                cmp=sortCol==0?a.name.compare(b.name):a.subtype.compare(b.subtype);
            }
            return cmp==0?a.skinId<b.skinId:(ascending?cmp<0:cmp>0);
        });
    };
    static A::ShoppingSummary summary;
    static uint64_t measurementRevision=0;
    if(filterDirty) {
        ++measurementRevision;
        filterDirty=false;
        state.shopList.clear();summary={};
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
            const auto result=A::ClassifyShoppingResult(offer,match.counted);
            state.shopList.push_back({skin.id,offer.gold.value_or(0),result,skin.name,
                Skinventory::SkinCategorySubtype(skin.type,skin.subtype),entry.ownedItem,index,match.representative,
                std::move(match.indices)});
            summary.Add(result);
        }
        sortRows();
    }

    ImGui::TextWrapped("Matching locked skins: %d TP, %d Vendor, %d in stock, %d estimates",summary.tpCount,summary.vendorCount,summary.stockCount,summary.estimateCount);
    if(summary.estimateCount)ImGui::TextDisabled("Estimates are not verified vendor offers.");
    ImGui::Separator();

    const auto costText=[](const auto& offer){
        std::string value=offer.gold&&*offer.gold>0?"+ ":"";
        for(const auto& c:offer.costs){
            const auto& component=c.component;
            if(offer.gold&&component.target&&component.target->identity.type==A::EntityType::Currency&&component.target->identity.id==1)continue;
            if(!value.empty()&&value!="+ ")value+=" + ";
            const auto amount=c.required?c.required:component.quantity;
            value+=(amount?AlterEgo::UI::GroupDigits(std::to_string(*amount)):"?")+" "+component.label;
            if(!c.required)value+=" (?)";
        }
        return value.empty()?std::string("Cost unknown"):value;
    };
    // Text fallback for the exact same representative price; no currency
    // conversion or summation of non-comparable alternatives.
    const auto coinText=[](int64_t copper){
        return AlterEgo::UI::GroupDigits(std::to_string(copper/10000))+"g "+
            std::to_string((copper%10000)/100)+"s "+std::to_string(copper%100)+"c";
    };
    const auto fullCost=[&](const auto& offer){
        if(offer.goldOnly)return offer.gold?coinText(*offer.gold):std::string("Cost unknown");
        return (offer.gold&&*offer.gold>0?coinText(*offer.gold)+" ":std::string{})+costText(offer);
    };
    static AlterEgo::UI::MeasurementCache<std::array<float,5>> measurements;
    const float font=ImGui::GetFontSize();
    const auto& measured=measurements.Get(AlterEgo::UI::CurrentMeasurementKey(measurementRevision),[&]{
        std::array<float,5> widths={ImGui::CalcTextSize("Name").x,ImGui::CalcTextSize("Type").x,
            ImGui::CalcTextSize("Source").x,ImGui::CalcTextSize("Price").x,0.f};
        for(const auto& entry:state.shopList){
            widths[0]=std::max(widths[0],ImGui::CalcTextSize(entry.name.c_str()).x+4.f);
            widths[1]=std::max(widths[1],ImGui::CalcTextSize(entry.subtype.c_str()).x);
            const auto sourceText=std::string(A::ShoppingSourceLabel(entry.result.source))+
                (entry.matching.size()>1?" +"+std::to_string(entry.matching.size()-1):"");
            widths[2]=std::max(widths[2],ImGui::CalcTextSize(sourceText.c_str()).x);
            const auto& offer=candidates[entry.candidateIndex].offers[entry.representative];
            const float priceWidth=offer.goldOnly?CoinAmountWidth(entry.price):
                (offer.gold&&*offer.gold>0?CoinAmountWidth(*offer.gold)+ImGui::GetStyle().ItemSpacing.x:0.f)+ImGui::CalcTextSize(costText(offer).c_str()).x;
            widths[3]=std::max(widths[3],priceWidth);
            if(offer.goldOnly)widths[4]=std::max(widths[4],priceWidth);
        }
        return widths;
    });
    const float avail=ImGui::GetContentRegionAvail().x;
    const float nameWidth=std::clamp(measured[0],font*8.f,std::max(font*8.f,avail*.45f));
    const float priceWidth=std::max(measured[4],std::min(measured[3],font*24.f));
    const float innerWidth=nameWidth+measured[1]+measured[2]+priceWidth+8.f*ImGui::GetStyle().CellPadding.x+4.f*font;
    float reserveHeight = ImGui::GetFrameHeightWithSpacing() * 2.0f;
    ImVec2 tableSize(0.0f, -reserveHeight);
    if (ImGui::BeginTable("ShoppingList", 4,
        ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg |
        ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_Sortable | ImGuiTableFlags_ScrollX,
        tableSize,innerWidth)) {

        ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthFixed, nameWidth+font, 0);
        ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthFixed, measured[1]+font, 1);
        ImGui::TableSetupColumn("Source", ImGuiTableColumnFlags_WidthFixed, measured[2]+font, 2);
        ImGui::TableSetupColumn("Price", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_DefaultSort, priceWidth+font, 4);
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
                RenderSkinContextMenu(runtime,skin,entry.ownedItem,offer.item,&offer);
                ImGui::PopID();

                ImGui::TableNextColumn();
                ImGui::Text("%s", skin.type=="Back" ? "Back" : Skinventory::SkinCategorySubtype(skin.type,skin.subtype).c_str());
                if (ImGui::IsItemHovered() && skin.type=="Armor") ImGui::SetTooltip("%s",skin.weight_class.c_str());

                ImGui::TableNextColumn();
                const auto hoverOffers=[&]{
                    ImGui::BeginTooltip();
                    // Always show the exact representative's full cost,
                    // even when alternative groups exceed the tooltip cap.
                    AlterEgo::UI::TooltipLine("Displayed price",AlterEgo::UI::TooltipTitle);
                    AlterEgo::UI::TooltipLine(fullCost(offer).c_str(),ImGui::GetStyleColorVec4(ImGuiCol_Text));
                    A::RenderPurchaseDetails(offer);
                    std::vector<size_t> alternatives;
                    std::vector<A::PurchaseSource> sources;
                    for(auto index:entry.matching)if(index!=entry.representative){
                        alternatives.push_back(index);sources.push_back(offers[index].source);
                    }
                    const auto groups=A::GroupPresentationSources(sources);
                    const auto limit=std::min<size_t>(alternatives.size(),11);
                    size_t shown=0;
                    for(const auto& group:groups){
                        if(shown>=limit)break;
                        ImGui::Separator();
                        if(group.indices.size()>1){
                            const char* heading=group.key==A::PurchaseSource::Stock?"Stock":group.key==A::PurchaseSource::TradingPost?"Trading Post":"Vendor alternatives";
                            AlterEgo::UI::TooltipLine((std::string(heading)+" ("+std::to_string(group.indices.size())+")").c_str(),AlterEgo::UI::TooltipTitle);
                        }
                        for(auto i:group.indices){
                            if(shown>=limit)break;
                            A::RenderPurchaseDetails(offers[alternatives[i]]);++shown;
                        }
                    }
                    if(alternatives.size()>shown)AlterEgo::UI::TooltipLine(("Additional offers: "+std::to_string(alternatives.size()-shown)+"; inspect skin for details").c_str());
                    ImGui::EndTooltip();
                };
                const std::string sourceText=std::string(A::ShoppingSourceLabel(entry.result.source))+
                    (entry.matching.size()>1?" +"+std::to_string(entry.matching.size()-1):"");
                ImGui::TextUnformatted(sourceText.c_str());
                if(ImGui::IsItemHovered())hoverOffers();
                ImGui::TableNextColumn();
                const auto summary=offer.goldOnly?std::string{}:costText(offer);
                const float costWidth=offer.goldOnly?CoinAmountWidth(entry.price):
                    (offer.gold&&*offer.gold>0?CoinAmountWidth(*offer.gold)+ImGui::GetStyle().ItemSpacing.x:0.f)+ImGui::CalcTextSize(summary.c_str()).x;
                if(AlterEgo::UI::BoundedPricePreview(costWidth,fullCost(offer),[&]{
                    if(offer.goldOnly)RenderCoins(entry.price);
                    else {
                        if(offer.gold&&*offer.gold>0){RenderCoins(*offer.gold);ImGui::SameLine();}
                        ImGui::TextUnformatted(summary.c_str());
                    }
                }))hoverOffers();
                ImGui::PopID();
            }
        }

        ImGui::EndTable();
    }

    if (state.shopList.empty() && !Skinventory::Commerce::IsFetching()) ImGui::TextDisabled("No matching skins in cached results.");
    if (!state.shopList.empty()) {
        ImGui::Separator();
        const auto width=ImGui::GetContentRegionAvail().x;
        const auto gap=ImGui::GetStyle().ItemSpacing.x;
        const auto left=ImGui::GetCursorScreenPos().x;
        const auto first=ImGui::CalcTextSize("Trading Post total").x+gap+CoinAmountWidth(summary.tpTotal);
        const auto second=ImGui::CalcTextSize("Vendor total").x+gap+CoinAmountWidth(summary.vendorTotal);
        const auto renderTotal=[&](const char* label,int64_t amount){
            ImGui::BeginGroup();
            ImGui::TextDisabled("%s",label);
            if(ImGui::GetItemRectMax().x+gap+CoinAmountWidth(amount)<=left+width)ImGui::SameLine();
            RenderCoins(amount,false,left+width);
            ImGui::EndGroup();
            if(ImGui::IsItemHovered())AlterEgo::UI::Hint("Totals count current comparable coin-only offers, with stock first and Trading Post winning ties. Estimates, stale, restricted-unverified, mixed and partial offers are alternatives; resources are not reserved across skins.");
        };
        renderTotal("Trading Post total",summary.tpTotal);
        if(summary.vendorTotal>0){
            if(first+gap*2.f+second<=width)ImGui::SameLine(0,gap*2.f);
            renderTotal("Vendor total",summary.vendorTotal);
        }
    }
}

}
