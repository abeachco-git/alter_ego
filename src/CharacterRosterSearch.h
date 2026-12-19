#pragma once
#include "SearchCore.h"
#include <memory>
#include <cstdint>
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
// Weak source identity and metadata revision qualify only search results;
// account filtering, drag geometry and interactions remain live.
template<class Character> class PreparedMatches {
    std::weak_ptr<const std::vector<Character>> source_;
    uint64_t metadataRevision_=0;
    std::vector<std::string> words_;
    std::vector<unsigned char> matches_;
    bool initialized_=false;
public:
    template<class Match>
    void Update(const std::shared_ptr<const std::vector<Character>>& source,uint64_t metadataRevision,
                const std::vector<std::string>& words,Match match){
        const bool same=!source_.owner_before(source)&&!source.owner_before(source_);
        if(initialized_&&same&&metadataRevision_==metadataRevision&&words_==words)return;
        std::vector<unsigned char> next;
        if(!words.empty()){
            next.reserve(source->size());
            for(const auto& ch:*source)next.push_back(match(ch,words)?1:0);
        }
        source_=source;metadataRevision_=metadataRevision;words_=words;
        matches_=std::move(next);initialized_=true;
    }
    bool Matches(size_t index)const{return words_.empty()||(index<matches_.size()&&matches_[index]!=0);}
};
}
