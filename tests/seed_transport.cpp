#include "ScratchDirectory.h"
#include "../src/PublicSeedStage.h"
#include "../src/WikiSeedStartup.h"
#include "../src/WikiReferenceStore.h"
#include "WikiReferenceFixtures.h"
#include "../src/BackupZip.h"
#include "../src/SettingsStore.h"
#include "../src/RetrievalPreferences.h"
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
    {
        using namespace AlterEgo;
        namespace R=RetrievalPreferences;
        namespace A=AutoRefreshPolicy;
        using J=Settings::Json;
        using State=Settings::RestoreState;
        bool enabled=true;
        PublicSeedRuntime::Preferences seed{true,true};
        int automaticRequests=0,manualRequests=0,arenaDownloads=0;
        auto transport=[&](bool manual,A::Dataset dataset){
            if(A::AllowRequest(manual,dataset)){
                if(manual)++manualRequests;else ++automaticRequests;
            }
        };
        auto restore=[&](auto read){
            R::ResetAutomatic(enabled);
            const auto state=Settings::RestoreDocument(read,[&](const J& doc){
                R::StageAutomatic(R::ReadAutomatic(doc),enabled);
            });
            R::FinishAutomatic(state,enabled);
            R::RestoreSeed(read,seed);
            return state;
        };
        auto absent=[]()->std::optional<J>{return std::nullopt;};
        auto failed=[]()->std::optional<J>{throw std::runtime_error("settings read failed");};
        A::SetAccountAvailable(false);
        assert(restore(absent)==State::Absent&&enabled&&seed.automatic&&!seed.full);
        assert(A::GetMask()==A::AllMask);
        transport(false,A::Dataset::PublicCatalog);assert(automaticRequests==0);
        if(R::BootstrapArenaNet(seed,true,false))++arenaDownloads;
        assert(arenaDownloads==1&&!R::BootstrapArenaNet(seed,false,false));
        A::SetAccountAvailable(true);
        transport(false,A::Dataset::PublicCatalog);assert(automaticRequests==1);
        auto disabled=[]()->std::optional<J>{return J{{"auto_refresh_enabled",false},{"auto_refresh_datasets",uint32_t(2)},{"auto_refresh_dataset_count",uint32_t(A::Dataset::Count)},{"seed_auto_bootstrap",false},{"seed_profile","full"}};};
        assert(restore(disabled)==State::Restored&&!enabled&&A::GetMask()==2&&!seed.automatic&&seed.full);
        assert(!R::BootstrapArenaNet(seed,true,true));transport(false,A::Dataset::Achievements);assert(automaticRequests==1);
        assert(restore(failed)==State::Unavailable&&!enabled&&!seed.automatic&&A::GetMask()==0);
        transport(false,A::Dataset::Achievements);transport(true,A::Dataset::Achievements);
        assert(automaticRequests==1&&manualRequests==1);
        assert(!R::BootstrapArenaNet(seed,true,true));
        // A deliberate checkbox action authorizes only selected datasets.
        A::SetEnabled(true);A::SetIncluded(A::Dataset::Achievements,true);
        transport(false,A::Dataset::Achievements);transport(false,A::Dataset::PublicCatalog);
        assert(automaticRequests==2);
        // Repeated load revokes the previous session's consent.
        assert(restore(failed)==State::Unavailable&&!A::Enabled()&&A::GetMask()==0);
        transport(false,A::Dataset::Achievements);assert(automaticRequests==2);
        auto malformed=[]()->std::optional<J>{return J{{"auto_refresh_enabled","yes"},{"seed_auto_bootstrap","yes"}};};
        assert(restore(malformed)==State::Partial&&!enabled&&!seed.automatic);
        auto restored=[]()->std::optional<J>{return J{{"auto_refresh_enabled",true},{"auto_refresh_datasets",uint32_t(2)},{"auto_refresh_dataset_count",uint32_t(A::Dataset::Count)},{"seed_auto_bootstrap",true},{"seed_profile","full"}};};
        assert(restore(restored)==State::Restored&&enabled&&A::GetMask()==2&&seed.automatic&&seed.full);
        transport(false,A::Dataset::Achievements);transport(false,A::Dataset::PublicCatalog);
        assert(automaticRequests==3);
        R::ResetAutomatic(enabled);A::SetAccountAvailable(false);A::SetMask(A::AllMask);
    }

    TestSupport::ScratchDirectory scratch("ae-seed-transport");
    const auto root=scratch.dir,zip=root/"seed.zip",dest=root/"extracted.db";
    std::string error;
    const auto db=std::string("SQLite format 3\0",16)+"fixture";
    const auto digest=S::Digest(db);
    const auto checksum=digest+" public_anet.db\n";
    assert(S::ParseSeedChecksum(checksum,"public_anet.db")==digest);
    Rejected([&]{S::ParseSeedChecksum(digest+" other.db\n","public_anet.db");});
    assert(B::WriteStored({{"public_anet.db",db},{"public_anet.db.sha256",checksum}},zip.u8string(),error));
    assert(S::ExtractSeedArchive(zip,dest,true)==digest&&Read(dest)==db);fs::remove(dest);
    const auto wiki=AlterEgo::Storage::Rev1::Wiki;
    Rejected([&]{S::ExtractSeedArchive(zip,dest,wiki,true);});
    const std::string wikiName=wiki.filename;
    assert(B::WriteStored({{wikiName,db},{wikiName+".sha256",digest+" "+wikiName+"\n"}},zip.u8string(),error));
    Rejected([&]{S::ExtractSeedArchive(zip,dest,true);});
    assert(S::ExtractSeedArchive(zip,dest,wiki,true)==digest&&Read(dest)==db);fs::remove(dest);
    assert(B::WriteStored({{"public_anet.db",db}},zip.u8string(),error));
    Rejected([&]{S::ExtractSeedArchive(zip,dest,true);});assert(!fs::exists(dest));
    assert(S::ExtractSeedArchive(zip,dest,false)==digest);fs::remove(dest);
    assert(B::WriteStored({{"public_anet.db",db+"changed"},{"public_anet.db.sha256",checksum}},zip.u8string(),error));
    Rejected([&]{S::ExtractSeedArchive(zip,dest,true);});assert(!fs::exists(dest));
    assert(B::WriteStored({{"public_anet.db",db},{"public_anet.db.sha256",checksum},{"extra","unexpected"}},zip.u8string(),error));
    Rejected([&]{S::ExtractSeedArchive(zip,dest,true);});
    assert(B::WriteStored({{"public.db",db},{"public.db.sha256",digest+" public.db\n"}},zip.u8string(),error));
    Rejected([&]{S::ExtractSeedArchive(zip,dest,true);});assert(!fs::exists(dest));
    // Python zipfile fixture, raw deflate output spans multiple 32 KiB windows.
    const auto compressed=Unhex(
        "504b03041400000008000000210004e2291256000000701101000e0000007075626c69635f616e65742e6462edc131010000"
        "00c2a0aceb5fc2129e4001000000000000000000000000000000000000000000000000000000000000000000000000000000"
        "000000000000000000000000000000000000000000000000000000006f03504b030414000000080000002100517b542a4800"
        "000050000000150000007075626c69635f616e65742e64622e73686132353605c1db0980300c00c07fa7700249da3ca791a6"
        "892088f8a1fb7b27e2c8134c9bf79ec140a5ac66cd328d434b6950c100c1c39545bd87f924648ca4e0f5f9e23ae73eee7ab7"
        "8ce507504b010214031400000008000000210004e2291256000000701101000e000000000000000000000080010000000070"
        "75626c69635f616e65742e6462504b0102140314000000080000002100517b542a4800000050000000150000000000000000"
        "0000008001820000007075626c69635f616e65742e64622e736861323536504b050600000000020002007f000000fd000000"
        "0000");
    Write(zip,compressed);
    const std::string expanded(70000,'a');
    assert(S::ExtractSeedArchive(zip,dest,true)==S::Digest(expanded)&&Read(dest)==expanded);fs::remove(dest);
    auto malformed=compressed;malformed.pop_back();Write(zip,malformed);
    Rejected([&]{S::ExtractSeedArchive(zip,dest,true);});assert(!fs::exists(dest));
    // The previous client may have staged a seed just before upgrading. Its
    // pointer and bytes remain together for rollback until explicitly archived.
    const auto retired=root/"retired-stage";
    fs::create_directories(retired/"public-seed"/"candidate-123");
    Write(retired/"public-seed"/"pending.seed",digest+" candidate-123");
    Write(retired/"public-seed"/"candidate-123"/"public.db",db);
    assert(!S::Stage::HasPending(retired));
    assert(S::Stage::Consume(retired)==S::InstallResult::Absent);
    assert(Read(retired/"public-seed"/"pending.seed")==digest+" candidate-123");
    assert(Read(retired/"public-seed"/"candidate-123"/"public.db")==db);
    const auto seed=root/"old.db",newer=root/"newer.db",home=root/"home";
    constexpr int64_t stamp=1700000000000000LL;
    CreateSeed(seed,"Old",stamp);CreateSeed(newer,"Newer",stamp+1000000);
    Write(fs::path(seed.u8string()+".sha256"),S::DigestFile(seed,fs::file_size(seed),S::MaxSeedDatabaseBytes)+" old.db\n");
    S::Stage::StageFile(home,seed,false);
    assert(S::Stage::HasPending(home)&&!fs::exists(home/"cache"/"public_anet.db"));
    auto pointer=Read(home/S::Stage::Pointer);
    Write(fs::path(newer.u8string()+".sha256"),std::string(64,'0')+" newer.db\n");
    Rejected([&]{S::Stage::StageFile(home,newer,false);});
    assert(Read(home/S::Stage::Pointer)==pointer&&!fs::exists(home/"cache"/"public_anet.db"));
    fs::remove(fs::path(newer.u8string()+".sha256"));
    S::Stage::StageFile(home,newer,false);
    assert(Read(home/S::Stage::Pointer)!=pointer);
    S::ImportReport report;
    assert(S::Stage::Consume(home,{},&report)==S::InstallResult::Installed);
    assert(!S::Stage::HasPending(home)&&fs::exists(home/"cache"/"public_anet.db"));
    assert(!fs::exists(home/"public-seed"));
    assert(report.at("currencies").inserted==1);
    S::Stage::StageFile(home,seed,false);
    assert(S::Stage::Consume(home,{},&report)==S::InstallResult::Installed&&report.at("currencies").retained==1);
    assert(!fs::exists(home/"public-seed"));
    {
        C::PublicCacheConnection active((home/"cache"/"public_anet.db").u8string(),D::Connection::OpenMode::Existing);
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
    fs::copy_file(seed,home/"public-seed"/"public_anet.db");
    Write(home/"public-seed"/"public_anet.db.sha256",
        S::DigestFile(seed,fs::file_size(seed),S::MaxSeedDatabaseBytes)+" public_anet.db\n");
    assert(S::Stage::InstallLegacy(base,{})==S::InstallResult::Installed);
    assert(!fs::exists(home/"public-seed"));
    // Unrelated or retained rejected seed data are never deleted.
    fs::create_directories(home/"public-seed");
    Write(home/"public-seed"/"public_anet.db.rejected-0","preserved");
    S::Stage::StageFile(home,seed,false);
    assert(S::Stage::Consume(home)==S::InstallResult::Installed);
    assert(Read(home/"public-seed"/"public_anet.db.rejected-0")=="preserved");
    // Startup processes the Wiki seed independently of an ArenaNet pointer.
    const auto wikiSeed=root/"wiki.db",wikiHome=root/"wiki-home";
    using W=AlterEgo::Cache::WikiCacheConnection;
    namespace WS=AlterEgo::WikiSeed;
    namespace WR=AlterEgo::WikiReference;
    using F=AlterEgo::RefreshEngine::ScopeRole;
    using Dataset=AlterEgo::RefreshEngine::ReferenceDataset;
    constexpr int64_t wikiStamp=1770000000;
    const auto scope=WR::Scope{Dataset::Vendors,F::SoldItem,"Chest of Raider's One-Handed Weapons"};
    {
        W payload(wikiSeed.u8string(),D::Connection::OpenMode::Create,D::Connection::JournalMode::Delete);
        auto observation=WR::ParseSmw(WikiFixtures::VendorFixture,scope,wikiStamp);
        assert(WR::Merge(payload,observation,wikiStamp,WR::Origin::Seed).merged==1);
    }
    const auto wikiPayload=Read(wikiSeed);
    const auto wikiChecksum=S::Digest(wikiPayload)+" "+wikiName+"\n";
    const auto namedZip=wikiHome/"public-seed"/"wiki-reference.zip";
    S::Stage::StageFile(wikiHome,seed,false);
    const auto anetPointer=Read(wikiHome/S::Stage::Pointer);
    assert(B::WriteStored({{wikiName,wikiPayload},{wikiName+".sha256",wikiChecksum},{ "manifest.json","not portable"}},namedZip.u8string(),error));
    assert(WS::Initialize(wikiHome,nullptr)==S::InstallResult::Rejected);
    assert(!fs::exists(wikiHome/"cache"/wikiName)&&Read(wikiHome/S::Stage::Pointer)==anetPointer);
    assert(B::WriteStored({{wikiName,wikiPayload},{wikiName+".sha256",wikiChecksum}},namedZip.u8string(),error));
    WS::StageFile(wikiHome,namedZip,true);
    assert(WS::Initialize(wikiHome,nullptr,stopped)==S::InstallResult::Rejected);
    const auto wikiPending=wikiHome/S::Stage::WikiPolicy.pointer;
    assert(fs::exists(wikiPending)&&Read(wikiHome/S::Stage::Pointer)==anetPointer);
    assert(WS::Initialize(wikiHome,nullptr)==S::InstallResult::Installed);
    assert(!fs::exists(wikiPending)&&Read(wikiHome/S::Stage::Pointer)==anetPointer);
    {
        W installed((wikiHome/"cache"/wikiName).u8string(),D::Connection::OpenMode::Existing);
        assert(WR::ReadAge(installed,scope).qualified==wikiStamp&&WR::ReadAge(installed,scope).attempt==0);
        WR::RecordAttempt(installed,scope,wikiStamp+100);
    }
    assert(WS::Initialize(wikiHome,nullptr)==S::InstallResult::Installed);
    assert(!fs::exists(namedZip)&&Read(wikiHome/S::Stage::Pointer)==anetPointer);
    {
        W installed((wikiHome/"cache"/wikiName).u8string(),D::Connection::OpenMode::Existing);
        assert(WR::ReadAge(installed,scope).attempt==wikiStamp+100);
    }
    assert(S::Stage::Consume(wikiHome)==S::InstallResult::Installed);
    assert(!fs::exists(wikiHome/"public-seed"));
    // Actual typed settings qualification, with owner rejection and
    // incompatible recovery evidence. Exercise both seed admission paths.
    namespace RP=AlterEgo::RetrievalPreferences;
    namespace PS=AlterEgo::PublicSeedRuntime;
    namespace ST=AlterEgo::Settings;
    const auto preferencesRoot=root/"retrieval-preferences";
    const auto settingsPath=AlterEgo::Storage::Paths(preferencesRoot.u8string()).Settings();
    auto& settingsOwner=ST::Owner();
    assert(settingsOwner.Close());
    PS::Preferences seedConsent{true,true};
    const auto readSettings=[&]{return ST::Load(preferencesRoot.u8string(),"settings.json");};
    assert(!settingsOwner.Start({}));
    assert(RP::RestoreSeed([]()->std::optional<ST::Json>{throw std::runtime_error("settings registration unavailable");},seedConsent)==ST::RestoreState::Unavailable);
    assert(!seedConsent.automatic&&!RP::BootstrapArenaNet(seedConsent,true,true));
    assert(settingsOwner.Start(settingsPath));
    assert(RP::RestoreSeed(readSettings,seedConsent)==ST::RestoreState::Absent&&seedConsent.automatic&&!seedConsent.full);
    ST::Save(preferencesRoot.u8string(),"settings.json",ST::Json{{"seed_auto_bootstrap",false},{"seed_profile","full"}});
    assert(RP::RestoreSeed(readSettings,seedConsent)==ST::RestoreState::Restored&&!seedConsent.automatic&&seedConsent.full);
    assert(settingsOwner.Close());
    // Existing preferences cannot be read through the closed owner.
    assert(RP::RestoreSeed(readSettings,seedConsent)==ST::RestoreState::Unavailable&&!seedConsent.automatic);
    // A qualified staged seed still installs while automatic consent is off.
    const auto pendingHome=root/"wiki-pending-without-consent";
    WS::StageFile(pendingHome,wikiSeed,false);
    int pendingDownloads=0;
    assert(WS::InitializeWithDownload(pendingHome,nullptr,seedConsent.automatic,[&]{++pendingDownloads;})==S::InstallResult::Installed&&pendingDownloads==0);
    // Automatic Wiki bootstrap admits only a missing owner; manual data,
    // existing data and explicit opt-out never admit network acquisition.
    const auto autoHome=root/"wiki-auto-home";
    int downloads=0;
    auto download=[&]{
        ++downloads;
        WS::StageFile(autoHome,wikiSeed,false);
    };
    assert(WS::InitializeWithDownload(autoHome,nullptr,seedConsent.automatic,download)==S::InstallResult::Absent&&downloads==0);
    assert(settingsOwner.Start(settingsPath));
    ST::Save(preferencesRoot.u8string(),"settings.json",ST::Json{{"seed_auto_bootstrap",true},{"seed_profile","standard"}});
    assert(RP::RestoreSeed(readSettings,seedConsent)==ST::RestoreState::Restored&&seedConsent.automatic&&!seedConsent.full);
    assert(WS::InitializeWithDownload(autoHome,nullptr,seedConsent.automatic,download)==S::InstallResult::Installed&&downloads==1);
    assert(WS::InitializeWithDownload(autoHome,nullptr,seedConsent.automatic,download)==S::InstallResult::Existing&&downloads==1);
    assert(settingsOwner.Close());
    assert(!S::Stage::HasPending(autoHome,S::Stage::WikiPolicy));
    const auto rejectedHome=root/"wiki-auto-rejected";
    fs::create_directories(rejectedHome/"public-seed");
    Write(rejectedHome/"public-seed"/"wiki-reference.zip","invalid");
    assert(WS::InitializeWithDownload(rejectedHome,nullptr,true,download)==S::InstallResult::Rejected&&downloads==1);
    assert(Read(rejectedHome/"public-seed"/"wiki-reference.zip")=="invalid");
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
