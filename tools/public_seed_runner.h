#pragma once
// Standalone generator orchestration. Uses the runtime's native catalog
// acquisition, projection and persistence primitives. No player databases.
#include "../src/PublicSeedBootstrap.h"
#include "seed_candidate_stage.h"
#include "seed_difference_report.h"
#include <fstream>
#include <iostream>
namespace AlterEgo::PublicSeed {
namespace fs=std::filesystem;
class SeedBuilder {
    Database::Connection db_;
    Items items_;
    Catalogs catalogs_;
    References references_;
    Json groups_;
    bool geographyFinished_=false;
    std::set<std::string> geographySeen_;
    Sha256 observations_;
    SeedCancellation cancel_;
    size_t count_=0;
    uintmax_t bytes_=0;
public:
    explicit SeedBuilder(const fs::path& path,const SeedCancellation& cancel={}):db_(path.u8string(),Database::Connection::OpenMode::Create),
        items_(db_),catalogs_(db_),references_(db_,catalogs_.LegendSkills()),cancel_(cancel){
        Database::Migrate(db_,Cache::kPublicApplicationId,Cache::kPublicSchemaVersion,Cache::CreatePublicCacheSchema);
    }
    void Store(const Json& row){
        cancel_.Checkpoint();
        const auto kind=row.at("kind").get<std::string>();
        try{
            if(++count_>MaxItems*8+24)throw std::runtime_error("Too many observations");
            const auto line=row.dump()+"\n";
            if(line.size()>MaxSeedDatabaseBytes-bytes_)throw std::runtime_error("Observation budget exceeded");
            bytes_+=line.size();observations_.Update(line.data(),line.size());
            if(!groups_.is_null())throw std::runtime_error("Unexpected trailing observation");
            if(kind=="geography_scope"){
                if(geographyFinished_)throw std::runtime_error("Trailing geography observation");
                const auto scope=Geography::ParseScope(row.at("scope").get<std::string>());
                if(!geographySeen_.insert(scope.Key()).second)throw std::runtime_error("Duplicate geography scope");
                auto projection=Geography::Normalize(scope,row.at("body"));
                for(const auto& issue:projection.issues)std::cerr<<issue<<"\n";
                Database::Transaction tx(db_);Geography::Store(db_,scope,projection,RequestStamp(row));tx.Commit();
            }else if(kind=="geography_finish"){
                if(geographyFinished_)throw std::runtime_error("Duplicate geography coverage");
                auto expected=Geography::ScopeIndex(row.at("index"));
                if(!std::includes(expected.begin(),expected.end(),geographySeen_.begin(),geographySeen_.end()))throw std::runtime_error("Unexpected geography observation");
                Database::Transaction tx(db_);Geography::SetCoverage(db_,expected,RequestStamp(row),row.at("stable").get<bool>());tx.Commit();geographyFinished_=true;
            }else if(kind=="items_unavailable")items_.Skip();
            else if(kind=="begin")items_.Begin(row.at("index"),row.at("market"),row.at("request_us").get<int64_t>());
            else if(kind=="batch")items_.Batch(row);
            else if(kind=="finish")items_.Finish(row);
            else if(kind.compare(0,10,"reference_")==0&&items_.Finished()&&catalogs_.Finished())references_.Store(row);
            else if(kind=="achievement_groups"&&items_.Finished()&&catalogs_.Finished()&&references_.Finished())groups_=StoreGroups(db_,row);
            else if(!catalogs_.Finished()&&kind!="achievement_groups"&&kind.compare(0,10,"reference_")!=0)catalogs_.Store(row);
            else throw std::runtime_error("Unexpected observation sequence");
        }catch(const std::exception& e){
            throw std::runtime_error("Observation "+std::to_string(count_)+" ("+kind+"): "+e.what());
        }
    }
    Json Finish(){
        cancel_.Checkpoint();
        if(!items_.Finished()||!catalogs_.Finished()||!references_.Finished()||groups_.is_null())
            throw std::runtime_error("Incomplete observation stream");
        if(!geographySeen_.empty()&&!geographyFinished_)throw std::runtime_error("Missing geography coverage");
        VerifyLocalExclusions(db_);db_.Verify();
        Json coverage=references_.Coverage();coverage["items"]=items_.Coverage();
        for(const auto& [key,value]:catalogs_.Coverage().items())coverage[key]=value;
        coverage["achievement_groups"]=groups_;
        coverage["geography"]=Geography::Coverage(db_);
        return {{"coverage",coverage},{"observations_sha256",observations_.Finish()}};
    }
};
struct SeedResponse {int64_t stamp;Json body;};
template<class Fetch,class Consume>
void NumericBatches(const std::string& path,const std::set<uint32_t>& ids,Fetch& get,Consume consume){
    auto it=ids.begin();
    while(it!=ids.end()){
        Json batch=Json::array();std::string query;
        while(it!=ids.end()&&batch.size()<BatchLimit){
            if(!query.empty())query+=",";
            query+=std::to_string(*it);batch.push_back(*it++);
        }
        auto response=get(path+"&ids="+query);
        consume(batch,std::move(response));
    }
}
template<class Fetch,class Clock>
void AcquireSeed(SeedBuilder& sink,Fetch& get,Clock clock){
    const auto numeric=[](const Json& index){auto ids=PublicCatalog::Index(index);if(ids.size()>MaxItems)throw std::runtime_error("Index too large");return ids;};
    std::set<std::string> geographyExpected;bool geographyStable=false;
    Geography::Acquire([&](const std::string& path){return get(path).body;},clock,[]{},
        [&](const Geography::Scope& scope,const Json& body,int64_t stamp){
            sink.Store({{"kind","geography_scope"},{"scope",scope.Key()},{"body",body},{"request_us",stamp}});
        },geographyExpected,geographyStable);
    if(!geographyExpected.empty())sink.Store({{"kind","geography_finish"},{"index",geographyExpected},{"request_us",clock()},{"stable",geographyStable}});
    // Small catalogs first. The additional-catalog owner already implements
    // opening/closing index checks, schema pins, batch validation and limits.
    for(const auto& spec:AdditionalCatalog::AcquisitionSpecs){
        const std::string key=spec.dataset;
        std::cerr<<"Acquiring "<<key<<"\n";
        AdditionalCatalog::Acquired acquired;
        try{acquired=AdditionalCatalog::Acquire(key,[&](const std::string& path){return get(path).body;},clock,[]{});}
        catch(const std::runtime_error& e){
            std::cerr<<"Unavailable catalog "<<key<<": "<<e.what()<<"\n";
            sink.Store({{"kind",key},{"unavailable",true}});continue;
        }
        for(const auto& issue:acquired.issues)std::cerr<<issue<<"\n";
        sink.Store({{"kind",key},{"request_us",acquired.stamp},{"index",std::move(acquired.index)},{"rows",std::move(acquired.rows)},{"complete",acquired.complete}});
    }
    struct Base {const char* kind;const char* endpoint;std::string version;bool stringIds;};
    const std::array<Base,5> base{{{"pets","pets","",false},
        {"legends","legends",std::string("&v=")+PublicCatalog::LegendSchema,true},
        {"professions","professions",std::string("&v=")+ProfessionMetadata::Schema,true},
        {"currencies","currencies","",false},{"vault","wizardsvault/objectives","",false}}};
    for(const auto& spec:base){
        const auto key=std::string(spec.kind),path=std::string("/v2/")+spec.endpoint+"?lang=en";
        std::cerr<<"Acquiring "<<key<<"\n";
        SeedResponse opened;
        try{opened=get(path+spec.version);if(spec.stringIds)(void)SourceStringIndex(opened.body);else (void)numeric(opened.body);}
        catch(const std::exception& e){std::cerr<<key<<": "<<e.what()<<"\n";sink.Store({{"kind",key},{"unavailable",true}});continue;}
        auto tryGet=[&](const std::string& p){const auto stamp=clock();try{auto r=get(p);if(r.body.is_array())return r;throw std::runtime_error("Invalid response envelope");}
            catch(const std::exception& e){std::cerr<<key<<": "<<e.what()<<"\n";return SeedResponse{stamp,Json::array()};}};
        auto rows=tryGet(path+"&ids=all"+spec.version);
        Json record={{"kind",key},{"request_us",rows.stamp},{"index",opened.body},{"rows",rows.body}};
        if(key=="legends"){
            std::set<uint32_t> swaps;
            for(const auto& row:rows.body)try{swaps.insert(PublicCatalog::Id(row.at("swap")));}catch(const std::exception&){}
            auto skills=Json::array();int64_t skillStamp=0;
            if(swaps.size()<=BatchLimit)NumericBatches("/v2/skills?lang=en",swaps,tryGet,[&](const Json&,SeedResponse r){skillStamp=r.stamp;skills=std::move(r.body);});
            record["skills_request_us"]=skillStamp;record["skills"]=std::move(skills);
        }
        const auto closed=tryGet(path+spec.version);bool stable=false;
        try{stable=spec.stringIds?SourceStringIndex(opened.body)==SourceStringIndex(closed.body):numeric(opened.body)==numeric(closed.body);}catch(const std::exception&){}
        record["complete"]=stable;
        sink.Store(record);
    }

    auto partialGet=[&](const std::string& path)->SeedResponse{
        const auto stamp=clock();try{auto r=get(path);if(r.body.is_array())return r;throw std::runtime_error("Invalid response envelope");}catch(const std::exception& e){std::cerr<<path<<": "<<e.what()<<"\n";return {stamp,Json::array()};}
    };
    auto opened=partialGet("/v2/items?lang=en");
    std::set<uint32_t> ids;
    try{ids=numeric(opened.body);}catch(const std::exception& e){std::cerr<<"Items unavailable: "<<e.what()<<"\n";}
    if(ids.empty())sink.Store({{"kind","items_unavailable"}});
    else{
    auto market=partialGet("/v2/commerce/prices");
    Json marketIndex;
    try{(void)numeric(market.body);marketIndex=std::move(market.body);}catch(const std::exception& e){std::cerr<<"Commerce index unavailable: "<<e.what()<<"\n";}
    sink.Store({{"kind","begin"},{"request_us",opened.stamp},{"index",opened.body},{"market",marketIndex}});
    std::cerr<<"Acquiring "<<ids.size()<<" item definitions\n";
    size_t processed=0;
    NumericBatches("/v2/items?lang=en",ids,partialGet,[&](const Json& batch,SeedResponse rows){
        sink.Store({{"kind","batch"},{"request_us",rows.stamp},{"ids",batch},{"rows",std::move(rows.body)}});
        processed+=batch.size();if(processed%(BatchLimit*50)==0)std::cerr<<"Items acquired: "<<processed<<"/"<<ids.size()<<"\n";
    });
    auto closed=partialGet("/v2/items?lang=en");bool stable=false;
    try{stable=numeric(closed.body)==ids;}catch(const std::exception&){}
    sink.Store({{"kind","finish"},{"request_us",closed.stamp},{"index",opened.body},{"stable",stable}});
    }
    for(const auto* key:{"skills","traits","specializations","itemstats","colors","skins","achievements"}){
        const auto path=std::string("/v2/")+key+"?lang=en";
        auto index=partialGet(path);std::set<uint32_t> expected;
        try{expected=References::IndexFor(key,index.body);}catch(const std::exception& e){std::cerr<<key<<": "<<e.what()<<"\n";}
        if(expected.empty()){sink.Store({{"kind","reference_unavailable"},{"dataset",key}});continue;}
        std::cerr<<"Acquiring "<<expected.size()<<" "<<key<<" definitions\n";
        sink.Store({{"kind","reference_begin"},{"dataset",key},{"request_us",index.stamp},{"index",index.body}});
        NumericBatches(path,expected,partialGet,[&](const Json& batch,SeedResponse rows){
            sink.Store({{"kind","reference_batch"},{"dataset",key},{"request_us",rows.stamp},{"ids",batch},{"rows",std::move(rows.body)}});
        });
        auto end=partialGet(path);bool stable=false;
        try{stable=References::IndexFor(key,end.body)==expected;}catch(const std::exception&){}
        sink.Store({{"kind","reference_finish"},{"dataset",key},{"request_us",end.stamp},{"index",index.body},{"stable",stable}});
    }
    const std::string gp="/v2/achievements/groups?lang=en",cp="/v2/achievements/categories?lang=en";
    auto gi=partialGet(gp),g=partialGet(gp+"&ids=all"),ci=partialGet(cp),c=partialGet(cp+"&ids=all");
    bool stable=false;
    try{stable=SourceStringIndex(gi.body)==SourceStringIndex(partialGet(gp).body)&&numeric(ci.body)==numeric(partialGet(cp).body);}catch(const std::exception&){}
    sink.Store({{"kind","achievement_groups"},{"request_us",g.stamp},{"category_request_us",c.stamp},
        {"group_ids",gi.body},{"category_ids",ci.body},{"groups",std::move(g.body)},{"categories",std::move(c.body)},{"stable",stable}});

}
inline void ReadSeedObservations(const fs::path& input,SeedBuilder& sink){
    RequireSeed(RegularSeedFile(input,MaxSeedDatabaseBytes),"Invalid seed observation input");
    std::ifstream in(input,std::ios::binary);
    std::string line;
    while(std::getline(in,line))sink.Store(Untrusted::Parse(line,Untrusted::PublicApi));
    RequireSeed(in.eof()&&!in.bad(),"Cannot read seed observations");
}
// Report only verified manifest evidence, not raw payloads or private data.
// A structurally valid partial candidate is not a complete catalog.
inline void ReportCoverage(std::ostream& out,const Json& coverage){
    size_t complete=0,partial=0,unavailable=0,excluded=0;
    for(const auto& [key,entry]:coverage.items()){
        out<<"Seed coverage "<<key<<": ";
        if(ExcludedCatalog(entry)){++excluded;out<<"excluded\n";continue;}
        if(entry.is_null()){++unavailable;out<<"unavailable\n";continue;}
        const bool full=entry.at("complete").get<bool>();
        if(full)++complete;else ++partial;
        if(key=="achievement_groups"){
            out<<"groups "<<entry.at("observed_group_ids").size()<<"/"<<entry.at("group_ids").size()
                <<", categories "<<entry.at("observed_category_ids").size()<<"/"<<entry.at("category_ids").size();
        }else{
            out<<entry.at("observed_ids").size()<<"/"<<entry.at("ids").size();
        }
        out<<(full?" complete":" partial")<<"\n";
    }
    out<<"Seed catalog totals: "<<complete<<" complete, "<<partial<<" partial, "<<unavailable<<" unavailable";
    if(excluded)out<<", "<<excluded<<" excluded";
    out<<"\n";
}
inline void ReportSeedStorage(const fs::path& file){
    Database::Connection db(file.u8string(),Database::Connection::OpenMode::ReadOnly);
    std::cerr<<"SQLite page bytes: "<<db.Scalar("PRAGMA page_count")*db.Scalar("PRAGMA page_size")<<"\n";
    // dbstat is optional in SQLite builds; actual compacted file size is authoritative.
    if(sqlite3_compileoption_used("ENABLE_DBSTAT_VTAB"))try{
        auto q=db.Prepare("SELECT name,sum(pgsize) FROM dbstat GROUP BY name ORDER BY sum(pgsize) DESC,name");
        while(q.Step())std::cerr<<"Seed storage "<<q.Text(0)<<": "<<q.Integer(1)<<" bytes\n";
    }catch(const std::exception& e){std::cerr<<"SQLite dbstat unavailable: "<<e.what()<<"\n";}
    else std::cerr<<"SQLite dbstat unavailable in this build\n";
}
inline void WriteVerifiedSeedManifest(const fs::path& stage,Json m){
    const auto db=stage/Storage::Rev1::ArenaNet.filename,manifest=stage/"manifest.json";
    WriteCandidateManifest(stage,Storage::Rev1::ArenaNet,m);
    VerifyCandidateFile(db,manifest);
    VerifyStandaloneCandidate(db);
    ReportCoverage(std::cerr,m.at("coverage"));
    std::cerr<<"Verified candidate SHA-256: "<<m.at("sha256")<<"\nVerified standalone bytes: "<<m.at("bytes")<<"\n";
    ReportSeedStorage(db);
}
template<class Generate>
void BuildCandidate(const fs::path& output,Generate generate,const SeedCancellation& cancel={}){
    StageSeedOutputIfChanged(output,[&](const fs::path& stage){
        const auto db=stage/Storage::Rev1::ArenaNet.filename;
        Json evidence;
        {SeedBuilder sink(db,cancel);generate(sink);evidence=sink.Finish();}
        {Database::Connection compact(db.u8string(),Database::Connection::OpenMode::Existing);compact.Exec("VACUUM");}
        WriteVerifiedSeedManifest(stage,{{"format",1},{"scope",FullSeedScope},{"release_eligible",false},
            {"source","https://api.guildwars2.com"},{"language","en"},
            {"observations_sha256",evidence.at("observations_sha256")},{"coverage",evidence.at("coverage")},
            {"profession_schema",ProfessionMetadata::Schema}});
        return true;
    },cancel);
}

inline void TrimAdditionalCatalogs(const fs::path& file){
    Database::Connection slim(file.u8string(),Database::Connection::OpenMode::Existing);
    {Database::Transaction tx(slim);slim.Exec("DELETE FROM public_additional_snapshots WHERE dataset<>'materials'; "
        "DELETE FROM reference_metadata_snapshots WHERE dataset GLOB 'seed_additional_coverage:*' AND dataset<>'seed_additional_coverage:materials'");tx.Commit();}
    slim.Exec("VACUUM");slim.Verify();
}
// Only a verified, freshly generated full candidate is used here. Keep the
// exact same schema and all base records; cascading deletion removes only
// the 19 inactive additional datasets; materials serve the Inventory grid.
// No second API scan.
inline void DeriveStandardSeed(const fs::path& full,const fs::path& output){
    StageSeedOutput(output,[&](const fs::path& stage){
        const auto filename=Storage::Rev1::ArenaNet.filename;
        const auto source=full/filename,sourceManifest=full/"manifest.json",db=stage/filename;
        VerifyCandidateFile(source,sourceManifest);
        auto m=ReadCandidateManifest(sourceManifest);
        RequireSeed(m.at("scope")==FullSeedScope,"Standard seed requires a full-profile candidate");
        fs::copy_file(source,db);
        TrimAdditionalCatalogs(db);
        m["scope"]=StandardSeedScope;
        for(const auto* key:AdditionalCatalog::Datasets)if(!AdditionalCatalog::IncludedInStandard(key))m["coverage"][key]={{"excluded",true}};
        WriteVerifiedSeedManifest(stage,std::move(m));
    });
}
// Attach profile digests only after both native verifiers have passed.
inline void RecordArenaNetReportProfiles(SeedDifferenceReport& report,const fs::path& pair){
    const auto full=ReadCandidateManifest(pair/"full"/"manifest.json");
    const auto standard=ReadCandidateManifest(pair/"standard"/"manifest.json");
    report.data["candidate_sha256"]=full.at("sha256");
    report.data["profiles"]={{"full",full.at("sha256")},{"standard",standard.at("sha256")}};
    report.data["standard_excluded"]=Json::array();
    for(const auto* key:AdditionalCatalog::Datasets)if(!AdditionalCatalog::IncludedInStandard(key))report.data["standard_excluded"].push_back(key);
}
template<class Generate>
void BuildSeedPair(const fs::path& output,Generate generate){
    SeedDifferenceReport report(Storage::Rev1::ArenaNet);
    try{
        StageSeedOutput(output,[&](const fs::path& stage){
            BuildCandidate(stage/"full",generate);
            DeriveStandardSeed(stage/"full",stage/"standard");
            const auto filename=Storage::Rev1::ArenaNet.filename;
            std::cerr<<"Seed size comparison (compacted SQLite bytes): full "<<fs::file_size(stage/"full"/filename)
                <<", standard "<<fs::file_size(stage/"standard"/filename)<<"\n";
        });
    }catch(...){
        report.Failed("initial_generation");
        WriteSeedDifferenceReport(output,report);
        throw;
    }
    TrySeedReport(report,[&]{
        const auto full=ReadCandidateManifest(output/"full"/"manifest.json");
        report.Coverage(SummarizeArenaNetSourceCoverage(full.at("coverage")));
        report.data["observations_sha256"]=full.at("observations_sha256");
        RecordArenaNetReportProfiles(report,output);
    });
    report.data["outcome"]="candidate";
    WriteSeedDifferenceReport(output,report);
}
}
