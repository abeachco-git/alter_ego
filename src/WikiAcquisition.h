#pragma once
// Portable runtime admission/qualification contract. Dataset parsers and
// durable observation merge belong to the Wiki reference persistence owner.
#include "AutoRefreshPolicy.h"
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
enum class Demand { Browsing, Selected, DatasetRefresh, Dependent, Manual };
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
    case Demand::Manual:return kind!=F::ScopeKind::Dependent;
    }
    return false;
}
inline std::shared_ptr<F::ScopeClaim> Admit(const F::ReferenceScope& scope,Demand demand,EvidenceAge age,int64_t now,bool visible){
    const bool manual=demand==Demand::Manual;
    if(scope.source!=F::ReferenceSource::Wiki||!scope.Valid()||!visible||!Meaningful(demand,scope.kind)||
       Background::Workers().Stopping()||!AutoRefreshPolicy::AllowRequest(manual,AutoRefreshPolicy::Dataset::PublicCatalog))return {};
    const auto eligibility=Eligibility(scope.dataset,age,now,manual);
    if(!eligibility.due){
        if(eligibility.reason==F::WaitReason::Retry)
            ApiActivity::Session().ScopeAdmission(static_cast<size_t>(scope.source),0,0,1,0);
        return {};
    }
    return F::ClaimScope(scope,manual,For(scope.dataset).retry);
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
    bool Valid() const {
        if(!primary.Valid()||!dependenciesComplete||dependencies.size()>16)return false;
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
