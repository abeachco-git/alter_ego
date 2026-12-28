#include "CompletionViews.h"
#include "Clears.h"
#include "ClearsPublicRuntime.h"
#include "NativeProgressCore.h"
#include "VaultView.h"
#include "CompletionPresentation.h"
#include "ClearsRotation.h"
#include "StrikeDisplayName.h"
#include "StrikePicker.h"
#include "ClearsReset.h"
#include "SectionRefresh.h"
#include "FractalScales.h"
#include "SectionLayout.h"
#include "FractalCardLayout.h"
#include "CompletionTheme.h"
#include "RaidChipWidths.h"
#include "IconManager.h"
#include "WeeklyRaidModifiers.h"
#include "WikiConsumerRuntime.h"
#include "SettingsStore.h"
#include "GW2API.h"
#include "AddonShared.h"
#include "UIControls.h"
#include "imgui_internal.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <unordered_map>
#include <set>
#include <stdexcept>

using namespace AlterEgo::ClearsPublicRuntime;
using AlterEgo::CompletionViews::LoadClearUiSettings;
static bool g_ShowVaultAssistance = true;
static bool g_VaultHideComplete = false;   // hide claimed vault objectives
static bool g_ClearsHideComplete = false;  // hide completed clear encounters
namespace SL = AlterEgo::SectionLayout;
static std::array<SL::Mode,4> g_ClearLayouts{};
static std::array<SL::Mode,3> g_VaultLayouts{};
static bool g_ShowBountyNextReset = true;
static bool g_FractalForecastOpen=true,g_BountyForecastOpen=true;
static bool g_ShowFractalNextResets = true; // show upcoming daily fractal forecast
static bool g_VaultOpen[3] = {true, true, true}; // Daily, Weekly, Special

static void SaveClearUiSettings();
// Map verbose API encounter text to readable short names
static std::string ShortenEncounterName(const std::string& text) {
    return AlterEgo::RaidEncounterCatalog::Display(text);
}

// Helper: render a done/not-done/unknown indicator
static void RenderClearStatus(bool fetched, bool done, const char* label) {
    if (!fetched)
        ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "[?] %s", label);
    else if (done)
        ImGui::TextColored(ImVec4(0.56f, 0.59f, 0.56f, 1.0f), "[x] %s", label);
    else
        ImGui::TextColored(ImVec4(0.94f, 0.92f, 0.87f, 1.0f), "%s", label);
}

// ============= Banner-row helpers (strikes / raid wings) =============

// Raid/strike rows now use CompletionTheme styling; historical loading-screen
// JPEG banner resources are unused and deliberately excluded from this DLL.

// Map a bounty boss name to its raid wing id (for banner background + theme).
// Returns 0 if unknown.
static const char* BountyWingFullName(uint32_t wingId) {
    switch (wingId) {
        case 9128: return "Spirit Vale";
        case 9147: return "Salvation Pass";
        case 9182: return "Stronghold of the Faithful";
        case 9144: return "Bastion of the Penitent";
        case 9111: return "Hall of Chains";
        case 9120: return "Mythwright Gambit";
        case 9156: return "The Key of Ahdashim";
        case 9181: return "Mount Balrior";
    }
    return "";
}

static const char* BountyWingShortName(uint32_t wingId) {
    switch (wingId) {
        case 9128: return "W1";
        case 9147: return "W2";
        case 9182: return "W3";
        case 9144: return "W4";
        case 9111: return "W5";
        case 9120: return "W6";
        case 9156: return "W7";
        case 9181: return "W8";
    }
    return "";
}

// Map a bounty name to a strike banner key (e.g. "strike:Cold War").
// Returns empty if no match. Handles bounty names that may be boss names
// rather than the strike's mission name.
static std::string BountyToStrikeName(const std::string& name) {
    static const std::unordered_map<std::string, std::string> map = {
        // Strike mission name (canonical) → banner key
        {"Shiverpeaks Pass",                          "Shiverpeaks Pass"},
        {"Voice of the Fallen and Claw of the Fallen","Voice of the Fallen and Claw of the Fallen"},
        {"Fraenir of Jormag",                         "Fraenir of Jormag"},
        {"Boneskinner",                               "Boneskinner"},
        {"Whisper of Jormag",                         "Whisper of Jormag"},
        {"Forging Steel",                             "Forging Steel"},
        {"Cold War",                                  "Cold War"},
        {"Aetherblade Hideout",                       "Aetherblade Hideout"},
        {"Xunlai Jade Junkyard",                      "Xunlai Jade Junkyard"},
        {"Kaineng Overlook",                          "Kaineng Overlook"},
        {"Harvest Temple",                            "Harvest Temple"},
        {"Old Lion's Court",                          "Old Lion's Court"},
        {"Cosmic Observatory",                        "Cosmic Observatory"},
        {"Temple of Febe",                            "Temple of Febe"},
        {"Guardian's Glade",                          "Guardian's Glade"},
        // Common boss-name aliases that resolve to the same banner
        {"Voice and Claw",                            "Voice of the Fallen and Claw of the Fallen"},
        {"Voice and Claw of the Fallen",              "Voice of the Fallen and Claw of the Fallen"},
        {"Bears",                                    "Voice of the Fallen and Claw of the Fallen"},
        {"Fraenir",                                   "Fraenir of Jormag"},
        {"Whisper",                                   "Whisper of Jormag"},
        {"Mai Trin",                                  "Aetherblade Hideout"},
        {"Ankka",                                     "Xunlai Jade Junkyard"},
        {"Minister Li",                               "Kaineng Overlook"},
        {"The Dragonvoid",                            "Harvest Temple"},
        {"Dragonvoid",                                "Harvest Temple"},
        {"Dagda",                                     "Cosmic Observatory"},
        {"Cerus",                                     "Temple of Febe"},
        {"Eparch",                                    "Guardian's Glade"},
    };
    auto it = map.find(name);
    return (it != map.end()) ? it->second : std::string();
}

static uint32_t BountyBossToWing(const std::string& bossName) {
    const auto* encounter=AlterEgo::RaidEncounterCatalog::Find(bossName);
    return encounter && *encounter->label ? encounter->wing : 0;
}

static const char* WingExpansion(uint32_t wingId) {
    switch (wingId) {
        case 9128: case 9147: case 9182: case 9144: return "Heart of Thorns";
        case 9111: case 9120: case 9156: return "Path of Fire";
        case 9181: return "Janthir Wilds";
    }
    return "Raid";
}

static bool IsSecondaryRaidEncounter(const std::string& name) {
    const auto* encounter=AlterEgo::RaidEncounterCatalog::Find(name);
    return encounter && encounter->secondary;
}

// Unified one-line clear cell. Background artwork made the trackers visually
// inconsistent and obscured labels; raid dates and completion remain visible.
static ImU32 BountyDateColor(const std::string& date,
                             bool dailyCompletedToday = false) {
    // The day's color is determined by GW2's UTC calendar, never by the
    // WEEKLY encounter checkmark. Today's claimed daily becomes gray;
    // remaining daily today is orange, future daily is teal.
    const int64_t now = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    const std::string today = ClearsRotation::BountyDateLabel(
        ClearsRotation::FloorDay(now) * ClearsRotation::kDay);
    if (date == today)
        return dailyCompletedToday ? AlterEgo::CompletionTheme::kCompleteText
                                   : AlterEgo::CompletionTheme::kBountyToday;
    return AlterEgo::CompletionTheme::kBountyFuture;
}

// Shared clear-cell paint: geometry and exact entity actions remain caller-owned.
static void DrawClearCell(ImDrawList* dl,ImVec2 a,ImVec2 b,const std::string& title,
                          bool verified,bool done,bool secondary,float rounding,float markRadius,
                          const std::string& date,bool dailyCompleted,const std::string& metadata=""){
    namespace CT=AlterEgo::CompletionTheme;
    const bool complete=verified&&done;
    CT::DrawRow(dl,a,b,complete,rounding,secondary);
    const float scale=ImGui::GetFontSize()/13.0f;
    const float y=(a.y+b.y)*.5f, textY=y-ImGui::GetTextLineHeight()*.5f;
    CT::DrawCompleteMark(dl,ImVec2(a.x+8.0f*scale,y),complete,markRadius);
    if(!verified)dl->AddText(ImVec2(a.x+4.0f*scale,textY),CT::kUnknownText,"?");
    const float x=a.x+19.0f*scale;
    const float metaW=metadata.empty()?0.0f:MeasureCompletionText(metadata.c_str()).x+9.0f*scale;
    const bool showMeta=metaW>0&&b.x-x>=metaW+20.0f*scale;
    if(showMeta)dl->AddText(ImVec2(b.x-metaW+3.0f*scale,textY),CT::kMetaText,metadata.c_str());
    dl->PushClipRect(ImVec2(x,a.y),ImVec2(std::max(x,b.x-(showMeta?metaW:0.0f)),b.y),true);
    dl->AddText(ImVec2(x,textY),verified?CT::Text(complete,secondary):CT::kUnknownText,title.c_str());
    if(!date.empty()){
        const std::string suffix=" - "+date;
        dl->AddText(ImVec2(x+MeasureCompletionText(title.c_str()).x,textY),BountyDateColor(date,dailyCompleted),suffix.c_str());
    }
    dl->PopClipRect();
}
static void RenderClearBanner(const std::string& title, const std::string& subtitle,
                              bool fetched, bool done,
                              const char* tooltip = nullptr,
                              float widthOverride = 0.0f,
                              const std::string& bountyDate = "",
                              const char* fullTooltipTitle = nullptr,
                              bool dailyCompletedToday = false, uint32_t parentAchievement = 0,const std::string& metadata="") {
    ImDrawList* dl=ImGui::GetWindowDrawList();
    const ImVec2 pos=ImGui::GetCursorScreenPos();
    const float width=std::max(1.0f,widthOverride>0.0f?widthOverride:ImGui::GetContentRegionAvail().x);
    const float height=std::max(24.0f,ImGui::GetTextLineHeight()+6.0f);
    const ImVec2 end(pos.x+width,pos.y+height);
    DrawClearCell(dl,pos,end,title,fetched,done,false,2.0f,3.8f,bountyDate,dailyCompletedToday,metadata);

    ImGui::InvisibleButton("##clear", ImVec2(width, height));
    if (ImGui::IsItemHovered()) {
        ImGui::BeginTooltip();
        AlterEgo::UI::TooltipLine(fullTooltipTitle && *fullTooltipTitle ?
            fullTooltipTitle : title.c_str(),AlterEgo::UI::TooltipTitle);
        namespace UI=AlterEgo::UI;
        UI::CompletionEvidenceLine(!fetched?UI::CompletionEvidence::Unverified:done?UI::CompletionEvidence::Complete:UI::CompletionEvidence::Remaining);
        UI::TooltipLine(subtitle.c_str());
        if(tooltip&&*tooltip){ImGui::Separator();UI::TooltipLine(tooltip);}
        if(!bountyDate.empty())UI::TooltipLine(("Daily bounty: "+bountyDate).c_str(),UI::WarningText);
        ImGui::EndTooltip();
    }
    AlterEgo::UI::EntityContext("##clear_actions",[&]{
        AchievementReferenceActions(fullTooltipTitle && *fullTooltipTitle ? fullTooltipTitle : title,parentAchievement);
    });
}

