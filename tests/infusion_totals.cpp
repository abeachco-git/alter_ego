#include "../src/InfusionTotalsCore.h"
#include "../src/TooltipCore.h"
#include <cassert>
using namespace AlterEgo;
int case_infusion_totals(int, char**) {
    assert(TooltipCore::InfusionCountLabel(0,1,true)=="Infusions (0 / 1)");
    assert(TooltipCore::InfusionCountLabel(1,2,true)=="Infusions (1 / 2)");
    assert(TooltipCore::InfusionCountLabel(0,1,false)=="Infusions (not reported; 1 socket)");
    assert(TooltipCore::InfusionCountLabel(1,2,false)=="Infusions (1 recorded / 2)");
    assert(TooltipCore::InfusionCountLabel(0,std::nullopt,false)=="Infusions (not reported)");
    assert(AgonyRequirement(162) == 150);
    assert(AgonyRequirement(135) == 135);
    assert(AgonyRequirement(-1) == 0);
    assert(ParseAgonyResistance("+9 Agony Resistance") == 9);
    assert(ParseAgonyResistance("Grants +12 Agony Resistance") == 12);
    assert(ParseAgonyResistance("Agony Infusion +9") == 9);
    assert(ParseAgonyResistance("Power +5") == 0);
    InfusionSummary saved{true, true, 162, {{"Power", 25}, {"Precision", 20}}};
    InfusionSummary live{true, true, 150, {{"Power", 25}, {"Precision", 15}}};
    auto warnings = CompareInfusionTotals(saved, live);
    assert(warnings.size() == 1 && warnings[0].attribute == "Precision");
    live.agonyResistance = 149;
    warnings = CompareInfusionTotals(saved, live);
    assert(warnings.size() == 2 && warnings[0].attribute == "Agony Resistance");
    saved.agonyResistance = 135; live.agonyResistance = 135;
    live.stats["Precision"] = 20;
    assert(CompareInfusionTotals(saved, live).empty());
    saved.present = false;
    assert(CompareInfusionTotals(saved, live).empty());
    saved.present = true; saved.complete = false;
    assert(CompareInfusionTotals(saved, live).empty());
    struct Slot { bool infusion_snapshot=false; std::string infusion,weapon_type;
        uint32_t item_id=0; std::vector<uint32_t> infusion_ids; std::vector<std::string> infusion_attributes; };
    struct Build { bool infusion_summary_present=false; int infusion_ar_total=0;
        std::map<std::string,int> infusion_stat_totals; std::vector<int> infusion_totals;
        std::map<std::string,Slot> gear; };
    Build b;
    assert(GetInfusionMode(b)==InfusionMode::Slots);
    b.gear["Helm"].infusion_ids={123};b.gear["Helm"].item_id=42;
    b.gear["HelmAquatic"].infusion_attributes={"Power"};
    auto before=b;
    b.infusion_summary_present=true;
    assert(GetInfusionMode(b)==InfusionMode::Conflict);
    ForgetAggregateInfusions(b);
    assert(GetInfusionMode(b)==InfusionMode::Slots);
    assert(!SetNumericInfusionTotals(b,{true,false,0,{}}));
    assert(b.gear["Helm"].infusion_ids[0]==123);
    assert(SetNumericInfusionTotals(b,{true,true,9,{{"Power",5}}}));
    assert(GetInfusionMode(b)==InfusionMode::Totals);
    assert(b.gear["Helm"].item_id==42&&b.gear["Helm"].infusion_ids.empty());
    assert(b.gear["HelmAquatic"].infusion_attributes.empty());
    RestoreSlotInfusions(b,before);
    assert(GetInfusionMode(b)==InfusionMode::Slots&&b.gear["Helm"].infusion_ids[0]==123);
    b.gear["Helm"].item_id=43;b.gear.erase("HelmAquatic");
    RestoreSlotInfusions(b,before);
    assert(b.gear["Helm"].infusion_ids.empty()&&!b.gear.count("HelmAquatic"));
    b.infusion_totals={1};b.gear["Helm"].infusion_snapshot=true;
    assert(GetInfusionMode(b)==InfusionMode::Conflict);
    using C=InfusionConfiguration;
    assert(InfusionSlotInConfiguration("Helm",C::LandA));
    assert(!InfusionSlotInConfiguration("Helm",C::WaterA));
    assert(InfusionSlotInConfiguration("HelmAquatic",C::WaterA));
    assert(!InfusionSlotInConfiguration("HelmAquatic",C::LandB));
    assert(InfusionSlotInConfiguration("Ring1",C::WaterB));
    assert(!InfusionSlotInConfiguration("WeaponA1",C::LandB));
    assert(!InfusionSlotInConfiguration("WeaponAquaticA",C::WaterB));
    assert(InfusionSlotInConfiguration("AquaticB",C::WaterB));
    assert(!InfusionSlotInConfiguration("Amulet",C::LandA));
    auto configurations=InfusionConfigurations([](const std::string& slot){
        return slot=="WeaponB1"||slot=="WeaponAquaticB";
    });
    assert((configurations==std::vector<C>{C::LandB,C::WaterB}));
    // The shared production collector preserves positive lower bounds,
    // distinguishes explicit zero from unavailable, and rejects ambiguity.
    struct Item {uint32_t id=0;bool explicitly_empty=false,infusions_observed=false;
        std::vector<uint32_t> infusions;};
    struct Resolution {const Item* item=nullptr;bool ambiguous=false,physicalOnly=false;};
    std::map<std::string,Item> equipment{{"Ring1",{42,false,false,{7}}}};
    const auto resolve=[&](const char* slot)->Resolution{
        const auto it=equipment.find(slot);
        return it==equipment.end()?Resolution{}:Resolution{&it->second};
    };
    const auto noSockets=[](const Item& item){return item.id==99;};
    auto observed=CollectLiveInfusionInputs(C::LandA,true,resolve,noSockets);
    assert(!observed.complete&&observed.ids==std::vector<uint32_t>{7});
    equipment["Ring1"].infusions_observed=true;
    observed=CollectLiveInfusionInputs(C::LandA,true,resolve,noSockets);
    assert(observed.complete&&observed.ids==std::vector<uint32_t>{7});
    assert(!CollectLiveInfusionInputs(C::LandA,false,resolve,noSockets).complete);
    equipment["Ring1"]={42,false,false,{}};
    assert(!CollectLiveInfusionInputs(C::LandA,true,resolve,noSockets).complete);
    auto retrievedEmpty=CollectLiveInfusionInputs(C::LandA,true,resolve,noSockets,true);
    assert(retrievedEmpty.complete&&retrievedEmpty.ids.empty());
    assert(!CollectLiveInfusionInputs(C::LandA,false,resolve,noSockets,true).complete);
    equipment["Ring1"].infusions={7};
    auto retrievedOne=CollectLiveInfusionInputs(C::LandA,true,resolve,noSockets,true);
    assert(retrievedOne.complete&&retrievedOne.ids==std::vector<uint32_t>{7});
    equipment["Ring1"].infusions={0};
    assert(!CollectLiveInfusionInputs(C::LandA,true,resolve,noSockets,true).complete);
    equipment["Ring1"].infusions.clear();
    equipment["Ring1"].infusions_observed=true;
    observed=CollectLiveInfusionInputs(C::LandA,true,resolve,noSockets);
    assert(observed.complete&&observed.ids.empty());
    equipment["Ring1"].infusions_observed=false;
    equipment["Ring1"].explicitly_empty=true;
    observed=CollectLiveInfusionInputs(C::LandA,true,resolve,noSockets);
    assert(observed.complete&&observed.ids.empty());
    equipment["Ring1"]={99,false,false,{}};
    assert(CollectLiveInfusionInputs(C::LandA,true,resolve,noSockets).complete);
    assert(!CollectLiveInfusionInputs(C::LandA,true,[&](const char* slot){
        return std::string(slot)=="Ring1"?Resolution{nullptr,true,false}:resolve(slot);
    },noSockets).complete);
    // Explicit rows, including explicit emptiness and qualified zero sockets,
    // prove the selected configuration without manufacturing a full-tab stamp.
    std::map<std::string,Item> explicitRows;
    for(const auto* slot:{"Helm","Shoulders","Coat","Gloves","Leggings","Boots",
        "Backpack","Accessory1","Accessory2","Ring1","Ring2","WeaponA1","WeaponA2"})
        explicitRows[slot]={0,true,false,{}};
    explicitRows["Ring1"]={42,false,true,{7}};
    explicitRows["WeaponA1"]={99,false,false,{}};
    const auto exact=[&](const char* slot)->Resolution{
        auto it=explicitRows.find(slot);
        return it==explicitRows.end()?Resolution{}:Resolution{&it->second};
    };
    observed=CollectLiveInfusionInputs(C::LandA,false,exact,noSockets);
    assert(observed.complete&&observed.ids==std::vector<uint32_t>{7});
    explicitRows.erase("WeaponA2");
    assert(!CollectLiveInfusionInputs(C::LandA,false,exact,noSockets).complete);
    explicitRows["WeaponA2"]={0,true,false,{}};
    explicitRows["Ring1"].infusions_observed=false;
    observed=CollectLiveInfusionInputs(C::LandA,false,exact,noSockets);
    assert(!observed.complete&&observed.ids==std::vector<uint32_t>{7});
    InfusionSummary partial{true,true,9,{},false};
    assert(!SetNumericInfusionTotals(b,partial));
    assert(!MinimumInfusionSummary(live,partial).observationsComplete);
    saved.complete=true;saved.agonyResistance=150;
    assert(CompareInfusionTotals(saved,partial).empty());
    Build onlyEnrichment;
    onlyEnrichment.gear["Amulet"].infusion_ids={100};
    onlyEnrichment.infusion_summary_present=true;
    assert(GetInfusionMode(onlyEnrichment)==InfusionMode::Totals);
    ForgetSlotInfusions(onlyEnrichment);
    assert(onlyEnrichment.gear["Amulet"].infusion_ids[0]==100);
    return 0;
}
