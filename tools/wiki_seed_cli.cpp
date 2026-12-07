#include "wiki_seed_cli.h"
#include "seed_difference_report.h"
#include "../src/WikiConsumerStore.h"
#include "../src/WikiDatabase.h"
#include "../src/WikiEventStore.h"
#include "../src/WikiReferenceStore.h"
#include "../src/WikiReferenceQuery.h"
#include "../src/WikiCostQualification.h"
#include "../src/WikiIdentityQualification.h"
#include "../src/PublicSeedValidation.h"
#include <limits>
#include <sstream>
#include <set>
#include "../src/WikiSeed.h"
#include "wiki_seed_http.h"
#include "wiki_seed_retry.h"
#include "wiki_seed_remote_checkpoint.h"
#include <iterator>
#include "wiki_vendor_partition.h"
#include "wiki_seed_collection_journal.h"
#include <deque>
#include <optional>
#include <vector>

namespace AlterEgo::WikiSeedHost {
namespace {
using namespace PublicSeed;
using Storage::Rev1::Wiki;
using D=RefreshEngine::ReferenceDataset;
using R=RefreshEngine::ScopeRole;
constexpr const char* Profile="wiki-reference";
constexpr const char* Source="https://wiki.guildwars2.com";
constexpr const char* EventTitle="Widget:Event timer/data.json";
constexpr int64_t EventPage=386688;
constexpr const char* IndexTitle="Template:Day of year index";
constexpr unsigned PageLimit=WikiReference::SmwPageLimit,MaxPages=2;
struct SmwScope {const char* key;D dataset;R role;const char* title;};
constexpr SmwScope Smw[]={
    {"vendor",D::Vendors,R::SoldItem,"Chest of Raider's One-Handed Weapons"},
    {"container",D::Containers,R::Child,"Assaulter's Blade"},
    {"collection",D::Collections,R::Group,"Bioluminescence"}
};

using Clock=std::chrono::steady_clock;
Json Counts(const WikiSeed::Coverage& c){
    Json result={{"relationships",c.relationships},{"event_segments",c.events},{"event_timers",c.timers},
        {"rotation_facts",c.rotations},{"vault_facts",c.vault},{"scale_coverage_at",c.scalesCompleteAt}};
    // Preserve old manifest shape when there is no resource-class evidence.
    if(c.walletClasses)result["wallet_classes"]=c.walletClasses;
    return result;
}
Json Envelope(const char* acquisition,Json evidence){
    return {{"format",1},{"scope",Profile},{"owner",Wiki.filename},{"application_id",Wiki.applicationId},
        {"schema",Wiki.schemaVersion},{"source",Source},{"release_eligible",false},
        {"acquisition",acquisition},{"observations",std::move(evidence)},{"generated_at",WikiSeed::Now()}};
}
Json Verify(const fs::path& db,const fs::path& manifest,const SeedCancellation& cancel){
    const auto m=ReadCandidateManifest(manifest);
    const auto hex=[](const Json& value){
        if(!value.is_string())return false;
        const auto& digest=value.get_ref<const std::string&>();
        return digest.size()==64&&std::all_of(digest.begin(),digest.end(),
            [](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');});
    };
    const bool refreshed=m.contains("baseline_sha256")&&m.contains("observation_database_sha256");
    const auto expectedSize=(refreshed?14u:12u)+m.contains("generated_at")+m.contains("reissued_from_sha256");
    RequireSeed(m.is_object()&&m.size()==expectedSize&&m.at("format")==1&&m.at("scope")==Profile&&
        m.at("owner")==Wiki.filename&&m.at("application_id")==Wiki.applicationId&&m.at("schema")==Wiki.schemaVersion&&
        m.at("source")==Source&&m.at("release_eligible")==false&&hex(m.at("sha256"))&&
        (!refreshed||(hex(m.at("baseline_sha256"))&&hex(m.at("observation_database_sha256"))))&&
        (m.at("acquisition")=="replay"||m.at("acquisition")=="pilot")&&m.at("observations").is_object()&&
        m.at("bytes").is_number_unsigned()&&RegularSeedFile(db,MaxSeedDatabaseBytes)&&m.at("bytes")==fs::file_size(db),
        "Invalid Wiki seed manifest");
    RequireSeed(!m.contains("generated_at")||
        (WikiConsumers::Positive(m.at("generated_at"))>0&&WikiConsumers::Positive(m.at("generated_at"))<=WikiSeed::Now()+300),
        "Invalid Wiki seed generation time");
    RequireSeed(!m.contains("reissued_from_sha256")||hex(m.at("reissued_from_sha256")),"Invalid prior Wiki candidate digest");
    const auto bytes=fs::file_size(db);
    auto digest=[&]{return DigestFile(db,bytes,MaxSeedDatabaseBytes,cancel);};
    RequireSeed(digest()==m.at("sha256"),"Wiki seed checksum mismatch");
    RequireSeed(Counts(WikiSeed::Verify(db,cancel,m.value("generated_at",int64_t{0})))==m.at("coverage"),"Wiki seed coverage mismatch");
    RequireSeed(digest()==m.at("sha256"),"Wiki seed changed during validation");
    return m;
}
void Finalize(const fs::path& stage,Json& manifest,const SeedCancellation& cancel){
    manifest["coverage"]=Counts(WikiSeed::Verify(stage/Wiki.filename,cancel));
    WriteCandidateManifest(stage,Wiki,manifest,cancel);
    Verify(stage/Wiki.filename,stage/"manifest.json",cancel);
    std::cout<<manifest.at("coverage").dump()<<"\n";
}

void Reissue(const fs::path& prior,const fs::path& output,const SeedCancellation& cancel){
    auto manifest=Verify(prior/Wiki.filename,prior/"manifest.json",cancel);
    StageSeedOutputIfChanged(output,[&](const auto& stage){
        fs::copy_file(prior/Wiki.filename,stage/Wiki.filename);
        RequireSeed(DigestFile(stage/Wiki.filename,fs::file_size(stage/Wiki.filename),MaxSeedDatabaseBytes,cancel)==manifest.at("sha256"),
            "Wiki candidate changed during reissue");
        {
            Cache::WikiCacheConnection migrate((stage/Wiki.filename).u8string(),Database::Connection::OpenMode::Existing,
                Database::Connection::JournalMode::Delete);
        }
        manifest["reissued_from_sha256"]=manifest.at("sha256");
        Finalize(stage,manifest,cancel);
        return true;
    },cancel);
}
Json ProjectEvents(const fs::path& db,const fs::path& manifest,Json entry,const SeedCancellation& cancel){
    Verify(db,manifest,cancel);
    WikiEvents::Snapshot prior;
    prior.timers=entry.at("data").get<WikiEvents::Timers>();
    prior.verified=entry.at("last_success").get<int64_t>();
    prior.observed=entry.at("last_observed").get<int64_t>();
    prior.complete=entry.at("complete").get<bool>();
    const auto revision=[](const Json& row,const char* key)->std::optional<int64_t>{
        if(const auto v=row.find(key);v!=row.end()&&!v->is_null())return v->get<int64_t>();
        return {};
    };
    for(const auto& phase:WikiEvents::PhaseIdentities){
        const auto& row=entry.at("phase_evidence").at(phase.label);
        auto e=WikiEvents::BaselineEvidence(phase,row.at("verified").get<int64_t>(),
            entry.at("chatlinks").at(phase.label).get<std::string>());
        RequireSeed(row.at("group")==phase.group&&row.at("name")==phase.name,"Wrong fallback phase identity");
        e.segment=row.value("segment",std::string{});
        e.kind=row.value("kind",std::string{});
        e.revision=revision(row,"revision");
        if(e.chatlink){
            e.destinationVerified=row.at("destination_verified").get<int64_t>();
            e.destinationSegment=row.at("destination_segment").get<std::string>();
            e.destinationRevision=revision(row,"destination_revision");
        }
        prior.evidence.emplace(phase.label,std::move(e));
    }
    const auto projected=WikiSeed::ProjectEvents(db,prior,cancel);
    entry["data"]=projected.timers;
    entry["last_success"]=projected.verified;
    entry["last_observed"]=projected.observed;
    entry["complete"]=projected.complete;
    for(const auto& [label,e]:projected.evidence){
        auto& row=entry["phase_evidence"][label];
        row["segment"]=e.segment;row["kind"]=e.kind;row["verified"]=e.verified;
        if(e.revision)row["revision"]=*e.revision;
        else row.erase("revision");
        entry["chatlinks"][label]=e.chatlink.value_or("");
        if(e.chatlink){
            row["destination_verified"]=e.destinationVerified;
            row["destination_segment"]=e.destinationSegment;
            row["destination_revision"]=e.destinationRevision?Json(*e.destinationRevision):Json(nullptr);
        }
    }
    return entry;
}

// Host-only reviewed source evidence. The operator-approved replay supplies
// independently established token/offer semantics, not an automatic name join.
// Confirm the typed ID and canonical name against a digest-pinned ANet input.
// Interpret the exact Currency article's explicit wallet section, not a
// compiled currency list. Only literal single article links or the documented
// item-icon title before the description separator are admitted. Other
// sections, expansion headings, prose links and ambiguous rows do not qualify.
struct WalletClassEvidence {
    std::set<std::string> pages;
    std::string source;
};
WalletClassEvidence ReadWalletClasses(const Json& envelope){
    // Reviewed input already has a separately validated observation stamp.
    // This adapter only uses the parsed revision and literal class names.
    const auto facts=WikiReference::ParseWalletResources(envelope.dump(),1);
    RequireSeed(!facts.empty(),"Unqualified wallet class section");
    WalletClassEvidence result;
    result.source=std::string(Source)+"/wiki/Currency?oldid="+std::to_string(facts.front().revision);
    for(const auto& fact:facts)result.pages.insert(fact.canonical);
    return result;
}
struct ReviewedCostProof {
    std::string reference,source,vendor,item,offer;
    WikiReference::ScopeIdentity identity;
    int64_t amount=0,multiplier=1;
    bool contextual=false;
    auto Context() const {return std::make_tuple(reference,vendor,item,offer,amount);}
};
struct ReviewedCostBatch {
    std::vector<ReviewedCostProof> proofs;
    size_t rejected=0;
    std::string digest;
};
ReviewedCostBatch ReadReviewedCosts(const Json& response,const fs::path& catalog,const SeedCancellation& cancel){
    using E=WikiReference::EntityType;
    RequireSeed(response.is_object()&&response.size()==(response.contains("wallet_source")?3u:2u)&&HexDigest(response.at("catalog_sha256"))&&
        response.at("identities").is_array()&&response.at("identities").size()<=512,
        "Invalid reviewed Wiki cost evidence envelope");
    RequireSeed(!catalog.empty()&&RegularSeedFile(catalog,MaxSeedDatabaseBytes),"Missing reviewed ArenaNet catalog");
    const auto bytes=fs::file_size(catalog);
    const auto digest=response.at("catalog_sha256").get<std::string>();
    auto checkDigest=[&]{RequireSeed(RegularSeedFile(catalog,MaxSeedDatabaseBytes)&&
        DigestFile(catalog,bytes,MaxSeedDatabaseBytes,cancel)==digest,"Reviewed ArenaNet catalog digest mismatch");};
    checkDigest();
    VerifyStandaloneCandidate(catalog,cancel);
    ReviewedCostBatch out;out.digest=digest;
    std::optional<WalletClassEvidence> wallet;
    if(response.contains("wallet_source")){
        try{wallet=ReadWalletClasses(response.at("wallet_source"));}
        catch(const std::exception&){++out.rejected;}
    }
    {
        Database::Connection db(catalog.u8string(),Database::Connection::OpenMode::ReadOnly);
        db.BoundUntrustedRead(std::chrono::seconds(90),cancel.cancelled,cancel.context);
        Database::Transaction tx(db,Database::Transaction::Mode::Read);
        RequireSeed(db.Scalar("PRAGMA application_id")==Storage::Rev1::ArenaNet.applicationId&&
            db.Scalar("PRAGMA user_version")==Storage::Rev1::ArenaNet.schemaVersion,"Foreign reviewed ArenaNet catalog");
        auto items=db.Prepare("SELECT name FROM reference_items WHERE id=? AND complete=1");
        auto currencies=db.Prepare("SELECT name FROM native_currencies WHERE id=?");
        auto walletNames=db.Prepare("SELECT id FROM native_currencies WHERE name=? ORDER BY id LIMIT 2");
        const auto exact=[](const std::string& x){return RefreshEngine::ValidExactText(x);};
        for(const auto& row:response.at("identities")){
            cancel.Checkpoint();
            try{
                const bool contextual=row.contains("offer");
                const auto type=row.at("type").get<std::string>();
                const bool classified=type=="wallet";
                RequireSeed(row.is_object()&&row.size()==(contextual?7u:6u)-(classified?1u:0u),"Invalid reviewed cost record");
                ReviewedCostProof p;p.contextual=contextual;
                p.reference=row.at("reference").get<std::string>();p.source=row.at("source").get<std::string>();
                const auto name=row.at("name").get<std::string>();
                RequireSeed(exact(p.reference)&&exact(name)&&exact(p.source)&&p.source.size()<=800&&
                    p.source.rfind(std::string(Source)+"/",0)==0&&(type=="item"||type=="currency"||classified),
                    "Unqualified resource identity");
                int64_t id=0;
                if(classified){
                    // Explicit independent offer-link evidence is still
                    // required. Membership alone does not resolve overlaps.
                    RequireSeed(wallet&&contextual&&!row.contains("id")&&wallet->pages.count(name),
                        "Unqualified contextual wallet class");
                    walletNames.Bind(1,name);
                    if(walletNames.Step()){
                        id=walletNames.Integer(0);
                        if(walletNames.Step())id=0;
                    }
                    walletNames.Reset();
                    p.source+=";"+wallet->source;
                }else id=WikiConsumers::Positive(row.at("id"));
                RequireSeed(id>0&&id<=UINT32_MAX,"Uncorroborated typed identity");
                p.identity=WikiReference::ScopeIdentity::Numeric(type=="item"?E::Item:E::Currency,static_cast<uint32_t>(id));
                const auto units=row.at("units").get<std::string>();
                if(units=="canonical")p.multiplier=1;
                else if(units=="gold-coins"&&p.reference=="Gold")p.multiplier=10000;
                else if(units=="silver-coins"&&p.reference=="Silver")p.multiplier=100;
                else if(units=="copper-coins"&&p.reference=="Copper")p.multiplier=1;
                else throw std::runtime_error("Unsupported reviewed cost units");
                RequireSeed(WikiReference::ValidCostUnits(p.reference,p.identity,p.multiplier)&&
                    (units=="canonical"||(p.identity.type==E::Currency&&p.identity.id==1)),
                    "Unqualified canonical amount conversion");
                if(contextual){
                    const auto& context=row.at("offer");
                    RequireSeed(context.is_object()&&context.size()==4,"Invalid offer proof context");
                    p.vendor=context.at("vendor").get<std::string>();p.item=context.at("sold_item").get<std::string>();
                    p.offer=context.at("source_key").get<std::string>();
                    const auto& amount=context.at("amount");
                    RequireSeed(amount.is_number_integer()&&(!amount.is_number_unsigned()||
                        amount.get<uint64_t>()<=static_cast<uint64_t>(std::numeric_limits<int64_t>::max())),
                        "Invalid reviewed offer amount");
                    p.amount=amount.get<int64_t>();
                    RequireSeed(exact(p.vendor)&&exact(p.item)&&exact(p.offer)&&p.amount>=0,"Invalid reviewed offer identity");
                }
                auto& query=p.identity.type==E::Item?items:currencies;
                query.Bind(1,p.identity.id);
                const bool match=query.Step()&&query.Text(0)==name;
                query.Reset();
                RequireSeed(match,"Uncorroborated ArenaNet resource identity");
                out.proofs.push_back(std::move(p));
            }catch(const Database::Error&){throw;}
            catch(const std::exception&){++out.rejected;}
        }
        tx.Commit();
    }
    RequireStandaloneSeedFile(catalog);
    checkDigest();
    return out;
}
Json ApplyReviewedCosts(Database::Connection& db,const ReviewedCostBatch& batch,int64_t stamp,const SeedCancellation& cancel){
    using I=WikiReference::ScopeIdentity;
    using ProofIdentity=std::pair<I,int64_t>;
    std::map<std::string,std::set<ProofIdentity>> all;
    std::map<decltype(std::declval<ReviewedCostProof>().Context()),std::set<ProofIdentity>> contextual;
    for(const auto& p:batch.proofs){
        all[p.reference].insert({p.identity,p.multiplier});
        if(p.contextual)contextual[p.Context()].insert({p.identity,p.multiplier});
    }
    size_t mapped=0,rejected=batch.rejected,unmatched=0;
    // Admit exact offer proof first; a same-age global proof may fill
    // other rows but must not overwrite independently qualified context.
    for(bool contextualPass:{true,false})for(const auto& p:batch.proofs){
        if(p.contextual!=contextualPass)continue;
        cancel.Checkpoint();
        // Contradictory evidence cannot establish a global token identity.
        // Independent, unambiguous offer evidence can still survive.
        if((!p.contextual&&all[p.reference].size()!=1)||
            (p.contextual&&contextual[p.Context()].size()!=1)){++rejected;continue;}
        if(!p.contextual){
            const auto n=WikiReference::AssociateCostToken(db,p.reference,p.identity,stamp,p.source,p.multiplier);
            mapped+=n;if(!n)++unmatched;
            continue;
        }
        auto rows=WikiReference::ByCostReference(db,p.reference);
        rows.erase(std::remove_if(rows.begin(),rows.end(),[&](const auto& r){
            return r.subject.page!=p.vendor||r.object.page!=p.item||
                std::none_of(r.costs.begin(),r.costs.end(),[&](const auto& c){
                    return c.reference==p.reference&&c.sourceKey==p.offer&&c.amount==p.amount;
                });
        }),rows.end());
        if(rows.size()!=1){++unmatched;continue;}
        if(WikiReference::AssociateCost(db,rows.front().rowId,p.reference,p.identity,stamp,p.source,p.multiplier))++mapped;
        else ++unmatched;
    }
    return {{"state",mapped?"partial":"unavailable"},{"observed",mapped},{"rejected",rejected},
        {"unmatched",unmatched},{"catalog_sha256",batch.digest},{"observed_at",stamp}};
}

// Explicit offline pilot replay only. No bulk transport or client query path.
constexpr std::array<const char*,5> BulkVendorScopes{{
    "vendor-bulk-global","vendor-bulk-next","vendor-bulk-repeat","vendor-bulk-dexx","vendor-bulk-magnetite"}};
std::optional<size_t> BulkVendorIndex(const std::string& key){
    const auto found=std::find(BulkVendorScopes.begin(),BulkVendorScopes.end(),key);
    if(found==BulkVendorScopes.end())return {};
    return static_cast<size_t>(found-BulkVendorScopes.begin());
}
std::string BulkVendorQuery(size_t index,uint64_t offset,size_t limit=50){
    RequireSeed(limit==50||limit==200||limit==400,"Unsupported bulk page size");
    const auto targeted=WikiReference::SmwQuery({D::Vendors,R::SoldItem,"Fixture",0});
    const auto begin=targeted.find("]]"),end=targeted.rfind("|limit=");
    RequireSeed(begin!=std::string::npos&&end!=std::string::npos&&end>begin+2,"Missing vendor query contract");
    const char* vendor=index==3?"Acolyte of Balance Dexx":index==4?"Basic Magnetite Exchange Operative":"+";
    return std::string("[[Sells item::+]][[Has vendor::")+vendor+"]]"+
        targeted.substr(begin+2,end-begin-2)+"|limit="+std::to_string(limit)+"|offset="+std::to_string(offset);
}
constexpr size_t ExpansionPages=100,ExpansionRequests=ExpansionPages+1;
constexpr size_t ResumePages=400,ResumeRequests=ResumePages+1,ExpandedPages=ExpansionPages+ResumePages;
constexpr size_t InitialReplayBytes=15*1024*1024,ReplayBytes=64*1024*1024;
using BulkRecords=std::vector<std::pair<size_t,const Json*>>;
// Same source envelope and continuation contract for capture and offline replay.
std::optional<uint64_t> BulkContinuation(const Json& root,uint64_t offset,size_t limit=50){
    RequireSeed(limit==50||limit==200||limit==400,"Unsupported bulk page size");
    RequireSeed(root.is_object()&&!root.contains("error")&&!root.contains("errors")&&
        !root.contains("warnings")&&!root.contains("continue"),"Unqualified bulk envelope");
    const auto& query=root.at("query");
    const auto& print=query.at("printrequests");
    const auto& rows=query.at("results");
    const auto& meta=query.at("meta");
    RequireSeed(print.is_array()&&print.size()<=64&&(rows.is_object()||(rows.is_array()&&rows.empty()))&&
        rows.size()<=limit&&meta.at("count").is_number_integer()&&meta.at("count")==rows.size()&&
        meta.at("offset").is_number_integer()&&meta.at("offset")==offset,"Invalid bulk page metadata");
    if(!root.contains("query-continue-offset"))return {};
    const auto& value=root.at("query-continue-offset");
    RequireSeed(value.is_number_unsigned()&&rows.size()==limit&&value==offset+rows.size(),
        "Nonprogressing bulk continuation");
    return value.get<uint64_t>();
}
// The partition query changes only the vendor predicate; the canonical
// printout fields and bounded continuation contract remain unchanged.
std::string PartitionVendorQuery(const VendorPrefixGroup& group,uint64_t offset,size_t limit=50){
    RequireSeed(offset<=5000,"Invalid vendor partition offset");
    auto query=BulkVendorQuery(0,offset,limit);
    const auto marker=query.find("[[Has vendor::+]]");
    RequireSeed(marker!=std::string::npos,"Missing vendor predicate");
    query.replace(marker,std::string("[[Has vendor::+]]").size(),VendorPartitionPredicate(group));
    return query;
}
std::string PartitionVendorQuery(char prefix,uint64_t offset){
    RequireSeed(prefix>='A'&&prefix<='Z',"Invalid pilot prefix");
    return PartitionVendorQuery(VendorPrefixGroup{std::string(1,prefix)},offset);
}
std::optional<uint64_t> ValidatePartitionPage(const Json& root,const VendorPrefixGroup& group,uint64_t offset,
        std::set<std::string>& keys,size_t limit=50){
    PartitionVendorQuery(group,offset,limit); // validate the bounded scope
    const auto next=BulkContinuation(root,offset,limit);
    std::set<std::string> additions;
    for(const auto& [key,row]:root.at("query").at("results").items()){
        const auto& vendors=row.at("printouts").at("Has vendor");
        RequireSeed(vendors.is_array()&&vendors.size()==1,"Unanchored vendor partition row");
        const auto name=vendors.front().at("fulltext").get<std::string>();
        const auto marker=key.rfind("#vendor");
        RequireSeed(!name.empty()&&marker!=std::string::npos&&key.substr(0,marker)==name&&
            MatchesVendorPrefixGroup(name,group),"Vendor partition predicate mismatch");
        RequireSeed(!keys.count(key)&&additions.insert(key).second,"Overlapping vendor partition rows");
    }
    keys.insert(additions.begin(),additions.end());
    return next;
}
std::optional<uint64_t> ValidatePartitionPage(const Json& root,char prefix,uint64_t offset,
        std::set<std::string>& keys){
    return ValidatePartitionPage(root,VendorPrefixGroup{std::string(1,prefix)},offset,keys);
}
// Actual acquisition uses one bounded plan and the canonical page validator.
// A capped group remains explicitly incomplete; later groups may still help.
constexpr size_t PartitionCaptureRequests=399,PartitionWideRequests=130,PartitionLargeRequests=80;
constexpr size_t PartitionRowLimit=19950,PartitionLegacyGroupRows=4000,PartitionWideLimit=200,PartitionLargeLimit=400;
constexpr uint64_t PartitionSourceMaxOffset=5000;
struct PartitionTraversal {
    size_t group=0,pages=0,requests=0,capped=0,pageLimit=50;
    uint64_t offset=0;
    std::set<std::string> keys;
    explicit PartitionTraversal(size_t limit=50):pageLimit(limit){
        RequireSeed(limit==50||limit==PartitionWideLimit||limit==PartitionLargeLimit,"Unsupported partition page size");
    }
    size_t RequestCeiling() const{return pageLimit==50?PartitionCaptureRequests:
        pageLimit==PartitionWideLimit?PartitionWideRequests:PartitionLargeRequests;}
    bool RowCeiling() const{return keys.size()+pageLimit>PartitionRowLimit;}
    bool Done() const{return group>=VendorPartitionPlan().size()||requests>=RequestCeiling()||RowCeiling();}
    const VendorPrefixGroup& Group() const{return VendorPartitionPlan().at(group);}
    std::string Query() const{return PartitionVendorQuery(Group(),offset,pageLimit);}
    static size_t RecordLimit(const Json& record){
        // Old evidence did not carry a page_limit field and remains 50-row evidence.
        if(!record.contains("page_limit"))return 50;
        const auto& value=record.at("page_limit");
        RequireSeed(value.is_number_integer()&&(value==50||value==PartitionWideLimit||value==PartitionLargeLimit),
            "Unsupported partition evidence page size");
        return value.get<size_t>();
    }
    void ConfigureReplay(const Json& record){
        const auto limit=RecordLimit(record);
        if(!requests)pageLimit=limit;
        RequireSeed(limit==pageLimit,"Mixed partition page sizes");
    }
    std::optional<uint64_t> Admit(const Json& record,const Json& root){
        RequireSeed(!Done()&&RecordLimit(record)==pageLimit&&record.at("scope")=="vendor-partition-page"&&
            record.at("prefixes")==Json(Group())&&record.at("offset")==offset&&
            record.at("request_query")==Query(),"Unapproved partition query or continuation");
        const auto next=ValidatePartitionPage(root,Group(),offset,keys,pageLimit);
        ++requests;++pages;
        // Historical captures retain their exact 4,000-row traversal contract.
        // New 400-row captures have no arbitrary per-group row cap; never
        // request a continuation beyond the verified source offset ceiling.
        const bool sourceCapped=next&&*next>PartitionSourceMaxOffset;
        const bool legacyCapped=pageLimit!=PartitionLargeLimit&&pages==PartitionLegacyGroupRows/pageLimit;
        if(!next||legacyCapped||sourceCapped){
            if(next)++capped;
            ++group;pages=0;offset=0;
        }else offset=*next;
        return next;
    }
    Json Metrics() const{
        return {{"partition_pages",requests},{"partition_unique_keys",keys.size()},
            {"page_limit",pageLimit},{"request_ceiling",RequestCeiling()},
            {"additional_row_ceiling",PartitionRowLimit},
            {"group_row_ceiling",pageLimit==PartitionLargeLimit?Json(nullptr):Json(PartitionLegacyGroupRows)},
            {"source_max_offset",PartitionSourceMaxOffset},
            {"groups_finished_or_capped",group},{"groups_capped",capped},
            {"groups_total",VendorPartitionPlan().size()},{"next_group",group},
            {"next_offset",offset},{"plan_traversed",group==VendorPartitionPlan().size()}};
    }
};
constexpr char PartitionPilotPrefixes[]="ABS";
constexpr size_t PartitionPilotPages=2,PartitionPilotRequests=6;
// Validate raw pilot evidence offline using the same admission contract.
Json VerifyPartitionPilot(const Json& records){
    RequireSeed(records.is_array()&&records.size()<=PartitionPilotRequests,"Invalid partition pilot count");
    std::set<std::string> keys;
    size_t partition=0,page=0;
    uint64_t offset=0;
    Json metrics=Json::array();
    for(const auto& record:records){
        RequireSeed(partition<3&&record.at("scope")=="vendor-partition-pilot"&&
            record.at("prefix")==std::string(1,PartitionPilotPrefixes[partition])&&
            record.at("offset")==offset&&record.at("request_query")==PartitionVendorQuery(PartitionPilotPrefixes[partition],offset),
            "Invalid partition order or scope");
        const auto stamp=WikiConsumers::Positive(record.at("observed_at"));
        RequireSeed(stamp>0&&stamp<=WikiSeed::Now()+300,"Invalid partition observation clock");
        const auto& body=record.at("response").get_ref<const std::string&>();
        RequireSeed(!body.empty()&&body.size()<=2*1024*1024&&Digest(body)==record.at("source_sha256"),
            "Partition body checksum mismatch");
        const auto root=Untrusted::Parse(body,Untrusted::Wiki);
        const auto before=keys.size();
        const auto next=ValidatePartitionPage(root,PartitionPilotPrefixes[partition],offset,keys);
        metrics.push_back({{"prefix",record.at("prefix")},{"offset",offset},{"rows",keys.size()-before},
            {"continuation",next.value_or(0)}});
        if(++page==PartitionPilotPages||!next){++partition;page=0;offset=0;}
        else offset=*next;
    }
    return {{"unique_keys",keys.size()},{"pages",metrics},{"all_pilot_partitions_visited",partition==3}};
}
bool SameBulkPage(const Json& prior,const Json& current){
    return !prior.is_null()&&prior.at("query").at("results")==current.at("query").at("results")&&
        prior.at("query").at("printrequests")==current.at("query").at("printrequests")&&
        prior.value("query-continue-offset",uint64_t{0})==current.value("query-continue-offset",uint64_t{0});
}

// A genuine collection runs independent dataset cursors through one host
// transport. The source offset ceiling is not a per-group offer cap.
constexpr size_t CollectionPageLimit=400;
// Only the current multi-reference collector has no arbitrary GET count cap.
constexpr unsigned CollectionRequestBudget=0;
constexpr const char* CollectionPriorDigest="2d9c071acfcc53a7ec009f2b21b1cdb84d439373db4bcf6f62cace57b48abb79";
constexpr size_t CollectionReplayBytes=CollectionJournalBytes+ReplayBytes;
std::string RevisionRequest(){
    std::string titles;
    for(const auto& spec:WikiConsumers::Sources){if(!titles.empty())titles+='|';titles+=spec.title;}
    titles+='|';titles+=EventTitle;titles+='|';titles+=IndexTitle;titles+="|Currency";
    return "action=query&format=json&formatversion=2&prop=revisions&rvprop=ids%7Ctimestamp%7Ccontent&rvslots=main&redirects=1&titles="+
        WikiReference::PercentEncode(titles);
}
const char* CollectionProperty(const std::string& dataset){
    if(dataset=="vendor")return "Has vendor";
    if(dataset=="container")return "Contains item";
    if(dataset=="collection")return "Is part of collection";
    throw std::runtime_error("Unexpected collection dataset");
}
std::string CollectionQuery(const std::string& dataset,const VendorPrefixGroup& group,uint64_t offset,bool caseAware=false){
    RequireSeed(offset<=PartitionSourceMaxOffset,"Collection source offset ceiling");
    if(dataset=="revisions"){
        RequireSeed(group.empty()&&!offset,"Invalid reference revision scope");
        return RevisionRequest();
    }
    const auto property=CollectionProperty(dataset);
    const auto predicate=group.empty()?"[["+std::string(property)+"::+]]":
        VendorPartitionPredicate(group,property,true,caseAware);
    if(dataset=="vendor"){
        auto query=BulkVendorQuery(0,offset,CollectionPageLimit);
        const auto marker=query.find("[[Has vendor::+]]");
        RequireSeed(marker!=std::string::npos,"Missing vendor predicate");
        query.replace(marker,std::string("[[Has vendor::+]]").size(),predicate);
        return query;
    }
    const auto targeted=WikiReference::SmwQuery({dataset=="container"?D::Containers:D::Collections,
        dataset=="container"?R::Child:R::Group,"Fixture",0});
    const auto begin=targeted.find("]]"),end=targeted.rfind("|limit=");
    RequireSeed(begin!=std::string::npos&&end!=std::string::npos&&end>begin+2,"Missing relationship query contract");
    return predicate+targeted.substr(begin+2,end-begin-2)+"|limit="+std::to_string(CollectionPageLimit)+
        "|offset="+std::to_string(offset);
}
std::string CollectionScopeKey(const std::string& dataset,const VendorPrefixGroup& group){
    return dataset+":"+Json(group).dump();
}
struct CollectionTask {
    std::string dataset;
    VendorPrefixGroup group;
    uint64_t offset=0;
    Json previous; // exact historical page used only for a diagnostic boundary
    bool caseAware=false;
    bool Boundary() const{return !previous.is_null();}
    size_t Limit() const{return Boundary()?PartitionTraversal::RecordLimit(previous):dataset=="revisions"?0:CollectionPageLimit;}
    std::string Query() const{return Boundary()?previous.at("request_query").get<std::string>():
        CollectionQuery(dataset,group,offset,caseAware);}
    std::string Key() const{return CollectionScopeKey(dataset,group);}
    Json Fields() const{
        Json result={{"dataset",dataset},{"prefixes",group},{"offset",offset},{"page_limit",Limit()},
            {"boundary",Boundary()},{"request_query",Query()}};
        if(caseAware)result["case_policy"]=2;
        return result;
    }
    std::string WireQuery() const{return dataset=="revisions"?Query():"action=ask&format=json&query="+WikiReference::PercentEncode(Query());}
};
// Split only on supported literal prefixes. A parent remains explicitly
// source-limited: names ending at the prefix or using other punctuation or
// non-ASCII characters are not inferred absent by traversing its children.
std::vector<std::string> CollectionNames(const Json& row,const char* property){
    std::vector<std::string> out;
    try{
        const auto& values=row.at("printouts").at(property);
        if(!values.is_array())return out;
        for(const auto& value:values)
            if(value.is_object()&&value.contains("fulltext")&&value.at("fulltext").is_string()){
                const auto name=value.at("fulltext").get<std::string>();
                if(RefreshEngine::ValidExactText(name)&&std::find(out.begin(),out.end(),name)==out.end())out.push_back(name);
            }
    }catch(const std::exception&){/* retain independently anchored neighboring rows */}
    return out;
}
struct CollectionTraversal {
    std::deque<CollectionTask> pending;
    std::map<std::string,std::set<std::string>> seen;
    std::map<std::string,std::set<std::string>> unique;
    Json states=Json::object();
    size_t accepted=0,boundaries=0,gaps=0,refinements=0;
    static constexpr size_t RevisitAfter=3;
    struct DeferredTask {CollectionTask task;size_t good=0;bool legacy=false;size_t history=0;};
    std::deque<DeferredTask> deferred;
    std::vector<CollectionTask> parked;
    std::map<std::string,unsigned> deferralCounts;
    std::optional<CollectionTask> lastExhausted;
    bool legacyDeferralUsed=false;
    bool modernPolicySeen=false;
    bool casePolicy=false;
    bool excludeLeadingSpace=false,hasHistoricalPrior=false;
    size_t repairGroups=0;
    Json vendorGap;
    bool vendorGapRecovered=false;
    Json deferralHistory=Json::array();
    explicit CollectionTraversal(const Json& prior){
        // Only exact legacy scope cursors are reusable. The global A-heavy
        // capture remains evidence, not an asserted complete A traversal.
        PartitionTraversal historical;
        std::map<std::string,Json> last;
        for(const auto& record:prior){
            if(record.at("scope").get<std::string>().rfind("wiki-collection-",0)!=0)hasHistoricalPrior=true;
            if(record.at("scope")!="vendor-partition-page")continue;
            historical.ConfigureReplay(record);
            const auto& body=record.at("response").get_ref<const std::string&>();
            RequireSeed(body.size()<=2*1024*1024&&Digest(body)==record.at("source_sha256"),"Historical partition body mismatch");
            const auto root=Untrusted::Parse(body,Untrusted::Wiki);
            const auto group=record.at("prefixes").get<VendorPrefixGroup>();
            const auto key=CollectionScopeKey("vendor",group);
            historical.Admit(record,root);
            for(const auto& row:root.at("query").at("results").items()){
                seen[key].insert(row.key());unique["vendor"].insert(row.key());
            }
            last[key]=record;
        }
        pending.push_back({"revisions",{},0,{}});
        pending.push_back({"container",{},0,{}});
        pending.push_back({"collection",{},0,{}});
        auto enqueue=[&](const VendorPrefixGroup& group){
            const auto key=CollectionScopeKey("vendor",group);
            const auto it=last.find(key);
            if(it==last.end()){pending.push_back({"vendor",group,0,{}});return;}
            const auto& record=it->second;
            const auto root=Untrusted::Parse(record.at("response").get_ref<const std::string&>(),Untrusted::Wiki);
            const auto next=BulkContinuation(root,record.at("offset").get<uint64_t>(),PartitionTraversal::RecordLimit(record));
            if(next&&*next<=PartitionSourceMaxOffset)
                pending.push_back({"vendor",group,record.at("offset").get<uint64_t>(),record});
            else{
                states[key]={{"state",next?"source_limited":"terminal_historical"},{"keys",seen[key].size()}};
                if(next)Split({"vendor",group,0,{}});
            }
            last.erase(it);
        };
        for(const auto& group:VendorPartitionPlan())
            if(group.front().size()==1)enqueue(group);
        enqueue({"A"});
        // Older supported plans used two-letter A groups. Their offers remain
        // replayable, but the new single A traversal cannot inherit their offsets.
    }
    bool Done() const{return pending.empty()&&deferred.empty()&&parked.empty();}
    bool HasNext() const{return !pending.empty();}
    const CollectionTask& Next() const{
        RequireSeed(HasNext(),"No pending Wiki collection task");
        return pending.front();
    }
    void Split(const CollectionTask& task){
        if(task.dataset=="revisions")return;
        const auto groups=RefineCollectionGroup(task.group,task.caseAware,false,excludeLeadingSpace);
        if(!groups.empty())++refinements;
        for(const auto& group:groups)pending.push_back({task.dataset,group,0,{},task.caseAware});
    }
    void BeginCasePolicy(const Json& record){
        const auto stamp=WikiConsumers::Positive(record.at("observed_at"));
        const auto mode=record.at("mode").get<std::string>();
        RequireSeed(!casePolicy&&record.at("case_policy")==2&&stamp>0&&stamp<=WikiSeed::Now()+300,
            "Invalid or repeated case policy transition");
        RequireSeed((mode=="repair"&&Done())||(mode=="fresh"&&!accepted&&!boundaries&&deferred.empty()&&parked.empty()),
            "Case policy transition cannot change an active historical cursor");
        // The optional policy is journaled on fresh generations only. Older
        // captures and repairs retain their original cursor ordering.
        RequireSeed(!record.contains("exclude_leading_space")||
            (mode=="fresh"&&record.at("exclude_leading_space")==true),
            "Leading-space policy requires a fresh collection");
        excludeLeadingSpace=record.value("exclude_leading_space",false);
        // The recurring policy starts from a fresh root, not the #61
        // historical vendor partition plan. Retain all supported punctuation
        // roots that were not already covered by that plan.
        if(record.value("production_cycle",false)){
            RequireSeed(mode=="fresh"&&excludeLeadingSpace&&!hasHistoricalPrior,
                "Recurring collection must start without historical cursors");
            pending.push_back({"vendor",{"'","-",".","(",")"},0,{},true});
        }
        // Derive from all replayed states, not the last run. Grouped/empty
        // parent scopes were already subdivided. Only limited singletons
        // omitted lowercase children; terminal scopes need no repair.
        std::vector<CollectionTask> repair;
        for(const auto& [key,value]:states.items()){
            if(value.at("state")!="source_limited")continue;
            const auto colon=key.find(':');
            RequireSeed(colon!=std::string::npos,"Invalid historical scope key");
            const auto dataset=key.substr(0,colon);
            const auto group=Json::parse(key.substr(colon+1)).get<VendorPrefixGroup>();
            for(const auto& child:RefineCollectionGroup(group,true,true,excludeLeadingSpace))
                repair.push_back({dataset,child,0,{},true});
        }
        for(auto& task:pending)task.caseAware=true;
        for(auto& task:repair)pending.push_back(std::move(task));
        repairGroups=repair.size();
        casePolicy=true;
    }
    void MatchCursor(const Json& record,const CollectionTask& task) const{
        RequireSeed(record.is_object()&&record.at("dataset")==task.dataset&&record.at("prefixes")==Json(task.group)&&
            record.at("offset").is_number_unsigned()&&record.at("offset")==task.offset&&
            record.at("page_limit")==task.Limit()&&record.at("boundary")==task.Boundary()&&
            record.at("request_query")==task.Query()&&
            record.value("case_policy",1u)==(task.caseAware?2u:1u),"Unapproved Wiki collection cursor");
    }
    static bool IndependentVendor(const CollectionTask& a,const CollectionTask& b){
        if(a.dataset!="vendor"||b.dataset!="vendor"||a.group.empty()||b.group.empty())return false;
        for(const auto& x:a.group)for(const auto& y:b.group)
            if(VendorPrefixStarts(x,y)||VendorPrefixStarts(y,x))return false;
        return true;
    }
    static bool IndependentScope(const CollectionTask& a,const CollectionTask& b){
        if(!a.caseAware)return IndependentVendor(a,b);
        if(a.dataset=="revisions"||b.dataset=="revisions"||a.group.empty()||b.group.empty())return false;
        if(a.dataset!=b.dataset)return true;
        for(const auto& x:a.group)for(const auto& y:b.group)
            if(VendorPrefixStarts(x,y,true)||VendorPrefixStarts(y,x,true))return false;
        return true;
    }
    bool CanDefer(const Json& stop) const{
        // Only an exhausted bare 403 on a working authenticated vendor
        // query is eligible. Explicit denial, unsafe responses, and
        // Retry-After are terminal, not reasons to switch scopes.
        if(!HasNext()||(!accepted&&!boundaries)||
            (!Next().caseAware&&Next().dataset!="vendor")||Next().dataset=="revisions"||
            Next().Boundary()||stop.value("http_status",0)!=403||
            stop.value("explicit_denial",true)||stop.value("hard_failure",false)||
            stop.value("retry_header_present",true)||stop.value("retry_after",uint64_t{1})!=0||
            stop.value("reason",std::string{})!="transport_or_http")return false;
        MatchCursor(stop,Next());
        const auto policy=stop.value("retry_policy",1u);
        if(policy==1){
            if(legacyDeferralUsed||modernPolicySeen||!deferralCounts.empty()||
                stop.value("consecutive_failures",0u)!=3)return false;
        }else if(policy!=2||stop.value("consecutive_failures",0u)!=WikiFailureLimit||
            lastExhausted)return false; // no success since an exhausted query
        const auto count=deferralCounts.find(Next().Key());
        if(policy==2&&count!=deferralCounts.end()&&count->second>=WikiDeferralLimit)
            return true; // park at the same offset, even if no other work remains
        return std::any_of(std::next(pending.begin()),pending.end(),[&](const auto& task){
            return IndependentScope(Next(),task)&&!task.Boundary();
        });
    }
    bool MustPark(const Json& stop) const{
        if(stop.value("retry_policy",1u)!=2||!HasNext())return false;
        const auto it=deferralCounts.find(Next().Key());
        return it!=deferralCounts.end()&&it->second>=WikiDeferralLimit;
    }
    void MaybeRevisit(const CollectionTask* good=nullptr,bool validated=false){
        if(validated)lastExhausted.reset();
        // Reverse insertion at the head preserves FIFO order for multiple
        // simultaneously ready revisits. Failed/empty responses cannot
        // count as positive independent evidence for a deferred partition.
        std::vector<CollectionTask> ready;
        for(auto it=deferred.begin();it!=deferred.end();){
            if(good&&IndependentScope(it->task,*good))++it->good;
            const bool due=it->good>=RevisitAfter||
                (it->legacy&&pending.empty()&&it->good>0);
            if(!due){++it;continue;}
            const auto key=it->task.Key();
            states[key]={{"state","revisit_pending"},{"offset",it->task.offset},{"keys",seen[key].size()}};
            auto& history=deferralHistory.at(it->history);
            history["revisit_scheduled"]=true;
            history["good_pages_before_revisit"]=it->good;
            ready.push_back(std::move(it->task));
            it=deferred.erase(it);
        }
        for(auto it=ready.rbegin();it!=ready.rend();++it)pending.push_front(std::move(*it));
    }
    void Defer(const Json& record){
        RequireSeed(CanDefer(record),"Unapproved or consecutive exhausted vendor deferral");
        const auto observed=WikiConsumers::Positive(record.at("observed_at"));
        const auto when=WikiConsumers::Positive(record.at("deferred_at"));
        RequireSeed(observed>0&&when>=observed&&when-observed>=60&&when<=WikiSeed::Now()+300&&
            record.at("not_before").is_number_integer()&&when>=record.at("not_before").get<int64_t>(),
            "Deferral cooldown not established");
        const bool legacy=record.value("retry_policy",1u)==1;
        const bool park=MustPark(record);
        RequireSeed(record.at("scope")== (park?"wiki-collection-park":"wiki-collection-deferral"),
            "Invalid vendor deferral disposition");
        auto task=std::move(pending.front());pending.pop_front();
        const auto key=task.Key();
        if(legacy)legacyDeferralUsed=true;
        else modernPolicySeen=true;
        lastExhausted=task;
        auto& count=deferralCounts[key];
        if(park){
            states[key]={{"state","parked_incomplete"},{"offset",task.offset},{"keys",seen[key].size()}};
            deferralHistory.push_back({{"dataset",task.dataset},{"prefixes",task.group},
                {"offset",task.offset},{"deferred_at",when},{"partition_deferrals",count},{"parked",true}});
            parked.push_back(std::move(task));
            return;
        }
        ++count;
        states[key]={{"state","temporarily_deferred"},{"offset",task.offset},{"keys",seen[key].size()}};
        Json history={{"dataset",task.dataset},{"prefixes",task.group},
            {"offset",task.offset},{"deferred_at",when},{"revisit_scheduled",false}};
        if(!legacy)history["partition_deferrals"]=count;
        const auto index=deferralHistory.size();
        deferralHistory.push_back(std::move(history));
        deferred.push_back({std::move(task),0,legacy,index});
    }
    void Match(const Json& record,const CollectionTask& task) const{
        MatchCursor(record,task);
        const auto stamp=WikiConsumers::Positive(record.at("observed_at"));
        const auto& body=record.at("response").get_ref<const std::string&>();
        RequireSeed(stamp>0&&stamp<=WikiSeed::Now()+300&&body.size()<=2*1024*1024&&
            HexDigest(record.at("source_sha256"))&&Digest(body)==record.at("source_sha256"),"Invalid Wiki collection evidence");
    }
    Json VendorGapRepairRecord() const{
        RequireSeed(Done()&&casePolicy&&!vendorGapRecovered&&!vendorGap.is_null(),"No eligible retained G vendor gap");
        auto record=vendorGap;record["scope"]="wiki-collection-vendor-gap-repair";return record;
    }
    void Admit(const Json& record){
        if(record.at("scope")=="wiki-collection-next-day"){
            const auto stamp=WikiConsumers::Positive(record.at("observed_at"));
            RequireSeed(excludeLeadingSpace&&pending.empty()&&!Done()&&stamp<=WikiSeed::Now()+300,
                "Invalid next-day collection resumption");
            int64_t last=0;
            for(const auto& entry:deferralHistory)last=std::max(last,entry.at("deferred_at").get<int64_t>());
            RequireSeed(WikiNextDayDue(last,last,stamp),"Deferred collection must wait until the next UTC day");
            auto resume=[&](CollectionTask task){
                const auto key=task.Key();
                deferralCounts.erase(key);
                states[key]={{"state","revisit_pending"},{"offset",task.offset},{"keys",seen[key].size()}};
                pending.push_back(std::move(task));
            };
            for(auto& entry:deferred)resume(std::move(entry.task));
            for(auto& task:parked)resume(std::move(task));
            deferred.clear();parked.clear();lastExhausted.reset();
            return;
        }
        if(record.at("scope")=="wiki-collection-vendor-gap-repair"){
            RequireSeed(record==VendorGapRepairRecord(),"Vendor gap repair must match the exact retained response");
            const auto key=CollectionScopeKey("vendor",{"G"});
            RequireSeed(states.at(key).at("state")=="source_rejected"&&states.at(key).at("offset")==400,
                "Vendor gap repair cursor changed");
            pending.push_front({"vendor",{"G"},400,{},record.value("case_policy",1u)==2});
            auto page=record;page["scope"]="wiki-collection-page";page.erase("reason");
            Admit(page); // qualify the original envelope, not a rewritten response or timestamp
            vendorGapRecovered=true;--gaps;
            // Subsequent requests use the already qualified literal case policy.
            for(auto& task:pending)task.caseAware=true;
            return;
        }
        if(record.at("scope")=="wiki-collection-case-policy"){BeginCasePolicy(record);return;}
        if(record.at("scope")=="wiki-collection-deferral"||record.at("scope")=="wiki-collection-park"){Defer(record);return;}
        const auto task=Next();
        Match(record,task);
        const auto key=task.Key();
        if(record.at("scope")=="wiki-collection-gap"){
            RequireSeed(record.at("reason")=="source_contract_rejected","Invalid collection gap");
            if(task.dataset=="vendor"&&task.group==VendorPrefixGroup{"G"}&&task.offset==400&&!task.Boundary()&&!vendorGapRecovered)
                vendorGap=record;
            pending.pop_front();++gaps;
            states[key]={{"state","source_rejected"},{"offset",task.offset},{"keys",seen[key].size()}};
            // If disjunction failed, individual literal prefixes can still
            // supply independently qualified coverage, without retrying it.
            if(!task.Boundary()&&task.group.size()>1)Split(task);
            MaybeRevisit();
            return;
        }
        RequireSeed(record.at("scope")=="wiki-collection-page","Unexpected collection observation");
        const auto root=Untrusted::Parse(record.at("response").get_ref<const std::string&>(),Untrusted::Wiki);
        if(task.dataset=="revisions"){
            RequireSeed(root.is_object()&&!root.contains("error")&&!root.contains("errors")&&
                !root.contains("warnings")&&!root.contains("continue"),"Unqualified revision envelope");
            const auto& pages=root.at("query").at("pages");
            RequireSeed(pages.is_array()&&pages.size()<=8,"Invalid reference revision batch");
            pending.pop_front();++accepted;
            states[key]={{"state","observed"},{"pages",pages.size()}};
            MaybeRevisit(nullptr,true);
            return;
        }
        const auto next=BulkContinuation(root,task.offset,task.Limit());
        if(task.Boundary()){
            const auto old=Untrusted::Parse(task.previous.at("response").get_ref<const std::string&>(),Untrusted::Wiki);
            RequireSeed(next&&*next<=PartitionSourceMaxOffset&&SameBulkPage(old,root),"Changed historical collection boundary");
            pending.pop_front();++boundaries;
            pending.push_back({task.dataset,task.group,*next,{},task.caseAware});
            states[key]={{"state","boundary_verified"},{"offset",*next},{"keys",seen[key].size()}};
            MaybeRevisit(nullptr,true);
            return;
        }
        const auto& rows=root.at("query").at("results");
        const auto property=CollectionProperty(task.dataset);
        std::set<std::string> additions;
        for(const auto& [sourceKey,row]:rows.items()){
            const auto names=CollectionNames(row,property);
            // Row identity qualification belongs to ReplayBulkVendors and
            // the canonical parser. An unsupported subobject (e.g. a
            // historical Gem Store row) does not invalidate an otherwise
            // valid cursor. Prefix mismatches and overlaps remain fatal.
            if(!task.group.empty()&&!names.empty())
                RequireSeed(std::any_of(names.begin(),names.end(),[&](const auto& name){
                    return MatchesVendorPrefixGroup(name,task.group,task.caseAware);
                }),"Collection prefix predicate mismatch");
            RequireSeed(!seen[key].count(sourceKey)&&additions.insert(sourceKey).second,"Overlapping collection continuation");
        }
        // Mutate the cursor only after the complete source envelope was checked.
        seen[key].insert(additions.begin(),additions.end());
        unique[task.dataset].insert(additions.begin(),additions.end());
        pending.pop_front();++accepted;
        if(next&&*next<=PartitionSourceMaxOffset){
            pending.push_back({task.dataset,task.group,*next,{},task.caseAware});
            states[key]={{"state","pending"},{"offset",*next},{"keys",seen[key].size()}};
        }else{
            states[key]={{"state",next?"source_limited":"terminal"},{"keys",seen[key].size()}};
            if(next){states[key]["next_source_offset"]=*next;Split(task);}
        }
        MaybeRevisit(rows.empty()?nullptr:&task,true);
    }
    Json Metrics() const{
        Json counts=Json::object(),todo=Json::array();
        for(const auto& [name,keys]:unique)counts[name]=keys.size();
        for(const auto& task:pending)todo.push_back({{"dataset",task.dataset},{"prefixes",task.group},
            {"offset",task.offset},{"boundary",task.Boundary()}});
        for(const auto& entry:deferred){
            const auto& task=entry.task;
            todo.push_back({{"dataset",task.dataset},{"prefixes",task.group},
                {"offset",task.offset},{"boundary",task.Boundary()},{"deferred",true}});
        }
        for(const auto& task:parked)todo.push_back({{"dataset",task.dataset},{"prefixes",task.group},
            {"offset",task.offset},{"boundary",task.Boundary()},{"parked",true}});
        Json metrics={{"accepted_pages",accepted},{"diagnostic_boundaries",boundaries},{"source_gaps",gaps},
            {"refined_scopes",refinements},{"raw_keys_by_dataset",counts},{"scope_states",states},
            {"pending",todo},{"plan_traversed",Done()},{"prefix_namespace_exhaustive",false},
            {"authoritative_absence",false},{"page_limit",CollectionPageLimit},{"source_max_offset",PartitionSourceMaxOffset}};
        // Preserve historical manifests/replay shape when no deferral occurred.
        if(legacyDeferralUsed&&!modernPolicySeen){
            metrics["deferral"]=deferralHistory.front();
            metrics["good_pages_since_deferral"]=deferred.empty()?
                deferralHistory.front().value("good_pages_before_revisit",size_t{0}):deferred.front().good;
        }else if(modernPolicySeen){
            metrics["deferrals"]=deferralHistory;
            metrics["partition_deferral_counts"]=deferralCounts;
            metrics["parked_scopes"]=parked.size();
        }
        if(casePolicy){metrics["case_policy"]=2;metrics["initial_case_repair_groups"]=repairGroups;}
        if(excludeLeadingSpace)metrics["exclude_leading_space"]=true;
        if(vendorGapRecovered)metrics["vendor_g_gap_recovered"]=true;
        return metrics;
    }
};
bool IsCollectionRecord(const Json& record){
    const auto scope=record.value("scope",std::string{});
    return scope=="wiki-collection-page"||scope=="wiki-collection-gap"||
        scope=="wiki-collection-deferral"||scope=="wiki-collection-park"||scope=="wiki-collection-case-policy"||
        scope=="wiki-collection-vendor-gap-repair"||scope=="wiki-collection-next-day";
}
// Preserve qualified non-vendor facts through the same targeted interpreter,
// not an independent bulk normalization path. One source row may belong to
// several collection groups; those memberships are separate relations.
Json ReplayCollectionRelations(Database::Connection& db,const std::vector<const Json*>& records,
        const std::string& dataset,const fs::path& catalog,const SeedCancellation& cancel){
    using namespace WikiReference;
    using E=EntityType;
    using Key=std::pair<std::string,std::string>;
    struct Entry {std::string fingerprint;std::vector<Relationship> relationships;};
    std::map<Key,Entry> accepted;
    std::set<Key> conflicts;
    size_t raw=0,rejected=0,repeated=0,pages=0;
    const auto kind=dataset=="container"?D::Containers:D::Collections;
    const auto role=dataset=="container"?R::Child:R::Group;
    const auto property=CollectionProperty(dataset);
    for(const auto* record:records){
        cancel.Checkpoint();
        if(record->at("scope")!="wiki-collection-page"||record->at("dataset")!=dataset||record->at("boundary")==true)continue;
        ++pages;
        const auto root=Untrusted::Parse(record->at("response").get_ref<const std::string&>(),Untrusted::Wiki);
        const auto offset=record->at("offset").get<uint64_t>();
        const auto stamp=record->at("observed_at").get<int64_t>();
        const auto& query=root.at("query");const auto& print=query.at("printrequests");
        const auto& rows=query.at("results");raw+=rows.size();
        std::map<std::string,Json> groups;
        for(const auto& [key,row]:rows.items()){
            const auto names=CollectionNames(row,property);
            if(names.empty()||(dataset=="container"&&names.size()!=1)){++rejected;continue;}
            const auto fingerprint=Digest(print.dump()+row.dump());
            for(const auto& name:names){
                if(!SafeSmwPage(name)){++rejected;continue;}
                const Key identity{name,key};
                if(conflicts.count(identity))continue;
                const auto prior=accepted.find(identity);
                if(prior!=accepted.end()){
                    if(prior->second.fingerprint==fingerprint)++repeated;
                    else{accepted.erase(prior);conflicts.insert(identity);}
                    continue;
                }
                accepted.emplace(identity,Entry{fingerprint,{}});
                groups[name][key]=row;
            }
        }
        for(const auto& [name,group]:groups){
            cancel.Checkpoint();
            Json projection={{"query",{{"printrequests",print},{"results",group},{"meta",query.at("meta")}}}};
            if(root.contains("query-continue-offset"))projection["query-continue-offset"]=root.at("query-continue-offset");
            auto parsed=ParseSmw(projection.dump(),{kind,role,name,offset},stamp);
            rejected+=parsed.rejected;
            for(auto& row:parsed.relationships){
                row.facts.erase(std::remove_if(row.facts.begin(),row.facts.end(),
                    [](const auto& f){return f.field==Field::Notes;}),row.facts.end());
                const auto found=accepted.find({name,row.sourceKey});
                if(found!=accepted.end())found->second.relationships.push_back(std::move(row));
            }
        }
    }
    // Exact typed catalogue corroboration; never turn a similar page name
    // or a chained independent ID array into an active numeric association.
    using PageKey=std::pair<int,std::string>;
    std::map<PageKey,std::set<uint32_t>> candidates;
    for(const auto& entry:accepted)for(const auto& row:entry.second.relationships)
        for(const auto* id:{&row.subject,&row.object})if(id->type==E::Item||id->type==E::Skin){
            auto& ids=candidates[{static_cast<int>(id->type),id->page}];
            if(id->id)ids.insert(*id->id);
            ids.insert(id->candidates.begin(),id->candidates.end());
        }
    std::set<std::tuple<int,std::string,uint32_t>> confirmed;
    std::string catalogDigest;
    if(!catalog.empty()&&!candidates.empty()){
        try{
            RequireSeed(RegularSeedFile(catalog,MaxSeedDatabaseBytes),"Unavailable relationship identity catalogue");
            const auto bytes=fs::file_size(catalog);
            const auto digest=DigestFile(catalog,bytes,MaxSeedDatabaseBytes,cancel);
            VerifyStandaloneCandidate(catalog,cancel);
            {
                Database::Connection anet(catalog.u8string(),Database::Connection::OpenMode::ReadOnly);
                anet.BoundUntrustedRead(std::chrono::seconds(90),cancel.cancelled,cancel.context);
                Database::Transaction read(anet,Database::Transaction::Mode::Read);
                auto items=anet.Prepare("SELECT name FROM reference_items WHERE id=? AND complete=1");
                auto skins=anet.Prepare("SELECT name FROM skins WHERE id=? AND common_verified_at>0 AND catalog=1");
                for(const auto& [page,ids]:candidates){
                    cancel.Checkpoint();
                    if(ids.size()!=1)continue;
                    auto& query=page.first==static_cast<int>(E::Item)?items:skins;
                    const auto id=*ids.begin();query.Bind(1,id);
                    if(query.Step()&&query.Text(0)==page.second)confirmed.emplace(page.first,page.second,id);
                    query.Reset();
                }
                read.Commit();
            }
            RequireStandaloneSeedFile(catalog);
            RequireSeed(DigestFile(catalog,bytes,MaxSeedDatabaseBytes,cancel)==digest,"Relationship identity catalogue changed");
            catalogDigest=digest;
        }catch(const std::exception& error){
            cancel.Checkpoint();confirmed.clear();
            std::cerr<<"Collection identity catalogue unavailable: "<<error.what()<<"\n";
        }
    }
    size_t merged=0,qualified=0,typed=0;
    Observation observation;
    auto flush=[&]{
        if(observation.relationships.empty())return;
        int64_t stamp=0;for(const auto& row:observation.relationships)stamp=std::max(stamp,row.observed);
        const auto result=Merge(db,observation,stamp,Origin::Seed);
        merged+=result.merged+result.retained;
        observation.relationships.clear();
    };
    for(auto& [key,entry]:accepted){
        cancel.Checkpoint();
        if(observation.scope.page!=key.first){
            flush();observation.scope={kind,role,key.first,0};
            observation.qualification=Qualification::Partial;
        }
        for(auto& row:entry.relationships){
            for(auto* id:{&row.subject,&row.object})if(id->id){
                if(confirmed.count({static_cast<int>(id->type),id->page,*id->id}))++typed;
                else{
                    id->candidates={*id->id};id->candidateAt=id->observed;id->candidateSource=id->associationSource;
                    id->id.reset();id->association=Association::Unresolved;id->associationSource.clear();
                }
            }
            observation.relationships.push_back(std::move(row));++qualified;
            if(observation.relationships.size()>=256)flush();
        }
    }
    flush();
    return {{"state",merged?"partial":"unavailable"},{"observed",merged},{"pages",pages},{"raw_rows",raw},
        {"qualified",qualified},{"typed_endpoints",typed},{"rejected_rows",rejected},{"repeated_rows",repeated},
        {"conflicting_keys",conflicts.size()},{"catalog_sha256",catalogDigest}};
}

Json ReplayBulkVendors(Database::Connection& db,const BulkRecords& records,
        const fs::path& catalog,const SeedCancellation& cancel,bool expansion=false,bool resumed=false){
    using namespace WikiReference;
    struct Parsed {Relationship row;std::string fingerprint;};
    std::map<std::string,Parsed> accepted;
    std::set<std::string> conflicts,globalKeys,collectionKeys;
    Json first,lastGlobal,report={{"state","unavailable"},{"observed",0},{"pages",Json::array()}};
    std::optional<uint64_t> next;
    PartitionTraversal partitions;
    size_t repeated=0,rejected=0,overlap=0,rawRows=0;
    bool traversal=false,stable=false,repeatObserved=false;
    for(const auto& [index,entry]:records){
        cancel.Checkpoint();
        const auto& record=*entry;
        Json page={{"scope",record.at("scope")},{"state","unavailable"}};
        bool halt=false;
        try{
            const auto stamp=WikiConsumers::Positive(record.at("observed_at"));
            RequireSeed(record.at("offset").is_number_unsigned(),"Invalid bulk offset");
            const auto offset=record.at("offset").get<uint64_t>();
            const auto ceiling=resumed?ExpandedPages:ExpansionPages;
            if(index<6)RequireSeed((index==5?resumed&&next&&*next==50*ExpansionPages&&offset==50*(ExpansionPages-1):
                index==1?next&&offset==*next:offset==0)&&
                offset<=(expansion?50*(ceiling-1):50)&&
                record.at("request_query")==BulkVendorQuery(index,offset),"Unapproved bulk query or continuation");
            else if(index==6){
                partitions.ConfigureReplay(record);
                RequireSeed(!partitions.Done()&&record.at("prefixes")==Json(partitions.Group())&&
                    offset==partitions.offset&&record.at("request_query")==partitions.Query(),
                    "Unapproved vendor partition query");
            }else RequireSeed(index==7&&(record.at("scope")=="wiki-collection-page"||
                record.at("scope")=="wiki-collection-vendor-gap-repair")&&
                record.at("dataset")=="vendor"&&record.at("boundary")==false,
                "Unexpected validated vendor collection record");
            page["offset"]=offset;
            if(record.at("response").is_null()){report["pages"].push_back(page);if(expansion)break;continue;}
            const auto& body=record.at("response").get_ref<const std::string&>();
            RequireSeed(!body.empty()&&body.size()<=2*1024*1024&&HexDigest(record.at("source_sha256"))&&
                Digest(body)==record.at("source_sha256"),"Bulk source body checksum mismatch");
            page["sha256"]=record.at("source_sha256");
            page["observed_at"]=stamp;
            const auto root=Untrusted::Parse(body,Untrusted::Wiki);
            const auto continuation=index==6?partitions.Admit(record,root):
                BulkContinuation(root,offset,index==7?CollectionPageLimit:50);
            if(index==6||index==7){page["prefixes"]=record.at("prefixes");page["page_limit"]=record.value("page_limit",size_t{50});}
            const auto& query=root.at("query");
            const auto& print=query.at("printrequests");
            const auto& rows=query.at("results");
            const auto& meta=query.at("meta");
            page["rows"]=rows.size();page["continuation"]=continuation.value_or(0);
            rawRows+=rows.size();
            if(index==7)for(const auto& row:rows.items())collectionKeys.insert(row.key());
            if(index==5){
                const bool match=SameBulkPage(lastGlobal,root);
                report["resume_boundary_stable"]=match;
                page["state"]=match?"boundary_match":"boundary_changed";
                report["pages"].push_back(std::move(page));
                if(!match)break;
                continue; // diagnostic only; never renew observations
            }
            if(index==0){
                first=root;lastGlobal=root;next=continuation;
                for(const auto& entry:rows.items())globalKeys.insert(entry.key());
            }else if(index==1){
                size_t shared=0;
                for(const auto& entry:rows.items())shared+=globalKeys.count(entry.key());
                overlap+=shared;page["overlapping_rows"]=shared;traversal=overlap==0;
                if(expansion){
                    next=continuation;lastGlobal=root;
                    for(const auto& entry:rows.items())globalKeys.insert(entry.key());
                    halt=shared!=0;
                }
            }else if(index==2){
                repeatObserved=true;
                stable=SameBulkPage(first,root);
                page["state"]=stable?"repeat_match":"repeat_changed";
                report["pages"].push_back(page);continue; // never renew repeated evidence
            }
            // Group by an exact independently anchored sold page; the shared
            // parser verifies descriptors and field/relationship semantics.
            // Keep original response metadata (not invented per-group counts).
            std::map<std::string,Json> groups;
            const auto expected=index==3?std::string("Acolyte of Balance Dexx"):
                index==4?std::string("Basic Magnetite Exchange Operative"):std::string{};
            for(const auto& [key,row]:rows.items()){
                try{
                    const auto& items=row.at("printouts").at("Sells item");
                    const auto& vendors=row.at("printouts").at("Has vendor");
                    RequireSeed(items.is_array()&&items.size()==1&&vendors.is_array()&&vendors.size()==1,
                        "Unanchored bulk row");
                    const auto title=items.front().at("fulltext").get<std::string>();
                    const auto vendor=vendors.front().at("fulltext").get<std::string>();
                    const auto marker=key.rfind("#vendor");
                    RequireSeed(SafeSmwPage(title)&&marker!=std::string::npos&&key.substr(0,marker)==vendor&&
                        (expected.empty()||vendor==expected),"Unexpected bulk vendor identity");
                    groups[title][key]=row;
                }catch(const std::exception&){++rejected;}
            }
            size_t qualified=0;
            for(const auto& [title,group]:groups){
                cancel.Checkpoint();
                Json projection={{"query",{{"printrequests",print},{"results",group},{"meta",meta}}}};
                if(continuation)projection["query-continue-offset"]=*continuation;
                auto parsed=ParseSmw(projection.dump(),{D::Vendors,R::SoldItem,title,offset},stamp);
                rejected+=parsed.rejected;
                for(auto& row:parsed.relationships){
                    const auto key=row.sourceKey;
                    if(conflicts.count(key))continue;
                    const auto fingerprint=Digest(print.dump()+group.at(key).dump());
                    const auto prior=accepted.find(key);
                    if(prior!=accepted.end()){
                        if(prior->second.fingerprint==fingerprint)++repeated;
                        else{accepted.erase(prior);conflicts.insert(key);}
                        continue;
                    }
                    accepted.emplace(key,Parsed{std::move(row),fingerprint});++qualified;
                }
            }
            page["state"]="partial";page["qualified_new"]=qualified;
        }catch(const Database::Error&){throw;}
        catch(const std::exception& error){
            cancel.Checkpoint();
            page["state"]="rejected";
            std::cerr<<"Bulk vendor page rejected: "<<record.at("scope")<<" ("<<error.what()<<")\n";
            halt=expansion;
        }
        report["pages"].push_back(std::move(page));
        if(halt)break;
    }
    if(expansion){
        report["unique_global_keys"]=globalKeys.size();
        report["page_ceiling"]=resumed?ExpandedPages:ExpansionPages;
        report["request_ceiling"]=resumed?ExpansionRequests+ResumeRequests:ExpansionRequests;
    }
    if(partitions.requests){
        auto combined=globalKeys;
        combined.insert(partitions.keys.begin(),partitions.keys.end());
        report["partition_capture"]=partitions.Metrics();
        report["partition_capture"]["combined_unique_raw_keys"]=combined.size();
        report["partition_capture"]["overlap_with_global"]=globalKeys.size()+partitions.keys.size()-combined.size();
    }
    if(!collectionKeys.empty()){
        auto combined=globalKeys;combined.insert(partitions.keys.begin(),partitions.keys.end());
        combined.insert(collectionKeys.begin(),collectionKeys.end());
        report["collection_unique_raw_keys"]=collectionKeys.size();
        report["combined_unique_raw_keys"]=combined.size();
    }
    // Numeric source candidates are not active joins until independently
    // corroborated against a verified local split-owner ArenaNet catalogue.
    std::map<std::string,std::set<uint32_t>> pageIds;
    for(const auto& entry:accepted){
        const auto& i=entry.second.row.object;
        if(i.id)pageIds[i.page].insert(*i.id);
        pageIds[i.page].insert(i.candidates.begin(),i.candidates.end());
    }
    std::set<std::pair<std::string,uint32_t>> confirmed;
    std::string catalogDigest;
    if(!catalog.empty()&&!accepted.empty()){
        try{
            RequireSeed(RegularSeedFile(catalog,MaxSeedDatabaseBytes),"Unavailable bulk identity catalogue");
            const auto bytes=fs::file_size(catalog);
            const auto digest=DigestFile(catalog,bytes,MaxSeedDatabaseBytes,cancel);
            VerifyStandaloneCandidate(catalog,cancel);
            {
                Database::Connection anet(catalog.u8string(),Database::Connection::OpenMode::ReadOnly);
                anet.BoundUntrustedRead(std::chrono::seconds(90),cancel.cancelled,cancel.context);
                Database::Transaction read(anet,Database::Transaction::Mode::Read);
                auto lookup=anet.Prepare("SELECT name FROM reference_items WHERE id=? AND complete=1");
                for(const auto& [page,ids]:pageIds){
                    cancel.Checkpoint();
                    if(ids.size()!=1)continue;
                    const auto id=*ids.begin();
                    lookup.Bind(1,id);
                    if(lookup.Step()&&lookup.Text(0)==page)confirmed.emplace(page,id);
                    lookup.Reset();
                }
                read.Commit();
            }
            RequireStandaloneSeedFile(catalog);
            RequireSeed(DigestFile(catalog,bytes,MaxSeedDatabaseBytes,cancel)==digest,"Bulk identity catalogue changed");
            catalogDigest=digest;
        }catch(const std::exception& error){
            cancel.Checkpoint();confirmed.clear();
            std::cerr<<"Bulk identity catalogue unavailable: "<<error.what()<<"\n";
        }
    }
    std::map<std::string,Observation> observations;
    size_t typed=0,missing=0,ambiguous=0,unresolved=0,components=0;
    for(auto& entry:accepted){
        auto& row=entry.second.row;
        auto& i=row.object;
        if(i.id&&!confirmed.count({i.page,*i.id})){
            i.candidates={*i.id};i.candidateAt=i.observed;i.candidateSource=i.associationSource;
            i.id.reset();i.association=Association::Unresolved;i.associationSource.clear();
        }
        if(i.id)++typed;
        else if(pageIds[i.page].size()>1)++ambiguous;
        else if(i.candidates.empty())++missing;
        else ++unresolved;
        components+=row.costs.size();
        auto& observation=observations[i.page];
        observation.scope={D::Vendors,R::SoldItem,i.page,0};
        observation.qualification=Qualification::Partial; // never authoritative coverage
        observation.relationships.push_back(std::move(row));
    }
    size_t merged=0,mergeConflicts=0;
    for(auto& entry:observations){
        cancel.Checkpoint();
        auto& observation=entry.second;
        int64_t stamp=0;
        for(const auto& row:observation.relationships)stamp=std::max(stamp,row.observed);
        const auto result=Merge(db,observation,stamp,Origin::Seed);
        merged+=result.merged+result.retained;mergeConflicts+=result.conflicts;
    }
    report["state"]=merged?"partial":"unavailable";
    report["observed"]=merged;report["raw_rows"]=rawRows;report["unique_qualified"]=accepted.size();
    report["rejected_rows"]=rejected;report["repeated_rows"]=repeated;
    report["conflicting_keys"]=conflicts.size();report["merge_conflicts"]=mergeConflicts;
    report["traversal_overlap"]=overlap;report["progressing_continuation"]=traversal;
    report["repeat_observed"]=repeatObserved;report["repeat_stable"]=stable;
    report["typed_sold_items"]=typed;report["missing_sold_ids"]=missing;
    report["ambiguous_sold_ids"]=ambiguous;report["uncorroborated_sold_ids"]=unresolved;
    report["cost_components"]=components;report["catalog_sha256"]=catalogDigest;
    return report;
}

struct Acquisition {
    Json evidence=Json::object();
    std::array<uint64_t,std::size(Smw)> next{};
    std::array<unsigned,std::size(Smw)> pages{};
    std::array<std::set<std::string>,std::size(Smw)> seen;
    std::array<bool,std::size(Smw)> exhausted{};
    bool referenceBatch=false;
    size_t Page(Database::Connection& db,size_t index,uint64_t offset,const std::string& body,int64_t stamp){
        const auto& s=Smw[index];
        RequireSeed(!exhausted[index]&&pages[index]<MaxPages&&next[index]==offset,"Out-of-scope Wiki pagination");
        ++pages[index];
        const auto root=Untrusted::Parse(body,Untrusted::Wiki);
        auto observation=WikiReference::ParseSmw(body,{s.dataset,s.role,s.title,offset},stamp);
        const auto& query=root.value("query",Json::object());
        const auto result=query.value("results",Json::object());
        if(result.size()>PageLimit)throw std::runtime_error("Wiki SMW page limit exceeded");
        next[index]=observation.continuation.value_or(0);
        std::set<std::string> duplicates;
        for(const auto& item:result.items())if(!seen[index].insert(item.key()).second)duplicates.insert(item.key());
        if(!duplicates.empty()||(root.contains("query-continue-offset")&&!observation.continuation))next[index]=0;
        exhausted[index]=!next[index]||pages[index]==MaxPages;
        observation.relationships.erase(std::remove_if(observation.relationships.begin(),observation.relationships.end(),
            [&](const auto& f){return duplicates.count(f.sourceKey)!=0;}),observation.relationships.end());
        size_t unresolvedEndpoints=0,unresolvedCosts=0;
        for(auto& relation:observation.relationships){
            using Field=WikiReference::Field;
            relation.facts.erase(std::remove_if(relation.facts.begin(),relation.facts.end(),
                [](const auto& f){return f.field==Field::Notes;}),relation.facts.end());
            unresolvedEndpoints+=!relation.subject.id;
            unresolvedEndpoints+=!relation.object.id;
            unresolvedCosts+=static_cast<size_t>(std::count_if(relation.costs.begin(),relation.costs.end(),
                [](const auto& cost){return !cost.mapped;}));
        }
        auto& summary=evidence[s.key];
        if(summary.is_null())summary={{"state","unavailable"},{"observed",0},{"pages",Json::array()}};
        summary["pages"].push_back({{"offset",offset},{"continuation",observation.continuation.value_or(0)},
            {"rows",result.size()},{"qualified",observation.relationships.size()},{"bytes",body.size()},
            {"rejected",observation.rejected},{"repeated_rows",duplicates.size()},{"scope_stopped",exhausted[index]},
            {"unresolved_endpoints",unresolvedEndpoints},{"unresolved_cost_types",unresolvedCosts}});
        if(observation.relationships.empty())return 0;
        const auto merged=WikiReference::Merge(db,observation,stamp,WikiReference::Origin::Seed);
        summary["state"]="partial";
        summary["observed"]=summary.at("observed").get<size_t>()+observation.relationships.size();
        summary["conflicts"]=summary.value("conflicts",size_t(0))+merged.conflicts;
        return observation.relationships.size();
    }

    void Revisions(Database::Connection& db,const std::string& body,int64_t stamp){
        RequireSeed(!referenceBatch,"Repeated Wiki reference revision batch");
        referenceBatch=true;
        const auto root=Untrusted::Parse(body,Untrusted::Wiki);
        RequireSeed(root.is_object()&&!root.contains("warnings")&&!root.contains("error")&&!root.contains("continue"),
            "Unqualified Wiki revision response");
        const auto& list=root.at("query").at("pages");
        RequireSeed(list.is_array()&&list.size()<=8,"Invalid Wiki revision batch size");
        // Independently parse the one exact class page in the existing
        // revision batch; malformed neighbors do not block other facts.
        const auto resources=WikiReference::ParseWalletResources(body,stamp);
        if(!resources.empty()){
            Database::Transaction write(db);
            const auto accepted=WikiReference::MergeWalletResources(db,resources,stamp);
            write.Commit();
            evidence["wallet_classes"]={{"state","partial"},{"observed",accepted},
                {"revision",resources.front().revision},{"observed_at",stamp}};
        }
        std::map<std::string,Json> pagesByTitle;
        std::set<std::string> ambiguous;
        for(const auto& page:list){
            if(!page.is_object()||!page.contains("title")||!page.at("title").is_string())continue;
            const auto title=page.at("title").get<std::string>();
            if(!pagesByTitle.emplace(title,page).second)ambiguous.insert(title);
        }
        for(const auto& [title,page]:pagesByTitle){
            try{
                if(ambiguous.count(title)||page.contains("missing")||page.contains("invalid"))continue;
                const auto& revisions=page.at("revisions");
                RequireSeed(revisions.is_array()&&revisions.size()==1,"Invalid Wiki revision count");
                const auto& revision=revisions.at(0);
                const auto rev=WikiConsumers::Positive(revision.at("revid"));
                const auto id=WikiConsumers::Positive(page.at("pageid"));
                const auto& text=revision.at("slots").at("main").at("content");
                RequireSeed(rev>0&&id>0&&text.is_string(),"Invalid Wiki revision identity");
                if(title==IndexTitle){
                    RequireSeed(page.at("ns")==10&&!text.get_ref<const std::string&>().empty(),"Invalid index template");
                    evidence["day_of_year_index"]={{"state","observed_unqualified"},{"observed",0},{"page_id",id},{"revision",rev}};
                    continue;
                }
                const auto assembled=Json{{"parse",{{"title",title},{"pageid",id},{"revid",rev},{"wikitext",{{"*",text}}}}}}.dump();
                if(title==EventTitle&&id==EventPage&&page.at("ns")==274){
                    const auto events=WikiEvents::InterpretResponse(assembled,true);
                    if(events.discovered.empty())continue;
                    Database::Transaction write(db);
                    WikiEvents::StoreDiscovery(db,events,stamp);
                    const auto snapshot=WikiEvents::CompleteSnapshot(events,stamp);
                    if(snapshot.verified)WikiEvents::StoreSnapshot(db,snapshot,stamp);
                    write.Commit();
                    evidence["events"]={{"state",snapshot.verified?"complete":"partial"},{"observed",events.discovered.size()},
                        {"classified",events.phases.size()},{"revision",rev},{"observed_at",stamp}};
                    continue;
                }
                for(const auto& spec:WikiConsumers::Sources){
                    if(title!=spec.title)continue;
                    if(page.at("ns")!=(spec.dataset==D::VaultReference?0:10))break;
                    const auto parsed=WikiConsumers::ReadPage(assembled,spec);
                    size_t accepted=0;
                    bool complete=false;
                    Database::Transaction write(db);
                    if(spec.dataset==D::VaultReference){
                        auto facts=WikiConsumers::Vault(parsed,stamp);
                        VaultObjectiveFacts::Merge(db,facts,WikiAcquisition::Qualification::Partial,stamp);
                        accepted=static_cast<size_t>(db.Scalar("SELECT count(*) FROM wiki_vault_fact"));
                    }else{
                        auto facts=WikiConsumers::Rotation(parsed,spec.dataset,stamp);
                        accepted=WikiConsumers::MergeFacts(db,facts,stamp);
                        complete=spec.dataset==D::FractalScales&&facts.size()==100&&
                            WikiConsumers::ReadFacts(db,spec.dataset,stamp).size()==100;
                        if(complete)WikiConsumers::Mark(db,spec.dataset,{stamp,0});
                    }
                    write.Commit();
                    evidence[WikiConsumers::Key(spec.dataset)]={{"state",complete?"complete":accepted?"partial":"unavailable"},
                        {"observed",accepted},{"revision",rev},{"observed_at",stamp}};
                    break;
                }
            }catch(const Database::Error&){throw;}
            catch(const std::exception& error){
                std::cerr<<"Wiki reference page rejected: "<<title<<" ("<<error.what()<<")\n";
            }
        }
    }

    // Shared offline/pilot local qualification; neither path needs an
    // operator-authored list of individual wallet offers.
    void QualifyLocal(Database::Connection& db,const fs::path& catalog,const SeedCancellation& cancel,
            const std::set<std::string>& reserved={},const std::optional<ReviewedCostBatch>& reviewed={}){
        constexpr size_t offerLimit=16384,offerPage=256,componentLimit=8192;
        size_t offers=0,examined=0,skipped=0,mapped=0,batches=0,pages=0,identities=0;
        bool more=false,componentBound=false,offerBound=false;
        const auto totalOffers=static_cast<size_t>(db.Scalar("SELECT count(*) FROM wiki_relationship WHERE kind=0"));
        const auto totalComponents=static_cast<size_t>(db.Scalar("SELECT count(*) FROM wiki_relationship_cost c JOIN wiki_relationship r ON r.id=c.relationship WHERE r.kind=0"));
        const auto report=[&](const char* state,const std::string& digest){
            evidence["local_cost_context"]={{"state",state},{"observed",mapped},{"catalog_sha256",digest},
                {"legacy_offer_limit",offerLimit},{"offer_page_size",offerPage},{"component_limit",componentLimit},
                {"offers_total",totalOffers},{"offers_examined",offers},{"offers_deferred",totalOffers-offers},
                {"examined",examined},{"skipped",skipped},{"mapped",mapped},{"unresolved",examined-mapped},
                {"deferred",totalComponents-examined-skipped},{"offer_pages",pages},{"component_batches",batches},{"new_exact_endpoints",identities},
                {"truncated_offers",offers<totalOffers},{"offer_bound_encountered",offerBound},
                {"component_bound_encountered",componentBound}};
        };
        if(catalog.empty()){report("unavailable",{});return;}
        try{
            cancel.Checkpoint();
            RequireSeed(RegularSeedFile(catalog,MaxSeedDatabaseBytes),"Unavailable local cost catalogue");
            const auto bytes=fs::file_size(catalog);
            const auto digest=DigestFile(catalog,bytes,MaxSeedDatabaseBytes,cancel);
            if(reviewed)RequireSeed(digest==reviewed->digest,"Reviewed identity catalogue changed");
            else VerifyStandaloneCandidate(catalog,cancel);
            {
                Database::Connection anet(catalog.u8string(),Database::Connection::OpenMode::ReadOnly);
                anet.BoundUntrustedRead(std::chrono::seconds(90),cancel.cancelled,cancel.context);
                Database::Transaction tx(anet,Database::Transaction::Mode::Read);
                identities=WikiReference::ReconcileCataloguePages(db,anet,"qualified-catalogue-page:"+digest,[&]{cancel.Checkpoint();});
                tx.Commit();
            }
            int64_t after=0;
            // Host staging is isolated. Walk stable keyset pages and resume
            // within a page after each component cap; unresolved prefixes
            // never prevent subsequent offers from being examined.
            do{
                cancel.Checkpoint();
                const auto rows=WikiReference::VendorQualificationPage(db,after,offerPage,more);
                if(rows.empty())break;
                ++pages;offers+=rows.size();offerBound|=offers>offerLimit;
                WikiReference::LocalCostScan scan;
                do{
                    cancel.Checkpoint();
                    auto candidates=WikiReference::GatherLocalCostCandidates(db,rows,componentLimit,reserved,&scan);
                    ++batches;componentBound|=scan.deferred>0;
                    std::vector<WikiReference::LocalCostCandidate> proofs;
                    if(!candidates.empty()){
                        Database::Connection anet(catalog.u8string(),Database::Connection::OpenMode::ReadOnly);
                        anet.BoundUntrustedRead(std::chrono::seconds(90),cancel.cancelled,cancel.context);
                        Database::Transaction tx(anet,Database::Transaction::Mode::Read);
                        proofs=WikiReference::CorroborateLocalCosts(anet,std::move(candidates));
                        tx.Commit();
                    }
                    cancel.Checkpoint();
                    if(!proofs.empty())mapped+=WikiReference::PersistLocalCosts(db,proofs);
                    examined+=scan.examined;skipped+=scan.skipped;
                }while(scan.deferred);
                after=rows.back().rowId;
            }while(more);
            RequireStandaloneSeedFile(catalog);
            RequireSeed(DigestFile(catalog,bytes,MaxSeedDatabaseBytes,cancel)==digest,"Local cost catalogue changed");
            report(mapped||identities?"partial":"unavailable",digest);
        }catch(const Database::Error&){throw;}
        catch(const std::exception& error){
            cancel.Checkpoint();
            // Do not publish staged mappings if the catalogue changed or
            // qualification failed after any writes. Existing baseline stays.
            if(mapped||identities)throw;
            report("unavailable",{});
            std::cerr<<"Local Wiki cost corroboration unavailable: "<<error.what()<<"\n";
        }
    }
    void Replay(Database::Connection& db,const Json& records,const SeedCancellation& cancel,const fs::path& catalog){
        RequireSeed(records.is_array(),"Invalid Wiki replay observations");
        const bool partitioned=std::any_of(records.begin(),records.end(),[](const auto& record){
            return record.is_object()&&record.value("scope",std::string{})=="vendor-partition-page";
        });
        const bool collection=std::any_of(records.begin(),records.end(),[](const auto& record){
            return record.is_object()&&IsCollectionRecord(record);
        });
        const bool expansion=collection||partitioned||std::any_of(records.begin(),records.end(),[](const auto& record){
            return record.is_object()&&record.value("scope",std::string{})=="vendor-expansion-page";
        });
        if(expansion){
            const bool resumed=std::any_of(records.begin(),records.end(),[](const auto& record){
                return record.is_object()&&record.value("scope",std::string{})=="vendor-expansion-boundary";
            });
            RequireSeed(records.size()<=(collection?ExpansionRequests+3+PartitionCaptureRequests+CollectionJournalRecords:
                partitioned?ExpansionRequests+3+PartitionCaptureRequests:
                resumed?ExpandedPages+3:ExpansionRequests+1),"Invalid expanded vendor observation count");
            std::optional<CollectionTraversal> collectionState;
            if(collection)collectionState.emplace(records);
            std::vector<const Json*> collectionRecords;
            const Json* collectionRevisions=nullptr;
            bool collectionStarted=false;
            BulkRecords bulk;
            size_t pages=0,partitionPages=0;
            bool repeated=false,boundary=false;
            const Json* revisions=nullptr;
            for(const auto& record:records){
                cancel.Checkpoint();
                const auto stamp=WikiConsumers::Positive(record.at("observed_at"));
                RequireSeed(stamp>0&&stamp<=WikiSeed::Now()+300,"Invalid Wiki observation timestamp");
                const auto key=record.at("scope").get<std::string>();
                if(IsCollectionRecord(record)){
                    RequireSeed(bool(collectionState),"Missing collection traversal");
                    collectionStarted=true;
                    collectionState->Admit(record);
                    collectionRecords.push_back(&record);
                    if((key=="wiki-collection-page"||key=="wiki-collection-vendor-gap-repair")&&record.at("boundary")==false){
                        if(record.at("dataset")=="vendor")bulk.emplace_back(7,&record);
                        else if(record.at("dataset")=="revisions"){
                            RequireSeed(!collectionRevisions,"Repeated collection revision batch");collectionRevisions=&record;
                        }
                    }
                    continue;
                }
                RequireSeed(!collectionStarted,"Historical records after collection journal");
                if(key=="revisions"){
                    RequireSeed(!revisions,"Repeated expanded vendor reference batch");
                    revisions=&record;
                }else if(key=="vendor-expansion-page"){
                    RequireSeed(!partitionPages&&!repeated&&pages<ExpansionPages,"Expanded vendor page ceiling or order");
                    bulk.emplace_back(pages++?1:0,&record);
                }else if(key=="vendor-expansion-boundary"){
                    RequireSeed(!partitionPages&&resumed&&!boundary&&!repeated&&pages==ExpansionPages,"Invalid resumed vendor boundary");
                    boundary=true;bulk.emplace_back(5,&record);
                }else if(key=="vendor-expansion-resumed-page"){
                    RequireSeed(!partitionPages&&boundary&&!repeated&&pages<(partitioned?ExpansionPages+1:ExpandedPages),
                        "Invalid resumed vendor page order or ceiling");
                    ++pages;bulk.emplace_back(1,&record);
                }else if(key=="vendor-expansion-repeat"){
                    RequireSeed(!partitionPages&&pages&&!repeated,"Invalid expanded vendor repeat");
                    repeated=true;bulk.emplace_back(2,&record);
                }else if(key=="vendor-partition-page"){
                    RequireSeed((!pages||repeated)&&++partitionPages<=PartitionCaptureRequests,
                        "Invalid partitioned vendor order or ceiling");
                    bulk.emplace_back(6,&record);
                }else throw std::runtime_error("Unexpected scope in expanded vendor replay");
            }
            RequireSeed(pages>0||partitionPages>0||collection,"Missing expanded vendor pages");
            if(revisions&&!revisions->at("response").is_null()){
                const auto body=revisions->at("response").dump();
                RequireSeed(body.size()<=2*1024*1024,"Wiki replay page too large");
                try{Revisions(db,body,WikiConsumers::Positive(revisions->at("observed_at")));}
                catch(const Database::Error&){throw;}
                catch(const std::exception& error){std::cerr<<"Wiki revision batch rejected: "<<error.what()<<"\n";}
            }
            if(collectionRevisions){
                referenceBatch=false;
                try{Revisions(db,collectionRevisions->at("response").get_ref<const std::string&>(),
                    WikiConsumers::Positive(collectionRevisions->at("observed_at")));}
                catch(const Database::Error&){throw;}
                catch(const std::exception& error){std::cerr<<"Collection revision batch rejected: "<<error.what()<<"\n";}
            }
            if(!bulk.empty())evidence["vendor_bulk"]=ReplayBulkVendors(db,bulk,catalog,cancel,true,resumed);
            if(collectionState){
                evidence["collection_capture"]=collectionState->Metrics();
                evidence["container_bulk"]=ReplayCollectionRelations(db,collectionRecords,"container",catalog,cancel);
                evidence["collection_bulk"]=ReplayCollectionRelations(db,collectionRecords,"collection",catalog,cancel);
            }
            QualifyLocal(db,catalog,cancel);
            return;
        }
        RequireSeed(records.size()<=7+(catalog.empty()?0u:1u),"Invalid Wiki replay observation count");
        std::array<const Json*,5> bulk{};
        bool normalRelationship=false;
        const Json* identityResponse=nullptr;
        int64_t identityStamp=0;
        bool repeatedIdentity=false;
        size_t sourceRecords=0;
        for(const auto& record:records){
            cancel.Checkpoint();
            const auto stamp=WikiConsumers::Positive(record.at("observed_at"));
            RequireSeed(stamp>0&&stamp<=WikiSeed::Now()+300,"Invalid Wiki observation timestamp");
            const auto key=record.at("scope").get<std::string>();
            const auto& response=record.at("response");
            if(key=="cost-identities"){
                if(identityResponse)repeatedIdentity=true;
                else {identityResponse=&response;identityStamp=stamp;}
                continue;
            }
            RequireSeed(++sourceRecords<=7,"Invalid Wiki source observation count");
            if(const auto index=BulkVendorIndex(key)){
                RequireSeed(!bulk[*index],"Repeated bulk pilot scope");
                bulk[*index]=&record;continue;
            }
            const auto scope=std::find_if(std::begin(Smw),std::end(Smw),[&](const auto& x){return key==x.key;});
            RequireSeed(key=="revisions"||(scope!=std::end(Smw)&&record.at("offset").is_number_unsigned()),
                "Unknown Wiki replay scope or offset");
            if(response.is_null())continue;
            const auto body=response.dump();
            RequireSeed(body.size()<=2*1024*1024,"Wiki replay page too large");
            if(key=="revisions"){
                try{Revisions(db,body,stamp);}
                catch(const Database::Error&){throw;}
                catch(const std::exception& error){std::cerr<<"Wiki revision batch rejected: "<<error.what()<<"\n";}
                continue;
            }
            normalRelationship=true;
            const auto index=static_cast<size_t>(scope-std::begin(Smw));
            const auto offset=record.at("offset").get<uint64_t>();
            RequireSeed(!exhausted[index]&&pages[index]<MaxPages&&next[index]==offset,"Out-of-scope Wiki replay pagination");
            try{Page(db,index,offset,body,stamp);}
            catch(const Database::Error&){throw;}
            catch(const std::exception& error){
                exhausted[index]=true;
                std::cerr<<"Wiki replay scope rejected: "<<key<<" ("<<error.what()<<")\n";
            }
        }
        if(std::any_of(bulk.begin(),bulk.end(),[](const auto* record){return record!=nullptr;})){
            RequireSeed(!normalRelationship,"Bulk pilot must be replayed separately from targeted SMW scopes");
            BulkRecords ordered;
            for(size_t index=0;index<bulk.size();++index)
                if(bulk[index])ordered.emplace_back(index,bulk[index]);
            evidence["vendor_bulk"]=ReplayBulkVendors(db,ordered,catalog,cancel);
        }
        std::optional<ReviewedCostBatch> reviewed;
        if(identityResponse){
            try{
                RequireSeed(!repeatedIdentity&&!identityResponse->is_null(),"Unavailable reviewed cost evidence");
                reviewed=ReadReviewedCosts(*identityResponse,catalog,cancel);
            }catch(const std::exception& error){
                cancel.Checkpoint();
                evidence["cost_identities"]={{"state","unavailable"},{"observed",0}};
                std::cerr<<"Reviewed Wiki cost evidence unavailable: "<<error.what()<<"\n";
            }
            if(reviewed)evidence["cost_identities"]=ApplyReviewedCosts(db,*reviewed,identityStamp,cancel);
        }
        // Explicit reviewed observations (including contradictions) take
        // precedence over automatic corroboration of the same exact token.
        std::set<std::string> reserved;
        if(identityResponse){
            if(repeatedIdentity||!identityResponse->is_object()||!identityResponse->contains("identities")||
                !identityResponse->at("identities").is_array())return;
            for(const auto& row:identityResponse->at("identities"))
                if(row.is_object()&&row.contains("reference")&&row.at("reference").is_string())
                    reserved.insert(row.at("reference").get<std::string>());
        }
        QualifyLocal(db,catalog,cancel,reserved,reviewed);
    }
};
Json ReadCollectionPrior(const fs::path& prior,bool cycle=false){
    const auto bytes=ReadCollectionFile(prior,ReplayBytes);
    // Recurring collection begins from an empty observation stream. The
    // verified published DB is reconciled separately; never reuse historical
    // offsets or observations as fresh acquisition evidence.
    if(cycle){
        RequireSeed(bytes=="[]","Fresh Wiki cycle requires an empty prior");
        return Json::array();
    }
    RequireSeed(Digest(bytes)==CollectionPriorDigest,"Expected independently verified #61 capture");
    auto records=Untrusted::Parse(bytes,{ReplayBytes,3500000,Untrusted::Wiki.stringBytes,50});
    RequireSeed(records.is_array()&&records.size()==142,"Invalid retained #61 record count");
    return records;
}
void RestoreCollection(CollectionTraversal& traversal,const CollectionJournal& journal,Json& records,Json& lastStop,
        const SeedCancellation& cancel){
    for(const auto& record:journal.Records()){
        cancel.Checkpoint();
        if(record.at("scope")=="wiki-collection-stop"||record.at("scope")=="wiki-collection-auth-blocked"||
                record.at("scope")=="wiki-collection-auth-retry"){
            const bool auth=record.at("scope")=="wiki-collection-auth-blocked";
            const bool authRetry=record.at("scope")=="wiki-collection-auth-retry";
            const auto observed=WikiConsumers::Positive(record.at("observed_at"));
            RequireSeed(observed>0&&observed<=WikiSeed::Now()+300&&record.at("not_before").is_number_integer()&&
                record.at("not_before").get<int64_t>()>=observed&&
                (auth?(record.at("reason")=="authentication_failure"&&record.at("retryable")==false):
                    authRetry?(record.at("reason")=="authentication_transient"&&record.at("retryable")==true&&
                        record.at("http_status").is_number_integer()&&record.at("http_status")!=401&&
                        record.at("http_status")!=403):record.at("reason")=="transport_or_http"),
                "Invalid collection stop record");
            const auto fields=traversal.Next().Fields();
            for(const auto& field:fields.items())
                RequireSeed(record.at(field.key())==field.value(),"Suspension cursor mismatch");
            lastStop=record;continue;
        }
        if(record.at("scope")=="wiki-collection-deferral"||record.at("scope")=="wiki-collection-park"){
            RequireSeed(!lastStop.is_null(),"Deferral missing preceding stop record");
            auto stop=record;stop["scope"]="wiki-collection-stop";stop.erase("deferred_at");
            RequireSeed(stop==lastStop,"Deferral does not match preceding stop");
        }
        traversal.Admit(record);
        lastStop=Json();
        records.push_back(record);
    }
}
void AssembleCollection(const fs::path& prior,const fs::path& path,const fs::path& output,const SeedCancellation& cancel,bool cycle=false){
    auto records=ReadCollectionPrior(prior,cycle);
    CollectionTraversal traversal(records);
    CollectionJournal journal(path,cycle?Digest("[]"):CollectionPriorDigest,false,cancel);
    Json lastStop;
    RestoreCollection(traversal,journal,records,lastStop,cancel);
    StageSeedOutputIfChanged(output,[&](const auto& stage){
        const auto bytes=records.dump();
        RequireSeed(bytes.size()<=CollectionReplayBytes,"Wiki collection replay resource limit");
        WriteCollectionFile(stage/"observations.json",bytes);
        WriteCollectionFile(stage/"observations.json.sha256",Digest(bytes)+"  observations.json\n");
        auto report=traversal.Metrics();report["last_stop"]=lastStop;
        if(cycle)report["journal_capacity_exhausted"]=!traversal.Done()&&!journal.CanAppend(CollectionRecordBytes);
        WriteCollectionFile(stage/"capture.json",report.dump(2));
        std::cout<<report.dump()<<"\n";
        return true;
    },cancel);
}
#ifdef AE_SEED_LIVE_HTTP
int CaptureCollection(const fs::path& prior,const fs::path& path,bool resume,const SeedCancellation& cancel,bool repair=false,bool vendorRepair=false,bool cycle=false){
    auto records=ReadCollectionPrior(prior,cycle);
    CollectionTraversal traversal(records);
    RequireSeed(resume||(!fs::exists(path)&&!fs::is_symlink(path)),
        "Existing Wiki collection journal requires explicit resumption");
    CollectionJournal journal(path,cycle?Digest("[]"):CollectionPriorDigest,!resume,cancel);
    Json lastStop;
    RestoreCollection(traversal,journal,records,lastStop,cancel);
    CollectionRemoteCheckpoint remote(journal.Records().size(),traversal.accepted,cancel);
    const auto checkpoint=[&](bool force=false){remote.Save(journal.Records().size(),traversal.accepted,force);};
    const auto capacityBlocked=[&](){
        checkpoint(true);
        std::cerr<<"Wiki acquisition journal capacity exhausted; operator must resolve the journal resource bound before resumption\n";
        return 5;
    };
    if(cycle&&!traversal.Done()&&!journal.CanAppend(CollectionRecordBytes))return capacityBlocked();
    // A later invocation is an explicit operator resumption, not an automatic
    // retry. No resumption before a server-provided deadline.
    if(!lastStop.is_null()){
        RequireSeed(resume,"Suspended Wiki collection requires explicit authorized resumption");
        if(cycle){
            if(!lastStop.value("retryable",false)||lastStop.value("explicit_denial",false)||
                lastStop.value("hard_failure",false)||lastStop.at("http_status")==401)return 5;
            if(!WikiNextDayDue(lastStop.at("observed_at").get<int64_t>(),
                lastStop.at("not_before").get<int64_t>(),WikiSeed::Now()))return 3;
        }else RequireSeed(WikiSeed::Now()>=lastStop.at("not_before").get<int64_t>(),"Server cooldown has not expired");
    }
    if(!traversal.casePolicy&&(!resume||repair||cycle)){
        RequireSeed(lastStop.is_null(),"Resolve pending stop before case repair");
        Json policy={{"scope","wiki-collection-case-policy"},{"case_policy",2},
            {"mode",repair?"repair":"fresh"},{"observed_at",WikiSeed::Now()}};
        if(!repair)policy["exclude_leading_space"]=true;
        if(cycle)policy["production_cycle"]=true;
        traversal.Admit(policy);
        journal.Append(std::move(policy),cancel);
        std::cerr<<"Wiki literal case policy: "<<traversal.repairGroups<<" initial missing-case groups\n";
        checkpoint(true);
    }
    if(vendorRepair){
        RequireSeed(lastStop.is_null(),"Resolve pending stop before vendor gap repair");
        auto record=traversal.VendorGapRepairRecord();
        traversal.Admit(record);
        journal.Append(std::move(record),cancel);
        checkpoint(true);
    }
    if(traversal.Done())return 0;
    // Preserve the historical failure count for the exact pending query.
    // Old journals used three failures; the next authorized continuation
    // applies the new five-failure policy without discarding those attempts.
    const bool priorAccepted=traversal.accepted>0||traversal.boundaries>0;
    unsigned priorFailures=0;
    const auto waitUntil=[&](int64_t deadline){
        while(WikiSeed::Now()<deadline){
            cancel.Checkpoint();std::this_thread::sleep_for(std::chrono::milliseconds(250));
        }
    };
    const auto deferStop=[&](const Json& stop){
        RequireSeed(traversal.CanDefer(stop),"Scope cannot be deferred");
        const bool park=traversal.MustPark(stop);
        const auto deadline=std::max(stop.at("observed_at").get<int64_t>()+60,
            stop.at("not_before").get<int64_t>());
        waitUntil(deadline);
        Json record=stop;record["scope"]=park?"wiki-collection-park":"wiki-collection-deferral";
        record["deferred_at"]=WikiSeed::Now();
        traversal.Admit(record);
        journal.Append(std::move(record),cancel);
        checkpoint(true);
        std::cerr<<"Wiki collection "<<(park?"parked incomplete ":"temporarily deferred ")
            <<stop.at("prefixes").dump()<<" offset "<<stop.at("offset");
        if(!park)std::cerr<<"; revisit after "<<CollectionTraversal::RevisitAfter<<" validated independent vendor pages";
        std::cerr<<"\n";
    };
    if(resume&&!cycle&&!lastStop.is_null()){
        RequireSeed(!lastStop.value("explicit_denial",false)&&!lastStop.value("hard_failure",false)&&
            lastStop.at("http_status")!=401,"Explicit Wiki access denial or unsafe response requires resolution before resumption");
        const auto failures=lastStop.value("consecutive_failures",lastStop.at("http_status")==403?1u:0u);
        RequireSeed(failures<=WikiFailureLimit,"Invalid recorded retry count");
        if(failures==WikiFailureLimit){
            RequireSeed(traversal.CanDefer(lastStop),"Retry sequence exhausted; collection remains suspended");
            RequireSeed(journal.CanAppend(CollectionRecordBytes),"No room for deferral checkpoint");
            deferStop(lastStop);
        }else if(lastStop.at("http_status")==403&&!lastStop.value("retry_header_present",false)){
            constexpr int64_t cooldowns[]={0,30,60,60,120};
            waitUntil(lastStop.at("observed_at").get<int64_t>()+cooldowns[failures]);
            priorFailures=failures;
        }
    }
    if(cycle&&!traversal.Done()&&!journal.CanAppend(CollectionRecordBytes))return capacityBlocked();
    if(cycle&&!traversal.HasNext()&&!traversal.Done()){
        int64_t last=0;
        for(const auto& entry:traversal.deferralHistory)last=std::max(last,entry.at("deferred_at").get<int64_t>());
        const auto now=WikiSeed::Now();
        if(!WikiNextDayDue(last,last,now))return 3;
        Json record={{"scope","wiki-collection-next-day"},{"observed_at",now}};
        traversal.Admit(record);
        journal.Append(std::move(record),cancel);
        checkpoint(true);
    }
    if(cycle&&!traversal.Done()&&!journal.CanAppend(CollectionRecordBytes))return capacityBlocked();
    if(!traversal.HasNext())return traversal.Done()?0:3;
    PilotHttp http(cancel,CollectionRequestBudget,true);
    http.SetCheckpoint([&](unsigned failure){checkpoint(failure==2);});
    try{http.AuthenticateFromEnvironment(true);}
    catch(const WikiAuthenticationSuspended& failure){
        cancel.Checkpoint();
        if(!cycle)throw;
        auto stop=traversal.Next().Fields();
        const auto now=WikiSeed::Now();
        const auto max=static_cast<uint64_t>(std::numeric_limits<int64_t>::max()-now);
        stop["scope"]="wiki-collection-auth-retry";
        stop["observed_at"]=now;
        stop["not_before"]=now+static_cast<int64_t>(std::min(failure.retryAfter,max));
        stop["http_status"]=failure.status;
        stop["reason"]="authentication_transient";stop["retryable"]=true;
        journal.Append(std::move(stop),cancel);
        checkpoint(true);
        if(!journal.CanAppend(CollectionRecordBytes))return capacityBlocked();
        std::cerr<<"Wiki cycle authentication temporarily unavailable; resume next UTC day after server cooldown\n";
        return 3;
    }
    catch(const std::exception&){
        cancel.Checkpoint();
        if(cycle){
            auto stop=traversal.Next().Fields();
            stop["scope"]="wiki-collection-auth-blocked";
            stop["observed_at"]=stop["not_before"]=WikiSeed::Now();
            stop["reason"]="authentication_failure";stop["retryable"]=false;
            journal.Append(std::move(stop),cancel);
            checkpoint(true);
            std::cerr<<"Wiki cycle authentication requires operator review\n";
            return 5;
        }
        throw;
    }
    http.RestoreAcceptedHistory(priorAccepted,priorFailures);
    while(traversal.HasNext()&&http.BudgetRemaining()){
        cancel.Checkpoint();
        // Keep room for any bounded individual record before issuing a request.
        if(!journal.CanAppend(CollectionRecordBytes)){if(cycle)return capacityBlocked();break;}
        const auto task=traversal.Next();
        auto response=http(task.WireQuery());
        if(response.sessionLimit)break;
        if(response.stop||response.status!=200){
            const auto delay=response.retryAfter.value_or(0);
            const auto now=WikiSeed::Now();
            const auto max=static_cast<uint64_t>(std::numeric_limits<int64_t>::max()-now);
            Json stop=task.Fields();
            stop["scope"]="wiki-collection-stop";stop["observed_at"]=now;
            stop["http_status"]=response.status;stop["not_before"]=now+static_cast<int64_t>(std::min(delay,max));
            stop["retry_after"]=delay;stop["reason"]="transport_or_http";
            stop["consecutive_failures"]=response.consecutiveFailures;
            stop["retry_policy"]=2;
            stop["hard_failure"]=response.hardFailure;
            stop["explicit_denial"]=response.denied;
            stop["retry_header_present"]=response.retryHeaderPresent;
            stop["response_bytes"]=response.body.size();
            if(cycle)stop["retryable"]=response.retryable;
            journal.Append(stop,cancel);
            checkpoint(true);
            if(http.BudgetRemaining()&&journal.CanAppend(CollectionRecordBytes)&&traversal.CanDefer(stop)){
                deferStop(stop);
                http.ResumeAfterScopeDeferral();
                continue;
            }
            std::cerr<<"Wiki collection suspended at "<<task.Key()<<" offset "<<task.offset<<"\n";
            if(cycle&&!journal.CanAppend(CollectionRecordBytes))return capacityBlocked();
            return cycle&&!response.retryable?5:3;
        }
        Json record=task.Fields();
        record["scope"]="wiki-collection-page";record["observed_at"]=response.observed;
        record["source_sha256"]=Digest(response.body);record["response"]=std::move(response.body);
        bool accepted=false;
        try{traversal.Admit(record);accepted=true;}
        catch(const std::bad_alloc&){throw;}
        catch(const std::exception& error){
            cancel.Checkpoint();
            std::cerr<<"Wiki collection scope rejected "<<task.Key()<<" offset "<<task.offset<<" ("<<error.what()<<")\n";
            record["scope"]="wiki-collection-gap";record["reason"]="source_contract_rejected";
            traversal.Admit(record);
        }
        journal.Append(std::move(record),cancel);
        checkpoint();
        if(accepted)http.AcceptedPage();
        else http.RejectedScope(); // new query, not a successful response
        if(traversal.HasNext()){
            const auto state=traversal.states.find(traversal.Next().Key());
            if(state!=traversal.states.end()&&state->value("state",std::string{})=="revisit_pending")
                std::cerr<<"Wiki collection revisit scheduled at "<<traversal.Next().Key()<<" offset "<<traversal.Next().offset<<"\n";
        }
        std::cerr<<"Wiki collection checkpoint "<<task.Key()<<" offset "<<task.offset
            <<" accepted "<<accepted<<"; requests "<<http.DataRequests()<<"\n";
    }
    checkpoint(true);
    const auto report=traversal.Metrics();
    std::cout<<report.dump()<<"\n";
    if(cycle&&!traversal.Done()&&!journal.CanAppend(CollectionRecordBytes))return capacityBlocked();
    return traversal.Done()?0:3;
}

// One explicitly approved collection, no retries, no targeted/dependent requests.
// Raw evidence stays host-side and uses the same replay admission contract.
int CaptureVendorExpansion(const fs::path& output,const SeedCancellation& cancel,const fs::path& prefix={}){
    RequireSeed(!fs::exists(output)&&!fs::is_symlink(output),"Expansion evidence destination already exists");
    const bool resume=!prefix.empty();
    Json records=Json::array(),priorRepeat,lastPage,boundaryCheck,failedPage;
    bool resumedPartial=false;
    std::set<std::string> keys;
    uint64_t offset=0;
    std::string reason="page_ceiling";
    bool stopped=false;
    size_t used=0,serialized=2,newPages=0;
    if(resume){
        // Admit exactly the independently verified 5,000-offer capture,
        // including the original raw bodies and observation clocks.
        RequireSeed(RegularSeedFile(prefix,InitialReplayBytes),"Invalid expansion prefix");
        std::string bytes(static_cast<size_t>(fs::file_size(prefix)),'\0');
        std::ifstream in(prefix,std::ios::binary);
        RequireSeed(bool(in.read(bytes.data(),static_cast<std::streamsize>(bytes.size())))&&
            in.peek()==std::char_traits<char>::eof(),"Cannot read original expansion prefix");
        const auto digest=Digest(bytes);
        resumedPartial=digest=="b8bb7a83ed0c03ea075083656cdf6b4517f77b4b81b20b33260282ab908a0c44";
        RequireSeed(resumedPartial||digest=="29cc12c2f6c8438820431027550e44598ad9336594bd47c05a4aaabaee3410c7",
            "Original expansion prefix checksum mismatch");
        auto previous=Untrusted::Parse(bytes,{InitialReplayBytes,3500000,Untrusted::Wiki.stringBytes,50});
        RequireSeed(previous.is_array()&&previous.size()==ExpansionRequests+(resumedPartial?2:0),"Invalid original expansion count");
        Json first;
        for(size_t i=0;i<previous.size();++i){
            cancel.Checkpoint();
            const auto& r=previous.at(i);
            const bool repeat=i==previous.size()-1;
            const bool boundary=resumedPartial&&i==ExpansionPages;
            const bool continued=resumedPartial&&i==ExpansionPages+1;
            const auto at=repeat?uint64_t{0}:boundary?offset-50:offset;
            const auto scope=repeat?"vendor-expansion-repeat":boundary?"vendor-expansion-boundary":
                continued?"vendor-expansion-resumed-page":"vendor-expansion-page";
            RequireSeed(r.at("scope")==scope&&
                r.at("offset")==at&&r.at("request_query")==BulkVendorQuery(repeat?2:boundary?5:i?1:0,at)&&
                WikiConsumers::Positive(r.at("observed_at"))>0&&
                WikiConsumers::Positive(r.at("observed_at"))<=WikiSeed::Now()+300,"Invalid original expansion record");
            const auto& body=r.at("response").get_ref<const std::string&>();
            RequireSeed(body.size()<=PageBytes&&Digest(body)==r.at("source_sha256"),"Original expansion body checksum mismatch");
            auto root=Untrusted::Parse(body,Untrusted::Wiki);
            auto next=BulkContinuation(root,at);
            RequireSeed(next&&*next==at+50,"Original expansion continuation changed");
            if(repeat){
                RequireSeed(SameBulkPage(first,root),"Original expansion repeat changed");
                priorRepeat=r;serialized+=r.dump().size()+1;
            }else if(boundary){
                RequireSeed(SameBulkPage(lastPage,root),"Original resume boundary changed");
                records.push_back(r);serialized+=r.dump().size()+1;
            }else{
                if(i==0)first=root;
                for(const auto& entry:root.at("query").at("results").items())
                    RequireSeed(keys.insert(entry.key()).second,"Original expansion overlapping page");
                lastPage=std::move(root);offset=*next;
                records.push_back(r);serialized+=r.dump().size()+1;
            }
        }
        RequireSeed(offset==(resumedPartial?5050:5000)&&keys.size()==offset,"Original expansion did not reach the approved boundary");
    }
    const auto startingOffset=offset;
    const auto pageBudget=resume?ResumePages-(resumedPartial?1:0):ExpansionPages;
    const auto dataBudget=pageBudget+1;
    PilotHttp http(cancel,static_cast<unsigned>(dataBudget));
    http.AuthenticateFromEnvironment(resumedPartial);
    const auto byteCeiling=resume?ReplayBytes:InitialReplayBytes;
    auto capture=[&](size_t index,uint64_t at)->std::optional<uint64_t>{
        const auto query=BulkVendorQuery(index,at);
        auto response=http("action=ask&format=json&query="+WikiReference::PercentEncode(query));
        ++used;
        std::cerr<<"Wiki expansion request "<<Json{{"offset",at},{"repeat",index==2||index==5},
            {"http_status",response.status},{"bytes",response.body.size()},
            {"milliseconds",response.milliseconds},{"stopped",response.stop}}.dump()<<"\n";
        if(response.stop||response.status!=200){reason="transport_or_http";stopped=true;return {};}
        try{
            const auto root=Untrusted::Parse(response.body,Untrusted::Wiki);
            failedPage={{"requested_offset",at},{"sha256",Digest(response.body)}};
            if(root.is_object()&&root.contains("query")&&root.at("query").is_object()){
                const auto& q=root.at("query");
                if(q.contains("meta")&&q.at("meta").is_object()){
                    for(const auto* key:{"offset","count"})
                        if(q.at("meta").contains(key)&&q.at("meta").at(key).is_number_integer())
                            failedPage[key]=q.at("meta").at(key);
                }
                if(q.contains("results"))failedPage["result_count"]=q.at("results").size();
            }
            if(root.is_object()&&root.contains("query-continue-offset")&&root.at("query-continue-offset").is_number_integer())
                failedPage["continuation"]=root.at("query-continue-offset");
            const auto continuation=BulkContinuation(root,at);
            failedPage=Json();
            const auto& rows=root.at("query").at("results");
            const char* scope=index==5?"vendor-expansion-boundary":index==2?"vendor-expansion-repeat":
                resume?"vendor-expansion-resumed-page":"vendor-expansion-page";
            Json record={{"scope",scope},
                {"offset",at},{"observed_at",response.observed},{"request_query",query},
                {"source_sha256",Digest(response.body)},{"response",std::move(response.body)}};
            const auto recordBytes=record.dump().size()+1;
            if(serialized+recordBytes>byteCeiling){reason="replay_byte_ceiling";stopped=true;return {};}
            if(index==5&&resumedPartial){
                boundaryCheck=std::move(record);
                if(!SameBulkPage(lastPage,root)){reason="resume_boundary_changed";stopped=true;return {};}
                return continuation;
            }
            serialized+=recordBytes;records.push_back(std::move(record));
            if(index==5){
                if(!SameBulkPage(lastPage,root)){reason="resume_boundary_changed";stopped=true;return {};}
                return continuation;
            }
            if(index!=2){
                ++newPages;
                size_t overlap=0;
                for(const auto& row:rows.items())if(!keys.insert(row.key()).second)++overlap;
                if(overlap){reason="overlapping_page";stopped=true;return {};}
            }
            return continuation;
        }catch(const std::exception& e){
            cancel.Checkpoint();
            std::cerr<<"Wiki expansion rejected: "<<e.what()<<"\n";
            reason="invalid_source_page";stopped=true;return {};
        }
    };
    if(resume){
        const auto boundary=capture(5,offset-50);
        if(!stopped&&(!boundary||*boundary!=offset)){reason="invalid_resume_boundary";stopped=true;}
    }
    for(size_t page=0;!stopped&&page<pageBudget;++page){
        const auto next=capture(resume||page?1:0,offset);
        if(stopped)break;
        if(!next){reason="terminal_page";break;}
        offset=*next;
    }
    if(resume)records.push_back(std::move(priorRepeat)); // retain original diagnostic, not a new request
    else if(!stopped&&!records.empty())capture(2,0); // diagnostic only
    const Json metrics={{"requests",used},{"unique_raw_keys",keys.size()},{"records",records.size()},
        {"new_pages",newPages},{"start_offset",startingOffset},{"auth_requests",http.AuthRequests()},
        {"stop_reason",reason},{"page_ceiling",resume?ExpandedPages:ExpansionPages},
        {"request_ceiling",dataBudget},{"rejected_page",failedPage}};
    StageSeedOutputIfChanged(output,[&](const auto& stage){
        const auto write=[&](const char* name,const std::string& bytes){
            std::ofstream out(stage/name,std::ios::binary);
            out<<bytes;out.close();RequireSeed(bool(out),"Cannot save Wiki expansion evidence");
        };
        const auto body=records.dump();
        write("observations.json",body);
        write("observations.json.sha256",Digest(body)+"  observations.json\n");
        write("capture.json",metrics.dump(2));
        if(!boundaryCheck.is_null()){
            const auto diagnostic=boundaryCheck.dump();
            write("boundary-check.json",diagnostic);
            write("boundary-check.json.sha256",Digest(diagnostic)+"  boundary-check.json\n");
        }
        return true;
    },cancel);
    std::cout<<metrics.dump()<<"\n";
    return newPages==0?3:0;
}
int CaptureVendorPartitions(const fs::path& prefix,const fs::path& output,const SeedCancellation& cancel){
    RequireSeed(!fs::exists(output)&&!fs::is_symlink(output),"Partition capture output exists");
    RequireSeed(RegularSeedFile(prefix,InitialReplayBytes),"Invalid retained capture");
    std::string bytes(static_cast<size_t>(fs::file_size(prefix)),'\0');
    std::ifstream input(prefix,std::ios::binary);
    RequireSeed(bool(input.read(bytes.data(),static_cast<std::streamsize>(bytes.size())))&&
        input.peek()==std::char_traits<char>::eof()&&
        Digest(bytes)=="b8bb7a83ed0c03ea075083656cdf6b4517f77b4b81b20b33260282ab908a0c44",
        "Retained capture checksum mismatch");
    auto records=Untrusted::Parse(bytes,{InitialReplayBytes,3500000,Untrusted::Wiki.stringBytes,50});
    RequireSeed(records.is_array()&&records.size()==103,"Invalid retained capture count");
    std::set<std::string> globalKeys;
    for(const auto& r:records){
        cancel.Checkpoint();
        const auto& body=r.at("response").get_ref<const std::string&>();
        RequireSeed(body.size()<=PageBytes&&Digest(body)==r.at("source_sha256"),"Retained capture body mismatch");
        const auto root=Untrusted::Parse(body,Untrusted::Wiki);
        BulkContinuation(root,r.at("offset").get<uint64_t>());
        if(r.at("scope")=="vendor-expansion-page"||r.at("scope")=="vendor-expansion-resumed-page")
            for(const auto& row:root.at("query").at("results").items())
                RequireSeed(globalKeys.insert(row.key()).second,"Retained capture overlapping keys");
    }
    RequireSeed(globalKeys.size()==5050,"Invalid retained capture key count");
    size_t serialized=bytes.size()+1,attempted=0;
    PartitionTraversal traversal(PartitionLargeLimit);
    PilotHttp http(cancel,static_cast<unsigned>(traversal.RequestCeiling()));
    http.AuthenticateFromEnvironment(true);
    Json failed;
    std::string reason="plan_traversed";
    while(!traversal.Done()){
        cancel.Checkpoint();
        const auto query=traversal.Query();
        const auto group=traversal.Group();
        const auto offset=traversal.offset;
        auto response=http("action=ask&format=json&query="+WikiReference::PercentEncode(query));
        ++attempted;
        Json attempt={{"prefixes",group},{"offset",offset},{"page_limit",traversal.pageLimit},
            {"http_status",response.status},{"milliseconds",response.milliseconds},{"bytes",response.body.size()}};
        if(response.stop||response.status!=200){reason="transport_or_http";attempt["state"]=reason;failed=attempt;}
        else{
            try{
                const auto root=Untrusted::Parse(response.body,Untrusted::Wiki);
                Json record={{"scope","vendor-partition-page"},{"prefixes",group},{"offset",offset},
                    {"page_limit",traversal.pageLimit},{"observed_at",response.observed},{"request_query",query},
                    {"source_sha256",Digest(response.body)},{"response",std::move(response.body)}};
                const auto recordBytes=record.dump().size()+1;
                if(serialized+recordBytes>ReplayBytes){
                    reason="replay_byte_ceiling";attempt["state"]=reason;failed=attempt;
                }else{
                    const auto before=traversal.keys.size();
                    const auto capped=traversal.capped;
                    const auto next=traversal.Admit(record,root);
                    attempt["state"]="accepted";attempt["rows"]=traversal.keys.size()-before;
                    attempt["continuation"]=next.value_or(0);
                    attempt["group_capped"]=traversal.capped!=capped;
                    serialized+=recordBytes;records.push_back(std::move(record));
                }
            }catch(const std::exception&){
                cancel.Checkpoint();reason="source_contract_rejected";attempt["state"]=reason;failed=attempt;
            }
        }
        std::cerr<<"Wiki partition capture "<<attempt.dump()<<"\n";
        if(!failed.is_null())break;
    }
    if(failed.is_null()&&traversal.group<VendorPartitionPlan().size())
        reason=traversal.RowCeiling()?"row_ceiling":"request_ceiling";
    auto metrics=traversal.Metrics();
    const auto oldCount=globalKeys.size();
    globalKeys.insert(traversal.keys.begin(),traversal.keys.end());
    metrics["retained_global_keys"]=oldCount;metrics["combined_unique_raw_keys"]=globalKeys.size();
    metrics["new_unique_keys"]=globalKeys.size()-oldCount;metrics["requests"]=attempted;
    metrics["auth_requests"]=http.AuthRequests();metrics["request_ceiling"]=traversal.RequestCeiling();
    metrics["stop_reason"]=reason;metrics["failed_page"]=failed;
    StageSeedOutputIfChanged(output,[&](const auto& stage){
        const auto body=records.dump();
        auto write=[&](const char* name,const std::string& content){
            std::ofstream out(stage/name,std::ios::binary);out<<content;out.close();
            RequireSeed(bool(out),"Cannot write partition capture evidence");
        };
        write("observations.json",body);
        write("observations.json.sha256",Digest(body)+"  observations.json\n");
        write("capture.json",metrics.dump(2));
        return true;
    },cancel);
    std::cout<<metrics.dump()<<"\n";
    return traversal.requests?0:3;
}
// Nine explicitly authorized diagnostic GETs. Compare literal case variants
// using the existing authenticated transport and full source-envelope checks.
// These diagnostic pages are evidence only, not an asserted traversal.
int CapturePrefixCasePilot(const fs::path& output,const SeedCancellation& cancel){
    RequireSeed(!fs::exists(output)&&!fs::is_symlink(output),"Case pilot output exists");
    struct Probe {const char* dataset;const char* prefix;bool combined;};
    constexpr Probe probes[]={
        {"vendor","B",false},{"vendor","b",false},
        {"vendor","BA",false},{"vendor","Ba",false},{"vendor","BA",true},
        {"container","SA",false},{"container","Sa",false},
        {"collection","AA",false},{"collection","Aa",false}
    };
    PilotHttp http(cancel,9);
    http.AuthenticateFromEnvironment(true);
    Json records=Json::array(),attempts=Json::array();
    bool stop=false;
    for(const auto& probe:probes){
        cancel.Checkpoint();
        const VendorPrefixGroup group{probe.prefix};
        auto query=CollectionQuery(probe.dataset,group,0);
        if(probe.combined){
            // Fixed diagnostic literal, deliberately not changing the
            // ordinary overlap rules or admitting unqualified new scopes.
            const auto predicate=VendorPartitionPredicate(group,CollectionProperty(probe.dataset),true);
            const auto position=query.find(predicate);
            RequireSeed(position!=std::string::npos,"Missing case pilot predicate");
            query.replace(position,predicate.size(),"[[Has vendor::~BA*||~Ba*]]");
        }
        auto response=http("action=ask&format=json&query="+WikiReference::PercentEncode(query));
        Json attempt={{"dataset",probe.dataset},{"prefix",probe.prefix},{"combined",probe.combined},
            {"http_status",response.status},{"bytes",response.body.size()}};
        if(response.stop||response.status!=200){
            attempt["state"]="transport_or_http";stop=true;
        }else try{
            const auto root=Untrusted::Parse(response.body,Untrusted::Wiki);
            const auto next=BulkContinuation(root,0,CollectionPageLimit);
            const auto& rows=root.at("query").at("results");
            const auto property=CollectionProperty(probe.dataset);
            size_t upper=0,lower=0,other=0;
            Json keys=Json::array();
            for(const auto& [key,row]:rows.items()){
                const auto names=CollectionNames(row,property);
                RequireSeed(!names.empty(),"Missing case pilot identity");
                bool matches=false;
                for(const auto& name:names){
                    if(!VendorPrefixStarts(name,probe.prefix))continue;
                    matches=true;
                    const auto letter=name.at(group.front().size()-1);
                    if(letter>='A'&&letter<='Z')++upper;
                    else if(letter>='a'&&letter<='z')++lower;
                    else ++other;
                }
                RequireSeed(matches,"Case pilot prefix mismatch");
                if(std::string_view(probe.dataset)=="vendor"){
                    const auto marker=key.rfind("#vendor");
                    RequireSeed(names.size()==1&&marker!=std::string::npos&&
                        key.substr(0,marker)==names.front(),"Unanchored case pilot vendor");
                }
                keys.push_back(key);
            }
            attempt["state"]="accepted";attempt["rows"]=rows.size();
            attempt["upper_matches"]=upper;attempt["lower_matches"]=lower;
            attempt["other_matches"]=other;attempt["continuation"]=next.value_or(0);
            attempt["keys_sha256"]=Digest(keys.dump());
            records.push_back({{"dataset",probe.dataset},{"prefix",probe.prefix},
                {"combined",probe.combined},{"observed_at",response.observed},
                {"request_query",query},{"source_sha256",Digest(response.body)},
                {"response",std::move(response.body)},{"keys",std::move(keys)}});
        }catch(const std::exception&){
            cancel.Checkpoint();attempt["state"]="source_contract_rejected";stop=true;
        }
        std::cerr<<"Wiki case pilot "<<attempt.dump()<<"\n";
        attempts.push_back(std::move(attempt));
        if(stop)break;
    }
    Json report={{"requests",http.DataRequests()},{"auth_requests",http.AuthRequests()},
        {"attempts",attempts},{"stopped",stop},{"authoritative_absence",false}};
    Json comparisons=Json::array();
    for(size_t i=0;i<records.size();++i)for(size_t j=i+1;j<records.size();++j){
        const auto& left=records.at(i);const auto& right=records.at(j);
        if(left.at("dataset")!=right.at("dataset")||
            !VendorPrefixStarts(left.at("prefix").get<std::string>(),right.at("prefix").get<std::string>())||
            left.at("prefix").get<std::string>().size()!=right.at("prefix").get<std::string>().size())continue;
        const auto l=left.at("keys").get<std::set<std::string>>();
        const auto r=right.at("keys").get<std::set<std::string>>();
        size_t common=0;for(const auto& key:l)if(r.count(key))++common;
        comparisons.push_back({{"dataset",left.at("dataset")},{"left",left.at("prefix")},
            {"right",right.at("prefix")},{"left_combined",left.at("combined")},
            {"right_combined",right.at("combined")},{"common",common},
            {"left_only",l.size()-common},{"right_only",r.size()-common}});
    }
    report["comparisons"]=comparisons;
    StageSeedOutputIfChanged(output,[&](const auto& stage){
        const auto body=records.dump();
        WriteCollectionFile(stage/"observations.json",body);
        WriteCollectionFile(stage/"observations.json.sha256",Digest(body)+"  observations.json\n");
        WriteCollectionFile(stage/"capture.json",report.dump(2));
        return true;
    },cancel);
    std::cout<<report.dump()<<"\n";
    return stop?3:0;
}
int CapturePartitionPilot(const fs::path& output,const SeedCancellation& cancel){
    RequireSeed(!fs::exists(output)&&!fs::is_symlink(output),"Partition pilot output exists");
    PilotHttp http(cancel,PartitionPilotRequests);
    http.AuthenticateFromEnvironment(true);
    Json records=Json::array(),attempts=Json::array();
    std::set<std::string> keys;
    bool stop=false;
    size_t used=0;
    for(char prefix:std::string_view(PartitionPilotPrefixes)){
        uint64_t offset=0;
        for(size_t page=0;page<PartitionPilotPages;++page){
            const auto query=PartitionVendorQuery(prefix,offset);
            auto response=http("action=ask&format=json&query="+WikiReference::PercentEncode(query));
            ++used;
            Json attempt={{"prefix",std::string(1,prefix)},{"offset",offset},
                {"http_status",response.status},{"bytes",response.body.size()}};
            std::optional<uint64_t> next;
            if(response.stop||response.status!=200){attempt["state"]="transport_or_http";stop=true;}
            else{
                try{
                    const auto root=Untrusted::Parse(response.body,Untrusted::Wiki);
                    const auto before=keys.size();
                    next=ValidatePartitionPage(root,prefix,offset,keys);
                    attempt["state"]="accepted";attempt["rows"]=keys.size()-before;
                    attempt["continuation"]=next.value_or(0);
                    records.push_back({{"scope","vendor-partition-pilot"},{"prefix",std::string(1,prefix)},
                        {"offset",offset},{"observed_at",response.observed},{"request_query",query},
                        {"source_sha256",Digest(response.body)},{"response",std::move(response.body)}});
                }catch(const std::exception&){
                    cancel.Checkpoint();attempt["state"]="source_contract_rejected";stop=true;
                }
            }
            std::cerr<<"Wiki partition "<<attempt.dump()<<"\n";
            attempts.push_back(std::move(attempt));
            if(stop||!next)break;
            offset=*next;
        }
        if(stop)break;
    }
    auto metrics=VerifyPartitionPilot(records);
    metrics["requests"]=used;metrics["auth_requests"]=http.AuthRequests();
    metrics["attempts"]=std::move(attempts);metrics["stopped"]=stop;
    StageSeedOutputIfChanged(output,[&](const auto& stage){
        const auto body=records.dump();
        auto write=[&](const char* name,const std::string& content){
            std::ofstream out(stage/name,std::ios::binary);out<<content;out.close();
            RequireSeed(bool(out),"Cannot write partition pilot evidence");
        };
        write("observations.json",body);
        write("observations.json.sha256",Digest(body)+"  observations.json\n");
        write("capture.json",metrics.dump(2));
        return true;
    },cancel);
    std::cout<<metrics.dump()<<"\n";
    return stop?3:0;
}
void Pilot(Database::Connection& db,Acquisition& acquisition,const SeedCancellation& cancel){
    PilotHttp http(cancel);
    http.AuthenticateFromEnvironment();
    Json metrics=Json::array();
    auto request=[&](const char* scope,const std::string& query){
        auto result=http(query);
        if(!result.stop&&result.status==200)try{
            const auto response=Untrusted::Parse(result.body,Untrusted::Wiki);
            if(response.is_object()&&response.contains("error")&&response.at("error").is_object()){
                const auto code=response.at("error").value("code",std::string{});
                for(const char* stop:{"ratelimited","maxlag","readonly","permissiondenied","readapidenied","blocked"})
                    if(code==stop)result.stop=true;
            }
        }catch(const std::exception&){/* the source adapter qualifies its own envelope */}
        Json metric={{"scope",scope},{"http_status",result.status},{"bytes",result.body.size()},
            {"milliseconds",result.milliseconds},{"stopped",result.stop}};
        metrics.push_back(metric);
        std::cerr<<"Wiki pilot request "<<metric.dump()<<"\n";
        return result;
    };
    auto response=request("revisions",RevisionRequest());
    if(response.status==200&&!response.stop)try{acquisition.Revisions(db,response.body,response.observed);}
    catch(const std::exception& e){std::cerr<<"Wiki revisions unavailable: "<<e.what()<<"\n";}
    bool stop=response.stop;
    for(size_t i=0;i<std::size(Smw)&&!stop;++i){
        uint64_t offset=0;
        for(unsigned page=0;page<MaxPages;++page){
            response=request(Smw[i].key,WikiReference::SmwRequest({Smw[i].dataset,Smw[i].role,Smw[i].title,offset}));
            stop=response.stop;
            if(stop||response.status!=200)break;
            try{acquisition.Page(db,i,offset,response.body,response.observed);}
            catch(const std::exception& e){std::cerr<<"Wiki scope unavailable: "<<Smw[i].key<<" "<<e.what()<<"\n";break;}
            offset=acquisition.next[i];
            if(!offset)break;
        }
    }
    acquisition.evidence["transport"]={{"state","measured"},{"observed",0},{"requests",std::move(metrics)}};
}
#endif

void Compare(Database::Connection& candidate,Database::Connection* prior,SeedDifferenceReport& report,
    const SeedCancellation& cancel){
    struct Group {const char* name;const char* projection;};
    constexpr Group groups[]={
        {"relationships",R"SQL(SELECT json_array(kind,subject_page,object_page,source_context,id),
            json_array(subject_type,subject_id,object_type,object_id,source_key,costs_complete_at>0),
            max(observed,subject_at,object_at,costs_complete_at) FROM wiki_relationship ORDER BY 1)SQL"},
        {"ambiguous_mappings",R"SQL(SELECT json_array(relationship,side,candidate),json_array(candidate),observed FROM wiki_relationship_candidate ORDER BY 1)SQL"},
        {"relationship_facts",R"SQL(SELECT json_array(relationship,field),json_array(value),observed FROM wiki_relationship_fact ORDER BY 1)SQL"},
        {"relationship_costs",R"SQL(SELECT json_array(relationship,reference),json_array(amount,mapped_type,mapped_id),max(observed,mapped_at) FROM wiki_relationship_cost ORDER BY 1)SQL"},
        {"wallet_classes",R"SQL(SELECT json_array(reference,canonical),json_array(canonical,revision),observed FROM wiki_relationship_wallet_resource ORDER BY 1)SQL"},
        {"relationship_restrictions",R"SQL(SELECT json_array(relationship,field),json_array(value),observed FROM wiki_relationship_restriction ORDER BY 1)SQL"},
        {"relationship_locations",R"SQL(SELECT json_array(relationship,page),json_array(page),observed FROM wiki_relationship_location ORDER BY 1)SQL"},
        {"event_classification",R"SQL(SELECT json_array(c.label,c.field),
            json_array(c.segment,c.schedule_kind,c.chat_link,
                (SELECT group_concat(minute) FROM (SELECT minute FROM wiki_event_classification_start
                    WHERE label=c.label AND field=c.field ORDER BY minute))),
            c.observed_at FROM wiki_event_classification c ORDER BY 1)SQL"},
        {"event_segments",R"SQL(SELECT json_array(source_group,segment,source_name),
            json_array(category,schedule_kind,chat_link,location_id),observed_at FROM wiki_event_discovery ORDER BY 1)SQL"},
        {"event_segment_starts",R"SQL(SELECT json_array(s.source_group,s.segment,s.source_name,s.minute),
            json_array(s.minute),d.schedule_at FROM wiki_event_discovery_start s
            JOIN wiki_event_discovery d USING(source_group,segment,source_name) ORDER BY 1)SQL"},
        {"event_timers",R"SQL(SELECT json_array(p.label),json_array(p.segment,p.schedule_kind,p.chat_link,p.location_id,
            (SELECT group_concat(minute) FROM (SELECT minute FROM wiki_event_starts WHERE label=p.label ORDER BY minute))),
            max(p.verified_at,coalesce(d.observed_at,0)) FROM wiki_event_phase_evidence p
            LEFT JOIN wiki_event_destination_evidence d USING(label) ORDER BY 1)SQL"},
        {"rotation_facts",R"SQL(SELECT json_array(dataset,row_index,slot),json_array(name,scale),observed_at FROM wiki_rotation_fact ORDER BY 1)SQL"},
        {"vault_facts",R"SQL(SELECT json_array(period,track,title,acclaim,source_id),json_array(expansion),observed_at FROM wiki_vault_fact ORDER BY 1)SQL"}
    };
    for(const auto& group:groups){
        DifferenceCounts counts;
        const auto groupName=std::string_view(group.name);
        if((groupName=="wallet_classes"||groupName=="relationship_restrictions")&&!WikiReference::HasResourceSchema(candidate)){
            report.Dataset(group.name,counts);continue;
        }
        const bool costs=groupName=="relationship_costs";
        const auto projection=[&](Database::Connection& db){
            if(!costs)return std::string(group.projection);
            return std::string("SELECT json_array(relationship,reference),json_array(amount,mapped_type,mapped_id,")+
                (WikiReference::HasAmountSchema(db)?"unit_multiplier":"1")+"),max(observed,mapped_at) FROM wiki_relationship_cost ORDER BY 1";
        };
        auto newer=candidate.Prepare(projection(candidate).c_str());
        const bool earlierLayout=prior&&((groupName=="event_classification"&&
            !prior->Scalar("SELECT count(*) FROM sqlite_schema WHERE name='wiki_event_classification'"))||
            ((groupName=="wallet_classes"||groupName=="relationship_restrictions")&&!WikiReference::HasResourceSchema(*prior)));
        auto& baselineDb=prior&&!earlierLayout?*prior:candidate;
        auto base=baselineDb.Prepare(projection(baselineDb).c_str());
        bool old=prior&&!earlierLayout&&base.Step();
        bool current=newer.Step();
        while(old||current){
            cancel.Checkpoint();
            const auto id=current?newer.Text(0):"";
            const auto before=old?base.Text(0):"";
            if(!old||(current&&id<before)){
                ++counts.added;
                report.Change(group.name,Json::parse(id),{},"added");
                current=newer.Step();
            }else if(!current||before<id){
                ++counts.removed;
                report.Change(group.name,Json::parse(before),{},"removed");
                old=base.Step();
            }else{
                if(newer.Text(1)!=base.Text(1)){
                    ++counts.modified;
                    report.Change(group.name,Json::parse(id),{},"modified");
                }else if(newer.Integer(2)>base.Integer(2))++counts.reverified;
                else ++counts.retained;
                current=newer.Step();old=base.Step();
            }
        }
        report.Dataset(group.name,counts);
    }
}
bool LogicalChange(const fs::path& candidate,const fs::path& baseline,const SeedCancellation& cancel){
    Database::Connection db(":memory:",Database::Connection::OpenMode::Create);
    for(const auto& [command,path]:std::array<std::pair<const char*,fs::path>,2>{{
        {"ATTACH DATABASE ? AS candidate",candidate},{"ATTACH DATABASE ? AS baseline",baseline}}}){
        auto attach=db.Prepare(command);
        attach.Bind(1,path.u8string());attach.Execute();
    }
    db.Exec("PRAGMA query_only=ON");
    auto tables=db.Prepare("SELECT name FROM candidate.sqlite_schema WHERE type='table'");
    while(tables.Step()){
        cancel.Checkpoint();
        const auto name=tables.Text(0);
        RequireSeed(!name.empty()&&name.find_first_not_of("abcdefghijklmnopqrstuvwxyz_0123456789")==std::string::npos,
            "Invalid canonical Wiki table name");
        auto prior=db.Prepare("SELECT 1 FROM baseline.sqlite_schema WHERE type='table' AND name=?");
        prior.Bind(1,name);
        if(!prior.Step()){
            if(db.Scalar(("SELECT EXISTS(SELECT 1 FROM candidate."+name+")").c_str()))return true;
            continue;
        }
        // An earlier exact layout has the implicit canonical multiplier 1.
        // Compare the same logical fields without treating migration as new evidence.
        const bool legacyCost=name=="wiki_relationship_cost"&&
            !db.Scalar("SELECT count(*) FROM baseline.sqlite_schema WHERE name='wiki_relationship_cost' AND instr(sql,'unit_multiplier')>0");
        const auto old=legacyCost?"SELECT *,1 FROM baseline."+name:"SELECT * FROM baseline."+name;
        const auto now="SELECT * FROM candidate."+name;
        if(db.Scalar(("SELECT EXISTS("+old+" EXCEPT "+now+") OR EXISTS("+now+" EXCEPT "+old+")").c_str()))return true;
    }
    return false;
}
int Generate(const fs::path& output,const fs::path& baseline,const fs::path& replay,bool pilot,
        bool diagnostics,const SeedCancellation& cancel,bool scheduled=false,const fs::path& catalog={}){
    SeedDifferenceReport report(Wiki);
    Json observations=Json::object();
    auto create=[&](const fs::path& dir){
        {
            Cache::WikiCacheConnection db((dir/Wiki.filename).u8string(),Database::Connection::OpenMode::Create,
                Database::Connection::JournalMode::Delete);
            Acquisition acquisition;
#ifdef AE_SEED_LIVE_HTTP
            if(pilot){Pilot(db,acquisition,cancel);acquisition.QualifyLocal(db,catalog,cancel);}
            else
#endif
            {
                constexpr size_t limit=CollectionReplayBytes;
                RequireSeed(RegularSeedFile(replay,limit),"Invalid Wiki replay file");
                std::string bytes(static_cast<size_t>(fs::file_size(replay)),'\0');
                std::ifstream input(replay,std::ios::binary);
                RequireSeed(bool(input.read(bytes.data(),static_cast<std::streamsize>(bytes.size())))&&
                    input.peek()==std::char_traits<char>::eof(),"Cannot read Wiki replay");
                auto records=Untrusted::Parse(bytes,{limit,3500000,Untrusted::Wiki.stringBytes,50});
                if(bytes.size()>ReplayBytes)
                    RequireSeed(records.is_array()&&std::any_of(records.begin(),records.end(),[](const auto& r){
                        return r.is_object()&&IsCollectionRecord(r);
                    }),"Large replay requires collection journal evidence");
                else if(bytes.size()>InitialReplayBytes)
                    RequireSeed(records.is_array()&&std::any_of(records.begin(),records.end(),[](const auto& r){
                        return r.is_object()&&(IsCollectionRecord(r)||r.value("scope",std::string{})=="vendor-expansion-boundary"||
                            r.value("scope",std::string{})=="vendor-partition-page");
                    }),"Large replay requires expanded vendor evidence");
                acquisition.Replay(db,records,cancel,catalog);
            }
            observations=std::move(acquisition.evidence);
        }
        report.Coverage(observations);
    };
    auto compare=[&](const fs::path& dir,const fs::path& prior){
        if(!diagnostics)return;
        TrySeedReport(report,[&]{
            Database::Connection current((dir/Wiki.filename).u8string(),Database::Connection::OpenMode::ReadOnly);
            if(prior.empty())Compare(current,nullptr,report,cancel);
            else{
                Database::Connection old((prior/Wiki.filename).u8string(),Database::Connection::OpenMode::ReadOnly);
                Compare(current,&old,report,cancel);
                report.data["historical_comparison"]=true;
            }
        });
        cancel.Checkpoint();
    };
    bool changed=false,unavailable=false;
    try{
        if(baseline.empty()){
            StageSeedOutputIfChanged(output,[&](const auto& stage){
                create(stage);
                auto manifest=Envelope(pilot?"pilot":"replay",observations);
                Finalize(stage,manifest,cancel);
                compare(stage,{});
                report.data["candidate_sha256"]=manifest.at("sha256");
                return true;
            },cancel);
            changed=true;
        }else{
            changed=StageSeedRefresh(baseline,output,Wiki,
                [&](const auto& prior){Verify(prior/Wiki.filename,prior/"manifest.json",cancel);},
                [&](const auto& fresh){fs::create_directory(fresh);create(fresh);},
                [&](const auto& prior,const auto& fresh,const auto& stage){
                    if(!report.HasObservations()){
                        unavailable=true;
                        compare(prior,prior);
                        return false;
                    }
                    fs::copy_file(prior/Wiki.filename,stage/Wiki.filename);
                    {
                        Cache::WikiCacheConnection db((stage/Wiki.filename).u8string(),Database::Connection::OpenMode::Existing,
                            Database::Connection::JournalMode::Delete);
                        WikiSeed::Import(db,fresh/Wiki.filename,cancel);
                        if(!catalog.empty()){
                            Acquisition merged;
                            merged.QualifyLocal(db,catalog,cancel);
                            observations["merged_local_cost_context"]=merged.evidence.at("local_cost_context");
                        }
                    }
                    compare(stage,prior);
                    if(!LogicalChange(stage/Wiki.filename,prior/Wiki.filename,cancel)){
                        report.RetainBaseline();
                        return false;
                    }
                    auto manifest=Envelope(pilot?"pilot":"replay",observations);
                    manifest["baseline_sha256"]=ReadCandidateManifest(prior/"manifest.json").at("sha256");
                    const auto captured=fresh/Wiki.filename;
                    manifest["observation_database_sha256"]=DigestFile(captured,fs::file_size(captured),MaxSeedDatabaseBytes,cancel);
                    Finalize(stage,manifest,cancel);
                    report.data["candidate_sha256"]=manifest.at("sha256");
                    return true;
                },cancel);
        }
        report.data["outcome"]=changed?"candidate":"baseline_retained";
    }catch(...){
        report.Failed("generation");
        if(diagnostics)WriteSeedDifferenceReport(output,report);
        throw;
    }
    if(diagnostics)WriteSeedDifferenceReport(output,report);
    return changed?0:(unavailable&&scheduled?4:3);
}
}
int Run(int argc,char** argv,const SeedCancellation& cancel){
    try{
        if(argc==3&&std::string_view(argv[1])=="--verify-vendor-partition-pilot"){
            const fs::path input=argv[2];
            RequireSeed(RegularSeedFile(input,InitialReplayBytes),"Invalid partition pilot input");
            std::string bytes(static_cast<size_t>(fs::file_size(input)),'\0');
            std::ifstream stream(input,std::ios::binary);
            RequireSeed(bool(stream.read(bytes.data(),static_cast<std::streamsize>(bytes.size())))&&
                stream.peek()==std::char_traits<char>::eof(),"Cannot read partition pilot");
            std::cout<<VerifyPartitionPilot(Untrusted::Parse(bytes,{InitialReplayBytes,3500000,Untrusted::Wiki.stringBytes,50})).dump()<<"\n";
            return 0;
        }
        if(argc==4&&std::string_view(argv[1])=="--verify"){
            std::cout<<Verify(argv[2],argv[3],cancel).at("coverage").dump()<<"\n";
            return 0;
        }
        if(argc==4&&std::string_view(argv[1])=="--verify-manifest"){
            std::cout<<Verify(argv[2],argv[3],cancel).dump()<<"\n";
            return 0;
        }
        if(argc==4&&std::string_view(argv[1])=="--reissue"){
            Reissue(argv[2],argv[3],cancel);
            return 0;
        }
        if(argc==5&&std::string_view(argv[1])=="--project-events"){
            std::cout<<ProjectEvents(argv[2],argv[3],ReadCandidateManifest(argv[4]),cancel).dump()<<"\n";
            return 0;
        }
        if(argc==4&&std::string_view(argv[1])=="--measure-import"){
            const auto started=Clock::now();
            Cache::WikiCacheConnection db(argv[3],Database::Connection::OpenMode::Create,Database::Connection::JournalMode::Delete);
            const auto coverage=WikiSeed::Import(db,argv[2],cancel);
            std::cout<<Counts(coverage).dump()<<"\nWiki seed create/import milliseconds: "
                <<std::chrono::duration<double,std::milli>(Clock::now()-started).count()<<"\n";
            return 0;
        }
        bool differences=argc>2&&std::string_view(argv[argc-1])=="--difference-report";
        if(differences)--argc;
        fs::path catalog;
        if(argc>=5&&std::string_view(argv[argc-2])=="--identity-catalog"){
            catalog=fs::u8path(argv[argc-1]);argc-=2;
        }
        if(argc==5&&(std::string_view(argv[1])=="--assemble-wiki-reference"||std::string_view(argv[1])=="--assemble-wiki-cycle")){
            AssembleCollection(argv[2],argv[3],argv[4],cancel,std::string_view(argv[1])=="--assemble-wiki-cycle");return 0;
        }
        if(argc==4&&std::string_view(argv[1])=="--replay")
            return Generate(argv[3],{},argv[2],false,differences,cancel,false,catalog);
        if(argc==5&&std::string_view(argv[1])=="--refresh-replay")
            return Generate(argv[4],argv[2],argv[3],false,differences,cancel,false,catalog);
        if(argc==5&&std::string_view(argv[1])=="--scheduled-refresh")
            return Generate(argv[4],argv[2],argv[3],false,differences,cancel,true,catalog);

#ifdef AE_SEED_LIVE_HTTP
        if(argc==4&&(std::string_view(argv[1])=="--capture-wiki-cycle"||std::string_view(argv[1])=="--resume-wiki-cycle")&&
                !differences&&catalog.empty())
            return CaptureCollection(argv[2],argv[3],std::string_view(argv[1])=="--resume-wiki-cycle",cancel,false,false,true);
        if(argc==4&&std::string_view(argv[1])=="--repair-wiki-vendor-gap"&&!differences&&catalog.empty())
            return CaptureCollection(argv[2],argv[3],true,cancel,false,true);
        if(argc==4&&std::string_view(argv[1])=="--repair-wiki-reference"&&!differences&&catalog.empty())
            return CaptureCollection(argv[2],argv[3],true,cancel,true);
        if(argc==4&&(std::string_view(argv[1])=="--capture-wiki-reference"||std::string_view(argv[1])=="--resume-wiki-reference")&&
                !differences&&catalog.empty())
            return CaptureCollection(argv[2],argv[3],std::string_view(argv[1])=="--resume-wiki-reference",cancel);
        if(argc==4&&std::string_view(argv[1])=="--capture-vendor-partitions"&&!differences&&catalog.empty())
            return CaptureVendorPartitions(argv[2],argv[3],cancel);
        if(argc==3&&std::string_view(argv[1])=="--capture-prefix-case-pilot"&&!differences&&catalog.empty())
            return CapturePrefixCasePilot(argv[2],cancel);
        if(argc==3&&std::string_view(argv[1])=="--capture-vendor-partition-pilot"&&!differences&&catalog.empty())
            return CapturePartitionPilot(argv[2],cancel);
        if(argc==3&&std::string_view(argv[1])=="--capture-vendor-expansion"&&!differences&&catalog.empty())
            return CaptureVendorExpansion(argv[2],cancel);
        if(argc==4&&std::string_view(argv[1])=="--resume-vendor-expansion"&&!differences&&catalog.empty())
            return CaptureVendorExpansion(argv[3],cancel,argv[2]);
        if(argc==3&&std::string_view(argv[1])=="--approved-pilot")
            return Generate(argv[2],{},{},true,differences,cancel,false,catalog);
        if(argc==4&&std::string_view(argv[1])=="--approved-pilot-refresh")
            return Generate(argv[3],argv[2],{},true,differences,cancel,false,catalog);
#endif
        throw std::runtime_error("Expected --replay INPUT OUTPUT, --refresh-replay BASELINE INPUT OUTPUT, "
            "optional replay --identity-catalog DATABASE, --verify DATABASE MANIFEST, "
            "--assemble-wiki-reference PRIOR JOURNAL OUTPUT, HTTP-only --capture-wiki-reference PRIOR JOURNAL "
            "or explicitly authorized --resume-wiki-reference PRIOR JOURNAL, "
            "--measure-import DATABASE TARGET, or HTTP-only --approved-pilot OUTPUT / --capture-vendor-expansion OUTPUT / --resume-vendor-expansion PRIOR OUTPUT");
    }catch(const std::exception& e){
        std::cerr<<"Wiki seed: "<<e.what()<<"\n";
        return 1;
    }
}
}
