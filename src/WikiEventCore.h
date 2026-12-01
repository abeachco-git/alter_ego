#pragma once
#include "WikiEventStore.h"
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
// Embedded link remains available as independently dated fallback evidence.
inline const char* LocationLink(const std::string& label){
    for(const auto& phase:Phases)if(label==phase.label&&*phase.chatlink)return phase.chatlink;
    return nullptr;
}
// Complete-only convenience adapter for existing offline callers.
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
        s.verified=EmbeddedVerifiedAt;s.observed=s.verified;
        for(const auto& phase:Phases){
            s.evidence.emplace(phase.label,BaselineEvidence({phase.group,phase.name,phase.label},
                s.verified,phase.chatlink));
        }
        ValidateSnapshot(s,s.verified);
        return s;
    }();
    return value;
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
    ValidateSnapshot(value,std::max(value.observed,value.attempt)+300);
    auto next=std::make_shared<const Snapshot>(std::move(value));
    std::lock_guard<std::mutex> lock(StateMutex());State()=std::move(next);
}
} // namespace AlterEgo::WikiEvents
