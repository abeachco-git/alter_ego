#include "BoundedWait.h"
#include "../src/AutoRefreshPolicy.h"
#include <cassert>
#include "../src/ArenaNetAdmission.h"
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
        auto manual=F::ClaimScope(item,true);assert(manual);manual->Finish(O::Cancelled);
        assert(!F::ClaimScope(item));manual=F::ClaimScope(item,true);assert(manual);
        manual->Finish(O::Complete);assert(F::ClaimScope(item));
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
        workers.RequestStop();selected->Finish(O::Cancelled);selected.reset();
        assert(!W::Admit(item,W::Demand::Selected,{0,0},now,true));workers.JoinAll();
        SetEnabled(false);SetAccountAvailable(false);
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
        W::RevisionSet before{{1,101,"Template:Primary"},{{2,202,"Template:Anchor"},{3,303,"Template:Scales"}},true};
        auto after=before;std::reverse(after.dependencies.begin(),after.dependencies.end());
        assert(W::CanReverifyUnchangedPage(W::Qualification::Complete,raid,before,raid,after,ev));
        assert(!W::CanReverifyUnchangedPage(W::Qualification::Partial,raid,before,raid,after,ev));
        assert(!W::CanReverifyUnchangedPage(W::Qualification::Complete,raid,before,fractal,after,ev));
        after.dependencies.pop_back();assert(!W::CanReverifyUnchangedPage(W::Qualification::Complete,raid,before,raid,after,ev));
        after=before;after.dependencies[0].revisionId++;assert(!W::CanReverifyUnchangedPage(W::Qualification::Complete,raid,before,raid,after,ev));
        after=before;after.dependenciesComplete=false;assert(!W::CanReverifyUnchangedPage(W::Qualification::Complete,raid,before,raid,after,ev));
        ev.hasQualifiedFacts=false;assert(W::Qualify(ev)==W::Qualification::Invalid);
        ev.authoritativeEmpty=true;assert(W::Qualify(ev)==W::Qualification::Empty);
        assert(!W::AllowRemoval(ev,now,now-1));ev.removal=W::SourceEvidence::Removal::CompleteScope;assert(W::AllowRemoval(ev,now,now-1));
        ev.cancelled=true;assert(W::Qualify(ev)==W::Qualification::Cancelled);
        ev.cancelled=false;ev.attempted=false;assert(W::Qualify(ev)==W::Qualification::Unattempted);
        const auto start=std::chrono::steady_clock::now();
        for(unsigned i=0;i<10000;++i){auto owned=F::ClaimScope(item);assert(owned);assert(!F::ClaimScope(item));owned->Finish(O::Complete);}
        const auto elapsed=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count();
        std::cout<<"reference registry legacy key bytes="<<sizeof(F::LegacyKey)<<" shared key bytes="<<sizeof(F::RegistryKey)
                 <<" 10000 claim/coalesce/release cycles us="<<elapsed<<" retained="<<F::Metadata().records.size()<<"\n";
        assert(F::Metadata().records.empty());F::ResetMetadata();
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
    return 0;
}