struct WingEncChip {
    std::string label, fullName, canonicalName;
    bool done = false;                  // WEEKLY encounter completion
    bool verified = false;
    size_t bitIndex = 0;
    uint32_t parentAchievement = 0;
    bool secondary = false;
    std::string bountyDate;             // independent DAILY bounty date
    bool dailyCompletedToday = false;   // only claimed today's bounty is gray
};

// Shared drawing only: tier and wing layouts still own their hit areas,
// hover details, positions, and completion rules.
static void DrawEncounterChip(ImDrawList* dl,const WingEncChip& chip,ImVec2 a,ImVec2 b,float radius,bool showBountyDate){
    DrawClearCell(dl,a,b,chip.label,chip.verified,chip.done,chip.secondary,3.0f,radius,
        showBountyDate?chip.bountyDate:"",chip.dailyCompletedToday);
}

static void EncounterChipDetails(const WingEncChip& chip) {
    if (ImGui::IsItemHovered()) {
        ImGui::BeginTooltip();
        AlterEgo::UI::TooltipLine(chip.fullName.c_str(),AlterEgo::UI::TooltipTitle);
        namespace UI=AlterEgo::UI;
        UI::CompletionEvidenceLine(!chip.verified?UI::CompletionEvidence::Unverified:chip.done?UI::CompletionEvidence::Complete:UI::CompletionEvidence::Remaining);
        if(!chip.bountyDate.empty())UI::TooltipLine(("Daily raid bounty: "+chip.bountyDate).c_str(),UI::WarningText);
        ImGui::EndTooltip();
    }
    AlterEgo::UI::EntityContext("##encounter_actions",[&]{
        AchievementReferenceActions(chip.canonicalName.empty()?chip.fullName:chip.canonicalName,chip.parentAchievement);
    });
}

// Pack visible daily cards by measured content width; Rec has fixed width.
// Preserve the exact recommended scales and original card IDs.
struct DailyFractalCard {
    std::string title;
    std::array<const ClearEntry*, 4> entries{};
    std::array<std::string, 4> labels{};
    bool recommended = false;
};

static int RecommendedFractalScale(const ClearEntry& entry) {
    // API names use "Scale 11"; ShortenFractalName can produce
    // "Deepstone (11)". Accept either form, but never fabricate a scale.
    const std::size_t pos = entry.name.find("Scale ");
    if (pos != std::string::npos) {
        const int scale = std::atoi(entry.name.c_str() + pos + 6);
        if (scale >= 1 && scale <= 100) return scale;
    }
    const std::string shortName = ShortenFractalName(entry.name);
    const std::size_t open = shortName.rfind('(');
    if (open != std::string::npos && !shortName.empty() && shortName.back() == ')') {
        const int scale = std::atoi(shortName.c_str() + open + 1);
        if (scale >= 1 && scale <= 100) return scale;
    }
    return 0;
}

static bool FractalCardComplete(const DailyFractalCard& card, bool fetched) {
    if (!fetched) return false;
    const int count = card.recommended ? 3 : 4;
    for (int tier = 0; tier < count; ++tier)
        if (!card.entries[tier] || !card.entries[tier]->done) return false;
    return true;
}

static void RenderDailyFractalCards(const std::vector<DailyFractalCard>& cards,
                                    bool fetched, bool hideComplete, SL::Mode mode) {
    if (cards.empty()) return;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    const float scale = ImGui::GetFontSize() / 13.0f;
    const float pad = 7.0f * scale, xgap = 6.0f * scale, ygap = 5.0f * scale;
    const float cardHeight = 27.0f * scale, chipGap = 3.0f * scale;
    const float chipHeight = 20.0f * scale;
    const float chipWidth = std::max(MeasureCompletionText("T4").x,
                                     MeasureCompletionText("100").x) + 19.0f * scale;
    const char* recLabel=mode==SL::Mode::Narrow?"Recommended":"Rec";
    std::vector<FractalCardLayout::Card> measures;
    for (size_t i = 0; i < cards.size(); ++i) {
        const auto& card = cards[i];
        const int slots = card.recommended ? 3 : 4;
        const char* label = card.recommended ? recLabel : card.title.c_str();
        const float minimum = MeasureCompletionText(label).x + 23.0f * scale
            + slots * chipWidth + (slots - 1) * chipGap;
        measures.push_back({i, minimum, card.recommended,
            !hideComplete || !FractalCardComplete(card, fetched)});
    }
    const auto layout = SL::Pack(measures, width - 2.0f * pad, xgap, SL::Limit(mode));
    if (layout.cards.empty()) {
        if (std::none_of(measures.begin(), measures.end(), [](const auto& c) { return c.visible; }))
            ImGui::TextDisabled("  All daily fractals and recommendations completed.");
        return;
    }
    const float height = 2.0f * pad + layout.rows * cardHeight + (layout.rows - 1) * ygap;
    AlterEgo::CompletionTheme::DrawGroup(
        draw, origin, ImVec2(origin.x + width, origin.y + height));

    ImGui::BeginGroup();
    ImGui::SetCursorScreenPos(ImVec2(origin.x,origin.y+pad));
    AlterEgo::CompletionTheme::RenderPackedRows(layout,
        std::vector<float>(layout.rows,cardHeight),ygap,pad,
        [&](const SL::Placement& placement,size_t,float){
        const size_t i = placement.index;
        const auto& card = cards[i];
        const bool complete = FractalCardComplete(card, fetched);
        const ImVec2 cmin=ImGui::GetCursorScreenPos();
        const ImVec2 cmax(cmin.x + placement.width, cmin.y + cardHeight);
        AlterEgo::CompletionTheme::DrawRow(draw, cmin, cmax, complete);

        const int slots = card.recommended ? 3 : 4;
        // Exceptionally narrow windows may require clipping the name;
        // keep status hitboxes inside their card and retain full tooltips.
        const float edge = std::min(6.0f * scale, placement.width * 0.1f);
        const float actualGap = std::min(chipGap, placement.width / (slots * 4.0f));
        const float actualWidth = std::max(0.0f, std::min(chipWidth,
            (placement.width - 2.0f * edge - (slots - 1) * actualGap) / slots));
        const float chipsWidth = slots * actualWidth + (slots - 1) * actualGap;
        const float chipStart = cmax.x - edge - chipsWidth;
        const float centerY = (cmin.y + cmax.y) * 0.5f;
        const float lineH = ImGui::GetTextLineHeight();
        // Entire card title dims when all constituent tiers are complete.
        if (chipStart - 6.0f * scale > cmin.x + 7.0f * scale) {
            draw->PushClipRect(ImVec2(cmin.x + 7.0f * scale, cmin.y),
                               ImVec2(chipStart - 6.0f * scale, cmax.y), true);
            draw->AddText(ImVec2(cmin.x + 7.0f * scale, centerY - lineH * 0.5f),
                          AlterEgo::CompletionTheme::Text(complete),
                          card.recommended ? recLabel : card.title.c_str());
            draw->PopClipRect();
        }

        ImGui::PushID(static_cast<int>(i));
        // The card title is a hover target as well as its individual chips.
        // Keep this hit box entirely to the left of the first tier chip.
        ImGui::SetCursorScreenPos(ImVec2(cmin.x + 5.0f * scale, cmin.y));
        const float titleWidth = chipStart - cmin.x - 12.0f * scale;
        if (titleWidth > 1.0f) {
            ImGui::InvisibleButton("##fractalCardTitle",
                ImVec2(titleWidth, cardHeight));
            if (ImGui::IsItemHovered()) {
                std::string info;
                if (!card.recommended) {
                    info = FractalScales::DailyTooltip(card.title);
                } else {
                    info = "Recommended";
                    for (int tier = 0; tier < 3; ++tier) {
                        const ClearEntry* rec = card.entries[tier];
                        if (!rec) continue;
                        const int scale = RecommendedFractalScale(*rec);
                        const char* canonical = FractalScales::NameForScale(scale);
                        const std::string name = canonical ? canonical :
                            ShortenFractalName(rec->name);
                        info += "\nT" + std::to_string(tier + 1) +
                            " (" + (scale > 0 ? std::to_string(scale) : "?") +
                            ") " + name;
                    }
                }
                AlterEgo::UI::TitledTooltip(info);
            }
            if (!card.recommended) AlterEgo::UI::EntityContext("##fractal_title_actions",[&]{AchievementReferenceActions(card.title);});
        }
        for (int tier = 0; tier < slots; ++tier) {
            const ClearEntry* entry = card.entries[tier];
            const bool known = entry&&(fetched||entry->completionKnown);
            const bool done = known && entry->done;
            const float x = chipStart + tier * (actualWidth + actualGap);
            const ImVec2 slotMin(x, centerY - chipHeight * 0.5f);
            const ImVec2 slotMax(x + actualWidth, centerY + chipHeight * 0.5f);
            if (actualWidth <= 0.0f) continue;
            draw->AddRectFilled(slotMin, slotMax,
                done ? AlterEgo::CompletionTheme::kCompletedIndicator
                     : AlterEgo::CompletionTheme::kAvailableIndicator, 2.0f);
            // Each slot reserves exactly the same space for its check,
            // whether it is completed or not. Labels never shift.
            AlterEgo::CompletionTheme::DrawCompleteMark(
                draw, ImVec2(x + std::min(7.0f * scale, actualWidth * 0.5f), centerY), done,
                std::min(3.0f * scale, actualWidth * 0.4f));
            if (!known) draw->AddText(ImVec2(x+3.0f*scale,centerY-lineH*0.5f),
                AlterEgo::CompletionTheme::kUnknownText,"?");
            const std::string& text = card.labels[tier];
            const ImU32 ink = !entry ? AlterEgo::CompletionTheme::kUnknownText
                : !known ? AlterEgo::CompletionTheme::kUnknownText
                : AlterEgo::CompletionTheme::Text(done);
            draw->PushClipRect(slotMin, slotMax, true);
            draw->AddText(ImVec2(x + 15.0f * scale, centerY - lineH * 0.5f),
                          ink, text.empty() ? "?" : text.c_str());
            draw->PopClipRect();

            ImGui::SetCursorScreenPos(slotMin);
            ImGui::PushID(tier);
            ImGui::InvisibleButton("##fractalStatus", ImVec2(actualWidth, chipHeight));
            if (ImGui::IsItemHovered()) {
                // Daily: the map name and every qualifying tier scale.
                // Recommended: only the exact numbered scale grants credit.
                std::string info;
                if (card.recommended) {
                    const int scale = entry ? RecommendedFractalScale(*entry) : 0;
                    const char* canonical = FractalScales::NameForScale(scale);
                    const std::string name = canonical ? canonical :
                        (entry ? ShortenFractalName(entry->name) : "Unknown");
                    info = "Recommended\nT" + std::to_string(tier + 1) +
                        " (" + (scale > 0 ? std::to_string(scale) : "?") +
                        ") " + name;
                } else {
                    info = FractalScales::DailyTooltip(card.title);
                    info += "\nSelected: " +
                        FractalScales::TierScales(card.title, tier + 1);
                }
                namespace UI=AlterEgo::UI;
                ImGui::BeginTooltip();
                const auto split=info.find('\n');
                UI::TooltipLine(info.substr(0,split).c_str(),UI::TooltipTitle);
                if(split!=std::string::npos)UI::TooltipLine(info.c_str()+split+1);
                UI::CompletionEvidenceLine(!known?UI::CompletionEvidence::Unverified:
                    done?UI::CompletionEvidence::Complete:UI::CompletionEvidence::Remaining,!entry?"No objective data":nullptr);
                ImGui::EndTooltip();
            }
            if (entry) AlterEgo::UI::EntityContext("##fractal_actions",[&]{AchievementReferenceActions(entry->name,entry->id);});
            ImGui::PopID();
        }
        ImGui::PopID();
    });
    // Reserve only the bottom padding, not a second item over the card grid.
    ImGui::SetCursorScreenPos(ImVec2(origin.x,origin.y+height));
    ImGui::Dummy(ImVec2(width,0));
    ImGui::EndGroup();
}

