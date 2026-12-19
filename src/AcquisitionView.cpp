#include "AcquisitionView.h"
#include "AcquisitionRuntime.h"
#include "AcquisitionSources.h"
#include "WikiAcquisition.h"
#include "Commerce.h"
#include "MarketAcquisitionCore.h"
#include "GW2API.h"
#include "AddonShared.h"
#include "UIControls.h"
#include "ItemPresentation.h"
#include <ctime>

void OpenInventoryItem(uint32_t id);
namespace AlterEgo::Acquisition {
namespace View {
namespace {
namespace F=RefreshEngine;
namespace R=RefreshStatus;
namespace Q=WikiAcquisition;
int64_t Now(){return static_cast<int64_t>(std::time(nullptr));}
std::string PathId(const Path& path){
    std::string id;
    for(const auto& component:path)id+=std::to_string(component.size())+":"+component;
    return id;
}
std::string DisplayName(const Target& t){
    if(t.identity.type==EntityType::Item&&t.identity.id){
        if(auto item=GW2API::GetItemInfo(t.identity.id);item&&!item->name.empty())return item->name;
    }
    return Label(t);
}
bool EntityActions(const Target& t,const std::string& label,const char* explore=nullptr){
    bool toggle=false;
    UI::EntityContext("##acquisition_entity",[&]{
        if(t.identity.type==EntityType::Item){
            ReferenceEntityActions(label,LINK_ITEM,t.identity.id);
            UI::FindInInventoryMenuAction(t.identity.id,OpenInventoryItem);
        }else if(t.identity.type==EntityType::Achievement){AchievementReferenceActions(label,t.identity.id);return;}
        else if(t.identity.type==EntityType::Skin)ReferenceEntityActions(label,LINK_SKIN,t.identity.id);
        else CopyNameMenuItem(label);
        ReferenceWikiSearchAction(label);
        if(explore){ImGui::Separator();toggle=UI::MenuAction(explore,UI::MenuIcon::Search);}
    });
    return toggle;
}
// Shared immediate-resource row for selected details and Shopping hover.
// Wrap at the current content edge, preserving the existing denomination icons.
void CostSameLine(float width,float spacing,float right){
    if(ImGui::GetItemRectMax().x+spacing+width<=right)ImGui::SameLine(0,spacing);
}
void CostText(const std::string& text,bool muted,float right,bool inlineText=false,float spacing=0.f){
    if(inlineText)CostSameLine(ImGui::CalcTextSize(text.c_str()).x,spacing,right);
    if(muted)ImGui::PushStyleColor(ImGuiCol_Text,ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+std::max(1.f,right-ImGui::GetCursorScreenPos().x));
    ImGui::TextWrapped("%s",text.c_str());
    ImGui::PopTextWrapPos();
    if(muted)ImGui::PopStyleColor();
}
void CostCoins(int64_t amount,float right,float spacing=0.f,bool omitCopper=false){
    CostSameLine(CoinAmountWidth(amount,omitCopper),spacing,right);
    // Cost numerals use normal text or the scoped availability suffix
    // color. The denomination icons themselves remain unchanged.
    const auto numberColor=ImGui::GetStyleColorVec4(ImGuiCol_Text);
    RenderCoins(amount,false,right,&numberColor,omitCopper);
}
void DrawResourceBalance(bool coin,std::optional<int64_t> required,const StockProgress& progress,float right,bool omitCopper=false){
    const auto state=ClassifyResourceAvailability(progress,required);
    if(state==ResourceAvailability::Hidden)return;
    const auto color=state==ResourceAvailability::Sufficient?UI::SuccessText:
        state==ResourceAvailability::Shortage?UI::DestructiveText:
        state==ResourceAvailability::Partial?UI::WarningText:ImGui::GetStyleColorVec4(ImGuiCol_Text);
    const float gap=ImGui::GetStyle().ItemInnerSpacing.x;
    // Only the suffix inherits the semantic text color. Coin numerals
    // follow the same state; native denomination icons retain their colors.
    ImGui::PushStyleColor(ImGuiCol_Text,color);
    if(!coin){
        CostText(ResourceBalanceText(progress,required),false,right,true,gap);
    }else{
        CostText(progress.coverageComplete?"(Have":"(Have at least",false,right,true,gap);
        CostCoins(*progress.available,right,gap,omitCopper);
        if(state==ResourceAvailability::Shortage){
            CostText(";",false,right,true);
            CostCoins(*progress.shortage,right,gap);
            CostText("short)",false,right,true,gap);
        }else CostText(")",false,right,true);
    }
    ImGui::PopStyleColor();
}

}
void DrawResourceCost(const std::string& name,bool coin,std::optional<int64_t> quantity,
                      std::optional<int64_t> required,bool partial,bool showQuantityState,
                      const StockProgress& progress,float right){
    ImGui::Bullet();ImGui::BeginGroup();
    auto label=name;
    if(quantity)label+=coin?":":" x"+std::to_string(*quantity);
    else if(showQuantityState)label+=" (quantity unknown)";
    CostText(label,false,right);
    if(coin&&quantity)CostCoins(*quantity,right,ImGui::GetStyle().ItemInnerSpacing.x);
    if(quantity&&!required&&showQuantityState)
        CostText(partial?"(known portion; total unknown)":"(per method; total unknown)",true,right,true,ImGui::GetStyle().ItemInnerSpacing.x);
    DrawResourceBalance(coin,required,progress,right);
    ImGui::EndGroup();
}

void DrawInventoryMarketQuote(const Skinventory::ItemMarketQuote& quote,const StockProgress& balance){
    const float right=ImGui::GetCursorScreenPos().x+ImGui::GetContentRegionAvail().x;
    const float gap=ImGui::GetStyle().ItemInnerSpacing.x;
    ImGui::BeginGroup();
    CostText("TP Buy:",false,right);
    if(quote.buyFromTP){
        CostCoins(*quote.buyFromTP,right,gap);
        DrawResourceBalance(true,quote.buyFromTP,balance,right,true);
    }else CostText("No sell listings",true,right,true,gap);
    ImGui::EndGroup();
    if(ImGui::IsItemHovered())UI::Hint("Instant purchase price per item. Wallet display rounds down to silver; affordability uses the exact balance.");
    const auto sellWidth=ImGui::CalcTextSize("Sell:").x+gap+
        (quote.sellToTP?CoinAmountWidth(*quote.sellToTP):ImGui::CalcTextSize("No buy orders").x);
    CostSameLine(sellWidth,ImGui::GetStyle().ItemSpacing.x*2.f,right);
    ImGui::BeginGroup();
    CostText("Sell:",false,right);
    if(quote.sellToTP)CostCoins(*quote.sellToTP,right,gap);
    else CostText("No buy orders",true,right,true,gap);
    ImGui::EndGroup();
    if(ImGui::IsItemHovered())UI::Hint("Instant sale price per item, before Trading Post fees.");
}

void DrawNode(const Node& node,Expansion& expansion,Startup::Readiness wiki,
              const ResourceInspector& resourceProgress,const AchievementInspector& achievementProgress,
              std::optional<int64_t> needed,bool& changed,bool& opening,bool separateMarket){
    if(node.alternatives.empty()){
        ImGui::TextDisabled(separateMarket?"No other qualified methods available":
            Startup::Usable(wiki)?"No qualified methods available":"No qualified local methods available");
        if(node.truncated)ImGui::TextDisabled("Exploration limit reached");
        return;
    }
    const auto renderRoute=[&](const RouteNode& route,const std::string& groupedLabel=std::string{}){
        const auto& m=route.evidence;
        const auto id=PathId(route.path);ImGui::PushID(id.c_str());
        auto label=groupedLabel.empty()?m.label:groupedLabel;
        if(m.method==Method::Market&&m.observed>0&&!F::TimedFresh(m.observed,Now(),Skinventory::Commerce::PriceTTL)&&label.find("(stale quote)")==std::string::npos)label+=" (stale quote)";
        if(m.key.rfind("wiki:",0)==0&&m.oldestObserved>0&&
            !F::TimedFresh(m.oldestObserved,Now(),Q::For(W::ReferenceDataset::Vendors).interval))label+=" (stale)";
        else if(m.selection==Selection::Choice)label+=" (choice)";
        else if(m.selection==Selection::Random)label+=" (random)";
        else if(m.informational)label+=" (reference)";
        const bool open=expansion.open.count(route.path)!=0;
        if(UI::DisclosureHeading("##method",open,label.c_str())){
            if(open)expansion.open.erase(route.path);else {expansion.open.insert(route.path);opening=true;}
            changed=true;
        }
        if(ImGui::IsItemHovered()){
            std::string hint;
            const auto append=[&](const std::string& line){if(!hint.empty())hint+="\n";hint+=line;};
            if(m.informational)append("Related evidence, not an acquisition guarantee.");
            if(m.method==Method::Market&&m.observed)
                append(Skinventory::MarketQuoteAge(m.observed,Now(),Skinventory::Commerce::PriceTTL));
            else if(m.oldestObserved||m.observed)append("Observed: "+R::Age(m.oldestObserved?m.oldestObserved:m.observed,Now()));
            if(m.method==Method::Container&&m.selection==Selection::Unknown)append("Selection / chance unknown.");
            if(!m.detail.empty())append(m.detail);
            if(!hint.empty())UI::Hint(hint.c_str());
        }
        if(!m.vendorPage.empty()&&VisibleAcquisition(m.availability))
            UI::EntityContext("##vendor_reference",[&]{VendorReferenceActions(m.vendorPage,m.vendorLocations,m.vendorWaypoints);});
        if(open&&route.expanded){
            ImGui::Indent();
            if(ShowOutputQuantity(m.outputQuantity))ImGui::TextDisabled("Receive x%lld",static_cast<long long>(*m.outputQuantity));
            if(!m.componentsComplete&&(!m.informational||m.key.rfind("wiki:",0)==0))ImGui::TextDisabled("Prerequisites or costs incomplete");
            if(!m.detail.empty())ImGui::TextWrapped("%s",m.detail.c_str());
            for(const auto& child:route.requirements){
                const auto& c=child.evidence;
                const auto path=PathId(child.path);ImGui::PushID(path.c_str());
                const auto name=c.target?DisplayName(*c.target):c.label;
                const auto amount=AmountFor(m,c,needed);
                const auto quantity=amount.required?amount.required:amount.perMethod;
                const bool coin=c.target&&c.target->identity.type==EntityType::Currency&&c.target->identity.id==1;
                auto text=name;
                if(quantity&&!coin)text+=" x"+std::to_string(*quantity);
                if(quantity&&!amount.required&&!m.informational)text+=c.quantityPartial?" (known portion; total unknown)":" (per method; total unknown)";
                if(!quantity&&!m.informational)text+=" (quantity unknown)";
                const bool childOpen=expansion.open.count(child.path)!=0;
                const bool resource=c.target&&(c.target->identity.type==EntityType::Item||c.target->identity.type==EntityType::Currency);
                // Preserve the existing disclosure of associated equipment, unlock items,
                // containers and other non-cost paths. Reverse Wallet offer costs
                // use the same bullet as forward vendor/recipe/market costs.
                const bool flat=(JointResourceMethod(m.method)&&!m.informational)||
                    (m.informational&&c.key.rfind("cost:",0)==0);
                const float right=ImGui::GetCursorScreenPos().x+ImGui::GetContentRegionAvail().x;
                const bool expandable=child.boundary==Boundary::Collapsed||child.boundary==Boundary::None||
                    child.boundary==Boundary::FurtherExpansion;
                const auto toggle=[&]{
                    if(childOpen)expansion.open.erase(child.path);
                    else{
                        expansion.open.insert(child.path);opening=true;
                        if(child.boundary==Boundary::FurtherExpansion)expansion.further.insert(child.path);
                    }
                    changed=true;
                };
                const auto progress=resource&&c.target->identity.id?resourceProgress(*c.target,amount.required):StockProgress{};
                if(flat){
                    DrawResourceCost(name,coin,quantity,amount.required,c.quantityPartial,!m.informational,progress,right);
                }else{
                    if(resource)ImGui::BeginGroup();
                    if(expandable){
                        if(UI::DisclosureHeading("##component",childOpen,text.c_str()))toggle();
                    }else ImGui::TextWrapped("%s",text.c_str());
                    if(resource){
                        if(coin&&quantity)CostCoins(*quantity,right,ImGui::GetStyle().ItemInnerSpacing.x);
                        DrawResourceBalance(coin,amount.required,progress,right);
                        ImGui::EndGroup();
                    }
                }
                if(ImGui::IsItemHovered()){
                    if(c.target&&c.target->identity.type==EntityType::Item&&c.target->identity.id){
                        if(const auto item=GW2API::GetItemInfo(c.target->identity.id))RenderItemDefinitionTooltip(*item);
                        else if(c.observed)UI::Hint(("Observed "+R::Age(c.observed,Now())).c_str());
                    }else if(c.observed)UI::Hint(("Observed "+R::Age(c.observed,Now())).c_str());
                }
                if(c.target&&EntityActions(*c.target,name,flat&&expandable?
                    (childOpen?"Collapse acquisition paths":"Explore acquisition paths"):nullptr))toggle();
                if(child.boundary==Boundary::Cycle)ImGui::TextDisabled("Cycle; path stops here");
                else if(child.boundary==Boundary::Budget)ImGui::TextDisabled("Exploration limit reached");
                else if(child.boundary==Boundary::Unresolved)ImGui::TextDisabled(flat&&!c.target?"Resource ID not verified; stock unknown":"Source identity not verified");
                else if(!flat&&child.boundary==Boundary::FurtherExpansion)ImGui::TextDisabled("Expand to explore beyond the default boundary");
                if(c.target&&c.target->identity.id&&c.target->identity.type==EntityType::Achievement){
                    ImGui::Indent();
                    const auto progress=achievementProgress(*c.target);
                    ImGui::TextDisabled("%s",progress.c_str());
                    ImGui::Unindent();
                }
                if(childOpen&&child.child){ImGui::Indent();DrawNode(*child.child,expansion,wiki,resourceProgress,achievementProgress,amount.required,changed,opening);ImGui::Unindent();}
                ImGui::PopID();
            }
            if(route.truncated)ImGui::TextDisabled("Additional prerequisites not shown (limit)");
            ImGui::Unindent();
        }
        ImGui::PopID();
    }
    ;
    const auto groups=GroupNodeSources(node,separateMarket);
    const auto nodeId=PathId(node.path);
    ImGui::PushID(nodeId.c_str());
    for(const auto& group:groups){
        if(group.indices.size()==1){
            renderRoute(node.alternatives[group.indices.front()]);
            continue;
        }
        ImGui::PushID(static_cast<int>(group.key));
        const auto title=std::string(MethodHeading(group.key))+" ("+std::to_string(group.indices.size())+")";
        if(UI::StoredDisclosureHeading("##method_group",title.c_str())){
            ImGui::Indent();
            if(group.key==Method::Vendor){
                for(const auto& vendor:GroupVendorSources(node,group.indices)){
                    if(vendor.indices.size()==1||vendor.key.front()!="vendor"){
                        for(auto index:vendor.indices)renderRoute(node.alternatives[index]);
                        continue;
                    }
                    const auto& m=node.alternatives[vendor.indices.front()].evidence;
                    std::string heading=m.vendorPage;
                    if(vendor.key.size()>2){
                        heading+=" - ";
                        for(size_t i=2;i<vendor.key.size();++i){if(i>2)heading+=", ";heading+=vendor.key[i];}
                    }
                    heading+=" ("+std::to_string(vendor.indices.size())+" offers)";
                    const auto id=PathId(vendor.key);
                    ImGui::PushID(id.c_str());
                    if(UI::StoredDisclosureHeading("##vendor_offers",heading.c_str())){
                        ImGui::Indent();
                        ImGui::TextDisabled("Alternative offers (choose one)");
                        size_t ordinal=0;
                        for(auto index:vendor.indices){
                            const auto& route=node.alternatives[index];
                            ++ordinal;
                            const auto label=route.exchangeHeading.empty()?"Offer "+std::to_string(ordinal):route.exchangeHeading;
                            renderRoute(route,label);
                        }
                        ImGui::Unindent();
                    }
                    ImGui::PopID();
                }
            }else for(auto index:group.indices)renderRoute(node.alternatives[index]);
            ImGui::Unindent();
        }
        ImGui::PopID();
    }
    ImGui::PopID();
    if(node.truncated)ImGui::TextDisabled("Additional methods not shown (limit)");
}
}
void VendorReferenceActions(const std::string& vendorPage,const std::vector<std::string>& locations,
        const std::map<std::string,std::string>& waypoints){
    if(vendorPage.empty())return;
    CopyNameMenuItem(vendorPage);
    ReferenceWikiSearchAction(vendorPage);
    // A qualified location page is useful even without an independently
    // verified waypoint. Keep every location with its exact offer.
    for(const auto& location:locations){
        ImGui::PushID(location.c_str());
        {
            const auto heading=UI::MenuObjectHeading("Location",location);
            UI::MenuSection section("location",heading.c_str(),true);
            CopyNameMenuItem(location);
            ReferenceWikiSearchAction(location);
            if(const auto it=waypoints.find(location);it!=waypoints.end())
                CopyNativeLinkMenuItem(it->second,"Copy Waypoint (location fallback)");
        }
        ImGui::PopID();
    }
}
void RenderPurchaseDetails(const PurchaseOffer& offer){
    if(offer.historical)return;
    UI::TooltipLine(offer.label.c_str());
    if(offer.source==PurchaseSource::TradingPost&&offer.item){
        auto name=Skinventory::Commerce::GetItemName(offer.item);
        if(name.empty())name="Item #"+std::to_string(offer.item);
        UI::TooltipLine(("TP item: "+name).c_str());
        const auto age=Skinventory::MarketQuoteAge(offer.observed,View::Now(),Skinventory::Commerce::PriceTTL);
        if(!age.empty())UI::TooltipLine(age.c_str());
    }else if(offer.stale&&!IsCulturalEstimate(offer))UI::TooltipLine("Retained observation; refresh due");
    if(offer.stockCount>0)ImGui::Text("Verified loose stock: %lld",(long long)offer.stockCount);
    if(!offer.detail.empty())UI::TooltipLine(offer.detail.c_str());
    if(ShowOutputQuantity(offer.outputQuantity))ImGui::TextDisabled("Receive x%lld",static_cast<long long>(*offer.outputQuantity));
    const float right=ImGui::GetCursorScreenPos().x+UI::TooltipWrapWidth();
    if(offer.goldProgress&&offer.gold)
        View::DrawResourceCost("Coin",true,offer.gold,offer.gold,false,true,*offer.goldProgress,right);
    for(const auto& c:offer.costs){
        const auto& component=c.component;
        const bool coin=component.target&&component.target->identity.type==EntityType::Currency&&component.target->identity.id==1;
        const auto label=component.target?View::DisplayName(*component.target):component.label;
        View::DrawResourceCost(label,coin,c.required?c.required:component.quantity,c.required,
            component.quantityPartial,true,c.progress,right);
    }
    if(offer.requirements==Decision::No)ImGui::TextDisabled("Purchase requirements unmet");
}

}
