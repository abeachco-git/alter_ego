#include "HttpSafety.h"
#include "ExternalResourceSafety.h"
#include "LiveDistribution.h"
#include "UntrustedInput.h"
#include "HttpClient.h"
#include "ArenaNetTransport.h"
#include "ArenaNetAdmission.h"
#include "RuntimeLifetime.h"
#include "ApiActivity.h"
#include "AutoRefreshPolicy.h"
#include <thread>
#include <chrono>

#include <windows.h>
#include <wininet.h>
#include <cstring>
#include <utility>
#include <optional>

namespace Skinventory {
    namespace {
    using Clock=std::chrono::steady_clock;
    AlterEgo::Runtime::Slot<AlterEgo::ArenaNet::Admission> wikiGate;
    Clock::time_point wikiNext{};
    // One shared admission gate for all runtime Wiki GETs and artwork. Hold
    // until the response completes; do not hold a domain or UI mutex here.
    bool PublicDownloadAllowed(const std::string& url){
        using namespace AlterEgo;
        return (!ApiActivity::WikiUrl(url)&&!ApiActivity::RenderUrl(url))||
            AutoRefreshPolicy::PublicNetworkAllowed(ApiActivity::CurrentReason()==ApiActivity::Reason::Manual);
    }
    struct WikiLease {
        bool wiki=false,acquired=false,paced=false;std::string url;
        AlterEgo::ArenaNet::AdmissionResult admission=AlterEgo::ArenaNet::AdmissionResult::Cancelled;
        HttpClient::Cancellation cancelled;
        bool Cancelled()const{return cancelled&&cancelled();}
        bool Stopped()const{return AlterEgo::Background::Workers().Stopping()||Cancelled()||!PublicDownloadAllowed(url);}
        explicit WikiLease(const std::string& source,const HttpClient::Cancellation& stop={})
            :wiki(AlterEgo::ApiActivity::WikiUrl(source)),url(source),cancelled(stop){
            if(!wiki||Stopped())return;
            admission=wikiGate.Get().AcquireDetailed([&]{return Stopped();},std::chrono::seconds(120),
                AlterEgo::ApiActivity::Priority(AlterEgo::ApiActivity::CurrentReason()));
            acquired=admission==AlterEgo::ArenaNet::AdmissionResult::Acquired;
            if(!acquired)return;
            paced=AlterEgo::HttpSafety::WaitForPacing(wikiNext,[]{return Clock::now();},
                [&]{return Stopped();},[]{return AlterEgo::Background::Workers().WaitFor(std::chrono::milliseconds(25));});
        }
        ~WikiLease(){if(acquired)wikiGate.Get().Release();}
        bool Ready()const{return !Stopped()&&(!wiki||(acquired&&paced&&Clock::now()>=wikiNext));}
        void Starting(){if(wiki)wikiNext=Clock::now()+std::chrono::seconds(1);}
        void Status(int status){if(wiki&&status==429)wikiNext=std::max(wikiNext,Clock::now()+std::chrono::seconds(60));}
    };
    AlterEgo::ApiActivity::Endpoint ArtworkEndpoint(const std::string& url){
        using namespace AlterEgo::ApiActivity;
        return RenderUrl(url)?Endpoint::RenderArtwork:WikiEndpoint(url);
    }
    bool TrackedArtwork(const std::string& url){return AlterEgo::ApiActivity::RenderUrl(url)||AlterEgo::ApiActivity::WikiUrl(url);}
    int StatusCode(HINTERNET h){DWORD code=0,size=sizeof(code);HttpQueryInfoA(h,HTTP_QUERY_STATUS_CODE|HTTP_QUERY_FLAG_NUMBER,&code,&size,nullptr);return static_cast<int>(code);}
    }
    namespace {
    namespace R=AlterEgo::ExternalResource;
    namespace L=AlterEgo::Live::Distribution;
    std::size_t LimitFor(const std::string& url) {
        if(R::ArtworkUrl(url))return R::ArtworkBytes;
        if(R::Classify(url)==R::Origin::Wiki)return AlterEgo::Untrusted::Wiki.bytes;
        if(R::Classify(url)==R::Origin::SnowCrows||R::Classify(url)==R::Origin::MetaBattle)return 3u*1024u*1024u;
        return 64u*1024u*1024u;
    }
    HINTERNET OpenChecked(HINTERNET session,const std::string& initial,const char* headers,DWORD headerSize,DWORD flags,AlterEgo::HttpSafety::Deadline deadline,HttpResponse& response,
                         const HttpClient::Cancellation& cancelled,const std::function<void()>& enter,bool liveAsset) {
        const auto stopped=[&]{return AlterEgo::Background::Workers().Stopping()||(cancelled&&cancelled());};
        if(!AlterEgo::HttpSafety::CheckRequestReady(response,stopped(),PublicDownloadAllowed(initial),
            Clock::now()>=deadline,liveAsset?L::Limit(initial)!=0:R::Classify(initial)!=R::Origin::Unknown))return nullptr;
        auto url=initial;
        for(unsigned hop=0;hop<=4;++hop){
            const auto ready=[&]{return AlterEgo::HttpSafety::CheckRequestReady(response,stopped(),
                PublicDownloadAllowed(url),Clock::now()>=deadline);};
            if(!response.TryTransportEntry(ready,enter))return nullptr;
            AlterEgo::HttpSafety::Handle h(InternetOpenUrlA(session,url.c_str(),headers,headerSize,flags|INTERNET_FLAG_NO_AUTO_REDIRECT,0));
            if(!h){
                const auto error=GetLastError();
                response.timedOut=error==ERROR_INTERNET_TIMEOUT||Clock::now()>=deadline;
                if(liveAsset)response.networkUnavailable=error==ERROR_INTERNET_TIMEOUT||
                    error==ERROR_INTERNET_CANNOT_CONNECT||error==ERROR_INTERNET_NAME_NOT_RESOLVED||
                    error==ERROR_INTERNET_DISCONNECTED||error==ERROR_INTERNET_CONNECTION_ABORTED||
                    error==ERROR_INTERNET_CONNECTION_RESET;
                return nullptr;
            }
            const int status=StatusCode(h);
            // Keep final HTTP status/rate-limit evidence even if cancellation
            // arrived during the synchronous network call.
            if(status!=301&&status!=302&&status!=303&&status!=307&&status!=308){response.status_code=status;return h.Release();}
            if(!ready())return nullptr;
            char location[16385]{};DWORD count=sizeof(location);
            const bool got=HttpQueryInfoA(h,HTTP_QUERY_LOCATION,location,&count,nullptr)!=FALSE;
            if(!got||!count||count>=sizeof(location)||hop==4)return nullptr;
            std::string_view raw(location,count);
            if(raw.find('\0')!=std::string_view::npos)return nullptr;
            for(unsigned char c:raw)if(c<=32||c==127||c=='\\')return nullptr;
            char combined[16385]{};DWORD length=sizeof(combined);
            if(!InternetCombineUrlA(url.c_str(),location,combined,&length,0))return nullptr;
            std::string next(combined);
            if(liveAsset?!L::Redirect(url,next):!R::SafeRedirect(url,next,headers!=nullptr))return nullptr;
            url=std::move(next);
        }
        return nullptr;
    }
    }
    std::size_t HttpClient::WikiWaiting(){return wikiGate.Get().Waiting();}
    void HttpClient::ReleaseRuntimeAdmission(){wikiGate.Release();}

