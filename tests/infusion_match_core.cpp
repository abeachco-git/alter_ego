#include "../src/InfusionMatchCore.h"
#include <cassert>
#include <vector>

using AlterEgo::CompareInfusionRequirements;
using AlterEgo::InfusionMatchVerdict;
using AlterEgo::InfusionRequirement;
using AlterEgo::ObservedInfusion;

int case_infusion_match_core(int, char**) {
    // Item IDs are preserved for exact matches, independent of slot ordering.
    const std::vector<InfusionRequirement> exact = {{111, ""}, {222, ""}};
    assert(CompareInfusionRequirements(exact,
        {{222, {}, false}, {111, {}, false}}) == InfusionMatchVerdict::Matches);
    assert(CompareInfusionRequirements(exact,
        {{111, {}, false}, {333, {}, false}}) == InfusionMatchVerdict::Different);

    // Any positive stat bonus qualifies; exact item ID and cosmetic variant
    // have no effect for an attribute requirement.
    const std::vector<InfusionRequirement> power = {{0, "Power"}};
    assert(CompareInfusionRequirements(power,
        {{999, {"Power"}, true}}) == InfusionMatchVerdict::Matches);
    assert(CompareInfusionRequirements(power,
        {{999, {"AgonyResistance"}, true}}) == InfusionMatchVerdict::Different);

    // No inferred match when the API hasn't returned item attributes.
    assert(CompareInfusionRequirements(power,
        {{777, {}, false}}) == InfusionMatchVerdict::NotVerified);
    assert(CompareInfusionRequirements(power,
        {{0, {}, false}}) == InfusionMatchVerdict::Different);

    // A mixed set must assign each live infusion exactly once.
    const std::vector<InfusionRequirement> mixed = {{111, ""}, {0, "Precision"}};
    assert(CompareInfusionRequirements(mixed,
        {{900, {"Precision"}, true}, {111, {}, false}}) == InfusionMatchVerdict::Matches);
    assert(CompareInfusionRequirements(mixed,
        {{900, {"Power"}, true}, {111, {}, false}}) == InfusionMatchVerdict::Different);
    assert(CompareInfusionRequirements(mixed,
        {{900, {}, false}, {111, {}, false}}) == InfusionMatchVerdict::NotVerified);
    assert(CompareInfusionRequirements(mixed,
        {{111, {}, false}}) == InfusionMatchVerdict::Different);

    // Distinct requirements must not reuse the same live infusion.
    const std::vector<InfusionRequirement> twoPower = {{0, "Power"}, {0, "Power"}};
    assert(CompareInfusionRequirements(twoPower,
        {{31, {"Power"}, true}, {32, {"Power"}, true}}) == InfusionMatchVerdict::Matches);
    assert(CompareInfusionRequirements(twoPower,
        {{31, {"Power"}, true}, {32, {"Precision"}, true}}) == InfusionMatchVerdict::Different);

    // Attribute matching may reuse a retained exact ID when the user switches
    // modes, but remains governed by the attribute requirement.
    const std::vector<InfusionRequirement> retained = {{111, "Power"}};
    assert(CompareInfusionRequirements(retained,
        {{222, {"Power"}, true}}) == InfusionMatchVerdict::Matches);
    assert(AlterEgo::CompareInfusionRequirements({}, {},false)==AlterEgo::InfusionMatchVerdict::NotVerified);
    assert(AlterEgo::CompareInfusionRequirements({}, {},true)==AlterEgo::InfusionMatchVerdict::Matches);
    struct Item {
        bool explicitly_empty=false,upgrades_observed=false,infusions_observed=false;
        std::vector<uint32_t> upgrades,infusions;
    };
    Item partial{false,false,false,{7},{9}};
    const std::vector<InfusionRequirement> one={{9,{}}},two={{9,{}},{10,{}}};
    const std::vector<ObservedInfusion> positive={{9,{},false}};
    // Same typed evidence, independent of its Live or API/cache origin.
    for(const auto& source:{partial,Item{partial}}){
        assert(AlterEgo::CompareEquipmentInfusions(one,positive,source,false)==InfusionMatchVerdict::NotVerified);
        assert(AlterEgo::CompareEquipmentInfusions(two,positive,source,false)==InfusionMatchVerdict::NotVerified);
        assert(!AlterEgo::SocketEvidence::UpgradesComplete(source));
        assert(!AlterEgo::SocketEvidence::InfusionsComplete(source,true)); // contradictory nonempty vs zero capacity
    }
    partial.infusions_observed=true;partial.upgrades_observed=true;
    assert(AlterEgo::CompareEquipmentInfusions(one,positive,partial,false)==InfusionMatchVerdict::Matches);
    assert(AlterEgo::CompareEquipmentInfusions(two,positive,partial,false)==InfusionMatchVerdict::Different);
    assert(AlterEgo::SocketEvidence::UpgradesComplete(partial));
    Item empty;
    assert(AlterEgo::CompareEquipmentInfusions({}, {},empty,false)==InfusionMatchVerdict::NotVerified);
    assert(AlterEgo::CompareEquipmentInfusions({}, {},empty,true)==InfusionMatchVerdict::Matches);
    assert(AlterEgo::CompareEquipmentInfusions(one,{},empty,true)==InfusionMatchVerdict::Different);
    empty.infusions_observed=true;empty.upgrades_observed=true;
    assert(AlterEgo::CompareEquipmentInfusions({}, {},empty,false)==InfusionMatchVerdict::Matches);
    assert(AlterEgo::SocketEvidence::UpgradesComplete(empty));
    empty={};empty.explicitly_empty=true;
    assert(AlterEgo::CompareEquipmentInfusions(one,{},empty,false)==InfusionMatchVerdict::Different);
    assert(AlterEgo::SocketEvidence::UpgradesComplete(empty));
    return 0;
}
