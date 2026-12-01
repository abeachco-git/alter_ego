#include "../src/SkillEditCore.h"
#include "../src/NativeLibraryEditing.h"
#include "../src/ComponentBrowseCore.h"
#include "../src/ComposableSemantics.h"
#include <cassert>
using namespace AlterEgo;
using namespace AlterEgo::NativeLibrary;
using Json=Composable::Json;

int case_native_editing(int,char**) {
    // Current aggregate editing preserves explicit empty companion references,
    // detaches only the edited category, reuses exact data and retains opaque fields.
    {
        namespace C=AlterEgo::Composable;
        C::Document graph;std::string error;
        Json first={{"id","one"},{"name","One"},{"profession","Ranger"},{"pets",{1,2,3,4}},
            {"relic_id",400},{"relic_name","Relic A"},{"future_extension",{{"hello","world"}}}};
        auto second=first;second["id"]="two";second["name"]="Two";
        assert(PutLoadout(graph,first,error)&&PutLoadout(graph,second,error));
        assert(C::LinkFashion(graph,"one","look-123",error));
        const auto relic=graph.loadouts[0].refs.at("relic");
        assert(graph.loadouts[1].refs.at("relic")==relic);
        auto edit=second;edit["relic_id"]=402;
        assert(PutUnifiedLoadout(graph,edit,{},error));
        assert(graph.loadouts[0].refs.at("relic")==relic&&graph.loadouts[1].refs.at("relic")!=relic);
        assert(C::Find(graph,"relic",relic)->data.at("relic_id")==400);
        assert(graph.loadouts[0].fashion_id=="look-123");
        assert(PutUnifiedLoadout(graph,second,{},error)&&graph.loadouts[1].refs.at("relic")==relic);
        const auto pet=graph.loadouts[0].refs.at("pets");
        C::Find(graph,"pets",pet)->data=Json::object();
        Json stored;assert(C::Resolve(graph,graph.loadouts[0],stored,error));
        auto visible=stored;visible.erase("future_extension");
        auto draft=visible;draft["notes"]="UI edit";
        auto patched=PatchDraft(stored,visible,draft);
        assert(PutUnifiedLoadout(graph,patched,{},error));
        assert(graph.loadouts[0].refs.at("pets")==pet);
        Json resolved;assert(C::Resolve(graph,graph.loadouts[0],resolved,error));
        assert(resolved.at("future_extension")==first.at("future_extension")&&resolved.at("notes")=="UI edit");
    }
    {
        const Json stored={{"pets",{4,5,6,7,999}},{"future",42}};
        const Json before={{"pets",{4,5}}};
        const Json edited={{"pets",{4,8}}};
        const auto patched=PatchDraft(stored,before,edited);
        assert(patched.at("pets")==Json({4,8,6,7,999})&&patched.at("future")==42);
        const auto expanded=PatchDraft(stored,before,Json{{"pets",{4,5,0,9}}});
        assert(expanded.at("pets")==Json({4,5,0,9,999}));
        const auto sparse=PatchDraft(stored,before,Json{{"pets",Json::array({4,5,nullptr,9})}});
        assert(sparse.at("pets")==Json({4,5,6,9,999}));
        const auto newSparse=PatchDraft(Json{{"pets",{4}}},Json{{"pets",{4}}},Json{{"pets",Json::array({4,nullptr,nullptr,9})}});
        assert(newSparse.at("pets")==Json::array({4,nullptr,nullptr,9}));
        const auto shortStored=PatchDraft(Json{{"legend_codes",{4}}},Json{{"legend_codes",{4,5}}},Json{{"legend_codes",{4,8}}});
        assert(shortStored.at("legend_codes")==Json({4,8}));
        RevenantActivePaletteEvidence evidence{};
        evidence[0]={11,0,7,2,42};evidence[1]={12,55,7,2,42};evidence[9]={13,0,3,4,42};
        const Json previous={{"skills",{{"heal",0},{"utilities",{55,0,0}}}},{"rev_active_palettes",evidence}};
        Json replacement={{"skills",{{"heal",0},{"utilities",{56,0,0}}}}};
        Composable::MergeCapturedRevenantSkillEvidence(previous,replacement,0,0);
        auto retained=SkillEdit::ReadPaletteEvidence(replacement);
        assert(retained&&(*retained)[0][0]==11&&(*retained)[1][0]==0&&(*retained)[9][0]==13);
        Composable::MergeCapturedRevenantSkillEvidence(previous,replacement,1,16);
        retained=SkillEdit::ReadPaletteEvidence(replacement);
        assert(retained&&(*retained)[0][0]==0&&(*retained)[9][0]==0);
        RevenantActivePaletteEvidence incoming{};incoming[0]={4572,0,256,256,42};
        Composable::MergeCapturedRevenantSkillEvidence(previous,replacement,0,0,incoming);
        retained=SkillEdit::ReadPaletteEvidence(replacement);
        assert(retained&&(*retained)[0]==incoming[0]&&(*retained)[1][0]==0&&(*retained)[9][0]==13);
        Json fresh={{"skills",{{"heal",0}}}};
        Composable::MergeCapturedRevenantSkillEvidence(Json::object(),fresh,0,0,incoming);
        assert(SkillEdit::ReadPaletteEvidence(fresh)==incoming);
    }
    {
        Composable::Document graph;std::string error;
        Json first={{"id","rev-a"},{"name","Rev A"},{"profession","Revenant"},
            {"specializations",Json::array({Json{{"id",1}},Json{{"id",2}},Json{{"id",3}}})},
            {"legend_codes",{2,8}},{"skills",{{"heal",101}}}};
        Json second=first;second["id"]="rev-b";second["name"]="Rev B";second["specializations"][2]["id"]=4;
        assert(PutLoadout(graph,first,error));assert(PutLoadout(graph,second,error));
        const auto id=graph.loadouts[0].refs.at("legends");
        assert(graph.loadouts[1].refs.at("legends")!=id);
        assert(Composable::EffectiveComponentUsers(graph,"legends",id).size()==1);
        Json projected;
        const Json candidate={{"legend_codes",{2,7,0,8,999}},{"skills",{{"heal",101}}}};
        assert(Composable::ProjectComponentContext(graph,graph.loadouts[1],"legends",candidate,projected,error));
        assert(projected["legend_codes"]==candidate["legend_codes"]&&projected["specializations"][2]["id"]==4);
        assert(projected["skills"]["heal"]==101);
        assert(Composable::Find(graph,"legends",id)->data["legend_codes"]==first["legend_codes"]);
        assert(Composable::ProjectComponentContext(graph,graph.loadouts[0],"legends",Json{{"legend_codes",first["legend_codes"]},{"aquatic_skills",{{"heal",102}}}},projected,error));
        assert(!projected.contains("skills")&&projected["aquatic_skills"]["heal"]==102);
        assert(projected["legend_codes"]==first["legend_codes"]);
    }
    Composable::Document doc;
    std::string err;
    Json a={{"id","a"},{"name","A"},{"profession","Engineer"},
        {"skills",{{"utilities",{1,2,3}}}},
        {"gear",{{"WeaponA1",{{"id",100},{"sigil_id",1},{"sigil2_id",2}}},
                 {"Helm",{{"stat_id",1},{"unknown",42}}}}}};
    Json b=a;b["id"]="b";b["name"]="B";
    assert(PutLoadout(doc,a,err));
    assert(PutLoadout(doc,b,err));
    const auto armor=doc.loadouts[0].refs.at("armor");
    const auto skills=doc.loadouts[0].refs.at("skills");
    assert(doc.loadouts[1].refs.at("armor")==armor);
    assert(doc.loadouts[1].refs.at("skills")==skills);
    auto edited=a;edited["gear"]["Helm"]["stat_id"]=2;
    assert(PutLoadout(doc,edited,err));
    assert(doc.loadouts[0].refs.at("armor")!=armor);
    assert(doc.loadouts[1].refs.at("armor")==armor);
    assert(doc.loadouts[0].refs.at("skills")==skills);
    edited["gear"]["Helm"]["stat_id"]=3;
    const auto privateId=doc.loadouts[0].refs.at("armor");
    assert(PutLoadout(doc,edited,err));
    assert(doc.loadouts[0].refs.at("armor")==privateId);
    assert(PutLoadout(doc,a,err));
    assert(doc.loadouts[0].refs.at("armor")==armor);
    assert(Composable::Find(doc,"armor",privateId)); // no automatic cleanup
    auto swapped=a;swapped["gear"]["WeaponA1"]["sigil_id"]=2;
    swapped["gear"]["WeaponA1"]["sigil2_id"]=1;
    assert(PutLoadout(doc,swapped,err));
    assert(doc.loadouts[0].refs.at("sigils")!=doc.loadouts[1].refs.at("sigils"));
    Json stored={{"gear",{{"Helm",{{"stat_id",1},{"extension",42}}}}}};
    Json baseline={{"gear",{{"Helm",{{"stat_id",1},{"item_id",0}}}}}};
    Json draft=baseline;draft["gear"]["Helm"]["stat_id"]=2;
    auto patched=PatchDraft(stored,baseline,draft);
    assert(!patched["gear"]["Helm"].contains("item_id"));
    assert(patched["gear"]["Helm"]["extension"]==42);
    assert(patched["gear"]["Helm"]["stat_id"]==2);
    auto duplicate=*Composable::Find(doc,"armor",armor);
    duplicate.id="armor:duplicate";duplicate.name="Explicit duplicate";
    doc.components["armor"].push_back(duplicate);
    doc.loadouts[1].refs["armor"]=duplicate.id;
    assert(!ConsolidateExact(doc,"armor",privateId,armor,err));
    assert(ConsolidateExact(doc,"armor",duplicate.id,armor,err));
    assert(!Composable::Find(doc,"armor",duplicate.id));
    assert(doc.loadouts[1].refs.at("armor")==armor);
    auto changedArmor=Composable::Find(doc,"armor",privateId)->data;
    assert(ReuseEditedForLoadout(doc,"a","armor",armor,privateId,changedArmor,err));
    assert(doc.loadouts[0].refs.at("armor")==privateId);
    assert(doc.loadouts[1].refs.at("armor")==armor);
    assert(!ReuseEditedForLoadout(doc,"a","armor",armor,privateId,changedArmor,err));
    assert(!ReuseEditedForLoadout(doc,"a","armor",privateId,armor,changedArmor,err));
    const auto baseId=doc.loadouts[0].refs.at("base_build");
    auto wrongBase=Composable::Find(doc,"base_build",baseId)->data;
    wrongBase["profession"]="Necromancer";
    assert(!Composable::CopyEditedForLoadout(doc,"a","base_build","new-base","New Base",wrongBase,err,baseId));
    assert(doc.loadouts[0].refs.at("base_build")==baseId);
    {
        auto graph=doc;
        auto unused=*Composable::Find(graph,"base_build",baseId);
        unused.id="unused-base";unused.name="Unused Engineer Base";
        graph.components["base_build"].push_back(unused);
        assert(!Composable::UpdateShared(graph,"base_build",unused.id,wrongBase,err));
        assert(!Composable::UpdateSharedNamed(graph,"base_build",unused.id,"Wrong Base",wrongBase,err));
        assert(Composable::Find(graph,"base_build",unused.id)->data==unused.data);
        auto unknown=unused;unknown.id="unknown-base";unknown.name="Unknown Base";unknown.data.erase("profession");
        graph.components["base_build"].push_back(unknown);
        assert(!Composable::Assign(graph,"a","base_build",unknown.id,err));
    }
    assert(VerifiedSkillsProfession(doc,skills)=="Engineer");
    // Aggregate modification must not bypass private/shared Base Build guards.
    auto wrongLoadout=a;wrongLoadout["profession"]="Necromancer";
    const auto before=doc.loadouts[0].refs;
    assert(!PutLoadout(doc,wrongLoadout,err));
    assert(doc.loadouts[0].refs==before);
    assert(Composable::ProfessionOf(doc,doc.loadouts[0])=="Engineer");
    assert(VerifiedSkillsProfession(doc,skills)=="Engineer");
    wrongLoadout["id"]="new-profession";
    assert(PutLoadout(doc,wrongLoadout,err));
    assert(doc.loadouts.back().refs.at("skills")!=skills);
    assert(VerifiedSkillsProfession(doc,"missing").empty());
    assert(Composable::Find(doc,"skills",skills)->data.at("profession")=="Engineer");
    // Profession identity survives loss of all owners and protects unused components.
    {
        auto graph=doc;
        auto independent=*Composable::Find(graph,"skills",skills);
        independent.id="unused-skills";independent.name="Unused Engineer";
        graph.components["skills"].push_back(independent);
        assert(VerifiedSkillsProfession(graph,independent.id)=="Engineer");
        assert(!Composable::Assign(graph,"new-profession","skills",independent.id,err));
        assert(Composable::Assign(graph,"a","skills",independent.id,err));
        auto wrong=independent.data;wrong["profession"]="Necromancer";
        assert(!Composable::UpdateShared(graph,"skills",independent.id,wrong,err));
        const auto packet=Composable::ExportComponent("skills",independent);
        std::string kind;Composable::Component parsed;
        assert(Composable::ImportComponent(packet,kind,parsed,err)&&kind=="skills"&&parsed.data==independent.data);
        graph.components["skills"].push_back({"legacy","Legacy",Json{{"skills",{{"heal",100}}},{"aquatic_skills",{{"elite",101}}}}});
        const auto lookup=[](uint32_t id)->std::optional<std::vector<std::string>>{
            if(id==100||id==101)return std::vector<std::string>{"Elementalist"};
            if(id==102)return std::vector<std::string>{"Necromancer"};
            if(id==103)return std::vector<std::string>{};
            return std::nullopt;
        };
        assert(Composable::RepairSkillsProfessions(graph,lookup));
        const auto& legacy=*Composable::Find(graph,"skills","legacy");
        assert(legacy.data.at("profession")=="Elementalist");
        auto missing=legacy.data;missing.erase("profession");missing["skills"]["heal"]=999;
        assert(Composable::InferSkillsProfession(missing,lookup).profession.empty());
        assert(Composable::InferSkillsProfession(legacy.data,lookup,"Engineer").conflict);
        auto mixed=legacy.data;mixed["aquatic_skills"]["elite"]=102;
        assert(Composable::InferSkillsProfession(mixed,lookup).conflict);
        mixed["aquatic_skills"]["elite"]=103;
        assert(Composable::InferSkillsProfession(mixed,lookup).profession=="Elementalist");
        assert(!Composable::RepairSkillsProfessions(graph,lookup));
        Json flat;
        assert(Composable::Resolve(graph,*Composable::FindLoadout(graph,"a"),flat,err)&&flat.at("profession")=="Engineer");
        auto legacyGraph=doc;
        Composable::Find(legacyGraph,"skills",skills)->data.erase("profession");
        assert(Composable::RepairSkillsProfessions(legacyGraph,lookup));
        assert(Composable::Find(legacyGraph,"skills",skills)->data.at("profession")=="Engineer");
        assert(Composable::Resolve(legacyGraph,*Composable::FindLoadout(legacyGraph,"a"),flat,err)&&flat.at("profession")=="Engineer");
    }
    // Qualified identity is distinct from the flat skill selection. Verify
    // conservative recovery and reference admission, including identical bars.
    {
        const auto context=[](const std::string& p,const std::array<uint32_t,3>& ids)->std::optional<uint32_t>{
            if(p!="Necromancer"||ids[0]!=1||ids[1]!=2)return std::nullopt;
            if(ids[2]==34||ids[2]==60)return ids[2];
            if(ids[2]==3)return 0u;
            return std::nullopt;
        };
        const auto requirement=[](const std::string&,uint32_t id)->std::optional<uint32_t>{
            if(id==100)return 34u;
            if(id==200)return 60u;
            if(id==10)return 0u;
            return std::nullopt;
        };
        auto raw=[](const char* id,uint32_t elite){
            return Json{{"id",id},{"name",id},{"profession","Necromancer"},
                {"specializations",Json::array({Json{{"id",1}},Json{{"id",2}},Json{{"id",elite}}})},
                {"skills",{{"heal",10}}}};
        };
        Composable::Document graph;std::string error;
        assert(PutLoadout(graph,raw("reaper",34),error,{},context));
        assert(PutLoadout(graph,raw("scourge",60),error,{},context));
        assert(PutLoadout(graph,raw("core",3),error,{},context));
        const auto first=graph.loadouts[0].refs.at("skills"),second=graph.loadouts[1].refs.at("skills");
        assert(first!=second);
        const auto* a=Composable::Find(graph,"skills",first);
        const auto* b=Composable::Find(graph,"skills",second);
        assert(Composable::StoredSkillsElite(a->data)==34&&Composable::StoredSkillsElite(b->data)==60);
        assert(Composable::SkillSelectionPayload(a->data)==Composable::SkillSelectionPayload(b->data));
        Json flat;
        assert(Composable::Resolve(graph,graph.loadouts[0],flat,error)&&flat==raw("reaper",34));
        auto mismatch=graph;mismatch.loadouts[0].refs["skills"]=second;
        assert(!Composable::ValidateEditedSkillsOwnership(graph,mismatch,context,error));
        // Changing the elite with an identical core-only bar must replace
        // the Skills identity, not mutate the previous shared component.
        auto requalified=graph;
        auto changedRaw=raw("reaper",60);
        assert(PutUnifiedLoadout(requalified,changedRaw,{},error,{},context));
        assert(Composable::FindLoadout(requalified,"reaper")->refs.at("skills")==second);
        assert(Composable::StoredSkillsElite(Composable::Find(requalified,"skills",first)->data)==34);
        assert(Composable::ValidateEditedSkillsOwnership(graph,requalified,context,error));
        auto staged=graph;
        staged.loadouts[0].refs["base_build"]=graph.loadouts[1].refs.at("base_build");
        assert(PutUnifiedLoadout(staged,changedRaw,{},error,{},context,true));
        assert(Composable::FindLoadout(staged,"reaper")->refs.at("skills")==second);
        auto legacy=graph;
        Composable::Find(legacy,"skills",first)->data.erase("skills_elite_id");
        assert(Composable::RepairSkillsSpecializations(legacy,context,requirement));
        assert(Composable::StoredSkillsElite(Composable::Find(legacy,"skills",first)->data)==34);
        auto mixed=graph;
        Composable::Find(mixed,"skills",first)->data.erase("skills_elite_id");
        mixed.loadouts[1].refs["skills"]=first;
        assert(!Composable::RepairSkillsSpecializations(mixed,context,requirement));
        graph.components["skills"].push_back({"unowned","Unowned",Json{{"profession","Necromancer"},{"skills",{{"heal",100}}}}});
        graph.components["skills"].push_back({"core-only","Core only",Json{{"profession","Necromancer"},{"skills",{{"heal",10}}}}});
        assert(Composable::RepairSkillsSpecializations(graph,context,requirement));
        assert(Composable::StoredSkillsElite(Composable::Find(graph,"skills","unowned")->data)==34);
        assert(!Composable::StoredSkillsElite(Composable::Find(graph,"skills","core-only")->data));
        auto edit=Composable::Find(graph,"skills",first)->data;edit["skills_elite_id"]=60;
        assert(!Composable::UpdateShared(graph,"skills",first,edit,error));
        const auto packet=Composable::ExportComponent("skills",*Composable::Find(graph,"skills",first));
        std::string kind;Composable::Component restored;
        assert(Composable::ImportComponent(packet,kind,restored,error)&&Composable::StoredSkillsElite(restored.data)==34);
        Json portable;
        assert(Composable::ExportPortableLoadout(graph,"reaper",portable,error));
        portable["components"]["skills"]["data"].erase("skills_elite_id");
        assert(Composable::ImportPortableLoadout(graph,portable,"reaper-import",error,context));
        assert(Composable::FindLoadout(graph,"reaper-import")->refs.at("skills")==first);
        portable["components"]["base_build"]["data"]["specializations"][2]["id"]=60;
        assert(Composable::ImportPortableLoadout(graph,portable,"scourge-import",error,context));
        assert(Composable::FindLoadout(graph,"scourge-import")->refs.at("skills")==second);
        portable["components"]["skills"]["data"]["skills_elite_id"]=34;
        assert(Composable::ImportPortableLoadout(graph,portable,"anomalous-import",error,context));
        assert(Composable::FindLoadout(graph,"anomalous-import")->refs.at("skills")!=first);
        // Identical ordinary Skills still require both owner sets to be
        // currently qualified; no new ownership is certified by equality.
        auto duplicateGraph=graph;
        auto same=*Composable::Find(duplicateGraph,"skills",first);
        same.id="same-skills";same.name="Same skills";
        duplicateGraph.components["skills"].push_back(same);
        Composable::FindLoadout(duplicateGraph,"reaper-import")->refs["skills"]=same.id;
        assert(ConsolidationAllowed(duplicateGraph,"skills",same.id,first,error,context));
        auto invalidDuplicate=duplicateGraph;
        Composable::FindLoadout(invalidDuplicate,"scourge")->refs["skills"]=same.id;
        const auto invalidSnapshot=Composable::ToJson(invalidDuplicate);
        assert(!ConsolidateExact(invalidDuplicate,"skills",same.id,first,error,context));
        assert(Composable::ToJson(invalidDuplicate)==invalidSnapshot);
        assert(ConsolidateExact(duplicateGraph,"skills",same.id,first,error,context));
        assert(EditIndex(graph).Matches("skills",Composable::Find(graph,"skills","core-only")->data,"Necromancer",true).empty());
        auto unresolved=*Composable::Find(graph,"skills","core-only");
        unresolved.id="core-only-copy";unresolved.name="Core only copy";
        graph.components["skills"].push_back(unresolved);
        const auto unresolvedGraph=Composable::ToJson(graph);
        assert(!ConsolidateExact(graph,"skills","core-only-copy","core-only",error));
        assert(Composable::ToJson(graph)==unresolvedGraph);
    }
    // Final-graph admission catches both standalone and composed manual
    // edits, including shared Base Build changes. Old anomalies are retained.
    {
        using namespace AlterEgo;
        const auto context=[](const std::string& p,const std::array<uint32_t,3>& ids)->std::optional<uint32_t>{
            if(p!="Necromancer"||ids[0]!=1||ids[1]!=2)return std::nullopt;
            if(ids[2]==34||ids[2]==60)return ids[2];
            if(ids[2]==3)return 0u;
            return std::nullopt;
        };
        const auto admit=[](const std::string& p,const char* role,std::optional<uint32_t> elite,bool aquatic,uint32_t id){
            const uint32_t required=id==100?34u:id==200?60u:0u;
            const char* type=id==300?"Utility":"Heal";
            if(id==999)return SkillEdit::ContextVerdict::Unknown;
            return SkillEdit::OrdinarySkillContextVerdict(p,role,elite,aquatic,id,type,{"Necromancer"},required,false);
        };
        auto raw=[](const char* id,uint32_t elite,uint32_t heal){
            return Json{{"id",id},{"name",id},{"profession","Necromancer"},
                {"specializations",Json::array({Json{{"id",1}},Json{{"id",2}},Json{{"id",elite}}})},
                {"skills",{{"heal",heal}}}};
        };
        Composable::Document graph;std::string error;
        assert(PutLoadout(graph,raw("one",34,100),error));
        assert(PutLoadout(graph,raw("two",34,100),error));
        auto valid=[&](const auto& candidate){
            return Composable::ValidateEditedOrdinarySkills(graph,candidate,context,admit,error);
        };
        const auto& l=graph.loadouts.front();
        const auto base=l.refs.at("base_build"),skill=l.refs.at("skills");
        auto change=graph;
        Composable::Find(change,"base_build",base)->data["specializations"][2]["id"]=60;
        assert(!valid(change)); // retained Reaper heal cannot accompany Scourge
        Composable::Find(change,"skills",skill)->data["skills"]["heal"]=200;
        assert(valid(change)); // paired change across all shared owners
        change=graph;
        Composable::Find(change,"skills",skill)->data["skills"]["heal"]=200;
        assert(!valid(change));
        Composable::Find(change,"skills",skill)->data["skills"]["heal"]=999;
        assert(!valid(change));
        Composable::Find(change,"skills",skill)->data["skills"]["heal"]=300;
        assert(!valid(change)); // wrong role
        change=graph;Composable::Find(change,"skills",skill)->data["skills"]["heal"]=0;
        assert(valid(change)); // explicit clear
        change=graph;change.components["skills"].push_back({"unused","Unused",Json{{"profession","Necromancer"},{"skills",{{"heal",100}}}}});
        assert(!valid(change)); // no established specialization for a new unused component
        change=graph;change.loadouts[0].metadata["name"]="Renamed";
        assert(valid(change));
        auto legacy=graph;
        Composable::Find(legacy,"skills",skill)->data["skills"]["heal"]=999;
        auto renamed=legacy;renamed.loadouts[0].metadata["name"]="Legacy";
        assert(Composable::ValidateEditedOrdinarySkills(legacy,renamed,context,admit,error));
        auto transitioned=legacy;
        Composable::Find(transitioned,"base_build",base)->data["specializations"][2]["id"]=60;
        assert(Composable::ValidateEditedOrdinarySkills(legacy,transitioned,context,admit,error));
        Composable::Find(transitioned,"skills",skill)->data["skills"]["heal"]=100;
        assert(!Composable::ValidateEditedOrdinarySkills(legacy,transitioned,context,admit,error));
        auto reassigned=graph;
        auto replacement=*Composable::Find(graph,"base_build",base);
        replacement.id="same-elite-base";replacement.name="Another Base";
        reassigned.components["base_build"].push_back(replacement);
        reassigned.loadouts[0].refs["base_build"]=replacement.id;
        assert(!Composable::ValidateEditedSkillsOwnership(graph,reassigned,context,error));
        assert(valid(reassigned));
    }
    // Manual Revenant admission checks both environments and preserves wire evidence.
    {
        auto canonical=[](uint32_t id){return id>=13&&id<=19?id-12:id;};
        auto context=[](const std::array<uint32_t,3>& ids)->SkillEdit::EliteContext{
            if(ids[2]==34)return std::string("Herald");
            if(ids[2]==60)return std::string("Renegade");
            return std::nullopt;
        };
        auto numeric=[](const std::string&,const std::array<uint32_t,3>& ids)->std::optional<uint32_t>{return ids[2];};
        Json raw={{"id","rev"},{"name","Rev"},{"profession","Revenant"},
            {"specializations",Json::array({Json{{"id",1}},Json{{"id",2}},Json{{"id",34}}})},
            {"skills",{{"heal",100}}},{"legend_codes",Json::array({1,2,3,4})}};
        Composable::Document graph;std::string error;
        assert(PutLoadout(graph,raw,error,{},numeric));
        const auto refs=graph.loadouts.front().refs;
        assert(!refs.count("skills"));
        const auto stanceId=refs.at("legends");
        auto valid=[&](const auto& candidate){return Composable::ValidateEditedRevenantContext(graph,candidate,context,canonical,error);};
        auto candidate=graph;
        Composable::Find(candidate,"legends",stanceId)->data["skills"]["heal"]=999;
        assert(!valid(candidate));
        candidate=graph;Composable::Find(candidate,"legends",stanceId)->data["legend_codes"][1]=6;
        assert(!valid(candidate)); // partner-only change must not certify stale skills
        candidate=graph;Composable::Find(candidate,"base_build",refs.at("base_build"))->data["specializations"][2]["id"]=60;
        assert(!valid(candidate));
        candidate=graph;assert(Composable::CopyForLoadout(candidate,"rev","legends","rev-copy","Copy",error));
        assert(valid(candidate));
        Composable::Find(candidate,"legends","rev-copy")->data["rev_active_palettes"]=Json::array();
        assert(!valid(candidate));
        candidate=graph;candidate.components["legends"].push_back({"unknown","Unknown",Json{{"legend_codes",Json::array({99,2})}}});
        assert(!valid(candidate));
        candidate=graph;candidate.loadouts.front().metadata["name"]="Renamed";assert(valid(candidate));
        candidate=graph;auto newOwner=candidate.loadouts.front();
        newOwner.id="rev-new";newOwner.metadata["id"]=newOwner.id;
        candidate.loadouts.push_back(newOwner);assert(valid(candidate));
        auto incompatibleBase=*Composable::Find(graph,"base_build",refs.at("base_build"));
        incompatibleBase.id="rev-new-base";incompatibleBase.data["specializations"][2]["id"]=60;
        candidate.components["base_build"].push_back(incompatibleBase);
        candidate.loadouts.back().refs["base_build"]=incompatibleBase.id;assert(!valid(candidate));
        auto withUnused=graph;
        withUnused.components["legends"].push_back({"unused-rev","Unused",Json{{"legend_codes",Json::array({5,2,3,1})}}});
        auto newAssignment=withUnused;newAssignment.loadouts.push_back(newOwner);
        newAssignment.loadouts.back().refs["legends"]="unused-rev";
        assert(!Composable::ValidateEditedRevenantContext(withUnused,newAssignment,context,canonical,error));
        auto recorded=*Composable::Find(graph,"legends",stanceId);
        recorded.id="different-context";recorded.name="Different context";
        RevenantActivePaletteEvidence palettes{};
        palettes[0]={4572,100,2,1,34};
        recorded.data["rev_active_palettes"]=palettes;
        auto withRecorded=graph;withRecorded.components["legends"].push_back(recorded);
        auto assigned=withRecorded;assigned.loadouts.front().refs["legends"]=recorded.id;
        assert(!Composable::ValidateEditedRevenantContext(withRecorded,assigned,context,canonical,error));
        auto addedRecorded=withRecorded;addedRecorded.loadouts.push_back(newOwner);
        addedRecorded.loadouts.back().refs["legends"]=recorded.id;
        assert(!Composable::ValidateEditedRevenantContext(withRecorded,addedRecorded,context,canonical,error));
        // Pair-only configurations retain normal specialization gating.
        auto empty=graph;Composable::Find(empty,"legends",stanceId)->data.erase("skills");
        auto changed=empty;Composable::Find(changed,"legends",stanceId)->data["legend_codes"][2]=5;
        assert(!Composable::ValidateEditedRevenantContext(empty,changed,context,canonical,error));
        changed=empty;Composable::Find(changed,"base_build",refs.at("base_build"))->data["specializations"][2]["id"]=60;
        assert(!Composable::ValidateEditedRevenantContext(empty,changed,context,canonical,error));
        Composable::Find(changed,"legends",stanceId)->data["legend_codes"][0]=5;
        assert(Composable::ValidateEditedRevenantContext(empty,changed,context,canonical,error));
    }
    // Exact utility permutations, shared by standalone and aggregate editors.
    // The source palette bytes move with their typed IDs; all other fields
    // and independently recorded environment groups must remain unchanged.
    {
        using namespace AlterEgo;
        const auto canonical=[](uint32_t id){return id>=13&&id<=19?id-12:id;};
        const auto context=[](const std::array<uint32_t,3>& ids)->SkillEdit::EliteContext{
            if(ids[2]==34)return std::string("Herald");
            if(ids[2]==60)return std::string("Renegade");
            return std::nullopt;
        };
        const auto resolve=[](uint16_t palette,uint32_t legend,int env,int slot)->uint32_t{
            if(slot<1||slot>3||palette<101||palette>103||!legend)return 0;
            return 1000u*legend+100u*env+palette;
        };
        RevenantActivePaletteEvidence palettes{};
        for(size_t env=0;env<2;++env)for(size_t i=0;i<3;++i){
            const uint32_t legend=env?3:1,partner=env?4:2;
            const uint32_t palette=101+static_cast<uint32_t>(i);
            palettes[env*5+i+1]={palette,resolve(palette,legend,env,i+1),legend,partner,34};
        }
        Json raw={{"id","order"},{"name","Order"},{"profession","Revenant"},
            {"specializations",Json::array({Json{{"id",1}},Json{{"id",2}},Json{{"id",34}}})},
            {"legend_codes",{1,2,3,4}},
            {"skills",{{"heal",42},{"utilities",{1101,1102,1103}},{"elite",43}}},
            {"aquatic_skills",{{"heal",44},{"utilities",{3201,3202,3203}},{"elite",45}}},
            {"rev_active_palettes",palettes},{"inactive_rev_skills",{101,102,103,103,102,101}},
            {"rev_inactive_context",Json::array({Json::array({1,2,34}),Json::array({3,4,34})})}};
        Composable::Document graph;std::string error;
        assert(PutLoadout(graph,raw,error));
        const auto stance=graph.loadouts.front().refs.at("legends");
        const auto original=Composable::Find(graph,"legends",stance)->data;
        auto changed=original;
        assert(SkillEdit::ReorderRecordedStanceUtilities(changed,0,false,{1,0,2},resolve,canonical));
        assert(changed["skills"]["utilities"]==Json::array({1102,1101,1103}));
        assert(changed["rev_active_palettes"][1]==original["rev_active_palettes"][2]);
        assert(changed["rev_active_palettes"][2]==original["rev_active_palettes"][1]);
        assert(changed["aquatic_skills"]==original["aquatic_skills"]);
        assert(changed["inactive_rev_skills"]==original["inactive_rev_skills"]);
        assert(SkillEdit::ReorderRecordedStanceUtilities(changed,1,true,{2,0,1},resolve,canonical));
        assert(changed["inactive_rev_skills"]==Json::array({101,102,103,101,103,102}));
        std::vector<LegendPaletteContext> qualified;
        assert(SkillEdit::RecordedStanceUtilityPermutation(original,changed,resolve,canonical,qualified)&&qualified.size()==2);
        auto tampered=changed;tampered["skills"]["heal"]=99;
        assert(!SkillEdit::RecordedStanceUtilityPermutation(original,tampered,resolve,canonical,qualified));
        tampered=changed;tampered["rev_active_palettes"][1][0]=103;
        assert(!SkillEdit::RecordedStanceUtilityPermutation(original,tampered,resolve,canonical,qualified));
        tampered=original;tampered["legend_codes"][1]=8;
        const auto before=tampered;
        assert(!SkillEdit::ReorderRecordedStanceUtilities(tampered,0,false,{1,0,2},resolve,canonical)&&tampered==before);
        tampered=original;tampered["rev_active_palettes"][2][1]=0;
        const auto missing=tampered;
        assert(!SkillEdit::ReorderRecordedStanceUtilities(tampered,0,false,{1,0,2},resolve,canonical)&&tampered==missing);
        const auto slotSensitive=[&](uint16_t palette,uint32_t legend,int env,int slot)->uint32_t{
            return palette==101&&slot!=1?0:resolve(palette,legend,env,slot);
        };
        tampered=original;
        assert(!SkillEdit::ReorderRecordedStanceUtilities(tampered,0,false,{1,0,2},slotSensitive,canonical)&&tampered==original);
        auto candidate=graph;Composable::Find(candidate,"legends",stance)->data=changed;
        assert(Composable::ValidateEditedRevenantContext(graph,candidate,context,canonical,error,resolve));
        assert(!Composable::ValidateEditedRevenantContext(graph,candidate,context,canonical,error));
        // A private component copy is admitted only for the qualified owner.
        candidate=graph;
        assert(Composable::CopyEditedForLoadout(candidate,"order","legends","private-order","Private order",changed,error));
        assert(Composable::ValidateEditedRevenantContext(graph,candidate,context,canonical,error,resolve));
        assert(Composable::Find(candidate,"legends",stance)->data==original);
        // A captured bar with no native evidence can reorder only with
        // positive contextual resolution. No native bytes are manufactured.
        auto capturedRaw=raw;capturedRaw.erase("rev_active_palettes");
        Composable::Document captured;assert(PutLoadout(captured,capturedRaw,error));
        const auto capturedId=captured.loadouts.front().refs.at("legends");
        const auto capturedOriginal=Composable::Find(captured,"legends",capturedId)->data;
        const auto reverse=[&](uint32_t id,uint32_t legend,int env,int slot)->uint16_t{
            for(uint16_t palette=101;palette<=103;++palette)
                if(resolve(palette,legend,env,slot)==id)return palette;
            return 0;
        };
        auto wireless=capturedOriginal;
        assert(!SkillEdit::ReorderRecordedStanceUtilities(wireless,0,false,{1,0,2},resolve,canonical,reverse));
        assert(wireless==capturedOriginal);
        assert(SkillEdit::ReorderRecordedStanceUtilities(wireless,0,false,{1,0,2},resolve,canonical,reverse,34));
        assert(wireless["skills"]["utilities"]==Json::array({1102,1101,1103}));
        assert(!wireless.contains("rev_active_palettes"));
        assert(wireless["aquatic_skills"]==capturedOriginal["aquatic_skills"]);
        assert(wireless["inactive_rev_skills"]==capturedOriginal["inactive_rev_skills"]);
        auto wirelessGraph=captured;Composable::Find(wirelessGraph,"legends",capturedId)->data=wireless;
        assert(Composable::ValidateEditedRevenantContext(captured,wirelessGraph,context,canonical,error,resolve,reverse));
        assert(!Composable::ValidateEditedRevenantContext(captured,wirelessGraph,context,canonical,error,resolve));
        auto bad=wireless;bad["skills"]["utilities"][0]=999;
        Composable::Find(wirelessGraph,"legends",capturedId)->data=bad;
        assert(!Composable::ValidateEditedRevenantContext(captured,wirelessGraph,context,canonical,error,resolve,reverse));
        wirelessGraph=captured;
        assert(Composable::CopyEditedForLoadout(wirelessGraph,"order","legends","private-wireless","Private captured order",wireless,error));
        assert(Composable::ValidateEditedRevenantContext(captured,wirelessGraph,context,canonical,error,resolve,reverse));
        assert(Composable::Find(wirelessGraph,"legends",capturedId)->data==capturedOriginal);
        // A historically imported incompatible elite stance is not
        // authorized for a new edit merely because its IDs are unchanged.
        auto incompatible=captured;
        auto* wrongBase=Composable::Find(incompatible,"base_build",incompatible.loadouts.front().refs.at("base_build"));
        wrongBase->data["specializations"][2]["id"]=60;
        const auto incompatibleOriginal=Composable::Find(incompatible,"legends",capturedId)->data;
        auto invalidOrder=incompatibleOriginal;
        assert(SkillEdit::ReorderRecordedStanceUtilities(invalidOrder,0,false,{1,0,2},resolve,canonical,reverse,60));
        auto invalidGraph=incompatible;
        Composable::Find(invalidGraph,"legends",capturedId)->data=invalidOrder;
        assert(!Composable::ValidateEditedRevenantContext(incompatible,invalidGraph,context,canonical,error,resolve,reverse));
        // Context transitions preserve exact old evidence and isolate
        // environments. Returning restores the archived configuration.
        auto transition=original;
        assert(SkillEdit::TransitionStanceContext(transition,Json::array({1,6,3,4}),34,34));
        assert(SkillEdit::UnresolvedStanceEnvironments(transition)==1);
        assert(transition["skills"]["utilities"]==Json::array({0,0,0}));
        assert(transition["aquatic_skills"]==original["aquatic_skills"]);
        assert(transition["rev_active_palettes"][6]==original["rev_active_palettes"][6]);
        assert(transition["rev_stance_archive"][0]["bar"]==original["skills"]);
        // Configure only a complete positively resolved manual bar. No new
        // native evidence is added; the archive and other environment survive.
        const auto fullResolve=[&](uint16_t palette,uint32_t legend,int env,int slot)->uint32_t{
            if(slot==0&&palette==100)return 1000u*legend+100u*env+100;
            if(slot==4&&palette==104)return 1000u*legend+100u*env+104;
            return resolve(palette,legend,env,slot);
        };
        const auto fullReverse=[&](uint32_t id,uint32_t legend,int env,int slot)->uint16_t{
            for(uint16_t palette=100;palette<=104;++palette)
                if(fullResolve(palette,legend,env,slot)==id)return palette;
            return 0;
        };
        // Both positions share positive five-role qualification; no
        // original native evidence is required for a manual candidate.
        assert(SkillEdit::QualifiedStanceBar(transition,0,0,{1100,1101,1102,1103,1104},fullResolve,canonical,fullReverse,34));
        assert(SkillEdit::QualifiedStanceBar(transition,0,1,{6100,6103,6101,6102,6104},fullResolve,canonical,fullReverse,34));
        assert(SkillEdit::QualifiedStanceBar(transition,1,1,{4200,4202,4201,4203,4204},fullResolve,canonical,fullReverse,34));
        assert(!SkillEdit::QualifiedStanceBar(transition,0,1,{1100,1101,1102,1103,1104},fullResolve,canonical,fullReverse,34));
        assert(!SkillEdit::QualifiedStanceBar(transition,0,1,{6104,6101,6102,6103,6100},fullResolve,canonical,fullReverse,34));
        assert(!SkillEdit::QualifiedStanceBar(transition,0,2,{6100,6101,6102,6103,6104},fullResolve,canonical,fullReverse,34));
        // The second position is independently configurable before the first.
        auto second=transition;
        assert(SkillEdit::ConfigureStanceBar(second,0,1,{6100,6103,6101,6102,6104},fullResolve,canonical,fullReverse,34));
        assert(!second.contains("skills"));
        assert(second["rev_second_skills"]["utilities"]==Json::array({6103,6101,6102}));
        assert(second["rev_second_skills"]["context"]==Json::array({1,6,34}));
        assert(second["inactive_rev_skills"]==transition["inactive_rev_skills"]);
        assert(second["rev_stance_archive"]==transition["rev_stance_archive"]);
        auto secondGraph=graph;Composable::Find(secondGraph,"legends",stance)->data=second;
        assert(Composable::ValidateEditedRevenantContext(graph,secondGraph,context,canonical,error,fullResolve,fullReverse));
        assert(SkillEdit::ConfigureStanceBar(second,0,0,{1100,1102,1101,1103,1104},fullResolve,canonical,fullReverse,34));
        assert(SkillEdit::ReorderRecordedStanceUtilities(second,0,true,{2,0,1},fullResolve,canonical,fullReverse,34));
        assert(second["rev_second_skills"]["utilities"]==Json::array({6102,6103,6101}));
        assert(second["inactive_rev_skills"]==transition["inactive_rev_skills"]);
        Composable::Find(secondGraph,"legends",stance)->data=second;
        assert(Composable::ValidateEditedRevenantContext(graph,secondGraph,context,canonical,error,fullResolve,fullReverse));
        auto projected=SkillEdit::ReadInactivePalettes(second);
        auto projectedContext=SkillEdit::ReadInactiveLegendContext(second);
        assert(SkillEdit::ProjectManualSecondStancePalettes(second,34,fullResolve,canonical,fullReverse,projected,projectedContext));
        assert((*projected)[0]==102&&(*projected)[1]==103&&(*projected)[2]==101);
        assert((*projectedContext)[0]==(LegendPaletteContext{1,6,34}));
        auto tamperedSecond=second;tamperedSecond["rev_second_skills"]["context"][2]=60;
        Composable::Find(secondGraph,"legends",stance)->data=tamperedSecond;
        assert(!Composable::ValidateEditedRevenantContext(graph,secondGraph,context,canonical,error,fullResolve,fullReverse));
        auto restoredSecond=second;
        assert(SkillEdit::TransitionStanceContext(restoredSecond,original["legend_codes"],34,34));
        assert(!restoredSecond.contains("rev_second_skills"));
        assert(SkillEdit::TransitionStanceContext(restoredSecond,second["legend_codes"],34,34));
        assert(restoredSecond["rev_second_skills"]==second["rev_second_skills"]);
        // A configured intermediate pair may be archived and restored in
        // the same unsaved draft. Preserve both environments and wire rows;
        // the final admission must reconstruct, not trust, each new row.
        auto roundTrip=second;
        assert(SkillEdit::TransitionStanceContext(roundTrip,original["legend_codes"],34,34));
        auto roundGraph=graph;
        Composable::Find(roundGraph,"legends",stance)->data=roundTrip;
        assert(Composable::ValidateEditedRevenantContext(graph,roundGraph,context,canonical,error,fullResolve,fullReverse));
        assert(roundTrip["skills"]==original["skills"]);
        assert(roundTrip["rev_active_palettes"]==original["rev_active_palettes"]);
        const auto archived=roundTrip["rev_stance_archive"][0];
        assert(archived["context"]==Json::array({1,6,34}));
        assert(archived["second_bar"]==second["rev_second_skills"]);
        assert(archived["bar"]==second["skills"]);
        auto forgedArchive=roundTrip;
        forgedArchive["rev_stance_archive"][0]["bar"]["heal"]=999;
        Composable::Find(roundGraph,"legends",stance)->data=forgedArchive;
        assert(!Composable::ValidateEditedRevenantContext(graph,roundGraph,context,canonical,error,fullResolve,fullReverse));
        forgedArchive=roundTrip;
        forgedArchive["rev_stance_archive"][0]["active"][0]={100,1100,1,6,34};
        Composable::Find(roundGraph,"legends",stance)->data=forgedArchive;
        assert(!Composable::ValidateEditedRevenantContext(graph,roundGraph,context,canonical,error,fullResolve,fullReverse));
        forgedArchive=roundTrip;
        forgedArchive["rev_stance_archive"][0]["context"][2]=60;
        forgedArchive["rev_stance_archive"][0]["second_bar"]["context"][2]=60;
        Composable::Find(roundGraph,"legends",stance)->data=forgedArchive;
        assert(!Composable::ValidateEditedRevenantContext(graph,roundGraph,context,canonical,error,fullResolve,fullReverse));
        auto thirdContext=roundTrip;
        assert(SkillEdit::TransitionStanceContext(thirdContext,Json::array({2,6,3,4}),34,34));
        assert(SkillEdit::ConfigureStanceBar(thirdContext,0,0,{2100,2101,2102,2103,2104},fullResolve,canonical,fullReverse,34));
        Composable::Find(roundGraph,"legends",stance)->data=thirdContext;
        assert(Composable::ValidateEditedRevenantContext(graph,roundGraph,context,canonical,error,fullResolve,fullReverse));
        assert(!Composable::ValidateEditedRevenantContext(graph,roundGraph,context,canonical,error,fullResolve));
        auto dropped=thirdContext;
        dropped["rev_stance_archive"].erase(dropped["rev_stance_archive"].begin());
        Composable::Find(roundGraph,"legends",stance)->data=dropped;
        assert(!Composable::ValidateEditedRevenantContext(graph,roundGraph,context,canonical,error,fullResolve,fullReverse));
        auto configured=transition;
        assert(!SkillEdit::ConfigureActiveStanceBar(configured,0,{1100,1101,1101,1103,1104},fullResolve,canonical,fullReverse,34));
        assert(!SkillEdit::ConfigureActiveStanceBar(configured,0,{1100,2101,1102,1103,1104},fullResolve,canonical,fullReverse,34));
        assert(configured==transition);
        assert(SkillEdit::ConfigureActiveStanceBar(configured,0,{1100,1103,1102,1101,1104},fullResolve,canonical,fullReverse,34));
        assert(configured["rev_stance_archive"]==transition["rev_stance_archive"]);
        assert(configured["rev_active_palettes"]==transition["rev_active_palettes"]);
        assert(configured["aquatic_skills"]==transition["aquatic_skills"]);
        assert(SkillEdit::UnresolvedStanceEnvironments(configured)==0);
        auto configuredGraph=graph;Composable::Find(configuredGraph,"legends",stance)->data=configured;
        assert(Composable::ValidateEditedRevenantContext(graph,configuredGraph,context,canonical,error,fullResolve,fullReverse));
        assert(!Composable::ValidateEditedRevenantContext(graph,configuredGraph,context,canonical,error,fullResolve));
        auto configuredFromTransition=graph;Composable::Find(configuredFromTransition,"legends",stance)->data=transition;
        assert(Composable::ValidateEditedRevenantContext(configuredFromTransition,configuredGraph,context,canonical,error,fullResolve,fullReverse));
        // Configure a new bar and reorder other recorded groups in one draft.
        auto combined=configured;
        assert(SkillEdit::ReorderRecordedStanceUtilities(combined,1,false,{1,0,2},fullResolve,canonical,fullReverse,34));
        assert(SkillEdit::ReorderRecordedStanceUtilities(combined,1,true,{2,0,1},fullResolve,canonical,fullReverse,34));
        auto combinedGraph=graph;Composable::Find(combinedGraph,"legends",stance)->data=combined;
        assert(Composable::ValidateEditedRevenantContext(graph,combinedGraph,context,canonical,error,fullResolve,fullReverse));
        assert(Composable::ValidateEditedRevenantContext(configuredFromTransition,combinedGraph,context,canonical,error,fullResolve,fullReverse));
        auto forgedCombined=combined;forgedCombined["aquatic_skills"]["heal"]=999;
        Composable::Find(combinedGraph,"legends",stance)->data=forgedCombined;
        assert(!Composable::ValidateEditedRevenantContext(graph,combinedGraph,context,canonical,error,fullResolve,fullReverse));
        auto fabricated=configured;fabricated["rev_active_palettes"][0]={100,1100,1,6,34};
        Composable::Find(configuredGraph,"legends",stance)->data=fabricated;
        assert(!Composable::ValidateEditedRevenantContext(graph,configuredGraph,context,canonical,error,fullResolve,fullReverse));
        auto transitionedGraph=graph;Composable::Find(transitionedGraph,"legends",stance)->data=transition;
        assert(Composable::ValidateEditedRevenantContext(graph,transitionedGraph,context,canonical,error,resolve,reverse));
        auto forged=transition;forged["skills"]["heal"]=999;
        Composable::Find(transitionedGraph,"legends",stance)->data=forged;
        assert(!Composable::ValidateEditedRevenantContext(graph,transitionedGraph,context,canonical,error,resolve,reverse));
        auto intermediate=transition;
        assert(SkillEdit::TransitionStanceContext(intermediate,Json::array({2,6,3,4}),34,34));
        assert(intermediate["rev_stance_archive"]==transition["rev_stance_archive"]);
        assert(SkillEdit::TransitionStanceContext(intermediate,original["legend_codes"],34,34));
        assert(intermediate==original);
        transitionedGraph=graph;
        assert(Composable::CopyEditedForLoadout(transitionedGraph,"order","legends","private-transition","Private transition",transition,error));
        assert(Composable::ValidateEditedRevenantContext(graph,transitionedGraph,context,canonical,error,resolve,reverse));
        assert(Composable::Find(transitionedGraph,"legends",stance)->data==original);
        // Specialization changes preserve core choices and archive both
        // affected environments. Replacing the owner cannot certify stale bars.
        auto specialized=original;
        const auto newPairs=SkillEdit::ReconcileStanceChoices(original["legend_codes"],context({1,2,60}),canonical);
        assert(newPairs==Json::array({0,2,3,4}));
        assert(SkillEdit::TransitionStanceContext(specialized,newPairs,34,60));
        assert(SkillEdit::UnresolvedStanceEnvironments(specialized)==3);
        auto specGraph=graph;
        Composable::Find(specGraph,"base_build",specGraph.loadouts.front().refs.at("base_build"))->data["specializations"][2]["id"]=60;
        Composable::Find(specGraph,"legends",stance)->data=specialized;
        assert(Composable::ValidateEditedRevenantContext(graph,specGraph,context,canonical,error,resolve,reverse));
        // A complete intermediate elite configuration is admissible even
        // when the final specialization returns to the original context.
        auto crossed=original;
        assert(SkillEdit::TransitionStanceContext(crossed,Json::array({5,2,3,4}),34,60));
        assert(SkillEdit::ConfigureStanceBar(crossed,0,0,{5100,5101,5102,5103,5104},fullResolve,canonical,fullReverse,60));
        assert(SkillEdit::ConfigureStanceBar(crossed,0,1,{2100,2101,2102,2103,2104},fullResolve,canonical,fullReverse,60));
        assert(SkillEdit::ConfigureStanceBar(crossed,1,0,{3200,3201,3202,3203,3204},fullResolve,canonical,fullReverse,60));
        assert(SkillEdit::TransitionStanceContext(crossed,original["legend_codes"],60,34));
        auto crossGraph=graph;
        Composable::Find(crossGraph,"legends",stance)->data=crossed;
        assert(Composable::ValidateEditedRevenantContext(graph,crossGraph,context,canonical,error,fullResolve,fullReverse));
        assert(crossed["skills"]==original["skills"]&&crossed["aquatic_skills"]==original["aquatic_skills"]);
        assert(crossed["rev_active_palettes"]==original["rev_active_palettes"]);
        const auto noIntermediateSpec=[&](const std::array<uint32_t,3>& ids)->SkillEdit::EliteContext{
            return ids[2]==60?std::nullopt:context(ids);
        };
        assert(!Composable::ValidateEditedRevenantContext(graph,crossGraph,noIntermediateSpec,canonical,error,fullResolve,fullReverse));
        // Shared Base Build transitions affect every owner, preserving the
        // original Stances for owners whose Base Build does not change.
        auto sharedBase=graph;
        assert(Composable::DuplicateLoadout(sharedBase,"order","peer-order","Peer",10,error));
        assert(Composable::DuplicateLoadout(sharedBase,"order","unaffected-order","Unaffected",11,error));
        const auto baseId=sharedBase.loadouts.front().refs.at("base_build");
        auto otherBase=*Composable::Find(sharedBase,"base_build",baseId);
        otherBase.id="unaffected-base";sharedBase.components["base_build"].push_back(otherBase);
        Composable::FindLoadout(sharedBase,"unaffected-order")->refs["base_build"]=otherBase.id;
        auto targetBase=Composable::Find(sharedBase,"base_build",baseId)->data;
        targetBase["specializations"][2]["id"]=60;
        Json review;
        assert(PlanBaseStanceTransitions(sharedBase,baseId,targetBase,{},{},context,canonical,review,error)&&review.size()==2);
        Json privateReview;
        assert(PlanBaseStanceTransitions(sharedBase,baseId,targetBase,"order",{},context,canonical,privateReview,error)&&privateReview.size()==1);
        auto staleReview=review;staleReview[0]["after"]["skills"]["heal"]=999;
        Json checked;
        assert(!ReviewedBaseStanceTransitions(sharedBase,baseId,targetBase,{},context,canonical,&staleReview,checked,error));
        assert(ReviewedBaseStanceTransitions(sharedBase,baseId,targetBase,{},context,canonical,&review,checked,error));
        auto propagated=sharedBase;Composable::Find(propagated,"base_build",baseId)->data=targetBase;
        assert(ApplyBaseStanceTransitions(propagated,review,error));
        const auto changedId=Composable::FindLoadout(propagated,"order")->refs.at("legends");
        assert(changedId!=stance&&Composable::FindLoadout(propagated,"peer-order")->refs.at("legends")==changedId);
        assert(Composable::FindLoadout(propagated,"unaffected-order")->refs.at("legends")==stance);
        assert(Composable::Find(propagated,"legends",stance)->data==original);
        assert(Composable::Find(propagated,"legends",changedId)->data==specialized);
        assert(Composable::ValidateEditedRevenantContext(sharedBase,propagated,context,canonical,error,resolve,reverse));
        auto allChanged=sharedBase;
        Composable::FindLoadout(allChanged,"unaffected-order")->refs["base_build"]=baseId;
        auto wholePlan=Json::array();
        assert(PlanBaseStanceTransitions(allChanged,baseId,targetBase,{},{},context,canonical,wholePlan,error)&&wholePlan.size()==3);
        auto allAfter=allChanged;Composable::Find(allAfter,"base_build",baseId)->data=targetBase;
        assert(ApplyBaseStanceTransitions(allAfter,wholePlan,error));
        assert(Composable::Find(allAfter,"legends",stance)->data==specialized);
        assert(Composable::FindLoadout(allAfter,"peer-order")->refs.at("legends")==stance);
        assert(Composable::ValidateEditedRevenantContext(allChanged,allAfter,context,canonical,error,resolve,reverse));
        auto privateAfter=sharedBase;
        assert(Composable::CopyEditedForLoadout(privateAfter,"order","base_build","private-base","Private Base",targetBase,error));
        assert(ApplyBaseStanceTransitions(privateAfter,privateReview,error));
        assert(Composable::FindLoadout(privateAfter,"peer-order")->refs.at("legends")==stance);
        assert(Composable::ValidateEditedRevenantContext(sharedBase,privateAfter,context,canonical,error,resolve,reverse));
        auto conflicting=sharedBase;Composable::Find(conflicting,"base_build",baseId)->data=targetBase;
        Composable::Find(conflicting,"legends",stance)->data["skills"]["heal"]=999;
        const auto conflictSnapshot=Composable::ToJson(conflicting);
        assert(!ApplyBaseStanceTransitions(conflicting,review,error)&&Composable::ToJson(conflicting)==conflictSnapshot);
        Json baseline;assert(Composable::Resolve(sharedBase,*Composable::FindLoadout(sharedBase,"order"),baseline,error));
        auto aggregate=baseline;aggregate["specializations"]=targetBase["specializations"];
        for(auto it=original.begin();it!=original.end();++it)aggregate.erase(it.key());
        for(auto it=specialized.begin();it!=specialized.end();++it)aggregate[it.key()]=it.value();
        // A successive draft can be saved privately, shared by all owners,
        // or reuse an existing exact component with the same owner context.
        auto successiveRaw=baseline;
        for(auto it=original.begin();it!=original.end();++it)successiveRaw.erase(it.key());
        for(auto it=crossed.begin();it!=crossed.end();++it)successiveRaw[it.key()]=it.value();
        const auto successiveChanges=UnifiedChanges(sharedBase,*Composable::FindLoadout(sharedBase,"order"),baseline,successiveRaw);
        const auto successiveReview=UnifiedSkillReviewPlan(sharedBase,successiveChanges,successiveRaw,{},context,canonical,fullResolve,fullReverse);
        auto successivePrivate=sharedBase;
        assert(PutUnifiedLoadout(successivePrivate,successiveRaw,{},error,{}, {},false,&successiveReview,{},context,canonical,fullResolve,fullReverse));
        assert(Composable::ValidateEditedRevenantContext(sharedBase,successivePrivate,context,canonical,error,fullResolve,fullReverse));
        assert(Composable::Find(successivePrivate,"legends",stance)->data==original);
        assert(Composable::FindLoadout(successivePrivate,"order")->refs.at("legends")!=stance);
        auto successiveShared=sharedBase;
        assert(PutUnifiedLoadout(successiveShared,successiveRaw,{"legends"},error,{}, {},false,&successiveReview,{},context,canonical,fullResolve,fullReverse));
        assert(Composable::ValidateEditedRevenantContext(sharedBase,successiveShared,context,canonical,error,fullResolve,fullReverse));
        assert(Composable::Find(successiveShared,"legends",stance)->data==crossed);
        auto reuseGraph=sharedBase;
        auto reuseStance=*Composable::Find(successivePrivate,"legends",Composable::FindLoadout(successivePrivate,"order")->refs.at("legends"));
        reuseGraph.components["legends"].push_back(reuseStance);
        Composable::FindLoadout(reuseGraph,"peer-order")->refs["legends"]=reuseStance.id;
        const auto reuseChanges=UnifiedChanges(reuseGraph,*Composable::FindLoadout(reuseGraph,"order"),baseline,successiveRaw);
        const auto reuseReview=UnifiedSkillReviewPlan(reuseGraph,reuseChanges,successiveRaw,{},context,canonical,fullResolve,fullReverse);
        auto reusedGraph=reuseGraph;
        assert(PutUnifiedLoadout(reusedGraph,successiveRaw,{},error,{}, {},false,&reuseReview,{},context,canonical,fullResolve,fullReverse));
        assert(Composable::FindLoadout(reusedGraph,"order")->refs.at("legends")==reuseStance.id);
        assert(Composable::ValidateEditedRevenantContext(reuseGraph,reusedGraph,context,canonical,error,fullResolve,fullReverse));
        auto staleSuccessive=successivePrivate;
        assert(!Composable::ValidateEditedRevenantContext(sharedBase,staleSuccessive,noIntermediateSpec,canonical,error,fullResolve,fullReverse));
        const auto changes=UnifiedChanges(sharedBase,*Composable::FindLoadout(sharedBase,"order"),baseline,aggregate);
        const auto aggregateReview=UnifiedSkillReviewPlan(sharedBase,changes,aggregate,{},context,canonical);
        assert(!aggregateReview.is_null());
        auto aggregateAfter=sharedBase;
        assert(PutUnifiedLoadout(aggregateAfter,aggregate,{"base_build"},error,{}, {},false,&aggregateReview,{},context,canonical));
        assert(Composable::Find(aggregateAfter,"legends",stance)->data==original);
        assert(Composable::FindLoadout(aggregateAfter,"peer-order")->refs.at("legends")!=stance);
        assert(Composable::ValidateEditedRevenantContext(sharedBase,aggregateAfter,context,canonical,error,resolve,reverse));
        // Combined shared consent may replace the automatic unresolved
        // transition with an explicit, positively qualified final bar.
        auto explicitStances=original;
        assert(SkillEdit::TransitionStanceContext(explicitStances,Json::array({5,2,3,4}),34,60));
        assert(SkillEdit::ConfigureStanceBar(explicitStances,0,0,{5100,5101,5102,5103,5104},fullResolve,canonical,fullReverse,60));
        assert(SkillEdit::ConfigureStanceBar(explicitStances,0,1,{2100,2101,2102,2103,2104},fullResolve,canonical,fullReverse,60));
        assert(SkillEdit::ReorderRecordedStanceUtilities(explicitStances,0,true,{2,0,1},fullResolve,canonical,fullReverse,60));
        assert(SkillEdit::ConfigureStanceBar(explicitStances,1,0,{3200,3201,3202,3203,3204},fullResolve,canonical,fullReverse,60));
        assert(explicitStances!=specialized);
        auto expectedCombined=allChanged;
        Composable::Find(expectedCombined,"base_build",baseId)->data=targetBase;
        Composable::Find(expectedCombined,"legends",stance)->data=explicitStances;
        assert(Composable::ValidateEditedRevenantContext(allChanged,expectedCombined,context,canonical,error,fullResolve,fullReverse));
        auto both=baseline;both["specializations"]=targetBase["specializations"];
        for(auto it=original.begin();it!=original.end();++it)both.erase(it.key());
        for(auto it=explicitStances.begin();it!=explicitStances.end();++it)both[it.key()]=it.value();
        const auto bothChanges=UnifiedChanges(allChanged,*Composable::FindLoadout(allChanged,"order"),baseline,both);
        const auto bothReview=UnifiedSkillReviewPlan(allChanged,bothChanges,both,{},context,canonical,fullResolve,fullReverse);
        assert(!bothReview.is_null());
        auto bothAfter=allChanged;
        const auto bothSnapshot=Composable::ToJson(bothAfter);
        // Losing positive palette evidence after review must reject before mutation.
        assert(!PutUnifiedLoadout(bothAfter,both,{"base_build","legends"},error,{}, {},false,&bothReview,{},context,canonical));
        assert(Composable::ToJson(bothAfter)==bothSnapshot);
        assert(PutUnifiedLoadout(bothAfter,both,{"base_build","legends"},error,{}, {},false,&bothReview,{},context,canonical,fullResolve,fullReverse));
        assert(Composable::Find(bothAfter,"legends",stance)->data==explicitStances);
        for(const auto& owner:bothAfter.loadouts)assert(owner.refs.at("legends")==stance);
        assert(Composable::ValidateEditedRevenantContext(allChanged,bothAfter,context,canonical,error,fullResolve,fullReverse));
        // An owner outside the Base Build transition keeps the original
        // exact component: combined sharing fails, private Stances succeeds.
        const auto subsetChanges=UnifiedChanges(sharedBase,*Composable::FindLoadout(sharedBase,"order"),baseline,both);
        const auto subsetReview=UnifiedSkillReviewPlan(sharedBase,subsetChanges,both,{},context,canonical,fullResolve,fullReverse);
        auto subsetAfter=sharedBase;const auto subsetSnapshot=Composable::ToJson(subsetAfter);
        assert(!PutUnifiedLoadout(subsetAfter,both,{"base_build","legends"},error,{}, {},false,&subsetReview,{},context,canonical,fullResolve,fullReverse));
        assert(Composable::ToJson(subsetAfter)==subsetSnapshot);
        assert(PutUnifiedLoadout(subsetAfter,both,{"base_build"},error,{}, {},false,&subsetReview,{},context,canonical,fullResolve,fullReverse));
        assert(Composable::Find(subsetAfter,"legends",stance)->data==original);
        assert(Composable::FindLoadout(subsetAfter,"unaffected-order")->refs.at("legends")==stance);
        assert(Composable::ValidateEditedRevenantContext(sharedBase,subsetAfter,context,canonical,error,fullResolve,fullReverse));
        // Even unanimous consent cannot fabricate a skill or archive.
        auto forgedBoth=both;forgedBoth["skills"]["heal"]=999;
        const auto forgedChanges=UnifiedChanges(allChanged,*Composable::FindLoadout(allChanged,"order"),baseline,forgedBoth);
        const auto forgedReview=UnifiedSkillReviewPlan(allChanged,forgedChanges,forgedBoth,{},context,canonical,fullResolve,fullReverse);
        auto forgedAfter=allChanged;
        assert(!PutUnifiedLoadout(forgedAfter,forgedBoth,{"base_build","legends"},error,{}, {},false,&forgedReview,{},context,canonical,fullResolve,fullReverse));
        assert(Composable::ToJson(forgedAfter)==bothSnapshot);
        // A staged compatible reference is the real edit source, not the
        // Loadout's former Stances. The selected source has its own owner
        // and distinct source-recorded healing evidence that cannot be
        // reproduced by a qualified permutation of the original.
        auto sourceGraph=sharedBase;
        auto selectedStance=*Composable::Find(sourceGraph,"legends",stance);
        selectedStance.id="selected-stance";selectedStance.name="Selected Stances";
        selectedStance.data=changed;
        selectedStance.data["skills"]["heal"]=41;
        sourceGraph.components["legends"].push_back(selectedStance);
        Composable::FindLoadout(sourceGraph,"peer-order")->refs["legends"]=selectedStance.id;
        auto refs=Composable::FindLoadout(sourceGraph,"order")->refs;
        refs["legends"]=selectedStance.id;
        const auto source=Composable::StagedRevenantSource(sourceGraph,"order",refs);
        assert(source.owner=="order"&&source.stances==selectedStance.id);
        Composable::Document stagedSource;
        assert(Composable::QualifyStagedRevenantReference(sourceGraph,source,stagedSource,context,canonical,error,fullResolve,fullReverse));
        auto referenceAfter=stagedSource;
        // Only the selected Loadout changes specialization/configuration.
        assert(Composable::CopyEditedForLoadout(referenceAfter,"order","base_build","reference-base","Reference Base",targetBase,error));
        auto selectedConfig=selectedStance.data;
        assert(SkillEdit::TransitionStanceContext(selectedConfig,Json::array({5,2,3,4}),34,60));
        assert(SkillEdit::ConfigureStanceBar(selectedConfig,0,0,{5100,5101,5102,5103,5104},fullResolve,canonical,fullReverse,60));
        assert(Composable::CopyEditedForLoadout(referenceAfter,"order","legends","reference-config","Reference Config",selectedConfig,error));
        assert(!Composable::ValidateEditedRevenantContext(sourceGraph,referenceAfter,context,canonical,error,fullResolve,fullReverse));
        assert(Composable::ValidateEditedRevenantWithStagedReference(sourceGraph,referenceAfter,source,context,canonical,error,fullResolve,fullReverse));
        assert(Composable::Find(referenceAfter,"legends",selectedStance.id)->data==selectedStance.data);
        assert(Composable::FindLoadout(referenceAfter,"peer-order")->refs.at("legends")==selectedStance.id);
        // The selected source can also participate in a reviewed shared
        // transition without modifying the previous or unrelated source.
        Json selectedBaseline;
        assert(Composable::Resolve(stagedSource,*Composable::FindLoadout(stagedSource,"order"),selectedBaseline,error));
        auto selectedRaw=selectedBaseline;
        selectedRaw["specializations"]=targetBase["specializations"];
        for(auto it=selectedStance.data.begin();it!=selectedStance.data.end();++it)selectedRaw.erase(it.key());
        for(auto it=selectedConfig.begin();it!=selectedConfig.end();++it)selectedRaw[it.key()]=it.value();
        const auto selectedChanges=UnifiedChanges(stagedSource,*Composable::FindLoadout(stagedSource,"order"),selectedBaseline,selectedRaw);
        const auto selectedReview=UnifiedSkillReviewPlan(stagedSource,selectedChanges,selectedRaw,{},context,canonical,fullResolve,fullReverse);
        auto sharedReferenceAfter=stagedSource;
        assert(PutUnifiedLoadout(sharedReferenceAfter,selectedRaw,{"base_build","legends"},error,{}, {},false,&selectedReview,{},context,canonical,fullResolve,fullReverse));
        assert(Composable::ValidateEditedRevenantWithStagedReference(sourceGraph,sharedReferenceAfter,source,context,canonical,error,fullResolve,fullReverse));
        assert(Composable::Find(sharedReferenceAfter,"legends",stance)->data==original);
        assert(Composable::Find(sharedReferenceAfter,"legends",selectedStance.id)->data==selectedConfig);
        assert(Composable::FindLoadout(sharedReferenceAfter,"unaffected-order")->refs.at("legends")==stance);
        // The final Base Build reference is not the selected Stances'
        // original source context. Capture at selection, then rebase.
        auto rebaseGraph=sourceGraph;
        auto finalBase=*Composable::Find(rebaseGraph,"base_build",baseId);
        finalBase.id="final-reference-base";finalBase.data=targetBase;
        rebaseGraph.components["base_build"].push_back(finalBase);
        auto finalRefs=refs;finalRefs["base_build"]=finalBase.id;
        SkillEdit::StanceReferenceContext selectedContext{baseId,selectedStance.id,{2,1,34}};
        const auto retained=Composable::StagedRevenantSource(rebaseGraph,"order",finalRefs,selectedContext);
        assert((retained.base==baseId&&retained.specs==std::optional<std::array<uint32_t,3>>({2,1,34})));
        assert(retained.Token().at("specs")==Json::array({2,1,34}));
        const auto* actualSelected=Composable::Find(rebaseGraph,"legends",selectedStance.id);
        const auto* actualBase=Composable::Find(rebaseGraph,"base_build",baseId);
        assert(Composable::StancesReferenceAllowed(rebaseGraph,*actualSelected,actualBase->data,context,canonical));
        assert(!Composable::StancesReferenceAllowed(rebaseGraph,*actualSelected,finalBase.data,context,canonical));
        assert(!Composable::StancesReferenceAllowed(rebaseGraph,*actualSelected,actualBase->data,{},canonical));
        const auto durableSnapshot=Composable::ToJson(rebaseGraph);
        Composable::Document qualifiedSource;
        assert(Composable::QualifyStagedRevenantReference(rebaseGraph,retained,qualifiedSource,context,canonical,error,fullResolve,fullReverse));
        assert(Composable::ToJson(rebaseGraph)==durableSnapshot);
        const auto* qualifiedOwner=Composable::FindLoadout(qualifiedSource,"order");
        assert(qualifiedOwner->refs.at("base_build")!=baseId);
        assert(SkillEdit::ContextSpecializations(Composable::DirectComponent(qualifiedSource,*qualifiedOwner,"base_build")->data)==*retained.specs);
        auto finalReferenceGraph=rebaseGraph;
        assert(SaveParentReferenceDraft(finalReferenceGraph,"order","","",finalRefs,{}, {},error));
        Json finalReferenceRaw;
        assert(Composable::Resolve(finalReferenceGraph,*Composable::FindLoadout(finalReferenceGraph,"order"),finalReferenceRaw,error));
        auto finalReferenceEdited=finalReferenceRaw;
        for(auto it=selectedStance.data.begin();it!=selectedStance.data.end();++it)finalReferenceEdited.erase(it.key());
        for(auto it=selectedConfig.begin();it!=selectedConfig.end();++it)finalReferenceEdited[it.key()]=it.value();
        const auto finalReferenceChanges=UnifiedChanges(finalReferenceGraph,*Composable::FindLoadout(finalReferenceGraph,"order"),finalReferenceRaw,finalReferenceEdited);
        const auto finalReferenceReview=UnifiedSkillReviewPlan(finalReferenceGraph,finalReferenceChanges,finalReferenceEdited,{},context,canonical,fullResolve,fullReverse,&qualifiedSource,retained.Token());
        assert(finalReferenceReview.at("stance_source")==retained.Token());
        auto staleToken=retained.Token();staleToken["specs"][0]=1;
        const auto finalReferenceSnapshot=Composable::ToJson(finalReferenceGraph);
        assert(!PutUnifiedLoadout(finalReferenceGraph,finalReferenceEdited,{},error,{}, {},true,&finalReferenceReview,{},context,canonical,fullResolve,fullReverse,&qualifiedSource,staleToken));
        assert(Composable::ToJson(finalReferenceGraph)==finalReferenceSnapshot);
        assert(PutUnifiedLoadout(finalReferenceGraph,finalReferenceEdited,{},error,{}, {},true,&finalReferenceReview,{},context,canonical,fullResolve,fullReverse,&qualifiedSource,retained.Token()));
        assert(Composable::ValidateEditedRevenantWithStagedReference(rebaseGraph,finalReferenceGraph,retained,context,canonical,error,fullResolve,fullReverse));
        assert(!Composable::ValidateEditedRevenantWithStagedReference(rebaseGraph,finalReferenceGraph,Composable::StagedRevenantSource(rebaseGraph,"order",finalRefs),context,canonical,error,fullResolve,fullReverse));
        assert(Composable::Find(finalReferenceGraph,"legends",selectedStance.id)->data==selectedStance.data);
        assert(Composable::FindLoadout(finalReferenceGraph,"order")->refs.at("base_build")==finalBase.id);
        auto invalidSelection=selectedContext;invalidSelection.stances="other";
        assert(!Composable::QualifyStagedRevenantReference(rebaseGraph,Composable::StagedRevenantSource(rebaseGraph,"order",finalRefs,invalidSelection),qualifiedSource,context,canonical,error,fullResolve,fullReverse));
        // Select a source under a different unsaved elite specialization.
        // The persisted Base Build remains unchanged in both other owners.
        auto eliteGraph=sourceGraph;
        eliteGraph.components["base_build"].push_back(finalBase);
        auto eliteStance=selectedStance;eliteStance.id="elite-selected";eliteStance.data=selectedConfig;
        eliteGraph.components["legends"].push_back(eliteStance);
        auto* peer=Composable::FindLoadout(eliteGraph,"peer-order");
        peer->refs["base_build"]=finalBase.id;peer->refs["legends"]=eliteStance.id;
        auto eliteRefs=refs;eliteRefs["legends"]=eliteStance.id;
        SkillEdit::StanceReferenceContext unsavedElite{baseId,eliteStance.id,{1,2,60}};
        const auto eliteSource=Composable::StagedRevenantSource(eliteGraph,"order",eliteRefs,unsavedElite);
        Composable::Document qualifiedEliteSource;
        assert(Composable::QualifyStagedRevenantReference(eliteGraph,eliteSource,qualifiedEliteSource,context,canonical,error,fullResolve,fullReverse));
        auto eliteAfter=eliteGraph;
        assert(SaveParentReferenceDraft(eliteAfter,"order","","",eliteRefs,{}, {},error));
        auto returned=eliteStance.data;
        assert(SkillEdit::TransitionStanceContext(returned,selectedStance.data.at("legend_codes"),60,34));
        assert(Composable::CopyEditedForLoadout(eliteAfter,"order","legends","returned-private","Returned",returned,error));
        assert(Composable::ValidateEditedRevenantWithStagedReference(eliteGraph,eliteAfter,eliteSource,context,canonical,error,fullResolve,fullReverse));
        assert(!Composable::ValidateEditedRevenantWithStagedReference(eliteGraph,eliteAfter,Composable::StagedRevenantSource(eliteGraph,"order",eliteRefs),context,canonical,error,fullResolve,fullReverse));
        assert(Composable::Find(eliteAfter,"legends",eliteStance.id)->data==selectedConfig);
        // An automatically retired old bar can be dropped on explicit
        // replacement, not a manual configuration or permutation.
        auto automaticDraft=aggregate;
        assert(DiscardAutomaticStanceReplacement(automaticDraft,baseline,{1,2,34},context,canonical));
        assert(Composable::Split(automaticDraft).at("legends")==Composable::Split(baseline).at("legends"));
        assert(automaticDraft.at("specializations")==targetBase.at("specializations"));
        auto manualDraft=both;
        const auto manualSnapshot=manualDraft;
        assert(!DiscardAutomaticStanceReplacement(manualDraft,baseline,{1,2,34},context,canonical));
        assert(manualDraft==manualSnapshot);
        auto invalidReference=referenceAfter;
        Composable::Find(invalidReference,"legends","reference-config")->data["skills"]["heal"]=999;
        assert(!Composable::ValidateEditedRevenantWithStagedReference(sourceGraph,invalidReference,source,context,canonical,error,fullResolve,fullReverse));
        auto wrongSource=source;wrongSource.base="reference-base";
        assert(!Composable::ValidateEditedRevenantWithStagedReference(sourceGraph,referenceAfter,wrongSource,context,canonical,error,fullResolve,fullReverse));
        auto incompatibleSource=sourceGraph;
        Composable::Find(incompatibleSource,"legends",selectedStance.id)->data["rev_active_palettes"][1][4]=60;
        assert(!Composable::ValidateEditedRevenantWithStagedReference(incompatibleSource,referenceAfter,source,context,canonical,error,fullResolve,fullReverse));
        assert(!Composable::ValidateEditedRevenantWithStagedReference(sourceGraph,referenceAfter,source,context,canonical,error,fullResolve));
        // An ordinary selected position is independent of its exceptional
        // partner, but the exceptional position remains unavailable.
        auto exceptional=original;
        assert(SkillEdit::TransitionStanceContext(exceptional,Json::array({8,2,3,4}),34,77));
        assert(SkillEdit::ConfigureStanceBar(exceptional,0,1,{2100,2101,2102,2103,2104},fullResolve,canonical,fullReverse,77));
        assert(SkillEdit::ReorderRecordedStanceUtilities(exceptional,0,true,{2,1,0},fullResolve,canonical,fullReverse,77));
        assert(!SkillEdit::ConfigureStanceBar(exceptional,0,0,{8100,8101,8102,8103,8104},fullResolve,canonical,fullReverse,77));
        auto ordinaryFirst=original;
        assert(SkillEdit::TransitionStanceContext(ordinaryFirst,Json::array({2,7,3,4}),34,78));
        assert(SkillEdit::ConfigureStanceBar(ordinaryFirst,0,0,{2100,2101,2102,2103,2104},fullResolve,canonical,fullReverse,78));
        assert(SkillEdit::ReorderRecordedStanceUtilities(ordinaryFirst,0,false,{2,1,0},fullResolve,canonical,fullReverse,78));
        assert(!SkillEdit::ConfigureStanceBar(ordinaryFirst,0,1,{7100,7101,7102,7103,7104},fullResolve,canonical,fullReverse,78));
        // Consolidation must review current owner contexts even when exact.
        auto duplicateGraph=sharedBase;
        auto duplicate=*Composable::Find(duplicateGraph,"legends",stance);
        duplicate.id="duplicate-stance";duplicate.name="Duplicate Stances";
        duplicateGraph.components["legends"].push_back(duplicate);
        Composable::FindLoadout(duplicateGraph,"peer-order")->refs["legends"]=duplicate.id;
        assert(ConsolidationAllowed(duplicateGraph,"legends",duplicate.id,stance,error,{},context,canonical));
        auto invalidDuplicate=duplicateGraph;
        Composable::Find(invalidDuplicate,"base_build",otherBase.id)->data=targetBase;
        const auto invalidSnapshot=Composable::ToJson(invalidDuplicate);
        assert(!ConsolidateExact(invalidDuplicate,"legends",duplicate.id,stance,error,{},context,canonical));
        assert(Composable::ToJson(invalidDuplicate)==invalidSnapshot);
        assert(ConsolidateExact(duplicateGraph,"legends",duplicate.id,stance,error,{},context,canonical));
        auto illegal=specialized;illegal["skills"]["heal"]=100;
        assert(!SkillEdit::ValidStanceArchive(illegal));
        // A mismatching second owner prevents shared mutation, even if the
        // first owner qualifies. The existing imported graph is not rewritten.
        auto mixed=graph;
        assert(Composable::DuplicateLoadout(mixed,"order","other-order","Other",10,error));
        auto base=*Composable::Find(mixed,"base_build",mixed.loadouts.front().refs.at("base_build"));
        base.id="other-base";base.data["specializations"][2]["id"]=60;
        mixed.components["base_build"].push_back(base);mixed.loadouts.back().refs["base_build"]=base.id;
        candidate=mixed;Composable::Find(candidate,"legends",stance)->data=changed;
        assert(!Composable::ValidateEditedRevenantContext(mixed,candidate,context,canonical,error,resolve));
        assert(Composable::Find(mixed,"legends",stance)->data==original);
        candidate=mixed;assert(Composable::CopyEditedForLoadout(candidate,"order","legends","private-order","Private order",changed,error));
        assert(Composable::ValidateEditedRevenantContext(mixed,candidate,context,canonical,error,resolve));
    }
    // Captures trust the authoritative source, while replacement checks the saved destination context.
    {
        const auto context=[](const std::string&,const std::array<uint32_t,3>& ids)->std::optional<uint32_t>{
            return ids[2]?std::optional<uint32_t>(ids[2]):std::nullopt;
        };
        Json source={{"id","capture-a"},{"name","Capture A"},{"profession","Revenant"},
            {"specializations",Json::array({Json{{"id",1}},Json{{"id",2}},Json{{"id",34}}})},
            {"skills",{{"heal",100}}},{"legend_codes",{1,2}}};
        Composable::Document graph;std::string error;
        assert(PutLoadout(graph,source,error,{},context));
        const auto first=graph.loadouts.front().refs.at("legends");
        auto next=source;next["id"]="capture-b";next["name"]="Capture B";
        assert(PutLoadout(graph,next,error,{},context));
        assert(graph.loadouts.back().refs.at("legends")==first);
        next["id"]="capture-c";next["name"]="Capture C";next["legend_codes"]={2,1};
        assert(PutLoadout(graph,next,error,{},context));
        assert(graph.loadouts.back().refs.at("legends")!=first);
        const auto other=graph.loadouts.back().refs.at("legends");
        const auto otherPayload=Composable::Find(graph,"legends",other)->data;
        auto exact=EditIndex(graph).Matches("legends",otherPayload,"Revenant",true);
        FilterCurrentLoadoutMatches(graph,Composable::FindLoadout(graph,"capture-a"),"legends",exact,context);
        assert(exact.size()==1&&exact.front().id==other);
        auto independent=graph;
        assert(ReuseEditedForLoadout(independent,"capture-a","legends",first,other,otherPayload,error,context));
        assert(Composable::FindLoadout(independent,"capture-a")->refs.at("legends")==other);
        auto parts=Composable::Split(next,context);
        auto wrong=parts.at("legends");wrong["legend_codes"]={1,2};
        assert(!Composable::ValidateCapturedStancesReplacement(graph,first,parts.at("legends"),wrong,parts.at("base_build"),error));
        assert(Composable::ValidateCapturedStancesReplacement(graph,first,parts.at("legends"),parts.at("legends"),parts.at("base_build"),error));
        auto reported=parts.at("legends");reported["legend_codes"]={8,8};reported["skills"]["heal"]=999999;
        assert(Composable::ValidateCapturedStancesReplacement(graph,first,reported,reported,parts.at("base_build"),error));
        auto otherBase=parts.at("base_build");otherBase["specializations"][2]["id"]=60;
        assert(!Composable::ValidateCapturedStancesReplacement(graph,first,reported,reported,otherBase,error));
        Json packet;assert(Composable::ExportPortableLoadout(graph,"capture-a",packet,error));
        assert(Composable::ImportPortableLoadout(graph,packet,"portable-same",error,context));
        assert(graph.loadouts.back().refs.at("legends")==first);
        packet["components"]["legends"]["data"]["legend_codes"]={1,3};
        assert(Composable::ImportPortableLoadout(graph,packet,"portable-other",error,context));
        assert(graph.loadouts.back().refs.at("legends")!=first);
        auto ordinary=source;ordinary["id"]="necro-capture";ordinary["profession"]="Necromancer";ordinary.erase("legend_codes");
        assert(PutLoadout(graph,ordinary,error,{},context));
        const auto id=graph.loadouts.back().refs.at("skills");
        parts=Composable::Split(ordinary,context);
        parts["skills"]["skills"]["heal"]=101;
        assert(Composable::ValidateCapturedSkillsReplacement(graph,id,parts.at("skills"),parts.at("base_build"),context,error));
        parts["skills"]["skills"]["heal"]=999;
        assert(Composable::ValidateCapturedSkillsReplacement(graph,id,parts.at("skills"),parts.at("base_build"),context,error));
        assert(Composable::ValidateCapturedSkillsReplacement(graph,id,parts.at("skills"),parts.at("base_build"),{},error));
        auto different=parts.at("base_build");different["specializations"][2]["id"]=60;
        assert(!Composable::ValidateCapturedSkillsReplacement(graph,id,parts.at("skills"),different,context,error));
    }
    // Recorded-source admission is bound to the original staged skill
    // context, not to a boolean indicating the editor's origin.
    {
        const Json source={{"id","source"},{"profession","Necromancer"},
            {"specializations",Json::array({Json{{"id",1}},Json{{"id",2}},Json{{"id",34}}})},
            {"skills",{{"heal",999}}},{"aquatic_skills",{{"heal",998}}}};
        const std::map<std::string,std::string> refs={{"base_build","base"},{"skills","bar"}};
        auto allowed=[&](const Json& draft,const std::map<std::string,std::string>& selected,
            const std::set<std::string>& shared={}){
            return RecordedSourceSkillContextUnchanged(source,draft,refs,selected,shared);
        };
        assert(allowed(source,refs));
        auto draft=source;draft["name"]="Renamed";draft["gear"]["Helm"]["id"]=42;
        assert(allowed(draft,refs,{"armor"}));
        draft=source;draft["skills"]["heal"]=200;assert(!allowed(draft,refs));
        draft=source;draft["aquatic_skills"]["heal"]=200;assert(!allowed(draft,refs));
        draft=source;draft["specializations"][2]["id"]=60;assert(!allowed(draft,refs));
        draft=source;draft["legend_codes"]=Json::array({1,2});assert(!allowed(draft,refs));
        auto selected=refs;selected["skills"]="other";assert(!allowed(source,selected));
        selected=refs;selected["base_build"]="other";assert(!allowed(source,selected));
        assert(!allowed(source,refs,{"skills"}));
        assert(!allowed(source,refs,{"base_build"}));
        assert(!allowed(source,refs,{"legends"}));
        assert(!RecordedSourceSkillContextUnchanged(Json{},source,refs,refs,{}));
        draft=source;draft["skills"]["heal"]=200;
        assert(RecordedSourceContextUnchanged(source,draft,refs,refs,{}));
        assert(!RecordedSourceContextUnchanged(source,draft,refs,refs,{"skills"}));
        assert(!RecordedSourceContextUnchanged(source,draft,refs,selected,{}));
        const auto admit=[](const std::string&,const char*,std::optional<uint32_t>,bool,uint32_t id){
            return id==200?SkillEdit::ContextVerdict::Compatible:id==100?SkillEdit::ContextVerdict::Incompatible:SkillEdit::ContextVerdict::Unknown;
        };
        std::string error;
        assert(Composable::ValidateOrdinarySkillTransition(Json::object(),draft,"Necromancer",34,true,admit,error,&source));
        draft["aquatic_skills"]["heal"]=997;
        assert(!Composable::ValidateOrdinarySkillTransition(Json::object(),draft,"Necromancer",34,true,admit,error,&source));
        draft=source;draft["skills"]["heal"]=100;
        assert(!Composable::ValidateOrdinarySkillTransition(Json::object(),draft,"Necromancer",34,true,admit,error,&source));
        // An untouched provider refresh may introduce unknown recorded IDs,
        // but its recorded-evidence exception never certifies a known wrong skill.
        const auto context=[](const std::string&,const std::array<uint32_t,3>& ids)->std::optional<uint32_t>{return ids[2];};
        auto old=source;old["name"]="Source";old["skills"]["heal"]=200;old["aquatic_skills"]["heal"]=0;
        Composable::Document graph;assert(PutLoadout(graph,old,error,{},context));
        auto accepted=graph;auto recorded=source;recorded["name"]="Source";
        assert(PutUnifiedLoadout(accepted,recorded,{},error,{},context));
        assert(Composable::ValidateEditedOrdinarySkills(graph,accepted,context,admit,error,&recorded));
        recorded["skills"]["heal"]=100;
        auto incompatible=graph;assert(PutUnifiedLoadout(incompatible,recorded,{},error,{},context));
        assert(!Composable::ValidateEditedOrdinarySkills(graph,incompatible,context,admit,error,&recorded));
    }
    // Functional utility equivalence does not authorize exact native reuse.
    // Exercise both explicit editing decisions and the unified aggregate Save.
    {
        Composable::Document graph;std::string error;
        auto original=a;
        original["skills"]["heal"]=10;original["skills"]["elite"]=11;
        original["aquatic_skills"]={{"heal",20},{"elite",21},{"utilities",{4,5,6}}};
        auto peer=original;peer["id"]="b";peer["name"]="B";
        auto reordered=original;reordered["id"]="c";reordered["name"]="C";
        reordered["skills"]["utilities"]={3,1,2};
        reordered["aquatic_skills"]["utilities"]={6,4,5};
        assert(Composable::Semantics::SameUtilities(original["skills"],reordered["skills"]));
        assert(Composable::Semantics::SameUtilities(original["aquatic_skills"],reordered["aquatic_skills"]));
        const auto context=[](const std::string&,const std::array<uint32_t,3>&)->std::optional<uint32_t>{return 0;};
        assert(PutLoadout(graph,original,error,{},context));
        assert(PutLoadout(graph,peer,error,{},context));
        assert(PutLoadout(graph,reordered,error,{},context));
        const auto ref=[&](const char* id){return Composable::FindLoadout(graph,id)->refs.at("skills");};
        const auto first=ref("a"),second=ref("c");
        assert(first==ref("b")&&first!=second);
        const auto firstPayload=Composable::Find(graph,"skills",first)->data;
        const auto secondPayload=Composable::Find(graph,"skills",second)->data;
        assert(!ExactContent(firstPayload,secondPayload));
        assert(EditIndex(graph).Matches("skills",firstPayload,"Engineer").size()==1);
        const auto matches=EditIndex(graph).Matches("skills",secondPayload,"Engineer");
        assert(matches.size()==1&&matches.front().id==second);
        const auto before=Composable::ToJson(graph);
        assert(!ConsolidateExact(graph,"skills",first,second,error));
        assert(!ReuseEditedForLoadout(graph,"a","skills",first,second,firstPayload,error,context));
        assert(Composable::ToJson(graph)==before);
        assert(ReuseEditedForLoadout(graph,"a","skills",first,second,secondPayload,error,context));
        assert(ref("a")==second&&ref("b")==first&&ref("c")==second);
        Json resolved;
        assert(Composable::Resolve(graph,*Composable::FindLoadout(graph,"a"),resolved,error));
        assert(resolved["skills"]==reordered["skills"]&&resolved["aquatic_skills"]==reordered["aquatic_skills"]);
        Json baseline;
        assert(Composable::Resolve(graph,*Composable::FindLoadout(graph,"a"),baseline,error));
        const auto unresolved=[](const std::string&,const std::array<uint32_t,3>&)->std::optional<uint32_t>{return std::nullopt;};
        const auto plan=UnifiedSkillReviewPlan(graph,UnifiedChanges(graph,*Composable::FindLoadout(graph,"a"),baseline,original,context));
        const auto beforeReview=Composable::ToJson(graph);
        assert(!PutUnifiedLoadout(graph,original,{},error,{},unresolved,false,&plan));
        assert(Composable::ToJson(graph)==beforeReview);
        const ContextWarningLookup beforeWarnings=[](const Json&){return std::vector<std::string>{};};
        const ContextWarningLookup afterWarnings=[](const Json&){return std::vector<std::string>{"Newly verified warning"};};
        const auto warningPlan=UnifiedSkillReviewPlan(graph,UnifiedChanges(graph,*Composable::FindLoadout(graph,"a"),baseline,original,context),original,beforeWarnings);
        assert(!PutUnifiedLoadout(graph,original,{},error,{},context,false,&warningPlan,afterWarnings));
        assert(Composable::ToJson(graph)==beforeReview);
        assert(PutUnifiedLoadout(graph,original,{},error,{},context,false,&warningPlan,beforeWarnings));
        assert(ref("a")==first&&ref("b")==first&&ref("c")==second);
        assert(Composable::Find(graph,"skills",first)->data==firstPayload);
        assert(Composable::Find(graph,"skills",second)->data==secondPayload);
        assert(Composable::Resolve(graph,*Composable::FindLoadout(graph,"a"),resolved,error));
        assert(resolved["skills"]==original["skills"]&&resolved["aquatic_skills"]==original["aquatic_skills"]);
    }
    // A unified private edit forks only the linked shared set and changed
    // categories; subsequent edits in that same fork cannot mutate the old set.
    {
        Composable::Document graph;std::string error;
        assert(PutLoadout(graph,a,error));assert(PutLoadout(graph,b,error));
        assert(SaveSetFromLoadout(graph,"a","set","Set",error,{"armor","sigils"}));
        assert(ApplyEquipmentSet(graph,"b","set",error));
        const auto oldSet=*Composable::FindEquipmentSet(graph,"set");
        Json edit=a;edit["gear"]["Helm"]["stat_id"]=9;edit["gear"]["WeaponA1"]["sigil_id"]=7;edit["name"]="Edited";
        const auto changes=UnifiedChanges(graph,*Composable::FindLoadout(graph,"a"),a,edit);
        assert(changes.size()==2);
        for(const auto& change:changes)assert(change.setUsers==2&&change.loadouts==2);
        assert(PutUnifiedLoadout(graph,edit,{},error));
        assert(Composable::FindLoadout(graph,"a")->equipment_set_id!="set");
        assert(Composable::FindLoadout(graph,"b")->equipment_set_id=="set");
        assert(Composable::FindEquipmentSet(graph,"set")->refs==oldSet.refs);
        Json resolved;assert(Composable::Resolve(graph,*Composable::FindLoadout(graph,"b"),resolved,error));
        assert(resolved==b);
        assert(Composable::Resolve(graph,*Composable::FindLoadout(graph,"a"),resolved,error));assert(resolved==edit);
        // Reverting a private change reuses an exact existing identity.
        edit["gear"]["Helm"]["stat_id"]=1;
        assert(PutUnifiedLoadout(graph,edit,{},error));
        assert(Composable::EffectiveRefs(graph,*Composable::FindLoadout(graph,"a")).at("armor")==oldSet.refs.at("armor"));
        edit["gear"]["Helm"]["stat_id"]=8;
        assert(PutUnifiedLoadout(graph,edit,{"armor"},error));
        assert(Composable::Resolve(graph,*Composable::FindLoadout(graph,"b"),resolved,error));
        assert(resolved["gear"]["Helm"]["stat_id"]==8&&resolved["gear"]["Helm"]["unknown"]==42);
        const auto saved=Composable::ToJson(graph);
        edit["profession"]="Necromancer";
        assert(!PutUnifiedLoadout(graph,edit,{},error));assert(Composable::ToJson(graph)==saved);
    }
    // Companion components use the same private/shared reference transaction
    // as other categories; capture omissions do not erase local evidence.
    for(const auto& kind:{std::string("pets"),std::string("legends")}){
        namespace C=AlterEgo::Composable;
        C::Document graph;std::string error;
        const auto field=C::CompanionField(kind);
        Json original={{"id","a"},{"name","A"},{"profession",C::CompanionProfession(kind)},{field,{1,2,3,4}}};
        auto peer=original;peer["id"]="b";peer["name"]="B";
        assert(PutLoadout(graph,original,error)&&PutLoadout(graph,peer,error));
        auto ref=[&](const char* id){return C::FindLoadout(graph,id)->refs.at(kind);};
        const auto shared=ref("a");assert(shared==ref("b"));
        auto edited=original;edited[field][0]=5;
        assert(PutUnifiedLoadout(graph,edited,{},error));
        assert(ref("a")!=shared&&ref("b")==shared);
        assert(PutUnifiedLoadout(graph,original,{},error)&&ref("a")==shared);
        assert(PutUnifiedLoadout(graph,edited,{kind},error));
        assert(ref("a")==shared&&ref("b")==shared);
        Json raw;assert(C::Resolve(graph,*C::FindLoadout(graph,"b"),raw,error)&&raw[field][0]==5);
        auto* part=C::Find(graph,kind,shared);
        part->data["future"]=7;part->data[field].push_back(987);
        const auto saved=part->data;
        Json result;
        assert(!C::MergeCapturedCompanion(kind,saved,Json::object(),result,error));
        assert(!C::MergeCapturedCompanion(kind,saved,Json{{field,{2,0,0,0}}},result,error));
        assert(C::MergeCapturedCompanion(kind,saved,Json{{field,{6,0,0,7}}},result,error));
        assert(result[field]==Json::array({6,2,3,7,987})&&result["future"]==7);
        Json sparseCapture;
        assert(C::MergeCapturedCompanion(kind,Json{{field,{1}}},Json{{field,Json::array({nullptr,nullptr,nullptr,7})}},sparseCapture,error));
        assert(sparseCapture[field]==Json::array({1,nullptr,nullptr,7}));
        if(kind=="legends"){
            assert(C::MergeCapturedCompanion(kind,saved,Json{{field,Json::array({nullptr,0,nullptr,"LegendFuture"})}},sparseCapture,error,2));
            assert(sparseCapture[field]==Json::array({5,0,3,4,987}));
            assert(!C::MergeCapturedCompanion(kind,saved,Json{{field,Json::array({nullptr,"LegendFuture"})}},sparseCapture,error,2));
        }
        assert(C::UpdateShared(graph,kind,shared,result,error));
        assert(C::Resolve(graph,*C::FindLoadout(graph,"b"),raw,error)&&raw[field]==result[field]);
        assert(!C::CaptureProfessionCompatible(graph,kind,shared,"Guardian",error));
        assert(C::CaptureProfessionCompatible(graph,kind,shared,C::CompanionProfession(kind),error));
        const auto projected=C::ProjectCompanionSlots(Json::array({1,0,256,-1}),255);
        assert((projected==std::array<uint32_t,4>{1,0,0,0}));
        assert(!C::HasCompanionSelection(C::ProjectCompanionSlots(Json::array(),255)));
    }
    // Inherited reference replacements retain exact selected IDs, never
    // mutate component payloads, and fork a shared set only once.
    {
        Composable::Document graph;std::string error;
        assert(PutLoadout(graph,a,error));assert(PutLoadout(graph,b,error));
        assert(SaveSetFromLoadout(graph,"a","set","Set",error,{"armor","sigils"}));
        assert(ApplyEquipmentSet(graph,"b","set",error));
        const auto original=*Composable::FindEquipmentSet(graph,"set");
        auto newArmor=*Composable::Find(graph,"armor",original.refs.at("armor"));
        newArmor.id="new-armor";newArmor.name="Other armor";
        newArmor.data["gear"]["Helm"]["stat_id"]=33;
        graph.components["armor"].push_back(newArmor);
        auto newSigils=*Composable::Find(graph,"sigils",original.refs.at("sigils"));
        newSigils.id="new-sigils";newSigils.name="Other sigils";
        graph.components["sigils"].push_back(newSigils); // even exact-equal payload must retain chosen ID
        const auto direct=Composable::FindLoadout(graph,"a")->refs;
        const auto before=Composable::ToJson(graph);
        assert(!SaveParentReferenceDraft(graph,"a","set","",direct,{{"armor","missing"}},{},error));
        assert(Composable::ToJson(graph)==before);
        auto privateGraph=graph;
        assert(SaveParentReferenceDraft(privateGraph,"a","set","",direct,{{"armor","new-armor"},{"sigils","new-sigils"}},{},error));
        assert(privateGraph.equipment_sets.size()==graph.equipment_sets.size()+1);
        const auto* editedOwner=Composable::FindLoadout(privateGraph,"a");
        assert(editedOwner->equipment_set_id!="set");
        assert(editedOwner->refs==direct);
        assert(Composable::EffectiveRefs(privateGraph,*editedOwner).at("armor")=="new-armor");
        assert(Composable::EffectiveRefs(privateGraph,*editedOwner).at("sigils")=="new-sigils");
        assert(Composable::FindEquipmentSet(privateGraph,"set")->refs==original.refs);
        assert(Composable::ToJson(graph)==before);
        auto mixed=graph;
        assert(SaveParentReferenceDraft(mixed,"a","set","",direct,{{"armor","new-armor"},{"sigils","new-sigils"}},{"sigils"},error));
        assert(Composable::FindEquipmentSet(mixed,"set")->refs.at("sigils")=="new-sigils");
        assert(Composable::FindEquipmentSet(mixed,"set")->refs.at("armor")==original.refs.at("armor"));
        assert(Composable::Find(mixed,"armor","new-armor")->data==newArmor.data);
        auto shared=graph;
        assert(SaveParentReferenceDraft(shared,"a","set","",direct,{{"armor","new-armor"}},{"armor"},error));
        assert(shared.equipment_sets.size()==graph.equipment_sets.size());
        assert(Composable::EffectiveRefs(shared,*Composable::FindLoadout(shared,"b")).at("armor")=="new-armor");
        auto single=graph;
        assert(DetachEquipmentSet(single,"b",error));
        assert(SaveParentReferenceDraft(single,"a","set","",direct,{{"armor","new-armor"}},{},error));
        assert(single.equipment_sets.size()==graph.equipment_sets.size());
        assert(Composable::FindEquipmentSet(single,"set")->refs.at("armor")=="new-armor");
    }
    // Name provenance is explicit, not inferred from suffixes. Only pending
    // automatic names are repaired, without touching payload or exact IDs.
    {
        using namespace Composable;
        Document graph;
        const Json relicData={{"relic_id",42}};
        auto autoPart=GeneratedComponent(graph,"relic","auto",relicData);
        assert(autoPart.nameOrigin==NameOrigin::AutomaticPending);
        graph.components["relic"].push_back(autoPart);
        graph.components["relic"].push_back({"legacy","Relic (metadata pending)",relicData});
        graph.components["relic"].push_back({"custom","Keep me",relicData,NameOrigin::Manual});
        assert(!RepairPendingNames(graph,{}));
        const ComponentNameLookup lookup=[](const std::string& kind,uint32_t id){
            return kind=="item"&&id==42?std::string("Verified relic"):std::string{};
        };
        assert(RepairPendingNames(graph,lookup));
        assert(Find(graph,"relic","auto")->name=="Verified relic");
        assert(Find(graph,"relic","auto")->nameOrigin==NameOrigin::Automatic);
        assert(Find(graph,"relic","auto")->data==relicData);
        assert(Find(graph,"relic","legacy")->name=="Relic (metadata pending)");
        assert(Find(graph,"relic","custom")->name=="Keep me");
        assert(!RepairPendingNames(graph,[](const std::string&,uint32_t){return std::string("Changed upstream name");}));
        std::string kind,error;Component imported;
        auto packet=ExportComponent("relic",*Find(graph,"relic","auto"));
        assert(ImportComponent(packet,kind,imported,error));
        assert(imported.nameOrigin==NameOrigin::Automatic);
        packet["name_origin"]="invalid";
        assert(!ImportComponent(packet,kind,imported,error));
        packet.erase("name_origin");
        assert(ImportComponent(packet,kind,imported,error)&&imported.nameOrigin==NameOrigin::Unknown);
        Document restored;
        assert(FromJson(ToJson(graph),restored,error));
        assert(ToJson(graph)==ToJson(restored));
        auto edited=graph;
        Find(edited,"relic","auto")->data["relic_id"]=43;
        RefreshEditedAutomaticNames(graph,edited,lookup);
        assert(Find(edited,"relic","auto")->nameOrigin==NameOrigin::AutomaticPending);
        Find(edited,"relic","custom")->data["relic_id"]=43;
        RefreshEditedAutomaticNames(graph,edited,lookup);
        assert(Find(edited,"relic","custom")->name=="Keep me");
        const Json baseData={{"profession","Necromancer"},{"specializations",Json::array({Json{{"id",1}},Json{{"id",2}},Json{{"id",34}}})}};
        graph.components["base_build"].push_back({"old-auto","Old automatic",baseData,NameOrigin::Automatic});
        graph.components["base_build"].push_back({"old-manual","Keep manual",baseData,NameOrigin::Manual});
        graph.components["base_build"].push_back({"old-unknown","Keep unknown",baseData,NameOrigin::Unknown});
        const ComponentNameLookup baseNames=[](const std::string& kind,uint32_t id){
            if(kind=="spec_class")return std::string(id==34?"Necromancer:elite":"Necromancer:core");
            if(kind=="spec")return std::string(id==34?"Reaper":id==1?"Spite":"Soul Reaping");
            return std::string{};
        };
        assert(RepairAutomaticBaseBuildNames(graph,baseNames));
        assert(Find(graph,"base_build","old-auto")->name=="[Reaper] Spite, Soul Reaping");
        assert(Find(graph,"base_build","old-manual")->name=="Keep manual");
        assert(Find(graph,"base_build","old-unknown")->name=="Keep unknown");
        assert(!RepairAutomaticBaseBuildNames(graph,baseNames));
        Document loadout,importedGraph;
        assert(PutLoadout(loadout,a,error));
        const auto armorId=FindLoadout(loadout,"a")->refs.at("armor");
        assert(Find(loadout,"armor",armorId)->nameOrigin==NameOrigin::AutomaticPending);
        Json portable;
        assert(ExportPortableLoadout(loadout,"a",portable,error));
        assert(ImportPortableLoadout(importedGraph,portable,"imported",error));
        const auto importedArmor=FindLoadout(importedGraph,"imported")->refs.at("armor");
        assert(Find(importedGraph,"armor",importedArmor)->nameOrigin==NameOrigin::AutomaticPending);
        portable["components"]["armor"]["name_origin"]=true;
        const auto prior=ToJson(importedGraph);
        assert(!ImportPortableLoadout(importedGraph,portable,"invalid",error));
        assert(ToJson(importedGraph)==prior);
    }
    // Standalone creation reuses exact components and never modifies a Loadout.
    {
        const auto before=Composable::ToJson(doc);
        assert(!CreateEquipmentSet(doc,"manual","",{{"armor",armor}},err));
        assert(!CreateEquipmentSet(doc,"manual","Set",{},err));
        assert(!CreateEquipmentSet(doc,"manual","Set",{{"skills",skills}},err));
        assert(!CreateEquipmentSet(doc,"manual","Set",{{"armor","missing"}},err));
        assert(Composable::ToJson(doc)==before);
        assert(CreateEquipmentSet(doc,"manual","Set",{{"armor",armor}},err));
        assert(Composable::FindEquipmentSet(doc,"manual")->refs.at("armor")==armor);
        assert(Composable::ToJson(doc)["loadouts"]==before["loadouts"]);
        assert(!CreateEquipmentSet(doc,"manual","Duplicate",{{"armor",armor}},err));
    }
    // The grouped browser uses empty facets as All and stable sort keys
    // independent of category ordering or component content.
    {
        namespace B=AlterEgo::ComponentBrowse;
        assert(B::MatchesKind({},"base_build")&&B::MatchesKind({},"relic"));
        assert(B::MatchesKind({"armor","runes"},"runes"));
        assert(!B::MatchesKind({"armor","runes"},"skills"));
        const auto alpha=B::Key("alpha","a",5),beta=B::Key("Beta","b",1),
            same=B::Key("ALPHA","z",5);
        assert(B::Less(alpha,beta,false,true)&&B::Less(beta,alpha,false,false));
        assert(B::Less(beta,alpha,true,true)&&B::Less(alpha,beta,true,false));
        assert(B::Less(alpha,same,true,true)&&B::Less(alpha,same,true,false));
        assert(!B::Less(alpha,alpha,false,true)&&!B::Less(alpha,alpha,true,false));
    }
    return 0;
}
