#pragma once
#include "VaultObjectiveFacts.h"
#include "WikiCacheSchema.h"
#include "PublicCatalogCache.h"
namespace AlterEgo::VaultObjectiveFacts {
// Caller owns the startup write transaction.
inline void MergeEmbedded(Database::Connection& db,int64_t now){
    Merge(db,Embedded(),WikiAcquisition::Qualification::Partial,now);
}
inline Snapshot ReadBest(Database::Connection& db,int64_t now){
    auto rows=Read(db,now);
    for(const auto& fact:Embedded()){
        if(std::none_of(rows.begin(),rows.end(),[&](const auto& o){return Identity(o)==Identity(fact);}))
            rows.push_back(fact);
    }
    return rows;
}
}
