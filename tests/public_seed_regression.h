#pragma once
// Native regression driver. Fixture JSON contains only test inputs and expected
// SQL rows; all acquisition, admission and generation run the actual seed tool.
#include "../src/Geography.h"
#include "../src/PublicSeedImport.h"
#include "../tools/public_seed_runner.h"
#include "../tools/anet_seed_refresh.h"
#include "../tools/seed_refresh_evidence.h"
#include "../tools/anet_seed_difference.h"
#include "ScratchDirectory.h"
#include <sstream>
#include <cstdlib>
#include <sqlite3.h>

namespace AlterEgo::PublicSeed::Regression {
inline void Check(bool value,const std::string& message){
    if(!value)throw std::runtime_error("Seed regression: "+message);
}
inline Json Read(const fs::path& path){
    std::ifstream in(path,std::ios::binary);
    Check(bool(in),"Cannot read "+path.u8string());
    return Json::parse(in);
}
inline void Write(const fs::path& path,const std::string& bytes){
    std::ofstream out(path,std::ios::binary|std::ios::trunc);
    out<<bytes;out.close();Check(bool(out),"Cannot write fixture");
}
struct Sql {
    sqlite3* db=nullptr;
    explicit Sql(const fs::path& path,bool writable=false){
        const int rc=sqlite3_open_v2(path.u8string().c_str(),&db,
            writable?SQLITE_OPEN_READWRITE:SQLITE_OPEN_READONLY,nullptr);
        if(rc!=SQLITE_OK){if(db)sqlite3_close(db);throw std::runtime_error("Cannot open test database");}
    }
    ~Sql(){sqlite3_close(db);}
    Sql(const Sql&)=delete;Sql& operator=(const Sql&)=delete;
    Json Rows(const std::string& sql){
        sqlite3_stmt* stmt=nullptr;
        Check(sqlite3_prepare_v2(db,sql.c_str(),-1,&stmt,nullptr)==SQLITE_OK,sql);
        struct Cleanup{sqlite3_stmt* stmt;~Cleanup(){sqlite3_finalize(stmt);}} cleanup{stmt};
        Json rows=Json::array();int rc;
        while((rc=sqlite3_step(stmt))==SQLITE_ROW){
            Json row=Json::array();
            for(int i=0;i<sqlite3_column_count(stmt);++i){
                switch(sqlite3_column_type(stmt,i)){
                case SQLITE_NULL:row.push_back(nullptr);break;
                case SQLITE_INTEGER:row.push_back(sqlite3_column_int64(stmt,i));break;
                case SQLITE_FLOAT:row.push_back(sqlite3_column_double(stmt,i));break;
                case SQLITE_TEXT:row.push_back(std::string(reinterpret_cast<const char*>(sqlite3_column_text(stmt,i)),
                    static_cast<size_t>(sqlite3_column_bytes(stmt,i))));break;
                default:throw std::runtime_error("Unexpected fixture SQL type");
                }
            }
            rows.push_back(std::move(row));
        }
        Check(rc==SQLITE_DONE,sql);return rows;
    }
    void Exec(const std::string& sql){
        char* err=nullptr;const auto rc=sqlite3_exec(db,sql.c_str(),nullptr,nullptr,&err);
        const std::string message=err?err:"";sqlite3_free(err);Check(rc==SQLITE_OK,sql+": "+message);
    }
};
inline void Expect(const fs::path& dir,const std::string& sql,const Json& expected){
    Sql db(dir/"public_anet.db");const auto actual=db.Rows(sql);
    Check(actual==expected,sql+"\nExpected "+expected.dump()+"\nActual "+actual.dump());
}
inline Json Range(int first,int last){Json a=Json::array();for(int i=first;i<=last;++i)a.push_back(i);return a;}
inline Json WithoutLast(Json rows){rows.erase(rows.end()-1);return rows;}
inline Json Append(Json a,const Json& b){for(const auto& x:b)a.push_back(x);return a;}
inline Json Change(Json row,const char* key,const Json& value){row[key]=value;return row;}
inline std::string Quote(const std::string& s){
#ifdef _WIN32
    // CTest supplies local trusted paths; reject shell metacharacters on cmd.
    Check(s.find_first_of("\"%!\r\n")==std::string::npos,"Unsupported test path");
    return "\""+s+"\"";
#else
    std::string out="'";for(char ch:s)out+=ch=='\''?"'\\''":std::string(1,ch);return out+"'";
#endif
}
// Independent checksum implementation from the already required CMake host
// tool. This is a test oracle, never used by runtime or seed generation.
inline std::string IndependentHash(const std::string& cmake,const fs::path& file,const fs::path& scratch){
    const auto result=scratch/"checksum.txt";
    const auto command=Quote(cmake)+" -E sha256sum "+Quote(file.u8string())+" > "+Quote(result.u8string());
    Check(std::system(command.c_str())==0,"Independent SHA-256 failed");
    std::ifstream in(result);std::string hash;in>>hash;Check(hash.size()==64,"Invalid independent digest");return hash;
}
struct Invocation{int code;std::string out,err;};
template<class Tool>
Invocation Invoke(Tool tool,std::vector<std::string> args){
    args.insert(args.begin(),"ae_public_seed_items");
    std::vector<char*> argv;for(auto& arg:args)argv.push_back(arg.data());
    std::ostringstream out,err;
    struct Capture{
        std::streambuf *o,*e;
        Capture(std::ostringstream& out,std::ostringstream& err):o(std::cout.rdbuf(out.rdbuf())),e(std::cerr.rdbuf(err.rdbuf())){}
        ~Capture(){std::cout.rdbuf(o);std::cerr.rdbuf(e);}
    } capture(out,err);
    const auto code=tool(static_cast<int>(argv.size()),argv.data());
    return {code,out.str(),err.str()};
}
inline void Run(const fs::path& fixturePath,const std::string& cmake,int(*tool)(int,char**)){
    TestSupport::ScratchDirectory scratch("ae-native-seed");
    const auto root=scratch.dir;
    const auto fixture=Read(fixturePath);
    const auto stamp=fixture.at("stamp").get<int64_t>();
    const auto records=fixture.at("records"),additional=fixture.at("additional");
    const auto ids=records[0]["index"],rows=records[1]["rows"];
    const auto planResult=Invoke(tool,{"--acquisition-plan"});
    Check(planResult.code==0,planResult.err);
    const auto plan=Json::parse(planResult.out);
    Check(plan.at("batch_limit")==200&&plan.at("additional").size()==20,"Acquisition plan");
    std::map<std::string,Json> specs;
    std::set<std::string> numeric;
    for(const auto& spec:plan.at("additional")){
        const auto key=spec.at("kind").get<std::string>();specs.emplace(key,spec);
        if(spec.at("numeric_batches").get<bool>())numeric.insert(key);
    }
    Check(numeric==std::set<std::string>{"recipes","homestead_decorations"},"Numeric batch contracts");
    Check(specs.at("recipes").at("version")=="&v=2022-03-09T02:00:00.000Z","Recipe schema");
    Check(specs.at("mount_types").at("version")=="&v=2025-08-29T01:00:00.000Z"&&
          specs.at("mount_skins").at("version")==specs.at("mount_types").at("version"),"Mount schema");
    const auto observationFile=root/"observations.ndjson";
    auto build=[&](const fs::path& dest,const Json& data,const Json& extras,bool success=true){
        std::string text;bool inserted=false;
        for(const auto& row:data){
            if(!inserted&&row.at("kind")=="reference_begin"){
                for(const auto& x:extras)text+=x.dump()+"\n";inserted=true;
            }
            text+=row.dump()+"\n";
        }
        Write(observationFile,text);
        auto r=Invoke(tool,{"--from-observations",observationFile.u8string(),dest.u8string()});
        Check((r.code==0)==success,"Build "+dest.u8string()+": "+r.err);
        return r;
    };
    {
        namespace G=AlterEgo::Geography;
        auto floor=[](int fid){
            Json waypoint={{"id",71},{"type","waypoint"},{"name",""},{"coord",Json::array({1.25,2.5})},{"chat_link","[&BEcAAAA=]"}};
            Json vista={{"id",72},{"type","vista"},{"coord",Json::array({3,4})},{"chat_link","[&BEgAAAA=]"}};
            Json map={{"id",91},{"name",""},{"default_floor",-1},{"points_of_interest",{{"71",waypoint},{"72",vista}}},
                {"skill_challenges",Json::array({Json{{"coord",Json::array({10,20})}},Json{{"id","0-219"},{"coord",Json::array({11,21})}}})},
                {"mastery_points",Json::array({Json{{"id",5},{"region","Tyria"},{"coord",Json::array({12,22})}}})},
                {"tasks",Json::array()}};
            return Json{{"id",fid},{"regions",{{"5",{{"id",5},{"maps",{{"91",map}}}}}}}};
        };
        const G::Scope first{"floor",1,-1},second{"floor",1,2};
        auto p=G::Normalize(first,floor(-1)),q=G::Normalize(second,floor(2));
        Check(p.complete&&q.complete&&p.entries.size()==8,"Geography source projection");
        bool waypoint=false,anonymous=false;
        for(const auto& e:p.entries){if(e.fact.Teleportable())waypoint=true;if(e.fact.kind=="hero"&&!e.fact.id)anonymous=true;}
        Check(waypoint&&anonymous,"Geography waypoint and anonymous hero");
        const G::Scope target{"floor_map",1,-1,5,91};
        auto targeted=G::Normalize(target,floor(-1)["regions"]["5"]["maps"]["91"]);
        Check(targeted.complete&&targeted.entries.size()==6&&G::ParseScope(target.Key()).Path()==target.Path(),"Targeted geography repair");
        auto altered=floor(-1);altered["regions"]["5"]["maps"]["91"]["continent_rect"]=Json::array({Json::array({1,2}),Json::array({3,4})});
        const auto changed=G::Normalize(first,altered);
        bool rect=false;for(const auto& e:changed.entries)if(e.fact.kind=="floor_map"&&e.fact.continentRect)rect=true;
        Check(rect,"Compact coordinate transform retained");
        Database::Connection db(":memory:",Database::Connection::OpenMode::Create);
        Database::Migrate(db,Cache::kPublicApplicationId,Cache::kPublicSchemaVersion,Cache::CreatePublicCacheSchema);
        {Database::Transaction tx(db);Check(G::Store(db,first,p,stamp),"Geography store");Check(G::Store(db,second,q,stamp+1),"Geography second floor");tx.Commit();}
        Check(db.Scalar("SELECT count(*) FROM geography_facts")==9&&db.Scalar("SELECT count(*) FROM geography_occurrences")==16,"Geography cross-floor fact deduplication");
        auto resolved=G::ResolveLocation(db,71,"[&BEcAAAA=]");
        Check(resolved.fact&&!resolved.ambiguous&&resolved.fact->map==91&&resolved.fact->type=="waypoint"&&
              resolved.fact->observedUs==stamp&&!resolved.fact->name,"Exact scoped destination qualification");
        auto vista=G::ResolveLocation(db,72,"[&BEgAAAA=]");
        Check(vista.fact&&vista.fact->type=="vista"&&!vista.ambiguous,"Vista is not a waypoint");
        Check(!G::ResolveLocation(db,71,"[&BEgAAAA=]").fact,"Mismatched native identity");
        // Identical IDs across different map scopes cannot establish a unique destination.
        auto conflicting=floor(2);
        auto& maps=conflicting["regions"]["5"]["maps"];
        auto moved=maps["91"];moved["id"]=92;maps.erase("91");maps["92"]=moved;
        {Database::Transaction tx(db);
         Check(G::Store(db,second,G::Normalize(second,conflicting),stamp+2),"Conflicting geography scope");
         auto ambiguous=G::ResolveLocation(db,71,"[&BEcAAAA=]");
         Check(ambiguous.ambiguous&&!ambiguous.fact,"Ambiguous location cannot choose a map");}
        auto partial=floor(-1);partial["regions"]["5"]["maps"]["91"]["points_of_interest"]["72"]["coord"]="malformed";
        auto r=G::Normalize(first,partial);Check(!r.complete,"Geography malformed optional field");
        {Database::Transaction tx(db);Check(G::Store(db,first,r,stamp+2),"Geography partial store");Check(!G::Store(db,first,p,stamp),"Geography stale rejection");tx.Commit();}
        Check(G::Read(db,first).size()==8&&db.Scalar("SELECT count(*) FROM geography_facts WHERE source_id='72' AND x=3")==1,"Geography prior coordinates retained");
        {Database::Transaction tx(db);G::Store(db,first,p,stamp+3);}
        Check(G::ReadState(db,first).observed==stamp+2,"Geography rollback");
        G::Verify(db,stamp+10);
        {Database::Transaction tx(db);db.Exec("UPDATE geography_facts SET chat_link='[&BEgAAAA=]' WHERE source_id='71'");
         bool rejected=false;try{G::Verify(db,stamp+10);}catch(const std::exception&){rejected=true;}
         Check(rejected,"Geography hostile link rejection");}
        auto data=Json::array({
            Json{{"kind","geography_scope"},{"scope",first.Key()},{"body",floor(-1)},{"request_us",stamp}},
            Json{{"kind","geography_scope"},{"scope",second.Key()},{"body",floor(2)},{"request_us",stamp+1}},
            Json{{"kind","geography_finish"},{"index",Json::array({first.Key(),second.Key()})},{"stable",true},{"request_us",stamp+2}}});
        for(const auto& record:records)data.push_back(record);
        const auto dest=root/"geography-seed";
        build(dest,data,additional);
        Check(Read(dest/"manifest.json")["coverage"]["geography"]["complete"]==true,"Geography seed coverage");
        Expect(dest,"SELECT count(*) FROM geography_facts",Json::parse("[[9]]"));
        {
            Database::Connection imported(":memory:",Database::Connection::OpenMode::Create);
            Database::Migrate(imported,Cache::kPublicApplicationId,Cache::kPublicSchemaVersion,Cache::CreatePublicCacheSchema);
            const auto report=ImportCompatibleSeed(imported,dest/"public_anet.db");
            Check(report.at("geography").supported&&!report.at("geography").failed&&report.at("geography").inserted==2,"Geography scopes imported");
            Database::Connection original((dest/"public_anet.db").u8string(),Database::Connection::OpenMode::ReadOnly);
            Check(G::Coverage(imported)==G::Coverage(original),"Geography original scope/occurrence coverage changed");
            G::Verify(imported,stamp+10);
            const auto repeat=ImportCompatibleSeed(imported,dest/"public_anet.db");
            Check(repeat.at("geography").retained==2&&repeat.at("geography").inserted==0&&repeat.at("geography").updated==0,"Repeated geography import wrote scopes");
            Check(G::Coverage(imported)==G::Coverage(original),"Repeated geography import changed evidence");
            Database::Connection mixed(":memory:",Database::Connection::OpenMode::Create);
            Database::Migrate(mixed,Cache::kPublicApplicationId,Cache::kPublicSchemaVersion,Cache::CreatePublicCacheSchema);
            {Database::Transaction tx(mixed);
             G::Store(mixed,first,changed,stamp-2);
             G::Store(mixed,second,G::Normalize(second,conflicting),stamp-1);
             tx.Commit();}
            const auto merged=ImportCompatibleSeed(mixed,dest/"public_anet.db");
            Check(merged.at("geography").updated==2&&!merged.at("geography").failed,"Mixed geography import did not replace older scopes");
            G::Verify(mixed,stamp+10);
            Check(G::Coverage(mixed)==G::Coverage(original),"Mixed geography import changed evidence");
            Check(mixed.Scalar("SELECT count(*) FROM geography_facts")==original.Scalar("SELECT count(*) FROM geography_facts"),"Deferred geography pruning retained orphan facts");
        }
        // Both current public owners are Rev 1. Reject the retired identity
        // and mixed Wiki DDL even when somebody relabels the file as ArenaNet.
        const auto retired=root/"retired.db";fs::copy_file(dest/"public_anet.db",retired);
        {Sql old(retired,true);old.Exec("PRAGMA application_id=0x41453150; CREATE TABLE wiki_event_observation(singleton INTEGER PRIMARY KEY) STRICT;");}
        Database::Connection destination(":memory:",Database::Connection::OpenMode::Create);
        Database::Migrate(destination,Cache::kPublicApplicationId,Cache::kPublicSchemaVersion,Cache::CreatePublicCacheSchema);
        for(int id:{Storage::Rev1::RetiredPublicApplicationId,Cache::kPublicApplicationId}){
            {Sql old(retired,true);old.Exec("PRAGMA application_id="+std::to_string(id));}
            bool rejected=false;try{ImportCompatibleSeed(destination,retired);}catch(const std::exception&){rejected=true;}
            Check(rejected&&destination.Scalar("SELECT count(*) FROM geography_facts")==0,"Retired mixed seed admitted");
        }
        {
            bool rejected=false;
            try{Database::Connection old((dest/"public_anet.db").u8string(),Database::Connection::OpenMode::ReadOnly,
                    Database::Connection::ExpectedSchema{Storage::Rev1::RetiredPublicApplicationId,1});}
            catch(const Database::Error&){rejected=true;}
            Check(rejected,"Retired owner admitted new seed");
        }
        const auto pair=root/"geography-pair";
        const auto result=Invoke(tool,{"--from-observations-pair",observationFile.u8string(),pair.u8string()});
        Check(result.code==0,result.err);
        Expect(pair/"standard","SELECT count(*) FROM geography_occurrences",Json::parse("[[16]]"));
        Check(Read(pair/"standard"/"manifest.json")["coverage"]["geography"]==Read(pair/"full"/"manifest.json")["coverage"]["geography"],"Geography profile parity");
    }
    const auto output=root/"valid";
    const auto initial=build(output,records,additional);
    Check(initial.err.find("Seed coverage achievements: 2/2 complete")!=std::string::npos&&
          initial.err.find("Seed coverage achievement_groups: groups 1/1, categories 1/1 complete")!=std::string::npos&&
          initial.err.find("Seed catalog totals: 34 complete, 0 partial, 1 unavailable")!=std::string::npos,"Verified coverage report");
    const auto manifest=Read(output/"manifest.json"),coverage=manifest.at("coverage");
    Check(manifest.at("release_eligible")==false&&manifest.at("scope")=="public-reference-catalogs","Manifest scope");
    Check(IndependentHash(cmake,output/"public_anet.db",root)==manifest.at("sha256"),"Independent database digest");
    Check(coverage["currencies"]["ids"]==Json::array({1,2})&&coverage["legends"]["skill_ids"]==Json::array({100})&&
          coverage["legends"]["skills_request_us"]==stamp+5&&coverage["skins"]["ids"]==Json::array({42,43})&&
          coverage["achievement_groups"]["category_ids"]==Json::array({1})&&coverage["items"]["closed_us"]==stamp+2&&
          coverage["achievements"]["ids"]==Json::array({1,2}),"Manifest source coverage");
    {
        Sql db(output/"public_anet.db");
        for(const auto& test:fixture.at("sqlChecks")){
            const auto sql=test.at("sql").get<std::string>();const auto actual=db.Rows(sql);
            Check(actual==test.at("expected"),sql+"\nExpected "+test.at("expected").dump()+"\nActual "+actual.dump());
        }
        const auto metadata=Json::parse(db.Rows("SELECT optional_metadata FROM reference_items WHERE id=6")[0][0].get<std::string>());
        Check(metadata.at("flags")==rows[5]["flags"]&&metadata.at("game_types")==rows[5]["game_types"],"Item source fields");
    }

    // The standalone verifier must not admit definitions that the canonical
    // importer rejects for missing record-level source evidence.
    {
        const auto missing=root/"missing-skill-watermark.db";
        fs::copy_file(output/"public_anet.db",missing);
        {Sql db(missing,true);db.Exec("DELETE FROM reference_record_watermarks WHERE dataset='skill_cache' AND id=(SELECT min(id) FROM reference_skills)");}
        Check(Invoke(tool,{"--verify-db",missing.u8string()}).code!=0,"Standalone verifier accepted missing skill evidence");
        Database::Connection target(":memory:",Database::Connection::OpenMode::Create);
        Database::Migrate(target,Cache::kPublicApplicationId,Cache::kPublicSchemaVersion,Cache::CreatePublicCacheSchema);
        const auto report=ImportCompatibleSeed(target,missing);
        Check(report.at("skills").rejected==1,"Canonical importer did not isolate missing skill evidence");
    }
    // Exercise the item-specific adapter independently of coverage.
    {
        const auto candidate=root/"compatible-items.db";
        fs::copy_file(output/"public_anet.db",candidate);
        {Sql db(candidate,true);db.Exec("ALTER TABLE reference_items ADD COLUMN future_field TEXT; CREATE TABLE future_catalog(id INTEGER PRIMARY KEY) STRICT;");}
        Database::Connection target(":memory:",Database::Connection::OpenMode::Create);
        Database::Migrate(target,Cache::kPublicApplicationId,Cache::kPublicSchemaVersion,Cache::CreatePublicCacheSchema);
        const auto newer=stamp+100000;
        auto local=rows.at(0);local["name"]="Newer local";auto only=local;only["id"]=999999;only["name"]="Local only";
        auto older=rows.at(1);older["name"]="Older local";
        {Database::Transaction tx(target);
         Cache::StoreItemSnapshot(target,Cache::ItemDataset::Details,Json::array({local,only}),newer);
         Cache::StoreItemSnapshot(target,Cache::ItemDataset::Details,Json::array({older}),stamp-1);
         // Item definitions and flags have independent freshness watermarks.
         auto flag=target.Prepare("UPDATE reference_record_watermarks SET request_at=? WHERE dataset='native_item_flags' AND id=?");
         flag.Bind(1,stamp-1);flag.Bind(2,PublicCatalog::ItemIdentity(local));flag.Execute();
         auto retry=target.Prepare("INSERT INTO public_reference_failures VALUES('items',?,?)");
         retry.Bind(1,PublicCatalog::ItemIdentity(rows.at(1)));retry.Bind(2,stamp-1);retry.Execute();tx.Commit();}
        const auto report=ImportItemDetails(target,candidate);
        Check(report.supported&&report.inserted==rows.size()-2&&report.updated==1&&report.retained==1&&report.rejected==0,"Mixed freshness item import");
        Check(target.Scalar("SELECT count(*) FROM reference_items")==static_cast<int64_t>(rows.size()+1),"Missing/local-only item retention");
        Check(target.Scalar(("SELECT count(*) FROM reference_items WHERE name='Newer local' AND verified_at="+std::to_string(newer)).c_str())==1,"Newer local item lost");
        const auto flagSql="SELECT request_at FROM reference_record_watermarks WHERE dataset='native_item_flags' AND id="+std::to_string(PublicCatalog::ItemIdentity(local));
        {Database::Connection source(candidate.u8string(),Database::Connection::OpenMode::ReadOnly);
         Check(target.Scalar(flagSql.c_str())==source.Scalar(flagSql.c_str()),"Retained item lost independent incoming flag evidence");}
        Check(target.Scalar("SELECT count(*) FROM public_reference_failures")==1,"Import cleared local retry");
        Check(target.Scalar("SELECT count(*) FROM public_item_index")==0,"Item detail import claimed index coverage");
        auto repeat=ImportItemDetails(target,candidate);
        Check(repeat.supported&&repeat.inserted==0&&repeat.updated==0&&repeat.retained==rows.size(),"Repeated item import");
        {Sql db(candidate,true);db.Exec("PRAGMA user_version=2; CREATE TABLE public_seed_dataset_revisions(dataset TEXT PRIMARY KEY,revision INTEGER NOT NULL) STRICT; INSERT INTO public_seed_dataset_revisions VALUES('item_details',1);");}
        Check(ImportItemDetails(target,candidate).supported,"Explicit forward representation");
        {Sql db(candidate,true);db.Exec("UPDATE public_seed_dataset_revisions SET revision=2");}
        Check(!ImportItemDetails(target,candidate).supported,"Unsupported item representation admitted");
        {Sql db(candidate,true);db.Exec("UPDATE public_seed_dataset_revisions SET revision=1; UPDATE reference_items SET optional_metadata='invalid' WHERE id="+std::to_string(PublicCatalog::ItemIdentity(rows.at(0))));}
        repeat=ImportItemDetails(target,candidate);
        Check(repeat.supported&&repeat.rejected==1&&repeat.retained==rows.size()-1,"Malformed item isolation");
        bool cancelled=false;
        try{ImportItemDetails(target,candidate,{[](void*) noexcept{return true;},nullptr});}
        catch(const std::runtime_error&){cancelled=true;}
        Check(cancelled,"Cancelled import accepted");
    }

    {
        Database::Connection target(":memory:",Database::Connection::OpenMode::Create);
        Database::Migrate(target,Cache::kPublicApplicationId,Cache::kPublicSchemaVersion,Cache::CreatePublicCacheSchema);
        const auto report=ImportCompatibleSeed(target,output/"public_anet.db");
        for(const char* key:{"item_details","item_coverage","skills","traits","specializations","itemstats","colors","achievements","achievement_groups","currencies","pets","legends","vault","skins","professions","geography","mount_types","recipes"})
            Check(report.at(key).supported&&report.at(key).rejected==0,std::string("Compatible dataset ")+key);
        for(const char* table:{"reference_items","public_item_index","public_upgrade_items","commerce_skin_items","commerce_vendor_prices","commerce_item_name_ids","reference_skills","reference_traits","reference_specializations","reference_itemstats","reference_dyes","achievement_definitions","achievement_groups","native_currencies","public_pets","public_pet_skills","public_legends","public_legend_utilities","public_vault_objectives","skins","skin_flags","skin_extra_snapshots","public_professions","public_profession_extra_snapshots","public_additional_definitions"}){
            Database::Connection original((output/"public_anet.db").u8string(),Database::Connection::OpenMode::ReadOnly);
            const auto sql=std::string("SELECT count(*) FROM ")+table;
            Check(target.Scalar(sql.c_str())==original.Scalar(sql.c_str()),std::string("Imported row parity ")+table);
        }
        Check(PublicCatalog::Fresh(target,"public_item_discovery")>0&&PublicCatalog::Fresh(target,"public_upgrades")>0&&PublicCatalog::Fresh(target,"commerce_item_map")>0,"Item coverage did not establish incremental readiness");
        auto mount=AdditionalCatalog::Read(target,"mount_types");
        Check(mount.stamp>0&&!mount.definitions.empty(),"Missing mount fixture");
        auto localMount=AdditionalCatalog::Decode("mount_types",mount.definitions.front());localMount["name"]="Newer local mount";
        {Database::Transaction tx(target);AdditionalCatalog::Store(target,"mount_types",Json::array({localMount.at("id")}),Json::array({localMount}),mount.observed+100000,false);tx.Commit();}
        const auto recipesBefore=AdditionalCatalog::Read(target,"recipes");
        ImportTimings firstRepeat,secondRepeat;
        auto repeat=ImportCompatibleSeed(target,output/"public_anet.db",{},&firstRepeat);
        Check(AdditionalCatalog::Stamp(target,"mount_types")==mount.stamp,"Complete coverage was not retained");
        const auto before=target.Scalar("SELECT total_changes()");
        (void)ImportCompatibleSeed(target,output/"public_anet.db",{},&secondRepeat);
        Check(secondRepeat.datasetChanges.at("mount_types")==0&&secondRepeat.datasetChanges.at("recipes")==0,
            "Unchanged typed catalog coverage wrote rows");
        Check(secondRepeat.datasetChanges.at("item_details")==0&&secondRepeat.datasetChanges.at("item_coverage")==0&&
            secondRepeat.datasetChanges.at("skins")==0,"Unchanged item/skin catalog wrote rows");
        Check(secondRepeat.rowChanges==target.Scalar("SELECT total_changes()")-before,
            "Import-only change instrumentation does not match SQLite");
        auto after=AdditionalCatalog::Read(target,"mount_types");
        const auto recipesAfter=AdditionalCatalog::Read(target,"recipes");
        Check(recipesBefore.stamp==recipesAfter.stamp&&recipesBefore.observed==recipesAfter.observed&&
            recipesBefore.recordStamps==recipesAfter.recordStamps&&recipesBefore.definitions.size()==recipesAfter.definitions.size(),"Repeated typed catalog changed coverage");
        for(size_t i=0;i<recipesBefore.definitions.size();++i)
            Check(recipesBefore.definitions[i].id==recipesAfter.definitions[i].id&&
                recipesBefore.definitions[i].values==recipesAfter.definitions[i].values,"Repeated typed catalog changed values");
        Check(after.observed==mount.observed+100000&&AdditionalCatalog::Stamp(target,"mount_types")==mount.stamp&&AdditionalCatalog::Decode("mount_types",after.definitions.front()).at("name")=="Newer local mount","Older complete catalog evidence or newer record lost");
        for(const char* key:{"skills","traits","specializations","itemstats","colors","achievements","mount_types","recipes"})
            Check(repeat.at(key).inserted==0&&repeat.at(key).updated==0,std::string("Idempotent import ")+key);
    }

    // Actual old-format shape (no geography), explicit newer representation,
    // isolated malformed fields, untrusted objects and transaction cancellation.
    {
        auto legacy=root/"legacy.db";fs::copy_file(output/"public_anet.db",legacy);
        {Sql db(legacy,true);db.Exec("DROP TABLE geography_occurrences; DROP TABLE geography_facts; DROP TABLE geography_scopes; DROP TABLE geography_expected; DROP TABLE geography_catalog;");}
        Database::Connection target(":memory:",Database::Connection::OpenMode::Create);
        Database::Migrate(target,Cache::kPublicApplicationId,Cache::kPublicSchemaVersion,Cache::CreatePublicCacheSchema);
        auto report=ImportCompatibleSeed(target,legacy);
        Check(!report.at("geography").supported&&report.at("item_details").inserted==rows.size()&&report.at("skills").inserted>0,"Legacy missing geography blocked compatible rows");
        const auto future=root/"future.db";fs::copy_file(output/"public_anet.db",future);
        {Sql db(future,true);db.Exec("PRAGMA user_version=2; CREATE TABLE public_seed_dataset_revisions(dataset TEXT PRIMARY KEY,revision INTEGER NOT NULL) STRICT; INSERT INTO public_seed_dataset_revisions VALUES('item_details',1),('skills',1),('traits',2),('future_catalog',1); ALTER TABLE reference_skills ADD COLUMN future_column TEXT; CREATE TABLE future_catalog(id INTEGER PRIMARY KEY) STRICT;");}
        Database::Connection futureTarget(":memory:",Database::Connection::OpenMode::Create);
        Database::Migrate(futureTarget,Cache::kPublicApplicationId,Cache::kPublicSchemaVersion,Cache::CreatePublicCacheSchema);
        report=ImportCompatibleSeed(futureTarget,future);
        Check(report.at("item_details").inserted==rows.size()&&report.at("skills").inserted>0&&!report.at("traits").supported&&futureTarget.Scalar("SELECT count(*) FROM reference_traits")==0,"Future dataset revision isolation");
        {Sql db(future,true);db.Exec("CREATE VIEW hostile_seed AS SELECT * FROM reference_items;");}
        bool hostile=false;try{ImportCompatibleSeed(futureTarget,future);}catch(const std::exception&){hostile=true;}
        Check(hostile,"Executable seed object admitted");
        Database::Connection interrupted(":memory:",Database::Connection::OpenMode::Create);
        Database::Migrate(interrupted,Cache::kPublicApplicationId,Cache::kPublicSchemaVersion,Cache::CreatePublicCacheSchema);
        const SeedCancellation stop{[](void* p)noexcept{
            try{return static_cast<Database::Connection*>(p)->Scalar("SELECT count(*) FROM reference_items")>0;}catch(...){return true;}
        },&interrupted};
        bool cancelled=false;try{ImportCompatibleSeed(interrupted,output/"public_anet.db",stop);}catch(const std::exception&){cancelled=true;}
        Check(cancelled&&interrupted.Scalar("SELECT count(*) FROM reference_items")==0,"Mid-import cancellation did not roll back");
    }
    Json responses=Json::object();
    auto bulk=[&](const std::string& path,const Json& index,const Json& definitions,const std::string& version="",bool batched=false){
        responses[path+version]=index;
        if(!batched){responses[path+"&ids=all"+version]=definitions;return;}
        std::vector<uint32_t> sorted=index.get<std::vector<uint32_t>>();std::sort(sorted.begin(),sorted.end());
        for(size_t start=0;start<sorted.size();start+=200){
            std::string query;std::set<uint32_t> batch;
            for(size_t i=start;i<std::min(start+200,sorted.size());++i){
                if(!query.empty())query+=",";query+=std::to_string(sorted[i]);batch.insert(sorted[i]);
            }
            Json result=Json::array();for(const auto& r:definitions)if(batch.count(r.at("id").get<uint32_t>()))result.push_back(r);
            responses[path+"&ids="+query+version]=result;
        }
    };
    bulk("/v2/items?lang=en",ids,rows,"",true);responses["/v2/commerce/prices"]=records[0]["market"];
    for(size_t i=3;i<8;++i){
        const auto& r=records[i];const auto key=r.at("kind").get<std::string>();
        const auto endpoint=key=="vault"?"wizardsvault/objectives":key;
        const auto version=key=="legends"?"&v="+plan.at("legend_schema").get<std::string>():
            key=="professions"?"&v="+plan.at("profession_schema").get<std::string>():"";
        bulk("/v2/"+endpoint+"?lang=en",r.at("index"),r.at("rows"),version);
        if(key=="legends")responses["/v2/skills?lang=en&ids=100"]=r.at("skills");
    }
    for(const auto& r:additional){
        const auto key=r.at("kind").get<std::string>();const auto& spec=specs.at(key);
        const auto path="/v2/"+spec.at("endpoint").get<std::string>()+"?lang=en";
        const auto version=spec.at("version").get<std::string>();
        if(key=="homestead_decorations"){
            Json entries=Json::array();for(int i=1;i<=201;++i)entries.push_back(Change(r.at("rows")[0],"id",i));
            bulk(path,Range(1,201),entries,version,true);
        }else bulk(path,r.at("index"),r.at("rows"),version,spec.at("numeric_batches").get<bool>());
    }
    for(const auto& r:records)if(r.at("kind")=="reference_batch")
        bulk("/v2/"+r.at("dataset").get<std::string>()+"?lang=en",r.at("ids"),r.at("rows"),"",true);
    const auto group=records.back();
    bulk("/v2/achievements/groups?lang=en",group.at("group_ids"),group.at("groups"));
    bulk("/v2/achievements/categories?lang=en",group.at("category_ids"),group.at("categories"));
    const auto replayInput=root/"responses.json";
    auto replay=[&](const fs::path& dest,const Json& data){
        Write(replayInput,data.dump());auto r=Invoke(tool,{"--replay",replayInput.u8string(),dest.u8string()});
        Check(r.code==0,"Replay "+dest.u8string()+": "+r.err);return Read(dest/"manifest.json").at("coverage");
    };
    const auto replayCoverage=replay(root/"native-replay",responses);
    for(const auto& [key,value]:coverage.items())for(const auto* field:{"ids","skill_ids","group_ids","category_ids"})
        if(value.contains(field))Check(replayCoverage.at(key).at(field)==(key=="homestead_decorations"&&std::string(field)=="ids"?Range(1,201):value.at(field)),"Replay coverage "+key+"/"+field);
    for(bool bulkUnavailable:{true,false}){
        auto failed=responses;
        if(bulkUnavailable)for(const auto* path:{"/v2/items?lang=en","/v2/skills?lang=en","/v2/colors?lang=en"})failed.erase(path);
        else failed.erase("/v2/commerce/prices");
        const auto dest=root/(bulkUnavailable?"unavailable-bulk":"unavailable-market");
        const auto cov=replay(dest,failed);
        Check(cov["pets"]["complete"]==true&&cov["traits"]["complete"]==true,"Independent catalog lost");
        if(bulkUnavailable){
            Check(cov["items"].is_null()&&cov["skills"].is_null()&&cov["colors"].is_null(),"Unavailable index claimed");
            Expect(dest,"SELECT id FROM reference_skills",Json::parse("[[100]]"));
        }else{
            Check(cov["items"]["complete"]==false&&cov["items"]["observed_ids"]==coverage["items"]["observed_ids"],"Market index loss");
            Expect(dest,"SELECT count(*) FROM commerce_skin_items",Json::parse("[[0]]"));
        }
    }
    {
        auto data=records;data.back()["category_ids"]=Json::array({1,2});data.back()["categories"]=Json::array({{{"id",2},{"name","Independent"},{"achievements",Json::array()}}});
        const auto dest=root/"partial-groups";build(dest,data,additional);
        auto cov=Read(dest/"manifest.json").at("coverage").at("achievement_groups");
        Check(cov["complete"]==false&&cov["observed_group_ids"]==Json::array({"group"})&&cov["observed_category_ids"]==Json::array({2}),"Partial group evidence");
        Expect(dest,"SELECT category_id FROM achievement_group_categories",Json::parse("[[1]]"));
        Expect(dest,"SELECT count(*) FROM reference_freshness WHERE dataset='ach_groups'",Json::parse("[[0]]"));
    }
    {
        auto data=records;data[9]["rows"][0]["name"]="";const auto dest=root/"independent";build(dest,data,additional);
        Check(Read(dest/"manifest.json")["coverage"]["skills"]["ids"]==Json::array({100,101,102}),"Independent skill index");
        Expect(dest,"SELECT id FROM reference_skills ORDER BY id",Json::parse("[[100],[101],[102]]"));
        Expect(dest,"SELECT request_at FROM reference_record_watermarks WHERE dataset='skill_cache' AND id=100",Json::array({Json::array({stamp+11})}));
        Expect(dest,"SELECT name FROM reference_skills WHERE id=100",Json::parse("[[\"\"]]"));
    }
    std::vector<Json> invalid{
        WithoutLast(records),Json::array({records[0],Change(records[1],"rows",WithoutLast(rows)),records[2]}),
        Json::array({records[0],records[1],records[1],records[2]}),Json::array({records[0],records[1],Change(records[2],"index",WithoutLast(ids))}),
        Append(records,Json::array({records.back()})),records};
    invalid.back().insert(invalid.back().begin()+10,records[9]);
    for(size_t i=0;i<invalid.size();++i){const auto dest=root/("invalid"+std::to_string(i));build(dest,invalid[i],additional,false);Check(!fs::exists(dest),"Invalid output retained");}
    auto wrongAdditional=additional;wrongAdditional[0]["rows"]=Json::object();
    std::vector<Json> invalidAdditional{WithoutLast(additional),Append(additional,Json::array({additional.back()})),wrongAdditional};
    for(size_t i=0;i<invalidAdditional.size();++i){const auto dest=root/("invalid-additional"+std::to_string(i));build(dest,records,invalidAdditional[i],false);Check(!fs::exists(dest),"Invalid additional output retained");}
    {
        auto extras=additional;auto& mount=extras[1];mount["index"]=Json::array({3,3,4,5});
        mount["rows"]=Append(Append(mount["rows"],mount["rows"]),Json::array({{{"id",4},{"name","Conflict A"}},{{"id",4},{"name","Conflict B"}},{{"id",5},{"name",42}}}));
        const auto dest=root/"partial-additional";build(dest,records,extras);
        auto cov=Read(dest/"manifest.json")["coverage"]["mount_skins"];
        Check(cov["ids"]==Json::array({3,4,5})&&cov["observed_ids"]==Json::array({3})&&cov["complete"]==false,"Partial duplicate normalization");
        Expect(dest,"SELECT id FROM public_additional_definitions WHERE dataset='mount_skins'",Json::parse("[[\"3\"]]"));
        Expect(dest,"SELECT complete FROM public_additional_snapshots WHERE dataset='mount_skins'",Json::parse("[[0]]"));
        extras=additional;extras[0]={{"kind","mount_types"},{"unavailable",true}};
        const auto skipped=root/"unavailable-additional";build(skipped,records,extras);
        Check(Read(skipped/"manifest.json")["coverage"]["mount_types"].is_null(),"Unavailable mount claimed");
        Expect(skipped,"SELECT count(*) FROM public_additional_snapshots WHERE dataset='mount_types'",Json::parse("[[0]]"));
    }
    {
        auto data=records;data[1]["rows"]=Append(WithoutLast(rows),Json::array({rows[0]}));data[9]["rows"]=WithoutLast(data[9]["rows"]);
        data[21]["rows"][0]["base_rgb"]=Json::array({1,2,999});
        const auto dest=root/"partial-base";build(dest,data,additional);auto cov=Read(dest/"manifest.json").at("coverage");
        for(const auto& [key,absent]:std::map<std::string,int>{{"items",7},{"skills",102},{"colors",0}}){
            const auto& observed=cov[key]["observed_ids"];
            Check(cov[key]["complete"]==false&&std::find(observed.begin(),observed.end(),Json(absent))==observed.end(),"Partial base coverage "+key);
        }
        Expect(dest,"SELECT count(*) FROM reference_items",Json::parse("[[6]]"));
        Expect(dest,"SELECT count(*) FROM reference_freshness WHERE dataset IN ('public_item_discovery','public_upgrades','commerce_item_map','public_dyes')",Json::parse("[[0]]"));
    }
    {
        auto data=records;data[3]["index"]=Json::array({1,1,2});data[3]["rows"]=Append(Append(data[3]["rows"],data[3]["rows"]),Json::array({{{"id",2},{"name",nullptr}}}));
        data[4]["skills"]=Json::array();data[5]["rows"]=WithoutLast(data[5]["rows"]);
        data[6]["rows"]=Json::array({{{"id",1},{"order",1}},records[6]["rows"][1]});
        data[7]={{"kind","vault"},{"unavailable",true}};
        const auto dest=root/"partial-small";build(dest,data,additional);auto cov=Read(dest/"manifest.json").at("coverage");
        Check(cov["pets"]["observed_ids"]==Json::array({1})&&cov["pets"]["complete"]==false&&
            cov["legends"]["observed_ids"]==Json::array()&&cov["legends"]["complete"]==false&&
            cov["professions"]["observed_ids"].size()==8&&cov["professions"]["complete"]==false&&
            cov["currencies"]["observed_ids"]==Json::array({2})&&cov["currencies"]["complete"]==false&&cov["vault"].is_null(),"Partial small catalog coverage");
    }
    // Identical duplicate achievement index IDs are not conflicting definitions.
    {
        auto data=records;for(auto& r:data)if(r.value("dataset",std::string{})=="achievements"&&r.contains("index"))r["index"].push_back(1);
        const auto dest=root/"duplicate-achievement-index";build(dest,data,additional);
        auto cov=Read(dest/"manifest.json")["coverage"]["achievements"];
        Check(cov["complete"]==true&&cov["ids"]==Json::array({1,2}),"Duplicate achievement index lost coverage");
    }
    // Valid -1 sentinel and valid independent row survive a malformed optional field.
    {
        auto data=records;for(auto& r:data)if(r.value("dataset",std::string{})=="achievements"){
            if(r.at("kind")=="reference_batch"){r["ids"].push_back(3);auto bad=r["rows"][0];bad["id"]=3;bad["point_cap"]=-2;r["rows"].push_back(bad);}
            else r["index"].push_back(3);
        }
        const auto dest=root/"partial-achievements";const auto result=build(dest,data,additional);auto cov=Read(dest/"manifest.json")["coverage"]["achievements"];
        Check(result.err.find("Seed coverage achievements: 2/3 partial")!=std::string::npos&&result.err.find("Seed catalog totals: 33 complete, 1 partial, 1 unavailable")!=std::string::npos,"Partial coverage report");
        Check(cov["complete"]==false&&cov["observed_ids"]==Json::array({1,2}),"Achievement per-ID isolation");
        Expect(dest,"SELECT id,point_cap FROM achievement_definitions ORDER BY id",Json::parse("[[1,-1],[2,null]]"));
        Expect(dest,"SELECT count(*) FROM reference_freshness WHERE dataset='ach_name_index_verified'",Json::parse("[[0]]"));
    }
    auto verify=[&](const fs::path& dir,std::vector<std::string> tail={}){
        std::vector<std::string> args{"--verify",(dir/"public_anet.db").u8string(),(dir/"manifest.json").u8string()};
        args.insert(args.end(),tail.begin(),tail.end());return Invoke(tool,args);
    };
    // One observation stream produces two independently admitted Rev 1 profiles.
    build(root/"pair-input",records,additional);
    const auto pair=root/"pair";
    const auto pairResult=Invoke(tool,{"--from-observations-pair",observationFile.u8string(),pair.u8string()});
    Check(pairResult.code==0,pairResult.err);
    const auto full=pair/"full",standard=pair/"standard";
    Check(verify(full).code==0&&verify(standard).code==0,"Paired seed verification");
    const auto fm=Read(full/"manifest.json"),sm=Read(standard/"manifest.json");
    Check(sm.at("scope")=="public-reference-catalogs-standard"&&fm.at("observations_sha256")==sm.at("observations_sha256"),"Seed profile provenance");
    Check(pairResult.err.find("19 excluded")!=std::string::npos,"Standard exclusion report");
    size_t excluded=0;
    for(const auto& [key,value]:fm.at("coverage").items()){
        const auto& sv=sm.at("coverage").at(key);
        if(sv==Json{{"excluded",true}})++excluded;
        else Check(sv==value,"Base coverage drift: "+key);
    }
    Check(excluded==19&&sm.at("coverage").at("materials")==fm.at("coverage").at("materials"),"Standard must retain material categories");
    auto reportFor=[&](const fs::path& path){
        auto report=Read(SeedDiagnosticsDirectory(path)/"report.json");
        Check(!report.value("report_error",false),"Difference report comparison failed: "+report.dump());
        return report;
    };
    auto hasChange=[](const Json& report,const char* dataset,int id,const char* change){
        for(const auto& row:report.at("changes"))
            if(row.at("dataset")==dataset&&row.at("id")==id&&row.at("change")==change)return true;
        return false;
    };
    const auto initialReport=reportFor(pair);
    Check(initialReport.at("outcome")=="candidate"&&initialReport.at("historical_comparison")==false&&initialReport.at("changes").empty()&&
        initialReport.at("profiles").at("full")==fm.at("sha256")&&initialReport.at("profiles").at("standard")==sm.at("sha256"),
        "Initial difference report invented history or lost profile identity");
    {
        const auto baselineDigest=fm.at("sha256").get<std::string>();
        auto old=Invoke(tool,{"--refresh-from-observations-pair",full.u8string(),observationFile.u8string(),(root/"unchanged").u8string()});
        Check(old.code==SeedUnchangedExit&&!fs::exists(root/"unchanged"),"Equal observations replaced the seed: "+old.err);
        const auto unchanged=reportFor(root/"unchanged");
        Check(unchanged.at("outcome")=="no_newer_evidence"&&unchanged.at("historical_comparison")==true&&
            unchanged.at("changes").empty()&&unchanged.at("retained_sha256")==baselineDigest,
            "Equal acquisition not distinguished from outage");
        auto refresh=[&](const Json& data,const Json& extras,const fs::path& baseline,const fs::path& dest){
            std::string body;
            bool inserted=false;
            for(const auto& row:data){
                if(!inserted&&(row.at("kind")=="reference_begin"||row.at("kind")=="reference_unavailable")){
                    for(const auto& extra:extras)body+=extra.dump()+"\n";
                    inserted=true;
                }
                body+=row.dump()+"\n";
            }
            Write(observationFile,body);
            return Invoke(tool,{"--refresh-from-observations-pair",baseline.u8string(),observationFile.u8string(),dest.u8string()});
        };
        auto data=records;
        constexpr int64_t offset=60000000;
        for(auto& row:data)for(const char* field:{"request_us","skills_request_us","category_request_us"})
            if(row.contains(field)&&row.at(field).get<int64_t>()>0)row[field]=row.at(field).get<int64_t>()+offset;
        auto extras=additional;
        for(auto& row:extras)row={{"kind",row.at("kind")},{"unavailable",true}};
        data[1]["rows"][0]["name"]="New qualified rune";
        data[1]["rows"][1].erase("details");
        data[1]["rows"].erase(data[1]["rows"].end()-1);
        data[2]["stable"]=false;
        const auto degraded=root/"refresh-degraded";
        auto result=refresh(data,extras,full,degraded);
        Check(result.code==0,"Degraded refresh failed: "+result.err);
        const auto degradedReport=reportFor(degraded);
        const auto& itemCounts=degradedReport.at("datasets").at("items");
        Check(degradedReport.at("outcome")=="candidate"&&degradedReport.at("historical_comparison")==true&&
            degradedReport.at("source_coverage").at("items").at("state")=="partial"&&
            itemCounts.at("modified")==1&&itemCounts.at("removed")==0&&itemCounts.at("added")==0&&
            itemCounts.at("retained").get<size_t>()>=2&&itemCounts.at("reverified").get<size_t>()>0&&
            hasChange(degradedReport,"items",1,"modified"),"Degraded difference classifications");
        for(const auto& row:degradedReport.at("changes"))
            if(row.at("dataset")=="items"&&row.at("id")==1)
                Check(row.at("fields")==Json::array({"name"})&&row.at("name")=="New qualified rune","Changed field names");
        Check(degradedReport.at("source_coverage").at("recipes").at("state")=="unavailable"&&
            degradedReport.at("datasets").at("recipes").at("modified")==0,"Unavailable catalog misreported");
        std::cout<<"Representative seed difference (synthetic fixture): "
            <<Json{{"items",itemCounts},{"source_items",degradedReport.at("source_coverage").at("items")},
                {"comparison_ms",degradedReport.at("comparison_ms")},
                {"report_bytes",fs::file_size(SeedDiagnosticsDirectory(degraded)/"report.json")},
                {"peak_rss_kib_before",degradedReport.value("process_peak_rss_kib_before",int64_t(-1))},
                {"peak_rss_kib_after",degradedReport.value("process_peak_rss_kib_after",int64_t(-1))}}.dump()<<"\n";
        for(const auto* profile:{"full","standard"}){
            const auto dir=degraded/profile;
            Check(verify(dir).code==0,"Refreshed seed verification failed");
            Expect(dir,"SELECT name,verified_at FROM reference_items WHERE id IN (1,2,7) ORDER BY id",Json::array({
                Json::array({"New qualified rune",stamp+offset+1}),
                Json::array({records[1]["rows"][1]["name"],stamp+1}),
                Json::array({records[1]["rows"][6]["name"],stamp+1})}));
            Expect(dir,"SELECT saved_at FROM reference_freshness WHERE dataset='public_item_discovery'",Json::array({Json::array({stamp/1000000})}));
            const auto home=root/(std::string("degraded-import-")+profile);
            const auto installed=Invoke(tool,{"--import-db",(dir/"public_anet.db").u8string(),home.u8string()});
            Check(installed.code==0,"Degraded seed import: "+installed.err);
        }
        Expect(degraded/"full","SELECT observed_us FROM public_additional_snapshots ORDER BY observed_us LIMIT 1",
            Sql(full/"public_anet.db").Rows("SELECT observed_us FROM public_additional_snapshots ORDER BY observed_us LIMIT 1"));
        Check(IndependentHash(cmake,full/"public_anet.db",root)==baselineDigest,"Baseline was modified");
        Check(refresh(data,extras,standard,root/"wrong-profile").code==1&&!fs::exists(root/"wrong-profile"),"Standard baseline was accepted");
        Check(refresh(data,extras,root/"missing-baseline",root/"missing-result").code==1&&!fs::exists(root/"missing-result"),"Refresh without baseline");
        const auto foreign=root/"foreign-baseline";
        fs::copy(full,foreign,fs::copy_options::recursive);
        const auto foreignDb=foreign/"public_anet.db";
        {Sql mutated(foreignDb,true);mutated.Exec("PRAGMA application_id="+std::to_string(Storage::Rev1::Wiki.applicationId));}
        auto foreignProof=fm;
        foreignProof["sha256"]=IndependentHash(cmake,foreignDb,root);
        Write(foreign/"manifest.json",foreignProof.dump());
        Check(refresh(data,extras,foreign,root/"wrong-owner").code==1&&!fs::exists(root/"wrong-owner"),"Foreign owner was accepted as baseline");
        auto complete=data;
        complete[0]["index"]=complete[1]["ids"]=complete[2]["index"]=Range(1,6);
        complete[2]["stable"]=true;
        complete[1]["rows"][1]=records[1]["rows"][1];
        const auto retired=root/"refresh-retired";
        auto removal=refresh(complete,extras,full,retired);
        Check(removal.code==0,"Authoritative removal: "+removal.err);
        const auto retiredReport=reportFor(retired);
        Check(retiredReport.at("datasets").at("items").at("removed")==1&&hasChange(retiredReport,"items",7,"removed"),
            "Authoritative removal missing from difference");
        auto newItem=data;
        newItem[0]["index"]=newItem[1]["ids"]=newItem[2]["index"]=Range(1,8);
        auto addition=records[1]["rows"][6];addition["id"]=8;addition["name"]="New fixture item";
        newItem[1]["rows"].push_back(addition);
        const auto added=root/"refresh-added";
        const auto addedResult=refresh(newItem,extras,full,added);
        Check(addedResult.code==0,"Independent new item refresh: "+addedResult.err);
        const auto addedReport=reportFor(added);
        Check(addedReport.at("datasets").at("items").at("added")==1&&hasChange(addedReport,"items",8,"added"),
            "New item missing from difference");
        auto sameContent=records;
        for(auto& row:sameContent)for(const char* field:{"request_us","skills_request_us","category_request_us"})
            if(row.contains(field)&&row.at(field).get<int64_t>()>0)row[field]=row.at(field).get<int64_t>()+offset;
        const auto reverified=root/"refresh-reverified";
        auto reverifiedResult=refresh(sameContent,additional,full,reverified);
        Check(reverifiedResult.code==0,"Newer equivalent observation: "+reverifiedResult.err);
        const auto reverifiedReport=reportFor(reverified);
        const auto& reverifiedItems=reverifiedReport.at("datasets").at("items");
        Check(reverifiedItems.at("modified")==0&&reverifiedItems.at("added")==0&&
            reverifiedItems.at("removed")==0&&reverifiedItems.at("reverified").get<size_t>()>0,
            "Timestamp-only changes counted as substantive");
        // A diagnostic destination collision cannot invalidate a seed.
        const auto noReport=root/"refresh-report-collision";
        fs::create_directory(SeedDiagnosticsDirectory(noReport));
        Write(SeedDiagnosticsDirectory(noReport)/"report.json","preserve existing diagnostics");
        const auto noReportResult=refresh(complete,extras,full,noReport);
        Check(noReportResult.code==0&&verify(noReport/"full").code==0&&
            noReportResult.err.find("difference report unavailable")!=std::string::npos&&
            fs::file_size(SeedDiagnosticsDirectory(noReport)/"report.json")==29,
            "Reporting failure blocked or overwrote a qualified result");
        // Re-run the read-only comparison against the final verified bytes.
        const auto finalDigest=IndependentHash(cmake,degraded/"full"/"public_anet.db",root);
        SeedDifferenceReport repeated(Storage::Rev1::ArenaNet);
        {
            Database::Connection db((degraded/"full"/"public_anet.db").u8string(),Database::Connection::OpenMode::ReadOnly);
            auto attach=[&](const fs::path& path,const char* sql){
                auto q=db.Prepare(sql);q.Bind(1,path.u8string());q.Execute();
            };
            attach(full/"public_anet.db","ATTACH DATABASE ? AS prior");
            attach(full/"public_anet.db","ATTACH DATABASE ? AS scan");
            db.Exec("PRAGMA query_only=ON");
            ArenaNetDifference::CompareCatalogs(db,repeated,{});
        }
        Check(repeated.data.at("datasets")==degradedReport.at("datasets")&&
            repeated.data.at("changes")==degradedReport.at("changes")&&
            IndependentHash(cmake,degraded/"full"/"public_anet.db",root)==finalDigest&&
            IndependentHash(cmake,full/"public_anet.db",root)==baselineDigest,"Read-only deterministic comparison or digest stability");

        Expect(retired/"full","SELECT count(*) FROM reference_items WHERE id=7",Json::array({Json::array({0})}));
        auto older=refresh(records,additional,degraded/"full",root/"older-refresh");
        Check(older.code==SeedUnchangedExit&&!fs::exists(root/"older-refresh"),"Older refresh replaced evidence: "+older.err);
        Check(reportFor(root/"older-refresh").at("changes").empty(),"Discarded older refresh reported changes");

        // Model a valid format-2 baseline with independently aged skin common
        // metadata, as allowed by the typed importer. Keep the later catalog
        // evidence and all independent dye/extra stamps unchanged.
        const auto independent=root/"independent-skin-baseline";
        fs::copy(degraded/"full",independent,fs::copy_options::recursive);
        const auto independentDb=independent/"public_anet.db";
        {Sql db(independentDb,true);db.Exec("UPDATE skins SET common_verified_at=common_verified_at-1,name='Earlier skin name' WHERE id=42");}
        auto independentProof=Read(independent/"manifest.json");
        independentProof["sha256"]=IndependentHash(cmake,independentDb,root);
        independentProof["bytes"]=fs::file_size(independentDb);
        Write(independent/"manifest.json",independentProof.dump());
        Check(verify(independent).code==0,"Independent skin baseline not qualified");
        const auto commonRefresh=root/"refresh-skin-common";
        auto common=refresh(data,extras,independent,commonRefresh);
        Check(common.code==0,"Independent common stamp discarded: "+common.err);
        Check(verify(commonRefresh/"full").code==0&&verify(commonRefresh/"standard").code==0,"Independent skin candidate verification");
        Check(hasChange(reportFor(commonRefresh),"skins",42,"modified"),"Independent common change missing");
        Expect(commonRefresh/"full","SELECT name FROM skins WHERE id=42",Json::parse("[[\"Armor\"]]"));
        Check(Read(commonRefresh/"full"/"manifest.json").at("coverage")==independentProof.at("coverage"),
            "Fixture did not isolate independent skin evidence");
        Check(IndependentHash(cmake,independentDb,root)==independentProof.at("sha256"),"Independent baseline changed");

        // A separately aged dye observation can advance without advancing
        // the catalog or the already-qualified default-dye extra fields.
        const auto dyeBaseline=root/"independent-dye-baseline";
        fs::copy(degraded/"full",dyeBaseline,fs::copy_options::recursive);
        const auto dyeDb=dyeBaseline/"public_anet.db";
        {Sql db(dyeDb,true);db.Exec("UPDATE skins SET dye_verified_at=dye_verified_at-1 WHERE id=42");}
        auto dyeProof=Read(dyeBaseline/"manifest.json");
        dyeProof["sha256"]=IndependentHash(cmake,dyeDb,root);
        dyeProof["bytes"]=fs::file_size(dyeDb);
        Write(dyeBaseline/"manifest.json",dyeProof.dump());
        Check(verify(dyeBaseline).code==0,"Independent dye baseline not qualified");
        const auto dyeRefresh=root/"refresh-skin-dye";
        auto dyeResult=refresh(data,extras,dyeBaseline,dyeRefresh);
        Check(dyeResult.code==0&&verify(dyeRefresh/"full").code==0&&verify(dyeRefresh/"standard").code==0,
            "Independent dye reverification discarded: "+dyeResult.err);
        const auto dyeReport=reportFor(dyeRefresh);
        Check(dyeReport.at("changes").empty()&&dyeReport.at("datasets").at("skins").at("reverified")==1&&
            Read(dyeRefresh/"full"/"manifest.json").at("coverage")==dyeProof.at("coverage"),
            "Independent dye advance misclassified or not isolated");
        Check(IndependentHash(cmake,dyeDb,root)==dyeProof.at("sha256"),"Independent dye baseline changed");

        // Equal-age conflicts cannot overwrite qualified nonempty content.
        // The existing typed skin writer may fill a blank icon at equal age,
        // but without a qualified evidence advance that draft is discarded.
        auto equalConflict=data;
        for(auto& row:equalConflict){
            if(row.at("kind")=="reference_batch"&&row.at("dataset")=="skins"){
                row["rows"][0]["name"]="Conflicting equal-age skin";
                row["rows"][0]["icon"]="https://render.guildwars2.com/file/fixture/42.png";
            }
            if(row.at("kind")=="professions")row["rows"][0]["name"]="Conflicting equal-age profession";
            if(row.at("kind")=="achievement_groups")row["categories"][0]["name"]="Conflicting equal-age category";
        }
        const auto conflict=root/"refresh-equal-conflict";
        auto conflictResult=refresh(equalConflict,extras,degraded/"full",conflict);
        Check(conflictResult.code==SeedUnchangedExit&&!fs::exists(conflict)&&reportFor(conflict).at("changes").empty(),
            "Equal-age content replaced qualified seed: "+conflictResult.err);

        // Independently qualified newer ordered relationships and profession
        // fields must appear in a real verified paired refresh.
        auto relationship=data;
        for(auto& row:relationship){
            const auto kind=row.at("kind");
            if(kind=="professions"){
                row["request_us"]=row.at("request_us").get<int64_t>()+offset;
                row["rows"][0]["training"][0]["name"]="Changed training";
            }else if(kind=="achievement_groups"){
                for(const auto* key:{"request_us","category_request_us"})row[key]=row.at(key).get<int64_t>()+offset;
                row["categories"][0]["name"]="Changed category";
                row["categories"][0]["achievements"]=Json::array({2,1});
            }
        }
        const auto relationships=root/"refresh-relationships";
        auto relationshipResult=refresh(relationship,extras,degraded/"full",relationships);
        Check(relationshipResult.code==0&&verify(relationships/"full").code==0&&verify(relationships/"standard").code==0,
            "Qualified relationship refresh failed: "+relationshipResult.err);
        const auto relationshipReport=reportFor(relationships);
        Check(hasChange(relationshipReport,"achievement_categories",1,"modified"),"Category modification missing");
        for(const auto& change:relationshipReport.at("changes"))
            if(change.at("dataset")=="achievement_categories"&&change.at("id")==1)
                Check(std::find(change.at("fields").begin(),change.at("fields").end(),Json("achievements"))!=change.at("fields").end(),
                    "Ordered category membership change missing");
        bool professionChanged=false;
        for(const auto& change:relationshipReport.at("changes"))
            if(change.at("dataset")=="professions"&&change.at("id")=="Guardian"&&change.at("change")=="modified")
                professionChanged=std::find(change.at("fields").begin(),change.at("fields").end(),Json("training"))!=change.at("fields").end();
        Check(professionChanged,"Profession child change missing");

        // Real successive observations: the mandatory profession projection
        // advances, but a missing training field retains its original age.
        // An intermediate-age training observation must then update only that
        // independently stamped field, not the newer mandatory projection.
        auto withoutTraining=relationship;
        for(auto& row:withoutTraining)if(row.at("kind")=="professions"){
            row["request_us"]=row.at("request_us").get<int64_t>()+offset;
            row["rows"][0].erase("training");
            row["rows"][0]["name"]="Later Guardian";
        }
        const auto laterProfession=root/"refresh-profession-without-training";
        auto laterResult=refresh(withoutTraining,extras,relationships/"full",laterProfession);
        Check(laterResult.code==0&&verify(laterProfession/"full").code==0,
            "Missing training observation erased prior qualification: "+laterResult.err);
        Expect(laterProfession/"full","SELECT name FROM public_profession_training WHERE profession='Guardian'",Json::parse("[[\"Changed training\"]]"));
        auto intermediate=relationship;
        for(auto& row:intermediate)if(row.at("kind")=="professions"){
            row["request_us"]=row.at("request_us").get<int64_t>()+offset/2;
            row["rows"][0]["name"]="Older Guardian";
            row["rows"][0]["training"][0]["name"]="Intermediate training";
        }
        const auto independentProfession=root/"refresh-profession-training";
        auto intermediateResult=refresh(intermediate,extras,laterProfession/"full",independentProfession);
        Check(intermediateResult.code==0&&verify(independentProfession/"full").code==0&&verify(independentProfession/"standard").code==0,
            "Independent profession field discarded: "+intermediateResult.err);
        for(const auto* profile:{"full","standard"}){
            Expect(independentProfession/profile,"SELECT name FROM public_professions WHERE id='Guardian'",Json::parse("[[\"Later Guardian\"]]"));
            Expect(independentProfession/profile,"SELECT name FROM public_profession_training WHERE profession='Guardian'",Json::parse("[[\"Intermediate training\"]]"));
        }
        const auto ipReport=reportFor(independentProfession);
        bool trainingOnly=false;
        for(const auto& change:ipReport.at("changes"))
            if(change.at("dataset")=="professions"&&change.at("id")=="Guardian"&&change.at("change")=="modified")
                trainingOnly=change.at("fields")==Json::array({"training"});
        Check(trainingOnly,"Independent profession training change not isolated");
        Check(Read(independentProfession/"full"/"manifest.json").at("coverage").at("professions")==
            Read(laterProfession/"full"/"manifest.json").at("coverage").at("professions"),
            "Older mandatory profession projection advanced");

        auto outage=Json::array({Json{{"kind","items_unavailable"}}});
        for(const auto& row:data){
            const auto kind=row.at("kind").get<std::string>();
            if(kind=="begin"||kind=="batch"||kind=="finish")continue;
            if(kind=="achievement_groups"){
                auto groups=row;
                for(auto field:{"groups","categories","group_ids","category_ids"})groups[field]=Json::array();
                groups["stable"]=false;
                outage.push_back(std::move(groups));
            }else if(kind=="reference_begin")outage.push_back({{"kind","reference_unavailable"},{"dataset",row.at("dataset")}});
            else if(kind.compare(0,10,"reference_")!=0)outage.push_back({{"kind",kind},{"unavailable",true}});
        }
        auto unavailable=refresh(outage,extras,full,root/"outage");
        Check(unavailable.code==SeedUnchangedExit&&!fs::exists(root/"outage"),"Outage replaced qualified seed: "+unavailable.err);
        const auto outageReport=reportFor(root/"outage");
        Check(outageReport.at("outcome")=="no_qualified_observations"&&outageReport.at("changes").empty()&&
            outageReport.at("source_coverage").at("items").at("state")=="unavailable"&&
            outageReport.at("datasets").at("items").at("retained").get<size_t>()>0,
            "Outage was not distinguished from successful unchanged acquisition");
        auto malformed=data;
        malformed.insert(malformed.begin()+2,malformed[1]);
        Check(refresh(malformed,extras,full,root/"interrupted-result").code==1&&!fs::exists(root/"interrupted-result"),"Duplicate batch promoted");
        const auto failedReport=reportFor(root/"interrupted-result");
        Check(failedReport.at("outcome")=="failed"&&!failedReport.contains("candidate_sha256")&&failedReport.at("changes").empty(),
            "Failed generation represented as a candidate");
        unsigned checks=0;
        const SeedCancellation cancel{[](void* p) noexcept{return ++*static_cast<unsigned*>(p)>=3;},&checks};
        bool rejected=false;
        try{(void)RefreshArenaNetPair(full,root/"cancelled-refresh",[](const fs::path&){},cancel);}
        catch(const std::runtime_error&){rejected=true;}
        Check(rejected&&!fs::exists(root/"cancelled-refresh"),"Cancelled refresh published");
        // Independent synthetic owner exercises the shared orchestration with
        // source-qualified empty coverage and independent expiry. No Wiki
        // dataset or relationship schema is assumed here.
        constexpr auto wiki=Storage::Rev1::Wiki;
        SeedDifferenceReport wikiReport(wiki);
        wikiReport.Coverage(Json{{"fixture",{{"state","complete"},{"observed",1},{"expected",1}}}});
        DifferenceCounts wikiCounts;wikiCounts.added=600;
        wikiReport.Dataset("fixture",wikiCounts);
        for(int id=0;id<600;++id)
            wikiReport.Change("fixture",Json::array({"typed-id",id}),std::string(8192,'x'),"added");
        Check(wikiReport.data.at("owner")==wiki.filename&&wikiReport.HasObservations()&&
            wikiReport.data.at("omitted_details").get<size_t>()>0&&
            wikiReport.data.at("changes").size()+wikiReport.data.at("omitted_details").get<size_t>()==600&&
            wikiReport.data.at("datasets").at("fixture").at("added")==600&&wikiReport.data.dump().size()<=5*1024*1024,"Bounded reusable report");
        DifferenceCounts discarded;discarded.added=2;discarded.modified=3;discarded.removed=4;discarded.reverified=5;discarded.retained=6;
        wikiReport.Dataset("fixture",discarded);
        wikiReport.RetainBaseline();
        Check(wikiReport.data.at("changes").empty()&&wikiReport.data.at("omitted_details")==0&&
            wikiReport.data.at("datasets").at("fixture")==Json{{"added",0},{"modified",0},{"removed",0},{"reverified",0},{"retained",18}},
            "Discarded report did not preserve baseline identity totals");

        // Exercise content semantics separately from source qualification.
        const auto priorRows=root/"comparison-prior.db",nextRows=root/"comparison-next.db";
        {
            Database::Connection db(priorRows.u8string(),Database::Connection::OpenMode::Create);
            db.Exec(R"SQL(CREATE TABLE fixture(id INTEGER PRIMARY KEY,name TEXT,stamp INTEGER,optional_metadata TEXT);
INSERT INTO fixture VALUES(1,'missing to empty',10,NULL),(2,'unordered flags',10,'{"flags":["a","b"]}'),
(3,'unchanged JSON',10,'{"a":1,"b":2}'),(4,'retained',10,NULL),(5,'removed',10,NULL);
CREATE TABLE fixture_order(id INTEGER,ordinal INTEGER,value TEXT,PRIMARY KEY(id,ordinal));
INSERT INTO fixture_order VALUES(3,0,'first'),(3,1,'second');)SQL");
        }
        {
            Database::Connection db(nextRows.u8string(),Database::Connection::OpenMode::Create);
            db.Exec(R"SQL(CREATE TABLE fixture(id INTEGER PRIMARY KEY,name TEXT,stamp INTEGER,optional_metadata TEXT);
INSERT INTO fixture VALUES(1,'missing to empty',20,'{}'),(2,'unordered flags',20,'{"flags":["b","a"]}'),
(3,'unchanged JSON',20,'{"b":2,"a":1}'),(4,'retained',10,NULL),(6,'added',20,NULL);
CREATE TABLE fixture_order(id INTEGER,ordinal INTEGER,value TEXT,PRIMARY KEY(id,ordinal));
INSERT INTO fixture_order VALUES(3,0,'second'),(3,1,'first');)SQL");
        }
        {
            Database::Connection db(nextRows.u8string(),Database::Connection::OpenMode::ReadOnly);
            {auto q=db.Prepare("ATTACH DATABASE ? AS prior");q.Bind(1,priorRows.u8string());q.Execute();}
            db.Exec("PRAGMA query_only=ON");
            SeedDifferenceReport typed(wiki);
            auto fields=ArenaNetDifference::Columns({"name"});
            ArenaNetDifference::Structured(fields,"optional_metadata");
            ArenaNetDifference::Child(fields,"ordered","fixture_order","id","ordinal,value");
            ArenaNetDifference::Compare(db,typed,"fixture","SELECT * FROM @.fixture",fields,{});
            Check(typed.data.at("datasets").at("fixture")==Json{{"added",1},{"modified",2},{"removed",1},{"reverified",1},{"retained",1}}&&
                hasChange(typed.data,"fixture",1,"modified")&&hasChange(typed.data,"fixture",3,"modified")&&
                !hasChange(typed.data,"fixture",2,"modified"),"Canonical empty/ordered/unordered difference");
        }
        const auto wikiBaseline=root/"wiki-baseline";
        fs::create_directory(wikiBaseline);
        Write(wikiBaseline/wiki.filename,"qualified test baseline");
        Write(wikiBaseline/"manifest.json","{}");
        bool observed=false;
        const auto wikiResult=root/"wiki-complete-empty";
        const bool wikiChanged=StageSeedRefresh(wikiBaseline,wikiResult,wiki,
            [&](const fs::path& prior){Check(fs::exists(prior/wiki.filename),"Wrong Wiki baseline staged");},
            [&](const fs::path& observation){fs::create_directory(observation);observed=true;},
            [&](const fs::path&,const fs::path&,const fs::path& out){
                Check(observed,"Wiki observation was not independently staged");
                const SeedCoverageEvidence completeEmpty{SeedCoverage::Complete,20};
                const SeedCoverageEvidence partialEmpty{SeedCoverage::Partial,20};
                Check(completeEmpty.CanRetire(10)&&!completeEmpty.CanRetire(20)&&!partialEmpty.CanRetire(10),"Empty coverage retirement");
                Check(IsCurrentSeedObservation(19,10,20)&&!IsCurrentSeedObservation(20,10,20),"Retained expired observation considered current");
                Write(out/wiki.filename,"qualified empty");
                return true;
            });
        Check(wikiChanged&&fs::exists(wikiResult/wiki.filename)&&IndependentHash(cmake,full/"public_anet.db",root)==baselineDigest,
            "Independent Wiki generation changed the ArenaNet baseline");
        Check(!StageSeedRefresh(wikiBaseline,root/"wiki-unavailable",wiki,[](const fs::path&){},[](const fs::path&){},
            [](const fs::path&,const fs::path&,const fs::path&){return false;})&&!fs::exists(root/"wiki-unavailable"),"Wiki outage published");
    }
    {
        Sql f(full/"public_anet.db"),sdb(standard/"public_anet.db");
        for(const auto* table:{"public_additional_snapshots","public_additional_definitions","public_additional_values"}){
            const auto base=std::string("SELECT * FROM ")+table;
            const auto material=base+" WHERE dataset='materials' ORDER BY 1,2,3";
            // Snapshot table has three columns; all tables have deterministic key order.
            Check(!sdb.Rows(material.c_str()).empty()&&sdb.Rows(material.c_str())==f.Rows(material.c_str()),"Standard material category evidence lost");
            Check(sdb.Rows((base+" WHERE dataset<>'materials'").c_str()).empty(),"Standard inactive additional rows retained");
        }
        for(const auto* sql:{"SELECT * FROM sqlite_schema ORDER BY name","SELECT * FROM reference_items ORDER BY id","SELECT * FROM reference_skills ORDER BY id","SELECT * FROM achievement_definitions ORDER BY id"})
            Check(f.Rows(sql)==sdb.Rows(sql),"Paired base/schema parity");
    }
    const auto falseStandard=root/"false-standard";fs::copy(full,falseStandard,fs::copy_options::recursive);
    auto mislabeled=sm;mislabeled["sha256"]=fm.at("sha256");mislabeled["bytes"]=fm.at("bytes");
    Write(falseStandard/"manifest.json",mislabeled.dump());
    Check(verify(falseStandard).code!=0,"Excluded rows admitted");
    // Both profiles must import into the current canonical SQLite schema.
    for(const auto& candidate:{full,standard}){
        const auto home=root/(std::string("install-")+candidate.filename().u8string());
        fs::create_directories(home/"public-seed");
        fs::copy_file(candidate/"public_anet.db",home/"public-seed"/"public_anet.db");
        ImportReport report;
        Check(InstallSuppliedSeed(home,{},&report)==InstallResult::Installed,"Compatible first-install import");
        const auto installed=home/"cache"/"public_anet.db";
        {
            Sql input(candidate/"public_anet.db"),target(installed);
            Check(input.Rows("SELECT id,verified_at,name FROM reference_items ORDER BY id")==target.Rows("SELECT id,verified_at,name FROM reference_items ORDER BY id"),"Imported item identity or timestamp changed");
            Check(input.Rows("SELECT * FROM reference_record_watermarks ORDER BY dataset,id")==target.Rows("SELECT * FROM reference_record_watermarks ORDER BY dataset,id"),"Imported record stamps changed");
            for(const char* query:{
                "SELECT * FROM public_additional_snapshots ORDER BY dataset",
                "SELECT * FROM public_additional_definitions ORDER BY dataset,id",
                "SELECT * FROM public_additional_values ORDER BY dataset,id,field,ordinal"}){
                Check(input.Rows(query)==target.Rows(query),std::string("Imported typed catalog evidence changed: ")+query);
            }
        }
        Check(!fs::exists(home/"public-seed")&&!fs::exists(home/"cache"/"public-seed-retained"),"Unexpected retained copy or sidecar");
        // Import an older complete seed into a populated cache, preserving
        // newer local observations and independently learned local-only data.
        {Sql target(installed,true);target.Exec("UPDATE reference_items SET name='Local newest',verified_at="+std::to_string(stamp+100000)+" WHERE id=1; UPDATE reference_record_watermarks SET request_at="+std::to_string(stamp+100000)+" WHERE dataset='native_item_flags' AND id=1; INSERT INTO item_name_aliases VALUES('Local alias',1); INSERT INTO public_reference_failures VALUES('items',2,"+std::to_string(stamp-1)+");");}
        fs::create_directories(home/"public-seed");
        fs::copy_file(full/"public_anet.db",home/"public-seed"/"public_anet.db");
        Check(InstallSuppliedSeed(home,{},&report)==InstallResult::Installed,"Existing cache compatible import");
        {Sql target(installed);Check(target.Rows("SELECT name,verified_at FROM reference_items WHERE id=1")==Json::array({Json::array({"Local newest",stamp+100000})}),"Newer item overwritten");
         Check(target.Rows("SELECT count(*) FROM item_name_aliases")==Json::parse("[[1]]")&&target.Rows("SELECT count(*) FROM public_reference_failures")==Json::parse("[[1]]"),"Local alias or retry erased");}
        Check(!fs::exists(home/"public-seed"/"public_anet.db"),"Processed seed retained");
        Database::Connection db(installed.u8string(),Database::Connection::OpenMode::Existing,{},Database::Connection::JournalMode::Wal,Database::Connection::SyncMode::Normal);
        db.Verify();
    }
    const auto empty=root/"no-seed";
    Check(InstallSuppliedSeed(empty)==InstallResult::Absent&&!fs::exists(empty/"cache"/"public_anet.db"),"Absent seed must allow owner creation");
    const auto invalidInstall=root/"invalid-install";
    fs::create_directories(invalidInstall/"public-seed");
    Write(invalidInstall/"public-seed"/"public_anet.db","not sqlite");
    Check(InstallSuppliedSeed(invalidInstall)==InstallResult::Rejected&&!fs::exists(invalidInstall/"cache"/"public_anet.db"),"Invalid seed installed");
    Check(fs::is_empty(invalidInstall/"cache"),"Failed stage retained");
    const auto interrupted=root/"cancel-install";
    fs::create_directories(interrupted/"public-seed");
    fs::copy_file(full/"public_anet.db",interrupted/"public-seed"/"public_anet.db");
    unsigned checks=0;const SeedCancellation stop{[](void* p)noexcept{return ++*static_cast<unsigned*>(p)>=3;},&checks};
    Check(InstallSuppliedSeed(interrupted,stop)==InstallResult::Rejected&&!fs::exists(interrupted/"cache"/"public_anet.db")&&fs::exists(interrupted/"public-seed"/"public_anet.db"),"Cancelled seed installation");
    size_t n=0;
    for(const auto& mutation:fixture.at("hostile")){
        const auto sql=mutation.get<std::string>();const auto dest=root/("hostile"+std::to_string(n++));
        fs::copy(output,dest,fs::copy_options::recursive);
        {Sql db(dest/"public_anet.db",true);db.Exec(sql);}
        auto m=manifest;m["bytes"]=fs::file_size(dest/"public_anet.db");m["sha256"]=IndependentHash(cmake,dest/"public_anet.db",root);
        Write(dest/"manifest.json",m.dump());Check(verify(dest).code!=0,"Hostile candidate accepted: "+sql);
    }
    const auto source=output/"public_anet.db",sourceManifest=output/"manifest.json";
    const auto manifestHash=IndependentHash(cmake,sourceManifest,root);
    Check(Invoke(tool,{"--verify-db",source.u8string()}).code==0,"Standalone verification failed");
    Check(Invoke(tool,{"--verify-db",(invalidInstall/"public-seed"/"public_anet.db").u8string()}).code!=0,"Invalid SQLite admitted");
    const auto foreign=root/"foreign.db";fs::copy_file(source,foreign);
    {Sql db(foreign,true);db.Exec("PRAGMA application_id=0");}
    Check(Invoke(tool,{"--verify-db",foreign.u8string()}).code!=0,"Foreign SQLite admitted");
    const auto checksum=Invoke(tool,{"--checksum-selftest"});Check(checksum.code==0,checksum.err);
    auto trusted=verify(output,{manifestHash});Check(trusted.code==0,trusted.err);
    for(const auto& bad:{std::string(64,'0'),std::string{}})Check(verify(output,{bad}).code!=0,"Invalid trust accepted");
    const auto badChecksum=root/"bad-checksum";fs::copy(output,badChecksum,fs::copy_options::recursive);
    auto m=manifest;m["sha256"]=std::string(64,'0');Write(badChecksum/"manifest.json",m.dump());
    const auto rejected=verify(badChecksum);Check(rejected.code!=0&&rejected.err.find("checksum mismatch")!=std::string::npos,"Bad checksum accepted or not diagnosed");
    build(output,records,additional,false);Check(fs::exists(source),"Existing output removed");
    std::cout<<"Native seed regression: "<<fixture.at("sqlChecks").size()<<" SQL assertions, "<<n<<" hostile mutations and acquisition/recovery cases passed\n";
}
}
