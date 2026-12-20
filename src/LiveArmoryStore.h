#pragma once
#include "NativeInventoryStore.h"
#include "LiveStorageStore.h"
namespace AlterEgo::Cache::LiveArmoryStore {
// Source-local, monotonic account facts. A complete membership supersedes
// older missing members; a partial reply does not remove them. Preserve a
// prior known quantity separately when the current member quantity is unknown.
inline bool Store(Database::Connection& db,const CharacterIdentity::Address& address,int64_t stamp,
    GWL_Status status,const std::vector<GWL_ArmoryRow>& rows){
    if(stamp<=0||rows.size()>GWL_MAX_ARMORY_ROWS||
       !gwl_contract::armory_rows(status,rows.data(),static_cast<uint32_t>(rows.size()))||
       !MatchesCharacterBinding(db,address))return false;
    auto latest=db.Prepare("SELECT latest_us FROM private_live_armory_extent WHERE account=?");
    latest.Bind(1,address.account);
    if(latest.Step()&&latest.Integer(0)>=stamp)return false;
    auto extent=db.Prepare("INSERT INTO private_live_armory_extent VALUES(?,?,?) "
        "ON CONFLICT(account) DO UPDATE SET latest_us=excluded.latest_us,"
        "complete_us=CASE WHEN excluded.complete_us>0 THEN excluded.complete_us ELSE private_live_armory_extent.complete_us END");
    extent.Bind(1,address.account);extent.Bind(2,stamp);extent.Bind(3,status==GWL_OK?stamp:int64_t{0});extent.Execute();
    auto put=db.Prepare("INSERT INTO private_live_armory_members VALUES(?,?,?,?,?) "
        "ON CONFLICT(account,item_id) DO UPDATE SET member_us=excluded.member_us,"
        "quantity=COALESCE(excluded.quantity,private_live_armory_members.quantity),"
        "quantity_us=CASE WHEN excluded.quantity_us>0 THEN excluded.quantity_us ELSE private_live_armory_members.quantity_us END");
    for(const auto& row:rows){
        put.Bind(1,address.account);put.Bind(2,row.item_id);put.Bind(3,stamp);
        if(row.unlocked.state==GWL_VALUE_KNOWN){put.Bind(4,row.unlocked.value);put.Bind(5,stamp);}
        else {put.BindNull(4);put.Bind(5,int64_t{0});}
        put.Execute();put.Reset();
    }
    if(status==GWL_OK){
        auto prune=db.Prepare("DELETE FROM private_live_armory_members WHERE account=? AND member_us<?");
        prune.Bind(1,address.account);prune.Bind(2,stamp);prune.Execute();
    }
    return true;
}
inline bool Capture(const std::string& root,const CharacterIdentity::Address& address,int64_t stamp,
    GWL_Status status,const std::vector<GWL_ArmoryRow>& rows,const std::function<bool()>& stillCurrent){
    try{
        if(root.empty()||!stillCurrent||!stillCurrent())return false;
        std::lock_guard<std::mutex> lock(AccountCacheMutex());
        const auto path=Storage::Paths(root).AccountCache();
        std::filesystem::create_directories(path.parent_path());
        return WithAccountCache(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db){
            Database::Transaction tx(db);
            if(!stillCurrent()||!Store(db,address,stamp,status,rows)||!stillCurrent())return false;
            tx.Commit();return true;
        });
    }catch(...){return false;}
}
inline void Read(Database::Connection& db,std::map<std::string,NativeInventory::ArmorySnapshot>& out){
    auto extents=db.Prepare("SELECT account,latest_us,complete_us FROM private_live_armory_extent");
    while(extents.Step()){
        auto& s=out[extents.Text(0)];s.latestUs=extents.Integer(1);s.completeUs=extents.Integer(2);
    }
    auto rows=db.Prepare("SELECT account,item_id,member_us,quantity,quantity_us FROM private_live_armory_members");
    while(rows.Step()){
        const auto account=rows.Text(0);
        const auto id=static_cast<uint32_t>(rows.Integer(1));
        auto& m=out.at(account).members[id];m.memberUs=rows.Integer(2);m.quantityUs=rows.Integer(4);
        auto& slot=m.row.slot;slot.account=account;slot.scope="Legendary Armory";slot.id=id;
        slot.position=std::to_string(id);slot.binding=NativeInventory::Binding::Account;
        if(!rows.IsNull(3))slot.count=rows.Integer(3);
        m.row.captured=m.quantityUs/RefreshEngine::MicrosPerSecond;
    }
}
}
