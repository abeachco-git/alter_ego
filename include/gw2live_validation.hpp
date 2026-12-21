#pragma once
// Public ABI invariants only; no game access or domain persistence.
// Both producer and consumer must independently check identity and semantics.
#include "gw2live.h"
#include <cstddef>
#include <cstring>
#include <type_traits>

namespace gwl_contract {
inline bool capabilities(const GWL_ApiV1_1& a,uint64_t expected) noexcept {
    const auto bits=a.base.info.capabilities;
    if(bits!=expected||(bits&~GWL_CAP_KNOWN_V1_1)||!(bits&GWL_CAP_BENIGN_ECHO))return false;
    const auto agrees=[bits](uint64_t bit,bool present){return bool(bits&bit)==present;};
    return agrees(GWL_CAP_BUILD,a.read_build!=nullptr)&&
        agrees(GWL_CAP_EQUIPMENT,a.read_equipment!=nullptr)&&
        agrees(GWL_CAP_INVENTORY,a.read_inventory!=nullptr)&&
        agrees(GWL_CAP_SHARED_INVENTORY,a.read_shared_inventory!=nullptr)&&
        agrees(GWL_CAP_BANK,a.read_bank!=nullptr)&&
        agrees(GWL_CAP_MATERIALS,a.read_materials!=nullptr)&&
        agrees(GWL_CAP_COLLECTIONS,a.read_collections!=nullptr)&&
        agrees(GWL_CAP_WALLET,a.read_wallet!=nullptr)&&
        agrees(GWL_CAP_VAULT,a.read_vault!=nullptr)&&
        agrees(GWL_CAP_RANGER_PETS,a.read_pets!=nullptr)&&
        agrees(GWL_CAP_FAST_LOAD,a.read_load_roster!=nullptr)&&
        agrees(GWL_CAP_FAST_LOAD,a.fast_load!=nullptr);
}
// The separately negotiated scoped ABI must not have a second unscoped
// configuration execution path. Other capability pointers retain 1.1 rules.
inline bool capabilities(const GWL_ApiV1_2& a,uint64_t expected) noexcept {
    constexpr uint64_t configuration=GWL_CAP_BUILD|GWL_CAP_EQUIPMENT;
    const auto bits=a.observation.base.info.capabilities;
    if(bits!=expected||a.observation.read_build||a.observation.read_equipment||
       bool(bits&GWL_CAP_BUILD)!=(a.read_scoped_build!=nullptr)||
       bool(bits&GWL_CAP_EQUIPMENT)!=(a.read_scoped_equipment!=nullptr))return false;
    auto common=a.observation;
    common.base.info.capabilities=bits&~configuration;
    return capabilities(common,expected&~configuration);
}
// Staged 1.3 validation; old ABI masks still reject the new bit.
inline bool capabilities(const GWL_ApiV1_3& a,uint64_t expected) noexcept {
    constexpr uint64_t appearance=GWL_CAP_EQUIPMENT|GWL_CAP_EQUIPMENT_DYES;
    const auto bits=a.scoped.observation.base.info.capabilities;
    if(bits!=expected||(bits&appearance)!=appearance||
       a.scoped.read_scoped_equipment||!a.read_scoped_appearance)return false;
    auto common=a.scoped;
    common.observation.base.info.capabilities=bits&~appearance;
    return capabilities(common,expected&~appearance);
}
inline bool capabilities(const GWL_ApiV1_4& a,uint64_t expected) noexcept {
    const auto bits=a.appearance.scoped.observation.base.info.capabilities;
    if(bits!=expected||!(bits&GWL_CAP_CHARACTER_LOCATION)||!a.read_locations)return false;
    auto common=a.appearance;
    common.scoped.observation.base.info.capabilities=bits&~GWL_CAP_CHARACTER_LOCATION;
    return capabilities(common,expected&~GWL_CAP_CHARACTER_LOCATION);
}
inline bool capabilities(const GWL_ApiV1_5& a,uint64_t expected) noexcept {
    const auto bits=a.location.appearance.scoped.observation.base.info.capabilities;
    if(bits!=expected)return false;
    const auto agrees=[bits](uint64_t extension,uint64_t base,bool present){
        return bool(bits&extension)==present&&(!present||(bits&base)==base);
    };
    if(!agrees(GWL_CAP_EXTENDED_BUILD,GWL_CAP_BUILD,a.read_extended_build!=nullptr)||
       !agrees(GWL_CAP_RANGER_OWNERSHIP,GWL_CAP_RANGER_PETS,a.read_extended_pets!=nullptr)||
       !agrees(GWL_CAP_EQUIPMENT_BINDING|GWL_CAP_EQUIPMENT_SOCKETS,GWL_CAP_EQUIPMENT|GWL_CAP_EQUIPMENT_DYES,a.read_extended_equipment!=nullptr)||
       !agrees(GWL_CAP_INVENTORY_BINDING,GWL_CAP_INVENTORY,a.read_bound_inventory!=nullptr)||
       !agrees(GWL_CAP_SHARED_BINDING,GWL_CAP_SHARED_INVENTORY,a.read_bound_shared_inventory!=nullptr)||
       !agrees(GWL_CAP_BANK_BINDING,GWL_CAP_BANK,a.read_bound_bank!=nullptr))return false;
    auto common=a.location;
    common.appearance.scoped.observation.base.info.capabilities=bits&~GWL_CAP_EXTENDED_FIELDS;
    return capabilities(common,expected&~GWL_CAP_EXTENDED_FIELDS);
}
inline bool capabilities(const GWL_ApiV1_6& a,uint64_t expected) noexcept {
    const auto bits=a.extended.location.appearance.scoped.observation.base.info.capabilities;
    if(bits!=expected||bool(bits&GWL_CAP_INDEPENDENT_VAULT)!=(a.read_independent_vault!=nullptr)||
       ((bits&GWL_CAP_INDEPENDENT_VAULT)&&!(bits&GWL_CAP_VAULT)))return false;
    auto common=a.extended;
    common.location.appearance.scoped.observation.base.info.capabilities=bits&~GWL_CAP_INDEPENDENT_VAULT;
    return capabilities(common,expected&~GWL_CAP_INDEPENDENT_VAULT);
}
inline bool capabilities(const GWL_ApiV1_7& a,uint64_t expected) noexcept {
    const auto bits=a.vault.extended.location.appearance.scoped.observation.base.info.capabilities;
    if(bits!=expected||bool(bits&GWL_CAP_EQUIPMENT_INSTANCES)!=(a.read_equipment_instances!=nullptr)||
       ((bits&GWL_CAP_EQUIPMENT_INSTANCES)&&
        (bits&(GWL_CAP_EQUIPMENT|GWL_CAP_EQUIPMENT_DYES))!=(GWL_CAP_EQUIPMENT|GWL_CAP_EQUIPMENT_DYES)))return false;
    auto common=a.vault;
    common.extended.location.appearance.scoped.observation.base.info.capabilities=bits&~GWL_CAP_EQUIPMENT_INSTANCES;
    return capabilities(common,expected&~GWL_CAP_EQUIPMENT_INSTANCES);
}
inline bool capabilities(const GWL_ApiV1_8& a,uint64_t expected) noexcept {
    const auto bits=a.instances.vault.extended.location.appearance.scoped.observation.base.info.capabilities;
    if(bits!=expected||bool(bits&GWL_CAP_ACHIEVEMENTS)!=(a.read_achievements!=nullptr))return false;
    auto common=a.instances;
    common.vault.extended.location.appearance.scoped.observation.base.info.capabilities=bits&~GWL_CAP_ACHIEVEMENTS;
    return capabilities(common,expected&~GWL_CAP_ACHIEVEMENTS);
}
inline bool capabilities(const GWL_ApiV1_9& a,uint64_t expected) noexcept {
    const auto bits=a.achievements.instances.vault.extended.location.appearance.scoped.observation.base.info.capabilities;
    if(bits!=expected||bool(bits&GWL_CAP_LEGENDARY_ARMORY)!=(a.read_armory!=nullptr))return false;
    auto common=a.achievements;
    common.instances.vault.extended.location.appearance.scoped.observation.base.info.capabilities=bits&~GWL_CAP_LEGENDARY_ARMORY;
    return capabilities(common,expected&~GWL_CAP_LEGENDARY_ARMORY);
}
inline bool configuration_scope(GWL_ConfigurationScope scope) noexcept {
    return scope==GWL_CONFIGURATION_ACTIVE||scope==GWL_CONFIGURATION_ALL;
}
// Canonical, bounded string representation. Actual character-name encoding
// and independently observed identity are a provider/host responsibility.
inline bool name(const char (&value)[GWL_NAME_BYTES]) noexcept {
    const auto* end=static_cast<const char*>(std::memchr(value,0,sizeof(value)));
    if(!end||end==value)return false;
    for(auto p=end;p!=value+sizeof(value);++p)if(*p)return false;
    return true;
}
inline bool context(const GWL_Context& c) noexcept {
    return c.size==sizeof(c)&&c.map_id&&c.session_generation&&
        c.account_generation&&c.character_generation&&c.credential_generation&&name(c.character);
}
inline bool same_context(const GWL_Context& a,const GWL_Context& b) noexcept {
    return context(a)&&context(b)&&a.map_id==b.map_id&&a.profession==b.profession&&a.race==b.race&&
        a.session_generation==b.session_generation&&a.account_generation==b.account_generation&&
        a.character_generation==b.character_generation&&a.credential_generation==b.credential_generation&&
        std::memcmp(a.character,b.character,sizeof(a.character))==0;
}
inline bool request(const GWL_Request& r) noexcept {
    return r.size==sizeof(r)&&r.reserved==0&&r.request_id&&context(r.context);
}
inline bool successful_read(GWL_Status status) noexcept {return status==GWL_OK||status==GWL_PARTIAL;}
inline bool result(GWL_Status status,const GWL_Request& issued,const GWL_Context& current,
                   const GWL_Result& received,uint32_t capacity,uint32_t maximum) noexcept {
    return successful_read(status)&&request(issued)&&capacity<=maximum&&
        received.size==sizeof(received)&&received.reserved==0&&
        received.count<=capacity&&received.request_id==issued.request_id&&
        same_context(issued.context,received.context)&&same_context(issued.context,current);
}
inline bool value(const GWL_U32& v) noexcept {
    return v.state==GWL_VALUE_KNOWN||(v.state==GWL_VALUE_UNKNOWN&&v.value==0);
}
inline bool value(const GWL_U64& v) noexcept {
    return v.reserved==0&&(v.state==GWL_VALUE_KNOWN||(v.state==GWL_VALUE_UNKNOWN&&v.value==0));
}
inline bool row(const GWL_ArmoryRow& r) noexcept {
    return r.item_id&&!r.reserved&&value(r.unlocked);
}
inline bool armory_rows(GWL_Status status,const GWL_ArmoryRow* rows,uint32_t count) noexcept {
    if((status!=GWL_OK&&status!=GWL_PARTIAL)||!rows||!count||count>GWL_MAX_ARMORY_ROWS)return false;
    uint32_t previous=0;
    for(uint32_t i=0;i<count;++i){
        if(!row(rows[i])||rows[i].item_id<=previous)return false;
        previous=rows[i].item_id;
    }
    return true;
}
inline bool flag(const GWL_U32& v) noexcept {return value(v)&&v.value<=1;}
inline bool slot(uint32_t v) noexcept {return v<=GWL_SLOT_OCCUPIED;}
inline bool no_value(const GWL_U32& v) noexcept {return v.state==GWL_VALUE_UNKNOWN&&v.value==0;}
inline bool optional_id(const GWL_U32& v) noexcept {return value(v);}
template<class T,std::size_t N,class Check>
inline bool all(const T (&a)[N],Check check) noexcept {
    for(const auto& v:a)if(!check(v))return false;
    return true;
}
inline bool achievement_query(const GWL_AchievementQuery& q) noexcept {
    return q.size==sizeof(q)&&q.limit&&q.limit<=GWL_MAX_ACHIEVEMENT_PAGE;
}
inline bool row(const GWL_AchievementRow& r) noexcept {
    if(!slot(r.position_state)||r.reserved||!value(r.achievement_id)||!value(r.required)||!value(r.progress)||!flag(r.completed)||
       !value(r.definition_extent)||!value(r.objective_word_count))return false;
    if(r.position_state!=GWL_SLOT_OCCUPIED){
        if(r.achievement_id.state||r.required.state||r.progress.state||r.completed.state||r.definition_extent.state||r.objective_word_count.state)return false;
    }else if(!r.achievement_id.state||!r.achievement_id.value)return false;
    if(r.completed.state&&(!r.required.state||!r.required.value||!r.progress.state||
       r.completed.value!=uint32_t(r.progress.value>=r.required.value)))return false;
    if(r.objective_word_count.value>GWL_MAX_ACHIEVEMENT_WORDS)return false;
    uint32_t set=0;
    for(uint32_t i=0;i<GWL_MAX_ACHIEVEMENT_WORDS;++i){
        if(i>=r.objective_word_count.value){if(r.objective_bits[i])return false;}
        else for(uint32_t bits=r.objective_bits[i];bits;bits&=bits-1)++set;
    }
    if(r.objective_word_count.state&&r.progress.state&&set!=r.progress.value)return false;
    return true;
}
inline bool row(const GWL_AchievementPage& p) noexcept {
    if(p.size!=sizeof(p)||p.reserved||p.count>GWL_MAX_ACHIEVEMENT_PAGE||
       p.count>(p.start<p.total?p.total-p.start:0u)||!value(p.rotation)||
       (!p.category_id&&p.rotation.state))return false;
    for(uint32_t i=0;i<GWL_MAX_ACHIEVEMENT_PAGE;++i){
        if(!row(p.rows[i])||(i>=p.count&&p.rows[i].position_state!=GWL_SLOT_UNKNOWN))return false;
    }
    return true;
}
inline bool achievement_reply(const GWL_AchievementQuery& q,const GWL_AchievementPage& p,GWL_Status status) noexcept {
    if(!achievement_query(q)||!row(p)||q.category_id!=p.category_id||q.start!=p.start)return false;
    const auto remaining=p.start<p.total?p.total-p.start:0u;
    const auto expected=remaining<q.limit?remaining:q.limit;
    if(p.count!=expected||!successful_read(status))return false;
    if(status==GWL_OK)for(uint32_t i=0;i<p.count;++i)if(p.rows[i].position_state==GWL_SLOT_UNKNOWN)return false;
    return true;
}
inline bool row(const GWL_BuildRow& r) noexcept {
    return r.index<GWL_MAX_TEMPLATES&&!r.reserved&&flag(r.active)&&
        all(r.skills,optional_id)&&all(r.specializations,optional_id)&&
        all(r.traits,[](const auto& traits){return all(traits,optional_id);});
}
inline bool row(const GWL_EquipmentRow& r) noexcept {
    if(r.template_index>=GWL_MAX_TEMPLATES||r.slot<GWL_EQUIP_HELM_AQUATIC||
        r.slot>GWL_EQUIP_RELIC||r.reserved||!slot(r.state)||!flag(r.active))return false;
    if(r.state!=GWL_SLOT_OCCUPIED)
        return no_value(r.item_id)&&no_value(r.stat_id)&&no_value(r.skin_id)&&
            all(r.upgrades,no_value)&&all(r.infusions,no_value);
    return optional_id(r.item_id)&&optional_id(r.stat_id)&&optional_id(r.skin_id)&&
        all(r.upgrades,optional_id)&&all(r.infusions,optional_id)&&
        (r.item_id.state!=GWL_VALUE_KNOWN||r.item_id.value!=0);
}
inline bool dye_channel(const GWL_DyeChannel& d) noexcept {
    if(d.reserved||d.applicability>GWL_DYE_INAPPLICABLE||!value(d.dye_id))return false;
    if(d.applicability==GWL_DYE_INAPPLICABLE)return no_value(d.dye_id);
    return d.dye_id.state==GWL_VALUE_UNKNOWN||d.dye_id.value>0;
}
inline bool unknown_dye(const GWL_DyeChannel& d) noexcept {
    return d.applicability==GWL_DYE_APPLICABILITY_UNKNOWN&&no_value(d.dye_id)&&!d.reserved;
}
inline bool row(const GWL_EquipmentAppearanceRow& r) noexcept {
    const auto& e=r.equipment;
    if(!row(e)||!all(r.dyes,dye_channel))return false;
    if(all(r.dyes,unknown_dye))return true;
    // Optional dye evidence must be bound to a known occupied base item and
    // applied skin on a dye-capable equipment category. This is not proof
    // of skin-specific geometry or a valid catalog identity.
    return e.state==GWL_SLOT_OCCUPIED&&e.slot>=GWL_EQUIP_HELM_AQUATIC&&
        e.slot<=GWL_EQUIP_SHOULDERS&&e.item_id.state==GWL_VALUE_KNOWN&&
        e.item_id.value&&e.skin_id.state==GWL_VALUE_KNOWN&&e.skin_id.value;
}
// Scope validation is independent of semantic completeness. An active
// response cannot contain another template, or an ambiguous active marker.
inline bool scoped_build(GWL_ConfigurationScope scope,const GWL_BuildRow* rows,uint32_t count) noexcept {
    if(!configuration_scope(scope)||!rows||!count||count>GWL_MAX_TEMPLATES||
       (scope==GWL_CONFIGURATION_ACTIVE&&count!=1))return false;
    uint32_t seen=0,active=0;
    for(uint32_t i=0;i<count;++i){
        const auto& r=rows[i];
        if(!row(r)||r.active.state!=GWL_VALUE_KNOWN)return false;
        const uint32_t bit=uint32_t{1}<<r.index;
        if(seen&bit)return false;
        seen|=bit;active+=r.active.value;
    }
    return active==1;
}
// The shared scope validator also admits the later extended equipment row.
inline bool row(const GWL_ExtendedEquipmentRow& r) noexcept;
inline bool row(const GWL_EquipmentInstanceRow& r) noexcept;
template<class Row,class Equipment>
inline bool scoped_equipment_impl(GWL_ConfigurationScope scope,const Row* rows,uint32_t count,Equipment equipment) noexcept {
    if(!configuration_scope(scope)||!rows||!count||count>GWL_MAX_EQUIPMENT_ROWS)return false;
    uint32_t seen[GWL_MAX_TEMPLATES]{},selected=GWL_MAX_TEMPLATES;
    uint32_t knownInactive=0;
    for(uint32_t i=0;i<count;++i){
        if(!row(rows[i]))return false;
        const auto& r=equipment(rows[i]);
        if(r.active.state!=GWL_VALUE_KNOWN)return false;
        const uint32_t bit=uint32_t{1}<<(r.slot-1);
        if(seen[r.template_index]&bit)return false;
        seen[r.template_index]|=bit;
        if(r.active.value){
            if((selected!=GWL_MAX_TEMPLATES&&selected!=r.template_index)||
               (knownInactive&(uint32_t{1}<<r.template_index)))return false;
            selected=r.template_index;
        }else{
            if(scope==GWL_CONFIGURATION_ACTIVE||selected==r.template_index)return false;
            knownInactive|=uint32_t{1}<<r.template_index;
        }
    }
    return selected!=GWL_MAX_TEMPLATES;
}
inline bool scoped_equipment(GWL_ConfigurationScope scope,const GWL_EquipmentRow* rows,uint32_t count) noexcept {
    return scoped_equipment_impl(scope,rows,count,[](const auto& r)->const GWL_EquipmentRow&{return r;});
}
inline bool scoped_appearance(GWL_ConfigurationScope scope,const GWL_EquipmentAppearanceRow* rows,uint32_t count) noexcept {
    return scoped_equipment_impl(scope,rows,count,[](const auto& r)->const GWL_EquipmentRow&{return r.equipment;});
}
inline bool row(const GWL_ItemRow& r) noexcept {
    if((r.kind!=GWL_ITEM_POSITION&&r.kind!=GWL_BAG_POSITION)||!slot(r.state))return false;
    if(r.state!=GWL_SLOT_OCCUPIED)
        return no_value(r.item_id)&&no_value(r.quantity)&&no_value(r.bag_capacity);
    return optional_id(r.item_id)&&value(r.quantity)&&value(r.bag_capacity)&&
        (r.item_id.state!=GWL_VALUE_KNOWN||r.item_id.value!=0)&&
        (r.kind==GWL_ITEM_POSITION||r.quantity.state!=GWL_VALUE_KNOWN||r.quantity.value!=0)&&
        (r.kind==GWL_BAG_POSITION||no_value(r.bag_capacity));
}
inline bool row(const GWL_MaterialRow& r) noexcept {return r.item_id&&!r.reserved&&value(r.quantity);}
inline bool row(const GWL_CollectionRow& r) noexcept {return r.collection_id&&optional_id(r.item_id)&&flag(r.owned);}
// Legacy complete-wallet receipts excluded Gem. Only use this for implicit
// sparse absence from receipts that may predate Gem support, never to reject
// an explicit observed currency row (new providers emit Gem even at zero).
inline constexpr bool regular_wallet_currency(uint32_t id) noexcept {return id!=0&&id!=4;}
inline bool row(const GWL_WalletRow& r) noexcept {return r.currency_id&&!r.reserved&&value(r.balance);}
inline bool row(const GWL_VaultRow& r) noexcept {
    return r.group>=GWL_VAULT_DAILY&&r.group<=GWL_VAULT_SPECIAL&&r.objective_id&&
        value(r.required)&&value(r.progress)&&flag(r.claimed)&&value(r.period_end_unix_ms)&&
        (r.period_end_unix_ms.state!=GWL_VALUE_KNOWN||
         (r.period_end_unix_ms.value>0&&r.period_end_unix_ms.value<=UINT64_C(4294967295000)&&
          r.period_end_unix_ms.value%1000==0));
}
inline bool vault_period(const GWL_U64& end) noexcept {
    return value(end)&&(end.state!=GWL_VALUE_KNOWN||
        (end.value>0&&end.value<=UINT64_C(4294967295000)&&end.value%1000==0));
}
inline bool row(const GWL_VaultObservation& r) noexcept {
    if(r.group<GWL_VAULT_DAILY||r.group>GWL_VAULT_SPECIAL||
       !vault_period(r.period_end_unix_ms)||!value(r.required)||!value(r.progress)||
       !flag(r.completed)||!flag(r.claimed))return false;
    if(!r.objective_id){
        if(r.membership>GWL_VAULT_MEMBERSHIP_COMPLETE||r.objective_count>GWL_MAX_OBJECTIVES||
           !no_value(r.required)||!no_value(r.progress)||!no_value(r.completed)||!no_value(r.claimed))return false;
        if(r.membership==GWL_VAULT_MEMBERSHIP_UNKNOWN)return r.objective_count==0;
        if(r.membership==GWL_VAULT_MEMBERSHIP_PARTIAL)return r.objective_count>0;
        return r.period_end_unix_ms.state==GWL_VALUE_KNOWN;
    }
    if(r.membership||r.objective_count||(r.required.state==GWL_VALUE_KNOWN&&
       !r.required.value))return false;
    if(r.progress.state==GWL_VALUE_KNOWN&&(r.required.state!=GWL_VALUE_KNOWN||
       r.progress.value>r.required.value))return false;
    if(r.completed.state==GWL_VALUE_KNOWN&&(r.progress.state!=GWL_VALUE_KNOWN||
       bool(r.completed.value)!=(r.progress.value==r.required.value)))return false;
    return !(r.claimed.state==GWL_VALUE_KNOWN&&r.claimed.value&&
       r.completed.state==GWL_VALUE_KNOWN&&!r.completed.value);
}
// Exactly three ordered summaries and their contiguous objective rows.
// UTC freshness is separate from row shape; callers check the actual clock
// on admission and again before retaining/reusing a period.
inline bool vault_observations(const GWL_VaultObservation* rows,uint32_t count) noexcept {
    if(!rows||count<3||count>GWL_MAX_VAULT_OBSERVATIONS)return false;
    uint32_t i=0;
    for(uint32_t group=GWL_VAULT_DAILY;group<=GWL_VAULT_SPECIAL;++group){
        if(i>=count)return false;
        const auto& summary=rows[i++];
        if(!row(summary)||summary.group!=group||summary.objective_id||
           summary.objective_count>count-i)return false;
        for(uint32_t j=0;j<summary.objective_count;++j){
            const auto& r=rows[i+j];
            if(!row(r)||r.group!=group||!r.objective_id||
               r.period_end_unix_ms.state!=summary.period_end_unix_ms.state||
               r.period_end_unix_ms.value!=summary.period_end_unix_ms.value)return false;
            for(uint32_t k=0;k<j;++k)if(rows[i+k].objective_id==r.objective_id)return false;
        }
        i+=summary.objective_count;
    }
    return i==count;
}
inline bool vault_current_period(const GWL_U64& end,uint64_t now_unix_ms) noexcept {
    return now_unix_ms>0&&vault_period(end)&&end.state==GWL_VALUE_KNOWN&&end.value>now_unix_ms;
}
inline bool vault_expected(const GWL_VaultExpected* expected,uint32_t count) noexcept {
    if(!expected||!count||count>GWL_MAX_OBJECTIVES)return false;
    for(uint32_t i=0;i<count;++i){
        const auto& e=expected[i];
        if(e.group<GWL_VAULT_DAILY||e.group>GWL_VAULT_SPECIAL||!e.objective_id||!e.required||
           e.reserved||e.reset_unix_ms<=1000u||
           e.reset_unix_ms>UINT64_C(4294967295000)||e.reset_unix_ms%1000)return false;
        for(uint32_t j=0;j<i;++j)if(expected[j].group==e.group&&
           (expected[j].objective_id==e.objective_id||expected[j].reset_unix_ms!=e.reset_unix_ms))return false;
    }
    return true;
}
inline bool vault_matches(const GWL_VaultRow& r,const GWL_VaultExpected& e) noexcept {
    return row(r)&&r.group==e.group&&r.objective_id==e.objective_id&&
        r.required.state==GWL_VALUE_KNOWN&&r.required.value==e.required&&
        r.progress.state==GWL_VALUE_KNOWN&&r.progress.value<=e.required&&
        !(r.claimed.state==GWL_VALUE_KNOWN&&r.claimed.value&&r.progress.value!=e.required)&&
        r.period_end_unix_ms.state==GWL_VALUE_KNOWN&&
        (r.period_end_unix_ms.value==e.reset_unix_ms||
         (r.group==GWL_VAULT_DAILY&&e.reset_unix_ms>1000u&&r.period_end_unix_ms.value==e.reset_unix_ms-1000u));
}
// An additional objective may be displayed only in a group with a returned
// exact API anchor and identical observed period. A conflicting expected ID
// must never become an additional objective.
inline bool vault_admitted(const GWL_VaultRow& r,const GWL_VaultExpected* expected,uint32_t expectedCount,
    const GWL_VaultRow* observed,uint32_t observedCount) noexcept {
    if(!row(r)||!expected||!observed||expectedCount>GWL_MAX_OBJECTIVES||observedCount>GWL_MAX_OBJECTIVES)return false;
    for(uint32_t j=0;j<expectedCount;++j){
        if(r.group==expected[j].group&&r.objective_id==expected[j].objective_id)
            return vault_matches(r,expected[j]);
    }
    if(r.required.state!=GWL_VALUE_KNOWN||!r.required.value||
       r.progress.state!=GWL_VALUE_KNOWN||r.progress.value>r.required.value||
       r.claimed.state!=GWL_VALUE_KNOWN||(r.claimed.value&&r.progress.value!=r.required.value)||
       r.period_end_unix_ms.state!=GWL_VALUE_KNOWN)return false;
    for(uint32_t i=0;i<observedCount;++i){
        const auto& anchor=observed[i];
        if(anchor.group!=r.group||anchor.period_end_unix_ms.value!=r.period_end_unix_ms.value)continue;
        for(uint32_t j=0;j<expectedCount;++j)if(vault_matches(anchor,expected[j]))return true;
    }
    return false;
}
inline bool vault_reply(const GWL_VaultExpected* expected,uint32_t expectedCount,
    const GWL_VaultRow* observed,uint32_t observedCount) noexcept {
    if(!vault_expected(expected,expectedCount)||!observed||!observedCount||observedCount>GWL_MAX_OBJECTIVES)return false;
    for(uint32_t i=0;i<observedCount;++i){
        if(!vault_admitted(observed[i],expected,expectedCount,observed,observedCount))return false;
        for(uint32_t j=0;j<i;++j)if(observed[j].group==observed[i].group&&
            (observed[j].objective_id==observed[i].objective_id||
             observed[j].period_end_unix_ms.value!=observed[i].period_end_unix_ms.value))return false;
    }
    return true;
}
inline bool row(const GWL_PetRow& r) noexcept {
    return (r.kind==GWL_PET_ROSTER||r.kind==GWL_PET_EQUIPPED)&&optional_id(r.pet_id)&&flag(r.unlocked);
}
// Extended fields are independently optional; a missing child is not a
// malformed parent. Wire-shape validation does not qualify public IDs.
inline bool selection_group(uint32_t applicability,uint32_t reserved) noexcept {
    return !reserved&&applicability<=GWL_INAPPLICABLE;
}
template<std::size_t N>
inline bool selection_group(uint32_t applicability,uint32_t reserved,const GWL_U32 (&ids)[N]) noexcept {
    return selection_group(applicability,reserved)&&
        (applicability==GWL_APPLICABLE?all(ids,optional_id):all(ids,no_value));
}
inline bool empty_legend(const GWL_LegendSelection& l) noexcept {
    return no_value(l.legend_id)&&no_value(l.active)&&all(l.skills,no_value);
}
inline bool legend_pair(const GWL_LegendPair& p,bool activeTemplate) noexcept {
    if(!selection_group(p.applicability,p.reserved))return false;
    if(p.applicability!=GWL_APPLICABLE)return all(p.legends,empty_legend);
    unsigned active=0;
    for(const auto& l:p.legends){
        if(!optional_id(l.legend_id)||l.legend_id.value>255||!flag(l.active)||!all(l.skills,optional_id))return false;
        if((!activeTemplate||!l.legend_id.value)&&!no_value(l.active))return false;
        if(!l.legend_id.value&&!all(l.skills,no_value))return false;
        active+=l.active.value;
    }
    return active<=1;
}
inline bool row(const GWL_ExtendedBuildRow& r) noexcept {
    return row(r.build)&&selection_group(r.aquatic.applicability,r.aquatic.reserved,r.aquatic.skills)&&
        selection_group(r.ranger.applicability,r.ranger.reserved,r.ranger.pets)&&
        legend_pair(r.terrestrial_legends,r.build.active.value==1)&&
        legend_pair(r.aquatic_legends,r.build.active.value==1);
}
inline bool extended_build_fields(const GWL_ExtendedBuildRow& r,uint64_t capabilities) noexcept {
    return row(r)&&
        ((capabilities&GWL_CAP_AQUATIC_SKILLS)||r.aquatic.applicability==GWL_APPLICABILITY_UNKNOWN)&&
        ((capabilities&GWL_CAP_RANGER_SELECTIONS)||r.ranger.applicability==GWL_APPLICABILITY_UNKNOWN)&&
        ((capabilities&GWL_CAP_REVENANT_LEGENDS)||
          (r.terrestrial_legends.applicability==GWL_APPLICABILITY_UNKNOWN&&r.aquatic_legends.applicability==GWL_APPLICABILITY_UNKNOWN));
}
inline bool scoped_extended_build(GWL_ConfigurationScope scope,const GWL_ExtendedBuildRow* rows,uint32_t count,uint64_t capabilities) noexcept {
    if(!rows||!count||count>GWL_MAX_TEMPLATES)return false;
    GWL_BuildRow prefix[GWL_MAX_TEMPLATES]{};
    for(uint32_t i=0;i<count;++i){
        if(!extended_build_fields(rows[i],capabilities))return false;
        prefix[i]=rows[i].build;
    }
    return scoped_build(scope,prefix,count);
}
inline bool empty_name(const char (&v)[GWL_NAME_BYTES]) noexcept {
    return all(v,[](char c){return c==0;});
}
inline bool unknown_binding(const GWL_ItemBinding& b) noexcept {
    return no_value(b.account_bound)&&no_value(b.character_bound)&&no_value(b.acquire_policy)&&
        no_value(b.use_policy)&&b.owner_state==GWL_OWNER_UNKNOWN&&!b.reserved&&empty_name(b.bound_character);
}
inline bool item_binding(const GWL_ItemBinding& b) noexcept {
    if(!flag(b.account_bound)||!flag(b.character_bound)||!value(b.acquire_policy)||!value(b.use_policy)||
       b.acquire_policy.value>GWL_BIND_POLICY_CHARACTER||b.use_policy.value>GWL_BIND_POLICY_CHARACTER||
       b.reserved||b.owner_state>GWL_OWNER_INAPPLICABLE)return false;
    if(b.owner_state==GWL_OWNER_KNOWN)
        return b.character_bound.state==GWL_VALUE_KNOWN&&b.character_bound.value==1&&name(b.bound_character);
    if(!empty_name(b.bound_character))return false;
    if(b.character_bound.state==GWL_VALUE_KNOWN&&b.character_bound.value==0)
        return b.owner_state==GWL_OWNER_INAPPLICABLE;
    return b.owner_state==GWL_OWNER_UNKNOWN;
}
inline bool binding_for_item(uint32_t state,const GWL_U32& id,const GWL_ItemBinding& b) noexcept {
    return state==GWL_SLOT_OCCUPIED&&id.state==GWL_VALUE_KNOWN&&id.value?
        item_binding(b):unknown_binding(b);
}
inline bool unknown_sockets(const GWL_EquipmentSockets& s) noexcept {
    const auto unknown=[](uint32_t a){return a==GWL_APPLICABILITY_UNKNOWN;};
    return !s.reserved&&all(s.upgrades,unknown)&&all(s.infusions,unknown);
}
inline bool socket_applicability(uint32_t a,const GWL_U32& id) noexcept {
    return a<=GWL_INAPPLICABLE&&(a!=GWL_INAPPLICABLE||!id.value);
}
inline bool row(const GWL_ExtendedEquipmentRow& r) noexcept {
    const auto& e=r.appearance.equipment;
    if(!row(r.appearance)||!binding_for_item(e.state,e.item_id,r.binding)||r.sockets.reserved)return false;
    if(e.state!=GWL_SLOT_OCCUPIED||e.item_id.state!=GWL_VALUE_KNOWN||!e.item_id.value)
        return unknown_sockets(r.sockets);
    for(std::size_t i=0;i<2;++i)if(!socket_applicability(r.sockets.upgrades[i],e.upgrades[i]))return false;
    for(std::size_t i=0;i<3;++i)if(!socket_applicability(r.sockets.infusions[i],e.infusions[i]))return false;
    return true;
}
inline bool extended_equipment_fields(const GWL_ExtendedEquipmentRow& r,uint64_t capabilities) noexcept {
    return row(r)&&((capabilities&GWL_CAP_EQUIPMENT_BINDING)||unknown_binding(r.binding))&&
        ((capabilities&GWL_CAP_EQUIPMENT_SOCKETS)||unknown_sockets(r.sockets));
}
inline bool row(const GWL_BoundItemRow& r) noexcept {
    return row(r.item)&&binding_for_item(r.item.state,r.item.item_id,r.binding);
}
inline bool scoped_extended_equipment(GWL_ConfigurationScope scope,const GWL_ExtendedEquipmentRow* rows,uint32_t count,uint64_t capabilities) noexcept {
    if(!rows||!count||count>GWL_MAX_EQUIPMENT_ROWS)return false;
    for(uint32_t i=0;i<count;++i)if(!extended_equipment_fields(rows[i],capabilities))return false;
    return scoped_equipment_impl(scope,rows,count,[](const auto& r)->const GWL_EquipmentRow&{return r.appearance.equipment;});
}
inline bool row(const GWL_EquipmentInstanceRow& r) noexcept {
    const auto& base=r.equipment.appearance.equipment;
    const auto g=r.instance_group;
    return row(r.equipment)&&
        ((g.state==GWL_VALUE_UNKNOWN&&!g.value)||
         (g.state==GWL_VALUE_KNOWN&&g.value&&g.value<=GWL_MAX_EQUIPMENT_ROWS&&
          base.state==GWL_SLOT_OCCUPIED&&base.item_id.state==GWL_VALUE_KNOWN&&base.item_id.value));
}
inline bool scoped_equipment_instances(GWL_ConfigurationScope scope,const GWL_EquipmentInstanceRow* rows,uint32_t count,uint64_t capabilities) noexcept {
    if(!rows||!count||count>GWL_MAX_EQUIPMENT_ROWS)return false;
    for(uint32_t i=0;i<count;++i){
        const auto& r=rows[i];const auto& base=r.equipment.appearance.equipment;
        if(!extended_equipment_fields(r.equipment,capabilities))return false;
        const auto g=r.instance_group;
        if(g.state==GWL_VALUE_UNKNOWN){if(g.value)return false;continue;}
        if(!(capabilities&GWL_CAP_EQUIPMENT_INSTANCES)||g.state!=GWL_VALUE_KNOWN||
           !g.value||g.value>count||base.state!=GWL_SLOT_OCCUPIED||
           base.item_id.state!=GWL_VALUE_KNOWN||!base.item_id.value)return false;
        for(uint32_t j=0;j<i;++j)if(rows[j].instance_group.state==GWL_VALUE_KNOWN&&
           rows[j].instance_group.value==g.value&&
           rows[j].equipment.appearance.equipment.item_id.value!=base.item_id.value)return false;
    }
    return scoped_equipment_impl(scope,rows,count,[](const auto& r)->const GWL_EquipmentRow&{return r.equipment.appearance.equipment;});
}
inline bool extended_pet_row(const GWL_PetRow& r) noexcept {
    if(!row(r))return false;
    if(r.kind==GWL_PET_ROSTER)return r.position==0&&r.pet_id.state==GWL_VALUE_KNOWN&&r.pet_id.value>0;
    return r.position<4&&no_value(r.unlocked);
}
inline bool extended_pets(const GWL_PetRow* rows,uint32_t count) noexcept {
    if(count>GWL_MAX_PETS||(!rows&&count))return false;
    for(uint32_t i=0;i<count;++i){
        const auto& r=rows[i];
        if(!extended_pet_row(r))return false;
        for(uint32_t j=0;j<i;++j){
            const auto& prev=rows[j];
            if(r.kind==prev.kind&&(r.kind==GWL_PET_ROSTER?r.pet_id.value==prev.pet_id.value:r.position==prev.position))return false;
        }
    }
    return true;
}
inline bool row(const GWL_RosterRow& r) noexcept {return r.selection_id&&name(r.character);}
inline bool row(const GWL_LocationRow& r) noexcept {
    return name(r.character)&&((r.state==GWL_LOCATION_KNOWN&&r.map_id>0)||
        ((r.state==GWL_LOCATION_UNKNOWN||r.state==GWL_LOCATION_INVALID)&&!r.map_id));
}
// A known inactive map is admitted only in a roster whose active map
// independently corroborates the host context. Names are unique.
inline bool location_reply(const GWL_Context& expected,const GWL_LocationRow* rows,uint32_t count) noexcept {
    if(!context(expected)||!rows||!count||count>GWL_MAX_ROSTER)return false;
    const GWL_LocationRow* active=nullptr;
    bool anyKnown=false;
    for(uint32_t i=0;i<count;++i){
        if(!row(rows[i]))return false;
        for(uint32_t j=0;j<i;++j)
            if(!std::strcmp(rows[i].character,rows[j].character))return false;
        if(!std::strcmp(rows[i].character,expected.character))active=&rows[i];
        anyKnown|=rows[i].state==GWL_LOCATION_KNOWN;
    }
    return active&&(!anyKnown||(active->state==GWL_LOCATION_KNOWN&&active->map_id==expected.map_id));
}
// Only validates the wire shape. Fresh roster membership, explicit host
// confirmation and actual action preflight must still be enforced separately.
inline bool load_request(const GWL_LoadRequest& r) noexcept {
    return request(r.request)&&r.roster_request_id&&r.selection_id&&name(r.target)&&
        std::memcmp(r.target,r.request.context.character,sizeof(r.target))!=0;
}
inline bool receipt(const GWL_LoadRequest& issued,const GWL_LoadReceipt& received) noexcept {
    return received.size==sizeof(received)&&!received.reserved&&received.request_id==issued.request.request_id;
}
}
