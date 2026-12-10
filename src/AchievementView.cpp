#include "AchievementView.h"
#include "AchievementRuntime.h"
#include "Clears.h"
#include <chrono>
#include <ctime>
#include "AchievementBrowserProjection.h"
#include <windows.h>
#include "AddonShared.h"
#include "UIControls.h"
#include "GW2API.h"
#include "IconManager.h"
#include "SkinCache.h"
#include "Commerce.h"
#include "NativeAccounts.h"
#include "AchievementCatalogCache.h"
#include "RefreshEngine.h"
#include "RefreshUI.h"
#include "AchievementDefinitionOwner.h"
#include "CompletionTheme.h"
#include "CatalogPresentation.h"
#include "ArtworkRequest.h"
#include "TooltipCore.h"
#include "imgui_internal.h"
#include <cstdio>
#include <algorithm>

namespace AlterEgo::AchievementView {
AchievementPresentation::Progress VerifiedAchievementDetails(const AchFrame& frame,uint32_t id){
    return ResolvedAchievementProgress(frame,id);
}
static uint32_t FindAchIdByName(const AchFrame& frame,const std::string& name,const std::string& parentName = "") {
    return AlterEgo::AchievementPresentation::UniqueTextMatch(frame.catalog->reverseNames,name,parentName);
}

void AchievementNameContextMenu(const std::string& name){
    if(ImGui::BeginPopupContextItem("##ach_name_actions")){
        AchievementReferenceActions(name);
        ReferenceGuildJenSearchAction(name);
        ImGui::EndPopup();
    }
}
// Shared cache-only objective and item actions. Only expanded browser details
// show artwork and stock; the popout keeps its existing compact layout.
static void AchievementInlineArtwork(uint32_t key,const std::string& url){
    if(!key||url.empty())return;
    const float size=ImGui::GetTextLineHeight()+2.f;
    const auto texture=ImGui::IsRectVisible(ImVec2(size,size))?AlterEgo::IconManager::GetOrRequestIcon(key,url):nullptr;
    if(texture&&texture->Resource)ImGui::Image(texture->Resource,ImVec2(size,size));
    else ImGui::Dummy(ImVec2(size,size)); // keep the label stable while artwork loads
    ImGui::SameLine();
}
static std::string AchievementCachedItemName(uint32_t id){
    if(const auto item=AlterEgo::GW2API::GetItemInfo(id);item&&!item->name.empty())return item->name;
    return Skinventory::Commerce::GetItemName(id);
}
static void AchievementItemActions(const Context& view,uint32_t id,const std::string& name){
    ReferenceEntityActions(name,AlterEgo::LINK_ITEM,id);
    ReferenceWikiSearchAction(name);
    AlterEgo::UI::FindInInventoryMenuAction(id,view.openInventory);
}
static AlterEgo::AchievementPresentation::BitState AchievementObjectiveState(const AchFrame& frame,const AchDef& def,size_t ordinal){
    const auto id=def.id;
    using P=AlterEgo::Cache::AchievementProgress;
    const auto projected=frame.progress->find(id);
    const bool complete=projected!=frame.progress->end()&&projected->second.completed_bits.count(static_cast<uint32_t>(ordinal))>0;
    bool known=false;
    if(frame.verifiedProgress&&projected!=frame.progress->end()){
        const auto verified=frame.verifiedProgress->entries.find(id);
         if(verified!=frame.verifiedProgress->entries.end()&&verified->second.sourceFields&&
           (*verified->second.sourceFields&P::Bits)&&verified->second.current==projected->second.current&&
           verified->second.repeated==projected->second.repeated)known=true;
    }
    return AlterEgo::AchievementPresentation::ResolvedObjectiveState(def,ResolvedAchievementProgress(frame,id),complete,known);
}
static void RenderAchievementStepMark(AchievementPresentation::BitState state){
    using namespace AchievementPresentation;
    const float h=ImGui::GetTextLineHeight();
    const auto p=ImGui::GetCursorScreenPos();
    auto* draw=ImGui::GetWindowDrawList();
    const ImVec2 center(p.x+h*.5f,p.y+h*.5f);
    if(state==BitState::Complete)CompletionTheme::DrawCompleteMark(draw,center,true,h*.28f);
    else if(state==BitState::Unknown)
        draw->AddText(ImVec2(p.x+h*.25f,p.y),CompletionTheme::kUnknownText,"?");
    else {
        const float r=h*.24f;
        draw->AddRect(ImVec2(center.x-r,center.y-r),ImVec2(center.x+r,center.y+r),CompletionTheme::kMetaText,1.f);
    }
    ImGui::Dummy(ImVec2(h,h));
    ImGui::SameLine(0.f,4.f);
}
// Count-only achievements expose a total, not named objectives. Draw
// interchangeable count marks (not identities), bounded for large counters.
static void RenderAchievementCounter(const AchDef& def,const AchievementPresentation::Progress& p,int maximum){
    using namespace AchievementPresentation;
    const auto count=ObjectiveCount(def,p,maximum);
    if(!count){ImGui::TextDisabled("Objective progress unverified");return;}
    ImGui::TextDisabled("Objectives: %d / %d",*count,maximum);
    if(maximum>50)return;
    const float h=ImGui::GetTextLineHeight(),pitch=h+4.f;
    const int columns=std::max(1,static_cast<int>(ImGui::GetContentRegionAvail().x/pitch));
    auto* draw=ImGui::GetWindowDrawList();
    const auto start=ImGui::GetCursorScreenPos();
    for(int i=0;i<maximum;++i){
        const ImVec2 center(start.x+(i%columns)*pitch+h*.5f,start.y+(i/columns)*pitch+h*.5f);
        if(i<*count)CompletionTheme::DrawCompleteMark(draw,center,true,h*.28f);
        else {
            const float r=h*.24f;
            draw->AddRect(ImVec2(center.x-r,center.y-r),ImVec2(center.x+r,center.y+r),CompletionTheme::kMetaText,1.f);
        }
    }
    ImGui::Dummy(ImVec2(std::min(columns,maximum)*pitch,((maximum+columns-1)/columns)*pitch));
}
static bool AchievementDetailDisclosure(const char* id,const std::string& label,bool defaultOpen=false){
    auto* storage=ImGui::GetStateStorage();
    const auto key=ImGui::GetID(id);
    bool open=storage->GetBool(key,defaultOpen);
    if(UI::DisclosureHeading(id,open,label.c_str())){
        open=!open;storage->SetBool(key,open);
    }
    return open;
}
void RenderAchievementObjective(const Context& view,const AchFrame& frame,const AchDef& def,size_t ordinal,bool compact,VisibleItemDemand& itemDemand){
    using namespace AlterEgo;
    using namespace AchievementPresentation;
    const auto state=AchievementObjectiveState(frame,def,ordinal);
    if(compact&&!view.state.showCompletedSteps&&state==BitState::Complete)return;
    const auto& bit=def.bits[ordinal];
    const auto objective=ResolveObjective(bit,ordinal,[&](ObjectiveKind kind,uint32_t id)->std::string{
        if(kind==ObjectiveKind::Item)return AchievementCachedItemName(id);
        if(kind==ObjectiveKind::Skin){const auto skin=Skinventory::SkinCache::GetSkin(id);return skin?skin->name:std::string{};}
        if(kind==ObjectiveKind::Miniature){const auto it=view.miniNames.find(id);return it==view.miniNames.end()?std::string{}:it->second.name;}
        return {};
    },[&](const std::string& label){return FindAchIdByName(frame,label,def.name);});
    const bool complete=state==BitState::Complete;
    ImGui::PushID(static_cast<int>(ordinal));
    RenderAchievementStepMark(state);
    const auto name=TooltipCore::StripGW2Markup(objective.label);
    const auto color=CompletionTheme::TextColor(complete);
    const auto item=objective.kind==ObjectiveKind::Item&&objective.id?GW2API::GetItemInfo(objective.id):nullptr;
    const auto skin=objective.kind==ObjectiveKind::Skin&&objective.id?Skinventory::SkinCache::GetSkin(objective.id):std::optional<Skinventory::SkinInfo>{};
    if(!compact){
        if(item)AchievementInlineArtwork(objective.id,item->icon_url);
        else if(skin)AchievementInlineArtwork(ArtworkRequest::SkinKey(objective.id),skin->icon_url);
        else if(objective.kind==ObjectiveKind::Miniature&&objective.id){
            const auto it=view.miniNames.find(objective.id);
            if(it!=view.miniNames.end())AchievementInlineArtwork(ArtworkRequest::MiniatureKey(objective.id),it->second.icon);
        }
    }
    const bool navigate=objective.id&&(objective.kind==ObjectiveKind::Achievement||
        (objective.kind==ObjectiveKind::Skin&&skin.has_value())||objective.kind==ObjectiveKind::Item);
    const std::string& label=name;
    ImGui::PushStyleColor(ImGuiCol_Text,complete?color:state==BitState::Unknown?ImGui::ColorConvertU32ToFloat4(CompletionTheme::kUnknownText):!compact&&item?GetRarityColor(item->rarity):color);
    if(navigate){
        if(ImGui::Selectable((label+"###objective").c_str())){
            if(objective.kind==ObjectiveKind::Achievement)RequestAchievementNavigation(objective.id);
            else if(objective.kind==ObjectiveKind::Skin)view.openSkin(objective.id);
            else view.openInventory(objective.id);
        }
    }else ImGui::TextWrapped("%s",label.c_str());
    ImGui::PopStyleColor();
    if(objective.kind==ObjectiveKind::Item)
        itemDemand.Observe(objective.id,ImGui::IsItemVisible(),static_cast<bool>(item));
    if(ImGui::IsItemHovered()){
        if(item)RenderItemDefinitionTooltip(*item);
        else if(state==BitState::Unknown)UI::Hint("Individual objective completion is not reported.");
        else if(navigate)UI::Hint(objective.kind==ObjectiveKind::Achievement?"Open matching achievement":objective.kind==ObjectiveKind::Skin?"Open in Skins":"Find in Inventory");
        else if(compact&&!name.empty())UI::Hint("Right-click to copy name");
    }
    UI::EntityContext("##objective_actions",[&]{
        if(objective.kind==ObjectiveKind::Item&&objective.id)AchievementItemActions(view,objective.id,objective.entityName);
        else if(objective.kind==ObjectiveKind::Skin&&objective.id){
            ReferenceEntityActions(objective.entityName,LINK_SKIN,objective.id);ReferenceWikiSearchAction(objective.entityName);
        }else if(objective.kind==ObjectiveKind::Recipe&&objective.id){
            ReferenceEntityActions(objective.entityName,LINK_RECIPE,objective.id);
        }else if(objective.kind==ObjectiveKind::Achievement)AchievementReferenceActions(bit.text);
        else {CopyNameMenuItem(objective.entityName.empty()?bit.text:objective.entityName);ReferenceWikiSearchAction(objective.entityName.empty()?bit.text:objective.entityName);}
        // Use real objective text or a known entity name, never a synthetic step/ID label.
        ReferenceGuildJenSearchAction(TooltipCore::StripGW2Markup(objective.entityName.empty()?bit.text:objective.entityName));
    });
    if(!compact&&objective.kind==ObjectiveKind::Item&&objective.id&&!complete){
        const auto stock=NativeAccounts::LooseCount(objective.id,view.account());
        if(stock>0)ImGui::TextDisabled("    %lld in verified loose stock; collection credit is separate",(long long)stock);
    }
    ImGui::PopID();
}
static bool RenderAchievementHeader(const Context& view,const AchDef& def,uint32_t achId,
    const AchievementPresentation::Progress& progress,int max,bool expanded,bool canExpand,bool pinned,bool showPinButton,float rowH){
    const bool done=progress.done.value_or(false);
    const auto count=AchievementPresentation::ObjectiveCount(def,progress,max);
    const int current=count.value_or(0);
    const bool inProgress=!done&&current>0&&max>0;
    // Format and measure metadata once before creating the shared row.
    char ap[16]{},progBuf[32]{};
    if(def.total_ap>0)snprintf(ap,sizeof(ap),"%d AP",def.total_ap);
    if(max>0){
        if(count)snprintf(progBuf,sizeof(progBuf),"%d / %d",*count,max);
        else snprintf(progBuf,sizeof(progBuf),"? / %d",max);
    }
    const auto pillSize=*ap?UI::TextBadgeSize(ap,ImVec2(5.f,1.5f),16.f):ImVec2(0,0);
    const auto badgeSize=*progBuf?UI::TextBadgeSize(progBuf,ImVec2(5.f,1.5f),16.f):ImVec2(0,0);
    const float availRowW=std::max(1.f,ImGui::GetContentRegionAvail().x);
    const float rightReserve=(showPinButton?22.f:0.f)+8.f;
    const auto layout=UI::MeasureRowBadges(availRowW,rowH,34.f,rightReserve,
        std::max(48.f,ImGui::GetFontSize()*3.f),pillSize,badgeSize,showPinButton?20.f:0.f,4.f,6.f);
    rowH=layout.height;
    ImDrawList* dl=ImGui::GetWindowDrawList();
    ImVec2 cmin=ImGui::GetCursorScreenPos();
    ImVec2 cmax(cmin.x+availRowW,cmin.y+rowH);

    // Shared quiet completion theme. Gold still identifies pinned state
    // through the independent pin action; done no longer adds green outlines.
    AlterEgo::CompletionTheme::DrawRow(dl, cmin, cmax, done);
    AlterEgo::CompletionTheme::DrawCompleteMark(
        dl, ImVec2(cmin.x + 10.0f, cmin.y + layout.titleHeight * 0.5f), done);

    // Main row hit area excludes the pin button.
    ImGui::InvisibleButton("##achrow", ImVec2(ImMax(1.f,availRowW - rightReserve), rowH));
    bool rowHovered = ImGui::IsItemHovered();
    bool rowClicked = ImGui::IsItemClicked();

    // Hover does not draw a gold outline; borders mean completed only.

    AchievementNameContextMenu(def.name);

 
    // Title + AP pill + progress badge — drawn on top of the row
    float padX = 10.0f;
    const float midY=cmin.y+layout.titleHeight*.5f;

    // Right-side elements (progress badge + AP pill, right-to-left)
    float rightX = cmax.x - rightReserve;

    if (*ap) {
        const float pillW=std::min(pillSize.x,std::max(0.f,rightX-cmin.x-8.f));
        const float pillH=pillSize.y;
        ImVec2 pMin(rightX-pillW,cmin.y+layout.firstBadgeY-pillH*.5f);
        ImVec2 pMax(rightX, pMin.y + pillH);
        ImU32 pBg, pBorder, pText;
        if (done) {
            pBg = IM_COL32(35, 37, 41, 190); pBorder = IM_COL32(89, 93, 96, 140);
            pText = AlterEgo::CompletionTheme::kCompleteText;
        } else {
            pBg = IM_COL32(54, 38, 14, 200); pBorder = IM_COL32(200, 160, 90, 200);
            pText = IM_COL32(232, 196, 122, 255);
        }
        dl->AddRectFilled(pMin, pMax, pBg, 3.0f);
        dl->AddRect(pMin, pMax, pBorder, 3.0f, 0, 1.0f);
        UI::DrawBoundedRowLabel(dl,ImVec2(pMin.x+5.f,pMin.y),ImVec2(pMax.x-5.f,pMax.y),pText,ap);
        rightX=layout.separate?cmax.x-rightReserve:pMin.x-6.f;
    }

    if (*progBuf) {
        const float bdW=std::min(badgeSize.x,std::max(0.f,rightX-cmin.x-8.f));
        const float bdH=badgeSize.y;
        ImVec2 bMin(rightX-bdW,cmin.y+layout.secondBadgeY-bdH*.5f);
        ImVec2 bMax(rightX, bMin.y + bdH);
        ImU32 bBg, bBorder, bText;
        if (done) {
            bBg = IM_COL32(35, 37, 41, 190); bBorder = IM_COL32(89, 93, 96, 140);
            bText = AlterEgo::CompletionTheme::kCompleteText;
        } else {
            bBg = IM_COL32(0, 0, 0, 110); bBorder = IM_COL32(160, 145, 110, 170);
            bText = IM_COL32(220, 210, 180, 240);
        }
        dl->AddRectFilled(bMin, bMax, bBg, 3.0f);
        dl->AddRect(bMin, bMax, bBorder, 3.0f, 0, 1.0f);
        UI::DrawBoundedRowLabel(dl,ImVec2(bMin.x+5.f,bMin.y),ImVec2(bMax.x-5.f,bMax.y),bText,progBuf);
    }

    // The title conveys remaining work; pin state is shown by the
    // independent gold pin button, not by overriding completion colors.
    // Always reserve the status-mark gutter. Text positions must not shift.
    if(canExpand) AlterEgo::UI::DrawDisclosureChevron(dl,ImVec2(cmin.x+24.f,midY),expanded,
        AlterEgo::CompletionTheme::Text(done));
    float titleX = cmin.x + padX + 24.0f;
    float titleEndX=cmin.x+layout.titleRight-8.f;
    const ImU32 titleCol = AlterEgo::CompletionTheme::Text(done);
    const auto displayName=AlterEgo::AchievementNames::DisplayName(achId,def.name);
    UI::DrawBoundedRowLabel(dl,ImVec2(titleX,cmin.y-1.f),
        ImVec2(titleEndX,cmin.y+layout.titleHeight-1.f),titleCol,displayName);

    // Gold only for genuinely partial progress; a full green strip on every
    // completed row would overpower the few remaining achievements.
    if (inProgress && current<max) {
        const float frac = ImMin(1.0f, (float)current / (float)max);
        const float stripY = cmax.y - 4.0f;
        const ImVec2 stripMin(cmin.x + 4.0f, stripY);
        const ImVec2 stripMax(cmax.x - 4.0f, stripY + 2.0f);
        dl->AddRectFilled(stripMin, stripMax,
            AlterEgo::CompletionTheme::kProgressTrack, 1.0f);
        dl->AddRectFilled(stripMin,
            ImVec2(stripMin.x + (stripMax.x - stripMin.x) * frac, stripMax.y),
            AlterEgo::CompletionTheme::kInProgressGold, 1.0f);
    }

    // Hover tooltip with requirement text (so the row stays one line)
    if (rowHovered) {
        std::string cleanReq = TooltipCore::StripGW2Markup(def.requirement);
        const auto description=TooltipCore::StripGW2Markup(def.description);
        if(!description.empty()&&description!=cleanReq){
            if(!cleanReq.empty())cleanReq+="\n";
            cleanReq+=description;
        }
        if(layout.below){
            if(*ap){if(!cleanReq.empty())cleanReq+="\n";cleanReq+=ap;}
            if(*progBuf){if(!cleanReq.empty())cleanReq+="\n";cleanReq+=progBuf;}
        }
        AlterEgo::UI::DetailTooltip(displayName.c_str(),cleanReq.c_str());
    }

    // Position the pin button
    float btnX = cmax.x - 4.0f;
    if (showPinButton) {
        float pinW = 20.0f, pinH = 20.0f;
        btnX -= pinW;
        ImGui::SetCursorScreenPos(ImVec2(btnX, midY - pinH * 0.5f));
        if(AlterEgo::UI::PinButton("##pinbtn",pinned,"Pin to tracker","Unpin from tracker",pinH))
            view.togglePin(achId);
    }

    // Restore cursor to below the row
    ImGui::SetCursorScreenPos(ImVec2(cmin.x, cmax.y + 2.0f));
    return canExpand&&rowClicked;

}
static void RenderMissingDefinition(const std::string& name,uint32_t id){
    const auto status=AchievementDefinitions::Inspect({id},std::time(nullptr));
    ImGui::TextColored(ImVec4(0.6f,0.6f,0.6f,1.0f),"%s (%s)",name.c_str(),
        status.queued?"loading...":status.failed?"definition unavailable":"definition not retrieved");
}
void RenderAchEntry(const Context& view,const AchFrame& frame,uint32_t achId, bool showPinButton,VisibleItemDemand& itemDemand) {
    auto defIt = frame.catalog->defs.find(achId);
    auto progIt = (*frame.progress).find(achId);

    // Missing data is not proof of an active request.
    if (defIt == frame.catalog->defs.end()) {
        const auto nameIt = frame.catalog->names.find(achId);
        const auto name=AlterEgo::AchievementNames::DisplayName(achId,
            nameIt==frame.catalog->names.end()?std::string{}:nameIt->second);
        RenderMissingDefinition(name,achId);
        ImGui::PushID(static_cast<int>(achId));
        if(nameIt!=frame.catalog->names.end())AchievementNameContextMenu(nameIt->second);
        ImGui::PopID();
        return;
    }

    const AchDef& def = *defIt->second;
    const auto evidence=ResolvedAchievementProgress(frame,achId);
    const bool done=evidence.done.value_or(false);
    int max = def.max_count > 0 ? def.max_count : ((progIt != (*frame.progress).end()) ? progIt->second.max : 0);

    ImGui::PushID((int)achId);

    const bool hasBits = !def.bits.empty();
    bool expanded = view.state.expandedInList.count(achId) > 0;
    bool pinned = view.isPinned(achId);
     if(RenderAchievementHeader(view,def,achId,evidence,max,expanded,true,pinned,showPinButton,30.f)){
        expanded=!expanded;
        if(expanded)view.state.expandedInList.insert(achId);
        else view.state.expandedInList.erase(achId);
    }
    const auto displayName=AlterEgo::AchievementNames::DisplayName(achId,def.name);

    // Details are opt-in and use existing wrapped text, metadata colors,
    // entity context actions and guarded navigation; compact rows stay compact.
    if(expanded){
        ImGui::Indent(16.f);
        const auto description=TooltipCore::StripGW2Markup(def.description);
        const auto requirement=TooltipCore::StripGW2Markup(def.requirement);
        AchievementInlineArtwork(AlterEgo::ArtworkRequest::AchievementKey(achId),def.icon_url);
        const auto& summary=done&&!description.empty()?description:!requirement.empty()?requirement:description;
        if(!hasBits&&max==1){
            const auto count=AchievementPresentation::ObjectiveCount(def,evidence,max);
            RenderAchievementStepMark(!count?AchievementPresentation::BitState::Unknown:
                *count==1?AchievementPresentation::BitState::Complete:AchievementPresentation::BitState::Incomplete);
        }
        ImGui::TextWrapped("%s",summary.empty()?displayName.c_str():summary.c_str());
        using namespace AlterEgo;
         if(evidence.unlocked&&!*evidence.unlocked){
            ImGui::TextColored(UI::TooltipTitle,"Locked");
            if(def.locked_text&&!def.locked_text->empty())ImGui::TextWrapped("%s",TooltipCore::StripGW2Markup(*def.locked_text).c_str());
        }else if(def.locked_text&&!def.locked_text->empty()&&!evidence.unlocked){
            ImGui::TextDisabled("Unlock condition");
            ImGui::TextWrapped("%s",TooltipCore::StripGW2Markup(*def.locked_text).c_str());
        }
        if(!def.prerequisites.empty()){
            ImGui::TextDisabled("Prerequisites");
            int ordinal=0;
            for(auto prerequisite:def.prerequisites){
                ImGui::PushID(ordinal++);
                const auto named=frame.catalog->names.find(prerequisite);
                const auto name=AchievementNames::DisplayName(prerequisite,named==frame.catalog->names.end()?std::string{}:named->second);
                const auto p=ResolvedAchievementProgress(frame,prerequisite);
                const bool complete=p.done.value_or(false);
                RenderAchievementStepMark(AchievementPresentation::ObjectiveState(complete,p.done.has_value()));
                const std::string label=name+"###prerequisite";
                ImGui::PushStyleColor(ImGuiCol_Text,CompletionTheme::TextColor(complete));
                if(ImGui::Selectable(label.c_str()))RequestAchievementNavigation(prerequisite);
                ImGui::PopStyleColor();
                AchievementNameContextMenu(named==frame.catalog->names.end()?std::string{}:named->second);
                ImGui::PopID();
            }
        }
        const auto points=AchievementPresentation::Calculate(def,evidence);
        if(points.applicable&&points.total&&*points.total>0){
            if(points.earned&&points.remaining){
                ImGui::TextColored(UI::SuccessText,"%lld AP earned",(long long)*points.earned);
                UI::SameLineIfActionFits("AP remaining");
                ImGui::TextColored(*points.remaining?UI::TooltipTitle:UI::TooltipBody,"%lld AP remaining",(long long)*points.remaining);
            }else ImGui::TextDisabled("AP earned / remaining unverified");
        }
        if(!hasBits&&max>1)RenderAchievementCounter(def,evidence,max);
        if(hasBits){
            using namespace AchievementPresentation;
            const auto visibility=VisibleObjectives(def);
            size_t completed=0,unknown=0;
            for(size_t i=0;i<def.bits.size();++i){
                if(!visibility.Includes(def.bits[i]))continue;
                const auto state=AchievementObjectiveState(frame,def,i);
                completed+=state==BitState::Complete;
                unknown+=state==BitState::Unknown;
            }
            const size_t incomplete=visibility.count-completed-unknown;
            // Finished or optional objectives are still inspectable; only
            // positively incomplete rows are described as remaining work.
            if(done){
                const std::string label=completed==visibility.count?"Objectives (all completed)":
                    "Objectives ("+std::to_string(completed)+"/"+std::to_string(visibility.count)+" verified complete)";
                if(AchievementDetailDisclosure("##finished_objectives",label)){
                    ImGui::Indent(12.f);
                    for(size_t i=0;i<def.bits.size();++i)
                        if(visibility.Includes(def.bits[i]))RenderAchievementObjective(view,frame,def,i,false,itemDemand);
                    ImGui::Unindent(12.f);
                }
            }else{
                if(incomplete){
                    ImGui::TextColored(UI::SectionGold,"Remaining objectives (%zu)",incomplete);
                    for(size_t i=0;i<def.bits.size();++i)
                        if(visibility.Includes(def.bits[i])&&AchievementObjectiveState(frame,def,i)==BitState::Incomplete)
                            RenderAchievementObjective(view,frame,def,i,false,itemDemand);
                }
                if(unknown){
                    ImGui::TextColored(UI::WarningText,"Unverified objectives (%zu)",unknown);
                    for(size_t i=0;i<def.bits.size();++i)
                        if(visibility.Includes(def.bits[i])&&AchievementObjectiveState(frame,def,i)==BitState::Unknown)
                            RenderAchievementObjective(view,frame,def,i,false,itemDemand);
                }
                if(completed&&AchievementDetailDisclosure("##completed_objectives","Completed objectives ("+std::to_string(completed)+")")){
                    ImGui::Indent(12.f);
                    for(size_t i=0;i<def.bits.size();++i)
                        if(visibility.Includes(def.bits[i])&&AchievementObjectiveState(frame,def,i)==BitState::Complete)
                            RenderAchievementObjective(view,frame,def,i,false,itemDemand);
                    ImGui::Unindent(12.f);
                }
            }
        }
        if(def.tiers&&def.tiers->size()>1){
            using namespace AchievementPresentation;
            const auto reached=std::count_if(def.tiers->begin(),def.tiers->end(),[&](const auto& t){
                return TierState(def,evidence,t.count)==BitState::Complete;
            });
            const auto unknownTiers=std::count_if(def.tiers->begin(),def.tiers->end(),[&](const auto& t){
                return TierState(def,evidence,t.count)==BitState::Unknown;
            });
            if(!done&&!unknownTiers){
                const auto next=std::find_if(def.tiers->begin(),def.tiers->end(),[&](const auto& t){
                    return TierState(def,evidence,t.count)==BitState::Incomplete;
                });
                if(next!=def.tiers->end())
                    ImGui::TextColored(UI::SectionGold,"Next tier: %d objectives - %d AP",next->count,next->points);
            }
            const std::string label=unknownTiers?"Achievement tiers (progress unverified)":
                "Achievement tiers ("+std::to_string(reached)+"/"+std::to_string(def.tiers->size())+")";
            if(AchievementDetailDisclosure("##tiers",label)){
                ImGui::Indent(12.f);
                int tierNumber=0;
                for(const auto& tier:*def.tiers){
                    const auto state=TierState(def,evidence,tier.count);
                    RenderAchievementStepMark(state);
                    ImGui::TextColored(state==BitState::Unknown?UI::WarningText:CompletionTheme::TextColor(state==BitState::Complete),"Tier %d: %d objectives - %d AP",++tierNumber,tier.count,tier.points);
                }
                ImGui::Unindent(12.f);
            }
        }
        if(AchievementDefinitions::HasFlag(def,"Repeatable")){
            ImGui::TextDisabled("Repeatable");
            if(evidence.repeated)ImGui::Text("Repetitions: %d",*evidence.repeated);
            if(def.point_cap&&*def.point_cap>=0)ImGui::Text("Point cap: %d AP",*def.point_cap);
        }
        if(def.rewards&&!def.rewards->empty()){
            ImGui::TextColored(UI::SectionGold,"Rewards");
            int ordinal=0;
            for(const auto& reward:*def.rewards){
                ImGui::PushID(ordinal++);
                std::string label=reward.type;
                if(reward.type=="Item"&&reward.id){
                    auto item=GW2API::GetItemInfo(*reward.id);
                    const auto name=AchievementCachedItemName(*reward.id);
                    if(item)AchievementInlineArtwork(*reward.id,item->icon_url);
                    label=name.empty()?"Item #"+std::to_string(*reward.id):name;
                    if(reward.count)label+=" x"+std::to_string(*reward.count);
                    ImGui::TextColored(item?GetRarityColor(item->rarity):UI::TooltipBody,"%s",label.c_str());
                    itemDemand.Observe(*reward.id,ImGui::IsItemVisible(),static_cast<bool>(item));
                    if(item&&ImGui::IsItemHovered())RenderItemDefinitionTooltip(*item);
                    UI::EntityContext("##reward",[&]{AchievementItemActions(view,*reward.id,name);});
                }else{
                    if(reward.type=="Mastery")label="Mastery Point";
                    std::string rewardName;
                    if(reward.type=="Title"&&reward.id){
                        const auto it=view.titleNames.find(*reward.id);
                        if(it!=view.titleNames.end())rewardName=it->second.name;
                    }
                    if(reward.region&&!reward.region->empty())label+=" ("+*reward.region+")";
                    if(!rewardName.empty())label+=": "+rewardName;
                    else if(reward.id)label+=" #"+std::to_string(*reward.id);
                    if(reward.count)label+=" x"+std::to_string(*reward.count);
                    ImGui::TextWrapped("%s",label.c_str());
                    if(!rewardName.empty())UI::EntityContext("##reward_title",[&]{CopyNameMenuItem(rewardName);ReferenceWikiSearchAction(rewardName);});
                }
                ImGui::PopID();
            }
        }
        ImGui::Unindent(16.f);
    }

    // Scroll-to target: if this achievement is the navigation target, scroll here
    if (view.state.navigateToId == achId) {
        ImGui::SetScrollHereY(0.3f);
        view.state.navigateToId = 0;
    }

    ImGui::PopID();
    ImGui::Spacing();
}


bool MatchesFilters(unsigned filters,const AchFrame& frame,uint32_t id){
    const auto d=frame.catalog->defs.find(id);
    const auto p=ResolvedAchievementProgress(frame,id);
    return AlterEgo::AchievementPresentation::Matches(filters,
        d==frame.catalog->defs.end()?nullptr:d->second.get(),p,p.done.value_or(false),p.done.has_value());
}

void RenderBrowser(const Context& view,const AchFrame& frame,uint64_t visit){
    VisibleItemDemand itemDemand;
    // Search mode — cached results to avoid iterating 8000+ names every frame
    const auto achievementSearchWords=AlterEgo::Search::Words(view.state.search);
    bool searchActive = !achievementSearchWords.empty();
    if (searchActive) {
        std::string query=AlterEgo::Search::Lower(view.state.search);

        if (!view.nameIndexReady) {
            if (view.nameIndexFetching) RenderSpinner("Loading search index...");
            else ImGui::TextDisabled("Achievement names unavailable. Retry from the Achievements menu.");
            return;
        }

        // Refresh local search results when names or category visibility change.
        static uint64_t s_achSearchCatalogGen = 0, s_achSearchGroupsGen = 0,s_achSearchProgressGen=0;
        static unsigned s_achSearchFilters=0;
        static uint64_t lastSearchVisit=0;
        static std::string s_achSearchCache;
        static std::vector<uint32_t> s_achSearchResults;
        static bool s_achSearchTruncated = false;

        {
            if (lastSearchVisit!=visit || s_achSearchCache != query || s_achSearchCatalogGen != frame.catalogRevision ||
                s_achSearchGroupsGen != frame.groupsRevision||s_achSearchFilters!=view.state.detailFilters||
                (view.state.detailFilters&&s_achSearchProgressGen!=frame.progressRevision)) {
            lastSearchVisit=visit;s_achSearchFilters=view.state.detailFilters;s_achSearchProgressGen=frame.progressRevision;
            s_achSearchCache = query;
            s_achSearchCatalogGen = frame.catalogRevision;
            s_achSearchGroupsGen = frame.groupsRevision;
            auto ranked=RankAchievementSearch(frame,achievementSearchWords,50,[&](uint32_t id){
                return MatchesFilters(view.state.detailFilters,frame,id);
            });
            s_achSearchResults=std::move(ranked.ids);
            s_achSearchTruncated=ranked.truncated;
            }
        }

        if(view.state.detailFilters)ImGui::TextDisabled("Filtered results (known data only)");
        AlterEgo::UI::BeginChild("AchSearchResults", ImVec2(0, 0), true);
        for (uint32_t id : s_achSearchResults) {
            // Show category hint
            auto catIt = frame.groups->idToCategory.find(id);
            if (catIt != frame.groups->idToCategory.end()) {
                auto catDefIt = frame.groups->categories.find(catIt->second);
                if (catDefIt != frame.groups->categories.end()) {
                    ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "[%s]", catDefIt->second.name.c_str());
                    ImGui::SameLine();
                }
            }

            // If we have the full def, render it
            if (frame.catalog->defs.count(id)) {
                AlterEgo::AchievementView::RenderAchEntry(view,frame,id,true,itemDemand);
            } else {
                auto nameIt = frame.catalog->names.find(id);
                const auto name=AlterEgo::AchievementNames::DisplayName(id,nameIt!=frame.catalog->names.end()?nameIt->second:std::string{});
                ImGui::Text("%s",name.c_str());
                ImGui::PushID((int)id);
                if(nameIt!=frame.catalog->names.end())AchievementNameContextMenu(nameIt->second);
                ImGui::SameLine(ImGui::GetContentRegionAvail().x - 30.0f);
                bool pinned = view.isPinned(id);
                if (pinned) {
                    if (RenderActionButton("Unpin")) view.togglePin(id);
                } else {
                    if (RenderActionButton("Pin")) view.togglePin(id);
                }
                ImGui::PopID();
                ImGui::Spacing();
            }
        }
        if (s_achSearchTruncated) {
            ImGui::TextColored(ImVec4(0.6f, 0.6f, 0.6f, 1.0f), "... and more (refine your search)");
        }
        if (s_achSearchResults.empty()) {
            ImGui::TextColored(ImVec4(0.6f, 0.6f, 0.6f, 1.0f), "No results");
        }
        ImGui::EndChild();
        GW2API::FetchMissingItemDetailsAsync(itemDemand.Ids());
        return;
    }

