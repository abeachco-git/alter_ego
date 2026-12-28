#include <windows.h>
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <mutex>
#include "BackgroundWorkers.h"
#include "SettingsView.h"
#include "FontManager.h"
#include "AddonShared.h"
#include "UIControls.h"
#include "GW2API.h"
#include "NativeAccounts.h"
#include "InventorySource.h"
#include "PrivateAccountAcquisition.h"
#include "Clears.h"
#include "AutoRefreshPolicy.h"
#include "CharacterActivity.h"
#include "RefreshEngine.h"
#include "RefreshStatusCore.h"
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
#include "PublicSeedRuntime.h"
#include "LiveRuntime.h"
#include "LiveHealthPresentation.h"
#include "LiveProviderLog.h"
#include "LiveSourceUI.h"
#include <sstream>

namespace AlterEgo::SettingsView {
// Discover Windows-installed standalone fonts off the render thread.
static std::vector<std::string> ScanWindowsFonts() {
    std::vector<std::string> out;
    for(bool perUser:{false,true}) {
        const auto root=FontManager::WindowsFontsDirectory(perUser);
        if(root.empty())continue;
        std::error_code ec;
        for(std::filesystem::directory_iterator it(std::filesystem::u8path(root),ec),end;!ec&&it!=end;it.increment(ec)) {
            std::error_code typeError;
            if(!it->is_regular_file(typeError)||typeError)continue;
            const auto name=it->path().filename().u8string();
            if(Font::SupportedFile(name))out.push_back(std::string(perUser?"user/":"system/")+name);
        }
    }
    std::sort(out.begin(),out.end(),[](const auto& a,const auto& b){
        if(a=="system/segoeui.ttf")return b!=a;
        if(b=="system/segoeui.ttf")return false;
        return Font::DisplayName(a)<Font::DisplayName(b);
    });
    return out;
}

static void RenderStorageDiagnostics(const StorageContext& storage,bool seedInstalling) {
    using namespace AlterEgo;
    static Storage::CacheDiagnostics snapshot;
    static bool inspected=false;
    if(seedInstalling)RenderSpinner("Initializing: Wiki reference storage");
    else if (RenderActionButton("Inspect Storage##ae_cache_diagnostics")) {
        snapshot=Storage::InspectStorage(GW2API::GetDataDirectory());
        inspected=true;
    }
    if (ImGui::IsItemHovered()) {
        ImGui::BeginTooltip();
        UI::TooltipText("Inspect Storage",
            "Inspect local storage without making API requests. Saved Loadouts and preferences are separate from rebuildable cache data.");
        ImGui::EndTooltip();
    }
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
            "Rebuild public catalogs","Rebuild inventory, wallet and guild bank","Rebuild Trading Post prices","Rebuild artwork index (keep images)"};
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
    if(!inspected)return;
    auto database=[](const char* label,const Storage::DatabaseDiagnostic& info) {
        ImGui::Text("%s: %.2f MiB | schema %lld",label,
            static_cast<double>(info.bytes)/(1024.0*1024.0),static_cast<long long>(info.schema));
        ImGui::TextWrapped("%s",info.status.c_str());
    };
    database("Saved library",snapshot.library);
    database("Account registry",snapshot.accounts);
    database("Settings",snapshot.settings);
    database("ArenaNet reference cache",snapshot.publicCache);
    database("Wiki reference cache",snapshot.wikiCache);
    database("Private account cache",snapshot.accountCache);
    database("Trading Post cache",snapshot.market);
    database("Artwork index",snapshot.artworkIndex);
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

static void RenderApiActivity(){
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
        if(ImGui::TreeNode("Reference scope details##ae_api_scopes")){
            ImGui::TextWrapped("Recorded typed reference scopes only; not all retrieval owners use these counters. Scope admissions and outcomes are not HTTP requests.");
            bool recorded=false;
            for(size_t source=0;source<SourceCount;++source){
                const auto& t=activity.scopes[source];
                if(!t.owned&&!t.coalesced&&!t.cooldown&&!t.bounded&&!t.retained&&
                   std::none_of(t.outcomes.begin(),t.outcomes.end(),[](uint64_t n){return n!=0;}))continue;
                recorded=true;
                const auto outcome=[&](ScopeOutcome o){return static_cast<unsigned long long>(t.outcomes[static_cast<size_t>(o)]);};
                ImGui::TextUnformatted(sources[source]);
                ImGui::TextWrapped("Owned %llu | coalesced %llu | cooldown %llu | bounded %llu",
                    (unsigned long long)t.owned,(unsigned long long)t.coalesced,
                    (unsigned long long)t.cooldown,(unsigned long long)t.bounded);
                ImGui::TextWrapped("Complete %llu | partial %llu | verified empty %llu | legacy accepted %llu",
                    outcome(ScopeOutcome::Complete),outcome(ScopeOutcome::Partial),outcome(ScopeOutcome::Empty),
                    outcome(ScopeOutcome::LegacyAccepted));
                ImGui::TextWrapped("Failed %llu | invalid %llu | cancelled %llu | unattempted %llu",
                    outcome(ScopeOutcome::Failed),outcome(ScopeOutcome::Invalid),outcome(ScopeOutcome::Cancelled),
                    outcome(ScopeOutcome::Unattempted));
                ImGui::TextWrapped("Retained data reported: %llu (overlaps outcomes)",(unsigned long long)t.retained);
            }
            if(!recorded)ImGui::TextDisabled("No recorded typed reference-scope activity this session.");
            ImGui::TextWrapped("Outcomes reflect owner-reported qualification/disposition, not a count of successful local publications. Legacy acceptance is not complete source qualification.");
            ImGui::TreePop();
        }
        ImGui::TextDisabled("Local session only; HTTP success is not dataset validation.");
}

namespace {
std::mutex fontListMutex;
std::vector<std::string> fontList;
bool fontListReady=false,fontListPending=false;
bool FontListReady(){std::lock_guard<std::mutex> lock(fontListMutex);return fontListReady;}
std::vector<std::string> ReadFontList(){std::lock_guard<std::mutex> lock(fontListMutex);return fontList;}
void RequestFontList(){
    {std::lock_guard<std::mutex> lock(fontListMutex);if(fontListPending)return;fontListPending=true;}
    Background::Workers().Launch([]{
        auto result=ScanWindowsFonts();
        std::lock_guard<std::mutex> lock(fontListMutex);
        fontList=std::move(result);fontListReady=true;fontListPending=false;
    },[]{std::lock_guard<std::mutex> lock(fontListMutex);fontListPending=false;});
}
bool Section(const char* label,bool& open){
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Text,UI::SectionGold);
    if(UI::DisclosureHeading(label,open,label))open=!open;
    ImGui::PopStyleColor();
    if(open)ImGui::Indent();
    return open;
}
}
void RenderShortcutControl(const char* label,bool& visible,const char* hint,const std::function<void(bool)>& changed){
    if(ImGui::Checkbox(label,&visible))changed(visible);
    if(ImGui::IsItemHovered())UI::Hint(hint);
}
bool RenderRosterAppearance(const RosterAppearance& prefs,bool menu){
    const char* layouts[]={"Compact","Expanded"};
    const char* birthdays[]={"Always","Within 7 days","Never"};
    const std::pair<const char*,bool*> fields[]={
        {"Crafting icons",&prefs.crafting},{"Age",&prefs.age},
        {"Playtime",&prefs.playtime},{"Last login",&prefs.lastLogin}
    };
    bool changed=false;
    ImGui::PushID("roster_appearance");
    if(menu){
        UI::MenuSectionHeading("Layout");
        for(int i=0;i<2;++i)if(ImGui::MenuItem(layouts[i],nullptr,prefs.compact==(i==0))){
            changed|=prefs.compact!=(i==0);prefs.compact=i==0;
        }
        ImGui::Separator();
        UI::MenuSectionHeading("Expanded columns");
        for(const auto& field:fields)
            changed|=ImGui::MenuItem(field.first,nullptr,field.second,!prefs.compact);
        ImGui::Separator();
        UI::MenuSectionHeading("Next birthday");
        for(int i=0;i<3;++i)if(ImGui::MenuItem(birthdays[i],nullptr,prefs.birthday==i,!prefs.compact)){
            changed|=prefs.birthday!=i;prefs.birthday=i;
        }
    }else{
        int layout=prefs.compact?0:1;
        ImGui::SetNextItemWidth(UI::SettingField("Layout"));
        if(UI::Combo("##ae_character_layout",&layout,layouts,2)){prefs.compact=layout==0;changed=true;}
        ImGui::TextDisabled("Expanded columns");
        ImGui::Indent(16.f);
        if(prefs.compact){
            ImGui::PushItemFlag(ImGuiItemFlags_Disabled,true);
            ImGui::PushStyleVar(ImGuiStyleVar_Alpha,ImGui::GetStyle().Alpha*.45f);
        }
        for(const auto& field:fields)changed|=ImGui::Checkbox(field.first,field.second);
        ImGui::SetNextItemWidth(UI::SettingField("Next birthday"));
        changed|=UI::Combo("##ae_birthday_mode",&prefs.birthday,birthdays,3);
        if(prefs.compact){ImGui::PopStyleVar();ImGui::PopItemFlag();}
        ImGui::Unindent(16.f);
    }
    ImGui::PopID();
    return changed;
}
namespace {
using Live::RuntimeHost::Snapshot;
using namespace Live::Health;
const char* HealthLabel(const Snapshot& live){
    if(!live.installed&&!live.active)return live.enabled&&!live.activationFailure.empty()?"Activation failed":"Not installed";
    if(!live.enabled)return "Disabled";
    if(live.sharedLayoutSuspended)return "Incompatible shared layout";
    if(!live.active)return live.activationFailure.empty()?"Waiting for activation":"Activation failed";
    if(live.degradedOperations)return "Reduced functionality";
    if(!live.gameplayReady)return "Waiting for gameplay";
    if(live.continuity.starved)return "Current Live observations missing";
    if(live.continuity.demanded&~live.continuity.published)return "Waiting for current observations";
    if(!live.acceptedOperations)return "Waiting for observations";
    return "No detected Live failures";
}
ImVec4 HealthColor(const Snapshot& live){
    if(live.enabled&&(live.sharedLayoutSuspended||(!live.active&&!live.activationFailure.empty())))return UI::DestructiveText;
    if(live.enabled&&live.active&&(live.degradedOperations||live.continuity.starved))return UI::WarningText;
    if(live.enabled&&live.active&&live.gameplayReady&&live.acceptedOperations&&!(live.continuity.demanded&~live.continuity.published))return UI::SuccessText;
    return ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);
}
const char* DomainLabel(const Snapshot& live,const Domain& domain){
    const auto& e=Entry(live.operationHealth,domain.bit);
    if(!(live.capabilities&domain.bit))return "Not advertised";
    if(live.sharedLayoutSuspended||e.suspended)return domain.apiAlternative?"Suspended; API alternative":"Suspended; Live-only unavailable";
    if(live.degradedOperations&domain.bit)return domain.apiAlternative?"Degraded; API alternative":"Degraded; Live-only affected";
    if(const auto label=ContinuityLabel(live.continuity,domain.bit,live.captureWaiting,e))return label;
    switch(Classify(e,live.sharedLayoutSuspended,(live.degradedOperations&domain.bit)!=0)){
    case OperationHealth::Operational:return DiagnosticOperational(e,live.sharedLayoutSuspended,(live.degradedOperations&domain.bit)!=0,live.continuity,domain.bit)?"Operational":HostAdmissionLabel(e);
    case OperationHealth::NotChecked:return domain.bit==GWL_CAP_FAST_LOAD?"Not tested":"Not checked";
    case OperationHealth::TemporaryFailure:return "Temporary read failure";
    default:return Result(e);
    }
}
std::string Report(const Snapshot& live){
    using Clock=Live::FailurePolicy::Clock;
    const auto now=Clock::now();
    std::ostringstream out;
    out<<"Alter Ego GW2 Live diagnostics\nAlter Ego: "<<BuildInfo::FileVersion()<<" commit "<<BuildInfo::Commit()
       <<"\nStatus: "<<HealthLabel(live)<<"\nEnabled: "<<live.enabled<<" Active: "<<live.active
       <<" Gameplay verified: "<<live.gameplayReady<<"\n";
    if(live.runningInfo){
        const auto& info=*live.runningInfo;
        out<<"GW2 Live: "<<info.product_major<<'.'<<info.product_minor<<'.'<<info.product_patch<<" commit "<<info.commit<<"\n";
    }
    if(live.mappedIdentity)out<<"DLL SHA-256: "<<live.mappedIdentity->digest<<"\n";
    if(live.abiMinor)out<<"Negotiated ABI: 1."<<*live.abiMinor<<"\n";
    // Executable identity is limited to the loaded process image's PE metadata.
    // No addresses, paths, native gameplay memory or account data are exported.
    if(const auto image=GetModuleHandleW(nullptr)){
        const auto* base=reinterpret_cast<const unsigned char*>(image);
        const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        if(dos->e_magic==IMAGE_DOS_SIGNATURE&&dos->e_lfanew>=static_cast<LONG>(sizeof(IMAGE_DOS_HEADER))&&dos->e_lfanew<4096){
            const auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS*>(base+dos->e_lfanew);
            if(nt->Signature==IMAGE_NT_SIGNATURE&&nt->OptionalHeader.Magic==IMAGE_NT_OPTIONAL_HDR_MAGIC)
                out<<"Game executable PE timestamp: "<<nt->FileHeader.TimeDateStamp<<" image bytes: "<<nt->OptionalHeader.SizeOfImage<<"\n";
        }
    }
    out<<"Advertised mask: 0x"<<std::hex<<live.capabilities<<" suspended: 0x"<<live.suspendedCapabilities
       <<" cooling: 0x"<<live.coolingCapabilities<<std::dec<<"\n";
    out<<"Report UTC epoch seconds: "<<std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count()<<"\n";
    for(const auto& domain:Domains){
        const auto& e=Entry(live.operationHealth,domain.bit);
        out<<domain.name<<": "<<DomainLabel(live,domain);
        if(live.capabilities&domain.bit){
            if(e.sampled)out<<"; last result "<<Result(e)<<" ("<<e.lastStatus<<")";
            if(e.attempted)out<<"; last host read attempt "<<std::chrono::duration_cast<std::chrono::seconds>(now-e.lastAttempt).count()<<"s ago; outcome "<<(e.inFlight?"in flight":std::to_string(e.lastAttemptOutcome));
            if(live.captureWaiting&domain.bit)out<<"; queued for capture";
            if(live.continuity.tracked&domain.bit){
                out<<"; demanded "<<bool(live.continuity.demanded&domain.bit)<<"; committed current "<<bool(live.continuity.committed&domain.bit)<<"; published current "<<bool(live.continuity.published&domain.bit);
                if(live.continuity.Missing(domain.bit)&&domain.apiAlternative)out<<"; no current Live receipt, API alternative where available";
            }
            out<<"; host admission "<<HostAdmissionLabel(e)<<"; consecutive failures "<<e.consecutive;
            if(e.lastSuccess!=Clock::time_point{})out<<"; last accepted "<<std::chrono::duration_cast<std::chrono::seconds>(now-e.lastSuccess).count()<<"s ago";
            if(e.lastFailure!=Clock::time_point{})out<<"; last failure "<<std::chrono::duration_cast<std::chrono::seconds>(now-e.lastFailure).count()<<"s ago";
            if(e.retry>now)out<<"; retry in "<<std::chrono::duration_cast<std::chrono::seconds>(e.retry-now).count()<<"s";
        }
        out<<"\n";
    }
    const auto trace=Live::RuntimeHost::DiagnosticHistory();
    out<<"Host lifecycle: session generation "<<trace.generation<<" management revision "<<trace.management
       <<" sampled "<<trace.sampledValid<<" acquisition bound "<<trace.acquisitionBound;
    if(trace.sampledValid)out<<" sample age "<<std::chrono::duration_cast<std::chrono::milliseconds>(trace.captured-trace.sampled).count()<<"ms";
    out<<" manual pending "<<trace.manualPending<<" loading "<<trace.loading
       <<" process ID "<<GetCurrentProcessId()<<"\n";
    out<<"Host masks: in flight 0x"<<std::hex<<trace.inFlight<<" waiting 0x"<<trace.waiting
       <<" cooling 0x"<<trace.cooling<<" pending config 0x"<<trace.pending<<std::dec<<"\n";
    const auto history=[&](const auto& ring,const char* label){
        out<<label<<" ("<<ring.count<<"):\n";
        for(size_t i=0;i<ring.count;++i){
            const auto& e=ring.At(i);
            out<<std::chrono::duration_cast<std::chrono::milliseconds>(trace.captured-e.at).count()<<"ms ago: "
               <<Live::Diagnostic::Label(e.stage)<<" gen="<<e.current<<" management="<<e.management;
            if(e.capability){
                const auto domain=std::find_if(std::begin(Domains),std::end(Domains),[&](const auto& d){return d.bit==e.capability;});
                out<<" "<<(domain==std::end(Domains)?"Other":domain->name)<<" req="<<e.request<<" issued gen="<<e.issued
                   <<" status="<<e.status<<" queue="<<e.waitMs<<"ms read="<<e.readMs<<"ms host retry="<<e.retryMs<<"ms";
            }
            if(e.mask)out<<" mask=0x"<<std::hex<<e.mask<<std::dec;
            out<<"\n";
        }
    };
    history(trace.history.lifecycle,"Recent host lifecycle transitions");
    history(trace.history.reads,"Recent host read failures/recoveries");
    out<<"GW2 Live error log (current process, last 40 qualified records):\n";
    const auto providerRows=Live::ProviderLog::ReadCurrentProcess();
    if(providerRows.empty())out<<"No matching local provider error records (older DLL, no errors, or log unavailable).\n";
    else for(const auto& row:providerRows)out<<row<<"\n";
    out<<"API alternatives are field/context dependent; actual source and age are shown by the owning views. "
       <<"Accepted partial results do not establish complete field coverage. Fast Load acceptance means submission, not completion.\n";
    return out.str();
}
void RenderLiveSettings(const Snapshot& live){
    using namespace Live::RuntimeHost;
    ImGui::TextColored(HealthColor(live),"%s",HealthLabel(live));
    if(!live.provisioned){ImGui::TextWrapped("%s",live.message.c_str());}
    else{
        if(live.offline)ImGui::TextWrapped("Update service unavailable; retained installation is unchanged.");
        if(live.enabled&&!live.activationFailure.empty())ImGui::TextWrapped("Activation failed: %s",live.activationFailure.c_str());
        if(!live.message.empty()&&live.message!=live.activationFailure&&
           !(live.active&&live.message=="Companion active"))ImGui::TextWrapped("%s",live.message.c_str());
        if(live.active&&live.enabled){
            const float right=ImGui::GetCursorScreenPos().x+ImGui::GetContentRegionAvail().x;
            const float mark=ImGui::GetTextLineHeight();
            for(const auto& domain:Domains){
                if(!(live.capabilities&domain.bit))continue;
                const auto health=Classify(Entry(live.operationHealth,domain.bit),
                    live.sharedLayoutSuspended,(live.degradedOperations&domain.bit)!=0);
                const bool ok=DiagnosticOperational(Entry(live.operationHealth,domain.bit),live.sharedLayoutSuspended,
                    (live.degradedOperations&domain.bit)!=0,live.continuity,domain.bit);
                const char* label=DomainLabel(live,domain);
                const float width=ok?mark:ImGui::CalcTextSize(label).x;
                const float start=ImGui::GetCursorScreenPos().x;
                ImGui::TextUnformatted(domain.name);
                if(start+ImGui::CalcTextSize(domain.name).x+ImGui::GetStyle().ItemSpacing.x<=right-width)
                    ImGui::SameLine();
                if(right-width>ImGui::GetCursorScreenPos().x)
                    ImGui::SetCursorScreenPos(ImVec2(right-width,ImGui::GetCursorScreenPos().y));
                if(ok){
                    const auto pos=ImGui::GetCursorScreenPos();
                    ImGui::Dummy(ImVec2(mark,mark));
                    ImGui::RenderCheckMark(ImGui::GetWindowDrawList(),
                        ImVec2(pos.x+mark*.15f,pos.y+mark*.15f),
                        ImGui::GetColorU32(UI::SuccessText),mark*.7f);
                    if(ImGui::IsItemHovered())UI::Hint("Operational");
                }else{
                    const auto tint=health==OperationHealth::Suspended?UI::DestructiveText:
                        health==OperationHealth::Degraded?UI::WarningText:ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);
                    UI::WrappedColoredText(tint,label);
                }
            }
        }
            if(live.busy){
                ImGui::TextDisabled("Companion operation in progress...");
                if(live.checking&&!live.togglePending&&RenderActionButton(live.enabled?"Disable Live (cancel check)":"Enable Live (cancel check)"))
                    Submit(live.enabled?Action::Disable:Action::Enable);
            }
            else{
                if(RenderActionButton("Check for updates"))Submit(Action::Check);
                if(live.updateAvailable&&live.candidate){
                    ImGui::Text("Available version: %s",live.availableVersion.c_str());
                    if(RenderActionButton(live.manualSelected?"Replace with GitHub release":live.installed?"Update from GitHub":"Install from GitHub"))Submit(Action::Install,*live.candidate);
                }
                if(RenderActionButton(live.enabled?"Disable Live":"Enable Live"))
                    Submit(live.enabled?Action::Disable:Action::Enable);
                if(RenderActionButton("Open companion folder"))Submit(Action::OpenFolder);
                ImGui::TextWrapped("Manual installation: place a trusted GW2Live.dll in this folder and select Install local DLL. If Live is enabled, it activates immediately.");
                if(RenderActionButton("Install local DLL"))Submit(Action::ImportManual);
                if(live.installed&&RenderActionButton("Remove Live"))Submit(Action::Remove);

            }

    }
    if(RenderActionButton("Copy diagnostics")){
        CopyToClipboard(Report(Live::RuntimeHost::DiagnosticStatus()));
    }
}
}
void RenderLiveHeader(){
    const auto live=Live::RuntimeHost::DiagnosticStatus();
    auto* window=ImGui::GetCurrentWindow();
    const auto title=window->TitleBarRect();
    const auto& style=ImGui::GetStyle();
    const float font=ImGui::GetFontSize();
    // Follow the native title text placement, not the content cursor.
    // The Live label is plain colored text, with no button background.
    float padLeft=style.FramePadding.x,padRight=style.FramePadding.x+font;
    if(!(window->Flags&ImGuiWindowFlags_NoCollapse)){
        if(style.WindowMenuButtonPosition==ImGuiDir_Left)padLeft+=font;
        if(style.WindowMenuButtonPosition==ImGuiDir_Right)padRight+=font;
    }
    if(padLeft>style.FramePadding.x)padLeft+=style.ItemInnerSpacing.x;
    if(padRight>style.FramePadding.x)padRight+=style.ItemInnerSpacing.x;
    const float titleWidth=ImGui::CalcTextSize("Alter Ego").x;
    const float align=style.WindowTitleAlign.x;
    if(align>0.f&&align<1.f){
        const float centerness=1.f-std::abs(align-0.5f)*2.f;
        const float extend=std::min(std::max(padLeft,padRight),title.GetWidth()-padLeft-padRight-titleWidth);
        padLeft=std::max(padLeft,extend*centerness);
        padRight=std::max(padRight,extend*centerness);
    }
    const float textLeft=title.Min.x+padLeft+std::max(0.f,(title.GetWidth()-padLeft-padRight-titleWidth)*align);
    const float left=textLeft+titleWidth+style.ItemSpacing.x;
    const auto source=HeaderSource(live.enabled,live.active,live.sharedLayoutSuspended,
        !live.activationFailure.empty(),live.capabilities,live.degradedOperations|live.continuity.starved);
    const auto size=ImGui::CalcTextSize(source.text);
    const ImRect bounds(ImVec2(left,title.Min.y),ImVec2(left+size.x,title.Max.y));
    bool hovered=false;
    if(bounds.Max.x<=title.Max.x-padRight){
        // Pure draw and hover: no ImGui item, active ID, button or popup.
        // The native title bar retains its normal drag/collapse behavior.
        auto* draw=window->DrawList;
        draw->PushClipRect(title.Min,title.Max,false);
        draw->AddText(ImVec2(bounds.Min.x,title.Min.y+(title.GetHeight()-size.y)*0.5f),
            ImGui::GetColorU32(Live::SourceUI::Color(source.problem)),source.text);
        draw->PopClipRect();
        hovered=ImGui::IsWindowHovered()&&bounds.Contains(ImGui::GetIO().MousePos);
    }
    if(hovered){
        std::string tip=HealthLabel(live);
        if(source.problem)tip+="\nAffected Live functions may require API alternatives where available.";
        if(live.active&&live.enabled&&(live.degradedOperations||live.continuity.starved||live.sharedLayoutSuspended))
            for(const auto& domain:Domains)if((live.capabilities&domain.bit)&&
                (live.sharedLayoutSuspended||((live.degradedOperations|live.continuity.starved)&domain.bit))){
                tip+="\n";tip+=domain.name;tip+=": ";tip+=DomainLabel(live,domain);
            }
        UI::Hint(tip.c_str());
    }
}
void NotifyLiveHealth(){
    static Live::Health::Notifications notices;
    if(!APIDefs)return;
    const auto live=Live::RuntimeHost::Status();
    switch(notices.Update(live.enabled,live.active,live.degradedOperations,live.acceptedOperations,
        live.sharedLayoutSuspended,!live.active&&!live.activationFailure.empty())){
    case Notice::Reduced:APIDefs->GUI_SendAlert("GW2 Live: reduced functionality. See Live settings for details.");break;
    case Notice::Unavailable:APIDefs->GUI_SendAlert("GW2 Live: unavailable. See Live settings for details.");break;
    case Notice::Restored:APIDefs->GUI_SendAlert("GW2 Live: previously affected operations recovered.");break;
    default:break;
    }
}

