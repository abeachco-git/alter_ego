#pragma once
#include "LiveMaterialsPolicy.h"
#include "LiveStorageStore.h"

namespace AlterEgo::Cache::LiveMaterialsStore {
namespace M=NativeInventory::LiveMaterials;
namespace S=LiveStorageStore;
inline bool Store(Database::Connection& db,const CharacterIdentity::Address& address,int64_t stamp,
    const M::Quantities& values,bool* changed=nullptr){
    if(changed)*changed=false;
    if(stamp<=0||values.empty()||values.size()>GWL_MAX_ITEMS||!MatchesCharacterBinding(db,address))return false;
    for(const auto& [id,quantity]:values)if(!id||quantity<0)return false;
    if(S::ApiWatermark(db,address.account,"Materials","")>=stamp)return true;
    auto put=db.Prepare("INSERT INTO private_live_material_values VALUES(?,?,?,?) "
        "ON CONFLICT(account,item_id) DO UPDATE SET quantity=excluded.quantity,observed_us=excluded.observed_us "
        "WHERE excluded.observed_us>private_live_material_values.observed_us");
    bool wrote=false;
    for(const auto& [id,quantity]:values){
        put.Bind(1,address.account);put.Bind(2,id);put.Bind(3,quantity);put.Bind(4,stamp);
        put.Execute();put.Reset();wrote=wrote||db.Scalar("SELECT changes()")>0;
    }
    auto count=db.Prepare("SELECT count(*) FROM private_live_material_values WHERE account=?");
    count.Bind(1,address.account);
    if(!count.Step()||count.Integer(0)>GWL_MAX_ITEMS)return false;
    if(changed)*changed=wrote;
    return true;
}
inline bool Capture(const std::string& root,const CharacterIdentity::Address& address,int64_t stamp,
    const M::Quantities& values,const std::function<bool()>& stillCurrent){
    try{
        if(root.empty()||!stillCurrent||!stillCurrent()||values.empty())return false;
        std::lock_guard<std::mutex> lock(AccountCacheMutex());
        const auto path=Storage::Paths(root).AccountCache();
        std::filesystem::create_directories(path.parent_path());
        return WithAccountCache(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db){
            Database::Transaction tx(db);bool changed=false;
            if(!stillCurrent()||!Store(db,address,stamp,values,&changed)||!stillCurrent())return false;
            tx.Commit();return changed;
        });
    }catch(...){return false;}
}
inline void AppendItemEvidence(Database::Connection& db,std::vector<NativeInventory::LiveItemEvidence>& out){
    auto q=db.Prepare(
        "SELECT l.account,l.item_id,l.quantity,l.observed_us,m.success,t.observed_us,COALESCE(a.n,0) "
        "FROM private_live_material_values l "
        "LEFT JOIN (SELECT account,item_id,count(*) AS n FROM native_inventory_slots "
        "WHERE scope='Materials' AND character='' GROUP BY account,item_id) a "
        "ON a.account=l.account AND a.item_id=l.item_id "
        "LEFT JOIN native_inventory_scopes m ON m.account=l.account AND m.scope='Materials' AND m.character='' "
        "LEFT JOIN native_inventory_slot_stamps t ON t.account=m.account AND t.scope=m.scope AND t.character=m.character");
    while(q.Step()){
        const auto stamp=q.Integer(3);
        const auto api=S::ApiWatermark(q.IsNull(4)?0:q.Integer(4),q.IsNull(5)?std::nullopt:std::optional<int64_t>(q.Integer(5)));
        if(stamp<=api)continue;
        NativeInventory::Slot slot;slot.account=q.Text(0);slot.scope="Materials";
        slot.id=static_cast<uint32_t>(q.Integer(1));slot.count=q.Integer(2);
        slot.position=std::to_string(slot.id);
        NativeInventory::LiveItemEvidence evidence{std::move(slot),stamp};
        evidence.materialComparable=q.Integer(6)<=1;
        out.push_back(std::move(evidence));
    }
}
// The same private snapshot as canonical Inventory. A unique explicit
// API material entry is comparable regardless of the source's array order.
// Absent or duplicate API entries are not evidence of zero.
inline void AddConflicts(Database::Connection& db,std::set<std::pair<std::string,uint32_t>>& conflicts){
    auto q=db.Prepare(
        "SELECT l.account,l.item_id,l.quantity,l.observed_us,m.success,t.observed_us,min(s.quantity),count(*) "
        "FROM private_live_material_values l "
        "JOIN native_inventory_scopes m ON m.account=l.account AND m.scope='Materials' AND m.character='' "
        "LEFT JOIN native_inventory_slot_stamps t ON t.account=m.account AND t.scope=m.scope AND t.character=m.character "
        "JOIN native_inventory_slots s ON s.account=m.account AND s.scope=m.scope AND s.character=m.character AND s.item_id=l.item_id "
        "WHERE m.success>0 GROUP BY l.account,l.item_id HAVING count(*)=1");
    while(q.Step()){
        const auto api=S::ApiWatermark(q.Integer(4),q.IsNull(5)?std::nullopt:std::optional<int64_t>(q.Integer(5)));
        if(q.Integer(3)>api&&q.Integer(2)!=q.Integer(6))
            conflicts.emplace(q.Text(0),static_cast<uint32_t>(q.Integer(1)));
    }
}
}
