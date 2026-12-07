#pragma once
#include "PublicCacheSchema.h"
#include <map>
#include <array>
#include <set>
#include <vector>
#include <optional>
#include "ReferenceExtras.h"
#include "ObservationTime.h"
#include "PublicRetry.h"
#include <chrono>
#include <atomic>
#include <fstream>
#include <nlohmann/json.hpp>

namespace AlterEgo::Cache {
using ReferenceJson = nlohmann::json;
enum class ReferenceDataset { Specializations, Traits, Skills, ItemStats, Dyes };

inline const char* ReferenceName(ReferenceDataset d) {
    switch(d) {
    case ReferenceDataset::Specializations: return "spec_cache";
    case ReferenceDataset::Traits: return "trait_cache";
    case ReferenceDataset::Skills: return "skill_cache";
    case ReferenceDataset::ItemStats: return "itemstat_cache";
    case ReferenceDataset::Dyes: return "dye_cache";
    }
    throw std::runtime_error("Unknown reference dataset");
}
inline int64_t ReferenceSnapshotTime(){return ObservationTime();}
inline uint32_t ReferenceId(const ReferenceJson& value) {
    if(!value.is_number_integer()) throw std::runtime_error("Invalid metadata ID");
    const auto id=value.get<int64_t>();
    if(id<0||id>UINT32_MAX) throw std::runtime_error("Invalid metadata ID");
    return static_cast<uint32_t>(id);
}
// Optional source weapon-proficiency trait, not a live eligibility assertion.
// Null and absence are distinct; an explicit reported zero remains evidence.
inline ReferenceJson SpecializationWeaponTrait(const ReferenceJson& value){
    return value.is_null()?ReferenceJson(nullptr):ReferenceJson(ReferenceExtras::Unsigned(value));
}
inline int64_t ReferenceInteger(const ReferenceJson& row,const char* key) {
    if(!row.contains(key))return 0;
    const auto& value=row.at(key);
    if(!value.is_number_integer())throw std::runtime_error("Invalid metadata integer");
    const auto n=value.get<int64_t>();
    if(n<INT32_MIN||n>UINT32_MAX)throw std::runtime_error("Metadata integer out of range");
    return n;
}
inline int64_t ReferenceChannel(const ReferenceJson& row,const char* key,size_t i) {
    if(!row.contains(key)) return 0;
    const auto& rgb=row.at(key);
    if(!rgb.is_array()||rgb.size()!=3||!rgb.at(i).is_number_integer())
        throw std::runtime_error("Invalid dye RGB");
    const auto n=rgb.at(i).get<int64_t>();
    if(n<0||n>255)throw std::runtime_error("Invalid dye channel");
    return n;
}
void WriteReferenceRows(Database::Connection& db,ReferenceDataset d,const ReferenceJson& rows,bool replaceAll=true);
// Fixed repository projections may be restricted to a typed numeric ID range.
// SQL identifiers and query text are supplied only by canonical readers.
using ReferenceReadRange=std::optional<std::pair<uint32_t,uint32_t>>;
inline std::string ReferenceRangeSql(std::string sql,const ReferenceReadRange& range){
    if(!range)return sql;
    const auto at=sql.find(" ORDER BY ");
    const auto filter=" WHERE id BETWEEN "+std::to_string(range->first)+" AND "+std::to_string(range->second);
    sql.insert(at==std::string::npos?sql.size():at,filter);
    return sql;
}
enum class ObservationWriteOrigin { Live, SeedImport };
// Owned durable rows shared by compatibility JSON and runtime projections.
struct StoredSpecialization {
    int64_t id=0;
    std::string name,icon,background,profession,professionIcon,professionIconBig;
    bool elite=false,weaponTraitKnown=false;
    std::optional<int64_t> weaponTrait;
    std::vector<int64_t> minor,major;
};
struct StoredTrait {
    int64_t id=0,tier=0,order=0;
    std::string name,icon,description,slot;
    std::optional<ReferenceJson> facts;
    ReferenceJson extras=ReferenceJson::object();
};
struct StoredSkill {
    int64_t id=0,specialization=0;
    std::string name,icon,description,type;
    std::vector<std::string> professions;
    std::optional<ReferenceJson> facts;
    std::optional<bool> noUnderwater;
    ReferenceJson extras=ReferenceJson::object();
};
struct StoredStat {
    int64_t id=0,formulaKind=0;
    std::string name;
    std::vector<std::string> attributes;
    ReferenceJson coefficients; // complete or partial source, as indicated by kind
};
struct StoredDye {
    int64_t id=0;
    std::string name;
    std::array<int64_t,12> rgb{};
    ReferenceJson extras=ReferenceJson::object();
};
std::vector<StoredSpecialization> ReadStoredSpecializations(Database::Connection&,const ReferenceReadRange& range={});
std::vector<StoredTrait> ReadStoredTraits(Database::Connection&,const ReferenceReadRange& range={});
std::vector<StoredSkill> ReadStoredSkills(Database::Connection&,const ReferenceReadRange& range={});
std::vector<StoredStat> ReadStoredStats(Database::Connection&,const ReferenceReadRange& range={});
std::vector<StoredDye> ReadStoredDyes(Database::Connection&,const ReferenceReadRange& range={});
ReferenceJson ReadReferenceRows(Database::Connection& db,ReferenceDataset d,const ReferenceReadRange& range={});
inline bool HasReferenceSnapshot(Database::Connection& db,ReferenceDataset d,int64_t* captured=nullptr) {
    auto q=db.Prepare("SELECT captured_at FROM reference_metadata_snapshots WHERE dataset=?");
    q.Bind(1,std::string(ReferenceName(d)));
    if(!q.Step())return false;
    if(captured)*captured=q.Integer(0);
    return true;
}
inline void MarkReferenceSnapshot(Database::Connection& db,ReferenceDataset d,int64_t captured) {
    auto q=db.Prepare("INSERT INTO reference_metadata_snapshots VALUES(?,?) ON CONFLICT(dataset) DO UPDATE SET captured_at=MAX(reference_metadata_snapshots.captured_at,excluded.captured_at) WHERE excluded.captured_at>reference_metadata_snapshots.captured_at");
    q.Bind(1,std::string(ReferenceName(d)));q.Bind(2,captured);q.Execute();
    auto fresh=db.Prepare("INSERT INTO reference_freshness VALUES(?,?) ON CONFLICT(dataset) DO UPDATE SET saved_at=MAX(reference_freshness.saved_at,excluded.saved_at) WHERE excluded.saved_at>reference_freshness.saved_at");
    fresh.Bind(1,std::string(ReferenceName(d)));fresh.Bind(2,captured/1000000);fresh.Execute();
}
inline void StoreReferenceSnapshot(Database::Connection& db,ReferenceDataset d,
                                    const ReferenceJson& rows,int64_t captured) {
    WriteReferenceRows(db,d,rows);MarkReferenceSnapshot(db,d,captured);
}
// Request-stamped row merges retain unrelated historical IDs and child data.
// The caller holds the publication gate through commit and live adoption.
inline std::mutex& ReferencePublicationMutex(){static std::mutex m;return m;}
inline constexpr const char* RecordWatermarkSql="INSERT INTO reference_record_watermarks VALUES(?,?,?) ON CONFLICT(dataset,id) DO UPDATE SET request_at=excluded.request_at WHERE excluded.request_at>reference_record_watermarks.request_at RETURNING id";
inline bool ClaimRecordWatermark(Database::Statement& q,const std::string& dataset,uint32_t id,int64_t stamp){
    if(stamp<=0)throw std::runtime_error("Invalid request watermark");
    q.Bind(1,dataset);q.Bind(2,id);q.Bind(3,stamp);
    const bool accepted=q.Step();
    if(accepted&&q.Step())throw std::runtime_error("Duplicate watermark result");
    q.Reset();return accepted;
}
ReferenceJson StoreReferenceObservations(Database::Connection& db,ReferenceDataset d,
                                               const ReferenceJson& rows,int64_t stamp,ObservationWriteOrigin origin=ObservationWriteOrigin::Live);
inline bool WriteReferenceObservations(const std::string& root,ReferenceDataset d,
                                      const ReferenceJson& rows,int64_t stamp,ReferenceJson& accepted){
    if(root.empty())return false;
    try{
        std::lock_guard<std::mutex> lock(PublicCacheMutex());
        const auto path=Storage::Paths(root).PublicCache();
        std::filesystem::create_directories(path.parent_path());
        return WithPublicCache(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db)->bool{
            Database::Transaction tx(db);
            auto committed=StoreReferenceObservations(db,d,rows,stamp);
            tx.Commit();accepted=std::move(committed);return true;
        });
    }catch(...){return false;}
}
inline bool WriteReference(const std::string& root,ReferenceDataset d,
                           const ReferenceJson& rows,int64_t captured) {
    if(root.empty()||captured<0)return false;
    try {
        std::lock_guard<std::mutex> lock(PublicCacheMutex());
        const auto path=Storage::Paths(root).PublicCache();
        std::filesystem::create_directories(path.parent_path());
        return WithPublicCache(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db)->bool{
        
            Database::Transaction tx(db);
            int64_t previous=0;
            if(HasReferenceSnapshot(db,d,&previous)&&captured<previous)return false;
            StoreReferenceSnapshot(db,d,rows,captured);
            tx.Commit();return true;
        });
    } catch(...) {return false;}
}
// Rev 1 reads only native observations. Retired experimental cache files
// are not imported or removed, including when the native snapshot is absent.
inline void AttachReferenceWatermarks(Database::Connection& db,ReferenceDataset d,ReferenceJson& rows){
    auto q=db.Prepare("SELECT id,request_at FROM reference_record_watermarks WHERE dataset=?");
    q.Bind(1,std::string(ReferenceName(d)));
    std::map<uint32_t,int64_t> stamps;
    while(q.Step())stamps.emplace(static_cast<uint32_t>(q.Integer(0)),q.Integer(1));
    for(auto& row:rows){const auto id=ReferenceId(row.at("id"));auto it=stamps.find(id);row["verified_at"]=it==stamps.end()?0:it->second;}
}
inline std::optional<ReferenceJson> ReadReference(const std::string& root,ReferenceDataset d,bool withWatermarks=false) {
    if(root.empty())return std::nullopt;
    try {
        std::lock_guard<std::mutex> lock(PublicCacheMutex());
        const auto path=Storage::Paths(root).PublicCache();
        if(std::filesystem::exists(path)) {
            auto result=WithPublicCache(path,Database::Connection::OpenMode::Existing,[&](Database::Connection& db)->std::optional<ReferenceJson>{
            
                Database::Transaction tx(db,Database::Transaction::Mode::Read);
                if(HasReferenceSnapshot(db,d)) {
                    auto out=ReadReferenceRows(db,d);
                    if(withWatermarks)AttachReferenceWatermarks(db,d,out);
                    tx.Commit();return out;
                }
                return std::nullopt;
            });
            if(result)return result;
        }
        return std::nullopt;
    } catch(...) {return std::nullopt;}
}
} // namespace AlterEgo::Cache
