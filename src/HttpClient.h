#pragma once

#include <string>
#include <cstddef>
#include <vector>
#include <functional>

namespace Skinventory {

    // ArenaNet classifies pre-send exits explicitly. Other transports may
    // leave the disposition unspecified and continue using attempted.
    enum class HttpDisposition { Unspecified, Deferred, Cancelled, SetupFailure, Attempted };
    inline bool NeutralHttpDisposition(HttpDisposition disposition) noexcept {
        return disposition==HttpDisposition::Deferred||disposition==HttpDisposition::Cancelled;
    }
    struct HttpResponse {
        int status_code = 0;
        std::string body;
        // GET transport entered the actual network operation; local admission rejection is not an attempt.
        bool attempted=false;
        HttpDisposition disposition=HttpDisposition::Unspecified;
        bool timedOut=false;
        // Positive connectivity evidence only; rejected redirects, TLS or
        // incomplete/oversized bodies do not qualify for offline Live use.
        bool networkUnavailable=false;
        bool Neutral() const noexcept {return NeutralHttpDisposition(disposition);}
        // A completed transport attempt excludes neutral admission and
        // cancellation; use HasFailureEvidence for unsuccessful qualification.
        bool CompletedTransportAttempt() const noexcept {return attempted&&!Neutral();}
        bool HasFailureEvidence() const noexcept {return CompletedTransportAttempt()||disposition==HttpDisposition::SetupFailure;}
        // Called at transport entry, not queue admission or local setup.
        void MarkTransportEntry() noexcept {attempted=true;disposition=HttpDisposition::Attempted;}
        // Recheck every hop, but reserve logical-request accounting only once.
        template<class Ready,class Enter>
        bool TryTransportEntry(Ready ready,Enter enter) {
            if(!ready())return false;
            if(!attempted){enter();MarkTransportEntry();}
            return true;
        }
        // A terminal cancellation is neutral for qualification, even when
        // a network operation was entered. Do not expose a partial body.
        HttpResponse CancelledResult() const {return {0,{},attempted,HttpDisposition::Cancelled,false};}
        void AccumulateAttempt(bool& prior) const noexcept {prior=prior||attempted;}
        // Retrieval cooldown evidence excludes neutral transport cancellation;
        // preserve any earlier completed attempt across subsequent neutral work.
        void AccumulateCompletedAttempt(bool& prior) const noexcept {prior=prior||CompletedTransportAttempt();}
        HttpResponse Incomplete() const {return {0,{},attempted,disposition,timedOut,networkUnavailable};}
    };

    class HttpClient {
    public:
        static std::size_t WikiWaiting();
        // Only after callback drainage and all transport workers have joined.
        static void ReleaseRuntimeAdmission();

        // Simple GET returning body only (empty on failure)
        static std::string Get(const std::string& url);

        // GET with full response (status code + body)
        static HttpResponse GetEx(const std::string& url);

        // Only the fixed Wiki origin; the owning worker supplies a synchronous
        // stop predicate covering its original visit and acquisition claim.
        using Cancellation = std::function<bool()>;
        static HttpResponse GetWikiEx(const std::string& url, const Cancellation& cancelled);
        // Dedicated fixed release asset policy; no credentials or arbitrary origins.
        static HttpResponse GetLiveAsset(const std::string& url,const Cancellation& cancelled);

        // GET with full response and custom headers (e.g. "X-App-Secret: value\r\n")
        static HttpResponse GetEx(const std::string& url, const std::string& headers);

        // POST with JSON body, custom headers, full response
        static HttpResponse PostJson(const std::string& url, const std::string& jsonBody, const std::string& headers);

        // Artwork workers supply their own stop predicate; render artwork may
        // choose its file extension and qualify its destination independently.
        static HttpResponse GetArtworkEx(const std::string& url,const Cancellation& cancelled);
        enum class ArtworkOutcome { Published, RemoteFailure, LocalFailure, Neutral };
        static ArtworkOutcome DownloadArtwork(const std::string& url,const std::string& filePath,
                                              const Cancellation& cancelled);
        // Legacy bool interface retains the existing remoteFailure contract.
        static bool DownloadToFile(const std::string& url, const std::string& filePath, bool* remoteFailure=nullptr);
    };

}
