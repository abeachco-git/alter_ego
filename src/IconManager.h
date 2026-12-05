#ifndef ICONMANAGER_H
#define ICONMANAGER_H

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <thread>
#include <chrono>
#include <utility>
#include "nexus/Nexus.h"
#include "ArtworkRequest.h"


namespace AlterEgo {
namespace ArtworkIndex {struct Icons;}

inline constexpr uint32_t kEmboldenedIcon=9300001;
inline constexpr uint32_t kCallOfTheMistsIcon=9300002;

class IconManager {
public:
    static void Initialize(AddonAPI_t* api);
    static void RequestStop();
    static void Shutdown();

    // Get icon texture for a given identifier (returns nullptr if not loaded yet)
    static Texture_t* GetIcon(uint32_t id); // offline/embedded only; use GetOrRequestIcon when URL is known

    // Shared offline-first artwork resolution for callers with a metadata URL.
    static Texture_t* GetOrRequestIcon(uint32_t id, const std::string& iconUrl,
                                       bool priority = false);

    // Request icon to be loaded (async) - uses GW2 API icon URL.
    // When priority=true, the request jumps to the front of the queue —
    // useful for icons currently visible in the viewport.
    static void RequestIcon(uint32_t id, const std::string& iconUrl, bool priority = false);

    // Process icon queue (call every frame, even when window is hidden)
    static void Tick();

    // Check if icon is loaded
    static bool IsIconLoaded(uint32_t id);

private:
    static void ProcessRequestQueue(bool remote);
    static void LocalWorker();
    static void DownloadWorker();

    // Disk cache helpers
    static std::string GetIconsDir();
    static std::string GetIconFilePath(const std::string& key);
    static std::string ResolveKey(uint32_t id,const std::string& url);
    static Texture_t* GetByKey(const std::string& key,uint32_t embeddedId=0);
    static void RequestKey(uint32_t id,const std::string& key,const std::string& url,bool priority);
    enum class DownloadResult { Success, RemoteFailure, LocalFailure, Cancelled };
    static DownloadResult DownloadToFile(const std::string& url, const std::string& filePath);
    static bool LoadIconFromDisk(const std::string& key,const std::string& path);
    static void LoadArtworkState();

    static AddonAPI_t* s_API;
    static std::unordered_map<std::string, Texture_t*> s_IconCache;
    // Local misses are bounded independently of remote retry history.
    static std::unordered_map<std::string,std::chrono::steady_clock::time_point> s_DiskCheckedMissing;
    static std::unordered_map<std::string, bool> s_LoadingIcons;
    static std::unordered_map<std::string, std::chrono::steady_clock::time_point> s_FailedIcons;
    // Texture publication has a short session cooldown; failed HTTP artwork
    // has a separate durable seven-day retry policy.
    static ArtworkIndex::Icons s_Index;
    static std::unordered_map<std::string,std::chrono::steady_clock::time_point> s_TexturePending;
    static std::mutex s_IndexMutex; // serializes worker-side index transitions only
    static std::unordered_map<uint32_t,std::pair<std::string,std::string>> s_KeyMemo;
    static constexpr int64_t NETWORK_RETRY_SECONDS=7LL*86400;
    static const int RETRY_COOLDOWN_SEC = 300;
    static std::mutex s_Mutex;
    static std::string s_IconsDir;

    // Rate limiting
    struct QueuedRequest {
        uint32_t id;
        std::string key,iconUrl;
        bool offline=false;
        bool priority=false;
        uint64_t order=0;
    };
    static std::vector<QueuedRequest> s_RequestQueue,s_RemoteQueue;
    static uint64_t s_AdmissionOrder;
    static unsigned s_LocalUrgent,s_RemoteUrgent;

    // Background download thread
    static std::thread s_DownloadThread,s_LocalThread;
    static std::condition_variable s_QueueCV;
    static std::atomic<bool> s_StopWorker;

    // Ready queue: items downloaded to disk, waiting for render-thread texture load
    static std::vector<std::pair<std::string,std::string>> s_ReadyQueue;
};

} // namespace AlterEgo

#endif // ICONMANAGER_H
