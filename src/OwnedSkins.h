#pragma once

#include <vector>
#include <unordered_set>
#include <mutex>
#include <atomic>
#include <string>
#include <ctime>
#include "RefreshStatusCore.h"
#include "nexus/Nexus.h"

#include <nlohmann/json.hpp>

namespace Skinventory {

    class OwnedSkins {
    public:
        // Initialize: subscribe to native API events
        static void Initialize(AddonAPI_t* api);
        // Cleanup: unsubscribe from events
        static void Shutdown();

        // Call once per frame to send deferred batch queries
        static void Tick();
        // Caller has verified the collection and holds the credential fence.
        static bool PublishVerified(const std::string& root,const std::string& account,
            std::unordered_set<uint32_t> ids,int64_t observedUs);

        // Set the canonical application data root (not a legacy cache folder)
        static void SetDataDirectory(const std::string& dir);

        // Set account name for multi-account native API v3 queries
        static void SetAccountName(const std::string& name);

        // Ping native API to check availability

        // Request owned skins via native API API proxy (/v2/account/skins) — single request
        static void RequestOwnedSkinsViaApi(bool manual=true,AlterEgo::RefreshStatus::Receipt receipt={});
        static AlterEgo::RefreshStatus::Scope InspectRefresh(int64_t now,bool automatic);
        // Check if a specific skin is owned (returns false if unknown/not yet queried)
        static bool IsOwned(uint32_t skin_id);
        static bool HasDataForAccount(const std::string& account);
        static bool IsOwnedForAccount(const std::string& account,uint32_t id);

        // Mark a skin as owned at runtime (e.g. from Events: Alerts unlock notification)
        static void MarkOwned(uint32_t skin_id);

        // Has native API responded with data?
        static bool HasData();

        // Status message for UI
        static std::string GetStatusMessage();
        static std::time_t GetLastSuccessTime();

        // Generation counter — increments on every ownership change (for cache invalidation)
        static uint64_t GetGeneration();
        static std::unordered_set<uint32_t> GetOwnedSnapshot();

    private:
        static AddonAPI_t* s_API;
        static std::string s_data_dir;
        static std::unordered_set<uint32_t> s_owned_skins;
        static std::mutex s_mutex;
        static std::atomic<bool> s_has_data;
        static std::atomic<bool> s_querying;
        static std::string s_status_message;
        static std::time_t s_last_success_time;
        static std::atomic<uint64_t> s_generation;
        static std::unordered_set<uint32_t> s_locally_marked; // skins marked via alerts, protected from API overwrites

        static std::string s_account_name; // for multi-account native API v3 queries
    };

}
