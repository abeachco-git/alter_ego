#pragma once
// Portable GW2 Live release admission. Wire contract: Live 66939e848af4d50d.
// No network, persistence, loading, trust provisioning or private Live code.
#include "SeedChecksum.h"
#include "../include/gw2live.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace AlterEgo::Live {
inline constexpr std::size_t MaxMetadata=4096, MaxBinary=8u*1024u*1024u;
inline constexpr std::uint64_t MaxNumber=INT64_MAX;
using VerifySignature=bool(*)(std::string_view publicKey,std::string_view exactBytes,std::string_view signature);
inline void Require(bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);}
inline bool LowerHex(std::string_view s,std::size_t n){
    return s.size()==n&&std::all_of(s.begin(),s.end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');});
}
inline std::string DecodeHex(std::string_view s,std::size_t n){
    Require(LowerHex(s,n)&&n%2==0,"hex");
    const auto digit=[](char c){return c<='9'?c-'0':c-'a'+10;};
    std::string bytes;bytes.reserve(n/2);
    for(std::size_t i=0;i<n;i+=2)bytes.push_back(static_cast<char>(digit(s[i])*16+digit(s[i+1])));
    return bytes;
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
inline std::vector<std::string_view> Fields(std::string_view bytes,
                                            std::initializer_list<std::string_view> names){
    Require(!bytes.empty()&&bytes.size()<=MaxMetadata,"metadata_size");
    Require(bytes.back()=='\n',"encoding");
    for(unsigned char c:bytes)Require(c=='\n'||(c>=32&&c<=126),"encoding");
    std::vector<std::string_view> result;result.reserve(names.size());
    for(auto name:names){
        const auto end=bytes.find('\n');
        Require(end!=std::string_view::npos,"fields");
        const auto line=bytes.substr(0,end);
        Require(line.size()>name.size()&&line.substr(0,name.size())==name&&line[name.size()]=='=',"fields");
        result.push_back(line.substr(name.size()+1));bytes.remove_prefix(end+1);
    }
    Require(bytes.empty(),"fields");return result;
}
inline std::array<std::uint32_t,3> Version(std::string_view s){
    std::array<std::uint32_t,3> result{};
    for(std::size_t i=0;i<result.size();++i){
        auto dot=s.find('.');
        Require((i<2)==(dot!=std::string_view::npos),"version");
        auto component=s.substr(0,dot);
        Require(!component.empty()&&component.size()<=6,"version");
        if(component!="0"){
            Require(component.front()>='1'&&component.front()<='9',"version");
            for(char c:component)Require(c>='0'&&c<='9',"version");
            result[i]=static_cast<std::uint32_t>(Number(component,999999));
        }
        if(dot!=std::string_view::npos)s.remove_prefix(dot+1);
    }
    return result;
}
template<class Consume>
inline void List(std::string_view s,std::size_t limit,Consume consume,const char* code){
    if(s=="-")return;
    for(std::size_t i=0;;++i){
        Require(i<limit&&!s.empty(),code);
        const auto comma=s.find(',');consume(s.substr(0,comma));
        if(comma==std::string_view::npos)return;
        s.remove_prefix(comma+1);
    }
}
struct Policy {
    std::uint64_t revision=0,epoch=0,minimum=0;
    std::vector<std::string> keys; // canonical lowercase coordinate hex, sorted
    std::vector<std::uint64_t> revoked;
};
inline Policy ParsePolicy(std::string_view bytes){
    const auto f=Fields(bytes,{"schema","product","revision","epoch","minimum_sequence","keys","revoked"});
    Require(f[0]=="1","schema");Require(f[1]=="GW2Live-policy","product");
    Policy p;p.revision=Number(f[2]);p.epoch=Number(f[3]);p.minimum=Number(f[4]);
    List(f[5],8,[&](std::string_view k){
        Require(LowerHex(k,128),"hex");
        Require(p.keys.empty()||std::string_view(p.keys.back())<k,"keys");p.keys.emplace_back(k);
    },"keys");
    List(f[6],128,[&](std::string_view s){
        auto n=Number(s);Require(p.revoked.empty()||p.revoked.back()<n,"revoked");p.revoked.push_back(n);
    },"revoked");
    return p;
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
struct Manifest {
    std::array<std::uint32_t,3> version{};
    std::uint32_t abiMinor=GWL_ABI_MINOR;
    std::uint64_t capabilities=GWL_CAP_BENIGN_ECHO;
    std::uint64_t size=0,epoch=0,sequence=0,policy=0;
    std::string binaryDigest,commit,key,exactDigest;
};
inline Manifest ParseManifest(std::string_view bytes){
    const auto f=Fields(bytes,{"schema","product","version","abi","architecture","capability",
                               "filename","size","sha256","commit","epoch","sequence","key","policy"});
    Require(f[0]=="1","schema");Require(f[1]=="GW2Live","product");
    Manifest m;m.version=Version(f[2]);
    Require(f[3]=="1.0"||f[3]=="1.1"||f[3]=="1.2"||f[3]=="1.3"||f[3]=="1.4","abi");Require(f[4]=="windows-x64","architecture");
    if(f[3]=="1.0")Require(f[5]=="benign-1","capability");
    else if(f[3]=="1.1"){
        Require(f[5]=="typed-1-"+std::to_string(TypedAdmittedMask),"capability");
        m.abiMinor=GWL_ABI_OBSERVATION_MINOR;m.capabilities=TypedAdmittedMask;
    }else if(f[3]=="1.4"){
        Require(f[5]=="location-1-"+std::to_string(LocationMask),"capability");
        m.abiMinor=GWL_ABI_LOCATION_MINOR;m.capabilities=LocationMask;
    }else if(f[3]=="1.3"){
        Require(f[5]=="appearance-1-"+std::to_string(AppearanceMask),"capability");
        m.abiMinor=GWL_ABI_APPEARANCE_MINOR;m.capabilities=AppearanceMask;
    }else{
        const auto configuration="scoped-1-"+std::to_string(ScopedConfigurationMask);
        const auto initial="scoped-1-"+std::to_string(ScopedInitialMask);
        const auto storage="scoped-1-"+std::to_string(ScopedStorageMask);
        const auto material="scoped-1-"+std::to_string(ScopedMaterialMask);
        const auto pets="scoped-1-"+std::to_string(ScopedPetMask);
        const auto wallet="scoped-1-"+std::to_string(ScopedWalletMask);
        const auto vault="scoped-1-"+std::to_string(ScopedVaultMask);
        Require(f[5]=="scoped-1-1"||f[5]==configuration||f[5]==initial||f[5]==storage||f[5]==material||f[5]==pets||f[5]==wallet||f[5]==vault,"capability");
        m.abiMinor=GWL_ABI_SCOPED_MINOR;
        m.capabilities=f[5]==vault?ScopedVaultMask:f[5]==wallet?ScopedWalletMask:f[5]==pets?ScopedPetMask:f[5]==material?ScopedMaterialMask:f[5]==storage?ScopedStorageMask:f[5]==initial?ScopedInitialMask:f[5]==configuration?ScopedConfigurationMask:GWL_CAP_BENIGN_ECHO;
    }
    Require(f[6]=="GW2Live.dll","filename");
    m.size=Number(f[7],MaxBinary);
    Require(LowerHex(f[8],64)&&LowerHex(f[9],40)&&LowerHex(f[12],64),"hex");
    m.binaryDigest=f[8];m.commit=f[9];m.epoch=Number(f[10]);m.sequence=Number(f[11]);
    m.key=f[12];m.policy=Number(f[13]);m.exactDigest=Digest(bytes);return m;
}
struct Identity {
    std::uint64_t epoch=0,sequence=0;
    std::string digest;
    bool operator==(const Identity& b)const{return epoch==b.epoch&&sequence==b.sequence&&digest==b.digest;}
};
inline Identity Identify(const Manifest& m){return {m.epoch,m.sequence,m.exactDigest};}
// Durable adapter must commit this as one transaction with the authenticated
// policy bytes/signature. These transitions alone are not filesystem durability.
struct State {
    std::uint64_t revision=0,epoch=0,highSequence=0;
    std::string policyDigest,highDigest;
    std::optional<Identity> selected,previous;
};
inline void ValidateState(const State& s){
    Require(s.revision>0&&s.revision<=MaxNumber&&s.epoch>0&&s.epoch<=MaxNumber&&LowerHex(s.policyDigest,64),"state_policy");
    Require(s.highSequence<=MaxNumber&&(s.highSequence?LowerHex(s.highDigest,64):s.highDigest.empty()),"state_sequence");
    for(const auto* id:{&s.selected,&s.previous}){
        if(!*id)continue;
        const auto& v=**id;
        Require(v.epoch==s.epoch&&v.sequence>0&&v.sequence<=s.highSequence&&LowerHex(v.digest,64),"state_identity");
        Require(v.sequence!=s.highSequence||v.digest==s.highDigest,"state_identity");
    }
    if(s.selected&&s.previous)
        Require(s.selected->sequence!=s.previous->sequence,"state_identity");
}
// A trust floor comes from the host's independently provisioned root and
// initial policy identity, not from a release endpoint. No production root
// is provisioned in this component.
inline State BootstrapFloor(std::uint64_t revision,std::uint64_t epoch,std::string digest){
    State s;s.revision=revision;s.epoch=epoch;s.policyDigest=std::move(digest);ValidateState(s);return s;
}
struct AcceptedPolicy {Policy policy;State state;};
inline AcceptedPolicy AcceptPolicy(const State& prior,std::string_view bytes,std::string_view signature,
                                   std::string_view pinnedRoot,VerifySignature verify){
    ValidateState(prior);auto p=ParsePolicy(bytes);
    Require(pinnedRoot.size()==64&&signature.size()==64&&verify&&verify(pinnedRoot,bytes,signature),"policy_signature");
    Require(p.revision>=prior.revision,"policy_replay");Require(p.epoch>=prior.epoch,"epoch_replay");
    const auto digest=Digest(bytes);
    if(p.revision==prior.revision)Require(digest==prior.policyDigest&&p.epoch==prior.epoch,"policy_conflict");
    State next=prior;
    if(p.epoch>prior.epoch){
        next.highSequence=0;next.highDigest.clear();next.selected.reset();next.previous.reset();
    }
    next.revision=p.revision;next.epoch=p.epoch;next.policyDigest=digest;
    return {std::move(p),std::move(next)};
}
enum class Intent { Install, ActivateSelected, ExplicitRollback, ActivateProcessSelection };
// Process selection must come from a durable, validated lease for the exact
// process identity, not from a downloaded manifest or arbitrary caller input.
inline Manifest AuthenticateManifest(const AcceptedPolicy& accepted,std::string_view bytes,
    std::string_view signature,VerifySignature verify,Intent intent,
    const std::optional<Identity>& processSelection={}){
    const auto& s=accepted.state;const auto& p=accepted.policy;ValidateState(s);
    Require(p.epoch==s.epoch&&p.revision==s.revision,"state_policy");
    auto m=ParseManifest(bytes);
    bool authentic=false;
    for(const auto& hex:p.keys){
        const auto key=DecodeHex(hex,128);
        if(Digest(key)!=m.key)continue;
        Require(signature.size()==64&&verify&&verify(key,bytes,signature),"signature");
        authentic=true;break;
    }
    Require(authentic,"unknown_key");Require(m.policy<=p.revision,"policy_required");
    Require(m.epoch==p.epoch,"release_epoch");
    Require(m.sequence>=p.minimum&&!std::binary_search(p.revoked.begin(),p.revoked.end(),m.sequence),"revoked_release");
    const auto id=Identify(m);
    if(m.sequence==s.highSequence)Require(m.exactDigest==s.highDigest,"sequence_conflict");
    switch(intent){
    case Intent::Install:Require(m.sequence>=s.highSequence,"downgrade");break;
    case Intent::ActivateSelected:Require(s.selected&&*s.selected==id,"selection");break;
    case Intent::ExplicitRollback:Require(s.previous&&*s.previous==id,"rollback");break;
    case Intent::ActivateProcessSelection:
        Require(processSelection&&*processSelection==id&&m.sequence<=s.highSequence,"process_selection");break;
    default:Require(false,"intent");
    }
    return m;
}
inline void VerifyBinary(const Manifest& m,std::string_view binary){
    Require(m.size>0&&m.size<=MaxBinary&&binary.size()==m.size,"binary_size");
    Require(Digest(binary)==m.binaryDigest,"binary_digest");
}
// Pure state transition after successful admission, byte verification and
// durable directory promotion. The adapter must not call it on an unverified
// Manifest or persist a selected directory before it exists.
inline State SelectInstalled(const State& prior,const Manifest& m,Intent intent){
    ValidateState(prior);const auto id=Identify(m);
    Require(id.epoch==prior.epoch&&id.sequence>0&&id.sequence<=MaxNumber&&LowerHex(id.digest,64),"state_identity");
    State next=prior;
    if(intent==Intent::Install){
        Require(id.sequence>=prior.highSequence,"downgrade");
        if(id.sequence==prior.highSequence)Require(id.digest==prior.highDigest,"sequence_conflict");
        if(prior.selected&&*prior.selected==id)return next;
        next.previous=prior.selected?prior.selected:prior.previous;
        next.selected=id;next.highSequence=id.sequence;next.highDigest=id.digest;
    }else{
        Require(intent==Intent::ExplicitRollback&&prior.previous&&*prior.previous==id,"rollback");
        next.selected=id;next.previous=prior.selected;
    }
    // Re-selecting a previously installed high release after removal must
    // not leave a duplicate previous identity.
    if(next.previous&&*next.previous==id)next.previous.reset();
    ValidateState(next);return next;
}
inline State RemoveSelection(const State& prior){
    ValidateState(prior);State next=prior;next.selected.reset();next.previous.reset();return next;
}
} // namespace AlterEgo::Live
