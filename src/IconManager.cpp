#include "AutoRefreshPolicy.h"
#include "HttpClient.h"
#include "ExternalResourceSafety.h"
#include "BackgroundWorkers.h"
#include <ctime>
#include "IconManager.h"
#include "StoragePaths.h"
#include "ArtworkIndex.h"
#include "CachePathGuard.h"
#include "GW2API.h"

#include <windows.h>
#include <wincrypt.h>
#include <fstream>
#include <sstream>
#include <algorithm>

namespace AlterEgo {

AddonAPI_t* IconManager::s_API = nullptr;
std::unordered_map<std::string, Texture_t*> IconManager::s_IconCache;
std::unordered_map<std::string,std::chrono::steady_clock::time_point> IconManager::s_DiskCheckedMissing;
std::unordered_map<std::string, bool> IconManager::s_LoadingIcons;
std::unordered_map<std::string, std::chrono::steady_clock::time_point> IconManager::s_FailedIcons;
std::mutex IconManager::s_Mutex;
std::unordered_map<std::string,int64_t> IconManager::s_NetworkFailures;
std::unordered_map<uint32_t,std::string> IconManager::s_LatestKeys;
std::unordered_map<uint32_t,std::pair<std::string,std::string>> IconManager::s_KeyMemo;
std::vector<IconManager::QueuedRequest> IconManager::s_RequestQueue;
std::chrono::steady_clock::time_point IconManager::s_LastRequestTime = std::chrono::steady_clock::now();
std::string IconManager::s_IconsDir;
std::thread IconManager::s_DownloadThread;
std::condition_variable IconManager::s_QueueCV;
std::atomic<bool> IconManager::s_StopWorker{true};
std::vector<std::pair<std::string,std::string>> IconManager::s_ReadyQueue;


static HMODULE GetEmbeddedResourceModule() {
    HMODULE module = nullptr;
    GetModuleHandleExA(
        GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
        GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        (LPCSTR)&GetEmbeddedResourceModule, &module);
    return module;
}

// Actual linked resources, not an assumed range of IDs, determine whether
// a network fallback is forbidden. This is independent of texture readiness.
static HRSRC EmbeddedResource(uint32_t id) {
    const auto module=GetEmbeddedResourceModule();
    if(!module)return nullptr;
    const std::string name="AE_"+std::to_string(id);
    return FindResourceA(module,name.c_str(),RT_RCDATA);
}

// Fixed UI graphics are compiled into RCDATA by generate_embedded_icons.py.
// Reading them never needs profession metadata or an HTTP request.
static Texture_t* LoadEmbeddedIcon(AddonAPI_t* api, uint32_t id,
                                   const std::string& identifier) {
    HMODULE module = GetEmbeddedResourceModule();
    if (!module || !api || !api->Textures_GetOrCreateFromMemory) return nullptr;
    HRSRC resource = EmbeddedResource(id);
    if (!resource) return nullptr;
    HGLOBAL handle = LoadResource(module, resource);
    if (!handle) return nullptr;
    const DWORD len = SizeofResource(module, resource);
    const void* bytes = LockResource(handle);
    if (!bytes || !len) return nullptr;
    try {
        return api->Textures_GetOrCreateFromMemory(
            identifier.c_str(), const_cast<void*>(bytes), static_cast<uint64_t>(len));
    } catch (...) {
        return nullptr;
    }
}

void IconManager::Initialize(AddonAPI_t* api) {
    s_API = api;
    try {
        // Resolve the directory before either render or download can use it.
        GetIconsDir();
        LoadArtworkState();
        s_StopWorker = false;
        s_DownloadThread = std::thread(DownloadWorker);
    } catch (...) {
        RequestStop();
        if(api)api->Log(LOGL_WARNING,"AlterEgo","Could not start icon download worker.");
    }
}

void IconManager::RequestStop() {
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        s_StopWorker = true;
    }
    s_QueueCV.notify_all();
}

