#pragma once
#include "PublicSeedCatalogs.h"
namespace AlterEgo::PublicSeed {
// One sequential catalog at a time: a complete opening/closing index,
// bounded exact batches, and real observation watermarks. An unnamed
// enumerated record is observed but deliberately not made selectable.
class References {
    using D=Cache::ReferenceDataset;
    Database::Connection& db_;
    std::set<std::string> completed_;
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
    explicit References(Database::Connection& db):db_(db){}
    void Store(const Json& record){
        const auto key=record.at("dataset").get<std::string>();
        const auto d=Dataset(key);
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
            for(auto id:ids)if(!remaining_.count(id))throw std::runtime_error("Duplicate or unexpected reference batch");
            for(const auto& row:rows){
                const auto id=Id(d,row.at("id"));
                if(!pending.erase(id))throw std::runtime_error("Unexpected reference row");
                if(row.at("name").get<std::string>().empty()){
                    if(d==D::Dyes)throw std::runtime_error("Unnamed dye");
                    continue;
                }
                observed.push_back(d==D::Dyes?DyeObservation(row):ReferenceObservation(d,row));
                named_.insert(id);
            }
            if(!pending.empty())throw std::runtime_error("Missing reference row");
            if(!observed.empty()){
                Database::Transaction tx(db_);
                Cache::StoreReferenceObservations(db_,d,observed,stamp);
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
        auto q=db_.Prepare((std::string("SELECT id FROM ")+Table(d)).c_str());
        auto missing=named_;
        while(q.Step()){
            auto id=static_cast<uint32_t>(q.Integer(0));
            if(!expected_.count(id))throw std::runtime_error("Reference outside catalog index");
            missing.erase(id);
        }
        if(!missing.empty())throw std::runtime_error("Missing durable reference");
        Database::Transaction tx(db_);
        if(d==D::ItemStats){
            if(named_.size()<50)throw std::runtime_error("Incomplete named stat catalog");
            PublicCatalog::Mark(db_,"public_stats",first_/1000000);
        }else if(d==D::Dyes){
            if(named_.size()<100)throw std::runtime_error("Incomplete dye catalog");
            PublicCatalog::Mark(db_,"public_dyes",first_/1000000);
        }
        tx.Commit();completed_.insert(key);active_.clear();
    }
    bool Finished() const{return active_.empty()&&completed_.size()==5;}
};
}
