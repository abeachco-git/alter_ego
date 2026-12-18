#pragma once
#include "RefreshEngine.h"
#include "CharacterIdentityRuntime.h"
#include <atomic>
#include <mutex>
#include <vector>
#include <map>
#include <nlohmann/json_fwd.hpp>
#include <tuple>
#include <ctime>
namespace AlterEgo::CharacterActivity {
using Json=nlohmann::json;
using Key=std::pair<std::string,std::string>;
struct PortableLogin {
    Key key;
    CharacterIdentity::Evidence evidence;
    bool operator<(const PortableLogin& o)const{
        return std::tie(key,evidence)<std::tie(o.key,o.evidence);
    }
    bool HasEvidence()const{return CharacterIdentity::Normalize(evidence).has_value();}
};
using PortableLogins=std::map<PortableLogin,int64_t>;
void MergePortableLogins(PortableLogins& to,const PortableLogins& from);
Json EncodePortableLogins(const PortableLogins& logins);
PortableLogins DecodePortableLogins(const Json& j);

struct Scope {
    int64_t success=0,attempt=0,covered=0,specCovered=0;
    uint64_t attemptSerial=0; // local only; distinct even within the same second
    std::string error; // session-local, never persisted
    int64_t deferredUntil=0; // local admission pacing, never a failure watermark
    // Baseline of the entire in-flight chain, not the immediately preceding
    // speculative ticket. Neither this baseline nor serial is durable.
    int64_t priorAttempt=0;
    std::string priorError{};
};
struct Entry {
    int64_t lastSeen=0,login=0,specChanged=0;
    uint32_t spec=0;
    std::map<std::string,Scope> scopes;
    int64_t bindingId=0,bindingRevision=0;
    CharacterIdentity::Evidence evidence;
    int64_t historicalLogin=0;
};
// Typed restart-safe snapshot; sessions, local request serials and errors are not persisted.
struct Detached {std::string name;Entry entry;};
struct Snapshot {
    std::map<Key,Entry> rows;
    std::map<CharacterIdentity::Ref,Detached> detached;
    std::map<Key,int64_t> unresolved;
    PortableLogins pending;
};
struct Ticket {int64_t started=0,seen=0,login=0,specChanged=0;bool active=false;int64_t verificationStarted=0;uint64_t serial=0;};
using RefreshEngine::WaitReason;
using RefreshEngine::Eligibility;
struct Inspection { bool active=false, fresh=false; int64_t login=0,lastSeen=0,attempt=0,success=0; Eligibility eligibility; std::string error; };
class Tracker {
    std::map<Key,Entry> rows_;
    // Address-keyed live projection; histories of unavailable characters
    // remain keyed by stable local identity and corroborating evidence.
    std::map<CharacterIdentity::Ref,Detached> detached_;
    std::map<Key,int64_t> unresolvedLogins_;
    PortableLogins pendingPortable_;
    Key active_;
    // Session continuity during a live rename is local, not persisted. While
    // a gameplay identity is unresolved, no name receives active coverage.
    CharacterIdentity::Ref suspended_;
    CharacterIdentity::Evidence suspendedEvidence_;
    int64_t missingSince_=0;
    bool dirty_=false;
    uint64_t revision_=0,nextTicket_=0,loginRevision_=0;
    void Dirty(){dirty_=true;++revision_;}
    bool Active(const Key& k)const{
        return !active_.first.empty()&&k.first==active_.first&&(k.second.empty()||k.second==active_.second);
    }
    void Touch(const Key& k,int64_t now);
    void End(int64_t now);
    static int64_t Covered(const Entry&,const Scope& s,int64_t success);
public:
    void Observe(const std::string& account,const std::string& name,uint32_t spec,bool gameplay,int64_t now);
    void SuspendActive();
    void ObserveBound(const std::optional<CharacterIdentity::Address>& address,uint32_t spec,bool gameplay,int64_t now);
    void RetainUnresolvedLogin(const Key& k,int64_t stamp);
    void Finish(int64_t now){End(missingSince_?std::min(now,missingSince_):now);missingSince_=0;suspended_={};}
    Key ActiveKey()const{return active_;}
    uint64_t LoginRevision()const{return loginRevision_;}
    // A suspended identity is not a logout. A later known login retires
    // retained observations from an earlier session.
    int64_t BrowsingLiveSession(const Key& k,const CharacterIdentity::Binding& binding)const{
        const auto it=rows_.find(k);
        if(k.second.empty()||it==rows_.end())return 0;
        const auto& e=it->second;
        if(e.bindingId!=binding.id||e.bindingRevision!=binding.revision||!(e.evidence==binding.evidence))return 0;
        return e.login>0&&e.historicalLogin<=e.login?e.login:0;
    }
    int64_t InactiveLiveSession(const Key& k,const CharacterIdentity::Binding& binding)const{
        if(Active(k)||(suspended_.Valid()&&suspended_.account==k.first&&suspended_.id==binding.id))return 0;
        return BrowsingLiveSession(k,binding);
    }
    int64_t LastLogin(const Key& k)const{auto i=rows_.find(k);return i==rows_.end()?0:std::max(i->second.login,i->second.historicalLogin);}
    std::map<Key,int64_t> LoginTimes()const;
    // A portable login is historical only. Preserve distinct owners even
    // when their last known name is the same.
    std::map<Key,int64_t> HistoricalLogins()const;
    PortableLogins PortableHistory()const;
    void StagePortableHistory(const PortableLogins& logins);
    void AdoptPortableHistory(const CharacterIdentity::State& state);
    // Historical login information is not evidence of logout or API activity.
    bool ImportLogin(const Key& k,int64_t stamp);
    bool SpecMatches(const Key& k,uint32_t spec)const{auto it=rows_.find(k);return it==rows_.end()||!it->second.spec||it->second.spec==spec;}
    int64_t LastSeen(const Key& k)const{auto i=rows_.find(k);return i==rows_.end()?0:i->second.lastSeen;}
    bool Fresh(const Key& k,const std::string& scope,int64_t success,int64_t now,bool specSignal=true)const;
    Eligibility Eligible(const Key& k,const std::string& scope,int64_t success,int64_t externalAttempt,int64_t now,
                         bool specSignal=true)const;
    bool Due(const Key& k,const std::string& scope,int64_t success,int64_t externalAttempt,int64_t now,
             bool specSignal=true,bool manual=false)const;
    Inspection Inspect(const Key& k,const std::string& scope,int64_t success,int64_t now,bool specSignal=true,int64_t externalAttempt=0)const;
    void Failure(const Key& k,const std::string& scope,const Ticket& t,const std::string& message);
    // A current, completed write failure retains the existing attempt clock.
    // Retire its serial so cleanup/cancellation cannot undo the cooldown.
    void PersistenceFailure(const Key& k,const std::string& scope,const Ticket& t);
    Ticket Begin(const Key& k,const std::string& scope,int64_t now);
    void Success(const Key& k,const std::string& scope,const Ticket& t,int64_t success,bool specVerified=true);
    void Cancel(const Key& k,const std::string& scope,const Ticket& t);
    // A non-attempt restores earlier evidence and paces automatic demand
    // independently of the HTTP failure cooldown. Manual bypasses Due.
    void Defer(const Key& k,const std::string& scope,const Ticket& t,int64_t now);
    // Stage all old owners before claiming new addresses; swaps are
    // order-independent. Verification never crosses a changed binding.
    void FenceBindings(const std::string& account,const CharacterIdentity::Bindings& bindings);
    bool DirtyState()const{return dirty_;}
    uint64_t Revision()const{return revision_;}
    void Saved(uint64_t rev){if(rev==revision_)dirty_=false;}
    Snapshot Capture()const;
    void Restore(Snapshot snapshot);
};
// Portable backups contain only historical logins, never API verification or
// request state. A restored history cannot make cached data appear fresh.
Json EncodeLoginHistory(const std::map<Key,int64_t>& logins);
std::map<Key,int64_t> DecodeLoginHistory(const Json& j);
void MergeLoginHistory(std::map<Key,int64_t>& target,const std::map<Key,int64_t>& incoming);
// Keep unknown timestamps last regardless of direction; newest first is the default.
inline bool LoginBefore(int64_t a,int64_t b,bool newestFirst){
    if(a<=0||b<=0)return a>0&&b<=0;
    return newestFirst?a>b:a<b;
}
std::atomic<bool>& SpecSignal();
Tracker& State();
std::mutex& Mutex();
inline int64_t Now(){return static_cast<int64_t>(std::time(nullptr));}
void Observe(const std::string& account,const std::string& name,uint32_t spec,bool gameplay,int64_t now=Now());
Key ActiveKey();
bool Fresh(const Key& k,const std::string& scope,int64_t success,bool specSignal=true);
bool Due(const Key& k,const std::string& scope,int64_t success,int64_t attempt=0,bool specSignal=true);
Ticket Begin(const Key& k,const std::string& scope);
void Cancel(const Key& k,const std::string& scope,const Ticket& t);
void Defer(const Key& k,const std::string& scope,const Ticket& t);
void PersistenceFailure(const Key& k,const std::string& scope,const Ticket& t);
// A reservation that never reaches transport must restore its previous
// activity, not create a deferral, success or retry. Manual requests still run.
template<class Covered,class CancelTicket>
bool CancelCoveredUnsent(bool manual,Ticket& ticket,Covered covered,CancelTicket cancel){
    if(manual||!covered())return false;
    if(ticket.serial)cancel(ticket);
    ticket={};
    return true;
}
class CancelOnShutdown {
    Key key_;
    std::vector<std::pair<std::string,Ticket>> tickets_;
public:
    explicit CancelOnShutdown(Key key):key_(std::move(key)){}
    Ticket BeginScope(const std::string& scope){
        auto ticket=Begin(key_,scope);tickets_.emplace_back(scope,ticket);return ticket;
    }
    ~CancelOnShutdown();
};
void Success(const Key& k,const std::string& scope,const Ticket& t,int64_t stamp,bool specVerified=true);
}
