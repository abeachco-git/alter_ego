#include <windows.h>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <map>
#include <mutex>
#include "CharacterActivityRuntime.h"
#include "CharacterActivityStore.h"
#include "BackgroundWorkers.h"
#include "GW2API.h"
#include "NativeAccounts.h"
#include "StoragePaths.h"
#include "UntrustedInput.h"

namespace AlterEgo::CharacterActivityRuntime {
// Read-only presentation projection; CharacterActivity is the sole login writer.
static std::map<AlterEgo::CharacterActivity::Key,int64_t> g_LoginHistory;
static std::map<std::string,int64_t> g_LegacyLoginHistory;
static bool g_LegacyLoginArchivePending=false;
static bool g_ActivityLoadValid=true;
static std::atomic<ActivityPersistence> g_ActivityPersistence{ActivityPersistence::Current};
static uint64_t g_LoginProjectionRevision=0;

void LoadCharacterActivity(){
    namespace A=AlterEgo::CharacterActivity;
    g_ActivityLoadValid=true;
    g_ActivityPersistence=ActivityPersistence::Current;
    A::Tracker restored;
    try{
        bool matched=false;
        restored=A::RestoreFromDisk(AlterEgo::GW2API::GetDataDirectory(),&matched);
        if(!matched)g_ActivityPersistence=ActivityPersistence::PrivateIncomplete;
    }catch(...){g_ActivityLoadValid=false;g_ActivityPersistence=ActivityPersistence::DurableFailed;}
    {
        std::lock_guard<std::mutex> lock(A::Mutex());
        A::State()=std::move(restored);
    }
    g_LoginProjectionRevision=~uint64_t(0);
}
static bool FlushCharacterActivity(){
    namespace A=AlterEgo::CharacterActivity;
    if(!g_ActivityLoadValid)return false;
    static std::mutex saveMutex;
    std::lock_guard<std::mutex> saving(saveMutex);
    A::Snapshot snapshot;uint64_t revision=0;
    {
        std::lock_guard<std::mutex> lock(A::Mutex());
        if(!A::State().DirtyState())return true;
        snapshot=A::State().Capture();revision=A::State().Revision();
    }
    const auto result=A::Persist(AlterEgo::GW2API::GetDataDirectory(),snapshot);
    g_ActivityPersistence=result.complete?ActivityPersistence::Current:
        result.durable?ActivityPersistence::PrivateIncomplete:ActivityPersistence::DurableFailed;
    if(result.complete){
        std::lock_guard<std::mutex> lock(A::Mutex());A::State().Saved(revision);
    }
    // Explicit export and staging acknowledgement require durable history.
    // The captured revision remains dirty until BOTH owners commit.
    return result.durable;
}
bool SaveCharacterActivity(bool force){
    if(force)return FlushCharacterActivity();
    if(!g_ActivityLoadValid)return false;
    static auto last=std::chrono::steady_clock::time_point{};
    static std::atomic<bool> pending{false};
    const auto now=std::chrono::steady_clock::now();
    if(now-last<std::chrono::seconds(30)||pending.exchange(true))return false;
    last=now;
    return AlterEgo::Background::Workers().Launch([]{
        (void)FlushCharacterActivity();pending=false;
    },[]{pending=false;});
}
void LoadLegacyLoginHistory(){
    g_LegacyLoginHistory.clear();g_LegacyLoginArchivePending=false;
    const auto path=AlterEgo::Storage::OriginalLoginHistoryPath(AlterEgo::GW2API::GetDataDirectory());
    try{
        if(!std::filesystem::exists(std::filesystem::u8path(path)))return;
        const auto j=AlterEgo::Untrusted::Parse(AlterEgo::Storage::ReadMigrationBytes(std::filesystem::u8path(path)),AlterEgo::Untrusted::Library);if(!j.is_object())return;
        bool valid=true;
        for(auto it=j.begin();it!=j.end();++it){
            if(!it.key().empty()&&it.value().is_number_integer()&&it.value().get<int64_t>()>0)
                g_LegacyLoginHistory.emplace(it.key(),it.value().get<int64_t>());
            else valid=false;
        }
        g_LegacyLoginArchivePending=valid&&g_ActivityLoadValid;
    }catch(...){g_LegacyLoginArchivePending=false;}
}
void MigrateLegacyLoginHistory(){
    namespace A=AlterEgo::CharacterActivity;
    if(!g_ActivityLoadValid)return;
    for(auto it=g_LegacyLoginHistory.begin();it!=g_LegacyLoginHistory.end();){
        // Name-only history has no verified owner. Keep the original file
        // available for portable backup and retain the unresolved timestamp.
        {std::lock_guard<std::mutex> lock(A::Mutex());
            A::State().RetainUnresolvedLogin({{},it->first},it->second);}
        g_LegacyLoginArchivePending=false;
        it=g_LegacyLoginHistory.erase(it);
    }
    if(g_LegacyLoginArchivePending&&g_LegacyLoginHistory.empty()&&SaveCharacterActivity(true)){
        const auto path=AlterEgo::Storage::OriginalLoginHistoryPath(AlterEgo::GW2API::GetDataDirectory());
        std::error_code ec;
        const auto archive=path+".migrated";
        if(!std::filesystem::exists(archive,ec)&&!ec)std::filesystem::rename(path,archive,ec);
        // If archival fails, leave the original intact; the import is idempotent.
        g_LegacyLoginArchivePending=false;
    }
}
void ImportPortableLoginHistory(){
    namespace A=AlterEgo::CharacterActivity;
    if(!g_ActivityLoadValid)return;
    const auto path=AlterEgo::Storage::CanonicalFile(AlterEgo::GW2API::GetDataDirectory(),"character_logins.json");
    try{
        A::PortableLogins logins;
        if(!std::filesystem::exists(std::filesystem::u8path(path)))return;
        const auto bytes=AlterEgo::Storage::ReadMigrationBytes(std::filesystem::u8path(path));
        logins=A::DecodePortableLogins(AlterEgo::Untrusted::Parse(bytes,AlterEgo::Untrusted::Library));
        {std::lock_guard<std::mutex> lock(A::Mutex());A::State().StagePortableHistory(logins);}
        AlterEgo::NativeAccounts::AdoptPendingLoginHistory();
        if(SaveCharacterActivity(true)&&AlterEgo::Storage::ReadMigrationBytes(std::filesystem::u8path(path))==bytes){
            std::error_code ec;std::filesystem::remove(std::filesystem::u8path(path),ec);
        } // on a failed write, leave the staged file for the next startup
    }catch(...){/* retain invalid input; do not overwrite activity */}
}
bool SyncLoginHistory(){
    namespace A=AlterEgo::CharacterActivity;
    std::lock_guard<std::mutex> lock(A::Mutex());
    const auto revision=A::State().LoginRevision();
    if(revision==g_LoginProjectionRevision)return false;
    g_LoginHistory=A::State().LoginTimes();g_LoginProjectionRevision=revision;
    return true;
}

uint64_t LoginProjectionRevision(){return g_LoginProjectionRevision;}
int64_t LastLogin(const std::string& account,const std::string& name){
    auto it=g_LoginHistory.find({account,name});
    return it==g_LoginHistory.end()?0:it->second;
}
int64_t CharacterLastLogin(const Character& ch){return LastLogin(ch.account_name,ch.name);}
bool ActivityLoadValid(){return g_ActivityLoadValid;}
ActivityPersistence Persistence(){return g_ActivityPersistence.load();}
}
