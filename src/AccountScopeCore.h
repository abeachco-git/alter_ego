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

// One compact result, owned under the registry publication mutex. No private
// source snapshot is retained. Caller qualifies the credential epoch before
// and after lookup, and invalidates on every new publication.
class EffectiveSelection {
    Revision revision_{};
    std::string selected_,result_;
    bool initialized_=false;
public:
    void Reset(){initialized_=false;selected_.clear();result_.clear();}
    template<class Accounts,class Blocked>
    const std::string& Resolve(Revision revision,const std::string& selected,const Accounts& accounts,Blocked blocked){
        if(!revision.ready){Reset();return result_;}
        if(initialized_&&revision_==revision&&selected_==selected)return result_;
        std::string result;
        if(!selected.empty()){
            for(const auto& a:accounts)if(!blocked(a.id)&&(a.id==selected||a.name==selected)){result=a.id;break;}
        }else{
            bool found=false;
            for(const auto& a:accounts)if(!blocked(a.id)){
                if(found){result.clear();break;}
                found=true;result=a.id;
            }
        }
        selected_=selected;result_=std::move(result);revision_=revision;initialized_=true;
        return result_;
    }
};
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
