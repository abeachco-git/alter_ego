#pragma once
// Portable exact-coverage acquisition; transport, cancellation and clock are
// injected. No periodic scheduler, credentials or UI ownership.
#include "AdditionalCatalogCore.h"
#include "RefreshPrimitives.h"
#include <iterator>
namespace AlterEgo::AdditionalCatalog {
struct AcquisitionSpec {
    const char* dataset;
    const char* endpoint;
    int64_t interval;
    bool numericBatches;
    const char* version;
    bool liveQualified;
};
inline constexpr int64_t CatalogMonth=30*86400, CatalogWeek=7*86400, CatalogRetry=86400;
// A representative source sample is not full payload qualification.
// Explicitly qualify each entry after live evidence; manual does not bypass.
inline constexpr std::array<AcquisitionSpec,20> AcquisitionSpecs{{
    {"mount_types","mounts/types",CatalogMonth,false,"&v=2025-08-29T01:00:00.000Z",false},
    {"mount_skins","mounts/skins",CatalogMonth,false,"&v=2025-08-29T01:00:00.000Z",false},
    {"gliders","gliders",CatalogMonth,false,"",false},
    {"minis","minis",CatalogMonth,false,"",false},
    {"outfits","outfits",CatalogMonth,false,"",false},
    {"titles","titles",CatalogMonth,false,"",false},
    {"novelties","novelties",CatalogMonth,false,"",false},
    {"jadebots","jadebots",CatalogMonth,false,"",false},
    {"skiffs","skiffs",CatalogMonth,false,"",false},
    {"finishers","finishers",CatalogMonth,false,"",false},
    {"mailcarriers","mailcarriers",CatalogMonth,false,"",false},
    {"emotes","emotes",CatalogMonth,false,"",false},
    {"home_nodes","home/nodes",CatalogMonth,false,"",false},
    {"home_cats","home/cats",CatalogMonth,false,"",false},
    {"homestead_glyphs","homestead/glyphs",CatalogMonth,false,"",false},
    {"dailycrafting","dailycrafting",CatalogMonth,false,"",false},
    {"homestead_decorations","homestead/decorations",CatalogMonth,true,"",false},
    {"materials","materials",CatalogWeek,false,"",false},
    {"masteries","masteries",CatalogMonth,false,"",false},
    {"recipes","recipes",CatalogMonth,true,"&v=2022-03-09T02:00:00.000Z",false}
}};
inline const AcquisitionSpec& Spec(const std::string& d){
    for(const auto& spec:AcquisitionSpecs)if(d==spec.dataset)return spec;
    throw std::runtime_error("Unsupported additional public request");
}
inline std::string OwnerKey(const std::string& d){return std::string("public_additional_")+Spec(d).dataset;}
inline std::string DatasetFromOwner(const std::string& key){
    constexpr char prefix[]="public_additional_";
    if(key.rfind(prefix,0)!=0)return {};
    auto d=key.substr(sizeof(prefix)-1);
    return Supported(d)?d:std::string{};
}
inline bool DemandAllowed(const AcquisitionSpec& spec,bool visible,bool manual,bool automatic){
    return spec.liveQualified&&visible&&(manual||automatic);
}
inline RefreshEngine::Eligibility Eligibility(const AcquisitionSpec& spec,int64_t success,int64_t attempt,int64_t now,bool manual){
    return RefreshEngine::TimedEligibility(success,attempt,now,spec.interval,manual,0,RefreshEngine::Offset(OwnerKey(spec.dataset)),CatalogRetry);
}
struct Acquired {Json index,rows;int64_t stamp=0;bool complete=true;std::vector<std::string> issues;bool sourceIncomplete=false;};
// The caller's fetch returns a parsed, bounded JSON payload; validate each
// requested batch independently and reject index movement before publication.
template<class Fetch,class Clock,class Checkpoint>
Acquired Acquire(const std::string& d,Fetch fetch,Clock clock,Checkpoint checkpoint){
    const auto& spec=Spec(d);
    const std::string path=std::string("/v2/")+spec.endpoint+"?lang=en";
    const std::string version=spec.version;
    auto get=[&](const std::string& p){checkpoint();auto row=fetch(p);checkpoint();return row;};
    Acquired out;out.index=CanonicalIndex(d,get(path+version));
    const auto expected=Index(d,out.index);
    out.rows=Json::array();
    size_t bytes=0;
    constexpr size_t MaxAggregate=16u*1024u*1024u;
    auto add=[&](const Json& ids,Json rows){
        auto normalized=Normalize(d,ids,rows);
        out.complete=out.complete&&normalized.complete;
        out.sourceIncomplete|=!normalized.complete;
        for(auto& issue:normalized.issues)if(out.issues.size()<32)out.issues.push_back(std::move(issue));
        const auto size=rows.dump().size();
        if(size>MaxAggregate-bytes)throw std::runtime_error("Additional catalog exceeds aggregate limit");
        bytes+=size;
        for(auto& row:normalized.rows)out.rows.push_back(std::move(row));
    };
    auto fetchBatch=[&](const Json& ids,const std::string& p){
        Json rows;
        try{rows=get(p);}catch(const std::exception& e){
            checkpoint();out.complete=false;
            if(out.issues.size()<32)out.issues.push_back(d+": "+e.what());
            return;
        }
        if(!rows.is_array()){out.complete=false;out.sourceIncomplete=true;if(out.issues.size()<32)out.issues.push_back(d+": Invalid catalog response envelope");return;}
        add(ids,std::move(rows));
    };
    if(spec.numericBatches){
        if(StringIdentity(d))throw std::runtime_error("String IDs require an explicit acquisition contract");
        for(size_t i=0;i<out.index.size();i+=RefreshEngine::PublicBulkIdLimit){
            Json batch=Json::array();std::string query;
            for(size_t j=i;j<std::min(out.index.size(),i+RefreshEngine::PublicBulkIdLimit);++j){
                const auto& id=out.index[j];if(!query.empty())query+=",";
                query+=Id(d,id);batch.push_back(id);
            }
            if(!out.stamp)out.stamp=clock();
            fetchBatch(batch,path+"&ids="+query+version);
        }
    }else{
        out.stamp=clock();
        fetchBatch(out.index,path+"&ids=all"+version);
    }
    if(out.stamp<=0)throw std::runtime_error("Invalid catalog timestamp");
    bool closingReceived=false;
    try{auto closing=get(path+version);closingReceived=true;if(Index(d,closing)!=expected){out.complete=false;out.sourceIncomplete=true;if(out.issues.size()<32)out.issues.push_back(d+": Index changed");}}
    catch(const std::exception& e){checkpoint();out.complete=false;out.sourceIncomplete|=closingReceived;if(out.issues.size()<32)out.issues.push_back(d+": "+e.what());}
    checkpoint();return out;
}
}
