#pragma once
// Portable runtime admission/qualification contract. Dataset parsers and
// durable observation merge belong to the Wiki reference persistence owner.
#include "AutoRefreshPolicy.h"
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
    case Dataset::EventSchedules:case Dataset::RaidFractalRotations:
    case Dataset::VaultReference:return {7LL*86400,86400};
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
       Background::Workers().Stopping()||!AutoRefreshPolicy::AllowRequest(manual,AutoRefreshPolicy::Dataset::PublicCatalog)||
       !Eligibility(scope.dataset,age,now,manual).due)return {};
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
public:
    explicit Budget(Limits limits={}):limits_(limits){}
    bool Request(size_t bytes,bool continuation=false,bool dependency=false){
        if(!bytes||bytes>limits_.requestBytes||requests_>=limits_.requests||
           (continuation&&continuations_>=limits_.continuations)||
           (dependency&&dependencies_>=limits_.dependencies))return false;
        ++requests_;if(continuation)++continuations_;if(dependency)++dependencies_;return true;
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
    bool envelope=false,bounded=false,scope=false,consistent=false,noErrors=false;
    bool paginationComplete=false,dependenciesComplete=false,coverageProven=false;
    bool hasQualifiedFacts=false,authoritativeEmpty=false,authoritativeRemoval=false;
};
inline Qualification Qualify(const SourceEvidence& e){
    if(e.cancelled)return Qualification::Cancelled;
    if(!e.attempted)return Qualification::Unattempted;
    if(!e.transportComplete)return Qualification::Unavailable;
    if(!e.envelope||!e.bounded||!e.scope||!e.consistent||!e.noErrors)return Qualification::Invalid;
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
inline bool AllowRemoval(const SourceEvidence& evidence,int64_t observed,int64_t prior){
    return evidence.authoritativeRemoval&&AdvanceCoverage(Qualify(evidence),observed,prior);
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
