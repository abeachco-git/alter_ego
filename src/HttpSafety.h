#pragma once
#include "BackgroundWorkers.h"
#include "HttpClient.h"
#include <chrono>
#include <cstddef>
#include <algorithm>
#include <functional>
#ifdef _WIN32
#include <windows.h>
#include <wininet.h>
#endif

namespace AlterEgo::HttpSafety {
using Clock = std::chrono::steady_clock;
using Deadline = Clock::time_point;
// Cooperative overall budget begins after admission, not at the first read.
// Synchronous WinINet calls may still overrun it; only the owner closes handles.
inline Deadline BeginRequest() { return Clock::now()+std::chrono::seconds(60); }
inline bool Ready(Deadline deadline) {
    return !Background::Workers().Stopping() && Clock::now()<deadline;
}
// Preserve the reason a local request could not proceed independently of
// actual network entry. Queue expiry is handled by the owning admission gate.
inline bool CheckRequestReady(Skinventory::HttpResponse& response,bool stopped,
                              bool allowed,bool expired,bool setupReady=true){
    using D=Skinventory::HttpDisposition;
    if(stopped){response.disposition=D::Cancelled;response.timedOut=false;return false;}
    if(!allowed){response.disposition=D::Deferred;return false;}
    if(expired||!setupReady){
        if(!response.attempted)response.disposition=D::SetupFailure;
        response.timedOut=response.timedOut||expired;
        return false;
    }
    return true;
}
// The owning source determines its due clock and wait interval. A stop
// observed while pacing prevents subsequent network entry.
template<class Now,class Stop,class Wait>
bool WaitForPacing(Deadline due,Now now,Stop stop,Wait wait){
    while(now()<due){
        if(stop()||!wait())return false;
    }
    return !stop();
}
// Portable production read loop: check cancellation/deadline on both sides
// of each synchronous read, including EOF. Never publish a partial body.
template<class Ready,class Read,class Append>
bool ReadBodyChunks(Ready ready,Read read,Append append,std::size_t maxBody) {
    char buffer[8192];
    std::size_t total=0;
    while(ready()){
        std::size_t count=0;
        if(!read(buffer,sizeof(buffer),count)||!ready())return false;
        if(!count)return true;
        if(count>sizeof(buffer)||count>maxBody-total)return false;
        total+=count;append(buffer,count);
    }
    return false;
}
#ifdef _WIN32
class Handle {
    HINTERNET handle_;
public:
    explicit Handle(HINTERNET h) noexcept : handle_(h) {}
    ~Handle() { if(handle_) InternetCloseHandle(handle_); }
    Handle(const Handle&)=delete;
    Handle& operator=(const Handle&)=delete;
    operator HINTERNET() const noexcept { return handle_; }
    HINTERNET Release() noexcept { auto h=handle_;handle_=nullptr;return h; }
};
inline void Configure(HINTERNET session) {
    DWORD timeout = 12000;
    DWORD retries = 1;
    InternetSetOptionA(session, INTERNET_OPTION_CONNECT_RETRIES, &retries, sizeof(retries));
    InternetSetOptionA(session, INTERNET_OPTION_CONNECT_TIMEOUT, &timeout, sizeof(timeout));
    InternetSetOptionA(session, INTERNET_OPTION_SEND_TIMEOUT, &timeout, sizeof(timeout));
    InternetSetOptionA(session, INTERNET_OPTION_RECEIVE_TIMEOUT, &timeout, sizeof(timeout));
}
// Do not return a successful partial body after a read failure or shutdown.
template<class Append>
bool ReadBody(HINTERNET request, Append append, std::size_t maxBody=64u*1024u*1024u,
              Deadline overall=Deadline::max(),bool* timedOut=nullptr,
              const std::function<bool()>& cancelled={}) {
    const auto deadline=std::min(overall,Clock::now()+std::chrono::seconds(30));
    const auto ready=[&]{return Ready(deadline)&&!(cancelled&&cancelled());};
    DWORD error=0;
    const bool complete=ReadBodyChunks(ready,[&](char* buffer,std::size_t capacity,std::size_t& count){
        DWORD bytes=0;
        if(!InternetReadFile(request,buffer,static_cast<DWORD>(capacity),&bytes)){
            error=GetLastError();return false;
        }
        count=bytes;return true;
    },[&](const char* data,std::size_t count){append(data,static_cast<DWORD>(count));},maxBody);
    if(!complete&&timedOut)*timedOut=Clock::now()>=deadline||error==ERROR_INTERNET_TIMEOUT;
    return complete;
}
#endif
}
