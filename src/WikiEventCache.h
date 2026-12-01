#pragma once
#include "WikiEventCore.h"
#include "PublicCatalogCache.h"
namespace AlterEgo::WikiEvents {
inline Snapshot Read(Database::Connection& db){return ReadStored(db,PublicCatalog::Now());}
// Caller owns transaction and Cache::Mutex.
inline void Store(Database::Connection& db,const Snapshot& s){StoreSnapshot(db,s,PublicCatalog::Now());}
inline Snapshot LoadBest(Database::Connection& db){
    const auto& baseline=Embedded();Snapshot cached;
    try{cached=Read(db);}
    catch(...){
        auto safe=baseline;safe.attempt=PublicCatalog::Fresh(db,AttemptDataset);return safe;
    }
    auto chosen=Select(baseline,cached);
    bool changed=!cached.verified||cached.legacy||chosen.verified!=cached.verified||
        chosen.observed!=cached.observed||chosen.complete!=cached.complete;
    if(!changed)for(const auto& [label,e]:chosen.evidence)
        if(e.verified!=cached.evidence.at(label).verified){changed=true;break;}
    if(QualifyLocations(db,chosen))changed=true;
    if(changed){Database::Transaction tx(db);Store(db,chosen);tx.Commit();}
    return chosen;
}
inline bool Due(const Snapshot& s,int64_t now,bool manual){
    return PublicCatalog::Due(s.verified,s.attempt,now,manual,RuntimeDays*86400LL);
}
}