// ============================================================
// Existing weekly modifier fallback (Monday 08:30 UTC).
static uint32_t CurrentEmboldenedWingId() {
    return AlterEgo::WeeklyRaidModifiers::Emboldened(ClearPublicNow());
}
static uint32_t CurrentCallOfTheMistsWingId() {
    return AlterEgo::WeeklyRaidModifiers::CallOfTheMists(ClearPublicNow());
}

static void RenderWingBanner(const std::string& wingShortName,const std::string& wingFullName,
                             uint32_t wingId,int doneCount,int totalCount,bool fetched,
                             const std::vector<WingEncChip>& chips,bool isEmboldened,bool isCallOfTheMists,SL::Mode mode){
    namespace CT=AlterEgo::CompletionTheme;
    auto* dl=ImGui::GetWindowDrawList();
    const ImVec2 origin=ImGui::GetCursorScreenPos();
    const float width=ImGui::GetContentRegionAvail().x;
    if(width<=2.0f)return;
    const float scale=ImGui::GetFontSize()/13.0f,pad=6.0f*scale,gap=4.0f*scale;
    const float rowH=std::max(20.0f*scale,ImGui::GetTextLineHeight()+4.0f*scale),iconSize=16.0f*scale;
    const std::string fraction=fetched?std::to_string(doneCount)+" / "+std::to_string(totalCount):"Unverified";
    const float fractionW=MeasureCompletionText(fraction.c_str()).x;
    const int modifiers=int(isEmboldened)+int(isCallOfTheMists);
    const float gutter=MeasureCompletionText(wingShortName.c_str()).x+gap+modifiers*(iconSize+gap)+gap;
    std::vector<SL::Card> measures;
    for(size_t i=0;i<chips.size();++i){
        const auto& c=chips[i];
        const auto label=c.label+(c.bountyDate.empty()?"":" - "+c.bountyDate);
        float minimum=MeasureCompletionText(label.c_str()).x+24.0f*scale;
        measures.push_back({i,minimum,false,true});
    }
    const float inner=std::max(1.0f,width-2*pad);
    const float compactWidth=std::max(0.0f,inner-gutter-fractionW-2*gap);
    bool compact=mode==SL::Mode::Wide&&!chips.empty()&&SL::RequiredWidth(measures,gap)<=compactWidth;
    auto packed=SL::Pack(measures,compact?compactWidth:inner,gap,mode==SL::Mode::Narrow?1:0);
    if(compact&&packed.rows!=1){compact=false;packed=SL::Pack(measures,inner,gap);}
    // Wide retains the original single-row wing table, not a three-column cap.
    const float height=2*pad+rowH+(compact?0.0f:packed.rows*(rowH+gap));
    const ImVec2 end(origin.x+width,origin.y+height);
    CT::DrawGroup(dl,origin,end);
    const bool complete=fetched&&totalCount>0&&doneCount==totalCount;
    const float y=origin.y+pad,textY=y+(rowH-ImGui::GetTextLineHeight())*.5f;
    const float fractionX=std::max(origin.x+pad,end.x-pad-fractionW);
    const float iconStart=compact?origin.x+pad+MeasureCompletionText(wingShortName.c_str()).x+gap:
        std::max(origin.x+pad,fractionX-gap-modifiers*(iconSize+gap));
    const float labelEnd=compact?iconStart:iconStart-gap;
    const std::string title=compact?wingShortName:wingShortName+"  "+wingFullName;
    const float labelW=std::max(1.0f,labelEnd-origin.x-pad);
    dl->PushClipRect(ImVec2(origin.x+pad,y),ImVec2(origin.x+pad+labelW,y+rowH),true);
    dl->AddText(ImVec2(origin.x+pad,textY),CT::Text(complete),title.c_str());
    dl->PopClipRect();
    ImGui::SetCursorScreenPos(ImVec2(origin.x+pad,y));
    ImGui::InvisibleButton("##wing_label",ImVec2(labelW,rowH));
    if(ImGui::IsItemHovered()){
        namespace UI=AlterEgo::UI;
        ImGui::BeginTooltip();
        UI::TooltipLine(wingFullName.c_str(),UI::TooltipTitle);
        UI::TooltipLine(std::string(WingExpansion(wingId)).c_str());
        UI::CompletionEvidenceLine(!fetched?UI::CompletionEvidence::Unverified:complete?UI::CompletionEvidence::Complete:
            doneCount>0?UI::CompletionEvidence::InProgress:UI::CompletionEvidence::Remaining,fraction.c_str());
        ImGui::EndTooltip();
    }
    AlterEgo::UI::EntityContext("##wing_actions",[&]{AchievementReferenceActions(wingFullName,wingId);});
    float iconX=iconStart;
    auto modifier=[&](bool enabled,uint32_t id,const char* tip){
        if(!enabled)return;
        const ImVec2 a(iconX,y+(rowH-iconSize)*.5f),b(a.x+iconSize,a.y+iconSize);
        if(b.x<=fractionX){
            Texture_t* tex=AlterEgo::IconManager::GetIcon(id);
            if(tex&&tex->Resource)dl->AddImage(tex->Resource,a,b);else dl->AddText(a,CT::kUnknownText,"?");
            ImGui::SetCursorScreenPos(a);ImGui::PushID(static_cast<int>(id));
            ImGui::InvisibleButton("##modifier",ImVec2(iconSize,iconSize));
            if(ImGui::IsItemHovered())AlterEgo::UI::Hint(tip);ImGui::PopID();
        }
        iconX+=iconSize+gap;
    };
    modifier(isCallOfTheMists,AlterEgo::kCallOfTheMistsIcon,"Call of the Mists - boss gold and XP are doubled this week.");
    modifier(isEmboldened,AlterEgo::kEmboldenedIcon,"Emboldened Mode - stacking buff for easier clears this week.");
    dl->AddText(ImVec2(fractionX,textY),!fetched?CT::kUnknownText:complete?CT::kCompleteText:doneCount>0?CT::kInProgressGold:CT::kAvailableText,fraction.c_str());
    ImGui::SetCursorScreenPos(ImVec2(origin.x,y+(compact?0.0f:rowH+gap)));
    CT::RenderPackedRows(packed,std::vector<float>(packed.rows,rowH),gap,
        pad+(compact?gutter:0.0f),[&](const SL::Placement& pos,size_t,float){
        const auto& chip=chips[pos.index];
        const ImVec2 a=ImGui::GetCursorScreenPos();
        const ImVec2 b(a.x+pos.width,a.y+rowH);
        DrawEncounterChip(dl,chip,a,b,3.5f*scale,true);
        ImGui::PushID(static_cast<int>(chip.bitIndex));
        ImGui::InvisibleButton("##chip",ImVec2(pos.width,rowH));EncounterChipDetails(chip);ImGui::PopID();
    });
    ImGui::SetCursorScreenPos(ImVec2(origin.x,end.y));ImGui::Dummy(ImVec2(width,0));
}

// Get wing short name "W1"-"W8" from wing ID, fallback empty string.
static const char* WingShortName(uint32_t wingId) {
    return BountyWingShortName(wingId);
}

// Get clean wing name with "Weekly " stripped
static std::string CleanWingName(const std::string& raw) {
    if (raw.rfind("Weekly ", 0) == 0) return raw.substr(7);
    return raw;
}


