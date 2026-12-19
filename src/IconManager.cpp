#include "AutoRefreshPolicy.h"
#include "HttpClient.h"
#include "ExternalResourceSafety.h"
#include "BackgroundWorkers.h"
#include <ctime>
#include "IconManager.h"
#include "StoragePaths.h"
#include "ArtworkIndex.h"
#include "ArtworkScheduling.h"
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
AlterEgo::Runtime::Slot<IconManager::WorkerResources> IconManager::s_workerResources;
ArtworkIndex::Icons IconManager::s_Index;
std::unordered_map<std::string,std::chrono::steady_clock::time_point> IconManager::s_TexturePending;
std::unordered_map<uint32_t,std::pair<std::string,std::string>> IconManager::s_KeyMemo;
std::vector<IconManager::QueuedRequest> IconManager::s_RequestQueue,IconManager::s_RemoteQueue;
uint64_t IconManager::s_AdmissionOrder=0;
unsigned IconManager::s_LocalUrgent=0,IconManager::s_RemoteUrgent=0;
std::string IconManager::s_IconsDir;
std::atomic<bool> IconManager::s_StopWorker{true};
ArtworkScheduling::ReadyQueue<std::pair<std::string,std::string>> IconManager::s_ReadyQueue;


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
        auto& resources=s_workerResources.Get();
        resources.local = std::thread(LocalWorker);
        resources.remote = std::thread(DownloadWorker);
    } catch (...) {
        RequestStop();
        if(api)api->Log(LOGL_WARNING,"AlterEgo","Could not start icon download worker.");
    }
}

void IconManager::RequestStop() {
    {
        std::lock_guard<std::mutex> lock(s_workerResources.Get().queueMutex);
        s_StopWorker = true;
    }
    s_workerResources.Get().ready.notify_all();
}

void IconManager::Shutdown() {
    RequestStop();
    if(s_workerResources.Get().local.joinable())s_workerResources.Get().local.join();
    if (s_workerResources.Get().remote.joinable()) {
        s_workerResources.Get().remote.join();
    }

    {
        std::lock_guard<std::mutex> lock(s_workerResources.Get().queueMutex);
        s_IconCache.clear();
        s_DiskCheckedMissing.clear();
        s_LoadingIcons.clear();
        s_ReadyQueue.clear();
        s_RequestQueue.clear();s_RemoteQueue.clear();s_TexturePending.clear();
        s_AdmissionOrder=0;s_LocalUrgent=s_RemoteUrgent=0;
        s_FailedIcons.clear();
        s_Index={};
        s_KeyMemo.clear();
        s_API=nullptr;
    }
    s_workerResources.Release();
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
        std::lock_guard<std::mutex> lock(s_workerResources.Get().queueMutex);
        const auto it=s_KeyMemo.find(id);
        if(it!=s_KeyMemo.end()&&it->second.first==url)return it->second.second;
    }
    if(EmbeddedResource(id))return std::to_string(id);
    if(url.empty()){
        std::lock_guard<std::mutex> lock(s_workerResources.Get().queueMutex);
        const auto it=s_Index.latest.find(id);
        return ArtworkRequest::OfflineKey(id,it==s_Index.latest.end()?std::string{}:it->second);
    }
    if(!ExternalResource::ArtworkUrl(url))return {};
    auto key=ArtworkRequest::VersionKey(id,ArtworkDigest(url));
    if(!key.empty()){
        std::lock_guard<std::mutex> lock(s_workerResources.Get().queueMutex);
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
            std::lock_guard<std::mutex> lock(s_workerResources.Get().queueMutex);
            s_Index=std::move(index);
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
        std::lock_guard<std::mutex> lock(s_workerResources.Get().queueMutex);
        while(std::getline(file,line)){
            if(line.size()>150)continue;
            std::istringstream in(line);char kind=0;std::string key,extra;int64_t value=0;
            if(!(in>>kind>>key>>value)||(in>>extra))continue;
            const auto owner=ArtworkRequest::VersionOwner(key);if(!owner)continue;
            if(kind=='L'&&value==owner)s_Index.latest.emplace(owner,key);
            else if(kind=='F'&&value>0&&value<=now&&now-value<NETWORK_RETRY_SECONDS)s_Index.failures.emplace(key,value);
        }
    }catch(...){}
}

