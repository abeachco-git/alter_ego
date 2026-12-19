#include "InventoryLocations.h"
#include "InventorySource.h"
#include "InventoryPresentationCore.h"
#include "CharacterOrderCore.h"
#include "InventoryGroupCore.h"
#include "AddonShared.h"
#include "GW2API.h"
#include "UIControls.h"
#include "TooltipCore.h"
#include "ChatLink.h"
#include <algorithm>
#include <set>
#include <vector>

namespace AlterEgo::NativeAccounts::InventoryLocations {
using namespace NativeInventory;
using InventorySource::Display;
std::string GuildLabel(const GuildRow& g){
    return (g.name.empty()?g.id:g.name)+(g.tag.empty()?"":" ["+g.tag+"]");
}
void InventoryItemCopyActions(uint32_t id,const std::string& name,const std::string& chat,bool currency){
    CopyNameMenuItem(name);
    if(!currency){
        if(!chat.empty())CopyNativeLinkMenuItem(chat);
        else CopyEntityChatLink(AlterEgo::LINK_ITEM,id);
    }
}
void ItemMenu(uint32_t id,const std::string& name,const std::string& chat,const std::map<std::pair<std::string,std::string>,int64_t>& targets,bool currency){
    if(!ImGui::BeginPopupContextItem("##inventory_item_actions"))return;
    UI::MenuSectionHeading(name.c_str());ImGui::Separator();
    InventoryItemCopyActions(id,name,chat,currency);
    ReferenceWikiSearchAction(name);
    if(FastLoadActionsEnabled()&&!targets.empty()){
        ImGui::Separator();
        if(targets.size()==1){
            const auto& [key,count]=*targets.begin();(void)count;
            RenderCharacterLoadMenu(("Load Character - "+key.second).c_str(),key.second,key.first);
        }else if(UI::BeginActionMenu("Load Character",UI::MenuIcon::Open)){
            std::set<CharacterOrder::Key> keys;
            for(const auto& target:targets)keys.insert(target.first);
            for(const auto& key:OrderedCharacterKeys(keys)){
                const auto count=targets.at(key);
                ImGui::PushID(key.first.c_str());ImGui::PushID(key.second.c_str());
                RenderCharacterLoadMenu((key.second+" x"+std::to_string(count)).c_str(),key.second,key.first);
                ImGui::PopID();ImGui::PopID();
            }
            ImGui::EndMenu();
        }
    }
    ImGui::EndPopup();
}

void Render(const InventorySource::ReadModel& view,const SelectedItemProjection& detail,
    uint32_t itemId,const std::string& name,const std::string& representativeChat,bool multi,bool guildEligible,
    const std::function<std::string(const std::string&,const std::string&)>& professionForKey){
    const auto* v=&view;
    RenderSectionHeader("Locations",UI::SectionGold);
    std::vector<uint32_t> definitionDemand{itemId},statDemand;
    const auto professionFor=[&](const Slot& slot){return professionForKey(slot.account,slot.character);};
    // Match the item information summary: only suppress binding when all
    // physical instances have the same independently established state.
    std::optional<std::pair<Binding,std::string>> commonBinding;
    bool uniform=true;
    for(const auto& location:detail.locations)for(auto i:location.rows){
        const auto& slot=detail.RowAt(v->inventory,i).slot;
        if(InstalledObservation(slot)||slot.equipmentReference)continue;
        if(slot.binding==Binding::Unknown){uniform=false;continue;}
        const auto value=std::make_pair(slot.binding,slot.boundTo);
        if(!commonBinding)commonBinding=value;
        else if(*commonBinding!=value)uniform=false;
    }
    const bool summarizedBinding=uniform&&commonBinding&&
        (commonBinding->first==Binding::Account||commonBinding->first==Binding::Character);
    const float detailIndent=ImGui::GetFontSize()+ImGui::GetStyle().ItemInnerSpacing.x;
    const auto renderBinding=[](const LocationBindingEvidence& binding){
        if(binding.binding!=Binding::Unknown)ImGui::TextDisabled("%s",BindingName(binding.binding));
        if(binding.binding==Binding::Character&&!binding.boundTo.empty())ImGui::TextWrapped("Bound to %s",binding.boundTo.c_str());
    };
    const auto warningFor=[&](size_t idx){
        if(detail.IsLive(v->inventory,idx)||detail.currentQuantity.count(idx))return "";
        const auto& row=detail.RowAt(v->inventory,idx);const auto& slot=row.slot;
        const auto* warning=InventorySource::RetainedWarning(*v,slot.account,slot.scope,slot.character,row.captured,slot.id);
        return detail.corroborated.count(idx)&&std::string_view(warning)=="Storage changed since API retrieval"?"":warning;
    };
    const auto renderLocation=[&](size_t idx,bool groupedCharacter,bool hideBinding=false,bool groupedBag=false){
        const auto& row=detail.RowAt(v->inventory,idx);const auto& slot=row.slot;
        const bool selectedLive=detail.IsLive(v->inventory,idx),selectedCorroborated=detail.corroborated.count(idx)!=0;
        ImGui::PushID(static_cast<int>(idx));
        const auto exactLabel=LocationLabel(slot);
        auto label=LocationLabel(slot,false);
        if(label=="Materials")label=StorageGroupLabel(slot.scope);
        if(const auto location=TemplateLocationLabel(slot);!location.empty()){
            if(groupedCharacter)label=location;
        }else if(groupedCharacter&&!slot.character.empty()){ 
            const auto marker=" / "+slot.character;
            const auto offset=slot.scope.size();
            if(label.compare(offset,marker.size(),marker)==0)label.erase(offset,marker.size());
        }
        if(slot.scope=="Equipment"){
            const auto suffix=label.rfind("/ FishingRod");
            if(suffix!=std::string::npos&&suffix+12==label.size())label.replace(suffix,12,"/ Fishing Rod");
        }
        if(groupedCharacter)if(const auto p=CharacterStorageStack(slot))
            label=(groupedBag?std::string{}:"Bag "+std::to_string(p->first)+" / ")+"Slot "+std::to_string(p->second);
        if(!groupedCharacter&&multi)for(const auto& a:v->accounts)if(a.id==slot.account){label=Display(a)+" / "+label;break;}
        const bool usage=detail.UsageOnlyAt(v->inventory,idx);
        const bool templateLocation=!TemplateLocationLabel(slot).empty();
        std::string statLabel;
        if(templateLocation&&slot.stat>0&&slot.stat<=UINT32_MAX){
            const auto id=static_cast<uint32_t>(slot.stat);statDemand.push_back(id);
            const auto stat=GW2API::GetItemStatInfo(id);
            statLabel=stat&&!stat->name.empty()?stat->name:"Stat #"+std::to_string(id);
        }else if(templateLocation&&slot.stat==0)statLabel="No stat selected";
        if(!usage&&!statLabel.empty())label+=" · "+statLabel;
        const auto amount=usage?statLabel:detail.UnknownAt(v->inventory,idx)?std::string("?"):UI::GroupDigits(std::to_string(slot.count));
        const auto pos=ImGui::GetCursorScreenPos();
        const auto width=std::max(1.f,ImGui::GetContentRegionAvail().x);
        const float amountWidth=ImGui::CalcTextSize(amount.c_str()).x;
        if(width>=amountWidth+ImGui::GetFontSize()*5.f){
            ImGui::Selectable("###location",false,0,ImVec2(width,ImGui::GetTextLineHeight()));
            const auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();
            auto* draw=ImGui::GetWindowDrawList();
            const auto right=ImVec2(pos.x+width,b.y);
            const auto left=ImVec2(pos.x,a.y);
            const auto profession=groupedCharacter||slot.character.empty()?std::string{}:professionFor(slot);
            if(!profession.empty()){
                DrawInventoryCharacterLabel(draw,left,ImVec2(right.x-amountWidth-ImGui::GetStyle().ItemSpacing.x,b.y),profession,label);
                UI::DrawBoundedRowLabel(draw,ImVec2(right.x-amountWidth,a.y),right,ImGui::GetColorU32(ImGuiCol_Text),amount);
            }else{
                const float icon=ImGui::GetFontSize();
                UI::DrawMenuIcon(draw,ImVec2(pos.x,a.y+(b.y-a.y-icon)*.5f),
                    slot.scope=="Equipment"||EquippedBagObservation(slot)?UI::MenuIcon::Link:UI::MenuIcon::Open,
                    ImGui::GetColorU32(ImGuiCol_TextDisabled),icon);
                UI::DrawBoundedRowLabel(draw,ImVec2(pos.x+icon+ImGui::GetStyle().ItemInnerSpacing.x,a.y),right,
                    ImGui::GetColorU32(ImGuiCol_Text),label,amount);
            }
        }else{
            ImGui::Selectable("###location",false,0,ImVec2(width,ImGui::GetTextLineHeight()));
            const auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();
            UI::DrawBoundedRowLabel(ImGui::GetWindowDrawList(),ImVec2(pos.x,a.y),ImVec2(pos.x+width,b.y),
                ImGui::GetColorU32(ImGuiCol_Text),label,amount);
        }
        if(ImGui::IsItemHovered()){
            auto locationLabel=exactLabel;
            if(multi)for(const auto& a:v->accounts)if(a.id==slot.account){locationLabel=Display(a)+" / "+locationLabel;break;}
            auto provenance=usage?std::string("Equipment usage; not an additional owned copy"):amount;
            // The selected projection is the sole source of display provenance.
            if(detail.retainedLive.count(idx))provenance+="\nRetained Live observation";
            else if(selectedLive||detail.currentQuantity.count(idx))provenance+="\nLive observation";
            else if(selectedCorroborated)provenance+="\nLive location; API quantity";
            else if(slot.liveBinding)provenance+="\nAPI location / Live binding";
            else provenance+="\nArenaNet API";
            if(!statLabel.empty())provenance+="\nSelected stat: "+statLabel;
            if(usage){
                const auto sockets=[&](const auto& ids,const char* label){
                    for(auto id:ids)if(id){
                        definitionDemand.push_back(id);const auto item=GW2API::GetItemInfo(id);
                        provenance+="\n"+std::string(label)+": "+(item&&!item->name.empty()?item->name:"Item #"+std::to_string(id));
                    }
                };
                sockets(slot.upgrades,"Upgrade");sockets(slot.infusions,"Infusion");
            }
            if(InstalledObservation(slot))provenance+="\nInstalled socket reference; physical ownership may be shared across templates.";
            UI::DetailTooltip(locationLabel.c_str(),provenance.c_str());
        }
        if(ImGui::BeginPopupContextItem("##location_actions")){
            if(!slot.character.empty()){
                const auto heading=UI::MenuObjectHeading("Character",slot.character);
                UI::MenuSection characterSection("character",heading.c_str());
                RenderCharacterIdentityMenuActions(slot.character,slot.account);
            }
            {
                const auto heading=UI::MenuObjectHeading("Item",name);
                UI::MenuSection itemSection("item",slot.character.empty()?nullptr:heading.c_str(),!slot.character.empty());
                InventoryItemCopyActions(itemId,name,row.chat);
            }
            ImGui::EndPopup();
        }
        const auto warning=warningFor(idx);
        ImGui::Indent(detailIndent);
        if(!summarizedBinding&&!hideBinding&&slot.scope!="Legendary Armory"&&!(row.rarity=="Legendary"&&slot.scope=="Equipment")){
            const std::string binding=InstalledObservation(slot)?"" :
                BindingName(slot.binding);
            if(binding!="Unknown"&&binding!="")ImGui::TextDisabled("%s%s%s",binding.c_str(),*warning?" | ":"",warning);
            else if(*warning)ImGui::TextDisabled("%s",warning);
            if(slot.binding==Binding::Character&&!slot.boundTo.empty())ImGui::TextWrapped("Bound to %s",slot.boundTo.c_str());
        }else if(*warning)ImGui::TextDisabled("%s",warning);
        if(slot.charges>=0)ImGui::Text("Remaining charges: %lld",static_cast<long long>(slot.charges));
        if(!templateLocation&&slot.stat>0&&slot.stat<=UINT32_MAX){
            const auto id=static_cast<uint32_t>(slot.stat);statDemand.push_back(id);
            const auto stat=GW2API::GetItemStatInfo(id);
            if(stat&&!stat->name.empty())ImGui::TextWrapped("Selected stat: %s",stat->name.c_str());
            else ImGui::TextDisabled("Selected stat ID: %u",id);
            if(ImGui::IsItemHovered()&&stat){
                ImGui::BeginTooltip();RenderSelectedItemStatDetails(itemId,id);ImGui::EndTooltip();
            }
        }
        const bool glyph=!InstalledObservation(slot)&&slot.scope=="Equipment"&&(slot.position.find("/Pick")!=std::string::npos||slot.position.find("/Axe")!=std::string::npos||slot.position.find("/Sickle")!=std::string::npos);
        if(!usage&&glyph&&slot.upgrades.empty())ImGui::TextDisabled("Glyph: Unknown (not reported)");
        const auto socket=[&](const char* label,uint32_t id,int index){
            if(!id)return;
            definitionDemand.push_back(id);const auto item=GW2API::GetItemInfo(id);
            const auto name=item&&!item->name.empty()?item->name:std::to_string(id);
            ImGui::PushID(label);ImGui::PushID(index);
            ImGui::TextWrapped("%s: %s",label,name.c_str());
            if(item&&ImGui::IsItemHovered())RenderInstalledUpgradeTooltip(*item);
            UI::EntityContext("##inventory_socket",[&]{CopyEntityMenu(item?item->name:std::string{},LINK_ITEM,id);});
            ImGui::PopID();ImGui::PopID();
        };
        if(!usage){
            for(size_t i=0;i<slot.upgrades.size();++i)socket(glyph?"Glyph":"Upgrade",slot.upgrades[i],static_cast<int>(i));
            for(size_t i=0;i<slot.infusions.size();++i)socket("Infusion",slot.infusions[i],static_cast<int>(i));
        }
        ImGui::Unindent(detailIndent);
        ImGui::Separator();ImGui::PopID();
    };
    // Stable location grouping and binding summaries are prepared once.
    // Retained-data warnings are evaluated live from the same source.
    const auto warningsFor=[&](const WarningInputs& rows){
        return SummarizePreparedWarnings(rows,warningFor);
    };
    const auto amountFor=[&](const std::vector<size_t>& rows){
        const auto amount=detail.LocationAmounts(v->inventory,rows);
        if(!amount.hasQuantity)return std::string{};
        return amount.unknown?InventoryItemQuantityLabel(amount.quantity,0,false,true):UI::GroupDigits(std::to_string(amount.quantity));
    };
    const auto stackLabel=[](size_t n){return UI::GroupDigits(std::to_string(n))+(n==1?" stack":" stacks");};
    const auto heading=[&](const char* id,const std::string& title,const std::string& amount,
                           const std::string& profession,bool small,bool bag,
                           const LocationPresentationSummary& summary,const WarningInputs& rows){
        const bool open=AlterEgo::UI::ChevronTreeNode(id,ImGuiTreeNodeFlags_SpanAvailWidth|
            (small?ImGuiTreeNodeFlags_DefaultOpen:0));
        if(ImGui::IsItemVisible()){
            const auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();
            const auto start=ImVec2(a.x+ImGui::GetTreeNodeToLabelSpacing(),a.y);
            const float tail=ImGui::CalcTextSize(amount.c_str()).x;
            const float tailX=std::max(start.x,b.x-tail);
            const float gap=ImGui::GetStyle().ItemInnerSpacing.x;
            const auto warnings=warningsFor(rows);
            const float markerWidth=ImGui::CalcTextSize("!").x;
            const bool marker=!warnings.empty()&&tailX-start.x>=markerWidth+2.f*gap;
            const float titleRight=std::max(start.x,tailX-gap-(marker?markerWidth+gap:0.f));
            auto* draw=ImGui::GetWindowDrawList();
            const auto textColor=ImGui::GetColorU32(ImGuiCol_Text);
            const auto warningColor=ImGui::GetColorU32(UI::WarningText);
            if(!profession.empty()){
                DrawInventoryCharacterLabel(draw,start,ImVec2(titleRight,b.y),profession,title);
            }else{
                auto left=start;
                const float icon=ImGui::GetFontSize();
                if(bag&&(marker?titleRight:tailX)-left.x>2*icon){
                    UI::DrawMenuIcon(draw,ImVec2(left.x,a.y+(b.y-a.y-icon)*.5f),UI::MenuIcon::Open,
                        ImGui::GetColorU32(ImGuiCol_TextDisabled),icon);
                    left.x+=icon+gap;
                }
                UI::DrawBoundedRowLabel(draw,left,ImVec2(titleRight,b.y),textColor,title);
            }
            if(marker)UI::DrawBoundedRowLabel(draw,ImVec2(tailX-gap-markerWidth,a.y),
                ImVec2(tailX-gap,b.y),warningColor,"!");
            UI::DrawBoundedRowLabel(draw,ImVec2(tailX,a.y),b,textColor,"",amount,
                !warnings.empty()&&!marker?warningColor:textColor);
            if(ImGui::IsItemHovered()){
                auto detail=amount.empty()?std::string("Equipment usage locations"):amount;
                if(summary.commonBinding){
                    if(summary.commonBinding->binding!=Binding::Unknown){detail+="\n";detail+=BindingName(summary.commonBinding->binding);}
                    if(summary.commonBinding->binding==Binding::Character&&!summary.commonBinding->boundTo.empty())detail+="\nBound to "+summary.commonBinding->boundTo;
                    if(summary.commonBinding->liveBinding){
                        const auto policy=ItemBinding::PolicySummary(*summary.commonBinding->liveBinding);
                        if(!policy.empty())detail+="\n"+policy;
                    }
                }else detail+="\nExpand to inspect individual binding evidence.";
                if(summary.includesInstalled)detail+="\nIncludes installed observations; ownership unverified.";
                for(const auto& warning:warnings)
                    detail+="\n"+UI::GroupDigits(std::to_string(warning.second))+
                        (warning.second==1?" location: ":" locations: ")+warning.first;
                if(!bag)detail+="\nRight-click for character actions.";
                UI::DetailTooltip(title.c_str(),detail.c_str());
            }
        }
        return open;
    };
    ImGui::PushID(static_cast<int>(itemId));
    for(const auto& characterGroup:detail.locations){
        const auto& rows=characterGroup.rows;
        const auto& slot=detail.RowAt(v->inventory,rows.front()).slot;
        if(slot.scope=="Legendary Armory"){
            ImGui::PushID(slot.account.c_str());ImGui::PushID("armory_locations");
            auto title=std::string("Legendary Armory");
            if(multi)for(const auto& a:v->accounts)if(a.id==slot.account){title=Display(a)+" / "+title;break;}
            const auto warnings=PrepareWarningInputs(rows,[&](size_t i)->const Row&{return detail.RowAt(v->inventory,i);});
            if(heading("###armory",title,amountFor(rows),{},false,false,characterGroup.summary,warnings)){
                ImGui::Indent(detailIndent);
                for(auto idx:rows)renderLocation(idx,false,true);
                ImGui::Unindent(detailIndent);
                ImGui::TreePop();
            }
            ImGui::PopID();ImGui::PopID();continue;
        }
        if(rows.size()==1&&slot.character.empty()){renderLocation(rows.front(),false);continue;}
        const auto& summary=characterGroup.summary;
        const bool legendaryEquipment=std::all_of(rows.begin(),rows.end(),[&](size_t i){const auto& row=detail.RowAt(v->inventory,i);return row.rarity=="Legendary"&&row.slot.scope=="Equipment";});
        ImGui::PushID(slot.account.c_str());ImGui::PushID(slot.character.c_str());
        auto title=slot.character;
        if(summary.stacks)title+=" · "+stackLabel(summary.stacks);
        const auto amounts=detail.LocationAmounts(v->inventory,rows);
        if(amounts.usageLocations)title+=" · "+UI::GroupDigits(std::to_string(amounts.usageLocations))+
            (amounts.usageLocations==1?" equipment location":" equipment locations");
        const auto other=summary.otherLocations-amounts.usageLocations;
        if(other)title+=" · "+UI::GroupDigits(std::to_string(other))+
            (other==1?" other location":" other locations");
        if(multi)for(const auto& a:v->accounts)if(a.id==slot.account){title=Display(a)+" / "+title;break;}
        const bool open=heading("###character_locations",title,amountFor(rows),
            professionFor(slot),false,false,summary,characterGroup.warningInputs);
        UI::EntityContext("##storage_character",[&]{RenderCharacterIdentityMenuActions(slot.character,slot.account);});
        if(open){
            ImGui::Indent(detailIndent);
            if(!summarizedBinding&&summary.commonBinding&&!legendaryEquipment)renderBinding(*summary.commonBinding);
            for(const auto& bagGroup:characterGroup.bags){
                const auto& bagRows=bagGroup.rows;
                if(bagRows.size()==1){
                    renderLocation(bagRows.front(),true,summary.commonBinding.has_value());
                    continue;
                }
                const auto& bagSummary=bagGroup.summary;
                ImGui::PushID(static_cast<int>(bagGroup.bag));
                const auto bagTitle="Bag "+std::to_string(bagGroup.bag)+" · "+stackLabel(bagSummary.stacks);
                const bool bagOpen=heading("###bag_locations",bagTitle,amountFor(bagRows),
                    {},bagRows.size()<=3,true,bagSummary,bagGroup.warningInputs);
                if(bagOpen){
                    if(!summarizedBinding&&!legendaryEquipment&&!summary.commonBinding&&bagSummary.commonBinding)renderBinding(*bagSummary.commonBinding);
                    for(auto idx:bagRows)renderLocation(idx,true,summary.commonBinding.has_value()||bagSummary.commonBinding.has_value(),true);
                    ImGui::TreePop();
                }
                ImGui::PopID();
            }
            ImGui::Unindent(detailIndent);
            ImGui::TreePop();
        }
        ImGui::PopID();ImGui::PopID();
    }
    ImGui::PopID();
    if(guildEligible&&detail.sharedTotal){
        RenderSectionHeader("Shared Guild Stock",UI::SectionGold);
        for(const auto& [id,n]:detail.guildCounts){
            const auto it=v->inventory.guilds.find(id);if(it==v->inventory.guilds.end())continue;
            const auto& guild=it->second;
            ImGui::PushID(id.c_str());ImGui::TextWrapped("%s x%lld",GuildLabel(guild).c_str(),static_cast<long long>(n));
            ItemMenu(itemId,name,representativeChat);
            const auto warning=InventorySource::RetainedWarning(guild);
            if(*warning)ImGui::TextDisabled("%s",warning);
            ImGui::PopID();
        }
    }
    // Only the selected item and its displayed sockets demand public definitions.
    // Do not refresh authenticated storage or list/filter results.
    std::sort(definitionDemand.begin(),definitionDemand.end());
    definitionDemand.erase(std::unique(definitionDemand.begin(),definitionDemand.end()),definitionDemand.end());
    GW2API::FetchItemDetailsAsync(definitionDemand);
    if(!statDemand.empty())GW2API::FetchItemStatDetailsAsync(statDemand);
}
}
