// Native comparison of the compatibility JSON and production typed item paths.
#include "ScratchDirectory.h"
#include "../src/ItemStartupProjection.h"
#include "../src/ReferenceStartupProjection.h"
#include "../src/SkinventoryStartupProjection.h"
#include "../src/SkinCategoryIndex.h"
#include <string_view>
#include <set>
#include "../src/MarketStore.h"
#include "../src/StartupPersonalCore.h"
#include "../src/NativeLibraryStore.h"
#include "../src/SettingsStore.h"
#include "../src/CharacterIdentityStore.h"
#include "../src/WikiCacheSchema.h"
#include "../src/WikiEventStore.h"
#include "../src/PublicSeedStage.h"
#include "../src/WikiSeedStartup.h"
#include <ctime>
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
namespace SI=Skinventory;
void CheckIndex(const SI::NativeSkinCatalog& catalog,const SI::CategoryIndex& index){
    std::set<uint32_t> seen;
    for(const auto& [key,ids]:index){
        std::string previous;bool first=true;
        for(auto id:ids){
            const auto& skin=catalog.at(id);
            assert(seen.insert(id).second&&skin.type==key.type);
            if(key.type=="Armor")assert(skin.subtype==key.subtype&&skin.weight_class==key.weight_class);
            else if(key.type=="Weapon")assert(SI::SkinCategorySubtype(skin.type,skin.subtype)==key.subtype&&key.weight_class.empty());
            else assert(key.type=="Back"&&key.subtype.empty()&&key.weight_class.empty());
            assert(first||previous<=skin.name);first=false;previous=skin.name;
        }
    }
    for(const auto& [id,skin]:catalog)
        assert(bool(seen.count(id))==(skin.type=="Armor"||skin.type=="Weapon"||skin.type=="Back"));
}
void IndexFixture(){
    SI::NativeSkinCatalog catalog;
    auto add=[&](uint32_t id,const char* name,const char* type,const char* subtype,const char* weight){
        SI::SkinInfo skin;skin.id=id;skin.name=name;skin.type=type;skin.subtype=subtype;skin.weight_class=weight;
        catalog.emplace(id,std::move(skin));
    };
    add(1,"","Armor","Coat","Heavy");add(2,"Same","Armor","Coat","Heavy");add(3,"Same","Armor","Coat","Heavy");
    add(4,"Z","Armor","Coat","Light");add(5,"A","Armor","Helm","Heavy");
    add(6,"B","Weapon","LongBow","");add(7,"A","Weapon","Longbow","");
    add(8,"A","Weapon","Speargun","");add(9,"A","Weapon","Harpoon","");
    add(10,"A","Back","ignored","");add(11,"A","Gathering","Mining","");
    add(12,"A","Other","","");
    SI::NativeSkinCatalog published;SI::CategoryIndex index;std::string message;
    std::atomic<uint64_t> generation{0};std::atomic<SI::CacheStatus> status{SI::CacheStatus::Empty};
    auto publish=[&](SI::PreparedCatalog prepared,bool stopped){
        return SI::PublishCatalog(std::move(prepared),published,index,message,generation,status,[&]{return stopped;});
    };
    assert(publish(SI::PrepareCatalog(catalog,[]{}),false));
    assert(status==SI::CacheStatus::Ready&&generation==1&&published.size()==12);
    CheckIndex(published,index);
    assert(index.at({"Armor","Coat","Heavy"}).front()==1&&index.at({"Armor","Coat","Heavy"}).size()==3);
    assert(index.at({"Armor","Coat","Light"})==std::vector<uint32_t>({4}));
    assert(index.at({"Armor","Helm","Heavy"})==std::vector<uint32_t>({5}));
    assert(index.at({"Weapon","Longbow",""})==std::vector<uint32_t>({7,6}));
    assert(index.at({"Weapon","Harpoon Gun",""})==std::vector<uint32_t>({8}));
    assert(index.at({"Weapon","Spear",""})==std::vector<uint32_t>({9}));
    assert(index.at({"Back","",""})==std::vector<uint32_t>({10}));
    auto oldIndex=index;auto oldMessage=message;
    catalog.erase(1);catalog.at(2).name="Replacement";
    for(unsigned failAt:{2u,13u}){
        unsigned n=0;bool failed=false;
        try{(void)SI::PrepareCatalog(catalog,[&]{if(++n==failAt)throw std::runtime_error("index interrupted");});}
        catch(const std::runtime_error&){failed=true;}
        assert(failed&&generation==1&&status==SI::CacheStatus::Ready&&index==oldIndex&&message==oldMessage&&published.count(1));
    }
    assert(!publish(SI::PrepareCatalog(catalog,[]{}),true));
    assert(generation==1&&index==oldIndex&&published.count(1)&&status==SI::CacheStatus::Ready);
    assert(publish(SI::PrepareCatalog(catalog,[]{}),false));
    assert(generation==2&&!published.count(1)&&published.at(2).name=="Replacement");
    CheckIndex(published,index);
    // Live rebuild uses the actual shared fill path and reuses its buckets.
    const auto buckets=index.bucket_count();
    SI::NativeSkinCatalog update;
    update.emplace(6,published.at(6));update.at(6).name="0";
    update.emplace(8,published.at(8));update.at(8).subtype="Axe";
    SI::AdoptCatalogRows(std::move(update),published,index,generation);
    assert(published.size()==11&&published.count(12));
    SI::AdoptCatalogRows({},published,index,generation);
    assert(generation==3&&index.bucket_count()>=buckets);
    assert(index.at({"Weapon","Longbow",""})==std::vector<uint32_t>({6,7}));
    assert(!index.count({"Weapon","Harpoon Gun",""})&&index.at({"Weapon","Axe",""})==std::vector<uint32_t>({8}));
    CheckIndex(published,index);
}
void MeasureIndex(DB::Connection& db){
    auto legacy=BaselineSkins(db),typed=SS::ReadCatalog(db,[]{});
    assert(legacy&&typed);
    SI::CategoryIndex old,reused;
    SI::FillCategoryIndex(old,*legacy,[]{});
    SI::FillCategoryIndex(reused,*typed,[]{});
    assert(old==reused);CheckIndex(*typed,reused);
    const auto oldBuckets=reused.bucket_count();
    for(unsigned i=0;i<5;++i){
        SI::CategoryIndex fresh;
        const auto a=Clock::now();SI::FillCategoryIndex(fresh,*typed,[]{});const auto b=Clock::now();
        std::atomic<uint64_t> generation{0};SI::RebuildCategoryIndex(reused,*typed,generation);const auto c=Clock::now();
        assert(fresh==reused&&generation==1&&reused.bucket_count()>=oldBuckets);
        size_t memberships=0,capacity=0;for(const auto& entry:fresh){memberships+=entry.second.size();capacity+=entry.second.capacity();}
        const auto ms=[](auto x,auto y){return std::chrono::duration<double,std::milli>(y-x).count();};
        std::cout<<"category_index fresh_ms="<<ms(a,b)<<" live_reuse_ms="<<ms(b,c)
                 <<" categories="<<fresh.size()<<" memberships="<<memberships<<" vector_capacity="<<capacity
                 <<" fresh_buckets="<<fresh.bucket_count()<<" reused_buckets="<<reused.bucket_count()<<"\n";
    }
}
// Explicit LLP64 oracle for decimal SQLite keys. Linux stoul accepts a
// wider magnitude, while the previous Windows path wrapped negative keys.
uint32_t LegacyWindowsKey(int64_t value){
    const uint64_t magnitude=value<0?uint64_t(-(value+1))+1:uint64_t(value);
    if(magnitude>UINT32_MAX)throw std::out_of_range("Windows unsigned long");
    return value<0?uint32_t(0)-static_cast<uint32_t>(magnitude):static_cast<uint32_t>(magnitude);
}
void MappingFixture(){
    TestSupport::ScratchDirectory scratch("ae-malformed-commerce");
    Cache::PublicCacheConnection db(scratch.path("public_anet.db"),DB::Connection::OpenMode::Create);
    SI::CommerceCandidates skins;std::unordered_map<uint32_t,std::string> names;
    std::unordered_map<uint32_t,int> vendors;
    std::atomic<uint64_t> priceGeneration{0},mappingGeneration{0};std::atomic<bool> ready{false};
    auto publish=[&](std::optional<SS::Mapping> mapping,bool stop=false){
        return SS::PublishStartupMapping(std::move(mapping),skins,names,vendors,priceGeneration,mappingGeneration,ready,[&]{return stop;});
    };
    auto load=[&]{return SS::ReadMapping(db,[]{});};
    assert(!load()&&!publish(load())&&!ready&&mappingGeneration==0);
    db.Exec("INSERT INTO reference_freshness VALUES('commerce_item_map',100)");
    assert(!load()&&!publish(load()));
    db.Exec("INSERT INTO reference_items(id,name) VALUES(1,''),(2,'Partial');"
            "INSERT INTO commerce_item_name_ids VALUES(1),(2);"
            "INSERT INTO commerce_skin_items VALUES(4,2,0),(4,1,1),(4,999,2),(0,0,0),(4294967295,4294967295,0);"
            "INSERT INTO commerce_vendor_prices VALUES(4,300),(0,-2147483648),(4294967295,2147483647)");
    auto good=load();assert(good);
    // Baseline parity for every representable stored integer, including
    // zero (existing persisted contract) and signed int32 copper.
    auto old=BaselineMapping(db);assert(old&&old->skins==good->skins&&old->names==good->names&&old->vendors==good->vendors);
    assert(good->skins.at(4)==std::vector<uint32_t>({2,1,999}));
    assert(good->names.at(1).empty()&&good->names.at(2)=="Partial"&&!good->names.count(999));
    assert(publish(good)&&ready&&mappingGeneration==1&&priceGeneration==1);
    auto unchanged=[&]{assert(ready&&mappingGeneration==1&&priceGeneration==1&&skins==good->skins&&names==good->names&&vendors==good->vendors);};
    assert(LegacyWindowsKey(-1)==UINT32_MAX&&LegacyWindowsKey(-4294967295LL)==1&&LegacyWindowsKey(4294967295LL)==UINT32_MAX);
    bool oldRejected=false;try{(void)LegacyWindowsKey(4294967296LL);}catch(const std::out_of_range&){oldRejected=true;}assert(oldRejected);
    // The previous Windows JSON narrowing path silently manufactured IDs
    // and copper from noncanonical SQL integers. These cannot be emitted
    // by the typed writer as those raw integer values.
    assert(J(-1).get<uint32_t>()==UINT32_MAX&&J(4294967296LL).get<uint32_t>()==0);
    assert(J(4294967296LL).get<int>()==0);
    for(const auto value:{-1LL,-4294967295LL,4294967296LL,INT64_MIN+0LL,INT64_MAX+0LL}){
        bool canonicalRejected=false;try{(void)Cache::CatalogId(std::to_string(value));}catch(...){canonicalRejected=true;}assert(canonicalRejected);
        bool rejected=false;try{(void)SS::MappingKey(value);}catch(const std::out_of_range&){rejected=true;}assert(rejected);
    }
    const char* bad[]={
        "INSERT INTO commerce_skin_items VALUES(-1,2,0)",
        "INSERT INTO commerce_skin_items VALUES(4294967296,2,0)",
        "INSERT INTO commerce_skin_items VALUES(5,-1,0)",
        "INSERT INTO commerce_skin_items VALUES(5,4294967296,0)",
        "INSERT INTO commerce_vendor_prices VALUES(-1,10)",
        "INSERT INTO commerce_vendor_prices VALUES(5,2147483648)",
        "INSERT INTO commerce_vendor_prices VALUES(5,-2147483649)"
    };
    for(auto sql:bad){
        db.Exec(sql);bool rejected=false;
        try{(void)publish(load());}catch(const std::out_of_range&){rejected=true;}
        assert(rejected);db.RequireIdle();unchanged();
        db.Exec("DELETE FROM commerce_skin_items WHERE skin_id<0 OR skin_id>4294967295 OR item_id<0 OR item_id>4294967295;"
                "DELETE FROM commerce_vendor_prices WHERE skin_id<0 OR skin_id>4294967295 OR copper<-2147483648 OR copper>2147483647");
    }
    bool strict=false;try{db.Exec("INSERT INTO commerce_skin_items VALUES(5,'invalid',0)");}catch(const DB::Error&){strict=true;}assert(strict);
    unsigned n=0;bool cancelled=false;
    try{(void)publish(SS::ReadMapping(db,[&]{if(++n==4)throw std::runtime_error("mapping interrupted");}));}
    catch(const std::runtime_error&){cancelled=true;}
    assert(cancelled);db.RequireIdle();unchanged();
    assert(!publish(load(),true));unchanged();
    db.Exec("DELETE FROM reference_freshness WHERE dataset='commerce_item_map'");
    assert(!publish(load()));unchanged();
    db.Exec("INSERT INTO reference_freshness VALUES('commerce_item_map',101);DELETE FROM commerce_skin_items");
    assert(!publish(load()));unchanged();
    // Existing price consumer sees incomplete candidate evidence, not a
    // fabricated winner, and preserves the ordered candidate list.
    std::unordered_map<uint32_t,SI::PriceInfo> prices;
    prices.emplace(1,SI::PriceInfo{1,10,20,1,1,true,100});
    prices.emplace(2,SI::PriceInfo{2,10,30,1,1,true,100});
    assert(!SI::SelectSkinPrice(skins.at(4),prices));
    db.Exec("INSERT INTO commerce_skin_items VALUES(4,1,0),(4,2,1)");
    assert(publish(load())&&mappingGeneration==2&&priceGeneration==2);
    assert(SI::SelectSkinPrice(skins.at(4),prices)->item_id==1);
}
void OwnerTimingFixture(){
    namespace T=DB::Timing;
    (void)T::Drain();
    for(const char* name:{"accounts.db","settings.db","library.db","public_anet.db","public_wiki.db","private.db","market.db","artwork.db"})
        assert(T::Owner(std::filesystem::path(name)));
    TestSupport::ScratchDirectory scratch("ae-owner-timing");
    auto path=std::filesystem::u8path(scratch.path("public_anet.db"));
    DB::ConnectionOwner<Cache::PublicCacheConnection> owner;
    assert(owner.Start(path)&&!std::filesystem::exists(path));
    auto registered=T::Drain();assert(registered.count==1&&std::string_view(registered.events[0].phase)=="repository worker establishment");
    assert(owner.Call(path,DB::Connection::OpenMode::Create,[](auto& db){return db.Scalar("PRAGMA user_version");})==1);
    auto opened=T::Drain();auto has=[](const T::Batch& batch,const char* phase,bool success=true){
        for(size_t i=0;i<batch.count;++i)if(std::string_view(batch.events[i].phase)==phase&&batch.events[i].success==success)return true;
        return false;
    };
    assert(has(opened,"SQLite connection construction")&&has(opened,"schema and compatibility validation")&&
           has(opened,"schema creation/migration and verification")&&has(opened,"first repository command")&&
           has(opened,"repository command body (excludes connection construction)"));
    bool failed=false;try{owner.Call(path,DB::Connection::OpenMode::Existing,[](auto&){throw std::runtime_error("test retirement");});}
    catch(const std::runtime_error&){failed=true;}assert(failed);
    assert(owner.Call(path,DB::Connection::OpenMode::Existing,[](auto& db){return db.Scalar("PRAGMA user_version");})==1);
    auto reopened=T::Drain();assert(has(reopened,"repository command after connection retirement")&&has(reopened,"SQLite connection reopening")&&has(reopened,"schema and compatibility validation"));
    // Closing a retired connection is not an actual reopen.
    failed=false;try{owner.Call(path,DB::Connection::OpenMode::Existing,[](auto&){throw std::runtime_error("retire before close");});}
    catch(const std::runtime_error&){failed=true;}assert(failed);
    assert(owner.Close());
    auto retired=T::Drain();assert(has(retired,"repository command after connection retirement")&&!has(retired,"SQLite connection reopening"));
    // Market is not ConnectionOwner: opening a missing file starts its
    // worker but only the first valid observation creates a connection.
    AlterEgo::Market::Store market;AlterEgo::Market::Prices prices;
    const auto root=scratch.dir.u8string();
    assert(market.Open(root,prices)&&prices.empty());
    auto deferred=T::Drain();
    assert(has(deferred,"repository worker establishment")&&has(deferred,"first repository command")&&
           has(deferred,"Market absent; connection deferred")&&!has(deferred,"SQLite connection construction"));
    prices.emplace(1,SI::PriceInfo{1,10,20,1,1,true,100});
    assert(market.Write(prices));
    auto created=T::Drain();assert(has(created,"repository command with deferred connection")&&has(created,"SQLite connection construction"));
    assert(market.Close());
}

