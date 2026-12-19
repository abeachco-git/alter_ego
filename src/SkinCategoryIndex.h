#pragma once
#include "SkinCache.h"
#include "SkinSearchCore.h"

// Shared portable category construction for startup and committed live updates.
// Keep the established name-only ordering (equal-name order is unspecified).
namespace Skinventory {
using NativeSkinCatalog=std::unordered_map<uint32_t,SkinInfo>;
template<class Checkpoint>
void FillCategoryIndex(CategoryIndex& index,const NativeSkinCatalog& skins,Checkpoint checkpoint){
    index.clear();
    for(const auto& [id,skin]:skins){
        checkpoint();
        if(skin.type=="Armor")index[{skin.type,skin.subtype,skin.weight_class}].push_back(id);
        else if(skin.type=="Weapon")index[{skin.type,SkinCategorySubtype(skin.type,skin.subtype),""}].push_back(id);
        else if(skin.type=="Back")index[{"Back","",""}].push_back(id);
    }
    for(auto& [key,ids]:index){
        checkpoint();
        std::sort(ids.begin(),ids.end(),[&](uint32_t a,uint32_t b){
            auto itA=skins.find(a),itB=skins.find(b);
            if(itA==skins.end()||itB==skins.end())return a<b;
            return itA->second.name<itB->second.name;
        });
    }
    checkpoint();
}
inline void RebuildCategoryIndex(CategoryIndex& index,const NativeSkinCatalog& skins,std::atomic<uint64_t>& generation){
    FillCategoryIndex(index,skins,[]{});
    ++generation;
}
// Committed live observations merge into the existing catalog without
// retiring unrelated IDs; caller holds the state mutex and publication gate.
inline void AdoptCatalogRows(NativeSkinCatalog staged,NativeSkinCatalog& skins,
        CategoryIndex& index,std::atomic<uint64_t>& generation){
    if(staged.empty())return;
    for(auto& [id,row]:staged)skins[id]=std::move(row);
    RebuildCategoryIndex(index,skins,generation);
}
struct PreparedCatalog {NativeSkinCatalog skins;CategoryIndex index;std::string message;};
template<class Checkpoint>
PreparedCatalog PrepareCatalog(NativeSkinCatalog skins,Checkpoint checkpoint){
    PreparedCatalog out;out.skins=std::move(skins);
    FillCategoryIndex(out.index,out.skins,checkpoint);
    out.message="Loaded "+std::to_string(out.skins.size())+" skins from cache";
    checkpoint();return out;
}
// Caller holds both the publication gate and state mutex. No preparation
// or throwing allocation is performed after the cancellation fence.
template<class Stop>
bool PublishCatalog(PreparedCatalog prepared,NativeSkinCatalog& skins,CategoryIndex& index,
                    std::string& message,std::atomic<uint64_t>& generation,std::atomic<CacheStatus>& status,Stop stop){
    if(stop())return false;
    skins=std::move(prepared.skins);index=std::move(prepared.index);
    message=std::move(prepared.message);++generation;status=CacheStatus::Ready;return true;
}
}
