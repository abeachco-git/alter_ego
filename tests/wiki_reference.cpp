#include "../src/Geography.h"
#include "ScratchDirectory.h"
#include "BoundedWait.h"
#include <fstream>
#include "WikiReferenceFixtures.h"
#include "../src/WikiDatabase.h"
#include "../src/WikiReferenceStore.h"
#include "../src/WikiCostQualification.h"
#include "../src/WikiIdentityQualification.h"
#include "../src/PublicCacheSchema.h"
#include "../src/WikiConsumerStore.h"
#include "../src/WikiStartupReferences.h"
#include "../src/StartupCoordinator.h"
#include "../src/AcquisitionSources.h"
#include "../src/ShoppingAcquisitionCore.h"
#include "../src/MarketAcquisitionCore.h"
#include "../src/TooltipCore.h"
#include "../src/WikiReferenceQuery.h"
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
    namespace A=AlterEgo::Acquisition;
    const auto selected=A::Numeric(E::Item,86151);
    const auto methods=A::WikiMethods(db,selected);
    assert(methods.wikiAvailable&&!methods.coverageComplete&&methods.alternatives.size()==1);
    assert(methods.alternatives.front().method==A::Method::Vendor&&methods.alternatives.front().components.size()==2);
    assert(methods.alternatives.front().componentsComplete&&methods.exactPages.count(Vendor.page)==1);
    assert(A::WikiMethods(db,A::Numeric(E::Skin,86151)).alternatives.empty());
    assert(W::SmwQuery(Vendor)=="[[Sells item::Chest of Raider's One-Handed Weapons]]|?Sells item|?Sells item.Has game id=Item ID|?Has vendor|?Has vendor.Located in=Location|?Has vendor.Has availability=Vendor availability|?Has availability=Offer availability|?Has item quantity|?Has item cost|?Has vendor section|?Has requirement|?Is purchasable during collection|?Has daily purchase cap|?Has weekly purchase cap|?Has seasonal purchase cap|?Has character purchase cap|?Has total purchase cap|limit=20|offset=0");
    assert(W::SmwRequest({D::Vendors,R::SoldItem,"Violet Antique Blade]]|[[Has game id::1",0}).empty());
    assert(!W::SmwRequest({D::Vendors,R::SoldItem,"Violet Antique Blade",0}).empty());
    bool truncated=false;
    const auto shoppingRows=W::QualifiedVendorOffers(db,10,truncated);
    assert(shoppingRows.size()==1&&!truncated&&shoppingRows.front().object.id==86151);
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
    const auto retained=A::WikiMethods(db,selected);
    assert(retained.alternatives.size()==1&&!retained.alternatives.front().componentsComplete);
    assert(retained.alternatives.front().components.size()==2&&retained.alternatives.front().oldestObserved==100);
    const auto reverse=A::WikiMethods(db,A::Numeric(E::Currency,1));
    assert(reverse.alternatives.size()==1&&reverse.alternatives.front().informational);
    assert(reverse.alternatives.front().components.size()==3);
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
    const auto noFacts=Parse(empty,Vendor,330);
    assert(noFacts.qualification==Q::NoFacts&&noFacts.relationships.empty());
    assert(!AlterEgo::WikiAcquisition::CompleteCoverage(noFacts.qualification));
    assert(!AlterEgo::WikiAcquisition::ApplyFact(noFacts.qualification,330,200,true));
    W::Merge(db,noFacts,330);
    assert(W::ReadAge(db,Vendor).attempt==310&&W::ReadAge(db,Vendor).qualified==200&&W::ReadAge(db,Vendor).coverage==0);
    assert(W::ByEndpoint(db,K::Vendor,false,Page(Vendor.page)).size()==1);
    assert(Cost(One(db,K::Vendor,false,Page(Vendor.page)),"Coin").observed==200);
    auto emptyContainer=Fixture(WikiFixtures::ContainerFixture);
    Results(emptyContainer)=Json::array();emptyContainer["query"]["meta"]["count"]=0;
    assert(Parse(emptyContainer,Container,331).qualification==Q::NoFacts);
    W::Merge(db,Parse(emptyContainer,Container,331),331);
    assert(W::ReadAge(db,Container).attempt==0&&W::ReadAge(db,Container).qualified==0);
    auto badEmpty=empty;badEmpty["query"]["meta"]["count"]=1;
    assert(Parse(badEmpty,Vendor,332).qualification==Q::Invalid);
    badEmpty=empty;badEmpty["query"]["printrequests"]=Json::array();
    assert(Parse(badEmpty,Vendor,333).qualification==Q::Invalid);
    badEmpty=empty;badEmpty["query-continue-offset"]=20;
    assert(Parse(badEmpty,Vendor,334).qualification==Q::Invalid);
    auto badRow=vendor;Fields(badRow).erase("Sells item");
    assert(Parse(badRow,Vendor,335).qualification==Q::Invalid);
    auto ambiguous=vendor;
    Fields(ambiguous)["Item ID"]=Json::array({86151,99999});
    auto amb=Parse(ambiguous,Vendor,400);assert(amb.relationships.size()==1);
    assert(amb.relationships.front().object.association==W::Association::Ambiguous);
    amb.relationships.front().facts.push_back({F::DailyCap,"4",400,VendorKey}); // synthetic restriction evidence
    W::Merge(db,amb,400);
    after=One(db,K::Vendor,false,Page(Vendor.page));
    assert(after.object.id==86151&&after.object.observed==100&&after.object.candidates.size()==2);
    assert(after.object.candidateAt==400&&W::ByEndpoint(db,K::Vendor,false,Id(E::Item,99999)).empty());
    assert(Cost(after,"Coin").observed==400&&after.costsCompleteAt==400);
    assert(W::ByEndpoint(db,K::Vendor,false,Id(E::Item,86151)).empty());
    assert(A::WikiMethods(db,selected).alternatives.empty());
    assert(W::QualifiedVendorOffers(db,10,truncated).empty());
    assert(W::QualifiedVendorOffers(db,std::set<uint32_t>{86151,99999},10,truncated).empty()&&!truncated);
    const auto pageTarget=A::Endpoint(after.object);
    assert(pageTarget.identity.type==E::WikiPage&&pageTarget.identity.text==Vendor.page&&A::WikiMethods(db,pageTarget).alternatives.size()==1);
    const auto disputedReverse=A::WikiMethods(db,A::Numeric(E::Currency,1));
    assert(disputedReverse.alternatives.size()==1&&disputedReverse.alternatives.front().components.front().target&&disputedReverse.alternatives.front().components.front().target->identity.type==E::WikiPage&&disputedReverse.alternatives.front().components.front().target->identity.text==Vendor.page);
    // Mirror the host bulk replay downgrade when there is no verified ANet
    // catalogue. The newer page observation supplies an unresolved singleton
    // but no new price/restriction evidence.
    auto singleton=Parse(vendor,Vendor,500);
    auto& single=singleton.relationships.front();
    single.object.candidates={*single.object.id};single.object.candidateAt=500;
    single.object.candidateSource=single.object.associationSource;
    single.object.id.reset();single.object.association=W::Association::Unresolved;
    single.object.associationSource.clear();
    single.costs.clear();single.costsCompleteAt=0;single.facts.clear();single.locations.clear();
    {
        AlterEgo::Cache::WikiCacheConnection copy(path+".dispute",DB::Connection::OpenMode::Create);
        // Seed import into an existing independently valid local row.
        W::Merge(copy,v,100);
        W::MergePortable(copy,db,400);
        AlterEgo::Cache::WikiCacheConnection stage(path+".singleton",DB::Connection::OpenMode::Create);
        W::Merge(stage,singleton,500,W::Origin::Seed);
        W::MergePortable(copy,stage,500);
    }
    W::Merge(db,singleton,500,W::Origin::Seed);
    const auto assertDisputed=[&](DB::Connection& target){
        const auto row=One(target,K::Vendor,false,Page(Vendor.page));
        assert(row.observed==500&&row.object.id==86151&&row.object.observed==100);
        assert(row.object.candidateAt==400&&row.object.candidates==std::vector<uint32_t>({86151,99999})&&
            row.object.candidateSource==VendorKey);
        assert(W::ByEndpoint(target,K::Vendor,false,Id(E::Item,86151)).empty()&&
            W::ByEndpoint(target,K::Vendor,false,Id(E::Item,99999)).empty());
        assert(A::WikiMethods(target,selected).alternatives.empty());
        assert(W::QualifiedVendorOffers(target,10,truncated).empty()&&!truncated);
        assert(W::QualifiedVendorOffers(target,std::set<uint32_t>{86151,99999},10,truncated).empty()&&!truncated);
        assert(A::WikiMethods(target,A::Endpoint(row.object)).alternatives.size()==1);
        assert(Cost(row,"Coin").amount==150000&&Cost(row,"Coin").observed==400&&row.costsCompleteAt==400);
        assert(Fact(row,F::DailyCap)&&Fact(row,F::DailyCap)->value=="4"&&Fact(row,F::DailyCap)->observed==400);
        assert(W::ReadAge(target,Vendor).qualified==500&&W::ReadAge(target,Vendor).coverage==0);
    };
    assertDisputed(db);
    // Also import the already-merged disputed row into a clean destination.
    {
        AlterEgo::Cache::WikiCacheConnection stage(path+".merged-dispute",DB::Connection::OpenMode::Create);
        W::MergePortable(stage,db,500);
    }
    {
        AlterEgo::Cache::WikiCacheConnection stage(path+".merged-dispute",DB::Connection::OpenMode::Existing);
        assertDisputed(stage);
    }
    {
        AlterEgo::Cache::WikiCacheConnection copy(path+".dispute",DB::Connection::OpenMode::Existing);
        assertDisputed(copy);
        const auto row=One(copy,K::Vendor,false,Page(Vendor.page));
        assert(row.object.id==86151&&row.object.observed==100&&row.object.candidateAt==400&&row.object.candidates.size()==2);
        assert(W::ByEndpoint(copy,K::Vendor,false,Id(E::Item,86151)).empty()&&W::ByEndpoint(copy,K::Vendor,false,Id(E::Item,99999)).empty());
        assert(Cost(row,"Coin").observed==400);
        assert(!W::AssociateEndpoint(copy,row.rowId,false,Vendor.page,Id(E::Item,86151),400,"equal evidence"));
        assert(W::AssociateEndpoint(copy,row.rowId,false,Vendor.page,Id(E::Item,86151),501,"independent identity fixture"));
        assert(W::ByEndpoint(copy,K::Vendor,false,Id(E::Item,86151)).size()==1&&W::ByEndpoint(copy,K::Vendor,false,Id(E::Item,99999)).empty());
        assert(W::QualifiedVendorOffers(copy,10,truncated).size()==1);
        // Equal-age competing exact IDs reopen the dispute, regardless of
        // order; a strictly newer independent resolution may choose either.
        auto exact=vendor;Fields(exact)["Item ID"]=Json::array({99999});
        W::Merge(copy,Parse(exact,Vendor,501),501);
        assert(W::ByEndpoint(copy,K::Vendor,false,Id(E::Item,86151)).empty());
        assert(W::ByEndpoint(copy,K::Vendor,false,Id(E::Item,99999)).empty());
        assert(W::AssociateEndpoint(copy,row.rowId,false,Vendor.page,Id(E::Item,99999),502,"independent corrected identity fixture"));
        assert(W::ByEndpoint(copy,K::Vendor,false,Id(E::Item,99999)).size()==1&&W::ByEndpoint(copy,K::Vendor,false,Id(E::Item,86151)).empty());
        const auto corrected=W::QualifiedVendorOffers(copy,std::set<uint32_t>{86151,99999},10,truncated);
        assert(corrected.size()==1&&!truncated&&corrected.front().object.id==99999);
    }
    assert(W::AssociateEndpoint(db,after.rowId,false,Vendor.page,Id(E::Item,86151),501,"independent identity fixture"));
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
void PartialAlternatives(const std::string& path,const std::string& stagePath){
    AlterEgo::Cache::WikiCacheConnection db(path,DB::Connection::OpenMode::Create);
    AlterEgo::Cache::WikiCacheConnection stage(stagePath,DB::Connection::OpenMode::Create);
    const auto partial=[&](const std::string& key,int which,int64_t stamp){
        auto j=Fixture(WikiFixtures::VendorFixture);
        auto row=Row(j);
        auto& costs=row["printouts"]["Has item cost"];
        // Preserve one source-supported component and make its neighbor invalid.
        costs[which==0?1:0]["Has item value"]["item"]=Json::array({"unknown"});
        Results(j)=Json::object();AddRow(j,row,key);
        auto o=Parse(j,Vendor,stamp);
        assert(o.relationships.size()==1&&o.relationships.front().costs.size()==1&&!o.relationships.front().costsCompleteAt);
        return o;
    };
    const auto check=[&](size_t count){
        auto rows=W::ByEndpoint(db,K::Vendor,true,Page(VendorPage));
        assert(rows.size()==count);
        for(const auto& row:rows)assert(row.costs.size()==1&&!row.costsCompleteAt);
    };
    W::Merge(db,partial(VendorKey,0,100),100);
    W::Merge(db,partial(VendorPage+"#vendor16",1,200),200);
    check(2);
    // Even a reused ordinal cannot establish a compound from disjoint costs.
    W::Merge(db,partial(VendorKey,1,300),300);
    check(3);
    W::Merge(db,partial(VendorKey,1,310),310);
    check(3);
    auto rows=W::ByEndpoint(db,K::Vendor,true,Page(VendorPage));
    auto coin=std::find_if(rows.begin(),rows.end(),[](const auto& v){return v.costs.front().reference=="Coin";});
    assert(coin!=rows.end()&&coin->costs.front().observed==100);
    // Staged partial data with a fresh ordinal also cannot union components.
    W::Merge(stage,partial(VendorPage+"#vendor17",0,400),400);
    W::MergePortable(db,stage,500);check(4);
    W::MergePortable(db,stage,500);check(4);
    db.Verify();
}
void CompetingAlternatives(const std::string& path){
    AlterEgo::Cache::WikiCacheConnection db(path,DB::Connection::OpenMode::Create);
    auto j=Fixture(WikiFixtures::VendorFixture);
    auto row=Row(j);
    row["printouts"]["Has item cost"][1]["Has item value"]["item"]=Json::array({"500"});
    AddRow(j,row,VendorPage+"#vendor16");
    W::Merge(db,Parse(j,Vendor,100),100);
    // First incoming row is an exact full alternative. Reserving it must
    // not make the remaining ambiguous partial row uniquely identifiable.
    auto ambiguous=j;
    auto& p=Results(ambiguous)[VendorPage+"#vendor16"]["printouts"];
    p["Has item cost"][1]["Has item value"]["item"]=Json::array({"invalid"});
    W::Merge(db,Parse(ambiguous,Vendor,200),200);
    auto rows=W::ByEndpoint(db,K::Vendor,true,Page(VendorPage));
    assert(rows.size()==3);
    size_t partial=0,full=0;
    for(const auto& r:rows){
        if(!r.costsCompleteAt){assert(r.costs.size()==1&&r.costs.front().reference=="Coin");++partial;}
        else{
            assert(r.costs.size()==2);++full;
            if(Cost(r,"Magnetite Shard").amount==500)assert(Cost(r,"Coin").observed==100);
            else assert(Cost(r,"Magnetite Shard").amount==250);
        }
    }
    assert(partial==1&&full==2);
    W::Merge(db,Parse(ambiguous,Vendor,210),210);
    assert(W::ByEndpoint(db,K::Vendor,true,Page(VendorPage)).size()==3);
    db.Verify();
}
void CrossContextStaged(const std::string& localPath,const std::string& stagePath){
    AlterEgo::Cache::WikiCacheConnection local(localPath,DB::Connection::OpenMode::Create);
    AlterEgo::Cache::WikiCacheConnection stage(stagePath,DB::Connection::OpenMode::Create);
    const W::Scope other{D::Collections,R::Group,"Synthetic other collection",0};
    auto make=[&](const W::Scope& scope,int64_t stamp){
        auto j=Fixture(WikiFixtures::CollectionFixture);
        auto row=Row(j);auto& f=row["printouts"];
        f["Has context"]=Json::array({"Item"});
        f["Has game id"]=Json::array({67798});
        f["Is part of collection"][0]["fulltext"]=scope.page;
        f["Has skin"]=Json::array({Json{{"fulltext","Luminescent Boots"},{"namespace",0},{"exists","1"}}});
        Results(j)=Json::object();AddRow(j,row,"Luminescent Boots Skin");
        return Parse(j,scope,stamp);
    };
    W::Merge(local,make(Collection,300),300);
    W::Merge(stage,make(Collection,100),100);
    W::Merge(stage,make(other,200),200);
    assert(W::ByEndpoint(stage,K::SkinAssociation,true,Id(E::Item,67798)).size()==2);
    auto a=One(local,K::SkinAssociation,true,Id(E::Item,67798));
    assert(W::AssociateEndpoint(local,a.rowId,false,"Luminescent Boots",Id(E::Skin,5731),310,"qualified synthetic local mapping"));
    W::MergePortable(local,stage,500);
    auto verify=[&]{
        const auto links=W::ByEndpoint(local,K::SkinAssociation,true,Id(E::Item,67798));
        assert(links.size()==2);
        for(const auto& link:links){
            if(link.sourceContext==Collection.page){
                assert(link.rowId==a.rowId&&link.observed==300&&link.object.id==5731&&link.object.observed==310);
            }else{assert(link.sourceContext==other.page&&link.observed==200&&!link.object.id);}
        }
        assert(W::ReadAge(local,Collection).qualified==300&&W::ReadAge(local,Collection).attempt==300);
        assert(W::ReadAge(local,other).qualified==200&&W::ReadAge(local,other).attempt==0);
        assert(W::ByEndpoint(local,K::Collection,true,Page(other.page)).size()==1);
    };
    verify();W::MergePortable(local,stage,500);verify();
    local.Verify();
}
void CompleteListEvidence(const std::string& localPath,const std::string& stagePath){
    AlterEgo::Cache::WikiCacheConnection local(localPath,DB::Connection::OpenMode::Create);
    AlterEgo::Cache::WikiCacheConnection stage(stagePath,DB::Connection::OpenMode::Create);
    auto j=Fixture(WikiFixtures::VendorFixture);
    W::Merge(local,Parse(j,Vendor,100),100);
    auto one=j;Fields(one)["Has item cost"].erase(1);
    auto complete=Parse(one,Vendor,200);
    assert(complete.relationships.size()==1&&W::CoherentCompleteCosts(complete.relationships.front()));
    W::Merge(stage,complete,200);
    // SQLite-valid but impossible list evidence must not erase the omitted
    // currency. Its independently valid component can still be observed.
    stage.Exec("UPDATE wiki_relationship_cost SET observed=150");
    auto staged=One(stage,K::Vendor,true,Page(VendorPage));
    assert(!staged.costsCompleteAt&&staged.costs.front().observed==150);
    W::MergePortable(local,stage,300);
    auto kept=One(local,K::Vendor,true,Page(VendorPage));
    assert(kept.costs.size()==2&&Cost(kept,"Coin").observed==150&&Cost(kept,"Magnetite Shard").observed==100);
    // Fully coherent newer replacement may remove the omitted component.
    W::Merge(local,complete,200);
    auto replaced=One(local,K::Vendor,true,Page(VendorPage));
    assert(replaced.costs.size()==1&&replaced.costsCompleteAt==200&&W::CoherentCompleteCosts(replaced));
    // An independently restamped equal component is not a new complete list.
    auto later=Parse(one,Vendor,250);
    later.relationships.front().costsCompleteAt=0;
    W::Merge(local,later,250);
    auto renewed=One(local,K::Vendor,true,Page(VendorPage));
    assert(renewed.costsCompleteAt==200&&renewed.costs.front().observed==250&&W::CoherentCompleteCosts(renewed));
    // Staged list older than a retained component cannot replace membership.
    auto mixed=Parse(j,Vendor,220);
    W::Merge(local,mixed,220,W::Origin::Seed);
    assert(One(local,K::Vendor,true,Page(VendorPage)).costs.size()==1);
    // A mixed-provenance marker is also downgraded, not allowed to remove.
    auto bad=Parse(j,Vendor,400);
    bad.relationships.front().costs[0].sourceKey=VendorPage+"#vendor99";
    assert(!W::CoherentCompleteCosts(bad.relationships.front()));
    assert(!W::ValidRelationship(bad.relationships.front(),Vendor,400));
    W::Merge(local,bad,400);
    for(const auto& r:W::ByEndpoint(local,K::Vendor,true,Page(VendorPage)))
        if(r.costs.size()==2)assert(!r.costsCompleteAt);
    local.Verify();
}
void DungeonOfferRestrictions(const std::string& path){
    namespace A=AlterEgo::Acquisition;
    AlterEgo::Cache::WikiCacheConnection db(path,DB::Connection::OpenMode::Create);
    const W::Scope scope{D::Vendors,R::SoldItem,"Axe of the Dragon's Deep",0};
    auto wire=Fixture(WikiFixtures::VendorFixture);
    auto row=Row(wire);auto& f=row["printouts"];
    const std::string vendor="Dungeon Armor and Weapons/The Ruined City of Arah";
    f["Sells item"]=Json::array({{{"fulltext",scope.page},{"namespace",0},{"exists",1}}});
    f["Item ID"]=Json::array();f["Has vendor"]=Json::array({{{"fulltext",vendor},{"namespace",0},{"exists",1}}});
    f["Vendor availability"]=Json::array();f["Offer availability"]=Json::array({"Current"});
    f["Has item quantity"]=Json::array({1});
    f["Location"]=Json::array({{{"fulltext","Fort Marriner"},{"namespace",0},{"exists",1}}});
    f["Has vendor section"]=Json::array({"The Ruined City of Arah: Weapons"});
    auto cost=f["Has item cost"].front();
    cost["Has item value"]["item"]=Json::array({"300"});
    cost["Has item currency"]["item"]=Json::array({"Tale of Dungeon Delving"});
    f["Has item cost"]=Json::array({cost});
    f["Has requirement"]=Json::array({"the explorable mode of [[The Ruined City of Arah]] 5 times"});
    auto& print=wire["query"]["printrequests"];
    print.erase(std::remove_if(print.begin(),print.end(),[](const auto& d){return d.value("label",std::string{})=="Has requirement";}),print.end());
    print.push_back({{"label","Has requirement"},{"key","Has_requirement"},{"typeid","_txt"},{"mode",1}});
    Results(wire)=Json::object();AddRow(wire,row,vendor+"#vendor47");
    auto parsed=Parse(wire,scope,100);
    assert(parsed.relationships.size()==1&&Fact(parsed.relationships.front(),F::Condition));
    assert(Fact(parsed.relationships.front(),F::Condition)->value=="Complete The Ruined City of Arah (explorable) 5 times");
    assert(Cost(parsed.relationships.front(),"Tale of Dungeon Delving").amount==300);
    auto method=A::WikiMethod(parsed.relationships.front());
    assert(method.purchaseRestricted&&method.detail.find("Complete The Ruined City of Arah (explorable) 5 times")!=std::string::npos);
    W::Merge(db,parsed,100,W::Origin::Seed);
    W::VerifyPortableRows(db,100);
    DB::Connection anet(":memory:",DB::Connection::OpenMode::Create);
    DB::Migrate(anet,AlterEgo::Cache::kPublicApplicationId,AlterEgo::Cache::kPublicSchemaVersion,AlterEgo::Cache::CreatePublicCacheSchema);
    anet.Exec(R"SQL(INSERT INTO reference_items(id,name,complete,verified_at,default_skin) VALUES
        (17872,'Axe of the Dragon''s Deep',1,90000000,4445),
        (17891,'Axe of the Dragon''s Deep',1,90000000,4445),
        (17910,'Axe of the Dragon''s Deep',1,90000000,4445),
        (31777,'Orrian Axe',1,90000000,4445))SQL");
    assert(W::ReconcileCataloguePages(db,anet,"fixture:verified catalogue")==0);
    assert(W::CataloguePageResolver(anet).Read(E::Item,scope.page).ids.size()==3);
    const auto pages=A::ReadSkinPageProofs(anet,{scope.page},nullptr,4445);
    assert(pages.size()==1&&pages.at(scope.page).items.size()==3);
    const auto target=A::Numeric(E::Skin,4445);
    auto methods=A::WikiMethods(db,target,&pages);
    assert(methods.alternatives.size()==1&&methods.alternatives.front().method==A::Method::Vendor);
    assert(A::WikiMethods(db,A::Numeric(E::Item,17872)).alternatives.empty());
    bool truncated=false;
    auto offers=W::SkinPageRows(db,K::Vendor,pages,10,truncated);
    assert(!truncated&&offers.size()==1&&offers.front().first==4445&&!offers.front().second.object.id);
    anet.Exec("UPDATE reference_items SET default_skin=999 WHERE id=17910");
    assert(A::ReadSkinPageProofs(anet,{scope.page},nullptr,4445).empty());
    anet.Exec("UPDATE reference_items SET default_skin=4445 WHERE id=17910");
    // Single exact catalogue candidate on a different source page.
    auto unique=parsed;unique.scope.page="Orrian Axe";unique.relationships.front().object.page="Orrian Axe";
    unique.relationships.front().sourceKey=vendor+"#vendor48";
    W::Merge(db,unique,100,W::Origin::Seed);
    assert(W::ReconcileCataloguePages(db,anet,"fixture:verified catalogue")==1);
    auto qualified=One(db,K::Vendor,false,Id(E::Item,31777));
    assert(qualified.object.observed==90&&qualified.observed==100);
    assert(W::ReconcileCataloguePages(db,anet,"fixture:verified catalogue")==0);
    auto bad=parsed;
    // Explicitly change the condition, not the neighboring source fields.
    for(auto& fact:bad.relationships.front().facts)if(fact.field==F::Condition)fact.value="unqualified copied prose";
    assert(!W::ValidRelationship(bad.relationships.front(),scope,100));
    auto historical=row;
    historical["printouts"]["Has vendor"][0]["fulltext"]=vendor+"/historical";
    historical["printouts"]["Has requirement"]=Json::array();
    Results(wire)=Json::object();AddRow(wire,historical,vendor+"/historical#vendor29");
    auto old=Parse(wire,scope,100);
    assert(old.relationships.size()==1&&W::ReadAvailability(old.relationships.front(),F::VendorAvailability)==W::Availability::Historical);
    assert(!A::VisibleAcquisition(A::WikiMethod(old.relationships.front()).availability));
    W::Merge(db,old,100,W::Origin::Seed);
    assert(W::SkinPageRows(db,K::Vendor,pages,10,truncated).size()==1);
    auto conflict=parsed;auto& identity=conflict.relationships.front().object;
    identity.candidates={99999};identity.candidateAt=100;identity.candidateSource=conflict.relationships.front().sourceKey;
    W::Merge(db,conflict,100,W::Origin::Seed);
    assert(W::SkinPageRows(db,K::Vendor,pages,10,truncated).empty());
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
    // Reusing a transaction's merge statements must not carry pair bindings
    // or scope ages from a previous group, and older imports are idempotent.
    const auto count=local.Scalar("SELECT count(*) FROM wiki_relationship");
    const auto beforeChanges=local.Scalar("SELECT total_changes()");
    const auto beforeGeneration=AlterEgo::Cache::WikiRelationshipGeneration();
    W::MergePortable(local,stage,600);
    assert(local.Scalar("SELECT count(*) FROM wiki_relationship")==count);
    assert(local.Scalar("SELECT total_changes()")==beforeChanges);
    assert(AlterEgo::Cache::WikiRelationshipGeneration()==beforeGeneration);
    assert(Cost(One(local,K::Vendor,false,Id(E::Item,86151)),"Coin").amount==180000);
    assert(W::ByEndpoint(local,K::Container,false,Id(E::Item,85825)).size()==1);
    assert(W::ReadAge(local,Vendor).qualified==200&&W::ReadAge(local,Vendor).attempt==200);
    assert(W::ReadAge(local,Container).qualified==150&&W::ReadAge(local,Container).attempt==0);
    // Source data is typed and verified, not an opaque SQLite copy.
    // A corrupt later group must roll back the entire staged merge.
    auto newer=Parse(Fixture(WikiFixtures::VendorFixture),Vendor,700);
    W::Merge(stage,newer,700);
    stage.Exec("UPDATE wiki_relationship SET object_type=1 WHERE kind=1");
    bool rejected=false;
    try{W::MergePortable(local,stage,800);}catch(const std::runtime_error&){rejected=true;}
    assert(rejected&&Cost(One(local,K::Vendor,false,Id(E::Item,86151)),"Coin").amount==180000);
    local.Verify();
    // Repeat-group proof cache must not survive a relationship mutation.
    // A retained first group caches a valid global proof; the next adds an
    // independently mapped contradiction; the final unknown must not inherit it.
    {
        AlterEgo::Cache::WikiCacheConnection dest(localPath+".token",DB::Connection::OpenMode::Create);
        AlterEgo::Cache::WikiCacheConnection input(stagePath+".token",DB::Connection::OpenMode::Create);
        auto observation=Parse(Fixture(WikiFixtures::VendorFixture),Vendor,100);
        auto group=[&](const std::string& vendor){
            auto next=observation;auto& r=next.relationships.front();
            r.subject.page=vendor;r.sourceKey=vendor+"#vendor1";r.object.associationSource=r.sourceKey;
            for(auto& fact:r.facts)fact.sourceKey=r.sourceKey;
            for(auto& cost:r.costs)cost.sourceKey=r.sourceKey;
            for(auto& location:r.locations)location.sourceKey=r.sourceKey;
            return next;
        };
        auto a=group("A token proof"),b=group("B conflicting proof"),c=group("C unknown proof");
        assert(W::Merge(dest,a,100).merged==1);
        assert(W::AssociateCostToken(dest,"Coin",Id(E::Currency,1),110,"fixture:cache-proof")==1);
        for(const auto* o:{&a,&b,&c})assert(W::Merge(input,*o,100).merged==1);
        const auto conflict=One(input,K::Vendor,true,Page("B conflicting proof"));
        assert(W::AssociateCost(input,conflict.rowId,"Coin",Id(E::Item,1),120,"fixture:independent-conflict"));
        W::MergePortable(dest,input,130);
        const auto unknown=One(dest,K::Vendor,true,Page("C unknown proof"));
        auto raw=dest.Prepare("SELECT mapped_id FROM wiki_relationship_cost WHERE relationship=? AND reference='Coin'");
        raw.Bind(1,unknown.rowId);assert(raw.Step()&&raw.IsNull(0));raw.Reset();
        assert(dest.Scalar("SELECT count(*) FROM wiki_relationship_cost WHERE reference='Coin' AND mapped_id IS NOT NULL")==2);
        dest.Verify();
    }
}
void LegacyAndBenchmark(const std::string& path){
    using Clock=std::chrono::steady_clock;
    {
        AlterEgo::Cache::WikiCacheConnection db(path,DB::Connection::OpenMode::Create);
        db.Exec("INSERT INTO wiki_skin_freshness VALUES(7,11,12)");
        db.Exec("DROP TABLE wiki_relationship_restriction;DROP TABLE wiki_relationship_wallet_resource;DROP TABLE wiki_relationship_wallet_attempt;");
        db.Exec("ALTER TABLE wiki_relationship_cost DROP COLUMN unit_multiplier");
        db.Exec("DROP TABLE wiki_event_classification_start;DROP TABLE wiki_event_classification;DROP TABLE wiki_rotation_fact;DROP TABLE wiki_consumer_age;DROP TABLE wiki_fractal_rotation_set;DROP TABLE wiki_fractal_rotation_scale;DROP TABLE wiki_fractal_rotation;DROP TABLE wiki_raid_rotation_name;DROP TABLE wiki_raid_rotation;DROP TABLE wiki_vault_fact;DROP TABLE wiki_event_discovery_start;DROP TABLE wiki_event_discovery;DROP TABLE wiki_event_destination_evidence;");
        db.Checkpoint();
    }
    {
        AlterEgo::Cache::WikiCacheConnection db(path,DB::Connection::OpenMode::ReadOnly);
        assert(db.Scalar("SELECT count(*) FROM sqlite_schema WHERE name='wiki_relationship'")==1);
        assert(db.Scalar("SELECT count(*) FROM sqlite_schema WHERE name='wiki_event_destination_evidence'")==0);
    }
    {
        AlterEgo::Cache::WikiCacheConnection db(path,DB::Connection::OpenMode::Existing);
        assert(db.Scalar("SELECT count(*) FROM sqlite_schema WHERE name='wiki_event_destination_evidence'")==1);
        db.Exec("DROP TABLE wiki_relationship_restriction;DROP TABLE wiki_relationship_wallet_resource;DROP TABLE wiki_relationship_wallet_attempt;");
        db.Exec("ALTER TABLE wiki_relationship_cost DROP COLUMN unit_multiplier");
        db.Exec("DROP TABLE wiki_event_classification_start;DROP TABLE wiki_event_classification;DROP TABLE wiki_rotation_fact;DROP TABLE wiki_consumer_age;DROP TABLE wiki_fractal_rotation_set;DROP TABLE wiki_fractal_rotation_scale;DROP TABLE wiki_fractal_rotation;DROP TABLE wiki_raid_rotation_name;DROP TABLE wiki_raid_rotation;DROP TABLE wiki_vault_fact;DROP TABLE wiki_event_discovery_start;DROP TABLE wiki_event_discovery;DROP TABLE wiki_event_destination_evidence;");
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
    namespace A=AlterEgo::Acquisition;
    const auto selected=A::Numeric(E::Item,86151);
    const auto beginResolve=Clock::now();
    auto methods=A::WikiMethods(db,selected);
    const auto afterRead=Clock::now();
    assert(methods.alternatives.size()==500);
    size_t lookups=0;
    const auto graph=A::Resolve(selected,{},[&](const A::Target&){++lookups;return methods;});
    const auto afterGraph=Clock::now();
    assert(lookups==1&&graph.truncated&&graph.alternatives.size()==127);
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
        <<" repeat_merge_us="<<micros(merged-reversed)<<" acquisition_500_offer_projection_us="<<micros(afterRead-beginResolve)
        <<" bounded_graph_us="<<micros(afterGraph-afterRead)<<"\n";
    db.Verify();
}
}