    namespace {
    // All unkeyed GET callers share admission, network entry, status and body
    // handling. Artwork publication and caller-specific qualification remain
    // outside this transport boundary.
    HttpResponse GetUnkeyed(const std::string& url,const std::string* headers=nullptr,
                            const HttpClient::Cancellation& cancelled={},bool* responseOpened=nullptr,bool liveAsset=false) {
        using namespace AlterEgo;
        HttpResponse result;
        const auto limit=liveAsset?L::Limit(url):LimitFor(url);
        if(liveAsset&&(!limit||headers||!cancelled)){result.disposition=HttpDisposition::SetupFailure;return result;}
        const auto stopped=[&]{return Background::Workers().Stopping()||(cancelled&&cancelled());};
        if(stopped())return result.CancelledResult();
        WikiLease wiki(url,cancelled);
        if(!wiki.Ready()){
            if(stopped())return result.CancelledResult();
            result.disposition=HttpDisposition::Deferred;
            result.timedOut=wiki.admission==ArenaNet::AdmissionResult::Expired;
            return result;
        }
        const auto deadline=HttpSafety::BeginRequest();
        HttpSafety::Handle session(InternetOpenA("Skinventory/1.0",INTERNET_OPEN_TYPE_PRECONFIG,nullptr,nullptr,0));
        const auto openError=session?0:GetLastError();
        if(!HttpSafety::CheckRequestReady(result,stopped(),PublicDownloadAllowed(url),
            Clock::now()>=deadline,!!session)){
            if(result.disposition==HttpDisposition::SetupFailure&&openError==ERROR_INTERNET_TIMEOUT)result.timedOut=true;
            return result.Incomplete();
        }
        HttpSafety::Configure(session);
        const DWORD flags=INTERNET_FLAG_RELOAD|INTERNET_FLAG_NO_CACHE_WRITE|INTERNET_FLAG_SECURE|
            (liveAsset?(INTERNET_FLAG_NO_COOKIES|INTERNET_FLAG_NO_AUTH|INTERNET_FLAG_NO_UI):0);
        std::optional<ApiActivity::Attempt> activity;
        const auto enter=[&]{wiki.Starting();activity.emplace(ArtworkEndpoint(url),TrackedArtwork(url));};
        HttpSafety::Handle response(OpenChecked(session,url,headers?headers->c_str():nullptr,
            headers?static_cast<DWORD>(headers->size()):0,flags,deadline,result,cancelled,enter,liveAsset));
        const auto cancel=[&]{
            if(activity)activity->Cancel();
            return result.CancelledResult();
        };
        if(!response){
            // Do not reclassify a known pre-entry or neutral rejection from
            // a second observation of mutable policy/stop state.
            if(!result.Neutral()&&result.disposition!=HttpDisposition::SetupFailure)
                HttpSafety::CheckRequestReady(result,stopped(),PublicDownloadAllowed(url),Clock::now()>=deadline);
            if(result.Neutral()&&activity)activity->Cancel();
            return result.Incomplete();
        }
        activity->Status(result.status_code);wiki.Status(result.status_code);
        if(stopped())return cancel();
        if(!HttpSafety::Ready(deadline)){result.timedOut=Clock::now()>=deadline;return result.Incomplete();}
        if(responseOpened)*responseOpened=true;
        const bool complete=HttpSafety::ReadBody(response,[&](const char* data,DWORD count){
            result.body.append(data,count);
        },limit,deadline,&result.timedOut,cancelled);
        if(complete)activity->Complete();
        if(stopped())return cancel();
        return complete?std::move(result):result.Incomplete();
    }
    }
    std::string HttpClient::Get(const std::string& url) {
        auto result=GetEx(url);
        return result.status_code>=200&&result.status_code<300?std::move(result.body):std::string{};
    }
    HttpResponse HttpClient::GetEx(const std::string& url) {
        if(AlterEgo::ArenaNet::IsApiUrl(url))return AlterEgo::ArenaNet::Get(url.substr(std::strlen(AlterEgo::ArenaNet::Origin)));
        return GetUnkeyed(url);
    }
    HttpResponse HttpClient::GetWikiEx(const std::string& url,const Cancellation& cancelled) {
        if(R::Classify(url)!=R::Origin::Wiki||!cancelled)return {};
        return GetUnkeyed(url,nullptr,cancelled);
    }
    HttpResponse HttpClient::GetLiveAsset(const std::string& url,const Cancellation& cancelled) {
        return GetUnkeyed(url,nullptr,cancelled,nullptr,true);
    }
    HttpResponse HttpClient::GetEx(const std::string& url,const std::string& headers) {
        if(AlterEgo::ArenaNet::IsApiUrl(url))return AlterEgo::ArenaNet::Get(url.substr(std::strlen(AlterEgo::ArenaNet::Origin)),{},headers);
        return GetUnkeyed(url,&headers);
    }

