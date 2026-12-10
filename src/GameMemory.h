#pragma once
// Undocumented game-memory integration. Fail closed on ambiguous layout or
// incompatible game builds. All roster/switch state is render-thread owned.
// Read-only memory and explicit character loads are independent of H&S.
#include <windows.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <chrono>
#include <map>
#include <mutex>
#include <set>
#include <nlohmann/json.hpp>
#include "GameMemoryCore.h"
#include "BackgroundWorkers.h"
#include "HttpClient.h"

namespace AlterEgo::GameMemory {
using Address = uintptr_t;
constexpr size_t Stride = 0x258;
constexpr uint32_t MaxRows = 128;
inline bool ReadBytes(Address p, void* out, size_t n) {
    if (!p || !n || p > UINTPTR_MAX - n) return false;
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<LPCVOID>(p),
                             out, n, &got) && got == n;
}
template<class T> inline bool Read(Address p, T& out) {
    return ReadBytes(p, &out, sizeof(out));
}
template<class T> inline T Field(const unsigned char* p, size_t offset) {
    T value{}; std::memcpy(&value, p + offset, sizeof(value)); return value;
}
struct Row {
    std::string name;
    uint16_t map = 0;
    unsigned level = 0, profession = 0, raceCandidate = 0,
             genderCandidate = 0, specCandidate = 0;
};
struct State {
    Address base = 0, ptrSlot = 0, countSlot = 0, threadSlot = 0;
    size_t imageSize = 0;
    Address swapContextSlot = 0;
    const SwitchLayout* switchLayout = nullptr;
    bool resolved = false;
    bool gameplay = false;
    unsigned viewState = 0;
    unsigned rosterHits = 0, threadHits = 0, switchHits = 0;
    DWORD gameThread = 0, sampleThread = 0;
    uint32_t count8 = 0, count12 = 0;
    std::vector<Row> rows;
    std::string status, preflight;
    std::string sampledActive, pending;
    std::chrono::steady_clock::time_point nextSample{}, issuedAt{};
};
inline State& Data() { static State state; return state; }
inline bool InImage(const State& s, Address p, size_t n) {
    return p >= s.base && n <= s.imageSize && p - s.base <= s.imageSize - n;
}
inline bool ImageText(State& s, Address& code, std::vector<unsigned char>& bytes) {
    s.base = reinterpret_cast<Address>(GetModuleHandleW(L"Gw2-64.exe"));
    IMAGE_DOS_HEADER dos{};
    if (!Read(s.base, dos) || dos.e_magic != IMAGE_DOS_SIGNATURE ||
        dos.e_lfanew <= 0 || dos.e_lfanew > 0x100000) return false;
    IMAGE_NT_HEADERS64 nt{};
    Address ntAddr = s.base + static_cast<unsigned>(dos.e_lfanew);
    if (!Read(ntAddr, nt) || nt.Signature != IMAGE_NT_SIGNATURE ||
        nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
        nt.FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
        nt.FileHeader.NumberOfSections > 96) return false;
    s.imageSize = nt.OptionalHeader.SizeOfImage;
    if (!s.imageSize || s.imageSize > 512u * 1024u * 1024u) return false;
    Address sections = ntAddr + offsetof(IMAGE_NT_HEADERS64, OptionalHeader)
                       + nt.FileHeader.SizeOfOptionalHeader;
    for (unsigned i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
        IMAGE_SECTION_HEADER sh{};
        Address p = sections + i * sizeof(sh);
        if (!InImage(s,p,sizeof(sh)) || !Read(p,sh)) return false;
        if (std::memcmp(sh.Name, ".text", 5) != 0 ||
            !(sh.Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        size_t n = sh.Misc.VirtualSize;
        code = s.base + sh.VirtualAddress;
        if (!n || n > 64u * 1024u * 1024u || !InImage(s,code,n)) return false;
        bytes.resize(n);
        return ReadBytes(code, bytes.data(), n);
    }
    return false;
}
template<size_t N> inline std::vector<size_t> Matches(
        const std::vector<unsigned char>& bytes, const int (&pattern)[N]) {
    std::vector<size_t> result;
    for (size_t i = 0; i + N <= bytes.size(); ++i) {
        if (bytes[i] != pattern[0]) continue;
        size_t j = 1;
        for (; j < N; ++j)
            if (pattern[j] >= 0 && bytes[i+j] != pattern[j]) break;
        if (j == N) {
            result.push_back(i);
            if (result.size() >= 128) break; // ambiguous; bounded
        }
    }
    return result;
}
inline Address Rip(Address code, const std::vector<unsigned char>& bytes,
                   size_t start, size_t disp, size_t end) {
    return code + start + end + static_cast<int64_t>(
        Field<int32_t>(bytes.data()+start, disp));
}
inline bool Resolve(State& s) {
    Address code = 0;
    std::vector<unsigned char> bytes;
    if (!ImageText(s,code,bytes)) {
        s.status = "Unable to read the executable code section."; return false;
    }
    // Tightened roster signature includes the verified record stride.
    constexpr int roster[] = {0x48,0x8B,0x1D,-1,-1,-1,-1,0x8B,0x05,-1,-1,-1,-1,
                              0x48,0x69,0xF0,0x58,0x02,0x00,0x00,0x48,0x03,0xF3};
    constexpr int thread[] = {0xE8,-1,-1,-1,-1,0x8B,0x0D,-1,-1,-1,-1,0x85,0xC9,
                              0x75,0x08,0x89,0x05,-1,-1,-1,-1,0xEB,0x1D,0x3B,0xC8,0x74,0x19};
    constexpr int swap[] = {0xE8,-1,-1,-1,-1,0x44,0x8B,-1,-1,-1,-1,-1,
                            0x48,0x8B,-1,-1,-1,0x48,0x8B,0x08,0x4C,0x8B,0x49};
    auto r=Matches(bytes,roster), t=Matches(bytes,thread), w=Matches(bytes,swap);
    s.rosterHits=static_cast<unsigned>(r.size());
    s.threadHits=static_cast<unsigned>(t.size());
    s.switchHits=static_cast<unsigned>(w.size());
    if (!t.empty() && t.size()<128) {
        Address candidate=Rip(code,bytes,t[0],7,11);
        bool agree=InImage(s,candidate,sizeof(DWORD));
        for (auto hit:t) agree=agree && Rip(code,bytes,hit,7,11)==candidate;
        if (agree) s.threadSlot=candidate;
    }
    // Extent alone cannot identify a build. Match independently resolved
    // call sites/getter/slot and all three complete function fingerprints.
    // Keep roster admission independent of switch-profile admission.
    s.switchLayout=nullptr;
    s.swapContextSlot=0;
    if (w.size()==2) {
        Address getter=Rip(code,bytes,w[0],1,5);
        bool agree=InImage(s,getter,8);
        for (auto hit:w)
            agree=agree && Rip(code,bytes,hit,1,5)==getter &&
                hit+24<=bytes.size() && bytes[hit+23]==0x60;
        std::array<unsigned char,8> g{};
        if (agree && ReadBytes(getter,g.data(),g.size()) &&
            g[0]==0x48 && g[1]==0x8b && g[2]==0x05 && g[7]==0xc3) {
            Address slot=getter+7+static_cast<int64_t>(Field<int32_t>(g.data(),3));
            if (InImage(s,slot,sizeof(Address))) {
                s.switchLayout=SelectSwitchLayout(s.imageSize,[&](const SwitchLayout& candidate){
                    return getter-s.base==candidate.getter &&
                           slot-s.base==candidate.contextSlot &&
                           MatchSwitchCode(candidate,bytes.data(),bytes.size(),code-s.base);
                });
                if (s.switchLayout) s.swapContextSlot=slot;
            }
        }
    }
    if (r.size()!=1) {
        s.status="Roster pattern missing or ambiguous; no roster read."; return false;
    }
    s.ptrSlot=Rip(code,bytes,r[0],3,7);
    s.countSlot=Rip(code,bytes,r[0],9,13);
    // Current game's own loop uses +12. Fast Swap's reader uses +8.
    // Never substitute the latter without in-game validation.
    if (!InImage(s,s.ptrSlot,16) || !InImage(s,s.countSlot,4) ||
        s.countSlot!=s.ptrSlot+12) {
        s.ptrSlot=s.countSlot=0;
        s.status="Roster header layout differs from inspected game build."; return false;
    }
    return true;
}
inline bool Header(const State& s, Address& ptr, uint32_t& a, uint32_t& b) {
    std::array<unsigned char,16> raw{};
    if (!s.ptrSlot || !ReadBytes(s.ptrSlot,raw.data(),raw.size())) return false;
    ptr=Field<Address>(raw.data(),0);
    a=Field<uint32_t>(raw.data(),8);
    b=Field<uint32_t>(raw.data(),12);
    return true;
}
inline bool ParseRow(const unsigned char* p, Row& row) {
    wchar_t name[21]{};
    std::memcpy(name,p+0x18,40);
    size_t len=0;
    while (len<20 && name[len]) ++len;
    if (!len) return false;
    for (size_t i=0;i<len;++i) if (name[i]<32) return false;
    char utf8[81]{};
    int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,name,
                             static_cast<int>(len),utf8,sizeof(utf8),nullptr,nullptr);
    if (n<=0) return false;
    row.name.assign(utf8,static_cast<size_t>(n));
    row.map=Field<uint16_t>(p,0x41);
    row.level=p[0x44]; row.profession=p[0x45];
    row.raceCandidate=p[0x61]; row.genderCandidate=p[0x63]; row.specCandidate=p[0xD9];
    return PlausibleCharacter(row.level,row.profession,row.raceCandidate,row.genderCandidate);
}
inline bool Sample(State& s) {
    s.rows.clear(); s.preflight.clear();
    s.sampleThread=GetCurrentThreadId(); s.gameThread=0;
    if (s.threadSlot) Read(s.threadSlot,s.gameThread);
    Address ptr=0, ptr2=0;
    uint32_t a=0,b=0,a2=0,b2=0;
    if (!Header(s,ptr,a,b)) { s.status="Roster header unreadable."; return false; }
    s.count8=a; s.count12=b;
    if (!ptr || !b || b>MaxRows || a<b) {
        s.status="Roster unavailable or count outside bounds; no rows read."; return false;
    }
    std::vector<unsigned char> first(size_t(b)*Stride), second(first.size());
    if (!ReadBytes(ptr,first.data(),first.size()) ||
        !Header(s,ptr2,a2,b2) || ptr!=ptr2 || a!=a2 || b!=b2 ||
        !ReadBytes(ptr,second.data(),second.size()) ||
        !Header(s,ptr2,a2,b2) || ptr!=ptr2 || a!=a2 || b!=b2 ||
        first!=second) {
        s.status="Roster changed or became unreadable; retry outside transitions."; return false;
    }
    std::vector<Row> rows;
    for (size_t i=0;i<b;++i) {
        Row row;
        if (!ParseRow(first.data()+i*Stride,row) ||
            std::any_of(rows.begin(),rows.end(),[&](const Row& v){return v.name==row.name;})) {
            s.status="Unexpected character fields or duplicate name; snapshot rejected."; return false;
        }
        rows.push_back(std::move(row));
    }
    s.rows=std::move(rows);
    s.status="Validated character roster.";
    return true;
}
// Do not use a long-lived game pointer or invoke the context getter.
// The inspected getter is a single RIP-relative load; the view-state
// vtable method is a single integer load. Revalidate both before the call.
struct SwapPlan {
    Address context=0, entry=0;
    std::array<wchar_t,21> name{};
};
inline bool Executable(Address p) {
    MEMORY_BASIC_INFORMATION m{};
    if (!p || !VirtualQuery(reinterpret_cast<LPCVOID>(p),&m,sizeof(m)) ||
        m.State!=MEM_COMMIT || (m.Protect&(PAGE_GUARD|PAGE_NOACCESS))) return false;
    const DWORD protection=m.Protect&0xff;
    return protection==PAGE_EXECUTE || protection==PAGE_EXECUTE_READ ||
        protection==PAGE_EXECUTE_READWRITE || protection==PAGE_EXECUTE_WRITECOPY;
}
template<std::size_t N> inline bool CheckFunction(const State& s, Address p, uint64_t expected) {
    std::array<unsigned char,N> bytes{};
    return InImage(s,p,N) && Executable(p) &&
           ReadBytes(p,bytes.data(),bytes.size()) &&
           CodeFingerprint(bytes.data(),bytes.size())==expected;
}
inline bool ReadGameplay(State& s, Address& ctx, Address& vt, Address& entry) {
    s.viewState=0;
    const auto* layout=s.switchLayout;
    if (!layout || layout->imageSize!=s.imageSize || !s.swapContextSlot || s.swapContextSlot!=s.base+layout->contextSlot) {
        s.preflight="Character loading unavailable for this game build.";return false;
    }
    ctx=vt=entry=0; Address view=0;
    constexpr unsigned char viewCode[]={0x8b,0x41,0x6c,0xc3};
    std::array<unsigned char,sizeof(viewCode)> vBytes{};
    if (!Read(s.swapContextSlot,ctx) || !ctx || ctx>UINTPTR_MAX-0x70 ||
        !Read(ctx,vt) || vt!=s.base+layout->vtable ||
        !InImage(s,vt,0x118) || !Read(vt+0x60,entry) ||
        entry!=s.base+layout->entry || !Read(vt+0x110,view) ||
        view!=s.base+layout->view ||
        !CheckFunction<83>(s,entry,layout->entryFingerprint) ||
        !CheckFunction<262>(s,s.base+layout->requestA,layout->requestAFingerprint) ||
        !CheckFunction<230>(s,s.base+layout->requestB,layout->requestBFingerprint) ||
        !ReadBytes(view,vBytes.data(),vBytes.size()) ||
        std::memcmp(vBytes.data(),viewCode,sizeof(viewCode))!=0 ||
        !Read(ctx+0x6c,s.viewState)) {
        s.preflight="Blocked: live context, vtable or function bytes do not match the inspected build.";return false;
    }
    if (s.viewState!=16) {
        s.preflight="Character load blocked: game view state "+std::to_string(s.viewState)+" (expected 16).";return false;
    }
    return true;
}
inline const Row* Find(const State& s,const std::string& name) {
    for(const auto& row:s.rows) if(row.name==name) return &row;
    return nullptr;
}
inline bool PrepareSwap(State& s,const std::string& active,const std::string& target,
                        const std::string& currentAccount,const std::string& targetAccount,
                        SwapPlan& plan) {
    if (!active.empty()&&active==target) {s.preflight="Character already active.";return false;}
    if (!s.pending.empty()) {s.preflight="A character load is already pending.";return false;}
    if (!Sample(s)) {s.preflight="Character loading blocked: invalid live roster.";return false;}
    if (!s.gameThread) {s.preflight="Character loading blocked: unknown game thread.";return false;}
    Address ctx=0,vt=0,entry=0;
    s.gameplay=ReadGameplay(s,ctx,vt,entry);
    if (!EligibleTarget(s.gameplay,false,Find(s,active)!=nullptr,Find(s,target)!=nullptr,
                        active,target,currentAccount,targetAccount)) {
        if (s.gameplay) s.preflight="Character loading blocked: target not on the current live roster or account.";
        return false;
    }
    // The successful in-game experiment used the render thread. This is an
    // explicitly requested operation; no injected thread, hook, or retry.
    const int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,target.c_str(),-1,
                                   plan.name.data(),static_cast<int>(plan.name.size()));
    if (n<2 || n>static_cast<int>(plan.name.size())) {
        s.preflight="Blocked: invalid UTF-16 character name.";return false;
    }
    // Recheck the live singleton and state immediately before handing it off.
    Address latest=0,latestVt=0,latestEntry=0;
    unsigned latestView=0;
    DWORD latestThread=0;
    if (!Read(s.swapContextSlot,latest) || latest!=ctx ||
        !Read(ctx,latestVt) || latestVt!=vt ||
        !Read(vt+0x60,latestEntry) || latestEntry!=entry ||
        !Read(ctx+0x6c,latestView) || latestView!=16 ||
        !Read(s.threadSlot,latestThread) || latestThread!=s.gameThread) {
        s.preflight="Blocked: game context changed during preflight.";return false;
    }
    plan.context=ctx;plan.entry=entry;
    s.preflight="Character switch validated.";
    return true;
}

