#pragma once
#include "LiveConfiguration.h"
#include "LiveConfigurationStore.h"
#include <memory>

namespace AlterEgo::Live::Configuration {
namespace Persistence {
using Cache::LiveConfigurationStore::Field;
using Cache::LiveConfigurationStore::Kind;
using Cache::LiveConfigurationStore::Receipt;
using Cache::LiveConfigurationStore::DyeAt;
using Cache::LiveConfigurationStore::DyePosition;
// Only independently observed or metadata-derived qualified facts are encoded. The
// validated scoped marker may qualify selection independently, but does
// not establish the presence or completeness of any template body.
inline std::vector<Field> BuildFields(int tab,const BuildTemplate* build,bool includeSelection=true){
    if(tab<=0||tab>static_cast<int>(GWL_MAX_TEMPLATES)||
       (build&&(build->tab!=tab||(includeSelection&&!build->is_active))))return {};
    std::vector<Field> out;
    if(includeSelection)out.push_back({Kind::BuildSelection,0,0,0,1,{static_cast<uint32_t>(tab)}});
    if(!build)return out;
    for(int i=0;i<3;++i){
        const auto& s=build->specializations[i];
        if(s.explicitly_empty){
            if(!s.spec_id&&!s.empty_traits&&std::all_of(std::begin(s.traits),std::end(s.traits),[](int v){return v==0;}))
                out.push_back({Kind::Specialization,tab,i,0,0,{}});
        }else if((s.spec_id||s.empty_traits||std::any_of(std::begin(s.traits),std::end(s.traits),[](int id){return id>0;}))&&std::all_of(std::begin(s.traits),std::end(s.traits),[](int v){return v>=0;})){
            Field field{Kind::Specialization,tab,i,0,4,{s.spec_id,static_cast<uint32_t>(s.traits[0]),
                static_cast<uint32_t>(s.traits[1]),static_cast<uint32_t>(s.traits[2])}};
            field.empty_traits=s.empty_traits;
            if(Cache::LiveConfigurationStore::Valid(field))out.push_back(field);
        }
    }
    const auto& bar=build->terrestrial_skills;
    const auto skill=[&](Kind kind,int position,unsigned bit,uint32_t id){
        if(id||(bar.empty_slots&(1u<<bit)))out.push_back({kind,tab,position,0,id?1:0,{id}});
    };
    skill(Kind::Heal,0,0,bar.heal);
    for(int i=0;i<3;++i)skill(Kind::Utility,i,1+i,bar.utilities[i]);
    skill(Kind::Elite,0,4,bar.elite);
    const auto& water=build->aquatic_skills;
    const uint32_t aquatic[]={water.heal,water.utilities[0],water.utilities[1],water.utilities[2],water.elite};
    for(int i=0;i<5;++i)if(aquatic[i]||(water.empty_slots&(1u<<i)))
        out.push_back({Kind::AquaticSkill,tab,i,0,aquatic[i]?1:0,{aquatic[i]}});
    if(build->profession=="Ranger"&&build->pets_known){
        const uint32_t pets[]={build->pets.terrestrial[0],build->pets.terrestrial[1],build->pets.aquatic[0],build->pets.aquatic[1]};
        for(int i=0;i<4;++i)if(pets[i]||(build->pets_empty_slots&(1u<<i)))
            out.push_back({Kind::PetSelection,tab,i,0,pets[i]?1:0,{pets[i]}});
    }
    if(build->profession=="Revenant"&&build->legends_known){
        for(int env=0;env<2;++env)if(build->configured_legend_pairs&(1u<<env)){
            Field pair{Kind::LegendPair,tab,env,0,3,{0,1,1}};
            for(int i=0;i<2;++i){
                const size_t pos=env*2+i;
                const auto code=build->configured_legend_codes[pos];
                if(code>255||(!code&&!(build->legends_empty_slots&(1u<<pos))))continue;
                pair.values[0]|=1u<<i;pair.values[i+1]=code+1;
            }
            if(Cache::LiveConfigurationStore::Valid(pair))out.push_back(pair);
        }
    }
    return out;
}
inline std::vector<Field> EquipmentFields(int tab,const Character* equipment,bool includeSelection=true,bool includePartial=false){
    if(tab<=0||tab>static_cast<int>(GWL_MAX_TEMPLATES)||
       (equipment&&equipment->active_equipment_tab!=tab))return {};
    std::vector<Field> out;
    if(includeSelection)out.push_back({Kind::EquipmentSelection,0,0,0,1,{static_cast<uint32_t>(tab)}});
    if(!equipment)return out;
    for(const auto& item:equipment->equipment){
        if((!item.id&&!item.explicitly_empty)||item.tab!=tab||item.physical_supplement)continue;
        int position=0;
        for(uint32_t slot=1;slot<=GWL_EQUIP_RELIC;++slot)
            if(item.slot==EquipmentSlot(slot)){position=static_cast<int>(slot);break;}
        if(!position)continue;
        Field base{Kind::Item,tab,position,0,item.id?1:0,{item.id}};
        if(item.id)base.binding=item.liveBinding;
        out.push_back(std::move(base));
        if(!item.id)continue;
        if(item.stat_id||item.stat_explicitly_empty)out.push_back({Kind::Stat,tab,position,item.id,item.stat_id?1:0,{item.stat_id}});
        if(item.skin&&Cache::LiveConfigurationStore::SkinPosition(position))out.push_back({Kind::Skin,tab,position,item.id,1,{item.skin}});
        if(item.skin&&DyePosition(position)&&item.dyes.size()==DyeChannels::PositionCount){
            for(size_t i=0;i<item.dyes.size();++i){
                const int id=item.dyes[i];
                if(id==DyeChannels::Inapplicable)
                    out.push_back({DyeAt(i),tab,position,item.id,2,{item.skin,1}});
                else if(id>0)
                    out.push_back({DyeAt(i),tab,position,item.id,3,{item.skin,2,static_cast<uint32_t>(id)}});
            }
        }
        const auto sockets=[&](Kind kind,const std::vector<uint32_t>& ids,bool complete,size_t maximum){
            if((!complete&&(!includePartial||ids.empty()))||ids.size()>maximum||
                std::any_of(ids.begin(),ids.end(),[](uint32_t id){return id==0;}))return;
            Field field{kind,tab,position,item.id,static_cast<int>(ids.size()),{},!complete};
            std::copy(ids.begin(),ids.end(),field.values.begin());
            out.push_back(field);
        };
        sockets(Kind::Upgrades,item.upgrades,item.upgrades_observed,2);
        sockets(Kind::Infusions,item.infusions,item.infusions_observed,3);
        const auto exact=[&](bool infusion,const auto& positions){
            for(size_t i=0;i<positions.size();++i){
                const auto& observation=positions[i];
                if(observation.state==SocketPositionState::Unknown)continue;
                Field f{Cache::LiveConfigurationStore::SocketAt(infusion,i),tab,position,item.id,
                    observation.state==SocketPositionState::Installed?2:1,{static_cast<uint32_t>(observation.state),observation.id}};
                if(Cache::LiveConfigurationStore::Valid(f))out.push_back(f);
            }
        };
        exact(false,item.upgrade_positions);exact(true,item.infusion_positions);
    }
    return out;
}
// Project only receipt-qualified values. The original projection is not a
// second source of truth, even when every submitted field wins arbitration.
inline std::optional<BuildTemplate> AdmittedBuild(const BuildTemplate& build,const Receipt& receipt){
    BuildTemplate out;out.tab=build.tab;out.profession=build.profession;out.is_active=build.is_active;
    bool known=false;
    for(int i=0;i<3;++i)if(const auto* field=receipt.Find(Kind::Specialization,build.tab,i)){
        auto& spec=out.specializations[i];spec.spec_id=field->values[0];
        spec.explicitly_empty=field->count==0;spec.empty_traits=field->empty_traits;
        for(int j=0;j<3;++j)spec.traits[j]=static_cast<int>(field->values[j+1]);
        known=true;
    }
    auto& bar=out.terrestrial_skills;
    const auto skill=[&](Kind kind,int position,unsigned bit,uint32_t& id){
        if(const auto* f=receipt.Find(kind,build.tab,position)){
            id=f->values[0];known=true;
            if(!f->count)bar.empty_slots|=static_cast<uint8_t>(1u<<bit);
        }
    };
    skill(Kind::Heal,0,0,bar.heal);
    for(int i=0;i<3;++i)skill(Kind::Utility,i,1+i,bar.utilities[i]);
    skill(Kind::Elite,0,4,bar.elite);
    auto& water=out.aquatic_skills;
    uint32_t* aquatic[]={&water.heal,&water.utilities[0],&water.utilities[1],&water.utilities[2],&water.elite};
    for(int i=0;i<5;++i)if(const auto* f=receipt.Find(Kind::AquaticSkill,build.tab,i)){
        *aquatic[i]=f->values[0];if(!f->count)water.empty_slots|=static_cast<uint8_t>(1u<<i);known=true;
    }
    if(out.profession=="Ranger")for(int i=0;i<4;++i)
        if(const auto* f=receipt.Find(Kind::PetSelection,build.tab,i)){
            auto& id=i<2?out.pets.terrestrial[i]:out.pets.aquatic[i-2];
            id=f->values[0];if(!f->count)out.pets_empty_slots|=static_cast<uint8_t>(1u<<i);
            out.pets_known=true;known=true;
        }
    if(out.profession=="Revenant")for(int env=0;env<2;++env)
        if(const auto* pair=receipt.Find(Kind::LegendPair,build.tab,env);pair&&Cache::LiveConfigurationStore::Valid(*pair)){
            // The receipt owns the exact public codes and known mask. The
            // original catalog projection supplies only the identifier
            // spelling for the same admitted code, never another selection.
            const auto& src=env?build.legends.aquatic:build.legends.terrestrial;
            auto& dst=env?out.legends.aquatic:out.legends.terrestrial;
            for(int i=0;i<2;++i)if(pair->values[0]&(1u<<i)){
                const size_t pos=env*2+i;const auto code=pair->values[i+1]-1;
                if(code){
                    if(build.configured_legend_codes[pos]!=code)continue;
                    dst[i]=src[i];out.configured_legend_codes[pos]=code;
                }else out.legends_empty_slots|=static_cast<uint8_t>(1u<<pos);
                out.configured_legend_pairs|=static_cast<uint8_t>(1u<<env);out.legends_known=true;known=true;
            }
        }
    return known?std::optional<BuildTemplate>(std::move(out)):std::nullopt;
}
inline std::optional<Character> AdmittedEquipment(const Character& equipment,const Receipt& receipt){
    Character out;out.profession=equipment.profession;out.active_equipment_tab=equipment.active_equipment_tab;
    const int tab=out.active_equipment_tab;
    for(uint32_t slot=1;slot<=GWL_EQUIP_RELIC;++slot){
        const int pos=static_cast<int>(slot);
        const auto* base=receipt.Find(Kind::Item,tab,pos);
        if(!base)continue;
        EquipmentItem item;item.id=base->values[0];item.slot=EquipmentSlot(slot);item.tab=tab;
        if(!item.id){item.explicitly_empty=true;out.equipment.push_back(std::move(item));continue;}
        if(base->binding)ApplyEquipmentBinding(item,*base->binding);
        if(const auto* f=receipt.Find(Kind::Stat,tab,pos))
            if(f->dependency==item.id){item.stat_id=f->values[0];item.stat_explicitly_empty=f->count==0;}
        if(const auto* f=receipt.Find(Kind::Skin,tab,pos))
            if(f->dependency==item.id)item.skin=f->values[0];
        if(item.skin&&DyePosition(pos)){
            std::vector<int> channels(DyeChannels::PositionCount,DyeChannels::Unknown);
            for(size_t i=0;i<channels.size();++i){
                const auto* f=receipt.Find(DyeAt(i),tab,pos);
                if(f&&Cache::LiveConfigurationStore::Valid(*f)&&f->dependency==item.id&&f->values[0]==item.skin)
                    channels[i]=f->count==2?DyeChannels::Inapplicable:static_cast<int>(f->values[2]);
            }
            if(std::any_of(channels.begin(),channels.end(),[](int id){return id!=DyeChannels::Unknown;}))
                item.dyes=std::move(channels);
        }
        const auto sockets=[&](Kind kind,std::vector<uint32_t>& ids,bool& complete){
            const auto* f=receipt.Find(kind,tab,pos);
            if(!f||f->dependency!=item.id)return;
            ids.assign(f->values.begin(),f->values.begin()+f->count);complete=!f->partial;
        };
        sockets(Kind::Upgrades,item.upgrades,item.upgrades_observed);
        sockets(Kind::Infusions,item.infusions,item.infusions_observed);
        const auto exact=[&](bool infusion,auto& positions){
            for(size_t i=0;i<positions.size();++i){
                const auto* f=receipt.Find(Cache::LiveConfigurationStore::SocketAt(infusion,i),tab,pos);
                if(f&&f->dependency==item.id&&Cache::LiveConfigurationStore::Valid(*f))
                    positions[i]={static_cast<SocketPositionState>(f->values[0]),f->values[1]};
            }
        };
        exact(false,item.upgrade_positions);exact(true,item.infusion_positions);
        const auto retainInstalled=[&](Kind kind,const auto& positions,auto& ids){
            if(receipt.Find(kind,tab,pos))return;
            for(const auto& observation:positions)
                if(observation.state==SocketPositionState::Installed)ids.push_back(observation.id);
        };
        retainInstalled(Kind::Upgrades,item.upgrade_positions,item.upgrades);
        retainInstalled(Kind::Infusions,item.infusion_positions,item.infusions);
        out.equipment.push_back(std::move(item));
    }
    return out.equipment.empty()?std::nullopt:std::optional<Character>(std::move(out));
}
// The ALL provider projections enumerate the independently qualified native
// template extent, including selection-only/unknown-body rows. A complete
// scope is a coverage decision, never an admission requirement for its rows.
// Only admitted receipts can establish extent. A body alone cannot.
struct ScopeReceipt {
    uint32_t members=0,complete=0;
    bool all=false,selection=false;
    int64_t stamp=0;
    std::chrono::steady_clock::time_point received{};
    bool Covers()const{return all&&selection&&members&&members==complete;}
    void Observe(const ScopeReceipt& next){
        // Active reads cannot renew ALL membership or its observation age.
        if(next.all||!next.selection||!all||(next.members&~members)){*this=next;return;}
        complete=(complete&~next.members)|(next.complete&next.members);
    }
};
inline bool CompleteBuildFields(const Receipt& receipt,int tab,const std::string& profession){
    for(int pos=0;pos<3;++pos){
        const auto* f=receipt.Find(Kind::Specialization,tab,pos);
        if(!f||(f->count!=0&&(!f->values[0]||!f->TraitKnown(0)||!f->TraitKnown(1)||!f->TraitKnown(2))))return false;
    }
    // The selected operation does not establish ordered Revenant palettes.
    // They are independent API demand, not grounds to reject observed pairs.
    if(profession=="Revenant")return false;
    if(!receipt.Find(Kind::Heal,tab)||!receipt.Find(Kind::Elite,tab))return false;
    for(int pos=0;pos<3;++pos)if(!receipt.Find(Kind::Utility,tab,pos))return false;
    for(int pos=0;pos<5;++pos)if(!receipt.Find(Kind::AquaticSkill,tab,pos))return false;
    if(profession=="Ranger")for(int pos=0;pos<4;++pos)
        if(!receipt.Find(Kind::PetSelection,tab,pos))return false;
    return true;
}
template<class Catalog>
bool CompleteEquipmentFields(const Receipt& receipt,const Character& identity,int tab){
    using namespace Cache::LiveConfigurationStore;
    Character seed;seed.profession=identity.profession;seed.active_equipment_tab=tab;
    const auto body=AdmittedEquipment(seed,receipt);
    if(!body||body->equipment.size()!=GWL_EQUIP_RELIC)return false;
    for(const auto& item:body->equipment){
        if(item.explicitly_empty)continue;
        if(!item.id)return false;
        const auto definition=Catalog::GetItemInfo(item.id);
        const bool defined=definition&&definition->id==item.id&&definition->verified_at>0;
        const bool relic=item.slot=="Relic";
        if(!relic&&!item.stat_id&&!item.stat_explicitly_empty&&
            !(defined&&TooltipCore::FixedStatId(definition->details)))return false;
        const bool armor=defined&&definition->type=="Armor";
        const bool weapon=item.slot.rfind("Weapon",0)==0;
        if((armor||weapon||(!defined&&item.slot!="Relic"&&item.slot!="Amulet"))&&!item.upgrades_observed)return false;
        if(!relic&&!item.infusions_observed){
            const auto capacity=defined?(item.slot=="Amulet"?TooltipCore::DefinitionEnrichmentSlots(definition->details):
                TooltipCore::DefinitionInfusionSlots(definition->details)):std::optional<size_t>{};
            if(!capacity||*capacity!=0)return false;
        }
        int position=0;
        for(uint32_t slot=1;slot<=GWL_EQUIP_RELIC;++slot)
            if(item.slot==EquipmentSlot(slot)){position=static_cast<int>(slot);break;}
        if(SkinPosition(position)&&!item.skin)return false;
        if(DyePosition(position)){
            const auto skin=Catalog::GetSkinInfo(item.skin);
            if(!skin||skin->id!=item.skin)return false;
            const auto layout=skin->dye_geometry.For(identity.race,identity.gender);
            for(size_t i=0;i<DyeChannels::PositionCount;++i){
                if(layout[i]==0)continue;
                if(item.dyes.size()!=DyeChannels::PositionCount||item.dyes[i]==DyeChannels::Unknown)return false;
            }
        }
    }
    return true;
}
// Names and API-only metadata are independently retrieved, not compared
// with Live selections. A cached verified exact-tab name may be empty.
inline bool HasTemplateMetadata(const Character& retrieved,uint32_t members,bool builds){
    const auto scope=builds?CharacterScopes::Builds:CharacterScopes::Tabs;
    if(retrieved.scope_stamps[CharacterScopes::Index(scope)]<=0)return false;
    for(int tab=1;tab<=static_cast<int>(GWL_MAX_TEMPLATES);++tab)if(members&(uint32_t{1}<<(tab-1))){
        if(builds){
            if(std::none_of(retrieved.build_tabs.begin(),retrieved.build_tabs.end(),[&](const auto& row){return row.tab==tab;}))return false;
        }else if(!retrieved.equipment_tab_names.count(tab))return false;
    }
    return true;
}

inline void ApplyCoverage(CharacterScopes::LiveCoverage& out,const Character& retrieved,
    CharacterScopes::Scope scope,const ScopeReceipt& receipt,bool retained){
    if(!receipt.Covers()||receipt.stamp<=0||
       !HasTemplateMetadata(retrieved,receipt.members,scope==CharacterScopes::Builds))return;
    (retained?out.retained:out.current)|=scope;
    out.observed[CharacterScopes::Index(scope)]=receipt.stamp/1000000;
}

// Browsing uses admitted facts, not a synthetic current receipt. Keep the
// same semantic coordinates as the durable store; omitted fields never
// advance their age. Select filters a copy before projection.
struct BrowsingBodies {
    std::array<std::shared_ptr<const BuildTemplate>,GWL_MAX_TEMPLATES+1> builds{};
    std::array<std::shared_ptr<const Character>,GWL_MAX_TEMPLATES+1> equipment{};
    int buildSelection=0,equipmentSelection=0;
    int64_t buildStamp=0,equipmentStamp=0;
};
struct BrowsingHistory {
    using Retained=Cache::LiveConfigurationStore::Retained;
    std::vector<Retained> rows;
    static bool SameCoordinate(const Field& a,const Field& b){
        return Cache::LiveConfigurationStore::StorageKind(a)==Cache::LiveConfigurationStore::StorageKind(b)&&
            a.tab==b.tab&&a.position==b.position;
    }
    void Observe(const Receipt& receipt,int64_t stamp){
        using namespace Cache::LiveConfigurationStore;
        if(stamp<=0)return;
        // Receipt order is base, dependent fields, then dyes. Keep parent
        // replacement local; a changed base or skin retires its dependents.
        for(const auto& observed:receipt.fields){
            Field field=observed;
            auto old=std::find_if(rows.begin(),rows.end(),[&](const auto& r){return SameCoordinate(r.field,field);});
            if(old!=rows.end()&&old->observedUs>=stamp)continue;
            if(field.kind==Kind::Item){
                if(old!=rows.end()&&old->field.values[0]==field.values[0]&&field.values[0]&&old->field.binding){
                    auto binding=*old->field.binding;
                    if(field.binding){
                        const auto& b=*field.binding;
                        if(b.accountBound)binding.accountBound=b.accountBound;
                        if(b.characterBound)binding.characterBound=b.characterBound;
                        if(b.acquirePolicy)binding.acquirePolicy=b.acquirePolicy;
                        if(b.usePolicy)binding.usePolicy=b.usePolicy;
                        if(b.owner)binding.owner=b.owner;
                        if(binding.characterBound==false)binding.owner.reset();
                    }
                    field.binding=std::move(binding);
                }
                rows.erase(std::remove_if(rows.begin(),rows.end(),[&](const auto& r){
                    return r.field.tab==field.tab&&r.field.position==field.position&&r.field.dependency&&
                        r.field.dependency!=field.values[0]&&r.observedUs<stamp;
                }),rows.end());
            }else if(field.kind==Kind::Skin){
                rows.erase(std::remove_if(rows.begin(),rows.end(),[&](const auto& r){
                    return r.field.tab==field.tab&&r.field.position==field.position&&DyeKind(r.field.kind)&&
                        r.field.values[0]!=field.values[0]&&r.observedUs<stamp;
                }),rows.end());
            }else if((field.kind==Kind::Upgrades||field.kind==Kind::Infusions)&&!field.partial){
                // A qualified complete multiset, including zero entries,
                // supersedes contradictory older exact socket contents.
                // Its aggregate does not establish new positional contents.
                const bool changed=old==rows.end()||old->field.partial||
                    old->field.dependency!=field.dependency||old->field.count!=field.count||old->field.values!=field.values;
                if(changed)rows.erase(std::remove_if(rows.begin(),rows.end(),[&](const auto& r){
                    if(!SocketKind(r.field.kind)||r.field.tab!=field.tab||r.field.position!=field.position||
                       r.field.dependency!=field.dependency||r.observedUs>=stamp)return false;
                    const bool upgrade=r.field.kind<=Kind::Upgrade2;
                    if(upgrade!=(field.kind==Kind::Upgrades))return false;
                    const auto state=static_cast<SocketPositionState>(r.field.values[0]);
                    return state==SocketPositionState::Installed||
                        (field.count>0&&state==SocketPositionState::Unused);
                }),rows.end());
            }else if(SocketKind(field.kind)){
                // Applicability without an installed/empty observation is
                // not replacement evidence for a previously known socket.
                if(field.values[0]==static_cast<uint32_t>(SocketPositionState::ApplicableUnknown)&&
                   old!=rows.end()&&old->field.dependency==field.dependency&&
                   (old->field.values[0]==static_cast<uint32_t>(SocketPositionState::Installed)||
                    old->field.values[0]==static_cast<uint32_t>(SocketPositionState::Unused)))continue;
                const auto aggregate=field.kind<=Kind::Upgrade2?Kind::Upgrades:Kind::Infusions;
                // A newly observed coordinate cannot be overridden by a
                // previous aggregate with no independent positional mapping.
                // A same-receipt aggregate has already qualified this group.
                const bool changed=old==rows.end()||old->field.values!=field.values;
                if(changed)rows.erase(std::remove_if(rows.begin(),rows.end(),[&](const auto& r){
                    return r.field.kind==aggregate&&r.field.tab==field.tab&&r.field.position==field.position&&r.observedUs<stamp;
                }),rows.end());
            }else if((field.kind==Kind::Upgrades||field.kind==Kind::Infusions)&&field.partial&&
                     old!=rows.end()&&!old->field.partial&&old->field.dependency==field.dependency){
                // Partial positives cannot assert removal or a complete
                // multiset. Retain a compatible older complete observation.
                auto previous=old->field.values;bool contained=true;
                for(int i=0;i<field.count;++i){
                    auto it=std::find(previous.begin(),previous.begin()+old->field.count,field.values[i]);
                    if(it==previous.begin()+old->field.count){contained=false;break;}
                    *it=0;
                }
                if(contained)continue;
            }else if(field.kind==Kind::LegendPair&&old!=rows.end()&&old->field.values[0]==3&&field.values[0]!=3){
                // The configured pair is unordered: a partial observation
                // of one member does not establish removal of its partner.
                bool contained=true;
                for(unsigned i=0;i<2;++i)if(field.values[0]&(1u<<i))
                    contained=contained&&(field.values[i+1]==old->field.values[1]||field.values[i+1]==old->field.values[2]);
                if(contained)continue;
            }
            old=std::find_if(rows.begin(),rows.end(),[&](const auto& r){return SameCoordinate(r.field,field);});
            Retained next{field,stamp,0,{}};
            if(field.kind==Kind::Specialization&&field.count==4){
                for(unsigned i=0;i<3;++i){
                    if(field.TraitKnown(i))next.traitUs[i]=stamp;
                    else if(old!=rows.end()&&old->field.count==4&&old->field.values[0]==field.values[0]&&old->field.TraitKnown(i)){
                        next.field.values[i+1]=old->field.values[i+1];
                        next.field.empty_traits|=old->field.empty_traits&(1u<<i);
                        next.traitUs[i]=old->traitUs[i];
                    }
                }
            }
            if(field.kind==Kind::Specialization&&!AnonymousSpecialization(field)){
                // Same-parent sparse tiers do not reassign anonymous traits.
                // A newly identified parent or explicit empty retires the
                // anonymous line, as in durable admission.
                if(old==rows.end()||old->field.count!=field.count||old->field.values[0]!=field.values[0]){
                    rows.erase(std::remove_if(rows.begin(),rows.end(),[&](const auto& r){
                        return AnonymousSpecialization(r.field)&&r.field.tab==field.tab&&r.field.position==field.position&&r.observedUs<stamp;
                    }),rows.end());
                }
            }
            old=std::find_if(rows.begin(),rows.end(),[&](const auto& r){return SameCoordinate(r.field,field);});
            if(old==rows.end())rows.push_back(std::move(next));else *old=std::move(next);
        }
    }
    // Filter a copy of the admitted rows. An endpoint date by itself
    // cannot retire an omitted optional field or create a template.
    bool Select(const Character& api){
        using namespace Cache::LiveConfigurationStore;
        const auto builds=api.api_observed_us[CharacterScopes::Index(CharacterScopes::Builds)];
        const auto tabs=api.api_observed_us[CharacterScopes::Index(CharacterScopes::Tabs)];
        const auto superseded=[&](const Retained& r){
            return !RefreshEngine::PreferInGame(r.observedUs,Build(r.field.kind)?builds:tabs);
        };
        if(std::none_of(rows.begin(),rows.end(),superseded))return false;
        Receipt supplied;
        const auto append=[&](const auto& fields){
            supplied.fields.insert(supplied.fields.end(),fields.begin(),fields.end());
        };
        for(const auto& build:api.build_tabs)append(BuildFields(build.tab,&build,build.is_active));
        for(const auto& entry:api.equipment_tab_names){
            Character body;body.active_equipment_tab=entry.first;
            for(const auto& item:api.equipment)if(item.tab==entry.first)body.equipment.push_back(item);
            append(EquipmentFields(entry.first,&body,entry.first==api.active_equipment_tab));
        }
        rows.erase(std::remove_if(rows.begin(),rows.end(),[&](Retained& r){
            auto& f=r.field;
            const auto* replacement=supplied.Find(f.kind,f.tab,f.position);
            if(f.kind==Kind::Specialization&&replacement&&replacement->count&&
               replacement->values[0]==f.values[0]){
                for(unsigned i=0;i<3;++i)
                    if(replacement->TraitKnown(i)&&!RefreshEngine::PreferInGame(r.traitUs[i],builds)){
                        f.values[i+1]=0;f.empty_traits&=static_cast<uint8_t>(~(1u<<i));r.traitUs[i]=0;
                    }
                if(f.TraitKnown(0)||f.TraitKnown(1)||f.TraitKnown(2))return false;
            }
            if(!superseded(r))return false;
            if(Build(f.kind))return replacement!=nullptr;
            if(f.kind==Kind::EquipmentSelection)return api.active_equipment_tab>0;
            if(!api.equipment_tab_names.count(f.tab))return false;
            const auto* base=supplied.Find(Kind::Item,f.tab,f.position);
            // An admitted complete equipment tab establishes empty slots.
            if(!base||base->values[0]!=(f.kind==Kind::Item?f.values[0]:f.dependency))return true;
            if(f.kind==Kind::Item)return !f.count;
            if(SocketKind(f.kind)&&supplied.Find(f.kind>=Kind::Infusion1?Kind::Infusions:Kind::Upgrades,f.tab,f.position))return true;
            return replacement!=nullptr;
        }),rows.end());
        return true;
    }
    template<class LegendIdentifier>
    BrowsingBodies Project(const std::string& profession,LegendIdentifier legendIdentifier)const{
        using namespace Cache::LiveConfigurationStore;
        BrowsingBodies out;
        std::array<Receipt,GWL_MAX_TEMPLATES+1> builds,gear;
        for(const auto& row:rows){
            const auto& f=row.field;
            auto& domainStamp=Build(f.kind)?out.buildStamp:out.equipmentStamp;
            domainStamp=std::max(domainStamp,row.observedUs);
            if(f.kind==Kind::BuildSelection){out.buildSelection=static_cast<int>(f.values[0]);continue;}
            if(f.kind==Kind::EquipmentSelection){out.equipmentSelection=static_cast<int>(f.values[0]);continue;}
            if(f.kind==Kind::Specialization&&AnonymousSpecialization(f)){
                // Never attach anonymous trait coordinates to an older
                // parent. Preserve the qualified parent separately below.
                if(std::any_of(rows.begin(),rows.end(),[&](const auto& r){
                    return r.field.kind==Kind::Specialization&&!AnonymousSpecialization(r.field)&&
                        r.field.tab==f.tab&&r.field.position==f.position;
                }))continue;
            }
            Field projected=f;
            if(f.kind==Kind::Specialization&&!AnonymousSpecialization(f)&&f.count==4)
                for(const auto& r:rows)if(AnonymousSpecialization(r.field)&&r.field.tab==f.tab&&r.field.position==f.position)
                    for(unsigned i=0;i<3;++i)if(r.traitUs[i]>row.traitUs[i]){
                        projected.values[i+1]=0;projected.empty_traits&=static_cast<uint8_t>(~(1u<<i));
                    }
            (Build(f.kind)?builds:gear)[f.tab].fields.push_back(std::move(projected));
        }
        for(int tab=1;tab<=static_cast<int>(GWL_MAX_TEMPLATES);++tab){
            if(!builds[tab].fields.empty()){
                BuildTemplate seed;seed.tab=tab;seed.profession=profession;seed.is_active=tab==out.buildSelection;
                for(int env=0;env<2;++env)if(const auto* pair=builds[tab].Find(Kind::LegendPair,tab,env)){
                    auto& dst=env?seed.legends.aquatic:seed.legends.terrestrial;
                    for(int i=0;i<2;++i)if(pair->values[0]&(1u<<i)){
                        const auto code=pair->values[i+1]-1;seed.configured_legend_codes[env*2+i]=code;
                        if(code)dst[i]=legendIdentifier(code);
                    }
                }
                if(auto body=AdmittedBuild(seed,builds[tab]))out.builds[tab]=std::make_shared<const BuildTemplate>(std::move(*body));
            }
            if(!gear[tab].fields.empty()){
                Character seed;seed.profession=profession;seed.active_equipment_tab=tab;
                if(auto body=AdmittedEquipment(seed,gear[tab]))out.equipment[tab]=std::make_shared<const Character>(std::move(*body));
            }
        }
        return out;
    }
};

// A failed or rejected field can preserve a positive contradiction but
// cannot clear one. Admission of unrelated fields is immaterial.
inline void RestrictBuildAgreement(Differences& differences,const Receipt& receipt,int tab,bool selection){
    uint32_t allowed=0;
    if(selection&&receipt.Selection(Kind::BuildSelection)==tab)allowed|=1u;
    for(int i=0;i<3;++i)
        if(const auto* line=receipt.Find(Kind::Specialization,tab,i)){
            if(line->values[0]||line->count==0){
                const unsigned base=1+4*i;
                allowed|=1u<<base;
                // A removed line or a different admitted specialization
                // retires contradictions of its former dependent tiers.
                if(line->count==0||(differences.contradictory&(1u<<base))){
                    const uint32_t retired=14u<<base;
                    differences.dependentRetired|=retired;
                    differences.comparable&=~retired;
                    differences.contradictory&=~retired;
                }
            }
            for(unsigned tier=0;tier<3;++tier)
                if(line->TraitKnown(tier))allowed|=1u<<(2+4*i+tier);
        }
    if(receipt.Find(Kind::Heal,tab))allowed|=1u<<13;
    for(int i=0;i<3;++i)
        if(receipt.Find(Kind::Utility,tab,i))allowed|=1u<<(14+i);
    if(receipt.Find(Kind::Elite,tab))allowed|=1u<<17;
    for(int i=0;i<5;++i)if(receipt.Find(Kind::AquaticSkill,tab,i))allowed|=1u<<(18+i);
    for(int i=0;i<4;++i)if(receipt.Find(Kind::PetSelection,tab,i))allowed|=1u<<(23+i);
    for(int i=0;i<2;++i)if(receipt.Find(Kind::LegendPair,tab,i))allowed|=1u<<(27+i);
    differences.comparable&=allowed|differences.contradictory;
}
// The worker and regression fixtures share receipt-gated reconciliation.
// Rejected fields can retain protective contradictions, never agreements.
inline void ReconcileBuildReceipt(BuildConflicts& owner,Differences differences,const Receipt& receipt,int tab,bool active){
    RestrictBuildAgreement(differences,receipt,tab,active);
    owner.Reconcile(tab,differences,active);
}
inline void RestrictEquipmentAgreement(EquipmentObservation& differences,const Receipt& receipt,int tab,bool selection){
    if(!selection)differences.equipmentTab={};
    else if(receipt.Selection(Kind::EquipmentSelection)!=tab)
        differences.equipmentTab.comparable=differences.equipmentTab.contradictory;
    for(uint32_t slot=1;slot<=GWL_EQUIP_RELIC;++slot){
        auto& diff=differences.body.slots[slot];
        const auto* base=receipt.Find(Kind::Item,tab,static_cast<int>(slot));
        const auto admitted=[&](Kind kind){
            const auto* field=receipt.Find(kind,tab,static_cast<int>(slot));
            return base&&field&&!field->partial&&base->values[0]&&field->dependency==base->values[0];
        };
        uint32_t allowed=0;
        if(base)allowed|=3u;
        if(admitted(Kind::Stat))allowed|=4u;
        if(admitted(Kind::Upgrades))allowed|=8u;
        if(admitted(Kind::Infusions))allowed|=16u;
        if(admitted(Kind::Skin)){
            allowed|=32u;
            const auto* skin=receipt.Find(Kind::Skin,tab,static_cast<int>(slot));
            for(size_t i=0;i<DyeChannels::PositionCount;++i)
                if(admitted(DyeAt(i))&&receipt.Find(DyeAt(i),tab,static_cast<int>(slot))->values[0]==skin->values[0])
                    allowed|=1u<<(6+i);
        }
        diff.comparable&=allowed|diff.contradictory|diff.fallbackBlocked;
    }
}
// Capacity-qualified complete arrays can have unknown unused wire positions.
// Only an admitted same-item array may settle such a comparison; a raw
// protective contradiction is never discarded because admission failed.
// A qualified channel protects against any non-equivalent retrieved
// fallback, including absence/ambiguous null. This is an export-safety
// exclusion, not a claim that unknown API data is a different color.
inline void CompareDyeFallback(EquipmentSlotDifferences& diff,size_t i,DyeChannels::Observation live,
    DyeChannels::Observation api){
    const auto field=6+static_cast<unsigned>(i);
    if(live.id){
        if(api.id)diff.Compare(field,live.id!=api.id);
        else diff.BlockFallback(field);
    }else if(live.state==DyeChannels::State::Inapplicable)
        diff.Compare(field,api.state==DyeChannels::State::Color);
}
template<class EffectiveSkin=decltype(&ExplicitRetrievedSkin)>
inline void CompareAdmittedComponents(const Character& retrieved,const Character* admitted,EquipmentObservation& differences,bool active,
    EffectiveSkin effectiveSkin=ExplicitRetrievedSkin){
    if(!admitted)return;
    const int tab=admitted->active_equipment_tab;
    for(uint32_t slot=1;slot<=GWL_EQUIP_RELIC;++slot){
        const auto* item=ComparableEquipment(*admitted,EquipmentSlot(slot),tab);
        const auto* old=ComparableEquipment(retrieved,EquipmentSlot(slot),tab,active);
        if(!item||!old||!item->id||item->id!=old->id)continue;
        auto& diff=differences.body.slots[slot];
        const auto compare=[&](unsigned field,bool known,bool oldKnown,const auto& ids,const auto& previous){
            if(known&&oldKnown&&!(diff.contradictory&(uint32_t{1}<<field)))
                diff.Compare(field,!std::is_permutation(ids.begin(),ids.end(),previous.begin(),previous.end()));
        };
        if((item->stat_id||item->stat_explicitly_empty)&&(old->stat_id||old->stat_explicitly_empty))
            diff.Compare(2,item->stat_id!=old->stat_id);
        compare(3,item->upgrades_observed,old->upgrades_observed,item->upgrades,old->upgrades);
        compare(4,item->infusions_observed,old->infusions_observed,item->infusions,old->infusions);
        // Resolve retrieved identity only; a zero Live skin is unavailable.
        const auto oldSkin=effectiveSkin(*old);
        if(item->skin&&oldSkin)diff.Compare(5,item->skin!=oldSkin);
        if(item->skin&&item->skin==oldSkin){
            for(size_t i=0;i<DyeChannels::PositionCount;++i)
                CompareDyeFallback(diff,i,DyeChannels::Observe(item->dyes,i),DyeChannels::Observe(old->dyes,i));
        }else if(item->skin&&!oldSkin&&!item->dyes.empty()){
            // No verified retrieved appearance identity: an observed dye
            // cannot establish a compatible fallback on an unknown skin.
            for(size_t i=0;i<DyeChannels::PositionCount;++i){
                const auto live=DyeChannels::Observe(item->dyes,i);
                if(live.id||live.state==DyeChannels::State::Inapplicable)
                    diff.BlockFallback(6+static_cast<unsigned>(i));
            }
        }
    }
}
// Apply the same receipt gate for active and inactive observations. A
// confirmed replacement makes old item-dependent facts inapplicable;
// it does not prove any of the replacement's attributes equal.
template<class EffectiveSkin=decltype(&ExplicitRetrievedSkin)>
inline EquipmentObservation PrepareEquipmentReceipt(const Character& retrieved,
    EquipmentObservation differences,const Receipt& receipt,int tab,bool active,const Character* admitted,
    EffectiveSkin effectiveSkin=ExplicitRetrievedSkin){
    if(!EquipmentConflicts::ValidTab(tab))return {};
    RestrictEquipmentAgreement(differences,receipt,tab,active);
    if(admitted&&admitted->active_equipment_tab==tab)
        CompareAdmittedComponents(retrieved,admitted,differences,active,effectiveSkin);
    // An agreement must still have a winning receipt at this coordinate.
    RestrictEquipmentAgreement(differences,receipt,tab,active);
    for(uint32_t slot=1;slot<=GWL_EQUIP_RELIC;++slot){
        const auto* base=receipt.Find(Kind::Item,tab,static_cast<int>(slot));
        const auto* old=ComparableEquipment(retrieved,EquipmentSlot(slot),tab,active);
        if(!base||!old||(!old->id&&!old->explicitly_empty))continue;
        auto& diff=differences.body.slots[slot];
        // A committed exact-slot base is itself sufficient to settle
        // occupancy and identity against a known retrieved base. This
        // also clears a retained empty contradiction when the item returns.
        diff.Compare(0,(base->values[0]!=0)!=(old->id!=0));
        diff.Compare(1,base->values[0]!=old->id);
        if(base->values[0]!=old->id){
            diff.retired|=1020u;
            diff.comparable&=~1020u;diff.contradictory&=~1020u;diff.fallbackBlocked&=~1020u;
        }else if(const auto* skin=receipt.Find(Kind::Skin,tab,static_cast<int>(slot));
                 skin&&skin->dependency==base->values[0]&&effectiveSkin(*old)&&skin->values[0]!=effectiveSkin(*old)){
            diff.retired|=960u;
            diff.comparable&=~960u;diff.contradictory&=~960u;diff.fallbackBlocked&=~960u;
        }
    }
    return differences;
}
// Compatibility helper for existing callers and regression fixtures. The
// runtime prepares the immutable receipt delta before taking its reader lock.
template<class EffectiveSkin=decltype(&ExplicitRetrievedSkin)>
inline void ReconcileEquipmentReceipt(EquipmentConflicts& owner,const Character& retrieved,
    EquipmentObservation differences,const Receipt& receipt,int tab,bool active,const Character* admitted,
    EffectiveSkin effectiveSkin=ExplicitRetrievedSkin){
    const auto prepared=PrepareEquipmentReceipt(retrieved,std::move(differences),receipt,tab,active,admitted,effectiveSkin);
    owner.Reconcile(tab,prepared.body,prepared.equipmentTab);
}
// Compare extended coordinates independently. Incomplete legend pairs
// can prove a conflict but cannot settle a previous complete-pair conflict.
inline uint32_t OriginalLegendCode(const std::string& id){
    return id.size()==7&&id.compare(0,6,"Legend")==0&&id[6]>='1'&&id[6]<='8'?static_cast<uint32_t>(id[6]-'0'):0u;
}
template<class LegendCode>
void CompareExtendedBuildField(Differences& diff,const BuildTemplate& build,const Field& f,LegendCode code){
    if(!Cache::LiveConfigurationStore::Valid(f))return;
    if(f.kind==Kind::AquaticSkill){
        const auto& bar=build.aquatic_skills;
        const uint32_t ids[]={bar.heal,bar.utilities[0],bar.utilities[1],bar.utilities[2],bar.elite};
        const auto i=f.position;
        if(ids[i]||(bar.empty_slots&(1u<<i)))diff.Compare(18+i,ids[i]!=f.values[0]);
    }else if(f.kind==Kind::PetSelection&&build.profession=="Ranger"&&build.pets_known){
        const auto i=f.position;
        const uint32_t ids[]={build.pets.terrestrial[0],build.pets.terrestrial[1],build.pets.aquatic[0],build.pets.aquatic[1]};
        if(ids[i]||(build.pets_empty_slots&(1u<<i)))diff.Compare(23+i,ids[i]!=f.values[0]);
    }else if(f.kind==Kind::LegendPair&&build.profession=="Revenant"&&build.legends_known){
        const int env=f.position;const auto& pair=env?build.legends.aquatic:build.legends.terrestrial;
        std::array<uint32_t,2> ids{code(pair[0]),code(pair[1])};
        const uint32_t known=(ids[0]||((build.legends_empty_slots>>(env*2))&1u)?1u:0u)|
            (ids[1]||((build.legends_empty_slots>>(env*2))&2u)?2u:0u);
        if(!known)return;
        const uint32_t observed=f.values[0];
        std::array<uint32_t,2> current{f.values[1]-1,f.values[2]-1};
        const auto unmatched=[](const auto& a,uint32_t ak,const auto& b,uint32_t bk){
            unsigned deficit=0;uint32_t consumed=0;
            for(size_t i=0;i<2;++i)if(ak&(1u<<i)){
                bool match=false;
                for(size_t j=0;j<2;++j)if((bk&(1u<<j))&&!(consumed&(1u<<j))&&a[i]==b[j]){
                    consumed|=1u<<j;match=true;break;
                }
                if(!match)++deficit;
            }
            return deficit;
        };
        const bool contradiction=(known==3&&unmatched(current,observed,ids,known))||
            (observed==3&&unmatched(ids,known,current,observed));
        if(contradiction||(known==3&&observed==3))diff.Compare(27+env,contradiction);
    }
}
template<class LegendCode>
void CompareExtendedBuild(Differences& diff,const Character& retrieved,const BuildTemplate& observed,LegendCode code){
    const int index=ComparisonSelection::BuildIndex(retrieved,-1,-1,observed.tab);
    if(index<0||retrieved.build_tabs[index].profession!=observed.profession)return;
    for(const auto& field:BuildFields(observed.tab,&observed,false))
        CompareExtendedBuildField(diff,retrieved.build_tabs[index],field,code);
}
// Durable build history only protects a retrieved field against an
// observation newer than its authoritative API watermark. It cannot
// establish a fresh marker, trait, body or skill.
template<class LegendCode=decltype(&OriginalLegendCode)>
inline void RetainBuildProtection(BuildConflicts& owner,const Character& retrieved,
    const std::vector<Cache::LiveConfigurationStore::Retained>& history,LegendCode code=OriginalLegendCode,bool currentReceipt=false){
    using namespace Cache::LiveConfigurationStore;
    for(const auto& saved:history){
        const auto& f=saved.field;
        if(!Build(f.kind)||!Valid(f)||(!currentReceipt&&(!RefreshEngine::PreferInGame(saved.observedUs,saved.apiUs)||saved.observedUs<=0)))continue;
        if(f.kind==Kind::BuildSelection){
            if(retrieved.active_build_tab>0&&static_cast<uint32_t>(retrieved.active_build_tab)!=f.values[0])
                owner.selection.Compare(0,true);
            continue;
        }
        const int index=ComparisonSelection::BuildIndex(retrieved,-1,-1,f.tab);
        if(index<0)continue;
        const auto& build=retrieved.build_tabs[index];
        if(build.profession!=retrieved.profession)continue;
        auto& diff=owner.bodies[f.tab];
        if(f.kind==Kind::Specialization){
            const auto& old=build.specializations[f.position];
            const unsigned base=1+4*f.position;
            if((f.values[0]||f.count==0)&&(old.spec_id||old.explicitly_empty)&&old.spec_id!=f.values[0]){
                diff.Compare(base,true);continue;
            }
            if(f.count==0||(f.values[0]&&old.spec_id!=f.values[0]))continue;
            for(unsigned i=0;i<3;++i){
                // Newer anonymous evidence of this coordinate supersedes
                // older tier evidence without changing the parent's age.
                const bool newerAnonymous=!currentReceipt&&f.values[0]&&std::any_of(history.begin(),history.end(),[&](const auto& row){
                    return AnonymousSpecialization(row.field)&&row.field.tab==f.tab&&row.field.position==f.position&&
                        row.traitUs[i]>saved.traitUs[i]&&RefreshEngine::PreferInGame(row.traitUs[i],row.apiUs);
                });
                if(!newerAnonymous&&(currentReceipt||RefreshEngine::PreferInGame(saved.traitUs[i],saved.apiUs))&&f.TraitKnown(i)&&
                   (old.traits[i]>0||(old.traits[i]==0&&(old.empty_traits&(1u<<i))))&&
                   static_cast<uint32_t>(old.traits[i])!=f.values[i+1])
                    diff.Compare(base+i+1,true);
            }
        }else if(f.kind==Kind::AquaticSkill||f.kind==Kind::PetSelection||f.kind==Kind::LegendPair){
            Differences protection;
            CompareExtendedBuildField(protection,build,f,code);
            diff.contradictory|=protection.contradictory;
            diff.comparable|=protection.contradictory;
        }else{
            const auto& bar=build.terrestrial_skills;
            const uint32_t skills[]={bar.heal,bar.utilities[0],bar.utilities[1],bar.utilities[2],bar.elite};
            const unsigned i=f.kind==Kind::Heal?0:f.kind==Kind::Elite?4:1+f.position;
            if((skills[i]||(bar.empty_slots&(1u<<i)))&&skills[i]!=f.values[0])diff.Compare(13+i,true);
        }
    }
}
// Reconcile current admitted build fields against the latest retrieved body.
// This comparison has no historical timestamp eligibility test; it is not
// a persistence operation and cannot extend a receipt's lifetime.
template<class LegendCode=decltype(&OriginalLegendCode)>
inline void CompareCurrentBuild(BuildConflicts& owner,const Character& retrieved,
    int selection,const BuildTemplate* active,const BuildTemplate* inactive,LegendCode code=OriginalLegendCode){
    std::vector<Cache::LiveConfigurationStore::Retained> fields;
    const auto add=[&](const std::vector<Field>& values){
        for(const auto& f:values)fields.push_back({f});
    };
    if(selection>0)add(BuildFields(selection,nullptr,true));
    if(active)add(BuildFields(active->tab,active,false));
    if(inactive)add(BuildFields(inactive->tab,inactive,false));
    RetainBuildProtection(owner,retrieved,fields,code,true);
}
// A retained admitted base newer than the authoritative retrieved body
// may protect an exact slot after a revision change or reload. It must
// never be published as a fresh occupied or empty observation. In
// particular, an explicit empty protects against stale positive fallback
// even when the next accepted partial body omits that slot.
inline void RetainEquipmentBaseProtection(EquipmentConflicts& owner,const Character& retrieved,
    const std::vector<Cache::LiveConfigurationStore::Retained>& history){
    using namespace Cache::LiveConfigurationStore;
    for(const auto& saved:history){
        const auto& f=saved.field;
        if(f.kind!=Kind::Item||!Valid(f)||saved.observedUs<=0||!RefreshEngine::PreferInGame(saved.observedUs,saved.apiUs))continue;
        const auto* old=ComparableEquipment(retrieved,EquipmentSlot(static_cast<uint32_t>(f.position)),f.tab);
        if(!old||(!old->id&&!old->explicitly_empty)||old->id==f.values[0])continue;
        EquipmentBodyConflicts protection;
        auto& diff=protection.slots[f.position];
        if((f.values[0]!=0)!=(old->id!=0))diff.Compare(0,true);
        diff.Compare(1,true);
        owner.bodies[f.tab].RetainProtection(protection);
    }
}
// Recover contradictions from exact same-receipt socket evidence only.
// Never attach historical arrays to a current body, and never interpret
// sparse installed positions or unreadable sockets as a complete array.
// Requiring the base timestamp also avoids reusing a dependent component
// after a newer base receipt whose instance identity is not established.
inline void RetainEquipmentAttributeProtection(EquipmentConflicts& owner,const Character& retrieved,
    const std::vector<Cache::LiveConfigurationStore::Retained>& history){
    using namespace Cache::LiveConfigurationStore;
    using State=SocketPositionState;
    struct SlotHistory {
        const Retained* base=nullptr;
        const Retained* stat=nullptr;
        std::array<const Retained*,2> complete{};
        std::array<const Retained*,5> positions{};
        bool ambiguous=false;
    };
    std::array<std::array<SlotHistory,GWL_EQUIP_RELIC+1>,GWL_MAX_TEMPLATES+1> slots{};
    for(const auto& saved:history){
        const auto& f=saved.field;
        if((f.kind!=Kind::Item&&f.kind!=Kind::Stat&&f.kind!=Kind::Upgrades&&f.kind!=Kind::Infusions&&!SocketKind(f.kind))||
           !Valid(f)||saved.observedUs<=0||!RefreshEngine::PreferInGame(saved.observedUs,saved.apiUs))continue;
        auto& slot=slots[f.tab][f.position];
        auto& entry=f.kind==Kind::Item?slot.base:f.kind==Kind::Stat?slot.stat:f.kind==Kind::Upgrades?slot.complete[0]:
            f.kind==Kind::Infusions?slot.complete[1]:slot.positions[static_cast<int>(f.kind)-static_cast<int>(Kind::Upgrade1)];
        if(entry)slot.ambiguous=true;else entry=&saved;
    }
    for(int tab=1;tab<=static_cast<int>(GWL_MAX_TEMPLATES);++tab)
        for(uint32_t pos=1;pos<=GWL_EQUIP_RELIC;++pos){
            const auto& slot=slots[tab][pos];
            if(slot.ambiguous||!slot.base||!slot.base->field.values[0])continue;
            const auto id=slot.base->field.values[0];
            const auto* old=ComparableEquipment(retrieved,EquipmentSlot(pos),tab);
            if(!old||old->id!=id||old->explicitly_empty)continue;
            const auto eligible=[&](const Retained* field){
                return field&&field->observedUs==slot.base->observedUs&&field->field.dependency==id;
            };
            EquipmentBodyConflicts protection;
            auto& diff=protection.slots[pos];
            if(eligible(slot.stat)&&(old->stat_id||old->stat_explicitly_empty)&&slot.stat->field.values[0]!=old->stat_id)
                diff.Compare(2,true);
            for(size_t group=0;group<2;++group){
                const auto& previous=group?old->infusions:old->upgrades;
                if(!(group?old->infusions_observed:old->upgrades_observed))continue;
                const auto* complete=slot.complete[group];
                bool changed=false;
                if(eligible(complete)&&!complete->field.partial){
                    const auto& f=complete->field;
                    changed=!std::is_permutation(f.values.begin(),f.values.begin()+f.count,previous.begin(),previous.end());
                }else{
                    std::vector<uint32_t> positives;
                    const size_t first=group?2:0,last=group?5:2;
                    for(size_t i=first;i<last;++i){
                        const auto* exact=slot.positions[i];
                        if(eligible(exact)&&exact->field.values[0]==static_cast<uint32_t>(State::Installed))
                            positives.push_back(exact->field.values[1]);
                    }
                    for(auto value:positives)
                        if(std::count(positives.begin(),positives.end(),value)>std::count(previous.begin(),previous.end(),value)){
                            changed=true;break;
                        }
                }
                if(changed)diff.Compare(static_cast<unsigned>(3+group),true);
            }
            if(protection.Conflict())owner.bodies[tab].RetainProtection(protection);
        }
}
// A receipt history is bounded by template and slot. The durable primary
// key makes each base/skin coordinate unique. Retain the original first
// matching semantics even for a noncanonical duplicate input.
class DyeHistoryDependencies {
    using Retained=Cache::LiveConfigurationStore::Retained;
    struct Entry {const Retained* first=nullptr;bool duplicate=false;};
    using Grid=std::array<std::array<Entry,GWL_EQUIP_SHOULDERS+1>,GWL_MAX_TEMPLATES+1>;
    Grid bases_{},skins_{};
    const std::vector<Retained>& history_;
public:
    explicit DyeHistoryDependencies(const std::vector<Retained>& history):history_(history){
        using namespace Cache::LiveConfigurationStore;
        for(const auto& saved:history){
            const auto& f=saved.field;
            if((f.kind!=Kind::Item&&f.kind!=Kind::Skin)||!DyePosition(f.position)||!Valid(f))continue;
            auto& entry=(f.kind==Kind::Item?bases_:skins_)[f.tab][f.position];
            if(entry.first)entry.duplicate=true;else entry.first=&saved;
        }
    }
    const Retained* Find(Kind kind,const Retained& dye)const{
        using namespace Cache::LiveConfigurationStore;
        const auto& f=dye.field;
        if((kind!=Kind::Item&&kind!=Kind::Skin)||!DyeKind(f.kind)||!Valid(f))return nullptr;
        const auto& entry=(kind==Kind::Item?bases_:skins_)[f.tab][f.position];
        if(!entry.duplicate)return entry.first&&entry.first->observedUs>=dye.observedUs?entry.first:nullptr;
        // Exceptional noncanonical input: preserve the previous ordered
        // search rather than allowing a different duplicate to win.
        const auto it=std::find_if(history_.begin(),history_.end(),[&](const auto& v){
            return v.field.kind==kind&&v.field.tab==f.tab&&v.field.position==f.position&&
                Valid(v.field)&&v.observedUs>=dye.observedUs;
        });
        return it==history_.end()?nullptr:&*it;
    }
};
// Compare independent current equipment fields without consulting an API clock.
template<class EffectiveSkin=decltype(&ExplicitRetrievedSkin)>
inline void CompareCurrentEquipment(EquipmentConflicts& owner,const Character& retrieved,
    int selection,const Character* active,const Character* inactive,EffectiveSkin effectiveSkin=ExplicitRetrievedSkin){
    if(selection>0&&retrieved.active_equipment_tab>0)
        owner.selection.Compare(0,selection!=retrieved.active_equipment_tab);
    const auto compare=[&](const Character* body,bool isActive){
        if(!body)return;
        const int tab=body->active_equipment_tab;
        const Receipt receipt{EquipmentFields(tab,body,false,true)};
        const auto diff=PrepareEquipmentReceipt(retrieved,{},receipt,tab,isActive,body,effectiveSkin);
        owner.Reconcile(tab,diff.body);
    };
    compare(active,true);compare(inactive,false);
}
// Rebuild protective exclusions from durable history after a cache reload
// or unrelated API revision. Never use saved values as a current receipt.
// Only newer-than-authoritative-API records with the same retained base,
// skin and exact retrieved template/slot can protect that fallback.
template<class EffectiveSkin>
void RetainDyeProtection(EquipmentConflicts& owner,const Character& retrieved,
    const std::vector<Cache::LiveConfigurationStore::Retained>& history,EffectiveSkin effectiveSkin){
    using namespace Cache::LiveConfigurationStore;
    if(std::none_of(history.begin(),history.end(),[](const auto& saved){
        return DyeKind(saved.field.kind)&&Valid(saved.field)&&RefreshEngine::PreferInGame(saved.observedUs,saved.apiUs)&&saved.observedUs>0;
    }))return;
    const DyeHistoryDependencies dependencies(history);
    for(const auto& saved:history){
        const auto& f=saved.field;
        if(!DyeKind(f.kind)||!Valid(f)||!RefreshEngine::PreferInGame(saved.observedUs,saved.apiUs)||saved.observedUs<=0)continue;
        const auto* base=dependencies.Find(Kind::Item,saved);
        const auto* skin=dependencies.Find(Kind::Skin,saved);
        if(!base||!skin||base->field.values[0]!=f.dependency||
           skin->field.dependency!=f.dependency||skin->field.values[0]!=f.values[0])continue;
        const auto* old=ComparableEquipment(retrieved,EquipmentSlot(static_cast<uint32_t>(f.position)),f.tab);
        if(!old||old->id!=f.dependency)continue;
        const auto oldSkin=effectiveSkin(*old);
        EquipmentBodyConflicts protection;
        auto& diff=protection.slots[f.position];
        const auto channel=static_cast<size_t>(static_cast<int>(f.kind)-static_cast<int>(Kind::Dye1));
        if(oldSkin==f.values[0]){
            const auto live=f.count==2?DyeChannels::Observation{DyeChannels::State::Inapplicable,0}:
                DyeChannels::Observation{f.values[2]==1?DyeChannels::State::Remover:DyeChannels::State::Color,
                    static_cast<int>(f.values[2])};
            CompareDyeFallback(diff,channel,live,DyeChannels::Observe(old->dyes,channel));
        }else if(oldSkin)diff.Compare(5,true);
        else diff.BlockFallback(6+static_cast<unsigned>(channel));
        // History may retain protection, never establish an agreement.
        diff.comparable=diff.contradictory|diff.fallbackBlocked;
        if(diff.comparable)owner.bodies[f.tab].RetainProtection(protection);
    }
}
}
}
