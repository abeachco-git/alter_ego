// Native comparison of the compatibility JSON and production typed item paths.
#include "ScratchDirectory.h"
#include "../src/ItemStartupProjection.h"
#include <cassert>
#include <chrono>
#include <iostream>
#include <fstream>
#include <memory>
#include <tuple>
#include <unordered_map>

namespace {
namespace Cache=AlterEgo::Cache;
namespace DB=AlterEgo::Database;
namespace Extras=AlterEgo::ReferenceExtras;
using J=Cache::ReferenceJson;
using Clock=std::chrono::steady_clock;

// Mirror ItemInfo fields without pulling Nexus headers into native tests.
struct Record {
    uint32_t id=0,default_skin=0;
    int64_t verified_at=0;
    std::string name,icon_url,rarity,type,description,chat_link;
    J details,optional_metadata;
    auto Fields() const {
        return std::tie(id,default_skin,verified_at,name,icon_url,rarity,type,
                        description,chat_link,details,optional_metadata);
    }
};
using Projection=AlterEgo::ItemStartup::Projection<Record>;
void Add(Projection& out,Record r) {
    if(!r.name.empty())out.names.emplace(r.name,r.id);
    const auto id=r.id;
    out.records[id]=std::make_shared<const Record>(std::move(r));
}
std::optional<Projection> Baseline(DB::Connection& db) {
    J rows;
    {
        DB::Transaction tx(db,DB::Transaction::Mode::Read);
        if(!Cache::ItemSnapshotExists(db,Cache::ItemDataset::Details))return std::nullopt;
        rows=Cache::ReadItemRows(db,Cache::ItemDataset::Details,true);
        tx.Commit();
    }
    Projection out;
    for(const auto& row:rows) {
        Record r;
        r.id=row.at("id").get<uint32_t>();
        r.verified_at=row.value("verified_at",int64_t(0));
        r.name=row.value("name","");r.icon_url=row.value("icon","");
        r.rarity=row.value("rarity","");r.type=row.value("type","");
        r.description=row.value("description","");r.chat_link=row.value("chat_link","");
        r.default_skin=row.value("default_skin",0u);
        if(row.contains("details"))r.details=row.at("details");
        r.optional_metadata=Extras::ProjectItem(row);
        Add(out,std::move(r));
    }
    return out;
}
std::optional<Projection> Prototype(DB::Connection& db) {
    return AlterEgo::ItemStartup::Read<Record>(db,[]{});
}
void Equal(const Projection& a,const Projection& b) {
    assert(a.names==b.names&&a.records.size()==b.records.size());
    for(const auto& entry:a.records)
        assert(entry.second->Fields()==b.records.at(entry.first)->Fields());
}
// Linux host RSS after projection, with the immutable cache still alive.
long ProcessRssKiB(const char* field) {
    std::ifstream status("/proc/self/status");
    std::string key;
    while(status>>key) {
        if(key==field){long value=0;status>>value;return value;}
        std::string line;std::getline(status,line);
    }
    return -1;
}
template<class F> std::optional<Projection> Measure(const char* label,DB::Connection& db,F read) {
    const auto start=Clock::now();
    auto result=read(db);
    const auto ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
    std::cout<<label<<" rows="<<(result?result->records.size():0)
             <<" name_index="<<(result?result->names.size():0)
             <<" projection_ms="<<ms<<" settled_rss_kib="<<ProcessRssKiB("VmRSS:")<<" peak_rss_kib="<<ProcessRssKiB("VmHWM:")<<"\n";
    return result;
}
}
int case_reference_initialization(int argc,char** argv) {
    // Run each mode in a fresh process against the same extracted official
    // fixture to obtain independent RSS high-water marks with /usr/bin/time.
    if(argc==3) {
        const std::string mode=argv[1];
        if(mode!="baseline"&&mode!="prototype"&&mode!="parity")return 2;
        DB::Connection db(argv[2],DB::Connection::OpenMode::ReadOnly);
        if(db.Scalar("PRAGMA application_id")!=Cache::kPublicApplicationId||
           db.Scalar("PRAGMA user_version")!=Cache::kPublicSchemaVersion||
           !Cache::ItemSnapshotExists(db,Cache::ItemDataset::Details))return 2;
        if(mode=="baseline") {auto a=Measure("baseline",db,Baseline);assert(a);}
        else if(mode=="prototype") {auto b=Measure("prototype",db,Prototype);assert(b);}
        else {auto a=Measure("baseline",db,Baseline);auto b=Measure("prototype",db,Prototype);assert(a&&b);Equal(*a,*b);}
        return 0;
    }
    if(argc!=1)return 2;
    TestSupport::ScratchDirectory scratch("ae-reference-initialization");
    Cache::PublicCacheConnection db(scratch.path("public.db"),DB::Connection::OpenMode::Create);
    assert(!Baseline(db)&&!Prototype(db));
    {
        DB::Transaction tx(db);
        J rows=J::array();
        for(uint32_t id=1;id<=512;++id) {
            J row={{"id",id},{"name",id%7==0?"":("Item "+std::to_string(id%19))},
                {"icon","https://example.invalid/icon.png"},{"rarity","Rare"},{"type","Armor"}};
            if(id%2==0) {
                row["description"]="Example public description";row["chat_link"]="[&Example]";
                row["default_skin"]=42;row["details"]={{"type","Helm"},{"infix_upgrade",{{"id",1}}}};
                row["level"]=80;row["vendor_value"]=0;row["restrictions"]=J::array();
            }
            rows.push_back(std::move(row));
        }
        Cache::StoreItemSnapshot(db,Cache::ItemDataset::Details,rows,123456);
        db.Exec("INSERT INTO reference_items(id,name) VALUES(999,'Partial name')");
        tx.Commit();
    }
    auto a=Measure("baseline",db,Baseline);
    auto b=Measure("prototype",db,Prototype);
    assert(a&&b&&a->records.size()==512);Equal(*a,*b);
    assert(b->records.at(2)->verified_at==123456);
    assert(b->records.at(2)->optional_metadata.at("vendor_value")==0);
    assert(b->records.at(2)->optional_metadata.at("restrictions")==J::array());
    assert(!b->records.at(1)->optional_metadata.contains("restrictions"));
    assert(!b->records.count(999)&&!b->names.count("Partial name"));
    assert(b->names.at("Item 1")==1);
    auto again=Prototype(db);assert(again);Equal(*b,*again);
    // Cancellation at any row must leave prior published data intact and
    // unwind the read transaction. Test the real staged adapter.
    unsigned checkpoints=0;bool cancelled=false;
    try{(void)AlterEgo::ItemStartup::Read<Record>(db,[&]{
        if(++checkpoints==100)throw std::runtime_error("Cancelled fixture");
    });}catch(const std::runtime_error&){cancelled=true;}
    assert(cancelled);db.RequireIdle();
    auto staged=Prototype(db);assert(staged);
    auto held=b->records.at(1);
    b->names["Item 1"]=12345; // explicit alias takes precedence
    b->records.emplace(9000,std::make_shared<const Record>());
    AlterEgo::ItemStartup::Publish(std::move(*staged),b->records,b->names);
    assert(b->names.at("Item 1")==12345&&b->records.count(9000));
    assert(held->Fields()==b->records.at(1)->Fields());
    assert(held!=b->records.at(1)); // previously held immutable pointer survives
    auto repeat=Prototype(db);assert(repeat);
    AlterEgo::ItemStartup::Publish(std::move(*repeat),b->records,b->names);
    assert(b->records.size()==513&&b->names.at("Item 1")==12345);

    db.Exec("UPDATE reference_items SET optional_metadata='{invalid' WHERE id=512");
    bool oldRejected=false,newRejected=false;
    try{(void)Baseline(db);}catch(const J::exception&){oldRejected=true;}
    try{(void)Prototype(db);}catch(const J::exception&){newRejected=true;}
    assert(oldRejected&&newRejected);
    db.RequireIdle();
    return 0;
}
