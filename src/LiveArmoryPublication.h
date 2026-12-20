#pragma once
#include "InventorySource.h"
namespace AlterEgo::NativeAccounts::InventorySource {
// Raw API watermarks remain unchanged. All presentations select the same
// account membership and per-ID quantity using the existing source clock.
inline int64_t ArmoryApiStamp(const ReadModel& v,const std::string& account){
    const auto it=v.scopes.find({account,"Legendary Armory",{}});
    return it==v.scopes.end()?0:it->second.apiObservedUs;
}
inline std::optional<int64_t> ArmoryCoverageStamp(const ReadModel& v,const std::string& account){
    if(v.inventory.privateReadFailed||v.blockedCredentials.count(account))return {};
    const auto it=v.inventory.liveArmory.find(account);
    if(it==v.inventory.liveArmory.end()||!it->second.CompleteQuantities()||
       !RefreshEngine::PreferInGame(it->second.completeUs,ArmoryApiStamp(v,account)))return {};
    return it->second.completeUs/RefreshEngine::MicrosPerSecond;
}
inline bool SelectArmoryOwnership(ReadModel& v){
    using namespace NativeInventory;
    if(v.inventory.privateReadFailed)return false;
    bool changed=false;
    for(const auto& [account,snapshot]:v.inventory.liveArmory){
        if(v.blockedCredentials.count(account)||
           std::none_of(v.accounts.begin(),v.accounts.end(),[&](const auto& a){return a.id==account;}))continue;
        const auto api=ArmoryApiStamp(v,account);
        const bool complete=RefreshEngine::PreferInGame(snapshot.completeUs,api);
        std::set<uint32_t> apiMembers,replace;
        const auto remember=[&](const auto& rows){
            for(const auto& r:rows)if(r.slot.account==account&&r.slot.scope=="Legendary Armory"){
                apiMembers.insert(r.slot.id);
            }
        };
        remember(v.inventory.rows);remember(v.inventory.nonStock);
        for(const auto& [id,m]:snapshot.members){
            if(RefreshEngine::PreferInGame(m.quantityUs,api)||
               (RefreshEngine::PreferInGame(m.memberUs,api)&&!apiMembers.count(id)))replace.insert(id);
        }
        if(complete||!replace.empty()){
            const auto remove=[&](auto& rows){
                rows.erase(std::remove_if(rows.begin(),rows.end(),[&](const Row& r){
                    const auto& s=r.slot;
                    return s.account==account&&s.scope=="Legendary Armory"&&
                        (replace.count(s.id)||(complete&&!snapshot.members.count(s.id)));
                }),rows.end());
            };
            remove(v.inventory.rows);remove(v.inventory.nonStock);
            for(const auto id:replace){
                auto row=snapshot.members.at(id).row;
                const auto& m=snapshot.members.at(id);
                const bool known=RefreshEngine::PreferInGame(m.quantityUs,api);
                row.slot.physicalLiveArmory=known;
                row.slot.armoryQuantityUnknown=!known;
                if(!known){row.slot.count=0;row.captured=m.memberUs/RefreshEngine::MicrosPerSecond;}
                (known&&row.slot.count==0?v.inventory.nonStock:v.inventory.rows).push_back(std::move(row));
            }
            v.inventory.selectedArmory.insert(account);
            changed=true;
        }
        // A selected Armory member is a reusable unlock, not another
        // inventory copy for each equipped reference or socket.
        if(complete||!replace.empty()){
            std::set<uint32_t> selectedMembers;
            for(const auto& r:v.inventory.rows)if(r.slot.account==account&&r.slot.scope=="Legendary Armory"&&r.slot.count>0)
                selectedMembers.insert(r.slot.id);
            for(auto& r:v.inventory.rows)if(r.slot.account==account&&r.slot.scope=="Equipment"&&
                selectedMembers.count(r.slot.id)&&!InstalledObservation(r.slot)){
                r.slot.armoryReference=true;r.slot.count=0;
            }
            v.inventory.rows.erase(std::remove_if(v.inventory.rows.begin(),v.inventory.rows.end(),[&](const Row& r){
                return r.slot.account==account&&InstalledObservation(r.slot)&&selectedMembers.count(r.slot.id);
            }),v.inventory.rows.end());
        }
    }
    return changed;
}
}