// UI-only preferences. Completion fetching remains active while collapsed.
static bool g_ClearOpen[4] = {true, true, true, true};
static bool g_ClearUiLoaded = false;
static AlterEgo::Settings::RestoreState g_ClearUiRestore=AlterEgo::Settings::RestoreState::Unavailable;
static constexpr const char* kClearLayoutKeys[]={"daily_fractals","daily_bounties","weekly_strikes","weekly_raids"};
static constexpr const char* kVaultLayoutKeys[]={"daily","weekly","special"};
template<size_t N>
static void ReadSectionLayouts(const nlohmann::json& j,const char* key,std::array<SL::Mode,N>& out,const char* const (&keys)[N]){
    out.fill(SL::Mode::Wide);
    if(!j.contains(key)||!j[key].is_object())return;
    for(size_t i=0;i<N;++i)if(j[key].contains(keys[i])&&j[key][keys[i]].is_string())
        out[i]=SL::Parse(j[key][keys[i]].template get<std::string>());
}
template<size_t N>
static nlohmann::json WriteSectionLayouts(const std::array<SL::Mode,N>& modes,const char* const (&keys)[N]){
    auto j=nlohmann::json::object();
    for(size_t i=0;i<N;++i)j[keys[i]]=SL::Name(modes[i]);
    return j;
}

void AlterEgo::CompletionViews::LoadClearUiSettings() {
    if (g_ClearUiLoaded) return;
    g_ClearUiLoaded = true;
    // Older backups and missing settings keep the original visible default.
    g_ShowFractalNextResets = true;
    g_ShowBountyNextReset = true;
    g_FractalForecastOpen=g_BountyForecastOpen=true;
    g_ClearLayouts.fill(SL::Mode::Wide);g_VaultLayouts.fill(SL::Mode::Wide);
    g_ShowVaultAssistance = true;
    g_ClearUiRestore=AlterEgo::Settings::RestoreDocument([]{
        return AlterEgo::Settings::Load(AlterEgo::GW2API::GetDataDirectory(),"clears_ui.json");
    },[](const nlohmann::json& j){
        ReadSectionLayouts(j,"clears_layouts",g_ClearLayouts,kClearLayoutKeys);
        ReadSectionLayouts(j,"vault_layouts",g_VaultLayouts,kVaultLayoutKeys);
        if(j.contains("show_bounty_next_reset")&&j["show_bounty_next_reset"].is_boolean())g_ShowBountyNextReset=j["show_bounty_next_reset"].get<bool>();
        if(j.contains("fractal_forecast_expanded")&&j["fractal_forecast_expanded"].is_boolean())g_FractalForecastOpen=j["fractal_forecast_expanded"].get<bool>();
        if(j.contains("bounty_forecast_expanded")&&j["bounty_forecast_expanded"].is_boolean())g_BountyForecastOpen=j["bounty_forecast_expanded"].get<bool>();
        if(j.contains("expanded")){
            const auto& a=j.at("expanded");
            if(a.size()>4)throw std::runtime_error("Clears preference exceeds runtime bounds");
            for(size_t i=0;i<a.size();++i)g_ClearOpen[i]=a[i].get<bool>();
        }
        if (j.contains("vault_expanded") && j["vault_expanded"].is_array()) {
            const auto& v = j["vault_expanded"];
            if(v.size()>3)throw std::runtime_error("Vault preference exceeds runtime bounds");
            for (size_t i = 0; i < 3 && i < v.size(); ++i)
                if (v[i].is_boolean()) g_VaultOpen[i] = v[i].get<bool>();
        }
        g_VaultHideComplete = j.value("hide_vault_complete", false);
        if (j.contains("show_vault_assistance") && j["show_vault_assistance"].is_boolean())
            g_ShowVaultAssistance = j["show_vault_assistance"].get<bool>();
        g_ClearsHideComplete = j.value("hide_clears_complete", false);
        if (j.contains("show_fractal_next_resets") && j["show_fractal_next_resets"].is_boolean())
            g_ShowFractalNextResets = j["show_fractal_next_resets"].get<bool>();
    });
}
void ReloadClearUiSettings() {
    g_ClearUiLoaded = false;
    LoadClearUiSettings();
}

