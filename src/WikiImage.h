#pragma once

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <map>
#include "WikiFreshness.h"
#include "RefreshEngine.h"
#include "WikiArtworkCore.h"
#include "ArtworkScheduling.h"

#include <mutex>
#include <atomic>
#include <vector>
#include <chrono>
#include <thread>
#include "RuntimeLifetime.h"
#include <condition_variable>
#include "nexus/Nexus.h"

namespace AlterEgo::ArtworkIndex {struct WikiFiles;}
namespace Skinventory {

    // Retained descriptive metadata and legacy compatibility fields.
    struct WikiSkinData {
        std::string acquisition; // e.g. "Obtained from dungeon vendors."
        std::string collection;  // e.g. "Ascalonian Catacombs Collector"
        std::string set_name;    // e.g. "Ascalonian Protector armor"
        std::string vendor_name; // e.g. "Frinna"
        std::string vendor_location; // e.g. "Creator's Commons, Rata Sum"
        std::string vendor_waypoint; // e.g. "[&BBQEAAA=]"
        std::string vendor_cost; // e.g. "42,000 Karma" (per piece, from wiki)
        std::string vendor_cost_keys; // comma-separated raw currency names for icon lookup
    };

    class WikiImage {
    public:
        static void Initialize(AddonAPI_t* api, const std::string& cacheDir);
        static bool Ready() noexcept {return s_ready.load(std::memory_order_acquire)&&!s_stopWorker.load();}
        static void RequestStop();
        static void Shutdown();

        // Request a wiki image for a skin by name (async, on-click)
        // weightClass is used to resolve disambiguation pages (e.g. "heavy", "medium", "light")
        static void RequestImage(uint32_t skinId, const std::string& skinName,
                                  const std::string& weightClass = "", bool manual=false);

        // Get loaded texture for a skin (nullptr if not loaded/loading)
        static Texture_t* GetImage(uint32_t skinId);

        // Get wiki acquisition data for a skin (empty if not yet scraped)
        static WikiSkinData GetWikiData(uint32_t skinId);
        // Explicit selected acquisition detail only; never preview demand.
        static void RequestSupplementalMetadata(uint32_t skinId,const std::string& skinName,const std::string& weightClass);

        // Get a currency icon texture; queue eligible missing artwork on visible demand.
        static Texture_t* GetCurrencyIcon(const std::string& key);

        // Queue one or more wiki icons by file-stem name on the existing Wiki worker.
        // Accepts a comma-separated list (e.g. "Emboldened,Call_of_the_Mists").
        // Each key maps to wiki "File:<key>.png". Cached on disk; safe to call
        // repeatedly.
        static void DownloadCurrencyIcons(const std::string& keys);

        // Is an image currently being fetched?
        static bool IsLoading(uint32_t skinId);
        static int64_t ManualRetryRemaining(uint32_t skinId);
        static std::string ImageStatus(uint32_t skinId);
        struct PreviewLinks {std::string imageUrl,wikiUrl,localPath;};
        static PreviewLinks GetPreviewLinks(uint32_t skinId,const std::string& skinName);

        // Process ready queue (call every frame from render thread)
        static void Tick();

    private:
        static void DownloadWorker();
        static void LocalWorker();
        static std::optional<AlterEgo::WikiArtwork::Source> DiscoverPreview(uint32_t skinId,const std::string& skinName,const std::string& weightClass);
        static WikiSkinData ScrapeAcquisitionFromPage(uint32_t skinId,const std::string& pageTitle,bool& attempted);
        static std::string GetCacheFilePath(uint32_t skinId,const std::string& revision={});
        static std::string TextureId(uint32_t skinId,const std::string& revision);
        static bool LoadFromDisk(uint32_t skinId,const std::string& revision,const std::string& path);
        static void RefreshMetadata(uint32_t skinId,const std::string& skinName,const std::string& weightClass,
                                    const std::shared_ptr<AlterEgo::RefreshEngine::ScopeClaim>& claim);
        static void LoadWikiDataCache();
        static void LoadFailedCache();
        // Caller holds s_mutex.
        static int64_t ManualRetryRemainingLocked(uint32_t skinId,std::chrono::steady_clock::time_point now);
        static void RecordFailure(uint32_t skinId,bool confirmedMissing,const std::string& reason);
        static std::vector<std::string> QualifyCurrencyIcons(const std::vector<std::string>& keys);
        static void FetchCurrencyIcons(const std::vector<std::string>& keys);

