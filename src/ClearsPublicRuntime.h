#pragma once
#include "ClearsPublicEpoch.h"
#include <cstdint>
#include <string>
#include <vector>
namespace AlterEgo::WikiConsumers {struct Anchor;}
namespace AlterEgo::ClearsPublicRuntime {
struct ClearEntry {
    uint32_t id = 0;
    std::string name;
    std::string tier;
    bool done = false;
    int32_t current = 0;
    int32_t max = 0;
    std::vector<std::string> bitNames;
    std::vector<bool> bitDone;
    bool completionKnown = false; // display-only independent row evidence
};


struct ClearCategoryResult {
    std::optional<ClearsPublicEpoch::Category> category;
    std::string error;
};

int64_t ClearPublicNow();
std::string ShortenFractalName(const std::string& name);
ClearCategoryResult AcquireClearCategory(size_t category,int64_t epoch,const std::vector<uint32_t>& prior,bool force);
std::vector<ClearEntry> FetchAchievementDetails(size_t section,const ClearsPublicEpoch::Category& category,
    const std::vector<uint32_t>& ids,bool force);
// Account snapshots contribute only previously qualified public fingerprints.
std::vector<ClearEntry> ResolveLiveDefinitions(const std::vector<uint32_t>& ids,bool allowFetch,bool manual);
void RememberDailyFingerprint(size_t category,int64_t epoch,const std::vector<uint32_t>& ids);
void Reset();
WikiConsumers::Anchor RaidAnchor();
}
