#pragma once
#include "Database.h"
#include "RepositoryWorker.h"
#include "StoragePaths.h"
#include "SkinSearchCore.h"

namespace AlterEgo::Market {
using Prices=std::unordered_map<uint32_t,Skinventory::PriceInfo>;
using Mode=Database::Connection::OpenMode;
inline void CreateSchema(Database::Connection& db,int version){
    if(version!=1)throw Database::Error(SQLITE_ERROR,"Unknown market schema");
    db.Exec(R"SQL(
CREATE TABLE commerce_latest_prices(
 item_id INTEGER PRIMARY KEY CHECK(item_id BETWEEN 1 AND 4294967295),
 fetched_at INTEGER NOT NULL CHECK(fetched_at>0),
 buy INTEGER NOT NULL CHECK(buy BETWEEN 0 AND 2147483647),
 sell INTEGER NOT NULL CHECK(sell BETWEEN 0 AND 2147483647),
 buy_quantity INTEGER NOT NULL CHECK(buy_quantity BETWEEN 0 AND 2147483647),
 sell_quantity INTEGER NOT NULL CHECK(sell_quantity BETWEEN 0 AND 2147483647),
 tradeable INTEGER NOT NULL CHECK(tradeable IN (0,1))) STRICT;
)SQL");
}
inline bool Valid(const Prices& rows){
    for(const auto& [id,p]:rows)
        if(!id||id!=p.item_id||p.fetched_at_unix<=0||p.buy_price<0||p.sell_price<0||
            p.buy_quantity<0||p.sell_quantity<0)return false;
    return true;
}
class Repository {
    Database::Connection db_;
public:
    explicit Repository(const std::string& path,Mode mode)
        :db_(path,mode,Database::Connection::ExpectedSchema{
            Storage::Rev1::MarketApplicationId,Storage::Rev1::SchemaVersion},Database::Connection::JournalMode::Wal,
            Database::Connection::SyncMode::Normal){
        if(db_.Scalar("PRAGMA application_id")==0)
            Database::Migrate(db_,Storage::Rev1::MarketApplicationId,Storage::Rev1::SchemaVersion,CreateSchema);
    }
    Prices Read(){
        db_.RequireIdle();
        Prices out;
        auto q=db_.Prepare("SELECT item_id,fetched_at,buy,sell,buy_quantity,sell_quantity,tradeable FROM commerce_latest_prices");
        while(q.Step()){
            Skinventory::PriceInfo p;p.item_id=static_cast<uint32_t>(q.Integer(0));p.fetched_at_unix=q.Integer(1);
            p.buy_price=static_cast<int>(q.Integer(2));p.sell_price=static_cast<int>(q.Integer(3));
            p.buy_quantity=static_cast<int>(q.Integer(4));p.sell_quantity=static_cast<int>(q.Integer(5));p.tradeable=q.Integer(6)!=0;
            out.emplace(p.item_id,p);
        }
        if(!Valid(out))throw Database::Error(SQLITE_CORRUPT,"Invalid market observations");
        return out;
    }
    void Write(const Prices& rows){
        db_.RequireIdle();
        if(!Valid(rows))throw std::runtime_error("Invalid market observations");
        Database::Transaction tx(db_);
        auto q=db_.Prepare("INSERT INTO commerce_latest_prices VALUES(?,?,?,?,?,?,?) ON CONFLICT(item_id) DO UPDATE SET fetched_at=excluded.fetched_at,buy=excluded.buy,sell=excluded.sell,buy_quantity=excluded.buy_quantity,sell_quantity=excluded.sell_quantity,tradeable=excluded.tradeable WHERE excluded.fetched_at>=commerce_latest_prices.fetched_at");
        for(const auto& [id,p]:rows){
            q.Bind(1,id);q.Bind(2,p.fetched_at_unix);q.Bind(3,p.buy_price);q.Bind(4,p.sell_price);
            q.Bind(5,p.buy_quantity);q.Bind(6,p.sell_quantity);q.Bind(7,p.tradeable?1:0);q.Execute();q.Reset();
        }
        tx.Commit();db_.RequireIdle();
    }
    int64_t Synchronization(){return db_.Scalar("PRAGMA synchronous");}
    bool Checkpoint(){return db_.Checkpoint();}
};
// Independent market lifetime; no public/account connection, SQL join,
// HTTP or host callbacks under this owner. Missing file is not an empty
// verified quote. Create lazily on first valid observation.
class Store {
    std::mutex mutex_;
    std::unique_ptr<Database::RepositoryWorker<Repository>> worker_;
    std::filesystem::path path_;
    static bool HasFile(const std::filesystem::path& path){
        std::error_code ec;const auto st=std::filesystem::symlink_status(path,ec);
        if(ec==std::errc::no_such_file_or_directory)return false;
        if(ec)throw std::runtime_error("Cannot inspect market database");
        if(st.type()==std::filesystem::file_type::not_found)return false;
        if(!std::filesystem::is_regular_file(st))throw std::runtime_error("Invalid market database path");
        return true;
    }
    static void CheckOrphan(const std::filesystem::path& path){
        for(const auto* suffix:{"-wal","-shm","-journal"}){
            auto sidecar=path;sidecar+=suffix;
            if(HasFile(sidecar))throw std::runtime_error("Market recovery sidecar retained; archive manually");
        }
    }
    bool CloseUnlocked(){
        bool ok=true;
        if(worker_){
            try{ok=worker_->Call([](auto& db){return !db||db->Checkpoint();});}catch(...){ok=false;}
            worker_.reset();
        }
        path_.clear();return ok;
    }
public:
    ~Store(){Close();}
    bool Open(const std::string& root,Prices& out){
        Database::RequireOutsideRepository();
        std::lock_guard<std::mutex> lock(mutex_);
        if(!CloseUnlocked()||root.empty())return false;
        try{
            path_=Storage::Paths(root).MarketCache();
            worker_=std::make_unique<Database::RepositoryWorker<Repository>>();
            out=worker_->Call([&](auto& db){
                if(!HasFile(path_)){CheckOrphan(path_);return Prices{};}
                db=std::make_unique<Repository>(path_.u8string(),Mode::Existing);
                return db->Read();
            });
            return true;
        }catch(...){CloseUnlocked();return false;}
    }
    bool Write(const Prices& rows){
        Database::RequireOutsideRepository();
        if(rows.empty())return true;
        if(!Valid(rows))return false;
        std::lock_guard<std::mutex> lock(mutex_);
        if(!worker_)return false;
        try{
            worker_->Call([&](auto& db){
                if(!db){
                    if(!HasFile(path_))CheckOrphan(path_);
                    std::filesystem::create_directories(path_.parent_path());
                    db=std::make_unique<Repository>(path_.u8string(),Mode::Create);
                }
                db->Write(rows);
            });
            return true;
        }catch(...){return false;}
    }
    bool Close(){Database::RequireOutsideRepository();std::lock_guard<std::mutex> lock(mutex_);return CloseUnlocked();}
};
} // namespace AlterEgo::Market
