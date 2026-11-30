#include <windows.h>
#include <algorithm>
#include <cctype>
#include <filesystem>
#include "SettingsView.h"
#include "AddonShared.h"
#include "GW2API.h"
#include "NativeAccounts.h"
#include "AutoRefreshPolicy.h"
#include "CharacterActivity.h"
#include "RefreshEngine.h"
#include "Commerce.h"
#include "SkinCache.h"
#include "PublicCatalog.h"
#include "WikiEventRuntime.h"
#include "BuildInfo.h"

namespace AlterEgo::SettingsView {
// List *.ttf filenames in <data>/fonts (created if missing). Returns bare filenames.
static std::vector<std::string> ScanFontFolder(std::string& outDir) {
    outDir = AlterEgo::GW2API::GetDataDirectory() + "/fonts";
    std::error_code ec; std::filesystem::create_directories(outDir, ec);
    std::vector<std::string> out;
    for (auto& e : std::filesystem::directory_iterator(outDir, ec)) {
        if (!e.is_regular_file()) continue;
        std::string name = e.path().filename().string();
        std::string lower = name;
        for (auto& ch : lower) ch = (char)tolower((unsigned char)ch);
        // Skip the bundled face's cache file — it's already listed as "Inter (bundled)".
        if (lower.size() > 4 && lower.substr(lower.size() - 4) == ".ttf")
            out.push_back(name);
    }
    std::sort(out.begin(), out.end());
    return out;
}

void Render(const Context& view) {
    ImGui::Text("Alter Ego");
    ImGui::TextDisabled("%s | File version %s", AlterEgo::BuildInfo::Channel(), AlterEgo::BuildInfo::FileVersion());
    if (ImGui::TreeNode("Build information##ae_build_info")) {
        ImGui::Text("Product version: %s", AlterEgo::BuildInfo::ProductVersion());
        ImGui::TextWrapped("Commit: %s", AlterEgo::BuildInfo::Commit());
        ImGui::TextWrapped("CI build: %s | Attempt: %s | Run: %s",
            AlterEgo::BuildInfo::RunNumber(), AlterEgo::BuildInfo::RunAttempt(), AlterEgo::BuildInfo::RunId());
        ImGui::TextDisabled("CI values of 0 indicate a local build.");
        ImGui::TreePop();
    }

    AlterEgo::NativeAccounts::RenderOptions();
    ImGui::Spacing();
    ImGui::Spacing();
    RenderSectionHeader("Automatic API Refresh", AlterEgo::UI::SectionGold);
    if (ImGui::Checkbox("Automatically refresh API data##ae_auto", &view.autoRefreshEnabled)) {
        AlterEgo::AutoRefreshPolicy::SetEnabled(view.autoRefreshEnabled);
        view.tickPublicCatalogs();
        view.savePreferences();
    }
    ImGui::Indent(16.0f);
    if (!view.autoRefreshEnabled) {
        ImGui::PushItemFlag(ImGuiItemFlags_Disabled, true);
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * 0.5f);
    }
    ImGui::TextDisabled("Characters, Bank, Shared inventory and Materials: 10 minutes while relevant views are open.");
    ImGui::TextDisabled("Legendary Armory: 30 minutes; login alone does not fetch.");
    if (ImGui::Checkbox("When specialization changes##ae_auto_spec", &view.autoRefreshOnSpecialization)){
        AlterEgo::CharacterActivity::SpecSignal()=view.autoRefreshOnSpecialization;view.savePreferences();
    }
    int objectiveMinutes=AlterEgo::RefreshEngine::ObjectiveMinutes();
    ImGui::SetNextItemWidth(100.0f);
    if(ImGui::InputInt("Objective tracking (minutes)##ae_objective_interval",&objectiveMinutes,1,5)){
        AlterEgo::RefreshEngine::SetObjectiveMinutes(objectiveMinutes);view.savePreferences();
    }
    if(ImGui::IsItemHovered())AlterEgo::UI::Hint("Pinned achievements, Clears and daily/weekly Wizard\'s Vault. General browsing and Special: 30 minutes.");
    if (!view.autoRefreshEnabled) {
        ImGui::PopStyleVar();
        ImGui::PopItemFlag();
    }
    ImGui::Unindent(16.0f);
    if(ImGui::TreeNode("Automatic refresh datasets")){
        using namespace AlterEgo::AutoRefreshPolicy;
        ImGui::TextDisabled("Excluded datasets can still be refreshed manually.");
        for(uint32_t i=0;i<static_cast<uint32_t>(Dataset::Count);++i){
            const auto dataset=static_cast<Dataset>(i);
            if(i==0||i==1||i==3||i==4||i==6){
                ImGui::Spacing();ImGui::TextDisabled("%s",i==0?"Character data":i==1?"Account ownership and achievements":i==3?"Public catalogs":i==4?"Completion trackers":"Inventory");
            }
            bool included=Included(dataset);
            if(ImGui::Checkbox(Labels[i],&included)){
                SetIncluded(dataset,included);
                if(dataset==Dataset::PublicCatalog)view.tickPublicCatalogs();
                view.savePreferences();
            }
        }
        ImGui::TreePop();
    }
    if (ImGui::Checkbox("Warn when live specialization differs from retrieved build##ae_warn_spec",
                        &view.warnStaleSpecialization))
        view.savePreferences();
    ImGui::TextDisabled("Trading Post prices: 60 minutes, selected item demand only; manual refresh bypasses TTL.");
    if(view.autoRefreshEnabled&&!AlterEgo::AutoRefreshPolicy::AccountAvailable())
        ImGui::TextDisabled("Automatic refresh paused until an account with a usable API key is linked.");
    ImGui::TextDisabled("Applies to automatic API refreshes across all tabs. Manual public retrieval does not require a key.");
    ImGui::TextDisabled("Manual Refresh bypasses ordinary freshness/cooldown; offline automatic refresh waits 10 minutes.");
    ImGui::TextDisabled("The GW2 API may still return cached equipment/build data.");
    RenderSectionHeader("Public reference catalogs", AlterEgo::UI::SectionGold);
    ImGui::TextDisabled("Item/skin discovery, upgrades, Vault, companions, stats, professions: 7 days. Dyes: 30 days.\nDemanded skills, traits, specializations and items: 7 days. Retry: 24h.");
    const auto publicData=AlterEgo::PublicCatalog::Get();
    ImGui::Text("Equipment upgrades: %zu",publicData->entries.size());
    if(publicData->upgrades)ImGui::TextDisabled("Last refreshed: %lld day(s) ago",static_cast<long long>(std::max<int64_t>(0,AlterEgo::PublicCatalog::Now()-publicData->upgrades)/86400));
    if(RenderActionButton("Refresh equipment catalogs")) Skinventory::Commerce::RefreshUpgradeCatalogAsync(true);
    ImGui::TextDisabled("%s",Skinventory::Commerce::GetFetchStatus().c_str());
    ImGui::Text("Wizard's Vault objective definitions: %zu",publicData->objectives.size());
    if(publicData->vault)ImGui::TextDisabled("Last refreshed: %lld day(s) ago",static_cast<long long>(std::max<int64_t>(0,AlterEgo::PublicCatalog::Now()-publicData->vault)/86400));
    if(RenderActionButton("Refresh Wizard's Vault definitions")) AlterEgo::PublicCatalog::RefreshVault(AlterEgo::GW2API::GetDataDirectory(),true);
    ImGui::TextDisabled("%s",AlterEgo::PublicCatalog::VaultStatus().c_str());
    auto referenceAction=[&](const char* label,const char* dataset,auto refresh){
        auto it=publicData->freshness.find(dataset);
        if(it!=publicData->freshness.end()&&it->second.first)
            ImGui::TextDisabled("Last refreshed: %lld day(s) ago",static_cast<long long>(std::max<int64_t>(0,AlterEgo::PublicCatalog::Now()-it->second.first)/86400));
        if(RenderActionButton(label))refresh();
        const auto status=AlterEgo::PublicCatalog::DatasetStatus(dataset);
        if(!status.empty())ImGui::TextDisabled("%s",status.c_str());
    };
    referenceAction("Discover new items","public_item_discovery",[]{Skinventory::Commerce::RefreshUpgradeCatalogAsync(true,true);});
    referenceAction("Refresh skin catalog","public_skins",[]{Skinventory::SkinCache::UpdateCacheAsync(true);});
    referenceAction("Refresh item stats","public_stats",[]{AlterEgo::GW2API::FetchAllItemStatsAsync(true);});
    referenceAction("Refresh dyes","public_dyes",[]{AlterEgo::GW2API::FetchDyeColorsAsync(true);});
    referenceAction("Refresh ranger pets","public_pets",[]{AlterEgo::PublicCatalog::RefreshPets(AlterEgo::GW2API::GetDataDirectory(),true);});
    referenceAction("Refresh revenant stances","public_legends",[]{AlterEgo::PublicCatalog::RefreshLegends(AlterEgo::GW2API::GetDataDirectory(),true);});
    if(RenderActionButton("Retry failed reference IDs"))AlterEgo::GW2API::RetryFailedPublicMetadataAsync();
    ImGui::TextDisabled("Retries previously failed item, skill, trait and specialization IDs (up to 200 per dataset).");
    if(RenderActionButton("Refresh profession metadata"))AlterEgo::GW2API::RefreshProfessionMetadataAsync();
    ImGui::TextDisabled("%s",AlterEgo::GW2API::ProfessionMetadataStatus().c_str());
    ImGui::Spacing();
    RenderSectionHeader("Wiki reference schedules", AlterEgo::UI::SectionGold);
    ImGui::TextDisabled("Build assets: 24 hours. Runtime event timers: 30 days; retry: 24h.");
    const auto wikiTimers=AlterEgo::WikiEvents::Get();
    ImGui::Text("Event timer phases: %zu (%s)",wikiTimers->timers.size(),wikiTimers->embedded?"embedded baseline":"runtime cache");
    ImGui::TextDisabled("Last verified: %lld day(s) ago",static_cast<long long>(std::max<int64_t>(0,AlterEgo::PublicCatalog::Now()-wikiTimers->verified)/86400));
    if(RenderActionButton("Refresh Wiki event timers")) AlterEgo::WikiEvents::Refresh(AlterEgo::GW2API::GetDataDirectory(),true);
    const auto wikiStatus=AlterEgo::WikiEvents::Status();
    if(!wikiStatus.empty())ImGui::TextDisabled("%s",wikiStatus.c_str());
    ImGui::Spacing();
    RenderSectionHeader("UI Settings", AlterEgo::UI::SectionGold);
    {
        using AlterEgo::FastLoadUI::Mode;
        const char* labels[]={"Disabled","Enabled","Enabled with confirmation"};
        const Mode modes[]={Mode::Disabled,Mode::Enabled,Mode::Confirm};
        const int selected=view.fastLoadMode==Mode::Disabled?0:view.fastLoadMode==Mode::Confirm?2:1;
        ImGui::TextUnformatted("Fast Load");
        if(RenderThemedCombo("##ae_fast_load_mode",labels[selected],230.f)){
            for(int i=0;i<3;++i)if(AlterEgo::UI::SelectableOption(labels[i],selected==i)&&i!=selected){
                view.fastLoadMode=modes[i];view.cancelFastLoad();view.savePreferences();
            }
            ImGui::EndCombo();
        }
        ImGui::TextDisabled("Controls load actions only; character location sampling remains available.");
    }
    if (ImGui::Checkbox("Show Quick Access icon", &view.showQuickAccess)) {
        view.setQuickAccess(view.showQuickAccess);
        view.savePreferences();
    }
    ImGui::Spacing();
    RenderSectionHeader("Chat Build Detection", AlterEgo::UI::SectionGold);
    ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "Requires 'Events: Chat' addon from the Nexus library.");
    if (ImGui::Checkbox("Detect build links in chat", &view.chatBuildDetection)) {
        view.syncChatDetection(view.chatBuildDetection);
        view.savePreferences();
    }
    if (view.chatBuildDetection) {
        ImGui::Indent(16.0f);
        ImGui::TextColored(ImVec4(0.6f, 0.6f, 0.6f, 1.0f),
            "Drag the toast notification to reposition it.");
        if (RenderChipButton("Reset Toast Position", false)) {
            view.resetToastPosition();
            view.savePreferences();
        }
        ImGui::Unindent(16.0f);
    }
    ImGui::Spacing();
    RenderSectionHeader("Character List", AlterEgo::UI::SectionGold);
    bool expanded = !view.compactCharacterList;
    if (ImGui::Checkbox("Expanded mode", &expanded)) {
        view.compactCharacterList = !expanded;
        view.savePreferences();
    }
    ImGui::TextColored(ImVec4(0.55f, 0.53f, 0.45f, 1.0f),
        "Columns shown in expanded mode:");
    ImGui::Indent(16.0f);
    if (view.compactCharacterList) {
        ImGui::PushItemFlag(ImGuiItemFlags_Disabled, true);
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * 0.45f);
    }
    if (ImGui::Checkbox("Crafting Profession Icons", &view.showCraftingIcons)) {
        view.savePreferences();
    }
    if (ImGui::Checkbox("Age", &view.showAge)) {
        view.savePreferences();
    }
    if (ImGui::Checkbox("Playtime", &view.showPlaytime)) {
        view.savePreferences();
    }
    if (ImGui::Checkbox("Last Login", &view.showLastLogin)) {
        view.savePreferences();
    }
    ImGui::Text("Next Birthday");
    ImGui::SameLine();
    if (ImGui::RadioButton("Always", view.birthdayMode == 0)) {
        view.birthdayMode = 0;
        view.savePreferences();
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("A week out", view.birthdayMode == 1)) {
        view.birthdayMode = 1;
        view.savePreferences();
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("Never", view.birthdayMode == 2)) {
        view.birthdayMode = 2;
        view.savePreferences();
    }
    if (view.compactCharacterList) {
        ImGui::PopStyleVar();
        ImGui::PopItemFlag();
    }
    ImGui::Unindent(16.0f);

    ImGui::Separator();
    RenderSectionHeader("Appearance", AlterEgo::UI::SectionGold);
    ImGui::SetNextItemWidth(220.0f);
    ImGui::SliderInt("Window Transparency##ae_window_transparency", &AlterEgo::UI::WindowTransparencyPercent,
        0, AlterEgo::UI::MaxWindowTransparency, "%d%%", ImGuiSliderFlags_AlwaysClamp);
    const bool transparencyEdited=ImGui::IsItemDeactivatedAfterEdit();
    if(ImGui::IsItemHovered())AlterEgo::UI::Hint("Additional background transparency. Text, controls, tooltips and popups retain their theme opacity.");
    ImGui::SameLine();
    if(AlterEgo::UI::Button("Reset##ae_window_transparency",ImVec2(0,0),AlterEgo::UI::ButtonRole::Compact)){
        AlterEgo::UI::WindowTransparencyPercent=0;
        view.savePreferences();
    }else if(transparencyEdited)view.savePreferences();
    ImGui::Spacing();
    ImGui::TextColored(ImVec4(0.85f, 0.78f, 0.55f, 1.0f), "Font");

    std::string fontsDir;
    std::vector<std::string> ttfs = ScanFontFolder(fontsDir);

    // Current selection label.
    std::string current;
    if (view.font.face == AlterEgo::Font::Face::NexusDefault) current = "Nexus default";
    else {
        current = view.font.customPath;
        auto slash = current.find_last_of("/\\");
        if (slash != std::string::npos) current = current.substr(slash + 1);
    }

    ImGui::SetNextItemWidth(220.0f);
    if (AlterEgo::UI::BeginCombo("##fontface", current.c_str())) {
        if (ImGui::Selectable("Nexus default", view.font.face == AlterEgo::Font::Face::NexusDefault)) {
            view.font.face = AlterEgo::Font::Face::NexusDefault;
            view.font.customPath.clear();
            view.savePreferences();
        }
        for (const auto& name : ttfs) {
            std::string full = fontsDir + "/" + name;
            bool sel = (view.font.face == AlterEgo::Font::Face::Custom && view.font.customPath == full);
            if (ImGui::Selectable(name.c_str(), sel)) {
                view.font.face = AlterEgo::Font::Face::Custom;
                view.font.customPath = full;
                view.savePreferences();
            }
        }
        ImGui::EndCombo();
    }

    // Size slider only for TTF faces (the Nexus-default face is unscaled).
    if (view.font.face != AlterEgo::Font::Face::NexusDefault) {
        ImGui::SetNextItemWidth(220.0f);
        ImGui::SliderFloat("Size (px)", &view.font.px, 10.0f, 32.0f, "%.0f");
        if (ImGui::IsItemDeactivatedAfterEdit()) view.savePreferences();
    }

    ImGui::TextColored(ImVec4(0.55f, 0.53f, 0.45f, 1.0f),
                       "Drop your own .ttf files in: %s", fontsDir.c_str());
    ImGui::Spacing();
    view.renderStorageDiagnostics();
}
}
