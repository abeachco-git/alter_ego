#pragma once
#include "WikiRotationCore.h"
#include "WikiCacheSchema.h"
#include "PublicCatalogCache.h"
namespace AlterEgo::WikiRotations {
// Caller owns the startup write transaction.
inline void MergeEmbedded(Database::Connection& db,int64_t now){
    MergeRaid(db,Embedded().raid,WikiAcquisition::Qualification::Complete,now);
    MergeFractals(db,Embedded().fractals,WikiAcquisition::Qualification::Complete,now);
}
inline Snapshot ReadBest(Database::Connection& db,int64_t now){
    return Snapshot(ReadRaid(db,now).value_or(Embedded().raid),
                    ReadFractals(db,now).value_or(Embedded().fractals));
}
}
