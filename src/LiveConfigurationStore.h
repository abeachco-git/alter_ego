#pragma once
#include "AccountCacheSchema.h"
#include "CacheCharacterBinding.h"
#include "ItemBindingCache.h"
#include "../include/gw2live.h"
#include <array>
#include <set>
#include <tuple>
#include <vector>
#include <functional>

namespace AlterEgo::Cache::LiveConfigurationStore {
// Stable typed storage coordinates. These values are cache schema, not an
// extensible provider ABI or arbitrary memory addresses.
enum class Kind:int {BuildSelection=1,EquipmentSelection,Specialization,Heal,Utility,Elite,Item,Stat,Upgrades,Infusions,Skin,Dye1,Dye2,Dye3,Dye4,
    AquaticSkill=17,PetSelection,LegendPair,Upgrade1,Upgrade2,Infusion1,Infusion2,Infusion3};
inline constexpr bool SocketKind(Kind kind){return kind>=Kind::Upgrade1&&kind<=Kind::Infusion3;}
inline constexpr Kind SocketAt(bool infusion,size_t index){
    return static_cast<Kind>(static_cast<int>(infusion?Kind::Infusion1:Kind::Upgrade1)+index);
}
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
    // Positive incomplete equipment collections are receipt-only, never
    // a durable complete array or a replacement for one. Specialization
    // identity and independently positive traits have durable coordinates.
    bool partial=false;
    uint8_t empty_traits=0; // specialization tiers observed zero, never omitted
    std::optional<ItemBinding::Facts> binding{}; // only on an occupied base receipt
    bool TraitKnown(unsigned i)const{return i<3&&(values[i+1]||(empty_traits&(1u<<i)));}
};
// Internal cache coordinate, not a new provider/receipt field kind.
inline constexpr int AnonymousSpecializationKind=16;
inline bool AnonymousSpecialization(const Field& f){
    return f.kind==Kind::Specialization&&f.count==4&&!f.values[0];
}
inline int StorageKind(const Field& f){
    return AnonymousSpecialization(f)?AnonymousSpecializationKind:static_cast<int>(f.kind);
}
struct Retained {
    Field field;
    int64_t observedUs=0;
    // Historical evidence only. No session or freshness can be inferred
    // from the durable timestamp, even if the row is newer than API.
    int64_t apiUs=0;
    std::array<int64_t,3> traitUs{}; // independent evidence ages, never refreshed by omission
    // The caller must supply a context-qualified *current* receipt, not the
    // saved timestamp. A historical or superseded field cannot masquerade
    // as current. Dependent values also require the current base identity.
    bool Eligible(int64_t currentReceipt,uint32_t currentBase=0,uint32_t currentSkin=0)const{
        if(field.kind==Kind::Specialization)
            for(unsigned i=0;i<3;++i)if(field.TraitKnown(i)&&traitUs[i]!=currentReceipt)return false;
        return currentReceipt>0&&observedUs==currentReceipt&&observedUs>apiUs&&
            (!field.dependency||field.dependency==currentBase)&&
            (!DyeKind(field.kind)||(currentSkin&&field.values[0]==currentSkin));
    }
};
inline bool Build(Kind kind){return kind==Kind::BuildSelection||(kind>=Kind::Specialization&&kind<=Kind::Elite)||
    (kind>=Kind::AquaticSkill&&kind<=Kind::LegendPair);}
