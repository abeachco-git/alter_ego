#pragma once
#include "InventorySource.h"
#include "LiveArmoryPublication.h"
#include "InventorySearchCore.h"
#include "LiveWalletPolicy.h"
#include "CharacterActivity.h"
#include "LiveConfiguration.h"
#include "LiveConfigurationPersistence.h"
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
        if(domain==LiveStorage::Domain::Armory)continue; // semantic ownership is selected independently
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
// Call with the activity owner locked (or a private tracker). The immutable
// rows and extent were binding-qualified together at private publication.
// API activity never ends a character session.
inline void AdmitRetainedBags(const ReadModel& v,NativeInventory::LiveItemAdmission& admission,
    const CharacterActivity::Tracker& activity,const std::string& account,const std::string& name){
    if(v.inventory.privateReadFailed||v.blockedCredentials.count(account)||
       (admission.account==account&&admission.character==name))return;
    const auto bindings=v.bindings.find(account);
    if(bindings==v.bindings.end())return;
    const auto binding=bindings->second.find(name);
    if(binding==bindings->second.end())return;
    const NativeInventory::BagOwner key{account,name};
    const auto login=activity.InactiveLiveSession(key,binding->second);
    const auto latest=v.inventory.liveBagLatest.find(key);
    if(!login||latest==v.inventory.liveBagLatest.end()||latest->second.first/1000000<login)return;
    NativeInventory::RetainedBagAdmission retained{login,0,0};
    const auto extent=v.inventory.liveBagExtents.find(key);
    if(extent!=v.inventory.liveBagExtents.end()&&extent->second.first/1000000>=login){
        retained.extentUs=extent->second.first;retained.extentRows=extent->second.second;
    }
    admission.retainedBags.emplace(key,retained);
}

// Carry optional facts between immutable publications, without changing
// the operational slot. A replacement or changed character binding breaks
// continuity. The storage ABI has no durable instance identifier.
inline void RetainStorageDetails(ReadModel& next,const ReadModel& previous){
    using namespace NativeInventory;
    if(next.credentialEpoch!=previous.credentialEpoch||previous.inventory.privateReadFailed)return;
    std::map<LiveStockSelection::PositionKey,const LiveItemEvidence*> prior;
    for(const auto& row:previous.inventory.liveItems){
        const auto& s=row.slot;
        if(s.id&&LivePositionScope(s))prior[{s.account,s.scope,s.character,s.position}]=&row;
    }
    for(auto& row:next.inventory.liveItems){
        const auto& s=row.slot;
        if(!s.id||!LivePositionScope(s)||next.blockedCredentials.count(s.account)||previous.blockedCredentials.count(s.account))continue;
        const auto found=prior.find({s.account,s.scope,s.character,s.position});
        if(found==prior.end())continue;
        const auto& old=*found->second;
        if(old.slot.id!=s.id||old.observedUs>row.observedUs)continue;
        if(s.scope=="Bags"){
            const auto before=previous.bindings.find(s.account);
            const auto after=next.bindings.find(s.account);
            if(before==previous.bindings.end()||after==next.bindings.end()||!after->second.count(s.character)||
               !CharacterIdentity::AdmittedBinding(before->second,s.character,after->second.at(s.character)))continue;
        }
        if(row.observedUs==old.observedUs){row.priorDetails=old.priorDetails;continue;}
        LiveItemEvidence::Details d;
        const auto current=s.liveBinding.value_or(ItemBinding::Facts{});
        const auto previousFacts=old.slot.liveBinding.value_or(ItemBinding::Facts{});
        const auto priorFields=old.priorDetails?*old.priorDetails:LiveItemEvidence::Details{};
        const auto carry=[&](auto& target,const auto& value,const auto& earlier,const auto& retained,size_t index){
            if(value)return;
            target=earlier?earlier:retained;
            if(target)d.ages[index]=earlier?old.observedUs:priorFields.ages[index];
        };
        auto& f=d.binding;
        carry(f.accountBound,current.accountBound,previousFacts.accountBound,priorFields.binding.accountBound,0);
        carry(f.characterBound,current.characterBound,previousFacts.characterBound,priorFields.binding.characterBound,1);
        carry(f.acquirePolicy,current.acquirePolicy,previousFacts.acquirePolicy,priorFields.binding.acquirePolicy,2);
        carry(f.usePolicy,current.usePolicy,previousFacts.usePolicy,priorFields.binding.usePolicy,3);
        if(current.characterBound!=false)
            carry(f.owner,current.owner,previousFacts.owner,priorFields.binding.owner,4);
        carry(d.capacity,s.bagCapacity,old.slot.bagCapacity,priorFields.capacity,5);
        if(std::any_of(d.ages.begin(),d.ages.end(),[](auto age){return age>0;}))
            row.priorDetails=std::make_shared<const LiveItemEvidence::Details>(std::move(d));
    }
}
inline void ProjectStorageDetails(NativeInventory::LiveItemEvidence& row,int64_t login){
    auto& s=row.slot;
    if(!NativeInventory::LiveQuantityKnown(s)&&RefreshEngine::PreferInGame(row.priorCountUs,row.apiUs)&&row.priorCountUs/1000000>=login){
        s.count=row.priorCount;s.liveQuantityZero=row.priorCount==0&&NativeInventory::LivePositionScope(s);
    }
    if(!row.priorDetails)return;
    const auto& prior=*row.priorDetails;
    auto facts=s.liveBinding.value_or(ItemBinding::Facts{});
    const auto apply=[&](auto& target,const auto& field,size_t index){
        if(!target&&field&&prior.ages[index]/1000000>=login){target=field;row.browsingDetails=true;}
    };
    apply(facts.accountBound,prior.binding.accountBound,0);
    apply(facts.characterBound,prior.binding.characterBound,1);
    apply(facts.acquirePolicy,prior.binding.acquirePolicy,2);
    apply(facts.usePolicy,prior.binding.usePolicy,3);
    if(facts.characterBound==true)apply(facts.owner,prior.binding.owner,4);
    if(row.browsingDetails)NativeInventory::ApplyBinding(s,facts);
    apply(s.bagCapacity,prior.capacity,5);
}
// Only durable, identity-joined coordinates enter the browsing selection.
// No receipt is issued here. Account storage follows the account even while
// another character is active. Inactive bag eligibility remains session-owned.
inline void AdmitStorageHistory(const ReadModel& v,NativeInventory::LiveItemAdmission& admission,
    const CharacterActivity::Tracker& activity,const std::string& account){
    if(v.inventory.privateReadFailed||v.blockedCredentials.count(account)||account.empty())return;
    for(const auto& row:v.inventory.liveItems){
        const auto& s=row.slot;
        if(s.account!=account||row.observedUs<=0)continue;
        const ScopeKey key{account,s.scope,s.character};
        if(s.scope=="Bags"){
            const NativeInventory::BagOwner owner{account,s.character};
            const auto bindings=v.bindings.find(account);
            if(bindings==v.bindings.end()||!bindings->second.count(s.character))continue;
            const auto login=activity.BrowsingLiveSession(owner,bindings->second.at(s.character));
            if(!login&&!(admission.account==account&&admission.character==s.character))continue;
            if(row.observedUs/1000000<login)continue;
            admission.historyLogin[owner]=login;
            auto& extent=admission.history[key];
            const auto it=v.inventory.liveBagExtents.find(owner);
            if(it!=v.inventory.liveBagExtents.end()&&it->second.first/1000000>=login)extent=it->second;
        }else if(s.character.empty()&&(s.scope=="Bank"||s.scope=="Shared inventory"||s.scope=="Materials")){
            auto& extent=admission.history[key];
            const auto it=v.inventory.liveAccountExtents.find({account,s.scope});
            if(it!=v.inventory.liveAccountExtents.end())extent=it->second;
        }
    }
}
// Build the effective API publication without mutating private observations
// or changing any API success, access, failure or retry evidence.
inline void RemoveLiveConflicts(ReadModel& v){
    v.inventory.materialConflicts.clear();
    v.inventory.positionConflicts.clear();
    v.inventory.positionConflictRows.clear();
    for(auto& entry:v.scopes)entry.second.liveConflict=entry.second.liveConflictScoped=false;
    for(auto& state:v.inventory.states)state.liveConflict=state.liveConflictScoped=false;
}

