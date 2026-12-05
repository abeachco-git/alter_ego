#include "ArtworkIndex.h"
#include "ArtworkRequest.h"
#include "ScratchDirectory.h"
#include <cassert>
#include <fstream>

int case_artwork_index(int,char**){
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
    assert(A::Owner().Close());
    return 0;
}
