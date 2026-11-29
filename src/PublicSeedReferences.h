#pragma once
#include "PublicSeedCatalogs.h"
#include "SkinDataCache.h"
#include "AchievementDefinitionCore.h"
namespace AlterEgo::PublicSeed {
// One sequential catalog at a time: a complete opening/closing index,
// bounded exact batches, and real observation watermarks. An unnamed
// enumerated record is observed but deliberately not made selectable.
class References {
    using D=Cache::ReferenceDataset;
    Database::Connection& db_;
    const std::set<uint32_t>& legendSkills_;
    std::set<std::string> completed_;
    Json coverage_=Json::object();
    std::string active_;
    std::set<uint32_t> expected_,remaining_;
    std::set<uint32_t> named_;
    int64_t first_=0,last_=0;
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
        for(const auto& v:values)if(!result.insert(Id(d,v)).second)
            throw std::runtime_error("Duplicate reference ID");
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
    explicit References(Database::Connection& db,const std::set<uint32_t>& legendSkills):db_(db),legendSkills_(legendSkills){}
    void Store(const Json& record){
        const auto key=record.at("dataset").get<std::string>();
        const bool skins=key=="skins",achievements=key=="achievements";
        const auto d=skins||achievements?D::Skills:Dataset(key);
        const auto kind=record.at("kind").get<std::string>();
        const auto stamp=RequestStamp(record);
        if(kind=="reference_begin"){
            if(!active_.empty()||completed_.count(key))throw std::runtime_error("Duplicate or overlapping reference catalog");
            active_=key;expected_=Index(d,record.at("index"));remaining_=expected_;named_.clear();
            first_=last_=stamp;return;
        }
        if(active_!=key||stamp<last_)throw std::runtime_error("Invalid reference sequence");
        if(kind=="reference_batch"){
            const auto ids=Index(d,record.at("ids"));
            const auto& rows=record.at("rows");
            if(ids.size()>BatchLimit||!rows.is_array()||rows.size()!=ids.size())
                throw std::runtime_error("Incomplete reference batch");
            auto pending=ids;auto observed=Json::array();
            Json definitions=Json::object();Cache::SkinRequestStamps skinStamps;
            for(auto id:ids)if(!remaining_.count(id))throw std::runtime_error("Duplicate or unexpected reference batch");
            for(const auto& row:rows){
                const auto id=Id(d,row.at("id"));
                if(!pending.erase(id))throw std::runtime_error("Unexpected reference row");
                try{
                if(skins){
                    observed.push_back(Cache::SkinObservation(row));skinStamps.emplace(id,stamp);
                }else if(achievements){
                    auto definition=AchievementDefinitions::ParseApi(row);
                    definitions[std::to_string(id)]=AchievementDefinitions::EncodeObservation(definition,row);
                }else{
                    if(row.at("name").get<std::string>().empty()){
                        if(d==D::Dyes)throw std::runtime_error("Unnamed dye");
                        continue;
                    }
                    observed.push_back(d==D::Dyes?DyeObservation(row):ReferenceObservation(d,row));
                }
                named_.insert(id);
                }catch(const std::exception& e){
                    throw std::runtime_error("Reference "+key+" ID "+std::to_string(id)+": "+e.what());
                }
            }
            if(!pending.empty())throw std::runtime_error("Missing reference row");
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
        if(kind!="reference_finish"||!remaining_.empty()||Index(d,record.at("index"))!=expected_||named_.empty())
            throw std::runtime_error("Incomplete or changed reference catalog");
        // Runtime's separately fetched legend invocation records may
        // already exist. Require every named observation to be durable
        // and every stored ID to belong to the enumerated index.
        auto q=db_.Prepare((std::string("SELECT id FROM ")+(skins?"skins":achievements?"achievement_definitions":Table(d))).c_str());
        auto missing=named_;
        if(key=="skills"){
            for(auto id:legendSkills_){
                if(!expected_.count(id))throw std::runtime_error("Legend skill outside catalog index");
                missing.insert(id);
            }
        }
        while(q.Step()){
            auto id=static_cast<uint32_t>(q.Integer(0));
            if(!missing.erase(id))throw std::runtime_error("Unexpected durable reference");
        }
        if(!missing.empty())throw std::runtime_error("Missing durable reference");
        Database::Transaction tx(db_);
        if(skins){
            PublicCatalog::Mark(db_,"skin_catalog",first_/1000000);
            PublicCatalog::Mark(db_,"public_skins",first_/1000000);
        }else if(achievements){
            if(db_.Scalar("SELECT count(*) FROM achievement_names")!=static_cast<int64_t>(expected_.size()))
                throw std::runtime_error("Incomplete achievement names");
            PublicCatalog::Mark(db_,"ach_name_index_verified",stamp/1000000);
        }else if(d==D::ItemStats){
            if(named_.size()<50)throw std::runtime_error("Incomplete named stat catalog");
            PublicCatalog::Mark(db_,"public_stats",first_/1000000);
        }else if(d==D::Dyes){
            if(named_.size()<100)throw std::runtime_error("Incomplete dye catalog");
            PublicCatalog::Mark(db_,"public_dyes",first_/1000000);
        }
        tx.Commit();
        std::vector<uint32_t> excluded;
        for(auto id:expected_)if(!named_.count(id))excluded.push_back(id);
        coverage_[key]={{"ids",expected_},{"excluded_unnamed",excluded},{"opened_us",first_},{"closed_us",stamp}};
        if(key=="skills")coverage_[key]["retained_independent_ids"]=legendSkills_;
        completed_.insert(key);active_.clear();
    }
    bool Finished() const{return active_.empty()&&completed_.size()==7;}
    const Json& Coverage() const{return coverage_;}
};
}
