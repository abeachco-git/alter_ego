#pragma once
// Shared provider payload; no HTML parser, networking or saved-build store.
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace AlterEgo::SnowCrows {
struct Gear {
    uint32_t itemId = 0;
    uint32_t statId = 0;
    std::string statName;
    std::string weaponType;
    std::vector<uint32_t> upgrades;
};
struct Spec {
    uint32_t id = 0;
    std::vector<uint32_t> traits;
};
struct InfusionTotal {
    uint32_t itemId = 0;
    int count = 0;
};
struct Page {
    std::string sourceUrl;
    std::string templateCode; // original GW2 chat link when published by the source
    std::string name;
    std::string profession;
    std::string gameMode;
    std::string importWarning; // Non-fatal source gaps; do not fabricate unspecified values.
    std::array<Spec, 3> specs;
    std::array<uint32_t, 5> skills{};
    // Snow Crows Revenant main embed publishes two invocation skill IDs,
    // not the heal/utility/elite bar or necessarily active/inactive order.
    std::array<uint32_t,2> legendInvocationSkills{};
    std::map<std::string, Gear> gear;
    uint32_t relicId = 0;
    std::string relicName;
    uint32_t runeId = 0;
    bool uniformRunePublished=false; // true only for an explicit global rune recommendation
    std::vector<InfusionTotal> infusions;
};

}
