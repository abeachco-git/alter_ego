#pragma once
#include "InventorySource.h"
#include "LiveWalletPolicy.h"
#include <algorithm>

// Compact retained-observation view. The raw private projection remains
// worker-owned until normal enrichment. Nothing here is an availability,
// ownership, price or transferability assertion.
namespace AlterEgo::NativeAccounts {
struct StartupObservation {
    std::string account,location,warning;
    uint32_t id=0;
    int64_t count=0,captured=0;
    bool currency=false;
};
struct StartupPersonalSnapshot {
    uint64_t credentialEpoch=0;
    std::vector<InventorySource::Account> accounts;
    std::vector<CharacterIdentity::Address> characters;
    std::set<std::string> qualifiedRosters;
    std::vector<StartupObservation> observations;
    std::vector<NativeInventory::ScopeState> qualifiedScopes;
};
struct StartupInventoryBrowse {
    std::string query;
    std::vector<size_t> matches;
    void Prepare(const StartupPersonalSnapshot& snapshot,const std::string& account){
        if(prepared_&&epoch_==snapshot.credentialEpoch&&lastAccount_==account&&lastQuery_==query)return;
        matches.clear();
        for(size_t i=0;i<snapshot.observations.size();++i){
            const auto& row=snapshot.observations[i];
            if(!account.empty()&&row.account!=account)continue;
            if(!query.empty()&&std::to_string(row.id).find(query)==std::string::npos)continue;
            matches.push_back(i);
        }
        prepared_=true;epoch_=snapshot.credentialEpoch;lastAccount_=account;lastQuery_=query;
    }
private:
    bool prepared_=false;
    uint64_t epoch_=0;
    std::string lastAccount_,lastQuery_;
};
inline bool StartupStorageScope(const std::string& scope){
    return scope=="Bank"||scope=="Shared inventory"||scope=="Materials"||
        scope=="Bags"||scope=="Delivery box"||scope=="Wallet";
}
template<class Warning,class Checkpoint>
StartupPersonalSnapshot CaptureStartupPersonal(const InventorySource::ReadModel& v,int64_t now,Warning warning,Checkpoint checkpoint){
    using namespace NativeInventory;
    StartupPersonalSnapshot out;out.credentialEpoch=v.credentialEpoch;
    std::map<std::string,const InventorySource::Account*> accounts;
    for(const auto& account:v.accounts){
        checkpoint();
        if(v.blockedCredentials.count(account.id))continue;
        accounts.emplace(account.id,&account);out.accounts.push_back(account);
        const auto roster=v.inventory.rosters.find(account.id);
        if(roster==v.inventory.rosters.end())continue;
        out.qualifiedRosters.insert(account.id);
        const auto bindings=v.bindings.find(account.id);
        if(bindings==v.bindings.end())continue;
        for(const auto& [name,binding]:bindings->second)
            if(roster->second.count(name))out.characters.push_back({account.id,name,binding,v.credentialEpoch});
    }
    const auto qualifiedCharacter=[&](const std::string& account,const std::string& name){
        if(name.empty())return false;
        const auto roster=v.inventory.rosters.find(account);
        const auto bindings=v.bindings.find(account);
        return roster!=v.inventory.rosters.end()&&roster->second.count(name)&&
            bindings!=v.bindings.end()&&bindings->second.count(name);
    };
    using Key=InventorySource::ScopeKey;
    struct Evidence {int64_t captured;std::string warning;};
    std::map<Key,Evidence> qualified;
    for(const auto& scope:v.inventory.states){
        checkpoint();
        const auto account=accounts.find(scope.account);
        if(account==accounts.end()||!StartupStorageScope(scope.scope)||scope.success<=0||scope.success>now||
           !InventorySource::ScopePermitted(*account->second,scope.scope))continue;
        if(scope.scope=="Bags"? !qualifiedCharacter(scope.account,scope.character):!scope.character.empty())continue;
        qualified.emplace(Key{scope.account,scope.scope,scope.character},Evidence{scope.success,warning(scope)});
        out.qualifiedScopes.push_back(scope);
    }
    for(const auto& row:v.inventory.rows){
        checkpoint();
        const auto& slot=row.slot;
        const auto evidence=qualified.find({slot.account,slot.scope,slot.character});
        if(evidence==qualified.end()||evidence->second.captured!=row.captured||!slot.id||slot.count<=0||
           InstalledObservation(slot)||EquippedBagObservation(slot))continue;
        out.observations.push_back({slot.account,LocationLabel(slot),evidence->second.warning,
            slot.id,slot.count,row.captured,false});
    }
    for(const auto& winner:v.inventory.wallet){
        checkpoint();
        // Startup has no current Live receipt. Never label a Live winner
        // with an unrelated API retrieval age or reconstruct a lost value.
        const auto selected=LiveWallet::DisplayRow(winner,false);
        if(!selected||selected->source==WalletEvidence::Live)continue;
        const auto& row=*selected;
        const auto evidence=qualified.find({row.account,"Wallet",{}});
        if(evidence==qualified.end()||!row.id||row.value<0)continue;
        out.observations.push_back({row.account,"Wallet",evidence->second.warning,
            row.id,row.value,evidence->second.captured,true});
    }
    return out;
}
}
