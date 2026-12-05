#include "ArtworkIndex.h"
#include "ArtworkRequest.h"
#include "CachePathGuard.h"
#include "ExternalResourceSafety.h"
#include <fstream>
#include <sstream>
#include <unordered_set>
#include <vector>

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
    return ArtworkRequest::VersionOwner(key)||ArtworkRequest::VersionOwner(key+"_"+std::string(64,'0'));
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
Icons ReadIcons(Database::Connection& db,int64_t now) {
    Icons out;
    Database::Transaction tx(db);
    {
        auto q=db.Prepare("DELETE FROM icon_failures WHERE failed_at>? OR failed_at<=?");
        q.Bind(1,now);q.Bind(2,now-RetrySeconds);q.Execute();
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
bool StoreIcon(Database::Connection& db,const std::string& key,const std::string& extension,bool promote) {
    if(!ArtworkRequest::VersionOwner(key)||!ValidExtension(extension))return false;
    Database::Transaction tx(db);PutIcon(db,key,extension,promote);tx.Commit();return true;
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
}
