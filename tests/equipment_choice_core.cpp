#include "../src/EquipmentChoiceCore.h"
#include <cassert>
#include <nlohmann/json.hpp>
int case_equipment_choice_core(int, char**) {
    using AlterEgo::EquipmentChoice::WeaponEligible;
    assert(WeaponEligible("WeaponA1", true, false, false));
    assert(WeaponEligible("WeaponB1", false, false, true));
    assert(!WeaponEligible("WeaponA1", false, true, false));
    assert(!WeaponEligible("WeaponB2", true, false, false));
    assert(!WeaponEligible("WeaponA2", false, false, true));
    assert(WeaponEligible("WeaponA2", false, true, false));
    assert(WeaponEligible("AquaticA", false, false, false));
    using AlterEgo::EquipmentChoice::WeaponTypeEligible;
    assert(WeaponTypeEligible("WeaponAquaticA","Harpoon",false,false,false));
    assert(!WeaponTypeEligible("WeaponAquaticB","Sword",true,true,false));
    assert(!WeaponTypeEligible("WeaponA1","Trident",false,false,true));
    assert(WeaponTypeEligible("WeaponA1","Spear",false,false,true));
    for(const auto* spear:{"Harpoon","Spear"}){
        assert(WeaponTypeEligible("WeaponB1",spear,false,false,true));
        assert(WeaponTypeEligible("WeaponAquaticB",spear,false,false,true));
        assert(!WeaponTypeEligible("WeaponB2",spear,false,false,true));
    }
    assert(!WeaponTypeEligible("WeaponB1","Speargun",false,false,true));
    assert(WeaponTypeEligible("WeaponAquaticB","Speargun",false,false,true));
    assert(WeaponEligible("FutureSlot", false, false, false));
    using AlterEgo::EquipmentChoice::PlanWeaponChange;
    assert(!PlanWeaponChange("WeaponA1","Spear","Spear",true).changed);
    assert(!PlanWeaponChange("WeaponB1","Harpoon","Spear",true).changed);
    const auto land=PlanWeaponChange("WeaponA1","Sword","Spear",true);
    assert(land.changed&&!land.trimToOne&&land.displacedOffhand=="WeaponA2");
    const auto water=PlanWeaponChange("WeaponAquaticA","Trident","Harpoon",false);
    assert(water.changed&&!water.trimToOne&&water.displacedOffhand.empty());
    const auto single=PlanWeaponChange("WeaponB1","Greatsword","Sword",false);
    assert(single.changed&&single.trimToOne&&single.displacedOffhand.empty());
    // The exact item picker and final selection use this same typed
    // definition check. Names alone and unqualified variants never authorize a slot.
    using AlterEgo::EquipmentChoice::ExactItemDefinitionMatchesSlot;
    struct Definition {std::string type;nlohmann::json details;};
    const Definition light{"Armor",{{"type","Helm"},{"weight_class","Light"}}};
    const Definition heavy{"Armor",{{"type","Helm"},{"weight_class","Heavy"}}};
    const Definition malformed{"Armor",{{"type",17},{"weight_class","Light"}}};
    const Definition aqua{"Weapon",{{"type","Trident"}}};
    const Definition sword{"Weapon",{{"type","Sword"}}};
    assert(ExactItemDefinitionMatchesSlot("Helm","","Necromancer",light));
    assert(!ExactItemDefinitionMatchesSlot("Helm","","Necromancer",heavy));
    assert(!ExactItemDefinitionMatchesSlot("Helm","","Necromancer",malformed));
    assert(!ExactItemDefinitionMatchesSlot("Shoulders","","Necromancer",light));
    assert(ExactItemDefinitionMatchesSlot("WeaponAquaticA","Trident","Necromancer",aqua));
    assert(!ExactItemDefinitionMatchesSlot("WeaponA1","Trident","Necromancer",aqua));
    assert(!ExactItemDefinitionMatchesSlot("WeaponAquaticA","Sword","Necromancer",sword));
    const Definition spear{"Weapon",{{"type","Harpoon"}}};
    const Definition gun{"Weapon",{{"type","Speargun"}}};
    for(const auto* alias:{"Harpoon","Spear"}){
        assert(ExactItemDefinitionMatchesSlot("WeaponB1",alias,"Engineer",spear));
        assert(ExactItemDefinitionMatchesSlot("WeaponAquaticB",alias,"Engineer",spear));
        assert(!ExactItemDefinitionMatchesSlot("WeaponB2",alias,"Engineer",spear));
        assert(!ExactItemDefinitionMatchesSlot("WeaponB1",alias,"Engineer",gun));
    }
    assert(!ExactItemDefinitionMatchesSlot("WeaponB1","Speargun","Engineer",gun));
    assert(ExactItemDefinitionMatchesSlot("WeaponAquaticB","Speargun","Engineer",gun));
    return 0;
}
