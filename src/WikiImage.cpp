#include "AutoRefreshPolicy.h"
#include "WikiImage.h"
#include "WikiAcquisition.h"
#include "BackgroundWorkers.h"
#include "WikiArtworkCore.h"
#include "ApiActivity.h"
#include "UntrustedInput.h"
#include "ExternalResourceSafety.h"
#include "WikiMetadataCache.h"
#include "GW2API.h"
#include "HttpClient.h"
#include "WikiPreviewStore.h"
#include "ArtworkIndex.h"
#include "ArtworkScheduling.h"
#include "ChatLink.h"
#include "CatalogRowCore.h"

#include <nlohmann/json.hpp>
#include <windows.h>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <filesystem>
#include <ctime>
#include <cctype>

using json = nlohmann::json;



namespace Skinventory {

    AddonAPI_t* WikiImage::s_API = nullptr;
    std::string WikiImage::s_cacheDir;
    std::unordered_map<uint32_t, Texture_t*> WikiImage::s_imageCache;
    std::unordered_map<uint32_t,AlterEgo::WikiArtwork::Source> WikiImage::s_sources;
    std::unordered_map<uint32_t,std::string> WikiImage::s_localRevisions;
    std::unordered_map<uint32_t,std::chrono::steady_clock::time_point> WikiImage::s_localChecked;
    std::unordered_map<uint32_t,std::string> WikiImage::s_textureRevision;
    std::unordered_map<uint32_t, WikiSkinData> WikiImage::s_wikiDataCache;
    std::map<uint32_t,AlterEgo::WikiFreshness::Stamp> WikiImage::s_metadataFreshness;
    std::unordered_map<uint32_t, bool> WikiImage::s_loading;
    std::unordered_map<uint32_t,std::string> WikiImage::s_imageErrors;
    std::unordered_map<uint32_t,std::chrono::steady_clock::time_point> WikiImage::s_texturePending;
    std::unordered_map<uint32_t, std::chrono::steady_clock::time_point> WikiImage::s_failed;
    std::unordered_map<uint32_t,std::chrono::steady_clock::time_point> WikiImage::s_manualAttempts;
    std::unordered_map<uint32_t, int64_t> WikiImage::s_failedPersistent;
    std::unordered_map<std::string, int64_t> WikiImage::s_currencyFailedPersistent;
    std::vector<WikiImage::QueuedRequest> WikiImage::s_requestQueue,WikiImage::s_remoteRequests;
    AlterEgo::ArtworkIndex::WikiFiles WikiImage::s_indexedFiles;
    std::vector<WikiImage::ReadyPreview> WikiImage::s_readyQueue;
    std::mutex WikiImage::s_mutex;
    std::thread WikiImage::s_workerThread,WikiImage::s_localThread;
    std::condition_variable WikiImage::s_queueCV;
    std::atomic<bool> WikiImage::s_stopWorker{true},WikiImage::s_ready{false};
    std::unordered_map<std::string, Texture_t*> WikiImage::s_currencyIcons;
    std::vector<std::pair<std::string,std::string>> WikiImage::s_currencyReadyQueue;
    std::unordered_map<std::string,std::chrono::steady_clock::time_point> WikiImage::s_currencyLocalChecks;
    std::vector<std::string> WikiImage::s_currencyRequests,WikiImage::s_remoteCurrencies;
    std::unordered_set<std::string> WikiImage::s_currencyPending;
    std::unordered_map<std::string,int64_t> WikiImage::s_currencyAttempts;
    std::unordered_map<std::string,std::chrono::steady_clock::time_point> WikiImage::s_currencyTexturePending;

    void WikiImage::Initialize(AddonAPI_t* api, const std::string& cacheDir) {
        s_API = api;
        s_cacheDir = cacheDir;

        try {
            std::filesystem::create_directories(s_cacheDir);
        } catch (...) {}

        LoadWikiDataCache();
        try {s_metadataFreshness=AlterEgo::Cache::Wiki::WithDb(AlterEgo::GW2API::GetDataDirectory(),[](auto& db){return AlterEgo::Cache::Wiki::ReadFreshness(db);});}catch(...){}
        LoadFailedCache();
        try{
            const auto path=AlterEgo::Storage::Paths(AlterEgo::GW2API::GetDataDirectory()).ArtworkCache();
            s_sources=AlterEgo::ArtworkIndex::WithDb(path,
                [](auto& db){return AlterEgo::Cache::Wiki::ReadPreviewSources(db);});
            s_localRevisions=AlterEgo::ArtworkIndex::WithDb(path,AlterEgo::ArtworkIndex::ReadPreviewFallbacks);
            s_indexedFiles=AlterEgo::ArtworkIndex::WithDb(path,AlterEgo::ArtworkIndex::ReadWikiFiles);
        }catch(...){
            // A failed index/migration retains local legacy data; do not
            // publish unqualified source provenance or overwrite it.
            try{
                const AlterEgo::Storage::Paths paths(AlterEgo::GW2API::GetDataDirectory());
                if(AlterEgo::Cache::Wiki::LegacyArtworkAvailable(paths)){
                    auto old=AlterEgo::Cache::Wiki::OpenRetiredArtwork(paths);
                    s_sources=AlterEgo::Cache::Wiki::ReadPreviewSources(old);
                }
            }catch(...){}
        }

        try {
            s_stopWorker = false;
            s_localThread = std::thread(LocalWorker);
            s_workerThread = std::thread(DownloadWorker);
            s_ready.store(true,std::memory_order_release);
        } catch (...) {
            RequestStop();
            if(api)api->Log(LOGL_WARNING,"AlterEgo","Could not start wiki download worker.");
        }
    }

