#pragma once
#include "ReferenceMetadataCache.h"
#include "DyeChannelCore.h"
#include <chrono>
#include <fstream>
#include <nlohmann/json.hpp>

namespace AlterEgo::Cache {
enum class SkinProjection { Catalog, Fashion };
using SkinJson=nlohmann::json;
using SkinRequestStamps=std::map<uint32_t,int64_t>;
// Independent source acquisition times used when importing an existing
// observation. Ordinary live acquisition keeps its single request stamp.
struct SkinFieldObservation{
    int64_t common=0,catalog=0,dye=0;
    std::map<std::string,int64_t> extras;
};
using SkinFieldObservations=std::map<uint32_t,SkinFieldObservation>;
// Serialize durable row merges and both live projections; never held during HTTP.
inline std::mutex& SkinPublicationMutex(){static std::mutex m;return m;}
inline SkinJson SkinDyeSlots(const SkinJson& slots){
    if(!slots.is_array()||slots.size()>4)throw std::runtime_error("Invalid dye slots");
    SkinJson result=SkinJson::array();
    for(const auto& slot:slots){
        if(slot.is_null()){result.push_back(nullptr);continue;}
        if(!slot.is_object())throw std::runtime_error("Invalid dye slot");
        SkinJson v=SkinJson::object();
        if(slot.contains("color_id"))v["color_id"]=ReferenceId(slot.at("color_id"));
        if(slot.contains("material"))v["material"]=ReferenceExtras::Text(slot.at("material"));
        result.push_back(std::move(v));
    }
    return result;
}
inline SkinJson SkinDyeOverrides(const SkinJson& overrides){
    if(!overrides.is_object()||overrides.size()>32)throw std::runtime_error("Invalid dye overrides");
    SkinJson result=SkinJson::object();
    for(const auto& [variant,slots]:overrides.items()){
        if(variant.empty()||variant.size()>64)throw std::runtime_error("Invalid dye variant");
        result[variant]=SkinDyeSlots(slots);
    }
    return result;
}
inline SkinJson SkinText(const SkinJson& v){
    if(!v.is_string()||v.get_ref<const std::string&>().size()>8192)throw std::runtime_error("Invalid skin text");
    return v;
}
inline SkinJson SkinObservation(const SkinJson& raw){
    const auto id=ReferenceId(raw.at("id"));
    const auto name=raw.at("name").get<std::string>();
    // ArenaNet exposes valid catalog identities with an explicitly empty name.
    // Keep exact metadata for references; EligibleSkin excludes unnamed browser rows.
    if(!id)throw std::runtime_error("Invalid skin observation ID");
    SkinJson row={{"id",id},{"name",name},{"type",raw.at("type").get<std::string>()},
                  {"rarity",raw.value("rarity",std::string{})},{"icon",raw.value("icon",std::string{})}};
    if(row.at("type").get<std::string>().empty())throw std::runtime_error("Missing skin type");
    for(const char* key:{"flags","restrictions"}){
        if(raw.contains(key))row[key]=raw.at(key).get<std::vector<std::string>>();
        else row[key]=SkinJson::array();
    }
    if(raw.contains("description"))row["description"]=SkinText(raw.at("description"));
    if(raw.contains("details")&&raw.at("details").is_object()){
        const auto& d=raw.at("details");
        row["subtype"]=d.value("type",std::string{});
        row["weight_class"]=d.value("weight_class",std::string{});
        if(d.contains("damage_type"))row["damage_type"]=SkinText(d.at("damage_type"));
        if(d.contains("dye_slots")&&d.at("dye_slots").is_object()&&d.at("dye_slots").contains("overrides"))
            row["dye_overrides"]=SkinDyeOverrides(d.at("dye_slots").at("overrides"));
        if(d.contains("dye_slots")&&d.at("dye_slots").is_object()&&d.at("dye_slots").contains("default")){
            const auto& slots=d.at("dye_slots").at("default");
            row["default_dyes"]=SkinDyeSlots(slots);
            int count=0;auto materials=SkinJson::array();
            for(const auto& slot:slots){
                if(slot.is_null())materials.push_back("");
                else {++count;materials.push_back(slot.value("material",std::string("cloth")));}
            }
            row["dye_slot_count"]=count;row["dye_slot_materials"]=std::move(materials);
        }
    }
    return row;
}
// SQL-only extra fields shared by Catalog, Fashion and seed. Preserve absent
// versus explicit empty layouts; reject older observations independently.
inline void StoreSkinExtras(Database::Connection& db,uint32_t id,const SkinJson& row,int64_t stamp){
    auto prior=db.Prepare("SELECT observed_at FROM skin_extra_snapshots WHERE skin_id=? AND field=?");
    auto erase=db.Prepare("DELETE FROM skin_extra_snapshots WHERE skin_id=? AND field=?");
    auto head=db.Prepare("INSERT INTO skin_extra_snapshots VALUES(?,?,?,?)");
    auto layout=db.Prepare("INSERT INTO skin_dye_layouts VALUES(?,?,?)");
    auto slot=db.Prepare("INSERT INTO skin_dye_slots VALUES(?,?,?,?,?,?,?)");
    for(const char* key:{"description","damage_type","default_dyes","dye_overrides"}){
        if(!row.contains(key))continue;
        const std::string field(key);
        prior.Bind(1,id);prior.Bind(2,field);const bool stale=prior.Step()&&prior.Integer(0)>=stamp;
        prior.Reset();if(stale)continue;
        const bool text=field=="description"||field=="damage_type";
        SkinJson v=text?SkinText(row.at(key)):field=="default_dyes"?SkinDyeSlots(row.at(key)):SkinDyeOverrides(row.at(key));
        erase.Bind(1,id);erase.Bind(2,field);erase.Execute();erase.Reset();
        head.Bind(1,id);head.Bind(2,field);head.Bind(3,stamp);
        if(text)head.Bind(4,v.get<std::string>());else head.BindNull(4);
        head.Execute();head.Reset();
        if(text)continue;
        auto put=[&](const std::string& variant,const SkinJson& slots){
            layout.Bind(1,id);layout.Bind(2,field);layout.Bind(3,variant);layout.Execute();layout.Reset();
            int ordinal=0;
            for(const auto& s:slots){
                slot.Bind(1,id);slot.Bind(2,field);slot.Bind(3,variant);slot.Bind(4,ordinal++);slot.Bind(5,!s.is_null());
                if(!s.is_null()&&s.contains("color_id"))slot.Bind(6,s.at("color_id").get<uint32_t>());else slot.BindNull(6);
                if(!s.is_null()&&s.contains("material"))slot.Bind(7,s.at("material").get<std::string>());else slot.BindNull(7);
                slot.Execute();slot.Reset();
            }
        };
        if(field=="default_dyes")put("",v);
        else for(const auto& [variant,slots]:v.items())put(variant,slots);
    }
}
inline SkinJson ReadSkinExtras(Database::Connection& db,uint32_t id){
    SkinJson out=SkinJson::object();
    auto head=db.Prepare("SELECT field,text_value FROM skin_extra_snapshots WHERE skin_id=?");head.Bind(1,id);
    while(head.Step()){
        auto key=head.Text(0);
        if(!head.IsNull(1))out[key]=head.Text(1);
        else out[key]=key=="default_dyes"?SkinJson::array():SkinJson::object();
    }
    auto layouts=db.Prepare("SELECT field,variant FROM skin_dye_layouts WHERE skin_id=?");layouts.Bind(1,id);
    while(layouts.Step())if(layouts.Text(0)=="dye_overrides")out.at("dye_overrides")[layouts.Text(1)]=SkinJson::array();
    auto slots=db.Prepare("SELECT field,variant,usable,color_id,material FROM skin_dye_slots WHERE skin_id=? ORDER BY field,variant,ordinal");slots.Bind(1,id);
    while(slots.Step()){
        SkinJson v=nullptr;
        if(slots.Integer(2)){
            v=SkinJson::object();
            if(!slots.IsNull(3))v["color_id"]=slots.Integer(3);
            if(!slots.IsNull(4))v["material"]=slots.Text(4);
        }
        if(slots.Text(0)=="default_dyes")out.at("default_dyes").push_back(std::move(v));
        else out.at("dye_overrides").at(slots.Text(1)).push_back(std::move(v));
    }
    return out;
}
// Layout geometry is admitted only from one coherent verified metadata snapshot.
template<class Checkpoint>
inline std::map<uint32_t,DyeChannels::Geometry> ReadSkinGeometries(Database::Connection& db,
    std::optional<uint32_t> id,Checkpoint checkpoint){
    std::string sql="SELECT l.skin_id,l.field,l.variant,s.ordinal,s.usable FROM skin_dye_layouts l "
        "JOIN skin_extra_snapshots d ON d.skin_id=l.skin_id AND d.field='default_dyes' "
        "JOIN skin_extra_snapshots o ON o.skin_id=l.skin_id AND o.field='dye_overrides' AND o.observed_at=d.observed_at "
        "LEFT JOIN skin_dye_slots s ON s.skin_id=l.skin_id AND s.field=l.field AND s.variant=l.variant";
    if(id)sql+=" WHERE l.skin_id=?";
    sql+=" ORDER BY l.skin_id,l.field,l.variant,s.ordinal";
    auto q=db.Prepare(sql.c_str());
    if(id)q.Bind(1,*id);
    std::map<uint32_t,DyeChannels::Geometry> out;
    while(q.Step()){
        checkpoint();
        auto& g=out[static_cast<uint32_t>(q.Integer(0))];
        DyeChannels::Layout* layout=nullptr;
        if(q.Text(1)=="default_dyes"){
            if(!g.defaults)g.defaults=DyeChannels::UnknownLayout;
            layout=&*g.defaults;
        }else if(q.Text(1)=="dye_overrides"){
            layout=&g.overrides.try_emplace(q.Text(2),DyeChannels::UnknownLayout).first->second;
        }
        if(!layout||q.IsNull(3))continue;
        const auto pos=q.Integer(3),usable=q.Integer(4);
        if(pos<0||pos>=static_cast<int64_t>(DyeChannels::PositionCount)||(usable!=0&&usable!=1))
            throw std::runtime_error("Invalid stored skin geometry");
        (*layout)[static_cast<size_t>(pos)]=static_cast<int>(usable);
    }
    return out;
}
// Return canonical values, including fields owned by the other projection.
inline SkinJson CommittedSkin(Database::Connection& db,uint32_t id){
    auto q=db.Prepare("SELECT name,type,subtype,weight_class,rarity,icon,dye_slot_count,catalog,fashion FROM skins WHERE id=?");
    q.Bind(1,id);if(!q.Step())throw std::runtime_error("Missing committed skin");
    SkinJson row={{"id",id},{"name",q.Text(0)},{"type",q.Text(1)},{"subtype",q.Text(2)},
        {"weight_class",q.Text(3)},{"rarity",q.Text(4)},{"icon",q.Text(5)},
        {"catalog",q.Integer(7)!=0},{"fashion",q.Integer(8)!=0}};
    if(!q.IsNull(6))row["dye_slot_count"]=q.Integer(6);
    auto children=[&](const char* sql,const char* key){
        auto c=db.Prepare(sql);c.Bind(1,id);row[key]=SkinJson::array();
        while(c.Step())row[key].push_back(c.Text(0));
    };
    if(row.at("catalog").get<bool>()){
        children("SELECT value FROM skin_flags WHERE skin_id=? ORDER BY ordinal","flags");
        children("SELECT value FROM skin_restrictions WHERE skin_id=? ORDER BY ordinal","restrictions");
        const auto geometries=ReadSkinGeometries(db,id,[]{});
        const auto g=geometries.find(id);
        if(g!=geometries.end()&&g->second.defaults)row["dye_geometry"]=DyeChannels::GeometryJson(g->second);
    }
    if(row.contains("dye_slot_count"))
        children("SELECT value FROM skin_dye_materials WHERE skin_id=? ORDER BY ordinal","dye_slot_materials");
    return row;
}
inline std::string SkinDataset(SkinProjection p) {
    return p==SkinProjection::Catalog?"skin_catalog":"skin_fashion";
}
// Common metadata is stored once. Catalog and Fashion own their distinct
// completeness flags and child fields. Missing values from a narrower
// projection never erase known details from the other projection.
// Shared transaction-level observation writer; readiness belongs to the caller.
inline void StoreSkinRows(Database::Connection& db,SkinProjection projection,const SkinJson& rows,
                          const SkinRequestStamps* stamps=nullptr,SkinJson* committed=nullptr,const SkinFieldObservations* imported=nullptr){
    if(!rows.is_array()||rows.empty())throw std::runtime_error("Empty skin observations");
    const bool catalog=projection==SkinProjection::Catalog;
    auto old=db.Prepare("SELECT common_verified_at,catalog_verified_at,dye_verified_at FROM skins WHERE id=?");
    auto upsert=db.Prepare(R"SQL(
    INSERT INTO skins(id,name,type,subtype,weight_class,rarity,icon,dye_slot_count,catalog,fashion,
              common_verified_at,catalog_verified_at,dye_verified_at)
    VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?)
    ON CONFLICT(id) DO UPDATE SET
     name=CASE WHEN excluded.common_verified_at>skins.common_verified_at OR skins.common_verified_at=0 THEN excluded.name ELSE skins.name END,
     type=CASE WHEN excluded.type<>'' AND (excluded.common_verified_at>skins.common_verified_at OR skins.type='' OR skins.common_verified_at=0) THEN excluded.type ELSE skins.type END,
     subtype=CASE WHEN excluded.subtype<>'' AND (excluded.common_verified_at>skins.common_verified_at OR skins.subtype='' OR skins.common_verified_at=0) THEN excluded.subtype ELSE skins.subtype END,
     weight_class=CASE WHEN excluded.weight_class<>'' AND (excluded.common_verified_at>skins.common_verified_at OR skins.weight_class='' OR skins.common_verified_at=0) THEN excluded.weight_class ELSE skins.weight_class END,
     rarity=CASE WHEN excluded.rarity<>'' AND (excluded.common_verified_at>skins.common_verified_at OR skins.rarity='' OR skins.common_verified_at=0) THEN excluded.rarity ELSE skins.rarity END,
     icon=CASE WHEN excluded.icon<>'' AND (excluded.common_verified_at>skins.common_verified_at OR skins.icon='' OR skins.common_verified_at=0) THEN excluded.icon ELSE skins.icon END,
     dye_slot_count=CASE WHEN excluded.dye_slot_count IS NOT NULL AND (excluded.dye_verified_at>skins.dye_verified_at OR skins.dye_slot_count IS NULL OR skins.dye_verified_at=0) THEN excluded.dye_slot_count ELSE skins.dye_slot_count END,
     catalog=MAX(skins.catalog,excluded.catalog),
     fashion=MAX(skins.fashion,excluded.fashion),
     common_verified_at=MAX(skins.common_verified_at,excluded.common_verified_at),
     catalog_verified_at=MAX(skins.catalog_verified_at,excluded.catalog_verified_at),
     dye_verified_at=MAX(skins.dye_verified_at,excluded.dye_verified_at)
    WHERE excluded.common_verified_at>skins.common_verified_at
       OR excluded.catalog_verified_at>skins.catalog_verified_at
       OR excluded.dye_verified_at>skins.dye_verified_at
       OR excluded.catalog>skins.catalog OR excluded.fashion>skins.fashion
       OR (skins.common_verified_at=0 AND excluded.name IS NOT skins.name)
       OR (excluded.type<>'' AND (skins.type='' OR skins.common_verified_at=0) AND excluded.type IS NOT skins.type)
       OR (excluded.subtype<>'' AND (skins.subtype='' OR skins.common_verified_at=0) AND excluded.subtype IS NOT skins.subtype)
       OR (excluded.weight_class<>'' AND (skins.weight_class='' OR skins.common_verified_at=0) AND excluded.weight_class IS NOT skins.weight_class)
       OR (excluded.rarity<>'' AND (skins.rarity='' OR skins.common_verified_at=0) AND excluded.rarity IS NOT skins.rarity)
       OR (excluded.icon<>'' AND (skins.icon='' OR skins.common_verified_at=0) AND excluded.icon IS NOT skins.icon)
       OR (excluded.dye_slot_count IS NOT NULL AND (skins.dye_slot_count IS NULL OR skins.dye_verified_at=0)
           AND excluded.dye_slot_count IS NOT skins.dye_slot_count)
    )SQL");
    auto flagsDelete=db.Prepare("DELETE FROM skin_flags WHERE skin_id=?");
    auto flagsInsert=db.Prepare("INSERT INTO skin_flags VALUES(?,?,?)");
    auto restrictionsDelete=db.Prepare("DELETE FROM skin_restrictions WHERE skin_id=?");
    auto restrictionsInsert=db.Prepare("INSERT INTO skin_restrictions VALUES(?,?,?)");
    auto dyesDelete=db.Prepare("DELETE FROM skin_dye_materials WHERE skin_id=?");
    auto dyesInsert=db.Prepare("INSERT INTO skin_dye_materials VALUES(?,?,?)");
    auto children=[](uint32_t id,const SkinJson& row,const char* key,
                     Database::Statement& del,Database::Statement& put) {
        if(!row.contains(key)) return;
        const auto& values=row.at(key);
        if(!values.is_array()) throw std::runtime_error("Invalid skin child list");
        del.Bind(1,id);del.Execute();del.Reset();
        int n=0;
        for(const auto& value:values) {
            put.Bind(1,id);put.Bind(2,n++);put.Bind(3,value.get<std::string>());
            put.Execute();put.Reset();
        }
    };
    auto merged=SkinJson::array();std::set<uint32_t> seen;
    for(const auto& r:rows) {
        const auto id=ReferenceId(r.at("id"));
        if(!id||!seen.insert(id).second)throw std::runtime_error("Invalid or duplicate skin identity");
        const auto* evidence=imported?&imported->at(id):nullptr;
        const int64_t stamp=evidence?evidence->common:stamps?stamps->at(id):0;
        const auto catalogAt=evidence?evidence->catalog:stamp,dyeAt=evidence?evidence->dye:stamp;
        if((stamps||imported)&&stamp<=0)throw std::runtime_error("Invalid skin request stamp");
        old.Bind(1,id);
        const bool exists=old.Step();
        const int64_t catalogStamp=exists?old.Integer(1):0,dyeStamp=exists?old.Integer(2):0;
        if(exists)(void)old.Step();
        old.Reset();
        const bool catalogFields=catalog&&(!evidence||catalogAt>0)&&(!exists||catalogStamp==0||catalogAt>catalogStamp);
        const bool knownDyes=r.contains("dye_slot_count")&&r.at("dye_slot_count").get<int>()>=0;
        const bool dyeFields=knownDyes&&(!evidence||dyeAt>0)&&(!exists||dyeStamp==0||dyeAt>dyeStamp);
        upsert.Bind(1,id);upsert.Bind(2,r.value("name",""));upsert.Bind(3,r.value("type",""));
        upsert.Bind(4,r.value("subtype",""));upsert.Bind(5,r.value("weight_class",""));
        upsert.Bind(6,r.value("rarity",""));upsert.Bind(7,r.value("icon",""));
        const int dyes=r.value("dye_slot_count",-1);
        if(dyes>=0&&dyes<=4&&dyeFields)upsert.Bind(8,dyes);else upsert.BindNull(8);
        if(dyes>4||dyes< -1)throw std::runtime_error("Invalid skin dye count");
        upsert.Bind(9,catalog);upsert.Bind(10,!catalog);
        upsert.Bind(11,stamp);upsert.Bind(12,catalogFields?catalogAt:0);upsert.Bind(13,dyeFields?dyeAt:0);
        upsert.Execute();upsert.Reset();
        if(evidence){
            for(const auto& [field,at]:evidence->extras){
                if(at<=0||!r.contains(field))throw std::runtime_error("Invalid imported skin field stamp");
                StoreSkinExtras(db,id,SkinJson{{field,r.at(field)}},at);
            }
        }else if(r.contains("description")||r.contains("damage_type")||r.contains("default_dyes")||r.contains("dye_overrides"))
            StoreSkinExtras(db,id,r,stamp);
        if(catalogFields) {
            children(id,r,"flags",flagsDelete,flagsInsert);
            children(id,r,"restrictions",restrictionsDelete,restrictionsInsert);
        }
        if(dyeFields)children(id,r,"dye_slot_materials",dyesDelete,dyesInsert);
        if(committed)merged.push_back(CommittedSkin(db,id));
    }

