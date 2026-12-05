#pragma once
#include "SkinCache.h"
#include "SkinSearchCore.h"
#include "CatalogLinkSearch.h"
#include <set>
#include <unordered_set>
#include <map>
#include <tuple>
namespace Skinventory {
using Choices = std::set<std::string>;
using AlterEgo::CatalogEquipment::Allows;
struct SkinFilters {
    Choices category,weight,slot,weapon,rarity;
    bool operator==(const SkinFilters& o) const {
        return std::tie(category,weight,slot,weapon,rarity)==std::tie(o.category,o.weight,o.slot,o.weapon,o.rarity);
    }
    bool operator!=(const SkinFilters& o) const {return !(*this==o);}
    bool Matches(const SkinInfo& s) const {
        return Allows(rarity,s.rarity)&&AlterEgo::CatalogEquipment::Matches(category,weight,slot,weapon,s.type,s.subtype,s.weight_class);
    }
    void Prune() {AlterEgo::CatalogEquipment::Prune(category,weight,slot,weapon);}
};
inline bool EligibleSkin(const SkinInfo& s) {
    return s.id!=0&&!s.name.empty()&&(s.type=="Armor"||s.type=="Weapon"||s.type=="Back"||s.type=="Gathering");
}
struct SkinCounts {int owned=0,total=0; void Add(bool have){++total;if(have)++owned;}};
struct FilterResult {
    SkinCounts scope;
    int searchMatches=0;
    std::vector<std::pair<uint32_t,bool>> displayed;
};
inline FilterResult FilterSkins(const std::vector<SkinInfo>& rows,const std::unordered_set<uint32_t>& owned,
                         const SkinFilters& filters,const std::vector<std::string>& words,
                         bool hasOwnership,bool showOwned,bool showUnowned,bool searchIds=false,const Search::CatalogLink& link={}) {
    FilterResult out;
    std::unordered_set<uint32_t> seen;
    for(const auto& s:rows) {
        if(!EligibleSkin(s)||!filters.Matches(s)||!seen.insert(s.id).second) continue;
        const bool have=hasOwnership&&owned.count(s.id)!=0;
        out.scope.Add(have);
        if(!link.Matches(AlterEgo::LINK_SKIN,s.id))continue;
        if(!(searchIds?Search::MatchesId(s.name,s.id,words):Search::Matches(s.name,words)))continue;
        ++out.searchMatches;
        if(hasOwnership&&((have&&!showOwned)||(!have&&!showUnowned)))continue;
        out.displayed.emplace_back(s.id,have);
    }
    return out;
}
struct SkinFacets {
    std::map<std::string,SkinCounts> category,weight,slot,weapon,rarity;
};
inline SkinFacets CountFacets(const std::vector<SkinInfo>& rows,const std::unordered_set<uint32_t>& owned,bool hasOwnership) {
    SkinFacets out;std::unordered_set<uint32_t> seen;
    for(const auto& s:rows) {
        if(!EligibleSkin(s)||!seen.insert(s.id).second)continue;
        bool have=hasOwnership&&owned.count(s.id);
        out.category[s.type].Add(have);out.rarity[s.rarity].Add(have);
        if(s.type=="Armor"){out.weight[s.weight_class].Add(have);out.slot[s.subtype].Add(have);}
        if(s.type=="Weapon")out.weapon[SkinCategorySubtype(s.type,s.subtype)].Add(have);
    }
    return out;
}
}
