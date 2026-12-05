#include "../src/VaultAssistance.h"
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
    assert(a[2].note.find("schedule verified separately")!=std::string::npos);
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
    assert(Countdown(61) == "in 2m");
    assert(Countdown(0) == "Scheduled now");
    assert(Countdown(-1) == "Variable start");
    return 0;
}
