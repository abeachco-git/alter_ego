#include "HttpSafety.h"
#include "ExternalResourceSafety.h"
#include "UntrustedInput.h"
#include "HttpClient.h"
#include "ArenaNetTransport.h"
#include "ArenaNetAdmission.h"
#include "ApiActivity.h"
#include "AutoRefreshPolicy.h"
#include <thread>
#include <chrono>

#include <windows.h>
#include <wininet.h>
#include <fstream>
#include <cstring>
#include <utility>
#include <vector>
#include <optional>

namespace Skinventory {
    namespace {
    using Clock=std::chrono::steady_clock;
    AlterEgo::ArenaNet::Admission wikiGate;
    Clock::time_point wikiNext{};
    // One shared admission gate for all runtime Wiki GETs and artwork. Hold
    // until the response completes; do not hold a domain or UI mutex here.
    bool PublicDownloadAllowed(const std::string& url){
        using namespace AlterEgo;
        return (!ApiActivity::WikiUrl(url)&&!ApiActivity::RenderUrl(url))||
            AutoRefreshPolicy::PublicNetworkAllowed(ApiActivity::CurrentReason()==ApiActivity::Reason::Manual);
    }
    struct WikiLease {
        bool wiki=false,acquired=false;std::string url;
        HttpClient::Cancellation cancelled;
        bool Cancelled()const{return cancelled&&cancelled();}
        bool Stopped()const{return AlterEgo::Background::Workers().Stopping()||Cancelled()||!PublicDownloadAllowed(url);}
        explicit WikiLease(const std::string& source,const HttpClient::Cancellation& stop={})
            :wiki(AlterEgo::ApiActivity::WikiUrl(source)),url(source),cancelled(stop){
            if(!wiki||Stopped())return;
            acquired=wikiGate.Acquire([&]{return Stopped();},std::chrono::seconds(120),
                AlterEgo::ApiActivity::Priority(AlterEgo::ApiActivity::CurrentReason()));
            if(!acquired)return;
            while(Clock::now()<wikiNext&&!AlterEgo::Background::Workers().Stopping()&&!Cancelled())
                if(!AlterEgo::Background::Workers().WaitFor(std::chrono::milliseconds(25)))break;
        }
        ~WikiLease(){if(acquired)wikiGate.Release();}
        bool Ready()const{return !Stopped()&&(!wiki||acquired);}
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
    std::size_t LimitFor(const std::string& url) {
        if(R::ArtworkUrl(url))return R::ArtworkBytes;
        if(R::Classify(url)==R::Origin::Wiki)return AlterEgo::Untrusted::Wiki.bytes;
        if(R::Classify(url)==R::Origin::SnowCrows||R::Classify(url)==R::Origin::MetaBattle)return 3u*1024u*1024u;
        return 64u*1024u*1024u;
    }
    HINTERNET OpenChecked(HINTERNET session,const std::string& initial,const char* headers,DWORD headerSize,DWORD flags,AlterEgo::HttpSafety::Deadline deadline,HttpResponse* response=nullptr,
                         const HttpClient::Cancellation& cancelled={},const std::function<void()>& enter={}) {
        if(R::Classify(initial)==R::Origin::Unknown)return nullptr;
        auto url=initial;
        for(unsigned hop=0;hop<=4;++hop){
            if(!AlterEgo::HttpSafety::Ready(deadline)||!PublicDownloadAllowed(url)||(cancelled&&cancelled()))return nullptr;
            // Invoke entry bookkeeping only for the first actual network hop.
            if(enter&&response&&!response->attempted)enter();
            if(response)response->MarkTransportEntry();
            AlterEgo::HttpSafety::Handle h(InternetOpenUrlA(session,url.c_str(),headers,headerSize,flags|INTERNET_FLAG_NO_AUTO_REDIRECT,0));
            if(!h||!AlterEgo::HttpSafety::Ready(deadline))return nullptr;
            const int status=StatusCode(h);
            if(status!=301&&status!=302&&status!=303&&status!=307&&status!=308)return h.Release();
            char location[16385]{};DWORD count=sizeof(location);
            const bool got=HttpQueryInfoA(h,HTTP_QUERY_LOCATION,location,&count,nullptr)!=FALSE;
            if(!got||!count||count>=sizeof(location)||hop==4)return nullptr;
            std::string_view raw(location,count);
            if(raw.find('\0')!=std::string_view::npos)return nullptr;
            for(unsigned char c:raw)if(c<=32||c==127||c=='\\')return nullptr;
            char combined[16385]{};DWORD length=sizeof(combined);
            if(!InternetCombineUrlA(url.c_str(),location,combined,&length,0))return nullptr;
            std::string next(combined);
            if(!R::SafeRedirect(url,next))return nullptr;
            // Never forward custom headers to a changed host.
            if(headers&&url.substr(0,url.find('/',8))!=next.substr(0,next.find('/',8)))return nullptr;
            url=std::move(next);
        }
        return nullptr;
    }
    }
    std::size_t HttpClient::WikiWaiting(){return wikiGate.Waiting();}

