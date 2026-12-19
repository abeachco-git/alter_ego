#pragma once
#include "WikiCacheSchema.h"
#include "ArtworkIndex.h"
#include <map>
#include <optional>
#include "WikiFreshness.h"
#include <array>
#include <limits>

namespace AlterEgo::Cache::Wiki {
using Json = nlohmann::json;
enum class Kind { Metadata, Failures };
inline const char* Name(Kind kind) { return kind==Kind::Metadata ? "metadata" : "failures"; }
inline constexpr std::array<const char*,8> Fields{
    "acquisition","collection","set","vendor","vendor_location","vendor_waypoint","vendor_cost","vendor_cost_keys"
};
inline int64_t SkinId(const std::string& key) {
    size_t used=0;
    auto id=std::stoull(key,&used);
    if (used!=key.size() || std::to_string(id)!=key || !id || id>std::numeric_limits<uint32_t>::max())
        throw std::runtime_error("Invalid wiki skin identity");
    return static_cast<int64_t>(id);
}
inline Json Normalize(Kind kind,const Json& input) {
    if(!input.is_object()) throw std::runtime_error("Invalid wiki snapshot");
    Json result=Json::object();
    if(kind==Kind::Metadata) {
        for(const auto& [key,entry]:input.items()) {
            SkinId(key);
            if(!entry.is_object()) throw std::runtime_error("Invalid wiki metadata entry");
            Json row=Json::object();
            for(auto field:Fields) {
                const auto value=entry.value(field,std::string{});
                if(!value.empty()) row[field]=value;
            }
            if(!row.empty()) result[key]=std::move(row);
        }
    } else {
        result["skins"]=Json::object();result["currencies"]=Json::object();
        const auto& skins=input.at("skins");
        const auto& currencies=input.at("currencies");
        if(!skins.is_object() || !currencies.is_object()) throw std::runtime_error("Invalid wiki failures");
        for(const auto& [key,value]:skins.items()) {
            SkinId(key);
            if(!value.is_number_integer() || value.get<int64_t>()<0) throw std::runtime_error("Invalid wiki failure time");
            result["skins"][key]=value;
        }
        for(const auto& [key,value]:currencies.items()) {
            if(key.empty() || !value.is_number_integer() || value.get<int64_t>()<0) throw std::runtime_error("Invalid currency failure");
            result["currencies"][key]=value;
        }
    }
    return result;
}
inline bool Present(Database::Connection& db,Kind kind) {
    auto q=db.Prepare("SELECT 1 FROM wiki_cache_state WHERE kind=?");
    q.Bind(1,std::string(Name(kind)));return q.Step();
}
inline void Replace(Database::Connection& db,Kind kind,const Json& data) {
    Database::Transaction tx(db);
    if(kind==Kind::Metadata) {
        db.Exec("DELETE FROM wiki_skin_metadata");
        auto put=db.Prepare("INSERT INTO wiki_skin_metadata VALUES(?,?,?,?,?,?,?,?,?)");
        for(const auto& [key,row]:data.items()) {
            put.Bind(1,SkinId(key));
            for(size_t i=0;i<Fields.size();++i) put.Bind(static_cast<int>(i+2),row.value(Fields[i],std::string{}));
            put.Execute();put.Reset();
        }
    } else {
        db.Exec("DELETE FROM wiki_skin_failures; DELETE FROM wiki_currency_failures");
        auto skin=db.Prepare("INSERT INTO wiki_skin_failures VALUES(?,?)");
        auto currency=db.Prepare("INSERT INTO wiki_currency_failures VALUES(?,?)");
        for(const auto& [key,value]:data.at("skins").items()) {
            skin.Bind(1,SkinId(key));skin.Bind(2,value.get<int64_t>());skin.Execute();skin.Reset();
        }
        for(const auto& [key,value]:data.at("currencies").items()) {
            currency.Bind(1,key);currency.Bind(2,value.get<int64_t>());currency.Execute();currency.Reset();
        }
    }
    if(kind==Kind::Metadata)db.Exec("INSERT OR IGNORE INTO wiki_cache_state VALUES('metadata')");
    tx.Commit();
}
// Caller owns the read transaction, including snapshot presence checks.
inline Json ProjectRows(Database::Connection& db,Kind kind) {
    Json out=Json::object();
    if(kind==Kind::Metadata) {
        auto q=db.Prepare("SELECT * FROM wiki_skin_metadata ORDER BY skin_id");
        while(q.Step()) {
            Json row=Json::object();
            for(size_t i=0;i<Fields.size();++i) {
                auto value=q.Text(static_cast<int>(i+1));
                if(!value.empty()) row[Fields[i]]=std::move(value);
            }
            out[std::to_string(q.Integer(0))]=std::move(row);
        }
    } else {
        out["skins"]=Json::object();out["currencies"]=Json::object();
        auto skin=db.Prepare("SELECT skin_id,failed_at FROM wiki_skin_failures");
        while(skin.Step()) out["skins"][std::to_string(skin.Integer(0))]=skin.Integer(1);
        auto currency=db.Prepare("SELECT currency,failed_at FROM wiki_currency_failures");
        while(currency.Step()) out["currencies"][currency.Text(0)]=currency.Integer(1);
    }
    return out;
}
inline Json Project(Database::Connection& db,Kind kind) {
    Database::Transaction tx(db,Database::Transaction::Mode::Read);
    auto out=ProjectRows(db,kind);
    tx.Commit();return out;
}
inline bool Write(const std::string& root,Kind kind,const Json& input) {
    try {
        auto data=Normalize(kind,input);
        if(root.empty())return false;
        auto replace=[&](Database::Connection& db){Replace(db,kind,data);return true;};
        if(kind==Kind::Failures)return ArtworkIndex::WithDb(Storage::Paths(root).ArtworkCache(),replace);
        return WithDb(root,replace);
    } catch(...) {return false;}
}
// Native presence wins, including a deliberately empty snapshot. Missing
// observations are rebuilt by existing retrieval; old experimental files are untouched.
inline std::optional<Json> Read(const std::string& root,Kind kind) {
    if(root.empty())return std::nullopt;
    const Storage::Paths paths(root);
    if(kind==Kind::Failures){
        if(!std::filesystem::exists(paths.ArtworkCache()))return std::nullopt;
        return ArtworkIndex::WithDb(paths.ArtworkCache(),[&](auto& db){return Project(db,kind);});
    }
    if(!std::filesystem::exists(paths.WikiCache()))return std::nullopt;
    return WikiCacheOwner().Call(paths.WikiCache(),Database::Connection::OpenMode::Existing,[&](Database::Connection& db)->std::optional<Json>{
        Database::Transaction tx(db,Database::Transaction::Mode::Read);
        std::optional<Json> value;
        if(Present(db,kind))value=ProjectRows(db,kind);
        tx.Commit();return value;
    });
}
inline std::map<uint32_t,WikiFreshness::Stamp> ReadFreshness(Database::Connection& db) {
    std::map<uint32_t,WikiFreshness::Stamp> out;
    auto q=db.Prepare("SELECT skin_id,success,attempt FROM wiki_skin_freshness");
    while(q.Step())out[static_cast<uint32_t>(q.Integer(0))]={q.Integer(1),q.Integer(2)};
    return out;
}
inline void MarkAttempt(Database::Connection& db,uint32_t id,int64_t now) {
    auto q=db.Prepare("INSERT INTO wiki_skin_freshness VALUES(?,0,?) ON CONFLICT(skin_id) DO UPDATE SET attempt=MAX(wiki_skin_freshness.attempt,excluded.attempt)");
    q.Bind(1,id);q.Bind(2,now);q.Execute();
}
inline void StoreVerified(Database::Connection& db,uint32_t id,const Json& row,int64_t now) {
    const auto normalized=Normalize(Kind::Metadata,Json{{std::to_string(id),row}});
    if(normalized.empty()||now<=0)throw std::runtime_error("Incomplete Wiki acquisition metadata");
    Database::Transaction tx(db);
    auto existing=db.Prepare("SELECT success FROM wiki_skin_freshness WHERE skin_id=?");
    existing.Bind(1,id);
    if(existing.Step()&&existing.Integer(0)>now)throw std::runtime_error("Older Wiki acquisition snapshot");
    auto prior=db.Prepare("SELECT acquisition,collection,set_name,vendor_name,vendor_location,vendor_waypoint,vendor_cost,vendor_cost_keys FROM wiki_skin_metadata WHERE skin_id=?");
    prior.Bind(1,id);
    if(prior.Step())for(size_t i=0;i<Fields.size();++i)
        if(!prior.Text(static_cast<int>(i)).empty() && row.value(Fields[i],std::string{}).empty())
            throw std::runtime_error("Incomplete Wiki acquisition metadata");
    auto put=db.Prepare("INSERT INTO wiki_skin_metadata VALUES(?,?,?,?,?,?,?,?,?) ON CONFLICT(skin_id) DO UPDATE SET acquisition=excluded.acquisition,collection=excluded.collection,set_name=excluded.set_name,vendor_name=excluded.vendor_name,vendor_location=excluded.vendor_location,vendor_waypoint=excluded.vendor_waypoint,vendor_cost=excluded.vendor_cost,vendor_cost_keys=excluded.vendor_cost_keys");
    put.Bind(1,id);
    for(size_t i=0;i<Fields.size();++i)put.Bind(static_cast<int>(i+2),row.value(Fields[i],std::string{}));
    put.Execute();
    auto stamp=db.Prepare("INSERT INTO wiki_skin_freshness VALUES(?,?,?) ON CONFLICT(skin_id) DO UPDATE SET success=excluded.success,attempt=max(attempt,excluded.attempt)");
    stamp.Bind(1,id);stamp.Bind(2,now);stamp.Bind(3,now);stamp.Execute();
    db.Exec("INSERT OR IGNORE INTO wiki_cache_state VALUES('metadata')");
    tx.Commit();
}
// Local-only Wiki source/retry evidence. Raw source is bounded, validated and
// kept out of a distributable public seed until separately reviewed.
struct SpecialEventSnapshot { WikiFreshness::Stamp stamp; std::string body; };
inline SpecialEventSnapshot ReadSpecialEvent(Database::Connection& db,int64_t now) {
    SpecialEventSnapshot out;
    auto q=db.Prepare("SELECT success,attempt,body FROM wiki_special_event WHERE singleton=1");
    if(!q.Step())return out;
    const auto success=q.Integer(0),attempt=q.Integer(1);
    auto body=q.Text(2);
    if(attempt>0&&attempt<=now)out.stamp.attempt=attempt;
    if(WikiFreshness::ValidSpecialBody(body)){
        out.body=std::move(body);
        if(success>0&&success<=now)out.stamp.success=success;
    }
    return out;
}
// Single-flight caller owns request admission. Never turn a failed attempt
// into new successful evidence or erase a previously accepted source.
inline void MarkSpecialEventAttempt(Database::Connection& db,int64_t attempt,int64_t checkedNow=0) {
    if(!checkedNow)checkedNow=attempt;
    if(attempt<=0||attempt>checkedNow)throw std::runtime_error("Invalid Wiki special-event attempt");
    auto q=db.Prepare("INSERT INTO wiki_special_event VALUES(1,0,?,'') ON CONFLICT(singleton) DO UPDATE SET attempt=CASE WHEN attempt>? THEN excluded.attempt ELSE max(attempt,excluded.attempt) END");
    q.Bind(1,attempt);q.Bind(2,checkedNow);q.Execute();
}
inline void StoreSpecialEventVerified(Database::Connection& db,const SpecialEventSnapshot& value,int64_t checkedNow=0) {
    if(!checkedNow)checkedNow=value.stamp.success;
    if(value.stamp.success<=0||value.stamp.attempt<=0||value.stamp.success<value.stamp.attempt||value.stamp.success>checkedNow||
       !WikiFreshness::ValidSpecialBody(value.body))
        throw std::runtime_error("Invalid Wiki special-event observation");
    Database::Transaction tx(db);
    auto q=db.Prepare("INSERT INTO wiki_special_event VALUES(1,?,?,?) ON CONFLICT(singleton) DO UPDATE SET success=excluded.success,attempt=CASE WHEN attempt>? THEN excluded.attempt ELSE max(attempt,excluded.attempt) END,body=excluded.body WHERE excluded.success>=success OR success>?");
    // A failed attempt write must not prevent the successful response from
    // being stored. The runtime admits only one special-event worker.
    q.Bind(1,value.stamp.success);q.Bind(2,value.stamp.attempt);q.Bind(3,value.body);q.Bind(4,checkedNow);q.Bind(5,checkedNow);q.Execute();
    tx.Commit();
}
}
