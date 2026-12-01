#pragma once
#include "CharacterCalendar.h"
#include <algorithm>
#include <cstdint>
#include <map>
#include <optional>
#include <tuple>
#include <vector>
namespace AlterEgo::Statistics {
struct Craft {std::string name;int level=-1;};
struct Row {
    std::string account,label,name,profession,race,created;
    int64_t id=0,seconds=-1,deaths=-1,login=0,coreStamp=0,craftStamp=0;
    int level=-1;
    std::vector<Craft> crafts;
    CharacterCalendar::Milestone birthday;
    bool Core()const{return coreStamp>0;}
};
struct Totals {
    size_t count=0,known=0,level80=0,ageCount=0,playCount=0,deathCount=0;
    int64_t seconds=0,deaths=0,ageDays=0,pairedSeconds=0,pairedDeaths=0;
    void Add(const Row& r){
        ++count;if(!r.Core())return;++known;
        if(r.level==80)++level80;
        if(r.birthday.days>=0){++ageCount;ageDays+=r.birthday.days;}
        if(r.seconds>=0){++playCount;seconds+=r.seconds;}
        if(r.deaths>=0){++deathCount;deaths+=r.deaths;}
        if(r.seconds>=0&&r.deaths>=0){pairedSeconds+=r.seconds;pairedDeaths+=r.deaths;}
    }
    std::optional<double> Rate()const{return pairedSeconds>0?std::optional<double>(double(pairedDeaths)*3600.0/pairedSeconds):std::nullopt;}
};
inline std::optional<double> Rate(const Row& r){return r.Core()&&r.seconds>0&&r.deaths>=0?std::optional<double>(double(r.deaths)*3600.0/r.seconds):std::nullopt;}
struct Group {std::string name;Totals totals;};
struct Report {Totals totals;std::vector<Group> professions,races;size_t craftKnown=0;};
inline Report Summarize(const std::vector<Row>& rows){
    Report out;std::map<std::string,Totals> professions,races;
    for(const auto& r:rows){
        out.totals.Add(r);
        professions[r.Core()&&!r.profession.empty()?r.profession:"Unknown"].Add(r);
        races[r.Core()&&!r.race.empty()?r.race:"Unknown"].Add(r);
        if(r.craftStamp>0)++out.craftKnown;
    }
    for(const auto& [name,t]:professions)out.professions.push_back({name,t});
    for(const auto& [name,t]:races)out.races.push_back({name,t});
    return out;
}
enum Column {Name,Profession,Age,Playtime,Deaths,DeathRate,LastLogin,Birthday};
inline std::optional<double> Value(const Row& r,int column){
    if(column==LastLogin)return r.login>0?std::optional<double>(double(r.login)):std::nullopt;
    if(!r.Core())return std::nullopt;
    if(column==DeathRate)return Rate(r);
    int64_t n=-1;
    switch(column){case Age:n=r.birthday.days;break;case Playtime:n=r.seconds;break;case Deaths:n=r.deaths;break;case Birthday:n=r.birthday.until;break;default:break;}
    return n>=0?std::optional<double>(double(n)):std::nullopt;
}
inline bool IdentityLess(const Row& a,const Row& b){return std::tie(a.name,a.account,a.id)<std::tie(b.name,b.account,b.id);}
inline bool Less(const Row& a,const Row& b,int col,bool asc){
    if(col==Name)return asc?IdentityLess(a,b):IdentityLess(b,a);
    if(col==Profession){
        const bool ak=a.Core()&&!a.profession.empty(),bk=b.Core()&&!b.profession.empty();
        if(ak!=bk)return ak;
        if(ak&&a.profession!=b.profession)return asc?a.profession<b.profession:a.profession>b.profession;
    }else{
        const auto av=Value(a,col),bv=Value(b,col);
        if(av.has_value()!=bv.has_value())return av.has_value();
        if(av&&*av!=*bv)return asc?*av<*bv:*av>*bv;
        // Within the same calendar day retain the reported creation timestamp order.
        if(col==Age&&av&&a.created!=b.created)return asc?a.created>b.created:a.created<b.created;
    }
    return IdentityLess(a,b);
}
inline std::vector<const Row*> Ordered(const std::vector<Row>& rows,int col,bool asc){
    std::vector<const Row*> out;out.reserve(rows.size());for(const auto& r:rows)out.push_back(&r);
    std::stable_sort(out.begin(),out.end(),[&](auto a,auto b){return Less(*a,*b,col,asc);});return out;
}
}
