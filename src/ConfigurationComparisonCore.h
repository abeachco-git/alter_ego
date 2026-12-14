#pragma once
#include "CharacterBuildTypes.h"
#include "BuildCompareCore.h"
#include "EquipmentChoiceCore.h"
#include "InfusionTotalsCore.h"
#include "LiveConfiguration.h"
#include <iterator>

namespace AlterEgo::ConfigurationComparison {
// Preserve a manual retrieved vector index. Automatic selection uses the
// exact semantic active marker, never a fabricated retrieved index.
inline int DetailBuildIndex(const Character& ch,int manual,int observed){
    return ComparisonSelection::BuildIndex(ch,manual,ComparisonSelection::RetrievedBuildIndex(ch),observed);
}
inline int DetailEquipmentTab(int manual,int retrieved,int observed,int maxTab){
    const int active=observed>0?observed:retrieved;
    return manual>0&&manual<=maxTab?manual:active>0&&active<=maxTab?active:1;
}
// A comparison-only overlay; neither durable source is changed. Unknown
// Live fields may use an exact retrieved tab, but never use an API body
// across an ambiguous tab or contradictory current configuration.
struct BuildFallback {
    BuildTemplate value;
    uint8_t lines=0;
    std::array<uint8_t,3> traits{};
    bool heal=false,utilities=false,elite=false,aquatic=false,pets=false,legends=false,weapons=false;
    bool Any()const{return lines||traits[0]||traits[1]||traits[2]||heal||utilities||elite||aquatic||pets||legends||weapons;}
    bool IsApi(const ComparisonRow& row)const{
        if(row.group=="Specializations"||row.group=="Traits"){
            const char* tiers[]={"Adept","Master","Grandmaster"};
            for(unsigned i=0;i<3;++i){
                const auto label="Line "+std::to_string(i+1);
                if((lines&(1u<<i))&&(row.field==label||row.field.rfind(label+" ",0)==0))return true;
                if(row.group=="Traits")for(unsigned j=0;j<3;++j)
                    if((traits[i]&(1u<<j))&&row.field==label+" "+tiers[j])return true;
            }
        }
        if(row.group=="Terrestrial skills")return row.field=="Heal"?heal:row.field=="Utilities"?utilities:row.field=="Elite"&&elite;
        if(row.group=="Aquatic skills")return aquatic;
        if(row.group=="Ranger pets")return pets;
        if(row.group=="Revenant stances")return legends;
        if(row.group=="Terrestrial first stance")return legends;
        if(row.group=="Aquatic first stance")return legends&&aquatic;
        return row.group=="Build"&&row.field=="Weapon proficiency IDs"&&weapons;
    }
};
inline bool KnownSkillBar(const SkillBar& b){
    return b.heal||b.elite||b.utilities[0]||b.utilities[1]||b.utilities[2]||b.empty_slots;
}
inline bool KnownUtilities(const SkillBar& b){
    return b.utilities[0]||b.utilities[1]||b.utilities[2]||(b.empty_slots&14u);
}
inline BuildFallback Build(const Character& owner,const BuildTemplate& current,bool selectionConflict,uint32_t protection=0){
    BuildFallback out;out.value=current;
    if(selectionConflict||!owner.scope_stamps[CharacterScopes::Index(CharacterScopes::Builds)]||
       current.tab<=0||current.profession!=owner.profession)return out;
    const BuildTemplate* api=nullptr;
    for(const auto& b:owner.build_tabs)if(b.tab==current.tab){
        if(api)return out;
        api=&b;
    }
    if(!api||api->profession!=current.profession)return out;
    // A specialization disagreement protects dependent skill/companion
    // fallback, not independent specialization lines. Traits may only be
    // borrowed against the exact matching specialization identity.
    bool specializationConflict=false;
    for(int i=0;i<3;++i){
        auto& dst=out.value.specializations[i];const auto& src=api->specializations[i];
        const unsigned base=1+4*i;
        const uint32_t blocked=(protection>>base)&15u;
        if(blocked|| (dst.spec_id&&dst.spec_id!=src.spec_id)||
           (dst.explicitly_empty&&src.spec_id))specializationConflict=true;
        // An empty tier without a qualified identity is still current
        // evidence. Do not import an older specialization over that line.
        if(!dst.spec_id&&!dst.explicitly_empty&&dst.empty_traits){
            specializationConflict=true;
            continue;
        }
        if(!dst.spec_id&&!dst.explicitly_empty&&!blocked&&(src.spec_id||src.explicitly_empty)){
            dst=src;out.lines|=static_cast<uint8_t>(1u<<i);
            continue;
        }
        if(!dst.spec_id||dst.spec_id!=src.spec_id||(blocked&1u))continue;
        for(unsigned j=0;j<3;++j){
            const auto bit=1u<<j;
            // An explicitly unselected tier is comparable evidence, unlike
            // an omitted zero. Do not splice dependent API fields across
            // a known positive/empty contradiction in either direction.
            const bool dstKnown=dst.traits[j]>0||(dst.traits[j]==0&&(dst.empty_traits&bit));
            const bool srcKnown=src.traits[j]>0||(src.traits[j]==0&&(src.empty_traits&bit));
            if(dstKnown&&srcKnown&&dst.traits[j]!=src.traits[j])specializationConflict=true;
            if((blocked&(2u<<j))||dst.traits[j]||(dst.empty_traits&bit))continue;
            if(src.traits[j]>0||(src.empty_traits&bit)){
                dst.traits[j]=src.traits[j];dst.empty_traits|=src.empty_traits&bit;
                out.traits[i]|=static_cast<uint8_t>(bit);
            }
        }
    }
    if(specializationConflict)return out;
    const uint32_t skills=protection>>13;
    auto& dst=out.value.terrestrial_skills;const auto& src=api->terrestrial_skills;
    if(current.profession=="Revenant"){
        // Never mix stance palettes or identities from two sources.
        if(!skills&&!out.value.legends_known&&api->legends_known&&!KnownSkillBar(dst)){
            dst=src;out.value.legends=api->legends;out.value.legends_known=true;
            out.value.legends_empty_slots=api->legends_empty_slots;out.legends=true;
        }
    }else{
        if(!(skills&1u)&&!dst.heal&&!(dst.empty_slots&1u)&&(src.heal||(src.empty_slots&1u))){
            dst.heal=src.heal;dst.empty_slots|=src.empty_slots&1u;out.heal=true;
        }
        // All three utility choices are a semantic set. A partial positive
        // set cannot be completed by copying an older slot position.
        if(!(skills&14u)&&!KnownUtilities(dst)&&KnownUtilities(src)){
            std::copy(std::begin(src.utilities),std::end(src.utilities),std::begin(dst.utilities));
            dst.empty_slots|=src.empty_slots&14u;out.utilities=true;
        }
        if(!(skills&16u)&&!dst.elite&&!(dst.empty_slots&16u)&&(src.elite||(src.empty_slots&16u))){
            dst.elite=src.elite;dst.empty_slots|=src.empty_slots&16u;out.elite=true;
        }
        if(current.profession=="Ranger"&&!out.value.pets_known&&api->pets_known){
            out.value.pets=api->pets;out.value.pets_known=true;out.pets=true;
        }
    }
    if(!KnownSkillBar(out.value.aquatic_skills)&&KnownSkillBar(api->aquatic_skills)&&
       (current.profession!="Revenant"||out.legends)){
        out.value.aquatic_skills=api->aquatic_skills;out.aquatic=true;
    }
    if(!out.value.weapons_known&&out.value.weapons.empty()&&(api->weapons_known||!api->weapons.empty())){
        out.value.weapons=api->weapons;out.value.weapons_known=api->weapons_known;out.weapons=true;
    }
    return out;
}

// These bits describe values copied for comparison, not live instance
// identity. Exact same slot/tab/base ID is necessary but does not prove
// that a legendary or duplicate item is the same configured instance.
enum EquipmentFallbackField : unsigned {Base=1,Stat=2,Upgrades=4,Infusions=8,Skin=16};
struct EquipmentFallback {
    Character value;
    std::map<std::string,unsigned> api;
    // The API collection is wholly borrowed, not unioned. A current partial
    // positive corroborates only its subset, so direct rows remain mixed.
    std::map<std::string,unsigned> corroborated;
    bool Any()const{return !api.empty();}
    bool Has(const std::string& slot,unsigned mask)const{
        const auto it=api.find(CanonicalComparisonSlot(slot));
        return it!=api.end()&&(it->second&mask);
    }
    template<class Filter> bool AnyOf(unsigned mask,Filter filter)const{
        for(const auto& [slot,bits]:api)if((bits&mask)&&filter(slot))return true;
        return false;
    }
    // Exact-base, whole-field fallback passed the same slot identity and
    // protection checks as direct comparisons. Do not promote aggregates
    // that borrow a base item or supplement a partial positive collection.
    template<class Filter> ComparisonSource AggregateSource(unsigned collection,Filter filter)const{
        bool borrowed=false;
        for(const auto& [slot,bits]:api){
            if(!filter(slot)||!(bits&(Base|collection)))continue;
            if(bits&Base)return ComparisonSource::MixedApiLive;
            const auto known=corroborated.find(slot);
            if(known!=corroborated.end()&&(known->second&collection))
                return ComparisonSource::MixedApiLive;
            borrowed=true;
        }
        return borrowed?ComparisonSource::CompatibleApiLive:ComparisonSource::PartialLive;
    }
    ComparisonSource Source(const ComparisonRow& row)const{
        const auto partial=ComparisonSource::PartialLive;
        const auto fallback=ComparisonSource::ApiFallback;
        const auto mixed=ComparisonSource::MixedApiLive;
        const auto armor=[](const std::string& s){
            return std::any_of(std::begin(EquipmentChoice::ArmorDisplaySlots),std::end(EquipmentChoice::ArmorDisplaySlots),
                [&](const char* slot){return s==slot;});
        };
        const auto landWeapon=[](const std::string& s){
            return std::any_of(std::begin(EquipmentChoice::WeaponDisplaySlots),std::end(EquipmentChoice::WeaponDisplaySlots),
                [&](const char* slot){return s==slot;});
        };
        // A wholly borrowed collection on an exact same-base position is
        // distinct from a supplemented partial collection or borrowed base.
        if(row.group=="Runes")return AggregateSource(Upgrades,armor);
        if(row.group=="Sigils"){
            for(const unsigned set:{0u,1u})
                if(row.field==EquipmentChoice::TerrestrialWeaponSetLabel(set))
                    return AggregateSource(Upgrades,[&](const auto& slot){
                        return EquipmentChoice::InTerrestrialWeaponSet(slot,set);
                    });
            return AggregateSource(Upgrades,landWeapon);
        }
        if(row.group=="Infusion totals"){
            for(auto config:{InfusionConfiguration::LandA,InfusionConfiguration::LandB}){
                const std::string prefix=std::string(InfusionConfigurationLabel(config))+" / ";
                if(row.field.rfind(prefix,0)==0)return AggregateSource(Infusions,[&](const auto& slot){
                    return InfusionSlotInConfiguration(slot,config);
                });
            }
            // Older diagnostic callers without a set coordinate remain conservative.
            return AggregateSource(Infusions,[](const std::string& s){return !IsAquaticComparisonSlot(s);});
        }
        if(row.group=="Relic")return Has("Relic",Base|Skin)?fallback:partial;
        if(row.group=="Aquatic"&&row.field=="Underwater rune configuration")
            return AggregateSource(Upgrades,[&](const std::string& s){return s=="HelmAquatic"||(armor(s)&&s!="Helm");});
        if(row.group=="Aquatic"&&row.field=="Breather rune"){
            const auto known=corroborated.find("HelmAquatic");
            if(known!=corroborated.end()&&(known->second&Upgrades))return mixed;
            return Has("HelmAquatic",Base|Upgrades)?fallback:partial;
        }
        const auto field=EquipmentChoice::ComparisonDisplayField(row.field).label;
        for(const auto& [slot,bits]:api){
            const auto label=EquipmentChoice::ComparisonDisplayField(slot).label;
            const bool direct=CanonicalComparisonSlot(row.field)==slot||field==label;
            const bool infusion=field==label+" infusions";
            const bool sigils=field==label+" sigils";
            const auto known=corroborated.find(slot);
            const auto partialBits=known==corroborated.end()?0u:known->second;
            if(infusion&&(bits&(Base|Infusions)))return (partialBits&Infusions)?mixed:fallback;
            if(sigils&&(bits&(Base|Upgrades)))return (partialBits&Upgrades)?mixed:fallback;
            if(!direct)continue;
            if(row.group=="Equipment stats")return (bits&Stat)?fallback:(bits&Base)?fallback:partial;
            if(row.group=="Equipment"||row.group=="Exact item IDs"||row.group=="Weapon types")
                return (bits&Base)?fallback:partial;
            // Aquatic uses the same row label for base IDs, stats and weapon
            // types. Do not ascribe an ambiguous mixed row to a pure source.
            if(row.group=="Aquatic")return (bits&Base)?fallback:(bits&Stat)?mixed:partial;
        }
        return partial;
    }
};
inline bool ConfigurationSlot(const std::string& slot){
    const auto in=[&](const auto& slots){return std::any_of(std::begin(slots),std::end(slots),
        [&](const char* s){return slot==s;});};
    return slot=="Relic"||in(EquipmentChoice::ArmorDisplaySlots)||in(EquipmentChoice::TrinketDisplaySlots)||
        in(EquipmentChoice::WeaponDisplaySlots)||in(EquipmentChoice::AquaticDisplaySlots);
}
// Multiset containment preserves duplicates. Agreement with a positive
// subset is not proof of the rest of an older complete collection.
inline bool CompatibleComponentSubset(const std::vector<uint32_t>& partial,const std::vector<uint32_t>& complete){
    if(partial.size()>complete.size()||
        std::any_of(complete.begin(),complete.end(),[](auto id){return !id;}))return false;
    for(const auto id:partial)
        if(!id||std::count(partial.begin(),partial.end(),id)>std::count(complete.begin(),complete.end(),id))return false;
    return true;
}
// Selection uncertainty remains a whole-body barrier. A retained field
// contradiction protects only the dependent coordinate of an exact body.
inline EquipmentFallback Equipment(const Character& owner,const Character& current,bool contradicted,
    const std::array<uint32_t,GWL_EQUIP_RELIC+1>& protection={}){
    EquipmentFallback out;out.value=current;
    const int tab=current.active_equipment_tab;
    if(contradicted||tab<=0||current.profession!=owner.profession)return out;
    const bool retrievedTabs=owner.scope_stamps[CharacterScopes::Index(CharacterScopes::Tabs)]>0;
    // Ordinary gear requires exact retrieved tab rows. A positively reported
    // physical relic has its own qualified shared/associated source contract.
    std::map<std::string,const EquipmentItem*> api;
    std::set<std::string> ambiguous;
    if(retrievedTabs)for(const auto& item:owner.equipment){
        const auto slot=CanonicalComparisonSlot(item.slot);
        if(item.tab!=tab||item.physical_supplement||!ConfigurationSlot(slot))continue;
        if(!api.emplace(slot,&item).second)ambiguous.insert(slot);
    }
    const auto relic=ResolveObservedComparisonEquipment(owner,"Relic",tab);
    if(relic.ambiguous)ambiguous.insert("Relic");
    if(relic.item&&relic.item->id&&
       (relic.item->physical_supplement||(retrievedTabs&&(relic.item->tab==tab||owner.active_equipment_tab==tab))))
        api.emplace("Relic",relic.item);
    const auto mask=[&](const std::string& slot){
        for(uint32_t position=1;position<=GWL_EQUIP_RELIC;++position)
            if(slot==Live::Configuration::EquipmentSlot(position))return protection[position];
        return uint32_t{0};
    };
    // Do not assemble a stale opposite hand when the observed weapon set
    // has changed. Compare the original Live body, not the growing overlay.
    const auto pairChanged=[&](const std::string& slot){
        std::string other;
        if(slot=="WeaponA1")other="WeaponA2";
        else if(slot=="WeaponA2")other="WeaponA1";
        else if(slot=="WeaponB1")other="WeaponB2";
        else if(slot=="WeaponB2")other="WeaponB1";
        else return false;
        if((mask(other)&3u)||ambiguous.count(other))return true;
        const auto live=ResolveExactEquipmentRow(current.equipment,other,tab);
        if(live.ambiguous||live.physicalOnly)return true;
        if(!live.item)return false;
        const auto old=api.find(other);
        if(old==api.end())return live.item->id!=0;
        return live.item->id!=old->second->id;
    };
    // Missing rows remain unknown unless there is a positive API row;
    // no missing slot or implicit empty socket is inferred from a scope.
    for(const auto& [slot,src]:api){
        const auto blocked=mask(slot);
        if(ambiguous.count(slot)||!src->id||src->explicitly_empty||(blocked&3u))continue;
        const auto exact=ResolveExactEquipmentRow(current.equipment,slot,tab);
        if(exact.ambiguous||exact.physicalOnly)continue;
        auto dst=std::find_if(out.value.equipment.begin(),out.value.equipment.end(),[&](const auto& item){
            return item.tab==tab&&CanonicalComparisonSlot(item.slot)==slot;
        });
        unsigned bits=0;
        if(dst==out.value.equipment.end()){
            if(blocked||pairChanged(slot))continue;
            EquipmentItem item;item.tab=tab;item.slot=slot;item.id=src->id;
            out.value.equipment.push_back(std::move(item));
            dst=std::prev(out.value.equipment.end());bits|=Base;
        }
        if(dst->explicitly_empty||dst->id!=src->id||dst->physical_supplement)continue;
        if(!(blocked&4u)&&!dst->stat_id&&!dst->stat_explicitly_empty&&src->stat_id){dst->stat_id=src->stat_id;bits|=Stat;}
        // Retrieved appearance is explicitly fallback, never a current dye
        // claim. Do not transfer old dyes onto an observed skin.
        if(!(blocked&~31u)&&!dst->skin&&src->skin&&!src->skin_unavailable){dst->skin=src->skin;bits|=Skin;}
        const auto collection=[&](unsigned field,auto& values,bool& complete,const auto& older,bool olderComplete){
            if(complete||!olderComplete||!CompatibleComponentSubset(values,older))return;
            if(!values.empty())out.corroborated[slot]|=field;
            values=older;complete=true;bits|=field;
        };
        if(!(blocked&8u))collection(Upgrades,dst->upgrades,dst->upgrades_observed,src->upgrades,src->upgrades_observed);
        if(!(blocked&16u))collection(Infusions,dst->infusions,dst->infusions_observed,src->infusions,src->infusions_observed);
        if(bits)out.api.emplace(slot,bits);
    }
    return out;
}
}
