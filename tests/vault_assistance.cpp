#include "../src/VaultAssistance.h"
#include "../src/EventReminderPersistence.h"
#include "../src/WindowAttentionCore.h"
#include "../src/VaultObjectiveFacts.h"
#include <cassert>
#include <algorithm>
int case_vault_assistance(int, char**) {
    using namespace AlterEgo::VaultAssist;
    namespace F=AlterEgo::VaultObjectiveFacts;
    assert(F::Description(0,"PvE","Defeat 10 Enemies in the Castora Region",10)=="Requires the Visions of Eternity expansion.");
    assert(F::Description(1,"PvE","Defeat 10 Enemies in the Castora Region",10).empty());
    assert(F::Description(0,"WvW","Defeat 10 Enemies in the Castora Region",10).empty());
    assert(F::Description(0,"PvE","Defeat 10 Enemies in the Castora Region",50).empty());
    // Unknown reward is not a zero reward. Exact context can resolve an
    // independent description, but conflicting reward variants cannot.
    assert(F::Description(0,"PvE","Defeat 10 Enemies in the Castora Region",std::nullopt)==
        "Requires the Visions of Eternity expansion.");
    assert(F::Description(0,"PvE","Defeat 10 Enemies in the Castora Region",0).empty());
    F::Snapshot facts{
        {0,"PvE","Test objective",10,"End of Dragons",0,1,0,true},
        {0,"PvE","Test objective",20,"End of Dragons",0,1,0,true}};
    assert(F::Description(facts,0,"PvE","Test objective",std::nullopt)=="Requires the End of Dragons expansion.");
    facts.back().expansion="Janthir Wilds";
    assert(F::Description(facts,0,"PvE","Test objective",std::nullopt).empty());
    assert(F::Description(facts,0,"PvE","Test objective",20)=="Requires the Janthir Wilds expansion.");
    facts.push_back({0,"PvE","Test objective",30,"Path of Fire",42,1,1,false});
    facts.push_back({0,"PvE","Test objective",40,"Heart of Thorns",43,1,1,false});
    // A different unkeyed reward variant remains plausible even with an ID.
    assert(F::Description(facts,0,"PvE","Test objective",std::nullopt,42).empty());
    facts.erase(facts.begin(),facts.begin()+2);
    // Other exact IDs are not candidates for this objective.
    assert(F::Description(facts,0,"PvE","Test objective",std::nullopt,42)=="Requires the Path of Fire expansion.");
    facts.push_back({0,"PvE","Test objective",30,"End of Dragons",0,1,0,true});
    assert(F::Description(facts,0,"PvE","Test objective",std::nullopt,42)=="Requires the Path of Fire expansion.");
    assert(F::Description(facts,1,"PvE","Test objective",std::nullopt,42).empty());
    assert(F::Description(facts,0,"WvW","Test objective",std::nullopt,42).empty());
    facts.push_back({0,"PvE","Test objective",50,"Janthir Wilds",42,1,1,false});
    assert(F::Description(facts,0,"PvE","Test objective",std::nullopt,42).empty());
    assert(F::Description(facts,0,"PvE","Test objective",30,42)=="Requires the Path of Fire expansion.");
    auto a = Match("Complete 3 Events","PvE");
    assert(std::any_of(a.begin(), a.end(), [](const auto& option) { return option.link == "[&BL8MAAA=]"; }));
    assert(std::any_of(a.begin(), a.end(), [](const auto& option) { return option.link == "[&BP8MAAA=]"; }));
    assert(Match("Complete 3 Events","WvW").empty());
    a=Match("Defeat the Fire Elemental World Boss or Complete 10 Events in Metrica Province","PvE");
    assert(a.size()==1&&a[0].link=="[&BEcAAAA=]");
    a=Match("Defeat the Claw of Jormag World Boss","PvE");
    assert(a.size()==1&&a[0].link=="[&BHoCAAA=]");
    a=Match("Defeat the Svanir Shaman Chief World Boss","PvE");
    assert(a.size()==1&&a[0].link=="[&BMIDAAA=]");
    for(const auto& phase:AlterEgo::WikiEvents::Phases){
        const auto options=ResolveOptions({{phase.label,"","incorrect duplicate",""}},
            AlterEgo::WikiEvents::Embedded());
        const auto& fallback=AlterEgo::WikiEvents::StaticApproaches().at(phase.label);
        const std::string expected=*phase.chatlink?phase.chatlink:fallback.chatlink.value_or("incorrect duplicate");
        assert(options.size()==1&&options[0].link==expected);
    }
    a=Meta("cantha");
    assert(a[3].link=="[&BKIMAAA=]");
    a=Meta("castora");
    assert(a[2].link=="[&BPwPAAA=]");
    const auto rifts=Match("Participate in 1 Rift Hunt Event","PvE");
    assert(rifts.size()==1&&rifts.front().label=="Weekly Rift Hunting"&&!rifts.front().note.empty());
    assert(!HasSuggestedLocations(rifts));
    assert(HasSuggestedLocations(a));
    assert(!HasSuggestedLocations({}));
    assert(HasSuggestedLocations({{"Map only","A map","","Guidance"}}));
    assert(Match("Salvage 10 Items","PvE").empty());
    assert(Match("Complete 10 Events in Queensdale","PvE").empty());
    assert(!Match("Gather 25 Crafting Resources","PvE").empty());
    a = Match("Complete 1 Event in Cantha","PvE");
    assert(!a.empty());
    for (const auto& option : a) assert(option.map != "The Silverwastes");
    assert(Match("Complete a Renown Heart in Janthir","PvE").empty());
    a = Match("Defeat the Inquest Golem Mark II World Boss or Complete 10 Events in Mount Maelstrom","PvE");
    assert(a.size() == 1);
    assert(NextSeconds(a[0], 119 * 60 + 30) == 30);
    assert(NextSeconds(a[0], 120 * 60) == 0);
    assert(NextSeconds(a[0], 120 * 60 + 1) == 179 * 60 + 59);
    a = Match("Complete a Meta-Event or Events in Cantha or 15 Events in Maguuma Jungle","PvE");
    assert(!a.empty());
    Sort(a, 119 * 60);
    assert(a[0].label == "Kaineng Blackout");
    assert(NextSeconds(a.back(),0) == -1);
    a = Match("Defeat Tequatl the Sunless or Complete Events in Sparkfly Fen","PvE");
    assert(NextSeconds(a[0], 23 * 3600) == 3600);
    a = Meta("castora");
    auto event = std::find_if(a.begin(),a.end(),[](const auto& d){return d.label=="Shackles of the Ancients";});
    assert(event!=a.end() && NextSeconds(*event,70*60)==5*60);
    assert(NextSeconds(a.back(),119*60)==60);
    namespace W=AlterEgo::WikiEvents;
    W::Json raw={{"events",W::Json::object()}};
    for(const auto& p:W::Phases){
        auto& group=raw["events"][p.group];
        if(group.is_null()){
            group={{"segments",W::Json::object()},{"sequences",{{"partial",W::Json::array()},{"pattern",W::Json::array()}}}};
        }
        const int id=static_cast<int>(group["segments"].size())+1;
        group["segments"][std::to_string(id)]={{"name",p.name}};
        group["sequences"]["pattern"].push_back({{"r",id},{"d",1}});
    }
    for(auto& group:raw["events"]){
        auto& pattern=group["sequences"]["pattern"];
        group["segments"]["0"]={{"name",""}};
        const int used=static_cast<int>(pattern.size());
        pattern.push_back({{"r",0},{"d",120-used}});
    }
    for(int i=0;raw["events"].size()<40;++i)raw["events"]["unused"+std::to_string(i)]=W::Json::object();
    raw["events"]["voe-eg"]["sequences"]["partial"]=W::Json::array({{{"r",0},{"d",75}}});
    auto& fire=raw["events"]["core-wb"]["segments"];
    for(auto& row:fire)if(row.is_object()&&row.value("name",std::string{})=="Fire Elemental")
        row["chatlink"]="[&BEcAAAA=]";
    raw["events"]["day-night"]["category"]="Core Tyria";
    raw["events"]["day-night"]["segments"]["1"]={{"name","Day"},{"chatlink","[&BEcAAAA=]"}};
    auto projection=W::Interpret(raw);
    assert(projection.phases.count("Day")==0);
    const auto found=std::find_if(projection.discovered.begin(),projection.discovered.end(),[](const auto& e){return e.group=="day-night";});
    assert(found!=projection.discovered.end()&&found->name=="Day"&&found->starts.empty()&&found->location==71);
    assert(projection.complete&&projection.phases.at("Fire Elemental").location==71);
    assert(projection.phases.at("Fire Elemental").chatlink=="[&BEcAAAA=]");
    assert(!projection.phases.at("Megadestroyer").chatlink);
    auto duplicate=raw;
    duplicate["events"]["core-wb"]["segments"]["999"]={{"name","Fire Elemental"}};
    const auto ambiguous=W::Interpret(duplicate);
    assert(!ambiguous.complete&&ambiguous.phases.count("Fire Elemental")==0&&
        std::find(ambiguous.ambiguousLabels.begin(),ambiguous.ambiguousLabels.end(),"Fire Elemental")!=ambiguous.ambiguousLabels.end());
    auto malformed=raw;
    for(auto& row:malformed["events"]["core-wb"]["segments"])if(row.is_object()&&row.value("name",std::string{})=="Fire Elemental"){
        row["chatlink"]=W::Json::array({1,2});row["unknown_optional_field"]="new value";
    }
    const auto tolerant=W::Interpret(malformed);
    assert(tolerant.complete&&!tolerant.phases.at("Fire Elemental").chatlink&&
           tolerant.phases.at("Fire Elemental").starts==projection.phases.at("Fire Elemental").starts);
    assert(!W::DecodeLocation("[&BEcAAAB=]"));
    auto partial=raw;partial["events"].erase("voe-eg");
    auto retained=W::Interpret(partial);
    assert(!retained.complete&&retained.phases.count("Fire Elemental")==1&&
           retained.phases.count("Shackles of the Ancients")==0);
    auto parsed=W::Parse(raw);
    assert(parsed.at("Shackles of the Ancients")[0]==75);
    W::Json envelope={{"parse",{{"title","Widget:Event timer/data.json"},{"wikitext",{{"*",raw.dump()}}}}}};
    assert(W::ParseResponse(envelope.dump(),true)==parsed);
    assert(W::ParseResponse(raw.dump(),false)==parsed);
    const auto pinned=W::Get();
    auto modified=W::Merge(W::Embedded(),projection,W::Embedded().observed+1);W::Publish(modified);
    a=Meta("castora");assert(NextSeconds(a[2],70*60)==5*60);
    assert(a[2].evidenceNote.find("schedule verified separately")!=std::string::npos);
    assert(PlayerDetails(a[2]).find("schedule verified separately")==std::string::npos);
    const auto oldOptions=ResolveOptions(MetaRaw("castora"),*pinned);
    for(const auto& option:oldOptions){
        assert(option.starts==pinned->timers.at(option.label));
        assert(option.scheduleVerified==pinned->evidence.at(option.label).verified);
    }
    for(const auto& option:a)assert(option.starts==modified.timers.at(option.label));
    a=Match("Complete a Meta-Event or Events in Cantha","PvE");
    for(const auto& option:a){
        const auto it=modified.timers.find(option.label);
        if(it!=modified.timers.end())assert(option.starts==it->second);
    }
    W::Publish(W::Embedded());
    raw["events"]["voe-eg"]["sequences"]["pattern"][0]["d"]=0;
    bool rejected=false;try{(void)W::Parse(raw);}catch(...){rejected=true;}
    assert(rejected);
    Destination detail{"Event","Map","link","Arrive early."};
    detail.destinationName="Example Waypoint";
    detail.evidenceNote="Qualified waypoint. Schedule verified separately.";
    assert(PlayerDetails(detail)=="Example Waypoint. Arrive early.");
    assert(CopyHint(detail)=="Copy chat link: Example Waypoint");
    detail.note="Example Waypoint.";
    assert(PlayerDetails(detail)=="Example Waypoint.");
    detail.destinationWarning="Map marker, not a teleport waypoint.";
    assert(PlayerDetails(detail)=="Example Waypoint. Map marker, not a teleport waypoint.");
    detail.destinationName.clear();detail.note.clear();detail.destinationWarning.clear();
    assert(PlayerDetails(detail).empty()&&CopyHint(detail)=="Copy chat link");
    assert(Countdown(61) == "in 2m");
    assert(Countdown(0) == "Scheduled now");
    assert(Countdown(-1) == "Variable start");
    namespace R=AlterEgo::EventReminder;
    Destination scheduled{"Example event","Map","[&BEcAAAA=]","", -1,0,{120,240}};
    const int64_t start=7200,now=6000;
    assert(QualifiedReminderStart(scheduled,now)==0);
    scheduled.scheduleVerified=100;
    assert(QualifiedReminderStart(scheduled,now)==start);
    assert(QualifiedReminderStart(scheduled,start)==0);
    assert(QualifiedReminderStart(scheduled,start+1)==14400);
    auto bad=scheduled;bad.starts.clear();assert(!QualifiedReminderStart(bad,now));
    bad.starts={-1};assert(!QualifiedReminderStart(bad,now));
    R::State toggled;
    assert(SetReminder(toggled,scheduled,start,now,true));
    assert(!scheduled.waypointQualified&&toggled.Records().front().event.waypoint==scheduled.link);
    const auto revision=toggled.MutationRevision();
    assert(!SetReminder(toggled,scheduled,start,now,true)&&toggled.MutationRevision()==revision);
    assert(!SetReminder(toggled,scheduled,start,start+1,true));
    assert(!SetReminder(toggled,scheduled,start,start+1,false)&&toggled.Has(scheduled.label,start));
    assert(SetReminder(toggled,scheduled,start,now,false)&&toggled.Empty());
    assert(!SetReminder(toggled,bad,start,now,true));
    auto invalidLocation=scheduled;invalidLocation.link="not a location";
    assert(SetReminder(toggled,invalidLocation,start,now,true)&&toggled.Records().front().event.waypoint.empty());
    assert(SetReminder(toggled,invalidLocation,start,now,false));
    // A reminder written before the location-link fix can recover its exact
    // event's canonical chat link, without changing a recorded destination.
    const auto& embedded=W::Embedded();
    const auto fireOptions=ResolveOptions({{"Fire Elemental","","",""}},embedded);
    const auto& fireOption=fireOptions.front();
    const auto fireStart=QualifiedReminderStart(fireOption,now);
    assert(fireStart&&W::DecodeLocation(fireOption.link));
    R::State legacy;
    assert(legacy.Add({fireOption.label,fireOption.map,"",fireStart,fireOption.scheduleVerified},now));
    const auto legacyRevision=legacy.MutationRevision();
    legacy.Reconcile([&](R::Record& r){return RetainReminder(r,embedded);});
    assert(legacy.Records().front().event.waypoint==fireOption.link&&legacy.MutationRevision()!=legacyRevision);
    R::State recovered;
    assert(!R::Decode(recovered,R::Encode(legacy),now,0));
    assert(recovered.Records().front().event.waypoint==fireOption.link);
    const auto recoveredRevision=legacy.MutationRevision();
    legacy.Reconcile([&](R::Record& r){return RetainReminder(r,embedded);});
    assert(legacy.MutationRevision()==recoveredRevision);
    R::State reminders;int sounds=0;
    auto sound=[&]{++sounds;};auto silent=[]{};auto tick=[&](int64_t utc,int64_t mono){reminders.Tick(utc,mono,sound);};
    assert(reminders.Add({"Example event","Map","",start,100},now));
    assert(!reminders.Add({"Example event","Other map","",start,100},now));
    assert(!reminders.Add({"", "","",start,100},now));
    assert(!reminders.Add({"Expired","","",now,100},now));
    assert(!reminders.Add({"Unqualified","","",start,0},now));
    assert(!reminders.Add({"Invalid","","",start+1,100},now));
    assert(reminders.Add({"Example event","","",14400,100},now));
    assert(reminders.Add({"Other event","","",start,100},now));
    tick(start-601,0);assert(sounds==0);
    tick(start-600,1);assert(sounds==2);
    tick(start-599,2);assert(sounds==2);
    assert(reminders.Snooze("Example event",start,start-599,2,-5));
    tick(start-500,300);assert(sounds==2);
    tick(start-299,302);assert(sounds==4); // snooze expiry plus other visible event's urgent warning
    assert(!reminders.Snooze("Example event",start,start-299,302,-5));
    assert(!reminders.Snooze("Other event",start,start-300,302,-5));
    assert(reminders.Cancel("Other event",start));
    // Clock rollback cannot duplicate a previously delivered occurrence.
    tick(start-900,303);assert(sounds==4);
    tick(start,304);assert(reminders.Has("Example event",start));
    assert(reminders.Cancel("Example event",start));
    assert(reminders.Has("Example event",14400));
    assert(reminders.Add({"Immediate","","",start+60,100},start));
    reminders.Tick(start,305,silent);
    assert(reminders.Records().back().phase==R::Phase::Visible);
    reminders.DismissVisible(start);assert(!reminders.Has("Immediate",start+60));
    assert(reminders.Add({"Missed","","",start+60,100},start));
    tick(start+60,366);assert(sounds==4&&!reminders.Has("Missed",start+60));
    R::Record rec{{"Example event","","",14400,100}};
    assert(R::Retain(rec,101,{}));assert(rec.event.verified==100);
    assert(R::Retain(rec,99,{121}));assert(rec.event.verified==100);
    assert(R::Retain(rec,101,{240}));assert(rec.event.verified==101);
    assert(!R::Retain(rec,102,{241}));
    // Actual snapshot lookup preserves a pending reminder during absence and
    // invalidates only the positively corrected occurrence, before delivery.
    W::Snapshot correction;
    correction.timers["Example event"]={240};
    correction.evidence["Example event"].verified=101;
    reminders.Reconcile([&](R::Record& r){return RetainReminder(r,correction);});
    assert(reminders.Has("Example event",14400));
    correction.timers.clear();
    reminders.Reconcile([&](R::Record& r){return RetainReminder(r,correction);});
    assert(reminders.Has("Example event",14400));
    correction.timers["Example event"]={241};
    correction.evidence["Example event"].verified=102;
    reminders.Reconcile([&](R::Record& r){return RetainReminder(r,correction);});
    assert(reminders.Empty());
    assert(reminders.Add({"Failed audio","","",start+120,100},start));
    int attempts=0;
    auto failed=[&]{++attempts;return false;};
    reminders.Tick(start,400,failed);reminders.Tick(start+1,401,failed);
    assert(attempts==1&&reminders.Records().back().phase==R::Phase::Visible);
    assert(reminders.Add({"Future","","",start+1200,100},start));
    reminders.Shutdown();assert(reminders.Empty());
    assert(!reminders.Add({"New","","",start+120,100},start));
    reminders.StartSession();assert(reminders.Empty());
    assert(reminders.Add({"Fresh","","",start+720,100},start));
    reminders.Tick(start+120,0,silent);
    assert(reminders.Snooze("Fresh",start+720,start+120,0,-5));
    reminders.Tick(start+150,300,silent);
    assert(reminders.Snooze("Fresh",start+720,start+150,300,-5));
    reminders.Shutdown();assert(reminders.Empty());
    reminders.StartSession();
    const auto added=reminders.AddedRevision();
    assert(reminders.Add({"One","","",start+120,100},start));
    assert(reminders.AddedRevision()!=added);
    int sameSecond=0;
    auto deliver=[&]{++sameSecond;};
    reminders.Tick(start,10,deliver);reminders.Tick(start,10,deliver);
    assert(sameSecond==1);
    assert(reminders.Add({"Two","","",start+120,100},start));
    reminders.Tick(start,10,deliver);assert(sameSecond==2);
    reminders.Tick(start-1,10,deliver);assert(sameSecond==2);
    // Round trip the actual settings codec across independent process clocks.
    R::State before;assert(before.Add({"Pending","Map","[&BEcAAAA=]",start+1200,100},now));
    assert(before.Add({"Snoozed","","",start,100},now));
    assert(before.Add({"Visible","","",start,100},now));
    assert(before.Add({"Expired","","",start-540,100},now));
    before.Tick(start-599,10000,silent);
    assert(before.Snooze("Snoozed",start,start-599,10000,-5));
    const auto persisted=R::Encode(before);
    R::State after;assert(!R::Decode(after,persisted,start-500,7));
    assert(after.Has("Pending",start+1200)&&after.Has("Visible",start)&&after.Has("Expired",start-540));
    int resumed=0;auto resume=[&]{++resumed;};
    after.Tick(start-500,7,resume);assert(resumed==0);
    after.Tick(start-301,206,resume);assert(resumed==0);
    after.Tick(start-300,207,resume);assert(resumed==2); // visible plus snooze expiry
    assert(after.Cancel("Pending",start+1200));
    after.DismissVisible(start-299);assert(!after.Has("Visible",start)&&!after.Has("Snoozed",start));
    R::State cleared;assert(!R::Decode(cleared,R::Encode(after),start-299,0)&&!cleared.Has("Visible",start));
    cleared.Tick(start,300,silent);assert(cleared.Empty());
    R::State pending;assert(pending.Add({"Late","","",start,100},now));
    R::State late;assert(!R::Decode(late,R::Encode(pending),start-100,0));
    late.Tick(start-100,0,resume);assert(resumed==3);
    R::State elapsed;assert(!R::Decode(elapsed,persisted,start-200,0));
    elapsed.Tick(start-200,0,resume);assert(resumed==5); // one due warning and one elapsed snooze
    auto invalid=persisted;invalid[0]["start"]=-1;
    bool reminderRestoreRejected=false;try{R::Decode(elapsed,invalid,start-200,0);}catch(...){reminderRestoreRejected=true;}
    assert(reminderRestoreRejected&&elapsed.Has("Pending",start+1200));
    // Nonvisual delivery has no page or main-window dependency. Exercise
    // exact threshold, skipped frames, late admission, mute, failure, snooze,
    // rollback, persisted urgent delivery and explicit dismissal.
    {
        R::State warning;
        int count=0;
        auto play=[&]{++count;};
        assert(warning.Add({"Warning","","",start,100},now));
        warning.Tick(start-600,10,play);assert(count==1);
        warning.Tick(start-301,309,play);assert(count==1);
        warning.Tick(start-300,310,play);assert(count==2);
        warning.Tick(start-299,311,play);assert(count==2);
        warning.Tick(start-400,312,play);warning.Tick(start-300,412,play);assert(count==2);
        R::State restoredWarning;
        assert(!R::Decode(restoredWarning,R::Encode(warning),start-299,0));
        restoredWarning.Tick(start-299,0,play);assert(count==2);
        assert(restoredWarning.Records().front().urgentDelivered);
        restoredWarning.DismissVisible(start-299);restoredWarning.Tick(start-100,199,play);assert(count==2);
        R::State lateWarning;
        assert(lateWarning.Add({"Late warning","","",start,100},start-200));
        lateWarning.Tick(start-200,0,play);assert(count==3);
        lateWarning.Tick(start-199,1,play);assert(count==3);
        R::State skipped;
        assert(skipped.Add({"Skipped","","",start,100},now));
        skipped.Tick(start-600,0,play);
        skipped.Tick(start-250,350,play);assert(count==5);
        R::State muted;
        assert(muted.Add({"Muted","","",start,100},now));
        muted.Tick(start-600,0,silent);
        muted.Tick(start-300,300,silent);
        muted.Tick(start-299,301,play);assert(count==5);
        assert(muted.Records().front().urgentDelivered);
        R::State failedUrgent;
        assert(failedUrgent.Add({"Failure","","",start,100},now));
        failedUrgent.Tick(start-600,0,silent);
        int failedCalls=0;
        failedUrgent.Tick(start-300,300,[&]{++failedCalls;return false;});
        failedUrgent.Tick(start-299,301,[&]{++failedCalls;return false;});
        assert(failedCalls==1&&failedUrgent.Records().front().Visible());
        auto legacyWarning=R::Encode(warning);
        legacyWarning[0].erase("urgent_delivered");
        R::State oldWarning;
        assert(!R::Decode(oldWarning,legacyWarning,start-200,0));
        oldWarning.Tick(start-200,0,play);assert(count==6);
        oldWarning.Tick(start-199,1,play);assert(count==6);
    }
    // Auto alarm policy retains exact suppression across recurring events and
    // restart, while manual records and other accounts/periods are independent.
    {
        namespace A=AlterEgo::VaultAutoAlarm;
        R::State alarms;A::Policy policy;policy.enabled=true;
        A::Candidate c{{"Account","Named",42,0,start+86400},{"Named","Map","[&BEcAAAA=]",start,100}};
        assert(alarms.Add({"Manual","","",start,100},now));
        policy.Sync(alarms,{c},now);
        assert(alarms.Has("Named",start)&&alarms.Records().back().automaticAccount=="Account");
        policy.Sync(alarms,{c},now);assert(alarms.Records().size()==2);
        policy.SetSuppressed("Named",true);assert(alarms.Cancel("Named",start));
        c.event.start+=600;policy.Sync(alarms,{c},now);
        assert(!alarms.Has("Named",c.event.start)&&alarms.Has("Manual",start));
        A::Policy restored;
        assert(!R::DecodeAuto(restored,R::EncodeAuto(policy),now));
        restored.Sync(alarms,{c},now);assert(!alarms.Has("Named",c.event.start));
        restored.SetSuppressed("Named",false);restored.Sync(alarms,{c},now);
        assert(alarms.Has("Named",c.event.start));
        R::State decoded;
        assert(!R::Decode(decoded,R::Encode(alarms),now,0));
        assert(decoded.Records().back().automaticAccount=="Account"&&!decoded.Records().back().autoAdmitted);
        // Missing period evidence holds the saved phase without delivering
        // an unqualified automatic alarm. Qualified evidence re-admits it.
        restored.Sync(decoded,{},now,"Account",false);
        assert(decoded.Has("Named",c.event.start)&&!decoded.Records().back().autoAdmitted);
        int autoDeliveries=0;
        decoded.Tick(c.event.start-600,1,[&]{++autoDeliveries;});
        assert(autoDeliveries==0);
        restored.Sync(decoded,{c},c.event.start-600,"Account",true);
        decoded.Tick(c.event.start-600,1,[&]{++autoDeliveries;});
        assert(autoDeliveries==1&&decoded.Records().back().Visible());
        restored.Sync(decoded,{},c.event.start-599,"Account",false);
        assert(!decoded.Records().back().Visible());
        restored.Sync(decoded,{c},c.event.start-599,"Account",true);
        decoded.Tick(c.event.start-599,2,[&]{++autoDeliveries;});
        assert(autoDeliveries==1&&decoded.Records().back().Visible());
        restored.enabled=false;restored.Sync(alarms,{c},now);
        assert(!alarms.Has("Named",c.event.start)&&alarms.Has("Manual",start));
        restored.enabled=true;restored.Sync(alarms,{c},now);
        restored.SetSuppressed("Named",true);restored.Sync(alarms,{c},now);
        assert(!alarms.Has("Named",c.event.start));
        c.key.account="Other";restored.Sync(alarms,{c},now);
        assert(alarms.Has("Named",c.event.start));
        restored.Sync(alarms,{},now);assert(!alarms.Has("Named",c.event.start));
        c.key.account="Account";c.key.end+=86400;restored.Sync(alarms,{c},now);
        assert(alarms.Has("Named",c.event.start)); // fresh reset identity
        restored.Sync(alarms,{},now);assert(alarms.Has("Manual",start));
        assert(SpecificScheduled("Complete 3 Events",Match("Complete 3 Events","PvE")).empty());
        assert(SpecificScheduled("Complete a Meta-Event or Events in Cantha",Match("Complete a Meta-Event or Events in Cantha","PvE")).empty());
        assert(SpecificScheduled("Defeat the Fire Elemental World Boss",Match("Defeat the Fire Elemental World Boss","PvE")).size()==1);
    }
    // Every Vault arm origin shares exact objective completion, independent
    // of the Auto alarm setting, schedule specificity and reward claiming.
    {
        namespace A=AlterEgo::VaultAutoAlarm;
        const R::ObjectiveBinding daily{"Account",42,0,start+86400};
        const R::ObjectiveBinding weekly{"Account",43,1,start+604800};
        const R::ObjectiveBinding other{"Other",42,0,start+86400};
        const R::Occurrence event{"Shared event","","",start,100};
        R::State reminders;A::Policy policy;
        assert(reminders.AddManual(event,now,daily));
        assert(reminders.AddManual(event,now,weekly));
        assert(reminders.AddManual(event,now,other));
        assert(reminders.Records().size()==1&&reminders.HasBoundManual("Account",now));
        assert(reminders.Add({"Standalone","","",start,100},now));
        policy.Sync(reminders,{},now,"Account",false); // auto disabled
        reminders.CompleteObjectives({},now); // missing coverage must not cancel
        assert(reminders.HasFor(event.label,start,daily));
        reminders.Tick(start-600,0,silent);
        assert(reminders.Snooze(event.label,start,start-600,0,3));
        const auto revision=reminders.MutationRevision();
        reminders.CompleteObjectives({daily},start-500); // done, not necessarily claimed
        assert(reminders.MutationRevision()>revision&&!reminders.HasFor(event.label,start,daily));
        assert(reminders.HasFor(event.label,start,weekly)&&reminders.HasFor(event.label,start,other));
        R::State restored;assert(!R::Decode(restored,R::Encode(reminders),start-400,0));
        assert(restored.HasFor(event.label,start,weekly)&&restored.HasFor(event.label,start,other));
        restored.CompleteObjectives({weekly,other},start-399);
        assert(!restored.Has(event.label,start)&&restored.Has("Standalone",start));
        int delivered=0;restored.Tick(start+180,1000,[&]{++delivered;});assert(delivered==0);
        // Visible and pending reminders, plus explicit Next, all retire.
        R::State next;assert(next.AddManual(event,now,daily));
        next.Tick(start-600,0,silent);
        assert(next.Records().front().Visible());
        auto nextEvent=event;nextEvent.start+=3600;
        assert(next.Next(next.Records().front(),nextEvent,start-600));
        assert(next.HasFor(event.label,nextEvent.start,daily));
        next.CompleteObjectives({daily},start-599);assert(next.Empty());
        assert(next.AddManual(event,now,daily));
        next.CompleteObjectives({daily},now);assert(next.Empty());
        // A user-requested Next from an automatic reminder preserves its
        // objective even if auto alarm is switched off afterwards.
        policy.enabled=true;
        A::Candidate candidate{{daily.account,event.label,daily.objective,daily.period,daily.end},event};
        policy.Sync(next,{candidate},now,"Account");next.Tick(start-600,0,silent);
        assert(next.Next(next.Records().front(),nextEvent,start-600));
        policy.enabled=false;policy.Sync(next,{},start-599,"Account",false);
        assert(next.HasFor(event.label,nextEvent.start,daily));
        next.CompleteObjectives({daily},start-599);assert(next.Empty());
        // Automatic and manual interests in the same occurrence are independent.
        policy.enabled=true;policy.Sync(next,{candidate},now,"Account");
        assert(next.AddManual(event,now,weekly));
        next.CompleteObjectives({daily},now);
        assert(next.HasFor(event.label,start,weekly)&&!next.HasFor(event.label,start,daily));
        policy.enabled=false;policy.Sync(next,{},now,"Account",false);
        assert(next.HasFor(event.label,start,weekly));
        assert(next.CancelFor(event.label,start,weekly)&&next.Empty());
        // The reverse order also retains a distinct auto interest when the
        // manual quest completes first.
        assert(next.AddManual(event,now,weekly));policy.enabled=true;
        policy.Sync(next,{candidate},now,"Account");
        assert(next.HasFor(event.label,start,daily)&&next.HasFor(event.label,start,weekly));
        next.CompleteObjectives({weekly},now);assert(next.HasFor(event.label,start,daily));
        next.CompleteObjectives({daily},now);assert(next.Empty());
        // Exact disarm is scoped to an objective, including generic suggestions.
        assert(next.AddManual(event,now,daily));
        assert(next.AddManual(event,now,weekly));
        assert(next.CancelFor(event.label,start,daily)&&next.HasFor(event.label,start,weekly));
        policy.Disarm(next.Records().front());
        assert(policy.Suppressed({weekly.account,event.label,weekly.objective,weekly.period,weekly.end}));
        assert(!policy.Suppressed({daily.account,event.label,daily.objective,daily.period,daily.end}));
        next.CompleteObjectives({},weekly.end);assert(next.Empty());
        // Live's documented inclusive daily deadline matches the API reset.
        const int64_t midnight=(start/86400+2)*86400;
        const R::ObjectiveBinding api{"Account",42,0,midnight},live{"Account",42,0,midnight-1};
        assert(api==live&&next.AddManual(event,now,api));
        next.CompleteObjectives({live},now);assert(next.Empty());
        // Old unbound persisted reminders are retained, never guessed into a quest.
        assert(next.Add(event,now));auto legacy=R::Encode(next);
        legacy[0].erase("manual_objectives");legacy[0].erase("standalone");
        assert(!R::Decode(restored,legacy,now,0));
        restored.CompleteObjectives({daily},now);assert(restored.Has(event.label,start));
    }
    // Event-relative targets, including after-start snoozes, persist across
    // restart. Dismissal is occurrence-local, not an objective suppression.
    {
        assert(R::DefaultSnoozeOffset(start,start-600)==-5);
        assert(R::DefaultSnoozeOffset(start,start-240)==-3);
        assert(R::DefaultSnoozeOffset(start,start)==1);
        assert(R::DefaultSnoozeOffset(start,start+180)==4);
        assert(R::DefaultSnoozeOffset(start,start+600)==11);
        R::State events;assert(events.Add({"Late","","",start,100},now));
        int count=0;auto play=[&]{++count;};
        events.Tick(start-240,0,play);assert(count==1);
        assert(events.Snooze("Late",start,start-240,0,3));
        events.Tick(start,240,play);assert(count==1&&!events.Records().front().Visible());
        R::State restored;
        assert(!R::Decode(restored,R::Encode(events),start+60,100));
        restored.Tick(start+179,219,play);assert(count==1);
        restored.Tick(start+180,220,play);assert(count==2&&restored.Records().front().Visible());
        restored.Tick(start+600,640,play);assert(count==2&&restored.Has("Late",start));
        assert(!restored.Snooze("Late",start,start+600,640,10));
        restored.DismissVisible(start+600);assert(restored.Empty());
        namespace A=AlterEgo::VaultAutoAlarm;
        A::Policy policy;policy.enabled=true;
        A::Candidate candidate{{"Account","Auto",42,0,start+86400},{"Auto","","",start,100}};
        events.StartSession();policy.Sync(events,{candidate},start-600);
        events.Tick(start-600,0,silent);
        events.DismissVisible(start-599);assert(!events.Has("Auto",start));
        R::State dismissed;assert(!R::Decode(dismissed,R::Encode(events),start-598,0));
        policy.Sync(dismissed,{candidate},start-598);
        assert(!dismissed.Has("Auto",start)&&policy.Suppressed().empty());
        candidate.event.start=start+3600;
        policy.Sync(dismissed,{candidate},start);
        assert(dismissed.Has("Auto",start+3600));
        dismissed.Tick(start+3000,3000,silent);
        assert(dismissed.Snooze("Auto",start+3600,start+3000,3000,5));
        candidate.event.start=0; // last occurrence before reset
        policy.Sync(dismissed,{candidate},start+3600);
        dismissed.Tick(start+3900,3900,silent);
        assert(dismissed.Records().front().Visible());
        policy.Disarm(dismissed.Records().front());
        policy.Sync(dismissed,{candidate},start+3901);
        assert(dismissed.Empty()&&policy.Suppressed().size()==1);
        W::Snapshot schedule;schedule.timers["Next"]={int(start/60%1440)};
        schedule.evidence["Next"].verified=100;
        auto next=NextReminder({"Next","","",start,100},schedule,start-240);
        assert(next&&next->start==start+86400);
        schedule.evidence["Next"].verified=99;
        assert(!NextReminder({"Next","","",start,100},schedule,start-240));
    }
    // Only visible, unexpired occurrences contribute to the shared urgency.
    R::State urgency;
    assert(urgency.Add({"Soon","","",start,100},now));
    assert(urgency.Add({"Later","","",start+600,100},now));
    assert(!urgency.UrgentVisible(start-300)); // pending is not visible
    urgency.Tick(start-601,0,silent);
    urgency.Tick(start-600,1,silent);
    assert(!urgency.UrgentVisible(start-301));
    assert(urgency.UrgentVisible(start-300)&&urgency.UrgentVisible(start-1));
    assert(!urgency.UrgentVisible(start)); // expired cannot control the frame
    assert(urgency.Snooze("Soon",start,start-599,2,-5));
    assert(!urgency.UrgentVisible(start-300)); // snoozed is not visible
    urgency.Tick(start-299,302,silent);
    assert(urgency.UrgentVisible(start-299));
    assert(urgency.Cancel("Soon",start)&&!urgency.UrgentVisible(start-299));
    // Visual pulse timing is independent of event UTC, audio and frame count.
    namespace A=AlterEgo::WindowAttention;
    A::Pulse pulse;
    constexpr double normal=R::NormalAttentionInterval,urgent=R::UrgentAttentionInterval;
    static_assert(A::Duration==1.6&&normal==35.&&urgent==20.);
    assert(pulse.Update(100,true,false,normal)==0.f);
    const float positive=pulse.Update(100+A::OscillationPeriod/4,true,false,normal);
    const float negative=pulse.Update(100+A::OscillationPeriod*3/4,true,false,normal);
    assert(positive>0.f&&positive<=A::MaxRadians&&negative<0.f&&negative>=-A::MaxRadians);
    assert(std::abs(pulse.Update(101.1,true,false,normal))>0.f);
    assert(pulse.Update(101.61,true,false,normal)==0.f);
    assert(pulse.Update(134.9,true,false,normal)==0.f);
    assert(pulse.Update(135,true,false,normal)==0.f);
    assert(pulse.Update(135.1,true,false,normal)>0.f);
    assert(pulse.Update(135.2,true,true,normal)==0.f);
    assert(pulse.Update(136,true,true,normal)==0.f);
    assert(pulse.Update(137,true,false,normal)==0.f);
    assert(pulse.Update(137.1,true,false,normal)>0.f);
    // New delivery/snooze expiry can restart an already visible surface.
    pulse.Request();assert(pulse.Update(140,true,false,normal)==0.f);
    assert(pulse.Update(140.1,true,false,normal)>0.f);
    assert(pulse.Update(142,true,false,normal)==0.f);
    // Crossing five minutes advances the due pulse without restarting
    // the frame's animation clock every render.
    assert(pulse.Update(159.9,true,false,urgent)==0.f);
    assert(pulse.Update(160,true,false,urgent)==0.f);
    assert(pulse.Update(160.1,true,false,urgent)>0.f);
    assert(pulse.Update(162,true,false,urgent)==0.f);
    assert(pulse.Update(179.9,true,false,urgent)==0.f);
    assert(pulse.Update(180,true,true,urgent)==0.f);
    assert(pulse.Update(181,true,false,urgent)==0.f);
    assert(pulse.Update(181.1,true,false,urgent)>0.f);
    assert(pulse.Update(182,false,false,urgent)==0.f);
    assert(pulse.Update(183,true,false,normal)==0.f);
    assert(pulse.Update(183.1,true,false,normal)>0.f);
    const auto publication=W::ReadChanged(0);
    assert(publication.snapshot&&publication.revision!=0);
    assert(!W::ReadChanged(publication.revision).snapshot);
    assert(W::ReadChanged(publication.revision,true).snapshot==publication.snapshot);
    reminders.Shutdown();
    return 0;
}
