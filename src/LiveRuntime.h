#pragma once
#include "LiveReleasePolicy.h"
#include <chrono>

namespace AlterEgo::Live::RuntimeHost {
// Host callbacks consume a bounded in-memory snapshot only.
enum class Action { Check, Install, Remove, Rollback, Enable, Disable };
struct Snapshot {
    bool provisioned=false,busy=false,installed=false,active=false,restartRequired=false;
    bool updateAvailable=false,rollbackAvailable=false,offline=false,revoked=false;
    bool enabled=true;
    std::optional<Identity> candidate,rollbackIdentity;
    std::string availableVersion,message;
};
// No production trust is available in this build. Begin must not create
// state, a worker, or a network request in that configuration.
void Begin(const std::string& storageRoot,std::chrono::steady_clock::time_point launched) noexcept;
void Tick() noexcept;
Snapshot Status();
bool Submit(Action action,const std::optional<Identity>& approved={}) noexcept;
// Called only after host callbacks and the shared worker group drain.
void ShutdownAfterDrain() noexcept;
}
