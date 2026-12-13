#include "../src/EquipmentChoiceCore.h"
#include "../src/AE2WeaponType.h"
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
    assert(!PlanWeaponChange("WeaponB2","Sword","Harpoon",true).changed);
    assert(!PlanWeaponChange("WeaponB1","Sword","Unknown",true).changed);
    assert(!PlanWeaponChange("WeaponB1","Sword","Trident",true).changed);
    assert(PlanWeaponChange("WeaponB1","Sword","Harpoon",false).displacedOffhand=="WeaponB2");
    using AlterEgo::AE2::WeaponTypeToId;
    using AlterEgo::AE2::WeaponTypeFromId;
    assert(WeaponTypeToId("Harpoon")==265&&WeaponTypeToId("Spear")==265);
    assert(std::string(WeaponTypeFromId(WeaponTypeToId("Harpoon")))=="Spear");
    assert(WeaponTypeToId("LongBow")==35&&WeaponTypeToId("ShortBow")==107);
    assert(!WeaponTypeToId("Speargun")&&!WeaponTypeToId("Trident")&&!WeaponTypeToId("Unknown"));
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
    using AlterEgo::EquipmentChoice::ExactSkinMatchesSlot;
    using AlterEgo::EquipmentChoice::ExactItemMatchesSlot;
    assert(ExactSkinMatchesSlot("Helm","","Engineer","Armor","Helm","Clothing"));
    assert(!ExactSkinMatchesSlot("Coat","","Engineer","Armor","Helm","Clothing"));
    assert(!ExactItemMatchesSlot("Helm","","Engineer","Armor","Helm","Clothing"));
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
    using AlterEgo::EquipmentChoice::VerifiedTwoHandedMainForOffhand;
    struct Qualified {uint32_t id;int64_t verified_at;std::string type;nlohmann::json details;};
    Qualified two{1,1,"Weapon",{{"type","Harpoon"}}};
    assert(VerifiedTwoHandedMainForOffhand("WeaponB2",1,two));
    assert(VerifiedTwoHandedMainForOffhand("WeaponA2",1,two));
    assert(!VerifiedTwoHandedMainForOffhand("WeaponB1",1,two));
    assert(!VerifiedTwoHandedMainForOffhand("WeaponAquaticA",1,two));
    assert(!VerifiedTwoHandedMainForOffhand("WeaponB2",2,two));
    two.verified_at=0;
    assert(!VerifiedTwoHandedMainForOffhand("WeaponB2",1,two));
    two.verified_at=1;two.details["type"]="Pistol";
    assert(!VerifiedTwoHandedMainForOffhand("WeaponB2",1,two));
    two.details["type"]="Trident";
    assert(!VerifiedTwoHandedMainForOffhand("WeaponB2",1,two));
    two.details["type"]="Spear";
    assert(VerifiedTwoHandedMainForOffhand("WeaponB2",1,two));
    two.details["type"]=17;
    assert(!VerifiedTwoHandedMainForOffhand("WeaponB2",1,two));
    return 0;
}
