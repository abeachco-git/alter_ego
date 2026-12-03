#pragma once
#include "FashionModel.h"
#include <memory>
#include <cstdint>
#include <utility>

namespace AlterEgo::Fashion {
// The weak publication token qualifies resolved character names without
// retaining a potentially large obsolete account/inventory projection.
class BrowseProjection {
    uint64_t revision_=0,visit_=0;
    bool ready_=false;
    std::weak_ptr<const void> identity_;
    std::vector<std::string> words_;
    std::string weight_;
public:
    std::vector<size_t> visible;
    template<class ResolveNames>
    bool Update(uint64_t revision,uint64_t visit,const std::shared_ptr<const void>& identity,
        const std::vector<Look>& looks,const std::vector<std::string>& words,
        const std::string& weight,ResolveNames&& names){
        const bool sameIdentity=!identity_.owner_before(identity)&&!identity.owner_before(identity_);
        if(ready_&&revision_==revision&&visit_==visit&&words_==words&&weight_==weight&&
           (words.empty()||sameIdentity))return false;
        std::vector<size_t> next;
        for(size_t i=0;i<looks.size();++i){
            const auto& look=looks[i];
            if(!weight.empty()&&look.weight!=weight)continue;
            if(!words.empty()&&!MatchesSearch(look,words,names(look)))continue;
            next.push_back(i);
        }
        visible=std::move(next);revision_=revision;visit_=visit;identity_=identity;
        words_=words;weight_=weight;ready_=true;return true;
    }
};
}
