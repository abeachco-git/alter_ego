#include "RefreshStatusCore.h"

namespace AlterEgo::RefreshStatus {
std::string Duration(int64_t seconds){
    seconds=std::max<int64_t>(0,seconds);
    return std::to_string(seconds/60)+"m "+std::to_string(seconds%60)+"s";
}

std::string Age(int64_t stamp,int64_t now){
    if(stamp<=0)return "not available";
    if(stamp>now)return "future timestamp";
    const auto seconds=now-stamp;
    if(seconds<60)return "just now";
    if(seconds<3600)return std::to_string(seconds/60)+"m ago";
    if(seconds<86400)return std::to_string(seconds/3600)+"h ago";
    return std::to_string(seconds/86400)+"d ago";
}

const char* Reason(WaitReason reason){
    switch(reason){
    case WaitReason::Due:return "Refresh due";
    case WaitReason::ResetGrace:return "Reset propagation grace";
    case WaitReason::ActiveInterval:return "Active refresh interval";
    case WaitReason::Stagger:return "Staggered refresh";
    case WaitReason::LogoutGrace:return "Logout propagation grace";
    case WaitReason::SpecDebounce:return "Specialization change";
    case WaitReason::Retry:return "Retry cooldown";
    default:return "Current";
    }
}

const char* AccessLabel(Access access){
    switch(access){
    case Access::NoAPI:return "No API account";
    case Access::Unverified:return "Ownership unverified";
    case Access::Denied:return "Missing permission";
    default:return "Allowed";
    }
}

const char* RetainedWarning(const Scope& s,int64_t now){
    if(s.access!=Access::Allowed)return AccessLabel(s.access);
    if(s.success<=0||s.success>now)return "Unverified data";
    if(s.failed)return s.fresh?"Refresh failed (cached data retained)":"Refresh failed (cached data due)";
    return s.fresh?"":"Refresh due";
}

std::string CoverageLabel(const Aggregate& a,int64_t now){
    if(!a.count)return "No retrieval scopes";
    if(!a.newest)return "Not retrieved";
    if(a.missing)return "Incomplete retrieval";
    if(a.current==a.count&&!a.restricted)return "All scopes current";
    return "Oldest " + Age(a.oldest,now);
}

std::string FreshnessLabel(const Aggregate& a){
    if(!a.count)return "No data selected";
    if(!a.confirmed)return "Not retrieved";
    if(a.missing||a.confirmed<a.count)return "Incomplete data";
    if(a.restricted)return "Data unverified";
    return a.current==a.count?"Up to date":"Refresh due";
}

std::string RetainedFreshnessLabel(const Aggregate& a){
    const auto label=FreshnessLabel(a);
    return label=="Refresh due"?"Cached data":label;
}

std::string CompactIssue(const std::string& raw){
    std::string result;
    bool space=false;
    for(unsigned char c:raw){
        if(c=='\r'||c=='\n'||c=='\t'||c==' '){space=!result.empty();continue;}
        if(space){result+=' ';space=false;}
        result+=static_cast<char>(c);
        if(result.size()>120){
            size_t end=117;
            while(end>0&&(static_cast<unsigned char>(result[end])&0xc0)==0x80)--end;
            result.resize(end);result+="...";break;
        }
    }
    return result;
}

void AppendRosterActivity(DisplayRows& rows,const RosterNotice& notice,const std::string& visible,int64_t now){
    if(!notice.Matches(visible))return;
    const bool recent=notice.finished>0&&now>=notice.finished&&now-notice.finished<5;
    if(!notice.fetching&&!notice.failed&&!recent)return;
    std::string value=notice.fetching?"Refreshing":notice.failed?"Refresh failed":"Complete";
    if(notice.fetching&&notice.failed)value+="; prior failure";
    if(notice.failed&&!notice.notice.empty())value+="; "+CompactIssue(notice.notice);
    rows.push_back({"Character list",value,notice.failed?Tone::Warning:Tone::Normal});
}

DisplayRow ScopeRow(const std::string& label,const Scope& s,int64_t now){
    if(s.access!=Access::Allowed)return {label,AccessLabel(s.access),Tone::Warning};
    if(s.success<=0||s.success>now)return {label,"Not retrieved",Tone::Warning};
    if(!s.fresh)return {label,Age(s.success,now)+" (due)",Tone::Warning};
    return {label,s.periodComplete?"Complete":Age(s.success,now)};
}

DisplayRow GroupRow(const std::string& label,const Aggregate& a,int64_t now,FreshnessStyle style){
    const bool current=a.count&&a.current==a.count&&!a.missing;
    std::string value=FreshnessLabel(a);
    if(current&&!a.sessionBound&&now&&a.oldest)value=a.oldest==a.newest?Age(a.oldest,now):"Oldest "+Age(a.oldest,now);
    return {label,value,style==FreshnessStyle::Retained?FreshnessTone(a,style):(current?Tone::Normal:Tone::Warning)};
}

DisplayRows ActivityRows(const Aggregate& a,int64_t now,bool idle){
    DisplayRows rows;
    if(a.count)rows.push_back({"Automatic refresh",a.automatic==a.count?"Enabled":a.automatic?"Partially enabled":"Off"});
    if(a.working||a.queued){
        if(a.working)rows.push_back({"Active retrievals",std::to_string(a.working)});
        if(a.queued)rows.push_back({"Queued retrievals",std::to_string(a.queued)});
    }else if(idle&&a.nextEligible>now)
        rows.push_back({"Next eligible",Duration(a.nextEligible-now)});
    if(a.failed)rows.push_back({"Failed retrievals",std::to_string(a.failed),Tone::Warning});
    if(a.restricted)rows.push_back({"Unavailable datasets",std::to_string(a.restricted),Tone::Warning});
    return rows;
}

std::string StatusLabel(Kind kind,int64_t now,int64_t retryAt,LabelStyle style){
    const bool compact=style==LabelStyle::Compact;
    switch(kind){
    case Kind::Ready:return "Ready";
    case Kind::NoData:return "Not retrieved";
    case Kind::NoScopes:return "No scopes";
    case Kind::Due:return "Refresh due";
    case Kind::Scheduled:return "Scheduled";
    case Kind::Working:return "Refreshing";
    case Kind::Queued:return "Queued";
    case Kind::Complete:return "Complete";
    case Kind::Retry:return retryAt>now?RetryPrefix+(compact?std::to_string((retryAt-now-1)/60+1)+"m":Duration(retryAt-now)):(compact?"Retry cooldown":"Retry pending");
    case Kind::Sync:return "Awaiting sync";
    case Kind::Disabled:return compact?"Auto disabled":"Auto-refresh off";
    case Kind::NoAPI:return compact?"No API":"API unavailable";
    case Kind::Denied:return "Permission denied";
    case Kind::Unverified:return "Unverified";
    case Kind::Failed:return compact?"Failed":"Refresh failed";
    }
    return "Unknown status";
}

std::string ActivityLabel(Kind kind,int64_t now,int64_t retryAt){
    return StatusLabel(kind,now,retryAt,LabelStyle::Activity);
}

DisplayRow ScopeActivityRow(const std::string& label,const Scope& s,int64_t now){
    const auto kind=Project(s,now);
    auto value=ActivityLabel(kind,now,s.eligibility.at);
    if(s.failed&&kind!=Kind::Failed&&kind!=Kind::Retry)value+="; prior refresh failed";
    if(s.eligibility.reason==WaitReason::Retry&&s.eligibility.at>now&&kind!=Kind::Retry)
        value+="; retry in "+Duration(s.eligibility.at-now);
    if(s.automatic&&s.eligibility.reason==WaitReason::Stagger&&s.eligibility.at>now)
        value+="; eligible in "+Duration(s.eligibility.at-now);
    if(s.failed&&!s.error.empty())value+="; "+CompactIssue(s.error);
    return {label,value,s.failed||s.access!=Access::Allowed?Tone::Warning:Tone::Normal};
}

DisplayRow AvailabilityActivityRow(const std::string& label,bool available,bool working,bool failed,
        bool automatic,int64_t eligibleAt,int64_t now,const std::string& error){
    Scope s;s.fresh=available;s.automatic=automatic;s.failed=failed;s.error=error;
    s.phase=working?Phase::Working:Phase::Idle;
    s.eligibility=eligibleAt>now?Eligibility{failed?WaitReason::Retry:WaitReason::Stagger,eligibleAt,false}:
        Eligibility{WaitReason::Due,now,!available};
    auto row=ScopeActivityRow(label,s,now);
    const auto kind=Project(s,now);
    const std::string coverage=available?"Available":"Missing";
    if(kind==Kind::Ready){
        // Retain any neutral admission countdown, replacing only "Ready".
        row.value.replace(0,std::string("Ready").size(),coverage);
    }else if(!available&&kind==Kind::NoData)row.value=coverage;
    else row.value=coverage+"; "+row.value;
    return row;
}

DisplayRow AggregateActivityRow(const std::string& label,const Aggregate& a,int64_t now){
    if(!a.count)return {label,"Not applicable"};
    std::string value;
    const auto append=[&](const std::string& part){if(!value.empty())value+="; ";value+=part;};
    if(a.working||a.queued)append(std::to_string(a.working+a.queued)+" pending");
    if(a.failed)append(std::to_string(a.failed)+" failed");
    if(a.retryDeadline>now)append("next retry eligible in "+Duration(a.retryDeadline-now));
    if(value.empty())value=a.automatic?FreshnessLabel(a):"Auto-refresh off";
    return {label,value,a.failed?Tone::Warning:Tone::Normal};
}

std::string CoverageDetails(const Aggregate& a,int64_t now){
    if(!a.count)return "No retrieval scopes";
    std::string result="Most recent retrieval: "+Age(a.newest,now)+
        "\nOldest retained retrieval: "+Age(a.oldest,now);
    if(a.missing)result+="\nComplete retrieval not confirmed for all scopes.";
    return result;
}

std::string OldestGroupRetrieval(const Aggregate& a,int64_t now){
    if(!a.count)return {};
    if(!a.oldest)return "; no confirmed retrieval";
    return "; oldest retained: "+Age(a.oldest,now)+(a.missing?" (incomplete)":"");
}

std::string Label(Kind kind,int64_t now,int64_t retryAt){
    return StatusLabel(kind,now,retryAt,LabelStyle::Compact);
}

std::string Describe(const Scope& s,int64_t now,int64_t sharedLogoutAt){
    std::string text=s.success<=0?"Not retrieved":s.success>now?"Unverified timestamp":s.periodComplete?"Complete for period":s.fresh?"Current":"Stale";
    text+="; last success: "+Age(s.success,now);
    if(s.attempt>0)text+="; last attempt: "+Age(s.attempt,now);
    if(s.access!=Access::Allowed)text+="; "+std::string(AccessLabel(s.access));
    else if(!s.automatic)text+="; automatic refresh disabled";
    else if(!s.demandAllowed)text+="; awaiting eligible account demand";
    else if(s.eligibility.reason!=WaitReason::Current&&
        !(sharedLogoutAt&&s.eligibility.reason==WaitReason::LogoutGrace&&s.eligibility.at==sharedLogoutAt)){
        text+="; "+std::string(Reason(s.eligibility.reason));
        if(s.eligibility.at>now)text+=" "+Duration(s.eligibility.at-now);
    }
    else if(s.eligibility.reason==WaitReason::Current&&s.eligibility.at>now)text+="; next eligible in "+Duration(s.eligibility.at-now);
    if(s.phase!=Phase::Idle)text+="; "+Label(s.phase==Phase::Queued?Kind::Queued:Kind::Working);
    if(!s.error.empty())text+="; "+s.error;
    return text;
}
}
