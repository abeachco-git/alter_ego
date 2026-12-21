#include "SkillEditCore.h"
#include <windows.h>
#include "ComparisonRuntime.h"
#include "GW2API.h"
#include "ComposableSemantics.h"
#include "InfusionMatchCore.h"
#include "InfusionTotalsView.h"
#include "TooltipCore.h"
#include "EquipmentChoiceCore.h"
#include "GearEditCore.h"
#include <functional>

namespace AlterEgo::ComparisonRuntime {
// GW2 API infusion attributes use internal names rather than the UI labels.
// Only a known *positive* modifier satisfies an attribute requirement;
// agony resistance and cosmetic effects never count as stat matches.

static AlterEgo::ObservedInfusion GetObservedInfusion(uint32_t itemId) {
    AlterEgo::ObservedInfusion observed;
    observed.itemId = itemId;
    if (!itemId) return observed;
    const auto info = AlterEgo::GW2API::GetItemInfo(itemId);
    if (!info || !info->details.is_object()) return observed;
    auto upgrade = info->details.find("infix_upgrade");
    if (upgrade == info->details.end() || !upgrade->is_object()) return observed;
    auto attrs = upgrade->find("attributes");
    if (attrs == upgrade->end() || !attrs->is_array()) return observed;
    observed.metadataKnown = true;
    for (const auto& attr : *attrs) {
        if (!attr.is_object()||!attr.contains("attribute")||!attr["attribute"].is_string()||!attr.contains("modifier")||!attr["modifier"].is_number()){
            observed.metadataKnown=false;observed.positiveAttributes.clear();return observed;
        }
        const auto name = attr.value("attribute", std::string());
        auto modifier = attr.find("modifier");
        if (!name.empty() && modifier != attr.end() &&
            modifier->is_number() && modifier->get<double>() > 0)
            observed.positiveAttributes.push_back(name);
    }
    return observed;
}

AlterEgo::BuildComparison Calculate(
    const AlterEgo::SavedBuild& saved, const AlterEgo::Character& liveCharacter,
    const AlterEgo::BuildTemplate& live, int equipmentTab, bool compareExactItems,const Context& context,
    const Character* partialLiveEquipment) {
    const auto& gearCharacter=partialLiveEquipment?*partialLiveEquipment:liveCharacter;
    AlterEgo::BuildComparison result;
    auto idKey = [](uint32_t id) { return std::to_string(id); };
    auto numberLabel = [](uint32_t id) { return id ? ("#" + std::to_string(id)) : "(empty)"; };
    auto specName = [&](uint32_t id) {
        const auto info = AlterEgo::GW2API::GetSpecInfo(id);
        return info ? info->name : numberLabel(id);
    };
    auto traitName = [&](uint32_t id) {
        const auto info = AlterEgo::GW2API::GetTraitInfo(id);
        return info ? info->name : numberLabel(id);
    };
    auto skillName = [&](uint32_t id) {
        const auto info = AlterEgo::GW2API::GetSkillInfo(id);
        return info&&!info->name.empty()?info->name:id?std::string("Metadata pending"):std::string("Unknown");
    };
    auto itemName = [&](uint32_t id) {
        const auto info = AlterEgo::GW2API::GetItemInfo(id);
        return info&&!info->name.empty()?info->name:numberLabel(id);
    };
    namespace Effects=AlterEgo::Composable::Semantics;
    const auto compareUpgrades=[](const Effects::Summary& expected,const Effects::Summary& observed,const std::string& kind){
        return Effects::CompareUpgradeEffects(expected,observed,[&](uint32_t id){
            const auto item=GW2API::GetItemInfo(id);
            return Effects::UpgradeEffectKey(id,item.get(),kind);
        });
    };
    const auto compareUpgradeIds=[&](const std::vector<uint32_t>& expected,const std::vector<uint32_t>& observed,
                                     bool complete,const std::string& kind){
        return compareUpgrades(Effects::UpgradeIds(expected,true),Effects::UpgradeIds(observed,complete),kind);
    };
    const auto upgradeVerdict=[](Effects::Verdict verdict){
        return verdict==Effects::Verdict::Match?BuildComparison::Verdict::Match:
            verdict==Effects::Verdict::Mismatch?BuildComparison::Verdict::Different:BuildComparison::Verdict::Unverified;
    };
    auto addId = [&](const std::string& group, const std::string& field,
                     uint32_t a, uint32_t b, const std::function<std::string(uint32_t)>& display) {
        result.Add(group, field, idKey(a), idKey(b), display(a), display(b));
        if(group=="Traits")result.SetLastRowLinks(AlterEgo::LINK_TRAIT,{a,0,0},{b,0,0});
        else if(group=="Relic"||group=="Exact item IDs"||group=="Aquatic")result.SetLastRowLinks(AlterEgo::LINK_ITEM,{a,0,0},{b,0,0});
    };
    auto gearLinks=[](const nlohmann::json& gear,std::initializer_list<const char*> fields){
        std::vector<uint32_t> ids;
        for(const auto& entry:gear.at("gear"))for(const auto* field:fields){auto i=entry.find(field);if(i!=entry.end()&&i->is_number_unsigned())ids.push_back(i->get<uint32_t>());}
        return ids;
    };
    auto traitId = [&](uint32_t spec, int tier, int id) -> uint32_t {
        if (id >= 0) return (uint32_t)id;
        // Negative values in older imports encode an unresolved trait choice.
        const auto info = AlterEgo::GW2API::GetSpecInfo(spec);
        if(id < -3)return 0;
        int choice = -id;
        if (info && info->major_traits.size() >= 9 && choice >= 1 && choice <= 3)
            return info->major_traits[tier * 3 + choice - 1];
        return 0; // unresolved: emit unverified evidence below
    };

    for (int i = 0; i < 3; ++i) {
        const auto& s = saved.specializations[i];
        const auto& l = live.specializations[i];
        std::string slot = "Line " + std::to_string(i + 1);
        if(!s.spec_id&&!s.explicitly_empty&&!s.empty_traits)continue;
        if((s.spec_id||s.explicitly_empty)&&(!l.spec_id&&!l.explicitly_empty))
            result.AddUnverified("Specializations",slot,s.spec_id||s.explicitly_empty?specName(s.spec_id):"Unknown",
                l.spec_id||l.explicitly_empty?specName(l.spec_id):"Unknown");
        else if(s.spec_id||s.explicitly_empty)addId("Specializations",slot,s.spec_id,l.spec_id,specName);
        if(s.explicitly_empty||l.explicitly_empty||(s.spec_id&&l.spec_id&&s.spec_id!=l.spec_id)||
           (!l.spec_id&&!l.empty_traits))continue;
        const char* tiers[] = {"Adept", "Master", "Grandmaster"};
        for (int t = 0; t < 3; ++t) {
            if(!s.traits[t]&&!(s.empty_traits&(1u<<t)))continue;
            uint32_t a = traitId(s.spec_id, t, s.traits[t]);
            uint32_t b = traitId(l.spec_id, t, l.traits[t]);
            const auto field=slot + " " + tiers[t];
            const bool aKnown=a||(s.traits[t]==0&&(s.empty_traits&(1u<<t)));
            const bool bKnown=(l.spec_id&&b)||(l.traits[t]==0&&(l.empty_traits&(1u<<t)));
            if(!aKnown||!bKnown)result.AddUnverified("Traits",field,aKnown?traitName(a):"Unknown",bKnown?traitName(b):"Unknown");
            else addId("Traits",field,a,b,traitName);
            result.SetLastRowLinks(AlterEgo::LINK_TRAIT,{a,0,0},{b,0,0});
        }
    }
    namespace SE=AlterEgo::SkillEdit;
    const bool revenant=saved.profession=="Revenant";
    const auto savedStances=revenant?saved.CompanionSlots(true):SE::CompanionProjection{};
    const auto liveStances=revenant&&live.legends_known?context.liveCompanionSlots(live,true):SE::CompanionProjection{};
    const auto savedContext=revenant?context.revenantTypedContext(saved,savedStances):nlohmann::json::object();
    const auto savedPairs=revenant?saved.CompanionPayload(true):nlohmann::json::array();
    for(size_t env=0;env<2;++env){
        const bool aquatic=env!=0;
        const auto& a=aquatic?saved.aquatic_skills:saved.terrestrial_skills;
        const auto first=SE::StanceBarKey(env,0);
        const auto slots=revenant&&saved.rev_stance_source.is_object()?
            SE::JsonPaletteDisplayBar(saved.rev_stance_source.value(first,nlohmann::json::object()),saved.rev_active_palettes,aquatic,true):
            SE::WithPaletteBar(SE::DisplayBar(a,a.empty_slots),saved.rev_active_palettes,aquatic,false);
        const auto observed=AlterEgo::GW2API::ProjectLiveSkills(live,aquatic).slots;
        if(!revenant){
            AlterEgo::AddSkillBarComparison(result,aquatic?"Aquatic skills":"Terrestrial skills",slots,observed,skillName,!aquatic);
            continue;
        }
        const bool unresolved=(SE::UnresolvedStanceEnvironments(saved.rev_stance_source)&(1u<<env))!=0;
        const bool comparable=AlterEgo::ComparableSavedStanceContext(savedContext,savedPairs,savedStances,liveStances,env,
            saved.specializations[2].spec_id,live.specializations[2].spec_id);
        const auto second=SE::StanceBarKey(env,1);
        AlterEgo::AddStanceBarComparison(result,env,0,slots,observed,skillName,
            unresolved,comparable);
        if(saved.rev_stance_source.contains(second))
            AlterEgo::AddStanceBarComparison(result,env,1,SE::JsonDisplayBar(saved.rev_stance_source.at(second),true),
                std::array<SE::DisplaySlot,5>{},skillName,true,false);
        else if(saved.inactive_rev_skills&&AlterEgo::HasInactivePaletteGroup(*saved.inactive_rev_skills,env)){
            // Recorded inactive wire evidence is not a reported live bar.
            // Resolve only known, exact current ordinary stance contexts.
            std::array<SE::DisplaySlot,5> inactive{};
            const AlterEgo::LegendPaletteContext current={savedStances.values[env*2],savedStances.values[env*2+1],saved.specializations[2].spec_id};
            const bool qualified=SE::SavedStancePositionContextMatches(savedContext,savedPairs,current[2],env,1)&&
                AlterEgo::IndependentlyResolvableStance(current,1,[&](uint32_t id){return context.canonicalCompanionIdentity(true,id);});
            const auto slots=SE::InactiveUtilityDisplay(*saved.inactive_rev_skills,current,env,
                [&](uint16_t palette,uint32_t stance,int water,int slot){
                    return qualified?AlterEgo::GW2API::ResolveRevenantPalette(palette,stance,water,slot):0u;
                });
            for(size_t i=0;i<3;++i){
                inactive[i+1]=slots[i];
                if(!qualified&&(*saved.inactive_rev_skills)[env*3+i])inactive[i+1]={0,SE::SlotEvidence::Unresolved};
            }
            AlterEgo::AddStanceBarComparison(result,env,1,inactive,std::array<SE::DisplaySlot,5>{},skillName,true,false);
        }
    }
    if(saved.profession=="Ranger"||saved.profession=="Revenant"){
        const bool legend=saved.profession=="Revenant";
        const auto group=legend?"Revenant stances":"Ranger pets";
        const auto expectedSlots=saved.CompanionSlots(legend);
        auto observedSlots=context.liveCompanionSlots(live,legend);
        if(legend)for(size_t env=0;env<2;++env)
            if(live.configured_legend_pairs&(1u<<env))
                observedSlots=SE::AlignConfiguredLegendPair(expectedSlots,observedSlots,env,
                    [&](uint32_t id){return context.canonicalCompanionIdentity(true,id);});
        const auto display=[&](const AlterEgo::SkillEdit::CompanionProjection& slots,int i){
            const auto id=slots.values[i];
            return id?context.companionName(legend,id):std::string(AlterEgo::SkillEdit::CompanionMissingLabel(slots,i));
        };
        for(int i=0;i<4;++i){
            const bool land=i<2;const int slot=i%2;
            const auto expected=context.canonicalCompanionIdentity(legend,expectedSlots.values[i]);
            const auto observed=context.canonicalCompanionIdentity(legend,observedSlots.values[i]);
            const bool known=observedSlots.Known(i)&&(observed||!observedSlots.values[i])&&
                (legend?live.legends_known:live.pets_known);
            const auto field=std::string(land?"Terrestrial ":"Aquatic ")+std::to_string(slot+1);
            result.AddCompanion(group,field,expected,observed,known,
                expectedSlots.Unresolved(i)||(expectedSlots.values[i]&&!expected),
                display(expectedSlots,i),display(observedSlots,i),expectedSlots.Known(i)&&!expectedSlots.values[i]);
        }
    }
    // Supplemental build-link weapon IDs are not equipment observations.
    // Actual equipped weapon types and configuration are compared below.

    if (!saved.gear.empty() || !saved.infusion_totals.empty() || saved.relic_id || !saved.relic_name.empty() || saved.rune_id || !saved.rune_name.empty()) {
        auto getEquipped = [&](const std::string& slot) -> const AlterEgo::EquipmentItem* {
            return AlterEgo::ResolveObservedComparisonEquipment(gearCharacter,slot,equipmentTab).item;
        };
        const bool retrievedTabKnown=AlterEgo::RetrievedComparisonTabKnown(gearCharacter,equipmentTab,partialLiveEquipment!=nullptr);
        const auto upgradesComplete=[&](const EquipmentItem& item){
            return SocketEvidence::RetrievedListKnown(item.upgrades,retrievedTabKnown&&
                !item.physical_supplement&&item.tab==equipmentTab)||
                SocketEvidence::UpgradesComplete(item,partialLiveEquipment?std::nullopt:VerifiedRetrievedUpgradeCapacity(item));
        };
        const auto positionEmpty=[&](const std::string& slot){
            return AlterEgo::KnownEmptyComparisonPosition(
                AlterEgo::ResolveObservedComparisonEquipment(gearCharacter,slot,equipmentTab),retrievedTabKnown);
        };
        for (const auto& entry : saved.gear) {
            const std::string& slot = entry.first;
            const auto& gs = entry.second;
            const bool aquatic=AlterEgo::IsAquaticComparisonSlot(slot);
            if(!GearEdit::HasComparisonGearRequirement(gs))continue;
            const auto resolution=AlterEgo::ResolveObservedComparisonEquipment(gearCharacter,slot,equipmentTab);
            const auto* eq=resolution.item;
            const auto group=[&](const char* land){return aquatic?"Aquatic":land;};
            if (!eq || !eq->id) {
                if(AlterEgo::KnownEmptyComparisonPosition(resolution,retrievedTabKnown))result.Add(group("Equipment"),slot,"present","missing","Equipped","Not equipped");
                else result.AddUnverified(group("Equipment"),slot,"Equipped",slot=="Relic"?"Relic not observed":"Equipment not verified");
                continue;
            }
            uint32_t liveStat = eq->stat_id;
            if (!liveStat && eq->id&&!eq->stat_explicitly_empty) {
                const auto info = AlterEgo::GW2API::GetItemInfo(eq->id);
                if(info)liveStat=AlterEgo::TooltipCore::FixedStatId(info->details);
            }
            // A MetaBattle tile may supply a fixed ascended item ID and
            // canonical text but no selected itemstat ID. Resolve the saved
            // side from the same public item metadata as live equipment,
            // even if the library detail page has not yet been opened.
            uint32_t savedStat = gs.stat_id;
            if (!savedStat && gs.item_id) {
                const auto savedItem = AlterEgo::GW2API::GetItemInfo(gs.item_id);
                if (const auto possible=savedItem?AlterEgo::TooltipCore::FixedStatId(savedItem->details):0u) {
                    const auto definition = AlterEgo::GW2API::GetItemStatInfo(possible);
                    if (definition && (gs.stat_name.empty() ||
                        AlterEgo::NamedStats::SameCanonicalStat(gs.stat_name, definition->name)))
                        savedStat = possible;
                }
            }
            if (savedStat || !gs.stat_name.empty()) {
                const auto savedInfo = savedStat
                    ? AlterEgo::GW2API::GetItemStatInfo(savedStat) : nullptr;
                const auto liveInfo = liveStat
                    ? AlterEgo::GW2API::GetItemStatInfo(liveStat) : nullptr;
                const std::string savedName =
                    (savedInfo && !savedInfo->name.empty()) ? savedInfo->name
                    : (!gs.stat_name.empty() ? gs.stat_name : numberLabel(savedStat));
                const std::string liveName =
                    (liveInfo && !liveInfo->name.empty()) ? liveInfo->name
                    : (liveStat ? numberLabel(liveStat) : eq->stat_explicitly_empty?"Not selected":"(unknown)");
                const std::vector<std::string> emptyAttributes;
                const auto verdict = eq->stat_explicitly_empty&&!liveStat?AlterEgo::StatEquivalence::Different:AlterEgo::CompareStatDefinitions(
                    savedStat, liveStat, savedInfo && !savedInfo->name.empty() ? savedInfo->name : gs.stat_name,
                    liveInfo ? liveInfo->name : std::string(),
                    savedInfo ? savedInfo->attributes : emptyAttributes,
                    liveInfo ? liveInfo->attributes : emptyAttributes);
                if (verdict == AlterEgo::StatEquivalence::Matches) {
                    // Identical itemstat IDs, or different IDs with the same
                    // public name and attribute definition, are equivalent.
                    result.Add(group("Equipment stats"), slot, "equivalent", "equivalent",
                               savedName, liveName);
                } else if (verdict == AlterEgo::StatEquivalence::Different) {
                    result.Add(group("Equipment stats"), slot, "saved-different", "live-different",
                               savedName, liveName);
                } else {
                    result.AddUnverified(group("Equipment stats"), slot, savedName,
                        liveName + " (not verified)");
                }
            }
            if (compareExactItems && gs.item_id)
                addId(group("Exact item IDs"), slot, gs.item_id, eq->id, itemName);
            else if(gs.item_id&&!savedStat&&gs.stat_name.empty()&&gs.weapon_type.empty()&&
                !(slot=="Relic"&&(saved.relic_id||!saved.relic_name.empty()))){
                // A physical item alone does not establish functional attributes.
                // Do not silently omit a saved item whose required metadata is unknown.
                result.AddUnverified(group("Equipment"),slot,itemName(gs.item_id),
                    "Functional attributes not established");
            }
            // Rune and sigil placement is preserved in gear, but their
            // functional comparison is aggregated by type and weapon set.
            if (slot.rfind("Weapon", 0) == 0 || AlterEgo::EquipmentChoice::IsAquaticWeaponSlot(slot)) {
                // Legacy/imported gear can record an exact weapon and selected
                // stats without a separate type label. Resolve the functional
                // type from its own definition, regardless of rarity.
                auto savedType=gs.weapon_type;
                if(savedType.empty()&&gs.item_id){
                    const auto definition=GW2API::GetItemInfo(gs.item_id);
                    if(definition)savedType=EquipmentChoice::VerifiedWeaponType(gs.item_id,*definition);
                }
                if (!savedType.empty()) {
                    const auto info = GW2API::GetItemInfo(eq->id);
                    if (info && info->details.contains("type") &&
                        info->details["type"].is_string()) {
                        const auto liveType=info->details["type"].get<std::string>();
                        result.Add(group("Weapon types"), slot,
                                   EquipmentChoice::CanonicalWeaponType(savedType),
                                   EquipmentChoice::CanonicalWeaponType(liveType),
                                   savedType, liveType);
                    } else result.AddUnverified(group("Weapon types"),slot,savedType,"Metadata unavailable");
                }else if(gs.item_id&&!compareExactItems){
                    result.AddUnverified(group("Weapon types"),slot,"Recorded weapon","Required type metadata unavailable");
                }
            }
        }
        // Aggregate runes across the six armor slots. Per-slot rune placement
        // is a physical detail; identical effects/counts are equivalent.
        nlohmann::json savedRunes = {{"gear", nlohmann::json::object()}};
        if(saved.rune_id)savedRunes["rune_id"]=saved.rune_id;
        if(!saved.rune_name.empty())savedRunes["rune_name"]=saved.rune_name;
        nlohmann::json liveRunes = {{"gear", nlohmann::json::object()}};
        const char* armorSlots[] = {
            "Helm","Shoulders","Coat","Gloves","Leggings","Boots"
        };
        std::set<std::string> savedEmptyRunes,observedEmptyRunes,incompleteRunes;
        const bool sharedRune=saved.rune_id||!saved.rune_name.empty();
        int savedArmorPieces = 0;
        bool runeRequired = saved.rune_id != 0 || !saved.rune_name.empty();
        for (const char* slot : armorSlots) {
            auto savedItem = saved.gear.find(slot);
            if (savedItem != saved.gear.end()) {
                ++savedArmorPieces;
                const auto& gear = savedItem->second;
                const uint32_t runeId = gear.rune_id ? gear.rune_id : saved.rune_id;
                const std::string runeName = gear.rune.empty() ? saved.rune_name : gear.rune;
                if (runeId) savedRunes["gear"][slot]["rune_id"] = runeId;
                else if (!runeName.empty()) savedRunes["gear"][slot]["rune"] = runeName;
                if (runeId || !runeName.empty()) runeRequired = true;
                else savedEmptyRunes.insert(slot);
            }else if(!sharedRune)savedEmptyRunes.insert(slot);
            const auto* liveItem = getEquipped(slot);
            const bool emptyPosition=positionEmpty(slot);
            if(!emptyPosition&&(!liveItem||!liveItem->id||!upgradesComplete(*liveItem)))incompleteRunes.insert(slot);
            if(liveItem&&liveItem->id&&!liveItem->upgrades.empty()&&liveItem->upgrades[0])
                liveRunes["gear"][slot]["rune_id"]=liveItem->upgrades[0];
            else if(emptyPosition||(liveItem&&liveItem->id&&upgradesComplete(*liveItem)&&liveItem->upgrades.empty()))
                observedEmptyRunes.insert(slot);
        }
        if (runeRequired) {
            const auto expected = AlterEgo::Composable::Semantics::Runes(savedRunes,savedEmptyRunes);
            auto observed = AlterEgo::Composable::Semantics::Runes(liveRunes,observedEmptyRunes);
            if(!incompleteRunes.empty())observed.known=false;
            const auto verdict = compareUpgrades(expected, observed,"Rune");
            auto label = [](const AlterEgo::Composable::Semantics::Summary& summary) {
                std::string str;
                for (const auto& [id, count] : summary.counts) {
                    if (!str.empty()) str += ", ";
                    str += std::to_string(count) + " x " + id;
                }
                return str.empty() ? std::string("(none)") : str;
            };
            if ((sharedRune&&savedArmorPieces < 6) ||
                verdict == AlterEgo::Composable::Semantics::Verdict::Unverified)
                result.AddUnverified("Runes", "Types / counts",
                    label(expected) + (!expected.known||(sharedRune&&savedArmorPieces<6)?" (incomplete requirement)":""), label(observed));
            else result.AddVerdict("Runes","Types / counts",verdict==AlterEgo::Composable::Semantics::Verdict::Match?AlterEgo::BuildComparison::Verdict::Match:AlterEgo::BuildComparison::Verdict::Different,label(expected),label(observed));
            result.SetLastRowLinks(AlterEgo::LINK_ITEM,gearLinks(savedRunes,{"rune_id"}),gearLinks(liveRunes,{"rune_id"}));
        }

        // Sigils are interchangeable between hands in a weapon set, but
        // weapon sets A and B remain distinct. Preserve item positions for
        // inspection and original game-facing export.
        for(const unsigned set:{0u,1u}){
            nlohmann::json savedSigils = {{"gear", nlohmann::json::object()}};
            nlohmann::json liveSigils = {{"gear", nlohmann::json::object()}};
            const auto weaponSlots=EquipmentChoice::TerrestrialWeaponSetSlots(set);
            bool required=false;
            bool unknownSigilIdentity = false;
            bool missingLiveSigilData = false;
            for (const char* slot : weaponSlots) {
                auto savedItem = saved.gear.find(slot);
                if (savedItem == saved.gear.end()) continue;
                const auto& gear = savedItem->second;
                if (gear.sigil_id || gear.sigil2_id || !gear.sigil.empty() || !gear.sigil2.empty()) {
                    required=true;
                    if (!gear.sigil.empty() && !gear.sigil_id) unknownSigilIdentity = true;
                    if (!gear.sigil2.empty() && !gear.sigil2_id) unknownSigilIdentity = true;
                    if (gear.sigil_id) savedSigils["gear"][slot]["sigil_id"] = gear.sigil_id;
                    else if (!gear.sigil.empty()) savedSigils["gear"][slot]["sigil"] = gear.sigil;
                    if (gear.sigil2_id) savedSigils["gear"][slot]["sigil2_id"] = gear.sigil2_id;
                    else if (!gear.sigil2.empty()) savedSigils["gear"][slot]["sigil2"] = gear.sigil2;
                }
            }
            for (const char* slot : weaponSlots) {
                if (!required) break;
                const auto* equipped = getEquipped(slot);
                if (!equipped||!equipped->id) {
                    // A qualified empty position contributes no sigils. An
                    // unobserved position cannot establish an empty set.
                    const auto resolution=AlterEgo::ResolveObservedComparisonEquipment(gearCharacter,slot,equipmentTab);
                    if(AlterEgo::KnownEmptyComparisonPosition(resolution,retrievedTabKnown))continue;
                    const std::string offhand=slot;
                    const char* main=offhand=="WeaponA2"?"WeaponA1":offhand=="WeaponB2"?"WeaponB1":nullptr;
                    if(main&&!equipped&&!resolution.ambiguous&&!resolution.physicalOnly&&!savedSigils["gear"].contains(slot)){
                        const auto* weapon=getEquipped(main);
                        const auto definition=weapon&&weapon->id?GW2API::GetItemInfo(weapon->id):nullptr;
                        if(definition&&EquipmentChoice::VerifiedTwoHandedMainForOffhand(offhand,weapon->id,*definition))
                            continue;
                    }
                    missingLiveSigilData = true;
                    continue;
                }
                if(!upgradesComplete(*equipped))missingLiveSigilData=true;
                if (!equipped->upgrades.empty() && equipped->upgrades[0])
                    liveSigils["gear"][slot]["sigil_id"] = equipped->upgrades[0];
                if (equipped->upgrades.size() > 1 && equipped->upgrades[1])
                    liveSigils["gear"][slot]["sigil2_id"] = equipped->upgrades[1];
            }
            if (required) {
                const auto expected = AlterEgo::Composable::Semantics::Sigils(savedSigils);
                const auto observed = AlterEgo::Composable::Semantics::Sigils(liveSigils,!missingLiveSigilData);
                auto label = [](const AlterEgo::Composable::Semantics::Summary& summary) {
                    std::string str;
                    for (const auto& [id, count] : summary.counts) {
                        if (!str.empty()) str += ", ";
                        str += std::to_string(count) + " x " + id;
                    }
                    return str.empty() ? std::string("(none)") : str;
                };
                const auto verdict = compareUpgrades(expected, observed,"Sigil");
                if (unknownSigilIdentity || missingLiveSigilData ||
                    verdict == AlterEgo::Composable::Semantics::Verdict::Unverified)
                    result.AddUnverified("Sigils", EquipmentChoice::TerrestrialWeaponSetLabel(set), label(expected), label(observed));
                else result.AddVerdict("Sigils",EquipmentChoice::TerrestrialWeaponSetLabel(set),verdict==AlterEgo::Composable::Semantics::Verdict::Match?AlterEgo::BuildComparison::Verdict::Match:AlterEgo::BuildComparison::Verdict::Different,label(expected),label(observed));
                result.SetLastRowLinks(AlterEgo::LINK_ITEM,gearLinks(savedSigils,{"sigil_id","sigil2_id"}),gearLinks(liveSigils,{"sigil_id","sigil2_id"}));
            }
        }

        // Aquatic runes use five shared armor pieces plus the breather.
        const auto waterHelm=std::find_if(saved.gear.begin(),saved.gear.end(),[](const auto& entry){
            return AlterEgo::CanonicalComparisonSlot(entry.first)=="HelmAquatic";});
        if(waterHelm!=saved.gear.end()){
            const auto& g=waterHelm->second;
            if(g.rune_id||!g.rune.empty()){
                const auto* observed=getEquipped("HelmAquatic");
                if(g.rune_id&&(positionEmpty("HelmAquatic")||(observed&&observed->id&&upgradesComplete(*observed)&&observed->upgrades.empty())))
                    addId("Aquatic","Breather rune",g.rune_id,0,itemName);
                else if(!g.rune_id||!observed||!observed->id||!upgradesComplete(*observed)||observed->upgrades.empty()||!observed->upgrades[0]){
                    const auto id=observed&&!observed->upgrades.empty()?observed->upgrades[0]:0u;
                    result.AddUnverified("Aquatic","Breather rune",g.rune_id?itemName(g.rune_id):g.rune,
                        id?itemName(id)+" (partial observation)":"Unverified");
                    result.SetLastRowLinks(AlterEgo::LINK_ITEM,{g.rune_id},{id});
                }
                else {
                    auto expected=savedRunes,actual=liveRunes;
                    expected["gear"]["Helm"]={{"rune_id",g.rune_id}};
                    actual["gear"]["Helm"]={{"rune_id",observed->upgrades[0]}};
                    auto underwaterEmpty=observedEmptyRunes;underwaterEmpty.erase("Helm");
                    auto underwaterSavedEmpty=savedEmptyRunes;underwaterSavedEmpty.erase("Helm");
                    const auto e=AlterEgo::Composable::Semantics::Runes(expected,underwaterSavedEmpty);
                    auto a=AlterEgo::Composable::Semantics::Runes(actual,underwaterEmpty);
                    if(std::any_of(incompleteRunes.begin(),incompleteRunes.end(),[](const auto& slot){return slot!="Helm";}))a.known=false;
                    const auto verdict=compareUpgrades(e,a,"Rune");
                    if(verdict==Effects::Verdict::Unverified){
                        const auto id=observed->upgrades[0];
                        result.AddVerdict("Aquatic","Breather rune",upgradeVerdict(compareUpgradeIds({g.rune_id},{id},true,"Rune")),itemName(g.rune_id),itemName(id));
                        result.SetLastRowLinks(AlterEgo::LINK_ITEM,{g.rune_id},{id});
                    }
                    else {
                        const auto label=[](const auto& summary){
                            std::string text;for(const auto& [key,count]:summary.counts){if(!text.empty())text+=", ";text+=std::to_string(count)+" x "+key;}return text;
                        };
                        result.AddVerdict("Aquatic","Underwater rune configuration",verdict==AlterEgo::Composable::Semantics::Verdict::Match?AlterEgo::BuildComparison::Verdict::Match:AlterEgo::BuildComparison::Verdict::Different,label(e),label(a));
                        result.SetLastRowLinks(AlterEgo::LINK_ITEM,gearLinks(expected,{"rune_id"}),gearLinks(actual,{"rune_id"}));
                    }
                }
            }
        }
        // Underwater weapons never pool upgrades with each other or land sets.
        for(const auto& [slot,g]:saved.gear){
            if(!AlterEgo::EquipmentChoice::IsAquaticWeaponSlot(slot))continue;
            if(!g.sigil_id&&!g.sigil2_id&&g.sigil.empty()&&g.sigil2.empty())continue;
            const auto* eq=getEquipped(slot);
            std::vector<uint32_t> expected,observed;
            if(g.sigil_id)expected.push_back(g.sigil_id);
            if(g.sigil2_id)expected.push_back(g.sigil2_id);
            if(eq&&eq->id)for(auto id:eq->upgrades)if(id)observed.push_back(id);
            const bool observedKnown=positionEmpty(slot)||(eq&&eq->id&&upgradesComplete(*eq));
            auto label=[&](const auto& ids){
                std::string s;for(auto id:ids){if(!s.empty())s+=", ";s+=itemName(id);}return s.empty()?std::string("Unknown"):s;
            };
            expected=AlterEgo::CanonicalUtilitySequence(std::move(expected));
            observed=AlterEgo::CanonicalUtilitySequence(std::move(observed));
            const auto field=AlterEgo::CanonicalComparisonSlot(slot)+" sigils";
            if((!g.sigil.empty()&&!g.sigil_id)||(!g.sigil2.empty()&&!g.sigil2_id)||!observedKnown)
                result.AddUnverified("Aquatic",field,label(expected),observedKnown&&observed.empty()?"(empty)":label(observed));
            else result.AddVerdict("Aquatic",field,upgradeVerdict(compareUpgradeIds(expected,observed,observedKnown,"Sigil")),label(expected),observed.empty()?"(empty)":label(observed));
            result.SetLastRowLinks(AlterEgo::LINK_ITEM,expected,observed);
        }

        // Slot mode is authoritative: compare only recorded physical requirements.
        if (AlterEgo::GetInfusionMode(saved)==AlterEgo::InfusionMode::Slots) {
            for(const auto& [slot,gear]:saved.gear){
                if(!AlterEgo::HasSlotInfusionData(gear))continue;
                if(slot=="Amulet"||slot=="Relic")continue;
                std::vector<AlterEgo::InfusionRequirement> wanted;
                for(size_t n=0;n<std::max(gear.infusion_ids.size(),gear.infusion_attributes.size());++n){
                    const uint32_t id=n<gear.infusion_ids.size()?gear.infusion_ids[n]:0;
                    const std::string attr=n<gear.infusion_attributes.size()?gear.infusion_attributes[n]:"";
                    if(id||!attr.empty())wanted.push_back({id,attr});
                }
                const auto* eq=getEquipped(slot);
                const char* infusionGroup=AlterEgo::IsAquaticComparisonSlot(slot)?"Aquatic":"Infusions";
                const auto infusionField=context.gearSlotDisplayName(slot)+std::string(" infusions");
                const bool empty=positionEmpty(slot);
                if(((!eq||!eq->id)&&!empty)||(!gear.infusion.empty()&&wanted.empty()&&!gear.infusion_snapshot)){
                    result.AddUnverified(infusionGroup,infusionField,"Recorded requirements","Equipment or exact metadata unavailable");
                    continue;
                }
                std::vector<AlterEgo::ObservedInfusion> installed;
                if(eq&&eq->id)for(auto id:eq->infusions)if(id)installed.push_back(GetObservedInfusion(id));
                const auto capacity=eq&&eq->id?
                    (partialLiveEquipment?(HasVerifiedNoInfusionSockets(*eq)?std::optional<std::size_t>{0}:std::nullopt):
                        VerifiedRetrievedInfusionCapacity(*eq)):std::nullopt;
                const bool observedKnown=empty||(eq&&(SocketEvidence::RetrievedListKnown(eq->infusions,
                    retrievedTabKnown&&!eq->physical_supplement&&eq->tab==equipmentTab)||
                    SocketEvidence::InfusionsComplete(*eq,capacity)));
                const auto verdict=AlterEgo::CompareInfusionRequirements(wanted,installed,observedKnown);
                std::string expected,actual;
                for(const auto& item:wanted){
                    if(!expected.empty())expected+=", ";
                    expected+=item.attribute.empty()?itemName(item.exactId):InfusionAttributeLabel(item.attribute);
                }
                for(const auto& item:installed){
                    if(!actual.empty())actual+=", ";
                    actual+=itemName(item.itemId);
                }
                if(expected.empty())expected="(none)";
                if(actual.empty())actual=observedKnown?"(none)":"Unknown";
                if(verdict==AlterEgo::InfusionMatchVerdict::NotVerified)
                    result.AddUnverified(infusionGroup,infusionField,expected,actual+(observedKnown?" (metadata pending)":" (incomplete observation)"));
                else result.Add(infusionGroup,infusionField,"equivalent",
                    verdict==AlterEgo::InfusionMatchVerdict::Matches?"equivalent":"different",expected,actual);
                std::vector<uint32_t> exact;for(const auto& requirement:wanted)if(requirement.attribute.empty()&&requirement.exactId)exact.push_back(requirement.exactId);
                result.SetLastRowLinks(AlterEgo::LINK_ITEM,std::move(exact),eq&&eq->id?eq->infusions:std::vector<uint32_t>{});
            }
        }

        if (saved.relic_id || !saved.relic_name.empty()) {
            const auto* eq = getEquipped("Relic");
            uint32_t id = eq ? eq->id : 0;
            const auto info = AlterEgo::GW2API::GetItemInfo(id);
            const auto savedInfo = saved.relic_id==id?info:AlterEgo::GW2API::GetItemInfo(saved.relic_id);
            const auto kind=[](uint32_t itemId,const auto& definition){
                if(!itemId||!definition||definition->id!=itemId||definition->verified_at<=0||
                    definition->type!="Relic"||definition->rarity.empty())return RelicEffectIdentity::Unknown;
                return definition->rarity=="Legendary"?RelicEffectIdentity::Configurable:RelicEffectIdentity::Fixed;
            };
            const auto expectedKind=kind(saved.relic_id,savedInfo),observedKind=kind(id,info);
            const auto expectedName=saved.relic_name.empty()?itemName(saved.relic_id):saved.relic_name;
            const auto skin=eq&&eq->skin?GW2API::GetSkinInfo(eq->skin):nullptr;
            const auto observedName=id?EquipmentChoice::ResolvedRelicName(
                info?info->name:std::string{},skin?skin->name:std::string{},observedKind==RelicEffectIdentity::Configurable):std::string{};
            const bool empty=positionEmpty("Relic");
            const auto expectedEffectName=!saved.relic_name.empty()?saved.relic_name:
                savedInfo?savedInfo->name:std::string{};
            const auto verdict=CompareRelicRequirement(saved.relic_id,expectedEffectName,expectedKind,
                id,observedName,observedKind,empty);
            const auto display=empty?std::string("(empty)"):!id?std::string("Relic not observed"):
                EquipmentChoice::SpecificRelicName(observedName)?observedName:
                observedKind==RelicEffectIdentity::Configurable?std::string("Legendary Relic (selected effect not reported)"):
                std::string("Relic metadata not resolved");
            result.AddVerdict("Relic","Effect",verdict,expectedName,display);
            result.SetLastRowLinks(AlterEgo::LINK_ITEM,{saved.relic_id,0,0},{id,0,0});
        }
    }

    // Compare the *total bonuses* as minimum requirements. AR caps at 150.
    // Source-wide imported infusion counts and per-slot snapshots use the same
    // calculator; unknown metadata is never reported as a mismatch.
    const auto mode=AlterEgo::GetInfusionMode(saved);
    if (mode==AlterEgo::InfusionMode::Conflict) {
        result.AddUnverified("Infusions", "Mode", "Mixed legacy requirements", "Resolve in Loadout Edit");
    } else if (mode==AlterEgo::InfusionMode::Totals) {
        const auto requiredTotals=GetSavedInfusionSummary(saved);
        // Aggregate guide targets are terrestrial. Compare each configured land
        // weapon set independently; never add the alternate set or aquatic gear.
        const auto available=LiveInfusionConfigurations(gearCharacter,equipmentTab);
        const bool specified=std::any_of(saved.gear.begin(),saved.gear.end(),[](const auto& entry){
            const auto& slot=entry.first;const auto& gear=entry.second;
            return (slot=="WeaponA1"||slot=="WeaponA2"||slot=="WeaponB1"||slot=="WeaponB2")&&
                GearEdit::HasComparisonGearRequirement(gear);
        });
        auto configs=specified?SavedInfusionConfigurations(saved):available;
        configs.erase(std::remove_if(configs.begin(),configs.end(),[](auto c){
            return c==InfusionConfig::WaterA||c==InfusionConfig::WaterB;
        }),configs.end());
        for(auto config:configs){
        const auto liveTotals=GetLiveInfusionSummary(gearCharacter,equipmentTab,config,partialLiveEquipment!=nullptr);
        const bool observedComplete=liveTotals.observationsComplete;
        // Keep the semantic set coordinate even for a single configured set.
        const std::string prefix=std::string(AlterEgo::InfusionConfigurationLabel(config))+" / ";
        if (!requiredTotals.complete || !liveTotals.complete ||
            (!observedComplete&&(gearCharacter.equipment.empty()||
                std::find(available.begin(),available.end(),config)==available.end()))) {
            result.AddUnverified("Infusion totals", prefix+"Totals", "Unknown", "Metadata unavailable");
        } else {
            const int minAR = AlterEgo::AgonyRequirement(requiredTotals.agonyResistance);
            if (minAR > 0) {
                if(liveTotals.agonyResistance<minAR&&!observedComplete)
                    result.AddUnverified("Infusion totals",prefix+"Agony Resistance",std::to_string(minAR),"Incomplete observations");
                else result.Add("Infusion totals", prefix+"Agony Resistance",
                    "sufficient", liveTotals.agonyResistance >= minAR ? "sufficient" : "low",
                    std::to_string(requiredTotals.agonyResistance) +
                        " (minimum " + std::to_string(minAR) + ")",
                    std::to_string(liveTotals.agonyResistance));
            }
            for (const auto& [attr, target] : requiredTotals.stats) {
                if (target <= 0) continue;
                auto it = liveTotals.stats.find(attr);
                const int current = it == liveTotals.stats.end() ? 0 : it->second;
                if(current<target&&!observedComplete)
                    result.AddUnverified("Infusion totals",prefix+InfusionAttributeLabel(attr),"+"+std::to_string(target),"Incomplete observations");
                else result.Add("Infusion totals", prefix+InfusionAttributeLabel(attr),
                    "sufficient", current >= target ? "sufficient" : "low",
                    "+" + std::to_string(target), "+" + std::to_string(current));
            }
        }
        }
    }
    // Recognition coverage is separate from the directional comparison rows:
    // a partial requirement may match without proving a complete Loadout.
    bool completeBuild=liveCharacter.scope_stamps[AlterEgo::CharacterScopes::Index(AlterEgo::CharacterScopes::Builds)]>0;
    for(int i=0;i<3;++i)completeBuild=completeBuild&&
        (saved.specializations[i].spec_id||saved.specializations[i].explicitly_empty)&&
        (live.specializations[i].spec_id||live.specializations[i].explicitly_empty);
    std::set<std::string> recorded;
    for(const auto& [slot,g]:saved.gear)
        if(g.item_id||g.stat_id||!g.stat_name.empty()||!g.weapon_type.empty())
            recorded.insert(AlterEgo::CanonicalComparisonSlot(slot));
    if(saved.relic_id||!saved.relic_name.empty())recorded.insert("Relic");
    bool completeGear=gearCharacter.scope_stamps[AlterEgo::CharacterScopes::Index(AlterEgo::CharacterScopes::Tabs)]>0;
    bool hasLand=false;
    for(const auto& e:gearCharacter.equipment){
        const auto slot=AlterEgo::CanonicalComparisonSlot(e.slot);
        if(!e.id||!AlterEgo::IsEquipmentInCapturedBuild(slot,e.tab,equipmentTab)||AlterEgo::IsAquaticComparisonSlot(slot))continue;
        hasLand=true;
        // Read-only relic evidence can verify a requirement without proving
        // complete retrieved configuration coverage.
        const auto resolution=AlterEgo::ResolveComparisonEquipment(gearCharacter.equipment,slot,equipmentTab);
        if(resolution.ambiguous||resolution.physicalOnly||!recorded.count(slot))completeGear=false;
    }
    bool aquaticPartial=false;
    if(std::any_of(saved.gear.begin(),saved.gear.end(),[](const auto& entry){
        return AlterEgo::IsAquaticComparisonSlot(entry.first)&&GearEdit::HasComparisonGearRequirement(entry.second);
    })){
        for(const auto& e:gearCharacter.equipment){
            const auto slot=AlterEgo::CanonicalComparisonSlot(e.slot);
            if(e.id&&e.tab==equipmentTab&&AlterEgo::IsAquaticComparisonSlot(slot)){
                const auto resolution=AlterEgo::ResolveComparisonEquipment(gearCharacter.equipment,slot,equipmentTab);
                if(resolution.ambiguous||resolution.physicalOnly||!recorded.count(slot))aquaticPartial=true;
            }
        }
    }
    result.SetCoverage(completeBuild,completeGear&&hasLand&&!recorded.empty(),aquaticPartial);
    if(partialLiveEquipment)result.MarkPartialLiveEquipment();
    result.MarkRequirementsEvaluated();
    return result;
}

}
