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
// No mutable cadence sampling here: a newer accepted observation may
// still be waiting for its matching row publication.
inline NativeInventory::LiveItemAdmission PublishedItemAdmission(const ReadModel& v,
    const CharacterIdentity::Address& address,const GWL_Context& context,uint64_t permitted,
    std::chrono::steady_clock::time_point now){
    using namespace NativeInventory;
    if(v.inventory.privateReadFailed||v.inventory.liveItems.empty()||
       !CurrentPublishedIdentity(v,address))return {};
    LiveItemAdmission admission;
    for(const auto domain:LiveStorage::Domains){
        if(!(permitted&LiveStorage::Capability(domain)))continue;
        const auto& receipt=v.liveStorageReceipts[static_cast<size_t>(domain)];
        if(const auto stamp=receipt.CurrentStamp(context,now)){
            admission.receipts.emplace(LiveStorage::Scope(domain),*stamp);
            const auto complete=receipt.CurrentCompleteRows(context,now);
            if(complete)admission.completeRows.emplace(LiveStorage::Scope(domain),complete);
        }
    }
    if(admission.receipts.empty())return {};
    admission.account=address.account;admission.character=address.name;
    return admission;
}
// The current configuration receipt is already admitted by the existing
// Live watcher. Associate only an exact, unique active physical position;
// an Armory entry, installed component or inactive template is not another
// independently owned copy of the item. No extra acquisition or stock grant.
template<class Equipment>
void AdmitEquipmentBindings(const ReadModel& v,const CharacterIdentity::Address& address,
    const Equipment& current,NativeInventory::LiveItemAdmission& admission){
    using namespace NativeInventory;
    if(v.inventory.privateReadFailed||!CurrentPublishedIdentity(v,address)||current.active_equipment_tab<=0||
       current.profession!=address.binding.evidence.profession||
       (!admission.account.empty()&&(admission.account!=address.account||admission.character!=address.name)))return;
    const auto account=std::find_if(v.accounts.begin(),v.accounts.end(),[&](const auto& row){return row.id==address.account;});
    if(account==v.accounts.end())return;
    for(const auto& item:current.equipment){
        if(!item.liveBinding||!item.id||item.tab!=current.active_equipment_tab||item.physical_supplement||item.explicitly_empty)continue;
        if(std::count_if(current.equipment.begin(),current.equipment.end(),[&](const auto& other){
            return other.tab==item.tab&&other.slot==item.slot;
        })!=1)continue;
        const auto found=v.index.find(item.id);if(found==v.index.end())continue;
        const Slot* match=nullptr;
        for(const auto i:found->second){
            if(i>=v.inventory.rows.size())continue;
            const auto& s=v.inventory.rows[i].slot;
            if(s.account!=address.account||s.character!=address.name||s.scope!="Equipment"||
               s.id!=item.id||s.count!=1||InstalledObservation(s))continue;
            const auto slash=s.position.find('/');
            if(slash==std::string::npos||!PositionIndex(std::string_view(s.position).substr(0,slash))||
               std::string_view(s.position).substr(slash+1)!=item.slot)continue;
            if(match){match=nullptr;break;} // ambiguous retrieved physical association
            match=&s;
        }
        if(match)admission.equipmentBindings.emplace(match->position,std::make_pair(item.id,*item.liveBinding));
    }
    if(!admission.equipmentBindings.empty()){
        admission.account=address.account;admission.character=address.name;
    }
}
inline LiveStockSelection SelectLiveStock(const ReadModel& v,NativeInventory::LiveItemAdmission admission){
    LiveStockSelection out;
    if(v.inventory.privateReadFailed||admission.account.empty()||v.blockedCredentials.count(admission.account))return out;
    const auto account=std::find_if(v.accounts.begin(),v.accounts.end(),[&](const auto& row){return row.id==admission.account;});
    if(account==v.accounts.end())return out;
    out.admission=std::move(admission);
    for(const auto* scope:{"Bank","Shared inventory","Bags"}){
        const std::string name=std::string(scope)=="Bags"?out.admission.character:std::string{};
        if(out.admission.CompleteScope(v.inventory.liveItems,out.admission.account,scope,name))
            out.fullScopes.emplace(scope,name);
        if(out.admission.CompleteQuantities(v.inventory.liveItems,out.admission.account,scope,name))
            out.quantityScopes.emplace(scope,name);
    }
    // Exact current coordinate agreement preserves the separately
    // retrieved API binding/quantity; it does not grant binding to Live.
    for(const auto& row:v.inventory.liveItems){
        const auto& s=row.slot;
        if(!NativeInventory::LivePositionScope(s)||!out.admission.Matches(row))continue;
        auto [it,inserted]=out.positions.emplace(std::make_tuple(s.scope,s.character,s.position),&row);
        if(!inserted)it->second=nullptr;
    }
    for(const auto& row:v.inventory.liveItems){
            const auto& s=row.slot;
            if(s.scope!="Materials"||!s.character.empty()||!s.id||!out.admission.Matches(row))continue;
            auto [it,inserted]=out.materials.emplace(s.id,&row);
            if(!inserted)it->second=nullptr;
        }
    return out;
}
// Shared immutable receipt lookup for item detail, including known zero
// material quantities. Never resample context midway through a page render.
inline std::vector<NativeInventory::Slot> CurrentItemLocations(const ReadModel& v,uint32_t id,
    const NativeInventory::LiveItemAdmission& admission){
    std::vector<NativeInventory::Slot> out;
    if(!id||admission.receipts.empty())return out;
    const auto& rows=v.inventory.liveItems;
    const auto first=std::lower_bound(rows.begin(),rows.end(),id,[](const auto& row,uint32_t wanted){return row.slot.id<wanted;});
    for(auto it=first;it!=rows.end()&&it->slot.id==id;++it)
        if(admission.Matches(*it))out.push_back(it->slot);
    return out;
}
// The same calculation serves loose-stock assistance and acquisition shortage
// coverage. Never sum a current material observation with the API quantity
// for that item. Complete positions prove occupancy/absence only; unknown
// quantities for the requested item and unqualified instance usability cannot prove
// a usable item or a shortage. No API observation is copied into a Live row.
template<class ScopeFresh>
StockAssessment EvaluateLooseStock(const ReadModel& v,uint32_t id,const std::string& account,
    const std::string& character,int64_t stat,const LiveStockSelection& live,ScopeFresh fresh,bool checkCoverage=true){
    using namespace NativeInventory;
    StockAssessment out;
    if(!id||account.empty()||v.inventory.privateReadFailed||v.blockedCredentials.count(account))return out;
    const auto a=std::find_if(v.accounts.begin(),v.accounts.end(),[&](const auto& row){return row.id==account;});
    if(a==v.accounts.end())return out;
    const auto flags=v.inventory.flags.find(id);
    const auto f=flags==v.inventory.flags.end()?ItemFlags{}:flags->second;
    const bool active=live.admission.account==account;
    const auto completePosition=[&](const std::string& scope,const std::string& name){
        return active&&live.Replaces(scope,name);
    };
    const auto scopeFresh=[&](const std::string& scope,const std::string& name={},std::optional<int64_t> stamp={}){
        return ScopePermitted(*a,scope)&&
            !HasStorageConflict(v,account,scope,name,id)&&fresh(scope,name,stamp);
    };
    const auto roster=v.inventory.rosters.find(account);
    const auto* materialEvidence=active?live.Material(id):nullptr;
    const Slot* material=materialEvidence?&materialEvidence->slot:nullptr;
    bool positivePosition=false,overflow=false;
    if(active||checkCoverage){
        const auto& rows=v.inventory.liveItems; // immutable publication sorts by item ID
        const auto first=std::lower_bound(rows.begin(),rows.end(),id,[](const auto& row,uint32_t wanted){return row.slot.id<wanted;});
        for(auto it=first;it!=rows.end()&&it->slot.id==id;++it){
            const auto& s=it->slot;
            if(s.account!=account)continue;
            const bool current=active&&live.admission.Matches(*it);
            if(!current&&s.scope=="Materials"&&!it->materialComparable)continue;
            if(!current){
                // A retained positive absent from the older API snapshot is
                // not usable stock, but it cannot prove a shortage either.
                if(checkCoverage&&it->observedUs>it->apiUs&&LiveDisplayItem(s)&&!EquippedBagObservation(s)&&!InstalledObservation(s)&&
                   !completePosition(s.scope,s.character)){
                    bool comparable=false;
                    if(auto api=v.index.find(id);api!=v.index.end())for(auto index:api->second){
                        const auto& old=v.inventory.rows[index].slot;
                        if(old.account==s.account&&old.scope==s.scope&&old.character==s.character&&
                           old.count==s.count&&(s.scope=="Materials"||old.position==s.position)){
                            comparable=true;break;
                        }
                    }
                    if(!comparable)positivePosition=true;
                }
                continue;
            }
            if(s.scope=="Materials"&&s.character.empty())continue; // exact selection above
            if(LiveDisplayItem(s)&&!EquippedBagObservation(s)&&!InstalledObservation(s)&&
                (s.scope=="Bank"||s.scope=="Shared inventory"||s.scope=="Bags")){
                // Exact agreement can retain the independently fresh API
                // observation. No instance metadata is attributed to Live.
                // New, changed or unqualified positions remain conservative.
                bool comparable=false;
                if(auto api=v.index.find(id);api!=v.index.end())for(auto index:api->second){
                    const auto& row=v.inventory.rows[index];const auto& old=row.slot;
                    if(old.account==s.account&&old.scope==s.scope&&old.character==s.character&&
                       old.position==s.position&&old.count==s.count&&old.count>0&&
                       scopeFresh(old.scope,old.character,row.captured)){
                        comparable=true;break;
                    }
                }
                if(!comparable)positivePosition=true;
            }
        }
    }
    const auto add=[&](int64_t n){
        if(n<0||n>std::numeric_limits<int64_t>::max()-out.count)overflow=true;
        else out.count+=n;
    };
    const auto covered=[&](const std::string& scope,const std::string& name={}){
        // Complete positions establish absence of the requested ID, but
        // any current unknown quantity or unqualified usable instance of
        // that ID sets positivePosition above. Never infer zero from it.
        return completePosition(scope,name)||scopeFresh(scope,name);
    };
    out.complete=checkCoverage&&f.known&&!positivePosition&&
        covered("Bank")&&covered("Shared inventory")&&
        (material||scopeFresh("Materials"))&&scopeFresh("Roster")&&roster!=v.inventory.rosters.end();
    if(out.complete)for(const auto& name:roster->second)if(!covered("Bags",name)){out.complete=false;break;}
    if(material){
        if(material->count>0){
            if(UsableLoose(*material,account,character,f,true,stat))add(material->count);
            else out.complete=false;
        }
    }
    if(auto it=v.index.find(id);it!=v.index.end())for(auto index:it->second){
        const auto& row=v.inventory.rows[index];const auto& s=row.slot;
        if(s.account!=account||EquippedBagObservation(s)||InstalledObservation(s)||
            (s.scope!="Bank"&&s.scope!="Shared inventory"&&s.scope!="Materials"&&s.scope!="Bags"))continue;
        if(live.Supersedes(s))continue;
        const auto binding=live.BindingFor(s);
        if(UsableLoose(binding?*binding:s,account,character,f,scopeFresh(s.scope,s.character,row.captured),stat))add(s.count);
        else out.complete=false;
    }
    if(overflow)return {};
    return out;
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
    for(auto it=next.inventory.positionConflicts.begin();it!=next.inventory.positionConflicts.end();)
        if(std::get<1>(*it)=="Bags"&&!safe(std::get<0>(*it),std::get<2>(*it)))
            it=next.inventory.positionConflicts.erase(it);
        else ++it;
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
