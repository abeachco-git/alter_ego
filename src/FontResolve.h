#pragma once
// Pure font-resolution layer. NO ImGui / Nexus dependencies — header-only and
// host-unit-testable. Computes the stable Nexus font identifier for a config.
#include <string>
#include <cstdint>
#include <cmath>
#include <cstdio>
#include "ExternalResourceSafety.h"

namespace AlterEgo { namespace Font {

    // Keep persisted Custom value 2; legacy bundled Inter value 1 maps to default.
    enum class Face : int { NexusDefault = 0, Custom = 2 };
    inline Face DecodeFace(int saved) { return saved==2?Face::Custom:Face::NexusDefault; }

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
        std::string customPath;   // full path to a .ttf when face == Custom
        float       px   = 16.0f; // requested pixel size for TTF faces
        int         defaultScalePercent = DefaultScalePercent; // relative to the current Nexus font
    };

    // Rebase saved paths by filename; the supported UI selects local fonts.
    inline std::string LocalCustomPath(const std::string& root,const std::string& saved) {
        const auto pos=saved.find_last_of("/\\");
        const auto name=saved.substr(pos==std::string::npos?0:pos+1);
        if(!ExternalResource::SafeCacheKey(name)||name.size()<5)return {};
        auto suffix=name.substr(name.size()-4);
        for(char& c:suffix)if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');
        if(suffix!=".ttf"&&suffix!=".otf")return {};
        return root+"/fonts/"+name;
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
    inline std::string Identifier(const Config& c) {
        if (c.face == Face::NexusDefault) return std::string();
        int px = (int)std::lround(c.px);
        char buf[16];
        std::snprintf(buf, sizeof(buf), "%08x", Fnv32(c.customPath));
        return std::string("AlterEgo_F_C") + buf + "_" + std::to_string(px);
    }

}} // namespace AlterEgo::Font
