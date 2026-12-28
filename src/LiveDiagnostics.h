#pragma once
#include "../include/gw2live.h"
#include <array>
#include <chrono>
#include <cstdint>
namespace AlterEgo::Live::Diagnostic {
using Clock=std::chrono::steady_clock;
enum class Stage : uint8_t {
    SessionEstablished, ContextRequalified, IdentityInvalidated, ContextInvalidated, RegistryUnready,
    ManagementFence, SharedSuspended, CredentialsChanged, BeforeCallerContext, BeforeHostLease,
    HostUnavailable, ClaimDenied, WorkerCancelled, AfterManagementFence, AfterHostLease,
    ProviderStatus, ModuleUnavailable, WireContextChanged, InvalidPayload, Recovery, HostWithheld,
    HostNoFacts
};
inline const char* Label(Stage s) noexcept {
    switch(s){
    case Stage::SessionEstablished:return "new gameplay session";
    case Stage::ContextRequalified:return "same-session context requalified";
    case Stage::IdentityInvalidated:return "gameplay/identity invalidated";
    case Stage::ContextInvalidated:return "map/profession/race/spec fence";
    case Stage::RegistryUnready:return "registry/address unavailable";
    case Stage::ManagementFence:return "companion management fence";
    case Stage::SharedSuspended:return "shared layout suspended";
    case Stage::CredentialsChanged:return "credential binding changed";
    case Stage::BeforeCallerContext:return "before read: caller context absent/changed";
    case Stage::BeforeHostLease:return "before read: host gameplay lease changed";
    case Stage::HostUnavailable:return "before read: host/module unavailable";
    case Stage::ClaimDenied:return "host admission denied";
    case Stage::WorkerCancelled:return "worker claim drained/cancelled";
    case Stage::AfterManagementFence:return "after read: management fence";
    case Stage::AfterHostLease:return "after read: host gameplay lease changed";
    case Stage::ProviderStatus:return "provider returned status";
    case Stage::ModuleUnavailable:return "host/module could not obtain result";
    case Stage::WireContextChanged:return "wire adapter context fence";
    case Stage::InvalidPayload:return "wire payload rejected";
    case Stage::Recovery:return "read recovered";
    case Stage::HostWithheld:return "accepted, host withheld fields";
    case Stage::HostNoFacts:return "accepted, no admitted fields";
    }
    return "unknown";
}
struct Event {
    Clock::time_point at{};
    Stage stage=Stage::HostUnavailable;
    uint64_t request=0,issued=0,current=0,management=0,capability=0,mask=0;
    GWL_Status status=GWL_OK;
    int64_t waitMs=0,readMs=0,retryMs=0;
};
template<size_t N> struct Ring {
    std::array<Event,N> events{};
    size_t next=0,count=0;
    void Add(const Event& e) noexcept {events[next]=e;next=(next+1)%N;if(count<N)++count;}
    const Event& At(size_t index)const noexcept{return events[(next+N-count+index)%N];}
};
struct History {
    Ring<24> lifecycle;
    Ring<64> reads;
    uint64_t failed=0;
    void Lifecycle(Event e) noexcept {lifecycle.Add(e);}
    void Read(Event e) noexcept {
        if(e.stage==Stage::Recovery){if(!(failed&e.capability))return;failed&=~e.capability;}
        else failed|=e.capability;
        reads.Add(e);
    }
};
struct Snapshot {
    History history;
    Clock::time_point captured{},sampled{};
    uint64_t generation=0,management=0,inFlight=0,cooling=0,waiting=0,pending=0;
    bool sampledValid=false,acquisitionBound=false,manualPending=false,loading=false;
};
}
