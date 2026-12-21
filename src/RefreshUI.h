#pragma once
#include <algorithm>
#include <chrono>
#include <ctime>
#include <string>
#include "imgui.h"
#include "UIControls.h"
#include "RefreshStatusCore.h"

// Compact, consistent refresh/status presentation for Alter Ego tabs.
namespace AlterEgo::RefreshUI {

using State=RefreshStatus::ActivityState;
inline RefreshStatus::FooterActivity footerActivity;

inline State StatusState(RefreshStatus::Kind kind){
    using K=RefreshStatus::Kind;
    switch(kind){
    case K::Working:case K::Queued:return State::Working;
    case K::Retry:case K::Disabled:return State::Waiting;
    case K::Failed:case K::NoAPI:case K::Unverified:case K::Denied:return State::Error;
    case K::Complete:return State::Success;
    default:return State::Ready;
    }
}
inline std::string Age(std::time_t stamp,int64_t now=0) {
    if(now)return RefreshStatus::Age(stamp,now);
    const auto current=std::time(nullptr);
    return RefreshStatus::Age(stamp>current?current:stamp,current);
}
inline void DiagnosticsTooltip(const char* title,const std::string& body){
    UI::DetailTooltip(title,body.c_str());
}
inline std::string RetrievalLocalTime(std::time_t stamp){
    if(stamp<=0)return {};
    std::tm local{};
#ifdef _WIN32
        localtime_s(&local,&stamp);
#else
        localtime_r(&stamp,&local);
#endif
    char when[64]={};
    std::strftime(when,sizeof(when),"%b %d, %Y at %I:%M:%S %p",&local);
    return std::string(when)+" (local time)";
}
inline void RetrievalTooltip(std::time_t stamp,const char* source,const std::string& detail={}){
    std::string body=source;
    if(stamp>0)body+=": "+RetrievalLocalTime(stamp);
    if(!detail.empty())body+="\n\n"+detail;
    DiagnosticsTooltip(stamp>0?"Last confirmed retrieval":"No confirmed complete retrieval",body);
}

inline void Timestamp(std::time_t stamp, const char* source = "data") {
    const std::string label = stamp > 0 ? "Updated " + Age(stamp) : "Not updated";
    const float right = ImGui::GetWindowContentRegionMax().x;
    const float x = right - ImGui::CalcTextSize(label.c_str()).x;
    ImGui::SameLine();
    if (x > ImGui::GetCursorPosX()) ImGui::SetCursorPosX(x);
    ImGui::AlignTextToFramePadding(); // Align with adjacent full-height button.
    ImGui::TextDisabled("%s", label.c_str());
    if(ImGui::IsItemHovered())RetrievalTooltip(stamp,source);
}

inline void Status(State state, const std::string& message) {
    const ImVec4 dim(0.58f, 0.58f, 0.58f, 1.0f);
    const ImVec4 warn(0.98f, 0.80f, 0.34f, 1.0f);
    const auto& good=UI::SuccessText;
    const ImVec4 bad(0.98f, 0.42f, 0.40f, 1.0f);
    if (state == State::Working) {
        constexpr char chars[] = "|/-\\";
        const int i = (int)(ImGui::GetTime() * 8.0) % 4;
        ImGui::TextColored(warn, "%c  %s", chars[i], message.c_str());
    } else if (state == State::Waiting) {
        ImGui::TextColored(warn, "%s", message.c_str());
    } else if (state == State::Error) {
        ImGui::TextColored(bad, "!  %s", message.c_str());
    } else if (state == State::Success) {
        ImGui::TextColored(good, "%s", message.c_str());
    } else {
        ImGui::TextColored(dim, "%s", message.c_str());
    }
}

inline float RowHeight() {
    return UI::ActionButtonHeight() + ImGui::GetStyle().ItemSpacing.y + 3.0f;
}

// Optional synchronous non-owning activity exception provider, evaluated only on left hover.
// The callable must outlive Row; it is never retained or run on a worker.
struct LazyDetail {
    const void* context=nullptr;
    std::string (*build)(const void*)=nullptr;
    template<class Builder> static LazyDetail From(const Builder& builder){
        return {&builder,[](const void* context){return (*static_cast<const Builder*>(context))();}};
    }
};
struct LazyRows {
    const void* context=nullptr;
    RefreshStatus::DisplayRows (*build)(const void*)=nullptr;
    template<class Builder> static LazyRows From(const Builder& b){
        return {&b,[](const void* c){return (*static_cast<const Builder*>(c))();}};
    }
};
// Intrinsic column widths use the current tooltip font and style. The old
// target width is now only a ceiling for long messages and small displays.
inline float SummaryColumnGap(){
    return std::max(ImGui::GetFontSize(),2.f*ImGui::GetStyle().ItemSpacing.x);
}
inline float SummaryContentWidth(const char* title,const RefreshStatus::DisplayRows& rows,size_t limit){
    limit=std::min(limit,rows.size());
    float labels=0.f,values=0.f;
    for(size_t i=0;i<limit;++i){
        labels=std::max(labels,ImGui::CalcTextSize(rows[i].label.c_str()).x);
        values=std::max(values,ImGui::CalcTextSize(rows[i].value.c_str()).x);
    }
    float desired=ImGui::CalcTextSize(title).x;
    if(limit)desired=std::max(desired,labels+SummaryColumnGap()+values);
    if(limit<rows.size())desired=std::max(desired,ImGui::CalcTextSize("Additional summary rows omitted.").x);
    return std::max(1.f,std::min(desired,UI::TooltipWrapWidth(340.f)));
}
inline void SummaryTooltip(const char* title,const RefreshStatus::DisplayRows& rows){
    ImGui::BeginTooltip();
    const auto height=ImGui::GetIO().DisplaySize.y;
    const size_t limit=std::min<size_t>(rows.size(),std::min<size_t>(10,static_cast<size_t>(std::max(1.f,height/(2.f*ImGui::GetTextLineHeightWithSpacing())-3.f))));
    const float width=SummaryContentWidth(title,rows,limit);
    // TooltipLine accepts a 13-point base width; the intrinsic width above
    // is already in current-font pixels, so do not apply scaling twice.
    const float wrapBase=width*13.f/ImGui::GetFontSize();
    UI::TooltipLine(title,UI::TooltipTitle,wrapBase);
    for(size_t i=0;i<limit;++i){
        const auto& row=rows[i];
        const auto color=row.tone==RefreshStatus::Tone::Warning?UI::WarningText:UI::TooltipBody;
        const float valueWidth=ImGui::CalcTextSize(row.value.c_str()).x;
        const float left=ImGui::GetCursorPosX();
        if(ImGui::CalcTextSize(row.label.c_str()).x+valueWidth+SummaryColumnGap()<=width){
            ImGui::TextUnformatted(row.label.c_str());
            ImGui::SameLine(left+width-valueWidth);
            ImGui::TextColored(color,"%s",row.value.c_str());
        }else{
            UI::TooltipLine(row.label.c_str(),UI::TooltipBody,wrapBase);
            UI::TooltipLine(row.value.c_str(),color,wrapBase);
        }
    }
    if(limit<rows.size())UI::TooltipLine("Additional summary rows omitted.",UI::TooltipBody,wrapBase);
    ImGui::EndTooltip();
}
// One shared bottom status row for Characters, Compare, Inventory, Statistics,
// Skinventory, Vault, Clears and Achievements. Status details appear on hover; the last successful
// retrieval time is always right aligned and never replaced by a failure time.
// The optional ellipsis reuses the Characters multi-character picker.
inline bool Row(const char* id, std::time_t stamp, const char* source,
                State state, const std::string& detail, bool disabled = false,
                bool* moreClicked = nullptr, const char* statusOverride = nullptr, bool /*legacyTimestampDetails*/ = false,
                int64_t sampledNow=0,const char* disabledReason=nullptr,ImVec2* moreAnchor=nullptr,
                void (*contextMenu)()=nullptr,bool moreEnabledWhenRefreshDisabled=false,
                const char* refreshHint=nullptr,const RefreshStatus::Aggregate* coverage=nullptr,LazyDetail lazy={},LazyRows freshness={},const char* freshnessOverride=nullptr,LazyRows activity={},RefreshStatus::FreshnessStyle freshnessStyle=RefreshStatus::FreshnessStyle::Strict) {
    ImGui::PushID(id);
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    const float buttonH = UI::ActionButtonHeight();
    UI::DrawProtectedBackground(ImVec2(start.x-3.f,start.y-2.f),
        ImVec2(start.x+width+3.f,start.y+buttonH+2.f));
    if (disabled) {
        ImGui::PushItemFlag(ImGuiItemFlags_Disabled, true);
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * 0.5f);
    }
    const bool clicked = UI::Button("Refresh", ImVec2(0, buttonH));
    if (disabled) { ImGui::PopStyleVar(); ImGui::PopItemFlag(); }
    if(disabled)UI::DisabledHint(disabledReason);
    else if(refreshHint&&ImGui::IsItemHovered())UI::Hint(refreshHint);
    if(contextMenu)UI::EntityContext("##refresh_footer_actions",contextMenu);
    if (moreClicked) {
        ImGui::SameLine(0.0f, 5.0f);
        const bool moreDisabled=disabled&&!moreEnabledWhenRefreshDisabled;
        if(moreDisabled){
            ImGui::PushItemFlag(ImGuiItemFlags_Disabled,true);
            ImGui::PushStyleVar(ImGuiStyleVar_Alpha,ImGui::GetStyle().Alpha*0.5f);
        }
        *moreClicked = UI::Button("...", ImVec2(29.0f, buttonH))&&!moreDisabled;
        if(moreAnchor)*moreAnchor=ImGui::GetItemRectMin();
        if(moreDisabled){
            ImGui::PopStyleVar();ImGui::PopItemFlag();
            UI::DisabledHint(disabledReason);
        }else if(ImGui::IsItemHovered())
            UI::Hint("Choose one or more characters to refresh");
        if(contextMenu)UI::EntityContext("##refresh_footer_actions",contextMenu);
    }

