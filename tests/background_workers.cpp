#include "BoundedWait.h"
#include "../src/BackgroundWorkers.h"
#include "../src/StartupCoordinator.h"
#include "../src/AccountScopeCore.h"
#include "../src/RevisionSnapshot.h"
#include <unordered_map>
#include <vector>
#include <future>
#include <cassert>
#include <condition_variable>
#include <mutex>
#include <stdexcept>

namespace {
struct LifetimeProbe {
    inline static std::atomic<int> live{0};
    LifetimeProbe(){++live;}
    ~LifetimeProbe(){--live;}
};
LifetimeProbe& ProbeOwner(){return AlterEgo::Runtime::Get<&ProbeOwner>();}
}
int case_background_workers(int, char**) {
    // Actual production slot: one owner, concurrent cold access, explicit
    // destruction after borrowers have quiesced, and clean reload.
    for(int cycle=0;cycle<32;++cycle){
        std::vector<std::thread> borrowers;
        for(int i=0;i<8;++i)borrowers.emplace_back([]{(void)ProbeOwner();});
        for(auto& borrower:borrowers)borrower.join();
        assert(LifetimeProbe::live==1);
        AlterEgo::Runtime::Release<&ProbeOwner>();
        assert(LifetimeProbe::live==0);
    }
    for(int cycle=0;cycle<16;++cycle){
        auto& workers=AlterEgo::Background::Workers();
        assert(workers.Open());assert(workers.Launch([]{}));workers.JoinAll();
        assert(workers.RetainedCount()==0&&workers.ActiveCount()==0);
        AlterEgo::Runtime::Release<&AlterEgo::Background::Workers>();
    }
    // Exactly one check per cadence even after a long render gap; independent
    // owners may recover, and disabling consent revokes unissued checks.
    {
        using Batch=AlterEgo::Startup::PublicBatch;
        using T=Batch::Task;
        Batch batch;auto now=Batch::Clock::time_point{}+std::chrono::seconds(10);
        Batch::Eligibility all{true,true,true,true,true,true},none{};
        assert(batch.Take(all,now,false)==T::VaultMetadata);
        for(int i=0;i<1000;++i)assert(!batch.Take(all,now,false));
        now+=std::chrono::seconds(30);
        assert(batch.Take(all,now,false)==T::ItemStats);
        assert(!batch.Take(all,now,false));
        now+=Batch::Spacing;
        assert(batch.Take({false,false,false,false,true,true},now,false)==T::Skins);
        now+=Batch::Spacing;
        assert(batch.Take({false,false,false,false,true,true},now,false)==T::WikiTimers);
        now+=Batch::Spacing;
        assert(!batch.Take({false,false,false,false,true,true},now,false));
        assert(batch.Take(all,now,false)==T::VaultMetadata);
        assert(!batch.Take(none,now,false));
        assert(batch.Take(all,now,false)==T::VaultMetadata);
        assert(!batch.Take(all,now,true));
        assert(batch.Take(all,now,false)==T::VaultMetadata);
        batch.Reset();
        unsigned checked=0;
        for(unsigned i=0;i<6;++i){
            auto task=batch.Take(all,now+Batch::Spacing*i,false);assert(task);
            ++checked;
        }
        assert(checked==6&&!batch.Take(all,now+std::chrono::seconds(10),false));
    }
    AlterEgo::Background::WorkerGroup group;
    std::atomic<int> failures{0}, completed{0};
    assert(!group.Launch([] { assert(false); }, [&] { ++failures; }));
    assert(group.Open());
    assert(!group.Open()); // already open, cannot start a replacement session
    assert(group.Launch([&] { ++completed; }));
    assert(group.Launch([] { throw std::runtime_error("test"); }, [&] { ++failures; }));
    std::mutex mutex;
    std::condition_variable cv;
    bool entered = false, release = false;
    assert(group.Launch([&] {
        {
            std::unique_lock<std::mutex> lock(mutex);
            entered = true; cv.notify_one();
            assert(cv.wait_for(lock, std::chrono::seconds(5), [&] { return release; }));
        }
        assert(!group.Launch([] { assert(false); }, [&] { ++failures; }));
        group.Checkpoint();
    }, [&] { ++failures; }));
    {
        std::unique_lock<std::mutex> lock(mutex);
        assert(cv.wait_for(lock, std::chrono::seconds(5), [&] { return entered; }));
    }
    assert(group.ActiveCount() >= 1);
    group.RequestStop();
    {
        std::lock_guard<std::mutex> lock(mutex);
        release = true;
    }
    cv.notify_one();
    group.JoinAll();
    assert(group.ActiveCount() == 0);
    assert(completed == 1 && failures == 4 && group.FailureCount() == 1);
    assert(group.Open());
    assert(group.Launch([&] { ++completed; }));
    group.JoinAll();
    assert(completed == 2);
    // A throwing cleanup is contained and counted; the next launch still works.
    assert(group.Open());
    assert(group.Launch([] { throw std::runtime_error("job"); },
                        [] { throw std::runtime_error("cleanup"); }));
    group.JoinAll();
    assert(group.ActiveCount()==0 && group.FailureCount()==3);
    assert(group.Open());
    for(int i=0;i<32;++i)assert(group.Launch([&] { ++completed; }));
    group.JoinAll();
    assert(group.ActiveCount()==0 && completed==34);
    // A long local delay must wake promptly on shutdown, including JoinAll.
    assert(group.Open());
    std::promise<void> waiting,interrupted;
    auto wake=interrupted.get_future();
    assert(group.Launch([&]{
        waiting.set_value();
        assert(!group.WaitFor(std::chrono::seconds(30)));
        interrupted.set_value();
    }));
    TestSupport::WaitReady(waiting.get_future());
    auto joining=std::async(std::launch::async,[&]{group.JoinAll();});
    assert(wake.wait_for(std::chrono::seconds(2))==std::future_status::ready);
    joining.get();
    assert(group.Open());
    assert(group.WaitFor(std::chrono::milliseconds(1)));
    group.RequestStop();
    assert(!group.WaitFor(std::chrono::seconds(30)));
    group.JoinAll();
    // Retained handles are reclaimed without another launch, including while
    // another worker is demonstrably running. Thread-exit readiness is required.
    assert(group.Open());
    std::promise<void> running,finishRunning,finishedJob;
    auto finish=finishRunning.get_future();
    assert(group.Launch([&]{running.set_value();TestSupport::WaitReady(finish);}));
    TestSupport::WaitReady(running.get_future());
    assert(group.Launch([&]{finishedJob.set_value();}));
    TestSupport::WaitReady(finishedJob.get_future());
    assert(group.RetainedCount()==2); // old idle retention: two handles
    TestSupport::WaitUntil([&]{group.ReapCompleted();return group.RetainedCount()==1;});
    assert(group.ActiveCount()==1); // running handle must not be joined
    finishRunning.set_value();
    TestSupport::WaitUntil([&]{group.ReapCompleted();return group.RetainedCount()==0;});
    group.JoinAll();
    // Concurrent admission and maintenance use the same registry.
    assert(group.Open());
    std::atomic<bool> admitted{false};
    std::thread reaper([&]{while(!admitted.load()){group.ReapCompleted();std::this_thread::yield();}});
    for(int i=0;i<32;++i)assert(group.Launch([]{}));
    admitted=true;reaper.join();
    TestSupport::WaitUntil([&]{group.ReapCompleted();return group.RetainedCount()==0;});
    group.JoinAll();

    // The production startup coordinator must never wait for blocked seed
    // preparation from a host callback or publish partially restored data.
    namespace Startup=AlterEgo::Startup;
    Startup::Coordinator startup;
    assert(group.Open());
    std::promise<void> arenaEntered,arenaRelease,startupEntered,startupRelease;
    auto releaseArena=arenaRelease.get_future();
    auto releaseStartup=startupRelease.get_future();
    int restored=0,activated=0,shortcutActivations=0,coreActivations=0,coreData=0;
    assert(startup.State(Startup::Domain::Core)==Startup::Readiness::NotStarted);
    assert(!startup.ActivateCore(group,[&]{++coreActivations;}));
    assert(!startup.ActivateShortcuts(group,[&](auto){++shortcutActivations;}));
    assert(startup.Start(group,[&]{
        assert(startup.PublishShortcuts({false,true}));
        assert(!startup.PublishShortcuts({true,false}));
        assert(startup.Begin(Startup::Domain::Core));
        assert(startup.Begin(Startup::Domain::Achievements));
        assert(startup.Begin(Startup::Domain::Skinventory));
        assert(startup.Begin(Startup::Domain::Wiki));
        assert(startup.Begin(Startup::Domain::Shell));
        assert(startup.Begin(Startup::Domain::Library));
        assert(startup.Begin(Startup::Domain::Personal));
        assert(startup.Publish(Startup::Domain::Personal,Startup::Readiness::Partial));
        assert(startup.Publish(Startup::Domain::Shell,Startup::Readiness::Ready));
        assert(startup.Publish(Startup::Domain::Library,Startup::Readiness::Ready));
        assert(startup.NextOptional()==Startup::Domain::Achievements);
        startup.Enter(Startup::Step::ArenaNet);
        arenaEntered.set_value();
        TestSupport::WaitReady(releaseArena);
        group.Checkpoint();
        coreData=17;
        assert(startup.Publish(Startup::Domain::Core,Startup::Readiness::Partial));
        assert(!startup.Publish(Startup::Domain::Core,Startup::Readiness::Ready));
        // A Skinventory request must choose its Wiki prerequisite first.
        assert(startup.NextOptional()==Startup::Domain::Wiki);
        startup.Enter(Startup::Step::Wiki);
        startupEntered.set_value();
        TestSupport::WaitReady(releaseStartup);
        group.Checkpoint();
        restored=42;
        assert(startup.Publish(Startup::Domain::Wiki,Startup::Readiness::Partial));
        // The latest visible request changed during the blocked Wiki work.
        assert(startup.NextOptional()==Startup::Domain::Achievements);
        assert(startup.Publish(Startup::Domain::Achievements,Startup::Readiness::Partial));
        startup.RequestOptional(Startup::Domain::Skinventory);
        assert(startup.NextOptional()==Startup::Domain::Skinventory);
        assert(startup.Publish(Startup::Domain::Skinventory,Startup::Readiness::Ready));
        assert(startup.NextOptional()==Startup::Domain::Count);
    }));
    TestSupport::WaitReady(arenaEntered.get_future());
    assert(startup.CurrentStep()==Startup::Step::ArenaNet&&!startup.Ready());
    assert(!startup.Available(Startup::Domain::Core));
    assert(startup.Available(Startup::Domain::Shell)&&startup.Available(Startup::Domain::Library));
    assert(startup.State(Startup::Domain::Personal)==Startup::Readiness::Partial);
    assert(startup.Shortcuts()==Startup::ShortcutPhase::Prepared);
    assert(startup.ActivateShortcuts(group,[&](auto prefs){assert(!prefs.main&&prefs.inventory);++shortcutActivations;}));
    assert(startup.Shortcuts()==Startup::ShortcutPhase::Active&&!startup.Ready());
    assert(!startup.AdmitHost(group,[&]{++coreActivations;},[&]{++activated;},[]{assert(false);}));
    assert(!startup.CoreActive());
    startup.RequestOptional(Startup::Domain::Skinventory);
    arenaRelease.set_value();
    TestSupport::WaitReady(startupEntered.get_future());
    assert(startup.CurrentStep()==Startup::Step::Wiki&&!startup.Ready());
    assert(Startup::Pending(startup.State(Startup::Domain::Wiki))&&!startup.Available(Startup::Domain::Wiki));
    assert(startup.Available(Startup::Domain::Core)&&!startup.Available(Startup::Domain::Achievements)&&!startup.Available(Startup::Domain::Skinventory));
    assert(startup.ActivateCore(group,[&]{assert(coreData==17);++coreActivations;}));
    for(int i=0;i<1000;++i){
        assert(!startup.ActivateShortcuts(group,[&](auto){++shortcutActivations;}));
        assert(!startup.ActivateCore(group,[&]{++coreActivations;}));
        assert(!startup.Activate(group,[&]{++activated;}));
    }
    assert(shortcutActivations==1);
    assert(!activated);
    startup.RequestOptional(Startup::Domain::Achievements);
    startupRelease.set_value();
    TestSupport::WaitUntil([&]{return startup.Current()==Startup::Phase::Prepared;});
    assert(!startup.Ready());
    assert(startup.Activate(group,[&]{assert(restored==42);++activated;}));
    assert(startup.Ready()&&activated==1&&coreActivations==1);
    assert(startup.Available(Startup::Domain::Core)&&startup.Available(Startup::Domain::Skinventory));
    assert(startup.State(Startup::Domain::Achievements)==Startup::Readiness::Partial);
    assert(startup.Available(Startup::Domain::Wiki));
    assert(!startup.Activate(group,[&]{++activated;}));
    group.JoinAll();startup.Reset();
    assert(startup.Shortcuts()==Startup::ShortcutPhase::Pending);

    // Cancellation before data publication prevents host activation and
    // does not require a running render callback to finish worker shutdown.
    assert(group.Open());
    std::promise<void> startupWaiting;
    assert(startup.Start(group,[&]{
        assert(startup.PublishShortcuts({true,false}));
        assert(startup.Begin(Startup::Domain::Core));
        assert(startup.Begin(Startup::Domain::Achievements));
        assert(startup.Begin(Startup::Domain::Wiki));
        assert(startup.Publish(Startup::Domain::Core,Startup::Readiness::Ready));
        startup.Enter(Startup::Step::Wiki);
        startupWaiting.set_value();
        if(!group.WaitFor(std::chrono::seconds(30)))group.Checkpoint();
    }));
    TestSupport::WaitReady(startupWaiting.get_future());
    group.RequestStop();group.JoinAll();
    assert(startup.Current()==Startup::Phase::Cancelled&&!startup.Ready());
    assert(startup.Available(Startup::Domain::Core)&&!startup.CoreActive());
    assert(!startup.AdmitHost(group,[]{assert(false);},[]{assert(false);},[]{assert(false);}));
    assert(startup.State(Startup::Domain::Achievements)==Startup::Readiness::Cancelled);
    assert(startup.State(Startup::Domain::Wiki)==Startup::Readiness::Cancelled);
    assert(!startup.ActivateCore(group,[&]{++coreActivations;}));
    assert(!startup.ActivateShortcuts(group,[&](auto){++shortcutActivations;}));
    assert(!startup.Activate(group,[&]{++activated;}));
    startup.Reset();
    assert(group.Open());
    assert(startup.Start(group,[]{throw std::runtime_error("startup failure");}));
    TestSupport::WaitUntil([&]{return startup.Current()==Startup::Phase::Failed;});
    assert(!startup.Activate(group,[&]{++activated;}));
    assert(!startup.ActivateShortcuts(group,[&](auto){++shortcutActivations;}));
    group.JoinAll();startup.Reset();
    assert(group.Open());
    assert(startup.Start(group,[]{}));
    TestSupport::WaitUntil([&]{return startup.Current()==Startup::Phase::Prepared;});
    group.RequestStop();group.JoinAll();
    assert(!startup.Activate(group,[&]{++activated;})&&!startup.Ready());
    startup.Reset();
    assert(group.Open());
    assert(startup.Start(group,[&]{
        assert(startup.PublishShortcuts({false,false}));
        assert(startup.Begin(Startup::Domain::Core));
        assert(startup.Publish(Startup::Domain::Core,Startup::Readiness::Ready));
    }));
    TestSupport::WaitUntil([&]{return startup.Current()==Startup::Phase::Prepared;});
    assert(startup.ActivateShortcuts(group,[&](auto prefs){
        assert(!prefs.main&&!prefs.inventory);++shortcutActivations;
        assert(!startup.AdmitHost(group,[]{assert(false);},[]{assert(false);},[]{assert(false);}));
        assert(!startup.CoreActive());
    }));
    assert(!startup.Activate(group,[&]{++activated;}));
    int announced=0;
    assert(startup.AdmitHost(group,[]{},[&]{
        ++activated;
        assert(!startup.AdmitHost(group,[]{assert(false);},[]{assert(false);},[]{assert(false);}));
    },[&]{assert(startup.Ready());++announced;}));
    assert(startup.AdmitHost(group,[]{assert(false);},[]{assert(false);},[]{assert(false);}));
    assert(announced==1);
    assert(startup.Ready()&&activated==2&&shortcutActivations==2);
    group.JoinAll();startup.Reset();
    assert(startup.Shortcuts()==Startup::ShortcutPhase::Pending);
    assert(startup.State(Startup::Domain::Core)==Startup::Readiness::NotStarted);
    assert(startup.NextOptional()==Startup::Domain::Count);

    // An unexpected optional failure must not retire an already published core.
    assert(group.Open());
    assert(startup.Start(group,[&]{
        assert(startup.Begin(Startup::Domain::Core));
        assert(startup.Begin(Startup::Domain::Achievements));
        assert(startup.Begin(Startup::Domain::Skinventory));
        assert(startup.Begin(Startup::Domain::ArenaNet));
        assert(startup.Publish(Startup::Domain::ArenaNet,Startup::Readiness::Ready));
        assert(startup.Publish(Startup::Domain::Core,Startup::Readiness::Ready));
        assert(startup.Publish(Startup::Domain::Achievements,Startup::Readiness::Unavailable));
        assert(startup.Publish(Startup::Domain::Skinventory,Startup::Readiness::Ready));
        throw std::runtime_error("optional initialization failed");
    }));
    TestSupport::WaitUntil([&]{return startup.Current()==Startup::Phase::Failed;});
    assert(startup.Available(Startup::Domain::Core)&&startup.Available(Startup::Domain::Skinventory));
    assert(startup.State(Startup::Domain::Achievements)==Startup::Readiness::Unavailable);
    assert(startup.ActivateCore(group,[&]{++coreActivations;}));
    assert(!startup.Activate(group,[&]{++activated;}));
    assert(startup.PublicRefreshAvailable(Startup::Domain::ArenaNet));
    assert(startup.PublicRefreshAvailable(Startup::Domain::Skinventory));
    assert(!startup.PublicRefreshAvailable(Startup::Domain::Wiki));
    group.JoinAll();startup.Reset();

    // Wiki owner failure and ArenaNet owner failure have separate admission.
    assert(group.Open());
    assert(startup.Start(group,[&]{
        for(auto domain:{Startup::Domain::Core,Startup::Domain::ArenaNet,Startup::Domain::Wiki,Startup::Domain::Skinventory})assert(startup.Begin(domain));
        assert(startup.Publish(Startup::Domain::ArenaNet,Startup::Readiness::Unavailable));
        assert(startup.Publish(Startup::Domain::Core,Startup::Readiness::Partial));
        assert(startup.Publish(Startup::Domain::Wiki,Startup::Readiness::Ready));
        assert(startup.Publish(Startup::Domain::Skinventory,Startup::Readiness::Partial));
        throw std::runtime_error("ArenaNet unavailable");
    }));
    TestSupport::WaitUntil([&]{return startup.Current()==Startup::Phase::Failed;});
    assert(!startup.PublicRefreshAvailable(Startup::Domain::Wiki));
    assert(startup.ActivateCore(group,[]{}));
    assert(startup.PublicRefreshAvailable(Startup::Domain::Wiki));
    assert(!startup.PublicRefreshAvailable(Startup::Domain::ArenaNet));
    assert(!startup.PublicRefreshAvailable(Startup::Domain::Skinventory));
    group.JoinAll();startup.Reset();

    // Exercise the actual host admission path, including a preparation
    // publication while core finalization is in progress and reentrant admission.
    for(int scenario=0;scenario<3;++scenario){
        assert(group.Open());
        std::promise<void> published,finish;
        auto release=finish.get_future();
        assert(startup.Start(group,[&]{
            assert(startup.Begin(Startup::Domain::Core));
            assert(startup.Publish(Startup::Domain::Core,Startup::Readiness::Ready));
            published.set_value();TestSupport::WaitReady(release);
        }));
        TestSupport::WaitReady(published.get_future());
        assert(!startup.CoreActive());
        int core=0,global=0,announced=0;
        auto activateGlobal=[&]{++global;};
        auto announce=[&]{++announced;};
        const bool admitted=startup.AdmitHost(group,[&]{
            ++core;
            assert(!startup.AdmitHost(group,[&]{++core;},activateGlobal,announce));
            finish.set_value();
            TestSupport::WaitUntil([&]{return startup.Current()==Startup::Phase::Prepared;});
            assert(!startup.Activate(group,activateGlobal));
            if(scenario==1)throw std::runtime_error("core finalization failure");
            if(scenario==2)group.RequestStop();
        },activateGlobal,announce);
        assert(admitted==(scenario==0));
        assert(startup.CoreActive()==(scenario==0));
        assert(startup.CoreActivation()==(scenario==0?Startup::CorePhase::Active:scenario==1?Startup::CorePhase::Failed:Startup::CorePhase::Cancelled));
        assert(startup.AdmitHost(group,[&]{++core;},activateGlobal,announce)==(scenario==0));
        assert(core==1&&global==(scenario==0?1:0)&&announced==global);
        group.JoinAll();startup.Reset();
    }

    // The same idle wait contract serves IconManager and WikiImage.
    // A real queue notification admits work; shutdown wakes an empty queue.
    for(bool cancel:{false,true}){
        std::mutex queueMutex;std::condition_variable queueSignal;
        bool stop=false,work=false,first=true;
        std::promise<void> waitingForQueue;
        auto queued=std::async(std::launch::async,[&]{
            std::unique_lock<std::mutex> lock(queueMutex);
            return AlterEgo::Background::WaitForQueue(queueSignal,lock,
                [&]{if(first){first=false;waitingForQueue.set_value();}return stop;},
                [&]{return work;});
        });
        TestSupport::WaitReady(waitingForQueue.get_future());
        {
            std::lock_guard<std::mutex> lock(queueMutex);
            assert(queued.wait_for(std::chrono::seconds(0))==std::future_status::timeout);
            stop=cancel;work=!cancel;
        }
        queueSignal.notify_all();
        TestSupport::WaitReady(queued);
        assert(queued.get()==!cancel);
    }

    // Account normalization and lightweight collection construction scale
    // with observed changes, not the number of ordinary render iterations.
    namespace Scope=AlterEgo::AccountScope;
    Scope::Normalizer selection;
    Scope::Revision revision{1,1,1,true};
    Scope::Registry registry{true,{{"a","Legacy A"},{"b","Legacy B"}}};
    unsigned constructions=0,normalizations=0;
    std::string selected="Legacy B",activeAccount="a";
    const auto normalize=[&]{
        if(selection.Update(revision,selected,[&]{++constructions;return registry;},
            [&]{return activeAccount;}))++normalizations;
    };
    normalize();assert(selected=="b");
    for(int i=0;i<1000;++i)normalize();
    assert(constructions==1&&normalizations==1); // previously 1001/1001
    selected.clear();normalize();assert(selected.empty()); // intentional All Accounts
    ++revision.identity;normalize();assert(selected.empty());
    selected="b";normalize();assert(selected=="b");
    registry.available=false;++revision.credentials;normalize();
    assert(selected=="b"); // do not erase saved intent during publication gap
    registry={true,{{"a","Legacy A"}}};++revision.publication;normalize();
    assert(selected.empty());
    registry.accounts.push_back({"b","Legacy B"});++revision.credentials;normalize();
    assert(selected=="a"); // single-to-multi transition uses active account
    selected="missing";normalize();assert(selected.empty());
    ++revision.publication;normalize();assert(selected.empty());
    // Retry/failure state records only finished non-cancelled operations.
    int recorded=0;bool stopped=false;
    {AlterEgo::Background::CompletedAttempt a([&]{return stopped;},[&]{++recorded;});a.Finish();a.Finish();}
    assert(recorded==1);
    {AlterEgo::Background::CompletedAttempt a([&]{return stopped;},[&]{++recorded;});stopped=true;}
    assert(recorded==1);stopped=false;
    try{AlterEgo::Background::CompletedAttempt a([&]{return stopped;},[&]{++recorded;});throw std::runtime_error("failed");}
    catch(const std::runtime_error&){}
    assert(recorded==2);
    {AlterEgo::Background::CompletedAttempt a([&]{return stopped;},[&]{++recorded;});a.Dismiss();}
    assert(recorded==2);
    // A large catalog is not copied/rebuilt on steady-state render frames.
    using Catalog=std::unordered_map<unsigned,std::shared_ptr<const std::vector<unsigned>>>;
    Catalog canonical;
    for(unsigned id=1;id<=10000;++id)canonical.emplace(id,std::make_shared<const std::vector<unsigned>>(20,id));
    AlterEgo::RevisionSnapshot<Catalog> snapshots;
    unsigned builds=0;
    auto capture=[&](uint64_t revision){
        return snapshots.Acquire(revision,[&]{++builds;return canonical;});
    };
    const auto first=capture(1);
    for(int i=0;i<1000;++i)assert(capture(1)==first);
    assert(builds==1&&first->at(2)==canonical.at(2));
    // A reader may retain old immutable payloads while a revision is replaced.
    std::promise<void> reading,updated;
    auto read=reading.get_future(),update=updated.get_future();
    std::thread reader([&]{
        reading.set_value();TestSupport::WaitReady(update);
        assert(first->at(1)->front()==1&&first->at(2)->size()==20);
    });
    TestSupport::WaitReady(read);
    canonical[1]=std::make_shared<const std::vector<unsigned>>(20,99);
    const auto second=capture(2);
    assert(builds==2&&second!=first&&second->at(1)->front()==99);
    assert(second->at(2)==first->at(2)); // unchanged definition payload shared
    updated.set_value();reader.join();
    try{snapshots.Acquire(3,[]()->Catalog{throw std::runtime_error("snapshot");});assert(false);}
    catch(const std::runtime_error&){}
    assert(capture(2)==second&&builds==2);
    assert(capture(3)!=second&&builds==3);
    return 0;
}
