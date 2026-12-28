#pragma once
#include "EventReminderCore.h"
#include "VaultAutoAlarmCore.h"
#include "UntrustedInput.h"
#include "WikiEventInterpreter.h"
#include <set>

namespace AlterEgo::EventReminder {
inline constexpr const char* PreferenceKey="event_reminders_v1";
using Json=nlohmann::json;
inline Json Encode(const State& state){
    Json records=Json::array();
    for(const auto& r:state.Records()){
        Json bindings=Json::array();
        for(const auto& b:r.manualObjectives)bindings.push_back({{"account",b.account},{"objective",b.objective},{"period",b.period},{"end",b.end}});
        records.push_back({{"manual_objectives",std::move(bindings)},{"standalone",r.standalone},{"label",r.event.label},{"map",r.event.map},{"waypoint",r.event.waypoint},
            {"start",r.event.start},{"verified",r.event.verified},
            {"phase",r.phase==Phase::Pending?"pending":r.phase==Phase::Visible?"visible":r.phase==Phase::Snoozed?"snoozed":"dismissed"},
            {"snooze_utc",r.snoozeUntilUtc},{"automatic_account",r.automaticAccount},
            {"urgent_delivered",r.urgentDelivered},{"snooze_duration",r.snoozeDuration},
            {"automatic_objective",r.automaticObjective},{"automatic_period",r.automaticPeriod},{"automatic_end",r.automaticEnd}});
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
// A restored visible reminder does not replay initial delivery; an unconsumed
// five-minute warning remains eligible.
inline bool Decode(State& state,const Json& records,int64_t utc,int64_t monotonic){
    if(!records.is_array()||records.size()>4096||utc<=0||
       monotonic>INT64_MAX-MaxSnoozeDelay)throw std::runtime_error("Invalid event reminder preferences");
    std::vector<Record> restored;std::set<std::pair<std::string,int64_t>> identities;bool removedBinding=false;
    for(const auto& v:records){
        if(!v.is_object())throw std::runtime_error("Invalid event reminder record");
        Record r;
        r.event.label=v.at("label").get<std::string>();
        r.event.map=v.at("map").get<std::string>();
        r.event.waypoint=v.at("waypoint").get<std::string>();
        r.event.start=DurableInteger(v.at("start"));r.event.verified=DurableInteger(v.at("verified"));
        r.snoozeUntilUtc=DurableInteger(v.at("snooze_utc"));
        r.automaticAccount=v.value("automatic_account",std::string{});
        r.autoAdmitted=r.automaticAccount.empty();
        const auto objective=DurableInteger(v.value("automatic_objective",Json(0)));
        const auto period=DurableInteger(v.value("automatic_period",Json(0)));
        r.automaticEnd=DurableInteger(v.value("automatic_end",Json(0)));
        if(objective>UINT32_MAX||period>2||(objective==0)!=(r.automaticEnd==0)||
           (objective!=0&&(r.automaticAccount.empty()||r.automaticEnd<=r.event.start)))
            throw std::runtime_error("Invalid automatic reminder identity");
        r.automaticObjective=static_cast<uint32_t>(objective);r.automaticPeriod=static_cast<uint32_t>(period);
        const auto bindings=v.value("manual_objectives",Json::array());
        if(!bindings.is_array()||bindings.size()>4096)throw std::runtime_error("Invalid manual reminder identities");
        for(const auto& row:bindings){
            ObjectiveBinding b;
            b.account=row.at("account").get<std::string>();
            const auto id=DurableInteger(row.at("objective")),p=DurableInteger(row.at("period"));
            b.end=DurableInteger(row.at("end"));
            if(id>UINT32_MAX||p>2||b.account.size()>1024||b.end<=r.event.start)throw std::runtime_error("Invalid manual reminder identity");
            b.objective=static_cast<uint32_t>(id);b.period=static_cast<uint32_t>(p);
            if(!b.Valid()||std::find(r.manualObjectives.begin(),r.manualObjectives.end(),b)!=r.manualObjectives.end())throw std::runtime_error("Invalid manual reminder identity");
            r.manualObjectives.push_back(std::move(b));
        }
        if(v.contains("standalone")&&!v.at("standalone").is_boolean())throw std::runtime_error("Invalid standalone reminder flag");
        r.standalone=v.value("standalone",r.automaticAccount.empty()&&r.manualObjectives.empty());
        if(!r.standalone&&r.manualObjectives.empty()&&r.automaticAccount.empty())throw std::runtime_error("Missing reminder identity");
        if(r.ManualInterest())r.autoAdmitted=true;
        // Legacy records had no separate five-minute alert. A restored
        // visible occurrence can receive that new warning once, if due.
        if(v.contains("urgent_delivered")&&!v.at("urgent_delivered").is_boolean())
            throw std::runtime_error("Invalid urgent reminder delivery flag");
        r.urgentDelivered=v.value("urgent_delivered",false);
        const auto phase=v.at("phase").get<std::string>();
        if(phase=="pending")r.phase=Phase::Pending;
        else if(phase=="visible")r.phase=Phase::Visible;
        else if(phase=="snoozed")r.phase=Phase::Snoozed;
        else if(phase=="dismissed")r.phase=Phase::Dismissed;
        else throw std::runtime_error("Invalid event reminder phase");
        r.snoozeDuration=DurableInteger(v.value("snooze_duration",Json(r.phase==Phase::Snoozed?SnoozeDelay:0)));
        if(r.event.label.empty()||r.event.label.size()>1024||r.event.map.size()>1024||
           r.automaticAccount.size()>1024||r.event.waypoint.size()>128||(!r.event.waypoint.empty()&&!WikiEvents::DecodeLocation(r.event.waypoint))||
           !r.event.start||r.event.start%60||!r.event.verified||
           !identities.emplace(r.event.label,r.event.start).second||
           (r.phase==Phase::Snoozed?(r.snoozeUntilUtc<=0||r.event.start>INT64_MAX-600||r.snoozeUntilUtc>r.event.start+600||r.snoozeDuration<=0||r.snoozeDuration>MaxSnoozeDelay):r.snoozeUntilUtc!=0||r.snoozeDuration!=0))
            throw std::runtime_error("Invalid event reminder evidence");
        if(r.event.start<=utc&&(r.phase==Phase::Pending||r.phase==Phase::Dismissed||
           (!r.automaticAccount.empty()&&!r.automaticObjective)))continue;
        const auto before=r.manualObjectives.size();
        r.manualObjectives.erase(std::remove_if(r.manualObjectives.begin(),r.manualObjectives.end(),[&](const auto& b){return b.end<=utc;}),r.manualObjectives.end());
        removedBinding|=before!=r.manualObjectives.size();
        if(r.automaticEnd&&r.automaticEnd<=utc){r.ClearAutomatic();removedBinding=true;}
        if(!r.ManualInterest()&&r.automaticAccount.empty())continue;
        r.autoAdmitted=r.ManualInterest();
        // An elapsed snooze is due on the first tick. Rebase remaining time
        // onto the new process clock; a wall-clock rollback cannot extend it
        // beyond the original snooze duration.
        if(r.phase==Phase::Snoozed)
            r.snoozeUntil=monotonic+std::clamp<int64_t>(r.snoozeUntilUtc-utc,0,r.snoozeDuration);
        restored.push_back(std::move(r));
    }
    const bool pruned=removedBinding||restored.size()!=records.size();
    state.Restore(std::move(restored));return pruned;
}
inline constexpr const char* AutoPreferenceKey="vault_auto_alarm_v1";
inline Json EncodeAuto(const VaultAutoAlarm::Policy& policy){
    Json keys=Json::array();
    for(const auto& k:policy.Suppressed())
        keys.push_back({{"account",k.account},{"label",k.label},{"objective",k.objective},{"period",k.period},{"end",k.end}});
    return {{"enabled",policy.enabled},{"suppressed",std::move(keys)}};
}
inline bool DecodeAuto(VaultAutoAlarm::Policy& policy,const Json& value,int64_t now){
    if(!value.is_object()||!value.at("enabled").is_boolean())throw std::runtime_error("Invalid auto alarm preference");
    const bool enabled=value.at("enabled").get<bool>();
    const auto& rows=value.at("suppressed");
    if(!rows.is_array()||rows.size()>4096)throw std::runtime_error("Invalid auto alarm suppression");
    std::vector<VaultAutoAlarm::Key> keys;
    for(const auto& v:rows){
        VaultAutoAlarm::Key k;
        k.account=v.at("account").get<std::string>();k.label=v.at("label").get<std::string>();
        const auto objective=DurableInteger(v.at("objective")),period=DurableInteger(v.at("period"));
        k.end=DurableInteger(v.at("end"));
        if(k.account.empty()||k.account.size()>1024||k.label.empty()||k.label.size()>1024||
           objective<=0||objective>UINT32_MAX||period>2||k.end<=0)
            throw std::runtime_error("Invalid auto alarm identity");
        k.objective=static_cast<uint32_t>(objective);k.period=static_cast<uint32_t>(period);
        if(k.end>now&&std::find(keys.begin(),keys.end(),k)==keys.end())keys.push_back(std::move(k));
    }
    const bool pruned=keys.size()!=rows.size();
    policy.Restore(enabled,std::move(keys));return pruned;
}
}
