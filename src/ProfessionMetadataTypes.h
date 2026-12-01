#pragma once
#include <array>
#include <algorithm>
#include <cstdint>
#include <map>
#include <set>
#include <tuple>
#include <string>
#include <vector>
namespace AlterEgo {
namespace ProfessionMetadata {
inline const std::array<std::string,9>& Names(){
    static const std::array<std::string,9> names={"Guardian","Warrior","Engineer","Ranger","Thief","Elementalist","Mesmer","Necromancer","Revenant"};
    return names;
}
inline uint32_t Code(const std::string& profession){
    const auto& names=Names();const auto it=std::find(names.begin(),names.end(),profession);
    return it==names.end()?0:static_cast<uint32_t>(it-names.begin()+1);
}
} // namespace ProfessionMetadata
    // Exact /v2/professions weapon-slot qualifiers. The index is zero-based.
    // A group of multiple distinct IDs is unresolved source evidence, not
    // a verified specialization or combat-state relationship.
    using WeaponSlotKey = std::tuple<std::string,std::string,int>; // attunement, offhand, index
    using WeaponSlotCandidates = std::map<WeaponSlotKey,std::set<uint32_t>>;
    enum class WeaponSlotEvidence { Missing, Resolved, Ambiguous };
    struct WeaponSlotResolution {
        WeaponSlotEvidence evidence = WeaponSlotEvidence::Missing;
        std::set<uint32_t> candidates;
        uint32_t UniqueId() const {
            return evidence==WeaponSlotEvidence::Resolved&&candidates.size()==1?*candidates.begin():0;
        }
    };
    inline WeaponSlotResolution ResolveExactWeaponSlot(const WeaponSlotCandidates& slots,const WeaponSlotKey& key) {
        const auto it=slots.find(key);
        if(it==slots.end()||it->second.empty())return {};
        return {it->second.size()==1?WeaponSlotEvidence::Resolved:WeaponSlotEvidence::Ambiguous,it->second};
    }
    struct ProfessionWeaponData {
        bool mainhand = false;
        bool offhand = false;
        bool two_handed = false;
        uint32_t specialization = 0; // 0 = core, else elite spec ID
        uint32_t skills[5] = {0};    // Weapon_1..Weapon_5 skill IDs (default/no qualifier)
        // Thief dual wield: offhand weapon type -> Weapon_3 skill ID
        std::map<std::string, uint32_t> dual_wield;
        // Elementalist attunements: attunement name -> 5 skill IDs
        std::map<std::string, std::array<uint32_t, 5>> attunement_skills;
        // Canonical derived candidate groups reconstructed from retained source
        // rows. Legacy scalar views contain only uniquely qualified IDs.
        WeaponSlotCandidates slot_candidates;
    };


    struct ProfessionInfo {
        std::string name;
        std::string icon_url;
        std::string icon_big_url;
        std::vector<uint32_t> specialization_ids; // /v2/professions[].specializations (core + elite)
    };


}
