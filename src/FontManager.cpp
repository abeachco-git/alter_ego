#include "CallbackLifetime.h"
#include "FontManager.h"
#include <shlobj.h>
#include "imgui.h"
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <string>
#include <filesystem>

// Windows-installed fonts are registered with Nexus on demand.

namespace AlterEgo { namespace FontManager {

static AddonAPI_t* s_api = nullptr;
static std::mutex s_mtx;
static std::unordered_map<std::string, ImFont*> s_fonts;
static std::unordered_set<std::string> s_requested;
static std::unordered_set<std::string> s_rejected;
static Font::RequestKeyMemo s_keyMemo; // s_mtx

std::string WindowsFontsDirectory(bool perUser) {
    wchar_t root[MAX_PATH]{};
    if(FAILED(SHGetFolderPathW(nullptr,perUser?CSIDL_LOCAL_APPDATA:CSIDL_FONTS,
                              nullptr,SHGFP_TYPE_CURRENT,root)))return {};
    auto path=std::filesystem::path(root);
    if(perUser)path/="Microsoft/Windows/Fonts";
    return path.u8string();
}

static void ReceiveFont(const char* id, void* font) {
    AlterEgo::Callbacks::Gate::Lease callbackLease(AlterEgo::Callbacks::Runtime());
    if (!callbackLease) return;
    std::lock_guard<std::mutex> lock(s_mtx);
    if (s_api && id && s_requested.count(id))s_fonts[id]=static_cast<ImFont*>(font);
}

void Initialize(AddonAPI_t* api) {
    std::lock_guard<std::mutex> lock(s_mtx);s_api=api;
}

static ImFont* RequestTtf(const Font::Config& cfg) {
    std::unique_lock<std::mutex> lock(s_mtx);
    auto* api=s_api;
    if(!api||!api->Fonts_AddFromFile)return nullptr;
    s_keyMemo.Update(cfg);
    if(s_keyMemo.Id().empty())return nullptr;
    auto it=s_fonts.find(s_keyMemo.Id());
    if(it!=s_fonts.end()&&it->second)return it->second;
    if(s_requested.count(s_keyMemo.Id())||s_rejected.count(s_keyMemo.Key()))return nullptr;
    // Copy only when submitting a new request; the lock is not held across
    // validation or the potentially synchronous Nexus callback.
    const auto id=s_keyMemo.Id(),key=s_keyMemo.Key();
    lock.unlock();
    // Validation happens once per attempted local font, not on each frame
    // and not under the host callback mutex. Rejected paths retry on reload.
    const auto root=WindowsFontsDirectory(key.rfind("user/",0)==0);
    const auto path=root.empty()?std::string{}:
        (std::filesystem::u8path(root)/std::filesystem::u8path(key.substr(key.find('/')+1))).u8string();
    const bool valid=!path.empty()&&ExternalResource::LocalAssetValid(std::filesystem::u8path(path),true);
    lock.lock();
    api=s_api;
    if(!api||!api->Fonts_AddFromFile||s_requested.count(id))return nullptr;
    if(!valid){s_rejected.insert(key);return nullptr;}
    s_requested.insert(id);
    s_fonts[id] = nullptr;
    lock.unlock();

    api->Fonts_AddFromFile(id.c_str(), static_cast<float>(Font::NativeSize(cfg.px)), path.c_str(),
                            &ReceiveFont, nullptr);
    return nullptr;
}

ImFont* ResolveDefault(const Font::Config& cfg) {
    return Font::IsDefault(cfg) ? nullptr : RequestTtf(cfg);
}

void Shutdown() {
    decltype(s_fonts) releasing;
    AddonAPI_t* api;
    {
        std::lock_guard<std::mutex> lock(s_mtx);
        api = s_api;
        s_api = nullptr;
        releasing.swap(s_fonts);
        s_requested.clear();s_rejected.clear();s_keyMemo={};
    }
    if (api && api->Fonts_Release)
        for (const auto& entry : releasing)
            api->Fonts_Release(entry.first.c_str(), &ReceiveFont);
}

}} // namespace AlterEgo::FontManager