    HttpResponse HttpClient::PostJson(const std::string& url, const std::string& jsonBody, const std::string& headers) {
        HttpResponse result;
        if (R::Classify(url)==R::Origin::Unknown || AlterEgo::Background::Workers().Stopping()) return {};
        const auto deadline=AlterEgo::HttpSafety::BeginRequest();
        AlterEgo::HttpSafety::Handle hInternet(InternetOpenA("Skinventory/1.0",
            INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0));
        if (!hInternet) return result;
        AlterEgo::HttpSafety::Configure(hInternet);

        // Parse URL components
        URL_COMPONENTSA uc = {};
        uc.dwStructSize = sizeof(uc);
        char host[256] = {}, path[2048] = {};
        uc.lpszHostName = host; uc.dwHostNameLength = sizeof(host);
        uc.lpszUrlPath = path; uc.dwUrlPathLength = sizeof(path);
        if (!InternetCrackUrlA(url.c_str(), 0, 0, &uc)) {
            return result;
        }

        DWORD flags = INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE |
                      INTERNET_FLAG_NO_AUTO_REDIRECT;
        if (uc.nScheme == INTERNET_SCHEME_HTTPS)
            flags |= INTERNET_FLAG_SECURE;

        AlterEgo::HttpSafety::Handle hConnect(InternetConnectA(hInternet, host, uc.nPort,
            NULL, NULL, INTERNET_SERVICE_HTTP, 0, 0));
        if (!hConnect || !AlterEgo::HttpSafety::Ready(deadline)) {
            return result;
        }

        AlterEgo::HttpSafety::Handle hRequest(HttpOpenRequestA(hConnect, "POST", path, NULL, NULL, NULL, flags, 0));
        if (!hRequest || !AlterEgo::HttpSafety::Ready(deadline)) {
            return result;
        }

        std::string allHeaders = "Content-Type: application/json\r\n" + headers;
        BOOL sent = HttpSendRequestA(hRequest,
            allHeaders.c_str(), (DWORD)allHeaders.size(),
            (LPVOID)jsonBody.c_str(), (DWORD)jsonBody.size());
        if (!sent || !AlterEgo::HttpSafety::Ready(deadline)) {
            return result;
        }

        result.status_code=StatusCode(hRequest);

        const bool complete = AlterEgo::HttpSafety::ReadBody(hRequest, [&](const char* data, DWORD count) { result.body.append(data, count); },LimitFor(url),deadline);

        return complete ? result : HttpResponse{};
    }

