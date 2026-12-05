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
}
