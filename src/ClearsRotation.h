#pragma once
// GW2 published 12-day raid bounty and 15-day fractal rotations.
// Sources: https://wiki.guildwars2.com/wiki/Daily_Raid_Bounties
// https://wiki.guildwars2.com/wiki/Template:Daily_Fractal_Schedule
// https://wiki.guildwars2.com/wiki/Template:Daily_Recommended_Fractal_Schedule
// Date anchors checked against the November 21, 2026 wiki bounty
// schedule and GW2Treasures live daily fractal listing. UTC throughout.
// No network activity or user/account data is needed here.
#include <array>
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <string>
#include <vector>
#include "RaidEncounterCatalog.h"

namespace ClearsRotation {
static constexpr int64_t kDay = 86400;
static constexpr int64_t kAnchorUtc = 1795219200; // 2026-11-21 00:00 UTC
inline int Mod(int64_t a, int b) { return static_cast<int>((a % b + b) % b); }
inline int64_t FloorDay(int64_t seconds) {
    return seconds >= 0 ? (seconds / kDay) : ((seconds - (kDay - 1)) / kDay);
}

inline int BountySet(int64_t utcSeconds) {
    // Nov 21 was set 2 (zero-based 1). The two six-item columns repeat
    // after six days, while the other two repeat after twelve.
    return Mod(FloorDay(utcSeconds) - FloorDay(kAnchorUtc) + 1, 12);
}
inline const char* BountyName(int set, int column) {
    static const char* kBosses[4][12] = {
#include "WikiRaidBounties.inc"
    };
    if (set < 0 || set >= 12 || column < 0 || column >= 4) return "";
    return kBosses[column][set];
}
inline std::string Normalize(const std::string& name) {
    std::string s;
    for (unsigned char ch : name)
        if (std::isalnum(ch)) s.push_back(static_cast<char>(std::tolower(ch)));
    // Raid identities use the same catalog as display labels; keep existing
    // normalization tokens for the public rotation and compatibility tests.
    if (const auto* raid=AlterEgo::RaidEncounterCatalog::Find(name);raid && *raid->canonical) {
        s=AlterEgo::RaidEncounterCatalog::Fold(raid->canonical);
    }
    // Wiki and weekly achievement names for the same encounter differ.
    if (s == "sloth") return "slothasor";
    if (s == "mursaat") return "mursaatoverseer";
    if (s == "adina") return "cardinaladina";
    if (s == "sabir") return "cardinalsabir";
    if (s == "gorsevalthemultifarious") return "gorseval";
    if (s == "sabethathesaboteur") return "sabetha";
    if (s == "cairntheindomitable") return "cairn";
    if (s == "matthiasgabrel") return "matthias";
    if (s == "voiceofthefallenandclawofthefallen") return "voiceandclawofthefallen";
    if (s == "raidbountyvoiceandclawofthefallen") return "voiceandclawofthefallen";
    if (s.rfind("raidbounty", 0) == 0) return Normalize(s.substr(10));
    return s;
}
// These are immutable, build-time schedule names. Normalize once rather than
// repeating catalog lookup and string folding for every visible encounter,
// every candidate day and every render frame.
inline const auto& NormalizedBounties() {
    static const auto names=[] {
        std::array<std::array<std::string,4>,12> result{};
        for(int set=0;set<12;++set)
            for(int col=0;col<4;++col)result[set][col]=Normalize(BountyName(set,col));
        return result;
    }();
    return names;
}
inline const auto& SortedBountyMembership() {
    static const auto names=[] {
        auto result=NormalizedBounties();
        for(auto& row:result)std::sort(row.begin(),row.end());
        return result;
    }();
    return names;
}
// Match exact unordered current four-bounty membership; reject ambiguous or
// incomplete membership rather than silently trusting an absolute date anchor.
inline int FindDailyBountySet(const std::vector<std::string>& current) {
    if(current.size()!=4) return -1;
    std::array<std::string,4> live{};
    for(size_t i=0;i<live.size();++i)live[i]=Normalize(current[i]);
    std::sort(live.begin(),live.end());
    if(live.front().empty()||std::adjacent_find(live.begin(),live.end())!=live.end()) return -1;
    int match=-1;
    const auto& sets=SortedBountyMembership();
    for(int set=0;set<12;++set){
        if(sets[set]==live){if(match>=0)return -1;match=set;}
    }
    return match;
}
inline std::string DateLabel(int64_t midnightUtc) {
    std::time_t ts = static_cast<std::time_t>(midnightUtc);
    std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm, &ts);
#else
    gmtime_r(&ts, &tm);
#endif
    char text[16];
    std::snprintf(text, sizeof(text), "%02d/%02d", tm.tm_mon + 1, tm.tm_mday);
    return text;
}
// Raid-bounty labels include the weekday and abbreviated month so they
// cannot be mistaken for a numerical completed/total progress fraction.
inline std::string BountyDateLabel(int64_t midnightUtc) {
    std::time_t ts = static_cast<std::time_t>(midnightUtc);
    std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm, &ts);
