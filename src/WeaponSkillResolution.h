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
    // Empty offhand text is not necessarily evidence of an empty equipment slot.
    bool offhandKnown=false;
    // Explicit configured hammer variant or observed Untamed state, never inferred.
    std::array<std::optional<bool>,5> hammerUnleashed{};
};
struct Definition {
    std::string type, weapon, slot;
    std::vector<std::string> professions;
    std::optional<bool> noUnderwater;
    int64_t verifiedAt=0;
    uint32_t flip=0,next=0,previous=0;
    std::vector<uint32_t> bundles,transforms,traits;
};
using Definitions=std::map<uint32_t,Definition>;
struct Candidate {
    uint32_t id=0;
    std::string attunement, offhand, secondaryAttunement;
    std::set<uint32_t> elites;
    std::optional<Environment> environment;
    bool excludesElites=false;
    std::optional<bool> hammerUnleashed;
    std::optional<Definition> reference;
};
struct Slot {
    Evidence evidence=Evidence::Inapplicable;
    std::vector<Candidate> candidates;
    uint32_t UniqueId() const;
};
using Bar=std::array<Slot,5>;
using Weapons=std::map<std::string,ProfessionWeaponData>;
// Exact reference demand, including qualified supplementary relationships.
// Does not imply any skill is currently active or available to the account.
std::vector<uint32_t> ReferenceIds(const Weapons& weapons,const Context& context);
Bar Resolve(const Weapons& weapons,const Context& context,const Definitions& definitions={});
} // namespace AlterEgo::WeaponSkills
