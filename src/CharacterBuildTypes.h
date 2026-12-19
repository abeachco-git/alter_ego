#pragma once
// Shared character, account and saved-build value types. No API service or Nexus host.
#include <array>
#include <cstdint>
#include <ctime>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>
#include "CharacterScopes.h"
#include "CharacterProvenance.h"
#include "ChatLink.h"
#include "SkillEditTypes.h"
#include "ItemBindingCore.h"

namespace AlterEgo {

    // Native account configuration status
    enum class AccountStatus { Unknown, Unavailable, Ready };

    // Equipment slot on a character
    // Exact wire-coordinate evidence. Unknown and applicable-but-unreadable
    // are distinct from physically absent and explicitly unused.
    enum class SocketPositionState:uint8_t {Unknown=0,Inapplicable=1,Unused=2,Installed=3,ApplicableUnknown=4};
    struct SocketPositionObservation {
        SocketPositionState state=SocketPositionState::Unknown;
        uint32_t id=0;
    };
    struct EquipmentItem {
        uint32_t id = 0;
        std::string slot;           // "Helm", "Shoulders", "Coat", etc.
        uint32_t skin = 0;          // Skin ID (transmuted appearance)
        std::vector<uint32_t> upgrades;    // Sigil/Rune IDs
        std::vector<uint32_t> infusions;
        // Live response explicitly contained the array, including empty.
        // Legacy cached defaults do not establish this provenance.
        bool upgrades_observed=false,infusions_observed=false;
        std::vector<int> dyes;      // Ordered: positive ID, 0 ambiguous/null, -1 unknown, -2 inapplicable (up to 4)
        std::string binding;        // "Character" or "Account"
        std::string bound_to;       // Character name if character-bound
        bool binding_known = false;
        bool bound_to_known = false;
        int tab = 0;                // Equipment tab number
        uint32_t stat_id = 0;       // Selected itemstat ID (for legendary/ascended)
        std::map<std::string, int> attributes; // e.g. {"Power": 251, "Precision": 179}
        int64_t charges = -1; // absent/unknown, distinct from zero remaining
        bool physical_supplement=false; // fallback provenance, not an equipment-tab row
        bool explicitly_empty=false; // receipt-qualified Live position, never inferred from omission
        bool skin_unavailable=false; // invalid/null retrieved skin, not omitted/default
        bool stat_explicitly_empty=false; // transient qualified Live zero; default is not proof of absence
        std::optional<ItemBinding::Facts> liveBinding{};
        std::array<SocketPositionObservation,2> upgrade_positions{};
        std::array<SocketPositionObservation,3> infusion_positions{};
    };
    inline void ApplyEquipmentBinding(EquipmentItem& item,const ItemBinding::Facts& facts){
        item.liveBinding=facts;
        const auto state=ItemBinding::Current(facts);
        item.binding_known=state!=ItemBinding::State::Unknown;
        item.binding=state==ItemBinding::State::Character?"Character":state==ItemBinding::State::Account?"Account":"";
        item.bound_to=ItemBinding::Owner(facts);
        item.bound_to_known=facts.owner.has_value()||facts.characterBound==false;
    }
    inline ItemBinding::State EquipmentBindingState(const EquipmentItem& item){
        if(item.liveBinding)return ItemBinding::Current(*item.liveBinding);
        if(item.binding=="Character")return ItemBinding::State::Character;
        if(item.binding=="Account")return ItemBinding::State::Account;
        return ItemBinding::State::Unknown;
    }


    // A gear slot in a saved build (user-entered stats/upgrades)
    struct BuildGearSlot {
        std::string slot;           // "Helm", "Shoulders", "Coat", etc.
        uint32_t item_id = 0;      // Original live item ID (optional; older saves omit this)
        std::vector<uint32_t> infusion_ids; // Original infusions (optional)
        std::vector<std::string> infusion_attributes; // Optional per-position stat override; blank = exact ID
        bool infusion_snapshot = false; // True even if captured with no infusions
        uint32_t stat_id = 0;       // /v2/itemstats ID
        std::string stat_name;      // "Berserker's", etc.
        std::string rune;           // Rune name (armor only)
        uint32_t rune_id = 0;       // Rune item ID (for compact encoding)
        std::string sigil;          // Sigil name (weapon only)
        uint32_t sigil_id = 0;      // Sigil item ID (for compact encoding)
        std::string sigil2;         // Second sigil name (two-handed weapons)
        uint32_t sigil2_id = 0;     // Second sigil item ID
        std::string infusion;       // Infusion name
        std::string weapon_type;    // "Axe", "Sword", etc. (weapon slots only)
    };

