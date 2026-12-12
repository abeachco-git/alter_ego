#pragma once
#include "InventorySource.h"
#include <utility>

namespace AlterEgo::NativeAccounts::InventorySource {
using NativeInventory::LocationLess;
// Match the actual gameplay address against the same immutable publication
// used by the consumer. A same-name replacement is not the same character.
inline bool CurrentPublishedIdentity(const ReadModel& view,const CharacterIdentity::Address& address){
    if(address.account.empty()||address.name.empty()||address.credentialGeneration!=view.credentialEpoch||
       view.blockedCredentials.count(address.account))return false;
    const auto account=view.bindings.find(address.account);
    return account!=view.bindings.end()&&CharacterIdentity::AdmittedBinding(account->second,address.name,address.binding);
}
inline void ReindexView(ReadModel& next){
    next.index.clear();next.scopes.clear();
    for(size_t i=0;i<next.inventory.rows.size();++i)next.index[next.inventory.rows[i].slot.id].push_back(i);
    for(auto& entry:next.index)std::sort(entry.second.begin(),entry.second.end(),[&](size_t a,size_t b){
        return LocationLess(next.inventory.rows[a].slot,next.inventory.rows[b].slot);
    });
    for(const auto& s:next.inventory.states)next.scopes[{s.account,s.scope,s.character}]=s;
}
inline void FilterIdentityView(ReadModel& next,bool existingIndex=false){
    const auto safe=[&](const std::string& account,const std::string& name){
        if(name.empty())return true;
        const auto it=next.bindings.find(account);
        return it!=next.bindings.end()&&it->second.count(name);
    };
    const auto filterRows=[&](auto& rows){
        rows.erase(std::remove_if(rows.begin(),rows.end(),[&](const auto& r){
            return (r.slot.scope=="Bags"||r.slot.scope=="Equipment")&&!safe(r.slot.account,r.slot.character);
        }),rows.end());
    };
    const auto rowCount=next.inventory.rows.size();
    filterRows(next.inventory.rows);
    filterRows(next.inventory.nonStock);
    filterRows(next.inventory.liveItems);
    auto& bags=next.inventory.bags;
    bags.erase(std::remove_if(bags.begin(),bags.end(),[&](const auto& b){return !safe(b.account,b.character);}),bags.end());
    auto& states=next.inventory.states;
    const auto stateCount=states.size();
    states.erase(std::remove_if(states.begin(),states.end(),[&](const auto& s){
        return (s.scope=="Bags"||s.scope=="Equipment")&&!safe(s.account,s.character);
    }),states.end());
    // A copied, already-qualified publication has valid row indices and
    // scopes whenever the corresponding vectors have not been compacted.
    if(!existingIndex||rowCount!=next.inventory.rows.size())ReindexView(next);
    else if(stateCount!=states.size()){
        next.scopes.clear();
        for(const auto& s:states)next.scopes[{s.account,s.scope,s.character}]=s;
    }
}

// The published source is already identity-filtered. A repeated invalidation
// with no matching published binding or roster is a logical no-op. A roster-only
// invalidation has no effect on the already qualified row and scope vectors.
// Caller holds the credential gate and the reader fence for this exceptional
// path; no mutable access to an immutable published generation is permitted.
template<class View>
std::shared_ptr<View> PrepareIdentityInvalidation(const View& before,
    const std::string& account,const std::set<std::string>& affected,bool all){
    const auto binding=before.bindings.find(account);
    const bool bindingsChanged=binding!=before.bindings.end()&&
        (all||std::any_of(affected.begin(),affected.end(),
            [&](const auto& name){return binding->second.count(name)!=0;}));
    const bool rosterChanged=before.inventory.rosters.count(account)||before.inventory.rosterStamps.count(account);
    if(!bindingsChanged&&!rosterChanged)return {};
    auto next=std::make_shared<View>(before);
    if(bindingsChanged){
        auto entry=next->bindings.find(account);
        if(all)next->bindings.erase(entry);
        else for(const auto& name:affected)entry->second.erase(name);
    }
    next->inventory.rosters.erase(account);next->inventory.rosterStamps.erase(account);
    if(bindingsChanged)FilterIdentityView(*next,true);
    return next;
}
// Pure, immutable preparation: do not hold the reader mutex for this copy.
template<class View>
std::shared_ptr<View> PrepareRetainedFailure(const View& before){
    auto next=std::make_shared<View>(before);
    next->inventory.privateReadFailed=true;
    return next;
}
// Called under the same reader mutex as the publication exchange. The
// caller owns before until after the mutex is released.
template<class View>
bool CommitRetainedFailure(std::shared_ptr<const View>& current,
    const std::shared_ptr<const View>& before,std::shared_ptr<View>& next,uint64_t epoch){
    if(current!=before||!next||next->credentialEpoch!=epoch)return false;
    current=std::move(next);
    return true;
}
template<class View>
std::shared_ptr<const View> QualifiedSnapshot(const std::shared_ptr<const View>& current,uint64_t epoch){
    static const auto unavailable=std::make_shared<const View>();
    return current->credentialEpoch==epoch?current:unavailable;
}
}
