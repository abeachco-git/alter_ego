#pragma once
// Shared source qualification rules; no worker, transport or registry dependencies.
#include "ReferenceScope.h"
#include <set>
namespace AlterEgo::WikiAcquisition {
namespace F=RefreshEngine;
enum class Qualification { Complete, Partial, Empty, Unavailable, Invalid, Cancelled, Unattempted, NoFacts };
// Supplied by source-specific parsers; HTTP success alone sets none of these.
// Absence/removal authority is false until the dataset contract proves it.
struct SourceEvidence {
    bool attempted=false,cancelled=false,transportComplete=false;
    bool envelope=false,bounded=false,scope=false,consistent=false,noErrors=false,warningsQualified=false;
    bool paginationComplete=false,dependenciesComplete=false,coverageProven=false;
    bool hasQualifiedFacts=false,authoritativeEmpty=false;
    bool observedEmpty=false; // qualified response, not authoritative absence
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
    if(complete&&e.authoritativeEmpty)return Qualification::Empty;
    return e.observedEmpty?Qualification::NoFacts:Qualification::Invalid;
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
}
