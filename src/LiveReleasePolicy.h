#pragma once
// Companion installation identity and bounded byte integrity. GitHub is the
// managed trust boundary; a manually supplied executable is user trusted.
#include "SeedChecksum.h"
#include "../include/gw2live.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace AlterEgo::Live {
inline constexpr std::size_t MaxMetadata=256u*1024u, MaxBinary=8u*1024u*1024u;
inline constexpr std::uint64_t MaxNumber=INT64_MAX;
inline constexpr std::size_t ChecksumBytes=78;
inline void Require(bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);}
inline bool LowerHex(std::string_view s,std::size_t n){
    return s.size()==n&&std::all_of(s.begin(),s.end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');});
}
inline std::string Digest(std::string_view bytes){
    PublicSeed::Sha256 hash;hash.Update(bytes.data(),bytes.size());return hash.Finish();
}
inline std::uint64_t Number(std::string_view s,std::uint64_t max=MaxNumber){
    Require(!s.empty()&&s.front()>='1'&&s.front()<='9'&&s.size()<=19,"integer");
    std::uint64_t value=0;
    for(char c:s){
        Require(c>='0'&&c<='9',"integer");
        const auto digit=static_cast<std::uint64_t>(c-'0');
        Require(digit<=max&&value<=(max-digit)/10,"integer");
        value=value*10+digit;
    }
    return value;
}
inline constexpr std::uint64_t TypedAdmittedMask=GWL_CAP_BENIGN_ECHO;
inline constexpr std::uint64_t ScopedConfigurationMask=GWL_CAP_BENIGN_ECHO|GWL_CAP_BUILD|GWL_CAP_EQUIPMENT;
inline constexpr std::uint64_t ScopedInitialMask=ScopedConfigurationMask|GWL_CAP_INVENTORY|GWL_CAP_FAST_LOAD;
inline constexpr std::uint64_t ScopedStorageMask=ScopedInitialMask|GWL_CAP_BANK|GWL_CAP_SHARED_INVENTORY;
static_assert(ScopedStorageMask==2111);
inline constexpr std::uint64_t ScopedMaterialMask=ScopedStorageMask|GWL_CAP_MATERIALS;
static_assert(ScopedMaterialMask==2175);
inline constexpr std::uint64_t ScopedPetMask=ScopedMaterialMask|GWL_CAP_RANGER_PETS;
static_assert(ScopedPetMask==3199);
inline constexpr std::uint64_t ScopedWalletMask=ScopedPetMask|GWL_CAP_WALLET;
static_assert(ScopedWalletMask==3455);
inline constexpr std::uint64_t ScopedVaultMask=ScopedWalletMask|GWL_CAP_VAULT;
static_assert(ScopedVaultMask==3967);
inline constexpr uint64_t AppearanceMask=ScopedVaultMask|GWL_CAP_EQUIPMENT_DYES;
static_assert(AppearanceMask==8063);
inline constexpr uint64_t LocationMask=AppearanceMask|GWL_CAP_CHARACTER_LOCATION;
static_assert(LocationMask==16255);
inline constexpr bool ScopedAdmittedMask(std::uint64_t mask){
    return mask==GWL_CAP_BENIGN_ECHO||mask==ScopedConfigurationMask||mask==ScopedInitialMask||mask==ScopedStorageMask||mask==ScopedMaterialMask||mask==ScopedPetMask||mask==ScopedWalletMask||mask==ScopedVaultMask;
}

// Zero release/asset identifiers denote a deliberately supplied local binary.
// Managed identities use GitHub's exact positive release and asset IDs,
// not a version ordering or a signing-specific sequence.
struct Identity {
    std::uint64_t releaseId=0,assetId=0;
    std::string digest;
    bool Manual()const{return releaseId==0;}
    bool operator==(const Identity& b)const{return releaseId==b.releaseId&&assetId==b.assetId&&digest==b.digest;}
    bool operator!=(const Identity& b)const{return !(*this==b);}
};
inline void ValidateIdentity(const Identity& id){
    Require((id.releaseId==0)==(id.assetId==0)&&id.releaseId<=MaxNumber&&
        id.assetId<=MaxNumber&&LowerHex(id.digest,64),"state_identity");
}
// Complete offer identity retained from discovery through explicit approval.
// The sidecar is release metadata, not independent publisher authentication.
struct ReleaseOffer {
    Identity id;
    std::uint64_t size=0,checksumAssetId=0;
    std::string tag,nativeBinaryDigest,nativeChecksumDigest;
    bool operator==(const ReleaseOffer& b)const{
        return id==b.id&&size==b.size&&checksumAssetId==b.checksumAssetId&&tag==b.tag&&
            nativeBinaryDigest==b.nativeBinaryDigest&&nativeChecksumDigest==b.nativeChecksumDigest;
    }
    bool operator!=(const ReleaseOffer& b)const{return !(*this==b);}
};
inline std::string ParseChecksum(std::string_view bytes){
    Require(bytes.size()==ChecksumBytes&&LowerHex(bytes.substr(0,64),64)&&
        bytes.substr(64)=="  GW2Live.dll\n","checksum_format");
    return std::string(bytes.substr(0,64));
}
inline void VerifyBinary(const Identity& id,std::string_view bytes){
    ValidateIdentity(id);
    Require(!bytes.empty()&&bytes.size()<=MaxBinary,"binary_size");
    Require(Digest(bytes)==id.digest,"binary_digest");
}
// Static PE checks are a bounded preflight, not an executable-authenticity
// test or an alternative loader. All offsets use subtraction bounds.
inline void ValidatePe(std::string_view bytes){
    const auto within=[&](std::size_t offset,std::size_t size){
        return offset<=bytes.size()&&size<=bytes.size()-offset;
    };
    const auto u16=[&](std::size_t p){
        Require(within(p,2),"binary_pe");
        return std::uint32_t(static_cast<unsigned char>(bytes[p]))|
            (std::uint32_t(static_cast<unsigned char>(bytes[p+1]))<<8);
    };
    const auto u32=[&](std::size_t p){
        Require(within(p,4),"binary_pe");
        return u16(p)|(u16(p+2)<<16);
    };
    Require(bytes.size()<=MaxBinary&&bytes.size()>=64&&u16(0)==0x5a4d,"binary_pe");
    const std::size_t pe=u32(60);
    Require(pe>=64&&within(pe,24)&&u32(pe)==0x4550,"binary_pe");
    Require(u16(pe+4)==0x8664&&(u16(pe+22)&0x2000)!=0,"binary_architecture");
    const auto count=u16(pe+6),optional=u16(pe+20);
    const std::size_t header=pe+24;
    Require(count>0&&count<=96&&optional>=112&&within(header,optional),"binary_pe");
    Require(u16(header)==0x20b,"binary_architecture");
    const auto image=u32(header+56),headers=u32(header+60),directories=u32(header+108);
    const std::size_t sections=header+optional;
    Require(directories<=(optional-112)/8&&within(sections,count*40)&&
        headers>=sections+count*40&&headers<=bytes.size()&&image>=headers&&image<=256u*1024u*1024u,"binary_pe");
    for(std::uint32_t i=0;i<count;++i){
        const auto p=sections+std::size_t(i)*40;
        const auto virtualSize=u32(p+8),address=u32(p+12),rawSize=u32(p+16),raw=u32(p+20);
        Require(address<=image&&std::max(virtualSize,rawSize)<=image-address,"binary_pe");
        if(rawSize)Require(raw>=headers&&within(raw,rawSize),"binary_pe");
    }
}
enum class Intent { Install, ExplicitRollback };
struct State {
    std::optional<Identity> selected,previous;
    bool enabled=false; // explicit opt-in, independently of installation
};
inline void ValidateState(const State& s){
    for(const auto* id:{&s.selected,&s.previous})if(*id)ValidateIdentity(**id);
    Require(!s.previous||!s.selected||*s.previous!=*s.selected,"state_identity");
    Require(s.selected||!s.previous,"state_identity");
}
inline State SelectInstalled(State prior,const Identity& id,Intent intent){
    ValidateState(prior);ValidateIdentity(id);
    if(intent==Intent::ExplicitRollback)
        Require(prior.previous&&*prior.previous==id,"rollback_changed");
    else Require(intent==Intent::Install,"intent");
    if(prior.selected&&*prior.selected==id)return prior;
    prior.previous=prior.selected;prior.selected=id;ValidateState(prior);return prior;
}
} // namespace AlterEgo::Live
