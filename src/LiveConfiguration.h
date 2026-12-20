#pragma once
#include "../include/gw2live_validation.hpp"
#include "BuildCompareCore.h"
#include "CharacterBuildTypes.h"
#include "RefreshPolicy.h"
#include "EquipmentChoiceCore.h"
#include "GearEditCore.h"
#include "TooltipCore.h"
#include "DyeChannelCore.h"
#include "LiveInterface.h"
#include <limits>
#include <map>
#include <set>
#include <tuple>

namespace AlterEgo::Live::Configuration {
// Only positive contradictions invalidate recognition. A partial agreement
// cannot prove a full match or advance API freshness.
inline bool Positive(GWL_U32 id){return id.state==GWL_VALUE_KNOWN&&id.value!=0;}
inline bool EmptySelection(GWL_U32 id){return id.state==GWL_VALUE_KNOWN&&id.value==0;}
struct ResolvedLine {
    uint32_t id=0;
    bool traitsQualified=false;
};
template<class Catalog>
ResolvedLine ResolveLineEvidence(const GWL_BuildRow& row,unsigned line,const std::string& profession){
    if(line>=3||profession.empty())return {};
    const auto declared=row.specializations[line];
    // Empty is handled by ProjectLine; it cannot establish a positive
    // identity even when contradictory positive traits are present.
    if(EmptySelection(declared))return {};
    const bool direct=Positive(declared);
    bool hasTrait=false;
    for(auto id:row.traits[line])if(Positive(id)){
        if(id.value>static_cast<uint32_t>((std::numeric_limits<int>::max)()))return {};
        hasTrait=true;
    }
    if(direct)return {declared.value,true};
    if(!hasTrait)return {};
    ResolvedLine resolved;
    for(auto id:Catalog::GetProfessionSpecIds(profession)){
        const auto spec=Catalog::GetSpecInfo(id);
        if(!spec||spec->verified_at<=0||spec->id!=id||spec->profession!=profession||
           (spec->elite&&line!=2)||(direct&&declared.value!=id))continue;
        // The verified parent and its optional ordered child catalog are
        // independent. Inference and positive trait admission still require
        // the complete tier layout; a direct parent does not.
        const bool complete=spec->major_traits.size()==9;
        if(!complete&&!direct)continue;
        bool valid=true;
        if(complete)for(unsigned tier=0;tier<3;++tier){
            const auto trait=row.traits[line][tier];
            if(!Positive(trait))continue;
            const auto first=spec->major_traits.begin()+3*tier;
            if(std::find(first,first+3,trait.value)==first+3)valid=false;
        }
        // A real contradiction is not missing metadata.
        if(!valid)continue;
        if(resolved.id&&resolved.id!=id)return {};
        resolved={id,complete};
    }
    return resolved;
}
template<class Catalog>
uint32_t ResolveLine(const GWL_BuildRow& row,unsigned line,const std::string& profession){
    return ResolveLineEvidence<Catalog>(row,line,profession).id;
}
// Keep identity, independently observed empty tiers, and unknowns
// separate. An empty line cannot coexist with a positive trait.
template<class Catalog>
SpecLine ProjectLine(const GWL_BuildRow& row,unsigned line,const std::string& profession){
    SpecLine out;
    if(line>=3||profession.empty())return out;
    const auto& traits=row.traits[line];
    const bool positive=std::any_of(std::begin(traits),std::end(traits),Positive);
    if(EmptySelection(row.specializations[line])){
        if(!positive)out.explicitly_empty=true;
        return out;
    }
    const auto resolved=ResolveLineEvidence<Catalog>(row,line,profession);
    out.spec_id=resolved.id;
    // Direct public trait coordinates do not require a known parent.
    // Only inferred parent identity requires verified tier membership.
    for(unsigned tier=0;tier<3;++tier){
        if(Positive(traits[tier])&&traits[tier].value<=static_cast<uint32_t>((std::numeric_limits<int>::max)()))
            out.traits[tier]=static_cast<int>(traits[tier].value);
        else if(EmptySelection(traits[tier]))out.empty_traits|=static_cast<uint8_t>(1u<<tier);
    }
    return out;
}
// Qualification is shared by comparison and projection. The provider
// supplies public skill IDs at the observed semantic positions.
template<class Catalog>
uint32_t ResolveSkill(GWL_U32 id,unsigned position,const std::string& profession){
    // Stance-dependent skill semantics are not qualified by direct IDs.
    // Both projection and contradiction checks must use the same boundary.
    if(position>=5||!Positive(id)||profession.empty()||profession=="Revenant")return 0;
    return id.value;
}
template<class Catalog>
std::optional<uint32_t> ResolveSkillSelection(GWL_U32 id,unsigned position,const std::string& profession){
    if(position>=5||profession.empty()||profession=="Revenant")return {};
    if(EmptySelection(id))return 0u;
    const auto resolved=ResolveSkill<Catalog>(id,position,profession);
    return resolved?std::optional<uint32_t>{resolved}:std::nullopt;
}
template<class Catalog>
bool ProjectSkillBar(const GWL_U32 (&wire)[5],const std::string& profession,SkillBar& bar){
    bool known=false;
    uint32_t* slots[]={&bar.heal,&bar.utilities[0],&bar.utilities[1],&bar.utilities[2],&bar.elite};
    for(unsigned i=0;i<5;++i)if(const auto id=ResolveSkillSelection<Catalog>(wire[i],i,profession)){
        *slots[i]=*id;known=true;
        if(!*id)bar.empty_slots|=static_cast<uint8_t>(1u<<i);
    }
    return known;
}
template<class Catalog>
std::optional<BuildTemplate> ProjectQualifiedBuild(const GWL_BuildRow& row,const std::string& profession){
    if(!gwl_contract::row(row)||row.active.state!=GWL_VALUE_KNOWN||profession.empty())return {};
    BuildTemplate out;out.tab=static_cast<int>(row.index)+1;out.is_active=row.active.value!=0;out.profession=profession;
    bool known=false;
    for(unsigned line=0;line<3;++line){
        auto& spec=out.specializations[line];
        spec=ProjectLine<Catalog>(row,line,profession);
        known=known||spec.spec_id||spec.explicitly_empty||spec.empty_traits||
            std::any_of(std::begin(spec.traits),std::end(spec.traits),[](int id){return id>0;});
    }
    // Stance-dependent skill semantics require independently qualified
    // companion context. Do not substitute direct IDs for stance palettes.
    known=ProjectSkillBar<Catalog>(row.skills,profession,out.terrestrial_skills)||known;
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
// Scope and the selected operation's capabilities qualify the aquatic
// extension independently of the base body. No current combat skills or
// Revenant stance-associated skills are inferred from an aquatic selection.
template<class Catalog,class LegendIdentifier>
std::optional<BuildTemplate> ProjectExtendedBuildTab(const std::vector<GWL_ExtendedBuildRow>& rows,
    uint64_t capabilities,const std::string& profession,GWL_ConfigurationScope scope,int tab,
    LegendIdentifier legendIdentifier){
    if(profession.empty()||tab<=0||tab>static_cast<int>(GWL_MAX_TEMPLATES)||
       !gwl_contract::scoped_extended_build(scope,rows.data(),static_cast<uint32_t>(rows.size()),capabilities))return {};
    for(const auto& row:rows){
        if(static_cast<int>(row.build.index)+1!=tab)continue;
        auto base=ProjectQualifiedBuild<Catalog>(row.build,profession);
        BuildTemplate out=base?std::move(*base):BuildTemplate{};
        out.tab=tab;out.is_active=row.build.active.value!=0;out.profession=profession;
        bool known=base.has_value();
        if(row.aquatic.applicability==GWL_APPLICABLE)
            known=ProjectSkillBar<Catalog>(row.aquatic.skills,profession,out.aquatic_skills)||known;
        if(profession=="Ranger"&&row.ranger.applicability==GWL_APPLICABLE){
            for(size_t i=0;i<4;++i)if(const auto id=ObservedValue(row.ranger.pets[i])){
                auto& dst=i<2?out.pets.terrestrial[i]:out.pets.aquatic[i-2];
                dst=*id;
                if(!*id)out.pets_empty_slots|=static_cast<uint8_t>(1u<<i);
                out.pets_known=true;known=true;
            }
        }
        if(profession=="Revenant"){
            for(size_t env=0;env<2;++env){
                const auto& pair=env?row.aquatic_legends:row.terrestrial_legends;
                if(pair.applicability!=GWL_APPLICABLE)continue;
                auto& dst=env?out.legends.aquatic:out.legends.terrestrial;
                for(size_t i=0;i<2;++i)if(const auto id=ObservedValue(pair.legends[i].legend_id)){
                    if(*id){
                        const auto identifier=legendIdentifier(*id);
                        dst[i]=identifier;out.configured_legend_codes[env*2+i]=*id;
                    }else out.legends_empty_slots|=static_cast<uint8_t>(1u<<(env*2+i));
                    out.configured_legend_pairs|=static_cast<uint8_t>(1u<<env);
                    out.legends_known=true;known=true;
                }
                // Do not infer activation or associated skill bars from IDs.
            }
        }
        return known?std::optional<BuildTemplate>(std::move(out)):std::nullopt;
    }
    return {};
}
// Metadata demand must not depend on successful projection: missing
// reference definitions can be exactly what prevents that projection.
// Only bounded, structurally qualified and currently selected rows count.
struct BuildMetadataDemand {
    bool specializations=false;
    std::vector<uint32_t> skills;
    std::vector<uint32_t> pets,legends;
};
inline BuildMetadataDemand BuildMetadata(const std::vector<GWL_BuildRow>& rows,GWL_ConfigurationScope scope,
    int activeTab,int inactiveTab,bool allRows=false){
    BuildMetadataDemand out;
    if(activeTab<=0||activeTab>static_cast<int>(GWL_MAX_TEMPLATES)||
       rows.size()>GWL_MAX_TEMPLATES||!gwl_contract::scoped_build(scope,rows.data(),static_cast<uint32_t>(rows.size())))return out;
    std::set<uint32_t> skills;
    for(const auto& row:rows){
        const int tab=static_cast<int>(row.index)+1;
        if(!(allRows&&scope==GWL_CONFIGURATION_ALL)&&(row.active.value?tab!=activeTab:tab!=inactiveTab))continue;
        for(unsigned line=0;line<3;++line){
            out.specializations=out.specializations||Positive(row.specializations[line]);
            for(auto trait:row.traits[line])out.specializations=out.specializations||Positive(trait);
        }
        for(auto skill:row.skills)if(Positive(skill))skills.insert(skill.value);
    }
    out.skills.assign(skills.begin(),skills.end());return out;
}
// The selected extension can request missing public identities before its
// children qualify. Only the same active and demanded inactive rows count.
inline BuildMetadataDemand BuildMetadata(const std::vector<GWL_ExtendedBuildRow>& rows,
    uint64_t capabilities,GWL_ConfigurationScope scope,int activeTab,int inactiveTab,bool allRows=false){
    if(activeTab<=0||activeTab>static_cast<int>(GWL_MAX_TEMPLATES)||
       !gwl_contract::scoped_extended_build(scope,rows.data(),static_cast<uint32_t>(rows.size()),capabilities))return {};
    std::vector<GWL_BuildRow> base;
    base.reserve(rows.size());
    for(const auto& row:rows)base.push_back(row.build);
    auto out=BuildMetadata(base,scope,activeTab,inactiveTab,allRows);
    std::set<uint32_t> skills(out.skills.begin(),out.skills.end()),pets,legends;
    const auto add=[](auto& ids,GWL_U32 id){if(Positive(id))ids.insert(id.value);};
    for(const auto& row:rows){
        const int tab=static_cast<int>(row.build.index)+1;
        if(!(allRows&&scope==GWL_CONFIGURATION_ALL)&&(row.build.active.value?tab!=activeTab:tab!=inactiveTab))continue;
        if(row.aquatic.applicability==GWL_APPLICABLE)
            for(const auto& id:row.aquatic.skills)add(skills,id);
        if(row.ranger.applicability==GWL_APPLICABLE)
            for(const auto& id:row.ranger.pets)add(pets,id);
        for(const auto* pair:{&row.terrestrial_legends,&row.aquatic_legends})
            if(pair->applicability==GWL_APPLICABLE)
                for(const auto& legend:pair->legends){
                    add(legends,legend.legend_id);
                    // Associated skill metadata is not configured selection
                    // evidence until the independently scoped legend receipt
                    // qualifies it. Request the definition only.
                    for(const auto& id:legend.skills)add(skills,id);
                }
    }
    out.skills.assign(skills.begin(),skills.end());
    out.pets.assign(pets.begin(),pets.end());out.legends.assign(legends.begin(),legends.end());
    return out;
}
// Each field is compared independently. Absence of comparison is not
// evidence of agreement; a partial observation cannot erase a contradiction.
struct Differences {
    uint32_t comparable=0,contradictory=0,dependentRetired=0;
    void Compare(unsigned field,bool different){
        const uint32_t bit=uint32_t{1}<<field;
        comparable|=bit;
        if(different)contradictory|=bit;else contradictory&=~bit;
    }
    void Reconcile(const Differences& next){
        contradictory=(contradictory&~(next.comparable|next.dependentRetired))|next.contradictory;
        comparable=(comparable&~next.dependentRetired)|next.comparable;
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
    // Unknown retrieved appearance can be unsafe to encode without
    // being a positive equipment contradiction. Keep that protection
    // separate from recognition and unrelated component fallback.
    uint32_t fallbackBlocked=0;
    void BlockFallback(unsigned field){
        const auto bit=uint32_t{1}<<field;
        comparable|=bit;fallbackBlocked|=bit;
    }
    void Reconcile(const EquipmentSlotDifferences& next){
        contradictory&=~next.retired;comparable&=~next.retired;
        fallbackBlocked=(fallbackBlocked&~(next.retired|next.comparable))|next.fallbackBlocked;
        Differences::Reconcile(next);
    }
};
struct EquipmentBodyConflicts {
    std::array<EquipmentSlotDifferences,GWL_EQUIP_RELIC+1> slots{};
    void Reconcile(const EquipmentBodyConflicts& next){
        for(size_t i=1;i<slots.size();++i)slots[i].Reconcile(next.slots[i]);
    }
    // Historical evidence only adds protection, never an agreement.
    void RetainProtection(const EquipmentBodyConflicts& history){
        for(size_t i=1;i<slots.size();++i){
            slots[i].contradictory|=history.slots[i].contradictory;
            slots[i].fallbackBlocked|=history.slots[i].fallbackBlocked;
            slots[i].comparable|=history.slots[i].contradictory|history.slots[i].fallbackBlocked;
        }
    }
    bool Conflict()const{
        return std::any_of(slots.begin(),slots.end(),[](const auto& d){return d.Conflict();});
    }
    auto Mask()const{
        std::array<uint32_t,GWL_EQUIP_RELIC+1> out{};
        for(size_t i=1;i<slots.size();++i)out[i]=slots[i].contradictory|slots[i].fallbackBlocked;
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
    bool BodyProtected(int tab)const{
        const auto mask=BodyMask(tab);
        return std::any_of(mask.begin(),mask.end(),[](uint32_t v){return v!=0;});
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
// Only retrieved inputs consumed by configuration reconciliation matter.
// A roster publication or timestamp alone cannot replace a still-fresh
// independently admitted Live receipt. Actual changed inputs must reconcile.
struct RetrievedCompatibility {bool build=false,equipment=false;};
template<class T,size_t N> bool SameRetrievedArray(const T(&a)[N],const T(&b)[N]){
    return std::equal(std::begin(a),std::end(a),std::begin(b));
}
inline bool SameRetrievedBar(const SkillBar& a,const SkillBar& b){
    return a.heal==b.heal&&a.elite==b.elite&&a.empty_slots==b.empty_slots&&SameRetrievedArray(a.utilities,b.utilities);
}
inline bool SameRetrievedBuild(const BuildTemplate& a,const BuildTemplate& b){
    // Supplemental build-link weapon IDs do not affect the Live build body.
    if(std::tie(a.tab,a.is_active,a.profession,a.pets_known,a.legends_known,a.legends_empty_slots,a.pets_empty_slots)!=
       std::tie(b.tab,b.is_active,b.profession,b.pets_known,b.legends_known,b.legends_empty_slots,b.pets_empty_slots))return false;
    for(int i=0;i<3;++i){
        const auto& x=a.specializations[i];const auto& y=b.specializations[i];
        if(x.spec_id!=y.spec_id||x.explicitly_empty!=y.explicitly_empty||x.empty_traits!=y.empty_traits||!SameRetrievedArray(x.traits,y.traits))return false;
    }
    return SameRetrievedBar(a.terrestrial_skills,b.terrestrial_skills)&&SameRetrievedBar(a.aquatic_skills,b.aquatic_skills)&&
        SameRetrievedArray(a.pets.terrestrial,b.pets.terrestrial)&&SameRetrievedArray(a.pets.aquatic,b.pets.aquatic)&&
        SameRetrievedArray(a.legends.terrestrial,b.legends.terrestrial)&&SameRetrievedArray(a.legends.aquatic,b.legends.aquatic);
}
inline bool SameRetrievedEquipment(const EquipmentItem& a,const EquipmentItem& b){
    return std::tie(a.id,a.slot,a.tab,a.skin,a.stat_id,a.attributes,a.upgrades,a.infusions,a.upgrades_observed,
        a.infusions_observed,a.dyes,a.physical_supplement,a.explicitly_empty,a.skin_unavailable,a.stat_explicitly_empty)==
        std::tie(b.id,b.slot,b.tab,b.skin,b.stat_id,b.attributes,b.upgrades,b.infusions,b.upgrades_observed,
        b.infusions_observed,b.dyes,b.physical_supplement,b.explicitly_empty,b.skin_unavailable,b.stat_explicitly_empty);
}
inline RetrievedCompatibility CompatibleRetrievedConfiguration(const Character* prior,const Character& next,const Conflicts& conflicts){
    if(!prior||prior->account_name!=next.account_name||prior->name!=next.name||
       prior->profession!=next.profession||prior->created!=next.created)return {};
    const auto sameCoverage=[&](CharacterScopes::Scope scope){
        const auto i=CharacterScopes::Index(scope);
        return (prior->scope_stamps[i]>0)==(next.scope_stamps[i]>0);
    };
    const bool buildSame=prior->api_build_revision&&prior->api_build_revision==next.api_build_revision;
    const bool equipmentSame=prior->api_equipment_revision&&prior->api_equipment_revision==next.api_equipment_revision;
    // A fallback-only block (for example unreported appearance) remains
    // valid against identical retrieved inputs; it is not a contradiction.
    return {
        (buildSame||!conflicts.build.Conflict())&&sameCoverage(CharacterScopes::Builds)&&
            prior->active_build_tab==next.active_build_tab&&
            std::is_permutation(prior->build_tabs.begin(),prior->build_tabs.end(),next.build_tabs.begin(),next.build_tabs.end(),SameRetrievedBuild),
        (equipmentSame||!conflicts.equipment.Conflict())&&sameCoverage(CharacterScopes::Tabs)&&sameCoverage(CharacterScopes::Physical)&&
            prior->active_equipment_tab==next.active_equipment_tab&&prior->equipment_tab_names==next.equipment_tab_names&&
            std::is_permutation(prior->equipment.begin(),prior->equipment.end(),next.equipment.begin(),next.equipment.end(),SameRetrievedEquipment)
    };
}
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
            const auto observed=ProjectLine<Catalog>(row,line,ch.profession);
            const auto& old=build.specializations[line];
            const unsigned base=1+4*line;
            if((observed.spec_id||observed.explicitly_empty)&&(old.spec_id||old.explicitly_empty))
                result.Compare(base,old.spec_id!=observed.spec_id);
            if(observed.explicitly_empty||(observed.spec_id&&old.spec_id!=observed.spec_id))continue;
            // An observed empty tier is useful even when its specialization
            // identity has not yet been translated to a public ID.
            for(unsigned i=0;i<3;++i){
                const auto bit=1u<<i;
                if((observed.traits[i]>0||(observed.empty_traits&bit))&&
                   (old.traits[i]>0||(old.traits[i]==0&&(old.empty_traits&bit))))
                    result.Compare(base+i+1,old.traits[i]!=observed.traits[i]);
            }
        }
        const auto& bar=build.terrestrial_skills;
        const uint32_t skills[]={bar.heal,bar.utilities[0],bar.utilities[1],bar.utilities[2],bar.elite};
        for(unsigned i=0;i<5;++i){
            const auto id=ResolveSkillSelection<Catalog>(row.skills[i],i,ch.profession);
            if(id&&(skills[i]||(bar.empty_slots&(1u<<i))))result.Compare(13+i,*id!=skills[i]);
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
// Only structurally valid, selected-template observations may generate
// bounded public metadata demand. Do not wait for a projected item to
// exist: a missing definition is precisely what prevents that projection.
struct EquipmentMetadataDemand {
    std::vector<uint32_t> items,stats,skins;
};
inline EquipmentMetadataDemand EquipmentMetadata(const std::vector<GWL_EquipmentAppearanceRow>& rows,
    GWL_ConfigurationScope scope,int activeTab,int inactiveTab,bool allRows=false){
    EquipmentMetadataDemand out;
    if(activeTab<=0||activeTab>static_cast<int>(GWL_MAX_TEMPLATES)||
       rows.size()>GWL_MAX_EQUIPMENT_ROWS||
       !gwl_contract::scoped_appearance(scope,rows.data(),static_cast<uint32_t>(rows.size())))return out;
    std::set<uint32_t> items,stats,skins;
    const auto add=[](auto& dest,GWL_U32 id){if(Positive(id))dest.insert(id.value);};
    for(const auto& appearance:rows){
        const auto& row=appearance.equipment;
        const int tab=static_cast<int>(row.template_index)+1;
        if((!(allRows&&scope==GWL_CONFIGURATION_ALL)&&tab!=activeTab&&tab!=inactiveTab)||row.state!=GWL_SLOT_OCCUPIED||!Positive(row.item_id))continue;
        add(items,row.item_id);add(stats,row.stat_id);add(skins,row.skin_id);
        for(auto id:row.upgrades)add(items,id);
        for(auto id:row.infusions)add(items,id);
    }
    out.items.assign(items.begin(),items.end());
    out.stats.assign(stats.begin(),stats.end());
    out.skins.assign(skins.begin(),skins.end());
    return out;
}
// Project installed IDs independently of socket existence. A known zero at
// an unqualified wire position is not proof of a physical unused socket.
// An explicitly inapplicable position, however, cannot hide an installed ID.
// The metadata-derived physical bound may prove a complete collection when
// every possible position is already accounted for.
template<class Catalog,size_t N>
bool ProjectSocketCollection(const GWL_U32 (&positions)[N],const uint32_t* applicability,
    const char* kind,int limit,bool verifiedCapacity,bool fullBound,std::vector<uint32_t>& dest,
    std::array<SocketPositionObservation,N>* exact=nullptr){
    using State=SocketPositionState;
    bool allObserved=true,invalidKind=false;
    int positives=0,knownSockets=0,provenSockets=0;
    for(size_t i=0;i<N;++i){
        const auto id=positions[i];
        const auto evidence=applicability?InterpretSocket(applicability[i],id):Live::SocketEvidence::Unknown;
        if(Positive(id)||(applicability&&applicability[i]==GWL_APPLICABLE))++provenSockets;
        if(evidence==Live::SocketEvidence::Installed||evidence==Live::SocketEvidence::Unused)++knownSockets;
        if(id.state!=GWL_VALUE_KNOWN&&evidence!=Live::SocketEvidence::Inapplicable)allObserved=false;
        if(exact){
            auto& position=(*exact)[i];
            if(evidence==Live::SocketEvidence::Inapplicable)position.state=State::Inapplicable;
            else if(evidence==Live::SocketEvidence::Unused)position.state=State::Unused;
            else if(Positive(id)||(applicability&&applicability[i]==GWL_APPLICABLE))
                position.state=State::ApplicableUnknown;
        }
        if(!Positive(id))continue;
        ++positives;
        const auto component=Catalog::GetItemInfo(id.value);
        // The wire already supplies a qualified public item ID at this
        // coordinate. Definitions supplement kind, not installed identity.
        if(kind&&component&&component->id==id.value&&component->verified_at>0&&
           Catalog::UpgradeKind(*component)!=kind)invalidKind=true;
        dest.push_back(id.value);
        if(exact)(*exact)[i]={State::Installed,id.value};
    }
    // An impossible positive extent cannot identify which component belongs
    // to the physical item. An independent unknown child is not such a case.
    // Metadata-derived kind/capacity disagreement limits derived
    // completeness, not the independently observed installed positions.
    if(positives>limit||invalidKind||provenSockets>limit)return false;
    return allObserved||(limit>0&&(knownSockets==limit||(fullBound&&positives==limit)))||
        (applicability&&verifiedCapacity&&limit==0);
}
// A transient gear-only Character projection uses the existing value model,
// never copies API freshness or unknown instance attributes. It is not
// admitted to the account cache or used as a complete equipment snapshot.
template<class Catalog>
std::optional<Character> ProjectEquipmentTab(const std::vector<GWL_EquipmentRow>& rows,const std::string& profession,
    GWL_ConfigurationScope scope,int tab,const std::vector<GWL_EquipmentSockets>* sockets=nullptr){
    if((sockets&&sockets->size()!=rows.size())||rows.size()>GWL_MAX_EQUIPMENT_ROWS||!gwl_contract::scoped_equipment(scope,rows.data(),static_cast<uint32_t>(rows.size()))||
        profession.empty()||tab<=0||tab>static_cast<int>(GWL_MAX_TEMPLATES))return {};
    // The gear-only projection is scoped to the requested display tab.
    // Its tab field is not a selection observation; the wire marker is.
    Character out;out.profession=profession;out.active_equipment_tab=tab;
    for(size_t i=0;i<rows.size();++i){
        const auto& row=rows[i];
        const auto* applicability=sockets?&(*sockets)[i]:nullptr;
        if(static_cast<int>(row.template_index)+1!=tab)continue;
        const auto slot=EquipmentSlot(row.slot);if(!slot)continue;
        if(row.state==GWL_SLOT_EMPTY){
            EquipmentItem empty;empty.tab=out.active_equipment_tab;empty.slot=slot;empty.explicitly_empty=true;
            out.equipment.push_back(std::move(empty));continue;
        }
        if(row.state!=GWL_SLOT_OCCUPIED||!Positive(row.item_id))continue;
        EquipmentItem item;item.tab=out.active_equipment_tab;item.slot=slot;item.id=row.item_id.value;
        if(Positive(row.stat_id))item.stat_id=row.stat_id.value;
        item.stat_explicitly_empty=EmptySelection(row.stat_id);
        if(Positive(row.skin_id)&&(row.slot<=GWL_EQUIP_SHOULDERS||
            (row.slot>=GWL_EQUIP_WEAPON_A_MAIN&&row.slot<=GWL_EQUIP_WEAPON_AQUATIC_B)))item.skin=row.skin_id.value;
        const auto definition=Catalog::GetItemInfo(row.item_id.value);
        const bool defined=definition&&definition->id==row.item_id.value&&definition->verified_at>0;
        const auto weapon=defined&&definition->type=="Weapon"&&definition->details.is_object()&&
            definition->details.contains("type")&&definition->details["type"].is_string()
            ?definition->details["type"].template get<std::string>():std::string{};
        const bool physical=defined&&(std::string(slot)=="Relic"?definition->type=="Relic":
            EquipmentChoice::ExactItemDefinitionMatchesSlot(slot,weapon,profession,*definition));
        if(!physical){
            // Unknown or differing metadata cannot erase the observed item,
            // stat, skin or independently typed socket coordinates.
            item.upgrades_observed=ProjectSocketCollection<Catalog>(row.upgrades,
                applicability?applicability->upgrades:nullptr,nullptr,2,false,false,item.upgrades,
                applicability?&item.upgrade_positions:nullptr);
            item.infusions_observed=ProjectSocketCollection<Catalog>(row.infusions,
                applicability?applicability->infusions:nullptr,nullptr,3,false,false,item.infusions,
                applicability?&item.infusion_positions:nullptr);
            out.equipment.push_back(std::move(item));continue;
        }
        bool twoHanded=false;
        if(!weapon.empty()){
            // ExactItemDefinitionMatchesSlot already qualified the family.
            twoHanded=EquipmentChoice::FindPhysicalWeaponType(weapon)->twoHanded;
        }
        const auto upgradeCapacity=definition->type=="Armor"?1:GearEdit::SigilCapacity(slot,twoHanded);
        if(upgradeCapacity>0)
            item.upgrades_observed=ProjectSocketCollection<Catalog>(row.upgrades,
                applicability?applicability->upgrades:nullptr,definition->type=="Armor"?"Rune":"Sigil",
                upgradeCapacity,false,true,item.upgrades,applicability?&item.upgrade_positions:nullptr);
        if(item.slot!="Amulet"){
            const auto physical=GearEdit::InfusionCapacity(slot,twoHanded);
            const auto slots=TooltipCore::DefinitionInfusionSlots(definition->details);
            const auto capacity=GearEdit::ResolveSocketCapacity(physical,slots);
            // Legacy physical bounds are not independent exact infusion
            // capacities. The selected extension supplies applicability.
            item.infusions_observed=ProjectSocketCollection<Catalog>(row.infusions,
                applicability?applicability->infusions:nullptr,"Infusion",capacity.limit,
                capacity.verified&&slots&&*slots<=static_cast<size_t>(physical),
                applicability||(capacity.verified&&slots&&*slots<=static_cast<size_t>(physical)),item.infusions,
                applicability?&item.infusion_positions:nullptr);
        }else if(applicability){
            // Enrichment positions share the wire infusion coordinates but
            // do not contribute to infusion totals or ordinary infusion slots.
            // Preserve legacy behavior and require the selected socket extension.
            const auto slots=TooltipCore::DefinitionEnrichmentSlots(definition->details);
            const auto capacity=GearEdit::ResolveSocketCapacity(1,slots);
            item.infusions_observed=ProjectSocketCollection<Catalog>(row.infusions,
                applicability->infusions,"Enrichment",capacity.limit,
                capacity.verified&&slots&&*slots<=1,true,item.infusions,&item.infusion_positions);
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
// A coherent catalog layout qualifies the position; it never supplies a
// selected color. Incomplete or contradictory optional evidence stays unknown.
template<class Catalog>
std::optional<Character> ProjectAppearanceTab(const std::vector<GWL_EquipmentAppearanceRow>& rows,
    const Character& character,GWL_ConfigurationScope scope,int tab,const std::vector<GWL_EquipmentSockets>* sockets=nullptr){
    if(rows.size()>GWL_MAX_EQUIPMENT_ROWS||
       !gwl_contract::scoped_appearance(scope,rows.data(),static_cast<uint32_t>(rows.size())))return {};
    std::vector<GWL_EquipmentRow> base;
    base.reserve(rows.size());
    for(const auto& row:rows)base.push_back(row.equipment);
    auto result=ProjectEquipmentTab<Catalog>(base,character.profession,scope,tab,sockets);
    if(!result)return {};
    for(auto& item:result->equipment){
        if(!item.id||!item.skin)continue;
        const auto it=std::find_if(rows.begin(),rows.end(),[&](const auto& row){
            const auto& e=row.equipment;
            const auto* slot=EquipmentSlot(e.slot);
            return slot&&item.slot==slot&&static_cast<int>(e.template_index)+1==tab&&
                e.item_id.value==item.id&&e.skin_id.value==item.skin;
        });
        if(it==rows.end()||gwl_contract::all(it->dyes,gwl_contract::unknown_dye))continue;
        const auto skin=Catalog::GetSkinInfo(item.skin);
        if(!skin||skin->id!=item.skin)continue;
        const auto layout=skin->dye_geometry.For(character.race,character.gender);
        std::vector<int> qualified(DyeChannels::PositionCount,DyeChannels::Unknown);
        for(size_t i=0;i<qualified.size();++i){
            const auto& wire=it->dyes[i];
            if(layout[i]==0){
                if(wire.applicability!=GWL_DYE_APPLICABLE&&wire.dye_id.value<=1)
                    qualified[i]=DyeChannels::Inapplicable;
            }else if(layout[i]==1&&wire.applicability!=GWL_DYE_INAPPLICABLE&&Positive(wire.dye_id)&&
                     wire.dye_id.value<=static_cast<uint32_t>((std::numeric_limits<int>::max)())){
                const auto id=static_cast<int>(wire.dye_id.value);
                if(id==1)qualified[i]=id;
                else qualified[i]=id; // known public color; definition is display metadata
            }
        }
        if(std::any_of(qualified.begin(),qualified.end(),[](int v){return v!=DyeChannels::Unknown;}))
            item.dyes=std::move(qualified);
    }
    return result;
}
// The selected operation is the sole acquisition. Retain its full rows for
// extension consumers; legacy-lifted rows have no socket applicability.
template<class Catalog>
std::optional<Character> ProjectExtendedEquipmentTab(const std::vector<GWL_ExtendedEquipmentRow>& rows,
    uint64_t capabilities,const Character& character,GWL_ConfigurationScope scope,int tab){
    if(!gwl_contract::scoped_extended_equipment(scope,rows.data(),static_cast<uint32_t>(rows.size()),capabilities))return {};
    std::vector<GWL_EquipmentAppearanceRow> base;
    std::vector<GWL_EquipmentSockets> sockets;
    base.reserve(rows.size());sockets.reserve(rows.size());
    for(const auto& row:rows){base.push_back(row.appearance);sockets.push_back(row.sockets);}
    auto result=ProjectAppearanceTab<Catalog>(base,character,scope,tab,
        capabilities&GWL_CAP_EQUIPMENT_SOCKETS?&sockets:nullptr);
    if(result&&(capabilities&GWL_CAP_EQUIPMENT_BINDING))for(auto& item:result->equipment){
        if(!item.id)continue;
        const auto match=std::find_if(rows.begin(),rows.end(),[&](const auto& row){
            const auto& e=row.appearance.equipment;
            const auto* slot=EquipmentSlot(e.slot);
            return slot&&item.slot==slot&&static_cast<int>(e.template_index)+1==tab&&
                e.item_id.state==GWL_VALUE_KNOWN&&e.item_id.value==item.id;
        });
        if(match!=rows.end())if(const auto binding=DecodeBinding(match->binding))
            ApplyEquipmentBinding(item,ItemBinding::FromDecoded(*binding));
    }
    return result;
}
// The provider's ALL instance read emits a full position skeleton even
// with GWL_PARTIAL (optional stat/socket/binding fields can be unknown).
// Shape and independently established occupancy are separate. The mask
// contains positions identified/explicitly empty in *every* template.
inline constexpr uint32_t AllEquipmentPositions=(uint32_t{1}<<GWL_EQUIP_RELIC)-1;
inline std::optional<uint32_t> EquipmentPositionCoverage(GWL_Status status,const std::vector<GWL_EquipmentInstanceRow>& rows){
    if((status!=GWL_OK&&status!=GWL_PARTIAL)||rows.empty()||!gwl_contract::scoped_equipment_instances(
        GWL_CONFIGURATION_ALL,rows.data(),static_cast<uint32_t>(rows.size()),
        GWL_CAP_EQUIPMENT_INSTANCES|GWL_CAP_EQUIPMENT_BINDING|GWL_CAP_EQUIPMENT_SOCKETS))return {};
    struct Extent{uint32_t shape=0,known=0;};
    std::map<uint32_t,Extent> positions;
    for(const auto& instance:rows){
        const auto& row=instance.equipment.appearance.equipment;
        const auto bit=uint32_t{1}<<(row.slot-1);
        auto& extent=positions[row.template_index];extent.shape|=bit;
        if(row.state==GWL_SLOT_EMPTY||(row.state==GWL_SLOT_OCCUPIED&&Positive(row.item_id)))extent.known|=bit;
    }
    uint32_t expected=0,known=AllEquipmentPositions;
    for(const auto& [tab,extent]:positions){
        if(tab!=expected++||extent.shape!=AllEquipmentPositions)return {};
        known&=extent.known;
    }
    return known;
}
inline bool CompleteEquipmentPositions(GWL_Status status,const std::vector<GWL_EquipmentInstanceRow>& rows){
    return EquipmentPositionCoverage(status,rows)==AllEquipmentPositions;
}
// Broad public item categories identify the possible semantic coordinates.
// Unknown or non-template types cannot narrow an ALL-extent requirement.
// No profession, specialization, item-ID or subtype assumptions.
inline uint32_t EquipmentTypePositions(std::string_view type){
    const auto range=[](uint32_t first,uint32_t last){
        return ((uint32_t{1}<<last)-1)&~((uint32_t{1}<<(first-1))-1);
    };
    if(type=="Armor")return range(GWL_EQUIP_HELM_AQUATIC,GWL_EQUIP_HELM_AQUATIC)|range(GWL_EQUIP_COAT,GWL_EQUIP_SHOULDERS);
    if(type=="Back")return range(GWL_EQUIP_BACK,GWL_EQUIP_BACK);
    if(type=="Trinket")return range(GWL_EQUIP_ACCESSORY_1,GWL_EQUIP_AMULET);
    if(type=="Weapon")return range(GWL_EQUIP_WEAPON_A_MAIN,GWL_EQUIP_WEAPON_AQUATIC_B);
    if(type=="Relic")return range(GWL_EQUIP_RELIC,GWL_EQUIP_RELIC);
    return AllEquipmentPositions;
}
// Exact semantic rows are independent of collection ordering. A duplicate
// is different from an absent slot; callers that encode data must fail closed.
struct ExactEquipmentResolution {
    const EquipmentItem* item=nullptr;
    bool ambiguous=false;
};
inline ExactEquipmentResolution ResolveExactEquipment(const Character& ch,const char* slot,int tab,
    bool excludePhysical=false){
    if(!slot)return {};
    const auto result=ResolveExactEquipmentRow(ch.equipment,slot,tab,excludePhysical);
    return {result.item,result.ambiguous};
}
// Preserve the existing shared relic comparison only for the retrieved
// active template. No shared relic belongs in a wardrobe export.
inline const EquipmentItem* ComparableEquipment(const Character& ch,const char* slot,int tab,bool active=false){
    if(!slot)return nullptr;
    const auto exact=ResolveExactEquipment(ch,slot,tab);
    if(exact.ambiguous)return nullptr;
    if(exact.item)return exact.item;
    const auto key=CanonicalComparisonSlot(slot);
    // The read-only physical relic fallback must participate in the same
    // occupancy/identity contradiction protection as other compared items.
    // Preserve the existing active-only rule for older nonphysical shared rows.
    if(key=="Relic"){
        const auto observed=ResolveObservedComparisonEquipment(ch,slot,tab);
        if(observed.item&&observed.item->physical_supplement)return observed.item;
    }
    if(active&&ch.active_equipment_tab==tab&&key=="Relic"){
        // A physical exact row must not fall back to the shared relic.
        for(const auto& item:ch.equipment)if(item.tab==tab&&CanonicalComparisonSlot(item.slot)==key)return nullptr;
        const EquipmentItem* found=nullptr;
        for(const auto& item:ch.equipment)if(item.tab==0&&item.slot=="Relic"){
            if(found)return nullptr;
            found=&item;
        }
        return found&&!found->physical_supplement?found:nullptr;
    }
    return nullptr;
}
// Resolve only a retrieved semantic equipment row. A missing Live skin
// is unavailable, never a default. Verified exact public item metadata
// establishes the effective identity without rewriting the explicit skin.
template<class Lookup>
uint32_t EffectiveRetrievedSkin(const EquipmentItem& item,Lookup lookup){
    if(!item.id||item.explicitly_empty||item.physical_supplement||item.skin_unavailable)return 0;
    if(item.skin)return item.skin;
    const auto info=lookup(item.id);
    return info&&info->id==item.id&&info->verified_at>0?info->default_skin:0u;
}
inline uint32_t ExplicitRetrievedSkin(const EquipmentItem& item){
    return item.skin_unavailable?0u:item.skin;
}
// Build the exact-template wardrobe from retrieved rows and compatible
// receipt-qualified appearance used for the compatibility decision. Tab-zero rows and physical supplements are not
// semantic wardrobe positions. Unknown Live dyes cannot be encoded as removal.
template<class EffectiveSkin>
std::optional<DecodedWardrobeLink> ProjectRetrievedWardrobe(const Character& retrieved,int tab,const Character* current,
    const std::array<uint32_t,GWL_EQUIP_RELIC+1>& conflicts,EffectiveSkin effectiveSkin){
    if(tab<=0||(current&&current->active_equipment_tab!=tab))return {};
    DecodedWardrobeLink w{};
    struct Position {
        uint32_t slot;
        uint16_t DecodedWardrobeLink::*skin;
        uint16_t (DecodedWardrobeLink::*dyes)[4];
        uint16_t visibility;
    };
    constexpr Position positions[]={
        {GWL_EQUIP_BACK,&DecodedWardrobeLink::backpack_skin,&DecodedWardrobeLink::backpack_dyes,0x0002},
        {GWL_EQUIP_COAT,&DecodedWardrobeLink::chest_skin,&DecodedWardrobeLink::chest_dyes,0},
        {GWL_EQUIP_BOOTS,&DecodedWardrobeLink::boots_skin,&DecodedWardrobeLink::boots_dyes,0},
        {GWL_EQUIP_GLOVES,&DecodedWardrobeLink::gloves_skin,&DecodedWardrobeLink::gloves_dyes,0x0010},
        {GWL_EQUIP_HELM,&DecodedWardrobeLink::helm_skin,&DecodedWardrobeLink::helm_dyes,0x0020},
        {GWL_EQUIP_LEGGINGS,&DecodedWardrobeLink::leggings_skin,&DecodedWardrobeLink::leggings_dyes,0},
        {GWL_EQUIP_SHOULDERS,&DecodedWardrobeLink::shoulders_skin,&DecodedWardrobeLink::shoulders_dyes,0x0080},
        {GWL_EQUIP_WEAPON_A_MAIN,&DecodedWardrobeLink::weapon_a_main,nullptr,0x0800},
        {GWL_EQUIP_WEAPON_A_OFF,&DecodedWardrobeLink::weapon_a_off,nullptr,0x1000},
        {GWL_EQUIP_WEAPON_B_MAIN,&DecodedWardrobeLink::weapon_b_main,nullptr,0x2000},
        {GWL_EQUIP_WEAPON_B_OFF,&DecodedWardrobeLink::weapon_b_off,nullptr,0x4000}
    };
    w.visibility_flags=0x0004|0x0008|0x0040;
    for(auto& dye:w.outfit_dyes)dye=1;
    for(const auto& position:positions){
        if(conflicts[position.slot]&35u)return {}; // occupancy, base, skin
        const auto slot=EquipmentSlot(position.slot);
        const auto old=ResolveExactEquipment(retrieved,slot,tab,true);
        const auto now=current?ResolveExactEquipment(*current,slot,tab,true):ExactEquipmentResolution{};
        if(old.ambiguous||now.ambiguous)return {};
        const auto* row=old.item&&old.item->id&&!old.item->explicitly_empty?old.item:nullptr;
        const auto skin=row?effectiveSkin(*row):0u;
        if(now.item){
            if(now.item->explicitly_empty){if(row)return {};}
            else if(now.item->id&&(!row||row->id!=now.item->id||
                (now.item->skin&&now.item->skin!=skin)))return {};
        }
        if(now.item&&!now.item->dyes.empty()&&(!now.item->skin||!skin||skin>65535u))return {};
        if(skin&&skin<=65535u){
            w.*position.skin=static_cast<uint16_t>(skin);
            w.visibility_flags|=position.visibility;
        }
        // Preserve the existing retrieved wardrobe wire convention for empty
        // channels. Never encode historical dyes without their resolved skin.
        if(position.dyes)for(std::size_t i=0;i<DyeChannels::PositionCount;++i){
            const auto dye=row&&(w.*position.skin)?DyeChannels::PositiveObserved(row->dyes,i):0;
            // Only current qualified channels override a protected fallback.
            // With no current channel the retained bit also protects against
            // ambiguous/null or absent API values becoming wire default 1.
            if(now.item&&now.item->skin==skin&&skin&&!now.item->dyes.empty()){
                const auto observed=DyeChannels::Observe(now.item->dyes,i);
                if(observed.state==DyeChannels::State::Inapplicable){(w.*position.dyes)[i]=1;continue;}
                if(observed.id>0&&observed.id<=65535){(w.*position.dyes)[i]=static_cast<uint16_t>(observed.id);continue;}
                if(observed.id>65535||!dye||dye>65535)return {};
            }
            if(conflicts[position.slot]&(1u<<(6+i)))return {};
            (w.*position.dyes)[i]=dye>0&&dye<=65535?static_cast<uint16_t>(dye):1;
        }
    }
    return w;
}
template<class EffectiveSkin>
bool RetrievedWardrobeCompatible(const Character& retrieved,int tab,const Character* current,
    const std::array<uint32_t,GWL_EQUIP_RELIC+1>& conflicts,EffectiveSkin effectiveSkin){
    return ProjectRetrievedWardrobe(retrieved,tab,current,conflicts,effectiveSkin).has_value();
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
// A positive changed appearance identity protects against older retrieved
// appearance even while catalog enrichment is pending. It is not itself
// an admitted skin: only the qualified receipt may publish or settle it.
template<class EffectiveSkin>
void ProtectChangedEquipmentSkin(const Character& retrieved,const GWL_EquipmentRow& row,
    EquipmentObservation& observation,bool active,EffectiveSkin effectiveSkin){
    const bool cosmetic=(row.slot>=GWL_EQUIP_HELM_AQUATIC&&row.slot<=GWL_EQUIP_SHOULDERS)||
        (row.slot>=GWL_EQUIP_WEAPON_A_MAIN&&row.slot<=GWL_EQUIP_WEAPON_AQUATIC_B);
    if(!cosmetic||row.state!=GWL_SLOT_OCCUPIED||!Positive(row.item_id)||!Positive(row.skin_id))return;
    const auto* old=ComparableEquipment(retrieved,EquipmentSlot(row.slot),static_cast<int>(row.template_index)+1,active);
    if(!old||old->id!=row.item_id.value)return;
    const auto oldSkin=effectiveSkin(*old);
    if(oldSkin&&oldSkin!=row.skin_id.value)observation.body.slots[row.slot].Compare(5,true);
}
inline bool EquipmentChanged(const Character& ch,const GWL_EquipmentRow& row){
    EquipmentObservation result;EquipmentDifferences(ch,row,result);return result.Conflict();
}
}
