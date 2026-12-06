#pragma once
// Canonical portable Wiki-only relationships. No transport or UI dependencies.
#include "WikiQualification.h"
#include <cstddef>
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
enum class Field { Quantity, VendorAvailability, Availability, Section, Selection, Notes, Condition };
enum class Availability { Unknown, Current, Historical };
enum class Selection { Unknown, Choice, Random, Guaranteed };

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
bool ValidScope(const Scope&);
inline bool ValidCostType(const ScopeIdentity& i){return i.Valid()&&(i.type==EntityType::Item||i.type==EntityType::Currency);}
// Complete-list evidence is independent of component/mapping ages.
// A newer observation of an unchanged component may preserve completeness.
bool CoherentCompleteCosts(const Relationship&);
bool ValidRelationship(const Relationship&,const Scope&,int64_t maximumObserved);
MergeResult Merge(Database::Connection&,const Observation&,int64_t observed,Origin origin=Origin::Live);
// Typed staged-database merge only; transport, publication and reports are host concerns.
// Retains fresher local fields, imports no local retry state, and validates the source.
MergeResult MergePortable(Database::Connection& destination,Database::Connection& source,int64_t maximumObserved);
// Caller owns both transactions and has verified the exact source and destination layouts.
MergeResult MergePortableRows(Database::Connection& destination,Database::Connection& source,int64_t maximumObserved);
void VerifyPortableRows(Database::Connection& source,int64_t maximumObserved);
Age ReadAge(Database::Connection&,const Scope&);
void RecordAttempt(Database::Connection&,const Scope&,int64_t observed);
// Caller supplies separately qualified exact typed cost association; no name join.
// Does not restamp price or relationship evidence.
bool AssociateCost(Database::Connection&,int64_t relationship,const std::string& exactReference,
                   const ScopeIdentity& qualified,int64_t observed,const std::string& sourceKey);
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
inline bool LocalVendorProof(const std::string& source){
    return source.rfind(LocalVendorItemProof,0)==0||source.rfind(LocalVendorCoinProof,0)==0;
}
// Independently qualified source-token evidence, not an ArenaNet name match.
// A caller must establish that this exact vendor token (not a similarly
// named page) denotes the typed resource throughout the accepted contract.
// Reuse the existing cost mapping fields; conflicting evidence prevents
// propagation. No source discovery is performed here.
size_t AssociateCostToken(Database::Connection&,const std::string& exactReference,
    const ScopeIdentity& qualified,int64_t observed,const std::string& sourceKey);
// Independent, exact page/type/ID proof; caller must qualify the association.
bool AssociateEndpoint(Database::Connection&,int64_t relationship,bool subject,
                       const std::string& page,const ScopeIdentity& qualified,int64_t observed,
                       const std::string& sourceKey);
// Queries own coherent read transactions and return owned results.
// Legacy read-only layouts yield no structured relationship rows.
// Page keys use ScopeIdentity::Page; numeric lookups retain their exact type.
std::vector<Relationship> ByEndpoint(Database::Connection&,Kind,bool subject,const ScopeIdentity&);
std::vector<Relationship> ByCost(Database::Connection&,const ScopeIdentity&);
// Local-only bounded projection of explicitly associated sold items.
std::vector<Relationship> QualifiedVendorOffers(Database::Connection&,size_t limit,bool& truncated);
std::vector<Relationship> ByCostReference(Database::Connection&,const std::string& exactReference);
Availability ReadAvailability(const Relationship&,Field);
Selection ReadSelection(const Relationship&);
}
