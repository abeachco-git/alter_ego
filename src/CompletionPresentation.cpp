#include "CompletionPresentation.h"
#include "Clears.h"
#include "ClearsRotation.h"
#include "UIContentMeasurementImGui.h"
#include "UIControls.h"
#include "RefreshUI.h"
#include <chrono>
#include <string>

// One bounded, render-thread text cache for the current visible completion
// page. Actual strings are the content keys; completion data is never cached.
// The main page lifecycle resets it on entering/leaving Clears or Vault.
static AlterEgo::UI::TextMeasurementCache<ImVec2> g_CompletionTextMeasurements;
void ResetCompletionMeasurements(){g_CompletionTextMeasurements.Reset();}
ImVec2 MeasureCompletionText(const char* text){
    return AlterEgo::UI::MeasureIntrinsicText(g_CompletionTextMeasurements,text);
}

// GW2's daily calendar rolls over at 00:00 UTC, independent of local time.
// Keep this single helper identical for Vault and Clears.
static void RenderGw2ServerDay() {
    const int64_t now = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    const std::string serverDay = ClearsRotation::BountyDateLabel(
        ClearsRotation::FloorDay(now) * ClearsRotation::kDay);
    ImGui::TextDisabled("GW2 Today: %s (UTC)", serverDay.c_str());
    if (ImGui::IsItemHovered())
        AlterEgo::UI::DetailTooltip("GW2 Today (UTC)",
            "Daily reset: 00:00 UTC. Weekly reset: Monday 07:30 UTC. GW2 Today can differ from your local date.");
}

// Same native content child and footer reservation as Compare, Inventory,
// Skinventory and Achievements. The day header is an ordinary anchored
// item in the main tab, not a redundant outer child window.
bool BeginCompletionResults(const char* id){
    RenderGw2ServerDay();
    ImGui::Separator();
    return AlterEgo::UI::BeginChild(id,ImVec2(0,-AlterEgo::RefreshUI::RowHeight()),false);
}

