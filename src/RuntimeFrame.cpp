#include "RuntimeFrame.h"
#include "LiveRuntime.h"
#include "AddonShared.h"
#include "AccountScopeCore.h"
#include "NativeAccounts.h"
#include "GW2API.h"
#include "IconManager.h"
#include "WikiImage.h"
#include "OwnedSkins.h"
#include "SkinCache.h"
#include "Commerce.h"
#include "ChatBridge.h"
#include "AutoRefreshPolicy.h"
#include "PublicCatalog.h"
#include "WikiEventRuntime.h"
#include "WikiConsumerRuntime.h"
#include "AchievementRuntime.h"
#include "StatisticsPageRuntime.h"
#include "AcquisitionRuntime.h"
#include "Clears.h"
#include "NavigationUI.h"

namespace AlterEgo::RuntimeFrame {
namespace {
Startup::PublicBatch publicBatch;
}
void TickAutomaticPublicCatalogs(Startup::Coordinator& startup){
    using namespace AlterEgo;
    using Batch=Startup::PublicBatch;
    using Task=Batch::Task;
    const bool enabled=AutoRefreshPolicy::Enabled(AutoRefreshPolicy::Dataset::PublicCatalog);
    const bool arena=enabled&&startup.PublicRefreshAvailable(Startup::Domain::ArenaNet);
    const bool skins=enabled&&startup.PublicRefreshAvailable(Startup::Domain::Skinventory);
    const bool wiki=enabled&&startup.PublicRefreshAvailable(Startup::Domain::Wiki);
    const auto task=publicBatch.Take({arena,arena,arena,arena,skins,wiki},
        Batch::Clock::now(),Background::Workers().Stopping());
    if(!task)return;
    const char* label=nullptr;bool launched=false;
    switch(*task){
    case Task::VaultMetadata:label="Vault metadata";launched=PublicCatalog::RefreshVault(GW2API::GetDataDirectory(),false);break;
    case Task::ItemStats:label="Item stats";launched=GW2API::FetchAllItemStatsAsync();break;
    case Task::Dyes:label="Dyes";launched=GW2API::FetchDyeColorsAsync();break;
    case Task::UpgradeCatalog:label="Upgrades";launched=Skinventory::Commerce::RefreshUpgradeCatalogAsync(false);break;
    case Task::Skins:label="Skins";launched=Skinventory::SkinCache::UpdateCacheAsync();break;
    case Task::WikiTimers:label="Wiki timers";launched=WikiEvents::Refresh(GW2API::GetDataDirectory());break;
    default:return;
    }
    // Fixed labels only. This is worker admission evidence, not HTTP
    // evidence (the transport's ApiActivity recorder owns actual attempts).
    if(APIDefs){
        const auto message=std::string("Startup public check: ")+label+
            (launched?" (worker launched)":" (no worker admitted)");
        APIDefs->Log(LOGL_INFO,"AlterEgo",message.c_str());
    }
}
void ResetPublicBatch(){publicBatch.Reset();}
MainPageFrame::MainPageFrame(Navigation::VisiblePageVisit& v,Startup::Coordinator& s,
    const bool& w,const bool& p,const std::string& c)
    :visit(v),startup(s),windowVisible(w),popoutVisible(p),currentCharacter(c),
     statisticsTouched(v.Page()==StatisticsPage),inventoryTouched(v.Page()==7),
     completionTouched(v.Page()==3||v.Page()==6){}
Startup::Domain MainPageFrame::Demand(int p) const{
    using namespace AlterEgo::Startup;
    if(p==2)return Domain::Skinventory;
    if(p==4)return Domain::Achievements;
    if(p==3||p==6)return Pending(startup.State(Domain::Achievements))?Domain::Achievements:Domain::Wiki;
    if(p==7)return Domain::Wiki;
    return popoutVisible&&!currentCharacter.empty()?Domain::Achievements:Domain::Count;
}
void MainPageFrame::Observe(int p,bool ready){
    page=p;admitted=ready;entered=ready&&visit.Observe(p);
    statisticsTouched=statisticsTouched||(ready&&p==StatisticsPage);
    inventoryTouched=inventoryTouched||(ready&&p==7);
    completionTouched=completionTouched||(ready&&(p==3||p==6));
    AlterEgo::WikiConsumers::SetDemand(ready?p:-1);
    startup.RequestOptional(Demand(windowVisible?p:-1));
    if(entered&&(p==3||p==6))ResetCompletionMeasurements();
}
MainPageFrame::~MainPageFrame(){
    const bool visible=windowVisible&&admitted;
    if(statisticsTouched&&(!visible||page!=StatisticsPage))AlterEgo::StatisticsPageRuntime::Reset();
    if(inventoryTouched&&(!visible||page!=7))AlterEgo::NativeAccounts::ResetInventoryPresentation();
    if(completionTouched&&(!visible||(page!=3&&page!=6)))ResetCompletionMeasurements();
    static bool clearsVisible=false;
    const bool clearsNow=visible&&page==6;
    if(clearsVisible&&!clearsNow)EndClearsViewDemand();
    clearsVisible=clearsNow;
    AlterEgo::WikiConsumers::SetDemand(windowVisible&&admitted?page:-1);
    startup.RequestOptional(Demand(windowVisible?page:-1));
    visit.EndFrame(windowVisible&&admitted);
}

AcquisitionFrame::AcquisitionFrame(Startup::Readiness wiki){Acquisition::BeginFrame(wiki);}
AcquisitionFrame::~AcquisitionFrame(){Acquisition::EndFrame();}
AchievementDemandFrameEnd::AchievementDemandFrameEnd(bool a,bool& r,AchievementRuntime::Coordinator& o)
    :admitted(a),rendered(r),owner(o){rendered=false;}
AchievementDemandFrameEnd::~AchievementDemandFrameEnd(){if(admitted&&!rendered)owner.EndBrowserDemand();}
VaultDemandFrame::~VaultDemandFrame(){
    static bool wasVisible=false;
    if(wasVisible&&!visible)EndVaultViewDemand();
    wasVisible=visible;
}
void Maintain(Startup::Coordinator& startup,AccountScope::Normalizer& accountNormalizer,
    std::string& selectedAccount,const std::string& currentCharacter,const bool& chatDetection,
    AchievementRuntime::Coordinator& achievements,bool achievementsAvailable,
    void (*observeCharacter)(),void (*pollAchievementPersistence)()){
    // Process icon download queue every frame
    AlterEgo::IconManager::Tick();
    if(Skinventory::WikiImage::Ready())Skinventory::WikiImage::Tick();
    Skinventory::OwnedSkins::Tick();
    // Normalize legacy saved account names to the registry GUID. The active
    // character and the selected browsing account are independent.
    auto accountRevision=AlterEgo::NativeAccounts::SelectionRevision();
    accountRevision.identity=AlterEgo::GW2API::ActiveCharacterRevision();
    accountNormalizer.Update(accountRevision,selectedAccount,
        []{return AlterEgo::NativeAccounts::BrowsingRegistry();},
        []{return AlterEgo::GW2API::GetCurrentAccountName();});
    // Activation fences the previous context. Sample gameplay afterwards,
    // before hidden recognition or visible pages can submit automatic work.
    AlterEgo::Live::RuntimeHost::Tick();
    observeCharacter(); // local activity plus approved active-shortcut demand while hidden
    for(const auto& notice:AlterEgo::NativeAccounts::TakeRenameNotices())
        if(APIDefs&&notice.before!=notice.after){
            const auto message="Character renamed: "+notice.before+" -> "+notice.after+". Preferences preserved.";
            APIDefs->GUI_SendAlert(message.c_str());
        }
    // No host callback or inbox lock is held while decoding, fetching or drawing.
    AlterEgo::ChatBridge::Drain(currentCharacter,chatDetection);
    // Active-character and explicit inbox work has first admission opportunity.
    // Remaining public startup maintenance is paced and keeps its normal consent.
    TickAutomaticPublicCatalogs(startup);
    if(achievementsAvailable)pollAchievementPersistence(); // load/save progress even while hidden
    SyncCompletionAccountCaches(true); // selected-account Clears/Vault snapshots, even with UI hidden
    Skinventory::OwnedSkins::SetAccountName(GetEffectiveAccountName());

    if(achievementsAvailable)achievements.PollTimeout();

}
}
