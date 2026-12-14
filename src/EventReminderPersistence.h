#pragma once
#include "EventReminderCore.h"
#include "UntrustedInput.h"
#include "WikiEventInterpreter.h"
#include <set>

namespace AlterEgo::EventReminder {
inline constexpr const char* PreferenceKey="event_reminders_v1";
using Json=nlohmann::json;
inline Json Encode(const State& state){
    Json records=Json::array();
    for(const auto& r:state.Records()){
        records.push_back({{"label",r.event.label},{"map",r.event.map},{"waypoint",r.event.waypoint},
            {"start",r.event.start},{"verified",r.event.verified},
            {"phase",r.phase==Phase::Pending?"pending":r.phase==Phase::Visible?"visible":"snoozed"},
            {"snooze_utc",r.snoozeUntilUtc}});
    }
    return records;
}
inline int64_t DurableInteger(const Json& v){
    if(!v.is_number_integer()||(v.is_number_unsigned()&&v.get<uint64_t>()>uint64_t(INT64_MAX)))
        throw std::runtime_error("Invalid event reminder timestamp");
    const auto n=v.get<int64_t>();
    if(n<0)throw std::runtime_error("Negative event reminder timestamp");
    return n;
}
// Restore transactionally; expired occurrences are pruned, not rescheduled.
// A previously delivered visible reminder is restored without replaying sound.
inline bool Decode(State& state,const Json& records,int64_t utc,int64_t monotonic){
    if(!records.is_array()||records.size()>4096||utc<=0||
       monotonic>INT64_MAX-SnoozeDelay)throw std::runtime_error("Invalid event reminder preferences");
    std::vector<Record> restored;std::set<std::pair<std::string,int64_t>> identities;
    for(const auto& v:records){
        if(!v.is_object())throw std::runtime_error("Invalid event reminder record");
        Record r;
        r.event.label=v.at("label").get<std::string>();
        r.event.map=v.at("map").get<std::string>();
        r.event.waypoint=v.at("waypoint").get<std::string>();
        r.event.start=DurableInteger(v.at("start"));r.event.verified=DurableInteger(v.at("verified"));
        r.snoozeUntilUtc=DurableInteger(v.at("snooze_utc"));
        const auto phase=v.at("phase").get<std::string>();
        if(phase=="pending")r.phase=Phase::Pending;
        else if(phase=="visible")r.phase=Phase::Visible;
        else if(phase=="snoozed")r.phase=Phase::Snoozed;
        else throw std::runtime_error("Invalid event reminder phase");
        if(r.event.label.empty()||r.event.label.size()>1024||r.event.map.size()>1024||
           r.event.waypoint.size()>128||(!r.event.waypoint.empty()&&!WikiEvents::DecodeLocation(r.event.waypoint))||
           !r.event.start||r.event.start%60||!r.event.verified||
           !identities.emplace(r.event.label,r.event.start).second||
           (r.phase==Phase::Snoozed?(r.snoozeUntilUtc<=0||r.snoozeUntilUtc>=r.event.start):r.snoozeUntilUtc!=0))
            throw std::runtime_error("Invalid event reminder evidence");
        if(r.event.start<=utc)continue;
        // An elapsed snooze is due on the first tick. Rebase remaining time
        // onto the new process clock; a wall-clock rollback cannot extend it
        // beyond the original five-minute snooze.
        if(r.phase==Phase::Snoozed)
            r.snoozeUntil=monotonic+std::clamp<int64_t>(r.snoozeUntilUtc-utc,0,SnoozeDelay);
        restored.push_back(std::move(r));
    }
    const bool pruned=restored.size()!=records.size();
    state.Restore(std::move(restored));return pruned;
}
}
