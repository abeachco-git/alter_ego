#pragma once
#include "PublicSeedCatalogs.h"
#include "SkinDataCache.h"
#include "AchievementDefinitionCore.h"
namespace AlterEgo::PublicSeed {
// One sequential catalog at a time: a complete opening/closing index,
// bounded exact batches, and real observation watermarks. Explicit blank
// names are authoritative and retained; picker eligibility is separate.
class References {
    using D=Cache::ReferenceDataset;
    Database::Connection& db_;
    const std::set<uint32_t>& legendSkills_;
    std::set<std::string> completed_;
    Json coverage_=Json::object();
    std::string active_;
    std::set<uint32_t> expected_,remaining_;
    std::set<uint32_t> observed_;
    int64_t first_=0,last_=0;
    bool complete_=true;
    static D Dataset(const std::string& key){
        if(key=="skills")return D::Skills;
        if(key=="traits")return D::Traits;
        if(key=="specializations")return D::Specializations;
        if(key=="itemstats")return D::ItemStats;
        if(key=="colors")return D::Dyes;
        throw std::runtime_error("Unexpected reference catalog");
    }
    static uint32_t Id(D d,const Json& v){
        const auto id=Cache::ReferenceId(v);
        if(!id&&d!=D::Dyes)throw std::runtime_error("Invalid zero reference ID");
        return id;
    }
    static std::set<uint32_t> Index(D d,const Json& values){
        if(!values.is_array()||values.empty()||values.size()>MaxItems)
            throw std::runtime_error("Invalid reference index");
        std::set<uint32_t> result;
        for(const auto& v:values)result.insert(Id(d,v));
        return result;
    }
    static const char* Table(D d){
        switch(d){
        case D::Skills:return "reference_skills";
        case D::Traits:return "reference_traits";
        case D::Specializations:return "reference_specializations";
        case D::ItemStats:return "reference_itemstats";
        case D::Dyes:return "reference_dyes";
        }
        throw std::runtime_error("Unexpected reference table");
    }
public:
    static std::set<uint32_t> IndexFor(const std::string& key,const Json& values){
        if(key=="achievements"){
            const auto ids=AchievementNames::ParseIds(values);
            return {ids.begin(),ids.end()};
        }
        return Index(key=="skins"?D::Skills:Dataset(key),values);
    }
    explicit References(Database::Connection& db,const std::set<uint32_t>& legendSkills):db_(db),legendSkills_(legendSkills){}
    void Store(const Json& record){
        const auto key=record.at("dataset").get<std::string>();
        const bool skins=key=="skins",achievements=key=="achievements";
        const auto d=skins||achievements?D::Skills:Dataset(key);
        const auto kind=record.at("kind").get<std::string>();
        if(kind=="reference_unavailable"){
            if(!active_.empty()||completed_.count(key))throw std::runtime_error("Duplicate or overlapping reference catalog");
            coverage_[key]=nullptr;completed_.insert(key);return;
        }
        const auto stamp=RequestStamp(record);
        if(kind=="reference_begin"){
            if(!active_.empty()||completed_.count(key))throw std::runtime_error("Duplicate or overlapping reference catalog");
            active_=key;expected_=IndexFor(key,record.at("index"));remaining_=expected_;observed_.clear();complete_=true;
            first_=last_=stamp;return;
        }
        if(active_!=key||stamp<last_)throw std::runtime_error("Invalid reference sequence");
        if(kind=="reference_batch"){
            const auto ids=IndexFor(key,record.at("ids"));
            const auto& rows=record.at("rows");
            if(ids.size()>BatchLimit)throw std::runtime_error("Oversized reference batch");
            auto observed=Json::array();Json definitions=Json::object();Cache::SkinRequestStamps skinStamps;
            for(auto id:ids)if(!remaining_.count(id))throw std::runtime_error("Duplicate or unexpected reference batch");
            auto normalized=achievements?AchievementDefinitions::NormalizeApiBatch(ids,rows):
                PublicSource::Normalize(key,&ids,rows,[&](const Json& id){return Id(d,id);},[&](const Json& row){
                    if(skins)return Cache::SkinObservation(row);
                    return d==D::Dyes?DyeObservation(row):ReferenceObservation(d,row);
                });
            complete_=complete_&&normalized.complete;
            for(const auto& issue:normalized.issues)std::cerr<<issue<<"\n";
            for(auto& row:normalized.rows){
                const auto id=Id(d,row.at("id"));observed_.insert(id);
                if(achievements)definitions[std::to_string(id)]=std::move(row);
                else {if(skins)skinStamps.emplace(id,stamp);observed.push_back(std::move(row));}
            }
            if(!observed.empty()||!definitions.empty()){
                Database::Transaction tx(db_);
                if(skins)Cache::StoreSkinRows(db_,Cache::SkinProjection::Catalog,observed,&skinStamps);
                else if(achievements)Cache::StoreAchievementObservations(db_,definitions,stamp);
                else Cache::StoreReferenceObservations(db_,d,observed,stamp);
                tx.Commit();
            }
            for(auto id:ids)remaining_.erase(id);
            last_=stamp;return;
        }
        if(kind!="reference_finish"||!remaining_.empty())throw std::runtime_error("Incomplete reference observation sequence");
        complete_=complete_&&record.value("stable",true)&&IndexFor(key,record.at("index"))==expected_&&observed_==expected_;
        // Runtime's separately fetched legend invocation records may
        // already exist. Require every enumerated observation to be durable
        // and every stored ID to belong to the enumerated index.
        auto q=db_.Prepare((std::string("SELECT id FROM ")+(skins?"skins":achievements?"achievement_definitions":Table(d))).c_str());
        auto missing=observed_;
        if(key=="skills"){
            for(auto id:legendSkills_){
                if(!expected_.count(id))complete_=false;
                missing.insert(id);
            }
        }
        const auto durable=missing;
        while(q.Step()){
            auto id=static_cast<uint32_t>(q.Integer(0));
            if(!missing.erase(id))throw std::runtime_error("Unexpected durable reference");
        }
        if(!missing.empty())throw std::runtime_error("Missing durable reference");
        Database::Transaction tx(db_);
        if(complete_&&skins){
            PublicCatalog::Mark(db_,"skin_catalog",first_/1000000);
            PublicCatalog::Mark(db_,"public_skins",first_/1000000);
        }else if(complete_&&achievements){
            if(db_.Scalar("SELECT count(*) FROM achievement_names")!=static_cast<int64_t>(expected_.size()))
                throw std::runtime_error("Incomplete achievement names");
            PublicCatalog::Mark(db_,"ach_name_index_verified",stamp/1000000);
        }else if(complete_&&d==D::ItemStats){
            PublicCatalog::Mark(db_,"public_stats",first_/1000000);
        }else if(complete_&&d==D::Dyes){
            PublicCatalog::Mark(db_,"public_dyes",first_/1000000);
        }
        tx.Commit();
        coverage_[key]={{"ids",expected_},{"observed_ids",durable},{"complete",complete_},{"opened_us",first_},{"closed_us",stamp}};
        completed_.insert(key);active_.clear();
    }
    bool Finished() const{return active_.empty()&&completed_.size()==7;}
    const Json& Coverage() const{return coverage_;}
};
}
