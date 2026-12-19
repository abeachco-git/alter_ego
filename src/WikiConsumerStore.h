#pragma once
#include "WikiConsumerParser.h"
namespace AlterEgo::WikiConsumers {
inline const char* Key(Dataset d){
    switch(d){
    case Dataset::RaidBounties:return "raid_bounties";
    case Dataset::DailyFractals:return "daily_fractals";
    case Dataset::RecommendedFractals:return "recommended_fractals";
    case Dataset::FractalScales:return "fractal_scales";
    case Dataset::VaultReference:return "vault_reference";
    default:throw std::invalid_argument("Unknown Wiki consumer dataset");
    }
}
struct Age {int64_t qualified=0,attempt=0;};
inline void CreateSchema(Database::Connection& db){
    db.Exec(R"SQL(
CREATE TABLE wiki_consumer_age(dataset TEXT PRIMARY KEY CHECK(dataset IN ('raid_bounties','daily_fractals','recommended_fractals','fractal_scales','vault_reference')),
 qualified_at INTEGER NOT NULL CHECK(qualified_at>=0),attempt_at INTEGER NOT NULL CHECK(attempt_at>=0)) STRICT;
CREATE TABLE wiki_rotation_fact(dataset TEXT NOT NULL CHECK(dataset IN ('raid_bounties','daily_fractals','recommended_fractals','fractal_scales')),
 row_index INTEGER NOT NULL,slot INTEGER NOT NULL,name TEXT NOT NULL,scale INTEGER NOT NULL,observed_at INTEGER NOT NULL CHECK(observed_at>0),
 revision INTEGER NOT NULL CHECK(revision>0),PRIMARY KEY(dataset,row_index,slot)) STRICT;
)SQL");
}
inline Age ReadAge(Database::Connection& db,Dataset kind){
    auto q=db.Prepare("SELECT qualified_at,attempt_at FROM wiki_consumer_age WHERE dataset=?");q.Bind(1,Key(kind));
    return q.Step()?Age{q.Integer(0),q.Integer(1)}:Age{};
}
inline void Mark(Database::Connection& db,Dataset kind,Age age){
    auto q=db.Prepare("INSERT INTO wiki_consumer_age VALUES(?,?,?) ON CONFLICT(dataset) DO UPDATE SET qualified_at=max(qualified_at,excluded.qualified_at),attempt_at=max(attempt_at,excluded.attempt_at) WHERE excluded.qualified_at>wiki_consumer_age.qualified_at OR excluded.attempt_at>wiki_consumer_age.attempt_at");
    q.Bind(1,Key(kind));q.Bind(2,age.qualified);q.Bind(3,age.attempt);q.Execute();
}
inline auto Identity(const RotationFact& f){return std::tie(f.kind,f.row,f.slot);}
inline RotationFacts ReadFacts(Database::Connection& db,Dataset kind,int64_t now){
    RotationFacts out;auto q=db.Prepare("SELECT row_index,slot,name,scale,observed_at,revision FROM wiki_rotation_fact WHERE dataset=?");
    q.Bind(1,Key(kind));
    while(q.Step()){
        if(out.size()>=200)throw std::runtime_error("Excessive rotation facts");
        const auto row=q.Integer(0),slot=q.Integer(1),scale=q.Integer(3);
        if(row<0||row>100||slot<0||slot>12||scale<0||scale>100)continue;
        RotationFact f{kind,static_cast<int>(row),static_cast<int>(slot),q.Text(2),static_cast<int>(scale),q.Integer(4),q.Integer(5)};
        if(Valid(f,now))out.push_back(std::move(f));
    }
    return out;
}
inline size_t MergeFacts(Database::Connection& db,const RotationFacts& facts,int64_t now){
    if(facts.size()>512)throw std::runtime_error("Excessive rotation observation");
    auto q=db.Prepare("INSERT INTO wiki_rotation_fact VALUES(?,?,?,?,?,?,?) ON CONFLICT(dataset,row_index,slot) DO UPDATE SET name=excluded.name,scale=excluded.scale,observed_at=excluded.observed_at,revision=excluded.revision WHERE excluded.observed_at>wiki_rotation_fact.observed_at");
    size_t accepted=0;
    for(const auto& f:facts){
        if(!Valid(f,now))continue;
        bool ambiguous=false;
        for(const auto& other:facts)if(Valid(other,now)&&Identity(f)==Identity(other)&&(other.name!=f.name||other.scale!=f.scale)){ambiguous=true;break;}
        if(ambiguous)continue;
        q.Bind(1,Key(f.kind));q.Bind(2,f.row);q.Bind(3,f.slot);q.Bind(4,f.name);q.Bind(5,f.scale);
        q.Bind(6,f.observed);q.Bind(7,f.revision);q.Execute();q.Reset();++accepted;
    }
    return accepted;
}
// Coherent publication is separate from independent evidence. Never build a
// schedule by splicing rows of different source revisions or observation ages.
inline std::optional<WikiRotations::Raid> RaidCandidate(const RotationFacts& facts,int64_t now,int64_t anchorObserved,
    const std::vector<std::string>& membership){
    if(facts.size()!=36||anchorObserved<=0||anchorObserved>now||now/86400!=anchorObserved/86400)return {};
    WikiRotations::Raid r;
    r.observed=now;r.anchorUtc=anchorObserved-anchorObserved%86400;r.anchorObserved=anchorObserved;
    r.revision=facts.front().revision;
    std::set<std::pair<int,int>> seen;
    for(const auto& f:facts){
        if(f.kind!=Dataset::RaidBounties||f.revision!=r.revision||f.observed!=now||!Valid(f,now)||!seen.emplace(f.row,f.slot).second)return {};
        r.names[f.row][f.slot]=f.name;
        if(f.row==0||f.row==3)r.names[f.row][f.slot+6]=f.name;
    }
    for(int i=0;i<12;++i){
        r.anchorSet=i;
        if(WikiRotations::Valid(r,now)&&WikiRotations::AnchorMatches(r,membership,anchorObserved))return r;
    }
    return {};
}
}
