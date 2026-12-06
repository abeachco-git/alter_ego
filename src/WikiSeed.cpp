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
    WikiConsumers::RotationFacts rotations;
    VaultObjectiveFacts::Snapshot vault;
};
Observations Read(Database::Connection& db,int64_t now,const SeedCancellation& cancel){
    RequireSeed(db.Scalar("PRAGMA application_id")==Wiki.applicationId&&
        db.Scalar("PRAGMA user_version")==Wiki.schemaVersion,"Foreign Wiki seed identity");
    auto mode=db.Prepare("PRAGMA journal_mode");
    RequireSeed(mode.Step()&&mode.Text(0)=="delete"&&!mode.Step(),"Expected standalone DELETE journal");
    Cache::VerifyCurrentWikiLayout(db);
    db.Verify();cancel.Checkpoint();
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
    auto prohibited=db.Prepare("SELECT count(*) FROM wiki_relationship_fact WHERE field IN (?,?)");
    prohibited.Bind(1,static_cast<int>(WikiReference::Field::Notes));
    prohibited.Bind(2,static_cast<int>(WikiReference::Field::Condition));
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
template<class ReadFile>
Coverage WithSeed(const std::filesystem::path& file,const SeedCancellation& cancel,ReadFile read){
    using namespace PublicSeed;
    cancel.Checkpoint();
    RequireSeed(RegularSeedFile(file,MaxSeedDatabaseBytes),"Invalid Wiki seed file size or path");
    RequireStandaloneSeedFile(file);
    Database::Connection source(file.u8string(),Database::Connection::OpenMode::ReadOnly);
    source.BoundUntrustedRead(std::chrono::seconds(90),cancel.cancelled,cancel.context);
    Database::Transaction input(source,Database::Transaction::Mode::Read);
    const auto now=Now()+300;
    const auto data=Read(source,now,cancel);
    WikiReference::VerifyPortableRows(source,now);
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
        db.Scalar("SELECT count(*) FROM wiki_vault_fact"),WikiConsumers::ReadAge(db,Scales).qualified};
}
Coverage Verify(const std::filesystem::path& file,const SeedCancellation& cancel){
    return WithSeed(file,cancel,[](auto&,const auto&,auto){});
}
Coverage Import(Database::Connection& destination,const std::filesystem::path& file,
    const SeedCancellation& cancel,const WikiEvents::Snapshot* embedded){
    return WithSeed(file,cancel,[&](auto& source,const Observations& data,auto now){
        RequireSeed(destination.Scalar("PRAGMA application_id")==Wiki.applicationId&&
            destination.Scalar("PRAGMA user_version")==Wiki.schemaVersion,"Wrong Wiki seed destination");
        Cache::VerifyCurrentWikiLayout(destination);
        Database::Transaction write(destination);
        WikiReference::MergePortableRows(destination,source,now);
        WikiEvents::MergeDiscovery(destination,data.events);
        if(data.timers.verified||(embedded&&!data.events.empty())){
            auto local=WikiEvents::ReadStored(destination,now-300);
            auto chosen=local.verified?local:(embedded?*embedded:WikiEvents::Snapshot{});
            if(data.timers.verified)chosen=chosen.verified?WikiEvents::Select(chosen,data.timers,false):data.timers;
            chosen.attempt=local.attempt;
            if(embedded)WikiEvents::ApplyDiscovery(chosen,data.events);
            if(chosen.verified)WikiEvents::StoreSnapshot(destination,chosen,now-300);
        }
        WikiConsumers::MergeFacts(destination,data.rotations,now);
        VaultObjectiveFacts::Merge(destination,data.vault,WikiAcquisition::Qualification::Partial,now);
        if(data.coverage.scalesCompleteAt)WikiConsumers::Mark(destination,Scales,{data.coverage.scalesCompleteAt,0});
        cancel.Checkpoint();write.Commit();
    });
}
}
