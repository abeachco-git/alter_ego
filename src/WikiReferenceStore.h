#pragma once
// Canonical portable Wiki-only relationships. No transport or UI dependencies.
#include "WikiQualification.h"
#include <cstddef>
#include <map>
#include <functional>
#include <set>
#include <limits>
#include <optional>
#include <vector>

namespace AlterEgo::Database {class Connection;}
namespace AlterEgo::WikiReference {
using RefreshEngine::EntityType;
using RefreshEngine::ReferenceDataset;
using RefreshEngine::ScopeRole;
using RefreshEngine::ScopeIdentity;
using WikiAcquisition::Association;
using WikiAcquisition::Qualification;

enum class Kind { Vendor, Container, Collection, Set, SkinAssociation, AchievementRequirement, AchievementReward };
enum class Field { Quantity, VendorAvailability, Availability, Section, Selection, Notes, Condition,
    RequirementPage, CollectionPage, DailyCap, WeeklyCap, SeasonalCap, CharacterCap, TotalCap };
inline bool RestrictionField(Field f){return f>=Field::RequirementPage&&f<=Field::TotalCap;}
enum class Availability { Unknown, Current, Historical };
enum class Selection { Unknown, Choice, Random, Guaranteed };
// Observed Wiki archived vendor subpage convention, independent of offer status.
inline bool HistoricalVendorPage(const std::string& page){
    return page.size()>11&&(page.compare(page.size()-11,11,"/historical")==0||
                            page.compare(page.size()-11,11,"/Historical")==0);
}

struct Identity {
    EntityType type=EntityType::Item;
    std::string page;
    std::optional<uint32_t> id;
    Association association=Association::Unresolved;
    int64_t observed=0;
    std::vector<uint32_t> candidates; // exact ambiguous evidence, never reverse-linked
    int64_t candidateAt=0;
    std::string associationSource,candidateSource;
};
// A retained ID remains stored evidence, not an active join during a dispute.
inline bool EndpointContradicted(const Identity& i){
    if(!i.id||i.candidateAt<i.observed)return false;
    for(auto candidate:i.candidates)if(candidate!=*i.id)return true;
    return false;
}
inline bool QualifiedEndpoint(const Identity& i){
    return i.association==Association::Qualified&&i.id&&!EndpointContradicted(i);
}
struct Fact {
    Field field=Field::Quantity;
    std::string value;
    int64_t observed=0;
    std::string sourceKey;
};
struct Cost {
    // Exact source currency/item text, not a guessed Wiki title or ArenaNet ID.
    std::string reference;
    int64_t amount=0;
    int64_t observed=0;
    std::optional<ScopeIdentity> mapped;
    int64_t mappedAt=0;
    std::string sourceKey,mappingSource;
    // Raw amount is retained; multiplier converts to the mapped resource's canonical unit.
    int64_t unitMultiplier=1;
};
struct Location { std::string page; int64_t observed=0; std::string sourceKey; };
struct Relationship {
    Kind kind=Kind::Vendor;
    int64_t rowId=0; // assigned by repository, not a source ID
    std::string sourceKey;
    // The independently qualified collection group that supplied a direct Has skin link.
    std::string sourceContext;
    Identity subject,object; // vendor -> sold item, container -> child, group -> member
    int64_t observed=0;
    std::vector<Fact> facts;
    std::vector<Cost> costs;
    // Positive only if the entire jointly required cost list was observed.
    int64_t costsCompleteAt=0;
    std::vector<Location> locations;
};
struct Scope {
    ReferenceDataset dataset=ReferenceDataset::Vendors;
    ScopeRole role=ScopeRole::SoldItem;
    std::string page;
    uint64_t offset=0;
};
struct Observation {
    Scope scope;
    Qualification qualification=Qualification::Invalid;
    std::vector<Relationship> relationships;
    std::optional<uint64_t> continuation;
    size_t rejected=0;
};
struct Age { int64_t qualified=0,coverage=0,attempt=0; };
enum class Origin { Live, Seed };
struct MergeResult { size_t retained=0,merged=0,conflicts=0; };

// Supported targeted SMW contracts. No inferred complete/empty/removal coverage.
// Source parsing accepts independently qualified fields and isolates malformed rows.
Observation ParseSmw(const std::string& body,const Scope&,int64_t observed);

// Schema is installed by the sole Wiki owner, not by individual consumers.
void CreateSchema(Database::Connection&);
void CreateAmountSchema(Database::Connection&);
bool HasAmountSchema(Database::Connection&);
void CreateResourceSchema(Database::Connection&);
bool HasResourceSchema(Database::Connection&);
// Independent source class and explicitly linked alias, not a numeric ID.
// Only wallet storage is currently qualified. Other classes remain unknown.
struct WalletResource {
    std::string reference,canonical;
    int64_t observed=0,revision=0;
};
std::vector<WalletResource> ParseWalletResources(const std::string& body,int64_t observed);
bool ValidWalletResource(const WalletResource&,int64_t maximumObserved);
std::vector<WalletResource> ReadWalletResources(Database::Connection&,int64_t maximumObserved);
size_t MergeWalletResources(Database::Connection&,const std::vector<WalletResource>&,int64_t maximumObserved);
Age ReadWalletAge(Database::Connection&);
void RecordWalletAttempt(Database::Connection&,int64_t observed);
bool ValidScope(const Scope&);
inline bool ValidCostType(const ScopeIdentity& i){return i.Valid()&&(i.type==EntityType::Item||i.type==EntityType::Currency);}
// The only noncanonical units supported by the qualified source contract
// are monetary denominations. This is not a resource whitelist.
inline int64_t MonetaryMultiplier(const std::string& reference){
    if(reference=="Coin"||reference=="Copper")return 1;
    if(reference=="Silver")return 100;
    if(reference=="Gold")return 10000;
    return 0;
}
inline bool ValidCostUnits(const std::string& reference,const ScopeIdentity& identity,int64_t multiplier){
    if(!ValidCostType(identity))return false;
    const auto denomination=MonetaryMultiplier(reference);
    if(identity.type==EntityType::Currency&&identity.id==1&&denomination)
        return multiplier==denomination;
    return multiplier==1;
}
// Never silently treat an older noncanonical mapping as copper.
// Overflow remains an unknown amount, not an affordable zero-price offer.
inline std::optional<int64_t> CanonicalCostAmount(const Cost& c){
    if(!c.mapped||!ValidCostUnits(c.reference,*c.mapped,c.unitMultiplier)||c.amount<0||
        c.amount>std::numeric_limits<int64_t>::max()/c.unitMultiplier)return {};
    return c.amount*c.unitMultiplier;
}
// Complete-list evidence is independent of component/mapping ages.
// A newer observation of an unchanged component may preserve completeness.
bool CoherentCompleteCosts(const Relationship&);
bool ValidRelationship(const Relationship&,const Scope&,int64_t maximumObserved);
MergeResult Merge(Database::Connection&,const Observation&,int64_t observed,Origin origin=Origin::Live);
// Typed staged-database merge only; transport, publication and reports are host concerns.
// Retains fresher local fields, imports no local retry state, and validates the source.
MergeResult MergePortable(Database::Connection& destination,Database::Connection& source,int64_t maximumObserved);
// Caller owns both transactions and has verified the exact source and destination layouts.
// StandaloneSeed additionally qualifies every portable scope age in the
// same pass; the caller must roll back on any validation failure.
enum class PortableMergeMode { Observations, StandaloneSeed };
MergeResult MergePortableRows(Database::Connection& destination,Database::Connection& source,int64_t maximumObserved,
    PortableMergeMode mode=PortableMergeMode::Observations,const std::function<void()>& checkpoint={});
void VerifyPortableRows(Database::Connection& source,int64_t maximumObserved,const std::function<void()>& checkpoint={});
Age ReadAge(Database::Connection&,const Scope&);
void RecordAttempt(Database::Connection&,const Scope&,int64_t observed);
// Caller supplies separately qualified exact typed cost association; no name join.
// Does not restamp price or relationship evidence.
bool AssociateCost(Database::Connection&,int64_t relationship,const std::string& exactReference,
                   const ScopeIdentity& qualified,int64_t observed,const std::string& sourceKey,int64_t multiplier=1);
// Exact same-vendor sold-item evidence; missing facts are not contradictions.
struct VendorResourceWitness {
    std::optional<ScopeIdentity> identity;
    int64_t observed=0;
    std::string source;
    bool conflicting=false;
};
VendorResourceWitness ReadVendorResourceWitness(Database::Connection&,const std::string& vendor,const std::string& exactReference);
bool VendorResourceConflict(Database::Connection&,const std::string& vendor,const std::string& reference,const ScopeIdentity&);
inline constexpr const char* LocalVendorItemProof="qualified-local-vendor-item:";
inline constexpr const char* LocalVendorCoinProof="qualified-local-vendor-coin:";
inline constexpr const char* LocalWalletProof="qualified-local-wallet-class:";
inline bool WalletClassProof(const std::string& source){return source.rfind(LocalWalletProof,0)==0;}
bool WalletClassConflict(Database::Connection&,const std::string& reference);
inline bool LocalVendorProof(const std::string& source){
    return source.rfind(LocalVendorItemProof,0)==0||source.rfind(LocalVendorCoinProof,0)==0||WalletClassProof(source);
}
// Independently qualified source-token evidence, not an ArenaNet name match.
// A caller must establish that this exact vendor token (not a similarly
// named page) denotes the typed resource throughout the accepted contract.
// Reuse the existing cost mapping fields; conflicting evidence prevents
// propagation. No source discovery is performed here.
size_t AssociateCostToken(Database::Connection&,const std::string& exactReference,
    const ScopeIdentity& qualified,int64_t observed,const std::string& sourceKey,int64_t multiplier=1);
// Independent, exact page/type/ID proof; caller must qualify the association.
bool AssociateEndpoint(Database::Connection&,int64_t relationship,bool subject,
                       const std::string& page,const ScopeIdentity& qualified,int64_t observed,
                       const std::string& sourceKey);
// The caller owns a coherent transaction. Candidate IDs are vetoes, not joins.
using PageKey=std::pair<EntityType,std::string>;
struct PageIdentityEvidence {std::set<uint32_t> ids,skinIds;bool missing=false;};
using PageEvidence=std::map<PageKey,PageIdentityEvidence>;
PageEvidence ReadPageEvidence(Database::Connection&,const std::string& page={});
struct PageEndpointProof {PageKey key;uint32_t id=0;int64_t observed=0;};
size_t PersistMissingEndpoints(Database::Connection&,const std::vector<PageEndpointProof>&,
    const std::string& source,const std::function<void()>& checkpoint={});
// A skin-level route is not an exact purchased item. All independently
// known numeric candidates must belong to the verified same-skin group.
struct SkinPageProof {uint32_t skin=0;std::set<uint32_t> items;int64_t observed=0;};
using SkinPageProofs=std::map<std::string,SkinPageProof>;
std::vector<std::pair<uint32_t,Relationship>> SkinPageRows(Database::Connection&,Kind,
    const SkinPageProofs&,size_t limit,bool& truncated);
// Queries own coherent read transactions and return owned results.
// Legacy read-only layouts yield no structured relationship rows.
// Page keys use ScopeIdentity::Page; numeric lookups retain their exact type.
std::vector<Relationship> ByEndpoint(Database::Connection&,Kind,bool subject,const ScopeIdentity&);
std::vector<Relationship> ByCost(Database::Connection&,const ScopeIdentity&);
// Local-only bounded projection of explicitly associated sold items.
std::vector<Relationship> QualifiedVendorOffers(Database::Connection&,size_t limit,bool& truncated);
// Host-only keyset page; includes page-only offers, whose cost identities
// can qualify independently of the sold-item numeric association.
std::vector<Relationship> VendorQualificationPage(Database::Connection&,int64_t after,size_t limit,bool& more);
// Shopping: exact deterministic sold-item IDs are selected before the offer budget.
std::vector<Relationship> QualifiedVendorOffers(Database::Connection&,const std::set<uint32_t>& items,size_t limit,bool& truncated);
std::vector<Relationship> ByCostReference(Database::Connection&,const std::string& exactReference);
Availability ReadAvailability(const Relationship&,Field);
Selection ReadSelection(const Relationship&);
}
