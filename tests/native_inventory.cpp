#include "ScratchDirectory.h"
#include "../src/AccountTransportCore.h"
#include <fstream>
#include "../src/CharacterIdentityStore.h"
#include "../src/StoragePaths.h"
#include "../src/CharacterSelectionCore.h"
#include "../src/CharacterProvenance.h"
#include "../src/CharacterBuildTypes.h"
#include "../src/CharacterPreferenceStore.h"
#include "../src/PetOwnership.h"
#include "../src/CharacterScopes.h"
#include "../src/CharacterIdentityCache.h"
#include "../src/CharacterActivityStore.h"
#include "../src/NativeInventoryStore.h"
#include "../src/PublicCatalogCache.h"
#include "../src/SkinDataCache.h"
#include "../src/ReferenceObservation.h"
#include "../src/StartupPersonalCore.h"
#include "../src/InventoryPhysicalCore.h"
#include "../src/InventorySearchCore.h"
#include "../src/InventoryPresentationCore.h"
#include "../src/InventoryPublicationCore.h"
#include <atomic>
#include "../src/InventoryGroupCore.h"
#include "../src/CharacterOrderCore.h"
#include "../src/CharacterRosterSearch.h"
#include "../src/StatisticsCore.h"
#include "../src/StatisticsDashboard.h"
#include "../src/UIContentMeasurement.h"
#include "../src/CharacterOrderStore.h"
#include "../src/NativeProgressCore.h"
#include "../src/CompletionCache.h"
#include "../src/RefreshProgress.h"
#include "../src/RefreshStatusCore.h"
#include "../src/RefreshEngine.h"
#include "../src/CommercePriceCore.h"
#include "../src/AcquisitionQuery.h"
#include "../src/ShoppingAcquisitionCore.h"
#include "../src/AchievementCatalogCache.h"
#include "../src/AchievementDefinitionOwner.h"
#include <cassert>
#include <iostream>
#include <filesystem>
#include <chrono>
#include <thread>
#include "../src/LiveWalletPolicy.h"
#include "../src/LivePetPolicy.h"
#include "../src/LiveRuntime.h"
#include "../src/LiveStoragePolicy.h"
#include "../src/LiveMaterialsPolicy.h"
using namespace AlterEgo;
using namespace AlterEgo::NativeInventory;
#include "../src/CharacterBatchCore.h"
#include "EquipmentOwnership.h"
static void RetainedDemandRegression(){
    namespace A=CharacterActivity;
    namespace R=RefreshStatus;
    namespace S=CharacterScopes;
    namespace I=NativeAccounts::InventorySource;
    namespace P=Live::Configuration::Persistence;
    I::ReadModel v;
    const CharacterIdentity::Evidence identity{"2020-01-01T01:02:03Z","Warrior","Human"};
    const CharacterIdentity::Address a{"account","First",{1,identity,1},v.credentialEpoch};
    const CharacterIdentity::Address b{"account","Second",{2,identity,1},v.credentialEpoch};
    v.bindings[a.account]={{a.name,a.binding},{b.name,b.binding}};
    const A::Key key{a.account,a.name};
    A::Tracker activity;activity.FenceBindings(a.account,v.bindings.at(a.account));
    activity.ObserveBound(a,1,true,100);
    const auto login=[&]{return activity.InactiveLiveSession(key,a.binding);};
    Character ch;ch.account_name=a.account;ch.name=a.name;ch.profession=identity.profession;
    ch.created=identity.created;ch.race=identity.race;ch.scope_stamps.fill(90);
    BuildTemplate build;build.tab=1;build.is_active=true;build.profession=ch.profession;
    for(auto& spec:build.specializations)spec.explicitly_empty=true;
    build.terrestrial_skills.empty_slots=31;build.aquatic_skills.empty_slots=31;
    ch.build_tabs.push_back(build);ch.equipment_tab_names[1]="";
    Character gear;gear.profession=ch.profession;gear.active_equipment_tab=1;
    for(uint32_t pos=1;pos<=GWL_EQUIP_RELIC;++pos){
        EquipmentItem item;item.tab=1;item.slot=Live::Configuration::EquipmentSlot(pos);item.explicitly_empty=true;
        gear.equipment.push_back(item);
    }
    const P::Receipt builds{P::BuildFields(1,&build)},tabs{P::EquipmentFields(1,&gear)};
    Live::RuntimeHost::RetainedConfigurationObservation retained;
    retained.address=a;retained.sessionLogin=100;
    P::BrowsingHistory history;history.Observe(builds,105000000);history.Observe(tabs,106000000);
    retained.bodies=std::make_shared<const P::BrowsingBodies>(history.Project(ch.profession,[](uint32_t){return std::string{};}));
    retained.buildScope={1,P::CompleteBuildFields(builds,1,ch.profession)?1u:0u,true,true,105000000,{}};
    retained.equipmentScope={1,P::CompleteEquipmentFields<SocketCatalog>(tabs,ch,1)?1u:0u,true,true,106000000,{}};
    constexpr auto config=S::Builds|S::Tabs;
    S::LiveCoverage current;
    P::ApplyCoverage(current,ch,S::Builds,retained.buildScope,false);
    P::ApplyCoverage(current,ch,S::Tabs,retained.equipmentScope,false);
    assert(!login()&&current.current==config&&!current.retained);
    assert(!S::Due(activity,key,{},config,107,false,current));
    {
        auto copy=history;
        auto api=ch;
        api.api_observed_us[S::Index(S::Builds)]=105000000+RefreshEngine::PrecedenceUs-1;
        assert(!copy.Select(api));
        ++api.api_observed_us[S::Index(S::Builds)];
        assert(copy.Select(api)&&!copy.rows.empty()&&copy.rows.size()<history.rows.size());
        assert(std::all_of(copy.rows.begin(),copy.rows.end(),[](const auto& r){return r.observedUs==106000000;}));
    }
    auto partial=retained;partial.equipmentScope.complete=0;
    LiveItemEvidence item;
    item.slot.account=a.account;item.slot.character=a.name;item.slot.scope="Bags";item.slot.position="0/0";
    item.slot.id=42;item.slot.count=3;item.type="CraftingMaterial";item.observedUs=105000000;
    ItemBinding::Facts binding;binding.accountBound=false;binding.characterBound=false;ApplyBinding(item.slot,binding);
    auto bag=item;bag.slot.position=std::string(EquippedBagPrefix)+"0";bag.slot.id=101;bag.slot.count=1;bag.slot.bagCapacity=1;
    v.inventory.liveItems={bag,item};v.inventory.liveBagExtents[key]={item.observedUs,2};
    v.inventory.liveBagLatest[key]={item.observedUs,0};
    LiveItemAdmission active{a.account,a.name,{{"Bags",item.observedUs}}};active.completeRows["Bags"]=2;
    const auto stamp=[&](const LiveItemAdmission& admission){
        return I::StorageApiCoverageStamp(v,admission,a.account,"Bags",a.name);
    };
    assert(stamp(active)==105);
    {
        auto next=v;
        auto& container=next.inventory.liveItems.front();
        auto& child=next.inventory.liveItems.back();
        container.observedUs=child.observedUs=106000000;
        container.slot.bagCapacity.reset();
        child.slot.liveBinding->accountBound.reset();
        child.slot.count=0;child.priorCount=3;child.priorCountUs=item.observedUs;
        I::RetainStorageDetails(next,v);
        assert(child.priorDetails&&child.priorDetails->ages[0]==item.observedUs);
        assert(!container.slot.bagCapacity&&!child.slot.liveBinding->accountBound&&!child.slot.count);
        auto display=next;
        for(auto& row:display.inventory.liveItems)I::ProjectStorageDetails(row,100);
        assert(display.inventory.liveItems.front().slot.bagCapacity==1);
        const auto& seen=display.inventory.liveItems.back();
        assert(seen.slot.count==3&&seen.slot.liveBinding->accountBound==false&&seen.UsingHistory());
        assert(!active.Matches(seen));
        auto replaced=v;replaced.inventory.liveItems.back().slot.id++;
        I::RetainStorageDetails(replaced,next);
        assert(!replaced.inventory.liveItems.back().priorDetails);
    }
    {
        LiveItemAdmission expired;
        I::AdmitStorageHistory(v,expired,activity,a.account);
        assert(expired.Matches(item)&&expired.Retained(item)&&!stamp(expired));
        assert(expired.CompleteScope(v.inventory.liveItems,a.account,"Bags",a.name));
        assert(I::CurrentItemLocations(v,42,expired).empty());
    }
    activity.Finish(110);
    const auto admit=[&](const A::Tracker& tracker){
        LiveItemAdmission admission;I::AdmitRetainedBags(v,admission,tracker,a.account,a.name);return admission;
    };
    const auto held=admit(activity);
    assert(login()==100&&stamp(held)==105&&held.receipts.empty());
    const ScopeState api{a.account,"Bags",a.name,"Ready",0,90};
    const auto inspect=[&](int64_t now,R::Phase phase=R::Phase::Idle){
        return I::InspectActivityStorage(activity,key,"Bags",&api,true,true,false,now,phase,stamp(held));
    };
    assert(R::Project(inspect(111,R::Phase::Working),111)==R::Kind::Ready);
    v.inventory.liveItems.back().slot.count=0;
    assert(!stamp(held)&&R::Project(inspect(111),111)==R::Kind::Sync);
    assert(inspect(111).eligibility.at==710&&!inspect(709).eligibility.due&&inspect(710).eligibility.due);
    assert(I::StorageApiCoverageStamp(v,held,a.account,"Bags",a.name,I::StoragePositions)==105);
    v.inventory.liveItems.back().slot.count=3;v.inventory.liveItems.back().type="Weapon";
    assert(I::StorageApiRemainder(v,held,a.account,"Bags",a.name)==I::StorageInstanceDetails);
    auto reserved=activity.Begin(key,"Bags",710);
    v.inventory.liveItems.back().type=item.type;
    assert(A::CancelCoveredUnsent(false,reserved,[&]{return stamp(held).has_value();},
        [&](const auto& ticket){activity.Cancel(key,"Bags",ticket);}));
    assert(!reserved.serial&&activity.Inspect(key,"Bags",90,711).attempt==0);
    auto manual=activity.Begin(key,"Bags",712);
    assert(!A::CancelCoveredUnsent(true,manual,[&]{return stamp(held).has_value();},[](const auto&){assert(false);}));
    activity.Success(key,"Bags",manual,713);
    v.inventory.liveBagLatest[key].second=713000000;
    for(auto& row:v.inventory.liveItems)row.apiUs=713000000;
    assert(activity.Fresh(key,"Bags",713,714)&&stamp(admit(activity))==105);
    A::Tracker restored;restored.Restore(activity.Capture());
    assert(stamp(admit(restored))==105);
    activity.ObserveBound(b,1,true,720);
    assert(stamp(admit(activity))==105);
    for(int64_t now:{721,20000,90000}){
        const auto coverage=retained.Coverage(a,login(),ch);
        assert(!coverage.current&&coverage.retained==config&&coverage.observed[S::Index(S::Tabs)]==106);
        assert((S::Required(S::Compare,coverage)&S::Physical)==0);
        assert(S::Required(S::Visible(2),coverage)&S::Physical);
        assert(S::Required(S::All,coverage)&S::Physical);
        assert(S::Required(S::Compare,partial.Coverage(a,login(),ch))&S::Physical);
        assert(!S::Fresh(activity,key,ch.scope_stamps,config,now,false,coverage));
        assert(S::Due(activity,key,ch.scope_stamps,config,now,false,coverage)==config);
        assert(S::OpportunisticSummary(S::Due(activity,key,ch.scope_stamps,S::All,now,false,coverage)));
        assert(coverage.At(now).Remainder(config)==config);
        assert(coverage.At(704).Remainder(config)==0);
        assert(coverage.At(705).Remainder(config)==S::Builds);
        assert(partial.Coverage(a,login(),ch).Remainder(config)==S::Tabs);
        auto missing=ch;missing.equipment_tab_names.clear();
        assert(retained.Coverage(a,login(),missing).Remainder(config)==S::Tabs);
        auto repair=activity.Begin(key,S::Name(S::Tabs),now);
        assert(!CharacterBatch::AdmitScopeRequest(nullptr,false,S::Tabs,repair,[&]{return coverage.At(704);},
            [&](const auto& ticket){activity.Cancel(key,S::Name(S::Tabs),ticket);}));
        assert(!repair.serial&&activity.Inspect(key,S::Name(S::Tabs),90,now).attempt==0);
        auto display=held;display.equipmentReferences[key]=106000000;
        display.equipmentReferences[{b.account,b.name}]=720000000;
        assert(I::StorageApiRemainder(v,display,a.account,"Equipment",a.name)==I::StoragePhysical);
        R::Aggregate aggregate;
        assert(!inspect(704).eligibility.due&&inspect(704).success==105);
        assert(inspect(now).eligibility.due&&inspect(now).success==90);
        for(const auto* address:{&a,&b})aggregate.Add(*I::EquipmentDisplayScope(display,address->account,address->name),now);
        assert(aggregate.Timestamp()==106&&aggregate.newest==720&&aggregate.Status()==R::Kind::Ready);
        assert(R::GroupRow("Inventory",aggregate,now).value=="Up to date");
        aggregate.Add(inspect(now),now);
        assert(aggregate.Status()!=R::Kind::Ready);
    }
    auto replacement=a;++replacement.binding.id;
    assert(!retained.Coverage(replacement,login(),ch).retained);
    auto changed=a;++changed.credentialGeneration;
    assert(!retained.Coverage(changed,login(),ch).retained);
    v.blockedCredentials.insert(a.account);assert(!stamp(admit(activity)));v.blockedCredentials.clear();
    activity.ObserveBound(a,1,true,90001);
    assert(!login()&&!stamp(admit(activity))&&!retained.Coverage(a,login(),ch).retained);
    activity.Finish(90002);
    assert(login()==90001&&!stamp(admit(activity))&&!retained.Coverage(a,login(),ch).retained);
}

int case_native_inventory(int,char**){
    {
        namespace I=AlterEgo::NativeAccounts::InventorySource;
        namespace N=AlterEgo::NativeInventory;
        I::ReadModel view;
        view.accounts.push_back({"A","Account",{},{}});
        const int64_t stamp=1000000000;
        view.scopes[{"A","Legendary Armory",{}}].apiObservedUs=stamp+1000000;
        auto make=[&](uint32_t id,int64_t qty){
            N::Row r;r.slot.account="A";r.slot.scope="Legendary Armory";
            r.slot.id=id;r.slot.count=qty;return r;
        };
        view.inventory.rows={make(5,9),make(8,2),make(99,1)};
        auto& live=view.inventory.liveArmory["A"];live.latestUs=live.completeUs=stamp;
        live.members[5]={make(5,1),stamp,stamp};
        live.members[6]={make(6,0),stamp,stamp};
        live.members[7]={make(7,0),stamp,0}; // actual unknown, not zero
        live.members[8]={make(8,0),stamp,0}; // independent API quantity fallback
        assert(!I::ArmoryCoverageStamp(view,"A"));
        assert(I::SelectArmoryOwnership(view));
        const auto row=[&](uint32_t id)->const N::Row*{
            for(const auto& r:view.inventory.rows)if(r.slot.id==id)return &r;
            return nullptr;
        };
        assert(row(5)&&row(5)->slot.count==1&&row(5)->slot.physicalLiveArmory);
        assert(!row(99)&&!row(6)&&view.inventory.nonStock.size()==1&&view.inventory.nonStock.front().slot.id==6);
        assert(row(7)&&row(7)->slot.armoryQuantityUnknown&&!N::LiveQuantityKnown(row(7)->slot));
        assert(!N::PhysicalItemQuantity(row(7),nullptr));
        assert(AlterEgo::RefreshEngine::LiveStorageDemand("Items","Legendary Armory",false));
        assert(!AlterEgo::RefreshEngine::LiveStorageDemand("Items","Legendary Armory",true));
        assert(AlterEgo::RefreshEngine::LiveReadSeconds(AlterEgo::RefreshEngine::LiveReadScope::Armory)==AlterEgo::RefreshEngine::LiveStorageSeconds);
        assert(row(8)&&row(8)->slot.count==2&&!row(8)->slot.physicalLiveArmory);
        I::ReadModel partial;partial.accounts=view.accounts;partial.inventory.rows={make(99,1)};
        partial.inventory.liveArmory["A"]=live;partial.inventory.liveArmory["A"].completeUs=0;
        assert(I::SelectArmoryOwnership(partial));
        assert(std::any_of(partial.inventory.rows.begin(),partial.inventory.rows.end(),[](const auto& r){return r.slot.id==99;}));
        I::ReadModel apiWins;apiWins.accounts=view.accounts;apiWins.inventory.rows={make(5,9)};
        apiWins.inventory.liveArmory["A"]=live;apiWins.scopes[{"A","Legendary Armory",{}}].apiObservedUs=stamp+AlterEgo::RefreshEngine::PrecedenceUs;
        assert(!I::SelectArmoryOwnership(apiWins)&&apiWins.inventory.rows.front().slot.count==9);
        I::ReadModel full;full.accounts=view.accounts;full.inventory.liveArmory["A"].latestUs=full.inventory.liveArmory["A"].completeUs=stamp;
        full.inventory.liveArmory["A"].members[5]={make(5,3),stamp,stamp};
        assert(I::ArmoryCoverageStamp(full,"A")==stamp/1000000&&I::SelectArmoryOwnership(full));
        assert(I::PollingDemand(full,{},"A","Legendary Armory",{}).Covered()==stamp/1000000);
    }

    EquipmentOwnershipRegression();
    {
        namespace R=AlterEgo::RefreshStatus;
        R::FullSync sync;
        assert(sync.Start(17)&&!sync.Start(17));
        for(const auto stage:{R::FullSync::Characters,R::FullSync::Storage,R::FullSync::Collections,R::FullSync::Progress}){
            assert(sync.stage==stage);
            auto ticket=sync.Reserve();
            assert(ticket&&!sync.Reserve());
            R::Finish(R::NewReceipt(),true);sync.Advance(17);
            assert(sync.stage==stage);
            R::Finish(ticket,stage!=R::FullSync::Storage);sync.Advance(17);
        }
        assert(sync.stage==R::FullSync::Finished&&sync.incomplete==(1u<<R::FullSync::Storage));
        assert(sync.Start(18));
        auto old=sync.Reserve();sync.Advance(19);
        assert(sync.stage==R::FullSync::Changed&&!sync.Reserve());
        assert(sync.Start(19));R::Finish(old,true);sync.Advance(19);
        assert(sync.stage==R::FullSync::Characters&&sync.incomplete==0);
    }
    RetainedDemandRegression();
    {
        namespace Source=AlterEgo::NativeAccounts::InventorySource;
        Source::ReadModel published;
        published.credentialEpoch=7;
        CharacterIdentity::Address address{"account","Hero",{17,{},3},7};
        published.bindings[address.account][address.name]=address.binding;
        assert(Source::CurrentPublishedIdentity(published,address));
        auto changed=address;++changed.binding.revision;
        assert(!Source::CurrentPublishedIdentity(published,changed));
        changed=address;++changed.binding.id;
        assert(!Source::CurrentPublishedIdentity(published,changed));
        changed=address;++changed.credentialGeneration;
        assert(!Source::CurrentPublishedIdentity(published,changed));
        changed=address;changed.account="other";
        assert(!Source::CurrentPublishedIdentity(published,changed));
        published.blockedCredentials.insert(address.account);
        assert(!Source::CurrentPublishedIdentity(published,address));
        published.blockedCredentials.clear();published.bindings.clear();
        assert(!Source::CurrentPublishedIdentity(published,address));
    }
    {
        namespace S=AlterEgo::NativeAccounts::InventorySource;
        S::ReadModel model;
        CharacterIdentity::Address address{"a","Hero",{17,{},3},model.credentialEpoch};
        address.binding.evidence.profession="Warrior";
        model.bindings["a"]["Hero"]=address.binding;
        model.accounts.push_back({"a","A","",{"account","characters","inventories"}});
        Row row;row.slot.account="a";row.slot.character="Hero";row.slot.scope="Equipment";
        row.slot.position="0/Helm";row.slot.id=42;row.slot.count=1;row.slot.binding=Binding::Character;
        row.slot.boundTo="Hero";row.name="Helmet";
        model.inventory.rows.push_back(row);model.index[42]={0};
        Character current;current.profession="Warrior";current.active_equipment_tab=1;
        EquipmentItem item;item.id=42;item.tab=1;item.slot="Helm";
        ItemBinding::Facts facts;facts.accountBound=false;facts.characterBound=true;facts.owner="Other";
        ApplyEquipmentBinding(item,facts);current.equipment={item};
        LiveItemAdmission admitted;
        S::AdmitEquipmentBindings(model,address,current,admitted);
        const auto projected=admitted.EquipmentBindingFor(row.slot);
        assert(projected&&projected->binding==Binding::Character&&projected->boundTo=="Other"&&projected->count==1);
        auto detail=PrepareSelectedItem(model.inventory,{0},42,{},false,[](const auto&){return true;},admitted);
        assert(detail.personalTotal==1&&detail.liveRows.empty()&&detail.RowAt(model.inventory,0).slot.boundTo=="Other");
        auto wrong=row.slot;wrong.character="Other";assert(!admitted.EquipmentBindingFor(wrong));
        wrong=row.slot;wrong.id=43;assert(!admitted.EquipmentBindingFor(wrong));
        facts.owner.reset();ApplyEquipmentBinding(current.equipment[0],facts);
        LiveItemAdmission missingOwner;S::AdmitEquipmentBindings(model,address,current,missingOwner);
        assert(missingOwner.EquipmentBindingFor(row.slot)&&missingOwner.EquipmentBindingFor(row.slot)->boundTo.empty());
        auto duplicate=row;duplicate.slot.position="1/Helm";model.inventory.rows.push_back(duplicate);model.index[42].push_back(1);
        LiveItemAdmission ambiguous;S::AdmitEquipmentBindings(model,address,current,ambiguous);
        assert(ambiguous.equipmentBindings.empty());
        auto stale=address;++stale.binding.revision;
        S::AdmitEquipmentBindings(model,stale,current,ambiguous);
        assert(ambiguous.equipmentBindings.empty());
    }
    {
        // Active configuration location evidence is independent of retrieved
        // physical multiplicity and never adds a second armory-owned copy.
        namespace S=AlterEgo::NativeAccounts::InventorySource;
        S::ReadModel model;
        CharacterIdentity::Address address{"a","Hero",{17,{},3},model.credentialEpoch};
        address.binding.evidence.profession="Warrior";
        model.bindings["a"]["Hero"]=address.binding;
        model.accounts.push_back({"a","A","",{"account","characters","inventories"}});
        const auto add=[&](uint32_t id,const std::string& position,const std::string& scope="Equipment"){
            Row row;row.slot.account="a";row.slot.character=scope=="Equipment"?"Hero":"";
            row.slot.scope=scope;row.slot.position=position;row.slot.id=id;row.slot.count=1;
            row.name=std::to_string(id);
            model.index[id].push_back(model.inventory.rows.size());model.inventory.rows.push_back(row);
        };
        add(41,"0/WeaponA");add(42,"1/Helm");add(44,"2/WeaponB");add(90,"0","Legendary Armory");
        Character current;current.profession="Warrior";current.active_equipment_tab=1;
        const auto gear=[&](uint32_t id,const std::string& slot,int tab=1){
            EquipmentItem item;item.id=id;item.slot=slot;item.tab=tab;item.explicitly_empty=!id;
            return item;
        };
        current.equipment={gear(43,"WeaponA"),gear(42,"Helm"),gear(0,"WeaponB"),gear(90,"Relic"),gear(99,"Helm",2)};
        current.equipment.front().upgrades={55};
        Live::RuntimeHost::RetainedEquipmentObservation retained{address,100000000,1,1,
            std::make_shared<const Character>(current),100000000};
        // Both tab and physical API publications are independent; neither
        // retires the retained browsing body or changes its original age.
        assert(retained.Eligible(address,90));
        assert(!retained.Eligible(address,101)); // newer login
        auto replacement=address;++replacement.binding.id;
        assert(!retained.Eligible(replacement,90));
        assert(retained.InventoryDisplayStamp()==100000000);
        Live::RuntimeHost::ConfigurationEvidence browsing;
        Live::RuntimeHost::AttachRetainedEquipmentDisplay(browsing,retained);
        assert(browsing.equipmentRetained&&browsing.EquipmentFor(current,1));
        assert(browsing.equipmentObservedUs==retained.InventoryDisplayStamp());
        assert(browsing.EquipmentFor(current,1)->equipment[2].explicitly_empty);
        // A successful newer physical inventory retrieval is not an
        // observation of template references (including Armory usage).
        auto independent=retained;
        independent.instances=std::make_shared<const std::vector<GWL_EquipmentInstanceRow>>(1);
        independent.instanceObservedUs=100000000;
        independent.body.reset();
        assert(independent.Eligible(address,90));
        assert(independent.InventoryDisplayStamp()==100000000);
        assert(!independent.Eligible(address,101));
        assert(!independent.Eligible(replacement,90));
        S::ProjectEquipmentReferences(model,address,current,100000000);
        assert(model.displayEquipmentReferences.size()==1&&model.inventory.liveItems.size()==5);
        assert(model.inventory.rows[0].slot.priorEquipmentLocation&&model.inventory.rows[2].slot.priorEquipmentLocation);
        assert(!model.inventory.rows[1].slot.priorEquipmentLocation);
        LiveItemAdmission admission;admission.equipmentReferences=model.displayEquipmentReferences;
        InventoryDisplaySelection display(model.inventory,admission);
        namespace R=AlterEgo::RefreshStatus;
        R::Scope api;api.success=90;api.automatic=true;
        api.eligibility={R::WaitReason::LogoutGrace,180,false};
        const auto observed=S::EquipmentDisplayScope(admission,"a","Hero");
        assert(observed&&observed->success==100&&observed->fresh);
        assert(R::Project(*observed,110)==R::Kind::Ready);
        assert(R::Project(api,110)==R::Kind::Sync);
        api.failed=true;api.error="Transport failed or cancelled";
        assert(R::Project(api,110)==R::Kind::Failed&&R::Project(*observed,110)==R::Kind::Ready);
        assert(!S::EquipmentDisplayScope(admission,"a","Other"));
        assert(!S::EquipmentDisplayScope(admission,"b","Hero"));
        assert(!S::EquipmentDisplayScope({},"a","Hero"));
        assert(display.Corroboration(model.inventory.rows[1]));
        assert(!display.Replaced(model.inventory.rows[0]));
        const auto detail=[&](uint32_t id){
            const auto found=model.index.find(id);
            return PrepareSelectedItem(model.inventory,found==model.index.end()?std::vector<size_t>{}:found->second,
                id,{},false,[](const auto&){return true;},admission);
        };
        auto sword=detail(43);assert(sword.personalTotal==0&&sword.unknownQuantity&&sword.liveRows.size()==1);
        auto helm=detail(42);assert(helm.personalTotal==1&&!helm.unknownQuantity&&helm.liveRows.empty());
        auto relic=detail(90);assert(relic.personalTotal==1&&!relic.unknownQuantity&&relic.liveRows.size()==1);
        auto upgrade=detail(55);assert(upgrade.personalTotal==0&&upgrade.unknownQuantity&&upgrade.liveRows.size()==1);
        const auto sections=PhysicalSections(model.inventory,GroupPath{"a","Hero","Equipment"},false,false,admission);
        bool empty=false,newSword=false;
        for(const auto& part:sections)for(const auto& [pos,row]:part.liveCells){
            (void)pos;
            empty=empty||row->slot.id==0;newSword=newSword||row->slot.id==43;
        }
        assert(empty&&newSword);
        auto wrong=address;++wrong.binding.revision;
        S::ProjectEquipmentReferences(model,wrong,current,101000000);
        assert(model.inventory.liveItems.size()==5);
    }
    {
        // The shared configuration browsing owner retains qualified inactive
        // positions and sockets omitted by the next raw instance response.
        namespace S=AlterEgo::NativeAccounts::InventorySource;
        namespace P=AlterEgo::Live::Configuration::Persistence;
        S::ReadModel model;
        CharacterIdentity::Address address{"a","Hero",{17,{},3},model.credentialEpoch};
        address.binding.evidence.profession="Warrior";
        model.bindings["a"]["Hero"]=address.binding;
        model.accounts.push_back({"a","A","",{"account","characters","inventories"}});
        Character gear;gear.profession="Warrior";gear.active_equipment_tab=2;
        EquipmentItem item;item.id=42;item.slot="WeaponA1";item.tab=2;
        item.upgrades={55};item.upgrades_observed=true;
        item.upgrade_positions[0]={SocketPositionState::Installed,55};
        item.upgrade_positions[1]={SocketPositionState::Unused,0};
        gear.equipment={item};
        P::BrowsingHistory history;
        history.Observe(P::Receipt{P::EquipmentFields(2,&gear)},100000000);
        // Later observation knows the active marker and another location,
        // but does not observe the inactive weapon or its sockets.
        Character active;active.profession="Warrior";active.active_equipment_tab=1;
        EquipmentItem relic;relic.id=90;relic.slot="Relic";relic.tab=1;
        active.equipment={relic};
        history.Observe(P::Receipt{P::EquipmentFields(1,&active)},105000000);
        auto bodies=history.Project("Warrior",[](uint32_t){return std::string{};});
        S::ProjectBrowsingEquipmentReferences(model,address,bodies,history,nullptr,0,105000000);
        LiveItemAdmission admission;admission.equipmentReferences=model.displayEquipmentReferences;
        assert(model.inventory.liveItems.size()==3);
        for(const auto& row:model.inventory.liveItems){
            assert(admission.Matches(row)&&!row.slot.count);
            assert(row.equipmentPublicationUs==105000000);
            assert(row.observedUs==(row.slot.id==90?105000000:100000000));
            assert(row.slot.equipmentTemplate==(row.slot.id==90?1u:2u));
            assert(row.slot.equipmentTemplateActive==(row.slot.id==90));
        }
        assert(model.inventory.equipmentInstanceCounts.empty()); // no fabricated physical/group counts
        // An older ABI 1.7 instance receipt cannot restore a retired item
        // or count its components after newer typed contradictions.
        GWL_EquipmentInstanceRow old{};
        auto& base=old.equipment.appearance.equipment;
        base.template_index=1;base.active={GWL_VALUE_KNOWN,0};
        base.slot=GWL_EQUIP_WEAPON_A_MAIN;base.state=GWL_SLOT_OCCUPIED;
        base.item_id={GWL_VALUE_KNOWN,42};base.upgrades[0]={GWL_VALUE_KNOWN,55};
        old.instance_group={GWL_VALUE_KNOWN,1};
        GWL_EquipmentInstanceRow oldActive{};
        auto& activeBase=oldActive.equipment.appearance.equipment;
        activeBase.active={GWL_VALUE_KNOWN,1};activeBase.slot=GWL_EQUIP_RELIC;activeBase.state=GWL_SLOT_EMPTY;
        const std::vector<GWL_EquipmentInstanceRow> oldInstances{oldActive,old};
        assert(gwl_contract::scoped_equipment_instances(GWL_CONFIGURATION_ALL,oldInstances.data(),
            static_cast<uint32_t>(oldInstances.size()),GWL_CAP_EQUIPMENT_INSTANCES|GWL_CAP_EQUIPMENT_BINDING|GWL_CAP_EQUIPMENT_SOCKETS));
        // An explicitly observed empty replaces the earlier weapon and all
        // of its dependent installed component references.
        gear.equipment[0]={};gear.equipment[0].slot="WeaponA1";gear.equipment[0].tab=2;
        gear.equipment[0].explicitly_empty=true;
        history.Observe(P::Receipt{P::EquipmentFields(2,&gear,false)},106000000);
        bodies=history.Project("Warrior",[](uint32_t){return std::string{};});
        model.inventory.liveItems.clear();model.displayEquipmentReferences.clear();
        S::ProjectBrowsingEquipmentReferences(model,address,bodies,history,&oldInstances,100000000,106000000);
        assert(model.inventory.equipmentInstanceCounts.empty());
        assert(model.inventory.liveItems.size()==2);
        assert(std::none_of(model.inventory.liveItems.begin(),model.inventory.liveItems.end(),[](const auto& row){
            return row.slot.id==42||row.slot.id==55;
        }));
        assert(std::any_of(model.inventory.liveItems.begin(),model.inventory.liveItems.end(),[](const auto& row){
            return !row.slot.id&&row.slot.equipmentTemplate==2&&row.observedUs==106000000;
        }));
    }
    {
        // One observation, multiple templates: shared instance references
        // are distinct from independent physical ownership and deduped.
        namespace S=AlterEgo::NativeAccounts::InventorySource;
        S::ReadModel model;
        CharacterIdentity::Address address{"a","Hero",{17,{},3},model.credentialEpoch};
        address.binding.evidence.profession="Warrior";
        model.bindings["a"]["Hero"]=address.binding;
        model.accounts.push_back({"a","A","",{"account","characters","inventories"}});
        const auto equip=[](uint32_t tab,uint32_t slot,uint32_t id,uint32_t group){
            GWL_EquipmentInstanceRow r{};
            auto& base=r.equipment.appearance.equipment;
            base.template_index=tab;base.active={GWL_VALUE_KNOWN,tab==0?1u:0u};base.slot=slot;
            base.state=id?GWL_SLOT_OCCUPIED:GWL_SLOT_EMPTY;
            if(id)base.item_id={GWL_VALUE_KNOWN,id};
            if(group)r.instance_group={GWL_VALUE_KNOWN,group};
            return r;
        };
        std::vector<GWL_EquipmentInstanceRow> rows{
            equip(0,GWL_EQUIP_WEAPON_A_MAIN,42,1),
            equip(1,GWL_EQUIP_WEAPON_A_MAIN,42,1),
            equip(1,GWL_EQUIP_WEAPON_B_MAIN,42,2),
            equip(1,GWL_EQUIP_RELIC,0,0)
        };
        for(size_t i=0;i<3;++i)rows[i].equipment.appearance.equipment.upgrades[0]={GWL_VALUE_KNOWN,55};
        S::ProjectEquipmentInstanceReferences(model,address,rows,100000000);
        assert(model.inventory.equipmentInstanceCounts.at({"a","Hero",42}).first==2);
        assert(model.inventory.equipmentInstanceCounts.at({"a","Hero",55}).second==2);
        assert(std::count_if(model.inventory.liveItems.begin(),model.inventory.liveItems.end(),
            [](const auto& row){return row.slot.id==42;})==3);
        assert(std::all_of(model.inventory.liveItems.begin(),model.inventory.liveItems.end(),
            [](const auto& row){return row.slot.count==0;}));
        // Reproduce the owner screenshot: Vision has one Armory ownership
        // row but two different template-local instance groups. Ordinary
        // equipment and installed counts are already represented by API rows.
        auto grid=model;
        const auto add=[&](uint32_t id,std::string scope,std::string pos,int64_t count){
            Row row;row.slot.account="a";row.slot.scope=scope;row.slot.character=scope=="Equipment"?"Hero":"";
            row.slot.id=id;row.slot.position=std::move(pos);row.slot.count=count;
            row.type=id==90?"Trinket":id==55?"UpgradeComponent":"Weapon";
            grid.inventory.rows.push_back(std::move(row));
        };
        add(90,"Legendary Armory","0",1);
        add(42,"Equipment","0/WeaponA",1);
        add(42,"Equipment","1/Armory",1);
        add(55,"Equipment","@installed/equipment/55",2);
        auto vision=equip(0,GWL_EQUIP_ACCESSORY_1,90,3);
        auto secondVision=equip(1,GWL_EQUIP_ACCESSORY_1,90,4);
        vision.equipment.appearance.equipment.stat_id={GWL_VALUE_KNOWN,101};
        secondVision.equipment.appearance.equipment.stat_id={GWL_VALUE_KNOWN,102};
        vision.equipment.appearance.equipment.infusions[0]={GWL_VALUE_KNOWN,66};
        auto all=rows;all.push_back(vision);all.push_back(secondVision);
        grid.inventory.liveItems.clear();grid.displayEquipmentReferences.clear();
        S::ProjectEquipmentInstanceReferences(grid,address,all,104000000);
        LiveItemAdmission gridAdmission;gridAdmission.equipmentReferences=grid.displayEquipmentReferences;
        const auto layout=PhysicalSections(grid.inventory,GroupPath{"a","Hero","Equipment"},false,false,gridAdmission);
        size_t visions=0,weapons=0,installed=0;
        for(const auto& part:layout)for(size_t i=0;i<part.cells.size();++i){
            const auto* evidence=part.EquipmentAt(i);
            if(part.ItemAt(i)==90){++visions;assert(evidence&&evidence->armoryOwned==1&&evidence->observed.size()==2&&!evidence->RetrievedQuantity());}
            if(part.ItemAt(i)==42){++weapons;assert(evidence&&evidence->RetrievedQuantity()==2&&evidence->observed.size()==3);}
            if(part.ItemAt(i)==55){++installed;assert(part.key=="installed"&&evidence&&evidence->RetrievedQuantity()==2&&evidence->observed.size()==3);}
        }
        assert(visions==1&&weapons==1&&installed==1);
        // Both template references are usage-only, not unknown stacks.
        const auto visionDetail=PrepareSelectedItem(grid.inventory,{0},90,{},false,
            [](const auto&){return true;},gridAdmission);
        assert(visionDetail.personalTotal==1&&!visionDetail.unknownQuantity&&visionDetail.liveRows.size()==2);
        InventorySearchGroup ownership;ownership.count=1;
        for(const auto& row:grid.inventory.liveItems)if(row.slot.id==90)ownership.liveLocations.push_back(&row);
        assert(!ownership.liveLocations.empty());
        const auto any=[](const Slot&){return true;};
        assert(!HasUnknownItemQuantity(ownership,any));
        assert(!InventoryQuantityVisible(true,0,0,HasUnknownItemQuantity(ownership,any)));
        assert(InventoryQuantityVisible(false,0,0,false));
        assert(InventoryQuantityVisible(true,1,0,false));
        assert(InventoryQuantityVisible(true,0,1,false));
        assert(InventoryQuantityVisible(true,0,0,true));
        ownership.count=0;
        assert(HasUnknownItemQuantity(ownership,any));
        LiveItemEvidence unknownStack;unknownStack.slot.id=90;unknownStack.slot.scope="Bags";
        ownership.count=1;ownership.liveLocations.push_back(&unknownStack);
        assert(HasUnknownItemQuantity(ownership,any));
        const auto group=std::find_if(visionDetail.locations.begin(),visionDetail.locations.end(),
            [](const auto& g){return g.rows.size()==2;});
        assert(group!=visionDetail.locations.end());
        const auto amounts=visionDetail.LocationAmounts(grid.inventory,group->rows);
        assert(!amounts.hasQuantity&&!amounts.unknown&&amounts.usageLocations==2);
        std::set<uint32_t> templates;
        for(auto i:group->rows){
            assert(visionDetail.UsageOnlyAt(grid.inventory,i));
            const auto& slot=visionDetail.RowAt(grid.inventory,i).slot;
            templates.insert(slot.equipmentTemplate);
            assert(LocationLabel(slot).find("Template "+std::to_string(slot.equipmentTemplate))!=std::string::npos);
            assert(slot.equipmentTemplateActive==(slot.equipmentTemplate==1));
            assert(LocationLabel(slot).find("active when observed")==std::string::npos);
            assert(TemplateLocationLabel(slot)=="Template "+std::to_string(slot.equipmentTemplate)+" / Accessory1");
            assert(slot.stat==(slot.equipmentTemplate==1?101:102));
            assert(slot.infusions.size()==(slot.equipmentTemplate==1?1u:0u));
        }
        assert((templates==std::set<uint32_t>{1,2}));
        Slot tool;tool.scope="Equipment";tool.character="Hero";tool.position="@equipped/Pick";tool.equipmentTemplate=1;
        assert(TemplateLocationLabel(tool).empty()&&LocationLabel(tool)=="Equipment / Hero / Pick");
        auto mixed=group->rows;mixed.push_back(0);
        const auto total=visionDetail.LocationAmounts(grid.inventory,mixed);
        assert(total.hasQuantity&&!total.unknown&&total.quantity==1&&total.usageLocations==2);
        // Selected legendary rune, sigil and relic definitions are not stock.
        // Exercise the actual enriched API projection and shared list/detail
        // paths, including a single location, multiple tabs and distinct
        // same-name ordinary definitions. No metadata means no inferred zero.
        Projection effects;
        PublicProjection definitions;
        const auto definition=[&](uint32_t id,const char* name,const char* rarity,const char* type){
            definitions.items[id]={name,rarity,type,{},{}};
        };
        definition(101,"Superior Rune of Infiltration","Legendary","UpgradeComponent");
        definition(102,"Superior Sigil of Force","Legendary","UpgradeComponent");
        definition(103,"Relic of Peitha","Legendary","Relic");
        definition(104,"Superior Rune of Infiltration","Exotic","UpgradeComponent");
        definition(105,"Superior Sigil of Force","Exotic","UpgradeComponent");
        definition(106,"Relic of Peitha","Exotic","Relic");
        definition(107,"Legendary Relic","Legendary","Relic");
        definition(108,"Legendary armor","Legendary","Armor");
        definition(109,"Legendary weapon","Legendary","Weapon");
        definition(110,"Stat-selectable weapon","Ascended","Weapon");
        definition(111,"Stat-selectable armor","Ascended","Armor");
        const auto apiRow=[&](uint32_t id,const std::string& scope,const std::string& pos,int64_t count){
            Row row;row.slot.id=id;row.slot.account="a";row.slot.scope=scope;
            row.slot.character=scope=="Equipment"?"Hero":"";
            row.slot.position=pos;row.slot.count=count;effects.rows.push_back(std::move(row));
        };
        apiRow(101,"Equipment","@installed/equipment/101",1);
        apiRow(102,"Equipment","@installed/equipment/102",1);
        apiRow(103,"Equipment","0/Relic",1);
        apiRow(104,"Equipment","@installed/equipment/104",5);
        apiRow(105,"Equipment","@installed/equipment/105",2);
        apiRow(106,"Equipment","1/Relic",1);
        apiRow(107,"Legendary Armory","0",1);
        apiRow(108,"Legendary Armory","1",1);
        apiRow(109,"Legendary Armory","2",2);
        apiRow(108,"Equipment","4/Helm",1); // same exact Armory ID, not another copy
        apiRow(109,"Equipment","5/WeaponB1",1);
        apiRow(110,"Equipment","2/WeaponA1",1);
        apiRow(111,"Equipment","3/Helm",1);
        const auto liveRow=[&](uint32_t id,const std::string& pos,bool armory=false){
            LiveItemEvidence row;row.slot.id=id;row.slot.account="a";row.slot.scope="Equipment";
            row.slot.character="Hero";row.slot.position=pos;row.slot.equipmentReference=true;
            row.slot.equipmentTemplate=1;row.slot.equipmentTemplateActive=true;
            row.slot.armoryReference=armory;row.observedUs=104000000;
            effects.liveItems.push_back(std::move(row));
        };
        liveRow(101,"@equipped/Helm/Installed upgrade 1");
        liveRow(102,"@equipped/WeaponA1/Installed upgrade 1");
        liveRow(102,"@equipped/Template 2/WeaponA1/Installed upgrade 1");
        liveRow(103,"0/Relic"); // API count one is selected effect, not stock
        liveRow(107,"@equipped/Template 2/Relic",true);
        liveRow(108,"@equipped/Template 2/Helm",true);
        liveRow(109,"@equipped/Template 2/WeaponA1",true);
        liveRow(112,"@equipped/Template 3/WeaponA1"); // unknown definition
        EnrichProjection(effects,std::move(definitions));
        const auto search=[&](const std::string& scope,const LiveItemAdmission& admission){
            return SearchInventory(effects,{},{},scope,{},{},{},{},0,0,false,true,false,
                [](const auto&){return true;},[](const auto&){return true;},[](const auto&){return true;},
                [](const auto&){return true;},{},{},admission);
        };
        const auto full=search("",gridAdmission);
        const auto equippedOnly=search("Equipment",gridAdmission);
        const auto locate=[](const auto& groups,uint32_t id)->const InventorySearchGroup&{
            const auto it=std::find_if(groups.begin(),groups.end(),[&](const auto& g){return g.id==id;});
            assert(it!=groups.end());return *it;
        };
        for(uint32_t id:{101u,102u,103u}){
            const auto& owned=locate(full,id);
            assert(owned.count==0&&!HasUnknownItemQuantity(owned,any));
            assert(!InventoryQuantityVisible(true,owned.count,0,HasUnknownItemQuantity(owned,any)));
            std::vector<size_t> indices;
            for(size_t i=0;i<effects.rows.size();++i)if(effects.rows[i].slot.id==id)indices.push_back(i);
            const auto detail=PrepareSelectedItem(effects,indices,id,{},false,[](const auto&){return true;},gridAdmission);
            assert(detail.personalTotal==0&&!detail.unknownQuantity&&detail.locations.size()==1);
            const auto& locations=detail.locations.front();
            const auto amount=detail.LocationAmounts(effects,locations.rows);
            assert(amount.usageLocations==(id==102?2u:1u)&&amount.otherLocations==0);
            assert(locations.summary.otherLocations==locations.rows.size()&&!locations.bags.empty());
        }
        assert(locate(search("Equipment",{}),103).count==0); // API only relic
        for(uint32_t id:{107u,108u,109u}){
            const auto& owned=locate(full,id);
            assert(owned.count==(id==109?2:1));
            const auto& filtered=locate(equippedOnly,id);
            assert(filtered.count==0&&!HasUnknownItemQuantity(filtered,any));
        }
        assert(locate(full,104).count==5&&locate(full,105).count==2&&locate(full,106).count==1);
        assert(locate(full,110).count==1&&locate(full,111).count==1);
        assert(HasUnknownItemQuantity(locate(full,112),any));
        const auto effectGrid=PhysicalSections(effects,GroupPath{"a","Hero","Equipment"},false,false,gridAdmission);
        size_t selectedEffects=0;
        for(const auto& section:effectGrid)for(size_t i=0;i<section.cells.size();++i){
            const auto* cell=section.EquipmentAt(i);
            if(cell&&cell->SelectedEffect()){
                ++selectedEffects;assert(cell->RetrievedQuantity()==0);
            }
        }
        assert(selectedEffects==3);
        // Real active-equipment publication must pair the retained API
        // zero-contribution location rather than display it twice.
        S::ReadModel effectModel=model;
        effectModel.inventory=effects;
        effectModel.inventory.liveItems.clear();
        effectModel.displayEquipmentReferences.clear();
        S::ReindexView(effectModel);
        S::ProjectEquipmentInstanceReferences(effectModel,address,{equip(0,GWL_EQUIP_RELIC,103,1)},105000000);
        const auto selectedPosition=std::find_if(effectModel.inventory.liveItems.begin(),effectModel.inventory.liveItems.end(),
            [](const auto& row){return row.slot.id==103;});
        assert(selectedPosition!=effectModel.inventory.liveItems.end()&&selectedPosition->slot.position=="0/Relic");
        LiveItemAdmission pairedAdmission;pairedAdmission.equipmentReferences=effectModel.displayEquipmentReferences;
        const auto pairedEffect=PrepareSelectedItem(effectModel.inventory,effectModel.index.at(103),103,{},false,
            [](const auto&){return true;},pairedAdmission);
        assert(pairedEffect.personalTotal==0&&!pairedEffect.unknownQuantity&&pairedEffect.liveRows.empty());
        assert(pairedEffect.locations.size()==1&&pairedEffect.locations.front().rows.size()==1);
        auto wrong=address;++wrong.binding.revision;
        const auto before=model.inventory.liveItems.size();
        S::ProjectEquipmentInstanceReferences(model,wrong,rows,101000000);
        assert(model.inventory.liveItems.size()==before);
        // A marker-only response supplies no location, while an explicit
        // empty active slot is independently qualified even without items.
        S::ReadModel marker=model;marker.inventory.liveItems.clear();
        marker.displayEquipmentReferences.clear();
        auto unknown=equip(0,GWL_EQUIP_RELIC,0,0);
        unknown.equipment.appearance.equipment.state=GWL_SLOT_UNKNOWN;
        S::ProjectEquipmentInstanceReferences(marker,address,{unknown},102000000);
        assert(marker.displayEquipmentReferences.empty());
        S::ProjectEquipmentInstanceReferences(marker,address,{equip(0,GWL_EQUIP_RELIC,0,0)},103000000);
        LiveItemAdmission empty;empty.equipmentReferences=marker.displayEquipmentReferences;
        assert(S::EquipmentDisplayScope(empty,"a","Hero")->success==103);
    }
    {
        // Reproduce accepted receipt ahead of immutable row publication.
        // The old code samples stamp 101 while the panel still has row 100.
        namespace S=AlterEgo::NativeAccounts::InventorySource;
        namespace L=AlterEgo::NativeInventory::LiveStorage;
        using namespace std::chrono;
        S::ReadModel old;
        CharacterIdentity::Address address{"a","Hero",{17,{},3},old.credentialEpoch};
        old.bindings["a"]["Hero"]=address.binding;
        old.accounts.push_back({"a","A","",{"account","characters","inventories","wallet"}});
        GWL_Context c{};c.size=sizeof(c);c.map_id=1;c.profession=1;
        c.session_generation=c.account_generation=c.character_generation=c.credential_generation=1;
        std::memcpy(c.character,"Hero",4);
        const auto t=steady_clock::time_point{}+seconds(20);
        L::Cadences gate;
        assert(gate.Claim(L::Domain::Bags,c,false,t));
        gate.Accepted(L::Domain::Bags,c,100,t,1);
        LiveItemEvidence row;row.slot.account="a";row.slot.character="Hero";
        row.slot.scope="Bags";row.slot.position="0/0";row.slot.id=42;row.slot.count=1;row.observedUs=100;
        old.inventory.liveItems={row};
        old.liveStorageReceipts=gate.Receipts();
        LiveWallet::Cadence wallet;
        assert(wallet.Claim(c,false,t));wallet.Accepted(c,200,t);
        old.liveWalletReceipt=wallet.PublishedReceipt();
        const auto read=[&](const S::ReadModel& v,const GWL_Context& context,steady_clock::time_point now,uint64_t caps=GWL_CAP_INVENTORY){
            return S::CurrentItemLocations(v,42,S::PublishedItemAdmission(v,address,context,caps,now));
        };
        assert(read(old,c,t).size()==1);
        {
            namespace P=PetOwnership::LiveEvidence;
            P::Roster roster;
            P::Cadence pets;
            assert(pets.Claim(c,false,t));
            pets.Accepted(c,100,t);
            roster.Accept({{1,false},{2,true}},pets.PublishedReceipt());
            assert(pets.Claim(c,true,t+seconds(10)));
            pets.Accepted(c,101,t+seconds(10));
            roster.Accept({{2,false}},pets.PublishedReceipt());
            PetOwnership::Collection ownership;
            ownership[1].manual=PetOwnership::Manual::Owned;
            roster.Overlay(ownership,c,t+seconds(10));
            assert(ownership[1].State()==PetOwnership::Status::NotOwned&&ownership[2].live==false);
            ownership[1].live.reset();ownership[2].live.reset();
            roster.Overlay(ownership,c,t+seconds(35));
            assert(ownership[1].State()==PetOwnership::Status::Owned&&ownership[2].live==false);
        }
        for(auto domain:L::Domains){
            auto v=old;
            auto& projection=v.inventory;
            const std::string scope=L::Scope(domain);
            const std::string name=scope=="Bags"?"Hero":"";
            CharacterActivity::Tracker activity;
            activity.FenceBindings("a",v.bindings.at("a"));activity.ObserveBound(address,1,true,1);
            Row api;api.slot=row.slot;api.slot.scope=scope;api.slot.character=name;
            api.slot.position=name.empty()?"0":"0/0";api.slot.count=5;api.slot.binding=Binding::Unbound;
            projection.rows={api};projection.flags[42]=ItemFlags{true,false,false,false};
            LiveItemEvidence measured{api.slot,2000000};measured.slot.count=2;
            auto neighbor=measured;neighbor.slot.id=43;neighbor.slot.position=name.empty()?"1":"0/1";neighbor.observedUs=3000000;
            projection.liveItems={measured,neighbor};
            L::Cadences reads;
            assert(reads.Claim(domain,c,false,t));
            reads.Accepted(domain,c,neighbor.observedUs,t);
            v.liveStorageReceipts=reads.Receipts();
            S::ReindexView(v);
            const auto total=[&](const LiveItemAdmission& admission){
                return PrepareSelectedItem(projection,{0},42,{},false,[](const auto&){return true;},admission).personalTotal;
            };
            for(const auto when:{t,t+seconds(20)}){
                auto display=S::PublishedItemAdmission(v,address,c,L::Capability(domain),when);
                assert(total(display)==5);
                S::AdmitStorageHistory(v,display,activity,"a");
                if(domain==L::Domain::Armory){
                    // Armory quantities use account-keyed semantic ownership, never positional stock admission.
                    assert(total(display)==5&&!display.Retained(measured)&&!display.Matches(measured));
                    continue;
                }
                assert(total(display)==2&&display.Retained(measured)&&display.Matches(measured));
                const auto results=SearchInventory(projection,{},{},scope,{},{},{},{},0,0,false,true,false,
                    [](const auto&){return true;},[](const Row&){return true;},
                    [](const GuildRow&){return true;},[](const WalletRow&){return true;},{},{},display);
                assert(std::any_of(results.begin(),results.end(),[](const auto& g){return g.id==42&&g.count==2;}));
                const auto layout=PhysicalSections(projection,{"a",name,scope},false,false,display);
                bool visible=false;
                for(const auto& section:layout)for(const auto& cell:section.liveCells)
                    if(cell.second->slot.id==42&&cell.second->slot.count==2)visible=true;
                assert(visible);
                assert(!S::StorageApiCoverageStamp(v,display,"a",scope,name));
                assert(projection.liveItems.front().observedUs==2000000);
                auto& slot=projection.liveItems.front().slot;
                slot.count=0;
                if(scope!="Materials")slot.id=0;
                assert(total(display)==0);
                slot=measured.slot;
            }
            if(domain==L::Domain::Armory)continue; // no positional conflict coordinates
            projection.positionConflicts.emplace("a",scope,name,42);
            projection.positionConflictRows[{"a",scope,name,42}].insert(api.slot.position);
            projection.materialConflicts.emplace("a",42);
            v.scopes[{"a",scope,name}]={"a",scope,name,"Ready",1,1,true,false};
            assert(S::HasStorageConflict(v,api.slot));
            auto disabled=v;S::RemoveLiveConflicts(disabled);
            assert(!S::HasStorageConflict(disabled,api.slot)&&S::HasStorageConflict(v,api.slot));
            const auto stock=[&](bool fresh){
                return S::EvaluateLooseStock(disabled,42,"a","Hero",-1,{},[&](const auto&,const auto&,auto){return fresh;},false).count;
            };
            assert(stock(true)==5&&stock(false)==0);
        }
        const auto nextTime=t+seconds(10);
        assert(gate.Claim(L::Domain::Bags,c,false,nextTime));
        gate.Accepted(L::Domain::Bags,c,101,nextTime,1);
        assert(wallet.Claim(c,false,nextTime));wallet.Accepted(c,201,nextTime);
        assert(gate.CurrentStamp(L::Domain::Bags,c,nextTime)==101);
        // The preceding view retains its matching receipt, not the new
        // stamp. A real replacement takes effect with the new publication.
        assert(read(old,c,nextTime).size()==1);
        assert(old.liveWalletReceipt.CurrentStamp(c,nextTime)==200);
        auto next=old;
        next.inventory.liveItems[0].observedUs=101;
        next.inventory.liveItems[0].slot.count=2;
        next.liveStorageReceipts=gate.Receipts();
        next.liveWalletReceipt=wallet.PublishedReceipt();
        const auto updated=read(next,c,nextTime);
        assert(updated.size()==1&&updated.front().count==2);
        assert(next.liveWalletReceipt.CurrentStamp(c,nextTime)==201);
        assert(read(old,c,t+seconds(15)).empty()); // hard age bound unchanged
        assert(read(next,c,t+seconds(15)).size()==1);
        assert(read(next,c,nextTime,0).empty()); // disabled or unauthorized capability
        auto switched=c;++switched.character_generation;
        assert(read(next,switched,nextTime).empty());
        next.blockedCredentials.insert("a");assert(read(next,c,nextTime).empty());
        next.blockedCredentials.clear();next.inventory.privateReadFailed=true;
        assert(read(next,c,nextTime).empty());
    }
    {
        namespace S=AlterEgo::NativeAccounts::InventorySource;
        S::ReadModel model;
        model.accounts.push_back({"a","A","",{"account","characters","inventories"}});
        model.inventory.rosters["a"].insert("Hero");
        model.inventory.flags[42]=ItemFlags{true,false,false,false};
        Row bank;bank.slot.account="a";bank.slot.scope="Bank";bank.slot.position="0";
        bank.slot.id=42;bank.slot.count=3;bank.slot.binding=Binding::Unbound;
        model.inventory.rows.push_back(bank);
        Row material=bank;material.slot.scope="Materials";material.slot.count=2;material.slot.binding=Binding::Unknown;
        model.inventory.rows.push_back(material);
        S::ReindexView(model);
        const auto fresh=[](const std::string&,const std::string&,std::optional<int64_t>){return true;};
        auto assess=[&](const LiveItemAdmission& admission,int64_t stat=-1){
            return S::EvaluateLooseStock(model,42,"a","Hero",stat,S::SelectLiveStock(model,admission),fresh);
        };
        assert(assess({}).count==5&&assess({}).complete);
        LiveItemEvidence live;live.slot=material.slot;live.slot.position="42";live.slot.count=7;live.observedUs=100;
        model.inventory.liveItems={live};
        LiveItemAdmission admission{"a","Hero",{{"Materials",100}}};
        assert(assess(admission).count==10&&assess(admission).complete);
        auto selected=S::SelectLiveStock(model,admission);
        assert(selected.Material(42)==&model.inventory.liveItems[0]);
        const auto currentLocations=S::CurrentItemLocations(model,42,admission);
        assert(currentLocations.size()==1&&currentLocations.front().count==7);
        assert(S::CurrentItemLocations(model,42,{}).empty());
        assert(selected.Supersedes(material.slot)&&!selected.Supersedes(bank.slot));
        auto otherMaterial=material.slot;otherMaterial.account="other";
        assert(!selected.Supersedes(otherMaterial));
        SellableQuantity sale;
        for(const auto& row:model.inventory.rows)if(!selected.Supersedes(row.slot))
            sale.Add(row.slot,model.inventory.flags.at(42),true,true);
        sale.Add(selected.Material(42)->slot,model.inventory.flags.at(42),true,true);
        assert(sale.count==10);
        model.inventory.liveItems.push_back(live);
        selected=S::SelectLiveStock(model,admission);
        assert(!selected.Material(42)&&!selected.Supersedes(material.slot));
        assert(assess(admission).count==5&&assess(admission).complete);
        model.inventory.liveItems.pop_back();
        // A current semantic material balance replaces the API quantity for
        // that item, even when the API's presentation has multiple coordinates.
        Row secondMaterial=material;secondMaterial.slot.position="1";secondMaterial.slot.count=4;
        model.inventory.rows.push_back(secondMaterial);S::ReindexView(model);
        model.inventory.liveItems[0].materialComparable=false;
        selected=S::SelectLiveStock(model,admission);
        assert(selected.Material(42)&&selected.Supersedes(material.slot)&&selected.Supersedes(secondMaterial.slot));
        assert(assess(admission).count==10&&assess(admission).complete);
        auto grid=PhysicalSections(model.inventory,{"a","","Materials"},false,false,admission);
        size_t apiCells=0,separateLive=0;
        for(const auto& section:grid)for(size_t i=0;i<section.cells.size();++i){
            if(section.cells[i]){++apiCells;assert(!section.LiveAt(i));}
            else if(section.LiveAt(i))++separateLive;
        }
        assert(apiCells==0&&separateLive==1);
        model.inventory.rows.pop_back();S::ReindexView(model);
        model.inventory.liveItems[0].materialComparable=true;
        assert(assess(admission,123).count==0&&!assess(admission,123).complete);
        model.inventory.liveItems[0].slot.count=0;
        assert(assess(admission).count==3&&assess(admission).complete);
        selected=S::SelectLiveStock(model,admission);
        SellableQuantity zeroSale;
        zeroSale.Add(bank.slot,model.inventory.flags.at(42),true,true);
        zeroSale.Add(selected.Material(42)->slot,model.inventory.flags.at(42),true,true);
        assert(zeroSale.count==3);
        model.inventory.liveItems[0].observedUs=99;
        assert(assess(admission).count==5);
        LiveItemEvidence empty;empty.slot=bank.slot;empty.slot.id=0;empty.slot.count=0;
        empty.slot.binding=Binding::Unknown;empty.observedUs=100;
        model.inventory.liveItems={empty};
        admission.receipts={{"Bank",100}};admission.completeRows={{"Bank",1}};
        assert(assess(admission).count==2&&assess(admission).complete);
        assert(S::SelectLiveStock(model,admission).Supersedes(bank.slot));
        auto unrelated=bank.slot;unrelated.scope="Equipment";
        assert(!S::SelectLiveStock(model,admission).Supersedes(unrelated));
        model.inventory.liveItems[0].slot.id=42;model.inventory.liveItems[0].slot.count=3;
        assert(assess(admission).count==5&&assess(admission).complete);
        const auto exact=S::SelectLiveStock(model,admission);
        assert(!exact.Supersedes(bank.slot));
        SellableQuantity unchangedSale;
        unchangedSale.Add(bank.slot,model.inventory.flags.at(42),true,!exact.Supersedes(bank.slot));
        assert(unchangedSale.count==3);
        const auto expired=S::EvaluateLooseStock(model,42,"a","Hero",-1,exact,
            [](const std::string& scope,const std::string&,std::optional<int64_t>){return scope!="Bank";});
        assert(expired.count==2&&!expired.complete);
        model.inventory.liveItems[0].slot.count=8;
        assert(assess(admission).count==2&&!assess(admission).complete);
        admission.completeRows.clear(); // partial still supersedes explicitly observed positions
        assert(assess(admission).count==2&&!assess(admission).complete);
        assert(S::SelectLiveStock(model,admission).Supersedes(bank.slot));
        ItemBinding::Facts currentBinding;currentBinding.accountBound=false;currentBinding.characterBound=false;
        ApplyBinding(model.inventory.liveItems[0].slot,currentBinding);
        assert(assess(admission).count==10&&assess(admission).complete);
        currentBinding.accountBound.reset(); // independent not-character-bound is sufficient for same-account use
        ApplyBinding(model.inventory.liveItems[0].slot,currentBinding);
        assert(assess(admission).count==10&&assess(admission).complete);
        assert(!PotentiallySellable(model.inventory.liveItems[0].slot,model.inventory.flags.at(42),true));
        currentBinding.accountBound=false;ApplyBinding(model.inventory.liveItems[0].slot,currentBinding);
        model.inventory.liveItems[0].slot.id=43;
        model.inventory.flags[43]=model.inventory.flags.at(42);
        S::ReindexView(model);
        assert(assess(admission).count==2&&assess(admission).complete);
        auto replacement=S::EvaluateLooseStock(model,43,"a","Hero",-1,S::SelectLiveStock(model,admission),fresh);
        assert(replacement.count==8&&replacement.complete);
        model.inventory.liveItems[0].slot.id=42;
        model.inventory.liveItems[0].slot.liveBinding.reset();model.inventory.liveItems[0].slot.binding=Binding::Unknown;
        // Even without a current receipt, an unmatched newer observation
        // cannot establish a shortage against older API coverage.
        admission.account="other";
        assert(assess(admission).count==5&&!assess(admission).complete);
        model.inventory.liveItems[0].slot.count=0;
        assert(!LiveQuantityKnown(model.inventory.liveItems[0].slot));
        assert(assess(admission).count==5&&!assess(admission).complete);
        admission.account="a";
        admission.completeRows={{"Bank",1}};
        const auto unknownStock=S::SelectLiveStock(model,admission);
        assert(unknownStock.Replaces("Bank","")&&!unknownStock.CompleteQuantities("Bank",""));
        assert(unknownStock.Supersedes(bank.slot)); // Live owns identity, not usable quantity
        assert(assess(admission).count==2&&!assess(admission).complete);
        auto otherOccupant=bank.slot;otherOccupant.id=43;
        assert(unknownStock.Supersedes(otherOccupant));
        model.inventory.liveItems[0].slot.id=0;
        admission.completeRows.clear();
        assert(S::SelectLiveStock(model,admission).Supersedes(bank.slot)); // partial explicit empty
        model.inventory.liveItems[0].slot.id=42;
        admission.completeRows.clear();admission.account="other";
        model.inventory.liveItems[0].slot.count=3;
        assert(assess(admission).count==5&&assess(admission).complete);
        model.inventory.liveItems[0].slot.account="other";
        assert(assess(admission).count==5&&assess(admission).complete);
        model.inventory.privateReadFailed=true;
        assert(assess(admission).count==0&&!assess(admission).complete);
        model.inventory.privateReadFailed=false;
        model.inventory.states={{"a","Bank","","Ready",100,100,true},
            {"a","Materials","","Ready",100,100,false},
            {"a","Shared inventory","","Ready",100,100,false},
            {"a","Roster","","Ready",100,100,false},
            {"a","Bags","Hero","Ready",100,100,false}};
        S::ReindexView(model);
        assert(S::HasStorageConflict(model,bank.slot));
        const auto stockFresh=[&](const std::string& scope,const std::string& name,std::optional<int64_t>){
            return S::StoredScopeReady(model,"a",scope,name);
        };
        const auto disputed=S::EvaluateLooseStock(model,42,"a","Hero",-1,S::SelectLiveStock(model,{}),stockFresh);
        assert(disputed.count==2&&!disputed.complete);
        model.scopes.at({"a","Bank",""}).liveConflict=false;
        assert(S::StoredScopeReady(model,"a","Bank",""));
        model.scopes.at({"a","Bank",""}).liveConflict=true;
        model.scopes.at({"a","Bank",""}).liveConflictScoped=true;
        model.inventory.positionConflicts.emplace("a","Bank","",43);
        assert(S::StoredScopeReady(model,"a","Bank","")&&!S::HasStorageConflict(model,bank.slot));
        auto affected=bank.slot;affected.id=43;
        assert(S::HasStorageConflict(model,affected));
        const auto unaffected=S::EvaluateLooseStock(model,42,"a","Hero",-1,S::SelectLiveStock(model,{}),stockFresh);
        assert(unaffected.count==5&&unaffected.complete);
        model.inventory.positionConflicts.emplace("a","Bank","",42);
        const auto affectedStock=S::EvaluateLooseStock(model,42,"a","Hero",-1,S::SelectLiveStock(model,{}),stockFresh);
        assert(affectedStock.count==2&&!affectedStock.complete);
        // The qualified 104044 stack can split, move and merge without
        // retiring an independently retrieved, untouched position of the same ID.
        {
            S::ReadModel chest;
            chest.accounts=model.accounts;chest.inventory.rosters=model.inventory.rosters;
            constexpr uint32_t chestId=104044;
            chest.inventory.flags[chestId]=ItemFlags{true,false,false,false};
            auto a=bank,b=bank;
            a.slot.id=b.slot.id=chestId;a.slot.position="0";b.slot.position="4";
            a.slot.count=10;b.slot.count=2;a.slot.binding=b.slot.binding=Binding::Unbound;
            chest.inventory.rows={a,b};
            S::ReindexView(chest);
            auto left=live;left.slot=a.slot;left.slot.count=3;left.observedUs=100;
            auto right=left;right.slot.position="2";right.slot.count=7;
            ItemBinding::Facts unbound;unbound.accountBound=false;unbound.characterBound=false;
            ApplyBinding(left.slot,unbound);ApplyBinding(right.slot,unbound);
            chest.inventory.liveItems={left,right};
            chest.inventory.positionConflicts.emplace("a","Bank","",chestId);
            chest.inventory.positionConflictRows[{"a","Bank","",chestId}].insert("0");
            LiveItemAdmission current{"a","Hero",{{"Bank",100}}};
            const auto assessChest=[&](const LiveItemAdmission& receipt){
                return S::EvaluateLooseStock(chest,chestId,"a","Hero",-1,S::SelectLiveStock(chest,receipt),fresh);
            };
            assert(assessChest(current).count==12&&assessChest(current).complete);
            auto detail=PrepareSelectedItem(chest.inventory,chest.index.at(chestId),chestId,{},false,[](const auto&){return true;},current);
            assert(detail.personalTotal==12&&detail.liveRows.size()==2);
            assert(!S::HasStorageConflict(chest,b.slot)&&S::HasStorageConflict(chest,a.slot));
            left.slot.count=10;right.slot.id=0;right.slot.count=0;
            chest.inventory.liveItems={right,left};
            assert(assessChest(current).count==12);
            chest.inventory.rows[0].slot.count=99;
            chest.inventory.liveItems[1].apiUs=200;
            assert(assessChest(current).count==12);
            assert(assessChest({}).count==2&&!assessChest({}).complete);
            assert(assessChest(current).count==12);
        }
        model.inventory.positionConflicts.clear();
        model.scopes.at({"a","Bank",""}).liveConflict=false;
        model.scopes.at({"a","Bank",""}).liveConflictScoped=false;
        model.inventory.materialConflicts.emplace("a",42);
        assert(S::HasStorageConflict(model,material.slot)&&!S::HasStorageConflict(model,bank.slot));
        assert(S::StoredScopeReady(model,"a","Materials",""));
        auto otherId=material.slot;otherId.id=43;
        assert(!S::HasStorageConflict(model,otherId));
        const auto scopedDispute=S::EvaluateLooseStock(model,42,"a","Hero",-1,S::SelectLiveStock(model,{}),stockFresh);
        assert(scopedDispute.count==3&&!scopedDispute.complete);
        model.inventory.materialConflicts.clear();
        // Credential permissions are current authority; do not use a recent
        // cache status to authorize transfer or an instant-sale estimate.
        model.accounts.front().permissions.erase("inventories");
        assert(!S::StoredScopeReady(model,"a","Bank",""));
        assert(!S::StoredScopeReady(model,"a","Materials",""));
        assert(S::StoredScopeReady(model,"a","Roster",""));
        const auto allowed=[](const std::string&){return true;};
        const auto itemFresh=[&](const Row& row){const auto& s=row.slot;return S::StoredScopeReady(model,s.account,s.scope,s.character);};
        const auto transfer=[&]{
            return SearchInventory(model.inventory,{},{},"Bank",{},{},{},{},0,0,true,true,false,
                allowed,itemFresh,[](const GuildRow&){return true;},[](const WalletRow&){return true;});
        };
        assert(transfer().empty());
        SellableQuantity deniedSale;
        deniedSale.Add(bank.slot,model.inventory.flags.at(42),itemFresh(bank),true);
        assert(deniedSale.count==0);
        model.accounts.front().permissions.insert("inventories");
        assert(transfer().size()==1);
        SellableQuantity permittedSale;
        permittedSale.Add(bank.slot,model.inventory.flags.at(42),itemFresh(bank),true);
        assert(permittedSale.count==3);
        model.blockedCredentials.insert("a");
        assert(!S::StoredScopeReady(model,"a","Bank",""));
    }
    {
        // R2 follow-up: dependency reconciliation must agree in the actual
        // search, selected ownership, grid/tooltip and usable-stock paths.
        namespace S=AlterEgo::NativeAccounts::InventorySource;
        S::ReadModel model;
        model.accounts.push_back({"a","A","",{"account","characters","inventories"}});
        model.inventory.rosters["a"].insert("Hero");
        constexpr uint32_t upgrade=64999,oldItem=10001,newItem=10002,chest=104044;
        const auto row=[](const std::string& scope,const std::string& character,
                          const std::string& position,uint32_t id,int64_t count){
            Row r;r.slot.account="a";r.slot.scope=scope;r.slot.character=character;
            r.slot.position=position;r.slot.id=id;r.slot.count=count;r.slot.binding=Binding::Unbound;
            r.name=std::to_string(id);return r;
        };
        const auto parent=row("Bank","","0",oldItem,1);
        const auto neighbor=row("Bank","","1",oldItem,1);
        Row socket;socket.slot=InstalledSlot(parent.slot,upgrade,1,"0-0/0");socket.name="Socket";
        Row otherSocket;otherSocket.slot=InstalledSlot(neighbor.slot,upgrade,1,"0-0/1");otherSocket.name="Socket";
        Row equipmentSocket=socket;equipmentSocket.slot.scope="Equipment";equipmentSocket.slot.character="Hero";
        equipmentSocket.slot.position="@installed/equipment/"+std::to_string(upgrade);
        const auto observed=[](Slot slot,int64_t stamp){
            LiveItemEvidence e;e.slot=std::move(slot);e.observedUs=stamp;e.apiUs=200;
            return e;
        };
        const auto allowed=[](const std::string&){return true;};
        const auto fresh=[](const std::string&,const std::string&,std::optional<int64_t>){return true;};
        const auto assess=[&](uint32_t id,const LiveItemAdmission& receipt){
            return S::EvaluateLooseStock(model,id,"a","Hero",-1,S::SelectLiveStock(model,receipt),fresh);
        };
        const auto searchCount=[&](uint32_t id,const LiveItemAdmission& receipt){
            auto groups=SearchInventory(model.inventory,{},{}, "",{},{},{},{},0,0,false,true,false,
                allowed,[](const Row&){return true;},[](const GuildRow&){return true;},
                [](const WalletRow&){return true;},{},{},receipt);
            const auto it=std::find_if(groups.begin(),groups.end(),[&](const auto& g){return !g.currency&&g.id==id;});
            return it==groups.end()?int64_t{0}:it->count;
        };
        const auto selected=[&](uint32_t id,const LiveItemAdmission& receipt){
            return PrepareSelectedItem(model.inventory,model.index.at(id),id,{},false,allowed,receipt);
        };
        const auto physicalCount=[&](uint32_t id,const GroupPath& path,const LiveItemAdmission& receipt){
            int64_t count=0;
            for(const auto& part:PhysicalSections(model.inventory,path,false,false,receipt))
                for(size_t i=0;i<part.cells.size();++i)if(part.ItemAt(i)==id)
                    count+=PhysicalItemQuantity(part.cells[i],part.LiveAt(i)).value_or(0);
            return count;
        };
        const auto publish=[&](std::vector<LiveItemEvidence> values){
            std::sort(values.begin(),values.end(),[](const auto& a,const auto& b){return a.slot.id<b.slot.id;});
            model.inventory.liveItems=std::move(values);
        };
        model.inventory.rows={parent,neighbor,socket,otherSocket,equipmentSocket};
        model.inventory.flags[upgrade]=ItemFlags{true,false,false,false};
        S::ReindexView(model);
        LiveItemAdmission bankReceipt{"a","Hero",{{"Bank",100}}};
        const auto checkSockets=[&](int64_t expectedBank,const LiveItemAdmission& receipt){
            const auto detail=selected(upgrade,receipt);
            assert(detail.personalTotal==expectedBank+1&&detail.observedTotal==expectedBank+1);
            assert(searchCount(upgrade,receipt)==expectedBank+1);
            assert(physicalCount(upgrade,{"a","","Bank"},receipt)==expectedBank);
            assert(physicalCount(upgrade,{"a","Hero","Equipment"},receipt)==1);
            assert(assess(upgrade,receipt).count==0); // never loose stock
        };
        auto changed=parent.slot;changed.id=0;changed.count=0;changed.binding=Binding::Unknown;
        publish({observed(changed,100)});checkSockets(1,bankReceipt);
        changed.id=newItem;changed.count=1;
        publish({observed(changed,100)});checkSockets(1,bankReceipt);
        // Both parents are selected by Live. Unobserved sockets do not
        // inherit old API ownership, even for an identical parent ID.
        publish({observed(changed,100),observed(neighbor.slot,100)});
        bankReceipt.completeRows={{"Bank",2}};checkSockets(0,bankReceipt);
        changed.id=oldItem;changed.count=2;
        publish({observed(changed,100),observed(neighbor.slot,100)});checkSockets(0,bankReceipt);
        changed.count=0; // occupied with ambiguous quantity
        publish({observed(changed,100),observed(neighbor.slot,100)});checkSockets(0,bankReceipt);
        // Complete absent coordinate contradicts the old parent's socket.
        publish({observed(neighbor.slot,100)});bankReceipt.completeRows={{"Bank",1}};checkSockets(0,bankReceipt);
        // Partial omitted parent cannot establish absence.
        bankReceipt.completeRows.clear();checkSockets(1,bankReceipt);
        // Expired receipt and restoration retain the original API evidence.
        changed.id=newItem;changed.count=1;publish({observed(changed,100)});
        checkSockets(2,{});checkSockets(1,bankReceipt);
        auto later=bankReceipt;later.receipts["Bank"]=101;checkSockets(2,later);
        changed.id=oldItem;publish({observed(changed,101)});checkSockets(1,later);

        // Confirmed bag geometry applies only to dependent coordinates.
        // Three same-ID stacks: one excluded, one valid in that bag and
        // one in a separate bag. The socket follows its parent coordinate.
        const auto excluded=row("Bags","Hero","0/3",chest,10);
        const auto valid=row("Bags","Hero","0/1",chest,2);
        const auto unrelated=row("Bags","Hero","1/0",chest,4);
        Row bagSocket;bagSocket.slot=InstalledSlot(excluded.slot,upgrade,10,"0-0/0/3");
        model.inventory.rows={excluded,valid,unrelated,bagSocket};
        model.inventory.bags={{"a","Hero",{0,9001,4},1},{"a","Hero",{1,9002,4},1}};
        model.inventory.flags[chest]=ItemFlags{true,false,false,false};
        S::ReindexView(model);
        LiveItemAdmission bagsReceipt{"a","Hero",{{"Bags",200}}};
        const auto checkBags=[&](int64_t expected,int64_t socketCount,const LiveItemAdmission& receipt){
            assert(selected(chest,receipt).personalTotal==expected);
            assert(searchCount(chest,receipt)==expected);
            assert(physicalCount(chest,{"a","Hero","Bags"},receipt)==expected);
            assert(selected(upgrade,receipt).observedTotal==socketCount);
            assert(physicalCount(upgrade,{"a","Hero","Bags"},receipt)==socketCount);
            assert(assess(chest,receipt).count==expected);
        };
        Slot container;container.account="a";container.character="Hero";container.scope="Bags";
        container.position="@bag/0";container.id=0;container.count=0;
        publish({observed(container,200)});checkBags(4,0,bagsReceipt);
        container.id=9001;container.count=1;container.bagCapacity=2;
        publish({observed(container,200)});checkBags(6,0,bagsReceipt);
        // A known current exclusion resolves only its own historical
        // coordinate conflict; the neighboring stack remains usable.
        model.inventory.positionConflicts.emplace("a","Bags","Hero",chest);
        model.inventory.positionConflictRows[{"a","Bags","Hero",chest}].insert("0/3");
        assert(assess(chest,bagsReceipt).count==6&&assess(chest,bagsReceipt).complete);
        assert(assess(chest,{}).count==6&&!assess(chest,{}).complete);
        model.inventory.positionConflicts.clear();model.inventory.positionConflictRows.clear();
        container.bagCapacity.reset();
        publish({observed(container,200)});checkBags(16,10,bagsReceipt);
        // An independently observed occupied row remains a fact, even
        // where a container geometry observation is inconsistent.
        container.bagCapacity=2;
        publish({observed(container,200),observed(excluded.slot,200)});
        checkBags(16,0,bagsReceipt);
        // The omitted bag in a partial observation does not imply empty.
        container.position="@bag/1";container.id=9002;container.bagCapacity=4;
        publish({observed(container,200)});checkBags(16,10,bagsReceipt);
        container.position="@bag/0";container.id=0;container.count=0;container.bagCapacity.reset();
        publish({observed(container,200)});checkBags(4,0,bagsReceipt);
        checkBags(16,10,{}); // disabled/expired: separate retained API fallback
        auto restored=bagsReceipt;restored.receipts["Bags"]=201;
        container.id=9001;container.count=1;container.bagCapacity=4;
        publish({observed(container,201)});checkBags(16,10,restored);
    }
    {
        // A qualified last-session Live observation remains independently
        // usable for display after logout. API propagation does not stale it.
        Projection p;
        Row api;api.slot.account="a";api.slot.character="Hero";api.slot.scope="Bags";
        api.slot.position="0/0";api.slot.id=42;api.slot.count=3;
        p.rows.push_back(api);
        LiveItemEvidence row;row.slot=api.slot;row.slot.id=43;row.slot.count=2;
        row.observedUs=105000000;row.apiUs=90000000;
        p.liveItems.push_back(row);
        auto empty=row;empty.slot.position="0/1";empty.slot.id=0;empty.slot.count=0;
        p.liveItems.push_back(empty);
        LiveItemAdmission retained;
        retained.retainedBags[{"a","Hero"}]={100,105000000,2};
        assert(retained.RetainedBagStamp(p.liveItems,"a","Hero")==105);
        auto zeroExtent=retained;zeroExtent.retainedBags[{"a","Hero"}].extentRows=0;
        assert(zeroExtent.RetainedBagStamp({},"a","Hero")==105);
        auto selected=LiveStockSelection::From(p.liveItems,retained,p.rows);
        assert(selected.Supersedes(api.slot)&&selected.Replaces("a","Bags","Hero"));
        auto other=api.slot;other.account="b";
        assert(!selected.Supersedes(other));
        assert(!LiveStockSelection::From(p.liveItems,{},p.rows).Supersedes(api.slot));
        auto partial=retained;partial.retainedBags[{"a","Hero"}].extentRows=0;
        assert(!partial.RetainedBagStamp(p.liveItems,"a","Hero"));
        assert(LiveStockSelection::From(p.liveItems,partial,p.rows).Supersedes(api.slot));
        p.liveItems.front().slot.count=0; // unknown occupied quantity
        assert(!retained.RetainedBagStamp(p.liveItems,"a","Hero"));
        p.liveItems.front().apiUs=106000000; // early API response is not covered
        assert(retained.Matches(p.liveItems.front()));
        // D15.2 supersedes the old post-grace timestamp veto. A covered
        // API retrieval cannot replace a qualified occupant (see lifecycle above).
        assert(LiveStockSelection::From(p.liveItems,retained,p.rows).Supersedes(api.slot));
        auto later=retained;later.retainedBags[{"a","Hero"}].login=110;
        assert(!later.Matches(p.liveItems.back())&&!later.RetainedBagStamp(p.liveItems,"a","Hero"));
    }
    {
        Projection p;
        Row api;api.slot.account="a";api.slot.scope="Bank";api.slot.id=42;api.slot.count=3;api.slot.position="0";api.name="Example";
        p.rows.push_back(api);
        LiveItemEvidence live;live.slot=api.slot;live.slot.count=6;live.observedUs=100;live.name="Example";
        p.liveItems.push_back(live);
        live.slot.id=43;live.slot.position="2";live.name="Live only";p.liveItems.push_back(live);
        live.slot.id=44;live.observedUs=99;live.name="Retained";p.liveItems.push_back(live);
        live.slot.id=45;live.observedUs=100;live.slot.count=0;live.name="Unknown quantity";live.slot.position="1";p.liveItems.push_back(live);
        live.slot.id=46;live.slot.count=1;live.slot.account="other";p.liveItems.push_back(live);
        LiveItemAdmission admission{"a","Hero",{{"Bank",100}}};
        const auto run=[&](const LiveItemAdmission& current,bool physical=false,bool transfer=false,int min=0,
                           const std::vector<std::string>& words=std::vector<std::string>{}){
            return SearchInventory(p,{},{},"",{},{},{},words,0,min,transfer,true,physical,
                [](const std::string&){return true;},[](const Row&){return true;},
                [](const GuildRow&){return true;},[](const WalletRow&){return true;},{},{},current);
        };
        auto groups=run(admission);
        assert(groups.size()==3&&groups[0].id==42&&groups[0].count==6&&groups[0].locations.empty()&&groups[0].liveLocations.size()==1);
        assert(groups[1].id==43&&groups[1].count==6&&groups[1].locations.empty()&&groups[1].liveLocations.size()==1);
        assert(groups[2].id==45&&groups[2].count==0&&groups[2].liveLocations.size()==1);
        assert(!LiveQuantityKnown(groups[2].liveLocations.front()->slot));
        const auto inBank=[](const Slot& s){return s.account=="a"&&s.scope=="Bank";};
        const auto inShared=[](const Slot& s){return s.account=="a"&&s.scope=="Shared inventory";};
        assert(HasLiveItemLocation(groups[0],inBank)&&!HasLiveItemLocation(groups[0],inShared));
        assert(HasLiveItemLocation(groups[2],inBank));
        assert(InventoryItemQuantityLabel(groups[2].count,0,false,true)=="?");
        assert(InventoryItemQuantityLabel(groups[1].count,0,false,false)=="6");
        assert(InventoryItemQuantityLabel(groups[0].count,0,false,false)=="6");
        assert(InventoryItemQuantityLabel(0,7,false,true)=="? + 7 shared");
        assert(InventoryItemQuantityLabel(3,7,false,true)=="3 + ? + 7 shared");
        assert(InventoryItemQuantityLabel(0,0,false,false)=="0");
        assert(InventoryItemQuantityLabel(7,0,true,false)=="7 shared");
        // Exact agreement uses one API row with independently retrieved metadata.
        p.liveItems[0].slot.count=3;
        auto agreed=run(admission);
        assert(agreed[0].count==3&&agreed[0].locations.size()==1&&agreed[0].liveLocations.empty());
        assert(agreed[0].corroboratingLocations.size()==1);
        assert(PreparePhysicalMatches(p,agreed,{"a","","Bank"},false).liveItems.count(&p.liveItems[0]));
        p.rows[0].slot.binding=Binding::Character;p.rows[0].slot.boundTo="Hero";
        ItemBinding::Facts binding;binding.accountBound=false;binding.characterBound=true;binding.owner="Other";
        ApplyBinding(p.liveItems[0].slot,binding);
        auto boundDetail=PrepareSelectedItem(p,{0},42,{},false,[](const auto&){return true;},admission);
        assert(boundDetail.personalTotal==3&&boundDetail.RowAt(p,0).slot.boundTo=="Other");
        binding.owner.reset();ApplyBinding(p.liveItems[0].slot,binding);
        boundDetail=PrepareSelectedItem(p,{0},42,{},false,[](const auto&){return true;},admission);
        assert(boundDetail.RowAt(p,0).slot.binding==Binding::Character&&boundDetail.RowAt(p,0).slot.boundTo.empty());
        binding.characterBound=false;ApplyBinding(p.liveItems[0].slot,binding);
        auto unbound=SearchInventory(p,{},{}, "",{"Unbound"},{},{},{},0,0,false,true,false,
            [](const std::string&){return true;},[](const Row&){return true;},
            [](const GuildRow&){return true;},[](const WalletRow&){return true;},{},{},admission);
        assert(unbound.size()==1&&unbound[0].id==42&&unbound[0].count==3);
        p.rows[0].slot.binding=Binding::Unknown;p.rows[0].slot.boundTo.clear();
        p.liveItems[0].slot.liveBinding.reset();p.liveItems[0].slot.binding=Binding::Unknown;
        p.liveItems[0].slot.count=0;
        auto unknown=run(admission);
        assert(unknown[0].id==42&&unknown[0].count==0&&unknown[0].locations.empty()&&unknown[0].liveLocations.size()==1);
        p.liveItems[0].slot.count=6;
        auto detail=PrepareSelectedItem(p,{0},42,{},false,[](const auto&){return true;},admission);
        assert(detail.personalTotal==6&&detail.locations.size()==1&&detail.liveRows.size()==1);
        assert(detail.RowAt(p,detail.locations[0].rows[0]).slot.count==6);
        // Known empty replaces a retained occupant; a replacement ID is
        // displayed once, never added to the outgoing occupant.
        p.liveItems[0].slot.id=0;p.liveItems[0].slot.count=0;
        auto removed=run(admission);
        assert(std::none_of(removed.begin(),removed.end(),[](const auto& g){return g.id==42;}));
        p.liveItems[0].slot.id=43;p.liveItems[0].slot.count=1;p.liveItems[0].name="Live only";
        auto replaced=run(admission);
        assert(replaced[0].id==43&&replaced[0].count==7);
        assert(run({})[0].count==3); // receipt expired or companion disabled
        p.liveItems[0].slot.id=42;p.liveItems[0].slot.count=6;p.liveItems[0].name="Example";
        // An uncovered coordinate retains the API quantity during partial
        // acquisition. A complete independently verified extent may remove it.
        Projection mixed=p;
        auto extra=api;extra.slot.position="5";extra.slot.count=4;mixed.rows.push_back(extra);
        auto merged=SearchInventory(mixed,{},{}, "",{},{},{},{},0,0,false,true,false,
            [](const std::string&){return true;},[](const Row&){return true;},
            [](const GuildRow&){return true;},[](const WalletRow&){return true;},{},{},admission);
        assert(merged[0].id==42&&merged[0].count==10);
        auto partialDetail=PrepareSelectedItem(mixed,{0,1},42,{},false,[](const auto&){return true;},admission);
        assert(partialDetail.personalTotal==10);
        // A semantic balance supersedes every matching API material row,
        // even when physical placement cannot be established.
        Projection material;
        auto mat=api;mat.slot.scope="Materials";mat.slot.position="0";material.rows.push_back(mat);
        mat.slot.position="1";material.rows.push_back(mat);
        auto liveMaterial=p.liveItems[0];liveMaterial.slot.scope="Materials";liveMaterial.materialComparable=false;
        material.liveItems={liveMaterial};
        auto matAdmission=admission;matAdmission.receipts["Materials"]=100;
        auto materialDisplay=PrepareSelectedItem(material,{0,1},42,{},false,[](const auto&){return true;},matAdmission);
        assert(materialDisplay.personalTotal==6&&materialDisplay.liveRows.size()==1&&materialDisplay.locations.size()==1);
        material.liveItems[0].slot.count=9;
        materialDisplay=PrepareSelectedItem(material,{0,1},42,{},false,[](const auto&){return true;},matAdmission);
        assert(materialDisplay.personalTotal==9&&materialDisplay.liveRows.size()==1);
        material.liveItems[0].slot.count=0;
        materialDisplay=PrepareSelectedItem(material,{0,1},42,{},false,[](const auto&){return true;},matAdmission);
        assert(materialDisplay.personalTotal==0&&materialDisplay.liveRows.empty());
        // A current material zero is evidence alongside retained API
        // stock, or on its own in Physical, not an occupied stack.
        LiveItemEvidence zero;zero.slot=api.slot;zero.slot.scope="Materials";zero.slot.count=0;
        zero.observedUs=100;zero.name="Example";p.liveItems.push_back(zero);
        auto materialAdmission=admission;materialAdmission.receipts["Materials"]=100;
        auto zeroGroups=run(materialAdmission);
        assert(zeroGroups[0].id==42&&zeroGroups[0].count==6&&zeroGroups[0].liveLocations.size()==1);
        zero.slot.id=47;zero.name="Empty material";p.liveItems.push_back(zero);
        auto physicalGroups=run(materialAdmission,true);
        assert(std::any_of(physicalGroups.begin(),physicalGroups.end(),[](const auto& g){
            return g.id==47&&g.count==0&&g.liveLocations.size()==1&&g.liveLocations[0]->slot.count==0;
        }));
        auto listGroups=run(materialAdmission);
        assert(std::none_of(listGroups.begin(),listGroups.end(),[](const auto& g){return g.id==47;}));
        p.liveItems.pop_back();p.liveItems.pop_back();
        groups=run(admission,false,false,0,{"live"});
        assert(groups.size()==1&&groups.front().id==43);
        assert(run({}).size()==1);
        assert(run(admission,true).size()==3);
        // Material tile and hover must consume the identical quantity.
        // One is not empty and zero is not missing evidence.
        Row materialTile;materialTile.slot.scope="Materials";materialTile.slot.id=42;
        materialTile.slot.count=0;
        assert(PhysicalItemQuantity(&materialTile,nullptr)==0);
        assert(PhysicalQuantityBadge("Materials",0)=="0");
        assert(PhysicalQuantityTooltip(0)=="Quantity: 0");
        materialTile.slot.count=1;
        assert(PhysicalItemQuantity(&materialTile,nullptr)==1);
        assert(PhysicalQuantityBadge("Materials",1)=="1");
        assert(PhysicalQuantityTooltip(1)=="Quantity: 1");
        assert(PhysicalQuantityBadge("Bank",1).empty());
        LiveItemEvidence liveTile;liveTile.slot=materialTile.slot;liveTile.slot.count=0;
        assert(PhysicalItemQuantity(&materialTile,&liveTile)==0);
        assert(PhysicalQuantityBadge("Materials",PhysicalItemQuantity(&materialTile,&liveTile))=="0");
        liveTile.slot.count=1500;
        assert(PhysicalItemQuantity(&materialTile,&liveTile)==1500);
        assert(PhysicalQuantityBadge("Materials",PhysicalItemQuantity(&materialTile,&liveTile))=="1500");
        liveTile.slot.scope="Bank";liveTile.slot.count=0;
        materialTile.slot.scope="Bank";
        assert(!PhysicalItemQuantity(&materialTile,&liveTile));
        liveTile.slot.id=43;
        assert(!PhysicalItemQuantity(&materialTile,&liveTile));
        assert(PhysicalQuantityBadge("Bank",std::nullopt)=="?");
        assert(PhysicalQuantityTooltip(std::nullopt)=="Quantity: not reported");
        assert(!PhysicalItemQuantity(nullptr,nullptr));
        // Physical positions share a single layout but keep both sources.
        p.rows.front().slot.position="0";p.liveItems[0].slot.position="0";
        p.liveItems[1].slot.position="2";
        auto physical=PhysicalSections(p,{"a","","Bank"},false,false,admission);
        assert(physical.size()==1&&physical[0].cells.size()==3);
        assert(physical[0].cells[0]==&p.rows.front()&&physical[0].LiveAt(0)==&p.liveItems[0]);
        assert(!physical[0].cells[1]&&physical[0].ItemAt(1)==45&&physical[0].LiveAt(1));
        assert(physical[0].ItemAt(2)==43&&physical[0].LiveAt(2)==&p.liveItems[1]);
        p.liveItems[0].slot.id=0;p.liveItems[0].slot.count=0;
        physical=PhysicalSections(p,{"a","","Bank"},false,false,admission);
        assert(physical[0].cells[0]==&p.rows.front()&&physical[0].LiveAt(0)&&physical[0].ItemAt(0)==0);
        assert(physical[0].ItemAt(1)==45&&physical[0].LiveAt(1));
        p.liveItems[0].slot.id=42;p.liveItems[0].slot.count=6;
        physical=PhysicalSections(p,{"a","","Bank"});
        assert(physical.size()==1&&physical[0].cells.size()==1&&!physical[0].LiveAt(0));
        // Complete coverage is distinct from a partial receipt. Retained
        // API geometry outside a complete current extent is not displayed.
        Projection complete;
        Row old=api;old.slot.position="5";complete.rows.push_back(old);
        LiveItemEvidence slot;slot.slot=api.slot;slot.slot.position="0";slot.observedUs=100;
        complete.liveItems.push_back(slot);
        slot.slot.position="1";slot.slot.id=0;slot.slot.count=0;
        complete.liveItems.push_back(slot);
        auto whole=admission;whole.completeRows["Bank"]=2;
        assert(whole.CompleteScope(complete.liveItems,"a","Bank",""));
        auto wholeGrid=PhysicalSections(complete,{"a","","Bank"},false,false,whole);
        assert(wholeGrid.size()==1&&wholeGrid[0].cells.size()==2&&wholeGrid[0].LiveAt(1));
        assert(wholeGrid[0].ItemAt(1)==0);
        assert(whole.CompleteQuantities(complete.liveItems,"a","Bank",""));
        {
            namespace S=AlterEgo::NativeAccounts::InventorySource;
            S::ReadModel view;view.inventory=complete;
            // All positions and quantities known: only independent
            // instance details and binding remain API demand.
            auto& item=view.inventory.liveItems[0].slot;
            item.liveBinding.reset();
            assert(S::StorageApiRemainder(view,whole,"a","Bank","")==
                (S::StorageBinding|S::StorageInstanceDetails));
            ItemBinding::Facts facts;facts.accountBound=false;facts.characterBound=false;
            ApplyBinding(item,facts);
            assert(S::StorageApiRemainder(view,whole,"a","Bank","")==S::StorageInstanceDetails);
            item.count=0;
            assert(S::StorageApiRemainder(view,whole,"a","Bank","")==
                (S::StorageQuantities|S::StorageInstanceDetails));
            item.id=0; // independently observed empty, no optional fields needed
            assert(S::StorageApiRemainder(view,whole,"a","Bank","")==0);
            // Exercise the actual immutable storage coverage decision at the
            // post-reservation transport gate, with real tracker cancellation.
            {
                namespace A=AlterEgo::CharacterActivity;
                constexpr int64_t now=200000;
                const A::Key account{"a",{}};
                for(const std::string scope:{"Bank","Shared inventory"})for(bool manual:{false,true})
                    for(bool covered:{false,true})for(bool priorFailure:{false,true}){
                    auto published=view;
                    auto receipt=whole;
                    receipt.receipts.clear();receipt.completeRows.clear();
                    for(auto& row:published.inventory.liveItems)row.slot.scope=scope;
                    A::Tracker activity;activity.Observe("a","Hero",34,true,now);
                    const auto prior=activity.Begin(account,scope,now-3000);
                    activity.Success(account,scope,prior,now-2999);
                    if(priorFailure){
                        const auto failed=activity.Begin(account,scope,now-2000);
                        activity.Failure(account,scope,failed,"Prior failure");
                    }
                    const auto baseline=activity.Inspect(account,scope,now-2999,now,false);
                    assert(baseline.eligibility.due);
                    assert(!S::StorageApiCoverageStamp(published,receipt,"a",scope,""));
                    auto reserved=activity.Begin(account,scope,now+1);
                    assert(!activity.Due(account,scope,now-2999,0,now+2,false));
                    // Publication becomes complete only after reservation.
                    receipt.receipts[scope]=100;receipt.completeRows[scope]=covered?2:3;
                    assert(S::StorageApiCoverageStamp(published,receipt,"a",scope,"").has_value()==covered);
                    unsigned calls=0,reads=0;
                    if(!A::CancelCoveredUnsent(manual,reserved,
                        [&]{++reads;return S::StorageApiCoverageStamp(published,receipt,"a",scope,"").has_value();},
                        [&](const auto& t){activity.Cancel(account,scope,t);}))++calls;
                    assert(calls==static_cast<unsigned>(manual||!covered));
                    assert(reads==static_cast<unsigned>(!manual));
                    if(!calls){
                        const auto restored=activity.Inspect(account,scope,now-2999,now+2,false);
                        assert(!reserved.serial&&restored.attempt==baseline.attempt&&restored.error==baseline.error&&
                            restored.success==baseline.success&&restored.fresh==baseline.fresh&&
                            restored.eligibility.reason==baseline.eligibility.reason&&
                            restored.eligibility.due==baseline.eligibility.due);
                        assert(activity.Due(account,scope,now-2999,0,now+2,false));
                    }else assert(reserved.serial);
                }
            }
            assert(S::StorageApiRemainder(view,{},"a","Bank","")==
                (S::StoragePositions|S::StorageQuantities|S::StorageBinding|S::StorageInstanceDetails));
            assert(S::StorageApiRemainder(view,whole,"other","Bank","")!=0);
            view.inventory.liveItems.pop_back();
            assert(S::StorageApiRemainder(view,whole,"a","Bank","")!=0);
        }
        complete.liveItems[0].slot.count=0;
        assert(whole.CompleteScope(complete.liveItems,"a","Bank",""));
        assert(!whole.CompleteQuantities(complete.liveItems,"a","Bank",""));
        wholeGrid=PhysicalSections(complete,{"a","","Bank"},false,false,whole);
        assert(wholeGrid[0].ItemAt(0)==42&&!PhysicalItemQuantity(nullptr,wholeGrid[0].LiveAt(0)));
        complete.rows.push_back(api);
        wholeGrid=PhysicalSections(complete,{"a","","Bank"},false,false,whole);
        assert(wholeGrid[0].cells.size()==2&&wholeGrid[0].ItemAt(0)==42);
        assert(!PhysicalItemQuantity(wholeGrid[0].cells[0],wholeGrid[0].LiveAt(0)));
        complete.rows.pop_back();
        complete.liveItems.pop_back();
        assert(!whole.CompleteScope(complete.liveItems,"a","Bank",""));
        wholeGrid=PhysicalSections(complete,{"a","","Bank"},false,false,whole);
        assert(wholeGrid[0].cells.size()==6&&wholeGrid[0].ItemAt(5)==42);
        assert(!whole.CompleteScope(complete.liveItems,"other","Bank",""));
        assert(run(admission,false,true).empty());
        assert(run(admission,false,false,1).size()==2);
        assert(p.rows.size()==1&&p.rows.front().slot.count==3);
    }
    {
        // Source decision and pacing are exercised independently of a game
        // process and use the exact production consumer helpers.
        GWL_Context c{};c.size=sizeof(c);c.map_id=1;c.profession=1;
        c.session_generation=c.account_generation=c.character_generation=c.credential_generation=1;
        std::memcpy(c.character,"Hero",4);
        using Clock=std::chrono::steady_clock;
        const auto now=Clock::time_point{}+std::chrono::seconds(10);
        // Independent production lane admission: long API work cannot
        // occupy local flights, and repeated frames/manual requests coalesce.
        LiveDemand::Flight apiFlight,walletFlight,storageFlight,petsFlight;
        assert(apiFlight.Claim());
        assert(walletFlight.Run([&]{
            assert(!walletFlight.Claim());
            assert(storageFlight.Run([&]{return petsFlight.Run([]{return true;});}));
            return true;
        }));
        assert(!apiFlight.Claim());
        assert(walletFlight.Claim());walletFlight.Release();
        apiFlight.Release();
        assert(walletFlight.Claim(c,GWL_CAP_WALLET));
        assert(walletFlight.Pending(c,GWL_CAP_WALLET)&&!walletFlight.Pending(c,GWL_CAP_BUILD));
        auto zoned=c;++zoned.map_id;assert(!walletFlight.Pending(zoned,GWL_CAP_WALLET));
        auto switched=c;++switched.credential_generation;assert(!walletFlight.Pending(switched,GWL_CAP_WALLET));
        walletFlight.Release();assert(!walletFlight.Pending(c,GWL_CAP_WALLET));
        LiveWallet::Cadence gate;
        assert(gate.Claim(c,false,now));
        assert(!gate.Claim(c,false,now+std::chrono::seconds(9)));
        gate.Accepted(c,42,now);
        assert(gate.Current(c,42,now+std::chrono::seconds(9)));
        assert(gate.CurrentStamp(c,now+std::chrono::seconds(9))==42);
        assert(!gate.CurrentCompleteRows(c,now));
        assert(gate.CurrentStamp(c,now+std::chrono::seconds(10))==42);
        assert(gate.Current(c,42,now+std::chrono::seconds(10)));
        assert(!gate.CurrentStamp(c,now+std::chrono::seconds(15)));
        assert(!gate.Current(c,42,now+std::chrono::seconds(15)));
        assert(!gate.Current(c,41,now));
        assert(gate.Claim(c,true,now+std::chrono::seconds(1)));
        ++c.character_generation;
        assert(gate.Claim(c,false,now+std::chrono::seconds(2)));
        assert(!gate.Current(c,42,now+std::chrono::seconds(2)));
        // A demand gap is measured by render identity, not elapsed wall
        // time. The new edge survives coalescing until actual admission.
        LiveWallet::Cadence visible;
        visible.ObserveDemand(c,100);
        assert(visible.Claim(c,false,now));
        visible.ObserveDemand(c,100);
        visible.ObserveDemand(c,101);
        assert(!visible.Due(c,false,now+std::chrono::seconds(1)));
        visible.ObserveDemand(c,103);
        assert(visible.Due(c,false,now+std::chrono::seconds(2)));
        visible.ObserveDemand(c,104);
        assert(visible.Due(c,false,now+std::chrono::seconds(3)));
        assert(visible.Claim(c,false,now+std::chrono::seconds(3)));
        visible.ObserveDemand(c,105);
        assert(!visible.Due(c,false,now+std::chrono::seconds(4)));
        // Repeated/slow continuous frames cannot invent a new edge.
        visible.ObserveDemand(c,105);
        assert(!visible.Due(c,false,now+std::chrono::seconds(5)));
        const std::vector<GWL_WalletRow> wire{{1,0,{GWL_VALUE_KNOWN,0,0}},
            {2,0,{GWL_VALUE_UNKNOWN,0,0}},{3,0,{GWL_VALUE_KNOWN,0,17}},
            {4,0,{GWL_VALUE_KNOWN,0,UINT64_MAX}}};
        const auto qualified=LiveWallet::Qualified(wire);
        assert(qualified.size()==2&&qualified.front().id==1&&qualified.front().value==0&&qualified.back().id==3&&qualified.back().value==17);
        auto duplicate=wire;duplicate.push_back(wire.front());
        assert(LiveWallet::Qualified(duplicate).empty());
        assert(!LiveWallet::Complete(wire,qualified,GWL_OK));
        const std::vector<GWL_WalletRow> completeWire{{1,0,{GWL_VALUE_KNOWN,0,0}},{900,0,{GWL_VALUE_KNOWN,0,22}}};
        assert(LiveWallet::Complete(completeWire,LiveWallet::Qualified(completeWire),GWL_OK));
        assert(!LiveWallet::Complete(completeWire,LiveWallet::Qualified(completeWire),GWL_PARTIAL));
        auto gemWire=completeWire;gemWire.push_back({4,0,{GWL_VALUE_KNOWN,0,19}});
        assert(LiveWallet::Complete(gemWire,LiveWallet::Qualified(gemWire),GWL_OK));
        gemWire.back().balance.value=0;
        assert(LiveWallet::Complete(gemWire,LiveWallet::Qualified(gemWire),GWL_OK));
        WalletRow balance;balance.value=0;balance.source=WalletEvidence::Live;balance.observedUs=100;
        assert(LiveWallet::SelectBalance(&balance,false,true)==0);
        assert(!LiveWallet::DisplayRow(balance,true,false));
        assert(!LiveWallet::SelectBalance(&balance,true,false));
        balance.apiFallback=WalletApiFallback{50,99,WalletEvidence::Api};
        assert(LiveWallet::SelectBalance(&balance,true,false)==50);
        assert(LiveWallet::SelectBalance(&balance,true,true)==0);
        assert(!LiveWallet::SelectBalance(&balance,false,false));
        auto retainedZero=LiveWallet::DisplayRow(balance,false);
        assert(retainedZero&&retainedZero->value==0&&retainedZero->observedUs==100&&retainedZero->source==WalletEvidence::Live);
        auto restored=LiveWallet::DisplayRow(balance,false,false);
        assert(restored&&restored->value==50&&restored->source==WalletEvidence::Api&&restored->observedUs==99);
        assert(LiveWallet::DisplayRow(balance,true)->value==0);
        assert(LiveWallet::DisplayRow(balance,true,false)->value==50);
        {
            auto row=balance;
            row.apiFallback->observedUs=row.observedUs+RefreshEngine::PrecedenceUs-1;
            assert(LiveWallet::DisplayRow(row,false)->value==0);
            ++row.apiFallback->observedUs;
            assert(LiveWallet::DisplayRow(row,false)->value==50&&LiveWallet::SelectBalance(&row,true,true)==50);
            ++row.observedUs;
            assert(LiveWallet::DisplayRow(row,false)->value==0);
            namespace I=NativeAccounts::InventorySource;
            I::ReadModel view;row.id=1;row.account="A";row.observedUs=100000000;
            view.inventory.wallet.push_back(row);
            RefreshEngine::BalanceDemand wanted;wanted.currencies.insert(1);
            assert(I::BalanceCoverage(view,"A","Wallet",wanted,699)==100);
            assert(!I::BalanceCoverage(view,"A","Wallet",wanted,700));
            wanted.currencies.insert(2);
            assert(!I::BalanceCoverage(view,"A","Wallet",wanted,101));
            LiveItemEvidence material;material.slot.scope="Materials";material.slot.account="A";
            material.slot.id=42;material.observedUs=100000000;
            view.inventory.liveItems.push_back(material);wanted.materials.insert(42);
            assert(I::BalanceCoverage(view,"A","Materials",wanted,101)==100);
            assert(!I::BalanceCoverage(view,"B","Materials",wanted,101));
            const auto browse=RefreshEngine::StorageUse::BrowseOwnership;
            // Full endpoint coverage is deliberately different from the
            // ordinary browsing demand for the actual recorded keys.
            assert(!I::BalanceCoverage(view,"A","Wallet",{},101));
            assert(I::BalanceCoverage(view,"A","Wallet",{},101,browse)==100);
            assert(I::BalanceCoverage(view,"A","Materials",{},101,browse)==100);
            assert(!I::BalanceCoverage(view,"A","Wallet",{},700,browse));
            assert(!I::BalanceCoverage(view,"B","Wallet",{},101,browse));
            assert(!I::BalanceCoverage(view,"A","Wallet",wanted,101,browse));
            WalletRow unobserved;unobserved.account="A";unobserved.id=2;unobserved.value=0;
            unobserved.source=WalletEvidence::Api;unobserved.observedUs=90000000;
            view.inventory.wallet.push_back(unobserved);
            assert(!I::BalanceCoverage(view,"A","Wallet",{},101,browse));
            view.inventory.wallet.back().source=WalletEvidence::Live;
            view.inventory.wallet.back().observedUs=101000000;
            assert(I::BalanceCoverage(view,"A","Wallet",{},101,browse)==100);
            Row apiMaterial;apiMaterial.slot.account="A";apiMaterial.slot.scope="Materials";
            apiMaterial.slot.id=43;apiMaterial.slot.count=0;apiMaterial.captured=90;
            view.inventory.nonStock.push_back(apiMaterial);
            assert(!I::BalanceCoverage(view,"A","Materials",{},101,browse));
            material.slot.id=43;material.observedUs=101000000;
            view.inventory.liveItems.push_back(material);
            assert(I::BalanceCoverage(view,"A","Materials",{},101,browse)==100);
            view.blockedCredentials.insert("A");
            assert(!I::BalanceCoverage(view,"A","Wallet",{},101,browse));
        }
        balance.apiFallback->value=0;
        assert(LiveWallet::DisplayRow(balance,true,false)->value==0);
        assert(LiveWallet::SelectBalance(&balance,true,false)==0);
        assert(LiveWallet::DisplayRow(balance,false)->value==0);
        balance.apiFallback->value.reset();
        assert(LiveWallet::SelectBalance(&balance,true,false)==0); // established complete API absence
        assert(LiveWallet::DisplayRow(balance,false)->value==0);
        assert(!LiveWallet::DisplayRow(balance,false,false)); // not a reported zero row
        balance.apiFallback.reset();
        assert(!LiveWallet::SelectBalance(nullptr,false,true));
        assert(LiveWallet::SelectBalance(nullptr,true,false)==0);
        balance.source=WalletEvidence::Api;balance.value=7;
        assert(LiveWallet::SelectBalance(&balance,true,false)==7);
        balance.source=WalletEvidence::LegacyApi;
        assert(LiveWallet::SelectBalance(&balance,true,false)==7);
        balance.source=WalletEvidence::Unknown;
        assert(!LiveWallet::ApiEvidence(balance)&&!LiveWallet::SelectBalance(&balance,true,false));
        balance.source=WalletEvidence::Api;balance.observedUs=0;
        assert(!LiveWallet::ApiEvidence(balance)&&!LiveWallet::SelectBalance(&balance,true,false));
        balance.source=WalletEvidence::Live;
        assert(!LiveWallet::SelectBalance(&balance,true,true));
    }
    {
        namespace L=LiveStorage;
        const auto known=[](uint32_t n){return GWL_U32{GWL_VALUE_KNOWN,n};};
        GWL_ItemRow first{GWL_ITEM_POSITION,0,0,GWL_SLOT_OCCUPIED,known(11),known(5),{}};
        GWL_ItemRow empty{GWL_ITEM_POSITION,0,1,GWL_SLOT_EMPTY,{},{},{}};
        L::Extent flat{2,{},true};
        auto occupiedZero=first;occupiedZero.quantity=known(0);
        assert(gwl_contract::row(occupiedZero));
        for(const auto domain:{L::Domain::Bank,L::Domain::Shared}){
            const auto zero=L::QualifyReply(domain,"account","",GWL_OK,{occupiedZero,empty});
            assert(zero&&zero->completePositions&&zero->values.slots.front().id==11&&
                zero->values.slots.front().count==0&&LiveQuantityKnown(zero->values.slots.front()));
            const auto boundZero=L::QualifyBoundReply(domain,"account","",GWL_OK,{{occupiedZero,{}},{empty,{}}},true);
            assert(boundZero&&LiveQuantityKnown(boundZero->values.slots.front()));
        }
        auto admitted=L::Qualify(L::Domain::Bank,"account","",flat,GWL_OK,{first,empty});
        assert(admitted&&admitted->completePositions&&admitted->values.slots.size()==2);
        assert(admitted->values.slots.front().id==11&&admitted->values.slots.front().count==5);
        assert(admitted->values.slots.front().binding==Binding::Unknown&&admitted->values.slots.front().stat==-1);
        assert(admitted->values.slots.back().id==0&&admitted->values.slots.back().count==0);
        assert(!L::Qualify(L::Domain::Bank,"account","Hero",flat,GWL_OK,{first,empty}));
        assert(!L::Qualify(L::Domain::Bank,"account","",flat,GWL_OK,{first,first}));
        auto outside=first;outside.position=2;
        assert(!L::Qualify(L::Domain::Bank,"account","",flat,GWL_OK,{outside}));
        admitted=L::Qualify(L::Domain::Bank,"account","",flat,GWL_PARTIAL,{first,empty});
        assert(admitted&&!admitted->completePositions);
        auto unknown=first;unknown.quantity={};
        admitted=L::Qualify(L::Domain::Bank,"account","",flat,GWL_OK,{unknown,empty});
        assert(admitted&&admitted->completePositions&&admitted->values.slots.size()==2);
        assert(admitted->values.slots.front().id==11&&!LiveQuantityKnown(admitted->values.slots.front()));
        auto completeUnknown=L::QualifyReply(L::Domain::Shared,"account","",GWL_OK,{unknown,empty});
        assert(completeUnknown&&completeUnknown->completePositions);
        auto unknownBound=L::QualifyBoundReply(L::Domain::Bank,"account","",GWL_OK,{{unknown,{}},{empty,{}}},true);
        assert(unknownBound&&unknownBound->completePositions&&!LiveQuantityKnown(unknownBound->values.slots.front()));
        auto sharedUnknown=L::Qualify(L::Domain::Shared,"account","",flat,GWL_PARTIAL,{unknown,empty});
        assert(sharedUnknown&&sharedUnknown->values.slots.size()==2&&!sharedUnknown->completePositions);
        admitted=L::Qualify(L::Domain::Shared,"account","",flat,GWL_OK,{first,empty});
        assert(admitted&&admitted->completePositions&&admitted->values.slots.size()==2);
        admitted=L::Qualify(L::Domain::Bank,"account","",flat,GWL_OK,{first});
        assert(admitted&&!admitted->completePositions);
        admitted=L::Qualify(L::Domain::Bank,"account","",{},GWL_OK,{});
        assert(admitted&&!admitted->completePositions);
        L::Extent bagLayout{0,{2u,0u},true};
        GWL_ItemRow bag{GWL_BAG_POSITION,0,0,GWL_SLOT_OCCUPIED,known(99),known(1),known(2)};
        GWL_ItemRow absentBag{GWL_BAG_POSITION,0,1,GWL_SLOT_EMPTY,{},{},{}};
        const auto bagZero=L::QualifyReply(L::Domain::Bags,"account","Hero",GWL_PARTIAL,{bag,occupiedZero});
        assert(bagZero&&bagZero->values.slots.front().id==11&&LiveQuantityKnown(bagZero->values.slots.front()));
        admitted=L::Qualify(L::Domain::Bags,"account","Hero",bagLayout,GWL_OK,{empty,absentBag,first,bag});
        assert(admitted&&admitted->completePositions&&admitted->values.containers.size()==2);
        assert(admitted->values.containers[0].capacity==2&&!admitted->values.containers[1].item);
        assert(admitted->values.slots[0].position=="0/0"&&admitted->values.slots[1].position=="0/1");
        auto bagUnknown=L::Qualify(L::Domain::Bags,"account","Hero",bagLayout,GWL_PARTIAL,{empty,absentBag,unknown,bag});
        assert(bagUnknown&&!bagUnknown->completePositions&&bagUnknown->values.slots.size()==2);
        assert(bagUnknown->values.slots[0].id==11&&!LiveQuantityKnown(bagUnknown->values.slots[0]));
        auto completeBagUnknown=L::QualifyReply(L::Domain::Bags,"account","Hero",GWL_OK,{empty,absentBag,unknown,bag});
        assert(completeBagUnknown&&completeBagUnknown->completePositions&&!completeBagUnknown->values.containers[1].item);
        auto inconsistent=bag;inconsistent.bag_capacity=known(3);
        assert(!L::Qualify(L::Domain::Bags,"account","Hero",bagLayout,GWL_OK,{inconsistent,first}));
        auto wrongBag=first;wrongBag.container=1;
        assert(!L::Qualify(L::Domain::Bags,"account","Hero",bagLayout,GWL_OK,{wrongBag}));
        bag.bag_capacity={};
        admitted=L::Qualify(L::Domain::Bags,"account","Hero",bagLayout,GWL_OK,{empty,absentBag,first,bag});
        assert(admitted&&!admitted->completePositions&&!admitted->values.containers[0].capacity);
        bagLayout.bags[0].reset();
        admitted=L::Qualify(L::Domain::Bags,"account","Hero",bagLayout,GWL_OK,{empty,absentBag,first,bag});
        assert(admitted&&!admitted->completePositions&&admitted->values.slots.size()==2);
        assert(admitted->values.slots.front().id==11&&admitted->values.slots.front().count==5);
        // The typed reply's OK attests independently verified whole extent.
        // PARTIAL positions never become a complete scope.
        admitted=L::QualifyReply(L::Domain::Bank,"account","",GWL_OK,{first,empty});
        assert(admitted&&admitted->completePositions);
        auto hole=empty;hole.position=2;
        assert(!L::QualifyReply(L::Domain::Bank,"account","",GWL_OK,{first,hole}));
        admitted=L::QualifyReply(L::Domain::Bank,"account","",GWL_PARTIAL,{hole});
        assert(admitted&&!admitted->completePositions&&admitted->values.slots.size()==1);
        bag.bag_capacity=known(2);
        admitted=L::QualifyReply(L::Domain::Bags,"account","Hero",GWL_OK,{bag,first,empty,absentBag});
        assert(admitted&&admitted->completePositions);
        assert(!L::QualifyReply(L::Domain::Bags,"account","Hero",GWL_OK,{bag,first,absentBag}));
        admitted=L::QualifyReply(L::Domain::Bags,"account","Hero",GWL_PARTIAL,{first});
        assert(admitted&&!admitted->completePositions&&admitted->values.slots.size()==1);
        assert(admitted->values.slots.front().id==11&&admitted->values.slots.front().count==5);
        auto missingCapacity=bag;missingCapacity.bag_capacity={};
        admitted=L::QualifyReply(L::Domain::Bags,"account","Hero",GWL_PARTIAL,{missingCapacity,first,empty});
        assert(admitted&&!admitted->completePositions&&admitted->values.slots.size()==2&&!admitted->values.containers.front().capacity);
        admitted=L::QualifyReply(L::Domain::Bags,"account","Hero",GWL_PARTIAL,{bag,first});
        assert(admitted&&!admitted->completePositions&&admitted->values.containers.size()==1&&admitted->values.containers.front().item==99&&admitted->values.slots.size()==1);
        // Actual flags are independent of acquisition/use policy and owner.
        GWL_BoundItemRow bound{first,{}};
        bound.binding.account_bound=known(0);bound.binding.character_bound=known(1);
        bound.binding.acquire_policy=known(1);bound.binding.use_policy=known(2);
        bound.binding.owner_state=GWL_OWNER_KNOWN;
        std::memcpy(bound.binding.bound_character,"Other",5);
        auto qualified=L::QualifyBoundReply(L::Domain::Bank,"account","",GWL_PARTIAL,{bound},true);
        assert(qualified&&qualified->values.slots.size()==1);
        auto instance=qualified->values.slots.front();
        assert(instance.binding==Binding::Character&&instance.boundTo=="Other"&&instance.count==first.quantity.value);
        assert(instance.liveBinding&&instance.liveBinding->accountBound==false&&instance.liveBinding->acquirePolicy==1);
        auto api=instance;api.liveBinding.reset();api.boundTo="Hero";
        bound.binding.owner_state=GWL_OWNER_UNKNOWN;std::memset(bound.binding.bound_character,0,sizeof(bound.binding.bound_character));
        qualified=L::QualifyBoundReply(L::Domain::Shared,"account","",GWL_PARTIAL,{bound},true);
        assert(qualified&&qualified->values.slots[0].binding==Binding::Character&&qualified->values.slots[0].boundTo.empty());
        qualified=L::QualifyBoundReply(L::Domain::Bank,"account","",GWL_PARTIAL,{bound},true);
        const auto replacement=BindingOverride(api,qualified->values.slots[0]);
        assert(replacement&&replacement->boundTo.empty());
        auto differentCount=api;differentCount.count=api.count+1;
        assert(!BindingOverride(differentCount,qualified->values.slots[0]));
        AlterEgo::ItemBinding::Facts policyOnly;
        assert(AlterEgo::ItemBinding::PolicySummary(policyOnly).empty());
        policyOnly.acquirePolicy=0;policyOnly.usePolicy=2;
        assert(AlterEgo::ItemBinding::Current(policyOnly)==Binding::Unknown);
        assert(AlterEgo::ItemBinding::PolicySummary(policyOnly)=="On acquire: None | On use: Character");
        auto different=api;different.id=99;
        assert(!BindingOverride(different,qualified->values.slots[0]));
        different=api;different.account="other";
        assert(!BindingOverride(different,qualified->values.slots[0]));
        bound.binding.character_bound=known(0);bound.binding.owner_state=GWL_OWNER_INAPPLICABLE;
        qualified=L::QualifyBoundReply(L::Domain::Bank,"account","",GWL_PARTIAL,{bound},true);
        assert(qualified&&qualified->values.slots[0].binding==Binding::Unbound);
        bound.binding.account_bound=known(1);
        qualified=L::QualifyBoundReply(L::Domain::Bank,"account","",GWL_PARTIAL,{bound},true);
        assert(qualified&&qualified->values.slots[0].binding==Binding::Account);
        GWL_BoundItemRow boundBag{bag,bound.binding};
        qualified=L::QualifyBoundReply(L::Domain::Bags,"account","Hero",GWL_PARTIAL,{boundBag,bound},true);
        assert(qualified&&qualified->values.containers.size()==1&&
            EquippedBagSlot("account","Hero",qualified->values.containers[0]).binding==Binding::Account);
        assert(!L::QualifyBoundReply(L::Domain::Bank,"account","",GWL_PARTIAL,{bound},false));
        GWL_Context c{};c.size=sizeof(c);c.map_id=1;c.profession=1;
        c.session_generation=c.account_generation=c.character_generation=c.credential_generation=1;
        std::memcpy(c.character,"Hero",4);
        const auto tick=std::chrono::steady_clock::time_point{}+std::chrono::seconds(20);
        L::Cadences gate;
        assert(gate.Claim(L::Domain::Bags,c,false,tick));
        assert(gate.Claim(L::Domain::Bank,c,false,tick));
        gate.Accepted(L::Domain::Bank,c,77,tick,2);
        assert(gate.CurrentCompleteRows(L::Domain::Bank,c,tick)==2);
        assert(gate.CurrentCompleteRows(L::Domain::Bank,c,tick+std::chrono::seconds(15))==2);
        assert(!gate.CurrentCompleteRows(L::Domain::Bank,c,tick+std::chrono::seconds(20)));
        assert(gate.Claim(L::Domain::Shared,c,false,tick));
        assert(gate.Due(L::Domain::Bags,c,false,tick+std::chrono::seconds(10)));
        assert(!gate.Due(L::Domain::Bank,c,false,tick+std::chrono::seconds(10)));
        assert(gate.Due(L::Domain::Shared,c,false,tick+std::chrono::seconds(10)));
        assert(gate.Claim(L::Domain::Bank,c,true,tick+std::chrono::seconds(1)));
        gate.Accepted(L::Domain::Bank,c,78,tick+std::chrono::seconds(1));
        assert(!gate.CurrentCompleteRows(L::Domain::Bank,c,tick+std::chrono::seconds(1)));
        assert(!gate.Due(L::Domain::Bank,c,false,tick+std::chrono::seconds(15)));
        ++c.character_generation;
        assert(gate.Due(L::Domain::Bank,c,false,tick+std::chrono::seconds(2)));
        namespace R=AlterEgo::RefreshEngine;
        assert(R::LiveStorageDemand("Items","Bags",true));
        assert(!R::LiveStorageDemand("Items","Bank",true));
        assert(!R::LiveStorageDemand("Wallet","Bank",false));
        assert(!R::LiveStorageDemand("Bank","Bags",false));
        assert(R::LiveStorageDemand("Bank","Bank",false));
        assert(R::LiveStorageDemand("Materials","Materials",false));
        assert(!R::LiveStorageDemand("Materials","Materials",true));
        assert(!R::LiveStorageDemand(R::StatisticsDemand,"Materials",false));
        assert(gate.Claim(L::Domain::Materials,c,false,tick));
        gate.Accepted(L::Domain::Materials,c,21,tick);
        assert(gate.Current(L::Domain::Materials,c,21,tick+std::chrono::seconds(14)));
        assert(!gate.Current(L::Domain::Materials,c,20,tick));
        assert(!gate.Current(L::Domain::Bank,c,21,tick));
        assert(gate.Current(L::Domain::Materials,c,21,tick+std::chrono::seconds(15)));
        assert(!gate.Current(L::Domain::Materials,c,21,tick+std::chrono::seconds(20)));
        auto switched=c;++switched.character_generation;
        assert(!gate.Current(L::Domain::Materials,switched,21,tick));
        assert(!gate.Due(L::Domain::Materials,c,false,tick+std::chrono::seconds(14)));
        assert(gate.Due(L::Domain::Materials,c,false,tick+std::chrono::seconds(15)));
        const std::vector<GWL_MaterialRow> materialRows{{11,0,{GWL_VALUE_KNOWN,0,0}},
            {12,0,{GWL_VALUE_KNOWN,0,UINT64_C(4294967296)}},
            {13,0,{GWL_VALUE_UNKNOWN,0,0}},{14,0,{GWL_VALUE_KNOWN,0,UINT64_MAX}},
            {15,0,{GWL_VALUE_KNOWN,0,3}}};
        const auto quantities=LiveMaterials::Qualified(materialRows);
        assert(quantities.size()==3&&quantities.at(11)==0&&quantities.at(12)==INT64_C(4294967296)&&quantities.at(15)==3);
        auto duplicate=materialRows;duplicate.push_back(materialRows.front());
        assert(LiveMaterials::Qualified(duplicate).empty());
        assert(R::LiveStorageDemand(R::StatisticsDemand,"Shared inventory",false));
    }
    {
        using D=Skinventory::HttpDisposition;
        TestSupport::ScratchDirectory fixture("ae-storage-admission");
        const auto root=fixture.dir.string();
        // Simulated transport, production response decoder and durable inventory store.
        const auto retrieve=[&](const std::string& account,int64_t now,const Skinventory::HttpResponse& response){
            ScopeState state{account,"Bank","","Ready",now,0};
            try{
                auto slots=ParseArray(AccountTransport::Decode(response),account,"Bank");
                state.success=now;
                assert(Record(root,state,&slots));
            }catch(const AccountTransport::DeferredRequest&){return;}
            catch(const std::exception& e){state.status=e.what();assert(Record(root,state));}
        };
        const auto verify=[&](const std::string& status,int64_t attempt,int64_t success,int64_t count){
            const auto p=Read(root);
            assert(p.states.size()==1&&p.rows.size()==1);
            const auto& st=p.states.front();
            assert(st.account=="A"&&st.scope=="Bank"&&st.status==status&&st.attempted==attempt&&st.success==success);
            assert(p.rows.front().slot.count==count&&p.rows.front().captured==success);
            assert(UsableLoose(p.rows.front().slot,"A",{},ItemFlags{},st.status=="Ready")== (status=="Ready"));
        };
        retrieve("A",100,{200,R"([{"id":42,"count":2,"binding":"Account"}])",true,D::Attempted});
        verify("Ready",100,100,2);
        // The same production private reader can run before AE1N even exists.
        assert(!std::filesystem::exists(Storage::Paths(root).PublicCache()));
        auto raw=ReadPrivate(root);
        assert(raw.rows.size()==1&&raw.rows.front().slot.id==42&&raw.rows.front().name.empty());
        assert(!std::filesystem::exists(Storage::Paths(root).PublicCache()));
        NativeAccounts::InventorySource::ReadModel model;
        model.accounts.push_back({"A","Account A",{},{"account","inventories","characters","wallet"}});
        model.accounts.push_back({"B","Account B",{},{"account","inventories","characters","wallet"}});
        model.blockedCredentials.insert("B");
        model.credentialEpoch=17;model.inventory=raw;
        auto personal=NativeAccounts::CaptureStartupPersonal(model,1000,[](const auto&){return std::string("Recorded");},[]{});
        assert(personal.accounts.size()==1&&personal.credentialEpoch==17&&personal.observations.size()==1);
        assert(personal.observations.front().id==42&&personal.observations.front().count==2&&personal.observations.front().captured==100);
        NativeAccounts::StartupInventoryBrowse browse;browse.query="42";browse.Prepare(personal,"A");
        assert(browse.matches.size()==1);browse.Prepare(personal,"B");assert(browse.matches.empty());
        auto invalid=raw.rows.front();invalid.slot.account="B";model.inventory.rows.push_back(invalid);
        invalid=raw.rows.front();invalid.captured=99;model.inventory.rows.push_back(invalid);
        invalid=raw.rows.front();invalid.slot.position="@installed/0";model.inventory.rows.push_back(invalid);
        invalid=raw.rows.front();invalid.slot.scope="Bags";invalid.slot.character="Unverified";model.inventory.rows.push_back(invalid);
        model.inventory.states.push_back({"A","Bags","Unverified","Ready",100,100});
        personal=NativeAccounts::CaptureStartupPersonal(model,1000,[](const auto&){return std::string{};},[]{});
        assert(personal.observations.size()==1);
        bool enriched=false;
        EnrichForPublication(root,std::move(raw),[&](Projection p){
            enriched=true;assert(p.rows.size()==1&&p.rows.front().slot.count==2&&p.rows.front().captured==100);
        });
        assert(enriched&&!std::filesystem::exists(Storage::Paths(root).PublicCache()));
        retrieve("A",101,{0,{},false,D::Deferred});
        retrieve("B",101,{0,{},false,D::Deferred}); // first retrieval: no invented state
        verify("Ready",100,100,2);
        retrieve("A",102,{0,{},true,D::Attempted});
        verify("Transport failed or cancelled",102,100,2);
        retrieve("A",103,{0,{},false,D::Deferred});
        retrieve("A",104,{0,{},false,D::Cancelled});
        verify("Transport failed or cancelled",102,100,2);
        retrieve("A",105,{200,R"([{"id":42,"count":7,"binding":"Account"}])",true,D::Attempted});
        verify("Ready",105,105,7);
    }
    {
        GroupTree tree;
        tree.Add({"account","character","Bags"},"Account",true,{{1,1}});
        tree.Add({"account","","Bank"},"Account",true,{{2,1}});
        std::set<std::string> expansion{"physical-other"};
        const auto eligible=[](const GroupNode&){return true;};
        assert(tree.SetAll(expansion,true,eligible));
        assert(tree.Flatten(expansion).size()==6);
        assert(tree.SetAll(expansion,false,eligible));
        assert(tree.Flatten(expansion).size()==1&&expansion==std::set<std::string>{"physical-other"});
        const auto navigationOnly=[](const GroupNode& node){return node.leaves.empty();};
        assert(tree.SetAll(expansion,true,navigationOnly));
        assert(expansion.count(GroupKey({"account","character","Bags"}))==0);
        assert(expansion.count(GroupKey({"account","","Bank"}))==0);
    }
    {
        namespace A=AlterEgo::Acquisition;
        TestSupport::ScratchDirectory fixture("ae-acquisition-query");
        const auto root=fixture.dir.string();
        const auto path=Storage::Paths(root).PublicCache();
        assert(!A::ReadCached(root,4256));
        std::filesystem::create_directories(path.parent_path());
        Cache::PublicCacheConnection db(path.string(),Database::Connection::OpenMode::Create);
        // Facts, not whole-record readiness. Include known incomplete and
        // account-bound items, deterministic unlocks, and overlapping IDs.
        db.Exec(R"SQL(
INSERT INTO reference_items(id,name,type,default_skin,complete) VALUES
(101,'Sword A','Weapon',4256,1),(102,'Sword B','Weapon',4256,0),
(103,'Other sword','Weapon',4257,1),(104,'','Weapon',4256,0),
(105,'Unlock','Consumable',0,1),(106,'Random','Consumable',0,1),
(107,'Malformed','Consumable',0,1),(108,'Other unlock','Consumable',0,1),
(109,'Wrong type','Weapon',0,1),(110,'Two facts','Consumable',4256,0);
UPDATE reference_items SET details='{"type":"Unlock","skins":[4256,4256]}' WHERE id IN (105,109,110);
UPDATE reference_items SET details='{"type":"RandomUnlock","skins":[4256]}' WHERE id=106;
UPDATE reference_items SET details='{"type":42,"skins":[4256]}' WHERE id=107;
UPDATE reference_items SET details='{"type":"Transmutation","skins":[4257]}' WHERE id=108;
INSERT INTO native_item_flags VALUES(101,1,0,0);
INSERT INTO commerce_skin_items VALUES(4256,105,0),(4256,999,1);
INSERT INTO achievement_definitions(id,name,description,requirement,icon_url,type,max_count,total_ap)
VALUES(20,'Reward','','','','Default',1,0),(21,'Objective','','','','Default',1,0);
INSERT INTO achievement_rewards(id,ordinal,type,reward_id,quantity) VALUES
(20,0,'Item',102,1),(20,1,'Title',101,1),(20,2,'Item',103,1),(20,3,'Item',105,NULL);
INSERT INTO achievement_bits(id,ordinal,type,item_id,present_mask) VALUES(21,0,'Item',101,3);
)SQL");
        assert(A::ReadAssociatedSkins(db,101)==std::set<uint32_t>{4256});
        assert(A::ReadAssociatedSkins(db,105)==std::set<uint32_t>{4256});
        assert(A::ReadAssociatedSkins(db,106).empty()&&A::ReadAssociatedSkins(db,107).empty()&&A::ReadAssociatedSkins(db,109).empty());
        assert(A::ReadAssociatedSkins(db,110)==std::set<uint32_t>{4256});
        const auto bulk=A::ReadAssociatedSkins(db,std::set<uint32_t>{101,105,106,107,109,110,9999});
        assert(bulk.size()==6&&!bulk.count(9999));
        for(const auto& [id,skins]:bulk)assert(skins==A::ReadAssociatedSkins(db,id));
        Slot held;held.account="a";held.scope="Bank";held.id=101;held.count=2;held.binding=Binding::Unbound;
        ItemFlags known{true,false,false,false};
        const std::vector<uint32_t> candidates{101,105};
        const auto resolve=[&](const std::string& account,bool fresh){
            return A::FindAcquisitionStock(candidates,[&](uint32_t id){
                return id==held.id&&UsableLoose(held,account,{},known,fresh)?held.count:0;
            });
        };
        const auto browser=resolve("a",true);
        const auto shopping=resolve("a",true);
        assert(browser.item==shopping.item&&browser.count==2&&shopping.count==2);
        const auto zero=A::StockOffer(shopping);assert(zero.goldOnly&&zero.gold==0&&zero.stockCount==2);
        assert(!resolve("b",true).item&&!resolve("",true).item&&!resolve("a",false).item);
        held.binding=Binding::Character;held.boundTo="A";assert(!resolve("a",true).item);
        held.binding=Binding::Unbound;held.scope="Equipment";assert(!resolve("a",true).item);
        const auto initial=A::ReadRows(db,4256);
        assert(initial.items.size()==5&&initial.items.count(101)&&initial.items.count(102)&&initial.items.count(104));
        assert(initial.items.at(104).name.empty()&&initial.items.at(102).defaultSkin);
        assert(initial.items.at(105).explicitUnlock&&!initial.items.at(105).defaultSkin);
        assert(initial.items.at(110).defaultSkin&&initial.items.at(110).explicitUnlock);
        assert(!initial.items.count(106)&&!initial.items.count(107)&&!initial.items.count(109));
        assert(initial.marketCandidates.size()==2&&initial.marketCandidates.count(999)&&!initial.items.count(999));
        assert(initial.recipes.empty()&&!initial.recipeRowsPresent&&!initial.recipeCoverage);
        assert(initial.rewards.size()==2&&initial.rewards[0].itemId==102&&initial.rewards[0].quantity==1);
        assert(initial.rewards[1].itemId==105&&!initial.rewards[1].quantity);
        // Partial recipe observations remain useful; no completeness gate.
        {
            Database::Transaction tx(db);
            const nlohmann::json recipes=nlohmann::json::array({
                {{"id",301},{"type","Sword"},{"output_item_id",101},{"output_item_count",2},
                    {"ingredients",nlohmann::json::array({
                        {{"type","Item"},{"id",102},{"count",3}},{{"type","Currency"},{"id",102},{"count",4}}})}},
                {{"id",302},{"type","Sword"},{"output_item_id",102}},
                {{"id",303},{"type","Sword"},{"output_item_id",103}}});
            assert(AdditionalCatalog::Store(db,"recipes",nlohmann::json::array({301,302,303,304}),recipes,100,false));
            tx.Commit();
        }
        const auto full=A::ReadRows(db,4256);
        assert(full.recipeRowsPresent&&!full.recipeCoverage&&full.recipes.size()==2);
        assert(full.recipes[0].recipeId=="301"&&full.recipes[0].itemId==101);
        assert(full.recipes[1].recipeId=="302"&&full.recipes[1].itemId==102);
        assert(full.recipes[0].ingredientsComplete&&full.recipes[0].outputQuantity==2&&full.recipes[0].ingredients.size()==2);
        assert(full.recipes[0].ingredients[0].target->identity.type==A::EntityType::Item);
        assert(full.recipes[0].ingredients[1].target->identity.type==A::EntityType::Currency);
        assert(full.recipes[0].ingredients[0].quantity==3&&full.recipes[0].ingredients[1].quantity==4);
        assert(!full.recipes[1].ingredientsComplete&&!full.recipes[1].outputQuantity);
        const auto prepared=A::BuildReverseIndex(db);
        const auto indexed=A::ReadRows(db,4256,&prepared);
        assert(indexed.items.size()==full.items.size()&&indexed.recipes.size()==full.recipes.size()&&indexed.rewards.size()==full.rewards.size());
        for(const auto& [id,v]:full.items){const auto& found=indexed.items.at(id);assert(v.defaultSkin==found.defaultSkin&&v.explicitUnlock==found.explicitUnlock);}
        const auto item=A::ReadItemRows(db,102,&prepared);
        assert(item.items.size()==1&&item.recipes.size()==1&&item.rewards.size()==1);
        assert(A::ReadItemRows(db,9999).recipes.empty());
        const auto began=std::chrono::steady_clock::now();
        for(unsigned i=0;i<100;++i){const auto selected=A::ReadItemRows(db,101,&prepared);assert(selected.recipes.size()==1);}
        const auto elapsed=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-began).count();
        std::cout<<"acquisition_query: 100 small fixture local item queries, total_us="<<elapsed<<"\n";
        assert(A::ReadRows(db,0).items.empty()&&A::ReadRows(db,9999).items.empty());
    }
    {
        InventorySearchKey key;
        const auto matches=[&](const InventorySearchKey& current){
            return key.Matches(current.showResults,current.physical,current.account,current.tokens,current.scope,
                current.binding,current.rarity,current.type,current.characters,current.freshness,current.minQuantity,
                current.transfer,current.freshnessBucket,current.link,current.equipment);
        };
        assert(matches(key));
        auto changed=key;changed.showResults=true;assert(!matches(changed));
        changed=key;changed.physical=true;assert(!matches(changed));
        changed=key;changed.account="A";assert(!matches(changed));
        changed=key;changed.tokens={"42"};assert(!matches(changed));
        changed=key;changed.scope="Bank";assert(!matches(changed));
        changed=key;changed.link=AlterEgo::Search::ParseCatalogLink(AlterEgo::ChatLink::EncodeEntity(AlterEgo::LINK_ITEM,42));assert(!matches(changed));
        key=changed;assert(matches(changed));changed.link=AlterEgo::Search::ParseCatalogLink(AlterEgo::ChatLink::EncodeEntity(AlterEgo::LINK_SKIN,42));assert(!matches(changed));
        key={};
        changed=key;changed.binding={"Unbound"};assert(!matches(changed));
        changed=key;changed.rarity={"Rare"};assert(!matches(changed));
        changed=key;changed.type={"Currency"};assert(!matches(changed));
        changed=key;changed.equipment.weight={"Heavy"};assert(!matches(changed));
        changed=key;changed.equipment.armorType={"Coat"};assert(!matches(changed));
        changed=key;changed.equipment.weaponType={"Sword"};assert(!matches(changed));
        changed=key;changed.freshness=1;assert(!matches(changed));
        changed=key;changed.minQuantity=2;assert(!matches(changed));
        changed=key;changed.transfer=1;assert(!matches(changed));
        changed=key;changed.freshnessBucket=1;assert(!matches(changed));
        changed=key;changed.characters.restricted=true;assert(!matches(changed));
        key=changed;assert(matches(changed)); // unresolved selection is not All
        const CharacterIdentity::Evidence evidence{"2015-02-03T04:05:06Z","Necromancer","Asura"};
        const CharacterIdentity::Address address{"A","Hero",{1,evidence,1},1};
        changed.characters.addresses.emplace(CharacterFilter::Key{"A","Hero"},address);
        assert(!matches(changed));key=changed;assert(matches(changed));
        changed.characters.addresses.begin()->second.credentialGeneration=2;assert(!matches(changed));
        changed=key;changed.characters.addresses.begin()->second.binding.revision=2;assert(!matches(changed));
        changed=key;changed.characters.addresses.begin()->second.binding.id=2;assert(!matches(changed));
    }
    {
        namespace E=RefreshEngine;
        assert(E::StatisticsAccountScope(E::AccountProfile)&&E::StatisticsAccountScope("Bank")&&E::StatisticsAccountScope("Shared inventory")&&E::StatisticsAccountScope("Legendary Armory"));
        assert(!E::StatisticsAccountScope("Bags")&&!E::StatisticsAccountScope("Wallet"));
        assert(E::InventoryPermitted({"account"},E::AccountProfile)&&!E::InventoryPermitted({"inventories"},E::AccountProfile));
        assert(E::InventorySeconds(E::AccountProfile)==E::BrowseSeconds);
        namespace P=Cache::PrivateObservations;
        TestSupport::ScratchDirectory fixture("ae-statistics-profile");
        const auto root=(fixture.dir/"data").string();
        const auto initial=P::Account("A",Json{{"id","A"},{"created","2012-08-28T00:00:00Z"},{"age",120},{"build_storage_slots",4}});
        assert(Record(root,{"A",E::AccountProfile,"","Ready",100,100},nullptr,nullptr,nullptr,0,nullptr,nullptr,100000001,&initial));
        const auto updated=P::Account("A",Json{{"id","A"},{"created","2012-08-28T00:00:00Z"},{"age",180}});
        assert(Record(root,{"A",E::AccountProfile,"","Ready",101,101},nullptr,nullptr,nullptr,0,nullptr,nullptr,101000001,&updated));
        assert(!Record(root,{"A",E::AccountProfile,"","Ready",100,100},nullptr,nullptr,nullptr,0,nullptr,nullptr,100000001,&initial));
        assert(Record(root,{"A",E::AccountProfile,"","HTTP 503",102,0}));
        assert(P::CaptureAccountCollection(root,"A","minis",Json::array(),101000002));
        assert(P::CaptureAccountCollection(root,"B","minis",Json::array({10,20}),101000003));
        assert(P::CaptureAccountCollection(root,"A","novelties",Json::array({3,5}),101000006));
        assert(P::CaptureAccountProgress(root,"A","finishers",Json::parse(R"([{"id":1,"permanent":true},{"id":2,"permanent":false,"quantity":5}])"),101000007));
        assert(P::CaptureAccountProgress(root,"A","homestead_decorations",Json::parse(R"([{"id":1,"count":4},{"id":2,"count":0}])"),101000008));
        assert(P::CaptureAccountProgress(root,"A","masteries",Json::parse(R"([{"id":1,"level":0},{"id":2,"level":3}])"),101000004));
        assert(P::CaptureAccountProgress(root,"A","account_progression",Json::parse(R"([{"id":"luck","value":0}])"),101000005));
        auto v=Read(root);
        assert(v.accountFacts.at("A").at("age").number==180);
        assert(v.accountFacts.at("A").at("build_storage_slots").observedUs==100000001);
        assert(v.accountFacts.at("A").at("minis").number==0&&v.accountFacts.at("B").at("minis").number==2);
        assert(v.accountFacts.at("A").at("novelties").number==2);
        assert(v.accountFacts.at("A").at("permanent_finishers").number==1);
        assert(v.accountFacts.at("A").at("placed_decoration_types").number==1);
        assert(!v.accountFacts.at("B").count("novelties"));
        assert(v.accountFacts.at("A").at("mastery_levels").number==5);
        assert(v.accountFacts.at("A").at("progression/luck").number==0);
        assert(!v.accountFacts.at("B").count("age"));
        const auto findProfile=[](const Projection& x){
            return *std::find_if(x.states.begin(),x.states.end(),[](const auto& s){return s.account=="A"&&s.scope==E::AccountProfile;});
        };
        assert(findProfile(v).success==101&&findProfile(v).status=="HTTP 503");
        const auto newer=Json{{"id","A"},{"created","2012-08-28T00:00:00Z"},{"age",200}};
        assert(P::CaptureAccount(root,"A",newer,103000001));
        v=Read(root);
        assert(findProfile(v).success==103&&findProfile(v).status=="Ready"&&v.accountFacts.at("A").at("age").number==200);

        assert(P::CaptureAccountCollection(root,"A","skin_ownership",Json::array({10,40}),104000000));
        assert(P::CaptureAccountCollection(root,"B","skin_ownership",Json::array({10,20}),104000000));
        assert(P::CaptureAccountCollection(root,"A","dyes",Json::array({1,8}),104000000));
        assert(!P::CaptureAccountCollection(root,"A","dyes",Json::array({1,1}),105000000));
        assert(P::CaptureAccountCollection(root,"A","emotes",Json::array({"Dance"}),104000000));
        assert(P::CaptureAccountCollection(root,"A","gliders",Json::array({1}),104000000));
        auto publicDb=[&](const auto& update){
            std::lock_guard<std::mutex> lock(Cache::PublicCacheMutex());
            Cache::WithPublicCache(Storage::Paths(root).PublicCache(),Database::Connection::OpenMode::Create,
                [&](auto& db){Database::Transaction tx(db);update(db);tx.Commit();});
        };
        publicDb([](auto& db){
            const auto skin=[](int id,bool wardrobe){
                return Cache::SkinObservation(Json{{"id",id},{"name","Fixture"},{"type","Back"},
                    {"flags",wardrobe?Json::array({"ShowInWardrobe"}):Json::array()}});
            };
            Cache::SkinRequestStamps stamps{{10,101000000},{20,101000000},{40,101000000}};
            Cache::StoreSkinRows(db,Cache::SkinProjection::Catalog,Json::array({skin(10,true),skin(20,true),skin(40,false)}),&stamps);
            Cache::StoreSkinRows(db,Cache::SkinProjection::Fashion,Json::array({skin(50,true)}));
            const auto dye=[](int id){return DyeObservation(Json{{"id",id},{"name","Fixture"},{"base_rgb",{1,2,3}}});};
            Cache::StoreReferenceObservations(db,Cache::ReferenceDataset::Dyes,Json::array({dye(0),dye(1),dye(2)}),101000000);
        });
        v=Read(root);
        assert(v.collectionCompletion.empty());
        assert(v.accountFacts.at("A").at("dyes").number==2);
        publicDb([](auto& db){
            PublicCatalog::Mark(db,"public_skins",101);
            PublicCatalog::Mark(db,"public_dyes",101);
        });
        const auto standard=Read(root);
        assert(standard.collectionMembers.empty());
        assert(standard.collectionCompletion.at("A").size()==2);
        assert((standard.collectionCompletion.at("A").at("skin_ownership")==CollectionCompletion::Result{2,1,2}));
        assert((standard.collectionCompletion.at("B").at("skin_ownership")==CollectionCompletion::Result{2,2,2}));
        assert((standard.collectionCompletion.at("A").at("dyes")==CollectionCompletion::Result{2,1,2}));
        assert(!standard.collectionCompletion.at("B").count("dyes"));

        publicDb([](auto& db){
            assert(AdditionalCatalog::Store(db,"minis",Json::array({10,10,30}),
                Json::array({{{"id",10},{"name","One"}},{{"id",30},{"name","Two"}}}),101000000,true));
            assert(AdditionalCatalog::Store(db,"gliders",Json::array({1}),Json::array({{{"id",1}}}),101000000,true));
            assert(AdditionalCatalog::Store(db,"emotes",Json::array({"Dance","dance"}),
                Json::array({{{"id","dance"}}}),101000000,false));
        });
        const auto full=Read(root);
        assert((full.collectionCompletion.at("A").at("minis")==CollectionCompletion::Result{0,0,2}));
        const auto minis=full.collectionCompletion.at("B").at("minis");
        assert((minis==CollectionCompletion::Result{2,1,2})&&minis.Unmatched()==1);
        assert(!full.collectionCompletion.at("A").count("gliders"));
        assert(!full.collectionCompletion.at("A").count("emotes"));
        assert(full.accountFacts.at("A").at("gliders").number==1);
        publicDb([](auto& db){
            assert(AdditionalCatalog::Store(db,"emotes",Json::array({"Dance","dance"}),Json::array(
                {{{"id","Dance"}},{{"id","dance"}}}),102000000,true));
            // A complete marker with leftover definitions from another index
            // must still present the owned count alone.
            assert(AdditionalCatalog::Store(db,"minis",Json::array({10}),Json::array({{{"id",10}}}),102000000,true));
            PublicCatalog::CatalogReadiness(db,"public_dyes",102,false);
        });
        const auto updatedCollections=Read(root);
        assert(updatedCollections.publicGeneration!=full.publicGeneration);
        assert(!updatedCollections.collectionCompletion.at("A").count("minis"));
        assert(!updatedCollections.collectionCompletion.at("A").count("dyes"));
        assert((updatedCollections.collectionCompletion.at("A").at("emotes")==CollectionCompletion::Result{1,1,2}));
        assert(full.collectionCompletion.at("A").count("dyes"));
    }
    {
        Projection p;
        Row row;row.slot.account="a";row.slot.character="Hero";row.slot.scope="Bags";row.slot.id=42;
        row.slot.count=2;row.slot.binding=Binding::Unbound;row.name="Item";
        p.rows.push_back(row);p.flags[42].known=true;
        row.slot.account="g";row.slot.character.clear();row.slot.scope="Guild bank";row.slot.count=5;
        p.guilds["g"].rows.push_back(row);
        WalletRow w;w.account="a";w.id=42;w.name="Token";w.value=9;p.wallet.push_back(w);
        p.states.push_back({"a","Guild access","","Ready",1,1});
        p.states.push_back({"b","Guild access","","Ready",1,1});
        p.guildAccess["a"].insert("g");p.guildAccess["b"].insert("g");
        const auto search=[&](const CharacterFilter& chars,const std::string& scope,int min,bool transfer,
                              const std::set<std::string>& permitted,bool zero=false){
            return SearchInventory(p,VerifiedGuildIds(p,permitted),chars,scope,{},{},{},{"42"},0,min,transfer,
                true,zero,[&](const std::string& account){return permitted.count(account)!=0;},
                [](const Row&){return true;},[](const GuildRow&){return true;},[](const WalletRow&){return true;});
        };
        const auto all=search({},"",0,false,{"a","b"});
        assert(all.size()==2&&!all[0].currency&&all[0].count==2&&all[0].shared==5&&all[0].guildLocations.size()==1);
        assert(all[1].currency&&all[1].count==9&&all[1].shared==0);
        const auto linked=[&](const std::string& query,bool physical,const std::string& scope=""){
            return SearchInventory(p,VerifiedGuildIds(p,{"a"}),{},scope,{},{},{},{},0,0,false,
                true,physical,[](const std::string& account){return account=="a";},
                [](const Row&){return true;},[](const GuildRow&){return true;},[](const WalletRow&){return true;},
                AlterEgo::Search::ParseCatalogLink(query));
        };
        const auto itemLink=AlterEgo::ChatLink::EncodeEntity(AlterEgo::LINK_ITEM,42,55,67,89);
        for(bool physical:{false,true}){
            const auto exact=linked(itemLink,physical);
            assert(exact.size()==1&&!exact[0].currency&&exact[0].id==42&&exact[0].count==2&&exact[0].shared==5);
            assert(linked(itemLink,physical,"Wallet").empty());
            assert(linked(AlterEgo::ChatLink::EncodeEntity(AlterEgo::LINK_SKIN,42),physical).empty());
            assert(linked("[&???]",physical).empty());
        }
        // Personal and guild stock use the same equipment predicate; wallet is not equipment.
        {
            Projection eq=p;
            eq.rows[0].type="Armor";eq.rows[0].subtype="Coat";eq.rows[0].armorWeight="Heavy";
            eq.guilds["g"].rows[0].type="Armor";eq.guilds["g"].rows[0].subtype="Coat";eq.guilds["g"].rows[0].armorWeight="Heavy";
            auto other=eq.rows[0];other.slot.id=43;other.armorWeight="Light";eq.rows.push_back(other);
            other.slot.id=44;other.type="Weapon";other.subtype="ShortBow";other.armorWeight.clear();eq.rows.push_back(other);
            other.slot.id=45;other.subtype="Axe";eq.rows.push_back(other);
            other.slot.id=46;other.type="Armor";other.subtype.clear();eq.rows.push_back(other);
            CatalogEquipment::Filters f;f.weight={"Heavy"};f.armorType={"Coat"};f.weaponType={"Short Bow"};
            for(bool physical:{false,true}){
                const auto run=[&](const std::set<std::string>& categories){
                    return SearchInventory(eq,VerifiedGuildIds(eq,{"a"}),{},"",{},{},categories,{},0,0,false,
                        true,physical,[](const std::string& a){return a=="a";},
                        [](const Row&){return true;},[](const GuildRow&){return true;},[](const WalletRow&){return true;},{},f);
                };
                auto mixed=run({});assert(mixed.size()==2&&mixed[0].id==42&&mixed[1].id==44&&mixed[0].guildLocations.size()==1);
                auto armor=run({"Armor"});assert(armor.size()==1&&armor[0].id==42);
                auto weapon=run({"Weapon"});assert(weapon.size()==1&&weapon[0].id==44);
                auto wallet=run({"Currency"});assert(wallet.size()==1&&wallet[0].currency);
            }
            f.Prune({"Armor"});assert(f.weaponType.empty()&&f.Active());
        }
        const auto shared=search({},"Guild bank",0,false,{"a"});
        assert(shared.size()==1&&shared[0].count==0&&shared[0].shared==5);
        const auto minimum=search({},"",3,false,{"a"});
        assert(minimum.size()==2&&minimum[0].count==0&&minimum[0].shared==5);
        const auto transferable=search({},"",0,true,{"a"});
        assert(transferable.size()==1&&transferable[0].count==2&&transferable[0].shared==0);
        CharacterFilter restricted;restricted.restricted=true;
        assert(search(restricted,"",0,false,{"a"}).empty());
        assert(search({},"",0,false,{}).empty());
        p.wallet[0].value=0;
        assert(search({},"Wallet",0,false,{"a"}).empty());
        const auto zeros=search({},"Wallet",0,false,{"a"},true);
        assert(zeros.size()==1&&zeros[0].currency&&zeros[0].count==0);
    }
    {
        TestSupport::ScratchDirectory fixture("ae-achievement");
        const auto path=fixture.dir/"data";
        const auto root=path.string();
        using J=nlohmann::json;
        const auto row=[](uint32_t id,const std::string& name){return J{{"id",id},{"name",name},{"bits",J::array({{{"type","Text"},{"text","bit"}}})}};};
        const auto stamp=Cache::ReferenceSnapshotTime();
        J accepted=J::object();
        assert(Cache::WriteAchievementObservations(root,J{{"1",row(1,"new")},{"2",row(2,"other")}},stamp,accepted)&&accepted.size()==2);
        assert(Cache::WriteAchievementObservations(root,J{{"1",row(1,"old")},{"3",row(3,"unrelated")}},stamp-1,accepted)&&accepted.size()==1&&accepted.contains("3"));
        auto defs=Cache::ReadCatalog(root,Cache::AchievementDataset::Definitions);
        auto names=Cache::ReadCatalog(root,Cache::AchievementDataset::Names);
        assert(defs&&names&&defs->size()==3&&defs->at("1").at("name")=="new"&&names->at("1")=="new");
        assert(Cache::ReadAchievementWatermarks(root).at(1)==stamp);
        auto bad=row(4,"bad");bad["bits"]=J::array({{{"type",5}}});
        assert(!Cache::WriteAchievementObservations(root,J{{"1",row(1,"rollback")},{"4",bad}},stamp+1,accepted));
        defs=Cache::ReadCatalog(root,Cache::AchievementDataset::Definitions);
        assert(defs&&defs->size()==3&&defs->at("1").at("name")=="new");
        assert(Cache::ReadAchievementWatermarks(root).at(1)==stamp);
        assert(Cache::VerifyAchievementIdIndex(root,stamp/1000000));
        assert(Cache::ReadNameIndexVerification(root)==stamp/1000000);
        std::filesystem::remove_all(path);
    }
    {
        namespace D=AlterEgo::AchievementDefinitions;
        TestSupport::ScratchDirectory fixture("ae-achievement-owner");
        const auto path=fixture.dir/"data";
        const auto root=path.string();RefreshEngine::ResetMetadata();
        assert(Background::Workers().Open());
        std::atomic<int> sends{0},published{0};
        D::Configure(root,{},[&](const D::Ptr&){++published;});
        const auto row=[](uint32_t id){return D::Json{{"id",id},{"name","Test"},{"description",""},{"requirement",""},{"type","Default"},{"flags",D::Json::array()},{"tiers",D::Json::array({{{"count",1},{"points",1}}})}};};
        auto good=[&](const std::string&){++sends;auto untyped=row(1);untyped.erase("type");return Skinventory::HttpResponse{200,D::Json::array({untyped}).dump(),true};};
        auto plan=D::MakePlan({1},true,true);
        auto claim=RefreshEngine::ClaimIds(Cache::AchievementDefinitionWatermark,{1},true);
        assert(claim->ids.size()==1);
        assert(RefreshEngine::ClaimIds(Cache::AchievementDefinitionWatermark,{1},true)->ids.empty());
        std::vector<D::Ptr> joined;
        std::thread consumer([&]{joined=D::AcquirePlanned({1},plan,true,good);});
        D::Fetch(plan,claim,good);consumer.join();claim.reset();
        assert(joined.size()==1&&joined.front()->type.empty()&&sends==1&&published==1);
        assert(Cache::ReadCatalog(root,Cache::AchievementDataset::Definitions)->at("1").at("type")=="");
        // A later batch in the same full manual scan also reuses that observation.
        assert(D::AcquirePlanned({1},plan,true,good).size()==1&&sends==1);
        assert(D::MakePlan({1},false,true).empty());
        auto wrong=[&](const std::string&){++sends;return Skinventory::HttpResponse{200,D::Json::array({row(2)}).dump(),true};};
        assert(D::AcquirePlanned({1},D::MakePlan({1},true,true),true,wrong).empty());
        assert(published==1&&Cache::ReadAchievementWatermarks(root).size()==1);
        assert(RefreshEngine::InspectId(Cache::AchievementDefinitionWatermark,1).retrySeconds>0);
        auto cancelled=[&](const std::string&){Background::Workers().RequestStop();return Skinventory::HttpResponse{500,"",true};};
        try{D::AcquirePlanned({3},D::MakePlan({3},true,true),true,cancelled);assert(false);}catch(const Background::Cancelled&){}
        auto info=RefreshEngine::InspectId(Cache::AchievementDefinitionWatermark,3);
        assert(!info.pending&&info.retrySeconds==0);
        Background::Workers().JoinAll();RefreshEngine::ResetMetadata();
        D::Configure(root,{},{});std::filesystem::remove_all(path);
    }
    // Pet ownership is durable character-scoped evidence, not a shared
    // account-wide unlock list or an inferred unowned catalog.
    {
        namespace CI=AlterEgo::CharacterIdentity;
        namespace PO=AlterEgo::PetOwnership;
        TestSupport::ScratchDirectory fixture("ae-pets");
        const auto root=fixture.dir/"data";
        std::filesystem::create_directories(root);
        const auto path=(root/"accounts.db").string();
        CI::Ref saved;
        {
        CI::RegistryConnection db(path,Database::Connection::OpenMode::Create);
        const CI::Evidence ranger{"2020-01-01T01:02:03Z","Ranger","Human"};
        const CI::Evidence ranger2{"2020-01-02T01:02:03Z","Ranger","Human"};
        const CI::Evidence rev{"2020-01-03T01:02:03Z","Revenant","Human"};
        auto plan=CI::Commit(db,"A",0,{"Ranger","Other","Rev"},{{"Ranger",ranger},{"Other",ranger2},{"Rev",rev}});
        assert(plan&&plan->FullyResolved());
        const CI::Ref one{"A",plan->next.Current("Ranger")->id},two{"A",plan->next.Current("Other")->id},wrong{"A",plan->next.Current("Rev")->id};
        auto second=CI::Commit(db,"B",0,{"Ranger"},{{"Ranger",ranger}});
        assert(second&&second->FullyResolved());
        const CI::Ref foreign{"B",second->next.Current("Ranger")->id};
        assert(PO::SetManual(db,one,4,PO::Manual::NotOwned));
        assert(PO::SetManual(db,one,5,PO::Manual::Owned));
        assert(PO::Observe(db,one,{4,6}));
        assert(!PO::Observe(db,wrong,{4})&&!PO::SetManual(db,wrong,5,PO::Manual::Owned));
        assert(!PO::SetManual(db,one,4,PO::Manual::NotOwned));
        auto projection=PO::Read(db);
        assert(PO::Get(projection.at(one),4).State()==PO::Status::Observed);
        assert(PO::Get(projection.at(one),5).State()==PO::Status::Owned);
        assert(!projection.count(two)&&!projection.count(foreign));
        assert(PO::SetManual(db,one,5,PO::Manual::Unknown));
        assert(PO::SetManual(db,one,4,PO::Manual::Owned));
        assert(PO::SetManual(db,one,4,PO::Manual::Unknown));
        auto renamed=CI::Commit(db,"A",plan->next.revision,{"Renamed","Other","Rev"},{{"Renamed",ranger},{"Other",ranger2},{"Rev",rev}});
        assert(renamed&&renamed->next.Current("Renamed")->id==one.id);
        assert(PO::Get(PO::Read(db).at(one),4).State()==PO::Status::Observed);
        assert(PO::Get(PO::Read(db).at(one),5).State()==PO::Status::Unknown);
        assert(AlterEgo::CharacterScopes::Visible(3)==AlterEgo::CharacterScopes::Visible(1));
        struct FixtureTab {
            std::string profession;int tab;bool pets_known;
            struct Pair {uint32_t terrestrial[2],aquatic[2];} pets;
        };
        const std::vector<FixtureTab> tabs={{"Ranger",1,true,{{4,0},{6,4}}},{"Ranger",2,true,{{8,0},{0,0}}},
            {"Ranger",3,false,{{99,0},{0,0}}},{"Revenant",4,true,{{77,0},{0,0}}}};
        assert(PO::Selected(tabs)==std::set<uint32_t>({4,6,8}));
        assert(PO::Selected(tabs,1)==std::set<uint32_t>({4,6}));
        const auto membership=PO::BuildMemberships(tabs);
        assert(membership.size()==3&&membership.at(4).size()==2);
        assert(membership.at(4)[0].tab==1&&!membership.at(4)[0].aquatic&&membership.at(4)[0].slot==1);
        assert(membership.at(4)[1].aquatic&&membership.at(4)[1].slot==2);
        assert(!membership.count(99)&&!membership.count(77));
        // A verified current build is itself observed evidence, even before
        // a successful registry write; history/manual state is not overwritten.
        const PO::Collection prior={{4,{false,PO::Manual::NotOwned}},{6,{false,PO::Manual::Owned}},{9,{true,PO::Manual::Unknown}}};
        const auto effective=PO::WithVerifiedMembership(prior,membership);
        assert(PO::Get(effective,4).State()==PO::Status::Observed);
        assert(PO::Get(effective,6).observed&&PO::Get(effective,6).State()==PO::Status::Owned);
        assert(PO::Get(effective,8).State()==PO::Status::Observed&&PO::Get(effective,9).observed);
        assert(!PO::Get(effective,99).observed&&!PO::Get(effective,77).observed);
        assert(!PO::Get(prior,4).observed&&!PO::Get(prior,8).observed);
        assert(!PO::Get(PO::WithVerifiedMembership(prior,{}),8).observed);
        PO::Counts effectiveCounts;
        for(const auto& entry:effective)effectiveCounts.Add(entry.second);
        assert(effectiveCounts.confirmed==4&&effectiveCounts.observed==4&&effectiveCounts.manualOwned==1);
        assert(PO::InTab(membership,4,1)&&!PO::InTab(membership,4,2)&&!PO::InTab(membership,4,0));
        auto reordered=tabs;std::reverse(reordered.begin(),reordered.end());
        assert(PO::TabIndex(reordered,1)==3&&PO::TabIndex(reordered,2)==2);
        assert(PO::TabIndex(reordered,3)==-1&&PO::TabIndex(reordered,4)==-1&&PO::TabIndex(reordered,0)==-1);
        using F=PO::Filter;
        const PO::Evidence both{true,PO::Manual::Owned},observed{true,PO::Manual::Unknown},
            manual{false,PO::Manual::Owned},negative{false,PO::Manual::NotOwned},unknown{};
        assert(PO::Matches(F::Observed,both,false,false)&&PO::Matches(F::ManualOwned,both,false,false));
        assert(PO::Matches(F::Confirmed,manual,false,false)&&!PO::Matches(F::Observed,manual,false,false));
        assert(PO::Matches(F::NotOwned,negative,false,false)&&PO::Matches(F::Unknown,unknown,false,false));
        assert(PO::Matches(F::Active,unknown,true,true)&&!PO::Matches(F::Active,observed,false,true));
        assert(PO::Matches(F::AnyBuild,unknown,false,true)&&!PO::Matches(F::AnyBuild,observed,false,false));
        PO::Counts counts;
        for(const auto& e:{both,observed,manual,negative,unknown})counts.Add(e);
        assert(counts.confirmed==3&&counts.observed==2&&counts.manualOwned==2&&counts.notOwned==1&&counts.unknown==1);

        saved=one;
        }
        {
            CI::RegistryConnection db(path,Database::Connection::OpenMode::Existing);
            assert(PO::Get(PO::Read(db).at(saved),4).State()==PO::Status::Observed);
            assert(PO::Get(PO::Read(db).at(saved),5).State()==PO::Status::Unknown);
        }
        std::filesystem::remove_all(root);
    }
    // Durable local character identity: rename, same-name reuse, swaps,
    // account isolation, complete observation, clean Rev 1 and rollback.
    {
        namespace CI=AlterEgo::CharacterIdentity;
        TestSupport::ScratchDirectory fixture("ae-identity");
        const auto root=fixture.dir/"data";
        std::filesystem::create_directories(root);
        const auto path=(root/"accounts.db").string();
        const CI::Evidence a{"2015-02-03T04:05:06Z","Necromancer","Asura"},
            b{"2020-01-02T03:04:05Z","Engineer","Human"},
            c{"2026-01-02T03:04:05Z","Necromancer","Asura"};
        CI::Id alice=0,bob=0;
        {
            CI::RegistryConnection db(path,Database::Connection::OpenMode::Create);
            db.Exec("INSERT INTO accounts VALUES('A','Example.1234','','[]')");
            assert(db.Scalar("PRAGMA application_id")==Storage::Rev1::AccountsApplicationId);
            assert(db.Scalar("PRAGMA user_version")==1&&db.Scalar("SELECT count(*) FROM accounts")==1);
            assert(db.Scalar("PRAGMA synchronous")==2);
            {auto mode=db.Prepare("PRAGMA journal_mode");assert(mode.Step()&&mode.Text(0)=="wal");assert(!mode.Step());}
            auto initial=CI::Commit(db,"A",0,{"Alice","Bob"},{{"Alice",a},{"Bob",b}});
            assert(initial&&*initial&&initial->changes.size()==2);
            alice=initial->next.Current("Alice")->id;bob=initial->next.Current("Bob")->id;
            {
                Database::Transaction tx(db);
                assert(CharacterOrder::Reorder(db,"A",{{"A",bob},{"A",alice}}));
                tx.Commit();
            }
            assert(CharacterOrder::ReadOrder(db).ranks.at({"A",bob})==0);
            assert(CharacterOrder::ReadOrder(db).ranks.at({"A",alice})==1);
            const auto portableRanks=CharacterOrder::DecodeRanks(CharacterOrder::EncodeRanks(CharacterOrder::ExportRanks(db)));
            assert(portableRanks.size()==2);
            {
                Database::Transaction tx(db);
                CharacterOrder::StageRanks(db,portableRanks);
                CharacterOrder::AdoptRanks(db,initial->next);
                tx.Commit();
            }
            assert(CharacterOrder::ReadOrder(db).pending.empty());
            assert(alice!=bob);
            auto unchanged=CI::Commit(db,"A",1,{"Alice","Bob"},{{"Alice",a},{"Bob",b}});
            assert(unchanged&&*unchanged&&unchanged->changes.empty()&&unchanged->next.revision==1);
            assert(CI::Read(db,"A").revision==1);
            assert(CI::Commit(db,"B",0,{"Alice"},{{"Alice",a}}));
            assert(!CI::Commit(db,"A",0,{"Bob"},{{"Bob",b}})); // obsolete revision
            auto apply=[&](const std::set<std::string>& roster,const std::vector<CI::Observation>& observed,bool confirm=false){
                auto p=CI::Commit(db,"A",CI::Read(db,"A").revision,roster,observed,confirm);
                assert(p&&*p);return *p;
            };
            auto incomplete=apply({"Alice","Bob"},{{"Alice",a}});
            assert(!incomplete.complete&&incomplete.next.revision==1&&incomplete.next.Current("Bob")->id==bob);
            auto malformed=apply({"Alice","Bob"},{{"Alice",a},{"Bob",{b.created,"Unknown",b.race}}});
            assert(!malformed.complete&&malformed.next.Current("Alice")->id==alice&&!malformed.next.Current("Bob"));
            auto collision=apply({"Alice","Bob","Other"},{{"Alice",a},{"Bob",a},{"Other",c}});
            assert(collision.complete&&!collision.next.Current("Alice")&&!collision.next.Current("Bob")&&collision.next.Current("Other"));
            auto partialSwap=apply({"Alice","Bob","Other"},{{"Alice",b}});
            assert(!partialSwap.next.Current("Alice")&&!partialSwap.next.Current("Bob")&&partialSwap.next.Current("Other"));
            auto swap=apply({"Alice","Bob","Other"},{{"Alice",b},{"Bob",a},{"Other",c}});
            assert(swap.FullyResolved()&&swap.next.Current("Bob")->id==alice&&swap.next.Current("Alice")->id==bob);
            assert(swap.next.records.at(alice).names.count("Alice"));
            auto rename=apply({"Alice","Renamed","Other"},{{"Renamed",a}});
            assert(!rename.complete&&rename.next.Current("Renamed")->id==alice&&!rename.next.Current("Bob"));
            const CI::Evidence d{"2026-01-03T03:04:05Z","Necromancer","Asura"};
            auto pending=apply({"Alice","Renamed","Other"},{{"Alice",d},{"Renamed",a},{"Other",c}});
            assert(!pending.next.Current("Alice")&&pending.next.pendingAbsence.count(bob));
            // A repeated/coalesced observation is not independent confirmation.
            auto replay=apply({"Alice","Renamed","Other"},{{"Alice",d},{"Renamed",a},{"Other",c}});
            assert(!replay.next.Current("Alice")&&replay.next.revision==pending.next.revision);
            auto reuse=apply({"Alice","Renamed","Other"},{{"Alice",d},{"Renamed",a},{"Other",c}},true);
            assert(reuse.FullyResolved()&&reuse.next.Current("Alice")->id!=bob&&!reuse.next.records.at(bob).present);
            auto retired=apply({"Alice","Renamed","Other","Old"},{{"Alice",d},{"Renamed",a},{"Other",c},{"Old",b}});
            assert(!retired.next.Current("Old")&&retired.next.Current("Renamed")->id==alice);
            assert(CI::Read(db,"B").revision==1);
            db.Exec("DELETE FROM accounts WHERE id='A'");
        }
        {
            CI::RegistryConnection db(path,Database::Connection::OpenMode::Existing);
            auto s=CI::Read(db,"A");assert(s.initialized&&s.Current("Renamed")->id==alice&&s.blocked.count("Old"));
            assert(!s.records.at(bob).present&&s.records.at(alice).names.size()==3);
            assert(CI::Read(db,"B").Current("Alice"));
            const auto d=s.Current("Alice")->evidence;
            const auto revision=s.revision;
            // Force a real transaction failure after the intermediate name
            // claims were freed; rollback restores all identity rows.
            db.Exec("CREATE TRIGGER reject_identity BEFORE UPDATE ON character_identities WHEN NEW.name='Rejected' BEGIN SELECT RAISE(ABORT,'fixture'); END");
            bool failed=false;try{(void)CI::Commit(db,"A",revision,{"Alice","Rejected","Other"},{{"Alice",d},{"Rejected",a},{"Other",c}});}catch(...){failed=true;}
            assert(failed&&CI::Read(db,"A").revision==revision&&CI::Read(db,"A").Current("Renamed")->id==alice);
            db.Exec("DROP TRIGGER reject_identity");
            auto firstEmpty=CI::Commit(db,"A",revision,{},{});
            assert(firstEmpty&&*firstEmpty&&firstEmpty->next.pendingAbsence.size()==3&&!firstEmpty->next.Current("Renamed"));
            auto empty=CI::Commit(db,"A",firstEmpty->next.revision,{},{},true);
            assert(empty&&empty->changes.size()==3&&CI::Read(db,"A").Current("Renamed")==nullptr);
            auto initialEmpty=CI::Commit(db,"empty",0,{},{});
            assert(initialEmpty&&initialEmpty->next.initialized&&CI::Read(db,"empty").initialized);
            auto sameEmpty=CI::Commit(db,"empty",0,{},{});
            assert(sameEmpty&&sameEmpty->next.revision==0);
        }
        assert(CI::Creation("2015-02-03T04:05:06.000Z")==CI::Creation(a.created));
        assert(CI::Creation("2024-02-29T00:00:00Z")&&!CI::Creation("2023-02-29T00:00:00Z"));
        assert(!CI::Creation("2015-02-03")&&!CI::Creation("2015-02-03T24:00:00Z"));
        std::filesystem::remove_all(root);
    }
    // Qualified preferences, aliases and pending portable recovery survive Rev 1 reopen.
    {
        namespace CI=AlterEgo::CharacterIdentity;
        namespace CL=AlterEgo::CharacterLoadout;
        TestSupport::ScratchDirectory fixture("ae-preferences");
        const auto root=fixture.dir/"data";
        std::filesystem::create_directories(root);
        const auto path=(root/"accounts.db").string();
        const CI::Evidence a{"2015-02-03T04:05:06Z","Necromancer","Asura"},
            b{"2020-01-02T03:04:05Z","Engineer","Human"},c{"2026-01-02T03:04:05Z","Necromancer","Asura"};
        {
            CI::RegistryConnection db(path,Database::Connection::OpenMode::Create);
            db.Exec(R"SQL(
INSERT INTO accounts VALUES('A','Account.1234','','[]');
INSERT INTO character_identity_state VALUES('A',7,2);
INSERT INTO character_identities VALUES('A',1,'2015-02-03T04:05:06Z','Necromancer','Asura','Alice',1,7);
INSERT INTO character_identity_names VALUES('A',1,'Alice'),('A',1,'Former Alice');
)SQL");
            const auto migrated=CI::Read(db,"A");
            assert(migrated.revision==7&&migrated.Current("Alice")->id==1&&migrated.Current("Alice")->bindingRevision==7);
            assert(migrated.Current("Alice")->names.count("Former Alice"));
            const CI::Ref alice{"A",1};
            const CL::Choice explicitChoice{CL::Mode::Explicit,"loadout-a"},none{CL::Mode::None,{}};
            const CL::PortableChoice legacy{"A","Former Alice",{},none};
            const CL::PortableChoice portable{"A","Old name",a,explicitChoice};
            assert(CL::DecodePortable(CL::EncodePortable({legacy,portable})).size()==2);
            {
                Database::Transaction tx(db);
                CL::Stage(db,{legacy,portable});CL::AdoptPortable(db,migrated);tx.Commit();
            }
            assert(CL::ReadProjection(db).Get(alice)==explicitChoice);
            assert(CL::ReadProjection(db).pending.count(legacy));
            auto renamed=CI::Commit(db,"A",7,{"Renamed"},{{"Renamed",a}});
            assert(renamed&&renamed->next.Current("Renamed")->id==alice.id);
            assert(CL::ReadProjection(db).Get(alice)==explicitChoice);
            {
                Database::Transaction tx(db);
                assert(CL::Recover(db,renamed->next,alice,legacy));
                tx.Commit();
            }
            assert(CL::ReadProjection(db).Get(alice)==none);
            // A failed transaction cannot consume a pending choice or
            // overwrite the committed assignment.
            const CL::PortableChoice conflict{"A","Renamed",a,explicitChoice};
            {
                Database::Transaction tx(db);CL::Stage(db,{conflict});CL::AdoptPortable(db,renamed->next);tx.Commit();
            }
            assert(CL::ReadProjection(db).pending.count(conflict));
            {
                Database::Transaction tx(db);
                assert(CL::Recover(db,renamed->next,alice,conflict));
                // deliberate rollback
            }
            assert(CL::ReadProjection(db).Get(alice)==none&&CL::ReadProjection(db).pending.count(conflict));
            auto add=CI::Commit(db,"A",renamed->next.revision,{"Renamed","Alice"},{{"Renamed",a},{"Alice",b}});
            assert(add&&add->next.Current("Alice")->id!=alice.id);
            assert(CL::ReadProjection(db).Get({"A",add->next.Current("Alice")->id}).mode==CL::Mode::Automatic);
            assert(CI::Commit(db,"B",0,{"Renamed"},{{"Renamed",a}}));
            assert(CL::ReadProjection(db).Get({"B",1}).mode==CL::Mode::Automatic);
            const auto exported=CL::ExportPortable(db);
            assert(exported.count({"A","Renamed",a,none})&&exported.count(conflict));
            // Replaying a consumed legacy migration never restores the old choice.
            {
                Database::Transaction tx(db);CL::Stage(db,{legacy,portable});tx.Commit();
            }
            assert(!CL::ReadProjection(db).pending.count(legacy));
            assert(CL::ReadProjection(db).Get(alice)==none);
            db.Exec("DELETE FROM accounts WHERE id='A'");
        }
        {
            CI::RegistryConnection db(path,Database::Connection::OpenMode::Existing);
            assert(CL::ReadProjection(db).Get({"A",1}).mode==CL::Mode::None);
        }
        // Three-way swap and bounded history must preserve stable IDs.
        CI::State initial;initial.account="A";
        auto first=CI::Reconcile(initial,{"Alice","Bob","Charlie"},{{"Alice",a},{"Bob",b},{"Charlie",c}});
        assert(first.FullyResolved());
        auto swapped=CI::Reconcile(first.next,{"Alice","Bob","Charlie"},{{"Alice",c},{"Bob",a},{"Charlie",b}});
        assert(swapped.FullyResolved()&&swapped.next.Current("Bob")->id==first.next.Current("Alice")->id&&
            swapped.next.Current("Charlie")->id==first.next.Current("Bob")->id&&swapped.next.Current("Alice")->id==first.next.Current("Charlie")->id);
        CI::State full;full.account="A";full.initialized=true;full.revision=1;full.nextId=CI::MaxRecords+1;
        for(size_t i=1;i<=CI::MaxRecords;++i){
            const auto id=static_cast<CI::Id>(i);
            const auto name="Historical "+std::to_string(i);
            CI::Evidence evidence{std::to_string(2000+i)+"-01-01T00:00:00Z","Guardian","Human"};
            full.records.emplace(id,CI::Record{id,evidence,name,i==1,{name},1});
        }
        auto& active=full.records.at(1);
        for(size_t i=1;i<CI::MaxAliases;++i)active.names.insert("Alias "+std::to_string(i));
        assert(CI::Valid(full));
        auto bounded=CI::Reconcile(full,{"New","Renamed"},{{"New",a},{"Renamed",active.evidence}});
        assert(bounded&&bounded.next.Current("Renamed")->id==1&&!bounded.next.Current("New")&&bounded.next.records.at(1).names.size()==CI::MaxAliases);
        std::filesystem::remove_all(root);
    }
    // Populated ambiguity and pending absence survive a clean Rev 1 reopen.
    // No retired/ambiguous fingerprint can inherit a preference.
    {
        namespace CI=AlterEgo::CharacterIdentity;
        TestSupport::ScratchDirectory fixture("ae-ambiguity-reopen");
        const auto root=fixture.dir/"data";
        std::filesystem::create_directories(root);const auto path=(root/"accounts.db").string();
        {
            CI::RegistryConnection db(path,Database::Connection::OpenMode::Create);
            db.Exec(R"SQL(
INSERT INTO character_identity_state VALUES('A',9,4);
INSERT INTO character_identities VALUES
('A',1,'2020-01-02T03:04:05Z','Warrior','Human','Alice',1,9),
('A',2,'2020-01-02T03:04:05Z','Warrior','Human','Bob',0,9),
('A',3,'2021-01-02T03:04:05Z','Engineer','Asura','Other',1,9);
INSERT INTO character_identity_names VALUES('A',1,'Alice'),('A',2,'Bob'),('A',3,'Other');
INSERT INTO character_identity_blocked VALUES('A','Alice');
INSERT INTO character_identity_pending VALUES('A',1);
)SQL");
        }
        {
            CI::RegistryConnection db(path,Database::Connection::OpenMode::Existing);const auto state=CI::Read(db,"A");
            assert(state.revision==9&&state.records.size()==3&&state.pendingAbsence.count(1));
            assert(!state.Current("Alice")&&state.Current("Other")->bindingRevision==9);
            assert(state.records.at(1).evidence==state.records.at(2).evidence);
            const auto next=CI::Commit(db,"A",9,{"Alice","Other"},
                {{"Alice",state.records.at(1).evidence},{"Other",state.records.at(3).evidence}});
            assert(next&&*next&&!next->next.Current("Alice")&&next->next.Current("Other"));
            assert(db.Scalar("PRAGMA user_version")==Storage::kAccountRegistrySchemaVersion);
        }
        std::filesystem::remove_all(root);
    }
    // Exact opening rejects experimental, wrong-owner, newer and blank
    // registries in both Create and Existing modes without changing bytes.
    {
        namespace CI=AlterEgo::CharacterIdentity;
        TestSupport::ScratchDirectory fixture("ae-registry-reject");
        const auto root=fixture.dir/"data";
        std::filesystem::create_directories(root);
        const auto bytes=[](const std::filesystem::path& p){
            std::ifstream f(p,std::ios::binary);
            return std::string(std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>());
        };
        for(const auto& pair:std::vector<std::pair<int,int>>{{0x41454143,1},{0x41454143,8},{0x4145314c,1},{0x41453141,2},{0,0}}){
            const auto path=root/(std::to_string(pair.first)+"-"+std::to_string(pair.second)+".db");
            {
                Database::Connection db(path.u8string(),Database::Connection::OpenMode::Create);
                db.Exec("CREATE TABLE marker(value TEXT);INSERT INTO marker VALUES('retain')");
                db.Exec(("PRAGMA application_id="+std::to_string(pair.first)).c_str());
                db.Exec(("PRAGMA user_version="+std::to_string(pair.second)).c_str());
            }
            const auto before=bytes(path);
            for(auto mode:{Database::Connection::OpenMode::Create,Database::Connection::OpenMode::Existing}){
                bool rejected=false;
                try{CI::RegistryConnection db(path.u8string(),mode);}catch(const Database::Error&){rejected=true;}
                assert(rejected&&bytes(path)==before);
                assert(!std::filesystem::exists(path.u8string()+"-wal"));
            }
        }
        const auto blank=root/"blank.db";
        {std::ofstream f(blank,std::ios::binary);}
        bool rejected=false;try{CI::RegistryConnection db(blank.u8string(),Database::Connection::OpenMode::Create);}catch(const Database::Error&){rejected=true;}
        assert(rejected&&std::filesystem::file_size(blank)==0);
        // Independent WAL reader retains its old snapshot while a writer
        // commits; rollback cannot leak into a reopened registry.
        const auto fresh=(root/"fresh.db").u8string();
        {
            CI::RegistryConnection writer(fresh,Database::Connection::OpenMode::Create);
            CI::RegistryConnection reader(fresh,Database::Connection::OpenMode::ReadOnly);
            reader.Exec("BEGIN");
            assert(reader.Scalar("SELECT count(*) FROM accounts")==0);
            {Database::Transaction tx(writer);writer.Exec("INSERT INTO accounts VALUES('A','Account.1234','','[]')");tx.Commit();}
            assert(reader.Scalar("SELECT count(*) FROM accounts")==0);
            reader.Exec("COMMIT");
            assert(reader.Scalar("SELECT count(*) FROM accounts")==1);
            {Database::Transaction tx(writer);writer.Exec("DELETE FROM accounts");}
            assert(reader.Scalar("SELECT count(*) FROM accounts")==1);
        }
        {CI::RegistryConnection db(fresh,Database::Connection::OpenMode::Existing);assert(db.Scalar("SELECT count(*) FROM accounts")==1);db.Verify();}
        std::filesystem::remove_all(root);
    }
    // Five-way cycle with partial evidence, complete recovery and repeated
    // rename-back. Old request fences remain obsolete across the cycle.
    {
        namespace CI=AlterEgo::CharacterIdentity;
        CI::State initial;initial.account="A";
        const std::vector<std::string> names{"Alice","Bob","Charlie","Delta","Echo"};
        std::set<std::string> roster(names.begin(),names.end());
        std::vector<CI::Observation> original,cycle;
        for(size_t i=0;i<names.size();++i)
            original.push_back({names[i],{"202"+std::to_string(i)+"-01-02T03:04:05Z","Warrior","Human"}});
        for(size_t i=0;i<names.size();++i)cycle.push_back({names[(i+1)%names.size()],original[i].evidence});
        const auto first=CI::Reconcile(initial,roster,original);assert(first.FullyResolved());
        auto incomplete=cycle;incomplete.pop_back();
        const auto uncertain=CI::Reconcile(first.next,roster,incomplete);
        assert(uncertain&&!uncertain.FullyResolved()&&CI::CurrentBindings(uncertain.next).empty());
        const auto resolved=CI::Reconcile(uncertain.next,roster,cycle);assert(resolved.FullyResolved());
        for(size_t i=0;i<names.size();++i){
            const auto before=CI::Capture(first.next,names[i],1);
            assert(before&&resolved.next.Current(cycle[i].name)->id==before->binding.id&&!CI::Matches(resolved.next,*before,1));
        }
        const auto returned=CI::Reconcile(resolved.next,roster,original);assert(returned.FullyResolved());
        for(const auto& name:names){
            const auto before=CI::Capture(first.next,name,1);
            assert(before&&returned.next.Current(name)->id==before->binding.id&&!CI::Matches(returned.next,*before,1));
        }
    }
    // Address fences and interrupted cache adoption use independent durable revisions.
    {
        namespace CI=AlterEgo::CharacterIdentity;
        const CI::Evidence a{"2015-02-03T04:05:06Z","Necromancer","Asura"},
            b{"2020-01-02T03:04:05Z","Engineer","Human"};
        CI::State initial;initial.account="A";
        auto first=CI::Reconcile(initial,{"Alice","Bob"},{{"Alice",a},{"Bob",b}});
        assert(first.FullyResolved());
        const auto alice=CI::Capture(first.next,"Alice",10),bob=CI::Capture(first.next,"Bob",10);
        assert(alice&&bob&&CI::Matches(first.next,*alice,10)&&!CI::Matches(first.next,*alice,11));
        assert(CI::AdmittedBinding(CI::CurrentBindings(first.next),"Alice",alice->binding));
        assert(!CI::AdmittedBinding({},"Alice",alice->binding));
        const auto malformed=CI::Reconcile(first.next,{"Alice","Bob"},{{"Alice",{}}});
        assert(malformed&&!malformed.next.Current("Alice")&&malformed.next.Current("Bob"));
        assert(!CI::Matches(malformed.next,*alice,10)&&CI::Matches(malformed.next,*bob,10));
        auto rename=CI::Reconcile(first.next,{"Renamed","Bob"},{{"Renamed",a}});
        assert(rename&&rename.next.Current("Renamed")&&!CI::Matches(rename.next,*alice,10)&&CI::Matches(rename.next,*bob,10));
        // Mumble may report the new gameplay name long before authenticated
        // roster propagation. No active coverage while unresolved, but the
        // verified same identity resumes its existing login after adoption.
        {
            namespace CA=AlterEgo::CharacterActivity;
            CA::Tracker live;live.FenceBindings("A",CI::CurrentBindings(first.next));
            live.ObserveBound(alice,42,true,20);
            live.ObserveBound(std::nullopt,42,true,25);
            assert(live.ActiveKey()==CA::Key{}&&live.LastSeen({"A","Alice"})==20);
            live.ObserveBound(std::nullopt,42,true,100);
            live.FenceBindings("A",CI::CurrentBindings(rename.next));
            live.ObserveBound(CI::Capture(rename.next,"Renamed",10),42,true,120);
            assert(live.ActiveKey()==CA::Key("A","Renamed")&&live.LastLogin({"A","Renamed"})==20);
            assert(live.LastSeen({"A","Renamed"})==120&&live.LastSeen({"A","Alice"})==0);
            live.ObserveBound(std::nullopt,42,true,121);
            live.ObserveBound(std::nullopt,0,false,122);
            live.ObserveBound(std::nullopt,0,false,135);
            live.ObserveBound(CI::Capture(rename.next,"Renamed",10),42,true,136);
            assert(live.LastLogin({"A","Renamed"})==136);
            live.ObserveBound(std::nullopt,42,true,140);
            live.ObserveBound(CI::Capture(rename.next,"Bob",10),99,true,141);
            assert(live.LastLogin({"A","Bob"})==141&&live.LastLogin({"A","Renamed"})==136);
        }
        CI::Selection selected{alice->Reference(),alice->binding.evidence,alice->name,false};
        const auto renamedAddress=CI::Capture(rename.next,"Renamed",10);
        assert(renamedAddress&&selected.Accept(*renamedAddress)&&selected.name=="Renamed");
        const auto source=CI::CaptureProvenance(*alice);
        assert(source.name=="Alice"&&source.Matches(*renamedAddress)&&!source.Matches(*bob));
        auto otherAccount=*renamedAddress;otherAccount.account="B";assert(!source.Matches(otherAccount));
        const auto sourceRoundTrip=CI::DecodeProvenance(CI::EncodeProvenance(source));
        assert(sourceRoundTrip&&*sourceRoundTrip==source);
        const auto notices=CI::VerifiedRenames(first.next,rename.next);
        assert(notices.size()==1&&notices[0].ref==alice->Reference()&&notices[0].before=="Alice"&&notices[0].after=="Renamed");
        assert(CI::VerifiedRenames(rename.next,rename.next).empty());
        assert(CI::VerifiedRenames(initial,first.next).empty());
        assert(Storage::PortraitStem(alice->name)=="Alice");
        assert(Storage::PortraitStem(renamedAddress->name)=="Renamed");
        assert(Storage::PortraitStem("Nul Sul")=="Nul Sul");
        assert(Storage::PortraitStem("Éowyn")=="Éowyn");
        assert(Storage::PortraitStem("Bob")==Storage::PortraitStem(bob->name));
        for(const auto* unsafe:{"","..","../escape","a\\b","C:foo","a:b","a?b","a*b","a|b","a<b","a>b","a\"b","CON","NUL.txt","Com1","LPT9.png","trail.","trail "})
            assert(Storage::PortraitStem(unsafe).empty());
        assert(Storage::PortraitStem(std::string("a\0b",3)).empty());
        assert(selected.Matches(*renamedAddress)&&!selected.Matches(*bob));
        assert(!CI::SameAddress(*alice,*renamedAddress));
        const auto portable=CI::EncodeSelection(selected,true);
        assert(!portable.contains("local_id"));
        const auto imported=CI::DecodeSelection(portable);
        assert(imported&&!imported->ref.Valid()&&imported->evidence==a);
        auto back=CI::Reconcile(rename.next,{"Alice","Bob"},{{"Alice",a}});
        assert(back&&back.next.Current("Alice")->id==alice->binding.id&&!CI::Matches(back.next,*alice,10)&&CI::Matches(back.next,*bob,10));
        const auto changed=CI::ChangedAddresses(CI::CurrentBindings(first.next),CI::CurrentBindings(back.next));
        assert(changed==std::set<std::string>{"Alice"});
        TestSupport::ScratchDirectory fixture("ae-identity-cache");
        const auto root=fixture.dir/"data";
        std::filesystem::create_directories(root);
        const auto path=(root/"cache.db").string();
        {
            Cache::AccountCacheConnection db(path,Database::Connection::OpenMode::Create);
            db.Exec("INSERT INTO character_rows(character_id,account_name,name,created,profession,race,core_verified) VALUES(1,'A','Alice','2015-02-03T04:05:06Z','Necromancer','Asura',10),(2,'B','Alice','2020-01-02T03:04:05Z','Engineer','Human',10);");
            db.Exec("INSERT INTO native_roster_state VALUES('A',10); INSERT INTO native_rosters VALUES('A','Alice'),('A','Unretrieved');");
            const auto historical=CI::ReadHistoricalCore(db,"A");
            assert(historical.names.size()==2&&historical.names.count("Unretrieved")&&historical.observations.size()==1);
            assert(historical.observations.front().evidence==a);
            db.Exec("INSERT INTO native_inventory_scopes VALUES('A','Bags','Alice','Ready',10,10),('A','Bank','','Ready',10,10),('B','Bags','Alice','Ready',10,10);");
            auto adopted=CI::AdoptCache(db,first.next);
            assert(adopted&&adopted->count("Alice")&&db.Scalar("SELECT count(*) FROM character_rows WHERE account_name='A'")==0);
            assert(db.Scalar("SELECT count(*) FROM native_inventory_scopes")==2);
            db.Exec("INSERT INTO character_rows(character_id,account_name,name) VALUES(3,'A','Alice'),(4,'A','Bob');");
            db.Exec("INSERT INTO native_inventory_scopes VALUES('A','Bags','Alice','Ready',20,20),('A','Equipment','Bob','Ready',20,20);");
            db.Exec("CREATE TRIGGER fail_adoption BEFORE DELETE ON character_rows WHEN OLD.name='Alice' BEGIN SELECT RAISE(ABORT,'fixture'); END");
            bool failed=false;try{(void)CI::AdoptCache(db,rename.next);}catch(...){failed=true;}
            assert(failed&&db.Scalar("SELECT count(*) FROM character_rows WHERE account_name='A'")==2);
            assert(db.Scalar("SELECT revision FROM cache_character_identity_state WHERE account='A'")==first.next.revision);
            db.Exec("DROP TRIGGER fail_adoption");
        }
        {
            Cache::AccountCacheConnection db(path,Database::Connection::OpenMode::Existing);
            // Skip the intermediate mapping entirely, simulating an interrupted
            // adoption followed by a second rename. Durable per-binding revisions
            // still detect the cycle and preserve Bob's unrelated data.
            auto recovered=CI::AdoptCache(db,back.next);
            assert(recovered&&*recovered==std::set<std::string>{"Alice"});
            assert(db.Scalar("SELECT count(*) FROM character_rows WHERE account_name='A' AND name='Bob'")==1);
            assert(db.Scalar("SELECT count(*) FROM native_inventory_scopes WHERE account='A' AND scope='Equipment'")==1);
            auto replay=CI::AdoptCache(db,back.next);assert(replay&&replay->empty());
            assert(!CI::AdoptCache(db,first.next));
            assert(db.Scalar("SELECT count(*) FROM character_rows WHERE account_name='B'")==1);
        }
        std::filesystem::remove_all(root);
    }
    // Live adoption: durable roster commit, interrupted cache publication,
    // unchanged revision, stale activity ticket and account-wide isolation.
    {
        namespace CI=AlterEgo::CharacterIdentity;
        namespace CA=AlterEgo::CharacterActivity;
        const CI::Evidence a{"2015-02-03T04:05:06Z","Necromancer","Asura"},
            b{"2020-01-02T03:04:05Z","Engineer","Human"};
        TestSupport::ScratchDirectory fixture("ae-identity-live");
        const auto root=fixture.dir/"data";
        std::filesystem::create_directories(root);
        const auto accounts=(root/"accounts.db").string(),cache=(root/"cache.db").string();
        CI::State oldState,newState;
        CA::Tracker activity;
        CA::Ticket stale;
        CI::DiscoveryGate discovery;
        assert(discovery.Admit("New",false,100));
        assert(!discovery.Admit("New",false,219)&&discovery.Admit("New",false,220));
        assert(!discovery.Admit("New",false,819)&&discovery.Admit("New",false,820));
        assert(!discovery.Admit("New",false,2000));
        assert(!discovery.Admit("New",true,2001));
        assert(discovery.Admit("New",false,2002));
        assert(!discovery.Admit("Different",false,2003)&&discovery.Admit("Different",false,2032));
        {
            CI::RegistryConnection db(accounts,Database::Connection::OpenMode::Create);
            auto initial=CI::Commit(db,"A",0,{"Alice","Bob"},{{"Alice",a},{"Bob",b}},false,
                CI::RosterEvidence{{"Alice","Bob"},10,11});
            assert(initial&&initial->FullyResolved());oldState=initial->next;
            auto unchanged=CI::Commit(db,"A",oldState.revision,{"Alice","Bob"},{},false,
                CI::RosterEvidence{{"Alice","Bob"},20,21});
            assert(unchanged&&unchanged->next.revision==oldState.revision);
            assert(CI::ReadVerifiedRoster(db,"A")->success==21);
            const auto proof=CI::ReadVerifiedRoster(db,"A");
            assert(CI::RosterMatches(proof,proof->names,21));
            assert(!CI::RosterMatches(proof,proof->names,20));
            assert(!CI::RosterMatches(proof,std::set<std::string>{"Wrong"},21));
            assert(!CI::RosterMatches(std::nullopt,proof->names,21));
            assert(!CI::RosterMatches(proof,std::nullopt,21));
            assert(!CI::Commit(db,"A",oldState.revision,{"Alice","Bob"},{},false,
                CI::RosterEvidence{{"Alice","Bob"},10,11}));
            Cache::AccountCacheConnection cached(cache,Database::Connection::OpenMode::Create);
            assert(CI::AdoptCache(cached,oldState,CI::ReadVerifiedRoster(db,"A")));
            cached.Exec("INSERT INTO native_inventory_scopes VALUES('A','Bags','Alice','Ready',22,22),('A','Bank','','Ready',22,22),('A','Equipment','Bob','Ready',22,22);");
            activity.FenceBindings("A",CI::CurrentBindings(oldState));
            activity.ObserveBound(CI::Capture(oldState,"Alice",1),42,true,21);
            stale=activity.Begin({"A","Alice"},"Bags",22);
            auto bobTicket=activity.Begin({"A","Bob"},"Equipment",22);
            activity.Success({"A","Bob"},"Equipment",bobTicket,23);
            auto renamed=CI::Commit(db,"A",oldState.revision,{"Renamed","Bob"},{{"Renamed",a}},false,
                CI::RosterEvidence{{"Renamed","Bob"},30,31});
            assert(renamed&&renamed->next.Current("Renamed")->id==oldState.Current("Alice")->id);
            newState=renamed->next;
            cached.Exec("CREATE TRIGGER fail_roster BEFORE INSERT ON native_rosters WHEN NEW.character='Renamed' BEGIN SELECT RAISE(ABORT,'fixture'); END");
            bool failed=false;try{(void)CI::AdoptCache(cached,newState,CI::ReadVerifiedRoster(db,"A"));}catch(...){failed=true;}
            assert(failed&&NativeInventory::ReadRoster(cached,"A")->count("Alice"));
            assert(cached.Scalar("SELECT count(*) FROM native_inventory_scopes WHERE scope='Bags'")==1);
            cached.Exec("DROP TRIGGER fail_roster");
        }
        {
            CI::RegistryConnection db(accounts,Database::Connection::OpenMode::Existing);
            Cache::AccountCacheConnection cached(cache,Database::Connection::OpenMode::Existing);
            const auto recovered=CI::AdoptCache(cached,CI::Read(db,"A"),CI::ReadVerifiedRoster(db,"A"));
            assert(recovered&&recovered->count("Alice")&&recovered->count("Renamed"));
            assert(NativeInventory::ReadRoster(cached,"A")==std::optional<std::set<std::string>>(std::set<std::string>{"Bob","Renamed"}));
            assert(cached.Scalar("SELECT fetched_at FROM native_roster_state WHERE account='A'")==31);
            assert(cached.Scalar("SELECT count(*) FROM native_inventory_scopes WHERE scope IN ('Bank','Equipment')")==2);
            assert(cached.Scalar("SELECT count(*) FROM native_inventory_scopes WHERE scope='Bags'")==0);
            assert(CI::AdoptCache(cached,newState,CI::ReadVerifiedRoster(db,"A"))->empty());
            activity.FenceBindings("A",CI::CurrentBindings(newState));
            assert(activity.LastLogin({"A","Renamed"})==21);
            assert(activity.LastLogin({"A","Alice"})==0);
            assert(activity.ActiveKey()==CA::Key("A","Renamed"));
            activity.ObserveBound(CI::Capture(oldState,"Alice",1),99,true,32);
            assert(activity.LastSeen({"A","Alice"})==0);
            activity.Success({"A","Alice"},"Bags",stale,40);
            const auto saved=activity.Capture();CA::Tracker restored;restored.Restore(saved);
            restored.FenceBindings("A",CI::CurrentBindings(newState));
            assert(restored.Inspect({"A","Alice"},"Bags",0,40).attempt==0);
            assert(restored.Inspect({"A","Bob"},"Equipment",23,40).success==23);
            assert(!CI::Matches(newState,*CI::Capture(oldState,"Alice",1),1));
            assert(restored.LastLogin({"A","Renamed"})==21);
            // Ambiguous/unlinked bindings retain history but never expose it
            // through an old address. Reattaching the same ID restores it.
            restored.FenceBindings("A",{});
            assert(restored.LastLogin({"A","Renamed"})==0);
            CA::Tracker detached;detached.Restore(restored.Capture());
            detached.FenceBindings("A",CI::CurrentBindings(newState));
            assert(detached.LastLogin({"A","Renamed"})==21);
            auto replacement=CI::CurrentBindings(newState);
            replacement["Renamed"].id=12345;replacement["Renamed"].revision++;
            replacement["Renamed"].evidence.created="2026-01-02T03:04:05Z";
            detached.FenceBindings("A",replacement);
            assert(detached.LastLogin({"A","Renamed"})==0);
            assert(detached.LastSeen({"A","Renamed"})==0);
            assert(detached.SpecMatches({"A","Renamed"},999));
            assert(detached.HistoricalLogins().at({"A","Renamed"})==21);
            detached.ObserveBound(CI::Address{"A","Renamed",replacement.at("Renamed"),1},99,true,200);
            const auto portable=CA::DecodePortableLogins(CA::EncodePortableLogins(detached.PortableHistory()));
            assert(portable.at({{"A","Renamed"},a})==21);
            assert(portable.at({{"A","Renamed"},replacement.at("Renamed").evidence})==200);
            CA::Tracker imported;imported.StagePortableHistory(portable);
            CA::Tracker pending;pending.Restore(imported.Capture());
            pending.FenceBindings("A",CI::CurrentBindings(newState));
            pending.AdoptPortableHistory(newState);
            assert(pending.LastLogin({"A","Renamed"})==21&&pending.LastSeen({"A","Renamed"})==0);
            assert(pending.ActiveKey()==CA::Key{});
            assert(!pending.Fresh({"A","Renamed"},"Bags",0,500));
            assert(pending.PortableHistory().count({{"A","Renamed"},replacement.at("Renamed").evidence}));
            CA::Tracker invalid;auto malformed=activity.Capture();
            malformed.rows.begin()->second.lastSeen=-1;
            bool rejected=false;try{invalid.Restore(std::move(malformed));}catch(...){rejected=true;}
            assert(rejected&&invalid.LastLogin({"A","Renamed"})==0);
        }
        std::filesystem::remove_all(root);
    }
    // Durable and disposable activity evidence must never cross a generation.
    {
        namespace CA=AlterEgo::CharacterActivity;
        namespace CI=AlterEgo::CharacterIdentity;
        TestSupport::ScratchDirectory activityScratch("ae-typed-activity");
        const auto& activityRoot=activityScratch.dir;
        const Storage::Paths paths(activityRoot.u8string());
        std::filesystem::create_directories(paths.ConfigDirectory());
        std::filesystem::create_directories(paths.CacheDirectory());
        const CA::Key key{"A","Hero"},account{"A",{}};
        const CI::Evidence e{"2021-02-03T04:05:06Z","Warrior","Human"};
        const CI::Binding binding{1,e,1};
        CA::Tracker tracker;tracker.FenceBindings("A",{{"Hero",binding}});
        tracker.ObserveBound(CI::Address{"A","Hero",binding,1},34,true,1000);
        assert(!tracker.InactiveLiveSession(key,binding));
        tracker.Finish(1010);
        assert(tracker.InactiveLiveSession(key,binding)==1000);
        assert(!tracker.Fresh(key,"Bags",1000,1011)); // API-only coverage unchanged
        auto different=binding;different.revision++;
        assert(!tracker.InactiveLiveSession(key,different));
        auto ticket=tracker.Begin(key,"Bags",1610);
        tracker.Success(key,"Bags",ticket,1611);
        auto bank=tracker.Begin(account,"Bank",1610);
        tracker.Success(account,"Bank",bank,1611);
        tracker.RetainUnresolvedLogin({{},"Old Hero"},100);
        tracker.StagePortableHistory({{{{"B","Other"},e},200}});
        auto captured=tracker.Capture();const auto rev=tracker.Revision();
        {
            CI::RegistryConnection durable(paths.Accounts().u8string(),Database::Connection::OpenMode::Create);
            Cache::AccountCacheConnection disposable(paths.AccountCache().u8string(),Database::Connection::OpenMode::Create);
            const auto generation=CA::WriteDurable(durable,captured);
            CA::WritePrivate(disposable,generation,captured);
            auto restored=CA::ReadDurable(durable);
            assert(CA::ReadPrivate(disposable,restored));
            CA::Tracker full;full.Restore(std::move(restored.data));
            assert(full.Fresh(key,"Bags",1611,2000)&&full.Fresh(account,"Bank",1611,2000));
            assert(full.ActiveKey()==CA::Key{}&&full.LastLogin(key)==1000);
            assert(full.PortableHistory().at({{{},"Old Hero"},{}})==100);
            assert(full.PortableHistory().at({{"B","Other"},e})==200);
            tracker.ImportLogin(key,1700);
            tracker.Saved(rev);assert(tracker.DirtyState());
            auto newer=tracker.Capture();
            const auto next=CA::WriteDurable(durable,newer);
            assert(next!=generation);
            auto interrupted=CA::ReadDurable(durable);
            assert(!CA::ReadPrivate(disposable,interrupted));
            CA::Tracker partial;partial.Restore(std::move(interrupted.data));
            assert(partial.LastLogin(key)==1700&&partial.LastSeen(key)==1010);
            assert(!partial.Fresh(key,"Bags",1611,2000)&&partial.Due(key,"Bags",1611,0,2000));
            assert(!partial.Fresh(account,"Bank",1611,2000));
            CA::WritePrivate(disposable,next,newer);
            disposable.Exec("UPDATE activity_scopes SET binding_revision=2 WHERE character='Hero'");
            auto mismatched=CA::ReadDurable(durable);
            assert(CA::ReadPrivate(disposable,mismatched));
            CA::Tracker fenced;fenced.Restore(std::move(mismatched.data));
            assert(!fenced.Fresh(key,"Bags",1611,2000)&&fenced.Fresh(account,"Bank",1611,2000));
            // A failed durable transaction must not publish a new generation.
            durable.Exec("CREATE TEMP TRIGGER reject_activity BEFORE INSERT ON activity_history BEGIN SELECT RAISE(ABORT,'injected failure'); END;");
            bool failed=false;
            try{CA::WriteDurable(durable,newer);}catch(...){failed=true;}
            assert(failed&&CA::ReadDurable(durable).generation==next);
            durable.Exec("DROP TRIGGER reject_activity");
            CA::WritePrivate(disposable,next,newer);
            auto beforeRename=CA::ReadDurable(durable);
            assert(CA::ReadPrivate(disposable,beforeRename));
            CA::Tracker history;history.Restore(std::move(beforeRename.data));
            history.FenceBindings("A",{{"Renamed",CI::Binding{1,e,2}}});
            const CA::Key renamed{"A","Renamed"};
            auto renameSnapshot=history.Capture();
            auto renameGeneration=CA::WriteDurable(durable,renameSnapshot);
            CA::WritePrivate(disposable,renameGeneration,renameSnapshot);
            auto renamedDisk=CA::ReadDurable(durable);
            assert(CA::ReadPrivate(disposable,renamedDisk));
            history.Restore(std::move(renamedDisk.data));
            assert(history.LastLogin(renamed)==1700&&history.LastSeen(renamed)==1010);
            assert(!history.Fresh(renamed,"Bags",1611,2000)&&history.Fresh(account,"Bank",1611,2000));
            history.FenceBindings("A",{});
            const auto detachedSnapshot=history.Capture();
            const auto detachedGeneration=CA::WriteDurable(durable,detachedSnapshot);
            CA::WritePrivate(disposable,detachedGeneration,detachedSnapshot);
            auto detachedDisk=CA::ReadDurable(durable);
            assert(detachedDisk.data.detached.count(CI::Ref{"A",1})==1);
            assert(CA::ReadPrivate(disposable,detachedDisk));
            history.Restore(std::move(detachedDisk.data));
            assert(history.PortableHistory().at({renamed,e})==1700);
            history.FenceBindings("A",{{"Renamed",CI::Binding{1,e,3}}});
            assert(history.LastLogin(renamed)==1700&&!history.Fresh(renamed,"Bags",1611,2000));
            CI::State initial;initial.account="B";
            const auto plan=CI::Reconcile(initial,{"Other"},{{"Other",e}});
            assert(plan.FullyResolved());
            history.FenceBindings("B",CI::CurrentBindings(plan.next));
            history.AdoptPortableHistory(plan.next);
            auto adopted=history.Capture();
            assert(adopted.pending.empty());
            const auto adoptedGeneration=CA::WriteDurable(durable,adopted);
            CA::WritePrivate(disposable,adoptedGeneration,adopted);
            auto adoptedDisk=CA::ReadDurable(durable);
            assert(CA::ReadPrivate(disposable,adoptedDisk));
            history.Restore(std::move(adoptedDisk.data));
            assert(history.LastLogin({"B","Other"})==200&&history.LastSeen({"B","Other"})==0);
            // Restore the original fixture for independent missing/damaged owner tests.
            CA::WritePrivate(disposable,CA::WriteDurable(durable,newer),newer);
        }
        bool matched=false;
        auto recovered=CA::RestoreFromDisk(activityRoot.u8string(),&matched);
        assert(matched&&recovered.Fresh(key,"Bags",1611,2000));
        std::filesystem::remove(paths.AccountCache());
        recovered=CA::RestoreFromDisk(activityRoot.u8string(),&matched);
        assert(!matched);
        assert(recovered.LastLogin(key)==1700&&!recovered.Fresh(key,"Bags",1611,2000));
        {std::ofstream foreign(paths.AccountCache());foreign<<"foreign cache";}
        const auto failure=CA::Persist(activityRoot.u8string(),tracker.Capture());
        assert(failure.durable&&!failure.complete);
        recovered=CA::RestoreFromDisk(activityRoot.u8string(),&matched);
        assert(!matched&&recovered.LastLogin(key)==1700&&!recovered.Fresh(key,"Bags",1611,2000));
        {std::ifstream foreign(paths.AccountCache());std::string contents;std::getline(foreign,contents);assert(contents=="foreign cache");}
        std::filesystem::remove(paths.Accounts());
        {std::ofstream foreign(paths.Accounts());foreign<<"foreign registry";}
        bool rejected=false;
        try{CA::RestoreFromDisk(activityRoot.u8string());}catch(...){rejected=true;}
        assert(rejected);
        rejected=false;
        try{CA::ExportDurableHistory(activityRoot.u8string());}catch(...){rejected=true;}
        assert(rejected);
        const auto durableFailure=CA::Persist(activityRoot.u8string(),tracker.Capture());
        assert(!durableFailure.durable&&!durableFailure.complete);
        assert(Storage::ReadMigrationBytes(paths.Accounts())=="foreign registry");
        assert(Storage::ReadMigrationBytes(paths.AccountCache())=="foreign cache");
    }
    // Distinct group keys, hierarchy, selected leaf reveal and transient search expansion.
    {
        {
            namespace CI=AlterEgo::CharacterIdentity;
            const CI::Evidence e{"2015-02-03T04:05:06Z","Warrior","Human"};
            const CI::Evidence replacement{"2026-02-03T04:05:06Z","Warrior","Human"};
            const CI::Binding first{1,e,1},renamed{1,e,2},other{2,replacement,3};
            CharacterSelections selections;
            const CI::Ref ref{"A",1};
            selections.emplace(ref,CI::Selection{ref,e,"Hero",false});
            const auto before=ProjectCharacters(selections,{{"A",{{"Hero",first}}},{"B",{{"Hero",first}}}},1);
            assert(before.Matches("A","Hero")&&!before.Matches("B","Hero")&&!before.Matches("A",""));
            const auto pending=ProjectCharacters(selections,{},1);
            assert(pending.restricted&&pending.addresses.empty()&&!pending.Matches("A","Hero"));
            const auto after=ProjectCharacters(selections,{{"A",{{"Renamed",renamed},{"Hero",other}}}},1);
            assert(after.Matches("A","Renamed")&&!after.Matches("A","Hero")&&selections.at(ref).name=="Renamed");
            assert(!before.Accepts(CI::Address{"A","Hero",other,1}));
            assert(!before.Accepts(CI::Address{"A","Hero",first,2}));
            assert(GroupKey({"A","Hero","Bags",GroupIdentity(first)})==GroupKey({"A","Renamed","Bags",GroupIdentity(renamed)}));
            assert(GroupKey({"A","Hero","Bags",GroupIdentity(first)})!=GroupKey({"A","Hero","Bags",GroupIdentity(other)}));
            assert(GroupKey({"A","Hero","Bags",GroupIdentity(first)})!=GroupKey({"B","Hero","Bags",GroupIdentity(first)}));
        }
        GroupTree tree;
        const GroupPath bank{"a","","Bank"},bags{"a","Hero","Bags"},equipment{"a","Hero","Equipment"},wallet{"b","","Wallet"};
        assert(GroupKey({"a","b:c","d"})!=GroupKey({"a:b","c","d"}));
        std::set<std::string> overrides;
        using namespace AlterEgo::GroupBrowse;
        assert(Expanded(overrides,"guild",false,true)&&overrides.empty());
        assert(!Toggle(overrides,"guild",true)&&overrides.empty());
        assert(Toggle(overrides,"guild")&&Expanded(overrides,"guild",false));
        assert(!Expanded(overrides,"guild",true));
        assert(Reveal(overrides,"guild",true)&&Expanded(overrides,"guild",true));
        // Library detail sections share the same explicit override policy;
        // defaults differ, neither toggle changes the other section.
        std::set<std::string> detailOverrides;
        assert(!Expanded(detailOverrides,"components",false));
        assert(Expanded(detailOverrides,"loadout",true));
        assert(Toggle(detailOverrides,"components"));
        assert(Expanded(detailOverrides,"components",false)&&Expanded(detailOverrides,"loadout",true));
        assert(Toggle(detailOverrides,"loadout"));
        const auto restored=detailOverrides;
        assert(Expanded(restored,"components",false)&&!Expanded(restored,"loadout",true));
        assert(Toggle(detailOverrides,"components")&&Toggle(detailOverrides,"loadout"));
        assert(detailOverrides.empty()&&!Expanded(detailOverrides,"components",false)&&Expanded(detailOverrides,"loadout",true));
        assert(PathKey({"a","b:c","d"})==GroupKey({"a","b:c","d"}));
        assert(StorageRank("Bank")<StorageRank("Bags")&&StorageRank("Equipment")<StorageRank("Bags"));
        tree.Add(bank,"Account A",true,{{0,20},{1,1}});
        tree.Add(equipment,"Account A",true,{{2,1}});
        tree.Add(bags,"Account A",true,{{0,3}});
        tree.Add(wallet,"Account B",true,{{3,5}});
        std::set<std::string> expanded;
        auto collapsed=tree.Flatten(expanded);assert(collapsed.size()==2&&collapsed[0].node->label=="Account A");
        auto full=tree.Flatten(expanded,true);assert(full.size()==12&&expanded.empty());
        assert(tree.Expand(GroupKey(bags),expanded)&&expanded.size()==3);
        auto shown=tree.Flatten(expanded);
        assert(shown.size()==7&&shown[5].leaf&&shown[5].leaf->item==0&&shown[5].leaf->count==3);
        assert(!tree.Expand("unknown",expanded)&&expanded.size()==3);
        tree.Clear();tree.Add(bank,"Account A",false,{{0,20}});
        auto single=tree.Flatten({},true);assert(single.size()==2&&single[0].node->label=="Bank"&&single[1].depth==1);
    }
    {
        namespace O=AlterEgo::CharacterOrder;
        const std::vector<O::Entry> rows={
            {{"a","Zed"},"Guardian","2020",80,10,200},
            {{"a","Alpha"},"Necromancer","2022",60,2,100},
            {{"a","Beta"},"","",0,-1,0},
            {{"b","Aardvark"},"Engineer","2019",80,1,300}};
        const std::vector<std::string> accounts={"a","b"},custom={"Beta","Zed","Alpha"};
        auto order=[&](int mode,bool asc){return O::Indices(rows,mode,asc,custom,accounts);};
        assert((order(O::Custom,true)==std::vector<int>{2,0,1,3}));
        assert((order(O::Name,true)==std::vector<int>{1,2,0,3}));
        assert((order(O::Name,false)==std::vector<int>{0,2,1,3}));
        assert((order(O::Profession,false)==std::vector<int>{1,0,2,3}));
        assert((order(O::Level,true)==std::vector<int>{0,1,2,3}));
        assert((order(O::Level,false)==std::vector<int>{1,0,2,3}));
        assert((order(O::Age,false)==std::vector<int>{1,0,2,3}));
        assert((order(O::Birthday,true)==std::vector<int>{1,0,2,3}));
        assert(O::DefaultMode==O::LastLogin&&O::DefaultDirection);
        for(int mode:{int(O::Profession),int(O::Level),int(O::Age),int(O::Birthday),-1,99}){
            bool direction=false;O::NormalizePreference(mode,direction);
            assert(mode==O::LastLogin&&direction);
        }
        for(int mode:{int(O::LastLogin),int(O::Name),int(O::Custom)}){
            bool direction=false;const int original=mode;O::NormalizePreference(mode,direction);
            assert(mode==original&&!direction);
            for(bool asc:{true,false})assert(O::Ascending(mode,O::DirectionForAscending(mode,asc))==asc);
        }
        assert(!O::Ascending(O::LastLogin,O::DefaultDirection));
        assert(O::Ascending(O::Name,O::DefaultDirection));
        namespace R=AlterEgo::CharacterRosterSearch;
        auto matches=[](const char* query){return R::Matches(Search::Words(query),"Nul Sul","Necromancer","Asura","Reaper",{"Artificer","Tailor"});};
        assert(matches("nul reaper")&&matches("asura artificer")&&matches("necromnacer")&&matches("tailor"));
        assert(!matches("scourge")&&!matches("asura guardian"));
        assert(R::Matches(Search::Words("nul"),"Nul Sul"));
        assert(!R::Matches(Search::Words("reaper"),"Nul Sul"));
        assert((order(O::DefaultMode,O::DefaultDirection)==std::vector<int>{0,1,2,3}));
        assert((order(O::LastLogin,true)==std::vector<int>{0,1,2,3}));
        assert((order(O::LastLogin,false)==std::vector<int>{1,0,2,3}));
        assert((O::Indices(rows,O::Name,true,custom,{"b","a"})==std::vector<int>{3,1,2,0}));
        // A filtered subset must preserve its relative order, including roster-only names.
        const std::vector<O::Entry> subset={rows[0],rows[2]};
        assert((O::Indices(subset,O::Custom,true,custom,accounts)==std::vector<int>{1,0}));
        assert((O::Indices(subset,O::Name,false,custom,accounts)==std::vector<int>{0,1}));
    }
    {
        namespace C=AlterEgo::CharacterCalendar;namespace S=AlterEgo::Statistics;
        // Source data changes alone are not projection invalidators.
        S::VisitProjection<int> projection;int builds=0,source=10;
        S::VisitKey key{1,5,"A",{"A"}};
        auto build=[&]{++builds;return source;};
        assert(projection.Ensure(key,false,build)==10&&builds==1);
        source=20;
        namespace F=AlterEgo::RefreshStatus;
        auto characters=F::NewReceipt(),storage=F::NewReceipt(),unrelated=F::NewReceipt();
        std::vector<F::Receipt> receipts{characters,storage};
        F::Finish(unrelated,true);
        F::Finish(characters,true);
        for(int i=0;i<120;++i)assert(projection.Ensure(key,F::ConsumeUpdated(receipts),build)==10);
        F::Finish(storage,false);
        F::Finish(storage,true); // terminal rejection cannot be overwritten
        assert(storage->load()==F::Completion::NoUpdate);
        assert(builds==1);
        assert(projection.Ensure(key,F::ConsumeUpdated(receipts),build)==20&&builds==2);
        assert(receipts.empty());
        auto failed=F::NewReceipt();receipts.push_back(failed);F::Finish(failed,false);
        assert(projection.Ensure(key,F::ConsumeUpdated(receipts),build)==20&&builds==2);
        source=30;key.visit++;
        assert(projection.Ensure(key,false,build)==30&&builds==3);
        source=40;key.scope="B";key.authorized={"B"};
        assert(projection.Ensure(key,false,build)==40&&builds==4);
        source=0;key.authorized.clear();key.epoch++;
        assert(projection.Ensure(key,false,build)==0&&builds==5);
        projection.Reset();assert(!projection.Matches(key));
        assert(projection.Ensure(key,false,build)==0&&builds==6);
        // Intrinsic measurement cache: content, font and effective style
        // invalidate, while identical frames and responsive packing do not.
        UI::MeasurementCache<std::array<float,2>> widths;
        UI::MeasurementKey layout;int measures=0;int fontA=0,fontB=0;
        layout.font=&fontA;layout.metrics[0]=13;layout.metrics[4]=1;
        const auto measure=[&]{++measures;return std::array<float,2>{80,42};};
        for(int frame=0;frame<120;++frame)assert(widths.Get(layout,measure)[0]==80);
        assert(measures==1);
        layout.font=&fontB;widths.Get(layout,measure);assert(measures==2);
        layout.metrics[0]=16;widths.Get(layout,measure);assert(measures==3);
        layout.metrics[4]=2;widths.Get(layout,measure);assert(measures==4);
        layout.metrics[10]=8;widths.Get(layout,measure);assert(measures==5);
        ++layout.contentRevision;widths.Get(layout,measure);assert(measures==6);
        widths.Reset();widths.Get(layout,measure);assert(measures==7);
        // Completion text uses exact content, not objective IDs or timestamps.
        // Changed progress, category, reward, date and title measure immediately;
        // identical labels remain reusable regardless of completion visibility.
        UI::TextMeasurementCache<int,8> completionText;
        int textMeasures=0;
        const auto widthFor=[&](std::string_view text){
            return completionText.Get(layout,text,[&]{++textMeasures;return static_cast<int>(text.size());});
        };
        for(int frame=0;frame<120;++frame){
            assert(widthFor("PvE")==3);
            assert(widthFor("+10")==3);
            assert(widthFor("9/10")==4);
        }
        assert(textMeasures==3);
        assert(widthFor("10/10")==5&&textMeasures==4);
        assert(widthFor("WvW")==3&&textMeasures==5);
        assert(widthFor("+100")==4&&textMeasures==6);
        assert(widthFor(" - Mon")==6&&textMeasures==7);
        assert(widthFor(" - Tue")==6&&textMeasures==8);
        assert(widthFor("New objective")==13&&textMeasures==9);
        assert(widthFor("New objective")==13&&textMeasures==10); // bounded overflow
        assert(widthFor("PvE")==3&&textMeasures==10);
        layout.metrics[0]=20;
        assert(widthFor("PvE")==3&&textMeasures==11);
        ++layout.contentRevision;
        assert(widthFor("PvE")==3&&textMeasures==12);
        completionText.Reset();
        assert(widthFor("PvE")==3&&textMeasures==13);
        // Live footer samples are independent of the visit-only projection.
        F::SampleCache<S::FooterKey,int> footer;S::FooterKey footerKey;
        footerKey.second=100;footerKey.ready=true;footerKey.automatic=true;
        int inspections=0;
        const auto inspect=[&]{return ++inspections;};
        for(int frame=0;frame<120;++frame)assert(footer.Get(footerKey,inspect)==1);
        ++footerKey.second;assert(footer.Get(footerKey,inspect)==2);
        ++footerKey.activityRevision;assert(footer.Get(footerKey,inspect)==3);
        footerKey.storageBusy=true;assert(footer.Get(footerKey,inspect)==4);
        footerKey.characterBusy=true;assert(footer.Get(footerKey,inspect)==5);
        footerKey.automatic=false;assert(footer.Get(footerKey,inspect)==6);
        footerKey.policyMask=1;assert(footer.Get(footerKey,inspect)==7);
        footerKey.specSignal=true;assert(footer.Get(footerKey,inspect)==8);
        footerKey.ready=false;assert(footer.Get(footerKey,inspect)==9);
        footer.Reset();assert(footer.Get(footerKey,inspect)==10);
        assert(S::NormalizeSections(255)==S::AllSections);
        assert(S::NormalizeSections(0)==(S::SectionMarker|S::AccountSections));
        assert(S::NormalizeSections(S::SectionMarker|3)==(S::SectionMarker|3));
        assert(S::NormalizeSections(S::AllSections&~(1<<9))==(S::AllSections&~(1<<9)));
        {
            namespace D=AlterEgo::StatisticsDashboard;
            D::Preferences p;
            int seen=0;for(auto id:p.order){assert(D::Valid(id)&&!(seen&(1<<id))&&p.Visible(id)&&p.Expanded(id));seen|=1<<id;}
            assert(seen==D::CardMask&&p.order==D::DefaultOrder);
            auto restored=D::Preferences::Restore({4,4,999,2,11},S::AllSections,~D::CardMask|(1<<8),1<<3,false);
            assert(restored.order[0]==4&&restored.order[1]==11&&!restored.Visible(8)&&restored.Full(3));
            assert(restored==D::Preferences::Restore(std::vector<uint32_t>(restored.order.begin(),restored.order.end()),
                restored.expanded,restored.hidden,restored.full,false));
            assert(!D::Preferences::Restore({},0,0,0,true).Expanded(8));
            assert(D::Preferences::Restore({},255,0,0,true).Expanded(8));
            assert(D::Preferences::Restore(std::vector<uint32_t>(D::PreviousDefault.begin(),D::PreviousDefault.end()),
                S::AllSections,0,0,false).order==D::DefaultOrder);
            p.SetVisible(8,false);const auto hiddenSlot=p.order[2];
            assert(p.Move(0,9,true)&&p.order[2]==hiddenSlot&&p.order[1]==9&&p.order[3]==0);
            assert(p.Move(0,9,false)&&p.order==D::DefaultOrder);
            assert(!p.Move(0,8,false)&&!p.Move(0,0,false));
            p.SetVisible(8,true);assert(p.order==D::DefaultOrder);
            p.ExpandAll(false);for(auto id:p.order)assert(!p.Expanded(id));
            p.SetExpanded(9,true);assert(p.Expanded(9)&&!p.Expanded(8));
            p.ExpandAll(true);assert(p==D::Preferences{});
            const auto saved=p.order;
            // Actual height packing: a short card stacks under its short neighbor
            // without waiting for the tall table, and full width is a barrier.
            for(float scale:{1.f,2.f})for(float window:{70.f,209.f,210.f,321.f,700.f}){
                D::Masonry layout(window*scale,10.f*scale);
                std::vector<D::Placement> cards;
                for(auto id:p.order){
                    if(!p.Visible(id))continue;
                    auto c=layout.Next(id,100.f*scale,p.Full(id));
                    const float h=(id==4?300.f:50.f)*scale;
                    c.height=h;layout.Commit(c,h);
                    assert(c.x>=0&&c.y>=0&&c.x+c.width<=window*scale+.01f);
                    for(const auto& prev:cards)
                        assert(c.x>=prev.x+prev.width||prev.x>=c.x+c.width||
                            c.y>=prev.y+prev.height||prev.y>=c.y+c.height);
                    cards.push_back(c);
                }
                assert(cards.size()==saved.size()&&p.order==saved);
                assert((cards[0].y==cards[1].y)==(window>=210.f));
                if(window==210.f)assert(cards[2].x==cards[1].x&&cards[2].y==60.f*scale);
                assert(layout.Bottom()>=300.f*scale);
            }
            D::Masonry full(500.f,10.f);
            auto first=full.Next(4,300.f,false);full.Commit(first,200.f);
            auto small=full.Next(0,100.f,false);full.Commit(small,50.f);
            auto barrier=full.Next(8,100.f,true);assert(barrier.x==0&&barrier.width==500.f&&barrier.y==210.f);
            full.Commit(barrier,60.f);assert(full.Next(9,100.f,false).y==280.f);
            for(auto id:p.order)p.SetVisible(id,false);
            assert((p.hidden&D::CardMask)==D::CardMask);
            p.SetVisible(8,true);assert(p.Visible(8)&&!p.Visible(4));
            p=D::Preferences{};assert(p.order==saved&&p.hidden==0&&p.full==0);
        }
        assert(S::TableMinimumWidth({40.f,70.f,20.f},4.f)==154.f);
        assert(S::TableScrollHeight(12,16.f,2.f,14.f)==274.f);
        assert(C::Evaluate(C::Parse("2012-02-29T00:00:00Z"),{2025,2,28}).until==1);
        const auto leap=C::Evaluate(C::Parse("2012-02-29"),{2025,3,1});
        assert(leap.years==13&&leap.until==0&&leap.turning==13);
        assert(C::Evaluate(C::Parse("2020-03-09"),{2026,3,8}).until==1);
        assert(C::Evaluate(C::Parse("2026-12-02"),{2026,12,1}).days<0);
        assert(!C::Valid(C::Parse("2025-02-29"))&&C::MonthDays(2026,8)==31&&C::MonthDays(2026,9)==30);
        assert(C::Evaluate(C::Parse("2012-12-31"),{2026,1,1}).until==364);
        S::Row a,b,unknown;a.name="Same";a.account="A";a.profession="Necromancer";a.race="Asura";a.coreStamp=1;a.craftStamp=1;a.seconds=3600;a.deaths=0;a.level=80;
        a.birthday=C::Evaluate(C::Parse("2020-01-01"),{2026,12,1});
        b=a;b.account="B";b.seconds=7200;b.deaths=9;b.profession="Engineer";
        unknown.name="Missing";unknown.seconds=0;unknown.deaths=0;
        std::vector<S::Row> rows{unknown,a,b};const auto report=S::Summarize(rows);
        assert(report.totals.count==3&&report.totals.known==2&&report.totals.seconds==10800&&report.totals.deaths==9);
        assert(report.totals.Rate()&&*report.totals.Rate()==3.0&&report.craftKnown==2);
        assert(S::Ordered(rows,S::Deaths,true).front()->account=="A");
        assert(S::Ordered(rows,S::Deaths,false).back()->name=="Missing");
        assert(S::Ordered(rows,S::Deaths,true).back()->name=="Missing");
        a.created="2020-01-01T02:00:00Z";b.created="2020-01-01T01:00:00Z";
        assert(S::Less(b,a,S::Age,false)&&S::Less(a,b,S::Age,true));
        a.seconds=0;assert(!S::Rate(a));assert(!S::Rate(unknown));
    }
    RefreshProgress::Counts scopeProgress;
    scopeProgress.Add("Ready",true);scopeProgress.Add("Refreshing",true);scopeProgress.Add("Missing permissions",true);scopeProgress.Add("Not retrieved",false);
    assert(scopeProgress.total==4&&scopeProgress.ready==1&&scopeProgress.working==1&&scopeProgress.failed==1&&scopeProgress.missing==1);
    assert(RefreshProgress::Character(2,5,"Test","Equipment tabs").find("2/5")!=std::string::npos);
    TestSupport::ScratchDirectory inventoryScratch("ae-native-inventory");
    const auto root=(inventoryScratch.dir/"data").string();
    auto rows=ParseArray(Json::parse(R"([null,{"id":10,"count":2},{"id":11,"count":1,"binding":"Account"},{"id":12,"count":1,"binding":"Character","bound_to":"A"}])"),"account-a","Bank");
    assert(rows.size()==4&&rows[0].id==0&&rows[0].count==0&&rows[0].position=="0");
    assert(rows[1].position=="1"&&rows[1].binding==Binding::Unbound);
    // Existing location/stock assertions use only positive observations.
    auto allRows=rows;rows.erase(rows.begin());
    assert(LocationLabel(rows[0])=="Bank / Tab 1 / Slot 2");
    // Sparse positions and multiple stacks of one item survive cache persistence.
    Json sparse=Json::array();
    for(int i=0;i<301;++i)sparse.push_back(nullptr);
    for(auto index:{0,9,29,30,120,122,140,270,300})
        sparse[index]=Json{{"id",10},{"count",index==120?3:1}};
    auto sparseEvidence=ParseArray(sparse,"location-test","Bank");
    assert(sparseEvidence.size()==301&&sparseEvidence[300].id==10&&sparseEvidence[299].id==0);
    auto stacks=sparseEvidence;
    stacks.erase(std::remove_if(stacks.begin(),stacks.end(),[](const Slot& s){return !s.count;}),stacks.end());
    assert(stacks.size()==9&&LocationLabel(stacks[2])=="Bank / Tab 1 / Slot 30");
    assert(LocationLabel(stacks[3])=="Bank / Tab 2 / Slot 1");
    assert(LocationLabel(stacks[4])=="Bank / Tab 5 / Slot 1");
    assert(LocationLabel(stacks[7])=="Bank / Tab 10 / Slot 1");
    assert(LocationLabel(stacks[8])=="Bank / Tab 11 / Slot 1");
    const auto locationRoot=root+"-positions";
    Record(locationRoot,{"location-test","Bank","","Ready",100,100},&sparseEvidence,nullptr,nullptr,0,nullptr,nullptr,100000001);
    auto positionProjection=Read(locationRoot);
    assert(positionProjection.nonStock.size()==292);
    for(const auto& row:positionProjection.nonStock)assert(row.slot.id==0&&row.slot.count==0&&row.captured==100);
    const auto bankSections=PhysicalSections(positionProjection,{"location-test",{},"Bank"});
    assert(bankSections.size()==11&&bankSections.front().cells.size()==30&&bankSections.back().cells.size()==1);
    assert(bankSections[0].cells[0]->slot.id==10&&bankSections[0].cells[1]->slot.id==0&&bankSections[1].cells[0]->slot.position=="30");
    const auto combinedBank=PhysicalSections(positionProjection,{"location-test",{},"Bank"},false,true);
    assert(combinedBank.size()==1&&combinedBank[0].cells.size()==301&&combinedBank[0].cells[300]->slot.id==10);
    auto incompletePositionProjection=positionProjection;
    auto& missingSlots=incompletePositionProjection.nonStock;
    missingSlots.erase(std::remove_if(missingSlots.begin(),missingSlots.end(),[](const Row& row){return row.slot.position=="1";}),missingSlots.end());
    const auto missing=PhysicalSections(incompletePositionProjection,{"location-test",{},"Bank"},false,true);
    assert(missing.front().cells[1]==nullptr&&missing.front().cells[2]&&missing.front().cells[2]->slot.id==0);
    auto cached=positionProjection.rows;
    std::sort(cached.begin(),cached.end(),[](const Row& a,const Row& b){return LocationLess(a.slot,b.slot);});
    assert(cached.size()==stacks.size());
    for(size_t i=0;i<stacks.size();++i){
        assert(cached[i].slot.position==stacks[i].position&&cached[i].slot.count==stacks[i].count);
        assert(LocationLabel(cached[i].slot)==LocationLabel(stacks[i]));
    }
    {
        Cache::AccountCacheConnection db(AlterEgo::Storage::Paths(locationRoot).AccountCache().u8string(),Database::Connection::OpenMode::Existing);
        assert(db.Scalar("SELECT count(*) FROM native_inventory_slots WHERE item_id IS NULL")==292);
        assert(db.Scalar("SELECT observed_us FROM native_inventory_slot_stamps")==100000001);
    }
    // Exact source appearance stays SQL-only, independent of displayed stock.
    const auto detailed=ParseArray(Json::parse(R"([{"id":10,"count":2,"skin":0,"dyes":[null,0,42],"stats":{"id":15,"attributes":{"Power":0,"Precision":-2}}},{"id":11,"count":1,"skin":null,"dyes":[]},{"id":12,"count":1}])"),"location-test","Bank");
    assert(detailed.size()==3&&detailed[0].stat==15&&detailed[2].sourceDetails.empty());
    assert(Record(locationRoot,{"location-test","Bank","","Ready",101,101},&detailed));
    const auto evidencePath=AlterEgo::Storage::Paths(locationRoot).AccountCache().u8string();
    {
        Cache::AccountCacheConnection db(evidencePath,Database::Connection::OpenMode::Existing);
        assert(db.Scalar("SELECT count(*) FROM native_inventory_source_values WHERE position='0'")==10);
        assert(db.Scalar("SELECT count(*) FROM native_inventory_source_values WHERE position='0' AND key='skin' AND kind='number' AND number_value=0")==1);
        assert(db.Scalar("SELECT count(*) FROM native_inventory_source_values WHERE position='0' AND key='dyes' AND ordinal=0 AND kind='null'")==1);
        assert(db.Scalar("SELECT count(*) FROM native_inventory_source_values WHERE position='0' AND key='stats.attributes.Precision' AND number_value=-2")==1);
        assert(db.Scalar("SELECT count(*) FROM native_inventory_source_values WHERE position='1' AND key='dyes' AND kind='array'")==1);
        assert(db.Scalar("SELECT count(*) FROM native_inventory_source_values WHERE position='1' AND key='skin' AND kind='null'")==1);
        assert(db.Scalar("SELECT count(*) FROM native_inventory_source_values WHERE position='2'")==0);
    }
    assert(Record(locationRoot,{"location-test","Bank","","HTTP 503",102,0}));
    assert(!Record(locationRoot,{"location-test","Bank","","Ready",100,100},&stacks));
    {
        Cache::AccountCacheConnection db(evidencePath,Database::Connection::OpenMode::Existing);
        assert(db.Scalar("SELECT count(*) FROM native_inventory_source_values")==12);
    }
    assert(Record(locationRoot,{"location-test","Bank","","Ready",103,103},&stacks));
    {
        Cache::AccountCacheConnection db(evidencePath,Database::Connection::OpenMode::Existing);
        assert(db.Scalar("SELECT count(*) FROM native_inventory_source_values")==0);
    }
    std::filesystem::remove_all(locationRoot);
    auto bag=ParseArray(Json::parse(R"([null,{"id":10,"count":2}])"),"account-a","Bags","A","2/");
    assert(bag.size()==2&&bag[0].id==0);bag.erase(bag.begin());
    assert(LocationLabel(bag[0])=="Bags / A / Bag 3 / Slot 2");
    {
        // C1-F6: count the actual storage rows, not quantity / max-stack.
        std::vector<Slot> fixture(13,bag[0]);
        std::vector<const Slot*> pointers;
        std::vector<std::pair<uint32_t,size_t>> keys;
        for(size_t i=0;i<fixture.size();++i){
            auto& s=fixture[i];s.position=i==0?"1/17":"2/"+std::to_string(i-1);
            s.count=250;s.binding=Binding::Account;
            const auto p=CharacterStorageStack(s);assert(p);
            pointers.push_back(&s);keys.emplace_back(p->first,0u);
        }
        auto summary=SummarizeLocations(pointers);
        assert(summary.stacks==13&&summary.quantity==3250&&summary.otherLocations==0);
        assert(summary.commonBinding&&summary.commonBinding->binding==Binding::Account);
        std::vector<size_t> ordered(fixture.size());
        std::iota(ordered.begin(),ordered.end(),size_t{0});
        const auto prepared=PrepareLocationGroups(ordered,[&](size_t i)->const Slot&{return fixture[i];});
        assert(prepared.size()==1&&prepared.front().summary.stacks==13&&prepared.front().summary.quantity==3250);
        assert(prepared.front().bags.size()==2&&prepared.front().bags[0].rows==std::vector<size_t>{0});
        assert(prepared.front().bags[1].summary.stacks==12&&prepared.front().bags[1].summary.quantity==3000);
        const auto groups=Acquisition::GroupPresentationSources(keys,1);
        assert(groups.size()==2&&groups[0].key.first==2&&groups[0].indices.size()==1);
        assert(groups[1].key.first==3&&groups[1].indices.size()==12);
        std::vector<const Slot*> bagPointers;
        for(auto i:groups[1].indices)bagPointers.push_back(pointers[i]);
        // Group warnings reuse individual observation reasons, including
        // ordinary due observations without falsely classifying them as failed.
        using RefreshStatus::Scope;
        Scope fresh;fresh.success=90;fresh.fresh=true;
        Scope due=fresh;due.fresh=false;
        Scope unknown;Scope failed=fresh;failed.failed=true;
        const auto warnings=[](const std::vector<Scope>& observations){
            return SummarizeLocationWarnings(observations,[](const Scope& s){
                return RefreshStatus::RetainedWarning(s,100);
            });
        };
        assert(warnings({fresh,fresh}).empty());
        assert(warnings({due,due}).at("Refresh due")==2);
        assert(warnings({unknown}).at("Unverified data")==1);
        const auto mixed=warnings({fresh,due,unknown,due,failed});
        assert(mixed.size()==3&&mixed.at("Refresh due")==2&&mixed.at("Unverified data")==1);
        assert(mixed.at("Refresh failed (cached data retained)")==1);
        const auto bagSummary=SummarizeLocations(bagPointers);
        assert(bagSummary.stacks==12&&bagSummary.quantity==3000&&bagSummary.commonBinding);
        // The default acquisition grouping still leaves small lists flat.
        const std::vector<int> smallKeys{1,1,2};
        assert(Acquisition::GroupPresentationSources(smallKeys).size()==3);
        assert(Acquisition::GroupPresentationSources(smallKeys,1).size()==2);
        fixture.back().count=17;fixture.back().binding=Binding::Unknown;
        summary=SummarizeLocations(pointers);
        assert(summary.stacks==13&&summary.quantity==3017&&!summary.commonBinding);
        fixture.back().binding=Binding::Account;fixture.back().boundTo="different";
        assert(!SummarizeLocations(pointers).commonBinding);
        fixture.back().boundTo.clear();
        auto installed=InstalledSlot(fixture[0],fixture[0].id,6,"0/1/17");
        auto equipped=EquippedBagSlot("account-a","A",BagContainer{1,fixture[0].id,20});
        auto malformed=fixture[0];malformed.position="2/";
        assert(!CharacterStorageStack(installed)&&!CharacterStorageStack(equipped)&&!CharacterStorageStack(malformed));
        pointers.push_back(&installed);pointers.push_back(&equipped);pointers.push_back(&malformed);
        summary=SummarizeLocations(pointers);
        assert(summary.stacks==13&&summary.otherLocations==3&&summary.includesInstalled&&!summary.commonBinding);
        assert(summary.quantity==3274);
    }
    {
        // Compact identical retained-warning inputs, but never cache their
        // time-dependent verdict or lose per-observation multiplicity.
        Projection source;
        for(int i=0;i<13;++i){
            Row row;row.slot=bag[0];row.slot.position="2/"+std::to_string(i);
            row.slot.count=250;row.captured=i==12?101:100;
            source.rows.push_back(std::move(row));
        }
        std::vector<size_t> ordered(13);std::iota(ordered.begin(),ordered.end(),size_t{0});
        auto detail=PrepareSelectedItem(source,ordered,10,{},false,[](const auto&){return true;});
        assert(detail.locations.size()==1&&detail.locations[0].warningInputs.size()==2);
        assert(detail.locations[0].bags.size()==1&&detail.locations[0].bags[0].warningInputs.size()==2);
        const auto& inputs=detail.locations[0].warningInputs;
        int calls=0;bool stale=false;
        const auto warn=[&](size_t i)->const char*{
            ++calls;return source.rows[i].captured==101?"Unverified data":stale?"Refresh due":"";
        };
        const auto first=SummarizePreparedWarnings(inputs,warn);
        assert(calls==2&&first.size()==1&&first.at("Unverified data")==1);
        stale=true;
        const auto second=SummarizePreparedWarnings(inputs,warn);
        assert(calls==4&&second.at("Refresh due")==12&&second.at("Unverified data")==1);
        assert(second==SummarizeLocationWarnings(ordered,warn));
    }
    {
        // Production destination projection: exact account/scope/character,
        // independent guild namespace, and native wallet ordering.
        Projection source;
        Row a,b,c;a.slot=bag[0];b.slot=a.slot;c.slot=a.slot;
        b.slot.account="account-b";c.slot.character="Other";
        source.rows={a,b,c};
        auto guild=a;guild.slot.account="g";source.guilds["g"].rows.push_back(guild);
        source.wallet={{"account-a","Zulu","",2,10,0,"",false},{"account-a","Alpha","",3,20,0,"",false},{"account-b","Other","",4,30,0,"",false}};
        InventorySearchGroup item;item.locations={&source.rows[0],&source.rows[1],&source.rows[2]};
        item.guildLocations={&source.guilds.at("g").rows[0]};
        InventorySearchGroup currencies;currencies.currency=true;
        currencies.balances={&source.wallet[0],&source.wallet[1],&source.wallet[2]};
        const std::vector<InventorySearchGroup> groups{item,currencies};
        const auto personal=PreparePhysicalMatches(source,groups,{"account-a","A","Bags"},false);
        assert(personal.items.size()==1&&personal.items.count(&source.rows[0])&&personal.wallet.empty());
        const auto stash=PreparePhysicalMatches(source,groups,GuildGroupPath("g"),false);
        assert(stash.items.size()==1&&stash.items.count(&source.guilds.at("g").rows[0]));
        const auto wallet=PreparePhysicalMatches(source,groups,{"account-a",{},"Wallet"},true);
        assert(wallet.items.empty()&&wallet.wallet.size()==2&&wallet.wallet[0]->id==3&&wallet.wallet[1]->id==2);
        const auto native=PreparePhysicalMatches(source,groups,{"account-a",{},"Wallet"},false);
        assert(native.wallet.size()==2&&native.wallet[0]->id==2&&native.wallet[1]->id==3);
        PhysicalMatchCache cache;
        int builds=0;
        auto build=[&]{++builds;return PreparePhysicalMatches(source,groups,{"account-a",{},"Wallet"},true);};
        for(int i=0;i<120;++i)assert(cache.Get({1,"wallet",true},build).wallet.size()==2);
        assert(builds==1);
        cache.Get({2,"wallet",true},build);
        cache.Get({2,"different-destination",true},build);
        cache.Get({2,"different-destination",false},build);
        assert(builds==4);
        cache.Reset();cache.Get({2,"different-destination",false},build);assert(builds==5);
    }
    {
        // Native production-helper qualification. Compare repeated preparation
        // of identical input with the exact cache path used by the renderer.
        // Timings are observational, not pass/fail thresholds.
        using Clock=std::chrono::steady_clock;
        for(const size_t count:{size_t{25},size_t{250},size_t{1000}}){
            Projection source;
            source.rows.reserve(count);
            std::vector<size_t> ordered;
            ordered.reserve(count);
            for(size_t i=0;i<count;++i){
                Row row;row.slot=bag[0];row.slot.position=std::to_string(i/20)+"/"+std::to_string(i%20);
                row.slot.count=250;
                source.rows.push_back(std::move(row));ordered.push_back(i);
            }
            const auto allowed=[](const std::string& account){return account=="account-a";};
            const std::set<std::string> guilds;
            const SelectedItemKey key{10,"account-a",1,false};
            int builds=0;
            const auto build=[&]{++builds;return PrepareSelectedItem(source,ordered,10,guilds,false,allowed);};
            const auto expected=static_cast<int64_t>(count)*250;
            std::vector<int64_t> repeated,reused;
            SelectedItemCache cache;
            for(int i=0;i<40;++i){
                const auto start=Clock::now();
                const auto next=build();
                repeated.push_back(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-start).count());
                assert(next.personalTotal==expected&&next.locations.size()==1&&next.locations.front().summary.stacks==count);
            }
            assert(builds==40);
            const auto cold=Clock::now();
            const auto& prepared=cache.Get(key,build);
            const auto coldNs=std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-cold).count();
            assert(prepared.personalTotal==expected&&builds==41);
            for(int i=0;i<120;++i){
                const auto start=Clock::now();
                const auto& hit=cache.Get(key,build);
                reused.push_back(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-start).count());
                assert(&hit==&prepared&&hit.personalTotal==expected);
            }
            assert(builds==41);
            cache.Get({10,"account-a",2,false},build);assert(builds==42);
            cache.Get({10,"account-a",2,true},build);assert(builds==43);
            cache.Get({10,"account-b",2,true},build);assert(builds==44);
            cache.Get({11,"account-b",2,true},build);assert(builds==45);
            cache.Reset();cache.Get(key,build);assert(builds==46);
            std::sort(repeated.begin(),repeated.end());std::sort(reused.begin(),reused.end());
            std::cout<<"d2_inventory_prepare: rows="<<count
                <<" repeated_median_ns="<<repeated[repeated.size()/2]
                <<" repeated_p95_ns="<<repeated[(repeated.size()*95-1)/100]
                <<" cold_ns="<<coldNs<<" reuse_median_ns="<<reused[reused.size()/2]
                <<" reuse_p95_ns="<<reused[(reused.size()*95-1)/100]
                <<" unchanged_builds=0"<<std::endl;
        }
    }
    {
        namespace P=NativeAccounts::InventorySource;
        auto initial=std::make_shared<P::ReadModel>();
        initial->credentialEpoch=17;
        initial->accounts={{"account-a","A","",{"inventories","characters"}},{"account-b","B","",{"inventories","characters"}}};
        initial->bindings["account-a"]["A"]={1,{"2020-01-01T00:00:00Z","Guardian","Human"},1};
        initial->bindings["account-b"]["A"]={2,{"2020-01-01T00:00:00Z","Guardian","Human"},1};
        initial->inventory.rosters["account-a"]={"A"};
        initial->inventory.rosterStamps["account-a"]=100;
        Row one,two,bank;one.slot=bag[0];two.slot=one.slot;two.slot.account="account-b";
        bank.slot=one.slot;bank.slot.scope="Bank";bank.slot.character.clear();bank.slot.position="0";
        initial->inventory.rows={one,two,bank};
        initial->inventory.states={{"account-a","Bags","A","Ready",100,100},
            {"account-b","Bags","A","Ready",100,100},{"account-a","Bank","","Ready",100,100}};
        P::FilterIdentityView(*initial);
        assert(initial->inventory.rows.size()==3&&initial->index.at(10).size()==3);
        assert(!P::PrepareIdentityInvalidation(*initial,"absent",{"A"},false));
        auto roster=P::PrepareIdentityInvalidation(*initial,"account-a",{},false);
        assert(roster&&!roster->inventory.rosters.count("account-a")&&roster->index==initial->index);
        assert(roster->bindings==initial->bindings&&roster->inventory.rows.size()==3);
        auto removed=P::PrepareIdentityInvalidation(*initial,"account-a",{"A"},false);
        assert(removed&&removed->inventory.rows.size()==2&&removed->index.at(10).size()==2);
        assert(removed->bindings.at("account-b").count("A")==1&&!removed->bindings.at("account-a").count("A"));
        assert(removed->scopes.count({"account-b","Bags","A"})&&removed->scopes.count({"account-a","Bank",""}));
        assert(!removed->scopes.count({"account-a","Bags","A"}));
        for(auto idx:removed->index.at(10))assert(removed->inventory.rows[idx].slot.scope=="Bank"||
            removed->inventory.rows[idx].slot.account=="account-b");
        auto all=P::PrepareIdentityInvalidation(*initial,"account-a",{},true);
        assert(all&&all->inventory.rows.size()==2&&!all->bindings.count("account-a"));
        assert(initial->inventory.rows.size()==3&&initial->inventory.rosters.count("account-a"));

        // Production page owner holds one immutable source. Account/mode
        // transition discards derived state; publication replacement and
        // departure release the old source once external readers release it.
        InventoryPagePresentation page;
        std::shared_ptr<const P::ReadModel> first=initial;
        std::weak_ptr<const P::ReadModel> weak=first;
        auto& frame=page.Get(first,0,"account-a");
        frame.groups.emplace_back();
        frame.groups.front().locations.push_back(&first->inventory.rows[0]);
        frame.layoutKey="old";
        assert(page.Get(first,0,"account-a").groups.front().locations.front()->slot.id==10);
        auto& other=page.Get(first,0,"account-b");
        assert(other.groups.empty()&&other.layoutKey.empty()&&other.accounts.size()==1&&other.accounts[0].id=="account-b");
        other.groups.emplace_back();
        assert(page.Get(first,2,"account-b").groups.empty());
        initial.reset();first.reset();assert(!weak.expired());
        std::shared_ptr<const P::ReadModel> replacement=removed;
        page.Get(replacement,2,"account-b");assert(weak.expired());
        std::weak_ptr<const P::ReadModel> last=replacement;
        removed.reset();replacement.reset();assert(!last.expired());
        page.Reset();assert(last.expired());

        // Concurrent failure preparation and epoch/source qualification.
        std::shared_ptr<const P::ReadModel> current=roster;
        roster.reset();std::mutex mutex;
        std::atomic<bool> prepared{false},release{false};
        bool committed=true;
        std::thread writer([&]{
            std::shared_ptr<const P::ReadModel> before;
            {std::lock_guard<std::mutex> lock(mutex);before=current;}
            auto next=P::PrepareRetainedFailure(*before);
            prepared=true;
            while(!release.load())std::this_thread::yield();
            std::lock_guard<std::mutex> lock(mutex);
            committed=P::CommitRetainedFailure(current,before,next,18);
        });
        while(!prepared.load())std::this_thread::yield();
        {
            std::lock_guard<std::mutex> lock(mutex);
            assert(P::QualifiedSnapshot(current,17)==current);
            assert(P::QualifiedSnapshot(current,18)->accounts.empty());
            all->credentialEpoch=18;current=all;
        }
        release=true;writer.join();assert(!committed&&current==all&&!current->inventory.privateReadFailed);
        {
            const auto before=current;auto next=P::PrepareRetainedFailure(*before);
            std::lock_guard<std::mutex> lock(mutex);
            assert(P::CommitRetainedFailure(current,before,next,18));
            assert(current->inventory.privateReadFailed&&current->inventory.rows.size()==before->inventory.rows.size());
            assert(!before->inventory.privateReadFailed);
        }
        std::cout<<"d2_publication_lifetime: source_replacement=retired page_departure=retired epoch_and_source_fence=passed"<<std::endl;
    }
    {
        // Paired contention measurement using the production copy, commit and
        // snapshot helpers. The baseline intentionally holds the reader mutex
        // during the same copy; the current path does not. Synthetic row-vector
        // payload bytes are a lower bound, not process RSS or allocator totals.
        namespace P=NativeAccounts::InventorySource;
        using Clock=std::chrono::steady_clock;
        using Ns=std::chrono::nanoseconds;
        for(const size_t count:{size_t{1500},size_t{15000},size_t{60000}}){
            auto source=std::make_shared<P::ReadModel>();
            source->credentialEpoch=17;source->inventory.rows.reserve(count);
            const size_t characters=count==1500?10:count==15000?100:300;
            for(size_t i=0;i<count;++i){
                Row row;row.slot=bag[0];
                row.slot.account="account-"+std::to_string(i%3);
                row.slot.character="Character "+std::to_string(i%characters);
                row.slot.position=std::to_string((i/characters)/20)+"/"+std::to_string((i/characters)%20);
                row.slot.id=1+static_cast<uint32_t>(i%500);
                row.name="Synthetic inventory definition "+std::to_string(row.slot.id);
                row.rarity="Exotic";row.type="Weapon";
                source->bindings[row.slot.account][row.slot.character]={static_cast<int64_t>(i%characters+1),{},1};
                source->inventory.rows.push_back(std::move(row));
            }
            P::FilterIdentityView(*source);
            assert(source->inventory.rows.size()==count);
            for(const bool outside:{false,true}){
                std::vector<int64_t> hold,wait,copy;
                for(int i=0;i<12;++i){
                    std::shared_ptr<const P::ReadModel> current=source;
                    const auto before=current;
                    std::mutex mutex;
                    std::atomic<bool> go{false},attempt{false};
                    int64_t waitNs=0;
                    std::thread reader([&]{
                        while(!go.load())std::this_thread::yield();
                        const auto started=Clock::now();
                        attempt=true;
                        std::lock_guard<std::mutex> lock(mutex);
                        waitNs=std::chrono::duration_cast<Ns>(Clock::now()-started).count();
                        const auto read=P::QualifiedSnapshot(current,17);
                        assert(read->inventory.rows.size()==count);
                    });
                    std::shared_ptr<P::ReadModel> next;
                    if(outside){
                        go=true;while(!attempt.load())std::this_thread::yield();
                        const auto started=Clock::now();
                        next=P::PrepareRetainedFailure(*before);
                        copy.push_back(std::chrono::duration_cast<Ns>(Clock::now()-started).count());
                    }
                    {
                        std::lock_guard<std::mutex> lock(mutex);
                        const auto started=Clock::now();
                        if(!outside){
                            go=true;while(!attempt.load())std::this_thread::yield();
                            const auto copying=Clock::now();
                            next=P::PrepareRetainedFailure(*before);
                            copy.push_back(std::chrono::duration_cast<Ns>(Clock::now()-copying).count());
                        }
                        assert(P::CommitRetainedFailure(current,before,next,17));
                        hold.push_back(std::chrono::duration_cast<Ns>(Clock::now()-started).count());
                    }
                    reader.join();wait.push_back(waitNs);
                    assert(current->inventory.privateReadFailed&&!before->inventory.privateReadFailed);
                }
                for(auto* values:{&hold,&wait,&copy})std::sort(values->begin(),values->end());
                std::cout<<"d2_publication_contention: rows="<<count<<" characters="<<characters
                    <<" outside_lock="<<outside<<" hold_median_ns="<<hold[hold.size()/2]
                    <<" hold_p95_ns="<<hold[(hold.size()*95-1)/100]
                    <<" wait_median_ns="<<wait[wait.size()/2]<<" wait_p95_ns="<<wait[(wait.size()*95-1)/100]
                    <<" copy_median_ns="<<copy[copy.size()/2]
                    <<" two_generation_row_payload_bytes="<<2*count*sizeof(Row)<<std::endl;
            }
        }
    }
    {
        // Search projection must not retain an obsolete roster or re-match
        // unchanged rows. Metadata changes invalidate even with the same source.
        CharacterRosterSearch::PreparedMatches<int> prepared;
        auto source=std::make_shared<const std::vector<int>>(std::vector<int>{1,2,3});
        std::weak_ptr<const std::vector<int>> weak=source;
        int calls=0;
        auto match=[&](int x,const std::vector<std::string>&){++calls;return x==2;};
        prepared.Update(source,1,{"test"},match);
        assert(calls==3&&!prepared.Matches(0)&&prepared.Matches(1));
        prepared.Update(source,1,{"test"},match);assert(calls==3);
        prepared.Update(source,2,{"test"},match);assert(calls==6);
        prepared.Update(source,2,{},match);assert(calls==6&&prepared.Matches(0));
        source.reset();assert(weak.expired());
    }
    const auto bagSummary=Json::parse(R"({"name":"A","bags":[null,null,{"id":12345,"size":2,"inventory":[null,{"id":10,"count":2}]}],"equipment":[]})");
    const auto combinedBags=ParseBags(bagSummary,"account-a","A");
    assert(combinedBags.slots.size()==2&&combinedBags.slots[0].id==0&&combinedBags.slots[1].position==bag[0].position&&combinedBags.slots[1].id==bag[0].id&&combinedBags.slots[1].count==bag[0].count);
    assert(combinedBags.containers.size()==3&&!combinedBags.containers[0].item&&combinedBags.containers[2].item==12345&&combinedBags.containers[2].capacity==2);
    std::set<uint32_t> bagIds;CollectItemIds(bagIds,combinedBags);
    assert((bagIds==std::set<uint32_t>{10,12345}));
    assert(ParseBags(Json{{"bags",Json::array()}},"account-a","A").containers.empty());
    auto incomplete=bagSummary;incomplete["bags"][2]["size"]=3;
    bool rejectedPartial=false;try{ParseBags(incomplete,"account-a","A");}catch(...){rejectedPartial=true;}assert(rejectedPartial);
    bool badBags=false;try{ParseBags(Json{{"bags",nullptr}},"account-a","A");}catch(...){badBags=true;}assert(badBags);
    auto laterBag=bag[0];laterBag.position="10/0";assert(LocationLess(bag[0],laterBag));
    laterBag.position="2/10";assert(LocationLess(bag[0],laterBag));
    auto shared=rows[0];shared.scope="Shared inventory";shared.position="7";
    assert(LocationLabel(shared)=="Shared inventory / Slot 8");
    auto malformed=rows[0];malformed.position="30/0";
    assert(LocationLabel(malformed)=="Bank"&&LocationLess(rows[0],malformed));
    for(auto bad:{"","-1","4294967295","99999999999999","1x"," 1"}){
        malformed.position=bad;assert(LocationLabel(malformed)=="Bank");
    }
    malformed=bag[0];malformed.position="2/";assert(LocationLabel(malformed)=="Bags / A");
    auto equipment=bag[0];equipment.scope="Equipment";equipment.position="3/WeaponA1";
    assert(LocationLabel(equipment)=="Equipment / A / WeaponA1");
    auto materialLocation=rows[0];materialLocation.scope="Materials";
    assert(LocationLabel(materialLocation)=="Materials");
    auto armoryLocation=rows[0];armoryLocation.scope="Legendary Armory";
    assert(LocationLabel(armoryLocation)=="Legendary Armory");
    assert(Accessibility(rows[0],"account-b","B",false)==Access::Unknown);
    assert(Accessibility(rows[0],"account-b","B",true)==Access::Transferable);
    assert(Accessibility(rows[1],"account-b","B",true)==Access::Restricted);
    assert(Accessibility(rows[2],"account-a","B",true)==Access::Restricted);
    assert(Accessibility(rows[2],"account-a","A",true)==Access::Available);
    assert(Match("Superior Sigil of Force",10,"sigil force")&&Match("",10,"10"));
    Record(root,{"account-a","Bank","","Ready",100,100},&allRows);
    StoreNames(root,Json::array({Json{{"id",10},{"name","Item"},{"icon","https://example.test/icon.png"},{"description","Test description"},{"details",{{"type","Focus"}}},{"flags",Json::array()}}}));
    auto presentation=Read(root).metadata.at(10);assert(presentation.complete&&presentation.icon=="https://example.test/icon.png"&&presentation.description=="Test description"&&presentation.details.at("type")=="Focus");
    assert(Cache::MissingInventoryItemMetadata(root,{10,999})==std::vector<uint32_t>{999});
    // Full details without binding evidence remain incomplete for Inventory.
    auto unbound=Json::array({Json{{"id",998},{"name","Flags unknown"}}});
    auto initialAccepted=Json::array();
    assert(Cache::WriteItemObservations(root,unbound,Cache::ReferenceSnapshotTime(),initialAccepted));
    assert(Cache::MissingInventoryItemMetadata(root,{10,998})==std::vector<uint32_t>{998});
    // The Native Inventory producer shares item row ownership with direct and Commerce writers.
    const auto newer=Cache::ReferenceSnapshotTime(),older=newer-1;
    auto observations=Json::array({Json{{"id",10},{"name","New item"},{"flags",Json::array({"AccountBound"})}}});
    assert(StoreNames(root,observations,newer).size()==1);
    auto delayed=observations;delayed[0]["name"]="Old item";delayed[0]["flags"]=Json::array();
    auto accepted=Json::array();
    assert(Cache::WriteItemObservations(root,delayed,older,accepted)&&accepted.empty());
    auto itemRows=Cache::ReadItems(root,Cache::ItemDataset::Details);
    assert(itemRows&&itemRows->at(0).at("name")=="New item"&&Read(root).flags.at(10).accountBound);
    auto latest=delayed;latest[0]["name"]="Latest item";
    assert(Cache::WriteItemObservations(root,latest,Cache::ReferenceSnapshotTime(),accepted)&&accepted.size()==1);
    assert(!Read(root).flags.at(10).accountBound);
    auto other=ParseArray(Json::parse(R"([{"id":10,"count":3}])"),"account-b","Bank");
    Record(root,{"account-b","Bank","","Ready",100,100},&other);
    Record(root,{"account-a","Bank","","HTTP 503",101,0});
    auto v=Read(root);assert(v.rows.size()==4&&v.states.size()==2&&v.states[0].success==100);
    bool rejected=false;try{Record(root,{"account-a","Bank","","Ready",102,102},&other);}catch(...){rejected=true;}
    assert(rejected&&Read(root).rows.size()==4);
    std::vector<Slot> empty;
    Record(root,{"account-a","Bank","","Ready",103,103},&empty);
    assert(Read(root).rows.size()==1);
    Record(root,{"account-a","Bank","","Ready",102,102},&rows);
    assert(Read(root).rows.size()==1);
    rejected=false;try{ParseArray(Json::parse(R"([{"id":10}])"),"account-a","Bank");}catch(...){rejected=true;}
    assert(rejected);
    for(const auto* scope:{"Bank","Shared inventory","Delivery box"}){
        auto evidence=ParseArray(Json::parse(R"([null,{"id":777,"count":0},{"id":10,"count":1},null])"),"zero-test",scope);
        assert(evidence.size()==4&&evidence[0].id==0&&evidence[1].id==777&&evidence[1].count==0&&evidence[3].id==0);
        std::set<uint32_t> ids;CollectItemIds(ids,evidence);assert((ids==std::set<uint32_t>{10}));
        assert(Record(root+"-zero",{"zero-test",scope,"","Ready",200,200},&evidence,nullptr,nullptr,0,nullptr,nullptr,200000002));
        {
            Cache::AccountCacheConnection db(AlterEgo::Storage::Paths(root+"-zero").AccountCache().u8string(),Database::Connection::OpenMode::Existing);
            auto q=db.Prepare("SELECT count(*) FROM native_inventory_slots WHERE account='zero-test' AND scope=? AND quantity=0");
            q.Bind(1,scope);assert(q.Step()&&q.Integer(0)==3);
        }
        const auto projected=Read(root+"-zero");
        assert(projected.rows.size()==1&&projected.nonStock.size()==3);
        assert(std::count_if(projected.nonStock.begin(),projected.nonStock.end(),[](const Row& row){return row.slot.id==777&&row.slot.count==0&&row.slot.position=="1";})==1);
        assert(Record(root+"-zero",{"zero-test",scope,"","HTTP 503",200,0}));
        assert(Read(root+"-zero").nonStock.size()==3); // failed retrieval preserves evidence
        std::vector<Slot> emptyEvidence;
        assert(!Record(root+"-zero",{"zero-test",scope,"","Ready",200,200},&emptyEvidence,nullptr,nullptr,0,nullptr,nullptr,200000001));
        assert(Record(root+"-zero",{"zero-test",scope,"","Ready",201,201},&emptyEvidence,nullptr,nullptr,0,nullptr,nullptr,201000001));
        assert(Read(root+"-zero").nonStock.empty());
    }
    {
        const auto r=root+"-zero";
        auto bagEvidence=ParseBags(Json::parse(R"({"bags":[{"id":999,"size":3,"inventory":[null,{"id":777,"count":0,"upgrades":[456],"infusions":[],"binding":"Account","charges":0},null]}]})"),"zero-test","Hero");
        std::set<uint32_t> ids;CollectItemIds(ids,bagEvidence);
        assert((ids==std::set<uint32_t>{999})&&bagEvidence.slots.size()==3);
        assert(Record(r,{"zero-test","Bags","Hero","Ready",202,202},&bagEvidence.slots,&bagEvidence.containers,nullptr,0,nullptr,nullptr,202000001));
        const auto bagView=Read(r);
        assert(bagView.rows.size()==1&&bagView.nonStock.size()==3); // equipped container only, not a zero item or its sockets
        assert(bagView.bags.size()==1&&bagView.bags.front().container.capacity==3);
        for(const auto& row:bagView.nonStock)assert(row.slot.character=="Hero"&&row.slot.position.rfind("0/",0)==0);
        const auto bagSections=PhysicalSections(bagView,{"zero-test","Hero","Bags"});
        assert(bagSections.size()==2&&bagSections[0].capacity==3&&bagSections[0].cells.size()==3);
        assert(bagSections[1].key=="equipped-bags"&&EquippedBagObservation(bagSections[1].cells.front()->slot));
        assert(bagSections[0].cells[0]->slot.id==0&&bagSections[0].cells[1]->slot.id==777&&bagSections[0].cells[1]->slot.count==0);
        const auto joined=PhysicalSections(bagView,{"zero-test","Hero","Bags"},true);
        assert(joined.size()==2&&joined[0].cells.size()==3&&joined[1].key=="equipped-bags");
        Cache::AccountCacheConnection db(AlterEgo::Storage::Paths(r).AccountCache().u8string(),Database::Connection::OpenMode::Existing);
        assert(db.Scalar("SELECT count(*) FROM native_inventory_slots WHERE scope='Bags' AND item_id IS NULL")==2);
        assert(db.Scalar("SELECT count(*) FROM native_inventory_source_values WHERE scope='Bags' AND key='infusions' AND kind='array'")==1);
        assert(db.Scalar("SELECT count(*) FROM native_inventory_source_values WHERE scope='Bags' AND key='charges' AND number_value=0")==1);
        assert(db.Scalar("SELECT count(*) FROM native_inventory_sockets WHERE scope='Bags'")==1);
        assert(db.Scalar("SELECT observed_us FROM native_inventory_slot_stamps WHERE scope='Bags'")==202000001);
        db.Exec("DELETE FROM native_inventory_scopes WHERE account='zero-test'");
        assert(db.Scalar("SELECT count(*) FROM native_inventory_slots")==0);
        assert(db.Scalar("SELECT count(*) FROM native_inventory_slot_stamps")==0);
        assert(db.Scalar("SELECT count(*) FROM native_inventory_sockets")==0);
        assert(db.Scalar("SELECT count(*) FROM native_inventory_source_values")==0);
    }
    std::filesystem::remove_all(root+"-zero");
    {
        namespace S=AlterEgo::NativeAccounts::InventorySource;
        TestSupport::ScratchDirectory fixture("ae-material-semantic");
        const auto r=fixture.dir.string();
        using Stage=AccountTransport::StorageStage;
        assert(AccountTransport::StorageFailure(Stage::Retrieval,"HTTP 503")=="HTTP 503");
        assert(AccountTransport::StorageFailure(Stage::Retrieval,"HTTP private payload")=="Response retrieval or decoding failed");
        assert(AccountTransport::StorageFailure(Stage::Persistence,"private database path")=="Storage write failed; retry refresh");
        assert(AccountTransport::StorageFailure(Stage::Validation,"private payload")=="Validation failed: invalid or incomplete storage data");
        assert(AccountTransport::StorageFailure(Stage::Publication,"private payload")=="Inventory publication failed; retry refresh");
        for(const auto* bad:{R"([{"id":0,"count":0}])",R"([{"id":-1,"count":0}])",R"([{"count":0}])"}){
            bool invalid=false;
            try{ParseArray(Json::parse(bad),"A","Materials",{},{},false);}
            catch(const std::exception& e){invalid=AccountTransport::StorageFailure(Stage::Validation,e.what())=="Validation failed: invalid material item ID";}
            assert(invalid);
        }
        for(const auto* bad:{R"([{"id":42,"count":-1}])",R"([{"id":42,"count":0.0}])",R"([{"id":42}])"}){
            bool invalid=false;
            try{ParseArray(Json::parse(bad),"A","Materials",{},{},false);}
            catch(const std::exception& e){invalid=AccountTransport::StorageFailure(Stage::Validation,e.what())=="Validation failed: invalid material quantity";}
            assert(invalid);
        }
        auto optionalCategory=ParseArray(Json::parse(R"([{"id":42,"count":0,"category":"unknown"}])"),"A","Materials",{},{},false);
        assert(optionalCategory.size()==1&&optionalCategory[0].count==0&&optionalCategory[0].sourceDetails.empty());
        auto good=ParseArray(Json::parse(R"([{"id":42,"count":3},{"id":43,"count":0}])"),"A","Materials",{},{},false);
        assert(Record(r,{"A","Materials","","Ready",100,100},&good));
        // Recover the pre-D10 API contract: repeated rows retain their
        // distinct source positions, quantities, and optional categories.
        auto repeated=ParseArray(Json::parse(R"([{"id":42,"count":3,"category":5},{"id":42,"count":2,"category":6},null,{"id":42,"count":0,"category":7},{"id":43,"count":0}])"),"A","Materials",{},{},false);
        assert(repeated.size()==4&&repeated[0].position=="0"&&repeated[1].position=="1"&&repeated[2].position=="3"&&repeated[2].count==0);
        assert(Record(r,{"A","Materials","","Ready",101,101},&repeated));
        {
            auto restored=ReadPrivate(r);
            assert(restored.states.size()==1&&restored.states[0].status=="Ready"&&restored.states[0].success==101);
            assert(restored.rows.size()==2&&restored.nonStock.size()==2);
            assert(restored.rows[0].materialCategory==5&&restored.rows[1].materialCategory==6);
            S::ReadModel view;view.inventory=std::move(restored);
            view.accounts.push_back({"A","A","",{"account","inventories","characters"}});
            view.inventory.flags[42]=ItemFlags{true,false,false,false};
            S::ReindexView(view);
            assert(S::StoredScopeReady(view,"A","Materials",""));
            const auto stock=S::EvaluateLooseStock(view,42,"A","",-1,S::SelectLiveStock(view,{}),
                [&](const std::string& scope,const std::string& name,std::optional<int64_t>){
                    return S::StoredScopeReady(view,"A",scope,name);
                });
            assert(stock.count==5);
        }
        // Existing rows remain available even if the previous binary
        // rejected a later valid payload; never advance its success clock.
        assert(Record(r,{"A","Materials","","Validation failed: duplicate material ID",102,0}));
        auto retainedMaterial=ReadPrivate(r);
        assert(retainedMaterial.states[0].status=="Ready"&&retainedMaterial.states[0].success==101&&retainedMaterial.states[0].attempted==102);
        assert(retainedMaterial.rows.size()==2&&retainedMaterial.nonStock.size()==2);
        assert(Record(r,{"A","Materials","","Ready",103,103},&good));
        const auto recovered=ReadPrivate(r);
        assert(recovered.states[0].status=="Ready"&&recovered.states[0].success==103);
        assert(recovered.rows.size()==1&&recovered.rows[0].slot.count==3);
        // Realistic complete synthetic material response: many observed zeros.
        Json bulk=Json::array();
        for(uint32_t id=1000;id<2500;++id)bulk.push_back(Json{{"id",id},{"count",0},{"category",5}});
        const auto retrieve=[&](int64_t stamp,int64_t quantity){
            bulk[0]["count"]=quantity;
            const auto decoded=AccountTransport::Decode({200,bulk.dump(),true,Skinventory::HttpDisposition::Attempted});
            auto rows=ParseArray(decoded,"B","Materials",{},{},false);
            assert(rows.size()==1500);
            assert(Record(r,{"B","Materials","","Ready",stamp,stamp},&rows));
            auto projection=ReadPrivate(r);
            const auto inB=[](const Row& row){return row.slot.account=="B";};
            assert(std::count_if(projection.rows.begin(),projection.rows.end(),inB)==(quantity>0?1:0));
            assert(std::count_if(projection.nonStock.begin(),projection.nonStock.end(),inB)==(quantity>0?1499:1500));
        };
        retrieve(103,7);retrieve(104,0);
        assert(Record(r,{"B","Materials","",AccountTransport::StorageFailure(Stage::Validation,"Invalid material quantity"),105,0}));
        const auto retained=ReadPrivate(r);
        const auto b=std::find_if(retained.states.begin(),retained.states.end(),[](const auto& s){return s.account=="B";});
        assert(b!=retained.states.end()&&b->success==104&&b->status=="Validation failed: invalid material quantity");
        retrieve(106,7);
    }
    auto material=ParseArray(Json::parse(R"([{"id":10,"count":1}])"),"account-a","Materials",{}, {},false);
    assert(material[0].binding==Binding::Unknown);
    {
        const auto r=root+"-extra-storage";
        auto mats=ParseArray(Json::parse(R"([{"id":10,"count":1,"category":5},{"id":11,"count":0,"category":0},{"id":12,"count":2,"category":null},{"id":13,"count":1}])"),"extra","Materials",{},{},false);
        assert(mats.size()==4&&mats[1].count==0&&mats[3].sourceDetails.empty());
        assert(Record(r,{"extra","Materials","","Ready",100,100},&mats));
        auto armory=ParseArmory(Json::parse(R"([{"id":20,"count":0},{"id":21,"count":2}])"),"extra");
        assert(armory.size()==2&&armory[0].count==0);
        std::set<uint32_t> requested;CollectItemIds(requested,mats);CollectItemIds(requested,armory);
        assert((requested==std::set<uint32_t>{10,12,13,21}));
        bool duplicate=false;try{ParseArmory(Json::parse(R"([{"id":20,"count":0},{"id":20,"count":1}])"),"extra");}catch(...){duplicate=true;}assert(duplicate);
        assert(Record(r,{"extra","Legendary Armory","","Ready",100,100},&armory));
        auto delivery=Json::parse(R"({"coins":0,"items":[{"id":90,"count":1}]})");
        auto items=ParseArray(delivery.at("items"),"extra","Delivery box",{},{},false);
        auto coins=ParseDeliveryCoins(delivery,100000001);assert(coins&&coins->value==0);
        auto save=[&](int64_t time,const DeliveryCoins* c){return Record(r,{"extra","Delivery box","","Ready",time,time},&items,nullptr,nullptr,0,nullptr,c);};
        assert(save(100,&*coins));
        auto missing=ParseDeliveryCoins(Json{{"items",Json::array()}},100000002);assert(!missing&&save(101,nullptr));
        assert(Record(r,{"extra","Delivery box","","HTTP 503",102,0}));
        const auto path=AlterEgo::Storage::Paths(r).AccountCache().u8string();
        {
            Cache::AccountCacheConnection db(path,Database::Connection::OpenMode::Existing);
            assert(db.Scalar("SELECT count(*) FROM native_inventory_slots WHERE quantity=0")==2);
            assert(db.Scalar("SELECT count(*) FROM native_inventory_source_values WHERE scope='Materials' AND key='category'")==3);
            assert(db.Scalar("SELECT count(*) FROM native_inventory_source_values WHERE scope='Materials' AND kind='number' AND number_value=0")==1);
            assert(db.Scalar("SELECT count(*) FROM native_inventory_source_values WHERE scope='Materials' AND kind='null'")==1);
            assert(db.Scalar("SELECT count(*) FROM native_delivery_coins WHERE observed_us=100000001 AND value=0")==1);
        }
        auto oldCoins=ParseDeliveryCoins(Json{{"coins",100}},100000000);assert(save(103,&*oldCoins));
        auto view=Read(r);assert(view.rows.size()==5&&view.nonStock.size()==2); // zero material and Armory evidence never appear as stock
        const auto mat=std::find_if(view.rows.begin(),view.rows.end(),[](const Row& row){return row.slot.scope=="Materials"&&row.slot.id==10;});
        assert(mat!=view.rows.end()&&mat->materialCategory==5);
        const auto zeroMat=std::find_if(view.nonStock.begin(),view.nonStock.end(),[](const Row& row){return row.slot.scope=="Materials"&&row.slot.id==11;});
        assert(zeroMat!=view.nonStock.end()&&zeroMat->materialCategory==0);
        for(const auto& row:view.rows)if(row.slot.scope=="Materials"&&row.slot.id!=10)assert(!row.materialCategory);
        view.materialCategories[5]={"Named category",2,{{10,0}}};
        view.materialCategories[0]={"Earlier category",1,{{11,0}}};
        const auto materialSections=PhysicalSections(view,{"extra",{},"Materials"});
        assert(materialSections.size()==3&&materialSections[0].label=="Earlier category"&&materialSections[1].label=="Named category");
        assert(materialSections[0].cells.front()->slot.id==11&&materialSections[0].cells.front()->slot.count==0);
        auto latest=ParseDeliveryCoins(Json{{"coins",nullptr}},104000001);assert(save(104,&*latest));
        {
            Cache::AccountCacheConnection db(path,Database::Connection::OpenMode::Existing);
            assert(db.Scalar("SELECT count(*) FROM native_delivery_coins WHERE observed_us=104000001 AND value IS NULL")==1);
            db.Exec("DELETE FROM native_inventory_scopes WHERE account='extra' AND scope='Delivery box'");
            assert(db.Scalar("SELECT count(*) FROM native_delivery_coins")==0);
        }
        std::filesystem::remove_all(r);
    }
    StoreRoster(root,"account-a",{"A","B"},100);StoreRoster(root,"account-b",{"C"},100);
    auto bags=combinedBags.slots;
    auto containers=combinedBags.containers;
    assert(Record(root,{"account-a","Bags","A","Ready",101,101},&bags,&containers));
    auto observed=Read(root);assert(observed.bags.size()==3);
    auto physicalBag=std::find_if(observed.rows.begin(),observed.rows.end(),[](const Row& r){return EquippedBagObservation(r.slot);});
    assert(physicalBag!=observed.rows.end()&&physicalBag->slot.id==12345&&physicalBag->slot.count==1&&physicalBag->slot.bagCapacity==2);
    assert(!InstalledObservation(physicalBag->slot)&&physicalBag->slot.binding==Binding::Unknown);
    assert(LocationLabel(physicalBag->slot)=="Bags / A / Bag 3 / Equipped (2 slots)");
     assert(LocationLabel(physicalBag->slot,true,false)=="Bags / A / Bag 3 / Equipped");
    auto candidate=physicalBag->slot;candidate.binding=Binding::Unbound;
    assert(!UsableLoose(candidate,"account-a","A",ItemFlags{true,false,false,false},true));
    assert(!PotentiallySellable(candidate,ItemFlags{true,false,false,false},true));
    assert(Accessibility(candidate,"account-a","A",true)==Access::Unknown);
    auto repeated=containers;repeated[0]={0,12345,2};
    assert(Record(root,{"account-a","Bags","A","Ready",102,102},&bags,&repeated));
    observed=Read(root);assert(std::count_if(observed.rows.begin(),observed.rows.end(),[](const Row& r){return EquippedBagObservation(r.slot);})==2);
    assert(!Record(root,{"account-a","Bags","A","Ready",101,101},&bags,&containers));
    assert(Record(root,{"account-a","Bags","A","HTTP 503",103,0}));
    assert(Read(root).bags[0].container.item==12345);
    assert(Record(root,{"account-a","Bags","A","Ready",104,104},&bags,&containers));
    assert(!Read(root).bags[0].container.item);
    StoreRoster(root,"account-a",{"B"},105);assert(Read(root).bags.empty());
    v=Read(root);assert(v.rows.size()==1&&v.rosters.at("account-a").count("B")&&v.rosters.at("account-b").count("C"));
    // Late success AND failure cannot recreate a pruned character scope.
    assert(!Record(root,{"account-a","Bags","A","Ready",106,106},&bags,&containers));
    assert(!Record(root,{"account-a","Bags","A","HTTP 503",107,0}));
    assert(!StoreRoster(root,"account-a",{"A","B"},101,100));
    v=Read(root);assert(v.rows.size()==1&&v.rosters.at("account-a")==std::set<std::string>{"B"});
    bool rosterFresh=false;for(const auto& st:v.states)if(st.account=="account-a"&&st.scope=="Roster")rosterFresh=st.status=="Ready"&&st.attempted==105&&st.success==105;
    assert(rosterFresh);
    assert(StoreRoster(root,"account-empty",{},103,102));
    assert(ReadRoster(root,"account-empty").has_value()&&ReadRoster(root,"account-empty")->empty());
    assert(!ReadRoster(root,"unknown-account"));
    assert(!Record(root,{"account-empty","Equipment","Gone","Failed",104,0}));
    auto equipped=ParseEquipment(Json::parse(R"({"equipment":[{"id":20,"location":"Equipped","slot":"WeaponA1","tabs":[1,2,3],"upgrades":[30],"infusions":[31]},{"id":20,"location":"Armory","tabs":[4]},{"id":21,"location":"EquippedFromLegendaryArmory","tabs":[1]},{"id":22,"slot":"Pick","charges":50}]})"),"account-a","B");
    assert(equipped.size()==5&&equipped[0].count==1&&equipped[1].count==1&&equipped[2].charges==50);
    assert(InstalledObservation(equipped[3])&&equipped[3].id==30&&equipped[3].count==1);
    assert(InstalledObservation(equipped[4])&&equipped[4].id==31&&equipped[4].count==1);
    assert(!UsableLoose(equipped[3],"account-a","B",{},true));
    // Repeated templates share the physical upgrade pool; a second character
    // must retain a distinct account-qualified observation.
    const auto rune=74978u;
    Json fixture=Json::array();
    for(int tab=1;tab<=2;++tab)for(int slot=1;slot<=6;++slot)
        fixture.push_back({{"id",1000+slot},{"location",tab==1?"EquippedFromLegendaryArmory":"LegendaryArmory"},{"tabs",Json::array({tab})},{"upgrades",Json::array({rune})}});
    fixture.push_back({{"id",rune},{"location","Armory"},{"count",2}});
    auto mixed=ParseEquipment(Json{{"equipment",fixture}},"account-a","B");
    assert(mixed.size()==2&&mixed[0].id==rune&&mixed[0].count==2);
    assert(InstalledObservation(mixed[1])&&mixed[1].id==rune&&mixed[1].count==6);
    assert(LocationLabel(mixed[1])=="Equipment / B / Installed (observed)");
    assert(LocationLabel(mixed[1],false)=="Equipment / B / Installed");
    fixture.erase(fixture.end()-1);
    auto pure=ParseEquipment(Json{{"equipment",fixture}},"account-a","C");
    assert(pure.size()==1&&pure[0].count==6&&pure[0].character=="C");
    // Reduced fixtures derived from live physical equipment responses:
    // five sockets in inactive ordinary armor plus one standalone rune;
    // one shared aquatic helm plus a distinct six-rune inactive stack.
    const auto runeTotal=[&](const Json& rows){
        int64_t n=0;
        for(const auto& s:ParseEquipment(Json{{"equipment",rows}},"account-a","Hero"))
            if(s.id==rune)n+=s.count;
        return n;
    };
    Json mixedInactive=Json::array({Json{{"id",rune},{"count",1},{"location","Armory"},{"tabs",Json::array({1})}}});
    for(int i=0;i<5;++i)mixedInactive.push_back({{"id",2000+i},{"count",1},{"location","Armory"},{"tabs",Json::array({1})},{"upgrades",Json::array({rune})}});
    assert(runeTotal(mixedInactive)==6);
    const Json aquaticAndStack=Json::array({
        Json{{"id",3001},{"slot","HelmAquatic"},{"location","Equipped"},{"tabs",Json::array({1,2})},{"upgrades",Json::array({rune})}},
        Json{{"id",rune},{"count",6},{"location","Armory"},{"tabs",Json::array({2})}}
    });
    assert(runeTotal(aquaticAndStack)==7);
    fixture.push_back(aquaticAndStack[0]);
    assert(runeTotal(fixture)==7);
    assert(runeTotal(fixture)+runeTotal(mixedInactive)+runeTotal(aquaticAndStack)==20);
    // A tab-only legendary reference can overlap explicit standalone stock,
    // but must never subtract an independently installed ordinary socket.
    Json ambiguous=aquaticAndStack;
    ambiguous.push_back({{"id",4001},{"location","LegendaryArmory"},{"tabs",Json::array({2})},{"upgrades",Json::array({rune})}});
    assert(runeTotal(ambiguous)==7);
    const auto allSockets=ParseEquipment(Json::parse(R"({"equipment":[{"id":100,"slot":"WeaponA1","location":"Equipped","upgrades":[201,202],"infusions":[301,301]},{"id":101,"slot":"Amulet","location":"EquippedFromLegendaryArmory","tabs":[1],"infusions":[302]},{"id":102,"slot":"Sickle","location":"Equipped","upgrades":[401]},{"id":103,"slot":"Axe","location":"Equipped","upgrades":[401]},{"id":104,"slot":"Pick","location":"Equipped","upgrades":[401]}]})"),"account-a","Hero");
    SocketCounts seenSockets;
    for(const auto& s:allSockets)if(InstalledObservation(s))AddSocketCount(seenSockets,s.id,s.count);
    assert(seenSockets.size()==5&&seenSockets.at(201)==1&&seenSockets.at(202)==1&&seenSockets.at(301)==2&&seenSockets.at(302)==1&&seenSockets.at(401)==3);
    const auto bankSockets=ParseArray(Json::parse(R"([null,{"id":20,"count":1,"upgrades":[30,30],"infusions":[31]}])"),"account-a","Bank");
    assert(bankSockets.size()==5&&bankSockets.front().id==0&&bankSockets.back().id==20);
    assert(LocationLabel(bankSockets[1])=="Bank / Tab 1 / Slot 2 / Installed (observed)");
    assert(LocationLabel(bankSockets[1],false)=="Bank / Tab 1 / Slot 2 / Installed");
    assert(!UsableLoose(bankSockets[1],"account-a","B",{},true));
    assert(!PotentiallySellable(bankSockets[1],ItemFlags{true,false,false,false},true));
    Record(root,{"account-a","Equipment","B","Ready",103,103},&equipped);
    v=Read(root);bool socket=false;for(const auto& row:v.rows)if(row.slot.id==20&&!row.slot.upgrades.empty())socket=row.slot.upgrades[0]==30&&row.slot.infusions[0]==31;
    assert(socket);
    auto armory=ParseArmory(Json::parse(R"([{"id":21,"count":2}])"),"account-a");
    assert(armory.size()==1&&armory[0].binding==Binding::Account&&armory[0].count==2);
    {
        const auto upgrades=ParseEquipment(Json::parse(R"({"equipment":[{"id":21,"location":"EquippedFromLegendaryArmory","tabs":[1],"upgrades":[30]}]})"),"socket-account","Hero");
        const auto unlocked=ParseArmory(Json::parse(R"([{"id":30,"count":6}])"),"socket-account");
        assert(Record(root,{"socket-account","Equipment","Hero","Ready",110,110},&upgrades));
        assert(Record(root,{"socket-account","Legendary Armory","","Ready",110,110},&unlocked));
        auto observed=Read(root);int64_t total=0;
        for(const auto& row:observed.rows)if(row.slot.account=="socket-account"&&row.slot.id==30)total+=row.slot.count;
        assert(total==6);
    }
    {
        namespace N=NativeProgress;namespace R=AlterEgo::RefreshStatus;namespace F=AlterEgo::RefreshEngine;
        constexpr int64_t now=5000;
        std::mutex mutex;std::map<std::string,N::AchievementEntry> entries;
        auto& a=entries["A"];a.epoch=4;a.failedAt=now-10;a.error="HTTP 503";
        auto& b=entries["B"];b.epoch=5;b.failedAt=now-20;b.error="HTTP 429";
        const auto inspect=[&](const std::string& account,uint64_t epoch){
            return N::TryInspectAchievementOwner(mutex,entries,account,[&]()->std::optional<uint64_t>{return epoch;},now-1000,600,0,now);
        };
        auto original=R::TimedScope(now-1000,0,now,600,true);
        auto scope=original;N::ApplyAchievementOwnerEvidence(scope,inspect("A",4));
        assert(scope.failed&&scope.error=="HTTP 503"&&scope.attempt==now-10&&scope.eligibility.reason==F::WaitReason::Retry);
        auto other=original;N::ApplyAchievementOwnerEvidence(other,inspect("B",5));assert(other.error=="HTTP 429");
        auto changed=original;N::ApplyAchievementOwnerEvidence(changed,inspect("A",6));assert(!changed.failed&&changed.eligibility.due);
        auto missing=original;N::ApplyAchievementOwnerEvidence(missing,inspect("C",4));assert(!missing.failed);
        std::atomic<bool> held{false},release{false};
        std::thread worker([&]{std::lock_guard<std::mutex> lock(mutex);held=true;while(!release.load())std::this_thread::yield();});
        while(!held.load())std::this_thread::yield();
        const auto contended=inspect("A",4);release=true;worker.join();
        auto unknown=original;N::ApplyAchievementOwnerEvidence(unknown,contended);
        assert(!contended&&!unknown.failed&&!unknown.demandAllowed&&R::Project(unknown,now)==R::Kind::Scheduled);
        a.deferredUntil=now+5;
        auto retained=original;N::ApplyAchievementOwnerEvidence(retained,inspect("A",4));
        assert(retained.failed&&retained.eligibility.reason==F::WaitReason::Retry);
        a.failedAt=0;a.error.clear();
        auto neutral=original;N::ApplyAchievementOwnerEvidence(neutral,inspect("A",4));
        assert(!neutral.failed&&neutral.eligibility.reason==F::WaitReason::Stagger);
        auto local=original;local.failed=true;local.error="Local publication failed";
        a.deferredUntil=0;
        a.snapshot=std::make_shared<const AlterEgo::Cache::AchievementSnapshot>(N::ParseAchievements(Json::array(),now,now*1000000));
        N::ApplyAchievementOwnerEvidence(local,inspect("A",4));
        assert(local.failed&&local.error=="Local publication failed"&&local.success==original.success&&local.eligibility.due);
        auto recovered=original;N::ApplyAchievementOwnerEvidence(recovered,inspect("A",4));
        assert(!recovered.failed&&recovered.success==original.success);
    }
    const auto progress=NativeProgress::ParseAchievements(Json::parse(R"([{"id":1,"current":2,"max":3,"done":false,"bits":[0,70]},{"id":2,"done":true,"repeated":4},{"id":3,"current":0,"max":0,"done":false,"repeated":0,"unlocked":false,"bits":[]}])"),500,500000001);
    assert(progress.entries.size()==3&&progress.entries.at(1).completed_bits.count(70)&&progress.entries.at(2).repeated==4);
    assert(progress.entries.at(1).sourceFields==19&&progress.entries.at(2).sourceFields==4&&progress.entries.at(3).sourceFields==31);
    {
        const auto r=root+"-achievement-source";const auto verified=Cache::AchievementSnapshotKind::Verified;
        assert(Cache::WriteAchievements(r,"source-account",progress,verified));
        auto raw=Cache::ReadAchievements(r,"source-account",verified);
        assert(raw&&raw->observedUs==500000001&&raw->entries.at(2).sourceFields==4&&raw->entries.at(3).sourceFields==31);
        assert(!raw->entries.at(3).unlocked&&raw->entries.at(3).completed_bits.empty());
        auto older=progress;older.observedUs=500000000;older.entries.clear();
        assert(!Cache::WriteAchievements(r,"source-account",older,verified));
        assert(!Cache::ReadAchievements(r,"source-account"));
        assert(Cache::WriteAchievements(r,"source-account",progress));
        const auto projection=Cache::ReadAchievements(r,"source-account");
        assert(projection&&projection->observedUs==500000001&&projection->entries.at(1).sourceFields==19);
        assert(projection->entries.at(3).sourceFields==31&&projection->entries.at(3).current==0&&!projection->entries.at(3).unlocked);
        assert(Cache::WriteAchievements(r,"projection-only",progress));
        assert(!Cache::ReadAchievements(r,"projection-only",verified));
        std::filesystem::remove_all(r);
    }
    rejected=false;try{NativeProgress::ParseAchievements(Json::parse(R"([{"id":1,"done":false},{"id":1,"done":true}])"),500);}catch(...){rejected=true;}assert(rejected);
    const auto special=NativeProgress::ParseVault(Json::parse(R"({"objectives":[{"id":9,"title":"Objective","track":"PvE","acclaim":100,"progress_current":1,"progress_complete":2,"claimed":false}]})"),true);
    assert(special.objectives.size()==1&&!special.objectives[0].isDone());
    rejected=false;try{NativeProgress::ParseVault(Json::parse(R"({"objectives":[]})"),false);}catch(...){rejected=true;}assert(rejected);
    assert(WalletMatchesFacets("",{},{},{},{},false));
    assert(WalletMatchesFacets("Wallet",{},{},{},{"Currency","Armor"},false));
    assert(!WalletMatchesFacets("Bank",{},{},{},{},false));
    assert(!WalletMatchesFacets("",{"A"},{},{},{},false));
    assert(!WalletMatchesFacets("",{},{"Unknown"},{},{},false));
    assert(!WalletMatchesFacets("",{},{},{"Basic"},{},false));
    assert(!WalletMatchesFacets("",{},{},{},{"Armor"},false));
    assert(!WalletMatchesFacets("",{},{},{},{},true));
    assert(WalletMatchesBalance(1,true,1)&&WalletMatchesBalance(1,false,2));
    assert(!WalletMatchesBalance(0,true,0)&&!WalletMatchesBalance(1,false,1)&&!WalletMatchesBalance(1,true,2));
    assert((SearchIdentity{false,10}!=SearchIdentity{true,10}));
    assert(WalletMatchesBalance(0,true,0,true)&&!WalletMatchesBalance(0,false,1,true));
    assert(ValidInventoryPresentation(0)&&ValidInventoryPresentation(1)&&ValidInventoryPresentation(2)&&!ValidInventoryPresentation(-1)&&!ValidInventoryPresentation(3));
    WalletRow alpha;alpha.name="Alpha";alpha.id=4;WalletRow beta;beta.name="Beta";beta.id=2;
    assert(CurrencyAlphabeticalLess(alpha,beta));
    // Shared wallet store: partial Live observations preserve missing
    // fields and do not create API freshness or duplicate account balances.
    {
        const auto r=root+"-live-wallet";
        const std::vector<CurrencyBalance> initial{{1,50},{2,9},{3,12}};
        RecordWallet(r,{"A","Wallet","","Ready",100,101},&initial,100000001);
        RecordWallet(r,{"B","Wallet","","Ready",100,101},&initial,100000001);
        assert(!RecordLiveWallet(r,"A",101000000,{{1,99}},[]{return false;}));
        assert(RecordLiveWallet(r,"A",101000001,{{1,0},{4,8}}));
        assert(!RecordLiveWallet(r,"A",100000000,{{1,99}}));
        assert(!RecordLiveWallet(r,"A",101000001,{{1,99}}));
        assert(!RecordLiveWallet(r,"A",102000000,{}));
        bool bad=false;try{RecordLiveWallet(r,"A",102000000,{{1,3},{1,4}});}catch(...){bad=true;}assert(bad);
        const auto snapshot=[&]{
            auto p=Read(r);std::map<std::pair<std::string,uint32_t>,WalletRow> result;
            for(const auto& row:p.wallet)assert(result.emplace(std::make_pair(row.account,row.id),row).second);
            return result;
        };
        auto balances=snapshot();
        assert(balances.size()==7&&balances.at({"A",1}).value==0&&balances.at({"A",1}).source==WalletEvidence::Live);
        assert(balances.at({"A",2}).value==9&&balances.at({"A",2}).source==WalletEvidence::Api);
        assert(balances.at({"B",1}).value==50);
        assert(LiveWallet::SelectBalance(&balances.at({"A",1}),true,false)==50);
        assert(LiveWallet::SelectBalance(&balances.at({"A",4}),true,false)==0);
        assert(LiveWallet::DisplayRow(balances.at({"A",4}),false)->value==8);
        assert(!LiveWallet::DisplayRow(balances.at({"A",4}),false,false));
        assert(!balances.at({"B",1}).apiFallback);
        assert(RecordLiveWallet(r,"A",101000002,{{1,7}}));
        assert(snapshot().at({"A",1}).value==7);
        assert(RecordLiveWallet(r,"A",101000003,{{1,0}}));
        assert(snapshot().at({"A",1}).value==0);
        assert(LiveWallet::SelectBalance(&snapshot().at({"A",1}),true,false)==50);
        const std::vector<CurrencyBalance> olderApi{{1,77},{2,21}};
        RecordWallet(r,{"A","Wallet","","Ready",100,102},&olderApi,100500000);
        balances=snapshot();
        assert(balances.at({"A",1}).value==0&&balances.at({"A",4}).value==8);
        assert(balances.at({"A",2}).value==21&&balances.count({"A",3})==0);
        assert(LiveWallet::SelectBalance(&balances.at({"A",1}),true,false)==77);
        assert(balances.at({"A",1}).apiFallback->observedUs==100500000);
        assert(LiveWallet::DisplayRow(balances.at({"A",4}),false)->value==8);
        assert(!LiveWallet::DisplayRow(balances.at({"A",4}),false,false));
        // The same immutable effective rows drive List/Groups and Physical.
        Projection p=Read(r);std::vector<WalletRow> selectedRows;
        for(const auto& winner:p.wallet)if(auto row=LiveWallet::DisplayRow(winner,false,false))selectedRows.push_back(*row);
        const auto groups=SearchInventory(p,{},{},"Wallet",{},{},{},{},0,0,false,true,true,
            [](const std::string& a){return a=="A";},[](const Row&){return true;},
            [](const GuildRow&){return true;},[](const WalletRow&){return true;},{},{},{},&selectedRows);
        assert(groups.size()==2);
        const auto physical=PreparePhysicalMatches(p,groups,{"A","","Wallet"},false,&selectedRows);
        assert(physical.wallet.size()==2&&physical.wallet[0]->value==77&&physical.wallet[1]->value==21);
        RecordWallet(r,{"A","Wallet","","Failed",103,0});
        balances=snapshot();assert(balances.at({"A",1}).observedUs==101000003);
        assert(!LiveWallet::SelectBalance(&balances.at({"A",1}),false,false));
        assert(LiveWallet::DisplayRow(balances.at({"A",1}),false)->value==0);
        assert(LiveWallet::DisplayRow(balances.at({"A",1}),false,false)->value==77);
        const auto path=AlterEgo::Storage::Paths(r).AccountCache().u8string();
        {
            Cache::AccountCacheConnection db(path,Database::Connection::OpenMode::Existing);
            assert(db.Scalar("SELECT success FROM native_inventory_scopes WHERE account='A' AND scope='Wallet'")==102);
            assert(db.Scalar("SELECT observed_us FROM native_wallet_api_observations WHERE account='A'")==100500000);
            db.Verify();
        }
        const std::vector<CurrencyBalance> equalApi{{1,18}};
        RecordWallet(r,{"A","Wallet","","Ready",104,105},&equalApi,101000003);
        balances=snapshot();
        assert(balances.at({"A",1}).value==0&&balances.at({"A",1}).observedUs==101000003);
        assert(LiveWallet::SelectBalance(&balances.at({"A",1}),true,true)==0);
        assert(LiveWallet::SelectBalance(&balances.at({"A",1}),true,false)==18);
        const std::vector<CurrencyBalance> newerApi{{1,19},{5,12}};
        RecordWallet(r,{"A","Wallet","","Ready",105,106},&newerApi,104000000);
        balances=snapshot();
        assert(balances.at({"A",1}).value==0&&balances.at({"A",1}).source==WalletEvidence::Live);
        assert(balances.at({"A",1}).apiFallback->observedUs==104000000);
        assert(LiveWallet::SelectBalance(&balances.at({"A",1}),true,true)==0);
        assert(LiveWallet::SelectBalance(&balances.at({"A",1}),true,false)==19);
        assert(LiveWallet::DisplayRow(balances.at({"A",1}),false)->value==0);
        assert(LiveWallet::DisplayRow(balances.at({"A",1}),false,false)->value==19);
        assert(balances.count({"A",2})==0&&balances.at({"A",4}).value==8);
        assert(LiveWallet::DisplayRow(balances.at({"A",4}),false)->value==8);
        assert(!LiveWallet::DisplayRow(balances.at({"A",4}),false,false));
        assert(RecordLiveWallet(r,"A",103999999,{{4,6},{5,0}}));
        balances=snapshot();
        assert(balances.at({"A",4}).value==6&&balances.at({"A",5}).value==0);
        assert(LiveWallet::SelectBalance(&balances.at({"A",5}),true,false)==12);
        assert(!RecordLiveWallet(r,"A",103999999,{{4,99},{5,99}}));
        RecordWallet(r,{"A","Wallet","","Ready",105,106},&equalApi,103999998);
        assert(LiveWallet::SelectBalance(&snapshot().at({"A",1}),true,false)==19);
        assert(RecordLiveWallet(r,"C",105000000,{{1,0}}));
        balances=snapshot();assert(balances.at({"C",1}).value==0&&balances.at({"C",1}).source==WalletEvidence::Live);
        assert(!LiveWallet::SelectBalance(&balances.at({"C",1}),true,false));
        {
            Cache::AccountCacheConnection db(path,Database::Connection::OpenMode::Existing);
            assert(db.Scalar("SELECT count(*) FROM native_inventory_scopes WHERE account='C' AND scope='Wallet'")==0);
            assert(db.Scalar("SELECT count(*) FROM native_wallet_api_observations WHERE account='C'")==0);
        }
        std::filesystem::remove_all(r);
    }
    {
        const auto r=root+"-complete-live-wallet";
        const std::vector<CurrencyBalance> initial{{1,9},{900,88}};
        RecordWallet(r,{"A","Wallet","","Ready",100,100},&initial,100000000);
        assert(RecordLiveWallet(r,"A",101000000,{{1,0}}, {},true));
        auto snapshot=Read(r);
        auto find=[&](uint32_t id)->const WalletRow&{
            auto it=std::find_if(snapshot.wallet.begin(),snapshot.wallet.end(),[&](const auto& row){return row.account=="A"&&row.id==id;});
            assert(it!=snapshot.wallet.end());return *it;
        };
        assert(LiveWallet::CompleteStamp(snapshot,"A")==101000000&&find(900).value==0);
        const std::vector<CurrencyBalance> late{{1,50},{900,70},{901,60},{4,23}};
        RecordWallet(r,{"A","Wallet","","Ready",102,102},&late,102000000);
        snapshot=Read(r);
        assert(find(1).value==0&&find(900).value==0&&find(901).value==0);
        assert(LiveWallet::DisplayRow(find(901),false)->source==WalletEvidence::Live);
        assert(LiveWallet::DisplayRow(find(901),false,false)->value==60);
        assert(find(4).source==WalletEvidence::Api&&find(4).value==23);
        namespace I=NativeAccounts::InventorySource;
        I::ReadModel model;model.inventory=snapshot;
        RefreshEngine::BalanceDemand needed;needed.currencies={901,902};
        assert(I::BalanceCoverage(model,"A","Wallet",needed,102)==101);
        needed.currencies.insert(4);
        assert(!I::BalanceCoverage(model,"A","Wallet",needed,102));
        assert(RecordLiveWallet(r,"A",103000000,{{1,2}}));
        snapshot=Read(r);
        assert(LiveWallet::CompleteStamp(snapshot,"A")==0&&find(901).value==0&&find(901).observedUs==101000000);
        assert(RecordLiveWallet(r,"A",104000000,{{1,2},{901,11}}, {},true));
        snapshot=Read(r);
        assert(find(901).value==11&&find(900).value==0);
        // Complete old provider receipt did not assert Gem absence. A new
        // explicit Gem row supersedes stale API and shares browse coverage.
        assert(find(4).source==WalletEvidence::Api&&find(4).value==23);
        assert(RecordLiveWallet(r,"A",105000000,{{1,2},{901,11},{4,19}}, {},true));
        snapshot=Read(r);model.inventory=snapshot;
        assert(find(4).source==WalletEvidence::Live&&find(4).value==19);
        assert(I::BalanceCoverage(model,"A","Wallet",needed,105)==105);
        assert(RecordLiveWallet(r,"A",106000000,{{1,2},{901,11},{4,0}}, {},true));
        snapshot=Read(r);model.inventory=snapshot;
        assert(find(4).source==WalletEvidence::Live&&find(4).value==0);
        assert(LiveWallet::DisplayRow(find(4),false)->value==0);
        assert(I::BalanceCoverage(model,"A","Wallet",needed,106)==106);
    }
    auto wallet=ParseWallet(Json::parse(R"([{"id":1,"value":123456},{"id":2,"value":0}])"));
    RecordWallet(root,{"account-a","Wallet","","Ready",200,200},&wallet);
    RecordWallet(root,{"account-a","Wallet","","Failed",201,0});
    const auto currencyStamp=Cache::ReferenceSnapshotTime();
    StoreCurrencies(root,Json::parse(R"([{"id":1,"name":"Coin","description":"","order":1,"icon":"https://render.guildwars2.com/file/test/1.png"}])"),currencyStamp);
    StoreCurrencies(root,Json::parse(R"([{"id":1,"name":"Stale coin","order":2,"icon":"old"}])"),currencyStamp-1);
    assert(!MissingCurrencyDefinitions(root,{1}));
    assert(MissingCurrencyDefinitions(root,{1,999999}));
    auto g=ParseGuild(Json::parse(R"([{"upgrade_id":2,"size":0,"coins":0,"inventory":[]},{"upgrade_id":1,"size":2,"coins":500,"inventory":[{"id":10,"count":4},null]}])"),"guild-a");
    assert(g.sections.size()==2&&g.sections[0].id=="2"&&g.sections[0].capacity==0&&g.sections[1].capacity==2);
    GuildRow gr;gr.id="guild-a";gr.name="Guild";gr.status="Ready";gr.attempted=200;gr.success=200;
    RecordGuild(root,gr,&g);StoreGuildAccess(root,"account-a",{"guild-a"},200);StoreGuildAccess(root,"account-b",{"guild-a"},200);
    v=Read(root);assert(v.guilds.size()==1&&v.guilds.at("guild-a").rows.size()==1&&v.guilds.at("guild-a").coins==500);
    assert(v.wallet.size()==2&&v.wallet.front().id==2&&v.wallet.front().value==0);
    assert((VerifiedGuildIds(v,{"account-a","account-b"})==std::set<std::string>{"guild-a"}));
    assert(VerifiedGuildIds(v,{}).empty());
    assert(GuildMatchesSelection("",false,false)&&GuildMatchesSelection("Guild bank",false,false));
    assert(!GuildMatchesSelection("Bank",false,false)&&!GuildMatchesSelection("",true,false)&&!GuildMatchesSelection("",false,true));
    auto failedAccess=v;
    for(auto& state:failedAccess.states)if(state.scope=="Guild access"&&state.account=="account-a")state.status="Failed";
    assert(VerifiedGuildIds(failedAccess,{"account-a"}).empty());
    assert((VerifiedGuildIds(failedAccess,{"account-a","account-b"})==std::set<std::string>{"guild-a"}));
    GroupTree emptyGuildTree;const auto guildPath=GuildGroupPath("guild-a");
    assert(GroupKey(guildPath)!=GroupKey({"guild-a",{},"Guild bank"}));
    emptyGuildTree.Add(guildPath,"Guild",false,{},"Guild Bank / Guild [G]",true);
    const auto guildLines=emptyGuildTree.Flatten({},true);
    assert(guildLines.size()==1&&guildLines.front().node->label=="Guild Bank / Guild [G]");
    const auto guildSections=PhysicalSections(v,GuildGroupPath("guild-a"));
    assert(guildSections.size()==2&&guildSections[0].key=="2"&&guildSections[0].cells.empty()&&guildSections[1].key=="1"&&guildSections[1].cells.size()==2);
    assert(guildSections[1].cells[0]->slot.id==10&&guildSections[1].cells[1]->slot.id==0);
    const auto& projectedGuild=v.guilds.at("guild-a");
    assert(projectedGuild.sections.size()==2&&projectedGuild.sections[0].id=="2"&&projectedGuild.sections[0].capacity==0&&projectedGuild.sections[1].id=="1"&&projectedGuild.sections[1].capacity==2);
    assert(projectedGuild.nonStock.size()==1&&projectedGuild.nonStock.front().slot.id==0&&projectedGuild.nonStock.front().slot.position=="1/1");
    // Actual separate files: private snapshot contains no reference tables;
    // public-only metadata can be missing without losing private amounts.
    {
        const auto paths=AlterEgo::Storage::Paths(root);
        Cache::AccountCacheConnection db(paths.AccountCache().u8string(),Database::Connection::OpenMode::Existing);
        assert(db.Scalar("SELECT count(*) FROM sqlite_schema WHERE name IN ('reference_items','native_currencies','native_item_flags')")==0);
        assert(db.Scalar("SELECT count(*) FROM native_guild_sections WHERE guild_id='guild-a'")==2);
        assert(db.Scalar("SELECT count(*) FROM native_guild_slots WHERE guild_id='guild-a' AND item_id IS NULL AND quantity=0")==1);
        assert(db.Scalar("SELECT count(*) FROM native_guild_sections WHERE ordinal=0 AND section='2' AND capacity=0 AND coins=0")==1);
        assert(db.Scalar("SELECT count(*) FROM native_guild_sections WHERE ordinal=1 AND section='1' AND capacity=2 AND coins=500")==1);
        auto raw=ReadPrivateProjection(db);
        assert(raw.wallet.size()==2&&raw.guilds.at("guild-a").rows.front().name.empty());
        assert(raw.guilds.at("guild-a").rows.front().slot.count==4);
        EnrichProjection(raw,{});
        assert(raw.wallet.size()==2&&raw.metadata.empty()&&raw.flags.empty());
        assert(raw.guilds.at("guild-a").rows.front().slot.count==4);
    }
    // Independently retained guild detail, even if no stash succeeds.
    {
        const auto r=root+"-guild-metadata";
        using Cache::PrivateObservations::CaptureGuild;
        const auto meta=Json::parse(R"({"id":"guild-a","name":"Guild","tag":"","emblem":{"background":{"id":4,"colors":[0,12]},"foreground":{"id":5,"colors":[]},"flags":["FlipBackgroundHorizontal"]}})");
        StoreGuildAccess(r,"account-a",{"guild-a"},200);
        StoreGuildAccess(r,"account-b",{"guild-a"},200);
        assert(CaptureGuild(r,"account-a","guild-a",meta,200000001));
        assert(!CaptureGuild(r,"account-a","wrong-guild",meta,200000002));
        assert(!CaptureGuild(r,"account-c","guild-a",meta,200000002));
        assert(CaptureGuild(r,"account-b","guild-a",Json{{"id","guild-a"},{"name","Other"}},200000002));
        assert(CaptureGuild(r,"account-a","guild-a",Json{{"id","guild-a"},{"name","old"}},200000000));
        assert(CaptureGuild(r,"account-a","guild-a",Json{{"id","guild-a"},{"name",7},{"tag",nullptr}},200000003));
        StoreGuildAccess(r,"account-a",{"guild-a"},201);
        GuildRow unavailable;unavailable.id="guild-a";unavailable.status="Guild stash unavailable";unavailable.attempted=201;
        RecordGuild(r,unavailable);
        const auto path=AlterEgo::Storage::Paths(r).AccountCache().u8string();
        {
            Cache::AccountCacheConnection db(path,Database::Connection::OpenMode::Existing);
            assert(db.Scalar("SELECT count(*) FROM native_guild_metadata_values WHERE account='account-a' AND field='name' AND text_value='Guild'")==1);
            assert(db.Scalar("SELECT count(*) FROM native_guild_metadata_values WHERE account='account-a' AND field='tag' AND kind='null'")==1);
            assert(db.Scalar("SELECT count(*) FROM native_guild_metadata_values WHERE account='account-a' AND key='emblem.background.colors' AND ordinal=0 AND number_value=0")==1);
            assert(db.Scalar("SELECT count(*) FROM native_guild_metadata_values WHERE account='account-a' AND key='emblem.foreground.colors' AND kind='array'")==1);
            assert(db.Scalar("SELECT count(*) FROM native_guild_metadata_values WHERE account='account-b' AND field='name' AND text_value='Other'")==1);
            assert(db.Scalar("SELECT success FROM native_guilds WHERE guild_id='guild-a'")==0);
        }
        const auto stock=ParseGuild(Json::parse(R"([{"upgrade_id":1,"size":4,"coins":0,"inventory":[null,{"id":777,"count":0},{"id":10,"count":1},null]}])"),"guild-a");
        std::set<uint32_t> requested;CollectItemIds(requested,stock.slots);
        assert((requested==std::set<uint32_t>{10})&&stock.slots.size()==4);
        unavailable.status="Ready";unavailable.success=202;unavailable.attempted=202;
        RecordGuild(r,unavailable,&stock,202000002);
        const GuildStock emptyStock;
        RecordGuild(r,unavailable,&emptyStock,202000001);
        const auto projected=Read(r);
        const auto& projectedStash=projected.guilds.at("guild-a");
        assert(projectedStash.rows.size()==1&&projectedStash.nonStock.size()==3&&projectedStash.sections.size()==1);
        assert(std::count_if(projectedStash.nonStock.begin(),projectedStash.nonStock.end(),[](const Row& row){return row.slot.id==777&&row.slot.count==0;})==1);
        {
            Cache::AccountCacheConnection db(path,Database::Connection::OpenMode::Existing);
            assert(db.Scalar("SELECT count(*) FROM native_guild_slots WHERE item_id IS NULL")==2);
            assert(db.Scalar("SELECT count(*) FROM native_guild_slots WHERE item_id=777 AND quantity=0")==1);
            assert(db.Scalar("SELECT observed_us FROM native_guild_stash_stamps")==202000002);
        }
        StoreGuildAccess(r,"account-a",{},202);
        assert(!CaptureGuild(r,"account-a","guild-a",meta,202000001));
        {
            Cache::AccountCacheConnection db(path,Database::Connection::OpenMode::Existing);
            assert(db.Scalar("SELECT count(*) FROM native_guild_metadata_snapshots WHERE account='account-a'")==0);
            assert(db.Scalar("SELECT count(*) FROM native_guild_metadata_values WHERE account='account-a'")==0);
            assert(db.Scalar("SELECT count(*) FROM native_guild_metadata_values WHERE account='account-b'")==1);
            db.Exec("DELETE FROM native_guild_access; DELETE FROM native_guilds;");
            assert(db.Scalar("SELECT count(*) FROM native_guild_metadata_snapshots")==0);
            assert(db.Scalar("SELECT count(*) FROM native_guild_metadata_values")==0);
            assert(db.Scalar("SELECT count(*) FROM native_guild_slots")==0);
            assert(db.Scalar("SELECT count(*) FROM native_guild_stash_stamps")==0);
        }
        std::filesystem::remove_all(r);
    }
    for(const auto& row:v.wallet){
        if(row.id==1)assert(row.name=="Coin"&&row.iconKnown&&row.icon=="https://render.guildwars2.com/file/test/1.png");
        if(row.id==2)assert(!row.iconKnown&&row.icon.empty());
    }
    assert(!UsableLoose(g.slots.front(),"account-a","B",{},true));
    assert(UsableLoose(rows.front(),"account-a","B",{},true)&&!UsableLoose(rows.front(),"account-a","B",{},false));
    for(const auto* scope:{"Wallet","Bags","Shared inventory","Bank","Equipment","Delivery box","Materials","Guild bank","Guild access","Legendary Armory"}){
        const auto interval=std::string(scope)=="Legendary Armory"||std::string(scope)=="Guild bank"||std::string(scope)=="Guild access"?1800:600;
        assert(FreshSeconds(scope)==interval);
        assert(!Due(scope,100,0,999)&&Due(scope,100,0,1000));
        const auto next=100+std::max(interval,900);
        assert(!Due(scope,100,100,next-1)&&Due(scope,100,100,next));
        assert(Due(scope,0,0,100));
        // The Inventory time-based path consumes the same canonical retry result.
        for(int64_t success:{int64_t(0),int64_t(100),int64_t(101),int64_t(1101)})
            for(int64_t attempt:{int64_t(0),int64_t(100),int64_t(101),int64_t(1101)})
                assert(Due(scope,attempt,success,1000)==AlterEgo::RefreshEngine::Due(success,attempt,1000,FreshSeconds(scope)));
    }
    for(const auto* scope:{"Roster"}){
        assert(FreshSeconds(scope)==86400);
        assert(!Due(scope,100,100,86499)&&Due(scope,100,100,86500));
        assert(!Due(scope,100,0,999)&&Due(scope,100,0,1000));
    }
    using AlterEgo::RefreshEngine::InventoryPermitted;
    assert(InventoryPermitted({"wallet"},"Wallet")&&!InventoryPermitted({"wallet"},"Bank"));
    assert(InventoryPermitted({"inventories"},"Bank")&&!InventoryPermitted({"inventories"},"Bags"));
    assert(InventoryPermitted({"inventories","characters"},"Bags")&&!InventoryPermitted({"inventories","characters"},"Legendary Armory"));
    assert(InventoryPermitted({"inventories","unlocks"},"Legendary Armory"));
    assert(InventoryPermitted({"guilds"},"Guild access")&&!InventoryPermitted({"guilds"},"Roster"));
    assert(InventoryPermitted({"characters"},"Roster")&&InventoryPermitted({"tradingpost"},"Delivery box"));
    assert(Match("Superior Sigil of Force",10,"sigli force"));
    using Skinventory::Search::Words;
    using Skinventory::Search::HasMinimumQuery;
    assert(!HasMinimumQuery(Words(""))&&!HasMinimumQuery(Words("  a b ")));
    assert(HasMinimumQuery(Words("val"))&&HasMinimumQuery(Words("valk kr")));
    assert(!CanBrowseItems(false,false,false,false,false,false,false,false));
    // Every nonempty combination of real facets enables browsing, including
    // Bags alone, Character alone, and rarity/type without a character.
    for(unsigned mask=0;mask<256;++mask){
        assert(CanBrowseItems(mask&1,mask&2,mask&4,mask&8,mask&16,mask&32,mask&64,mask&128)==(mask!=0));
    }
    assert(CanBrowseItems(true,true,false,false,false,false,false,false));
    assert(CanBrowseItems(true,false,true,false,false,false,false,false));
    assert(CanBrowseItems(true,false,false,true,false,false,false,false));
    assert(CanBrowseItems(true,false,false,false,true,false,false,false));
    assert(CanBrowseItems(true,false,false,false,false,true,false,false));
    assert(CanBrowseItems(true,false,false,false,false,false,true,false));
    assert(CanBrowseItems(true,false,false,false,false,false,false,true));
    const std::set<std::string> twoCharacters{"A","B"};
    assert(MatchesStorageView("Bags",{"A"},"Bags","A"));
    assert(!MatchesStorageView("Bags",{"A"},"Bags","B"));
    assert(!MatchesStorageView("Bags",{"A"},"Equipment","A"));
    assert(!MatchesStorageView("Items",{"A"},"Bank",""));
    assert(MatchesStorageView("Items",twoCharacters,"Equipment","B"));
    assert(MatchesStorageView("Items",{},"Bank",""));
    assert(MatchesStorageView("Bags",{},"Bags","B"));
    assert(MatchesStorageView("Items",twoCharacters,"Bags","A"));
    assert(MatchesStorageView("Items",twoCharacters,"Equipment","B"));
    assert(!MatchesStorageView("Items",twoCharacters,"Bags","C"));
    assert(!MatchesStorageView("Bank",twoCharacters,"Bank",""));
    assert(MatchesStorageView("",{},"Bank",""));
    assert(CanBrowseItems(!twoCharacters.empty(),false,false,false,false,false,false,false));
    assert(Match("Valkyrie Krait Star",12345,"valk kr"));
    assert(Match("Valkyrie Krait Star",12345,"KR VALK"));
    assert(!Match("Valkyrie Krait Star",12345,"valk sword"));
    assert(!Match("Valkyrie Krait Star",12345,"12346"));
    assert(Match("Valkyrie Krait Star",12345,"12345"));
    assert(!Match("Valkyrie Krait Star",123456,"12345"));
    assert(Match("Valkyrie Krait Star",12345,"12345 valk"));
    assert(Match("Version 12345",99,"12345"));
    using AlterEgo::Cache::CompletionDataset;
    const auto vaultPeriod=[](int64_t stamp,int id){
        return Json{{"fetched_at",stamp},{"meta_progress_current",0},{"meta_progress_complete",1},
            {"meta_reward_astral",0},{"meta_reward_claimed",false},
            {"objectives",Json::array({Json{{"id",id},{"title","Objective"},{"track","PvE"},
                {"acclaim",0},{"progress_current",0},{"progress_complete",1},{"claimed",false}}})}};
    };
    assert(Cache::WriteVaultPeriods(root,"account-a",Json{{"account","account-a"},{"daily",vaultPeriod(100,1)},{"weekly",vaultPeriod(100,2)}}));
    assert(Cache::WriteVaultPeriods(root,"account-a",Json{{"account","account-a"},{"daily",vaultPeriod(200,3)}}));
    auto snap=Cache::ReadCompletion(root,CompletionDataset::Vault,"account-a");
    assert(snap&&snap->at("daily").at("fetched_at")==200&&snap->at("weekly").at("fetched_at")==100&&!snap->contains("special"));
    assert(Cache::WriteVaultPeriods(root,"account-a",Json{{"account","account-a"},{"daily",vaultPeriod(150,4)},{"special",vaultPeriod(210,5)}}));
    snap=Cache::ReadCompletion(root,CompletionDataset::Vault,"account-a");
    assert(snap&&snap->at("daily").at("objectives").at(0).at("id")==3&&snap->at("special").at("fetched_at")==210);
    assert(!Cache::ReadCompletion(root,CompletionDataset::Vault,"account-b"));
    assert(!Cache::WriteVaultPeriods(root,"account-a",Json{{"account","account-a"},{"weekly",vaultPeriod(0,6)}}));
    assert(Cache::ReadCompletion(root,CompletionDataset::Vault,"account-a")->at("weekly").at("fetched_at")==100);
    // Persist outgoing A after selection moves to B, then a newer season;
    // late Special patches from the old season cannot resurrect stale data.
    const Json outgoing{{"account","account-a"},{"season_end",300},{"special",vaultPeriod(250,7)}};
    assert(Cache::WriteVaultPeriods(root,"account-b",Json{{"account","account-b"},{"daily",vaultPeriod(260,8)}}));
    assert(Cache::WriteVaultPeriods(root,"account-a",outgoing));
    assert(Cache::ReadCompletion(root,CompletionDataset::Vault,"account-a")->at("special").at("fetched_at")==250);
    assert(Cache::WriteVaultPeriods(root,"account-a",Json{{"account","account-a"},{"season_end",600}}));
    assert(!Cache::ReadCompletion(root,CompletionDataset::Vault,"account-a")->contains("special"));
    assert(Cache::WriteVaultPeriods(root,"account-a",Json{{"account","account-a"},{"season_end",300},{"special",vaultPeriod(320,9)}}));
    assert(!Cache::ReadCompletion(root,CompletionDataset::Vault,"account-a")->contains("special"));
    assert(Cache::WriteVaultPeriods(root,"account-a",Json{{"account","account-a"},{"season_end",600},{"special",vaultPeriod(330,10)}}));
    snap=Cache::ReadCompletion(root,CompletionDataset::Vault,"account-a");
    assert(snap&&snap->at("special").at("fetched_at")==330&&snap->at("weekly").at("fetched_at")==100);
    assert(Cache::ReadCompletion(root,CompletionDataset::Vault,"account-b")->at("daily").at("fetched_at")==260);
    // An incomplete section must not gain a successful cache stamp by
    // manufacturing zero reward/progress fields. Genuine zeros survive.
    auto missingVaultReward=vaultPeriod(340,11);missingVaultReward["objectives"][0].erase("acclaim");
    assert(!Cache::WriteVaultPeriods(root,"account-a",Json{{"account","account-a"},{"weekly",missingVaultReward}}));
    auto duplicate=vaultPeriod(340,11);
    duplicate["objectives"].push_back(duplicate["objectives"][0]);
    assert(!Cache::WriteVaultPeriods(root,"account-a",Json{{"account","account-a"},{"weekly",duplicate}}));
    snap=Cache::ReadCompletion(root,CompletionDataset::Vault,"account-a");
    assert(snap&&snap->at("weekly").at("fetched_at")==100);
    const auto decoded=NativeProgress::ParseVault(snap->at("daily"),false);
    assert(decoded.objectives[0].acclaim==0&&decoded.objectives[0].progress_current==0);
    // Exact production JSON -> SQLite INTEGER -> JSON -> typed decoder,
    // rather than a hand-written substitute for the persistence path.
    for(const uint32_t target:{1000001u,2147483647u,2147483648u,UINT32_MAX}){
        auto wide=vaultPeriod(400+int64_t(target),12);
        wide["objectives"][0]["progress_complete"]=target;
        wide["objectives"][0]["progress_current"]=target-1;
        assert(Cache::WriteVaultPeriods(root,"wide-vault",Json{{"account","wide-vault"},{"daily",wide}}));
        const auto restored=Cache::ReadCompletion(root,CompletionDataset::Vault,"wide-vault");
        assert(restored);
        const auto typed=NativeProgress::ParseVault(restored->at("daily"),false);
        const auto& objective=typed.objectives.front();
        assert(objective.progress_complete==target&&objective.progress_current==int64_t(target)-1);
        assert(!objective.isDone()&&!objective.claimed);
    }
    auto beyondWire=vaultPeriod(500+int64_t(UINT32_MAX),12);
    beyondWire["objectives"][0]["progress_complete"]=uint64_t(UINT32_MAX)+1;
    assert(!Cache::WriteVaultPeriods(root,"wide-vault",Json{{"account","wide-vault"},{"daily",beyondWire}}));
    {
        Cache::AccountCacheConnection db(Storage::Paths(root).AccountCache().u8string(),Database::Connection::OpenMode::Existing);
        db.Exec("UPDATE vault_objectives SET claimed=2 WHERE account='account-a' AND section='weekly';");
        auto retained=Cache::CompletionRows::Read(db,CompletionDataset::Vault,"account-a");
        assert(retained&&retained->contains("daily")&&retained->contains("special")&&!retained->contains("weekly"));
        db.Exec("UPDATE vault_objectives SET claimed=0,acclaim=4294967296 WHERE account='account-a' AND section='weekly';");
        retained=Cache::CompletionRows::Read(db,CompletionDataset::Vault,"account-a");
        assert(retained&&!retained->contains("weekly")&&retained->contains("daily"));
        assert(db.Scalar("SELECT acclaim FROM vault_objectives WHERE account='account-a' AND section='weekly'")==INT64_C(4294967296));
    }
    assert(Cache::WriteVaultPeriods(root,"account-a",Json{{"account","account-a"},{"weekly",vaultPeriod(350,12)}}));
    snap=Cache::ReadCompletion(root,CompletionDataset::Vault,"account-a");
    assert(snap&&snap->at("weekly").at("fetched_at")==350&&snap->at("daily").at("fetched_at")==200);
    std::filesystem::remove_all(root);{
        using namespace AlterEgo::NativeInventory;
        Slot slot;slot.account="a";slot.scope="Materials";slot.binding=Binding::Unknown;
        ItemFlags flags;flags.known=true;
        assert(PotentiallySellable(slot,flags,true));
        assert(!PotentiallySellable(slot,flags,false));
        slot.scope="Bank";assert(!PotentiallySellable(slot,flags,true));
        slot.binding=Binding::Unbound;assert(PotentiallySellable(slot,flags,true));
        slot.binding=Binding::Account;assert(!PotentiallySellable(slot,flags,true));
        slot.binding=Binding::Unbound;flags.accountBound=true;assert(!PotentiallySellable(slot,flags,true));
    }
    {
        // User's Mystic Coin example: 1 in a character bag and 24 in
        // material storage. The character facet selects only the bag.
        Slot bag;bag.id=19976;bag.account="a";bag.scope="Bags";bag.character="Nul Sul";
        bag.binding=Binding::Unbound;bag.count=1;
        Slot materials=bag;materials.scope="Materials";materials.character.clear();
        materials.binding=Binding::Unknown;materials.count=24;
        ItemFlags flags;flags.known=true;
        SellableQuantity all,matching;
        for(const auto& slot:{bag,materials}){
            all.Add(slot,flags,true,true);
            if(MatchesStorageView("",{"Nul Sul"},slot.scope,slot.character))
                matching.Add(slot,flags,true,true);
        }
        assert(all.count==25&&matching.count==1);
        assert(Skinventory::EstimateInstantSale(*all.count,20537)==436410);
        assert(Skinventory::EstimateInstantSale(*matching.count,20537)==17456);
        // Stale, restricted, unknown non-material binding, excluded account,
        // and unverified metadata must contribute to neither quantity.
        all.Add(bag,flags,false,true);
        all.Add(bag,flags,true,false);
        auto restricted=bag;restricted.binding=Binding::Account;
        all.Add(restricted,flags,true,true);
        restricted.binding=Binding::Character;all.Add(restricted,flags,true,true);
        restricted.binding=Binding::Unknown;all.Add(restricted,flags,true,true);
        auto unknown=flags;unknown.known=false;all.Add(bag,unknown,true,true);
        auto bound=flags;bound.accountBound=true;all.Add(bag,bound,true,true);
        assert(all.count==25);
        SellableQuantity empty;empty.Add(bag,flags,false,true);assert(empty.count==0);
        SellableQuantity same;same.Add(bag,flags,true,true);same.Add(materials,flags,true,true);
        assert(same.count==all.count);
        SellableQuantity overflow;auto huge=bag;huge.count=std::numeric_limits<int64_t>::max();
        overflow.Add(huge,flags,true,true);overflow.Add(bag,flags,true,true);
        assert(!overflow.count);overflow.Add(bag,flags,true,true);assert(!overflow.count);
    }
    {
        // Fresh Live positions and material quantities are independent of
        // complete API endpoint coverage, including explicit material zero.
        namespace I=NativeAccounts::InventorySource;
        namespace R=RefreshStatus;
        I::ReadModel model;
        LiveItemAdmission admission;admission.account="a";admission.character="Hero";
        auto add=[&](const char* scope,const char* name,uint32_t id,int64_t count,const char* position){
            LiveItemEvidence e;e.slot.account="a";e.slot.scope=scope;e.slot.character=name;
            e.slot.id=id;e.slot.count=count;e.slot.position=position;e.observedUs=100000000;
            model.inventory.liveItems.push_back(e);admission.receipts[scope]=e.observedUs;
        };
        add("Bank","",20,1,"0");add("Shared inventory","",21,2,"0");
        add("Bags","Hero",22,1,"0/0");add("Materials","",23,0,"23");
        const auto observe=[&](const LiveItemAdmission& input,int64_t now,bool walletEnabled=true){
            const InventoryDisplaySelection display(model.inventory,input);
            const auto wallet=LiveWallet::DisplayRows(model.inventory.wallet,walletEnabled,model.blockedCredentials);
            return I::StorageDisplayObservations(model,display,wallet,now);
        };
        const auto fresh=observe(admission,101);
        assert(fresh.size()==4);
        for(const auto& [key,group]:fresh)assert(group.live.current==1&&group.live.oldest==100&&!group.api.count);
        assert(!I::PollingDemand(model,admission,"a","Bank",{}).Covered());
        auto complete=admission;
        for(const auto* scope:{"Bank","Shared inventory","Bags"}){
            const std::string name=std::string(scope)=="Bags"?"Hero":"";
            complete.completeRows[scope]=1;
            const auto demand=I::PollingDemand(model,complete,"a",scope,name);
            assert(!demand.Covered()&&demand.OwnershipCovered()==100);
            assert(I::StorageOwnershipDisplayScope(demand,scope,name,101,true));
            using U=RefreshEngine::StorageUse;
            const auto browse=I::StorageRequiredFields(RefreshEngine::InventoryBrowseUse(false));
            const auto binding=I::StorageRequiredFields(RefreshEngine::InventoryBrowseUse(true));
            assert(I::PollingDemand(model,complete,"a",scope,name,browse).Covered()==100);
            assert(!I::PollingDemand(model,complete,"a",scope,name,binding).Covered());
            assert(!I::PollingDemand(model,complete,"a",scope,name,I::StorageRequiredFields(U::UsableStock)).Covered());
            assert(I::PollingDemand(model,complete,"a",scope,name,I::StorageRequiredFields(U::Capacity)).Covered()==100);
            auto unknown=model;
            for(auto& row:unknown.inventory.liveItems)if(row.slot.scope==scope)row.slot.count=0;
            assert(I::PollingDemand(unknown,complete,"a",scope,name,browse).Covered()==100);
            assert(!I::PollingDemand(unknown,complete,"a",scope,name,I::StorageRequiredFields(U::UsableStock)).Covered());
            for(auto& row:unknown.inventory.liveItems)if(row.slot.scope==scope)row.slot.id=0;
            assert(I::PollingDemand(unknown,complete,"a",scope,name,browse).Covered()==100);
            auto partial=complete;partial.completeRows[scope]=2;
            assert(!I::PollingDemand(model,partial,"a",scope,name,browse).Covered());
        }
        assert(!I::BalanceCoverage(model,"a","Materials",{},101));
        RefreshEngine::BalanceDemand wanted;wanted.materials.insert(23);
        assert(I::BalanceCoverage(model,"a","Materials",wanted,101)==100);
        auto old=observe(admission,700);
        for(const auto& [key,group]:old)assert(!group.live.current&&group.live.oldest==100);
        I::StorageFreshnessSummary summary;summary.live=fresh.at({"a","Materials",{}}).live;
        auto api=R::TimedScope(90,0,101,600,true);
        summary.api.Add(api,101);
        assert(summary.Row("Materials",101).value=="Live: just now / API: just now");
        // A failed or contradicted old API stock observation cannot color
        // independently qualified ownership. Real activity failures stay
        // in the retrieval projection; ordinary expiry is not a warning.
        auto due=R::TimedScope(100,0,800,600,true);
        R::Aggregate cached;cached.Add(due,800);
        assert(R::RetainedFreshnessLabel(cached)=="Cached data");
        assert(R::FreshnessTone(cached,R::FreshnessStyle::Retained)==R::Tone::Normal);
        assert(R::FreshnessTone(cached,R::FreshnessStyle::Strict)==R::Tone::Warning);
        R::Aggregate missing;missing.Add(R::Scope{},800);
        assert(R::FreshnessTone(missing,R::FreshnessStyle::Retained)==R::Tone::Warning);
        I::StorageFreshnessSummary mixed;mixed.live=fresh.at({"a","Materials",{}}).live;
        mixed.api=cached;
        assert(mixed.Row("Materials",800).tone==R::Tone::Normal);
        for(const auto* scope:{"Bank","Shared inventory","Bags"}){
            const std::string name=std::string(scope)=="Bags"?"Hero":"";
            I::StorageDemand detailOnly{I::StorageBinding|I::StorageInstanceDetails,100000000,I::StoragePositions|I::StorageQuantities};
            assert(!detailOnly.Covered());
            const auto selected=I::StorageOwnershipDisplayScope(detailOnly,scope,name,101,true);
            assert(selected&&selected->fresh&&selected->success==100);
            I::StorageFreshnessSummary ownership;ownership.live.Add(*selected,101);
            assert(ownership.Row(scope,101).tone==R::Tone::Normal);
            assert(ownership.Row(scope,101).value=="Live: just now");
            auto retained=I::StorageOwnershipDisplayScope(detailOnly,scope,name,800,true);
            assert(retained&&!retained->fresh&&retained->success==100);
            auto capacityOnly=detailOnly;capacityOnly.qualifiedFields=I::StoragePositions;
            assert(!I::StorageOwnershipDisplayScope(capacityOnly,scope,name,101,true));
            for(auto field:{I::StoragePositions,I::StorageQuantities,I::StoragePhysical}){
                auto incomplete=detailOnly;incomplete.remainder|=field;
                assert(!I::StorageOwnershipDisplayScope(incomplete,scope,name,101,true));
            }
        }
        assert(!I::StorageOwnershipDisplayScope({0,100000000},"Materials","",101,true));
        assert(!I::StorageOwnershipDisplayScope({0,100000000},"Wallet","",101,true));
        // Actual winning records, not polling eligibility: agreeing Live
        // counts, explicit zeros and superseded API rows need no API label.
        auto addApi=[&](const Slot& slot,int64_t count,int64_t stamp){
            Row row;row.slot=slot;row.slot.count=count;row.captured=stamp;
            row.apiObservedUs=stamp*1000000;model.inventory.rows.push_back(row);
        };
        addApi(model.inventory.liveItems[0].slot,1,90);
        addApi(model.inventory.liveItems[3].slot,5,90);
        auto selected=observe(admission,101);
        assert(!selected.at({"a","Bank",{}}).api.count);
        assert(!selected.at({"a","Materials",{}}).api.count);
        auto alt=model.inventory.liveItems[2].slot;alt.character="Alt";
        addApi(alt,3,80);
        selected=observe(admission,101);
        assert(selected.at({"a","Bags","Alt"}).api.oldest==80);
        // Ambiguous quantity stays Live-owned in the same selector used
        // by search, detail, physical Inventory and freshness.
        model.inventory.liveItems[0].slot.count=0;
        selected=observe(admission,101);
        assert(selected.at({"a","Bank",{}}).live.count&&!selected.at({"a","Bank",{}}).api.count);
        // Exercise the identical ownership policy across every positional
        // scope, with positive API data, ambiguous Live count and explicit empty.
        for(const auto* scope:{"Bank","Shared inventory","Bags"}){
            const std::string name=std::string(scope)=="Bags"?"Hero":"";
            Projection fixture;
            Row api;api.slot.account="a";api.slot.scope=scope;api.slot.character=name;
            api.slot.position=name.empty()?"0":"0/0";api.slot.id=42;api.slot.count=17;
            api.apiObservedUs=90000000;api.captured=90;fixture.rows.push_back(api);
            LiveItemEvidence live;live.slot=api.slot;live.slot.count=0;live.observedUs=100000000;
            fixture.liveItems.push_back(live);
            LiveItemAdmission receipt{"a","Hero",{{scope,100000000}}};
            for(bool complete:{false,true}){
                if(complete)receipt.completeRows[scope]=1;
                const InventoryDisplaySelection selection(fixture,receipt);
                assert(selection.Replaced(fixture.rows.front())&&selection.DisplayLive(fixture.liveItems.front()));
                auto groups=SearchInventory(fixture,{},{},scope,{},{},{},{},0,0,false,true,false,
                    [](const std::string&){return true;},[](const Row&){return true;},
                    [](const GuildRow&){return true;},[](const WalletRow&){return true;},{},{},receipt,nullptr,&selection);
                assert(groups.size()==1&&groups.front().count==0&&groups.front().locations.empty());
                assert(HasUnknownItemQuantity(groups.front(),[](const Slot&){return true;}));
                const auto detail=PrepareSelectedItem(fixture,{0},42,{},false,[](const auto&){return true;},receipt);
                assert(detail.personalTotal==0&&detail.unknownQuantity);
                const auto grid=PhysicalSections(fixture,{"a",name,scope},false,false,receipt,&selection.Stock());
                bool found=false;
                for(const auto& section:grid)for(size_t i=0;i<section.cells.size();++i)
                    if(section.LiveAt(i)){found=true;assert(!PhysicalItemQuantity(section.cells[i],section.LiveAt(i)));}
                assert(found);
                I::ReadModel publication;publication.inventory=fixture;
                const InventoryDisplaySelection display(publication.inventory,receipt);
                auto sources=I::StorageDisplayObservations(publication,display,{},101);
                assert(sources.at({"a",scope,name}).live.count&&!sources.at({"a",scope,name}).api.count);
            }
            fixture.liveItems.front().slot.liveQuantityZero=true;
            const InventoryDisplaySelection zeroSelection(fixture,receipt);
            assert(zeroSelection.Replaced(fixture.rows.front())&&LiveQuantityKnown(fixture.liveItems.front().slot));
            I::ReadModel zeroModel;zeroModel.inventory=fixture;
            const InventoryDisplaySelection zeroDisplay(zeroModel.inventory,receipt);
            const auto zeroSources=I::StorageDisplayObservations(zeroModel,zeroDisplay,{},101);
            assert(zeroSources.at({"a",scope,name}).live.count&&!zeroSources.at({"a",scope,name}).api.count);
            assert(PhysicalItemQuantity(&fixture.rows.front(),&fixture.liveItems.front())==0);
            const auto zeroDetail=PrepareSelectedItem(fixture,{0},42,{},false,[](const auto&){return true;},receipt);
            assert(zeroDetail.personalTotal==0&&!zeroDetail.unknownQuantity);
        }
        model.inventory.liveItems[0].slot.count=1;
        WalletRow wallet;wallet.account="a";wallet.id=1;wallet.value=0;
        wallet.source=WalletEvidence::Live;wallet.observedUs=100000000;
        wallet.apiFallback=WalletApiFallback{4,90000000,WalletEvidence::Api};
        model.inventory.wallet.push_back(wallet);
        selected=observe(admission,101);
        assert(selected.at({"a","Wallet",{}}).live.oldest==100&&!selected.at({"a","Wallet",{}}).api.count);
        selected=observe(admission,101,false);
        assert(selected.at({"a","Wallet",{}}).api.oldest==90&&!selected.at({"a","Wallet",{}}).live.count);
        Row equipment;equipment.slot.account="a";equipment.slot.scope="Equipment";equipment.slot.character="Hero";
        equipment.slot.id=42;equipment.slot.count=1;equipment.slot.physicalLiveEquipment=true;equipment.captured=100;
        model.inventory.rows.push_back(equipment);
        selected=observe(admission,101);
        assert(selected.at({"a","Equipment","Hero"}).live.oldest==100&&!selected.at({"a","Equipment","Hero"}).api.count);
        Row armory;armory.slot.account="a";armory.slot.scope="Legendary Armory";
        armory.slot.id=44;armory.slot.count=1;armory.slot.physicalLiveArmory=true;armory.captured=100;
        model.inventory.rows.push_back(armory);
        Slot delivery;delivery.account="a";delivery.scope="Delivery box";delivery.id=45;
        addApi(delivery,1,90);
        selected=observe(admission,101);
        assert(selected.at({"a","Legendary Armory",{}}).live.oldest==100&&!selected.at({"a","Legendary Armory",{}}).api.count);
        assert(selected.at({"a","Delivery box",{}}).api.oldest==90&&!selected.at({"a","Delivery box",{}}).live.count);
        // Reuse the exact selection for List, Groups, Physical and freshness.
        // Empty flat slots and semantic zero retire stale positive stock.
        model.inventory.liveItems[1].slot.id=0;model.inventory.liveItems[1].slot.count=0;
        auto oldShared=model.inventory.liveItems[1].slot;oldShared.id=21;
        addApi(oldShared,7,90);
        const InventoryDisplaySelection display(model.inventory,admission);
        const auto walletRows=LiveWallet::DisplayRows(model.inventory.wallet,true);
        const auto evidence=I::StorageDisplayObservations(model,display,walletRows,101);
        assert(evidence.at({"a","Shared inventory",{}}).live.count==1&&!evidence.at({"a","Shared inventory",{}}).api.count);
        assert(evidence.at({"a","Materials",{}}).live.count==1&&!evidence.at({"a","Materials",{}}).api.count);
        assert(evidence.at({"a","Wallet",{}}).live.count==1&&!evidence.at({"a","Wallet",{}}).api.count);
        const auto search=[&](const std::string& scope,bool physical){
            return SearchInventory(model.inventory,{},{},scope,{},{},{},{},0,0,false,true,physical,
                [](const std::string&){return true;},[](const Row&){return true;},
                [](const GuildRow&){return true;},[](const WalletRow&){return true;},{},{},admission,&walletRows,&display);
        };
        assert(search("Shared inventory",false).empty());
        assert(search("Materials",false).empty());
        assert(search("Wallet",false).empty());
        const auto material=search("Materials",true),walletGroups=search("Wallet",true);
        assert(material.size()==1&&material.front().id==23&&material.front().count==0&&material.front().liveLocations.size()==1);
        assert(walletGroups.size()==1&&walletGroups.front().id==1&&walletGroups.front().count==0&&walletGroups.front().balances.front()->source==WalletEvidence::Live);
        const auto sharedGrid=PhysicalSections(model.inventory,{"a",{},"Shared inventory"},false,false,admission,&display.Stock());
        assert(sharedGrid.size()==1&&sharedGrid.front().LiveAt(0)&&sharedGrid.front().LiveAt(0)->slot.id==0);
        const auto materialGrid=PhysicalSections(model.inventory,{"a",{},"Materials"},false,false,admission,&display.Stock());
        assert(materialGrid.size()==1&&materialGrid.front().LiveAt(0)&&PhysicalItemQuantity(materialGrid.front().cells[0],materialGrid.front().LiveAt(0))==0);
        const auto physicalWallet=PreparePhysicalMatches(model.inventory,walletGroups,{"a",{},"Wallet"},false,&walletRows);
        assert(physicalWallet.wallet.size()==1&&physicalWallet.wallet.front()->value==0);
        // No read is not an empty slot or a zero balance. Actual API stock
        // remains the selected fallback if there is no admitted Live evidence.
        const InventoryDisplaySelection unavailable(model.inventory,{});
        const auto fallbackWallet=LiveWallet::DisplayRows(model.inventory.wallet,false);
        const auto fallback=I::StorageDisplayObservations(model,unavailable,fallbackWallet,101);
        assert(fallback.at({"a","Shared inventory",{}}).api.oldest==90&&!fallback.at({"a","Shared inventory",{}}).live.count);
        assert(fallback.at({"a","Materials",{}}).api.oldest==90&&!fallback.at({"a","Materials",{}}).live.count);
        assert(fallback.at({"a","Wallet",{}}).api.oldest==90&&!fallback.at({"a","Wallet",{}}).live.count);
        // Footer freshness is selected data, while the shared refresh
        // engine supplies API-backed freshness only for actual API facts.
        auto liveOnly=evidence.at({"a","Materials",{}});
        liveOnly.ApplyApiFreshness(R::Scope{});
        R::Aggregate footer;liveOnly.AppendTo(footer,101);
        assert(R::RetainedFreshnessLabel(footer)=="Up to date");
        auto actualApi=fallback.at({"a","Materials",{}});
        actualApi.ApplyApiFreshness(R::Scope{});
        R::Aggregate cachedFooter;actualApi.AppendTo(cachedFooter,101);
        assert(R::RetainedFreshnessLabel(cachedFooter)=="Cached data");
        assert(actualApi.Row("Materials",101).tone==R::Tone::Normal);
        // API-only scopes and published empty scopes share the same resolver.
        for(const auto* scope:{"Delivery box","Guild access","Guild bank","Roster"}){
            const ScopeState state{"a",scope,{},"Ready",90,90};
            auto api=I::ResolveStorageFreshness(evidence,{"a",scope,{}},&state,R::Observed(90,false),101);
            assert(api.api.oldest==90&&!api.live.count&&api.Row(scope,101).value=="API: just now");
            auto missing=I::ResolveStorageFreshness({},{"a",scope,{}},nullptr,R::Scope{},101);
            assert(!missing.HasEvidence()&&missing.unobserved);
        }
        // Live provenance cannot be replaced by an API receipt merely
        // because a newer polling timestamp exists.
        const ScopeState materialState{"a","Materials",{},"Ready",101,101};
        const auto resolved=I::ResolveStorageFreshness(evidence,{"a","Materials",{}},&materialState,R::Observed(101,false),101);
        assert(resolved.live.oldest==100&&!resolved.api.count);
        // Restore the original no-API fixture for the admission assertions.
        model.inventory.rows.clear();model.inventory.wallet.clear();
        model.inventory.liveItems[3].apiUs=1300000000;
        assert(!observe(admission,1300).count({"a","Materials",{}}));
        assert(observe({},101).empty());
        model.blockedCredentials.insert("a");
        assert(observe(admission,101).empty());
    }
    {
        // Exact reported move from equipment to bags. Current normal
        // equipment locations cannot be resurrected by the old API row.
        namespace I=NativeAccounts::InventorySource;
        namespace C=Live::Configuration;
        namespace P=Live::Configuration::Persistence;
        I::ReadModel model;
        CharacterIdentity::Address address{"a","Hero",{17,{},3},model.credentialEpoch};
        address.binding.evidence.profession="Warrior";
        model.bindings["a"]["Hero"]=address.binding;
        model.accounts.push_back({"a","A","",{"account","characters","inventories"}});
        Row sword;sword.slot.account="a";sword.slot.character="Hero";sword.slot.scope="Equipment";
        sword.slot.id=42;sword.slot.position="0/WeaponA1";sword.slot.count=1;sword.type="Weapon";
        sword.captured=90;sword.apiObservedUs=90000000;
        auto tool=sword;tool.slot.id=43;tool.slot.position="1/Pick";tool.type="Gathering";
        model.inventory.rows={sword,tool};I::ReindexView(model);
        Character body;body.profession="Warrior";body.active_equipment_tab=1;
        EquipmentItem occupied;occupied.id=42;occupied.slot="WeaponA1";occupied.tab=1;
        body.equipment={occupied};
        P::BrowsingHistory history;history.Observe(P::Receipt{P::EquipmentFields(1,&body)},90000000);
        const auto bodies=history.Project("Warrior",[](uint32_t){return std::string{};});
        std::vector<GWL_EquipmentInstanceRow> instances;
        for(uint32_t pos=1;pos<=GWL_EQUIP_RELIC;++pos){
            GWL_EquipmentInstanceRow r{};auto& row=r.equipment.appearance.equipment;
            row.template_index=0;row.slot=pos;row.state=GWL_SLOT_EMPTY;row.active={GWL_VALUE_KNOWN,1};
            instances.push_back(r);
        }
        assert(C::CompleteEquipmentPositions(GWL_OK,instances));
        assert(C::CompleteEquipmentPositions(GWL_PARTIAL,instances));
        auto partial=instances;partial.pop_back();assert(!C::CompleteEquipmentPositions(GWL_OK,partial));
        // Even when an older typed body still contains the sword, the
        // independently admitted newer explicit empty must win selection.
        I::ProjectBrowsingEquipmentReferences(model,address,bodies,history,&instances,100000000,100000000);
        assert(model.inventory.rows[0].slot.priorEquipmentLocation);
        assert(std::none_of(model.inventory.liveItems.begin(),model.inventory.liveItems.end(),[](const auto& e){return e.slot.id==42;}));
        assert(!I::ReconcileEquipmentOwnership(model,address,instances,100000000,false));
        LiveItemAdmission display;display.equipmentReferences=model.displayEquipmentReferences;
        auto grid=PhysicalSections(model.inventory,{"a","Hero","Equipment"},false,false,display);
        bool historyTile=false;
        for(const auto& part:grid)for(size_t i=0;i<part.cells.size();++i)if(part.ItemAt(i)==42){
            assert(part.key=="prior-equipment");historyTile=true;
        }
        assert(historyTile);
        // One positive inactive use is enough to retain independent stock.
        auto inactive=instances;
        for(auto row:instances){
            auto& base=row.equipment.appearance.equipment;base.template_index=1;base.active={GWL_VALUE_KNOWN,0};
            if(base.slot==GWL_EQUIP_WEAPON_A_MAIN){base.state=GWL_SLOT_OCCUPIED;base.item_id={GWL_VALUE_KNOWN,42};}
            inactive.push_back(row);
        }
        assert(C::CompleteEquipmentPositions(GWL_OK,inactive));
        assert(!I::ReconcileEquipmentOwnership(model,address,inactive,100000000,true));
        auto newer=model;newer.inventory.rows[0].apiObservedUs=1300000000;
        assert(!I::ReconcileEquipmentOwnership(newer,address,instances,100000000,true));
        LiveItemEvidence bag;bag.slot=sword.slot;bag.slot.scope="Bags";bag.slot.position="0/0";bag.observedUs=100000000;
        model.inventory.liveItems.push_back(bag);
        assert(I::ReconcileEquipmentOwnership(model,address,instances,100000000,true));
        assert(model.inventory.rows.size()==1&&model.inventory.rows[0].slot.id==43);
        assert(model.inventory.liveItems.back().slot.scope=="Bags"&&model.inventory.liveItems.back().slot.id==42);
    }
    {
        // Two API copies, one remaining Live instance shared by two
        // templates, and one moved into a bag. All Inventory presentations
        // consume the same corrected derived publication.
        namespace I=NativeAccounts::InventorySource;
        namespace C=Live::Configuration;
        I::ReadModel base;
        CharacterIdentity::Address address{"a","Hero",{17,{},3},base.credentialEpoch};
        address.binding.evidence.profession="Warrior";
        base.bindings["a"]["Hero"]=address.binding;
        base.accounts.push_back({"a","A","",{"account","characters","inventories"}});
        const auto gear=[](uint32_t id,std::string position,std::string type){
            Row r;r.slot.account="a";r.slot.character="Hero";r.slot.scope="Equipment";
            r.slot.id=id;r.slot.count=1;r.slot.position=std::move(position);r.type=std::move(type);
            r.name="Test item";r.apiObservedUs=90000000;r.captured=90;return r;
        };
        auto active=gear(42,"0/WeaponA1","Weapon");
        auto inactive=gear(42,"1/Armory","Weapon");
        auto other=active;other.slot.character="Other";
        auto tool=gear(43,"2/Pick","Gathering");
        auto loose=gear(55,"3/Armory","UpgradeComponent");loose.slot.count=6;
        auto unrelated=gear(99,"4/Armory","Weapon");unrelated.slot.account="other";
        base.inventory.rows={inactive,active,other,tool,loose,unrelated};
        I::ReindexView(base);
        std::vector<GWL_EquipmentInstanceRow> all;
        for(uint32_t tab=0;tab<2;++tab)for(uint32_t pos=1;pos<=GWL_EQUIP_RELIC;++pos){
            GWL_EquipmentInstanceRow instance{};auto& row=instance.equipment.appearance.equipment;
            row.template_index=tab;row.active={GWL_VALUE_KNOWN,tab==0?1u:0u};row.slot=pos;
            row.state=pos==GWL_EQUIP_WEAPON_A_MAIN?GWL_SLOT_OCCUPIED:GWL_SLOT_EMPTY;
            if(row.state==GWL_SLOT_OCCUPIED){row.item_id={GWL_VALUE_KNOWN,42};instance.instance_group={GWL_VALUE_KNOWN,1};}
            all.push_back(instance);
        }
        assert(C::CompleteEquipmentPositions(GWL_OK,all));
        const auto count=[&](const I::ReadModel& v){
            int64_t n=0;for(const auto& row:v.inventory.rows)
                if(row.slot.id==42&&row.slot.account=="a"&&row.slot.character=="Hero"&&row.slot.scope=="Equipment")n+=row.slot.count;
            return n;
        };
        auto model=base;
        I::ProjectEquipmentInstanceReferences(model,address,all,100000000);
        LiveItemEvidence bag;bag.slot=active.slot;bag.slot.scope="Bags";bag.slot.position="0/0";bag.observedUs=100000000;
        model.inventory.liveItems.push_back(bag);
        assert(!I::ReconcileEquipmentOwnership(model,address,all,100000000,false)&&count(model)==2);
        assert(I::ReconcileEquipmentOwnership(model,address,all,100000000,true)&&count(model)==1);
        I::ReindexView(model);
        assert(count(base)==2);
        assert(model.inventory.rows.size()==5&&model.inventory.rows.front().slot.position=="0/WeaponA1");
        assert(std::any_of(model.inventory.rows.begin(),model.inventory.rows.end(),[](const auto& r){return r.slot.id==55&&r.slot.count==6;}));
        LiveItemAdmission admission;admission.account="a";admission.character="Hero";
        admission.receipts["Bags"]=100000000;admission.equipmentReferences=model.displayEquipmentReferences;
        const auto allowed=[](const auto& account){return account=="a";};
        const auto groups=SearchInventory(model.inventory,{},{}, "",{},{},{},{"42"},0,0,false,true,false,
            allowed,[](const Row&){return true;},[](const GuildRow&){return true;},[](const WalletRow&){return true;},{},{},admission);
        assert(groups.size()==1);
        const auto grouped=InventoryGroupCounts(groups.front(),[](const Slot& s){return GroupPath{s.account,s.character,s.scope};});
        assert(grouped.at({"a","Hero","Equipment"})==1&&grouped.at({"a","Hero","Bags"})==1);
        const auto detail=PrepareSelectedItem(model.inventory,model.index.at(42),42,{},false,allowed,admission);
        assert(detail.personalTotal==3); // two on Hero, independent copy on Other
        assert(groups.front().count==detail.personalTotal);
        const auto grid=PhysicalSections(model.inventory,{"a","Hero","Equipment"},false,false,admission);
        bool found=false;
        for(const auto& section:grid)for(size_t i=0;i<section.cells.size();++i)
            if(section.ItemAt(i)==42){assert(section.EquipmentAt(i)->RetrievedQuantity()==1);found=true;}
        assert(found);
        // The same rule handles a former active weapon slot, and a
        // slotless ordinary gear stack, without an item-specific exception.
        auto oldSlot=base;oldSlot.inventory.rows.front().slot.position="1/WeaponA2";
        I::ProjectEquipmentInstanceReferences(oldSlot,address,all,100000000);
        assert(I::ReconcileEquipmentOwnership(oldSlot,address,all,100000000,true)&&count(oldSlot)==1);
        assert(oldSlot.inventory.rows.front().slot.position=="0/WeaponA1");
        auto stack=base;stack.inventory.rows.erase(stack.inventory.rows.begin()+1);
        stack.inventory.rows.front().slot.count=2;
        assert(I::ReconcileEquipmentOwnership(stack,address,all,100000000,true)&&count(stack)==1);
        // An Armory unlock is independent of template-instance grouping.
        auto legendary=base;auto unlock=active;unlock.slot.scope="Legendary Armory";unlock.slot.character.clear();
        legendary.inventory.rows.push_back(unlock);
        assert(!I::ReconcileEquipmentOwnership(legendary,address,all,100000000,true)&&count(legendary)==2);
        auto distinct=all;
        for(auto& instance:distinct)if(instance.equipment.appearance.equipment.template_index==1&&instance.instance_group.value)
            instance.instance_group.value=2;
        auto two=base;assert(!I::ReconcileEquipmentOwnership(two,address,distinct,100000000,true)&&count(two)==2);
        auto unknown=distinct;
        for(auto& instance:unknown)instance.instance_group={};
        auto uncertain=base;assert(!I::ReconcileEquipmentOwnership(uncertain,address,unknown,100000000,true)&&count(uncertain)==2);
        auto newer=base;newer.inventory.rows.front().apiObservedUs=1300000000;
        assert(!I::ReconcileEquipmentOwnership(newer,address,all,100000000,true)&&count(newer)==2);
        auto changed=base;LiveItemEvidence recent;recent.slot=active.slot;recent.slot.equipmentReference=true;recent.slot.count=0;
        recent.slot.equipmentTemplate=1;recent.slot.position="@equipped/WeaponA2";recent.observedUs=110000000;
        changed.inventory.liveItems.push_back(recent);
        changed.displayEquipmentReferences[{"a","Hero"}]=recent.observedUs;
        assert(!I::ReconcileEquipmentOwnership(changed,address,all,100000000,true)&&count(changed)==2);

        // Real ABI 1.7 ALL provider results use PARTIAL even when every
        // position is known. Missing optional fields do not change extent.
        assert(C::CompleteEquipmentPositions(GWL_PARTIAL,all));
        auto sparse=all;sparse.pop_back();
        assert(!C::CompleteEquipmentPositions(GWL_PARTIAL,sparse));
        auto missing=all;
        for(auto& instance:missing)if(instance.equipment.appearance.equipment.slot==GWL_EQUIP_RELIC)
            instance.equipment.appearance.equipment.state=GWL_SLOT_UNKNOWN;
        assert(!C::CompleteEquipmentPositions(GWL_PARTIAL,missing));
        auto gap=all;
        for(auto& instance:gap)if(instance.equipment.appearance.equipment.template_index==1)
            instance.equipment.appearance.equipment.template_index=2;
        assert(!C::CompleteEquipmentPositions(GWL_PARTIAL,gap));
        assert(!C::CompleteEquipmentPositions(GWL_UNAVAILABLE,all));

        // Exercise the shared publication with independently classified
        // Live observations: zero, one and two older API copies must all
        // produce exactly one shared ordinary instance, not API quantity.
        const auto livePublish=[&](I::ReadModel v,const auto& receipt){
            I::ReindexView(v);
            I::ProjectEquipmentInstanceReferences(v,address,receipt,100000000);
            // Public definitions, not private API stock, classify the gear.
            for(auto& e:v.inventory.liveItems)if(e.slot.id==42&&e.slot.equipmentReference){
                e.rarity="Exotic";e.type="Weapon";e.name="Test item";
            }
            I::ReconcileEquipmentOwnership(v,address,receipt,100000000,C::CompleteEquipmentPositions(GWL_PARTIAL,receipt));
            I::ReindexView(v);return v;
        };
        const auto liveCount=[](const I::ReadModel& v){
            return std::count_if(v.inventory.rows.begin(),v.inventory.rows.end(),[](const Row& r){
                return r.slot.id==42&&r.slot.physicalLiveEquipment&&r.slot.character=="Hero";
            });
        };
        for(size_t oldCopies=0;oldCopies<=2;++oldCopies){
            auto input=base;input.inventory.rows.clear();
            if(oldCopies>0)input.inventory.rows.push_back(active);
            if(oldCopies>1)input.inventory.rows.push_back(inactive);
            // Matched or unrelated API records are not the source of the
            // new base's quantity, provenance or original observation time.
            const auto projected=livePublish(input,all);
            assert(count(projected)==1&&liveCount(projected)==1);
            assert(projected.inventory.rows.size()==1);
            const auto& owned=projected.inventory.rows.front();
            assert(owned.captured==100&&owned.apiObservedUs==0&&!owned.slot.equipmentReference&&
                !owned.slot.equipmentQuantityIncomplete&&owned.slot.equipmentTemplate==1);
            assert(!UsableLoose(owned.slot,"a","Hero",ItemFlags{},true,-1));
            LiveItemAdmission selected;selected.equipmentReferences=projected.displayEquipmentReferences;
            const auto groups=SearchInventory(projected.inventory,{},{}, "",{},{},{},{"42"},0,0,false,true,false,
                allowed,[](const Row&){return true;},[](const GuildRow&){return true;},[](const WalletRow&){return true;},{},{},selected);
            assert(groups.size()==1&&groups.front().count==1);
            assert(!HasUnknownItemQuantity(groups.front(),[](const Slot&){return true;}));
            const auto groupCounts=InventoryGroupCounts(groups.front(),[](const Slot& x){return GroupPath{x.account,x.character,x.scope};});
            assert(groupCounts.at({"a","Hero","Equipment"})==1);
            const auto detail=PrepareSelectedItem(projected.inventory,projected.index.at(42),42,{},false,allowed,selected);
            assert(detail.personalTotal==1&&!detail.unknownQuantity&&detail.currentQuantity.count(0));
            const auto sections=PhysicalSections(projected.inventory,{"a","Hero","Equipment"},false,false,selected);
            size_t tiles=0;
            for(const auto& section:sections)for(size_t i=0;i<section.cells.size();++i)if(section.ItemAt(i)==42){
                const auto* equipment=section.EquipmentAt(i);
                assert(equipment&&equipment->RetrievedQuantity()==1&&!equipment->HasApiQuantity()&&
                       std::string_view(equipment->QuantitySource())=="Live"&&equipment->observed.size()==2);
                ++tiles;
            }
            assert(tiles==1);
        }
        auto noApi=base;noApi.inventory.rows.clear();
        const auto separate=livePublish(noApi,distinct);
        assert(count(separate)==2&&liveCount(separate)==2);
        const auto lowerBound=livePublish(noApi,unknown);
        assert(count(lowerBound)==1&&liveCount(lowerBound)==1&&lowerBound.inventory.rows.front().slot.equipmentQuantityIncomplete);
        // One ordinary occupied position and no other possible positions
        // establishes exactly one item even without an equivalence group.
        auto singleton=unknown;
        for(auto& instance:singleton){
            auto& row=instance.equipment.appearance.equipment;
            if(row.template_index==1){row.state=GWL_SLOT_EMPTY;row.item_id={};}
        }
        const auto singletonProjection=livePublish(noApi,singleton);
        assert(count(singletonProjection)==1&&liveCount(singletonProjection)==1&&
            !singletonProjection.inventory.rows.front().slot.equipmentQuantityIncomplete);
        // Missing relic observations cannot conceal another ordinary weapon.
        // A category-complete skeleton can therefore retire the excess.
        const auto partialPositive=livePublish(noApi,missing);
        assert(count(partialPositive)==1&&liveCount(partialPositive)==1&&!partialPositive.inventory.rows.front().slot.equipmentQuantityIncomplete);
        const auto categoryOverlap=livePublish(base,missing);
        assert(count(categoryOverlap)==1&&liveCount(categoryOverlap)==1);
        // A genuinely unreadable weapon position cannot establish full
        // weapon membership. The overlap is replaced exactly once by Live.
        auto missingWeapon=all;
        for(auto& instance:missingWeapon)if(instance.equipment.appearance.equipment.slot==GWL_EQUIP_WEAPON_A_OFF)
            instance.equipment.appearance.equipment.state=GWL_SLOT_UNKNOWN;
        const auto partialOverlap=livePublish(base,missingWeapon);
        assert(count(partialOverlap)==2&&liveCount(partialOverlap)==1);
        const auto partialOnly=livePublish(noApi,missingWeapon);
        assert(count(partialOnly)==1&&liveCount(partialOnly)==1&&partialOnly.inventory.rows.front().slot.equipmentQuantityIncomplete);
        const auto selectedNewer=livePublish(newer,all);
        assert(count(selectedNewer)==2&&liveCount(selectedNewer)==0);
        auto apiEmpty=noApi;apiEmpty.inventory.states.push_back({"a","Equipment","Hero","Ready",1300,1300,false,false,1300000000});
        assert(count(livePublish(apiEmpty,all))==0); // preferred API empty scope
        apiEmpty.inventory.states.front().apiObservedUs=1299999999;
        assert(count(livePublish(apiEmpty,all))==1); // exactly below the shared 20min boundary
        // Complete membership is authoritative on a move to bags; no
        // invented replacement for tools, standalone stacks or another owner.
        auto emptyAll=all;
        for(auto& instance:emptyAll){
            auto& row=instance.equipment.appearance.equipment;
            row.state=GWL_SLOT_EMPTY;row.item_id={};instance.instance_group={};
        }
        auto moved=base;auto inBag=active;inBag.slot.scope="Bags";inBag.slot.position="0/0";
        moved.inventory.rows.push_back(inBag);
        const auto afterMove=livePublish(moved,emptyAll);
        assert(count(afterMove)==0&&liveCount(afterMove)==0);
        assert(std::any_of(afterMove.inventory.rows.begin(),afterMove.inventory.rows.end(),[](const Row& r){return r.slot.id==42&&r.slot.scope=="Bags";}));
        assert(std::any_of(afterMove.inventory.rows.begin(),afterMove.inventory.rows.end(),[](const Row& r){return r.slot.id==43&&r.slot.count==1;}));
        assert(std::any_of(afterMove.inventory.rows.begin(),afterMove.inventory.rows.end(),[](const Row& r){return r.slot.id==55&&r.slot.count==6;}));
        const auto armoryProjection=livePublish(legendary,all);
        assert(liveCount(armoryProjection)==0);
        auto wrongIdentity=noApi;wrongIdentity.blockedCredentials.insert("a");
        assert(liveCount(livePublish(wrongIdentity,all))==0);
    }
    return 0;
}
