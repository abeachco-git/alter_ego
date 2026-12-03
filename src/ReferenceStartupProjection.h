#pragma once
// Runtime-only eager reference projection; canonical Data Core readers own
// SQLite and qualification. The repository returns owned immutable values.
#include "ReferenceMetadataCache.h"
#include "SkinDataCache.h"
#include "PublicReferenceTypes.h"
#include <memory>
#include <unordered_map>

namespace AlterEgo::ReferenceStartup {
using D=Cache::ReferenceDataset;
template<class T> using Records=std::unordered_map<decltype(T::id),std::shared_ptr<const T>>;
inline SpecializationInfo Project(Cache::StoredSpecialization r,int64_t stamp) {
    SpecializationInfo v;v.id=static_cast<uint32_t>(r.id);v.verified_at=stamp;
    v.name=std::move(r.name);v.icon_url=std::move(r.icon);v.background_url=std::move(r.background);
    v.profession=std::move(r.profession);v.profession_icon_url=std::move(r.professionIcon);
    v.profession_icon_big_url=std::move(r.professionIconBig);v.elite=r.elite;
    v.minor_traits.assign(r.minor.begin(),r.minor.end());v.major_traits.assign(r.major.begin(),r.major.end());
    return v;
}
inline TraitInfo Project(Cache::StoredTrait r,int64_t stamp) {
    TraitInfo v;v.id=static_cast<uint32_t>(r.id);v.verified_at=stamp;
    v.name=std::move(r.name);v.icon_url=std::move(r.icon);v.description=std::move(r.description);
    v.tier=static_cast<int>(r.tier);v.order=static_cast<int>(r.order);v.slot=std::move(r.slot);
    if(r.facts)v.facts=std::move(*r.facts);
    v.optional_metadata=std::move(r.extras);return v;
}
inline SkillInfo Project(Cache::StoredSkill r,int64_t stamp) {
    SkillInfo v;v.id=static_cast<uint32_t>(r.id);v.verified_at=stamp;
    v.name=std::move(r.name);v.icon_url=std::move(r.icon);v.description=std::move(r.description);
    v.type=std::move(r.type);v.specialization=static_cast<uint32_t>(r.specialization);
    v.professions=std::move(r.professions);v.no_underwater=r.noUnderwater;
    if(r.facts)v.facts=std::move(*r.facts);
    v.optional_metadata=std::move(r.extras);return v;
}
inline ItemStatInfo Project(Cache::StoredStat r,int64_t) {
    ItemStatInfo v;v.id=static_cast<uint32_t>(r.id);v.name=std::move(r.name);
    v.attributes=std::move(r.attributes);
    // Partial source coefficients remain durable; the existing runtime
    // formula view exposes only complete, qualified formula lists.
    if(r.formulaKind==1)v.formulas=std::move(r.coefficients);
    return v;
}
inline DyeColor Project(Cache::StoredDye r,int64_t) {
    DyeColor v;v.id=static_cast<int>(r.id);v.name=std::move(r.name);
    v.r=static_cast<int>(r.rgb[0]);v.g=static_cast<int>(r.rgb[1]);v.b=static_cast<int>(r.rgb[2]);
    v.cloth_r=static_cast<int>(r.rgb[3]);v.cloth_g=static_cast<int>(r.rgb[4]);v.cloth_b=static_cast<int>(r.rgb[5]);
    v.leather_r=static_cast<int>(r.rgb[6]);v.leather_g=static_cast<int>(r.rgb[7]);v.leather_b=static_cast<int>(r.rgb[8]);
    v.metal_r=static_cast<int>(r.rgb[9]);v.metal_g=static_cast<int>(r.rgb[10]);v.metal_b=static_cast<int>(r.rgb[11]);
    return v;
}
inline SkinInfo Project(Cache::StoredSkin r,int64_t) {
    SkinInfo v;v.id=static_cast<uint32_t>(r.id);v.name=std::move(r.name);v.icon_url=std::move(r.icon);
    v.type=std::move(r.type);v.rarity=std::move(r.rarity);v.weight_class=std::move(r.weightClass);
    if(r.dyeSlotCount)v.dye_slot_count=static_cast<int>(*r.dyeSlotCount);
    v.dye_slot_materials=std::move(r.dyeMaterials);return v;
}
template<class T,class Reader,class Checkpoint>
std::optional<Records<T>> Read(Database::Connection& db,D dataset,Reader reader,Checkpoint checkpoint) {
    checkpoint();
    Database::Transaction tx(db,Database::Transaction::Mode::Read);
    if(!Cache::HasReferenceSnapshot(db,dataset))return std::nullopt;
    std::map<uint32_t,int64_t> stamps;
    {
        auto q=db.Prepare("SELECT id,request_at FROM reference_record_watermarks WHERE dataset=?");
        q.Bind(1,std::string(Cache::ReferenceName(dataset)));
        while(q.Step())stamps.emplace(static_cast<uint32_t>(q.Integer(0)),q.Integer(1));
    }
    auto rows=reader(db,Cache::ReferenceReadRange{});
    Records<T> out;out.reserve(rows.size());
    for(auto& row:rows) {
        checkpoint();
        auto it=stamps.find(static_cast<uint32_t>(row.id));
        auto value=Project(std::move(row),it==stamps.end()?0:it->second);
        const auto id=value.id;
        out.emplace(id,std::make_shared<const T>(std::move(value)));
    }
    checkpoint();tx.Commit();return out;
}
template<class Checkpoint>
std::optional<Records<SkinInfo>> ReadFashion(Database::Connection& db,Checkpoint checkpoint) {
    checkpoint();
    Database::Transaction tx(db,Database::Transaction::Mode::Read);
    auto rows=Cache::ReadStoredSkins(db,Cache::SkinProjection::Fashion);
    if(!rows)return std::nullopt;
    Records<SkinInfo> out;out.reserve(rows->size());
    for(auto& row:*rows) {
        checkpoint();auto value=Project(std::move(row),0);const auto id=value.id;
        out.emplace(id,std::make_shared<const SkinInfo>(std::move(value)));
    }
    checkpoint();tx.Commit();return out;
}
template<class ReadFn>
auto Load(const std::string& root,ReadFn read)->decltype(read(std::declval<Database::Connection&>())) {
    if(root.empty())return std::nullopt;
    try {
        std::lock_guard<std::mutex> lock(Cache::PublicCacheMutex());
        const auto path=Storage::Paths(root).PublicCache();
        if(!std::filesystem::exists(path))return std::nullopt;
        return Cache::WithPublicCache(path,Database::Connection::OpenMode::Existing,std::move(read));
    }catch(...){return std::nullopt;}
}
template<class T,class OnReplace>
void Publish(Records<T>&& staged,Records<T>& target,OnReplace onReplace) {
    target.reserve(target.size()+staged.size());
    for(auto& [id,row]:staged) {
        auto prior=target.find(id);
        onReplace(prior==target.end()?nullptr:prior->second.get(),*row);
        if(prior!=target.end())prior->second=row;
    }
    target.merge(staged);
}
template<class T>
void Publish(Records<T>&& staged,Records<T>& target) {
    Publish(std::move(staged),target,[](const T*,const T&){});
}
} // namespace AlterEgo::ReferenceStartup
