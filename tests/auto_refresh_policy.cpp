#include "BoundedWait.h"
#include "../src/AutoRefreshPolicy.h"
#include <cassert>
#include "../src/ArenaNetAdmission.h"
#include "../src/StartupCoordinator.h"
#include "../src/PublicCatalogCache.h"
#include "../src/RepositoryWorker.h"
#include "../src/WikiAcquisition.h"
#include <iostream>
#include <thread>
#include <atomic>
#include <vector>
int case_auto_refresh_policy(int, char**) {
    using namespace AlterEgo::AutoRefreshPolicy;
    assert(!Enabled());
    assert(!AllowRequest(false));
    assert(AllowRequest(true));
    assert(DefaultEnabled&&!AccountAvailable());
    SetEnabled(DefaultEnabled);
    assert(PreferenceEnabled()&&!Enabled()&&!AllowRequest(false)&&PublicNetworkAllowed(true));
    for(uint32_t i=0;i<static_cast<uint32_t>(Dataset::Count);++i){
        const auto d=static_cast<Dataset>(i);assert(!Enabled(d)&&!AllowRequest(false,d)&&AllowRequest(true,d));
    }
    SetAccountAvailable(true);
    assert(Enabled()&&PublicNetworkAllowed(false));
    assert(AllowRequest(false));
    assert(AllowRequest(true));
    SetEnabled(false);
    assert(!Enabled());
    assert(!AllowRequest(false));
    assert(AllowRequest(true));
    SetEnabled(true);
    SetIncluded(Dataset::Wallet,false);
    assert(!Enabled(Dataset::Wallet)&&Enabled(Dataset::Bank));
    assert(AllowRequest(true,Dataset::Wallet)&&!AllowRequest(false,Dataset::Wallet));
    SetMask(0xffffffffu);assert(GetMask()==AllMask&&Enabled(Dataset::Wallet));
    SetAccountAvailable(false);assert(PreferenceEnabled()&&!Enabled(Dataset::Bank)&&!PublicNetworkAllowed(false));
    assert(PublicNetworkAllowed(true)&&AllowRequest(true,Dataset::PublicCatalog));
    SetAccountAvailable(true);assert(Enabled(Dataset::Bank));
    SetEnabled(false);assert(!Enabled(Dataset::Bank)&&Included(Dataset::Bank)&&!PublicNetworkAllowed(false));
    SetAccountAvailable(false);
    {
        using namespace AlterEgo::RefreshEngine;
        auto first=ClaimIds("commerce_item_prices",{11,12,11});assert(first->ids.size()==2);
        assert(InspectId("commerce_item_prices",11).pending);
        auto overlap=ClaimIds("commerce_item_prices",{12,13},true);assert(overlap->ids.size()==1&&overlap->ids.front()==13);
        first->attempted.insert(11);first.reset();
        assert(!InspectId("commerce_item_prices",11).pending&&InspectId("commerce_item_prices",11).retrySeconds>0);
        assert(ClaimIds("commerce_item_prices",{11,12})->ids.size()==1);
        assert(ClaimIds("commerce_item_prices",{11},true)->ids.size()==1);
        overlap.reset();
        auto batch=ClaimIds("commerce_item_prices",{21,22});std::vector<uint32_t> firstId{21};
        batch->ReleaseIds(firstId.begin(),firstId.end(),true);
        assert(!InspectId("commerce_item_prices",21).pending&&InspectId("commerce_item_prices",22).pending);
        auto newer=ClaimIds("commerce_item_prices",{21});assert(newer->ids.size()==1);
        batch.reset();assert(InspectId("commerce_item_prices",21).pending&&!InspectId("commerce_item_prices",22).pending);
        newer.reset();ResetMetadata();
    }
    {
        namespace F=AlterEgo::RefreshEngine;namespace W=AlterEgo::WikiAcquisition;
        using O=AlterEgo::ApiActivity::ScopeOutcome;
        using D=F::ReferenceDataset;using K=F::ScopeKind;using E=F::EntityType;using S=F::ReferenceSource;
        auto item=F::ReferenceScope{S::Wiki,D::Vendors,K::Relationship,{F::ScopeIdentity::Numeric(E::Item,17)}};
        auto skin=item;skin.identities[0]=F::ScopeIdentity::Numeric(E::Skin,17);
        auto anet=item;anet.source=S::ArenaNet;
        auto dataset=item;dataset.dataset=D::Containers;
        auto page=item;page.identities[0]=F::ScopeIdentity::Page("Exact_Page");
        auto other=page;other.identities[0]=F::ScopeIdentity::Page("Exact Page");
        auto compound=item;compound.kind=K::Compound;compound.identities.push_back(skin.identities[0]);
        auto reversed=compound;std::reverse(reversed.identities.begin(),reversed.identities.end());
        auto cost=item;cost.role=F::ScopeRole::Cost;
        auto sold=item;sold.role=F::ScopeRole::SoldItem;
        auto raid=F::ReferenceScope{S::Wiki,D::RaidBounties,K::Dataset,{}};
        auto fractal=raid;fractal.dataset=D::DailyFractals;
        auto contextual=compound;contextual.identities.push_back(F::ScopeIdentity::Context("Daily/PvE"));
        auto role1=F::ClaimScope(cost),role2=F::ClaimScope(sold),rotation1=F::ClaimScope(raid),rotation2=F::ClaimScope(fractal);
        auto contextClaim=F::ClaimScope(contextual);assert(role1&&role2&&rotation1&&rotation2&&contextClaim);
        role1.reset();role2.reset();rotation1.reset();rotation2.reset();contextClaim.reset();
        auto claim=F::ClaimScope(item);assert(claim&&!F::ClaimScope(item,true));
        auto c1=F::ClaimScope(skin),c2=F::ClaimScope(anet),c3=F::ClaimScope(dataset);
        auto c4=F::ClaimScope(page),c5=F::ClaimScope(other),c6=F::ClaimScope(compound),c7=F::ClaimScope(reversed);
        assert(c1&&c2&&c3&&c4&&c5&&c6&&c7);
        assert(F::ClaimIds("vendors",{17})->ids.size()==1);
        claim->Finish(O::Failed,true);assert(!F::ClaimScope(item));
        assert(std::string(W::SelectedIssue({},F::InspectScope(item)))=="Wiki retrieval failed");
        auto manual=F::ClaimScope(item,true);assert(manual);manual->Finish(O::Cancelled);
        assert(!F::ClaimScope(item));manual=F::ClaimScope(item,true);assert(manual);
        manual->Finish(O::Complete);assert(F::ClaimScope(item));
        auto emptyClaim=F::ClaimScope(item,true,W::For(D::Vendors).retry);assert(emptyClaim);
        emptyClaim->Finish(W::Outcome(W::Qualification::NoFacts),true);
        const auto emptyStatus=F::InspectScope(item);
        assert(emptyStatus.retrySeconds>0&&!F::ClaimScope(item));
        assert(!W::SelectedIssue({0,100},emptyStatus));
        assert(!W::SelectedEligibility(D::Vendors,{},emptyStatus,1000).due);
        auto retryEmpty=F::ClaimScope(item,true);assert(retryEmpty);retryEmpty->Finish(O::Cancelled);
        assert(!F::ClaimScope(item)&&!W::SelectedIssue({},F::InspectScope(item)));
        auto invalidClaim=F::ClaimScope(item,true);assert(invalidClaim);invalidClaim->Finish(O::Invalid);
        assert(std::string(W::SelectedIssue({},F::InspectScope(item)))=="Invalid Wiki response");
        auto resetClaim=F::ClaimScope(item,true);assert(resetClaim);resetClaim->Finish(O::Complete);
        c1.reset();assert(F::ClaimScope(skin));
        c2.reset();c3.reset();c4.reset();c5.reset();c6.reset();c7.reset();claim.reset();manual.reset();
        F::ResetMetadata();
        std::vector<std::shared_ptr<F::ScopeClaim>> pending;
        for(uint32_t id=1;id<=F::ScopedPendingLimit;++id){
            item.identities[0]=F::ScopeIdentity::Numeric(E::Item,id);
            pending.push_back(F::ClaimScope(item));assert(pending.back());
        }
        item.identities[0]=F::ScopeIdentity::Numeric(E::Item,9999);
        assert(!F::ClaimScope(item));assert(F::ClaimScope(anet));
        pending.clear();assert(F::ClaimScope(item));F::ResetMetadata();
        assert(W::For(D::SpecialEvents).retry==3600&&W::For(D::EventSchedules).interval==7*86400);
        assert(W::For(D::Vendors).interval==30*86400&&W::For(D::Containers).retry==86400);
        assert(W::For(D::RaidBounties).interval==7*86400&&W::For(D::DailyFractals).interval==7*86400);
        assert(W::For(D::RecommendedFractals).interval==7*86400&&W::For(D::FractalScales).retry==86400);
        const int64_t now=4000000;
        assert(!W::Eligibility(D::Vendors,{now-1,0},now).due);
        assert(W::Eligibility(D::Vendors,{0,0},now).due);
        assert(!W::Eligibility(D::Vendors,{0,now-1},now).due);
        assert(W::Eligibility(D::Vendors,{0,now-1},now,true).due);
        assert(!W::Eligibility(D::SpecialEvents,{0,now-3599},now).due);
        assert(W::Eligibility(D::SpecialEvents,{0,now-3600},now).due);
        auto& workers=AlterEgo::Background::Workers();
        assert(workers.Open());SetEnabled(true);SetAccountAvailable(true);
        for(int i=0;i<1000;++i)assert(!W::Admit(item,W::Demand::Browsing,{0,0},now,true));
        assert(!W::Admit(item,W::Demand::Selected,{0,0},now,false));
        assert(!W::Admit(item,W::Demand::Selected,{now-1,0},now,true));
        auto selected=W::Admit(item,W::Demand::Selected,{0,0},now,true);assert(selected);
        assert(!W::Admit(item,W::Demand::Selected,{0,0},now,true));
        selected->Finish(O::Complete);selected.reset();
        SetEnabled(false);SetAccountAvailable(false);
        auto child=item;child.kind=K::Dependent;child.identities.push_back(F::ScopeIdentity::Page("Exact dependency"));
        auto second=child;second.identities.back()=F::ScopeIdentity::Page("Second dependency");
        auto unrelated=child;unrelated.identities.front()=F::ScopeIdentity::Numeric(E::Item,777);
        using Auth=W::Authorization;
        assert(!W::Admit(item,W::Demand::Selected,{0,0},now,true));
        assert(!W::Admit(child,W::Demand::Dependent,{0,0},now,true,Auth::Manual));
        assert(!W::Admit(item,W::Demand::Browsing,{0,0},now,true,Auth::Manual));
        assert(!W::Admit(item,W::Demand::Selected,{0,0},now,false,Auth::Manual,{child}));
        assert(!W::Admit(item,W::Demand::Selected,{0,0},now,true,Auth::Manual,{unrelated}));
        assert(!W::Admit(item,W::Demand::Selected,{0,0},now,true,Auth::Manual,{child,child}));
        auto root=W::Admit(item,W::Demand::Selected,{0,now-1},now,true,Auth::Manual,{child,second},
                          {3,1,2,100,100,300});
        assert(root&&root->Reason()==AlterEgo::ApiActivity::Reason::Manual&&root->Request(20,true));
        assert(!root->AdmitDependent(unrelated,{0,0},now,true,20));
        assert(!root->AdmitDependent(child,{0,0},now,false,20));
        assert(!root->AdmitDependent(child,{now-1,0},now,true,20));
        assert(!root->AdmitDependent(child,{0,now-1},now,true,20));
        auto busyChild=F::ClaimScope(child);assert(busyChild);
        assert(!root->AdmitDependent(child,{0,0},now,true,20));
        busyChild->Finish(O::Failed);
        assert(!root->AdmitDependent(child,{0,0},now,true,20)); // inherited permission does not bypass child cooldown
        auto clear=F::ClaimScope(child,true);assert(clear);clear->Finish(O::Complete);
        assert(!root->AdmitDependent(child,{0,0},now,true,101));
        auto authorized=root->AdmitDependent(child,{0,0},now,true,20);assert(authorized);
        authorized->Finish(O::Complete);assert(!root->AdmitDependent(child,{0,0},now,true,20));
        assert(root->ContinueOffset(20,0,10,true));
        assert(!root->AdmitDependent(second,{0,0},now,true,20)); // shared request budget exhausted
        root->Finish(O::Complete);assert(!root->Allowed(true));
        assert(!root->AdmitDependent(second,{0,0},now,true,20));
        root.reset();authorized.reset();busyChild.reset();clear.reset();
        auto datasetChild=F::ReferenceScope{S::Wiki,D::RaidBounties,K::Dependent,
            {F::ScopeIdentity::Page("Template:Daily Raid Bounties"),F::ScopeIdentity::Page("Template:Anchor")}};
        auto datasetRoot=W::Admit(raid,W::Demand::DatasetRefresh,{0,0},now,true,Auth::Manual,{datasetChild});
        assert(datasetRoot&&datasetRoot->Request(20,true));
        // Use the same acquisition authorization and cancellable transport
        // admission predicate as WikiConsumerRuntime/GetWikiEx. Hold the
        // shared gate, depart, then re-enter: the old visit cannot send.
        {
            using namespace std::chrono;
            AlterEgo::ArenaNet::Admission wikiQueue;
            assert(wikiQueue.Acquire([]{return false;},seconds(1)));
            std::atomic<uint64_t> visit{6};
            const auto token=visit.load();
            auto queued=W::Admit(fractal,W::Demand::DatasetRefresh,{0,0},now,true,Auth::Manual);
            assert(queued&&queued->Request(20,true));
            Skinventory::HttpResponse response;
            std::thread waiting([&]{
                Skinventory::HttpClient::Cancellation stop=[&]{return !queued->Allowed(visit.load()==token);};
                if(wikiQueue.Acquire(stop,seconds(5))){
                    if(!stop())response.MarkTransportEntry();
                    wikiQueue.Release();
                }
                queued->Finish(stop()?O::Cancelled:O::Complete,true);
            });
            TestSupport::WaitUntil([&]{return wikiQueue.Waiting()==1;});
            visit.store(7);visit.store(10); // leave and revisit
            // Cancel while the previous transport still owns the gate.
            TestSupport::WaitUntil([&]{return wikiQueue.Waiting()==0;});
            waiting.join();
            assert(!response.attempted&&!queued->Allowed(true));
            queued.reset();
            // No synthetic failure cooldown; unrelated and new visits can proceed.
            assert(F::ClaimScope(fractal));
            wikiQueue.Release();
            assert(wikiQueue.Acquire([]{return false;},seconds(1)));
            wikiQueue.Release();
        }
        workers.RequestStop();
        assert(!datasetRoot->AdmitDependent(datasetChild,{0,0},now,true,20));
        datasetRoot->Finish(O::Cancelled);datasetRoot.reset();
        assert(!W::Admit(item,W::Demand::Selected,{0,0},now,true,Auth::Manual));workers.JoinAll();
        SetEnabled(false);SetAccountAvailable(false);F::ResetMetadata();
        W::Budget budget({3,1,1,10,20,30});
        assert(!budget.Request(11));assert(budget.Request(10));assert(budget.Request(5,true));
        assert(!budget.Request(5,true));assert(budget.Request(5,false,true));assert(!budget.Request(1));
        assert(budget.Response(20)&&budget.Response(10)&&!budget.Response(1));
        W::Budget offsets({4,2,1,100,100,400});assert(offsets.Request(10));
        assert(offsets.ContinueOffset(20,0,20));assert(!offsets.ContinueOffset(20,0,20));
        assert(!offsets.ContinueOffset(20,20,20));assert(!offsets.ContinueToken(20,"other"));
        assert(offsets.ContinueOffset(20,20,40));assert(!offsets.ContinueOffset(20,40,60));
        W::Budget tokens({4,2,1,100,100,400});assert(tokens.ContinueToken(20,"abc"));
        assert(!tokens.ContinueToken(20,"abc")&&!tokens.ContinueOffset(20,0,10));
        assert(tokens.ContinueToken(20,"xyz")&&!tokens.ContinueToken(20,"next"));
        W::SourceEvidence ev;ev.attempted=true;ev.transportComplete=true;
        assert(W::Qualify(ev)==W::Qualification::Invalid);
        ev.envelope=ev.bounded=ev.scope=ev.consistent=ev.noErrors=true;
        ev.hasQualifiedFacts=true;assert(W::Qualify(ev)==W::Qualification::Invalid);
        ev.warningsQualified=true;auto q=W::Qualify(ev);
        assert(q==W::Qualification::Partial&&!W::AdvanceCoverage(q,now,now-1));
        assert(W::ApplyFact(q,now,now-1,true)&&!W::ApplyFact(q,now,now-1,false)&&!W::ApplyFact(q,now-2,now-1,true));
        assert(!W::ApplyAssociation(q,now,now-1,W::Association::Unresolved));
        assert(!W::ApplyAssociation(q,now,now-1,W::Association::Ambiguous));
        assert(W::ApplyAssociation(q,now,now-1,W::Association::Qualified));
        assert(!W::AllowRemoval(ev,now,now-1));ev.removal=W::SourceEvidence::Removal::ExplicitFact;
        assert(W::AllowRemoval(ev,now,now-1));ev.removal=W::SourceEvidence::Removal::CompleteScope;
        assert(!W::AllowRemoval(ev,now,now-1));ev.removal=W::SourceEvidence::Removal::None;
        ev.paginationComplete=ev.dependenciesComplete=ev.coverageProven=true;
        assert(W::AdvanceCoverage(W::Qualify(ev),now,now-1)&&!W::AllowRemoval(ev,now,now-1));
        W::RevisionSet before{{1,101,"Template:Primary"},{{2,202,"Template:Anchor"},{3,303,"Template:Scales"}},true,1};
        auto after=before;std::reverse(after.dependencies.begin(),after.dependencies.end());
        assert(W::CanReverifyUnchangedPage(W::Qualification::Complete,raid,before,raid,after,ev));
        assert(!W::CanReverifyUnchangedPage(W::Qualification::Partial,raid,before,raid,after,ev));
        assert(!W::CanReverifyUnchangedPage(W::Qualification::Complete,raid,before,fractal,after,ev));
        after.qualificationContract=2;
        assert(!W::CanReverifyUnchangedPage(W::Qualification::Complete,raid,before,raid,after,ev));
        after=before;after.qualificationContract=0;
        assert(!W::CanReverifyUnchangedPage(W::Qualification::Complete,raid,before,raid,after,ev));
        auto unknown=before;unknown.qualificationContract=0;
        assert(!W::CanReverifyUnchangedPage(W::Qualification::Complete,raid,unknown,raid,unknown,ev));
        after=before;after.dependencies.pop_back();assert(!W::CanReverifyUnchangedPage(W::Qualification::Complete,raid,before,raid,after,ev));
        after=before;after.dependencies[0].revisionId++;assert(!W::CanReverifyUnchangedPage(W::Qualification::Complete,raid,before,raid,after,ev));
        after=before;after.dependenciesComplete=false;assert(!W::CanReverifyUnchangedPage(W::Qualification::Complete,raid,before,raid,after,ev));
        ev.hasQualifiedFacts=false;assert(W::Qualify(ev)==W::Qualification::Invalid);
        ev.observedEmpty=true;assert(W::Qualify(ev)==W::Qualification::NoFacts);
        assert(!W::AdvanceCoverage(W::Qualify(ev),now,now-1)&&!W::AllowRemoval(ev,now,now-1));
        ev.observedEmpty=false;
        ev.authoritativeEmpty=true;assert(W::Qualify(ev)==W::Qualification::Empty);
        assert(!W::AllowRemoval(ev,now,now-1));ev.removal=W::SourceEvidence::Removal::CompleteScope;assert(W::AllowRemoval(ev,now,now-1));
        ev.cancelled=true;assert(W::Qualify(ev)==W::Qualification::Cancelled);
        ev.cancelled=false;ev.attempted=false;assert(W::Qualify(ev)==W::Qualification::Unattempted);
        const auto start=std::chrono::steady_clock::now();
        for(unsigned i=0;i<10000;++i){auto owned=F::ClaimScope(item);assert(owned);assert(!F::ClaimScope(item));owned->Finish(O::Complete);}
        const auto elapsed=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count();
        assert(F::Metadata().records.empty());
        // Compare identical legacy numeric lookup workloads against the old
        // pair-only map and current variant-key map; allocation outside timing.
        using Entry=F::MetadataRegistry::Entry;
        std::map<F::LegacyKey,Entry> legacy;
        std::map<F::RegistryKey,Entry> mixed;
        std::vector<F::LegacyKey> probes;std::vector<F::RegistryKey> mixedProbes;
        for(uint32_t id=1;id<=10000;++id){
            F::LegacyKey k{"items",id};legacy.emplace(k,Entry{true,{}});mixed.emplace(k,Entry{true,{}});
            F::LegacyKey probe{"items",1+(id*7919)%10000};probes.push_back(probe);mixedProbes.emplace_back(probe);
        }
        auto measure=[](const auto& map,const auto& keys){
            const auto start=std::chrono::steady_clock::now();size_t hits=0;
            for(int repeat=0;repeat<20;++repeat)for(const auto& key:keys){
                const auto it=map.find(key);if(it!=map.end()&&it->second.pending)++hits;
            }
            const auto micros=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count();
            assert(hits==200000);return micros;
        };
        const auto legacyUs=measure(legacy,probes),mixedUs=measure(mixed,mixedProbes);
        std::cout<<"wiki_registry: legacy key bytes="<<sizeof(F::LegacyKey)<<" shared key bytes="<<sizeof(F::RegistryKey)
                 <<" legacy value bytes="<<sizeof(decltype(legacy)::value_type)
                 <<" shared value bytes="<<sizeof(decltype(mixed)::value_type)
                 <<" 10000 claim/coalesce/release cycles us="<<elapsed<<" retained="<<F::Metadata().records.size()
                 <<" 200000 legacy lookup us="<<legacyUs<<" shared lookup us="<<mixedUs<<"\n";
        F::ResetMetadata();
    }
    using namespace std::chrono;
    AlterEgo::ArenaNet::Admission queue(2);
    assert(queue.Acquire([]{return false;},seconds(1)));
    std::vector<int> order;
    auto worker=[&](int id){assert(queue.Acquire([]{return false;},seconds(5)));order.push_back(id);queue.Release();};
    std::thread one(worker,1);
    TestSupport::WaitUntil([&]{return queue.Waiting()==1;});
    std::thread two(worker,2);
    TestSupport::WaitUntil([&]{return queue.Waiting()==2;});
    assert(!queue.Acquire([]{return false;},milliseconds(10)));
    queue.Release();one.join();two.join();
    assert((order==std::vector<int>{1,2}));
    assert(queue.Acquire([]{return false;},seconds(1)));
    assert(!queue.Acquire([]{return false;},milliseconds(10)));
    assert(queue.Waiting()==0);queue.Release();
    assert(!queue.Acquire([]{return true;},seconds(1)));
    // Pending interactive and objective requests precede background work,
    // but the currently admitted request remains non-preemptible.
    AlterEgo::ArenaNet::Admission priorityQueue(8);
    assert(priorityQueue.Acquire([]{return false;},seconds(1)));
    order.clear();
    auto prioritized=[&](int id,unsigned priority){
        assert(priorityQueue.Acquire([]{return false;},seconds(5),priority));
        order.push_back(id);priorityQueue.Release();
    };
    std::thread background(prioritized,1,0);
    TestSupport::WaitUntil([&]{return priorityQueue.Waiting()==1;});
    std::thread manual(prioritized,2,3);
    TestSupport::WaitUntil([&]{return priorityQueue.Waiting()==2;});
    std::thread objective(prioritized,3,2);
    TestSupport::WaitUntil([&]{return priorityQueue.Waiting()==3;});
    std::thread manual2(prioritized,4,3);
    TestSupport::WaitUntil([&]{return priorityQueue.Waiting()==4;});
    priorityQueue.Release();background.join();manual.join();objective.join();manual2.join();
    assert((order==std::vector<int>{2,4,3,1}));
    // Injected transport: actual worker registry, one-shot startup pacing,
    // public freshness predicate, consent-aware queue and repository owner.
    // No WinINet, host callbacks or source requests occur in this fixture.
    {
        namespace AE=AlterEgo;
        namespace A=AE::ApiActivity;
        using Batch=AE::Startup::PublicBatch;
        using Task=Batch::Task;
        Batch batch;Batch::Eligibility enabled{true,true,true,true,true,true};
        auto tick=Batch::Clock::time_point{}+seconds(60);
        AE::Background::WorkerGroup jobs;assert(jobs.Open());
        AE::ArenaNet::Admission transport;
        AE::Database::RepositoryWorker<int> repository;
        A::Recorder activity;
        std::atomic<unsigned> launched{0},entered{0},repoEntered{0},deferred{0},queuedRepo{0};
        const int64_t now=1700000000;
        SetAccountAvailable(true);SetEnabled(true);SetMask(AllMask);
        auto healthy=[&](int64_t success){return !AE::PublicCatalog::Due(success,0,now,false);};
        unsigned checks=0;
        for(size_t i=0;i<Batch::Count;++i){
            assert(batch.Take(enabled,tick+Batch::Spacing*i,false));++checks;
            assert(healthy(now-60));
        }
        assert(checks==6&&launched==0&&activity.Read().endpoints[static_cast<size_t>(A::Endpoint::Catalog)].started==0);
        // Freshness checks run with no main-window dependency; the real
        // host callback invokes this same batch before the hidden return.
        batch.Reset();
        assert(transport.Acquire([]{return false;},seconds(1)));
        std::promise<void> held,release;
        auto released=release.get_future();
        auto blocker=std::async(std::launch::async,[&]{
            repository.Call([&](auto&){held.set_value();TestSupport::WaitReady(released);});
        });
        TestSupport::WaitReady(held.get_future());
        std::vector<int> transportOrder;
        std::atomic<long long> manualWaitUs{0};
        const auto submit=[&](int id,A::Reason reason){
            const auto queued=steady_clock::now();
            const bool manual=reason==A::Reason::Manual;
            assert(jobs.Launch([&,id,reason,manual,queued]{
                A::ReasonScope scope(reason);
                const auto stop=[&]{return jobs.Stopping()||!PublicNetworkAllowed(manual);};
                if(!transport.Acquire(stop,seconds(5),A::Priority(reason))){++deferred;return;}
                if(stop()){transport.Release();++deferred;return;}
                transportOrder.push_back(id);
                if(manual)manualWaitUs=duration_cast<microseconds>(steady_clock::now()-queued).count();
                activity.Start(A::Endpoint::Catalog,A::Now(),reason);
                ++entered;activity.Finish(A::Endpoint::Catalog,200,true);
                transport.Release();
                ++queuedRepo;
                repository.Call([&](auto&){++repoEntered;});
            }));
            ++launched;
        };
        assert(batch.Take(enabled,tick,false)==Task::VaultMetadata);
        assert(!healthy(0));submit(1,A::Reason::Background);
        TestSupport::WaitUntil([&]{return transport.Waiting()==1;});
        submit(2,A::Reason::Manual);
        TestSupport::WaitUntil([&]{return transport.Waiting()==2;});
        assert(!batch.Take(enabled,tick,false));
        transport.Release();
        TestSupport::WaitUntil([&]{return queuedRepo==2;});
        assert(repoEntered==0&&entered==2); // repository contention does not hold HTTP admission
        assert((transportOrder==std::vector<int>{2,1}));
        release.set_value();TestSupport::WaitReady(blocker);blocker.get();
        TestSupport::WaitUntil([&]{return repoEntered==2&&jobs.ActiveCount()==0;});
        assert(transport.Acquire([]{return false;},seconds(1)));
        assert(batch.Take(enabled,tick+seconds(1),false)==Task::ItemStats);
        submit(3,A::Reason::Background);
        TestSupport::WaitUntil([&]{return transport.Waiting()==1;});
        SetEnabled(false);
        assert(!batch.Take({},tick+seconds(2),false));
        TestSupport::WaitUntil([&]{return deferred==1&&transport.Waiting()==0;});
        submit(4,A::Reason::Manual);
        TestSupport::WaitUntil([&]{return transport.Waiting()==1;});
        transport.Release();
        TestSupport::WaitUntil([&]{return repoEntered==3&&jobs.ActiveCount()==0;});
        assert(entered==3&&launched==4);
        // Stop while queued and then reopen the same registry.
        assert(transport.Acquire([]{return false;},seconds(1)));
        submit(5,A::Reason::Manual);
        TestSupport::WaitUntil([&]{return transport.Waiting()==1;});
        jobs.RequestStop();jobs.JoinAll();transport.Release();
        assert(deferred==2&&transport.Waiting()==0&&entered==3);
        assert(!batch.Take(enabled,tick+seconds(3),true));
        assert(jobs.Open());assert(batch.Take(enabled,tick+seconds(4),false)==Task::VaultMetadata);
        jobs.JoinAll();SetEnabled(false);SetAccountAvailable(false);
        const auto counted=activity.Read();
        assert(counted.reasons[0][static_cast<size_t>(A::Reason::Manual)]==2);
        assert(counted.reasons[0][static_cast<size_t>(A::Reason::Background)]==1);
        assert(counted.endpoints[static_cast<size_t>(A::Endpoint::Catalog)].started==3);
        std::cout<<"startup admission injected: healthy_checks="<<checks<<" healthy_workers=0 healthy_http=0"
            <<" workers="<<launched<<" transport_entries="<<entered<<" deferred="<<deferred
            <<" repository_commands="<<repoEntered<<" contending_commands=2 manual_wait_us="<<manualWaitUs<<"\n";
    }
    return 0;
}
