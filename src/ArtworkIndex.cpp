#include "ArtworkIndex.h"
#include "ArtworkRequest.h"
#include "CachePathGuard.h"
#include "CacheMaintenance.h"
#include "ExternalResourceSafety.h"
#include "StoragePaths.h"
#include "PublicCacheSchema.h"
#include "WikiArtworkCore.h"
#include "WikiPreviewStore.h"
#include <fstream>
#include <sstream>
#include <unordered_set>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace AlterEgo::ArtworkIndex {
namespace fs=std::filesystem;
namespace {
void CreateSchema(Database::Connection& db,int version) {
    if(version!=1)throw Database::Error(SQLITE_MISUSE,"Unknown artwork schema");
    db.Exec(R"SQL(
CREATE TABLE icon_files(key TEXT PRIMARY KEY,owner INTEGER NOT NULL CHECK(owner BETWEEN 1 AND 4294967295),extension TEXT NOT NULL CHECK(extension IN ('.png','.jpg'))) STRICT;
CREATE INDEX icon_files_owner ON icon_files(owner);
CREATE TABLE icon_latest(owner INTEGER PRIMARY KEY CHECK(owner BETWEEN 1 AND 4294967295),key TEXT NOT NULL REFERENCES icon_files(key) ON DELETE CASCADE) STRICT;
CREATE TABLE icon_failures(key TEXT PRIMARY KEY,failed_at INTEGER NOT NULL CHECK(failed_at>0)) STRICT;
CREATE TABLE artwork_state(name TEXT PRIMARY KEY) STRICT;
CREATE TABLE wiki_preview_files(skin_id INTEGER NOT NULL CHECK(skin_id BETWEEN 1 AND 4294967295),revision TEXT NOT NULL,PRIMARY KEY(skin_id,revision)) STRICT;
CREATE TABLE wiki_currency_files(currency TEXT PRIMARY KEY CHECK(length(currency)>0)) STRICT;
CREATE TABLE wiki_preview_sources(skin_id INTEGER PRIMARY KEY CHECK(skin_id BETWEEN 1 AND 4294967295),file TEXT NOT NULL,url TEXT NOT NULL,page TEXT NOT NULL,revision TEXT NOT NULL,verified_at INTEGER NOT NULL CHECK(verified_at>0),selection_version INTEGER NOT NULL CHECK(selection_version BETWEEN 1 AND 2147483647)) STRICT;
CREATE TABLE wiki_skin_failures(skin_id INTEGER PRIMARY KEY CHECK(skin_id BETWEEN 1 AND 4294967295),failed_at INTEGER NOT NULL CHECK(failed_at>=0)) STRICT;
CREATE TABLE wiki_currency_failures(currency TEXT PRIMARY KEY CHECK(length(currency)>0),failed_at INTEGER NOT NULL CHECK(failed_at>=0)) STRICT;
)SQL");
}
bool State(Database::Connection& db,const std::string& name) {
    auto q=db.Prepare("SELECT 1 FROM artwork_state WHERE name=?");q.Bind(1,name);return q.Step();
}
void Mark(Database::Connection& db,const std::string& name) {
    auto q=db.Prepare("INSERT OR IGNORE INTO artwork_state VALUES(?)");q.Bind(1,name);q.Execute();
}
bool NumericKey(const std::string& key) {
    return key.size()<=75&&(ArtworkRequest::VersionOwner(key)||ArtworkRequest::VersionOwner(key+"_"+std::string(64,'0')));
}
uint32_t PlainId(const std::string& key) {
    return key.size()<=10?ArtworkRequest::VersionOwner(key+"_"+std::string(64,'0')):0;
}
fs::path ValidWikiFile(const fs::path& cache,const std::string& filename){
    try{
        const auto base=fs::canonical(cache.parent_path());
        const auto relative=cache.filename()/"wiki_images"/filename;
        Storage::CheckMaintenancePath(base,relative);
        const auto file=base/relative;
        if(ExternalResource::LocalAssetValid(file))return file;
    }catch(...){}
    return {};
}
bool ValidExtension(const std::string& ext){return ext==".png"||ext==".jpg";}
bool LiveFailure(int64_t stamp,int64_t now){return stamp>0&&stamp<=now&&now-stamp<RetrySeconds;}
void PutIcon(Database::Connection& db,const std::string& key,const std::string& ext,bool promote) {
    const auto owner=ArtworkRequest::VersionOwner(key);
    if(!owner||!ValidExtension(ext))throw Database::Error(SQLITE_MISUSE,"Invalid artwork identity");
    auto put=db.Prepare("INSERT INTO icon_files VALUES(?,?,?) ON CONFLICT(key) DO UPDATE SET extension=excluded.extension");
    put.Bind(1,key);put.Bind(2,owner);put.Bind(3,ext);put.Execute();
    if(promote){
        auto latest=db.Prepare("INSERT INTO icon_latest VALUES(?,?) ON CONFLICT(owner) DO UPDATE SET key=excluded.key");
        latest.Bind(1,owner);latest.Bind(2,key);latest.Execute();
    }
    ClearIconFailure(db,key);
}
void AdoptUnique(Database::Connection& db) {
    db.Exec("INSERT OR IGNORE INTO icon_latest SELECT owner,MIN(key) FROM icon_files GROUP BY owner HAVING COUNT(*)=1");
}
}
Connection::Connection(const std::string& path,OpenMode mode)
    :Database::Connection(path,mode,ExpectedSchema{ApplicationId,SchemaVersion},JournalMode::Wal,SyncMode::Normal) {
    if(Scalar("PRAGMA application_id")==0)Database::Migrate(*this,ApplicationId,SchemaVersion,CreateSchema);
}
Database::ConnectionOwner<Connection>& Owner(){static Database::ConnectionOwner<Connection> owner;return owner;}
fs::path FindIcon(const fs::path& cache,const std::string& key) {
    if(!NumericKey(key))return {};
    try{
        const auto base=fs::canonical(cache.parent_path());
        for(const auto* ext:{".png",".jpg"}){
            const auto relative=cache.filename()/"textures"/(key+ext);
            Storage::CheckMaintenancePath(base,relative);
            const auto file=base/relative;
            if(ExternalResource::LocalAssetValid(file))return file;
        }
    }catch(...){}
    return {};
}
Discovery DiscoverVersions(const fs::path& cache,uint32_t id,bool preview,const std::atomic<bool>& stop){
    Discovery result;
    if(!id||stop)return result;
    try{
        const auto base=fs::canonical(cache.parent_path());
        const auto relative=cache.filename()/(preview?"wiki_images":"textures");
        Storage::CheckMaintenancePath(base,relative);
        const auto dir=base/relative;
        if(!fs::exists(dir)){result.complete=true;return result;}
        const auto prefix=std::to_string(id)+"_";
        std::unordered_set<std::string> seen;
        size_t matches=0;
        uintmax_t validationBytes=0;
        const auto inspect=[&](const fs::path& filename){
            const auto stem=filename.stem().u8string(),ext=filename.extension().u8string();
            if(stem.rfind(prefix,0)!=0)return true;
            if(++matches>64||stop)return false;
            if(preview?ext!=".jpg":!ValidExtension(ext))return true;
            const auto version=preview?stem.substr(prefix.size()):stem;
            if(preview?!WikiArtwork::SafeRevision(version):ArtworkRequest::VersionOwner(version)!=id)return true;
            if(!seen.insert(version).second)return true;
            // Bound total candidate validation independently of file count.
            // Conservative accounting includes both possible icon extensions.
            for(const auto* suffix: {".png",".jpg"}){
                if(preview&&std::string_view(suffix)!=".jpg")continue;
                const auto name=preview?prefix+version+suffix:version+suffix;
                const auto relativeFile=relative/name;
                Storage::CheckMaintenancePath(base,relativeFile);
                std::error_code ec;
                const auto size=fs::file_size(base/relativeFile,ec);
                if(!ec&&size<=ExternalResource::ArtworkBytes){
                    validationBytes+=size;
                    if(validationBytes>128u*1024u*1024u)return false;
                }
            }
            const auto path=preview?FindPreview(cache,id,version):FindIcon(cache,version);
            if(!path.empty())result.candidates.push_back({version,path});
            return true;
        };
#ifdef _WIN32
        // Win32 filename-prefix search returns only matching names; no
        // application-level walk of every unrelated texture on routine demand.
        WIN32_FIND_DATAW data{};
        const auto pattern=dir/fs::u8path(prefix+"*");
        const HANDLE search=FindFirstFileW(pattern.c_str(),&data);
        if(search==INVALID_HANDLE_VALUE){
            const auto error=GetLastError();
            result.complete=error==ERROR_FILE_NOT_FOUND||error==ERROR_NO_MORE_FILES;
            return result;
        }
        struct CloseSearch{HANDLE handle;~CloseSearch(){FindClose(handle);}} close{search};
        do{if(!inspect(fs::path(data.cFileName)))return result;}while(FindNextFileW(search,&data));
        result.complete=GetLastError()==ERROR_NO_MORE_FILES&&!stop;
#else
        // Portable native regression backend: bounded traversal, never used
        // by the Windows addon. Fail closed if the cap prevents uniqueness.
        size_t examined=0;
        for(const auto& entry:fs::directory_iterator(dir)){
            if(stop||++examined>250000||!inspect(entry.path().filename()))return result;
        }
        result.complete=!stop;
#endif
    }catch(...){}
    return result;
}
Icons ReadIcons(Database::Connection& db,int64_t now) {
    Icons out;
    Database::Transaction tx(db);
    {
        auto q=db.Prepare("DELETE FROM icon_failures WHERE failed_at>? OR failed_at<=?");
        q.Bind(1,now);q.Bind(2,now-RetrySeconds);q.Execute();
    }
    {
        auto q=db.Prepare("SELECT key,owner,extension FROM icon_files");
        while(q.Step()){
            auto key=q.Text(0),ext=q.Text(2);const auto id=q.Integer(1);
            if(id>0&&id<=UINT32_MAX&&ArtworkRequest::VersionOwner(key)==static_cast<uint32_t>(id)&&ValidExtension(ext))
                out.files.emplace(std::move(key),std::move(ext));
        }
    }
    {
        auto q=db.Prepare("SELECT owner,key FROM icon_latest");
        while(q.Step()){
            const auto owner=q.Integer(0);auto key=q.Text(1);
            if(owner>0&&owner<=UINT32_MAX&&ArtworkRequest::VersionOwner(key)==static_cast<uint32_t>(owner))
                out.latest.emplace(static_cast<uint32_t>(owner),std::move(key));
        }
    }
    {
        auto q=db.Prepare("SELECT key,failed_at FROM icon_failures");
        while(q.Step()){
            auto key=q.Text(0);const auto stamp=q.Integer(1);
            if(ArtworkRequest::VersionOwner(key)&&LiveFailure(stamp,now))out.failures.emplace(std::move(key),stamp);
        }
    }
    tx.Commit();return out;
}
bool StoreIcons(Database::Connection& db,const std::vector<IconUpdate>& changes){
    if(changes.empty())return true;
    if(changes.size()>128)return false;
    for(const auto& change:changes)
        if(!ArtworkRequest::VersionOwner(change.key)||!ValidExtension(change.extension))return false;
    Database::Transaction tx(db);
    for(const auto& change:changes)PutIcon(db,change.key,change.extension,change.promote);
    tx.Commit();return true;
}
bool StoreIcon(Database::Connection& db,const std::string& key,const std::string& extension,bool promote) {
    return StoreIcons(db,{{key,extension,promote}});
}
void ForgetIcon(Database::Connection& db,const std::string& key) {
    if(!ArtworkRequest::VersionOwner(key))return;
    auto q=db.Prepare("DELETE FROM icon_files WHERE key=?");q.Bind(1,key);q.Execute();
}
void RecordIconFailure(Database::Connection& db,const std::string& key,int64_t stamp) {
    if(!ArtworkRequest::VersionOwner(key)||stamp<=0)return;
    auto q=db.Prepare("INSERT INTO icon_failures VALUES(?,?) ON CONFLICT(key) DO UPDATE SET failed_at=MAX(icon_failures.failed_at,excluded.failed_at)");
    q.Bind(1,key);q.Bind(2,stamp);q.Execute();
}
void ClearIconFailure(Database::Connection& db,const std::string& key) {
    auto q=db.Prepare("DELETE FROM icon_failures WHERE key=?");q.Bind(1,key);q.Execute();
}
bool ImportLegacyIcons(const fs::path& cache,const fs::path& dbPath,int64_t now) {
    if(WithDb(dbPath,[](auto& db){return State(db,"legacy-icons");}))return true;
    const auto base=fs::canonical(cache.parent_path());
    const auto relative=cache.filename()/"textures"/"artwork_state.txt";
    Storage::CheckMaintenancePath(base,relative);
    const auto path=base/relative;
    std::vector<std::pair<std::string,std::string>> positives;
    std::vector<std::pair<std::string,int64_t>> failures;
    if(fs::exists(path)){
        std::string bytes;
        if(fs::file_size(path)>0&&!ExternalResource::ReadBoundedFile(path,bytes,32u*1024u*1024u))return false;
        std::istringstream file(bytes);std::string line;
        while(std::getline(file,line)){
            if(line.size()>150)continue;
            std::istringstream in(line);char kind=0;std::string key,extra;int64_t value=0;
            if(!(in>>kind>>key>>value)||(in>>extra))continue;
            const auto owner=ArtworkRequest::VersionOwner(key);if(!owner)continue;
            if(kind=='L'&&value==owner){
                const auto local=FindIcon(cache,key);
                if(!local.empty())positives.emplace_back(key,local.extension().u8string());
            }else if(kind=='F'&&LiveFailure(value,now))failures.emplace_back(key,value);
        }
    }
    WithDb(dbPath,[&](auto& db){
        Database::Transaction tx(db);
        if(!State(db,"legacy-icons")){
            for(const auto& entry:failures)RecordIconFailure(db,entry.first,entry.second);
            for(const auto& entry:positives)PutIcon(db,entry.first,entry.second,true);
            Mark(db,"legacy-icons");
        }
        tx.Commit();
    });
    return true;
}
bool ReconstructionNeeded(Database::Connection& db){return !State(db,"icons-reconstructed");}
bool ReconstructIcons(const fs::path& cache,const fs::path& dbPath,const std::atomic<bool>& stop) {
    if(!WithDb(dbPath,ReconstructionNeeded))return true;
    const auto base=fs::canonical(cache.parent_path());
    const auto relative=cache.filename()/"textures";
    Storage::CheckMaintenancePath(base,relative);
    const auto dir=base/relative;
    // Reopening after interruption skips the already-qualified entries.
    auto known=WithDb(dbPath,[](auto& db){
        std::unordered_set<std::string> keys;
        auto q=db.Prepare("SELECT key FROM icon_files");
        while(q.Step())keys.insert(q.Text(0));
        return keys;
    });
    std::vector<std::pair<std::string,std::string>> batch;
    const auto flush=[&]{
        if(batch.empty())return;
        WithDb(dbPath,[&](auto& db){
            Database::Transaction tx(db);
            for(const auto& entry:batch)PutIcon(db,entry.first,entry.second,false);
            tx.Commit();
        });
        batch.clear();
    };
    std::size_t examined=0;
    if(fs::exists(dir))for(const auto& entry:fs::directory_iterator(dir)){
        if(stop||++examined>250000){flush();return false;}
        const auto ext=entry.path().extension().u8string();
        const auto key=entry.path().stem().u8string();
        if(!ValidExtension(ext)||!ArtworkRequest::VersionOwner(key)||known.count(key))continue;
        const auto valid=FindIcon(cache,key);
        if(valid.empty())continue;
        known.insert(key);batch.emplace_back(key,valid.extension().u8string());
        if(batch.size()>=128)flush();
    }
    flush();
    if(stop)return false;
    WithDb(dbPath,[](auto& db){
        Database::Transaction tx(db);AdoptUnique(db);Mark(db,"icons-reconstructed");tx.Commit();
    });
    return true;
}
bool Start(const fs::path& root){
    try{
        fs::create_directories(root);
        const auto base=fs::canonical(root);
        const Storage::Paths paths(root.u8string());
        Storage::CheckMaintenancePath(base,"cache/artwork.db");
        fs::create_directories(base/"cache");
        for(const auto* name:{"cache/artwork.db-wal","cache/artwork.db-shm","cache/artwork.db-journal"})
            Storage::CheckMaintenancePath(base,name);
        const auto open=[&]{
            if(!Owner().Start(paths.ArtworkCache()))return false;
            WithDb(paths.ArtworkCache(),[](auto& db){(void)db.Scalar("SELECT count(*) FROM artwork_state");});
            return true;
        };
        try{return open();}
        catch(const Database::Error&){
            (void)Owner().Close();
            // Distinguish unreadable/corrupt artwork from a valid but foreign,
            // newer, blank or otherwise incompatible classified database.
            bool damaged=false;
            if(fs::is_regular_file(paths.ArtworkCache()))try{
                Database::Connection inspect(paths.ArtworkCache().u8string(),Database::Connection::OpenMode::ReadOnly);
                if(inspect.Scalar("PRAGMA application_id")==ApplicationId&&inspect.Scalar("PRAGMA user_version")==SchemaVersion)
                    inspect.Verify();
            }catch(const Database::Error& e){
                const auto code=e.code&0xff;
                damaged=code==SQLITE_CORRUPT||code==SQLITE_NOTADB||code==SQLITE_CONSTRAINT;
            }
            if(!damaged)return false;
            Storage::CheckMaintenancePath(base,"backups/cache-quarantine");
            fs::create_directories(paths.CacheQuarantine());
            fs::path destination;
            for(unsigned n=0;n<100;++n){
                auto candidate=paths.CacheQuarantine()/("artwork-"+std::to_string(
                    std::chrono::system_clock::now().time_since_epoch().count())+"-"+std::to_string(n));
                if(fs::create_directory(candidate)){destination=std::move(candidate);break;}
            }
            if(destination.empty())return false;
            Storage::MaintenanceDetail::Archive archive{base,destination};
            Storage::MaintenanceDetail::ArtworkIndexFiles(archive);
            return open();
        }
    }catch(...){(void)Owner().Close();return false;}
}
bool CanWriteWiki(const fs::path& cache,const std::string& filename){
    try{
        if(filename.rfind("currency_",0)==0){
            if(filename.size()<14||filename.substr(filename.size()-4)!=".png"||!ExternalResource::SafeCacheKey(filename.substr(9,filename.size()-13)))return false;
        }else if(!ExternalResource::SafeCacheKey(filename)||filename.size()<5)return false;
        const auto base=fs::canonical(cache.parent_path());
        const auto relative=cache.filename()/"wiki_images"/filename;
        Storage::CheckMaintenancePath(base,relative);
        auto temporary=relative;temporary+=".part";
        Storage::CheckMaintenancePath(base,temporary);
        return true;
    }catch(...){return false;}
}
fs::path FindPreview(const fs::path& cache,uint32_t id,const std::string& revision){
    if(!id||(!revision.empty()&&!WikiArtwork::SafeRevision(revision)))return {};
    return ValidWikiFile(cache,std::to_string(id)+(revision.empty()?"":"_"+revision)+".jpg");
}
fs::path FindCurrency(const fs::path& cache,const std::string& key){
    if(!ExternalResource::SafeCacheKey(key))return {};
    return ValidWikiFile(cache,"currency_"+key+".png");
}
WikiFiles ReadWikiFiles(Database::Connection& db){
    WikiFiles out;
    auto previews=db.Prepare("SELECT skin_id,revision FROM wiki_preview_files");
    while(previews.Step()){
        const auto id=previews.Integer(0);auto rev=previews.Text(1);
        if(id>0&&id<=UINT32_MAX&&(rev.empty()||WikiArtwork::SafeRevision(rev)))out.previews[static_cast<uint32_t>(id)].insert(std::move(rev));
    }
    auto currencies=db.Prepare("SELECT currency FROM wiki_currency_files");
    while(currencies.Step()){
        auto key=currencies.Text(0);if(ExternalResource::SafeCacheKey(key))out.currencies.insert(std::move(key));
    }
    return out;
}
void StorePreviewFile(Database::Connection& db,uint32_t id,const std::string& revision){
    if(!id||(!revision.empty()&&!WikiArtwork::SafeRevision(revision)))return;
    auto q=db.Prepare("INSERT OR IGNORE INTO wiki_preview_files VALUES(?,?)");q.Bind(1,id);q.Bind(2,revision);q.Execute();
}
void StoreCurrencyFile(Database::Connection& db,const std::string& key){
    if(!ExternalResource::SafeCacheKey(key))return;
    auto q=db.Prepare("INSERT OR IGNORE INTO wiki_currency_files VALUES(?)");q.Bind(1,key);q.Execute();
}
void AdoptLocalPreview(Database::Connection& db,uint32_t id,const std::string& revision,bool supersedesMissing){
    Database::Transaction tx(db);
    StorePreviewFile(db,id,revision);
    // Only clear a failure if the local image satisfies the same source
    // identity. An unverified fallback does not resolve remote verification.
    if(supersedesMissing)SetWikiSkinFailure(db,id,0);
    tx.Commit();
}
void ForgetCurrencyFile(Database::Connection& db,const std::string& key){
    if(!ExternalResource::SafeCacheKey(key))return;
    auto q=db.Prepare("DELETE FROM wiki_currency_files WHERE currency=?");q.Bind(1,key);q.Execute();
}
void ForgetPreviewFile(Database::Connection& db,uint32_t id,const std::string& revision){
    Database::Transaction tx(db);
    auto q=db.Prepare("DELETE FROM wiki_preview_files WHERE skin_id=? AND revision=?");
    q.Bind(1,id);q.Bind(2,revision);q.Execute();
    auto source=db.Prepare("DELETE FROM wiki_preview_sources WHERE skin_id=? AND revision=?");
    source.Bind(1,id);source.Bind(2,revision);source.Execute();tx.Commit();
}
// Invalidate old discovery misses once; preserve all other artwork evidence.
void InvalidateLegacySkinFailures(Database::Connection& db){
    Database::Transaction tx(db);
    const std::string state="wiki_skin_identity_v5";
    if(!State(db,state)){
        db.Exec("DELETE FROM wiki_skin_failures");
        Mark(db,state);
    }
    tx.Commit();
}
void SetWikiSkinFailure(Database::Connection& db,uint32_t id,int64_t stamp){
    if(!id||stamp<0)return;
    if(stamp){
        auto q=db.Prepare("INSERT INTO wiki_skin_failures VALUES(?,?) ON CONFLICT(skin_id) DO UPDATE SET failed_at=MAX(failed_at,excluded.failed_at)");
        q.Bind(1,id);q.Bind(2,stamp);q.Execute();
    }else{auto q=db.Prepare("DELETE FROM wiki_skin_failures WHERE skin_id=?");q.Bind(1,id);q.Execute();}
}
void SetWikiCurrencyFailure(Database::Connection& db,const std::string& key,int64_t stamp){
    if(!ExternalResource::SafeCacheKey(key)||stamp<0)return;
    if(stamp){
        auto q=db.Prepare("INSERT INTO wiki_currency_failures VALUES(?,?) ON CONFLICT(currency) DO UPDATE SET failed_at=MAX(failed_at,excluded.failed_at)");
        q.Bind(1,key);q.Bind(2,stamp);q.Execute();
    }else{auto q=db.Prepare("DELETE FROM wiki_currency_failures WHERE currency=?");q.Bind(1,key);q.Execute();}
}
bool ImportLegacyWiki(const fs::path& root,int64_t now){
    const Storage::Paths paths(root.u8string());
    if(WithDb(paths.ArtworkCache(),[](auto& db){return State(db,"legacy-wiki");}))return true;
    const auto base=fs::canonical(root);
    Storage::CheckMaintenancePath(base,"cache/public.db");
    Cache::Wiki::PreviewSources sources;
    std::vector<std::pair<uint32_t,int64_t>> skins;
    std::vector<std::pair<std::string,int64_t>> currencies;
    const bool present=fs::exists(paths.PublicCache());
    if(present){
        // Read before any public seed adoption or public runtime connection.
        Database::Connection old(paths.PublicCache().u8string(),Database::Connection::OpenMode::ReadOnly,
            Database::Connection::ExpectedSchema{Cache::kPublicApplicationId,Cache::kPublicSchemaVersion});
        Database::Transaction tx(old,Database::Transaction::Mode::Read);
        if(old.Scalar("SELECT count(*) FROM wiki_preview_sources")>250000||
           old.Scalar("SELECT count(*) FROM wiki_skin_failures")>250000||
           old.Scalar("SELECT count(*) FROM wiki_currency_failures")>250000)
            return false;
        sources=Cache::Wiki::ReadPreviewSources(old);
        auto s=old.Prepare("SELECT skin_id,failed_at FROM wiki_skin_failures");
        while(s.Step()){
            const auto id=s.Integer(0),stamp=s.Integer(1);
            if(id>0&&id<=UINT32_MAX&&LiveFailure(stamp,now))skins.emplace_back(static_cast<uint32_t>(id),stamp);
        }
        auto c=old.Prepare("SELECT currency,failed_at FROM wiki_currency_failures");
        while(c.Step()){
            auto key=c.Text(0);const auto stamp=c.Integer(1);
            if(ExternalResource::SafeCacheKey(key)&&LiveFailure(stamp,now))currencies.emplace_back(std::move(key),stamp);
        }
        tx.Commit();
    }
    for(auto it=sources.begin();it!=sources.end();){
        if(it->second.verified>now||FindPreview(paths.CacheDirectory(),it->first,it->second.revision).empty())
            it=sources.erase(it);
        else ++it;
    }
    WithDb(paths.ArtworkCache(),[&](auto& db){
        Database::Transaction tx(db);
        if(!State(db,"legacy-wiki")){
            for(const auto& [id,stamp]:skins)SetWikiSkinFailure(db,id,stamp);
            for(const auto& [key,stamp]:currencies)SetWikiCurrencyFailure(db,key,stamp);
            auto q=db.Prepare("INSERT INTO wiki_preview_sources VALUES(?,?,?,?,?,?,?) ON CONFLICT(skin_id) DO UPDATE SET file=excluded.file,url=excluded.url,page=excluded.page,revision=excluded.revision,verified_at=excluded.verified_at,selection_version=excluded.selection_version WHERE excluded.verified_at>=wiki_preview_sources.verified_at");
            for(const auto& [id,s]:sources){
                q.Bind(1,id);q.Bind(2,s.file);q.Bind(3,s.url);q.Bind(4,s.page);q.Bind(5,s.revision);q.Bind(6,s.verified);q.Bind(7,s.version);q.Execute();q.Reset();
                StorePreviewFile(db,id,s.revision);SetWikiSkinFailure(db,id,0);
            }
            Mark(db,"legacy-wiki");
        }
        tx.Commit();
    });
    // Keep finalized public DDL. Retire only the adopted local artwork rows.
    // A failed cleanup leaves inert compatibility data rather than losing files.
    if(present)try{
        Cache::PublicCacheConnection old(paths.PublicCache().u8string(),Database::Connection::OpenMode::Existing);
        Database::Transaction tx(old);
        old.Exec("DELETE FROM wiki_preview_sources; DELETE FROM wiki_skin_failures; DELETE FROM wiki_currency_failures; DELETE FROM wiki_cache_state WHERE kind='failures'");
        tx.Commit();
        (void)old.Checkpoint();
    }catch(...){}
    return true;
}
bool WikiReconstructionNeeded(Database::Connection& db){return !State(db,"wiki-reconstructed");}
std::unordered_map<uint32_t,std::string> ReadPreviewFallbacks(Database::Connection& db){
    std::unordered_map<uint32_t,std::string> out;
    auto q=db.Prepare("SELECT skin_id,MIN(revision) FROM wiki_preview_files GROUP BY skin_id HAVING COUNT(*)=1");
    while(q.Step()){
        const auto id=q.Integer(0);auto rev=q.Text(1);
        if(id>0&&id<=UINT32_MAX&&(rev.empty()||WikiArtwork::SafeRevision(rev)))out.emplace(static_cast<uint32_t>(id),std::move(rev));
    }
    return out;
}
bool ReconstructWiki(const fs::path& cache,const fs::path& dbPath,const std::atomic<bool>& stop){
    if(!WithDb(dbPath,WikiReconstructionNeeded))return true;
    const auto base=fs::canonical(cache.parent_path());
    const auto relative=cache.filename()/"wiki_images";
    Storage::CheckMaintenancePath(base,relative);
    const auto dir=base/relative;
    auto known=WithDb(dbPath,[](auto& db){
        std::unordered_set<std::string> files;
        auto previews=db.Prepare("SELECT skin_id,revision FROM wiki_preview_files");
        while(previews.Step()){
            auto rev=previews.Text(1);
            files.insert(std::to_string(previews.Integer(0))+(rev.empty()?"":"_"+rev)+".jpg");
        }
        auto currencies=db.Prepare("SELECT currency FROM wiki_currency_files");
        while(currencies.Step())files.insert("currency_"+currencies.Text(0)+".png");
        return files;
    });
    std::vector<std::pair<uint32_t,std::string>> previews;
    std::vector<std::string> currencies;
    const auto flush=[&]{
        if(previews.empty()&&currencies.empty())return;
        WithDb(dbPath,[&](auto& db){
            Database::Transaction tx(db);
            for(const auto& [id,rev]:previews)StorePreviewFile(db,id,rev);
            for(const auto& key:currencies){StoreCurrencyFile(db,key);SetWikiCurrencyFailure(db,key,0);}
            tx.Commit();
        });
        previews.clear();currencies.clear();
    };
    size_t examined=0;
    if(fs::exists(dir))for(const auto& entry:fs::directory_iterator(dir)){
        if(stop||++examined>250000){flush();return false;}
        const auto name=entry.path().filename().u8string(),stem=entry.path().stem().u8string(),ext=entry.path().extension().u8string();
        if(known.count(name))continue;
        if(ext==".png"&&stem.rfind("currency_",0)==0){
            auto key=stem.substr(9);
            if(!FindCurrency(cache,key).empty())currencies.push_back(std::move(key));
        }else if(ext==".jpg"){
            const auto split=stem.find('_');
            const auto id=PlainId(stem.substr(0,split));
            const auto rev=split==std::string::npos?std::string{}:stem.substr(split+1);
            if(id&&(split==std::string::npos||WikiArtwork::SafeRevision(rev))&&!FindPreview(cache,id,rev).empty())previews.emplace_back(id,rev);
        }
        if(previews.size()+currencies.size()>=128)flush();
    }
    flush();
    if(stop)return false;
    WithDb(dbPath,[](auto& db){Mark(db,"wiki-reconstructed");});
    return true;
}
}
