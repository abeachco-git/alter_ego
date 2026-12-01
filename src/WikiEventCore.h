#pragma once
#include "WikiEventInterpreter.h"
#include <algorithm>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>

namespace AlterEgo::WikiEvents {
struct Phase {const char* group;const char* name;const char* label;const char* chatlink;};
#include "WikiEventMetadata.inc"
// Build-verified event location facts travel with the DLL; runtime timer refresh
// does not need a new database schema or live location requests.
inline const char* LocationLink(const std::string& label){
    for(const auto& phase:Phases)if(label==phase.label&&*phase.chatlink)return phase.chatlink;
    return nullptr;
}
struct Snapshot {
    Timers timers;
    int64_t verified=0,attempt=0;
    bool embedded=true;
};
inline void Validate(const Timers& timers) {
    if(timers.size()!=sizeof(Phases)/sizeof(Phases[0]))throw std::runtime_error("Incomplete event timer coverage");
    for(const auto& phase:Phases){
        const auto& starts=timers.at(phase.label);
        if(starts.empty()||starts.front()<0||starts.back()>=1440||
           !std::is_sorted(starts.begin(),starts.end())||
           std::adjacent_find(starts.begin(),starts.end())!=starts.end())
            throw std::runtime_error("Invalid event start times");
    }
}
// Legacy complete-snapshot adapter until the event repository supports
// independent phase observations. The interpreter itself retains partial results.
inline Timers Parse(const Json& raw) {
    auto projection=Interpret(raw);
    if(!projection.complete)throw std::runtime_error("Incomplete event timer coverage");
    auto timers=projection.Starts();Validate(timers);return timers;
}
inline Timers ParseResponse(const std::string& body,bool wrapped) {
    auto projection=InterpretResponse(body,wrapped);
    if(!projection.complete)throw std::runtime_error("Incomplete event timer coverage");
    auto timers=projection.Starts();Validate(timers);return timers;
}
inline const Snapshot& Embedded() {
    static const Snapshot value=[]{
        Snapshot s;
        s.timers={
#include "WikiEventTimers.inc"
        };
        s.verified=EmbeddedVerifiedAt;
        Validate(s.timers);
        return s;
    }();
    return value;
}
inline Snapshot Select(const Snapshot& baseline,const Snapshot& cached) {
    auto chosen=(cached.verified>0&&cached.verified>=baseline.verified)?cached:baseline;
    chosen.attempt=std::max(baseline.attempt,cached.attempt);
    return chosen;
}
inline std::mutex& StateMutex(){static std::mutex m;return m;}
inline std::shared_ptr<const Snapshot>& State(){
    static auto value=std::make_shared<const Snapshot>(Embedded());
    return value;
}
inline std::shared_ptr<const Snapshot> Get(){
    std::lock_guard<std::mutex> lock(StateMutex());return State();
}
inline void Publish(Snapshot value){
    Validate(value.timers);
    auto next=std::make_shared<const Snapshot>(std::move(value));
    std::lock_guard<std::mutex> lock(StateMutex());State()=std::move(next);
}
} // namespace AlterEgo::WikiEvents
