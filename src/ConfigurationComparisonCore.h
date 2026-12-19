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
// Live owns qualified selections, including explicit empty positions.
// Missing extension fields can use compatible retrieved template evidence;
// a conflicting known position blocks mixing the dependent group.
// Revenant stance skills remain tied to their independently established
// ordered context, never copied across configured legend pair identities.
struct BuildFallback {
    BuildTemplate value;
    bool aquatic=false,pets=false,legends=false;
    uint8_t aquaticApiSlots=0,aquaticLiveSlots=0,petApiSlots=0,legendSkillEnvironments=0;
    bool Any()const{return aquatic||pets||legends||legendSkillEnvironments;}
    ComparisonSource Source(const ComparisonRow& row)const{
        using S=ComparisonSource;
        if(row.group=="Aquatic skills"&&aquatic){
            const uint8_t mask=row.field=="Heal"?1u:row.field=="Elite"?16u:14u;
            // Group-only queries keep the legacy whole-group behavior.
            if(row.field.empty())return aquaticLiveSlots?S::CompatibleApiLive:S::ApiFallback;
            if(!(aquaticApiSlots&mask))return S::PartialLive;
            return aquaticLiveSlots&mask?S::CompatibleApiLive:S::ApiFallback;
        }
        if(row.group=="Ranger pets"&&pets){
            if(row.field.empty())return S::ApiFallback;
            for(size_t i=0;i<4;++i){
                const auto label=std::string(i<2?"Terrestrial ":"Aquatic ")+std::to_string(i%2+1);
                if(row.field==label)return petApiSlots&(1u<<i)?S::ApiFallback:S::PartialLive;
            }
        }
        if(row.group=="Revenant stances"&&legends)return S::ApiFallback;
        if(row.group=="Terrestrial first stance"&&(legends||(legendSkillEnvironments&1u)))return S::ApiFallback;
        if(row.group=="Aquatic first stance"&&((legends&&aquatic)||(legendSkillEnvironments&2u)))return S::ApiFallback;
        return S::PartialLive;
    }
    bool IsApi(const ComparisonRow& row)const{
        const auto source=Source(row);
        return source==ComparisonSource::ApiFallback||source==ComparisonSource::CompatibleApiLive;
    }
};
inline bool KnownSkillBar(const SkillBar& b){
    return b.heal||b.elite||b.utilities[0]||b.utilities[1]||b.utilities[2]||b.empty_slots;
}
// Return the positions filled from retrieved evidence, not a boolean
// availability flag. Known zero consumes a real position.
inline uint8_t KnownBarSlots(const SkillBar& bar){
    const uint32_t ids[]={bar.heal,bar.utilities[0],bar.utilities[1],bar.utilities[2],bar.elite};
    uint8_t mask=bar.empty_slots&31u;
    for(size_t i=0;i<5;++i)if(ids[i])mask|=static_cast<uint8_t>(1u<<i);
    return mask;
}
inline uint8_t FillCompatibleSkillBar(SkillBar& dst,const SkillBar& src){
    const auto dstKnown=KnownBarSlots(dst),srcKnown=KnownBarSlots(src);
    uint32_t* a[]={&dst.heal,&dst.utilities[0],&dst.utilities[1],&dst.utilities[2],&dst.elite};
    const uint32_t b[]={src.heal,src.utilities[0],src.utilities[1],src.utilities[2],src.elite};
    for(size_t i=0;i<5;++i)
        if((dstKnown&srcKnown&(1u<<i))&&*a[i]!=b[i])return 0;
    const auto fill=static_cast<uint8_t>(srcKnown&~dstKnown);
    for(size_t i=0;i<5;++i)if(fill&(1u<<i)){
        *a[i]=b[i];
        if(!b[i])dst.empty_slots|=static_cast<uint8_t>(1u<<i);
    }
    return fill;
}
inline uint8_t FillCompatiblePets(BuildTemplate& dst,const BuildTemplate& src){
    if(!src.pets_known)return 0;
    uint32_t* a[]={&dst.pets.terrestrial[0],&dst.pets.terrestrial[1],&dst.pets.aquatic[0],&dst.pets.aquatic[1]};
    const uint32_t b[]={src.pets.terrestrial[0],src.pets.terrestrial[1],src.pets.aquatic[0],src.pets.aquatic[1]};
    uint8_t fill=0;
    for(size_t i=0;i<4;++i){
        const auto bit=static_cast<uint8_t>(1u<<i);
        const bool ak=dst.pets_known&&(*a[i]||(dst.pets_empty_slots&bit));
        const bool bk=b[i]||(src.pets_empty_slots&bit);
        if(ak&&bk&&*a[i]!=b[i])return 0;
        if(!ak&&bk)fill|=bit;
    }
    for(size_t i=0;i<4;++i)if(fill&(1u<<i)){
        *a[i]=b[i];
        if(!b[i])dst.pets_empty_slots|=static_cast<uint8_t>(1u<<i);
    }
    if(fill)dst.pets_known=true;
    return fill;
}
inline uint8_t KnownCompanionPositions(const BuildTemplate& b,bool legend){
    if(legend?!b.legends_known:!b.pets_known)return 0;
    uint8_t mask=legend?b.legends_empty_slots:b.pets_empty_slots;
    for(size_t i=0;i<4;++i){
        const bool positive=legend?!(i<2?b.legends.terrestrial[i]:b.legends.aquatic[i-2]).empty():
            (i<2?b.pets.terrestrial[i]:b.pets.aquatic[i-2])!=0;
        if(positive)mask|=static_cast<uint8_t>(1u<<i);
    }
    return mask&15u;
}
inline bool CompleteSpecializations(const BuildTemplate& build){
    for(const auto& line:build.specializations){
        if(line.explicitly_empty)continue;
        if(!line.spec_id)return false;
        for(size_t i=0;i<3;++i)if(line.traits[i]<=0&&!(line.empty_traits&(1u<<i)))return false;
    }
    return true;
}
// Associated API skill bars may be attached only to the complete, same
// unordered pair in the same environment and an independently matching
// elite specialization. The presentation copy uses API order solely to
// preserve the API bar's first-stance association, not to infer activation.
inline bool FillCompatibleLegendSkills(BuildTemplate& dst,const BuildTemplate& src,unsigned env,uint32_t protection){
    const auto bits=static_cast<uint8_t>(3u<<(env*2));
    const auto& a=env?dst.aquatic_skills:dst.terrestrial_skills;
    const auto& b=env?src.aquatic_skills:src.terrestrial_skills;
    if((protection&(1u<<(27+env)))||!(dst.configured_legend_pairs&(1u<<env))||
       (KnownCompanionPositions(dst,true)&bits)!=bits||(KnownCompanionPositions(src,true)&bits)!=bits||
       KnownSkillBar(a)||!KnownSkillBar(b))return false;
    const auto& spec=dst.specializations[2];const auto& old=src.specializations[2];
    if(!((spec.spec_id&&spec.spec_id==old.spec_id)||(spec.explicitly_empty&&old.explicitly_empty)))return false;
    auto& pair=env?dst.legends.aquatic:dst.legends.terrestrial;
    const auto& other=env?src.legends.aquatic:src.legends.terrestrial;
    if(!std::is_permutation(std::begin(pair),std::end(pair),std::begin(other),std::end(other)))return false;
    if(pair[0]!=other[0]){
        std::swap(pair[0],pair[1]);
        std::swap(dst.configured_legend_codes[env*2],dst.configured_legend_codes[env*2+1]);
        const auto bit0=static_cast<uint8_t>(1u<<(env*2)),bit1=static_cast<uint8_t>(bit0<<1);
        const auto empty=dst.legends_empty_slots;
        dst.legends_empty_slots=static_cast<uint8_t>((empty&~bits)|((empty&bit0)<<1)|((empty&bit1)>>1));
    }
    (env?dst.aquatic_skills:dst.terrestrial_skills)=b;
    return true;
}
inline BuildFallback Build(const Character& owner,const BuildTemplate& current,bool selectionConflict,uint32_t protection=0){
    BuildFallback out;out.value=current;
    if(selectionConflict||owner.scope_stamps[CharacterScopes::Index(CharacterScopes::Builds)]<=0||
       current.tab<=0||current.profession!=owner.profession)return out;
    const BuildTemplate* api=nullptr;
    for(const auto& b:owner.build_tabs)if(b.tab==current.tab){
        if(api)return out;
        api=&b;
    }
    if(!api||api->profession!=current.profession)return out;
    // Unsupported dependent groups still require compatible template
    // context. Never copy an old specialization, trait or supported skill
    // to manufacture that compatibility.
    for(int i=0;i<3;++i){
        const auto& dst=current.specializations[i];const auto& src=api->specializations[i];
        const unsigned base=1+4*i;
        if(((protection>>base)&15u)||(dst.spec_id&&dst.spec_id!=src.spec_id)||
           (dst.explicitly_empty&&src.spec_id)||(!dst.spec_id&&!dst.explicitly_empty&&(dst.empty_traits||std::any_of(std::begin(dst.traits),std::end(dst.traits),[](int id){return id>0;}))))return out;
        if(dst.spec_id&&dst.spec_id==src.spec_id)for(unsigned j=0;j<3;++j){
            const auto bit=1u<<j;
            const bool dstKnown=dst.traits[j]>0||(dst.traits[j]==0&&(dst.empty_traits&bit));
            const bool srcKnown=src.traits[j]>0||(src.traits[j]==0&&(src.empty_traits&bit));
            if(dstKnown&&srcKnown&&dst.traits[j]!=src.traits[j])return out;
        }
    }
    if(current.profession=="Revenant"){
        // Contextual stance palettes are not implemented by the current
        // Live build projector. Borrow the unsupported whole group only.
        if(!(protection>>13)&&!out.value.legends_known&&api->legends_known&&
           !KnownSkillBar(out.value.terrestrial_skills)){
            out.value.terrestrial_skills=api->terrestrial_skills;
            out.value.legends=api->legends;out.value.legends_known=true;
            out.value.legends_empty_slots=api->legends_empty_slots;out.legends=true;
        }else{
            for(unsigned env=0;env<2;++env)
                if(FillCompatibleLegendSkills(out.value,*api,env,protection))
                    out.legendSkillEnvironments|=static_cast<uint8_t>(1u<<env);
        }
    }else if(current.profession=="Ranger"&&!(protection&(15u<<23))){
        out.petApiSlots=FillCompatiblePets(out.value,*api);
        out.pets=out.petApiSlots!=0;
    }
    if(!(protection&(31u<<18))&&(current.profession!="Revenant"||out.legends)){
        out.aquaticLiveSlots=KnownBarSlots(out.value.aquatic_skills);
        out.aquaticApiSlots=FillCompatibleSkillBar(out.value.aquatic_skills,api->aquatic_skills);
        out.aquatic=out.aquaticApiSlots!=0;
    }
    return out;
}