void IconManager::Shutdown() {
    RequestStop();
    if (s_DownloadThread.joinable()) {
        s_DownloadThread.join();
    }

    std::lock_guard<std::mutex> lock(s_Mutex);
    s_IconCache.clear();
    s_DiskCheckedMissing.clear();
    s_LoadingIcons.clear();
    s_ReadyQueue.clear();
    s_RequestQueue.clear();
    s_FailedIcons.clear();
    s_NetworkFailures.clear();
    s_LatestKeys.clear();
    s_KeyMemo.clear();
    s_API=nullptr;
}

std::string IconManager::GetIconsDir() {
    if (!s_IconsDir.empty()) return s_IconsDir;

    // Always resolve beside this DLL, not beside the GW2 process executable.
    // This is also where character data and other AlterEgo caches are stored.
    std::string addonDir = GW2API::GetDataDirectory();
    CreateDirectoryA(addonDir.c_str(), NULL);
    const auto directory=AlterEgo::Storage::Paths(addonDir).Textures();
    std::error_code ec;
    std::filesystem::create_directories(directory,ec);
    s_IconsDir=directory.u8string();
    return s_IconsDir;
}

std::string IconManager::GetIconFilePath(const std::string& key) {
    return GetIconsDir()+"\\"+key+".png";
}
// SHA-256 of the exact validated URL. Existing Windows CryptoAPI/advapi32
// supplies the digest; no network or host texture call under the state lock.
static std::string ArtworkDigest(const std::string& url){
    HCRYPTPROV provider=0;HCRYPTHASH hash=0;
    if(!CryptAcquireContextA(&provider,nullptr,nullptr,PROV_RSA_AES,CRYPT_VERIFYCONTEXT))return {};
    BYTE bytes[32]={};DWORD count=sizeof(bytes);
    const bool ok=CryptCreateHash(provider,CALG_SHA_256,0,0,&hash)&&
        CryptHashData(hash,reinterpret_cast<const BYTE*>(url.data()),static_cast<DWORD>(url.size()),0)&&
        CryptGetHashParam(hash,HP_HASHVAL,bytes,&count,0)&&count==sizeof(bytes);
    if(hash)CryptDestroyHash(hash);
    CryptReleaseContext(provider,0);
    if(!ok)return {};
    static constexpr char hex[]="0123456789abcdef";
    std::string out;out.reserve(64);
    for(auto byte:bytes){out.push_back(hex[byte>>4]);out.push_back(hex[byte&15]);}
    return out;
}
std::string IconManager::ResolveKey(uint32_t id,const std::string& url){
    if(!id)return {};
    // The memo contains only non-embedded IDs. Avoid repeatedly probing the
    // DLL resource table and hashing the same URL on every visible frame.
    if(!url.empty()){
        std::lock_guard<std::mutex> lock(s_Mutex);
        const auto it=s_KeyMemo.find(id);
        if(it!=s_KeyMemo.end()&&it->second.first==url)return it->second.second;
    }
    if(EmbeddedResource(id))return std::to_string(id);
    if(url.empty()){
        std::lock_guard<std::mutex> lock(s_Mutex);
        const auto it=s_LatestKeys.find(id);
        return ArtworkRequest::OfflineKey(id,it==s_LatestKeys.end()?std::string{}:it->second);
    }
    if(!ExternalResource::ArtworkUrl(url))return {};
    auto key=ArtworkRequest::VersionKey(id,ArtworkDigest(url));
    if(!key.empty()){
        std::lock_guard<std::mutex> lock(s_Mutex);
        s_KeyMemo[id]={url,key};
    }
    return key;
}
// Version-qualified negative entries and last successful offline pointers.
// Legacy ID-only failures cannot suppress an exact new source URL.
void IconManager::LoadArtworkState(){
    const Storage::Paths paths(GW2API::GetDataDirectory());
    const auto now=static_cast<int64_t>(std::time(nullptr));
    try{
        const bool adopted=ArtworkIndex::ImportLegacyIcons(paths.CacheDirectory(),paths.ArtworkCache(),now);
        auto index=ArtworkIndex::WithDb(paths.ArtworkCache(),[&](auto& db){return ArtworkIndex::ReadIcons(db,now);});
        {
            std::lock_guard<std::mutex> lock(s_Mutex);
            s_NetworkFailures=std::move(index.failures);s_LatestKeys=std::move(index.latest);
        }
        if(adopted){
            const auto base=std::filesystem::canonical(paths.base);
            const auto relative=std::filesystem::path("cache")/"textures"/"artwork_state.txt";
            Storage::CheckMaintenancePath(base,relative);
            std::error_code ec;std::filesystem::remove(base/relative,ec);
        }
        if(adopted)return;
    }catch(...){}
    // An unavailable index must not hide valid offline files. Retain the
    // legacy source on failure; never rewrite or remove it in this fallback.
    try{
        const auto base=std::filesystem::canonical(paths.base);
        const auto relative=std::filesystem::path("cache")/"textures"/"artwork_state.txt";
        Storage::CheckMaintenancePath(base,relative);
        std::string bytes;
        if(!ExternalResource::ReadBoundedFile(base/relative,bytes,32u*1024u*1024u))return;
        std::istringstream file(bytes);std::string line;
        std::lock_guard<std::mutex> lock(s_Mutex);
        while(std::getline(file,line)){
            if(line.size()>150)continue;
            std::istringstream in(line);char kind=0;std::string key,extra;int64_t value=0;
            if(!(in>>kind>>key>>value)||(in>>extra))continue;
            const auto owner=ArtworkRequest::VersionOwner(key);if(!owner)continue;
            if(kind=='L'&&value==owner)s_LatestKeys.emplace(owner,key);
            else if(kind=='F'&&value>0&&value<=now&&now-value<NETWORK_RETRY_SECONDS)s_NetworkFailures.emplace(key,value);
        }
    }catch(...){}
}