    // Weapon skills for a profession+weapon combination
    // A present numeric zero or null in a validated build selection field
    // is explicit absence; missing and invalid JSON values are not zeroes.
    inline bool ObservedEmptyBuildValue(const nlohmann::json& value){
        return value.is_null()||(value.is_number_integer()&&value==0);
    }

    // A build template specialization line
    struct SpecLine {
        uint32_t spec_id = 0;       // /v2/specializations ID
        int traits[3] = {0, 0, 0};  // API major trait IDs; zero qualified by empty_traits; negative saved wire choices
        bool explicitly_empty=false;
        uint8_t empty_traits=0;
    };

    // A build template's skill loadout
    struct SkillBar {
        uint32_t heal = 0;
        uint32_t utilities[3] = {0, 0, 0};
        uint32_t elite = 0;
        uint8_t empty_slots=0; // live explicit nulls: heal=1, utilities=2/4/8, elite=16
    };

    // Ranger pets
    struct RangerPets {
        uint32_t terrestrial[2] = {0, 0};
        uint32_t aquatic[2] = {0, 0};
    };

    // Revenant legends
    struct RevenantLegends {
        std::string terrestrial[2];
        std::string aquatic[2];
    };

    // A single build template
    struct BuildTemplate {
        int tab = 0;
        bool is_active = false;
        std::string name;
        std::string profession;     // Profession name from API
        SpecLine specializations[3];
        SkillBar terrestrial_skills;
        SkillBar aquatic_skills;
        RangerPets pets;
        RevenantLegends legends;
        std::vector<uint32_t> weapons; // Weapon type IDs
        bool pets_known = false;
        bool legends_known = false;
        uint8_t pets_empty_slots = 0; // qualified explicit empty configured pet positions
        uint8_t configured_legend_pairs = 0; // bit per environment, independent of activation
        std::array<uint32_t,4> configured_legend_codes{}; // exact qualified public code, zero only with empty mask
        uint8_t legends_empty_slots = 0; // observed API nulls; legacy cached empty strings are unknown
        bool weapons_known = false;
        nlohmann::json CompanionPayload(bool legend,const std::function<uint32_t(const std::string&)>& code)const;
    };






    // Cached profession info from /v2/professions (public, no auth)
    // Ranger pet info from /v2/pets (public, no auth). The build-template pet
    // byte is the /v2/pets id directly.
    struct PetInfo {
        uint32_t id = 0;
        std::string name;
        std::string icon_url;
    };


    // A character on the account
    struct Character {
        std::string name;
        std::string race;
        std::string gender;
        std::string profession;
        int level = 0;
        int age = -1;               // Seconds played; negative means unobserved
        std::string created;        // ISO date
        std::string last_modified;  // ISO date — last login/modification
        time_t data_refreshed = 0; // Latest committed scope (not proof of complete freshness)
        CharacterScopes::Stamps scope_stamps{};
        // Exact request starts accompany the current parsed API publication.
        CharacterScopes::Stamps api_observed_us{};
        int deaths = -1;            // Negative means unobserved
        std::vector<std::string> crafting;      // Crafting disciplines (active first)
        std::vector<int> crafting_levels;
        std::vector<bool> crafting_active;      // Whether each discipline is active
        bool crafting_cached = false;          // Fetched once (even if no disciplines)
        std::vector<EquipmentItem> equipment;
        std::vector<BuildTemplate> build_tabs;
        std::map<int, std::string> equipment_tab_names; // tab number -> name
        int active_build_tab = 0;
        int active_equipment_tab = 0;
            std::string account_name;              // Native account GUID; legacy name/unknown rows remain readable
        // Process-local publication generations of the retrieved configuration scopes.
        // Not persisted and never used as API success clocks or Live receipt age.
        uint64_t api_build_revision=0,api_equipment_revision=0;
    };

