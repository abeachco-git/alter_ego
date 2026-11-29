#pragma once
#include "CharacterIdentityRuntime.h"
#include "Database.h"
#include <algorithm>
#include <tuple>
#include <vector>
#include <map>
#include <set>
#include <nlohmann/json.hpp>

namespace AlterEgo::PetOwnership {
enum class Manual : int { Unknown=0, Owned=1, NotOwned=2 };
enum class Status { Unknown, Observed, Owned, NotOwned };
struct Evidence {
    bool observed=false;
    Manual manual=Manual::Unknown;
    Status State()const{
        if(manual==Manual::Owned)return Status::Owned;
        if(observed)return Status::Observed;
        return manual==Manual::NotOwned?Status::NotOwned:Status::Unknown;
    }
};
using Collection=std::map<uint32_t,Evidence>;
using Projection=std::map<CharacterIdentity::Ref,Collection>;
inline Evidence Get(const Collection& collection,uint32_t id){
    const auto it=collection.find(id);return it==collection.end()?Evidence{}:it->second;
}
inline const char* Label(Status value){
    switch(value){
    case Status::Owned:return "Owned";
    case Status::Observed:return "Observed";
    case Status::NotOwned:return "Not owned";
    default:return "Unknown";
    }
}
// Current membership is derived, never persisted. Physical tab number is
// authoritative, not vector position or display name.
struct Membership {
    int tab=0;
    bool aquatic=false;
    int slot=0; // one-based
};
using Memberships=std::map<uint32_t,std::vector<Membership>>;
template<class Tabs> Memberships BuildMemberships(const Tabs& tabs){
    Memberships result;
    for(const auto& tab:tabs){
        if(tab.profession!="Ranger"||!tab.pets_known||tab.tab<=0)continue;
        for(int i=0;i<2;++i){
            if(tab.pets.terrestrial[i])result[tab.pets.terrestrial[i]].push_back({tab.tab,false,i+1});
            if(tab.pets.aquatic[i])result[tab.pets.aquatic[i]].push_back({tab.tab,true,i+1});
        }
    }
    for(auto& entry:result){
        auto& slots=entry.second;
        std::sort(slots.begin(),slots.end(),[](const Membership& a,const Membership& b){
            return std::tie(a.tab,a.aquatic,a.slot)<std::tie(b.tab,b.aquatic,b.slot);
        });
        slots.erase(std::unique(slots.begin(),slots.end(),[](const Membership& a,const Membership& b){
            return a.tab==b.tab&&a.aquatic==b.aquatic&&a.slot==b.slot;
        }),slots.end());
    }
    return result;
}
// Only pass membership from an identity-qualified, verified Builds scope.
// Current positive selections are evidence even if the durable registry
// predates them or its observation write failed. Never mutate it here.
inline Collection WithVerifiedMembership(Collection collection,const Memberships& membership){
    for(const auto& [id,slots]:membership)if(id&&!slots.empty())
        collection[id].observed=true;
    return collection;
}
inline bool InTab(const Memberships& membership,uint32_t id,int tab){
    if(tab<=0)return false;
    const auto it=membership.find(id);
    return it!=membership.end()&&std::any_of(it->second.begin(),it->second.end(),[&](const auto& m){return m.tab==tab;});
}
template<class Tabs> int TabIndex(const Tabs& tabs,int tab){
    if(tab<=0)return -1;
    for(size_t i=0;i<tabs.size();++i)
        if(tabs[i].tab==tab&&tabs[i].profession=="Ranger"&&tabs[i].pets_known)return static_cast<int>(i);
    return -1;
}
// All-tab membership is ownership evidence only if the caller has verified
// character identity and committed the Builds scope.
template<class Tabs> std::set<uint32_t> Selected(const Tabs& tabs,int activeTab=0){
    std::set<uint32_t> result;
    const auto membership=BuildMemberships(tabs);
    for(const auto& entry:membership)
        if(!activeTab||InTab(membership,entry.first,activeTab))result.insert(entry.first);
    return result;
}
enum class Filter { All, Confirmed, Observed, ManualOwned, NotOwned, Unknown, Active, AnyBuild };
inline bool Matches(Filter filter,const Evidence& evidence,bool active,bool inBuild){
    switch(filter){
    case Filter::Confirmed:return evidence.observed||evidence.manual==Manual::Owned;
    case Filter::Observed:return evidence.observed;
    case Filter::ManualOwned:return evidence.manual==Manual::Owned;
    case Filter::NotOwned:return evidence.State()==Status::NotOwned;
    case Filter::Unknown:return evidence.State()==Status::Unknown;
    case Filter::Active:return active;
    case Filter::AnyBuild:return inBuild;
    default:return true;
    }
}
struct Counts {
    size_t confirmed=0,observed=0,manualOwned=0,notOwned=0,unknown=0;
    void Add(const Evidence& e){
        if(Matches(Filter::Confirmed,e,false,false))++confirmed;
        if(e.observed)++observed;
        if(e.manual==Manual::Owned)++manualOwned;
        if(e.State()==Status::NotOwned)++notOwned;
        if(e.State()==Status::Unknown)++unknown;
    }
};
inline bool Ranger(Database::Connection& db,const CharacterIdentity::Ref& ref){
    if(!ref.Valid())return false;
    auto q=db.Prepare("SELECT profession FROM character_identities WHERE account=? AND local_id=? AND present=1");
    q.Bind(1,ref.account);q.Bind(2,ref.id);
    return q.Step()&&q.Text(0)=="Ranger";
}
inline Projection Read(Database::Connection& db){
    Projection result;
    auto q=db.Prepare("SELECT account,local_id,pet_id,observed,manual FROM character_pet_ownership");
    while(q.Step()){
        const auto manual=static_cast<Manual>(q.Integer(4));
        result[{q.Text(0),q.Integer(1)}].emplace(static_cast<uint32_t>(q.Integer(2)),Evidence{q.Integer(3)!=0,manual});
    }
    return result;
}
// Caller owns the existing account registry transaction and identity guard.
inline bool Observe(Database::Connection& db,const CharacterIdentity::Ref& ref,const std::set<uint32_t>& ids){
    if(!Ranger(db,ref)||ids.count(0)||ids.size()>256)return false;
    auto q=db.Prepare("INSERT INTO character_pet_ownership VALUES(?,?,?,1,0) "
        "ON CONFLICT(account,local_id,pet_id) DO UPDATE SET observed=1,manual=CASE WHEN manual=2 THEN 0 ELSE manual END "
        "WHERE observed=0");
    for(auto id:ids){
        q.Bind(1,ref.account);q.Bind(2,ref.id);q.Bind(3,id);q.Execute();q.Reset();
    }
    return true;
}
inline bool SetManual(Database::Connection& db,const CharacterIdentity::Ref& ref,uint32_t id,Manual manual){
    if(!id||!Ranger(db,ref)||(manual!=Manual::Unknown&&manual!=Manual::Owned&&manual!=Manual::NotOwned))return false;
    auto prior=db.Prepare("SELECT observed FROM character_pet_ownership WHERE account=? AND local_id=? AND pet_id=?");
    prior.Bind(1,ref.account);prior.Bind(2,ref.id);prior.Bind(3,id);
    const bool observed=prior.Step()&&prior.Integer(0)!=0;
    if(manual==Manual::NotOwned&&observed)return false;
    if(manual==Manual::Unknown&&!observed){
        auto q=db.Prepare("DELETE FROM character_pet_ownership WHERE account=? AND local_id=? AND pet_id=?");
        q.Bind(1,ref.account);q.Bind(2,ref.id);q.Bind(3,id);q.Execute();return true;
    }
    auto q=db.Prepare("INSERT INTO character_pet_ownership VALUES(?,?,?,?,?) "
        "ON CONFLICT(account,local_id,pet_id) DO UPDATE SET manual=excluded.manual");
    q.Bind(1,ref.account);q.Bind(2,ref.id);q.Bind(3,id);q.Bind(4,observed);q.Bind(5,static_cast<int>(manual));q.Execute();
    return true;
}
// Portable records carry exact account and creation evidence, not a
// registry-local ID. Unresolved/conflicting restores remain durable.
using Json=nlohmann::json;
struct PortablePet {
    std::string account,name;
    CharacterIdentity::Evidence identity;
    uint32_t pet=0;
    Evidence ownership;
    bool operator<(const PortablePet& other)const{
        return std::tie(account,name,identity,pet,ownership.observed,ownership.manual)<
            std::tie(other.account,other.name,other.identity,other.pet,other.ownership.observed,other.ownership.manual);
    }
};
using PortablePets=std::set<PortablePet>;
inline bool ValidPortable(const PortablePet& p){
    const auto identity=CharacterIdentity::Normalize(p.identity);
    return CharacterIdentity::Text(p.account)&&CharacterIdentity::Text(p.name)&&identity&&*identity==p.identity&&
        p.identity.profession=="Ranger"&&p.pet&&
        (p.ownership.manual==Manual::Unknown||p.ownership.manual==Manual::Owned||p.ownership.manual==Manual::NotOwned)&&
        (p.ownership.observed||p.ownership.manual!=Manual::Unknown)&&
        (!p.ownership.observed||p.ownership.manual!=Manual::NotOwned);
}
inline PortablePets DecodePortable(const Json& j){
    if(j.at("format")!="alter_ego_character_pets"||j.at("version")!=1||
       !j.at("entries").is_array()||j.at("entries").size()>65536)throw std::runtime_error("Invalid pet ownership backup");
    PortablePets out;
    for(const auto& row:j.at("entries")){
        const auto& id=row.at("pet_id");const auto& observed=row.at("observed");const auto& manual=row.at("manual");
        if(!id.is_number_integer()||!observed.is_boolean()||!manual.is_number_integer()||
           (id.is_number_unsigned()&&id.get<uint64_t>()>UINT32_MAX)||
           (manual.is_number_unsigned()&&manual.get<uint64_t>()>2))throw std::runtime_error("Invalid pet evidence");
        const auto n=id.get<int64_t>(),m=manual.get<int64_t>();
        if(n<=0||n>UINT32_MAX||m<0||m>2)throw std::runtime_error("Invalid pet evidence");
        PortablePet p{row.at("account").get<std::string>(),row.at("character").get<std::string>(),
            {row.at("created").get<std::string>(),row.at("profession").get<std::string>(),row.at("race").get<std::string>()},
            static_cast<uint32_t>(n),{observed.get<bool>(),static_cast<Manual>(m)}};
        if(!ValidPortable(p)||!out.insert(std::move(p)).second)throw std::runtime_error("Invalid or duplicate portable pet evidence");
    }
    return out;
}
inline Json EncodePortable(const PortablePets& pets){
    if(pets.size()>65536)throw std::runtime_error("Pet backup too large");
    Json entries=Json::array();
    for(const auto& p:pets){
        if(!ValidPortable(p))throw std::runtime_error("Invalid portable pet evidence");
        entries.push_back({{"account",p.account},{"character",p.name},{"created",p.identity.created},
            {"profession",p.identity.profession},{"race",p.identity.race},{"pet_id",p.pet},
            {"observed",p.ownership.observed},{"manual",static_cast<int>(p.ownership.manual)}});
    }
    return {{"format","alter_ego_character_pets"},{"version",1},{"entries",std::move(entries)}};
}
inline PortablePet ReadPortable(Database::Statement& q){
    PortablePet p{q.Text(0),q.Text(1),{q.Text(2),q.Text(3),q.Text(4)},
        static_cast<uint32_t>(q.Integer(5)),{q.Integer(6)!=0,static_cast<Manual>(q.Integer(7))}};
    if(!ValidPortable(p))throw std::runtime_error("Invalid stored portable pet evidence");
    return p;
}
inline void BindPortable(Database::Statement& q,const PortablePet& p){
    q.Bind(1,p.account);q.Bind(2,p.name);q.Bind(3,p.identity.created);q.Bind(4,p.identity.profession);
    q.Bind(5,p.identity.race);q.Bind(6,p.pet);q.Bind(7,p.ownership.observed);q.Bind(8,static_cast<int>(p.ownership.manual));
}
inline PortablePets ReadPending(Database::Connection& db){
    PortablePets out;auto q=db.Prepare("SELECT account,name,created,profession,race,pet_id,observed,manual FROM character_pet_pending");
    while(q.Step())out.insert(ReadPortable(q));
    return out;
}
inline PortablePets ExportPortable(Database::Connection& db){
    auto out=ReadPending(db);
    auto q=db.Prepare("SELECT p.account,i.name,i.created,i.profession,i.race,p.pet_id,p.observed,p.manual FROM character_pet_ownership p JOIN character_identities i ON i.account=p.account AND i.local_id=p.local_id");
    while(q.Step())out.insert(ReadPortable(q));
    return out;
}
inline void Stage(Database::Connection& db,const PortablePets& pets){
    auto q=db.Prepare("INSERT OR IGNORE INTO character_pet_pending VALUES(?,?,?,?,?,?,?,?)");
    for(const auto& p:pets){if(!ValidPortable(p))throw std::runtime_error("Invalid pending pet evidence");BindPortable(q,p);q.Execute();q.Reset();}
}
inline void AdoptPortable(Database::Connection& db,const CharacterIdentity::State& state){
    if(!state.initialized)return;
    auto pending=db.Prepare("SELECT account,name,created,profession,race,pet_id,observed,manual FROM character_pet_pending WHERE account=?");
    pending.Bind(1,state.account);
    std::map<std::pair<CharacterIdentity::Ref,uint32_t>,PortablePets> groups;
    while(pending.Step()){
        auto p=ReadPortable(pending);
        if(const auto* match=CharacterIdentity::UniqueCurrentEvidence(state,p.identity))
            groups[{{state.account,match->id},p.pet}].insert(std::move(p));
    }
    const auto current=Read(db);
    auto erase=db.Prepare("DELETE FROM character_pet_pending WHERE account=? AND name=? AND created=? AND profession=? AND race=? AND pet_id=? AND observed=? AND manual=?");
    for(const auto& [key,records]:groups){
        const auto& [ref,id]=key;
        const auto found=current.find(ref);
        auto prior=found==current.end()?Evidence{}:Get(found->second,id);
        const bool observed=prior.observed||std::any_of(records.begin(),records.end(),[](const auto& p){return p.ownership.observed;});
        if(observed&&!prior.observed){
            if(!Observe(db,ref,{id}))throw std::runtime_error("Cannot adopt observed pet evidence");
            prior.observed=true;if(prior.manual==Manual::NotOwned)prior.manual=Manual::Unknown;
        }
        // Local manual decisions win; conflicting imported choices remain
        // pending. Verified positive history is monotonic, never negated.
        std::set<Manual> proposed;
        for(const auto& p:records)if(p.ownership.manual!=Manual::Unknown)proposed.insert(p.ownership.manual);
        if(prior.manual==Manual::Unknown&&proposed.size()==1&&
           !(observed&&*proposed.begin()==Manual::NotOwned)){
            if(!SetManual(db,ref,id,*proposed.begin()))throw std::runtime_error("Cannot adopt manual pet evidence");
            prior.manual=*proposed.begin();
        }
        for(const auto& p:records){
            if(p.ownership.manual!=Manual::Unknown&&p.ownership.manual!=prior.manual)continue;
            BindPortable(erase,p);erase.Execute();erase.Reset();
        }
    }
}
} // namespace AlterEgo::PetOwnership