IconManager::DownloadResult IconManager::DownloadToFile(const std::string& url,const std::string& filePath) {
    if(s_StopWorker||Background::Workers().Stopping())return DownloadResult::Cancelled;
    if(!ExternalResource::ArtworkUrl(url))return DownloadResult::LocalFailure;
    auto response=Skinventory::HttpClient::GetEx(url);
    if(s_StopWorker||Background::Workers().Stopping())return DownloadResult::Cancelled;
    if(response.status_code<200||response.status_code>=300||response.body.empty()||
       response.body.size()>ExternalResource::ArtworkBytes||!ExternalResource::ImageContainer(response.body))
        return DownloadResult::RemoteFailure;
    const auto& buffer=response.body;
    std::string actualPath=filePath;
    if(static_cast<unsigned char>(buffer[0])==0xff)
        actualPath=actualPath.substr(0,actualPath.size()-4)+".jpg";
    const auto temporary=actualPath+".part";
    try{
        const Storage::Paths paths(GW2API::GetDataDirectory());
        const auto base=std::filesystem::canonical(paths.base);
        const auto relative=std::filesystem::path("cache")/"textures"/std::filesystem::u8path(actualPath).filename();
        Storage::CheckMaintenancePath(base,relative);
        auto staged=relative;staged+=".part";Storage::CheckMaintenancePath(base,staged);
        std::ofstream file(temporary,std::ios::binary|std::ios::trunc);
        if(!file)return DownloadResult::LocalFailure;
        file.write(buffer.data(),static_cast<std::streamsize>(buffer.size()));file.close();
        if(s_StopWorker||Background::Workers().Stopping()){
            DeleteFileA(temporary.c_str());return DownloadResult::Cancelled;
        }
        if(!file.good()||!MoveFileExA(temporary.c_str(),actualPath.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){
            DeleteFileA(temporary.c_str());return DownloadResult::LocalFailure;
        }
        return DownloadResult::Success;
    }catch(...){return DownloadResult::LocalFailure;}
}

bool IconManager::LoadIconFromDisk(const std::string& key,const std::string& path) {
    // The worker has already qualified the file. Only Nexus texture creation
    // happens on this thread; a delayed or failed host result is not an HTTP failure.
    if(!s_API||key.empty()||path.empty())return false;
    const std::string identifier="AE_ICON_"+key;
    try{
        Texture_t* tex=s_API->Textures_GetOrCreateFromFile(identifier.c_str(),path.c_str());
        if(tex&&tex->Resource){
            std::lock_guard<std::mutex> lock(s_Mutex);
            s_IconCache[key]=tex;s_LoadingIcons.erase(key);s_FailedIcons.erase(key);
            return true;
        }
    }catch(...){}
    return false;
}
void IconManager::Tick(){
    if(!s_API)return;
    std::vector<std::pair<std::string,std::string>> ready;
    {std::lock_guard<std::mutex> lock(s_Mutex);ready.swap(s_ReadyQueue);}
    for(const auto& [key,path]:ready){
        try{if(LoadIconFromDisk(key,path))continue;}catch(...){}
        std::lock_guard<std::mutex> lock(s_Mutex);
        s_LoadingIcons.erase(key);s_FailedIcons[key]=std::chrono::steady_clock::now();
        s_DiskCheckedMissing[key]=std::chrono::steady_clock::now();
    }
}
Texture_t* IconManager::GetByKey(const std::string& key,uint32_t embeddedId){
    if(!s_API||key.empty())return nullptr;
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        auto it=s_IconCache.find(key);
        if(it!=s_IconCache.end()){
            if(it->second&&it->second->Resource)return it->second;
            s_IconCache.erase(it);
        }
    }
    const std::string identifier="AE_ICON_"+key;
    Texture_t* tex=nullptr;
    try{tex=s_API->Textures_Get(identifier.c_str());}catch(...){return nullptr;}
    if(tex&&tex->Resource){
        std::lock_guard<std::mutex> lock(s_Mutex);
        s_IconCache[key]=tex;s_LoadingIcons.erase(key);s_FailedIcons.erase(key);
        return tex;
    }
    if(embeddedId&&key==std::to_string(embeddedId)&&EmbeddedResource(embeddedId)){
        if(auto* embedded=LoadEmbeddedIcon(s_API,embeddedId,identifier);embedded&&embedded->Resource){
            std::lock_guard<std::mutex> lock(s_Mutex);
            s_IconCache[key]=embedded;s_LoadingIcons.erase(key);s_FailedIcons.erase(key);
            return embedded;
        }
        return nullptr; // linked resource wins even while Nexus is publishing
    }
    return nullptr;
}
Texture_t* IconManager::GetIcon(uint32_t id){
    const auto key=ResolveKey(id,{});
    auto* texture=GetByKey(key,id);
    if(!texture)RequestKey(id,key,{},false);
    return texture;
}
Texture_t* IconManager::GetOrRequestIcon(uint32_t id,const std::string& iconUrl,bool priority){
    // A stopped or unavailable download worker must not hide already cached
    // artwork or linked resources. RequestKey alone gates new downloads.
    if(!s_API)return nullptr;
    if(iconUrl.empty())return GetIcon(id);
    const auto key=ResolveKey(id,iconUrl);
    return ArtworkRequest::Resolve(id,iconUrl,priority,
        [&](uint32_t,const std::string&){return GetByKey(key,id);},
        [&](uint32_t requested,const std::string& url,bool urgent){RequestKey(requested,key,url,urgent);});
}
void IconManager::RequestIcon(uint32_t id,const std::string& iconUrl,bool priority){
    (void)GetOrRequestIcon(id,iconUrl,priority);
}
void IconManager::RequestKey(uint32_t id,const std::string& key,const std::string& url,bool priority){
    if(!s_API||s_StopWorker||!id||key.empty())return;
    const bool versioned=ArtworkRequest::VersionOwner(key)==id;
    if(!versioned&&(key!=std::to_string(id)||EmbeddedResource(id)))return;
    const bool canNetwork=versioned&&!url.empty()&&AutoRefreshPolicy::Enabled(AutoRefreshPolicy::Dataset::PublicCatalog);
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        if(s_StopWorker||s_IconCache.count(key))return;
        if(s_LoadingIcons.count(key)){
            for(auto it=s_RequestQueue.begin();it!=s_RequestQueue.end();++it)
                if(it->key==key){
                    if(!url.empty()){it->offline=false;if(it->iconUrl.empty()&&canNetwork)it->iconUrl=url;}
                    if(priority)std::rotate(s_RequestQueue.begin(),it,it+1);
                    break;
                }
            return;
        }
        const auto now=static_cast<int64_t>(std::time(nullptr));
        const auto steady=std::chrono::steady_clock::now();
        const auto network=s_NetworkFailures.find(key);
        const bool remoteCooling=network!=s_NetworkFailures.end()&&now>=network->second&&now-network->second<NETWORK_RETRY_SECONDS;
        const auto fail=s_FailedIcons.find(key);
        const bool hostCooling=fail!=s_FailedIcons.end()&&steady-fail->second<std::chrono::seconds(RETRY_COOLDOWN_SEC);
        const auto local=s_DiskCheckedMissing.find(key);
        const bool localCooling=local!=s_DiskCheckedMissing.end()&&!ArtworkIndex::LocalProbeDue(steady,local->second,std::chrono::seconds(RETRY_COOLDOWN_SEC));
        if(hostCooling||(localCooling&&(!canNetwork||remoteCooling)))return;
        try{
            s_LoadingIcons[key]=true;
            QueuedRequest req{id,key,canNetwork?url:std::string{},url.empty()};
            if(priority)s_RequestQueue.insert(s_RequestQueue.begin(),std::move(req));
            else s_RequestQueue.push_back(std::move(req));
        }catch(...){s_LoadingIcons.erase(key);return;}
    }
    s_QueueCV.notify_one();
}
void IconManager::ProcessRequestQueue(){
    QueuedRequest request{};
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        if(s_RequestQueue.empty())return;
        request=std::move(s_RequestQueue.front());s_RequestQueue.erase(s_RequestQueue.begin());
    }
    const auto& key=request.key;
    const Storage::Paths paths(GW2API::GetDataDirectory());
    const bool versioned=ArtworkRequest::VersionOwner(key)==request.id;
    const auto publish=[&](const std::filesystem::path& file){
        bool promote=false;
        {
            std::lock_guard<std::mutex> lock(s_Mutex);
            const auto current=s_KeyMemo.find(request.id);
            promote=current!=s_KeyMemo.end()&&current->second.second==key;
            if(versioned&&promote)s_LatestKeys[request.id]=key;
            s_NetworkFailures.erase(key);s_DiskCheckedMissing.erase(key);s_FailedIcons.erase(key);
            if(!s_StopWorker)s_ReadyQueue.emplace_back(key,file.u8string());else s_LoadingIcons.erase(key);
        }
        if(versioned)try{
            ArtworkIndex::WithDb(paths.ArtworkCache(),[&](auto& db){
                ArtworkIndex::StoreIcon(db,key,file.extension().u8string(),promote);
            });
        }catch(...){}
    };
    auto local=ArtworkIndex::FindIcon(paths.CacheDirectory(),key);
    if(!local.empty()){publish(local);return;}
    if(versioned){
        try{ArtworkIndex::WithDb(paths.ArtworkCache(),[&](auto& db){ArtworkIndex::ForgetIcon(db,key);});}catch(...){}
        std::lock_guard<std::mutex> lock(s_Mutex);
        auto it=s_LatestKeys.find(request.id);
        if(it!=s_LatestKeys.end()&&it->second==key)s_LatestKeys.erase(it);
    }
    if(request.offline&&!s_StopWorker){
        // A stale pointer may disappear, or files may have been copied after
        // reconstruction. Never substitute a different version for a known URL.
        auto discovered=ArtworkIndex::DiscoverVersions(paths.CacheDirectory(),request.id,false,s_StopWorker);
        if(!s_StopWorker){
            const bool unique=discovered.complete&&discovered.candidates.size()==1;
            for(const auto& candidate:discovered.candidates)try{
                ArtworkIndex::WithDb(paths.ArtworkCache(),[&](auto& db){
                    ArtworkIndex::StoreIcon(db,candidate.version,candidate.path.extension().u8string(),unique);
                });
            }catch(...){}
            std::lock_guard<std::mutex> lock(s_Mutex);
            for(const auto& candidate:discovered.candidates)s_NetworkFailures.erase(candidate.version);
            if(unique){
                const auto& candidate=discovered.candidates.front();
                s_LatestKeys[request.id]=candidate.version;
                s_DiskCheckedMissing.erase(candidate.version);
                s_FailedIcons.erase(candidate.version);
                s_ReadyQueue.emplace_back(candidate.version,candidate.path.u8string());
                s_LoadingIcons[candidate.version]=true;
                if(candidate.version!=key)s_LoadingIcons.erase(key);
                return;
            }
        }
    }
    bool networkAllowed=false;
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        s_DiskCheckedMissing[key]=std::chrono::steady_clock::now();
        const auto now=static_cast<int64_t>(std::time(nullptr));
        auto failure=s_NetworkFailures.find(key);
        if(failure!=s_NetworkFailures.end()&&(now<failure->second||now-failure->second>=NETWORK_RETRY_SECONDS))
            failure=s_NetworkFailures.erase(failure);
        networkAllowed=versioned&&!request.iconUrl.empty()&&failure==s_NetworkFailures.end()&&!s_StopWorker;
    }
    if(!networkAllowed||!AutoRefreshPolicy::Enabled(AutoRefreshPolicy::Dataset::PublicCatalog)){
        std::lock_guard<std::mutex> lock(s_Mutex);s_LoadingIcons.erase(key);return;
    }
    try{ArtworkIndex::WithDb(paths.ArtworkCache(),[&](auto& db){ArtworkIndex::ClearIconFailure(db,key);});}catch(...){}
    auto result=DownloadResult::LocalFailure;
    try{result=DownloadToFile(request.iconUrl,GetIconFilePath(key));}catch(...){}
    if(result==DownloadResult::Success){
        local=ArtworkIndex::FindIcon(paths.CacheDirectory(),key);
        if(!local.empty()){publish(local);return;}
        result=DownloadResult::LocalFailure;
    }
    int64_t stamp=0;
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        s_LoadingIcons.erase(key);
        if(!s_StopWorker&&!Background::Workers().Stopping()&&AutoRefreshPolicy::Enabled(AutoRefreshPolicy::Dataset::PublicCatalog)){
            if(result==DownloadResult::RemoteFailure){stamp=static_cast<int64_t>(std::time(nullptr));s_NetworkFailures[key]=stamp;}
            else if(result==DownloadResult::LocalFailure)s_FailedIcons[key]=std::chrono::steady_clock::now();
        }
    }
    if(stamp)try{ArtworkIndex::WithDb(paths.ArtworkCache(),[&](auto& db){ArtworkIndex::RecordIconFailure(db,key,stamp);});}catch(...){}
}

