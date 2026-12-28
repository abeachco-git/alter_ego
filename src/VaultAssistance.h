#pragma once
// Offline Wizard's Vault objective assistance. All times are UTC minutes.
// Scheduled starts are not a guarantee that a particular map instance is active.
// Source data: GW2 Wiki objective lists, Easy objectives and chat-link tables;
// event schedules cross-checked against GuildJen and GW2 Market, 2026-11-24.
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string>
#include <vector>
#include <utility>
#include "WikiEventCore.h"
#include "EventReminderCore.h"
#include <limits>
#include <optional>

namespace AlterEgo { namespace VaultAssist {
struct Destination {
    std::string label, map, link, note;
    // Keep source qualification separate from actionable player guidance.
    std::string destinationName, evidenceNote, destinationWarning;
    int offset = -1, period = 0;
    std::vector<int> starts;
    int64_t scheduleVerified=0,destinationVerified=0,geographyVerifiedUs=0;
    bool waypointQualified=false;
    Destination(std::string l, std::string m, std::string wp, std::string n,
                int o = -1, int p = 0, std::vector<int> s = {})
        : label(std::move(l)), map(std::move(m)), link(std::move(wp)),
          note(std::move(n)), offset(o), period(p), starts(std::move(s)) {}
};
using Options = std::vector<Destination>;
inline bool HasSuggestedLocations(const Options& options){
    return std::any_of(options.begin(),options.end(),[](const Destination& d){
        return !d.map.empty()||!d.link.empty()||!d.destinationName.empty();
    });
}
// All destinations resolve against the caller's immutable evidence snapshot.
inline Options ResolveOptions(Options options,const WikiEvents::Snapshot& snapshot) {
    for(auto& option:options){
        const auto it=snapshot.timers.find(option.label);
        if(it==snapshot.timers.end())continue;
        option.starts=it->second;option.offset=-1;option.period=0;
        const auto& phase=snapshot.evidence.at(option.label);
        option.scheduleVerified=phase.verified;
        const auto& baseline=WikiEvents::StaticApproaches().at(option.label);
        auto append=[&](const std::string& note){
            if(!option.evidenceNote.empty())option.evidenceNote+=" ";
            option.evidenceNote+=note;
        };
        const auto* destination=&phase;
        if(!phase.chatlink&&baseline.chatlink){
            destination=&baseline;
            append("Destination from embedded Wiki reference; schedule verified separately.");
        }
        if(destination->chatlink){
            option.link=*destination->chatlink;option.destinationVerified=destination->destinationVerified;
            if(destination==&phase&&phase.destinationVerified!=phase.verified){
                append(phase.destinationEmbedded?"Destination from embedded Wiki reference; schedule verified separately.":
                    "Previously verified destination; schedule verified separately.");
            }
            if(destination==&phase&&baseline.chatlink&&phase.chatlink!=baseline.chatlink)
                option.destinationWarning="Destination changed; check the approach on the map.";
            if(!option.destinationWarning.empty())append("Source destination differs from the embedded approach; static guidance may refer to another location.");
            if(destination->geography){
                const auto& g=*destination->geography;
                option.geographyVerifiedUs=g.observedUs;
                if(g.mapName&&!g.mapName->empty())option.map=*g.mapName;
                if(g.name&&!g.name->empty())option.destinationName=*g.name;
                if(g.kind=="poi"&&g.type=="waypoint"){
                    option.waypointQualified=WikiEvents::DecodeLocation(option.link).has_value();
                    append("Qualified waypoint.");
                }
                else if(g.type||g.kind=="heart"){
                    append("Map marker; not a qualified teleport waypoint.");
                    if(!option.destinationWarning.empty())option.destinationWarning+=" ";
                    option.destinationWarning+="Map marker, not a teleport waypoint.";
                }
            }
        }
    }
    return options;
}
// Exact resolved destination name, actionable guidance and exceptional caveats.
inline std::string PlayerDetails(const Destination& d) {
    std::string details;
    if(!d.destinationName.empty()&&d.destinationName!=d.label&&
       d.note.find(d.destinationName)==std::string::npos)
        details=d.destinationName;
    auto add=[&](const std::string& value){
        if(value.empty())return;
        if(!details.empty())details+=details.back()=='.'?" ":". ";
        details+=value;
    };
    add(d.note);
    add(d.destinationWarning);
    return details;
}
inline std::string CopyHint(const Destination& d) {
    return d.destinationName.empty()?"Copy chat link":"Copy chat link: "+d.destinationName;
}
inline std::string Normalize(const std::string& title) {
    std::string out;
    for (unsigned char c : title) {
        if (std::isalnum(c)) out += static_cast<char>(std::tolower(c));
        else if (!out.empty() && out.back() != ' ') out += ' ';
    }
    if (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}
inline bool Has(const std::string& s, const std::string& term) {
    return (" " + s + " ").find(" " + term + " ") != std::string::npos;
}
inline int NextSeconds(const Destination& d, int64_t utc) {
    const auto until = [utc](int cycle, int offset) {
        const int64_t c = static_cast<int64_t>(cycle) * 60;
        const int64_t o = static_cast<int64_t>(offset) * 60;
        return static_cast<int>(((o - utc) % c + c) % c);
    };
    if (!d.starts.empty()) {
        int next = 86400;
        for (int start : d.starts) next = std::min(next,until(1440,start));
        return next;
    }
    if (d.period > 0 && d.offset >= 0) return until(d.period,d.offset);
    return -1;
}
// Only the positively qualified daily Wiki schedule can admit a reminder.
inline int64_t QualifiedReminderStart(const Destination& d,int64_t utc){
    if(utc<=0||d.scheduleVerified<=0||d.label.empty()||
       !EventReminder::ValidStarts(d.starts))return 0;
    const int next=NextSeconds(d,utc);
    return next>0&&utc<=std::numeric_limits<int64_t>::max()-next?utc+next:0;
}
// Apply an explicit desired state only to the occurrence the control displayed.
// An event boundary must never silently arm the following recurrence.
inline bool SetReminder(EventReminder::State& state,const Destination& d,int64_t start,int64_t now,bool armed,
        const EventReminder::ObjectiveBinding* binding=nullptr){
    if(!start||QualifiedReminderStart(d,now)!=start)return false;
    if(binding&&(!binding->Valid()||binding->end<=start))return false;
    if(!armed)return binding?state.CancelFor(d.label,start,*binding):state.Cancel(d.label,start);
    EventReminder::Occurrence event{d.label,d.map,WikiEvents::DecodeLocation(d.link)?d.link:std::string{},start,d.scheduleVerified};
    return binding?state.AddManual(std::move(event),now,*binding):state.Add(std::move(event),now);
}
inline bool RetainReminder(EventReminder::Record& r,const WikiEvents::Snapshot& snapshot){
    const auto e=snapshot.evidence.find(r.event.label);
    const auto t=snapshot.timers.find(r.event.label);
    if(e==snapshot.evidence.end()||t==snapshot.timers.end())return true;
    if(!EventReminder::Retain(r,e->second.verified,t->second))return false;
    // Older reminders omitted valid location links unless independently
    // classified as teleport waypoints. Recover only a missing link from the
    // same qualified occurrence and canonical destination; never replace a
    // recorded link, infer a different occurrence, or guess a location.
    if(r.event.waypoint.empty()&&e->second.verified>=r.event.verified&&
       EventReminder::ContainsStart(t->second,r.event.start)&&
       WikiEvents::StaticApproaches().count(r.event.label)){
        const auto resolved=ResolveOptions({{r.event.label,r.event.map,"",""}},snapshot);
        const auto& d=resolved.front();
        if((r.event.map.empty()||d.map==r.event.map)&&WikiEvents::DecodeLocation(d.link))
            r.event.waypoint=d.link;
    }
    return true;
}
inline std::string Countdown(int seconds) {
    if (seconds < 0) return "Variable start";
    if (!seconds) return "Scheduled now";
    const int m = (seconds + 59) / 60;
    if (m < 60) return "in " + std::to_string(m) + "m";
    return "in " + std::to_string(m/60) + "h " + std::to_string(m%60) + "m";
}
inline void Sort(Options& options, int64_t utc) {
    std::stable_sort(options.begin(),options.end(),[utc](const Destination& a,const Destination& b) {
        int x = NextSeconds(a,utc), y = NextSeconds(b,utc);
        return (x < 0 ? 86401 : x) < (y < 0 ? 86401 : y);
    });
}
inline Options Training() {
    return {{"Training Mech","Seitung Province","[&BL8MAAA=]","EoD: travel to Monastery Waypoint, then repeat the combat hero challenge north of Painter's Platform. Check objective progress after each win."},
            {"Painter's Platform (POI)","Seitung Province","[&BP8MAAA=]","The Veteran Jade Bulwark hero challenge is north of this point of interest. Map marker, not a teleport."},
            {"Tsuko Talonedge","Arborstone","[&BGMNAAA=]","EoD: repeat the Kestrel master combat hero challenge."},
            {"Silverwastes events","The Silverwastes","[&BH8HAAA=]","Core alternative: join fort capture and defense events near Camp Resolve."}};
}
inline Options Gather(bool plants, bool wood, bool ore, bool fish) {
    Options out;
    if (plants) out.emplace_back("Beetletun farm","Queensdale","[&BPoAAAA=]","Lettuce nodes south of Beetletun Waypoint; gather nearby plants as well.");
    if (wood) out.emplace_back("Cypress cluster","Malchor's Leap","[&BKYCAAA=]","Five cypress saplings by the Melandru statue southwest of Pagga's Waypoint.");
    if (ore) out.emplace_back("Rata Pten platinum","Mount Maelstrom","[&BMkCAAA=]","Criterion Waypoint; look for platinum and rich platinum veins around Rata Pten.");
    if (ore) out.emplace_back("Silverwastes ore","The Silverwastes","[&BH8HAAA=]","Follow the southern path west; look for ore near the Vinewrath area. Node spawns vary.");
    if (fish) out.emplace_back("Arborstone fishing","Arborstone","[&BGMNAAA=]","EoD fishing: Deep Fishing Hole at Danika's Respite.");
    out.emplace_back("Home / guild gathering","","","Use unlocked home instance or homestead nodes and upgraded guild hall synthesizers. Node availability depends on upgrades.");
    return out;
}
inline Options MetaRaw(const std::string& t) {
    if (Has(t,"cantha")) return {
        {"Aetherblade Assault","Seitung Province","","Daigo Ward Waypoint."},
        {"Kaineng Blackout","New Kaineng City","","Ministry Ward Waypoint."},
        {"Gang War of Echovald","Echovald Wilds","","Kropa Waypoint."},
        {"Battle for the Jade Sea","Dragon's End","","Arrive early for the battle phase."},
        {"Destroy the Ravenous Wanderer","Gyala Delve","","Map-dependent chain; no fixed start assumed."}};
    if (Has(t,"heart of maguuma")) return {
        {"Battle in Tarir","Auric Basin","","Octovine phase; arrive earlier for preparations."},
        {"King of the Jungle","Tangled Depths","","Ley-Line Confluence Waypoint; Gerent phase."},
        {"Dragon's Stand","Dragon's Stand","","Arrive early for the map push."}};
    if (Has(t,"crystal desert")) return {
        {"Path to Ascension","Elon Riverlands","",""},
        {"Maws of Torment","The Desolation","","The Darklands Waypoint."},
        {"Forged with Fire","Domain of Vabbi","","Check the map event chain."}};
    if (Has(t,"horn of maguuma")) return {
        {"Wizard's Tower","Skywatch Archipelago","","Unlocking the Wizard's Tower meta."},
        {"Defense of Amnytas","Amnytas","",""},
        {"The Spider's Lair","Inner Nayos","","Map-dependent chain."}};
    if (Has(t,"janthir")) return {
        {"Of Mists and Monsters","Janthir Syntri","","Start at Stricken Plains Waypoint."},
        {"A Titanic Voyage","Bava Nisos","",""}};
    if (Has(t,"castora")) return {
        {"Hammerhart Rumble!","Shipwreck Strand","",""},
        {"Secrets of the Weald","Starlit Weald","",""},
        {"Shackles of the Ancients","Eternity's Garden","",""},
        {"Depths of Cruelty","Leyspring Hollows","","Check the map event chain."}};
    return {};
}
inline Options MatchRaw(const std::string& title,const std::string& track) {
    const std::string t = Normalize(title), mode = Normalize(track);
    if (!mode.empty() && mode != "pve") return {};
    // Exact/qualified English titles, not inferred rotation or account expansion.
    if (Has(t,"defeat") && Has(t,"world boss")) {
        if (Has(t,"inquest golem mark ii")) return {{"Inquest Golem Mark II","Mount Maelstrom","","Old Sledge Site Waypoint."}};
        if (Has(t,"claw of jormag")) return {{"Claw of Jormag","Frostgorge Sound","","Earthshake Waypoint."}};
        if (Has(t,"megadestroyer")) return {{"Megadestroyer","Mount Maelstrom","","Maelstrom's Waypoint."}};
        if (Has(t,"shatterer")) return {{"The Shatterer","Blazeridge Steppes","","Lowland Burns Waypoint."}};
        if (Has(t,"great jungle wurm")) return {{"Great Jungle Wurm","Caledon Forest","","Scheduled pre-event."}};
        if (Has(t,"shadow behemoth")) return {{"Shadow Behemoth","Queensdale","","Swamplost Haven Waypoint."}};
        if (Has(t,"svanir shaman")) return {{"Svanir Shaman Chief","Wayfarer Foothills","","Travel to the Frozen Maw event chain."}};
        if (Has(t,"fire elemental")) return {{"Fire Elemental","Metrica Province","","Travel to Thaumanova Reactor from Muridian Waypoint."}};
    }
    if (Has(t,"defeat") && Has(t,"tequatl the sunless"))
        return {{"Tequatl the Sunless","Sparkfly Fen","","Splintered Coast Waypoint; arrive early."}};
    if (Has(t,"meta event") && Has(t,"events in")) {
        auto m = MetaRaw(t);
        if (!m.empty()) return m;
    }
    if (Has(t,"meta event")) {
        for (const auto& region : {"cantha","heart of maguuma","crystal desert","horn of maguuma","janthir","castora"})
            for (const auto& event : MetaRaw(region))
                if (Has(t,Normalize(event.label))) return {event};
    }
    if (t == "complete 3 events" || t == "complete 10 events") return Training();
    if (Has(t,"complete") && (Has(t,"events in cantha") || Has(t,"event in cantha")) && !Has(t,"meta event")) {
        auto options = Training(); options.pop_back();
        options.emplace_back("Jade guard mechs","New Kaineng City","[&BBYNAAA=]",
            "EoD: Garden Heights Waypoint; start sparring at a Training Mech Console. Requires a jade bot.");
        return options;
    }
    if (Has(t,"complete") && (Has(t,"event in the horn of maguuma") || Has(t,"events in the horn of maguuma")))
        return {{"Skywatch rifts","Skywatch Archipelago","[&BOANAAA=]","SotO: use Heart of the Obscure to locate a Tier 1 rift."}};
    if (Has(t,"complete") && (Has(t,"event in the crystal desert") || Has(t,"events in the crystal desert")))
        return {{"Elon Riverlands events","Elon Riverlands","[&BFMKAAA=]","PoF: look for events near the local meta chain."}};
    if (Has(t,"complete") && Has(t,"group events")) return {{"Silverwastes forts","The Silverwastes","[&BH8HAAA=]","Capture or defend RIBA forts. Only group events qualify."}};
    if (Has(t,"defiance bar")) return {{"Training Mech","Seitung Province","[&BL8MAAA=]","EoD: break the combat hero challenge's defiance bar."},
        {"Painter's Platform (POI)","Seitung Province","[&BP8MAAA=]","Hero challenge just north of this POI."}};
    if (Has(t,"dodge roll")) return {{"Training Grounds","Seitung Province","[&BL8MAAA=]","EoD: engage a trainer, then dodge in combat."},
        {"Combat Arena (POI)","Seitung Province","[&BJoMAAA=]","Training area marker."}};
    if (Has(t,"combo skills")) return {{"Training Grounds","Seitung Province","[&BL8MAAA=]","EoD: use combo finishers in a field near Trainer Raji."},
        {"Combat Arena (POI)","Seitung Province","[&BJoMAAA=]","Training area marker."}};
    if (Has(t,"harvesting sickle")) return Gather(true,false,false,false);
    if (Has(t,"logging axe")) return Gather(false,true,false,false);
    if (Has(t,"mining pick")) return Gather(false,false,true,false);
    if (Has(t,"gather") && Has(t,"crafting resources")) return Gather(true,true,true,false);
    if (Has(t,"catch") && Has(t,"fish")) return Gather(false,false,false,true);
    if (Has(t,"jumping puzzle")) {
        if (Has(t,"antre of adjournment")) return {{"Valley of Lyss Waypoint","Malchor's Leap","[&BKoCAAA=]","Enter the underwater passage north of the bridge to the east."},
            {"Pagga's Waypoint","Malchor's Leap","[&BKYCAAA=]","Alternative approach if the closest waypoint is contested."}};
        if (Has(t,"loreclaw expanse")) return {{"Loreclaw Waypoint","Plains of Ashford","[&BMcDAAA=]","Puzzle entrance nearby."}};
        if (Has(t,"retrospective runaround")) return {{"Camp Resolve Waypoint","The Silverwastes","[&BH8HAAA=]","Travel to the Skritt tunnels; follow the jumping puzzle route."}};
    }
    if (Has(t,"vasburg armory")) return {{"Jade Gate Waypoint","Echovald Wilds","[&BPkMAAA=]","Complete the Vasburg Armory mini-dungeon."}};
    if (Has(t,"valdhertz crypts")) return {{"Valdhertz Crypts (POI)","Echovald Wilds","[&BFkNAAA=]","Mini-dungeon entrance marker."}};
    if (Has(t,"rift hunt")) return {{"Weekly Rift Hunting","","","Use the current Weekly Rift Hunting achievement to choose an active map and use the Heart of the Obscure."}};
    if (Has(t,"defeat") && Has(t,"enemies in cantha"))
        return {{"Spirit Vestibule (POI)","Seitung Province","[&BI4MAAA=]","Nonaggressive wildlife to the east; EoD required."}};
    if (Has(t,"defeat") && Has(t,"enemies in the crystal desert"))
        return {{"Cragged Vale Waypoint","Domain of Vabbi","[&BKUKAAA=]","Check for Forged packs in the Vehjin Mines during local events."}};
    if (t == "complete a renown heart") return {{"Training Grounds","Seitung Province","[&BL8MAAA=]","EoD: Monastery Training heart; complete training tasks."}};
    return {};
}
inline Options Meta(const std::string& t) {
    const auto snapshot=WikiEvents::Get();
    return ResolveOptions(MetaRaw(t),*snapshot);
}
inline Options Match(const std::string& title,const std::string& track) {
    const auto snapshot=WikiEvents::Get();
    return ResolveOptions(MatchRaw(title,track),*snapshot);
}
// A generic regional/event-count objective is not consent to alarm for
// every suggested event. Only a single explicitly named event qualifies.
inline Options SpecificScheduled(const std::string& title,Options options){
    const auto normalized=Normalize(title);
    Options selected;
    const bool namedBoss=options.size()==1&&Has(normalized,"defeat")&&Has(normalized,"world boss");
    for(auto& d:options)
        if(d.scheduleVerified>0&&EventReminder::ValidStarts(d.starts)&&
           (namedBoss||Has(normalized,Normalize(d.label))))
            selected.push_back(std::move(d));
    return selected.size()==1?std::move(selected):Options{};
}
// Use the same named-event matching and schedule qualification as manual
// controls; an automatic occurrence must additionally precede the objective's
// applicable period end. No API or Live source condition belongs here.
inline std::optional<EventReminder::Occurrence> AutomaticSchedule(const std::string& title,Options options,int64_t utc,int64_t end){
    auto specific=SpecificScheduled(title,std::move(options));
    if(specific.empty())return {};
    const auto& d=specific.front();
    const auto start=QualifiedReminderStart(d,utc);
    if(!d.scheduleVerified||!EventReminder::ValidStarts(d.starts))return {};
    return EventReminder::Occurrence{d.label,d.map,WikiEvents::DecodeLocation(d.link)?d.link:std::string{},start<end?start:0,d.scheduleVerified};
}
inline std::optional<EventReminder::Occurrence> AutomaticOccurrence(const std::string& title,Options options,int64_t utc,int64_t end){
    auto occurrence=AutomaticSchedule(title,std::move(options),utc,end);
    return occurrence&&occurrence->start?occurrence:std::nullopt;
}
inline std::optional<EventReminder::Occurrence> NextReminder(const EventReminder::Occurrence& e,const WikiEvents::Snapshot& snapshot,int64_t now){
    const auto t=snapshot.timers.find(e.label);
    const auto v=snapshot.evidence.find(e.label);
    if(t==snapshot.timers.end()||v==snapshot.evidence.end()||v->second.verified<e.verified||
       !EventReminder::ValidStarts(t->second)||std::max(now,e.start)==INT64_MAX)return {};
    Destination d{e.label,e.map,e.waypoint,"",-1,0,t->second};
    d.scheduleVerified=v->second.verified;
    const auto base=std::max(now,e.start);
    auto start=QualifiedReminderStart(d,base);
    if(!start)start=QualifiedReminderStart(d,base+1);
    if(!start||start-now>86400+EventReminder::Lead)return {};
    return EventReminder::Occurrence{e.label,e.map,e.waypoint,start,d.scheduleVerified};
}
} }
