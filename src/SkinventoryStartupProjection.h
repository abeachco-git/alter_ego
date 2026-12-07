#pragma once
// Portable startup adapters; canonical SQL readers retain ownership and
// compatibility serialization. No host, transport or database ownership.
#include "SkinCache.h"
#include "SkinDataCache.h"
#include "CommerceCache.h"
#include <limits>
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
        out[skin.id]=std::move(skin);
    }
    checkpoint();tx.Commit();return out;
}
struct Mapping {
    std::unordered_map<uint32_t,std::vector<uint32_t>> skins;
    std::unordered_map<uint32_t,std::string> names;
    std::unordered_map<uint32_t,int> vendors;
};
// The former Windows stoul key conversion rejects magnitudes above UINT32_MAX.
inline uint32_t MappingKey(int64_t id) {
    constexpr auto max=static_cast<int64_t>((std::numeric_limits<uint32_t>::max)());
    if(id>max||id< -max)throw std::out_of_range("Commerce mapping key");
    return static_cast<uint32_t>(id);
}
template<class Checkpoint>
std::optional<Mapping> ReadMapping(AlterEgo::Database::Connection& db,Checkpoint checkpoint) {
    using namespace AlterEgo;
    checkpoint();
    Database::Transaction tx(db,Database::Transaction::Mode::Read);
    if(!Cache::HasCommerceMapping(db))return std::nullopt;
    Mapping out;
    Cache::VisitCommerceMappingRows(db,[&](int64_t skin,int64_t item){
        checkpoint();out.skins[MappingKey(skin)].push_back(static_cast<uint32_t>(item));
    },[&](int64_t item,std::string name){
        checkpoint();out.names[MappingKey(item)]=std::move(name);
    },[&](int64_t skin,int64_t copper){
        checkpoint();out.vendors[MappingKey(skin)]=static_cast<int>(copper);
    });
    if(out.skins.empty())return std::nullopt;
    checkpoint();tx.Commit();return out;
}
}
