#include "CharacterActivity.h"
#include "BackgroundWorkers.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <stdexcept>

namespace AlterEgo::CharacterActivity {
void MergePortableLogins(PortableLogins& to,const PortableLogins& from) {
    for(const auto& [key,stamp]:from)to[key]=std::max(to[key],stamp);
}

Json EncodePortableLogins(const PortableLogins& logins) {
    Json entries=Json::array();
    for(const auto& [p,stamp]:logins){
        if(!CharacterIdentity::Text(p.key.second)||stamp<=0)continue;
        Json row={{"account",p.key.first},{"character",p.key.second},{"login",stamp}};
        if(p.HasEvidence()){
            row["created"]=p.evidence.created;row["profession"]=p.evidence.profession;row["race"]=p.evidence.race;
        }
        entries.push_back(std::move(row));
    }
    return {{"format","alter_ego_character_logins"},{"version",2},{"entries",entries}};
}

PortableLogins DecodePortableLogins(const Json& j) {
    const int version=j.at("version").get<int>();
    if(j.at("format")!="alter_ego_character_logins"||(version!=1&&version!=2)||!j.at("entries").is_array())
        throw std::runtime_error("Invalid login history");
    PortableLogins out;
    for(const auto& row:j.at("entries")){
        PortableLogin p{{row.at("account").get<std::string>(),row.at("character").get<std::string>()},{}};
        if(!CharacterIdentity::Text(p.key.second)||(!p.key.first.empty()&&!CharacterIdentity::Text(p.key.first))||
            !row.at("login").is_number_integer())throw std::runtime_error("Invalid login record");
        if(version==2&&(row.contains("created")||row.contains("profession")||row.contains("race"))){
            const auto e=CharacterIdentity::Normalize({row.at("created").get<std::string>(),row.at("profession").get<std::string>(),row.at("race").get<std::string>()});
            if(!e||p.key.first.empty())throw std::runtime_error("Invalid login evidence");
            p.evidence=*e;
        }
        const auto stamp=row.at("login").get<int64_t>();
        if(stamp<=0||!out.emplace(p,stamp).second)throw std::runtime_error("Invalid or duplicate login record");
    }
    return out;
}

void Tracker::Touch(const Key& k,int64_t now) {
    auto& e=rows_[k];if(now>e.lastSeen){e.lastSeen=now;Dirty();}
}

void Tracker::End(int64_t now) {
    if(active_.first.empty())return;
    Touch(active_,now);Touch({active_.first,{}},now);active_={};Dirty();
}

int64_t Tracker::Covered(const Entry&,const Scope& s,int64_t success) {
    // Only matching explicit verification counts. Missing scope evidence
    // may reflect interruption, cache reset or unpersisted completion.
    return success>0&&s.success==success?s.covered:0;
}

void Tracker::Observe(const std::string& account,const std::string& name,uint32_t spec,bool gameplay,int64_t now) {
    if(!gameplay||name.empty()||account.empty()){
        if(!missingSince_)missingSince_=now;
        if(now-missingSince_>=12&&!active_.first.empty())End(missingSince_);
        return;
    }
    // A long gap can end between observations (e.g. a paused render
    // callback). A resumed identical identity is still a new session.
    if(missingSince_&&now-missingSince_>=12)End(missingSince_);
    missingSince_=0;
    const Key k{account,name};
    if(k!=active_){
        const auto oldAccount=active_.first;
        if(!oldAccount.empty()){Touch(active_,now);Touch({oldAccount,{}},now);}
        active_=k;
        auto& e=rows_[k];e.login=now;e.spec=spec;e.specChanged=0;
        ++loginRevision_;
        if(oldAccount!=account)rows_[{account,{}}].login=now;
        Dirty();
    }else if(spec&&rows_[k].spec&&spec!=rows_[k].spec){
        rows_[k].spec=spec;rows_[k].specChanged=now;Dirty();
    }else if(spec&&!rows_[k].spec){rows_[k].spec=spec;Dirty();}
    Touch(k,now);Touch({account,{}},now);
}

void Tracker::SuspendActive() {
    const auto it=rows_.find(active_);
    if(it!=rows_.end()&&it->second.bindingId>0){
        suspended_={active_.first,it->second.bindingId};
        suspendedEvidence_=it->second.evidence;
        active_={};Dirty();
    }
}

void Tracker::ObserveBound(const std::optional<CharacterIdentity::Address>& address,uint32_t spec,bool gameplay,int64_t now) {
    if(missingSince_&&now-missingSince_>=12)suspended_={};
    if(!gameplay){
        Observe({},{},0,false,now);return;
    }
    if(address){
        const Key key{address->account,address->name};
        const auto it=rows_.find(key);
        // Reject a superseded view after acquiring the activity mutex.
        if(it!=rows_.end()&&it->second.bindingId==address->binding.id&&
           it->second.bindingRevision==address->binding.revision&&it->second.evidence==address->binding.evidence){
            // Resume the same verified identity after an unresolved
            // gameplay name. A genuine non-gameplay gap or a different
            // identity still creates the ordinary new login.
            if(suspended_.Valid()&&suspended_==address->Reference()&&suspendedEvidence_==address->binding.evidence){
                active_=key;Dirty();
            }
            suspended_={};
            Observe(key.first,key.second,spec,true,now);return;
        }
    }
    // A confirmed gameplay observation without a binding is not a
    // logout. Stop assigning active coverage, but retain the session
    // candidate until evidence resolves or a real gameplay gap occurs.
    if(missingSince_&&now-missingSince_>=12)End(missingSince_);
    missingSince_=0;
    SuspendActive();
}

void Tracker::RetainUnresolvedLogin(const Key& k,int64_t stamp) {
    if(k.second.empty()||stamp<=0)return;
    auto& prior=unresolvedLogins_[k];
    if(stamp>prior){prior=stamp;Dirty();}
}

std::map<Key,int64_t> Tracker::LoginTimes()const {
    std::map<Key,int64_t> out;for(const auto& [k,e]:rows_)if(!k.second.empty()&&std::max(e.login,e.historicalLogin)>0)out.emplace(k,std::max(e.login,e.historicalLogin));return out;
}

std::map<Key,int64_t> Tracker::HistoricalLogins()const {
    auto out=LoginTimes();
    for(const auto& [ref,d]:detached_){
        const auto stamp=std::max(d.entry.login,d.entry.historicalLogin);
        if(stamp>0){const Key key{ref.account,d.name};out[key]=std::max(out[key],stamp);}
    }
    for(const auto& [key,stamp]:unresolvedLogins_)if(!key.first.empty())out[key]=std::max(out[key],stamp);
    return out;
}

PortableLogins Tracker::PortableHistory()const {
    auto out=pendingPortable_;
    const auto add=[&](const Key& key,const Entry& e){
        const auto stamp=std::max(e.login,e.historicalLogin);
        if(key.second.empty()||stamp<=0)return;
        PortableLogin p{key,e.bindingId>0?e.evidence:CharacterIdentity::Evidence{}};
        out[p]=std::max(out[p],stamp);
    };
    for(const auto& [key,e]:rows_)add(key,e);
    for(const auto& [ref,d]:detached_)add({ref.account,d.name},d.entry);
    for(const auto& [key,stamp]:unresolvedLogins_){PortableLogin p{key,{}};out[p]=std::max(out[p],stamp);}
    return out;
}

void Tracker::StagePortableHistory(const PortableLogins& logins) {
    for(const auto& [p,stamp]:logins){
        if(!p.HasEvidence()){RetainUnresolvedLogin(p.key,stamp);continue;}
        auto& prior=pendingPortable_[p];if(stamp>prior){prior=stamp;Dirty();}
    }
}

void Tracker::AdoptPortableHistory(const CharacterIdentity::State& state) {
    for(auto it=pendingPortable_.begin();it!=pendingPortable_.end();){
        const auto& p=it->first;if(p.key.first!=state.account){++it;continue;}
        const CharacterIdentity::Record* match=nullptr;bool ambiguous=false;
        for(const auto& [id,r]:state.records)if(r.evidence==p.evidence){if(match){ambiguous=true;break;}match=&r;}
        if(ambiguous||!match||!match->present||state.Current(match->name)!=match){++it;continue;}
        const auto row=rows_.find({state.account,match->name});
        if(row==rows_.end()||row->second.bindingId!=match->id||row->second.bindingRevision!=match->bindingRevision||!(row->second.evidence==match->evidence)){++it;continue;}
        if(it->second>row->second.historicalLogin){row->second.historicalLogin=it->second;++loginRevision_;}
        it=pendingPortable_.erase(it);Dirty();
    }
}

bool Tracker::ImportLogin(const Key& k,int64_t stamp) {
    if(k.first.empty()||k.second.empty()||stamp<=0||stamp<=LastLogin(k)||Active(k))return false;
    rows_[k].historicalLogin=stamp;++loginRevision_;Dirty();return true;
}

bool Tracker::Fresh(const Key& k,const std::string& scope,int64_t success,int64_t now,bool specSignal)const {
    if(success<=0||success>now)return false;
    const bool timely=RefreshEngine::TimedFresh(success,now,RefreshEngine::ActivitySeconds(k.second.empty(),scope));
    auto i=rows_.find(k);if(i==rows_.end())return timely;
    const auto& e=i->second;auto it=e.scopes.find(scope);const Scope s=it==e.scopes.end()?Scope{}:it->second;
    if(Active(k)){
        const auto interval=RefreshEngine::ActivitySeconds(k.second.empty(),scope);
        const bool shared=k.second.empty()&&RefreshEngine::SharedActivityStorage(scope);
        const bool specDue=!shared&&specSignal&&e.specChanged>s.specCovered&&e.specChanged>=e.login;
        return !specDue&&RefreshEngine::TimedFresh(success,now,interval);
    }
    return timely&&e.lastSeen<=Covered(e,s,success);
}

Eligibility Tracker::Eligible(const Key& k,const std::string& scope,int64_t success,int64_t externalAttempt,int64_t now,
                         bool specSignal)const {
    auto i=rows_.find(k);const Entry empty{};const auto& e=i==rows_.end()?empty:i->second;
    auto it=e.scopes.find(scope);const Scope s=it==e.scopes.end()?Scope{}:it->second;
    const auto attempt=std::max(externalAttempt,s.attempt);
    const auto paced=[&](Eligibility e){
        if(s.deferredUntil>now&&(e.due||(e.at>0&&e.at<s.deferredUntil)))
            return Eligibility{e.reason==WaitReason::Retry?WaitReason::Retry:WaitReason::Stagger,s.deferredUntil,false};
        return e;
    };
    Eligibility result;
    // Bootstrap independently verified character-detail scopes.
    // Shared account storage uses its actual retrieval clock when active;
    // character-specific propagation and offline coverage remain separate.
    using namespace RefreshEngine::ScopeName;
    const bool characterDetail=!k.second.empty()&&
        (scope==Core||scope==Builds||scope==Tabs||scope==Physical||scope==Crafting);
    if(characterDetail&&(success<=0||success>now)){
        result={WaitReason::Due,now,true};
    }else if(Active(k)){
        const bool shared=k.second.empty()&&RefreshEngine::SharedActivityStorage(scope);
        const auto interval=RefreshEngine::ActivitySeconds(k.second.empty(),scope);
        const bool changed=!shared&&specSignal&&e.specChanged>s.specCovered&&e.specChanged>=e.login;
        const auto specAt=changed?std::max(e.specChanged+RefreshEngine::SpecializationDebounceSeconds,
            s.success<e.specChanged?int64_t(0):s.success+RefreshEngine::CharacterSeconds):0;
        return paced(RefreshEngine::ActiveEligibility(success,attempt,now,e.login,interval,
            RefreshEngine::Offset(k.first+"/"+k.second+"/"+scope),specAt));
    }else if(success<=0||success>now||e.lastSeen>Covered(e,s,success)){
        const auto at=e.lastSeen>0?RefreshEngine::AddSeconds(e.lastSeen,RefreshEngine::LogoutGraceSeconds):now;
        result={WaitReason::LogoutGrace,at,now>=at};
    }else{
        // Logout coverage is a watermark, never a permanent freshness grant.
        return paced(RefreshEngine::TimedEligibility(success,attempt,now,
            RefreshEngine::ActivitySeconds(k.second.empty(),scope)));
    }
    if(result.reason==WaitReason::Current)return result;
    if(const auto retryAt=RefreshEngine::RetryUntil(success,attempt,now)){
        if(retryAt>=result.at)return paced({WaitReason::Retry,retryAt,false});
        // A longer propagation or activity interval remains the binding constraint.
        result.due=false;
    }
    if(result.due)result.reason=WaitReason::Due;
    return paced(result);
}

bool Tracker::Due(const Key& k,const std::string& scope,int64_t success,int64_t externalAttempt,int64_t now,
             bool specSignal,bool manual)const {
    return manual||Eligible(k,scope,success,externalAttempt,now,specSignal).due;
}

Inspection Tracker::Inspect(const Key& k,const std::string& scope,int64_t success,int64_t now,bool specSignal,int64_t externalAttempt)const {
    Inspection out;out.active=Active(k);out.fresh=Fresh(k,scope,success,now,specSignal);out.success=success;
    out.eligibility=Eligible(k,scope,success,externalAttempt,now,specSignal);out.attempt=externalAttempt;
    auto i=rows_.find(k);if(i!=rows_.end()){
        out.login=std::max(i->second.login,i->second.historicalLogin);out.lastSeen=i->second.lastSeen;
        auto s=i->second.scopes.find(scope);
        if(s!=i->second.scopes.end()){out.attempt=std::max(externalAttempt,s->second.attempt);out.error=s->second.error;}
    }
    if(out.attempt<success)out.error.clear();
    return out;
}

void Tracker::Failure(const Key& k,const std::string& scope,const Ticket& t,const std::string& message) {
    auto row=rows_.find(k);if(row==rows_.end())return;
    auto it=row->second.scopes.find(scope);if(it==row->second.scopes.end())return;
    auto& s=it->second;
    if(!t.serial||s.attemptSerial!=t.serial||s.attempt!=t.started)return;
    s.error=message;s.attemptSerial=0;s.priorAttempt=0;s.priorError.clear();
    s.deferredUntil=0;Dirty();
}

void Tracker::PersistenceFailure(const Key& k,const std::string& scope,const Ticket& t) {
    auto row=rows_.find(k);if(row==rows_.end()||!t.serial)return;
    auto it=row->second.scopes.find(scope);if(it==row->second.scopes.end())return;
    auto& s=it->second;
    if(s.attemptSerial!=t.serial||s.attempt!=t.started)return;
    Failure(k,scope,t,"Could not save verified data");
}

Ticket Tracker::Begin(const Key& k,const std::string& scope,int64_t now) {
    auto& e=rows_[k];auto& s=e.scopes[scope];
    // A narrow repair can supersede an unused combined ticket. Carry
    // forward the committed baseline across any number of supersessions.
    if(!s.attemptSerial){s.priorAttempt=s.attempt;s.priorError=s.error;}
    s.attempt=now;s.attemptSerial=++nextTicket_;s.error.clear();Dirty();
    return {now,e.lastSeen,e.login,e.specChanged,Active(k),0,s.attemptSerial};
}

void Tracker::Success(const Key& k,const std::string& scope,const Ticket& t,int64_t success,bool specVerified) {
    auto row=rows_.find(k);if(row==rows_.end()||!t.serial)return;
    auto scopeRow=row->second.scopes.find(scope);if(scopeRow==row->second.scopes.end())return;
    auto& e=row->second;auto& s=scopeRow->second;
    if(s.success>success||s.attempt>t.started||s.attemptSerial!=t.serial)return;
    s.success=success;s.attempt=0;s.attemptSerial=0;s.error.clear();s.deferredUntil=0;
    s.priorAttempt=0;s.priorError.clear();
    const auto verifiedStart=t.verificationStarted>0?std::min(t.started,t.verificationStarted):t.started;
    // Only an offline, post-grace request that did not overlap newer
    // activity covers the logout. Early manual pulls remain useful but dirty.
    if(!t.active&&!Active(k)&&e.lastSeen==t.seen&&e.login==t.login&&
       RefreshEngine::CanReconcileLogout(t.seen,verifiedStart))s.covered=std::max(s.covered,t.seen);
    if(specVerified&&e.specChanged==t.specChanged&&verifiedStart>=t.specChanged)s.specCovered=t.specChanged;
    Dirty();
}

void Tracker::Cancel(const Key& k,const std::string& scope,const Ticket& t) {
    auto row=rows_.find(k);if(row==rows_.end())return;
    auto it=row->second.scopes.find(scope);if(it==row->second.scopes.end())return;
    // Only the current speculative ticket may restore its baseline.
    // A completed failure or success has already retired its serial.
    auto& s=it->second;
    if(t.serial&&s.attempt==t.started&&s.attemptSerial==t.serial){
        s.attempt=s.priorAttempt;s.attemptSerial=0;s.error=std::move(s.priorError);
        s.priorAttempt=0;s.priorError.clear();Dirty();
    }
}

void Tracker::Defer(const Key& k,const std::string& scope,const Ticket& t,int64_t now) {
    auto row=rows_.find(k);if(row==rows_.end()||!t.serial)return;
    auto it=row->second.scopes.find(scope);if(it==row->second.scopes.end())return;
    auto& s=it->second;
    if(s.attempt!=t.started||s.attemptSerial!=t.serial)return;
    Cancel(k,scope,t);
    s.deferredUntil=std::max(s.deferredUntil,RefreshEngine::AddSeconds(now,5));Dirty();
}

void Tracker::FenceBindings(const std::string& account,const CharacterIdentity::Bindings& bindings) {
    CharacterIdentity::Id activeId=0;
    CharacterIdentity::Evidence activeEvidence;
    bool activeDetached=false,changed=false;
    for(auto it=rows_.begin();it!=rows_.end();){
        const auto& key=it->first;auto& entry=it->second;
        if(key.first!=account||key.second.empty()){++it;continue;}
        const auto b=bindings.find(key.second);
        if(b!=bindings.end()&&entry.bindingId==b->second.id&&entry.bindingRevision==b->second.revision&&entry.evidence==b->second.evidence){++it;continue;}
        if(active_==key){
            activeId=entry.bindingId;activeEvidence=entry.evidence;activeDetached=true;
            if(activeId>0){suspended_={account,activeId};suspendedEvidence_=activeEvidence;}
        }
        if(entry.bindingId>0&&CharacterIdentity::Normalize(entry.evidence)){
            entry.scopes.clear();
            detached_[{account,entry.bindingId}]={key.second,std::move(entry)};
        }else RetainUnresolvedLogin(key,std::max(entry.login,entry.historicalLogin));
        it=rows_.erase(it);changed=true;
    }
    if(activeDetached)active_={};
    for(const auto& [name,b]:bindings){
        const Key key{account,name};
        if(rows_.count(key))continue;
        Entry entry;
        const auto prior=detached_.find({account,b.id});
        if(prior!=detached_.end()&&prior->second.entry.evidence==b.evidence){
            entry=std::move(prior->second.entry);detached_.erase(prior);
        }
        entry.scopes.clear();entry.bindingId=b.id;entry.bindingRevision=b.revision;entry.evidence=b.evidence;
        rows_.emplace(key,std::move(entry));changed=true;
        if(activeDetached&&activeId==b.id&&activeEvidence==b.evidence){active_=key;suspended_={};}
    }
    if(changed){++loginRevision_;Dirty();}
}

Snapshot Tracker::Capture()const {
    Snapshot out{rows_,detached_,unresolvedLogins_,pendingPortable_};
    for(auto& [key,e]:out.rows){
        (void)key;
        for(auto& [name,s]:e.scopes){
            (void)name;
            // The save worker may run while transport is still queued.
            // Only completed attempts, not reservations, are durable.
            if(s.attemptSerial)s.attempt=s.priorAttempt;
            s.attemptSerial=0;s.error.clear();s.deferredUntil=0;
            s.priorAttempt=0;s.priorError.clear();
        }
    }
    for(auto& [ref,d]:out.detached){(void)ref;d.entry.scopes.clear();}
    return out;
}

void Tracker::Restore(Snapshot snapshot) {
    const auto validEntry=[](const Entry& e){
        if(e.bindingId<0||e.bindingRevision<0||e.historicalLogin<0||
           e.lastSeen<0||e.login<0||e.specChanged<0)return false;
        if(e.bindingId>0){
            const auto normalized=CharacterIdentity::Normalize(e.evidence);
            if(!normalized||!(*normalized==e.evidence))return false;
        }else if(e.bindingRevision||!(e.evidence==CharacterIdentity::Evidence{}))return false;
        for(const auto& [name,s]:e.scopes)
            if(!CharacterIdentity::Text(name)||s.success<0||s.attempt<0||
               s.covered<0||s.specCovered<0||s.attemptSerial||!s.error.empty()||s.deferredUntil||
               s.priorAttempt||!s.priorError.empty())return false;
        return true;
    };
    for(const auto& [key,e]:snapshot.rows)
        if(!CharacterIdentity::Text(key.first)||
           (!key.second.empty()&&!CharacterIdentity::Text(key.second))||
           (key.second.empty()&&e.bindingId)||!validEntry(e))
            throw std::runtime_error("Invalid activity identity");
    for(const auto& [ref,d]:snapshot.detached)
        if(!ref.Valid()||!CharacterIdentity::Text(d.name)||ref.id!=d.entry.bindingId||
           !validEntry(d.entry)||!d.entry.scopes.empty())
            throw std::runtime_error("Invalid detached activity");
    for(const auto& [key,stamp]:snapshot.unresolved)
        if((!key.first.empty()&&!CharacterIdentity::Text(key.first))||
           !CharacterIdentity::Text(key.second)||stamp<=0)
            throw std::runtime_error("Invalid unresolved login");
    for(const auto& [p,stamp]:snapshot.pending)
        if(!CharacterIdentity::Text(p.key.first)||!CharacterIdentity::Text(p.key.second)||
           !p.HasEvidence()||stamp<=0)
            throw std::runtime_error("Invalid pending login");
    Tracker next;
    next.rows_=std::move(snapshot.rows);next.detached_=std::move(snapshot.detached);
    next.unresolvedLogins_=std::move(snapshot.unresolved);next.pendingPortable_=std::move(snapshot.pending);
    next.loginRevision_=loginRevision_+1;
    *this=std::move(next); // no active identity or request ticket survives restart
}

Json EncodeLoginHistory(const std::map<Key,int64_t>& logins) {
    Json entries=Json::array();
    for(const auto& [k,stamp]:logins)
        if(!k.first.empty()&&!k.second.empty()&&stamp>0)
            entries.push_back({{"account",k.first},{"character",k.second},{"login",stamp}});
    return {{"format","alter_ego_character_logins"},{"version",1},{"entries",entries}};
}

std::map<Key,int64_t> DecodeLoginHistory(const Json& j) {
    if(j.at("format")!="alter_ego_character_logins"||j.at("version")!=1||!j.at("entries").is_array())
        throw std::runtime_error("Invalid login history");
    std::map<Key,int64_t> out;
    for(const auto& row:j.at("entries")){
        Key k{row.at("account").get<std::string>(),row.at("character").get<std::string>()};
        if(!row.at("login").is_number_integer())throw std::runtime_error("Invalid login timestamp");
        auto stamp=row.at("login").get<int64_t>();
        if(k.first.empty()||k.second.empty()||stamp<=0||!out.emplace(k,stamp).second)
            throw std::runtime_error("Invalid or duplicate login identity");
    }
    return out;
}

void MergeLoginHistory(std::map<Key,int64_t>& target,const std::map<Key,int64_t>& incoming) {
    for(const auto& [key,stamp]:incoming)target[key]=std::max(target[key],stamp);
}

void Observe(const std::string& account,const std::string& name,uint32_t spec,bool gameplay,int64_t now) {
    std::lock_guard<std::mutex> lock(Mutex());State().Observe(account,name,spec,gameplay,now);
}

bool Fresh(const Key& k,const std::string& scope,int64_t success,bool specSignal) {
    std::lock_guard<std::mutex> lock(Mutex());return State().Fresh(k,scope,success,Now(),specSignal);
}

bool Due(const Key& k,const std::string& scope,int64_t success,int64_t attempt,bool specSignal) {
    std::lock_guard<std::mutex> lock(Mutex());return State().Due(k,scope,success,attempt,Now(),specSignal);
}

Ticket Begin(const Key& k,const std::string& scope) {
    std::lock_guard<std::mutex> lock(Mutex());return State().Begin(k,scope,Now());
}

void Cancel(const Key& k,const std::string& scope,const Ticket& t) {
    std::lock_guard<std::mutex> lock(Mutex());State().Cancel(k,scope,t);
}

void Defer(const Key& k,const std::string& scope,const Ticket& t) {
    std::lock_guard<std::mutex> lock(Mutex());State().Defer(k,scope,t,Now());
}

void PersistenceFailure(const Key& k,const std::string& scope,const Ticket& t) {
    std::lock_guard<std::mutex> lock(Mutex());State().PersistenceFailure(k,scope,t);
}

void Success(const Key& k,const std::string& scope,const Ticket& t,int64_t stamp,bool specVerified) {
    std::lock_guard<std::mutex> lock(Mutex());State().Success(k,scope,t,stamp,specVerified);
}

std::atomic<bool>& SpecSignal(){static std::atomic<bool> enabled{true};return enabled;}

Tracker& State(){static Tracker state;return state;}

std::mutex& Mutex(){static std::mutex mutex;return mutex;}

Key ActiveKey(){std::lock_guard<std::mutex> lock(Mutex());return State().ActiveKey();}

CancelOnShutdown::~CancelOnShutdown() {
    if(Background::Workers().Stopping())
        for(const auto& [scope,ticket]:tickets_)Cancel(key_,scope,ticket);
}
}
