#pragma once
#include "AtomicFile.h"
#include "PublicDatabaseIdentity.h"
#include <filesystem>
#include <fstream>
#include <chrono>
#include <mutex>
#include <string>
#include <nlohmann/json.hpp>

namespace AlterEgo::Storage {
// Reserved independent Storage Rev 1 identities. Experimental owners keep
// their existing IDs until converted; never reinterpret those files.
namespace Rev1 {
inline constexpr int AccountsApplicationId=0x41453141; // AE1A
inline constexpr int SettingsApplicationId=0x41453153; // AE1S
inline constexpr int LibraryApplicationId=0x4145314c; // AE1L
inline constexpr int RetiredPublicApplicationId=0x41453150; // AE1P
inline constexpr int PublicApplicationId=ArenaNet.applicationId;
inline constexpr int WikiApplicationId=Wiki.applicationId;
inline constexpr int AccountCacheApplicationId=0x41453143; // AE1C
inline constexpr int AccountCacheSchemaVersion=23; // independent private cache revision
inline constexpr int MarketApplicationId=0x4145314d; // AE1M
}
inline constexpr int kAccountRegistryApplicationId=Rev1::AccountsApplicationId;
inline constexpr int kAccountRegistrySchemaVersion=Rev1::SchemaVersion;
struct Paths {
    explicit Paths(const std::string& root) : base(std::filesystem::u8path(root)) {}
    std::filesystem::path base;
    std::filesystem::path ConfigDirectory() const { return base/"config"; }
    std::filesystem::path LifecycleLog() const { return base/"logs"/"lifecycle.log"; }
    std::filesystem::path LibraryDirectory() const { return base/"library"; }
    std::filesystem::path CacheDirectory() const { return base/"cache"; }
    std::filesystem::path Accounts() const { return ConfigDirectory()/"accounts.db"; }
    std::filesystem::path Library() const { return LibraryDirectory()/"library.db"; }
    std::filesystem::path Settings() const { return ConfigDirectory()/"settings.db"; }
    std::filesystem::path PublicCache() const { return CacheDirectory()/Rev1::ArenaNet.filename; }
    std::filesystem::path WikiCache() const { return CacheDirectory()/Rev1::Wiki.filename; }
    std::filesystem::path RetiredPublicCache() const { return CacheDirectory()/"public.db"; }
    std::filesystem::path RetiredArtworkReset() const { return CacheDirectory()/"retired-artwork-reset"; }
    std::filesystem::path PublicSeedInput() const { return base/"public-seed"; }
    std::filesystem::path LiveDirectory() const { return base/"live"; }
    std::filesystem::path AccountCache() const { return CacheDirectory()/"private.db"; }
    std::filesystem::path MarketCache() const { return CacheDirectory()/"market.db"; }
    std::filesystem::path ArtworkCache() const { return CacheDirectory()/"artwork.db"; }
    std::filesystem::path Textures() const { return CacheDirectory()/"textures"; }
    std::filesystem::path WikiImages() const { return CacheDirectory()/"wiki_images"; }
    std::filesystem::path Migration() const { return base/"backups"/"migration"; }
    std::filesystem::path Recovery() const { return base/"backups"/"recovery"; }
    std::filesystem::path CacheQuarantine() const { return base/"backups"/"cache-quarantine"; }
    std::filesystem::path CacheMaintenanceRequest() const { return ConfigDirectory()/"cache-maintenance-request"; }
    std::filesystem::path Portraits() const { return base/"portraits"; }
    std::filesystem::path Fonts() const { return base/"fonts"; }
};
// Portraits are cosmetic user-managed files keyed by the displayed character
// name, not account identity. Reject unsafe Windows filename components.
inline std::string PortraitStem(const std::string& name) {
    if(name.empty()||name.size()>240||name.back()=='.'||name.back()==' ')return {};
    for(unsigned char ch:name)
        if(ch<32||ch==127||ch=='/'||ch=='\\'||ch==':'||ch=='*'||ch=='?'||
           ch=='"'||ch=='<'||ch=='>'||ch=='|')return {};
    auto device=name.substr(0,name.find('.'));
    while(!device.empty()&&device.back()==' ')device.pop_back();
    for(auto& ch:device)if(ch>='a'&&ch<='z')ch=static_cast<char>(ch-'a'+'A');
    if(device=="CON"||device=="PRN"||device=="AUX"||device=="NUL"||
       device=="CONIN$"||device=="CONOUT$")return {};
    if((device.compare(0,3,"COM")==0||device.compare(0,3,"LPT")==0)&&
       ((device.size()==4&&device[3]>='1'&&device[3]<='9')||
        device.substr(3)=="\xC2\xB9"||device.substr(3)=="\xC2\xB2"||device.substr(3)=="\xC2\xB3"))return {};
    return name;
}
inline bool ConfigName(const std::string& name) {
    return name=="settings.json" || name=="session.json" ||
           name=="char_sort.json" || name=="clears_ui.json" || name=="character_activity.json" || name=="character_loadouts.json" || name=="character_pets.json";
}
inline bool DurableName(const std::string& name) {
    return name=="ach_tracked.json" || name=="login_times.json" || name=="character_logins.json";
}
inline std::filesystem::path Destination(const Paths& paths, const std::string& name) {
    if (ConfigName(name)) return paths.ConfigDirectory()/name;
    if (DurableName(name)) return paths.LibraryDirectory()/name;
    return paths.base/std::filesystem::u8path(name);
}
inline std::string ReadMigrationBytes(const std::filesystem::path& path) {
    std::ifstream f(path,std::ios::binary|std::ios::ate);
    if (!f) throw std::runtime_error("Cannot read migration source");
    const auto n=f.tellg();
    if (n<0 || n>64*1024*1024) throw std::runtime_error("Invalid migration size");
    std::string bytes(static_cast<size_t>(n),'\0');
    f.seekg(0);
    if (!bytes.empty()) f.read(&bytes[0],static_cast<std::streamsize>(bytes.size()));
    if (!f) throw std::runtime_error("Incomplete migration source");
    return bytes;
}
inline void WriteMigrationBytes(const std::filesystem::path& path, const std::string& bytes) {
    std::ofstream f(path,std::ios::binary|std::ios::trunc);
    if (!f || !f.write(bytes.data(),static_cast<std::streamsize>(bytes.size())))
        throw std::runtime_error("Cannot stage migration file");
    f.flush(); f.close();
    if (!f || ReadMigrationBytes(path)!=bytes)
        throw std::runtime_error("Migration verification failed");
}
// Active and portable staging paths never probe experimental root files.
inline std::string CanonicalFile(const std::string& root,const std::string& name){
    return Destination(Paths(root),name).u8string();
}
// The original Pie or Cake v2 login_times.json is the one remaining root
// JSON staging compatibility path. Preserve verified archive/publication
// safeguards and never replace a canonical pending import.
inline std::string OriginalLoginHistoryPath(const std::string& root) {
    const Paths paths(root);
    const std::string name="login_times.json";
    const auto dest=Destination(paths,name);
    static std::mutex mutex;
    std::lock_guard<std::mutex> lock(mutex);
    const auto old=paths.base/name;
    std::error_code ec;
    if (std::filesystem::exists(dest,ec)) return dest.u8string();
    if (ec) return old.u8string();
    const bool legacy=std::filesystem::exists(old,ec);
    if (ec) return old.u8string();
    try {
        std::filesystem::create_directories(dest.parent_path());
        if (!legacy) return dest.u8string();
        const auto bytes=ReadMigrationBytes(old);
        const auto parsed=nlohmann::json::parse(bytes,nullptr,false);
        if (!parsed.is_object()) return old.u8string();
        // Unique archive and separate staging inode; truncating active JSON
        // must never change its migration backup.
        const auto parent=paths.Migration();
        std::filesystem::create_directories(parent);
        std::filesystem::path archive;
        for (unsigned n=0;n<100;++n) {
            auto candidate=parent/("config-"+std::to_string(
                std::chrono::system_clock::now().time_since_epoch().count())+"-"+std::to_string(n));
            if (std::filesystem::create_directory(candidate)) { archive=candidate; break; }
        }
        if (archive.empty()) throw std::runtime_error("Cannot allocate migration directory");
        WriteMigrationBytes(archive/name,bytes);
        const auto stage=archive/(name+".stage");
        WriteMigrationBytes(stage,bytes);
        if (ReadMigrationBytes(old)!=bytes) throw std::runtime_error("Migration source changed");
        std::filesystem::create_hard_link(stage,dest,ec);
#ifdef _WIN32
        // Windows rename fails when a destination already exists.
        if (ec) { ec.clear(); std::filesystem::rename(stage,dest,ec); }
#endif
        if (ec) {
            if (std::filesystem::exists(dest)) return dest.u8string();
            throw std::runtime_error("Cannot publish migration file");
        }
        std::filesystem::remove(stage,ec);
        if (ReadMigrationBytes(dest)==bytes && ReadMigrationBytes(archive/name)==bytes &&
            ReadMigrationBytes(old)==bytes)
            std::filesystem::remove(old,ec);
        return dest.u8string();
    } catch (...) {
        ec.clear();
        if (std::filesystem::exists(dest,ec)) return dest.u8string();
        return old.u8string();
    }
}
} // namespace AlterEgo::Storage
