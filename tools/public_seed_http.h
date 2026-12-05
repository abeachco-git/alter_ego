#pragma once
// Host-only transport. The DLL keeps its existing ArenaNet transport;
// the catalog engine sees only bounded parsed responses and request stamps.
#include "public_seed_runner.h"
#ifdef AE_SEED_LIVE_HTTP
#include <curl/curl.h>
#include <thread>
namespace AlterEgo::PublicSeed {
class SeedHttp {
    static constexpr size_t MaxResponse=16u*1024u*1024u;
    struct Response{std::string body,retryAfter;};
    static size_t Write(char* data,size_t size,size_t n,void* ctx) noexcept{
        auto& r=*static_cast<Response*>(ctx);
        if(size&&n>(MaxResponse-r.body.size())/size)return 0;
        try{r.body.append(data,size*n);return size*n;}catch(...){return 0;}
    }
    static size_t Header(char* data,size_t size,size_t n,void* ctx) noexcept{
        try{
            std::string line(data,size*n),prefix="retry-after:";
            if(line.size()>=prefix.size()){
                auto key=line.substr(0,prefix.size());for(auto& c:key)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                if(key==prefix){
                    auto value=line.substr(prefix.size());
                    const auto a=value.find_first_not_of(" \t\r\n"),b=value.find_last_not_of(" \t\r\n");
                    static_cast<Response*>(ctx)->retryAfter=a==std::string::npos?"invalid":value.substr(a,b-a+1);
                }
            }
            return size*n;
        }catch(...){return 0;}
    }
    CURL* handle_=nullptr;
    SeedCancellation cancel_;
public:
    explicit SeedHttp(const SeedCancellation& cancel={}):cancel_(cancel){
        if(curl_global_init(CURL_GLOBAL_DEFAULT)!=CURLE_OK)throw std::runtime_error("Cannot initialize seed HTTP");
        handle_=curl_easy_init();
        if(!handle_){curl_global_cleanup();throw std::runtime_error("Cannot allocate seed HTTP");}
    }
    ~SeedHttp(){curl_easy_cleanup(handle_);curl_global_cleanup();}
    SeedHttp(const SeedHttp&)=delete;SeedHttp& operator=(const SeedHttp&)=delete;
    SeedResponse operator()(const std::string& path){
        if(path.rfind("/v2/",0)!=0)throw std::runtime_error("Invalid seed endpoint");
        const auto url=std::string("https://api.guildwars2.com")+path;
        for(unsigned attempt=0;attempt<3;++attempt){
            cancel_.Checkpoint();
            Response response;
            curl_easy_reset(handle_);
            auto set=[&](CURLoption option,auto value){if(curl_easy_setopt(handle_,option,value)!=CURLE_OK)throw std::runtime_error("Cannot configure seed HTTP");};
            set(CURLOPT_URL,url.c_str());set(CURLOPT_PROXY,"");set(CURLOPT_FOLLOWLOCATION,0L);
            set(CURLOPT_NETRC,static_cast<long>(CURL_NETRC_IGNORED));set(CURLOPT_SSL_VERIFYPEER,1L);set(CURLOPT_SSL_VERIFYHOST,2L);
            set(CURLOPT_TIMEOUT,30L);set(CURLOPT_CONNECTTIMEOUT,15L);set(CURLOPT_NOSIGNAL,1L);
            set(CURLOPT_USERAGENT,"AlterEgo-PublicSeed/1.0");
            set(CURLOPT_WRITEFUNCTION,&Write);set(CURLOPT_WRITEDATA,&response);
            set(CURLOPT_HEADERFUNCTION,&Header);set(CURLOPT_HEADERDATA,&response);
            set(CURLOPT_NOPROGRESS,0L);
            set(CURLOPT_XFERINFOFUNCTION,+[](void* context,curl_off_t,curl_off_t,curl_off_t,curl_off_t) noexcept{
                const auto& cancel=*static_cast<const SeedCancellation*>(context);
                return cancel.cancelled&&cancel.cancelled(cancel.context)?1:0;
            });
            set(CURLOPT_XFERINFODATA,&cancel_);
            const auto stamp=Cache::ReferenceSnapshotTime();
            const auto code=curl_easy_perform(handle_);
            cancel_.Checkpoint();
            long status=0;curl_easy_getinfo(handle_,CURLINFO_RESPONSE_CODE,&status);
            if(code==CURLE_OK&&PublicSource::ResponseStatusForRequest(static_cast<int>(status),path)){
                auto body=Untrusted::Parse(response.body,Untrusted::PublicApi);
                std::this_thread::sleep_for(std::chrono::milliseconds(350));
                return {stamp,std::move(body)};
            }
            const bool transient=(code==CURLE_OK&&(status==429||status==500||status==502||status==503||status==504))||
                code==CURLE_OPERATION_TIMEDOUT||code==CURLE_COULDNT_CONNECT||code==CURLE_COULDNT_RESOLVE_HOST||
                code==CURLE_RECV_ERROR||code==CURLE_SEND_ERROR;
            if(!transient||attempt==2)throw std::runtime_error("Seed HTTP failure "+path+" status "+std::to_string(status)+": "+curl_easy_strerror(code));
            unsigned delay=2u<<attempt;
            if(!response.retryAfter.empty()){
                const auto& v=response.retryAfter;
                if(v.size()>2||!std::all_of(v.begin(),v.end(),[](char c){return c>='0'&&c<='9';})||std::stoul(v)>30)
                    throw std::runtime_error("Unsupported seed Retry-After");
                delay=std::max(delay,static_cast<unsigned>(std::stoul(v)));
            }
            std::cerr<<"Transient seed HTTP failure; retrying "<<path.substr(0,path.find('?'))<<"\n";
            std::this_thread::sleep_for(std::chrono::seconds(delay));
        }
        throw std::runtime_error("Seed HTTP exhausted");
    }
};
}
#endif
