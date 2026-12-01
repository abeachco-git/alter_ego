#include "../src/NativeLibraryPortable.h"
#include <cassert>
using namespace AlterEgo;
using namespace AlterEgo::NativeLibrary;
int case_native_portable(int,char**) {
    std::string error;
    Snapshot s;
    Json raw={{"id","a"},{"name","A"},{"profession","Engineer"}};
    assert(PutLoadout(s.loadouts,raw,error));
    s.loadouts.components["armor"].push_back({"unused","Unused",Json::object()});
    DecodedWardrobeLink w{};w.helm_skin=123;
    Fashion::Look look;look.id="f";look.name="Look";look.wardrobe_link=ChatLink::EncodeWardrobe(w);
    s.fashion.push_back(look);s.loadouts.loadouts[0].fashion_id="f";
    auto packet=ExportPortableLibrary(s,true,false);
    auto oldGraph=packet;
    for(auto& part:oldGraph["loadouts"]["components"]["armor"])
        if(part["id"]=="unused")part["data"]["gear"]["HelmAquatic"]={{"stat_id",1130}};
    PortableLibrary rejected;
    assert(!ParsePortableLibrary(oldGraph,rejected,error));
    PortableLibrary in;assert(ParsePortableLibrary(packet,in,error));
    assert(in.loadouts&&!in.fashion&&in.data.fashion.size()==1);
    // External identity is required, but Core and incomplete builds are valid.
    Json single;assert(Composable::ExportPortableLoadout(s.loadouts,"a",single,error));
    const auto& base=*Composable::Find(s.loadouts,"base_build",s.loadouts.loadouts.front().refs.at("base_build"));
    const auto component=Composable::ExportComponent("base_build",base);
    Composable::Document destination;
    assert(Composable::ImportPortableLoadout(destination,single,"core",error));
    const auto prior=Composable::ToJson(destination);
    const auto previous=ExportPortableLibrary(in.data,true,false);
    for(const auto& invalid:Json::array({nullptr,"","Core","Unknown",7})){
        auto graph=packet;auto link=single;auto part=component;auto flat=raw;
        auto invalidate=[&](Json& data){
            if(invalid.is_null())data.erase("profession");else data["profession"]=invalid;
        };
        for(auto& entry:graph["loadouts"]["components"]["base_build"])invalidate(entry["data"]);
        invalidate(link["components"]["base_build"]["data"]);
        invalidate(part["data"]);invalidate(flat);
        assert(!ParsePortableLibrary(graph,in,error)&&!error.empty());
        assert(ExportPortableLibrary(in.data,true,false)==previous);
        assert(!ParsePortableLibrary(Json{{"builds",Json::array({flat})}},in,error)&&!error.empty());
        assert(!Composable::ImportPortableLoadout(destination,link,"rejected",error)&&!error.empty());
        assert(Composable::ToJson(destination)==prior);
        std::string kind;Composable::Component imported;
        assert(!Composable::ImportComponent(part,kind,imported,error)&&!error.empty());
    }
    assert(Composable::Find(in.data.loadouts,"armor","unused"));
    Snapshot current;Fashion::Look different=look;different.name="Local";
    current.fashion.push_back(different);
    Snapshot next;ImportCounts counts;
    assert(MergePortableLibrary(current,in,true,false,false,next,counts,error));
    assert(next.fashion.size()==2&&next.loadouts.loadouts[0].fashion_id!="f");
    assert(Composable::Find(next.loadouts,"armor","unused"));
    assert(counts.loadoutsAdded==1);
    packet["fashion"]=Json::array();assert(!ParsePortableLibrary(packet,in,error));
    Json legacy={{"builds",Json::array({raw})}};
    assert(ParsePortableLibrary(legacy,in,error));
    assert(in.legacy&&in.loadouts);
    assert(MergePortableLibrary(next,in,true,false,false,current,counts,error));
    assert(counts.loadoutsSkipped==1);
    // Native graph merge: the same ID and payload do not prove that two
    // independent named records or incompatible Skills are interchangeable.
    Composable::Document local,remote,merged;
    Json left={{"id","local"},{"name","Local"},{"profession","Engineer"},
        {"skills",{{"utilities",{1,2,3}}}}};
    Json right=left;right["id"]="remote";right["name"]="Remote";right["profession"]="Necromancer";
    assert(PutLoadout(local,left,error));
    assert(PutLoadout(remote,right,error));
    const auto skillId=local.loadouts[0].refs.at("skills");
    auto remoteSkill=remote.loadouts[0].refs.at("skills");
    Composable::Find(remote,"skills",remoteSkill)->id=skillId;
    remote.loadouts[0].refs["skills"]=skillId;
    Composable::Find(remote,"skills",skillId)->name=Composable::Find(local,"skills",skillId)->name;
    // Reserve a suffix that already belongs to another imported component.
    remote.components["skills"].push_back({skillId+":import:1","Independent",Json::object()});
    const auto armorId=local.loadouts[0].refs.at("armor");
    auto remoteArmor=remote.loadouts[0].refs.at("armor");
    Composable::Find(remote,"armor",remoteArmor)->id=armorId;
    remote.loadouts[0].refs["armor"]=armorId;
    Composable::Find(remote,"armor",armorId)->name="Different intentional name";
    size_t added=0,skipped=0;
    assert(Composable::Merge(local,remote,false,merged,added,skipped,error));
    assert(added==1&&skipped==0);
    assert(merged.loadouts[0].refs.at("skills")==skillId);
    assert(merged.loadouts[1].refs.at("skills")==skillId+":import:2");
    assert(Composable::Find(merged,"skills",skillId+":import:1")->name=="Independent");
    assert(merged.loadouts[1].refs.at("armor")!=armorId);
    assert(Composable::Find(merged,"armor",merged.loadouts[1].refs.at("armor"))->name=="Different intentional name");
    // Same profession and identical unresolved bar do not establish elite identity.
    auto compatible=remote;
    auto baseId=compatible.loadouts[0].refs.at("base_build");
    Composable::Find(compatible,"base_build",baseId)->data["profession"]="Engineer";
    assert(!Composable::Merge(local,compatible,false,merged,added,skipped,error)); // contradictory explicit Skills identity
    Composable::Find(compatible,"skills",skillId)->data["profession"]="Engineer";
    assert(Composable::Merge(local,compatible,false,merged,added,skipped,error));
    assert(merged.loadouts[1].refs.at("skills")==skillId+":import:2");
    Composable::Find(local,"skills",skillId)->data["skills_elite_id"]=0;
    Composable::Find(compatible,"skills",skillId)->data["skills_elite_id"]=0;
    assert(Composable::Merge(local,compatible,false,merged,added,skipped,error));
    assert(merged.loadouts[1].refs.at("skills")==skillId);
    Composable::Find(compatible,"skills",skillId)->data["skills_elite_id"]=34;
    assert(Composable::Merge(local,compatible,false,merged,added,skipped,error));
    assert(merged.loadouts[1].refs.at("skills")==skillId+":import:2");
    // Exact Stances identity includes its own ordered pair and recorded bars.
    {
        Composable::Document a,b,c;
        Json raw={{"id","rev-left"},{"name","Rev Left"},{"profession","Revenant"},
            {"specializations",Json::array({Json{{"id",1}},Json{{"id",2}},Json{{"id",34}}})},
            {"legend_codes",{1,2}},{"skills",{{"heal",100}}}};
        const auto context=[](const std::string&,const std::array<uint32_t,3>& ids)->std::optional<uint32_t>{return ids[2];};
        assert(PutLoadout(a,raw,error,{},context));
        raw["id"]="rev-right";raw["name"]="Rev Right";
        assert(PutLoadout(b,raw,error,{},context));
        const auto id=a.loadouts.front().refs.at("legends");
        auto* part=Composable::Find(b,"legends",b.loadouts.front().refs.at("legends"));
        part->id=id;part->name=Composable::Find(a,"legends",id)->name;
        b.loadouts.front().refs["legends"]=id;
        assert(Composable::Merge(a,b,false,c,added,skipped,error));
        assert(c.loadouts.back().refs.at("legends")==id);
        part->data["legend_codes"]={2,1};
        assert(Composable::Merge(a,b,false,c,added,skipped,error));
        assert(c.loadouts.back().refs.at("legends")!=id);
        assert(Composable::Find(a,"legends",id)->data==Composable::Find(c,"legends",id)->data);
        part->data=Composable::Find(a,"legends",id)->data;
        Composable::Find(b,"base_build",b.loadouts.front().refs.at("base_build"))->data["specializations"][2]["id"]=60;
        assert(Composable::Merge(a,b,false,c,added,skipped,error));
        assert(c.loadouts.back().refs.at("legends")!=id);
    }
    using AlterEgo::InfusionMode;
    for(auto mode:{InfusionMode::Slots,InfusionMode::Totals,InfusionMode::Conflict}){
        Snapshot original;
        Json build={{"id","mode"},{"name","Mode"},{"profession","Engineer"},
            {"gear",{{"HelmAquatic",{{"item_id",45},{"rune_id",12}}},
                     {"WeaponAquaticA",{{"weapon_type","Harpoon"},{"item_id",50}}}}}};
        if(mode!=InfusionMode::Totals){
            build["gear"]["Helm"]={{"infusion_attributes",Json::array({"Power"})},{"infusion_snapshot",true}};
            build["gear"]["WeaponAquaticA"]["infusion_ids"]=Json::array({4294967295u});
        }
        if(mode!=InfusionMode::Slots){
            build["infusion_summary_present"]=true;build["infusion_ar_total"]=150;
            build["infusion_stat_totals"]={{"Power",90}};
        }
        assert(PutLoadout(original.loadouts,build,error));
        assert(Composable::InfusionPayloadMode(build)==mode);
        auto& l=original.loadouts.loadouts.front();
        std::map<std::string,std::string> refs;
        for(const auto* kind:{"aquatic","infusions"}){refs[kind]=l.refs.at(kind);l.refs.erase(kind);}
        original.loadouts.equipment_sets.push_back({"set","Mode Set",refs});l.equipment_set_id="set";
        assert(Composable::InfusionReferenceMode(original.loadouts,Composable::EffectiveRefs(original.loadouts,l))==mode);
        auto archive=ExportPortableLibrary(original,true,false);
        PortableLibrary parsed;assert(ParsePortableLibrary(archive,parsed,error));
        Json resolved;
        assert(Composable::Resolve(parsed.data.loadouts,parsed.data.loadouts.loadouts.front(),resolved,error)&&resolved==build);
        Json packet;assert(Composable::ExportPortableLoadout(original.loadouts,"mode",packet,error));
        Composable::Document imported;
        assert(Composable::ImportPortableLoadout(imported,packet,"new",error));
        assert(Composable::Resolve(imported,imported.loadouts.front(),resolved,error));
        auto expected=build;expected["id"]="new";assert(resolved==expected);
        assert(Composable::InfusionReferenceMode(imported,Composable::EffectiveRefs(imported,imported.loadouts.front()))==mode);
        Json old={{"builds",Json::array({build})}};
        assert(ParsePortableLibrary(old,parsed,error)&&parsed.legacy);
        assert(Composable::Resolve(parsed.data.loadouts,parsed.data.loadouts.loadouts.front(),resolved,error)&&resolved==build);
    }
    return 0;
}