    std::string HttpClient::Get(const std::string& url) {
        if (AlterEgo::ArenaNet::IsApiUrl(url)) {
            auto r=AlterEgo::ArenaNet::Get(url.substr(std::strlen(AlterEgo::ArenaNet::Origin)));
            return r.status_code>=200&&r.status_code<300?std::move(r.body):std::string{};
        }
        if (AlterEgo::Background::Workers().Stopping()) return {};
        WikiLease wiki(url);
        if(!wiki.Ready())return {};
        const auto deadline=AlterEgo::HttpSafety::BeginRequest();
        AlterEgo::HttpSafety::Handle hInternet(InternetOpenA("Skinventory/1.0",
            INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0));
        if (!hInternet) return "";
        AlterEgo::HttpSafety::Configure(hInternet);

        DWORD flags = INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE |
                      INTERNET_FLAG_SECURE;

        if (!AlterEgo::HttpSafety::Ready(deadline)) {
            return {};
        }
        wiki.Starting();
        AlterEgo::ApiActivity::Attempt activity(ArtworkEndpoint(url),TrackedArtwork(url));
        AlterEgo::HttpSafety::Handle hUrl(OpenChecked(hInternet, url, NULL, 0, flags,deadline));
        if (!hUrl || !AlterEgo::HttpSafety::Ready(deadline)) {
            return "";
        }

        const int status=StatusCode(hUrl);
        activity.Status(status);wiki.Status(status);
        std::string result;
        const bool complete = AlterEgo::HttpSafety::ReadBody(hUrl, [&](const char* data, DWORD count) { result.append(data, count); },LimitFor(url),deadline);

        if(complete)activity.Complete();
        return complete && status>=200 && status<300 ? result : std::string{};
    }

    namespace {
    HttpResponse GetUnkeyed(const std::string& url,const HttpClient::Cancellation& cancelled={}) {
        HttpResponse result;
        if (AlterEgo::Background::Workers().Stopping()) return {};
        WikiLease wiki(url,cancelled);
        if(!wiki.Ready())return {};
        const auto deadline=AlterEgo::HttpSafety::BeginRequest();
        AlterEgo::HttpSafety::Handle hInternet(InternetOpenA("Skinventory/1.0",
            INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0));
        if (!hInternet) return result;
        AlterEgo::HttpSafety::Configure(hInternet);

        DWORD flags = INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE |
                      INTERNET_FLAG_SECURE;

        if (!AlterEgo::HttpSafety::Ready(deadline)) {
            return {};
        }
        // Legacy callers retain their existing accounting. A visit-scoped
        // request must not reserve pacing or count an API attempt before
        // the last authorization check at network entry.
        std::optional<AlterEgo::ApiActivity::Attempt> activity;
        const auto enter=[&]{wiki.Starting();activity.emplace(ArtworkEndpoint(url),TrackedArtwork(url));};
        if(!cancelled)enter();
        else if(!wiki.Ready())return result;
        AlterEgo::HttpSafety::Handle hUrl(OpenChecked(hInternet, url, NULL, 0, flags,deadline,&result,
            cancelled,cancelled?std::function<void()>(enter):std::function<void()>{}));
        if (!hUrl || !AlterEgo::HttpSafety::Ready(deadline)) {
            return result;
        }

        DWORD statusCode = 0;
        DWORD statusSize = sizeof(statusCode);
        HttpQueryInfoA(hUrl, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER,
                       &statusCode, &statusSize, NULL);
        result.status_code = (int)statusCode;
        activity->Status(result.status_code);wiki.Status(result.status_code);

        const bool complete = AlterEgo::HttpSafety::ReadBody(hUrl, [&](const char* data, DWORD count) { result.body.append(data, count); },LimitFor(url),deadline);

        if(complete)activity->Complete();
        return complete ? result : result.Incomplete();
    }

    }
    HttpResponse HttpClient::GetEx(const std::string& url) {
        if(AlterEgo::ArenaNet::IsApiUrl(url))return AlterEgo::ArenaNet::Get(url.substr(std::strlen(AlterEgo::ArenaNet::Origin)));
        return GetUnkeyed(url);
    }
    HttpResponse HttpClient::GetWikiEx(const std::string& url,const Cancellation& cancelled) {
        if(R::Classify(url)!=R::Origin::Wiki||!cancelled)return {};
        return GetUnkeyed(url,cancelled);
    }

