#pragma once
#ifdef AE_SEED_LIVE_HTTP
#include "../src/WikiSeed.h"
#include "../src/WikiReferenceQuery.h"
#include "../src/UntrustedInput.h"
#include <cstdlib>
#include <charconv>
#include <ctime>
#include <iostream>
#include "wiki_seed_retry.h"
#include <curl/curl.h>
#include <thread>
#include <functional>
namespace AlterEgo::WikiSeedHost {
inline constexpr size_t PageBytes=2*1024*1024;
struct Response {
    std::string body;
    int64_t observed=0,milliseconds=0;
    long status=0;
    bool stop=false,hardFailure=false,transportTransient=false,retryHeaderPresent=false;
    std::optional<uint64_t> retryAfter;
    unsigned consecutiveFailures=0;
    bool denied=false,sessionLimit=false,retryable=false;
};
// Only sanitized transport disposition crosses the authentication boundary.
class WikiAuthenticationSuspended : public std::runtime_error {
public:
    const long status;
    const uint64_t retryAfter;
    WikiAuthenticationSuspended(long status,uint64_t retryAfter):
        std::runtime_error("Transient Wiki authentication failure; no data requests admitted"),
        status(status),retryAfter(retryAfter){}
};
class PilotHttp {
    PublicSeed::SeedCancellation cancel_;
    CURL* handle_=nullptr;
    unsigned used_=0, budget_=9, authUsed_=0;
    bool authenticated_=false,resilient_=false;
    WikiRetryProgress retryProgress_;
    bool suspended_=false;
    std::function<void(unsigned)> checkpoint_;
    const std::chrono::steady_clock::time_point deadline_=std::chrono::steady_clock::now()+std::chrono::hours(5);
    std::chrono::steady_clock::time_point next_;
    static size_t Write(char* data,size_t size,size_t count,void* context) noexcept{
        auto& out=*static_cast<Response*>(context);
        if(size&&count>(PageBytes-out.body.size())/size){out.stop=out.hardFailure=true;return 0;}
        try{out.body.append(data,size*count);return size*count;}catch(...){out.stop=out.hardFailure=true;return 0;}
    }
    static size_t Header(char* data,size_t size,size_t count,void* context) noexcept{
        const auto length=size*count;
        constexpr std::string_view header="retry-after:";
        if(length>=header.size()&&std::equal(header.begin(),header.end(),data,
            [](char lower,unsigned char c){return lower==std::tolower(c);})){
            auto& out=*static_cast<Response*>(context);
            out.stop=true;
            const bool repeated=out.retryHeaderPresent;
            out.retryHeaderPresent=true;
            try{
                std::string_view value(data+header.size(),length-header.size());
                const auto first=value.find_first_not_of(" \t\r\n"),last=value.find_last_not_of(" \t\r\n");
                if(first==std::string_view::npos||repeated){out.retryAfter.reset();return length;}
                value=value.substr(first,last-first+1);
                uint64_t seconds=0;
                const auto parsed=std::from_chars(value.data(),value.data()+value.size(),seconds);
                if(parsed.ec==std::errc{}&&parsed.ptr==value.data()+value.size())out.retryAfter=seconds;
                else{
                    const auto date=curl_getdate(std::string(value).c_str(),nullptr);
                    const auto now=std::time(nullptr);
                    if(date>=0&&now>=0)out.retryAfter=date>now?static_cast<uint64_t>(date-now):0;
                }
            }catch(...){out.retryAfter.reset();}
        }
        return length;
    }
public:
    explicit PilotHttp(PublicSeed::SeedCancellation cancel,unsigned budget=9,bool resilient=false):
        cancel_(cancel),budget_(budget),resilient_(resilient){
        if(!(budget_==0&&resilient_)&&budget_!=6&&budget_!=9&&budget_!=80&&budget_!=101&&budget_!=130&&budget_!=399&&budget_!=400&&budget_!=401)throw std::runtime_error("Invalid Wiki request budget");
        if(curl_global_init(CURL_GLOBAL_DEFAULT)!=CURLE_OK)throw std::runtime_error("Cannot initialize Wiki HTTP");
        handle_=curl_easy_init();
        if(!handle_){curl_global_cleanup();throw std::runtime_error("Cannot allocate Wiki HTTP");}
    }
    ~PilotHttp(){curl_easy_cleanup(handle_);curl_global_cleanup();}
    PilotHttp(const PilotHttp&)=delete;
    PilotHttp& operator=(const PilotHttp&)=delete;
    unsigned AuthRequests() const noexcept{return authUsed_;}
    unsigned DataRequests() const noexcept{return used_;}
    bool BudgetRemaining() const noexcept{return budget_?used_<budget_:std::chrono::steady_clock::now()<deadline_;}
    void SetCheckpoint(std::function<void(unsigned)> checkpoint){checkpoint_=std::move(checkpoint);}
    void AcceptedPage() noexcept{retryProgress_.AcceptedPage();}
    void RejectedScope() noexcept{retryProgress_.DeferredScope();}
    void RestoreAcceptedHistory(bool accepted,unsigned failures=0) noexcept{retryProgress_.RestoreAcceptedHistory(accepted,failures);}
    void ResumeAfterScopeDeferral(){
        if(!suspended_||retryProgress_.Failures()!=WikiFailureLimit||!authenticated_)
            throw std::runtime_error("No exhausted authenticated collection scope");
        retryProgress_.DeferredScope();
        suspended_=false;
    }
private:
    Response Request(const std::string& fixedQuery,bool post=false,bool auth=false){
        using Clock=std::chrono::steady_clock;
        using namespace std::chrono_literals;
        if(auth&&authUsed_>=3)throw std::runtime_error("Wiki authentication request budget exhausted");
        if(!auth&&!BudgetRemaining()){Response out;out.sessionLimit=true;return out;}
        while(Clock::now()<next_){
            cancel_.Checkpoint();
            if(!auth&&checkpoint_)checkpoint_(0);
            if(!auth&&!BudgetRemaining()){Response out;out.sessionLimit=true;return out;}
            std::this_thread::sleep_for(50ms);
        }
        cancel_.Checkpoint();
        if(!auth&&checkpoint_)checkpoint_(0);
        if(!auth&&!BudgetRemaining()){Response out;out.sessionLimit=true;return out;}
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
            out.transportTransient=result==CURLE_OPERATION_TIMEDOUT||result==CURLE_COULDNT_CONNECT||
                result==CURLE_RECV_ERROR||result==CURLE_SEND_ERROR||result==CURLE_GOT_NOTHING||
                (auth&&result==CURLE_COULDNT_RESOLVE_HOST);
            if(!out.transportTransient)out.hardFailure=true;
        }
        out.stop=out.stop||out.status==401||out.status==403||out.status==429||out.status==503||
            (out.status>=300&&out.status<400);
        return out;
    }
    static void ClassifyApi(const Response& out,bool& temporary,bool& denied,bool& apiError){
        if(!out.body.empty()&&!out.hardFailure)try{
            const auto root=Untrusted::Parse(out.body,Untrusted::Wiki);
            const auto classify=[&](const Untrusted::Json& error){
                apiError=true;
                if(!error.is_object()||!error.contains("code")||!error.at("code").is_string()){denied=true;return;}
                const auto code=error.at("code").get<std::string>();
                const bool transientCode=code=="ratelimited"||code=="maxlag"||code=="readonly";
                const bool deniedCode=code=="permissiondenied"||code=="readapidenied"||code=="blocked"||
                    code=="autoblocked"||code=="assertuserfailed"||code=="assertbotfailed"||
                    code=="assertnameduserfailed"||code=="badtoken"||code=="notloggedin"||
                    code=="mustbeloggedin"||code=="accessdenied"||code=="captcha";
                // Unknown API error codes do not qualify as transient.
                temporary=temporary||transientCode;
                denied=denied||deniedCode||!transientCode;
            };
            if(root.is_object()&&root.contains("error"))classify(root.at("error"));
            if(root.is_object()&&root.contains("errors")){
                const auto& errors=root.at("errors");
                if(!errors.is_array()||errors.empty()){apiError=true;denied=true;}
                else for(const auto& error:errors)classify(error);
            }
        }catch(const std::exception&){/* individual source adapters validate body */}
    }
public:
    // Pure response admission, also exercised by the offline HTTP regression.
    static Untrusted::Json AuthJson(const Response& response){
        bool temporary=false,denied=false,apiError=false;
        ClassifyApi(response,temporary,denied,apiError);
        if(WikiAuthTransient(response.status,response.transportTransient,temporary,denied,
                response.hardFailure||(apiError&&!temporary),response.retryHeaderPresent,response.retryAfter))
            throw WikiAuthenticationSuspended(response.status,response.retryAfter.value_or(0));
        if(response.stop||response.status!=200)throw std::runtime_error("Wiki authentication HTTP or transport rejection");
        auto root=Untrusted::Parse(response.body,Untrusted::Wiki);
        if(!root.is_object()||root.contains("error")||root.contains("errors")||root.contains("warnings"))
            throw std::runtime_error("API rejection");
        return root;
    }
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
        }catch(const WikiAuthenticationSuspended&){
            cancel_.Checkpoint();throw;
        }catch(const std::exception&){
            cancel_.Checkpoint();throw std::runtime_error("Wiki bot authentication failed; no data requests admitted");
        }
    }
    Response operator()(const std::string& fixedQuery){
        const auto query=authenticated_?fixedQuery+"&assert=user":fixedQuery;
        if(!resilient_)return Request(query);
        using namespace std::chrono;
        if(suspended_||!BudgetRemaining())throw std::runtime_error("Wiki acquisition suspended or request budget exhausted");
        for(;;){
            auto out=Request(query);
            if(out.sessionLimit)return out;
            bool temporary=false,denied=false,apiError=false;
            ClassifyApi(out,temporary,denied,apiError);
            if(!out.stop&&out.status==200&&!apiError)return out;
            out.retryable=WikiTransient(out.status,out.transportTransient,temporary,denied,
                out.hardFailure||(apiError&&!temporary),out.retryHeaderPresent,out.retryAfter,
                authenticated_&&retryProgress_.AcceptedHistory());
            const auto decision=retryProgress_.Failure(out.status,out.transportTransient,temporary,denied,
                out.hardFailure||(apiError&&!temporary),out.retryHeaderPresent,out.retryAfter,authenticated_);
            out.consecutiveFailures=retryProgress_.Failures();out.denied=denied;
            out.hardFailure=out.hardFailure||(apiError&&!temporary);
            if(!decision.retry||!BudgetRemaining()){
                suspended_=true;out.stop=true;
                std::cerr<<"Wiki acquisition suspended; HTTP "<<out.status
                    <<"; consecutive failures "<<out.consecutiveFailures
                    <<"; retry-after seconds "<<out.retryAfter.value_or(0)
                    <<"; explicit API denial "<<out.denied<<"; response bytes "<<out.body.size()<<"\n";
                return out;
            }
            std::cerr<<"Wiki transient acquisition failure; HTTP "<<out.status
                <<"; consecutive failures "<<out.consecutiveFailures
                <<"; cooldown seconds "<<decision.seconds<<"; response bytes "<<out.body.size()<<"\n";
            next_=std::max(next_,steady_clock::now()+seconds(decision.seconds));
            if(checkpoint_&&out.consecutiveFailures==2)checkpoint_(2); // first 60-second cooldown only
            // Request waits interruptibly; no new authentication or alternate host.
        }
    }
};
}
#endif
