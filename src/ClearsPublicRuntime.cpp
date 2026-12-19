#include "ClearsPublicRuntime.h"
#include "AchievementDefinitionOwner.h"
#include "BackgroundWorkers.h"
#include "RefreshEngine.h"
#include "HttpClient.h"
#include "UntrustedInput.h"
#include "WikiConsumerRuntime.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include "FractalScales.h"

namespace AlterEgo::ClearsPublicRuntime {
// Shared current 1–100 scale map also powers daily and next-reset tooltips.
static const char* FractalNameForScale(int scale) {
    return FractalScales::NameForScale(scale);
}

// Helper: strip fractal achievement name to short form
std::string ShortenFractalName(const std::string& name) {
    AlterEgo::WikiRotations::ReadScope rotation;
    // "Daily Recommended Fractal—Swampland" → "Swampland"
    auto pos = name.find("Fractal");
    if (pos != std::string::npos && pos + 7 < name.size()) {
        size_t start = pos + 7;
        while (start < name.size() && (name[start] == ' ' || (unsigned char)name[start] == 0xe2)) {
            if ((unsigned char)name[start] == 0xe2 && start + 2 < name.size())
                start += 3;
            else
                start++;
        }
        std::string tail = name.substr(start);
        // "Scale 31" → "Swampland (31)"
        if (tail.rfind("Scale ", 0) == 0) {
            int scale = atoi(tail.c_str() + 6);
            if (const char* mapName = FractalNameForScale(scale)) {
                char buf[96];
                snprintf(buf, sizeof(buf), "%s (%d)", mapName, scale);
                return std::string(buf);
            }
        }
        return tail;
    }
    // "Daily Tier 4 Swampland" → "Swampland"
    auto pos2 = name.find("Tier");
    if (pos2 != std::string::npos) {
        size_t afterTier = name.find(' ', pos2 + 5);
        if (afterTier != std::string::npos && afterTier + 1 < name.size())
            return name.substr(afterTier + 1);
    }
    return name;
}


namespace {
static constexpr uint32_t CAT_DAILY_FRACTALS = 88;
static constexpr uint32_t CAT_DAILY_BOUNTIES = 475;
static constexpr uint32_t CAT_WEEKLY_RAIDS = 477;
ClearsPublicEpoch::Cache g_ClearsPublicEpochs;
}
// Read public categories with HTTP status and schema/identity validation.
static std::vector<uint32_t> ReadCategoryIds(const std::string& url,uint32_t catId) {
    const auto response=Skinventory::HttpClient::GetEx(url,
        ClearsReset::NoCacheHeaders);
    if(response.status_code!=200 && response.status_code!=206)return {};
    try {
        return ClearsReset::CategoryIds(AlterEgo::Untrusted::Parse(response.body,AlterEgo::Untrusted::PublicApi),catId);
    } catch (...) {return {};}
}

static std::vector<uint32_t> FetchCategoryIds(uint32_t catId,int64_t requestToken,
                                            const ClearsPublicEpoch::Baselines& prior) {
    auto ids=ReadCategoryIds(ClearsReset::FreshCategoryUrl(catId,requestToken),catId);
    if(AlterEgo::AutoRefreshPolicy::BeforeSend::RetiredCurrent()||!ClearsPublicEpoch::Held(prior,ids))return ids;
    // Both original routes retain no-cache headers, exact category identity
    // and rollover fingerprint validation. Never accept unchanged prior IDs.
    AlterEgo::Background::Checkpoint();
    auto alternate=ReadCategoryIds(ClearsReset::AlternateCategoryUrl(catId,requestToken),catId);
    if(!ClearsPublicEpoch::Held(prior,alternate))return alternate;
    return ids.empty()?alternate:ids;
}

int64_t ClearPublicNow(){return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();}
ClearCategoryResult AcquireClearCategory(size_t category,int64_t epoch,
                                                  const std::vector<uint32_t>& prior,bool force){
    namespace P=ClearsPublicEpoch;
    namespace R=AlterEgo::RefreshEngine;
    namespace B=AlterEgo::Background;
    const uint32_t catId=category==0?CAT_DAILY_FRACTALS:category==1?CAT_DAILY_BOUNTIES:CAT_WEEKLY_RAIDS;
    const auto key="clears-public-category:"+std::to_string(epoch);
    const auto initial=g_ClearsPublicEpochs.GetCategory(category,epoch);
    const auto baseline=initial?initial->token:0;
    const auto reuse=[&]{
        return g_ClearsPublicEpochs.ReuseCategory(category,epoch,ClearPublicNow(),prior,force?baseline:0);
    };
    if(auto value=reuse())return {std::move(value),{}};
    // A single claim per category/epoch. Section-specific retry policy owns
    // failures; the shared metadata claim has no additional retry penalty.
    auto claim=R::ClaimIds(key,{catId});
    if(claim->ids.empty()){
        if(R::WaitForIds(key,{catId},[]{return B::Workers().Stopping();})){
            if(auto value=reuse())return {std::move(value),{}};
        }
        B::Checkpoint();
        return {{},"Shared category response unavailable or unverified"};
    }
    if(auto value=reuse())return {std::move(value),{}};
    B::Checkpoint();
    const auto started=ClearPublicNow();
    if(!P::InWindow(epoch,P::Period(category),started,started))return {{},"Reset window changed"};
    const auto baselines=g_ClearsPublicEpochs.DailyBaselines(category,epoch,prior);
    const auto token=ClearsReset::RequestToken();
    auto ids=FetchCategoryIds(catId,token,baselines);
    B::Checkpoint();
    if(P::Held(baselines,ids))return {{},ids.empty()?"Missing category response (both API routes checked)":"API returned prior IDs (both routes checked)"};
    P::Category value{epoch,started,token,std::move(ids),{}};
    if(!g_ClearsPublicEpochs.StoreCategory(category,value,prior,ClearPublicNow()))
        return {{},"Category response no longer verifies the reset window"};
    // The first live fetch may proceed without a previous fingerprint, as
    // before. It is not promoted to shared rollover proof on timestamp alone.
    return {g_ClearsPublicEpochs.GetCategory(category,epoch),{}};
}

std::vector<ClearEntry> FetchAchievementDetails(size_t section,const ClearsPublicEpoch::Category& category,
                                                       const std::vector<uint32_t>& ids,bool force) {
    namespace P=ClearsPublicEpoch;
    namespace R=AlterEgo::RefreshEngine;
    namespace B=AlterEgo::Background;
    const auto key="clears-public-section:"+std::to_string(category.epoch);
    const uint32_t sectionId=static_cast<uint32_t>(section+1);
    const auto initial=g_ClearsPublicEpochs.GetSection(section,category.epoch);
    const auto baseline=initial?initial->token:0;
    const auto project=[](const std::vector<P::Definition>& definitions){
        std::vector<ClearEntry> entries;
        for(const auto& def:definitions){
            ClearEntry entry;entry.id=def.id;entry.name=def.name;entry.max=def.max;
            entry.bitNames=def.bitNames;entries.push_back(std::move(entry));
        }
        return entries;
    };
    const auto reuse=[&]() -> std::optional<P::Section>{
        auto candidate=g_ClearsPublicEpochs.GetSection(section,category.epoch);
        if(!candidate||(force&&candidate->token<=baseline)||
           !P::SectionUsable(*candidate,section,category,ids,ClearPublicNow()))return {};
        return candidate;
    };
    if(auto value=reuse())return project(value->definitions);
    auto claim=R::ClaimIds(key,{sectionId});
    if(claim->ids.empty()){
        if(R::WaitForIds(key,{sectionId},[]{return B::Workers().Stopping();})){
            if(auto value=reuse())return project(value->definitions);
        }
        B::Checkpoint();return {};
    }
    if(auto value=reuse())return project(value->definitions);
    const auto started=ClearPublicNow();
    if(!P::InWindow(category.epoch,P::Period(section<2?section:2),started,started))return {};
    const auto token=ClearsReset::RequestToken();
    const auto definitions=AlterEgo::AchievementDefinitions::Acquire(ids,true,true);
    if(definitions.size()!=ids.size())return {};
    P::Section value{category.epoch,started,token,category.ids,ids,{}};
    for(const auto& def:definitions){
        P::Definition entry;entry.id=def->id;entry.name=def->name;entry.max=def->max_count;
        for(const auto& bit:def->bits)entry.bitNames.push_back(bit.text);
        value.definitions.push_back(std::move(entry));
    }
    B::Checkpoint();
    if(!g_ClearsPublicEpochs.StoreSection(section,value,category,ClearPublicNow()))return {};
    return project(value.definitions);
}


std::vector<ClearEntry> ResolveLiveDefinitions(const std::vector<uint32_t>& ids,bool allowFetch,bool manual){
    namespace D=AlterEgo::AchievementDefinitions;
    // The ordinary per-ID definition owner retrieves missing/stale metadata
    // asynchronously. Native capture must never join a public HTTP request.
    if(allowFetch)D::Request(ids,manual,true,manual?AlterEgo::ApiActivity::Reason::Manual:AlterEgo::ApiActivity::Reason::Objective);
    auto& owner=D::Owner();
    std::lock_guard<std::mutex> lock(owner.mutex);
    std::vector<ClearEntry> entries;
    for(auto id:ids){
        auto it=owner.records.find(id);
        if(it==owner.records.end()||!it->second.def)continue;
        const auto& def=*it->second.def;
        ClearEntry e;e.id=id;e.name=def.name;e.max=def.max_count;
        for(const auto& bit:def.bits)e.bitNames.push_back(bit.text);
        entries.push_back(std::move(e));
    }
    return entries;
}

void RememberDailyFingerprint(size_t category,int64_t epoch,const std::vector<uint32_t>& ids){g_ClearsPublicEpochs.RememberDailyFingerprint(category,epoch,ids);}
void Reset(){g_ClearsPublicEpochs.Reset();}
AlterEgo::WikiConsumers::Anchor RaidAnchor(){
    const auto now=ClearPublicNow(),epoch=now-now%86400;
    const auto category=g_ClearsPublicEpochs.GetCategory(1,epoch);
    const auto section=g_ClearsPublicEpochs.GetSection(1,epoch);
    if(!category||!section||!ClearsPublicEpoch::SectionUsable(*section,1,*category,category->ids,now)||
       !ClearsPublicEpoch::CategoryUsable(*category,1,epoch,now,{},true))return {};
    AlterEgo::WikiConsumers::Anchor anchor;anchor.observed=section->started;
    for(const auto& def:section->definitions)anchor.names.push_back(def.name);
    return anchor;
}

}
