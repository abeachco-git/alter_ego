#pragma once
#include "../include/gw2live_validation.hpp"
#include "BuildCompareCore.h"
#include "CharacterBuildTypes.h"
#include "RefreshPolicy.h"
#include "EquipmentChoiceCore.h"
#include "GearEditCore.h"
#include "TooltipCore.h"
#include <limits>

namespace AlterEgo::Live::Configuration {
// Only positive contradictions invalidate recognition. A partial agreement
// cannot prove a full match or advance API freshness.
inline bool Positive(GWL_U32 id){return id.state==GWL_VALUE_KNOWN&&id.value!=0;}
template<class Catalog>
uint32_t ResolveLine(const GWL_BuildRow& row,unsigned line,const std::string& profession){
    if(line>=3||profession.empty())return 0;
    for(auto id:row.traits[line])if(!Positive(id)||id.value>static_cast<uint32_t>((std::numeric_limits<int>::max)()))return 0;
    uint32_t resolved=0;
    for(auto id:Catalog::GetProfessionSpecIds(profession)){
        const auto spec=Catalog::GetSpecInfo(id);
        if(!spec||spec->verified_at<=0||spec->id!=id||spec->profession!=profession||
           spec->major_traits.size()!=9||(spec->elite&&line!=2))continue;
        bool valid=true;
        for(unsigned tier=0;tier<3;++tier){
            const auto first=spec->major_traits.begin()+3*tier;
            if(std::find(first,first+3,row.traits[line][tier].value)==first+3)valid=false;
        }
        if(!valid)continue;
        if(resolved&&resolved!=id)return 0;
        resolved=id;
    }
    const auto declared=row.specializations[line];
    return Positive(declared)&&declared.value!=resolved?0:resolved;
}
// Qualification is shared by comparison and projection. Only positive
// catalog-qualified IDs enter the partial active template.
template<class Catalog>
uint32_t ResolveSkill(GWL_U32 id,unsigned position,const std::string& profession){
    // Stance-dependent skill semantics are not qualified by direct IDs.
    // Both projection and contradiction checks must use the same boundary.
    if(position>=5||!Positive(id)||profession.empty()||profession=="Revenant")return 0;
    const auto info=Catalog::GetSkillInfo(id.value);
    return info&&info->id==id.value&&info->verified_at>0&&
        info->type==(position==0?"Heal":position==4?"Elite":"Utility")&&
        std::find(info->professions.begin(),info->professions.end(),profession)!=info->professions.end()?id.value:0;
}
template<class Catalog>
std::optional<BuildTemplate> ProjectQualifiedBuild(const GWL_BuildRow& row,const std::string& profession){
    if(!gwl_contract::row(row)||row.active.state!=GWL_VALUE_KNOWN||profession.empty())return {};
    BuildTemplate out;out.tab=static_cast<int>(row.index)+1;out.is_active=row.active.value!=0;out.profession=profession;
    bool known=false;
    for(unsigned line=0;line<3;++line){
        auto& spec=out.specializations[line];
        spec.spec_id=ResolveLine<Catalog>(row,line,profession);
        if(!spec.spec_id)continue;
        known=true;
        for(unsigned tier=0;tier<3;++tier)spec.traits[tier]=static_cast<int>(row.traits[line][tier].value);
    }
    // Stance-dependent skill semantics require independently qualified
    // companion context. Do not substitute direct IDs for stance palettes.
    if(profession!="Revenant"){
        auto& bar=out.terrestrial_skills;
        uint32_t* slots[]={&bar.heal,&bar.utilities[0],&bar.utilities[1],&bar.utilities[2],&bar.elite};
        for(unsigned i=0;i<5;++i){*slots[i]=ResolveSkill<Catalog>(row.skills[i],i,profession);known=known||*slots[i]!=0;}
    }
    // Unknown fields stay unknown: no borrowed aquatic, companion or
    // proficiency evidence, no manufactured empty flags, no API clock.
    return known?std::optional<BuildTemplate>(std::move(out)):std::nullopt;
}
// Scope and semantic tab identity are checked before projecting a body.
// A missing row or a row with no qualified positive fields stays unknown.
template<class Catalog>
std::optional<BuildTemplate> ProjectBuildTab(const std::vector<GWL_BuildRow>& rows,const std::string& profession,
    GWL_ConfigurationScope scope,int tab){
    if(tab<=0||tab>static_cast<int>(GWL_MAX_TEMPLATES)||
       !gwl_contract::scoped_build(scope,rows.data(),static_cast<uint32_t>(rows.size())))return {};
    for(const auto& row:rows)if(static_cast<int>(row.index)+1==tab)
        return ProjectQualifiedBuild<Catalog>(row,profession);
    return {};
}
template<class Catalog>
std::optional<BuildTemplate> ProjectActiveBuild(const GWL_BuildRow& row,const std::string& profession){
    if(!gwl_contract::scoped_build(GWL_CONFIGURATION_ACTIVE,&row,1))return {};
    return ProjectQualifiedBuild<Catalog>(row,profession);
}
// Each field is compared independently. Absence of comparison is not
// evidence of agreement; a partial observation cannot erase a contradiction.
struct Differences {
    uint32_t comparable=0,contradictory=0;
    void Compare(unsigned field,bool different){
        const uint32_t bit=uint32_t{1}<<field;
        comparable|=bit;
        if(different)contradictory|=bit;else contradictory&=~bit;
    }
    void Reconcile(const Differences& next){
        contradictory=(contradictory&~next.comparable)|next.contradictory;
        comparable|=next.comparable;
    }
    bool Conflict()const{return contradictory!=0;}
};
// Selection is a single independent fact; every body field belongs to
// its semantic template, regardless of the row's activation status.
template<class Body> struct TemplateConflicts {
    Differences selection;
    std::array<Body,GWL_MAX_TEMPLATES+1> bodies{};
    static bool ValidTab(int tab){return tab>0&&tab<=static_cast<int>(GWL_MAX_TEMPLATES);}
    const Body* BodyFor(int tab)const{return ValidTab(tab)?&bodies[tab]:nullptr;}
    void Reconcile(int tab,const Body& body,const Differences& marker={}){
        if(!ValidTab(tab))return;
        selection.Reconcile(marker);bodies[tab].Reconcile(body);
    }
    bool Conflict()const{
        return selection.Conflict()||std::any_of(bodies.begin(),bodies.end(),[](const auto& d){return d.Conflict();});
    }
};
struct BuildConflicts : TemplateConflicts<Differences> {
    void Reconcile(int tab,Differences next,bool active){
        const Differences marker=active?Differences{next.comparable&1u,next.contradictory&1u}:Differences{};
        next.comparable&=~1u;next.contradictory&=~1u;
        TemplateConflicts::Reconcile(tab,next,marker);
    }
    uint32_t BodyMask(int tab)const{
        const auto* body=BodyFor(tab);return body?body->contradictory:0;
    }
};
// Slot bits: occupancy, base item, stat, upgrades, infusions, skin. Dependency
// retirement is distinct from field agreement, and requires an admitted
// replacement or empty base at this exact semantic coordinate.
struct EquipmentSlotDifferences : Differences {
    uint32_t retired=0;
    void Reconcile(const EquipmentSlotDifferences& next){
        contradictory&=~next.retired;comparable&=~next.retired;
        Differences::Reconcile(next);
    }
};
struct EquipmentBodyConflicts {
    std::array<EquipmentSlotDifferences,GWL_EQUIP_RELIC+1> slots{};
    void Reconcile(const EquipmentBodyConflicts& next){
        for(size_t i=1;i<slots.size();++i)slots[i].Reconcile(next.slots[i]);
    }
    bool Conflict()const{
        return std::any_of(slots.begin(),slots.end(),[](const auto& d){return d.Conflict();});
    }
    auto Mask()const{
        std::array<uint32_t,GWL_EQUIP_RELIC+1> out{};
        for(size_t i=1;i<slots.size();++i)out[i]=slots[i].contradictory;
        return out;
    }
};
struct EquipmentConflicts : TemplateConflicts<EquipmentBodyConflicts> {
    auto BodyMask(int tab)const{
        const auto* body=BodyFor(tab);
        return body?body->Mask():EquipmentBodyConflicts{}.Mask();
    }
    bool BodyConflict(int tab)const{
        const auto* body=BodyFor(tab);return body&&body->Conflict();
    }
};
// One exact-template acquisition's observations, not a retained owner.
struct EquipmentObservation {
    Differences equipmentTab;
    EquipmentBodyConflicts body;
    bool Conflict()const{return equipmentTab.Conflict()||body.Conflict();}
};
struct Conflicts {
    BuildConflicts build;
    EquipmentConflicts equipment;
};
template<class Catalog>
Differences BuildDifferences(const Character& ch,const GWL_BuildRow& row,bool active=true){
    Differences result;
    const int tab=static_cast<int>(row.index)+1;
    if(active&&ch.active_build_tab>0){
        result.Compare(0,ch.active_build_tab!=tab);
    }
    // Selection disagreement does not prevent comparing an exact body.
    const int index=ComparisonSelection::BuildIndex(ch,-1,-1,tab);
    if(index>=0){
        const auto& build=ch.build_tabs[index];
        for(unsigned line=0;line<3;++line){
            const auto id=ResolveLine<Catalog>(row,line,ch.profession);
            if(!id)continue;
            const auto& old=build.specializations[line];
            const unsigned base=1+4*line;
            if(old.spec_id)result.Compare(base,old.spec_id!=id);
            if(old.spec_id!=id)continue;
            for(unsigned i=0;i<3;++i)
                if(old.traits[i]>0)result.Compare(base+i+1,static_cast<uint32_t>(old.traits[i])!=row.traits[line][i].value);
        }
        const auto& bar=build.terrestrial_skills;
        const uint32_t skills[]={bar.heal,bar.utilities[0],bar.utilities[1],bar.utilities[2],bar.elite};
        for(unsigned i=0;i<5;++i){
            const auto id=ResolveSkill<Catalog>(row.skills[i],i,ch.profession);
            if(id&&skills[i])result.Compare(13+i,id!=skills[i]);
        }
    }
    return result;
}
template<class Catalog>
bool BuildChanged(const Character& ch,const GWL_BuildRow& row){
    return BuildDifferences<Catalog>(ch,row).Conflict();
}
inline const char* EquipmentSlot(uint32_t slot){
    constexpr const char* slots[]={"","HelmAquatic","Backpack","Coat","Boots","Gloves","Helm","Leggings","Shoulders",
        "Accessory1","Accessory2","Ring1","Ring2","Amulet","WeaponA1","WeaponA2","WeaponB1","WeaponB2",
        "WeaponAquaticA","WeaponAquaticB","Relic"};
    return slot&&slot<std::size(slots)?slots[slot]:nullptr;
}
// A transient gear-only Character projection uses the existing value model,
// never copies API freshness or unknown instance attributes. It is not
// admitted to the account cache or used as a complete equipment snapshot.
template<class Catalog>
std::optional<Character> ProjectEquipmentTab(const std::vector<GWL_EquipmentRow>& rows,const std::string& profession,
    GWL_ConfigurationScope scope,int tab){
    if(rows.size()>GWL_MAX_EQUIPMENT_ROWS||!gwl_contract::scoped_equipment(scope,rows.data(),static_cast<uint32_t>(rows.size()))||
        profession.empty()||tab<=0||tab>static_cast<int>(GWL_MAX_TEMPLATES))return {};
    // The gear-only projection is scoped to the requested display tab.
    // Its tab field is not a selection observation; the wire marker is.
    Character out;out.profession=profession;out.active_equipment_tab=tab;
    for(const auto& row:rows){
        if(static_cast<int>(row.template_index)+1!=tab)continue;
        const auto slot=EquipmentSlot(row.slot);if(!slot)continue;
        if(row.state==GWL_SLOT_EMPTY){
            EquipmentItem empty;empty.tab=out.active_equipment_tab;empty.slot=slot;empty.explicitly_empty=true;
            out.equipment.push_back(std::move(empty));continue;
        }
        if(row.state!=GWL_SLOT_OCCUPIED||!Positive(row.item_id))continue;
        const auto definition=Catalog::GetItemInfo(row.item_id.value);
        if(!definition||definition->id!=row.item_id.value||definition->verified_at<=0)continue;
        const auto weapon=definition->type=="Weapon"&&definition->details.is_object()&&
            definition->details.contains("type")&&definition->details["type"].is_string()
            ?definition->details["type"].template get<std::string>():std::string{};
        if(std::string(slot)=="Relic"?definition->type!="Relic":
            !EquipmentChoice::ExactItemDefinitionMatchesSlot(slot,weapon,profession,*definition))continue;
        bool twoHanded=false;
        if(!weapon.empty()){
            const auto physical=std::find_if(std::begin(EquipmentChoice::PhysicalWeaponTypes),std::end(EquipmentChoice::PhysicalWeaponTypes),
                [&](const auto& t){return t.name==EquipmentChoice::CanonicalWeaponType(weapon);});
            if(physical==std::end(EquipmentChoice::PhysicalWeaponTypes)||
               !EquipmentChoice::WeaponTypeEligible(slot,weapon,physical->mainhand,physical->offhand,physical->twoHanded))continue;
            twoHanded=physical->twoHanded;
        }
        EquipmentItem item;item.tab=out.active_equipment_tab;item.slot=slot;item.id=row.item_id.value;
        // A public catalog entry must match both the exact slot and the
        // base item's physical type. Ownership and default skin are not
        // evidence of applied appearance.
        if(Positive(row.skin_id)&&(definition->type=="Armor"||definition->type=="Back"||definition->type=="Weapon")){
            const auto skin=Catalog::GetSkinInfo(row.skin_id.value);
            if(skin&&skin->id==row.skin_id.value&&skin->type==definition->type&&
                EquipmentChoice::ExactItemMatchesSlot(slot,weapon,profession,skin->type,skin->subtype,skin->weight_class))
                item.skin=row.skin_id.value;
        }
        if(Positive(row.stat_id)){
            const auto stat=Catalog::GetItemStatInfo(row.stat_id.value);
            if(stat&&stat->id==row.stat_id.value)item.stat_id=row.stat_id.value;
        }
        // Full positive capacity or an explicitly known array establishes
        // coverage. Unknown positions never imply removal.
        const auto collect=[&](const auto& positions,const char* kind,auto& dest){
            bool qualified=true,invalid=false;
            for(const auto id:positions)if(Positive(id)){
                const auto component=Catalog::GetItemInfo(id.value);
                if(!component||component->id!=id.value||component->verified_at<=0){qualified=false;continue;}
                if(Catalog::UpgradeKind(*component)!=kind){invalid=true;continue;}
                dest.push_back(id.value);
            }
            // Missing metadata cannot complete the array, but independently
            // qualified positive IDs remain useful. A known wrong-kind ID
            // invalidates the collection rather than relabeling the socket.
            if(invalid)dest.clear();
            return qualified&&!invalid;
        };
        const auto upgradeCapacity=definition->type=="Armor"?1:GearEdit::SigilCapacity(slot,twoHanded);
        if(upgradeCapacity>0){
            const bool qualified=collect(row.upgrades,definition->type=="Armor"?"Rune":"Sigil",item.upgrades);
            const auto count=std::count_if(std::begin(row.upgrades),std::end(row.upgrades),Positive);
            if(count>upgradeCapacity)item.upgrades.clear();
            else item.upgrades_observed=qualified&&(item.upgrades.size()==static_cast<size_t>(upgradeCapacity)||
                gwl_contract::all(row.upgrades,[](auto v){return v.state==GWL_VALUE_KNOWN;}));
        }
        if(item.slot!="Amulet"){
            const bool qualified=collect(row.infusions,"Infusion",item.infusions);
            const auto physical=GearEdit::InfusionCapacity(slot,twoHanded);
            const auto sockets=TooltipCore::DefinitionInfusionSlots(definition->details);
            const auto capacity=GearEdit::ResolveSocketCapacity(physical,sockets);
            const auto count=std::count_if(std::begin(row.infusions),std::end(row.infusions),Positive);
            if(count>capacity.limit)item.infusions.clear();
            else item.infusions_observed=qualified&&(gwl_contract::all(row.infusions,[](auto v){return v.state==GWL_VALUE_KNOWN;})||
                (capacity.verified&&sockets&&*sockets<=static_cast<size_t>(physical)&&
                 capacity.limit>0&&item.infusions.size()==static_cast<size_t>(capacity.limit)));
        }
        out.equipment.push_back(std::move(item));
    }
    return out.equipment.empty()?std::nullopt:std::optional<Character>(std::move(out));
}
template<class Catalog>
std::optional<Character> ProjectActiveEquipment(const std::vector<GWL_EquipmentRow>& rows,const std::string& profession){
    if(rows.empty())return {};
    return ProjectEquipmentTab<Catalog>(rows,profession,GWL_CONFIGURATION_ACTIVE,static_cast<int>(rows.front().template_index)+1);
}
// Exact semantic rows are comparable regardless of selection. Preserve
// the existing shared relic comparison only for the retrieved active
// template, never borrow it for another template or a physical supplement.
inline const EquipmentItem* ComparableEquipment(const Character& ch,const char* slot,int tab,bool active=false){
    if(!slot)return nullptr;
    const auto key=CanonicalComparisonSlot(slot);
    const EquipmentItem* found=nullptr;
    for(const auto& item:ch.equipment)if(item.tab==tab&&CanonicalComparisonSlot(item.slot)==key){
        if(found)return nullptr;
        found=&item;
    }
    if(!found&&active&&ch.active_equipment_tab==tab&&key=="Relic"){
        for(const auto& item:ch.equipment)if(item.tab==0&&item.slot=="Relic"){
            if(found)return nullptr;
            found=&item;
        }
    }
    return found&&!found->physical_supplement?found:nullptr;
}
// Wardrobe links cannot represent an unknown dye independently of removal.
 // Retain the retrieved-only export source; a contradictory current base or
 // skin blocks export rather than silently mixing old dyes and new skins.
template<class EffectiveSkin>
bool RetrievedWardrobeCompatible(const Character& retrieved,int tab,const Character* current,
    const std::array<uint32_t,GWL_EQUIP_RELIC+1>& conflicts,EffectiveSkin effectiveSkin){
    if(tab<=0||(current&&current->active_equipment_tab!=tab))return false;
    constexpr uint32_t positions[]={GWL_EQUIP_BACK,GWL_EQUIP_COAT,GWL_EQUIP_BOOTS,GWL_EQUIP_GLOVES,
        GWL_EQUIP_HELM,GWL_EQUIP_LEGGINGS,GWL_EQUIP_SHOULDERS,GWL_EQUIP_WEAPON_A_MAIN,
        GWL_EQUIP_WEAPON_A_OFF,GWL_EQUIP_WEAPON_B_MAIN,GWL_EQUIP_WEAPON_B_OFF};
    for(auto position:positions){
        if(conflicts[position]&35u)return false; // occupancy, base, skin
        if(!current)continue;
        const auto* now=ComparableEquipment(*current,EquipmentSlot(position),tab);
        if(!now)continue;
        const auto* old=ComparableEquipment(retrieved,EquipmentSlot(position),tab);
        if(now->explicitly_empty){if(old&&old->id)return false;continue;}
        if(!now->id)continue;
        if(!old||old->id!=now->id)return false;
        if(now->skin&&now->skin!=effectiveSkin(*old))return false;
    }
    return true;
}
inline void EquipmentDifferences(const Character& ch,const GWL_EquipmentRow& row,EquipmentObservation& result,bool compareSelection=true){
    const auto slot=EquipmentSlot(row.slot);
    if(!slot)return;
    const int tab=static_cast<int>(row.template_index)+1;
    if(compareSelection&&ch.active_equipment_tab>0){
        result.equipmentTab.Compare(0,ch.active_equipment_tab!=tab);
    }
    const auto* item=ComparableEquipment(ch,slot,tab,compareSelection);
    if(!item||(!item->id&&!item->explicitly_empty))return;
    auto& diff=result.body.slots[row.slot];
    if(row.state==GWL_SLOT_EMPTY){
        diff.Compare(0,item->id!=0);
        // A known empty position compares its base as well as occupancy.
        diff.Compare(1,item->id!=0);
        return;
    }
    if(row.state!=GWL_SLOT_OCCUPIED)return;
    diff.Compare(0,item->explicitly_empty&&!item->id);
    if(Positive(row.item_id)){
        diff.Compare(1,row.item_id.value!=item->id);
        if(row.item_id.value!=item->id)return;
    }else return; // dependent fields cannot clear another item's contradiction
    if(Positive(row.stat_id)&&item->stat_id)diff.Compare(2,row.stat_id.value!=item->stat_id);
    // A positive excess is evidence of change. Missing positions cannot
    // establish equality or removal; only fully known arrays can do so.
    const auto compare=[&](unsigned field,const auto& ids,const auto& old){
        size_t positive=0;bool complete=true,extra=false;
        for(auto id:ids){
            complete=complete&&id.state==GWL_VALUE_KNOWN;
            if(!Positive(id))continue;
            ++positive;
            if(std::count(old.begin(),old.end(),id.value)<
               std::count_if(std::begin(ids),std::end(ids),[&](auto v){return Positive(v)&&v.value==id.value;}))extra=true;
        }
        if(extra)diff.Compare(field,true);
        else if(complete)diff.Compare(field,positive!=old.size());
    };
    if(item->upgrades_observed)compare(3,row.upgrades,item->upgrades);
    if(item->infusions_observed)compare(4,row.infusions,item->infusions);
}
inline bool EquipmentChanged(const Character& ch,const GWL_EquipmentRow& row){
    EquipmentObservation result;EquipmentDifferences(ch,row,result);return result.Conflict();
}
}
