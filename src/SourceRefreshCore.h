#pragma once
// Pure provider-neutral guide patch. Missing values are never deletion signals.
// Source HTML adapters currently supply positive values; explicit empty values
// are reserved for positively identified removals, not zero/default templates.
#include "BuildSourcePage.h"
#include "AscendedStatNames.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>
#include "ChatLink.h"
#include "InfusionTotalsCore.h"
#include "GearEditCore.h"
#include "SkillEditCore.h"
#include <optional>
#include <set>
#include <type_traits>
namespace AlterEgo::SourceRefresh {
template<class T> using Field=std::optional<T>;
struct GearPatch {
    Field<uint32_t> item,stat,rune,sigil,sigil2;
    Field<std::string> statName,type;
};
struct SpecPatch { Field<uint32_t> id; std::array<Field<int>,3> traits; };
struct Patch {
    std::string profession,sourceUrl,warning;
    std::array<SpecPatch,3> specs;
    bool completeSpecs=false;
    std::array<Field<uint32_t>,5> skills;
    std::array<Field<uint32_t>,4> companions;
    std::optional<InactiveLegendPalettes> inactivePalettes;
    std::optional<InactiveLegendContext> inactiveContext;
    std::optional<RevenantActivePaletteEvidence> activePalettes;
    std::string verifiedTemplate;
    bool contradictoryInvocations=false;
    std::map<std::string,GearPatch> gear;
    std::set<std::string> removedSlots;
    Field<uint32_t> rune,relic;
    Field<std::vector<SnowCrows::InfusionTotal>> infusions;
};
inline bool Armor(const std::string& s){
    return s=="Helm"||s=="Shoulders"||s=="Coat"||s=="Gloves"||s=="Leggings"||s=="Boots";
}
inline bool LandWeapon(const std::string& s){return s=="WeaponA1"||s=="WeaponA2"||s=="WeaponB1"||s=="WeaponB2";}
inline bool LandGear(const std::string& s){
    return Armor(s)||LandWeapon(s)||s=="Backpack"||s=="Accessory1"||s=="Accessory2"||s=="Amulet"||s=="Ring1"||s=="Ring2";
}
inline std::string WeaponKey(std::string s){
    if(s=="Longbow")return "LongBow";
    if(s=="Shortbow")return "ShortBow";
    return s;
}
// A partial specialization line has no reliable positional identity unless
// all three lines are present or the existing specialization ID matches.
struct UnknownPaletteResolver {
    uint32_t operator()(uint16_t,uint32_t,int,int)const{return 0;}
};
struct UnknownPalettePair {
    bool operator()(uint16_t,uint32_t)const{return false;}
};
struct UnknownLegendInvocation {
    uint32_t operator()(uint32_t)const{return 0;}
};
template<class Tier,class Resolve=UnknownPaletteResolver,class Match=UnknownPalettePair,class Invocation=UnknownLegendInvocation>
Patch FromPage(const SnowCrows::Page& page,Tier tier,bool initial=false,Resolve resolve={},Match match={},Invocation invocation={}){
    Patch p;p.profession=page.profession;p.sourceUrl=page.sourceUrl;p.warning=page.importWarning;
    std::set<uint32_t> ids;
    if(!page.templateCode.empty()){
        DecodedBuildLink decoded{};
        if(ChatLink::DecodeBuild(page.templateCode,decoded)&&page.profession==ChatLink::ProfessionName(decoded.profession)){
            p.verifiedTemplate=page.templateCode;
            if(decoded.profession==PROF_REVENANT&&decoded.companion_choices_known&&
               page.legendInvocationSkills[0]&&page.legendInvocationSkills[1]){
                const auto first=invocation(decoded.legends[0]),second=invocation(decoded.legends[1]);
                if(first&&second){
                    // Independent invocation IDs corroborate the pair, not
                    // the active stance or the physical utility order.
                    const auto a=page.legendInvocationSkills[0],b=page.legendInvocationSkills[1];
                    if(!((a==first&&b==second)||(a==second&&b==first))){
                        p.contradictoryInvocations=true;
                        p.warning+=" Published legend invocation skills differ from the native template; terrestrial stance proposals omitted.";
                    }
                }
            }
            if(decoded.companion_choices_known&&(decoded.profession==PROF_RANGER||decoded.profession==PROF_REVENANT)){
                for(size_t i=0;i<p.companions.size();++i){
                    const auto id=decoded.profession==PROF_RANGER?decoded.pets[i]:decoded.legends[i];
                    if(id)p.companions[i]=id; // guide zero is ambiguous, never a deletion
                }
                p.inactivePalettes=RecordedInactiveLegendPalettes(decoded);
                p.inactiveContext=RecordedInactiveLegendContext(decoded);
            }
            p.activePalettes=RecordRevenantActivePalettes(decoded,resolve);
            // Published exact skill IDs are independent positive evidence.
            // Keep wire evidence alongside one only if a cached contextual
            // resolution agrees, or an otherwise unresolved exact pair is
            // positively present in the published profession palette pairs.
            if(p.activePalettes)for(size_t i=0;i<5;++i){
                auto& row=(*p.activePalettes)[i];
                if(!page.skills[i])continue;
                if(row[0]&&row[2]<256&&row[3]<256&&
                   (row[1]==page.skills[i]||(!row[1]&&match(static_cast<uint16_t>(row[0]),page.skills[i]))))
                    row[1]=page.skills[i];
                else{
                    row={};
                    p.warning+=" Published "+std::string(SkillEdit::SlotLabel(i))+
                        " ID and template palette could not be reconciled; guide skill retained.";
                }
            }
        }else p.warning+=" Published build link could not be validated for this profession; ignored.";
    }
    p.completeSpecs=std::all_of(page.specs.begin(),page.specs.end(),[&](const auto& s){return s.id&&ids.insert(s.id).second;});
    for(size_t i=0;i<3;++i){
        const auto& s=page.specs[i];if(!s.id)continue;
        p.specs[i].id=s.id;
        for(size_t j=0;j<s.traits.size();++j){
            const auto id=s.traits[j];if(!id||id>INT32_MAX)continue;
            int t=tier(s.id,id);
            // A complete list is published in tier order. A partial list is not.
            if(t==-1&&(s.traits.size()==3||initial))t=static_cast<int>(j);
            if(t>=0&&t<3&&!p.specs[i].traits[t])p.specs[i].traits[t]=static_cast<int>(id);
            else p.warning+=" A trait tier was unresolved and retained locally.";
        }
    }
    // The parser preserves positions; unknown/zero fields do not clear a slot.
    for(size_t i=0;i<5;++i)if(page.skills[i])p.skills[i]=page.skills[i];
    for(const auto& [slot,g]:page.gear){
        if(!LandGear(slot))continue;
        if(LandWeapon(slot)&&!g.weaponType.empty()&&!EquipmentChoice::WeaponEnvironmentAllowed(slot,g.weaponType=="Harpoon Gun"?"Speargun":g.weaponType)){
            p.warning+=" An unsupported aquatic weapon in a terrestrial guide was ignored.";continue;
        }
        auto& dest=p.gear[slot];
        if(g.itemId)dest.item=g.itemId;
        if(g.statId)dest.stat=g.statId;
        if(!g.statName.empty())dest.statName=g.statName;
        if(!g.weaponType.empty())dest.type=WeaponKey(g.weaponType);
        if(Armor(slot)&&!g.upgrades.empty())dest.rune=g.upgrades[0];
        if(LandWeapon(slot)&&!g.upgrades.empty())dest.sigil=g.upgrades[0];
        if(LandWeapon(slot)&&g.upgrades.size()>1)dest.sigil2=g.upgrades[1];
    }
    if(page.uniformRunePublished&&page.runeId)p.rune=page.runeId;
    if(page.relicId)p.relic=page.relicId;
    if(!page.infusions.empty())p.infusions=page.infusions;
    return p;
}
template<class Build> bool HasLocalInfusions(const Build& b){
    return b.infusion_summary_present||std::any_of(b.gear.begin(),b.gear.end(),[](const auto& e){
        return InfusionSlotEligible(e.first)&&HasSlotInfusionData(e.second);
    });
}
template<class Build> void AdoptInfusions(Build& b,const std::vector<SnowCrows::InfusionTotal>& v){
    ForgetSlotInfusions(b);ForgetAggregateInfusions(b);
    for(const auto& i:v)if(i.itemId&&i.count>0)b.infusion_totals.push_back({i.itemId,i.count,""});
}
enum class ItemCompatibility { Compatible, Incompatible, Unknown };
struct UnknownCompatibility {
    template<class Slot> ItemCompatibility operator()(const Slot&,const GearPatch&)const{return ItemCompatibility::Unknown;}
};
struct Report { std::vector<std::string> notes; bool offerInfusions=false; };
// Both environment bars use the same positional merge: an omitted slot is
// never a swap or deletion. A conflicting utility group is left untouched.
template<class Bar> uint8_t ApplyGuideBar(Bar& bar,const std::array<Field<uint32_t>,5>& skills,Report& report){
    uint8_t supplied=0;
    if(skills[0]){bar.heal=*skills[0];supplied|=1;}
    if(skills[4]){bar.elite=*skills[4];supplied|=16;}
    std::array<uint32_t,3> utilities{};
    for(size_t i=0;i<3;++i)utilities[i]=skills[i+1].value_or(bar.utilities[i]);
    std::set<uint32_t> unique;bool ambiguous=false;
    for(auto id:utilities)if(id&&!unique.insert(id).second)ambiguous=true;
    if(ambiguous)report.notes.push_back("Utility changes conflict with a retained slot; utility bar left unchanged for review.");
    else{
        std::copy(utilities.begin(),utilities.end(),bar.utilities);
        for(size_t i=1;i<=3;++i)if(skills[i])supplied|=static_cast<uint8_t>(1u<<i);
    }
    // Preserve unmentioned evidence. The guide adapters omit ordinary
    // zero/default values; a supplied zero is reserved for a real removal.
    if constexpr(std::is_same_v<std::decay_t<Bar>,SkillBar>)
        for(unsigned i=0;i<5;++i)if((supplied&(1u<<i))&&skills[i]){
            const auto bit=static_cast<uint8_t>(1u<<i);
            if(*skills[i])bar.empty_slots&=static_cast<uint8_t>(~bit);
            else bar.empty_slots|=bit;
        }
    return supplied;
}
template<class Build> void MergeGuideSkillEvidence(Build& b,const Patch& p,Report& report,
    unsigned blockedContexts=0){

    for(size_t env=0;env<2;++env){
        auto& bar=env?b.aquatic_skills:b.terrestrial_skills;
        const auto oldBar=SkillEdit::DisplayBar(bar);
        auto skills=env?std::array<Field<uint32_t>,5>{}:p.skills;
        if(blockedContexts&(1u<<env))continue;
        std::array<bool,5> adopt{};
        if(b.profession=="Revenant"&&p.activePalettes){
            for(size_t i=0;i<5;++i){
                const auto& row=(*p.activePalettes)[env*5+i];
                if(!row[0])continue; // guide zero never clears
                // All exact context values must have been supplied by the
                // template and must match the resulting composed build.
                if(!p.companions[env*2]||!p.companions[env*2+1]||
                   !row[2]||!row[3]||row[2]==row[3]||
                   row[2]!=b.legend_codes[env*2]||row[3]!=b.legend_codes[env*2+1]||
                   row[4]!=b.specializations[2].spec_id){
                    report.notes.push_back(std::string(env?"Aquatic ":"Terrestrial ")+SkillEdit::SlotLabel(i)+
                        ": template palette context differs; local evidence retained.");
                    continue;
                }
                if(skills[i]&&*skills[i]!=row[1])continue;
                if(row[1]){
                    skills[i]=row[1];adopt[i]=true;
                }else if(!skills[i]&&!oldBar[i].id){
                    // Exact nonzero wire evidence can describe an unresolved
                    // slot, but cannot replace an existing positive typed ID.
                    adopt[i]=true;
                }
            }
        }
        const uint8_t supplied=ApplyGuideBar(bar,skills,report);
        if(b.profession!="Revenant")continue;
        // A transition's zero-filled retirement marker is not an observed
        // empty bar. Materialize only fields explicitly supplied by the guide.
        if(b.rev_stance_source.is_object()){
            using Json=std::decay_t<decltype(b.rev_stance_source)>;
            const auto key=SkillEdit::StanceBarKey(env,0);
            const bool retired=(SkillEdit::UnresolvedStanceEnvironments(b.rev_stance_source)&(1u<<env))!=0;
            if(retired)b.rev_stance_source.erase(key);
            if(supplied){
                auto sparse=b.rev_stance_source.value(key,Json::object());
                if(supplied&1u)sparse["heal"]=bar.heal;
                if(supplied&16u)sparse["elite"]=bar.elite;
                // JSON arrays use null for an unrecorded physical utility slot.
                // Only grow through the last positively supplied position.
                for(size_t i=0;i<3;++i)if(supplied&(1u<<(i+1))){
                    if(!sparse.contains("utilities"))sparse["utilities"]=Json::array();
                    auto& utilities=sparse["utilities"];
                    while(utilities.size()<=i)utilities.push_back(nullptr);
                    utilities[i]=bar.utilities[i];
                }
                auto mask=sparse.contains("empty_slots")?SkillEdit::JsonDisplaySlot(sparse.at("empty_slots"),31).id:0u;
                for(unsigned i=0;i<5;++i)if((supplied&(1u<<i))&&skills[i]){
                    if(*skills[i])mask&=~(1u<<i);
                    else mask|=1u<<i;
                }
                if(mask||sparse.contains("empty_slots"))sparse["empty_slots"]=mask;
                b.rev_stance_source[key]=std::move(sparse);
            }
        }
        const auto after=SkillEdit::DisplayBar(bar);
        uint8_t explicitClears=0;
        for(size_t i=0;i<5;++i)if((supplied&(1u<<i))&&skills[i]&&!*skills[i])
            explicitClears|=static_cast<uint8_t>(1u<<i);
        SkillEdit::RetirePaletteEdits(b.rev_active_palettes,env!=0,oldBar,after,explicitClears);
        for(size_t i=0;i<5;++i)if(adopt[i]){
            const auto& row=(*p.activePalettes)[env*5+i];
            if((row[1]&&!(supplied&(1u<<i)))||after[i].id!=row[1])continue;
            if(!b.rev_active_palettes)b.rev_active_palettes=RevenantActivePaletteEvidence{};
            (*b.rev_active_palettes)[env*5+i]=row;
        }
    }
}
template<class Build,class TwoHanded,class Compatibility=UnknownCompatibility> bool Apply(const Build& before,const Patch& p,Build& result,Report& report,std::string& error,TwoHanded twoHanded,Compatibility compatibility={},bool initial=false){
    report={};error.clear();
    if(before.profession!=p.profession||before.source_url.empty()||before.source_url!=p.sourceUrl){
        error="The guide no longer matches the Loadout profession or source URL.";return false;
    }
    Build b=before;
    b.import_warning=p.warning;
    if(!p.warning.empty())report.notes.push_back(p.warning);
    // Reuse a matching old specialization's traits even when its position
    // changes. An incompatible specialization cannot retain old traits.
    for(size_t i=0;i<3;++i){
        const auto& spec=p.specs[i];if(!spec.id)continue;
        size_t target=i;
        if(!p.completeSpecs&&!initial){
            target=3;for(size_t j=0;j<3;++j)if(before.specializations[j].spec_id==*spec.id)target=j;
            if(target==3){report.notes.push_back("Partial specialization layout: unmatched line retained for manual review.");continue;}
        }
        auto line=before.specializations[target];
        if(line.spec_id!=*spec.id){
            line={};line.spec_id=*spec.id;
            for(const auto& old:before.specializations)if(old.spec_id==*spec.id){line=old;break;}
        }
        for(size_t t=0;t<3;++t)if(spec.traits[t]){
            line.traits[t]=*spec.traits[t];
            if constexpr(std::is_same_v<std::decay_t<decltype(line)>,SpecLine>){
                const auto bit=static_cast<uint8_t>(1u<<t);
                if(line.traits[t])line.empty_traits&=static_cast<uint8_t>(~bit);
                else line.empty_traits|=bit;
            }
        }
        b.specializations[target]=line;
    }
    // Companion selection is positional. A partially supplied pair must not
    // displace an omitted local slot or create an illegal duplicate.
    unsigned changedContexts=0,blockedContexts=0;
    std::array<bool,2> qualifiedPair{};
    if(b.profession=="Ranger"||b.profession=="Revenant"){
        const bool legend=b.profession=="Revenant";
        std::array<bool,2> acceptedEnvironment{};
        for(size_t env=0;env<2;++env){
            const size_t first=env*2;
            auto current=[&](size_t i)->uint32_t{
                return legend?b.legend_codes[first+i]:(env?b.pets.aquatic[i]:b.pets.terrestrial[i]);
            };
            if(legend&&env==0&&p.contradictoryInvocations){
                blockedContexts|=1u<<env;continue;
            }
            const auto a=p.companions[first].value_or(current(0));
            const auto c=p.companions[first+1].value_or(current(1));
            const bool complete=p.companions[first]&&p.companions[first+1]&&
                *p.companions[first]&&*p.companions[first+1];
            if(!p.companions[first]&&!p.companions[first+1])continue;
            if(a&&a==c){
                if(legend)blockedContexts|=1u<<env;
                report.notes.push_back("Companion pair conflicts with a retained slot; pair left unchanged for review.");
                continue;
            }
            if(legend){
                if(a>UINT8_MAX||c>UINT8_MAX){blockedContexts|=1u<<env;continue;}
                b.legend_codes[first]=static_cast<uint8_t>(a);
                b.legend_codes[first+1]=static_cast<uint8_t>(c);
                acceptedEnvironment[env]=complete;
            }else{
                auto* pair=env?b.pets.aquatic:b.pets.terrestrial;
                pair[0]=a;pair[1]=c;
            }
        }
        // The saved Stances payload is the exact prior context. Archive or
        // restore before merging any proposed guide skills; omission is
        // retention only within the same context, not across a stance swap.
        if(legend&&!initial&&before.rev_stance_source.is_object()){
            using Json=std::decay_t<decltype(b.rev_stance_source)>;
            auto stance=before.rev_stance_source;
            const auto oldPairs=stance.value("legend_codes",Json::array());
            const auto pairs=SkillEdit::OverlayCompanionSlots(oldPairs,
                {b.legend_codes[0],b.legend_codes[1],b.legend_codes[2],b.legend_codes[3]},255);
            const auto oldThird=before.specializations[2].spec_id,newThird=b.specializations[2].spec_id;
            for(size_t env=0;env<2;++env)
                if(SkillEdit::StancePairContext(oldPairs,env,oldThird)!=SkillEdit::StancePairContext(pairs,env,newThird))
                    changedContexts|=1u<<env;
            if(changedContexts){
                if(!SkillEdit::TransitionStanceContext(stance,pairs,oldThird,newThird)){
                    error="Guide changed the stance context, but the previous configuration could not be safely archived.";
                    return false;
                }
                SkillEdit::ApplyStancePayload(b,stance);
                report.notes.push_back("Stances context changed; previous exact configuration archived or restored.");
            }
        }
        // Guide skill IDs can only be associated with a changed context when
        // the source supplies the exact new pair and third specialization.
        if(legend){
            DecodedBuildLink wire{};
            const bool wireKnown=!p.verifiedTemplate.empty()&&ChatLink::DecodeBuild(p.verifiedTemplate,wire)&&
                wire.profession==PROF_REVENANT&&wire.companion_choices_known;
            for(size_t env=0;env<2;++env){
                const LegendPaletteContext current={b.legend_codes[env*2],b.legend_codes[env*2+1],b.specializations[2].spec_id};
                qualifiedPair[env]=wireKnown&&acceptedEnvironment[env]&&KnownLegendPaletteContext(current)&&
                    WireLegendPaletteContext(wire,env)==current&&!(blockedContexts&(1u<<env));
                const bool unresolved=b.rev_stance_source.is_object()&&
                    (SkillEdit::UnresolvedStanceEnvironments(b.rev_stance_source)&(1u<<env));
                const bool contradictory=wireKnown&&wire.legends[env*2]&&wire.legends[env*2+1]&&
                    WireLegendPaletteContext(wire,env)!=current;
                if(contradictory||(((changedContexts&(1u<<env))||unresolved)&&!qualifiedPair[env])){
                    blockedContexts|=1u<<env;
                    report.notes.push_back(std::string(env?"Aquatic":"Terrestrial")+
                        " guide skill proposals omitted: the complete matching stance context was not supplied.");
                }
            }
        }
        // The wire block is two independent three-slot groups. Refresh
        // each only when its two legend choices and all three positive
        // palettes were supplied and accepted. An absent prior six-slot
        // block cannot represent one known group without inventing zeros.
        if(legend&&p.inactivePalettes){
            if(initial&&!blockedContexts){
                b.inactive_rev_skills=p.inactivePalettes;
                b.rev_inactive_context=p.inactiveContext;
            }else{
                for(size_t env=0;env<2;++env){
                    const auto first=p.inactivePalettes->begin()+env*3;
                    const LegendPaletteContext current={b.legend_codes[env*2],b.legend_codes[env*2+1],b.specializations[2].spec_id};
                    const bool manualSecond=b.rev_stance_source.is_object()&&b.rev_stance_source.contains(SkillEdit::StanceBarKey(env,1));
                    if(manualSecond&&acceptedEnvironment[env])
                        report.notes.push_back("Local configured second Stances bar retained; guide inactive order not substituted.");
                    acceptedEnvironment[env]=acceptedEnvironment[env]&&!manualSecond&&
                        !(blockedContexts&(1u<<env))&&
                        std::all_of(first,first+3,[](uint16_t id){return id!=0;})&&
                        InactivePaletteContextVerdict(p.inactiveContext,env,current)==InactiveContextVerdict::Matches;
                }
                if(acceptedEnvironment[0]&&acceptedEnvironment[1]){
                    b.inactive_rev_skills=p.inactivePalettes;
                    b.rev_inactive_context=p.inactiveContext;
                }else if(b.inactive_rev_skills){
                    for(size_t env=0;env<2;++env)if(acceptedEnvironment[env]){
                        std::copy_n(p.inactivePalettes->begin()+env*3,3,b.inactive_rev_skills->begin()+env*3);
                        if(!b.rev_inactive_context)b.rev_inactive_context=UnknownInactiveLegendContext;
                        (*b.rev_inactive_context)[env]=(*p.inactiveContext)[env];
                    }
                }
            }
        }
    }
    MergeGuideSkillEvidence(b,p,report,blockedContexts);
    if(initial&&b.profession=="Revenant"){
        // The native guide packet is original provenance, not a current
        // share link for an independently projected set of fields. Derive
        // a current link only from the accepted composition after import.
        b.chat_link.clear();
        // On a fresh import, a rejected environment has no accepted bar.
        // Keep it explicitly unresolved rather than encoding a false
        // empty current configuration. Never retire existing refresh data.
        if(blockedContexts){
            using Json=std::decay_t<decltype(b.rev_stance_source)>;
            if(!b.rev_stance_source.is_object())b.rev_stance_source=Json::object();
            b.rev_stance_source["rev_unresolved"]=SkillEdit::UnresolvedStanceEnvironments(b.rev_stance_source)|blockedContexts;
        }
    }
    if(b.profession=="Revenant"&&b.rev_stance_source.is_object()){
        // Current positive source evidence resolves the environment's
        // transition marker; a genuinely omitted first or second bar is
        // still omitted. Do not invent a complete five-skill configuration.
        auto mask=SkillEdit::UnresolvedStanceEnvironments(b.rev_stance_source);
        for(size_t env=0;env<2;++env){
            if(!(mask&(1u<<env)))continue;
            const auto& bar=env?b.aquatic_skills:b.terrestrial_skills;
            if(SkillEdit::HasSkillSelection(SkillEdit::DisplayBar(bar))||
               SkillEdit::HasPaletteBarEvidence(b.rev_active_palettes,env!=0)||
               (b.inactive_rev_skills&&HasInactivePaletteGroup(*b.inactive_rev_skills,env)))
                mask&=~(1u<<env);
        }
        if(mask)b.rev_stance_source["rev_unresolved"]=mask;
        else b.rev_stance_source.erase("rev_unresolved");
    }
    const bool runePatch=p.rune||std::any_of(p.gear.begin(),p.gear.end(),[](const auto& e){return e.second.rune.has_value();});
    if(runePatch&&(b.rune_id||!b.rune_name.empty())){
        // The legacy global rune is a terrestrial fallback. Keep every
        // recorded per-slot override, and do not materialize an aquatic rune
        // the guide never supplied.
        for(auto& e:b.gear)if(Armor(e.first)&&!e.second.rune_id&&e.second.rune.empty()){
            e.second.rune_id=b.rune_id;e.second.rune=b.rune_name;
        }
        b.rune_id=0;b.rune_name.clear();
    }
    auto upgrade=[](uint32_t& id,std::string& name,const Field<uint32_t>& v){
        if(v&&(id!=*v||!*v)){id=*v;name.clear();}
    };
    for(const auto& [slot,g]:p.gear){
        if(!LandGear(slot))continue;
        if(slot=="WeaponA2"||slot=="WeaponB2"){
            const std::string main=slot=="WeaponA2"?"WeaponA1":"WeaponB1";
            const auto supplied=p.gear.find(main);
            const auto local=b.gear.find(main);
            if((supplied==p.gear.end()||!supplied->second.type)&&local!=b.gear.end()&&twoHanded(local->second.weapon_type)){
                report.notes.push_back(slot+": omitted main-hand type leaves local two-handed weapon intact; offhand proposal skipped.");
                continue;
            }
        }
        auto& s=b.gear[slot];s.slot=slot;
        const bool changedType=g.type&&!s.weapon_type.empty()&&WeaponKey(s.weapon_type)!=*g.type;
        const bool statSame=g.statName&&!s.stat_name.empty()&&NamedStats::SameCanonicalStat(*g.statName,s.stat_name);
        const bool changedStat=(g.stat&&s.stat_id&&*g.stat!=s.stat_id&&!statSame)||
            (g.statName&&!s.stat_name.empty()&&!statSame&&NamedStats::NormalizeKey(*g.statName)!=NamedStats::NormalizeKey(s.stat_name));
        if(g.item&&!*g.item)s.item_id=0; // positively identified removal
        else if(changedType){s.item_id=g.item.value_or(0);}
        else if(changedStat&&s.item_id){
            const auto match=compatibility(s,g);
            if(match==ItemCompatibility::Incompatible){
                s.item_id=g.item.value_or(0);
                report.notes.push_back(slot+": incompatible fixed-stat item replaced or cleared.");
            }else if(match==ItemCompatibility::Unknown){
                report.notes.push_back(slot+": exact item retained; compatibility with new stats is unverified.");
            }
        }else if(g.item&&!s.item_id)s.item_id=*g.item;
        // Guide item IDs are examples, not an instruction to replace a local
        // legendary or other exact item with the same recommended stats/type.
        if(g.type)s.weapon_type=*g.type;
        if(g.stat){if(s.stat_id!=*g.stat&&!g.statName)s.stat_name.clear();s.stat_id=*g.stat;}
        else if(changedStat)s.stat_id=0;
        if(g.statName)s.stat_name=*g.statName;
        upgrade(s.rune_id,s.rune,g.rune);upgrade(s.sigil_id,s.sigil,g.sigil);upgrade(s.sigil2_id,s.sigil2,g.sigil2);
        if(g.type&&LandWeapon(slot)&&!s.weapon_type.empty()&&!twoHanded(s.weapon_type)){
            if(s.sigil2_id||!s.sigil2.empty()||GearEdit::InfusionPositionCount(s)>1)
                report.notes.push_back(slot+": second sigil/infusion incompatible with one-handed weapon; removed in draft.");
            s.sigil2_id=0;s.sigil2.clear();
            if(s.infusion_ids.size()>1)s.infusion_ids.resize(1);
            if(s.infusion_attributes.size()>1)s.infusion_attributes.resize(1);
        }
    }
    if(p.rune)for(auto& e:b.gear)if(Armor(e.first))upgrade(e.second.rune_id,e.second.rune,p.rune);
    if(p.relic)upgrade(b.relic_id,b.relic_name,p.relic);
    for(const auto& slot:p.removedSlots)if(LandGear(slot)&&b.gear.erase(slot))report.notes.push_back(slot+": explicitly removed.");
    for(const char* main:{"WeaponA1","WeaponB1"}){
        const auto supplied=p.gear.find(main);
        if(supplied==p.gear.end()||!supplied->second.type||!twoHanded(*supplied->second.type))continue;
        const std::string off=std::string(main)=="WeaponA1"?"WeaponA2":"WeaponB2";
        if(p.gear.count(off)&&!p.removedSlots.count(off)){
            error="Guide contains conflicting two-handed and offhand equipment.";return false;
        }
        if(b.gear.erase(off))report.notes.push_back(off+": removed because the guide specifies a two-handed main weapon.");
    }
    if(p.infusions){
        if(HasLocalInfusions(before)){
            report.offerInfusions=true;
            report.notes.push_back("Local infusion configuration retained. Guide totals can be adopted explicitly.");
        }else AdoptInfusions(b,*p.infusions);
    }
    if(!initial)report.notes.push_back("Omitted fields, including aquatic skills and companion choices, are retained. Local aquatic equipment is retained unless you explicitly adopt guide-wide infusion totals.");
    result=std::move(b);return true;
}
}
