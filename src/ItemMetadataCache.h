#pragma once
#include "ReferenceMetadataCache.h"
#include "PublicItemFields.h"
#include <vector>

namespace AlterEgo::Cache {
enum class ItemDataset { Details, Aliases };
// Seed observations are not evidence of a successful local retrieval.
using ItemWriteOrigin=ObservationWriteOrigin;
using ItemRequestStamps = std::map<uint32_t,int64_t>;
// Hold only across durable commit and live adoption, never across HTTP.
inline std::mutex& ItemPublicationMutex(){static std::mutex mutex;return mutex;}
inline const char* ItemDatasetName(ItemDataset d) {
    return d==ItemDataset::Details?"item_cache":"item_name_cache";
}
// Commerce supplies partial names independently of detail freshness. Full
// detail observations retain their existing priority. A carried mapping
// has no new name observation; it may fill only an unobserved partial row.
inline constexpr const char* kUpsertItemName=R"SQL(
INSERT INTO reference_items(id,name,partial_name_us) VALUES(?,?,?)
ON CONFLICT(id) DO UPDATE SET name=excluded.name,partial_name_us=excluded.partial_name_us
WHERE reference_items.complete=0 AND
 (reference_items.partial_name_us IS NULL OR excluded.partial_name_us>reference_items.partial_name_us)
)SQL";
inline void PutCanonicalItemName(Database::Statement& q,uint32_t id,const std::string& name,int64_t observedUs=0) {
    if(!id||observedUs<0)throw std::runtime_error("Invalid item name observation");
    q.Bind(1,id);q.Bind(2,name);q.Bind(3,observedUs);q.Execute();q.Reset();
}
inline bool ItemSnapshotExists(Database::Connection& db,ItemDataset d,int64_t* stamp=nullptr) {
    auto q=db.Prepare("SELECT captured_at FROM reference_metadata_snapshots WHERE dataset=?");
    q.Bind(1,std::string(ItemDatasetName(d)));
    if(!q.Step())return false;
    if(stamp)*stamp=q.Integer(0);
    return true;
}
inline void StoreItemSnapshot(Database::Connection& db,ItemDataset d,const ReferenceJson& data,int64_t stamp,
                              const ItemRequestStamps* requestStamps=nullptr,
                              ReferenceJson* accepted=nullptr,ItemWriteOrigin origin=ItemWriteOrigin::Live,
                              std::vector<uint32_t>* acceptedIds=nullptr) {
    if(d==ItemDataset::Details) {
        if(!data.is_array()||data.empty())throw std::runtime_error("Invalid item detail snapshot");
        auto q=db.Prepare(R"SQL(
INSERT INTO reference_items(id,name,icon,rarity,type,description,chat_link,default_skin,details,complete,verified_at,optional_metadata)
VALUES(?,?,?,?,?,?,?,?,?,1,?,?)
ON CONFLICT(id) DO UPDATE SET
 name=excluded.name,
 icon=excluded.icon,rarity=excluded.rarity,type=excluded.type,description=excluded.description,
 chat_link=excluded.chat_link,default_skin=excluded.default_skin,details=excluded.details,complete=1,
 verified_at=excluded.verified_at,optional_metadata=excluded.optional_metadata,partial_name_us=NULL
WHERE reference_items.complete=0 OR excluded.verified_at>reference_items.verified_at
RETURNING id,name
)SQL");
        auto flagWatermark=db.Prepare(RecordWatermarkSql);
        auto clearRetry=db.Prepare(PublicRetry::ClearSql);
        auto flags=db.Prepare("INSERT INTO native_item_flags VALUES(?,?,?,?) ON CONFLICT(item_id) DO UPDATE SET account_bound=excluded.account_bound,soulbound=excluded.soulbound,bind_on_use=excluded.bind_on_use");
        std::set<uint32_t> seen;
        for(const auto& row:data) {
            const auto id=ReferenceId(row.at("id"));
            if(!id||!seen.insert(id).second)throw std::runtime_error("Invalid or duplicate item ID");
            q.Bind(1,id);q.Bind(2,row.at("name").get<std::string>());q.Bind(3,row.value("icon",std::string()));
            q.Bind(4,row.value("rarity",std::string()));q.Bind(5,row.value("type",std::string()));
            q.Bind(6,row.value("description",std::string()));q.Bind(7,row.value("chat_link",std::string()));
            q.Bind(8,row.contains("default_skin")?ReferenceId(row.at("default_skin")):0);
            // Type-specific details are heterogeneous API extensions.
            if(row.contains("details")&&!row.at("details").is_null())q.Bind(9,row.at("details").dump());
            else q.BindNull(9);
            const auto verified=requestStamps?requestStamps->at(id):stamp;
            if(verified<0)throw std::runtime_error("Invalid item request stamp");
            q.Bind(10,verified);
            const auto extras=ReferenceExtras::ProjectItem(row);
            if(extras.empty())q.BindNull(11);else q.Bind(11,extras.dump());
            if(q.Step()){
                if(acceptedIds)acceptedIds->push_back(id);
                if(accepted){auto projected=row;projected["name"]=q.Text(1);projected["verified_at"]=verified;accepted->push_back(std::move(projected));}
                if(q.Step())throw std::runtime_error("Unexpected duplicate item result");
            }
            q.Reset();
            if(origin==ItemWriteOrigin::Live)PublicRetry::Clear(clearRetry,"items",id,verified);
            // Binding metadata has its own watermark: an older response may
            // fill previously absent flags but cannot regress verified flags.
            if(verified>0&&row.contains("flags")){
                const auto parsed=NativeInventory::ParseFlags(row.at("flags"));
                if(ClaimRecordWatermark(flagWatermark,"native_item_flags",id,verified)){
                    flags.Bind(1,id);flags.Bind(2,int(parsed.accountBound));flags.Bind(3,int(parsed.soulbound));
                    flags.Bind(4,int(parsed.bindOnUse));flags.Execute();flags.Reset();
                }
            }
        }
    } else {
        if(!data.is_object())throw std::runtime_error("Invalid item name snapshot");
        auto item=db.Prepare("INSERT INTO reference_items(id) VALUES(?) ON CONFLICT(id) DO NOTHING");
        auto alias=db.Prepare("INSERT INTO item_name_aliases VALUES(?,?) ON CONFLICT(name) DO UPDATE SET item_id=excluded.item_id");
        for(const auto& [name,v]:data.items()) {
            const auto id=ReferenceId(v);
            if(!id||name.empty())throw std::runtime_error("Invalid item name alias");
            item.Bind(1,id);item.Execute();item.Reset();
            alias.Bind(1,name);alias.Bind(2,id);alias.Execute();alias.Reset();
        }
    }
    auto mark=db.Prepare("INSERT INTO reference_metadata_snapshots VALUES(?,?) ON CONFLICT(dataset) DO UPDATE SET captured_at=MAX(reference_metadata_snapshots.captured_at,excluded.captured_at) WHERE excluded.captured_at>reference_metadata_snapshots.captured_at");
    mark.Bind(1,std::string(ItemDatasetName(d)));mark.Bind(2,stamp);mark.Execute();
    auto fresh=db.Prepare("INSERT INTO reference_freshness VALUES(?,?) ON CONFLICT(dataset) DO UPDATE SET saved_at=MAX(reference_freshness.saved_at,excluded.saved_at) WHERE excluded.saved_at>reference_freshness.saved_at");
    fresh.Bind(1,std::string(ItemDatasetName(d)));fresh.Bind(2,stamp/1000000);fresh.Execute();
}
// Canonical durable item decoder. Keep nullable details distinct from a
// stored JSON null for compatibility projections. Scalar columns do not need
// a JSON envelope. The visitor owns each row; exceptions abort the whole read.
struct StoredItemDetail {
    int64_t id=0,defaultSkin=0,verifiedAt=0;
    std::string name,icon,rarity,type,description,chatLink;
    std::optional<ReferenceJson> details;
    ReferenceJson extras=ReferenceJson::object();
};
template<class Visit>
inline void VisitItemDetails(Database::Connection& db,Visit&& visit) {
    auto q=db.Prepare("SELECT id,name,icon,rarity,type,description,chat_link,default_skin,details,verified_at,optional_metadata FROM reference_items WHERE complete=1 ORDER BY id");
    while(q.Step()) {
        StoredItemDetail row;
        row.id=q.Integer(0);row.name=q.Text(1);row.icon=q.Text(2);
        row.rarity=q.Text(3);row.type=q.Text(4);row.description=q.Text(5);
        row.chatLink=q.Text(6);row.defaultSkin=q.Integer(7);
        if(!q.IsNull(8))row.details=ReferenceJson::parse(q.Text(8));
        row.verifiedAt=q.Integer(9);
        if(!q.IsNull(10))row.extras=ReferenceExtras::ProjectItem(ReferenceJson::parse(q.Text(10)));
        visit(std::move(row));
    }
}
// Canonical name qualification: explicit aliases override the smallest-ID fallback.
template<class Visit> inline void VisitItemAliases(Database::Connection& db,Visit visit) {
    auto names=db.Prepare("SELECT name,MIN(id) FROM reference_items WHERE name<>'' GROUP BY name");
    while(names.Step())visit(names.Text(0),names.Integer(1));
    auto aliases=db.Prepare("SELECT name,item_id FROM item_name_aliases");
    while(aliases.Step())visit(aliases.Text(0),aliases.Integer(1));
}
inline ReferenceJson ReadItemRows(Database::Connection& db,ItemDataset d,bool withWatermarks=false) {
    if(d==ItemDataset::Aliases) {
        ReferenceJson out=ReferenceJson::object();
        VisitItemAliases(db,[&](std::string name,int64_t id){out[std::move(name)]=id;});
        return out;
    }
    ReferenceJson out=ReferenceJson::array();
    VisitItemDetails(db,[&](StoredItemDetail item){
        ReferenceJson row={{"id",item.id},{"name",std::move(item.name)},{"icon",std::move(item.icon)},
                           {"rarity",std::move(item.rarity)},{"type",std::move(item.type)}};
        if(!item.description.empty())row["description"]=std::move(item.description);
        if(!item.chatLink.empty())row["chat_link"]=std::move(item.chatLink);
        if(item.defaultSkin)row["default_skin"]=item.defaultSkin;
        if(item.details)row["details"]=std::move(*item.details);
        if(withWatermarks)row["verified_at"]=item.verifiedAt;
        ReferenceExtras::Merge(row,item.extras);
        out.push_back(std::move(row));
    });
    return out;
}
inline bool WriteItems(const std::string& root,ItemDataset d,const ReferenceJson& data,int64_t stamp) {
    if(root.empty()||stamp<0)return false;
    try {
        std::lock_guard<std::mutex> lock(PublicCacheMutex());
        const auto path=Storage::Paths(root).PublicCache();
        std::filesystem::create_directories(path.parent_path());
        return WithPublicCache(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db)->bool{
            Database::Transaction tx(db);
            int64_t previous=0;
            if(ItemSnapshotExists(db,d,&previous)&&stamp<previous)return false;
            StoreItemSnapshot(db,d,data,stamp);tx.Commit();return true;
        });
    }catch(...){return false;}
}
// Batches may finish in any order; the row watermark decides the winner.
inline bool WriteItemObservations(const std::string& root,const ReferenceJson& rows,int64_t requestStamp,ReferenceJson& accepted) {
    if(root.empty()||requestStamp<=0||rows.empty())return false;
    try{
        std::lock_guard<std::mutex> lock(PublicCacheMutex());
        const auto path=Storage::Paths(root).PublicCache();
        std::filesystem::create_directories(path.parent_path());
        return WithPublicCache(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db)->bool{
            Database::Transaction tx(db);
            auto committed=ReferenceJson::array();
            StoreItemSnapshot(db,ItemDataset::Details,rows,requestStamp,nullptr,&committed);
            tx.Commit();accepted=std::move(committed);return true;
        });
    }catch(...){return false;}
}
// Worker-only check: a verified detail row alone is not enough for
// Inventory's binding/transfer semantics. Missing flags remain unknown.
inline std::vector<uint32_t> MissingInventoryItemMetadata(const std::string& root,const std::vector<uint32_t>& ids){
    std::lock_guard<std::mutex> lock(PublicCacheMutex());
    return WithPublicCache(Storage::Paths(root).PublicCache(),Database::Connection::OpenMode::Existing,[&](Database::Connection& db){
        auto q=db.Prepare("SELECT i.complete,f.item_id FROM reference_items i LEFT JOIN native_item_flags f ON f.item_id=i.id WHERE i.id=?");
        std::vector<uint32_t> missing;
        for(auto id:ids)if(id){q.Bind(1,id);if(!q.Step()||!q.Integer(0)||q.IsNull(1))missing.push_back(id);q.Reset();}
        return missing;
    });
}
inline std::optional<ReferenceJson> ReadItems(const std::string& root,ItemDataset d,bool withWatermarks=false) {
    if(root.empty())return std::nullopt;
    try {
        std::lock_guard<std::mutex> lock(PublicCacheMutex());
        const auto path=Storage::Paths(root).PublicCache();
        if(std::filesystem::exists(path)) {
            auto result=WithPublicCache(path,Database::Connection::OpenMode::Existing,[&](Database::Connection& db)->std::optional<ReferenceJson>{
                Database::Transaction tx(db,Database::Transaction::Mode::Read);
                // Commerce can populate canonical names before a dedicated alias save.
                if(ItemSnapshotExists(db,d)||d==ItemDataset::Aliases) {
                    auto out=ReadItemRows(db,d,withWatermarks);tx.Commit();return out;
                }
                return std::nullopt;
            });
            if(result)return result;
        }
        return std::nullopt;
    }catch(...){return std::nullopt;}
}
} // namespace AlterEgo::Cache