void IconManager::DownloadWorker() {
    try{
        const Storage::Paths paths(GW2API::GetDataDirectory());
        if(ArtworkIndex::WithDb(paths.ArtworkCache(),ArtworkIndex::ReconstructionNeeded)){
            ArtworkIndex::ReconstructIcons(paths.CacheDirectory(),paths.ArtworkCache(),s_StopWorker);
            if(!s_StopWorker){
                auto projection=ArtworkIndex::WithDb(paths.ArtworkCache(),[](auto& db){
                    return ArtworkIndex::ReadIcons(db,static_cast<int64_t>(std::time(nullptr)));
                });
                std::lock_guard<std::mutex> lock(s_Mutex);
                s_LatestKeys=std::move(projection.latest);s_NetworkFailures=std::move(projection.failures);
            }
        }
    }catch(...){}
    while (!s_StopWorker) {
        {
            std::unique_lock<std::mutex> lock(s_Mutex);
            if(!Background::WaitForQueue(s_QueueCV,lock,
                []{return s_StopWorker.load();},[]{return !s_RequestQueue.empty();}))return;
        }

        try {
            ProcessRequestQueue();
        } catch (...) {}

        std::unique_lock<std::mutex> delayLock(s_Mutex);
        if(s_QueueCV.wait_for(delayLock,std::chrono::milliseconds(REQUEST_DELAY_MS),[]{return s_StopWorker.load();}))return;
    }
}

bool IconManager::IsIconLoaded(uint32_t id){
    const auto key=ResolveKey(id,{});
    if(key.empty())return false;
    std::lock_guard<std::mutex> lock(s_Mutex);
    if(s_IconCache.count(key)||s_LoadingIcons.count(key))return true;
    auto fail=s_FailedIcons.find(key);
    return fail!=s_FailedIcons.end()&&std::chrono::steady_clock::now()-fail->second<std::chrono::seconds(RETRY_COOLDOWN_SEC);
}

} // namespace AlterEgo
