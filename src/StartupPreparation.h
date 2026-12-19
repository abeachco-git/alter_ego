#pragma once
#include "StartupCoordinator.h"
#include <chrono>
#include <string>
#include <utility>

namespace AlterEgo::StartupPreparation {
void DrainRepositoryTimings(bool wait=true);
void RecordTiming(const char* label,std::chrono::steady_clock::time_point began);
void RecordPhase(const char* label,const char* status) noexcept;
template<class Work>
void StartupTimed(const char* label,Work work){
    Background::Checkpoint();
    const auto began=std::chrono::steady_clock::now();
    RecordPhase(label,"begin");
    try{work();}catch(...){RecordPhase(label,"interrupted or failed");throw;}
    RecordTiming(label,began);
    DrainRepositoryTimings();
    Background::Checkpoint();
}
// Joined startup lane only. The caller retains the coordinator and its original
// publication boundaries; no independently scheduled work or UI state.
bool PrepareArenaNet(Startup::Coordinator& coordinator,const std::string& maintenanceRoot,
    bool arenaReserved,bool publicReset,bool settingsOwnerRegistered);
void PrepareOptional(Startup::Coordinator& coordinator,std::chrono::steady_clock::time_point origin,
    const std::string& maintenanceRoot,bool arenaQualified,bool wikiReserved,bool wikiAuto,bool marketRestored,
    Startup::Readiness (*restoreAchievements)());
}
