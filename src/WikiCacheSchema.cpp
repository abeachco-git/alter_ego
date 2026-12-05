#include "WikiCacheSchema.h"
#include "WikiEventStore.h"
#include "DatabaseLayout.h"

namespace AlterEgo::Cache {
namespace {
void CreateWikiSchema(Database::Connection& db,int version){
    if(version!=Storage::Rev1::SchemaVersion)throw Database::Error(SQLITE_SCHEMA,"Unknown Wiki cache schema");
    db.Exec(R"SQL(
CREATE TABLE reference_freshness(dataset TEXT PRIMARY KEY CHECK(dataset IN ('wiki_event_timers','wiki_event_timers_attempt')), saved_at INTEGER NOT NULL) STRICT;
CREATE TABLE wiki_cache_state(kind TEXT PRIMARY KEY CHECK(kind='metadata')) STRICT;
CREATE TABLE wiki_skin_metadata(skin_id INTEGER PRIMARY KEY CHECK(skin_id BETWEEN 1 AND 4294967295),
    acquisition TEXT NOT NULL, collection TEXT NOT NULL, set_name TEXT NOT NULL,
    vendor_name TEXT NOT NULL, vendor_location TEXT NOT NULL, vendor_waypoint TEXT NOT NULL,
    vendor_cost TEXT NOT NULL, vendor_cost_keys TEXT NOT NULL) STRICT;
CREATE TABLE wiki_special_event(singleton INTEGER PRIMARY KEY CHECK(singleton=1),
    success INTEGER NOT NULL CHECK(success>=0), attempt INTEGER NOT NULL CHECK(attempt>=0),
    body TEXT NOT NULL CHECK(length(CAST(body AS BLOB))<=4194304),
    CHECK((success=0 AND body='') OR (success>0 AND length(body)>0))) STRICT;
CREATE TABLE wiki_event_starts(label TEXT NOT NULL CHECK(length(label)>0),
    minute INTEGER NOT NULL CHECK(minute BETWEEN 0 AND 1439), PRIMARY KEY(label,minute)) STRICT;
CREATE TABLE wiki_event_snapshot(singleton INTEGER PRIMARY KEY CHECK(singleton=1),
    embedded INTEGER NOT NULL CHECK(embedded IN (0,1))) STRICT;
CREATE TABLE wiki_skin_freshness(skin_id INTEGER PRIMARY KEY CHECK(skin_id BETWEEN 1 AND 4294967295),
    success INTEGER NOT NULL CHECK(success>=0), attempt INTEGER NOT NULL CHECK(attempt>=0)) STRICT;
)SQL");
    WikiEvents::CreateEventSchema(db);
}
}
void VerifyWikiLayout(Database::Connection& db){Database::VerifyLayout<CreateWikiSchema>(db);}
WikiCacheConnection::WikiCacheConnection(const std::string& path,OpenMode mode)
    : Database::Connection(path,mode,ExpectedSchema{Storage::Rev1::WikiApplicationId,Storage::Rev1::SchemaVersion,
          true,VerifyWikiLayout},JournalMode::Wal,SyncMode::Normal){
    if(Scalar("PRAGMA application_id")==0)
        Database::Migrate(*this,Storage::Rev1::WikiApplicationId,Storage::Rev1::SchemaVersion,CreateWikiSchema);
}
Database::ConnectionOwner<WikiCacheConnection>& WikiCacheOwner(){
    static Database::ConnectionOwner<WikiCacheConnection> owner;
    return owner;
}
}