void AcquisitionGraphFixtures(){
    namespace A=AlterEgo::Acquisition;
    auto item=[](uint32_t id){return A::Target{A::ScopeIdentity::Numeric(E::Item,id),E::Item,{}};};
    auto need=[](std::string key,A::Target t,int64_t n){return A::Component{key,key,t,n};};
    auto route=[](std::string key,std::vector<A::Component> c){
        A::MethodEvidence m;m.key=key;m.label=key;m.method=A::Method::Vendor;
        m.components=std::move(c);m.componentsComplete=true;return m;
    };
    std::map<A::Target,int> calls;
    auto lookup=[&](const A::Target& t){
        ++calls[t];A::Methods m;m.localAvailable=true;
        const auto id=t.identity.id;
        if(id==1)m.alternatives={route("a",{need("x",item(2),4),need("y",{A::ScopeIdentity::Numeric(E::Currency,2),E::Currency,{}},5)}),route("b",{need("z",item(2),1)})};
        else if(id==2&&t.identity.type==E::Item)m.alternatives={route("back",{need("cycle",item(1),1)}),route("forward",{need("next",item(3),1)})};
        else if(id>2)m.alternatives={route("forward",{need("next",item(id+1),1)})};
        return m;
    };
    A::Expansion ex;
    auto root=A::Resolve(item(1),ex,lookup);
    assert(root.alternatives.size()==2&&calls.size()==1&&root.alternatives[0].requirements.empty());
    calls.clear();ex.open={{"a"},{"a","x"},{"a","x","back"},{"a","y"},{"b"},{"b","z"}};
    root=A::Resolve(item(1),ex,lookup);
    assert(root.alternatives[0].requirements.size()==2);
    auto& a=root.alternatives[0].requirements[0];
    assert(a.child&&a.child->alternatives[0].requirements[0].boundary==A::Boundary::Cycle);
    assert(root.alternatives[1].requirements[0].child&&calls[item(2)]==1&&calls.size()==3);
    A::Path p={"a","x"};
    for(int i=0;i<4;++i){p.push_back("forward");ex.open.insert(p);p.push_back("next");ex.open.insert(p);}
    root=A::Resolve(item(1),ex,lookup);
    auto* cur=root.alternatives[0].requirements[0].child.get();
    for(int i=0;i<2;++i)cur=cur->alternatives[i==0?1:0].requirements[0].child.get();
    auto& boundary=cur->alternatives[0].requirements[0];
    assert(boundary.boundary==A::Boundary::FurtherExpansion);
    ex.further.insert(boundary.path);
    root=A::Resolve(item(1),ex,lookup);
    cur=root.alternatives[0].requirements[0].child.get();
    for(int i=0;i<2;++i)cur=cur->alternatives[i==0?1:0].requirements[0].child.get();
    assert(cur->alternatives[0].requirements[0].child);
    root=A::Resolve(item(1),ex,lookup,{4,8,2,32});
    assert(root.alternatives.size()==1&&root.truncated&&root.alternatives[0].truncated);
    // Refresh may add/reorder alternatives without invalidating an open path.
    auto changed=[&](const A::Target& t){
        auto m=lookup(t);
        if(t.identity.id==1){m.alternatives.insert(m.alternatives.begin(),route("new",{}));std::reverse(m.alternatives.begin(),m.alternatives.end());}
        return m;
    };
    auto refreshed=A::Resolve(item(1),ex,changed);
    const auto kept=std::find_if(refreshed.alternatives.begin(),refreshed.alternatives.end(),[](const auto& m){return m.evidence.key=="a";});
    assert(kept!=refreshed.alternatives.end()&&kept->expanded&&kept->requirements.size()==2);
    assert(A::RequiredQuantity(5,2,3)==9&&!A::RequiredQuantity(5,{},3));
    assert(!A::RequiredQuantity(INT64_MAX,1,2));
    // Retain independently qualified per-method costs even when the output
    // count or stochastic acquisition total cannot be established.
    auto method=route("partial",{need("known-cost",item(3),5)});
    const auto& cost=method.components.front();
    auto amount=A::AmountFor(method,cost,2);
    assert(amount.perMethod==5&&!amount.required);
    method.outputQuantity=1;amount=A::AmountFor(method,cost,2);
    assert(amount.perMethod==5&&amount.required==10);
    method.method=A::Method::Container;method.selection=A::Selection::Random;
    amount=A::AmountFor(method,cost,2);assert(amount.perMethod==5&&!amount.required);
    const auto partial=A::CompareStock(2,5,false);
    const auto verified=A::CompareStock(2,5,true);
    const auto unknown=A::CompareStock(0,5,false);
    assert(partial.available==2&&!partial.shortage&&verified.shortage==3);
    assert(!unknown.available&&!unknown.shortage);
    assert(A::CompareStock(0,5,true).available==0&&A::CompareStock(0,5,true).shortage==5);
    A::ResourceCoverage balances;balances.Add(partial);balances.Add(verified);balances.Add(unknown);balances.Add(A::CompareStock(0,5,true));
    assert(balances.complete==2&&balances.partial==1&&balances.unknown==1);
    assert(A::ResourceBalanceText(A::CompareStock(850,600,true),600)=="(Have 850)");
    assert(A::ResourceBalanceText(A::CompareStock(450,600,true),600)=="(Have 450; 150 short)");
    assert(A::ResourceBalanceText(A::CompareStock(0,600,true),600)=="(Have 0; 600 short)");
    assert(A::ResourceBalanceText(A::CompareStock(0,600,false),600).empty());
    assert(A::ResourceBalanceText(A::CompareStock(450,600,false),600)=="(Have at least 450)");
    assert(A::ResourceBalanceText(A::CompareStock(600,600,true),600)=="(Have 600)");
    using Balance=A::ResourceAvailability;
    assert(A::ClassifyResourceAvailability(A::CompareStock(850,600,true),600)==Balance::Sufficient);
    assert(A::ClassifyResourceAvailability(A::CompareStock(600,600,true),600)==Balance::Sufficient);
    assert(A::ClassifyResourceAvailability(A::CompareStock(450,600,true),600)==Balance::Shortage);
    assert(A::ClassifyResourceAvailability(A::CompareStock(0,600,true),600)==Balance::Shortage);
    assert(A::ClassifyResourceAvailability(A::CompareStock(850,600,false),600)==Balance::Sufficient);
    assert(A::ClassifyResourceAvailability(A::CompareStock(450,600,false),600)==Balance::Partial);
    assert(A::ClassifyResourceAvailability(A::CompareStock(0,600,false),600)==Balance::Hidden);
    assert(A::ClassifyResourceAvailability(A::CompareStock(450,{},true),{})==Balance::Known);
    assert(A::ClassifyResourceAvailability(A::CompareStock(450,{},false),{})==Balance::Partial);
    assert(A::ResourceBalanceText(A::CompareStock(450,{},true),{})=="(Have 450)");
    assert(A::ResourceBalanceText(A::CompareStock(850,600,false),600)=="(Have at least 850)");
    assert(A::VisibleAcquisition(A::Availability::Unknown)&&A::VisibleAcquisition(A::Availability::Current));
    assert(!A::VisibleAcquisition(A::Availability::Historical));
    {
        using Method=A::Method;
        const auto small=A::GroupPresentationSources(std::vector<Method>{Method::Vendor,Method::Vendor,Method::Market});
        assert(small.size()==3&&small[0].indices==std::vector<size_t>{0}&&small[1].indices==std::vector<size_t>{1});
        const auto large=A::GroupPresentationSources(std::vector<Method>{Method::Vendor,Method::Market,Method::Vendor,Method::Container});
        assert(large.size()==3&&(large[0].indices==std::vector<size_t>{0,2})&&large[1].indices==std::vector<size_t>{1});
        const auto one=A::GroupPresentationSources(std::vector<Method>(4,Method::Vendor));
        assert(one.size()==1&&one[0].indices.size()==4);
        assert(A::GroupPresentationSources(std::vector<Method>{}).empty());
        A::Node node;
        for(auto method:{Method::Market,Method::Vendor,Method::Container,Method::Vendor,Method::Container}){
            A::RouteNode entry;entry.evidence.method=method;node.alternatives.push_back(std::move(entry));
        }
        const auto separated=A::GroupNodeSources(node,true);
        assert(separated.size()==2&&separated[0].indices==std::vector<size_t>({1,3})&&separated[1].indices==std::vector<size_t>({2,4}));
        const auto ordinary=A::GroupNodeSources(node);
        assert(ordinary.size()==3&&ordinary[0].key==Method::Market&&ordinary[0].indices==std::vector<size_t>{0});
        node.alternatives.resize(1);assert(A::GroupNodeSources(node,true).empty()&&A::GroupNodeSources(node).size()==1);
        A::Node vendorNode;
        for(int i=0;i<5;++i){
            A::RouteNode r;r.evidence.method=Method::Vendor;r.evidence.key="offer"+std::to_string(i);
            r.evidence.vendorPage=i==4?"Other page":"Vendor page";
            r.evidence.vendorLocations=i==2?std::vector<std::string>{"Different location"}:
                i==1?std::vector<std::string>{"B","A"}:std::vector<std::string>{"A","B"};
            if(i==3)r.evidence.vendorPage.clear();
            vendorNode.alternatives.push_back(std::move(r));
        }
        const auto grouped=A::GroupVendorSources(vendorNode,{0,1,2,3,4});
        assert(grouped.size()==4&&(grouped.front().indices==std::vector<size_t>{0,1}));
        assert(grouped[1].indices==std::vector<size_t>{2}&&grouped[2].indices==std::vector<size_t>{3});
        A::MethodEvidence offer;offer.method=Method::Vendor;
        A::Component cost;cost.label="Verified source label";cost.quantity=1;offer.components.push_back(cost);
        assert(A::ExchangeHeading(offer)=="Verified source label x1");
        const auto exact=AlterEgo::TooltipCore::CoinDisplay(9785467);
        const auto compact=AlterEgo::TooltipCore::CoinDisplay(9785467,true);
        assert(exact.gold==978&&exact.silver==54&&exact.copper==67&&exact.showCopper);
        assert(compact.gold==978&&compact.silver==54&&compact.showSilver&&!compact.showCopper);
        const auto smallWallet=AlterEgo::TooltipCore::CoinDisplay(99,true);
        assert(smallWallet.gold==0&&smallWallet.silver==0&&smallWallet.showSilver&&!smallWallet.showCopper);
        assert(A::ClassifyResourceAvailability(A::CompareStock(99,98,true),98)==Balance::Sufficient);
        assert(A::ClassifyResourceAvailability(A::CompareStock(99,100,true),100)==Balance::Shortage);
        using Group=A::RequiredStockGroup;
        assert(A::ClassifyRequiredStock(A::CompareStock(5,5,false),5)==Group::Available);
        assert(A::ClassifyRequiredStock(A::CompareStock(2,5,true),5)==Group::Partial);
        assert(A::ClassifyRequiredStock(A::CompareStock(0,5,true),5)==Group::NotFound);
        assert(A::ClassifyRequiredStock(A::CompareStock(0,5,false),5)==Group::Unknown);
        assert(A::ClassifyRequiredStock(A::CompareStock(2,5,false),5)==Group::Unknown);
    }
    auto historic=route("obsolete",{});historic.availability=A::Availability::Historical;
    auto unknownRoute=route("unknown",{});unknownRoute.availability=A::Availability::Unknown;
    auto currentRoute=route("current",{});currentRoute.availability=A::Availability::Current;
    auto visibleRoot=A::Resolve(item(1),{},[&](const A::Target&){A::Methods m;m.alternatives={historic,unknownRoute,currentRoute};return m;});
    assert(visibleRoot.alternatives.size()==2&&visibleRoot.alternatives.front().evidence.key=="unknown"&&
        visibleRoot.alternatives.back().evidence.key=="current");
    auto emptyRoot=A::Resolve(item(1),{},[&](const A::Target&){A::Methods m;m.alternatives={historic};return m;});
    assert(emptyRoot.alternatives.empty());
    assert(!A::ShowOutputQuantity({})&&!A::ShowOutputQuantity(1)&&A::ShowOutputQuantity(5));
    A::SelectionFence fence;
    auto selected=fence.Current();
    assert(fence.Matches(selected));
    auto newSelection=fence.Advance();
    assert(!fence.Matches(selected)&&fence.Matches(newSelection));
    fence.Advance();assert(!fence.Matches(newSelection));
}

