#include <windows.h>
#include <map>
#include <vector>
#include "BuildInterchange.h"
#include "GW2API.h"
#include "ChatLink.h"

namespace AlterEgo::LibraryView {
// Profession code to name mapping
const char* ProfessionFromCode(uint8_t code) {
    switch (code) {
        case 1: return "Guardian";
        case 2: return "Warrior";
        case 3: return "Engineer";
        case 4: return "Ranger";
        case 5: return "Thief";
        case 6: return "Elementalist";
        case 7: return "Mesmer";
        case 8: return "Necromancer";
        case 9: return "Revenant";
        default: return "Unknown";
    }
}

// =========================================================================
// AE2: Compact binary build format — fits in GW2 chat (~130-150 chars)
// =========================================================================
//
// Format (all multi-byte values are little-endian):
//   [0]     uint8   version = 2
//   [1]     uint8   flags: bits 0-2 = game_mode (0-5), bit 3 = has_gear,
//                          bit 4 = has_rune, bit 5 = has_relic
//   [2]     uint8   build_link_len (N)
//   [3..3+N-1]     raw build link bytes (base64 payload of [&...])
//   If has_gear:
//     uint16  gear_mask (bitmask of populated slots, see AE2_SLOT_*)
//     For each set bit in gear_mask (in bit order):
//       uint16  stat_id
//   If has_rune:
//     uint32  rune_id (GW2 item ID)
//   If has_relic:
//     uint32  relic_id (GW2 item ID)
//   For each weapon slot set in gear_mask (bits 6-9):
//     uint32  sigil_id (0 if none)
//     uint16  weapon_type_id (see WeaponTypeId enum)

static const int AE2_SLOT_Helm        = 0;
static const int AE2_SLOT_Shoulders   = 1;
static const int AE2_SLOT_Coat        = 2;
static const int AE2_SLOT_Gloves      = 3;
static const int AE2_SLOT_Leggings    = 4;
static const int AE2_SLOT_Boots       = 5;
static const int AE2_SLOT_WeaponA1    = 6;
static const int AE2_SLOT_WeaponA2    = 7;
static const int AE2_SLOT_WeaponB1    = 8;
static const int AE2_SLOT_WeaponB2    = 9;
static const int AE2_SLOT_Back        = 10;
static const int AE2_SLOT_Accessory1  = 11;
static const int AE2_SLOT_Accessory2  = 12;
static const int AE2_SLOT_Amulet      = 13;
static const int AE2_SLOT_Ring1       = 14;
static const int AE2_SLOT_Ring2       = 15;

static int AE2SlotIndex(const std::string& slot) {
    if (slot == "Helm")        return AE2_SLOT_Helm;
    if (slot == "Shoulders")   return AE2_SLOT_Shoulders;
    if (slot == "Coat")        return AE2_SLOT_Coat;
    if (slot == "Gloves")      return AE2_SLOT_Gloves;
    if (slot == "Leggings")    return AE2_SLOT_Leggings;
    if (slot == "Boots")       return AE2_SLOT_Boots;
    if (slot == "WeaponA1")    return AE2_SLOT_WeaponA1;
    if (slot == "WeaponA2")    return AE2_SLOT_WeaponA2;
    if (slot == "WeaponB1")    return AE2_SLOT_WeaponB1;
    if (slot == "WeaponB2")    return AE2_SLOT_WeaponB2;
    if (slot == "Backpack")    return AE2_SLOT_Back;
    if (slot == "Accessory1")  return AE2_SLOT_Accessory1;
    if (slot == "Accessory2")  return AE2_SLOT_Accessory2;
    if (slot == "Amulet")      return AE2_SLOT_Amulet;
    if (slot == "Ring1")       return AE2_SLOT_Ring1;
    if (slot == "Ring2")       return AE2_SLOT_Ring2;
    return -1;
}

static const char* AE2SlotName(int idx) {
    static const char* names[] = {
        "Helm", "Shoulders", "Coat", "Gloves", "Leggings", "Boots",
        "WeaponA1", "WeaponA2", "WeaponB1", "WeaponB2",
        "Backpack", "Accessory1", "Accessory2", "Amulet", "Ring1", "Ring2"
    };
    if (idx >= 0 && idx < 16) return names[idx];
    return "";
}

static uint16_t WeaponTypeToId(const std::string& wtype) {
    if (wtype == "Axe")        return 5;
    if (wtype == "Longbow")    return 35;
    if (wtype == "Dagger")     return 47;
    if (wtype == "Focus")      return 49;
    if (wtype == "Greatsword") return 50;
    if (wtype == "Hammer")     return 51;
    if (wtype == "Mace")       return 53;
    if (wtype == "Pistol")     return 54;
    if (wtype == "Rifle")      return 85;
    if (wtype == "Scepter")    return 86;
    if (wtype == "Shield")     return 87;
    if (wtype == "Staff")      return 89;
    if (wtype == "Sword")      return 90;
    if (wtype == "Torch")      return 102;
    if (wtype == "Warhorn")    return 103;
    if (wtype == "Shortbow")   return 107;
    if (wtype == "Spear")      return 265;
    return 0;
}

static const char* WeaponTypeFromId(uint16_t id) {
    switch (id) {
        case 5:   return "Axe";
        case 35:  return "Longbow";
        case 47:  return "Dagger";
        case 49:  return "Focus";
        case 50:  return "Greatsword";
        case 51:  return "Hammer";
        case 53:  return "Mace";
        case 54:  return "Pistol";
        case 85:  return "Rifle";
        case 86:  return "Scepter";
        case 87:  return "Shield";
        case 89:  return "Staff";
        case 90:  return "Sword";
        case 102: return "Torch";
        case 103: return "Warhorn";
        case 107: return "Shortbow";
        case 265: return "Spear";
        default:  return "";
    }
}

static void PushU16LE(std::vector<uint8_t>& buf, uint16_t v) {
    buf.push_back(v & 0xFF);
    buf.push_back((v >> 8) & 0xFF);
}

static void PushU32LE(std::vector<uint8_t>& buf, uint32_t v) {
    buf.push_back(v & 0xFF);
    buf.push_back((v >> 8) & 0xFF);
    buf.push_back((v >> 16) & 0xFF);
    buf.push_back((v >> 24) & 0xFF);
}

static uint16_t ReadU16LE(const uint8_t* p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t ReadU32LE(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8)
         | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

std::string ExportBuildToAE2(const AlterEgo::SavedBuild& build) {
    std::vector<uint8_t> buf;

    // Extract raw build link bytes from chat link
    std::string payload;
    if (!AlterEgo::ChatLink::ExtractPayload(build.chat_link, payload))
        return "";
    auto linkBytes = AlterEgo::ChatLink::Base64Decode(payload);
    if (linkBytes.empty()) return "";

    // Resolve relic ID from persistent name→ID cache
    uint32_t relicId = build.relic_id;
    if (relicId == 0 && !build.relic_name.empty())
        relicId = AlterEgo::GW2API::FindItemIdByName(build.relic_name);

    // Resolve rune/sigil IDs — try stored IDs first, then persistent name→ID cache
    uint32_t runeId = build.rune_id;
    if (runeId == 0 && !build.rune_name.empty())
        runeId = AlterEgo::GW2API::FindItemIdByName(build.rune_name);

    std::map<std::string, uint32_t> resolvedSigilIds;
    std::map<std::string, uint32_t> resolvedSigil2Ids;
    for (const auto& [slot, gs] : build.gear) {
        if (slot.find("Weapon") == 0) {
            uint32_t sid = gs.sigil_id;
            if (sid == 0 && !gs.sigil.empty())
                sid = AlterEgo::GW2API::FindItemIdByName(gs.sigil);
            resolvedSigilIds[slot] = sid;
            uint32_t sid2 = gs.sigil2_id;
            if (sid2 == 0 && !gs.sigil2.empty())
                sid2 = AlterEgo::GW2API::FindItemIdByName(gs.sigil2);
            resolvedSigil2Ids[slot] = sid2;
        }
    }

    // Determine flags
    bool hasGear = !build.gear.empty();
    bool hasRune = (runeId != 0);
    bool hasRelic = (relicId != 0);
    uint8_t gameMode = (uint8_t)build.game_mode;
    if (gameMode > 5) gameMode = 0;

    uint8_t flags = (gameMode & 0x07);
    if (hasGear)  flags |= (1 << 3);
    if (hasRune)  flags |= (1 << 4);
    if (hasRelic) flags |= (1 << 5);

    // Header
    buf.push_back(3); // version (3 = added sigil2 per weapon slot)
    buf.push_back(flags);
    buf.push_back((uint8_t)linkBytes.size());
    buf.insert(buf.end(), linkBytes.begin(), linkBytes.end());

    // Gear
    if (hasGear) {
        uint16_t gearMask = 0;
        // First pass: determine which slots are present
        for (const auto& [slot, gs] : build.gear) {
            int idx = AE2SlotIndex(slot);
            if (idx >= 0 && gs.stat_id != 0) gearMask |= (1 << idx);
        }
        PushU16LE(buf, gearMask);

        // Second pass: write stat IDs in bit order
        for (int i = 0; i < 16; i++) {
            if (!(gearMask & (1 << i))) continue;
            const char* slotName = AE2SlotName(i);
            auto it = build.gear.find(slotName);
            uint16_t statId = (it != build.gear.end()) ? (uint16_t)it->second.stat_id : 0;
            PushU16LE(buf, statId);
        }
    }

    // Rune
    if (hasRune) PushU32LE(buf, runeId);

    // Relic
    if (hasRelic) PushU32LE(buf, relicId);

    // Sigils + weapon types — for each weapon slot present in gear_mask
    if (hasGear) {
        for (int i = AE2_SLOT_WeaponA1; i <= AE2_SLOT_WeaponB2; i++) {
            const char* slotName = AE2SlotName(i);
            auto it = build.gear.find(slotName);
            if (it != build.gear.end() && it->second.stat_id != 0) {
                auto sigilIt = resolvedSigilIds.find(slotName);
                uint32_t sigilId = (sigilIt != resolvedSigilIds.end()) ? sigilIt->second : 0;
                PushU32LE(buf, sigilId);
                PushU16LE(buf, WeaponTypeToId(it->second.weapon_type));
                // Second sigil for two-handed weapons
                auto sigil2It = resolvedSigil2Ids.find(slotName);
                uint32_t sigil2Id = (sigil2It != resolvedSigil2Ids.end()) ? sigil2It->second : 0;
                PushU32LE(buf, sigil2Id);
            }
        }
    }

    std::string b64 = AlterEgo::ChatLink::Base64Encode(buf.data(), buf.size());
    return "AE2:" + b64;
}

bool ImportBuildFromAE2(const std::string& ae2code, AlterEgo::SavedBuild& out, std::string& error) {
    if (ae2code.size() < 5 || ae2code.size()>4096 || ae2code.substr(0, 4) != "AE2:") {
        error = "Not an AE2 code.";
        return false;
    }

    auto data = AlterEgo::ChatLink::Base64Decode(ae2code.substr(4));
    if (data.size() < 4) { error = "AE2 code too short."; return false; }

    size_t pos = 0;
    uint8_t version = data[pos++];
    if (version != 2 && version != 3) { error = "Unsupported AE2 version."; return false; }

    uint8_t flags = data[pos++];
    uint8_t gameMode = flags & 0x07;
    bool hasGear  = (flags >> 3) & 1;
    bool hasRune  = (flags >> 4) & 1;
    bool hasRelic = (flags >> 5) & 1;

    uint8_t linkLen = data[pos++];
    if (pos + linkLen > data.size()) { error = "AE2 build link truncated."; return false; }

    // Validate the complete AE2 envelope before any metadata lookup or fetch.
    if (gameMode>5 || (flags&0xC0) || linkLen<2) { error="Invalid AE2 flags or build length."; return false; }
    size_t expected=pos+linkLen;
    if(hasGear){
        if(expected+2>data.size()){error="AE2 gear data truncated.";return false;}
        const auto mask=ReadU16LE(&data[expected]);expected+=2;
        for(int i=0;i<16;++i)if(mask&(1u<<i)){
            expected+=2;
            if(i>=AE2_SLOT_WeaponA1&&i<=AE2_SLOT_WeaponB2)expected+=version>=3?10:6;
        }
    }
    if(hasRune)expected+=4;
    if(hasRelic)expected+=4;
    if(expected!=data.size()){error="AE2 payload length does not match its fields.";return false;}

    // Reconstruct chat link from raw bytes
    std::vector<uint8_t> linkBytes(data.begin() + pos, data.begin() + pos + linkLen);
    pos += linkLen;

    std::string b64 = AlterEgo::ChatLink::Base64Encode(linkBytes.data(), linkBytes.size());
    std::string chatLink = "[&" + b64 + "]";

    // Decode build
    AlterEgo::DecodedBuildLink decoded;
    if (!AlterEgo::ChatLink::DecodeBuild(chatLink, decoded)) {
        error = "Failed to decode build from AE2.";
        return false;
    }

    std::string profession = ProfessionFromCode(decoded.profession);
    if (profession == "Unknown") { error = "Unknown profession in AE2."; return false; }

    // Ensure palette data is available
    if (!AlterEgo::GW2API::HasPaletteData(profession)) {
        AlterEgo::GW2API::FetchProfessionPaletteAsync(profession,true);
        error = "Loading " + profession + " skill data... try again in a moment.";
        return false;
    }

    // Use DecodeBuildLink to populate the SavedBuild
    AlterEgo::GameMode mode = (AlterEgo::GameMode)gameMode;
    std::string buildName = profession; // placeholder, caller should set
    if (!DecodeBuildLink(chatLink, buildName, mode, out)) {
        error = "Failed to decode AE2 build data.";
        return false;
    }

    // Preserve the original AE2 code so we can re-resolve missing data later
    // if the GW2 API was unavailable or rate-limited during this import.
    out.ae2_code = ae2code;
    out.original_ae2_code=ae2code;

    // Parse gear
    if (hasGear) {
        if (pos + 2 > data.size()) { error = "AE2 gear data truncated."; return false; }
        uint16_t gearMask = ReadU16LE(&data[pos]); pos += 2;

        int slotCount = 0;
        for (int i = 0; i < 16; i++) {
            if (gearMask & (1 << i)) slotCount++;
        }
        if (pos + slotCount * 2 > data.size()) { error = "AE2 gear stats truncated."; return false; }

        for (int i = 0; i < 16; i++) {
            if (!(gearMask & (1 << i))) continue;
            uint16_t statId = ReadU16LE(&data[pos]); pos += 2;

            AlterEgo::BuildGearSlot gs;
            gs.slot = AE2SlotName(i);
            gs.stat_id = statId;

            // Resolve stat name from cache
            const auto statInfo = AlterEgo::GW2API::GetItemStatInfo(statId);
            if (statInfo) gs.stat_name = statInfo->name;

            out.gear[gs.slot] = gs;
        }

        // Read rune
        if (hasRune) {
            if (pos + 4 > data.size()) { error = "AE2 rune data truncated."; return false; }
            out.rune_id = ReadU32LE(&data[pos]); pos += 4;
            // Resolve rune name from item cache
            const auto runeInfo = AlterEgo::GW2API::GetItemInfo(out.rune_id);
            if (runeInfo) out.rune_name = runeInfo->name;
        }

        // Read relic
        if (hasRelic) {
            if (pos + 4 > data.size()) { error = "AE2 relic data truncated."; return false; }
            out.relic_id = ReadU32LE(&data[pos]); pos += 4;
            const auto relicInfo = AlterEgo::GW2API::GetItemInfo(out.relic_id);
            if (relicInfo) out.relic_name = relicInfo->name;
        }

        // Read sigils + weapon types for weapon slots
        for (int i = AE2_SLOT_WeaponA1; i <= AE2_SLOT_WeaponB2; i++) {
            if (!(gearMask & (1 << i))) continue;
            size_t needed = (version >= 3) ? 10 : 6; // v3: +4 for sigil2
            if (pos + needed > data.size()) break;
            uint32_t sigilId = ReadU32LE(&data[pos]); pos += 4;
            uint16_t weaponTypeId = ReadU16LE(&data[pos]); pos += 2;
            uint32_t sigil2Id = 0;
            if (version >= 3) { sigil2Id = ReadU32LE(&data[pos]); pos += 4; }
            const char* slotName = AE2SlotName(i);
            auto it = out.gear.find(slotName);
            if (it != out.gear.end()) {
                it->second.sigil_id = sigilId;
                it->second.sigil2_id = sigil2Id;
                const char* wt = WeaponTypeFromId(weaponTypeId);
                if (wt[0]) it->second.weapon_type = wt;
            }
        }

        // Fetch item details for rune/relic/sigils synchronously so names are available
        std::vector<uint32_t> fetchIds;
        if (out.rune_id != 0) fetchIds.push_back(out.rune_id);
        if (out.relic_id != 0) fetchIds.push_back(out.relic_id);
        for (const auto& [slot, gs] : out.gear) {
            if (gs.sigil_id != 0) fetchIds.push_back(gs.sigil_id);
            if (gs.sigil2_id != 0) fetchIds.push_back(gs.sigil2_id);
        }
        if (!fetchIds.empty()) AlterEgo::GW2API::FetchItemDetails(fetchIds);

        // Now resolve names from the cache (after sync fetch) and populate name→ID cache
        if (out.rune_id != 0 && out.rune_name.empty()) {
            const auto runeInfo = AlterEgo::GW2API::GetItemInfo(out.rune_id);
            if (runeInfo) out.rune_name = runeInfo->name;
        }
        if (out.rune_id != 0 && !out.rune_name.empty())
            AlterEgo::GW2API::CacheItemNameId(out.rune_name, out.rune_id);
        if (out.relic_id != 0 && out.relic_name.empty()) {
            const auto relicInfo = AlterEgo::GW2API::GetItemInfo(out.relic_id);
            if (relicInfo) out.relic_name = relicInfo->name;
        }
        if (out.relic_id != 0 && !out.relic_name.empty())
            AlterEgo::GW2API::CacheItemNameId(out.relic_name, out.relic_id);
        for (auto& [slot, gs] : out.gear) {
            if (gs.sigil_id != 0 && gs.sigil.empty()) {
                const auto sigilInfo = AlterEgo::GW2API::GetItemInfo(gs.sigil_id);
                if (sigilInfo) gs.sigil = sigilInfo->name;
            }
            if (gs.sigil_id != 0 && !gs.sigil.empty())
                AlterEgo::GW2API::CacheItemNameId(gs.sigil, gs.sigil_id);
            if (gs.sigil2_id != 0 && gs.sigil2.empty()) {
                const auto sigil2Info = AlterEgo::GW2API::GetItemInfo(gs.sigil2_id);
                if (sigil2Info) gs.sigil2 = sigil2Info->name;
            }
            if (gs.sigil2_id != 0 && !gs.sigil2.empty())
                AlterEgo::GW2API::CacheItemNameId(gs.sigil2, gs.sigil2_id);
        }
        // Set rune name on armor gear slots
        if (!out.rune_name.empty()) {
            const char* armorSlots[] = {"Helm","Shoulders","Coat","Gloves","Leggings","Boots"};
            for (const char* s : armorSlots) {
                auto ait = out.gear.find(s);
                if (ait != out.gear.end()) {
                    ait->second.rune = out.rune_name;
                    ait->second.rune_id = out.rune_id;
                }
            }
        }
    } else {
        // No gear — still parse rune/relic if flags set
        if (hasRune && pos + 4 <= data.size()) {
            out.rune_id = ReadU32LE(&data[pos]); pos += 4;
        }
        if (hasRelic && pos + 4 <= data.size()) {
            out.relic_id = ReadU32LE(&data[pos]); pos += 4;
        }
    }

    return true;
}

// Decode a build chat link and create a SavedBuild
bool DecodeBuildLink(const std::string& link, const std::string& name, AlterEgo::GameMode mode, AlterEgo::SavedBuild& out) {
    AlterEgo::DecodedBuildLink decoded;
    if (!AlterEgo::ChatLink::DecodeBuild(link, decoded)) return false;

    std::string profession = ProfessionFromCode(decoded.profession);
    if (profession == "Unknown") return false;

    out.name = name;
    out.chat_link = link;
    out.original_chat_link=link;
    out.profession = profession;
    out.game_mode = mode;

    // Copy specializations — trait choices stored as indices (1=top, 2=mid, 3=bot)
    // Need to resolve to actual trait IDs using spec info
    for (int i = 0; i < 3; i++) {
        out.specializations[i].spec_id = decoded.specs[i].spec_id;
        // Store trait choices temporarily as indices; resolve to trait IDs below
        out.specializations[i].traits[0] = 0;
        out.specializations[i].traits[1] = 0;
        out.specializations[i].traits[2] = 0;
    }

    // Resolve trait choices to trait IDs using spec cache
    for (int i = 0; i < 3; i++) {
        if (decoded.specs[i].spec_id == 0) continue;
        const auto specInfo = AlterEgo::GW2API::GetSpecInfo(decoded.specs[i].spec_id);
        if (specInfo && specInfo->major_traits.size() >= 9) {
            for (int tier = 0; tier < 3; tier++) {
                uint8_t choice = decoded.specs[i].traits[tier]; // 1=top, 2=mid, 3=bot
                if (choice >= 1 && choice <= 3) {
                    int majorIdx = tier * 3 + (choice - 1);
                    out.specializations[i].traits[tier] = (int)specInfo->major_traits[majorIdx];
                }
            }
        } else {
            // Spec info not loaded yet — store choice indices negated as placeholder
            for (int tier = 0; tier < 3; tier++) {
                out.specializations[i].traits[tier] = -(int)decoded.specs[i].traits[tier];
            }
        }
    }

    // Preserve the exact original Revenant palette per physical slot.
    // The catalog may not yet resolve a contextual alias; never substitute
    // a skill from an unrelated legend just because its palette matches.
    out.rev_active_palettes=AlterEgo::RecordRevenantActivePalettes(decoded,
        AlterEgo::GW2API::ResolveContextualRevenantPalette);
    auto resolveSkill = [&](uint16_t palette,int env,int slot) -> uint32_t {
        if(!palette)return 0;
        if(profession=="Revenant")
            return out.rev_active_palettes?(*out.rev_active_palettes)[env*5+slot][1]:0;
        return AlterEgo::GW2API::GetSkillIdFromPalette(profession,palette);
    };
    auto bar=[&](AlterEgo::SkillBar& target,const uint16_t (&palettes)[5],int env){
        target.heal=resolveSkill(palettes[0],env,0);
        for(int i=0;i<3;++i)target.utilities[i]=resolveSkill(palettes[i+1],env,i+1);
        target.elite=resolveSkill(palettes[4],env,4);
    };
    bar(out.terrestrial_skills,decoded.terrestrial_skills,0);
    bar(out.aquatic_skills,decoded.aquatic_skills,1);

    // Pets (Ranger)
    out.pets.terrestrial[0] = decoded.pets[0];
    out.pets.terrestrial[1] = decoded.pets[1];
    out.pets.aquatic[0] = decoded.pets[2];
    out.pets.aquatic[1] = decoded.pets[3];

    // Legends (Revenant)
    for (int i = 0; i < 4; i++)
        out.legend_codes[i] = decoded.legends[i];
    out.pets_recorded=decoded.profession==AlterEgo::PROF_RANGER&&decoded.companion_choices_known;
    out.legends_recorded=decoded.profession==AlterEgo::PROF_REVENANT&&decoded.companion_choices_known;
    out.inactive_rev_skills=AlterEgo::RecordedInactiveLegendPalettes(decoded);
    out.rev_inactive_context=AlterEgo::RecordedInactiveLegendContext(decoded);

    // Weapons
    out.weapons.clear();
    for (auto w : decoded.weapons)
        out.weapons.push_back((uint32_t)w);

    return true;
}

}
