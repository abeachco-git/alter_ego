#include "WeaponSkillResolution.h"
#include "EquipmentChoiceCore.h"

namespace AlterEgo::WeaponSkills {
uint32_t Slot::UniqueId() const {
    if(evidence!=Evidence::Resolved||candidates.empty())return 0;
    const auto id=candidates.front().id;
    for(const auto& candidate:candidates)if(candidate.id!=id)return 0;
    return id;
}
namespace {
constexpr uint32_t Weaver=56, Holosmith=57;
bool Spear(const std::string& type){return type=="Spear"||type=="Harpoon";}
bool AquaticOnly(const std::string& type){return type=="Speargun"||type=="Trident";}
bool TwoHanded(const std::string& type,const ProfessionWeaponData* data){
    if(data&&data->two_handed)return true;
    const auto canonical=EquipmentChoice::CanonicalWeaponType(type);
    for(const auto& entry:EquipmentChoice::PhysicalWeaponTypes)
        if(canonical==entry.name)return entry.twoHanded;
    return false;
}
const ProfessionWeaponData* Find(const Weapons& weapons,const std::string& type){
    const auto it=weapons.find(type);
    if(it!=weapons.end())return &it->second;
    const auto canonical=EquipmentChoice::CanonicalWeaponType(type);
    const auto norm=weapons.find(canonical);
    if(norm!=weapons.end())return &norm->second;
    const auto alias=weapons.find(canonical=="Longbow"?"LongBow":canonical=="Shortbow"?"ShortBow":"");
    if(alias!=weapons.end()&&(canonical=="Longbow"||canonical=="Shortbow"))return &alias->second;
    // Spear's identity and environment cannot be inferred from the API spelling.
    if(Spear(type)){
        const auto other=weapons.find(type=="Spear"?"Harpoon":"Spear");
        if(other!=weapons.end())return &other->second;
    }
    return nullptr;
}
Slot ResolveSlot(const ProfessionWeaponData* data,const Context& c,const std::string& type,int index){
    Slot result;result.evidence=Evidence::Missing;
    if(!data)return result;
    // Keep exact source qualifiers. Only an explicit requested offhand can
    // select its dual-wield group; unqualified candidates remain a fallback.
    const auto& offhand=c.offhand;
    const std::string& attunement=(c.elite&&*c.elite==Weaver&&index>=3)?c.secondaryAttunement:c.primaryAttunement;
    bool specificOffhand=false;
    for(const auto& [key,ids]:data->slot_candidates){
        const auto& [att,off,i]=key;
        if(i==index&&!offhand.empty()&&off==offhand&&!ids.empty()&&
           (attunement.empty()||att.empty()||att==attunement))specificOffhand=true;
    }
    bool hasAttuned=false;
    for(const auto& [key,ids]:data->slot_candidates){
        const auto& [att,off,i]=key;
        if(i==index&&!att.empty()&&!ids.empty()&&
           (specificOffhand?off==offhand:off.empty()))hasAttuned=true;
    }
    bool conflicting=false;
    for(const auto& [key,ids]:data->slot_candidates){
        const auto& [att,off,i]=key;
        if(i!=index||(specificOffhand?off!=offhand:!off.empty()))continue;
        if(hasAttuned&&(att.empty()||(!attunement.empty()&&att!=attunement)))continue;
        if(ids.size()>1)conflicting=true;
        for(const auto id:ids)result.candidates.push_back({id,att,off,{},std::nullopt,std::nullopt,false});
    }
    if(result.candidates.empty())return result;
    // Narrow, independently documented exceptions. These do not treat a
    // weapon's specialization of origin as an eligibility constraint.
    // Only qualify a group whose exact IDs agree with the documented pair.
    if(c.profession=="Engineer"&&type=="Sword"&&(index==1||index==2)){
        const uint32_t holo=index==1?44110u:40160u, ordinary=index==1?71121u:69565u;
        bool valid=true;
        for(const auto& x:result.candidates)
            if(x.id!=holo&&x.id!=ordinary)valid=false;
        if(valid){
            result.candidates={{holo,{},{},{},Holosmith,Environment::Terrestrial,false},
                               {ordinary,{},{},{},Holosmith,Environment::Terrestrial,true}};
            if(c.elite){
                const auto wanted=*c.elite==Holosmith?holo:ordinary;
                result.candidates.erase(std::remove_if(result.candidates.begin(),result.candidates.end(),
                    [wanted](const auto& x){return x.id!=wanted;}),result.candidates.end());
                result.evidence=Evidence::Resolved;
            }else result.evidence=Evidence::Conditional;
            return result;
        }
    }
    // For an amphibious spear, lack of NoUnderwater is not proof of aquatic
    // membership. Only positively documented identities can be selected.
    if(Spear(type)){
        if(c.profession=="Ranger"&&index==0){
            bool valid=true;
            for(const auto& x:result.candidates)if(x.id!=72922u&&x.id!=12553u)valid=false;
            if(valid){
                result.candidates={{72922,{},{},{},std::nullopt,Environment::Terrestrial,false},
                                   {12553,{},{},{},std::nullopt,Environment::Aquatic,false}};
                result.candidates.erase(std::remove_if(result.candidates.begin(),result.candidates.end(),
                    [&](const auto& x){return x.environment!=c.environment;}),result.candidates.end());
                result.evidence=Evidence::Resolved;return result;
            }
        }
        result.evidence=result.candidates.size()>1?Evidence::Ambiguous:Evidence::Missing;
        return result;
    }
    // A known split Weaver context requires the actual dual-attack identity.
    // The ordinary single-element slot is not an acceptable substitute.
    if(c.profession=="Elementalist"&&index==2&&c.elite&&*c.elite==Weaver&&
       !c.primaryAttunement.empty()&&!c.secondaryAttunement.empty()&&
       c.primaryAttunement!=c.secondaryAttunement){
        result.evidence=Evidence::Missing;return result;
    }
    if(conflicting){result.evidence=Evidence::Ambiguous;return result;}
    const auto first=result.candidates.front().id;
    const bool same=std::all_of(result.candidates.begin(),result.candidates.end(),[first](const auto& x){return x.id==first;});
    result.evidence=same?Evidence::Resolved:Evidence::Conditional;
    // A split attunement is not known when the secondary attunement is absent.
    // Retain the ordinary candidates as reference alternatives, not live skills.
    if(c.profession=="Elementalist"&&index==2&&(!c.elite||*c.elite==Weaver)&&
       (c.primaryAttunement.empty()||c.secondaryAttunement.empty()))
        result.evidence=Evidence::Missing;
    return result;
}
} // namespace
Bar Resolve(const Weapons& weapons,const Context& c){
    Bar result{};
    if(!ProfessionMetadata::Code(c.profession))return result;
    const auto* main=Find(weapons,c.mainhand);
    const auto* off=Find(weapons,c.offhand);
    const bool two=TwoHanded(c.mainhand,main)||c.environment==Environment::Aquatic;
    auto fill=[&](const ProfessionWeaponData* data,const std::string& type,int first,int end){
        if(type.empty())return;
        const bool aquatic=c.environment==Environment::Aquatic;
        if((aquatic&&!Spear(type)&&!AquaticOnly(type))||(!aquatic&&AquaticOnly(type))){
            for(int i=first;i<end;++i)result[i].evidence=Evidence::Missing;
            return;
        }
        for(int i=first;i<end;++i)result[i]=ResolveSlot(data,c,type,i);
    };
    fill(main,c.mainhand,0,two?5:3);
    if(!two)fill(off,c.offhand,3,5);
    return result;
}
} // namespace AlterEgo::WeaponSkills
