#include "WikiDatabase.h"
#include "WikiEventSchema.h"
#include "WikiVaultFactStore.h"
#include "WikiRotationStore.h"
#include "WikiConsumerStore.h"
#include "WikiReferenceStore.h"
#include "DatabaseLayout.h"
#include "PublicDatabaseIdentity.h"

namespace AlterEgo::Cache {
namespace {
void CreateLegacyWikiSchema(Database::Connection& db,int version){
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
void CreateRelationshipWikiSchema(Database::Connection& db,int version){
    CreateLegacyWikiSchema(db,version);
    WikiReference::CreateSchema(db);
}
void CreateEventWikiSchema(Database::Connection& db,int version){
    CreateRelationshipWikiSchema(db,version);
    WikiEvents::CreateConsumerSchema(db);
}
void CreateVaultWikiSchema(Database::Connection& db,int version){
    CreateEventWikiSchema(db,version);
    VaultObjectiveFacts::CreateSchema(db);
}
void CreateRotationWikiSchema(Database::Connection& db,int version){
    CreateVaultWikiSchema(db,version);
    WikiRotations::CreateSchema(db);
}
void CreateConsumerWikiSchema(Database::Connection& db,int version){
    CreateRotationWikiSchema(db,version);
    WikiConsumers::CreateSchema(db);
}
void CreateClassifiedWikiSchema(Database::Connection& db,int version){
    CreateConsumerWikiSchema(db,version);
    WikiEvents::CreateClassificationSchema(db);
}
void CreateAmountWikiSchema(Database::Connection& db,int version){
    CreateClassifiedWikiSchema(db,version);
    WikiReference::CreateAmountSchema(db);
}
void CreateWikiSchema(Database::Connection& db,int version){
    CreateAmountWikiSchema(db,version);
    WikiReference::CreateResourceSchema(db);
}
bool HasClassificationSchema(Database::Connection& db){
    return db.Scalar("SELECT count(*) FROM sqlite_schema WHERE type='table' AND name='wiki_event_classification'")!=0;
}
bool HasConsumerFacts(Database::Connection& db){
    return db.Scalar("SELECT count(*) FROM sqlite_schema WHERE type='table' AND name='wiki_consumer_age'")!=0;
}
bool HasRotationSchema(Database::Connection& db){
    return db.Scalar("SELECT count(*) FROM sqlite_schema WHERE type='table' AND name='wiki_raid_rotation'")!=0;
}
bool HasVaultSchema(Database::Connection& db){
    return db.Scalar("SELECT count(*) FROM sqlite_schema WHERE type='table' AND name='wiki_vault_fact'")!=0;
}
bool HasConsumerSchema(Database::Connection& db){
    return db.Scalar("SELECT count(*) FROM sqlite_schema WHERE type='table' AND name='wiki_event_destination_evidence'")!=0;
}
bool HasRelationshipSchema(Database::Connection& db){
    return db.Scalar("SELECT count(*) FROM sqlite_schema WHERE type='table' AND name='wiki_relationship'")!=0;
}
}
// During the experimental Rev 1 transition, admit only the nine exact layouts.
// Read-only inspection never migrates; writable opens add the complete schema
// transactionally. A partial/corrupt layout cannot pass either exact check.
void VerifyWikiLayout(Database::Connection& db){
    if(WikiReference::HasResourceSchema(db))Database::VerifyLayout<CreateWikiSchema>(db);
    else if(WikiReference::HasAmountSchema(db))Database::VerifyLayout<CreateAmountWikiSchema>(db);
    else if(HasClassificationSchema(db))Database::VerifyLayout<CreateClassifiedWikiSchema>(db);
    else if(HasConsumerFacts(db))Database::VerifyLayout<CreateConsumerWikiSchema>(db);
    else if(HasRotationSchema(db))Database::VerifyLayout<CreateRotationWikiSchema>(db);
    else if(HasVaultSchema(db))Database::VerifyLayout<CreateVaultWikiSchema>(db);
    else if(HasConsumerSchema(db))Database::VerifyLayout<CreateEventWikiSchema>(db);
    else if(HasRelationshipSchema(db))Database::VerifyLayout<CreateRelationshipWikiSchema>(db);
    else Database::VerifyLayout<CreateLegacyWikiSchema>(db);
}
bool VerifyWikiSeedLayout(Database::Connection& db){
    const auto classified=HasClassificationSchema(db);
    if(WikiReference::HasResourceSchema(db))Database::VerifyLayout<CreateWikiSchema>(db);
    else if(WikiReference::HasAmountSchema(db))Database::VerifyLayout<CreateAmountWikiSchema>(db);
    else if(classified)Database::VerifyLayout<CreateClassifiedWikiSchema>(db);
    else Database::VerifyLayout<CreateConsumerWikiSchema>(db);
    return classified;
}
void VerifyCurrentWikiLayout(Database::Connection& db){Database::VerifyLayout<CreateWikiSchema>(db);}
WikiCacheConnection::WikiCacheConnection(const std::string& path,OpenMode mode,JournalMode journal)
    : Database::Connection(path,mode,ExpectedSchema{Storage::Rev1::Wiki.applicationId,Storage::Rev1::SchemaVersion,
          true,VerifyWikiLayout},journal,journal==JournalMode::Wal?SyncMode::Normal:SyncMode::Full){
    if(Scalar("PRAGMA application_id")==0)
        Database::Migrate(*this,Storage::Rev1::Wiki.applicationId,Storage::Rev1::SchemaVersion,CreateWikiSchema);
    else if(mode!=OpenMode::ReadOnly&&!WikiReference::HasResourceSchema(*this)){
        Database::Timing::Span timing("Wiki additive compatibility migration");
        Database::Transaction tx(*this);
        // Another writable opener may have upgraded while waiting for the lock.
        VerifyWikiLayout(*this);
        if(!HasRelationshipSchema(*this))WikiReference::CreateSchema(*this);
        if(!HasConsumerSchema(*this))WikiEvents::CreateConsumerSchema(*this);
        if(!HasVaultSchema(*this))VaultObjectiveFacts::CreateSchema(*this);
        if(!HasRotationSchema(*this))WikiRotations::CreateSchema(*this);
        if(!HasConsumerFacts(*this))WikiConsumers::CreateSchema(*this);
        if(!HasClassificationSchema(*this))WikiEvents::CreateClassificationSchema(*this);
        if(!WikiReference::HasAmountSchema(*this))WikiReference::CreateAmountSchema(*this);
        if(!WikiReference::HasResourceSchema(*this))WikiReference::CreateResourceSchema(*this);
        Database::VerifyLayout<CreateWikiSchema>(*this);Verify();tx.Commit();
    }
    if(mode!=OpenMode::ReadOnly){ObserveRowChanges(WikiRelationshipChanged);++WikiRelationshipEpoch();}
}
}
