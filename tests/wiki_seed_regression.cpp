#include "WikiReferenceFixtures.h"
#include "../tools/wiki_seed_cli.h"
#include "../src/WikiDatabase.h"
#include "../src/WikiSeed.h"
#include "../src/WikiEventStore.h"
#include "../src/WikiReferenceStore.h"
#ifdef AE_WIKI_STARTUP_REGRESSION
#include "../src/WikiSeedStartup.h"
#endif
#include "../src/UntrustedInput.h"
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
int main(int argc,char** argv){
    const auto generated=argc==2?fs::path(argv[1]):fs::path{};
    const auto root=fs::temp_directory_path()/("ae-wiki-seed-"+std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directory(root);
    struct Cleanup {fs::path path;~Cleanup(){std::error_code ec;fs::remove_all(path,ec);}} cleanup{root};
    try{
        const auto input=root/"input.json",empty=root/"empty.json",baseline=root/"baseline",
            result=root/"refresh",unchanged=root/"unchanged",target=root/"target.db";
        const auto seed=baseline/"public_wiki.db";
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
            Cache::WikiCacheConnection db((home/"cache"/"public_wiki.db").string(),Mode::ReadOnly);
            const auto imported=WikiEvents::ReadStored(db,WikiSeed::Now());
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
