#ifndef GW2LIVE_H
#define GW2LIVE_H
#include <stdint.h>
#ifdef _WIN32
#define GWL_CALL __cdecl
#ifdef GWL_BUILD
#define GWL_EXPORT __declspec(dllexport)
#else
#define GWL_EXPORT
#endif
#else
#define GWL_CALL
#define GWL_EXPORT __attribute__((visibility("default")))
#endif
#ifdef __cplusplus
extern "C" {
#endif
#define GWL_ABI_MAJOR 1u
#define GWL_ABI_MINOR 0u
#define GWL_CAP_BENIGN_ECHO UINT64_C(1)
typedef uint32_t GWL_Status;
#define GWL_OK 0u
#define GWL_INVALID_ARGUMENT 1u
#define GWL_INCOMPATIBLE_ABI 2u
#define GWL_BUSY 3u
#define GWL_STALE_SESSION 4u
#define GWL_STOPPING 5u
#define GWL_EXHAUSTED 6u
typedef struct GWL_Info {
    uint32_t size, product_major, product_minor, product_patch;
    uint64_t capabilities;
    char commit[41];
    uint8_t reserved[7];
} GWL_Info;
typedef GWL_Status (GWL_CALL *GWL_Initialize)(uint32_t*);
typedef GWL_Status (GWL_CALL *GWL_Echo)(uint32_t,uint64_t,uint64_t*);
typedef GWL_Status (GWL_CALL *GWL_Shutdown)(uint32_t);
typedef struct GWL_Api {
    uint32_t size, abi_major, abi_minor, reserved;
    GWL_Info info;
    GWL_Initialize initialize;
    GWL_Echo echo;
    GWL_Shutdown shutdown;
} GWL_Api;
typedef GWL_Status (GWL_CALL *GWL_Discover)(uint32_t,uint32_t,uint32_t,GWL_Api*);
GWL_EXPORT GWL_Status GWL_CALL GW2Live_GetInterface(uint32_t major,uint32_t minor,uint32_t capacity,GWL_Api* output);
#ifdef __cplusplus
}
#endif
#endif
