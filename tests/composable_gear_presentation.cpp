#include "../src/ComposableGearPresentation.h"
#include "../src/TooltipCore.h"
#include "../src/ReferenceExtras.h"
#include <cassert>
#include <iostream>

using namespace AlterEgo::Composable;
int case_composable_gear_presentation(int, char**) {
    using namespace AlterEgo::TooltipCore;
    assert(EntityName("Known","Stored")=="Known");
    assert(EntityName("","Stored")=="Stored");
    assert(EntityName("").empty());
    assert(std::string(FriendlyAttribute("Healing"))=="Healing Power");
    assert(std::string(FriendlyAttribute("HealingPower"))=="Healing Power");
    assert(DyeName(0,"")=="Empty"&&DyeName(1,"")=="Dye Remover"&&DyeName(2,"").empty());
    const Json gear = {
        {"FutureSlot", {{"extension", "keep"}}},
        {"Ring2", {{"stat_name", "Berserker"}, {"stat_id", 1130}, {"item_id", 23}}},
        {"Helm", {{"item_id", 123}, {"stat_name", "Ritualist"}, {"future", 7}}},
        {"WeaponB1", {{"weapon_type", "Greatsword"}, {"item_id", 456}}}
    };
    const Json before = gear;
    const auto order = Presentation::SortedGearSlots(gear);
    assert((order == std::vector<std::string>{"Helm", "WeaponB1", "Ring2", "FutureSlot"}));
    assert(Presentation::SortedGearSlots(Json::array()).empty());
    const auto helm = Presentation::GearSlotSummary("armor", gear.at("Helm"));
    assert(helm.find("#123") != std::string::npos && helm.find("Ritualist") != std::string::npos);
    const auto weapon = Presentation::GearSlotSummary("weapons", gear.at("WeaponB1"));
    assert(weapon.find("#456") != std::string::npos && weapon.find("Greatsword") != std::string::npos);
    const auto ring = Presentation::GearSlotSummary("trinkets", gear.at("Ring2"));
    assert(ring.find("#23") != std::string::npos && ring.find("Berserker") != std::string::npos);
    const auto unknown = Presentation::GearSlotSummary("armor", gear.at("FutureSlot"));
    const auto empty = Presentation::GearSlotSummary("armor", Json::object());
    assert(!unknown.empty() && !empty.empty() && unknown != empty);
    assert(Presentation::GearSlotSummary("runes", Json{{"rune_id", 777}}).find("#777") != std::string::npos);
    const auto sigils = Presentation::GearSlotSummary("sigils", Json{{"sigil_id", 1}, {"sigil2", "Sigil of Force"}});
    assert(sigils.find("#1") != std::string::npos && sigils.find("Sigil of Force") != std::string::npos);
    const Json captured = {{"infusion_ids", Json::array({11, 12})}, {"infusion_snapshot", true}};
    auto uncaptured = captured;
    uncaptured["infusion_snapshot"] = false;
    const auto infusions = Presentation::GearSlotSummary("infusions", captured);
    assert(infusions.find("2") != std::string::npos);
    assert(infusions != Presentation::GearSlotSummary("infusions", uncaptured));
    assert(Presentation::GearSlotSummary("infusions",Json{{"infusion_attributes",Json::array({"Power","Precision"})}}).find("2 infusion positions")!=std::string::npos);
    assert(Presentation::GearSlotSummary("weapons", Json("unexpected")).find("preserved") != std::string::npos);
    assert(Presentation::GearSlotSummary("armor", Json("unexpected")) != empty);
    assert(gear == before);
    const Json component={{"gear",{{"Helm",{{"item_id",123},{"stat_id",999},{"rune_id",7},{"infusion_ids",Json::array({4,4,0,-1,4294967296ull,"9"})},{"sigil_id",2},{"future_item_id",12}}}}},{"rune_id",7}};
    assert((Presentation::ComponentItemIds("armor",component)==std::vector<uint32_t>{123}));
    assert((Presentation::ComponentItemIds("aquatic",component)==std::vector<uint32_t>{2,4,7,123}));
    assert((Presentation::ComponentItemIds("runes",component)==std::vector<uint32_t>{7}));
    assert(Presentation::ComponentItemIds("skills",component).empty());
    assert((Presentation::ComponentItemIds("infusions",Json{{"infusion_totals",Json::array({Json{{"item_id",6}},Json{{"item_id",-6}},Json{{"item_id",0}}})}})==std::vector<uint32_t>{6}));
    const Json details={{"type","Harpoon"},{"weight_class","Heavy"},{"defense",42},{"min_power",10},{"max_power",20},{"infix_upgrade",{{"attributes",Json::array({Json{{"attribute","CritDamage"},{"modifier",5}},Json{{"attribute","Power"},{"modifier",-2}},Json{{"attribute","Unknown"},{"modifier",18446744073709551615ull}},Json{{"attribute","Bad"},{"modifier","9"}}})},{"buff",{{"description","Buff"}}}}},{"bonuses",Json::array({"First",nullptr,"Third"})}};
    auto lines=ItemDefinitionLines("Weapon","Exotic","Description",details);
    auto contains=[&](const std::string& expected){for(const auto& line:lines)if(line.text==expected)return true;return false;};
    assert(contains("Heavy Spear")&&contains("Defense: 42")&&contains("Weapon Strength: 10 - 20"));
    assert(contains("+5 Ferocity")&&contains("-2 Power")&&contains("Buff")&&contains("(3): Third")&&contains("Description"));
    assert(lines.size()==10);
    const std::string runeDescription="<c=@flavor>Element: Potence</c><br>Double-click to apply to a piece of armor.";
    const std::string infusionDescription="Double-click to apply to an unused infusion slot. Used by artificers to craft more powerful agony infusions.";
    lines=ItemDefinitionLines("UpgradeComponent","Exotic",runeDescription,details);
    assert(contains(runeDescription)&&contains("Fixed definition attributes"));
    lines=ItemDefinitionLines("UpgradeComponent","Exotic",runeDescription,details,ItemAttributes|ItemEffects|ItemDescription,ItemContext::InstalledUpgrade);
    assert(!contains(runeDescription)&&!contains("Fixed definition attributes"));
    assert(contains("+5 Ferocity")&&contains("-2 Power")&&contains("Buff")&&contains("(3): Third"));
    const Json infusion={{"type","Infusion"},{"infix_upgrade",{{"attributes",Json::array({Json{{"attribute","ConditionDamage"},{"modifier",5}},Json{{"attribute","AgonyResistance"},{"modifier",9}}})},{"buff",{{"description","<c=@x>+5 Condition Damage</c><br>+9 Agony Resistance"}}}}}};
    lines=ItemDefinitionLines("UpgradeComponent","Ascended","+5 Condition Damage\n+9 Agony Resistance",infusion,ItemAttributes|ItemEffects|ItemDescription,ItemContext::InstalledUpgrade);
    assert(lines.size()==2&&contains("+5 Condition Damage")&&contains("+9 Agony Resistance"));
    const auto whitespace=CompactInstalledLines({{ItemAttributes,"+5 Precision"},{ItemEffects,"<c=@x> +5  Precision </c>"}});
    assert(whitespace.size()==1&&whitespace[0].text=="+5 Precision");
    std::map<std::string,int64_t> subtotal;assert(AccumulateFlatBonuses(subtotal,lines,3));
    assert(subtotal.at("Condition Damage")==15&&subtotal.at("Agony Resistance")==27);
    const auto conflict=CompactInstalledLines({{ItemAttributes,"+5 Power"},{ItemEffects,"+7 Power\n+5 Power"},{ItemDescription,"While above 90% health, +5 Power"}});
    assert(conflict.size()==3&&conflict.back().text=="While above 90% health, +5 Power");
    const auto beforeTotal=subtotal;assert(!AccumulateFlatBonuses(subtotal,conflict,2)&&subtotal==beforeTotal);
    using K=AlterEgo::TooltipCore::UpgradeKind;
    const auto grouped=GroupUpgrades({{K::Infusion,9,"A",{}},{K::Infusion,9,"A",{}},{K::Infusion,9,"A","Power"},{K::Infusion,0,"A",{}},{K::Infusion,0,"A",{}},{K::Sigil,9,"A",{}}});
    assert(grouped.size()==5&&grouped[0].count==2&&grouped[1].count==1&&grouped[2].count==1&&grouped[4].entry.kind==K::Sigil);
    assert(DefinitionInfusionSlots(Json{{"infusion_slots",Json::array({Json{{"flags",Json::array({"Infusion"})}},Json{{"flags",Json::array({"Infusion"})}}})}})==2);
    assert(!DefinitionInfusionSlots(Json{{"infusion_slots",Json::array({Json{{"flags",Json::array({"Enrichment"})}}})}}));
    assert(!DefinitionInfusionSlots(Json::object()));
    assert(UnusedSocketCount(1,0,true)==1); // empty one-handed weapon or armor
    assert(UnusedSocketCount(2,0,true)==2); // empty two-handed/aquatic weapon
    assert(UnusedSocketCount(2,1,true)==1);
    assert(UnusedSocketCount(2,2,true)==0);
    assert(UnusedSocketCount(2,0,false)==0); // incomplete Live observation
    assert(UnusedSocketCount(1,2,true)==0); // contradictory capacity
    assert(UnusedSocketCount(std::nullopt,0,true)==0);
    assert(UnusedSocketCount(0,0,true)==0);
    const Json enrich={{"infusion_slots",Json::array({Json{{"flags",Json::array({"Enrichment"})}}})}};
    assert(DefinitionEnrichmentSlots(enrich)==1);
    assert(!DefinitionEnrichmentSlots(Json{{"infusion_slots",Json::array({Json{{"flags",Json::array({"Infusion"})}}})}}));
    assert(!DefinitionEnrichmentSlots(Json::object()));
    assert(HasSelectableStats(Json{{"stat_choices",Json::array({1,2})}}));
    assert(!HasSelectableStats(Json{{"stat_choices",Json::array({0})}}));
    assert(!HasSelectableStats(Json::object()));
    assert(InstalledUpgradeDescription(infusionDescription).empty());
    assert(InstalledUpgradeDescription("Gain 10% damage. "+infusionDescription+" Retain this effect.")=="Gain 10% damage.   Retain this effect.");
    assert(InstalledUpgradeDescription("Double-click to activate a unique effect.")=="Double-click to activate a unique effect.");
    assert(InstalledUpgradeDescription("Element: Unknown<br>Gain a boon.")=="Element: Unknown\nGain a boon.");
    const std::string cosmetic="Alters the energy color of the right Eikasia, Mists-Grasper hand.";
    const std::string aura="Infuses character with a cosmic aura.";
    const std::string forge="Stats may be changed in the Mystic Forge.";
    const std::string enrichment="Double-click to apply to an unused enrichment slot.";
    for(const auto& prose:{cosmetic,aura,forge,enrichment}){
        assert(InstalledUpgradeDescription(prose).empty());
        lines=ItemDefinitionLines("UpgradeComponent","Ascended",prose,Json::object(),ItemDescription);
        assert(contains(prose));
        lines=ItemDefinitionLines("UpgradeComponent","Ascended",prose,Json::object(),ItemDescription,ItemContext::InstalledUpgrade);
        assert(lines.empty());
    }
    auto cosmeticBuff=infusion;
    cosmeticBuff["infix_upgrade"]["buff"]["description"]=cosmetic+"<br>+9 Agony Resistance";
    lines=ItemDefinitionLines("UpgradeComponent","Ascended",aura,cosmeticBuff,ItemAttributes|ItemEffects|ItemDescription,ItemContext::InstalledUpgrade);
    assert(lines.size()==2&&contains("+5 Condition Damage")&&contains("+9 Agony Resistance"));
    std::map<std::string,int64_t> cleanTotal;assert(AccumulateFlatBonuses(cleanTotal,lines,1));
    assert(cleanTotal.at("Agony Resistance")==9);
    lines=ItemDefinitionLines("UpgradeComponent","Ascended",aura,cosmeticBuff,ItemAll);
    assert(contains(aura)&&contains(cosmetic+"<br>+9 Agony Resistance"));
    const std::string ringFlavor="Swirls around your finger, a constant reminder of the impact an individual can have.";
    lines=ItemDefinitionLines("Trinket","Legendary",ringFlavor,Json::object(),ItemDescription,ItemContext::ConfiguredEquipment);
    assert(lines.empty());
    lines=ItemDefinitionLines("Trinket","Legendary",ringFlavor,Json::object(),ItemDescription);
    assert(contains(ringFlavor));
    lines=ItemDefinitionLines("Armor","Exotic","<c=@flavor>A forgotten hero.</c><br>While in combat, gain a boon.",details,ItemCombat|ItemEffects|ItemDescription,ItemContext::ConfiguredEquipment);
    assert(contains("While in combat, gain a boon.")&&contains("Buff")&&contains("Defense: 42")&&!contains("A forgotten hero."));
    lines=ItemDefinitionLines("Relic","Exotic","After using a healing skill, gain might.",Json::object(),ItemDescription,ItemContext::InstalledUpgrade);
    assert(contains("After using a healing skill, gain might."));
    lines=ItemDefinitionLines("Weapon","Exotic","Unclassified description.",Json::object(),ItemDescription,ItemContext::ConfiguredEquipment);
    assert(contains("Unclassified description."));
    lines=ItemDefinitionLines("Relic","Legendary","Misleading effect",details,ItemEffects|ItemDescription,ItemContext::InstalledUpgrade);
    assert(lines.size()==1&&contains("Selected relic effect unavailable.")&&!contains("Misleading effect")&&!contains("Buff"));
    lines=ItemDefinitionLines("Relic","Legendary","Physical definition effect",details,ItemEffects|ItemDescription,ItemContext::InstalledUpgrade,true);
    assert(lines.empty());
    lines=ItemDefinitionLines("Weapon","Exotic","Description",details,ItemCombat);
    assert(lines.size()==2&&!contains("Fixed definition attributes"));
    lines=ItemDefinitionLines("Relic","Legendary","Misleading effect",details,ItemEffects|ItemDescription);
    assert(lines.size()==1&&!contains("Misleading effect")&&!contains("Buff"));
    lines=ItemDefinitionLines("Armor","Rare","",Json{{"defense","bad"},{"min_power",9},{"max_power",2}},ItemCombat|ItemAttributes);
    assert(lines.empty());
    const auto extras=AlterEgo::ReferenceExtras::ProjectItem(Json{{"level",80},{"vendor_value",0},{"restrictions",Json::array({"Human","Norn"})},{"flags",Json::array({"NoSell"})}});
    auto acquisition=ItemAcquisitionLines(extras);
    assert(EquipmentIdentityLine("Legendary",{{ItemType,"Back"},{ItemAcquisition,"Item level: 80"},
        {ItemAcquisition,"Restrictions: Ranger"}})=="Legendary Back | Lv80");
    assert(EquipmentIdentityLine("",{{ItemType,"Sword"}})=="Sword");
    assert(EquipmentIdentityLine("Ascended",{})=="Ascended");
    assert(acquisition.size()==2&&acquisition[0].text=="Item level: 80"&&acquisition[1].text=="Restrictions: Human, Norn");
    assert(VendorValue(extras)==0&&!VendorValue(extras,true));
    assert(VendorValue(Json{{"vendor_value",240u}})==240);
    assert(!VendorValue(Json::object())&&!VendorValue(Json{{"vendor_value",-1}})&&!VendorValue(Json{{"vendor_value",4294967296ull}}));
    assert(ItemAcquisitionLines(Json::object()).empty());
    assert(ItemAcquisitionLines(Json{{"restrictions",Json::array()}}).empty());
    assert(extras.at("flags")==Json::array({"NoSell"})); // storage retains flags; presentation stays unchanged
    const auto raw=Json{{"id",161},{"name","Stat"},{"attributes",Json::array({Json{{"attribute","Power"},{"multiplier",0.35},{"value",0}},Json{{"attribute","Precision"},{"multiplier",0.25},{"value",0}}})}};
    const auto stat=AlterEgo::ReferenceExtras::StatObservation(raw);
    assert(stat["attributes"]==Json::array({"Power","Precision"}));
    const Json physical={{"attribute_adjustment",341.44},{"stat_choices",Json::array({161,162})}};
    assert((CalculatedStatLines(physical,161,stat["formulas"])==std::vector<std::string>{"+120 Power","+85 Precision"}));
    assert(CalculatedStatLines(physical,163,stat["formulas"]).empty());
    assert(CalculatedStatLines(Json{{"attribute_adjustment",341.44},{"infix_upgrade",{{"id",161}}}},161,stat["formulas"]).size()==2);
    assert(CalculatedStatLines(Json{{"infix_upgrade",{{"id",161}}}},161,stat["formulas"]).empty());
    assert(CalculatedStatLines(physical,161,Json()).empty());
    assert(FixedStatId(Json{{"infix_upgrade",{{"id",4294967297ull}}}})==0);
    assert(FixedStatId(Json{{"infix_upgrade",{{"id",161}}},{"stat_choices",Json::array({161,162})}})==0);
    auto partial=raw;partial["attributes"][0].erase("value");assert(!AlterEgo::ReferenceExtras::StatObservation(partial).contains("formulas"));
    auto malformed=raw;malformed["attributes"][0]["value"]="3";
    bool rejected=false;try{AlterEgo::ReferenceExtras::StatObservation(malformed);}catch(...){rejected=true;}assert(rejected);
    lines=ItemDefinitionLines("Tool","Basic","",Json{{"type","Salvage"},{"charges",25}},ItemUtility);
    assert(lines.size()==1&&contains("Definition charges: 25"));
    lines=ItemDefinitionLines("Bag","Basic","",Json{{"size",20}},ItemUtility);assert(contains("Capacity: 20 slots"));
    const Json bagDetails={{"size",20}};
    const auto bagLines=[&](const std::string& name,const std::string& description,const Json& data=Json{{"size",20}},std::optional<uint32_t> observed=std::nullopt){
        return ItemDefinitionLines("Bag","Basic",description,data,ItemAll,ItemContext::Standalone,false,name,observed);
    };
    lines=bagLines("20 Slot Gossamer Bag","20 Slots");assert(lines.size()==1&&contains("Bag"));
    lines=bagLines("20 Slot Invisible Bag","20 Slots. Items will not move.");assert(lines.size()==2&&contains("Items will not move.")&&!contains("Capacity: 20 slots"));
    lines=bagLines("Custom Coin Purse","20 Slots<br><c=@flavor>Flavor text.</c>");assert(lines.size()==3&&contains("Capacity: 20 slots")&&contains("Flavor text."));
    lines=bagLines("Custom Bag","20 Slots",Json::object(),20);assert(lines.size()==2&&contains("Capacity: 20 slots"));
    lines=bagLines("Custom Bag","20 Slots",Json::object());assert(contains("20 Slots")&&!contains("Capacity: 20 slots"));
    lines=bagLines("18 Slot Bag","18 Slots",bagDetails);assert(contains("Capacity: 20 slots")&&contains("18 Slots"));
    assert(!BagNameStatesCapacity("120 Slot Bag",20)&&!BagNameStatesCapacity("20 Slotting Bag",20));
    assert(BagNameStatesCapacity("Reinforced 20-slot Bag",20));
    assert(BagDescriptionWithoutCapacity("20 Slots may be reserved.",20)=="20 Slots may be reserved.");
    assert(ItemAcquisitionLines(Json{{"level",0u}},true).empty()&&!ItemAcquisitionLines(Json{{"level",80u}},true).empty());
    lines=ItemDefinitionLines("Armor","Rare","",Json{{"infusion_slots",Json::array()}},ItemUtility);assert(contains("Infusion slots: 0"));
    lines=ItemDefinitionLines("Armor","Legendary","",Json{{"infusion_slots",Json::array({Json::object()})}},ItemUtility);assert(contains("Infusion slots: 1"));
    assert((Presentation::ComponentStatIds("armor",component)==std::vector<uint32_t>{999}));
    assert(Presentation::ComponentStatIds("runes",component).empty());
    std::cout << "Composable gear presentation PASS\n";
    return 0;
}
