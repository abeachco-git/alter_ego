#pragma once
// Runtime value types, independent of the host interface.
#include <cstdint>
#include <string>
#include <vector>
#include <optional>
#include <nlohmann/json.hpp>

namespace AlterEgo {
    // Cached itemstat info from /v2/itemstats (public, no auth)
    struct ItemStatInfo {
        uint32_t id = 0;
        std::string name;           // e.g. "Berserker's", "Minstrel's"
        std::vector<std::string> attributes; // e.g. {"Power", "Precision", "CritDamage"}
        nlohmann::json formulas; // nullable, ordered validated public coefficients
    };

    // Cached info about an item from /v2/items (public, no auth)
    struct ItemInfo {
        uint32_t id = 0;
        std::string name;
        std::string icon_url;
        std::string rarity;
        std::string type;
        std::string description;
        std::string chat_link;
        uint32_t default_skin = 0;  // Default appearance skin ID (when not transmuted)
        nlohmann::json details;     // Full details block for stats, etc.
        nlohmann::json optional_metadata; // validated public level/value/restrictions
        int64_t verified_at=0; // request-start microseconds, zero for legacy data
    };

    // Cached info about a skin from /v2/skins (public, no auth)
    struct SkinInfo {
        uint32_t id = 0;
        std::string name;
        std::string icon_url;
        std::string type;
        std::string rarity;
        std::string weight_class; // GW2 /v2/skins details.weight_class: Light, Medium, Heavy, Clothing
        int dye_slot_count = -1; // Number of dye channels (-1 = unknown)
        std::vector<std::string> dye_slot_materials; // Per-channel material: "cloth", "leather", "metal"
    };

    // Cached specialization info from /v2/specializations (public, no auth)
    struct SpecializationInfo {
        uint32_t id = 0;
        std::string name;
        std::string icon_url;
        std::string background_url;
        std::string profession;
        std::string profession_icon_url;       // Profession/elite emblem (small)
        std::string profession_icon_big_url;   // Profession/elite emblem (large)
        bool elite = false;
        std::vector<uint32_t> minor_traits;
        std::vector<uint32_t> major_traits;
        int64_t verified_at = 0; // durable request-start microseconds; zero is unverified
    };

    // Cached trait info from /v2/traits (public, no auth)
    struct TraitInfo {
        uint32_t id = 0;
        std::string name;
        std::string icon_url;
        std::string description;
        int tier = 0;               // 1=Adept, 2=Master, 3=Grandmaster
        int order = 0;              // 0=top, 1=mid, 2=bottom
        std::string slot;           // "Major" or "Minor"
        nlohmann::json facts;       // Tooltip facts array
        int64_t verified_at = 0; // durable request-start microseconds; zero is unverified
        nlohmann::json optional_metadata; // validated public optional fields, never live effects
    };

    // Cached skill info from /v2/skills (public, no auth)
    struct SkillInfo {
        uint32_t id = 0;
        std::string name;
        std::string icon_url;
        std::string description;
        std::string type;           // "Heal", "Utility", "Elite", "Weapon", etc.
        uint32_t specialization = 0; // gating elite-spec id (0 = core, usable by all)
        std::vector<std::string> professions; // professions that can slot it; empty = racial
        std::optional<bool> no_underwater; // Absent means eligibility is unverified.
        nlohmann::json facts;       // Tooltip facts array
        int64_t verified_at = 0; // durable request-start microseconds; zero is unverified
        nlohmann::json optional_metadata; // validated public optional fields, never live effects
    };

    // Dye color info from /v2/colors (public, no auth)
    struct DyeColor {
        int id = 0;
        std::string name;
        int r = 0, g = 0, b = 0;           // Base RGB (fallback)
        int cloth_r = 0, cloth_g = 0, cloth_b = 0;
        int leather_r = 0, leather_g = 0, leather_b = 0;
        int metal_r = 0, metal_g = 0, metal_b = 0;
    };
}