    ImGui::SameLine(0.0f, 9.0f);
    const float statusX = ImGui::GetCursorScreenPos().x;
    const auto now=sampledNow?sampledNow:static_cast<int64_t>(std::time(nullptr));
    const std::string stampLabel = freshnessOverride?freshnessOverride:coverage?RefreshStatus::FreshnessLabel(*coverage):
        stamp > 0 ? "Updated " + Age(stamp,sampledNow) : "Not retrieved";
    const float stampWidth = ImGui::CalcTextSize(stampLabel.c_str()).x;
    const float rightX = start.x + width;
    const float stampX = std::max(statusX, rightX - stampWidth);
    const float maxStatus = std::max(0.0f, stampX - statusX - 8.0f);
    const char* shortStatus = state == State::Working ? "Refreshing" :
                              state == State::Success ? "Complete" :
                              state == State::Error ? "Refresh failed" :
                              state == State::Waiting ? "Waiting for API" : "Ready";
    if(statusOverride&&*statusOverride)shortStatus=statusOverride;
    // Actions and both tooltips still use the current sample.
    const auto& shown=footerActivity.Observe(ImGui::GetID("##activity"),ImGui::GetFrameCount(),
        ImGui::GetTime(),state,shortStatus);
    std::string statusText(shown.label);
    if(shown.state==State::Working){
        constexpr char spinner[]="|/-\\\\";
        statusText=std::string(1,spinner[static_cast<int>(ImGui::GetTime()*8.0)%4])+" "+statusText;
    }
    while (!statusText.empty() &&
           ImGui::CalcTextSize(statusText.c_str()).x > maxStatus)
        statusText.pop_back();
    const ImVec4 statusColor = (shown.state == State::Working || shown.state == State::Waiting) ? ImVec4(0.98f, 0.80f, 0.34f, 1.0f) :
        shown.state == State::Success ? UI::SuccessText :
        shown.state == State::Error ? ImVec4(0.98f, 0.42f, 0.40f, 1.0f) :
        UI::ReadableMetadataColor(ImVec4(0.58f, 0.58f, 0.58f, 1.0f),UI::WindowTransparencyPercent);
    UI::AlignTextToActionHeight(buttonH);
    ImGui::TextColored(statusColor, "%s", statusText.c_str());
    if (ImGui::IsItemHovered()){
        auto rows=activity.build?activity.build(activity.context):coverage?
            RefreshStatus::ActivityRows(*coverage,now,state==State::Ready&&!disabled):RefreshStatus::DisplayRows{};
        if(disabled&&disabledReason&&*disabledReason)rows.push_back({"Manual refresh",disabledReason,RefreshStatus::Tone::Warning});
        else if(!disabled&&state!=State::Working&&rows.empty())rows.push_back({"Manual refresh","Available"});
        const auto issue=RefreshStatus::CompactIssue(lazy.build?lazy.build(lazy.context):detail);
        const auto fallback=issue.empty()&&coverage?RefreshStatus::CompactIssue(coverage->firstError):issue;
        if(!fallback.empty())rows.push_back({"Reason",fallback,RefreshStatus::Tone::Warning});
        SummaryTooltip(shortStatus,rows);
    }