static void SaveClearUiSettings() {
    if(!AlterEgo::Settings::Qualified(g_ClearUiRestore))return;
    try {
        nlohmann::json j;
        j["expanded"] = {g_ClearOpen[0], g_ClearOpen[1], g_ClearOpen[2], g_ClearOpen[3]};
        j["vault_expanded"] = {g_VaultOpen[0], g_VaultOpen[1], g_VaultOpen[2]};
        j["hide_vault_complete"] = g_VaultHideComplete;
        j["show_vault_assistance"] = g_ShowVaultAssistance;
        j["hide_clears_complete"] = g_ClearsHideComplete;
        j["show_fractal_next_resets"] = g_ShowFractalNextResets;
        j["show_bounty_next_reset"] = g_ShowBountyNextReset;
        j["fractal_forecast_expanded"]=g_FractalForecastOpen;
        j["bounty_forecast_expanded"]=g_BountyForecastOpen;
        j["clears_layouts"]=WriteSectionLayouts(g_ClearLayouts,kClearLayoutKeys);
        j["vault_layouts"]=WriteSectionLayouts(g_VaultLayouts,kVaultLayoutKeys);
        AlterEgo::Settings::SaveRestored(AlterEgo::GW2API::GetDataDirectory(),"clears_ui.json",std::move(j),g_ClearUiRestore);
    } catch (...) {}
}
// Shared native heading target: collapse and context menu remain independent.
enum class LayoutSection { Objectives, Vault, Bounties, Fractals, Wings, All };
static const char* LayoutDescription(SL::Mode mode,LayoutSection section){
    if(section==LayoutSection::Wings){
        if(mode==SL::Mode::Narrow)return "Wing heading above individual encounter rows.";
        if(mode==SL::Mode::Medium)return "Wing heading above measured encounter chips.";
        return "Compact single-row wing table when all encounters fit; otherwise wrap below the heading.";
    }
    if(section==LayoutSection::Fractals){
        if(mode==SL::Mode::Narrow)return "One card per row.";
        if(mode==SL::Mode::Medium)return "Up to two measured cards per row.";
        return "Fit up to four current cards or three forecast cards per row.";
    }
    if(section==LayoutSection::All){
        if(mode==SL::Mode::Narrow)return "One objective or encounter per row.";
        if(mode==SL::Mode::Medium)return "Two columns where applicable; grouped raid encounters.";
        return "Use each section's widest safe layout, including the compact raid wing table.";
    }
    if(mode==SL::Mode::Narrow)return "One objective per row.";
    if(mode==SL::Mode::Medium)return "Prefer two columns; fall back when space is limited.";
    if(section==LayoutSection::Vault)return "Prefer two compact columns; use three when there is generous space. Long titles show ellipses.";
    if(section==LayoutSection::Bounties)return "Prefer four columns; fall back when space is limited.";
    return "Prefer three columns; fall back when space is limited.";
}
static bool LayoutChoice(SL::Mode choice,bool selected,LayoutSection section){
    const bool clicked=ImGui::MenuItem(SL::Name(choice),nullptr,selected);
    if(ImGui::IsItemHovered())AlterEgo::UI::Hint(LayoutDescription(choice,section));
    return clicked;
}
static bool SectionLayoutMenu(SL::Mode& mode,LayoutSection section){
    bool changed=false;
    ImGui::TextDisabled("Section layout");
    for(auto choice:{SL::Mode::Narrow,SL::Mode::Medium,SL::Mode::Wide})
        if(LayoutChoice(choice,mode==choice,section)){mode=choice;changed=true;}
    return changed;
}
bool RenderCompletionLayoutMenu(bool vault,bool& mouseOverSubmenu){
    LoadClearUiSettings();
    bool changed=false;
    mouseOverSubmenu=false;
    if(ImGui::BeginMenu("Set All Section Layouts")){
        mouseOverSubmenu=AlterEgo::UI::TabDropdownMenuHovered();
        for(auto mode:{SL::Mode::Narrow,SL::Mode::Medium,SL::Mode::Wide}){
            const bool selected=vault?std::all_of(g_VaultLayouts.begin(),g_VaultLayouts.end(),[&](auto v){return v==mode;}):
                std::all_of(g_ClearLayouts.begin(),g_ClearLayouts.end(),[&](auto v){return v==mode;});
            if(LayoutChoice(mode,selected,vault?LayoutSection::Vault:LayoutSection::All)){
                if(vault)g_VaultLayouts.fill(mode);else g_ClearLayouts.fill(mode);
                changed=true;
            }
        }
        ImGui::EndMenu();
    }
    if(ImGui::MenuItem("Reset Layout Preferences")){
        if(vault)g_VaultLayouts.fill(SL::Mode::Wide);else g_ClearLayouts.fill(SL::Mode::Wide);
        changed=true;
    }
    if(changed)SaveClearUiSettings();
    return changed;
}
static void CompletionHeadingInteraction(bool& expanded, SL::Mode& mode,LayoutSection section,const char* extraTip=nullptr){
    const auto target=AlterEgo::CompletionTheme::BeginHeadingTarget("##section_heading_target");
    if(ImGui::IsItemClicked(ImGuiMouseButton_Left)){expanded=!expanded;SaveClearUiSettings();}
    if(ImGui::IsItemHovered()){
        std::string hint="Right-click to change section layout ("+std::string(SL::Name(mode))+")";
        if(extraTip&&*extraTip)hint+="\n"+std::string(extraTip);
        AlterEgo::UI::Hint(hint.c_str());
    }
    AlterEgo::UI::EntityContext("##section_layout",[&]{if(SectionLayoutMenu(mode,section))SaveClearUiSettings();});
    AlterEgo::CompletionTheme::EndHeadingTarget(target);
}
static bool RenderVaultSectionToggle(int index, const char* title,
                                     const char* suffix,
                                     const char* summary,
                                     bool summaryComplete,std::chrono::system_clock::time_point seasonEnd) {
    LoadClearUiSettings();
    ImGui::PushID("VaultSection");
    ImGui::PushID(index);
    if (AlterEgo::CompletionTheme::CenteredSectionToggle(
            g_VaultOpen[index], title)) {
        g_VaultOpen[index] = !g_VaultOpen[index];
        SaveClearUiSettings();
    }
    AlterEgo::CompletionTheme::SectionHeading(title, suffix, summary,
        AlterEgo::CompletionTheme::Text(summaryComplete));
    // The heading is a single invisible layout item, so the season's exact
    // end timestamp can be shown on hover without adding visible clutter.
    std::string seasonTip;
    if (index == 2 && seasonEnd != std::chrono::system_clock::time_point{}) {
        const std::time_t tt = std::chrono::system_clock::to_time_t(seasonEnd);
        std::tm utc{};
#ifdef _WIN32
        gmtime_s(&utc, &tt);
#else
        gmtime_r(&tt, &utc);
#endif
        char when[64]{};
        if (std::strftime(when, sizeof(when), "%a %b %d, %Y at %H:%M UTC", &utc))
            seasonTip="Wizard's Vault season ends: "+std::string(when);
    }
    CompletionHeadingInteraction(g_VaultOpen[index],g_VaultLayouts[index],LayoutSection::Vault,seasonTip.c_str());
    ImGui::PopID();
    ImGui::PopID();
    return g_VaultOpen[index];
}
struct ForecastTile { std::string name,metadata,tooltip; std::vector<std::string> chips; std::string reference; };
static void RenderForecastTiles(const char* id,const std::vector<ForecastTile>& tiles,SL::Mode mode,int maxColumns,float rightPad=0,const char* groupLabel=nullptr,float labelGutter=0){
    namespace CT=AlterEgo::CompletionTheme;
    if(tiles.empty())return;
    ImGui::PushID(id);
    const float scale=ImGui::GetFontSize()/13.0f,pad=4.0f*scale,gap=3.0f*scale;
    const float line=ImGui::GetTextLineHeight(),chipH=line+4.0f*scale;
    const ImVec2 origin=ImGui::GetCursorScreenPos();
    const float available=ImGui::GetContentRegionAvail().x-rightPad;
    const float subgroupPad=groupLabel?3.f*scale:0.f;
    const float gutter=groupLabel?std::min(labelGutter,std::max(0.f,available*.25f)):0.f;
    const float width=available-gutter-2*subgroupPad;
    if(width<=1.0f){ImGui::PopID();return;}
    auto* draw=ImGui::GetWindowDrawList();
    std::vector<SL::Card> cards;
    for(size_t i=0;i<tiles.size();++i){
        const auto& tile=tiles[i];
        float minimum=MeasureCompletionText(tile.name.c_str()).x+2*pad;
        if(!tile.metadata.empty())minimum+=gap+MeasureCompletionText(tile.metadata.c_str()).x;
        // Prefer at least two chips beside the title; remaining chips may
        // wrap. A single recommended scale keeps its natural width.
        for(size_t j=0;j<std::min<size_t>(2,tile.chips.size());++j)
            minimum+=gap+MeasureCompletionText(tile.chips[j].c_str()).x+2*pad;
        cards.push_back({i,minimum,false,true});
    }
    const auto layout=SL::Pack(cards,width,gap,SL::Limit(mode,maxColumns));
    std::vector<float> rowHeights(layout.rows,0.0f);
    struct Geometry{SL::Layout chips;float labelWidth,metadataX,inner;};
    std::vector<Geometry> geoms;
    for(const auto& item:layout.cards){
        const auto& tile=tiles[item.index];
        const float inner=std::max(1.0f,item.width-2*pad);
        const float nameW=MeasureCompletionText(tile.name.c_str()).x;
        const float metaW=tile.metadata.empty()?0.0f:MeasureCompletionText(tile.metadata.c_str()).x+gap;
        std::vector<SL::Card> chipMeasures;
        for(size_t j=0;j<tile.chips.size();++j)
            chipMeasures.push_back({j,MeasureCompletionText(tile.chips[j].c_str()).x+2*pad,true,true});
        const float reserved=std::min(inner,nameW+metaW+(tile.chips.empty()?0.f:gap));
        auto cp=SL::Pack(chipMeasures,inner,gap,0,true,reserved);
        float firstChip=inner;
        for(const auto& chip:cp.cards)if(chip.row==0)firstChip=std::min(firstChip,chip.x-gap);
        const float metaX=std::max(0.f,firstChip-metaW);
        const float labelWidth=std::max(0.f,tile.metadata.empty()?firstChip:metaX);
        const int rows=std::max(1,cp.rows);
        const float height=2*pad+rows*chipH+(rows-1)*gap;
        rowHeights[item.row]=std::max(rowHeights[item.row],height);
        geoms.push_back({std::move(cp),labelWidth,metaX,inner});
    }
    float height=0.f;
    for(float rowHeight:rowHeights)height+=rowHeight;
    if(layout.rows>1)height+=(layout.rows-1)*gap;
    if(groupLabel&&gutter>0.f&&height>0.f){
        draw->AddRectFilled(origin,ImVec2(origin.x+available,origin.y+height+2*subgroupPad),CT::kForecastSubgroup,3.f);
        const float y=origin.y+subgroupPad+(height-line)*.5f;
        AlterEgo::UI::DrawEllipsizedText(draw,ImVec2(origin.x+subgroupPad,y),ImVec2(origin.x+subgroupPad+gutter-gap,y+line),CT::kForecastHeading,groupLabel);
    }
    ImGui::BeginGroup();
    ImGui::SetCursorScreenPos(ImVec2(origin.x,origin.y+subgroupPad));
    CT::RenderPackedRows(layout,rowHeights,gap,gutter+subgroupPad,
        [&](const SL::Placement& item,size_t i,float rowHeight){
        const auto& tile=tiles[item.index];const auto& g=geoms[i];
        const ImVec2 a=ImGui::GetCursorScreenPos(),b(a.x+item.width,a.y+rowHeight);
        draw->AddRectFilled(a,b,CT::kForecastTile,3.f);
        draw->PushClipRect(a,b,true);
        const float textY=a.y+pad+(chipH-line)*.5f;
        AlterEgo::UI::DrawEllipsizedText(draw,ImVec2(a.x+pad,textY),ImVec2(a.x+pad+g.labelWidth,textY+line),CT::kAvailableText,tile.name);
        if(!tile.metadata.empty())draw->AddText(ImVec2(a.x+pad+g.metadataX,textY),CT::kMetaText,tile.metadata.c_str());
        for(const auto& chip:g.chips.cards){
            const ImVec2 cmin(a.x+pad+chip.x,a.y+pad+chip.row*(chipH+gap)),cmax(cmin.x+chip.width,cmin.y+chipH);
            draw->AddRectFilled(cmin,cmax,CT::kForecastChip,2.0f);
            const auto& text=tile.chips[chip.index];
            draw->PushClipRect(cmin,cmax,true);
            draw->AddText(ImVec2(cmin.x+std::max(0.0f,(chip.width-MeasureCompletionText(text.c_str()).x)*.5f),cmin.y+(chipH-line)*.5f),CT::kAvailableText,text.c_str());
            draw->PopClipRect();
        }
        draw->PopClipRect();
        ImGui::PushID(static_cast<int>(item.index));
        ImGui::InvisibleButton("##forecast",ImVec2(item.width,rowHeight));
        if(ImGui::IsItemHovered())AlterEgo::UI::TitledTooltip(tile.tooltip);
        AlterEgo::UI::EntityContext("##forecast_actions",[&]{AchievementReferenceActions(tile.reference.empty()?tile.name:tile.reference);});
        ImGui::PopID();
    }
    );
    if(subgroupPad>0.f){
        ImGui::SetCursorScreenPos(ImVec2(origin.x,origin.y+height+2*subgroupPad));
        ImGui::Dummy(ImVec2(available,0));
    }
    ImGui::EndGroup();ImGui::PopID();
}
static bool ForecastHeading(const std::string& label,bool* expanded,float rightPad){
    namespace CT=AlterEgo::CompletionTheme;
    const auto origin=ImGui::GetCursorScreenPos();
    const float scale=ImGui::GetFontSize()/13.f,line=ImGui::GetTextLineHeight();
    const float height=line+4.f*scale,width=std::max(1.f,ImGui::GetContentRegionAvail().x-rightPad);
    ImGui::InvisibleButton("##forecast_heading",ImVec2(width,height));
    auto* draw=ImGui::GetWindowDrawList();
    const float gutter=expanded?15.f*scale:0.f;
    if(expanded)AlterEgo::UI::DrawDisclosureChevron(draw,ImVec2(origin.x+6.f*scale,origin.y+height*.5f),*expanded,CT::kForecastHeading,scale);
    AlterEgo::UI::DrawEllipsizedText(draw,ImVec2(origin.x+gutter,origin.y+(height-line)*.5f),
        ImVec2(origin.x+width,origin.y+(height+line)*.5f),CT::kForecastHeading,label);
    if(expanded&&ImGui::IsItemClicked(ImGuiMouseButton_Left)){*expanded=!*expanded;SaveClearUiSettings();}
    if(ImGui::IsItemHovered()){
        ImGui::BeginTooltip();
        AlterEgo::UI::TooltipLine(label.c_str(),AlterEgo::UI::TooltipTitle);
        AlterEgo::UI::CompletionEvidenceLine(AlterEgo::UI::CompletionEvidence::Unverified,"Unverified rotation forecast; completion unknown.");
        ImGui::EndTooltip();
    }
    return !expanded||*expanded;
}
template<class Render>
static void RenderForecastGroup(const char* id,const std::string& label,bool* expanded,Render render){
    ImGui::PushID(id);
    const float scale=ImGui::GetFontSize()/13.f;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,ImVec2(ImGui::GetStyle().ItemSpacing.x,3.f*scale));
    AlterEgo::CompletionTheme::RenderContentGroup([&](float pad){
        if(ForecastHeading(label,expanded,pad))render(pad);
    },{10.f,3.f,AlterEgo::CompletionTheme::kForecastGroup});
    ImGui::PopStyleVar();ImGui::PopID();
}
static void RenderFractalForecast(const ClearsRotation::FractalSet& set,SL::Mode mode,const std::string& label,bool* expanded=nullptr){
    RenderForecastGroup("fractal_forecast",label,expanded,[&](float pad){
    std::vector<ForecastTile> daily,rec;
    for(const auto& name:set.dailies){
        ForecastTile tile{name,"",FractalScales::DailyTooltip(name)+"\nUnverified forecast",{}};
        for(int value:FractalScales::AllScales(name))tile.chips.push_back(std::to_string(value));
        if(tile.chips.empty())tile.chips.push_back("?");
        daily.push_back(std::move(tile));
    }
    for(size_t i=0;i<set.recScales.size();++i){
        const std::string name=set.recNames[i],tier="T"+std::to_string(i+1),scale=std::to_string(set.recScales[i]);
        rec.push_back({name,tier,"Recommended - "+name+"\n"+tier+" scale "+scale+"\nSpecific scale required; unverified forecast",{scale}});
    }
    const char* recLabel=mode==SL::Mode::Narrow?"Recommended":"Rec";
    const float gutter=std::max(MeasureCompletionText("Daily").x,MeasureCompletionText(recLabel).x)+8.f*ImGui::GetFontSize()/13.f;
    RenderForecastTiles("daily",daily,mode,3,pad,"Daily",gutter);
    RenderForecastTiles("rec",rec,mode,3,pad,recLabel,gutter);
    });
}
static void RenderBountyForecast(int set,SL::Mode mode,const std::string& label,bool* expanded=nullptr){
    RenderForecastGroup("bounty_forecast",label,expanded,[&](float pad){
    if(set<0||!AlterEgo::WikiRotations::Current().raidForecastSafe){ImGui::TextDisabled("Forecast unavailable: today's rotation could not be matched.");return;}
    std::vector<ForecastTile> tiles;
    for(int col=0;col<4;++col){
        const std::string name=ClearsRotation::BountyName(set,col);
        auto wing=BountyBossToWing(name);auto strike=BountyToStrikeName(name);
        const auto display=wing?AlterEgo::RaidEncounterCatalog::Display(name):AlterEgo::StrikeDisplayName(strike.empty()?name:strike);
        const std::string category=wing?BountyWingFullName(wing):AlterEgo::StrikePickerCategory(strike.empty()?name:strike);
        tiles.push_back({display,wing?BountyWingShortName(wing):"",name+"\n"+category+"\nUnverified forecast",{},name});
    }
    RenderForecastTiles("bounties",tiles,mode,4,pad);
    });
}

