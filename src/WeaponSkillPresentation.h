#pragma once
// Runtime presentation projection only: no persistence, eligibility,
// acquisition, ImGui, or independent weapon skill identity tables.
#include "WeaponSkillResolution.h"
#include "SkillEditCore.h"
namespace AlterEgo::WeaponSkills::Presentation {
inline constexpr const char* Attunements[]={"Fire","Water","Air","Earth"};
inline constexpr uint32_t WeaverElite=56,UntamedElite=72;
inline bool Weaver(const Context& c){return c.elite==WeaverElite;}
inline int AttunementIndex(int n){return n>=0&&n<4?n:0;}
inline bool HasWeapon(const std::array<std::string,6>& types){
    return std::any_of(types.begin(),types.end(),[](const auto& t){return !t.empty();});
}
// Include every physical position, including absent slots; concatenating only
// nonempty type strings would share UI selections across different sets.
inline std::string ConfigurationScope(const std::array<std::string,6>& types){
    std::string scope;
    for(const auto& t:types)scope+=std::to_string(t.size())+":"+t+";";
    return scope;
}
inline Context EquipmentContext(const std::string& profession,const std::array<std::string,6>& types,
        size_t set,std::optional<uint32_t> elite){
    Context c;c.profession=profession;c.elite=elite;
    if(set>=4)return c;
    c.environment=set<2?Environment::Terrestrial:Environment::Aquatic;
    c.mainhand=types[set<2?2*set:set+2];
    if(set<2)c.offhand=types[2*set+1];
    c.offhandKnown=!c.offhand.empty();
    return c;
}
// Shroud and explicit bundle parents belong to an environment, not a weapon set.
inline bool WeaponScoped(ConditionalKind kind){return kind!=ConditionalKind::Shroud;}
inline Context EnvironmentReferenceContext(const Context& source){
    Context c=source;c.mainhand.clear();c.offhand.clear();c.offhandKnown=false;
    c.hammerUnleashed={};return c;
}
inline void SelectAttunements(Context& c,int primary,int secondary){
    if(c.profession!="Elementalist")return;
    c.primaryAttunement=Attunements[AttunementIndex(primary)];
    c.secondaryAttunement=Weaver(c)?Attunements[AttunementIndex(secondary)]:
        c.elite?c.primaryAttunement:std::string{};
}
inline void SelectHammer(Context& c,int slot,int selection){
    if(c.profession!="Ranger"||c.mainhand!="Hammer"||slot<1||slot>=5)return;
    c.hammerUnleashed[slot]=selection==1?std::optional<bool>(false):
        selection==2?std::optional<bool>(true):std::nullopt;
}
inline void MergeDemand(std::vector<uint32_t>& ids,const std::vector<uint32_t>& more){
    ids.insert(ids.end(),more.begin(),more.end());
}
inline void Deduplicate(std::vector<uint32_t>& ids){
    ids.erase(std::remove(ids.begin(),ids.end(),0),ids.end());
    std::sort(ids.begin(),ids.end());ids.erase(std::unique(ids.begin(),ids.end()),ids.end());
}
inline std::vector<uint32_t> CandidateIds(const Slot& slot){
    std::vector<uint32_t> ids;
    for(const auto& c:slot.candidates)ids.push_back(c.id);
    Deduplicate(ids);return ids;
}
// Forward reference traversal is a UI preview, never a combat simulation.
// Prefer no invented ordering: two different forward links remain inspectable
// through the related-skill menu, but do not become an automatic sequence.
struct ReferenceCycle {
    std::vector<uint32_t> ids;
    bool pending=false;
    size_t Next(size_t index)const{
        if(ids.empty()||index>=ids.size())return 0;
        if(index+1<ids.size())return index+1;
        return pending?index:0;
    }
};
template<class Lookup>
ReferenceCycle BuildReferenceCycle(uint32_t root,Lookup lookup){
    ReferenceCycle out;
    if(!root)return out;
    out.ids.push_back(root);
    // Defensive bound for malformed external relationships, not a game chain length.
    constexpr size_t maximum=64;
    while(out.ids.size()<maximum){
        const auto d=lookup(out.ids.back());
        if(!d||d->verifiedAt<=0){out.pending=true;break;}
        if(d->next&&d->flip&&d->next!=d->flip)break;
        const auto next=d->next?d->next:d->flip;
        if(!next||std::find(out.ids.begin(),out.ids.end(),next)!=out.ids.end())break;
        out.ids.push_back(next);
    }
    return out;
}
// A single qualified conditional artwork retains an explicit evidence marker;
// never promote it to UniqueId or claim a combat state.
inline uint32_t ConditionalArtworkId(const Slot& slot){
    if(slot.evidence!=Evidence::Conditional)return 0;
    const auto ids=CandidateIds(slot);
    if(ids.size()!=1)return 0;
    for(const auto& c:slot.candidates)if(!c.reference||c.reference->verifiedAt<=0)return 0;
    return ids.front();
}
template<class Spec,class Lookup>
std::optional<std::set<uint32_t>> SelectedTraits(const Spec* lines,Lookup lookup){
    if(!lines)return std::nullopt;
    std::set<uint32_t> result,seen;
    for(size_t i=0;i<3;++i){
        const auto& line=lines[i];
        if(!line.spec_id){if(!line.explicitly_empty)return std::nullopt;continue;}
        if(!seen.insert(line.spec_id).second)return std::nullopt;
        const auto ids=lookup(line.spec_id);
        if(!ids||ids->size()!=9)return std::nullopt;
        for(size_t tier=0;tier<3;++tier){
            if(!line.traits[tier]){
                if(!(line.empty_traits&(1u<<tier)))return std::nullopt;
                continue;
            }
            uint32_t match=0;
            for(int row=0;row<3;++row){
                const auto id=(*ids)[tier*3+row];
                if(id&&SkillEdit::TraitSelectionMatches(line.traits[tier],id,row)){
                    if(match)return std::nullopt;
                    match=id;
                }
            }
            if(!match)return std::nullopt;
            result.insert(match);
        }
    }
    return result;
}
template<class SkillBar> std::vector<uint32_t> ExplicitParents(const SkillBar* bar){
    if(!bar)return {};
    std::vector<uint32_t> ids={bar->heal,bar->utilities[0],bar->utilities[1],bar->utilities[2],bar->elite};
    Deduplicate(ids);return ids;
}
}