IconManager::DownloadResult IconManager::DownloadToFile(const std::string& url,const std::string& filePath) {
    const auto stopped=[]{return s_StopWorker.load()||Background::Workers().Stopping();};
    if(stopped())return DownloadResult::Cancelled;
    if(!ExternalResource::ArtworkUrl(url))return DownloadResult::LocalFailure;
    auto response=Skinventory::HttpClient::GetArtworkEx(url,stopped);
    if(stopped()||response.Neutral())return DownloadResult::Cancelled;
    if(!response.attempted)return DownloadResult::LocalFailure;
    if(!ExternalResource::ArtworkPayloadValid(response.status_code,response.body))
        return DownloadResult::RemoteFailure;
    const auto& buffer=response.body;
    std::string actualPath=filePath;
    if(static_cast<unsigned char>(buffer[0])==0xff)
        actualPath=actualPath.substr(0,actualPath.size()-4)+".jpg";
    try{
        const Storage::Paths paths(GW2API::GetDataDirectory());
        const auto base=std::filesystem::canonical(paths.base);
        const auto relative=std::filesystem::path("cache")/"textures"/std::filesystem::u8path(actualPath).filename();
        Storage::CheckMaintenancePath(base,relative);
        auto staged=relative;staged+=".part";Storage::CheckMaintenancePath(base,staged);
        if(ExternalResource::PublishQualifiedArtwork(buffer,actualPath,stopped,
            [](const std::string& from,const std::string& to){
                return MoveFileExA(from.c_str(),to.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=FALSE;
            },[](const std::string& path){DeleteFileA(path.c_str());}))return DownloadResult::Success;
        return stopped()?DownloadResult::Cancelled:DownloadResult::LocalFailure;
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
            std::lock_guard<std::mutex> lock(s_workerResources.Get().queueMutex);
            s_IconCache[key]=tex;s_LoadingIcons.erase(key);s_FailedIcons.erase(key);
            return true;
        }
        // Nexus can publish asynchronously. Do not turn pending into a
        // five-minute local failure, and do not issue duplicate create calls.
        std::lock_guard<std::mutex> lock(s_workerResources.Get().queueMutex);
        s_TexturePending[key]=std::chrono::steady_clock::now();
        return true;
    }catch(...){}
    return false;
}
void IconManager::Tick(){
    if(!s_API)return;
    ArtworkScheduling::PublishFrame(s_ReadyQueue,s_workerResources.Get().queueMutex,ArtworkScheduling::IconFrame,ArtworkScheduling::IconFrameTime,
        []{return s_StopWorker.load();},[](const auto& entry){
        const auto& [key,path]=entry;
        {std::lock_guard<std::mutex> lock(s_workerResources.Get().queueMutex);if(s_IconCache.count(key)||s_TexturePending.count(key))return;}
        try{if(LoadIconFromDisk(key,path))return;}catch(...){}
        std::lock_guard<std::mutex> lock(s_workerResources.Get().queueMutex);
        s_LoadingIcons.erase(key);s_FailedIcons[key]=std::chrono::steady_clock::now();
        s_DiskCheckedMissing[key]=std::chrono::steady_clock::now();
    },[]{return std::chrono::steady_clock::now();});
}
Texture_t* IconManager::GetByKey(const std::string& key,uint32_t embeddedId){
    if(!s_API||key.empty())return nullptr;
    {
        std::lock_guard<std::mutex> lock(s_workerResources.Get().queueMutex);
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
        std::lock_guard<std::mutex> lock(s_workerResources.Get().queueMutex);
        s_IconCache[key]=tex;s_LoadingIcons.erase(key);s_FailedIcons.erase(key);s_TexturePending.erase(key);
        return tex;
    }
    if(embeddedId&&key==std::to_string(embeddedId)&&EmbeddedResource(embeddedId)){
        if(auto* embedded=LoadEmbeddedIcon(s_API,embeddedId,identifier);embedded&&embedded->Resource){
            std::lock_guard<std::mutex> lock(s_workerResources.Get().queueMutex);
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
void IconManager::RequestKey(uint32_t id,const std::string& key,const std::string& url,bool priority){
    if(!s_API||s_StopWorker||!id||key.empty())return;
    const bool versioned=ArtworkRequest::VersionOwner(key)==id;
    if(!versioned&&(key!=std::to_string(id)||EmbeddedResource(id)))return;
    const bool canNetwork=versioned&&!url.empty()&&AutoRefreshPolicy::Enabled(AutoRefreshPolicy::Dataset::PublicCatalog);
    {
        std::lock_guard<std::mutex> lock(s_workerResources.Get().queueMutex);
        if(s_StopWorker||s_IconCache.count(key))return;
        if(auto pending=s_TexturePending.find(key);pending!=s_TexturePending.end()){
            const auto now=std::chrono::steady_clock::now();
            if(!ArtworkScheduling::PendingExpired<std::chrono::steady_clock>(pending->second,now))return;
            s_TexturePending.erase(pending);s_LoadingIcons.erase(key);s_FailedIcons[key]=now;
            return;
        }
        if(s_LoadingIcons.count(key)){
            for(auto* queue:{&s_RequestQueue,&s_RemoteQueue}){
                if(ArtworkScheduling::Promote(*queue,[&](const auto& r){return r.key==key;},[&](auto& req){
                    if(!url.empty()){req.offline=false;if(req.iconUrl.empty()&&canNetwork)req.iconUrl=url;}
                    req.priority=req.priority||priority;
                },priority))break;
            }
            return;
        }
        const auto now=static_cast<int64_t>(std::time(nullptr));
        const auto steady=std::chrono::steady_clock::now();
        const auto network=s_Index.failures.find(key);
        const bool remoteCooling=network!=s_Index.failures.end()&&now>=network->second&&now-network->second<NETWORK_RETRY_SECONDS;
        const auto fail=s_FailedIcons.find(key);
        const bool hostCooling=fail!=s_FailedIcons.end()&&steady-fail->second<std::chrono::seconds(RETRY_COOLDOWN_SEC);
        const auto local=s_DiskCheckedMissing.find(key);
        const bool localCooling=local!=s_DiskCheckedMissing.end()&&!ArtworkIndex::LocalProbeDue(steady,local->second,std::chrono::seconds(RETRY_COOLDOWN_SEC));
        if(hostCooling||(localCooling&&(!canNetwork||remoteCooling)))return;
        try{
            s_LoadingIcons[key]=true;
            QueuedRequest req{id,key,canNetwork?url:std::string{},url.empty(),priority,++s_AdmissionOrder};
            if(priority)s_RequestQueue.insert(s_RequestQueue.begin(),std::move(req));
            else s_RequestQueue.push_back(std::move(req));
        }catch(...){s_LoadingIcons.erase(key);return;}
    }
    s_workerResources.Get().ready.notify_all();
}
void IconManager::ProcessRequestQueue(bool remote){
    QueuedRequest request{};
    {
        std::lock_guard<std::mutex> lock(s_workerResources.Get().queueMutex);
        auto& queue=remote?s_RemoteQueue:s_RequestQueue;
        if(queue.empty()||s_StopWorker)return;
        request=ArtworkScheduling::PopFair(queue,remote?s_RemoteUrgent:s_LocalUrgent);
    }
    const auto& key=request.key;
    try{
    const Storage::Paths paths(GW2API::GetDataDirectory());
    const bool versioned=ArtworkRequest::VersionOwner(key)==request.id;
    // Only workers take this mutex. Durable state transitions from the two
    // lanes are serialized without holding the render/state mutex across SQL.
    const auto persist=[&](const std::vector<ArtworkIndex::IconUpdate>& qualified){
        std::vector<ArtworkIndex::IconUpdate> pending;
        {
            std::lock_guard<std::mutex> lock(s_workerResources.Get().queueMutex);
            for(const auto& entry:qualified)
                if(s_Index.NeedsStore(entry.key,entry.extension,request.id,entry.promote))pending.push_back(entry);
        }
        if(pending.empty())return;
        bool saved=false;
        try{saved=ArtworkIndex::WithDb(paths.ArtworkCache(),[&](auto& db){return ArtworkIndex::StoreIcons(db,pending);});}catch(...){}
        std::lock_guard<std::mutex> lock(s_workerResources.Get().queueMutex);
        for(const auto& entry:pending){
            if(saved)s_Index.files[entry.key]=entry.extension;
            else s_Index.files.erase(entry.key); // a later demand can retry persistence
        }
    };
    const auto publish=[&](const std::filesystem::path& file){
        std::lock_guard<std::mutex> indexLock(s_workerResources.Get().indexMutex);
        bool promote=false;
        {
            std::lock_guard<std::mutex> lock(s_workerResources.Get().queueMutex);
            const auto current=s_KeyMemo.find(request.id);
            promote=current!=s_KeyMemo.end()&&current->second.second==key;
        }
        if(versioned)persist({{key,file.extension().u8string(),promote}});
        {
            std::lock_guard<std::mutex> lock(s_workerResources.Get().queueMutex);
            if(versioned&&promote)s_Index.latest[request.id]=key;
            s_Index.failures.erase(key);s_DiskCheckedMissing.erase(key);s_FailedIcons.erase(key);
            if(!s_StopWorker){
                if(!s_IconCache.count(key)&&!s_TexturePending.count(key)&&
                    std::none_of(s_ReadyQueue.begin(),s_ReadyQueue.end(),[&](const auto& ready){return ready.first==key;}))
                    s_ReadyQueue.emplace_back(key,file.u8string());
            }else s_LoadingIcons.erase(key);
        }
    };
    auto local=ArtworkIndex::FindIcon(paths.CacheDirectory(),key);
    if(!local.empty()){publish(local);return;}
    if(!remote&&versioned){
        std::lock_guard<std::mutex> indexLock(s_workerResources.Get().indexMutex);
        bool indexed=false;
        {std::lock_guard<std::mutex> lock(s_workerResources.Get().queueMutex);indexed=s_Index.files.count(key)!=0;}
        if(indexed)try{ArtworkIndex::WithDb(paths.ArtworkCache(),[&](auto& db){ArtworkIndex::ForgetIcon(db,key);});}catch(...){}
        std::lock_guard<std::mutex> lock(s_workerResources.Get().queueMutex);
        s_Index.files.erase(key);
        auto it=s_Index.latest.find(request.id);
        if(it!=s_Index.latest.end()&&it->second==key)s_Index.latest.erase(it);
    }
    if(!remote&&request.offline&&!s_StopWorker){
        auto discovered=ArtworkIndex::DiscoverVersions(paths.CacheDirectory(),request.id,false,s_StopWorker);
        if(!s_StopWorker){
            std::lock_guard<std::mutex> indexLock(s_workerResources.Get().indexMutex);
            const bool unique=discovered.complete&&discovered.candidates.size()==1;
            std::vector<ArtworkIndex::IconUpdate> updates;
            for(const auto& candidate:discovered.candidates)updates.push_back({candidate.version,candidate.path.extension().u8string(),unique});
            persist(updates);
            std::lock_guard<std::mutex> lock(s_workerResources.Get().queueMutex);
            for(const auto& candidate:discovered.candidates)s_Index.failures.erase(candidate.version);
            if(unique){
                const auto& candidate=discovered.candidates.front();
                s_Index.latest[request.id]=candidate.version;
                s_DiskCheckedMissing.erase(candidate.version);
                s_FailedIcons.erase(candidate.version);
                if(!s_IconCache.count(candidate.version)&&!s_TexturePending.count(candidate.version)&&
                    std::none_of(s_ReadyQueue.begin(),s_ReadyQueue.end(),[&](const auto& ready){return ready.first==candidate.version;})){
                    s_ReadyQueue.emplace_back(candidate.version,candidate.path.u8string());
                    s_LoadingIcons[candidate.version]=true;
                }
                // A newly qualified version no longer needs a queued download.
                s_RemoteQueue.erase(std::remove_if(s_RemoteQueue.begin(),s_RemoteQueue.end(),[&](const auto& pending){
                    return pending.key==candidate.version;
                }),s_RemoteQueue.end());
                if(candidate.version!=key)s_LoadingIcons.erase(key);
                return;
            }
        }
    }
    bool networkAllowed=false;
    {
        std::lock_guard<std::mutex> lock(s_workerResources.Get().queueMutex);
        s_DiskCheckedMissing[key]=std::chrono::steady_clock::now();
        const auto now=static_cast<int64_t>(std::time(nullptr));
        auto failure=s_Index.failures.find(key);
        if(failure!=s_Index.failures.end()&&(now<failure->second||now-failure->second>=NETWORK_RETRY_SECONDS))
            failure=s_Index.failures.erase(failure);
        networkAllowed=versioned&&!request.iconUrl.empty()&&failure==s_Index.failures.end()&&!s_StopWorker;
    }
    if(!networkAllowed||!AutoRefreshPolicy::Enabled(AutoRefreshPolicy::Dataset::PublicCatalog)){
        std::lock_guard<std::mutex> lock(s_workerResources.Get().queueMutex);s_LoadingIcons.erase(key);return;
    }
    if(!remote){
        {std::lock_guard<std::mutex> lock(s_workerResources.Get().queueMutex);if(s_StopWorker){s_LoadingIcons.erase(key);return;}
            if(request.priority)s_RemoteQueue.insert(s_RemoteQueue.begin(),std::move(request));
            else s_RemoteQueue.push_back(std::move(request));}
        s_workerResources.Get().ready.notify_all();return;
    }
    auto result=DownloadResult::LocalFailure;
    try{result=DownloadToFile(request.iconUrl,GetIconFilePath(key));}catch(...){}
    if(result==DownloadResult::Success){
        local=ArtworkIndex::FindIcon(paths.CacheDirectory(),key);
        if(!local.empty()){publish(local);return;}
        result=DownloadResult::LocalFailure;
    }
    int64_t stamp=0;
    std::lock_guard<std::mutex> indexLock(s_workerResources.Get().indexMutex);
    {
        std::lock_guard<std::mutex> lock(s_workerResources.Get().queueMutex);
        // An independent local recovery may already have qualified this key.
        // Do not replace a positive ready/pending texture with remote failure.
        if(s_IconCache.count(key)||s_TexturePending.count(key)||
            std::any_of(s_ReadyQueue.begin(),s_ReadyQueue.end(),[&](const auto& ready){return ready.first==key;}))return;
        s_LoadingIcons.erase(key);
        if(!s_StopWorker&&!Background::Workers().Stopping()&&AutoRefreshPolicy::Enabled(AutoRefreshPolicy::Dataset::PublicCatalog)){
            if(result==DownloadResult::RemoteFailure){stamp=static_cast<int64_t>(std::time(nullptr));s_Index.failures[key]=stamp;}
            else if(result==DownloadResult::LocalFailure)s_FailedIcons[key]=std::chrono::steady_clock::now();
        }
    }
    if(stamp)try{ArtworkIndex::WithDb(paths.ArtworkCache(),[&](auto& db){ArtworkIndex::RecordIconFailure(db,key,stamp);});}catch(...){}
    }catch(...){
        std::lock_guard<std::mutex> lock(s_workerResources.Get().queueMutex);s_LoadingIcons.erase(key);
        if(!s_StopWorker)s_FailedIcons[key]=std::chrono::steady_clock::now();
    }
}

void IconManager::LocalWorker() {
    try{
        const Storage::Paths paths(GW2API::GetDataDirectory());
        if(ArtworkIndex::WithDb(paths.ArtworkCache(),ArtworkIndex::ReconstructionNeeded)){
            ArtworkIndex::ReconstructIcons(paths.CacheDirectory(),paths.ArtworkCache(),s_StopWorker);
            if(!s_StopWorker){
                auto projection=ArtworkIndex::WithDb(paths.ArtworkCache(),[](auto& db){
                    return ArtworkIndex::ReadIcons(db,static_cast<int64_t>(std::time(nullptr)));
                });
                std::lock_guard<std::mutex> lock(s_workerResources.Get().queueMutex);
                s_Index=std::move(projection);
            }
        }
    }catch(...){}
    while (!s_StopWorker) {
        {
            std::unique_lock<std::mutex> lock(s_workerResources.Get().queueMutex);
            if(!Background::WaitForQueue(s_workerResources.Get().ready,lock,
                []{return s_StopWorker.load();},[]{return !s_RequestQueue.empty();}))return;
        }

        ArtworkScheduling::DrainLocal([]{return s_StopWorker.load();},[]{
            {std::lock_guard<std::mutex> lock(s_workerResources.Get().queueMutex);if(s_RequestQueue.empty())return false;}
            ProcessRequestQueue(false);return true;
        });
        std::this_thread::yield();
    }
}
void IconManager::DownloadWorker(){
    while(!s_StopWorker){
        {
            std::unique_lock<std::mutex> lock(s_workerResources.Get().queueMutex);
            if(!Background::WaitForQueue(s_workerResources.Get().ready,lock,[]{return s_StopWorker.load();},[]{return !s_RemoteQueue.empty();}))return;
        }
        try{ProcessRequestQueue(true);}catch(...){}
        std::unique_lock<std::mutex> lock(s_workerResources.Get().queueMutex);
        if(!ArtworkScheduling::WaitRemote(s_workerResources.Get().ready,lock,ArtworkScheduling::IconDelay,[]{return s_StopWorker.load();}))return;
    }
}


} // namespace AlterEgo