using Clock=std::chrono::steady_clock;
struct MapNames {
    std::mutex mutex;
    std::map<uint32_t,std::string> names;
    std::map<uint32_t,Clock::time_point> retryAt;
    bool busy=false;
};
inline MapNames& Maps() {static MapNames names;return names;}
// Fetch public map names in a bounded batch when a validated roster is
// sampled, never in a tooltip. The existing owned worker group joins on unload.
inline void QueueMapNames(const std::vector<Row>& rows,Clock::time_point now) {
    std::set<uint32_t> ids;
    auto& m=Maps();
    {
        std::lock_guard<std::mutex> lock(m.mutex);
        if(m.busy) return;
        for(const auto& r:rows)
            if(r.map && !m.names.count(r.map) &&
               (!m.retryAt.count(r.map) || m.retryAt[r.map]<=now)) ids.insert(r.map);
        if(ids.empty()) return;
        for(auto id:ids) m.retryAt[id]=now+std::chrono::minutes(5);
        m.busy=true;
    }
    const auto finish=[](){auto& cache=Maps();std::lock_guard<std::mutex> lock(cache.mutex);cache.busy=false;};
    Background::Workers().Launch([ids,finish](){
        Background::Checkpoint();
        std::string url="https://api.guildwars2.com/v2/maps?lang=en&ids=";
        bool first=true;
        for(auto id:ids){if(!first)url+=",";first=false;url+=std::to_string(id);}
        const auto response=Skinventory::HttpClient::GetEx(url);
        std::map<uint32_t,std::string> found;
        if((response.status_code==200 || response.status_code==206) && !response.body.empty()){
            const auto j=nlohmann::json::parse(response.body,nullptr,false);
            if(j.is_array()) for(const auto& item:j){
                if(!item.is_object() || !item.contains("id") || !item["id"].is_number_unsigned() ||
                   !item.contains("name") || !item["name"].is_string()) continue;
                const auto id=item["id"].get<uint32_t>();
                const auto name=item["name"].get<std::string>();
                if(ids.count(id) && !name.empty())found[id]=name;
            }
        }
        Background::Checkpoint();
        {
            auto& cache=Maps();std::lock_guard<std::mutex> lock(cache.mutex);
            cache.names.insert(found.begin(),found.end());
        }
        finish();
    },finish);
}
inline std::string Tick(const std::string& active) {
    auto& s=Data();
    const auto now=Clock::now();
    if(active.empty()){s.rows.clear();s.gameplay=false;return {};}
    if(now<s.nextSample && active==s.sampledActive)return {};
    s.nextSample=now+std::chrono::seconds(2);
    s.sampledActive=active;
    try{
        if(!s.resolved){s.resolved=true;if(!Resolve(s)){s.ptrSlot=0;return {};}}
        if(!s.ptrSlot || !Sample(s) || !Find(s,active)){
            s.rows.clear();s.gameplay=false;return {};
        }
        Address ctx=0,vt=0,entry=0;
        s.gameplay=ReadGameplay(s,ctx,vt,entry);
        QueueMapNames(s.rows,now);
        if(!s.pending.empty() && s.gameplay){
            if(active==s.pending){
                auto message="Loaded "+s.pending+".";
                s.pending.clear();return message;
            }
            if(now-s.issuedAt>=std::chrono::seconds(60)){
                s.pending.clear();return "Character load not confirmed; no automatic retry.";
            }
        }
    }catch(...){s.rows.clear();s.gameplay=false;}
    return {};
}
inline std::string Location(const std::string& active,const std::string& target,
                            const std::string& currentAccount,const std::string& targetAccount) {
    const auto& s=Data();
    if(active.empty() || active!=s.sampledActive || !Find(s,active) ||
       !CompatibleAccount(currentAccount,targetAccount))return {};
    const auto* row=Find(s,target);
    if(!row || !row->map)return {};
    auto& cache=Maps();
    std::lock_guard<std::mutex> lock(cache.mutex);
    const auto it=cache.names.find(row->map);
    return it==cache.names.end()?"Map "+std::to_string(row->map):it->second;
}
// Menu availability is based on roster identity and resolver availability.
// Gameplay is revalidated synchronously at the explicit Load action; a
// periodically sampled state is not authoritative for that later click.
inline std::string LoadUnavailableReason(const std::string& active,const std::string& target,
                    const std::string& currentAccount,const std::string& targetAccount) {
    const auto& s=Data();
    if(active.empty()) return "No active character.";
    if(active==target) return "Character already active.";
    if(!CompatibleAccount(currentAccount,targetAccount)) return "Character belongs to another account.";
    if(!s.pending.empty()) return "Character load already pending.";
    if(!s.resolved || !s.ptrSlot) return "Live roster unavailable.";
    if(!s.swapContextSlot) return "Character loading unavailable for this game build.";
    if(active!=s.sampledActive || !Find(s,active) || !Find(s,target))
        return "Character not in the validated live roster.";
    return {};
}
inline std::string Load(const std::string& active,const std::string& target,
                        const std::string& currentAccount,const std::string& targetAccount) {
    if(!active.empty()&&active==target)return "Character already active.";
    auto& s=Data();
    SwapPlan plan;
    try{
        if(!PrepareSwap(s,active,target,currentAccount,targetAccount,plan))return s.preflight;
        s.pending=target;s.issuedAt=Clock::now();
        s.rows.clear();s.gameplay=false;s.nextSample={};
    }catch(...){return "Character load validation failed.";}
    // The tested game method copies the UTF-16 name into an owned request.
    // Do not catch a native fault and pretend the operation was safe.
    using SwitchFn=void(*)(void*,const wchar_t*,uint32_t);
    reinterpret_cast<SwitchFn>(plan.entry)(reinterpret_cast<void*>(plan.context),plan.name.data(),0);
    return "Loading "+target+"...";
}
} // namespace AlterEgo::GameMemory
