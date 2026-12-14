#include "VaultView.h"
#include "CompletionPresentation.h"
#include "NativeProgress.h"
#include "SectionRefresh.h"
#include "VaultAssistanceUI.h"
#include "VaultObjectiveFacts.h"
#include "PublicCatalog.h"
#include "CompletionTheme.h"
#include "UIControls.h"
#include "AddonShared.h"
#include "ChatBridge.h"
#include <algorithm>
#include <cstdio>
#include <ctime>
#include <vector>
namespace AlterEgo::VaultView {
using VaultObjective=NativeProgress::Objective;
namespace SL=SectionLayout;
// Per-track accent colour for objective rows
static ImU32 VaultTrackColor(const std::string& track) {
    if (track == "PvP") return IM_COL32(204, 84, 84, 255);   // red
    if (track == "WvW") return IM_COL32(84, 135, 204, 255);  // blue
    return IM_COL32(84, 186, 84, 255);                       // PvE green
}

// Assistance is contextual and never changes completion state or starts a query.
AlterEgo::VaultAssist::Options VaultOptions(const VaultObjective& obj,bool showAssistance) {
    if (!showAssistance || !obj.metadataKnown || obj.claimed || obj.isDone()) return {};
    // Match assistance against the already resolved objective metadata.
    const auto catalog=AlterEgo::PublicCatalog::Get();
    auto it=catalog->objectives.find(obj.id);
    if(it!=catalog->objectives.end() &&
       AlterEgo::VaultAssist::Normalize(it->second.title)==AlterEgo::VaultAssist::Normalize(obj.title) &&
       AlterEgo::VaultAssist::Normalize(it->second.track)==AlterEgo::VaultAssist::Normalize(obj.track))
        return AlterEgo::VaultAssist::Match(it->second.title,it->second.track);
    return AlterEgo::VaultAssist::Match(obj.title,obj.track);
}
// All three Vault periods share the same compact row geometry. Only the
// fixed metadata and a useful title budget constrain grid column count.
struct VaultRowMetrics {
    float scale, height, tagWidth, pillWidth, progressWidth;
    bool done;
    ImVec2 tagSize,pillSize,progressSize;
    std::string pill,progress;
};
static VaultRowMetrics MeasureVaultRow(const VaultObjective& obj){
    VaultRowMetrics m{};
    m.scale=ImGui::GetFontSize()/13.f;
    m.height=std::max(26.f*m.scale,ImGui::GetTextLineHeight()+8.f*m.scale);
    m.done=obj.claimed||obj.isDone();
    if(!obj.track.empty()){
        m.tagSize=MeasureCompletionText(obj.track.c_str());
        m.tagWidth=m.tagSize.x+8.f*m.scale;
    }
    m.pill=obj.rewardKnown?"+"+std::to_string(obj.acclaim):"?";
    m.pillSize=MeasureCompletionText(m.pill.c_str());
    m.pillWidth=m.pillSize.x+10.f*m.scale;
    if(!m.done&&(obj.progress_complete>1||obj.liveOnly||!obj.progressKnown||!obj.requiredKnown)){
        m.progress=(obj.progressKnown?std::to_string(obj.progress_current):"?")+
            std::string("/")+(obj.requiredKnown?std::to_string(obj.progress_complete):"?");
        m.progressSize=MeasureCompletionText(m.progress.c_str());
        m.progressWidth=m.progressSize.x+6.f*m.scale;
    }
    return m;
}
static float VaultRowMinimum(const VaultRowMetrics& m){
    return 36.f*m.scale+m.tagWidth+m.pillWidth+m.progressWidth+100.f*m.scale;
}
// Compact single-line objective card, independent of period.
static void RenderVaultObjectiveRow(int period,const VaultObjective& obj,float width,const VaultRowMetrics& metrics) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 cmin = ImGui::GetCursorScreenPos();
    const float scale=metrics.scale,h=metrics.height;
    ImVec2 cmax(cmin.x + width, cmin.y + h);

