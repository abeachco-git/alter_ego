#include "AchievementView.h"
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
#include "CompletionTheme.h"
#include "CatalogPresentation.h"
#include "ArtworkRequest.h"
#include "TooltipCore.h"
#include "imgui_internal.h"
#include <cstdio>
#include <algorithm>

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


bool MatchesFilters(unsigned filters,const AchFrame& frame,uint32_t id){
    const auto d=frame.catalog->defs.find(id);
    const auto p=frame.progress->find(id);
    return AlterEgo::AchievementPresentation::Matches(filters,
        d==frame.catalog->defs.end()?nullptr:d->second.get(),VerifiedAchievementDetails(frame,id),
        p!=frame.progress->end()&&p->second.done,p!=frame.progress->end());
}

void RenderBrowser(const Context& view,const AchFrame& frame,uint64_t visit){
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
            s_achSearchResults.clear();
            s_achSearchTruncated = false;

            for (const auto& [id, name] : frame.catalog->names) {
                if (AlterEgo::AchievementNames::SearchableName(name) && AlterEgo::Search::Matches(name,achievementSearchWords)) {
                    // Skip achievements from hidden groups (e.g. Character Adventure Guide)
                    auto catIt = frame.groups->idToCategory.find(id);
                    if (catIt != frame.groups->idToCategory.end() && frame.groups->hiddenCats.count(catIt->second)) continue;
                    if(!MatchesFilters(view.state.detailFilters,frame,id))continue;
                    s_achSearchResults.push_back(id);
                    if (s_achSearchResults.size() >= 50) {
                        s_achSearchTruncated = true;
                        break;
                    }
                }
            }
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
                AlterEgo::AchievementView::RenderAchEntry(view,frame,id,true);
            } else {
                auto nameIt = frame.catalog->names.find(id);
                const auto name=AlterEgo::AchievementNames::DisplayName(id,nameIt!=frame.catalog->names.end()?nameIt->second:std::string{});
                ImGui::Text("%s",name.c_str());
                ImGui::SameLine(ImGui::GetContentRegionAvail().x - 30.0f);
                ImGui::PushID((int)id);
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

        // Compute (done, total, hasAny) for a category — cached per progress generation
        struct CatStats { int done; int total; bool hasAny; };
        static std::unordered_map<uint32_t, CatStats> s_catStats;
        static uint64_t s_catStatsGen = (uint64_t)-1, s_catGroupsGen = (uint64_t)-1;
        if (s_catStatsGen != frame.progressRevision || s_catGroupsGen != frame.groupsRevision) {
            s_catStats.clear();
            s_catStatsGen = frame.progressRevision;
            s_catGroupsGen = frame.groupsRevision;
        }
        auto getCatStats = [&](uint32_t catId) -> CatStats {
            auto it = s_catStats.find(catId);
            if (it != s_catStats.end()) return it->second;
            CatStats st{0, 0, false};
            auto catIt = frame.groups->categories.find(catId);
            if (catIt != frame.groups->categories.end()) {
                st.total = (int)catIt->second.achievements.size();
                for (uint32_t aid : catIt->second.achievements) {
                    auto pit = (*frame.progress).find(aid);
                    if (pit != (*frame.progress).end()) {
                        st.hasAny = true;
                        if (pit->second.done) st.done++;
                    }
                }
            }
            s_catStats[catId] = st;
            return st;
        };

        // Hide fully completed categories only when every achievement's
        // completion is known. Unknown/partially loaded categories stay visible.
        auto hideCompletedCategory = [&](uint32_t catId) {
            if (!view.state.hideCompletedCats) return false;
            const CatStats stats = getCatStats(catId);
            return stats.total > 0 && stats.done == stats.total;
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
            ImGui::PushStyleColor(ImGuiCol_Text, textCol);
            const bool open = ImGui::TreeNodeEx(id.c_str(), ImGuiTreeNodeFlags_SpanAvailWidth, "%s", "");
            ImGui::PopStyleColor();
            drawCountRow(ImVec2(origin.x + ImGui::GetTreeNodeToLabelSpacing(), origin.y),
                         ImVec2(right, ImGui::GetItemRectMax().y), name, st, false, textCol);
            return open;
        };

        // Render a category row with selection background and the shared count column
        auto renderCatRow = [&](const AchCategoryDef* cat, const std::string& groupId,
                                bool isSelected) -> bool {
            CatStats st = getCatStats(cat->id);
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
            CatStats eventStats{0, 0, false};
            for (uint32_t catId : frame.activeMain) {
                auto it = frame.groups->categories.find(catId);
                if (it == frame.groups->categories.end() || it->second.name.empty() ||
                    hideCompletedCategory(catId)) continue;
                const CatStats st = getCatStats(catId);
                eventStats.done += st.done;
                eventStats.total += st.total;
                eventStats.hasAny = eventStats.hasAny || st.hasAny;
            }
            if (renderGroupRow(eventLabel, eventLabel, eventStats)) {
                if (frame.activeMain.empty()) {
                    // Recognised event with no tracked achievement category (e.g. a
                    // pure reward-boost event, or one whose category isn't live yet).
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.6f, 0.6f, 0.6f, 1.0f));
                    ImGui::TextWrapped("Bonus rewards event - no tracked achievements.");
                    ImGui::PopStyleColor();
                }
                for (uint32_t catId : frame.activeMain) {
                    auto it = frame.groups->categories.find(catId);
                    if (it == frame.groups->categories.end() || it->second.name.empty() ||
                        hideCompletedCategory(catId)) continue;
                    renderCatRow(&it->second, kEventGroupId, view.state.selectedCatId == catId);
                }
                ImGui::TreePop();
            }
        }

        // Build set of active daily cat IDs for quick lookup
        std::unordered_set<uint32_t> activeDailySet(frame.activeDaily.begin(), frame.activeDaily.end());

        for (const auto& group : frame.groups->groups) {
            if (group.name.empty()) continue;
            if (group.name == "Character Adventure Guide") continue;

            bool isDaily = (group.name == "Daily");

            // Sort categories by order, skipping hidden categories — and aggregate group stats
            std::vector<const AchCategoryDef*> sortedCats;
            int grpDone = 0, grpTotal = 0;
            bool grpHasAny = false;
            for (uint32_t catId : group.categories) {
                if (frame.groups->hiddenCats.count(catId)) continue;
                auto it = frame.groups->categories.find(catId);
                if (it != frame.groups->categories.end() && !it->second.name.empty() &&
                    !hideCompletedCategory(catId)) {
                    sortedCats.push_back(&it->second);
                    CatStats st = getCatStats(catId);
                    grpDone += st.done; grpTotal += st.total;
                    if (st.hasAny) grpHasAny = true;
                }
            }
            // A group with no remaining categories is not useful while the
            // filter is enabled. Keep Daily active-event categories in mind.
            bool hasVisibleActiveDaily = false;
            if (isDaily) {
                for (uint32_t activeId : frame.activeDaily) {
                    auto activeIt = frame.groups->categories.find(activeId);
                    if (activeIt != frame.groups->categories.end() &&
                        !activeIt->second.name.empty() &&
                        !hideCompletedCategory(activeId)) {
                        hasVisibleActiveDaily = true;
                        break;
                    }
                }
            }
            if (view.state.hideCompletedCats && sortedCats.empty() && !hasVisibleActiveDaily)
                continue;

            std::sort(sortedCats.begin(), sortedCats.end(),
                [](const AchCategoryDef* a, const AchCategoryDef* b) { return a->order < b->order; });

            // Auto-open the saved group using its stable native tree ID.
            bool forceOpen = view.state.restoreScroll && (group.id == view.state.selectedGroupId);
            if (forceOpen) ImGui::SetNextItemOpen(true);
            const bool groupOpen = renderGroupRow(group.id, group.name, {grpDone, grpTotal, grpHasAny});
            if (groupOpen) {
                // For Daily group: show active event dailies first
                if (isDaily && !frame.activeDaily.empty()) {
                    for (uint32_t catId : frame.activeDaily) {
                        auto it = frame.groups->categories.find(catId);
                        if (it == frame.groups->categories.end() || it->second.name.empty() ||
                            hideCompletedCategory(catId)) continue;
                        renderCatRow(&it->second, group.id, view.state.selectedCatId == catId);
                    }
                }

                for (const auto* cat : sortedCats) {
                    if (isDaily && activeDailySet.count(cat->id)) continue;
                    renderCatRow(cat, group.id, view.state.selectedCatId == cat->id);
                }
                ImGui::TreePop();
            }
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

        // Clamp pinned height
        if (hasPinned) {
            float minPinned = 60.0f;
            float maxPinned = availHeight - 100.0f;
            view.state.pinnedHeight = (view.state.pinnedHeight < minPinned) ? minPinned : (view.state.pinnedHeight > maxPinned) ? maxPinned : view.state.pinnedHeight;
        }

        float innerAvail = ImGui::GetContentRegionAvail().y;
        float spacing = ImGui::GetStyle().ItemSpacing.y;
        float topHeight = hasPinned ? (innerAvail - view.state.pinnedHeight - splitterH - 2 * spacing) : innerAvail;

        // Top: Fixed category heading + scrollable list
        float catHeaderH = 0.0f;
        {
            if (view.state.selectedCatId > 0) {
                auto catIt = frame.groups->categories.find(view.state.selectedCatId);
                if (catIt != frame.groups->categories.end()) {
                    float startY = ImGui::GetCursorPosY();
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextColored(ImVec4(0.9f, 0.75f, 0.25f, 1.0f), "%s", catIt->second.name.c_str());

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

        AlterEgo::UI::BeginChild("AchList", ImVec2(rightWidth, topHeight - catHeaderH), true);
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

                    int visibleAchievements = 0;
                    for (uint32_t achId : catIt->second.achievements) {
                        if (view.state.hideCompletedCats) {
                            auto pit = (*frame.progress).find(achId);
                            if (pit != (*frame.progress).end() && pit->second.done) continue;
                        }
                        if(!MatchesFilters(view.state.detailFilters,frame,achId))continue;
                        ++visibleAchievements;
                        AlterEgo::AchievementView::RenderAchEntry(view,frame,achId,true);
                    }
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
                        view.state.pinnedHeight -= delta;
                        float minPinned = 60.0f;
                        float maxPinned = availHeight - 100.0f;
                        view.state.pinnedHeight = (view.state.pinnedHeight < minPinned) ? minPinned : (view.state.pinnedHeight > maxPinned) ? maxPinned : view.state.pinnedHeight;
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
            AlterEgo::UI::BeginChild("AchPinned", ImVec2(rightWidth, view.state.pinnedHeight - pinnedHeaderH), true);
            {
                int pinnedCount = (int)frame.pinned.size();
                int moveFrom = -1, moveTo = -1;
                for (int idx = 0; idx < pinnedCount; idx++) {
                    uint32_t id = frame.pinned[idx];
                    ImGui::PushID(idx + 90000);

                    // Up/down arrow buttons (drawn triangles)
                    float btnSize = ImGui::GetFrameHeight();
                    ImVec4 dimCol(0.5f, 0.5f, 0.5f, 0.3f);
                    ImVec4 normalCol(0.7f, 0.65f, 0.4f, 1.0f);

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

                    AlterEgo::AchievementView::RenderAchEntry(view,frame,id,true);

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

        disp.done = (progIt != (*frame.progress).end()) && progIt->second.done;
        disp.current = (progIt != (*frame.progress).end()) ? progIt->second.current : 0;

        if (defIt != frame.catalog->defs.end()) {
            const AchDef& def = *defIt->second;
            disp.hasDef = true;
            disp.name = def.name;
            disp.requirement = TooltipCore::StripGW2Markup(def.requirement);
            disp.max = def.max_count > 0 ? def.max_count : ((progIt != (*frame.progress).end()) ? progIt->second.max : 0);
            disp.hasBits = !def.bits.empty() && !disp.done;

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
    if (s_popoutCacheDirty || frame.pinned != s_popoutLastPinned ||
        frame.progressRevision != s_popoutLastProgressGen || s_popoutLastCatalogGen != frame.catalogRevision) {
        RebuildPopoutCache(frame);
    }

    ImGui::SetNextWindowSizeConstraints(ImVec2(250, 100), ImVec2(500, 800));
    const bool rendered=AlterEgo::UI::BeginWindow("Achievement Tracker", &view.state.popoutVisible,
                     ImGuiWindowFlags_NoCollapse);
    const bool demand=rendered&&view.state.popoutVisible&&!frame.pinned.empty();
    view.popoutDemand(demand);
    if (rendered) {

        // Toolbar
        ImGui::Checkbox("Show completed steps", &view.state.showCompletedSteps);
        ImGui::SameLine();
        if (view.progressFetching) {
            RenderSpinner("", ImVec4(0.95f, 0.85f, 0.55f, 1.0f));
        } else if (RenderChipButton("Refresh##pop", false)) {
            view.refreshPinned();
        }
        ImGui::Separator();

        if (s_popoutCache.empty()) {
            ImGui::TextColored(ImVec4(0.6f, 0.6f, 0.6f, 1.0f), "No pinned achievements");
            ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "Pin achievements from the Achievements tab");
        }

        // Render from cache — no lock needed. Tighten vertical gap between rows.
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,
            ImVec2(ImGui::GetStyle().ItemSpacing.x, 2.0f));
        for (int idx = 0; idx < (int)s_popoutCache.size(); idx++) {
            const auto& disp = s_popoutCache[idx];
            ImGui::PushID(idx + 80000);
            ImGui::BeginGroup();

            if (disp.hasDef) {
                // ===== Compact row (matches main list) =====
                ImDrawList* dl = ImGui::GetWindowDrawList();
                float rowH = 28.0f;
                float availRowW = ImGui::GetContentRegionAvail().x;
                ImVec2 cmin = ImGui::GetCursorScreenPos();
                ImVec2 cmax(cmin.x + availRowW, cmin.y + rowH);

                bool inProgress = !disp.done && disp.current > 0 && disp.max > 0;
                ImU32 stateCol = disp.done ? IM_COL32(111, 204, 122, 255)
                              : inProgress ? IM_COL32(244, 196, 122, 230)
                                           : IM_COL32(232, 196, 122, 230);

                ImU32 bgCol = disp.done ? IM_COL32(28, 38, 28, 60) : IM_COL32(80, 64, 28, 50);
                dl->AddRectFilled(cmin, cmax, bgCol, 3.0f);
                dl->AddRect(cmin, cmax, IM_COL32(0, 0, 0, 130), 3.0f, 0, 1.0f);
                dl->AddRectFilled(ImVec2(cmin.x, cmin.y + 3),
                                  ImVec2(cmin.x + 3, cmax.y - 3), stateCol);

                bool expanded = view.state.expandedInPopout[disp.achId];

                // Reserve right side for unpin button
                const float unpinW = 18.0f;
                float rowHitW = availRowW - unpinW - 6.0f;

                ImGui::InvisibleButton("##poprow", ImVec2(rowHitW, rowH));
                bool rowHovered = ImGui::IsItemHovered();
                bool rowClicked = ImGui::IsItemClicked();
                const auto displayName=AlterEgo::AchievementNames::DisplayName(disp.achId,disp.name);
                if(rowHovered&&disp.hasDef)AlterEgo::UI::DetailTooltip(displayName.c_str(),disp.requirement.c_str());
                AchievementNameContextMenu(disp.name);
                if (rowHovered)
                    dl->AddRect(cmin, cmax, IM_COL32(197, 161, 85, 130), 3.0f, 0, 1.0f);
                if (rowClicked && disp.hasBits) {
                    view.state.expandedInPopout[disp.achId] = !expanded;
                    view.savePreferences();
                }

                float padX = 10.0f;
                float midY = cmin.y + rowH * 0.5f;

                // Progress badge on the right (before unpin)
                float rightX = cmax.x - unpinW - 6.0f;
                if (disp.max > 1) {
                    char progBuf[24];
                    snprintf(progBuf, sizeof(progBuf), "%d / %d",
                        disp.done ? disp.max : disp.current, disp.max);
                    ImVec2 sz = ImGui::CalcTextSize(progBuf);
                    float bdW = sz.x + 10.0f;
                    float bdH = 16.0f;
                    ImVec2 bMin(rightX - bdW, midY - bdH * 0.5f);
                    ImVec2 bMax(rightX, bMin.y + bdH);
                    ImU32 bBg, bBorder, bText;
                    if (disp.done) {
                        bBg = IM_COL32(40, 60, 40, 180); bBorder = IM_COL32(120, 200, 130, 200);
                        bText = IM_COL32(160, 220, 170, 255);
                    } else {
                        bBg = IM_COL32(0, 0, 0, 110); bBorder = IM_COL32(160, 145, 110, 170);
                        bText = IM_COL32(220, 210, 180, 240);
                    }
                    dl->AddRectFilled(bMin, bMax, bBg, 3.0f);
                    dl->AddRect(bMin, bMax, bBorder, 3.0f, 0, 1.0f);
                    dl->AddText(ImVec2(bMin.x + 5.0f, bMin.y + (bdH - sz.y) * 0.5f), bText, progBuf);
                    rightX = bMin.x - 6.0f;
                }

                // Title (clipped)
                float titleX = cmin.x + padX + 4.0f;
                float titleEndX = rightX - 6.0f;
                ImU32 titleCol = disp.done
                    ? IM_COL32(150, 200, 150, 255)
                    : IM_COL32(245, 220, 150, 255);
                ImVec2 tSz = ImGui::CalcTextSize(displayName.c_str());
                dl->PushClipRect(ImVec2(titleX, cmin.y), ImVec2(titleEndX, cmax.y), true);
                dl->AddText(ImVec2(titleX, midY - tSz.y * 0.5f - 1.0f), titleCol, displayName.c_str());
                dl->PopClipRect();

                // 2px progress strip at bottom
                if (disp.max > 0) {
                    float frac = disp.done ? 1.0f : (float)disp.current / (float)disp.max;
                    float stripY = cmax.y - 4.0f;
                    ImVec2 sMin(cmin.x + 4.0f, stripY);
                    ImVec2 sMax(cmax.x - 4.0f, stripY + 2.0f);
                    dl->AddRectFilled(sMin, sMax, IM_COL32(255, 255, 255, 18), 1.0f);
                    float fillEnd = sMin.x + (sMax.x - sMin.x) * frac;
                    if (fillEnd > sMin.x)
                        dl->AddRectFilled(sMin, ImVec2(fillEnd, sMax.y), stateCol, 1.0f);
                }

                // Shared tracker pin button
                {
                    float btnH = 18.0f;
                    ImGui::SetCursorScreenPos(ImVec2(cmax.x - unpinW - 4.0f, midY - btnH * 0.5f));
                    if(AlterEgo::UI::PinButton("##popunpin",true,"Pin to tracker","Unpin from tracker",btnH))
                        view.togglePin(disp.achId);
                }

                ImGui::SetCursorScreenPos(ImVec2(cmin.x, cmax.y + 2.0f));

                if(disp.hasBits&&disp.definition&&view.state.expandedInPopout[disp.achId]){
                    ImGui::Indent(12.f);
                    for(size_t i=0;i<disp.definition->bits.size();++i)AlterEgo::AchievementView::RenderAchievementObjective(view,frame,*disp.definition,i,true);
                    ImGui::Unindent(12.f);
                }
            } else {
                if (!disp.loadingName.empty()) {
                    ImGui::Text("%s (loading...)", disp.loadingName.c_str());
                } else {
                    ImGui::Text("Achievement %u (loading...)", disp.achId);
                }
            }
            ImGui::EndGroup();

            ImGui::PopID();
        }
        ImGui::PopStyleVar();
    }
    ImGui::End();
}
}
