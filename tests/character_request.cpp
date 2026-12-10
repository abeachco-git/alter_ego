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
#include "../src/StatisticsCore.h"
#include "../src/RefreshStatusCore.h"
#include "../src/GameMemoryCore.h"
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
        assert(B::NarrowFallback(403)&&B::NarrowFallback(404)&&B::NarrowFallback(501)&&!B::NarrowFallback(500)&&!B::NarrowFallback(0));
        assert(B::AcceptStatus(200,false)&&B::AcceptStatus(206,true)&&!B::AcceptStatus(206,false)&&!B::AcceptStatus(429,true));
        assert(S::Permitted(true,true,true)==S::All);
        assert(S::Permitted(true,false,false)==(S::Core|S::Crafting));
        assert(!S::Permitted(false,true,true));
        const J first={{"name","Nul Sul"},{"created","2020-01-01T00:00:00Z"},{"profession","Warrior"},{"race","Human"},
            {"build_tabs_unlocked",2},{"active_build_tab",1},{"build_tabs",J::array({J{{"tab",1},{"is_active",true}},J{{"tab",2},{"is_active",false}}})},
            {"crafting",J::array()}};
        const J other={{"name","Other"}};
        auto indexed=B::Index({"Nul Sul","Other"},J::array({other,first}));
        assert(indexed&&indexed->size()==2&&indexed->at("Nul Sul")==first);
        assert(B::Evidence(first));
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
    using namespace AlterEgo::GameMemory;
    const unsigned char code[]={0x68,0x65,0x6c,0x6c,0x6f};
    const unsigned char changed[]={0x68,0x65,0x6c,0x6c,0x6e};
    assert(CodeFingerprint(code,sizeof(code))==0xa430d84680aabd0bull);
    assert(CodeFingerprint(code,sizeof(code))!=CodeFingerprint(changed,sizeof(changed)));
    assert(CodeFingerprint(code,sizeof(code))!=CodeFingerprint(code,sizeof(code)-1));
    constexpr auto all=[](const SwitchLayout&){return true;};
    static_assert(SelectSwitchLayout(0x2c52000u,all)->entryFingerprint == 0xfb40a39a2ae09c8aull);
    // Same image extent is ambiguous without independent code evidence.
    static_assert(SelectSwitchLayout(0x2c69000u,all) == nullptr);
    static_assert(SelectSwitchLayout(0x2c69001u,all) == nullptr);
    static_assert(SelectSwitchLayout(0u,all) == nullptr);
    const auto* november=SelectSwitchLayout(0x2c52000u,all);
    const auto* december=SelectSwitchLayout(0x2c69000u,[](const SwitchLayout& l){
        return l.entryFingerprint==0x27a3fbbbdcf009baull;
    });
    const auto* patch=SelectSwitchLayout(0x2c69000u,[](const SwitchLayout& l){
        return l.entryFingerprint==0xa3b00fda801b4f6full;
    });
    assert(november && december && patch);
    assert(december!=patch && december->imageSize==patch->imageSize);
    assert(patch->requestAFingerprint==0x68dd51530e5246f9ull);
    assert(patch->requestBFingerprint==0x95116e2d34c2aca0ull);
    assert(SelectSwitchLayout(0x2c69000u,[](const SwitchLayout&){return false;})==nullptr);
    assert(SnapshotFingerprint(code,sizeof(code),100,100,sizeof(code),CodeFingerprint(code,sizeof(code))));
    assert(!SnapshotFingerprint(code,sizeof(code),100,99,1,CodeFingerprint(code,1)));
    assert(!SnapshotFingerprint(code,sizeof(code),100,104,2,CodeFingerprint(code,2)));
    assert(!SnapshotFingerprint(code,sizeof(code),100,105,1,CodeFingerprint(code,1)));
    assert(!SnapshotFingerprint(changed,sizeof(changed),100,100,sizeof(code),CodeFingerprint(code,sizeof(code))));
    // Synthetic full-function evidence: every complete body is required.
    std::vector<unsigned char> sample(575,0x90);
    SwitchLayout fixture{};
    fixture.entry=100;fixture.requestA=183;fixture.requestB=445;
    fixture.entryFingerprint=CodeFingerprint(sample.data(),83);
    fixture.requestAFingerprint=CodeFingerprint(sample.data()+83,262);
    fixture.requestBFingerprint=CodeFingerprint(sample.data()+345,230);
    assert(MatchSwitchCode(fixture,sample.data(),sample.size(),100));
    for(auto offset:{0u,83u,345u}){
        sample[offset]^=1;
        assert(!MatchSwitchCode(fixture,sample.data(),sample.size(),100));
        sample[offset]^=1;
    }
    assert(!MatchSwitchCode(fixture,sample.data(),sample.size()-1,100));
    assert(november->entryFingerprint==0xfb40a39a2ae09c8aull);
    assert(december->entryFingerprint==0x27a3fbbbdcf009baull);
    assert(november->contextSlot!=december->contextSlot);
    assert(november->vtable!=december->vtable);
    assert(december->requestAFingerprint==0x9b47535c885ddce4ull);
    assert(december->requestBFingerprint==0x81c4b016a2815400ull);
    assert(PlausibleCharacter(1,1,0,0));
    assert(PlausibleCharacter(80,9,4,1));
    assert(!PlausibleCharacter(0,1,0,0));
    assert(!PlausibleCharacter(81,1,0,0));
    assert(!PlausibleCharacter(80,0,0,0));
    assert(!PlausibleCharacter(80,10,0,0));
    assert(!PlausibleCharacter(80,1,5,0));
    assert(!PlausibleCharacter(80,1,0,2));
    assert(EligibleTarget(true,false,true,true,"Hero","Other","A.B","A.B"));
    assert(EligibleTarget(true,false,true,true,"Hero","Other","",""));
    assert(!EligibleTarget(true,false,true,true,"Hero","Other","A.B","A_B"));
    assert(!EligibleTarget(false,false,true,true,"Hero","Other","A.B","A.B"));
    assert(!EligibleTarget(true,true,true,true,"Hero","Other","A.B","A.B"));
    assert(!EligibleTarget(true,false,false,true,"Hero","Other","A.B","A.B"));
    assert(!EligibleTarget(true,false,true,false,"Hero","Other","A.B","A.B"));
    assert(!EligibleTarget(true,false,true,true,"Hero","Hero","A.B","A.B"));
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
