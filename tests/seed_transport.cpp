#include "ScratchDirectory.h"
#include "../src/PublicSeedStage.h"
#include "../src/BackupZip.h"
#include "../src/SettingsStore.h"
#include <cassert>
#include <fstream>
#include <iterator>
#include <string>

namespace {
namespace fs=std::filesystem;
namespace S=AlterEgo::PublicSeed;
namespace B=AlterEgo::BackupZip;
namespace D=AlterEgo::Database;
namespace C=AlterEgo::Cache;
void Write(const fs::path& p,const std::string& bytes){
    std::ofstream f(p,std::ios::binary);f.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));f.close();assert(f);
}
std::string Read(const fs::path& p){
    std::ifstream f(p,std::ios::binary);assert(f);
    return {std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>()};
}
template<class F> void Rejected(F f){bool rejected=false;try{f();}catch(const std::exception&){rejected=true;}assert(rejected);}
std::string Unhex(const std::string& s){
    std::string b;
    for(size_t i=0;i<s.size();i+=2)b.push_back(static_cast<char>(std::stoul(s.substr(i,2),nullptr,16)));
    return b;
}
void CreateSeed(const fs::path& path,const std::string& name,int64_t stamp){
    D::Connection db(path.u8string(),D::Connection::OpenMode::Create);
    D::Migrate(db,C::kPublicApplicationId,C::kPublicSchemaVersion,C::CreatePublicCacheSchema);
    auto row=db.Prepare("INSERT INTO native_currencies(id,name,description,sort_order,icon,icon_known) VALUES(1,?,'',0,'https://render.guildwars2.com/file/ABC/1.png',1)");
    row.Bind(1,name);row.Execute();
    auto wm=db.Prepare("INSERT INTO reference_record_watermarks(dataset,id,request_at) VALUES('native_currencies',1,?)");
    wm.Bind(1,stamp);wm.Execute();db.Verify();
}
}
int case_seed_transport(int,char**){
    TestSupport::ScratchDirectory scratch("ae-seed-transport");
    const auto root=scratch.dir,zip=root/"seed.zip",dest=root/"extracted.db";
    std::string error;
    const auto db=std::string("SQLite format 3\0",16)+"fixture";
    const auto digest=S::Digest(db);
    const auto checksum=digest+" public.db\n";
    assert(S::ParseSeedChecksum(checksum,"public.db")==digest);
    Rejected([&]{S::ParseSeedChecksum(digest+" other.db\n","public.db");});
    assert(B::WriteStored({{"public.db",db},{"public.db.sha256",checksum}},zip.u8string(),error));
    assert(S::ExtractSeedArchive(zip,dest,true)==digest&&Read(dest)==db);fs::remove(dest);
    assert(B::WriteStored({{"public.db",db}},zip.u8string(),error));
    Rejected([&]{S::ExtractSeedArchive(zip,dest,true);});assert(!fs::exists(dest));
    assert(S::ExtractSeedArchive(zip,dest,false)==digest);fs::remove(dest);
    assert(B::WriteStored({{"public.db",db+"changed"},{"public.db.sha256",checksum}},zip.u8string(),error));
    Rejected([&]{S::ExtractSeedArchive(zip,dest,true);});assert(!fs::exists(dest));
    assert(B::WriteStored({{"public.db",db},{"public.db.sha256",checksum},{"extra","unexpected"}},zip.u8string(),error));
    Rejected([&]{S::ExtractSeedArchive(zip,dest,true);});
    // Python zipfile fixture, raw deflate output spans multiple 32 KiB windows.
    const auto compressed=Unhex(
        "504b03041400000008000000210004e229125600000070110100090000007075626c69632e6462edc13101000000c2a0aceb"
        "5fc2129e40010000000000000000000000000000000000000000000000000000000000000000000000000000000000000000"
        "00000000000000000000000000000000000000000000006f03504b03041400000008000000210000008e81440000004b0000"
        "00100000007075626c69632e64622e73686132353605c1c10d80300805d0bb5338818116f8304e296d62e2c18bfbfb9e59b0"
        "4e72b4e8bd52491614eecdab5c130b3264d120e31d5043f4f498c2ca59927abe5f3ef7bc2a8f1f504b010214031400000008"
        "000000210004e2291256000000701101000900000000000000000000008001000000007075626c69632e6462504b01021403"
        "1400000008000000210000008e81440000004b00000010000000000000000000000080017d0000007075626c69632e64622e"
        "736861323536504b0506000000000200020075000000ef0000000000");
    Write(zip,compressed);
    const std::string expanded(70000,'a');
    assert(S::ExtractSeedArchive(zip,dest,true)==S::Digest(expanded)&&Read(dest)==expanded);fs::remove(dest);
    auto malformed=compressed;malformed.pop_back();Write(zip,malformed);
    Rejected([&]{S::ExtractSeedArchive(zip,dest,true);});assert(!fs::exists(dest));
    const auto seed=root/"old.db",newer=root/"newer.db",home=root/"home";
    constexpr int64_t stamp=1700000000000000LL;
    CreateSeed(seed,"Old",stamp);CreateSeed(newer,"Newer",stamp+1000000);
    Write(fs::path(seed.u8string()+".sha256"),S::DigestFile(seed,fs::file_size(seed),S::MaxSeedDatabaseBytes)+" old.db\n");
    S::Stage::StageFile(home,seed,false);
    assert(S::Stage::HasPending(home)&&!fs::exists(home/"cache"/"public.db"));
    auto pointer=Read(home/S::Stage::Pointer);
    Write(fs::path(newer.u8string()+".sha256"),std::string(64,'0')+" newer.db\n");
    Rejected([&]{S::Stage::StageFile(home,newer,false);});
    assert(Read(home/S::Stage::Pointer)==pointer&&!fs::exists(home/"cache"/"public.db"));
    fs::remove(fs::path(newer.u8string()+".sha256"));
    S::Stage::StageFile(home,newer,false);
    assert(Read(home/S::Stage::Pointer)!=pointer);
    S::ImportReport report;
    assert(S::Stage::Consume(home,{},&report)==S::InstallResult::Installed);
    assert(!S::Stage::HasPending(home)&&fs::exists(home/"cache"/"public.db"));
    assert(!fs::exists(home/"public-seed"));
    assert(report.at("currencies").inserted==1);
    S::Stage::StageFile(home,seed,false);
    assert(S::Stage::Consume(home,{},&report)==S::InstallResult::Installed&&report.at("currencies").retained==1);
    assert(!fs::exists(home/"public-seed"));
    {
        C::PublicCacheConnection active((home/"cache"/"public.db").u8string(),D::Connection::OpenMode::Existing);
        auto q=active.Prepare("SELECT name FROM native_currencies WHERE id=1");assert(q.Step()&&q.Text(0)=="Newer");
    }
    S::Stage::StageFile(home,seed,false);
    const auto pending=S::Stage::ReadPending(fs::canonical(home));assert(pending);
    Write(home/pending->Relative(),"tampered");
    assert(S::Stage::Consume(home)==S::InstallResult::Rejected&&!S::Stage::HasPending(home));
    assert(!fs::exists(home/"public-seed"));
    assert(S::Stage::Consume(home)==S::InstallResult::Absent);
    assert(!fs::exists(home/"public-seed"));
    S::Stage::StageFile(home,seed,false);
    S::SeedCancellation stopped{[](void*)noexcept{return true;},nullptr};
    assert(S::Stage::Consume(home,stopped)==S::InstallResult::Rejected&&S::Stage::HasPending(home));
    assert(S::Stage::Consume(home)==S::InstallResult::Installed&&!S::Stage::HasPending(home));
    assert(!fs::exists(home/"public-seed"));
    // Ordinary startup checks and old empty stages never leave a directory.
    const auto base=S::Stage::Root(home);
    assert(!fs::exists(home/"public-seed"));
    fs::create_directories(home/"public-seed");
    S::Stage::Sweep(base);assert(!fs::exists(home/"public-seed"));
    S::Stage::Sweep(base);assert(!fs::exists(home/"public-seed"));
    // Failed staging without a pending candidate also leaves no empty folder.
    Rejected([&]{S::Stage::StageFile(home,root/"missing.db",false);});
    assert(!fs::exists(home/"public-seed"));
    // Interrupted download cleanup must never remove a pending candidate.
    S::Stage::StageFile(home,seed,false);
    Write(home/"public-seed"/"download.tmp","interrupted");
    S::Stage::RemoveInterruptedDownload(base);
    assert(S::Stage::HasPending(home)&&!fs::exists(home/"public-seed"/"download.tmp"));
    assert(S::Stage::Consume(home)==S::InstallResult::Installed);
    assert(!fs::exists(home/"public-seed"));
    // Legacy checksum-bearing import and empty-parent cleanup.
    fs::create_directories(home/"public-seed");
    fs::copy_file(seed,home/"public-seed"/"public.db");
    Write(home/"public-seed"/"public.db.sha256",
        S::DigestFile(seed,fs::file_size(seed),S::MaxSeedDatabaseBytes)+" public.db\n");
    assert(S::Stage::InstallLegacy(base,{})==S::InstallResult::Installed);
    assert(!fs::exists(home/"public-seed"));
    // Unrelated or retained rejected seed data are never deleted.
    fs::create_directories(home/"public-seed");
    Write(home/"public-seed"/"public.db.rejected-0","preserved");
    S::Stage::StageFile(home,seed,false);
    assert(S::Stage::Consume(home)==S::InstallResult::Installed);
    assert(Read(home/"public-seed"/"public.db.rejected-0")=="preserved");
    // The same guarded empty-only removal used for retired Skinventory.
    const auto legacy=home/"Skinventory";
    fs::create_directories(legacy);
    AlterEgo::Storage::RemoveEmptyMaintenanceDirectory(base,"Skinventory");
    assert(!fs::exists(legacy));
    fs::create_directories(legacy);Write(legacy/"legacy.json","retain");
    AlterEgo::Storage::RemoveEmptyMaintenanceDirectory(base,"Skinventory");
    assert(Read(legacy/"legacy.json")=="retain");
    fs::remove(legacy/"legacy.json");fs::remove(legacy);
    Write(legacy,"not a directory");
    AlterEgo::Storage::RemoveEmptyMaintenanceDirectory(base,"Skinventory");
    assert(Read(legacy)=="not a directory");
    return 0;
}
