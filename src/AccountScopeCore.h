#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include <utility>

namespace AlterEgo::AccountScope {
struct Revision {
    uint64_t credentials=0, publication=0, identity=0;
    bool ready=false;
    bool operator==(const Revision& b) const {
        return credentials==b.credentials&&publication==b.publication&&
            identity==b.identity&&ready==b.ready;
    }
};
struct Account {std::string id,name;};
struct Registry {bool available=false;std::vector<Account> accounts;};

// Render-owner only. Invalid/unpublished registry epochs never normalize or
// destroy the saved selection. Revisit on publication, identity or UI change.
class Normalizer {
    Revision previous_{};
    std::string selection_;
    std::size_t priorCount_=0;
    bool initialized_=false;
public:
    template<class Read,class Current>
    bool Update(Revision revision,std::string& selected,Read read,Current current){
        if(initialized_&&previous_==revision&&selection_==selected)return false;
        const auto registry=read();
        if(registry.available){
            const auto& accounts=registry.accounts;
            const auto linked=[&](const std::string& id){
                return std::any_of(accounts.begin(),accounts.end(),[&](const auto& a){return a.id==id;});
            };
            if(accounts.size()<=1)selected.clear();
            else{
                for(const auto& a:accounts)if(selected==a.name){selected=a.id;break;}
                if(!selected.empty()&&!linked(selected))selected.clear();
                if(priorCount_<2&&selected.empty()){
                    auto active=current();
                    if(linked(active))selected=std::move(active);
                }
            }
            priorCount_=accounts.size();
        }
        previous_=revision;selection_=selected;initialized_=true;
        return registry.available;
    }
};
}
