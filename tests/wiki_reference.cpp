#include "ScratchDirectory.h"
#include "WikiReferenceFixtures.h"
#include "../src/WikiDatabase.h"
#include "../src/WikiReferenceStore.h"
#include "../src/UntrustedInput.h"
#include "../src/PublicDatabaseIdentity.h"
#include <cassert>
#include <chrono>
#include <iostream>
#include <algorithm>
#include <filesystem>

namespace W=AlterEgo::WikiReference;
namespace DB=AlterEgo::Database;
using Json=AlterEgo::Untrusted::Json;
using E=W::EntityType;
using D=W::ReferenceDataset;
using R=W::ScopeRole;
using K=W::Kind;
using Q=W::Qualification;
using F=W::Field;
namespace {
const W::Scope Vendor{D::Vendors,R::SoldItem,"Chest of Raider's One-Handed Weapons",0};
const W::Scope Container{D::Containers,R::Child,"Assaulter's Blade",0};
const W::Scope Collection{D::Collections,R::Group,"Bioluminescence",0};
const std::string VendorKey="Basic Magnetite Exchange Operative#vendor15";
const std::string VendorPage="Basic Magnetite Exchange Operative";
auto Page(const std::string& name){return W::ScopeIdentity::Page(name);}
auto Id(E type,uint32_t id){return W::ScopeIdentity::Numeric(type,id);}
Json Fixture(const char* s){return Json::parse(s);}
Json& Results(Json& j){return j["query"]["results"];}
Json& Row(Json& j){return Results(j).begin().value();}
Json& Fields(Json& j){return Row(j)["printouts"];}
void AddRow(Json& j,Json row,const std::string& key){
    row["fulltext"]=key;Results(j)[key]=std::move(row);
    j["query"]["meta"]["count"]=Results(j).size();
}
const W::Fact* Fact(const W::Relationship& r,F field){
    for(const auto& f:r.facts)if(f.field==field)return &f;
    return nullptr;
}
const W::Cost& Cost(const W::Relationship& r,const std::string& name){
    for(const auto& c:r.costs)if(c.reference==name)return c;
    throw std::runtime_error("Expected cost");
}
W::Relationship One(DB::Connection& db,K kind,bool subject,const W::ScopeIdentity& i){
    auto rows=W::ByEndpoint(db,kind,subject,i);assert(rows.size()==1);return rows.front();
}
W::Observation Parse(Json j,const W::Scope& scope,int64_t stamp){return W::ParseSmw(j.dump(),scope,stamp);}
void ParsingAndMerge(const std::string& path){
    AlterEgo::Cache::WikiCacheConnection db(path,DB::Connection::OpenMode::Create);
    auto vendor=Fixture(WikiFixtures::VendorFixture);
    auto v=Parse(vendor,Vendor,100);
    assert(v.qualification==Q::Partial&&v.relationships.size()==1&&!v.continuation);
    auto r=v.relationships.front();
    assert(r.object.id==86151&&r.subject.type==E::Vendor&&r.costs.size()==2&&r.costsCompleteAt==100);
    assert(Cost(r,"Coin").amount==150000&&Cost(r,"Magnetite Shard").amount==250);
    assert(r.locations.size()==1&&r.locations.front().observed==100);
    assert(W::ReadAvailability(r,F::Availability)==W::Availability::Current);
    assert(W::Merge(db,v,100).merged==1);
    assert(W::ReadAge(db,Vendor).qualified==100&&W::ReadAge(db,Vendor).coverage==0);
    auto original=One(db,K::Vendor,false,Id(E::Item,86151));
    assert(W::ByEndpoint(db,K::Vendor,false,Id(E::Skin,86151)).empty());
    assert(W::ByCostReference(db,"Coin").size()==1);
    assert(W::ByCost(db,Id(E::Currency,1)).empty());
    assert(W::AssociateCost(db,original.rowId,"Coin",Id(E::Currency,1),105,"synthetic independently qualified currency evidence"));
    assert(W::ByCost(db,Id(E::Currency,1)).size()==1&&W::ByCost(db,Id(E::Item,1)).empty());
    assert(!W::AssociateCost(db,original.rowId,"Coin",Id(E::Item,1),106,"conflicting association"));
    auto partial=vendor;
    Fields(partial)["Item ID"]=Json::array();
    Fields(partial).erase("Location");Fields(partial).erase("Vendor availability");
    Fields(partial)["Has item quantity"]=Json::array({"1"});
    Fields(partial)["Has item cost"][0]["Has item value"]["item"]=Json::array({" 160,000 "});
    Fields(partial)["Has item cost"][1]["Has item value"]["item"]=Json::array({"not a number"});
    AddRow(partial,Json{{"printouts",5},{"namespace",0},{"exists","1"}},"Malformed neighbor");
    auto p=Parse(partial,Vendor,200);
    assert(p.qualification==Q::Partial&&p.relationships.size()==1&&p.rejected==1);
    assert(p.relationships.front().costs.size()==1&&p.relationships.front().costsCompleteAt==0);
    assert(!p.relationships.front().object.id&&p.relationships.front().locations.empty());
    assert(W::Merge(db,p,200).merged==1);
    auto after=One(db,K::Vendor,false,Page(Vendor.page));
    assert(after.rowId==original.rowId&&after.object.id==86151&&after.object.observed==100);
    assert(after.locations.front().observed==100&&Fact(after,F::VendorAvailability)->observed==100);
    assert(Cost(after,"Magnetite Shard").amount==250&&Cost(after,"Magnetite Shard").observed==100);
    assert(Cost(after,"Coin").amount==160000&&Cost(after,"Coin").observed==200&&Cost(after,"Coin").mappedAt==105);
    assert(!after.costsCompleteAt&&W::ReadAge(db,Vendor).coverage==0);
    // A complete older seed may fill independently missing data but cannot
    // overwrite a newer local price, mapping or attempt.
    W::Merge(db,v,100,W::Origin::Seed);
    after=One(db,K::Vendor,false,Id(E::Item,86151));
    assert(Cost(after,"Coin").amount==160000&&Cost(after,"Coin").observed==200);
    assert(W::ReadAge(db,Vendor).attempt==200);
    auto invalid=W::ParseSmw("{broken",Vendor,300);assert(invalid.qualification==Q::Invalid);
    W::Merge(db,invalid,300);
    auto unavailable=invalid;unavailable.qualification=Q::Unavailable;W::Merge(db,unavailable,310);
    auto cancelled=invalid;cancelled.qualification=Q::Cancelled;W::Merge(db,cancelled,320);
    assert(W::ReadAge(db,Vendor).attempt==310&&W::ReadAge(db,Vendor).qualified==200);
    auto empty=vendor;Results(empty)=Json::object();empty["query"]["meta"]["count"]=0;
    assert(Parse(empty,Vendor,330).qualification==Q::Invalid);
    W::Merge(db,Parse(empty,Vendor,330),330);
    assert(W::ByEndpoint(db,K::Vendor,false,Page(Vendor.page)).size()==1);
    auto ambiguous=vendor;
    Fields(ambiguous)["Item ID"]=Json::array({86151,99999});
    auto amb=Parse(ambiguous,Vendor,400);assert(amb.relationships.size()==1);
    assert(amb.relationships.front().object.association==W::Association::Ambiguous);
    W::Merge(db,amb,400);
    after=One(db,K::Vendor,false,Page(Vendor.page));
    assert(after.object.id==86151&&after.object.observed==100&&after.object.candidates.size()==2);
    assert(after.object.candidateAt==400&&W::ByEndpoint(db,K::Vendor,false,Id(E::Item,99999)).empty());
    assert(Cost(after,"Coin").observed==400&&after.costsCompleteAt==400);
    // Exact descriptor mismatch invalidates only that field.
    auto descriptor=vendor;
    for(auto& d:descriptor["query"]["printrequests"])if(d["label"]=="Item ID")d["typeid"]="_txt";
    auto d=Parse(descriptor,Vendor,410);assert(d.relationships.size()==1&&!d.relationships.front().object.id&&d.relationships.front().costs.size()==2);
    auto warning=vendor;warning["warnings"]={{"main",{{"*","Unrecognized parameter: utm_source."}}}};
    assert(Parse(warning,Vendor,420).relationships.size()==1);
    warning["warnings"]["main"]["*"]="unknown warning";
    assert(Parse(warning,Vendor,420).relationships.empty());
    auto badCount=vendor;badCount["query"]["meta"]["count"]=99;badCount["query-continue-offset"]=20;
    auto b=Parse(badCount,Vendor,425);assert(b.relationships.size()==1&&!b.continuation);
    auto c=Parse(Fixture(WikiFixtures::ContainerFixture),Container,430);
    assert(c.qualification==Q::Partial&&c.relationships.size()==1&&c.relationships[0].object.id==85825);
    assert(!c.relationships[0].subject.id&&W::ReadSelection(c.relationships[0])==W::Selection::Choice);
    W::Merge(db,c,430);
    auto child=One(db,K::Container,false,Id(E::Item,85825));
    assert(W::ByEndpoint(db,K::Container,true,Id(E::Item,86151)).empty());
    assert(W::AssociateEndpoint(db,child.rowId,true,Vendor.page,Id(E::Item,86151),440,"independently qualified exact parent page evidence (synthetic)"));
    assert(W::ByEndpoint(db,K::Container,true,Id(E::Item,86151)).size()==1);
    auto other=Fixture(WikiFixtures::ContainerFixture);Fields(other)["Has contained item chance"]=Json::array({"Random"});
    auto o=Parse(other,Container,450);
    assert(W::ReadSelection(o.relationships[0])==W::Selection::Unknown);
    W::Merge(db,o,450);
    assert(Fact(One(db,K::Container,false,Id(E::Item,85825)),F::Selection)->observed==430);
    auto collection=Fixture(WikiFixtures::CollectionFixture);
    auto item=Row(collection);item["printouts"]["Has context"]=Json::array({"Item"});
    AddRow(collection,item,"Different item with same numeric ID");
    auto coll=Parse(collection,Collection,460);
    assert(coll.qualification==Q::Partial&&coll.continuation==20&&coll.relationships.size()==2);
    W::Merge(db,coll,460);
    assert(W::ByEndpoint(db,K::Collection,true,Page(Collection.page)).size()==2);
    assert(One(db,K::Collection,false,Id(E::Skin,5731)).object.page=="Luminescent Boots");
    assert(One(db,K::Collection,false,Id(E::Item,5731)).object.page=="Different item with same numeric ID");
    assert(W::ReadAge(db,Collection).coverage==0);
    // Unknown context can retain exact page membership without numeric join.
    auto unresolved=Fixture(WikiFixtures::CollectionFixture);
    Fields(unresolved).erase("Has context");
    auto unresolvedMember=Row(unresolved);
    Results(unresolved)=Json::object();AddRow(unresolved,unresolvedMember,"Unknown typed member");
    auto u=Parse(unresolved,Collection,470);
    assert(u.relationships.size()==1&&u.relationships[0].object.type==E::WikiPage&&!u.relationships[0].object.id);
    W::Merge(db,u,470);
    assert(W::ByEndpoint(db,K::Collection,false,Page("Unknown typed member")).size()==1);
    assert(W::ByEndpoint(db,K::AchievementReward,false,Id(E::Item,5731)).empty());
    db.Verify();
}
void Alternatives(const std::string& path){
    AlterEgo::Cache::WikiCacheConnection db(path,DB::Connection::OpenMode::Create);
    auto j=Fixture(WikiFixtures::VendorFixture);
    auto row=Row(j);
    row["printouts"]["Offer availability"]=Json::array({"Historical"});
    row["printouts"]["Has item quantity"]=Json::array({3});
    row["printouts"]["Has item cost"][0]["Has item value"]["item"]=Json::array({"250000"});
    AddRow(j,row,VendorPage+"#vendor16");
    W::Merge(db,Parse(j,Vendor,100),100);
    auto offers=W::ByEndpoint(db,K::Vendor,true,Page(VendorPage));
    assert(offers.size()==2);
    auto historical=std::find_if(offers.begin(),offers.end(),[](const auto& r){return W::ReadAvailability(r,F::Availability)==W::Availability::Historical;});
    assert(historical!=offers.end()&&W::ReadAvailability(*historical,F::VendorAvailability)==W::Availability::Current);
    auto reordered=j;auto a=Results(j).at(VendorKey),b=Results(j).at(VendorPage+"#vendor16");
    Results(reordered)=Json::object();AddRow(reordered,a,VendorPage+"#vendor16");AddRow(reordered,b,VendorKey);
    for(auto& r:Results(reordered))std::reverse(r["printouts"]["Has item cost"].begin(),r["printouts"]["Has item cost"].end());
    W::Merge(db,Parse(reordered,Vendor,200),200);
    auto later=W::ByEndpoint(db,K::Vendor,true,Page(VendorPage));
    assert(later.size()==2);
    for(const auto& offer:offers){
        auto i=std::find_if(later.begin(),later.end(),[&](const auto& x){return x.rowId==offer.rowId;});
        assert(i!=later.end()&&Cost(*i,"Coin").amount==Cost(offer,"Coin").amount&&i->observed==200);
    }
    // A new vendor has a legitimate incomplete offer. It is not discarded.
    auto portable=Fixture(WikiFixtures::VendorFixture);auto pr=Row(portable);
    pr["printouts"]["Has vendor"][0]["fulltext"]="Portable vendor";
    pr["printouts"].erase("Location");pr["printouts"].erase("Vendor availability");
    pr["printouts"].erase("Has item cost");pr["printouts"]["Item ID"]=Json::array({1,2});
    Results(portable)=Json::object();AddRow(portable,pr,"Portable vendor#vendor1");
    auto p=Parse(portable,Vendor,250);assert(p.relationships.size()==1);
    W::Merge(db,p,250);
    auto po=One(db,K::Vendor,true,Page("Portable vendor"));
    assert(po.costs.empty()&&po.locations.empty()&&W::ReadAvailability(po,F::VendorAvailability)==W::Availability::Unknown);
    assert(!po.object.id&&po.object.candidates.size()==2);
    assert(W::ByEndpoint(db,K::Vendor,false,Id(E::Item,1)).empty());
}
void DirectSkinAssociations(const std::string& path){
    AlterEgo::Cache::WikiCacheConnection db(path,DB::Connection::OpenMode::Create);
    auto j=Fixture(WikiFixtures::CollectionFixture);
    auto item=Row(j);
    // Direct refs and chained IDs from the retained owner-supplied C1
    // collection capture (Luminescent Boots Skin); never pair by position.
    auto& f=item["printouts"];
    f["Has context"]=Json::array({"Item"});f["Has game id"]=Json::array({67798});
    f["Has skin"]=Json::array();
    for(const auto* page:{"Luminescent Greaves","Luminescent Boots","Luminescent Shoes"})
        f["Has skin"].push_back(Json{{"fulltext",page},{"namespace",0},{"exists","1"}});
    f["Skin ID"]=Json::array({5723,5731,5718});
    AddRow(j,item,"Luminescent Boots Skin");
    auto observed=Parse(j,Collection,100);
    assert(observed.relationships.size()==5&&observed.qualification==Q::Partial);
    W::Merge(db,observed,100);
    auto links=W::ByEndpoint(db,K::SkinAssociation,true,Id(E::Item,67798));
    assert(links.size()==3);
    assert(W::ByEndpoint(db,K::SkinAssociation,false,Id(E::Skin,5731)).empty());
    auto boots=One(db,K::SkinAssociation,false,Page("Luminescent Boots"));
    assert(boots.subject.id==67798&&!boots.object.id&&boots.sourceContext==Collection.page);
    assert(W::AssociateEndpoint(db,boots.rowId,false,"Luminescent Boots",Id(E::Skin,5731),110,
        "synthetic independent exact skin identity proof"));
    // A malformed neighbor and reordered, incomplete chained IDs do not
    // destroy the direct associations or restamp the independent mapping.
    auto altered=j;auto& fields=Results(altered)["Luminescent Boots Skin"]["printouts"];
    fields["Skin ID"]=Json::array({5718,5731});
    fields["Has skin"].push_back(77);
    std::reverse(fields["Has skin"].begin(),fields["Has skin"].end());
    W::Merge(db,Parse(altered,Collection,200),200);
    assert(W::ByEndpoint(db,K::SkinAssociation,true,Id(E::Item,67798)).size()==3);
    boots=One(db,K::SkinAssociation,false,Id(E::Skin,5731));
    assert(boots.object.observed==110&&boots.observed==200);
    assert(W::ByEndpoint(db,K::SkinAssociation,false,Id(E::Item,5731)).empty());
    assert(W::ByEndpoint(db,K::AchievementRequirement,false,Id(E::Skin,5731)).empty());
    db.Verify();
}
void PortableMerge(const std::string& localPath,const std::string& stagePath){
    AlterEgo::Cache::WikiCacheConnection local(localPath,DB::Connection::OpenMode::Create);
    AlterEgo::Cache::WikiCacheConnection stage(stagePath,DB::Connection::OpenMode::Create);
    auto old=Parse(Fixture(WikiFixtures::VendorFixture),Vendor,100);
    auto fresh=Fixture(WikiFixtures::VendorFixture);
    Fields(fresh)["Has item cost"][0]["Has item value"]["item"]=Json::array({"180000"});
    W::Merge(local,Parse(fresh,Vendor,200),200);
    W::Merge(stage,old,100);
    W::RecordAttempt(stage,Vendor,500);
    auto c=Parse(Fixture(WikiFixtures::ContainerFixture),Container,150);
    W::Merge(stage,c,150);
    W::MergePortable(local,stage,600);
    assert(Cost(One(local,K::Vendor,false,Id(E::Item,86151)),"Coin").amount==180000);
    assert(W::ReadAge(local,Vendor).attempt==200&&W::ReadAge(local,Container).attempt==0);
    assert(W::ReadAge(local,Container).qualified==150);
    assert(W::ByEndpoint(local,K::Container,false,Id(E::Item,85825)).size()==1);
    // Source data is typed and verified, not an opaque SQLite copy.
    // A corrupt later group must roll back the entire staged merge.
    auto newer=Parse(Fixture(WikiFixtures::VendorFixture),Vendor,700);
    W::Merge(stage,newer,700);
    stage.Exec("UPDATE wiki_relationship SET object_type=1 WHERE kind=1");
    bool rejected=false;
    try{W::MergePortable(local,stage,800);}catch(const std::runtime_error&){rejected=true;}
    assert(rejected&&Cost(One(local,K::Vendor,false,Id(E::Item,86151)),"Coin").amount==180000);
    local.Verify();
}
void LegacyAndBenchmark(const std::string& path){
    using Clock=std::chrono::steady_clock;
    {
        AlterEgo::Cache::WikiCacheConnection db(path,DB::Connection::OpenMode::Create);
        db.Exec("INSERT INTO wiki_skin_freshness VALUES(7,11,12)");
        db.Exec("DROP TABLE wiki_relationship_candidate;DROP TABLE wiki_relationship_fact;DROP TABLE wiki_relationship_cost;DROP TABLE wiki_relationship_location;DROP TABLE wiki_relationship_age;DROP TABLE wiki_relationship;");
        db.Checkpoint();
    }
    {
        AlterEgo::Cache::WikiCacheConnection db(path,DB::Connection::OpenMode::ReadOnly);
        assert(db.Scalar("SELECT count(*) FROM wiki_skin_freshness")==1);
        assert(W::ByEndpoint(db,K::Vendor,false,Page(Vendor.page)).empty());
        assert(db.Scalar("SELECT count(*) FROM sqlite_schema WHERE name='wiki_relationship'")==0);
    }
    AlterEgo::Cache::WikiCacheConnection db(path,DB::Connection::OpenMode::Existing);
    assert(db.Scalar("SELECT success FROM wiki_skin_freshness WHERE skin_id=7")==11);
    assert(db.Scalar("PRAGMA application_id")==AlterEgo::Storage::Rev1::Wiki.applicationId);
    assert(db.Scalar("SELECT count(*) FROM sqlite_schema WHERE name IN ('reference_items','accounts','native_inventory_slots','commerce_latest_prices')")==0);
    assert(db.Checkpoint());
    const auto baseline=std::filesystem::file_size(std::filesystem::u8path(path));
    auto p=Parse(Fixture(WikiFixtures::VendorFixture),Vendor,100);
    const auto base=p.relationships.front();p.relationships.clear();
    for(unsigned n=0;n<500;++n){
        auto r=base;r.subject.page="Synthetic vendor "+std::to_string(n);
        r.sourceKey=r.subject.page+"#vendor1";r.object.associationSource=r.sourceKey;
        for(auto& f:r.facts)f.sourceKey=r.sourceKey;
        for(auto& c:r.costs)c.sourceKey=r.sourceKey;
        for(auto& l:r.locations)l.sourceKey=r.sourceKey;
        p.relationships.push_back(std::move(r));
    }
    const auto start=Clock::now();assert(W::Merge(db,p,100).merged==500);
    const auto written=Clock::now();
    for(unsigned n=0;n<500;++n){
        auto rows=W::ByEndpoint(db,K::Vendor,true,Page("Synthetic vendor "+std::to_string(n)));
        assert(rows.size()==1&&rows[0].costs.size()==2);
    }
    const auto queried=Clock::now();
    auto rows=W::ByEndpoint(db,K::Vendor,false,Id(E::Item,86151));assert(rows.size()==500);
    auto reverse=W::ByCostReference(db,"Coin");assert(reverse.size()==500);
    const auto reversed=Clock::now();
    assert(W::Merge(db,p,100,W::Origin::Seed).retained==500);
    const auto merged=Clock::now();
    {
        auto plan=db.Prepare("EXPLAIN QUERY PLAN SELECT id FROM wiki_relationship WHERE kind=0 AND object_type=0 AND object_id=86151");
        assert(plan.Step()&&plan.Text(3).find("wiki_relationship_object_id")!=std::string::npos);
    }
    assert(db.Checkpoint());
    const auto bytes=std::filesystem::file_size(std::filesystem::u8path(path));
    const auto micros=[](auto duration){return std::chrono::duration_cast<std::chrono::microseconds>(duration).count();};
    std::cout<<"wiki_reference: 500 synthetic offers, 1000 paired cost components; baseline_bytes="<<baseline
        <<" populated_bytes="<<bytes<<" delta_bytes="<<(bytes-baseline)<<" write_us="<<micros(written-start)
        <<" 500_indexed_lookup_us="<<micros(queried-written)<<" two_500_row_reverse_us="<<micros(reversed-queried)
        <<" repeat_merge_us="<<micros(merged-reversed)<<"\n";
    db.Verify();
}
}
int case_wiki_reference(int,char**){
    TestSupport::ScratchDirectory scratch("ae-wiki-reference");
    auto path=scratch.path("wiki.db");
    try{ParsingAndMerge(path);}catch(const std::exception& e){throw std::runtime_error(std::string("ParsingAndMerge: ")+e.what());}
    {AlterEgo::Cache::WikiCacheConnection db(path,DB::Connection::OpenMode::Existing);
     assert(W::ByEndpoint(db,K::Container,true,Id(E::Item,86151)).size()==1);
     assert(One(db,K::Vendor,false,Id(E::Item,86151)).object.candidateAt==400);
     assert(W::ByCost(db,Id(E::Currency,1)).size()==1&&W::ReadAge(db,Vendor).coverage==0);}
    Alternatives(scratch.path("alternatives.db"));
    DirectSkinAssociations(scratch.path("skin-association.db"));
    PortableMerge(scratch.path("local.db"),scratch.path("stage.db"));
    try{LegacyAndBenchmark(scratch.path("legacy.db"));}catch(const std::exception& e){throw std::runtime_error(std::string("LegacyAndBenchmark: ")+e.what());}
    return 0;
}
