// Native comparison of the compatibility JSON and production typed item paths.
#include "ScratchDirectory.h"
#include "../src/ItemStartupProjection.h"
#include "../src/ReferenceStartupProjection.h"
#include "../src/SkinventoryStartupProjection.h"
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

using Record=AlterEgo::ItemInfo;
auto Fields(const Record& r) {
    return std::tie(r.id,r.default_skin,r.verified_at,r.name,r.icon_url,r.rarity,r.type,
                    r.description,r.chat_link,r.details,r.optional_metadata);
}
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
        assert(Fields(*entry.second)==Fields(*b.records.at(entry.first)));
}
namespace RS=AlterEgo::ReferenceStartup;
using D=Cache::ReferenceDataset;
template<class T,class Reader,class Verify>
void CheckReference(DB::Connection& db,D dataset,Reader reader,Verify verify) {
    const auto start=Clock::now();
    J baseline;
    bool exists=false;
    {
        DB::Transaction tx(db,DB::Transaction::Mode::Read);
        exists=Cache::HasReferenceSnapshot(db,dataset);
        if(exists){baseline=Cache::ReadReferenceRows(db,dataset);Cache::AttachReferenceWatermarks(db,dataset,baseline);}
        tx.Commit();
    }
    const auto middle=Clock::now();
    auto typed=RS::Read<T>(db,dataset,reader,[]{});
    const auto end=Clock::now();
    assert(static_cast<bool>(typed)==exists);
    if(!typed)return;
    assert(typed->size()==baseline.size());
    for(const auto& row:baseline)verify(row,*typed->at(row.at("id").get<decltype(T::id)>()));
    std::cout<<"reference "<<Cache::ReferenceName(dataset)<<" rows="<<typed->size()
             <<" compatibility_read_ms="<<std::chrono::duration<double,std::milli>(middle-start).count()
             <<" typed_read_and_project_ms="<<std::chrono::duration<double,std::milli>(end-middle).count()<<"\n";
}
void OtherParity(DB::Connection& db) {
    using namespace AlterEgo;
    CheckReference<SpecializationInfo>(db,D::Specializations,Cache::ReadStoredSpecializations,[](const J& j,const SpecializationInfo& v){
        assert(v.name==j.at("name")&&v.icon_url==j.at("icon")&&v.background_url==j.at("background")&&
               v.profession==j.at("profession")&&v.profession_icon_url==j.at("profession_icon")&&
               v.profession_icon_big_url==j.at("profession_icon_big")&&v.elite==j.at("elite")&&
               v.minor_traits==j.at("minor_traits").get<std::vector<uint32_t>>()&&
               v.major_traits==j.at("major_traits").get<std::vector<uint32_t>>()&&v.verified_at==j.at("verified_at"));
    });
    CheckReference<TraitInfo>(db,D::Traits,Cache::ReadStoredTraits,[](const J& j,const TraitInfo& v){
        assert(v.name==j.at("name")&&v.icon_url==j.at("icon")&&v.description==j.at("description")&&
               v.tier==j.at("tier")&&v.order==j.at("order")&&v.slot==j.at("slot")&&
               v.facts==j.value("facts",J())&&v.optional_metadata==Extras::Project(j,false)&&v.verified_at==j.at("verified_at"));
    });
    CheckReference<SkillInfo>(db,D::Skills,Cache::ReadStoredSkills,[](const J& j,const SkillInfo& v){
        assert(v.name==j.at("name")&&v.icon_url==j.at("icon")&&v.description==j.at("description")&&
               v.type==j.at("type")&&v.specialization==j.at("specialization")&&
               v.professions==j.at("professions").get<std::vector<std::string>>()&&
               v.no_underwater.has_value()==j.contains("no_underwater")&&
               (!v.no_underwater||*v.no_underwater==j.at("no_underwater").get<bool>())&&
               v.facts==j.value("facts",J())&&v.optional_metadata==Extras::Project(j,true)&&v.verified_at==j.at("verified_at"));
    });
    CheckReference<ItemStatInfo>(db,D::ItemStats,Cache::ReadStoredStats,[](const J& j,const ItemStatInfo& v){
        assert(v.name==j.at("name")&&v.attributes==j.at("attributes").get<std::vector<std::string>>()&&
               v.formulas==Extras::ProjectStatFormulas(j));
    });
    CheckReference<DyeColor>(db,D::Dyes,Cache::ReadStoredDyes,[](const J& j,const DyeColor& v){
        assert(v.name==j.at("name")&&j.at("base")==J::array({v.r,v.g,v.b})&&
               j.at("cloth")==J::array({v.cloth_r,v.cloth_g,v.cloth_b})&&
               j.at("leather")==J::array({v.leather_r,v.leather_g,v.leather_b})&&
               j.at("metal")==J::array({v.metal_r,v.metal_g,v.metal_b}));
    });
    auto fashion=RS::ReadFashion(db,[]{});
    if(fashion) {
        auto q=db.Prepare("SELECT id,name,type,weight_class,rarity,icon,dye_slot_count FROM skins WHERE fashion=1");
        size_t count=0;
        while(q.Step()) {
            const auto& v=*fashion->at(static_cast<uint32_t>(q.Integer(0)));
            assert(v.name==q.Text(1)&&v.type==q.Text(2)&&v.weight_class==q.Text(3)&&
                   v.rarity==q.Text(4)&&v.icon_url==q.Text(5)&&v.dye_slot_count==(q.IsNull(6)?-1:q.Integer(6)));
            ++count;
        }
        assert(count==fashion->size());
        auto children=db.Prepare("SELECT skin_id,value FROM skin_dye_materials ORDER BY skin_id,ordinal");
        std::map<uint32_t,std::vector<std::string>> materials;
        while(children.Step())materials[static_cast<uint32_t>(children.Integer(0))].push_back(children.Text(1));
        for(const auto& [id,record]:*fashion)assert(record->dye_slot_materials==materials[id]);
        std::cout<<"reference fashion rows="<<count<<"\n";
    }
}
namespace SS=Skinventory::StartupProjection;
using Aliases=AlterEgo::ItemStartup::Aliases;
std::optional<Aliases> BaselineAliases(DB::Connection& db) {
    DB::Transaction tx(db,DB::Transaction::Mode::Read);
    auto rows=Cache::ReadItemRows(db,Cache::ItemDataset::Aliases);
    tx.Commit();
    Aliases out;
    for(const auto& [name,id]:rows.items())out.emplace(name,id.get<uint32_t>());
    return out;
}
std::optional<SS::Catalog> BaselineSkins(DB::Connection& db) {
    std::optional<J> rows;
    {
        DB::Transaction tx(db,DB::Transaction::Mode::Read);
        rows=Cache::ReadSkinRows(db,Cache::SkinProjection::Catalog);
        if(!rows)return std::nullopt;
        tx.Commit();
    }
    if(rows->empty())return std::nullopt;
    SS::Catalog out;
    for(const auto& entry:*rows){
        Skinventory::SkinInfo skin;
        skin.id=entry.value("id",uint32_t(0));skin.name=entry.value("name","");
        skin.type=entry.value("type","");skin.subtype=entry.value("subtype","");
        skin.weight_class=entry.value("weight_class","");skin.rarity=entry.value("rarity","");
        skin.icon_url=entry.value("icon","");
        if(entry.contains("flags")&&entry["flags"].is_array())skin.flags=entry["flags"].get<std::vector<std::string>>();
        if(entry.contains("restrictions")&&entry["restrictions"].is_array())skin.restrictions=entry["restrictions"].get<std::vector<std::string>>();
        if(skin.id)out[skin.id]=std::move(skin);
    }
    return out;
}
std::optional<SS::Mapping> BaselineMapping(DB::Connection& db){
    J j;
    {
        DB::Transaction tx(db,DB::Transaction::Mode::Read);
        if(!Cache::HasCommerceMapping(db))return std::nullopt;
        j=Cache::ReadCommerceMappingRows(db);tx.Commit();
    }
    if(j.value("version",0)!=2||!j.at("skins").is_object()||j.at("skins").empty())return std::nullopt;
    SS::Mapping out;
    for(auto& kv:j.at("skins").items())out.skins[std::stoul(kv.key())]=kv.value().get<std::vector<uint32_t>>();
    for(auto& kv:j.at("names").items())out.names[std::stoul(kv.key())]=kv.value().get<std::string>();
    for(auto& kv:j.at("vendors").items())out.vendors[std::stoul(kv.key())]=kv.value().get<int>();
    return out;
}
auto SkinFields(const Skinventory::SkinInfo& s){
    return std::tie(s.id,s.name,s.type,s.subtype,s.weight_class,s.rarity,s.icon_url,s.flags,s.restrictions);
}
struct StartupResults {
    std::optional<Aliases> aliases;
    std::optional<SS::Catalog> skins;
    std::optional<SS::Mapping> mapping;
};
void StartupParity(const StartupResults& a,const StartupResults& b){
    assert(a.aliases==b.aliases);
    assert(bool(a.skins)==bool(b.skins)&&bool(a.mapping)==bool(b.mapping));
    if(a.skins){
        assert(a.skins->size()==b.skins->size());
        for(const auto& [id,s]:*a.skins)assert(SkinFields(s)==SkinFields(b.skins->at(id)));
    }
    if(a.mapping)assert(a.mapping->skins==b.mapping->skins&&a.mapping->names==b.mapping->names&&a.mapping->vendors==b.mapping->vendors);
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
StartupResults MeasureStartup(DB::Connection& db,bool typed){
    StartupResults result;
    const auto started=Clock::now();
    result.aliases=typed?AlterEgo::ItemStartup::ReadAliases(db,[]{}):BaselineAliases(db);
    const auto aliasesDone=Clock::now();
    result.skins=typed?SS::ReadCatalog(db,[]{}):BaselineSkins(db);
    const auto skinsDone=Clock::now();
    result.mapping=typed?SS::ReadMapping(db,[]{}):BaselineMapping(db);
    const auto done=Clock::now();
    const auto ms=[](auto from,auto to){return std::chrono::duration<double,std::milli>(to-from).count();};
    std::cout<<(typed?"startup_typed":"startup_baseline")
        <<" aliases_ms="<<ms(started,aliasesDone)<<" skins_ms="<<ms(aliasesDone,skinsDone)
        <<" commerce_ms="<<ms(skinsDone,done)<<" projection_ms="<<ms(started,done)
        <<" aliases="<<(result.aliases?result.aliases->size():0)
        <<" skins="<<(result.skins?result.skins->size():0)
        <<" mapping_skins="<<(result.mapping?result.mapping->skins.size():0)
        <<" mapping_names="<<(result.mapping?result.mapping->names.size():0)
        <<" peak_rss_kib="<<ProcessRssKiB("VmHWM:")<<" settled_rss_kib="<<ProcessRssKiB("VmRSS:")<<"\n";
    return result;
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
        if(mode!="baseline"&&mode!="prototype"&&mode!="parity"&&
           mode!="startup_baseline"&&mode!="startup_typed"&&mode!="startup_parity")return 2;
        DB::Connection db(argv[2],DB::Connection::OpenMode::ReadOnly);
        if(db.Scalar("PRAGMA application_id")!=AlterEgo::Storage::Rev1::ArenaNet.applicationId||
           db.Scalar("PRAGMA user_version")!=Cache::kPublicSchemaVersion||
           !Cache::ItemSnapshotExists(db,Cache::ItemDataset::Details))return 2;
        if(mode=="startup_baseline"||mode=="startup_typed") {
            auto result=MeasureStartup(db,mode=="startup_typed");assert(result.aliases);
        }
        else if(mode=="startup_parity") {
            auto a=MeasureStartup(db,false);auto b=MeasureStartup(db,true);
            StartupParity(a,b);assert(a.aliases&&a.skins&&a.mapping);
        }
        else if(mode=="baseline") {auto a=Measure("baseline",db,Baseline);assert(a);}
        else if(mode=="prototype") {auto b=Measure("prototype",db,Prototype);assert(b);}
        else {auto a=Measure("baseline",db,Baseline);auto b=Measure("prototype",db,Prototype);assert(a&&b);Equal(*a,*b);OtherParity(db);}
        return 0;
    }
    if(argc!=1)return 2;
    TestSupport::ScratchDirectory scratch("ae-reference-initialization");
    Cache::PublicCacheConnection db(scratch.path("public_anet.db"),DB::Connection::OpenMode::Create);
    assert(!Baseline(db)&&!Prototype(db));
    StartupParity(MeasureStartup(db,false),MeasureStartup(db,true));
    OtherParity(db);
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
    // Exercise all runtime adapters in ordinary offline CI even without
    // the published fixture. Existing database_core tests independently
    // pin the compatibility reader's exact durable JSON representations.
    {
        DB::Transaction tx(db);
        Cache::StoreReferenceSnapshot(db,D::Specializations,J::array({{{"id",1},{"name","Spec"},{"minor_traits",J::array({2,3})},{"major_traits",J::array({4,5})}}}),100);
        Cache::StoreReferenceSnapshot(db,D::Traits,J::array({{{"id",2},{"name","Trait"},{"facts",J::array()},{"traited_facts",J::array()}}}),101);
        Cache::StoreReferenceSnapshot(db,D::Skills,J::array({{{"id",3},{"name","Skill"},{"professions",J::array()},{"no_underwater",false},{"facts",J::array()},{"flags",J::array()}},{{"id",4},{"name","Other"},{"professions",J::array({"Guardian","Warrior"})}}}),102);
        Cache::StoreReferenceSnapshot(db,D::ItemStats,J::array({{{"id",5},{"name","Stat"},{"attributes",J::array({"Power"})}}}),103);
        Cache::StoreReferenceSnapshot(db,D::Dyes,J::array({{{"id",0},{"name","Dye"},{"base",J::array({1,2,3})}}}),104);
        auto update=J::array({{{"id",3},{"name","New skill"},{"professions",J::array()},{"no_underwater",true},{"facts",J::array()}}});
        assert(Cache::StoreReferenceObservations(db,D::Skills,update,200).size()==1);
        update[0]["name"]="Stale skill";
        assert(Cache::StoreReferenceObservations(db,D::Skills,update,199).empty());
        Cache::StoreSkinRows(db,Cache::SkinProjection::Fashion,J::array({
            {{"id",1},{"name","Unknown dyes"}},
            {{"id",2},{"name","Known zero"},{"dye_slot_count",0}},
            {{"id",3},{"name","Ordered dyes"},{"dye_slot_count",2},{"dye_slot_materials",J::array({"cloth","metal"})}}
        }));
        auto mark=db.Prepare("INSERT INTO reference_freshness VALUES(?,?)");
        mark.Bind(1,Cache::SkinDataset(Cache::SkinProjection::Fashion));mark.Bind(2,105);mark.Execute();
        tx.Commit();
    }
    {
        DB::Transaction tx(db);
        Cache::StoreSkinRows(db,Cache::SkinProjection::Catalog,J::array({
            {{"id",1},{"name",""},{"type","Armor"},{"subtype","Coat"},{"weight_class","Heavy"},{"flags",J::array({"HideIfLocked","NoSell"})},{"restrictions",J::array({"Human"})}},
            {{"id",4},{"name","Catalog only"},{"type","Weapon"},{"subtype","Axe"}}
        }));
        auto mark=db.Prepare("INSERT INTO reference_freshness VALUES(?,?)");
        mark.Bind(1,Cache::SkinDataset(Cache::SkinProjection::Catalog));mark.Bind(2,106);mark.Execute();
        Cache::StoreCommerceMapping(db,J{{"version",2},{"skins",{{"4",J::array({2,1})}}},{"names",{{"1","Item 1"},{"2","Item 2"}}},{"vendors",{{"4",300}}}},107);
        db.Exec("INSERT INTO item_name_aliases(name,item_id) VALUES('Item 1',2)");
        tx.Commit();
    }
    auto oldStartup=MeasureStartup(db,false),newStartup=MeasureStartup(db,true);
    StartupParity(oldStartup,newStartup);
    assert(newStartup.aliases->at("Item 1")==2&&newStartup.aliases->at("Partial name")==999);
    assert(newStartup.skins->size()==2&&newStartup.skins->count(4)&&!newStartup.skins->count(2));
    assert(newStartup.skins->at(1).flags==std::vector<std::string>({"HideIfLocked","NoSell"}));
    assert(newStartup.mapping->skins.at(4)==std::vector<uint32_t>({2,1}));
    assert(newStartup.mapping->vendors.at(4)==300);
    for(int kind=0;kind<3;++kind){
        unsigned checks=0;bool cancelled=false;
        auto stop=[&]{if(++checks==3)throw std::runtime_error("Cancelled startup projection");};
        try {
            if(kind==0)(void)AlterEgo::ItemStartup::ReadAliases(db,stop);
            else if(kind==1)(void)SS::ReadCatalog(db,stop);
            else (void)SS::ReadMapping(db,stop);
        }catch(const std::runtime_error&){cancelled=true;}
        assert(cancelled);db.RequireIdle();
    }
    StartupParity(newStartup,MeasureStartup(db,true));
    OtherParity(db);
    auto skills=RS::Read<AlterEgo::SkillInfo>(db,D::Skills,Cache::ReadStoredSkills,[]{});
    assert(skills&&skills->at(3)->name=="New skill"&&skills->at(3)->verified_at==200);
    auto skins=RS::ReadFashion(db,[]{});
    assert(skins&&skins->at(1)->dye_slot_count==-1&&skins->at(2)->dye_slot_count==0);
    assert(skins->at(3)->dye_slot_materials==std::vector<std::string>({"cloth","metal"}));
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
    assert(Fields(*held)==Fields(*b->records.at(1)));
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
