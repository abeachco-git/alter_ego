#include "ConnectionOwner.h"
#include "RuntimeLifetime.h"
#include "BackgroundWorkers.h"
#include "CallbackLifetime.h"
#include "ArenaNetAdmission.h"
#include "ItemMetadataOwner.h"
#include "PublicSeedStage.h"
#include "HttpSafety.h"
#include <windows.h>
#include <filesystem>
#include <thread>

namespace {
using namespace AlterEgo;
using DB=Database::Connection;
struct Resource : DB {
    Resource(const std::string& path,OpenMode mode):DB(path,mode,std::nullopt,JournalMode::Wal,SyncMode::Full){}
};
using Owner=Database::ConnectionOwner<Resource>;
Owner& SafeOwner(){return Runtime::Get<&SafeOwner>();}
// Negative control uses the exact defective static owner pattern.
Owner& UnsafeOwner(){static Owner owner;return owner;}
Runtime::Slot<std::thread> caller;
Runtime::Slot<std::thread> queued;
Runtime::Slot<Database::RepositoryWorker<Resource>> direct;
Runtime::Slot<ArenaNet::Admission> admission;
}
extern "C" __declspec(dllexport) int Run(const wchar_t* mode,const wchar_t* filename,HANDLE ready,HANDLE release){
    try{
        const std::wstring scenario(mode);
        const auto path=std::filesystem::path(filename);
        if(scenario==L"cooperative-thread"){
            std::thread worker([]{});worker.join();SetEvent(ready);return 0;
        }
        if(scenario==L"cooperative-sync"){
            std::mutex mutex;
            std::condition_variable cv;
            std::promise<void> done;
            auto future=done.get_future();
            bool readyToLeave=false;
            std::thread worker([&]{
                std::unique_lock<std::mutex> lock(mutex);
                cv.wait(lock,[&]{return readyToLeave;});
                done.set_value();
            });
            {std::lock_guard<std::mutex> lock(mutex);readyToLeave=true;}
            cv.notify_one();future.get();worker.join();
            SetEvent(ready);return 0;
        }
        if(scenario==L"cooperative-background"){
            auto& group=Background::Workers();
            if(!group.Open()||!group.Launch([]{}))return 24;
            group.RequestStop();group.JoinAll();
            Runtime::Release<&Background::Workers>();
            SetEvent(ready);return 0;
        }
        if(scenario==L"cooperative-metadata"){
            {auto job=ItemMetadata::Admit({42},ItemMetadata::Demand::Details,false);if(!job||job->owned.size()!=1)return 48;}
            Runtime::Release<&ItemMetadata::State>();
            Runtime::Release<&RefreshEngine::Metadata>();
            if(!admission.Get().Acquire([]{return false;},std::chrono::seconds(1)))return 49;
            admission.Get().Release();admission.Release();
            SetEvent(ready);return 0;
        }
        if(scenario==L"download-recover"){
            namespace Stage=PublicSeed::Stage;
            const auto root=path.parent_path();
            const auto tmp=root/"public-seed"/"download.tmp";
            const auto unrelated=root/"public-seed"/"retain.txt";
            if(!std::filesystem::exists(tmp)||std::filesystem::file_size(tmp)==0||
               !std::filesystem::exists(unrelated))return 30;
            Stage::RemoveInterruptedDownload(Stage::Root(root));
            if(std::filesystem::exists(tmp)||!std::filesystem::exists(unrelated)||
               Stage::HasPending(root)||Stage::HasPending(root,Stage::WikiPolicy))return 31;
            SetEvent(ready);return 0;
        }
        if(scenario==L"download"){
            char port[16]{};
            if(!GetEnvironmentVariableA("AE_LIFECYCLE_HTTP_PORT",port,sizeof(port)))return 32;
            const auto root=PublicSeed::Stage::Root(path.parent_path());
            PublicSeed::Stage::Ensure(root);
            {std::ofstream keep(root/"public-seed"/"retain.txt");keep<<"unrelated";}
            auto& group=Background::Workers();
            if(!group.Open())return 33;
            const std::string url=std::string("http://127.0.0.1:")+port+"/seed";
            if(!group.Launch([root,url,ready]{
                using namespace HttpSafety;
                Handle session(InternetOpenA("AE lifecycle fixture",INTERNET_OPEN_TYPE_DIRECT,nullptr,nullptr,0));
                if(!session)throw std::runtime_error("session");
                Configure(session);
                Handle request(InternetOpenUrlA(session,url.c_str(),nullptr,0,INTERNET_FLAG_RELOAD|INTERNET_FLAG_NO_CACHE_WRITE|INTERNET_FLAG_NO_AUTO_REDIRECT,0));
                if(!request)throw std::runtime_error("request");
                std::ofstream out(root/"public-seed"/"download.tmp",std::ios::binary);
                if(!out)throw std::runtime_error("stage");
                bool first=true;
                (void)ReadBody(request,[&](const char* data,DWORD n){
                    out.write(data,n);out.flush();
                    if(!out)throw std::runtime_error("write");
                    if(first){first=false;SetEvent(ready);}
                },PublicSeed::MaxSeedArchiveBytes,BeginRequest());
            }))return 34;
            if(WaitForSingleObject(ready,10000)!=WAIT_OBJECT_0)return 35;
            return 0;
        }
        if(scenario==L"waits"){
            // Real pending metadata claim, item exchange and admission waits.
            auto& group=Background::Workers();
            if(!group.Open())return 36;
            auto& gate=admission.Get();
            if(!gate.Acquire([]{return false;},std::chrono::seconds(2)))return 37;
            HANDLE entered[3]{};
            for(auto& e:entered)if(!(e=CreateEventW(nullptr,TRUE,FALSE,nullptr)))return 38;
            auto job=ItemMetadata::Admit({17},ItemMetadata::Demand::Details,false);
            auto joined=ItemMetadata::Admit({17},ItemMetadata::Demand::Details,false);
            if(!job||!joined||job->owned.size()!=1||joined->wanted.size()!=1)return 39;
            if(!group.Launch([job,joined,event=entered[0]]{
                SetEvent(event);(void)ItemMetadata::Await(*joined,std::chrono::seconds(60));
            }))return 40;
            if(!group.Launch([event=entered[1]]{
                (void)RefreshEngine::WaitForIds("items",{17},[&]{SetEvent(event);return false;},std::chrono::seconds(60));
            }))return 41;
            if(!group.Launch([event=entered[2]]{
                unsigned checks=0;
                (void)admission.Get().Acquire([&]{if(++checks>=2)SetEvent(event);return false;},std::chrono::seconds(60));
            }))return 42;
            if(WaitForMultipleObjects(3,entered,TRUE,10000)!=WAIT_OBJECT_0)return 43;
            // Retain the item claim in the blocked worker until process exit.
            // The event handles are reclaimed by the OS.
            SetEvent(ready);return 0;
        }
        if(scenario==L"migration-recover"){
            Resource db(path.u8string(),DB::OpenMode::Existing);
            db.Verify();
            if(db.Scalar("PRAGMA user_version")!=1||
               db.Scalar("SELECT count(*) FROM proof WHERE id=1")!=1||
               db.Scalar("SELECT count(*) FROM sqlite_schema WHERE name='second'")!=0)return 44;
            Database::Migrate(db,0x41454c54,2,[](auto& c,int v){
                if(v==2)c.Exec("CREATE TABLE second(id INTEGER PRIMARY KEY)");
            });
            db.Verify();
            if(db.Scalar("PRAGMA user_version")!=2)return 45;
            SetEvent(ready);return 0;
        }
        if(scenario==L"migration"){
            auto& owner=SafeOwner();
            if(!owner.Start(path))return 46;
            owner.Call(path,DB::OpenMode::Create,[](Resource& db){
                Database::Migrate(db,0x41454c54,1,[](auto& c,int){
                    c.Exec("CREATE TABLE proof(id INTEGER PRIMARY KEY); INSERT INTO proof VALUES(1)");
                });
            });
            auto* owned=&owner;
            caller.Get()=std::thread([owned,path,ready,release]{
                owned->Call(path,DB::OpenMode::Existing,[&](Resource& db){
                    Database::Migrate(db,0x41454c54,2,[&](auto& c,int){
                        c.Exec("CREATE TABLE second(id INTEGER PRIMARY KEY)");
                        SetEvent(ready);WaitForSingleObject(release,INFINITE);
                    });
                });
            });
            if(WaitForSingleObject(ready,10000)!=WAIT_OBJECT_0)return 47;
            return 0;
        }
        if(scenario==L"recover"){
            Resource db(path.u8string(),DB::OpenMode::Existing);
            db.Verify();
            return db.Scalar("SELECT count(*) FROM proof WHERE id=1")==1&&
                   db.Scalar("SELECT count(*) FROM proof WHERE id=2")==0?0:10;
        }
        if(scenario==L"queued"){
            auto* worker=&direct.Get();
            HANDLE entered=CreateEventW(nullptr,TRUE,FALSE,nullptr);
            if(!entered)return 20;
            caller.Get()=std::thread([worker,entered,release]{
                worker->Call([&](auto&){SetEvent(entered);WaitForSingleObject(release,INFINITE);});
            });
            if(WaitForSingleObject(entered,10000)!=WAIT_OBJECT_0)return 21;
            CloseHandle(entered);
            queued.Get()=std::thread([worker]{worker->Call([](auto&){});});
            const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);
            while(worker->PendingCountForTest()==0){
                if(std::chrono::steady_clock::now()>=deadline)return 22;
                std::this_thread::yield();
            }
            SetEvent(ready);return 0;
        }
        auto& owner=scenario==L"unsafe"?UnsafeOwner():SafeOwner();
        if(!owner.Start(path))return 11;
        if(scenario==L"partial"){SetEvent(ready);return 0;}
        owner.Call(path,DB::OpenMode::Create,[](Resource& db){
            db.Exec("CREATE TABLE IF NOT EXISTS proof(id INTEGER PRIMARY KEY)");
            Database::Transaction tx(db);db.Exec("INSERT OR IGNORE INTO proof VALUES(1)");tx.Commit();
        });
        if(scenario==L"cooperative-repository"){
            if(!owner.Close())return 12;
            Runtime::Release<&SafeOwner>();SetEvent(ready);return 0;
        }
        if(scenario==L"cooperative"||scenario==L"cooperative-resident"||scenario==L"failed-init"){
            if(scenario==L"failed-init"){
                try{owner.Call(path,DB::OpenMode::Create,[](Resource&){throw std::runtime_error("injected init failure");});return 23;}
                catch(const std::runtime_error&){}
            }
            auto& group=Background::Workers();
            auto& gate=Callbacks::Runtime();
            gate.Open();
            if(!group.Open()||!group.Launch([]{}))return 24;
            group.RequestStop();gate.Close();gate.Drain();group.JoinAll();
            if(!owner.Close())return 12;
            Runtime::Release<&SafeOwner>();
            {auto job=ItemMetadata::Admit({42},ItemMetadata::Demand::Details,false);if(!job||job->owned.size()!=1)return 48;}
            Runtime::Release<&ItemMetadata::State>();
            Runtime::Release<&RefreshEngine::Metadata>();
            if(!admission.Get().Acquire([]{return false;},std::chrono::seconds(1)))return 49;
            admission.Get().Release();admission.Release();
            Runtime::Release<&Background::Workers>();
            SetEvent(ready);return 0;
        }
        if(scenario==L"active"||scenario==L"import"){
            auto* owned=&owner;
            caller.Get()=std::thread([owned,path,scenario,ready,release]{
                owned->Call(path,DB::OpenMode::Create,[&](Resource& db){
                    if(scenario==L"import"){
                        Database::Transaction tx(db);db.Exec("INSERT INTO proof VALUES(2)");
                        SetEvent(ready);WaitForSingleObject(release,INFINITE);tx.Commit();
                    }else{SetEvent(ready);WaitForSingleObject(release,INFINITE);}
                });
            });
            if(WaitForSingleObject(ready,10000)!=WAIT_OBJECT_0)return 13;
        }else if(scenario==L"background"){
            auto& group=Background::Workers();
            if(!group.Open()||!group.Launch([=]{SetEvent(ready);WaitForSingleObject(release,INFINITE);}))return 16;
            if(WaitForSingleObject(ready,10000)!=WAIT_OBJECT_0)return 17;
        }else SetEvent(ready);
        return 0;
    }catch(...){return 19;}
}
