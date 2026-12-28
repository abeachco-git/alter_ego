#pragma once
#include "EventReminderCore.h"
#include <tuple>

namespace AlterEgo::VaultAutoAlarm {
// Suppression survives recurrence, reload and a global off/on toggle, but
// expires with the exact objective period. Different accounts are independent.
struct Key {
    std::string account,label;
    uint32_t objective=0,period=0;
    int64_t end=0;
    bool operator==(const Key& o)const{
        return label==o.label&&EventReminder::ObjectiveBinding{account,objective,period,end}==
               EventReminder::ObjectiveBinding{o.account,o.objective,o.period,o.end};
    }
};
struct Candidate {Key key;EventReminder::Occurrence event;};
class Policy {
    std::vector<Key> suppressed_;
    std::vector<Candidate> current_;
    uint64_t revision_=0;
public:
    bool enabled=false;
    uint64_t Revision()const noexcept{return revision_;}
    const std::vector<Key>& Suppressed()const noexcept{return suppressed_;}
    void Restore(bool value,std::vector<Key> keys){
        enabled=value;suppressed_=std::move(keys);current_.clear();++revision_;
    }
    bool Suppressed(const Key& key)const{
        return std::find(suppressed_.begin(),suppressed_.end(),key)!=suppressed_.end();
    }
    void SetSuppressed(const std::string& label,bool off){
        for(const auto& c:current_)if(c.key.label==label){
            auto it=std::find(suppressed_.begin(),suppressed_.end(),c.key);
            if(off&&it==suppressed_.end()){suppressed_.push_back(c.key);++revision_;}
            else if(!off&&it!=suppressed_.end()){suppressed_.erase(it);++revision_;}
        }
    }
    void SetSuppressed(const Key& key,bool off){
        auto it=std::find(suppressed_.begin(),suppressed_.end(),key);
        if(off&&it==suppressed_.end()){suppressed_.push_back(key);++revision_;}
        else if(!off&&it!=suppressed_.end()){suppressed_.erase(it);++revision_;}
    }
    void Disarm(const EventReminder::Record& r){
        for(const auto& b:r.manualObjectives)SetSuppressed({b.account,r.event.label,b.objective,b.period,b.end},true);
        if(!r.automaticObjective){if(r.manualObjectives.empty())SetSuppressed(r.event.label,true);return;}
        const Key key{r.automaticAccount,r.event.label,r.automaticObjective,r.automaticPeriod,r.automaticEnd};
        if(!Suppressed(key)){suppressed_.push_back(key);++revision_;}
    }
    // Only caller-qualified current objective snapshots supply candidates.
    // No alarm is inferred from absent or stale period coverage.
    void Sync(EventReminder::State& reminders,std::vector<Candidate> candidates,int64_t now,
              const std::string& account={},bool complete=true){
        if(now<=0)return;
        const auto before=suppressed_.size();
        suppressed_.erase(std::remove_if(suppressed_.begin(),suppressed_.end(),
            [&](const Key& k){return k.end<=now;}),suppressed_.end());
        if(before!=suppressed_.size())++revision_;
        current_=std::move(candidates);
        const auto allowedKey=[&](const Candidate& c){
            return enabled&&c.key.end>now&&!Suppressed(c.key);
        };
        const auto allowed=[&](const Candidate& c){
            return allowedKey(c)&&c.event.start>now&&c.event.start<c.key.end;
        };
        reminders.Reconcile([&](EventReminder::Record& r){
            if(r.automaticAccount.empty())return true;
            const auto retireAuto=[&]{
                if(!r.ManualInterest())return false;
                r.ClearAutomatic();return true;
            };
            if(!enabled||(!account.empty()&&r.automaticAccount!=account)||
               (r.automaticEnd&&r.automaticEnd<=now))return retireAuto();
            const bool past=r.event.start<=now;
            if(past&&(r.phase==EventReminder::Phase::Pending||r.phase==EventReminder::Phase::Dismissed||!r.automaticObjective))return retireAuto();
            const Key key{r.automaticAccount,r.event.label,r.automaticObjective,r.automaticPeriod,r.automaticEnd};
            if(r.automaticObjective&&Suppressed(key))return retireAuto();
            r.autoAdmitted=std::any_of(current_.begin(),current_.end(),[&](const Candidate& c){
                if(!allowedKey(c)||c.key.account!=r.automaticAccount||c.key.label!=r.event.label)return false;
                if(r.automaticObjective&&!(key==c.key))return false;
                if(!past&&c.event.start!=r.event.start)return false;
                if(!r.automaticObjective){
                    r.automaticObjective=c.key.objective;r.automaticPeriod=c.key.period;r.automaticEnd=c.key.end;
                }
                return true;
            });
            // A complete current snapshot proves disappearance/completion.
            // Missing coverage suspends admission without losing saved snooze
            // or previously delivered phase. Never generate a sound from it.
            if(!r.autoAdmitted&&complete)return retireAuto();
            if(r.ManualInterest())r.autoAdmitted=true;
            return true;
        });
        for(const auto& c:current_)if(allowed(c))
            reminders.Add(c.event,now,c.key.account,c.key.objective,c.key.period,c.key.end);
    }
};
}
