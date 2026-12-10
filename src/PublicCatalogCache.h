#pragma once
#include "ItemDefinitionCore.h"
#include "ItemMetadataCache.h"
#include "AdditionalCatalogAcquisition.h"
#include "HttpClient.h"
#include <algorithm>
#include <chrono>

namespace AlterEgo::PublicCatalog {
using Json = nlohmann::json;
inline constexpr const char* LegendSchema="2019-12-19T00:00:00.000Z";
inline constexpr int64_t Week = 7 * 86400, Month = 30 * 86400, Retry = 86400;
// Shared successful-observation lifetime for balance-sensitive public metadata.
inline constexpr int64_t BalanceMetadataAge = Week;
inline int64_t Now() {
    return std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}
inline bool Due(int64_t success,int64_t attempt,int64_t now,bool manual,int64_t interval=Week) {
    return manual || ((!success || now-success>=interval) && (!attempt || now-attempt>=Retry));
}
// A missing required cache ignores a successful age stamp, but respects the
// existing failure backoff unless explicitly requested by the user.
inline int64_t MissingCatalogRetrySeconds(int64_t attempt,int64_t now){
    if(attempt<=0)return 0;
    if(now<attempt)return Retry;
    return std::max<int64_t>(0,Retry-(now-attempt));
}
inline uint32_t Id(const Json& v) {
    if(!v.is_number_integer())throw std::runtime_error("Invalid public ID");
    const auto n=v.get<int64_t>();
    if(n<=0||n>UINT32_MAX)throw std::runtime_error("Invalid public ID");
    return static_cast<uint32_t>(n);
}
inline std::set<uint32_t> Index(const Json& rows) {
    if(!rows.is_array()||rows.empty())throw std::runtime_error("Empty public index");
    std::set<uint32_t> out;
    for(const auto& v:rows)out.insert(Id(v));
    return out;
}
inline std::string Kind(const Json& row) {
    const auto type=row.at("type").get<std::string>();
    if(type=="Relic")return "Relic";
    if(type!="UpgradeComponent")return {};
    const auto& d=row.at("details");
    const auto sub=d.at("type").get<std::string>();
    if(sub=="Rune"||sub=="Sigil")return sub;
    if(d.contains("infusion_upgrade_flags")) {
        for(const auto& flag:d.at("infusion_upgrade_flags")) {
            if(flag=="Enrichment")return "Enrichment";
            if(flag=="Infusion")return "Infusion";
        }
    }
    return {};
}
// A real public item can have an explicitly empty localized name. Identity
// coverage is independent of whether a row is suitable for a named picker.
inline uint32_t ItemIdentity(const Json& row){
    const auto id=Id(row.at("id"));
    if(!row.contains("name")||!row.at("name").is_string())
        throw std::runtime_error("Invalid item name field ID "+std::to_string(id));
    return id;
}
PublicSource::Normalized NormalizeItems(const Json& rows,const std::set<uint32_t>& expected,bool requireFlags=false);
inline void ValidateBatch(const Json& rows,const std::set<uint32_t>& expected) {
    if(!rows.is_array())throw std::runtime_error("Invalid item batch");
    std::set<uint32_t> seen;
    for(const auto& row:rows) {
        const auto id=ItemIdentity(row);
        if(!seen.insert(id).second||!expected.count(id))
            throw std::runtime_error("Invalid item row ID "+std::to_string(id));
        (void)Kind(row);
    }
    for(auto id:expected)if(!seen.count(id))throw std::runtime_error("Incomplete item batch: missing ID "+std::to_string(id));
}
inline int64_t Fresh(Database::Connection& db,const std::string& dataset) {
    auto q=db.Prepare("SELECT saved_at FROM reference_freshness WHERE dataset=?");
    q.Bind(1,dataset);return q.Step()?q.Integer(0):0;
}
inline void MarkAttempt(Database::Connection& db,const std::string& dataset,int64_t stamp) {
    auto q=db.Prepare("INSERT INTO reference_freshness VALUES(?,?) ON CONFLICT(dataset) DO UPDATE SET saved_at=MAX(reference_freshness.saved_at,excluded.saved_at)");
    q.Bind(1,dataset);q.Bind(2,stamp);q.Execute();
}
// Original completed transport observation, independent of local admission.
// A broker can supply an original per-ID clock without restamping joined work.
enum class DatasetOutcome { Neutral, Complete, Incomplete, LocalFailure };
inline bool DatasetFailed(DatasetOutcome outcome){return outcome==DatasetOutcome::Incomplete||outcome==DatasetOutcome::LocalFailure;}
inline void ApplyDatasetOutcome(DatasetOutcome& status,DatasetOutcome outcome){
    if(outcome!=DatasetOutcome::Neutral)status=outcome;
}
inline void ApplyDatasetOutcome(std::string& status,DatasetOutcome outcome){
    switch(outcome){
    case DatasetOutcome::Neutral:break;
    case DatasetOutcome::Complete:status="Up to date";break;
    case DatasetOutcome::Incomplete:status="Refresh failed; cached data retained";break;
    case DatasetOutcome::LocalFailure:status="Refresh failed; cached data retained";break;
    }
}
template<class Outcome> inline void ReleaseDatasetState(std::set<std::string>& busy,std::map<std::string,Outcome>& status,
                                const std::string& name,DatasetOutcome outcome){
    busy.erase(name);
    if(outcome!=DatasetOutcome::Neutral)ApplyDatasetOutcome(status[name],outcome);
}
class DatasetAttemptEvidence {
    int64_t started_=0;
    bool neutral_=false,failed_=false,localFailure_=false;
public:
    void ObserveAt(int64_t started) noexcept {
        if(started>0&&(!started_||started<started_))started_=started;
    }
    void Observe(const Skinventory::HttpResponse& reply,int64_t started) noexcept {
        if(reply.CompletedTransportAttempt())ObserveAt(started);
        else if(!reply.HasFailureEvidence())neutral_=true;
        if(reply.HasFailureEvidence()&&!PublicSource::ResponseStatus(reply.status_code,true))failed_=true;
    }
    void Deferred() noexcept {neutral_=true;}
    void Unqualified() noexcept {failed_=true;}
    bool Failed() const noexcept {return failed_;}
    void LocalFailure() noexcept {localFailure_=true;}
    bool PublicationFailed() const noexcept {return localFailure_;}
    bool RetainCoverage() const noexcept {return neutral_&&!failed_;}
    DatasetOutcome Outcome(bool complete) const noexcept {
        if(localFailure_)return DatasetOutcome::LocalFailure;
        if(failed_)return DatasetOutcome::Incomplete;
        if(complete)return DatasetOutcome::Complete;
        return neutral_||!Observed()?DatasetOutcome::Neutral:DatasetOutcome::Incomplete;
    }
    bool Observed() const noexcept {return started_>0;}
    bool NeutralExit() const noexcept {return neutral_;}
    bool Record(Database::Connection& db,const std::string& key) const {
        if(!Observed())return false;
        MarkAttempt(db,key,started_);return true;
    }
};
inline void Mark(Database::Connection& db,const std::string& dataset,int64_t stamp) {
    auto q=db.Prepare("INSERT INTO reference_freshness VALUES(?,?) ON CONFLICT(dataset) DO UPDATE SET saved_at=excluded.saved_at WHERE excluded.saved_at<>reference_freshness.saved_at");
    q.Bind(1,dataset);q.Bind(2,stamp);q.Execute();
    if(dataset=="public_skins"||dataset=="public_dyes")++Cache::InventoryPublicEpoch();
}
// Classify the committed observation, not a possibly superseded incoming row.
// One prepared query per batch; only UpgradeComponent needs details decoding.
class StoredKindReader {
    Database::Statement q_;
public:
    explicit StoredKindReader(Database::Connection& db):q_(db.Prepare("SELECT type,details FROM reference_items WHERE id=? AND complete=1")){}
    std::string Read(uint32_t id){
        q_.Bind(1,id);
        if(!q_.Step())throw std::runtime_error("Missing durable item observation");
        const auto type=q_.Text(0);
        Json row={{"type",type}};
        if(type=="UpgradeComponent"&&!q_.IsNull(1))row["details"]=Json::parse(q_.Text(1));
        q_.Reset();
        return Kind(row);
    }
};
void StoreUpgrades(Database::Connection& db,const std::set<uint32_t>& ids,const Json& rows,int64_t stamp,
                          const Cache::ItemRequestStamps* requestStamps=nullptr,Json* accepted=nullptr);
struct ItemScopeMembership {bool discovery=false,upgrade=false;};
inline ItemScopeMembership ItemScopes(uint32_t id,const std::set<uint32_t>& previous,const std::set<uint32_t>& upgrades,bool discover,bool refresh,bool incremental=true){
    return {discover&&(!incremental||!previous.count(id)),refresh&&(!incremental||upgrades.count(id))};
}
struct ItemScopeCompletion {
    bool complete=false,failed=false;
    std::optional<uint32_t> firstMissing;
    explicit ItemScopeCompletion(bool requested):complete(requested){}
    void Observe(uint32_t id,bool qualified,bool entered){
        if(qualified)return;
        complete=false;failed|=entered;
        if(entered&&!firstMissing)firstMissing=id;
    }
};
inline std::set<uint32_t> PlanItems(const std::set<uint32_t>& index,const std::set<uint32_t>& previous,
                                    const std::set<uint32_t>& upgrades,bool discover,bool refresh) {
    std::set<uint32_t> result;
    for(auto id:index){const auto scopes=ItemScopes(id,previous,upgrades,discover,refresh);if(scopes.discovery||scopes.upgrade)result.insert(id);}
    return result;
}
void StoreIncrementalItems(Database::Connection& db,const std::set<uint32_t>& index,
                                  const Json& rows,bool discover,bool refresh,int64_t stamp,
                                  const Cache::ItemRequestStamps* requestStamps=nullptr,Json* accepted=nullptr);
// Seed import reconciles exact index membership against committed item
// definitions, not the incoming row's potentially superseded classification.
// Caller owns the transaction; source index/coverage is already qualified.
bool StoreImportedItemCoverage(Database::Connection& db,const std::set<uint32_t>& index,
    int64_t discovery,int64_t upgrades);
struct Objective {std::string title,track;int64_t acclaim=0;};
std::map<uint32_t,Objective> ParseObjectives(const Json& rows);
inline void CatalogReadiness(Database::Connection& db,const std::string& key,int64_t stamp,bool complete,bool retainCoverage=false){
    const auto prior=Fresh(db,key);
    if(stamp<prior)return;
    if(complete)Mark(db,key,stamp);
    else if(!retainCoverage){
        auto q=db.Prepare("DELETE FROM reference_freshness WHERE dataset=?");q.Bind(1,key);q.Execute();
        if(prior&&(key=="public_skins"||key=="public_dyes"))++Cache::InventoryPublicEpoch();
    }
}
inline PublicSource::Normalized NormalizeObjectives(const Json& rows,const std::set<uint32_t>* expected=nullptr){
    return PublicSource::Normalize("vault",expected,rows,[](const Json& id){return Id(id);},[](const Json& row){(void)ParseObjectives(Json::array({row}));return row;});
}
void StoreObjectives(Database::Connection& db,const std::map<uint32_t,Objective>& rows,int64_t stamp,bool complete=true,int64_t observedUs=0,Cache::ObservationWriteOrigin origin=Cache::ObservationWriteOrigin::Live,bool retainCoverage=false);
struct Entry {std::string name,bonus,kind,rarity;uint32_t item_id=0;};
inline std::string Summary(const Json& details,const std::string& description,const std::string& type={},const std::string& rarity={}){
    using namespace TooltipCore;
    std::string out;
    for(const auto& line:DefinitionLines(type,rarity,description,details,ItemAttributes|ItemEffects|ItemDescription)){
        if(line.text=="Fixed definition attributes")continue;
        if(!out.empty())out+="; ";
        out+=line.text;
    }
    return out;
}
struct Pet {
    uint32_t id=0;std::string name,icon;
    std::optional<std::string> description{};
    std::optional<std::vector<uint32_t>> skills{};
};
struct Legend {
    uint8_t code=0;std::string apiId,name,icon;uint32_t swap=0;
    std::optional<uint32_t> heal{},elite{};
    std::optional<std::vector<uint32_t>> utilities{};
};
// API-defined order, not a character's recorded utility order. Unknown and
// explicit empty values remain distinct even when read from an older cache.
inline std::optional<std::vector<uint32_t>> CompanionSkillList(const Json& row,const char* field,bool objects){
    const auto it=row.find(field);
    if(it==row.end()||it->is_null())return std::nullopt;
    if(!it->is_array()||it->size()>64)throw std::runtime_error("Invalid companion skill array");
    std::vector<uint32_t> ids;
    for(const auto& v:*it)ids.push_back(Id(objects?v.at("id"):v));
    return ids;
}
inline std::optional<uint32_t> CompanionSkill(const Json& row,const char* field){
    const auto it=row.find(field);
    if(it==row.end())return std::nullopt;
    if(it->is_null())return uint32_t(0);
    if(it->is_number_integer()&&*it==0)return uint32_t(0);
    return Id(*it);
}
enum class CompanionSkillRole { Pet, Invocation, Heal, Utility, Elite };
struct CompanionSkillReference { uint32_t id=0; CompanionSkillRole role=CompanionSkillRole::Pet; };
inline const char* RoleLabel(CompanionSkillRole role){
    switch(role){
    case CompanionSkillRole::Invocation:return "Invocation";
    case CompanionSkillRole::Heal:return "Heal";
    case CompanionSkillRole::Utility:return "Utility";
    case CompanionSkillRole::Elite:return "Elite";
    default:return "Pet skill";
    }
}
inline std::vector<CompanionSkillReference> CompanionSkills(const Pet& pet){
    std::vector<CompanionSkillReference> out;
    if(pet.skills)for(auto id:*pet.skills)if(id)out.push_back({id,CompanionSkillRole::Pet});
    return out;
}
inline std::vector<CompanionSkillReference> CompanionSkills(const Legend& legend,bool invocation=true){
    std::vector<CompanionSkillReference> out;
    if(invocation&&legend.swap)out.push_back({legend.swap,CompanionSkillRole::Invocation});
    if(legend.heal&&*legend.heal)out.push_back({*legend.heal,CompanionSkillRole::Heal});
    if(legend.utilities)for(auto id:*legend.utilities)if(id)out.push_back({id,CompanionSkillRole::Utility});
    if(legend.elite&&*legend.elite)out.push_back({*legend.elite,CompanionSkillRole::Elite});
    return out;
}
inline std::vector<uint32_t> CompanionSkillIds(const std::vector<CompanionSkillReference>& refs){
    std::vector<uint32_t> ids;for(const auto& ref:refs)ids.push_back(ref.id);return ids;
}
inline std::vector<uint32_t> AssociatedSkills(const Pet& pet){return CompanionSkillIds(CompanionSkills(pet));}
inline std::vector<uint32_t> AssociatedSkills(const Legend& legend){return CompanionSkillIds(CompanionSkills(legend,false));}
// Skill records share the reference request-start watermark (microseconds).
// An ordinary legend refresh can reuse complete recent skill observations;
// manual refresh or stale/missing metadata requires a newer observation.
inline bool ReferenceNeedsRefresh(int64_t stamp,bool complete,int64_t now,bool manual,bool automatic){
    const auto seconds=stamp/1000000;
    return manual||!complete||(automatic&&(seconds<=0||seconds>now||now-seconds>=BalanceMetadataAge));
}
inline bool LegendSkillNeedsRefresh(int64_t stamp,bool complete,int64_t now,bool manual){
    return ReferenceNeedsRefresh(stamp,complete,now,manual,true);
}
inline bool LegendSkillCovered(int64_t baseline,int64_t observed,bool complete){
    return complete&&observed>baseline&&observed>0;
}
inline bool LegendSkillUsable(int64_t baseline,int64_t observed,bool complete,bool requested){
    return complete&&observed>0&&(!requested||LegendSkillCovered(baseline,observed,complete));
}
std::vector<Pet> ParsePets(const Json& rows);
Legend ParseLegendSource(const Json& row);
std::vector<Legend> ParseLegends(const Json& rows,const Json& skills);
inline PublicSource::Normalized NormalizePets(const Json& rows,const std::set<uint32_t>* expected=nullptr){
    return PublicSource::Normalize("pets",expected,rows,[](const Json& id){return Id(id);},[](const Json& row){(void)ParsePets(Json::array({row}));return row;});
}
inline std::string SourceStringId(const Json& id){
    const auto text=id.get<std::string>();if(text.empty()||text.size()>128)throw std::runtime_error("Invalid string ID");return text;
}
template<class Project>
inline PublicSource::Normalized NormalizeLegendRows(const Json& rows,const std::set<std::string>* expected,Project project){
    auto out=PublicSource::Normalize("legends",expected,rows,SourceStringId,project);
    std::map<uint32_t,size_t> codes;for(const auto& row:out.rows)++codes[Id(row.at("code"))];
    Json unique=Json::array();
    for(auto& row:out.rows){if(codes.at(Id(row.at("code")))==1)unique.push_back(std::move(row));else out.complete=false;}
    out.rows=std::move(unique);return out;
}
inline PublicSource::Normalized NormalizeLegendSources(const Json& rows,const std::set<std::string>* expected=nullptr){
    return NormalizeLegendRows(rows,expected,[](const Json& row){(void)ParseLegendSource(row);return row;});
}
inline PublicSource::Normalized NormalizeLegends(const Json& rows,const Json& skills,const std::set<std::string>* expected=nullptr){
    return NormalizeLegendRows(rows,expected,[&](const Json& row){(void)ParseLegends(Json::array({row}),skills);return row;});
}
void StorePets(Database::Connection& db,const std::vector<Pet>& rows,int64_t stamp,bool complete=true,int64_t observedUs=0,Cache::ObservationWriteOrigin origin=Cache::ObservationWriteOrigin::Live,bool retainCoverage=false);
// False denotes a durable identity conflict, independently of incoming coverage.
bool StoreLegends(Database::Connection& db,const std::vector<Legend>& rows,int64_t stamp,bool complete=true,int64_t observedUs=0,Cache::ObservationWriteOrigin origin=Cache::ObservationWriteOrigin::Live,bool retainCoverage=false);
inline uint8_t LegendCode(const std::vector<Legend>& rows,const std::string& id) {
    for(const auto& row:rows)if(row.apiId==id)return row.code;
    // The original known template protocol codes are preserved offline.
    // Do not derive arbitrary new codes from an ID suffix.
    if(id.size()==7&&id.compare(0,6,"Legend")==0&&id[6]>='1'&&id[6]<='8')
        return static_cast<uint8_t>(id[6]-'0');
    return 0;
}
inline uint8_t CanonicalLegendCode(uint8_t code) {
    // Historical experimental picker wrote 13..19; preserve its meaning on
    // explicit display/edit/export, never rewrite durable library records.
    return code>=13&&code<=19?static_cast<uint8_t>(code-12):code;
}
// Resolve immutable catalog identities, never use display names as IDs.
inline const Pet* FindPet(const std::vector<Pet>& rows,uint32_t id){
    for(const auto& row:rows)if(row.id==id)return &row;
    return nullptr;
}
inline const Legend* FindLegend(const std::vector<Legend>& rows,uint32_t code){
    if(code>255||!code)return nullptr;
    const auto canonical=CanonicalLegendCode(static_cast<uint8_t>(code));
    for(const auto& row:rows)if(row.code==canonical)return &row;
    return nullptr;
}
// Only fixed operational stages and a public item ID may be persisted;
// exception text, response bodies, paths and credentials are never stored.
enum class ItemFailureStage:int {Index=1,MarketIndex=2,Batch=3,Projection=4,MappingWrite=5,CatalogWrite=6,Other=7};
struct ItemCatalogFailure {int64_t attemptedUs=0;ItemFailureStage stage=ItemFailureStage::Other;std::optional<uint32_t> firstId;};
inline bool ItemCatalogDataset(const std::string& dataset){
    return dataset=="public_item_discovery"||dataset=="public_upgrades";
}
inline void StoreItemCatalogFailure(Database::Connection& db,const std::string& dataset,const ItemCatalogFailure& f){
    if(!ItemCatalogDataset(dataset)||f.attemptedUs<=0)throw std::runtime_error("Invalid item diagnostic identity");
    auto q=db.Prepare("INSERT INTO public_catalog_failures VALUES(?,?,?,?) ON CONFLICT(dataset) DO UPDATE SET attempted_us=excluded.attempted_us,stage=excluded.stage,batch_first_id=excluded.batch_first_id WHERE excluded.attempted_us>=public_catalog_failures.attempted_us");
    q.Bind(1,dataset);q.Bind(2,f.attemptedUs);q.Bind(3,static_cast<int>(f.stage));
    if(f.firstId)q.Bind(4,*f.firstId);else q.BindNull(4);q.Execute();
}
inline void ClearItemCatalogFailure(Database::Connection& db,const std::string& dataset,int64_t attemptedUs){
    if(!ItemCatalogDataset(dataset)||attemptedUs<=0)throw std::runtime_error("Invalid item diagnostic clear");
    auto q=db.Prepare("DELETE FROM public_catalog_failures WHERE dataset=? AND attempted_us<=?");
    q.Bind(1,dataset);q.Bind(2,attemptedUs);q.Execute();
}
inline std::string DescribeItemCatalogFailure(const ItemCatalogFailure& f){
    const char* reason="item catalog operation";
    switch(f.stage){
        case ItemFailureStage::Index:reason="item index retrieval or validation";break;
        case ItemFailureStage::MarketIndex:reason="tradeable item index retrieval or validation";break;
        case ItemFailureStage::Batch:reason="item batch retrieval or validation";break;
        case ItemFailureStage::Projection:reason="item mapping projection";break;
        case ItemFailureStage::MappingWrite:reason="item mapping persistence";break;
        case ItemFailureStage::CatalogWrite:reason="item catalog persistence";break;
        case ItemFailureStage::Other:break;
    }
    return std::string("Last item catalog failure: ")+reason+(f.firstId?" (batch starting at ID "+std::to_string(*f.firstId)+")":"");
}
struct Snapshot {
    std::map<std::string,ItemCatalogFailure> itemFailures;
    int64_t upgrades=0,upgradeAttempt=0,vault=0,vaultAttempt=0;
    std::set<uint32_t> index,upgradeIds;
    std::vector<Entry> entries;
    std::map<uint32_t,Objective> objectives;
    std::vector<Pet> pets;
    std::vector<Legend> legends;
    std::map<std::string,std::pair<int64_t,int64_t>> freshness;
};
inline int64_t ItemMapAttempt(const Snapshot& s){
    const auto it=s.freshness.find("public_item_discovery");
    return std::max(s.upgradeAttempt,it==s.freshness.end()?int64_t(0):it->second.second);
}
Snapshot Read(Database::Connection& db);
inline bool DatasetDue(const Snapshot& s,const std::string& name,int64_t now,bool manual) {
    auto it=s.freshness.find(name);
    const auto additional=AdditionalCatalog::DatasetFromOwner(name);
    if(!additional.empty()){
        const auto stamps=it==s.freshness.end()?std::pair<int64_t,int64_t>{}:it->second;
        return AdditionalCatalog::Eligibility(AdditionalCatalog::Spec(additional),stamps.first,stamps.second,now,manual).due;
    }
    const auto interval=name=="public_dyes"?Month:
        (name=="public_pets"||name=="public_legends"||name=="public_stats")?BalanceMetadataAge:Week;
    return it==s.freshness.end()||Due(it->second.first,it->second.second,now,manual,interval);
}
} // namespace AlterEgo::PublicCatalog
