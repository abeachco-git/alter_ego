#pragma once
#include "Database.h"
#include "PrivateObservationCore.h"
#include <nlohmann/json.hpp>
#include <optional>
#include <limits>
#include <vector>
#include <map>
#include <set>
namespace AlterEgo::CharacterIdentity {struct Address;}
namespace AlterEgo::CharacterScopes {enum Scope : uint32_t;}
namespace AlterEgo::Cache::PrivateObservations {
using Json=nlohmann::json;
struct Value {
    std::string type;
    std::optional<int64_t> number{},rank{},done{};
    std::optional<std::string> text{};
};
using Fields=std::map<std::string,std::vector<Value>>;
Value Scalar(const Json& j,const std::string& type,bool nullable=false);
// Only approved simple account collections; rich and reset-sensitive records
// have different contracts. No network or public metadata dependency.
struct AccountCollectionPolicy { const char* field; bool text; size_t maximum; };
inline constexpr AccountCollectionPolicy AccountCollections[]={
    {"mount_types",true,4096},{"mount_skins",false,100000},
    {"gliders",false,100000},{"minis",false,100000},{"outfits",false,100000},
    {"dyes",false,100000},{"titles",false,100000},{"novelties",false,100000},
    {"jadebots",false,100000},{"skiffs",false,100000},{"mailcarriers",false,100000},
    {"emotes",true,4096},{"home_nodes",true,4096},{"home_cats",false,100000},
    {"account_recipes",false,100000},{"homestead_glyphs",true,4096}
};
// Existing authenticated skin ownership is not an additional-acquisition
// dataset. Its display cache also contains optimistic local unlock events.
inline constexpr AccountCollectionPolicy VerifiedSkinOwnership{"skin_ownership",false,100000};
const AccountCollectionPolicy& CollectionPolicy(const std::string& field);
void ValidateAccountCollection(const AccountCollectionPolicy& policy,const std::vector<Value>& rows);
Fields ProjectAccountCollection(const std::string& field,const Json& raw);
// Daily completion IDs deliberately do not enter the ordinary unlock list.
inline constexpr AccountCollectionPolicy DailyCraftingPolicy{"dailycrafting",true,4096};
struct DailyCraftingEvidence {int64_t epoch=0,receivedUs=0;};
bool DailyCraftingWindow(int64_t stamp,const DailyCraftingEvidence& evidence);
Fields ProjectDailyCrafting(const Json& raw);
// Rich endpoint rows use dedicated typed tags within the existing observation
// repository. Each endpoint has a single snapshot, including mastery points:
// totals first, then unlocked IDs, preserving both source array orders.
size_t ProgressMaximum(const std::string& field);
void ValidateAccountProgress(const std::string& field,const std::vector<Value>& rows);
Fields ProjectAccountProgress(const std::string& field,const Json& raw);
// Each independent field is all-or-nothing. A malformed optional field
// does not invalidate a different field or erase the previously saved value.

void Single(Fields& out,const Json& raw,const char* key,const char* name,const std::string& type,bool nullable=false);

Fields Account(const std::string& account,const Json& raw);
void Crafting(Fields& out,const Json& raw);
Fields Character(const CharacterIdentity::Address& address,const Json& raw,bool combined);
template<class T> inline void BindOptional(Database::Statement& q,int index,const std::optional<T>& value){
    if(value)q.Bind(index,*value);else q.BindNull(index);
}
// Caller owns transaction and (in runtime) credential/identity commit gate.
// Separate fields from replace-all CharacterRows to preserve narrow captures.
bool Store(Database::Connection& db,const std::string& account,const std::string& character,
                  int64_t binding,int64_t revision,const std::string& source,int64_t stamp,const Fields& fields,
                  std::optional<DailyCraftingEvidence> daily={});
bool Write(const std::string& root,const std::string& account,const std::string& character,
                  int64_t binding,int64_t revision,const std::string& source,int64_t stamp,const Fields& fields,
                  std::optional<DailyCraftingEvidence> daily={});
// Worker-only read from the same owner; nullopt is missing, an empty member
// vector with a watermark is a verified empty response.
struct AccountCollectionSnapshot { int64_t observedUs; std::vector<Value> members; std::optional<int64_t> resetEpoch{}; };
struct AccountObservationStamp {int64_t observedUs=0;std::optional<int64_t> resetEpoch{};};
AccountObservationStamp ValidateAccountStamp(int64_t stamp,std::optional<int64_t> epoch,const std::string& source);
// Header-only freshness read; never materializes a large member array.
AccountObservationStamp ReadAccountObservationStamp(Database::Connection& db,
        const std::string& account,const std::string& field,const std::string& source);
// Single joined statement keeps header and members on the same SQLite read
// snapshot, including when this helper is called without an outer transaction.
std::optional<AccountCollectionSnapshot> ReadAccountObservation(Database::Connection& db,
        const std::string& account,const std::string& field,const std::string& source,size_t maximum);
std::optional<AccountCollectionSnapshot> ReadAccountCollection(Database::Connection& db,
        const std::string& account,const std::string& field);
std::optional<AccountCollectionSnapshot> ReadAccountProgress(Database::Connection& db,
        const std::string& account,const std::string& field);
std::optional<AccountCollectionSnapshot> ReadDailyCrafting(Database::Connection& db,const std::string& account);
// Future authenticated callers must hold NativeAccounts::CommitIfCurrent for
// the exact admitted account. This adapter performs no network or admission.
bool CaptureAccountCollection(const std::string& root,const std::string& account,
        const std::string& field,const Json& raw,int64_t stamp);
// Future authenticated callers must hold the exact account commit gate.
bool CaptureAccountProgress(const std::string& root,const std::string& account,
        const std::string& field,const Json& raw,int64_t stamp);
bool StoreStructured(Database::Connection& db,const CharacterIdentity::Address& address,const std::string& field,
                            const std::string& source,int64_t stamp,const EquipmentValues& values);
bool StoreEquipment(Database::Connection& db,const CharacterIdentity::Address& address,bool tabs,int64_t stamp,const EquipmentValues& values);

bool CaptureEquipment(const std::string& root,const CharacterIdentity::Address& address,const Json& raw,bool tabs,int64_t stamp);
bool CaptureBuildTabs(const std::string& root,const CharacterIdentity::Address& address,const Json& raw,int64_t stamp);
// A complete tab index must also include the body required by the normal
// projection. A source-only partial observation never supersedes it.
bool CompleteSummaryTabs(const Json& raw,CharacterScopes::Scope scope);
// Partial combined lists are observations of the summary, not authoritative
// replacements for complete independently fetched tab sets. The existing
// completeness policy classifies them without changing admission/freshness.
bool CaptureSummaryStructures(const std::string& root,const CharacterIdentity::Address& address,
        const Json& raw,int64_t stamp,bool discovery);
// Guild metadata belongs to the account's verified guild access, not the
// guild-wide stash success. No stash row or success timestamp is required.
bool CaptureGuild(const std::string& root,const std::string& account,const std::string& guild,const Json& raw,int64_t stamp);
bool CaptureAccount(const std::string& root,const std::string& account,const Json& raw,int64_t stamp);
bool CaptureCharacter(const std::string& root,const CharacterIdentity::Address& address,const Json& raw,int64_t stamp,bool combined,bool discovery=false);
bool CaptureCrafting(const std::string& root,const CharacterIdentity::Address& address,const Json& rows,int64_t stamp);
}
