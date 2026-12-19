#pragma once
#include "WikiEventStore.h"
#include <algorithm>
#include <atomic>
#include <ctime>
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
inline PhaseEvidence EmbeddedEvidence(const PhaseIdentity& phase,int64_t stamp,
    const std::string& link,const std::string& segment,const std::string& kind,int64_t revision,
    int64_t destinationStamp=0,const std::string& destinationSegment={},int64_t destinationRevision=0){
    auto e=BaselineEvidence(phase,stamp,link);
    e.segment=segment;e.kind=kind;if(revision>0)e.revision=revision;
    if(e.chatlink){
        e.destinationVerified=destinationStamp>0?destinationStamp:stamp;
        e.destinationSegment=destinationStamp>0?destinationSegment:segment;
        const auto rev=destinationStamp>0?destinationRevision:revision;
        if(rev>0)e.destinationRevision=rev;
    }
    return e;
}
inline const std::map<std::string,PhaseEvidence>& StaticApproaches(){
    static const auto value=[] {
        std::map<std::string,PhaseEvidence> result;
#include "WikiEventFallback.inc"
        return result;
    }();
    return value;
}
inline const Snapshot& Embedded() {
    static const Snapshot value=[]{
        Snapshot s;
        s.timers={
#include "WikiEventTimers.inc"
        };
        s.verified=EmbeddedVerifiedAt;s.observed=EmbeddedObservedAt;s.complete=EmbeddedComplete;
#include "WikiEventEvidence.inc"
        ValidateSnapshot(s,s.observed);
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
// Revision and snapshot are captured under the existing publication lock.
// The unlocked hint is sufficient to skip a stable frame; a publication
// racing that check is observed on the next frame.
inline std::atomic<uint64_t>& PublicationRevision(){static std::atomic<uint64_t> revision{1};return revision;}
struct VersionedSnapshot {uint64_t revision=0;std::shared_ptr<const Snapshot> snapshot;};
inline VersionedSnapshot ReadChanged(uint64_t previous,bool force=false){
    if(!force&&PublicationRevision().load(std::memory_order_acquire)==previous)return {};
    std::lock_guard<std::mutex> lock(StateMutex());
    const auto revision=PublicationRevision().load(std::memory_order_relaxed);
    if(!force&&revision==previous)return {};
    return {revision,State()};
}
inline void Publish(Snapshot value){
    // Geography can be newer than the last Wiki attempt. Validate both against the clock.
    ValidateSnapshot(value,static_cast<int64_t>(std::time(nullptr))+300);
    auto next=std::make_shared<const Snapshot>(std::move(value));
    std::lock_guard<std::mutex> lock(StateMutex());State()=std::move(next);
    PublicationRevision().fetch_add(1,std::memory_order_release);
}
} // namespace AlterEgo::WikiEvents
