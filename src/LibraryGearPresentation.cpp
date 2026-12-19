#include "UIControls.h"
#include <windows.h>
#include <algorithm>
#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>
#include "GW2API.h"
#include "LibraryEditorPresentation.h"
#include "EquipmentChoiceCore.h"
#include "GearEditCore.h"
#include "PublicCatalog.h"
#include "SearchCore.h"
#include "IconManager.h"
#include "InfusionTotalsView.h"
#include "AddonShared.h"
#include "ItemPresentation.h"
#include "TooltipCore.h"
#include "CatalogPresentation.h"

namespace AlterEgo::LibraryView {
// =========================================================================
// Gear Customization Helpers
// =========================================================================

// Friendly attribute name mapping
static const char* FriendlyAttrName(const std::string& attr) {return AlterEgo::UI::FriendlyAttribute(attr);}

// Curated rune list (name + item_id (offline bootstrap only)). IDs from GW2 API.
struct RuneEntry { const char* name; uint32_t item_id; };
static const RuneEntry RUNE_LIST[] = {
    {"Superior Rune of the Scholar",      91595},
    {"Superior Rune of the Eagle",        91433},
    {"Superior Rune of Strength",         91423},
    {"Superior Rune of the Dragonhunter", 91432},
    {"Superior Rune of the Berserker",    91397},
    {"Superior Rune of the Thief",        91579},
    {"Superior Rune of the Firebrand",    91538},
    {"Superior Rune of Balthazar",        91513},
    {"Superior Rune of the Trapper",      91508},
    {"Superior Rune of the Afflicted",    91460},
    {"Superior Rune of Tormenting",       91516},
    {"Superior Rune of the Tempest",      91583},
    {"Superior Rune of Surging",          91591},
    {"Superior Rune of the Pack",         91592},
    {"Superior Rune of Vampirism",        91545},
    {"Superior Rune of the Monk",         91501},
    {"Superior Rune of the Water",        91518},
    {"Superior Rune of Durability",       91444},
    {"Superior Rune of the Defender",     91404},
    {"Superior Rune of the Traveler",     91485},
    {"Superior Rune of the Rebirth",      91627},
    {"Superior Rune of the Nightmare",    91410},
    {"Superior Rune of Thorns",           91381},
    {"Superior Rune of the Citadel",      91588},
    {"Superior Rune of Fireworks",        91482},
    {"Superior Rune of the Grove",        91475},
    {"Superior Rune of Sanctuary",        91605},
    {"Superior Rune of Snowfall",         91512},
    {"Superior Rune of the Sunless",      91515},
    {"Superior Rune of Resistance",       91411},
    {"Superior Rune of the Weaver",       91451},
    {"Superior Rune of Scavenging",       91553},
    {"Superior Rune of Antitoxin",        91641},
    {"Superior Rune of the Aristocracy",  91602},
    {"Superior Rune of Rage",             91503},
    // --- Additional runes ---
    {"Superior Rune of Melandru",         24771},
    {"Superior Rune of the Chronomancer", 73399},
    {"Superior Rune of Hoelbrak",         24729},
    {"Superior Rune of Divinity",         24732},
    {"Superior Rune of Dwayna",           24768},
    {"Superior Rune of the Undead",       24757},
    {"Superior Rune of the Ogre",         24756},
    {"Superior Rune of Altruism",         38206},
    {"Superior Rune of the Warrior",      24821},
    {"Superior Rune of the Engineer",     24812},
    {"Superior Rune of Grenth",           24779},
    {"Superior Rune of the Herald",       76100},
    {"Superior Rune of the Dolyak",       24699},
    {"Superior Rune of the Ranger",       24815},
    {"Superior Rune of Leadership",       70600},
    // --- Remaining superior runes ---
    {"Superior Rune of Evasion",          67344},
    {"Superior Rune of Exuberance",       44951},
    {"Superior Rune of Infiltration",     24703},
    {"Superior Rune of Lyssa",            24776},
    {"Superior Rune of Mercy",            24708},
    {"Superior Rune of Nature's Bounty",  81091},
    {"Superior Rune of Orr",              24860},
    {"Superior Rune of Perplexity",       44957},
    {"Superior Rune of Radiance",         67342},
    {"Superior Rune of Rata Sum",         24726},
    {"Superior Rune of Speed",            24720},
    {"Superior Rune of Svanir",           24794},
    {"Superior Rune of the Adventurer",   24830},
    {"Superior Rune of the Air",          24750},
    {"Superior Rune of the Baelfire",     24854},
    {"Superior Rune of the Brawler",      24833},
    {"Superior Rune of the Cavalier",     83367},
    {"Superior Rune of the Centaur",      24788},
    {"Superior Rune of the Daredevil",    72852},
    {"Superior Rune of the Deadeye",      82791},
    {"Superior Rune of the Druid",        70450},
    {"Superior Rune of the Earth",        24744},
    {"Superior Rune of the Elementalist", 24800},
    {"Superior Rune of the Fire",         24747},
    {"Superior Rune of the Flame Legion", 24797},
    {"Superior Rune of the Flock",        24696},
    {"Superior Rune of the Forgeman",     24851},
    {"Superior Rune of the Golemancer",   24785},
    {"Superior Rune of the Guardian",     24824},
    {"Superior Rune of the Holosmith",    82633},
    {"Superior Rune of the Ice",          24753},
    {"Superior Rune of the Krait",        24762},
    {"Superior Rune of the Lich",         24688},
    {"Superior Rune of the Mad King",     36044},
    {"Superior Rune of the Mesmer",       24803},
    {"Superior Rune of the Mirage",       84127},
    {"Superior Rune of the Necromancer",  24806},
    {"Superior Rune of the Privateer",    24782},
    {"Superior Rune of the Reaper",       70829},
    {"Superior Rune of the Renegade",     83502},
    {"Superior Rune of the Revenant",     69370},
    {"Superior Rune of the Scourge",      83663},
    {"Superior Rune of the Scrapper",     71276},
    {"Superior Rune of the Soulbeast",    83964},
    {"Superior Rune of the Spellbreaker", 84749},
    {"Superior Rune of the Stars",        85713},
    {"Superior Rune of the Trooper",      24827},
    {"Superior Rune of the Wurm",         24791},
    {"Superior Rune of the Zephyrite",    88118},
};
static const int RUNE_COUNT = sizeof(RUNE_LIST) / sizeof(RUNE_LIST[0]);

// Curated sigil list (name + item_id (offline bootstrap only)). IDs from GW2 API.
struct SigilEntry { const char* name; uint32_t item_id; };
static const SigilEntry SIGIL_LIST[] = {
    {"Superior Sigil of Force",           91439},
    {"Superior Sigil of Impact",          91405},
    {"Superior Sigil of Accuracy",        91607},
    {"Superior Sigil of the Night",       91389},
    {"Superior Sigil of Undead Slaying",  91524},
    {"Superior Sigil of Demon Slaying",   91431},
    {"Superior Sigil of Air",             91520},
    {"Superior Sigil of Fire",            91559},
    {"Superior Sigil of Earth",           91531},
    {"Superior Sigil of Geomancy",        91552},
    {"Superior Sigil of Doom",            91480},
    {"Superior Sigil of Torment",         91412},
    {"Superior Sigil of Malice",          91478},
    {"Superior Sigil of Smoldering",      91488},
    {"Superior Sigil of Venom",           91532},
    {"Superior Sigil of Agony",           91534},
    {"Superior Sigil of Bursting",        91416},
    {"Superior Sigil of Concentration",   91473},
    {"Superior Sigil of Transference",    91448},
    {"Superior Sigil of Renewal",         91400},
    {"Superior Sigil of Blood",           91604},
    {"Superior Sigil of Strength",        91561},
    {"Superior Sigil of Severance",       91499},
    {"Superior Sigil of Energy",          91441},
    {"Superior Sigil of Paralyzation",    91398},
    {"Superior Sigil of Absorption",      91589},
    {"Superior Sigil of Cleansing",       91548},
    {"Superior Sigil of Draining",        91544},
    {"Superior Sigil of Demons",          91388},
    {"Superior Sigil of Serpent Slaying", 91456},
    // --- Additional sigils ---
    {"Superior Sigil of Battle",          24601},
    {"Superior Sigil of Vision",          24600},
    {"Superior Sigil of Hydromancy",      24597},
    {"Superior Sigil of Nullification",   24572},
    {"Superior Sigil of Bloodlust",       24575},
    {"Superior Sigil of Corruption",      24578},
    {"Superior Sigil of Ice",             24555},
    {"Superior Sigil of Chilling",        24630},
    {"Superior Sigil of Leeching",        24599},
    {"Superior Sigil of Celerity",        24865},
    // --- Remaining superior sigils ---
    {"Superior Sigil of Agility",         72092},
    {"Superior Sigil of Benevolence",     24584},
    {"Superior Sigil of Blight",          67913},
    {"Superior Sigil of Bounty",          81045},
    {"Superior Sigil of Centaur Slaying", 24645},
    {"Superior Sigil of Cruelty",         67341},
    {"Superior Sigil of Debility",        24636},
    {"Superior Sigil of Destroyer Slaying",24654},
    {"Superior Sigil of Dreams",          24681},
    {"Superior Sigil of Elemental Slaying",24661},
    {"Superior Sigil of Frailty",         24567},
    {"Superior Sigil of Frenzy",          82876},
    {"Superior Sigil of Generosity",      38294},
    {"Superior Sigil of Ghost Slaying",   24809},
    {"Superior Sigil of Grawl Slaying",   24648},
    {"Superior Sigil of Hobbling",        24627},
    {"Superior Sigil of Hologram Slaying",91339},
    {"Superior Sigil of Icebrood Slaying",24651},
    {"Superior Sigil of Incapacitation",  67343},
    {"Superior Sigil of Justice",         24678},
    {"Superior Sigil of Karka Slaying",   37912},
    {"Superior Sigil of Life",            24582},
    {"Superior Sigil of Luck",            24591},
    {"Superior Sigil of Mad Scientists",  24672},
    {"Superior Sigil of Mischief",        68436},
    {"Superior Sigil of Momentum",        49457},
    {"Superior Sigil of Ogre Slaying",    24655},
    {"Superior Sigil of Perception",      24580},
    {"Superior Sigil of Peril",           24621},
    {"Superior Sigil of Purity",          24571},
    {"Superior Sigil of Rage",            24561},
    {"Superior Sigil of Rending",         73532},
    {"Superior Sigil of Restoration",     24594},
    {"Superior Sigil of Ruthlessness",    71130},
    {"Superior Sigil of Smothering",      24675},
    {"Superior Sigil of Sorrow",          24684},
    {"Superior Sigil of Speed",           24589},
    {"Superior Sigil of Stamina",         24592},
    {"Superior Sigil of Water",           24551},
    {"Superior Sigil of Wrath",           24667},
    {"Superior Sigil of the Stars",       86170},
};
static const int SIGIL_COUNT = sizeof(SIGIL_LIST) / sizeof(SIGIL_LIST[0]);

// Curated relic list with exotic item IDs from GW2 API
struct RelicEntry { const char* name; uint32_t item_id; };
static const RelicEntry RELIC_LIST[] = {
    {"Relic of the Eagle",          104241},
    {"Relic of Fireworks",          100947},
    {"Relic of the Thief",          100976},
    {"Relic of Cerus",              100074},
    {"Relic of Isgarren",            99997},
    {"Relic of the Brawler",        100527},
    {"Relic of the Claw",           103574},
    {"Relic of the Deadeye",        100924},
    {"Relic of the Dragonhunter",   100090},
    {"Relic of Mount Balrior",      103872},
    {"Relic of Peitha",             100177},
    {"Relic of Lyhr",               100461},
    {"Relic of Fire",               104501},
    {"Relic of Dagda",              100942},
    {"Relic of the Fractal",        100153},
    {"Relic of Akeem",              100432},
    {"Relic of the Aristocracy",    100849},
    {"Relic of the Afflicted",      100693},
    {"Relic of the Nightmare",      100579},
    {"Relic of the Krait",          100230},
    {"Relic of the Sorcerer",       101863},
    {"Relic of the Mirage",         100158},
    {"Relic of Thorns",             104424},
    {"Relic of the Blightbringer",  102199},
    {"Relic of Nourys",             101191},
    {"Relic of the Scourge",        100368},
    {"Relic of the Demon Queen",    101166},
    {"Relic of Mosyn",              101801},
    {"Relic of the Biomancer",      106364},
    {"Relic of the First Revenant", 105585},
    {"Relic of Durability",         100562},
    {"Relic of the Monk",           100031},
    {"Relic of the Flock",          100633},
    {"Relic of Castora",            105652},
    {"Relic of the Water",          100659},
    {"Relic of the Defender",       100934},
    {"Relic of Vampirism",          100676},
    {"Relic of Dwayna",             100442},
    {"Relic of the Centaur",        100385},
    {"Relic of Mercy",              100429},
    {"Relic of Nayos",              101198},
    {"Relic of Karakosa",           101268},
    {"Relic of the Nautical Beast", 106920},
    {"Relic of the Living City",    104938},
    {"Relic of Leadership",         100625},
    {"Relic of the Herald",         100219},
    {"Relic of the Firebrand",      100453},
    {"Relic of Rivers",             103015},
    {"Relic of the Chronomancer",   100450},
    {"Relic of the Pack",           100752},
    {"Relic of Altruism",           104256},
    {"Relic of the Cavalier",       100542},
    {"Relic of the Twin Generals",  101767},
    {"Relic of Mabon",              100115},
    {"Relic of the Midnight King",  101139},
    {"Relic of Speed",              100148},
    {"Relic of the Wayfinder",      101943},
    {"Relic of Febe",               101116},
    {"Relic of the Adventurer",     100561},
    {"Relic of Evasion",            100886},
    {"Relic of Fog",                107030},
    {"Relic of the Daredevil",      100345},
    {"Relic of Geysers",            103763},
    {"Relic of Resistance",         100794},
    {"Relic of Antitoxin",          100390},
    {"Relic of the Trooper",        100411},
    {"Relic of the Astral Ward",    100388},
    {"Relic of Reunification",      103984},
    {"Relic of Surging",            100063},
    {"Relic of the Earth",          100435},
    {"Relic of the Warrior",        100299},
    {"Relic of the Alliance",       107192},
    {"Relic of Shackles",           106916},
    {"Relic of the Necromancer",    100580},
    {"Relic of the Scoundrel",      106355},
    {"Relic of the Reaper",         100739},
    {"Relic of Atrocity",           102245},
    {"Relic of the Mist Stranger",  106206},
    {"Relic of the Ogre",           100311},
    {"Relic of the Lich",           100238},
    {"Relic of the Golemancer",     100403},
    {"Relic of the Privateer",      100479},
    {"Relic of the Beehive",        103977},
    {"Relic of Sorrow",             103424},
    {"Relic of the Citadel",        100448},
    {"Relic of the Holosmith",      100908},
    {"Relic of the Ice",            100048},
    {"Relic of the Sunless",        100400},
    {"Relic of the Wizard's Tower", 100557},
    {"Relic of the Pirate Queen",   106221},
    {"Relic of the Phenom",         104733},
    {"Relic of the Weaver",         100194},
    {"Relic of Bava Nisos",         104848},
    {"Relic of the Zephyrite",      100893},
    {"Relic of Bloodstone",         104800},
    {"Relic of the Unseen Invasion",100694},
    {"Relic of Mistburn",           104994},
    {"Relic of the Forest Dweller", 107124},
    {"Relic of the Founding",       101737},
    {"Relic of the Mists Tide",     103901},
    {"Relic of the Stormsinger",    102595},
    {"Relic of the Steamshrieker",  104022},
    {"Relic of Vass",               100775},
    {"Relic of Zakiros",            101955},
    {"Relic of the Coral Heart",    107061},
    {"Relic of Agony",              104849},
    {"Relic of Galdra",             109264},
    {"Relic of the Cruel Overseer", 109664},
    {"Relic of the Director",       109351},
    {"Relic of the Doyen",          109522},
    {"Relic of the Sacred Grounds", 109267},
    {"Relic of Watch",              109709},
};
static const int RELIC_COUNT = sizeof(RELIC_LIST) / sizeof(RELIC_LIST[0]);

// Seed the persistent name→ID cache from the curated rune/sigil/relic tables.
// Called once on startup so that even fresh installs can resolve names instantly.
// Prefer validated public rows; legacy identities remain an offline bootstrap only.
static std::vector<AlterEgo::PublicCatalog::Entry> GearCatalog(const std::string& kind) {
    const auto snapshot=AlterEgo::PublicCatalog::Get();
    std::vector<AlterEgo::PublicCatalog::Entry> rows;
    for(const auto& e:snapshot->entries)if(e.kind==kind &&
        ((kind!="Rune"&&kind!="Sigil")||e.rarity=="Exotic") &&
        (kind!="Relic"||e.rarity=="Exotic"))rows.push_back(e);
    if(snapshot->upgrades)return rows;
    // Never present old hand-written effect summaries as current game data.
    if(kind=="Rune")for(const auto& e:RUNE_LIST)rows.push_back({e.name,"Legacy entry (not refreshed)",kind,"",e.item_id});
    if(kind=="Sigil")for(const auto& e:SIGIL_LIST)rows.push_back({e.name,"Legacy entry (not refreshed)",kind,"",e.item_id});
    if(kind=="Relic")for(const auto& e:RELIC_LIST)rows.push_back({e.name,"Legacy entry (not refreshed)",kind,"",e.item_id});
    return rows;
}
float MeasureGearCatalogWidth(const std::string& family){
    float width=0.f;
    for(const auto& entry:GearCatalog(family))
        width=std::max(width,AlterEgo::UI::CatalogRowIntrinsicWidth(entry.name,24.f));
    return width;
}
// Catalog selection has one eligibility/filter/ID policy. The caller chooses
// card or compact option presentation and retains ownership of its draft.
void RenderGearCatalogChoices(const std::string& family,const std::string& filter,
    uint32_t currentId,const std::string& currentName,bool cards,const std::function<void(uint32_t,const std::string&)>& choose){
    namespace UI=AlterEgo::UI;
    using Info=decltype(AlterEgo::GW2API::GetItemInfo(0));
    struct Row {AlterEgo::PublicCatalog::Entry entry;Info info;std::string bonus;};
    std::vector<Row> rows;
    const auto searchWords=AlterEgo::Search::Words(filter);
    for(auto e:GearCatalog(family)){
        const auto info=AlterEgo::GW2API::GetItemInfo(e.item_id);
        std::string bonus=e.bonus;
        if(info){
            using namespace AlterEgo::TooltipCore;
            bonus.clear();
            for(const auto& line:ItemDefinitionLines(info->type,info->rarity,info->description,info->details,
                ItemAttributes|ItemEffects|ItemDescription,ItemContext::InstalledUpgrade)){
                if(!bonus.empty())bonus+="; ";bonus+=line.text;
            }
        }
        if(AlterEgo::Search::MatchesFields(searchWords,{e.name,bonus}))rows.push_back({std::move(e),info,std::move(bonus)});
    }
    const float icon=24.f,pitch=UI::CatalogRowHeight(icon);
    const auto draw=[&](int index){
        const auto& r=rows[index];const auto& e=r.entry;
        ImGui::PushID(static_cast<int>(e.item_id));
        const bool selected=currentId?currentId==e.item_id:currentName==e.name;
        bool clicked;
        if(cards)clicked=UI::CatalogCard("##gear_option",e.name.c_str(),r.bonus.c_str(),selected);
        else clicked=UI::CatalogRow(index,selected,e.item_id,r.info?r.info->icon_url:std::string{},e.name,e.rarity,
            {},false,-1,[&]{if(r.info)RenderInstalledUpgradeTooltip(*r.info);else UI::DetailTooltip(e.name.c_str(),r.bonus.c_str());},icon).clicked;
        if(cards&&r.info&&ImGui::IsItemHovered())RenderInstalledUpgradeTooltip(*r.info);
        UI::EntityContext("##catalog_item_actions",[&]{CopyEntityMenu(e.name,AlterEgo::LINK_ITEM,e.item_id);});
        if(clicked)choose(e.item_id,e.name);
        ImGui::PopID();
    };
    if(cards){for(size_t i=0;i<rows.size();++i)draw(static_cast<int>(i));}
    else RenderGearPickerRows("##catalog_results",rows.size(),pitch,[&]{
        UI::CatalogLines(static_cast<int>(rows.size()),pitch,0.f,draw);
    });
}
void SeedItemNameCache() {
    for (int i = 0; i < RUNE_COUNT; i++)
        if(!AlterEgo::GW2API::FindItemIdByName(RUNE_LIST[i].name))
            AlterEgo::GW2API::CacheItemNameId(RUNE_LIST[i].name, RUNE_LIST[i].item_id);
    for (int i = 0; i < SIGIL_COUNT; i++)
        if(!AlterEgo::GW2API::FindItemIdByName(SIGIL_LIST[i].name))
            AlterEgo::GW2API::CacheItemNameId(SIGIL_LIST[i].name, SIGIL_LIST[i].item_id);
    for (int i = 0; i < RELIC_COUNT; i++)
        if(!AlterEgo::GW2API::FindItemIdByName(RELIC_LIST[i].name))
            AlterEgo::GW2API::CacheItemNameId(RELIC_LIST[i].name, RELIC_LIST[i].item_id);
}

// Slot display name for gear panel
const char* GearSlotDisplayName(const std::string& slot) {
    return AlterEgo::EquipmentChoice::SlotDisplayName(slot);
}

bool IsArmorSlot(const std::string& s) {
    return s == "Helm" || s == "Shoulders" || s == "Coat" ||
           s == "Gloves" || s == "Leggings" || s == "Boots" || s == "HelmAquatic";
}
bool IsWeaponSlot(const std::string& s) {
    return s == "WeaponA1" || s == "WeaponA2" || s == "WeaponB1" || s == "WeaponB2" || AlterEgo::EquipmentChoice::IsAquaticWeaponSlot(s);
}
bool IsMainhandSlot(const std::string& s) {
    return s == "WeaponA1" || s == "WeaponB1";
}
bool IsOffhandSlot(const std::string& s) {
    return s == "WeaponA2" || s == "WeaponB2";
}
bool IsTrinketSlot(const std::string& s) {
    return s == "Backpack" || s == "Accessory1" || s == "Accessory2" ||
           s == "Amulet" || s == "Ring1" || s == "Ring2";
}

// Both gear editors use the same eligibility, descriptions, filtering and catalog controls.
void RenderWeaponTypeChoices(const std::string& profession,const std::string& slot,
    const std::string& current,const std::string& filter,bool cards,const std::function<void(const std::string&,const AlterEgo::ProfessionWeaponData&)>& choose){
    auto weapons=AlterEgo::GW2API::GetProfessionWeapons(profession);
    if(profession.empty()){
        // The map's value type is shared with the profession-qualified path;
        // no profession, specialization or skill identity is invented.
        using Map=std::remove_const_t<typename decltype(weapons)::element_type>;
        auto physical=std::make_shared<Map>();
        for(const auto& type:AlterEgo::EquipmentChoice::PhysicalWeaponTypes){
            auto& wd=(*physical)[EquipmentChoice::CanonicalWeaponType(type.name)];wd.mainhand=type.mainhand;wd.offhand=type.offhand;wd.two_handed=type.twoHanded;
        }
        weapons=physical;
    }
    if(!weapons)return;
    const auto searchWords=AlterEgo::Search::Words(filter);
    struct Choice {std::string name,description;const AlterEgo::ProfessionWeaponData* data;};
    std::vector<Choice> rows;
    std::set<std::string> families;
    for(const auto& [name,wd]:*weapons){
        if(!AlterEgo::EquipmentChoice::WeaponTypeEligible(slot,name,wd.mainhand,wd.offhand,wd.two_handed))continue;
        std::string desc=wd.two_handed?"Two-Handed":wd.mainhand&&wd.offhand?"Main / Off Hand":wd.mainhand?"Main Hand":"Off Hand";
        if(wd.specialization){
            const auto spec=AlterEgo::GW2API::GetSpecInfo(wd.specialization);
            desc+=" ("+(spec?spec->name:"Specialization #"+std::to_string(wd.specialization))+")";
        }
        const auto label=WeaponDisplayName(name);
        if(!AlterEgo::Search::MatchesFields(searchWords,{label,name,desc}))continue;
        if(!families.insert(EquipmentChoice::CanonicalWeaponType(name)).second)continue;
        rows.push_back({name,std::move(desc),&wd});
    }
    const auto draw=[&]{
    for(const auto& row:rows){
        const auto& name=row.name;const auto& desc=row.description;const auto& wd=*row.data;
        const auto label=WeaponDisplayName(name);
        ImGui::PushID(name.c_str());
        const bool selected=EquipmentChoice::CanonicalWeaponType(current)==EquipmentChoice::CanonicalWeaponType(name);
        const bool clicked=cards?AlterEgo::UI::CatalogCard("##weapon_option",label,desc.c_str(),selected):
            AlterEgo::UI::CatalogOption(label,desc.c_str(),selected);
        NameOptionContext(label);
        if(clicked&&!selected)choose(name,wd);
        ImGui::PopID();
    }
    };
    if(cards)draw();
    else RenderGearPickerRows("##weapon_results",rows.size(),ImGui::GetTextLineHeightWithSpacing(),draw);
}
void FetchChosenWeaponMetadata(const AlterEgo::ProfessionWeaponData& wd){
    std::vector<uint32_t> skillIds;
    for(const auto& [key,ids]:wd.slot_candidates)
        skillIds.insert(skillIds.end(),ids.begin(),ids.end());
    std::sort(skillIds.begin(),skillIds.end());
    skillIds.erase(std::unique(skillIds.begin(),skillIds.end()),skillIds.end());
    if(!skillIds.empty())AlterEgo::GW2API::FetchSkillDetailsAsync(skillIds);
}

// Profession -> armor weight class
static int GetArmorWeight(const std::string& profession) {
    // Representative artwork retains its existing heavy fallback.
    const auto weight=AlterEgo::EquipmentChoice::ArmorWeight(profession);
    return weight=="Medium"?1:weight=="Light"?2:0;
}

// Obsidian armor item IDs [weight][slot]: weight 0=Heavy,1=Medium,2=Light, slot 0=Helm..5=Boots
static const uint32_t OBSIDIAN_ARMOR[3][6] = {
    // Heavy: Helmet, Pauldrons, Breastplate, Gauntlets, Cuisses, Greaves
    { 101544, 101551, 101521, 101609, 101568, 101460 },
    // Medium: Mask, Shoulders, Jacket, Gloves, Leggings, Boots
    { 101614, 101645, 101556, 101570, 101579, 101602 },
    // Light: Crown, Mantle, Regalia, Gloves, Pants, Shoes
    { 101516, 101462, 101499, 101536, 101501, 101535 },
};

// Gen1 legendary weapon item IDs by weapon type name
uint32_t GetLegendaryWeaponId(const std::string& rawType) {
    const auto wtype=AlterEgo::EquipmentChoice::CanonicalWeaponType(rawType);
    if (wtype == "Axe") return 30684;           // Frostfang
    if (wtype == "Dagger") return 30687;         // Incinerator
    if (wtype == "Focus") return 30701;          // The Minstrel
    if (wtype == "Greatsword") return 30703;     // Sunrise
    if (wtype == "Hammer") return 30690;         // The Juggernaut
    if (wtype == "Longbow") return 30685;        // Kudzu
    if (wtype == "Mace") return 30692;           // The Moot
    if (wtype == "Pistol") return 30693;         // Quip
    if (wtype == "Rifle") return 30694;          // The Predator
    if (wtype == "Scepter") return 30695;        // Meteorlogicus
    if (wtype == "Shield") return 30696;         // The Flameseeker Prophecies
    if (wtype == "Shortbow") return 30686;       // The Dreamer
    if (wtype == "Staff") return 30698;          // The Bifrost
    if (wtype == "Sword") return 30699;          // Bolt
    if (wtype == "Torch") return 30700;          // Rodgort
    if (wtype == "Warhorn") return 30702;        // Howler
    if (wtype == "Spear") return 30691;          // Kamohoali'i Kotaki
    return 0;
}

// Legendary trinket item IDs by slot
static uint32_t GetTrinketIconId(const std::string& slot) {
    if (slot == "Backpack") return 74155;        // Ad Infinitum
    if (slot == "Accessory1") return 81908;      // Aurora
    if (slot == "Accessory2") return 91048;      // Vision
    if (slot == "Amulet") return 95380;          // Prismatic Champion's Regalia
    if (slot == "Ring1") return 93105;           // Conflux
    if (slot == "Ring2") return 93105;           // Conflux
    if (slot == "Relic") return 101582;          // Legendary Relic
    return 0;
}

// Get the representative item ID for a build gear slot icon
uint32_t GetGearSlotIconItemId(const AlterEgo::SavedBuild& build, const std::string& slot) {
    if (slot=="HelmAquatic"||AlterEgo::EquipmentChoice::IsAquaticWeaponSlot(slot)) {
        const auto it=build.gear.find(slot);
        if(it!=build.gear.end()&&it->second.item_id)return it->second.item_id;
        return 0;
    }
    if (IsArmorSlot(slot)) {
        int weight = GetArmorWeight(build.profession);
        int idx = -1;
        if (slot == "Helm") idx = 0;
        else if (slot == "Shoulders") idx = 1;
        else if (slot == "Coat") idx = 2;
        else if (slot == "Gloves") idx = 3;
        else if (slot == "Leggings") idx = 4;
        else if (slot == "Boots") idx = 5;
        if (idx >= 0) return OBSIDIAN_ARMOR[weight][idx];
    } else if (IsWeaponSlot(slot)) {
        auto it = build.gear.find(slot);
        if (it != build.gear.end() && !it->second.weapon_type.empty())
            return GetLegendaryWeaponId(it->second.weapon_type);
    } else {
        return GetTrinketIconId(slot);
    }
    return 0;
}

// Build a sorted list of stat combos for the selection panel
static std::vector<std::shared_ptr<const AlterEgo::ItemStatInfo>> GetSortedStatCombos(const char* filter) {
    std::vector<std::shared_ptr<const AlterEgo::ItemStatInfo>> result;
    const auto& allStats = AlterEgo::GW2API::GetAllItemStats();
    const auto searchWords=AlterEgo::Search::Words(filter?filter:"");
    std::set<std::string> seenNames;
    for (const auto& [id, row] : allStats) {
        const auto& info=*row;
        if (info.name.empty() || info.attributes.empty()) continue;
        // Deduplicate: GW2 API has multiple stat IDs with the same name (different tiers)
        if (!seenNames.insert(info.name).second) continue;
        if (!searchWords.empty()) {
            std::vector<std::string> fields{info.name};
            for(const auto& a:info.attributes)fields.push_back(FriendlyAttrName(a));
            if(!AlterEgo::Search::MatchesFields(searchWords,fields))continue;
        }
        result.push_back(row);
    }
    std::sort(result.begin(), result.end(),
        [](const auto& a, const auto& b) {
            return a->name < b->name;
        });
    return result;
}

// Share the sorted stat catalog, selected ID and attribute presentation.
float MeasureGearStatWidth(){
    float width=0.f;
    for(const auto& stat:GetSortedStatCombos(""))
        width=std::max(width,ImGui::CalcTextSize(stat->name.c_str()).x+2.f*ImGui::GetStyle().FramePadding.x);
    return width;
}
void RenderGearStatChoices(const char* filter,
    uint32_t current,bool cards,const std::function<void(uint32_t,const std::string&)>& choose){
    const auto rows=GetSortedStatCombos(filter);
    const auto draw=[&]{
    for(const auto& stat:rows){
        ImGui::PushID(static_cast<int>(stat->id));
        const bool selected=current==stat->id;
        if(cards){
            const ImVec2 pos=ImGui::GetCursorScreenPos();
            const float width=ImGui::GetContentRegionAvail().x;
            const float line=std::max(14.0f,ImGui::GetTextLineHeight());
            const float height=line*(1+stat->attributes.size())+6.0f;
            auto* dl=ImGui::GetWindowDrawList();
            dl->AddRectFilled(pos,ImVec2(pos.x+width,pos.y+height),selected?IM_COL32(60,80,100,200):IM_COL32(35,35,40,180),3.0f);
            dl->AddRect(pos,ImVec2(pos.x+width,pos.y+height),selected?IM_COL32(100,160,220,255):IM_COL32(80,80,80,180),3.0f);
            if(ImGui::InvisibleButton("##stat_choice",ImVec2(width,height)))choose(stat->id,stat->name);
            ImVec2 text(pos.x+6,pos.y+3);
            dl->PushClipRect(pos,ImVec2(pos.x+width,pos.y+height),true);
            dl->AddText(text,IM_COL32(255,210,80,255),stat->name.c_str());
            for(const auto& attr:stat->attributes){
                text.y+=line;auto label=std::string("+")+FriendlyAttrName(attr);
                dl->AddText(text,IM_COL32(100,200,100,255),label.c_str());
            }
            dl->PopClipRect();
            ImGui::SetCursorScreenPos(ImVec2(pos.x,pos.y+height+2));
        }else{
            if(AlterEgo::UI::SelectableOption(stat->name.c_str(),selected))choose(stat->id,stat->name);
            if(ImGui::IsItemHovered()){
                ImGui::BeginTooltip();
                for(const auto& attr:stat->attributes)ImGui::BulletText("%s",FriendlyAttrName(attr));
                ImGui::EndTooltip();
            }
        }
        NameOptionContext(stat->name);
        ImGui::PopID();
    }
    };
    if(cards)draw();
    else RenderGearPickerRows("##stat_results",rows.size(),ImGui::GetTextLineHeightWithSpacing(),draw);
}

std::string InfusionPositionLabel(const AlterEgo::GearEdit::InfusionPosition& requirement) {
    if(!requirement.attribute.empty())return std::string("Stat: ")+InfusionAttributeLabel(requirement.attribute);
    if(!requirement.exactId)return "Exact: (choose item)";
    const auto item=AlterEgo::GW2API::GetItemInfo(requirement.exactId);
    const auto id="#"+std::to_string(requirement.exactId);
    return item&&!item->name.empty()?"Exact: "+item->name:"Exact: "+id+" (metadata pending)";
}
bool RenderInfusionPositionSelect(const std::string& label,bool selected,const AlterEgo::GearEdit::InfusionPosition& requirement) {
    const float width=std::max(1.0f,ImGui::GetContentRegionAvail().x-
        AlterEgo::UI::CompactButtonWidth("X")-ImGui::GetStyle().ItemSpacing.x);
    const bool clicked=ImGui::Selectable(label.c_str(),selected,0,ImVec2(width,0));
    if(ImGui::IsItemHovered()){
        const auto info=requirement.attribute.empty()&&requirement.exactId?AlterEgo::GW2API::GetItemInfo(requirement.exactId):nullptr;
        if(info&&!info->name.empty())RenderInstalledUpgradeTooltip(*info);
        else if(!requirement.attribute.empty())AlterEgo::UI::DetailTooltip(label.c_str(),"Flexible attribute requirement; no exact item or agony resistance is assumed.");
        else AlterEgo::UI::DetailTooltip(label.c_str());
    }
    return clicked;
}
bool RenderInfusionRemoveButton() {
    ImGui::SameLine();
    const bool clicked=AlterEgo::UI::SmallButton("X##removeInfusion");
    if(ImGui::IsItemHovered())AlterEgo::UI::Hint("Remove infusion");
    return clicked;
}
// Same local catalog, matching mode, full uint32 item IDs and display for both
// private gear customization and native component editors.
void RenderInfusionPositionPicker(AlterEgo::GearEdit::InfusionPosition requirement,
        uint32_t& exactInput,const char* query,
        const std::function<void(const AlterEgo::GearEdit::InfusionPosition&)>& apply) {
    // Mode is local picker state. Cancel cannot change the owning draft.
    const auto modeKey=ImGui::GetID("##infusion_choice_mode");
    auto* storage=ImGui::GetStateStorage();
    if(ImGui::IsWindowAppearing())storage->SetBool(modeKey,!requirement.attribute.empty());
    bool flexible=storage->GetBool(modeKey,!requirement.attribute.empty());
    if(ImGui::RadioButton("By Attribute",flexible))flexible=true;
    ImGui::SameLine();
    if(ImGui::RadioButton("Exact item",!flexible))flexible=false;
    storage->SetBool(modeKey,flexible);
    if(flexible){
        ImGui::TextWrapped("Matches any positive amount of this attribute. Agony resistance and cosmetic appearance are ignored.");
        const auto searchWords=AlterEgo::Search::Words(query?query:"");
        std::vector<const char*> attrs;
        for(const auto* key:kInfusionStatNames)
            if(AlterEgo::Search::Matches(InfusionAttributeLabel(key),searchWords))attrs.push_back(key);
        RenderGearPickerRows("##infusionAttributes",attrs.size(),ImGui::GetTextLineHeightWithSpacing(),[&]{
            for(const auto* key:attrs)
                if(ImGui::Selectable(InfusionAttributeLabel(key),requirement.attribute==key)){
                    requirement.attribute=key;apply(requirement);ImGui::CloseCurrentPopup();
                }
        });
        return;
    }
    ImGui::TextWrapped("%s",InfusionPositionLabel(requirement).c_str());
    auto setExact=[&](uint32_t id){
        requirement.exactId=id;requirement.attribute.clear();exactInput=id;apply(requirement);
        if(id&&!AlterEgo::GW2API::GetItemInfo(id))AlterEgo::GW2API::FetchItemDetailsAsync({id});
    };
    if(AlterEgo::UI::ChevronTreeNode("##infusion_recovery","Advanced recovery")){
        ImGui::SetNextItemWidth(130.0f);
        ImGui::InputScalar("Item ID",ImGuiDataType_U32,&exactInput);
        if(exactInput&&RenderActionButton("Set exact ID")){setExact(exactInput);ImGui::CloseCurrentPopup();}
        ImGui::TreePop();
    }
    {
        const auto entries=AlterEgo::GW2API::SearchKnownInfusions(query?query:"",100,false);
        if(entries.size()==100)ImGui::TextDisabled("First 100 matches; search to narrow.");
        namespace UI=AlterEgo::UI;
        const float icon=24.f,pitch=UI::CatalogRowHeight(icon);
        if(entries.empty())ImGui::TextDisabled("No cached matches. Search or use Advanced recovery.");
        else RenderGearPickerRows("##knownInfusions",entries.size(),pitch,[&]{
            UI::CatalogLines(static_cast<int>(entries.size()),pitch,0.f,[&](int index){
                const auto& entry=entries[index];const auto info=AlterEgo::GW2API::GetItemInfo(entry.second);
                ImGui::PushID(static_cast<int>(entry.second));
                const auto hit=UI::CatalogRow(index,requirement.exactId==entry.second,entry.second,
                    info?info->icon_url:std::string{},entry.first,info?info->rarity:std::string{}, {},false,-1,
                    [&]{if(info)RenderInstalledUpgradeTooltip(*info);else UI::DetailTooltip(entry.first.c_str());},icon);
                UI::EntityContext("##infusion_catalog_actions",[&]{CopyEntityMenu(entry.first,AlterEgo::LINK_ITEM,entry.second);});
                if(hit.clicked){setExact(entry.second);ImGui::CloseCurrentPopup();}
                ImGui::PopID();
            });
        });
    }
}

// Clipboard is typed and local to Alter Ego. Copying across slot types never
// transfers an incompatible exact item ID or overwrites a weapon type.
GearClipboard& Clipboard(){static GearClipboard clipboard;return clipboard;}
bool GearSlotBlocked(const AlterEgo::SavedBuild& b, const std::string& slot) {
    if (!IsOffhandSlot(slot)) return false;
    auto it = b.gear.find(slot == "WeaponA2" ? "WeaponA1" : "WeaponB1");
    return it != b.gear.end() && IsWeaponTwoHanded(b.profession,it->second.weapon_type);
}
// Both native editors use this same exact-item capacity resolver. Local
// metadata only; rendering and clipboard checks never fetch item details.
AlterEgo::GearEdit::SocketCapacity ResolveGearInfusionCapacity(const std::string& slot, const std::string& profession, const std::string& weaponType, uint32_t itemId, bool blocked) {
    using namespace AlterEgo::GearEdit;
    const bool two=weaponType.empty()||IsWeaponTwoHanded(profession,weaponType);
    std::optional<size_t> sockets;
    if(itemId){
        const auto info=AlterEgo::GW2API::GetItemInfo(itemId);
        if(info&&info->details.is_object()&&info->details.contains("infusion_slots")&&
            info->details["infusion_slots"].is_array())sockets=info->details["infusion_slots"].size();
    }
    return ResolveSocketCapacity(InfusionCapacity(slot,two,blocked),sockets);
}
int GearInfusionCapacity(const AlterEgo::SavedBuild& b,const std::string& slot,
    bool* capacityVerified) {
    if(capacityVerified)*capacityVerified=false;
    if(AlterEgo::GetInfusionMode(b)!=AlterEgo::InfusionMode::Slots)return 0;
    const auto it=b.gear.find(slot);
    const auto capacity=ResolveGearInfusionCapacity(slot,b.profession,
        it==b.gear.end()?std::string{}:it->second.weapon_type,it==b.gear.end()?0:it->second.item_id,GearSlotBlocked(b,slot));
    if(capacityVerified)*capacityVerified=capacity.verified;
    return capacity.limit;
}
int GearSigilCapacity(const AlterEgo::SavedBuild& b,const std::string& slot) {
    if(!IsWeaponSlot(slot)||GearSlotBlocked(b,slot))return 0;
    const auto it=b.gear.find(slot);
    if(it==b.gear.end()||it->second.weapon_type.empty())return 0;
    return AlterEgo::GearEdit::SigilCapacity(slot,IsWeaponTwoHanded(b.profession,it->second.weapon_type));
}
bool GearGroupIncludes(const std::string& group,const std::string& slot){
    return group=="All"||(group=="Armor"&&IsArmorSlot(slot))||(group=="Weapons"&&IsWeaponSlot(slot))||(group=="Trinkets"&&IsTrinketSlot(slot));
}
void RenderInfusionGroupActions(bool valid,const std::function<bool(const char*)>& can,const std::function<void(const char*)>& apply){
    if(!AlterEgo::UI::BeginActionMenu("Copy to Other Slots",AlterEgo::UI::MenuIcon::Copy,valid))return;
    for(const auto* group:{"Armor","Weapons","Trinkets","All"})
        if(AlterEgo::UI::MenuAction(group,AlterEgo::UI::MenuIcon::Copy,can(group),"No compatible recorded positions or verified sockets."))apply(group);
    ImGui::EndMenu();
}
// Both equipment editors share the same physical infusion menu. The
// notification and group callbacks retain their independent draft ownership.
bool RenderInfusionPositionMenu(AlterEgo::BuildGearSlot& value,size_t index,
    const std::string& slot,AlterEgo::GearEdit::SocketCapacity capacity,
    const std::function<void()>& changed,const std::function<bool(const GearClipboard&,const std::string&)>& canGroup,const std::function<void(const GearClipboard&,const std::string&)>& applyGroup){
    using namespace AlterEgo::GearEdit;
    const auto req=InfusionPositionAt(value,index);
    const bool entities=RenderGearEntityMenu(ItemMenuEntity("Infusion",req.exactId),{}, {},{}, {},true);
    GearClipboard snapshot;snapshot.field=CopyField::Infusions;snapshot.slot=slot;
    snapshot.valid=CaptureInfusionPosition(snapshot.data,value,index);
    const bool compatible=Clipboard().valid&&Clipboard().field==CopyField::Infusions&&
        CanPasteInfusionPosition(value,index,Clipboard().data,capacity);
    bool remove=false;
    AlterEgo::UI::RenderFieldConfigurationMenu(entities,snapshot.valid,compatible,true,
        [&]{Clipboard()=snapshot;},
        [&]{if(PasteInfusionPosition(value,index,Clipboard().data,capacity))changed();},
        [&]{
            if(AlterEgo::UI::MenuAction("Fill This Item",AlterEgo::UI::MenuIcon::Copy,
                snapshot.valid&&CanFillInfusionPositions(value,snapshot.data,capacity),
                "Requires verified socket capacity and no excess imported positions."))
                if(FillInfusionPositions(value,snapshot.data,capacity))changed();
            RenderInfusionGroupActions(snapshot.valid,
                [&](const auto& group){return canGroup(snapshot,group);},
                [&](const auto& group){applyGroup(snapshot,group);});
        },[&]{remove=true;});
    return remove;
}
bool GearSameGroup(const std::string& a,const std::string& b) {
    return (IsArmorSlot(a) && IsArmorSlot(b)) ||
           (IsWeaponSlot(a) && IsWeaponSlot(b)) ||
           (IsTrinketSlot(a) && IsTrinketSlot(b));
}
static bool RenderGearFieldCard(const char* id,ImVec2 pos,float width,float height,bool selected,bool interactive=true){
    auto* draw=ImGui::GetWindowDrawList();
    const ImVec2 end(pos.x+width,pos.y+height);
    draw->AddRectFilled(pos,end,selected?IM_COL32(50,60,70,200):IM_COL32(35,35,40,150),3.f);
    draw->AddRect(pos,end,selected?IM_COL32(100,160,220,255):IM_COL32(60,60,60,180),3.f);
    ImGui::SetCursorScreenPos(pos);
    if(interactive)return ImGui::InvisibleButton(id,ImVec2(width,height));
    ImGui::Dummy(ImVec2(width,height));return false;
}
// Shared field presentation used by both aggregate and standalone drafts.
bool RenderGearIdentityCard(const char* id,const std::string& label,uint32_t icon,bool selected,
        bool interactive,bool reserveIcon){
    const auto pos=ImGui::GetCursorScreenPos();
    const float width=std::max(1.f,ImGui::GetContentRegionAvail().x);
    const float iconSize=(icon||reserveIcon)?24.f:0.f;
    const float arrowWidth=interactive?ImGui::GetFontSize()+8.f:0.f;
    const float wrap=std::max(1.f,width-12.f-(iconSize?iconSize+6.f:0.f)-arrowWidth);
    const float height=std::max(30.f,std::max(iconSize,ImGui::CalcTextSize(label.c_str(),nullptr,false,wrap).y)+8.f);
    const bool clicked=RenderGearFieldCard(id,pos,width,height,selected,interactive);
    auto* draw=ImGui::GetWindowDrawList();
    if(iconSize>0.f){
        const auto info=icon?AlterEgo::GW2API::GetItemInfo(icon):nullptr;
        auto* texture=info?AlterEgo::IconManager::GetOrRequestIcon(icon,info->icon_url):nullptr;
        const ImVec2 at(pos.x+4.f,pos.y+(height-iconSize)*.5f);
        if(texture&&texture->Resource)draw->AddImage(texture->Resource,at,ImVec2(at.x+iconSize,at.y+iconSize));
        else draw->AddRectFilled(at,ImVec2(at.x+iconSize,at.y+iconSize),IM_COL32(55,55,65,220));
    }
    draw->AddText(ImGui::GetFont(),ImGui::GetFontSize(),ImVec2(pos.x+6.f+(iconSize?iconSize+6.f:0.f),pos.y+4.f),
        IM_COL32(220,200,170,255),label.c_str(),nullptr,wrap);
    if(interactive&&width>arrowWidth)
        AlterEgo::UI::DrawDisclosureChevron(draw,ImVec2(pos.x+width-arrowWidth*.5f,pos.y+height*.5f),
            false,ImGui::GetColorU32(ImGuiCol_Text),ImGui::GetFontSize()/13.f);
    return clicked;
}
std::string GearCatalogFieldLabel(const std::string& role,uint32_t id,const std::string& stored){
    const auto info=id?AlterEgo::GW2API::GetItemInfo(id):nullptr;
    const auto name=info&&!info->name.empty()?info->name:!stored.empty()?stored:id?"Item #"+std::to_string(id)+" (metadata pending)":"Choose item";
    return role+": "+name;
}
std::string GearStatFieldLabel(uint32_t id,const std::string& stored){
    const auto info=id?AlterEgo::GW2API::GetItemStatInfo(id):nullptr;
    const auto name=info&&!info->name.empty()?info->name:!stored.empty()?stored:id?"Stat #"+std::to_string(id)+" (metadata pending)":"Choose stats";
    return "Stats: "+name;
}
std::string GearWeaponLabel(const std::string& type){
    return type.empty()?"Weapon type: choose":std::string("Weapon type: ")+WeaponDisplayName(type);
}
static std::optional<std::pair<std::string,bool>> GearWeaponChoice(const std::string& profession,const std::string& slot,const std::string& type){
    using namespace AlterEgo::EquipmentChoice;
    if(type.empty())return std::make_pair(std::string{},false);
    if(profession.empty()){
        for(const auto& w:PhysicalWeaponTypes)if(CanonicalWeaponType(type)==w.name)
            return WeaponTypeEligible(slot,type,w.mainhand,w.offhand,w.twoHanded)?
                std::optional<std::pair<std::string,bool>>({w.name,w.twoHanded}):std::nullopt;
    }else if(auto defs=AlterEgo::GW2API::GetProfessionWeapons(profession)){
        for(const auto& [name,w]:*defs)if(CanonicalWeaponType(name)==CanonicalWeaponType(type))
            return WeaponTypeEligible(slot,type,w.mainhand,w.offhand,w.two_handed)?
                std::optional<std::pair<std::string,bool>>({name,w.two_handed}):std::nullopt;
    }
    return std::nullopt;
}
void RenderGearWeaponContext(const std::string& profession,const std::string& slot,
        const std::string& current,const std::function<void(const std::string&,bool)>& apply){
    if(!ImGui::BeginPopupContextItem("##weapon_type_configuration"))return;
    const MenuEntity entity{"Weapon type",current.empty()?std::string{}:WeaponDisplayName(current),{}};
    const bool entities=RenderGearEntityMenu(entity,{}, {},{}, {},true);
    const auto& clip=Clipboard();
    const auto allowed=clip.valid&&clip.field==GearCopyField::WeaponType?
        GearWeaponChoice(profession,slot,clip.data.weapon_type):std::optional<std::pair<std::string,bool>>{};
    AlterEgo::UI::RenderFieldConfigurationMenu(entities,!current.empty(),allowed.has_value(),!current.empty(),
        [&]{GearClipboard next;next.valid=true;next.field=GearCopyField::WeaponType;next.slot=slot;
            next.data.weapon_type=current;Clipboard()=std::move(next);},
        [&]{apply(allowed->first,allowed->second);},[]{},[&]{apply("",false);});
    ImGui::EndPopup();
}
static bool GearExactItemAllowed(uint32_t id,const std::string& slot,const std::string& profession,const std::string& weapon){
    if(!id)return true;
    const auto info=AlterEgo::GW2API::GetItemInfo(id);
    if(!info)return false;
    if(IsWeaponSlot(slot)&&!GearWeaponChoice(profession,slot,weapon).has_value())return false;
    return AlterEgo::EquipmentChoice::ExactItemDefinitionMatchesSlot(slot,weapon,profession,*info);
}
void RenderExactGearField(const std::string& slot,const std::string& profession,
        const std::string& weapon,uint32_t id,uint32_t stat,const std::string& stored,
        uint32_t& candidate,const std::function<void(uint32_t)>& apply){
    ImGui::PushID("exact_item_field");
    const auto info=id?AlterEgo::GW2API::GetItemInfo(id):nullptr;
    const auto name=info&&!info->name.empty()?info->name:!stored.empty()?stored:id?"Item #"+std::to_string(id)+" (metadata pending)":"Not specified";
    if(RenderGearIdentityCard("##exact_item",std::string("Exact item: ")+name,id,ImGui::IsPopupOpen("##exact_item_picker"),true,true)){
        candidate=id;AlterEgo::UI::OpenContainedPopup("##exact_item_picker");
    }
    const bool hovered=ImGui::IsItemHovered();
    if(ImGui::BeginPopupContextItem("##exact_item_configuration")){
        const bool entities=RenderGearEntityMenu(ItemMenuEntity("Exact item",id,stored),{}, {},{}, {},true);
        const auto& clip=Clipboard();
        const bool compatible=clip.valid&&clip.field==GearCopyField::ExactItem&&clip.data.item_id&&
            GearExactItemAllowed(clip.data.item_id,slot,profession,weapon);
        AlterEgo::UI::RenderFieldConfigurationMenu(entities,id!=0,compatible,id!=0||!stored.empty(),
            [&]{GearClipboard next;next.valid=true;next.field=GearCopyField::ExactItem;next.slot=slot;
                next.data.item_id=id;Clipboard()=std::move(next);},
            [&]{apply(clip.data.item_id);},[]{},[&]{apply(0);});
        ImGui::EndPopup();
    }
    if(hovered&&info)RenderSavedItemTooltip(id,stat);
    // Only one native field popup owns the transient search.
    static std::string query;
    static std::vector<std::pair<std::string,uint32_t>> matches;
    static float exactWidth=0.f;
    if(ImGui::IsPopupOpen("##exact_item_picker")){
        const float hintWidth=AlterEgo::UI::PickerSearchWidth("Search cached equipment...");
        if(GImGui->OpenPopupStack[GImGui->BeginPopupStack.Size].OpenFrameCount==ImGui::GetFrameCount()){
            query.clear();matches.clear();exactWidth=hintWidth;
        }
        for(const auto& [label,itemId]:matches)
            exactWidth=std::max(exactWidth,AlterEgo::UI::CatalogRowIntrinsicWidth(label,24.f,"#"+std::to_string(itemId)));
    }
    if(BeginGearFieldPopup("##exact_item_picker",exactWidth,matches.size()>AlterEgo::UI::DefaultPickerRows)){
        if(AlterEgo::UI::SearchField("exact_item_search","Search cached equipment...",query)){
            if(!IsWeaponSlot(slot)||GearWeaponChoice(profession,slot,weapon).has_value())
                matches=AlterEgo::GW2API::SearchKnownEquipment(query,slot,profession,weapon);
            else matches.clear();
        }
        if(ImGui::Selectable("(none)",id==0)){apply(0);ImGui::CloseCurrentPopup();}
        if(matches.empty())ImGui::TextDisabled(AlterEgo::Search::HasMinimumQuery(AlterEgo::Search::Words(query))?
            "No compatible cached matches.":"Enter at least 3 characters.");
        else{
            namespace UI=AlterEgo::UI;
            const float icon=24.f,pitch=UI::CatalogRowHeight(icon);
            if(matches.size()==100)ImGui::TextDisabled("Showing up to 100 matches; narrow your search.");
            RenderGearPickerRows("##exact_item_results",matches.size(),pitch,[&]{
                UI::CatalogLines(static_cast<int>(matches.size()),pitch,0.f,[&](int index){
                    const auto& [label,itemId]=matches[index];
                    const auto item=AlterEgo::GW2API::GetItemInfo(itemId);
                    ImGui::PushID(static_cast<int>(itemId));
                    const auto hit=UI::CatalogRow(index,id==itemId,itemId,item?item->icon_url:std::string{},label,
                        item?item->rarity:std::string{},"#"+std::to_string(itemId),false,-1,
                        [&]{if(item)RenderSavedItemTooltip(itemId,stat);else UI::DetailTooltip(label.c_str());},icon);
                    UI::EntityContext("##exact_item_actions",[&]{CopyEntityMenu(label,AlterEgo::LINK_ITEM,itemId);});
                    if(hit.clicked&&GearExactItemAllowed(itemId,slot,profession,weapon)){apply(itemId);ImGui::CloseCurrentPopup();}
                    ImGui::PopID();
                });
            });
        }
        if(AlterEgo::UI::ChevronTreeNode("##exact_item_recovery","Advanced recovery")){
        ImGui::SetNextItemWidth(180.f);ImGui::InputScalar("Item ID",ImGuiDataType_U32,&candidate);
        const auto selected=candidate?AlterEgo::GW2API::GetItemInfo(candidate):nullptr;
        if(candidate&&!selected){
            ImGui::TextDisabled("Item metadata is required to verify compatibility.");
            if(RenderActionButton("Fetch item data"))AlterEgo::GW2API::FetchItemDetailsAsync({candidate},true);
        }else if(candidate){
            ImGui::TextWrapped("%s",selected->name.empty()?"Unnamed item":selected->name.c_str());
            if(!GearExactItemAllowed(candidate,slot,profession,weapon))
                ImGui::TextWrapped("Item is not verified compatible with this slot and weapon type.");
        }else ImGui::TextDisabled("Zero clears exact item identity only.");
        const bool allowed=GearExactItemAllowed(candidate,slot,profession,weapon);
        if(AlterEgo::UI::MenuAction("Apply",AlterEgo::UI::MenuIcon::Edit,allowed,"Choose a verified compatible item.")){
            apply(candidate);ImGui::CloseCurrentPopup();
        }
        ImGui::TreePop();
        }
        AlterEgo::UI::EndSelectionPopup();
    }
    ImGui::PopID();
}
// The same field names, card chrome and action sizes as the actual renderers.
float MeasureGearCustomizeWidth(const AlterEgo::SavedBuild& build,const std::string& slot,
        const std::string& componentKind){
    namespace UI=AlterEgo::UI;
    const auto it=build.gear.find(slot);
    const AlterEgo::BuildGearSlot empty;
    const auto& gs=it==build.gear.end()?empty:it->second;
    const bool aggregate=componentKind.empty(),water=componentKind=="aquatic";
    const bool weapon=IsWeaponSlot(slot),armor=IsArmorSlot(slot),relic=slot=="Relic";
    float width=ImGui::CalcTextSize(GearSlotDisplayName(slot)).x;
    const auto field=[&](const std::string& label,bool artwork){
        width=std::max(width,ImGui::CalcTextSize(label.c_str()).x+12.f+
            (artwork?30.f:0.f)+ImGui::GetFontSize()+8.f);
    };
    const auto action=[&](const char* label){width=std::max(width,UI::ActionButtonWidth(label));};
    if(relic)field(GearCatalogFieldLabel("Relic",build.relic_id,build.relic_name),true);
    else{
        if(aggregate||water||componentKind=="weapons"||componentKind=="armor"||componentKind=="trinkets"){
            if(weapon)field(GearWeaponLabel(gs.weapon_type),true);
            field(GearCatalogFieldLabel("Exact item",gs.item_id,{}),true);
            field(GearStatFieldLabel(gs.stat_id,gs.stat_name),false);
            if(gs.stat_id||!gs.stat_name.empty())action(armor?"Apply Stat to All Armor":weapon?
                "Apply Stat to All Weapons":"Apply Stat to All Trinkets");
        }
        if((aggregate||water||componentKind=="runes")&&armor){
            field(GearCatalogFieldLabel("Rune",gs.rune_id,gs.rune),true);
            if(gs.rune_id||!gs.rune.empty())action("Apply Rune to All Armor");
        }
        if((aggregate||water||componentKind=="sigils")&&weapon){
            field(GearCatalogFieldLabel("Sigil 1",gs.sigil_id,gs.sigil),true);
            if(gs.sigil2_id||!gs.sigil2.empty()||IsWeaponTwoHanded(build.profession,gs.weapon_type))
                field(GearCatalogFieldLabel("Sigil 2",gs.sigil2_id,gs.sigil2),true);
        }
        if((aggregate||water||componentKind=="infusions")&&slot!="Amulet"){
            for(size_t i=0;i<AlterEgo::GearEdit::InfusionPositionCount(gs);++i){
                const auto label="Slot "+std::to_string(i+1)+": "+
                    InfusionPositionLabel(AlterEgo::GearEdit::InfusionPositionAt(gs,i));
                width=std::max(width,ImGui::CalcTextSize(label.c_str()).x+
                    UI::CompactButtonWidth("X")+ImGui::GetStyle().ItemSpacing.x);
            }
            action("+ Add infusion");
        }
        if(!aggregate)action("Remove recorded slot...");
    }
    return width;
}
bool BeginGearFieldPopup(const char* popup,float contentWidth,bool resultsScroll){
    namespace UI=AlterEgo::UI;
    if(!ImGui::IsPopupOpen(popup))return false;
    UI::SetPickerContentWidth(std::max(contentWidth,UI::PickerSearchWidth("Search...")),resultsScroll);
    return UI::BeginContainedPopup(popup);
}
void RenderGearPickerSearch(char (&query)[128]){
    AlterEgo::UI::SearchField("gear_catalog","Search...",query);
}
void RenderGearPickerSearch(std::string& query){AlterEgo::UI::SearchField("gear_catalog","Search...",query);}
void RenderGearPickerRows(const char* id,size_t count,float rowHeight,const std::function<void()>& draw){
    if(!count){ImGui::TextDisabled("No matching choices.");return;}
    const float height=AlterEgo::UI::PickerResultsHeight(count,rowHeight,AlterEgo::UI::ActionButtonHeight());
    AlterEgo::UI::BeginChild(id,ImVec2(0,height),true);
    draw();
    ImGui::EndChild();
}
std::array<std::string,4> SavedWeaponTypes(const AlterEgo::SavedBuild& build){
    std::array<std::string,4> types;
    constexpr const char* slots[]={"WeaponA1","WeaponA2","WeaponB1","WeaponB2"};
    for(size_t i=0;i<types.size();++i){
        const auto it=build.gear.find(slots[i]);
        if(it!=build.gear.end())types[i]=it->second.weapon_type;
    }
    return types;
}
std::array<std::string,6> SavedWeaponReferenceTypes(const AlterEgo::SavedBuild& build){
    const auto land=SavedWeaponTypes(build);
    std::array<std::string,6> types{land[0],land[1],land[2],land[3],{},{}};
    for(size_t i=0;i<2;++i){
        auto it=build.gear.find(i?"WeaponAquaticB":"WeaponAquaticA");
        if(it==build.gear.end())it=build.gear.find(i?"AquaticB":"AquaticA");
        if(it!=build.gear.end())types[4+i]=it->second.weapon_type;
    }
    return types;
}

} // namespace AlterEgo::LibraryView