    void WikiImage::RequestStop() {
        s_ready.store(false,std::memory_order_release);
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            s_stopWorker = true;
        }
        s_queueCV.notify_all();
    }

    void WikiImage::Shutdown() {
        RequestStop();
        if(s_localThread.joinable())s_localThread.join();
        if (s_workerThread.joinable()) {
            s_workerThread.join();
        }

        std::lock_guard<std::mutex> lock(s_mutex);
        s_imageCache.clear();s_sources.clear();s_textureRevision.clear();s_localRevisions.clear();s_localChecked.clear();
        s_loading.clear();s_imageErrors.clear();s_texturePending.clear();
        s_requestQueue.clear();s_remoteRequests.clear();s_remoteCurrencies.clear();s_indexedFiles={};
        s_readyQueue.clear();
        s_currencyReadyQueue.clear();
        s_currencyRequests.clear();s_currencyPending.clear();s_currencyAttempts.clear();s_currencyTexturePending.clear();s_currencyLocalChecks.clear();
        s_currencyIcons.clear();
        s_wikiDataCache.clear();
        s_metadataFreshness.clear();
        s_failed.clear();s_manualAttempts.clear();
        s_failedPersistent.clear();
        s_currencyFailedPersistent.clear();
        s_API=nullptr;
    }

    std::string WikiImage::GetCacheFilePath(uint32_t skinId,const std::string& revision) {
        return s_cacheDir+"\\"+std::to_string(skinId)+(revision.empty()?"":"_"+revision)+".jpg";
    }
    std::string WikiImage::TextureId(uint32_t skinId,const std::string& revision){
        return "WIKI_IMG_"+std::to_string(skinId)+(revision.empty()?"":"_"+revision);
    }
    static bool PreviewFileExists(const std::string& path){
        const DWORD attrs=GetFileAttributesA(path.c_str());
        return attrs!=INVALID_FILE_ATTRIBUTES&&!(attrs&FILE_ATTRIBUTE_DIRECTORY);
    }
    WikiSkinData WikiImage::GetWikiData(uint32_t skinId) {
        if(!Ready())return {};
        std::lock_guard<std::mutex> lock(s_mutex);
        auto it = s_wikiDataCache.find(skinId);
        if (it != s_wikiDataCache.end()) return it->second;
        return {};
    }

    void WikiImage::RequestMetadata(uint32_t skinId,const std::string& skinName,const std::string& weightClass) {
        namespace W=AlterEgo::WikiFreshness;
        if(!AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::PublicCatalog))return;
        const auto now=static_cast<int64_t>(std::time(nullptr));
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            const auto it=s_metadataFreshness.find(skinId);
            const auto age=it==s_metadataFreshness.end()?W::Stamp{}:it->second;
            if(s_stopWorker||!W::Due(age,now,W::SkinInterval,W::SkinRetry))return;
            namespace F=AlterEgo::RefreshEngine;
            auto claim=F::ClaimScope({F::ReferenceSource::Wiki,F::ReferenceDataset::SkinItemAcquisition,
                F::ScopeKind::Relationship,{F::ScopeIdentity::Numeric(F::EntityType::Skin,skinId)}},false,W::SkinRetry);
            if(!claim)return;
            try{
                QueuedRequest request{skinId,skinName,weightClass,true};
                request.metadataClaim=std::move(claim);s_remoteRequests.push_back(std::move(request));
            }catch(...){return;}
        }
        s_queueCV.notify_all();
    }

    void WikiImage::LoadWikiDataCache() {
        try {
            auto snapshot=AlterEgo::Cache::Wiki::Read(AlterEgo::GW2API::GetDataDirectory(),
                AlterEgo::Cache::Wiki::Kind::Metadata);
            if(!snapshot)return;
            const auto& j=*snapshot;
            std::lock_guard<std::mutex> lock(s_mutex);
            for (auto& [key, val] : j.items()) {
                uint32_t id = std::stoul(key);
                WikiSkinData data;
                data.acquisition = val.value("acquisition", "");
                data.collection = val.value("collection", "");
                data.set_name = val.value("set", "");
                data.vendor_name = val.value("vendor", "");
                data.vendor_location = val.value("vendor_location", "");
                data.vendor_waypoint = val.value("vendor_waypoint", "");
                data.vendor_cost = val.value("vendor_cost", "");
                data.vendor_cost_keys = val.value("vendor_cost_keys", "");
                s_wikiDataCache[id] = std::move(data);
            }
        } catch (...) {}
    }

    static std::filesystem::path ArtworkDbPath(){
        return AlterEgo::Storage::Paths(AlterEgo::GW2API::GetDataDirectory()).ArtworkCache();
    }
    static void PersistSkinFailure(uint32_t id,int64_t stamp){
        try{AlterEgo::ArtworkIndex::WithDb(ArtworkDbPath(),[&](auto& db){AlterEgo::ArtworkIndex::SetWikiSkinFailure(db,id,stamp);});}catch(...){}
    }
    static void PersistCurrencyFailure(const std::string& key,int64_t stamp){
        try{AlterEgo::ArtworkIndex::WithDb(ArtworkDbPath(),[&](auto& db){AlterEgo::ArtworkIndex::SetWikiCurrencyFailure(db,key,stamp);});}catch(...){}
    }
    void WikiImage::LoadFailedCache() {
        try {
            const auto now=static_cast<int64_t>(std::time(nullptr));
            auto j=AlterEgo::ArtworkIndex::WithDb(ArtworkDbPath(),[&](auto& db){
                AlterEgo::ArtworkIndex::InvalidateLegacySkinFailures(db);
                AlterEgo::Database::Transaction tx(db);
                for(const char* sql:{"DELETE FROM wiki_skin_failures WHERE failed_at>? OR failed_at<=?","DELETE FROM wiki_currency_failures WHERE failed_at>? OR failed_at<=?"}){
                    auto q=db.Prepare(sql);q.Bind(1,now);q.Bind(2,now-AlterEgo::ArtworkIndex::RetrySeconds);q.Execute();
                }
                tx.Commit();
                return AlterEgo::Cache::Wiki::Project(db,AlterEgo::Cache::Wiki::Kind::Failures);
            });
            std::lock_guard<std::mutex> lock(s_mutex);
            for(const auto& [key,val]:j.at("skins").items())
                s_failedPersistent[static_cast<uint32_t>(std::stoul(key))]=val.get<int64_t>();
            for(const auto& [key,val]:j.at("currencies").items())
                if(AlterEgo::ExternalResource::SafeCacheKey(key))s_currencyFailedPersistent[key]=val.get<int64_t>();
        } catch (...) {}
    }

    void WikiImage::RecordFailure(uint32_t skinId,bool confirmedMissing,const std::string& reason) {
        bool persist=false;int64_t stamp=0;
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            s_loading.erase(skinId);
            if(s_stopWorker||AlterEgo::Background::Workers().Stopping()||
                !AlterEgo::AutoRefreshPolicy::AllowRequest(AlterEgo::ApiActivity::CurrentReason()==AlterEgo::ApiActivity::Reason::Manual,AlterEgo::AutoRefreshPolicy::Dataset::PublicCatalog))return;
            s_failed[skinId]=std::chrono::steady_clock::now();
            s_imageErrors[skinId]=reason;
            if(confirmedMissing){stamp=static_cast<int64_t>(std::time(nullptr));s_failedPersistent[skinId]=stamp;persist=true;}
            else persist=s_failedPersistent.erase(skinId)>0;
        }
        if(persist)PersistSkinFailure(skinId,stamp);
    }

    // Static map of known vendor locations → nearest waypoint chat link
    // Chat codes computed from POI IDs: [0x04, id_le_bytes...] → base64
    static const std::unordered_map<std::string, std::string> s_waypointMap = {
        // Cultural armor vendors
        {"Creator's Commons",   "[&BBQEAAA=]"}, // Magustan Court WP, Rata Sum (id=1044)
        {"Rata Sum",            "[&BBQEAAA=]"},
        {"Trade Commons",       "[&BIYDAAA=]"}, // Trade Commons WP, Hoelbrak (id=902)
        {"Hoelbrak",            "[&BIYDAAA=]"},
        {"Ronan's Bower",       "[&BLwEAAA=]"}, // Ronan's WP, The Grove (id=1212)
        {"The Grove",           "[&BLwEAAA=]"},
        {"Dwayna High Road",    "[&BP4EAAA=]"}, // Ministers WP, Divinity's Reach (id=1278)
        {"Divinity's Reach",    "[&BP4EAAA=]"},
        {"Ligacus Aquilo",      "[&BKkDAAA=]"}, // Ligacus Aquilo WP, Black Citadel (id=937)
        {"Black Citadel",       "[&BKkDAAA=]"},
        // Dungeon vendors
        {"Fort Marriner",       "[&BDAEAAA=]"}, // Fort Marriner WP, Lion's Arch (id=1072)
        {"Lion's Arch",         "[&BDAEAAA=]"},
        // Orr temple karma vendors
        {"Cathedral of Silence",          "[&BCIDAAA=]"}, // Murdered Dreams WP, Cursed Shore (id=802)
        {"Cathedral of Zephyrs",          "[&BLACAAA=]"}, // Tempest WP, Malchor's Leap (id=688)
        {"Cathedral of Glorious Victory", "[&BPoCAAA=]"}, // Glorious Victory WP, Straits of Devastation (id=762)
        {"Cathedral of Verdance",         "[&BBsDAAA=]"}, // Verdance WP, Cursed Shore (id=795)
        {"Cathedral of Eternal Radiance", "[&BK0CAAA=]"}, // Lyssa WP, Malchor's Leap (id=685)
        {"The Narthex",                   "[&BCADAAA=]"}, // Arah WP, Cursed Shore (id=800)
        {"Cursed Shore",                  "[&BCADAAA=]"},
        {"Malchor's Leap",                "[&BLACAAA=]"},
        {"Straits of Devastation",        "[&BPoCAAA=]"},
    };

    // Look up waypoint chat link for a location string
    static std::string LookupWaypoint(const std::string& location) {
        // Try exact match first
        auto it = s_waypointMap.find(location);
        if (it != s_waypointMap.end()) return it->second;
        // Try substring match (location might be "Creator's Commons, Rata Sum")
        for (const auto& [key, val] : s_waypointMap) {
            if (location.find(key) != std::string::npos) return val;
        }
        return "";
    }

    // Parse vendor info from a set page's Acquisition section wikitext.
    // Extracts vendor name(s), location hierarchy from lines like:
    //   * [[Rata Sum]]
    //   ** [[Creator's Commons]]
    //   *** {{vendor|cultural armorsmith}} [[Frinna]]
    // Format a number with comma separators (e.g. 42000 -> "42,000")
    static std::string FormatNumber(int n) {
        std::string s = std::to_string(n);
        int insertPos = (int)s.length() - 3;
        while (insertPos > 0) {
            s.insert(insertPos, ",");
            insertPos -= 3;
        }
        return s;
    }

    // Extract per-piece currency cost from set page wikitext.
    // Handles wiki templates:
    //   {{karma|42000}}              -> "42,000 Karma"
    //   {{token|airship part|500}}   -> "500 Airship Parts"
    //   {{currency|1170|Trade Contract}} -> "1,170 Trade Contracts"
    static std::string ParseCurrencyCost(const std::string& wikitext, std::string& outKeys) {
        struct CurrencyResult {
            int amount = 0;
            std::string name;
            std::string rawKey; // raw currency name for wiki icon lookup
        };
        std::vector<CurrencyResult> found;

        // Helper: extract digits from a string
        auto extractInt = [](const std::string& s) -> int {
            std::string digits;
            for (char c : s) {
                if (c >= '0' && c <= '9') digits += c;
            }
            return digits.empty() ? 0 : std::stoi(digits);
        };

        // Helper: capitalize first letter
        auto capitalize = [](std::string s) -> std::string {
            if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] -= 32;
            return s;
        };

        // Pattern 1: {{karma|N}} or {{Karma|N}}
        for (const auto& prefix : {"{{karma|", "{{Karma|"}) {
            size_t pos = 0;
            int best = 0;
            while ((pos = wikitext.find(prefix, pos)) != std::string::npos) {
                size_t end = wikitext.find("}}", pos);
                if (end == std::string::npos) break;
                int val = extractInt(wikitext.substr(pos + strlen(prefix), end - pos - strlen(prefix)));
                if (val > 0 && (best == 0 || val < best)) best = val;
                pos = end + 2;
            }
            if (best > 0) found.push_back({best, "Karma", "Karma"});
        }

        // Pattern 2: {{token|NAME|N}} (HoT map currencies)
        {
            const char* prefix = "{{token|";
            size_t pos = 0;
            while ((pos = wikitext.find(prefix, pos)) != std::string::npos) {
                size_t end = wikitext.find("}}", pos);
                if (end == std::string::npos) break;
                std::string inner = wikitext.substr(pos + strlen(prefix), end - pos - strlen(prefix));
                // Split by | -> name, amount
                auto pipe = inner.find('|');
                if (pipe != std::string::npos) {
                    std::string name = inner.substr(0, pipe);
                    int val = extractInt(inner.substr(pipe + 1));
                    if (val > 0 && !name.empty()) {
                        // Capitalize each word for display
                        std::string display;
                        bool newWord = true;
                        for (char c : name) {
                            if (c == ' ') { display += c; newWord = true; }
                            else if (newWord) { display += (char)toupper(c); newWord = false; }
                            else display += c;
                        }
                        // Wiki file: capitalize words, replace spaces with underscores
                        std::string wikiKey = display;
                        std::replace(wikiKey.begin(), wikiKey.end(), ' ', '_');
                        display += "s"; // Pluralize for display
                        found.push_back({val, display, wikiKey});
                    }
                }
                pos = end + 2;
            }
        }

        // Pattern 3: {{currency|N|NAME}} (PoF/LW map currencies)
        {
            const char* prefix = "{{currency|";
            size_t pos = 0;
            while ((pos = wikitext.find(prefix, pos)) != std::string::npos) {
                size_t end = wikitext.find("}}", pos);
                if (end == std::string::npos) break;
                std::string inner = wikitext.substr(pos + strlen(prefix), end - pos - strlen(prefix));
                // Split by | -> amount, name
                auto pipe = inner.find('|');
                if (pipe != std::string::npos) {
                    int val = extractInt(inner.substr(0, pipe));
                    std::string name = inner.substr(pipe + 1);
                    // Trim
                    while (!name.empty() && name.front() == ' ') name.erase(name.begin());
                    while (!name.empty() && name.back() == ' ') name.pop_back();
                    if (val > 0 && !name.empty()) {
                        std::string wikiKey = name;
                        std::replace(wikiKey.begin(), wikiKey.end(), ' ', '_');
                        found.push_back({val, capitalize(name) + "s", wikiKey});
                    }
                }
                pos = end + 2;
            }
        }

        if (found.empty()) return "";

        // Build combined cost string (e.g. "500 Airship Parts + 1g")
        // Pick the smallest occurrence of each currency type (per-piece vs full-set)
        struct BestEntry { int amount; std::string rawKey; };
        std::unordered_map<std::string, BestEntry> best;
        for (const auto& r : found) {
            auto it = best.find(r.name);
            if (it == best.end() || r.amount < it->second.amount) {
                best[r.name] = {r.amount, r.rawKey};
            }
        }

        std::string result;
        std::string keys;
        for (const auto& [name, entry] : best) {
            if (!result.empty()) result += " + ";
            result += FormatNumber(entry.amount) + " " + name;
            if (!keys.empty()) keys += ",";
            keys += entry.rawKey;
        }
        outKeys = keys;
        return result;
    }

    static void ParseSetPageVendors(const std::string& wikitext,
                                     std::string& outVendorName,
                                     std::string& outVendorLocation,
                                     std::string& outWaypoint,
                                     std::string& outVendorCost,
                                     std::string& outVendorCostKeys) {
        // Find the Acquisition section
        auto acqPos = wikitext.find("== Acquisition ==");

        std::string location1, location2, vendorName;

        if (acqPos != std::string::npos) {
        // Parse lines after == Acquisition == until next section or end
        std::istringstream stream(wikitext.substr(acqPos));
        std::string line;
        std::getline(stream, line); // Skip the "== Acquisition ==" line

        while (std::getline(stream, line)) {
            // Stop at next section
            if (line.find("==") == 0) break;

            // Extract [[links]] from the line
            auto extractLink = [](const std::string& s) -> std::string {
                auto start = s.find("[[");
                if (start == std::string::npos) return "";
                start += 2;
                auto end = s.find("]]", start);
                if (end == std::string::npos) return "";
                std::string link = s.substr(start, end - start);
                // Handle piped links like [[Page|Display]]
                auto pipe = link.find('|');
                if (pipe != std::string::npos) link = link.substr(pipe + 1);
                return link;
            };

            // Count leading asterisks to determine hierarchy level
            size_t level = 0;
            for (char c : line) {
                if (c == '*') level++;
                else break;
            }

            if (level == 0) continue;

            std::string link = extractLink(line);
            if (link.empty()) continue;

            bool isVendor = (line.find("{{vendor") != std::string::npos);

            if (isVendor && vendorName.empty()) {
                // Take the first vendor found (PvE), skip subsequent (WvW etc.)
                vendorName = link;
                // Capture the current location context for this vendor
                if (!location2.empty() && !location1.empty()) {
                    outVendorLocation = location2 + ", " + location1;
                } else if (!location1.empty()) {
                    outVendorLocation = location1;
                }
                if (!location2.empty()) outWaypoint = LookupWaypoint(location2);
                if (outWaypoint.empty() && !location1.empty()) outWaypoint = LookupWaypoint(location1);
            } else if (level == 1) {
                location1 = link;
                location2.clear();
            } else if (level == 2) {
                location2 = link;
            }
        }
        } // end if (acqPos != npos)

        outVendorName = vendorName;

        // If no vendor found via Acquisition section, try wiki table format
        // (used by karma vendor set pages like Armageddon armor)
        if (outVendorName.empty()) {
            // Look for a table with Vendor and Location headers
            std::istringstream tableStream(wikitext);
            std::string tline;
            bool inVendorTable = false;
            int vendorCol = -1;
            int locationCol = -1;

            while (std::getline(tableStream, tline)) {
                // Detect table header row with Vendor/Location columns
                if (tline.find('!') == 0 || (tline.find('!') != std::string::npos && tline.find("Vendor") != std::string::npos)) {
                    // Parse column positions from header
                    std::vector<std::string> headers;
                    std::string hline = tline;
                    // Remove leading ! or ||
                    size_t hpos = 0;
                    while (hpos < hline.size() && (hline[hpos] == '!' || hline[hpos] == ' ')) hpos++;
                    hline = hline.substr(hpos);
                    // Split by !!
                    size_t splitPos = 0;
                    int colIdx = 0;
                    while (splitPos != std::string::npos) {
                        size_t nextSplit = hline.find("!!", splitPos);
                        std::string col;
                        if (nextSplit != std::string::npos) {
                            col = hline.substr(splitPos, nextSplit - splitPos);
                            splitPos = nextSplit + 2;
                        } else {
                            col = hline.substr(splitPos);
                            splitPos = std::string::npos;
                        }
                        // Trim
                        while (!col.empty() && col.front() == ' ') col.erase(col.begin());
                        while (!col.empty() && col.back() == ' ') col.pop_back();
                        if (col.find("Vendor") != std::string::npos) vendorCol = colIdx;
                        if (col.find("Location") != std::string::npos) locationCol = colIdx;
                        colIdx++;
                    }
                    if (vendorCol >= 0 && locationCol >= 0) {
                        inVendorTable = true;
                    }
                    continue;
                }

                if (!inVendorTable) continue;

                // End of table
                if (tline.find("|}") == 0) break;
                // Skip row separators
                if (tline.find("|-") == 0) continue;

                // Data row starts with |
                if (tline.size() > 1 && tline[0] == '|' && tline[1] != '-' && tline[1] != '}') {
                    // Split cells by ||
                    std::string dline = tline.substr(1); // skip leading |
                    std::vector<std::string> cells;
                    size_t cpos = 0;
                    while (cpos != std::string::npos) {
                        size_t nextC = dline.find("||", cpos);
                        if (nextC != std::string::npos) {
                            cells.push_back(dline.substr(cpos, nextC - cpos));
                            cpos = nextC + 2;
                        } else {
                            cells.push_back(dline.substr(cpos));
                            cpos = std::string::npos;
                        }
                    }

                    // Extract [[link]] from a cell
                    auto extractCellLink = [](const std::string& cell) -> std::string {
                        auto s = cell.find("[[");
                        if (s == std::string::npos) return "";
                        s += 2;
                        auto e = cell.find("]]", s);
                        if (e == std::string::npos) return "";
                        std::string link = cell.substr(s, e - s);
                        auto pipe = link.find('|');
                        if (pipe != std::string::npos) link = link.substr(pipe + 1);
                        return link;
                    };

                    if (vendorCol < (int)cells.size() && locationCol < (int)cells.size()) {
                        std::string vName = extractCellLink(cells[vendorCol]);
                        std::string vLoc = extractCellLink(cells[locationCol]);
                        if (!vName.empty()) {
                            outVendorName = vName;
                            outVendorLocation = vLoc;
                            outWaypoint = LookupWaypoint(vLoc);
                            break; // Take first vendor
                        }
                    }
                }
            }
        }

        // Extract currency cost (e.g. "42,000 Karma") from the set page text
        outVendorCost = ParseCurrencyCost(wikitext, outVendorCostKeys);
    }

    // Parse Skin infobox fields from wikitext
    static WikiSkinData ParseSkinInfobox(const std::string& wikitext) {
        WikiSkinData data;
        // Extract fields from {{Skin infobox ... }}
        auto extractField = [&](const std::string& field) -> std::string {
            std::string pattern = "| " + field + " = ";
            auto pos = wikitext.find(pattern);
            if (pos == std::string::npos) {
                // Try without space before =
                pattern = "|" + field + "=";
                pos = wikitext.find(pattern);
                if (pos == std::string::npos) return "";
            }
            pos += pattern.size();
            auto end = wikitext.find('\n', pos);
            if (end == std::string::npos) end = wikitext.size();
            std::string val = wikitext.substr(pos, end - pos);
            // Trim whitespace
            while (!val.empty() && (val.back() == ' ' || val.back() == '\r')) val.pop_back();
            while (!val.empty() && val.front() == ' ') val.erase(val.begin());
            // Strip wiki markup like [[ and ]]
            std::string clean;
            for (size_t i = 0; i < val.size(); i++) {
                if (val[i] == '[' || val[i] == ']') continue;
                clean += val[i];
            }
            return clean;
        };

        data.acquisition = extractField("acquisition");
        data.collection = extractField("collection");
        data.set_name = extractField("set");
        return data;
    }

    std::string WikiImage::LocalRevision(uint32_t id){
        const auto verified=s_sources.find(id);
        if(verified!=s_sources.end())return verified->second.revision;
        const auto fallback=s_localRevisions.find(id);
        return fallback==s_localRevisions.end()?std::string{}:fallback->second;
    }
    bool WikiImage::LoadFromDisk(uint32_t id,const std::string& rev,const std::string& path) {
        if(!s_API||path.empty())return false;
        {std::lock_guard<std::mutex> lock(s_mutex);if(LocalRevision(id)!=rev)return true;}
        const auto identifier=TextureId(id,rev);
        try{
            auto* tex=s_API->Textures_GetOrCreateFromFile(identifier.c_str(),path.c_str());
            std::lock_guard<std::mutex> lock(s_mutex);
            if(LocalRevision(id)!=rev)return true;
            if(tex&&tex->Resource){s_imageCache[id]=tex;s_textureRevision[id]=rev;s_texturePending.erase(id);}
            else s_texturePending[id]=std::chrono::steady_clock::now();
        }catch(...){
            std::lock_guard<std::mutex> lock(s_mutex);
            s_texturePending.erase(id);s_imageErrors[id]="Cached preview could not be loaded";
        }
        return true;
    }
    int64_t WikiImage::ManualRetryRemainingLocked(uint32_t id,std::chrono::steady_clock::time_point now){
        const auto it=s_manualAttempts.find(id);
        return it==s_manualAttempts.end()?0:AlterEgo::WikiFreshness::ManualPreviewRemaining(
            std::chrono::duration_cast<std::chrono::seconds>(now-it->second).count());
    }
    int64_t WikiImage::ManualRetryRemaining(uint32_t id){
        if(!Ready())return 0;
        std::lock_guard<std::mutex> lock(s_mutex);
        return ManualRetryRemainingLocked(id,std::chrono::steady_clock::now());
    }
    void WikiImage::RequestImage(uint32_t id,const std::string& name,const std::string& weight,bool manual){
        if(!Ready()||!s_API||name.empty()||!id)return;
        const bool allowed=AlterEgo::AutoRefreshPolicy::AllowRequest(manual,AlterEgo::AutoRefreshPolicy::Dataset::PublicCatalog);
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            if(s_stopWorker||s_loading.count(id))return;
            const auto steady=std::chrono::steady_clock::now();
            if(manual&&(!allowed||ManualRetryRemainingLocked(id,steady)>0))return;
            const auto checked=s_localChecked.find(id);
            const bool localDue=!s_imageCache.count(id)&&!s_texturePending.count(id)&&
                (manual||checked==s_localChecked.end()||AlterEgo::ArtworkIndex::LocalProbeDue(steady,checked->second,std::chrono::seconds(RETRY_COOLDOWN_SEC)));
            const auto now=static_cast<int64_t>(std::time(nullptr));
            const auto it=s_sources.find(id);
            const bool due=it==s_sources.end()||AlterEgo::WikiArtwork::Due(it->second,now);
            const auto fail=s_failed.find(id);const auto persistent=s_failedPersistent.find(id);
            const bool cooling=fail!=s_failed.end()&&steady-fail->second<std::chrono::seconds(RETRY_COOLDOWN_SEC);
            const bool missing=persistent!=s_failedPersistent.end()&&AlterEgo::WikiFreshness::ArtworkRemaining(persistent->second,now,true)>0;
            if(localDue||(allowed&&(manual||(due&&!cooling&&!missing)))){
                try{
                    s_loading[id]=true;
                    s_requestQueue.push_back({id,name,weight,false,manual,localDue});
                    if(localDue)s_localChecked[id]=steady;
                    if(manual)s_manualAttempts[id]=steady;
                }catch(...){s_loading.erase(id);}
            }
        }
        s_queueCV.notify_all();
        if(allowed)RequestMetadata(id,name,weight);
    }
    Texture_t* WikiImage::GetImage(uint32_t id){
        if(!Ready()||!s_API)return nullptr;
        std::string rev;Texture_t* old=nullptr;bool pending=false;
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            rev=LocalRevision(id);
            auto it=s_imageCache.find(id);
            if(it!=s_imageCache.end()&&it->second&&it->second->Resource){
                old=it->second;auto actual=s_textureRevision.find(id);
                if(actual!=s_textureRevision.end()&&actual->second==rev)return old;
            }
            pending=s_texturePending.count(id)!=0;
        }
        if(!pending)return old;
        Texture_t* tex=nullptr;
        try{tex=s_API->Textures_Get(TextureId(id,rev).c_str());}catch(...){}
        std::lock_guard<std::mutex> lock(s_mutex);
        if(LocalRevision(id)!=rev)return old;
        if(tex&&tex->Resource){s_imageCache[id]=tex;s_textureRevision[id]=rev;s_texturePending.erase(id);return tex;}
        auto it=s_texturePending.find(id);
        if(it!=s_texturePending.end()&&std::chrono::steady_clock::now()-it->second>=std::chrono::seconds(15)){
            s_texturePending.erase(it);s_imageErrors[id]="Cached preview could not be loaded";
        }
        return old;
    }
    bool WikiImage::IsLoading(uint32_t id){
        if(!Ready())return false;
        std::lock_guard<std::mutex> lock(s_mutex);
        return s_loading.count(id)||s_texturePending.count(id);
    }
    std::string WikiImage::ImageStatus(uint32_t skinId){
        if(!Ready())return "Wiki preview unavailable";
        std::lock_guard<std::mutex> lock(s_mutex);
        if(s_loading.count(skinId))return "Refreshing Wiki preview...";
        if(s_texturePending.count(skinId))return "Loading cached preview...";
        auto reason=s_imageErrors.find(skinId);
        std::string message=reason==s_imageErrors.end()?(s_sources.count(skinId)?"Preview cached":"Preview not verified"):reason->second;
        const auto p=s_failedPersistent.find(skinId);
        const auto f=s_failed.find(skinId);
        const auto cached=s_imageCache.find(skinId);
        const bool usable=cached!=s_imageCache.end()&&cached->second&&cached->second->Resource;
        if(usable&&(reason==s_imageErrors.end()||reason->second!="Cached preview could not be loaded"))
            message=s_sources.count(skinId)?"Preview cached":"Preview cached; source not verified";
        if(p!=s_failedPersistent.end()){
            const auto remaining=AlterEgo::WikiFreshness::ArtworkRemaining(p->second,static_cast<int64_t>(std::time(nullptr)),true);
            if(remaining>0)return (usable?std::string("Preview cached; source verification retry in "):std::string("No preview found; automatic refresh in "))+std::to_string((remaining+3599)/3600)+"h";
        }
        if(f!=s_failed.end()){
            const auto remaining=RETRY_COOLDOWN_SEC-std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now()-f->second).count();
            if(remaining>0)message+="; retry in "+std::to_string((remaining+59)/60)+"m";
        }
        return message;
    }

    void WikiImage::Tick() {
        if(!Ready()||!s_API)return;
        namespace S=AlterEgo::ArtworkScheduling;
        const auto now=[]{return std::chrono::steady_clock::now();};
        const auto stop=[]{return s_stopWorker.load();};
        S::PublishFrame(s_readyQueue,s_mutex,S::PreviewFrame,S::WikiFrameTime,stop,[](const auto& entry){
            {
                std::lock_guard<std::mutex> lock(s_mutex);
                if(LocalRevision(entry.id)!=entry.revision)return;
                const auto loaded=s_imageCache.find(entry.id);
                if((loaded!=s_imageCache.end()&&loaded->second&&loaded->second->Resource&&
                    s_textureRevision[entry.id]==entry.revision)||s_texturePending.count(entry.id))return;
            }
            try{if(LoadFromDisk(entry.id,entry.revision,entry.path))return;}catch(...){}
            std::lock_guard<std::mutex> lock(s_mutex);
            s_imageErrors[entry.id]="Cached preview could not be loaded";
        },now);
        S::PublishFrame(s_currencyReadyQueue,s_mutex,S::CurrencyFrame,S::WikiFrameTime,stop,[](const auto& entry){
            const auto& [key,path]=entry;
            {
                std::lock_guard<std::mutex> lock(s_mutex);
                const auto loaded=s_currencyIcons.find(key);
                if((loaded!=s_currencyIcons.end()&&loaded->second&&loaded->second->Resource)||
                    (s_currencyTexturePending.count(key)&&!AlterEgo::ArtworkScheduling::PendingExpired<std::chrono::steady_clock>(
                        s_currencyTexturePending.at(key),std::chrono::steady_clock::now())))return;
            }
            Texture_t* tex=nullptr;
            try{tex=s_API->Textures_GetOrCreateFromFile(CurrencyIconTexId(key).c_str(),path.c_str());}catch(...){}
            std::lock_guard<std::mutex> lock(s_mutex);
            if(tex&&tex->Resource){s_currencyIcons[key]=tex;s_currencyTexturePending.erase(key);}
            else s_currencyTexturePending[key]=std::chrono::steady_clock::now();
        },now);
    }

    // URL-encode a string for use in wiki API queries
    static std::string UrlEncode(const std::string& str) {
        std::string encoded;
        for (char c : str) {
            if (isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' || c == '.' || c == '~') {
                encoded += c;
            } else if (c == ' ') {
                encoded += '+';
            } else {
                char hex[4];
                snprintf(hex, sizeof(hex), "%%%02X", (unsigned char)c);
                encoded += hex;
            }
        }
        return encoded;
    }

    WikiImage::PreviewLinks WikiImage::GetPreviewLinks(uint32_t id,const std::string& name){
        PreviewLinks out;std::string rev;
        (void)name;
        if(id)out.wikiUrl=AlterEgo::UI::CatalogWikiSearchUrl(AlterEgo::ChatLink::EncodeSkin(id));
        if(!Ready())return out;
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            auto it=s_sources.find(id);
            rev=LocalRevision(id);
            if(it!=s_sources.end())out.imageUrl=it->second.url;
        }
        auto path=GetCacheFilePath(id,rev);
        if(PreviewFileExists(path))out.localPath=path;else out.imageUrl.clear();
        return out;
    }
    static json ArtworkQuery(const std::string& params,const HttpClient::Cancellation& cancelled){
        auto r=HttpClient::GetWikiEx("https://wiki.guildwars2.com/api.php?action=query&format=json&"+params,cancelled);
        if(r.Neutral())throw AlterEgo::Background::Cancelled{};
        return AlterEgo::WikiArtwork::Query(r.status_code,r.body);
    }

    // Helper: search wiki for a page title by name. Returns empty if not found.
    static std::string WikiSearchPageTitle(const std::string& query,bool& attempted,const HttpClient::Cancellation& cancelled) {
        std::string searchUrl = "https://wiki.guildwars2.com/api.php?action=query&list=search"
                                "&srsearch=" + UrlEncode(query) +
                                "&srnamespace=0&srlimit=1&format=json";
        auto response=HttpClient::GetWikiEx(searchUrl,cancelled);response.AccumulateCompletedAttempt(attempted);
        if(response.status_code<200||response.status_code>=300)return "";
        const auto& searchResp=response.body;
        if (searchResp.empty()) return "";

        try {
            json j = AlterEgo::Untrusted::Parse(searchResp,AlterEgo::Untrusted::Wiki);
            if (j.contains("query") && j["query"].contains("search") &&
                j["query"]["search"].is_array() && !j["query"]["search"].empty()) {
                return j["query"]["search"][0].value("title", "");
            }
        } catch (...) {}
        return "";
    }

    namespace Artwork=AlterEgo::WikiArtwork;
    static json ArtworkPage(const std::string& title,const HttpClient::Cancellation& cancelled){
        return ArtworkQuery("titles="+UrlEncode(title)+"&redirects=1&prop=images%7Ccategories&imlimit=50&cllimit=50",cancelled);
    }
    static std::optional<Artwork::Source> ResolvePreview(const std::string& file,const std::string& page,const HttpClient::Cancellation& cancelled){
        return Artwork::ImageSource(ArtworkQuery("titles="+UrlEncode(file)+"&redirects=1&prop=imageinfo&iiprop=url%7Csize%7Csha1",cancelled),page,static_cast<int64_t>(std::time(nullptr)));
    }
    static Artwork::Gallery PageGallery(const std::string& title,const HttpClient::Cancellation& cancelled){
        const auto r=HttpClient::GetWikiEx("https://wiki.guildwars2.com/api.php?action=parse&page="+UrlEncode(title)+"&redirects=1&prop=wikitext&format=json",cancelled);
        if(r.Neutral())throw AlterEgo::Background::Cancelled{};
        if(r.status_code!=200)throw std::runtime_error("Wiki gallery lookup failed");
        const auto j=AlterEgo::Untrusted::Parse(r.body,AlterEgo::Untrusted::Wiki);
        return Artwork::ReadGallery(j.at("parse").at("wikitext").at("*").get<std::string>());
    }

    static std::string ArtworkSearchTitle(const std::string& name,const HttpClient::Cancellation& cancelled){
        auto j=ArtworkQuery("list=search&srsearch="+UrlEncode(name)+"&srnamespace=0&srlimit=1",cancelled);
        const auto& matches=j.at("query").at("search");
        if(!matches.is_array())throw std::runtime_error("Invalid Wiki search");
        return matches.empty()?std::string{}:matches.at(0).at("title").get<std::string>();
    }

    WikiSkinData WikiImage::ScrapeAcquisitionFromPage(const std::string& pageTitle,bool& attempted) {
        std::string url = "https://wiki.guildwars2.com/api.php?action=parse"
                          "&page=" + UrlEncode(pageTitle) +
                          "&prop=wikitext&format=json";
        auto response=HttpClient::GetWikiEx(url,[]{return s_stopWorker.load();});response.AccumulateCompletedAttempt(attempted);
        if(response.status_code<200||response.status_code>=300)return {};
        const auto& resp=response.body;
        if (resp.empty()) return {};

        try {
            json j = AlterEgo::Untrusted::Parse(resp,AlterEgo::Untrusted::Wiki);
            if (j.contains("parse") && j["parse"].contains("wikitext")) {
                std::string wikitext = j["parse"]["wikitext"].value("*", "");
                std::string lower=wikitext;
                std::transform(lower.begin(),lower.end(),lower.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
                if (lower.find("{{skin infobox")!=std::string::npos||lower.find("{{item infobox")!=std::string::npos) {
                    return ParseSkinInfobox(wikitext);
                }
            }
        } catch (...) {}
        return {};
    }

    std::optional<Artwork::Source> WikiImage::DiscoverPreview(uint32_t id,const std::string& name,const std::string& weight){
        // Retain the proven exact weapon fast path. The size and revision
        // come from the Wiki, not from a guessed CDN address.
        const HttpClient::Cancellation cancelled=[]{return s_stopWorker.load();};
        if(weight.empty())if(auto s=ResolvePreview("File:"+name+".jpg",name,cancelled))return s;
        const auto candidates=Artwork::PreviewCandidates(name,weight);
        std::unordered_set<std::string> tried;
        unsigned fileLookups=0;
        const auto inspect=[&](const std::string& title)->std::optional<Artwork::Source>{
            if(s_stopWorker||!Artwork::PlainTitle(title))return std::nullopt;
            const auto j=ArtworkPage(title,cancelled);const auto& p=Artwork::SinglePage(j);
            if(!Artwork::EligiblePage(p))return std::nullopt;
            const auto actual=p.at("title").get<std::string>();
            auto gallery=PageGallery(actual,cancelled);
            const bool newDisambiguation=Artwork::Lower(title)==Artwork::Lower(name+" (skin)");
            if(!Artwork::PreviewArticleEligible(gallery,id,newDisambiguation))return std::nullopt;
            const auto resolve=[&](const std::vector<std::string>& files)->std::optional<Artwork::Source>{
                for(const auto& file:files){
                    if(s_stopWorker)return std::nullopt;
                    if(!tried.insert(Artwork::Lower(file)).second)continue;
                    if(++fileLookups>12)throw std::runtime_error("Wiki preview candidate limit");
                    if(auto src=ResolvePreview(file,actual,cancelled))return src;
                }
                return std::nullopt;
            };
            if(auto src=resolve(Artwork::RankedFiles(j,name,gallery)))return src;
            if(!gallery.set.empty()&&Artwork::Lower(gallery.set)!=Artwork::Lower(actual)){
                const auto setPage=ArtworkPage(gallery.set,cancelled);
                if(Artwork::EligiblePage(Artwork::SinglePage(setPage))){
                    // Only the verified associated set's named gallery files.
                    Artwork::Gallery setGallery;setGallery.set=gallery.set;
                    if(auto src=resolve(Artwork::RankedFiles(setPage,name,setGallery)))return src;
                    if(setPage.contains("continue"))throw std::runtime_error("Incomplete set gallery");
                }
            }
            if(j.contains("continue"))throw std::runtime_error("Incomplete Wiki gallery");
            return std::nullopt;
        };
        for(const auto& title:candidates)if(auto s=inspect(title))return s;
        if(s_stopWorker)return std::nullopt;
        auto found=ArtworkSearchTitle(name,cancelled);
        // An unrelated fuzzy result must not lend its gallery to this skin.
        if(!found.empty()&&Artwork::Lower(found).rfind(Artwork::Lower(name)+" (",0)==0&&
            std::find(candidates.begin(),candidates.end(),found)==candidates.end())
            if(auto s=inspect(found))return s;
        return std::nullopt;
    }

    std::string WikiImage::CurrencyIconCachePath(const std::string& key) {
        return s_cacheDir + "\\currency_" + key + ".png";
    }

    std::string WikiImage::CurrencyIconTexId(const std::string& key) {
        return "TEX_CURRENCY_" + key;
    }

    Texture_t* WikiImage::GetCurrencyIcon(const std::string& key) {
        if (!Ready() || !s_API || !AlterEgo::ExternalResource::SafeCacheKey(key)) return nullptr;

        {
            std::lock_guard<std::mutex> lock(s_mutex);
            auto it = s_currencyIcons.find(key);
            if (it != s_currencyIcons.end()) {
                if (it->second && it->second->Resource) return it->second;
                s_currencyIcons.erase(it);
            }
        }

        // Check if Nexus loaded the texture since we last checked
        std::string texId = CurrencyIconTexId(key);
        Texture_t* tex = nullptr;
        try {
            tex = s_API->Textures_Get(texId.c_str());
        } catch (...) {
            return nullptr;
        }
        if (tex && tex->Resource) {
            std::lock_guard<std::mutex> lock(s_mutex);
            s_currencyIcons[key] = tex;s_currencyTexturePending.erase(key);
            return tex;
        }

        // Local validation and HTTP admission belong to the existing Wiki
        // worker. Host texture publication still happens in Tick.
        DownloadCurrencyIcons(key);
        return nullptr;
    }

    void WikiImage::DownloadCurrencyIcons(const std::string& keys) {
        if(!Ready())return;
        const auto now=std::chrono::steady_clock::now();
        std::istringstream iss(keys);
        std::string key;
        bool queued=false;
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            if(s_stopWorker)return;
            while(std::getline(iss,key,',')){
                if(!AlterEgo::ExternalResource::SafeCacheKey(key)||s_currencyIcons.count(key)||s_currencyPending.count(key))continue;
                const auto checked=s_currencyLocalChecks.find(key);
                if(checked!=s_currencyLocalChecks.end()&&now-checked->second<std::chrono::seconds(RETRY_COOLDOWN_SEC))continue;
                try{
                    s_currencyPending.insert(key);s_currencyRequests.push_back(key);s_currencyLocalChecks[key]=now;queued=true;
                }catch(...){s_currencyPending.erase(key);}
            }
        }
        if(queued)s_queueCV.notify_all();
    }

    std::vector<std::string> WikiImage::QualifyCurrencyIcons(const std::vector<std::string>& keyList) {
        if(s_stopWorker)return {};
        // Phase 1: filter to keys that need network lookup.
        std::vector<std::string> toFetch;
        toFetch.reserve(keyList.size());
        int64_t nowTs = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        const auto cache=AlterEgo::Storage::Paths(AlterEgo::GW2API::GetDataDirectory()).CacheDirectory();
        for(const auto& key:keyList){
            if(s_stopWorker)return {};
            const auto local=AlterEgo::ArtworkIndex::FindCurrency(cache,key);
            if(!local.empty()){
                bool change=false;
                {std::lock_guard<std::mutex> lock(s_mutex);change=!s_indexedFiles.currencies.count(key)||s_currencyFailedPersistent.count(key);}
                if(change)try{AlterEgo::ArtworkIndex::WithDb(ArtworkDbPath(),[&](auto& db){
                    AlterEgo::Database::Transaction tx(db);
                    AlterEgo::ArtworkIndex::StoreCurrencyFile(db,key);AlterEgo::ArtworkIndex::SetWikiCurrencyFailure(db,key,0);tx.Commit();
                });std::lock_guard<std::mutex> lock(s_mutex);s_indexedFiles.currencies.insert(key);}catch(...){}
                std::lock_guard<std::mutex> lock(s_mutex);
                s_currencyFailedPersistent.erase(key);
                if(!s_currencyIcons.count(key))s_currencyReadyQueue.emplace_back(key,local.u8string());
                continue;
            }
            bool indexed=false;
            {std::lock_guard<std::mutex> lock(s_mutex);indexed=s_indexedFiles.currencies.count(key)!=0;}
            if(indexed)try{AlterEgo::ArtworkIndex::WithDb(ArtworkDbPath(),[&](auto& db){AlterEgo::ArtworkIndex::ForgetCurrencyFile(db,key);});
                std::lock_guard<std::mutex> lock(s_mutex);s_indexedFiles.currencies.erase(key);}catch(...){}
            if(!AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::PublicCatalog))continue;
            bool expired=false,eligible=false;
            {
                std::lock_guard<std::mutex> lock(s_mutex);
                auto fit=s_currencyFailedPersistent.find(key);
                if(fit!=s_currencyFailedPersistent.end()&&AlterEgo::WikiFreshness::ArtworkRemaining(fit->second,nowTs,true)==0){
                    s_currencyFailedPersistent.erase(fit);expired=true;
                }
                const auto stamp=[](const auto& map,const auto& k)->int64_t{
                    const auto it=map.find(k);return it==map.end()?0:it->second;
                };
                eligible=AlterEgo::WikiFreshness::CurrencyArtworkDue(false,false,stamp(s_currencyAttempts,key),stamp(s_currencyFailedPersistent,key),nowTs);
            }
            if(expired)PersistCurrencyFailure(key,0);
            if(eligible)toFetch.push_back(key);
        }
        return toFetch;
    }

    void WikiImage::FetchCurrencyIcons(const std::vector<std::string>& keyList) {
        if(s_stopWorker||keyList.empty()||!AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::PublicCatalog))return;
        // A file may have appeared while waiting behind another HTTP request.
        // Recheck locally and start the session attempt only at remote admission.
        const auto toFetch=QualifyCurrencyIcons(keyList);
        if(s_stopWorker||toFetch.empty())return;
        const auto nowTs=static_cast<int64_t>(std::time(nullptr));
        const HttpClient::Cancellation cancelled=[]{return s_stopWorker.load();};
        const auto cache=AlterEgo::Storage::Paths(AlterEgo::GW2API::GetDataDirectory()).CacheDirectory();

        // Phase 2: batched URL resolution (up to 50 titles per wiki API call).
        std::unordered_map<std::string, std::string> resolved; // key -> imageUrl ("" if missing)
        const size_t BATCH = 50;
        for (size_t i = 0; i < toFetch.size(); i += BATCH) {
            if(s_stopWorker)return;
            size_t end = std::min(i + BATCH, toFetch.size());
            std::string titles;
            for (size_t j = i; j < end; j++) {
                if (!titles.empty()) titles += "|";
                titles += "File:" + toFetch[j] + ".png";
            }
            std::string url = "https://wiki.guildwars2.com/api.php?action=query"
                              "&titles=" + UrlEncode(titles) +
                              "&prop=imageinfo&iiprop=url&format=json";
            auto reply=HttpClient::GetWikiEx(url,cancelled);
            if(s_stopWorker||AlterEgo::Background::Workers().Stopping())return;
            if(reply.CompletedTransportAttempt()){
                std::lock_guard<std::mutex> lock(s_mutex);
                for(size_t j=i;j<end;++j)s_currencyAttempts[toFetch[j]]=nowTs;
            }
            if(reply.Neutral()||reply.status_code<200||reply.status_code>=300||reply.body.empty())continue;
            const auto& resp=reply.body;
            try {
                json j = AlterEgo::Untrusted::Parse(resp,AlterEgo::Untrusted::Wiki);
                if (!j.contains("query") || !j["query"].contains("pages")) continue;
                // Wiki may normalise titles (e.g. spaces vs underscores). Build a
                // normalised->original map so we can match pages back to keys.
                std::unordered_map<std::string, std::string> normToOrig;
                if (j["query"].contains("normalized") && j["query"]["normalized"].is_array()) {
                    for (const auto& n : j["query"]["normalized"]) {
                        std::string from = n.value("from", "");
                        std::string to = n.value("to", "");
                        if (!from.empty() && !to.empty()) normToOrig[to] = from;
                    }
                }
                for (auto& [pageId, page] : j["query"]["pages"].items()) {
                    std::string title = page.value("title", "");
                    std::string original = title;
                    auto norm = normToOrig.find(title);
                    if (norm != normToOrig.end()) original = norm->second;
                    // Strip "File:" prefix and ".png" suffix to recover key.
                    if (original.rfind("File:", 0) == 0) original = original.substr(5);
                    if (original.size() > 4 && original.substr(original.size() - 4) == ".png")
                        original = original.substr(0, original.size() - 4);
                    std::string imgUrl;
                    if (page.contains("imageinfo") && page["imageinfo"].is_array() &&
                        !page["imageinfo"].empty()) {
                        imgUrl = page["imageinfo"][0].value("url", "");
                    }
                    resolved[original] = imgUrl;
                }
            } catch (...) {}
        }

        // Phase 3: per-key download / negative-cache update.
        for (const auto& key : toFetch) {
            if(s_stopWorker)return;
            auto rit = resolved.find(key);
            if (rit == resolved.end()) {
                // Wiki response didn't surface this key (could be title-normalisation
                // mismatch on special chars). Leave for next session rather than
                // marking as a confirmed missing page.
                continue;
            }
            const std::string& imageUrl = rit->second;
            if (imageUrl.empty()) {
                {
                    std::lock_guard<std::mutex> lock(s_mutex);
                    if(s_stopWorker||AlterEgo::Background::Workers().Stopping())return;
                    s_currencyFailedPersistent[key] = nowTs;
                }
                PersistCurrencyFailure(key,nowTs);
                continue;
            }
            if(!AlterEgo::ExternalResource::SafeCacheKey(key)||!AlterEgo::ArtworkIndex::CanWriteWiki(cache,"currency_"+key+".png"))continue;
            std::string path = CurrencyIconCachePath(key);
            using O=HttpClient::ArtworkOutcome;
            const auto outcome=HttpClient::DownloadArtwork(imageUrl,path,cancelled);
            if(outcome==O::Published){
                if(s_stopWorker)return;
                const auto qualified=AlterEgo::ArtworkIndex::FindCurrency(cache,key);
                if(qualified.empty())continue;
                try{AlterEgo::ArtworkIndex::WithDb(ArtworkDbPath(),[&](auto& db){
                    AlterEgo::ArtworkIndex::StoreCurrencyFile(db,key);AlterEgo::ArtworkIndex::SetWikiCurrencyFailure(db,key,0);
                });}catch(...){}
                std::lock_guard<std::mutex> lock(s_mutex);
                if(s_stopWorker)return;
                s_indexedFiles.currencies.insert(key);s_currencyFailedPersistent.erase(key);s_currencyReadyQueue.emplace_back(key,qualified.u8string());
            }
            else if(outcome==O::RemoteFailure&&!s_stopWorker&&!AlterEgo::Background::Workers().Stopping()){
                {std::lock_guard<std::mutex> lock(s_mutex);s_currencyFailedPersistent[key]=nowTs;}
                PersistCurrencyFailure(key,nowTs);
            }
            // Local write and cancelled failures remain session attempts.
        }
    }

    void WikiImage::RefreshMetadata(uint32_t id,const std::string& name,const std::string& weight,
                                    const std::shared_ptr<AlterEgo::RefreshEngine::ScopeClaim>& claim) {
        namespace W=AlterEgo::Cache::Wiki;
        const auto root=AlterEgo::GW2API::GetDataDirectory();
        const auto attempt=static_cast<int64_t>(std::time(nullptr));
        auto stopped=[] {return s_stopWorker.load()||AlterEgo::Background::Workers().Stopping()||!AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::PublicCatalog);};
        using O=AlterEgo::ApiActivity::ScopeOutcome;
        AlterEgo::WikiAcquisition::LegacyAttempt outcome(claim,stopped,[&]{
            W::WithDb(root,[&](auto& db){if(!stopped())W::MarkAttempt(db,id,attempt);});
            if(!stopped()){
                std::lock_guard<std::mutex> lock(s_mutex);
                s_metadataFreshness[id].attempt=std::max(s_metadataFreshness[id].attempt,attempt);
            }
        });
        if(stopped())return;
        auto& attempted=outcome.Attempted();
        std::vector<std::string> candidates;
        if(!weight.empty()){
            auto wc=weight;
            std::transform(wc.begin(),wc.end(),wc.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
            candidates.push_back(name+" ("+wc+" skin)");
            candidates.push_back(name+" ("+wc+")");
        }
        candidates.push_back(name);
        WikiSkinData data;
        auto usable=[](const WikiSkinData& d){return !d.acquisition.empty()||!d.collection.empty()||!d.set_name.empty();};
        for(const auto& page:candidates){
            if(s_stopWorker)return;
            data=ScrapeAcquisitionFromPage(page,attempted);
            if(usable(data))break;
        }
        if(!usable(data)){
            if(s_stopWorker)return;
            auto page=WikiSearchPageTitle(name,attempted,stopped);
            if(!page.empty()&&std::find(candidates.begin(),candidates.end(),page)==candidates.end())
                data=ScrapeAcquisitionFromPage(page,attempted);
        }
        if(!usable(data))return;
        if(!data.set_name.empty()){
            if(s_stopWorker)return;
            auto response=HttpClient::GetWikiEx("https://wiki.guildwars2.com/api.php?action=parse&page="+UrlEncode(data.set_name)+"&prop=wikitext&format=json",stopped);
            response.AccumulateCompletedAttempt(attempted);
            if(response.status_code!=200)return;
            auto parsed=AlterEgo::Untrusted::Parse(response.body,AlterEgo::Untrusted::Wiki);
            auto body=parsed.at("parse").at("wikitext").at("*").get<std::string>();
            if(body.empty())return;
            ParseSetPageVendors(body,data.vendor_name,data.vendor_location,data.vendor_waypoint,data.vendor_cost,data.vendor_cost_keys);
        }
        if(s_stopWorker)return;
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            const auto it=s_wikiDataCache.find(id);
            if(it!=s_wikiDataCache.end()){
                const auto& old=it->second;
                if((!old.acquisition.empty()&&data.acquisition.empty())||
                   (!old.collection.empty()&&data.collection.empty())||
                   (!old.set_name.empty()&&data.set_name.empty())||
                   (!old.vendor_name.empty()&&data.vendor_name.empty())||
                   (!old.vendor_cost.empty()&&data.vendor_cost.empty())||
                   (!old.vendor_location.empty()&&data.vendor_location.empty())||
                   (!old.vendor_waypoint.empty()&&data.vendor_waypoint.empty())||
                   (!old.vendor_cost_keys.empty()&&data.vendor_cost_keys.empty()))return;
            }
        }
        json row={{"acquisition",data.acquisition},{"collection",data.collection},{"set",data.set_name},
                  {"vendor",data.vendor_name},{"vendor_location",data.vendor_location},{"vendor_waypoint",data.vendor_waypoint},
                  {"vendor_cost",data.vendor_cost},{"vendor_cost_keys",data.vendor_cost_keys}};
        const auto verified=static_cast<int64_t>(std::time(nullptr));
        W::WithDb(root,[&](auto& db){if(stopped())throw AlterEgo::Background::Cancelled{};W::StoreVerified(db,id,row,verified);});
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            s_wikiDataCache[id]=data;
            s_metadataFreshness[id]={verified,verified};
        }
        outcome.Complete(O::LegacyAccepted);
        if(!data.vendor_cost_keys.empty()&&!s_stopWorker)DownloadCurrencyIcons(data.vendor_cost_keys);
    }

    void WikiImage::LocalWorker(){
        try{
            const auto paths=AlterEgo::Storage::Paths(AlterEgo::GW2API::GetDataDirectory());
            if(AlterEgo::ArtworkIndex::WithDb(paths.ArtworkCache(),AlterEgo::ArtworkIndex::WikiReconstructionNeeded)){
                AlterEgo::ArtworkIndex::ReconstructWiki(paths.CacheDirectory(),paths.ArtworkCache(),s_stopWorker);
                if(!s_stopWorker){
                    auto fallback=AlterEgo::ArtworkIndex::WithDb(paths.ArtworkCache(),AlterEgo::ArtworkIndex::ReadPreviewFallbacks);
                    auto files=AlterEgo::ArtworkIndex::WithDb(paths.ArtworkCache(),AlterEgo::ArtworkIndex::ReadWikiFiles);
                    std::lock_guard<std::mutex> lock(s_mutex);
                    s_indexedFiles=std::move(files);s_localRevisions=std::move(fallback);s_localChecked.clear();
                }
            }
        }catch(...){}
        while(!s_stopWorker){
            QueuedRequest req{};
            std::vector<std::string> currencies;
            {
                std::unique_lock<std::mutex> lock(s_mutex);
                if(!AlterEgo::Background::WaitForQueue(s_queueCV,lock,[]{return s_stopWorker.load();},
                    []{return !s_requestQueue.empty()||!s_currencyRequests.empty();}))return;
                if(!s_requestQueue.empty()){
                    req=std::move(s_requestQueue.front());s_requestQueue.erase(s_requestQueue.begin());
                }else currencies=AlterEgo::ArtworkScheduling::Take(s_currencyRequests,50);
            }
            if(!currencies.empty()){
                std::vector<std::string> fetch;
                try{fetch=QualifyCurrencyIcons(currencies);}catch(...){}
                {std::lock_guard<std::mutex> lock(s_mutex);
                    if(s_stopWorker)return;
                    for(const auto& key:currencies)
                        if(std::find(fetch.begin(),fetch.end(),key)==fetch.end())s_currencyPending.erase(key);
                    s_remoteCurrencies.insert(s_remoteCurrencies.end(),fetch.begin(),fetch.end());
                }
                s_queueCV.notify_all();continue;
            }
            try{
            const auto cache=AlterEgo::Storage::Paths(AlterEgo::GW2API::GetDataDirectory()).CacheDirectory();
            bool missingFile=false;
            if(req.localCheck){
                std::string rev;
                {std::lock_guard<std::mutex> lock(s_mutex);rev=LocalRevision(req.skinId);}
                auto local=AlterEgo::ArtworkIndex::FindPreview(cache,req.skinId,rev);
                if(local.empty()){
                    bool indexed=false;
                    {std::lock_guard<std::mutex> lock(s_mutex);const auto src=s_sources.find(req.skinId);
                        indexed=s_indexedFiles.HasPreview(req.skinId,rev)||(src!=s_sources.end()&&src->second.revision==rev);}
                    if(indexed)try{AlterEgo::ArtworkIndex::WithDb(ArtworkDbPath(),[&](auto& db){
                        AlterEgo::ArtworkIndex::ForgetPreviewFile(db,req.skinId,rev);
                    });std::lock_guard<std::mutex> lock(s_mutex);s_indexedFiles.previews[req.skinId].erase(rev);}catch(...){}
                    {
                        std::lock_guard<std::mutex> lock(s_mutex);
                        auto current=s_sources.find(req.skinId);
                        if(current!=s_sources.end()&&current->second.revision==rev)s_sources.erase(current);
                        auto fallback=s_localRevisions.find(req.skinId);
                        if(fallback!=s_localRevisions.end()&&fallback->second==rev)s_localRevisions.erase(fallback);
                        rev=LocalRevision(req.skinId);
                    }
                    local=AlterEgo::ArtworkIndex::FindPreview(cache,req.skinId,rev);
                    if(local.empty()&&!rev.empty()){
                        rev.clear();local=AlterEgo::ArtworkIndex::FindPreview(cache,req.skinId,rev);
                    }
                }
                if(local.empty()&&!s_stopWorker){
                    auto discovered=AlterEgo::ArtworkIndex::DiscoverVersions(cache,req.skinId,true,s_stopWorker);
                    if(!s_stopWorker){
                        try{AlterEgo::ArtworkIndex::WithDb(ArtworkDbPath(),[&](auto& db){
                            AlterEgo::Database::Transaction tx(db);
                            for(const auto& entry:discovered.candidates)
                                AlterEgo::ArtworkIndex::StorePreviewFile(db,req.skinId,entry.version);
                            tx.Commit();
                        });std::lock_guard<std::mutex> lock(s_mutex);
                            for(const auto& entry:discovered.candidates)s_indexedFiles.previews[req.skinId].insert(entry.version);
                        }catch(...){}
                        if(discovered.complete&&discovered.candidates.size()==1){
                            rev=discovered.candidates.front().version;local=discovered.candidates.front().path;
                        }
                    }
                }
                missingFile=local.empty();
                if(!missingFile&&!s_stopWorker){
                    bool qualifiedSource=false;
                    {
                        std::lock_guard<std::mutex> lock(s_mutex);
                        const auto source=s_sources.find(req.skinId);
                        qualifiedSource=source!=s_sources.end()&&source->second.revision==rev&&
                            !Artwork::Due(source->second,static_cast<int64_t>(std::time(nullptr)));
                    }
                    bool change=false;
                    {std::lock_guard<std::mutex> lock(s_mutex);change=!s_indexedFiles.HasPreview(req.skinId,rev)||
                        (qualifiedSource&&s_failedPersistent.count(req.skinId));}
                    if(change)try{AlterEgo::ArtworkIndex::WithDb(ArtworkDbPath(),[&](auto& db){
                        AlterEgo::ArtworkIndex::AdoptLocalPreview(db,req.skinId,rev,qualifiedSource);
                    });std::lock_guard<std::mutex> lock(s_mutex);s_indexedFiles.previews[req.skinId].insert(rev);}catch(...){}
                    std::lock_guard<std::mutex> lock(s_mutex);
                    if(!s_sources.count(req.skinId))s_localRevisions[req.skinId]=rev;
                    // Preserve remote verification cooldown for an unverified
                    // fallback, but never describe a usable file as missing.
                    if(qualifiedSource){s_failedPersistent.erase(req.skinId);s_failed.erase(req.skinId);}
                    s_imageErrors.erase(req.skinId);
                    if(!s_stopWorker&&(!s_imageCache.count(req.skinId)||s_textureRevision[req.skinId]!=rev)&&
                        !s_texturePending.count(req.skinId)&&std::none_of(s_readyQueue.begin(),s_readyQueue.end(),[&](const auto& ready){return ready.id==req.skinId&&ready.revision==rev;}))
                        s_readyQueue.push_back({req.skinId,rev,local.u8string()});
                }
            }
                req.missingLocal=missingFile;req.localCheck=false;
                {
                    std::lock_guard<std::mutex> lock(s_mutex);
                    if(s_stopWorker)return;
                    const auto now=static_cast<int64_t>(std::time(nullptr));
                    const auto source=s_sources.find(req.skinId);
                    const bool due=missingFile||source==s_sources.end()||Artwork::Due(source->second,now);
                    const auto f=s_failed.find(req.skinId);const auto p=s_failedPersistent.find(req.skinId);
                    const bool cooling=f!=s_failed.end()&&std::chrono::steady_clock::now()-f->second<std::chrono::seconds(RETRY_COOLDOWN_SEC);
                    const bool missing=p!=s_failedPersistent.end()&&AlterEgo::WikiFreshness::ArtworkRemaining(p->second,now,true)>0;
                    if((req.manual||(due&&!cooling&&!missing))&&AlterEgo::AutoRefreshPolicy::AllowRequest(req.manual,AlterEgo::AutoRefreshPolicy::Dataset::PublicCatalog))
                        s_remoteRequests.push_back(std::move(req));
                    else s_loading.erase(req.skinId);
                }
                s_queueCV.notify_all();
            }catch(...){std::lock_guard<std::mutex> lock(s_mutex);s_loading.erase(req.skinId);}
        }
    }

    void WikiImage::DownloadWorker(){
        while (!s_stopWorker) {
            QueuedRequest req{};
            std::vector<std::string> currencies;

            {
                std::unique_lock<std::mutex> lock(s_mutex);
                if(!AlterEgo::Background::WaitForQueue(s_queueCV,lock,
                    []{return s_stopWorker.load();},
                    []{return !s_remoteRequests.empty()||!s_remoteCurrencies.empty();}))return;

                // Prefer previews, then visible currency artwork, then metadata.
                auto next=std::find_if(s_remoteRequests.begin(),s_remoteRequests.end(),[](const auto& r){return !r.metadataOnly;});
                if(next==s_remoteRequests.end()&&!s_remoteCurrencies.empty()){
                    const auto count=std::min<size_t>(50,s_remoteCurrencies.size());
                    currencies.assign(s_remoteCurrencies.begin(),s_remoteCurrencies.begin()+count);
                    s_remoteCurrencies.erase(s_remoteCurrencies.begin(),s_remoteCurrencies.begin()+count);
                }else{
                    if(s_remoteRequests.empty())continue;
                    if(next==s_remoteRequests.end())next=s_remoteRequests.begin();
                    req=std::move(*next);s_remoteRequests.erase(next);
                }
            }

            if(!currencies.empty()){
                AlterEgo::ApiActivity::ReasonScope reason(AlterEgo::ApiActivity::Reason::Visible);
                try{FetchCurrencyIcons(currencies);}catch(...){}
                std::unique_lock<std::mutex> lock(s_mutex);
                if(s_stopWorker)return;
                for(const auto& key:currencies)s_currencyPending.erase(key);
                if(!AlterEgo::ArtworkScheduling::WaitRemote(s_queueCV,lock,AlterEgo::ArtworkScheduling::WikiDelay,[]{return s_stopWorker.load();}))return;
                continue;
            }

            if(req.metadataOnly&&!AlterEgo::AutoRefreshPolicy::AllowRequest(req.manual,AlterEgo::AutoRefreshPolicy::Dataset::PublicCatalog)){
                req.metadataClaim->Finish(AlterEgo::ApiActivity::ScopeOutcome::Cancelled);continue;
            }
            AlterEgo::ApiActivity::ReasonScope reason(req.manual?AlterEgo::ApiActivity::Reason::Manual:AlterEgo::ApiActivity::Reason::Visible);
            if(req.metadataOnly){
                try{RefreshMetadata(req.skinId,req.skinName,req.weightClass,req.metadataClaim);}catch(...){}
                req.metadataClaim.reset();
                {
                    std::unique_lock<std::mutex> delayLock(s_mutex);
                    if(!AlterEgo::ArtworkScheduling::WaitRemote(s_queueCV,delayLock,AlterEgo::ArtworkScheduling::WikiDelay,[]{return s_stopWorker.load();}))return;
                }
                continue;
            }
            try {
            const auto cache=AlterEgo::Storage::Paths(AlterEgo::GW2API::GetDataDirectory()).CacheDirectory();
            bool eligible=false;
            {
                std::lock_guard<std::mutex> lock(s_mutex);
                const auto now=static_cast<int64_t>(std::time(nullptr));
                const auto source=s_sources.find(req.skinId);
                const bool due=req.missingLocal||source==s_sources.end()||Artwork::Due(source->second,now);
                const auto failure=s_failed.find(req.skinId);const auto persistent=s_failedPersistent.find(req.skinId);
                const bool cooling=failure!=s_failed.end()&&std::chrono::steady_clock::now()-failure->second<std::chrono::seconds(RETRY_COOLDOWN_SEC);
                const bool missing=persistent!=s_failedPersistent.end()&&AlterEgo::WikiFreshness::ArtworkRemaining(persistent->second,now,true)>0;
                eligible=!s_stopWorker&&(req.manual||(due&&!cooling&&!missing));
            }
            if(!eligible||!AlterEgo::AutoRefreshPolicy::AllowRequest(req.manual,AlterEgo::AutoRefreshPolicy::Dataset::PublicCatalog)){
                std::lock_guard<std::mutex> lock(s_mutex);s_loading.erase(req.skinId);continue;
            }
            // Failed/empty discovery also consumes remote pacing. The guard
            // is destroyed on continue, exception or normal completion.
            AlterEgo::Background::CompletedAttempt paced([]{return s_stopWorker.load();},[]{
                std::unique_lock<std::mutex> lock(s_mutex);
                AlterEgo::ArtworkScheduling::WaitRemote(s_queueCV,lock,AlterEgo::ArtworkScheduling::WikiDelay,[]{return s_stopWorker.load();});
            });
            auto source=DiscoverPreview(req.skinId,req.skinName,req.weightClass);
            if(s_stopWorker)return;
            if(!source){RecordFailure(req.skinId,true,"No preview found on Wiki");continue;}
            Artwork::Source previous;
            {std::lock_guard<std::mutex> lock(s_mutex);auto it=s_sources.find(req.skinId);if(it!=s_sources.end())previous=it->second;}
            const auto path=GetCacheFilePath(req.skinId,source->revision);
            auto qualified=AlterEgo::ArtworkIndex::FindPreview(cache,req.skinId,source->revision);
            const bool unchanged=Artwork::SameRevision(previous,*source)&&!qualified.empty();
            if(qualified.empty()){
                if(!AlterEgo::ArtworkIndex::CanWriteWiki(cache,std::filesystem::u8path(path).filename().u8string())){
                    RecordFailure(req.skinId,false,"Wiki image download failed");continue;
                }
                const auto outcome=HttpClient::DownloadArtwork(source->url,path,[]{return s_stopWorker.load();});
                if(outcome==HttpClient::ArtworkOutcome::Neutral)throw AlterEgo::Background::Cancelled{};
                if(outcome!=HttpClient::ArtworkOutcome::Published){
                    RecordFailure(req.skinId,false,"Wiki image download failed");continue;
                }
                qualified=AlterEgo::ArtworkIndex::FindPreview(cache,req.skinId,source->revision);
                if(qualified.empty()){RecordFailure(req.skinId,false,"Cached preview could not be validated");continue;}
            }
            if(s_stopWorker)return;
            // The image is atomically written by the existing HTTP handler.
            // Commit its pointer only after successful download; previous
            // files/texture identities are retained, including on failure.
            bool saved=true;
            try{
                saved=AlterEgo::ArtworkIndex::WithDb(ArtworkDbPath(),[&](auto& db){
                    AlterEgo::ArtworkIndex::StorePreviewFile(db,req.skinId,source->revision);
                    return AlterEgo::Cache::Wiki::StorePreviewSource(db,req.skinId,*source);
                });
            }catch(...){
                // Index failure must not hide a locally qualified image.
                if(s_API)s_API->Log(LOGL_WARNING,"AlterEgo","Preview index unavailable; using qualified local file.");
            }
            if(!saved){
                RecordFailure(req.skinId,false,"Older preview source was rejected");continue;
            }
            bool persist=false;
            {
                std::lock_guard<std::mutex> lock(s_mutex);
                if(s_stopWorker)return;
                s_indexedFiles.previews[req.skinId].insert(source->revision);
                s_sources[req.skinId]=*source;s_localChecked[req.skinId]=std::chrono::steady_clock::now();
                s_loading.erase(req.skinId);s_failed.erase(req.skinId);s_imageErrors.erase(req.skinId);
                persist=s_failedPersistent.erase(req.skinId)>0;
                if(!unchanged||!s_imageCache.count(req.skinId)||s_textureRevision[req.skinId]!=source->revision){
                    const bool alreadyQueued=std::any_of(s_readyQueue.begin(),s_readyQueue.end(),[&](const auto& ready){return ready.id==req.skinId&&ready.revision==source->revision;});
                    if(!unchanged)s_texturePending.erase(req.skinId);
                    if(!alreadyQueued&&!s_texturePending.count(req.skinId))s_readyQueue.push_back({req.skinId,source->revision,qualified.u8string()});
                }
            }
            if(persist)PersistSkinFailure(req.skinId,0);

            } catch(const AlterEgo::Background::Cancelled&) {
                // Local admission rejection/cancellation must not change an
                // existing remote failure or establish a new cooldown.
                std::lock_guard<std::mutex> lock(s_mutex);s_loading.erase(req.skinId);
            } catch(const std::exception& e) {
                // Report bounded, fixed diagnostics (never raw remote data).
                const std::string what=e.what();
                const auto message=what.rfind("Wiki HTTP ",0)==0&&what.size()<=14?what:
                    what=="Wiki request timed out or failed"?what:"Wiki image lookup failed";
                try{RecordFailure(req.skinId,false,message);}catch(...){std::lock_guard<std::mutex> lock(s_mutex);s_loading.erase(req.skinId);}
            } catch (...) {
                try{RecordFailure(req.skinId,false,"Wiki image lookup failed");}catch(...){std::lock_guard<std::mutex> lock(s_mutex);s_loading.erase(req.skinId);}
            }
            // Remote discovery is paced by the scoped completion guard.
        }
    }

}
