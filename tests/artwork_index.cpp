#include "../src/ArtworkIndex.h"
#include "../src/ArtworkRequest.h"
#include "ScratchDirectory.h"
#include "../src/CacheMaintenance.h"
#include "../src/WikiPreviewStore.h"
#include "../src/StoragePaths.h"
#include <chrono>
#include <iostream>
#include <cassert>
#include <fstream>

int case_artwork_index(int,char**){
    namespace W=AlterEgo::WikiArtwork;
    namespace F=AlterEgo::WikiFreshness;
    assert(F::ManualPreviewRemaining(0)==300);
    assert(F::ManualPreviewRemaining(299)==1);
    assert(F::ManualPreviewRemaining(300)==0);
    assert(F::ManualPreviewRemaining(301)==0);
    // Actual owner-supplied Wiki skin article. The filename is not the skin name.
    const auto gallery=W::ReadGallery(R"WIKI({{otheruses|the [[skin]] unlocked in the [[wardrobe]]|the weapon|Basic Short Bow}}
{{Skin infobox
| name = Short Bow
| icon = Basic Short Bow.png
| type = Short Bow
| set = Basic weapons
| id = 3860
| gallery1 = Basic Short Bow.jpg
}}
[[Short Bow (skin)| Short Bow]] is a [[skin]] that is part of the [[Basic weapon]] set.
== Acquisition ==
{{skin list}}
)WIKI");
    assert(W::SkinIdentityMatches(gallery,3860));
    assert(!W::SkinIdentityMatches(gallery,3861));
    assert(W::PreviewArticleEligible(gallery,3860,true));
    assert(!W::PreviewArticleEligible(gallery,3861,false));
    const auto category=W::ReadGallery("== Short bow ==\n<gallery>\nShort Bow.jpg\n</gallery>");
    assert(!W::PreviewArticleEligible(category,3860,true));
    assert((W::PreviewCandidates("Short Bow","")==std::vector<std::string>{"Short Bow (skin)","Short Bow"}));
    assert((W::PreviewCandidates("Armor","Heavy")==std::vector<std::string>{"Armor (heavy skin)","Armor (heavy)","Armor (skin)","Armor"}));
    const auto page=W::Json::parse(R"JSON({"query":{"pages":{"1":{"pageid":1,"title":"Short Bow (skin)","images":[{"title":"File:Basic Short Bow.png"},{"title":"File:Basic Short Bow.jpg"}]}}}})JSON");
    const auto ranked=W::RankedFiles(page,"Short Bow",gallery);
    assert(!ranked.empty()&&ranked.front()=="File:Basic Short Bow.jpg");
    const auto file=W::Json::parse(R"JSON({"query":{"pages":{"2":{"pageid":2,"title":"File:Basic Short Bow.jpg","imageinfo":[{"url":"https://wiki.guildwars2.com/images/a/ab/Basic_Short_Bow.jpg","width":308,"height":1563,"sha1":"abc123"}]}}}})JSON");
    const auto source=W::ImageSource(file,"Short Bow (skin)",100);
    assert(source&&source->file=="File:Basic Short Bow.jpg"&&source->page=="Short Bow (skin)");
    const auto legacy=W::ReadGallery("{{Armor gallery\n| set = Hero armor\n}}");
    assert(W::PreviewArticleEligible(legacy,42,false));
    assert(legacy.set=="Hero armor");
    namespace A=AlterEgo::ArtworkIndex;
    namespace D=AlterEgo::Database;
    namespace fs=std::filesystem;
    TestSupport::ScratchDirectory scratch("ae-artwork");
    const auto cache=scratch.dir/"cache";fs::create_directories(cache/"textures");
    const auto path=cache/"artwork.db";
    const auto first=AlterEgo::ArtworkRequest::VersionKey(42,std::string(64,'a'));
    const auto second=AlterEgo::ArtworkRequest::VersionKey(42,std::string(64,'b'));
    const auto third=AlterEgo::ArtworkRequest::VersionKey(43,std::string(64,'c'));
    const auto unknown=AlterEgo::ArtworkRequest::VersionKey(44,std::string(64,'d'));
    // Structurally framed one-pixel PNG; the common validator checks framing,
    // size and dimensions, not the host decoder's pixel output.
    const unsigned char png[]={
        137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,1,0,0,0,1,8,2,0,0,0,0,0,0,0,
        0,0,0,1,73,68,65,84,0,0,0,0,0,0,0,0,0,73,69,78,68,0,0,0,0};
    const auto write=[&](const std::string& key){
        std::ofstream f(cache/"textures"/(key+".png"),std::ios::binary);
        f.write(reinterpret_cast<const char*>(png),sizeof(png));
        assert(f.good());
    };
    write(first);write(second);write(third);
    {std::ofstream f(cache/"textures"/(unknown+".png"));f<<"bad";}
    assert(!A::FindIcon(cache,first).empty());
    assert(A::FindIcon(cache,unknown).empty());
    assert(A::FindIcon(cache,"../outside").empty());
    assert(A::Owner().Start(path));
    const int64_t now=2000000;
    A::WithDb(path,[&](auto& db){
        assert(db.Scalar("PRAGMA application_id")==A::ApplicationId);
        assert(db.Scalar("PRAGMA user_version")==A::SchemaVersion);
        assert(db.Scalar("PRAGMA synchronous")==1);
        {auto q=db.Prepare("PRAGMA journal_mode");assert(q.Step()&&q.Text(0)=="wal");}
        assert(A::ReconstructionNeeded(db));
        A::RecordIconFailure(db,second,now-1);
        assert(A::StoreIcon(db,first,".png",true));
        assert(!A::StoreIcon(db,"42",".png",true));
        const auto projection=A::ReadIcons(db,now);
        assert(projection.latest.at(42)==first);
        assert(projection.failures.count(second));
        assert(A::StoreIcon(db,second,".png",false));
        const auto after=A::ReadIcons(db,now);
        assert(after.latest.at(42)==first);
        assert(!after.failures.count(second));
    });
    {std::ofstream f(cache/"textures"/"artwork_state.txt");f<<"L "<<third<<" 43\nF "<<unknown<<" "<<now-1<<"\n";}
    assert(A::ImportLegacyIcons(cache,path,now));
    assert(A::ImportLegacyIcons(cache,path,now));
    assert(fs::exists(cache/"textures"/"artwork_state.txt"));
    std::atomic<bool> stop{true};
    assert(!A::ReconstructIcons(cache,path,stop));
    stop=false;
    assert(A::ReconstructIcons(cache,path,stop));
    A::WithDb(path,[&](auto& db){
        assert(!A::ReconstructionNeeded(db));
        const auto p=A::ReadIcons(db,now);
        assert(p.latest.at(42)==first&&p.latest.at(43)==third);
        assert(p.failures.count(unknown));
        assert(db.Scalar("SELECT count(*) FROM icon_files")==3);
        A::ForgetIcon(db,first);
        assert(!A::ReadIcons(db,now).latest.count(42));
        assert(!A::ReadIcons(db,now+A::RetrySeconds).failures.count(unknown));
    });
    assert(A::Owner().Close());
    {A::Connection db(path.u8string(),D::Connection::OpenMode::Existing);assert(db.Scalar("SELECT count(*) FROM icon_files")==2);}
    fs::remove(path);
    assert(A::Owner().Start(path));
    assert(A::ReconstructIcons(cache,path,stop));
    A::WithDb(path,[&](auto& db){
        const auto p=A::ReadIcons(db,now);
        assert(!p.latest.count(42)); // two source versions: never guess the latest
        assert(p.latest.at(43)==third);
    });
    // Same cooldown predicate as the two runtime demand owners; repeated
    // missing demand cannot perform directory discovery every frame.
    const auto lastProbe=std::chrono::steady_clock::now();
    assert(!A::LocalProbeDue(lastProbe,lastProbe,std::chrono::seconds(300)));
    assert(!A::LocalProbeDue(lastProbe+std::chrono::seconds(299),lastProbe,std::chrono::seconds(300)));
    assert(A::LocalProbeDue(lastProbe+std::chrono::seconds(300),lastProbe,std::chrono::seconds(300)));
    const auto added=AlterEgo::ArtworkRequest::VersionKey(55,std::string(64,'a'));
    const auto added2=AlterEgo::ArtworkRequest::VersionKey(55,std::string(64,'b'));
    write(added);
    A::WithDb(path,[&](auto& db){A::RecordIconFailure(db,added,now-1);});
    const auto discoverStart=std::chrono::steady_clock::now();
    auto discovered=A::DiscoverVersions(cache,55,false,stop);
    std::cout<<"artwork_index external candidate discovery: "<<std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-discoverStart).count()<<" us\n";
    assert(discovered.complete&&discovered.candidates.size()==1&&discovered.candidates.front().version==added);
    A::WithDb(path,[&](auto& db){
        assert(A::StoreIcon(db,added,discovered.candidates.front().path.extension().u8string(),true));
        const auto p=A::ReadIcons(db,now);assert(p.latest.at(55)==added&&!p.failures.count(added));
    });
    write(added2);
    discovered=A::DiscoverVersions(cache,55,false,stop);
    assert(discovered.complete&&discovered.candidates.size()==2);
    fs::remove(cache/"textures"/(added+".png"));
    discovered=A::DiscoverVersions(cache,55,false,stop);
    assert(discovered.complete&&discovered.candidates.size()==1&&discovered.candidates.front().version==added2);
    assert(A::Owner().Close());
    // Independent Wiki source adoption, public compatibility rows, and local reconstruction.
    const AlterEgo::Storage::Paths paths(scratch.dir.u8string());
    fs::create_directories(paths.CacheDirectory()/"wiki_images");
    const auto writeWiki=[&](const std::string& name){
        std::ofstream f(cache/"wiki_images"/name,std::ios::binary);
        f.write(reinterpret_cast<const char*>(png),sizeof(png));assert(f.good());
    };
    writeWiki("42_abc123.jpg");writeWiki("currency_Karma.png");
    {
        D::Connection db(paths.RetiredPublicCache().u8string(),D::Connection::OpenMode::Create);
        D::Migrate(db,AlterEgo::Storage::Rev1::RetiredPublicApplicationId,1,[](auto& old,int){
            old.Exec("CREATE TABLE wiki_preview_sources(skin_id INTEGER PRIMARY KEY,file TEXT,url TEXT,page TEXT,revision TEXT,verified_at INTEGER,selection_version INTEGER) STRICT;"
                     "CREATE TABLE wiki_skin_failures(skin_id INTEGER PRIMARY KEY,failed_at INTEGER) STRICT;"
                     "CREATE TABLE wiki_currency_failures(currency TEXT PRIMARY KEY,failed_at INTEGER) STRICT;");
        });
        AlterEgo::WikiArtwork::Source source{"File:Hero.jpg","https://wiki.guildwars2.com/images/a/ab/Hero.jpg","Hero","abc123",now-1,3};
        assert(AlterEgo::Cache::Wiki::StorePreviewSource(db,42,source));
        assert(AlterEgo::Cache::Wiki::StorePreviewSource(db,43,source)); // missing file
        db.Exec("INSERT INTO wiki_skin_failures VALUES(44,1999999);INSERT INTO wiki_currency_failures VALUES('Karma',1999999)");
    }
    assert(A::Start(scratch.dir));
    assert(A::ImportLegacyWiki(scratch.dir,now));
    assert(A::ImportLegacyWiki(scratch.dir,now));
    assert(A::ReconstructWiki(cache,path,stop));
    A::WithDb(path,[&](auto& db){
        const auto src=AlterEgo::Cache::Wiki::ReadPreviewSources(db);
        assert(src.size()==1&&src.at(42).revision=="abc123");
        assert(db.Scalar("SELECT COUNT(*) FROM wiki_skin_failures")==1);
        assert(db.Scalar("SELECT COUNT(*) FROM wiki_currency_files")==1);
        assert(db.Scalar("SELECT COUNT(*) FROM wiki_currency_failures")==0);
        assert(A::ReadPreviewFallbacks(db).at(42)=="abc123");
        assert(!A::WikiReconstructionNeeded(db));
        A::SetWikiSkinFailure(db,42,now-1);
        A::AdoptLocalPreview(db,42,"abc123",true);
        assert(db.Scalar("SELECT COUNT(*) FROM wiki_skin_failures WHERE skin_id=42")==0);
        assert(AlterEgo::Cache::Wiki::ReadPreviewSources(db).at(42).verified==now-1);
        A::SetWikiSkinFailure(db,44,now-1);
        A::AdoptLocalPreview(db,44,"local",false);
        assert(db.Scalar("SELECT COUNT(*) FROM wiki_skin_failures WHERE skin_id=44")==1);
        assert(!AlterEgo::Cache::Wiki::ReadPreviewSources(db).count(44));
        A::ForgetPreviewFile(db,42,"abc123");
        assert(AlterEgo::Cache::Wiki::ReadPreviewSources(db).empty());
        A::SetWikiCurrencyFailure(db,"Karma",now-1);
        A::InvalidateLegacySkinFailures(db);
        assert(db.Scalar("SELECT COUNT(*) FROM wiki_skin_failures")==0);
        assert(db.Scalar("SELECT COUNT(*) FROM wiki_currency_failures")==1);
        assert(db.Scalar("SELECT COUNT(*) FROM wiki_currency_files")==1);
        A::SetWikiSkinFailure(db,44,now);
        A::InvalidateLegacySkinFailures(db);
        assert(db.Scalar("SELECT COUNT(*) FROM wiki_skin_failures")==1);
        A::SetWikiCurrencyFailure(db,"Karma",0);
    });
    writeWiki("55_newrev.jpg");
    auto preview=A::DiscoverVersions(cache,55,true,stop);
    assert(preview.complete&&preview.candidates.size()==1&&preview.candidates.front().version=="newrev");
    writeWiki("55_other.jpg");
    preview=A::DiscoverVersions(cache,55,true,stop);
    assert(preview.complete&&preview.candidates.size()==2);
    stop=true;
    assert(!A::DiscoverVersions(cache,55,true,stop).complete);
    stop=false;
    for(int n=0;n<65;++n)writeWiki("56_rev"+std::to_string(n)+".jpg");
    assert(!A::DiscoverVersions(cache,56,true,stop).complete);
    // Report a small deterministic incremental-write workload; no wall-clock assertion.
    const auto started=std::chrono::steady_clock::now();
    for(uint32_t i=1000;i<1100;++i){
        const auto key=AlterEgo::ArtworkRequest::VersionKey(i,std::string(64,'e'));
        A::WithDb(path,[&](auto& db){assert(A::StoreIcon(db,key,".png",true));});
    }
    std::cout<<"artwork_index 100 incremental transactions: "
             <<std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-started).count()<<" us\n";
    assert(A::Owner().Close());
    {
        D::Connection db(paths.RetiredPublicCache().u8string(),D::Connection::OpenMode::ReadOnly);
        assert(db.Scalar("SELECT COUNT(*) FROM wiki_preview_sources")==2);
        assert(db.Scalar("SELECT COUNT(*) FROM wiki_skin_failures")==1);
        assert(db.Scalar("SELECT COUNT(*) FROM wiki_currency_failures")==1);
    }
    std::string error;
    assert(AlterEgo::Storage::ScheduleMaintenance(scratch.dir.u8string(),AlterEgo::Storage::CacheOperation::ArtworkIndex,error));
    assert(AlterEgo::Storage::RunStartupMaintenance(scratch.dir.u8string()).success);
    assert(!fs::exists(path)&&fs::exists(paths.RetiredPublicCache()));
    assert(fs::exists(cache/"wiki_images"/"42_abc123.jpg")&&fs::exists(cache/"textures"/(first+".png")));
    {std::ofstream bad(path,std::ios::binary);bad<<"not a SQLite database";}
    assert(A::Start(scratch.dir));
    assert(A::ReconstructWiki(cache,path,stop));
    A::WithDb(path,[&](auto& db){assert(A::ReadPreviewFallbacks(db).at(42)=="abc123");});
    assert(A::Owner().Close());
    // Native populated reconstruction fixture; no unstable time assertions.
    TestSupport::ScratchDirectory populated("ae-artwork-populated");
    const auto bulkCache=populated.dir/"cache",bulkDb=bulkCache/"artwork.db";
    fs::create_directories(bulkCache/"textures");
    constexpr uint32_t records=2048;
    for(uint32_t id=1;id<=records;++id){
        const auto name=AlterEgo::ArtworkRequest::VersionKey(id,std::string(64,'a'));
        std::ofstream f(bulkCache/"textures"/(name+".png"),std::ios::binary);
        f.write(reinterpret_cast<const char*>(png),sizeof(png));assert(f.good());
    }
    assert(A::Start(populated.dir));
    const auto rebuildStart=std::chrono::steady_clock::now();
    assert(A::ReconstructIcons(bulkCache,bulkDb,stop));
    const auto rebuilt=A::WithDb(bulkDb,[&](auto& db){return A::ReadIcons(db,now);});
    assert(rebuilt.latest.size()==records);
    std::cout<<"artwork_index reconstruction: "<<records<<" records; "<<(records+127)/128
        <<" batch transactions plus completion; "<<std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-rebuildStart).count()<<" us\n";
    assert(A::Owner().Close());
    const auto reopenStart=std::chrono::steady_clock::now();
    assert(A::Start(populated.dir));
    A::WithDb(bulkDb,[&](auto& db){assert(!A::ReconstructionNeeded(db));assert(A::ReadIcons(db,now).latest.size()==records);});
    std::cout<<"artwork_index healthy reopen/projection: "<<std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-reopenStart).count()<<" us; no reconstruction\n";
    assert(A::Owner().Close());
    return 0;
}
