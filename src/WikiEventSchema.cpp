#include "WikiEventSchema.h"
namespace AlterEgo::WikiEvents {
void CreateEventSchema(Database::Connection& db){
    db.Exec(R"SQL(
CREATE TABLE wiki_event_phase_evidence(label TEXT PRIMARY KEY,source_group TEXT NOT NULL,
    source_name TEXT NOT NULL,segment TEXT NOT NULL,schedule_kind TEXT NOT NULL,source_url TEXT NOT NULL,
    verified_at INTEGER NOT NULL,embedded INTEGER NOT NULL,revision INTEGER,chat_link TEXT,location_id INTEGER,
    geo_map INTEGER,geo_kind TEXT,geo_name TEXT,geo_type TEXT,geo_map_name TEXT,geo_observed_us INTEGER) STRICT;
CREATE TABLE wiki_event_observation(singleton INTEGER PRIMARY KEY,observed_at INTEGER NOT NULL,complete INTEGER NOT NULL) STRICT;
)SQL");
}
void CreateConsumerSchema(Database::Connection& db){
    db.Exec(R"SQL(
CREATE TABLE wiki_event_destination_evidence(label TEXT PRIMARY KEY REFERENCES wiki_event_phase_evidence(label) ON DELETE CASCADE,
    observed_at INTEGER NOT NULL CHECK(observed_at>0),segment TEXT NOT NULL,revision INTEGER,
    embedded INTEGER NOT NULL CHECK(embedded IN (0,1))) STRICT;
INSERT INTO wiki_event_destination_evidence SELECT label,verified_at,segment,revision,embedded
    FROM wiki_event_phase_evidence WHERE chat_link IS NOT NULL;
CREATE TABLE wiki_event_discovery(source_group TEXT NOT NULL,segment TEXT NOT NULL,source_name TEXT NOT NULL,
    observed_at INTEGER NOT NULL CHECK(observed_at>0),revision INTEGER,category TEXT NOT NULL DEFAULT '',
    category_at INTEGER NOT NULL DEFAULT 0,schedule_kind TEXT NOT NULL DEFAULT '',schedule_at INTEGER NOT NULL DEFAULT 0,
    schedule_revision INTEGER,chat_link TEXT,location_id INTEGER,destination_at INTEGER NOT NULL DEFAULT 0,destination_revision INTEGER,
    PRIMARY KEY(source_group,segment,source_name)) STRICT;
CREATE TABLE wiki_event_discovery_start(source_group TEXT NOT NULL,segment TEXT NOT NULL,source_name TEXT NOT NULL,
    minute INTEGER NOT NULL CHECK(minute BETWEEN 0 AND 1439),PRIMARY KEY(source_group,segment,source_name,minute),
    FOREIGN KEY(source_group,segment,source_name) REFERENCES wiki_event_discovery(source_group,segment,source_name) ON DELETE CASCADE) STRICT;
)SQL");
}
void CreateClassificationSchema(Database::Connection& db){
    db.Exec(R"SQL(
CREATE TABLE wiki_event_classification(label TEXT NOT NULL,field INTEGER NOT NULL CHECK(field IN (0,1)),
    segment TEXT NOT NULL,observed_at INTEGER NOT NULL CHECK(observed_at>0),revision INTEGER,
    schedule_kind TEXT NOT NULL,chat_link TEXT,
    CHECK((field=0 AND schedule_kind IN ('daily_cycle','daily_sequence') AND chat_link IS NULL)
       OR (field=1 AND schedule_kind='' AND chat_link IS NOT NULL)),
    PRIMARY KEY(label,field)) STRICT;
CREATE TABLE wiki_event_classification_start(label TEXT NOT NULL,field INTEGER NOT NULL CHECK(field=0),
    minute INTEGER NOT NULL CHECK(minute BETWEEN 0 AND 1439),
    PRIMARY KEY(label,field,minute),
    FOREIGN KEY(label,field) REFERENCES wiki_event_classification(label,field) ON DELETE CASCADE) STRICT;
)SQL");
}
}
