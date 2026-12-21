#pragma once
#include "CollectionCompletion.h"
#include "ItemMetadataCache.h"
#include "NativeInventoryCore.h"
#include "PrivateObservations.h"
#include "AccountCacheSchema.h"
#include "CharacterIdentityRuntime.h"
#include "PublicCurrencyStore.h"
#include "AdditionalCatalogStore.h"
#include "UntrustedInput.h"
#include <map>
#include <tuple>
#include <optional>
#include <functional>
#include <string_view>
namespace AlterEgo::NativeInventory {
struct ScopeState {std::string account,scope,character,status;int64_t attempted=0,success=0;
    // Read projection only: newer independently verified storage evidence
    // contradicts retained API stock. Not an API attempt or failure.
    bool liveConflict=false;
    // Aggregate warning remains, but item-scoped contradictions are not
    // a structural scope failure and cannot fence unrelated API stock.
    bool liveConflictScoped=false;
    // Original API request watermark, even for an empty successful scope.
    int64_t apiObservedUs=0;
};
struct Row {Slot slot;std::string name,rarity,type,chat;int64_t captured=0;std::optional<int64_t> materialCategory;std::string subtype,armorWeight;int64_t apiObservedUs=0;};
// Only confirmed ordinary definitions establish fixed physical ownership.
// Missing metadata preserves the independently observed location, but cannot
// distinguish a normal item from a reusable Armory selection.
template<class Evidence> inline bool FixedEquipmentDefinition(const Evidence& e){
    return !e.slot.armoryReference&&(e.rarity=="Ascended"||e.rarity=="Exotic"||
        e.rarity=="Rare"||e.rarity=="Masterwork"||e.rarity=="Fine"||e.rarity=="Basic"||e.rarity=="Junk");
}
// A legendary-selected effect is a configuration identity, not the actual
// Armory unlock or an ordinary same-name upgrade. Only classify qualified
// equipment definitions: unknown metadata must not manufacture a zero.
template<class Evidence> inline bool SelectedLegendaryEffect(const Evidence& row){
    if(row.slot.scope!="Equipment"||row.rarity!="Legendary")return false;
    const auto named=[&](std::string_view prefix){
        return row.name.size()>prefix.size()&&row.name.compare(0,prefix.size(),prefix)==0;
    };
    return (row.type=="UpgradeComponent"&&(named("Superior Rune of ")||named("Superior Sigil of ")))||
        ((row.type=="Relic"||row.type=="UpgradeComponent")&&named("Relic of "));
}
template<class Evidence> inline bool DisplayOwnershipUnknown(const Evidence& row,int64_t known){
    const auto& s=row.slot;
    // An exact Armory reference remains usage-only when a character/storage
    // filter excludes its account-wide quantity. Do not change unknown bags.
    return !SelectedLegendaryEffect(row)&&!(LiveUsageOnly(s)&&s.armoryReference)&&LiveOwnershipUnknown(s,known);
}
// Account-keyed semantic ownership, independent of the API source rows.
struct ArmoryMember {
    Row row;
    int64_t memberUs=0,quantityUs=0;
};
struct ArmorySnapshot {
    int64_t latestUs=0,completeUs=0;
    std::map<uint32_t,ArmoryMember> members;
    // A complete current membership AND current quantities cover the endpoint.
    bool CompleteQuantities()const{
        return completeUs>0&&completeUs==latestUs&&!members.empty()&&
            std::all_of(members.begin(),members.end(),[&](const auto& r){
                return r.second.memberUs==latestUs&&r.second.quantityUs==latestUs;
            });
    }
};
struct BagRow {std::string account,character;BagContainer container;int64_t captured=0;};
struct ItemPresentation {std::string icon,description;Json details=Json::object();bool complete=false;};
enum class WalletEvidence {Unknown,Api,LegacyApi,Live};
// Independently retrieved API evidence displaced by a newer Live winner.
// A present observation with no value is an omitted currency, not numeric zero.
struct WalletApiFallback {std::optional<int64_t> value;int64_t observedUs=0;WalletEvidence source=WalletEvidence::Unknown;};
struct WalletRow {std::string account,name,description;uint32_t id=0;int64_t value=0;int order=0;std::string icon;bool iconKnown=false;
    WalletEvidence source=WalletEvidence::Unknown;int64_t observedUs=0;
    std::optional<WalletApiFallback> apiFallback{};};
struct GuildRow {std::string id,name,tag,status;int64_t attempted=0,success=0,coins=0;std::vector<Row> rows,nonStock;std::vector<GuildSection> sections;};
struct MaterialCategoryPresentation {std::string name;std::optional<int64_t> order;std::map<uint32_t,size_t> itemOrder;};
struct AccountFact {int64_t observedUs=0;std::optional<int64_t> number;std::optional<std::string> text;};
using AccountFacts=std::map<std::string,AccountFact>;
struct Projection {
    std::vector<WalletRow> wallet;
    std::map<std::string,int64_t> completeWalletUs; // independently complete ordinary native map
    std::map<std::string,GuildRow> guilds;
    std::map<std::string,std::set<std::string>> guildAccess;
    std::map<uint32_t,ItemFlags> flags;
    // Derived ownership rows; qualified API equipment references may retain
    // a zero contribution solely to preserve their observed location.
    std::vector<Row> rows;
    // Independently retained newer Live positions, never included in stock.
    std::vector<LiveItemEvidence> liveItems;
    std::map<std::string,ArmorySnapshot> liveArmory;
    std::set<std::string> selectedArmory; // derived view only; never an API receipt
    // Reported null slots (id == 0) and zero-count item observations. Never stock,
    // never indexed for ownership, and never a reason for public metadata demand.
    std::vector<Row> nonStock;
    std::vector<BagRow> bags;
    std::map<uint32_t,ItemPresentation> metadata;
    std::map<int64_t,MaterialCategoryPresentation> materialCategories;
    std::vector<ScopeState> states;
    std::map<std::string,std::set<std::string>> rosters;
    std::map<std::string,int64_t> rosterStamps;
    std::string metadataError; // private rows are still usable if public metadata cannot be read
    uint64_t publicGeneration=0; // exact in-process public invalidation token
    bool publicReadFailed=false,privateReadFailed=false;
    std::map<std::string,AccountFacts> accountFacts;
    // Staged only between the private and public read transactions.
    std::map<std::string,std::map<std::string,CollectionCompletion::Identities>> collectionMembers;
    CollectionCompletion::AccountResults collectionCompletion;
    // Exact private ownership for local Fashion selectors; no new acquisition.
    std::map<std::string,std::map<std::string,CollectionCompletion::Identities>> appearanceUnlocks;
    // Newer comparable material contradictions are item-scoped, not an API
    // scope failure. Other material balances remain independently usable.
    std::set<std::pair<std::string,uint32_t>> materialConflicts;
    std::set<std::tuple<std::string,std::string,std::string,uint32_t>> positionConflicts;
    // Exact affected coordinates; aggregate keys remain for coverage/status.
    std::map<std::tuple<std::string,std::string,std::string,uint32_t>,std::set<std::string>> positionConflictRows;
    // Persisted qualified bag extents and latest observations from this publication.
    std::map<BagOwner,std::pair<int64_t,size_t>> liveBagExtents{};
    std::map<std::pair<std::string,std::string>,std::pair<int64_t,size_t>> liveAccountExtents{};
    std::map<BagOwner,std::pair<int64_t,int64_t>> liveBagLatest{};
    // Derived browsing evidence only: distinct observed base groups and
    // installed group/socket references, not additional owned quantities.
    std::map<std::tuple<std::string,std::string,uint32_t>,std::pair<size_t,size_t>> equipmentInstanceCounts;
    // A group belongs only to one admitted ALL read for this character.
    struct SocketParent {uint32_t item,group,kind,index;};
    std::map<std::tuple<std::string,std::string,std::string,uint32_t>,SocketParent> socketParents{};
    bool NeedsLocalProjection(uint64_t generation)const{
        return publicReadFailed||privateReadFailed||publicGeneration!=generation;
    }
};
// Guild leadership is account-qualified. A retained but failed membership
// observation cannot authorize access. Permission/credential qualification is
// supplied by the registry owner, never inferred from cached guild stock.
// Finalize a derived projection once. Returns whether row indexes must be rebuilt.
bool ReconcileInstalledPools(Projection& inventory,const LiveItemAdmission& admission);
std::set<std::string> VerifiedGuildIds(const Projection& p,const std::set<std::string>& permittedAccounts);
// Unknown ownership differs from a verified empty roster.
std::optional<std::set<std::string>> ReadRoster(Database::Connection& db,const std::string& account);
// Names and source stamp are checked together inside one private read.
std::optional<std::set<std::string>> ReadRoster(const std::string& root,const std::string& account,
        const std::optional<int64_t>& requiredStamp=std::nullopt);
bool Record(const std::string& root,const ScopeState& state,const std::vector<Slot>* rows=nullptr,const std::vector<BagContainer>* bags=nullptr,
                   const CharacterIdentity::Address* equipmentAddress=nullptr,int64_t equipmentStamp=0,
                   const Cache::PrivateObservations::EquipmentValues* equipmentEvidence=nullptr,const DeliveryCoins* deliveryCoins=nullptr,int64_t slotStamp=0,
                   const Cache::PrivateObservations::Fields* accountProfile=nullptr);
bool StoreRosterInTransaction(Database::Connection& db,const std::string& account,const std::set<std::string>& names,int64_t stamp,int64_t attempted);
bool StoreRoster(const std::string& root,const std::string& account,const std::set<std::string>& names,int64_t stamp,int64_t attempted=0);
// Native enrichment uses the same item-detail transaction and watermark as
// direct item lookup and Commerce; caller holds ItemPublicationMutex through adoption.
Json StoreNames(const std::string& root,const Json& rows,int64_t stamp=Cache::ReferenceSnapshotTime());
void RecordWallet(const std::string& root,const ScopeState& state,const std::vector<CurrencyBalance>* rows=nullptr,int64_t observedUs=0);
// Caller holds exact current account/credential and gameplay publication
// fences. Only known, independently qualified public IDs and balances enter
// this partial merge. False means no new rows; no API attempt/success writes.
bool RecordLiveWallet(const std::string& root,const std::string& account,int64_t observedUs,
    const std::vector<CurrencyBalance>& qualified,const std::function<bool()>& stillCurrent={},bool complete=false);
// Known-empty names and icons are verified metadata, not missing definitions.
bool MissingCurrencyDefinitions(const std::string& root,const std::set<uint32_t>& ids);
void StoreCurrencies(const std::string& root,const Json& j,int64_t stamp=Cache::ReferenceSnapshotTime());
void StoreGuildAccess(const std::string& root,const std::string& account,const std::set<std::string>& ids,int64_t stamp);
void RecordGuild(const std::string& root,const GuildRow& g,const GuildStock* stock=nullptr,int64_t slotStamp=0);
// The private transaction never consults catalog tables.
Projection ReadPrivateProjection(Database::Connection& db);
struct PublicItemProjection {std::string name,rarity,type,chat;ItemPresentation presentation;};
struct PublicCurrencyProjection {std::string name,description,icon;int order=0;bool iconKnown=false;};
struct PublicProjection {
    std::map<uint32_t,PublicItemProjection> items;
    std::map<uint32_t,PublicCurrencyProjection> currencies;
    std::map<uint32_t,ItemFlags> flags;
    bool invalidDetails=false;
    std::map<int64_t,MaterialCategoryPresentation> materialCategories;
    CollectionCompletion::AccountResults collectionCompletion;
};
// Capture exact IDs from all locations including installed sockets and guild
// rows. Prepared point lookups keep SQL length bounded and avoid a full catalog
// scan. No private connection/transaction is held while reading definitions.
PublicProjection ReadPublicProjection(Database::Connection& db,const Projection& privateRows);
// Pure qualified-ID join. Missing definitions do not alter authenticated
// amounts, binding evidence, location or freshness.
void EnrichProjection(Projection& out,PublicProjection definitions);
// The credential gate fences private identity; the public gate remains held
// through the final in-memory join and publication. Never hold both database
// locks, and the publisher must not call SQL, HTTP, or host callbacks.
inline Projection ReadPrivate(const std::string& root){
    Projection out;
    {
        std::lock_guard<std::mutex> lock(Cache::AccountCacheMutex());
        const auto path=Storage::Paths(root).AccountCache();
        if(std::filesystem::exists(path))
            out=Cache::WithAccountCache(path,Database::Connection::OpenMode::Existing,
                [&](Database::Connection& db){return ReadPrivateProjection(db);});
    }
    return out;
}
// The staged projection is owned by the caller. This is also the ordinary
// publication path, preserving the public lock through the final join.
template<class Publish> inline void EnrichForPublication(const std::string& root,Projection out,Publish publish){
    std::lock_guard<std::mutex> lock(Cache::PublicCacheMutex());
    PublicProjection definitions;
    try{
        const auto path=Storage::Paths(root).PublicCache();
        if(std::filesystem::exists(path)){
            definitions=Cache::WithPublicCache(path,Database::Connection::OpenMode::Existing,
                [&](Database::Connection& db){return ReadPublicProjection(db,out);});
        }
    }catch(...){out.metadataError="Public item or currency metadata unavailable";out.publicReadFailed=true;}
    EnrichProjection(out,std::move(definitions));
    out.publicGeneration=Cache::InventoryPublicGeneration();
    publish(std::move(out));
}
template<class Publish> inline void ReadForPublication(const std::string& root,Publish publish){
    EnrichForPublication(root,ReadPrivate(root),std::move(publish));
}
Projection Read(const std::string& root);
}