// Core build coverage is independent from supplemental weapon skills,
// active stance order, pet roster and appearance. Optional aquatic
// requirements are evaluated separately; an unknown required row never
// becomes a verified comparison simply because the core body is complete.
inline bool CompleteLiveBuild(const BuildTemplate& build,const SavedBuild& saved,uint8_t savedCompanionMask){
    if(!CompleteSpecializations(build))return false;
    for(const auto& line:saved.specializations)
        if(!line.spec_id&&!line.explicitly_empty)return false;
    const bool legend=build.profession=="Revenant",pet=build.profession=="Ranger";
    if(!legend&&KnownBarSlots(build.terrestrial_skills)!=31u)return false;
    if(KnownSkillBar(saved.aquatic_skills)&&KnownBarSlots(build.aquatic_skills)!=31u)return false;
    if(legend||pet){
        const auto known=KnownCompanionPositions(build,legend);
        if((known&3u)!=3u)return false;
        if((savedCompanionMask&12u)&&(known&12u)!=12u)return false;
    }
    return true;
}
inline bool CompleteLiveEquipment(const Character& body,int tab,const SavedBuild* saved=nullptr){
    if(body.active_equipment_tab!=tab||tab<=0)return false;
    for(uint32_t slot=1;slot<=GWL_EQUIP_RELIC;++slot){
        const auto key=Live::Configuration::EquipmentSlot(slot);
        if(!key)return false;
        const bool aquatic=IsAquaticComparisonSlot(key);
        if(aquatic&&saved&&!std::any_of(saved->gear.begin(),saved->gear.end(),[](const auto& entry){
            return IsAquaticComparisonSlot(entry.first)&&GearEdit::HasComparisonGearRequirement(entry.second);
        }))continue;
        const auto resolved=ResolveExactEquipmentRow(body.equipment,key,tab,true);
        if(resolved.ambiguous||!resolved.item||(!resolved.item->id&&!resolved.item->explicitly_empty))return false;
        if(!saved||!resolved.item->id)continue;
        if(std::string(key)=="Relic"&&(saved->relic_id||!saved->relic_name.empty()))continue;
        const auto found=saved->gear.find(key);
        if(found==saved->gear.end()||!GearEdit::HasComparisonGearRequirement(found->second))return false;
    }
    return true;
}