    // Claimed rewards are complete, including in older snapshots where
    // progress is absent. Completed entries stay green like Clears.
    const bool claimed = obj.claimed;
    const bool done = metrics.done;
    AlterEgo::CompletionTheme::DrawRow(dl, cmin, cmax, done, 2.0f);
    const float midY = cmin.y + h * 0.5f;
    const float dotX = cmin.x + 10.0f*scale;
    AlterEgo::CompletionTheme::DrawCompleteMark(
        dl, ImVec2(dotX, midY), done);

    float padX = 8.0f*scale;
    // Fixed gutter for the completion check: labels do not jump.
    float tagX = cmin.x + 20.0f*scale;
    if (!obj.track.empty()) {
        const ImVec2 tagSz = metrics.tagSize;
        dl->AddText(ImVec2(tagX, midY - tagSz.y * 0.5f),
                    done ? IM_COL32(122, 146, 125, 230) : VaultTrackColor(obj.track),
                    obj.track.c_str());
        tagX += metrics.tagWidth;
    }

    // Acclaim pill (right-aligned)
    const char* pill=metrics.pill.c_str();
    const ImVec2 pillSz=metrics.pillSize;
    float pillPadX=5.0f*scale,pillPadY=2.0f*scale;
    float pillW=metrics.pillWidth;
    float pillH = pillSz.y + pillPadY * 2;
    ImVec2 pillMin(cmax.x - padX - pillW, midY - pillH * 0.5f);
    ImVec2 pillMax(pillMin.x + pillW, pillMin.y + pillH);

    ImU32 pillBg, pillBorder, pillText;
    if (claimed) {
        pillBg     = IM_COL32(35, 37, 41, 190);
        pillBorder = IM_COL32(89, 93, 96, 140);
        pillText   = AlterEgo::CompletionTheme::kCompleteText;
    } else if (done&&obj.claimKnown) {
        // earned but unclaimed — the actionable state, brightest
        pillBg     = IM_COL32(80, 60, 18, 230);
        pillBorder = IM_COL32(232, 196, 122, 255);
        pillText   = IM_COL32(245, 220, 150, 255);
    } else {
        pillBg     = IM_COL32(32, 28, 18, 200);
        pillBorder = IM_COL32(140, 116, 60, 200);
        pillText   = IM_COL32(220, 192, 122, 230);
    }
    dl->AddRectFilled(pillMin, pillMax, pillBg, 3.0f);
    dl->AddRect(pillMin, pillMax, pillBorder, 3.0f, 0, 1.0f);
    dl->AddText(ImVec2(pillMin.x + pillPadX, pillMin.y + pillPadY), pillText, pill);

    // A dimmed title means already complete; unfinished tasks remain bright.
    // The gold unclaimed AA pill above is intentionally still prominent.
    const ImU32 titleCol = AlterEgo::CompletionTheme::Text(done);

    const float titleX=tagX,titleEndX=pillMin.x-8.f*scale;
    const float titleClipEnd=titleEndX-metrics.progressWidth;
    const float line=ImGui::GetTextLineHeight();
    AlterEgo::UI::DrawEllipsizedText(dl,ImVec2(titleX,midY-line*.5f),
        ImVec2(titleClipEnd,midY+line*.5f),titleCol,obj.title);
    if(!metrics.progress.empty()){
        const auto pSz=metrics.progressSize;
        if(titleEndX-pSz.x>=titleX)
            dl->AddText(ImVec2(titleEndX-pSz.x,midY-pSz.y*.5f),IM_COL32(150,142,120,230),metrics.progress.c_str());
    }

