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
inline std::set<std::string> SourceStringIndex(const Json& rows){
    if(!rows.is_array()||rows.empty()||rows.size()>MaxItems)throw std::runtime_error("Invalid string index");
    std::set<std::string> ids;for(const auto& v:rows)ids.insert(PublicCatalog::SourceStringId(v));return ids;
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
        if((AdditionalCatalog::Supported(kind)||kind=="pets"||kind=="legends"||kind=="professions"||kind=="currencies"||kind=="vault")&&record.value("unavailable",false)){
            coverage_[kind]=nullptr;completed_.insert(kind);return;
        }
        const auto stamp=RequestStamp(record);
        const auto& index=record.at("index");const auto& rows=record.at("rows");
        Json additional=Json::object();
        Database::Transaction tx(db_);
        if(kind=="pets"||kind=="currencies"||kind=="vault"){
            const auto ids=PublicCatalog::Index(index);
            auto normalized=kind=="pets"?PublicCatalog::NormalizePets(rows,&ids):kind=="vault"?PublicCatalog::NormalizeObjectives(rows,&ids):NativeInventory::NormalizeCurrencies(rows,&ids);
            const bool complete=record.value("complete",true)&&normalized.complete;
            if(!normalized.rows.empty()){
                if(kind=="pets")PublicCatalog::StorePets(db_,PublicCatalog::ParsePets(normalized.rows),stamp/1000000,complete,stamp);
                else if(kind=="vault")PublicCatalog::StoreObjectives(db_,PublicCatalog::ParseObjectives(normalized.rows),stamp/1000000,complete,stamp);
                else NativeInventory::StoreCurrencyRows(db_,normalized.rows,stamp);
            }
            Json observed=Json::array();for(const auto& row:normalized.rows)observed.push_back(row.at("id"));
            additional={{"ids",ids},{"observed_ids",observed},{"complete",complete}};
        }else if(kind=="legends"){
            const auto ids=SourceStringIndex(index);
            const auto skillStamp=record.value("skills_request_us",int64_t(0));
            const auto skills=record.value("skills",Json::array());
            std::set<uint32_t> requested;for(const auto& row:rows)try{requested.insert(PublicCatalog::Id(row.at("swap")));}catch(const std::exception&){}
            auto observed=PublicSource::Normalize("legend skills",&requested,skills,[](const Json& id){return PublicCatalog::Id(id);},
                [](const Json& row){return ReferenceObservation(Cache::ReferenceDataset::Skills,row);});
            if(!observed.rows.empty()){
                if(skillStamp<stamp||skillStamp>Cache::ReferenceSnapshotTime()+60000000)throw std::runtime_error("Invalid legend skill timestamp");
                Cache::StoreReferenceObservations(db_,Cache::ReferenceDataset::Skills,observed.rows,skillStamp);
                for(const auto& row:observed.rows)legendSkills_.insert(PublicCatalog::Id(row.at("id")));
            }
            auto normalized=PublicCatalog::NormalizeLegends(rows,observed.rows,&ids);
            const bool complete=record.value("complete",true)&&normalized.complete&&observed.complete;
            if(!normalized.rows.empty())PublicCatalog::StoreLegends(db_,PublicCatalog::ParseLegends(normalized.rows,observed.rows),stamp/1000000,complete,stamp);
            Json stored=Json::array();for(const auto& row:normalized.rows)stored.push_back(row.at("id"));
            additional={{"ids",ids},{"observed_ids",stored},{"complete",complete},{"skill_ids",legendSkills_},{"skills_request_us",legendSkills_.empty()?0:skillStamp}};
        }else if(kind=="professions"){
            const auto ids=SourceStringIndex(index);
            auto normalized=PublicSource::Normalize("professions",&ids,rows,PublicCatalog::SourceStringId,[](const Json& row){
                (void)ProfessionMetadata::Parse(row.at("id").get<std::string>(),row);return row;
            });
            const auto& names=ProfessionMetadata::Names();
            const bool complete=record.value("complete",true)&&normalized.complete&&ids==std::set<std::string>(names.begin(),names.end());
            Json stored=Json::array();
            for(const auto& row:normalized.rows){
                ProfessionMetadata::Store(db_,ProfessionMetadata::Parse(row.at("id").get<std::string>(),row),stamp/1000000);
                stored.push_back(row.at("id"));
            }
            additional={{"ids",ids},{"observed_ids",stored},{"complete",complete}};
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
