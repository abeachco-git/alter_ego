#pragma once
// Canonical portable event-source interpretation. No embedded resources,
// transport, presentation, database or seed orchestration dependencies.
#include "UntrustedInput.h"
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace AlterEgo::WikiEvents {
using Json=nlohmann::json;
using Timers=std::map<std::string,std::vector<int>>;
struct PhaseIdentity {const char* group;const char* name;const char* label;};
inline constexpr PhaseIdentity PhaseIdentities[] = {
#include "WikiEventPhaseIdentities.inc"
};
struct EventObservation {
    std::string group,name,segment,kind;
    std::vector<int> starts;
    std::optional<std::string> chatlink;
    std::optional<uint32_t> location;
    std::string category;
};
struct EventProjection {
    std::map<std::string,EventObservation> phases;
    // Exact source segment discovery is independent of the UI phase registry.
    std::vector<EventObservation> discovered;
    std::vector<std::string> ambiguousLabels;
    bool complete=true; // schedule coverage, not destination completeness
    std::vector<std::string> issues;
    std::optional<int64_t> revision;
    Timers Starts() const;
};
std::optional<uint32_t> DecodeLocation(const std::string& link);
// Shared runtime/host classification of an independent destination fact.
// A missing or unsupported schedule is not evidence against the location.
const EventObservation* QualifiedDestination(const EventProjection& projection,const PhaseIdentity& phase);
EventProjection Interpret(const Json& raw);
EventProjection InterpretResponse(const std::string& body,bool wrapped);
}
