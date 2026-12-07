#pragma once
// Portable geography projection, scoped identity, storage and acquisition.
// No transport, credentials, scheduler or presentation dependencies.
#include "Database.h"
#include "PublicSourceRows.h"
#include "RefreshPrimitives.h"
#include <optional>
#include <array>
#include <set>
#include <map>
namespace AlterEgo::Geography {
using Json=nlohmann::json;
struct Scope {
    std::string kind;
    int64_t id=0, floor=0, region=0, map=0;
    std::string Key() const;
    std::string Path() const;
};
Scope ParseScope(const std::string& key);
struct Fact {
    std::string kind;
    std::optional<std::string> id,name,type,detail,link;
    std::optional<int64_t> continent,region,map,floor,level,maxLevel;
    std::optional<double> x,y;
    using Rect=std::array<double,4>;
    std::optional<Rect> mapRect,continentRect;
    Json Values() const;
    std::string Key() const;
    bool Teleportable() const;
};
// A shared map association is not a unique floor placement or a recommendation.
struct QualifiedLocation {
    int64_t map=0;
    std::string kind;
    std::optional<std::string> name,type,mapName;
    int64_t observedUs=0; // conservative oldest supporting observation
    bool operator==(const QualifiedLocation& o) const{
        return map==o.map&&kind==o.kind&&name==o.name&&type==o.type&&
               mapName==o.mapName&&observedUs==o.observedUs;
    }
    bool operator!=(const QualifiedLocation& o) const{return !(*this==o);}
};
struct LocationResolution {bool ambiguous=false;std::optional<QualifiedLocation> fact;};
LocationResolution ResolveLocation(Database::Connection& db,uint32_t id,const std::string& link);
struct Entry {std::string key;Fact fact;};
bool LosesEvidence(const Fact& prior,const Fact& incoming);
struct Projection {std::vector<Entry> entries;bool complete=true;std::vector<std::string> issues;};
Projection Normalize(const Scope& scope,const Json& raw);
void CreateSchema(Database::Connection& db);
struct State {int64_t observed=0,success=0;bool complete=false;};
State ReadState(Database::Connection& db,const Scope& scope);
std::vector<Entry> Read(Database::Connection& db,const Scope& scope);
struct ScopeEvidence{
    State state;
    Projection projection;
    std::map<std::string,int64_t> occurrenceStamps;
};
// Reads and validates the canonical stored scope, including original per-entry
// acquisition times. The publisher and compatible importer share this codec.
ScopeEvidence ReadEvidence(Database::Connection& db,const Scope& scope,int64_t maximumStamp);
// Deferred pruning is only for a caller-owned transaction that prunes before commit.
enum class OrphanPrune { Immediate, DeferWithinTransaction };
void PruneOrphanFacts(Database::Connection& db);
bool Store(Database::Connection& db,const Scope& scope,const Projection& projection,int64_t stamp,const ScopeEvidence* evidence=nullptr,OrphanPrune prune=OrphanPrune::Immediate);
void SetCoverage(Database::Connection& db,const std::set<std::string>& expected,int64_t stamp,bool stable);
Json Coverage(Database::Connection& db);
void Verify(Database::Connection& db,int64_t maximumStamp);
std::set<std::string> ScopeIndex(const Json& rows);
std::set<int64_t> NumericIndex(const Json& rows,bool signedIds=false);
inline constexpr int64_t Month=30*86400, Retry=86400;
inline constexpr size_t MaxScopes=16384;
// Fetch returns parsed, bounded data. A scope is emitted once per independent
// observation. The caller owns transport, persistence and cancellation.
template<class Fetch,class Clock,class Checkpoint,class Consume>
void Acquire(Fetch fetch,Clock clock,Checkpoint checkpoint,Consume consume,
             std::set<std::string>& expected,bool& stable){
    stable=true;
    auto get=[&](const std::string& path)->Json{checkpoint();auto body=fetch(path);checkpoint();return body;};
    auto fail=[&]{checkpoint();stable=false;};
    auto index=[&](const std::string& path)->std::set<int64_t>{
        try{return NumericIndex(get(path));}catch(const std::exception&){fail();return {};}
    };
    const std::string maps="/v2/maps?lang=en",continents="/v2/continents?lang=en";
    const auto mi=index(maps),ci=index(continents);
    for(auto id:mi)expected.insert(Scope{"map",id,0}.Key());
    for(auto id:ci)expected.insert(Scope{"continent",id,0}.Key());
    auto batches=[&](const std::string& path,const std::set<int64_t>& ids,const std::string& kind,auto onRow){
        for(auto i=ids.begin();i!=ids.end();){
            std::set<int64_t> batch;std::string query;
            while(i!=ids.end()&&batch.size()<RefreshEngine::PublicBulkIdLimit){
                if(!query.empty())query+=",";
                query+=std::to_string(*i);batch.insert(*i++);
            }
            auto stamp=clock();Json raw;
            try{raw=get(path+"&ids="+query);}catch(const std::exception&){fail();continue;}
            if(!raw.is_array()||raw.size()>250000){fail();continue;}
            auto normalized=PublicSource::Normalize(kind,&batch,raw,[](const Json& v){
                auto ids=NumericIndex(Json::array({v}));return *ids.begin();
            },[](const Json& row){return row;});
            if(!normalized.complete)stable=false;
            for(const auto& row:normalized.rows){
                Scope scope{kind,row.at("id").template get<int64_t>(),0};
                consume(scope,row,stamp);
                onRow(scope,row);
            }
        }
    };
    std::map<int64_t,std::set<int64_t>> floors;
    batches(maps,mi,"map",[](const Scope&,const Json&){});
    batches(continents,ci,"continent",[&](const Scope& scope,const Json& row){
        try{floors.emplace(scope.id,NumericIndex(row.at("floors"),true));}
        catch(const std::exception&){fail();}
    });
    for(const auto& [continent,ids]:floors)for(auto floor:ids){
        Scope scope{"floor",continent,floor};
        if(expected.size()>=MaxScopes)throw std::runtime_error("Geography scope limit");
        expected.insert(scope.Key());
        const auto stamp=clock();Json row;
        try{row=get(scope.Path());}catch(const std::exception&){fail();continue;}
        consume(scope,row,stamp);
    }
    if(index(maps)!=mi||index(continents)!=ci)stable=false;
    for(const auto& [id,ids]:floors){
        try{if(NumericIndex(get(Scope{"continent",id,0}.Path()).at("floors"),true)!=ids)stable=false;}
        catch(const std::exception&){fail();}
    }
    if(mi.empty()||ci.empty()||floors.size()!=ci.size())stable=false;
}
}
