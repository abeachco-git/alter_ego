#pragma once
#include "PublicCacheSchema.h"
#include <set>
#include <vector>
namespace AlterEgo::Cache::PublicRetry {
struct Failure {std::string dataset;uint32_t id=0;int64_t stamp=0;};
inline const char* Watermark(const std::string& dataset){
    if(dataset=="skills")return "skill_cache";
    if(dataset=="traits")return "trait_cache";
    if(dataset=="specializations")return "spec_cache";
    if(dataset=="items")return "item_cache";
    return nullptr;
}
inline constexpr const char* ClearSql="DELETE FROM public_reference_failures WHERE dataset=? AND id=? AND failed_us<=?";
inline void Clear(Database::Statement& q,const std::string& dataset,uint32_t id,int64_t stamp){
    if(!Watermark(dataset)||!id||stamp<=0)return;
    q.Bind(1,dataset);q.Bind(2,id);q.Bind(3,stamp);q.Execute();q.Reset();
}
inline std::vector<Failure> Read(Database::Connection& db){
    std::vector<Failure> out;
    auto q=db.Prepare("SELECT dataset,id,failed_us FROM public_reference_failures ORDER BY dataset,failed_us,id");
    while(q.Step())out.push_back({q.Text(0),static_cast<uint32_t>(q.Integer(1)),q.Integer(2)});
    return out;
}
inline int64_t Remaining(int64_t stamp,int64_t now,int64_t seconds){
    if(stamp<=0||seconds<=0)return 0;
    if(now<=stamp)return seconds;
    const auto elapsed=(now-stamp)/1000000;
    return elapsed>=seconds?0:seconds-elapsed;
}
// Caller owns transaction. An older failed attempt cannot obscure a newer
// committed definition from the same or another public catalog consumer.
inline void StoreOutcome(Database::Connection& db,const std::string& dataset,const std::vector<uint32_t>& requested,
                         const std::set<uint32_t>& successful,int64_t stamp){
    const auto* key=Watermark(dataset);
    if(!key||stamp<=0)throw std::runtime_error("Invalid public retry evidence");
    auto clear=db.Prepare(ClearSql);
    auto verified=db.Prepare(dataset=="items"?
        "SELECT verified_at FROM reference_items WHERE id=? AND complete=1":
        "SELECT request_at FROM reference_record_watermarks WHERE id=? AND dataset=?");
    auto put=db.Prepare("INSERT INTO public_reference_failures VALUES(?,?,?) ON CONFLICT(dataset,id) DO UPDATE SET failed_us=excluded.failed_us WHERE excluded.failed_us>public_reference_failures.failed_us");
    for(auto id:requested){
        if(!id)continue;
        if(successful.count(id)){Clear(clear,dataset,id,stamp);continue;}
        verified.Bind(1,id);if(dataset!="items")verified.Bind(2,std::string(key));
        const bool superseded=verified.Step()&&verified.Integer(0)>=stamp;verified.Reset();
        if(superseded){Clear(clear,dataset,id,stamp);continue;}
        put.Bind(1,dataset);put.Bind(2,id);put.Bind(3,stamp);put.Execute();put.Reset();
    }
}
inline bool WriteOutcome(const std::string& root,const std::string& dataset,const std::vector<uint32_t>& requested,
                         const std::set<uint32_t>& successful,int64_t stamp){
    if(root.empty())return false;
    try{
        std::lock_guard<std::mutex> lock(PublicCacheMutex());
        const auto path=Storage::Paths(root).PublicCache();std::filesystem::create_directories(path.parent_path());
        return WithPublicCache(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db){
            Database::Transaction tx(db);StoreOutcome(db,dataset,requested,successful,stamp);tx.Commit();return true;
        });
    }catch(...){return false;}
}
}