    HttpResponse HttpClient::GetEx(const std::string& url, const std::string& headers) {
        if(AlterEgo::ArenaNet::IsApiUrl(url))return AlterEgo::ArenaNet::Get(url.substr(std::strlen(AlterEgo::ArenaNet::Origin)),{},headers);
        HttpResponse result;
        if (AlterEgo::Background::Workers().Stopping()) return {};
        WikiLease wiki(url);
        if(!wiki.Ready())return {};
        const auto deadline=AlterEgo::HttpSafety::BeginRequest();
        AlterEgo::HttpSafety::Handle hInternet(InternetOpenA("Skinventory/1.0",
            INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0));
        if (!hInternet) return result;
        AlterEgo::HttpSafety::Configure(hInternet);

        DWORD flags = INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE |
                      INTERNET_FLAG_SECURE;

        if (!AlterEgo::HttpSafety::Ready(deadline)) {
            return {};
        }
        wiki.Starting();
        AlterEgo::ApiActivity::Attempt activity(ArtworkEndpoint(url),TrackedArtwork(url));
        AlterEgo::HttpSafety::Handle hUrl(OpenChecked(hInternet, url, headers.c_str(), (DWORD)headers.size(), flags,deadline,&result));
        if (!hUrl || !AlterEgo::HttpSafety::Ready(deadline)) {
            return result;
        }

        DWORD statusCode = 0;
        DWORD statusSize = sizeof(statusCode);
        HttpQueryInfoA(hUrl, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER,
                       &statusCode, &statusSize, NULL);
        result.status_code = (int)statusCode;
        activity.Status(result.status_code);wiki.Status(result.status_code);

        const bool complete = AlterEgo::HttpSafety::ReadBody(hUrl, [&](const char* data, DWORD count) { result.body.append(data, count); },LimitFor(url),deadline);

        if(complete)activity.Complete();
        return complete ? result : result.Incomplete();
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

        DWORD statusCode = 0;
        DWORD statusSize = sizeof(statusCode);
        HttpQueryInfoA(hRequest, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER,
                       &statusCode, &statusSize, NULL);
        result.status_code = (int)statusCode;

        const bool complete = AlterEgo::HttpSafety::ReadBody(hRequest, [&](const char* data, DWORD count) { result.body.append(data, count); },LimitFor(url),deadline);

        return complete ? result : HttpResponse{};
    }

    bool HttpClient::DownloadToFile(const std::string& url, const std::string& filePath, bool* remoteFailure) {
        if(remoteFailure)*remoteFailure=false;
        if(!R::ArtworkUrl(url))return false;
        if (AlterEgo::Background::Workers().Stopping()) return {};
        WikiLease wiki(url);
        if(!wiki.Ready())return {};
        const auto deadline=AlterEgo::HttpSafety::BeginRequest();
        AlterEgo::HttpSafety::Handle hInternet(InternetOpenA("Skinventory/1.0",
            INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0));
        if (!hInternet) return false;
        AlterEgo::HttpSafety::Configure(hInternet);

        if (!AlterEgo::HttpSafety::Ready(deadline)) {
            return {};
        }
        wiki.Starting();
        AlterEgo::ApiActivity::Attempt activity(ArtworkEndpoint(url),TrackedArtwork(url));
        AlterEgo::HttpSafety::Handle hUrl(OpenChecked(hInternet, url, NULL, 0,
            INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_SECURE,deadline));
        if (!hUrl || !AlterEgo::HttpSafety::Ready(deadline)) {
            return false;
        }

        const int status=StatusCode(hUrl);
        activity.Status(status);wiki.Status(status);
        std::vector<char> buffer;
        const bool complete = AlterEgo::HttpSafety::ReadBody(hUrl, [&](const char* data, DWORD count) { buffer.insert(buffer.end(), data, data + count); },R::ArtworkBytes,deadline);

        if(complete)activity.Complete();

        if(AlterEgo::Background::Workers().Stopping())return false;
        if(!complete||status<200||status>=300||buffer.empty()||!R::ImageContainer(std::string_view(buffer.data(),buffer.size()))){
            if(remoteFailure)*remoteFailure=true;
            return false;
        }
        const auto temporary=filePath+".part";
        std::ofstream file(temporary, std::ios::binary|std::ios::trunc);
        if (!file.is_open()) return false;
        file.write(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        file.close();
        if(!file.good()||AlterEgo::Background::Workers().Stopping()||!MoveFileExA(temporary.c_str(),filePath.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){
            DeleteFileA(temporary.c_str());return false;
        }
        return true;
    }

}
