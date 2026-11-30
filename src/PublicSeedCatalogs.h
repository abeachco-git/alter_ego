#pragma once
// Whole public catalog coverage for a fresh unpublished seed. Exact indexes
// are separately observed; never treat a successful partial response as full.
#include "PublicSeedItems.h"
#include "ProfessionMetadataCore.h"
#include "ReferenceObservation.h"
#include "PublicCurrencyStore.h"
#include "AdditionalCatalogStore.h"
namespace AlterEgo::PublicSeed {
inline int64_t RequestStamp(const Json& record,const char* key="request_us"){
    const auto& v=record.at(key);
    if(!v.is_number_integer())throw std::runtime_error("Invalid catalog timestamp");
    auto stamp=v.get<int64_t>();
    if(stamp<1000000||stamp>Cache::ReferenceSnapshotTime()+60000000)
        throw std::runtime_error("Invalid catalog timestamp");
    return stamp;
}
inline std::set<std::string> StringIndex(const Json& rows){
    if(!rows.is_array()||rows.empty()||rows.size()>MaxItems)throw std::runtime_error("Invalid string index");
    std::set<std::string> out;
    for(const auto& v:rows){auto s=v.get<std::string>();if(s.empty()||s.size()>128||!out.insert(s).second)throw std::runtime_error("Invalid string ID");}
    return out;
}
inline void NumericCoverage(const Json& index,const Json& rows){
    auto expected=PublicCatalog::Index(index);
    if(expected.size()>MaxItems||!rows.is_array()||rows.size()!=expected.size())throw std::runtime_error("Incomplete public catalog");
    for(const auto& row:rows)if(!expected.erase(PublicCatalog::Id(row.at("id"))))throw std::runtime_error("Unexpected public ID");
    if(!expected.empty())throw std::runtime_error("Missing public ID");
}
inline void StringCoverage(const Json& index,const Json& rows){
    auto expected=StringIndex(index);
    if(!rows.is_array()||rows.size()!=expected.size())throw std::runtime_error("Incomplete public catalog");
    for(const auto& row:rows)if(!expected.erase(row.at("id").get<std::string>()))throw std::runtime_error("Unexpected public ID");
    if(!expected.empty())throw std::runtime_error("Missing public ID");
}
class Catalogs {
    Database::Connection& db_;
    std::set<std::string> completed_;
    Json coverage_=Json::object();
    std::set<uint32_t> legendSkills_;
public:
    explicit Catalogs(Database::Connection& db):db_(db){}
    void Store(const Json& record){
        auto kind=record.at("kind").get<std::string>();
        if(completed_.count(kind))throw std::runtime_error("Duplicate public catalog");
        if(AdditionalCatalog::Supported(kind)&&record.value("unavailable",false)){
            coverage_[kind]=nullptr;completed_.insert(kind);return;
        }
        const auto stamp=RequestStamp(record);
        const auto& index=record.at("index");const auto& rows=record.at("rows");
        Json additional=Json::object();
        Database::Transaction tx(db_);
        if(kind=="pets"){
            NumericCoverage(index,rows);
            PublicCatalog::StorePets(db_,PublicCatalog::ParsePets(rows),stamp/1000000);
        }else if(kind=="legends"){
            StringCoverage(index,rows);
            const auto skillStamp=RequestStamp(record,"skills_request_us");
            if(skillStamp<stamp)throw std::runtime_error("Invalid legend skill timestamp");
            std::set<uint32_t> swaps;
            for(const auto& row:rows)swaps.insert(PublicCatalog::Id(row.at("swap")));
            NumericCoverage(Json(swaps),record.at("skills"));
            auto observed=Json::array();
            for(const auto& row:record.at("skills"))
                observed.push_back(ReferenceObservation(Cache::ReferenceDataset::Skills,row));
            Cache::StoreReferenceObservations(db_,Cache::ReferenceDataset::Skills,observed,skillStamp);
            PublicCatalog::StoreLegends(db_,PublicCatalog::ParseLegends(rows,observed),stamp/1000000);
            legendSkills_=swaps;
            additional={{"skill_ids",swaps},{"skills_request_us",skillStamp}};
        }else if(kind=="professions"){
            StringCoverage(index,rows);
            const auto& names=ProfessionMetadata::Names();
            if(StringIndex(index)!=std::set<std::string>(names.begin(),names.end()))
                throw std::runtime_error("Incomplete supported professions");
            for(const auto& row:rows)ProfessionMetadata::Store(db_,ProfessionMetadata::Parse(row.at("id").get<std::string>(),row),stamp/1000000);
        }else if(kind=="currencies"){
            NumericCoverage(index,rows);
            NativeInventory::StoreCurrencyRows(db_,rows,stamp);
        }else if(kind=="vault"){
            NumericCoverage(index,rows);
            PublicCatalog::StoreObjectives(db_,PublicCatalog::ParseObjectives(rows),stamp/1000000);
        }else if(AdditionalCatalog::Supported(kind)){
            const auto normalized=AdditionalCatalog::Normalize(kind,index,rows);
            const bool complete=record.value("complete",true)&&normalized.complete;
            if(!AdditionalCatalog::Store(db_,kind,index,rows,stamp,complete))throw std::runtime_error("Stale additional catalog");
            Json stored=Json::array();for(const auto& row:normalized.rows)stored.push_back(row.at("id"));
            std::sort(stored.begin(),stored.end());
            additional={{"ids",AdditionalCatalog::CanonicalIndex(kind,index)},{"observed_ids",stored},{"complete",complete}};
        }else throw std::runtime_error("Unexpected seed catalog");
        tx.Commit();completed_.insert(kind);
        coverage_[kind]={{"ids",index},{"request_us",stamp}};
        coverage_[kind].update(additional);
    }
    const std::set<uint32_t>& LegendSkills() const{return legendSkills_;}
    bool Finished() const{return completed_.size()==5+AdditionalCatalog::Datasets.size();}
    const Json& Coverage() const{return coverage_;}
};
}
