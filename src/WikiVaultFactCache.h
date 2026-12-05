#pragma once
#include "VaultObjectiveFacts.h"
#include "WikiCacheSchema.h"
#include "PublicCatalogCache.h"
namespace AlterEgo::VaultObjectiveFacts {
inline void Load(const std::string& root){
    Publish(Embedded());
    try{
        auto next=Cache::Wiki::WithDb(root,[](auto& db){
            Database::Transaction tx(db);
            const auto now=PublicCatalog::Now()+300;
            Merge(db,Embedded(),WikiAcquisition::Qualification::Partial,now);
            auto rows=Read(db,now);
            tx.Commit();return rows;
        });
        // Preserve the compiled fallback even if a corrupt or future-dated
        // stored observation prevented replacement at startup.
        for(const auto& fact:Embedded()){
            if(std::none_of(next.begin(),next.end(),[&](const auto& o){return Identity(o)==Identity(fact);}))
                next.push_back(fact);
        }
        Publish(std::move(next));
    }catch(const std::runtime_error&){/* preserve offline embedded facts */}
}
}
