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
#include "CacheDiagnostics.h"
#include "CacheMaintenance.h"
#include "ApiActivity.h"
#include "ArenaNetTransport.h"
#include "HttpClient.h"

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

static void RenderStorageDiagnostics(const StorageContext& storage) {
    using namespace AlterEgo;
    static Storage::CacheDiagnostics snapshot;
    static bool inspected=false;
    RenderSectionHeader("Storage & Cache", UI::SectionGold);
    if (RenderActionButton("Inspect Storage##ae_cache_diagnostics")) {
        snapshot=Storage::InspectStorage(GW2API::GetDataDirectory());
        inspected=true;
    }
    if (ImGui::IsItemHovered()) {
        ImGui::BeginTooltip();
        UI::TooltipText("Inspect Storage",
            "Inspect local storage without making API requests. Saved Loadouts and preferences are separate from rebuildable cache data.");
        ImGui::EndTooltip();
    }
    if(const auto* warning=storage.activityWarning()) ImGui::TextWrapped("%s",warning);
    if(storage.result.attempted)
        ImGui::TextWrapped("%s",storage.result.message.c_str());
    if(!storage.message.empty())
        ImGui::TextWrapped("%s",storage.message.c_str());
    if(storage.pending) {
        ImGui::TextDisabled("Cache maintenance scheduled for next addon startup.");
    } else {
        static int selected=0;
        const char* labels[]={"Rebuild all cache (quarantine)","Clear downloaded artwork",
            "Rebuild characters","Rebuild account progress","Rebuild achievement catalog",
            "Rebuild public catalogs","Rebuild inventory, wallet and guild bank","Rebuild Trading Post prices"};
        const char* rebuildLabel="Rebuild##ae_cache_operation";
        const float avail=std::max(1.0f,ImGui::GetContentRegionAvail().x);
        const float reserve=UI::CompactButtonWidth(rebuildLabel)+ImGui::GetStyle().ItemSpacing.x;
        const bool sameRow=avail>=reserve+ImGui::GetFontSize()*6.0f;
        ImVec2 pad=ImGui::GetStyle().FramePadding;
        pad.y=std::max(pad.y,(UI::ActionButtonHeight()-ImGui::GetFontSize())*0.5f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,pad);
        const bool comboOpen=UI::BeginCombo("##ae_cache_operation",labels[selected],0,
            sameRow?avail-reserve:avail);
        ImGui::PopStyleVar();
        if(comboOpen) {
            for(size_t i=0;i<Storage::kCacheOperations.size();++i)
                if(UI::SelectableOption(labels[i],selected==static_cast<int>(i)))selected=static_cast<int>(i);
            ImGui::EndCombo();
        }
        if(sameRow)ImGui::SameLine();
        if(RenderActionButton(rebuildLabel))
            ImGui::OpenPopup("Confirm cache maintenance##ae_cache_confirm");
        if(ImGui::IsItemHovered())AlterEgo::UI::Hint("Rebuild the selected cache at next addon startup.");
        if(UI::BeginConfirmationModal("Confirm cache maintenance##ae_cache_confirm","Schedule")) {
            ImGui::Text("%s",labels[selected]);
            ImGui::TextWrapped("Runs at next addon startup, before cache readers and workers. Saved library, settings, pins, login history and backups are untouched.");
            ImGui::TextWrapped("Moved files are quarantined, not deleted. Missing data is rebuilt by normal refreshes.");
            const auto action=UI::ConfirmCancel("cache_maintenance",true,"Schedule");
            if(action==UI::EditAction::Save) {
                storage.scheduleMaintenance(Storage::kCacheOperations[static_cast<size_t>(selected)]);
                ImGui::CloseCurrentPopup();
            }
            if(action==UI::EditAction::Cancel)ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
    }
    if(ImGui::TreeNode("API Activity##ae_api_activity")) {
        using namespace ApiActivity;
        static Snapshot activity;
        static int64_t sampled=-1;
        static size_t apiWaiting=0,wikiWaiting=0;
        const auto now=Now();
        if(sampled!=now){
            activity=Session().Read(now);sampled=now;
            apiWaiting=ArenaNet::Waiting();wikiWaiting=Skinventory::HttpClient::WikiWaiting();
        }
        const char* sources[]={"ArenaNet API","Wiki","ArenaNet artwork"};
        for(size_t source=0;source<SourceCount;++source){
            Totals totals;
            for(size_t i=0;i<Count;++i)if(Source(static_cast<Endpoint>(i))==source){
                const auto& t=activity.endpoints[i];
                totals.started+=t.started;totals.success+=t.success;totals.failed+=t.failed;
                totals.limited+=t.limited;totals.active+=t.active;totals.cancelled+=t.cancelled;
            }
            ImGui::Text("%s: %llu / %llu / %llu",sources[source],
                (unsigned long long)activity.last10[source],(unsigned long long)activity.last60[source],
                (unsigned long long)totals.started);
            ImGui::TextWrapped("  OK %llu | failed %llu (429: %llu) | cancelled %llu | active %llu | waiting %llu | peak %llu/s",
                (unsigned long long)totals.success,(unsigned long long)totals.failed,
                (unsigned long long)totals.limited,(unsigned long long)totals.cancelled,(unsigned long long)totals.active,
                (unsigned long long)(source==0?apiWaiting:source==1?wikiWaiting:0),(unsigned long long)activity.peak[source]);
            const auto& reasons=activity.reasons[source];
            ImGui::TextDisabled("  Manual %llu | objective %llu | visible %llu | background %llu | other %llu",
                (unsigned long long)reasons[static_cast<size_t>(Reason::Manual)],
                (unsigned long long)reasons[static_cast<size_t>(Reason::Objective)],
                (unsigned long long)reasons[static_cast<size_t>(Reason::Visible)],
                (unsigned long long)reasons[static_cast<size_t>(Reason::Background)],
                (unsigned long long)reasons[static_cast<size_t>(Reason::Unclassified)]);
        }
        ImGui::TextDisabled("Requests: last 10 min / hour / session");
        ImGui::Text("Achievement broker: %llu cache hits, %llu coalesced",
            (unsigned long long)activity.sharedHits,(unsigned long long)activity.sharedCoalesced);
        ImGui::TextWrapped("Metadata IDs: %llu claimed (%llu manual), %llu coalesced, %llu cooldown suppressed",
            (unsigned long long)activity.metadataOwned,(unsigned long long)activity.metadataManual,
            (unsigned long long)activity.metadataCoalesced,(unsigned long long)activity.metadataCooldown);
        if(ImGui::TreeNode("Endpoint groups##ae_api_endpoints")){
            for(size_t i=0;i<Count;++i){
                const auto& t=activity.endpoints[i];if(!t.started)continue;
                ImGui::TextWrapped("%s: %llu requests, %llu OK, %llu failed (%llu 429), %llu cancelled",
                    Labels[i],(unsigned long long)t.started,(unsigned long long)t.success,
                    (unsigned long long)t.failed,(unsigned long long)t.limited,(unsigned long long)t.cancelled);
            }
            ImGui::TreePop();
        }
        ImGui::TextDisabled("Local session only; HTTP success is not dataset validation.");
        ImGui::TreePop();
    }
    if(!inspected)return;
    auto database=[](const char* label,const Storage::DatabaseDiagnostic& info) {
        ImGui::Text("%s: %.2f MiB | schema %lld",label,
            static_cast<double>(info.bytes)/(1024.0*1024.0),static_cast<long long>(info.schema));
        ImGui::TextWrapped("%s",info.status.c_str());
    };
    database("Saved library",snapshot.library);
    database("Account registry",snapshot.accounts);
    database("Settings",snapshot.settings);
    database("Public reference cache",snapshot.publicCache);
    database("Private account cache",snapshot.accountCache);
    database("Trading Post cache",snapshot.market);
    ImGui::Text("Preferences, library auxiliary files and custom assets: %.2f MiB%s",
        static_cast<double>(snapshot.durableFileBytes)/(1024.0*1024.0),snapshot.durableFilesComplete?"":" (partial)");
    ImGui::Text("Migration, recovery and other backups: %.2f MiB%s",
        static_cast<double>(snapshot.backupBytes)/(1024.0*1024.0),snapshot.backupsComplete?"":" (partial)");
    ImGui::Text("Downloaded artwork: %.2f MiB%s",
        static_cast<double>(snapshot.artworkBytes)/(1024.0*1024.0),
        snapshot.artworkComplete?"":" (partial)");
    if(ImGui::TreeNode("Dataset details##ae_cache_datasets")) {
        for(const auto& data:snapshot.datasets) {
            ImGui::Text("%s: %lld",data.label.c_str(),static_cast<long long>(data.records));
            if(data.refreshedAt>0) {
                const auto age=std::max<int64_t>(0,snapshot.inspectedAt-data.refreshedAt);
                ImGui::SameLine();
                if(age<3600)ImGui::TextDisabled("%lldm ago",static_cast<long long>(age/60));
                else if(age<86400)ImGui::TextDisabled("%lldh ago",static_cast<long long>(age/3600));
                else ImGui::TextDisabled("%lldd ago",static_cast<long long>(age/86400));
            }
        }
        ImGui::TreePop();
    }
    ImGui::TextDisabled("Snapshot as of last inspection; counts cover all cached accounts.");
    ImGui::TextDisabled("Quarantined files remain under backups/cache-quarantine until removed manually.");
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
    ImGui::TextDisabled("Last complete verification: %lld day(s) ago",static_cast<long long>(std::max<int64_t>(0,AlterEgo::PublicCatalog::Now()-wikiTimers->verified)/86400));
    if(!wikiTimers->complete)ImGui::TextDisabled("Latest observation partial; prior phases retained.");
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
    RenderStorageDiagnostics(view.storage);
}
}
