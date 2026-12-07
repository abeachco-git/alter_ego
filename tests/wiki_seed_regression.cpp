#include "WikiReferenceFixtures.h"
#include "../tools/wiki_seed_cli.h"
#include "../tools/wiki_vendor_partition.h"
#include "../tools/wiki_seed_retry.h"
#ifdef AE_SEED_LIVE_HTTP
#include "../tools/wiki_seed_http.h"
#endif
#include "../tools/wiki_seed_remote_checkpoint.h"
#include "../tools/wiki_seed_collection_journal.h"
#include "../src/WikiConsumerParser.h"
#include "../tools/seed_candidate_stage.h"
#include "../src/WikiDatabase.h"
#include "../src/WikiSeed.h"
#include "../src/WikiEventStore.h"
#include "../src/WikiReferenceStore.h"
#include "../src/WikiReferenceQuery.h"
#ifdef AE_WIKI_STARTUP_REGRESSION
#include "../src/WikiSeedStartup.h"
#include "../src/AcquisitionSources.h"
#include "../src/ShoppingAcquisitionCore.h"
#include "../src/SkinFilters.h"
#include "../src/WikiAcquisition.h"
#endif
#include "../src/UntrustedInput.h"
#include "../src/PublicCacheSchema.h"
#include "../src/PublicSeedValidation.h"
#include <filesystem>
#include <fstream>
#include <iostream>
namespace fs=std::filesystem;
using namespace AlterEgo;
using Json=Untrusted::Json;
using Mode=Database::Connection::OpenMode;
using Journal=Database::Connection::JournalMode;
static void Check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
static int Run(std::initializer_list<std::string> args){
    std::vector<std::string> strings(args);
    std::vector<char*> argv;
    for(auto& s:strings)argv.push_back(s.data());
    return WikiSeedHost::Run(static_cast<int>(argv.size()),argv.data());
}
static void Save(const fs::path& path,const Json& payload){
    std::ofstream out(path,std::ios::binary);
    out<<payload.dump()<<'\n';out.close();Check(bool(out),"Cannot write fixture");
}
#ifdef AE_WIKI_STARTUP_REGRESSION
// Real production inputs only: the ordinary synthetic CTest entry is unchanged.
// This executes the same startup adapters, typed projections and purchase
// helpers as the DLL, with no account credentials or live demand.
static int QualifyProduction(const fs::path& anetZip,const fs::path& wikiZip,const fs::path& home){
    using Clock=std::chrono::steady_clock;
    namespace S=PublicSeed;
    namespace A=Acquisition;
    namespace W=WikiReference;
    Check(!fs::exists(home),"Qualification home already exists");
    fs::create_directories(home);
    auto measure=[&](const char* name,auto work){
        const auto at=Clock::now();work();
        std::cout<<name<<" milliseconds "<<std::chrono::duration<double,std::milli>(Clock::now()-at).count()<<"\n"<<std::flush;
    };
    measure("Stage ArenaNet and Wiki independently",[&]{
        S::Stage::StageFile(home,anetZip,true);
        WikiSeed::StageFile(home,wikiZip,true);
        Check(S::Stage::HasPending(home)&&S::Stage::HasPending(home,S::Stage::WikiPolicy),"Independent pending inputs");
    });
    measure("ArenaNet actual startup consume",[&]{
        Check(S::Stage::Consume(home)==S::InstallResult::Installed,"ArenaNet production startup");
        Check(S::Stage::HasPending(home,S::Stage::WikiPolicy),"ArenaNet consumption preserved Wiki stage");
    });
    measure("Wiki actual startup consume",[&]{
        Check(WikiSeed::Initialize(home,nullptr)==S::InstallResult::Installed,"Wiki production startup");
        Check(!S::Stage::HasPending(home)&&!S::Stage::HasPending(home,S::Stage::WikiPolicy),"Both inputs consumed");
    });
    const auto wiki=home/"cache"/"public_wiki.db",anet=home/"cache"/"public_anet.db";
    {
        Cache::WikiCacheConnection w(wiki.string(),Mode::ReadOnly);
        Database::Connection a(anet.string(),Mode::ReadOnly);
        Check(w.Scalar("PRAGMA application_id")==0x4145314B&&a.Scalar("PRAGMA application_id")==0x4145314E,"Independent owner IDs");
        Check(WikiSeed::ReadCoverage(w).relationships>0,"Production Wiki has useful coverage");
        std::set<uint32_t> eligible;
        auto skin=a.Prepare("SELECT id,name,type FROM skins");
        while(skin.Step()){
            Skinventory::SkinInfo row;row.id=static_cast<uint32_t>(skin.Integer(0));row.name=skin.Text(1);row.type=skin.Text(2);
            if(Skinventory::EligibleSkin(row))eligible.insert(row.id);
        }
        std::map<uint32_t,std::vector<A::PurchaseOffer>> offers;
        const auto now=WikiSeed::Now();
        unsigned requests=0;
        auto project=[&]{
            offers.clear();
            const auto items=A::ReadDeterministicSkinItems(a);
            std::set<uint32_t> ids;
            for(const auto& entry:items)ids.insert(entry.first);
            bool truncated=false;
            const auto rows=W::QualifiedVendorOffers(w,ids,16384,truncated);
            Check(!truncated,"Production Shopping exceeds the existing relevant offer budget");
            size_t fresh=0,complete=0,goldOnly=0,partial=0;
            for(const auto& row:rows){
                if(!row.object.id||W::ReadAvailability(row,W::Field::Availability)==W::Availability::Historical||
                   W::ReadAvailability(row,W::Field::VendorAvailability)==W::Availability::Historical)continue;
                const auto item=*row.object.id;
                const auto it=items.find(item);
                if(it==items.end()||it->second.size()!=1||!eligible.count(*it->second.begin()))continue;
                const auto method=A::WikiMethod(row);
                const auto current=RefreshEngine::TimedFresh(method.oldestObserved,now,
                    WikiAcquisition::For(W::ReferenceDataset::Vendors).interval);
                auto offer=A::PurchaseFromMethod(method,item,A::PurchaseSource::Vendor,current,
                    [](const A::Target&,std::optional<int64_t>){return A::StockProgress{};});
                if(!offer.stale&&!offer.historical&&!offer.availabilityUnknown){
                    ++fresh;
                    if(method.componentsComplete&&offer.gold)++complete;
                    else ++partial;
                    if(A::ComparableGold(offer))++goldOnly;
                }
                offers[*it->second.begin()].push_back(std::move(offer));
            }
            const auto exactSkins=offers.size();
            const auto proofs=A::ReadShoppingSkinPages(a,items);
            bool pageTruncated=false;
            const auto pageRows=W::SkinPageRows(w,W::Kind::Vendor,proofs,16384,pageTruncated);
            Check(!pageTruncated,"Production Shopping page-level coverage exceeds report budget");
            size_t usablePageRows=0;
            for(const auto& [skin,row]:pageRows){
                if(!eligible.count(skin))continue;
                auto method=A::WikiMethod(row);
                method.oldestObserved=std::min(method.oldestObserved,proofs.at(row.object.page).observed);
                auto offer=A::PurchaseFromMethod(method,0,A::PurchaseSource::Vendor,
                    RefreshEngine::TimedFresh(method.oldestObserved,now,WikiAcquisition::For(W::ReferenceDataset::Vendors).interval),
                    [](const A::Target&,std::optional<int64_t>){return A::StockProgress{};});
                if(offer.historical)continue;
                offers[skin].push_back(std::move(offer));++usablePageRows;
            }
            std::cout<<"Shopping exact vendor skins "<<exactSkins<<" additional page vendor rows "<<usablePageRows
                <<" additional page vendor skins "<<offers.size()-exactSkins<<"\n";
            Check(!offers.empty(),"Production Shopping has no deterministic vendor associations");
            std::cout<<"Shopping eligible skins "<<eligible.size()<<" vendor skins "<<offers.size()
                <<" projected rows "<<rows.size()<<" current quotes "<<fresh
                <<" complete mapped quotes "<<complete<<" partial current quotes "<<partial
                <<" comparable gold quotes "<<goldOnly<<"\n";
        };
        measure("Shopping first projection",project);
        measure("Shopping warm projection",project);
        measure("Shopping 100 steady-state grouping passes",[&]{
            for(unsigned i=0;i<100;++i){
                Check(!A::AdmitSelectedWiki(A::Surface::Shopping,[&]{++requests;}),"Shopping cannot admit Wiki");
                for(const auto& entry:offers){
                    const auto grouped=A::GroupOffers(entry.second,0,0,{},[](size_t){return true;});
                    Check(!grouped.indices.empty(),"Grouped vendor offers");
                }
            }
        });
        Check(requests==0,"No Shopping Wiki admission");
        std::cout<<"Shopping modeled Wiki admissions "<<requests<<"\n";
        const auto proofs=A::ReadShoppingSkinPages(a,A::ReadDeterministicSkinItems(a));
        for(const auto kind:{W::Kind::Vendor,W::Kind::Container,W::Kind::Collection}){
            bool truncated=false;
            const auto rows=W::SkinPageRows(w,kind,proofs,16384,truncated);
            std::set<uint32_t> skins;
            for(const auto& entry:rows)skins.insert(entry.first);
            std::cout<<"Page coverage kind "<<static_cast<int>(kind)<<" rows "<<rows.size()<<" skins "<<skins.size()<<" truncated "<<truncated<<"\n";
        }
        const auto axe=A::WikiMethods(w,A::Numeric(A::EntityType::Skin,4445),&proofs);
        for(const auto& method:axe.alternatives){
            std::cout<<"Axe 4445 "<<method.label<<" "<<method.detail<<"\n";
            for(const auto& component:method.components)
                std::cout<<"  "<<component.label<<" amount "<<component.quantity.value_or(-1)
                    <<" typed ID "<<(component.target?component.target->identity.id:0)<<"\n";
        }
    }
    measure("Wiki repeated actual staging and startup",[&]{
        WikiSeed::StageFile(home,wikiZip,true);
        Check(WikiSeed::Initialize(home,nullptr)==S::InstallResult::Installed,"Repeated Wiki import");
    });
    int64_t relationship=0,amount=0,observed=0,mapped=0;
    std::string reference,mappingSource;
    {
        Cache::WikiCacheConnection w(wiki.string(),Mode::Existing);
        auto row=w.Prepare("SELECT relationship,reference,amount,observed,mapped_at,mapping_source FROM wiki_relationship_cost "
            "WHERE mapped_id IS NOT NULL AND amount>0 AND amount<100000000 ORDER BY observed LIMIT 1");
        Check(row.Step(),"Production mapped cost witness");
        relationship=row.Integer(0);reference=row.Text(1);amount=row.Integer(2)+1;observed=row.Integer(3)+1;
        mapped=row.Integer(4);mappingSource=row.Text(5);row.Reset();
        Database::Transaction tx(w);
        auto parent=w.Prepare("UPDATE wiki_relationship SET observed=max(observed,?) WHERE id=?");
        parent.Bind(1,observed);parent.Bind(2,relationship);parent.Execute();
        auto cost=w.Prepare("UPDATE wiki_relationship_cost SET amount=?,observed=? WHERE relationship=? AND reference=?");
        cost.Bind(1,amount);cost.Bind(2,observed);cost.Bind(3,relationship);cost.Bind(4,reference);cost.Execute();
        tx.Commit();
    }
    measure("Wiki newer-local actual staging and startup",[&]{
        WikiSeed::StageFile(home,wikiZip,true);
        Check(WikiSeed::Initialize(home,nullptr)==S::InstallResult::Installed,"Mixed Wiki startup import");
    });
    {
        Cache::WikiCacheConnection w(wiki.string(),Mode::ReadOnly);
        auto row=w.Prepare("SELECT amount,observed,mapped_at,mapping_source FROM wiki_relationship_cost WHERE relationship=? AND reference=?");
        row.Bind(1,relationship);row.Bind(2,reference);
        Check(row.Step()&&row.Integer(0)==amount&&row.Integer(1)==observed&&row.Integer(2)==mapped&&
            row.Text(3)==mappingSource,"Newer local price and original typed association retained");
    }
    const auto invalid=home/"invalid.zip";
    {std::ofstream out(invalid,std::ios::binary);out<<"PK\\x03\\x04invalid";}
    bool rejected=false,cancelled=false;
    try{WikiSeed::StageFile(home,invalid,true);}catch(const std::exception&){rejected=true;}
    try{WikiSeed::StageFile(home,wikiZip,true,{[](void*) noexcept{return true;},nullptr});}
    catch(const std::exception&){cancelled=true;}
    Check(rejected&&cancelled&&!S::Stage::HasPending(home,S::Stage::WikiPolicy),"Corrupt and cancelled staging retain installed Wiki owner");
    Check(WikiSeed::InitializeWithDownload(home,nullptr,true,[]{throw std::runtime_error("Unexpected existing-owner download");})==
        S::InstallResult::Existing,"Existing owner does not bootstrap again");
    std::cout<<"Production startup, Shopping and newer-local preservation passed\n";
    return 0;
}
#endif
int main(int argc,char** argv){
#ifdef AE_WIKI_STARTUP_REGRESSION
    if(argc==5&&std::string_view(argv[1])=="--qualify-production"){
        try{return QualifyProduction(argv[2],argv[3],argv[4]);}
        catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
    }
#endif
    const auto generated=argc==2?fs::path(argv[1]):fs::path{};
    const auto root=fs::temp_directory_path()/("ae-wiki-seed-"+std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directory(root);
    struct Cleanup {fs::path path;~Cleanup(){std::error_code ec;fs::remove_all(path,ec);}} cleanup{root};
    try{
        const auto input=root/"input.json",empty=root/"empty.json",baseline=root/"baseline",
            result=root/"refresh",unchanged=root/"unchanged",target=root/"target.db";
        const auto seed=baseline/"public_wiki.db";
        // Retry policy is host-only and deterministic. The tests never wait
        // or contact the Wiki.
        using WikiSeedHost::WikiRetry;
        using WikiSeedHost::WikiCheckpointDue;
        Check(!WikiCheckpointDue(0,0,600,true)&&!WikiCheckpointDue(24,24,299,false)&&
            WikiCheckpointDue(25,25,1,false)&&WikiCheckpointDue(1,0,300,false)&&
            WikiCheckpointDue(1,0,1,true),"Remote checkpoint count, elapsed, cooldown and no-change policy");
        Check(WikiRetry(429,false,false,false,false,false,{},1).seconds==30&&
            WikiRetry(503,false,false,false,false,false,{},2).seconds==60&&
            WikiRetry(503,false,false,false,false,false,{},3).seconds==60&&
            WikiRetry(503,false,false,false,false,false,{},4).seconds==120&&
            !WikiRetry(503,false,false,false,false,false,{},5).retry,
            "30/60/60/120 then suspend transient failure policy");
        Check(!WikiRetry(403,false,false,false,false,false,{},1).retry&&
            WikiRetry(403,false,false,false,false,true,90,1).seconds==90&&
            !WikiRetry(403,false,false,true,false,true,90,1,true).retry&&
            !WikiRetry(401,false,true,false,false,true,90,1,true).retry,
            "Unestablished session and explicit access denial are never retried");
        // Reproduce #63 exactly: valid authenticated page(s), HTTP 403
        // without Retry-After, then four bounded same-request attempts.
        WikiSeedHost::WikiRetryProgress progress;
        progress.AcceptedPage();
        const auto f1=progress.Failure(403,false,false,false,false,false,{},true);
        const auto f2=progress.Failure(403,false,false,false,false,false,{},true);
        const auto f3=progress.Failure(403,false,false,false,false,false,{},true);
        const auto f4=progress.Failure(403,false,false,false,false,false,{},true);
        const auto f5=progress.Failure(403,false,false,false,false,false,{},true);
        Check(f1.retry&&f1.seconds==30&&f2.retry&&f2.seconds==60&&f3.retry&&f3.seconds==60&&
            f4.retry&&f4.seconds==120&&!f5.retry&&progress.Failures()==5,
            "Authenticated 403 follows 30/60/60/120/suspend policy");
        progress.AcceptedPage();
        Check(progress.Failures()==0&&progress.Failure(403,false,false,false,false,false,{},true).seconds==30,
            "Validated success resets retry counter");
        progress.RestoreAcceptedHistory(true,1);
        Check(progress.Failure(403,false,false,false,false,false,{},true).seconds==60&&
            progress.Failure(403,false,false,false,false,false,{},true).seconds==60&&
            progress.Failure(403,false,false,false,false,false,{},true).seconds==120&&
            !progress.Failure(403,false,false,false,false,false,{},true).retry,
            "Historical first 403 carries forward without restarting the retry sequence");
        progress.RestoreAcceptedHistory(true,3);
        Check(progress.Failure(403,false,false,false,false,false,{},true).seconds==120&&
            !progress.Failure(403,false,false,false,false,false,{},true).retry,
            "Legacy exhausted three-failure checkpoint retains attempts under new policy");
        progress.AcceptedPage();
        Check(!progress.Failure(403,false,false,true,false,false,{},true).retry,
            "Explicit permission denial still stops immediately");
        progress.RestoreAcceptedHistory(false);
        Check(!progress.Failure(403,false,false,false,false,false,{},true).retry,
            "No retry of a bare 403 before an established working session");
        Check(WikiRetry(0,true,false,false,false,false,{},2).seconds==60&&
            !WikiRetry(0,true,false,false,true,false,{},1).retry&&
            !WikiRetry(429,false,false,false,false,true,{},1).retry&&
            !WikiRetry(503,false,false,false,false,true,601,1).retry,
            "Transport, invalid and longer server cooldowns");
        using WikiSeedHost::WikiTransient;
        using WikiSeedHost::WikiNextDayDue;
        Check(WikiTransient(504,false,false,false,false,false,{},true)&&
            WikiTransient(403,false,false,false,false,true,86400,true)&&
            !WikiTransient(403,false,false,true,false,true,86400,true)&&
            !WikiTransient(401,false,true,false,false,false,{},true)&&
            !WikiTransient(429,false,false,false,false,true,{},true),
            "Separate daily transient recovery from terminal denial or invalid server deadline");
        Check(!WikiNextDayDue(86401,86401,86400+86399)&&
            WikiNextDayDue(86401,86401,172800)&&
            !WikiNextDayDue(86401,259200,172800)&&WikiNextDayDue(86401,259200,259200),
            "UTC next-day due gate preserves longer server deadlines");
        using WikiSeedHost::WikiAuthTransient;
        Check(WikiAuthTransient(0,true,false,false,false,false,{})&&
            WikiAuthTransient(503,false,false,false,false,true,172800)&&
            WikiAuthTransient(200,false,true,false,false,false,{})&&
            !WikiAuthTransient(401,false,false,false,false,false,{})&&
            !WikiAuthTransient(403,false,false,false,false,true,172800)&&
            !WikiAuthTransient(503,false,false,true,false,true,172800)&&
            !WikiAuthTransient(503,false,false,false,true,false,{})&&
            !WikiAuthTransient(503,false,false,false,false,true,{}),
            "Authentication transient failures retain the cooldown; denial and invalid evidence remain blocked");
#ifdef AE_SEED_LIVE_HTTP
        // Exercise the actual authentication response admission with no curl requests.
        using WikiSeedHost::Response;
        using WikiSeedHost::PilotHttp;
        using WikiSeedHost::WikiAuthenticationSuspended;
        const auto authDisposition=[](Response response,long status,uint64_t delay){
            try{PilotHttp::AuthJson(response);return 0;}
            catch(const WikiAuthenticationSuspended& failure){
                Check(failure.status==status&&failure.retryAfter==delay,"Authentication cooldown lost");return 3;
            }
            catch(const std::exception&){return 5;}
        };
        Response timeout;timeout.stop=true;timeout.transportTransient=true;
        Check(authDisposition(timeout,0,0)==3,"Auth timeout suspends rather than blocks");
        Response outage;outage.status=503;outage.stop=true;outage.retryHeaderPresent=true;outage.retryAfter=172800;
        outage.body="<html>unavailable</html>";
        Check(authDisposition(outage,503,172800)==3,"Auth outage retains longer Retry-After");
        outage.body=R"({"error":{"code":"permissiondenied"}})";
        Check(authDisposition(outage,503,172800)==5,"Explicit API denial overrides temporary HTTP status");
        outage.body=R"({"errors":[{"code":"maxlag"},{"code":1}]})";
        Check(authDisposition(outage,503,172800)==5,"Malformed mixed errors cannot authorize retry");
        Response maxlag;maxlag.status=200;maxlag.body=R"({"error":{"code":"maxlag"}})";
        Check(authDisposition(maxlag,200,0)==3,"Temporary API sign-in error suspends");
        Response bad;bad.status=401;bad.stop=true;
        Check(authDisposition(bad,401,0)==5,"Invalid credentials remain blocked");
        Response invalid;invalid.status=200;invalid.body="not JSON";
        Check(authDisposition(invalid,200,0)==5,"Malformed authentication response remains blocked");
#endif
        const auto freshPrior=root/"cycle-prior.json";
        {std::ofstream out(freshPrior);out<<"[]";}
        const auto freshJournal=root/"cycle-journal";
        const auto cycleOutput=root/"cycle-output";
        {
            WikiSeedHost::CollectionJournal journal(freshJournal,PublicSeed::Digest("[]"),true);
            journal.Append(Json{{"scope","wiki-collection-case-policy"},{"case_policy",2},{"mode","fresh"},
                {"exclude_leading_space",true},{"observed_at",WikiSeed::Now()-10}});
        }
        Check(!Run({"test","--assemble-wiki-cycle",freshPrior.string(),freshJournal.string(),cycleOutput.string()}),
            "Fresh recurring journal reconstructs without historical acquisition");
        Check(Run({"test","--assemble-wiki-reference",freshPrior.string(),freshJournal.string(),(root/"wrong-cycle").string()})==1,
            "Historical replay continues to require the pinned #61 evidence");
        const auto journalPath=root/"journal";
        const auto priorDigest=PublicSeed::Digest("verified-prior");
        const Json page1={{"scope","first"},{"response","first response"}};
        const Json page2={{"scope","second"},{"response","second response"}};
        {
            WikiSeedHost::CollectionJournal journal(journalPath,priorDigest,true);
            journal.Append(page1);
        }
        fs::create_directory(journalPath/"pages"/".public-seed-incomplete");
        {
            WikiSeedHost::CollectionJournal journal(journalPath,priorDigest,false);
            Check(journal.Records().size()==1&&journal.Records()[0]==page1,"Reopen durable page checkpoint");
            journal.Append(page2);
        }
        {
            WikiSeedHost::CollectionJournal journal(journalPath,priorDigest,false);
            Check(journal.Records().size()==2&&journal.Records()[1]==page2,"Resume preserves old checkpoint");
        }
        bool wrongPrior=false,changedPage=false;
        try{WikiSeedHost::CollectionJournal bad(journalPath,PublicSeed::Digest("wrong"),false);}
        catch(const std::exception&){wrongPrior=true;}
        Save(journalPath/"pages"/"00000001"/"record.json",page1);
        try{WikiSeedHost::CollectionJournal bad(journalPath,priorDigest,false);}
        catch(const std::exception&){changedPage=true;}
        Check(wrongPrior&&changedPage,"Reject wrong baseline or altered checkpoint");
        auto payload=Json::parse(WikiFixtures::VendorFixture);
        const int64_t older=WikiSeed::Now()-500,newer=older+50;
        auto replay=[&](const Json& response,int64_t age){
            Save(input,Json::array({{{"scope","vendor"},{"offset",0},{"observed_at",age},{"response",response}}}));
        };
        replay(payload,older);
        Check(!Run({"test","--replay",input.string(),baseline.string(),"--difference-report"}),"Initial generation");
        Check(!Run({"test","--verify",seed.string(),(baseline/"manifest.json").string()}),"Standalone verify");
        Check(WikiSeed::Verify(seed).relationships==1,"Qualified vendor row");
        Check(fs::exists(root/"baseline.diagnostics"/"report.json"),"Initial report");
        // Captured vendor evidence, documented copper convention and raid
        // wallet identity, corroborated by a minimal typed ANet test catalog.
        // Fixture clocks and the extra item/Gold components are synthetic.
        const auto catalog=root/"public_anet.db",qualified=root/"qualified-costs";
        {
            Database::Connection anet(catalog.string(),Mode::Create);
            Database::Migrate(anet,Cache::kPublicApplicationId,Cache::kPublicSchemaVersion,Cache::CreatePublicCacheSchema);
            anet.Exec("INSERT INTO native_currencies(id,name,description,sort_order,icon,icon_known) VALUES"
                "(1,'Coin','The primary currency of Tyria.',101,'',1),"
                "(28,'Magnetite Shard','Raid currency.',128,'',1)");
            const auto us=older*1000000;
            auto item=anet.Prepare("INSERT INTO reference_items(id,name,type,complete,verified_at,optional_metadata) VALUES(19925,'Obsidian Shard','Trophy',1,?,?)");
            item.Bind(1,us);item.Bind(2,std::string(R"({"flags":["AccountBound"]})"));item.Execute();
            anet.Exec("INSERT INTO native_item_flags VALUES(19925,1,0,0);INSERT INTO public_item_index VALUES(19925)");
            auto currencyAge=anet.Prepare("INSERT INTO reference_record_watermarks VALUES('native_currencies',?,?)");
            for(int id:{1,28}){currencyAge.Bind(1,id);currencyAge.Bind(2,us);currencyAge.Execute();currencyAge.Reset();}
            auto wm=anet.Prepare("INSERT INTO reference_record_watermarks VALUES('native_item_flags',19925,?)");
            wm.Bind(1,us);wm.Execute();
        }
        PublicSeed::VerifyStandaloneCandidate(catalog);
        const auto catalogDigest=PublicSeed::DigestFile(catalog,fs::file_size(catalog),PublicSeed::MaxSeedDatabaseBytes);
        // Explicit offline bulk pilot: synthetic 50-row first page plus
        // continuation, a repeated page with changed timing only, a scoped
        // duplicate, a malformed neighbor and independently corroborated ID.
        const auto bulkRecord=[](const char* scope,const char* vendor,uint64_t offset,int64_t stamp,const Json& response){
            const auto targeted=WikiReference::SmwQuery({RefreshEngine::ReferenceDataset::Vendors,
                RefreshEngine::ScopeRole::SoldItem,"Fixture",0});
            const auto begin=targeted.find("]]"),end=targeted.rfind("|limit=");
            const auto query=std::string("[[Sells item::+]][[Has vendor::")+vendor+"]]"+
                targeted.substr(begin+2,end-begin-2)+"|limit=50|offset="+std::to_string(offset);
            const auto body=response.dump();
            return Json{{"scope",scope},{"offset",offset},{"observed_at",stamp},{"request_query",query},
                {"source_sha256",PublicSeed::Digest(body)},{"response",body}};
        };
        const auto vendorRow=payload.at("query").at("results").begin().value();
        auto bulkFirst=payload;
        auto& firstRows=bulkFirst["query"]["results"];firstRows=Json::object();
        const std::string vendor="Basic Magnetite Exchange Operative";
        for(unsigned n=0;n<50;++n){
            auto row=vendorRow;
            const auto key=vendor+"#vendor"+std::to_string(100+n);
            row["fulltext"]=key;
            row["printouts"]["Has item cost"][0]["Has item value"]["item"]=Json::array({std::to_string(150000+n)});
            firstRows[key]=row;
        }
        bulkFirst["query"]["meta"]["count"]=50;bulkFirst["query-continue-offset"]=50;
        auto bulkNext=payload;auto& nextRows=bulkNext["query"]["results"];nextRows=Json::object();
        auto typedRow=vendorRow;
        const auto typedKey=vendor+"#vendor200";
        typedRow["fulltext"]=typedKey;
        typedRow["printouts"]["Sells item"][0]["fulltext"]="Obsidian Shard";
        typedRow["printouts"]["Item ID"]=Json::array({19925});
        nextRows[typedKey]=typedRow;
        auto ambiguousRow=vendorRow;
        const auto ambiguousKey=vendor+"#vendor201";
        ambiguousRow["fulltext"]=ambiguousKey;
        ambiguousRow["printouts"]["Sells item"][0]["fulltext"]="Local Writ of Renown";
        ambiguousRow["printouts"]["Item ID"]=Json::array({102833,105849});
        nextRows[ambiguousKey]=ambiguousRow;
        nextRows[vendor+"#vendor202"]=Json::object();
        bulkNext["query"]["meta"]["count"]=3;bulkNext["query"]["meta"]["offset"]=50;
        auto bulkRepeat=bulkFirst;bulkRepeat["query"]["meta"]["time"]="0.77";
        auto bulkTarget=payload;bulkTarget["query"]["results"]=Json::object();
        bulkTarget["query"]["results"][vendor+"#vendor100"]=firstRows.at(vendor+"#vendor100");
        auto bulkRecords=Json::array({
            bulkRecord("vendor-bulk-global","+",0,older,bulkFirst),
            bulkRecord("vendor-bulk-next","+",50,older+1,bulkNext),
            bulkRecord("vendor-bulk-repeat","+",0,newer,bulkRepeat),
            bulkRecord("vendor-bulk-magnetite",vendor.c_str(),0,newer,bulkTarget)});
        const auto bulkSeed=root/"bulk-vendors";
        Save(input,bulkRecords);
        Check(!Run({"test","--replay",input.string(),bulkSeed.string(),"--identity-catalog",catalog.string()}),
            "Explicit bounded bulk vendor replay");
        {
            const auto manifest=PublicSeed::ReadCandidateManifest(bulkSeed/"manifest.json");
            const auto& report=manifest.at("observations").at("vendor_bulk");
            Check(report.at("progressing_continuation")==true&&report.at("repeat_stable")==true&&
                report.at("raw_rows")==104&&report.at("unique_qualified")==52&&report.at("rejected_rows")==1&&
                report.at("repeated_rows")==1&&report.at("typed_sold_items")==1&&
                report.at("ambiguous_sold_ids")==1&&report.at("uncorroborated_sold_ids")==50,
                "Bulk page, repeat, and candidate counts");
            Cache::WikiCacheConnection db((bulkSeed/"public_wiki.db").string(),Mode::ReadOnly,Journal::Delete);
            Check(WikiSeed::Verify(bulkSeed/"public_wiki.db").relationships==52&&
                db.Scalar("SELECT count(*) FROM wiki_relationship WHERE object_id=19925")==1&&
                db.Scalar("SELECT count(*) FROM wiki_relationship WHERE object_id=86151")==0,
                "Only corroborated bulk numeric identities promoted");
            const auto age=WikiReference::ReadAge(db,{RefreshEngine::ReferenceDataset::Vendors,
                RefreshEngine::ScopeRole::SoldItem,"Chest of Raider's One-Handed Weapons",0});
            Check(age.qualified==older&&age.coverage==0&&age.attempt==0,
                "Repeated bulk evidence never restamps source age or claims scope coverage");
        }
        // A changed repeat is diagnostic only. Conflicting duplicate source
        // keys are withheld; independently valid neighbors remain available.
        bulkRepeat["query"]["results"].begin().value()["printouts"]["Has item quantity"]=Json::array({2});
        bulkTarget["query"]["results"].begin().value()["printouts"]["Has item quantity"]=Json::array({3});
        bulkRecords[2]=bulkRecord("vendor-bulk-repeat","+",0,newer,bulkRepeat);
        bulkRecords[3]=bulkRecord("vendor-bulk-magnetite",vendor.c_str(),0,newer,bulkTarget);
        const auto bulkConflict=root/"bulk-conflict";
        Save(input,bulkRecords);
        Check(!Run({"test","--replay",input.string(),bulkConflict.string()}),"Bulk conflict retains neighboring evidence");
        {
            const auto manifest=PublicSeed::ReadCandidateManifest(bulkConflict/"manifest.json");
            const auto& report=manifest.at("observations").at("vendor_bulk");
            Check(report.at("repeat_stable")==false&&report.at("conflicting_keys")==1&&
                report.at("unique_qualified")==51&&report.at("typed_sold_items")==0&&
                WikiSeed::Verify(bulkConflict/"public_wiki.db").relationships==51,
                "Conflicting or uncorroborated bulk data cannot create typed joins");
        }

        // Expanded global pagination uses the identical native parser and
        // original source ages, including a third page beyond the old pilot.
        auto expandedSecond=bulkFirst;
        auto& expandedRows=expandedSecond["query"]["results"];expandedRows=Json::object();
        for(unsigned n=0;n<50;++n){
            auto row=firstRows.at(vendor+"#vendor"+std::to_string(100+n));
            const auto key=vendor+"#vendor"+std::to_string(300+n);
            row["fulltext"]=key;
            // Distinct price, not merely another source key for the same
            // purchase: the existing typed merge intentionally coalesces
            // economically identical offers.
            row["printouts"]["Has item cost"][0]["Has item value"]["item"]=Json::array({std::to_string(160000+n)});
            expandedRows[key]=row;
        }
        expandedSecond["query"]["meta"]["offset"]=50;
        expandedSecond["query-continue-offset"]=100;
        auto expandedThird=bulkNext;expandedThird["query"]["meta"]["offset"]=100;
        auto expandedRecords=Json::array({
            bulkRecord("vendor-expansion-page","+",0,older,bulkFirst),
            bulkRecord("vendor-expansion-page","+",50,older+1,expandedSecond),
            bulkRecord("vendor-expansion-page","+",100,older+2,expandedThird),
            bulkRecord("vendor-expansion-repeat","+",0,newer,bulkFirst)});
        const auto expandedSeed=root/"expanded-vendors";
        Save(input,expandedRecords);
        Check(!Run({"test","--replay",input.string(),expandedSeed.string(),"--identity-catalog",catalog.string()}),
            "Expanded global vendor replay");
        {
            const auto report=PublicSeed::ReadCandidateManifest(expandedSeed/"manifest.json").at("observations").at("vendor_bulk");
            Check(report.at("unique_qualified")==102&&report.at("unique_global_keys")==103&&
                report.at("repeat_stable")==true&&report.at("typed_sold_items")==1&&
                WikiSeed::Verify(expandedSeed/"public_wiki.db").relationships==102,
                "Expanded pages retain typed identity and distinct offers");
        }
        expandedRecords[1]["offset"]=100; // cannot skip the actual continuation
        const auto badExpansion=root/"bad-expansion";
        Save(input,expandedRecords);
        Check(!Run({"test","--replay",input.string(),badExpansion.string()})&&
            WikiSeed::Verify(badExpansion/"public_wiki.db").relationships==50,
            "Invalid expanded continuation stops without losing prior qualified rows");
        auto overlapping=Json::array({
            bulkRecord("vendor-expansion-page","+",0,older,bulkFirst),
            bulkRecord("vendor-expansion-page","+",50,older+1,bulkFirst)});
        // Adjust metadata, not row keys: an overlapping page stops later
        // pages and never re-verifies duplicate offers.
        auto overlappingPage=bulkFirst;
        overlappingPage["query"]["meta"]["offset"]=50;
        overlappingPage["query-continue-offset"]=100;
        overlapping[1]=bulkRecord("vendor-expansion-page","+",50,older+1,overlappingPage);
        overlapping.push_back(bulkRecord("vendor-expansion-page","+",100,older+2,expandedThird));
        const auto overlapSeed=root/"overlap-expansion";
        Save(input,overlapping);
        Check(!Run({"test","--replay",input.string(),overlapSeed.string()}),"Overlapping page retains prior evidence");
        {
            const auto report=PublicSeed::ReadCandidateManifest(overlapSeed/"manifest.json").at("observations").at("vendor_bulk");
            Check(report.at("traversal_overlap")==50&&report.at("repeated_rows")==50&&
                report.at("pages").size()==2&&WikiSeed::Verify(overlapSeed/"public_wiki.db").relationships==50,
                "Expanded replay stops at overlapping page");
        }
        auto excessive=Json::array();
        for(unsigned n=0;n<101;++n)excessive.push_back(expandedRecords[0]);
        Save(input,excessive);
        Check(Run({"test","--replay",input.string(),(root/"excessive-expansion").string()})==1&&
            !fs::exists(root/"excessive-expansion"),"Expanded replay page ceiling");

        // The resumed batch must follow all 100 original pages, verify
        // the last page without restamping it, and stop on boundary change.
        auto resumedRecords=Json::array();
        Json boundaryPage;
        for(unsigned page=0;page<100;++page){
            auto response=bulkFirst;
            auto& rows=response["query"]["results"];rows=Json::object();
            for(unsigned n=0;n<50;++n){
                auto row=firstRows.at(vendor+"#vendor"+std::to_string(100+n));
                const auto key=vendor+"#vendor"+std::to_string(1000+page*50+n);
                row["fulltext"]=key;rows[key]=row;
            }
            response["query"]["meta"]["offset"]=page*50;
            response["query-continue-offset"]=(page+1)*50;
            resumedRecords.push_back(bulkRecord("vendor-expansion-page","+",page*50,older,response));
            if(page==99)boundaryPage=response;
        }
        auto resumedLast=bulkNext;resumedLast["query"]["meta"]["offset"]=5000;
        resumedRecords.push_back(bulkRecord("vendor-expansion-boundary","+",4950,newer,boundaryPage));
        resumedRecords.push_back(bulkRecord("vendor-expansion-resumed-page","+",5000,newer,resumedLast));
        const auto resumedSeed=root/"resumed-vendors";
        Save(input,resumedRecords);
        Check(!Run({"test","--replay",input.string(),resumedSeed.string(),"--identity-catalog",catalog.string()}),
            "Resume vendor index from verified boundary");
        {
            const auto report=PublicSeed::ReadCandidateManifest(resumedSeed/"manifest.json").at("observations").at("vendor_bulk");
            Check(report.at("resume_boundary_stable")==true&&report.at("unique_global_keys")==5003&&
                report.at("unique_qualified")==5002&&report.at("typed_sold_items")==1&&
                WikiSeed::Verify(resumedSeed/"public_wiki.db").relationships==52,
                "Resumed qualified rows and canonical deduplication");
        }
        boundaryPage["query"]["results"].begin().value()["printouts"]["Has item quantity"]=Json::array({3});
        resumedRecords[100]=bulkRecord("vendor-expansion-boundary","+",4950,newer,boundaryPage);
        const auto changedBoundary=root/"changed-resume-boundary";
        Save(input,resumedRecords);
        Check(!Run({"test","--replay",input.string(),changedBoundary.string()}),"Changed boundary keeps original evidence");
        {
            const auto report=PublicSeed::ReadCandidateManifest(changedBoundary/"manifest.json").at("observations").at("vendor_bulk");
            Check(report.at("resume_boundary_stable")==false&&report.at("unique_global_keys")==5000&&
                report.at("unique_qualified")==5000&&WikiSeed::Verify(changedBoundary/"public_wiki.db").relationships==50,
                "Changed boundary cannot admit resumed pages");
        }
        auto unanchored=Json::array({resumedRecords[0],resumedRecords[100],resumedRecords[101]});
        Save(input,unanchored);
        Check(Run({"test","--replay",input.string(),(root/"unanchored-resume").string()})==1,
            "Resume without complete original prefix is rejected");

        // Group construction and membership are independently testable.
        // Do not interpret successful construction as source support.
        using WikiSeedHost::VendorPartitionPredicate;
        using WikiSeedHost::MatchesVendorPrefixGroup;
        Check(VendorPartitionPredicate({"X","Y","Z"})=="[[Has vendor::~X*||~Y*||~Z*]]"&&
            VendorPartitionPredicate({"Ab","Ac"})=="[[Has vendor::~Ab*||~Ac*]]"&&
            MatchesVendorPrefixGroup("Z Vendor",{"X","Y","Z"})&&
            MatchesVendorPrefixGroup("ac Vendor",{"Ab","Ac"})&&
            !MatchesVendorPrefixGroup("Ar Vendor",{"Ab","Ac"}),"Disjoint grouped prefix predicates");
        Check(VendorPartitionPredicate({"0","1","2"})=="[[Has vendor::~0*||~1*||~2*]]"&&
            MatchesVendorPrefixGroup("\"Quoted\" Vendor",{"\""})&&
            !MatchesVendorPrefixGroup("Vendor",{"\""}),"Numeric and observed quoted-prefix membership");
        auto invalidGroup=[](const WikiSeedHost::VendorPrefixGroup& group){
            try{VendorPartitionPredicate(group);return false;}catch(const std::exception&){return true;}
        };
        Check(invalidGroup({"A","Ab"})&&invalidGroup({"AB","ab"})&&invalidGroup({"A|B"})&&
            invalidGroup({})&&invalidGroup({"A","B","C","D","E","F","G","H","I","J","K"}),
            "Reject overlapping, injected, empty or excessive grouped prefixes");

        // New literal case policy does not change old replay semantics.
        using WikiSeedHost::RefineCollectionGroup;
        Check(VendorPartitionPredicate({"BA","Ba"},"Has vendor",true,true)=="[[Has vendor::~BA*||~Ba*]]"&&
            MatchesVendorPrefixGroup("bA Vendor",{"BA"},true)&&
            !MatchesVendorPrefixGroup("Ba Vendor",{"BA"},true)&&
            MatchesVendorPrefixGroup("Ba Vendor",{"BA","Ba"},true),
            "First character folded, subsequent literal characters exact");
        for(const auto& property:{"Has vendor","Contains item","Is part of collection"}){
            const auto first=RefineCollectionGroup({},true);
            Check(first==RefineCollectionGroup({}),"No duplicate lowercase first-character plan");
            const auto tokens=[](const auto& groups){
                std::set<std::string> result;
                for(const auto& group:groups)result.insert(group.begin(),group.end());
                return result;
            };
            auto expected=tokens(first);
            Check(expected.erase(" ")==1,"Historical leading-space cursor remains replayable");
            Check(tokens(RefineCollectionGroup({},true,false,true))==expected,
                "Fresh root excludes only leading space, retaining all other literal prefixes");
            Check(tokens(RefineCollectionGroup({"G"},true,false,true))==
                tokens(RefineCollectionGroup({"G"},true))&&
                tokens(RefineCollectionGroup({"G"},true,false,true)).count("G ")==1,
                "Fresh subdivision retains subsequent-character spaces and case variants");
            Check(RefineCollectionGroup({" "},true,false,true).empty()&&
                RefineCollectionGroup({" ","-","."},true,false,true)==
                    std::vector<WikiSeedHost::VendorPrefixGroup>{{"-"},{"."}},
                "Excluded leading-space scopes cannot reappear during subdivision");
            const auto groups=RefineCollectionGroup({"B"},true);
            const auto missing=RefineCollectionGroup({"B"},true,true);
            std::set<std::string> all,lower;
            for(const auto& group:groups){
                VendorPartitionPredicate(group,property,true,true);
                all.insert(group.begin(),group.end());
            }
            for(const auto& group:missing){
                VendorPartitionPredicate(group,property,true,true);
                lower.insert(group.begin(),group.end());
            }
            Check(all.count("BA")&&all.count("Ba")&&all.count("BZ")&&all.count("Bz")&&
                lower.size()==26&&lower.count("Ba")&&!lower.count("BA")&&missing.size()==3&&
                RefineCollectionGroup({"Ba"},true).front()==WikiSeedHost::VendorPrefixGroup{"BaA","Baa","BaB","Bab","BaC","Bac","BaD","Bad","BaE","Bae"}&&
                RefineCollectionGroup({"A","B"},true,true).empty()&&RefineCollectionGroup({},true,true).empty(),
                "Case-aware recursive subdivision and targeted repair");
        }

        // Prefix partition admission rejects both server-side filter failures
        // and overlapping pages, without changing the normal bulk contract.
        auto partitionResponse=[&](char letter){
            auto response=bulkFirst;
            response["query"]["results"]=Json::object();
            const std::string name=std::string(1,letter)+" Vendor";
            auto row=vendorRow;
            const auto key=name+"#vendor1";
            row["fulltext"]=key;
            row["printouts"]["Has vendor"][0]["fulltext"]=name;
            response["query"]["results"][key]=row;
            response["query"]["meta"]["offset"]=0;
            response["query"]["meta"]["count"]=1;
            response.erase("query-continue-offset");
            return response;
        };
        auto partitionRecord=[&](char letter,const Json& response){
            auto r=bulkRecord("vendor-partition-pilot",(std::string("~")+letter+"*").c_str(),0,older,response);
            r["prefix"]=std::string(1,letter);return r;
        };
        auto partitionRecords=Json::array({partitionRecord('A',partitionResponse('A')),
            partitionRecord('B',partitionResponse('B')),partitionRecord('S',partitionResponse('S'))});
        Save(input,partitionRecords);
        Check(!Run({"test","--verify-vendor-partition-pilot",input.string()}),"Valid disjoint vendor prefixes");
        partitionRecords[1]=partitionRecord('B',partitionResponse('A'));
        Save(input,partitionRecords);
        Check(Run({"test","--verify-vendor-partition-pilot",input.string()})==1,"Wrong vendor prefix rejected");
        partitionRecords[1]=partitionRecord('B',partitionResponse('B'));
        partitionRecords[1]["offset"]=50;
        Save(input,partitionRecords);
        Check(Run({"test","--verify-vendor-partition-pilot",input.string()})==1,"Wrong partition offset rejected");

        // Actual partition replay shares the canonical typed parser,
        // admits disjoint B/S groups and reports raw union coverage.
        auto fullPartitionRecord=[&](char letter,const Json& response){
            auto r=bulkRecord("vendor-partition-page",(std::string("~")+letter+"*").c_str(),0,older,response);
            r["prefixes"]=Json::array({std::string(1,letter)});return r;
        };
        auto fullPartitions=Json::array({fullPartitionRecord('B',partitionResponse('B')),
            fullPartitionRecord('S',partitionResponse('S'))});
        Save(input,fullPartitions);
        Check(!Run({"test","--replay",input.string(),(root/"partitioned-capture").string()}),
            "Actual partition replay");
        // New 200-row evidence must use an exact matching query and advance
        // by 200. Existing 50-row evidence above remains valid.
        auto wideRecord=[&](char letter,uint64_t offset,const Json& response){
            auto r=bulkRecord("vendor-partition-page",(std::string("~")+letter+"*").c_str(),offset,older,response);
            auto query=r.at("request_query").get<std::string>();
            query.replace(query.rfind("|limit=50"),9,"|limit=200");
            r["request_query"]=query;
            r["prefixes"]=Json::array({std::string(1,letter)});
            r["page_limit"]=200;return r;
        };
        auto widePage=partitionResponse('B');
        auto wideRow=widePage.at("query").at("results").begin().value();
        widePage["query"]["results"]=Json::object();
        for(unsigned i=0;i<200;++i){
            auto row=wideRow;
            const auto key=std::string("B Vendor#vendor")+std::to_string(i+100);
            row["fulltext"]=key;
            widePage["query"]["results"][key]=row;
        }
        widePage["query"]["meta"]["count"]=200;
        widePage["query-continue-offset"]=200;
        auto wideTail=partitionResponse('B');
        wideTail["query"]["meta"]["offset"]=200;
        auto wideRecords=Json::array({wideRecord('B',0,widePage),wideRecord('B',200,wideTail),
            wideRecord('S',0,partitionResponse('S'))});
        Save(input,wideRecords);
        const auto wideSeed=root/"partitioned-wide-capture";
        Check(!Run({"test","--replay",input.string(),wideSeed.string()}),"200-row partition replay");
        {
            const auto manifest=PublicSeed::ReadCandidateManifest(wideSeed/"manifest.json");
            const auto& report=manifest.at("observations").at("vendor_bulk").at("partition_capture");
            Check(report.at("page_limit")==200&&report.at("partition_pages")==3&&
                report.at("partition_unique_keys")==202&&report.at("groups_finished_or_capped")==2&&
                report.at("request_ceiling")==130&&report.at("group_row_ceiling")==4000,
                "200-row continuation and unchanged row ceilings");
        }
        // 400-row replay retains the source offset ceiling, not the old
        // artificial 4,000-offer group limit.
        auto largeRecord=[&](char letter,uint64_t offset,const Json& response){
            auto r=wideRecord(letter,offset,response);
            auto query=r.at("request_query").get<std::string>();
            query.replace(query.rfind("|limit=200"),10,"|limit=400");
            r["request_query"]=query;r["page_limit"]=400;return r;
        };
        auto largePage=widePage;
        for(unsigned i=300;i<500;++i){
            auto row=wideRow;
            const auto key=std::string("B Vendor#vendor")+std::to_string(i);
            row["fulltext"]=key;
            largePage["query"]["results"][key]=row;
        }
        largePage["query"]["meta"]["count"]=400;
        largePage["query-continue-offset"]=400;
        auto largeTail=partitionResponse('B');
        largeTail["query"]["meta"]["offset"]=400;
        Save(input,Json::array({largeRecord('B',0,largePage),largeRecord('B',400,largeTail),
            largeRecord('S',0,partitionResponse('S'))}));
        const auto largeSeed=root/"partitioned-large-capture";
        Check(!Run({"test","--replay",input.string(),largeSeed.string()}),"400-row partition replay");
        {
            const auto manifest=PublicSeed::ReadCandidateManifest(largeSeed/"manifest.json");
            const auto& report=manifest.at("observations").at("vendor_bulk").at("partition_capture");
            Check(report.at("page_limit")==400&&report.at("partition_pages")==3&&
                report.at("partition_unique_keys")==402&&report.at("groups_finished_or_capped")==2&&
                report.at("request_ceiling")==80&&report.at("group_row_ceiling").is_null()&&
                report.at("source_max_offset")==5000,"400-row policy and source offset ceiling");
        }
        // Multi-dataset replay uses the exact native query contract and
        // includes historic pages, diagnostics, and both new relationships.
        std::string revisionTitles;
        for(const auto& spec:WikiConsumers::Sources){
            if(!revisionTitles.empty())revisionTitles+='|';
            revisionTitles+=spec.title;
        }
        revisionTitles+="|Widget:Event timer/data.json|Template:Day of year index|Currency";
        const auto revisionQuery="action=query&format=json&formatversion=2&prop=revisions&rvprop=ids%7Ctimestamp%7Ccontent&rvslots=main&redirects=1&titles="+WikiReference::PercentEncode(revisionTitles);
        auto multiRecord=[&](const std::string& dataset,const Json& response,const std::string& query,
                const Json& prefixes=Json::array(),uint64_t offset=0,size_t limit=400,bool boundary=false){
            const auto body=response.dump();
            return Json{{"scope","wiki-collection-page"},{"dataset",dataset},{"prefixes",prefixes},
                {"offset",offset},{"page_limit",limit},{"boundary",boundary},{"request_query",query},
                {"observed_at",older},{"source_sha256",PublicSeed::Digest(body)},{"response",body}};
        };
        auto multiQuery=[](RefreshEngine::ReferenceDataset dataset,RefreshEngine::ScopeRole role,const std::string& property){
            const auto targeted=WikiReference::SmwQuery({dataset,role,"Fixture",0});
            const auto begin=targeted.find("]]"),end=targeted.rfind("|limit=");
            return "[["+property+"::+]]"+targeted.substr(begin+2,end-begin-2)+"|limit=400|offset=0";
        };
        auto revisionsRecord=multiRecord("revisions",Json{{"query",{{"pages",Json::array()}}}},revisionQuery,Json::array(),0,0);
        auto containerRecord=multiRecord("container",Json::parse(WikiFixtures::ContainerFixture),
            multiQuery(RefreshEngine::ReferenceDataset::Containers,RefreshEngine::ScopeRole::Child,"Contains item"));
        auto groupResponse=Json::parse(WikiFixtures::CollectionFixture);
        groupResponse.erase("query-continue-offset");
        auto groupRecord=multiRecord("collection",groupResponse,
            multiQuery(RefreshEngine::ReferenceDataset::Collections,RefreshEngine::ScopeRole::Group,"Is part of collection"));
        auto cRecord=largeRecord('C',0,partitionResponse('C'));
        cRecord["scope"]="wiki-collection-page";cRecord["dataset"]="vendor";cRecord["boundary"]=false;
        auto mixed=wideRecords;
        mixed.push_back(revisionsRecord);mixed.push_back(containerRecord);mixed.push_back(groupRecord);mixed.push_back(cRecord);
        Save(input,mixed);
        const auto mixedSeed=root/"multi-reference";
        Check(!Run({"test","--replay",input.string(),mixedSeed.string()}),"Actual multi-dataset replay");
        {
            const auto manifest=PublicSeed::ReadCandidateManifest(mixedSeed/"manifest.json");
            const auto& observations=manifest.at("observations");
            Check(observations.at("container_bulk").at("qualified")==1&&
                observations.at("collection_bulk").at("qualified")==1&&
                observations.at("collection_capture").at("accepted_pages")==4,
                "Independent container, collection, revision and vendor coverage");
            Check(observations.at("collection_capture").at("plan_traversed")==false&&
                observations.at("collection_capture").at("prefix_namespace_exhaustive")==false,
                "Partial traversal cannot claim complete coverage");
            Cache::WikiCacheConnection db((mixedSeed/"public_wiki.db").string(),Mode::ReadOnly,Journal::Delete);
            Check(db.Scalar("SELECT count(*) FROM wiki_relationship WHERE kind=1")==1&&
                db.Scalar("SELECT count(*) FROM wiki_relationship WHERE kind=2")==1,
                "Actual native container and collection rows persisted");
        }
        // Explicit journal transition, not silent reinterpretation of old pages.
        auto modern=mixed;
        modern.insert(modern.begin()+wideRecords.size(),Json{{"scope","wiki-collection-case-policy"},
            {"case_policy",2},{"mode","fresh"},{"observed_at",older}});
        for(size_t i=wideRecords.size()+1;i<modern.size();++i)modern[i]["case_policy"]=2;
        Save(input,modern);
        Check(!Run({"test","--replay",input.string(),(root/"case-policy-fresh").string()}),
            "Fresh explicit case policy replays across all three datasets");
        auto freshPolicy=modern;
        freshPolicy[wideRecords.size()]["exclude_leading_space"]=true;
        Save(input,freshPolicy);
        const auto freshPolicySeed=root/"leading-space-policy-fresh";
        Check(!Run({"test","--replay",input.string(),freshPolicySeed.string()}),
            "Journaled fresh leading-space policy survives replay");
        Check(PublicSeed::ReadCandidateManifest(freshPolicySeed/"manifest.json").at("observations")
            .at("collection_capture").at("exclude_leading_space")==true,
            "Fresh prefix policy retained in qualification evidence");
        modern[wideRecords.size()]["mode"]="repair";
        Save(input,modern);
        Check(Run({"test","--replay",input.string(),(root/"case-policy-premature").string()})==1,
            "Repair cannot silently replace an unfinished historical traversal");
        // A continuation inherits only a verified historical boundary. A
        // diagnostic read never adds or restamps the previous offer.
        auto boundary=wideRecord('B',0,widePage);
        boundary["scope"]="wiki-collection-page";boundary["dataset"]="vendor";boundary["boundary"]=true;
        auto resumed=Json::array({wideRecord('B',0,widePage),revisionsRecord,containerRecord,groupRecord,boundary});
        Save(input,resumed);
        const auto multiResumedSeed=root/"multi-resumed";
        Check(!Run({"test","--replay",input.string(),multiResumedSeed.string()}),"Verified historical boundary replay");
        {
            const auto manifest=PublicSeed::ReadCandidateManifest(multiResumedSeed/"manifest.json");
            const auto& capture=manifest.at("observations").at("collection_capture");
            Check(capture.at("diagnostic_boundaries")==1&&
                capture.at("scope_states").at("vendor:[\"B\"]").at("offset")==200,
                "Exact prior continuation retained");
        }
        auto wrongBoundary=boundary;
        wrongBoundary["request_query"]="changed";
        resumed.back()=wrongBoundary;Save(input,resumed);
        Check(Run({"test","--replay",input.string(),(root/"multi-invalid").string()})==1,
            "Unapproved continuation rejected");
        // A failed vendor scope may be deferred once, with the identical
        // offset revisited after three positive independent vendor pages.
        auto collectionVendor=[&](char letter,uint64_t offset,const Json& response){
            auto record=largeRecord(letter,offset,response);
            record["scope"]="wiki-collection-page";record["dataset"]="vendor";record["boundary"]=false;
            return record;
        };
        auto deferral=cRecord;
        deferral.erase("response");deferral.erase("source_sha256");
        deferral["scope"]="wiki-collection-deferral";deferral["reason"]="transport_or_http";
        deferral["http_status"]=403;deferral["consecutive_failures"]=3;
        deferral["explicit_denial"]=false;deferral["retry_header_present"]=false;
        deferral["retry_after"]=0;deferral["not_before"]=older;deferral["deferred_at"]=older+60;
        auto deferReplay=wideRecords;
        deferReplay.push_back(revisionsRecord);deferReplay.push_back(containerRecord);deferReplay.push_back(groupRecord);
        deferReplay.push_back(deferral);
        for(char letter:{'M','T','R'})deferReplay.push_back(collectionVendor(letter,0,partitionResponse(letter)));
        deferReplay.push_back(cRecord);
        Save(input,deferReplay);
        const auto deferredSeed=root/"multi-deferred";
        Check(!Run({"test","--replay",input.string(),deferredSeed.string()}),"Deferral followed by exact scheduled revisit");
        {
            const auto capture=PublicSeed::ReadCandidateManifest(deferredSeed/"manifest.json").at("observations").at("collection_capture");
            Check(capture.at("deferral").at("revisit_scheduled")==true&&
                capture.at("deferral").at("good_pages_before_revisit")==3&&
                capture.at("scope_states").at("vendor:[\"C\"]").at("state")=="terminal",
                "Revisit after three good vendor pages, original cursor consumed");
        }
        auto secondDeferral=deferral;
        const auto dRecord=collectionVendor('D',0,partitionResponse('D'));
        for(const char* key:{"prefixes","offset","page_limit","boundary","request_query"})secondDeferral[key]=dRecord.at(key);
        deferReplay.push_back(secondDeferral);Save(input,deferReplay);
        Check(Run({"test","--replay",input.string(),(root/"multi-second-deferral").string()})==1,
            "A second exhausted scope cannot defer");
        deferReplay.erase(deferReplay.size()-1);
        auto deniedDeferral=deferral;deniedDeferral["explicit_denial"]=true;
        deferReplay[wideRecords.size()+3]=deniedDeferral;Save(input,deferReplay);
        Check(Run({"test","--replay",input.string(),(root/"multi-denied-deferral").string()})==1,
            "Explicit permission denial cannot defer");
        auto headerDeferral=deferral;headerDeferral["retry_header_present"]=true;
        deferReplay[wideRecords.size()+3]=headerDeferral;Save(input,deferReplay);
        Check(Run({"test","--replay",input.string(),(root/"multi-header-deferral").string()})==1,
            "Server cooldown response cannot defer");
        auto earlyDeferral=deferral;earlyDeferral["deferred_at"]=older+59;
        deferReplay[wideRecords.size()+3]=earlyDeferral;Save(input,deferReplay);
        Check(Run({"test","--replay",input.string(),(root/"multi-early-deferral").string()})==1,
            "Deferral requires quiet interval");
        // New policy counts deferrals independently for each partition.
        // Two exhausted queries with no valid page between are terminal.
        auto modernDeferral=[&](char letter,bool park=false){
            auto record=collectionVendor(letter,0,partitionResponse(letter));
            record.erase("response");record.erase("source_sha256");
            for(const auto& field:deferral.items())
                if(!record.contains(field.key()))record[field.key()]=field.value();
            record["scope"]=park?"wiki-collection-park":"wiki-collection-deferral";
            record["retry_policy"]=2;record["consecutive_failures"]=5;record["hard_failure"]=false;
            return record;
        };
        auto policyReplay=wideRecords;
        policyReplay.push_back(revisionsRecord);policyReplay.push_back(containerRecord);policyReplay.push_back(groupRecord);
        policyReplay.push_back(modernDeferral('C'));
        auto circuitReplay=policyReplay;circuitReplay.push_back(modernDeferral('M'));
        Save(input,circuitReplay);
        Check(Run({"test","--replay",input.string(),(root/"multi-circuit-breaker").string()})==1,
            "Second exhausted query without intervening valid page cannot defer");
        policyReplay.push_back(collectionVendor('M',0,partitionResponse('M')));
        policyReplay.push_back(modernDeferral('T'));
        for(char letter:{'R','D'})policyReplay.push_back(collectionVendor(letter,0,partitionResponse(letter)));
        policyReplay.push_back(modernDeferral('C'));
        for(char letter:{'E','T','F'})policyReplay.push_back(collectionVendor(letter,0,partitionResponse(letter)));
        policyReplay.push_back(modernDeferral('C'));
        for(char letter:{'G','H','I'})policyReplay.push_back(collectionVendor(letter,0,partitionResponse(letter)));
        policyReplay.push_back(modernDeferral('C',true));
        policyReplay.push_back(collectionVendor('K',0,partitionResponse('K')));
        Save(input,policyReplay);
        const auto policySeed=root/"multi-partition-deferrals";
        Check(!Run({"test","--replay",input.string(),policySeed.string()}),"Independent partition budgets and park exhausted cursor");
        {
            const auto capture=PublicSeed::ReadCandidateManifest(policySeed/"manifest.json").at("observations").at("collection_capture");
            Check(capture.at("partition_deferral_counts").at("vendor:[\"C\"]")==3&&
                capture.at("partition_deferral_counts").at("vendor:[\"T\"]")==1&&
                capture.at("parked_scopes")==1&&capture.at("plan_traversed")==false&&
                capture.at("scope_states").at("vendor:[\"C\"]").at("state")=="parked_incomplete"&&
                capture.at("scope_states").at("vendor:[\"K\"]").at("state")=="terminal",
                "Exhausted C does not consume T budget or block K");
        }
        auto wrongPark=policyReplay;
        wrongPark[wideRecords.size()+3]=modernDeferral('C',true);
        Save(input,wrongPark);
        Check(Run({"test","--replay",input.string(),(root/"multi-premature-park").string()})==1,
            "Cannot park before three deferrals");
        // Repair one exact retained G gap after the entire prior plan. The
        // unsupported Gem Store row must not suppress neighboring typed offers
        // or block the next page; do not modify historical gap bytes.
        auto gapReplay=wideRecords;
        for(const auto& record:{revisionsRecord,containerRecord,groupRecord})gapReplay.push_back(record);
        auto gFirst=partitionResponse('G');
        const auto gRow=gFirst.at("query").at("results").begin().value();
        auto gPage=[&](unsigned start){
            auto response=gFirst;
            response["query"]["results"]=Json::object();
            for(unsigned i=start;i<start+400;++i){
                auto row=gRow;
                const auto key="G Vendor#vendor"+std::to_string(i+1);
                row["fulltext"]=key;
                response["query"]["results"][key]=row;
            }
            response["query"]["meta"]["offset"]=start;
            response["query"]["meta"]["count"]=400;
            response["query-continue-offset"]=start+400;
            return response;
        };
        auto gGapPage=gPage(400);
        gGapPage["query"]["results"].erase("G Vendor#vendor401");
        auto unanchoredRow=gRow;
        unanchoredRow["fulltext"]="Gem Store/data (historical)#gemstore1";
        unanchoredRow["printouts"]["Has vendor"][0]["fulltext"]="Gem Store/historical";
        gGapPage["query"]["results"]["Gem Store/data (historical)#gemstore1"]=unanchoredRow;
        auto gGap=collectionVendor('G',400,gGapPage);
        gGap["scope"]="wiki-collection-gap";gGap["reason"]="source_contract_rejected";
        auto emptyVendor=[&](const WikiSeedHost::VendorPrefixGroup& group){
            auto response=partitionResponse(group.front().front());
            response["query"]["results"]=Json::object();
            response["query"]["meta"]["count"]=0;
            auto rec=collectionVendor(group.front().front(),0,response);
            auto query=rec.at("request_query").get<std::string>();
            const auto start=query.find("[[Has vendor::"),end=query.find("]]",start);
            Check(start!=std::string::npos&&end!=std::string::npos,"Fixture vendor query");
            query.replace(start,end+2-start,WikiSeedHost::VendorPartitionPredicate(group,"Has vendor",true));
            rec["prefixes"]=group;rec["request_query"]=query;
            return rec;
        };
        for(const auto& group:WikiSeedHost::VendorPartitionPlan()){
            if(group.front().size()!=1||group==WikiSeedHost::VendorPrefixGroup{"B"}||group==WikiSeedHost::VendorPrefixGroup{"S"})continue;
            if(group==WikiSeedHost::VendorPrefixGroup{"G"})gapReplay.push_back(collectionVendor('G',0,gPage(0)));
            else gapReplay.push_back(emptyVendor(group));
        }
        gapReplay.push_back(emptyVendor({"A"}));
        gapReplay.push_back(gGap); // continuation follows the other queued groups
        gapReplay.push_back(Json{{"scope","wiki-collection-case-policy"},{"case_policy",2},{"mode","repair"},{"observed_at",older}});
        auto recoveredGap=gGap;recoveredGap["scope"]="wiki-collection-vendor-gap-repair";
        gapReplay.push_back(recoveredGap);
        auto gTail=partitionResponse('G');
        gTail["query"]["results"]=Json::object();
        auto tailRow=gRow;tailRow["fulltext"]="G Vendor#vendor801";
        gTail["query"]["results"]["G Vendor#vendor801"]=tailRow;
        gTail["query"]["meta"]["offset"]=800;
        auto tail=collectionVendor('G',800,gTail);tail["case_policy"]=2;
        gapReplay.push_back(tail);
        Save(input,gapReplay);
        const auto repairedSeed=root/"vendor-g-gap-repair";
        Check(!Run({"test","--replay",input.string(),repairedSeed.string()}),"Recover exact retained G page and continue from offset 800");
        {
            const auto report=PublicSeed::ReadCandidateManifest(repairedSeed/"manifest.json").at("observations");
            const auto& capture=report.at("collection_capture");
            Check(capture.at("vendor_g_gap_recovered")==true&&capture.at("source_gaps")==0&&
                capture.at("plan_traversed")==true&&capture.at("scope_states").at("vendor:[\"G\"]").at("keys")==801,
                "Recovered raw coverage, no unrelated pending scopes");
            const auto& pages=report.at("vendor_bulk").at("pages");
            bool found=false;
            for(const auto& page:pages)if(page.at("scope")=="wiki-collection-vendor-gap-repair"){
                Check(page.at("observed_at")==older&&page.at("rows")==400&&page.at("qualified_new")==399,
                    "Qualified neighboring rows and original observation age");
                found=true;
            }
            Check(found,"Recovered page must reach typed replay");
        }
        auto forged=gapReplay;
        forged[forged.size()-2]["observed_at"]=older+1;
        Save(input,forged);
        Check(Run({"test","--replay",input.string(),(root/"vendor-g-gap-forged").string()})==1,"Repair cannot restamp retained evidence");
        forged=gapReplay;forged.push_back(recoveredGap);Save(input,forged);
        Check(Run({"test","--replay",input.string(),(root/"vendor-g-gap-repeat").string()})==1,"Cannot repair the same gap twice");

        // Plan's fixed groups cannot overlap even across group boundaries.
        WikiSeedHost::VendorPrefixGroup seenPrefixes;
        for(const auto& group:WikiSeedHost::VendorPartitionPlan()){
            WikiSeedHost::ValidateVendorPrefixGroup(group);
            for(const auto& prefix:group){
                for(const auto& prior:seenPrefixes)
                    Check(!WikiSeedHost::VendorPrefixStarts(prefix,prior)&&
                        !WikiSeedHost::VendorPrefixStarts(prior,prefix),"Partition plan overlap");
                seenPrefixes.push_back(prefix);
            }
        }

        // Actual retained pilot wire, no pre-mapped identity record.
        const auto automatic=root/"automatic-costs";
        replay(payload,older);
        Check(!Run({"test","--replay",input.string(),automatic.string(),"--identity-catalog",catalog.string()}),
            "Automatic local source corroboration in native replay");
        {
            Cache::WikiCacheConnection db((automatic/"public_wiki.db").string(),Mode::ReadOnly,Journal::Delete);
            Check(db.Scalar("SELECT count(*) FROM wiki_relationship_cost WHERE reference='Coin' AND mapped_type=3 AND mapped_id=1")==1&&
                db.Scalar("SELECT count(*) FROM wiki_relationship_cost WHERE reference='Magnetite Shard' AND mapped_id IS NULL")==1&&
                db.Scalar("SELECT mapped_at FROM wiki_relationship_cost WHERE reference='Coin'")==older,
                "Documented copper Coin admitted without guessing other costs or restamping");
        }
        auto proof=[](const char* ref,const char* type,uint32_t id,const char* name,const char* source){
            return Json{{"reference",ref},{"type",type},{"id",id},{"name",name},{"units","canonical"},{"source",source}};
        };
        auto coin=proof("Coin","currency",1,"Coin","https://wiki.guildwars2.com/wiki/Guild_Wars_2_Wiki:NPC_formatting");
        auto shard=proof("Magnetite Shard","currency",28,"Magnetite Shard","https://wiki.guildwars2.com/wiki/Magnetite_Shard");
        const auto context=[](int64_t amount){return Json{{"vendor","Basic Magnetite Exchange Operative"},
            {"sold_item","Chest of Raider's One-Handed Weapons"},{"source_key","Basic Magnetite Exchange Operative#vendor15"},
            {"amount",amount}};};
        coin["offer"]=context(150000);shard["offer"]=context(250);
        auto itemProof=proof("Obsidian Shards","item",19925,"Obsidian Shard","https://wiki.guildwars2.com/wiki/Obsidian_Shard");
        // The extra cost is a labelled synthetic test of contract-wide
        // proof and a reviewed plural alias, not a new source assertion.
        auto observed=payload;
        auto& costRows=observed["query"]["results"].begin().value()["printouts"]["Has item cost"];
        auto extra=costRows[0];extra["Has item currency"]["item"]=Json::array({"Obsidian Shards"});
        extra["Has item value"]["item"]=Json::array({"3"});costRows.push_back(extra);
        auto gold=extra;gold["Has item currency"]["item"]=Json::array({"Gold"});costRows.push_back(gold);
        auto badUnit=proof("Gold","currency",1,"Coin","https://wiki.guildwars2.com/wiki/Coin");badUnit["units"]="gold";
        auto badId=proof("Obsidian Shards","currency",19925,"Obsidian Shard","https://wiki.guildwars2.com/wiki/Obsidian_Shard");
        auto missing=proof("Unknown resource","item",123456,"Unknown resource","https://wiki.guildwars2.com/wiki/Unknown_resource");
        const auto identityResponse=Json{{"catalog_sha256",catalogDigest},
            {"identities",Json::array({coin,shard,itemProof,badUnit,badId,missing,Json::object()})}};
        const auto sourceObservations=Json::array({
            {{"scope","cost-identities"},{"observed_at",newer},{"response",identityResponse}},
            {{"scope","vendor"},{"offset",0},{"observed_at",older},{"response",observed}}
        });
        Save(input,sourceObservations);
        Check(!Run({"test","--replay",input.string(),qualified.string(),"--identity-catalog",catalog.string()}),
            "Reviewed source evidence through native generator");
        {
            Cache::WikiCacheConnection db((qualified/"public_wiki.db").string(),Mode::ReadOnly,Journal::Delete);
            Check(db.Scalar("SELECT count(*) FROM wiki_relationship_cost WHERE mapped_id IS NOT NULL")==3,
                "Typed wallet and inventory evidence admitted, unknown denomination retained");
            Check(db.Scalar("SELECT mapped_id FROM wiki_relationship_cost WHERE reference='Coin'")==1&&
                db.Scalar("SELECT mapped_id FROM wiki_relationship_cost WHERE reference='Magnetite Shard'")==28&&
                db.Scalar("SELECT mapped_id FROM wiki_relationship_cost WHERE reference='Obsidian Shards' AND mapped_type=0")==19925,
                "Typed evidence and reviewed alias rather than a name join");
            Check(db.Scalar("SELECT count(*) FROM wiki_relationship_cost WHERE reference='Gold' AND mapped_id IS NULL")==1&&
                db.Scalar("SELECT min(observed) FROM wiki_relationship_cost")==older&&
                db.Scalar("SELECT min(mapped_at) FROM wiki_relationship_cost WHERE mapped_id IS NOT NULL")==newer,
                "Economic age and identity observation remain independent");
        }
        // Development-only, reduced literal source structure. Actual
        // Currency article class and Gold denomination evidence are retained
        // in wiki_d1_source_evidence.json; these regression clocks and the
        // synthetic Gold component in the pilot offer are not live evidence.
        const auto normalized=root/"normalized-costs";
        auto normalizedObservations=sourceObservations;
        auto& normalizedProof=normalizedObservations[0]["response"];
        auto walletShard=shard;
        walletShard["type"]="wallet";walletShard.erase("id");
        auto money=badUnit;money["units"]="gold-coins";money["offer"]=context(3);
        normalizedProof["identities"]=Json::array({coin,walletShard,itemProof,money});
        const std::string walletSource="== Wallet currencies ==\n=== Raids ===\n* {{token|Magnetite Shard}} [[Magnetite Shard]]s — Wallet resource.\n== Tokens ==\n* [[Obsidian Shard]] — Inventory.\n";
        normalizedProof["wallet_source"]={{"query",{{"pages",Json::array({
            {{"title","Currency"},{"pageid",11880},{"ns",0},{"revisions",Json::array({
                {{"revid",3180010},{"slots",{{"main",{{"content",walletSource}}}}}}
            })}}
        })}}}};
        Save(input,normalizedObservations);
        Check(!Run({"test","--replay",input.string(),normalized.string(),"--identity-catalog",catalog.string()}),
            "Reviewed wallet class interpreter and canonical units through seed replay");
        {
            Cache::WikiCacheConnection db((normalized/"public_wiki.db").string(),Mode::ReadOnly,Journal::Delete);
            Check(db.Scalar("SELECT count(*) FROM wiki_relationship_cost WHERE mapped_id IS NOT NULL")==4&&
                db.Scalar("SELECT mapped_id FROM wiki_relationship_cost WHERE reference='Magnetite Shard'")==28&&
                db.Scalar("SELECT unit_multiplier FROM wiki_relationship_cost WHERE reference='Gold'")==10000&&
                db.Scalar("SELECT amount FROM wiki_relationship_cost WHERE reference='Gold'")==3&&
                db.Scalar("SELECT observed FROM wiki_relationship_cost WHERE reference='Gold'")==older,
                "Class-resolved typed ID, canonical conversion factor and raw age preserved");
        }
        // The normal revision replay path now qualifies the representative
        // raid wallet automatically, with no cost-identities record.
        const auto autoClass=root/"automatic-wallet-class";
        auto automaticWire=payload;
        automaticWire["query"]["printrequests"].push_back({{"label","Has daily purchase cap"},{"key","Has_daily_purchase_cap"},{"typeid","_num"},{"mode",1}});
        automaticWire["query"]["results"].begin().value()["printouts"]["Has daily purchase cap"]=Json::array({3});
        Save(input,Json::array({
            {{"scope","revisions"},{"observed_at",newer},{"response",normalizedProof.at("wallet_source")}},
            {{"scope","vendor"},{"offset",0},{"observed_at",older},{"response",automaticWire}}
        }));
        Check(!Run({"test","--replay",input.string(),autoClass.string(),"--identity-catalog",catalog.string()}),
            "Automatic wallet class acquisition in native replay");
        {
            Cache::WikiCacheConnection db((autoClass/"public_wiki.db").string(),Mode::ReadOnly,Journal::Delete);
            Check(db.Scalar("SELECT count(*) FROM wiki_relationship_cost WHERE mapped_id IS NOT NULL")==2&&
                db.Scalar("SELECT mapped_id FROM wiki_relationship_cost WHERE reference='Magnetite Shard'")==28&&
                db.Scalar("SELECT observed FROM wiki_relationship_restriction WHERE field=9")==older&&
                db.Scalar("SELECT count(*) FROM wiki_relationship_wallet_resource WHERE canonical='Magnetite Shard'")==2,
                "Class and restriction persisted without per-offer reviewed proof");
        }
        {
            const auto home=root/"automatic-wallet-home";
            const auto stage=home/"public-seed";
            fs::create_directories(stage);
            fs::copy_file(autoClass/"public_wiki.db",stage/"public_wiki.db");
#ifdef AE_WIKI_STARTUP_REGRESSION
            Check(WikiSeed::Initialize(home,nullptr)==PublicSeed::InstallResult::Installed,"Startup import of automatic class and restriction");
            Cache::WikiCacheConnection db((home/"cache"/"public_wiki.db").string(),Mode::ReadOnly);
#else
            Cache::WikiCacheConnection db((home/"target.db").string(),Mode::Create,Journal::Delete);
            WikiSeed::Import(db,stage/"public_wiki.db");
#endif
            Check(db.Scalar("SELECT count(*) FROM wiki_relationship_wallet_resource")==2&&
                db.Scalar("SELECT count(*) FROM wiki_relationship_restriction WHERE value='3'")==1&&
                db.Scalar("SELECT count(*) FROM wiki_relationship_cost WHERE mapped_id IS NOT NULL")==2,
                "Automatic class, typed costs and restriction survive actual seed import");
        }
        Save(input,sourceObservations);
        const auto unavailable=root/"unavailable-costs",conflicting=root/"conflicting-costs";
        Check(!Run({"test","--replay",input.string(),unavailable.string()}),"Missing catalog retains raw vendor evidence");
        {
            Cache::WikiCacheConnection db((unavailable/"public_wiki.db").string(),Mode::ReadOnly,Journal::Delete);
            Check(db.Scalar("SELECT count(*) FROM wiki_relationship_cost")==4&&
                db.Scalar("SELECT count(*) FROM wiki_relationship_cost WHERE mapped_id IS NOT NULL")==0,
                "Unavailable proof cannot discard economics or fabricate mappings");
        }
        auto conflictObservations=sourceObservations;
        auto& proofs=conflictObservations[0]["response"]["identities"];
        auto contradictory=coin;contradictory["id"]=28;contradictory["name"]="Magnetite Shard";proofs.push_back(contradictory);
        Save(input,conflictObservations);
        Check(!Run({"test","--replay",input.string(),conflicting.string(),"--identity-catalog",catalog.string()}),
            "Conflicting proof does not discard independent source facts");
        {
            Cache::WikiCacheConnection db((conflicting/"public_wiki.db").string(),Mode::ReadOnly,Journal::Delete);
            Check(db.Scalar("SELECT count(*) FROM wiki_relationship_cost WHERE reference='Coin' AND mapped_id IS NULL")==1&&
                db.Scalar("SELECT count(*) FROM wiki_relationship_cost WHERE mapped_id IS NOT NULL")==2,
                "Conflicting context unresolved, valid neighboring identities survive");
        }
        {
            const auto home=root/"qualified-costs-home";
            const auto stage=home/"public-seed";
            fs::create_directories(stage);
            fs::copy_file(qualified/"public_wiki.db",stage/"public_wiki.db");
#ifdef AE_WIKI_STARTUP_REGRESSION
            Check(WikiSeed::Initialize(home,nullptr)==PublicSeed::InstallResult::Installed,"Actual startup import of reviewed identities");
            Cache::WikiCacheConnection db((home/"cache"/"public_wiki.db").string(),Mode::ReadOnly);
            Check(db.Scalar("SELECT count(*) FROM wiki_relationship_cost WHERE mapped_id IS NOT NULL")==3,
                "Startup retains reviewed identities and unresolved amount evidence");
#else
            Cache::WikiCacheConnection db((home/"target.db").string(),Mode::Create,Journal::Delete);
            WikiSeed::Import(db,stage/"public_wiki.db");
            Check(db.Scalar("SELECT count(*) FROM wiki_relationship_cost WHERE mapped_id IS NOT NULL")==3,
                "Typed seed import retains reviewed identities");
#endif
        }
        Save(empty,Json::array());
        Check(Run({"test","--refresh-replay",baseline.string(),empty.string(),unchanged.string()})==3&&
            !fs::exists(unchanged),"Unavailable scope retains verified baseline");
        replay(payload,older-1);
        Check(Run({"test","--refresh-replay",baseline.string(),input.string(),unchanged.string()})==3&&
            !fs::exists(unchanged),"Stale replay cannot manufacture a new candidate from rewritten SQLite pages");
        auto revision=[](const char* title,int id,int ns,const Json& stamp,const std::string& text){
            return Json{{"title",title},{"pageid",id},{"ns",ns},{"revisions",Json::array({
                {{"revid",stamp},{"slots",{{"main",{{"content",text}}}}}}})}};
        };
        const std::string raid=
            "{{#switch: $set\n| 1 = [[Daily Raid Bounties#Raid Bounty: Gorseval|Raid Bounty:]] [[Spirit Vale#Gorseval the Multifarious|Gorseval]]\n}}\n"
            "{{#switch: $set\n| 1 = [[Daily Raid Bounties#Raid Bounty: Guard|Raid Bounty:]] [[Training hall]]\n}}\n"
            "{{#switch: $set\n| 1 = [[Daily Raid Bounties#Raid Bounty: Unknown|wrong label]] [[Another page]]\n}}\n"
            "{{#switch: $set\n| 1 = [[Daily Raid Bounties#Raid Bounty: Twin|Raid Bounty:]] [[Training hall]]\n}}\n";
        const auto revisionPages=Json::array({
            revision("Template:Daily Raid Bounties",412854,10,3222810,raid),
            revision("Template:Daily Fractal Schedule",200492,10,Json("invalid"),"invalid"),
            revision("Template:Fractal info",276231,10,3195627,
                "| Aetherblade = 14,45,65,92\n| 14 | 45 | 65 | 92 = Aetherblade\n"),
            revision("Widget:Event timer/data.json",386688,274,3217039,
                R"({"events":{"core-wb":{"segments":{"1":{"name":"Fire Elemental","chatlink":"[&BEcAAAA=]"}}}}})")
        });
        Save(input,Json::array({{{"scope","revisions"},{"observed_at",older},
            {"response",{{"query",{{"pages",revisionPages}}}}}}}));
        const auto references=root/"references";
        Check(!Run({"test","--replay",input.string(),references.string()}),"Reference replay survives malformed neighbor");
        const auto referenceCoverage=WikiSeed::Verify(references/"public_wiki.db");
        Check(referenceCoverage.rotations==7&&referenceCoverage.events==1&&referenceCoverage.timers==0,
            "Independent raid, scale and destination fields are retained without coherent coverage");
        {
            Cache::WikiCacheConnection qualified((references/"public_wiki.db").string(),Mode::ReadOnly,Journal::Delete);
            auto name=qualified.Prepare("SELECT name FROM wiki_rotation_fact WHERE dataset='raid_bounties' AND row_index=0 AND slot=0");
            Check(name.Step()&&name.Text(0)=="Gorseval","The encounter target is separate from the bounty name");
            Check(qualified.Scalar("SELECT count(*) FROM wiki_raid_rotation")==0,"Unanchored raid data cannot become a coherent rotation");
        }
#ifdef AE_WIKI_STARTUP_REGRESSION
        const auto partialSeed=root/"partial-events",combinedSeed=root/"combined-events";
        auto eventReplay=[&](int64_t stamp,bool ambiguous){
            auto raw=Json::parse(R"JSON({
                "events":{"core-wb":{
                    "segments":{
                        "0":{"name":"Downtime"},
                        "1":{"name":"Fire Elemental","chatlink":"[&BEcAAAA=]"},
                        "2":{"name":"Megadestroyer","chatlink":"[&BEgAAAA=]"},
                        "3":{"name":"Claw of Jormag","chatlink":"[&BEgAAAA=]"}
                    },
                    "sequences":{"partial":[],"pattern":[
                        {"r":0,"d":7},{"r":2,"d":4},{"r":1,"d":1},{"r":0,"d":108}
                    ]}
                }}
            })JSON");
            if(ambiguous){
                auto& segments=raw["events"]["core-wb"]["segments"];
                segments[""]={{"name","Fire Elemental"}};
                segments["1"]["chatlink"]="[&BEgAAAA=]";
                raw["events"]["core-wb"]["sequences"]["pattern"][0]["d"]=8;
                raw["events"]["core-wb"]["sequences"]["pattern"][3]["d"]=107;
            }
            Save(input,Json::array({{{"scope","revisions"},{"observed_at",stamp},{"response",{{"query",{{"pages",Json::array({
                revision("Widget:Event timer/data.json",386688,274,3217039+(ambiguous?1:0),raw.dump())
            })}}}}}}}));
        };
        eventReplay(older,false);
        Check(!Run({"test","--replay",input.string(),partialSeed.string()}),"Generate older qualified partial events");
        eventReplay(newer,true);
        const auto ambiguousSeed=root/"ambiguous-events";
        Check(!Run({"test","--replay",input.string(),ambiguousSeed.string()}),"Generate ambiguity and its valid neighbors");
        Check(!Run({"test","--refresh-replay",partialSeed.string(),input.string(),combinedSeed.string()}),
            "Ambiguous replay retains independently classified prior facts");
        WikiEvents::Snapshot fallback;
        fallback.verified=fallback.observed=older-200;
        for(const auto& phase:WikiEvents::PhaseIdentities){
            fallback.timers.emplace(phase.label,std::vector<int>{0});
            fallback.evidence.emplace(phase.label,WikiEvents::BaselineEvidence(phase,fallback.verified));
        }
        for(const auto& candidate:{ambiguousSeed,combinedSeed}){
            const auto home=root/(candidate.filename().string()+"-home");
            const auto stage=home/"public-seed";
            fs::create_directories(stage);
            fs::copy_file(candidate/"public_wiki.db",stage/"public_wiki.db");
            Check(WikiSeed::Initialize(home,&fallback)==PublicSeed::InstallResult::Installed,
                "The actual startup entry point consumes the generated Wiki seed");
            Check(!fs::exists(home/"cache"/"public_anet.db")&&!fs::exists(stage),"Wiki startup isolates and cleans staging");
            Cache::WikiCacheConnection db((home/"cache"/"public_wiki.db").string(),Mode::Existing);
            const auto imported=WikiEvents::ReadStored(db,WikiSeed::Now());
            const auto changes=db.Scalar("SELECT total_changes()");
            const auto generation=Cache::WikiRelationshipGeneration();
            WikiSeed::Import(db,candidate/"public_wiki.db",{},&fallback);
            Check(db.Scalar("SELECT total_changes()")==changes&&Cache::WikiRelationshipGeneration()==generation,
                "Repeating classified partial event seed writes no rows or relationship invalidations");
            Check(WikiEvents::SamePersistedSnapshot(imported,WikiEvents::ReadStored(db,WikiSeed::Now())),
                "Repeat retained every event field and original timestamp");
            auto changed=imported;changed.timers.begin()->second={1};
            if(changed.timers==imported.timers)changed.timers.begin()->second={2};
            Check(!WikiEvents::SamePersistedSnapshot(imported,changed),"Equal-age changed schedule must not skip persistence");
            changed=imported;changed.legacy=true;
            Check(!WikiEvents::SamePersistedSnapshot(imported,changed),"Legacy evidence must be repaired");
            const auto& fire=imported.evidence.at("Fire Elemental");
            Check(db.Scalar(("SELECT count(*) FROM wiki_event_discovery WHERE source_name='Fire Elemental' AND destination_at="+
                std::to_string(newer)).c_str())==1,"Raw discovery survives a malformed duplicate identity");
            Check(imported.verified==fallback.verified&&!imported.complete&&
                imported.evidence.at("Megadestroyer").verified==newer&&imported.timers.at("Megadestroyer").front()==8,
                "Valid neighboring timer overlays without complete promotion");
            const auto& claw=imported.evidence.at("Claw of Jormag");
            Check(claw.verified==fallback.verified&&claw.destinationVerified==newer&&claw.location==72,
                "Destination-only field is applied independently");
            if(candidate==ambiguousSeed)
                Check(fire.verified==fallback.verified&&!fire.chatlink&&imported.timers.at("Fire Elemental")==std::vector<int>{0},
                    "A vanished malformed duplicate cannot admit its timer or link at startup");
            else
                Check(fire.verified==older&&fire.destinationVerified==older&&fire.location==71&&
                    imported.timers.at("Fire Elemental").front()==11,"New ambiguous evidence cannot replace older qualified fields");
        }
#endif
        auto& results=payload["query"]["results"];
        auto& offer=results.begin().value()["printouts"];
        offer.erase("Has item cost");
        results["Broken neighbor"]=Json::object();
        payload["query"]["meta"]["count"]=2;
        replay(payload,newer);
        Check(!Run({"test","--refresh-replay",baseline.string(),input.string(),result.string(),"--difference-report"}),
            "Partial refresh");
        Cache::WikiCacheConnection installed(target.string(),Mode::Create,Journal::Delete);
        WikiSeed::Import(installed,result/"public_wiki.db");
        Check(installed.Scalar("SELECT count(*) FROM wiki_relationship")==1,"Vendor identity retained");
        Check(installed.Scalar("SELECT max(observed) FROM wiki_relationship")==newer,"New qualified observation");
        Check(installed.Scalar("SELECT count(*) FROM wiki_relationship_cost")==2&&
            installed.Scalar("SELECT min(observed) FROM wiki_relationship_cost")==older,"Prior paired costs and age retained");
        // Real generator/import path retained the captured wire amounts.
        // Synthetic independently qualified token proof is an explicit
        // association input, not a fact claimed by the wire response.
        using E=WikiReference::EntityType;using S=WikiReference::ScopeIdentity;
        Check(WikiReference::AssociateCostToken(installed,"Coin",S::Numeric(E::Currency,1),newer,"fixture:typed-token-proof")==1,
            "Explicit token qualification after actual seed import");
        WikiSeed::Import(installed,seed);
        Check(installed.Scalar("SELECT max(observed) FROM wiki_relationship")==newer,"Older seed cannot replace local observation");
        Check(WikiReference::ByCost(installed,S::Numeric(E::Currency,1)).size()==1&&
            installed.Scalar("SELECT mapped_at FROM wiki_relationship_cost WHERE reference='Coin'")==newer,
            "Older parsed seed retains independent typed mapping and age");
        {
            Cache::WikiCacheConnection rollback((root/"rollback.db").string(),Mode::Create,Journal::Delete);
            WikiSeed::Import(rollback,seed);
            bool wrote=false,interrupted=false;
            rollback.ObserveRowChanges([](void* context,int,const char*,const char*,sqlite3_int64) noexcept{
                *static_cast<bool*>(context)=true;
            },&wrote);
            try{
                WikiSeed::Import(rollback,result/"public_wiki.db",{[](void* context) noexcept{
                    return *static_cast<bool*>(context);
                },&wrote});
            }catch(const std::exception&){interrupted=true;}
            rollback.ObserveRowChanges(nullptr);
            Check(wrote&&interrupted&&rollback.Scalar("SELECT max(observed) FROM wiki_relationship")==older,
                "Interrupted typed merge rolls back writes and preserves original field ages");
        }
        // A late standalone age-linkage failure must reject both verification
        // and the transactional import, even after the merge has written rows.
        const auto unlinked=root/"unlinked-age.db";
        fs::copy_file(result/"public_wiki.db",unlinked);
        {
            Cache::WikiCacheConnection db(unlinked.string(),Mode::Existing,Journal::Delete);
            db.Exec("UPDATE wiki_relationship_age SET qualified=qualified-1");
        }
        bool verifyRejected=false;
        try{WikiSeed::Verify(unlinked);}catch(const std::exception&){verifyRejected=true;}
        Check(verifyRejected,"Standalone verification rejects mismatched scope ages");
        {
            Cache::WikiCacheConnection db((root/"unlinked-rollback.db").string(),Mode::Create,Journal::Delete);
            WikiSeed::Import(db,seed);
            bool rejected=false,wrote=false;
            db.ObserveRowChanges([](void* context,int,const char*,const char*,sqlite3_int64) noexcept{
                *static_cast<bool*>(context)=true;
            },&wrote);
            try{WikiSeed::Import(db,unlinked);}catch(const std::exception&){rejected=true;}
            db.ObserveRowChanges(nullptr);
            Check(rejected&&wrote&&db.Scalar("SELECT max(observed) FROM wiki_relationship")==older&&
                db.Scalar("SELECT max(qualified) FROM wiki_relationship_age")==older,
                "Late scope validation rolls back all imported observations");
        }
        auto hostile=root/"hostile.db";
        fs::copy_file(seed,hostile);
        {
            Cache::WikiCacheConnection db(hostile.string(),Mode::Existing,Journal::Delete);
            db.Exec("UPDATE wiki_relationship_age SET attempt=1");
        }
        bool rejected=false;
        try{WikiSeed::Import(installed,hostile);}catch(const std::exception&){rejected=true;}
        Check(rejected&&installed.Scalar("SELECT max(observed) FROM wiki_relationship")==newer,
            "Local attempt evidence rejects the archive without modifying target");
        rejected=false;
        try{WikiSeed::Import(installed,seed,{[](void*) noexcept{return true;},nullptr});}
        catch(const std::exception&){rejected=true;}
        Check(rejected,"Cancellation");
        if(!generated.empty())fs::copy(result,generated,fs::copy_options::recursive);
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
