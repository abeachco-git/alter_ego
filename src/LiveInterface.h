#pragma once
// Consume the exact reviewed public ABI; no private implementation is copied.
// Negotiation is permitted only AFTER authenticated Windows mapping and
// within the caller's module-admission lease.
#include "../include/gw2live.h"
#include "../include/gw2live_validation.hpp"
#include "LiveReleasePolicy.h"
#include <cstddef>
#include <cstring>
#include <iterator>
#include <type_traits>

namespace AlterEgo::Live {
static_assert(sizeof(void*)==8,"GW2Live ABI is Windows x64");
static_assert(std::is_standard_layout_v<GWL_Info>&&std::is_standard_layout_v<GWL_Api>);
static_assert(sizeof(GWL_Info)==72&&sizeof(GWL_Api)==112);
static_assert(offsetof(GWL_Api,info)==16&&offsetof(GWL_Api,initialize)==88&&
              offsetof(GWL_Api,echo)==96&&offsetof(GWL_Api,shutdown)==104);
static_assert(offsetof(GWL_Info,capabilities)==16&&offsetof(GWL_Info,commit)==24&&
              offsetof(GWL_Info,reserved)==65);

inline void ValidateInterfacePrefix(const GWL_Api& api,const Manifest& authenticated,
                                    std::uint32_t size,std::uint32_t minor,std::uint64_t capabilities){
    Require(api.size==size&&api.abi_major==GWL_ABI_MAJOR&&
        api.abi_minor==minor&&api.reserved==0,"interface_abi");
    Require(api.info.size==sizeof(GWL_Info)&&api.info.capabilities==capabilities&&
        std::all_of(std::begin(api.info.reserved),std::end(api.info.reserved),
                    [](std::uint8_t value){return value==0;}),"interface_info");
    Require(api.info.product_major==authenticated.version[0]&&
        api.info.product_minor==authenticated.version[1]&&
        api.info.product_patch==authenticated.version[2]&&
        LowerHex(authenticated.commit,40)&&api.info.commit[40]=='\0'&&
        std::memcmp(api.info.commit,authenticated.commit.data(),40)==0,"interface_identity");
    Require(api.initialize&&api.echo&&api.shutdown,"interface_functions");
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
inline GWL_ApiV1_1 NegotiateManifestInterface(GWL_Discover discover,const Manifest& authenticated){
    Require(discover!=nullptr,"interface_export");
    GWL_ApiV1_1 api{};
    if(authenticated.abiMinor==GWL_ABI_MINOR){api.base=NegotiateInterface(discover,authenticated);return api;}
    Require(authenticated.abiMinor==GWL_ABI_OBSERVATION_MINOR&&authenticated.capabilities==TypedAdmittedMask,"interface_manifest");
    const auto status=discover(GWL_ABI_MAJOR,authenticated.abiMinor,static_cast<std::uint32_t>(sizeof(api)),&api.base);
    Require(status==GWL_OK,"interface_discovery");
    ValidateInterfaceV1_1(api,authenticated);return api;
}
} // namespace AlterEgo::Live
