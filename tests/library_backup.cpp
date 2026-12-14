#include "ScratchDirectory.h"
#include "../src/LibraryBackup.h"
#include "../src/BackupZip.h"
#include "../src/CharacterActivityStore.h"
#include "../src/CharacterIdentityStore.h"
#include "../src/CharacterPreferenceStore.h"
#include "../src/NativeLibraryEditing.h"
#include "../src/ExternalResourceSafety.h"
#include "../src/NativeLibraryStore.h"
#include "../src/PetOwnership.h"
#include "../src/SettingsStore.h"
#include "../src/StoragePaths.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <string>
using namespace AlterEgo;
using namespace AlterEgo::Backup;
namespace fs = std::filesystem;

static void Put(const std::string& path, const std::string& bytes) {
    fs::create_directories(fs::u8path(path).parent_path());
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    assert(file && file.write(bytes.data(), static_cast<std::streamsize>(bytes.size())));
}
static std::string Get(const std::string& path) {
    std::string text, error;
    assert(BackupZip::ReadBytes(path, text, error));
    return text;
}
int case_library_backup(int, char**) {
    TestSupport::ScratchDirectory scratch("ae-backup");
    const auto& base=scratch.dir;
    fs::create_directories(base / "source");
    fs::create_directories(base / "target");
    std::string src = (base / "source").u8string();
    std::string dst = (base / "target").u8string();
    DecodedWardrobeLink w{};
    w.helm_skin = 111;
    w.helm_dyes[0] = 1;
    w.chest_dyes[2] = 642;
    const std::string wardrobe = ChatLink::EncodeWardrobe(w);
    AlterEgo::Fashion::Look f;
    f.id = "fashion-1"; f.name = "Saved Wardrobe";
    f.wardrobe_link = wardrobe; f.weight = "Heavy";
    AlterEgo::Fashion::Associate(f, "Warrior");
    const CharacterIdentity::Provenance sourceIdentity{"account-a","Hero",{"2015-02-03T04:05:06Z","Warrior","Human"}};
    f.source_character=sourceIdentity.name;f.source_identity=sourceIdentity;
    assert(AlterEgo::Fashion::AssociateVerified(f,sourceIdentity));
    nlohmann::json fashion = {{"version", 1}, {"looks", nlohmann::json::array({AlterEgo::Fashion::ToJson(f)})}};
    nlohmann::json builds = {{"builds", nlohmann::json::array({
        {{"id", "build-a"}, {"name", "Build A"}, {"profession", "Warrior"},
         {"source_character",sourceIdentity.name},{"source_identity",CharacterIdentity::EncodeProvenance(sourceIdentity)}}
    })}};
    Put(FilePath(src,"build_library.json"),builds.dump());
    Put(FilePath(src,"fashion_library.json"),fashion.dump());
    Settings::Save(src,"settings.json",nlohmann::json::parse(R"({"show_age":true,"future_extension":{"keep":17},"show_qa_icon":false,"event_reminder_sound":false,"vault_auto_alarm_v1":{"enabled":true,"suppressed":[{"account":"Example.1234","label":"Example event","objective":42,"period":0,"end":86400}]},"event_reminders_v1":[{"label":"Example event","map":"","waypoint":"","start":7200,"verified":100,"phase":"pending","snooze_utc":0}],"font":{"px":18,"default_scale_percent":125}})"));
    assert(Settings::SaveShortcutPreferences(src,true,false));
    const auto shortcuts=Settings::Load(src,"settings.json");
    assert(shortcuts&&shortcuts->at("show_age")==true&&shortcuts->at("future_extension").at("keep")==17);
    assert(shortcuts->at("show_qa_icon")==true&&shortcuts->at("show_inventory_qa_icon")==false);
    assert(shortcuts->at("event_reminder_sound")==false);
    const auto reminderPreference=shortcuts->at("event_reminders_v1");
    const auto autoAlarmPreference=shortcuts->at("vault_auto_alarm_v1");
    assert(autoAlarmPreference.at("enabled")==true&&autoAlarmPreference.at("suppressed").size()==1);
    assert(reminderPreference.size()==1&&reminderPreference.at(0).at("start")==7200);
    Settings::Save(src,"session.json",nlohmann::json::parse(R"({"main_tab":0,"selected_character_ref":{"account":"A","local_id":42,"name":"Alice"},"compare_character_ref":{"account":"B","local_id":3}})"));
    Settings::Save(src,"ach_tracked.json",nlohmann::json::parse(R"({"pinned":[1,3,5]})"));
    // The same typed restore and save admission functions serve every
    // runtime preference group. A partial apply or failed read must not
    // overwrite the real committed document, including unknown extensions.
    for(const auto* group:{"session.json","ach_tracked.json","settings.json"}){
        const auto prior=Settings::Load(src,group);assert(prior);
        const auto load=[&]{return Settings::Load(src,group);};
        auto state=Settings::RestoreDocument(load,[](const auto&){throw std::runtime_error("partial application");});
        assert(state==Settings::RestoreState::Partial);
        assert(!Settings::SaveRestored(src,group,nlohmann::json::object(),state));
        assert(Settings::Load(src,group)==prior);
        state=Settings::RestoreDocument([]()->std::optional<nlohmann::json>{throw std::runtime_error("failed read");},[](const auto&){});
        assert(state==Settings::RestoreState::Unavailable);
        assert(!Settings::SaveRestored(src,group,nlohmann::json::object(),state));
        assert(Settings::Load(src,group)==prior);
        state=Settings::RestoreDocument(load,[](const auto&){});
        assert(state==Settings::RestoreState::Restored);
        assert(Settings::SaveRestored(src,group,*prior,state));
        auto expected=*prior;
        if(std::string(group)=="session.json")Settings::PreserveSessionEvidence(expected,*prior);
        assert(Settings::Load(src,group)==expected);
        Settings::Replace(src,{{group,prior}});
    }
    assert(Settings::RestoreDocument([&]{return Settings::Load(src,"clears_ui.json");},[](const auto&){assert(false);})==Settings::RestoreState::Absent);
    CharacterActivity::Tracker history;
    const CharacterActivity::Key hero{"account-a","Hero"};
    history.Observe(hero.first,hero.second,34,true,2000);
    history.Begin(hero,"Bags",2010);
    // Obsolete experimental JSON is ignored and retained verbatim.
    Put(FilePath(src,"character_activity.json"),R"({"version":2,"entries":"obsolete"})");
    assert(CharacterActivity::Persist(src,history.Capture()).complete);
    const CharacterIdentity::Evidence creation{"2015-02-03T04:05:06Z","Warrior","Human"};
    const CharacterLoadout::PortableChoice preference{hero.first,hero.second,creation,{CharacterLoadout::Mode::Explicit,"build-a"}};
    const CharacterIdentity::Evidence rangerCreation{"2016-02-03T04:05:06Z","Ranger","Human"};
    const PetOwnership::PortablePet observed{hero.first,"Ranger",rangerCreation,22,{true,PetOwnership::Manual::Unknown}};
    const PetOwnership::PortablePet manual{hero.first,"Ranger",rangerCreation,23,{false,PetOwnership::Manual::Owned}};
    {
        const auto path=Storage::Paths(src).Accounts();
        fs::create_directories(path.parent_path());
        CharacterIdentity::RegistryConnection db(path.u8string(),Database::Connection::OpenMode::Create);
        const auto registry=CharacterIdentity::Commit(db,hero.first,0,{hero.second,"Ranger"},{{hero.second,creation},{"Ranger",rangerCreation}});
        assert(registry&&*registry);
        Database::Transaction tx(db);
        assert(CharacterLoadout::SaveChoice(db,{hero.first,registry->next.Current(hero.second)->id},preference.choice));
        const CharacterIdentity::Ref ranger{hero.first,registry->next.Current("Ranger")->id};
        assert(PetOwnership::Observe(db,ranger,{22}));
        assert(PetOwnership::SetManual(db,ranger,23,PetOwnership::Manual::Owned));
        tx.Commit();
    }
    // Complete encoder-produced 1x1 fixtures. Structural checks are not a
    // substitute for the host decoder.
    const std::string portrait("\x89\x50\x4e\x47\x0d\x0a\x1a\x0a\x00\x00\x00\x0d\x49\x48\x44\x52\x00\x00\x00\x01\x00\x00\x00\x01\x08\x02\x00\x00\x00\x90\x77\x53\xde\x00\x00\x00\x0c\x49\x44\x41\x54\x78\xda\x63\xf8\xcf\xc0\x00\x00\x03\x01\x01\x00\xf7\x03\x41\x43\x00\x00\x00\x00\x49\x45\x4e\x44\xae\x42\x60\x82",69);
    const std::string jpeg("\xff\xd8\xff\xe0\x00\x10\x4a\x46\x49\x46\x00\x01\x01\x00\x00\x01\x00\x01\x00\x00\xff\xdb\x00\x43\x00\x08\x06\x06\x07\x06\x05\x08\x07\x07\x07\x09\x09\x08\x0a\x0c\x14\x0d\x0c\x0b\x0b\x0c\x19\x12\x13\x0f\x14\x1d\x1a\x1f\x1e\x1d\x1a\x1c\x1c\x20\x24\x2e\x27\x20\x22\x2c\x23\x1c\x1c\x28\x37\x29\x2c\x30\x31\x34\x34\x34\x1f\x27\x39\x3d\x38\x32\x3c\x2e\x33\x34\x32\xff\xdb\x00\x43\x01\x09\x09\x09\x0c\x0b\x0c\x18\x0d\x0d\x18\x32\x21\x1c\x21\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\x32\xff\xc0\x00\x11\x08\x00\x01\x00\x01\x03\x01\x22\x00\x02\x11\x01\x03\x11\x01\xff\xc4\x00\x15\x00\x01\x01\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x06\xff\xc4\x00\x14\x10\x01\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\xff\xc4\x00\x15\x01\x01\x01\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x06\x07\xff\xc4\x00\x14\x11\x01\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\xff\xda\x00\x0c\x03\x01\x00\x02\x11\x03\x11\x00\x3f\x00\x8b\x00\x65\x71\x7f\xff\xd9",288);
    assert(ExternalResource::ImageContainer(portrait));
    assert(!ExternalResource::ImageContainer(portrait.substr(0,33)));
    assert(!ExternalResource::ImageContainer(portrait.substr(0,portrait.size()-1)));
    assert(ExternalResource::ImageContainer(jpeg));
    assert(!ExternalResource::ImageContainer(jpeg.substr(0,jpeg.size()-2)));
    Put(FilePath(src,"portraits/a.png"),portrait);
    assert(ExternalResource::LocalAssetValid(fs::u8path(FilePath(src,"portraits/a.png"))));
    std::string font;
    const auto fontFixture=fs::path(__FILE__).parent_path().parent_path()/"lib/imgui/misc/fonts/Roboto-Medium.ttf";
    assert(ExternalResource::ReadBoundedFile(fontFixture,font,ExternalResource::FontBytes));
    assert(ExternalResource::FontContainer(font));
    Put(FilePath(src,"fonts/fixture.ttf"),font);
    assert(ExternalResource::LocalAssetValid(fs::u8path(FilePath(src,"fonts/fixture.ttf")),true));
    std::string err;
    const std::string allZip = (base / "full.zip").u8string();
    assert(Export(src, Builds|AlterEgo::Backup::Fashion|Other, allZip, true, err));
    Package full;
    assert(ReadPackage(allZip, full, err));
    assert(full.zip && full.available == (Builds|AlterEgo::Backup::Fashion|Other));
    assert(full.buildCount == 1 && full.fashionCount == 1);
    assert(full.files.at("portraits/a.png") == portrait);
    assert(full.files.at("fonts/fixture.ttf")==font);
    assert(full.files.count("settings.json") == 1);
    const auto localSettings=R"({"inventory_expanded_groups":["identity:local-id-and-evidence","shared-group"],"show_age":true})";
    const auto sanitized=nlohmann::json::parse(PortableSettings(localSettings));
    assert(sanitized.at("inventory_expanded_groups")==nlohmann::json::array({"shared-group"}));
    assert(sanitized.at("show_age")==true);
    const auto session=nlohmann::json::parse(full.files.at("session.json"));
    assert(!session["selected_character_ref"].contains("local_id")&&!session["compare_character_ref"].contains("local_id"));
    assert(!full.files.count("character_activity.json"));
    assert(Get(FilePath(src,"character_activity.json"))==R"({"version":2,"entries":"obsolete"})");
    assert(!full.files.count("accounts.db"));
    const auto choices=CharacterLoadout::DecodePortable(nlohmann::json::parse(full.files.at("character_loadouts.json")));
    assert(choices.size()==1&&choices.count(preference));
    const auto petBackup=nlohmann::json::parse(full.files.at("character_pets.json"));
    const auto pets=PetOwnership::DecodePortable(petBackup);
    assert(pets.size()==2&&pets.count(observed)&&pets.count(manual));
    assert(!petBackup.at("entries")[0].contains("local_id"));
    {
        const auto path=Storage::Paths((base/"pet-restore").u8string()).Accounts();
        fs::create_directories(path.parent_path());
        CharacterIdentity::RegistryConnection db(path.u8string(),Database::Connection::OpenMode::Create);
        const auto registry=CharacterIdentity::Commit(db,hero.first,0,{"Renamed Ranger"},{{"Renamed Ranger",rangerCreation}});
        assert(registry&&*registry);
        const CharacterIdentity::Ref ranger{hero.first,registry->next.Current("Renamed Ranger")->id};
        Database::Transaction tx(db);
        auto conflicting=manual;conflicting.ownership.manual=PetOwnership::Manual::NotOwned;
        auto negative=observed;negative.ownership={false,PetOwnership::Manual::NotOwned};
        PetOwnership::Stage(db,{observed,manual,negative,conflicting});
        PetOwnership::AdoptPortable(db,registry->next);
        const auto adopted=PetOwnership::Read(db).at(ranger);
        assert(adopted.at(22).observed&&adopted.at(22).manual==PetOwnership::Manual::Unknown);
        assert(!adopted.count(23)&&PetOwnership::ReadPending(db).size()==3);
        assert(PetOwnership::SetManual(db,ranger,23,PetOwnership::Manual::Owned));
        PetOwnership::AdoptPortable(db,registry->next);
        assert(PetOwnership::ReadPending(db).size()==2);
        assert(PetOwnership::ExportPortable(db).size()==4);
        tx.Commit();
    }
    assert(!nlohmann::json::parse(full.files.at("character_loadouts.json")).at("entries")[0].contains("local_id"));
    assert(!Export(src,Builds,Storage::Paths(src).Library().u8string(),false,err));
    assert(!Export(src,Builds,(Storage::Paths(src).ConfigDirectory()/"settings.json").u8string(),false,err));
    assert(!Export(src,Builds,(Storage::Paths(src).Recovery()/"original.json").u8string(),false,err));
    const auto normal=(Storage::Paths(src).base/"backups"/"portable.zip").u8string();
    assert(Export(src,Builds,normal,true,err));
    Package portableBackup;assert(ReadPackage(normal,portableBackup,err));
    // Backup APIs consume UTF-8 paths; exercise a non-ASCII directory and filename.
    const auto unicodeDir=base/fs::u8path(u8"\u00e9-\u65e5\u672c");
    fs::create_directories(unicodeDir);
    const auto unicodePath=(unicodeDir/fs::u8path(u8"\u4fdd\u5b58.zip")).u8string();
    assert(Export(src,Builds,unicodePath,true,err));
    Package unicodeBackup;assert(ReadPackage(unicodePath,unicodeBackup,err));
    assert(unicodeBackup.available==Builds);
    const auto atomicPath=base/"atomic.json";
    assert(Storage::ReplaceFile(atomicPath,"old",err));
    assert(Storage::ReplaceFile(atomicPath,"new",err));
    assert(Get(atomicPath.u8string())=="new");
    assert(!Storage::ReplaceFile(base/"source","bad",err));
    assert(fs::is_directory(base/"source"));
    const auto portable=nlohmann::json::parse(full.files.at("character_logins.json"));
    assert(CharacterActivity::DecodePortableLogins(portable).at({hero,{}})==2000);
    assert(!portable.at("entries")[0].contains("scopes"));
    assert(!portable.at("entries")[0].contains("last_seen"));

    // Single-collection export produces a directly importable JSON file.
    const std::string onlyBuilds = (base / "legacy-export.json").u8string();
    assert(Export(src, Builds, onlyBuilds, false, err));
    Package individual;
    assert(ReadPackage(onlyBuilds, individual, err));
    assert(individual.available == Builds);
    const std::string onlyFashion = (base / "fashion_library.json").u8string();
    assert(Export(src, AlterEgo::Backup::Fashion, onlyFashion, false, err));
    assert(ReadPackage(onlyFashion, individual, err));
    assert(individual.available == AlterEgo::Backup::Fashion);

    // Merge skips matching IDs, preserves existing values, and adds new entries.
    Put(FilePath(dst,"build_library.json"),R"({"builds":[{"id":"build-a","name":"Local version","profession":"Warrior"},{"id":"build-b","name":"Local B","profession":"Guardian"}]})");
    Put(FilePath(dst,"fashion_library.json"),R"({"version":1,"looks":[]})");
    Settings::Save(dst,"settings.json",nlohmann::json{{"show_age",false}});
    Plan plan;
    assert(Prepare(dst, full, Builds|AlterEgo::Backup::Fashion|Other, false, plan, err));
    // An invalid incoming profession must not reach restore or alter the local graph.
    {
        auto bad=full;
        auto packet=nlohmann::json::parse(bad.files.at("library.json"));
        packet["loadouts"]["components"]["base_build"][0]["data"].erase("profession");
        bad.files["library.json"]=packet.dump();
        Plan rejected;
        assert(!Prepare(dst,bad,Builds,false,rejected,err)&&!err.empty());
        NativeLibrary::Snapshot retained;
        assert(NativeLibrary::RuntimeStore().Read(retained,err));
        assert(Composable::ToJson(retained.loadouts)==Composable::ToJson(plan.before.loadouts));
    }
    assert(plan.buildAdded == 0 && plan.buildSkipped == 1);
    assert(plan.fashionAdded == 1 && plan.fashionSkipped == 0);
    assert(plan.otherSkipped == 1);
    std::string recovery;
    assert(Apply(dst, plan, recovery, err));
    assert(Exists(recovery));
    NativeLibrary::Snapshot native;
    assert(NativeLibrary::RuntimeStore().Read(native,err));
    nlohmann::json merged;assert(Composable::ToLegacy(native.loadouts,merged,err));
    assert(merged["builds"].size() == 2);
    assert(merged["builds"][0]["name"] == "Local version");
    assert(native.fashion.size()==1);
    assert(native.fashion[0].source_identity&&*native.fashion[0].source_identity==sourceIdentity);
    assert(native.fashion[0].associations.size()==1&&native.fashion[0].associations[0]==sourceIdentity);
    // Merge must preserve the existing local Loadout, including its absent
    // provenance. The replacement test below verifies incoming provenance.
    assert(!Composable::FindLoadout(native.loadouts,"build-a")->metadata.contains("source_identity"));
    assert(Settings::Load(dst,"settings.json")->at("show_age")==false);
    assert(Get(FilePath(dst,"portraits/a.png")) == portrait);
    {
        auto bad=full;bad.files["portraits/a.png"]=portrait.substr(0,33);
        Plan rejected;assert(!Prepare(dst,bad,Other,true,rejected,err));
        rejected={};rejected.writeFiles["portraits/a.png"]="invalid";
        std::string rejectedRecovery;
        assert(!Apply(dst,rejected,rejectedRecovery,err));
        assert(Get(FilePath(dst,"portraits/a.png"))==portrait&&rejectedRecovery.empty());
        assert(Get(FilePath(dst,"fonts/fixture.ttf"))==font);
        bad=full;bad.files["fonts/fixture.ttf"]=font.substr(0,12);
        assert(!Prepare(dst,bad,Other,true,rejected,err));
        rejected={};rejected.writeFiles["fonts/fixture.ttf"]="invalid";
        assert(!Apply(dst,rejected,rejectedRecovery,err));
        assert(Get(FilePath(dst,"fonts/fixture.ttf"))==font&&rejectedRecovery.empty());
        size_t count=0;
        assert(!ValidateCollection("fonts/bad.ttf","invalid",count,err));
        assert(!ValidateCollection("portraits/a.png",std::string(ExternalResource::ArtworkBytes+1,'x'),count,err));
    }
    assert(!Exists(FilePath(dst,"character_activity.json")));
    assert(CharacterLoadout::DecodePortable(nlohmann::json::parse(Get(FilePath(dst,"character_loadouts.json")))).count(preference));
    assert(PetOwnership::DecodePortable(nlohmann::json::parse(Get(FilePath(dst,"character_pets.json")))).size()==2);
    assert(CharacterActivity::DecodePortableLogins(nlohmann::json::parse(Get(FilePath(dst,"character_logins.json")))).at({hero,{}})==2000);
    Put(FilePath(dst,"character_logins.json"),CharacterActivity::EncodeLoginHistory({{hero,3000}}).dump());

    // Replace a selected collection, never touch unchecked collections.
    assert(Prepare(dst, full, AlterEgo::Backup::Fashion, true, plan, err));
    assert(plan.libraryChanged&&plan.writeFiles.empty());
    assert(Apply(dst, plan, recovery, err));
    assert(NativeLibrary::RuntimeStore().Read(native,err)&&native.loadouts.loadouts.size()==2);

    // Restore "Other" only, preserving builds and fashion.
    assert(Prepare(dst, full, Other, true, plan, err));
    assert(Apply(dst, plan, recovery, err));
    assert(Settings::Load(dst,"settings.json")->at("show_age")==true);
    assert(Settings::Load(dst,"settings.json")->at("event_reminder_sound")==false);
    assert(Settings::Load(dst,"settings.json")->at("event_reminders_v1")==reminderPreference);
    assert(Settings::Load(dst,"settings.json")->at("vault_auto_alarm_v1")==autoAlarmPreference);
    assert(Settings::Load(dst,"settings.json")->at("font").at("default_scale_percent")==125);
    assert(!Exists(FilePath(dst,"settings.json"))&&!Exists(FilePath(dst,"session.json"))&&!Exists(FilePath(dst,"ach_tracked.json")));
    assert(CharacterActivity::DecodePortableLogins(nlohmann::json::parse(Get(FilePath(dst,"character_logins.json")))).at({hero,{}})==3000);

    assert(Prepare(dst,full,Builds,true,plan,err));
    assert(Apply(dst,plan,recovery,err));
    assert(NativeLibrary::RuntimeStore().Read(native,err)&&native.loadouts.loadouts.size()==1);
    assert(Composable::FindLoadout(native.loadouts,"build-a")->metadata.at("source_identity")==CharacterIdentity::EncodeProvenance(sourceIdentity));

    // Empty collection files are valid backups and may clear a selected collection.
    Put((base/"empty.json").u8string(), R"({"builds":[]})");
    Package empty;
    assert(ReadPackage((base/"empty.json").u8string(), empty, err));
    assert(Prepare(dst, empty, Builds, true, plan, err));
    assert(Apply(dst, plan, recovery, err));
    assert(NativeLibrary::RuntimeStore().Read(native,err)&&native.loadouts.loadouts.empty());
    assert(!Exists(FilePath(dst,"build_library.json")));
    assert(!Prepare(dst, empty, AlterEgo::Backup::Fashion, true, plan, err));

    // Corrupt CRC and archive traversal must fail before touching any files.
    std::string bytes = Get(allZip);
    bytes[36] ^= 1;
    Put((base/"broken.zip").u8string(),bytes);
    Package invalid;
    assert(!ReadPackage((base/"broken.zip").u8string(),invalid,err));
    BackupZip::Entries evil{{"../settings.json","{}"}};
    assert(!BackupZip::WriteStored(evil,(base/"evil.zip").u8string(),err));

    // A manually named settings JSON can be restored individually.
    const std::string settings = (base/"settings.json").u8string();
    Put(settings, R"({"font":{"px":18}})");
    assert(ReadPackage(settings, individual, err));
    assert(individual.available == Other);
    // Manually renamed JSON still resolves to the correct settings collection.
    const std::string renamed = (base/"my_settings_backup.json").u8string();
    Put(renamed, R"({"show_qa_icon":false,"auto_refresh_enabled":false})");
    assert(ReadPackage(renamed, individual, err));
    assert(individual.available == Other);
    assert(individual.files.count("settings.json") == 1);
    // A real native companion graph survives selective ZIP replacement.
    // Keep independent unused records, shared IDs, exact inactive order and
    // unknown extensions. A stale restore must leave the newer graph intact.
    {
        namespace C=AlterEgo::Composable;
        namespace N=AlterEgo::NativeLibrary;
        using Json=C::Json;
        auto& store=N::RuntimeStore();
        store.Close();assert(store.Open(src,err));
        N::Snapshot before;assert(store.Read(before,err));auto source=before;
        Json ranger={{"id","ranger"},{"name","Ranger"},{"profession","Ranger"},{"pets",{1,2,3,4}}};
        Json revenant={{"id","rev"},{"name","Revenant"},{"profession","Revenant"},{"legend_codes",{1,2,3,4}},
            {"inactive_rev_skills",{600,500,400,0,20,10}}};
        assert(N::PutLoadout(source.loadouts,ranger,err)&&N::PutLoadout(source.loadouts,revenant,err));
        assert(C::DuplicateLoadout(source.loadouts,"ranger","ranger-peer","Peer",10,err));
        const auto petId=C::FindLoadout(source.loadouts,"ranger")->refs.at("pets");
        auto* pet=C::Find(source.loadouts,"pets",petId);pet->data["future"]=Json::array({5,0,4});
        auto unused=*pet;unused.id="unused-companion";unused.name="Unused companion";
        source.loadouts.components["pets"].push_back(unused);
        assert(store.Commit(before,source,err));
        const auto zip=(base/"companion-native.zip").u8string();
        assert(Export(src,Builds|AlterEgo::Backup::Fashion,zip,true,err));
        Package companionPackage;assert(ReadPackage(zip,companionPackage,err));
        store.Close();assert(store.Open(dst,err));N::Snapshot local;
        assert(store.Read(local,err));
        assert(Prepare(dst,companionPackage,Builds,true,plan,err));
        assert(Apply(dst,plan,recovery,err));
        N::Snapshot restored;assert(store.Read(restored,err));
        assert(C::ToJson(restored.loadouts)==C::ToJson(source.loadouts));
        assert(restored.fashion.size()==local.fashion.size());
        assert(C::FindLoadout(restored.loadouts,"ranger-peer")->refs.at("pets")==petId);
        assert(C::Find(restored.loadouts,"pets","unused-companion"));
        const auto graph=C::ToJson(restored.loadouts);
        assert(Prepare(dst,companionPackage,AlterEgo::Backup::Fashion,true,plan,err));
        assert(Apply(dst,plan,recovery,err)&&store.Read(restored,err));
        assert(C::ToJson(restored.loadouts)==graph);
        assert(Prepare(dst,companionPackage,Builds,true,plan,err));
        auto newer=restored;C::FindLoadout(newer.loadouts,"ranger")->metadata["name"]="Newer local name";
        assert(store.Commit(restored,newer,err));
        plan.writeFiles["settings.json"]=R"({"show_age":false})";
        plan.writeFiles["clears_ui.json"]=R"({"expanded":[true,false,true,false]})";
        const auto beforeSettings=Settings::Load(dst,"settings.json");
        assert(!Settings::Load(dst,"clears_ui.json"));
        assert(!Apply(dst,plan,recovery,err));
        assert(Settings::Load(dst,"settings.json")==beforeSettings&&!Settings::Load(dst,"clears_ui.json"));
        assert(store.Read(restored,err)&&C::ToJson(restored.loadouts)==C::ToJson(newer.loadouts));
    }
    NativeLibrary::RuntimeStore().Close();
    return 0;
}