    HttpResponse HttpClient::GetArtworkEx(const std::string& url,const Cancellation& cancelled){
        if(!R::ArtworkUrl(url))return {};
        return GetUnkeyed(url,nullptr,cancelled);
    }
    HttpClient::ArtworkOutcome HttpClient::DownloadArtwork(const std::string& url,const std::string& filePath,
                                                          const Cancellation& cancelled){
        using O=ArtworkOutcome;
        const auto stopped=[&]{return AlterEgo::Background::Workers().Stopping()||(cancelled&&cancelled());};
        if(stopped())return O::Neutral;
        if(!R::ArtworkUrl(url))return O::LocalFailure;
        bool responseOpened=false,remoteFailure=false;
        auto response=GetUnkeyed(url,nullptr,cancelled,&responseOpened);
        if(stopped()||response.Neutral())return O::Neutral;
        if(!responseOpened)return O::LocalFailure;
        const bool published=R::PublishArtwork(response.status_code,response.body,filePath,&remoteFailure,stopped,
            [](const std::string& from,const std::string& to){
                return MoveFileExA(from.c_str(),to.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=FALSE;
            },[](const std::string& path){DeleteFileA(path.c_str());});
        if(published)return O::Published;
        if(stopped())return O::Neutral;
        return remoteFailure?O::RemoteFailure:O::LocalFailure;
    }
    bool HttpClient::DownloadToFile(const std::string& url,const std::string& filePath,bool* remoteFailure){
        if(remoteFailure)*remoteFailure=false;
        const auto outcome=DownloadArtwork(url,filePath,{});
        if(remoteFailure)*remoteFailure=outcome==ArtworkOutcome::RemoteFailure;
        return outcome==ArtworkOutcome::Published;
    }

}
