#pragma once
#include "ProfessionMetadataTypes.h"
#include <optional>
namespace AlterEgo::WeaponSkills {
enum class Environment { Terrestrial, Aquatic };
enum class Evidence { Inapplicable, Missing, Resolved, Conditional, Ambiguous };
struct Context {
    std::string profession, mainhand, offhand;
    Environment environment=Environment::Terrestrial;
    // nullopt = unverified, zero = positively identified core build.
    std::optional<uint32_t> elite;
    std::string primaryAttunement, secondaryAttunement;
};
struct Candidate {
    uint32_t id=0;
    std::string attunement, offhand, secondaryAttunement;
    std::optional<uint32_t> elite;
    std::optional<Environment> environment;
    // A negated elite is a qualified replacement rule, not weapon eligibility.
    bool excludesElite=false;
};
struct Slot {
    Evidence evidence=Evidence::Inapplicable;
    std::vector<Candidate> candidates;
    uint32_t UniqueId() const;
};
using Bar=std::array<Slot,5>;
using Weapons=std::map<std::string,ProfessionWeaponData>;
// Equipment reference only; no live combat state or unlock inference.
Bar Resolve(const Weapons& weapons,const Context& context);
} // namespace AlterEgo::WeaponSkills
