#pragma once
#ifdef AE_SEED_LIVE_HTTP
#include "../src/WikiSeed.h"
#include "../src/WikiReferenceQuery.h"
#include "../src/UntrustedInput.h"
#include <cstdlib>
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
    unsigned used_=0, budget_=9, authUsed_=0;
    bool authenticated_=false;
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
        if(budget_!=6&&budget_!=9&&budget_!=80&&budget_!=101&&budget_!=130&&budget_!=399&&budget_!=400&&budget_!=401)throw std::runtime_error("Invalid Wiki request budget");
        if(curl_global_init(CURL_GLOBAL_DEFAULT)!=CURLE_OK)throw std::runtime_error("Cannot initialize Wiki HTTP");
        handle_=curl_easy_init();
        if(!handle_){curl_global_cleanup();throw std::runtime_error("Cannot allocate Wiki HTTP");}
    }
    ~PilotHttp(){curl_easy_cleanup(handle_);curl_global_cleanup();}
    PilotHttp(const PilotHttp&)=delete;
    PilotHttp& operator=(const PilotHttp&)=delete;
    unsigned AuthRequests() const noexcept{return authUsed_;}
private:
    Response Request(const std::string& fixedQuery,bool post=false,bool auth=false){
        using Clock=std::chrono::steady_clock;
        using namespace std::chrono_literals;
        if(auth?authUsed_>=3:used_>=budget_)throw std::runtime_error("Wiki request budget exhausted");
        while(Clock::now()<next_){cancel_.Checkpoint();std::this_thread::sleep_for(50ms);}
        cancel_.Checkpoint();
        const auto url=std::string("https://wiki.guildwars2.com/api.php")+(post?"":"?"+fixedQuery);
        Response out;
        curl_easy_reset(handle_);
        const auto set=[&](CURLoption option,auto value){
            if(curl_easy_setopt(handle_,option,value)!=CURLE_OK)throw std::runtime_error("Cannot configure Wiki HTTP");
        };
        set(CURLOPT_URL,url.c_str());set(CURLOPT_PROXY,"");set(CURLOPT_FOLLOWLOCATION,0L);
        // Reset retains the in-memory cookie store; never use a cookie file.
        if(auth||authenticated_)set(CURLOPT_COOKIEFILE,"");
        if(post){set(CURLOPT_POST,1L);set(CURLOPT_POSTFIELDS,fixedQuery.c_str());
            set(CURLOPT_POSTFIELDSIZE,static_cast<long>(fixedQuery.size()));}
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
        if(auth)++authUsed_;else ++used_;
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
    static Untrusted::Json AuthJson(const Response& response){
        if(response.stop||response.status!=200)throw std::runtime_error("Wiki authentication HTTP or transport rejection");
        auto root=Untrusted::Parse(response.body,Untrusted::Wiki);
        if(!root.is_object()||root.contains("error")||root.contains("errors")||root.contains("warnings"))
            throw std::runtime_error("API rejection");
        return root;
    }
public:
    void AuthenticateFromEnvironment(bool required=false){
        if(authenticated_||authUsed_)throw std::runtime_error("Wiki authentication already attempted");
        const auto* user=std::getenv("AE_WIKI_BOT_USERNAME");
        const auto* pass=std::getenv("AE_WIKI_BOT_PASSWORD");
        if(!required&&!user&&!pass)return;
        if(!user||!*user||!pass||!*pass||std::string_view(user).find('@')==std::string_view::npos)
            throw std::runtime_error("Wiki bot credentials missing or invalid format");
        try{
            const auto tokenResponse=Request("action=query&meta=tokens&type=login&format=json",false,true);
            std::cerr<<"Wiki login token HTTP "<<tokenResponse.status<<"\n";
            const auto token=AuthJson(tokenResponse).at("query").at("tokens").at("logintoken").get<std::string>();
            if(token.empty()||token.size()>4096)throw std::runtime_error("Invalid login token");
            const auto login=Request("action=login&format=json&lgname="+WikiReference::PercentEncode(user)+
                "&lgpassword="+WikiReference::PercentEncode(pass)+"&lgtoken="+WikiReference::PercentEncode(token),true,true);
            std::cerr<<"Wiki bot login HTTP "<<login.status<<"\n";
            if(AuthJson(login).at("login").at("result")!="Success")throw std::runtime_error("Login rejected");
            const auto identity=Request("action=query&assert=user&meta=userinfo&format=json",false,true);
            std::cerr<<"Wiki authenticated identity HTTP "<<identity.status<<"\n";
            const auto info=AuthJson(identity).at("query").at("userinfo");
            if(info.contains("anon")||!info.at("id").is_number_integer()||info.at("id").get<int64_t>()<=0)
                throw std::runtime_error("Anonymous session");
            authenticated_=true;
            std::cerr<<"Wiki authenticated API session verified; authentication requests "<<authUsed_<<"\n";
        }catch(const std::exception&){
            cancel_.Checkpoint();throw std::runtime_error("Wiki bot authentication failed; no data requests admitted");
        }
    }
    Response operator()(const std::string& fixedQuery){
        return Request(authenticated_?fixedQuery+"&assert=user":fixedQuery);
    }
};
}
#endif
