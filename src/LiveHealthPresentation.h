#pragma once
#include "LiveFailurePolicy.h"
#include "LiveAcquisition.h"

namespace AlterEgo::Live::Health {
// Base-operation health, not a claim of per-field coverage or freshness.
struct Domain {uint64_t bit;const char* name;bool apiAlternative;};
inline constexpr Domain Domains[]={
    {GWL_CAP_BUILD,"Builds and skills",true},{GWL_CAP_EQUIPMENT,"Equipment",true},
    {GWL_CAP_INVENTORY,"Character inventory",true},{GWL_CAP_SHARED_INVENTORY,"Shared inventory",true},
    {GWL_CAP_BANK,"Bank",true},{GWL_CAP_MATERIALS,"Materials",true},
    {GWL_CAP_COLLECTIONS,"Collections",true},{GWL_CAP_WALLET,"Wallet",true},
    {GWL_CAP_VAULT,"Wizard's Vault",true},{GWL_CAP_RANGER_PETS,"Ranger pets",false},
    {GWL_CAP_LEGENDARY_ARMORY,"Legendary Armory",true},{GWL_CAP_ACHIEVEMENTS,"Clears achievements",true},{GWL_CAP_FAST_LOAD,"Fast Load",false},{GWL_CAP_CHARACTER_LOCATION,"Character location",false}
};
template<size_t N> inline const FailurePolicy::Entry& Entry(const std::array<FailurePolicy::Entry,N>& entries,uint64_t bit){
    // All callers use the fixed single-bit base domains above.
    unsigned index=0;while(bit>1){bit>>=1;++index;}return entries[index];
}
// Source labels describe the displayed source, not general data completeness.
struct SourceLabel {const char* text=nullptr;bool problem=false;};
inline constexpr uint64_t ApiAlternativeMask(){
    uint64_t mask=0;for(const auto& domain:Domains)if(domain.apiAlternative)mask|=domain.bit;return mask;
}
inline bool SourceProblem(bool enabled,bool active,bool shared,bool activationFailed,
    uint64_t advertised,uint64_t degraded,uint64_t capability,bool applicable,bool usesApi){
    if(!enabled||!applicable||!usesApi||!(capability&ApiAlternativeMask()))return false;
    if(!active)return activationFailed;
    return (advertised&capability)&&(shared||(degraded&capability));
}
inline SourceLabel HeaderSource(bool enabled,bool active,bool shared,bool activationFailed,
    uint64_t advertised,uint64_t degraded){
    if(!enabled)return {"API",false};
    if(!active)return {"API",activationFailed};
    if(shared)return {"API",true};
    const auto affected=advertised&degraded;
    const auto fallback=affected&ApiAlternativeMask();
    if(!fallback)return {"Live",affected!=0};
    const auto remaining=(advertised&~GWL_CAP_BENIGN_ECHO)&~FailurePolicy::WithExtensions(affected);
    return {remaining?"Live / API":"API",true};
}
enum class OperationHealth {NotChecked,Operational,TemporaryFailure,Degraded,Suspended};
inline OperationHealth Classify(const FailurePolicy::Entry& e,bool sharedSuspended,bool degraded){
    if(sharedSuspended||e.suspended)return OperationHealth::Suspended;
    if(degraded)return OperationHealth::Degraded;
    if(!e.sampled)return OperationHealth::NotChecked;
    if(e.lastStatus==GWL_OK||e.lastStatus==GWL_PARTIAL)return OperationHealth::Operational;
    return OperationHealth::TemporaryFailure;
}
inline const char* HostAdmissionLabel(const FailurePolicy::Entry& e){
    using H=FailurePolicy::HostAdmission;
    switch(e.hostAdmission){
    case H::Pending:return "Accepted; host pending";
    case H::NoFacts:return "Accepted; no admitted fields";
    case H::Withheld:return "Accepted; host withheld";
    case H::Admitted:return "Operational";
    default:return "Operational";
    }
}
inline bool HostAdmissionOperational(const FailurePolicy::Entry& e){
    using H=FailurePolicy::HostAdmission;
    return e.hostAdmission==H::Admitted||e.hostAdmission==H::NotTracked;
}
// Pending is a latest-request state, not a loss of already published evidence.
inline bool DiagnosticOperational(const FailurePolicy::Entry& e,bool shared,bool degraded,const Continuity& c,uint64_t bit){
    return Classify(e,shared,degraded)==OperationHealth::Operational&&!c.Missing(bit)&&!(c.starved&bit)&&
        (HostAdmissionOperational(e)||(e.hostAdmission==FailurePolicy::HostAdmission::Pending&&(c.committed&bit)&&(c.published&bit)));
}
inline const char* ContinuityLabel(const Continuity& c,uint64_t bit,uint64_t waiting,const FailurePolicy::Entry& e){
    if(!c.Missing(bit))return nullptr;
    if(c.committed&bit)return "Current receipt awaiting publication";
    if((waiting&bit)||e.inFlight||e.lastAttemptOutcome==GWL_BUSY)return c.starved&bit?"Current receipt missing; capture deferred":"Waiting for capture";
    if(!HostAdmissionOperational(e))return HostAdmissionLabel(e);
    return c.starved&bit?"Current receipt missing":"Waiting for observation";
}
enum class Notice {None,Reduced,Unavailable,Restored};
// Render-owned presentation only. Cooldown expiry cannot restore a warning;
// a successful subsequent admitted result must establish recovery.
class Notifications {
    uint64_t reported_=0;
    bool shared_=false,activation_=false;
public:
    Notice Update(bool enabled,bool active,uint64_t degraded,uint64_t accepted,bool shared,bool activationFailed){
        if(!enabled){reported_=0;shared_=activation_=false;return Notice::None;}
        if(activationFailed&&!activation_){activation_=true;return Notice::Unavailable;}
        if(!active)return Notice::None;
        const bool newlyShared=shared&&!shared_;
        const auto newlyDegraded=degraded&~reported_;
        if(shared)shared_=true;
        reported_|=degraded;
        if(newlyShared)return Notice::Unavailable;
        if(newlyDegraded)return Notice::Reduced;
        if(!shared&&!degraded&&(reported_||shared_||activation_)&&
           (accepted&reported_)==reported_&&accepted){
            reported_=0;shared_=activation_=false;return Notice::Restored;
        }
        return Notice::None;
    }
};
inline const char* Result(const FailurePolicy::Entry& e){
    if(!e.sampled)return "Not sampled";
    if(e.malformed)return "Malformed response";
    switch(e.lastStatus){
    case GWL_OK:return "Accepted";
    case GWL_PARTIAL:return "Accepted (partial)";
    case GWL_UNAVAILABLE:return "Read unavailable";
    case GWL_INCOMPATIBLE_LAYOUT:return "Incompatible layout";
    case GWL_INCOMPATIBLE_SHARED_LAYOUT:return "Incompatible shared layout";
    default:return "Other result";
    }
}
}