    // Hit test (whole row) — tooltip with full title if it was truncated
    ImGui::InvisibleButton("##vobj", ImVec2(width, h));
    if (ImGui::IsItemHovered()) {
        ImGui::BeginTooltip();
        AlterEgo::UI::TooltipLine(obj.title.c_str(),AlterEgo::UI::TooltipTitle);
        if(obj.liveObserved)
            ImGui::TextDisabled("Live objective (ID %u); progress: %s; claim: %s",obj.id,
                obj.liveProgress?"Live":obj.progressKnown?"API":"unavailable",
                obj.liveClaim?"Live":obj.claimKnown?"API":"unavailable");
        else if(obj.liveOnly)ImGui::TextDisabled("Current objective observed by Live (ID %u)",obj.id);
        if(!obj.rewardKnown)ImGui::TextDisabled("Astral Acclaim reward unavailable");
        if (claimed)
            ImGui::TextColored(ImVec4(0.55f, 0.88f, 0.58f, 1.0f), "Completed - reward claimed");
        else if (done){
            if(obj.claimKnown)ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.45f, 1.0f), "Completed - reward unclaimed");
            else ImGui::TextDisabled("Completed - reward claim status unavailable");
        }else {
            ImGui::TextDisabled("%s",obj.progressKnown&&obj.requiredKnown?"Not completed":"Progress unavailable");
            if(!metrics.progress.empty())ImGui::TextDisabled("Progress: %s",metrics.progress.c_str());
        }
        const auto description=obj.metadataKnown&&obj.rewardKnown?
            AlterEgo::VaultObjectiveFacts::Description(period,obj.track,obj.title,obj.acclaim,obj.id):std::string{};
        if(!description.empty()){
            ImGui::Separator();
            AlterEgo::UI::TooltipLine(description.c_str());
        }
        ImGui::EndTooltip();
        // Hover never changes an unfinished row into a bordered cell.
    }
}

