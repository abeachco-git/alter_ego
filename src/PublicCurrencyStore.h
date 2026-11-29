#pragma once
#include "ReferenceMetadataCache.h"
#include "NativeInventoryCore.h"
namespace AlterEgo::NativeInventory {
// Shared canonical writer. Caller owns the transaction.
inline void StoreCurrencyRows(Database::Connection& db,const Json& j,int64_t stamp){
    if(!j.is_array()||j.empty()||stamp<=0)throw std::runtime_error("Invalid currency definitions");
    auto q=db.Prepare("INSERT INTO native_currencies(id,name,description,sort_order,icon,icon_known) VALUES(?,?,?,?,?,1) ON CONFLICT(id) DO UPDATE SET name=excluded.name,description=excluded.description,sort_order=excluded.sort_order,icon=CASE WHEN excluded.icon<>'' THEN excluded.icon ELSE native_currencies.icon END,icon_known=1");
    auto watermark=db.Prepare(Cache::RecordWatermarkSql);std::set<uint32_t> seen;
    for(const auto& r:j){
        const auto id=ItemId(r.at("id"));const auto name=r.at("name").get<std::string>();
        if(!seen.insert(id).second)throw std::runtime_error("Invalid currency definition");
        const auto description=r.value("description",std::string{}),icon=r.value("icon",std::string{});
        const auto order=Cache::ReferenceInteger(r,"order");
        if(!Cache::ClaimRecordWatermark(watermark,"native_currencies",id,stamp))continue;
        q.Bind(1,id);q.Bind(2,name);q.Bind(3,description);
        q.Bind(4,order);q.Bind(5,icon);q.Execute();q.Reset();
    }
}
}
