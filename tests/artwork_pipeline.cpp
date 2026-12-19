#include "../src/ArtworkIndex.h"
#include "../src/WikiSkinDescription.h"
#include "../src/ExternalResourceSafety.h"
#include "../src/ArtworkRequest.h"
#include "../src/ArtworkScheduling.h"
#include "../src/BackgroundWorkers.h"
#include "ScratchDirectory.h"
#include <cassert>
#include <chrono>
#include <fstream>
#include <future>
#include <iostream>
#include <thread>
#include <unordered_set>
namespace {
using Clock=std::chrono::steady_clock;
using namespace std::chrono;
struct FakeWait {
    milliseconds delay{0};
    template<class Lock,class Stop> bool wait_for(Lock&,milliseconds duration,Stop stop){
        delay=duration;return stop();
    }
};
long long Us(Clock::time_point start){
    return duration_cast<microseconds>(Clock::now()-start).count();
}
}
int case_artwork_pipeline(int,char**){
    {
        const std::string source="{{Skin infobox\n| id = 42\n| acquisition = [[Collection reward]]\n| collection = [[Example collection]]\n| set = [[Example armor]]\n}}\n{{Item infobox\n| acquisition = Wrong item\n}}";
        const auto desc=AlterEgo::WikiSkinDescription::Read(source,42);
        assert(desc.acquisition=="Collection reward"&&desc.collection=="Example collection"&&desc.set=="Example armor");
        assert(AlterEgo::WikiSkinDescription::Read(source,43).acquisition.empty());
        assert(AlterEgo::WikiSkinDescription::Read("{{Skin infobox\n| acquisition = No identity\n}}",42).acquisition.empty());
    }
    namespace A=AlterEgo::ArtworkIndex;
    namespace S=AlterEgo::ArtworkScheduling;
    namespace fs=std::filesystem;
    TestSupport::ScratchDirectory scratch("ae-artwork-pipeline");
    const auto cache=scratch.dir/"cache",dbPath=cache/"artwork.db";
    fs::create_directories(cache/"textures");
    constexpr uint32_t count=2138;
    const unsigned char png[]={
        137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,1,0,0,0,1,8,2,0,0,0,0,0,0,0,
        0,0,0,1,73,68,65,84,0,0,0,0,0,0,0,0,0,73,69,78,68,0,0,0,0};
    {
        namespace R=AlterEgo::ExternalResource;
        const std::string body(reinterpret_cast<const char*>(png),sizeof(png));
        const auto path=(scratch.dir/"published.png").u8string();
        const auto remove=[](const std::string& p){std::error_code ec;fs::remove(p,ec);};
        const auto keep=[](const std::string&,const std::string&){return false;};
        const auto running=[]{return false;};
        bool remoteFailure=false;
        {std::ofstream previous(path,std::ios::binary);previous<<"previous";}
        assert(!R::PublishArtwork(200,"bad image",path,&remoteFailure,running,keep,remove)&&remoteFailure);
        assert(!R::PublishArtwork(503,body,path,&remoteFailure,running,keep,remove)&&remoteFailure);
        assert(!R::PublishArtwork(200,body,path,&remoteFailure,running,keep,remove)&&!remoteFailure);
        assert(!fs::exists(path+".part"));
        std::string retained;
        assert(R::ReadBoundedFile(path,retained,100)&&retained=="previous");
        const auto missing=(scratch.dir/"missing"/"image.png").u8string();
        assert(!R::PublishArtwork(200,body,missing,&remoteFailure,running,keep,remove)&&!remoteFailure);
        int checks=0;
        assert(!R::PublishArtwork(200,body,path,&remoteFailure,[&]{
            if(++checks!=3)return false;
            assert(fs::exists(path+".part"));return true;
        },keep,remove)&&!remoteFailure);
        assert(!fs::exists(path+".part")&&R::ReadBoundedFile(path,retained,100)&&retained=="previous");
        const auto destination=(scratch.dir/"new.png").u8string();
        assert(R::PublishArtwork(200,body,destination,&remoteFailure,running,
            [](const std::string& from,const std::string& to){std::error_code ec;fs::rename(from,to,ec);return !ec;},remove));
        assert(!remoteFailure&&R::LocalAssetValid(destination)&&!fs::exists(destination+".part"));
    }
    const auto write=[&](const std::string& key){
        std::ofstream f(cache/"textures"/(key+".png"),std::ios::binary);
        f.write(reinterpret_cast<const char*>(png),sizeof(png));assert(f.good());
    };
    std::vector<std::string> keys;keys.reserve(count);
    for(uint32_t id=1;id<=count;++id){
        keys.push_back(AlterEgo::ArtworkRequest::VersionKey(id,std::string(64,'a')));
        write(keys.back());
    }
    std::atomic<bool> stop{false};
    assert(A::Start(scratch.dir));assert(A::ReconstructIcons(cache,dbPath,stop));
    auto index=A::WithDb(dbPath,[](auto& db){return A::ReadIcons(db,2000000);});
    assert(index.files.size()==count&&index.latest.size()==count);
    // A blocked remote request cannot hold up the independent local lane.
    // The promise handshake asserts ordering, not a wall-clock threshold.
    std::promise<void> entered,release;
    auto enteredFuture=entered.get_future(),releaseFuture=release.get_future();
    std::atomic<bool> remoteComplete{false};
    std::thread remote([&]{entered.set_value();releaseFuture.wait();remoteComplete=true;});
    enteredFuture.wait();
    for(const uint32_t n:{50u,100u,200u}){
        // Baseline uses the previous actual qualification and SQL write path.
        // Its fixed delay is accounted deterministically, not slept in CI.
        auto start=Clock::now();
        for(uint32_t id=1;id<=n;++id){
            const auto& key=keys[id-1];const auto file=A::FindIcon(cache,key);
            assert(!file.empty());
            A::WithDb(dbPath,[&](auto& db){assert(A::StoreIcon(db,key,file.extension().u8string(),true));});
        }
        const auto oldWork=Us(start);
        std::vector<std::string> pending(keys.begin(),keys.begin()+n);
        S::ReadyQueue<std::string> ready;
        std::size_t writes=0,localChecks=0;
        start=Clock::now();
        while(!pending.empty()){
            S::DrainLocal([&]{return stop.load();},[&]{
                if(pending.empty())return false;
                auto key=std::move(pending.front());pending.erase(pending.begin());
                const auto file=A::FindIcon(cache,key);assert(!file.empty());++localChecks;
                const auto owner=AlterEgo::ArtworkRequest::VersionOwner(key);
                if(index.NeedsStore(key,file.extension().u8string(),owner,true)){
                    ++writes;
                    A::WithDb(dbPath,[&](auto& db){assert(A::StoreIcon(db,key,file.extension().u8string(),true));});
                }
                ready.push_back(std::move(key));return true;
            });
        }
        const auto localWork=Us(start);
        assert(!remoteComplete&&ready.size()==n&&localChecks==n&&writes==0);
        std::unordered_set<std::string> loaded;
        std::size_t frames=0;
        std::mutex frameMutex;
        const auto frameClock=Clock::now();
        while(!ready.empty()){
            const auto frame=S::PublishFrame(ready,frameMutex,S::IconFrame,S::IconFrameTime,[]{return false;},
                [&](const auto& key){loaded.insert(key);},[&]{return frameClock;});
            assert(frame<=S::IconFrame&&frame>0);++frames;
        }
        assert(frames==(n+S::IconFrame-1)/S::IconFrame);
        start=Clock::now();
        for(uint32_t id=1;id<=n;++id)assert(loaded.count(keys[id-1]));
        const auto revisit=Us(start);
        assert(ready.empty()&&!ready.Pending());
        std::cout<<"artwork_pipeline: "<<n<<" cached; baseline_work_us="<<oldWork
            <<"; baseline_fixed_delay_us="<<(n-1)*100000ULL<<"; local_ready_us="<<localWork
            <<"; baseline_writes="<<n<<"; local_writes="<<writes<<"; frames="<<frames
            <<"; revisit_us="<<revisit<<"; remote_blocked=true\n";
    }
    release.set_value();remote.join();assert(remoteComplete);
    // Same queue priority helper used by runtime; no duplicate admission.
    std::vector<int> requests{1,2,3};int upgrades=0;
    assert(S::Promote(requests,[](int x){return x==3;},[&](int&){++upgrades;},true));
    assert((requests==std::vector<int>{3,1,2})&&upgrades==1);
    assert(!S::Promote(requests,[](int x){return x==4;},[](int&){},true));
    struct Queued{uint64_t order;bool priority;};
    std::vector<Queued> urgent{{1,false}};
    for(uint64_t id=2;id<12;++id)urgent.insert(urgent.begin(),{id,true});
    unsigned streak=0;
    for(unsigned n=0;n<S::UrgentBurst;++n)assert(S::PopFair(urgent,streak).priority);
    assert(S::PopFair(urgent,streak).order==1);
    S::ReadyQueue<int> burst;for(unsigned i=0;i<100;++i)burst.emplace_back(1);std::mutex frameMutex;
    auto fakeNow=Clock::now();unsigned calls=0;
    const auto published=S::PublishFrame(burst,frameMutex,S::IconFrame,S::IconFrameTime,[]{return false;},
        [&](int){++calls;fakeNow+=milliseconds(1);},[&]{return fakeNow;});
    assert(published==2&&calls==2&&burst.size()==98);
    // The empty production helper does not even read the frame clock.
    S::ReadyQueue<unsigned> racing;
    unsigned clockReads=0;
    assert(S::PublishFrame(racing,frameMutex,S::IconFrame,S::IconFrameTime,[]{return false;},
        [](unsigned){assert(false);},[&]{++clockReads;return Clock::now();})==0&&clockReads==0);
    std::atomic<unsigned> received{0};constexpr unsigned total=20000;
    const auto deadline=Clock::now()+seconds(20);
    std::thread producer([&]{
        for(unsigned i=0;i<total;++i){
            while(i-received.load(std::memory_order_acquire)>=128){
                assert(Clock::now()<deadline);std::this_thread::yield();
            }
            std::lock_guard<std::mutex> guard(frameMutex);racing.emplace_back(i);
        }
    });
    while(received.load()<total){
        S::PublishFrame(racing,frameMutex,S::IconFrame,S::IconFrameTime,[]{return false;},
            [&](unsigned value){assert(value==received.load());received.fetch_add(1,std::memory_order_release);},[]{return Clock::now();});
        assert(Clock::now()<deadline);std::this_thread::yield();
    }
    producer.join();assert(racing.empty()&&!racing.Pending());
    racing.emplace_back(1);assert(racing.Pending());racing.clear();assert(!racing.Pending());
    FakeWait wait;int lock=0;
    assert(S::WaitRemote(wait,lock,S::IconDelay,[]{return false;})&&wait.delay==milliseconds(100));
    assert(S::WaitRemote(wait,lock,S::WikiDelay,[]{return false;})&&wait.delay==milliseconds(500));
    assert(!S::WaitRemote(wait,lock,S::IconDelay,[]{return true;}));
    const auto now=Clock::now();
    assert(!S::PendingExpired<Clock>(now,now+seconds(14)));
    assert(S::PendingExpired<Clock>(now,now+seconds(15)));
    // A stopped lane cannot process remaining queued requests.
    int processed=0;
    S::DrainLocal([&]{return stop.load();},[&]{++processed;stop=true;return true;});
    assert(processed==1);stop=false;
    const auto external=AlterEgo::ArtworkRequest::VersionKey(count+1,std::string(64,'b'));
    write(external);auto start=Clock::now();
    const auto discovered=A::DiscoverVersions(cache,count+1,false,stop);
    assert(discovered.complete&&discovered.candidates.size()==1&&discovered.candidates[0].version==external);
    assert(index.NeedsStore(external,".png",count+1,true));
    A::WithDb(dbPath,[&](auto& db){assert(A::StoreIcons(db,{{external,".png",true}}));});
    std::cout<<"artwork_pipeline: external_discovery_and_adoption_us="<<Us(start)<<"; transactions=1\n";
    // Extension changes, pointer changes and negative reconciliation still write.
    assert(index.NeedsStore(keys[0],".jpg",1,true));
    index.failures[keys[0]]=1999999;assert(index.NeedsStore(keys[0],".png",1,true));
    index.failures.clear();index.latest.erase(1);assert(index.NeedsStore(keys[0],".png",1,true));
    assert(A::Owner().Close());
    return 0;
}