void RenderPeriod(int sectionIndex,const char* title,const char* resetLabel,
                  const NativeProgress::Period& period,std::chrono::system_clock::time_point seasonEnd,
                  bool hideComplete,bool showAssistance,const SectionLayout::Mode& layout,SectionToggle toggle)
{
    // One heading for title, reset, claimed count and Astral Acclaim.
    // Count progress by completed objectives, independent of claiming rewards.
    const auto totals=NativeProgress::SummarizeVault(period);
    const auto claimedCount=totals.claimed,completedCount=totals.completed;
    const auto earnedAA=static_cast<long long>(totals.earned),totalAA=static_cast<long long>(totals.total);
    const bool unknownReward=totals.unknownReward;
    char suffix[64], summary[96];
    snprintf(suffix, sizeof(suffix), "(%s)", resetLabel);
    if(period.objectives.empty())
        snprintf(summary,sizeof(summary),"%s",period.verifiedEmpty?"No objectives":"No current objective data");
    else if(period.membershipPartial)
        snprintf(summary,sizeof(summary),"%zu claimed (partial)   %lld known AA",
                 claimedCount,earnedAA);
    else if(unknownReward||totals.unknownClaim)
        snprintf(summary,sizeof(summary),"%zu/%zu claimed%s   %lld/%lld known AA (+ ?)",
                 claimedCount,period.objectives.size(),totals.unknownClaim?" (+ ?)":"",earnedAA,totalAA);
    else
        snprintf(summary, sizeof(summary), "%zu/%zu claimed   %lld/%lld AA",
                 claimedCount, period.objectives.size(), earnedAA, totalAA);
    // A Vault period is fully claimed only after both its objectives and
    // all available Astral Acclaim (including its meta reward) are claimed.
    const bool fullyClaimed = !unknownReward && !totals.unknownClaim && !period.membershipPartial &&
        SectionRefresh::VaultClaimed(period,sectionIndex<2) && earnedAA >= totalAA;
    if (!toggle(sectionIndex, title, suffix,
                                  summary, fullyClaimed,seasonEnd))
        return;
    if (period.objectives.empty()) {
        ImGui::TextDisabled("%s",period.verifiedEmpty?"No objectives.":"No current objective data.");
        return;
    }

    ImGui::Indent(4.0f);
    if(sectionIndex<2){
        using State=SectionRefresh::VaultChestState;
        // Daily has an independently observed individual-claim counter.
        // Do not turn a derived lower bound into a group reward claim.
        const auto lowerBound=sectionIndex==0&&!period.liveMembership?SectionRefresh::DailyClaimProgressLowerBound(period):std::nullopt;
        if(lowerBound){
            ImGui::TextDisabled("Completion chest: at least %d/%d claimed (API: %d/%d)",
                *lowerBound,period.meta_progress_complete,period.meta_progress_current,period.meta_progress_complete);
            if(*lowerBound>=period.meta_progress_complete)
                ImGui::TextDisabled("Threshold reached; group claim status awaiting API");
        }else switch(SectionRefresh::VaultChest(period)){
            case State::Claimed: ImGui::TextDisabled("Completion chest (API): claimed");break;
            case State::Available: ImGui::TextColored(ImVec4(1.f,.85f,.45f,1.f),"Completion chest (API): available to claim");break;
            case State::Incomplete: ImGui::TextDisabled("Completion chest (API): %d/%d",period.meta_progress_current,period.meta_progress_complete);break;
            case State::Unknown: ImGui::TextDisabled("Completion chest (API): status unavailable");break;
        }
    }
    // Gold while partial; no redundant bar for 0% or 100%.
    if (!period.membershipPartial && !totals.unknownProgress && completedCount > 0 &&
        completedCount < period.objectives.size()) {
        AlterEgo::CompletionTheme::RenderPartialProgress(
            static_cast<int>(completedCount), static_cast<int>(period.objectives.size()), 4.0f);
        ImGui::Spacing();
    }

    // Hide claimed objectives only; completed but unclaimed rewards remain visible.
    size_t visibleCount = 0;
    for (const auto& obj : period.objectives)
        if (!hideComplete || !obj.claimed) ++visibleCount;
    if (visibleCount == 0) {
        ImGui::TextDisabled("All objectives claimed.");
        ImGui::Unindent(4.0f);
        return;
    }

    // Two useful columns at ordinary widths, three only at generous widths.
    // Titles ellipsize instead of changing the entire period's geometry.
    const float scale=ImGui::GetFontSize()/13.f;
    const float availW=std::max(1.f,ImGui::GetContentRegionAvail().x-4.f*scale);
    const float gap=6.f*scale;
    float minimum=280.f*scale;
    std::vector<size_t> visible;
    std::vector<VaultRowMetrics> metrics;
    for(size_t i=0;i<period.objectives.size();++i){
        const auto& obj=period.objectives[i];
        if(hideComplete&&obj.claimed)continue;
        visible.push_back(i);metrics.push_back(MeasureVaultRow(obj));
        minimum=std::max(minimum,VaultRowMinimum(metrics.back()));
    }
    const int columns=SL::CompactColumns(layout,availW,minimum,400.f*scale,gap);
    const float cellW=std::max(1.f,(availW-gap*(columns-1))/columns);
    const int64_t utc=static_cast<int64_t>(std::time(nullptr));
    const float rowGap=4.f*scale;
    // Native item advancement already includes spacing; no extra Dummy row.
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,ImVec2(ImGui::GetStyle().ItemSpacing.x,rowGap));
    for (size_t i = 0; i < visible.size(); i += columns) {
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        float bottom = origin.y;
        for (int column = 0; column < columns && i + column < visible.size(); ++column) {
            const size_t index = visible[i+column];
            const auto& obj = period.objectives[index];
            ImGui::SetCursorScreenPos(ImVec2(origin.x+column*(cellW+gap),origin.y));
            AlterEgo::VaultAssistUI::ObjectiveScope objectiveScope(sectionIndex,obj.id);
            RenderVaultObjectiveRow(sectionIndex,obj,cellW,metrics[i+column]);
            auto options = VaultOptions(obj,showAssistance);
            if (!options.empty()) {
                AlterEgo::VaultAssist::Sort(options,utc);
                const auto copy=[](const std::string& link){
                    CopyToClipboard(link);
                    if(APIDefs)APIDefs->GUI_SendAlert("Location chat link copied.");
                };
                const auto whisper=[](const std::string& link){WhisperSelfMenuItem(link);};
                AlterEgo::VaultAssistUI::LocationContext("objective",options.front(),utc,copy,whisper);
                ImGui::SetCursorScreenPos(ImVec2(origin.x+column*(cellW+gap),
                    ImGui::GetCursorScreenPos().y));
                const auto directWhisper=[](const std::string& link){ChatBridge::QueueWhisperSelf(link);};
                AlterEgo::VaultAssistUI::Render(options,cellW,utc,copy,whisper,directWhisper);
            }
            bottom = ImMax(bottom,ImGui::GetCursorScreenPos().y);
        }
        ImGui::SetCursorScreenPos(ImVec2(origin.x,bottom));
    }
    ImGui::PopStyleVar();

    ImGui::Unindent(4.0f);
}


}
