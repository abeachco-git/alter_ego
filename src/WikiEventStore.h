#pragma once
#include "WikiEventInterpreter.h"
#include "Geography.h"
#include "WikiEventSchema.h"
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
    // The link and schedule can have different source observation ages.
    int64_t destinationVerified=0;
    std::string destinationSegment;
    std::optional<int64_t> destinationRevision;
    bool destinationEmbedded=true;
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
Snapshot Select(const Snapshot& baseline,const Snapshot& cached,bool preferCachedOnTie=true);
Snapshot Merge(const Snapshot& prior,const EventProjection& projection,int64_t stamp);
Snapshot ReadStored(Database::Connection& db,int64_t now);
// Exact canonical persisted snapshot equality; attempt is independently owned.
// Legacy projection is never sufficient evidence to skip a repair.
bool SamePersistedSnapshot(const Snapshot& a,const Snapshot& b);
// Caller owns the transaction and the Wiki cache owner.
void StoreSnapshot(Database::Connection& db,const Snapshot& value,int64_t now);
// Unclassified observations remain source-qualified discovery, never timers in UI.
// Caller owns the same Wiki write transaction as the classified snapshot.
void StoreDiscovery(Database::Connection& db,const EventProjection&,int64_t stamp);
struct DiscoveryEvidence {
    EventObservation fact;
    int64_t observed=0,categoryAt=0,scheduleAt=0,destinationAt=0;
    std::optional<int64_t> revision,scheduleRevision,destinationRevision;
};
std::vector<DiscoveryEvidence> ReadDiscovery(Database::Connection&,int64_t maximumStamp);
void MergeDiscovery(Database::Connection&,const std::vector<DiscoveryEvidence>&);
Snapshot CompleteSnapshot(const EventProjection&,int64_t stamp);
// A positive per-field classification is assigned by the interpreter, never inferred
// from the set of independently retained discovery rows.
struct ClassifiedEvent {
    std::string label,segment,kind;
    int64_t observed=0;
    std::optional<int64_t> revision;
    std::vector<int> starts;
    std::optional<std::string> link;
};
using ClassifiedEvents=std::vector<ClassifiedEvent>;
ClassifiedEvents Classify(const EventProjection&,int64_t stamp);
ClassifiedEvents ReadClassifications(Database::Connection&,int64_t maximumStamp);
void MergeClassifications(Database::Connection&,const ClassifiedEvents&);
void ApplyDiscovery(Snapshot&,const ClassifiedEvents&);
// Local geography is independent source evidence; does not advance Wiki age.
bool QualifyLocations(Database::Connection& db,Snapshot& value);
}