// The pet panel consumes the same template arbitration as Characters and
// Compare. Membership is a current selection, not permanent roster evidence.
struct PetMembershipProjection {
    std::vector<BuildTemplate> tabs;
    std::map<int,uint8_t> livePositions;
    bool Live(int tab,size_t position)const{
        const auto it=livePositions.find(tab);
        return it!=livePositions.end()&&position<4&&(it->second&(1u<<position));
    }
};
template<class Current,class SelectionConflict,class BodyConflict>
PetMembershipProjection PetMembership(const Character& owner,bool identityVerified,bool retrievedVerified,
    int activeTab,int inspectedTab,Current current,SelectionConflict selectionConflict,BodyConflict bodyConflict){
    PetMembershipProjection out;
    if(!identityVerified||owner.profession!="Ranger")return out;
    std::set<int> tabs;
    if(retrievedVerified)for(const auto& tab:owner.build_tabs)
        if(tab.tab>0&&tab.profession==owner.profession)tabs.insert(tab.tab);
    if(activeTab>0)tabs.insert(activeTab);
    if(inspectedTab>0)tabs.insert(inspectedTab);
    for(int tab=1;tab<=static_cast<int>(GWL_MAX_TEMPLATES);++tab)
        if(current(tab))tabs.insert(tab);
    for(int tab:tabs){
        if(const auto* live=current(tab);live&&live->tab==tab&&live->profession==owner.profession){
            const auto selected=retrievedVerified?Build(owner,*live,selectionConflict(tab),bodyConflict(tab)).value:*live;
            if(!selected.pets_known)continue;
            out.tabs.push_back(selected);
            if(live->pets_known){
                const uint32_t ids[]={live->pets.terrestrial[0],live->pets.terrestrial[1],live->pets.aquatic[0],live->pets.aquatic[1]};
                uint8_t mask=0;for(size_t i=0;i<4;++i)
                    if(ids[i])mask|=static_cast<uint8_t>(1u<<i);
                if(mask)out.livePositions.emplace(tab,mask);
            }
            continue;
        }
        if(!retrievedVerified||selectionConflict(tab)||bodyConflict(tab))continue;
        const BuildTemplate* source=nullptr;
        bool duplicate=false;
        for(const auto& b:owner.build_tabs)if(b.tab==tab&&b.profession==owner.profession){
            if(source){duplicate=true;break;}source=&b;
        }
        if(source&&!duplicate&&source->pets_known)out.tabs.push_back(*source);
    }
    return out;
}

// One authoritative equipment body per selected template. An admitted
// Live body is not supplemented with older item identities, stats, skins,
// upgrades or infusions. Explicit empty positions remain empty, while
// truly unreported positions stay unreported. No Live body means the
// caller uses the retrieved body, except an unmatched selection marker.
struct EquipmentProjection {
    Character value;
    bool missingBody=false;
};
inline std::optional<EquipmentProjection> Equipment(const Character& owner,const Character* current,int tab,bool missingSelected){
    if(current)return EquipmentProjection{*current,false};
    if(!missingSelected)return {};
    EquipmentProjection out;out.missingBody=true;
    out.value.profession=owner.profession;out.value.active_equipment_tab=tab;
    return out;
}
}
