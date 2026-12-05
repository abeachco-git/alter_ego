#pragma once
// Portable normalized supplementary observations. A source ID is not a
// unique objective identity. Context and original observation age are retained.
#include "Database.h"
#include "WikiQualification.h"
namespace AlterEgo::VaultObjectiveFacts {
struct Observation {
    int period=0;
    std::string track,title;
    int acclaim=0;
    std::string expansion;
    uint32_t sourceId=0;
    int64_t observed=0,revision=0;
    bool embedded=false;
};
using Snapshot=std::vector<Observation>;
inline auto Identity(const Observation& o){return std::tie(o.period,o.track,o.title,o.acclaim,o.sourceId);}
inline bool Valid(const Observation& o,int64_t now){
    using RefreshEngine::ValidExactText;
    const bool expansion=o.expansion=="End of Dragons"||o.expansion=="Visions of Eternity"||
        o.expansion=="Path of Fire"||o.expansion=="Heart of Thorns"||
        o.expansion=="Secrets of the Obscure"||o.expansion=="Janthir Wilds";
    return o.period>=0&&o.period<=2&&(o.track=="PvE"||o.track=="PvP"||o.track=="WvW")&&
        ValidExactText(o.title)&&o.title.size()<=960&&o.acclaim>0&&o.acclaim<=10000&&expansion&&
        o.observed>0&&o.observed<=now&&o.revision>=0&&(o.embedded||o.revision>0);
}
inline void CreateSchema(Database::Connection& db){
    db.Exec(R"SQL(CREATE TABLE wiki_vault_fact(
        period INTEGER NOT NULL CHECK(period BETWEEN 0 AND 2),
        track TEXT NOT NULL CHECK(track IN ('PvE','PvP','WvW')),
        title TEXT NOT NULL CHECK(length(title)>0),
        acclaim INTEGER NOT NULL CHECK(acclaim BETWEEN 1 AND 10000),
        source_id INTEGER NOT NULL CHECK(source_id BETWEEN 0 AND 4294967295),
        expansion TEXT NOT NULL, observed_at INTEGER NOT NULL CHECK(observed_at>0),
        revision INTEGER NOT NULL CHECK(revision>=0), embedded INTEGER NOT NULL CHECK(embedded IN (0,1)),
        PRIMARY KEY(period,track,title,acclaim,source_id)) STRICT;)SQL");
}
inline Snapshot Read(Database::Connection& db,int64_t now){
    Snapshot out;
    auto q=db.Prepare("SELECT period,track,title,acclaim,source_id,expansion,observed_at,revision,embedded FROM wiki_vault_fact ORDER BY period,track,title,acclaim,source_id");
    while(q.Step()){
        if(out.size()>=2000)throw std::runtime_error("Excessive Vault reference facts");
        Observation o{static_cast<int>(q.Integer(0)),q.Text(1),q.Text(2),static_cast<int>(q.Integer(3)),
            q.Text(5),static_cast<uint32_t>(q.Integer(4)),q.Integer(6),q.Integer(7),q.Integer(8)!=0};
        if(!Valid(o,now))continue;
        out.push_back(std::move(o));
    }
    return out;
}
// Caller owns the write transaction. There is no removal authority.
// Missing and malformed neighbors do not erase or restamp valid facts.
inline void Merge(Database::Connection& db,const Snapshot& observations,
        WikiAcquisition::Qualification qualification,int64_t now){
    if(observations.size()>2000)throw std::runtime_error("Excessive Vault reference observation");
    if(!WikiAcquisition::ApplyFact(qualification,now,0,true))return;
    auto insert=db.Prepare("INSERT INTO wiki_vault_fact VALUES(?,?,?,?,?,?,?,?,?) ON CONFLICT(period,track,title,acclaim,source_id) DO UPDATE SET expansion=excluded.expansion,observed_at=excluded.observed_at,revision=excluded.revision,embedded=excluded.embedded WHERE excluded.observed_at>wiki_vault_fact.observed_at");
    for(const auto& o:observations){
        if(!Valid(o,now))continue;
        bool ambiguous=false;
        for(const auto& other:observations){
            if(Valid(other,now)&&Identity(o)==Identity(other)&&o.expansion!=other.expansion){
                ambiguous=true;break;
            }
        }
        if(ambiguous)continue;
        insert.Bind(1,o.period);insert.Bind(2,o.track);insert.Bind(3,o.title);insert.Bind(4,o.acclaim);
        insert.Bind(5,o.sourceId);insert.Bind(6,o.expansion);insert.Bind(7,o.observed);
        insert.Bind(8,o.revision);insert.Bind(9,o.embedded?1:0);insert.Execute();insert.Reset();
    }
    if(db.Scalar("SELECT count(*) FROM wiki_vault_fact")>2000)
        throw std::runtime_error("Excessive Vault reference facts");
}
}
