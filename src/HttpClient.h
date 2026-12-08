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
        bool Neutral() const noexcept {return NeutralHttpDisposition(disposition);}
        // A completed transport attempt excludes neutral admission and
        // cancellation; use HasFailureEvidence for unsuccessful qualification.
        bool CompletedTransportAttempt() const noexcept {return attempted&&!Neutral();}
        bool HasFailureEvidence() const noexcept {return CompletedTransportAttempt()||disposition==HttpDisposition::SetupFailure;}
        // Called at transport entry, not queue admission or local setup.
        void MarkTransportEntry() noexcept {attempted=true;disposition=HttpDisposition::Attempted;}
        void AccumulateAttempt(bool& prior) const noexcept {prior=prior||attempted;}
        HttpResponse Incomplete() const {return {0,{},attempted,disposition,timedOut};}
    };

    class HttpClient {
    public:
        static std::size_t WikiWaiting();

        // Simple GET returning body only (empty on failure)
        static std::string Get(const std::string& url);

        // GET with full response (status code + body)
        static HttpResponse GetEx(const std::string& url);

        // Only the fixed Wiki origin; the owning worker supplies a synchronous
        // stop predicate covering its original visit and acquisition claim.
        using Cancellation = std::function<bool()>;
        static HttpResponse GetWikiEx(const std::string& url, const Cancellation& cancelled);

        // GET with full response and custom headers (e.g. "X-App-Secret: value\r\n")
        static HttpResponse GetEx(const std::string& url, const std::string& headers);

        // POST with JSON body, custom headers, full response
        static HttpResponse PostJson(const std::string& url, const std::string& jsonBody, const std::string& headers);

        // Download a URL to a file on disk. Returns true on success.
        static bool DownloadToFile(const std::string& url, const std::string& filePath, bool* remoteFailure=nullptr);
    };

}
