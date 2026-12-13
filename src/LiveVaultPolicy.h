#pragma once
#include "NativeProgressCore.h"
#include "LiveDemandCadence.h"
#include "SectionRefresh.h"
#include <array>
#include <map>

namespace AlterEgo::NativeProgress::LiveVault {
using Cadence=LiveDemand::Cadence<RefreshEngine::LiveReadScope::Vault>;
// The visible owner retires queued work on departure, including close/reopen
// before a cadence lease expires. All operations use the owner's mutex.
struct DemandEpoch {
    uint64_t generation=0;
    bool active=false;
    std::optional<GWL_Context> manualContext;
    uint64_t Begin(){if(!active){++generation;active=true;}return generation;}
    void End(){if(active){++generation;active=false;}manualContext.reset();}
    bool Current(uint64_t token)const{return active&&token==generation;}
    void RequestManual(const GWL_Context& context){
        if(!gwl_contract::context(context))return;
        Begin();manualContext=context;
    }
    bool Manual(const GWL_Context& context){
        if(manualContext&&!gwl_contract::same_context(*manualContext,context))manualContext.reset();
        return active&&manualContext.has_value();
    }
    void ConsumeManual(){manualContext.reset();}
};
// Authentication failure is account-wide; endpoint authorization is scoped.
// A failed request is not evidence of game entitlement. Only a subsequent
// accepted API response clears that section's denial, not a new batch.
struct ApiAccess {
    std::array<bool,3> denied{};
    bool Denied(size_t index)const{return index>=denied.size()||denied[index];}
    void Failed(size_t index,int status){
        if(status==401)denied.fill(true);
        else if(status==403&&index<denied.size())denied[index]=true;
    }
    void Verified(size_t index){if(index<denied.size())denied[index]=false;}
};
// The existing Vault owner defines the verified API period. A provider must
// independently corroborate its current reset period before returning rows;
// receipt time by itself is not proof of objective-period identity.
struct Fence {
    std::string account;
    uint64_t generation=0,seasonRevision=0;
    std::array<int64_t,3> success{},epochs{};
    std::array<bool,3> eligible{};
    bool operator==(const Fence& b)const{
        return account==b.account&&generation==b.generation&&seasonRevision==b.seasonRevision&&
            success==b.success&&epochs==b.epochs&&eligible==b.eligible;
    }
};
// Display validity is separate from the API reset grace and Live admission.
// An unknown season deadline does not invalidate a successful API snapshot;
// a known expired deadline or pending rollover does.
inline bool ApiDisplayCurrent(const Fence& fence,size_t index,int64_t now,bool rolloverPending){
    if(index>=3||rolloverPending||now<=0)return false;
    const auto epoch=fence.epochs[index];
    if(index<2&&epoch<=0)return false;
    if(index==2&&epoch>0&&now>=epoch)return false;
    return SectionRefresh::VerifiedPeriod(fence.success[index],now,index<2?epoch:0);
}
// Daily ends may use the inclusive final second; the API reset is the
// following midnight. Weekly and special deadlines must match exactly.
inline int64_t ExpectedEnd(const Fence& fence,size_t index){
    if(index>=3)return 0;
    constexpr int64_t maxSeconds=4294967295LL;
    constexpr int64_t offsets[]{86400,604800,0};
    const auto epoch=fence.epochs[index];
    if(epoch<=0||epoch>maxSeconds-offsets[index])return 0;
    return epoch+offsets[index];
}
inline bool PeriodCurrent(const Fence& fence,size_t index,int64_t now){
    const auto end=ExpectedEnd(fence,index);
    // Conservatively stop overlay at the inclusive daily end itself.
    return end>0&&now>0&&now<end-(index==0?1:0);
}
inline bool MatchesPeriod(const Fence& fence,size_t index,const GWL_U64& native,int64_t now){
    if(index>=3||!fence.eligible[index]||!PeriodCurrent(fence,index,now)||
       !gwl_contract::value(native)||native.state!=GWL_VALUE_KNOWN||
       !native.value||native.value%1000)return false;
    const auto end=static_cast<uint64_t>(ExpectedEnd(fence,index))*1000ull;
    return native.value==end||(index==0&&native.value==end-1000ull);
}
inline std::vector<GWL_VaultExpected> Expected(const Fence& fence,const std::array<const Period*,3>& periods){
    std::vector<GWL_VaultExpected> out;
    for(size_t i=0;i<periods.size();++i){
        if(!fence.eligible[i]||!periods[i])continue;
        const auto end=ExpectedEnd(fence,i);
        if(!end)continue;
        for(const auto& o:periods[i]->objectives){
            if(!o.id||o.progress_complete<=0||o.progress_complete>1000000)continue;
            out.push_back({static_cast<uint32_t>(i)+GWL_VAULT_DAILY,o.id,
                static_cast<uint32_t>(o.progress_complete),0,static_cast<uint64_t>(end)*1000ull});
            if(out.size()>GWL_MAX_OBJECTIVES)return {};
        }
    }
    if(!gwl_contract::vault_expected(out.data(),static_cast<uint32_t>(out.size())))return {};
    return out;
}
struct ProgressValue {uint32_t required{},current{};bool claimed{},claimKnown{};};
using Progress=std::map<std::pair<uint32_t,uint32_t>,ProgressValue>;
// Only verified API periods may consume observations. The reply contract
// admits extra IDs only with a matching objective in the same period.
inline Progress Qualified(const std::vector<GWL_VaultRow>& rows,const Fence& fence,int64_t now){
    if(rows.size()>GWL_MAX_OBJECTIVES)return {};
    Progress out;
    std::set<std::pair<uint32_t,uint32_t>> seen;
    std::array<bool,3> conflicting{};
    std::array<uint64_t,3> observedEnds{};
    for(const auto& r:rows){
        const auto key=std::make_pair(r.group,r.objective_id);
        if(!gwl_contract::row(r)||!seen.insert(key).second)return {};
        const auto index=static_cast<size_t>(r.group-GWL_VAULT_DAILY);
        if(r.period_end_unix_ms.state==GWL_VALUE_KNOWN){
            if(observedEnds[index]&&observedEnds[index]!=r.period_end_unix_ms.value)conflicting[index]=true;
            observedEnds[index]=r.period_end_unix_ms.value;
        }
        if(!MatchesPeriod(fence,index,r.period_end_unix_ms,now)||
           r.required.state!=GWL_VALUE_KNOWN||r.progress.state!=GWL_VALUE_KNOWN||
           !r.required.value||r.required.value>static_cast<uint32_t>((std::numeric_limits<int32_t>::max)())||
           r.progress.value>r.required.value||
           (r.claimed.state==GWL_VALUE_KNOWN&&r.claimed.value&&r.progress.value<r.required.value))continue;
        out.emplace(key,ProgressValue{r.required.value,r.progress.value,
            r.claimed.state==GWL_VALUE_KNOWN&&r.claimed.value==1,r.claimed.state==GWL_VALUE_KNOWN});
    }
    for(auto it=out.begin();it!=out.end();){
        if(conflicting[it->first.first-GWL_VAULT_DAILY])it=out.erase(it);else ++it;
    }
    return out;
}
inline bool Overlay(Period& period,uint32_t group,const Progress& progress){
    std::map<uint32_t,size_t> counts;
    for(const auto& objective:period.objectives)++counts[objective.id];
    bool changed=false;
    for(auto& objective:period.objectives){
        const auto it=progress.find({group,objective.id});
        if(it==progress.end()||counts[objective.id]!=1||objective.claimed||
           objective.progress_complete<=0||objective.progress_current<0||
           it->second.required!=static_cast<uint32_t>(objective.progress_complete))continue;
        if(it->second.current>static_cast<uint32_t>(objective.progress_current)){
            objective.progress_current=static_cast<int32_t>(it->second.current);changed=true;
        }
        if(it->second.claimed&&it->second.current==it->second.required&&objective.isDone()){
            objective.claimed=true;changed=true;
        }
    }
    return changed;
}
// Only append to a display copy after the owner has validated the reply and
// current fence. Recheck that at least one existing API coordinate agrees.
template<class Resolve>
bool AppendUnresolved(Period& period,uint32_t group,const Progress& progress,Resolve&& resolve){
    bool anchored=false;
    std::set<uint32_t> ids;
    for(const auto& objective:period.objectives){
        if(!ids.insert(objective.id).second)return false;
        const auto it=progress.find({group,objective.id});
        if(!objective.liveOnly&&it!=progress.end()&&objective.progress_complete>0&&
           it->second.required==static_cast<uint32_t>(objective.progress_complete))anchored=true;
    }
    if(!anchored)return false;
    bool changed=false;
    for(const auto& [key,value]:progress){
        if(key.first!=group||!key.second||ids.count(key.second)||!value.claimKnown||
           !value.required||value.required>1000000u||value.current>value.required||
           (value.claimed&&value.current!=value.required))continue;
        Objective o;
        o.id=key.second;o.progress_complete=static_cast<int32_t>(value.required);
        o.progress_current=static_cast<int32_t>(value.current);o.claimed=value.claimed;
        o.liveOnly=true;o.rewardKnown=false;
        o.title="Objective "+std::to_string(o.id)+" - ID not resolved by API yet";
        resolve(o);
        period.objectives.push_back(std::move(o));ids.insert(key.second);changed=true;
    }
    return changed;
}
}
