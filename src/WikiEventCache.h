#pragma once
#include "WikiEventCore.h"
#include "WikiCacheSchema.h"
#include "PublicCatalogCache.h"
#include "WikiAcquisition.h"
namespace AlterEgo::WikiEvents {
inline Snapshot Read(Database::Connection& db){return ReadStored(db,PublicCatalog::Now());}
// Caller owns the Wiki write transaction.
inline void Store(Database::Connection& db,const Snapshot& s){StoreSnapshot(db,s,PublicCatalog::Now());}
struct Selection {Snapshot snapshot;bool changed=false,writable=true;};
inline Selection SelectStored(Database::Connection& db){
    Database::Transaction read(db,Database::Transaction::Mode::Read);
    const auto& baseline=Embedded();Snapshot cached;
    try{cached=Read(db);}
    catch(...){
        auto safe=baseline;safe.attempt=PublicCatalog::Fresh(db,AttemptDataset);read.Commit();return {std::move(safe),false,false};
    }
    auto chosen=Select(baseline,cached);
    read.Commit();
    bool changed=!cached.verified||cached.legacy||chosen.verified!=cached.verified||
        chosen.observed!=cached.observed||chosen.complete!=cached.complete;
    if(!changed)for(const auto& [label,e]:chosen.evidence)
        if(e.verified!=cached.evidence.at(label).verified||
           e.destinationVerified!=cached.evidence.at(label).destinationVerified||
           e.chatlink!=cached.evidence.at(label).chatlink){changed=true;break;}
    return {std::move(chosen),changed,true};
}
inline bool QualifyFromArenaNet(const std::string& root,Snapshot& snapshot){
    try{
        const auto path=Storage::Paths(root).PublicCache();
        std::lock_guard<std::mutex> lock(Cache::PublicCacheMutex());
        return Cache::WithPublicCache(path,Database::Connection::OpenMode::Existing,
            [&](auto& db){return QualifyLocations(db,snapshot);});
    }catch(const std::runtime_error&){return false;}
}
inline Snapshot LoadBest(const std::string& root){
    auto selected=Cache::Wiki::WithDb(root,[](auto& db){return SelectStored(db);});
    auto& next=selected.snapshot;
    const bool enriched=QualifyFromArenaNet(root,next);
    if(selected.writable&&(selected.changed||enriched)){
        Cache::Wiki::WithDb(root,[&](auto& db){Database::Transaction tx(db);Store(db,next);tx.Commit();});
    }
    return std::move(next);
}
inline bool Due(const Snapshot& s,int64_t now,bool manual){
    static_assert(RuntimeDays*86400LL==WikiAcquisition::For(RefreshEngine::ReferenceDataset::EventSchedules).interval,
        "Generated event cadence must match the approved Wiki policy");
    return WikiAcquisition::Eligibility(RefreshEngine::ReferenceDataset::EventSchedules,{s.verified,s.attempt},now,manual).due;
}
}
