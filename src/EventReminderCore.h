#pragma once
// Session-only reminder state. Host render owns all ordinary operations;
// unload may clear it only after the existing callback gate has drained.
#include <algorithm>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace AlterEgo::EventReminder {
inline constexpr int64_t Lead=600, SnoozeDelay=300;
struct Occurrence {
    std::string label,map,waypoint;
    int64_t start=0,verified=0;
};
enum class Phase { Pending, Visible, Snoozed };
struct Record {
    Occurrence event;
    Phase phase=Phase::Pending;
    int64_t snoozeUntil=0;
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
    auto Find(const std::string& label,int64_t start){
        return std::find_if(records_.begin(),records_.end(),[&](const Record& r){
            return r.event.label==label&&r.event.start==start;
        });
    }
public:
    bool Empty()const noexcept{return records_.empty();}
    const std::vector<Record>& Records()const noexcept{return records_;}
    bool Has(const std::string& label,int64_t start)const{
        return std::any_of(records_.begin(),records_.end(),[&](const Record& r){
            return r.event.label==label&&r.event.start==start;
        });
    }
    bool Add(Occurrence event,int64_t now){
        if(!accepting_||now<=0||event.label.empty()||event.verified<=0||
           event.start<=now||event.start%60!=0||event.start-now>86400||Has(event.label,event.start))return false;
        records_.push_back({std::move(event)});
        return true;
    }
    bool Cancel(const std::string& label,int64_t start){
        auto it=Find(label,start);if(it==records_.end())return false;
        records_.erase(it);return true;
    }
    bool Snooze(const std::string& label,int64_t start,int64_t now,int64_t monotonic){
        auto it=Find(label,start);
        if(!accepting_||it==records_.end()||it->phase!=Phase::Visible||
           now<=0||start<=now||start-now<=SnoozeDelay||
           monotonic>std::numeric_limits<int64_t>::max()-SnoozeDelay)return false;
        it->phase=Phase::Snoozed;it->snoozeUntil=monotonic+SnoozeDelay;return true;
    }
    void DismissVisible(){
        records_.erase(std::remove_if(records_.begin(),records_.end(),[](const Record& r){
            return r.phase==Phase::Visible;
        }),records_.end());
    }
    template<class Qualified> void Reconcile(Qualified qualified){
        records_.erase(std::remove_if(records_.begin(),records_.end(),[&](Record& r){
            return !qualified(r);
        }),records_.end());
    }
    template<class Deliver> void Tick(int64_t now,int64_t monotonic,Deliver deliver){
        if(!accepting_||now<=0)return;
        records_.erase(std::remove_if(records_.begin(),records_.end(),[&](const Record& r){
            return r.event.start<=now;
        }),records_.end());
        for(auto& r:records_){
            if((r.phase==Phase::Pending&&r.event.start-now<=Lead)||
               (r.phase==Phase::Snoozed&&monotonic>=r.snoozeUntil)){
                // Admission precedes the platform adapter; failed audio
                // does not cause repeated delivery or lose visual state.
                r.phase=Phase::Visible;
                deliver();
            }
        }
    }
    void Shutdown() noexcept{accepting_=false;records_.clear();}
    void StartSession() noexcept{records_.clear();accepting_=true;}
};
}
