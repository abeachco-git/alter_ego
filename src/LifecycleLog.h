#pragma once
#include "RuntimeLifetime.h"
#include "StoragePaths.h"
#include "BuildInfo.h"
#include <windows.h>
#include <fstream>
#include <iomanip>
#include <mutex>
#include <string_view>

namespace AlterEgo::LifecycleLog {
// Sparse safe-context logging. No persistent stream, thread, exit callback
// or destructor. Never call from DllMain or any process-detach callback.
struct State {
    std::mutex mutex;
    std::filesystem::path path;
    std::string session;
};
inline Runtime::Slot<State> state;
inline void Mark(std::string_view message) noexcept {
    try{
        auto* s=state.Peek();
        if(!s)return;
        std::lock_guard<std::mutex> guard(s->mutex);
        if(s->path.empty())return;
        std::error_code ec;
        const auto size=std::filesystem::file_size(s->path,ec);
        if(!ec&&size>=256*1024){
            auto prior=s->path;prior+=".previous";
            std::filesystem::remove(prior,ec);
            ec.clear();
            std::filesystem::rename(s->path,prior,ec);
            if(ec)return; // bound disk use even if rotation fails
        }
        std::ofstream out(s->path,std::ios::app);
        if(!out)return;
        SYSTEMTIME utc{};GetSystemTime(&utc);
        out<<std::setfill('0')<<std::setw(4)<<utc.wYear<<'-'<<std::setw(2)<<utc.wMonth
           <<'-'<<std::setw(2)<<utc.wDay<<'T'<<std::setw(2)<<utc.wHour<<':'
           <<std::setw(2)<<utc.wMinute<<':'<<std::setw(2)<<utc.wSecond<<'.'
           <<std::setw(3)<<utc.wMilliseconds<<"Z "<<s->session<<' '<<message<<'\n';
        out.flush();
    }catch(...){} // diagnostics cannot compromise availability
}
inline void Begin(const std::string& root) noexcept {
    try{
        auto& s=state.Get();
        s.path=Storage::Paths(root).LifecycleLog();
        std::error_code ec;std::filesystem::create_directories(s.path.parent_path(),ec);
        FILETIME now{};GetSystemTimeAsFileTime(&now);
        ULARGE_INTEGER id{};id.LowPart=now.dwLowDateTime;id.HighPart=now.dwHighDateTime;
        s.session="pid="+std::to_string(GetCurrentProcessId())+" session="+std::to_string(id.QuadPart);
        Mark(std::string("startup begin; version=")+BuildInfo::FileVersion()+" commit="+BuildInfo::Commit()+
             " run="+BuildInfo::RunId()+" attempt="+BuildInfo::RunAttempt());
    }catch(...){}
}
inline void End() noexcept {
    Mark("cooperative unload complete");
    state.Release(); // after all producers quiesce
}
} // namespace AlterEgo::LifecycleLog
