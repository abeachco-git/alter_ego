#include "WikiSeed.h"
#include "WikiConsumerStore.h"
#include "WikiDatabase.h"
#include "WikiEventStore.h"
#include "WikiReferenceStore.h"
#include "PublicDatabaseIdentity.h"

namespace AlterEgo::WikiSeed {
namespace {
using PublicSeed::RequireSeed;
using PublicSeed::SeedCancellation;
using Storage::Rev1::Wiki;
constexpr WikiConsumers::Dataset Scales=WikiConsumers::Dataset::FractalScales;
struct Observations {
    Coverage coverage;
    WikiEvents::Snapshot timers;
    std::vector<WikiEvents::DiscoveryEvidence> events;
    WikiEvents::ClassifiedEvents classified;
    WikiConsumers::RotationFacts rotations;
    VaultObjectiveFacts::Snapshot vault;
};
Observations Read(Database::Connection& db,int64_t now,const SeedCancellation& cancel){
    RequireSeed(db.Scalar("PRAGMA application_id")==Wiki.applicationId&&
        db.Scalar("PRAGMA user_version")==Wiki.schemaVersion,"Foreign Wiki seed identity");
    auto mode=db.Prepare("PRAGMA journal_mode");
    RequireSeed(mode.Step()&&mode.Text(0)=="delete"&&!mode.Step(),"Expected standalone DELETE journal");
    const bool classified=Cache::VerifyWikiSeedLayout(db);
    db.Verify();cancel.Checkpoint();
    if(WikiReference::HasResourceSchema(db))RequireSeed(!db.Scalar("SELECT count(*) FROM wiki_relationship_wallet_attempt"),"Local resource attempt in Wiki seed");
    RequireSeed(!db.Scalar(R"SQL(
        SELECT EXISTS(SELECT 1 FROM wiki_cache_state)
            OR EXISTS(SELECT 1 FROM wiki_skin_metadata)
            OR EXISTS(SELECT 1 FROM wiki_skin_freshness)
            OR EXISTS(SELECT 1 FROM wiki_special_event)
            OR EXISTS(SELECT 1 FROM reference_freshness WHERE dataset<>'wiki_event_timers')
            OR EXISTS(SELECT 1 FROM wiki_relationship_age WHERE coverage<>0 OR attempt<>0 OR qualified<=0)
            OR EXISTS(SELECT 1 FROM wiki_consumer_age WHERE dataset<>'fractal_scales' OR attempt_at<>0 OR qualified_at<=0)
            OR EXISTS(SELECT 1 FROM wiki_raid_rotation)
            OR EXISTS(SELECT 1 FROM wiki_raid_rotation_name)
            OR EXISTS(SELECT 1 FROM wiki_fractal_rotation)
            OR EXISTS(SELECT 1 FROM wiki_fractal_rotation_set)
            OR EXISTS(SELECT 1 FROM wiki_fractal_rotation_scale)
            OR EXISTS(SELECT 1 FROM wiki_vault_fact WHERE embedded<>0)
            OR EXISTS(SELECT 1 FROM wiki_event_snapshot WHERE embedded<>0)
            OR EXISTS(SELECT 1 FROM wiki_event_phase_evidence WHERE embedded<>0 OR revision IS NULL OR geo_map IS NOT NULL)
            OR EXISTS(SELECT 1 FROM wiki_event_destination_evidence WHERE embedded<>0 OR revision IS NULL)
    )SQL"),"Local or unqualified rows in Wiki seed");
    // Condition has a strict structured grammar in ValidRelationship;
    // unrestricted copied source notes remain excluded from seed admission.
    auto prohibited=db.Prepare("SELECT count(*) FROM wiki_relationship_fact WHERE field=?");
    prohibited.Bind(1,static_cast<int>(WikiReference::Field::Notes));
    RequireSeed(prohibited.Step()&&!prohibited.Integer(0),"Unqualified text in Wiki seed");
    prohibited.Reset();
    Observations out;
    out.coverage=ReadCoverage(db);
    RequireSeed(out.coverage.Any(),"Wiki seed has no qualified facts");
    out.timers=WikiEvents::ReadStored(db,now-300);
    RequireSeed(!out.timers.legacy&&out.timers.timers.size()==static_cast<size_t>(out.coverage.timers)&&
        (out.coverage.timers||!db.Scalar("SELECT (SELECT count(*) FROM wiki_event_starts)+"
            "(SELECT count(*) FROM wiki_event_observation)+(SELECT count(*) FROM wiki_event_snapshot)+"
            "(SELECT count(*) FROM reference_freshness)")),"Unlinked Wiki timer evidence");
    out.events=WikiEvents::ReadDiscovery(db,now);
    for(const auto& row:out.events)
        RequireSeed(row.revision&&(!row.scheduleAt||row.scheduleRevision)&&(!row.destinationAt||row.destinationRevision),
            "Missing exact event revision");
    if(classified){
        out.classified=WikiEvents::ReadClassifications(db,now);
        for(const auto& fact:out.classified){
            RequireSeed(fact.revision.has_value(),"Missing exact classified event revision");
            const auto phase=std::find_if(std::begin(WikiEvents::PhaseIdentities),std::end(WikiEvents::PhaseIdentities),
                [&](const auto& p){return fact.label==p.label;});
            RequireSeed(phase!=std::end(WikiEvents::PhaseIdentities),"Unknown classified event phase");
            const auto raw=std::find_if(out.events.begin(),out.events.end(),[&](const auto& row){
                return row.fact.group==phase->group&&row.fact.name==phase->name&&row.fact.segment==fact.segment;
            });
            RequireSeed(raw!=out.events.end(),"Unlinked classified event source");
            const auto at=fact.link?raw->destinationAt:raw->scheduleAt;
            RequireSeed(at>=fact.observed&&(at!=fact.observed||(fact.link?
                (raw->destinationRevision==fact.revision&&raw->fact.chatlink==fact.link):
                (raw->scheduleRevision==fact.revision&&raw->fact.starts==fact.starts&&raw->fact.kind==fact.kind))),
                "Classified event evidence disagrees with its source");
        }
    }else{
        // Earlier verified candidates can retain their coherent snapshot.
        // Their discovery rows carry no positive per-field classification.
        RequireSeed(!out.timers.verified||out.timers.complete,"Unqualified previous-layout event snapshot");
    }
    for(const auto& source:WikiConsumers::Sources){
        if(source.dataset==WikiConsumers::Dataset::VaultReference)continue;
        const auto facts=WikiConsumers::ReadFacts(db,source.dataset,now);
        if(source.dataset==Scales&&out.coverage.scalesCompleteAt){
            const auto stamp=out.coverage.scalesCompleteAt;
            RequireSeed(facts.size()==100&&stamp<=now&&std::all_of(facts.begin(),facts.end(),
                [&](const auto& f){return f.observed>=stamp;}),"Unqualified complete scale coverage");
        }
        out.rotations.insert(out.rotations.end(),facts.begin(),facts.end());
    }
    out.vault=VaultObjectiveFacts::Read(db,now);
    RequireSeed(out.rotations.size()==static_cast<size_t>(out.coverage.rotations)&&
        out.vault.size()==static_cast<size_t>(out.coverage.vault),"Invalid Wiki source rows");
    return out;
}
WikiEvents::Snapshot OverlayEvents(const WikiEvents::Snapshot& baseline,const Observations& data){
    auto chosen=baseline;
    if(data.timers.verified)chosen=baseline.verified?WikiEvents::Select(baseline,data.timers,false):data.timers;
    if(chosen.verified)WikiEvents::ApplyDiscovery(chosen,data.classified);
    return chosen;
}
template<class ReadFile>
Coverage WithSeed(const std::filesystem::path& file,const SeedCancellation& cancel,ReadFile read,int64_t generatedAt=0){
    using namespace PublicSeed;
    cancel.Checkpoint();
    RequireSeed(RegularSeedFile(file,MaxSeedDatabaseBytes),"Invalid Wiki seed file size or path");
    RequireStandaloneSeedFile(file);
    Database::Connection source(file.u8string(),Database::Connection::OpenMode::ReadOnly);
    source.BoundUntrustedRead(std::chrono::seconds(90),cancel.cancelled,cancel.context);
    Database::Transaction input(source,Database::Transaction::Mode::Read);
    const auto current=Now();
    const auto now=(generatedAt?std::min(current,generatedAt):current)+300;
    const auto data=Read(source,now,cancel);
    read(source,data,now);
    cancel.Checkpoint();input.Commit();
    RequireStandaloneSeedFile(file);
    return data.coverage;
}
}
int64_t Now(){
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}
Coverage ReadCoverage(Database::Connection& db){
    return {db.Scalar("SELECT count(*) FROM wiki_relationship"),
        db.Scalar("SELECT count(*) FROM wiki_event_discovery"),
        db.Scalar("SELECT count(*) FROM wiki_event_phase_evidence"),
        db.Scalar("SELECT count(*) FROM wiki_rotation_fact"),
        db.Scalar("SELECT count(*) FROM wiki_vault_fact"),WikiConsumers::ReadAge(db,Scales).qualified,
        WikiReference::HasResourceSchema(db)?db.Scalar("SELECT count(*) FROM wiki_relationship_wallet_resource"):0};
}
Coverage Verify(const std::filesystem::path& file,const SeedCancellation& cancel,int64_t generatedAt){
    return WithSeed(file,cancel,[&](auto& source,const auto&,auto now){
        WikiReference::VerifyPortableRows(source,now,[&]{cancel.Checkpoint();});
    },generatedAt);
}
WikiEvents::Snapshot ProjectEvents(const std::filesystem::path& file,const WikiEvents::Snapshot& baseline,
    const SeedCancellation& cancel){
    auto result=baseline;
    WithSeed(file,cancel,[&](auto& source,const Observations& data,int64_t now){
        WikiReference::VerifyPortableRows(source,now,[&]{cancel.Checkpoint();});
        WikiEvents::ValidateSnapshot(baseline,now);
        result=OverlayEvents(baseline,data);
        WikiEvents::ValidateSnapshot(result,now);
    });
    return result;
}
Coverage Import(Database::Connection& destination,const std::filesystem::path& file,
    const SeedCancellation& cancel,const WikiEvents::Snapshot* embedded){
    return WithSeed(file,cancel,[&](auto& source,const Observations& data,auto now){
        RequireSeed(destination.Scalar("PRAGMA application_id")==Wiki.applicationId&&
            destination.Scalar("PRAGMA user_version")==Wiki.schemaVersion,"Wrong Wiki seed destination");
        Cache::VerifyCurrentWikiLayout(destination);
        Database::Transaction write(destination);
        WikiReference::MergePortableRows(destination,source,now,WikiReference::PortableMergeMode::StandaloneSeed,[&]{cancel.Checkpoint();});
        cancel.Checkpoint();
        WikiEvents::MergeDiscovery(destination,data.events);
        WikiEvents::MergeClassifications(destination,data.classified);
        if(data.timers.verified||!data.classified.empty()){
            auto local=WikiEvents::ReadStored(destination,now-300);
            const auto chosen=OverlayEvents(local.verified||!embedded?local:*embedded,data);
            if(chosen.verified){
                auto snapshot=chosen;snapshot.attempt=local.attempt;
                WikiEvents::ValidateSnapshot(snapshot,now);
                if(!WikiEvents::SamePersistedSnapshot(local,snapshot))
                    WikiEvents::StoreSnapshot(destination,snapshot,now-300);
            }
        }
        cancel.Checkpoint();
        WikiConsumers::MergeFacts(destination,data.rotations,now);
        VaultObjectiveFacts::Merge(destination,data.vault,WikiAcquisition::Qualification::Partial,now);
        if(data.coverage.scalesCompleteAt)WikiConsumers::Mark(destination,Scales,{data.coverage.scalesCompleteAt,0});
        cancel.Checkpoint();write.Commit();
    });
}
}
