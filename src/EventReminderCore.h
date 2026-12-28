#pragma once
// Host render owns ordinary reminder operations after startup restoration;
// unload clears only after callback drain and final persistence.
#include <algorithm>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace AlterEgo::EventReminder {
inline constexpr int64_t Lead=600, SnoozeDelay=300, UrgentLead=300, MaxSnoozeDelay=1200;
inline constexpr int MaxSnoozeOffset=10;
inline constexpr double NormalAttentionInterval=35., UrgentAttentionInterval=20.;
struct Occurrence {
    std::string label,map,waypoint; // legacy field name: exact location chat link
    int64_t start=0,verified=0;
};
enum class Phase { Pending, Visible, Snoozed, Dismissed };
// Offsets are whole minutes relative to the scheduled occurrence, not the click.
inline int MinimumSnoozeOffset(int64_t start,int64_t now){
    if(now>=start) return now-start>=600?11:int((now-start)/60+1);
    return -int(std::min<int64_t>(10,(start-now-1)/60));
}
inline int DefaultSnoozeOffset(int64_t start,int64_t now){return std::max(-5,MinimumSnoozeOffset(start,now));}
struct Record {
    Occurrence event;
    Phase phase=Phase::Pending;
    int64_t snoozeUntil=0; // session monotonic deadline
    int64_t snoozeUntilUtc=0; // durable deadline, never a process clock
    std::string automaticAccount{}; // empty means manually scheduled
    bool autoAdmitted=true; // transient; restored auto rows await qualified objective evidence
    bool urgentDelivered=false; // durable five-minute alert admission, independent of audio success
    int64_t snoozeDuration=0;
    uint32_t automaticObjective=0,automaticPeriod=0;
    int64_t automaticEnd=0;
    int selectedOffset=11; // transient; 11 means use smart default
    bool Visible()const noexcept{return autoAdmitted&&phase==Phase::Visible;}
};
inline bool ValidStarts(const std::vector<int>& starts){
    return !starts.empty()&&std::all_of(starts.begin(),starts.end(),[](int m){return m>=0&&m<1440;});
}
inline bool ContainsStart(const std::vector<int>& starts,int64_t start){
    return start>0&&start%60==0&&ValidStarts(starts)&&
        std::find(starts.begin(),starts.end(),int((start%86400)/60))!=starts.end();
}
// Missing or older evidence cannot retire an existing reminder. A newer
// qualified schedule that excludes its exact occurrence cancels it; do not
// silently retarget the user's request to a different occurrence.
inline bool Retain(Record& record,int64_t verified,const std::vector<int>& starts){
    if(verified<=record.event.verified||!ValidStarts(starts))return true;
    if(!ContainsStart(starts,record.event.start))return false;
    record.event.verified=verified;
    return true;
}
class State {
    std::vector<Record> records_;
    bool accepting_=true;
    uint64_t addedRevision_=0,mutationRevision_=0,lastTickRevision_=0;
    int64_t lastUtc_=0,lastMonotonic_=0;
    bool ticked_=false;
    auto Find(const std::string& label,int64_t start){
        return std::find_if(records_.begin(),records_.end(),[&](const Record& r){
            return r.event.label==label&&r.event.start==start;
        });
    }
public:
    bool Empty()const noexcept{return records_.empty();}
    uint64_t AddedRevision()const noexcept{return addedRevision_;}
    uint64_t MutationRevision()const noexcept{return mutationRevision_;}
    // The codec validates all records before replacing the existing session.
    void Restore(std::vector<Record> records){
        records_=std::move(records);++addedRevision_;++mutationRevision_;ticked_=false;
    }
    const std::vector<Record>& Records()const noexcept{return records_;}
    // Stacked notifications share one frame; the earliest currently visible
    // occurrence controls urgency. Pending, snoozed and expired rows do not.
    bool UrgentVisible(int64_t now)const noexcept{
        return now>0&&std::any_of(records_.begin(),records_.end(),[&](const Record& r){
            return r.Visible()&&r.event.start>now&&r.event.start-now<=UrgentLead;
        });
    }
    bool Has(const std::string& label,int64_t start)const{
        return std::any_of(records_.begin(),records_.end(),[&](const Record& r){
            return r.event.label==label&&r.event.start==start&&r.phase!=Phase::Dismissed;
        });
    }
    bool Add(Occurrence event,int64_t now,const std::string& automaticAccount={},uint32_t objective=0,uint32_t period=0,int64_t end=0){
        if(!accepting_||now<=0||event.label.empty()||event.verified<=0||
           event.start<=now||event.start%60!=0||event.start-now>86400+Lead)return false;
        auto existing=Find(event.label,event.start);
        if(existing!=records_.end()){
            if(existing->phase!=Phase::Dismissed||!automaticAccount.empty())return false;
            records_.erase(existing);
        }
        Record record{std::move(event),Phase::Pending,0,0,automaticAccount};
        record.automaticObjective=objective;record.automaticPeriod=period;record.automaticEnd=end;
        records_.push_back(std::move(record));++addedRevision_;++mutationRevision_;
        return true;
    }
    bool Cancel(const std::string& label,int64_t start){
        auto it=Find(label,start);if(it==records_.end())return false;
        records_.erase(it);++mutationRevision_;return true;
    }
    int SnoozeOffset(const Record& r,int64_t now)const {
        return r.selectedOffset==11?DefaultSnoozeOffset(r.event.start,now):
            std::max(r.selectedOffset,MinimumSnoozeOffset(r.event.start,now));
    }
    void SelectOffset(const std::string& label,int64_t start,int offset){
        auto it=Find(label,start);if(it!=records_.end())it->selectedOffset=offset;
    }
    bool Snooze(const std::string& label,int64_t start,int64_t now,int64_t monotonic,int offset){
        auto it=Find(label,start);
        if(!accepting_||it==records_.end()||!it->Visible()||now<=0||
           offset<MinimumSnoozeOffset(start,now)||offset>MaxSnoozeOffset||offset< -10||
           start>INT64_MAX-600)return false;
        const auto target=start+offset*60;
        const auto delay=target-now;
        if(delay<=0||delay>MaxSnoozeDelay||monotonic>INT64_MAX-delay)return false;
        it->phase=Phase::Snoozed;it->snoozeUntil=monotonic+delay;
        it->snoozeUntilUtc=target;it->snoozeDuration=delay;it->selectedOffset=11;
        ++mutationRevision_;return true;
    }
    bool Dismiss(const std::string& label,int64_t start,int64_t now){
        auto it=Find(label,start);if(it==records_.end())return false;
        if(start>now){
            it->phase=Phase::Dismissed;it->snoozeUntil=it->snoozeUntilUtc=it->snoozeDuration=0;
        }else records_.erase(it);
        ++mutationRevision_;return true;
    }
    void DismissVisible(int64_t now){
        for(size_t i=0;i<records_.size();){
            if(!records_[i].Visible()){++i;continue;}
            const auto event=records_[i].event;
            Dismiss(event.label,event.start,now);
            if(i<records_.size()&&records_[i].phase==Phase::Dismissed)++i;
        }
    }
    template<class Qualified> void Reconcile(Qualified qualified){
        const auto previous=records_.size();bool changed=false;
        records_.erase(std::remove_if(records_.begin(),records_.end(),[&](Record& r){
            const auto verified=r.event.verified, end=r.automaticEnd;
            const bool hadLink=!r.event.waypoint.empty(),admitted=r.autoAdmitted;
            const bool keep=qualified(r);
            changed|=end!=r.automaticEnd||verified!=r.event.verified||hadLink!=!r.event.waypoint.empty()||admitted!=r.autoAdmitted;
            return !keep;
        }),records_.end());
        if(changed||records_.size()!=previous)++mutationRevision_;
    }
    template<class Deliver> void Tick(int64_t now,int64_t monotonic,Deliver deliver){
        if(!accepting_||now<=0)return;
        // Both clocks are sampled in whole seconds. A new reminder, snooze,
        // schedule reconciliation or either clock changing must re-admit work.
        if(ticked_&&lastUtc_==now&&lastMonotonic_==monotonic&&lastTickRevision_==mutationRevision_)return;
        const auto previous=records_.size();
        records_.erase(std::remove_if(records_.begin(),records_.end(),[&](const Record& r){
            return r.event.start<=now&&(r.phase==Phase::Pending||r.phase==Phase::Dismissed);
        }),records_.end());
        if(records_.size()!=previous)++mutationRevision_;
        for(auto& r:records_){
            if(!r.autoAdmitted)continue;
            const bool reveal=(r.phase==Phase::Pending&&r.event.start-now<=Lead)||
                (r.phase==Phase::Snoozed&&monotonic>=r.snoozeUntil);
            if(reveal){
                r.phase=Phase::Visible;r.snoozeUntil=0;r.snoozeUntilUtc=0;r.snoozeDuration=0;
            }
            // A visible occurrence receives exactly one five-minute warning.
            // Late initial admission or snooze expiry coalesces both reasons
            // into one delivery. A still-snoozed row remains silent.
            const bool urgent=r.Visible()&&!r.urgentDelivered&&r.event.start>now&&r.event.start-now<=UrgentLead;
            if(r.event.start<=now&&!r.urgentDelivered){r.urgentDelivered=true;++mutationRevision_;}
            if(urgent)r.urgentDelivered=true;
            if(reveal||urgent){
                // Admission precedes the platform adapter; disabled/failed
                // audio must not replay every frame or after a restart.
                ++mutationRevision_;deliver();
            }
        }
        ticked_=true;lastUtc_=now;lastMonotonic_=monotonic;lastTickRevision_=mutationRevision_;
    }
    void Shutdown() noexcept{accepting_=false;records_.clear();++addedRevision_;++mutationRevision_;ticked_=false;}
    void StartSession() noexcept{records_.clear();accepting_=true;++addedRevision_;++mutationRevision_;ticked_=false;}
};
}
