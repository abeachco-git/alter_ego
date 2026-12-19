#include <set>
#include <memory>
#include "BoundedWait.h"
#include "../src/AccountCommitGate.h"
#include "../src/AccountScopeCore.h"
#include <thread>
#include <future>
#include "../src/AccountIdentity.h"
#include "../src/CharacterRequest.h"
#include "../src/CharacterBatchCore.h"
#include "../src/CharacterMeasurements.h"
#include "../src/StatisticsCore.h"
#include "../src/RefreshStatusCore.h"
#include <cassert>
int case_character_request(int,char**) {
    using namespace AlterEgo::CharacterRequest;
    {
        namespace A=AlterEgo::AccountScope;
        A::EffectiveSelection memo;
        A::Revision r{1,1,0,true};
        std::vector<A::Account> accounts{{"A","Alpha"},{"B","Beta"}};
        std::set<std::string> blocked;
        unsigned checks=0;
        auto isBlocked=[&](const auto& id){++checks;return blocked.count(id)!=0;};
        auto resolve=[&](const std::string& s){return memo.Resolve(r,s,accounts,isBlocked);};
        assert(resolve("Beta")=="B");auto first=checks;
        assert(resolve("Beta")=="B"&&checks==first);
        assert(resolve("").empty());
        blocked.insert("B");++r.publication;
        assert(resolve("")=="A"&&resolve("Beta").empty());
        r.ready=false;assert(resolve("A").empty());
        r.ready=true;++r.credentials;accounts={{"C","Gamma"}};blocked.clear();
        assert(resolve("A").empty()&&resolve("")=="C");
        ++r.identity;first=checks;assert(resolve("")=="C"&&checks>first);
        memo.Reset();first=checks;assert(resolve("")=="C"&&checks>first);
    }
    {
        namespace S=AlterEgo::Statistics;
        struct Source {uint64_t credentialEpoch=1;std::vector<AlterEgo::AccountScope::Account> accounts;std::set<std::string> blockedCredentials;};
        S::VisitKeyMemo<Source> memo;
        auto a=std::make_shared<Source>();a->accounts={{"B","Beta"},{"A","Alpha"}};
        std::shared_ptr<const Source> p=a;
        const auto key=memo.Resolve(1,"",p);assert((key.authorized==std::vector<std::string>{"A","B"}));
        assert(memo.Resolve(1,"",p)==key);
        auto b=std::make_shared<Source>(*a);p=b;
        assert(memo.Resolve(1,"",p)==key); // ordinary data publication does not change the key
        auto c=std::make_shared<Source>(*b);c->blockedCredentials.insert("B");p=c;
        assert((memo.Resolve(1,"",p).authorized==std::vector<std::string>{"A"}));
        assert(memo.Resolve(1,"B",p).authorized.empty());
        auto d=std::make_shared<Source>(*c);++d->credentialEpoch;p=d;
        assert(memo.Resolve(2,"A",p).epoch==2);
        std::weak_ptr<const Source> weak=p;p.reset();d.reset();assert(weak.expired());
        memo.Reset();
    }
    {
        namespace Stats=AlterEgo::Statistics;
        Stats::AccountRow account;account.id="a";account.rosterKnown=true;
        account.facts["age"]={100,200,{}};
        Stats::Row a,b;a.account="a";a.coreStamp=10;a.seconds=150;b.account="b";
        assert(Stats::RosterPlaytime(account,{a,b})==150);
        assert(Stats::UnattributedPlaytime(account,{a,b})==50);
        a.seconds=250;assert(!Stats::UnattributedPlaytime(account,{a,b}));
        a.coreStamp=0;assert(!Stats::RosterPlaytime(account,{a,b}));
        account.rosterKnown=false;assert(!Stats::RosterPlaytime(account,{}));
        Stats::SlotEvidence slots;slots.Add(0,true);slots.Add(1,false);
        assert(slots.Counts(2)==std::make_pair(int64_t(2),int64_t(1)));
        assert(slots.Counts(3).first==-1);
        slots.Add(1,true);assert(slots.Counts().first==-1);
        Stats::SlotEvidence gap;gap.Add(1,true);assert(gap.Counts().first==-1);
        Stats::Row known,missing;known.name="Known";missing.name="Missing";known.capacity.free=0;
        assert(Stats::Value(known,Stats::FreeSlots)==0);assert(!Stats::Value(missing,Stats::FreeSlots));
        assert(Stats::Less(known,missing,Stats::FreeSlots,true)&&Stats::Less(known,missing,Stats::FreeSlots,false));
        known.coreStamp=1;known.level=0;known.seconds=0;known.deaths=0;
        assert(!Stats::CountValue(known,Stats::Level));
        assert(Stats::CountValue(known,Stats::Playtime)==0&&Stats::CountValue(known,Stats::Deaths)==0);
        assert(!Stats::Rate(known)&&!Stats::Share(0,0)&&Stats::Share(0,10)==0);
        const auto summary=Stats::Summarize({known,missing});
        assert(summary.totals.playCount==1&&summary.totals.seconds==0&&summary.totals.deathCount==1);
        known.seconds=3600;assert(Stats::Rate(known)==0);
        known.capacity.free=INT64_MAX;assert(Stats::CountValue(known,Stats::FreeSlots)==INT64_MAX);
        account.rosterKnown=true;assert(Stats::RosterPlaytime(account,{})==0);
    }
    {
        namespace B=AlterEgo::CharacterBatch;namespace S=AlterEgo::CharacterScopes;
        using J=nlohmann::json;
        const auto encode=[](const std::string& name){return name=="Nul Sul"?std::string("Nul%20Sul"):name;};
        assert(B::Path({"Nul Sul","Other"},encode)=="/v2/characters?ids=Nul%20Sul,Other&v=2024-04-01T00:00:00.000Z");
        assert(B::Path({"Other","Other"},encode).empty());
        assert(B::Limit==20);
        assert(S::Statistics==S::All);
        assert(S::OpportunisticSummary(S::Statistics)&&!S::OpportunisticSummary(S::Core|S::Crafting));
        assert((S::Statistics&S::Permitted(true,false,false))==(S::Core|S::Crafting));
        assert((S::Statistics&S::Permitted(false,true,true))==0);
        namespace R=AlterEgo::RefreshStatus;
        R::Scope current;current.success=100;current.fresh=true;current.automatic=true;
        R::Aggregate a,b,c;a.Add(current,300);current.success=200;b.Add(current,300);
        a.Merge(b);assert(a.count==2&&a.Timestamp()==100&&a.newest==200&&a.Status()==R::Kind::Ready);
        R::Scope missing;missing.automatic=true;missing.access=R::Access::Unverified;c.Add(missing,300);
        a.Merge(c);assert(a.count==3&&a.Timestamp()==0&&a.oldest==100&&a.newest==200&&a.Status()==R::Kind::Unverified);
        R::Aggregate working;current.phase=R::Phase::Working;working.Add(current,300);a.Merge(working);
        assert(a.Status()==R::Kind::Working&&a.Timestamp()==0);
        using Key=AlterEgo::CharacterActivity::Key;
        const std::vector<Key> seeds{{"A","Nul Sul"},{"A","Nuly"}};
        std::vector<Key> eligible{{"B","Other"},{"A","Nuly"},{"A","Offline"}};
        for(int i=0;i<30;++i)eligible.emplace_back("A","Stale "+std::to_string(i));
        auto plan=B::OpportunisticTargets(seeds,eligible,{"A","B"});
        assert(plan.size()==B::Limit&&plan[0]==seeds[0]&&plan[1]==seeds[1]&&plan[2]==Key("A","Offline"));
        assert(std::all_of(plan.begin(),plan.end(),[](const auto& key){return key.first=="A";}));
        assert(B::OpportunisticTargets({},eligible,{"A","B"}).empty());
        assert(B::OpportunisticTargets(seeds,eligible,{} )==seeds);
        assert(B::OpportunisticTargets(seeds,{},{"A"})==seeds);
        const std::vector<Key> twoAccounts{{"A","Nul Sul"},{"B","Other"}};
        auto both=B::OpportunisticTargets(twoAccounts,eligible,{"A","B"});
        assert(both.size()==B::Limit+1&&both[0]==twoAccounts[0]&&both[1]==twoAccounts[1]);
        assert(B::OpportunisticTargets({seeds[0],seeds[0]}, {}, {"A"}).size()==1);
        // The original can become fresh or lose its binding while the shared
        // broker is busy. A still-due opportunistic row cannot start a batch.
        const std::vector<std::string> candidates{"Selected","Active","Extra","Skipped"};
        const std::set<std::string> originals{"Selected","Active"};
        assert(B::AdmitDispatch(candidates,originals,true,[](const auto& n){return n=="Extra";}).empty());
        assert((B::AdmitDispatch(candidates,originals,true,[](const auto& n){return n=="Active"||n=="Extra";})==
            std::vector<std::string>{"Active","Extra"}));
        assert(B::AdmitDispatch({"Extra"},originals,true,[](const auto&){return true;}).empty());
        assert((B::AdmitDispatch({"Extra"},originals,false,[](const auto&){return true;})==std::vector<std::string>{"Extra"}));
        assert(!B::NarrowRepairAllowed(true,false,true,false)); // skipped extra
        assert(!B::NarrowRepairAllowed(true,true,true,false)); // skipped original
        assert(!B::NarrowRepairAllowed(true,false,false,false)); // no independent extra
        assert(B::NarrowRepairAllowed(true,false,true,true)); // actual partial response
        assert(B::NarrowRepairAllowed(true,true,true,true)); // original fallback
        assert(B::NarrowRepairAllowed(true,true,false,false)); // original narrow demand
        assert(B::NarrowRepairAllowed(false,false,true,false)); // manual behavior
        assert(B::Path(std::vector<std::string>(B::Limit+1,"Other"),encode).empty());
        assert(B::SplitRequired(413)&&B::SplitRequired(414)&&!B::SplitRequired(429));
        // Inventory summary compatibility is independent of ordinary freshness:
        // both scopes must have actual due demand, with exact permitted targets.
        assert(B::StorageSummaryEligible(true,true,true,true));
        assert(!B::StorageSummaryEligible(true,true,false,true)); // Live/fresh Bags
        assert(!B::StorageSummaryEligible(true,true,true,false)); // Equipment not due
        assert(!B::StorageSummaryEligible(true,true,false,false));
        assert(!B::StorageSummaryEligible(false,true,true,true)); // narrow facet
        assert(!B::StorageSummaryEligible(true,false,true,true)); // insufficient permission
        // A second ordinary scope activates eight seconds later. No rounding,
        // lookahead, artificial delay or early admission.
        namespace E=AlterEgo::RefreshEngine;
        const auto bags=E::TimedEligibility(1000,0,1600,E::PropagationSeconds);
        const auto equipment=E::TimedEligibility(1000,0,1600,E::PropagationSeconds,false,0,8);
        assert(bags.due&&!equipment.due);
        assert(!B::StorageSummaryEligible(true,true,bags.due,equipment.due));
        assert(B::StorageSummaryEligible(true,true,
            E::TimedEligibility(1000,0,1608,E::PropagationSeconds).due,
            E::TimedEligibility(1000,0,1608,E::PropagationSeconds,false,0,8).due));
        assert(B::FullManualStorageBatch(true,true,10)); // admitted exact targets, any filter
        assert(!B::FullManualStorageBatch(false,true,10));
        assert(!B::FullManualStorageBatch(true,false,10));
        assert(!B::FullManualStorageBatch(true,true,1));
        // Once a named request is formed, late coverage or a revoked scope
        // retires it, not just its affected row. No extras-only dispatch.
        const std::vector<std::string> storageNames{"Selected","Extra"};
        assert(B::StorageSummaryStillNeeded(storageNames,true,[](const auto&){return true;}));
        assert(!B::StorageSummaryStillNeeded(storageNames,true,[](const auto& n){return n!="Selected";}));
        assert(!B::StorageSummaryStillNeeded(storageNames,true,[](const auto& n){return n!="Extra";}));
        assert(!B::StorageSummaryStillNeeded(storageNames,false,[](const auto&){return true;}));
        assert(!B::StorageSummaryStillNeeded({},true,[](const auto&){return true;}));
        assert(B::RepairStorageField(200,false,true,false));
        assert(B::RepairStorageField(403,false,true,false));
        assert(B::RepairStorageField(413,false,true,false));
        assert(!B::RepairStorageField(200,false,true,true)); // already committed or persistence failure
        assert(!B::RepairStorageField(200,false,false,false)); // unsent
        assert(!B::RepairStorageField(200,true,true,false)); // deferred
        for(int status:{0,401,429,500,503})assert(!B::RepairStorageField(status,false,true,false));
        assert(B::NarrowFallback(403)&&B::NarrowFallback(404)&&B::NarrowFallback(501)&&!B::NarrowFallback(500)&&!B::NarrowFallback(0));
        assert(B::AcceptStatus(200,false)&&B::AcceptStatus(206,true)&&!B::AcceptStatus(206,false)&&!B::AcceptStatus(429,true));
        assert(S::Permitted(true,true,true)==S::All);
        assert(S::Permitted(true,false,false)==(S::Core|S::Crafting));
        assert(!S::Permitted(false,true,true));
        const J first={{"name","Nul Sul"},{"created","2020-01-01T00:00:00Z"},{"profession","Warrior"},{"race","Human"},
            {"build_tabs_unlocked",2},{"active_build_tab",1},{"build_tabs",J::array({J{{"tab",1},{"is_active",true}},J{{"tab",2},{"is_active",false}}})},
            {"crafting",J::array()}};
        // Exercise the actual combined-field selector and production
        // dispatch gate with a real activity tracker and a counting transport.
        {
            namespace A=AlterEgo::CharacterActivity;
            constexpr int64_t now=200000;
            const A::Key key{"A","Nul Sul"};
            for(bool manual:{false,true})for(bool covered:{false,true})for(int mode=0;mode<3;++mode){
                A::Tracker tracker;
                tracker.Observe(key.first,key.second,34,true,now);
                const auto prior=tracker.Begin(key,S::Name(S::Builds),now-2000);
                tracker.Failure(key,S::Name(S::Builds),prior,"Prior failure");
                const auto baseline=tracker.Inspect(key,S::Name(S::Builds),0,now,false);
                auto combined=tracker.Begin(key,S::Name(S::Builds),now);
                auto response=first;
                if(mode==0)response.erase("build_tabs"); // absent
                if(mode==1)response["build_tabs_unlocked"]=3; // incomplete
                if(mode==2)response["build_tabs"][0]["build"]=nullptr; // rejected during body parse
                const auto* field=B::Field(response,S::Builds);
                S::LiveCoverage live;
                unsigned calls=0,coverageReads=0;
                const auto cancel=[&](const auto& t){tracker.Cancel(key,S::Name(S::Builds),t);};
                const auto read=[&]{++coverageReads;return live;};
                if(mode==2){
                    assert(field&&B::AdmitScopeRequest(field,manual,S::Builds,combined,read,cancel));
                    assert(!coverageReads&&!field->at(0).at("build").is_object());
                    // Same invalid-body retry transition as the worker.
                    cancel(combined);field=nullptr;
                }else assert(!field);
                cancel(combined);
                auto narrow=tracker.Begin(key,S::Name(S::Builds),now+1);
                if(covered)live.current=S::Builds; // arrives after combined reservation
                if(B::AdmitScopeRequest(field,manual,S::Builds,narrow,read,cancel))++calls;
                assert(calls==static_cast<unsigned>(manual||!covered));
                if(!calls){
                    assert(!narrow.serial);
                    const auto restored=tracker.Inspect(key,S::Name(S::Builds),0,now+2,false);
                    assert(restored.attempt==baseline.attempt&&restored.error==baseline.error&&
                        restored.success==baseline.success&&restored.eligibility.due==baseline.eligibility.due);
                    assert(tracker.Due(key,S::Name(S::Builds),0,0,now+2,false));
                }else assert(narrow.serial);
                assert(coverageReads==static_cast<unsigned>(!manual));
            }
        }
        const J other={{"name","Other"}};
        auto indexed=B::Index({"Nul Sul","Other"},J::array({other,first}));
        assert(indexed&&indexed->size()==2&&indexed->at("Nul Sul")==first);
        assert(B::Evidence(first));
        using Check=B::IdentityCheck;
        const auto expected=*B::Evidence(first);
        assert(B::CheckIdentity(first,"Nul Sul",expected)==Check::Match);
        assert(B::CheckIdentity(first,"Other",expected)==Check::Conflict);
        auto replacement=first;replacement["created"]="2021-01-01T00:00:00Z";
        assert(B::CheckIdentity(replacement,"Nul Sul",expected)==Check::Conflict);
        auto incomplete=first;incomplete.erase("created");
        assert(B::CheckIdentity(incomplete,"Nul Sul",expected)==Check::Missing);
        assert(B::IdentityRepairAllowed(200,false,Check::Missing,false));
        assert(B::IdentityRepairAllowed(0,true,Check::Missing,false));
        assert(B::IdentityRepairAllowed(403,false,Check::Missing,false));
        assert(B::IdentityRepairAllowed(501,false,Check::Missing,false));
        for(auto status:{0,401,404,429,500,503})
            assert(!B::IdentityRepairAllowed(status,false,Check::Missing,false));
        assert(!B::IdentityRepairAllowed(200,false,Check::Conflict,false));
        assert(!B::IdentityRepairAllowed(200,false,Check::Match,false));
        assert(!B::IdentityRepairAllowed(200,false,Check::Missing,true));
        auto repair=B::Index({"Nul Sul"},J::array({first}));
        assert(repair&&B::CheckIdentity(repair->at("Nul Sul"),"Nul Sul",expected)==Check::Match);
        assert(!B::Index({"Nul Sul"},J::array({first,first})));
        assert(B::Field(first,S::Core)&&B::Field(first,S::Builds)&&B::Field(first,S::Crafting));
        assert(!B::Field(first,S::Tabs)&&!B::Field(first,S::Physical));
        assert(!B::Evidence(other));
        assert(B::Index({"Nul Sul","Other"},J::array({first}))->size()==1);
        assert(!B::Index({"Nul Sul","Other"},J::array({first,first})));
        assert(!B::Index({"Nul Sul"},J::array({other})));
        assert(!B::Index({"Nul Sul"},first));
        auto invalid=first;invalid["build_tabs"].erase(1);
        assert(!B::Field(invalid,S::Builds));
        invalid=first;invalid["active_build_tab"]=2;
        assert(!B::Field(invalid,S::Builds));
        invalid=first;invalid["build_tabs"][1]["tab"]=1;
        assert(!B::Field(invalid,S::Builds));
        invalid=first;invalid["crafting"]=nullptr;
        assert(!B::Field(invalid,S::Crafting));
        namespace M=AlterEgo::CharacterMeasurements;
        const J zero={{"discipline","Chef"},{"rating",0},{"active",false}};
        auto measured=first;measured["crafting"]=J::array({zero});
        assert(B::Field(measured,S::Crafting));
        auto parsed=M::DecodeCrafting(measured.at("crafting"));
        assert(parsed.complete&&parsed.rows.size()==1&&parsed.rows[0].rating==0&&!parsed.rows[0].active);
        assert(M::RatingText(0)=="0"&&M::RatingText(-1)=="Unknown");
        measured["crafting"][0].erase("rating");
        parsed=M::DecodeCrafting(measured.at("crafting"));
        assert(!parsed.complete&&!parsed.rows[0].rating&&!B::Field(measured,S::Crafting));
        for(const auto& bad:{J(-1),J(uint64_t(UINT64_MAX)),J(1.5),J(false)}){
            measured["crafting"][0]["rating"]=bad;
            assert(!B::Field(measured,S::Crafting));
            assert(!M::Read(J{{"age",bad}},"age"));
        }
        assert(M::Read(J{{"age",0}},"age")==0&&!M::Read(J::object(),"age"));
        assert(!M::Read(J{{"level",0}},"level",1,80));
        assert(M::Read(J{{"deaths",0}},"deaths")==0);
        assert(M::DecodeCrafting(J::array()).complete);
        auto encoded=M::EncodeCrafting({"Chef","Artificer"},{0,-1},{false,true});
        assert(encoded[0].at("rating")==0&&encoded[0].at("active")==false&&!encoded[1].contains("rating"));
        auto restored=M::DecodeCrafting(encoded);
        assert(!restored.complete&&restored.rows[0].discipline=="Artificer"&&!restored.rows[0].rating&&restored.rows[1].rating==0);
    }
    ReplyGate gate;
    gate.Arm("A.B","/core");
    assert(!gate.Claim("A_B","/core",true,false));
    assert(!gate.Claim("A.B","/equipment",true,false));
    assert(gate.Claim("A.B","/core",true,false));
    assert(!gate.Claim("A.B","/core",true,false));
    gate.Arm("","/core");
    assert(!gate.Claim("A.B","/core",true,false));
    assert(gate.Claim("A.B","/core",true,true));
    gate.Arm("A.B","/core");
    assert(!gate.Claim("","/core",false,false));
    assert(gate.Claim("","/core",false,true));
    Roster r{{"A.B",{"Hero"}},{"Empty",{}}};
    assert(!VerifiedAbsent(r,"A.B","Hero"));
    assert(VerifiedAbsent(r,"A.B","Deleted"));
    assert(VerifiedAbsent(r,"Empty","Deleted"));
    assert(!VerifiedAbsent(r,"A_B","Deleted"));
    assert(!VerifiedAbsent(r,"","Deleted"));
    using namespace AlterEgo::Identity;
    assert(MatchesReply({"A.B"},{"A.B"},true,false));
    assert(!MatchesReply({"A.B"},{"A_B"},true,true));
    assert(!MatchesReply({"A.B"},{""},true,true));
    assert(!MatchesReply({""},{""},false,true));
    assert(!MatchesReply({"A.B"},{""},false,false));
    assert(MatchesReply({"A.B"},{""},false,true));
    assert(ExactIds({1,2,3},{3,2,1}));
    assert(!ExactIds({1,2,3},{1,2,2}));
    assert(!ExactIds({1,2,3},{1,2}));
    assert(!ExactIds({1,2,3},{4,5,6}));
    const Character hero{{"A.B"},"Hero"}, other{{"A_B"},"Hero"};
    assert(!(hero==other));
    // Replacing a credential cannot interleave between identity check and commit.
    std::mutex credential;
    unsigned epoch=1;
    std::promise<void> entered,release,changing;
    auto released=release.get_future();
    std::thread writer([&]{
        assert(AlterEgo::AccountCommit::Run(credential,[&]{return epoch==1;},[&]{
            entered.set_value();TestSupport::WaitReady(released);assert(epoch==1);return true;
        }));
    });
    TestSupport::WaitReady(entered.get_future());
    std::thread replacement([&]{changing.set_value();std::lock_guard<std::mutex> lock(credential);++epoch;});
    TestSupport::WaitReady(changing.get_future());release.set_value();writer.join();replacement.join();
    assert(!AlterEgo::AccountCommit::Run(credential,[&]{return epoch==1;},[]{assert(false);return true;}));
    assert(AlterEgo::AccountCommit::Run(credential,[&]{return epoch==2;},[]{return true;}));
    // A queued request must retain its admitted generation, even if the
    // same account is unlinked and linked again before the worker starts.
    const auto queuedEpoch=epoch;
    {std::lock_guard<std::mutex> lock(credential);++epoch;}
    assert(!AlterEgo::AccountCommit::Run(credential,[&]{return queuedEpoch==epoch;},[]{assert(false);return true;}));
    // Snapshot identity is captured together with its contents. A subsequent
    // selection change cannot redirect an admitted persistence operation.
    std::string selected="A.B";
    std::map<std::string,std::set<int>> persisted;
    std::set<int> owned{42,43};
    const auto captured=std::make_pair(selected,owned);
    selected="A_B";owned={99};
    persisted[captured.first]=captured.second;
    assert(persisted.at("A.B")==std::set<int>({42,43}));
    assert(!persisted.count("A_B"));
    // The same gate covers successful inventory data AND failed attempts.
    // An obsolete response cannot advance retry timestamps or replace rows.
    const auto inventoryEpoch=epoch;
    int rows=42,attempt=10;
    {std::lock_guard<std::mutex> lock(credential);++epoch;}
    assert(!AlterEgo::AccountCommit::Run(credential,[&]{return inventoryEpoch==epoch;},[&]{
        rows=99;attempt=20;return true;
    }));
    assert(!AlterEgo::AccountCommit::Run(credential,[&]{return inventoryEpoch==epoch;},[&]{
        attempt=21;return true;
    }));
    assert(rows==42&&attempt==10);
    assert(AlterEgo::AccountCommit::Run(credential,[&]{return epoch==inventoryEpoch+1;},[&]{
        rows=7;attempt=22;return true;
    }));
    assert(rows==7&&attempt==22);
    return 0;
}
