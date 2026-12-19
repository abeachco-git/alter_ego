#include "ArenaNetTransport.h"
#include "ArenaNetAdmission.h"
#include "RuntimeLifetime.h"
#include "ApiActivity.h"
#include "AutoRefreshPolicy.h"
#include "HttpSafety.h"
#include <chrono>
#include <mutex>
#include <thread>
#include <cstring>
#include <algorithm>
#include <cstdlib>
#include <optional>
#include <utility>

namespace AlterEgo::ArenaNet {
using Clock=std::chrono::steady_clock;
bool IsApiUrl(const std::string& url){return url.rfind(std::string(Origin)+"/v2/",0)==0;}
namespace {
Runtime::Slot<Admission> gate;
struct GateLease {~GateLease(){gate.Get().Release();}};
Clock::time_point next{}, rateLimit{};
struct Handle {
    HINTERNET value=nullptr;
    explicit Handle(HINTERNET h):value(h){}
    ~Handle(){if(value)InternetCloseHandle(value);}
    Handle(const Handle&)=delete;
    Handle& operator=(const Handle&)=delete;
};
}
size_t Waiting(){return gate.Get().Waiting();}
void ReleaseRuntimeAdmission(){gate.Release();}
Skinventory::HttpResponse Get(const std::string& path,const std::string& key,const std::string& extraHeaders,const Skinventory::HttpClient::Cancellation& cancelled){
    using D=Skinventory::HttpDisposition;
    const auto local=[](D outcome){return Skinventory::HttpResponse{0,{},false,outcome};};
    const auto stopped=[&] {return Background::Workers().Stopping()||(cancelled&&cancelled());};
    if(path.rfind("/v2/",0)!=0||path.find_first_of("\r\n\\#")!=std::string::npos||
       key.find_first_of("\r\n")!=std::string::npos)return local(D::SetupFailure);
    // Recheck the originating user action and dataset through queue and pacing.
    const auto allowed=[] {return AutoRefreshPolicy::Dispatch::Allowed(ApiActivity::CurrentReason()==ApiActivity::Reason::Manual);};
    if(stopped()||!allowed())return local(stopped()?D::Cancelled:D::Deferred);
    // Interactive/objective work overtakes background discovery before
    // admission; FIFO within priority and aging prevent starvation.
    const auto admission=gate.Get().AcquireDetailed([&]{return stopped()||!allowed();},std::chrono::seconds(120),
        ApiActivity::Priority(ApiActivity::CurrentReason()));
    if(admission!=AdmissionResult::Acquired){
        auto r=local(stopped()?D::Cancelled:D::Deferred);r.timedOut=admission==AdmissionResult::Expired;return r;
    }
    GateLease lease;
    if(!HttpSafety::WaitForPacing(std::max(next,rateLimit),[]{return Clock::now();},
        [&]{return stopped()||!allowed();},[]{return Background::Workers().WaitFor(std::chrono::milliseconds(25));}))
        return local(stopped()?D::Cancelled:D::Deferred);
    if(stopped()||!allowed())return local(stopped()?D::Cancelled:D::Deferred);
    if(!AutoRefreshPolicy::BeforeSend::Needed())return local(D::Deferred);
    next=Clock::now()+std::chrono::milliseconds(250);
    const auto deadline=HttpSafety::BeginRequest();
    Handle session(InternetOpenA("AlterEgo/1.0",key.empty()?INTERNET_OPEN_TYPE_PRECONFIG:INTERNET_OPEN_TYPE_DIRECT,nullptr,nullptr,0));
    if(!session.value||!HttpSafety::Ready(deadline))return local(stopped()?D::Cancelled:D::SetupFailure);
    HttpSafety::Configure(session.value);
    Handle connection(InternetConnectA(session.value,"api.guildwars2.com",INTERNET_DEFAULT_HTTPS_PORT,
                                      nullptr,nullptr,INTERNET_SERVICE_HTTP,0,0));
    if(!connection.value||!HttpSafety::Ready(deadline))return local(stopped()?D::Cancelled:D::SetupFailure);
    Handle request(HttpOpenRequestA(connection.value,"GET",path.c_str(),nullptr,nullptr,nullptr,
        INTERNET_FLAG_SECURE|INTERNET_FLAG_NO_AUTO_REDIRECT|INTERNET_FLAG_RELOAD|
        INTERNET_FLAG_NO_CACHE_WRITE|INTERNET_FLAG_NO_COOKIES|INTERNET_FLAG_NO_AUTH,0));
    if(!request.value||!HttpSafety::Ready(deadline))return local(stopped()?D::Cancelled:D::SetupFailure);
    std::string headers=extraHeaders;
    if(!key.empty())headers+="Authorization: Bearer "+key+"\r\n";
    Skinventory::HttpResponse result;
    std::optional<ApiActivity::Attempt> activity;
    if(!result.TryTransportEntry([&]{return !stopped()&&allowed()&&HttpSafety::Ready(deadline);},
        [&]{activity.emplace(ApiActivity::ApiEndpoint(path));})){
        if(!headers.empty())SecureZeroMemory(&headers[0],headers.size());
        if(stopped())return result.CancelledResult();
        if(!allowed())return local(D::Deferred);
        auto failure=local(D::SetupFailure);failure.timedOut=Clock::now()>=deadline;return failure;
    }
    const auto cancel=[&]{activity->Cancel();return result.CancelledResult();};
    const BOOL sent=HttpSendRequestA(request.value,headers.empty()?nullptr:headers.c_str(),
        static_cast<DWORD>(headers.size()),nullptr,0);
    const auto sendError=sent?0:GetLastError();
    if(!headers.empty())SecureZeroMemory(&headers[0],headers.size());
    if(!sent){
        if(stopped()||!allowed())return cancel();
        result.timedOut=Clock::now()>=deadline||sendError==ERROR_INTERNET_TIMEOUT;return result.Incomplete();
    }
    DWORD code=0,size=sizeof(code);
    if(!HttpQueryInfoA(request.value,HTTP_QUERY_STATUS_CODE|HTTP_QUERY_FLAG_NUMBER,&code,&size,nullptr)){
        if(stopped()||!allowed())return cancel();
        result.timedOut=Clock::now()>=deadline;return result.Incomplete();
    }
    activity->Status(static_cast<int>(code));
    if(code==429){
        char retry[64]{};size=sizeof(retry);unsigned long seconds=5;
        if(HttpQueryInfoA(request.value,HTTP_QUERY_RETRY_AFTER,retry,&size,nullptr)){
            char* end=nullptr;const auto n=std::strtoul(retry,&end,10);
            if(end!=retry&&*end=='\0')seconds=std::max(1UL,std::min(300UL,n));
        }
        rateLimit=Clock::now()+std::chrono::seconds(seconds);
    }
    result.status_code=static_cast<int>(code);
    if(stopped()||!allowed())return cancel();
    if(!HttpSafety::Ready(deadline)){result.timedOut=Clock::now()>=deadline;return result.Incomplete();}
    const bool complete=HttpSafety::ReadBody(request.value,[&](const char* data,DWORD count){result.body.append(data,count);},
        64u*1024u*1024u,deadline,&result.timedOut,cancelled);
    if(complete)activity->Complete();
    if(stopped()||!allowed())return cancel();
    return complete?std::move(result):result.Incomplete();
}
}
