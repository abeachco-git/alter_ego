#include "BoundedWait.h"
#include "../src/CallbackLifetime.h"
#include "../src/BackgroundWorkers.h"
#include "../src/UiCallbackInbox.h"
#include <cassert>
#include <future>
#include <thread>
int case_callback_lifetime(int,char**) {
    using AlterEgo::Callbacks::Gate;
    Gate gate;
    assert(!Gate::Lease(gate));
    gate.Open();
    std::promise<void> entered, release;
    auto released = release.get_future();
    std::thread worker([&] {
        Gate::Lease lease(gate);
        assert(lease);
        { Gate::Lease nested(gate); assert(nested); }
        entered.set_value();
        TestSupport::WaitReady(released);
    });
    TestSupport::WaitReady(entered.get_future());
    gate.Close();
    assert(!Gate::Lease(gate));
    gate.Open(); // a retired session cannot reopen while a lease is active
    assert(!Gate::Lease(gate));
    auto draining=std::async(std::launch::async,[&] { gate.Drain(); });
    assert(draining.wait_for(std::chrono::milliseconds(10)) == std::future_status::timeout);
    release.set_value();
    worker.join();
    draining.get();
    gate.Open();
    { Gate::Lease lease(gate); assert(lease); }
    gate.Close();
    gate.Drain();
    // Model a UI callback that has already crossed its final stop check
    // and is inside a host shortcut transition when shutdown begins.
    // New demand is rejected immediately; the host cleanup must follow
    // callback drainage so a late registration cannot survive retirement.
    {
        Gate ui;
        AlterEgo::Background::WorkerGroup jobs;
        ui.Open();assert(jobs.Open());
        std::promise<void> transitioning,finishTransition;
        auto finish=finishTransition.get_future();
        bool registered=false;
        std::thread render([&]{
            Gate::Lease lease(ui);assert(lease&&!jobs.Stopping());
            transitioning.set_value();
            TestSupport::WaitReady(finish);
            registered=true; // in-progress host call completes
            assert(!jobs.Launch([]{assert(false);}));
        });
        TestSupport::WaitReady(transitioning.get_future());
        jobs.RequestStop();ui.Close();
        assert(!Gate::Lease(ui));
        auto retired=std::async(std::launch::async,[&]{
            ui.Drain();
            assert(registered);
            registered=false; // final host removal, after the callback
            jobs.JoinAll();
        });
        assert(retired.wait_for(std::chrono::milliseconds(10))==std::future_status::timeout);
        finishTransition.set_value();render.join();
        TestSupport::WaitReady(retired);retired.get();
        assert(!registered&&jobs.Stopping()&&jobs.ActiveCount()==0);
    }
    // Concurrent producers publish owned values; no callback executes UI work.
    AlterEgo::Callbacks::UiInbox<unsigned,256> inbox;
    AlterEgo::Callbacks::UiToggles toggles;
    std::thread a([&]{for(unsigned i=0;i<100;++i){inbox.Push(i);toggles.Toggle(1);}});
    std::thread b([&]{for(unsigned i=100;i<200;++i){inbox.Push(i);toggles.Toggle(2);}});
    a.join();b.join();
    auto values=inbox.Take();assert(values.size()==200);
    bool seen[200]={};for(auto value:values){assert(value<200&&!seen[value]);seen[value]=true;}
    assert(inbox.Take().empty()&&toggles.Take()==0);
    toggles.Toggle(1);toggles.Toggle(2);toggles.Toggle(1);assert(toggles.Take()==2);
    AlterEgo::Callbacks::UiInbox<unsigned,2> limited;
    limited.Push(1);limited.Push(2);limited.Push(3);
    auto newest=limited.Take();assert(newest.size()==2&&newest.front()==2&&newest.back()==3);
    // Drain is the actual render path; shutdown continues to use Take.
    unsigned consumed=0;
    limited.Drain([&](unsigned){assert(false);});
    limited.Push(4);
    limited.Drain([&](unsigned value){assert(value==4);++consumed;limited.Push(5);});
    limited.Drain([&](unsigned value){assert(value==5);++consumed;});
    limited.Drain([&](unsigned){assert(false);});
    assert(consumed==2&&limited.Take().empty());
    {
        AlterEgo::Callbacks::UiInbox<unsigned,256> racing;
        std::atomic<unsigned> received{0};
        constexpr unsigned count=20000;
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(20);
        std::thread producer([&]{
            for(unsigned i=0;i<count;++i){
                while(i-received.load(std::memory_order_acquire)>=128){
                    assert(std::chrono::steady_clock::now()<deadline);std::this_thread::yield();
                }
                racing.Push(i);
            }
        });
        while(received.load()<count){
            racing.Drain([&](unsigned value){assert(value==received.load());received.fetch_add(1,std::memory_order_release);});
            assert(std::chrono::steady_clock::now()<deadline);std::this_thread::yield();
        }
        producer.join();assert(racing.Take().empty());
    }
    return 0;
}
