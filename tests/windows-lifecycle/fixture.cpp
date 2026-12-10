#include "ConnectionOwner.h"
#include "RuntimeLifetime.h"
#include "BackgroundWorkers.h"
#include "CallbackLifetime.h"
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
}
extern "C" __declspec(dllexport) int Run(const wchar_t* mode,const wchar_t* filename,HANDLE ready,HANDLE release){
    try{
        const std::wstring scenario(mode);
        const auto path=std::filesystem::path(filename);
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
        if(scenario==L"cooperative"||scenario==L"failed-init"){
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
