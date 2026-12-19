#pragma once
#include "PublicCacheSchema.h"
#include <map>
#include <set>
#include <vector>
#include <optional>
#include "ReferenceMetadataCache.h"
#include "AchievementDefinitionCore.h"
#include <chrono>
#include <fstream>
#include <nlohmann/json.hpp>

namespace AlterEgo::Cache {
using Json = nlohmann::json;
enum class AchievementDataset { Names, Definitions, Groups };
inline const char* DatasetName(AchievementDataset d) {
    switch(d) {
    case AchievementDataset::Names: return "ach_name_index";
    case AchievementDataset::Definitions: return "ach_defs";
    case AchievementDataset::Groups: return "ach_groups";
    }
    throw std::runtime_error("Unknown achievement dataset");
}
inline uint32_t CatalogId(const std::string& key) {
    size_t n=0; auto id=std::stoull(key,&n);
    if(n!=key.size() || id>UINT32_MAX) throw std::runtime_error("Invalid achievement id");
    return static_cast<uint32_t>(id);
}
// JSON is only the transient adapter for the established in-memory projections
// and legacy files. Every persisted field uses a typed SQL column.
void WriteCatalogRows(Database::Connection& db, AchievementDataset d,const Json& data,bool replaceAll=true);
Json ReadCatalogRows(Database::Connection& db,AchievementDataset d,int64_t stamp,const ReferenceReadRange& range={});
// Caller owns the transaction. A partial source observation never removes
// unrelated rows; complete local data is protected by seed admission.
inline Json StoreGroupObservation(Database::Connection& db,const Json& incoming,int64_t stamp,bool complete,bool localWins=false,bool retainCoverage=false){
    auto prior=ReadCatalogRows(db,AchievementDataset::Groups,0);
    auto projected=complete&&!localWins?incoming:AchievementNames::MergeGroupProjection(prior,incoming,localWins);
    if(complete&&localWins){
        for(const auto& group:projected.at("groups"))for(const auto& category:group.at("categories"))
            if(!projected.at("categories").contains(std::to_string(AchievementNames::Id(category))))complete=false;
    }
    WriteCatalogRows(db,AchievementDataset::Groups,projected);
    if(complete){
        auto q=db.Prepare("INSERT INTO reference_freshness VALUES('ach_groups',?) ON CONFLICT(dataset) DO UPDATE SET saved_at=excluded.saved_at");
        q.Bind(1,stamp);q.Execute();
    }else if(!retainCoverage)db.Exec("DELETE FROM reference_freshness WHERE dataset='ach_groups'");
    int64_t retained=0;
    if(!complete&&retainCoverage){
        auto q=db.Prepare("SELECT saved_at FROM reference_freshness WHERE dataset='ach_groups'");
        if(q.Step())retained=q.Integer(0);
    }
    projected["fetch_time"]=complete?stamp:retained;return projected;
}
inline bool WriteCatalog(const std::string& root,AchievementDataset d,const Json& data,int64_t nameIndexVerifiedAt=0,bool complete=true,Json* committed=nullptr,bool retainCoverage=false) {
    if(!data.is_object() || data.empty() || nameIndexVerifiedAt<0 ||
       (nameIndexVerifiedAt>0 && d!=AchievementDataset::Names)) return false;
    try {
        std::lock_guard<std::mutex> lock(PublicCacheMutex());
        const auto path=Storage::Paths(root).PublicCache();
        std::filesystem::create_directories(path.parent_path());
        return WithPublicCache(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db)->bool{
        
            Database::Transaction tx(db);
            const int64_t stamp=d==AchievementDataset::Groups ? data.value("fetch_time",int64_t(0)) :
                std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
            {
                auto q=db.Prepare("SELECT saved_at FROM reference_freshness WHERE dataset=?");
                q.Bind(1,std::string(DatasetName(d)));
                if(q.Step() && q.Integer(0)>stamp) return false;
            }
            if(d==AchievementDataset::Groups){auto projected=StoreGroupObservation(db,data,stamp,complete,false,retainCoverage);tx.Commit();if(committed)*committed=std::move(projected);return true;}
            WriteCatalogRows(db,d,data);
            auto q=db.Prepare("INSERT INTO reference_freshness VALUES(?,?) ON CONFLICT(dataset) DO UPDATE SET saved_at=excluded.saved_at");
            q.Bind(1,std::string(DatasetName(d)));q.Bind(2,stamp);q.Execute();
            if(nameIndexVerifiedAt>0) {
                auto verified=db.Prepare("INSERT INTO reference_freshness VALUES('ach_name_index_verified',?) ON CONFLICT(dataset) DO UPDATE SET saved_at=max(saved_at,excluded.saved_at)");
                verified.Bind(1,nameIndexVerifiedAt);verified.Execute();
            }
            tx.Commit();return true;
        });
    } catch(...) { return false; }
}
// Canonical per-ID observations reuse the request-start watermark table.
inline constexpr const char* AchievementDefinitionWatermark="achievement-definitions";
Json StoreAchievementObservations(Database::Connection& db,const Json& rows,int64_t stamp);
inline bool WriteAchievementObservations(const std::string& root,const Json& rows,int64_t stamp,Json& accepted){
    if(root.empty())return false;
    try{
        std::lock_guard<std::mutex> lock(PublicCacheMutex());
        const auto path=Storage::Paths(root).PublicCache();
        std::filesystem::create_directories(path.parent_path());
        return WithPublicCache(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db)->bool{
            Database::Transaction tx(db);
            auto committed=StoreAchievementObservations(db,rows,stamp);
            tx.Commit();accepted=std::move(committed);return true;
        });
    }catch(...){return false;}
}
inline std::map<uint32_t,int64_t> ReadAchievementWatermarks(const std::string& root){
    std::map<uint32_t,int64_t> out;
    std::lock_guard<std::mutex> lock(PublicCacheMutex());
    const auto path=Storage::Paths(root).PublicCache();
    if(!std::filesystem::exists(path))return out;
    return WithPublicCache(path,Database::Connection::OpenMode::Existing,[&](Database::Connection& db)->std::map<uint32_t,int64_t>{
    
        auto q=db.Prepare("SELECT id,request_at FROM reference_record_watermarks WHERE dataset=?");
        q.Bind(1,std::string(AchievementDefinitionWatermark));
        while(q.Step())out.emplace(static_cast<uint32_t>(q.Integer(0)),q.Integer(1));
        return out;
    });
}
inline bool VerifyAchievementIdIndex(const std::string& root,int64_t stamp){
    if(root.empty()||stamp<=0)return false;
    try{
        std::lock_guard<std::mutex> lock(PublicCacheMutex());
        const auto path=Storage::Paths(root).PublicCache();
        std::filesystem::create_directories(path.parent_path());
        return WithPublicCache(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db)->bool{
            Database::Transaction tx(db);
            auto q=db.Prepare("INSERT INTO reference_freshness VALUES('ach_name_index_verified',?) ON CONFLICT(dataset) DO UPDATE SET saved_at=max(saved_at,excluded.saved_at)");
            q.Bind(1,stamp);q.Execute();tx.Commit();return true;
        });
    }catch(...){return false;}
}
// The ordinary names save time is not proof of a complete ArenaNet ID check.
inline int64_t ReadNameIndexVerification(const std::string& root) {
    std::lock_guard<std::mutex> lock(PublicCacheMutex());
    const auto path=Storage::Paths(root).PublicCache();
    if(!std::filesystem::exists(path)) return 0;
    return WithPublicCache(path,Database::Connection::OpenMode::Existing,[&](Database::Connection& db)->int64_t{
    
        return db.Scalar("SELECT coalesce((SELECT saved_at FROM reference_freshness WHERE dataset='ach_name_index_verified'),0)");
    });
}
inline std::optional<Json> ReadCatalog(const std::string& root,AchievementDataset d) {
    {
        std::lock_guard<std::mutex> lock(PublicCacheMutex());
        const auto path=Storage::Paths(root).PublicCache();
        if(std::filesystem::exists(path)) {
            auto result=WithPublicCache(path,Database::Connection::OpenMode::Existing,[&](Database::Connection& db)->std::optional<Json>{
            
                Database::Transaction tx(db,Database::Transaction::Mode::Read);
                auto q=db.Prepare("SELECT saved_at FROM reference_freshness WHERE dataset=?");
                q.Bind(1,std::string(DatasetName(d)));
                if(q.Step()) {
                    auto result=ReadCatalogRows(db,d,q.Integer(0));
                    tx.Commit();return result;
                }
                if(d==AchievementDataset::Groups){auto rows=ReadCatalogRows(db,d,0);tx.Commit();if(!rows.at("groups").empty()||!rows.at("categories").empty())return rows;}
                return std::nullopt;
            });
            if(result)return result;
        }
    }
    // Rev 1 starts with no public observation; existing experimental JSON is untouched.
    return std::nullopt;
}
} // namespace AlterEgo::Cache
