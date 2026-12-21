#pragma once
// Consume the exact reviewed public ABI; no private implementation is copied.
// Negotiation is permitted only after controlled Windows mapping and within
// the module-admission lease. Compatibility is not executable authenticity.
#include "../include/gw2live.h"
#include "../include/gw2live_validation.hpp"
#include "LiveReleasePolicy.h"
#include <cstddef>
#include <cstring>
#include <iterator>
#include <type_traits>
#include <algorithm>
#include <tuple>
#include <utility>
#include <vector>
#include <variant>

namespace AlterEgo::Live {
static_assert(sizeof(void*)==8,"GW2Live ABI is Windows x64");
static_assert(std::is_standard_layout_v<GWL_Info>&&std::is_standard_layout_v<GWL_Api>);
static_assert(sizeof(GWL_Info)==72&&sizeof(GWL_Api)==112);
static_assert(offsetof(GWL_Api,info)==16&&offsetof(GWL_Api,initialize)==88&&
              offsetof(GWL_Api,echo)==96&&offsetof(GWL_Api,shutdown)==104);
static_assert(offsetof(GWL_Info,capabilities)==16&&offsetof(GWL_Info,commit)==24&&
              offsetof(GWL_Info,reserved)==65);

static_assert(sizeof(GWL_ApiV1_2)==224&&sizeof(GWL_ApiV1_3)==232&&
              offsetof(GWL_ApiV1_3,read_scoped_appearance)==224);
static_assert(sizeof(GWL_ApiV1_4)==240&&offsetof(GWL_ApiV1_4,read_locations)==232);
static_assert(sizeof(GWL_ApiV1_5)==288&&offsetof(GWL_ApiV1_5,read_extended_build)==240);
static_assert(sizeof(GWL_ApiV1_6)==296&&offsetof(GWL_ApiV1_6,read_independent_vault)==288);
static_assert(sizeof(GWL_ApiV1_9)==320&&offsetof(GWL_ApiV1_9,read_armory)==312);
static_assert(sizeof(GWL_ApiV1_8)==312&&offsetof(GWL_ApiV1_8,read_achievements)==304);
static_assert(sizeof(GWL_ApiV1_7)==304&&offsetof(GWL_ApiV1_7,read_equipment_instances)==296);
static_assert(sizeof(GWL_EquipmentRow)==88&&sizeof(GWL_EquipmentAppearanceRow)==152&&
              offsetof(GWL_EquipmentAppearanceRow,dyes)==88);
inline void ValidateInterfacePrefix(const GWL_Api& api,
                                    std::uint32_t size,std::uint32_t minor,std::uint64_t capabilities){
    Require(api.size==size&&api.abi_major==GWL_ABI_MAJOR&&
        api.abi_minor==minor&&api.reserved==0,"interface_abi");
    Require(api.info.size==sizeof(GWL_Info)&&api.info.capabilities==capabilities&&
        std::all_of(std::begin(api.info.reserved),std::end(api.info.reserved),
                    [](std::uint8_t value){return value==0;}),"interface_info");
    Require(api.info.commit[40]=='\0'&&LowerHex(std::string_view(api.info.commit,40),40),"interface_identity");
    Require(api.initialize&&api.echo&&api.shutdown,"interface_functions");
}
// Both installation sources negotiate the exported interface. Probe the highest
// supported minor first, then older reviewed revisions ONLY on explicit ABI
// incompatibility. A malformed success or any other failure is terminal.
inline GWL_ApiV1_9 NegotiateArmoryInterface(GWL_Discover discover,std::uint32_t maxMinor=GWL_ABI_ARMORY_MINOR){
    Require(maxMinor<=GWL_ABI_ARMORY_MINOR,"interface_abi");
    Require(discover!=nullptr,"interface_export");
    for(std::uint32_t minor=maxMinor;;--minor){
        GWL_ApiV1_9 full{};
        auto& achievements=full.achievements;
        auto& api=achievements.instances;
        std::memset(&full,0,sizeof(full));
        auto& extended=api.vault.extended;
        auto& location=extended.location;
        auto& appearance=location.appearance;
        auto& scoped=appearance.scoped;
        auto& observation=scoped.observation;
        auto& base=observation.base;
        const std::uint32_t size=minor==GWL_ABI_ARMORY_MINOR?sizeof(full):
            minor==GWL_ABI_ACHIEVEMENTS_MINOR?sizeof(achievements):
            minor==GWL_ABI_EQUIPMENT_INSTANCES_MINOR?sizeof(api):
            minor==GWL_ABI_INDEPENDENT_VAULT_MINOR?sizeof(api.vault):
            minor==GWL_ABI_EXTENDED_MINOR?sizeof(extended):
            minor==GWL_ABI_LOCATION_MINOR?sizeof(location):
            minor==GWL_ABI_APPEARANCE_MINOR?sizeof(appearance):
            minor==GWL_ABI_SCOPED_MINOR?sizeof(scoped):
            minor==GWL_ABI_OBSERVATION_MINOR?sizeof(observation):sizeof(base);
        const auto status=discover(GWL_ABI_MAJOR,minor,size,&base);
        if(status==GWL_INCOMPATIBLE_ABI){
            Require(minor!=GWL_ABI_MINOR,"interface_discovery");
            continue;
        }
        Require(status==GWL_OK,"interface_discovery");
        const auto mask=base.info.capabilities;
        ValidateInterfacePrefix(base,size,minor,mask);
        bool valid=false;
        switch(minor){
        case GWL_ABI_ARMORY_MINOR:
            valid=(mask&~(GWL_CAP_EXTENDED_FIELDS|GWL_CAP_INDEPENDENT_VAULT|GWL_CAP_EQUIPMENT_INSTANCES|GWL_CAP_ACHIEVEMENTS|GWL_CAP_LEGENDARY_ARMORY))==LocationMask&&
                gwl_contract::capabilities(full,mask);break;
        case GWL_ABI_ACHIEVEMENTS_MINOR:
            valid=(mask&~(GWL_CAP_EXTENDED_FIELDS|GWL_CAP_INDEPENDENT_VAULT|GWL_CAP_EQUIPMENT_INSTANCES|GWL_CAP_ACHIEVEMENTS))==LocationMask&&
                gwl_contract::capabilities(achievements,mask);break;
        case GWL_ABI_EQUIPMENT_INSTANCES_MINOR:
            valid=(mask&~(GWL_CAP_EXTENDED_FIELDS|GWL_CAP_INDEPENDENT_VAULT|GWL_CAP_EQUIPMENT_INSTANCES))==LocationMask&&
                gwl_contract::capabilities(api,mask);break;
        case GWL_ABI_INDEPENDENT_VAULT_MINOR:
            valid=(mask&~(GWL_CAP_EXTENDED_FIELDS|GWL_CAP_INDEPENDENT_VAULT))==LocationMask&&
                gwl_contract::capabilities(api.vault,mask);break;
        case GWL_ABI_EXTENDED_MINOR:
            valid=(mask&~GWL_CAP_EXTENDED_FIELDS)==LocationMask&&
                gwl_contract::capabilities(extended,mask);break;
        case GWL_ABI_LOCATION_MINOR:
            valid=mask==LocationMask&&gwl_contract::capabilities(location,mask);break;
        case GWL_ABI_APPEARANCE_MINOR:
            valid=mask==AppearanceMask&&gwl_contract::capabilities(appearance,mask);break;
        case GWL_ABI_SCOPED_MINOR:
            valid=ScopedAdmittedMask(mask)&&gwl_contract::capabilities(scoped,mask);break;
        case GWL_ABI_OBSERVATION_MINOR:
            valid=mask==TypedAdmittedMask&&gwl_contract::capabilities(observation,mask);break;
        case GWL_ABI_MINOR:
            valid=mask==GWL_CAP_BENIGN_ECHO;break;
        }
        Require(valid,"interface_capabilities");
        // Reject a provider that populated bytes outside the negotiated extent.
        const auto* raw=reinterpret_cast<const unsigned char*>(&full);
        Require(std::all_of(raw+size,raw+sizeof(full),[](unsigned char c){return c==0;}),"interface_extent");
        return full;
    }
}
inline GWL_ApiV1_8 NegotiateAchievementInterface(GWL_Discover discover,std::uint32_t maxMinor=GWL_ABI_ACHIEVEMENTS_MINOR){
    Require(maxMinor<=GWL_ABI_ACHIEVEMENTS_MINOR,"interface_abi");
    return NegotiateArmoryInterface(discover,maxMinor).achievements;
}
inline GWL_ApiV1_7 NegotiateEquipmentInterface(GWL_Discover discover,std::uint32_t maxMinor=GWL_ABI_EQUIPMENT_INSTANCES_MINOR){
    Require(maxMinor<=GWL_ABI_EQUIPMENT_INSTANCES_MINOR,"interface_abi");
    return NegotiateAchievementInterface(discover,maxMinor).instances;
}
inline GWL_ApiV1_6 NegotiateHostInterface(GWL_Discover discover,std::uint32_t maxMinor=GWL_ABI_INDEPENDENT_VAULT_MINOR){
    Require(maxMinor<=GWL_ABI_INDEPENDENT_VAULT_MINOR,"interface_abi");
    return NegotiateEquipmentInterface(discover,maxMinor).vault;
}
// Explicit compatibility probe for historical prefix-only qualification.
inline GWL_ApiV1_4 NegotiateCompatibleInterface(GWL_Discover discover,std::uint32_t maxMinor=GWL_ABI_LOCATION_MINOR){
    Require(maxMinor<=GWL_ABI_LOCATION_MINOR,"interface_abi");
    return NegotiateHostInterface(discover,maxMinor).extended.location;
}
// A wire-accepted response is not proof of domain completeness. The owning
// broker must independently qualify public IDs, field coverage and identity
// at publication. No provider-owned storage escapes this call.
enum class ReadDisposition { Unavailable, ProviderStatus, ContextChanged, InvalidPayload, Accepted };
template<class Row> struct Observation {
    ReadDisposition disposition=ReadDisposition::Unavailable;
    GWL_Status status=GWL_UNAVAILABLE;
    GWL_Result result{};
    std::vector<Row> rows;
    bool malformedReply=false; // provider returned success with invalid wire data
    uint64_t extensionCapabilities=0; // operation selected, not evidence of field coverage
};
using VaultReadRow=std::variant<GWL_VaultRow,GWL_VaultObservation>;

// Preserve the staged receipt, context, status and extension selection during
// compatibility projection. Zero-initialized extension children are UNKNOWN.
template<class To,class From,class Project>
Observation<To> ProjectObservation(Observation<From> source,Project project){
    Observation<To> out{source.disposition,source.status,source.result,{},source.malformedReply,source.extensionCapabilities};
    out.rows.reserve(source.rows.size());
    for(const auto& row:source.rows)out.rows.push_back(project(row));
    return out;
}
template<class Row> bool CompleteEmpty(const Observation<Row>& observation){
    return observation.disposition==ReadDisposition::Accepted&&observation.status==GWL_OK&&observation.rows.empty();
}
inline std::optional<uint32_t> ObservedValue(const GWL_U32& value){
    if(!gwl_contract::value(value)||value.state!=GWL_VALUE_KNOWN)return {};
    return value.value;
}
inline std::optional<uint64_t> ObservedValue(const GWL_U64& value){
    if(!gwl_contract::value(value)||value.state!=GWL_VALUE_KNOWN)return {};
    return value.value;
}
inline std::optional<bool> ObservedFlag(const GWL_U32& value){
    if(!gwl_contract::flag(value)||value.state!=GWL_VALUE_KNOWN)return {};
    return value.value!=0;
}
// One representation for equipment, bag and storage instance binding.
// Policy and current predicates are independent; do not infer an owner.
struct BindingEvidence {
    std::optional<bool> accountBound,characterBound;
    std::optional<uint32_t> acquirePolicy,usePolicy;
    uint32_t ownerState=GWL_OWNER_UNKNOWN;
    std::optional<std::string> owner;
};
inline std::optional<BindingEvidence> DecodeBinding(const GWL_ItemBinding& wire){
    if(!gwl_contract::item_binding(wire))return {};
    BindingEvidence out{ObservedFlag(wire.account_bound),ObservedFlag(wire.character_bound),
        ObservedValue(wire.acquire_policy),ObservedValue(wire.use_policy),wire.owner_state,{}};
    if(wire.owner_state==GWL_OWNER_KNOWN)out.owner=wire.bound_character;
    return out;
}
enum class SocketEvidence { Unknown, Inapplicable, Unused, Installed };
inline SocketEvidence InterpretSocket(uint32_t applicability,const GWL_U32& component){
    if(!gwl_contract::value(component)||!gwl_contract::socket_applicability(applicability,component))return SocketEvidence::Unknown;
    const auto id=ObservedValue(component);
    if(id&&*id)return SocketEvidence::Installed;
    if(applicability==GWL_INAPPLICABLE)return SocketEvidence::Inapplicable;
    if(applicability==GWL_APPLICABLE&&id)return SocketEvidence::Unused;
    return SocketEvidence::Unknown;
}
inline bool CurrentCompleteVaultMembership(const GWL_VaultObservation& summary,uint64_t nowUnixMs){
    return !summary.objective_id&&summary.membership==GWL_VAULT_MEMBERSHIP_COMPLETE&&
        gwl_contract::row(summary)&&gwl_contract::vault_current_period(summary.period_end_unix_ms,nowUnixMs);
}
// A busy or temporarily unavailable read supplies no replacement evidence.
// A malformed payload, changed context or incompatible layout is not a deferral.
// The owner must retain the original receipt time and all other admission fences.
template<class Row> bool CaptureDeferred(const Observation<Row>& observation){
    return !observation.malformedReply&&observation.status==GWL_BUSY&&
        (observation.disposition==ReadDisposition::Unavailable||observation.disposition==ReadDisposition::ProviderStatus);
}
template<class Row> bool ConfigurationReadDeferred(const Observation<Row>& observation){
    return !observation.malformedReply&&
        (observation.disposition==ReadDisposition::Unavailable||observation.disposition==ReadDisposition::ProviderStatus)&&
        (observation.status==GWL_BUSY||observation.status==GWL_UNAVAILABLE);
}
namespace Detail {
inline bool ValidRows(const std::vector<GWL_RosterRow>& rows){
    for(auto it=rows.begin();it!=rows.end();++it){
        if(!gwl_contract::row(*it))return false;
        for(auto prior=rows.begin();prior!=it;++prior){
            if(prior->selection_id==it->selection_id||
               std::strcmp(prior->character,it->character)==0)return false;
        }
    }
    return true;
}
inline bool ValidRows(const std::vector<GWL_LocationRow>& rows){
    for(auto it=rows.begin();it!=rows.end();++it){
        if(!gwl_contract::row(*it))return false;
        for(auto prior=rows.begin();prior!=it;++prior)
            if(std::strcmp(prior->character,it->character)==0)return false;
    }
    return true;
}
inline auto RowKey(const GWL_BuildRow& r){return std::make_tuple(r.index,0u,0u);}
inline auto RowKey(const GWL_ExtendedBuildRow& r){return RowKey(r.build);}
inline auto RowKey(const GWL_EquipmentRow& r){return std::make_tuple(r.template_index,r.slot,0u);}
inline auto RowKey(const GWL_EquipmentAppearanceRow& r){return RowKey(r.equipment);}
inline auto RowKey(const GWL_ExtendedEquipmentRow& r){return RowKey(r.appearance);}
inline auto RowKey(const GWL_EquipmentInstanceRow& r){return RowKey(r.equipment);}
inline auto RowKey(const GWL_ItemRow& r){return std::make_tuple(r.kind,r.container,r.position);}
inline auto RowKey(const GWL_BoundItemRow& r){return RowKey(r.item);}
inline auto RowKey(const GWL_ArmoryRow& r){return std::make_tuple(r.item_id,0u,0u);}
inline auto RowKey(const GWL_MaterialRow& r){return std::make_tuple(r.item_id,0u,0u);}
inline auto RowKey(const GWL_CollectionRow& r){return std::make_tuple(r.collection_id,r.position,0u);}
inline auto RowKey(const GWL_WalletRow& r){return std::make_tuple(r.currency_id,0u,0u);}
inline auto RowKey(const GWL_VaultRow& r){return std::make_tuple(r.group,r.objective_id,0u);}
inline auto RowKey(const GWL_VaultObservation& r){return std::make_tuple(r.group,r.objective_id,0u);}
inline auto RowKey(const GWL_PetRow& r){return std::make_tuple(r.kind,r.position,0u);}
template<class Row> bool ValidRows(const std::vector<Row>& rows){
    std::vector<std::tuple<uint32_t,uint32_t,uint32_t>> keys;
    keys.reserve(rows.size());
    for(const auto& row:rows){
        if(!gwl_contract::row(row))return false;
        keys.push_back(RowKey(row));
    }
    std::sort(keys.begin(),keys.end());
    return std::adjacent_find(keys.begin(),keys.end())==keys.end();
}
// Called with a live module lease. Current must supply a synchronized copy
// of the existing gameplay context; it must not perform lifecycle actions.
// It is sampled before and after the provider call. A final owner-side
// publication fence is still mandatory, as context can change after return.
template<class Row,uint32_t Maximum,class Reader,class Current,class Validate>
Observation<Row> InvokeReadStaged(Reader&& reader,uint32_t token,GWL_Request issued,uint32_t capacity,
    Current&& current,Validate&& validate,bool extendedPets=false){
    if(!token)return {};
    if(!gwl_contract::request(issued)||!capacity||capacity>Maximum)
        return {ReadDisposition::InvalidPayload,GWL_INVALID_ARGUMENT,{},{}};
    const auto before=current();
    if(!before||!gwl_contract::same_context(issued.context,*before))
        return {ReadDisposition::ContextChanged,GWL_CONTEXT_CHANGED,{},{}};
    std::vector<Row> staged(capacity);
    GWL_Result received{};
    const auto status=reader(token,&issued,&received,staged.data(),capacity);
    const auto after=current();
    if(!after||!gwl_contract::same_context(issued.context,*after))
        return {ReadDisposition::ContextChanged,GWL_CONTEXT_CHANGED,{},{}};
    if(!gwl_contract::successful_read(status))
        return {ReadDisposition::ProviderStatus,status,{},{}};
    if(!gwl_contract::result(status,issued,*after,received,capacity,Maximum))
        return {ReadDisposition::InvalidPayload,GWL_INVALID_ARGUMENT,{},{},true};
    staged.resize(received.count);
    bool rowsValid=false;
    if constexpr(std::is_same_v<Row,GWL_PetRow>){
        rowsValid=extendedPets?gwl_contract::extended_pets(staged.data(),static_cast<uint32_t>(staged.size())):ValidRows(staged);
    }else rowsValid=ValidRows(staged);
    if(!rowsValid||!validate(staged))
        return {ReadDisposition::InvalidPayload,GWL_INVALID_ARGUMENT,{},{},true};
    return {ReadDisposition::Accepted,status,received,std::move(staged)};
}
template<class Row,uint32_t Maximum,class Current>
Observation<Row> InvokeRead(GWL_Status (GWL_CALL *reader)(uint32_t,const GWL_Request*,GWL_Result*,Row*,uint32_t),
    uint32_t token,GWL_Request issued,uint32_t capacity,Current&& current){
    if(!reader)return {};
    return InvokeReadStaged<Row,Maximum>(reader,token,issued,capacity,std::forward<Current>(current),
        [](const auto&){return true;});
}
template<class Current>
Observation<GWL_ArmoryRow> InvokeArmoryRead(GWL_ReadArmory reader,uint32_t token,GWL_Request issued,uint32_t capacity,Current&& current){
    auto result=InvokeRead<GWL_ArmoryRow,GWL_MAX_ARMORY_ROWS>(reader,token,issued,capacity,std::forward<Current>(current));
    if(result.disposition==ReadDisposition::Accepted&&!gwl_contract::armory_rows(result.status,result.rows.data(),static_cast<uint32_t>(result.rows.size())))
        return {ReadDisposition::InvalidPayload,GWL_INVALID_ARGUMENT,{},{},true};
    return result;
}
template<class Current>
Observation<GWL_LocationRow> InvokeLocationRead(GWL_ReadLocations reader,uint32_t token,GWL_Request issued,uint32_t capacity,Current&& current){
    if(!reader)return {};
    auto result=InvokeReadStaged<GWL_LocationRow,GWL_MAX_ROSTER>(reader,token,issued,capacity,std::forward<Current>(current),
        [&issued](const auto& rows){return gwl_contract::location_reply(issued.context,rows.data(),static_cast<uint32_t>(rows.size()));});
    if(result.disposition==ReadDisposition::Accepted&&result.status!=GWL_PARTIAL)
        return {ReadDisposition::InvalidPayload,GWL_INVALID_ARGUMENT,{},{},true};
    return result;
}
template<class Current>
Observation<GWL_AchievementPage> InvokeAchievementRead(GWL_ReadAchievements reader,uint32_t token,
    GWL_Request issued,const GWL_AchievementQuery& query,Current&& current){
    if(!reader||!token)return {};
    if(!gwl_contract::request(issued)||!gwl_contract::achievement_query(query))
        return {ReadDisposition::InvalidPayload,GWL_INVALID_ARGUMENT,{},{}};
    const auto before=current();
    if(!before||!gwl_contract::same_context(issued.context,*before))
        return {ReadDisposition::ContextChanged,GWL_CONTEXT_CHANGED,{},{}};
    std::vector<GWL_AchievementPage> pages(1);
    GWL_Result received{};
    const auto status=reader(token,&issued,&query,&received,pages.data(),sizeof(GWL_AchievementPage));
    const auto after=current();
    if(!after||!gwl_contract::same_context(issued.context,*after))
        return {ReadDisposition::ContextChanged,GWL_CONTEXT_CHANGED,{},{}};
    if(!gwl_contract::successful_read(status))return {ReadDisposition::ProviderStatus,status,{},{}};
    if(!gwl_contract::result(status,issued,*after,received,1,1)||received.count!=1||
       !gwl_contract::achievement_reply(query,pages.front(),status))
        return {ReadDisposition::InvalidPayload,GWL_INVALID_ARGUMENT,{},{},true};
    return {ReadDisposition::Accepted,status,received,std::move(pages)};
}
template<class Current>
Observation<GWL_VaultRow> InvokeVaultRead(GWL_ReadVault reader,uint32_t token,GWL_Request issued,
    const std::vector<GWL_VaultExpected>& expected,uint32_t capacity,Current&& current){
    if(!reader||!token)return {};
    if(expected.empty()||expected.size()>GWL_MAX_OBJECTIVES||
       !gwl_contract::vault_expected(expected.data(),static_cast<uint32_t>(expected.size())))
        return {ReadDisposition::InvalidPayload,GWL_INVALID_ARGUMENT,{},{}};
    return InvokeReadStaged<GWL_VaultRow,GWL_MAX_OBJECTIVES>(
        [reader,&expected](uint32_t session,const GWL_Request* q,GWL_Result* out,GWL_VaultRow* rows,uint32_t cap){
            return reader(session,q,expected.data(),static_cast<uint32_t>(expected.size()),out,rows,cap);
        },token,issued,capacity,std::forward<Current>(current),[&expected](const std::vector<GWL_VaultRow>& rows){
            return gwl_contract::vault_reply(expected.data(),static_cast<uint32_t>(expected.size()),
                rows.data(),static_cast<uint32_t>(rows.size()));
        });
}
// The caller holds one module lease for both operations. The selected
// identity exists only for this explicit action and never enters a cache.
template<class Current>
GWL_Status InvokeManualLoad(const GWL_ApiV1_1& api,uint32_t token,const GWL_Request& roster,
    const GWL_Request& action,std::string_view target,Current&& current){
    if(!token||!(api.base.info.capabilities&GWL_CAP_FAST_LOAD)||
       !api.read_load_roster||!api.fast_load)return GWL_UNAVAILABLE;
    if(!gwl_contract::request(roster)||!gwl_contract::request(action)||
       action.request_id<=roster.request_id||!gwl_contract::same_context(roster.context,action.context)||
       target.empty()||target.size()>=GWL_NAME_BYTES||target.find('\0')!=std::string_view::npos||
       target==action.context.character)return GWL_INVALID_ARGUMENT;
    const auto observed=InvokeRead<GWL_RosterRow,GWL_MAX_ROSTER>(
        api.read_load_roster,token,roster,GWL_MAX_ROSTER,current);
    if(observed.disposition!=ReadDisposition::Accepted||observed.status!=GWL_OK){
        if(observed.disposition==ReadDisposition::ContextChanged)return GWL_CONTEXT_CHANGED;
        if(observed.disposition==ReadDisposition::ProviderStatus&&
           (observed.status==GWL_INCOMPATIBLE_LAYOUT||observed.status==GWL_INCOMPATIBLE_SHARED_LAYOUT||observed.status==GWL_BUSY||
            observed.status==GWL_CONTEXT_CHANGED||observed.status==GWL_INELIGIBLE))return observed.status;
        return GWL_UNAVAILABLE;
    }
    GWL_LoadRequest issued{};
    issued.request=action;
    issued.roster_request_id=roster.request_id;
    bool activeFound=false;
    for(const auto& row:observed.rows){
        if(std::strcmp(row.character,action.context.character)==0)activeFound=true;
        if(target==row.character){
            issued.selection_id=row.selection_id;
            std::memcpy(issued.target,row.character,sizeof(issued.target));
        }
    }
    if(!activeFound||!gwl_contract::load_request(issued))return GWL_INELIGIBLE;
    const auto before=current();
    if(!before||!gwl_contract::same_context(action.context,*before))return GWL_CONTEXT_CHANGED;
    GWL_LoadReceipt receipt{};
    const auto status=api.fast_load(token,&issued,&receipt);
    // A malformed acknowledgment cannot establish whether the action ran.
    // Never resubmit it, even when the provider reports a transient error.
    if(status==GWL_OK)return gwl_contract::receipt(issued,receipt)?GWL_OK:GWL_NOT_CONFIRMED;
    if(status==GWL_PARTIAL||status>GWL_INCOMPATIBLE_SHARED_LAYOUT)return GWL_NOT_CONFIRMED;
    return status;
}
// Only a separately negotiated scoped pointer may serve scoped demand.
// Missing scope support is unavailable; never emulate ACTIVE by requesting ALL.
template<class Row,uint32_t Maximum,class Current>
Observation<Row> InvokeScopedRead(GWL_Status (GWL_CALL *reader)(uint32_t,const GWL_Request*,GWL_ConfigurationScope,GWL_Result*,Row*,uint32_t),
    uint32_t token,GWL_Request issued,GWL_ConfigurationScope scope,uint32_t capacity,Current&& current){
    static_assert(std::is_same_v<Row,GWL_BuildRow>||std::is_same_v<Row,GWL_EquipmentRow>||
        std::is_same_v<Row,GWL_EquipmentAppearanceRow>);
    if(!reader||!token)return {};
    if(!gwl_contract::configuration_scope(scope))
        return {ReadDisposition::InvalidPayload,GWL_INVALID_ARGUMENT,{},{}};
    return InvokeReadStaged<Row,Maximum>(
        [reader,scope](uint32_t session,const GWL_Request* q,GWL_Result* out,Row* rows,uint32_t cap){
            return reader(session,q,scope,out,rows,cap);
        },token,issued,capacity,std::forward<Current>(current),
        [scope](const std::vector<Row>& rows){
            const auto count=static_cast<uint32_t>(rows.size());
            if constexpr(std::is_same_v<Row,GWL_BuildRow>)
                return gwl_contract::scoped_build(scope,rows.data(),count);
            else if constexpr(std::is_same_v<Row,GWL_EquipmentRow>)
                return gwl_contract::scoped_equipment(scope,rows.data(),count);
            else return gwl_contract::scoped_appearance(scope,rows.data(),count);
        });
}
// Selection occurs once, under the existing module lease. An advertised
// extension failure is not a reason to invoke the legacy reader too.
inline uint64_t Advertised(const GWL_ApiV1_6& api){
    return api.extended.location.appearance.scoped.observation.base.info.capabilities;
}
template<class Row> Observation<Row> MarkExtension(Observation<Row> result,uint64_t bits){
    result.extensionCapabilities=bits;return result;
}
template<class Row,uint32_t Maximum,class Reader,class Current,class Validate>
Observation<Row> InvokeExtendedScoped(Reader reader,uint32_t token,GWL_Request issued,
    GWL_ConfigurationScope scope,uint32_t capacity,Current&& current,uint64_t bits,Validate validate){
    if(!reader||!token)return {};
    if(!gwl_contract::configuration_scope(scope))
        return {ReadDisposition::InvalidPayload,GWL_INVALID_ARGUMENT,{},{},false,bits};
    return MarkExtension(InvokeReadStaged<Row,Maximum>(
        [reader,scope](uint32_t session,const GWL_Request* q,GWL_Result* out,Row* rows,uint32_t cap){
            return reader(session,q,scope,out,rows,cap);
        },token,issued,capacity,std::forward<Current>(current),
        [scope,bits,validate](const std::vector<Row>& rows){
            return validate(scope,rows.data(),static_cast<uint32_t>(rows.size()),bits);
        }),bits);
}
template<class Current>
Observation<GWL_ExtendedBuildRow> ReadBuildSelected(const GWL_ApiV1_6& api,uint32_t token,
    GWL_Request issued,GWL_ConfigurationScope scope,uint32_t capacity,Current&& current){
    const auto bits=Advertised(api)&GWL_CAP_EXTENDED_BUILD;
    if(bits)return InvokeExtendedScoped<GWL_ExtendedBuildRow,GWL_MAX_TEMPLATES>(
        api.extended.read_extended_build,token,issued,scope,capacity,std::forward<Current>(current),
        bits,gwl_contract::scoped_extended_build);
    return ProjectObservation<GWL_ExtendedBuildRow>(
        InvokeScopedRead<GWL_BuildRow,GWL_MAX_TEMPLATES>(api.extended.location.appearance.scoped.read_scoped_build,
            token,issued,scope,capacity,std::forward<Current>(current)),
        [](const auto& row){return GWL_ExtendedBuildRow{row,{},{},{},{}};});
}
template<class Current>
Observation<GWL_ExtendedEquipmentRow> ReadEquipmentSelected(const GWL_ApiV1_6& api,uint32_t token,
    GWL_Request issued,GWL_ConfigurationScope scope,uint32_t capacity,Current&& current){
    const auto bits=Advertised(api)&(GWL_CAP_EQUIPMENT_BINDING|GWL_CAP_EQUIPMENT_SOCKETS);
    if(bits)return InvokeExtendedScoped<GWL_ExtendedEquipmentRow,GWL_MAX_EQUIPMENT_ROWS>(
        api.extended.read_extended_equipment,token,issued,scope,capacity,std::forward<Current>(current),
        bits,gwl_contract::scoped_extended_equipment);
    const auto& appearance=api.extended.location.appearance;
    if(appearance.read_scoped_appearance)
        return ProjectObservation<GWL_ExtendedEquipmentRow>(
            InvokeScopedRead<GWL_EquipmentAppearanceRow,GWL_MAX_EQUIPMENT_ROWS>(appearance.read_scoped_appearance,
                token,issued,scope,capacity,std::forward<Current>(current)),
            [](const auto& row){return GWL_ExtendedEquipmentRow{row,{},{}};});
    return ProjectObservation<GWL_ExtendedEquipmentRow>(
        InvokeScopedRead<GWL_EquipmentRow,GWL_MAX_EQUIPMENT_ROWS>(appearance.scoped.read_scoped_equipment,
            token,issued,scope,capacity,std::forward<Current>(current)),
        [](const auto& row){return GWL_ExtendedEquipmentRow{{row,{}},{},{}};});
}
template<class Current>
Observation<GWL_EquipmentInstanceRow> ReadEquipmentInstancesSelected(const GWL_ApiV1_7& api,uint32_t token,
    GWL_Request issued,GWL_ConfigurationScope scope,uint32_t capacity,Current&& current){
    const auto bits=Advertised(api.vault)&(GWL_CAP_EQUIPMENT_BINDING|GWL_CAP_EQUIPMENT_SOCKETS|GWL_CAP_EQUIPMENT_INSTANCES);
    if(bits&GWL_CAP_EQUIPMENT_INSTANCES)return InvokeExtendedScoped<GWL_EquipmentInstanceRow,GWL_MAX_EQUIPMENT_ROWS>(
        api.read_equipment_instances,token,issued,scope,capacity,std::forward<Current>(current),
        bits,gwl_contract::scoped_equipment_instances);
    return ProjectObservation<GWL_EquipmentInstanceRow>(
        ReadEquipmentSelected(api.vault,token,issued,scope,capacity,std::forward<Current>(current)),
        [](const auto& row){return GWL_EquipmentInstanceRow{row,{}};});
}
template<class Current>
Observation<GWL_BoundItemRow> ReadItemsSelected(const GWL_ApiV1_6& api,uint32_t token,
    uint64_t bindingBit,GWL_ReadBoundItems extended,GWL_ReadItems legacy,GWL_Request issued,
    uint32_t capacity,Current&& current){
    if(Advertised(api)&bindingBit)
        return MarkExtension(InvokeRead<GWL_BoundItemRow,GWL_MAX_ITEMS>(extended,token,issued,capacity,
            std::forward<Current>(current)),bindingBit);
    return ProjectObservation<GWL_BoundItemRow>(
        InvokeRead<GWL_ItemRow,GWL_MAX_ITEMS>(legacy,token,issued,capacity,std::forward<Current>(current)),
        [](const auto& row){return GWL_BoundItemRow{row,{}};});
}
template<class Current>
Observation<GWL_PetRow> ReadPetsSelected(const GWL_ApiV1_6& api,uint32_t token,
    GWL_Request issued,uint32_t capacity,Current&& current){
    if(Advertised(api)&GWL_CAP_RANGER_OWNERSHIP){
        const auto reader=api.extended.read_extended_pets;
        if(!reader)return {};
        return MarkExtension(InvokeReadStaged<GWL_PetRow,GWL_MAX_PETS>(reader,token,issued,capacity,
            std::forward<Current>(current),[](const auto&){return true;},true),GWL_CAP_RANGER_OWNERSHIP);
    }
    return InvokeRead<GWL_PetRow,GWL_MAX_PETS>(api.extended.location.appearance.scoped.observation.read_pets,
        token,issued,capacity,std::forward<Current>(current));
}
template<class Current>
Observation<VaultReadRow> ReadVaultSelected(const GWL_ApiV1_6& api,uint32_t token,
    GWL_Request issued,const std::vector<GWL_VaultExpected>& expected,Current&& current,uint32_t legacyCapacity=GWL_MAX_OBJECTIVES){
    if(Advertised(api)&GWL_CAP_INDEPENDENT_VAULT){
        const auto reader=api.read_independent_vault;
        if(!reader)return {};
        return ProjectObservation<VaultReadRow>(MarkExtension(
            InvokeReadStaged<GWL_VaultObservation,GWL_MAX_VAULT_OBSERVATIONS>(
                reader,token,issued,GWL_MAX_VAULT_OBSERVATIONS,std::forward<Current>(current),
                [](const auto& rows){return gwl_contract::vault_observations(rows.data(),static_cast<uint32_t>(rows.size()));}),
            GWL_CAP_INDEPENDENT_VAULT),[](const auto& row){return VaultReadRow{row};});
    }
    // A legacy request still needs independently qualified expected API keys.
    return ProjectObservation<VaultReadRow>(
        InvokeVaultRead(api.extended.location.appearance.scoped.observation.read_vault,token,
            issued,expected,legacyCapacity,std::forward<Current>(current)),
        [](const auto& row){return VaultReadRow{row};});
}
// Transitional projection for the existing API-keyed consumer. Independent
// membership remains available to its successor through ReadVaultSelected.
template<class Current>
Observation<GWL_VaultRow> ReadVaultCompatible(const GWL_ApiV1_6& api,uint32_t token,
    GWL_Request issued,const std::vector<GWL_VaultExpected>& expected,uint32_t capacity,Current&& current){
    if(!token||!(Advertised(api)&GWL_CAP_VAULT))return {};
    if(expected.empty()||expected.size()>GWL_MAX_OBJECTIVES||!capacity||capacity>GWL_MAX_OBJECTIVES||
       !gwl_contract::vault_expected(expected.data(),static_cast<uint32_t>(expected.size())))
        return {ReadDisposition::InvalidPayload,GWL_INVALID_ARGUMENT,{},{}};
    auto source=ReadVaultSelected(api,token,issued,expected,std::forward<Current>(current),capacity);
    Observation<GWL_VaultRow> out{source.disposition,source.status,source.result,{},source.malformedReply,source.extensionCapabilities};
    if(source.disposition!=ReadDisposition::Accepted)return out;
    if(!(source.extensionCapabilities&GWL_CAP_INDEPENDENT_VAULT))
        return ProjectObservation<GWL_VaultRow>(std::move(source),[](const auto& row){return std::get<GWL_VaultRow>(row);});
    std::vector<GWL_VaultRow> candidates;
    for(const auto& row:source.rows){
        const auto& v=std::get<GWL_VaultObservation>(row);
        if(v.objective_id)candidates.push_back({v.group,v.objective_id,v.required,v.progress,v.claimed,v.period_end_unix_ms});
    }
    for(const auto& row:candidates)
        if(gwl_contract::vault_admitted(row,expected.data(),static_cast<uint32_t>(expected.size()),
           candidates.data(),static_cast<uint32_t>(candidates.size())))out.rows.push_back(row);
    if(out.rows.size()>capacity)return {ReadDisposition::InvalidPayload,GWL_CAPACITY,{},{},false,source.extensionCapabilities};
    out.status=GWL_PARTIAL;out.result.count=static_cast<uint32_t>(out.rows.size());return out;
}
} // namespace Detail
} // namespace AlterEgo::Live
