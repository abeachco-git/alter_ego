#pragma once
// Runtime-only eager item projection. The Data Core owns the row decoder;
// this adapter owns no database and performs no render-time I/O.
#include "ItemMetadataCache.h"
#include <memory>
#include <unordered_map>

namespace AlterEgo::ItemStartup {
template<class Record> struct Projection {
    std::unordered_map<uint32_t,std::shared_ptr<const Record>> records;
    std::unordered_map<std::string,uint32_t> names;
};

using Aliases=std::unordered_map<std::string,uint32_t>;
template<class Checkpoint>
std::optional<Aliases> ReadAliases(Database::Connection& db,Checkpoint checkpoint) {
    checkpoint();
    Database::Transaction tx(db,Database::Transaction::Mode::Read);
    Aliases out;
    Cache::VisitItemAliases(db,[&](std::string name,int64_t id){
        checkpoint();out[std::move(name)]=static_cast<uint32_t>(id);
    });
    checkpoint();tx.Commit();return out;
}

// Build the complete owned projection inside one qualified read transaction.
// No runtime cache is touched by the repository thread. Cancel or malformed
// metadata discards the entire staged projection.
template<class Record,class Checkpoint>
std::optional<Projection<Record>> Read(Database::Connection& db,Checkpoint checkpoint) {
    checkpoint();
    Database::Transaction tx(db,Database::Transaction::Mode::Read);
    if(!Cache::ItemSnapshotExists(db,Cache::ItemDataset::Details))return std::nullopt;
    Projection<Record> out;
    Cache::VisitItemDetails(db,[&](Cache::StoredItemDetail row){
        checkpoint();
        Record r;
        // Match the existing JSON numeric conversion and durable projection.
        r.id=static_cast<uint32_t>(row.id);
        r.default_skin=static_cast<uint32_t>(row.defaultSkin);
        r.verified_at=row.verifiedAt;
        r.name=std::move(row.name);r.icon_url=std::move(row.icon);
        r.rarity=std::move(row.rarity);r.type=std::move(row.type);
        r.description=std::move(row.description);r.chat_link=std::move(row.chatLink);
        if(row.details)r.details=std::move(*row.details);
        r.optional_metadata=std::move(row.extras);
        const auto id=r.id;
        if(!r.name.empty())out.names.emplace(r.name,id);
        out.records[id]=std::make_shared<const Record>(std::move(r));
    });
    checkpoint();
    tx.Commit();
    return out;
}
template<class Record,class Checkpoint>
std::optional<Projection<Record>> Load(const std::string& root,Checkpoint checkpoint) {
    if(root.empty())return std::nullopt;
    try {
        std::lock_guard<std::mutex> lock(Cache::PublicCacheMutex());
        const auto path=Storage::Paths(root).PublicCache();
        if(!std::filesystem::exists(path))return std::nullopt;
        return Cache::WithPublicCache(path,Database::Connection::OpenMode::Existing,
            [checkpoint](Database::Connection& db){return Read<Record>(db,checkpoint);});
    }catch(...){return std::nullopt;}
}
// Caller holds the domain mutex; preserve existing explicit aliases and
// unrelated items. Transfer nodes, rather than allocate a second map.
template<class Record>
void Publish(Projection<Record>&& staged,
    std::unordered_map<uint32_t,std::shared_ptr<const Record>>& records,
    std::unordered_map<std::string,uint32_t>& names) {
    records.reserve(records.size()+staged.records.size());
    names.reserve(names.size()+staged.names.size());
    // Existing runtime item entries are replaced exactly as on startup before.
    for(auto& entry:staged.records) {
        auto prior=records.find(entry.first);
        if(prior!=records.end())prior->second=entry.second;
    }
    records.merge(staged.records);
    // Ascending durable IDs selected the smallest duplicate name; existing
    // aliases and canonical name fallbacks were loaded first and still win.
    names.merge(staged.names);
}
} // namespace AlterEgo::ItemStartup
