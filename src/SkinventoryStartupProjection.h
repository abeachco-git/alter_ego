#pragma once
// Portable startup adapters; canonical SQL readers retain ownership and
// compatibility serialization. No host, transport or database ownership.
#include "SkinCache.h"
#include "SkinDataCache.h"
#include "CommerceCache.h"
#include "SkinSearchCore.h"
#include <limits>
#include <atomic>
#include <stdexcept>

namespace Skinventory::StartupProjection {
using Catalog=std::unordered_map<uint32_t,SkinInfo>;
template<class Checkpoint>
std::optional<Catalog> ReadCatalog(AlterEgo::Database::Connection& db,Checkpoint checkpoint) {
    using namespace AlterEgo;
    checkpoint();
    Database::Transaction tx(db,Database::Transaction::Mode::Read);
    auto rows=Cache::ReadStoredSkins(db,Cache::SkinProjection::Catalog,checkpoint);
    if(!rows||rows->empty())return std::nullopt;
    Catalog out;
    for(auto& r:*rows) {
        checkpoint();
        SkinInfo skin;
        skin.id=static_cast<uint32_t>(r.id);
        if(!skin.id)continue;
        skin.name=std::move(r.name);skin.type=std::move(r.type);
        skin.subtype=std::move(r.subtype);skin.weight_class=std::move(r.weightClass);
        skin.rarity=std::move(r.rarity);skin.icon_url=std::move(r.icon);
        skin.flags=std::move(r.flags);skin.restrictions=std::move(r.restrictions);
        skin.dye_geometry=std::move(r.dyeGeometry);
        out[skin.id]=std::move(skin);
    }
    checkpoint();tx.Commit();return out;
}
struct Mapping {
    std::unordered_map<uint32_t,std::vector<uint32_t>> skins;
    std::unordered_map<uint32_t,std::string> names;
    std::unordered_map<uint32_t,int> vendors;
};
// Canonical writer CatalogId accepts only representable uint32 keys. Windows
// stoul used to wrap negative decimal keys; raw SQL corruption could also
// narrow item IDs and copper silently. Reject noncanonical stored integers
// before publication, retaining zero and signed int32 copper compatibility.
inline uint32_t MappingKey(int64_t id) {
    if(id<0||id>static_cast<int64_t>((std::numeric_limits<uint32_t>::max)()))
        throw std::out_of_range("Noncanonical Commerce identifier");
    return static_cast<uint32_t>(id);
}
inline int MappingCopper(int64_t value){
    if(value<(std::numeric_limits<int32_t>::min)()||value>(std::numeric_limits<int32_t>::max)())
        throw std::out_of_range("Noncanonical Commerce copper");
    return static_cast<int>(value);
}
template<class Checkpoint>
std::optional<Mapping> ReadMapping(AlterEgo::Database::Connection& db,Checkpoint checkpoint) {
    using namespace AlterEgo;
    checkpoint();
    Database::Transaction tx(db,Database::Transaction::Mode::Read);
    if(!Cache::HasCommerceMapping(db))return std::nullopt;
    Mapping out;
    Cache::VisitCommerceMappingRows(db,[&](int64_t skin,int64_t item){
        checkpoint();out.skins[MappingKey(skin)].push_back(MappingKey(item));
    },[&](int64_t item,std::string name){
        checkpoint();out.names[MappingKey(item)]=std::move(name);
    },[&](int64_t skin,int64_t copper){
        checkpoint();out.vendors[MappingKey(skin)]=MappingCopper(copper);
    });
    if(out.skins.empty())return std::nullopt;
    checkpoint();tx.Commit();return out;
}
// Caller holds the existing Commerce state lock. Compute invalidation before
// replacing anything; failed preparation never reaches this publication.
inline void PublishMapping(Mapping mapping,CommerceCandidates& skins,
        std::unordered_map<uint32_t,std::string>& names,std::unordered_map<uint32_t,int>& vendors,
        std::atomic<uint64_t>& priceGeneration,std::atomic<uint64_t>& mappingGeneration){
    const auto changed=ChangedCommerceCandidates(skins,mapping.skins);
    if(!changed.empty())++priceGeneration;
    skins=std::move(mapping.skins);names=std::move(mapping.names);vendors=std::move(mapping.vendors);
    ++mappingGeneration;
}
template<class Stop>
bool PublishStartupMapping(std::optional<Mapping> mapping,CommerceCandidates& skins,
        std::unordered_map<uint32_t,std::string>& names,std::unordered_map<uint32_t,int>& vendors,
        std::atomic<uint64_t>& priceGeneration,std::atomic<uint64_t>& mappingGeneration,
        std::atomic<bool>& ready,Stop stop){
    if(!mapping||stop())return false;
    PublishMapping(std::move(*mapping),skins,names,vendors,priceGeneration,mappingGeneration);
    ready=true;return true;
}
}
