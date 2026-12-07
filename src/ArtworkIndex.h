#pragma once
#include "ConnectionOwner.h"
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <optional>
#include <vector>
#include <chrono>

namespace AlterEgo::ArtworkIndex {
inline constexpr int ApplicationId=0x41453157; // AE1W
inline constexpr int SchemaVersion=1;
inline constexpr int64_t RetrySeconds=7LL*86400;
inline bool LocalProbeDue(std::chrono::steady_clock::time_point now,std::chrono::steady_clock::time_point last,std::chrono::seconds interval){
    return now<last||now-last>=interval;
}
class Connection final : public Database::Connection {
public:
    Connection(const std::string& path,OpenMode mode);
};
Database::ConnectionOwner<Connection>& Owner();
template<class Fn> auto WithDb(const std::filesystem::path& path,Fn fn) {
    return Owner().Call(path,Database::Connection::OpenMode::Create,std::move(fn));
}
struct Icons {
    std::unordered_map<uint32_t,std::string> latest;
    std::unordered_map<std::string,std::string> files;
    bool NeedsStore(const std::string& key,const std::string& extension,uint32_t id,bool promote)const{
        const auto file=files.find(key);const auto last=latest.find(id);
        return file==files.end()||file->second!=extension||failures.count(key)||(promote&&(last==latest.end()||last->second!=key));
    }
    std::unordered_map<std::string,int64_t> failures;
};
// Validates only deterministic filenames below the designated texture directory.
// Empty means no usable local file; no network requests or database operations.
std::filesystem::path FindIcon(const std::filesystem::path& cache,const std::string& key);
// Only worker-side unknown-version recovery. A complete, bounded match set
// is necessary before choosing a unique candidate. No mtime ordering.
struct LocalCandidate {std::string version;std::filesystem::path path;};
struct Discovery {bool complete=false;std::vector<LocalCandidate> candidates;};
Discovery DiscoverVersions(const std::filesystem::path& cache,uint32_t id,bool preview,const std::atomic<bool>& stop);
void AdoptLocalPreview(Database::Connection& db,uint32_t id,const std::string& revision,bool supersedesMissing);
Icons ReadIcons(Database::Connection& db,int64_t now);
struct IconUpdate {std::string key,extension;bool promote=false;};
bool StoreIcons(Database::Connection& db,const std::vector<IconUpdate>& changes);
bool StoreIcon(Database::Connection& db,const std::string& key,const std::string& extension,bool promote);
void ForgetIcon(Database::Connection& db,const std::string& key);
void RecordIconFailure(Database::Connection& db,const std::string& key,int64_t stamp);
void ClearIconFailure(Database::Connection& db,const std::string& key);
// Copy only qualified records; caller may remove legacy source after successful
// return. The source is never removed here. A failed migration rolls back.
bool ImportLegacyIcons(const std::filesystem::path& cache,const std::filesystem::path& dbPath,int64_t now);
bool ReconstructionNeeded(Database::Connection& db);
bool Start(const std::filesystem::path& root);
// Must precede public seed import; copies only locally qualified artwork.
bool ImportLegacyWiki(const std::filesystem::path& root,int64_t now);
void InvalidateLegacySkinFailures(Database::Connection& db);
void SetWikiSkinFailure(Database::Connection& db,uint32_t id,int64_t stamp);
void SetWikiCurrencyFailure(Database::Connection& db,const std::string& key,int64_t stamp);
std::filesystem::path FindPreview(const std::filesystem::path& cache,uint32_t id,const std::string& revision);
std::filesystem::path FindCurrency(const std::filesystem::path& cache,const std::string& key);
void StorePreviewFile(Database::Connection& db,uint32_t id,const std::string& revision);
void StoreCurrencyFile(Database::Connection& db,const std::string& key);
void ForgetCurrencyFile(Database::Connection& db,const std::string& key);
bool CanWriteWiki(const std::filesystem::path& cache,const std::string& filename);
void ForgetPreviewFile(Database::Connection& db,uint32_t id,const std::string& revision);
bool WikiReconstructionNeeded(Database::Connection& db);
bool ReconstructWiki(const std::filesystem::path& cache,const std::filesystem::path& dbPath,const std::atomic<bool>& stop);
std::unordered_map<uint32_t,std::string> ReadPreviewFallbacks(Database::Connection& db);
struct WikiFiles {
    std::unordered_map<uint32_t,std::unordered_set<std::string>> previews;
    std::unordered_set<std::string> currencies;
    bool HasPreview(uint32_t id,const std::string& revision)const{
        const auto it=previews.find(id);return it!=previews.end()&&it->second.count(revision);
    }
};
WikiFiles ReadWikiFiles(Database::Connection& db);
// Existing artwork worker calls this, not render or startup. Batches commit
// independently; interrupted scans retain prior qualified work. A unique
// version can be an offline fallback; multiple versions do not imply recency.
bool ReconstructIcons(const std::filesystem::path& cache,const std::filesystem::path& dbPath,const std::atomic<bool>& stop);
}
