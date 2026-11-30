#include "AchievementView.h"
#include <windows.h>
#include "AddonShared.h"
#include "GW2API.h"
#include "IconManager.h"
#include "SkinCache.h"
#include "Commerce.h"
#include "NativeAccounts.h"
#include "AchievementCatalogCache.h"
#include "RefreshEngine.h"
#include "CompletionTheme.h"
#include "CatalogPresentation.h"
#include "ArtworkRequest.h"
#include "TooltipCore.h"
#include "imgui_internal.h"
#include <cstdio>

namespace AlterEgo::AchievementView {
AchievementPresentation::Progress VerifiedAchievementDetails(const AchFrame& frame,uint32_t id){
    using P=AlterEgo::Cache::AchievementProgress;
    AlterEgo::AchievementPresentation::Progress out;
    if(!frame.verifiedProgress)return out;
    const auto it=frame.verifiedProgress->entries.find(id);
    if(it==frame.verifiedProgress->entries.end())return out;
    const auto& p=it->second;
    out.done=p.done;
    if(p.sourceFields){
        if(*p.sourceFields&P::Current)out.current=p.current;
        if(*p.sourceFields&P::Repeated)out.repeated=p.repeated;
        if(*p.sourceFields&P::Unlocked)out.unlocked=p.unlocked;
    }
    return out;
}
static uint32_t FindAchIdByName(const AchFrame& frame,const std::string& name,const std::string& parentName = "") {
    return AlterEgo::AchievementPresentation::UniqueTextMatch(frame.catalog->reverseNames,name,parentName);
}

void AchievementNameContextMenu(const std::string& name){
    if(ImGui::BeginPopupContextItem("##ach_name_actions")){
        AchievementReferenceActions(name);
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
    if(AlterEgo::UI::MenuAction("Find in Inventory",AlterEgo::UI::MenuIcon::Search))view.openInventory(id);
}
static AlterEgo::AchievementPresentation::BitState AchievementObjectiveState(const AchFrame& frame,uint32_t id,size_t ordinal){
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
    return AlterEgo::AchievementPresentation::ObjectiveState(complete,known);
}
void RenderAchievementObjective(const Context& view,const AchFrame& frame,const AchDef& def,size_t ordinal,bool compact){
    using namespace AlterEgo;
    using namespace AchievementPresentation;
    const auto state=AchievementObjectiveState(frame,def.id,ordinal);
    if(compact&&!view.state.showCompletedSteps&&state==BitState::Complete)return;
    const auto& bit=def.bits[ordinal];
    const auto objective=ResolveObjective(bit,ordinal,[&](ObjectiveKind kind,uint32_t id)->std::string{
        if(kind==ObjectiveKind::Item)return AchievementCachedItemName(id);
        if(kind==ObjectiveKind::Skin){const auto skin=Skinventory::SkinCache::GetSkin(id);return skin?skin->name:std::string{};}
        if(kind==ObjectiveKind::Miniature){const auto it=view.miniNames.find(id);return it==view.miniNames.end()?std::string{}:it->second.name;}
        return {};
    },[&](const std::string& label){return FindAchIdByName(frame,label,def.name);});
    const bool complete=state==BitState::Complete;
    const char* marker=complete?"[x]":state==BitState::Unknown?"[?]":"[ ]";
    ImGui::PushID(static_cast<int>(ordinal));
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
    const std::string label=std::string(marker)+" "+name;
    ImGui::PushStyleColor(ImGuiCol_Text,complete?color:!compact&&item?GetRarityColor(item->rarity):color);
    if(navigate){
        if(ImGui::Selectable((label+"###objective").c_str())){
            if(objective.kind==ObjectiveKind::Achievement)RequestAchievementNavigation(objective.id);
            else if(objective.kind==ObjectiveKind::Skin)view.openSkin(objective.id);
            else view.openInventory(objective.id);
        }
    }else ImGui::TextWrapped("%s",label.c_str());
    ImGui::PopStyleColor();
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
    });
    if(!compact&&objective.kind==ObjectiveKind::Item&&objective.id&&!complete){
        const auto stock=NativeAccounts::LooseCount(objective.id,view.account());
        if(stock>0)ImGui::TextDisabled("    %lld in verified loose stock; collection credit is separate",(long long)stock);
    }
    ImGui::PopID();
}
void RenderAchEntry(const Context& view,const AchFrame& frame,uint32_t achId, bool showPinButton) {
    auto defIt = frame.catalog->defs.find(achId);
    auto progIt = (*frame.progress).find(achId);

    // Missing data is not proof of an active request.
    if (defIt == frame.catalog->defs.end()) {
        const auto nameIt = frame.catalog->names.find(achId);
        const auto name=AlterEgo::AchievementNames::DisplayName(achId,
            nameIt==frame.catalog->names.end()?std::string{}:nameIt->second);
        const auto status=AlterEgo::RefreshEngine::InspectId(AlterEgo::Cache::AchievementDefinitionWatermark,achId);
        ImGui::TextColored(ImVec4(0.6f, 0.6f, 0.6f, 1.0f), "%s (%s)",name.c_str(),
            status.pending?"loading...":status.retrySeconds>0?"definition unavailable":"definition not retrieved");
        return;
    }

    const AchDef& def = *defIt->second;
    bool done = progIt != (*frame.progress).end() && progIt->second.done;
    int current = (progIt != (*frame.progress).end()) ? progIt->second.current : 0;
    int max = def.max_count > 0 ? def.max_count : ((progIt != (*frame.progress).end()) ? progIt->second.max : 0);

    ImGui::PushID((int)achId);

    const bool hasBits = !def.bits.empty();
    bool expanded = view.state.expandedInList.count(achId) > 0;
    bool pinned = view.isPinned(achId);
    bool inProgress = !done && current > 0 && max > 0;

    // ===== Compact row =====
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float rowH = 30.0f;
    float availRowW = ImGui::GetContentRegionAvail().x;
    ImVec2 cmin = ImGui::GetCursorScreenPos();
    ImVec2 cmax(cmin.x + availRowW, cmin.y + rowH);

    // Shared quiet completion theme. Gold still identifies pinned state
    // through the independent pin action; done no longer adds green outlines.
    AlterEgo::CompletionTheme::DrawRow(dl, cmin, cmax, done);
    AlterEgo::CompletionTheme::DrawCompleteMark(
        dl, ImVec2(cmin.x + 10.0f, cmin.y + rowH * 0.5f), done);

    // Main row hit area excludes the pin button.
    const float rightReserve = (showPinButton ? 22.0f : 0.0f) + 8.0f;
    ImGui::InvisibleButton("##achrow", ImVec2(availRowW - rightReserve, rowH));
    bool rowHovered = ImGui::IsItemHovered();
    bool rowClicked = ImGui::IsItemClicked();

    // Hover does not draw a gold outline; borders mean completed only.

    AchievementNameContextMenu(def.name);

    if (rowClicked) {
        if (expanded) view.state.expandedInList.erase(achId);
        else view.state.expandedInList.insert(achId);
    }

    // Title + AP pill + progress badge — drawn on top of the row
    float padX = 10.0f;
    float midY = cmin.y + rowH * 0.5f;

    // Right-side elements (progress badge + AP pill, right-to-left)
    float rightX = cmax.x - rightReserve;

    if (def.total_ap > 0) {
        char ap[16]; snprintf(ap, sizeof(ap), "%d AP", def.total_ap);
        ImVec2 sz = ImGui::CalcTextSize(ap);
        float pillW = sz.x + 10.0f;
        float pillH = 16.0f;
        ImVec2 pMin(rightX - pillW, midY - pillH * 0.5f);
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
        dl->AddText(ImVec2(pMin.x + 5.0f, pMin.y + (pillH - sz.y) * 0.5f), pText, ap);
        rightX = pMin.x - 6.0f;
    }

    if (max > 1) {
        char progBuf[24];
        snprintf(progBuf, sizeof(progBuf), "%d / %d", done ? max : current, max);
        ImVec2 sz = ImGui::CalcTextSize(progBuf);
        float bdW = sz.x + 10.0f;
        float bdH = 16.0f;
        ImVec2 bMin(rightX - bdW, midY - bdH * 0.5f);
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
        dl->AddText(ImVec2(bMin.x + 5.0f, bMin.y + (bdH - sz.y) * 0.5f), bText, progBuf);
        rightX = bMin.x - 6.0f;
    }

    // The title conveys remaining work; pin state is shown by the
    // independent gold pin button, not by overriding completion colors.
    // Always reserve the status-mark gutter. Text positions must not shift.
    AlterEgo::UI::DrawDisclosureChevron(dl,ImVec2(cmin.x+24.f,midY),expanded,
        AlterEgo::CompletionTheme::Text(done));
    float titleX = cmin.x + padX + 24.0f;
    float titleEndX = rightX - 8.0f;
    const ImU32 titleCol = AlterEgo::CompletionTheme::Text(done);
    const auto displayName=AlterEgo::AchievementNames::DisplayName(achId,def.name);
    ImVec2 tSz = ImGui::CalcTextSize(displayName.c_str());
    dl->PushClipRect(ImVec2(titleX, cmin.y), ImVec2(titleEndX, cmax.y), true);
    dl->AddText(ImVec2(titleX, midY - tSz.y * 0.5f - 1.0f), titleCol, displayName.c_str());
    dl->PopClipRect();

    // Gold only for genuinely partial progress; a full green strip on every
    // completed row would overpower the few remaining achievements.
    if (inProgress) {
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

    // Details are opt-in and use existing wrapped text, metadata colors,
    // entity context actions and guarded navigation; compact rows stay compact.
    if(expanded){
        ImGui::Indent(16.f);
        const auto description=TooltipCore::StripGW2Markup(def.description);
        const auto requirement=TooltipCore::StripGW2Markup(def.requirement);
        AchievementInlineArtwork(AlterEgo::ArtworkRequest::AchievementKey(achId),def.icon_url);
        if(!description.empty())ImGui::TextWrapped("%s",description.c_str());
        else ImGui::TextUnformatted(displayName.c_str());
        if(!requirement.empty()&&requirement!=description)ImGui::TextWrapped("%s",requirement.c_str());
        using namespace AlterEgo;
        const auto evidence=VerifiedAchievementDetails(frame,achId);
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
                const auto p=frame.progress->find(prerequisite);
                const bool complete=p!=frame.progress->end()&&p->second.done;
                const std::string label=(complete?"[x] ":p==frame.progress->end()?"[?] ":"[ ] ")+name+"###prerequisite";
                if(ImGui::Selectable(label.c_str()))RequestAchievementNavigation(prerequisite);
                AchievementNameContextMenu(named==frame.catalog->names.end()?std::string{}:named->second);
                ImGui::PopID();
            }
        }
        if(def.tiers&&!def.tiers->empty()){
            ImGui::TextDisabled("Achievement tiers");
            const bool repeatable=AchievementDefinitions::HasFlag(def,"Repeatable");
            for(const auto& tier:*def.tiers){
                const bool completedOnce=!repeatable&&evidence.done.value_or(false);
                const bool known=completedOnce||evidence.current.has_value();
                const bool reached=completedOnce||(evidence.current&&*evidence.current>=tier.count);
                ImGui::TextColored(CompletionTheme::TextColor(reached),"%s %d  /  %d AP",reached?"[x]":known?"[ ]":"[?]",tier.count,tier.points);
            }
            const auto points=AchievementPresentation::Calculate(def,evidence);
            if(points.applicable&&points.total&&*points.total>0){
                if(points.earned&&points.remaining)
                    ImGui::TextDisabled("%lld earned  /  %lld remaining  /  %lld AP total",
                        (long long)*points.earned,(long long)*points.remaining,(long long)*points.total);
                else ImGui::TextDisabled("%lld AP total; earned/remaining unknown",(long long)*points.total);
            }
        }
        if(AchievementDefinitions::HasFlag(def,"Repeatable")){
            ImGui::TextDisabled("Repeatable");
            if(evidence.repeated)ImGui::Text("Repetitions: %d",*evidence.repeated);
            if(def.point_cap&&*def.point_cap>=0)ImGui::Text("Point cap: %d AP",*def.point_cap);
        }
        if(def.rewards&&!def.rewards->empty()){
            ImGui::TextDisabled("Rewards");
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
        if(hasBits)ImGui::TextDisabled("Objectives");
        ImGui::Unindent(16.f);
    }
    // Completion of a parent is not proof that every collection bit is done.
    if(hasBits&&expanded){
        ImGui::Indent(16.f);
        for(size_t i=0;i<def.bits.size();++i)RenderAchievementObjective(view,frame,def,i,false);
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
}