    // Main layout: left tree + splitter + right list
    const AlterEgo::UI::SplitPanel split(view.state.treeWidth,220.f);
    float availHeight=split.height;

    // Left panel: Group/Category tree
    AlterEgo::UI::BeginChild("AchTree", ImVec2(split.left, availHeight), true);

    if (view.state.restoreScroll) {
        ImGui::SetScrollY(view.state.treeScrollY);
    }
    {

        using CatStats=CategoryStats;
        static BrowserTreeProjection tree;
        tree.Update(frame,visit,view.state.hideCompletedCats);
        const auto setGroupOpen=[](const std::string& id,bool open){
            ImGui::GetStateStorage()->SetInt(ImGui::GetID(id.c_str()),open?1:0);
        };

        // Both native tree nodes and native selectables retain their hit targets.
        // The bounded label reserves the right edge for the same count column.
        auto drawCountRow = [&](ImVec2 min, ImVec2 max, const std::string& name,
                                CatStats st, bool selected, ImVec4 textCol) {
            std::string count;
            if (st.total > 0) {
                count = (st.hasAny ? std::to_string(st.done) : "?") +
                        "/" + std::to_string(st.total);
            }
            const bool complete = st.hasAny && st.total > 0 && st.done == st.total;
            const ImU32 countCol = complete ? AlterEgo::CompletionTheme::kMetaText
                                   : selected ? IM_COL32(232, 196, 122, 230)
                                              : IM_COL32(140, 132, 110, 220);
            if (ImGui::IsItemVisible() &&
                AlterEgo::UI::DrawBoundedRowLabel(ImGui::GetWindowDrawList(), min, max,
                    ImGui::ColorConvertFloat4ToU32(textCol), name, count, countCol) &&
                ImGui::IsItemHovered())
                AlterEgo::UI::Hint(name.c_str());
        };

        auto renderGroupRow = [&](const std::string& id, const std::string& name, CatStats st) {
            const auto origin = ImGui::GetCursorScreenPos();
            const float right = origin.x + ImGui::GetContentRegionAvail().x - 6.0f;
            const bool complete = st.hasAny && st.total > 0 && st.done == st.total;
            const ImVec4 textCol = complete ? AlterEgo::CompletionTheme::TextColor(true)
                                           : AlterEgo::CompletionTheme::TextColor(false);
            // Native arrow, keyboard navigation and stable tree ID; only the
            // bounded text is custom drawn (before any children are submitted).
            auto* storage=ImGui::GetStateStorage();
            const auto nodeId=ImGui::GetID(id.c_str());
            ImGui::PushStyleColor(ImGuiCol_Text, textCol);
            const bool open = AlterEgo::UI::ChevronTreeNode(id.c_str(),"",ImGuiTreeNodeFlags_SpanAvailWidth);
            ImGui::PopStyleColor();
            drawCountRow(ImVec2(origin.x + ImGui::GetTreeNodeToLabelSpacing(), origin.y),
                         ImVec2(right, ImGui::GetItemRectMax().y), name, st, false, textCol);
            const std::string popupId="##achievement_group_expansion/"+id;
            AlterEgo::UI::ExpansionItemContext(popupId.c_str(),false,true,[&](bool value){
                storage->SetInt(nodeId,value?1:0);
            });
            return open;
        };

        // Render a category row with selection background and the shared count column
        auto renderCatRow = [&](const AchCategoryDef* cat, const std::string& groupId,
                                bool isSelected) -> bool {
            CatStats st = tree.Stats(cat->id);
            bool complete = (st.done == st.total && st.total > 0 && st.hasAny);

            ImGui::PushID((int)cat->id);
            ImDrawList* dl = ImGui::GetWindowDrawList();
            ImVec2 startPos = ImGui::GetCursorScreenPos();
            float availW = ImGui::GetContentRegionAvail().x;
            float rowH = ImGui::GetTextLineHeight() + 4.0f;

            // Active background; keep the label clear of decorative bars.
            if (isSelected) {
                ImVec2 bgMin = startPos;
                ImVec2 bgMax(startPos.x + availW, startPos.y + rowH);
                dl->AddRectFilled(bgMin, bgMax, IM_COL32(80, 64, 28, 70), 2.0f);
            }

            ImVec4 textCol = complete
                ? AlterEgo::CompletionTheme::TextColor(true)
                : isSelected ? ImVec4(0.95f, 0.85f, 0.55f, 1.0f)
                             : AlterEgo::CompletionTheme::TextColor(false);
            // Keep the original native selectable identity and geometry;
            // suppress its unbounded text in favor of the shared label renderer.
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0, 0, 0, 0));
            ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0, 0, 0, 0));
            ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(1, 1, 1, 0.04f));
            bool clicked = ImGui::Selectable(cat->name.c_str(), isSelected, 0, ImVec2(availW, 0));
            ImGui::PopStyleColor(3);
            AchievementNameContextMenu(cat->name);

            drawCountRow(startPos, ImVec2(startPos.x + availW - 6.0f,
                         startPos.y + ImGui::GetTextLineHeight()),
                         cat->name, st, isSelected, textCol);

            if (clicked && view.state.selectedCatId != cat->id) {
                view.selectCategory(cat->id,groupId);
            }
            ImGui::PopID();
            return true;
        };

        // Active event — shown at top of tree when a bonus event or festival is active
        if (!frame.activeMain.empty() || !frame.activeEvent.empty()) {
            static const std::string kEventGroupId = "__active_event__";
            bool forceOpenEvent = view.state.restoreScroll && (view.state.selectedGroupId == kEventGroupId);
            if (forceOpenEvent) ImGui::SetNextItemOpen(true);
            else if (!view.state.restoreScroll) ImGui::SetNextItemOpen(true, ImGuiCond_Once);

            std::string eventLabel = frame.activeEvent.empty() ? "Current Event" : frame.activeEvent;
            if (renderGroupRow(eventLabel, eventLabel, tree.eventStats)) {
                if (frame.activeMain.empty()) {
                    // Recognised event with no tracked achievement category (e.g. a
                    // pure reward-boost event, or one whose category isn't live yet).
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.6f, 0.6f, 0.6f, 1.0f));
                    ImGui::TextWrapped("Bonus rewards event - no tracked achievements.");
                    ImGui::PopStyleColor();
                }
                for(auto catId:tree.activeMain)
                    renderCatRow(&frame.groups->categories.at(catId),kEventGroupId,view.state.selectedCatId==catId);
                ImGui::TreePop();
            }
        }

        for(const auto& row:tree.groups){
            const auto& group=frame.groups->groups[row.index];
            const bool forceOpen=view.state.restoreScroll&&(group.id==view.state.selectedGroupId);
            if(forceOpen)ImGui::SetNextItemOpen(true);
            if(renderGroupRow(group.id,group.name,row.stats)){
                for(auto catId:row.categories)
                    renderCatRow(&frame.groups->categories.at(catId),group.id,view.state.selectedCatId==catId);
                ImGui::TreePop();
            }
        }
        int bulk=-1;
        AlterEgo::UI::ExpansionWindowContext("##achievement_tree_expansion",true,[&](bool value){bulk=value?1:0;});
        if(bulk>=0){
            if(!frame.activeMain.empty()||!frame.activeEvent.empty())
                setGroupOpen(frame.activeEvent.empty()?"Current Event":frame.activeEvent,bulk!=0);
            for(const auto& row:tree.groups)setGroupOpen(frame.groups->groups[row.index].id,bulk!=0);
        }
    }
    view.state.treeScrollY = ImGui::GetScrollY();
    ImGui::EndChild();

    if(split.Divider("##achtree_splitter",view.state.treeWidth))view.savePreferences();

    // Right panel: split into category list (top) + pinned section (bottom)
    AlterEgo::UI::BeginChild("##AchRight", ImVec2(0, availHeight), false);
    {
        float rightWidth = ImGui::GetContentRegionAvail().x;
        bool hasPinned = !frame.pinned.empty();
        float splitterH = hasPinned ? 6.0f : 0.0f;

        float innerAvail = ImGui::GetContentRegionAvail().y;
        float spacing = ImGui::GetStyle().ItemSpacing.y;
        // Reuse the split helper on the vertical axis. A transient font or
        // viewport change must not overwrite the saved preferred split.
        const float minPinned=std::max(60.f,ImGui::GetTextLineHeightWithSpacing()+spacing+
            UI::TextRowHeight(30.f,std::max(20.f,ImGui::GetTextLineHeight()+3.f),4.f));
        const float minTop=std::max(100.f,3.f*ImGui::GetTextLineHeightWithSpacing()+minPinned);
        const auto fitPinned=[&](float preferred){
            return UI::FitSplitWidth(preferred,innerAvail,splitterH+2*spacing,minPinned,minTop);
        };
        const float pinnedHeight=hasPinned?fitPinned(view.state.pinnedHeight):0.f;
        float topHeight=hasPinned?std::max(1.f,innerAvail-pinnedHeight-splitterH-2*spacing):innerAvail;

        // Top: Fixed category heading + scrollable list
        float catHeaderH = 0.0f;
        {
            if (view.state.selectedCatId > 0) {
                auto catIt = frame.groups->categories.find(view.state.selectedCatId);
                if (catIt != frame.groups->categories.end()) {
                    float startY = ImGui::GetCursorPosY();
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextColored(ImVec4(0.9f, 0.75f, 0.25f, 1.0f), "%s", catIt->second.name.c_str());
                    ImGui::PushID("category_header_actions");
                    AchievementNameContextMenu(catIt->second.name);
                    ImGui::PopID();

                    // Hide Complete chip — focuses the list on remaining work
                    {
                        bool active = view.state.hideCompletedCats;
                        const char* filterLabel = active ? "Show Complete##list" : "Hide Complete##list";
                        const float filterWidth = ImGui::CalcTextSize(filterLabel).x
                            + ImGui::GetStyle().FramePadding.x * 2.0f + 4.0f;
                        ImGui::SameLine(ImGui::GetContentRegionMax().x - filterWidth - 6.0f);
                        if (RenderActionButton(filterLabel)) {
                            view.state.hideCompletedCats = !view.state.hideCompletedCats;
                            view.savePreferences();
                        }
                    }

                    if (!catIt->second.description.empty()) {
                        std::string cleanDesc = TooltipCore::StripGW2Markup(catIt->second.description);
                        ImGui::TextColored(ImVec4(0.6f, 0.6f, 0.6f, 1.0f), "%s", cleanDesc.c_str());
                    }
                    // Recompute selected-category AP totals only on snapshot/selection changes.
                    static uint32_t lastCategory=0;
                    static uint64_t lastCatalog=0,lastProgress=0,lastGroups=0,lastCategoryVisit=0;
                    static AlterEgo::AchievementPresentation::CategoryPoints summary;
                    if(lastCategoryVisit!=visit||lastCategory!=view.state.selectedCatId||lastCatalog!=frame.catalogRevision||
                       lastProgress!=frame.progressRevision||lastGroups!=frame.groupsRevision){
                        lastCategoryVisit=visit;lastCategory=view.state.selectedCatId;lastCatalog=frame.catalogRevision;
                        lastProgress=frame.progressRevision;lastGroups=frame.groupsRevision;
                        summary={};
                        for(auto id:catIt->second.achievements){
                            const auto def=frame.catalog->defs.find(id);
                            summary.Add(def==frame.catalog->defs.end()?nullptr:def->second.get(),VerifiedAchievementDetails(frame,id));
                        }
                    }
                    if(summary.total>0||summary.unknown){
                        if(summary.unknown)ImGui::TextDisabled("Known remaining AP: %lld  (%zu unresolved)",(long long)summary.remaining,summary.unknown);
                        else ImGui::TextDisabled("Remaining AP: %lld / %lld",(long long)summary.remaining,(long long)summary.total);
                        if(ImGui::IsItemHovered())AlterEgo::UI::Hint("Definition-based lifetime AP for this category. Unresolved and daily/weekly/monthly entries are excluded; this is not a guarantee of availability.");
                    }
                    if(view.state.detailFilters)ImGui::TextDisabled("Filtered results (known data only)");
                    ImGui::Separator();
                    catHeaderH = ImGui::GetCursorPosY() - startY;
                }
            }
        }

        AlterEgo::UI::BeginChild("AchList", ImVec2(rightWidth, std::max(1.f,topHeight-catHeaderH)), true);
        if (view.state.restoreScroll) {
            ImGui::SetScrollY(view.state.listScrollY);
            view.state.restoreScroll = false;
        }
        {

            if (view.state.selectedCatId > 0) {
                auto catIt = frame.groups->categories.find(view.state.selectedCatId);
                if (catIt != frame.groups->categories.end()) {
                    if (view.categoryFetching) {
                        RenderSpinner("Loading...", ImVec4(1.0f, 0.85f, 0.0f, 1.0f));
                    }

                    static CategoryMembershipProjection membership;
                    membership.Update(frame,visit,view.state.selectedCatId,view.state.hideCompletedCats,
                        view.state.detailFilters,MatchesFilters);
                    const auto visibleAchievements=membership.ids.size();
                    for(auto achId:membership.ids)
                        AlterEgo::AchievementView::RenderAchEntry(view,frame,achId,true,itemDemand);
                    if(visibleAchievements==0&&view.state.detailFilters)ImGui::TextDisabled("No matching achievements.");
                    else if (view.state.hideCompletedCats && visibleAchievements == 0)
                        ImGui::TextDisabled("All achievements in this category completed.");
                }
            } else {
                ImGui::TextColored(ImVec4(0.6f, 0.6f, 0.6f, 1.0f), "Select a category from the left panel");
            }
        }
        view.state.listScrollY = ImGui::GetScrollY();
        ImGui::EndChild();

        // Horizontal splitter + Pinned section
        if (hasPinned) {
            // Draggable horizontal splitter
            {
                ImVec2 pos = ImGui::GetCursorScreenPos();
                ImGui::InvisibleButton("##achpinned_splitter", ImVec2(rightWidth, splitterH));
                bool hovered = ImGui::IsItemHovered();
                bool active = ImGui::IsItemActive();
                if (hovered || active)
                    ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
                if (active) {
                    float delta = ImGui::GetIO().MouseDelta.y;
                    if (delta != 0.0f) {
                        view.state.pinnedHeight=fitPinned(pinnedHeight-delta);
                    }
                }
                if (ImGui::IsItemDeactivated()) {
                    view.savePreferences();
                }
                ImU32 lineCol = (hovered || active)
                    ? IM_COL32(180, 160, 80, 180)
                    : IM_COL32(80, 75, 60, 100);
                float cy = pos.y + splitterH * 0.5f;
                ImGui::GetWindowDrawList()->AddLine(
                    ImVec2(pos.x, cy), ImVec2(pos.x + rightWidth, cy), lineCol, 2.0f);
            }

            // Bottom: Fixed pinned heading + scrollable pinned list
            float pinnedHeaderH = 0.0f;
            {
                float startY = ImGui::GetCursorPosY();
                ImGui::TextColored(ImVec4(0.9f, 0.75f, 0.25f, 1.0f), "Pinned (%d)", (int)frame.pinned.size());
                ImGui::Separator();
                pinnedHeaderH = ImGui::GetCursorPosY() - startY;
            }
            AlterEgo::UI::BeginChild("AchPinned", ImVec2(rightWidth, std::max(1.f,pinnedHeight-pinnedHeaderH)), true);
            {
                int pinnedCount = (int)frame.pinned.size();
                int moveFrom = -1, moveTo = -1;
                for (int idx = 0; idx < pinnedCount; idx++) {
                    uint32_t id = frame.pinned[idx];
                    ImGui::PushID(idx + 90000);

                    // Up/down arrow buttons (drawn triangles)
                    float btnSize = ImGui::GetFrameHeight();
                    ImVec4 dimCol(0.5f, 0.5f, 0.5f, 0.3f);

                    // Up button
                    bool canUp = idx > 0;
                    if (!canUp) ImGui::PushStyleColor(ImGuiCol_Text, dimCol);
                    if (ImGui::InvisibleButton("##up", ImVec2(btnSize, btnSize)) && canUp) {
                        moveFrom = idx; moveTo = idx - 1;
                    }
                    {
                        ImVec2 rmin = ImGui::GetItemRectMin();
                        ImVec2 rmax = ImGui::GetItemRectMax();
                        float cx = (rmin.x + rmax.x) * 0.5f;
                        float cy = (rmin.y + rmax.y) * 0.5f;
                        float hs = btnSize * 0.25f;
                        ImU32 col = canUp ? (ImGui::IsItemHovered() ? IM_COL32(255, 230, 120, 255) : IM_COL32(180, 165, 100, 255))
                                          : IM_COL32(128, 128, 128, 80);
                        ImGui::GetWindowDrawList()->AddTriangleFilled(
                            ImVec2(cx, cy - hs), ImVec2(cx - hs, cy + hs), ImVec2(cx + hs, cy + hs), col);
                    }
                    if (!canUp) ImGui::PopStyleColor();

                    ImGui::SameLine(0, 1);

                    // Down button
                    bool canDown = idx < pinnedCount - 1;
                    if (!canDown) ImGui::PushStyleColor(ImGuiCol_Text, dimCol);
                    if (ImGui::InvisibleButton("##dn", ImVec2(btnSize, btnSize)) && canDown) {
                        moveFrom = idx; moveTo = idx + 1;
                    }
                    {
                        ImVec2 rmin = ImGui::GetItemRectMin();
                        ImVec2 rmax = ImGui::GetItemRectMax();
                        float cx = (rmin.x + rmax.x) * 0.5f;
                        float cy = (rmin.y + rmax.y) * 0.5f;
                        float hs = btnSize * 0.25f;
                        ImU32 col = canDown ? (ImGui::IsItemHovered() ? IM_COL32(255, 230, 120, 255) : IM_COL32(180, 165, 100, 255))
                                            : IM_COL32(128, 128, 128, 80);
                        ImGui::GetWindowDrawList()->AddTriangleFilled(
                            ImVec2(cx, cy + hs), ImVec2(cx - hs, cy - hs), ImVec2(cx + hs, cy - hs), col);
                    }
                    if (!canDown) ImGui::PopStyleColor();

                    ImGui::SameLine(0, 4);

                    AlterEgo::AchievementView::RenderAchEntry(view,frame,id,true,itemDemand);

                    ImGui::PopID();
                }
                // Apply move after loop
                if (moveFrom >= 0 && moveTo >= 0 && moveFrom != moveTo) {
                    view.movePin(frame.pinned[moveFrom],frame.pinned[moveTo]);
                }
            }
            ImGui::EndChild();
        }
    }
    ImGui::EndChild(); // ##AchRight
    GW2API::FetchMissingItemDetailsAsync(itemDemand.Ids());
}


