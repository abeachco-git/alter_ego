#pragma once
#include "WikiRotationCore.h"
#include "WikiCacheSchema.h"
#include "PublicCatalogCache.h"
namespace AlterEgo::WikiRotations {
inline void Load(const std::string& root){
    Publish(Embedded().raid,Embedded().fractals);
    try{
        auto next=Cache::Wiki::WithDb(root,[](auto& db){
            Database::Transaction tx(db);
            const auto now=PublicCatalog::Now()+300;
            const auto q=WikiAcquisition::Qualification::Complete;
            MergeRaid(db,Embedded().raid,q,now);MergeFractals(db,Embedded().fractals,q,now);
            auto raid=ReadRaid(db,now);auto fractals=ReadFractals(db,now);
            tx.Commit();
            return std::make_pair(raid.value_or(Embedded().raid),fractals.value_or(Embedded().fractals));
        });
        Publish(std::move(next.first),std::move(next.second));
    }catch(const std::runtime_error&){/* offline fallback remains available */}
}
}
