#pragma once
#include "CharacterIdentityRuntime.h"
#include "../include/gw2live_validation.hpp"
#include <chrono>
#include <limits>
#include <cstring>

namespace AlterEgo::Live {
// A visible inactive-tab request is a continuous demand interval, not just
// a tab number. A late completion from an earlier interval cannot revive
// evidence after switching tabs or closing and reopening the view.
struct ConfigurationDemand {
    using Clock=std::chrono::steady_clock;
    int tab=0;
    uint64_t revision=0,generation=0;
    GWL_Context context{};
    Clock::time_point lastSeen{};
    bool Matches(const GWL_Context& expected,uint64_t rev,Clock::time_point now)const{
        return tab>0&&revision==rev&&now>=lastSeen&&now-lastSeen<std::chrono::seconds(2)&&
            gwl_contract::same_context(expected,context);
    }
    bool Renew(int requested,const GWL_Context& expected,uint64_t rev,Clock::time_point now){
        const bool changed=tab!=requested||!Matches(expected,rev,now);
        if(changed){
            if(generation==(std::numeric_limits<uint64_t>::max)()){tab=0;return true;}
            ++generation;
        }
        tab=requested;revision=rev;context=expected;lastSeen=now;
        return changed;
    }
    bool Cancel(){
        if(!tab)return false;
        tab=0;lastSeen={};
        if(generation!=(std::numeric_limits<uint64_t>::max)())++generation;
        return true;
    }
    struct Issued {
        int tab=0;
        uint64_t generation=0;
        GWL_ConfigurationScope Scope()const{return tab>0?GWL_CONFIGURATION_ALL:GWL_CONFIGURATION_ACTIVE;}
    };
    Issued Issue(bool includeInactive,const GWL_Context& expected,uint64_t rev,Clock::time_point now)const{
        return includeInactive&&Matches(expected,rev,now)?Issued{tab,generation}:Issued{};
    }
    bool Admits(int requested,uint64_t issued,const GWL_Context& expected,uint64_t rev,Clock::time_point now)const{
        return requested>0&&tab==requested&&generation==issued&&Matches(expected,rev,now);
    }
    // Requalify a queued inactive request at dispatch, not only publication.
    Issued Revalidate(Issued issued,const GWL_Context& expected,uint64_t rev,Clock::time_point now)const{
        return Admits(issued.tab,issued.generation,expected,rev,now)?issued:Issued{};
    }
};
// One render frame may have multiple consumers. Only a transition away from
// a previously observed domain retires its interval; keep the domains separate.
struct ConfigurationFrameVisibility {
    bool buildSeen=false,equipmentSeen=false,buildVisible=false,equipmentVisible=false;
    void Begin(){buildSeen=equipmentSeen=false;}
    struct Retirement {bool build=false,equipment=false;};
    Retirement End(bool windowVisible){
        const bool build=windowVisible&&buildSeen,equipment=windowVisible&&equipmentSeen;
        const Retirement retire{!build&&(buildVisible||buildSeen),!equipment&&(equipmentVisible||equipmentSeen)};
        buildVisible=build;equipmentVisible=equipment;
        return retire;
    }
};
// Only owned copies of the existing host gameplay observation. No native
// pointers, credentials, or registry IDs are passed over the companion ABI.
class GameplayContext {
public:
    using Clock=std::chrono::steady_clock;
    struct Sample {
        CharacterIdentity::Address address;
        GWL_Context wire{};
        uint32_t specialization=0;
        Clock::time_point sampled{};
    };
private:
    Sample sample_{};
    // Preserve the acquisition session across map/spec-only fences and sample expiry.
    std::optional<CharacterIdentity::Address> acquisitionAddress_;
    void InvalidateSample(){valid_=false;sample_=Sample{};}
    // Historical account binding, not permission to acquire without gameplay.
    std::string establishedAccount_;
    uint64_t establishedCredentials_=0;
    bool valid_=false;
    uint64_t generation_=0,request_=0;
    bool exhausted_=false;
public:
    void Invalidate(){InvalidateSample();acquisitionAddress_.reset();}
    void ReconcileCredentials(uint64_t credentials){
        if(establishedCredentials_&&establishedCredentials_!=credentials){
            establishedAccount_.clear();establishedCredentials_=0;Invalidate();
        }
    }
    bool AccountEstablished(uint64_t credentials)const{
        return credentials&&establishedCredentials_==credentials&&!establishedAccount_.empty();
    }
    bool AccountMatches(const CharacterIdentity::Address& address)const{
        return AccountEstablished(address.credentialGeneration)&&establishedAccount_==address.account;
    }
    // The host owner serializes observation and sampling. Conservative
    // context changes invalidate all domains, including within-character
    // map/spec transitions and loss followed by recovery of the same name.
    bool Observe(const std::optional<CharacterIdentity::Address>& address,
        const std::string& name,uint32_t map,uint32_t profession,uint32_t race,uint32_t spec,
        Clock::time_point now,bool* newAcquisitionSession=nullptr){
        if(newAcquisitionSession)*newAcquisitionSession=false;
        if(exhausted_||!address||address->name!=name||
           !CharacterIdentity::Text(name,GWL_NAME_BYTES-1)||!CharacterIdentity::Text(address->account)||
           address->binding.id<=0||address->binding.revision<=0||!address->credentialGeneration||
           !map||!profession){Invalidate();return false;}
        ReconcileCredentials(address->credentialGeneration);
        if(valid_&&now<sample_.sampled){Invalidate();return false;}
        const bool unchanged=valid_&&now-sample_.sampled<=std::chrono::seconds(2)&&
            CharacterIdentity::SameAddress(sample_.address,*address)&&
            sample_.wire.map_id==map&&sample_.wire.profession==profession&&
            sample_.wire.race==race&&sample_.specialization==spec;
        if(unchanged){sample_.sampled=now;return true;}
        if(generation_==(std::numeric_limits<uint64_t>::max)()){
            exhausted_=true;Invalidate();return false;
        }
        Sample next{*address,{},spec,now};
        next.wire.size=sizeof(GWL_Context);next.wire.map_id=map;
        next.wire.profession=profession;next.wire.race=race;
        // All three host generations are conservatively fenced together.
        // Module leases separately fence companion initialization/shutdown.
        next.wire.session_generation=++generation_;
        next.wire.account_generation=generation_;
        next.wire.character_generation=generation_;
        next.wire.credential_generation=address->credentialGeneration;
        std::memcpy(next.wire.character,name.data(),name.size());
        if(!gwl_contract::context(next.wire)){Invalidate();return false;}
        establishedAccount_=address->account;establishedCredentials_=address->credentialGeneration;
        const bool newSession=!acquisitionAddress_||!CharacterIdentity::SameAddress(*acquisitionAddress_,*address);
        if(newSession)acquisitionAddress_=*address;
        sample_=std::move(next);valid_=true;
        if(newAcquisitionSession)*newAcquisitionSession=newSession;
        return true;
    }
    // An identity event may invalidate immediately, but only the existing
    // gameplay sampler can establish a fresh, registry-qualified context.
    void InvalidateChanged(const std::string& name,uint32_t map,uint32_t profession,uint32_t race,uint32_t spec){
        if(acquisitionAddress_&&acquisitionAddress_->name!=name)Invalidate();
        else if(valid_&&(sample_.wire.map_id!=map||sample_.wire.profession!=profession||
           sample_.wire.race!=race||sample_.specialization!=spec))InvalidateSample();
    }
    struct DiagnosticState {uint64_t generation;Clock::time_point sampled;bool valid,acquisitionBound;};
    DiagnosticState Diagnostics()const noexcept{return {generation_,sample_.sampled,valid_,acquisitionAddress_.has_value()};}
    bool Ready(Clock::time_point now)const{
        return valid_&&now>=sample_.sampled&&now-sample_.sampled<=std::chrono::seconds(2);
    }
    std::optional<Sample> Current(Clock::time_point now)const{
        if(!Ready(now))return {};
        return sample_;
    }
    bool AwaitingActivation(const std::string& account,const std::string& character,
        uint64_t credentials,bool initializing,Clock::time_point now)const{
        return initializing&&Ready(now)&&sample_.address.credentialGeneration==credentials&&
            sample_.address.account==account&&(character.empty()||sample_.address.name==character);
    }
    bool Matches(const GWL_Context& expected,Clock::time_point now)const{
        return Ready(now)&&gwl_contract::same_context(sample_.wire,expected);
    }
    std::optional<GWL_Request> Request(const Sample& expected,Clock::time_point now){
        const auto current=Current(now);
        if(!current||!CharacterIdentity::SameAddress(current->address,expected.address)||
           !gwl_contract::same_context(current->wire,expected.wire)||
           request_==(std::numeric_limits<uint64_t>::max)())return {};
        return GWL_Request{sizeof(GWL_Request),0,++request_,current->wire};
    }
};
}
