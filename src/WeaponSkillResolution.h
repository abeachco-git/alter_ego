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
    std::string name,icon;
    uint32_t specialization=0;
    // Complete canonical tooltip evidence, only for identities requiring alias comparison.
    std::optional<std::string> presentationSignature;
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
    // A documented reference alias is not an assertion of the live wire ID.
    std::set<uint32_t> sourceAliases;
    std::optional<uint32_t> trait;
    bool excludesTrait=false;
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
bool RequiresReferenceEquivalence(uint32_t id);
Bar Resolve(const Weapons& weapons,const Context& context,const Definitions& definitions={});

// A conditional replacement is an independent reference, never an automatic
// overlay on the ordinary equipment bar. State values are supplied explicitly
// by a caller; nullopt is not false. StealthAttack means the attack is enabled
// (including Hunter's Prowess), not simply the presence of a stealth boon.
enum class ConditionalKind { StealthAttack, MirageAmbush, UnleashedAmbush, Shroud };
struct ConditionalState {
    std::optional<bool> stealthAttack,mirageAmbush,unleashedAmbush,shroud;
    std::optional<std::set<uint32_t>> selectedTraits;
};
struct ConditionalBar {
    ConditionalKind kind;
    Bar slots{};
};
std::vector<uint32_t> ConditionalReferenceIds(const Context& context);
std::vector<ConditionalBar> ResolveConditional(const Context& context,const ConditionalState& state,const Definitions& definitions);
// The source's bundle/transform list is membership evidence, not slot order.
// A caller must explicitly select the parent identity; unknown active state
// returns conditional candidates, not a claim that a transformation is active.
std::vector<uint32_t> BundleReferenceIds(uint32_t parent,const Definitions& definitions);
Bar ResolveBundle(const Context& context,uint32_t parent,std::optional<bool> active,const Definitions& definitions);
} // namespace AlterEgo::WeaponSkills
