#include "WeaponSkillResolution.h"
#include "EquipmentChoiceCore.h"

namespace AlterEgo::WeaponSkills {
bool RequiresReferenceEquivalence(uint32_t id){return id==9087||id==15834;}
uint32_t Slot::UniqueId() const {
    if(evidence!=Evidence::Resolved||candidates.empty())return 0;
    const auto id=candidates.front().id;
    for(const auto& candidate:candidates)if(candidate.id!=id)return 0;
    return id;
}
namespace {
constexpr uint32_t Weaver=56,Holosmith=57,Virtuoso=66,Untamed=72,Troubadour=73;
bool Spear(const std::string& t){return t=="Spear"||t=="Harpoon";}
bool AquaticOnly(const std::string& t){return t=="Speargun"||t=="Trident";}
std::string Canonical(const std::string& t){return Spear(t)?"Spear":EquipmentChoice::CanonicalWeaponType(t);}
bool TwoHanded(const std::string& t,const Weapons& weapons){
    for(const auto& [name,data]:weapons)if(Canonical(name)==Canonical(t)&&data.two_handed)return true;
    for(const auto& e:EquipmentChoice::PhysicalWeaponTypes)if(Canonical(t)==Canonical(e.name))return e.twoHanded;
    return false;
}
WeaponSlotCandidates Groups(const Weapons& weapons,const std::string& t){
    WeaponSlotCandidates out;
    if(t.empty())return out;
    for(const auto& [name,data]:weapons)if(Canonical(name)==Canonical(t))
        for(const auto& [key,ids]:data.slot_candidates)out[key].insert(ids.begin(),ids.end());
    return out;
}
using Ids=std::set<uint32_t>;
Ids IdSet(const Slot& s){Ids ids;for(const auto& x:s.candidates)ids.insert(x.id);return ids;}
Candidate Make(uint32_t id,const std::string& att={},const std::string& off={}){
    Candidate x;x.id=id;x.attunement=att;x.offhand=off;return x;
}
bool Verified(const Definitions& defs,uint32_t id,const Context& c,const std::string& type,int index){
    const auto i=defs.find(id);if(i==defs.end())return false;
    const auto& d=i->second;
    return d.verifiedAt>0&&d.type=="Weapon"&&Canonical(d.weapon)==Canonical(type)&&
        d.slot=="Weapon_"+std::to_string(index+1)&&
        std::find(d.professions.begin(),d.professions.end(),c.profession)!=d.professions.end();
}
void Select(Slot& s,uint32_t id){
    s.candidates.erase(std::remove_if(s.candidates.begin(),s.candidates.end(),[id](const auto& x){return x.id!=id;}),s.candidates.end());
    s.evidence=s.candidates.empty()?Evidence::Missing:Evidence::Resolved;
}
void Classify(Slot& s){
    if(s.candidates.empty()){s.evidence=Evidence::Missing;return;}
    if(IdSet(s).size()==1){s.evidence=Evidence::Resolved;return;}
    std::map<std::tuple<std::string,std::string,std::string>,Ids> groups;
    for(const auto& x:s.candidates)groups[{x.attunement,x.offhand,x.secondaryAttunement}].insert(x.id);
    s.evidence=Evidence::Conditional;
    for(const auto& [key,ids]:groups)if(ids.size()>1){s.evidence=Evidence::Ambiguous;break;}
}
// Compact verified relationships, not skill definitions or weapon eligibility.
// Evidence: scan #81 and Wiki individual skill pages / Weaver dual-attack table.
struct ElitePair {const char* profession;const char* weapon;int index;uint32_t variant,ordinary;std::set<uint32_t> elites;};
const std::array<ElitePair,7>& ElitePairs(){
    static const std::array<ElitePair,7> pairs={{
        {"Engineer","Sword",0,43476,70514,{Holosmith}},{"Engineer","Sword",1,44110,71121,{Holosmith}},
        {"Engineer","Sword",2,40160,69565,{Holosmith}},
        {"Mesmer","Axe",1,69344,45243,{Virtuoso,Troubadour}},{"Mesmer","Axe",2,69385,43761,{Virtuoso,Troubadour}},
        {"Mesmer","Dagger",1,62560,69311,{Virtuoso,Troubadour}},{"Mesmer","Sword",2,62568,10173,{Virtuoso,Troubadour}}
    }};return pairs;
}
const std::map<std::string,std::array<uint32_t,6>>& Duals(){
    // FW, FA, FE, WA, WE, AE. Each pair is symmetric.
    static const std::map<std::string,std::array<uint32_t,6>> ids={
        {"Dagger",{42330,44652,42379,46140,46018,40963}},
        {"Hammer",{69184,69341,69164,69211,69413,69246}},
        {"Pistol",{71863,71898,71993,71960,72062,72023}},
        {"Scepter",{42181,43576,42954,45742,46014,40794}},
        {"Spear",{72916,73104,72914,73052,73062,72906}},
        {"Staff",{40332,41125,43762,41184,44550,42321}},
        {"Sword",{42271,43074,46447,42867,40170,46295}},
        {"Trident",{40378,41712,46185,46360,41001,39981}}
    };return ids;
}
constexpr const char* elements[]={"Fire","Water","Air","Earth"};
constexpr int pairs[][2]={{0,1},{0,2},{0,3},{1,2},{1,3},{2,3}};
struct HammerPair{uint32_t ordinary,untamed,unleashed;};
constexpr HammerPair hammer[]={{0,0,0},{69167,63366,63335},{69262,63075,63197},{69340,63073,63131},{69212,63330,63208}};
void Elemental(Slot& s,const Context& c,const std::string& type,int index){
    const bool knownWeaver=c.elite&&*c.elite==Weaver;
    const bool possibleWeaver=!c.elite||knownWeaver;
    const auto dual=Duals().find(Canonical(type));
    const bool dualSlot=index==2&&dual!=Duals().end();
    const auto raw=s.candidates;
    s.candidates.clear();
    // Slots 4/5 depend on the secondary attunement only for Weaver.
    const bool secondary=index>=3&&knownWeaver;
    const auto& att=secondary?c.secondaryAttunement:c.primaryAttunement;
    const bool split=knownWeaver&&!c.primaryAttunement.empty()&&!c.secondaryAttunement.empty()&&c.primaryAttunement!=c.secondaryAttunement;
    for(auto x:raw){
        bool isDual=false;
        if(dualSlot)for(int n=0;n<6;++n)if(x.id==dual->second[n])isDual=true;
        if(isDual)continue;
        if(dualSlot&&split)continue;
        if(!att.empty()&&!x.attunement.empty()&&x.attunement!=att){
            if(!(index>=3&&!c.elite&&(c.secondaryAttunement.empty()||x.attunement==c.secondaryAttunement)))continue;
        }
        if(dualSlot&&possibleWeaver&&(c.primaryAttunement.empty()||c.secondaryAttunement.empty()||c.primaryAttunement!=c.secondaryAttunement))
            x.secondaryAttunement=x.attunement;
        s.candidates.push_back(std::move(x));
    }
    if(dualSlot&&possibleWeaver){
        const auto rawIds=[&]{Ids ids;for(const auto& x:raw)ids.insert(x.id);return ids;}();
        for(int n=0;n<6;++n){
            const uint32_t id=dual->second[n];if(!rawIds.count(id))continue;
            for(int direction=0;direction<2;++direction){
                const std::string first=elements[pairs[n][direction]],second=elements[pairs[n][1-direction]];
                if(!c.primaryAttunement.empty()&&c.primaryAttunement!=first)continue;
                if(!c.secondaryAttunement.empty()&&c.secondaryAttunement!=second)continue;
                auto x=Make(id,first);x.secondaryAttunement=second;x.elites={Weaver};s.candidates.push_back(std::move(x));
            }
        }
    }
    Classify(s);
    if(dualSlot&&knownWeaver&&(c.primaryAttunement.empty()||c.secondaryAttunement.empty())&&s.evidence==Evidence::Resolved)s.evidence=Evidence::Conditional;
    if(dualSlot&&split&&s.candidates.empty()){s.candidates=raw;s.evidence=Evidence::Missing;}
    if(dualSlot&&possibleWeaver&&!c.elite&&s.evidence==Evidence::Ambiguous){
        // Only positively qualified dual pairs are alternatives, not arbitrary collisions.
        std::map<std::string,Ids> ordinary;
        for(const auto& x:s.candidates)if(x.elites.empty())ordinary[x.attunement].insert(x.id);
        bool collision=false;for(const auto& [a,ids]:ordinary)if(ids.size()>1)collision=true;
        if(!collision)s.evidence=Evidence::Conditional;
    }
}
Slot ResolveSlot(const WeaponSlotCandidates& groups,const Context& c,const std::string& type,int index,const Definitions& defs){
    Slot s;s.evidence=Evidence::Missing;
    for(const auto& [key,ids]:groups){
        const auto& [att,off,i]=key;if(i!=index)continue;
        for(auto id:ids)s.candidates.push_back(Make(id,att,off));
    }
    if(s.candidates.empty())return s;
    // NoUnderwater is not a universal underwater-only indicator. The special
    // shared Spear source family has distinct land/water weapon bars.
    if(Spear(type)){
        bool complete=true;
        for(auto& x:s.candidates){
            if(!Verified(defs,x.id,c,type,index)||!defs.at(x.id).noUnderwater.has_value()){complete=false;continue;}
            x.environment=*defs.at(x.id).noUnderwater?Environment::Terrestrial:Environment::Aquatic;
        }
        if(!complete)return s;
        s.candidates.erase(std::remove_if(s.candidates.begin(),s.candidates.end(),[&](const auto& x){return x.environment!=c.environment;}),s.candidates.end());
        if(s.candidates.empty())return s;
    }
    if(c.profession=="Thief"&&index==2&&std::any_of(s.candidates.begin(),s.candidates.end(),[](const auto& x){return !x.offhand.empty();})){
        if(c.offhandKnown||!c.offhand.empty()){
            const std::string wanted=c.offhand.empty()?"Nothing":Canonical(c.offhand);
            const bool exact=std::any_of(s.candidates.begin(),s.candidates.end(),[&](const auto& x){return Canonical(x.offhand)==wanted;});
            s.candidates.erase(std::remove_if(s.candidates.begin(),s.candidates.end(),[&](const auto& x){
                return exact?Canonical(x.offhand)!=wanted:!(wanted=="Nothing"&&x.offhand.empty());
            }),s.candidates.end());
        }
        Classify(s);return s;
    }
    if(c.profession=="Elementalist"){
        Elemental(s,c,type,index);return s;
    }
    for(const auto& rule:ElitePairs()){
        if(c.profession!=rule.profession||Canonical(type)!=rule.weapon||index!=rule.index)continue;
        const auto ids=IdSet(s);
        if(std::any_of(ids.begin(),ids.end(),[&](auto id){return id!=rule.variant&&id!=rule.ordinary;})){s.evidence=Evidence::Ambiguous;return s;}
        for(auto& x:s.candidates){x.elites=rule.elites;x.excludesElites=x.id==rule.ordinary;}
        if(c.elite)Select(s,rule.elites.count(*c.elite)?rule.variant:rule.ordinary);
        else s.evidence=ids.size()==2?Evidence::Conditional:Evidence::Missing;
        return s;
    }
    if(c.profession=="Guardian"&&Canonical(type)=="Shield"&&index==3&&IdSet(s)==Ids{9087,15834}){
        // Wiki documents 9087 as the ordinary reference; the second source
        // ID is retained. Require both positively matching definitions.
        if(!Verified(defs,9087,c,type,index)||!Verified(defs,15834,c,type,index))return s;
        const auto& a=defs.at(9087);const auto& b=defs.at(15834);
        if(!a.presentationSignature||!b.presentationSignature)return s;
        if(a.name!="Shield of Judgment"||a.name!=b.name||a.icon.empty()||a.icon!=b.icon||
           a.noUnderwater!=b.noUnderwater||a.specialization!=b.specialization||
           *a.presentationSignature!=*b.presentationSignature){
            s.evidence=Evidence::Ambiguous;return s;
        }
        Select(s,9087);s.candidates.front().sourceAliases.insert(15834);return s;
    }
    if(c.profession=="Revenant"&&Canonical(type)=="Sword"&&index==3&&IdSet(s)==Ids{28472,28571}){
        // Duelist's Preparation was replaced in 2017; retained API source alias.
        Select(s,28472);s.candidates.front().sourceAliases.insert(28571);return s;
    }
    if(c.profession=="Ranger"&&Canonical(type)=="Hammer"&&index>0){
        const auto& p=hammer[index];
        if(IdSet(s)==Ids{p.ordinary}){
            bool complete=true;
            for(auto id:{p.ordinary,p.untamed,p.unleashed})if(!Verified(defs,id,c,type,index))complete=false;
            if(!complete)return s;
            if(defs.at(p.ordinary).flip!=p.unleashed||defs.at(p.untamed).flip!=p.unleashed){s.evidence=Evidence::Ambiguous;return s;}
            s.candidates.clear();
            for(auto id:{p.ordinary,p.untamed,p.unleashed}){
                auto x=Make(id);x.hammerUnleashed=id==p.unleashed;
                if(id!=p.unleashed){x.elites={Untamed};x.excludesElites=id==p.ordinary;}
                if(c.elite&&id!=p.unleashed&&((*c.elite==Untamed)!=(id==p.untamed)))continue;
                if(c.hammerUnleashed[index]&&*c.hammerUnleashed[index]!=(id==p.unleashed))continue;
                s.candidates.push_back(std::move(x));
            }
            s.evidence=IdSet(s).size()==1?Evidence::Resolved:Evidence::Conditional;return s;
        }
    }
    Classify(s);return s;
}
} // namespace
std::vector<uint32_t> ReferenceIds(const Weapons& weapons,const Context& c){
    Ids ids;
    for(const auto& t:{c.mainhand,c.offhand}){
        const auto groups=Groups(weapons,t);
        for(const auto& [key,group]:groups)ids.insert(group.begin(),group.end());
        if(c.profession=="Ranger"&&Canonical(t)=="Hammer")
            for(int i=1;i<5;++i)if(ids.count(hammer[i].ordinary)){ids.insert(hammer[i].untamed);ids.insert(hammer[i].unleashed);}
    }
    return {ids.begin(),ids.end()};
}
Bar Resolve(const Weapons& weapons,const Context& c,const Definitions& defs){
    Bar result{};
    if(!ProfessionMetadata::Code(c.profession))return result;
    const bool two=TwoHanded(c.mainhand,weapons)||c.environment==Environment::Aquatic;
    auto fill=[&](const std::string& type,int first,int end){
        if(type.empty())return;
        const bool aquatic=c.environment==Environment::Aquatic;
        if((aquatic&&!Spear(type)&&!AquaticOnly(type))||(!aquatic&&AquaticOnly(type))){
            for(int i=first;i<end;++i)result[i].evidence=Evidence::Inapplicable;
            return;
        }
        const auto groups=Groups(weapons,type);
        for(int i=first;i<end;++i){
            result[i]=ResolveSlot(groups,c,type,i,defs);
            for(auto& x:result[i].candidates)if(const auto it=defs.find(x.id);it!=defs.end()&&it->second.verifiedAt>0)x.reference=it->second;
        }
    };
    fill(c.mainhand,0,two?5:3);
    if(!two)fill(c.offhand,3,5);
    return result;
}
} // namespace AlterEgo::WeaponSkills
