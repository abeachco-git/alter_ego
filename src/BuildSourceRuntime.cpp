#include "BuildSourceRuntime.h"
#include "BackgroundWorkers.h"
#include "HttpClient.h"
#include "MetaBattleImport.h"
#include "SnowCrowsImport.h"
#include <mutex>
#include <utility>

namespace AlterEgo::BuildSourceRuntime {
static bool g_BuildSourceBusy = false; // Main thread only
static bool g_BuildSourceImportBusy=false; // drain retired import results even with the main window hidden
static std::mutex g_BuildSourceResultMutex;
static Result g_BuildSourceResult;

bool Busy(){return g_BuildSourceBusy;}
bool ImportBusy(){return g_BuildSourceImportBusy;}
std::string NormalizeUrl(const std::string& url){
    auto normalized=SnowCrows::NormalizeUrl(url);
    if(normalized.empty())normalized=MetaBattle::NormalizeUrl(url);
    return normalized;
}
void Start(const std::string& url,const std::string& refreshId,uint64_t revision){
    if(g_BuildSourceBusy)return;
    g_BuildSourceBusy=true;g_BuildSourceImportBusy=refreshId.empty();
    const auto normalized=NormalizeUrl(url);
    AlterEgo::Background::Workers().Launch([normalized, refreshId,revision]() {
        Result result;
        result.refresh = !refreshId.empty();
        result.targetId = refreshId;result.revision=revision;
        if (normalized.empty()) {
            result.error = "Unsupported build URL. Use Snow Crows or MetaBattle.";
        } else {
            const bool metaBattle = normalized.find("https://metabattle.com/") == 0;
            const char* source = metaBattle ? "MetaBattle" : "Snow Crows";
            const auto response = Skinventory::HttpClient::GetEx(normalized,
                "User-Agent: Mozilla/5.0 (compatible; AlterEgo/1.0)\r\n"
                "Accept: text/html\r\n");
            if (response.status_code != 200) {
                result.error = std::string(source) + " download failed (HTTP " +
                    std::to_string(response.status_code) + ").";
            } else {
                // All providers produce one common, validated Page structure.
                // Never write an incomplete result to the build library.
                const bool parsed = metaBattle
                    ? AlterEgo::MetaBattle::Parse(normalized, response.body, result.page, result.error)
                    : AlterEgo::SnowCrows::Parse(normalized, response.body, result.page, result.error);
                (void)parsed; // parser provides the actionable error on failure
            }
        }
        result.ready = true;
        std::lock_guard<std::mutex> lock(g_BuildSourceResultMutex);
        g_BuildSourceResult = std::move(result);
    }, [refreshId,revision] { Result result; result.revision=revision; result.refresh = !refreshId.empty(); result.targetId = refreshId; result.error = "Build download interrupted."; result.ready = true; std::lock_guard<std::mutex> lock(g_BuildSourceResultMutex); g_BuildSourceResult = std::move(result); });
}


std::optional<Result> Take(){
    Result received;
    {
        std::lock_guard<std::mutex> lock(g_BuildSourceResultMutex);
        if(!g_BuildSourceResult.ready)return std::nullopt;
        received=std::move(g_BuildSourceResult);
        g_BuildSourceResult={};
    }
    g_BuildSourceBusy=false;g_BuildSourceImportBusy=false;
    return received;
}
}
