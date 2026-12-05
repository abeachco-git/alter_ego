#pragma once
// Portable runtime admission/qualification contract. Dataset parsers and
// durable observation merge belong to the Wiki reference persistence owner.
#include "AutoRefreshPolicy.h"
#include "HttpClient.h"
#include <optional>
#include <cstddef>
#include <cstdint>
namespace AlterEgo::WikiAcquisition {
namespace F=RefreshEngine;
using Dataset=F::ReferenceDataset;
struct Policy {int64_t interval,retry;};
inline constexpr Policy For(Dataset d){
    switch(d){
    case Dataset::Vendors:case Dataset::Containers:case Dataset::Collections:
    case Dataset::SkinItemAcquisition:return {30LL*86400,86400};
    case Dataset::EventSchedules:case Dataset::RaidBounties:case Dataset::DailyFractals:
    case Dataset::RecommendedFractals:case Dataset::FractalScales:case Dataset::VaultReference:return {7LL*86400,86400};
    case Dataset::SpecialEvents:return {6*3600,3600};
    default:return {0,0};
    }
}
enum class Demand { Browsing, Selected, DatasetRefresh, Dependent };
enum class Authorization { Automatic, Manual };
struct EvidenceAge {int64_t qualified=0,failedAttempt=0;};
inline F::Eligibility Eligibility(Dataset dataset,EvidenceAge age,int64_t now,bool manual=false){
    const auto p=For(dataset);
    if(!p.interval)return {};
    return F::TimedEligibility(age.qualified,age.failedAttempt,now,p.interval,manual,0,0,p.retry);
}
inline bool Meaningful(Demand demand,F::ScopeKind kind){
    switch(demand){
    case Demand::Browsing:return false;
    case Demand::Selected:return kind==F::ScopeKind::Entity||kind==F::ScopeKind::Relationship||kind==F::ScopeKind::Compound;
    case Demand::DatasetRefresh:return kind==F::ScopeKind::Dataset;
    case Demand::Dependent:return kind==F::ScopeKind::Dependent;
    }
    return false;
}
// Conservative offline/runtime ceilings; not bulk source pacing or page sizes.
struct Limits {
    size_t requests=8,continuations=4,dependencies=2,requestBytes=16*1024,
        responseBytes=4*1024*1024,totalResponseBytes=16*1024*1024;
};
class Budget {
    Limits limits_;
    size_t requests_=0,continuations_=0,dependencies_=0,bytes_=0;
    std::optional<uint64_t> nextOffset_;
    std::set<std::string> tokens_;
public:
    explicit Budget(Limits limits={}):limits_(limits){}
    bool Request(size_t bytes,bool continuation=false,bool dependency=false){
        if(!bytes||bytes>limits_.requestBytes||requests_>=limits_.requests||
           (continuation&&continuations_>=limits_.continuations)||
           (dependency&&dependencies_>=limits_.dependencies))return false;
        ++requests_;if(continuation)++continuations_;if(dependency)++dependencies_;return true;
    }
    // SMW offsets and MediaWiki opaque tokens are different continuation
    // contracts. Neither may loop or mix within one acquisition budget.
    bool ContinueOffset(size_t bytes,uint64_t current,uint64_t next){
        if(!tokens_.empty()||next<=current||(nextOffset_&&*nextOffset_!=current)||
           !Request(bytes,true))return false;
        nextOffset_=next;return true;
    }
    bool ContinueToken(size_t bytes,const std::string& token){
        if(nextOffset_||!F::ValidExactText(token)||tokens_.count(token)||!Request(bytes,true))return false;
        tokens_.insert(token);return true;
    }
    bool Response(size_t bytes){
        if(bytes>limits_.responseBytes||bytes>limits_.totalResponseBytes-bytes_)return false;
        bytes_+=bytes;return true;
    }
};
// A session is created only after legitimate root admission. Dependency
// admission cannot be invoked independently or inherit a bare manual flag.
// Single owning worker; the same budget covers root and dependent requests.
class Acquisition {
    F::ReferenceScope root_;
    Authorization authorization_;
    std::shared_ptr<F::ScopeClaim> claim_;
    Budget budget_;
    std::vector<F::ReferenceScope> dependencies_;
    Acquisition(F::ReferenceScope root,Authorization authorization,std::shared_ptr<F::ScopeClaim> claim,
                std::vector<F::ReferenceScope> dependencies,Limits limits):
        root_(std::move(root)),authorization_(authorization),claim_(std::move(claim)),
        budget_(limits),dependencies_(std::move(dependencies)){}
    static bool Same(const F::ReferenceScope& a,const F::ReferenceScope& b){return !(a<b)&&!(b<a);}
    static bool Related(const F::ReferenceScope& root,const F::ReferenceScope& dependent){
        if(!dependent.Valid()||dependent.kind!=F::ScopeKind::Dependent||
            dependent.source!=root.source||dependent.dataset!=root.dataset)return false;
        // Dataset scopes explicitly declare the exact dependency plan.
        // Entity/relationship scopes must name a root identity as the parent.
        if(root.kind==F::ScopeKind::Dataset)return true;
        const auto& parent=dependent.identities.front();
        return std::any_of(root.identities.begin(),root.identities.end(),[&](const auto& identity){
            return !(identity<parent)&&!(parent<identity);
        });
    }
public:
    Acquisition(const Acquisition&)=delete;
    Acquisition& operator=(const Acquisition&)=delete;
    static std::unique_ptr<Acquisition> Admit(const F::ReferenceScope& scope,Demand demand,Authorization authorization,
            EvidenceAge age,int64_t now,bool visible,std::vector<F::ReferenceScope> dependencies={},Limits limits={}){
        const bool manual=authorization==Authorization::Manual;
        if(scope.source!=F::ReferenceSource::Wiki||!scope.Valid()||!visible||
            demand==Demand::Dependent||!Meaningful(demand,scope.kind)||
            Background::Workers().Stopping()||!AutoRefreshPolicy::AllowRequest(manual,AutoRefreshPolicy::Dataset::PublicCatalog)||
            dependencies.size()>limits.dependencies)return {};
        for(size_t i=0;i<dependencies.size();++i){
            if(!Related(scope,dependencies[i]))return {};
            for(size_t j=0;j<i;++j)if(Same(dependencies[i],dependencies[j]))return {};
        }
        const auto eligible=Eligibility(scope.dataset,age,now,manual);
        if(!eligible.due){
            if(eligible.reason==F::WaitReason::Retry)
                ApiActivity::Session().ScopeAdmission(static_cast<size_t>(scope.source),0,0,1,0);
            return {};
        }
        auto claim=F::ClaimScope(scope,manual,For(scope.dataset).retry);
        if(!claim)return {};
        return std::unique_ptr<Acquisition>(new Acquisition(scope,authorization,std::move(claim),std::move(dependencies),limits));
    }
    bool Allowed(bool visible) const {
        return claim_->Active()&&visible&&!Background::Workers().Stopping()&&
            AutoRefreshPolicy::AllowRequest(authorization_==Authorization::Manual,AutoRefreshPolicy::Dataset::PublicCatalog);
    }
    // The original user intent authorizes only these exact planned child
    // scopes, not independent refreshes or bypass of a child's retry window.
    std::shared_ptr<F::ScopeClaim> AdmitDependent(const F::ReferenceScope& scope,EvidenceAge age,int64_t now,
                                                  bool visible,size_t requestBytes){
        if(!Allowed(visible)||!Related(root_,scope)||!Eligibility(scope.dataset,age,now,false).due)return {};
        auto planned=std::find_if(dependencies_.begin(),dependencies_.end(),[&](const auto& d){return Same(d,scope);});
        if(planned==dependencies_.end())return {};
        auto child=F::ClaimScope(scope,false,For(scope.dataset).retry);
        if(!child)return {};
        if(!budget_.Request(requestBytes,false,true))return {};
        dependencies_.erase(planned); // a child cannot repeatedly inherit the root authorization
        return child;
    }
    bool Request(size_t bytes,bool visible){return Allowed(visible)&&budget_.Request(bytes);}
    bool ContinueOffset(size_t bytes,uint64_t current,uint64_t next,bool visible){
        return Allowed(visible)&&budget_.ContinueOffset(bytes,current,next);
    }
    bool ContinueToken(size_t bytes,const std::string& token,bool visible){
        return Allowed(visible)&&budget_.ContinueToken(bytes,token);
    }
    bool Response(size_t bytes){return budget_.Response(bytes);}
    ApiActivity::Reason Reason() const {
        return authorization_==Authorization::Manual?ApiActivity::Reason::Manual:ApiActivity::Reason::Visible;
    }
    void Finish(ApiActivity::ScopeOutcome outcome,bool retained=false){claim_->Finish(outcome,retained);}
};
inline std::unique_ptr<Acquisition> Admit(const F::ReferenceScope& scope,Demand demand,EvidenceAge age,int64_t now,bool visible,
        Authorization authorization=Authorization::Automatic,std::vector<F::ReferenceScope> dependencies={},Limits limits={}){
    return Acquisition::Admit(scope,demand,authorization,age,now,visible,std::move(dependencies),limits);
}
// The legacy consumers share this actual-attempt lifecycle. Record only
// durable failure evidence after real transport entry and while not paused.
// Call Complete only after successful publication; otherwise unwinding
// records a failed attempt, or releases unattempted/cancelled ownership.
template<class Stop,class Record> class LegacyAttempt {
    const std::shared_ptr<F::ScopeClaim> claim_;
    Stop stop_;
    Record record_;
    bool attempted_=false,finished_=false;
public:
    LegacyAttempt(std::shared_ptr<F::ScopeClaim> claim,Stop stop,Record record):
        claim_(std::move(claim)),stop_(std::move(stop)),record_(std::move(record)){}
    LegacyAttempt(const LegacyAttempt&)=delete;
    LegacyAttempt& operator=(const LegacyAttempt&)=delete;
    ~LegacyAttempt(){
        if(finished_)return;
        using O=ApiActivity::ScopeOutcome;
        if(stop_()){claim_->Finish(O::Cancelled,true);return;}
        if(!attempted_){claim_->Finish(O::Unattempted,true);return;}
        try{record_();}catch(...){}
        claim_->Finish(stop_()?O::Cancelled:O::Failed,true);
    }
    bool& Attempted(){return attempted_;}
    void Observe(const Skinventory::HttpResponse& response){attempted_=attempted_||response.attempted;}
    void Complete(ApiActivity::ScopeOutcome outcome,bool retained=false){
        finished_=true;claim_->Finish(outcome,retained);
    }
};
enum class Qualification { Complete, Partial, Empty, Unavailable, Invalid, Cancelled, Unattempted };
// Supplied by source-specific parsers; HTTP success alone sets none of these.
// Absence/removal authority is false until the dataset contract proves it.
struct SourceEvidence {
    bool attempted=false,cancelled=false,transportComplete=false;
    bool envelope=false,bounded=false,scope=false,consistent=false,noErrors=false,warningsQualified=false;
    bool paginationComplete=false,dependenciesComplete=false,coverageProven=false;
    bool hasQualifiedFacts=false,authoritativeEmpty=false;
    enum class Removal { None, ExplicitFact, CompleteScope } removal=Removal::None;
};
inline bool ValidEnvelope(const SourceEvidence& e){
    return e.attempted&&!e.cancelled&&e.transportComplete&&e.envelope&&e.bounded&&e.scope&&
        e.consistent&&e.noErrors&&e.warningsQualified;
}
inline Qualification Qualify(const SourceEvidence& e){
    if(e.cancelled)return Qualification::Cancelled;
    if(!e.attempted)return Qualification::Unattempted;
    if(!e.transportComplete)return Qualification::Unavailable;
    if(!ValidEnvelope(e))return Qualification::Invalid;
    const bool complete=e.paginationComplete&&e.dependenciesComplete&&e.coverageProven;
    if(e.hasQualifiedFacts)return complete?Qualification::Complete:Qualification::Partial;
    return complete&&e.authoritativeEmpty?Qualification::Empty:Qualification::Invalid;
}
inline bool CompleteCoverage(Qualification q){return q==Qualification::Complete||q==Qualification::Empty;}
inline bool AdvanceCoverage(Qualification q,int64_t observed,int64_t prior){
    return CompleteCoverage(q)&&observed>0&&observed>prior;
}
inline bool ApplyFact(Qualification q,int64_t observed,int64_t prior,bool unambiguous){
    return (q==Qualification::Complete||q==Qualification::Partial)&&unambiguous&&observed>0&&observed>prior;
}
// A qualified Wiki fact can be retained without a resolved ArenaNet mapping.
// Only a qualified exact association can replace a previous qualified mapping.
enum class Association { Unresolved, Qualified, Ambiguous };
inline bool ApplyAssociation(Qualification q,int64_t observed,int64_t prior,Association association){
    return association==Association::Qualified&&ApplyFact(q,observed,prior,true);
}
inline bool AllowRemoval(const SourceEvidence& evidence,int64_t observed,int64_t prior){
    const auto q=Qualify(evidence);
    if(evidence.removal==SourceEvidence::Removal::ExplicitFact)return ApplyFact(q,observed,prior,true);
    return evidence.removal==SourceEvidence::Removal::CompleteScope&&AdvanceCoverage(q,observed,prior);
}
// MediaWiki revision IDs, not SMW query hashes or modification timestamps.
// The caller proves exact canonical page identity and the dependency set.
// This predicate never stamps an observation; the observed request time
// must be used by the persistence owner when the proof is accepted.
struct PageRevision {
    uint64_t pageId=0,revisionId=0;
    std::string exactTitle;
    bool Valid() const {return pageId&&revisionId&&F::ValidExactText(exactTitle);}
    bool operator==(const PageRevision& b) const {
        return std::tie(pageId,revisionId,exactTitle)==std::tie(b.pageId,b.revisionId,b.exactTitle);
    }
};
struct RevisionSet {
    PageRevision primary;
    std::vector<PageRevision> dependencies{};
    bool dependenciesComplete=false;
    // Nonzero dataset/parser qualification contract version, advanced on any material change.
    uint32_t qualificationContract=0;
    bool Valid() const {
        if(!primary.Valid()||!qualificationContract||!dependenciesComplete||dependencies.size()>16)return false;
        std::set<uint64_t> ids{primary.pageId};
        std::set<std::string> titles{primary.exactTitle};
        for(const auto& d:dependencies)
            if(!d.Valid()||!ids.insert(d.pageId).second||!titles.insert(d.exactTitle).second)return false;
        return true;
    }
};
inline bool CanReverifyUnchangedPage(Qualification priorQualification,const F::ReferenceScope& priorScope,
    const RevisionSet& prior,const F::ReferenceScope& observedScope,const RevisionSet& observed,const SourceEvidence& e){
    return CompleteCoverage(priorQualification)&&priorScope.Valid()&&observedScope.Valid()&&
        !(priorScope<observedScope)&&!(observedScope<priorScope)&&prior.Valid()&&observed.Valid()&&
        ValidEnvelope(e)&&e.paginationComplete&&e.dependenciesComplete&&
        prior.qualificationContract==observed.qualificationContract&&
        prior.primary==observed.primary&&prior.dependencies.size()==observed.dependencies.size()&&
        std::is_permutation(prior.dependencies.begin(),prior.dependencies.end(),observed.dependencies.begin());
}
inline ApiActivity::ScopeOutcome Outcome(Qualification q){
    using O=ApiActivity::ScopeOutcome;
    switch(q){
    case Qualification::Complete:return O::Complete;
    case Qualification::Partial:return O::Partial;
    case Qualification::Empty:return O::Empty;
    case Qualification::Unavailable:return O::Failed;
    case Qualification::Invalid:return O::Invalid;
    case Qualification::Cancelled:return O::Cancelled;
    default:return O::Unattempted;
    }
}
} // namespace AlterEgo::WikiAcquisition