// =========================================================================
// Achievement Tracker — Popout Window
// =========================================================================

// Cached display data for the popout — rebuilt only when inputs change
struct PopoutAchDisplay {
    uint32_t achId = 0;
    std::string name;
    std::string requirement;
    std::string loadingName;
    bool hasDef = false;
    bool done = false;
    bool hasBits = false;
    int current = 0;
    int max = 0;
    AlterEgo::AchievementDefinitions::Ptr definition;
};

static std::vector<PopoutAchDisplay> s_popoutCache;
static std::vector<uint32_t> s_popoutLastPinned;
static uint64_t s_popoutLastProgressGen = 0, s_popoutLastCatalogGen = 0;
static bool s_popoutCacheDirty = true;



static void RebuildPopoutCache(const AchFrame& frame) {
    // Keep immutable definition references; the shared visible-row helper resolves metadata.
    s_popoutCache.clear();
    s_popoutCache.reserve(frame.pinned.size());

    for (uint32_t achId : frame.pinned) {
        PopoutAchDisplay disp;
        disp.achId = achId;

        auto defIt = frame.catalog->defs.find(achId);
        auto progIt = (*frame.progress).find(achId);

        const auto evidence=ResolvedAchievementProgress(frame,achId);
        disp.done=evidence.done.value_or(false);
        disp.current=evidence.current.value_or(0);

        if (defIt != frame.catalog->defs.end()) {
            const AchDef& def = *defIt->second;
            disp.hasDef = true;
            disp.name = def.name;
            disp.requirement = TooltipCore::StripGW2Markup(def.requirement);
            disp.max = def.max_count > 0 ? def.max_count : ((progIt != (*frame.progress).end()) ? progIt->second.max : 0);
            disp.hasBits = (!def.bits.empty()||disp.max>0) && !disp.done;

            disp.definition=defIt->second;
        } else {
            disp.hasDef = false;
            auto nameIt = frame.catalog->names.find(achId);
            disp.loadingName = (nameIt != frame.catalog->names.end()) ? nameIt->second : "";
        }

        s_popoutCache.push_back(std::move(disp));
    }

    s_popoutLastPinned = frame.pinned;
    s_popoutLastProgressGen = frame.progressRevision;
    s_popoutLastCatalogGen = frame.catalogRevision;
    s_popoutCacheDirty = false;
}

