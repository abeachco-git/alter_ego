#include "WeaponSkillResolution.h"
#include "EquipmentChoiceCore.h"

namespace AlterEgo::WeaponSkills {
namespace {
enum class Env { Land, Water, Both };
enum class EliteMatch { Any, Exact, Except };
struct Rule {
    uint32_t id;
    const char* profession;
    const char* weapon;
    Env env;
    int index;
    EliteMatch match;
    uint32_t elite;
    ConditionalKind kind;
    // For explicit mechanics and elite variants only. Ordinary Weaponmaster
    // skill origin tags are deliberately not eligibility restrictions.
    std::optional<uint32_t> definitionElite;
    uint32_t trait=0;
    bool requiresTrait=false;
    bool unqualifiedConflict=false;
};
constexpr Rule R(uint32_t id,const char* p,const char* w,Env env,int i,EliteMatch match,uint32_t elite,ConditionalKind k){
    return {id,p,w,env,i,match,elite,k,match==EliteMatch::Exact?std::optional<uint32_t>(elite):std::nullopt,0,false,false};
}
constexpr Rule S(uint32_t id,Env env,int i,uint32_t elite,uint32_t definitionElite,uint32_t trait,bool requiresTrait,bool conflict=false){
    return {id,"Necromancer","",env,i,EliteMatch::Exact,elite,ConditionalKind::Shroud,definitionElite,trait,requiresTrait,conflict};
}
using E=Env;using M=EliteMatch;using K=ConditionalKind;
constexpr auto Land=E::Land,Water=E::Water,Both=E::Both;
constexpr auto Any=M::Any,Exact=M::Exact,Except=M::Except;
constexpr auto StealthAttack=K::StealthAttack,MirageAmbush=K::MirageAmbush,UnleashedAmbush=K::UnleashedAmbush;
// Exact supplementary identity relationships from seed #81, qualified by the
// individual weapon/conditional skill lists. No copied skill definitions.
constexpr Rule rules[]={
    R(13005, "Thief", "Dagger", Land, 0, Except, 58, StealthAttack),
    R(50481, "Thief", "Dagger", Land, 0, Exact, 58, StealthAttack),
    R(13114, "Thief", "Sword", Land, 0, Except, 58, StealthAttack),
    R(50484, "Thief", "Sword", Land, 0, Exact, 58, StealthAttack),
    R(13115, "Thief", "Pistol", Land, 0, Except, 58, StealthAttack),
    R(50466, "Thief", "Pistol", Land, 0, Exact, 58, StealthAttack),
    R(13125, "Thief", "Spear", Water, 0, Except, 58, StealthAttack),
    R(50417, "Thief", "Spear", Water, 0, Exact, 58, StealthAttack),
    R(13126, "Thief", "Speargun", Water, 0, Except, 58, StealthAttack),
    R(50449, "Thief", "Speargun", Water, 0, Exact, 58, StealthAttack),
    R(13129, "Thief", "Shortbow", Land, 0, Except, 58, StealthAttack),
    R(50451, "Thief", "Shortbow", Land, 0, Exact, 58, StealthAttack),
    R(30210, "Thief", "Staff", Land, 0, Except, 58, StealthAttack),
    R(69250, "Thief", "Staff", Land, 0, Exact, 58, StealthAttack),
    R(63314, "Thief", "Scepter", Land, 0, Except, 58, StealthAttack),
    R(69173, "Thief", "Scepter", Land, 0, Exact, 58, StealthAttack),
    R(69316, "Thief", "Rifle", Land, 0, Except, 58, StealthAttack),
    R(44087, "Thief", "Rifle", Land, 0, Exact, 58, StealthAttack),
    R(72034, "Thief", "Axe", Land, 0, Except, 58, StealthAttack),
    R(71835, "Thief", "Axe", Land, 0, Exact, 58, StealthAttack),
    R(73005, "Thief", "Spear", Land, 0, Except, 58, StealthAttack),
    R(72924, "Thief", "Spear", Land, 0, Exact, 58, StealthAttack),
    R(73030, "Ranger", "Spear", Land, 1, Any, 0, StealthAttack),
    R(72913, "Ranger", "Spear", Land, 2, Any, 0, StealthAttack),
    R(73150, "Ranger", "Spear", Land, 3, Any, 0, StealthAttack),
    R(72993, "Ranger", "Spear", Land, 4, Any, 0, StealthAttack),
    R(39959, "Mesmer", "Trident", Water, 0, Exact, 59, MirageAmbush),
    R(40184, "Mesmer", "Staff", Land, 0, Exact, 59, MirageAmbush),
    R(42304, "Mesmer", "Scepter", Land, 0, Exact, 59, MirageAmbush),
    R(44241, "Mesmer", "Greatsword", Land, 0, Exact, 59, MirageAmbush),
    R(44321, "Mesmer", "Axe", Land, 0, Exact, 59, MirageAmbush),
    R(44864, "Mesmer", "Spear", Water, 0, Exact, 59, MirageAmbush),
    R(45230, "Mesmer", "Sword", Land, 0, Exact, 59, MirageAmbush),
    R(69389, "Mesmer", "Dagger", Land, 0, Exact, 59, MirageAmbush),
    R(71800, "Mesmer", "Rifle", Land, 0, Exact, 59, MirageAmbush),
    R(73067, "Mesmer", "Spear", Land, 0, Exact, 59, MirageAmbush),
    R(63065, "Ranger", "Spear", Water, 0, Exact, 72, UnleashedAmbush),
    R(63129, "Ranger", "Axe", Land, 0, Exact, 72, UnleashedAmbush),
    R(63225, "Ranger", "Longbow", Land, 0, Exact, 72, UnleashedAmbush),
    R(63301, "Ranger", "Speargun", Water, 0, Exact, 72, UnleashedAmbush),
    R(63326, "Ranger", "Shortbow", Land, 0, Exact, 72, UnleashedAmbush),
    R(63336, "Ranger", "Sword", Land, 0, Exact, 72, UnleashedAmbush),
    R(63350, "Ranger", "Greatsword", Land, 0, Exact, 72, UnleashedAmbush),
    R(63438, "Ranger", "Hammer", Land, 0, Exact, 72, UnleashedAmbush),
    R(69175, "Ranger", "Staff", Land, 0, Exact, 72, UnleashedAmbush),
    R(69223, "Ranger", "Dagger", Land, 0, Exact, 72, UnleashedAmbush),
    R(72079, "Ranger", "Mace", Land, 0, Exact, 72, UnleashedAmbush),
    R(72932, "Ranger", "Spear", Land, 0, Exact, 72, UnleashedAmbush),
    S(10554, Land, 0, 0, 0, 905, false),
    S(10604, Land, 1, 0, 0, 0, false),
    S(10588, Land, 2, 0, 0, 0, false),
    S(10594, Land, 3, 0, 0, 0, false),
    S(19504, Land, 4, 0, 0, 0, false),
    S(10690, Water, 0, 0, 0, 905, false),
    S(10644, Water, 1, 0, 0, 0, false),
    S(10645, Water, 2, 0, 0, 0, false),
    S(10643, Water, 3, 0, 0, 0, false),
    S(19504, Water, 4, 0, 0, 0, false),
    S(29442, Both, 0, 34, 34, 0, false),
    S(30825, Both, 1, 34, 34, 0, false),
    S(29958, Both, 2, 34, 34, 0, false),
    S(30504, Both, 3, 34, 34, 0, false),
    S(30557, Both, 4, 34, 34, 0, false),
    S(62611, Land, 0, 64, 64, 0, false),
    S(62621, Land, 1, 64, 64, 0, false),
    S(62672, Land, 2, 64, 64, 0, false),
    S(62539, Land, 3, 64, 64, 0, false),
    S(62563, Land, 4, 64, 64, 0, false),
    S(62611, Water, 0, 64, 64, 0, false),
    S(62621, Water, 1, 64, 64, 0, false),
    S(62672, Water, 2, 64, 64, 0, false),
    // The documented intended underwater skill exists in the API, but
    // the Wiki records a live bug replacing it with Gathering Plague.
    S(10643, Water, 3, 64, 0, 0, false, true),
    S(63448, Water, 3, 64, 64, 0, false, true),
    S(62563, Water, 4, 64, 64, 0, false),
    S(77061, Land, 0, 76, 76, 0, false),
    S(76864, Land, 1, 76, 76, 0, false),
    S(76961, Land, 2, 76, 76, 0, false),
    S(76684, Land, 3, 76, 76, 0, false),
    S(76607, Land, 4, 76, 76, 0, false),
    S(77061, Water, 0, 76, 76, 0, false),
    S(76864, Water, 1, 76, 76, 0, false),
    S(76741, Water, 2, 76, 76, 0, false),
    S(76684, Water, 3, 76, 76, 0, false),
    S(77191, Water, 4, 76, 76, 0, false),
    S(18504, Land, 0, 0, 0, 905, true),
    S(24287, Water, 0, 0, 0, 905, true),
};
std::string Canonical(const std::string& name){
    return name=="Harpoon"?"Spear":EquipmentChoice::CanonicalWeaponType(name);
}
bool Relevant(const Rule& r,const Context& c){
    if(c.profession!=r.profession)return false;
    if(*r.weapon&&Canonical(c.mainhand)!=r.weapon)return false;
    if((r.env==Env::Land&&c.environment!=Environment::Terrestrial)||(r.env==Env::Water&&c.environment!=Environment::Aquatic))return false;
    return !c.elite||r.match==EliteMatch::Any||((r.match==EliteMatch::Exact)==(*c.elite==r.elite));
}
std::optional<bool> Active(ConditionalKind k,const ConditionalState& s){
    switch(k){
    case K::StealthAttack:return s.stealthAttack;
    case K::MirageAmbush:return s.mirageAmbush;
    case K::UnleashedAmbush:return s.unleashedAmbush;
    case K::Shroud:return s.shroud;
    }
    return {};
}
bool HasProfession(const Definition& d,const Context& c){
    return std::find(d.professions.begin(),d.professions.end(),c.profession)!=d.professions.end();
}
bool Verified(const Rule& r,const Context& c,const Definition& d){
    if(d.verifiedAt<=0||!HasProfession(d,c)||!d.noUnderwater)return false;
    if(c.environment==Environment::Aquatic&&*d.noUnderwater)return false;
    if(r.definitionElite&&d.specialization!=*r.definitionElite)return false;
    if(r.kind==K::Shroud){
        // ArenaNet labels the first four shroud positions Downed_1..4.
        return d.type=="Profession"&&d.slot==(r.index==4?"Weapon_5":"Downed_"+std::to_string(r.index+1));
    }
    return d.type=="Weapon"&&Canonical(d.weapon)==r.weapon&&d.slot=="Weapon_"+std::to_string(r.index+1)&&
        // These qualified ordinary conditional identities are exclusive to
        // their stated environment, including distinct spear bars.
        *d.noUnderwater==(r.env==Env::Land);
}
void Finish(Slot& slot,bool incomplete,bool uncertain,std::optional<bool> active){
    if(active&&!*active){slot.evidence=Evidence::Inapplicable;return;}
    if(incomplete||slot.candidates.empty()){slot.evidence=Evidence::Missing;return;}
    std::set<uint32_t> ids;for(const auto& x:slot.candidates)ids.insert(x.id);
    slot.evidence=(!active||uncertain||ids.size()>1)?Evidence::Conditional:Evidence::Resolved;
}
} // namespace
std::vector<uint32_t> ConditionalReferenceIds(const Context& context){
    std::set<uint32_t> ids;
    for(const auto& r:rules)if(Relevant(r,context))ids.insert(r.id);
    return {ids.begin(),ids.end()};
}
std::vector<ConditionalBar> ResolveConditional(const Context& c,const ConditionalState& state,const Definitions& defs){
    std::vector<ConditionalBar> out;
    for(const auto kind:{K::StealthAttack,K::MirageAmbush,K::UnleashedAmbush,K::Shroud}){
        ConditionalBar result{kind,{}};
        std::array<bool,5> relevant{},incomplete{},uncertain{},conflict{};
        for(const auto& r:rules){
            if(r.kind!=kind||!Relevant(r,c))continue;
            if(r.trait&&state.selectedTraits&&state.selectedTraits->count(r.trait)!=static_cast<size_t>(r.requiresTrait))continue;
            const auto i=static_cast<size_t>(r.index);
            relevant[i]=true;
            conflict[i]=conflict[i]||r.unqualifiedConflict;
            auto& slot=result.slots[i];
            Candidate candidate;candidate.id=r.id;candidate.environment=c.environment;
            if(r.match!=EliteMatch::Any){candidate.elites.insert(r.elite);candidate.excludesElites=r.match==EliteMatch::Except;}
            if(r.trait){candidate.trait=r.trait;candidate.excludesTrait=!r.requiresTrait;}
            const auto it=defs.find(r.id);
            if(it!=defs.end()&&Verified(r,c,it->second))candidate.reference=it->second;
            else incomplete[i]=true;
            if((r.match!=EliteMatch::Any&&!c.elite)||(r.trait&&!state.selectedTraits))uncertain[i]=true;
            slot.candidates.push_back(std::move(candidate));
        }
        if(std::none_of(relevant.begin(),relevant.end(),[](bool x){return x;}))continue;
        for(size_t i=0;i<5;++i)if(relevant[i]){
            const auto active=Active(kind,state);
            Finish(result.slots[i],incomplete[i],uncertain[i],active);
            if(conflict[i]&&!incomplete[i]&&(!active||*active))result.slots[i].evidence=Evidence::Ambiguous;
        }
        out.push_back(std::move(result));
    }
    return out;
}
std::vector<uint32_t> BundleReferenceIds(uint32_t parent,const Definitions& defs){
    const auto it=defs.find(parent);
    if(!parent||it==defs.end()||it->second.verifiedAt<=0)return {};
    std::set<uint32_t> ids(it->second.bundles.begin(),it->second.bundles.end());
    ids.insert(it->second.transforms.begin(),it->second.transforms.end());ids.erase(0);ids.erase(parent);
    return {ids.begin(),ids.end()};
}
Bar ResolveBundle(const Context& c,uint32_t parent,std::optional<bool> active,const Definitions& defs){
    Bar bar{};
    if(active&&!*active)return bar;
    for(auto& slot:bar)slot.evidence=Evidence::Missing;
    const auto p=defs.find(parent);
    if(p==defs.end()||p->second.verifiedAt<=0||!HasProfession(p->second,c)||
       (c.environment==Environment::Aquatic&&p->second.noUnderwater!=false))return bar;
    // These explicitly documented source parents contain distinct land and
    // water members for each of the five slots. Do not apply this to arbitrary
    // bundles (NoUnderwater=false does not usually prove water-only).
    const bool avatar=parent==31869&&c.profession=="Ranger";
    const bool grenades=(parent==5805||parent==6020)&&c.profession=="Engineer";
    const bool pairedEnvironment=avatar||grenades;
    if(avatar&&c.elite&&*c.elite!=5)return Bar{};
    bool missingMember=false;
    for(auto id:BundleReferenceIds(parent,defs)){
        const auto it=defs.find(id);
        if(it==defs.end()||it->second.verifiedAt<=0){missingMember=true;continue;}
        const auto& d=it->second;
        if(!HasProfession(d,c)||(!pairedEnvironment&&c.environment==Environment::Aquatic&&d.noUnderwater!=false))continue;
        // Only positively identified physical Weapon_ positions. Profession
        // and Downed_ slots are not generic bundle positions.
        if(d.slot.size()!=8||d.slot.compare(0,7,"Weapon_")!=0||d.slot[7]<'1'||d.slot[7]>'5')continue;
        auto& slot=bar[static_cast<size_t>(d.slot[7]-'1')];
        Candidate x;x.id=id;x.reference=d;slot.candidates.push_back(std::move(x));
    }
    for(auto& slot:bar){
        if(missingMember||slot.candidates.empty())continue;
        if(pairedEnvironment){
            if(slot.candidates.size()!=2){
                slot.evidence=slot.candidates.size()>2?Evidence::Ambiguous:Evidence::Missing;continue;
            }
            const auto& a=*slot.candidates[0].reference;const auto& b=*slot.candidates[1].reference;
            if(!a.noUnderwater||!b.noUnderwater||a.name.empty()||b.name.empty())continue;
            if(a.noUnderwater==b.noUnderwater||a.name!=b.name){slot.evidence=Evidence::Ambiguous;continue;}
            for(auto& x:slot.candidates)x.environment=*x.reference->noUnderwater?Environment::Terrestrial:Environment::Aquatic;
            slot.candidates.erase(std::remove_if(slot.candidates.begin(),slot.candidates.end(),[&](const auto& x){
                return x.environment!=c.environment;
            }),slot.candidates.end());
        }
        if(slot.candidates.size()>1)slot.evidence=Evidence::Ambiguous;
        else slot.evidence=(active&&(!avatar||c.elite))?Evidence::Resolved:Evidence::Conditional;
    }
    return bar;
}
} // namespace AlterEgo::WeaponSkills