static std::string ClearCompletionSummary(bool verified,size_t done,size_t total){
    if(!verified) return "Unverified";
    return std::to_string(done)+" / "+std::to_string(total)+" completed";
}
static bool RenderClearSectionToggle(int index, const char* title,
                                     const char* suffix,
                                     const char* summary = nullptr,
                                     bool summaryComplete = false) {
    LoadClearUiSettings();
    ImGui::PushID(index);
    if (AlterEgo::CompletionTheme::CenteredSectionToggle(
            g_ClearOpen[index], title)) {
        g_ClearOpen[index] = !g_ClearOpen[index];
        SaveClearUiSettings();
    }
    AlterEgo::CompletionTheme::SectionHeading(title, suffix, summary,
        summary ? AlterEgo::CompletionTheme::Text(summaryComplete)
                : AlterEgo::CompletionTheme::kMetaText);
    const LayoutSection kinds[]={LayoutSection::Fractals,LayoutSection::Bounties,LayoutSection::Objectives,LayoutSection::Wings};
    CompletionHeadingInteraction(g_ClearOpen[index],g_ClearLayouts[index],kinds[index]);
    ImGui::PopID();
    return g_ClearOpen[index];
}
static std::string UpcomingBountyLabel(const std::string& encounter,
                                       const std::vector<ClearEntry>& daily,
                                       int64_t utcNow, int64_t weeklyEndUtc,
                                       bool dailyProgressVerified,
                                       bool* dailyCompletedToday = nullptr) {
    if (dailyCompletedToday) *dailyCompletedToday = false;
    if(dailyProgressVerified){
        std::vector<std::string> names;for(const auto& entry:daily)names.push_back(entry.name);
        const int matched=ClearsRotation::FindDailyBountySet(names);
        if(matched<0||matched!=ClearsRotation::BountySet(utcNow))return "";
    }
    const std::string date = ClearsRotation::NextBountyDate(
        encounter, utcNow, weeklyEndUtc);
    if (date.empty()) return "";

    // Only check today's DAILY achievement, never the weekly encounter bit.
    const int64_t todayUtc = ClearsRotation::FloorDay(utcNow) * ClearsRotation::kDay;
    if (dailyProgressVerified && dailyCompletedToday && date == ClearsRotation::BountyDateLabel(todayUtc)) {
        const std::string boss = ClearsRotation::Normalize(encounter);
        for (const auto& entry : daily) {
            if (ClearsRotation::Normalize(entry.name) == boss && entry.done) {
                *dailyCompletedToday = true;
                break;
            }
        }
    }
    return date;
}

static void RenderDailyFractalSection(const std::string& dailyResetStr, const std::vector<ClearEntry>& dailyFractals,
    const std::vector<std::string>& priorT4Names, bool rolloverPending,
    int64_t utcNow, int64_t dailyEpoch, bool fractalVerified) {
    // ---- Daily Fractals ----
    {
        char suffix[64];
        snprintf(suffix, sizeof(suffix), "(resets in %s)", dailyResetStr.c_str());
        const auto count = std::count_if(dailyFractals.begin(),dailyFractals.end(),[](const auto& e){return e.done;});
        const auto summary = ClearCompletionSummary(fractalVerified,count,dailyFractals.size());
        if (!RenderClearSectionToggle(0, "Daily Fractals", suffix, summary.c_str(),
            fractalVerified && !dailyFractals.empty() && count==dailyFractals.size())) return;
    }

    if (dailyFractals.empty()) {
        if (fractalVerified) ImGui::TextDisabled("  No current objectives");
        else if (rolloverPending) {
            // The hard-coded date anchor can drift. Only derive a forecast
            // from yesterday's verified three T4 objectives, if available.
            const auto* forecast = ClearsRotation::NextFractalsFromLive(
                priorT4Names);
            if (forecast) {
                RenderFractalForecast(*forecast,g_ClearLayouts[0],"Forecast from yesterday (unverified)");
            } else {
                ImGui::TextDisabled("  Today's daily API schedule is pending.");
            }
        } else {
            ImGui::TextDisabled("  No data");
        }
    } else {
        ImGui::Indent(4.0f);
        // Build three daily map cards, then a fourth Recommended card.
        // Status comes from the existing native achievement completion data.
        std::vector<DailyFractalCard> cards;
        for (const auto& e : dailyFractals) {
            int tier = -1;
            if      (e.tier == "T1") tier = 0;
            else if (e.tier == "T2") tier = 1;
            else if (e.tier == "T3") tier = 2;
            else if (e.tier == "T4") tier = 3;
            if (tier < 0) continue;
            const std::string name = ShortenFractalName(e.name);
            auto it = std::find_if(cards.begin(), cards.end(),
                [&](const DailyFractalCard& c) { return c.title == name; });
            if (it == cards.end()) {
                cards.emplace_back();
                cards.back().title = name;
                it = cards.end() - 1;
            }
            it->entries[tier] = &e;
        }
        std::sort(cards.begin(), cards.end(),
            [](const DailyFractalCard& a, const DailyFractalCard& b) {
                return a.title < b.title;
            });
        DailyFractalCard recommended;
        recommended.title = "Recommended";
        recommended.recommended = true;
        std::vector<const ClearEntry*> recs;
        for (const auto& e : dailyFractals)
            if (e.tier == "Rec") recs.push_back(&e);
        std::sort(recs.begin(), recs.end(),
            [](const ClearEntry* a, const ClearEntry* b) {
                return RecommendedFractalScale(*a) < RecommendedFractalScale(*b);
            });
        for (const ClearEntry* e : recs) {
            const int scale = RecommendedFractalScale(*e);
            int slot = scale >= 1 && scale <= 75 ? (scale - 1) / 25 : -1;
            if (slot < 0 || recommended.entries[slot]) {
                // Unknown/duplicate scales: keep the entry visible rather
                // than overwriting another scale or inventing a tier.
                slot = -1;
                for (int t = 0; t < 3; ++t)
                    if (!recommended.entries[t]) { slot = t; break; }
            }
            if (slot < 0) continue;
            recommended.entries[slot] = e;
            recommended.labels[slot] = scale ? std::to_string(scale) : "?";
        }
        for (int t = 0; t < 4; ++t) {
            const std::string tier = "T" + std::to_string(t + 1);
            for (auto& card : cards) card.labels[t] = tier;
            if (t < 3 && recommended.labels[t].empty())
                recommended.labels[t] = "?";
        }
        cards.push_back(std::move(recommended));
        RenderDailyFractalCards(cards, fractalVerified,
                                g_ClearsHideComplete && fractalVerified,g_ClearLayouts[0]);

        // Uncategorized fractals (no tier) — show as plain rows
        for (const auto& e : dailyFractals) {
            if (!e.tier.empty() || (g_ClearsHideComplete && (fractalVerified||e.completionKnown) && e.done)) continue;
            ImGui::Text("  ");
            ImGui::SameLine();
            ImGui::PushID(static_cast<int>(e.id));
            RenderClearStatus(fractalVerified||e.completionKnown, e.done, e.name.c_str());
            AlterEgo::UI::EntityContext("##fractal_other_actions",[&]{AchievementReferenceActions(e.name,e.id);});
            ImGui::PopID();
        }
        ImGui::Unindent(4.0f);
    }
    // The matched rotation needs current public schedule membership, not
    // confirmed private completion. Never forecast from pre-grace prior-day rows.
    if (!dailyFractals.empty() && utcNow >= dailyEpoch + ClearsReset::kResetBufferSeconds && g_ShowFractalNextResets) {
        std::vector<std::string> todaysT4;
        for (const auto& e : dailyFractals)
            if (e.tier == "T4")
                todaysT4.push_back(ShortenFractalName(e.name));
        const auto* next = ClearsRotation::NextFractalsFromLive(todaysT4);
        const std::string date = ClearsRotation::BountyDateLabel(
            (ClearsRotation::FloorDay(utcNow) + 1) * ClearsRotation::kDay);
        ImGui::Spacing();
        if(next)RenderFractalForecast(*next,g_ClearLayouts[0],"Next Reset - "+date+" (unverified)",&g_FractalForecastOpen);
        else RenderForecastGroup("fractal_forecast","Next Reset - "+date+" (unverified)",&g_FractalForecastOpen,[&](float){
            ImGui::TextDisabled("Forecast unavailable: today's rotation could not be matched.");
        });
    }
}

