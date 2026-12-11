// Independently compiled public ABI test double; not private Live code.
#include "../../include/gw2live.h"
#include <atomic>
#include <algorithm>
#include <cstdint>
#include <cstring>

namespace {
std::atomic<bool> active{false};
std::atomic<unsigned> stopAttempts{0};
GWL_Status GWL_CALL Initialize(std::uint32_t* token){
    if(!token)return GWL_INVALID_ARGUMENT;
    if(active.exchange(true))return GWL_BUSY;
    stopAttempts.store(0);*token=1;return GWL_OK;
}
GWL_Status GWL_CALL Echo(std::uint32_t token,std::uint64_t value,std::uint64_t* output){
    if(token!=1||!output)return GWL_INVALID_ARGUMENT;
    if(!active.load())return GWL_STOPPING;
    *output=value;return GWL_OK;
}
GWL_Status GWL_CALL Shutdown(std::uint32_t token){
    if(token!=1)return GWL_STALE_SESSION;
    // Exercise a cooperative retry without autonomous workers.
    if(stopAttempts.fetch_add(1)==0)return GWL_BUSY;
    active.store(false);return GWL_OK;
}
}
extern "C" GWL_EXPORT GWL_Status GWL_CALL GW2Live_GetInterface(
    std::uint32_t major,std::uint32_t minor,std::uint32_t capacity,GWL_Api* output){
    if(major!=GWL_ABI_MAJOR||(minor!=GWL_ABI_MINOR&&minor!=GWL_ABI_OBSERVATION_MINOR&&minor!=GWL_ABI_SCOPED_MINOR))return GWL_INCOMPATIBLE_ABI;
    if(minor==GWL_ABI_OBSERVATION_MINOR&&capacity<sizeof(GWL_ApiV1_1))return GWL_INVALID_ARGUMENT;
    if(minor==GWL_ABI_SCOPED_MINOR&&capacity<sizeof(GWL_ApiV1_2))return GWL_INVALID_ARGUMENT;
    if(!output||capacity<sizeof(GWL_Api))return GWL_INVALID_ARGUMENT;
    GWL_Api api{};api.size=sizeof(api);api.abi_major=major;api.abi_minor=minor;
    api.info.size=sizeof(GWL_Info);api.info.product_minor=1;
    api.info.capabilities=GWL_CAP_BENIGN_ECHO;
    std::fill_n(api.info.commit,40,'0');
    api.initialize=Initialize;api.echo=Echo;api.shutdown=Shutdown;
    if(minor==GWL_ABI_SCOPED_MINOR){
        GWL_ApiV1_2 extended{};extended.observation.base=api;extended.observation.base.size=sizeof(extended);
        std::memcpy(output,&extended,sizeof(extended));return GWL_OK;
    }
    if(minor==GWL_ABI_OBSERVATION_MINOR){
        GWL_ApiV1_1 extended{};extended.base=api;extended.base.size=sizeof(extended);
        std::memcpy(output,&extended,sizeof(extended));return GWL_OK;
    }
    *output=api;return GWL_OK;
}
