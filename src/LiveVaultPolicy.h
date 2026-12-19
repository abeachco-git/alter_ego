#pragma once
#include "NativeProgressCore.h"
#include "LiveDemandCadence.h"
#include "LiveInterface.h"
#include "SectionRefresh.h"
#include <array>
#include <set>
#include <map>
#include <tuple>

namespace AlterEgo::NativeProgress::LiveVault {
using Cadence=LiveDemand::Cadence<RefreshEngine::LiveReadScope::Vault>;
// The visible owner retires queued work on departure, including close/reopen
// before a cadence lease expires. All operations use the owner's mutex.
struct DemandEpoch {
    uint64_t generation=0;
    bool active=false;
    std::optional<GWL_Context> manualContext,observedContext;
    std::chrono::steady_clock::time_point observedSince{};
    void Observe(const GWL_Context& ctx,std::chrono::steady_clock::time_point now){if(!observedContext||!gwl_contract::same_context(*observedContext,ctx)){observedSince=now;observedContext=ctx;}}
    bool Demanded(const GWL_Context& ctx)const{return active&&observedContext&&gwl_contract::same_context(*observedContext,ctx);}
    bool Overdue(const GWL_Context& ctx,std::chrono::steady_clock::time_point now)const{return Demanded(ctx)&&now-observedSince>=std::chrono::seconds(RefreshEngine::LiveObservationSeconds(RefreshEngine::LiveReadScope::Vault));}
    uint64_t Begin(){if(!active){++generation;active=true;}return generation;}
    void End(){if(active){++generation;active=false;}manualContext.reset();observedContext.reset();}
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
            if(!o.id||o.progress_complete<=0||o.progress_complete>UINT32_MAX)continue;
            out.push_back({static_cast<uint32_t>(i)+GWL_VAULT_DAILY,o.id,
                static_cast<uint32_t>(o.progress_complete),0,static_cast<uint64_t>(end)*1000ull});
            if(out.size()>GWL_MAX_OBJECTIVES)return {};
        }
    }
    if(!gwl_contract::vault_expected(out.data(),static_cast<uint32_t>(out.size())))return {};
    return out;
}
// Endpoint permission belongs to API acquisition and the legacy expected-
// objective ABI only. The independent ABI still uses the caller's verified
// linked-account/character context and existing commit fences.
inline bool SourceAccessAllowed(bool independent,bool apiProgression){
    return independent||apiProgression;
}
inline bool AcquisitionAllowed(bool independent,bool apiFetching,const Fence& fence){
    return independent||(!apiFetching&&std::any_of(fence.eligible.begin(),fence.eligible.end(),[](bool v){return v;}));
}
inline bool PublicationAllowed(bool independent,bool demandCurrent,const Fence& issued,const Fence& current,bool apiFetching){
    return demandCurrent&&!issued.account.empty()&&issued.account==current.account&&
        (independent||(!apiFetching&&issued==current));
}
// Independent receipts have their own period evidence, not an API generation.
// Every independent group uses the game's own deadline, not a calendar or API gate.
struct IndependentGroup {
    GWL_VaultObservation summary{};
    std::vector<GWL_VaultObservation> rows;
};
using IndependentGroups=std::array<std::optional<IndependentGroup>,3>;
inline bool IndependentDeadline(const GWL_U64& deadline,const Fence&,size_t index,int64_t now){
    return index<3&&now>0&&gwl_contract::vault_current_period(deadline,static_cast<uint64_t>(now)*1000);
}
inline bool IndependentCurrent(const IndependentGroup& g,const Fence& fence,size_t index,int64_t now){
    return index<3&&g.summary.group==GWL_VAULT_DAILY+index&&
        IndependentDeadline(g.summary.period_end_unix_ms,fence,index,now);
}
inline bool IndependentComplete(const IndependentGroup& g,int64_t now){
    return now>0&&Live::CurrentCompleteVaultMembership(g.summary,static_cast<uint64_t>(now)*1000);
}
inline int64_t IndependentEnd(const IndependentGroup& g,const Fence&,size_t){
    return static_cast<int64_t>(g.summary.period_end_unix_ms.value/1000);
}
inline IndependentGroups QualifiedIndependent(const std::vector<Live::VaultReadRow>& selected,const Fence& fence,int64_t now){
    IndependentGroups out;
    std::vector<GWL_VaultObservation> rows;
    if(selected.size()>GWL_MAX_VAULT_OBSERVATIONS)return out;
    for(const auto& item:selected){
        const auto* row=std::get_if<GWL_VaultObservation>(&item);
        if(!row)return {};
        rows.push_back(*row);
    }
    if(!gwl_contract::vault_observations(rows.data(),static_cast<uint32_t>(rows.size())))return {};
    size_t cursor=0;
    for(size_t i=0;i<3;++i){
        IndependentGroup group;
        group.summary=rows[cursor++];
        const auto end=cursor+group.summary.objective_count;
        group.rows.assign(rows.begin()+cursor,rows.begin()+end);cursor=end;
        if(IndependentCurrent(group,fence,i,now))out[i]=std::move(group);
    }
    return out;
}
// Each objective retains its own receipt. Partial coverage must not
// remove omitted IDs or renew their freshness. A complete list replaces the
// membership, including an explicitly qualified empty list. A contradictory
// additional ID retires the older complete-membership assertion, not the rows.
class IndependentGroupState {
    using Clock=std::chrono::steady_clock;
    struct RowReceipt {
        GWL_VaultObservation row{};
        LiveDemand::Receipt receipt{};
        std::array<LiveDemand::Receipt,4> fields{};
        void Merge(const GWL_VaultObservation& incoming,const LiveDemand::Receipt& observed){
            if(incoming.required.state==GWL_VALUE_KNOWN&&row.required.state==GWL_VALUE_KNOWN&&
               incoming.required.value!=row.required.value)*this={};
            const auto previous=row;
            row=incoming;receipt=observed;
            const auto field=[&](GWL_U32& value,const GWL_U32& old,size_t i){
                if(value.state==GWL_VALUE_KNOWN)fields[i]=observed;
                else value=old;
            };
            field(row.required,previous.required,0);
            field(row.progress,previous.progress,1);
            field(row.completed,previous.completed,2);
            field(row.claimed,previous.claimed,3);
            if(incoming.claimed.state==GWL_VALUE_KNOWN&&incoming.claimed.value&&
               incoming.progress.state!=GWL_VALUE_KNOWN&&row.progress.state==GWL_VALUE_KNOWN&&
               row.progress.value<row.required.value){
                row.progress={};row.completed={};
            }
            if(incoming.progress.state==GWL_VALUE_KNOWN){
                const bool done=incoming.progress.value==incoming.required.value;
                if(incoming.completed.state!=GWL_VALUE_KNOWN&&row.completed.state==GWL_VALUE_KNOWN&&
                   bool(row.completed.value)!=done)row.completed={};
                if(!done&&incoming.claimed.state!=GWL_VALUE_KNOWN&&row.claimed.value)row.claimed={};
            }
        }
        GWL_VaultObservation CurrentFields(const GWL_Context& context,Clock::time_point steady)const{
            auto result=row;
            if(!fields[0].CurrentStamp(context,steady))result.required={};
            if(!fields[1].CurrentStamp(context,steady))result.progress={};
            if(!fields[2].CurrentStamp(context,steady))result.completed={};
            if(!fields[3].CurrentStamp(context,steady))result.claimed={};
            return result;
        }
    };
    std::string account_;
    uint64_t credentials_=0;
    std::map<uint32_t,RowReceipt> rows_;
    std::optional<RowReceipt> deadline_,complete_;
    int64_t end_=0;
    bool RowCurrent(const RowReceipt& row,const Fence& fence,size_t index,int64_t now,
                    const GWL_Context& context,Clock::time_point steady)const{
        return row.receipt.CurrentStamp(context,steady)&&
            IndependentDeadline(row.row.period_end_unix_ms,fence,index,now)&&
            static_cast<int64_t>(row.row.period_end_unix_ms.value/1000)==end_;
    }
public:
    bool Accept(const IndependentGroup& group,const Fence& fence,size_t index,int64_t now,
                const LiveDemand::Receipt& receipt,Clock::time_point steady){
        if(!IndependentCurrent(group,fence,index,now)||
           !receipt.CurrentStamp(receipt.context,steady))return false;
        IndependentGroupState next=*this;
        const auto end=IndependentEnd(group,fence,index);
        if(next.end_!=end||next.account_!=fence.account||
           next.credentials_!=receipt.context.credential_generation)next={};
        next.account_=fence.account;
        next.credentials_=receipt.context.credential_generation;
        next.end_=end;
        // A period receipt does not renew membership or objective receipts.
        next.deadline_=RowReceipt{group.summary,receipt};
        const bool complete=IndependentComplete(group,now);
        if(complete){
            std::set<uint32_t> present;
            for(const auto& row:group.rows)present.insert(row.objective_id);
            for(auto it=next.rows_.begin();it!=next.rows_.end();){
                if(!present.count(it->first))it=next.rows_.erase(it);
                else ++it;
            }
            next.complete_=RowReceipt{group.summary,receipt};
        }
        for(const auto& row:group.rows){
            if(!complete&&next.complete_&&!next.rows_.count(row.objective_id))next.complete_.reset();
            next.rows_[row.objective_id].Merge(row,receipt);
        }
        if(next.rows_.size()>GWL_MAX_OBJECTIVES)return false;
        *this=std::move(next);return true;
    }
    void EndDemand(){
        if(deadline_)deadline_->receipt.context={};
        if(complete_)complete_->receipt.context={};
        for(auto& entry:rows_){
            entry.second.receipt.context={};
            for(auto& field:entry.second.fields)field.context={};
        }
    }
    // Daily and weekly chests require the account endpoint. For Special,
    // exact metadata and rewards may already be present for every member.
    std::optional<int64_t> SpecialCoverage(const Fence& fence,const Period& api,int64_t now,uint64_t credentials)const{
        if(!complete_||!deadline_||credentials_!=credentials||account_!=fence.account||
           end_<=now||end_!=fence.epochs[2]||complete_->row.group!=GWL_VAULT_SPECIAL||
           complete_->row.objective_count!=rows_.size())return {};
        auto oldest=now;
        const auto fresh=[&](const LiveDemand::Receipt& receipt){
            const auto stamp=receipt.stamp/RefreshEngine::MicrosPerSecond;
            oldest=std::min(oldest,stamp);
            return RefreshEngine::InGameFresh(stamp,now);
        };
        if(!fresh(complete_->receipt)||!fresh(deadline_->receipt))return {};
        for(const auto& [id,row]:rows_){
            if(!fresh(row.receipt)||!std::all_of(row.fields.begin(),row.fields.end(),fresh))return {};
            if(!fence.eligible[2]||std::none_of(api.objectives.begin(),api.objectives.end(),[&](const auto& o){
                return o.id==id&&o.rewardKnown&&o.metadataKnown;
            }))return {};
        }
        return oldest;
    }
    // Called after period and credential qualification. A newer API
    // membership may replace the list without erasing newer row fields.
    std::optional<IndependentGroup> Select(std::optional<IndependentGroup> group,const Period& api)const{
        if(!group||api.apiObservedUs<=0)return group;
        const auto wins=[&](const auto& receipt){
            return !RefreshEngine::PreferInGame(receipt.stamp,api.apiObservedUs);
        };
        const bool replace=complete_&&wins(complete_->receipt);
        auto& rows=group->rows;
        rows.erase(std::remove_if(rows.begin(),rows.end(),[&](auto& row){
            const auto& evidence=rows_.at(row.objective_id);
            const auto match=std::find_if(api.objectives.begin(),api.objectives.end(),
                [&](const auto& o){return row.objective_id==o.id;});
            if(match==api.objectives.end())return wins(evidence.receipt);
            const auto& stamps=evidence.fields;
            if(match->requiredKnown&&wins(stamps[0])){
                if(row.required.state==GWL_VALUE_KNOWN&&match->progress_complete!=row.required.value)return true;
                row.required={};
            }
            if(match->progressKnown&&wins(stamps[1]))row.progress={};
            if(match->requiredKnown&&match->progressKnown&&wins(stamps[2]))row.completed={};
            if(match->claimKnown&&wins(stamps[3]))row.claimed={};
            return replace&&wins(evidence.receipt);
        }),rows.end());
        if(replace||rows.size()!=group->summary.objective_count)
            group->summary.membership=rows.empty()?GWL_VAULT_MEMBERSHIP_UNKNOWN:GWL_VAULT_MEMBERSHIP_PARTIAL;
        group->summary.objective_count=static_cast<uint32_t>(rows.size());
        if(rows.empty()&&deadline_&&wins(deadline_->receipt))return {};
        return group;
    }
    std::optional<IndependentGroup> Display(const Fence& fence,size_t index,int64_t now,uint64_t credentials)const{
        if(!deadline_||account_!=fence.account||credentials_!=credentials||index>=3||end_<=now||
           deadline_->row.group!=GWL_VAULT_DAILY+index)return {};
        IndependentGroup out;
        out.summary=complete_?complete_->row:deadline_->row;
        for(const auto& entry:rows_)out.rows.push_back(entry.second.row);
        if(!complete_)out.summary.membership=out.rows.empty()?GWL_VAULT_MEMBERSHIP_UNKNOWN:GWL_VAULT_MEMBERSHIP_PARTIAL;
        out.summary.objective_count=static_cast<uint32_t>(out.rows.size());
        return out;
    }
    std::optional<IndependentGroup> Current(const Fence& fence,size_t index,int64_t now,
                    const GWL_Context& context,Clock::time_point steady)const{
        if(index>=3||!end_||account_!=fence.account||credentials_!=context.credential_generation)return {};
        IndependentGroup out;
        const bool complete=complete_&&RowCurrent(*complete_,fence,index,now,context,steady);
        if(complete)out.summary=complete_->row;
        for(const auto& [id,row]:rows_)
            if(RowCurrent(row,fence,index,now,context,steady))out.rows.push_back(row.CurrentFields(context,steady));
        if(!complete||out.rows.size()!=out.summary.objective_count){
            const bool deadline=deadline_&&RowCurrent(*deadline_,fence,index,now,context,steady);
            if(out.rows.empty()&&!deadline)return {};
            out.summary={};
            out.summary.group=GWL_VAULT_DAILY+static_cast<uint32_t>(index);
            out.summary.membership=out.rows.empty()?GWL_VAULT_MEMBERSHIP_UNKNOWN:GWL_VAULT_MEMBERSHIP_PARTIAL;
            out.summary.period_end_unix_ms=deadline?deadline_->row.period_end_unix_ms:out.rows.front().period_end_unix_ms;
        }
        out.summary.objective_count=static_cast<uint32_t>(out.rows.size());
        return out;
    }
};
inline bool MatchesObjective(const GWL_VaultObservation& row,const Objective& objective){
    if(row.objective_id!=objective.id)return false;
    const auto target=Live::ObservedValue(row.required);
    return !target||(objective.requiredKnown&&objective.progress_complete>0&&
                    objective.progress_complete==*target);
}
inline bool IsSubsetOfApi(const IndependentGroup& group,const Period& api){
    return std::all_of(group.rows.begin(),group.rows.end(),[&](const auto& row){
        return std::any_of(api.objectives.begin(),api.objectives.end(),[&](const auto& o){return MatchesObjective(row,o);});
    });
}
inline bool SameMembership(const IndependentGroup& group,const Period& api){
    return group.rows.size()==api.objectives.size()&&IsSubsetOfApi(group,api);
}
inline bool ApiPeriodCompatible(const IndependentGroup& group,const Fence& fence,size_t index){
    return index<2|| (ExpectedEnd(fence,index)>0&&ExpectedEnd(fence,index)==IndependentEnd(group,fence,index));
}
// Known current fields replace older evidence in either direction. An unknown
// claim cannot manufacture a false claim; contradictory older positive claim
// evidence is retired only when current observed progress disproves it.
inline bool ReconcileProgress(Objective& o,std::optional<uint32_t> progress,std::optional<bool> claimed){
    const auto before=std::make_tuple(o.progress_current,o.progressKnown,o.claimed,o.claimKnown,o.liveProgress,o.liveClaim);
    if(progress){o.progress_current=*progress;o.progressKnown=true;o.liveProgress=true;}
    if(claimed){o.claimed=*claimed;o.claimKnown=true;o.liveClaim=true;}
    else if(progress&&o.claimed&&o.requiredKnown&&!o.isDone()){
        o.claimed=false;o.claimKnown=false;o.liveClaim=false;
    }
    return before!=std::make_tuple(o.progress_current,o.progressKnown,o.claimed,o.claimKnown,o.liveProgress,o.liveClaim);
}
// API display validity is not legacy expected-objective overlay admission.
// The caller retains API authorization and rollover qualification.
inline bool ReminderPeriodCurrent(bool admitted,int64_t end,int64_t now){
    return admitted&&end>now;
}
inline bool ReminderObjective(const Objective& o){
    return o.id&&o.metadataKnown&&o.progressKnown&&o.requiredKnown&&
        o.progress_complete>0&&!(o.claimKnown&&o.claimed)&&!o.isDone();
}
// Metadata can be obtained from the exact public ID even when private API
// membership is obsolete. Account progress and chest never use that shortcut.
template<class Resolve>
void ReconcileIndependent(Period& display,const Period& api,const IndependentGroup& group,
        const Fence& fence,size_t index,int64_t now,bool apiCurrent,Resolve&& resolve){
    if(!IndependentCurrent(group,fence,index,now))return;
    const bool complete=IndependentComplete(group,now);
    const bool periodCompatible=apiCurrent&&ApiPeriodCompatible(group,fence,index);
    if(group.summary.membership==GWL_VAULT_MEMBERSHIP_UNKNOWN){
        // Deadline-only evidence neither supplies nor contradicts membership.
        display=periodCompatible?api:Period{};
        if(periodCompatible)display.verifiedEmpty=display.objectives.empty();
        else {display.membershipPartial=true;display.chestUnknown=index<2;}
        return;
    }
    const bool compatible=periodCompatible&&(complete?SameMembership(group,api):IsSubsetOfApi(group,api));
    // Complete Live membership owns the display list. API group-level
    // chest evidence requires compatible membership; matching row fields
    // may still supplement Live when other objective IDs differ.
    display=periodCompatible?api:Period{};
    if(complete)display.objectives.clear();
    if(!compatible){
        // No API chest or prior-period reward fact can qualify a different
        // group membership. Keep partial fallback rows independently.
        display.meta_progress_current=display.meta_progress_complete=display.meta_reward_astral=0;
        display.meta_reward_claimed=false;
    }
    display.verifiedEmpty=complete&&group.rows.empty();
    display.membershipPartial=!complete&&!compatible;
    display.chestUnknown=index<2&&!compatible;
    display.liveMembership=true;
    for(const auto& row:group.rows){
        const auto meta=std::find_if(api.objectives.begin(),api.objectives.end(),[&](const auto& o){return o.id==row.objective_id;});
        const auto target=Live::ObservedValue(row.required);
        const bool fieldFallback=periodCompatible&&meta!=api.objectives.end()&&MatchesObjective(row,*meta);
        Objective o;
        o.id=row.objective_id;
        o.metadataKnown=meta!=api.objectives.end()&&meta->metadataKnown&&!meta->title.empty();
        o.title=o.metadataKnown?meta->title:"Objective "+std::to_string(o.id);
        o.track=o.metadataKnown?meta->track:std::string{};
        o.rewardKnown=meta!=api.objectives.end()&&meta->rewardKnown;
        if(o.rewardKnown)o.acclaim=meta->acclaim;
        if(fieldFallback){
            o.requiredKnown=meta->requiredKnown;o.progress_complete=meta->progress_complete;
            o.progressKnown=meta->progressKnown;o.progress_current=meta->progress_current;
            o.claimKnown=meta->claimKnown;o.claimed=meta->claimed;
        }else{o.requiredKnown=false;o.progressKnown=false;o.claimKnown=false;}
        if(target){o.progress_complete=*target;o.requiredKnown=true;}
        ReconcileProgress(o,Live::ObservedValue(row.progress),Live::ObservedFlag(row.claimed));
        o.observedCompletion=Live::ObservedFlag(row.completed);
        o.liveOnly=!fieldFallback;o.liveObserved=true;
        resolve(o);
        auto existing=std::find_if(display.objectives.begin(),display.objectives.end(),[&](const auto& x){return x.id==o.id;});
        if(existing==display.objectives.end())display.objectives.push_back(std::move(o));
        else *existing=std::move(o);
    }
    // Native order is not UI order. Preserve applicable API ordering, then
    // give independent additional IDs a deterministic order.
    if(complete||!compatible){
        auto order=[&](uint32_t id){
            const auto it=periodCompatible?std::find_if(api.objectives.begin(),api.objectives.end(),[&](const auto& o){return o.id==id;}):api.objectives.end();
            return std::make_pair(static_cast<size_t>(it-api.objectives.begin()),id);
        };
        std::sort(display.objectives.begin(),display.objectives.end(),[&](const auto& a,const auto& b){return order(a.id)<order(b.id);});
    }
}
// Shared display and reminder coverage. A deadline contributes a countdown,
// never membership or automatic alarm admission by itself. API display and
// API authorization remain separate (a retained denied snapshot may display).
struct GroupDisplayCoverage {
    int64_t end=0;
    bool admitted=false,complete=false,liveDeadline=false;
};
template<class Resolve>
GroupDisplayCoverage ProjectDisplay(Period& display,const Period& api,
        const std::optional<IndependentGroup>& group,const Fence& fence,size_t index,
        int64_t now,bool apiDisplay,bool apiCurrent,Resolve&& resolve){
    display=apiDisplay?api:Period{};
    if(apiDisplay)display.verifiedEmpty=display.objectives.empty();
    GroupDisplayCoverage out;
    out.end=ExpectedEnd(fence,index);
    out.admitted=ReminderPeriodCurrent(apiDisplay&&apiCurrent,out.end,now);
    out.complete=out.admitted;
    if(group&&IndependentCurrent(*group,fence,index,now)){
        const bool membership=group->summary.membership!=GWL_VAULT_MEMBERSHIP_UNKNOWN;
        ReconcileIndependent(display,api,*group,fence,index,now,
            membership?apiCurrent:apiDisplay,resolve);
        out.end=IndependentEnd(*group,fence,index);
        out.liveDeadline=true;
        out.admitted=membership||(apiDisplay&&apiCurrent&&ApiPeriodCompatible(*group,fence,index));
        out.complete=out.admitted&&!display.membershipPartial;
    }
    for(auto& objective:display.objectives)resolve(objective);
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
           !r.required.value||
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
        if(it==progress.end()||counts[objective.id]!=1||!objective.requiredKnown||
           objective.progress_complete<=0||it->second.required!=objective.progress_complete)continue;
        const auto& value=it->second;
        changed=ReconcileProgress(objective,value.current,
            value.claimKnown?std::optional<bool>(value.claimed):std::nullopt)||changed;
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
           it->second.required==objective.progress_complete)anchored=true;
    }
    if(!anchored)return false;
    bool changed=false;
    for(const auto& [key,value]:progress){
        if(key.first!=group||!key.second||ids.count(key.second)||!value.claimKnown||
           !value.required||value.current>value.required||
           (value.claimed&&value.current!=value.required))continue;
        Objective o;
        o.id=key.second;o.progress_complete=value.required;
        o.progressKnown=false;o.claimKnown=false;
        ReconcileProgress(o,value.current,std::optional<bool>(value.claimed));
        o.liveOnly=true;o.liveObserved=true;o.rewardKnown=false;o.metadataKnown=false;
        o.title="Objective "+std::to_string(o.id)+" - ID not resolved by API yet";
        resolve(o);
        period.objectives.push_back(std::move(o));ids.insert(key.second);changed=true;
    }
    return changed;
}
}
