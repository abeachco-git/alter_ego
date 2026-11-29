#include "../src/NativeLibraryStore.h"
#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <thread>

namespace Native=AlterEgo::NativeLibrary;
namespace C=AlterEgo::Composable;
namespace DB=AlterEgo::Database;
namespace fs=std::filesystem;
using Json=C::Json;
namespace {
struct Scratch {
    fs::path dir;
    Scratch(){dir=fs::temp_directory_path()/("ae-migration-"+std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));assert(fs::create_directory(dir));}
    ~Scratch(){std::error_code ec;fs::remove_all(dir,ec);}
};
void Write(const fs::path& path,const std::string& bytes) {
    fs::create_directories(path.parent_path());std::ofstream out(path,std::ios::binary);
    out<<bytes;assert(out.good());
}
std::string Read(const fs::path& path) {
    std::ifstream in(path,std::ios::binary);
    return {std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>()};
}
}
int case_native_migration(int,char**) {
    Scratch scratch;const auto root=scratch.dir/"migration";
    Native::Paths paths(root.u8string());std::string error;
    Json first={{"id","a"},{"name","A"},{"profession","Necromancer"},
        {"skills",{{"heal",10},{"utilities",{1,2,3}},{"elite",4}}},
        {"gear",{{"Helm",{{"stat_id",1},{"rune_id",9}}}}}};
    auto second=first;second["id"]="b";second["name"]="B";
    // Identical payload alone is insufficient for legacy Skills consolidation.
    auto unknownA=first;unknownA["id"]="unknown-a";unknownA.erase("profession");
    auto other=first;other["id"]="other";other["profession"]="Engineer";
    Json rev={{"id","rev"},{"name","Core Revenant"},{"profession","Revenant"},
        {"legend_codes",Json::array({1,2})}};
    C::Document isolated;
    const Json valid={{"builds",Json::array({first,second,other,rev})}};
    assert(Native::SplitLegacyExact(valid,isolated,error));
    assert(isolated.components.at("skills").size()==2);
    assert(isolated.loadouts[0].refs.at("skills")==isolated.loadouts[1].refs.at("skills"));
    assert(isolated.loadouts[2].refs.at("skills")!=isolated.loadouts[0].refs.at("skills"));
    assert(isolated.loadouts[3].refs.count("legends")&&!isolated.loadouts[3].refs.count("skills"));
    const auto prior=C::ToJson(isolated);
    auto reject=[&](const Json& build){
        assert(!Native::SplitLegacyExact(Json{{"builds",Json::array({first,build})}},isolated,error));
        assert(!error.empty()&&C::ToJson(isolated)==prior);
    };
    reject(unknownA);
    for(const auto& invalid:Json::array({"","Core","Unknown",7,nullptr})){
        auto bad=unknownA;bad["profession"]=invalid;reject(bad);
    }
    Json legacy={{"builds",Json::array({first,second})}};
    AlterEgo::DecodedWardrobeLink w{};w.helm_skin=42;
    Json look={{"id","f"},{"name","Fashion"},{"wardrobe_link",AlterEgo::ChatLink::EncodeWardrobe(w)},
               {"future",Json::array({1,2,3})}};
    Json fashion={{"looks",Json::array({look})}};
    const auto legacyBytes=legacy.dump(2),fashionBytes=fashion.dump(2);
    Write(root/"build_library.json",legacyBytes);Write(root/"fashion_library.json",fashionBytes);
    // Simulate abandoned staging data from an interrupted migration.
    Write(root/"library"/".ae-stage-abandoned"/"library.db","partial");
    Native::Store store;assert(store.Open(root.u8string(),error));
    Native::Snapshot snapshot;assert(store.Read(snapshot,error));
    assert(snapshot.loadouts.loadouts.size()==2&&snapshot.fashion.size()==1);
    assert(snapshot.loadouts.components.at("base_build").size()==1);
    assert(snapshot.loadouts.components.at("skills").size()==1);
    assert(snapshot.fashion.front().extension.at("future")==look.at("future"));
    assert(snapshot.loadouts.loadouts[0].refs==snapshot.loadouts.loadouts[1].refs);
    assert(!fs::exists(root/"build_library.json")&&!fs::exists(root/"fashion_library.json"));
    size_t archived=0;
    for(const auto& entry:fs::directory_iterator(paths.Migration())) {
        assert(Read(entry.path()/"build_library.json")==legacyBytes);
        assert(Read(entry.path()/"fashion_library.json")==fashionBytes);++archived;
    }
    assert(archived==1);
    // Persistent owner: a read transaction pins the old graph while an
    // explicit commit on a different caller thread reaches the WAL.
    {
        DB::Connection reader(paths.Library().u8string(),DB::Connection::OpenMode::ReadOnly);
        {auto mode=reader.Prepare("PRAGMA journal_mode");assert(mode.Step()&&mode.Text(0)=="wal");}
        DB::Transaction held(reader,DB::Transaction::Mode::Read);
        assert(reader.Scalar("SELECT revision FROM library_state")==snapshot.revision);
        auto edited=snapshot;edited.loadouts.loadouts.front().metadata["name"]="WAL edit";
        bool saved=false;std::string workerError;
        std::thread editor([&]{saved=store.Commit(snapshot,edited,workerError);});editor.join();
        assert(saved&&workerError.empty());
        assert(reader.Scalar("SELECT revision FROM library_state")==snapshot.revision);
        Native::Snapshot latest;assert(store.Read(latest,error)&&latest.revision==snapshot.revision+1);
        assert(!store.Commit(snapshot,edited,error)); // stale plan
        const auto liveBackup=paths.Recovery()/"live.db";
        assert(store.Backup(liveBackup.u8string(),error));
        assert(!fs::exists(liveBackup.u8string()+"-wal")&&!fs::exists(liveBackup.u8string()+"-shm"));
        Native::Repository verified(liveBackup.u8string(),DB::Connection::OpenMode::ReadOnly);
        assert(verified.Read().revision==latest.revision);
        assert(C::ToJson(verified.Read().loadouts)==C::ToJson(latest.loadouts));
        // Close under a pinned reader must not discard committed WAL frames.
        std::string checkpoint;assert(!store.Close(&checkpoint)&&!checkpoint.empty());
        assert(reader.Scalar("SELECT revision FROM library_state")==snapshot.revision);
        held.Commit();
        assert(store.Open(root.u8string(),error)&&store.Read(snapshot,error));
        assert(snapshot.revision==latest.revision);
    }
    auto next=snapshot;next.loadouts.loadouts.clear();next.loadouts.components.clear();next.fashion.clear();
    assert(store.Commit(snapshot,next,error));
    const auto backup=paths.Recovery()/"library.db";assert(store.Backup(backup.u8string(),error));
    assert(!store.Backup(backup.u8string(),error));
    store.Close();
    Write(root/"build_library.json",legacyBytes); // initialized empty DB must win
    assert(store.Open(root.u8string(),error));assert(store.Read(snapshot,error));
    assert(snapshot.loadouts.loadouts.empty()&&snapshot.fashion.empty());
    {Native::Repository recovery(backup.u8string(),DB::Connection::OpenMode::ReadOnly);
    assert(recovery.Read().loadouts.loadouts.empty());}
    assert(store.Close());

    // Keep exact flat aquatic conversion coverage independently of discarded
    // experimental SQLite migrations; persist the resulting current graph.
    const auto waterRoot=scratch.dir/"water";Native::Paths waterPaths(waterRoot.u8string());
    fs::create_directories(waterPaths.Library().parent_path());
    Native::Snapshot old;assert(Native::SplitLegacyExact(legacy,old.loadouts,error));
    const auto refs=old.loadouts.loadouts.front().refs;
    C::Find(old.loadouts,"trinkets",refs.at("trinkets"))->data["gear"]["HelmAquatic"]={{"stat_id",1},{"future","retain"}};
    C::Find(old.loadouts,"runes",refs.at("runes"))->data["gear"]["HelmAquatic"]={{"rune_id",9}};
    C::Find(old.loadouts,"weapons",refs.at("weapons"))->data["gear"]["WeaponAquaticA"]={{"weapon_type","Trident"},{"stat_id",1}};
    C::Find(old.loadouts,"sigils",refs.at("sigils"))->data["gear"]["WeaponAquaticA"]={{"sigil_id",10},{"sigil2_id",11}};
    C::Find(old.loadouts,"infusions",refs.at("infusions"))->data["gear"]["WeaponAquaticA"]={{"infusion_ids",{42,43}},{"infusion_attributes",{"Power",""}},{"infusion_snapshot",true}};
    old.loadouts.equipment_sets.push_back({"mixed","Mixed",{{"trinkets",refs.at("trinkets")},{"runes",refs.at("runes")}}});
    for(auto& l:old.loadouts.loadouts){l.equipment_set_id="mixed";l.refs.erase("trinkets");l.refs.erase("runes");}
    old.loadouts.components["armor"].push_back({"unused","Unused",Json{{"gear",Json{{"HelmAquatic",Json{{"item_id",99}}}}}}});
    Json beforeWater;assert(C::ToLegacy(old.loadouts,beforeWater,error));
    auto normalized=old;
    assert(C::NormalizeAquatic(normalized.loadouts,error));
    Json afterWater;assert(C::ToLegacy(normalized.loadouts,afterWater,error)&&beforeWater==afterWater);
    assert(normalized.loadouts.loadouts[0].refs.at("aquatic")==normalized.loadouts.loadouts[1].refs.at("aquatic"));
    assert(!normalized.loadouts.equipment_sets.front().refs.count("aquatic"));
    assert(normalized.loadouts.components.at("aquatic").size()==3);
    assert(normalized.loadouts.loadouts[0].refs.at("weapons")==refs.at("weapons"));
    assert(!C::Find(normalized.loadouts,"weapons",refs.at("weapons"))->data.contains("gear"));
    {
        Native::Repository repo(waterPaths.Library().u8string(),DB::Connection::OpenMode::Create);
        normalized.revision=repo.Commit(repo.Read(),normalized);
    }
    assert(store.Open(waterRoot.u8string(),error));assert(store.Read(snapshot,error));
    assert(snapshot.revision==normalized.revision&&C::ToJson(snapshot.loadouts)==C::ToJson(normalized.loadouts));
    store.Close();

    // An old, foreign, newer or empty database must never be initialized,
    // rebuilt or used as an excuse to import over the user's existing file.
    for(const auto& idVersion:std::vector<std::pair<int,int>>{
        {0x41454c42,4},{0x41454c42,7},{0x41454c42,12},{0x4145314c,2},{0x41453141,1},{0,0}}) {
        const auto rejectedRoot=scratch.dir/("rejected-"+std::to_string(idVersion.first)+"-"+std::to_string(idVersion.second));
        Native::Paths rejectedPaths(rejectedRoot.u8string());
        fs::create_directories(rejectedPaths.Library().parent_path());
        {
            DB::Connection db(rejectedPaths.Library().u8string(),DB::Connection::OpenMode::Create);
            db.Exec("CREATE TABLE marker(value TEXT);INSERT INTO marker VALUES('retain');");
            db.Exec(("PRAGMA application_id="+std::to_string(idVersion.first)).c_str());
            db.Exec(("PRAGMA user_version="+std::to_string(idVersion.second)).c_str());
        }
        const auto original=Read(rejectedPaths.Library());
        Write(rejectedRoot/"build_library.json",legacyBytes);
        assert(!store.Open(rejectedRoot.u8string(),error));
        assert(Read(rejectedPaths.Library())==original);
        assert(Read(rejectedRoot/"build_library.json")==legacyBytes);
        assert(!fs::exists(rejectedPaths.Migration()));
        bool rejected=false;
        try{Native::Repository repo(rejectedPaths.Library().u8string(),DB::Connection::OpenMode::Create);}
        catch(const DB::Error&){rejected=true;}
        assert(rejected&&Read(rejectedPaths.Library())==original);
    }
    const auto freshParts=C::Split(beforeWater.at("builds")[0]);
    assert(freshParts.at("aquatic").at("gear").at("HelmAquatic").at("rune_id")==9);
    assert(freshParts.at("aquatic").at("gear").at("WeaponAquaticA").at("infusion_ids")==Json::array({42,43}));
    assert(C::Split(first).at("aquatic").empty());

    const auto corrupt=scratch.dir/"corrupt";Native::Paths corruptPaths(corrupt.u8string());
    Write(corruptPaths.Library(),"");Write(corrupt/"build_library.json",legacyBytes);
    assert(!store.Open(corrupt.u8string(),error));
    assert(Read(corruptPaths.Library()).empty()&&Read(corrupt/"build_library.json")==legacyBytes);
    bool emptyRejected=false;
    try{Native::Repository repo(corruptPaths.Library().u8string(),DB::Connection::OpenMode::Create);}
    catch(const DB::Error&){emptyRejected=true;}
    assert(emptyRejected&&Read(corruptPaths.Library()).empty());
    const auto malformed=scratch.dir/"malformed";Write(malformed/"build_library.json","invalid");
    assert(!store.Open(malformed.u8string(),error));
    assert(!fs::exists(Native::Paths(malformed.u8string()).Library()));
    const auto v3=scratch.dir/"experimental";Write(v3/"loadouts_v3.json","{}");
    assert(store.Open(v3.u8string(),error));assert(store.Read(snapshot,error));
    assert(snapshot.loadouts.loadouts.empty()&&Read(v3/"loadouts_v3.json")=="{}");
    assert(store.Close());
    const auto orphan=scratch.dir/"orphan";Native::Paths orphanPaths(orphan.u8string());
    Write(orphanPaths.Library().u8string()+"-wal","recoverable");
    assert(!store.Open(orphan.u8string(),error));
    assert(!fs::exists(orphanPaths.Library())&&Read(orphanPaths.Library().u8string()+"-wal")=="recoverable");
    const auto fresh=scratch.dir/"fresh";
    assert(store.Open(fresh.u8string(),error));assert(store.Read(snapshot,error));
    assert(snapshot.revision==0&&snapshot.loadouts.loadouts.empty());
    assert(!fs::exists(Native::Paths(fresh.u8string()).PublicCache()));
    assert(!fs::exists(Native::Paths(fresh.u8string()).AccountCache()));
    assert(store.Close());
    return 0;
}
