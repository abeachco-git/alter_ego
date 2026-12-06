#include "WikiEventStore.h"
#include "PublicCatalogCache.h"
#include <algorithm>
#include <stdexcept>
#include <limits>
#include <tuple>

namespace AlterEgo::WikiEvents {
namespace {
void Require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
const PhaseIdentity& Identity(const std::string& label){
    for(const auto& phase:PhaseIdentities)if(label==phase.label)return phase;
    throw std::runtime_error("Unknown Wiki event phase");
}
template<class T> void Bind(Database::Statement& q,int i,const std::optional<T>& v){
    if(v)q.Bind(i,*v);else q.BindNull(i);
}
std::optional<std::string> Text(Database::Statement& q,int i){
    return q.IsNull(i)?std::nullopt:std::optional<std::string>(q.Text(i));
}
std::optional<int64_t> Integer(Database::Statement& q,int i){
    return q.IsNull(i)?std::nullopt:std::optional<int64_t>(q.Integer(i));
}
bool AllEmbedded(const Snapshot& value){
    return std::all_of(value.evidence.begin(),value.evidence.end(),[](const auto& row){return row.second.embedded;});
}
void ValidateEvidence(const std::string& label,const PhaseEvidence& e,int64_t maximumStamp){
    const auto& phase=Identity(label);
    Require(e.group==phase.group&&e.name==phase.name&&e.source==SourcePage,
            "Unexpected Wiki phase source identity");
    Require(Untrusted::DisplayText(e.segment,false,128)&&Untrusted::DisplayText(e.kind,false,128),
            "Invalid Wiki phase metadata");
    Require(e.verified>0&&e.verified<=maximumStamp&&(!e.revision||*e.revision>0),
            "Invalid Wiki phase observation time or revision");
    Require(bool(e.chatlink)==bool(e.location)&&(!e.chatlink||DecodeLocation(*e.chatlink)==e.location),
            "Invalid Wiki phase location identity");
    Require((e.chatlink&&e.destinationVerified>0&&e.destinationVerified<=maximumStamp&&
        Untrusted::DisplayText(e.destinationSegment,false,128)&&(!e.destinationRevision||*e.destinationRevision>0))||
        (!e.chatlink&&!e.destinationVerified&&!e.destinationRevision&&e.destinationSegment.empty()),
        "Invalid independent Wiki destination evidence");
    if(e.geography){
        const auto& g=*e.geography;
        Require(e.location&&g.map>=0&&(g.kind=="poi"||g.kind=="heart")&&
                g.observedUs>0&&g.observedUs/1000000<=maximumStamp,"Invalid independent geography evidence");
        for(const auto& v:{g.name,g.type,g.mapName})
            Require(!v||Untrusted::DisplayText(*v,false,8192),"Invalid geography display text");
    }
}
void CopyDestination(PhaseEvidence& target,const PhaseEvidence& source){
    target.chatlink=source.chatlink;target.location=source.location;
    target.destinationVerified=source.destinationVerified;target.destinationSegment=source.destinationSegment;
    target.destinationRevision=source.destinationRevision;target.destinationEmbedded=source.destinationEmbedded;
    target.geography=source.geography;
}
bool HasDestinationSchema(Database::Connection& db){
    return db.Scalar("SELECT count(*) FROM sqlite_schema WHERE type='table' AND name='wiki_event_destination_evidence'")!=0;
}
}
void Validate(const Timers& timers){
    Require(timers.size()==sizeof(PhaseIdentities)/sizeof(PhaseIdentities[0]),"Incomplete event timer coverage");
    for(const auto& phase:PhaseIdentities){
        const auto& starts=timers.at(phase.label);
        Require(!starts.empty()&&starts.front()>=0&&starts.back()<1440&&
            std::is_sorted(starts.begin(),starts.end())&&
            std::adjacent_find(starts.begin(),starts.end())==starts.end(),"Invalid event start times");
    }
}
void ValidateSnapshot(const Snapshot& value,int64_t maximumStamp){
    Validate(value.timers);
    Require(value.evidence.size()==value.timers.size()&&value.verified>0&&value.observed>=value.verified&&
        value.observed<=maximumStamp&&value.attempt>=0&&value.attempt<=maximumStamp&&
        (!value.complete||value.observed==value.verified),"Invalid Wiki event observation coverage");
    for(const auto& [label,e]:value.evidence){
        Require(value.timers.count(label)==1&&e.verified>=value.verified&&e.verified<=value.observed&&
            e.destinationVerified<=value.observed,"Mismatched Wiki phase observation");
        ValidateEvidence(label,e,maximumStamp);
    }
    Require(value.embedded==AllEmbedded(value),"Mismatched Wiki snapshot origin");
}
PhaseEvidence BaselineEvidence(const PhaseIdentity& phase,int64_t stamp,const std::string& link){
    PhaseEvidence e;e.group=phase.group;e.name=phase.name;e.verified=stamp;
    if(auto id=DecodeLocation(link)){e.chatlink=link;e.location=id;e.destinationVerified=stamp;}
    return e;
}
Snapshot Select(const Snapshot& baseline,const Snapshot& cached,bool preferCachedOnTie){
    auto out=baseline;
    out.attempt=std::max(baseline.attempt,cached.attempt);
    if(!cached.verified)return out;
    for(const auto& [label,e]:cached.evidence){
        const auto old=out.evidence.at(label);
        auto& selected=out.evidence.at(label);
        if(e.verified>old.verified||(preferCachedOnTie&&e.verified==old.verified&&
            (!cached.legacy||!e.embedded||cached.timers.at(label)!=out.timers.at(label)))){
            selected=e;out.timers[label]=cached.timers.at(label);
        }
        const auto& destination=e.destinationVerified>old.destinationVerified||
            (preferCachedOnTie&&e.destinationVerified==old.destinationVerified&&!e.destinationEmbedded)?e:old;
        CopyDestination(selected,destination);
        if(e.chatlink==selected.chatlink&&e.geography&&
           (!selected.geography||e.geography->observedUs>selected.geography->observedUs))selected.geography=e.geography;
        if(old.chatlink==selected.chatlink&&old.geography&&
           (!selected.geography||old.geography->observedUs>selected.geography->observedUs))selected.geography=old.geography;
    }
    out.verified=std::max(baseline.verified,cached.verified);
    out.observed=std::max(baseline.observed,cached.observed);
    out.complete=(out.observed==out.verified);
    out.embedded=AllEmbedded(out);out.legacy=false;
    return out;
}
Snapshot Merge(const Snapshot& prior,const EventProjection& projection,int64_t stamp){
    if(stamp<=prior.observed||(projection.phases.empty()&&projection.discovered.empty()))return prior;
    auto out=prior;
    for(const auto& [label,p]:projection.phases){
        auto& e=out.evidence.at(label);
        if(stamp<=e.verified)continue;
        auto previous=e;
        e=PhaseEvidence{};e.group=p.group;e.name=p.name;e.segment=p.segment;e.kind=p.kind;
        e.verified=stamp;e.embedded=false;e.revision=projection.revision;
        CopyDestination(e,previous);
        out.timers[label]=p.starts;
    }
    // Destination facts remain useful even if the source schedule is unsupported.
    for(const auto& phase:PhaseIdentities){
        const auto* match=QualifiedDestination(projection,phase);
        if(!match)continue;
        auto& e=out.evidence.at(phase.label);
        if(stamp<=e.destinationVerified)continue;
        if(e.chatlink!=match->chatlink)e.geography.reset();
        e.chatlink=match->chatlink;e.location=match->location;e.destinationVerified=stamp;
        e.destinationSegment=match->segment;e.destinationRevision=projection.revision;e.destinationEmbedded=false;
    }
    out.observed=stamp;
    out.complete=projection.complete&&projection.phases.size()==out.timers.size();
    if(out.complete)out.verified=stamp;
    out.embedded=AllEmbedded(out);out.legacy=false;
    ValidateSnapshot(out,std::max(stamp,out.attempt)+300);
    return out;
}
Snapshot ReadStored(Database::Connection& db,int64_t now){
    Snapshot out;
    out.attempt=PublicCatalog::Fresh(db,AttemptDataset);
    out.verified=PublicCatalog::Fresh(db,Dataset);
    if(!out.verified)return out;
    auto q=db.Prepare("SELECT label,minute FROM wiki_event_starts ORDER BY label,minute");
    while(q.Step()){
        const auto minute=q.Integer(1);Require(minute>=0&&minute<1440,"Invalid cached Wiki minute");
        out.timers[q.Text(0)].push_back(static_cast<int>(minute));
    }
    Validate(out.timers);
    auto origin=db.Prepare("SELECT embedded FROM wiki_event_snapshot WHERE singleton=1");
    Require(origin.Step(),"Missing Wiki snapshot origin");
    const auto embedded=origin.Integer(0);Require(embedded==0||embedded==1,"Invalid Wiki snapshot origin");
    out.embedded=embedded==1;
    auto observation=db.Prepare("SELECT singleton,observed_at,complete FROM wiki_event_observation");
    auto rows=db.Prepare("SELECT label,source_group,source_name,segment,schedule_kind,source_url,verified_at,embedded,revision,chat_link,location_id,geo_map,geo_kind,geo_name,geo_type,geo_map_name,geo_observed_us FROM wiki_event_phase_evidence");
    if(!observation.Step()){
        Require(!rows.Step(),"Wiki metadata without observation coverage");
        // Additive compatibility with previously persisted timer-only evidence.
        // Never invent a location, source segment, or a later verification time.
        out.observed=out.verified;out.legacy=true;
        for(const auto& phase:PhaseIdentities){
            auto e=BaselineEvidence(phase,out.verified);e.embedded=out.embedded;
            out.evidence.emplace(phase.label,std::move(e));
        }
    }else{
        Require(observation.Integer(0)==1,"Invalid Wiki observation identity");
        out.observed=observation.Integer(1);const auto complete=observation.Integer(2);
        Require((complete==0||complete==1)&&!observation.Step(),"Invalid Wiki observation coverage");
        out.complete=complete==1;
        while(rows.Step()){
            PhaseEvidence e;e.group=rows.Text(1);e.name=rows.Text(2);e.segment=rows.Text(3);
            e.kind=rows.Text(4);e.source=rows.Text(5);e.verified=rows.Integer(6);
            const auto phaseEmbedded=rows.Integer(7);Require(phaseEmbedded==0||phaseEmbedded==1,"Invalid phase origin");
            e.embedded=phaseEmbedded==1;e.revision=Integer(rows,8);e.chatlink=Text(rows,9);
            if(auto id=Integer(rows,10)){Require(*id>0&&*id<=0xffffff,"Invalid stored location ID");e.location=static_cast<uint32_t>(*id);}
            if(auto map=Integer(rows,11)){
                Geography::QualifiedLocation geo;geo.map=*map;geo.kind=rows.Text(12);geo.name=Text(rows,13);
                geo.type=Text(rows,14);geo.mapName=Text(rows,15);geo.observedUs=rows.Integer(16);e.geography=std::move(geo);
            }else for(int i=12;i<=16;++i)Require(rows.IsNull(i),"Geography fields without qualified map");
            Require(out.evidence.emplace(rows.Text(0),std::move(e)).second,"Duplicate Wiki phase evidence");
        }
    }
    const bool independentDestinations=HasDestinationSchema(db);
    if(independentDestinations){
        auto facts=db.Prepare("SELECT label,observed_at,segment,revision,embedded FROM wiki_event_destination_evidence");
        while(facts.Step()){
            auto& e=out.evidence.at(facts.Text(0));
            Require(e.chatlink&&!e.destinationVerified,"Invalid independent destination row");
            e.destinationVerified=facts.Integer(1);e.destinationSegment=facts.Text(2);
            e.destinationRevision=Integer(facts,3);
            const auto origin=facts.Integer(4);Require(origin==0||origin==1,"Invalid destination origin");
            e.destinationEmbedded=origin==1;
        }
    }
    // Older exact layouts had a single observation age for both fields.
    for(auto& [label,e]:out.evidence){
        (void)label;
        if(e.chatlink&&!e.destinationVerified){
            Require(!independentDestinations,"Missing independent destination evidence");
            e.destinationVerified=e.verified;e.destinationSegment=e.segment;
            e.destinationRevision=e.revision;e.destinationEmbedded=e.embedded;
        }
    }
    ValidateSnapshot(out,now+300);
    return out;
}
void StoreSnapshot(Database::Connection& db,const Snapshot& s,int64_t now){
    ValidateSnapshot(s,now+300);
    Require(s.verified>=PublicCatalog::Fresh(db,Dataset),"Older Wiki complete observation");
    Require(s.observed>=db.Scalar("SELECT coalesce(max(observed_at),0) FROM wiki_event_observation"),"Older Wiki observation");
    {
        auto old=db.Prepare("SELECT label,verified_at FROM wiki_event_phase_evidence");
        while(old.Step())Require(s.evidence.at(old.Text(0)).verified>=old.Integer(1),"Older Wiki phase observation");
    }
    {
        auto old=db.Prepare("SELECT label,observed_at FROM wiki_event_destination_evidence");
        while(old.Step())Require(s.evidence.at(old.Text(0)).destinationVerified>=old.Integer(1),"Older Wiki destination observation");
    }
    db.Exec("DELETE FROM wiki_event_destination_evidence");
    db.Exec("DELETE FROM wiki_event_starts");
    db.Exec("DELETE FROM wiki_event_phase_evidence");
    auto put=db.Prepare("INSERT INTO wiki_event_starts VALUES(?,?)");
    auto row=db.Prepare("INSERT INTO wiki_event_phase_evidence VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)");
    auto destination=db.Prepare("INSERT INTO wiki_event_destination_evidence VALUES(?,?,?,?,?)");
    for(const auto& [label,starts]:s.timers){
        for(auto minute:starts){put.Bind(1,label);put.Bind(2,minute);put.Execute();put.Reset();}
        const auto& e=s.evidence.at(label);
        row.Bind(1,label);row.Bind(2,e.group);row.Bind(3,e.name);row.Bind(4,e.segment);row.Bind(5,e.kind);
        row.Bind(6,e.source);row.Bind(7,e.verified);row.Bind(8,e.embedded?1:0);
        Bind(row,9,e.revision);Bind(row,10,e.chatlink);Bind(row,11,e.location);
        if(e.geography){
            const auto& g=*e.geography;
            row.Bind(12,g.map);row.Bind(13,g.kind);Bind(row,14,g.name);Bind(row,15,g.type);
            Bind(row,16,g.mapName);row.Bind(17,g.observedUs);
        }else for(int i=12;i<=17;++i)row.BindNull(i);
        row.Execute();row.Reset();
        if(e.chatlink){
            destination.Bind(1,label);destination.Bind(2,e.destinationVerified);destination.Bind(3,e.destinationSegment);
            Bind(destination,4,e.destinationRevision);destination.Bind(5,e.destinationEmbedded?1:0);
            destination.Execute();destination.Reset();
        }
    }
    auto origin=db.Prepare("INSERT INTO wiki_event_snapshot VALUES(1,?) ON CONFLICT(singleton) DO UPDATE SET embedded=excluded.embedded");
    origin.Bind(1,s.embedded?1:0);origin.Execute();
    auto observation=db.Prepare("INSERT INTO wiki_event_observation VALUES(1,?,?) ON CONFLICT(singleton) DO UPDATE SET observed_at=excluded.observed_at,complete=excluded.complete");
    observation.Bind(1,s.observed);observation.Bind(2,s.complete?1:0);observation.Execute();
    PublicCatalog::Mark(db,Dataset,s.verified);
}
void MergeDiscovery(Database::Connection& db,const std::vector<DiscoveryEvidence>& observations){
    auto identity=db.Prepare("INSERT INTO wiki_event_discovery(source_group,segment,source_name,observed_at,revision) VALUES(?,?,?,?,?) ON CONFLICT(source_group,segment,source_name) DO UPDATE SET observed_at=excluded.observed_at,revision=excluded.revision WHERE excluded.observed_at>wiki_event_discovery.observed_at");
    auto category=db.Prepare("UPDATE wiki_event_discovery SET category=?,category_at=? WHERE source_group=? AND segment=? AND source_name=? AND category_at<?");
    auto scheduleAge=db.Prepare("SELECT schedule_at FROM wiki_event_discovery WHERE source_group=? AND segment=? AND source_name=?");
    auto schedule=db.Prepare("UPDATE wiki_event_discovery SET schedule_kind=?,schedule_at=?,schedule_revision=? WHERE source_group=? AND segment=? AND source_name=?");
    auto erase=db.Prepare("DELETE FROM wiki_event_discovery_start WHERE source_group=? AND segment=? AND source_name=?");
    auto start=db.Prepare("INSERT INTO wiki_event_discovery_start VALUES(?,?,?,?)");
    auto destination=db.Prepare("UPDATE wiki_event_discovery SET chat_link=?,location_id=?,destination_at=?,destination_revision=? WHERE source_group=? AND segment=? AND source_name=? AND destination_at<?");
    for(const auto& row:observations){
        const auto& e=row.fact;
        Require(!e.group.empty()&&!e.segment.empty()&&!e.name.empty()&&Untrusted::DisplayText(e.group,false,128)&&
            Untrusted::DisplayText(e.segment,false,128)&&Untrusted::DisplayText(e.name,false,512),"Invalid discovered identity");
        auto key=[&](Database::Statement& q,int first){q.Bind(first,e.group);q.Bind(first+1,e.segment);q.Bind(first+2,e.name);};
        key(identity,1);identity.Bind(4,row.observed);Bind(identity,5,row.revision);identity.Execute();identity.Reset();
        if(!e.category.empty()&&Untrusted::DisplayText(e.category,false,128)){
            category.Bind(1,e.category);category.Bind(2,row.categoryAt);key(category,3);category.Bind(6,row.categoryAt);category.Execute();category.Reset();
        }
        if(!e.starts.empty()){
            Require((e.kind=="daily_cycle"||e.kind=="daily_sequence")&&e.starts.front()>=0&&e.starts.back()<1440&&
                std::is_sorted(e.starts.begin(),e.starts.end())&&std::adjacent_find(e.starts.begin(),e.starts.end())==e.starts.end(),
                "Invalid discovered schedule");
            key(scheduleAge,1);Require(scheduleAge.Step(),"Missing discovered identity");
            const auto age=scheduleAge.Integer(0);scheduleAge.Reset();
            if(row.scheduleAt>age){
                schedule.Bind(1,e.kind);schedule.Bind(2,row.scheduleAt);Bind(schedule,3,row.scheduleRevision);key(schedule,4);schedule.Execute();schedule.Reset();
                key(erase,1);erase.Execute();erase.Reset();
                for(auto minute:e.starts){key(start,1);start.Bind(4,minute);start.Execute();start.Reset();}
            }
        }
        if(e.chatlink&&e.location&&DecodeLocation(*e.chatlink)==e.location){
            destination.Bind(1,*e.chatlink);destination.Bind(2,*e.location);destination.Bind(3,row.destinationAt);
            Bind(destination,4,row.destinationRevision);key(destination,5);destination.Bind(8,row.destinationAt);destination.Execute();destination.Reset();
        }
    }
}
void StoreDiscovery(Database::Connection& db,const EventProjection& projection,int64_t stamp){
    Require(stamp>0&&(!projection.revision||*projection.revision>0),"Invalid discovery observation");
    std::vector<DiscoveryEvidence> rows;
    for(const auto& e:projection.discovered){
        rows.push_back({e,stamp,e.category.empty()?0:stamp,e.starts.empty()?0:stamp,
            e.chatlink?stamp:0,projection.revision,e.starts.empty()?std::nullopt:projection.revision,
            e.chatlink?projection.revision:std::nullopt});
    }
    MergeDiscovery(db,rows);
}
std::vector<DiscoveryEvidence> ReadDiscovery(Database::Connection& db,int64_t maximumStamp){
    std::vector<DiscoveryEvidence> out;
    auto rows=db.Prepare("SELECT source_group,segment,source_name,observed_at,revision,category,category_at,"
        "schedule_kind,schedule_at,schedule_revision,chat_link,location_id,destination_at,destination_revision "
        "FROM wiki_event_discovery ORDER BY source_group,segment,source_name");
    auto starts=db.Prepare("SELECT minute FROM wiki_event_discovery_start WHERE source_group=? AND segment=? AND source_name=? ORDER BY minute");
    while(rows.Step()){
        Require(out.size()<4096,"Excessive Wiki event discovery rows");
        DiscoveryEvidence row;
        auto& e=row.fact;
        e.group=rows.Text(0);e.segment=rows.Text(1);e.name=rows.Text(2);row.observed=rows.Integer(3);
        row.revision=Integer(rows,4);e.category=rows.Text(5);row.categoryAt=rows.Integer(6);
        e.kind=rows.Text(7);row.scheduleAt=rows.Integer(8);row.scheduleRevision=Integer(rows,9);
        e.chatlink=Text(rows,10);row.destinationAt=rows.Integer(12);row.destinationRevision=Integer(rows,13);
        if(const auto location=Integer(rows,11)){
            Require(*location>0&&*location<=0xffffff,"Invalid discovered destination");
            e.location=static_cast<uint32_t>(*location);
        }
        Require(!e.group.empty()&&!e.segment.empty()&&!e.name.empty()&&Untrusted::DisplayText(e.group,false,128)&&
            Untrusted::DisplayText(e.segment,false,128)&&Untrusted::DisplayText(e.name,false,512)&&row.observed>0&&row.observed<=maximumStamp,
            "Invalid discovered event identity or age");
        for(const auto age:{row.categoryAt,row.scheduleAt,row.destinationAt})
            Require(age>=0&&age<=row.observed,"Invalid discovered field age");
        for(const auto revision:{row.revision,row.scheduleRevision,row.destinationRevision})
            Require(!revision||*revision>0,"Invalid discovered revision");
        Require(row.categoryAt?Untrusted::DisplayText(e.category,false,128):e.category.empty(),"Invalid discovered category");
        starts.Bind(1,e.group);starts.Bind(2,e.segment);starts.Bind(3,e.name);
        while(starts.Step())e.starts.push_back(static_cast<int>(starts.Integer(0)));
        starts.Reset();
        Require(row.scheduleAt?(!e.starts.empty()&&(e.kind=="daily_cycle"||e.kind=="daily_sequence")):
            (e.starts.empty()&&e.kind.empty()&&!row.scheduleRevision),"Invalid discovered schedule");
        Require(row.destinationAt?(e.chatlink&&e.location&&DecodeLocation(*e.chatlink)==e.location):
            (!e.chatlink&&!e.location&&!row.destinationRevision),"Invalid discovered link");
        out.push_back(std::move(row));
    }
    return out;
}
Snapshot CompleteSnapshot(const EventProjection& projection,int64_t stamp){
    Snapshot out;
    if(!projection.complete||projection.phases.size()!=std::size(PhaseIdentities))return out;
    out.timers=projection.Starts();
    out.verified=out.observed=stamp;
    out.embedded=false;
    for(const auto& phase:PhaseIdentities){
        const auto& fact=projection.phases.at(phase.label);
        PhaseEvidence e;
        e.group=fact.group;e.name=fact.name;e.segment=fact.segment;e.kind=fact.kind;
        e.verified=stamp;e.embedded=false;e.revision=projection.revision;
        if(const auto* location=QualifiedDestination(projection,phase)){
            e.chatlink=location->chatlink;e.location=location->location;e.destinationVerified=stamp;
            e.destinationSegment=location->segment;e.destinationRevision=projection.revision;e.destinationEmbedded=false;
        }
        out.evidence.emplace(phase.label,std::move(e));
    }
    ValidateSnapshot(out,stamp);
    return out;
}
void ApplyDiscovery(Snapshot& snapshot,const std::vector<DiscoveryEvidence>& rows){
    for(const auto& phase:PhaseIdentities){
        const DiscoveryEvidence* match=nullptr;
        for(const auto& row:rows){
            if(row.fact.group!=phase.group||row.fact.name!=phase.name)continue;
            if(match){match=nullptr;break;}
            match=&row;
        }
        if(!match)continue;
        auto& e=snapshot.evidence.at(phase.label);
        const auto& fact=match->fact;
        if(match->scheduleAt>e.verified){
            snapshot.timers[phase.label]=fact.starts;
            e.verified=match->scheduleAt;e.segment=fact.segment;e.kind=fact.kind;
            e.revision=match->scheduleRevision;e.embedded=false;
            snapshot.observed=std::max(snapshot.observed,e.verified);
        }
        if(match->destinationAt>e.destinationVerified){
            if(e.chatlink!=fact.chatlink)e.geography.reset();
            e.chatlink=fact.chatlink;e.location=fact.location;e.destinationVerified=match->destinationAt;
            e.destinationSegment=fact.segment;e.destinationRevision=match->destinationRevision;e.destinationEmbedded=false;
            snapshot.observed=std::max(snapshot.observed,e.destinationVerified);
        }
    }
    snapshot.complete=snapshot.verified==snapshot.observed;
    snapshot.embedded=AllEmbedded(snapshot);
}
bool QualifyLocations(Database::Connection& db,Snapshot& value){
    bool changed=false;
    const auto maximumStamp=PublicCatalog::Now()+300;
    using Key=std::pair<uint32_t,std::string>;
    std::map<Key,Geography::LocationResolution> resolved;
    Database::Transaction read(db,Database::Transaction::Mode::Read);
    for(const auto& entry:value.evidence){
        const auto& e=entry.second;
        if(!e.location||!e.chatlink)continue;
        const Key key{*e.location,*e.chatlink};
        if(!resolved.count(key))resolved.emplace(key,Geography::ResolveLocation(db,key.first,key.second));
    }
    read.Commit();
    for(auto& [label,e]:value.evidence){
        (void)label;
        if(!e.location||!e.chatlink)continue;
        const auto& result=resolved.at({*e.location,*e.chatlink});
        if(result.ambiguous)continue; // unresolved evidence cannot erase a prior exact mapping
        if(result.fact&&result.fact->observedUs/1000000<=maximumStamp&&(!e.geography||result.fact->observedUs>=e.geography->observedUs)&&e.geography!=result.fact){
            e.geography=result.fact;changed=true;
        }
    }
    return changed;
}
}