// UI authority is one explicit click. Only the ordinary frame pump advances
// the finite command, so closing Nexus options cannot interrupt the job.
static RefreshStatus::FullSync fullSync;
void PollFullSync(AchievementRuntime::Coordinator& achievements){
    using S=RefreshStatus::FullSync;
    if(!fullSync.Running())return;
    const auto registry=NativeAccounts::SelectionRevision();
    fullSync.Advance(registry.credentials);
    if(!fullSync.Running()||fullSync.pending||!registry.ready||NativeAccounts::InventorySource::Busy()||
        GW2API::GetFetchStatus()==FetchStatus::InProgress)return;
    const auto receipt=fullSync.Reserve();
    const auto epoch=fullSync.generation;
    switch(fullSync.stage){
    case S::Characters:GW2API::SyncAllCharacters(epoch,receipt);break;
    case S::Storage:NativeAccounts::SyncAccountStorage(epoch,receipt);break;
    case S::Collections:{
        namespace P=PrivateAccountAcquisition;
        auto run=std::make_shared<P::CollectionRun>();run->fullSync=true;
        const auto result=NativeAccounts::RequestPrivateAccountData({},epoch,true,run,receipt);
        if(result==P::Start::Deferred)fullSync.pending.reset();
        else if(result==P::Start::Unavailable)RefreshStatus::Finish(receipt,false);
        break;
    }
    case S::Progress:SyncAccountProgress(epoch,achievements,receipt);break;
    default:break;
    }
}
static void RenderFullSync(){
    using S=RefreshStatus::FullSync;
    const auto revision=NativeAccounts::SelectionRevision();
    const bool ready=revision.ready&&NativeAccounts::Ready()&&NativeAccounts::HasLinkedAccounts();
    if(UI::AvailableActionButton("Full API sync",UI::ButtonRole::Standard,ready&&!fullSync.Running(),
        !ready?"Link a verified account first.":"A full sync is already running."))
        fullSync.Start(revision.credentials);
    ImGui::SameLine();
    ImGui::TextDisabled("All linked accounts");
    if(ImGui::IsItemHovered())UI::Hint("Refresh all permitted character, storage, collection, achievement and Vault data. This may make many requests. Live remains primary while enabled.");
    if(fullSync.Running())ImGui::TextWrapped("Syncing %s (%d/4)",S::Label(fullSync.stage),int(fullSync.stage));
    if(fullSync.stage==S::Changed)ImGui::TextWrapped("Account configuration changed. Sync stopped.");
    if(fullSync.stage==S::Finished){
        if(!fullSync.incomplete)ImGui::TextDisabled("Full API sync finished.");
        else{
            std::string issues;
            for(const auto stage:{S::Characters,S::Storage,S::Collections,S::Progress})
                if(fullSync.incomplete&(1u<<stage)){if(!issues.empty())issues+=", ";issues+=S::Label(stage);}
            ImGui::TextWrapped("Some data could not be refreshed (%s). Previous results retained.",issues.c_str());
        }
    }
}
void Render(const Context& view) {
    static bool accountsOpen=!NativeAccounts::HasLinkedAccounts(),generalOpen=true,appearanceOpen=true,charactersOpen=true,refreshOpen=true,maintenanceOpen=false;
    static bool catalogsOpen=false,storageOpen=false,apiOpen=false,buildOpen=false,liveOpen=false;
    ImGui::TextDisabled("%s | %s",BuildInfo::Channel(),BuildInfo::FileVersion());
    if(const auto* warning=view.storage.activityWarning())ImGui::TextWrapped("%s",warning);
    if(view.storage.pending)ImGui::TextWrapped("Cache maintenance scheduled for restart.");
    if((!maintenanceOpen||!storageOpen)&&view.storage.result.attempted)ImGui::TextWrapped("%s",view.storage.result.message.c_str());
    if((!maintenanceOpen||!storageOpen)&&!view.storage.message.empty())ImGui::TextWrapped("%s",view.storage.message.c_str());
    if(Section("Accounts",accountsOpen)){NativeAccounts::RenderOptions();ImGui::Unindent();}
    if(Section("General",generalOpen)){
    ImGui::TextDisabled("Quick Access");
    RenderShortcutControl("Alter Ego icon",view.showQuickAccess,"Toggle the main window.",
        [&](bool visible){view.setQuickAccess(visible);view.savePreferences();});
    if(ImGui::Checkbox("Loadout mismatch indicator",&view.loadoutAlertEnabled)){
        view.setQuickAccess(view.showQuickAccess);view.savePreferences();
    }
    if(ImGui::IsItemHovered())UI::Hint("Show a persistent alert for verified active-character differences. While enabled and the main icon is shown, Characters automatic refresh keeps the active character current even when the main window is closed.");
    RenderShortcutControl("Inventory icon",view.showInventoryQuickAccess,"Open Inventory and focus search.",
        [&](bool visible){view.setInventoryQuickAccess(visible);view.savePreferences();});
    ImGui::Spacing();
    {
        using AlterEgo::FastLoadUI::Mode;
        const char* labels[]={"Off","On","Confirm first"};
        const Mode modes[]={Mode::Disabled,Mode::Enabled,Mode::Confirm};
        const int selected=view.fastLoadMode==Mode::Disabled?0:view.fastLoadMode==Mode::Confirm?2:1;
        const float fieldWidth=UI::SettingField("Fast Load");
        const bool comboOpen=UI::BeginCombo("##ae_fast_load_mode",labels[selected],0,fieldWidth);
        if(ImGui::IsItemHovered())UI::Hint("Controls load actions only; character location sampling remains available.");
        if(comboOpen){
            for(int i=0;i<3;++i)if(AlterEgo::UI::SelectableOption(labels[i],selected==i)&&i!=selected){
                view.fastLoadMode=modes[i];view.cancelFastLoad();view.savePreferences();
            }
            ImGui::EndCombo();
        }
    }
    ImGui::Spacing();
    if (ImGui::Checkbox("Warn about outdated builds##ae_warn_spec",
                        &view.warnStaleSpecialization))
        view.savePreferences();
    if(ImGui::IsItemHovered())UI::Hint("Warn when live specialization differs from the retrieved build.");
    ImGui::Spacing();
    if (ImGui::Checkbox("Detect build links in chat", &view.chatBuildDetection)) {
        view.syncChatDetection(view.chatBuildDetection);
        view.savePreferences();
    }
    if(ImGui::IsItemHovered())UI::Hint("Requires Events: Chat from Nexus.");
    if (view.chatBuildDetection) {
        ImGui::Indent(16.0f);
        if (RenderActionButton("Reset notification position")) {
            view.resetToastPosition();
            view.savePreferences();
        }
        ImGui::Unindent(16.0f);
    }

    if(ImGui::Checkbox("Event reminder sound",&view.eventReminderSound))view.savePreferences();
    if(ImGui::IsItemHovered())UI::Hint("Play the Windows notification sound at reminder delivery and once at five minutes, including while Alter Ego is closed.");
    if(ImGui::Checkbox("Auto alarm",&view.vaultAutoAlarm))view.savePreferences();
    if(ImGui::IsItemHovered())UI::Hint("Automatically remind for specific scheduled, unfinished Vault objectives. Dismiss or switch off a bell to mute that event until its objective resets.");
    ImGui::Unindent();}
    if(Section("GW2 Live",liveOpen)){RenderLiveSettings(Live::RuntimeHost::DiagnosticStatus());ImGui::Unindent();}
    if(Section("Appearance",appearanceOpen)){
    if(UI::WindowTransparencyControl())view.savePreferences();
    ImGui::Spacing();
    static bool requestedFonts=false;
    if(!requestedFonts){RequestFontList();requestedFonts=true;}
    const auto ttfs=ReadFontList();
    const auto current=Font::IsDefault(view.font)?std::string("Nexus default"):Font::DisplayName(view.font.windowsFile);
    const float fontWidth=UI::SettingField("Font");
    if(UI::BeginCombo("##fontface",current.c_str(),0,fontWidth)) {
        if(UI::SelectableOption("Nexus default",Font::IsDefault(view.font))) {
            view.font.face=Font::Face::NexusDefault;
            view.font.windowsFile.clear();
            view.savePreferences();
        }
        for(const auto& key:ttfs) {
            ImGui::PushID(key.c_str());
            if(UI::SelectableOption(Font::DisplayName(key).c_str(),view.font.face==Font::Face::Windows&&view.font.windowsFile==key)) {
                view.font.face=Font::Face::Windows;
                view.font.windowsFile=key;
                view.savePreferences();
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    UI::SameLineIfActionFits("Refresh fonts");
    if(RenderActionButton("Refresh fonts"))RequestFontList();
    if(ImGui::IsItemHovered())UI::Hint("Refresh installed Windows TTF/OTF fonts. Install additional fonts through Windows.");
    if (AlterEgo::Font::IsDefault(view.font)) {
        using namespace AlterEgo::Font;
        ImGui::SetNextItemWidth(UI::SettingField("Text size"));
        ImGui::SliderInt("##ae_default_font_scale", &view.font.defaultScalePercent,
            DefaultScalePercent, MaxDefaultScalePercent, "%d%%", ImGuiSliderFlags_AlwaysClamp);
        const bool scaleEdited = ImGui::IsItemDeactivatedAfterEdit();
        if (ImGui::IsItemHovered()) UI::Hint("Text size relative to the current Nexus font. Applies only to Alter Ego.");
        UI::SameLineIfActionFits("Reset");
        if (UI::Button("Reset##ae_default_font_scale", ImVec2(0,0), UI::ButtonRole::Compact)) {
            view.font.defaultScalePercent = DefaultScalePercent;
            view.savePreferences();
        } else if (scaleEdited) view.savePreferences();
    } else {
        ImGui::SetNextItemWidth(UI::SettingField("Font size (px)"));
        ImGui::SliderFloat("##ae_font_size", &view.font.px, 10.0f, 32.0f, "%.0f");
        if (ImGui::IsItemDeactivatedAfterEdit()) view.savePreferences();
    }

    if(!FontListReady())ImGui::TextDisabled("Discovering installed Windows fonts.");
    else if(!Font::IsDefault(view.font)&&std::find(ttfs.begin(),ttfs.end(),view.font.windowsFile)==ttfs.end())
        ImGui::TextWrapped("Selected Windows font is unavailable; Nexus default is used.");

    ImGui::Unindent();}
    if(Section("Character List",charactersOpen)){
    if(RenderRosterAppearance({view.compactCharacterList,view.showCraftingIcons,
        view.showAge,view.showPlaytime,view.showLastLogin,view.birthdayMode}))view.savePreferences();
    ImGui::Unindent();}
    if(Section("Data Refresh",refreshOpen)){
    RenderFullSync();
    if (ImGui::Checkbox("Automatic refresh##ae_auto", &view.autoRefreshEnabled)) {
        AlterEgo::AutoRefreshPolicy::SetEnabled(view.autoRefreshEnabled);
        view.tickPublicCatalogs();
        view.savePreferences();
    }
    ImGui::Indent(16.0f);
    if (!view.autoRefreshEnabled) {
        ImGui::PushItemFlag(ImGuiItemFlags_Disabled, true);
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * 0.5f);
    }
    if (ImGui::Checkbox("Refresh on specialization change##ae_auto_spec", &view.autoRefreshOnSpecialization)){
        AlterEgo::CharacterActivity::SpecSignal()=view.autoRefreshOnSpecialization;view.savePreferences();
    }
    int objectiveMinutes=AlterEgo::RefreshEngine::ObjectiveMinutes();
    ImGui::SetNextItemWidth(UI::SettingField("Objective refresh (min)"));
    if(ImGui::InputInt("##ae_objective_interval",&objectiveMinutes,1,5)){
        AlterEgo::RefreshEngine::SetObjectiveMinutes(objectiveMinutes);view.savePreferences();
    }
    if(ImGui::IsItemHovered())AlterEgo::UI::Hint("Pinned achievements, Clears and daily/weekly Wizard\'s Vault. General browsing and Special: 30 minutes.");
    if (!view.autoRefreshEnabled) {
        ImGui::PopStyleVar();
        ImGui::PopItemFlag();
    }
    ImGui::Unindent(16.0f);
    if(ImGui::TreeNode("Included datasets")){
        using namespace AlterEgo::AutoRefreshPolicy;
        ImGui::TextDisabled("Excluded datasets can still be refreshed manually.");
        ImGui::TextWrapped("Dataset exclusions also apply to demand-driven Live reads; the global API auto-refresh switch does not.");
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
    if(view.autoRefreshEnabled&&AlterEgo::AutoRefreshPolicy::GetMask()==0)
        ImGui::TextWrapped("No automatic datasets selected. Choose the datasets to authorize.");
    if(view.autoRefreshEnabled&&!AlterEgo::AutoRefreshPolicy::AccountAvailable())
        ImGui::TextWrapped("Automatic refresh paused: link a usable API key.");
    if(ImGui::TreeNode("Refresh policy")){
        ImGui::TextWrapped("Active character and visible inventory: 10 min. Browsed characters: 30 min. Armory: 30 min. Trading Post: 60 min, selected item only.");
        ImGui::TextWrapped("Manual refresh bypasses cooldown. Offline retry: 10 min. Public manual retrieval does not need an API key.");
        ImGui::TextWrapped("ArenaNet may return cached equipment or builds.");
        ImGui::TreePop();
    }

    ImGui::Unindent();}
    if(Section("Build Information",buildOpen)){
        ImGui::TextUnformatted("Alter Ego");
        ImGui::Text("Product version: %s", AlterEgo::BuildInfo::ProductVersion());
        ImGui::TextWrapped("Commit: %s", AlterEgo::BuildInfo::Commit());
        ImGui::TextWrapped("CI build: %s | Attempt: %s | Run: %s",
            AlterEgo::BuildInfo::RunNumber(), AlterEgo::BuildInfo::RunAttempt(), AlterEgo::BuildInfo::RunId());
        ImGui::TextDisabled("CI values of 0 indicate a local build.");
        ImGui::Spacing();
        ImGui::TextUnformatted("GW2 Live");
        const auto live=AlterEgo::Live::RuntimeHost::DiagnosticStatus();
        if(live.active&&live.runningInfo&&live.mappedIdentity){
            const auto& info=*live.runningInfo;
            const auto& id=*live.mappedIdentity;
            ImGui::Text("Running DLL: %u.%u.%u (%s)",static_cast<unsigned>(info.product_major),
                static_cast<unsigned>(info.product_minor),static_cast<unsigned>(info.product_patch),
                id.Manual()?"Manual":"GitHub");
            ImGui::Text("Running commit: %.12s",info.commit);
            if(ImGui::IsItemHovered())ImGui::SetTooltip("%s",info.commit);
            ImGui::Text("Running DLL SHA-256: %.12s",id.digest.c_str());
            if(ImGui::IsItemHovered())ImGui::SetTooltip("%s",id.digest.c_str());
        }else{
            ImGui::TextDisabled(live.active?"Running DLL identity unavailable":"Running DLL: None");
            if(live.mappedIdentity&&!live.active){
                ImGui::TextDisabled("Retained DLL selection (inactive): %.12s",live.mappedIdentity->digest.c_str());
                if(ImGui::IsItemHovered())ImGui::SetTooltip("%s",live.mappedIdentity->digest.c_str());
            }
        }
        if(live.selectedIdentity&&(!live.active||live.selectedIdentity!=live.mappedIdentity)){
            const auto& id=*live.selectedIdentity;
            ImGui::Text("Installed DLL: %.12s (%s)",
                id.digest.c_str(),id.Manual()?"Manual":"GitHub");
            if(ImGui::IsItemHovered())ImGui::SetTooltip("%s",id.digest.c_str());
        }
        ImGui::Unindent();
    }
    if(Section("Maintenance & Diagnostics",maintenanceOpen)){
    if(Section("Public reference catalogs",catalogsOpen)){
    auto& seedPrefs=PublicSeedRuntime::Preference();
    if(ImGui::Checkbox("Automatically download seed for new or reset public cache",&seedPrefs.automatic))view.savePreferences();
    int profile=seedPrefs.full?1:0;
    const char* profiles[]={"Standard (recommended)","Full"};
    ImGui::SetNextItemWidth(UI::SettingField("Seed profile"));
    if(UI::Combo("##ae_seed_profile",&profile,profiles,2)){seedPrefs.full=profile==1;view.savePreferences();}
    if(ImGui::IsItemHovered())UI::Hint("Standard is smaller; Full retains the additional public reference data. The selection affects the next download only.");
    const auto seedState=PublicSeedRuntime::Status();
    const bool seedInstalling=Startup::Pending(view.wiki);
    const bool seedBlocked=seedInstalling||seedState.busy;
    const char* seedReason=seedInstalling?"Startup seed installation is in progress.":
        seedState.busy?"Another seed operation is in progress.":nullptr;
    const auto seedAction=[&](const char* label){
        return UI::AvailableActionButton(label,UI::ButtonRole::Standard,!seedBlocked,seedReason);
    };
    if(seedAction("Download Seed"))PublicSeedRuntime::Download(GW2API::GetDataDirectory());
    if(!seedBlocked&&ImGui::IsItemHovered())UI::Hint("Downloads the selected public reference seed and prepares it for next startup. Newer local information is preserved.");
    UI::SameLineIfActionFits("Import Local File");
    if(seedAction("Import Local File"))PublicSeedRuntime::ChooseLocal(GW2API::GetDataDirectory());
    if(!seedBlocked&&ImGui::IsItemHovered())UI::Hint("Select a compatible public seed ZIP or SQLite database. It will be merged during the next startup.");
    if(seedAction("Download Wiki Seed"))PublicSeedRuntime::Download(GW2API::GetDataDirectory(),true);
    if(!seedBlocked&&ImGui::IsItemHovered())UI::Hint("Downloads the independent Wiki Reference seed for the next startup, regardless of ArenaNet profile.");
    UI::SameLineIfActionFits("Import Wiki File");
    if(seedAction("Import Wiki File"))PublicSeedRuntime::ChooseLocal(GW2API::GetDataDirectory(),true);
    if(!seedBlocked&&ImGui::IsItemHovered())UI::Hint("Select a compatible Wiki Reference ZIP or SQLite database. It will be merged during the next startup.");
    if(!seedInstalling&&seedState.busy&&RenderActionButton("Cancel seed operation"))PublicSeedRuntime::Cancel();
    if(seedInstalling)RenderSpinner("Initializing: Wiki reference storage");
    if(!seedState.message.empty())ImGui::TextWrapped("%s",seedState.message.c_str());
    if(!seedInstalling&&seedState.pending)ImGui::TextWrapped("Seed ready - restart the game to merge.");
    ImGui::Separator();
    const auto publicData=PublicCatalog::Get();
    auto row=[&](const char* label,int64_t stamp,std::string status,auto action,std::string details={}){
        ImGui::PushID(label);
        ImGui::TextUnformatted(label);
        UI::SameLineIfActionFits("Refresh");
        if(RenderActionButton("Refresh"))action();
        if(!details.empty())ImGui::TextDisabled("%s",details.c_str());
        if(stamp>0)ImGui::TextDisabled("Updated %s",RefreshStatus::Age(stamp,PublicCatalog::Now()).c_str());
        if(!status.empty())ImGui::TextWrapped("%s",status.c_str());
        ImGui::PopID();
    };
    auto reference=[&](const char* label,const char* dataset,auto action){
        const auto it=publicData->freshness.find(dataset);
        row(label,it==publicData->freshness.end()?0:it->second.first,PublicCatalog::DatasetStatus(dataset),action);
    };
    if(Startup::Usable(view.skinCatalogs)){
        row("Equipment upgrades",publicData->upgrades,Skinventory::Commerce::GetFetchStatus(),[]{Skinventory::Commerce::RefreshUpgradeCatalogAsync(true);},std::to_string(publicData->entries.size())+" entries");
        reference("Item discovery","public_item_discovery",[]{Skinventory::Commerce::RefreshUpgradeCatalogAsync(true,true);});
        reference("Skins","public_skins",[]{Skinventory::SkinCache::UpdateCacheAsync(true);});
    }else if(Startup::Pending(view.skinCatalogs))RenderSpinner("Initializing: Skins and Commerce");
    else ImGui::TextDisabled("Skin and Commerce initialization unavailable.");
    reference("Item stats","public_stats",[]{GW2API::FetchAllItemStatsAsync(true);});
    reference("Dyes","public_dyes",[]{GW2API::FetchDyeColorsAsync(true);});
    reference("Ranger pets","public_pets",[]{PublicCatalog::RefreshPets(GW2API::GetDataDirectory(),true);});
    reference("Revenant legends","public_legends",[]{PublicCatalog::RefreshLegends(GW2API::GetDataDirectory(),true);});
    row("Professions",0,GW2API::ProfessionMetadataStatus(),[]{GW2API::RefreshProfessionMetadataAsync();});
    row("Wizard's Vault",publicData->vault,PublicCatalog::VaultStatus(),[]{PublicCatalog::RefreshVault(GW2API::GetDataDirectory(),true);},std::to_string(publicData->objectives.size())+" objectives");
    if(Startup::Usable(view.wikiFallback)){
        const auto wikiTimers=WikiEvents::Get();
        if(Startup::Usable(view.wiki))
            row("Wiki event timers",wikiTimers->verified,WikiEvents::Status(),[]{WikiEvents::Refresh(GW2API::GetDataDirectory(),true);},std::to_string(wikiTimers->timers.size())+" phases ("+(wikiTimers->embedded?"embedded baseline":"runtime cache")+")");
        else ImGui::TextWrapped("Wiki event timers: %zu phases (%s). Durable refresh unavailable.",wikiTimers->timers.size(),wikiTimers->embedded?"embedded baseline":"retained cache");
        if(!wikiTimers->complete)ImGui::TextWrapped("Latest observation partial; prior phases retained.");
    }else if(Startup::Pending(view.wiki))RenderSpinner("Initializing: Wiki event timers");
    else ImGui::TextDisabled("Wiki reference initialization unavailable.");
    if(RenderActionButton("Retry failed reference IDs"))GW2API::RetryFailedPublicMetadataAsync();
    if(ImGui::IsItemHovered())UI::Hint("Retry failed item, skill, trait and specialization IDs (up to 200 per dataset).");
    if(ImGui::TreeNode("Catalog refresh policy")){
        ImGui::TextWrapped("Public catalogs: 7 days. Dyes: 30 days. Failed metadata retry: 24h.");
        ImGui::TextWrapped("Wiki build assets: 24h. Runtime event timers: 30 days; retry: 24h.");
        ImGui::TreePop();
    }
    ImGui::Unindent();
    }

        if(Section("Storage & Cache",storageOpen)){RenderStorageDiagnostics(view.storage,Startup::Pending(view.wiki));ImGui::Unindent();}
        if(Section("API Activity",apiOpen)){RenderApiActivity();ImGui::Unindent();}
        ImGui::Unindent();
    }
}
}
