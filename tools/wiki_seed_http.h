#pragma once
#ifdef AE_SEED_LIVE_HTTP
#include "../src/WikiSeed.h"
#include <curl/curl.h>
#include <thread>
namespace AlterEgo::WikiSeedHost {
inline constexpr size_t PageBytes=2*1024*1024;
struct Response {
    std::string body;
    int64_t observed=0,milliseconds=0;
    long status=0;
    bool stop=false;
};
class PilotHttp {
    PublicSeed::SeedCancellation cancel_;
    CURL* handle_=nullptr;
    unsigned used_=0, budget_=9;
    std::chrono::steady_clock::time_point next_;
    static size_t Write(char* data,size_t size,size_t count,void* context) noexcept{
        auto& out=*static_cast<Response*>(context);
        if(size&&count>(PageBytes-out.body.size())/size){out.stop=true;return 0;}
        try{out.body.append(data,size*count);return size*count;}catch(...){out.stop=true;return 0;}
    }
    static size_t Header(char* data,size_t size,size_t count,void* context) noexcept{
        const auto length=size*count;
        constexpr std::string_view header="retry-after:";
        if(length>=header.size()&&std::equal(header.begin(),header.end(),data,
            [](char lower,unsigned char c){return lower==std::tolower(c);}))
            static_cast<Response*>(context)->stop=true;
        return length;
    }
public:
    explicit PilotHttp(PublicSeed::SeedCancellation cancel,unsigned budget=9):cancel_(cancel),budget_(budget){
        if(budget_!=9&&budget_!=101&&budget_!=401)throw std::runtime_error("Invalid Wiki request budget");
        if(curl_global_init(CURL_GLOBAL_DEFAULT)!=CURLE_OK)throw std::runtime_error("Cannot initialize Wiki HTTP");
        handle_=curl_easy_init();
        if(!handle_){curl_global_cleanup();throw std::runtime_error("Cannot allocate Wiki HTTP");}
    }
    ~PilotHttp(){curl_easy_cleanup(handle_);curl_global_cleanup();}
    PilotHttp(const PilotHttp&)=delete;
    PilotHttp& operator=(const PilotHttp&)=delete;
    Response operator()(const std::string& fixedQuery){
        using Clock=std::chrono::steady_clock;
        using namespace std::chrono_literals;
        if(used_>=budget_)throw std::runtime_error("Wiki pilot request budget exhausted");
        while(Clock::now()<next_){cancel_.Checkpoint();std::this_thread::sleep_for(50ms);}
        cancel_.Checkpoint();
        const auto url=std::string("https://wiki.guildwars2.com/api.php?")+fixedQuery;
        Response out;
        curl_easy_reset(handle_);
        const auto set=[&](CURLoption option,auto value){
            if(curl_easy_setopt(handle_,option,value)!=CURLE_OK)throw std::runtime_error("Cannot configure Wiki HTTP");
        };
        set(CURLOPT_URL,url.c_str());set(CURLOPT_PROXY,"");set(CURLOPT_FOLLOWLOCATION,0L);
        set(CURLOPT_NETRC,static_cast<long>(CURL_NETRC_IGNORED));set(CURLOPT_SSL_VERIFYPEER,1L);set(CURLOPT_SSL_VERIFYHOST,2L);
        set(CURLOPT_TIMEOUT,20L);set(CURLOPT_CONNECTTIMEOUT,10L);set(CURLOPT_NOSIGNAL,1L);
        set(CURLOPT_USERAGENT,"AlterEgo-WikiSeed/1.0 (+https://github.com/abeachco-git/alter_ego)");
        set(CURLOPT_WRITEFUNCTION,&Write);set(CURLOPT_WRITEDATA,&out);
        set(CURLOPT_HEADERFUNCTION,&Header);set(CURLOPT_HEADERDATA,&out);
        set(CURLOPT_NOPROGRESS,0L);
        set(CURLOPT_XFERINFOFUNCTION,+[](void* context,curl_off_t,curl_off_t,curl_off_t,curl_off_t) noexcept{
            const auto& cancel=*static_cast<const PublicSeed::SeedCancellation*>(context);
            return cancel.cancelled&&cancel.cancelled(cancel.context)?1:0;
        });
        set(CURLOPT_XFERINFODATA,&cancel_);
        out.observed=WikiSeed::Now();
        const auto started=Clock::now();
        ++used_;
        const auto result=curl_easy_perform(handle_);
        next_=Clock::now()+2s;
        out.milliseconds=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-started).count();
        curl_easy_getinfo(handle_,CURLINFO_RESPONSE_CODE,&out.status);
        cancel_.Checkpoint();
        if(result!=CURLE_OK){
            std::cerr<<"Wiki pilot transport: "<<curl_easy_strerror(result)<<"\n";
            out.stop=true;
        }
        out.stop=out.stop||out.status==401||out.status==403||out.status==429||out.status==503||
            (out.status>=300&&out.status<400);
        return out;
    }
};
}
#endif
