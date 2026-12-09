#pragma once
// Pure font-resolution layer. NO ImGui / Nexus dependencies — header-only and
// host-unit-testable. Computes the stable Nexus font identifier for a config.
#include <string>
#include <cstdint>
#include <cmath>
#include <cstdio>
#include <utility>
#include "ExternalResourceSafety.h"

namespace AlterEgo { namespace Font {

    // Retired bundled (1) and addon-folder (2) choices fall back to Nexus.
    enum class Face : int { NexusDefault = 0, Windows = 3 };
    inline Face DecodeFace(int saved) { return saved==3?Face::Windows:Face::NexusDefault; }

    constexpr int DefaultScalePercent = 100;
    constexpr int MaxDefaultScalePercent = 150;
    inline int ClampDefaultScale(double percent) {
        if (!std::isfinite(percent)) return DefaultScalePercent;
        if (percent <= DefaultScalePercent) return DefaultScalePercent;
        if (percent >= MaxDefaultScalePercent) return MaxDefaultScalePercent;
        return static_cast<int>(std::lround(percent));
    }

    struct Config {
        Face        face = Face::NexusDefault;
        std::string windowsFile;  // system/ or user/ followed by a standalone font filename
        float       px   = 18.0f; // requested pixel size for TTF faces
        int         defaultScalePercent = DefaultScalePercent; // relative to the current Nexus font
    };

    inline bool SupportedFile(const std::string& name) {
        if(!ExternalResource::SafeCacheKey(name)||name.size()<5)return false;
        auto suffix=name.substr(name.size()-4);
        for(char& c:suffix)if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');
        return suffix==".ttf"||suffix==".otf";
    }
    inline std::string WindowsFontKey(const std::string& key) {
        const auto slash=key.find('/');
        if(slash==std::string::npos)return {};
        const auto scope=key.substr(0,slash);
        if(scope!="system"&&scope!="user")return {};
        return SupportedFile(key.substr(slash+1))?key:std::string{};
    }
    inline int NativeSize(double px) {
        if(!std::isfinite(px))return 18;
        if(px<=10)return 10;
        if(px>=32)return 32;
        return static_cast<int>(std::lround(px));
    }
    inline std::string DisplayName(const std::string& key) {
        if(key=="system/segoeui.ttf")return "Segoe UI (recommended)";
        const auto slash=key.find('/');
        if(slash==std::string::npos)return key;
        return key.substr(slash+1)+(key.substr(0,slash)=="user"?" (user)":"");
    }
    inline bool IsDefault(const Config& c) { return c.face == Face::NexusDefault; }

    // 32-bit FNV-1a hash of a string (stable, for custom-path identifiers).
    inline uint32_t Fnv32(const std::string& s) {
        uint32_t h = 2166136261u;
        for (unsigned char ch : s) { h ^= ch; h *= 16777619u; }
        return h;
    }

    // Stable Nexus identifier. Empty for the Nexus-default face (no TTF). px is
    // rounded to the nearest int so 18.0 and 17.99 share one id (one baked atlas entry).
    inline std::string IdentifierForKey(const std::string& key,int px) {
        if(key.empty())return {};
        char buf[16];
        std::snprintf(buf, sizeof(buf), "%08x", Fnv32(key));
        return std::string("AlterEgo_F_W") + buf + "_" + std::to_string(px);
    }
    inline std::string Identifier(const Config& c) {
        return c.face==Face::Windows?IdentifierForKey(WindowsFontKey(c.windowsFile),NativeSize(c.px)):std::string{};
    }
    // Only configuration-derived identity is memoized; the host font pointer
    // is still read from the callback-owned map for every visible request.
    class RequestKeyMemo {
        Face face_=Face::NexusDefault;
        std::string file_,key_,id_;
        int size_=0;
    public:
        void Update(const Config& c){
            const int px=NativeSize(c.px);
            if(face_==c.face&&file_==c.windowsFile&&size_==px)return;
            auto key=c.face==Face::Windows?WindowsFontKey(c.windowsFile):std::string{};
            auto id=IdentifierForKey(key,px);
            file_=c.windowsFile;key_=std::move(key);id_=std::move(id);face_=c.face;size_=px;
        }
        const std::string& Key()const{return key_;}
        const std::string& Id()const{return id_;}
    };

}} // namespace AlterEgo::Font
