#pragma once
#include "CharacterActivity.h"
#include "CharacterIdentityStore.h"
#include "AccountCacheSchema.h"

namespace AlterEgo::CharacterActivity {
// No cross-file transaction. Commit durable history first; only the exact
// matching private generation may contribute verification. Random tokens
// prevent accidental reuse even after durable owner recreation.
struct DurableSnapshot {std::string generation;Snapshot data;};
inline void BindIdentity(Database::Statement& q,const Key& key,const Entry& e){
    q.Bind(1,key.first);q.Bind(2,key.second);q.Bind(3,e.bindingId);q.Bind(4,e.bindingRevision);
    q.Bind(5,e.evidence.created);q.Bind(6,e.evidence.profession);q.Bind(7,e.evidence.race);
}
inline Entry ReadIdentity(Database::Statement& q){
    Entry e;e.bindingId=q.Integer(2);e.bindingRevision=q.Integer(3);
    e.evidence={q.Text(4),q.Text(5),q.Text(6)};return e;
}
inline std::string WriteDurable(Database::Connection& db,const Snapshot& snapshot){
    Database::Transaction tx(db);
    db.Exec("DELETE FROM activity_history; DELETE FROM activity_pending_logins; "
            "DELETE FROM activity_generation; INSERT INTO activity_generation VALUES(1,lower(hex(randomblob(16))));");
    auto mark=db.Prepare("SELECT generation FROM activity_generation WHERE id=1");
    if(!mark.Step())throw std::runtime_error("Missing activity generation");
    const auto generation=mark.Text(0);
    if(mark.Step())throw std::runtime_error("Duplicate activity generation");
    auto put=db.Prepare("INSERT INTO activity_history(account,character,binding_id,binding_revision,created,profession,race,detached,last_seen,login,historical_login,specialization,spec_changed) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?)");
    const auto row=[&](const Key& key,const Entry& e,bool detached){
        BindIdentity(put,key,e);put.Bind(8,int64_t(detached));put.Bind(9,e.lastSeen);
        put.Bind(10,e.login);put.Bind(11,e.historicalLogin);put.Bind(12,int64_t(e.spec));
        put.Bind(13,e.specChanged);put.Execute();put.Reset();
    };
    for(const auto& [key,e]:snapshot.rows)row(key,e,false);
    for(const auto& [ref,d]:snapshot.detached)row({ref.account,d.name},d.entry,true);
    auto pending=db.Prepare("INSERT INTO activity_pending_logins VALUES(?,?,?,?,?,?)");
    const auto login=[&](const PortableLogin& p,int64_t stamp){
        pending.Bind(1,p.key.first);pending.Bind(2,p.key.second);pending.Bind(3,p.evidence.created);
        pending.Bind(4,p.evidence.profession);pending.Bind(5,p.evidence.race);
        pending.Bind(6,stamp);pending.Execute();pending.Reset();
    };
    for(const auto& [key,stamp]:snapshot.unresolved)login({key,{}},stamp);
    for(const auto& [p,stamp]:snapshot.pending)login(p,stamp);
    tx.Commit();return generation;
}
inline DurableSnapshot ReadDurable(Database::Connection& db){
    Database::Transaction tx(db,Database::Transaction::Mode::Read);
    DurableSnapshot out;
    auto mark=db.Prepare("SELECT generation FROM activity_generation WHERE id=1");
    if(mark.Step())out.generation=mark.Text(0);
    auto rows=db.Prepare("SELECT account,character,binding_id,binding_revision,created,profession,race,detached,last_seen,login,historical_login,specialization,spec_changed FROM activity_history");
    while(rows.Step()){
        if(out.generation.empty())throw std::runtime_error("Missing durable activity generation");
        Key key{rows.Text(0),rows.Text(1)};auto e=ReadIdentity(rows);
        e.lastSeen=rows.Integer(8);e.login=rows.Integer(9);e.historicalLogin=rows.Integer(10);
        e.spec=static_cast<uint32_t>(rows.Integer(11));e.specChanged=rows.Integer(12);
        if(rows.Integer(7)){
            const CharacterIdentity::Ref ref{key.first,e.bindingId};
            if(!out.data.detached.emplace(ref,Detached{key.second,std::move(e)}).second)
                throw std::runtime_error("Duplicate detached activity identity");
        }else if(!out.data.rows.emplace(key,std::move(e)).second)
            throw std::runtime_error("Duplicate activity address");
    }
    auto pending=db.Prepare("SELECT account,character,created,profession,race,login FROM activity_pending_logins");
    while(pending.Step()){
        if(out.generation.empty())throw std::runtime_error("Missing durable activity generation");
        PortableLogin p{{pending.Text(0),pending.Text(1)},{pending.Text(2),pending.Text(3),pending.Text(4)}};
        const auto stamp=pending.Integer(5);
        if(p.evidence==CharacterIdentity::Evidence{})out.data.unresolved.emplace(p.key,stamp);
        else if(p.HasEvidence())out.data.pending.emplace(std::move(p),stamp);
        else throw std::runtime_error("Invalid pending activity identity");
    }
    tx.Commit();return out;
}
inline void WritePrivate(Database::Connection& db,const std::string& generation,const Snapshot& snapshot){
    Database::Transaction tx(db);
    db.Exec("DELETE FROM activity_scopes; DELETE FROM activity_cache_generation;");
    auto mark=db.Prepare("INSERT INTO activity_cache_generation VALUES(1,?)");
    mark.Bind(1,generation);mark.Execute();
    auto put=db.Prepare("INSERT INTO activity_scopes VALUES(?,?,?,?,?,?,?,?,?,?,?,?)");
    for(const auto& [key,e]:snapshot.rows){
        // No unbound named scope may be reused across sessions.
        if(!key.second.empty()&&e.bindingId<=0)continue;
        for(const auto& [name,s]:e.scopes){
            BindIdentity(put,key,e);put.Bind(8,name);put.Bind(9,s.success);
            put.Bind(10,s.attempt);put.Bind(11,s.covered);put.Bind(12,s.specCovered);
            put.Execute();put.Reset();
        }
    }
    tx.Commit();
}
inline bool ReadPrivate(Database::Connection& db,DurableSnapshot& snapshot){
    Database::Transaction tx(db,Database::Transaction::Mode::Read);
    auto mark=db.Prepare("SELECT generation FROM activity_cache_generation WHERE id=1");
    if(snapshot.generation.empty()||!mark.Step()||mark.Text(0)!=snapshot.generation)return false;
    if(mark.Step())throw std::runtime_error("Duplicate activity cache generation");
    std::map<Key,std::map<std::string,Scope>> verified;
    auto rows=db.Prepare("SELECT account,character,binding_id,binding_revision,created,profession,race,scope,success,attempt,covered,spec_covered FROM activity_scopes");
    while(rows.Step()){
        const Key key{rows.Text(0),rows.Text(1)};const auto identity=ReadIdentity(rows);
        const auto prior=snapshot.data.rows.find(key);
        if(prior==snapshot.data.rows.end())continue;
        const auto& e=prior->second;
        if((!key.second.empty()&&e.bindingId<=0)||e.bindingId!=identity.bindingId||
           e.bindingRevision!=identity.bindingRevision||!(e.evidence==identity.evidence))continue;
        const auto name=rows.Text(7);
        Scope s{rows.Integer(8),rows.Integer(9),rows.Integer(10),rows.Integer(11),0,{}};
        if(!CharacterIdentity::Text(name)||s.success<0||s.attempt<0||s.covered<0||s.specCovered<0||
           s.covered>e.lastSeen||s.specCovered>std::max(e.specChanged,e.login))
            throw std::runtime_error("Invalid activity scope evidence");
        verified[key].emplace(name,std::move(s));
    }
    tx.Commit();
    for(auto& [key,scopes]:verified)snapshot.data.rows.at(key).scopes=std::move(scopes);
    return true;
}
struct SaveResult {bool durable=false,complete=false;};
// No activity mutex or transaction spans owner waits. Private failure
// retains durable history and the caller's dirty revision.
inline SaveResult Persist(const std::string& root,const Snapshot& snapshot){
    if(root.empty())return {};
    const Storage::Paths paths(root);
    SaveResult result;
    try{
        std::filesystem::create_directories(paths.Accounts().parent_path());
        const auto generation=CharacterIdentity::WithRegistry(paths.Accounts(),Database::Connection::OpenMode::Create,
            [&](Database::Connection& db){return WriteDurable(db,snapshot);});
        result.durable=true;
        std::lock_guard<std::mutex> lock(Cache::AccountCacheMutex());
        std::filesystem::create_directories(paths.AccountCache().parent_path());
        Cache::WithAccountCache(paths.AccountCache(),Database::Connection::OpenMode::Create,
            [&](Database::Connection& db){WritePrivate(db,generation,snapshot);});
        result.complete=true;
    }catch(...){/* existing owner retained */}
    return result;
}
inline Tracker RestoreFromDisk(const std::string& root,bool* privateMatched=nullptr){
    if(root.empty())throw std::runtime_error("Missing activity root");
    const Storage::Paths paths(root);
    DurableSnapshot snapshot;
    if(std::filesystem::exists(paths.Accounts()))
        snapshot=CharacterIdentity::WithRegistry(paths.Accounts(),Database::Connection::OpenMode::Existing,
            [](Database::Connection& db){return ReadDurable(db);});
    bool matched=snapshot.generation.empty();
    try{
        std::lock_guard<std::mutex> lock(Cache::AccountCacheMutex());
        if(!snapshot.generation.empty()&&std::filesystem::exists(paths.AccountCache()))
            matched=Cache::WithAccountCache(paths.AccountCache(),Database::Connection::OpenMode::Existing,
                [&](Database::Connection& db){return ReadPrivate(db,snapshot);});
    }catch(...){/* disposable owner unavailable; retain durable evidence */}
    if(privateMatched)*privateMatched=matched;
    Tracker tracker;tracker.Restore(std::move(snapshot.data));return tracker;
}
inline PortableLogins ExportDurableHistory(const std::string& root){
    const auto path=Storage::Paths(root).Accounts();
    if(!std::filesystem::exists(path))return {};
    CharacterIdentity::RegistryConnection db(path.u8string(),Database::Connection::OpenMode::ReadOnly);
    Tracker tracker;tracker.Restore(ReadDurable(db).data);
    return tracker.PortableHistory();
}
} // namespace AlterEgo::CharacterActivity