void RenderPopout(const Context& view,const AchFrame& frame){
    VisibleItemDemand itemDemand;
    if (s_popoutCacheDirty || frame.pinned != s_popoutLastPinned ||
        frame.progressRevision != s_popoutLastProgressGen || s_popoutLastCatalogGen != frame.catalogRevision) {
        RebuildPopoutCache(frame);
    }

    const auto display=ImGui::GetIO().DisplaySize;
    const float maxWidth=std::max(1.f,std::min(display.x-24.f,std::max(500.f,ImGui::GetFontSize()*500.f/13.f)));
    const float maxHeight=std::max(1.f,std::min(display.y-24.f,800.f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(std::min(250.f,maxWidth),std::min(100.f,maxHeight)),
        ImVec2(maxWidth,maxHeight));
    const bool rendered=AlterEgo::UI::BeginWindow("Achievement Tracker", &view.state.popoutVisible,
                     ImGuiWindowFlags_NoCollapse);
    const bool demand=rendered&&view.state.popoutVisible&&!frame.pinned.empty();
    view.popoutDemand(demand);
    if (rendered) {

        // Toolbar
        ImGui::Checkbox("Show completed steps", &view.state.showCompletedSteps);
        UI::SameLineIfActionFits("Refresh");
        if (view.progressFetching) {
            RenderSpinner("", ImVec4(0.95f, 0.85f, 0.55f, 1.0f));
        } else {
            if(RenderChipButton("Refresh##pop", false))view.refreshPinned();
            if(ImGui::IsItemHovered()&&view.inspectProgress){
                const auto now=static_cast<int64_t>(std::time(nullptr));
                const auto scope=view.inspectProgress(now);
                const auto definitions=AchievementDefinitions::Inspect(frame.pinned,now);
                RefreshUI::SummaryTooltip("Achievement progress",{
                    RefreshStatus::ScopeRow("Account progress",scope,now),
                    RefreshStatus::ScopeActivityRow("Retrieval",scope,now),
                    RefreshStatus::GroupRow("Pinned definitions",definitions,now),
                    RefreshStatus::AggregateActivityRow("Definition retrieval",definitions,now)});
            }
        }
        ImGui::Separator();

        if (s_popoutCache.empty()) {
            ImGui::TextColored(ImVec4(0.6f, 0.6f, 0.6f, 1.0f), "No pinned achievements");
            UI::WrappedColoredText(ImVec4(0.5f, 0.5f, 0.5f, 1.0f),"Pin achievements from the Achievements tab");
        }

        // Render from cache — no lock needed. Tighten vertical gap between rows.
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,
            ImVec2(ImGui::GetStyle().ItemSpacing.x, 2.0f));
        for (int idx = 0; idx < (int)s_popoutCache.size(); idx++) {
            const auto& disp = s_popoutCache[idx];
            ImGui::PushID(static_cast<int>(disp.achId));
            ImGui::BeginGroup();

            if (disp.hasDef) {
                bool expanded=view.state.expandedInPopout[disp.achId];
                if(RenderAchievementHeader(view,*disp.definition,disp.achId,ResolvedAchievementProgress(frame,disp.achId),disp.max,
                    expanded,disp.hasBits,true,true,28.f)){
                    view.state.expandedInPopout[disp.achId]=!expanded;
                    view.savePreferences();
                }

                if(disp.hasBits&&disp.definition&&view.state.expandedInPopout[disp.achId]){
                    ImGui::Indent(12.f);
                    if(disp.definition->bits.empty())
                        RenderAchievementCounter(*disp.definition,ResolvedAchievementProgress(frame,disp.achId),disp.max);
                    else {
                        const auto visibility=AchievementPresentation::VisibleObjectives(*disp.definition);
                        for(size_t i=0;i<disp.definition->bits.size();++i)
                            if(visibility.Includes(disp.definition->bits[i]))
                                AlterEgo::AchievementView::RenderAchievementObjective(view,frame,*disp.definition,i,true,itemDemand);
                    }
                    ImGui::Unindent(12.f);
                }
            } else {
                RenderMissingDefinition(AchievementNames::DisplayName(disp.achId,disp.loadingName),disp.achId);
                if(!disp.loadingName.empty())AchievementNameContextMenu(disp.loadingName);
            }
            ImGui::EndGroup();

            ImGui::PopID();
        }
        ImGui::PopStyleVar();
    }
    ImGui::End();
    GW2API::FetchMissingItemDetailsAsync(itemDemand.Ids());
}
void RenderStatusRow(AchievementRuntime::Coordinator& coordinator,const State& state,std::string (*accountProvider)()) {
    namespace R=AlterEgo::RefreshStatus;
    namespace U=AlterEgo::RefreshUI;
    const auto now=static_cast<int64_t>(std::time(nullptr));
    const auto resetEpoch=std::chrono::duration_cast<std::chrono::seconds>(CalcLastDailyReset(std::chrono::system_clock::now()).time_since_epoch()).count();
    const auto status=coordinator.ReadStatus(accountProvider(),now,resetEpoch);
    R::Aggregate required;required.Add(status.account,now);
    auto primary=required.Status();
    if(primary==R::Kind::Ready&&std::chrono::steady_clock::now()<status.successUntil)primary=R::Kind::Complete;
    const auto kind=R::IndependentActivity(primary,status.names.phase==R::Phase::Working||status.groups.phase==R::Phase::Working||
        status.eventWorking,status.definitionsWorking||status.pinnedDefinitionsPending);
    const auto label=R::ActivityLabel(kind,now,required.retryAt);
    const auto activityProvider=[&]{
        auto rows=R::ActivityRows(required,now,kind==R::Kind::Ready);
        rows.push_back(R::ScopeActivityRow("Account progress",status.account,now));
        rows.push_back(R::ScopeActivityRow("Name index",status.names,now));
        rows.push_back(R::ScopeActivityRow("Group/category catalog",status.groups,now));
        rows.push_back(R::AggregateActivityRow("Selected category definitions",coordinator.InspectDefinitions(state.selectedCatId,now),now));
        rows.push_back(R::AggregateActivityRow("Pinned definitions",coordinator.InspectDefinitions(0,now,true),now));
        rows.push_back(R::ScopeActivityRow("Wiki special event",status.event,now));
        return rows;
    };
    const auto freshnessProvider=[&]{
        R::DisplayRows rows{R::ScopeRow("Achievement progress",status.account,now),R::ScopeRow("Verified name index",status.names,now),
            R::ScopeRow("Achievement categories",status.groups,now),R::ScopeRow("Wiki special event",status.event,now)};
        if(status.groupsAvailable&&!status.groups.success)rows.push_back({"Category coverage","Partial or unverified",R::Tone::Warning});
        rows.push_back(R::GroupRow("Selected category definitions",coordinator.InspectDefinitions(state.selectedCatId,now),now));
        rows.push_back(R::GroupRow("Pinned definitions",coordinator.InspectDefinitions(0,now,true),now));
        return rows;
    };
    if(U::Row("achievements",required,"achievement progress",U::StatusState(kind),{},false,nullptr,label.c_str(),false,now,
        nullptr,nullptr,nullptr,false,nullptr,{},U::LazyRows::From(freshnessProvider),U::LazyRows::From(activityProvider))){
        coordinator.ManualRefresh(accountProvider,state.selectedCatId);
    }
}


}
