#pragma once
#include "CharacterCalendar.h"
#include "CollectionCompletion.h"
#include <algorithm>
#include <array>
#include <string>
#include <utility>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <tuple>
#include <vector>
namespace AlterEgo::Statistics {
// Preserve the eight original disclosure bits; a marker distinguishes old
// preferences from an explicitly collapsed set of all four new subsections.
inline constexpr int LegacySections=0xff,AccountSections=0xf00,SectionMarker=0x1000;
inline constexpr int AllSections=LegacySections|AccountSections|SectionMarker;
inline constexpr int NormalizeSections(int value){
    return (value&SectionMarker)?(value&AllSections):
        ((value&LegacySections)|AccountSections|SectionMarker);
}
inline constexpr int TableRows(size_t dataRows){return static_cast<int>(dataRows)+1;}
inline float TableMinimumWidth(const std::vector<float>& widths,float cellPadding){
    float total=0;for(float w:widths)total+=w+2*cellPadding;return total;
}
inline float TableScrollHeight(size_t dataRows,float lineHeight,float cellPadding,float scrollbar){
    return TableRows(dataRows)*(lineHeight+2*cellPadding)+scrollbar;
}
struct Craft {std::string name;int level=-1;std::optional<bool> active;};
struct Capacity {
    int64_t bagSlots=-1,equippedBags=-1,inventory=-1,free=-1,buildTabs=-1,equipmentTabs=-1;
};
struct SlotEvidence {
    std::map<uint32_t,bool> slots;
    bool valid=true;
    void Add(uint32_t position,bool empty){if(!slots.emplace(position,empty).second)valid=false;}
    std::pair<int64_t,int64_t> Counts(std::optional<uint32_t> expected=std::nullopt)const{
        if(!valid||(expected&&slots.size()!=*expected))return {-1,-1};
        int64_t count=0,free=0;
        for(const auto& [position,empty]:slots){if(position!=count)return {-1,-1};++count;if(empty)++free;}
        return {count,free};
    }
};
struct AccountValue {int64_t stamp=0;std::optional<int64_t> number;std::optional<std::string> text;};
struct AccountRow {
    std::string id,label;
    std::map<std::string,AccountValue> facts;
    CollectionCompletion::Results collectionCompletion;
    int64_t bankTabs=-1,bank=-1,bankFree=-1,shared=-1,sharedFree=-1,armoryTypes=-1,armoryCopies=-1;
    int64_t bankStamp=0,sharedStamp=0,armoryStamp=0;
    bool rosterKnown=false;
};
struct Row {
    std::string account,label,name,profession,race,created,gender;
    Capacity capacity;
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
inline std::optional<int64_t> RosterPlaytime(const AccountRow& account,const std::vector<Row>& rows){
    if(!account.rosterKnown)return std::nullopt;
    int64_t total=0;
    for(const auto& row:rows)if(row.account==account.id){
        if(!row.Core()||row.seconds<0||row.seconds>INT64_MAX-total)return std::nullopt;
        total+=row.seconds;
    }
    return total;
}
inline std::optional<int64_t> UnattributedPlaytime(const AccountRow& account,const std::vector<Row>& rows){
    const auto age=account.facts.find("age");
    const auto roster=RosterPlaytime(account,rows);
    if(age==account.facts.end()||!age->second.number||!roster||*age->second.number<*roster)return std::nullopt;
    return *age->second.number-*roster;
}
inline std::optional<double> Rate(const Row& r){return r.Core()&&r.seconds>0&&r.deaths>=0?std::optional<double>(double(r.deaths)*3600.0/r.seconds):std::nullopt;}
struct Group {std::string name;Totals totals;};
struct Report {Totals totals;std::vector<Group> professions,races,genders;size_t craftKnown=0;};
inline Report Summarize(const std::vector<Row>& rows){
    Report out;std::map<std::string,Totals> professions,races,genders;
    for(const auto& r:rows){
        out.totals.Add(r);
        professions[r.Core()&&!r.profession.empty()?r.profession:"Unknown"].Add(r);
        races[r.Core()&&!r.race.empty()?r.race:"Unknown"].Add(r);
        genders[r.Core()&&!r.gender.empty()?r.gender:"Unknown"].Add(r);
        if(r.craftStamp>0)++out.craftKnown;
    }
    for(const auto& [name,t]:professions)out.professions.push_back({name,t});
    for(const auto& [name,t]:races)out.races.push_back({name,t});
    for(const auto& [name,t]:genders)out.genders.push_back({name,t});
    return out;
}
// Only the visible visit, selected scope, authorization and exact manual
// completion can replace this projection. Ordinary source publications are
// deliberately not keys. The render owner releases it on departure.
// Independent live footer sampling key. Scheduler times are integer seconds.
// Source publication and visit changes explicitly reset the sample cache.
struct FooterKey {
    int64_t second=0;
    uint64_t activityRevision=0;
    uint32_t policyMask=0;
    bool ready=false,automatic=false,characterBusy=false,storageBusy=false,specSignal=false;
    bool operator==(const FooterKey& o)const{
        return std::tie(second,activityRevision,policyMask,ready,automatic,characterBusy,storageBusy,specSignal)==
            std::tie(o.second,o.activityRevision,o.policyMask,o.ready,o.automatic,o.characterBusy,o.storageBusy,o.specSignal);
    }
};
struct VisitKey {
    uint64_t visit=0,epoch=0;
    std::string scope;
    std::vector<std::string> authorized;
    bool operator==(const VisitKey& other)const{
        return visit==other.visit&&epoch==other.epoch&&scope==other.scope&&authorized==other.authorized;
    }
};
// Source identity is only a key-construction memo, not a projection
// invalidator. Preserve the visit's existing exact authorization comparison
// across data publications; do not retain a large private read model.
template<class Source> class VisitKeyMemo {
    std::weak_ptr<const Source> source_;
    std::optional<VisitKey> key_;
public:
    const VisitKey& Resolve(uint64_t visit,const std::string& scope,const std::shared_ptr<const Source>& source){
        if(key_&&source_.lock()==source&&key_->visit==visit&&key_->epoch==source->credentialEpoch&&key_->scope==scope)return *key_;
        VisitKey next{visit,source->credentialEpoch,scope,{}};
        for(const auto& a:source->accounts)
            if((scope.empty()||scope==a.id)&&!source->blockedCredentials.count(a.id))next.authorized.push_back(a.id);
        std::sort(next.authorized.begin(),next.authorized.end());
        key_=std::move(next);source_=source;return *key_;
    }
    void Reset(){source_.reset();key_.reset();}
};
template<class Data> class VisitProjection {
    std::optional<VisitKey> key_;
    std::optional<Data> data_;
public:
    bool Matches(const VisitKey& key)const{return key_&&data_&&*key_==key;}
    void Reset(){data_.reset();key_.reset();}
    template<class Build> Data& Ensure(const VisitKey& key,bool refreshed,Build build){
        if(!Matches(key)||refreshed){Reset();data_.emplace(build());key_=key;}
        return *data_;
    }
};
struct Projection {
    std::vector<Row> rows;
    std::vector<AccountRow> accounts;
    size_t unknownAccounts=0;
    bool all=false;
};
enum Column {Name,Profession,Age,Playtime,Deaths,DeathRate,LastLogin,Birthday,Level,BagSlots,EquippedBags,InventorySlots,FreeSlots,BuildTabs,EquipmentTabs};
inline std::optional<double> Share(double part,double total){
    if(part<0||total<=0)return std::nullopt;
    return part/total;
}
inline std::optional<int64_t> CountValue(const Row& r,int column){
    if(column==LastLogin)return r.login>0?std::optional<int64_t>(r.login):std::nullopt;
    const auto& cap=r.capacity;
    int64_t capacity=-1;
    switch(column){
    case BagSlots:capacity=cap.bagSlots;break;case EquippedBags:capacity=cap.equippedBags;break;
    case InventorySlots:capacity=cap.inventory;break;case FreeSlots:capacity=cap.free;break;
    case BuildTabs:capacity=cap.buildTabs;break;case EquipmentTabs:capacity=cap.equipmentTabs;break;
    default:break;
    }
    if(column>=BagSlots&&column<=EquipmentTabs)return capacity>=0?std::optional<int64_t>(capacity):std::nullopt;
    if(!r.Core())return std::nullopt;
    int64_t n=-1;
    switch(column){case Age:n=r.birthday.days;break;case Playtime:n=r.seconds;break;case Deaths:n=r.deaths;break;case Birthday:n=r.birthday.until;break;case Level:n=r.level>=1&&r.level<=80?r.level:-1;break;default:break;}
    return n>=0?std::optional<int64_t>(n):std::nullopt;
}
inline std::optional<double> Value(const Row& r,int column){
    if(column==DeathRate)return Rate(r);
    const auto n=CountValue(r,column);
    return n?std::optional<double>(double(*n)):std::nullopt;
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