        static AddonAPI_t* s_API;
        static std::string s_cacheDir;

        struct QueuedRequest {
            uint32_t skinId;
            std::string skinName;
            std::string weightClass;
            bool metadataOnly=false;
            bool manual=false;
            bool localCheck=false;
            bool missingLocal=false;
            std::shared_ptr<AlterEgo::RefreshEngine::ScopeClaim> metadataClaim{};
        };

        static std::unordered_map<uint32_t, Texture_t*> s_imageCache;
        static std::unordered_map<uint32_t,AlterEgo::WikiArtwork::Source> s_sources;
        static std::unordered_map<uint32_t,std::string> s_localRevisions;
        static std::unordered_map<uint32_t,std::chrono::steady_clock::time_point> s_localChecked;
        // Called with s_mutex held.
        static std::string LocalRevision(uint32_t id);
        static std::unordered_map<uint32_t,std::string> s_textureRevision;
        static std::unordered_map<uint32_t, WikiSkinData> s_wikiDataCache;
        static std::map<uint32_t,AlterEgo::WikiFreshness::Stamp> s_metadataFreshness;
        static std::unordered_map<uint32_t, bool> s_loading;
        static std::unordered_map<uint32_t, std::chrono::steady_clock::time_point> s_failed;
        static std::unordered_map<uint32_t,std::chrono::steady_clock::time_point> s_manualAttempts;
        static std::unordered_map<uint32_t, int64_t> s_failedPersistent; // skin_id -> unix_timestamp
        static std::unordered_map<std::string, int64_t> s_currencyFailedPersistent; // currency key -> unix_timestamp
        static std::unordered_map<uint32_t,std::string> s_imageErrors;
        static std::unordered_map<uint32_t,std::chrono::steady_clock::time_point> s_texturePending;
        static const int RETRY_COOLDOWN_SEC = AlterEgo::WikiFreshness::ArtworkRetry;

        static std::vector<QueuedRequest> s_requestQueue,s_remoteRequests;
        static AlterEgo::ArtworkIndex::WikiFiles s_indexedFiles;
        struct ReadyPreview {uint32_t id;std::string revision,path;};
        static AlterEgo::ArtworkScheduling::ReadyQueue<ReadyPreview> s_readyQueue;  // Qualified, waiting for texture load
        struct WorkerResources {
        std::mutex queueMutex;
        std::thread local,remote;
        std::condition_variable ready;
    };
    static AlterEgo::Runtime::Slot<WorkerResources> s_workerResources;
        
        
        static std::atomic<bool> s_stopWorker,s_ready;

        // Currency icon cache
        static std::unordered_map<std::string, Texture_t*> s_currencyIcons;
        static AlterEgo::ArtworkScheduling::ReadyQueue<std::pair<std::string,std::string>> s_currencyReadyQueue; // Qualified, waiting for texture load
        static std::unordered_map<std::string,std::chrono::steady_clock::time_point> s_currencyLocalChecks;
        static std::vector<std::string> s_currencyRequests,s_remoteCurrencies;
        static std::unordered_set<std::string> s_currencyPending;
        static std::unordered_map<std::string,int64_t> s_currencyAttempts;
        static std::unordered_map<std::string,std::chrono::steady_clock::time_point> s_currencyTexturePending;
        static std::string CurrencyIconCachePath(const std::string& key);
        static std::string CurrencyIconTexId(const std::string& key);
    };

}
