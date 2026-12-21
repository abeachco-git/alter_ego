#pragma once
#include "AccountCacheSchema.h"
#include "CacheCharacterBinding.h"
#include "LiveStoragePolicy.h"
#include "ItemBindingCache.h"
#include <functional>

namespace AlterEgo::Cache::LiveStorageStore {
namespace L=NativeInventory::LiveStorage;
static_assert(GWL_MAX_ITEMS==4096&&GWL_ITEM_POSITION==1&&GWL_BAG_POSITION==2,
    "Storage coordinate bound changes require an explicit schema revision");
struct Field {
    uint32_t kind=GWL_ITEM_POSITION,container=0,position=0,item=0,quantity=0,capacity=0;
    std::optional<ItemBinding::Facts> binding{};
    bool quantityZero=false;
    bool QuantityKnown()const{return quantity>0||quantityZero||!item;}
};
inline auto Key(const Field& f){return std::make_tuple(f.kind,f.container,f.position);}
inline bool Valid(L::Domain domain,const Field& f){
    if((domain==L::Domain::Materials||domain==L::Domain::Armory)||!*L::Scope(domain)||f.container>=GWL_MAX_ITEMS||f.position>=GWL_MAX_ITEMS||f.capacity>GWL_MAX_ITEMS||
       (f.binding&&(!f.item||!ItemBinding::Valid(*f.binding)))||
       (f.quantityZero&&(f.kind!=GWL_ITEM_POSITION||!f.item||f.quantity)))return false;
    if(f.kind==GWL_ITEM_POSITION)
        return (domain==L::Domain::Bags||!f.container)&&!f.capacity&&(f.item||!f.quantity);
    return f.kind==GWL_BAG_POSITION&&domain==L::Domain::Bags&&!f.container&&!f.quantity&&(f.item||!f.capacity);
}
inline const std::string& Character(L::Domain domain,const CharacterIdentity::Address& a){
    static const std::string none;
    return domain==L::Domain::Bags?a.name:none;
}
inline bool Bound(Database::Connection& db,L::Domain domain,const CharacterIdentity::Address& a){
    return domain!=L::Domain::Materials&&domain!=L::Domain::Armory&&*L::Scope(domain)&&MatchesCharacterBinding(db,a);
}
inline std::optional<std::vector<Field>> Fields(L::Domain domain,const CharacterIdentity::Address& a,const L::Admission& admission){
    if(!*L::Scope(domain)||a.account.empty()||a.name.empty()||
       admission.values.slots.size()+admission.values.containers.size()>GWL_MAX_ITEMS)return {};
    std::vector<Field> out;
    std::set<std::tuple<uint32_t,uint32_t,uint32_t>> keys;
    const auto append=[&](Field f){
        if(!Valid(domain,f)||!keys.insert(Key(f)).second)return false;
        out.push_back(f);return true;
    };
    for(const auto& s:admission.values.slots){
        if(s.account!=a.account||s.character!=Character(domain,a)||s.scope!=L::Scope(domain)||
           s.count<0||s.count>UINT32_MAX||
           (s.liveBinding?(s.binding!=ItemBinding::Current(*s.liveBinding)||s.boundTo!=ItemBinding::Owner(*s.liveBinding)):
               (s.binding!=NativeInventory::Binding::Unknown||!s.boundTo.empty()))||
           s.stat!=-1||s.charges!=-1||!s.upgrades.empty()||!s.infusions.empty()||
           s.bagCapacity||!s.sourceDetails.empty())return {};
        Field f;f.item=s.id;f.quantity=static_cast<uint32_t>(s.count);f.binding=s.liveBinding;f.quantityZero=s.liveQuantityZero;
        if(domain==L::Domain::Bags){
            const auto slash=s.position.find('/');
            if(slash==std::string::npos)return {};
            const auto bag=NativeInventory::PositionIndex(std::string_view(s.position).substr(0,slash));
            const auto slot=NativeInventory::PositionIndex(std::string_view(s.position).substr(slash+1));
            if(!bag||!slot||s.position!=std::to_string(*bag)+"/"+std::to_string(*slot))return {};
            f.container=*bag;f.position=*slot;
        }else{
            const auto slot=NativeInventory::PositionIndex(s.position);
            if(!slot||s.position!=std::to_string(*slot))return {};
            f.position=*slot;
        }
        if(!append(f))return {};
    }
    for(const auto& b:admission.values.containers){
        if((b.item&&!*b.item)||(b.capacity&&!*b.capacity))return {};
        if(!append({GWL_BAG_POSITION,0,b.position,b.item.value_or(0),0,b.capacity.value_or(0),b.liveBinding}))return {};
    }
    return out;
}
inline int64_t ApiWatermark(int64_t success,std::optional<int64_t> exact){
    if(exact)return *exact;
    // Legacy observations lack exact request-start provenance. Use the
    // conservative end of the completion second, not a fabricated exact time.
    if(success<=0)return 0;
    constexpr auto max=(std::numeric_limits<int64_t>::max)();
    return success>(max-999999)/1000000?max:success*1000000+999999;
}
inline int64_t ApiWatermark(Database::Connection& db,const std::string& account,const std::string& scope,const std::string& character){
    auto q=db.Prepare("SELECT s.success,t.observed_us FROM native_inventory_scopes s LEFT JOIN native_inventory_slot_stamps t USING(account,scope,character) WHERE s.account=? AND s.scope=? AND s.character=?");
    q.Bind(1,account);q.Bind(2,scope);q.Bind(3,character);
    if(!q.Step())return 0;
    return ApiWatermark(q.Integer(0),q.IsNull(1)?std::nullopt:std::optional<int64_t>(q.Integer(1)));
}
inline int64_t ApiWatermark(Database::Connection& db,L::Domain domain,const CharacterIdentity::Address& a){
    return ApiWatermark(db,a.account,L::Scope(domain),Character(domain,a));
}
struct Retained {
    Field field;
    int64_t observedUs=0,apiUs=0;
    bool Eligible(int64_t currentReceipt)const{
        return currentReceipt>0&&observedUs==currentReceipt;
    }
};
struct Receipt {
    int64_t stamp=0;
    std::vector<Field> fields;
    bool completePositions=false; // independently qualified and committed as one extent
    // Completeness of submitted writes only; never scope completeness.
    bool Complete(size_t submitted)const{return stamp>0&&submitted>0&&fields.size()==submitted;}
};
inline void ScopeKey(Database::Statement& q,L::Domain domain,const CharacterIdentity::Address& a){
    q.Bind(1,a.account);q.Bind(2,std::string(L::Scope(domain)));q.Bind(3,Character(domain,a));
}
// Same account owner and caller-owned transaction; never touch the API
// snapshot, its attempt/success clocks or the physical-stock index.
inline bool Store(Database::Connection& db,L::Domain domain,const CharacterIdentity::Address& a,
    int64_t stamp,const std::vector<Field>& fields,Receipt* admitted=nullptr,bool completePositions=false){
    if(admitted)*admitted={};
    if(stamp<=0||fields.empty()||fields.size()>GWL_MAX_ITEMS||!Bound(db,domain,a))return false;
    std::set<std::tuple<uint32_t,uint32_t,uint32_t>> keys;
    for(const auto& f:fields)if(!Valid(domain,f)||!keys.insert(Key(f)).second)return false;
    const bool bags=domain==L::Domain::Bags;
    const int64_t binding=bags?a.binding.id:0,revision=bags?a.binding.revision:0;
    {
        auto priorExtent=db.Prepare("SELECT binding_id,binding_revision,observed_us FROM private_live_storage_coverage WHERE account=? AND scope=? AND character=?");
        ScopeKey(priorExtent,domain,a);
        if(priorExtent.Step()){
            if(priorExtent.Integer(0)!=binding||priorExtent.Integer(1)!=revision)return false;
            // A stale reply must not resurrect a coordinate removed by a
            // later independently complete extent.
            if(priorExtent.Integer(2)>=stamp)return true;
        }
    }
    if(completePositions){
        auto newest=db.Prepare("SELECT coalesce(max(observed_us),0) FROM private_live_storage_values WHERE account=? AND scope=? AND character=?");
        ScopeKey(newest,domain,a);
        if(!newest.Step())return false;
        if(newest.Integer(0)>=stamp)completePositions=false;
    }
    auto prior=db.Prepare("SELECT binding_id,binding_revision,observed_us,item_id,quantity,quantity_zero FROM private_live_storage_values WHERE account=? AND scope=? AND character=? AND kind=? AND container=? AND position=?");
    auto parent=db.Prepare("SELECT binding_id,binding_revision,observed_us,item_id,capacity FROM private_live_storage_values "
        "WHERE account=? AND scope=? AND character=? AND kind=2 AND container=0 AND position=?");
    auto pruneChildren=db.Prepare("DELETE FROM private_live_storage_values WHERE account=? AND scope=? AND character=? "
        "AND kind=1 AND container=? AND observed_us<? AND (? OR position>=?) AND binding_id=? AND binding_revision=?");
    auto put=db.Prepare("INSERT INTO private_live_storage_values VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?) "
        "ON CONFLICT(account,scope,character,kind,container,position) DO UPDATE SET observed_us=excluded.observed_us,item_id=excluded.item_id,quantity=excluded.quantity,capacity=excluded.capacity,quantity_zero=excluded.quantity_zero");
    const auto key=[&](Database::Statement& q,const Field& f,int offset){
        ScopeKey(q,domain,a);q.Bind(4+offset,f.kind);q.Bind(5+offset,f.container);q.Bind(6+offset,f.position);
    };
    auto forgetQuantity=db.Prepare("DELETE FROM private_live_storage_quantity_evidence WHERE account=? AND scope=? AND character=? AND kind=? AND container=? AND position=?");
    auto rememberQuantity=db.Prepare("INSERT INTO private_live_storage_quantity_evidence VALUES(?,?,?,?,?,?,?,?,?) "
        "ON CONFLICT(account,scope,character,kind,container,position) DO UPDATE SET item_id=excluded.item_id,quantity=excluded.quantity,observed_us=excluded.observed_us");
    auto forgetBinding=db.Prepare("DELETE FROM private_live_storage_binding WHERE account=? AND scope=? AND character=? AND kind=? AND container=? AND position=?");
    auto putBinding=db.Prepare("INSERT INTO private_live_storage_binding VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?)");
    Receipt result;result.stamp=stamp;
    const auto persist=[&](const Field& f){
        // The parent bag is an independent dependency. A stale child
        // must not reappear after newer container evidence retired it.
        if(bags&&f.kind==GWL_ITEM_POSITION){
            ScopeKey(parent,domain,a);parent.Bind(4,f.container);
            bool staleParent=false,invalidCoordinate=false;
            if(parent.Step()){
                if(parent.Integer(0)!=binding||parent.Integer(1)!=revision)return false;
                staleParent=parent.Integer(2)>stamp;
                invalidCoordinate=parent.Integer(2)==stamp&&
                    (!parent.Integer(3)||(parent.Integer(4)>0&&f.position>=parent.Integer(4)));
            }
            parent.Reset();
            if(invalidCoordinate)return false;
            if(staleParent)return true;
        }
        key(prior,f,0);
        bool stale=false,changedBag=false;
        int64_t priorStamp=0,priorItem=0,priorQuantity=0;
        bool priorQuantityKnown=false;
        if(prior.Step()){
            if(prior.Integer(0)!=binding||prior.Integer(1)!=revision)return false;
            priorStamp=prior.Integer(2);priorItem=prior.Integer(3);priorQuantity=prior.Integer(4);priorQuantityKnown=priorQuantity>0||prior.Integer(5)!=0;
            stale=priorStamp>=stamp;
            changedBag=f.kind==GWL_BAG_POSITION&&priorItem!=f.item;
        }
        prior.Reset();if(stale)return true;
        if(f.kind==GWL_BAG_POSITION){
            // Replacement/explicit empty invalidates old dependent
            // observations; a known capacity can retire out-of-extent
            // coordinates. Neither proves the old items were destroyed.
            // Omitted children of an unchanged bag remain historical.
            const bool replaced=changedBag||!f.item;
            if(replaced||f.capacity){
                ScopeKey(pruneChildren,domain,a);pruneChildren.Bind(4,f.position);
                pruneChildren.Bind(5,stamp);pruneChildren.Bind(6,replaced?1:0);
                pruneChildren.Bind(7,f.capacity);pruneChildren.Bind(8,binding);pruneChildren.Bind(9,revision);
                pruneChildren.Execute();pruneChildren.Reset();
            }
        }
        key(put,f,2);put.Bind(4,binding);put.Bind(5,revision);
        put.Bind(9,stamp);put.Bind(10,f.item);put.Bind(11,f.quantity);put.Bind(12,f.capacity);put.Bind(13,f.quantityZero?1:0);
        put.Execute();put.Reset();
        // Even a same-ID occupant cannot inherit a previous owner.
        key(forgetBinding,f,0);forgetBinding.Execute();forgetBinding.Reset();
        if(f.binding){
            key(putBinding,f,0);putBinding.Bind(7,stamp);putBinding.Bind(8,f.item);
            ItemBindingStore::Bind(putBinding,9,*f.binding);
            putBinding.Execute();putBinding.Reset();
        }
        if(f.kind==GWL_ITEM_POSITION){
            // Known quantity and explicit empty/replacement retire the
            // old dependency. Same-occupant unknown preserves only the
            // last comparable quantity with its own age for historical display.
            if(f.QuantityKnown()||priorItem!=f.item){
                key(forgetQuantity,f,0);forgetQuantity.Execute();forgetQuantity.Reset();
            }
            if(f.item&&!f.QuantityKnown()&&priorStamp>0&&
               (priorItem!=f.item||priorQuantityKnown)){
                key(rememberQuantity,f,0);rememberQuantity.Bind(7,f.item);
                if(priorItem==f.item)rememberQuantity.Bind(8,priorQuantity);
                else rememberQuantity.BindNull(8); // old occupant cannot donate a quantity
                rememberQuantity.Bind(9,priorStamp);rememberQuantity.Execute();rememberQuantity.Reset();
            }
        }
        result.fields.push_back(f);return true;
    };
    // Parent changes and same-reply children form one transaction.
    // Process parents first, independent of wire/field order.
    for(const auto& f:fields)if(f.kind==GWL_BAG_POSITION&&!persist(f))return false;
    for(const auto& f:fields)if(f.kind==GWL_ITEM_POSITION&&!persist(f))return false;
    if(completePositions&&result.Complete(fields.size())){
        // The complete extent establishes removal of older out-of-extent
        // evidence. No synthetic empty position is written. Preserve a
        // separate negative-evidence watermark for future API reconciliation.
        auto prune=db.Prepare("DELETE FROM private_live_storage_values WHERE account=? AND scope=? AND character=? AND observed_us<?");
        ScopeKey(prune,domain,a);prune.Bind(4,stamp);prune.Execute();
        auto mark=db.Prepare("INSERT INTO private_live_storage_coverage VALUES(?,?,?,?,?,?,?) "
            "ON CONFLICT(account,scope,character) DO UPDATE SET binding_id=excluded.binding_id,binding_revision=excluded.binding_revision,observed_us=excluded.observed_us,positions=excluded.positions");
        ScopeKey(mark,domain,a);mark.Bind(4,binding);mark.Bind(5,revision);mark.Bind(6,stamp);
        mark.Bind(7,static_cast<int64_t>(fields.size()));mark.Execute();
        result.completePositions=true;
    }
    // Even the union of historical positions must remain bounded. Reject
    // inconsistent geometry instead of growing storage without limit.
    auto count=db.Prepare("SELECT count(*) FROM private_live_storage_values WHERE account=? AND scope=? AND character=?");
    ScopeKey(count,domain,a);
    if(!count.Step()||count.Integer(0)>GWL_MAX_ITEMS)return false;
    if(admitted)*admitted=std::move(result);
    return true;
}
inline Receipt Capture(const std::string& root,L::Domain domain,const CharacterIdentity::Address& a,
    int64_t stamp,const L::Admission& admission,const std::function<bool()>& stillCurrent){
    try{
        if(root.empty()||!stillCurrent||!stillCurrent())return {};
        const auto fields=Fields(domain,a,admission);
        if(!fields||fields->empty())return {};
        std::lock_guard<std::mutex> lock(AccountCacheMutex());
        const auto path=Storage::Paths(root).AccountCache();
        std::filesystem::create_directories(path.parent_path());
        return WithAccountCache(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db)->Receipt{
            Database::Transaction tx(db);Receipt receipt;
            if(!stillCurrent()||!Store(db,domain,a,stamp,*fields,&receipt,admission.completePositions)||!stillCurrent())return {};
            tx.Commit();return receipt;
        });
    }catch(...){return {};}
}
// Caller owns the account connection/read transaction. No retained row alone
// can establish present gameplay eligibility.
inline std::vector<Retained> Read(Database::Connection& db,L::Domain domain,const CharacterIdentity::Address& a){
    if(!Bound(db,domain,a))return {};
    const bool bags=domain==L::Domain::Bags;
    const auto api=ApiWatermark(db,domain,a);
    auto q=db.Prepare("SELECT l.kind,l.container,l.position,l.item_id,l.quantity,l.capacity,l.observed_us,"
        "b.observed_us,b.account_bound,b.character_bound,b.acquire_policy,b.use_policy,b.owner,l.quantity_zero "
        "FROM private_live_storage_values l LEFT JOIN private_live_storage_binding b "
        "ON b.account=l.account AND b.scope=l.scope AND b.character=l.character AND b.kind=l.kind AND b.container=l.container "
        "AND b.position=l.position AND b.item_id=l.item_id AND b.observed_us=l.observed_us "
        "WHERE l.account=? AND l.scope=? AND l.character=? AND l.binding_id=? AND l.binding_revision=? ORDER BY l.kind,l.container,l.position");
    ScopeKey(q,domain,a);q.Bind(4,bags?a.binding.id:0);q.Bind(5,bags?a.binding.revision:0);
    std::vector<Retained> out;
    while(q.Step()){
        Field f{static_cast<uint32_t>(q.Integer(0)),static_cast<uint32_t>(q.Integer(1)),static_cast<uint32_t>(q.Integer(2)),
            static_cast<uint32_t>(q.Integer(3)),static_cast<uint32_t>(q.Integer(4)),static_cast<uint32_t>(q.Integer(5))};
        const auto stamp=q.Integer(6);f.binding=ItemBindingStore::Read(q,7);f.quantityZero=q.Integer(13)!=0;
        if(!Valid(domain,f)||stamp<=0||out.size()>=GWL_MAX_ITEMS)throw std::runtime_error("Invalid retained storage observation");
        out.push_back({f,stamp,api});
    }
    return out;
}
// Project qualified occupied and explicitly empty positions from the same private read
// transaction. An older API snapshot never donates binding or instance
// metadata to a different occupant. Current receipt checks are host-owned.
inline void AppendItemEvidence(Database::Connection& db,std::vector<NativeInventory::LiveItemEvidence>& out){
    auto q=db.Prepare(
        "SELECT l.account,l.scope,l.character,l.kind,l.container,l.position,l.item_id,l.quantity,l.capacity,l.observed_us,"
        "m.success,t.observed_us,b.observed_us,b.account_bound,b.character_bound,b.acquire_policy,b.use_policy,b.owner,"
        "e.quantity,e.observed_us,l.quantity_zero FROM private_live_storage_values l "
        "LEFT JOIN private_live_storage_quantity_evidence e ON e.account=l.account AND e.scope=l.scope AND e.character=l.character "
        "AND e.kind=l.kind AND e.container=l.container AND e.position=l.position AND e.item_id=l.item_id AND e.observed_us<l.observed_us "
        "LEFT JOIN private_live_storage_binding b ON b.account=l.account AND b.scope=l.scope AND b.character=l.character "
        "AND b.kind=l.kind AND b.container=l.container AND b.position=l.position AND b.item_id=l.item_id AND b.observed_us=l.observed_us "
        "LEFT JOIN native_inventory_scopes m ON m.account=l.account AND m.scope=l.scope AND m.character=l.character "
        "LEFT JOIN native_inventory_slot_stamps t ON t.account=l.account AND t.scope=l.scope AND t.character=l.character "
        "LEFT JOIN cache_character_bindings c ON c.account=l.account AND c.name=l.character "
        "WHERE (l.scope<>'Bags' OR (c.local_id=l.binding_id AND c.binding_revision=l.binding_revision))");
    while(q.Step()){
        const auto stamp=q.Integer(9);
        const auto api=ApiWatermark(q.IsNull(10)?0:q.Integer(10),q.IsNull(11)?std::nullopt:std::optional<int64_t>(q.Integer(11)));
        NativeInventory::Slot slot;
        slot.account=q.Text(0);slot.scope=q.Text(1);slot.character=q.Text(2);
        Field f{static_cast<uint32_t>(q.Integer(3)),static_cast<uint32_t>(q.Integer(4)),static_cast<uint32_t>(q.Integer(5)),
            static_cast<uint32_t>(q.Integer(6)),static_cast<uint32_t>(q.Integer(7)),static_cast<uint32_t>(q.Integer(8))};
        f.binding=ItemBindingStore::Read(q,12);f.quantityZero=q.Integer(20)!=0;
        const auto domain=slot.scope=="Bags"?L::Domain::Bags:slot.scope=="Bank"?L::Domain::Bank:L::Domain::Shared;
        if(!Valid(domain,f))throw std::runtime_error("Invalid Live item evidence");
        if(f.kind==GWL_BAG_POSITION&&!f.item){
            slot.position=std::string(NativeInventory::EquippedBagPrefix)+std::to_string(f.position);
        }else if(f.kind==GWL_BAG_POSITION){
            NativeInventory::BagContainer bag;bag.position=f.position;bag.item=f.item;
            if(f.capacity)bag.capacity=f.capacity;
            slot=NativeInventory::EquippedBagSlot(slot.account,slot.character,bag);
        }else{
            slot.position=domain==L::Domain::Bags?std::to_string(f.container)+"/"+std::to_string(f.position):std::to_string(f.position);
            slot.id=f.item;slot.count=f.quantity;slot.liveQuantityZero=f.quantityZero;
        }
        if(f.binding)NativeInventory::ApplyBinding(slot,*f.binding);
        NativeInventory::LiveItemEvidence evidence{std::move(slot),stamp};
        evidence.apiUs=api;
        if(f.kind==GWL_ITEM_POSITION&&f.item&&!f.QuantityKnown()&&!q.IsNull(18)){
            evidence.priorCount=q.Integer(18);evidence.priorCountUs=q.Integer(19);
        }
        out.push_back(std::move(evidence));
    }
}
// Durable positional coverage, independently identity-qualified in the
// same transaction as the actual observations. API activity is separate.
inline void AppendBagExtents(Database::Connection& db,std::map<NativeInventory::BagOwner,std::pair<int64_t,size_t>>& out){
    auto q=db.Prepare(
        "SELECT e.account,e.character,e.observed_us,e.positions "
        "FROM private_live_storage_coverage e JOIN cache_character_bindings c "
        "ON c.account=e.account AND c.name=e.character AND c.local_id=e.binding_id AND c.binding_revision=e.binding_revision "
        "WHERE e.scope='Bags'");
    while(q.Step()){
        const auto stamp=q.Integer(2),count=q.Integer(3);
        if(stamp<=0||count<0||count>GWL_MAX_ITEMS)continue;
        out.emplace(NativeInventory::BagOwner{q.Text(0),q.Text(1)},std::make_pair(stamp,static_cast<size_t>(count)));
    }
}
// Protective evidence is not current Live coverage. A newer verified
// contradiction to retained API stock remains relevant until a newer API
// snapshot or newer comparable Live observation resolves it. Never mix
// incomplete positional counts with API counts, including installed sockets.
using ConflictKey=std::tuple<std::string,std::string,std::string>;
using ItemConflictKey=std::tuple<std::string,std::string,std::string,uint32_t>;
inline std::set<ConflictKey> ReadConflicts(Database::Connection& db,
    std::set<ItemConflictKey>* items=nullptr,std::set<ConflictKey>* structural=nullptr,
    std::map<ItemConflictKey,std::set<std::string>>* coordinates=nullptr){
    std::set<ConflictKey> conflicts;
    // Only absence or an established capacity excludes child coordinates.
    std::map<std::tuple<std::string,std::string,int64_t>,uint32_t> affectedBags;
    std::set<std::tuple<std::string,std::string,std::string,std::string>> affectedParents;
    const auto markItem=[&](const ConflictKey& key,int64_t id,const std::string& position){
        conflicts.insert(key);
        if(id<=0||id>UINT32_MAX)return;
        const ItemConflictKey item{std::get<0>(key),std::get<1>(key),std::get<2>(key),static_cast<uint32_t>(id)};
        if(items)items->insert(item);
        if(coordinates)(*coordinates)[item].insert(position);
    };
    const auto excludeBag=[&](const ConflictKey& key,int64_t position,uint32_t capacity){
        affectedBags.insert_or_assign({std::get<0>(key),std::get<2>(key),position},capacity);
    };
    const auto markStructural=[&](const ConflictKey& key){
        conflicts.insert(key);
        if(structural)structural->insert(key);
    };
    auto q=db.Prepare(
        "SELECT l.account,l.scope,l.character,l.kind,l.item_id,l.quantity,l.capacity,l.observed_us,"
        "m.success,t.observed_us,s.position,s.item_id,s.quantity,b.position,b.item_id,b.capacity,e.quantity,e.observed_us,l.position,l.quantity_zero "
        "FROM private_live_storage_values l "
        "JOIN native_inventory_scopes m ON m.account=l.account AND m.scope=l.scope AND m.character=l.character "
        "LEFT JOIN native_inventory_slot_stamps t ON t.account=l.account AND t.scope=l.scope AND t.character=l.character "
        "LEFT JOIN cache_character_bindings c ON c.account=l.account AND c.name=l.character "
        "LEFT JOIN native_inventory_slots s ON l.kind=1 AND s.account=l.account AND s.scope=l.scope AND s.character=l.character "
        "AND s.position=CASE WHEN l.scope='Bags' THEN CAST(l.container AS TEXT)||'/'||CAST(l.position AS TEXT) ELSE CAST(l.position AS TEXT) END "
        "LEFT JOIN native_character_bags b ON l.kind=2 AND b.account=l.account AND b.character=l.character AND b.position=l.position "
        "LEFT JOIN private_live_storage_quantity_evidence e ON e.account=l.account AND e.scope=l.scope AND e.character=l.character "
        "AND e.kind=l.kind AND e.container=l.container AND e.position=l.position AND e.item_id=l.item_id AND e.observed_us<l.observed_us "
        "WHERE m.success>0 AND (l.scope<>'Bags' OR (c.local_id=l.binding_id AND c.binding_revision=l.binding_revision))");
    while(q.Step()){
        const auto api=ApiWatermark(q.Integer(8),q.IsNull(9)?std::nullopt:std::optional<int64_t>(q.Integer(9)));
        if(!RefreshEngine::PreferInGame(q.Integer(7),api))continue;
        const auto kind=q.Integer(3),item=q.Integer(4),quantity=q.Integer(5),capacity=q.Integer(6);
        bool conflict=false;
        if(kind==GWL_ITEM_POSITION&&!q.IsNull(10)){
            // Missing API positions and zero-count named placeholders do not
            // establish comparable occupancy. Explicit API null is empty.
            const auto apiItem=q.IsNull(11)?0:q.Integer(11),apiQuantity=q.Integer(12);
            if((apiItem==0&&apiQuantity==0)||(apiItem>0&&apiQuantity>0)){
                const bool quantityKnown=quantity>0||q.Integer(19)!=0||!item;
                conflict=item!=apiItem||(quantityKnown&&quantity!=apiQuantity);
                // Only protective evidence newer than the API watermark
                // survives. A current unknown cannot resolve it. NULL means
                // a new occupant with no comparable quantity after a change.
                if(!conflict&&item>0&&!quantityKnown&&!q.IsNull(17)&&RefreshEngine::PreferInGame(q.Integer(17),api))
                    conflict=q.IsNull(16)||q.Integer(16)!=apiQuantity;
            }
        }else if(kind==GWL_BAG_POSITION&&!q.IsNull(13)){
            const auto apiItem=q.IsNull(14)?0:q.Integer(14);
            conflict=item!=apiItem||(item>0&&capacity>0&&!q.IsNull(15)&&capacity!=q.Integer(15));
        }
        const ConflictKey key{q.Text(0),q.Text(1),q.Text(2)};
        if(kind==GWL_BAG_POSITION&&(!item||(capacity>0&&capacity<=UINT32_MAX)))
            excludeBag(key,q.Integer(18),item?static_cast<uint32_t>(capacity):0);
        if(conflict){
            const auto position=kind==GWL_ITEM_POSITION?q.Text(10):"@bag/"+std::to_string(q.Integer(18));
            markItem(key,item,position);
            markItem(key,kind==GWL_ITEM_POSITION?q.Integer(11):q.Integer(14),position);
            if(kind==GWL_ITEM_POSITION&&!q.IsNull(10))
                affectedParents.emplace(q.Text(0),q.Text(1),q.Text(2),q.Text(10));
        }
    }
    // A complete newer extent can also contradict an older occupied API
    // coordinate that no longer exists. This is protective evidence after
    // receipt expiry/restart, not a positive Live observation. A subsequent
    // comparable Live position may resolve that coordinate.
    auto extents=db.Prepare(
        "SELECT e.account,e.scope,e.character,e.binding_id,e.binding_revision,e.observed_us,e.positions,m.success,t.observed_us "
        "FROM private_live_storage_coverage e "
        "JOIN native_inventory_scopes m USING(account,scope,character) "
        "LEFT JOIN native_inventory_slot_stamps t USING(account,scope,character) "
        "LEFT JOIN cache_character_bindings c ON c.account=e.account AND c.name=e.character "
        "WHERE m.success>0 AND (e.scope<>'Bags' OR (c.local_id=e.binding_id AND c.binding_revision=e.binding_revision))");
    auto live=db.Prepare("SELECT kind,container,position FROM private_live_storage_values WHERE account=? AND scope=? AND character=? "
        "AND binding_id=? AND binding_revision=? AND observed_us>=?");
    auto slots=db.Prepare("SELECT position,item_id FROM native_inventory_slots WHERE account=? AND scope=? AND character=? "
        "AND item_id IS NOT NULL AND quantity>0 AND substr(position,1,1)<>'@'");
    auto bags=db.Prepare("SELECT position,item_id FROM native_character_bags WHERE account=? AND character=? AND item_id IS NOT NULL");
    while(extents.Step()){
        const auto api=ApiWatermark(extents.Integer(7),extents.IsNull(8)?std::nullopt:std::optional<int64_t>(extents.Integer(8)));
        if(!RefreshEngine::PreferInGame(extents.Integer(5),api))continue;
        const auto account=extents.Text(0),scope=extents.Text(1),character=extents.Text(2);
        const ConflictKey key{account,scope,character};
        const auto bindScope=[&](Database::Statement& q){q.Bind(1,account);q.Bind(2,scope);q.Bind(3,character);};
        // One bounded coordinate index per relevant extent, not a scan
        // of all Live positions for every API position.
        std::set<std::string> positions;
        std::set<int64_t> containers;
        bindScope(live);live.Bind(4,extents.Integer(3));live.Bind(5,extents.Integer(4));live.Bind(6,extents.Integer(5));
        while(live.Step()){
            if(live.Integer(0)==GWL_BAG_POSITION)containers.insert(live.Integer(2));
            else positions.insert(scope=="Bags"?std::to_string(live.Integer(1))+"/"+std::to_string(live.Integer(2)):std::to_string(live.Integer(2)));
        }
        live.Reset();
        // A broken retained extent is structural. A valid smaller extent
        // only contradicts the formerly occupied coordinates it removes.
        if(positions.size()+containers.size()<static_cast<size_t>(extents.Integer(6))){
            markStructural(key);continue;
        }
        bindScope(slots);
        while(slots.Step())if(!positions.count(slots.Text(0))){
            markItem(key,slots.Integer(1),slots.Text(0));affectedParents.emplace(account,scope,character,slots.Text(0));
        }
        slots.Reset();
        if(scope=="Bags"){
            bags.Bind(1,account);bags.Bind(2,character);
            while(bags.Step())if(!containers.count(bags.Integer(0))){
                markItem(key,bags.Integer(1),"@bag/"+std::to_string(bags.Integer(0)));excludeBag(key,bags.Integer(0),0);
            }
            bags.Reset();
        }
    }
    // Installed sockets depend on the API occupant of their coordinate.
    if(items&&!affectedParents.empty()){
        auto sockets=db.Prepare("SELECT item_id,position FROM native_inventory_slots WHERE account=? AND scope=? AND character=? "
            "AND item_id IS NOT NULL AND quantity>0 AND position LIKE ?");
        for(const auto& [account,scope,character,position]:affectedParents){
            const ConflictKey key{account,scope,character};
            sockets.Bind(1,account);sockets.Bind(2,scope);sockets.Bind(3,character);sockets.Bind(4,"@installed/%/"+position);
            while(sockets.Step())markItem(key,sockets.Integer(0),sockets.Text(1));
            sockets.Reset();
        }
    }
    // Only explicitly excluded bag coordinates contradict retained contents.
    // Include dependent sockets, but preserve valid positions within capacity.
    if(items&&!affectedBags.empty()){
        auto contents=db.Prepare("SELECT item_id,position FROM native_inventory_slots WHERE account=? AND scope='Bags' AND character=? "
            "AND item_id IS NOT NULL AND quantity>0 AND (position LIKE ? OR position LIKE ?)");
        for(const auto& [bag,capacity]:affectedBags){
            const auto& [account,character,position]=bag;
            const ConflictKey key{account,"Bags",character};
            const auto prefix=std::to_string(position)+"/%";
            contents.Bind(1,account);contents.Bind(2,character);contents.Bind(3,prefix);contents.Bind(4,"@installed/%/"+prefix);
            while(contents.Step()){
                NativeInventory::Slot slot;slot.scope="Bags";slot.position=contents.Text(1);
                const auto parent=NativeInventory::StorageParentPosition(slot);
                if(parent&&position>=0&&position<UINT32_MAX&&
                    NativeInventory::BagExcludesPosition(*parent,static_cast<uint32_t>(position),capacity))
                    markItem(key,contents.Integer(0),slot.position);
            }
            contents.Reset();
        }
    }
    return conflicts;
}

}
