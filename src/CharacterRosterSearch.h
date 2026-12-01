#pragma once
#include "SearchCore.h"
namespace AlterEgo::CharacterRosterSearch {
// Metadata is supplied by the caller from the current cached roster only.
inline bool Matches(const std::vector<std::string>& words,const std::string& name,
    const std::string& profession={},const std::string& race={},const std::string& elite={},
    const std::vector<std::string>& crafting={}){
    if(words.empty())return true;
    std::vector<std::string> fields{name,profession,race,elite};
    fields.insert(fields.end(),crafting.begin(),crafting.end());
    return Search::MatchesFields(words,fields);
}
}
