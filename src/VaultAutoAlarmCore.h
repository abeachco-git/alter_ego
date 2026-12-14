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
        return std::tie(account,label,objective,period,end)==
               std::tie(o.account,o.label,o.objective,o.period,o.end);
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
        const auto allowed=[&](const Candidate& c){
            return enabled&&c.key.end>now&&c.event.start>now&&c.event.start<c.key.end&&!Suppressed(c.key);
        };
        reminders.Reconcile([&](EventReminder::Record& r){
            if(r.automaticAccount.empty())return true;
            if(!enabled||r.event.start<=now||(!account.empty()&&r.automaticAccount!=account))return false;
            r.autoAdmitted=std::any_of(current_.begin(),current_.end(),[&](const Candidate& c){
                return allowed(c)&&c.key.account==r.automaticAccount&&
                    c.event.label==r.event.label&&c.event.start==r.event.start;
            });
            // A complete current snapshot proves disappearance/completion.
            // Missing coverage suspends admission without losing saved snooze
            // or previously delivered phase. Never generate a sound from it.
            return r.autoAdmitted||!complete;
        });
        for(const auto& c:current_)if(allowed(c))
            reminders.Add(c.event,now,c.key.account);
    }
};
}
