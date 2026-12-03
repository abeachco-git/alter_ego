// Offline measurement-only prototype. Do not use the alternate SQL reader
// in production: qualification and the canonical reader must stay shared.
#include "ScratchDirectory.h"
#include "../src/ItemMetadataCache.h"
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

// Mirror the current ItemInfo representation without pulling Nexus headers
// into the portable measurement. No runtime or seed code is changed.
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
using Records=std::unordered_map<uint32_t,std::shared_ptr<const Record>>;
struct Projection {
    Records records;
    std::unordered_map<std::string,uint32_t> names;
};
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
    DB::Transaction tx(db,DB::Transaction::Mode::Read);
    if(!Cache::ItemSnapshotExists(db,Cache::ItemDataset::Details))return std::nullopt;
    Projection out;
    {
        // Measurement only: the production change must share this row
        // decoder with the existing compatibility projection.
        auto q=db.Prepare("SELECT id,name,icon,rarity,type,description,chat_link,default_skin,details,verified_at,optional_metadata FROM reference_items WHERE complete=1 ORDER BY id");
        while(q.Step()) {
            Record r;
            r.id=static_cast<uint32_t>(q.Integer(0));r.name=q.Text(1);
            r.icon_url=q.Text(2);r.rarity=q.Text(3);r.type=q.Text(4);
            r.description=q.Text(5);r.chat_link=q.Text(6);
            r.default_skin=static_cast<uint32_t>(q.Integer(7));
            if(!q.IsNull(8))r.details=J::parse(q.Text(8));
            r.verified_at=q.Integer(9);
            r.optional_metadata=q.IsNull(10)?J::object():Extras::ProjectItem(J::parse(q.Text(10)));
            Add(out,std::move(r));
        }
    }
    tx.Commit();
    return out;
}
void Equal(const Projection& a,const Projection& b) {
    assert(a.names==b.names&&a.records.size()==b.records.size());
    for(const auto& entry:a.records)
        assert(entry.second->Fields()==b.records.at(entry.first)->Fields());
}
// Linux host RSS after projection, with the immutable cache still alive.
long SettledRssKiB() {
    std::ifstream status("/proc/self/status");
    std::string key;
    while(status>>key) {
        if(key=="VmRSS:"){long value=0;status>>value;return value;}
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
             <<" projection_ms="<<ms<<" settled_rss_kib="<<SettledRssKiB()<<"\n";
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
    db.Exec("UPDATE reference_items SET optional_metadata='{invalid' WHERE id=512");
    bool oldRejected=false,newRejected=false;
    try{(void)Baseline(db);}catch(const J::exception&){oldRejected=true;}
    try{(void)Prototype(db);}catch(const J::exception&){newRejected=true;}
    assert(oldRejected&&newRejected);
    db.RequireIdle();
    return 0;
}