inline constexpr bool SkinPosition(int pos){
    return (pos>=static_cast<int>(GWL_EQUIP_HELM_AQUATIC)&&pos<=static_cast<int>(GWL_EQUIP_SHOULDERS))||
        (pos>=static_cast<int>(GWL_EQUIP_WEAPON_A_MAIN)&&pos<=static_cast<int>(GWL_EQUIP_WEAPON_AQUATIC_B));
}
inline bool Valid(const Field& f){
    if(f.count<0||f.count>4||f.tab<0||f.tab>static_cast<int>(GWL_MAX_TEMPLATES)||
       (f.binding&&(f.kind!=Kind::Item||f.count!=1||!f.values[0]||!ItemBinding::Valid(*f.binding))))return false;
    // Count zero is a fully observed empty line; count four preserves
    // the identity and sparse tier evidence (including explicit zeroes).
    if(f.kind==Kind::Specialization){
        if(f.partial||f.tab<=0||f.position<0||f.position>=3||f.dependency||(f.empty_traits&~7u))return false;
        if(f.count==0)return !f.empty_traits&&std::all_of(f.values.begin(),f.values.end(),[](auto id){return !id;});
        if(f.count!=4||(!f.values[0]&&!f.empty_traits))return false;
        for(unsigned i=0;i<3;++i)
            if(f.values[i+1]&&(!f.values[0]||(f.empty_traits&(1u<<i))||f.values[i+1]>2147483647u))return false;
        return true;
    }
    if(f.empty_traits)return false;
    if(f.partial&&(f.count<=0||(f.kind!=Kind::Upgrades&&f.kind!=Kind::Infusions)))return false;
    for(int i=0;i<4;++i)if((f.values[i]!=0)!=(i<f.count))return false;
    switch(f.kind){
    case Kind::BuildSelection:case Kind::EquipmentSelection:
        return f.tab==0&&f.position==0&&!f.dependency&&f.count==1&&f.values[0]<=GWL_MAX_TEMPLATES;
    case Kind::Specialization:return f.tab>0&&f.position>=0&&f.position<3&&!f.dependency&&f.count==4;
    case Kind::Heal:case Kind::Elite:return f.tab>0&&f.position==0&&!f.dependency&&f.count<=1;
    case Kind::Utility:return f.tab>0&&f.position>=0&&f.position<3&&!f.dependency&&f.count<=1;
    case Kind::AquaticSkill:return f.tab>0&&f.position>=0&&f.position<5&&!f.dependency&&f.count<=1;
    case Kind::PetSelection:return f.tab>0&&f.position>=0&&f.position<4&&!f.dependency&&f.count<=1;
    // Store the pair atomically, including the independently known mask.
    // Codes are offset by one (known zero=1); unknown slots carry no code.
    case Kind::LegendPair:
        return f.tab>0&&f.position>=0&&f.position<2&&!f.dependency&&f.count==3&&
            f.values[0]>=1&&f.values[0]<=3&&f.values[1]<=256&&f.values[2]<=256&&
            ((f.values[0]&1u)||f.values[1]==1)&&((f.values[0]&2u)||f.values[2]==1);
    case Kind::Upgrade1:case Kind::Upgrade2:case Kind::Infusion1:case Kind::Infusion2:case Kind::Infusion3:
        return f.tab>0&&f.position>=static_cast<int>(GWL_EQUIP_HELM_AQUATIC)&&f.position<=static_cast<int>(GWL_EQUIP_RELIC)&&
            f.dependency&&((f.count==1&&(f.values[0]==1||f.values[0]==2||f.values[0]==4))||
                (f.count==2&&f.values[0]==3));
    case Kind::Skin:return f.tab>0&&SkinPosition(f.position)&&f.dependency&&f.count==1;
    case Kind::Dye1:case Kind::Dye2:case Kind::Dye3:case Kind::Dye4:
        return f.tab>0&&DyePosition(f.position)&&f.dependency&&
            ((f.count==2&&f.values[1]==1)||(f.count==3&&f.values[1]==2&&f.values[2]<=2147483647u));
    case Kind::Item:case Kind::Stat:case Kind::Upgrades:case Kind::Infusions:
        return f.tab>0&&f.position>=static_cast<int>(GWL_EQUIP_HELM_AQUATIC)&&f.position<=static_cast<int>(GWL_EQUIP_RELIC)&&
            (f.kind==Kind::Item?(!f.dependency&&f.count<=1):
             f.dependency&&(f.kind==Kind::Stat?f.count<=1:f.count<=(f.kind==Kind::Upgrades?2:3)));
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
    constexpr std::size_t maximum=1+2*GWL_EQUIP_RELIC*14;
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
    auto prior=db.Prepare("SELECT binding_id,binding_revision,observed_us,kind,value_count,value1,trait1_us,trait2_us,trait3_us "
        "FROM private_live_configuration_values WHERE account=? AND character=? AND kind IN (?,?) AND tab=? AND position=?");
    auto retireAnonymous=db.Prepare("DELETE FROM private_live_configuration_values WHERE account=? AND character=? AND binding_id=? AND binding_revision=? AND kind=16 AND tab=? AND position=? AND observed_us<?");
    auto trimAnonymous=db.Prepare("UPDATE private_live_configuration_values SET trait1_us=?,trait2_us=?,trait3_us=? WHERE account=? AND character=? AND binding_id=? AND binding_revision=? AND kind=16 AND tab=? AND position=? AND observed_us<?");
    // A sparse line only replaces observed coordinates. Preserve old tier
    // evidence and its original timestamp for protection when the identity
    // is unchanged; retire all old tiers on an admitted identity change.
    auto put=db.Prepare("INSERT INTO private_live_configuration_values VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?) "
        "ON CONFLICT(account,character,kind,tab,position) DO UPDATE SET dependency=excluded.dependency,observed_us=excluded.observed_us,value_count=excluded.value_count,value1=excluded.value1,"
        "value2=CASE WHEN excluded.kind IN (3,16) AND excluded.value_count=4 AND value_count=4 AND value1=excluded.value1 AND excluded.trait1_us=0 THEN value2 ELSE excluded.value2 END,"
        "value3=CASE WHEN excluded.kind IN (3,16) AND excluded.value_count=4 AND value_count=4 AND value1=excluded.value1 AND excluded.trait2_us=0 THEN value3 ELSE excluded.value3 END,"
        "value4=CASE WHEN excluded.kind IN (3,16) AND excluded.value_count=4 AND value_count=4 AND value1=excluded.value1 AND excluded.trait3_us=0 THEN value4 ELSE excluded.value4 END,"
        "trait1_us=CASE WHEN excluded.kind IN (3,16) AND excluded.value_count=4 AND value_count=4 AND value1=excluded.value1 AND excluded.trait1_us=0 THEN trait1_us ELSE excluded.trait1_us END,"
        "trait2_us=CASE WHEN excluded.kind IN (3,16) AND excluded.value_count=4 AND value_count=4 AND value1=excluded.value1 AND excluded.trait2_us=0 THEN trait2_us ELSE excluded.trait2_us END,"
        "trait3_us=CASE WHEN excluded.kind IN (3,16) AND excluded.value_count=4 AND value_count=4 AND value1=excluded.value1 AND excluded.trait3_us=0 THEN trait3_us ELSE excluded.trait3_us END");
    const auto key=[&](auto& q,const Field& f,int offset){
        q.Bind(1,a.account);q.Bind(2,a.name);q.Bind(3+offset,StorageKind(f));q.Bind(4+offset,f.tab);q.Bind(5+offset,f.position);
    };
    auto forgetBinding=db.Prepare("DELETE FROM private_live_equipment_binding WHERE account=? AND character=? AND kind=7 AND tab=? AND position=?");
    auto putBinding=db.Prepare("INSERT INTO private_live_equipment_binding VALUES(?,?,7,?,?,?,?,?,?,?,?,?)");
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
        prior.Bind(1,a.account);prior.Bind(2,a.name);prior.Bind(3,static_cast<int>(f.kind));
        prior.Bind(4,f.kind==Kind::Specialization?AnonymousSpecializationKind:static_cast<int>(f.kind));
        prior.Bind(5,f.tab);prior.Bind(6,f.position);
        bool stale=false,sameParent=false,anonymousPresent=false;
        std::array<int64_t,3> anonymousTiers{};
        while(prior.Step()){
            if(prior.Integer(0)!=a.binding.id||prior.Integer(1)!=a.binding.revision)return false;
            stale|=prior.Integer(2)>=stamp;
            if(prior.Integer(3)==AnonymousSpecializationKind){
                anonymousPresent=true;
                for(unsigned i=0;i<3;++i)anonymousTiers[i]=prior.Integer(6+i);
            }else if(f.kind==Kind::Specialization){
                sameParent=f.count==4&&f.values[0]&&prior.Integer(4)==4&&
                    prior.Integer(5)==f.values[0];
            }
        }
        prior.Reset();if(stale)continue;
        // Partial positives cross the same API, prior-field, base and
        // transaction fences but do not replace durable complete facts.
        // Their admitted base advances the current receipt watermark.
        if(!f.partial){
            key(put,f,2);put.Bind(3,a.binding.id);put.Bind(4,a.binding.revision);
            put.Bind(8,f.dependency);put.Bind(9,stamp);put.Bind(10,f.count);
            for(int i=0;i<4;++i)put.Bind(11+i,f.values[i]);
            for(int i=0;i<3;++i)put.Bind(15+i,f.kind==Kind::Specialization&&f.TraitKnown(i)?stamp:int64_t{0});
            put.Execute();put.Reset();
            if(f.kind==Kind::Item){
                forgetBinding.Bind(1,a.account);forgetBinding.Bind(2,a.name);
                forgetBinding.Bind(3,f.tab);forgetBinding.Bind(4,f.position);
                forgetBinding.Execute();forgetBinding.Reset();
                if(f.binding){
                    putBinding.Bind(1,a.account);putBinding.Bind(2,a.name);
                    putBinding.Bind(3,f.tab);putBinding.Bind(4,f.position);
                    putBinding.Bind(5,stamp);putBinding.Bind(6,f.values[0]);
                    ItemBindingStore::Bind(putBinding,7,*f.binding);
                    putBinding.Execute();putBinding.Reset();
                }
            }
        }
        // Anonymous empty tiers cannot replace a historical parent or be
        // attributed to it. A new identity retires them; a same-parent
        // observation only retires the tiers it actually establishes.
        if(f.kind==Kind::Specialization&&!AnonymousSpecialization(f)&&anonymousPresent){
            if(sameParent)for(unsigned i=0;i<3;++i)
                if(f.TraitKnown(i))anonymousTiers[i]=0;
            const bool retain=sameParent&&std::any_of(anonymousTiers.begin(),anonymousTiers.end(),[](auto t){return t>0;});
            auto& q=retain?trimAnonymous:retireAnonymous;
            int j=1;
            if(retain)for(auto t:anonymousTiers)q.Bind(j++,t);
            q.Bind(j++,a.account);q.Bind(j++,a.name);q.Bind(j++,a.binding.id);q.Bind(j++,a.binding.revision);
            q.Bind(j++,f.tab);q.Bind(j++,f.position);q.Bind(j++,stamp);
            q.Execute();q.Reset();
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
    // Positional sockets and explicitly empty stat selections are instance-dependent.
    // A changed base retires these observations; same-ID historical evidence remains
    // protection only, never current without this exact receipt.
    auto retireSockets=db.Prepare("DELETE FROM private_live_configuration_values WHERE account=? AND character=? AND binding_id=? AND binding_revision=? AND (kind BETWEEN 20 AND 24 OR (kind=8 AND value_count=0)) AND tab=? AND position=? AND observed_us<? AND dependency<>?");
    for(const auto& f:winners)if(f.kind==Kind::Item){
        retireSockets.Bind(1,a.account);retireSockets.Bind(2,a.name);
        retireSockets.Bind(3,a.binding.id);retireSockets.Bind(4,a.binding.revision);
        retireSockets.Bind(5,f.tab);retireSockets.Bind(6,f.position);retireSockets.Bind(7,stamp);
        retireSockets.Bind(8,f.values[0]);retireSockets.Execute();retireSockets.Reset();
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
    auto q=db.Prepare("SELECT l.kind,l.tab,l.position,l.dependency,l.value_count,l.value1,l.value2,l.value3,l.value4,l.observed_us,l.trait1_us,l.trait2_us,l.trait3_us,"
        "b.observed_us,b.account_bound,b.character_bound,b.acquire_policy,b.use_policy,b.owner "
        "FROM private_live_configuration_values l LEFT JOIN private_live_equipment_binding b "
        "ON b.account=l.account AND b.character=l.character AND b.kind=l.kind AND b.tab=l.tab AND b.position=l.position "
        "AND b.observed_us=l.observed_us AND b.item_id=l.value1 "
        "WHERE l.account=? AND l.character=? AND l.binding_id=? AND l.binding_revision=? ORDER BY l.kind,l.tab,l.position");
    q.Bind(1,a.account);q.Bind(2,a.name);q.Bind(3,a.binding.id);q.Bind(4,a.binding.revision);
    std::vector<Retained> out;
    while(q.Step()){
        const auto storageKind=q.Integer(0);
        Field f{storageKind==AnonymousSpecializationKind?Kind::Specialization:static_cast<Kind>(storageKind),
            static_cast<int>(q.Integer(1)),static_cast<int>(q.Integer(2)),
            static_cast<uint32_t>(q.Integer(3)),static_cast<int>(q.Integer(4)),{}};
        for(int i=0;i<4;++i)f.values[i]=static_cast<uint32_t>(q.Integer(5+i));
        const auto stamp=q.Integer(9);f.binding=ItemBindingStore::Read(q,13);
        if(stamp<=0||out.size()>=GWL_MAX_TEMPLATES*320)throw std::runtime_error("Invalid retained configuration field");
        const auto api=f.kind==Kind::BuildSelection?activeBuild:f.kind==Kind::EquipmentSelection?activeEquipment:Build(f.kind)?builds:equipment;
        std::array<int64_t,3> tiers{};
        for(int i=0;i<3;++i){
            tiers[i]=q.Integer(10+i);
            if(tiers[i]<0||tiers[i]>stamp||
               (f.kind!=Kind::Specialization&&tiers[i])||
               (f.kind==Kind::Specialization&&f.values[i+1]&&!tiers[i]))
                throw std::runtime_error("Invalid retained trait observation");
            if(f.kind==Kind::Specialization&&tiers[i]&&!f.values[i+1])
                f.empty_traits|=static_cast<uint8_t>(1u<<i);
        }
        if(!Valid(f)||((storageKind==AnonymousSpecializationKind)!=AnonymousSpecialization(f)))
            throw std::runtime_error("Invalid retained configuration field");
        out.push_back({f,stamp,api,tiers});
    }
    return out;
}
}
