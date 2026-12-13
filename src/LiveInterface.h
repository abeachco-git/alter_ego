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
// Separate the optional distribution provenance comparison from ABI admission.
// The provider's self-reported build identity is not a trust anchor.
inline void ValidateManifestIdentity(const GWL_Api& api,const Manifest& authenticated){
    Require(api.info.product_major==authenticated.version[0]&&
        api.info.product_minor==authenticated.version[1]&&
        api.info.product_patch==authenticated.version[2]&&
        LowerHex(authenticated.commit,40)&&
        std::memcmp(api.info.commit,authenticated.commit.data(),40)==0,"interface_identity");
}
inline void ValidateInterfacePrefix(const GWL_Api& api,const Manifest& authenticated,
                                    std::uint32_t size,std::uint32_t minor,std::uint64_t capabilities){
    ValidateInterfacePrefix(api,size,minor,capabilities);
    ValidateManifestIdentity(api,authenticated);
}
inline void ValidateInterface(const GWL_Api& api,const Manifest& authenticated){
    Require(authenticated.abiMinor==GWL_ABI_MINOR&&authenticated.capabilities==GWL_CAP_BENIGN_ECHO,"interface_manifest");
    ValidateInterfacePrefix(api,authenticated,sizeof(GWL_Api),GWL_ABI_MINOR,GWL_CAP_BENIGN_ECHO);
}
// Typed discovery must match the exact authenticated ABI and admitted mask.
inline void ValidateInterfaceV1_1(const GWL_ApiV1_1& api,const Manifest& authenticated){
    Require(authenticated.abiMinor==GWL_ABI_OBSERVATION_MINOR&&authenticated.capabilities==TypedAdmittedMask,"interface_manifest");
    ValidateInterfacePrefix(api.base,authenticated,sizeof(GWL_ApiV1_1),
                            GWL_ABI_OBSERVATION_MINOR,authenticated.capabilities);
    Require(gwl_contract::capabilities(api,authenticated.capabilities),"interface_capabilities");
}
inline GWL_Api NegotiateInterface(GWL_Discover discover,const Manifest& authenticated){
    Require(discover!=nullptr,"interface_export");
    GWL_Api api{};
    const auto status=discover(GWL_ABI_MAJOR,GWL_ABI_MINOR,static_cast<std::uint32_t>(sizeof(api)),&api);
    Require(status==GWL_OK,"interface_discovery");
    ValidateInterface(api,authenticated);
    return api;
}
inline void ValidateInterfaceV1_2(const GWL_ApiV1_2& api,const Manifest& authenticated){
    Require(authenticated.abiMinor==GWL_ABI_SCOPED_MINOR&&ScopedAdmittedMask(authenticated.capabilities),"interface_manifest");
    ValidateInterfacePrefix(api.observation.base,authenticated,sizeof(api),
                            GWL_ABI_SCOPED_MINOR,authenticated.capabilities);
    Require(gwl_contract::capabilities(api,authenticated.capabilities),"interface_capabilities");
}
inline GWL_ApiV1_2 NegotiateManifestInterface(GWL_Discover discover,const Manifest& authenticated){
    Require(discover!=nullptr,"interface_export");
    GWL_ApiV1_2 api{};
    if(authenticated.abiMinor==GWL_ABI_MINOR){api.observation.base=NegotiateInterface(discover,authenticated);return api;}
    if(authenticated.abiMinor==GWL_ABI_OBSERVATION_MINOR){
        Require(authenticated.capabilities==TypedAdmittedMask,"interface_manifest");
        const auto status=discover(GWL_ABI_MAJOR,authenticated.abiMinor,sizeof(api.observation),&api.observation.base);
        Require(status==GWL_OK,"interface_discovery");
        ValidateInterfaceV1_1(api.observation,authenticated);
        return api;
    }
    Require(authenticated.abiMinor==GWL_ABI_SCOPED_MINOR&&ScopedAdmittedMask(authenticated.capabilities),"interface_manifest");
    const auto status=discover(GWL_ABI_MAJOR,authenticated.abiMinor,sizeof(api),&api.observation.base);
    Require(status==GWL_OK,"interface_discovery");
    ValidateInterfaceV1_2(api,authenticated);return api;
}
inline GWL_ApiV1_3 NegotiateAppearanceInterface(GWL_Discover discover,const Manifest& authenticated){
    Require(discover&&authenticated.abiMinor==GWL_ABI_APPEARANCE_MINOR&&
        authenticated.capabilities==AppearanceMask,"interface_manifest");
    GWL_ApiV1_3 api{};
    Require(discover(GWL_ABI_MAJOR,authenticated.abiMinor,sizeof(api),&api.scoped.observation.base)==GWL_OK,
        "interface_discovery");
    ValidateInterfacePrefix(api.scoped.observation.base,authenticated,sizeof(api),
        GWL_ABI_APPEARANCE_MINOR,authenticated.capabilities);
    Require(gwl_contract::capabilities(api,authenticated.capabilities),"interface_capabilities");
    return api;
}
inline GWL_ApiV1_4 NegotiateLocationInterface(GWL_Discover discover,const Manifest& authenticated){
    Require(discover&&authenticated.abiMinor==GWL_ABI_LOCATION_MINOR&&authenticated.capabilities==LocationMask,"interface_manifest");
    GWL_ApiV1_4 api{};
    Require(discover(GWL_ABI_MAJOR,authenticated.abiMinor,sizeof(api),&api.appearance.scoped.observation.base)==GWL_OK,"interface_discovery");
    ValidateInterfacePrefix(api.appearance.scoped.observation.base,authenticated,sizeof(api),GWL_ABI_LOCATION_MINOR,authenticated.capabilities);
    Require(gwl_contract::capabilities(api,authenticated.capabilities),"interface_capabilities");
    return api;
}
// A manually supplied provider has no external manifest. Probe the highest
// supported minor first, then older reviewed revisions ONLY on explicit ABI
// incompatibility. A malformed success or any other failure is terminal.
inline GWL_ApiV1_4 NegotiateCompatibleInterface(GWL_Discover discover){
    Require(discover!=nullptr,"interface_export");
    for(std::uint32_t minor=GWL_ABI_LOCATION_MINOR;;--minor){
        GWL_ApiV1_4 api{};
        auto& appearance=api.appearance;
        auto& scoped=appearance.scoped;
        auto& observation=scoped.observation;
        auto& base=observation.base;
        const std::uint32_t size=minor==GWL_ABI_LOCATION_MINOR?sizeof(api):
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
        case GWL_ABI_LOCATION_MINOR:
            valid=mask==LocationMask&&gwl_contract::capabilities(api,mask);break;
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
        // Do not admit pointers beyond the negotiated structure, even if a
        // nonconforming provider wrote beyond its advertised output capacity.
        if(minor<GWL_ABI_LOCATION_MINOR)api.read_locations=nullptr;
        if(minor<GWL_ABI_APPEARANCE_MINOR)appearance.read_scoped_appearance=nullptr;
        if(minor<GWL_ABI_SCOPED_MINOR){scoped.read_scoped_build=nullptr;scoped.read_scoped_equipment=nullptr;}
        if(minor<GWL_ABI_OBSERVATION_MINOR){
            const auto prefix=base;observation={};observation.base=prefix;
        }
        return api;
    }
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
};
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
inline auto RowKey(const GWL_EquipmentRow& r){return std::make_tuple(r.template_index,r.slot,0u);}
inline auto RowKey(const GWL_EquipmentAppearanceRow& r){return RowKey(r.equipment);}
inline auto RowKey(const GWL_ItemRow& r){return std::make_tuple(r.kind,r.container,r.position);}
inline auto RowKey(const GWL_MaterialRow& r){return std::make_tuple(r.item_id,0u,0u);}
inline auto RowKey(const GWL_CollectionRow& r){return std::make_tuple(r.collection_id,r.position,0u);}
inline auto RowKey(const GWL_WalletRow& r){return std::make_tuple(r.currency_id,0u,0u);}
inline auto RowKey(const GWL_VaultRow& r){return std::make_tuple(r.group,r.objective_id,0u);}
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
    Current&& current,Validate&& validate){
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
    if(!ValidRows(staged)||!validate(staged))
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
Observation<GWL_LocationRow> InvokeLocationRead(GWL_ReadLocations reader,uint32_t token,GWL_Request issued,uint32_t capacity,Current&& current){
    if(!reader)return {};
    auto result=InvokeReadStaged<GWL_LocationRow,GWL_MAX_ROSTER>(reader,token,issued,capacity,std::forward<Current>(current),
        [&issued](const auto& rows){return gwl_contract::location_reply(issued.context,rows.data(),static_cast<uint32_t>(rows.size()));});
    if(result.disposition==ReadDisposition::Accepted&&result.status!=GWL_PARTIAL)
        return {ReadDisposition::InvalidPayload,GWL_INVALID_ARGUMENT,{},{},true};
    return result;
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
} // namespace Detail
} // namespace AlterEgo::Live
