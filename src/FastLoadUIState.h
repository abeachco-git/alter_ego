#pragma once
#include "CharacterIdentityRuntime.h"
#include "../include/gw2live_validation.hpp"
#include <chrono>
#include <optional>
#include <string>
#include <utility>
// Render-owned confirmation and pending-outcome policy.
namespace AlterEgo::FastLoadUI {
class PendingLoad {
    using Clock=std::chrono::steady_clock;
    std::optional<CharacterIdentity::Address> target_;
    Clock::time_point issued_{};
    std::optional<Clock::time_point> firstMatch_;
public:
    bool Pending()const{return target_.has_value();}
    void Begin(CharacterIdentity::Address target,Clock::time_point now){
        target_=std::move(target);
        issued_=now;
        firstMatch_.reset();
    }
    std::string Observe(const std::optional<CharacterIdentity::Address>& active,Clock::time_point now){
        if(!target_)return {};
        if(now<issued_||now-issued_>=std::chrono::seconds(60)){
            target_.reset();
            return "Character load not confirmed; no automatic retry.";
        }
        if(!active||!CharacterIdentity::SameAddress(*target_,*active)){
            firstMatch_.reset();
            return {};
        }
        if(!firstMatch_||now-*firstMatch_>std::chrono::seconds(2)){
            firstMatch_=now;
            return {};
        }
        if(now<=*firstMatch_)return {};
        auto message="Loaded "+target_->name+".";
        target_.reset();
        return message;
    }
};
// Present the already returned provider outcome; never infer a second
// action, change routing, or treat an ambiguous receipt as a success.
inline std::string SubmissionMessage(GWL_Status status,const std::string& target){
    switch(status){
    case GWL_OK:return "Loading "+target+"...";
    case GWL_NOT_CONFIRMED:return "Waiting for character load confirmation.";
    case GWL_BUSY:return "GW2 Live is busy; character load not confirmed.";
    case GWL_CONTEXT_CHANGED:case GWL_STALE_SESSION:return "Character load cancelled: gameplay context changed.";
    case GWL_STOPPING:return "Character load unavailable: GW2 Live is stopping.";
    case GWL_INELIGIBLE:return "Character load unavailable for the selected character or gameplay state.";
    case GWL_INCOMPATIBLE_LAYOUT:case GWL_INCOMPATIBLE_SHARED_LAYOUT:
        return "Character load unavailable: GW2 Live is incompatible with this game state.";
    case GWL_INCOMPATIBLE_ABI:return "Character load unavailable: incompatible GW2 Live interface.";
    case GWL_INVALID_ARGUMENT:case GWL_CAPACITY:case GWL_EXHAUSTED:
        return "GW2 Live rejected the character load request.";
    default:return "Character load unavailable.";
    }
}
// The explicit click approves the exact gameplay context and target binding.
inline bool ApprovalMatches(const GWL_Context& approvedContext,const CharacterIdentity::Address& approvedActive,
    const CharacterIdentity::Address& approvedTarget,const GWL_Context& currentContext,
    const CharacterIdentity::Address& currentActive,const CharacterIdentity::Address& currentTarget){
    return gwl_contract::same_context(approvedContext,currentContext)&&
        CharacterIdentity::SameAddress(approvedActive,currentActive)&&
        CharacterIdentity::SameAddress(approvedTarget,currentTarget)&&
        currentActive.account==currentTarget.account&&
        currentActive.credentialGeneration==currentTarget.credentialGeneration&&
        currentActive.name!=currentTarget.name;
}
inline const char* ProviderUnavailableReason(bool provisioned,bool enabled,bool active,bool busy,
    uint64_t capabilities,uint64_t suspended,uint64_t cooling){
    if(!provisioned)return "GW2 Live publisher trust is not provisioned.";
    if(!enabled)return "GW2 Live is disabled.";
    if(busy)return "GW2 Live is busy.";
    if(!active||!(capabilities&GWL_CAP_FAST_LOAD))return "GW2 Live character loading unavailable.";
    if(suspended&GWL_CAP_FAST_LOAD)return "GW2 Live character loading is incompatible with this game state.";
    if(cooling&GWL_CAP_FAST_LOAD)return "GW2 Live character loading is temporarily unavailable.";
    return "";
}
enum class Mode { Disabled, Enabled, Confirm };
inline const char* ModeName(Mode mode){
    switch(mode){
        case Mode::Disabled:return "disabled";
        case Mode::Confirm:return "confirm";
        default:return "enabled";
    }
}
inline Mode ParseMode(const std::string& value){
    if(value=="disabled")return Mode::Disabled;
    if(value=="confirm")return Mode::Confirm;
    return Mode::Enabled;
}
struct Confirmation {
    std::pair<std::string,std::string> target;
    std::string active,account,scope;
    bool needsOpen=false;
    bool Pending()const{return !target.first.empty();}
    void Clear(){*this={};}
    void Begin(std::pair<std::string,std::string> request,const std::string& current,
               const std::string& owner,const std::string& browsing){
        target=std::move(request);active=current;account=owner;scope=browsing;needsOpen=true;
    }
    bool Matches(Mode mode,const std::string& current,const std::string& owner,
                 const std::string& browsing)const{
        return mode==Mode::Confirm&&Pending()&&!active.empty()&&!account.empty()&&
               active==current&&account==owner&&scope==browsing;
    }
};
inline bool IsActive(const std::string& name,const std::string& account,
                     const std::string& current,const std::string& owner){
    return !owner.empty()&&name==current&&account==owner;
}
}
