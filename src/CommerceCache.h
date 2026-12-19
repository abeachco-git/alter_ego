#pragma once
#include "AchievementCatalogCache.h"
#include "ItemMetadataCache.h"

namespace AlterEgo::Cache {
// Public candidate definitions only. Market observations are owned by
// Market::Store and never read/written in this transaction.
// Caller owns the transaction and verified source timestamp.
inline void StoreCommerceMapping(Database::Connection& db,const Json& data,int64_t stamp,
                                 const ItemRequestStamps* nameStamps=nullptr,Json* canonicalNames=nullptr){
    if(stamp<=0)throw std::runtime_error("Invalid mapping stamp");
    if(data.value("version",0)!=2||!data.at("skins").is_object()||data.at("skins").empty()||
       !data.at("names").is_object()||!data.at("vendors").is_object())throw std::runtime_error("Invalid Commerce mapping");
    // Candidate changes affect only the derived quote, not exact item observations.
    db.Exec("DELETE FROM commerce_skin_items; DELETE FROM commerce_item_name_ids; DELETE FROM commerce_vendor_prices;");
    auto skin=db.Prepare("INSERT INTO commerce_skin_items VALUES(?,?,?)");
    auto name=db.Prepare("INSERT INTO commerce_item_name_ids VALUES(?)");
    auto canonical=db.Prepare(kUpsertItemName);
    auto vendor=db.Prepare("INSERT INTO commerce_vendor_prices VALUES(?,?)");
    for(const auto& [key,ids]:data.at("skins").items()) {
        if(!ids.is_array())throw std::runtime_error("Invalid skin item mapping");
        const auto id=CatalogId(key);int n=0;
        for(const auto& item:ids) {
            skin.Bind(1,id);skin.Bind(2,item.get<uint32_t>());skin.Bind(3,n++);
            skin.Execute();skin.Reset();
        }
    }
    for(const auto& [key,v]:data.at("names").items()) {
        const auto id=CatalogId(key);
        int64_t observedUs=0;
        if(nameStamps){const auto observed=nameStamps->find(id);if(observed!=nameStamps->end()){observedUs=observed->second;if(observedUs<=0)throw std::runtime_error("Invalid Commerce name request stamp");}}
        PutCanonicalItemName(canonical,id,v.get<std::string>(),observedUs);
        name.Bind(1,id);name.Execute();name.Reset();
    }
    for(const auto& [key,v]:data.at("vendors").items()) {
        vendor.Bind(1,CatalogId(key));vendor.Bind(2,v.get<int>());vendor.Execute();vendor.Reset();
    }

    if(canonicalNames){
        *canonicalNames=Json::object();
        auto committed=db.Prepare("SELECT i.id,i.name FROM commerce_item_name_ids m JOIN reference_items i ON i.id=m.item_id");
        while(committed.Step())(*canonicalNames)[std::to_string(committed.Integer(0))]=committed.Text(1);
    }
    auto fresh=db.Prepare("INSERT INTO reference_freshness VALUES(?,?) ON CONFLICT(dataset) DO UPDATE SET saved_at=excluded.saved_at");
    fresh.Bind(1,std::string("commerce_item_map"));fresh.Bind(2,stamp);fresh.Execute();
}
inline bool WriteCommerceMapping(const std::string& root,const Json& data,
                                 const ItemRequestStamps* nameStamps=nullptr,Json* canonicalNames=nullptr) {
    if(root.empty()||!data.is_object())return false;
    try {
        std::lock_guard<std::mutex> lock(PublicCacheMutex());
        const auto path=Storage::Paths(root).PublicCache();
        std::filesystem::create_directories(path.parent_path());
        return WithPublicCache(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db)->bool{
            Database::Transaction tx(db);
            Json committed;
            StoreCommerceMapping(db,data,std::chrono::duration_cast<std::chrono::seconds>(
                std::chrono::system_clock::now().time_since_epoch()).count(),nameStamps,canonicalNames?&committed:nullptr);
            tx.Commit();if(canonicalNames)*canonicalNames=std::move(committed);return true;
        });
    } catch(...) {return false;}
}
// Shared canonical SQL projection for startup and compatible seed import.
template<class Skin,class Name,class Vendor>
inline void VisitCommerceMappingRows(Database::Connection& db,Skin skinRow,Name nameRow,Vendor vendorRow) {
    auto skin=db.Prepare("SELECT skin_id,item_id FROM commerce_skin_items ORDER BY skin_id,ordinal");
    while(skin.Step())skinRow(skin.Integer(0),skin.Integer(1));
    auto name=db.Prepare("SELECT i.id,i.name FROM commerce_item_name_ids m JOIN reference_items i ON i.id=m.item_id");
    while(name.Step())nameRow(name.Integer(0),name.Text(1));
    auto vendor=db.Prepare("SELECT skin_id,copper FROM commerce_vendor_prices");
    while(vendor.Step())vendorRow(vendor.Integer(0),vendor.Integer(1));
}
inline bool HasCommerceMapping(Database::Connection& db) {
    auto fresh=db.Prepare("SELECT saved_at FROM reference_freshness WHERE dataset='commerce_item_map'");
    return fresh.Step();
}
inline Json ReadCommerceMappingRows(Database::Connection& db){
    Json out={{"version",2},{"skins",Json::object()},{"names",Json::object()},{"vendors",Json::object()}};
    VisitCommerceMappingRows(db,[&](int64_t skin,int64_t item){
        out["skins"][std::to_string(skin)].push_back(item);
    },[&](int64_t id,std::string name){
        out["names"][std::to_string(id)]=std::move(name);
    },[&](int64_t skin,int64_t copper){
        out["vendors"][std::to_string(skin)]=copper;
    });
    return out;
}
inline std::optional<Json> ReadCommerceMapping(const std::string& root) {
    if(root.empty())return std::nullopt;
    std::lock_guard<std::mutex> lock(PublicCacheMutex());
    const auto path=Storage::Paths(root).PublicCache();
    if(!std::filesystem::exists(path))return std::nullopt;
    return WithPublicCache(path,Database::Connection::OpenMode::Existing,[&](Database::Connection& db)->std::optional<Json>{
    
        Database::Transaction tx(db,Database::Transaction::Mode::Read);
        if(!HasCommerceMapping(db))return std::nullopt;
        auto out=ReadCommerceMappingRows(db);
        tx.Commit();return out;
    });
}
} // namespace AlterEgo::Cache
