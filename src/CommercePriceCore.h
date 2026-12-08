#pragma once
#include "SkinSearchCore.h"
#include "HttpClient.h"
#include "UntrustedInput.h"
#include <limits>
#include <set>
#include <stdexcept>
namespace Skinventory {
// Used both before claiming IDs and after acquisition of the shared broker.
// Select from the input batch, never the initially empty output vector.
inline std::vector<uint32_t> SelectPriceRequests(const std::vector<uint32_t>& candidates,
    const std::unordered_map<uint32_t,PriceInfo>& cached,bool manual,int64_t now,int64_t ttl){
    std::vector<uint32_t> needed;needed.reserve(candidates.size());
    for(auto id:candidates){
        if(!id)continue;
        const auto it=cached.find(id);
        if(manual||it==cached.end()||it->second.fetched_at_unix<=0||
           it->second.fetched_at_unix>now||now-it->second.fetched_at_unix>=ttl)
            needed.push_back(id);
    }
    return needed;
}
inline int CommercePriceField(const nlohmann::json& j,const char* key){
    const auto& v=j.at(key);if(!v.is_number_integer())throw std::runtime_error("Invalid commerce integer");
    const auto n=v.get<int64_t>();
    if(n<0||n>std::numeric_limits<int>::max())throw std::runtime_error("Invalid commerce range");
    return static_cast<int>(n);
}
// 200 covers all requested IDs; 206 covers a strict nonempty subset;
// 404 must explicitly report invalid requested IDs. Fail closed otherwise.
inline std::unordered_map<uint32_t,PriceInfo> ParseCommercePrices(int status,const std::string& body,
        const std::vector<uint32_t>& ids,int64_t stamp){
    std::unordered_map<uint32_t,PriceInfo> out;
    if(ids.empty()||stamp<=0||(status!=200&&status!=206&&status!=404))return out;
    const std::unordered_set<uint32_t> expected(ids.begin(),ids.end());
    try{
        auto j=AlterEgo::Untrusted::Parse(body,AlterEgo::Untrusted::PublicApi);
        if(status==404){
            if(!j.is_object()||j.value("text",std::string())!="all ids provided are invalid")return {};
        }else{
            if(!j.is_array())return {};
            for(const auto& e:j){
                const auto& raw=e.at("id");if(!raw.is_number_integer())return {};
                const auto n=raw.get<int64_t>();if(n<=0||n>4294967295LL)return {};
                const auto id=static_cast<uint32_t>(n);if(!expected.count(id)||out.count(id))return {};
                PriceInfo p;p.item_id=id;p.tradeable=true;p.fetched_at_unix=stamp;
                p.buy_price=CommercePriceField(e.at("buys"),"unit_price");p.buy_quantity=CommercePriceField(e.at("buys"),"quantity");
                p.sell_price=CommercePriceField(e.at("sells"),"unit_price");p.sell_quantity=CommercePriceField(e.at("sells"),"quantity");
                out.emplace(id,p);
            }
        }
        if(status==200&&out.size()!=expected.size())return {};
        if(status==206&&(out.empty()||out.size()>=expected.size()))return {};
        if(status!=200)for(auto id:ids)if(!out.count(id)){PriceInfo p;p.item_id=id;p.fetched_at_unix=stamp;out.emplace(id,p);}
        return out;
    }catch(...){return {};}
}
// A missing result is not by itself a failed retrieval. Publication and
// network entry are independent; a local setup failure has no HTTP cooldown.
enum class PriceRetrievalOutcome { Neutral, Published, Failed };
// One concurrent aggregate epoch. Neutral or abandoned work cannot erase
// an unresolved earlier error; only fully qualified recovery can clear it.
struct PriceRefreshProgress {
    unsigned total=0,done=0,failed=0,qualified=0;
    bool retainedFailure=false;
    std::set<uint32_t> failedIds; // verified failure by exact price owner ID; neutral work never erases it
    void Begin(unsigned count,bool first){
        if(first)total=done=failed=qualified=0;
        total+=count;
    }
    void Batch(unsigned count,unsigned accepted,unsigned failures){
        done+=count;qualified+=accepted;failed+=failures;
    }
    void Finish(bool unexpectedFailure,bool last){
        if(unexpectedFailure)++failed;
        if(!last)return;
        if(failed)retainedFailure=true;
        else if(qualified==total)retainedFailure=false;
    }
};
inline PriceRetrievalOutcome ClassifyPriceRetrieval(const HttpResponse& response,bool qualified,bool saved){
    if(response.Neutral())return PriceRetrievalOutcome::Neutral;
    if(qualified&&saved)return PriceRetrievalOutcome::Published;
    return response.HasFailureEvidence()||qualified?PriceRetrievalOutcome::Failed:PriceRetrievalOutcome::Neutral;
}
// Publication is already qualified and persisted by the caller. Apply
// exactly the same per-ID outcome accounting in the worker and offline tests.
struct PriceBatchOutcome {
    std::vector<uint32_t> published,failed,neutral,cacheSatisfied;
    template<class Claim> void Release(Claim& claim,const HttpResponse& reply)const{
        claim.ReleaseIds(cacheSatisfied.begin(),cacheSatisfied.end(),true);
        if(reply.CompletedTransportAttempt())claim.MarkAttempted(failed.begin(),failed.end());
        claim.ReleaseIds(published.begin(),published.end(),true);
        claim.ReleaseIds(failed.begin(),failed.end());
        claim.ReleaseIds(neutral.begin(),neutral.end());
    }
};
inline PriceBatchOutcome ApplyPriceBatch(const std::vector<uint32_t>& batch,const std::vector<uint32_t>& needed,
    const HttpResponse& response,const std::unordered_map<uint32_t,PriceInfo>& rows,bool saved,
    std::unordered_map<uint32_t,PriceInfo>& cache,PriceRefreshProgress& progress){
    PriceBatchOutcome result;
    for(auto id:batch)if(std::find(needed.begin(),needed.end(),id)==needed.end())result.cacheSatisfied.push_back(id);
    for(auto id:needed){
        auto it=rows.find(id);
        switch(ClassifyPriceRetrieval(response,it!=rows.end(),saved)){
        case PriceRetrievalOutcome::Published:{
            auto prev=cache.find(id);
            if(prev==cache.end()||prev->second.fetched_at_unix<=it->second.fetched_at_unix)cache[id]=it->second;
            result.published.push_back(id);break;
        }
        case PriceRetrievalOutcome::Failed:result.failed.push_back(id);break;
        case PriceRetrievalOutcome::Neutral:result.neutral.push_back(id);break;
        }
    }
    for(auto id:result.failed)progress.failedIds.insert(id);
    for(auto id:result.published)progress.failedIds.erase(id);
    progress.Batch(static_cast<unsigned>(batch.size()),static_cast<unsigned>(result.cacheSatisfied.size()+result.published.size()),static_cast<unsigned>(result.failed.size()));
    return result;
}
// A verified skin quote is complete only after every mapped item is observed.
// SelectSkinPrice uses an engaged zero-stamp sentinel for no mapping, and
// nullopt for incomplete coverage. Nontradeable/no-listing quotes with a
// positive stamp are verified evidence, not missing prices.
enum class SkinQuoteCoverage { NoMapping, Missing, Stale, Current };
inline bool PriceClockFuture(const PriceInfo& price,int64_t now){
    return price.fetched_at_unix>now||price.newest_candidate_at_unix>now;
}
inline SkinQuoteCoverage ClassifySkinQuote(const std::optional<PriceInfo>& verified,int64_t now,int64_t ttl){
    if(!verified)return SkinQuoteCoverage::Missing;
    if(!verified->fetched_at_unix)return SkinQuoteCoverage::NoMapping;
    return PriceClockFuture(*verified,now)||now-verified->fetched_at_unix>=ttl?SkinQuoteCoverage::Stale:SkinQuoteCoverage::Current;
}
// Presentation only; do not use as a request-admission policy.
inline std::string DescribePriceStatus(const std::optional<PriceInfo>& price,bool pending,int64_t retryAt,int64_t now,int64_t ttl){
    if(pending)return "Queued or refreshing";
    if(retryAt>now)return "Refresh failed; retry in "+std::to_string((retryAt-now+59)/60)+"m";
    if(!price)return "Price not retrieved";
    if(PriceClockFuture(*price,now)||now-price->fetched_at_unix>=ttl)return "Price stale";
    return "Fresh; next eligible in "+std::to_string((ttl-(now-price->fetched_at_unix)+59)/60)+"m";
}
// Summary quote only; round each fee upward and reject overflow.
inline std::optional<int64_t> EstimateInstantSale(int64_t count,int buy){
    if(count<=0||buy<=0||count>std::numeric_limits<int64_t>::max()/buy)return std::nullopt;
    const int64_t gross=count*buy;
    const auto fee=[gross](int percent){return (gross/100)*percent+((gross%100)*percent+99)/100;};
    return std::max<int64_t>(0,gross-fee(5)-fee(10));
}
// Exact observation and positive-side interpretation shared by quotes and
// acquisition projection. Pure cached evidence: no request or instance policy.
inline bool HasExactPriceObservation(const PriceInfo& p,uint32_t exactId){
    return exactId&&p.item_id==exactId&&p.fetched_at_unix>0;
}
struct MarketListing {
    uint32_t item=0;
    int64_t observed=0;
    std::optional<int64_t> buyFromTP,sellToTP;
    bool stale=false,future=false;
};
inline std::optional<MarketListing> ProjectMarketListing(const PriceInfo& p,uint32_t exactId,int64_t now,int64_t ttl){
    if(!HasExactPriceObservation(p,exactId)||!p.tradeable)return std::nullopt;
    MarketListing out;out.item=exactId;out.observed=p.fetched_at_unix;
    out.future=PriceClockFuture(p,now);
    out.stale=out.future||now-p.fetched_at_unix>=ttl;
    if(p.sell_quantity>0&&p.sell_price>0)out.buyFromTP=p.sell_price;
    if(p.buy_quantity>0&&p.buy_price>0)out.sellToTP=p.buy_price;
    return out;
}
inline std::string MarketQuoteAge(int64_t observed,int64_t now,int64_t ttl){
    if(observed<=0)return {};
    if(now<observed)return "Price age unknown (stale)";
    const auto minutes=(now-observed)/60;
    auto age=minutes==0?std::string("Updated just now"):minutes<60?"Updated "+std::to_string(minutes)+"m ago":
        "Updated "+std::to_string(minutes/60)+"h ago";
    if(now-observed>=ttl)age+=" (stale)";
    return age;
}
struct ItemMarketQuote {
    std::optional<int64_t> buyFromTP,sellToTP,netInstantSale;
    std::string age;
};
inline std::optional<ItemMarketQuote> ProjectItemMarketQuote(const PriceInfo& p,uint32_t exactId,int64_t now,int64_t ttl){
    const auto listing=ProjectMarketListing(p,exactId,now,ttl);
    if(!listing)return std::nullopt;
    ItemMarketQuote out;out.buyFromTP=listing->buyFromTP;out.sellToTP=listing->sellToTP;
    if(out.sellToTP)out.netInstantSale=EstimateInstantSale(1,static_cast<int>(*out.sellToTP));
    out.age=listing->future?"Price age unknown (stale)":MarketQuoteAge(listing->observed,now,ttl);
    return out;
}
}