namespace NI=AlterEgo::NativeInventory;
namespace NA=AlterEgo::NativeAccounts;
namespace CI=AlterEgo::CharacterIdentity;
namespace NL=AlterEgo::NativeLibrary;
namespace FS=std::filesystem;
// Fixture creation is a separate process and excluded from the measurements.
// Synthetic account identifiers and character evidence, not real credentials.
void PrepareProgressiveFixture(const std::string& root,const std::string& publicDb,const std::string& wikiDb){
    using namespace AlterEgo;
    Storage::Paths paths(root);FS::create_directories(paths.CacheDirectory());
    FS::copy_file(publicDb,paths.PublicCache(),FS::copy_options::overwrite_existing);
    FS::copy_file(wikiDb,paths.WikiCache(),FS::copy_options::overwrite_existing);
    std::vector<uint32_t> items;
    {DB::Connection db(publicDb,DB::Connection::OpenMode::ReadOnly);
     auto q=db.Prepare("SELECT id FROM reference_items WHERE id>0 ORDER BY id LIMIT 3000");
     while(q.Step())items.push_back(static_cast<uint32_t>(q.Integer(0)));}
    assert(items.size()==3000);
    constexpr int64_t stamp=1700000000;
    FS::create_directories(paths.ConfigDirectory());
    for(int a=0;a<2;++a){
        const auto account="fixture-"+std::to_string(a);
        std::set<std::string> names;std::vector<CI::Observation> observations;
        for(int c=0;c<10;++c){
            const auto name="Fixture "+std::to_string(a)+" "+std::to_string(c);
            names.insert(name);observations.push_back({name,{"2015-02-"+std::to_string(10+c)+"T04:05:06Z","Warrior","Human"}});
        }
        {CI::RegistryConnection db(paths.Accounts().u8string(),DB::Connection::OpenMode::Create);
         const auto plan=CI::Commit(db,account,0,names,observations,false,CI::RosterEvidence{names,stamp,stamp});
         assert(plan&&plan->FullyResolved());}
        assert(NI::StoreRoster(root,account,names,stamp,stamp));
        J bank=J::array();
        for(int i=0;i<500;++i)bank.push_back({{"id",items.at(a*500+i)},{"count",i%250+1}});
        const auto slots=NI::ParseArray(bank,account,"Bank");
        assert(NI::Record(root,{account,"Bank","","Ready",stamp,stamp},&slots));
        int c=0;for(const auto& name:names){
            J bags=J::array();
            for(int b=0;b<5;++b){J rows=J::array();
                for(int i=0;i<20;++i)rows.push_back({{"id",items.at(1000+a*1000+c*100+b*20+i)},{"count",i+1}});
                bags.push_back({{"id",items.front()},{"size",20},{"inventory",rows}});
            }
            const auto data=NI::ParseBags(J{{"bags",bags}},account,name);
            assert(NI::Record(root,{account,"Bags",name,"Ready",stamp,stamp},&data.slots,&data.containers));++c;
        }
    }
    Settings::Save(root,"settings.json",J{{"show_qa_icon",false},{"show_inventory_qa_icon",true}});
    Settings::Save(root,"session.json",J{{"main_tab",7}});
    NL::Store library;std::string error;assert(library.Open(root,error));
    NL::Snapshot before;assert(library.Read(before,error));auto after=before;
    J builds=J::array();
    for(int i=0;i<200;++i)builds.push_back({{"id","fixture-build-"+std::to_string(i)},{"name","Saved loadout "+std::to_string(i)},{"profession","Warrior"}});
    assert(NL::SplitLegacyExact(J{{"builds",builds}},after.loadouts,error));
    assert(library.Commit(before,std::move(after),error));
    assert(library.Close());
}
void MeasureProgressive(const std::string& root,bool staged){
    using namespace AlterEgo;
    const Storage::Paths paths(root);
    (void)DB::Timing::Drain();
    const auto start=Clock::now();const auto cpu=std::clock();
    const auto ms=[&]{return std::chrono::duration<double,std::milli>(Clock::now()-start).count();};
    assert(Settings::Owner().Start(paths.Settings()));assert(CI::RegistryOwner().Start(paths.Accounts()));
    const auto settings=Settings::Load(root,"settings.json");assert(settings&&settings->at("show_qa_icon")==false);
    assert(Settings::Load(root,"session.json"));const double settingsAt=ms();
    NL::Store library;NL::Snapshot saved;std::string error;
    NA::InventorySource::ReadModel model;
    constexpr int64_t now=1700000100;
    auto local=[&]{
        assert(library.Open(root,error)&&library.Read(saved,error)&&saved.loadouts.loadouts.size()==200);
        assert(Cache::AccountCacheOwner().Start(paths.AccountCache()));
        for(int a=0;a<2;++a){const auto account="fixture-"+std::to_string(a);
            model.accounts.push_back({account,account,{},{"account","inventories","characters","wallet"}});
            model.bindings[account]=CI::RegistryOwner().Call(paths.Accounts(),DB::Connection::OpenMode::Existing,[&](auto& db){
                return CI::CurrentBindings(CI::Read(db,account));});
        }
        model.inventory=NI::ReadPrivate(root);
        assert(model.inventory.rows.size()>=3000);
        for(const auto& account:model.accounts){
            const auto proof=CI::RegistryOwner().Call(paths.Accounts(),DB::Connection::OpenMode::Existing,[&](auto& db){return CI::ReadVerifiedRoster(db,account.id);});
            assert(CI::RosterMatches(proof,model.inventory.rosters.at(account.id),model.inventory.rosterStamps.at(account.id)));
        }
    };
    auto publicWork=[&]{
        assert(Cache::PublicCacheOwner().Start(paths.PublicCache()));
        return Cache::WithPublicCache(paths.PublicCache(),DB::Connection::OpenMode::Existing,[&](DB::Connection& db){
            auto item=AlterEgo::ItemStartup::Read<Record>(db,[]{});
            auto aliases=AlterEgo::ItemStartup::ReadAliases(db,[]{});
            auto skins=SS::ReadCatalog(db,[]{});auto mapping=SS::ReadMapping(db,[]{});
            assert(item&&aliases&&skins&&mapping);
            return std::make_tuple(std::move(item),std::move(aliases),std::move(skins),std::move(mapping));
        });
    };
    double localAt=0,referenceAt=0,coreAt=0,wikiAt=0;
    std::optional<NA::StartupPersonalSnapshot> early;
    if(staged){local();early=NA::CaptureStartupPersonal(model,now,[](const auto&){return std::string{};},[]{});
        assert(early->characters.size()==20&&early->observations.size()==3000);localAt=ms();}
    auto references=publicWork();referenceAt=ms();
    auto wiki=[&]{assert(Cache::WikiCacheOwner().Start(paths.WikiCache()));
        const auto snapshot=Cache::Wiki::WithDb(root,[&](DB::Connection& db){return WikiEvents::ReadStored(db,static_cast<int64_t>(std::time(nullptr)));});
        (void)snapshot;wikiAt=ms();};
    if(!staged){wiki();local();}
    const auto joinStart=ms();
    NI::Projection enriched;NI::EnrichForPublication(root,std::move(model.inventory),[&](NI::Projection p){enriched=std::move(p);});
    assert(!enriched.publicReadFailed&&enriched.rows.size()>=3000);coreAt=ms();
    if(!staged)localAt=coreAt;else early.reset();
    if(staged)wiki();
    const auto end=ms();const auto cpuMs=1000.0*(std::clock()-cpu)/CLOCKS_PER_SEC;
    const auto evidence=DB::Timing::Drain();
    double arenaVerify=0,wikiVerify=0,privateVerify=0,arenaBody=0,wikiBody=0;
    assert(!evidence.dropped);
    for(size_t i=0;i<evidence.count;++i){
        const auto& e=evidence.events[i];
        if(!e.success)continue;
        const std::string_view owner=e.owner,phase=e.phase;
        const double elapsed=e.microseconds/1000.;
        if(phase=="schema and compatibility validation"){
            if(owner=="ArenaNet")arenaVerify+=elapsed;
            else if(owner=="Wiki")wikiVerify+=elapsed;
            else privateVerify+=elapsed;
        }
        if(phase=="repository command body (excludes connection construction)"){
            if(owner=="ArenaNet")arenaBody+=elapsed;
            if(owner=="Wiki")wikiBody+=elapsed;
        }
    }
    std::cout<<(staged?"progressive_staged":"progressive_baseline")<<" settings_ms="<<settingsAt
        <<" local_ms="<<localAt<<" references_ms="<<referenceAt<<" core_ms="<<coreAt<<" wiki_ms="<<wikiAt
        <<" total_ms="<<end<<" cpu_ms="<<cpuMs<<" rows="<<enriched.rows.size()<<" loadouts="<<saved.loadouts.loadouts.size()
        <<" arena_verify_ms="<<arenaVerify<<" wiki_verify_ms="<<wikiVerify<<" private_verify_ms="<<privateVerify
        <<" arena_command_ms="<<arenaBody<<" wiki_command_ms="<<wikiBody
        <<" join_ms="<<(coreAt-joinStart)
        <<" peak_rss_kib="<<ProcessRssKiB("VmHWM:")<<" settled_rss_kib="<<ProcessRssKiB("VmRSS:")<<"\n";
    assert(library.Close());assert(Cache::AccountCacheOwner().Close());assert(Cache::PublicCacheOwner().Close());
    assert(Cache::WikiCacheOwner().Close());assert(CI::RegistryOwner().Close());assert(Settings::Owner().Close());
}
// Production ZIPs already checksum-pinned by the offline benchmark driver.
// Exercise the same independent staging, canonical merge and owner reopening
// paths. No host callback, API key, transport, or new source acquisition.
void MeasureSeedInstall(const std::string& root,const std::string& anetZip,
    const std::string& wikiZip,const std::string& scenario){
    using namespace AlterEgo;
    namespace S=PublicSeed;
    const Storage::Paths paths(root);
    const bool arenaMissing=!FS::exists(paths.PublicCache());
    const bool wikiMissing=!FS::exists(paths.WikiCache());
    const bool repeat=scenario=="repeat";
    const bool arenaStage=arenaMissing||repeat,wikiStage=wikiMissing||repeat;
    assert(Cache::PublicCacheOwner().Reserve()&&Cache::WikiCacheOwner().Reserve());
    const auto start=Clock::now();const auto cpu=std::clock();
    auto measure=[&](auto work){const auto t=Clock::now();work();return std::chrono::duration<double,std::milli>(Clock::now()-t).count();};
    const auto arenaStageMs=measure([&]{if(arenaStage)S::Stage::StageFile(root,anetZip,true);});
    S::ImportReport report;S::ImportTimings arenaEvidence,wikiEvidence;
    const auto arenaInstallMs=measure([&]{
        if(arenaStage)assert(S::Stage::Consume(root,{},&report,&arenaEvidence)==S::InstallResult::Installed&&S::HasQualifiedImport(report));
        else assert(S::Stage::Consume(root)==S::InstallResult::Absent);
    });
    int64_t items=0;
    const auto arenaOpenMs=measure([&]{
        assert(Cache::PublicCacheOwner().Start(paths.PublicCache()));
        items=Cache::WithPublicCache(paths.PublicCache(),DB::Connection::OpenMode::Existing,[](auto& db){
            return db.Scalar("SELECT count(*) FROM reference_items");
        });
        assert(items>0);
    });
    const auto wikiStageMs=measure([&]{if(wikiStage)WikiSeed::StageFile(root,wikiZip,true);});
    unsigned downloads=0;
    const auto wikiInstallMs=measure([&]{
        const auto result=WikiSeed::InitializeWithDownload(root,nullptr,true,[&]{++downloads;},{},&wikiEvidence);
        if(result!=(wikiStage?S::InstallResult::Installed:S::InstallResult::Existing)||downloads!=0)
            std::cerr<<"Wiki install result="<<static_cast<int>(result)<<" downloads="<<downloads
                <<" import_failure="<<wikiEvidence.failure<<std::endl;
        assert(result==(wikiStage?S::InstallResult::Installed:S::InstallResult::Existing)&&downloads==0);
    });
    int64_t relationships=0;
    const auto wikiOpenMs=measure([&]{
        assert(Cache::WikiCacheOwner().Start(paths.WikiCache()));
        relationships=Cache::Wiki::WithDb(root,[](auto& db){return db.Scalar("SELECT count(*) FROM wiki_relationship");});
        assert(relationships>0);
    });
    assert(!S::Stage::HasPending(root)&&!S::Stage::HasPending(root,S::Stage::WikiPolicy));
    const auto total=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
    const auto cpuMs=1000.0*(std::clock()-cpu)/CLOCKS_PER_SEC;
    std::cout<<"seed_install arena_stage_ms="<<arenaStageMs<<" arena_install_ms="<<arenaInstallMs
        <<" arena_open_ms="<<arenaOpenMs<<" wiki_stage_ms="<<wikiStageMs
        <<" wiki_install_ms="<<wikiInstallMs<<" wiki_open_ms="<<wikiOpenMs
        <<" total_ms="<<total<<" cpu_ms="<<cpuMs<<" items="<<items<<" relationships="<<relationships
        <<" downloads="<<downloads<<" arena_rows_changed="<<arenaEvidence.rowChanges
        <<" wiki_rows_changed="<<wikiEvidence.rowChanges<<" inventory_invalidations="<<arenaEvidence.inventoryInvalidations
        <<" acquisition_invalidations="<<arenaEvidence.acquisitionInvalidations<<" wiki_invalidations="<<wikiEvidence.wikiInvalidations
        <<" peak_rss_kib="<<ProcessRssKiB("VmHWM:")
        <<" settled_rss_kib="<<ProcessRssKiB("VmRSS:")<<"\n";
    for(const auto& [dataset,count]:arenaEvidence.datasetChanges)if(count)
        std::cout<<"seed_dataset_changes "<<dataset<<" "<<count<<"\n";
    assert(Cache::WikiCacheOwner().Close()&&Cache::PublicCacheOwner().Close());
    assert(!FS::exists(FS::path(root)/"public-seed"));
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
    if(argc==6&&std::string(argv[1])=="seed_install"){MeasureSeedInstall(argv[2],argv[3],argv[4],argv[5]);return 0;}
    if(argc==5&&std::string(argv[1])=="progressive_prepare"){PrepareProgressiveFixture(argv[2],argv[3],argv[4]);return 0;}
    if(argc==3&&(std::string(argv[1])=="progressive_baseline"||std::string(argv[1])=="progressive_staged")){MeasureProgressive(argv[2],std::string(argv[1])=="progressive_staged");return 0;}
    // Run each mode in a fresh process against the same extracted official
    // fixture to obtain independent RSS high-water marks with /usr/bin/time.
    if(argc==3) {
        const std::string mode=argv[1];
        if(mode!="baseline"&&mode!="prototype"&&mode!="parity"&&
           mode!="startup_baseline"&&mode!="startup_typed"&&mode!="startup_parity"&&mode!="category_index")return 2;
        DB::Connection db(argv[2],DB::Connection::OpenMode::ReadOnly);
        if(db.Scalar("PRAGMA application_id")!=AlterEgo::Storage::Rev1::ArenaNet.applicationId||
           db.Scalar("PRAGMA user_version")!=Cache::kPublicSchemaVersion||
           !Cache::ItemSnapshotExists(db,Cache::ItemDataset::Details))return 2;
        if(mode=="category_index")MeasureIndex(db);
        else if(mode=="startup_baseline"||mode=="startup_typed") {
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
    IndexFixture();MappingFixture();OwnerTimingFixture();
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
    // Same-age seed observations are not writes, except canonical repair
    // of independently missing fields or promotion of another projection.
    {
        const auto rows=J::array({{{"id",42},{"name","Skin"},{"type","Armor"},{"subtype","Coat"},{"weight_class","Heavy"},
            {"flags",J::array({"HideIfLocked"})},{"restrictions",J::array()},{"dye_slot_count",1},
            {"dye_slot_materials",J::array({"cloth"})}}});
        const Cache::SkinFieldObservations observations{{42,{1000,1000,1000,{}}}};
        {DB::Transaction tx(db);Cache::StoreSkinRows(db,Cache::SkinProjection::Catalog,rows,nullptr,nullptr,&observations);tx.Commit();}
        const auto before=db.Scalar("SELECT total_changes()");
        {DB::Transaction tx(db);Cache::StoreSkinRows(db,Cache::SkinProjection::Catalog,rows,nullptr,nullptr,&observations);tx.Commit();}
        assert(db.Scalar("SELECT total_changes()")==before);
        db.Exec("UPDATE skins SET subtype='' WHERE id=42");
        const auto partial=db.Scalar("SELECT total_changes()");
        {DB::Transaction tx(db);Cache::StoreSkinRows(db,Cache::SkinProjection::Catalog,rows,nullptr,nullptr,&observations);tx.Commit();}
        assert(db.Scalar("SELECT total_changes()")==partial+1&&Cache::CommittedSkin(db,42).at("subtype")=="Coat");
        db.Exec("DELETE FROM skins WHERE id=42");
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