    // Keep timestamp in the same row even when a long API status is reported.
    ImGui::SameLine(0.0f, 0.0f);
    ImGui::SetCursorScreenPos(ImVec2(stampX,ImGui::GetCursorScreenPos().y));
    UI::AlignTextToActionHeight(buttonH);
    const bool freshnessWarning=coverage?RefreshStatus::FreshnessTone(*coverage,freshnessStyle)==RefreshStatus::Tone::Warning:
        stampLabel=="Incomplete data"||stampLabel=="Refresh due"||stampLabel=="Not retrieved";
    ImGui::TextColored(freshnessWarning?UI::WarningText:UI::ReadableMetadataColor(ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),UI::WindowTransparencyPercent),"%s", stampLabel.c_str());
    if(ImGui::IsItemHovered()){
        RefreshStatus::DisplayRows rows=freshness.build?freshness.build(freshness.context):RefreshStatus::DisplayRows{};
        if(rows.empty()&&coverage){
            rows.push_back({source,RefreshStatus::FreshnessLabel(*coverage)});
            if(coverage->count)rows.push_back({"Confirmed",std::to_string(coverage->confirmed)+"/"+std::to_string(coverage->count)});
        }
        if(coverage&&coverage->newest&&!freshness.build){
            const auto age=Age(static_cast<std::time_t>(coverage->oldest),now);
            rows.push_back({"Retrieval age",coverage->oldest==coverage->newest?age:
                Age(static_cast<std::time_t>(coverage->newest),now)+" - "+age});
        }else if(!coverage&&rows.empty())rows.push_back({source,stamp>0?Age(stamp,now):"Not retrieved"});
        SummaryTooltip("Data freshness",rows);
    }
    // Status text is informational only; right-click actions belong to
    // the existing Refresh and ellipsis context-menu targets.
    ImGui::PopID();
    return clicked;
}

// Multi-scope callers use the same footer; the aggregate keeps both retrieval
// ages while its existing Timestamp() still represents complete coverage.
inline bool Row(const char* id,const RefreshStatus::Aggregate& coverage,const char* source,
                State state,const std::string& detail,bool disabled=false,
                bool* moreClicked=nullptr,const char* statusOverride=nullptr,bool timestampDetails=false,
                int64_t sampledNow=0,const char* disabledReason=nullptr,ImVec2* moreAnchor=nullptr,
                void (*contextMenu)()=nullptr,bool moreEnabledWhenRefreshDisabled=false,
                const char* refreshHint=nullptr,LazyDetail lazy={},LazyRows freshness={},LazyRows activity={},const char* freshnessOverride=nullptr,RefreshStatus::FreshnessStyle freshnessStyle=RefreshStatus::FreshnessStyle::Strict){
    return Row(id,static_cast<std::time_t>(coverage.Timestamp()),source,state,detail,disabled,moreClicked,
        statusOverride,timestampDetails,sampledNow,disabledReason,moreAnchor,contextMenu,
        moreEnabledWhenRefreshDisabled,refreshHint,&coverage,lazy,freshness,freshnessOverride,activity,freshnessStyle);
}

} // namespace AlterEgo::RefreshUI
