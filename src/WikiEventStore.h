#pragma once
#include "WikiEventInterpreter.h"
#include "Geography.h"
#include "Database.h"
#include <cstdint>
#include <map>
#include <optional>
#include <string>

namespace AlterEgo::WikiEvents {
inline constexpr const char* Dataset="wiki_event_timers";
inline constexpr const char* AttemptDataset="wiki_event_timers_attempt";
inline constexpr const char* SourcePage="https://wiki.guildwars2.com/wiki/Widget:Event_timer/data.json";
struct PhaseEvidence {
    std::string group,name,segment,kind,source=SourcePage;
    int64_t verified=0;
    bool embedded=true;
    std::optional<int64_t> revision;
    std::optional<std::string> chatlink;
    std::optional<uint32_t> location;
    std::optional<Geography::QualifiedLocation> geography;
};
struct Snapshot {
    Timers timers;
    // verified is the last complete source check, not the age of every phase.
    int64_t verified=0,attempt=0;
    bool embedded=true;
    std::map<std::string,PhaseEvidence> evidence;
    int64_t observed=0;
    bool complete=true,legacy=false;
};
void Validate(const Timers& timers);
void ValidateSnapshot(const Snapshot& value,int64_t maximumStamp);
PhaseEvidence BaselineEvidence(const PhaseIdentity& phase,int64_t stamp,
                               const std::string& link={});
Snapshot Select(const Snapshot& baseline,const Snapshot& cached);
Snapshot Merge(const Snapshot& prior,const EventProjection& projection,int64_t stamp);
void CreateEventSchema(Database::Connection& db);
void EnsureEventSchema(Database::Connection& db);
Snapshot ReadStored(Database::Connection& db,int64_t now);
// Caller owns the transaction and the public cache owner.
void StoreSnapshot(Database::Connection& db,const Snapshot& value,int64_t now);
// Local geography is independent source evidence; does not advance Wiki age.
bool QualifyLocations(Database::Connection& db,Snapshot& value);
}
