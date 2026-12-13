#pragma once
#include "AccountCacheSchema.h"
#include "CacheCharacterBinding.h"
#include "../include/gw2live.h"
#include <array>
#include <set>
#include <tuple>
#include <vector>
#include <functional>

namespace AlterEgo::Cache::LiveConfigurationStore {
// Stable typed storage coordinates. These values are cache schema, not an
// extensible provider ABI or arbitrary memory addresses.
enum class Kind:int {BuildSelection=1,EquipmentSelection,Specialization,Heal,Utility,Elite,Item,Stat,Upgrades,Infusions,Skin,Dye1,Dye2,Dye3,Dye4};
inline constexpr bool DyeKind(Kind kind){return kind>=Kind::Dye1&&kind<=Kind::Dye4;}
inline constexpr Kind DyeAt(size_t channel){return static_cast<Kind>(static_cast<int>(Kind::Dye1)+channel);}
inline constexpr bool DyePosition(int pos){return pos>=static_cast<int>(GWL_EQUIP_HELM_AQUATIC)&&pos<=static_cast<int>(GWL_EQUIP_SHOULDERS);}

static_assert(GWL_MAX_TEMPLATES==16&&GWL_EQUIP_HELM_AQUATIC==1&&GWL_EQUIP_RELIC==20,
    "A changed configuration bound needs an explicit cache revision review");
struct Field {
    Kind kind=Kind::BuildSelection;
    int tab=0,position=0;
    uint32_t dependency=0; // exact positive base item for dependent equipment facts
    int count=0;
    std::array<uint32_t,4> values{};
    // Positive incomplete component or specialization evidence is receipt-only,
    // never a durable complete array or a replacement for one.
    bool partial=false;
};
struct Retained {
    Field field;
    int64_t observedUs=0;
    // Historical evidence only. No session or freshness can be inferred
    // from the durable timestamp, even if the row is newer than API.
    int64_t apiUs=0;
    // The caller must supply a context-qualified *current* receipt, not the
    // saved timestamp. A historical or superseded field cannot masquerade
    // as current. Dependent values also require the current base identity.
    bool Eligible(int64_t currentReceipt,uint32_t currentBase=0,uint32_t currentSkin=0)const{
        return currentReceipt>0&&observedUs==currentReceipt&&observedUs>apiUs&&
            (!field.dependency||field.dependency==currentBase)&&
            (!DyeKind(field.kind)||(currentSkin&&field.values[0]==currentSkin));
    }
};
inline bool Build(Kind kind){return kind==Kind::BuildSelection||(kind>=Kind::Specialization&&kind<=Kind::Elite);}
inline constexpr bool SkinPosition(int pos){
    return (pos>=static_cast<int>(GWL_EQUIP_HELM_AQUATIC)&&pos<=static_cast<int>(GWL_EQUIP_SHOULDERS))||
        (pos>=static_cast<int>(GWL_EQUIP_WEAPON_A_MAIN)&&pos<=static_cast<int>(GWL_EQUIP_WEAPON_AQUATIC_B));
}
inline bool Valid(const Field& f){
    if(f.count<0||f.count>4||f.tab<0||f.tab>static_cast<int>(GWL_MAX_TEMPLATES))return false;
    // A partial specialization preserves tier coordinates in its receipt;
    // zero holes mean unavailable, not explicitly empty. Do not write this
    // sparse representation to the existing complete-only durable schema.
    if(f.kind==Kind::Specialization&&f.partial)
        return f.tab>0&&f.position>=0&&f.position<3&&!f.dependency&&f.count==4&&f.values[0]&&
            std::any_of(f.values.begin()+1,f.values.end(),[](uint32_t v){return v==0;})&&
            std::all_of(f.values.begin()+1,f.values.end(),[](uint32_t v){return v<=2147483647u;});
    if(f.partial&&(f.count<=0||(f.kind!=Kind::Upgrades&&f.kind!=Kind::Infusions)))return false;
    for(int i=0;i<4;++i)if((f.values[i]!=0)!=(i<f.count))return false;
    switch(f.kind){
    case Kind::BuildSelection:case Kind::EquipmentSelection:
        return f.tab==0&&f.position==0&&!f.dependency&&f.count==1&&f.values[0]<=GWL_MAX_TEMPLATES;
    case Kind::Specialization:return f.tab>0&&f.position>=0&&f.position<3&&!f.dependency&&f.count==4;
    case Kind::Heal:case Kind::Elite:return f.tab>0&&f.position==0&&!f.dependency&&f.count==1;
    case Kind::Utility:return f.tab>0&&f.position>=0&&f.position<3&&!f.dependency&&f.count==1;
    case Kind::Skin:return f.tab>0&&SkinPosition(f.position)&&f.dependency&&f.count==1;
    case Kind::Dye1:case Kind::Dye2:case Kind::Dye3:case Kind::Dye4:
        return f.tab>0&&DyePosition(f.position)&&f.dependency&&
            ((f.count==2&&f.values[1]==1)||(f.count==3&&f.values[1]==2&&f.values[2]<=2147483647u));
    case Kind::Item:case Kind::Stat:case Kind::Upgrades:case Kind::Infusions:
        return f.tab>0&&f.position>=static_cast<int>(GWL_EQUIP_HELM_AQUATIC)&&f.position<=static_cast<int>(GWL_EQUIP_RELIC)&&
            (f.kind==Kind::Item?(!f.dependency&&f.count<=1):
             f.dependency&&(f.kind==Kind::Stat?f.count==1:f.count<=(f.kind==Kind::Upgrades?2:3)));
    }
    return false;
}
inline bool Bound(Database::Connection& db,const CharacterIdentity::Address& a){
    return MatchesCharacterBinding(db,a);
}
// Complete endpoint observations have exact request-start watermarks. The
// summary and legacy scope completion clocks do not prove field coverage.
inline int64_t ApiWatermark(Database::Connection& db,const CharacterIdentity::Address& a,Kind kind){
    auto q=db.Prepare("SELECT coalesce(max(observed_us),0) FROM private_observation_snapshots WHERE account=? AND character=? AND binding_id=? AND binding_revision=? AND field IN (?,?)");
    q.Bind(1,a.account);q.Bind(2,a.name);q.Bind(3,a.binding.id);q.Bind(4,a.binding.revision);
    q.Bind(5,std::string(Build(kind)?"build_tabs":"equipment_tabs"));
    q.Bind(6,std::string(kind==Kind::BuildSelection?"active_build_tab":kind==Kind::EquipmentSelection?"active_equipment_tab":Build(kind)?"build_tabs":"equipment_tabs"));
    if(!q.Step())throw std::runtime_error("Missing configuration watermark");
    return q.Integer(0);
}
// Caller owns the existing account cache transaction and current character
// credential/context gate. No API success clock or CharacterRows write.
// Per-field updates reject older/equal observations and preserve omissions.
inline bool Store(Database::Connection& db,const CharacterIdentity::Address& a,int64_t stamp,const std::vector<Field>& fields,std::vector<Field>* admitted=nullptr){
    if(admitted)admitted->clear();
    // One active and one explicitly requested display tab: each position
    // has at most base, stat, skin, two component collections and four dyes, plus selection.
    constexpr std::size_t maximum=1+2*GWL_EQUIP_RELIC*9;
    if(stamp<=0||fields.empty()||fields.size()>maximum||!Bound(db,a))return false;
    std::set<std::tuple<int,int,int>> keys;
    for(const auto& f:fields)
        if(!Valid(f)||!keys.emplace(static_cast<int>(f.kind),f.tab,f.position).second)return false;
    // A socket or stat value must be tied to a base item observed in the
    // same receipt. A prior retained base cannot qualify a new dependency.
    for(const auto& f:fields)if(f.dependency&&
        std::none_of(fields.begin(),fields.end(),[&](const auto& item){
            return item.kind==Kind::Item&&item.tab==f.tab&&item.position==f.position&&item.values[0]==f.dependency;
        }))return false;
    const auto matchingSkin=[](const std::vector<Field>& evidence,const Field& dye){
        return std::any_of(evidence.begin(),evidence.end(),[&](const auto& skin){
            return skin.kind==Kind::Skin&&skin.tab==dye.tab&&skin.position==dye.position&&
                skin.dependency==dye.dependency&&skin.values[0]==dye.values[0];
        });
    };
    for(const auto& f:fields)if(DyeKind(f.kind)&&!matchingSkin(fields,f))return false;
    const auto builds=ApiWatermark(db,a,Kind::Specialization),equipment=ApiWatermark(db,a,Kind::Item);
    const auto activeBuild=ApiWatermark(db,a,Kind::BuildSelection),activeEquipment=ApiWatermark(db,a,Kind::EquipmentSelection);
    auto prior=db.Prepare("SELECT binding_id,binding_revision,observed_us FROM private_live_configuration_values WHERE account=? AND character=? AND kind=? AND tab=? AND position=?");
    auto put=db.Prepare("INSERT INTO private_live_configuration_values VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?) "
        "ON CONFLICT(account,character,kind,tab,position) DO UPDATE SET dependency=excluded.dependency,observed_us=excluded.observed_us,value_count=excluded.value_count,value1=excluded.value1,value2=excluded.value2,value3=excluded.value3,value4=excluded.value4");
    const auto key=[&](auto& q,const Field& f,int offset){
        q.Bind(1,a.account);q.Bind(2,a.name);q.Bind(3+offset,static_cast<int>(f.kind));q.Bind(4+offset,f.tab);q.Bind(5+offset,f.position);
    };
    // Stage base identities before dependent fields, regardless of input
    // order. A rejected base cannot authorize a current socket or stat.
    std::vector<Field> winners;
    winners.reserve(fields.size());
    for(int pass=0;pass<3;++pass)for(const auto& f:fields){
        if(pass!=(DyeKind(f.kind)?2:f.dependency?1:0))continue;
        if(DyeKind(f.kind)&&!matchingSkin(winners,f))continue;
        const auto api=f.kind==Kind::BuildSelection?activeBuild:f.kind==Kind::EquipmentSelection?activeEquipment:Build(f.kind)?builds:equipment;
        if(api>=stamp)continue;
        if(f.dependency&&std::none_of(winners.begin(),winners.end(),[&](const auto& item){
            return item.kind==Kind::Item&&item.tab==f.tab&&item.position==f.position&&item.values[0]==f.dependency;
        }))continue;
        key(prior,f,0);
        bool stale=false;
        if(prior.Step()){
            if(prior.Integer(0)!=a.binding.id||prior.Integer(1)!=a.binding.revision)return false;
            stale=prior.Integer(2)>=stamp;
        }
        prior.Reset();if(stale)continue;
        // Partial positives cross the same API, prior-field, base and
        // transaction fences but do not replace durable complete facts.
        // Their admitted base advances the current receipt watermark.
        if(!f.partial){
            key(put,f,2);put.Bind(3,a.binding.id);put.Bind(4,a.binding.revision);
            put.Bind(8,f.dependency);put.Bind(9,stamp);put.Bind(10,f.count);
            for(int i=0;i<4;++i)put.Bind(11+i,f.values[i]);
            put.Execute();put.Reset();
        }
        winners.push_back(f);
    }
    // Retire dependent colors when their admitted base or skin changed.
    // A newer retained observation cannot be erased by a stale receipt.
    auto retire=db.Prepare("DELETE FROM private_live_configuration_values WHERE account=? AND character=? AND binding_id=? AND binding_revision=? AND kind BETWEEN 12 AND 15 AND tab=? AND position=? AND observed_us<? AND (dependency<>? OR (?<>0 AND value1<>?))");
    for(const auto& f:winners){
        if(f.kind!=Kind::Item&&f.kind!=Kind::Skin)continue;
        const uint32_t base=f.kind==Kind::Item?f.values[0]:f.dependency;
        const uint32_t skin=f.kind==Kind::Skin?f.values[0]:0;
        retire.Bind(1,a.account);retire.Bind(2,a.name);retire.Bind(3,a.binding.id);retire.Bind(4,a.binding.revision);
        retire.Bind(5,f.tab);retire.Bind(6,f.position);retire.Bind(7,stamp);
        retire.Bind(8,base);retire.Bind(9,skin);retire.Bind(10,skin);retire.Execute();retire.Reset();
    }
    if(admitted)*admitted=std::move(winners);
    return true;
}
// The receipt contains only fields accepted in this exact committed
// transaction. A failed transaction never returns staged winners.
struct Receipt {
    std::vector<Field> fields;
    bool Complete(size_t submitted)const{return submitted>0&&fields.size()==submitted;}
    const Field* Find(Kind kind,int tab=0,int position=0)const{
        const auto it=std::find_if(fields.begin(),fields.end(),[&](const auto& f){
            return f.kind==kind&&f.tab==tab&&f.position==position;
        });
        return it==fields.end()?nullptr:&*it;
    }
    int Selection(Kind kind)const{
        const auto* f=Find(kind);
        return f?static_cast<int>(f->values[0]):0;
    }
};
inline std::vector<Retained> Read(Database::Connection& db,const CharacterIdentity::Address& a);
inline Receipt CaptureFields(const std::string& root,const CharacterIdentity::Address& a,int64_t stamp,
    const std::vector<Field>& fields,const std::function<bool()>& stillCurrent,std::vector<Retained>* history=nullptr){
    if(history)history->clear();
    if(root.empty()||(!history&&fields.empty())||!stillCurrent||!stillCurrent())return {};
    try{
        std::lock_guard<std::mutex> lock(AccountCacheMutex());
        const auto path=Storage::Paths(root).AccountCache();
        std::filesystem::create_directories(path.parent_path());
        return WithAccountCache(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db)->Receipt{
            Database::Transaction tx(db);
            Receipt receipt;
            if(!stillCurrent()||(!fields.empty()&&!Store(db,a,stamp,fields,&receipt.fields))||!stillCurrent())return {};
            std::vector<Retained> saved;
            // History is optional protection, not a prerequisite for
            // committing independently valid current equipment fields.
            if(history)try{saved=Read(db,a);}catch(...){}
            if(history&&!stillCurrent())return {};
            tx.Commit();
            if(history)*history=std::move(saved);
            return receipt;
        });
    }catch(...){return {};}
}
inline bool Capture(const std::string& root,const CharacterIdentity::Address& a,int64_t stamp,
    const std::vector<Field>& fields,const std::function<bool()>& stillCurrent){
    return CaptureFields(root,a,stamp,fields,stillCurrent).Complete(fields.size());
}
inline std::vector<Retained> Read(Database::Connection& db,const CharacterIdentity::Address& a){
    if(!Bound(db,a))return {};
    const auto builds=ApiWatermark(db,a,Kind::Specialization),equipment=ApiWatermark(db,a,Kind::Item);
    const auto activeBuild=ApiWatermark(db,a,Kind::BuildSelection),activeEquipment=ApiWatermark(db,a,Kind::EquipmentSelection);
    auto q=db.Prepare("SELECT kind,tab,position,dependency,value_count,value1,value2,value3,value4,observed_us "
        "FROM private_live_configuration_values WHERE account=? AND character=? AND binding_id=? AND binding_revision=? ORDER BY kind,tab,position");
    q.Bind(1,a.account);q.Bind(2,a.name);q.Bind(3,a.binding.id);q.Bind(4,a.binding.revision);
    std::vector<Retained> out;
    while(q.Step()){
        Field f{static_cast<Kind>(q.Integer(0)),static_cast<int>(q.Integer(1)),static_cast<int>(q.Integer(2)),
            static_cast<uint32_t>(q.Integer(3)),static_cast<int>(q.Integer(4)),{}};
        for(int i=0;i<4;++i)f.values[i]=static_cast<uint32_t>(q.Integer(5+i));
        const auto stamp=q.Integer(9);
        if(!Valid(f)||stamp<=0||out.size()>=GWL_MAX_TEMPLATES*256)throw std::runtime_error("Invalid retained configuration field");
        const auto api=f.kind==Kind::BuildSelection?activeBuild:f.kind==Kind::EquipmentSelection?activeEquipment:Build(f.kind)?builds:equipment;
        out.push_back({f,stamp,api});
    }
    return out;
}
}