    // Native account projection
    struct AccountInfo {
        std::string name;           // Stable native account GUID
        std::string label;          // User-assigned friendly name (e.g. "Main")
        std::string display_name;   // label if non-empty, else name
        int64_t last_updated = 0;
        bool validated = false;
        std::vector<std::string> characters; // Character names on this account
    };

    // Game mode tags for saved builds
    enum class GameMode {
        PvE,
        WvW,
        PvP,
        Raid,
        Fractal,
        Other
    };

    // Source-wide infusion requirements; unlike captured equipment infusions,
    // these can be installed in any eligible gear slot.
    struct BuildInfusionTotal {
        uint32_t item_id = 0;
        int count = 0;
        std::string attribute; // Optional stat-family override; exact ID by default.
    };

    // A saved build in the build library
    struct SavedBuild {
        std::string id;             // Unique ID (timestamp-based)
        std::string name;           // User-given name
        std::string source_character; // Origin character, empty for legacy/imported builds
        std::string source_url;     // Snow Crows page, empty for local/other imports
        std::string import_warning; // Source fields missing or not resolved during import
        std::string chat_link;      // Current shareable chat link [&...]
        std::string original_chat_link; // exact imported native/guide packet, never regenerated
        std::string original_ae2_code;  // exact imported external packet, independent of current code
        std::string profession;     // Profession name (decoded)
        GameMode game_mode = GameMode::PvE; // Primary/legacy mode for existing integrations
        std::vector<GameMode> game_modes; // Additional classification tags; empty means legacy primary only
        std::string notes;          // User notes
        time_t created = 0;
        // Decoded build data (populated on import)
        SpecLine specializations[3];
        SkillBar terrestrial_skills; // Skill IDs (resolved from palette)
        SkillBar aquatic_skills;
        RangerPets pets;
        uint8_t legend_codes[4] = {0}; // Revenant legend codes
        bool pets_recorded=false, legends_recorded=false; // explicit saved/link array presence, not live unlock evidence
        // Transient exact source projection, not a second persistent owner.
        // Typed edits overlay only changed slots; native arrays remain authoritative.
        nlohmann::json pets_source_slots, legends_source_slots;
        std::array<uint32_t,4> CompanionValues(bool legend)const {
            if(legend)return {legend_codes[0],legend_codes[1],legend_codes[2],legend_codes[3]};
            return {pets.terrestrial[0],pets.terrestrial[1],pets.aquatic[0],pets.aquatic[1]};
        }
        nlohmann::json CompanionPayload(bool legend)const;
        SkillEdit::CompanionProjection CompanionSlots(bool legend)const;
        std::optional<InactiveLegendPalettes> inactive_rev_skills; // exact wire order; absent if not reported
        std::optional<InactiveLegendContext> rev_inactive_context; // independent original environment contexts
        std::optional<RevenantActivePaletteEvidence> rev_active_palettes; // conditional imported wire evidence
        // Exact transient Stances projection including archived source contexts.
        nlohmann::json rev_stance_source;
        std::optional<SkillEdit::StanceReferenceContext> staged_stance_selection; // editor only; never serialized
        std::vector<uint32_t> weapons;
        // Gear (user-entered)
        std::map<std::string, BuildGearSlot> gear; // slot name -> gear data
        std::vector<BuildInfusionTotal> infusion_totals; // aggregate item requirements, no slot assignment
        // Optional manually edited or calculated totals. Absence means unknown,
        // not zero. Legacy/imported builds derive totals from their item IDs.
        bool infusion_summary_present = false;
        int infusion_ar_total = 0;
        std::map<std::string, int> infusion_stat_totals;
        std::string rune_name;      // Shared rune for all armor pieces
        uint32_t rune_id = 0;       // Shared rune item ID
        std::string relic_name;     // Relic name
        uint32_t relic_id = 0;      // Relic item ID
        // Original AE2 code preserved at import time. Lets us re-resolve
        // names and palette data later if the GW2 API was unavailable or
        // rate-limited at import. Empty for plain chat-link imports.
        std::string ae2_code;
        std::optional<CharacterIdentity::Provenance> source_identity{};
    };

} // namespace AlterEgo