// A provider subset covers requested semantic keys. Empty non-browsing
// requirements retain the existing whole-endpoint contract.
inline std::optional<int64_t> BalanceCoverage(const ReadModel& view,const std::string& account,
    const std::string& scope,const RefreshEngine::BalanceDemand& demand,int64_t now,
    RefreshEngine::StorageUse use=RefreshEngine::StorageUse::Inventory){
    // An ordinary browse asks for the known balance keys, not an attestation
    // of all possible endpoint membership. Keep every recorded key (even
    // zero), and retain genuinely unobserved API-only keys as demand.
    if(view.operational)return BalanceCoverage(*view.operational,account,scope,demand,now,use);
    if(view.inventory.privateReadFailed||view.blockedCredentials.count(account)||
       (scope!="Wallet"&&scope!="Materials"))return {};
    const bool wallet=scope=="Wallet";
    auto remaining=wallet?demand.currencies:demand.materials;
    const auto complete=wallet?NativeInventory::LiveWallet::CompleteStamp(view.inventory,account):0;
    if(remaining.empty()&&(RefreshEngine::BrowsingStorage(use)||complete>0)){
        if(wallet){
            for(const auto& row:view.inventory.wallet)
                if(row.account==account&&row.id)remaining.insert(row.id);
        }else{
            const auto add=[&](const auto& rows){
                for(const auto& row:rows)
                    if(row.slot.account==account&&row.slot.scope==scope&&row.slot.id)
                        remaining.insert(row.slot.id);
            };
            add(view.inventory.liveItems);add(view.inventory.rows);add(view.inventory.nonStock);
        }
    }
    const auto completeSeconds=complete/RefreshEngine::MicrosPerSecond;
    const auto walletScope=view.scopes.find({account,"Wallet",{}});
    const auto apiUs=walletScope==view.scopes.end()?0:walletScope->second.apiObservedUs;
    const bool completeFresh=RefreshEngine::InGameFresh(completeSeconds,now)&&RefreshEngine::PreferInGame(complete,apiUs);
    if(remaining.empty())return completeFresh?std::optional<int64_t>(completeSeconds):std::nullopt;
    int64_t oldest=now;
    const auto observe=[&](uint32_t id,int64_t stamp){
        const auto seconds=stamp/RefreshEngine::MicrosPerSecond;
        if(RefreshEngine::InGameFresh(seconds,now)&&remaining.erase(id))
            oldest=std::min(oldest,seconds);
    };
    if(wallet){
        for(const auto& row:view.inventory.wallet)
            if(row.account==account&&row.source==NativeInventory::WalletEvidence::Live){
                const auto selected=NativeInventory::LiveWallet::DisplayRow(row,false);
                if(selected&&selected->source==NativeInventory::WalletEvidence::Live)observe(row.id,row.observedUs);
            }
    }else if(scope=="Materials"){
        for(const auto& row:view.inventory.liveItems)
            if(row.slot.account==account&&row.slot.scope==scope&&
               RefreshEngine::PreferInGame(row.observedUs,row.apiUs))observe(row.slot.id,row.observedUs);
    }
    if(completeFresh){
        for(auto it=remaining.begin();it!=remaining.end();){
            if(gwl_contract::regular_wallet_currency(*it)){it=remaining.erase(it);oldest=std::min(oldest,completeSeconds);}
            else ++it;
        }
    }
    return remaining.empty()?std::optional<int64_t>(oldest):std::nullopt;
}
// Capacity needs the positional extent only. Inventory also consumes
// quantities, bindings and applicable instance data. ABI 1.7 template
// equivalence cannot enumerate tools or standalone physical Armory stacks.
enum StorageApiField : uint64_t {
    StoragePositions=1,StorageQuantities=2,StorageBinding=4,StorageInstanceDetails=8,
    StoragePhysical=16
};
inline constexpr uint64_t InventoryFields=StoragePositions|StorageQuantities|StorageBinding|StorageInstanceDetails;
inline constexpr uint64_t StorageRequiredFields(RefreshEngine::StorageUse use){
    using U=RefreshEngine::StorageUse;
    switch(use){
        case U::Capacity:return StoragePositions;
        case U::BrowseOwnership:return StoragePositions;
        case U::BrowseBinding:return StoragePositions|StorageBinding;
        default:return InventoryFields;
    }
}
struct StorageDemand {
    uint64_t remainder=0;
    // Qualify in the receipt's native units. Whole seconds are presentation
    // and activity provenance only, never a second admission condition.
    int64_t observedUs=0;
    uint64_t qualifiedFields=0; // independently measured, not merely unrequested
    int64_t ObservedSeconds()const{return observedUs/1000000;}
    std::optional<int64_t> Covered()const{
        if(remainder||observedUs<=0)return {};
        return ObservedSeconds();
    }
    // Quantity/position ownership can stand alone. Binding, socket and
    // instance detail remainders must not make that evidence API-owned.
    std::optional<int64_t> OwnershipCovered()const{
        constexpr auto ownership=StoragePositions|StorageQuantities;
        if((qualifiedFields&ownership)!=ownership||(remainder&(ownership|StoragePhysical))||observedUs<=0)return {};
        return ObservedSeconds();
    }
};
inline StorageDemand InspectStorageDemand(const ReadModel& v,const NativeInventory::LiveItemAdmission& admission,
    const std::string& account,const std::string& scope,const std::string& character,uint64_t required=InventoryFields){
    using namespace NativeInventory;
    if(scope=="Legendary Armory"){
        if(character.empty()&&v.inventory.selectedArmory.count(account)&&ArmoryCoverageStamp(v,account))
            return {0,v.inventory.liveArmory.at(account).completeUs};
        return {required,0};
    }
    if(scope=="Equipment")return {StoragePhysical,0};
    if(!admission.history.empty()){
        auto operational=admission;
        operational.history.clear();
        return InspectStorageDemand(v.operational?*v.operational:v,operational,account,scope,character,required);
    }
    if(v.inventory.privateReadFailed||v.blockedCredentials.count(account)||
       !admission.HasScope(account,scope,character)||
       !admission.CompleteScope(v.inventory.liveItems,account,scope,character))return {required,0};
    const auto retained=admission.retainedBags.find({account,character});
    const auto stamp=scope=="Bags"&&retained!=admission.retainedBags.end()?
        retained->second.extentUs:admission.receipts.at(scope);
    uint64_t covered=InventoryFields;
    for(const auto& row:v.inventory.liveItems){
        const auto& s=row.slot;
        if(s.account!=account||s.scope!=scope||s.character!=character||!s.id||!admission.Matches(row))continue;
        if(!LiveQuantityKnown(s))covered&=~StorageQuantities;
        if(EquippedBagObservation(s)){
            if(!s.bagCapacity)covered&=~(StoragePositions|StorageInstanceDetails);
            continue;
        }
        if(!s.liveBinding||!s.liveBinding->accountBound.has_value()||!s.liveBinding->characterBound.has_value()||
           (s.liveBinding->characterBound==true&&!s.liveBinding->owner))covered&=~StorageBinding;
        // These loose definitions have no selected stats, charges or
        // installed sockets. Unknown definitions retain the full fallback.
        if(row.type!="CraftingMaterial"&&row.type!="Trophy"&&row.type!="UpgradeComponent")
            covered&=~StorageInstanceDetails;
    }
    return {RefreshEngine::ArenaNetApiRemainder(required,covered,0,true),stamp,covered};
}
inline StorageDemand PollingDemand(const ReadModel& v,const NativeInventory::LiveItemAdmission& admission,
    const std::string& account,const std::string& scope,const std::string& character,uint64_t required=InventoryFields){
    auto operational=admission;
    // Historical positions may establish polling coverage. Recheck the
    // original extent against the unmodified publication, never promote
    // historical details or a partial set to operational stock.
    const auto extent=admission.history.find({account,scope,character});
    if(extent!=admission.history.end()&&extent->second.first>0){
        operational={};operational.account=account;operational.character=character;
        operational.receipts[scope]=extent->second.first;
        operational.completeRows[scope]=extent->second.second;
    }
    operational.history.clear();
    return InspectStorageDemand(v.operational?*v.operational:v,operational,account,scope,character,required);
}
inline RefreshStatus::Scope InspectActivityStorage(const CharacterActivity::Tracker& activity,
    const CharacterActivity::Key& key,const std::string& scope,const NativeInventory::ScopeState* state,
    bool automatic,bool permitted,bool specSignal,int64_t now,RefreshStatus::Phase phase,std::optional<int64_t> coverage){
    namespace R=RefreshStatus;
    if(coverage&&RefreshEngine::InGameFresh(*coverage,now))return R::Observed(*coverage,!key.second.empty(),automatic);
    R::Scope result;
    result.phase=phase;result.automatic=automatic;result.access=permitted?R::Access::Allowed:R::Access::Denied;
    const auto status=state?state->status:"Not retrieved";
    result.success=state?state->success:0;
    const auto inspection=activity.Inspect(key,scope,result.success,now,scope=="Equipment"&&specSignal,
        state&&status!="Ready"?state->attempted:0);
    result.fresh=inspection.fresh&&!(state&&state->liveConflict);
    result.sessionBound=!key.second.empty()&&!inspection.active;
    result.eligibility=inspection.eligibility;
    result.attempt=std::max(state?state->attempted:int64_t{0},inspection.attempt);
    result.error=status!="Ready"&&status!="Not retrieved"&&status!="Refreshing"?status:inspection.error;
    result.failed=!result.error.empty();
    return result;
}
inline std::string StorageApiFields(uint64_t remainder){
    if(remainder&StoragePhysical)return "physical stock and tools";
    std::string fields;
    const auto add=[&](const char* name){if(!fields.empty())fields+=", ";fields+=name;};
    if(remainder&StoragePositions)add("positions");
    if(remainder&StorageQuantities)add("quantities");
    if(remainder&StorageBinding)add("binding");
    if(remainder&StorageInstanceDetails)add("instance details");
    return fields;
}
inline uint64_t StorageApiRemainder(const ReadModel& v,const NativeInventory::LiveItemAdmission& admission,
    const std::string& account,const std::string& scope,const std::string& character){
    return InspectStorageDemand(v,admission,account,scope,character).remainder;
}
inline std::optional<int64_t> StorageApiCoverageStamp(const ReadModel& v,const NativeInventory::LiveItemAdmission& admission,
    const std::string& account,const std::string& scope,const std::string& character,uint64_t required=InventoryFields){
    if(scope=="Legendary Armory"&&character.empty()&&v.inventory.selectedArmory.count(account))return ArmoryCoverageStamp(v,account);
    return InspectStorageDemand(v,admission,account,scope,character,required).Covered();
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
inline void AppendEquipmentReference(ReadModel& v,const CharacterIdentity::Address& address,int64_t stamp,
    uint32_t id,std::string position,const std::optional<ItemBinding::Facts>& binding,uint32_t equipmentTemplate=0,bool equipmentTemplateActive=false,int64_t publicationUs=0){
    using namespace NativeInventory;
        Slot slot;slot.account=address.account;slot.character=address.name;slot.scope="Equipment";
        slot.id=id;slot.position=std::move(position);slot.equipmentReference=true;slot.equipmentTemplate=equipmentTemplate;
        slot.equipmentTemplateActive=equipmentTemplateActive;
        if(binding&&id)ApplyBinding(slot,*binding);
        LiveItemEvidence row{std::move(slot),stamp};
        row.equipmentPublicationUs=publicationUs;
        if(const auto found=v.index.find(id);found!=v.index.end())
            for(auto index:found->second){
                if(index>=v.inventory.rows.size())continue;
                const auto& prior=v.inventory.rows[index];
                if(row.name.empty()){
                    row.name=prior.name;row.rarity=prior.rarity;row.type=prior.type;
                    row.chat=prior.chat;row.subtype=prior.subtype;row.armorWeight=prior.armorWeight;
                }
                if(prior.slot.account==address.account&&prior.slot.scope=="Legendary Armory")
                    row.slot.armoryReference=true;
            }
        v.inventory.liveItems.push_back(std::move(row));
}
// Project independently observed active template locations into a derived
// display publication. Never create a physical ownership count from a
// template reference, or erase prior independently retrieved ownership.
template<class Equipment>
void ProjectEquipmentReferences(ReadModel& v,const CharacterIdentity::Address& address,
    const Equipment& current,int64_t stamp,bool active=true,
    const Live::Configuration::Persistence::BrowsingHistory* history=nullptr,int64_t publicationUs=0){
    using namespace NativeInventory;
    if(stamp<=0||current.active_equipment_tab<=0||v.inventory.privateReadFailed||
       !CurrentPublishedIdentity(v,address)||current.profession!=address.binding.evidence.profession)return;
    const auto account=std::find_if(v.accounts.begin(),v.accounts.end(),[&](const auto& row){return row.id==address.account;});
    if(account==v.accounts.end())return;
    using namespace Cache::LiveConfigurationStore;
    if(!publicationUs)publicationUs=stamp;
    const auto append=[&](uint32_t id,std::string position,const std::optional<ItemBinding::Facts>& binding,int64_t observed){
        AppendEquipmentReference(v,address,observed,id,std::move(position),binding,
            static_cast<uint32_t>(current.active_equipment_tab),active,publicationUs);
    };
    for(const auto& item:current.equipment){
        if(item.tab!=current.active_equipment_tab||item.physical_supplement||
           (!item.id&&!item.explicitly_empty)||item.slot.empty())continue;
        if(std::count_if(current.equipment.begin(),current.equipment.end(),[&](const auto& other){
            return other.tab==item.tab&&other.slot==item.slot;
        })!=1)continue;
        const std::string prefix=active?"@equipped/":"@equipped/Template "+std::to_string(item.tab)+"/";
        std::string position=prefix+item.slot;
        int wirePosition=0;
        for(uint32_t pos=1;pos<=GWL_EQUIP_RELIC;++pos)
            if(item.slot==Live::Configuration::EquipmentSlot(pos)){wirePosition=static_cast<int>(pos);break;}
        const auto fieldStamp=[&](Kind kind){
            if(history)for(const auto& row:history->rows)
                if(row.field.kind==kind&&row.field.tab==item.tab&&row.field.position==wirePosition)return row.observedUs;
            return int64_t{0};
        };
        const auto baseStamp=fieldStamp(Kind::Item);
        const auto observed=baseStamp?baseStamp:stamp;
        const Slot* match=nullptr;bool ambiguous=false;
        if(active)for(auto& row:v.inventory.rows){
            auto& slot=row.slot;
            if(slot.account!=address.account||slot.character!=address.name||slot.scope!="Equipment"||
               InstalledObservation(slot))continue;
            const auto slash=slot.position.find('/');
            if(slash==std::string::npos||!PositionIndex(std::string_view(slot.position).substr(0,slash))||
               std::string_view(slot.position).substr(slash+1)!=item.slot)continue;
            if(slot.id!=item.id){
                if(RefreshEngine::PreferInGame(observed,row.apiObservedUs))slot.priorEquipmentLocation=true;
                continue;
            }
            if(slot.count!=1&&!(slot.count==0&&(slot.armoryReference||SelectedLegendaryEffect(row))))continue;
            if(match)ambiguous=true;
            else match=&slot;
        }
        if(match&&!ambiguous)position=match->position;
        append(item.id,std::move(position),item.liveBinding,observed);
        auto& projected=v.inventory.liveItems.back().slot;
        if(item.stat_id||item.stat_explicitly_empty)projected.stat=item.stat_id;
        projected.upgrades=item.upgrades;projected.infusions=item.infusions;
        v.inventory.liveItems.back().upgradesComplete=item.upgrades_observed;
        v.inventory.liveItems.back().infusionsComplete=item.infusions_observed;
        v.displayEquipmentReferences[{address.account,address.name}]=publicationUs;
        if(!item.id)continue;
        // Installed component references describe their actual parent slot;
        // the API's aggregate installed counts are separate ownership evidence.
        const auto components=[&](bool infusion,const auto& ids,const auto& positions){
            std::array<bool,3> used{};
            for(size_t i=0;i<ids.size();++i)if(ids[i]){
                size_t coordinate=i;
                int64_t age=fieldStamp(infusion?Kind::Infusions:Kind::Upgrades);
                for(size_t j=0;j<positions.size();++j)
                    if(!used[j]&&positions[j].state==SocketPositionState::Installed&&positions[j].id==ids[i]){
                        used[j]=true;coordinate=j;
                        if(const auto exact=fieldStamp(SocketAt(infusion,j)))age=exact;
                        break;
                    }
                append(ids[i],prefix+item.slot+(infusion?"/Installed infusion ":"/Installed upgrade ")+std::to_string(coordinate+1),{},age?age:observed);
            }
        };
        components(false,item.upgrades,item.upgrade_positions);
        components(true,item.infusions,item.infusion_positions);
    }
}
// Current raw instance identity and retained typed fields are independent
// admissions from the same owner. A newer explicit raw contradiction must
// not be masked by an older typed body. Missing raw rows/fields prove nothing.
inline bool InstanceReplacesBodyItem(const GWL_EquipmentRow& raw,const EquipmentItem& item,
    const Live::Configuration::Persistence::BrowsingHistory* history,int64_t stamp){
    using namespace Cache::LiveConfigurationStore;
    if(!history||raw.template_index+1!=static_cast<uint32_t>(item.tab))return false;
    const auto* slot=Live::Configuration::EquipmentSlot(raw.slot);
    if(!slot||item.slot!=slot)return false;
    if(raw.state!=GWL_SLOT_EMPTY&&
       (raw.state!=GWL_SLOT_OCCUPIED||!Live::Configuration::Positive(raw.item_id)))return false;
    const auto id=raw.state==GWL_SLOT_EMPTY?uint32_t{0}:raw.item_id.value;
    if(id==item.id)return false;
    for(const auto& field:history->rows)
        if(field.field.kind==Kind::Item&&field.field.tab==item.tab&&
           field.field.position==static_cast<int>(raw.slot))return stamp>field.observedUs;
    return false;
}
// One response owns every equivalence group. Do not merge group numbers
// across receipts, characters or templates sampled at different times.
// Retain all independently qualified references; repeated groups contribute
// one observed instance, not one copy per template.
inline void ProjectEquipmentInstanceReferences(ReadModel& v,const CharacterIdentity::Address& address,
    const std::vector<GWL_EquipmentInstanceRow>& rows,int64_t stamp,
    const Live::Configuration::Persistence::BrowsingBodies* bodies=nullptr,int64_t publicationUs=0,
    const Live::Configuration::Persistence::BrowsingHistory* history=nullptr){
    using namespace NativeInventory;
    namespace C=Live::Configuration;
    if(stamp<=0||v.inventory.privateReadFailed||!CurrentPublishedIdentity(v,address)||
       !gwl_contract::scoped_equipment_instances(GWL_CONFIGURATION_ALL,rows.data(),
           static_cast<uint32_t>(rows.size()),GWL_CAP_EQUIPMENT_INSTANCES|GWL_CAP_EQUIPMENT_BINDING|GWL_CAP_EQUIPMENT_SOCKETS))return;
    if(!publicationUs)publicationUs=stamp;
    const auto covered=[&](const GWL_EquipmentRow& row){
        const auto tab=static_cast<int>(row.template_index)+1;
        if(!bodies||!bodies->equipment[tab])return false;
        const auto* slot=C::EquipmentSlot(row.slot);
        return slot&&std::any_of(bodies->equipment[tab]->equipment.begin(),bodies->equipment[tab]->equipment.end(),
            [&](const auto& item){return item.slot==slot&&(item.id||item.explicitly_empty)&&
                !InstanceReplacesBodyItem(row,item,history,stamp);});
    };
    using namespace Cache::LiveConfigurationStore;
    const auto newerField=[&](const GWL_EquipmentRow& row,Kind kind)->const Field*{
        if(history)for(const auto& retained:history->rows)
            if(retained.field.kind==kind&&retained.field.tab==static_cast<int>(row.template_index)+1&&
               retained.field.position==static_cast<int>(row.slot)&&retained.observedUs>stamp)return &retained.field;
        return nullptr;
    };
    const auto activeRow=[&](const GWL_EquipmentRow& row){
        return bodies&&bodies->equipmentSelection>0?
            static_cast<int>(row.template_index)+1==bodies->equipmentSelection:row.active.value!=0;
    };
    const auto contradictedParent=[&](const GWL_EquipmentRow& row){
        const auto* base=newerField(row,Kind::Item);
        return base&&base->values[0]!=row.item_id.value;
    };
    const auto contradictedSocket=[&](const GWL_EquipmentRow& row,bool infusion,size_t index,uint32_t id){
        if(const auto* exact=newerField(row,SocketAt(infusion,index))){
            const auto state=static_cast<SocketPositionState>(exact->values[0]);
            if(state==SocketPositionState::Installed)return exact->values[1]!=id;
            if(state==SocketPositionState::Unused||state==SocketPositionState::Inapplicable)return true;
        }
        if(const auto* aggregate=newerField(row,infusion?Kind::Infusions:Kind::Upgrades))
            if(!aggregate->partial)return std::find(aggregate->values.begin(),aggregate->values.begin()+aggregate->count,id)==
                aggregate->values.begin()+aggregate->count;
        return false;
    };
    const auto before=v.inventory.liveItems.size();
    Character active;active.profession=address.binding.evidence.profession;
    using SocketKey=std::tuple<uint32_t,uint32_t,uint32_t,uint32_t>;
    // First select the active positions; this preserves current location
    // contradiction handling and the existing API position association.
    for(const auto& instance:rows){
        const auto& row=instance.equipment.appearance.equipment;
        if(!activeRow(row)||covered(row))continue;
        active.active_equipment_tab=static_cast<int>(row.template_index)+1;
        const auto* slot=C::EquipmentSlot(row.slot);
        if(!slot)continue;
        EquipmentItem item;item.slot=slot;item.tab=active.active_equipment_tab;
        item.explicitly_empty=row.state==GWL_SLOT_EMPTY;
        if(row.state==GWL_SLOT_OCCUPIED&&C::Positive(row.item_id)){
            item.id=row.item_id.value;
            if(C::Positive(row.stat_id))item.stat_id=row.stat_id.value;
            item.stat_explicitly_empty=C::EmptySelection(row.stat_id);
            if(const auto binding=Live::DecodeBinding(instance.equipment.binding))
                ApplyEquipmentBinding(item,ItemBinding::FromDecoded(*binding));
            const auto components=[](const auto& sockets,const auto& applicability,auto& ids,auto& positions){
                bool complete=true;
                for(size_t i=0;i<std::size(sockets);++i){
                    const auto state=Live::InterpretSocket(applicability[i],sockets[i]);
                    if(C::Positive(sockets[i])){
                        ids.push_back(sockets[i].value);
                        positions[i]={SocketPositionState::Installed,sockets[i].value};
                    }else if(state!=Live::SocketEvidence::Unused&&state!=Live::SocketEvidence::Inapplicable)complete=false;
                }
                return complete;
            };
            item.upgrades_observed=components(row.upgrades,instance.equipment.sockets.upgrades,item.upgrades,item.upgrade_positions);
            item.infusions_observed=components(row.infusions,instance.equipment.sockets.infusions,item.infusions,item.infusion_positions);
        }
        if(item.id||item.explicitly_empty)active.equipment.push_back(std::move(item));
    }
    ProjectEquipmentReferences(v,address,active,stamp,true,nullptr,publicationUs);
    // Counts are independently observed instance equivalence, not a claim
    // of physical stock or Armory provenance. Count groups once even when
    // an item occupies several positions in the active template.
    std::map<uint32_t,std::set<uint32_t>> groupsByItem;
    std::map<uint32_t,std::set<SocketKey>> componentsByItem;
    for(const auto& instance:rows){
        const auto& row=instance.equipment.appearance.equipment;
        if(row.state==GWL_SLOT_EMPTY&&!activeRow(row)&&!covered(row)){
            if(const auto* slot=C::EquipmentSlot(row.slot))
                AppendEquipmentReference(v,address,stamp,0,"@equipped/Template "+std::to_string(row.template_index+1)+"/"+slot,{},row.template_index+1,false,publicationUs);
        }
        if(row.state!=GWL_SLOT_OCCUPIED||!C::Positive(row.item_id)||contradictedParent(row))continue;
        const auto group=instance.instance_group.value;
        if(group)groupsByItem[row.item_id.value].insert(group);
        const auto* slot=C::EquipmentSlot(row.slot);
        if(!slot)continue;
        const auto position="@equipped/Template "+std::to_string(row.template_index+1)+"/"+slot;
        if(!activeRow(row)&&!covered(row)){
            std::optional<ItemBinding::Facts> binding;
            if(const auto decoded=Live::DecodeBinding(instance.equipment.binding))
                binding=ItemBinding::FromDecoded(*decoded);
            AppendEquipmentReference(v,address,stamp,row.item_id.value,position,binding,row.template_index+1,false,publicationUs);
            auto& observed=v.inventory.liveItems.back().slot;
            if(C::Positive(row.stat_id)||C::EmptySelection(row.stat_id))observed.stat=row.stat_id.value;
            for(const auto& socket:row.upgrades)if(C::Positive(socket))observed.upgrades.push_back(socket.value);
            for(const auto& socket:row.infusions)if(C::Positive(socket))observed.infusions.push_back(socket.value);
        }
        const auto components=[&](const auto& sockets,uint32_t kind,const char* label){
            for(uint32_t i=0;i<std::size(sockets);++i)if(C::Positive(sockets[i])){
                const auto id=sockets[i].value;
                if(contradictedSocket(row,kind!=0,i,id))continue;
                const SocketKey key{group,kind,i,id};
                if(group)componentsByItem[id].insert(key);
                const auto coordinate=(activeRow(row)?"@equipped/"+std::string(slot):position)+
                    "/Installed "+label+" "+std::to_string(i+1);
                v.inventory.socketParents[{address.account,address.name,coordinate,id}]={row.item_id.value,group,kind,i};
                if(!activeRow(row)&&!covered(row))
                    AppendEquipmentReference(v,address,stamp,id,coordinate,{},row.template_index+1,false,publicationUs);
            }
        };
        components(row.upgrades,0,"upgrade");components(row.infusions,1,"infusion");
    }
    // A selection-only response does not establish any displayed location.
    // Active explicit empty rows count as observations, even with zero items.
    if(v.inventory.liveItems.size()>before)
        v.displayEquipmentReferences[{address.account,address.name}]=publicationUs;
    for(const auto& [id,groups]:groupsByItem)
        v.inventory.equipmentInstanceCounts[{address.account,address.name,id}].first=groups.size();
    for(const auto& [id,components]:componentsByItem)
        v.inventory.equipmentInstanceCounts[{address.account,address.name,id}].second=components.size();
}
// Browsing references come from the same immutable typed bodies as
// Characters/Compare. Raw instance rows supplement only missing coordinates;
// their equivalence groups still belong exclusively to their original read.
inline void ProjectBrowsingEquipmentReferences(ReadModel& v,const CharacterIdentity::Address& address,
    const Live::Configuration::Persistence::BrowsingBodies& bodies,
    const Live::Configuration::Persistence::BrowsingHistory& history,
    const std::vector<GWL_EquipmentInstanceRow>* instances,int64_t instanceStamp,int64_t publicationUs){
    if(instances)ProjectEquipmentInstanceReferences(v,address,*instances,instanceStamp,&bodies,publicationUs,&history);
    for(int tab=1;tab<=static_cast<int>(GWL_MAX_TEMPLATES);++tab)if(bodies.equipment[tab]){
        const auto& body=*bodies.equipment[tab];
        if(!instances){ProjectEquipmentReferences(v,address,body,bodies.equipmentStamp,
            tab==bodies.equipmentSelection,&history,publicationUs);continue;}
        auto selected=body;
        selected.equipment.erase(std::remove_if(selected.equipment.begin(),selected.equipment.end(),[&](const auto& item){
            return std::any_of(instances->begin(),instances->end(),[&](const auto& row){
                return InstanceReplacesBodyItem(row.equipment.appearance.equipment,item,&history,instanceStamp);
            });
        }),selected.equipment.end());
        ProjectEquipmentReferences(v,address,selected,bodies.equipmentStamp,
            tab==bodies.equipmentSelection,&history,publicationUs);
    }
}
// Whole positional ownership is independent of optional API detail work.
inline std::optional<RefreshStatus::Scope> StorageOwnershipDisplayScope(
    const StorageDemand& demand,const std::string& scope,const std::string& character,int64_t now,bool automatic){
    if(scope!="Bags"&&scope!="Bank"&&scope!="Shared inventory")return {};
    const auto stamp=demand.OwnershipCovered();
    if(!stamp)return {};
    auto evidence=RefreshStatus::Observed(*stamp,!character.empty(),automatic);
    evidence.fresh=RefreshEngine::InGameFresh(*stamp,now);
    return evidence;
}
// Data provenance, not retrieval demand. Only selected facts contribute to
// each source's age. A scope with no selected evidence is reported separately.
struct StorageFreshnessSummary {
    RefreshStatus::Aggregate live,api;
    bool unobserved=false;
    void Merge(const StorageFreshnessSummary& other){
        live.Merge(other.live);api.Merge(other.api);unobserved|=other.unobserved;
    }
    bool HasEvidence()const{return live.count||api.count;}
    // Reuse the published API scope inspection for API-backed freshness.
    // It cannot add API provenance where no selected API facts exist.
    void ApplyApiFreshness(const RefreshStatus::Scope& scope){
        api.current=scope.fresh&&scope.access==RefreshStatus::Access::Allowed?api.confirmed:0;
    }
    void AppendTo(RefreshStatus::Aggregate& aggregate,int64_t now)const{
        aggregate.Merge(live);aggregate.Merge(api);
        if(unobserved||!HasEvidence())aggregate.Add(RefreshStatus::Scope{},now);
    }
    RefreshStatus::DisplayRow Row(const std::string& label,int64_t now)const{
        namespace R=RefreshStatus;
        const auto group=[&](R::Aggregate a){
            a.sessionBound=false; // show actual observation age for characters too
            auto row=R::GroupRow(label,a,now,R::FreshnessStyle::Retained);
            if(row.value=="Refresh due"&&a.oldest)
                row.value=(a.oldest==a.newest?std::string{}:"Oldest ")+R::Age(a.oldest,now);
            return row;
        };
        if(!HasEvidence())return {label,"Not retrieved",R::Tone::Warning};
        auto result=group(live.count?live:api);
        result.value=(live.count?"Live: ":"API: ")+result.value;
        if(live.count&&api.count){
            const auto supplement=group(api);
            result.value+=" / API: "+supplement.value;
            if(supplement.tone==R::Tone::Warning)result.tone=supplement.tone;
        }
        if(unobserved){result.value+=" / Incomplete data";result.tone=R::Tone::Warning;}
        return result;
    }
};
// Use the actual shared display selector, not PollingDemand. Equal Live
// quantity corroboration supports the displayed quantity without an API
// dependency; an ambiguous Live quantity owns its position without an API count.
// Include zero/empty observations (physical browsing can show them).
inline std::map<ScopeKey,StorageFreshnessSummary> StorageDisplayObservations(
    const ReadModel& v,const NativeInventory::InventoryDisplaySelection& selected,
    const std::vector<NativeInventory::WalletRow>& walletRows,int64_t now){
    using namespace NativeInventory;
    namespace R=RefreshStatus;
    std::map<ScopeKey,StorageFreshnessSummary> out;
    const auto add=[&](const ScopeKey& key,bool live,int64_t stamp){
        auto& summary=out[key];
        auto evidence=R::Observed(stamp,false);
        evidence.fresh=live?RefreshEngine::InGameFresh(stamp,now):stamp>0&&stamp<=now;
        (live?summary.live:summary.api).Add(evidence,now);
    };
    for(const auto& row:v.inventory.liveItems){
        if(v.inventory.privateReadFailed||v.blockedCredentials.count(row.slot.account)||!selected.QualifiedLive(row)||row.observedUs<=0)continue;
        const auto& slot=row.slot;
        auto stamp=row.observedUs;
        if(row.priorCountUs>0&&LiveQuantityKnown(slot))stamp=std::min(stamp,row.priorCountUs);
        add({slot.account,slot.scope,slot.character},true,stamp/RefreshEngine::MicrosPerSecond);
    }
    const auto items=[&](const auto& rows){
        for(const auto& row:rows){
            const auto& s=row.slot;
            if(selected.Replaced(row)||selected.LiveQuantityCorroborated(row))continue;
            const bool live=PhysicalLiveQuantity(s)||s.armoryQuantityUnknown;
            const auto stamp=live||row.apiObservedUs<=0?row.captured:
                row.apiObservedUs/RefreshEngine::MicrosPerSecond;
            add({s.account,s.scope,s.character},live,stamp);
        }
    };
    items(v.inventory.rows);items(v.inventory.nonStock);
    for(const auto& chosen:walletRows){
        const ScopeKey key{chosen.account,"Wallet",{}};
        if(chosen.source==WalletEvidence::Live||LiveWallet::ApiEvidence(chosen))
            add(key,chosen.source==WalletEvidence::Live,chosen.observedUs/RefreshEngine::MicrosPerSecond);
        else out[key].unobserved=true;
    }
    // A selected complete empty armory is evidence even without item rows.
    for(const auto& account:v.inventory.selectedArmory)
        if(const auto stamp=ArmoryCoverageStamp(v,account))
            add({account,"Legendary Armory",{}},true,*stamp);
    return out;
}
// All storage scopes, including empty API observations and API-only scopes,
// resolve through the same rule. Eligibility never supplies provenance.
inline StorageFreshnessSummary ResolveStorageFreshness(
    const std::map<ScopeKey,StorageFreshnessSummary>& observations,const ScopeKey& key,
    const NativeInventory::ScopeState* stored,const RefreshStatus::Scope& apiFreshness,int64_t now){
    StorageFreshnessSummary selected;
    const auto observed=observations.find(key);
    if(observed!=observations.end())selected=observed->second;
    else if(stored&&stored->success>0){
        const auto stamp=stored->apiObservedUs>0?stored->apiObservedUs/RefreshEngine::MicrosPerSecond:stored->success;
        selected.api.Add(RefreshStatus::Observed(stamp,false),now);
    }else selected.unobserved=true;
    selected.ApplyApiFreshness(apiFreshness);
    return selected;
}
// Freshness of displayed equipment facts is independent of the API's
// physical ownership, optional field fallback and propagation clock.
// This is not a claim of complete positional or physical stock coverage.
inline std::optional<RefreshStatus::Scope> EquipmentDisplayScope(
    const NativeInventory::LiveItemAdmission& admission,const std::string& account,
    const std::string& character){
    const auto it=admission.equipmentReferences.find({account,character});
    if(it==admission.equipmentReferences.end()||it->second<=0)return {};
    return RefreshStatus::Observed(it->second/1000000,true);
}
inline LiveStockSelection SelectLiveStock(const ReadModel& v,NativeInventory::LiveItemAdmission admission){
    LiveStockSelection out;
    admission.history.clear();admission.historyLogin.clear();admission.retainedBags.clear();
    if(v.inventory.privateReadFailed||admission.account.empty()||v.blockedCredentials.count(admission.account))return out;
    const auto account=std::find_if(v.accounts.begin(),v.accounts.end(),[&](const auto& row){return row.id==admission.account;});
    if(account==v.accounts.end())return out;
    const auto& source=v.operational?v.operational->inventory:v.inventory;
    return NativeInventory::LiveStockSelection::From(source.liveItems,std::move(admission),source.rows);
}
// Shared immutable receipt lookup for item detail, including known zero
// material quantities. Never resample context midway through a page render.
inline std::vector<NativeInventory::Slot> CurrentItemLocations(const ReadModel& v,uint32_t id,
    const NativeInventory::LiveItemAdmission& admission){
    std::vector<NativeInventory::Slot> out;
    if(!id||admission.receipts.empty())return out;
    const auto selection=SelectLiveStock(v,admission);
    const auto& rows=v.operational?v.operational->inventory.liveItems:v.inventory.liveItems;
    const auto first=std::lower_bound(rows.begin(),rows.end(),id,[](const auto& row,uint32_t wanted){return row.slot.id<wanted;});
    for(auto it=first;it!=rows.end()&&it->slot.id==id;++it)
        if(selection.Selected(*it))out.push_back(it->slot);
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
    if(v.operational)return EvaluateLooseStock(*v.operational,id,account,character,stat,live,fresh,checkCoverage);
    if(!live.admission.history.empty()||!live.admission.retainedBags.empty())
        return EvaluateLooseStock(v,id,account,character,stat,SelectLiveStock(v,live.admission),fresh,checkCoverage);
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
        if(!ScopePermitted(*a,scope)||!fresh(scope,name,stamp))return false;
        if(!HasStorageConflict(v,account,scope,name,id))return true;
        if(!active)return false;
        const auto state=v.scopes.find({account,scope,name});
        if(state!=v.scopes.end()&&state->second.liveConflict&&!state->second.liveConflictScoped)return false;
        const auto rows=v.inventory.positionConflictRows.find({account,scope,name,id});
        if(rows==v.inventory.positionConflictRows.end())return false;
        // Only an actual current observation resolves a retained contradiction.
        for(const auto& position:rows->second){
            Slot slot;slot.account=account;slot.scope=scope;slot.character=name;slot.id=id;slot.position=position;
            if(live.RetiresDependency(slot))continue;
            const auto* observed=live.Position(slot);
            if(!observed||(observed->slot.id==id&&!LiveQuantityKnown(observed->slot)))return false;
        }
        return true;
    };
    const auto roster=v.inventory.rosters.find(account);
    const auto* materialEvidence=active?live.Material(id):nullptr;
    const Slot* material=materialEvidence?&materialEvidence->slot:nullptr;
    bool positivePosition=false,overflow=false;
    const auto add=[&](int64_t n){
        if(n<0||n>std::numeric_limits<int64_t>::max()-out.count)overflow=true;
        else out.count+=n;
    };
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
                if(checkCoverage&&RefreshEngine::PreferInGame(it->observedUs,it->apiUs)&&LiveDisplayItem(s)&&!EquippedBagObservation(s)&&!InstalledObservation(s)&&
                   !completePosition(s.scope,s.character)&&!live.Supersedes(s)){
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
            if(s.scope=="Materials"&&s.character.empty())continue; // semantic selection above
            if(!live.Selected(*it)||!LiveDisplayItem(s)||EquippedBagObservation(s)||InstalledObservation(s))continue;
            // A matching measured quantity may share retained binding.
            // Ambiguous quantities never acquire API stock. Changed or new
            // occupants contribute only independently usable known quantity.
            bool paired=false;
            if(auto api=v.index.find(id);api!=v.index.end())for(auto index:api->second){
                const auto& old=v.inventory.rows[index].slot;
                if(old.account==s.account&&old.scope==s.scope&&old.character==s.character&&
                   old.position==s.position&&old.count>0&&!live.Supersedes(old)){
                    paired=true;break;
                }
            }
            if(!LiveQuantityKnown(s))positivePosition=true;
            else if(!paired){
                if(UsableLoose(s,account,character,f,true,stat))add(s.count);
                else positivePosition=true;
            }
        }
    }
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
        const auto* current=live.Position(s);
        const bool currentQuantity=current&&live.Agrees(s);
        // Current binding and count are independent of API age; otherwise
        // use only independently qualified fallback instance evidence.
        if(currentQuantity&&UsableLoose(current->slot,account,character,f,true,stat))add(s.count);
        else if(UsableLoose(binding?*binding:s,account,character,f,ScopePermitted(*a,s.scope)&&!HasStorageConflict(v,s)&&fresh(s.scope,s.character,row.captured),stat))add(s.count);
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
// Finalize the derived browsing copy, never the stored API snapshot. A
// fixed physical socket can establish ownership; a template use alone cannot.
inline bool ReconcileInstalledEquipment(ReadModel& v){
    using namespace NativeInventory;
    if(v.displayEquipmentReferences.empty())return false;
    LiveItemAdmission admission;admission.equipmentReferences=v.displayEquipmentReferences;
    if(!ReconcileInstalledPools(v.inventory,admission))return false;
    ReindexView(v);return true;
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
    const auto filterBags=[&](auto& values){
        for(auto it=values.begin();it!=values.end();)
            if(!safe(it->first.first,it->first.second))it=values.erase(it);
            else ++it;
    };
    filterBags(next.inventory.liveBagExtents);filterBags(next.inventory.liveBagLatest);
    for(auto it=next.inventory.positionConflicts.begin();it!=next.inventory.positionConflicts.end();)
        if(std::get<1>(*it)=="Bags"&&!safe(std::get<0>(*it),std::get<2>(*it)))
            it=next.inventory.positionConflicts.erase(it);
        else ++it;
    for(auto it=next.inventory.positionConflictRows.begin();it!=next.inventory.positionConflictRows.end();)
        if(std::get<1>(it->first)=="Bags"&&!safe(std::get<0>(it->first),std::get<2>(it->first)))
            it=next.inventory.positionConflictRows.erase(it);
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
// Reconcile ordinary physical equipment on the derived display copy. A
// qualified instance group is positive ownership evidence in its own right;
// only a complete ALL position set bounds the unobserved API remainder.
// Never copy an API count into Live, match group IDs across receipts, or
// turn configuration ownership into transferable/operational stock.
inline bool ReconcileEquipmentOwnership(ReadModel& v,const CharacterIdentity::Address& address,
    const std::vector<GWL_EquipmentInstanceRow>& instances,int64_t stamp,bool completePositions){
    using namespace NativeInventory;
    namespace C=Live::Configuration;
    if(stamp<=0||v.inventory.privateReadFailed||!CurrentPublishedIdentity(v,address)||
       !gwl_contract::scoped_equipment_instances(GWL_CONFIGURATION_ALL,instances.data(),
           static_cast<uint32_t>(instances.size()),GWL_CAP_EQUIPMENT_INSTANCES|
           GWL_CAP_EQUIPMENT_BINDING|GWL_CAP_EQUIPMENT_SOCKETS))return false;
    const auto positionCoverage=C::EquipmentPositionCoverage(GWL_PARTIAL,instances);
    completePositions=completePositions&&positionCoverage==C::AllEquipmentPositions;
    const auto completeFor=[&](std::string_view type){
        if(completePositions)return true;
        // A structurally complete ALL skeleton may contain unknown positions
        // outside this broad gear category. They cannot hold this type.
        if(!positionCoverage||*positionCoverage==C::AllEquipmentPositions)return false;
        const auto required=C::EquipmentTypePositions(type);
        return (*positionCoverage&required)==required;
    };
    using Coordinate=std::pair<uint32_t,std::string>;
    struct Extent {
        std::set<uint32_t> groups;
        size_t unknown=0;
        std::map<uint32_t,const LiveItemEvidence*> observedGroups;
        const LiveItemEvidence* ungrouped=nullptr;
    };
    std::map<uint32_t,Extent> equipped;
    std::map<Coordinate,uint32_t> coordinates;
    LiveItemAdmission admission;admission.equipmentReferences=v.displayEquipmentReferences;
    const auto selection=LiveStockSelection::From(v.inventory.liveItems,admission,v.inventory.rows);
    // Resolve actual selected template locations, not API positions or item
    // IDs alone. The position suffix is semantic even for a paired API row.
    std::map<Coordinate,const LiveItemEvidence*> references;
    for(const auto& e:v.inventory.liveItems){
        const auto& s=e.slot;
        if(s.account!=address.account||s.character!=address.name||s.scope!="Equipment"||
           !s.equipmentReference||!selection.Selected(e)||s.position.find("/Installed ")!=std::string::npos)continue;
        const auto slash=s.position.rfind('/');
        if(slash==std::string::npos)continue;
        const auto key=Coordinate{s.equipmentTemplate,s.position.substr(slash+1)};
        auto [it,unique]=references.emplace(key,&e);
        if(!unique)it->second=nullptr;
    }
    for(const auto& instance:instances){
        const auto& row=instance.equipment.appearance.equipment;
        if(row.state!=GWL_SLOT_EMPTY&&(row.state!=GWL_SLOT_OCCUPIED||!C::Positive(row.item_id)))continue;
        const auto id=row.state==GWL_SLOT_OCCUPIED?row.item_id.value:0;
        const Coordinate key{row.template_index+1,C::EquipmentSlot(row.slot)};
        coordinates[key]=id;
        if(!id)continue;
        auto& extent=equipped[id];
        const auto found=references.find(key);
        const auto* ref=found==references.end()?nullptr:found->second;
        if(ref&&(ref->slot.id!=id||!FixedEquipmentDefinition(*ref)||SelectedLegendaryEffect(*ref)))ref=nullptr;
        if(instance.instance_group.state==GWL_VALUE_KNOWN){
            const auto group=instance.instance_group.value;
            extent.groups.insert(group);
            if(ref){
                auto& chosen=extent.observedGroups[group];
                if(!chosen||ref->slot.equipmentTemplateActive)chosen=ref;
            }
        }else{
            ++extent.unknown; // could be another group or a distinct instance
            if(ref&&(!extent.ungrouped||ref->slot.equipmentTemplateActive))extent.ungrouped=ref;
        }
    }
    // A newer contradictory coordinate cannot be combined with older
    // equivalence groups. Preserve independent evidence until another ALL
    // observation establishes its instance relationships.
    std::set<uint32_t> changed;
    for(const auto& [coordinate,ref]:references){
        if(!ref||ref->observedUs<=stamp)continue;
        const auto prior=coordinates.find(coordinate);
        if(prior!=coordinates.end()&&prior->second==ref->slot.id)continue;
        if(prior!=coordinates.end()&&prior->second)changed.insert(prior->second);
        if(ref->slot.id)changed.insert(ref->slot.id);
    }
    const auto normalSlot=[](const Slot& s){
        const auto slash=s.position.find('/');
        if(slash==std::string::npos||!PositionIndex(std::string_view(s.position).substr(0,slash)))return false;
        for(uint32_t pos=1;pos<=GWL_EQUIP_RELIC;++pos)
            if(s.position.substr(slash+1)==C::EquipmentSlot(pos))return true;
        return false;
    };
    std::set<uint32_t> armory;
    for(const auto& row:v.inventory.rows)
        if(row.slot.account==address.account&&row.slot.scope=="Legendary Armory"&&row.slot.count>0)
            armory.insert(row.slot.id);
    auto& rows=v.inventory.rows;
    std::map<uint32_t,std::vector<size_t>> comparable;
    std::set<uint32_t> apiPreferred;
    std::set<size_t> retire;
    for(size_t i=0;i<rows.size();++i){
        const auto& row=rows[i];const auto& s=row.slot;
        if(s.account!=address.account||s.character!=address.name||s.scope!="Equipment"||
           InstalledObservation(s)||!s.id||changed.count(s.id))continue;
        const bool positional=normalSlot(s);
        if(completeFor(row.type)&&positional&&!equipped.count(s.id)&&RefreshEngine::PreferInGame(stamp,row.apiObservedUs)){
            retire.insert(i);continue;
        }
        if(s.count<=0||s.armoryReference||armory.count(s.id)||row.rarity=="Legendary"||SelectedLegendaryEffect(row))continue;
        // Slotless ordinary gear may be stored in another template. A
        // slotless upgrade stack or character-wide tool is not template gear.
        const auto slash=s.position.find('/');
        const bool inactiveGear=slash!=std::string::npos&&
            PositionIndex(std::string_view(s.position).substr(0,slash))&&s.position.substr(slash+1)=="Armory"&&
            (row.type=="Weapon"||row.type=="Armor"||row.type=="Back"||row.type=="Trinket"||row.type=="Relic");
        // A known current template identity also classifies the same
        // slotless ID as comparable gear when API metadata is missing.
        const auto extent=equipped.find(s.id);
        const bool knownGear=extent!=equipped.end()&&
            (!extent->second.observedGroups.empty()||extent->second.ungrouped);
        const bool slotless=slash!=std::string::npos&&
            PositionIndex(std::string_view(s.position).substr(0,slash))&&s.position.substr(slash+1)=="Armory";
        if(!positional&&!inactiveGear&&!(slotless&&knownGear))continue;
        if(!RefreshEngine::PreferInGame(stamp,row.apiObservedUs))apiPreferred.insert(s.id);
        comparable[s.id].push_back(i);
    }
    // Even an independently retrieved empty equipment scope is evidence.
    // Use the original scope request watermark rather than its completion
    // time. The reader supplies the established legacy watermark when needed.
    const auto scope=v.scopes.find({address.account,"Equipment",address.name});
    const auto apiScopeUs=scope==v.scopes.end()?int64_t{0}:scope->second.apiObservedUs;
    for(const auto& [id,extent]:equipped)
        if(!comparable.count(id)&&!RefreshEngine::PreferInGame(stamp,apiScopeUs))apiPreferred.insert(id);
    std::set<uint32_t> ids;
    for(const auto& entry:comparable)ids.insert(entry.first);
    for(const auto& entry:equipped)ids.insert(entry.first);
    std::vector<Row> observedRows;
    bool modified=!retire.empty();
    for(auto id:ids){
        if(changed.count(id)||armory.count(id)||apiPreferred.count(id))continue;
        const auto found=equipped.find(id);
        const Extent empty;
        const auto& extent=found==equipped.end()?empty:found->second;
        std::vector<const LiveItemEvidence*> proof;
        for(const auto& [group,ref]:extent.observedGroups){(void)group;proof.push_back(ref);}
        // At least one ordinary physical item exists for an occupied
        // position even when its equivalence group is not reported. Never
        // infer another distinct copy from an unknown group.
        if(proof.empty()&&extent.groups.empty()&&extent.ungrouped)proof.push_back(extent.ungrouped);
        auto& indices=comparable[id];
        // Use the public type of the independent Live proof, then the same
        // cached definition on any comparable retrieved row. Unknown type
        // requires full positional extent.
        const auto type=!proof.empty()?std::string_view(proof.front()->type):
            !indices.empty()?std::string_view(rows[indices.front()].type):std::string_view{};
        const bool complete=completeFor(type);
        // Prefer matching current locations before unresolved or contradicted
        // API locations when consuming overlap. In complete coverage only the
        // possible ungrouped remainder may retain independently retrieved stock.
        const auto rank=[&](size_t i){
            const auto& s=rows[i].slot;
            const auto* live=selection.Position(s);
            return live&&live->slot.id==id?0:s.priorEquipmentLocation?2:1;
        };
        std::stable_sort(indices.begin(),indices.end(),[&](size_t a,size_t b){return rank(a)<rank(b);});
        size_t overlap=proof.size();
        size_t remaining=complete?extent.groups.size()+extent.unknown-proof.size():std::numeric_limits<size_t>::max();
        for(auto index:indices){
            auto& count=rows[index].slot.count;
            const auto consumed=std::min<uint64_t>(overlap,static_cast<uint64_t>(count));
            if(consumed){count-=static_cast<int64_t>(consumed);overlap-=static_cast<size_t>(consumed);modified=true;}
            if(!count||!remaining){retire.insert(index);modified=true;continue;}
            if(complete){
                if(static_cast<uint64_t>(count)>remaining){count=static_cast<int64_t>(remaining);modified=true;}
                remaining-=static_cast<size_t>(count);
            }
        }
        for(const auto* ref:proof){
            Row row;row.slot=ref->slot;row.slot.count=1;row.slot.equipmentReference=false;
            row.slot.physicalLiveEquipment=true;
            // A single unidentified group in an otherwise complete extent
            // can still establish an exact singleton. Only differing lower
            // and upper bounds (or incomplete coverage) leave ambiguity.
            row.slot.equipmentQuantityIncomplete=!complete||
                proof.size()!=extent.groups.size()+extent.unknown;
            // The instance group is observed at this receipt's original stamp,
            // not the newest optional field, current render or an API request.
            row.captured=stamp/RefreshEngine::MicrosPerSecond;
            row.name=ref->name;row.rarity=ref->rarity;row.type=ref->type;row.chat=ref->chat;
            row.subtype=ref->subtype;row.armorWeight=ref->armorWeight;
            observedRows.push_back(std::move(row));modified=true;
        }
    }
    if(!retire.empty()){
        size_t write=0;
        for(size_t read=0;read<rows.size();++read)if(!retire.count(read)){
            if(write!=read)rows[write]=std::move(rows[read]);
            ++write;
        }
        rows.resize(write);
    }
    for(auto& row:observedRows)rows.push_back(std::move(row));
    return modified;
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