    if(committed)*committed=std::move(merged);
}
inline bool WriteSkins(const std::string& root,SkinProjection projection,const SkinJson& rows,
                       const SkinRequestStamps* stamps=nullptr,SkinJson* committed=nullptr) {
    if(root.empty() || !rows.is_array() || rows.empty()) return false;
    try {
        std::lock_guard<std::mutex> lock(PublicCacheMutex());
        const auto path=Storage::Paths(root).PublicCache();
        std::filesystem::create_directories(path.parent_path());
        return WithPublicCache(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db)->bool{
        
            Database::Transaction tx(db);
            SkinJson merged;
            StoreSkinRows(db,projection,rows,stamps,committed?&merged:nullptr);
            auto fresh=db.Prepare("INSERT INTO reference_freshness VALUES(?,?) ON CONFLICT(dataset) DO UPDATE SET saved_at=excluded.saved_at");
            fresh.Bind(1,SkinDataset(projection));
            fresh.Bind(2,std::chrono::duration_cast<std::chrono::seconds>(
                std::chrono::system_clock::now().time_since_epoch()).count());
            fresh.Execute();tx.Commit();if(committed)*committed=std::move(merged);return true;
        });
    } catch(...) { return false; }
}
struct StoredSkin {
    int64_t id=0;
    std::string name,type,subtype,weightClass,rarity,icon;
    std::optional<int64_t> dyeSlotCount;
    std::vector<std::string> flags,restrictions,dyeMaterials;
    DyeChannels::Geometry dyeGeometry;
};
template<class Checkpoint>
inline std::optional<std::vector<StoredSkin>> ReadStoredSkins(Database::Connection& db,SkinProjection projection,Checkpoint checkpoint) {
    checkpoint();
    auto fresh=db.Prepare("SELECT saved_at FROM reference_freshness WHERE dataset=?");
    fresh.Bind(1,SkinDataset(projection));
    if(!fresh.Step())return std::nullopt;
    const bool catalog=projection==SkinProjection::Catalog;
    std::vector<StoredSkin> out;
    std::map<int64_t,size_t> indexes;
    {
        auto q=db.Prepare(catalog?
            "SELECT id,name,type,subtype,weight_class,rarity,icon,dye_slot_count FROM skins WHERE catalog=1":
            "SELECT id,name,type,subtype,weight_class,rarity,icon,dye_slot_count FROM skins WHERE fashion=1");
        while(q.Step()) {
            checkpoint();
            StoredSkin r;r.id=q.Integer(0);r.name=q.Text(1);r.type=q.Text(2);
            r.subtype=q.Text(3);r.weightClass=q.Text(4);r.rarity=q.Text(5);r.icon=q.Text(6);
            if(!q.IsNull(7))r.dyeSlotCount=q.Integer(7);
            indexes.emplace(r.id,out.size());out.push_back(std::move(r));
        }
    }
    auto children=[&](const char* sql,std::vector<std::string> StoredSkin::*field) {
        auto q=db.Prepare(sql);
        while(q.Step()) {
            checkpoint();
            auto it=indexes.find(q.Integer(0));
            if(it!=indexes.end())(out.at(it->second).*field).push_back(q.Text(1));
        }
    };
    if(catalog) {
        children("SELECT skin_id,value FROM skin_flags ORDER BY skin_id,ordinal",&StoredSkin::flags);
        children("SELECT skin_id,value FROM skin_restrictions ORDER BY skin_id,ordinal",&StoredSkin::restrictions);
        auto geometries=ReadSkinGeometries(db,std::nullopt,checkpoint);
        for(auto& [id,g]:geometries){const auto it=indexes.find(id);if(it!=indexes.end())out.at(it->second).dyeGeometry=std::move(g); }
    } else children("SELECT skin_id,value FROM skin_dye_materials ORDER BY skin_id,ordinal",&StoredSkin::dyeMaterials);
    checkpoint();return out;
}
inline std::optional<std::vector<StoredSkin>> ReadStoredSkins(Database::Connection& db,SkinProjection projection) {
    return ReadStoredSkins(db,projection,[]{});
}
inline std::optional<SkinJson> ReadSkinRows(Database::Connection& db,SkinProjection projection) {
    auto stored=ReadStoredSkins(db,projection);
    if(!stored)return std::nullopt;
    SkinJson out=SkinJson::array();
    for(auto& r:*stored) {
        SkinJson row={{"id",r.id},{"name",std::move(r.name)},{"type",std::move(r.type)},
            {"subtype",std::move(r.subtype)},{"weight_class",std::move(r.weightClass)},
            {"rarity",std::move(r.rarity)},{"icon",std::move(r.icon)}};
        if(r.dyeSlotCount)row["dye_slot_count"]=*r.dyeSlotCount;
        if(!r.flags.empty())row["flags"]=std::move(r.flags);
        if(!r.restrictions.empty())row["restrictions"]=std::move(r.restrictions);
        if(!r.dyeMaterials.empty())row["dye_slot_materials"]=std::move(r.dyeMaterials);
        out.push_back(std::move(row));
    }
    return out;
}
inline std::optional<SkinJson> ReadSkins(const std::string& root,SkinProjection projection) {
    if(root.empty())return std::nullopt;
    std::lock_guard<std::mutex> lock(PublicCacheMutex());
    const auto path=Storage::Paths(root).PublicCache();
    if(!std::filesystem::exists(path))return std::nullopt;
    return WithPublicCache(path,Database::Connection::OpenMode::Existing,[&](Database::Connection& db)->std::optional<SkinJson>{
        Database::Transaction tx(db,Database::Transaction::Mode::Read);
        auto out=ReadSkinRows(db,projection);
        if(!out)return std::nullopt;
        tx.Commit();return out;
    });
}
struct OwnershipSnapshot {
    int64_t fetchedAt=0;
    std::set<uint32_t> ids;
};
// Account-owned skins are implemented in the runtime-only data archive.
bool WriteOwnership(const std::string& root,const std::string& account,const OwnershipSnapshot& snapshot);
std::optional<OwnershipSnapshot> ReadOwnership(const std::string& root,const std::string& account);
} // namespace AlterEgo::Cache
