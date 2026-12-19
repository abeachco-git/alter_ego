#pragma once
#include <cstdint>
#include <algorithm>
#include <string>
#include "HttpClient.h"
namespace AlterEgo::WikiFreshness {
inline constexpr int64_t SpecialInterval=6*3600, SpecialRetry=60*60, SpecialLocalRetry=60;
inline constexpr int64_t SkinInterval=30LL*86400, SkinRetry=86400;
inline constexpr int64_t ArtworkRetry=900, ArtworkMissingRetry=7LL*86400, ArtworkInterval=30LL*86400;
inline constexpr int64_t ManualPreviewRetry=300;
inline int64_t ManualPreviewRemaining(int64_t elapsed){
    return elapsed>=ManualPreviewRetry?0:ManualPreviewRetry-(elapsed<0?0:elapsed);
}
inline int64_t ArtworkRemaining(int64_t failedAt,int64_t now,bool confirmedMissing){
    if(failedAt<=0||failedAt>now)return 0;
    const auto interval=confirmedMissing?ArtworkMissingRetry:ArtworkRetry;
    return now-failedAt>=interval?0:interval-(now-failedAt);
}
// Artwork demand is independent of acquisition metadata freshness. Keep
// queued/in-flight keys coalesced and back off incomplete Wiki responses.
inline bool CurrencyArtworkDue(bool loaded,bool pending,int64_t attempt,int64_t failedAt,int64_t now){
    return !loaded&&!pending&&ArtworkRemaining(attempt,now,false)==0&&
        ArtworkRemaining(failedAt,now,true)==0;
}
struct Stamp {int64_t success=0,attempt=0;};
inline bool ObserveAttempt(Stamp& stamp,const Skinventory::HttpResponse& response,int64_t started,int64_t checkedNow=0){
    if(!checkedNow)checkedNow=started;
    if(!response.CompletedTransportAttempt()||started<=0||started>checkedNow)return false;
    // Preserve valid newer evidence but recover from invalid future clocks.
    if(stamp.attempt>started&&stamp.attempt<=checkedNow)return false;
    stamp.attempt=started;return true;
}
// Persisted attempt timestamps are evidence only when qualified and not
// in the future. Successful observations supersede earlier attempts.
inline bool UnresolvedSpecialAttempt(Stamp s,int64_t now){
    return s.attempt>0&&s.attempt<=now&&s.attempt>s.success;
}
inline bool SpecialCheckDue(int64_t next,int64_t last,int64_t now,bool justEnabled=false){
    return justEnabled||now<last||now>=next;
}
inline bool SpecialFresh(Stamp s,int64_t now){
    return s.success>0&&s.success<=now&&now-s.success<SpecialInterval;
}
inline int64_t SpecialNextCheck(Stamp s,int64_t now,bool automatic){
    if(SpecialFresh(s,now))return s.success+SpecialInterval;
    const auto validAttempt=s.attempt>0&&s.attempt<=now?s.attempt:0;
    return std::max(now+(automatic?SpecialLocalRetry:SpecialRetry),validAttempt+SpecialRetry);
}
inline bool Due(Stamp s,int64_t now,int64_t interval,int64_t retry) {
    return (!s.success||s.success>now||now-s.success>=interval) &&
           (!s.attempt||s.attempt>now||now-s.attempt>=retry);
}
inline bool ValidSpecialBody(const std::string& body) {
    return !body.empty() && body.size()<=4*1024*1024 &&
           body.find("== Active events ==")!=std::string::npos;
}
inline bool DateMatches(int start,int end,int today) {
    return start>0&&end>=start&&today>=start&&today<=end;
}
}