static void RenderDailyBountySection(const std::string& dailyResetStr, const std::vector<ClearEntry>& dailyBounties,
    bool rolloverPending, int64_t utcNow, int64_t dailyEpoch, bool bountyVerified) {
    // ---- Daily Raid Bounties ----
    {
        char suffix[64];
        snprintf(suffix, sizeof(suffix), "(resets in %s)", dailyResetStr.c_str());
        const auto completed = std::count_if(dailyBounties.begin(),dailyBounties.end(),[](const auto& e){return e.done;});
        const auto summary = ClearCompletionSummary(bountyVerified,completed,dailyBounties.size());
        if (!RenderClearSectionToggle(1, "Daily Raid Bounties",
            suffix,summary.c_str(),
            bountyVerified && !dailyBounties.empty() && completed==dailyBounties.size())) return;
    }

    if (dailyBounties.empty()) {
        if (bountyVerified) ImGui::TextDisabled("  No current objectives");
        else if (rolloverPending) {
            const int rotation = ClearsRotation::BountySet(utcNow);
            RenderBountyForecast(rotation,g_ClearLayouts[1],"Rotation forecast (unverified)");
        } else {
            ImGui::TextDisabled("  No data");
        }
    } else {
        ImGui::Indent(4.0f);
        float availW = ImGui::GetContentRegionAvail().x - 4.0f;
        float gapBnty = 6.0f;
        float minBounty=125.0f*ImGui::GetFontSize()/13.0f;
        for(const auto& entry:dailyBounties){
            if(g_ClearsHideComplete&&(bountyVerified||entry.completionKnown)&&entry.done)continue;
            std::string name=entry.name;
            if(name.rfind("Raid Bounty: ",0)==0)name=name.substr(13);
            if(BountyBossToWing(name))name=AlterEgo::RaidEncounterCatalog::Display(name);
            else if(auto strike=BountyToStrikeName(name);!strike.empty())name=AlterEgo::StrikeDisplayName(strike);
            minBounty=std::max(minBounty,MeasureCompletionText(name.c_str()).x+55.0f*ImGui::GetFontSize()/13.0f);
        }
        const int bountyColumns=SL::Columns(g_ClearLayouts[1],availW,minBounty,gapBnty,4);
        float halfWBnty = std::max(1.0f,(availW-gapBnty*(bountyColumns-1))/bountyColumns);
        size_t visibleCount = 0;
        for (const auto& e : dailyBounties)
            if (!g_ClearsHideComplete || !(bountyVerified||e.completionKnown) || !e.done) ++visibleCount;
        std::vector<SL::Card> measures;
        for(size_t i=0;i<dailyBounties.size();++i)
            if(!g_ClearsHideComplete||!(bountyVerified||dailyBounties[i].completionKnown)||!dailyBounties[i].done)
                measures.push_back({i,halfWBnty,true,true});
        const auto packed=SL::Pack(measures,availW,gapBnty,bountyColumns);
        AlterEgo::CompletionTheme::RenderPackedRows(packed,
            std::vector<float>(packed.rows,std::max(24.f,ImGui::GetTextLineHeight()+6.f)),
            ImGui::GetStyle().ItemSpacing.y,0.f,[&](const SL::Placement& cell,size_t,float){
            const auto& e = dailyBounties[cell.index];
            std::string display = e.name;
            if (display.find("Raid Bounty: ") == 0)
                display = display.substr(13);

            uint32_t wingId = BountyBossToWing(display);
            std::string strikeName = wingId ? std::string() : BountyToStrikeName(display);
            std::string subtitle;
            if (wingId) {
                display=AlterEgo::RaidEncounterCatalog::Display(display);
                const char* wingShort = BountyWingShortName(wingId);
                const char* wingFull  = BountyWingFullName(wingId);
                if (wingShort && *wingShort) { subtitle = wingShort; }
                if (wingFull && *wingFull) {
                    if (!subtitle.empty()) subtitle += " \xC2\xB7 ";
                    subtitle += wingFull;
                }
                if (subtitle.empty()) subtitle = "Raid Bounty";
            } else if (!strikeName.empty()) {
                display = AlterEgo::StrikeDisplayName(strikeName);
                subtitle = AlterEgo::StrikePickerCategory(strikeName);
            } else {
                subtitle = "Raid Bounty";
            }

            ImGui::PushID(static_cast<int>(e.id));
            RenderClearBanner(display, subtitle,
                bountyVerified||e.completionKnown, e.done,
                /*tooltip*/ nullptr, /*widthOverride*/ cell.width,
                "",e.name.c_str(),false,e.id,wingId?BountyWingShortName(wingId):"");
            ImGui::PopID();

        });
        if (visibleCount == 0)
            ImGui::TextDisabled("  All daily bounties completed.");
        ImGui::Unindent(4.0f);
    }
    if(g_ShowBountyNextReset&&!dailyBounties.empty()&&utcNow>=dailyEpoch+ClearsReset::kResetBufferSeconds){
        std::vector<std::string> names;for(const auto& entry:dailyBounties)names.push_back(entry.name);
        const int current=ClearsRotation::FindDailyBountySet(names);
        const auto date=ClearsRotation::BountyDateLabel((ClearsRotation::FloorDay(utcNow)+1)*ClearsRotation::kDay);
        ImGui::Spacing();RenderBountyForecast(current<0?-1:(current+1)%12,g_ClearLayouts[1],"Next Reset - "+date+" (unverified)",&g_BountyForecastOpen);
    }
}

static void RenderWeeklyStrikeSection(const std::string& weeklyResetStr, const ClearEntry& weeklyStrikes,
    const std::vector<ClearEntry>& dailyBounties, int64_t utcNow,
    int64_t weeklyEndUtc, bool bountyVerified, bool strikesVerified) {
    // ---- Weekly Strikes ----
    strikesVerified=strikesVerified||weeklyStrikes.completionKnown;
    {
        char suffix[64];
        snprintf(suffix, sizeof(suffix), "(resets in %s)", weeklyResetStr.c_str());
        size_t completed = 0;
        const size_t total = weeklyStrikes.bitNames.size();
        const bool known = strikesVerified && weeklyStrikes.id != 0 && weeklyStrikes.bitDone.size() == total;
        if (known) completed = std::count(weeklyStrikes.bitDone.begin(),weeklyStrikes.bitDone.end(),true);
        const auto summary = ClearCompletionSummary(known,completed,total);
        if (!RenderClearSectionToggle(2, "Weekly Strikes",
            suffix,summary.c_str(),known && total>0 && completed==total)) return;
    }

    if (weeklyStrikes.id == 0) {
        if(strikesVerified)ImGui::TextDisabled("  No current objectives");
        else ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "  No data");
    } else {
        ImGui::Indent(4.0f);
        // Use the same native measured grid as the daily bounty cells.
        // All 14 completion bits retain their original identities.
        const float gridWidth = ImGui::GetContentRegionAvail().x;
        const float strikeGap=ImGui::GetStyle().CellPadding.x*2;
        float minStrike=155.0f*ImGui::GetFontSize()/13.0f;
        for(size_t i=0;i<weeklyStrikes.bitNames.size();++i){
            if(g_ClearsHideComplete&&strikesVerified&&i<weeklyStrikes.bitDone.size()&&weeklyStrikes.bitDone[i])continue;
            const auto& name=weeklyStrikes.bitNames[i];
            const auto date=UpcomingBountyLabel(ClearsRotation::Normalize(name)=="guardiansglade"?"Kela":name,dailyBounties,utcNow,weeklyEndUtc,bountyVerified);
            minStrike=std::max(minStrike,MeasureCompletionText(AlterEgo::StrikeDisplayName(name).c_str()).x+
                (date.empty()?0.0f:MeasureCompletionText((" - "+date).c_str()).x)+30.0f);
        }
        const int strikeColumns=SL::Columns(g_ClearLayouts[2],gridWidth,minStrike,strikeGap,3);
        const float strikeWidth=std::max(1.f,(gridWidth-strikeGap*(strikeColumns-1))/strikeColumns);
        size_t shown = 0;
        std::vector<size_t> pickerOrder;
        pickerOrder.reserve(weeklyStrikes.bitNames.size());
        for (size_t i = 0; i < weeklyStrikes.bitNames.size(); ++i)
            pickerOrder.push_back(i);
        // Presentation order only: original achievement indices remain intact.
        std::stable_sort(pickerOrder.begin(), pickerOrder.end(),
            [&weeklyStrikes](size_t left, size_t right) {
                return AlterEgo::StrikePickerOrder(weeklyStrikes.bitNames[left]) <
                       AlterEgo::StrikePickerOrder(weeklyStrikes.bitNames[right]);
            });

        std::vector<SL::Card> measures;
        const size_t nexusIndex=weeklyStrikes.bitNames.size();
        for(const size_t i:pickerOrder){
            if(g_ClearsHideComplete&&strikesVerified&&i<weeklyStrikes.bitDone.size()&&weeklyStrikes.bitDone[i])continue;
            measures.push_back({i,strikeWidth,true,true});
            ++shown;
        }
        measures.push_back({nexusIndex,strikeWidth,true,true});
        const auto packed=SL::Pack(measures,gridWidth,strikeGap,strikeColumns);
        AlterEgo::CompletionTheme::RenderPackedRows(packed,
            std::vector<float>(packed.rows,std::max(24.f,ImGui::GetTextLineHeight()+6.f)),
            ImGui::GetStyle().ItemSpacing.y,0.f,[&](const SL::Placement& cell,size_t,float){
                const size_t i=cell.index;
                if(i==nexusIndex){
                    // Nexus is a visual cell, not a fifteenth verified achievement bit.
                    ImGui::PushID("vloxx");
                    RenderClearBanner(g_ClearLayouts[2]==SL::Mode::Narrow?"Nexus of Eternity":"Nexus", "Visions of Eternity",
                        false,false,"Vloxx. Weekly clear not verified because the 14-bit Weekly Raid Encounters achievement excludes Nexus of Eternity.",
                        cell.width,"","Nexus of Eternity");
                    ImGui::PopID();
                    return;
                }
                const bool bitDone = i < weeklyStrikes.bitDone.size() && weeklyStrikes.bitDone[i];

                const std::string& name = weeklyStrikes.bitNames[i];
                // Display aliases only: never change the source achievement
                // name, bit index, theme, or bounty matching.
                const std::string normalized = ClearsRotation::Normalize(name);
                const bool isKela = normalized == "guardiansglade";
                const std::string displayName = AlterEgo::StrikeDisplayName(name,g_ClearLayouts[2]!=SL::Mode::Narrow);

                // One full encounter title, then its raid picker category;
                // never include historical map/zone locations.
                const char* fullTitle = isKela ? "Guardian's Glade" : name.c_str();
                const char* description = isKela
                    ? "Kela, Seneschal of Waves. Weekly completion is from Guardian's Glade."
                    : nullptr;
                const std::string subtitle = AlterEgo::StrikePickerCategory(name);
                bool dailyCompletedToday = false;
                const std::string date = UpcomingBountyLabel(
                    isKela ? "Kela" : name, dailyBounties,
                    utcNow, weeklyEndUtc, bountyVerified, &dailyCompletedToday);

                ImGui::PushID((int)i);
                RenderClearBanner(displayName, subtitle,
                    strikesVerified && i < weeklyStrikes.bitDone.size(), bitDone,
                    /*tooltip*/ description,
                    /*widthOverride*/ cell.width,
                    date,
                    /*fullTooltipTitle*/ fullTitle, dailyCompletedToday,weeklyStrikes.id);
                ImGui::PopID();
        });
        if (shown == 0)
            ImGui::TextDisabled("  All weekly raid encounter objectives completed.");

        ImGui::Unindent(4.0f);
    }
}

