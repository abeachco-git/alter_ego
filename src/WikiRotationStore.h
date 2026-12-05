#pragma once
// Normalized rotation units. Ordered schedules and their required dependencies
// are atomic qualification units; partial observations cannot replace them.
#include "Database.h"
#include "WikiQualification.h"
#include "RaidEncounterCatalog.h"
#include <array>
#include <set>
namespace ClearsRotation {
inline std::string Normalize(const std::string& name) {
    std::string s;
    for (unsigned char ch : name)
        if (std::isalnum(ch)) s.push_back(static_cast<char>(std::tolower(ch)));
    // Raid identities use the same catalog as display labels; keep existing
    // normalization tokens for the public rotation and compatibility tests.
    if (const auto* raid=AlterEgo::RaidEncounterCatalog::Find(name);raid && *raid->canonical) {
        s=AlterEgo::RaidEncounterCatalog::Fold(raid->canonical);
    }
    // Wiki and weekly achievement names for the same encounter differ.
    if (s == "sloth") return "slothasor";
    if (s == "mursaat") return "mursaatoverseer";
    if (s == "adina") return "cardinaladina";
    if (s == "sabir") return "cardinalsabir";
    if (s == "gorsevalthemultifarious") return "gorseval";
    if (s == "sabethathesaboteur") return "sabetha";
    if (s == "cairntheindomitable") return "cairn";
    if (s == "matthiasgabrel") return "matthias";
    if (s == "voiceofthefallenandclawofthefallen") return "voiceandclawofthefallen";
    if (s == "raidbountyvoiceandclawofthefallen") return "voiceandclawofthefallen";
    if (s.rfind("raidbounty", 0) == 0) return Normalize(s.substr(10));
    return s;
}

}
namespace AlterEgo::WikiRotations {
using Bounties=std::array<std::array<std::string,12>,4>;
struct FractalSet {
    std::array<std::string,3> dailies;
    std::array<int,3> recScales;
    std::array<std::string,3> recNames;
};
struct Raid {
    Bounties names{};
    int64_t observed=0,revision=0,anchorUtc=0,anchorObserved=0;
    int anchorSet=-1;
    bool embedded=false;
};
struct Fractals {
    std::array<FractalSet,15> sets{};
    std::array<std::string,101> scales{};
    int64_t observed=0,dailyRevision=0,recommendedRevision=0,scalesRevision=0,indexRevision=0;
    bool embedded=false;
};
inline constexpr int64_t Day=86400;
inline bool NameValid(const std::string& n){return n.size()<=240&&RefreshEngine::ValidExactText(n)&&!ClearsRotation::Normalize(n).empty();}
inline bool Valid(const Raid& r,int64_t now){
    if(r.observed<=0||r.observed>now||r.anchorUtc<=0||r.anchorUtc%Day||r.anchorSet<0||r.anchorSet>=12||
       r.anchorObserved<r.anchorUtc||r.anchorObserved>=r.anchorUtc+Day||r.anchorObserved>now||
       r.revision<0||(!r.embedded&&r.revision<=0))return false;
    std::set<std::array<std::string,4>> memberships;
    for(size_t col=0;col<4;++col){
        const size_t count=col==0||col==3?6:12;
        std::set<std::string> names;
        for(size_t day=0;day<12;++day){
            const auto& n=r.names[col][day];
            if(!NameValid(n)||n!=r.names[col][day%count])return false;
            if(day<count&&!names.insert(ClearsRotation::Normalize(n)).second)return false;
        }
    }
    for(size_t day=0;day<12;++day){
        std::array<std::string,4> row{};
        for(size_t col=0;col<4;++col)row[col]=ClearsRotation::Normalize(r.names[col][day]);
        std::sort(row.begin(),row.end());
        if(std::adjacent_find(row.begin(),row.end())!=row.end()||!memberships.insert(row).second)return false;
    }
    return true;
}
inline bool Valid(const Fractals& f,int64_t now){
    if(f.observed<=0||f.observed>now||f.dailyRevision<0||f.recommendedRevision<0||f.scalesRevision<0||f.indexRevision<0||
       (!f.embedded&&(!f.dailyRevision||!f.recommendedRevision||!f.scalesRevision||!f.indexRevision))||!f.scales[0].empty())return false;
    std::set<std::string> names;
    for(size_t i=1;i<f.scales.size();++i){
        if(!NameValid(f.scales[i]))return false;
        names.insert(f.scales[i]);
    }
    std::set<std::array<std::string,3>> memberships;
    for(const auto& row:f.sets){
        std::array<std::string,3> normalized{};
        for(size_t i=0;i<3;++i){
            if(!names.count(row.dailies[i]))return false;
            normalized[i]=ClearsRotation::Normalize(row.dailies[i]);
            const auto scale=row.recScales[i];
            if(scale<static_cast<int>(i)*25+1||scale>static_cast<int>(i+1)*25||f.scales[scale]!=row.recNames[i])return false;
        }
        std::sort(normalized.begin(),normalized.end());
        if(std::adjacent_find(normalized.begin(),normalized.end())!=normalized.end()||!memberships.insert(normalized).second)return false;
    }
    return true;
}
inline bool AnchorMatches(const Raid& r,const std::vector<std::string>& live,int64_t observation){
    if(live.size()!=4||observation!=r.anchorObserved||r.anchorSet<0||r.anchorSet>=12)return false;
    std::array<std::string,4> names{},expected{};
    for(size_t i=0;i<4;++i){names[i]=ClearsRotation::Normalize(live[i]);expected[i]=ClearsRotation::Normalize(r.names[i][r.anchorSet]);}
    std::sort(names.begin(),names.end());std::sort(expected.begin(),expected.end());
    return !names.front().empty()&&std::adjacent_find(names.begin(),names.end())==names.end()&&names==expected;
}
inline void CreateSchema(Database::Connection& db){
    db.Exec(R"SQL(
CREATE TABLE wiki_raid_rotation(singleton INTEGER PRIMARY KEY CHECK(singleton=1), observed_at INTEGER NOT NULL,
 revision INTEGER NOT NULL, anchor_utc INTEGER NOT NULL, anchor_observed INTEGER NOT NULL, anchor_set INTEGER NOT NULL,
 embedded INTEGER NOT NULL CHECK(embedded IN (0,1))) STRICT;
CREATE TABLE wiki_raid_rotation_name(column_index INTEGER NOT NULL CHECK(column_index BETWEEN 0 AND 3),
 set_index INTEGER NOT NULL CHECK(set_index BETWEEN 0 AND 11), name TEXT NOT NULL,
 PRIMARY KEY(column_index,set_index)) STRICT;
CREATE TABLE wiki_fractal_rotation(singleton INTEGER PRIMARY KEY CHECK(singleton=1), observed_at INTEGER NOT NULL,
 daily_revision INTEGER NOT NULL,recommended_revision INTEGER NOT NULL,scales_revision INTEGER NOT NULL,index_revision INTEGER NOT NULL,
 embedded INTEGER NOT NULL CHECK(embedded IN (0,1))) STRICT;
CREATE TABLE wiki_fractal_rotation_scale(scale INTEGER PRIMARY KEY CHECK(scale BETWEEN 1 AND 100), name TEXT NOT NULL) STRICT;
CREATE TABLE wiki_fractal_rotation_set(set_index INTEGER NOT NULL CHECK(set_index BETWEEN 0 AND 14),
 slot INTEGER NOT NULL CHECK(slot BETWEEN 0 AND 2), daily_name TEXT NOT NULL, recommended_scale INTEGER NOT NULL,
 recommended_name TEXT NOT NULL, PRIMARY KEY(set_index,slot)) STRICT;
)SQL");
}
inline std::optional<Raid> ReadRaid(Database::Connection& db,int64_t now){
    Raid r;
    auto meta=db.Prepare("SELECT observed_at,revision,anchor_utc,anchor_observed,anchor_set,embedded FROM wiki_raid_rotation");
    if(!meta.Step())return {};
    r.observed=meta.Integer(0);r.revision=meta.Integer(1);r.anchorUtc=meta.Integer(2);r.anchorObserved=meta.Integer(3);
    const auto index=meta.Integer(4);if(index<0||index>=12)return {};
    r.anchorSet=static_cast<int>(index);r.embedded=meta.Integer(5)!=0;
    auto rows=db.Prepare("SELECT column_index,set_index,name FROM wiki_raid_rotation_name");
    size_t count=0;while(rows.Step()){auto c=rows.Integer(0),s=rows.Integer(1);if(c<0||c>=4||s<0||s>=12)return {};
        r.names[c][s]=rows.Text(2);++count;}
    return count==48&&Valid(r,now)?std::optional<Raid>(std::move(r)):std::nullopt;
}
inline std::optional<Fractals> ReadFractals(Database::Connection& db,int64_t now){
    Fractals f;
    auto meta=db.Prepare("SELECT observed_at,daily_revision,recommended_revision,scales_revision,index_revision,embedded FROM wiki_fractal_rotation");
    if(!meta.Step())return {};
    f.observed=meta.Integer(0);f.dailyRevision=meta.Integer(1);f.recommendedRevision=meta.Integer(2);f.scalesRevision=meta.Integer(3);
    f.indexRevision=meta.Integer(4);f.embedded=meta.Integer(5)!=0;
    auto scales=db.Prepare("SELECT scale,name FROM wiki_fractal_rotation_scale");
    size_t count=0;while(scales.Step()){auto n=scales.Integer(0);if(n<1||n>100)return {};f.scales[n]=scales.Text(1);++count;}
    if(count!=100)return {};
    auto rows=db.Prepare("SELECT set_index,slot,daily_name,recommended_scale,recommended_name FROM wiki_fractal_rotation_set");
    count=0;while(rows.Step()){
        auto i=rows.Integer(0),slot=rows.Integer(1),scale=rows.Integer(3);
        if(i<0||i>=15||slot<0||slot>=3||scale<1||scale>100)return {};
        auto& row=f.sets[i];row.dailies[slot]=rows.Text(2);row.recScales[slot]=static_cast<int>(scale);row.recNames[slot]=rows.Text(4);++count;
    }
    return count==45&&Valid(f,now)?std::optional<Fractals>(std::move(f)):std::nullopt;
}
// Caller owns the Wiki transaction. Never replace a qualified coherent
// rotation with an incomplete, ambiguous or older observation.
inline bool MergeRaid(Database::Connection& db,const Raid& r,WikiAcquisition::Qualification q,int64_t now,
    const std::vector<std::string>& anchorMembership={}){
    if(!WikiAcquisition::CompleteCoverage(q)||!Valid(r,now)||(!r.embedded&&!AnchorMatches(r,anchorMembership,r.anchorObserved)))return false;
    if(const auto old=ReadRaid(db,now);old&&old->observed>=r.observed)return false;
    db.Exec("DELETE FROM wiki_raid_rotation_name;DELETE FROM wiki_raid_rotation");
    auto meta=db.Prepare("INSERT INTO wiki_raid_rotation VALUES(1,?,?,?,?,?,?)");
    meta.Bind(1,r.observed);meta.Bind(2,r.revision);meta.Bind(3,r.anchorUtc);meta.Bind(4,r.anchorObserved);
    meta.Bind(5,r.anchorSet);meta.Bind(6,r.embedded?1:0);meta.Execute();
    auto row=db.Prepare("INSERT INTO wiki_raid_rotation_name VALUES(?,?,?)");
    for(int c=0;c<4;++c)for(int s=0;s<12;++s){row.Bind(1,c);row.Bind(2,s);row.Bind(3,r.names[c][s]);row.Execute();row.Reset();}
    return true;
}
inline bool MergeFractals(Database::Connection& db,const Fractals& f,WikiAcquisition::Qualification q,int64_t now){
    if(!WikiAcquisition::CompleteCoverage(q)||!Valid(f,now))return false;
    if(const auto old=ReadFractals(db,now);old&&old->observed>=f.observed)return false;
    db.Exec("DELETE FROM wiki_fractal_rotation_set;DELETE FROM wiki_fractal_rotation_scale;DELETE FROM wiki_fractal_rotation");
    auto meta=db.Prepare("INSERT INTO wiki_fractal_rotation VALUES(1,?,?,?,?,?,?)");
    meta.Bind(1,f.observed);meta.Bind(2,f.dailyRevision);meta.Bind(3,f.recommendedRevision);meta.Bind(4,f.scalesRevision);
    meta.Bind(5,f.indexRevision);meta.Bind(6,f.embedded?1:0);meta.Execute();
    auto scales=db.Prepare("INSERT INTO wiki_fractal_rotation_scale VALUES(?,?)");
    for(int i=1;i<=100;++i){scales.Bind(1,i);scales.Bind(2,f.scales[i]);scales.Execute();scales.Reset();}
    auto row=db.Prepare("INSERT INTO wiki_fractal_rotation_set VALUES(?,?,?,?,?)");
    for(int i=0;i<15;++i)for(int s=0;s<3;++s){row.Bind(1,i);row.Bind(2,s);row.Bind(3,f.sets[i].dailies[s]);row.Bind(4,f.sets[i].recScales[s]);row.Bind(5,f.sets[i].recNames[s]);row.Execute();row.Reset();}
    return true;
}
}
