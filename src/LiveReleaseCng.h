#pragma once
#include "LiveReleasePolicy.h"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#include <cstring>
#ifdef AE_LIVE_MODULE_QUALIFICATION
#include <atomic>
#endif

namespace AlterEgo::Live {
#ifdef AE_LIVE_MODULE_QUALIFICATION
// Only handles returned to the actual verifier; opaque runtime resources
// remain outside this test-only ledger.
struct CngQualification {
    static inline std::atomic<unsigned> algorithms{0},keys{0},closeFailures{0};
};
#endif
// System CNG provider; exact-byte SHA-256 reuses the canonical bounded
// checksum implementation. This verifies a signature, not a trust root.
inline bool VerifyCng(std::string_view publicKey,std::string_view bytes,std::string_view signature){
    if(publicKey.size()!=64||signature.size()!=64||bytes.empty()||bytes.size()>MaxMetadata)return false;
    struct Algorithm {
        BCRYPT_ALG_HANDLE handle=nullptr;
        ~Algorithm(){
            if(!handle)return;
#ifdef AE_LIVE_MODULE_QUALIFICATION
            if(BCryptCloseAlgorithmProvider(handle,0)==0)--CngQualification::algorithms;
            else ++CngQualification::closeFailures;
#else
            BCryptCloseAlgorithmProvider(handle,0);
#endif
        }
    } alg;
    const auto opened=BCryptOpenAlgorithmProvider(&alg.handle,BCRYPT_ECDSA_P256_ALGORITHM,nullptr,0);
#ifdef AE_LIVE_MODULE_QUALIFICATION
    if(alg.handle)++CngQualification::algorithms;
#endif
    if(opened!=0)return false;
    struct Key {
        BCRYPT_KEY_HANDLE handle=nullptr;
        ~Key(){
            if(!handle)return;
#ifdef AE_LIVE_MODULE_QUALIFICATION
            if(BCryptDestroyKey(handle)==0)--CngQualification::keys;
            else ++CngQualification::closeFailures;
#else
            BCryptDestroyKey(handle);
#endif
        }
    } key;
    std::array<UCHAR,sizeof(BCRYPT_ECCKEY_BLOB)+64> blob{};
    const BCRYPT_ECCKEY_BLOB header{BCRYPT_ECDSA_PUBLIC_P256_MAGIC,32};
    std::memcpy(blob.data(),&header,sizeof(header));
    std::memcpy(blob.data()+sizeof(header),publicKey.data(),64);
    const auto imported=BCryptImportKeyPair(alg.handle,nullptr,BCRYPT_ECCPUBLIC_BLOB,&key.handle,blob.data(),
                           static_cast<ULONG>(blob.size()),0);
#ifdef AE_LIVE_MODULE_QUALIFICATION
    if(key.handle)++CngQualification::keys;
#endif
    if(imported!=0)return false;
    auto digest=DecodeHex(Digest(bytes),64);
    std::array<UCHAR,64> sig{};
    std::memcpy(sig.data(),signature.data(),sig.size());
    return BCryptVerifySignature(key.handle,nullptr,reinterpret_cast<PUCHAR>(digest.data()),
        static_cast<ULONG>(digest.size()),sig.data(),static_cast<ULONG>(sig.size()),0)==0;
}
}
#endif
