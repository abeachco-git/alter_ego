#include "WikiReferenceFixtures.h"
#include "../tools/wiki_seed_cli.h"
#include "../src/WikiDatabase.h"
#include "../src/WikiSeed.h"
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
        WikiSeed::Import(installed,seed);
        Check(installed.Scalar("SELECT max(observed) FROM wiki_relationship")==newer,"Older seed cannot replace local observation");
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
