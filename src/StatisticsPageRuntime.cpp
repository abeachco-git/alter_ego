#include <windows.h>
#include <algorithm>
#include <map>
#include <memory>
#include <mutex>
#include <climits>
#include "StatisticsPageRuntime.h"
#include "StatisticsView.h"
#include "StatisticsMosaicSettings.h"
#include "CharacterCoordination.h"
#include "CharacterActivity.h"
#include "CharacterActivityRuntime.h"
#include "CharacterOrderCore.h"
#include "GW2API.h"
#include "NativeAccounts.h"
#include "PrivateAccountAcquisition.h"
#include "InventoryPublicationCore.h"
#include "AutoRefreshPolicy.h"
#include "RefreshUI.h"
#include "LibraryHost.h"
#include "LibraryView.h"
#include "IconManager.h"
#include "AddonShared.h"
#include "UIControls.h"

namespace AlterEgo::StatisticsPageRuntime {
using namespace AlterEgo::LibraryView;
using CharacterActivityRuntime::CharacterLastLogin;
static StatisticsDashboard::Preferences g_StatisticsLayout;
// Read-only projection of the current roster and existing cached scopes.
// The Statistics view keeps only compact derived data, not source snapshots.
struct StatisticsStatusSample {
    AlterEgo::RefreshStatus::Aggregate aggregate,accountCoverage,storageCoverage,characterCoverage;
    std::vector<AlterEgo::CharacterIdentity::Address> refresh,automatic;
    std::vector<AlterEgo::NativeAccounts::InventorySource::Account> accountRefresh;
    bool recentCompletion=false;
};
// Time is in scheduler seconds, not frames. Read-model publications and
// admission/policy changes invalidate immediately; intermediate worker
// progress is sampled at the next second if no other key changes.
struct StatisticsPageState {
    AlterEgo::StatisticsView::PageEditor mosaic;
    AlterEgo::Statistics::VisitProjection<AlterEgo::StatisticsView::Prepared> data;
    AlterEgo::Statistics::VisitKeyMemo<AlterEgo::NativeAccounts::InventorySource::ReadModel> visitKey;
    std::vector<AlterEgo::RefreshStatus::Receipt> receipts;
    std::shared_ptr<PrivateAccountAcquisition::CollectionRun> collectionRun;
    PrivateAccountAcquisition::CollectionVisit collectionVisit;
    RefreshStatus::Receipt collectionReceipt;
    std::map<std::pair<std::string,std::string>,int64_t> collectionEvidence;
    CollectionCompletion::AccountResults collectionCompletion;
    // Only the live freshness footer uses this index. It never invalidates
    // the displayed visit projection or owns a character source snapshot.
    std::weak_ptr<const std::vector<AlterEgo::Character>> statusSource;
    std::map<AlterEgo::CharacterOrder::Key,size_t> statusIndex;
    std::weak_ptr<const AlterEgo::NativeAccounts::InventorySource::ReadModel> statusInventory;
    AlterEgo::RefreshStatus::SampleCache<AlterEgo::Statistics::FooterKey,StatisticsStatusSample> footer;
    void ResetCollectionDemand(){
        if(collectionRun)collectionRun->visible=false;
        collectionRun.reset();collectionReceipt.reset();collectionVisit={};
    }
    void Reset(){ResetCollectionDemand();collectionEvidence.clear();collectionCompletion.clear();
        mosaic.Leave();data.Reset();visitKey.Reset();receipts.clear();statusSource.reset();statusIndex.clear();statusInventory.reset();footer.Reset();}
};
static StatisticsPageState g_StatisticsPage;

void WritePreferences(nlohmann::json& j){StatisticsDashboard::WritePreferences(j,g_StatisticsLayout);}
void RestorePreferences(const nlohmann::json& j){
    g_StatisticsLayout=StatisticsDashboard::ReadPreferences(j);
    g_StatisticsPage.mosaic.Leave();g_StatisticsPage.mosaic.ObserveLoaded(g_StatisticsLayout);
}
void ObserveSave(bool success){g_StatisticsPage.mosaic.ObserveSave(g_StatisticsLayout,success);}
void Reset(){g_StatisticsPage.Reset();}
void Shutdown(){g_StatisticsPage.mosaic.Shutdown();g_StatisticsPage.Reset();}
void RecordReceipt(RefreshStatus::Receipt receipt){if(receipt)g_StatisticsPage.receipts.push_back(std::move(receipt));}

static AlterEgo::StatisticsView::Prepared PrepareStatistics(
    const std::vector<AlterEgo::Character>& snapshotRows,
    const std::shared_ptr<const AlterEgo::NativeAccounts::InventorySource::ReadModel>& inventory,
    int64_t now,const std::string& selectedAccount){
    namespace S=AlterEgo::CharacterScopes;
    namespace C=AlterEgo::CharacterCalendar;
    namespace R=AlterEgo::Statistics;
    using namespace AlterEgo;
    const auto* snapshot=&snapshotRows;
    const auto& accounts=inventory->accounts;
    const auto today=C::LocalToday();
    R::Projection projection;
    projection.all=selectedAccount.empty()&&GW2API::IsMultiAccount();
    auto& rows=projection.rows;auto& accountRows=projection.accounts;
    std::map<CharacterOrder::Key,const Character*> cache;
    for(const auto& ch:*snapshot)cache.emplace(CharacterOrder::Key{ch.account_name,ch.name},&ch);
    using InvKey=std::pair<std::string,std::string>;
    struct BagEvidence {
        R::SlotEvidence containers;
        std::map<uint32_t,std::optional<uint32_t>> equipped;
        std::map<uint32_t,R::SlotEvidence> contents;
    };
    std::map<InvKey,BagEvidence> bags;
    std::map<InvKey,R::SlotEvidence> accountStorage;
    std::map<std::string,std::map<uint32_t,int64_t>> armory;
    namespace I=NativeAccounts::InventorySource;
    const auto admission=I::DisplayLiveItemAdmission(*inventory,selectedAccount);
    const auto selection=NativeInventory::LiveStockSelection::From(inventory->inventory.liveItems,admission,inventory->inventory.rows);
    const auto capacityStamp=[&](const std::string& account,const std::string& scope,const std::string& name){
        const auto live=I::StorageApiCoverageStamp(*inventory,admission,account,scope,name,I::StoragePositions);
        if(live)return *live;
        const auto historical=admission.history.find({account,scope,name});
        if(historical!=admission.history.end()&&selection.Replaces(account,scope,name))
            return historical->second.first/1000000;
        const auto state=inventory->scopes.find({account,scope,name});
        return state==inventory->scopes.end()?int64_t{0}:state->second.success;
    };
    for(const auto& bag:inventory->inventory.bags){
        if(selection.Replaces(bag.account,"Bags",bag.character)||selection.At(bag.account,"Bags",bag.character,
            std::string(NativeInventory::EquippedBagPrefix)+std::to_string(bag.container.position)))continue;
        auto& evidence=bags[{bag.account,bag.character}];
        evidence.containers.Add(bag.container.position,!bag.container.item);
        if(bag.container.item)evidence.equipped.emplace(bag.container.position,bag.container.capacity);
    }
    const auto recordSlots=[&](const auto& source,auto include){
        for(const auto& raw:source){
            const auto& slot=raw.slot;
            if(!include(raw)||NativeInventory::InstalledObservation(slot))continue;
            if(NativeInventory::EquippedBagObservation(slot)){
                const auto index=NativeInventory::PositionIndex(std::string_view(slot.position).substr(NativeInventory::EquippedBagPrefix.size()));
                auto& evidence=bags[{slot.account,slot.character}];
                if(!index){evidence.containers.valid=false;continue;}
                evidence.containers.Add(*index,!slot.id);
                if(slot.id)evidence.equipped.emplace(*index,slot.bagCapacity);
                continue;
            }
            if(slot.character.empty()){
                if(slot.scope=="Bank"||slot.scope=="Shared inventory"){
                    auto& evidence=accountStorage[{slot.account,slot.scope}];
                    const auto position=NativeInventory::PositionIndex(slot.position);
                    if(position)evidence.Add(*position,slot.id==0);else evidence.valid=false;
                }else if(slot.scope=="Legendary Armory"&&slot.id&&slot.count>0)
                    armory[slot.account].emplace(slot.id,slot.count);
            }
            if(slot.scope!="Bags")continue;
            auto& evidence=bags[{slot.account,slot.character}];
            const auto position=NativeInventory::DecodePhysicalPosition(slot);
            if(!position){evidence.containers.valid=false;continue;}
            evidence.contents[position->first-1].Add(position->second-1,slot.id==0);
        }
    };
    // Unknown quantity still establishes an occupied position. Explicit
    // empties override only their coordinates unless extent is complete.
    const auto fallback=[&](const auto& row){
        const auto& s=row.slot;
        return !NativeInventory::EquippedBagObservation(s)&&!selection.Replaces(s.account,s.scope,s.character)&&
            !selection.Position(s)&&!selection.RetiresDependency(s);
    };
    recordSlots(inventory->inventory.rows,fallback);
    recordSlots(inventory->inventory.nonStock,fallback);
    recordSlots(inventory->inventory.liveItems,[&](const auto& row){return selection.Selected(row);});
    for(const auto& account:accounts){
        if(!selectedAccount.empty()&&account.id!=selectedAccount)continue;
        if(inventory->blockedCredentials.count(account.id))continue;
        const auto roster=inventory->inventory.rosters.find(account.id);
        R::AccountRow profile;profile.id=account.id;profile.label=account.label.empty()?account.name:account.label;
        profile.rosterKnown=roster!=inventory->inventory.rosters.end();
        const auto completion=inventory->inventory.collectionCompletion.find(account.id);
        if(completion!=inventory->inventory.collectionCompletion.end())profile.collectionCompletion=completion->second;
        {
            const auto facts=inventory->inventory.accountFacts.find(account.id);
            if(facts!=inventory->inventory.accountFacts.end())for(const auto& [field,value]:facts->second){
                const auto stamp=value.observedUs/1000000;
                if(stamp>0&&stamp<=now)profile.facts.emplace(field,R::AccountValue{stamp,value.number,value.text});
            }
            for(const char* scope:{"Bank","Shared inventory","Legendary Armory"}){
                const auto stamp=capacityStamp(account.id,scope,{});
                if(stamp<=0||stamp>now)continue;
                if(std::string(scope)=="Legendary Armory"){
                    if(inventory->inventory.selectedArmory.count(account.id)&&!I::ArmoryCoverageStamp(*inventory,account.id))continue;
                    const auto entries=armory.find(account.id);
                    int64_t types=0,copies=0;bool valid=true;
                    if(entries!=armory.end())for(const auto& [id,count]:entries->second){
                        if(count>INT64_MAX-copies){valid=false;break;}++types;copies+=count;
                    }
                    if(valid){profile.armoryTypes=types;profile.armoryCopies=copies;profile.armoryStamp=stamp;}
                    continue;
                }
                const auto slots=accountStorage.find({account.id,scope});
                const auto counts=slots==accountStorage.end()?std::make_pair(int64_t(0),int64_t(0)):slots->second.Counts();
                if(std::string(scope)=="Bank"){profile.bank=counts.first;profile.bankFree=counts.second;profile.bankStamp=stamp;
                    if(profile.bank>=0&&profile.bank%NativeInventory::BankSlotsPerTab==0)profile.bankTabs=profile.bank/NativeInventory::BankSlotsPerTab;}
                else {profile.shared=counts.first;profile.sharedFree=counts.second;profile.sharedStamp=stamp;}
            }
        }
        accountRows.push_back(std::move(profile));
        if(roster==inventory->inventory.rosters.end()){++projection.unknownAccounts;continue;}
        const auto accountBindings=inventory->bindings.find(account.id);
        static const CharacterIdentity::Bindings noBindings;
        const auto& bindings=accountBindings==inventory->bindings.end()?noBindings:accountBindings->second;
        for(const auto& name:roster->second){
            R::Row row;row.account=account.id;row.label=account.label.empty()?account.name:account.label;row.name=name;
            S::Stamps stamps{};
            const auto binding=bindings.find(name);
            if(binding!=bindings.end()){
                row.id=binding->second.id;
                const auto found=cache.find({account.id,name});
                if(found!=cache.end()){
                    const auto& ch=*found->second;
                    const auto evidence=CharacterIdentity::Normalize({ch.created,ch.profession,ch.race});
                    if(evidence&&*evidence==binding->second.evidence){
                        const auto core=ch.scope_stamps[S::Index(S::Core)],craft=ch.scope_stamps[S::Index(S::Crafting)];
                        if(core>0&&core<=now){
                            row.coreStamp=core;row.created=ch.created;row.profession=ch.profession;row.race=ch.race;row.gender=ch.gender;row.level=ch.level;
                            row.seconds=ch.age>=0?ch.age:-1;row.deaths=ch.deaths>=0?ch.deaths:-1;row.birthday=C::Evaluate(C::Parse(ch.created),today);
                        }
                        for(auto scope:S::Ordered){
                            const auto stamp=ch.scope_stamps[S::Index(scope)];
                            if(stamp>0&&stamp<=now)stamps[S::Index(scope)]=stamp;
                        }
                        if(stamps[S::Index(S::Builds)]>0)row.capacity.buildTabs=static_cast<int64_t>(ch.build_tabs.size());
                        if(stamps[S::Index(S::Tabs)]>0)row.capacity.equipmentTabs=static_cast<int64_t>(ch.equipment_tab_names.size());
                        if(craft>0&&craft<=now&&ch.crafting_cached){
                            row.craftStamp=craft;
                            for(size_t i=0;i<ch.crafting.size();++i)if(!ch.crafting[i].empty())row.crafts.push_back({ch.crafting[i],i<ch.crafting_levels.size()?ch.crafting_levels[i]:-1,i<ch.crafting_active.size()?std::optional<bool>(ch.crafting_active[i]):std::nullopt});
                        }
                        const auto login=CharacterLastLogin(ch);if(login>0&&login<=now)row.login=login;
                    }
                }
            }
            if(binding!=bindings.end()){
                const auto stamp=capacityStamp(account.id,"Bags",name);
                const auto b=bags.find({account.id,name});
                if(CharacterIdentity::AdmittedBinding(bindings,name,binding->second)&&
                   stamp>0&&stamp<=now&&b!=bags.end()){
                    const auto& evidence=b->second;
                    const auto [count,empty]=evidence.containers.Counts();
                    if(count>=0){
                        row.capacity.bagSlots=count;row.capacity.equippedBags=count-empty;
                        int64_t total=0,free=0;bool complete=true;
                        for(const auto& [position,capacity]:evidence.equipped){
                            const auto contents=evidence.contents.find(position);
                            if(contents==evidence.contents.end()){
                                if(!capacity||*capacity!=0)complete=false;
                                continue;
                            }
                            const auto [slots,available]=contents->second.Counts(capacity);
                            if(slots<0){complete=false;break;}
                            total+=slots;free+=available;
                        }
                        for(const auto& [position,contents]:evidence.contents)
                            if(!evidence.equipped.count(position))complete=false;
                        if(complete){row.capacity.inventory=total;row.capacity.free=free;}
                    }
                }
            }
            rows.push_back(std::move(row));
        }
    }
    return StatisticsView::Prepare(std::move(projection));
}

void Render(uint64_t visit,const std::string& selectedAccount,bool autoOnSpec,
            RefreshStatus::RosterNotice& rosterNotice,void (*contextMenu)(),bool compact){
    namespace S=AlterEgo::CharacterScopes;
    namespace R=AlterEgo::Statistics;
    using namespace AlterEgo;
    // Observe exact completion before acquiring the immutable publications.
    // Otherwise completion could race an earlier, obsolete source capture.
    bool refreshed=RefreshStatus::ConsumeUpdated(g_StatisticsPage.receipts);
    const auto snapshot=GW2API::GetCharacters();
    const auto inventory=NativeAccounts::InventorySource::ReadDisplay(selectedAccount);
    const auto& accounts=inventory->accounts;
    const auto now=CharacterActivity::Now();
    const auto roster=GW2API::InspectRosterRefresh();
    rosterNotice.Sync(roster.status,roster.message,now);
    const auto& key=g_StatisticsPage.visitKey.Resolve(visit,selectedAccount,inventory);
    const bool scopeChanged=!g_StatisticsPage.data.Matches(key);
    if(scopeChanged){
        g_StatisticsPage.receipts.clear();g_StatisticsPage.footer.Reset();refreshed=false;
        g_StatisticsPage.ResetCollectionDemand();
    }
    // A collection publication is independent of roster/storage freshness.
    // Observe only compact collection evidence on a changed publication, so
    // a completed old visit cannot strand newly stored counts in the UI.
    if(scopeChanged||g_StatisticsPage.statusInventory.lock()!=inventory){
        std::map<std::pair<std::string,std::string>,int64_t> evidence;
        CollectionCompletion::AccountResults completion;
        for(const auto& account:key.authorized){
            const auto matched=inventory->inventory.collectionCompletion.find(account);
            if(matched!=inventory->inventory.collectionCompletion.end())completion.emplace(account,matched->second);
            const auto facts=inventory->inventory.accountFacts.find(account);
            if(facts==inventory->inventory.accountFacts.end())continue;
            for(const auto& [field,fact]:facts->second){
                if(field=="skin_ownership"||std::any_of(std::begin(PrivateAccountAcquisition::Endpoints),std::end(PrivateAccountAcquisition::Endpoints),
                    [&](const auto& endpoint){return endpoint.collectionFact&&field==endpoint.collectionFact;}))
                    evidence.emplace(std::make_pair(account,field),fact.observedUs);
            }
        }
        refreshed|=!scopeChanged&&(evidence!=g_StatisticsPage.collectionEvidence||
            completion!=g_StatisticsPage.collectionCompletion);
        g_StatisticsPage.collectionEvidence=std::move(evidence);
        g_StatisticsPage.collectionCompletion=std::move(completion);
    }
    if(refreshed)g_StatisticsPage.footer.Reset();
    if(scopeChanged||refreshed)g_StatisticsPage.mosaic.ContentChanged(scopeChanged);
    auto& prepared=g_StatisticsPage.data.Ensure(key,refreshed,[&]{return PrepareStatistics(*snapshot,inventory,now,selectedAccount);});
    // Freshness and request admission remain live; only displayed statistics
    // are frozen. Reindex just the live status source on publication, not every frame.
    if(g_StatisticsPage.statusSource.lock()!=snapshot){
        g_StatisticsPage.footer.Reset();
        auto& index=g_StatisticsPage.statusIndex;index.clear();
        for(size_t i=0;i<snapshot->size();++i){const auto& ch=(*snapshot)[i];index.emplace(CharacterOrder::Key{ch.account_name,ch.name},i);}
        g_StatisticsPage.statusSource=snapshot;
    }
    const auto currentCharacter=[&](const std::string& account,const std::string& name)->const Character*{
        const auto& index=g_StatisticsPage.statusIndex;
        const auto found=index.find({account,name});
        return found==index.end()?nullptr:&(*snapshot)[found->second];
    };
    namespace I=NativeAccounts::InventorySource;
    if(g_StatisticsPage.statusInventory.lock()!=inventory){
        g_StatisticsPage.footer.Reset();g_StatisticsPage.statusInventory=inventory;
    }
    const bool ready=GW2API::GetAccountStatus()==AccountStatus::Ready;
    const bool autoEnabled=AutoRefreshPolicy::Enabled(AutoRefreshPolicy::Dataset::Characters);
    const bool busy=GW2API::GetFetchStatus()==FetchStatus::InProgress||rosterNotice.fetching;
    const bool storageBusy=I::Busy();
    uint64_t activityRevision=0;
    {
        std::lock_guard<std::mutex> lock(CharacterActivity::Mutex());
        activityRevision=CharacterActivity::State().Revision();
    }
    const R::FooterKey statusKey{now,activityRevision,AutoRefreshPolicy::GetMask(),
        ready,AutoRefreshPolicy::Enabled(),busy,storageBusy,autoOnSpec};
    const auto inspect=[&]{
        StatisticsStatusSample sample;
        const auto storageWork=I::ReadProgress(inventory->credentialEpoch);
        const auto admission=I::DisplayLiveItemAdmission(*inventory,selectedAccount);
        const auto storageInspection=[&](const I::Account& account,const std::string& scope,const std::string& name,bool qualified){
            const I::ScopeKey key{account.id,scope,name};
            // Use retained evidence from the same snapshot as the Statistics cards.
            const auto stored=inventory->scopes.find(key),live=storageWork.scopes.find(key);
            auto phase=storageWork.sharedWork.Get({inventory->credentialEpoch,key});
            if(phase==RefreshStatus::Phase::Idle)phase=storageWork.active&&*storageWork.active==key?RefreshStatus::Phase::Working:
                storageWork.pending&&*storageWork.pending==key?RefreshStatus::Phase::Queued:RefreshStatus::Phase::Idle;
            auto inspected=I::InspectPublishedScope(account.id,scope,name,stored!=inventory->scopes.end()?&stored->second:nullptr,
                live!=storageWork.scopes.end()?&live->second:nullptr,RefreshEngine::InventoryPermitted(account.permissions,scope),now,phase,
                I::PollingDemand(*inventory,admission,account.id,scope,name,I::StoragePositions).Covered());
            if(!ready)inspected.access=RefreshStatus::Access::NoAPI;
            else if(!qualified){inspected.access=RefreshStatus::Access::Unverified;inspected.success=0;inspected.fresh=false;}
            sample.aggregate.Add(inspected,now);
            (scope==RefreshEngine::AccountProfile?sample.accountCoverage:sample.storageCoverage).Add(inspected,now);
        };
        for(const auto& account:accounts){
            if(!selectedAccount.empty()&&account.id!=selectedAccount)continue;
            const bool qualified=!inventory->blockedCredentials.count(account.id);
            if(qualified&&(account.permissions.count("account")||account.permissions.count("inventories")))
                sample.accountRefresh.push_back({account.id,account.name,account.label,account.permissions});
            for(const char* scope:{RefreshEngine::AccountProfile,"Bank","Shared inventory","Legendary Armory"})
                storageInspection(account,scope,{},qualified);
            const auto accountRoster=inventory->inventory.rosters.find(account.id);
            if(accountRoster==inventory->inventory.rosters.end()){
                RefreshStatus::Scope missing;missing.automatic=autoEnabled;
                missing.access=!ready?RefreshStatus::Access::NoAPI:!account.permissions.count("characters")?RefreshStatus::Access::Denied:RefreshStatus::Access::Unverified;
                sample.aggregate.Add(missing,now);sample.characterCoverage.Add(missing,now);
                continue;
            }
            const auto accountBindings=inventory->bindings.find(account.id);
            static const CharacterIdentity::Bindings noBindings;
            const auto& bindings=accountBindings==inventory->bindings.end()?noBindings:accountBindings->second;
            for(const auto& name:accountRoster->second){
                S::Stamps stamps{};
                const auto binding=bindings.find(name);
                const bool bound=qualified&&binding!=bindings.end();
                if(bound){
                    if(account.permissions.count("characters"))sample.refresh.push_back({account.id,name,binding->second,inventory->credentialEpoch});
                    if(const auto* ch=currentCharacter(account.id,name)){
                        const auto evidence=CharacterIdentity::Normalize({ch->created,ch->profession,ch->race});
                        if(evidence&&*evidence==binding->second.evidence){
                            for(auto scope:S::Ordered){const auto stamp=ch->scope_stamps[S::Index(scope)];
                                if(stamp>0&&stamp<=now)stamps[S::Index(scope)]=stamp;}
                            if(!ch->crafting_cached)stamps[S::Index(S::Crafting)]=0;
                        }
                    }
                }
                storageInspection(account,"Bags",name,bound);
                const auto inspection=DescribeCharacterRefresh(account.id,name,stamps,S::Statistics,now,autoOnSpec,bound);
                sample.aggregate.Merge(inspection.aggregate);
                sample.characterCoverage.Merge(inspection.aggregate);
                sample.recentCompletion=sample.recentCompletion||inspection.kind==RefreshStatus::Kind::Complete;
                if(!busy&&autoEnabled&&bound){
                    if(const auto due=DueCharacterAddress(account.id,name,stamps,S::Statistics,autoOnSpec))
                        sample.automatic.push_back(*due);
                }
            }
        }
        return sample;
    };
    const bool newSample=!g_StatisticsPage.footer.Matches(statusKey);
    auto& sample=g_StatisticsPage.footer.Get(statusKey,inspect);
    const auto& aggregate=sample.aggregate;
    // A visit projection can outlive a roster publication. Requalify its
    // stable identity against the current roster for both explicit actions.
    const auto qualifiedCharacter=[&](const R::Row& row)->const Character*{
        const auto address=NativeAccounts::ResolveCharacterAddress(CharacterIdentity::Ref{row.account,row.id});
        const auto* found=currentCharacter(row.account,row.name);
        if(!address||address->name!=row.name||!found)return nullptr;
        const auto actual=CharacterAddressFor(*found);
        return actual&&CharacterIdentity::SameAddress(*actual,*address)?found:nullptr;
    };
    const auto open=[&](const R::Row& row){
        if(const auto* found=qualifiedCharacter(row))
            RequestUserNavigation(NavigationIntent::Character(SelectCharacterIdentity(*found)));
    };
    const auto characterActions=[&](const R::Row& row){
        const auto* found=qualifiedCharacter(row);
        RenderCharacterIdentityMenuActions(row.name,row.account,false,"Copy Name",
            found&&!LibraryDraftOpen()&&!CaptureOpen());
    };
    const bool statisticsVisible=UI::BeginChild("##statistics_page",ImVec2(0,-RefreshUI::RowHeight()),false);
    if(statisticsVisible)StatisticsView::Render(prepared,g_StatisticsLayout,g_StatisticsPage.mosaic,
        {open,[](const std::string& p){return GetProfessionColor(p);},
         [](const std::string& p){const auto id=GetProfessionIconId(p);if(!id)return;const auto* icon=IconManager::GetIcon(id);
            if(icon&&icon->Resource){const float h=ImGui::GetTextLineHeight();ImGui::Image(icon->Resource,ImVec2(h,h));ImGui::SameLine();}},
         []{return SaveSettings();},characterActions,
         [compact](ImDrawList* draw,ImVec2 min,ImVec2 max,const std::string& profession,const std::string& label){
             DrawProfessionCharacterEntry(draw,min,max,profession,label,nullptr,false,0,true,{},compact,true);
         },ProfessionCharacterEntryReserve(compact,true)});
    else g_StatisticsPage.mosaic.Leave();
    ImGui::EndChild();
    // Live demand and dispatch follow actual visible frames, independently of
    // the character, account and collection API workers below.
    if(statisticsVisible)I::PollVisibleLiveDemand(selectedAccount,RefreshEngine::StatisticsDemand);
    const bool collectionVisible=statisticsVisible&&g_StatisticsLayout.Visible(11)&&g_StatisticsLayout.Expanded(11);
    auto& collectionVisit=g_StatisticsPage.collectionVisit;
    auto& collectionRun=g_StatisticsPage.collectionRun;
    const auto& collectionReceipt=g_StatisticsPage.collectionReceipt;
    if(!collectionVisible)g_StatisticsPage.ResetCollectionDemand();
    const bool collectionWorking=collectionReceipt&&collectionReceipt->load()==RefreshStatus::Completion::Pending;
    if(collectionRun&&!collectionWorking&&collectionRun->deferred.exchange(false))collectionVisit.Resume(now);
    const unsigned collectionFailures=collectionRun?collectionRun->failures.load():0;
    const auto& coverage=prepared.report;
    // The same scoped roster notice projection serves Characters and Statistics.
    // Global fetch busy is only an admission guard, never evidence that
    // another account's request failed or is refreshing this scope.
    auto kind=aggregate.Status();
    if(!ready&&kind==RefreshStatus::Kind::NoScopes)kind=RefreshStatus::Kind::NoAPI;
    if(kind==RefreshStatus::Kind::Ready&&sample.recentCompletion)kind=RefreshStatus::Kind::Complete;
    if(kind==RefreshStatus::Kind::Ready||kind==RefreshStatus::Kind::Complete||kind==RefreshStatus::Kind::Due||
        kind==RefreshStatus::Kind::Scheduled||kind==RefreshStatus::Kind::NoScopes||kind==RefreshStatus::Kind::NoData){
        if(collectionWorking)kind=RefreshStatus::Kind::Working;
        else if(collectionFailures)kind=RefreshStatus::Kind::Failed;
    }
    const auto rosterPresentation=RefreshStatus::ProjectRosterNotice(kind,rosterNotice,selectedAccount,now,false);
    kind=rosterPresentation.kind;
    const auto label=rosterPresentation.label?std::string(rosterPresentation.label):RefreshStatus::ActivityLabel(kind,now,aggregate.retryAt);
    const auto detailProvider=[&]() -> std::string {
        if(rosterPresentation.label&&kind==RefreshStatus::Kind::Failed)return rosterNotice.notice;
        if(collectionFailures)return "Some collections could not be retrieved. Verified collection data remains visible.";
        return {};
    };
    const auto activityProvider=[&]{auto rows=RefreshStatus::ActivityRows(aggregate,now,kind==RefreshStatus::Kind::Ready);
        RefreshStatus::AppendRosterActivity(rows,rosterNotice,selectedAccount,now);
        if(collectionWorking){
            const auto progress=I::ReadProgress(inventory->credentialEpoch);
            const std::string prefix="Collections / ";
            rows.push_back({"Collections",progress.current.rfind(prefix,0)==0?progress.current.substr(prefix.size()):"Retrieving"});
        }
        return rows;};
    const auto freshnessProvider=[&]{
        namespace RS=AlterEgo::RefreshStatus;
        return RS::DisplayRows{
            RS::GroupRow("Account data",sample.accountCoverage),
            RS::GroupRow("Character data",sample.characterCoverage),
            {"Characters verified",std::to_string(coverage.totals.known)+"/"+std::to_string(prepared.rows.size())},
            {"Crafting verified",std::to_string(coverage.craftKnown)+"/"+std::to_string(prepared.rows.size())},
            RS::GroupRow("Storage",sample.storageCoverage),
            {"Retrieval age",aggregate.newest?RS::Age(aggregate.newest,now)+(aggregate.oldest==aggregate.newest?"":" - "+RS::Age(aggregate.oldest,now)):"Not retrieved"}};
    };
    const char* why=!ready?"Link or verify an API account in Nexus options.":busy||storageBusy?"A character, roster or account request is already in progress.":"No eligible account or character data in this scope.";
    if(RefreshUI::Row("statistics",aggregate,"account and character data",RefreshUI::StatusState(kind),{},
        !ready||busy||storageBusy||(sample.refresh.empty()&&sample.accountRefresh.empty()&&!collectionVisible),nullptr,label.c_str(),true,now,why,nullptr,contextMenu,false,
        "Refresh account and character statistics in the selected scope.",RefreshUI::LazyDetail::From(detailProvider),RefreshUI::LazyRows::From(freshnessProvider),RefreshUI::LazyRows::From(activityProvider))){
        if(collectionVisible)collectionVisit.Refresh();
        if(!sample.refresh.empty()){
            auto receipt=RefreshStatus::NewReceipt();g_StatisticsPage.receipts.push_back(receipt);
            GW2API::RequestCharacterRefreshAddresses(sample.refresh,S::Statistics,true,receipt);
        }
        if(!sample.accountRefresh.empty()){
            auto receipt=RefreshStatus::NewReceipt();g_StatisticsPage.receipts.push_back(receipt);
            I::RequestManualRefresh(sample.accountRefresh,inventory->credentialEpoch,RefreshEngine::StatisticsDemand,{},false,false,receipt);
        }
    }else if(newSample&&!sample.automatic.empty()&&!rosterNotice.fetching&&GW2API::GetFetchStatus()!=FetchStatus::InProgress){
        // Explicit visible roster demand, not opportunistic expansion.
        // Preserve active character priority and cap each automatic job.
        auto& automatic=sample.automatic;
        const auto active=CharacterActivity::ActiveKey();
        std::stable_partition(automatic.begin(),automatic.end(),[&](const auto& address){
            return address.account==active.first&&address.name==active.second;
        });
        if(automatic.size()>20)automatic.resize(20);
        GW2API::RequestCharacterActivityRefreshAddresses(automatic,S::Statistics);
    }else if(statisticsVisible&&newSample&&!busy&&!collectionVisit.manual&&
        (!collectionVisible||collectionVisit.requested||!AutoRefreshPolicy::Enabled())){
        // Full character summaries already provide bags. The existing storage
        // owner may repair independently due bag observations or account scopes.
        I::PollVisibleDemand(selectedAccount,RefreshEngine::StatisticsDemand,false,false);
    }
    // Keep the current visit eligible while a different owner has the worker.
    // The existing owner serializes dispatched work with storage requests.
    if(collectionVisible&&ready&&!busy&&!I::Busy()&&!collectionWorking&&collectionVisit.Due(now,AutoRefreshPolicy::Enabled())){
        auto run=std::make_shared<PrivateAccountAcquisition::CollectionRun>();
        auto receipt=RefreshStatus::NewReceipt();
        const auto admitted=NativeAccounts::RequestPrivateAccountData(selectedAccount,inventory->credentialEpoch,collectionVisit.manual,run,receipt);
        collectionVisit.Record(admitted,now);
        if(admitted==PrivateAccountAcquisition::Start::Started){
            collectionRun=std::move(run);
            g_StatisticsPage.collectionReceipt=receipt;g_StatisticsPage.receipts.push_back(std::move(receipt));
        }
    }
}

}
