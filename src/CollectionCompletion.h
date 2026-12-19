#pragma once
#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <string_view>

namespace AlterEgo::CollectionCompletion {
using Identities=std::set<std::string>;

// Only like-for-like permanent unlock catalogues can supply a denominator.
inline const char* CountOnlyReason(std::string_view field){
    if(field=="gliders")return "The account API can omit the Basic Glider.";
    if(field=="titles")return "The catalogue includes conditional and unavailable titles.";
    if(field=="permanent_finishers")return "Only permanent finishers are counted. The public catalogue also includes temporary finishers.";
    if(field=="homestead_glyphs")return "These are glyphs reported in homestead collection boxes.";
    if(field=="placed_decoration_types")return "These are decoration types currently placed in the homestead.";
    if(field=="account_recipes")return "The account API reports unlocks. Public recipes also include recipes learned automatically and recipes with character-specific availability.";
    return nullptr;
}
inline bool HasCatalogue(std::string_view field){
    return field=="skin_ownership"||field=="dyes"||field=="mount_types"||field=="mount_skins"||
        field=="minis"||field=="outfits"||field=="novelties"||field=="jadebots"||field=="skiffs"||
        field=="mailcarriers"||field=="emotes"||field=="home_nodes"||field=="home_cats";
}
struct Result {
    std::size_t owned=0, matched=0, total=0;
    std::size_t Unmatched()const{return owned-matched;}
    bool operator==(const Result& other)const{
        return owned==other.owned&&matched==other.matched&&total==other.total;
    }
};
using Results=std::map<std::string,Result>;
using AccountResults=std::map<std::string,Results>;
inline Result Match(const Identities& ownership,const Identities& catalogue){
    Result result{ownership.size(),0,catalogue.size()};
    for(const auto& id:ownership)if(catalogue.count(id))++result.matched;
    return result;
}
}