static void RenderWeeklyRaidSection(const std::string& weeklyResetStr, const std::vector<ClearEntry>& weeklyWings,
    const std::vector<ClearEntry>& dailyBounties, int64_t utcNow,
    int64_t weeklyEndUtc, bool bountyVerified, bool raidsVerified) {
    // ---- Weekly Raids ----
    {
        char suffix[64];
        snprintf(suffix, sizeof(suffix), "(resets in %s)", weeklyResetStr.c_str());
        size_t completed = 0, total = 0;
        bool known = raidsVerified && !weeklyWings.empty();
        for (const auto& wing : weeklyWings) {
            known = known && wing.bitNames.size()==wing.bitDone.size();
            for (size_t i = 0; i < wing.bitNames.size(); ++i)
                if (!ShortenEncounterName(wing.bitNames[i]).empty()) {
                    ++total;
                    if (i < wing.bitDone.size() && wing.bitDone[i]) ++completed;
                }
        }
        const auto summary = ClearCompletionSummary(known,completed,total);
        if (!RenderClearSectionToggle(3, "Weekly Raids",
            suffix,summary.c_str(),known && total>0 && completed==total)) return;
    }

    if (weeklyWings.empty()) {
        if(raidsVerified)ImGui::TextDisabled("  No current objectives");
        else ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "  No data");
    } else {
        ImGui::Indent(4.0f);
        uint32_t embWingId = CurrentEmboldenedWingId();
        uint32_t cotmWingId = CurrentCallOfTheMistsWingId();
        size_t visibleWings = 0;
        for (const auto& wing : weeklyWings) {
            std::string cleanName = CleanWingName(wing.name);
            const char* shortW = WingShortName(wing.id);

            // Build chip list, skipping progress-only bits (empty short name)
            std::vector<WingEncChip> chips;
            int doneCount = 0, totalCount = 0;
            for (size_t i = 0; i < wing.bitNames.size(); i++) {
                std::string shortEnc = ShortenEncounterName(wing.bitNames[i]);
                if (shortEnc.empty()) continue; // skip
                bool bitDone = (i < wing.bitDone.size()) ? wing.bitDone[i] : false;
                ++totalCount;
                if (bitDone) ++doneCount;
                if (g_ClearsHideComplete && (raidsVerified||wing.completionKnown) && bitDone) continue;
                WingEncChip c;
                c.label = g_ClearLayouts[3]==SL::Mode::Narrow?AlterEgo::RaidEncounterCatalog::Display(wing.bitNames[i],false):shortEnc;
                c.fullName = wing.bitNames[i];
                if(const auto* encounter=AlterEgo::RaidEncounterCatalog::Find(c.fullName))c.canonicalName=encounter->canonical;
                c.done = bitDone;
                c.verified = (raidsVerified||wing.completionKnown) && i < wing.bitDone.size();
                c.bitIndex = i;
                c.parentAchievement = wing.id;
                c.secondary = IsSecondaryRaidEncounter(shortEnc);
                const std::string& bountyKey=wing.bitNames[i];
                c.bountyDate = UpcomingBountyLabel(bountyKey, dailyBounties,
                    utcNow, weeklyEndUtc, bountyVerified, &c.dailyCompletedToday);
                chips.push_back(c);
            }

            const bool wingVerified=(raidsVerified||wing.completionKnown) && wing.bitDone.size()==wing.bitNames.size();
            if (g_ClearsHideComplete && wingVerified && totalCount>0 && chips.empty()) continue;
            ++visibleWings;
            ImGui::PushID((int)wing.id);
            RenderWingBanner(shortW ? shortW : "",cleanName,wing.id,doneCount,totalCount,wingVerified,chips,
                wing.id==embWingId,wing.id==cotmWingId,g_ClearLayouts[3]);
            ImGui::PopID();
        }
        if (visibleWings == 0)
            ImGui::TextDisabled("  All weekly raids completed.");
        ImGui::Unindent(4.0f);
    }
}


void AlterEgo::CompletionViews::RenderVaultPeriods(const std::string& dailyResetStr,const std::string& weeklyResetStr,
    const NativeProgress::Period& daily,const NativeProgress::Period& weekly,const NativeProgress::Period& special,
    std::chrono::system_clock::time_point seasonEnd,const std::string& account,const std::array<int64_t,3>& ends){
    AlterEgo::VaultView::RenderPeriod(0, "Daily Objectives", dailyResetStr.c_str(), daily,seasonEnd,g_VaultHideComplete,g_ShowVaultAssistance,g_VaultLayouts[0],RenderVaultSectionToggle,account,ends[0]);

    ImGui::Spacing();
    ImGui::Separator();

    AlterEgo::VaultView::RenderPeriod(1, "Weekly Objectives", weeklyResetStr.c_str(), weekly,seasonEnd,g_VaultHideComplete,g_ShowVaultAssistance,g_VaultLayouts[1],RenderVaultSectionToggle,account,ends[1]);

    { // Always show Special, including pending/empty seasonal data.
        ImGui::Spacing();
        ImGui::Separator();
        std::string seasonLabel = "seasonal";
        if (seasonEnd != std::chrono::system_clock::time_point{}) {
            auto sNow = std::chrono::system_clock::now();
            if (seasonEnd > sNow) {
                auto rem = std::chrono::duration_cast<std::chrono::seconds>(seasonEnd - sNow).count();
                // Count calendar days remaining, consistent with the in-game
                // Wizard's Vault display; never show 0 while time remains.
                const int days = static_cast<int>((rem + 86399) / 86400);
                seasonLabel = std::to_string(days) +
                    (days == 1 ? " day remaining" : " days remaining");
            } else {
                seasonLabel = "ended";
            }
        }
        AlterEgo::VaultView::RenderPeriod(2, "Special Objectives", seasonLabel.c_str(), special,seasonEnd,g_VaultHideComplete,g_ShowVaultAssistance,g_VaultLayouts[2],RenderVaultSectionToggle,account,ends[2]);
    }
}
void AlterEgo::CompletionViews::RenderClearsSections(const std::string& dailyResetStr,const std::string& weeklyResetStr,
    const std::vector<ClearEntry>& dailyFractals,const std::vector<ClearEntry>& dailyBounties,
    const std::vector<ClearEntry>& weeklyWings,const ClearEntry& weeklyStrikes,
    const std::vector<std::string>& priorT4Names,const std::array<std::time_t,4>& sectionSuccess,
    bool rolloverPending,int64_t utcNow,int64_t dailyEpoch,int64_t weeklyEpoch){
    const int64_t weeklyEndUtc = weeklyEpoch + 7*86400;
    const auto verified = [&](size_t i) {
        return AlterEgo::SectionRefresh::VerifiedPeriod(sectionSuccess[i],utcNow,
            (i<2 ? dailyEpoch : weeklyEpoch)+ClearsReset::kResetBufferSeconds);
    };
    const bool fractalVerified=verified(0), bountyVerified=verified(1),
        raidsVerified=verified(2), strikesVerified=verified(3);

    // Match Vault: independent section renderers share one native scroll child.
    // Each section owns a distinct ID scope; saved section/layout indices remain unchanged.
    ImGui::PushID(AlterEgo::CompletionUIIds::DailyFractals);
    RenderDailyFractalSection(dailyResetStr,dailyFractals,priorT4Names,rolloverPending,utcNow,dailyEpoch,fractalVerified);
    ImGui::PopID();

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::PushID(AlterEgo::CompletionUIIds::DailyBounties);
    RenderDailyBountySection(dailyResetStr,dailyBounties,rolloverPending,utcNow,dailyEpoch,bountyVerified);
    ImGui::PopID();

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::PushID(AlterEgo::CompletionUIIds::WeeklyStrikes);
    RenderWeeklyStrikeSection(weeklyResetStr,weeklyStrikes,dailyBounties,utcNow,weeklyEndUtc,bountyVerified,strikesVerified);
    ImGui::PopID();

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::PushID(AlterEgo::CompletionUIIds::WeeklyRaids);
    RenderWeeklyRaidSection(weeklyResetStr,weeklyWings,dailyBounties,utcNow,weeklyEndUtc,bountyVerified,raidsVerified);
    ImGui::PopID();

}
bool ShowVaultAssistance() { LoadClearUiSettings(); return g_ShowVaultAssistance; }
void ToggleVaultAssistance() {
    LoadClearUiSettings();
    g_ShowVaultAssistance = !g_ShowVaultAssistance;
    SaveClearUiSettings();
}
bool VaultHideComplete() { LoadClearUiSettings(); return g_VaultHideComplete; }
bool ClearsHideComplete() { LoadClearUiSettings(); return g_ClearsHideComplete; }
bool ShowBountyNextReset(){LoadClearUiSettings();return g_ShowBountyNextReset;}
void ToggleBountyNextReset(){LoadClearUiSettings();g_ShowBountyNextReset=!g_ShowBountyNextReset;SaveClearUiSettings();}
bool ShowFractalNextResets() { LoadClearUiSettings(); return g_ShowFractalNextResets; }
void ToggleFractalNextResets() {
    LoadClearUiSettings();
    g_ShowFractalNextResets = !g_ShowFractalNextResets;
    SaveClearUiSettings();
}
void ToggleVaultHideComplete() {
    LoadClearUiSettings();
    g_VaultHideComplete = !g_VaultHideComplete;
    SaveClearUiSettings();
}
void ToggleClearsHideComplete() {
    LoadClearUiSettings();
    g_ClearsHideComplete = !g_ClearsHideComplete;
    SaveClearUiSettings();
}


