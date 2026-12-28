#pragma once
#include <array>
#include <charconv>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
namespace AlterEgo::Live::ProviderLog {
inline constexpr size_t TailBytes=16*1024, MaxRows=40;
inline constexpr const char* StageNames[]={
    "native/unspecified","provider gate","scratch allocation","process image","shared qualification","domain qualification",
    "thread/context enumeration","context missing","context ambiguous","context search limit","capture budget",
    "initial identity","first context fence","second context fence","first native sample","second native sample",
    "sample coherence","projection","staged validation"
};
inline bool Digits(std::string_view s,uint64_t& value){
    if(s.empty())return false;
    const auto r=std::from_chars(s.data(),s.data()+s.size(),value);
    return r.ec==std::errc{}&&r.ptr==s.data()+s.size();
}
inline bool Token(std::string_view& remaining,std::string_view prefix,std::string_view& value){
    if(remaining.substr(0,prefix.size())!=prefix)return false;
    remaining.remove_prefix(prefix.size());
    const auto split=remaining.find(' ');
    value=remaining.substr(0,split);
    remaining=split==std::string_view::npos?std::string_view{}:remaining.substr(split+1);
    return !value.empty();
}
// Provider logs are local files, not trusted input. Only copy the exact
// anonymized protocol for this process; never copy arbitrary appended text.
inline bool Parse(std::string_view line,uint64_t pid,uint64_t processStart,uint64_t& stage,uint64_t& flags){
    if(line.size()>250||line.size()<25||line[24]!=' ')return false;
    constexpr std::string_view pattern="dddd-dd-ddTdd:dd:dd.dddZ";
    for(size_t i=0;i<pattern.size();++i){
        if(pattern[i]=='d'){if(line[i]<'0'||line[i]>'9')return false;}
        else if(line[i]!=pattern[i])return false;
    }
    auto rest=line.substr(25);std::string_view value;uint64_t n=0;
    if(!Token(rest,"pid=",value)||!Digits(value,n)||n!=pid)return false;
    if(!Token(rest,"start=",value)||!Digits(value,n)||n!=processStart)return false;
    if(!Token(rest,"commit=",value)||value.size()!=40)return false;
    for(char c:value)if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return false;
    if(!Token(rest,"req=",value)||!Digits(value,n)||!n)return false;
    if(!Token(rest,"gen=",value)||!Digits(value,n)||!n)return false;
    if(!Token(rest,"status=",value)||!Digits(value,n)||n>14)return false;
    if(!Token(rest,"stage=",value)||!Digits(value,stage)||stage>=std::size(StageNames))return false;
    return Token(rest,"flags=",value)&&Digits(value,flags)&&flags<=3&&rest.empty();
}
inline void Collect(std::vector<std::string>& rows,std::string_view data,uint64_t pid,uint64_t processStart,bool partialFirst){
    if(partialFirst){const auto end=data.find('\n');if(end==std::string_view::npos)return;data.remove_prefix(end+1);}
    while(!data.empty()){
        const auto end=data.find('\n');if(end==std::string_view::npos)break;
        auto line=data.substr(0,end);data.remove_prefix(end+1);
        if(!line.empty()&&line.back()=='\r')line.remove_suffix(1);
        uint64_t stage=0,flags=0;
        if(!Parse(line,pid,processStart,stage,flags))continue;
        std::string result(line);result+=" (";result+=StageNames[stage];
        if(flags&1)result+="; budget expired";
        if(flags&2)result+="; unreadable probe observed";
        result+=")";
        if(rows.size()==MaxRows)rows.erase(rows.begin());
        rows.push_back(std::move(result));
    }
}
}
#ifdef _WIN32
#include <windows.h>
#include <cwchar>
namespace AlterEgo::Live::ProviderLog {
inline std::vector<std::string> ReadCurrentProcess(){
    std::vector<std::string> rows;
    FILETIME started{},exited{},kernel{},user{};
    if(!GetProcessTimes(GetCurrentProcess(),&started,&exited,&kernel,&user))return rows;
    const uint64_t processStart=(uint64_t(started.dwHighDateTime)<<32)|started.dwLowDateTime;
    wchar_t directory[1024]{};
    const auto n=GetEnvironmentVariableW(L"LOCALAPPDATA",directory,900);
    if(n<3||n>=900||directory[1]!=L':'||directory[2]!=L'\\')return rows;
    const wchar_t root[]={directory[0],L':',L'\\',0};
    const auto drive=GetDriveTypeW(root);if(drive!=DRIVE_FIXED&&drive!=DRIVE_RAMDISK)return rows;
    constexpr wchar_t suffix[]=L"\\GW2Live";
    std::wmemcpy(directory+n,suffix,std::size(suffix));
    const auto attrs=GetFileAttributesW(directory);
    if(attrs==INVALID_FILE_ATTRIBUTES||!(attrs&FILE_ATTRIBUTE_DIRECTORY)||(attrs&FILE_ATTRIBUTE_REPARSE_POINT))return rows;
    for(const auto* name:{L"\\errors.previous.log",L"\\errors.log"}){
        wchar_t path[1024]{};
        const auto a=std::wcslen(directory),b=std::wcslen(name);if(a+b>=std::size(path))continue;
        std::wmemcpy(path,directory,a);std::wmemcpy(path+a,name,b+1);
        const auto file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,
            OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if(file==INVALID_HANDLE_VALUE)continue;
        struct Close {HANDLE h;~Close(){CloseHandle(h);}} close{file};
        LARGE_INTEGER size{};BY_HANDLE_FILE_INFORMATION info{};
        if(!GetFileInformationByHandle(file,&info)||info.nNumberOfLinks!=1||(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))||
           !GetFileSizeEx(file,&size)||size.QuadPart<=0)continue;
        LARGE_INTEGER offset{};offset.QuadPart=size.QuadPart>static_cast<int64_t>(TailBytes)?size.QuadPart-TailBytes:0;
        if(!SetFilePointerEx(file,offset,nullptr,FILE_BEGIN))continue;
        std::array<char,TailBytes> buffer{};DWORD got=0;
        if(ReadFile(file,buffer.data(),static_cast<DWORD>(buffer.size()),&got,nullptr))
            Collect(rows,std::string_view(buffer.data(),got),GetCurrentProcessId(),processStart,offset.QuadPart!=0);
    }
    return rows;
}
}
#endif
