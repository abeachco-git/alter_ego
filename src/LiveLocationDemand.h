#pragma once
#include "LiveGameplayContext.h"
#include "RefreshPolicy.h"
#include "LiveAcquisition.h"
#include <map>
#include <set>
#include <vector>

namespace AlterEgo::Live {
// The continuous hover lease authorizes acquisition; a separately qualified
// roster snapshot remains useful to other eligible hovers until it expires.
// Only the host owns account and binding identity; none crosses the ABI.
class LocationDemand {
public:
    using Clock=std::chrono::steady_clock;
    struct Issued {uint64_t serial=0;};
private:
    struct Entry {CharacterIdentity::Binding binding;GWL_LocationRow row;};
    std::optional<CharacterIdentity::Address> active_,target_;
    GWL_Context context_{};
    uint64_t revision_=0,serial_=0,pending_=0;
    Clock::time_point seen_{},received_{},nextAttempt_{},demandSince_{};
    std::map<std::string,Entry> rows_;
    bool SameScope(const GameplayContext::Sample& sample,uint64_t revision)const{
        return active_&&revision_==revision&&CharacterIdentity::SameAddress(*active_,sample.address)&&
            gwl_contract::same_context(context_,sample.wire);
    }
    static bool Eligible(const CharacterIdentity::Address& target,const GameplayContext::Sample& sample){
        return target.account==sample.address.account&&target.credentialGeneration==sample.address.credentialGeneration&&
            target.binding.id>0&&target.binding.revision>0&&!target.name.empty();
    }
    bool Fresh(Clock::time_point now)const{
        return now>=received_&&now-received_<std::chrono::seconds(10);
    }
    bool Demanded(const GameplayContext::Sample& sample,uint64_t revision,Clock::time_point now)const{
        return SameScope(sample,revision)&&target_&&Eligible(*target_,sample)&&
            now>=seen_&&now-seen_<std::chrono::seconds(2);
    }
public:
    // View/hover retirement revokes unfinished work, not an accepted receipt.
    void Retire(){target_.reset();pending_=0;}
    // Security/lifecycle boundaries revoke both. Preserve the global cadence.
    void Cancel(){Retire();active_.reset();rows_.clear();}
    void Reconcile(const GameplayContext::Sample& sample,uint64_t revision,Clock::time_point now){
        if(!SameScope(sample,revision))Cancel();
        else{
            if(!Fresh(now))rows_.clear();
            if(!Demanded(sample,revision,now))Retire();
        }
    }
    void Renew(const CharacterIdentity::Address& target,const GameplayContext::Sample& sample,uint64_t revision,Clock::time_point now){
        Reconcile(sample,revision,now);
        if(!Eligible(target,sample)){Retire();return;}
        if(!active_){active_=sample.address;context_=sample.wire;revision_=revision;}
        if(!target_||!CharacterIdentity::SameAddress(*target_,target))demandSince_=now;
        target_=target;seen_=now;
    }
    std::optional<Issued> Issue(const GameplayContext::Sample& sample,uint64_t revision,Clock::time_point now){
        if(!Demanded(sample,revision,now)||now<nextAttempt_||serial_==(std::numeric_limits<uint64_t>::max)())return {};
        nextAttempt_=now+std::chrono::seconds(5);
        pending_=++serial_;
        return Issued{pending_};
    }
    bool Admits(const Issued& issued,const GameplayContext::Sample& sample,uint64_t revision,Clock::time_point now)const{
        return issued.serial&&pending_==issued.serial&&Demanded(sample,revision,now);
    }
    void Deferred(const Issued& issued,const GameplayContext::Sample& sample,uint64_t revision,Clock::time_point now){
        if(!Admits(issued,sample,revision,now))return;
        pending_=0;nextAttempt_=now+RefreshEngine::LiveBusyRetry;
    }
    // Both binding projections must agree with the acquisition's active
    // address. A removed/rebound/ambiguous row cannot gain authority from a
    // newer name mapping. Replace the whole receipt, including omissions.
    bool Publish(const Issued& issued,const GameplayContext::Sample& sample,uint64_t revision,
        const std::vector<GWL_LocationRow>& rows,const CharacterIdentity::Bindings& admitted,
        const CharacterIdentity::Bindings& current,Clock::time_point now){
        if(!Admits(issued,sample,revision,now))return false;
        pending_=0;rows_.clear();received_=now;
        if(rows.size()>GWL_MAX_ROSTER||
           !gwl_contract::location_reply(sample.wire,rows.data(),static_cast<uint32_t>(rows.size()))||
           !CharacterIdentity::AdmittedBinding(admitted,sample.address.name,sample.address.binding)||
           !CharacterIdentity::AdmittedBinding(current,sample.address.name,sample.address.binding))return false;
        for(const auto& row:rows){
            const auto binding=admitted.find(row.character);
            if(binding!=admitted.end()&&CharacterIdentity::AdmittedBinding(current,row.character,binding->second))
                rows_.emplace(row.character,Entry{binding->second,row});
        }
        return true;
    }
    std::optional<GWL_LocationRow> Lookup(const CharacterIdentity::Address& target,const GameplayContext::Sample& sample,
        uint64_t revision,Clock::time_point now)const{
        if(!SameScope(sample,revision)||!Fresh(now)||!Eligible(target,sample))return {};
        const auto it=rows_.find(target.name);
        if(it==rows_.end()||it->second.binding!=target.binding)return {};
        return it->second.row;
    }
    Continuity Diagnostic(const GameplayContext::Sample& sample,uint64_t revision,Clock::time_point now)const{
        Continuity result;const bool demand=Demanded(sample,revision,now);
        const bool published=target_&&Lookup(*target_,sample,revision,now).has_value();
        result.Add(GWL_CAP_CHARACTER_LOCATION,demand,published,published,demand&&now-demandSince_>=std::chrono::seconds(10));return result;
    }
    uint32_t Map(const CharacterIdentity::Address& target,const GameplayContext::Sample& sample,uint64_t revision,Clock::time_point now)const{
        const auto row=Lookup(target,sample,revision,now);
        return row&&row->state==GWL_LOCATION_KNOWN?row->map_id:0;
    }
    std::set<uint32_t> KnownMaps(const GameplayContext::Sample& sample,uint64_t revision,Clock::time_point now)const{
        std::set<uint32_t> result;
        if(Demanded(sample,revision,now)&&Fresh(now))
            for(const auto& [name,entry]:rows_)
                if(entry.row.state==GWL_LOCATION_KNOWN)result.insert(entry.row.map_id);
        return result;
    }
};
// Public metadata is not character evidence. Shared owner serializes this
// bounded cache and retry admission; one batch per existing worker job.
class LocationMapNames {
    using Clock=LocationDemand::Clock;
    static constexpr size_t Limit=1024;
    std::map<uint32_t,std::string> names_;
    std::map<uint32_t,Clock::time_point> retry_;
public:
    std::set<uint32_t> Claim(const std::set<uint32_t>& ids,Clock::time_point now){
        for(auto it=retry_.begin();it!=retry_.end();)
            if(now>=it->second)it=retry_.erase(it);else ++it;
        std::set<uint32_t> out;
        for(auto id:ids){
            if(!id||names_.count(id)||retry_.count(id)||retry_.size()>=Limit||out.size()>=GWL_MAX_ROSTER)continue;
            retry_.emplace(id,now+std::chrono::minutes(5));out.insert(id);
        }
        return out;
    }
    // Only work retired before network admission may release its retry claim.
    void ReleaseUnstarted(uint32_t id){retry_.erase(id);}
    void Publish(const std::set<uint32_t>& claimed,const std::map<uint32_t,std::string>& names){
        for(const auto& [id,name]:names){
            if(!claimed.count(id)||!id||name.empty()||name.size()>1024)continue;
            if(names_.size()>=Limit&&!names_.count(id))names_.erase(names_.begin());
            names_[id]=name;
        }
    }
    std::string Label(uint32_t id)const{
        if(!id)return {};
        const auto it=names_.find(id);
        return it==names_.end()?"Map "+std::to_string(id):it->second;
    }
};
}
