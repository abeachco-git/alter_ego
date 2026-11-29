#pragma once
// Credential-free, transport-independent initial item seed builder. Never
// receives a player database. Call only on a new unpublished Rev 1 database.
#include "PublicCatalogCache.h"
#include "CommerceCache.h"
#include "CommerceMappingCore.h"
#include "UntrustedInput.h"
namespace AlterEgo::PublicSeed {
using Json=nlohmann::json;
inline constexpr size_t MaxItems=250000, BatchLimit=RefreshEngine::PublicBulkIdLimit;
class Items {
    Database::Connection& db_;
    std::set<uint32_t> index_,remaining_,tradeable_;
    std::unordered_map<uint32_t,std::vector<uint32_t>> skins_;
    std::unordered_map<uint32_t,std::string> names_;
    std::unordered_map<uint32_t,int> vendors_;
    int64_t first_=0,last_=0;
    bool finished_=false;
    int64_t Stamp(const Json& record){
        const auto& value=record.at("request_us");
        if(!value.is_number_integer())throw std::runtime_error("Invalid request timestamp");
        auto stamp=value.get<int64_t>();
        if(stamp<=0||stamp<last_||stamp>Cache::ReferenceSnapshotTime()+60000000)
            throw std::runtime_error("Invalid request timestamp order");
        return stamp;
    }
public:
    explicit Items(Database::Connection& db):db_(db){}
    void Begin(const Json& index,const Json& market,int64_t stamp){
        if(first_||stamp<=0||stamp>Cache::ReferenceSnapshotTime()+60000000)
            throw std::runtime_error("Invalid item seed start");
        index_=PublicCatalog::Index(index);tradeable_=PublicCatalog::Index(market);
        if(index_.size()>MaxItems||tradeable_.size()>MaxItems)throw std::runtime_error("Item index too large");
        remaining_=index_;first_=last_=stamp;
    }
    void Batch(const Json& record){
        if(!first_||finished_)throw std::runtime_error("Unexpected item batch");
        const auto stamp=Stamp(record);
        const auto ids=PublicCatalog::Index(record.at("ids"));
        if(ids.size()>BatchLimit)throw std::runtime_error("Item batch too large");
        for(auto id:ids)if(!remaining_.count(id))throw std::runtime_error("Unexpected or duplicate item ID");
        const auto& rows=record.at("rows");
        PublicCatalog::ValidateBatch(rows,ids);
        // Binding flags are independently known only with a complete flags list.
        // Require them here rather than advertise coverage we did not retrieve.
        for(const auto& row:rows){
            (void)NativeInventory::ParseFlags(row.at("flags"));
            if(row.contains("details")&&!row.at("details").is_null()&&!row.at("details").is_object())
                throw std::runtime_error("Invalid item details");
        }
        Database::Transaction tx(db_);
        Cache::StoreItemSnapshot(db_,Cache::ItemDataset::Details,rows,stamp);
        auto upgrade=db_.Prepare("INSERT INTO public_upgrade_items VALUES(?,?)");
        PublicCatalog::StoredKindReader storedKind(db_);
        for(const auto& row:rows){
            auto id=PublicCatalog::ItemIdentity(row);
            auto kind=storedKind.Read(id);
            if(!kind.empty()){upgrade.Bind(1,id);upgrade.Bind(2,kind);upgrade.Execute();upgrade.Reset();}
            CommerceMapping::Observe(row,tradeable_,skins_,names_,vendors_);
        }
        tx.Commit();
        for(auto id:ids)remaining_.erase(id);
        last_=stamp;
    }
    void Finish(const Json& record){
        if(!first_||finished_||!remaining_.empty()||PublicCatalog::Index(record.at("index"))!=index_)
            throw std::runtime_error("Incomplete or changed item index");
        const auto stamp=Stamp(record);
        // Reject missing upgrade classes or acquisition mapping before any
        // whole-catalog readiness stamp can be written.
        if(skins_.empty()||db_.Scalar("SELECT count(DISTINCT kind) FROM public_upgrade_items")!=5||
            db_.Scalar("SELECT count(*) FROM reference_items WHERE complete=1")!=static_cast<int64_t>(index_.size())||
            db_.Scalar("SELECT count(*) FROM native_item_flags")!=static_cast<int64_t>(index_.size()))
            throw std::runtime_error("Incomplete item catalog");
        Database::Transaction tx(db_);
        auto add=db_.Prepare("INSERT INTO public_item_index VALUES(?)");
        for(auto id:index_){add.Bind(1,id);add.Execute();add.Reset();}
        // Earliest actual observation bounds the whole snapshot's age.
        Cache::StoreCommerceMapping(db_,CommerceMapping::Encode(skins_,names_,vendors_),first_/1000000);
        PublicCatalog::Mark(db_,"public_item_discovery",stamp/1000000);
        PublicCatalog::Mark(db_,"public_upgrades",first_/1000000);
        tx.Commit();last_=stamp;finished_=true;
    }
    bool Finished() const{return finished_;}
    Json Coverage() const{return {{"ids",index_},{"opened_us",first_},{"closed_us",last_}};}
};
}
