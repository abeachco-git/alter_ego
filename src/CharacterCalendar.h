#pragma once
#include <string>
#include <ctime>
#include <initializer_list>
namespace AlterEgo::CharacterCalendar {
struct Date {int year=0,month=0,day=0;};
inline bool Leap(int y){return y%4==0&&(y%100!=0||y%400==0);}
inline int MonthDays(int y,int m){constexpr int days[]={31,28,31,30,31,30,31,31,30,31,30,31};return m<1||m>12?0:days[m-1]+(m==2&&Leap(y));}
inline bool Valid(Date d){return d.year>=1&&d.year<=9999&&d.day>=1&&d.day<=MonthDays(d.year,d.month);}
inline Date Parse(const std::string& s){
    if(s.size()<10||s[4]!='-'||s[7]!='-')return {};
    for(int i:{0,1,2,3,5,6,8,9})if(s[i]<'0'||s[i]>'9')return {};
    Date d{std::stoi(s.substr(0,4)),std::stoi(s.substr(5,2)),std::stoi(s.substr(8,2))};
    return Valid(d)?d:Date{};
}
inline int Serial(Date d){
    const int y=d.year-1;int n=365*y+y/4-y/100+y/400+d.day;
    for(int m=1;m<d.month;++m)n+=MonthDays(d.year,m);
    return n;
}
inline Date Anniversary(Date born,int year){
    Date d{year,born.month,born.day};
    // Preserve the existing March 1 convention for non-leap anniversaries.
    if(d.month==2&&d.day==29&&!Leap(year)){d.month=3;d.day=1;}
    return d;
}
struct Milestone {int days=-1,years=-1,until=-1,turning=-1,remainder=-1;};
inline Milestone Evaluate(Date born,Date today){
    if(!Valid(born)||!Valid(today)||Serial(born)>Serial(today))return {};
    const int now=Serial(today);
    auto next=Anniversary(born,today.year);
    const int diff=Serial(next)-now;
    const int years=today.year-born.year-(diff>0?1:0);
    if(diff<0)next=Anniversary(born,today.year+1);
    return {now-Serial(born),years,Serial(next)-now,next.year-born.year,now-Serial(Anniversary(born,born.year+years))};
}
inline Date LocalToday(){
    const auto now=std::time(nullptr);const auto* local=std::localtime(&now);
    return local?Date{local->tm_year+1900,local->tm_mon+1,local->tm_mday}:Date{};
}
}