void ShoppingOfferFixtures(){
    namespace A=AlterEgo::Acquisition;
    const auto coin=A::Numeric(E::Currency,1,"Coin"),karma=A::Numeric(E::Currency,2,"Karma");
    const auto shards=A::Numeric(E::Currency,28,"Magnetite Shard"),egg=A::Numeric(E::Item,28,"Chak Egg");
    A::MethodEvidence method;method.key="mixed";method.label="Vendor";method.method=A::Method::Vendor;
    method.availability=A::Availability::Current;
    method.outputQuantity=1;method.componentsComplete=true;method.conditional=true;
    method.components={A::Required("coin",coin,12000),A::Required("karma",karma,100),A::Required("shard",shards,3),A::Required("egg",egg,4)};
    std::map<A::ScopeIdentity,int64_t> available{{coin.identity,50000},{karma.identity,200},{shards.identity,4},{egg.identity,4}};
    auto stock=[&](const A::Target& target,std::optional<int64_t> needed){
        const auto it=available.find(target.identity);
        return it==available.end()?A::StockProgress{}:A::CompareStock(it->second,needed,true);
    };
    method.vendorPage="Exact Vendor";method.vendorLocations={"Exact Location"};
    // No name proximity or unrelated offer matching. The real resolver
    // supplies a single exact geography identity and observed marker type.
    const auto qualified=A::ReadVendorLocationFallbacks([](uint32_t id,const std::string&){
        AlterEgo::Geography::LocationResolution result;
        AlterEgo::Geography::QualifiedLocation fact;
        fact.kind="poi";fact.type="waypoint";fact.observedUs=1;
        if(id==902){fact.map=326;fact.name="Trade Commons Waypoint";}
        else if(id==937){fact.map=218;fact.name="Wrong Waypoint";}
        else {fact.map=50;fact.name="Fort Marriner Waypoint";result.ambiguous=true;}
        result.fact=fact;return result;
    });
    assert(qualified.size()==1&&qualified.at("Trade Commons")=="[&BIYDAAA=]");
    auto locationMethod=method;
    locationMethod.vendorLocations={"Trade Commons","Trade Commons, Hoelbrak","Fort Marriner"};
    A::ApplyVendorLocationFallbacks(locationMethod,qualified);
    assert(locationMethod.vendorWaypoints.size()==1&&locationMethod.vendorWaypoints.count("Trade Commons"));
    const auto locationOffer=A::PurchaseFromMethod(locationMethod,123,A::PurchaseSource::Vendor,true,stock);
    assert(locationOffer.vendorWaypoints==locationMethod.vendorWaypoints);
    A::ApplyVendorLocationFallbacks(method,qualified);
    assert(method.vendorWaypoints.empty());
    locationMethod.availability=A::Availability::Historical;
    A::ApplyVendorLocationFallbacks(locationMethod,qualified);
    assert(locationMethod.vendorWaypoints.empty());
    const auto estimate=A::PurchaseFromMethod(A::CulturalArmorEstimate(100),0,A::PurchaseSource::Vendor,false,stock);
    assert(estimate.gold==100&&estimate.goldOnly&&estimate.availabilityUnknown&&estimate.stale&&estimate.purchaseRestricted);
    assert(!A::ComparableGold(estimate)&&!A::CanonicalCoinVendor(estimate)&&estimate.vendorPage.empty());
    auto mixed=A::PurchaseFromMethod(method,123,A::PurchaseSource::Vendor,true,stock);
    assert(mixed.vendorPage=="Exact Vendor"&&mixed.vendorLocations==method.vendorLocations);
    assert(mixed.gold==12000&&!mixed.goldOnly&&mixed.costs.size()==4&&mixed.affordable==A::Decision::Yes&&mixed.requirements==A::Decision::Unknown);
    available[egg.identity]=3;
    auto shortOffer=A::PurchaseFromMethod(method,123,A::PurchaseSource::Vendor,true,stock);
    assert(shortOffer.affordable==A::Decision::No);
    available.erase(egg.identity);
    auto unknown=A::PurchaseFromMethod(method,123,A::PurchaseSource::Vendor,true,stock);
    assert(unknown.affordable==A::Decision::Unknown);
    assert(A::PurchaseFromMethod(method,123,A::PurchaseSource::Vendor,false,stock).affordable==A::Decision::Unknown);
    method.availability=A::Availability::Historical;
    assert(A::PurchaseFromMethod(method,123,A::PurchaseSource::Vendor,true,stock).requirements==A::Decision::No);
    const auto hidden=A::PurchaseFromMethod(method,123,A::PurchaseSource::Vendor,true,stock);
    assert(hidden.vendorPage.empty()&&hidden.vendorLocations.empty());
    method.availability=A::Availability::Current;
    method.componentsComplete=false;
    assert(!A::PurchaseFromMethod(method,123,A::PurchaseSource::Vendor,true,stock).gold);
    method.componentsComplete=true;method.components={A::Required("karma",karma,100)};
    auto nonGold=A::PurchaseFromMethod(method,123,A::PurchaseSource::Vendor,true,stock);
    assert(nonGold.gold==0&&!nonGold.goldOnly&&nonGold.affordable==A::Decision::Yes);
    method.components.push_back({"unknown","Unknown material",{},5});
    auto unresolved=A::PurchaseFromMethod(method,123,A::PurchaseSource::Vendor,true,stock);
    assert(!unresolved.gold&&unresolved.affordable==A::Decision::Unknown);
    method.components={A::Required("coin",coin,13000)};
    Skinventory::PriceInfo marketPrice;marketPrice.item_id=123;marketPrice.tradeable=true;
    marketPrice.fetched_at_unix=100;marketPrice.sell_price=13000;marketPrice.sell_quantity=1;
    const auto market=A::ProjectMarketPurchase(marketPrice,123,160,3600);
    assert(market&&market->item==123&&market->fresh&&market->method.availability==A::Availability::Current);
    assert(market->method.observed==100&&market->method.components.front().observed==100);
    assert(market->method.components.front().target&&A::SameTarget(*market->method.components.front().target,coin)&&market->method.components.front().quantity==13000);
    auto tp=A::PurchaseFromMethod(market->method,market->item,A::PurchaseSource::TradingPost,market->fresh,stock);
    assert(tp.item==123&&tp.observed==100&&A::ComparableGold(tp));
    const auto retained=A::ProjectMarketPurchase(marketPrice,123,3700,3600);
    assert(retained&&!retained->fresh&&retained->method.availability==A::Availability::Unknown);
    const auto staleMarket=A::PurchaseFromMethod(retained->method,retained->item,A::PurchaseSource::TradingPost,retained->fresh,stock);
    assert(staleMarket.stale&&!A::ComparableGold(staleMarket)&&staleMarket.gold==13000);
    assert(!A::ProjectMarketPurchase(marketPrice,124,160,3600));
    assert(!A::ProjectMarketPurchase(marketPrice,123,99,3600));
    auto futureCandidate=marketPrice;futureCandidate.item_id=124;futureCandidate.sell_price=20000;futureCandidate.fetched_at_unix=200;
    const auto mixedClock=Skinventory::SelectSkinPrice({123,124},{{123,marketPrice},{124,futureCandidate}});
    assert(mixedClock&&!A::ProjectMarketPurchase(*mixedClock,123,160,3600));
    assert(A::ProjectMarketPurchase(*mixedClock,123,200,3600)->fresh);
    auto invalidMarket=marketPrice;invalidMarket.fetched_at_unix=0;
    assert(!A::ProjectMarketPurchase(invalidMarket,123,160,3600));
    invalidMarket=marketPrice;invalidMarket.sell_quantity=0;
    assert(!A::ProjectMarketPurchase(invalidMarket,123,160,3600));
    invalidMarket=marketPrice;invalidMarket.sell_price=0;
    assert(!A::ProjectMarketPurchase(invalidMarket,123,160,3600));
    invalidMarket=marketPrice;invalidMarket.tradeable=false;
    assert(!A::ProjectMarketPurchase(invalidMarket,123,160,3600));
    method.components={A::Required("coin",coin,10000)};
    auto vendor=A::PurchaseFromMethod(method,123,A::PurchaseSource::Vendor,true,stock);
    assert(A::CanonicalCoinVendor(vendor)&&vendor.vendorPage=="Exact Vendor");
    assert(!A::PreferGold(estimate,tp)&&A::PreferGold(tp,estimate));
    auto otherMethod=method;otherMethod.vendorPage="Different Vendor";otherMethod.vendorLocations={"Second Location","Third Location"};
    const auto other=A::PurchaseFromMethod(otherMethod,456,A::PurchaseSource::Vendor,true,stock);
    assert(other.vendorPage=="Different Vendor"&&other.vendorLocations==otherMethod.vendorLocations);
    assert(vendor.vendorPage=="Exact Vendor"&&vendor.vendorLocations==method.vendorLocations);
    otherMethod.vendorLocations.clear();
    assert(A::PurchaseFromMethod(otherMethod,456,A::PurchaseSource::Vendor,true,stock).vendorLocations.empty());
    assert(tp.goldOnly&&tp.goldProgress&&tp.goldProgress->available==50000&&tp.costs.empty());
    A::PurchaseFilters coins;coins.resources={"currency:1"};
    assert(A::MatchesOffer(tp,1,2,coins)&&!A::MatchesOffer(nonGold,2,2,coins));
    const auto owned=A::StockOffer({123,1});assert(!A::MatchesOffer(owned,3,2,coins));
    std::vector<A::PurchaseOffer> offers{tp,vendor,mixed,nonGold,owned};
    assert(A::PreferGold(vendor,tp)&&A::PreferGold(owned,vendor)&&!A::PreferGold(nonGold,vendor));
    // TP wins equal complete copper totals, regardless of input order.
    // A cheap per-unit bundle is not cheap if its full purchase costs more.
    const auto choose=[](const std::vector<A::PurchaseOffer>& rows){
        const auto match=A::GroupOffers(rows,0,0,{},[](size_t){return true;});
        assert(match.indices.size()==rows.size());
        return std::make_pair(rows[match.representative].source,match.counted);
    };
    auto tied=vendor;tied.gold=tp.gold;
    assert(choose({tied,tp})==std::make_pair(A::PurchaseSource::TradingPost,true));
    assert(choose({tp,tied})==std::make_pair(A::PurchaseSource::TradingPost,true));
    assert(choose({tp,vendor})==std::make_pair(A::PurchaseSource::Vendor,true));
    auto bundle=method;bundle.outputQuantity=3;bundle.components={A::Required("coin",coin,15000)};
    const auto expensiveBundle=A::PurchaseFromMethod(bundle,123,A::PurchaseSource::Vendor,true,stock);
    assert(expensiveBundle.gold==15000&&expensiveBundle.outputQuantity==3&&choose({tp,expensiveBundle}).first==A::PurchaseSource::TradingPost);
    bundle.components={A::Required("coin",coin,12000)};
    const auto cheapBundle=A::PurchaseFromMethod(bundle,123,A::PurchaseSource::Vendor,true,stock);
    assert(cheapBundle.gold==12000&&choose({tp,cheapBundle}).first==A::PurchaseSource::Vendor);
    auto staleVendor=vendor;staleVendor.stale=true;
    auto staleTp=tp;staleTp.stale=true;
    auto restricted=vendor;restricted.purchaseRestricted=true;
    auto unmet=vendor;unmet.requirements=A::Decision::No;
    auto historical=vendor;historical.historical=true;
    auto unknownAvailability=vendor;unknownAvailability.availabilityUnknown=true;
    assert(!A::MatchesOffer(historical,0,0,{}));
    assert(A::GroupOffers(std::vector<A::PurchaseOffer>{historical},0,0,{},[](size_t){return true;}).indices.empty());
    const auto visible=A::GroupOffers(std::vector<A::PurchaseOffer>{historical,tp},0,0,{},[](size_t){return true;});
    assert(visible.indices.size()==1&&visible.representative==1&&visible.counted);
    for(const auto& alternative:{staleVendor,restricted,unmet,unknownAvailability,mixed,unresolved})
        assert(choose({tp,alternative})==std::make_pair(A::PurchaseSource::TradingPost,true));
    assert(choose({staleTp,mixed})==std::make_pair(A::PurchaseSource::Vendor,false));
    assert(choose({staleTp,staleVendor})==std::make_pair(A::PurchaseSource::Vendor,false));
    assert(choose({staleTp,vendor})==std::make_pair(A::PurchaseSource::Vendor,true));
    assert(choose({mixed,unresolved}).first==A::PurchaseSource::Vendor);
    assert(choose({tp})==std::make_pair(A::PurchaseSource::TradingPost,true));
    assert(choose({staleTp})==std::make_pair(A::PurchaseSource::TradingPost,false));
    assert(choose({tp,vendor,owned})==std::make_pair(A::PurchaseSource::Stock,true));
    restricted.requirements=A::Decision::Yes;
    assert(choose({tp,restricted})==std::make_pair(A::PurchaseSource::Vendor,true));
    // Exercise the same representative classification, summary and price
    // ordering used by the Shopping renderer, not a test-only counter.
    using ResultSource=A::ShoppingResultSource;
    const auto resultFor=[](const std::vector<A::PurchaseOffer>& rows,int source=0){
        const auto match=A::GroupOffers(rows,source,0,{},[](size_t){return true;});
        assert(!match.indices.empty());
        return A::ClassifyShoppingResult(rows[match.representative],match.counted);
    };
    const auto estimateResult=resultFor({estimate});
    const auto tpResult=resultFor({estimate,tp});
    const auto vendorResult=resultFor({estimate,vendor});
    const auto stockResult=resultFor({estimate,tp,vendor,owned});
    assert(estimateResult.source==ResultSource::Estimate&&!estimateResult.comparablePrice);
    assert(tpResult.source==ResultSource::TradingPost&&tpResult.comparablePrice==13000);
    assert(vendorResult.source==ResultSource::Vendor&&vendorResult.comparablePrice==10000);
    assert(stockResult.source==ResultSource::Stock&&stockResult.comparablePrice==0);
    assert(resultFor({estimate,owned}).source==ResultSource::Stock);
    assert(resultFor({estimate,tied,tp}).source==ResultSource::TradingPost);
    assert(resultFor({estimate,tp,vendor}).source==ResultSource::Vendor);
    assert(std::string(A::ShoppingSourceLabel(estimateResult.source))=="Estimate");
    A::ShoppingSummary summary;
    for(const auto& result:{estimateResult,tpResult,vendorResult,stockResult})summary.Add(result);
    assert(summary.estimateCount==1&&summary.tpCount==1&&summary.vendorCount==1&&summary.stockCount==1);
    assert(summary.tpTotal==13000&&summary.vendorTotal==10000);
    assert(!A::ClassifyShoppingResult(estimate,true).comparablePrice);
    auto higherEstimate=estimate;higherEstimate.gold=500000;
    for(bool ascending:{true,false}){
        assert(A::CompareShoppingPrice(tpResult,estimateResult,ascending)<0);
        assert(A::CompareShoppingPrice(estimateResult,vendorResult,ascending)>0);
        assert(A::CompareShoppingPrice(estimateResult,resultFor({higherEstimate}),ascending)==0);
    }
    assert(A::CompareShoppingPrice(vendorResult,tpResult,true)<0);
    assert(A::CompareShoppingPrice(vendorResult,tpResult,false)>0);
    assert(A::MatchesOffer(estimate,0,0,{})&&A::MatchesOffer(estimate,0,1,coins));
    assert(!A::MatchesOffer(estimate,1,0,{})&&!A::MatchesOffer(estimate,2,0,{})&&!A::MatchesOffer(estimate,3,0,{}));
    assert(A::GroupOffers(std::vector<A::PurchaseOffer>{estimate,owned},2,0,{},[](size_t){return true;}).indices.empty());
    assert(resultFor({estimate,tp,owned},1).source==ResultSource::Stock);
    assert(resultFor({estimate,vendor,owned},2).source==ResultSource::Stock);
    assert(resultFor({estimate,owned},3).source==ResultSource::Stock);
    assert(resultFor({estimate,tp},1).source==ResultSource::TradingPost);
    assert(resultFor({estimate,vendor},2).source==ResultSource::Vendor);
    A::PurchaseFilters filters;
    filters.resources={"item:28"};filters.affordability=1;filters.requirements=3;
    assert(A::MatchesOffer(mixed,2,2,filters)&&!A::MatchesOffer(vendor,2,2,filters)&&!A::MatchesOffer(mixed,2,1,filters));
    assert(!A::MatchesSkinOffer(owned,offers,2,2,filters));
    filters.resources={"currency:28"};assert(A::MatchesOffer(mixed,2,2,filters));
    filters.resources={"currency:2"};assert(A::MatchesOffer(nonGold,2,1,filters));
    filters.requirements=1;assert(!A::MatchesOffer(nonGold,2,1,filters));
    filters={};assert(A::MatchesSkinOffer(owned,offers,1,1,filters)&&A::MatchesSkinOffer(owned,offers,2,1,filters));
    assert(A::MatchesOffer(owned,3,1,filters)&&!A::MatchesOffer(tp,3,1,filters));
    // Two costs mapped to the same typed resource must be added before
    // checking affordability, not compared independently.
    method.components={A::Required("one",karma,150),A::Required("two",karma,150)};
    const auto combined=A::PurchaseFromMethod(method,123,A::PurchaseSource::Vendor,true,stock);
    assert(combined.costs.size()==1&&combined.costs.front().component.quantity==300&&combined.costs.front().required==300&&combined.affordable==A::Decision::No);
    A::Expansion expand;expand.open.insert({method.key});
    size_t lookups=0;
    auto graph=A::Resolve(A::Numeric(E::Item,123),expand,[&](const A::Target&){++lookups;A::Methods m;m.alternatives={method};return m;});
    assert(graph.alternatives.front().requirements.size()==1&&lookups==1);
    assert(A::AmountFor(method,graph.alternatives.front().requirements.front().evidence,1).required==combined.costs.front().required);
    auto partial=method;partial.components.back().quantity.reset();
    const auto uncertain=A::PurchaseFromMethod(partial,123,A::PurchaseSource::Vendor,true,stock);
    assert(uncertain.costs.size()==1&&uncertain.costs.front().component.quantity==150&&uncertain.costs.front().component.quantityPartial&&
        !uncertain.costs.front().required&&uncertain.affordable==A::Decision::Unknown);
    // Shopping evaluates exactly the immediate resources; never invokes graph lookup.
    size_t stockReads=0;
    auto direct=A::PurchaseFromMethod(method,123,A::PurchaseSource::Vendor,true,[&](const A::Target& t,std::optional<int64_t> needed){
        ++stockReads;assert(t.identity.type==E::Currency&&t.identity.id==2);
        return stock(t,needed);
    });
    assert(stockReads==1&&direct.costs.size()==1&&lookups==1);
    method.outputQuantity=3;
    auto multiple=A::PurchaseFromMethod(method,123,A::PurchaseSource::Vendor,true,stock);
    assert(multiple.costs.front().required==300); // one purchase batch, not a fractional price

    // Independently qualified quote is visible but does not win a confirmed
    // current purchase comparison until both source states are Current.
    W::Relationship availabilityRow;
    availabilityRow.kind=K::Vendor;availabilityRow.subject.page="Fixture vendor";
    availabilityRow.facts={{F::Availability,"Current",100,"fixture"},{F::Quantity,"1",100,"fixture"}};
    availabilityRow.costs={{"Coin",1000,100,Id(E::Currency,1),100,"fixture","fixture"}};
    availabilityRow.costsCompleteAt=100;availabilityRow.observed=100;
    const auto quote=[&]{return A::PurchaseFromMethod(A::WikiMethod(availabilityRow),123,A::PurchaseSource::Vendor,true,stock);};
    auto unknownQuote=quote();assert(unknownQuote.availabilityUnknown&&unknownQuote.gold==1000);
    const std::vector<A::PurchaseOffer> compared{unknownQuote,tp};
    auto pick=A::GroupOffers(compared,0,0,{},[](size_t){return true;});
    assert(pick.counted&&pick.representative==1&&pick.indices.size()==2);
    pick=A::GroupOffers({unknownQuote},0,0,{},[](size_t){return true;});
    assert(!pick.counted&&pick.indices.size()==1);
    availabilityRow.facts[0].field=F::VendorAvailability;
    assert(quote().availabilityUnknown);
    availabilityRow.facts.push_back({F::Availability,"Current",100,"fixture"});
    assert(!quote().availabilityUnknown&&!quote().historical);
    availabilityRow.facts[0].value="Historical";assert(quote().historical);
    availabilityRow.facts[0].value="Current";availabilityRow.facts.back().value="Historical";assert(quote().historical);
    availabilityRow.facts.back().value="Current";
    availabilityRow.facts.push_back({F::DailyCap,"1",100,"fixture"});
    assert(quote().purchaseRestricted&&!A::ComparableGold(quote()));
    const auto grouped=A::GroupOffers(offers,0,0,{},[](size_t){return true;});
    assert(grouped.indices.size()==5&&grouped.counted&&offers[grouped.representative].source==A::PurchaseSource::Stock);
    filters.resources={"item:28"};const auto selected=A::GroupOffers(offers,0,0,filters,[](size_t){return true;});
    assert(selected.indices.size()==1&&!selected.counted&&offers[selected.representative].key=="mixed");
}
// Admission is independent of observation ages. Exercise the exact gate
// used by the selected worker's Queue and Start, with instrumented queue and
// transport callbacks. Missing and uniformly stale seed projections stay local.
void ParsedCostAssociation(const std::string& path,const std::string& imported){
    namespace A=AlterEgo::Acquisition;
    AlterEgo::Cache::WikiCacheConnection db(path,DB::Connection::OpenMode::Create);
    auto wire=Fixture(WikiFixtures::VendorFixture);
    // Actual captured offer, plus a labelled synthetic wire item-cost mutation.
    // The typed source proofs below are synthetic qualification inputs;
    // the capture itself supplies only names/amounts.
    auto& costs=Fields(wire)["Has item cost"];
    auto item=costs[0];item["Has item value"]["item"]=Json::array({"3"});
    item["Has item currency"]["item"]=Json::array({"Test material"});
    costs.push_back(item);
    auto first=Parse(wire,Vendor,100);
    assert(W::Merge(db,first,100).merged==1);
    assert(W::AssociateCostToken(db,"Coin",Id(E::Currency,1),110,"fixture:qualified-token/coin")==1);
    assert(W::AssociateCostToken(db,"Magnetite Shard",Id(E::Currency,28),110,"fixture:qualified-token/shard")==1);
    assert(W::AssociateCostToken(db,"Test material",Id(E::Item,28),110,"fixture:qualified-token/item")==1);
    assert(!W::AssociateCostToken(db,"Test material",Id(E::Currency,28),111,"fixture:conflict"));
    auto next=wire;
    Fields(next)["Has vendor section"]=Json::array({"Other section"});
    assert(W::Merge(db,Parse(next,Vendor,120),120).merged==1);
    AlterEgo::Cache::WikiCacheConnection local(imported,DB::Connection::OpenMode::Create);
    W::MergePortable(local,db,130);
    const auto rows=W::ByEndpoint(local,K::Vendor,false,Id(E::Item,86151));
    assert(rows.size()==2&&W::ByCost(local,Id(E::Currency,28)).size()==2&&W::ByCost(local,Id(E::Item,28)).size()==2);
    for(const auto& row:rows){
        assert(Cost(row,"Coin").mappedAt==110&&Cost(row,"Test material").mappedAt==110);
        auto offer=A::PurchaseFromMethod(A::WikiMethod(row),86151,A::PurchaseSource::Vendor,true,
            [](const A::Target& t,std::optional<int64_t> required){
                return A::CompareStock(t.identity.type==E::Item?3:t.identity.id==1?150000:250,required,true);
            });
        assert(offer.affordable==A::Decision::Yes&&offer.gold==150000&&!offer.goldOnly);
        A::PurchaseFilters f;f.resources={"item:28"};assert(A::MatchesOffer(offer,2,15,f));
    }
    auto third=wire;
    Fields(third)["Has vendor section"]=Json::array({"Independent older local section"});
    {
        AlterEgo::Cache::WikiCacheConnection older(imported+".older",DB::Connection::OpenMode::Create);
        assert(W::Merge(older,Parse(third,Vendor,90),90).merged==1);
        assert(!Cost(One(older,K::Vendor,false,Id(E::Item,86151)),"Coin").mapped);
        W::MergePortable(older,db,130);
        const auto hydrated=W::ByEndpoint(older,K::Vendor,false,Id(E::Item,86151));
        assert(hydrated.size()==3);
        const auto found=std::find_if(hydrated.begin(),hydrated.end(),[](const auto& r){return r.observed==90;});
        assert(found!=hydrated.end()&&Cost(*found,"Coin").mappedAt==110&&Cost(*found,"Coin").observed==90);
    }
    {
        AlterEgo::Cache::WikiCacheConnection conflict(imported+".conflict",DB::Connection::OpenMode::Create);
        assert(W::Merge(conflict,Parse(third,Vendor,90),90).merged==1);
        const auto prior=One(conflict,K::Vendor,false,Id(E::Item,86151));
        assert(W::AssociateCost(conflict,prior.rowId,"Coin",Id(E::Item,1),95,"fixture:independent-context-conflict"));
        W::MergePortable(conflict,db,130);
        assert(W::ByCost(conflict,Id(E::Currency,1)).empty()&&W::ByCost(conflict,Id(E::Item,1)).size()==1);
        const auto projected=W::ByCostReference(conflict,"Coin");
        assert(projected.size()==3&&std::count_if(projected.begin(),projected.end(),[](const auto& r){return Cost(r,"Coin").mapped.has_value();})==1);
        assert(conflict.Scalar("SELECT count(*) FROM wiki_relationship_cost WHERE reference='Coin' AND mapped_id IS NOT NULL")==3);
        bool truncated=false;
        const auto shopping=W::QualifiedVendorOffers(conflict,10,truncated);
        assert(!truncated&&shopping.size()==3);
        for(const auto& row:shopping)if(row.observed!=90){
            const auto offer=A::PurchaseFromMethod(A::WikiMethod(row),86151,A::PurchaseSource::Vendor,true,
                [](const A::Target&,std::optional<int64_t> required){return A::CompareStock(500000,required,true);});
            assert(offer.affordable==A::Decision::Unknown);
        }
    }
}
// Reconstructed exact current rows from the owner's retained 500-offer
// response (Acolyte of Balance Dexx #vendor14..18). Real typed source
// item IDs, not synthetic mapped cost IDs. Regression clocks are synthetic.
void LocalContextualCosts(const std::string& path,const std::string& imported){
    namespace A=AlterEgo::Acquisition;
    AlterEgo::Cache::WikiCacheConnection db(path,DB::Connection::OpenMode::Create);
    DB::Connection anet(":memory:",DB::Connection::OpenMode::Create);
    DB::Migrate(anet,AlterEgo::Cache::kPublicApplicationId,AlterEgo::Cache::kPublicSchemaVersion,AlterEgo::Cache::CreatePublicCacheSchema);
    struct CapturedRow {const char* item;uint32_t id;unsigned ordinal;std::vector<std::pair<std::string,int>> costs;};
    const std::vector<CapturedRow> evidence={
        {"Chromatic Sap",106385,14,{{"Aether-Rich Sap",5}}},
        {"Raw Enchanting Stone",105686,15,{{"Antiquated Ducat",5}}},
        {"Shadowstone Fragment",109459,16,{{"Chromatic Sap",10}}},
        {"Shadowstone Research Data",110156,17,{{"Raw Enchanting Stone",20}}},
        {"Shining Ward Weapon Shard",110192,18,{{"Chromatic Sap",20},{"Raw Enchanting Stone",40},{"Shadowstone Fragment",5},{"Shadowstone Research Data",5}}}
    };
    auto name=anet.Prepare("INSERT INTO reference_items(id,name,type,complete,verified_at) VALUES(?,?,'Trophy',1,90000000)");
    auto wire=[&](const CapturedRow& e){
        auto j=Fixture(WikiFixtures::VendorFixture);auto row=Row(j);
        auto& f=row["printouts"];
        const auto key="Acolyte of Balance Dexx#vendor"+std::to_string(e.ordinal);
        row["fulltext"]=key;f["Sells item"][0]["fulltext"]=e.item;f["Item ID"]=Json::array({e.id});
        f["Has vendor"][0]["fulltext"]="Acolyte of Balance Dexx";
        f["Location"][0]["fulltext"]="Hall of Assemblage";
        auto sample=f["Has item cost"][0];f["Has item cost"]=Json::array();
        for(const auto& [ref,n]:e.costs){
            sample["Has item currency"]["item"]=Json::array({ref});
            sample["Has item value"]["item"]=Json::array({std::to_string(n)});
            f["Has item cost"].push_back(sample);
        }
        Results(j)=Json::object();Results(j)[key]=row;return j;
    };
    for(const auto& row:evidence){
        name.Bind(1,row.id);name.Bind(2,std::string(row.item));name.Execute();name.Reset();
        const W::Scope scope{D::Vendors,R::SoldItem,row.item,0};
        auto j=wire(row);assert(W::Merge(db,Parse(j,scope,100),100).merged==1);
    }
    anet.Exec("INSERT INTO native_currencies(id,name,description,sort_order,icon_known) VALUES(1,'Coin','',101,1),(28,'Magnetite Shard','',312,1)");
    anet.Exec("INSERT INTO reference_record_watermarks VALUES('native_currencies',1,80000000),('native_currencies',28,80000000)");
    anet.Exec("INSERT INTO reference_items(id,name,type,complete,verified_at) VALUES(77378,'Magnetite Shard','Consumable',1,90000000)");
    assert(W::Merge(db,Parse(Fixture(WikiFixtures::VendorFixture),Vendor,100),100).merged==1);
    // Independent same-vendor typed evidence, not pre-mapped cost proof.
    const auto target=Id(E::Item,110192);
    auto rows=W::ByEndpoint(db,K::Vendor,false,target);
    auto proofs=W::CorroborateLocalCosts(anet,W::GatherLocalCostCandidates(db,rows,512));
    assert(proofs.size()==4&&W::PersistLocalCosts(db,proofs)==4);
    rows=W::ByEndpoint(db,K::Vendor,false,target);
    for(const auto& cost:rows.front().costs)assert(cost.mapped&&cost.mappedAt==90&&cost.observed==100);
    auto offer=A::PurchaseFromMethod(A::WikiMethod(rows.front()),110192,A::PurchaseSource::Vendor,true,
        [](const A::Target&,std::optional<int64_t> required){return A::CompareStock(1000,required,true);});
    assert(offer.affordable==A::Decision::Yes);
    auto pilot=W::CorroborateLocalCosts(anet,W::GatherLocalCostCandidates(db,
        W::ByEndpoint(db,K::Vendor,false,Id(E::Item,86151)),512));
    assert(pilot.size()==1&&pilot.front().identity.id==1&&pilot.front().observed==80);
    assert(W::PersistLocalCosts(db,pilot)==1);
    assert(!Cost(One(db,K::Vendor,false,Id(E::Item,86151)),"Magnetite Shard").mapped);
    // A synthetic collision veto: no item/currency preference.
    anet.Exec("INSERT INTO native_currencies(id,name,description,sort_order,icon_known) VALUES(999,'Raw Enchanting Stone','',1,1)");
    auto another=W::ByEndpoint(db,K::Vendor,false,Id(E::Item,110156));
    assert(W::CorroborateLocalCosts(anet,W::GatherLocalCostCandidates(db,another,512)).empty());
    // Seed import preserves inferred contextual proof and original age.
    AlterEgo::Cache::WikiCacheConnection local(imported,DB::Connection::OpenMode::Create);
    W::MergePortable(local,db,120);
    assert(Cost(One(local,K::Vendor,false,target),"Shadowstone Research Data").mappedAt==90);
    auto ambiguous=wire(evidence[3]);Fields(ambiguous)["Item ID"]=Json::array({110156,99999});
    const W::Scope scope{D::Vendors,R::SoldItem,"Shadowstone Research Data",0};
    assert(W::Merge(local,Parse(ambiguous,scope,130),130).merged==1);
    const auto conflict=One(local,K::Vendor,false,target);
    assert(!Cost(conflict,"Shadowstone Research Data").mapped&&Cost(conflict,"Shadowstone Research Data").amount==5);
    assert(Cost(conflict,"Chromatic Sap").mapped&&W::ByCost(local,Id(E::Item,110156)).empty());
    assert(local.Scalar("SELECT count(*) FROM wiki_relationship_cost WHERE reference='Shadowstone Research Data' AND mapped_id=110156")==1);
}
// Regression clocks are synthetic; the Gold/Coin denomination evidence
// comes from the captured vendor-template and matched Dexx render.
void MonetaryCostUnits(const std::string& path,const std::string& imported){
    namespace A=AlterEgo::Acquisition;
    const auto coin=Id(E::Currency,1);
    auto observation=Parse(Fixture(WikiFixtures::VendorFixture),Vendor,100);
    auto& offer=observation.relationships.front();
    offer.costs.erase(std::remove_if(offer.costs.begin(),offer.costs.end(),[](const auto& c){
        return c.reference!="Coin";
    }),offer.costs.end());
    auto gold=offer.costs.front();gold.reference="Gold";gold.amount=3;
    auto silver=gold;silver.reference="Silver";silver.amount=25;
    offer.costs.push_back(gold);offer.costs.push_back(silver);
    {
        AlterEgo::Cache::WikiCacheConnection db(path,DB::Connection::OpenMode::Create);
        assert(W::Merge(db,observation,100).merged==1);
        const auto row=One(db,K::Vendor,false,Id(E::Item,86151));
        assert(!W::AssociateCost(db,row.rowId,"Gold",coin,110,"wrong raw unit"));
        assert(W::AssociateCost(db,row.rowId,"Coin",coin,110,"fixture:Coin",1));
        assert(W::AssociateCost(db,row.rowId,"Gold",coin,110,"fixture:Gold",10000));
        assert(W::AssociateCostToken(db,"Silver",coin,110,"fixture:Silver",100)==1);
        const auto after=One(db,K::Vendor,false,Id(E::Item,86151));
        assert(Cost(after,"Gold").amount==3&&Cost(after,"Gold").observed==100&&
            Cost(after,"Gold").unitMultiplier==10000&&Cost(after,"Gold").mappedAt==110);
        const auto method=A::WikiMethod(after);
        auto purchase=A::PurchaseFromMethod(method,86151,A::PurchaseSource::Vendor,true,
            [](const A::Target&,std::optional<int64_t> required){return A::CompareStock(182499,required,true);});
        assert(purchase.gold==182500&&purchase.affordable==A::Decision::No);
        assert(A::CombineResources(method.components).front().quantity==182500);
        assert(W::ByCost(db,coin).size()==1);
        auto overflow=Cost(after,"Gold");overflow.amount=INT64_MAX;
        assert(!W::CanonicalCostAmount(overflow));
        AlterEgo::Cache::WikiCacheConnection local(imported,DB::Connection::OpenMode::Create);
        W::MergePortable(local,db,120);
        auto importedRow=One(local,K::Vendor,false,Id(E::Item,86151));
        assert(Cost(importedRow,"Gold").amount==3&&W::CanonicalCostAmount(Cost(importedRow,"Gold"))==30000);
        assert(Cost(importedRow,"Silver").unitMultiplier==100);
        assert(Cost(importedRow,"Gold").observed==100&&Cost(importedRow,"Gold").mappedAt==110);
    }
    // The prior exact layout can contain legacy mappings that lacked unit
    // information. They are retained as raw evidence but never priced.
    {
        AlterEgo::Cache::WikiCacheConnection db(path,DB::Connection::OpenMode::Existing);
        db.Exec("DROP TABLE wiki_relationship_restriction;DROP TABLE wiki_relationship_wallet_resource;DROP TABLE wiki_relationship_wallet_attempt;");
        db.Exec("ALTER TABLE wiki_relationship_cost DROP COLUMN unit_multiplier");
    }
    {
        AlterEgo::Cache::WikiCacheConnection db(path,DB::Connection::OpenMode::ReadOnly);
        assert(!W::HasAmountSchema(db));
        const auto old=One(db,K::Vendor,false,Id(E::Item,86151));
        assert(!Cost(old,"Gold").mapped&&Cost(old,"Gold").amount==3);
    }
    {
        AlterEgo::Cache::WikiCacheConnection db(path,DB::Connection::OpenMode::Existing);
        assert(W::HasAmountSchema(db));
        auto old=One(db,K::Vendor,false,Id(E::Item,86151));
        assert(!Cost(old,"Gold").mapped&&Cost(old,"Gold").observed==100);
        assert(W::AssociateCost(db,old.rowId,"Gold",coin,130,"fixture:reviewed Gold",10000));
        assert(W::CanonicalCostAmount(Cost(One(db,K::Vendor,false,Id(E::Item,86151)),"Gold"))==30000);
    }
}
// Reduced literal structures from the owner Currency and vendor-template
// evidence. Source observation clocks and additional mixed rows are synthetic.
void AutomatedWalletRestrictions(const std::string& path,const std::string& imported){
    namespace A=AlterEgo::Acquisition;
    AlterEgo::Cache::WikiCacheConnection db(path,DB::Connection::OpenMode::Create);
    DB::Connection anet(":memory:",DB::Connection::OpenMode::Create);
    DB::Migrate(anet,AlterEgo::Cache::kPublicApplicationId,AlterEgo::Cache::kPublicSchemaVersion,AlterEgo::Cache::CreatePublicCacheSchema);
    const std::string source=
        "== Wallet currencies ==\n=== General ===\n"
        "* {{token|Research Note}} [[Research Note]] — Wallet.\n"
        "* {{token|ms}} [[Magnetite Shard]]s — Wallet.\n"
        "* {{token|tc}} [[Trade Contract]]s — Wallet.\n"
        "* {{token|gc}} [[Guild Commendation]]s — Wallet.\n"
        "* [[Tale of Dungeon Delving|Tales of Dungeon Delving]] — Wallet.\n"
        "* [[File:Cache Key.png|link=Cache Key|20px]] [[Cache Key]]s — Wallet.\n"
        "== Character-based currencies == \n* [[Hero point]]s — Character.\n"
        "== Tokens ==\n* [[Chak Egg]]s — Inventory.\n";
    const Json classes={{"query",{{"pages",Json::array({
        {{"title","Currency"},{"pageid",11880},{"ns",0},{"revisions",Json::array({
            {{"revid",3180010},{"slots",{{"main",{{"content",source}}}}}}
        })}}
    })}}}};
    auto facts=W::ParseWalletResources(classes.dump(),85);
    assert(std::any_of(facts.begin(),facts.end(),[](const auto& f){
        return f.reference=="Trade Contracts"&&f.canonical=="Trade Contract"&&f.revision==3180010;
    }));
    assert(std::none_of(facts.begin(),facts.end(),[](const auto& f){return f.reference=="Chak Egg"||f.reference=="Hero point"||f.reference=="File:Cache Key.png";}));
    {DB::Transaction tx(db);assert(W::MergeWalletResources(db,facts,85)==facts.size());tx.Commit();}
    assert(W::ReadWalletAge(db).qualified==85);
    anet.Exec("INSERT INTO native_currencies(id,name,description,sort_order,icon_known) VALUES"
        "(1,'Coin','',1,1),(28,'Magnetite Shard','',2,1),(34,'Trade Contract','',3,1),(61,'Research Note','',4,1),(16,'Guild Commendation','',5,1),(69,'Tales of Dungeon Delving','',6,1)");
    anet.Exec("INSERT INTO reference_record_watermarks VALUES('native_currencies',1,80000000),('native_currencies',28,80000000),('native_currencies',34,80000000),('native_currencies',61,80000000),('native_currencies',16,80000000),('native_currencies',69,80000000)");
    anet.Exec(R"SQL(INSERT INTO reference_items(id,name,type,complete,verified_at,details,description) VALUES
        (77378,'Magnetite Shard','Consumable',1,90000000,'{"type":"Currency"}',''),
        (96052,'Research Note','Consumable',1,90000000,'{"type":"Generic"}','Double-click to add 1 research note to your wallet.'),
        (39695,'Guild Commendation','Consumable',1,90000000,'{"type":"Generic"}','Trade this item for rewards.'))SQL");
    auto wire=Fixture(WikiFixtures::VendorFixture);
    auto& costs=Fields(wire)["Has item cost"];
    for(const auto& [ref,amount]:std::vector<std::pair<std::string,int>>{{"Gold",3},{"Trade Contracts",4},{"Research Note",10},{"Guild Commendation",2},{"Unknown token",5},{"Tale of Dungeon Delving",300}}){
        auto c=costs.front();
        c["Has item currency"]["item"]=Json::array({ref});c["Has item value"]["item"]=Json::array({std::to_string(amount)});
        costs.push_back(std::move(c));
    }
    const auto descriptor=[&](const char* label,const char* key,const char* type,Json value){
        wire["query"]["printrequests"].push_back({{"label",label},{"key",key},{"typeid",type},{"mode",1}});
        Fields(wire)[label]=Json::array({value});
    };
    descriptor("Has requirement","Has_requirement","_wpg",{{"fulltext","Example achievement"},{"namespace",0},{"exists",1}});
    descriptor("Has daily purchase cap","Has_daily_purchase_cap","_num",4);
    descriptor("Has character purchase cap","Has_character_purchase_cap","_txt","1");
    descriptor("Has weekly purchase cap","Has_weekly_purchase_cap","_num",-1);
    descriptor("Has seasonal purchase cap","Wrong_key","_num",12);
    descriptor("Has total purchase cap","Has_total_purchase_cap","_num",2);
    const auto parsed=Parse(wire,Vendor,100);
    assert(parsed.relationships.size()==1&&Fact(parsed.relationships.front(),F::DailyCap)->value=="4"&&
        Fact(parsed.relationships.front(),F::RequirementPage)->value=="Example achievement"&&
        Fact(parsed.relationships.front(),F::CharacterCap)->value=="1"&&
        !Fact(parsed.relationships.front(),F::WeeklyCap)&&!Fact(parsed.relationships.front(),F::SeasonalCap));
    assert(W::Merge(db,parsed,100).merged==1);
    const auto target=Id(E::Item,86151);
    auto proofs=W::CorroborateLocalCosts(anet,W::GatherLocalCostCandidates(db,W::ByEndpoint(db,K::Vendor,false,target),512));
    anet.Exec("INSERT INTO native_currencies(id,name,description,sort_order,icon_known) VALUES(999,'Tale of Dungeon Delving','',7,1)");
    anet.Exec("INSERT INTO reference_record_watermarks VALUES('native_currencies',999,80000000)");
    auto ambiguous=W::CorroborateLocalCosts(anet,W::GatherLocalCostCandidates(db,W::ByEndpoint(db,K::Vendor,false,target),512));
    assert(ambiguous.size()==5&&std::none_of(ambiguous.begin(),ambiguous.end(),[](const auto& c){return c.reference=="Tale of Dungeon Delving";}));
    anet.Exec("DELETE FROM reference_record_watermarks WHERE dataset='native_currencies' AND id=999");
    anet.Exec("DELETE FROM native_currencies WHERE id=999");
    assert(proofs.size()==6&&W::PersistLocalCosts(db,proofs)==6);
    const auto row=One(db,K::Vendor,false,target);
    assert(Cost(row,"Magnetite Shard").mapped->id==28&&Cost(row,"Trade Contracts").mapped->id==34&&
        Cost(row,"Research Note").mapped->id==61&&W::CanonicalCostAmount(Cost(row,"Gold"))==30000);
    assert(Cost(row,"Tale of Dungeon Delving").mapped->id==69&&Cost(row,"Tale of Dungeon Delving").mappedAt==80);
    assert(!Cost(row,"Guild Commendation").mapped&&!Cost(row,"Unknown token").mapped&&Cost(row,"Research Note").mappedAt==80);
    auto offer=A::PurchaseFromMethod(A::WikiMethod(row),86151,A::PurchaseSource::Vendor,true,
        [](const A::Target&,std::optional<int64_t> required){return A::CompareStock(1000000,required,true);});
    assert(offer.affordable==A::Decision::Unknown&&offer.requirements==A::Decision::Unknown);
    assert(offer.detail.find("Daily purchase limit: 4")!=std::string::npos&&offer.detail.find("Requires: Example achievement")!=std::string::npos);
    auto partial=wire;Fields(partial).erase("Has daily purchase cap");Fields(partial).erase("Has requirement");
    W::Merge(db,Parse(partial,Vendor,110),110);
    const auto retained=One(db,K::Vendor,false,target);
    assert(Fact(retained,F::DailyCap)->observed==100&&Fact(retained,F::RequirementPage)->observed==100);
    AlterEgo::Cache::WikiCacheConnection local(imported,DB::Connection::OpenMode::Create);
    W::MergePortable(local,db,120);
    const auto copied=One(local,K::Vendor,false,target);
    assert(Cost(copied,"Trade Contracts").mapped->id==34&&Fact(copied,F::DailyCap)->observed==100&&W::ReadWalletAge(local).qualified==85);
    {DB::Transaction tx(local);W::MergeWalletResources(local,{{"Trade Contracts","Different resource",130,3180011}},130);tx.Commit();}
    const auto conflict=One(local,K::Vendor,false,target);
    assert(!Cost(conflict,"Trade Contracts").mapped&&Cost(conflict,"Trade Contracts").amount==4&&Cost(conflict,"Research Note").mapped);
    {DB::Transaction tx(local);W::MergeWalletResources(local,{{"Tales of Dungeon Delving","Different resource",130,3180011}},130);tx.Commit();}
    assert(!Cost(One(local,K::Vendor,false,target),"Tale of Dungeon Delving").mapped);
    assert(local.Scalar("PRAGMA user_version")==1);
}
void ShoppingRelevantBudget(const std::string& path){
    AlterEgo::Cache::WikiCacheConnection db(path,DB::Connection::OpenMode::Create);
    W::Merge(db,Parse(Fixture(WikiFixtures::VendorFixture),Vendor,100),100);
    // Synthetic unrelated rows ahead of the single relevant item. These
    // are query-only fixtures, not valid seed import observations.
    db.Exec(R"SQL(INSERT INTO wiki_relationship SELECT 20000,kind,source_key,subject_type,subject_page,subject_id,subject_association,subject_at,subject_source,
        object_type,object_page,object_id,object_association,object_at,object_source,observed,0,source_context FROM wiki_relationship WHERE id=1;
        UPDATE wiki_relationship SET object_id=90000001 WHERE id=1;
        WITH RECURSIVE seq(n) AS (SELECT 2 UNION ALL SELECT n+1 FROM seq WHERE n<16385)
        INSERT INTO wiki_relationship SELECT n,kind,source_key,subject_type,subject_page,subject_id,subject_association,subject_at,subject_source,
        object_type,object_page,90000000+n,object_association,object_at,object_source,observed,0,source_context
        FROM seq CROSS JOIN wiki_relationship WHERE id=20000)SQL");
    bool truncated=false;
    const auto rows=W::QualifiedVendorOffers(db,std::set<uint32_t>{86151},16384,truncated);
    assert(!truncated&&rows.size()==1&&rows.front().object.id==86151);
    auto plan=db.Prepare("EXPLAIN QUERY PLAN SELECT id FROM wiki_relationship WHERE kind=0 AND object_type=0 AND object_id IN (86151,123) AND EXISTS(SELECT 1 FROM wiki_relationship_fact f WHERE f.relationship=wiki_relationship.id AND f.field IN (1,2) AND f.value='Historical')=0 ORDER BY object_id,id");
    bool indexed=false;while(plan.Step()){std::cout<<"shopping relevance plan: "<<plan.Text(3)<<"\n";indexed|=plan.Text(3).find("wiki_relationship_object_id")!=std::string::npos;}
    assert(indexed);
    // Same ordered host scan can reach beyond the old global offer bound.
    int64_t after=0;size_t count=0;bool more=false;
    do{
        auto page=W::VendorQualificationPage(db,after,256,more);
        if(page.empty())break;
        assert(page.front().rowId>after&&page.size()<=256);
        after=page.back().rowId;count+=page.size();
    }while(more);
    assert(count==16386&&after==20000);
    // All early rows now match the item but are historical. A nonhistorical
    // quote must survive a small comparison budget; history stays available.
    db.Exec(R"SQL(UPDATE wiki_relationship SET object_id=86151 WHERE id<20000;
        INSERT INTO wiki_relationship_fact(relationship,field,value,observed,source_key)
        SELECT id,2,'Historical',100,'fixture' FROM wiki_relationship WHERE id<20000
        ON CONFLICT(relationship,field) DO UPDATE SET value='Historical')SQL");
    const auto preferred=W::QualifiedVendorOffers(db,std::set<uint32_t>{86151},2,truncated);
    assert(truncated&&preferred.size()==2&&preferred.front().rowId==20000&&
        W::ReadAvailability(preferred.back(),F::Availability)==W::Availability::Historical);
}
void HostCostBudget(const std::string& path){
    AlterEgo::Cache::WikiCacheConnection db(path,DB::Connection::OpenMode::Create);
    W::Merge(db,Parse(Fixture(WikiFixtures::VendorFixture),Vendor,100),100);
    auto row=One(db,K::Vendor,false,Id(E::Item,86151));
    const auto coin=Cost(row,"Coin");
    auto unresolved=coin;unresolved.reference="Unknown test token";
    row.costs.assign(8192,unresolved);row.costs.push_back(coin);
    W::LocalCostScan scan;
    const std::vector<W::Relationship> rows{row};
    const auto first=W::GatherLocalCostCandidates(db,rows,8192,{},&scan);
    assert(first.empty()&&scan.examined==8192&&scan.skipped==0&&scan.deferred==1);
    const auto interrupted=scan;
    auto resumed=interrupted;
    const auto second=W::GatherLocalCostCandidates(db,rows,8192,{},&resumed);
    assert(second.size()==1&&second.front().reference=="Coin"&&second.front().observed==100);
    assert(resumed.examined==1&&resumed.deferred==0);
    const auto replay=W::GatherLocalCostCandidates(db,rows,8192,{},&scan);
    assert(replay.size()==1&&replay.front().observed==second.front().observed);
    W::LocalCostScan skipped;
    row.costs={coin};row.costs.front().mapped=Id(E::Currency,1);
    assert(W::GatherLocalCostCandidates(db,{row},8192,{},&skipped).empty());
    assert(skipped.examined==0&&skipped.skipped==1&&skipped.deferred==0);
}
void ShoppingLifecycle(){
    namespace A=AlterEgo::Acquisition;
    A::SelectedDemand demand;
    size_t queued=0,requests=0;
    const auto dispatch=[&]{auto work=demand.Take();if(work)++queued;return work;};
    const auto transport=[&](uint64_t token){if(demand.Allows(token))++requests;};
    demand.BeginFrame();demand.Observe(A::Surface::Skins);demand.Queue(false);
    auto active=dispatch();assert(active&&queued==1);
    transport(active->token);assert(requests==1);
    // An active selection has a deferred manual job; transition before
    // subsequent transport. Both pending admission and the active token die.
    demand.Manual(true);assert(demand.pending);
    demand.BeginFrame();demand.Observe(A::Surface::Shopping);
    assert(!demand.pending&&!demand.Allows(active->token));
    queued=requests=0;
    for(bool missing:{true,false}){
        (void)missing; // neither source age nor absence is a demand input
        for(int interaction=0;interaction<100;++interaction){
            demand.BeginFrame();demand.Observe(A::Surface::Shopping);
            demand.Queue(false);demand.Manual(false);
            assert(!dispatch());transport(active->token);demand.EndFrame();
        }
        demand.BeginFrame();demand.EndFrame(); // close
    }
    assert(!queued&&!requests);
    demand.BeginFrame();demand.Observe(A::Surface::Inventory);demand.Queue(true);
    auto next=dispatch();assert(next&&next->manual);transport(next->token);
    assert(queued==1&&requests==1);
}
void ShoppingNoDemandAndBenchmark(){
    namespace A=AlterEgo::Acquisition;
    using Clock=std::chrono::steady_clock;
    constexpr size_t count=10000;
    size_t queued=0,requests=0;
    const auto demand=[&](A::Surface surface){
        return A::AdmitSelectedWiki(surface,[&]{++queued;++requests;});
    };
    auto cost=A::Numeric(E::Currency,1,"Coin");
    auto karma=A::Numeric(E::Currency,2,"Karma");
    A::MethodEvidence method;method.method=A::Method::Market;method.outputQuantity=1;method.componentsComplete=true;
    method.availability=A::Availability::Current;
    const auto evidence=[](const A::Target&,std::optional<int64_t> required){return A::CompareStock(500000,required,true);};
    struct Legacy {uint32_t skin;int tp,vendor;bool stock;};
    std::vector<Legacy> old;old.reserve(count);
    const auto openOld=Clock::now();
    for(uint32_t i=1;i<=count;++i)old.push_back({i,10000+int(i%100)*100, i%3?0:12000,i%31==0});
    const auto oldOpened=Clock::now();
    struct Group {uint32_t skin;std::vector<A::PurchaseOffer> offers;};
    std::vector<Group> current;current.reserve(count);
    const auto openNew=Clock::now();
    for(const auto& row:old){
        Group group{row.skin,{}};
        method.key="market";method.label="Trading Post";method.components={A::Required("coin",cost,row.tp)};
        group.offers.push_back(A::PurchaseFromMethod(method,row.skin,A::PurchaseSource::TradingPost,true,evidence));
        if(row.vendor){
            method.key="vendor";method.label="Cultural vendor";method.components={A::Required("coin",cost,row.vendor)};
            group.offers.push_back(A::PurchaseFromMethod(method,row.skin,A::PurchaseSource::Vendor,true,evidence));
        }
        if(row.stock)group.offers.push_back(A::StockOffer({row.skin,1}));
        // Market data remains the exception; only Wiki admission is fenced.
        // No cached vendor evidence means no acquisition demand.
        assert(!demand(A::Surface::Shopping));
        current.push_back(std::move(group));
    }
    const auto newOpened=Clock::now();
    std::vector<std::pair<uint32_t,int64_t>> legacyVisible;
    auto oldFilter=[&](int maximum){
        legacyVisible.clear();
        for(const auto& row:old){
            int64_t price=row.stock?0:row.vendor>0?std::min(row.tp,row.vendor):row.tp;
            if(price<=maximum)legacyVisible.emplace_back(row.skin,price);
        }
        std::sort(legacyVisible.begin(),legacyVisible.end());
    };
    std::vector<std::pair<uint32_t,int64_t>> currentVisible;
    auto newFilter=[&](int gold){
        currentVisible.clear();
        for(const auto& group:current){
            auto matching=A::GroupOffers(group.offers,0,gold,{},[](size_t){return true;});
            if(!matching.indices.empty()&&matching.counted)
                currentVisible.emplace_back(group.skin,*group.offers[matching.representative].gold);
        }
        std::sort(currentVisible.begin(),currentVisible.end());
    };
    const auto oldFilterStart=Clock::now();oldFilter(20000);const auto oldFiltered=Clock::now();
    const auto newFilterStart=Clock::now();newFilter(2);const auto newFiltered=Clock::now();
    assert(legacyVisible==currentVisible);
    const auto originalTotals=legacyVisible;
    // All seeded vendor offers stale, with mixed costs. Opening, filtering,
    // sorting, affordability and manual reload use only local evidence.
    const auto staleStart=Clock::now();
    for(auto& group:current)if(group.skin%5==0){
        method.key="cached";method.label="Wiki vendor";method.method=A::Method::Vendor;
        method.components={A::Required("coin",cost,3000),A::Required("karma",karma,100)};
        auto offer=A::PurchaseFromMethod(method,group.skin,A::PurchaseSource::Vendor,false,evidence);
        assert(offer.affordable==A::Decision::Unknown);
        group.offers.push_back(std::move(offer));
        assert(!demand(A::Surface::Shopping));
    }
    const auto staleEnd=Clock::now();
    newFilter(2);assert(currentVisible==originalTotals);
    A::PurchaseFilters resources;resources.resources={"currency:2"};
    size_t matches=0;
    for(const auto& group:current){
        const auto selected=A::GroupOffers(group.offers,2,1,resources,[](size_t){return true;});
        if(!selected.indices.empty())++matches;
    }
    assert(matches==count/5);
    // Model opening and repeated filter/search/scroll/sort/manual events:
    // the actual selected-demand admission callback must never be reached.
    for(unsigned action=0;action<1000;++action)assert(!demand(A::Surface::Shopping));
    assert(queued==0&&requests==0);
    assert(demand(A::Surface::Skins)&&queued==1&&requests==1);
    size_t bytesOld=old.capacity()*sizeof(Legacy)+legacyVisible.capacity()*sizeof(legacyVisible[0]);
    size_t bytesNew=current.capacity()*sizeof(Group)+currentVisible.capacity()*sizeof(currentVisible[0]);
    for(const auto& group:current){
        bytesNew+=group.offers.capacity()*sizeof(A::PurchaseOffer);
        for(const auto& offer:group.offers)bytesNew+=offer.costs.capacity()*sizeof(A::PurchaseCost);
    }
    volatile int64_t sink=0;
    const auto frameOld=Clock::now();
    for(int i=0;i<200;++i){int64_t total=0;for(const auto& row:legacyVisible)total+=row.second;sink=total;}
    const auto oldFrameEnd=Clock::now();
    int64_t total=0;for(const auto& row:currentVisible)total+=row.second;
    const auto frameNew=Clock::now();
    for(int i=0;i<200;++i)sink=total;
    const auto newFrameEnd=Clock::now();
    (void)sink;
    auto us=[](auto duration){return std::chrono::duration_cast<std::chrono::microseconds>(duration).count();};
    std::cout<<"wiki_reference: shopping_fixture: skins="<<count<<" stale_offers="<<count/5<<" wiki_requests=0 wiki_queued=0"
        <<" legacy_open_us="<<us(oldOpened-openOld)<<" projection_open_us="<<us(newOpened-openNew)
        <<" stale_projection_us="<<us(staleEnd-staleStart)<<" legacy_filter_us="<<us(oldFiltered-oldFilterStart)
        <<" grouped_filter_us="<<us(newFiltered-newFilterStart)<<" legacy_200_totals_us="<<us(oldFrameEnd-frameOld)
        <<" cached_200_totals_us="<<us(newFrameEnd-frameNew)<<" legacy_vector_bytes="<<bytesOld
        <<" projection_vector_bytes="<<bytesNew<<"\n";
}
int case_wiki_reference(int,char**){
    {
        using namespace AlterEgo;
        namespace R=WikiReferenceStartup;
        auto& workers=Background::Workers();
        assert(workers.Open());
        TestSupport::ScratchDirectory tmp;
        const auto root=tmp.dir.u8string();
        const auto path=Storage::Paths(root).WikiCache();
        auto& owner=Cache::WikiCacheOwner();
        assert(owner.Close());
        assert(owner.Reserve());
        AutoRefreshPolicy::SetMask(AutoRefreshPolicy::AllMask);
        AutoRefreshPolicy::SetEnabled(true);AutoRefreshPolicy::SetAccountAvailable(true);
        auto fallback=[&]{
            assert(!WikiEvents::Get()->timers.empty());
            assert(WikiEvents::Get()->embedded);
            assert(!VaultObjectiveFacts::Get()->empty());
            assert(WikiRotations::Get()->raid.names==WikiRotations::Embedded().raid.names);
            assert(WikiRotations::Get()->fractals.scales==WikiRotations::Embedded().fractals.scales);
            assert(!R::RetrievalAllowed(false)&&!R::RetrievalAllowed(true));
        };
        // Missing file and reserved owner: fallback may not create the DB.
        assert(!R::Restore(root,false));fallback();
        assert(!std::filesystem::exists(path));
        // Actual registration rejection and independent qualified recovery.
        assert(!owner.Start({}));assert(!R::Restore(root,false));fallback();
        assert(owner.Start(path));
        Cache::Wiki::WithDb(root,[](auto& db){db.RequireIdle();});
        assert(R::Restore(root,true));assert(R::RetrievalAllowed(true));
        AutoRefreshPolicy::SetAccountAvailable(false);
        assert(!R::RetrievalAllowed(false)&&R::RetrievalAllowed(true));
        AutoRefreshPolicy::SetAccountAvailable(true);
        assert(owner.Close());
        // Deliberately incompatible existing file, retained without writes.
        std::filesystem::remove(path);
        {DB::Connection db(path.u8string(),DB::Connection::OpenMode::Create);
         db.Exec("PRAGMA application_id=12345");db.Exec("PRAGMA user_version=99");}
        assert(owner.Start(path));
        bool qualified=true;
        try{Cache::Wiki::WithDb(root,[](auto& db){db.RequireIdle();});}
        catch(const std::runtime_error&){qualified=false;}
        assert(!qualified&&!R::Restore(root,qualified));fallback();
        assert(owner.Close());
        {DB::Connection db(path.u8string(),DB::Connection::OpenMode::Existing);
         assert(db.Scalar("PRAGMA application_id")==12345&&db.Scalar("PRAGMA user_version")==99);}
        std::filesystem::remove(path);
        // A malformed SQLite file remains byte-for-byte intact.
        const std::string bad="not a SQLite database";
        {std::ofstream f(path,std::ios::binary);f<<bad;}
        assert(owner.Start(path));
        qualified=true;
        try{Cache::Wiki::WithDb(root,[](auto& db){db.RequireIdle();});}
        catch(const std::runtime_error&){qualified=false;}
        assert(!qualified&&!R::Restore(root,qualified));fallback();
        assert(owner.Close());
        {std::ifstream f(path,std::ios::binary);assert(std::string(std::istreambuf_iterator<char>(f),{})==bad);}
        std::filesystem::remove(path);
        assert(owner.Start(path));
        Cache::Wiki::WithDb(root,[](auto& db){db.RequireIdle();});
        assert(R::Restore(root,true)&&R::RetrievalAllowed(false));
        // Exercise the exact coordinator publication used by the addon with
        // actual persistent restoration, then a terminal optional failure.
        // In the second scenario the independent artwork lane fails; the
        // Wiki database/embedded reference publication remains usable.
        for(bool wikiQualified:{false,true}){
            Startup::Coordinator coordinator;
            using D=Startup::Domain;using Q=Startup::Readiness;
            assert(coordinator.Start(workers,[&]{
                for(auto domain:{D::Core,D::Personal,D::ArenaNet,D::Achievements,D::Wiki,D::WikiFallback})
                    assert(coordinator.Begin(domain));
                for(auto domain:{D::Core,D::Personal,D::ArenaNet,D::Achievements})
                    assert(coordinator.Publish(domain,Q::Ready));
                assert(R::RestoreAndPublish(coordinator,root,wikiQualified)==wikiQualified);
                assert(coordinator.Publish(D::Wiki,wikiQualified?Q::Ready:Q::Unavailable));
                throw std::runtime_error(wikiQualified?"artwork setup failed":"Wiki owner unavailable");
            }));
            TestSupport::WaitUntil([&]{return coordinator.Current()==Startup::Phase::Failed;});
            assert(!coordinator.CompletionAvailable());
            assert(coordinator.ActivateCore(workers,[]{}));
            assert(coordinator.CompletionAvailable()&&coordinator.Available(D::Personal));
            assert(coordinator.PublicRefreshAvailable(D::ArenaNet));
            assert(coordinator.PublicRefreshAvailable(D::Wiki)==wikiQualified);
            assert(R::RetrievalAllowed(false)==wikiQualified);
            if(!wikiQualified)fallback();
        }
        assert(owner.Close());
        R::Reset();assert(!R::PersistentAvailable());
        workers.RequestStop();
        bool cancelled=false;
        try{R::Restore(root,false);}catch(const Background::Cancelled&){cancelled=true;}
        assert(cancelled&&!R::PersistentAvailable());
        workers.JoinAll();
        AutoRefreshPolicy::SetEnabled(false);AutoRefreshPolicy::SetAccountAvailable(false);
    }

    AcquisitionGraphFixtures();
    ShoppingOfferFixtures();
    ShoppingNoDemandAndBenchmark();
    ShoppingLifecycle();
    {TestSupport::ScratchDirectory temp("host-cost-budget");HostCostBudget(temp.path("wiki.db"));}
    {TestSupport::ScratchDirectory temp("shopping-relevance");ShoppingRelevantBudget(temp.path("wiki.db"));}
    {TestSupport::ScratchDirectory temp("parsed-cost-associations");ParsedCostAssociation(temp.path("source.db"),temp.path("target.db"));}
    {TestSupport::ScratchDirectory temp("contextual-costs");LocalContextualCosts(temp.path("source.db"),temp.path("target.db"));}
    {TestSupport::ScratchDirectory temp("monetary-costs");MonetaryCostUnits(temp.path("source.db"),temp.path("target.db"));}
    {TestSupport::ScratchDirectory temp("automatic-wallet");AutomatedWalletRestrictions(temp.path("source.db"),temp.path("target.db"));}
    {
        namespace C=AlterEgo::WikiConsumers;
        const auto& source=C::Spec(D::VaultReference);
        const std::string raw=R"WIKI(== Daily ==
=== PvE ===
{{Wizard's Vault objective table header
| title = Daily
| game mode = PvE
}}
{{Wizard's Vault objective table row
| name = Defeat 10 Enemies in the [[Castora]] Region
| description = The Castora Region can be accessed with the Visions of Eternity expansion.
| astral acclaim = 10
| id = 276
| notes = a
| notes = b
}}
{{Wizard's Vault objective table row
| name = malformed
| description = missing closing braces
{{Wizard's Vault objective table row
| name = Defeat 10 Enemies in the [[Janthir]] Region
| description = The Janthir Region can be accessed with the Janthir Wilds expansion.
| astral acclaim = 10
| id = 276
}}
|})WIKI";
        Json envelope={{"parse",{{"title",source.title},{"pageid",source.pageId},{"revid",3218121},{"wikitext",{{"*",raw}}}}}};
        auto page=C::ReadPage(envelope.dump(),source);
        auto vault=C::Vault(page,100);
        assert(vault.size()==2&&vault[0].sourceId==276&&vault[1].sourceId==276&&vault[0].title!=vault[1].title);
        auto missingId=page;const auto where=missingId.text.find("| id = 276");
        missingId.text.replace(where,10,"| id = bad");
        const auto unresolved=C::Vault(missingId,101);
        assert(unresolved.size()==2&&unresolved.front().sourceId==0&&unresolved.back().sourceId==276);
        envelope["warnings"]={{"parse","unknown warning"}};
        bool rejected=false;try{C::ReadPage(envelope.dump(),source);}catch(const std::runtime_error&){rejected=true;}assert(rejected);
        auto scales=C::Rotation({"| Aetherblade = 14,45,65,92\n| 14 | 45 | 65 | 92 = Aetherblade\n| Invalid = 1,2,3,4\n",3195627},D::FractalScales,100);
        assert(scales.size()==4);
        TestSupport::ScratchDirectory temp("wiki-consumer-facts");
        AlterEgo::Cache::WikiCacheConnection db(temp.path("consumer.db"),DB::Connection::OpenMode::Create);
        {DB::Transaction tx(db);assert(C::MergeFacts(db,scales,100)==4);
         AlterEgo::VaultObjectiveFacts::Merge(db,vault,Q::Partial,100);C::Mark(db,D::VaultReference,{0,100});tx.Commit();}
        auto later=scales.front();later.observed=200;later.revision=3195628;
        auto conflict=later;conflict.name="Different";
        {DB::Transaction tx(db);assert(C::MergeFacts(db,{later,conflict},200)==0);tx.Commit();}
        const auto old=C::ReadFacts(db,D::FractalScales,200);
        assert(old.size()==4&&old.front().observed==100);
        {DB::Transaction tx(db);assert(C::MergeFacts(db,{later},200)==1);tx.Commit();}
        const auto next=C::ReadFacts(db,D::FractalScales,200);
        assert(next.size()==4&&std::count_if(next.begin(),next.end(),[](const auto& f){return f.observed==200;})==1);
        assert(C::ReadAge(db,D::VaultReference).qualified==0&&C::ReadAge(db,D::VaultReference).attempt==100);
        assert(AlterEgo::VaultObjectiveFacts::Read(db,200).size()==2);
    }

    TestSupport::ScratchDirectory scratch("ae-wiki-reference");
    auto path=scratch.path("wiki.db");
    try{ParsingAndMerge(path);}catch(const std::exception& e){throw std::runtime_error(std::string("ParsingAndMerge: ")+e.what());}
    {AlterEgo::Cache::WikiCacheConnection db(path,DB::Connection::OpenMode::Existing);
     assert(W::ByEndpoint(db,K::Container,true,Id(E::Item,86151)).size()==1);
     assert(One(db,K::Vendor,false,Id(E::Item,86151)).object.observed==501);
     assert(W::ByCost(db,Id(E::Currency,1)).size()==1&&W::ReadAge(db,Vendor).coverage==0);}
    Alternatives(scratch.path("alternatives.db"));
    PartialAlternatives(scratch.path("partial-alternatives.db"),scratch.path("partial-stage.db"));
    CompetingAlternatives(scratch.path("competing-alternatives.db"));
    CrossContextStaged(scratch.path("context-local.db"),scratch.path("context-stage.db"));
    CompleteListEvidence(scratch.path("list-local.db"),scratch.path("list-stage.db"));
    DungeonOfferRestrictions(scratch.path("dungeon-offer.db"));
    DirectSkinAssociations(scratch.path("skin-association.db"));
    PortableMerge(scratch.path("local.db"),scratch.path("stage.db"));
    try{LegacyAndBenchmark(scratch.path("legacy.db"));}catch(const std::exception& e){throw std::runtime_error(std::string("LegacyAndBenchmark: ")+e.what());}
    return 0;
}