#else
    gmtime_r(&ts, &tm);
#endif
    static constexpr const char* kWeekdays[] = {
        "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"
    };
    static constexpr const char* kMonths[] = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun",
        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
    };
    if (tm.tm_wday < 0 || tm.tm_wday > 6 ||
        tm.tm_mon < 0 || tm.tm_mon > 11) return "";
    char text[24]{};
    std::snprintf(text, sizeof(text), "%s %s %d",
        kWeekdays[tm.tm_wday], kMonths[tm.tm_mon], tm.tm_mday);
    return text;
}
// The earliest daily-bounty occurrence in the CURRENT weekly period.
// The horizon ends at Monday 07:30 UTC (weekly reset), never a rolling week.
// Today's date stays visible even after its daily bounty is completed: the
// caller colors that date gray, separately from its weekly encounter check.
inline std::string NextBountyDate(const std::string& encounter,
                                  int64_t nowUtc,
                                  int64_t nextWeeklyResetUtc) {
    const std::string needle = Normalize(encounter);
    const int64_t todayUtc = FloorDay(nowUtc) * kDay;
    if (needle.empty() || nextWeeklyResetUtc <= nowUtc) return "";
    for (int daysAhead = 0; daysAhead <= 8; ++daysAhead) {
        const int64_t start = todayUtc + static_cast<int64_t>(daysAhead) * kDay;
        if (start >= nextWeeklyResetUtc) break;
        const auto& names=NormalizedBounties()[BountySet(start)];
        if(std::find(names.begin(),names.end(),needle)!=names.end())
            return BountyDateLabel(start);
    }
    return "";
}

struct FractalSet {
    std::array<const char*, 3> dailies;
    std::array<int, 3> recScales;
    std::array<const char*, 3> recNames;
};
inline const FractalSet& Fractals(int index) {
    static const FractalSet kSets[15] = {
#include "WikiFractalSets.inc"
    };
    return kSets[Mod(index, 15)];
}
inline const auto& NormalizedFractalMembership() {
    static const auto names=[] {
        std::array<std::array<std::string,3>,15> result{};
        for(int index=0;index<15;++index){
            for(size_t i=0;i<result[index].size();++i)
                result[index][i]=Normalize(Fractals(index).dailies[i]);
            std::sort(result[index].begin(),result[index].end());
        }
        return result;
    }();
    return names;
}
// The rotation table is fixed, but its absolute date anchor can drift if
// ArenaNet adds/removes a fractal. Resolve TODAY's index using the three
// actual daily fractal names returned by H&S before forecasting tomorrow.
// We require exactly three unique names and exactly one matching set.
inline int FindDailyFractalSet(const std::vector<std::string>& currentDailyNames) {
    if (currentDailyNames.size() != 3) return -1;
    std::array<std::string, 3> live{};
    for (size_t i = 0; i < live.size(); ++i) {
        live[i] = Normalize(currentDailyNames[i]);
        if (live[i].empty()) return -1;
    }
    if (live[0] == live[1] || live[1] == live[2] || live[0] == live[2])
        return -1;
    std::sort(live.begin(),live.end());
    int match = -1;
    const auto& sets=NormalizedFractalMembership();
    for (int index = 0; index < 15; ++index) {
        if (sets[index]==live) {
            if (match >= 0) return -1; // ambiguous: don't predict
            match = index;
        }
    }
    return match;
}
inline const FractalSet* NextFractalsFromLive(const std::vector<std::string>& today) {
    const int index = FindDailyFractalSet(today);
    return index < 0 ? nullptr : &Fractals(index + 1);
}
// The date-anchored helpers remain for compatibility/regression tests; the
// UI must use NextFractalsFromLive rather than trusting this anchor.
inline int FractalSetIndex(int64_t utcSeconds) {
    return Mod(FloorDay(utcSeconds) - FloorDay(kAnchorUtc) + 9, 15);
}
inline const FractalSet& NextFractals(int64_t utcSeconds) {
    return Fractals(FractalSetIndex(utcSeconds) + 1);
}
} // namespace ClearsRotation
