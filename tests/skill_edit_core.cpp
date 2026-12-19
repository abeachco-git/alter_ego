#include "../src/SkillEditCore.h"
#include "../src/WeaponSkillPresentation.h"
#include "../src/TooltipCore.h"
#include "../src/ChatLink.h"
#include "../src/ArtworkRequest.h"
#include <set>
#include "../src/CatalogRowCore.h"
#include <cassert>
#include <nlohmann/json.hpp>
struct TestBar { uint32_t heal=0, utilities[3]={0,0,0}, elite=0; };
struct TestLinkBuild {
    std::string profession="Ranger";
    struct Spec { uint32_t spec_id=0;int traits[3]={}; } specializations[3];
    TestBar terrestrial_skills,aquatic_skills;
    struct Pets { uint32_t terrestrial[2]={},aquatic[2]={}; } pets;
    std::vector<uint32_t> weapons;
};
int case_skill_edit_core(int,char**) {
    {
        using namespace AlterEgo;
        // API-shaped trait identities must resolve to exact tier positions,
        // not be interpreted directly as the native two-bit wire choices.
        const std::vector<uint32_t> ids={1101,1102,1103,1201,1202,1203,1301,1302,1303};
        TestLinkBuild b;
        for(auto& spec:b.specializations){
            spec.spec_id=34;spec.traits[0]=1101;spec.traits[1]=1202;spec.traits[2]=1303;
        }
        b.terrestrial_skills={101,{102,103,104},105};
        b.aquatic_skills=b.terrestrial_skills;
        auto trait=[&](uint32_t spec,int tier,int id){
            return SkillEdit::BuildTraitChoice(tier,id,spec==34?&ids:nullptr);
        };
        auto palette=[](uint32_t id,int,int,const DecodedBuildLink&)->std::optional<uint32_t>{
            return id==999?std::nullopt:std::optional<uint32_t>(id);
        };
        auto legend=[](int i)->std::optional<uint32_t>{return static_cast<uint32_t>(i%2+1);};
        std::string failure;
        auto project=[&]{return ProjectDerivedBuildLink(b,trait,palette,legend,std::nullopt,std::nullopt,&failure);};
        for(const auto* profession:{"Guardian","Warrior","Engineer","Ranger","Thief","Elementalist","Mesmer","Necromancer","Revenant"}){
            b.profession=profession;
            const auto link=project();assert(link&&failure.empty());
            for(const auto& line:link->specs)assert(line.traits[0]==1&&line.traits[1]==2&&line.traits[2]==3);
            assert(link->terrestrial_skills[0]==101&&link->aquatic_skills[4]==105);
        }
        b.profession="Necromancer";
        b.specializations[0].traits[1]=1101;assert(!project()&&failure.find("1101")!=std::string::npos);
        b.specializations[0].traits[1]=1202;
        b.specializations[0].spec_id=35;assert(!project()&&failure.find("35")!=std::string::npos);
        b.specializations[0].spec_id=34;
        b.aquatic_skills.utilities[1]=999;assert(!project()&&failure.find("Aquatic skill slot 3")!=std::string::npos);
        b.aquatic_skills.utilities[1]=103;assert(project()&&failure.empty());
        assert(SkillEdit::BuildTraitChoice(0,0,nullptr)==0);
        assert(!SkillEdit::BuildTraitChoice(0,-2,nullptr));
        assert(SkillEdit::BuildTraitChoice(0,-2,nullptr,true)==2);
        assert(!SkillEdit::BuildTraitChoice(0,-4,nullptr,true));
        assert(!SkillEdit::BuildTraitChoice(0,1101,nullptr));
    }
    {
        namespace WS=AlterEgo::WeaponSkills;
        namespace WP=WS::Presentation;
        const std::array<std::string,6> types={"Sword","Dagger","Staff","","Trident","Spear"};
        auto c=WP::EquipmentContext("Elementalist",types,0,WP::WeaverElite);
        assert(c.mainhand=="Sword"&&c.offhand=="Dagger"&&c.offhandKnown);
        WP::SelectAttunements(c,1,3);assert(c.primaryAttunement=="Water"&&c.secondaryAttunement=="Earth");
        WP::SelectAttunements(c,2,2);assert(c.primaryAttunement=="Air"&&c.secondaryAttunement=="Air");
        c.elite.reset();WP::SelectAttunements(c,3,1);assert(c.primaryAttunement=="Earth"&&c.secondaryAttunement.empty());
        c.elite=0;WP::SelectAttunements(c,3,1);assert(c.secondaryAttunement=="Earth");
        c=WP::EquipmentContext("Elementalist",types,2,WP::WeaverElite);
        assert(c.environment==WS::Environment::Aquatic&&c.mainhand=="Trident"&&c.offhand.empty());
        c=WP::EquipmentContext("Ranger",{"Hammer","","","","",""},0,WP::UntamedElite);
        WP::SelectHammer(c,1,1);WP::SelectHammer(c,2,2);WP::SelectHammer(c,3,0);
        assert(c.hammerUnleashed[1]==false&&c.hammerUnleashed[2]==true&&!c.hammerUnleashed[3]);
        assert(!c.offhandKnown);
        WS::Slot s;s.evidence=WS::Evidence::Conditional;
        WS::Candidate a;a.id=12;a.reference=WS::Definition{};a.reference->verifiedAt=1;
        s.candidates={a,a};assert(!s.UniqueId()&&WP::ConditionalArtworkId(s)==12);
        a.id=15;s.candidates.push_back(a);assert(!WP::ConditionalArtworkId(s));
        s.evidence=WS::Evidence::Ambiguous;assert(!s.UniqueId()&&!WP::ConditionalArtworkId(s));
        std::vector<uint32_t> demand={12,0,15};WP::MergeDemand(demand,WP::CandidateIds(s));WP::Deduplicate(demand);
        assert((demand==std::vector<uint32_t>{12,15}));
        // Two-stage flips, three-stage chains, open/malformed links and wrap.
        WS::Definitions chain;
        auto put=[&](uint32_t id,uint32_t next,uint32_t flip,uint32_t previous=0){
            auto& d=chain[id];d.verifiedAt=1;d.next=next;d.flip=flip;d.previous=previous;
        };
        auto find=[&](uint32_t id)->std::optional<WS::Definition>{
            auto it=chain.find(id);return it==chain.end()?std::nullopt:std::optional<WS::Definition>(it->second);
        };
        put(10,0,11);put(11,0,10);
        auto sequence=WP::BuildReferenceCycle(10,find);
        assert((sequence.ids==std::vector<uint32_t>{10,11})&&!sequence.pending);
        assert(sequence.Next(0)==1&&sequence.Next(1)==0);
        put(20,21,0);put(21,22,0,20);put(22,0,0,21);
        sequence=WP::BuildReferenceCycle(20,find);
        assert((sequence.ids==std::vector<uint32_t>{20,21,22})&&!sequence.pending);
        assert(sequence.Next(0)==1&&sequence.Next(1)==2&&sequence.Next(2)==0);
        put(30,31,0);sequence=WP::BuildReferenceCycle(30,find);
        assert((sequence.ids==std::vector<uint32_t>{30,31})&&sequence.pending&&sequence.Next(1)==1);
        put(31,31,0);sequence=WP::BuildReferenceCycle(30,find);
        assert(sequence.ids.size()==2&&!sequence.pending&&sequence.Next(1)==0);
        put(40,41,42);sequence=WP::BuildReferenceCycle(40,find);
        assert(sequence.ids.size()==1&&!sequence.pending);
        put(50,0,0,49);assert(WP::BuildReferenceCycle(50,find).ids.size()==1);
        for(uint32_t id=1000;id<1100;++id)put(id,id+1,0);
        assert(WP::BuildReferenceCycle(1000,find).ids.size()==64);
        struct Line{uint32_t spec_id=0;int traits[3]={};bool explicitly_empty=false;uint8_t empty_traits=0;};
        Line lines[3]={{1,{-1,105,0},false,4},{0,{},true,0},{0,{},true,0}};
        auto lookup=[](uint32_t)->std::optional<std::vector<uint32_t>>{return std::vector<uint32_t>{101,102,103,104,105,106,107,108,109};};
        const auto selected=WP::SelectedTraits(lines,lookup);assert(selected&&selected->count(101)&&selected->count(105)&&selected->size()==2);
        lines[0].empty_traits=0;assert(!WP::SelectedTraits(lines,lookup));
        TestBar bar;bar.heal=12;bar.utilities[0]=12;bar.elite=15;
        assert((WP::ExplicitParents(&bar)==std::vector<uint32_t>{12,15}));
        assert(!WP::HasWeapon({}));
        assert(WP::ConfigurationScope({"Sword","","Dagger","","",""})!=
               WP::ConfigurationScope({"Sword","Dagger","","","",""}));
        assert(WP::ConfigurationScope(types)==WP::ConfigurationScope(types));
        // Exercise the same projection used by the renderer against the
        // canonical resolvers, rather than testing selectors in isolation.
        WS::Weapons engineer;
        engineer["Sword"].slot_candidates[{"","",0}]={43476,70514};
        engineer["Sword"].slot_candidates[{"","",1}]={44110,71121};
        engineer["Sword"].slot_candidates[{"","",2}]={40160,69565};
        engineer["Shield"].slot_candidates[{"","",3}]={123};
        auto e=WP::EquipmentContext("Engineer",{"Sword","Shield","","","",""},0,0);
        auto eb=WS::Resolve(engineer,e);
        assert(eb[0].UniqueId()==70514&&eb[1].UniqueId()==71121&&eb[2].UniqueId()==69565);
        assert(eb[3].UniqueId()==123&&eb[4].evidence==WS::Evidence::Missing);
        e.elite=57;assert(WS::Resolve(engineer,e)[0].UniqueId()==43476);
        e.elite.reset();eb=WS::Resolve(engineer,e);
        assert(eb[0].evidence==WS::Evidence::Conditional&&!eb[0].UniqueId()&&WP::CandidateIds(eb[0]).size()==2);
        engineer["Shield"].slot_candidates[{"","",3}]={123,124};
        assert(WS::Resolve(engineer,e)[3].evidence==WS::Evidence::Ambiguous);
        WS::Weapons elementalist;
        for(int j=0;j<5;++j){
            elementalist["Staff"].slot_candidates[{"Fire","",j}]={static_cast<uint32_t>(100+j)};
            elementalist["Staff"].slot_candidates[{"Water","",j}]={static_cast<uint32_t>(200+j)};
            elementalist["Trident"].slot_candidates[{"Fire","",j}]={static_cast<uint32_t>(300+j)};
            elementalist["Trident"].slot_candidates[{"Water","",j}]={static_cast<uint32_t>(400+j)};
        }
        elementalist["Staff"].two_handed=true;
        elementalist["Staff"].slot_candidates[{"Fire","",2}].insert(40332);
        auto el=WP::EquipmentContext("Elementalist",{"Staff","","","","Trident",""},0,0);
        WP::SelectAttunements(el,1,0);auto elb=WS::Resolve(elementalist,el);
        for(size_t j=0;j<5;++j)assert(elb[j].UniqueId()==200+j);
        el.elite=WP::WeaverElite;WP::SelectAttunements(el,0,1);elb=WS::Resolve(elementalist,el);
        assert(elb[0].UniqueId()==100&&elb[1].UniqueId()==101&&elb[2].UniqueId()==40332&&
               elb[3].UniqueId()==203&&elb[4].UniqueId()==204);
        WP::SelectAttunements(el,1,1);assert(WS::Resolve(elementalist,el)[2].UniqueId()==202);
        auto aq=WP::EquipmentContext("Elementalist",{"Staff","","","","Trident",""},2,0);
        WP::SelectAttunements(aq,1,1);assert(WS::Resolve(elementalist,aq)[4].UniqueId()==404);
        WS::Weapons thief;
        thief["Dagger"].slot_candidates[{"","",0}]={101};
        thief["Dagger"].slot_candidates[{"","Pistol",2}]={102};
        thief["Dagger"].slot_candidates[{"","Dagger",2}]={103};
        auto th=WP::EquipmentContext("Thief",{"Dagger","Pistol","","","",""},0,0);
        assert(WS::Resolve(thief,th)[2].UniqueId()==102);
        th=WP::EquipmentContext("Thief",{"Dagger","Dagger","","","",""},0,0);
        assert(WS::Resolve(thief,th)[2].UniqueId()==103);
        th=WP::EquipmentContext("Thief",{"Dagger","","","","",""},0,0);
        assert(WS::Resolve(thief,th)[2].evidence==WS::Evidence::Conditional);
        assert(WS::Resolve(thief,th)[4].evidence==WS::Evidence::Inapplicable);
        WS::Definition stealth;stealth.type="Weapon";stealth.weapon="Dagger";
        stealth.slot="Weapon_1";stealth.professions={"Thief"};stealth.noUnderwater=true;stealth.verifiedAt=1;
        const auto cb=WS::ResolveConditional(th,{},{{13005,stealth}});
        assert(cb.size()==1&&cb[0].kind==WS::ConditionalKind::StealthAttack);
        assert(WP::WeaponScoped(cb[0].kind)&&!WP::WeaponScoped(WS::ConditionalKind::Shroud));
        assert(WP::WeaponScoped(WS::ConditionalKind::MirageAmbush)&&WP::WeaponScoped(WS::ConditionalKind::UnleashedAmbush));
        const auto independent=WP::EnvironmentReferenceContext(th);
        assert(independent.mainhand.empty()&&independent.offhand.empty()&&!independent.offhandKnown);
        assert(independent.profession==th.profession&&independent.elite==th.elite&&independent.environment==th.environment);
        assert(WS::ConditionalReferenceIds(independent).empty());
        WS::Context necro;necro.profession="Necromancer";necro.mainhand="Greatsword";necro.elite=34;
        auto shroud=WP::EnvironmentReferenceContext(necro);
        assert(!WS::ConditionalReferenceIds(shroud).empty());
        assert(WS::ConditionalReferenceIds(shroud)==WS::ConditionalReferenceIds(necro));
        necro.mainhand="Sword";
        assert(WS::ConditionalReferenceIds(shroud)==WS::ConditionalReferenceIds(necro));
        necro.environment=WS::Environment::Aquatic;
        shroud=WP::EnvironmentReferenceContext(necro);
        assert(shroud.environment==WS::Environment::Aquatic&&!WS::ConditionalReferenceIds(shroud).empty());
        assert(cb[0].slots[0].evidence==WS::Evidence::Conditional&&WP::ConditionalArtworkId(cb[0].slots[0])==13005);
        assert(WS::Resolve(thief,th)[0].UniqueId()==101);
        WS::Weapons ranger;ranger["Hammer"].two_handed=true;
        ranger["Hammer"].slot_candidates[{"","",1}]={69167};
        WS::Definition hammer;hammer.type="Weapon";hammer.weapon="Hammer";hammer.slot="Weapon_2";
        hammer.professions={"Ranger"};hammer.verifiedAt=1;hammer.flip=63335;
        const WS::Definitions hammerDefs={{69167,hammer},{63366,hammer},{63335,hammer}};
        auto h=WP::EquipmentContext("Ranger",{"Hammer","","","","",""},0,0);
        WP::SelectHammer(h,1,1);assert(WS::Resolve(ranger,h,hammerDefs)[1].UniqueId()==69167);
        h.elite=WP::UntamedElite;assert(WS::Resolve(ranger,h,hammerDefs)[1].UniqueId()==63366);
        WP::SelectHammer(h,1,2);assert(WS::Resolve(ranger,h,hammerDefs)[1].UniqueId()==63335);
        WP::SelectHammer(h,1,0);assert(WS::Resolve(ranger,h,hammerDefs)[1].evidence==WS::Evidence::Conditional);
    }
    {
        using namespace AlterEgo;
        TestLinkBuild b;
        b.specializations[0].spec_id=255;b.specializations[0].traits[1]=3;
        b.terrestrial_skills.heal=101;b.aquatic_skills.utilities[1]=102;
        b.pets.terrestrial[0]=255;b.pets.aquatic[1]=9;b.weapons={65535};
        auto trait=[](uint32_t,int,int v)->std::optional<int>{return v;};
        auto palette=[](uint32_t id)->uint32_t{return id==101?65535:id==102?22:0;};
        auto legend=[](int)->std::optional<uint32_t>{return 0;};
        auto project=[&]{return ProjectDerivedBuildLink(b,trait,palette,legend);};
        auto link=project();
        assert(link&&link->profession==PROF_RANGER&&link->specs[0].spec_id==255&&link->specs[0].traits[1]==3);
        assert(link->terrestrial_skills[0]==65535&&link->aquatic_skills[2]==22&&link->pets[0]==255&&link->pets[3]==9&&link->weapons[0]==65535);
        b.pets.aquatic[1]=256;assert(!project());b.pets.aquatic[1]=9;
        b.specializations[0].spec_id=256;assert(!project());b.specializations[0].spec_id=255;
        b.specializations[0].traits[1]=4;assert(!project());b.specializations[0].traits[1]=3;
        b.aquatic_skills.elite=103;assert(!project());b.aquatic_skills.elite=0;
        b.weapons={65536};assert(!project());b.weapons.assign(256,1);assert(!project());b.weapons.clear();
        auto unresolvedTrait=[](uint32_t,int,int)->std::optional<int>{return std::nullopt;};
        assert(!ProjectDerivedBuildLink(b,unresolvedTrait,palette,legend));
        b.profession="Revenant";
        auto unresolvedLegend=[](int i)->std::optional<uint32_t>{return i==2?std::nullopt:std::optional<uint32_t>(13);};
        assert(!ProjectDerivedBuildLink(b,trait,palette,unresolvedLegend));
        auto oversizedLegend=[](int)->std::optional<uint32_t>{return 256;};
        assert(!ProjectDerivedBuildLink(b,trait,palette,oversizedLegend));
        auto duplicateLegend=[](int)->std::optional<uint32_t>{return 13;};
        assert(!ProjectDerivedBuildLink(b,trait,palette,duplicateLegend));
        assert(!ProjectDerivedBuildLink(b,trait,palette,legend));
        auto knownLegend=[](int i)->std::optional<uint32_t>{return static_cast<uint32_t>(13+i);};
        InactiveLegendPalettes raw={1,0,65535,4,5,6};
        const InactiveLegendContext context={LegendPaletteContext{13,14,0},LegendPaletteContext{15,16,0}};
        assert(!ProjectDerivedBuildLink(b,trait,palette,knownLegend,raw));
        auto rev=ProjectDerivedBuildLink(b,trait,palette,knownLegend,raw,context);
        assert(rev&&rev->legends[3]==16&&rev->inactive_rev_skills[2]==65535);
        auto changed=context;changed[1][1]=12;
        assert(!ProjectDerivedBuildLink(b,trait,palette,knownLegend,raw,changed));
        auto partial=context;partial[1]=UnknownLegendPaletteContext;
        assert(!ProjectDerivedBuildLink(b,trait,palette,knownLegend,raw,partial));
        InactiveLegendPalettes landOnly={1,0,65535,0,0,0};
        assert(ProjectDerivedBuildLink(b,trait,palette,knownLegend,landOnly,partial));
        b.specializations[2].spec_id=4;
        assert(!ProjectDerivedBuildLink(b,trait,palette,knownLegend,raw,context));
        b.specializations[2].spec_id=0;
        const auto slots=SkillEdit::InactiveUtilityDisplay(raw,context[0],0,[](uint16_t p,uint32_t legend,int env,int slot){
            return p==1&&legend==14&&env==0&&slot==1?123u:0u;
        });
        assert(slots[0].id==123&&slots[1].evidence==SkillEdit::SlotEvidence::Empty&&slots[2].evidence==SkillEdit::SlotEvidence::Unresolved);
        b.profession="Unknown";assert(!project());
    }
    {
        using namespace AlterEgo;
        // Synthetic shared palettes: exact positive membership in a role
        // disambiguates, never arbitrary last occurrence.
        const PalettePairs pairs={{11,100},{11,200},{11,201},{12,202},{13,202},{11,200}};
        assert(ResolveLegendPalette(pairs,11,{100})==100);
        assert(ResolveLegendPalette(pairs,11,{100},true)==0);
        assert(ResolveLegendPalette(pairs,12,{202},true)==202);
        assert(ResolveLegendPalette(pairs,11,{200,201})==0);
        assert(ResolveLegendPalette(pairs,11,{999})==0);
        assert(ResolveLegendPalette(pairs,11,{})==0);
        assert(UniqueSkillPalette(pairs,100)==11);
        assert(UniqueSkillPalette(pairs,202)==0);
        const LegendRoleSkills anchor={100,101,102,103,104},target={200,201,202,203,204};
        PalettePairs anchored;
        for(size_t i=0;i<anchor.size();++i)anchored.emplace_back(RevenantRolePalettes[i],anchor[i]);
        auto contextual=[&](uint16_t p,int slot=1,uint32_t code=2,int env=0){
            return ResolveSharedTerrestrialLegendRole(anchored,p,code,env,slot,target,anchor);
        };
        assert(contextual(4564,1)==203&&contextual(4614,3)==201&&contextual(4651,2)==202);
        assert(contextual(4572,0)==200&&contextual(4554,4)==204);
        assert(!contextual(4572,1)&&!contextual(4564,0)&&!contextual(4554,2));
        assert(!contextual(4614,1,7)&&!contextual(4614,1,8)&&!contextual(4614,1,2,1));
        assert(!contextual(4572,0,6)&&contextual(4614,1,6)==201);
        assert(ContextualRevenantReverse(203,0,[&](uint16_t p){return contextual(p);})==4564);
        assert(!ContextualRevenantReverse(999,4564,[&](uint16_t p){return contextual(p);}));
        // A shared direct pair cannot bypass unresolved legend or role context.
        assert(!ContextualRevenantReverse(101,4614,[](uint16_t){return 0u;}));
        assert(!ContextualRevenantReverse(201,4614,[&](uint16_t p){return contextual(p,0);}));
        assert(!ContextualRevenantReverse(201,4614,[&](uint16_t p){return contextual(p,1,7);}));
        assert(ContextualRevenantReverse(201,4614,[&](uint16_t p){return contextual(p,3);})==4614);
        // Nonshared direct pairs require the same positive contextual proof.
        assert(!ContextualRevenantReverse(999,999,[](uint16_t){return 0u;}));
        assert(!ContextualRevenantReverse(999,999,[](uint16_t){return 100u;}));
        assert(ContextualRevenantReverse(999,999,[](uint16_t p){return p==999?999u:0u;})==999);
        assert(!ContextualRevenantReverse(999,11,[&](uint16_t p){return ResolveLegendPalette(pairs,p,{200});}));
        assert(IsRevenantSharedRolePalette(4572)&&!IsRevenantSharedRolePalette(999));
        assert(!CompleteLegendRoles(200,std::vector<uint32_t>{201,201,203},204));
        assert(!CompleteLegendRoles(200,std::vector<uint32_t>{201,202},204));
        assert(CompleteLegendRoles(200,std::vector<uint32_t>{201,202,203},204)==target);
        anchored.emplace_back(999,203);assert(!contextual(4564));anchored.pop_back();
        anchored.emplace_back(4564,999);assert(!contextual(4564));anchored.pop_back();
        anchored.pop_back();assert(!contextual(4614));
        DecodedBuildLink packet{};packet.profession=PROF_REVENANT;
        packet.active_palettes_known=true;packet.companion_choices_known=true;
        packet.specs[2].spec_id=42;
        packet.legends[0]=7;packet.legends[1]=8;
        packet.legends[2]=2;packet.legends[3]=3;
        packet.terrestrial_skills[0]=11;packet.terrestrial_skills[1]=12;
        packet.aquatic_skills[4]=65535;
        auto evidence=RecordRevenantActivePalettes(packet,[&](uint16_t p,uint32_t legend,int env,int slot){
            return env==0&&slot==0&&legend==7?ResolveLegendPalette(pairs,p,{100}):0u;
        });
        assert(evidence&&ValidRevenantActivePaletteEvidence(*evidence));
        assert((*evidence)[0][1]==100&&(*evidence)[1][0]==12&&(*evidence)[1][1]==0);
        assert((*evidence)[9][0]==65535);
        auto reverse=[&](uint32_t id){return UniqueSkillPalette(pairs,id);};
        assert(ProjectRevenantPalette(evidence,100,0,0,packet,reverse)==11);
        assert(ProjectRevenantPalette(evidence,0,0,1,packet,reverse)==12);
        assert(ProjectRevenantPalette(evidence,0,1,4,packet,reverse)==65535);
        // Changing only the partner of Alliance/Entity invalidates the
        // recorded terrestrial context, but not its independent aquatic pair.
        packet.legends[1]=2;
        assert(!ProjectRevenantPalette(evidence,0,0,1,packet,reverse));
        assert(ProjectRevenantPalette(evidence,0,1,4,packet,reverse)==65535);
        assert(ProjectRevenantPalette(evidence,200,0,1,packet,reverse)==11);
        assert(!ProjectRevenantPalette(evidence,202,0,1,packet,reverse));
        // Equal raw bytes with an unknown/duplicate pair are not qualified
        // native link evidence, even though the original packet is retained.
        auto unqualified=*evidence;
        packet.legends[1]=packet.legends[0];
        unqualified[0][3]=packet.legends[1];
        assert(!ProjectRevenantPalette(unqualified,100,0,0,packet,reverse));
        assert(!ProjectRevenantPalette(std::nullopt,200,0,1,packet,reverse));
        packet.legends[1]=2;
        packet.companion_choices_known=false;
        // Pair-qualified protocol resolution cannot infer exceptional roles.
        auto canonical=[](uint32_t id){return id;};
        assert(IndependentlyResolvableStance({1,8,34},0,canonical));
        assert(!IndependentlyResolvableStance({1,8,34},1,canonical));
        assert(!IndependentlyResolvableStance({1,1,34},0,canonical));
        assert(!IndependentlyResolvableStance({1,0,34},0,canonical));
        auto partial=RecordRevenantActivePalettes(packet,[](auto...){return 100u;});
        assert(partial&&(*partial)[0][0]==11&&(*partial)[0][1]==0&&(*partial)[0][2]==256);
        assert(ValidRevenantActivePaletteEvidence(*partial));
        assert(!ProjectRevenantPalette(partial,0,0,0,packet,reverse));
        packet.active_palettes_known=false;
        assert(!RecordRevenantActivePalettes(packet,[](auto...){return 0u;}));
    }
    using namespace AlterEgo::SkillEdit;
    {
        struct Bar {uint32_t heal=200;std::array<uint32_t,3> utilities{10,201,999};uint32_t elite=202;};
        Bar bar;
        const auto requirement=[](uint32_t id)->std::optional<uint32_t>{
            if(id==999)return std::nullopt;
            return id==10?0u:60u;
        };
        assert(ClearIncompatibleEliteSkills(bar,60,34,requirement)==3);
        assert(bar.heal==0&&bar.elite==0&&bar.utilities[0]==10&&bar.utilities[1]==0&&bar.utilities[2]==999);
        Bar unchanged;
        assert(ClearIncompatibleEliteSkills(unchanged,60,60,requirement)==0);
        assert(ClearIncompatibleEliteSkills(unchanged,60,std::nullopt,requirement)==0);
        assert(unchanged.heal==200);
        // Replacing a Base Build reference is an explicit revalidation even
        // when both references resolve to the same elite identity.
        Bar existingMismatch;
        assert(ClearIncompatibleEliteSkills(existingMismatch,34,34,requirement,true)==3);
        assert(existingMismatch.heal==0&&existingMismatch.elite==0&&existingMismatch.utilities[0]==10&&existingMismatch.utilities[2]==999);
        Bar replacement;assert(ClearIncompatibleEliteSkills(replacement,60,34,requirement,true)==3);
        Bar unresolved;assert(ClearIncompatibleEliteSkills(unresolved,60,std::nullopt,requirement,true)==0);
        assert(unresolved.heal==200);
        // A transition performed while metadata is missing remembers only
        // original slots. New/manual values are never pruned by stale marks.
        DraftSkillPruning late;
        Bar lateBar;
        assert(ClearIncompatibleEliteSkills(lateBar,60,std::nullopt,requirement,true,&late.pending[0])==0);
        assert(late.HasPending()&&late.pending[0][0]==200&&late.pending[0][3]==999);
        auto prior=DisplayBar(lateBar);
        assert(SetSlot(lateBar,0,555));
        late.RecordManual(false,prior,DisplayBar(lateBar));
        prior=DisplayBar(lateBar);
        assert(ResolvePendingEliteSkills(lateBar,34,requirement,late.pending[0])==2);
        late.RecordAutomatic(false,prior,DisplayBar(lateBar));
        assert(lateBar.heal==555&&lateBar.utilities[0]==10&&lateBar.utilities[2]==999);
        assert(late.pending[0][0]==0&&late.pending[0][3]==999&&late.HasPending());
        assert(ResolvePendingEliteSkills(lateBar,34,[](uint32_t)->std::optional<uint32_t>{return 60u;},late.pending[0])==1);
        assert(!late.HasPending()&&lateBar.heal==555);
        // Successive transitions and explicit manual edits must not be
        // reconstructed from the final specialization alone.
        DraftSkillPruning tracking;
        Bar draft;const Bar original=draft;
        auto old=DisplayBar(draft);
        assert(ClearIncompatibleEliteSkills(draft,60,34,requirement)==3);
        tracking.RecordAutomatic(false,old,DisplayBar(draft));
        assert(ClearIncompatibleEliteSkills(draft,34,60,requirement)==0);
        Bar expected=original;tracking.ApplyToBaseline(expected,false);
        assert(expected.heal==0&&expected.elite==0&&expected.utilities[1]==0);
        assert(expected.utilities[0]==10&&expected.utilities[2]==999);
        Bar aquatic=original;tracking.ApplyToBaseline(aquatic,true);assert(aquatic.heal==200);
        old=DisplayBar(draft);assert(SetSlot(draft,0,999));
        tracking.RecordManual(false,old,DisplayBar(draft));
        old=DisplayBar(draft);assert(SetSlot(draft,0,0));
        tracking.RecordManual(false,old,DisplayBar(draft));
        expected=original;tracking.ApplyToBaseline(expected,false);assert(expected.heal==200);
        // A manual replacement that is automatically cleared was never the
        // original slot's value, and must not authorize dropping that edit.
        old=DisplayBar(draft);assert(SetSlot(draft,0,201));
        tracking.RecordManual(false,old,DisplayBar(draft));
        old=DisplayBar(draft);assert(ClearIncompatibleEliteSkills(draft,60,34,requirement)==1);
        tracking.RecordAutomatic(false,old,DisplayBar(draft));
        expected=original;tracking.ApplyToBaseline(expected,false);assert(expected.heal==200);
    }
    {
        const auto lookup=[](uint32_t id)->EliteContext{
            if(id==34)return std::string("Reaper");
            if(id==1||id==2||id==3)return std::string{};
            return std::nullopt;
        };
        assert(ResolveEliteId({1,2,34},lookup)==34);
        assert(ResolveEliteId({1,2,3},lookup)==0);
        assert(!ResolveEliteId({34,2,1},lookup));
        assert(!ResolveEliteId({1,1,34},lookup));
        assert(!ResolveEliteId({1,2,99},lookup));
        assert(EligibleEliteIds(34)==std::vector<uint32_t>{34});
        assert(EligibleEliteIds(0).empty()&&EligibleEliteIds(std::nullopt).empty());
    }
    {
        const std::vector<std::string> necro={"Necromancer"}, engineer={"Engineer"};
        const std::vector<uint32_t> reaper={34}, scourge={60}, core={};
        for(const std::string role:{"Heal","Utility","Elite"}){
            auto allowed=[&](const std::vector<uint32_t>& specs,uint32_t required,bool aquatic,
                std::optional<bool> noWater,const std::vector<std::string>& owners,const std::string& type){
                return OrdinarySkillChoiceAllowed("Necromancer",role,specs,aquatic,100,type,owners,required,noWater);
            };
            assert(allowed(reaper,34,false,std::nullopt,necro,role));
            assert(allowed(reaper,0,false,std::nullopt,necro,role));
            assert(!allowed(reaper,60,false,false,necro,role));
            assert(!allowed(core,34,false,false,necro,role));
            assert(allowed(scourge,60,true,false,necro,role));
            assert(!allowed(reaper,34,true,true,necro,role));
            assert(!allowed(reaper,34,true,std::nullopt,necro,role));
            assert(!allowed(reaper,34,false,false,engineer,role));
            assert(!allowed(reaper,34,false,false,{},role));
            assert(!allowed(reaper,34,false,false,necro,"Weapon"));
            assert(!OrdinarySkillChoiceAllowed("Revenant",role,{},false,100,role,{"Revenant"},0,false));
            assert(!OrdinarySkillChoiceAllowed("",role,{},false,100,role,necro,0,false));
            assert(OrdinarySkillChoiceAllowed("Necromancer",role,{},true,0,"",{},0,std::nullopt));
        }
    }
    {
        struct RetrievedBar {uint32_t heal;uint32_t utilities[3];uint32_t elite;uint8_t empty_slots;};
        RetrievedBar api{77043,{76805,77291,77243},76968,0};
        auto resolve=[](uint16_t palette,uint32_t legend,int env,int slot)->uint32_t{
            if(env||!(legend==2||legend==3))return 0;
            const auto role=AlterEgo::RevenantSharedRole(palette,slot);
            return role<0?0:1000*legend+static_cast<uint32_t>(role+1);
        };
        auto assassin=ProjectRetrievedSkillBar(api,true,2,0,resolve);
        auto dwarf=ProjectRetrievedSkillBar(api,true,3,0,resolve);
        assert(assassin.slots[0].id==2001&&assassin.slots[1].id==2004&&assassin.slots[2].id==2003&&assassin.slots[3].id==2002&&assassin.slots[4].id==2005);
        assert(dwarf.slots[1].id==3004&&api.utilities[0]==76805);
        auto unavailable=ProjectRetrievedSkillBar(api,true,0,0,resolve);
        assert(unavailable.slots[1].evidence==SlotEvidence::Unresolved&&unavailable.sharedPalettes[1]==4564);
        auto projected=api;ApplyRetrievedSkillProjection(projected,assassin);
        assert(projected.utilities[0]==2004&&api.utilities[0]==76805);
        RetrievedBar waterApi{77043,{0,0,0},0,30};
        auto waterProjection=ProjectRetrievedSkillBar(waterApi,true,3,1,resolve);
        assert(waterProjection.slots[0].evidence==SlotEvidence::Unresolved&&waterProjection.slots[1].evidence==SlotEvidence::Empty);
        api.utilities[0]=77043;api.utilities[1]=999;
        auto invalid=ProjectRetrievedSkillBar(api,true,2,0,resolve);
        assert(invalid.slots[1].evidence==SlotEvidence::Unresolved&&invalid.slots[2].id==999);
        assert(ProjectRetrievedSkillBar(api,false,2,0,resolve).slots[0].id==77043);
        // Retrieved native export may encode explicit emptiness, not
        // unrecorded or unresolved fields. Land/water evidence is separate.
        RetrievedBar sparse{1,{2,0,4},5,0};
        const auto land=ProjectRetrievedSkillBar(sparse,false,0,0,resolve);
        assert(RetrievedSkillLinkFailure(land,false).find("Terrestrial Utility 2")!=std::string::npos);
        sparse.empty_slots=4;
        assert(RetrievedSkillLinkFailure(ProjectRetrievedSkillBar(sparse,false,0,0,resolve),false).empty());
        assert(RetrievedSkillLinkFailure(waterProjection,true).find("Aquatic Heal")!=std::string::npos);
        assert(RetrievedSkillLinkFailure(assassin,false).empty());
        assert(!RetrievedSkillLinkFailure(unavailable,false).empty());
        struct RetrievedBuild {
            struct Line{uint32_t spec_id=0;int traits[3]={};bool explicitly_empty=false;uint8_t empty_traits=0;};
            Line specializations[3];
            RetrievedBar terrestrial_skills{},aquatic_skills{};
        } build;
        assert(!RetrievedSpecializationLinkFailure(build).empty());
        for(auto& line:build.specializations)line.explicitly_empty=true;
        assert(RetrievedSpecializationLinkFailure(build).empty());
        build.specializations[0]={34,{11,0,13},false,0};
        assert(!RetrievedSpecializationLinkFailure(build).empty());
        build.specializations[0].empty_traits=2;
        assert(RetrievedSpecializationLinkFailure(build).empty());
        build.terrestrial_skills={77043,{76805,77291,77243},76968,0};
        // An omitted water bar blocks Skills/Stances capture but not a
        // qualified independent base, pet or equipment capture.
        assert(RetrievedBuildCaptureFailure(build,true,false).empty());
        assert(RetrievedBuildCaptureFailure(build,false,false).empty());
        assert(RetrievedBuildCaptureFailure(build,false,true).find("Aquatic Heal")!=std::string::npos);
        build.aquatic_skills={0,{0,0,0},0,31};
        assert(RetrievedBuildCaptureFailure(build,true,true).empty());
        build.specializations[0].empty_traits=0;
        assert(!RetrievedBuildCaptureFailure(build,true,false).empty());
        assert(RetrievedBuildCaptureFailure(build,false,true).empty());
        CompanionProjection companions{};
        assert(!RetrievedCompanionsComplete(companions));
        companions.recorded=3;
        assert(!RetrievedCompanionsComplete(companions));
        companions.recorded=15;
        assert(RetrievedCompanionsComplete(companions));
        companions.unresolved=4;
        assert(!RetrievedCompanionsComplete(companions));
    }
    TestBar land{1,{2,3,4},5},water{6,{7,8,9},10};
    assert(SetSlot(land,2,4));
    assert(land.utilities[1]==4&&land.utilities[2]==3);
    assert(water.utilities[1]==8&&water.utilities[2]==9);
    assert(SetSlot(water,0,0)&&land.heal==1);
    assert(SetSlot(water,4,11)&&land.elite==5);
    assert(!SetSlot(water,4,11)&&!SetSlot(water,5,1));
    assert(SetSlot(land,1,0)&&land.utilities[2]==3);
    nlohmann::json u={2,3,4,99};
    assert(SetUtility(u,0,4));
    assert(u==nlohmann::json({4,3,2,99}));
    assert(!SetUtility(u,0,4));
    assert(SetUtility(u,1,0)&&u==nlohmann::json({4,0,2,99}));
    uint32_t pets[4]={1,2,3,4};
    assert(!SetPairChoice(pets[0],pets[1],2));
    assert(SetPairChoice(pets[0],pets[1],3));
    assert(pets[2]==3&&pets[3]==4);
    assert(SetPairChoice(pets[2],pets[3],0)&&pets[0]==3);
    uint32_t specs[3]={1,2,0};
    assert(!SpecializationChoiceAllowed(specs,0,3,true));
    assert(!SpecializationChoiceAllowed(specs,2,2,false));
    assert(SpecializationChoiceAllowed(specs,2,3,true));
    assert(SpecializationChoiceAllowed(specs,0,0,false));
    using J=nlohmann::json;
    {
        auto elite=[](uint32_t id){return id==90||id==91;};
        J raw={{"profession","Ranger"},{"weapons",J::array({7,8})},{"specializations",J::array({J{{"id",10},{"traits",J::array({-1,22,33,999})},{"extension",true}},J{{"id",11}},J{{"id",90}},J{{"id",99}}})}};
        const auto original=raw;
        assert(!SetJsonSpecialization(raw,0,10,elite)&&raw==original);
        assert(!SetJsonSpecialization(raw,0,11,elite)&&raw==original);
        assert(!SetJsonSpecialization(raw,1,91,elite)&&raw==original);
        assert(TraitSelectionMatches(-1,99,0)&&!TraitSelectionMatches(-1,99,1));
        assert(SetJsonTrait(raw,0,1,55)&&raw["specializations"][0]["traits"]==J::array({-1,55,33,999}));
        assert(SetJsonSpecialization(raw,0,12,elite));
        assert(raw["specializations"][0]["traits"]==J::array({0,0,0,999}));
        assert(raw["specializations"][0]["extension"]==true&&raw["specializations"][3]==original["specializations"][3]&&raw["weapons"]==original["weapons"]);
        assert(SetJsonSpecialization(raw,2,91,elite));
        J sparse=J::object();assert(SetJsonSpecialization(sparse,2,90,elite));
        assert(sparse["specializations"][2]["id"]==90);
        assert(SetJsonSpecialization(sparse,0,10,elite));
        assert(!SetJsonSpecialization(sparse,1,10,elite));
        assert(sparse["specializations"][2]["id"]==90);
    }
    {
        using namespace AlterEgo;
        std::optional<RevenantActivePaletteEvidence> evidence=RevenantActivePaletteEvidence{};
        (*evidence)[0]={123,0,7,2,42};
        (*evidence)[1]={124,0,7,2,42};
        (*evidence)[2]={125,88,7,2,42};
        (*evidence)[9]={126,0,3,4,42};
        TestBar draft{0,{0,88,0},0};
        const auto view=WithPaletteBar(DisplayBar(draft),evidence,false);
        assert(view[0].evidence==SlotEvidence::Unresolved&&view[2].id==88);
        assert(RecordedSkillIds(view)==std::vector<uint32_t>{88});
        const auto duplicate=DisplayBar(TestBar{88,{0,88,42},0},1u<<4);
        assert((RecordedSkillIds(duplicate)==std::vector<uint32_t>{42,88}));
        const auto waterView=WithPaletteBar(DisplayBar(TestBar{0,{12,0,12},0}),evidence,true);
        assert(RecordedSkillIds(waterView)==std::vector<uint32_t>{12});
        assert(RecordedSkillIds(DisplayBar(TestBar{},31)).empty());
        const J payload={{"rev_active_palettes",*evidence}};
        assert(ReadPaletteEvidence(payload)==evidence);
        assert(HasPaletteBarEvidence(evidence,false)&&HasPaletteBarEvidence(evidence,true));
        const auto sparse=JsonPaletteDisplayBar(J::object(),evidence,false);
        assert(sparse[0].evidence==SlotEvidence::Unresolved&&sparse[3].evidence==SlotEvidence::Unrecorded);
        const auto sparseWater=JsonPaletteDisplayBar(J::object(),evidence,true);
        assert(sparseWater[4].evidence==SlotEvidence::Unresolved&&sparseWater[0].evidence==SlotEvidence::Unrecorded);
        auto landOnly=evidence;
        for(size_t i=5;i<10;++i)(*landOnly)[i]={};
        assert(!HasPaletteBarEvidence(landOnly,true));
        assert(JsonPaletteDisplayBar(J::object(),landOnly,true)[0].evidence==SlotEvidence::Unrecorded);
        (*landOnly)[5]={0,0,3,4,42};
        assert(HasPaletteBarEvidence(landOnly,true));
        assert(JsonPaletteDisplayBar(J::object(),landOnly,true)[0].evidence==SlotEvidence::Empty);
        assert(JsonPaletteDisplayBar(J{{"heal",0}},evidence,false)[0].evidence==SlotEvidence::Unresolved);
        assert(JsonPaletteDisplayBar(J{{"heal",99}},evidence,false)[0].id==99);
        assert(SetSlotWithPaletteEvidence(draft,evidence,false,0,0));
        assert(!SetSlotWithPaletteEvidence(draft,evidence,false,0,0));
        assert(WithPaletteEvidence(SlotDisplay(0),evidence,false,0).evidence==SlotEvidence::Empty);
        assert(JsonPaletteDisplayBar(J::object(),evidence,false)[0].evidence==SlotEvidence::Unrecorded);
        assert(JsonPaletteDisplayBar(J{{"heal",0}},evidence,false)[0].evidence==SlotEvidence::Empty);
        assert(SetSlotWithPaletteEvidence(draft,evidence,false,1,88));
        assert(draft.utilities[0]==88&&draft.utilities[1]==0);
        assert((*evidence)[1][0]==0&&(*evidence)[2][0]==0&&(*evidence)[9][0]==126);
        assert(SetSlotWithPaletteEvidence(draft,evidence,false,1,0));
        DecodedBuildLink packet{};packet.profession=PROF_REVENANT;
        packet.legends[0]=7;packet.legends[1]=2;packet.specs[2].spec_id=42;
        auto reverse=[](uint32_t){return 0u;};
        assert(ProjectRevenantPalette(evidence,0,0,0,packet,reverse)==0);
        assert(ProjectRevenantPalette(evidence,0,0,1,packet,reverse)==0);
        J native=payload;
        native["extension"]="retained";
        auto explicitClear=native;
        assert(SetJsonSlotWithPaletteEvidence(explicitClear,false,3,0));
        assert(explicitClear.at("skills").at("utilities")==J::array({nullptr,nullptr,0}));
        assert(JsonDisplayBar(explicitClear.at("skills"))[3].evidence==SlotEvidence::Empty);
        assert(JsonDisplayBar(explicitClear.at("skills"))[1].evidence==SlotEvidence::Unrecorded);
        assert(!SetJsonSlotWithPaletteEvidence(explicitClear,false,3,0));
        assert(SetJsonSlotWithPaletteEvidence(native,false,0,0));
        assert(native["skills"]==J({{"heal",0},{"empty_slots",1}})&&native["extension"]=="retained");
        native["skills"]["utilities"]=J::array({0,88,0,999});
        native["skills"]["extra"]="retained";
        assert(SetJsonSlotWithPaletteEvidence(native,false,1,88));
        assert(native["skills"]["utilities"]==J::array({88,0,0,999}));
        assert(native["skills"]["extra"]=="retained");
        const auto updated=ReadPaletteEvidence(native);
        assert(updated&&(*updated)[0][0]==0&&(*updated)[1][0]==0&&(*updated)[2][0]==0&&(*updated)[9][0]==126);
        const auto stable=native;
        assert(!SetJsonSlotWithPaletteEvidence(native,false,1,88)&&native==stable);
        assert(SetJsonSlotWithPaletteEvidence(native,true,4,0)&&native["aquatic_skills"]==J({{"elite",0},{"empty_slots",16}}));
        auto invalid=payload;invalid["rev_active_palettes"][1][0]=65536;
        assert(!ReadPaletteEvidence(invalid));
    }
    {
        using V=ContextVerdict;
        assert(LegendSpecialization(1,EliteContext("Herald"))==V::Compatible);
        assert(LegendSpecialization(5,EliteContext("Herald"))==V::Incompatible);
        assert(LegendSpecialization(7,EliteContext("Vindicator"))==V::Compatible);
        assert(LegendSpecialization(8,EliteContext("Conduit"))==V::Compatible);
        assert(LegendSpecialization(8,EliteContext(std::string{}))==V::Incompatible);
        assert(LegendSpecialization(8,std::nullopt)==V::Unknown);
        assert(LegendSpecialization(99,EliteContext("Herald"))==V::Unknown);
        assert(!LegendChoiceAllowed(8,{EliteContext("Conduit"),std::nullopt}));
        const auto canonical=[](uint32_t code){return code>=13&&code<=19?code-12:code;};
        auto qualified=[&](J values){return QualifyLegends(JsonCompanionSlots(values,255),canonical);};
        assert(qualified(J::array({13,2})).required==EliteContext("Herald"));
        assert(qualified(J::array({2,3,5,4})).required==EliteContext("Renegade"));
        assert(qualified(J::array({2,3,7,4})).required==EliteContext("Vindicator"));
        assert(qualified(J::array({8,3,2,4})).required==EliteContext("Conduit"));
        assert(qualified(J::array({2,3})).required==EliteContext(""));
        assert(qualified(J::array({1,2,5,3})).conflict);
        assert(qualified(J::array({2,14})).conflict);
        assert(!qualified(J::array({99,2})).required);
        assert(!qualified(J::array({1,nullptr})).required);
        const auto pair=JsonCompanionSlots(J::array({1,2,3,4}),255);
        assert(!LegendSlotChoiceAllowed(pair,2,5,{},canonical));
        assert(!LegendSlotChoiceAllowed(pair,1,13,{},canonical));
        assert(LegendSlotChoiceAllowed(pair,0,5,{},canonical));
        assert(!LegendChoiceAllowed(8,{EliteContext("Conduit"),EliteContext("Vindicator")}));
        assert(LegendChoiceAllowed(2,{EliteContext("Conduit"),EliteContext("Vindicator")}));
        AlterEgo::RevenantActivePaletteEvidence active{};
        active[0]={4572,100,1,2,34};
        active[5]={4572,0,3,4,34};
        J recorded={{"rev_active_palettes",active},{"inactive_rev_skills",J::array({1,2,3,0,0,0})},
            {"rev_inactive_context",J::array({J::array({1,2,34}),J::array({3,4,34})})}};
        assert(RecordedPaletteContextIssues(recorded,J::array({1,2,3,4}),34).empty());
        const auto swapped=RecordedPaletteContextIssues(recorded,J::array({2,1,3,4}),34);
        assert(swapped.size()==2&&!swapped[0].aquatic&&!swapped[0].inactive&&swapped[1].inactive);
        assert(HasDifferentRecordedPaletteContext(recorded,J::array({2,1,3,4}),34));
        assert(!HasDifferentRecordedPaletteContext(recorded,J::array({1,nullptr,3,4}),34));
        assert(RecordedPaletteContextIssues(recorded,J::array({1,nullptr,3,4}),34).size()==2);
        assert(RecordedPaletteContextIssues(recorded,J::array({1,2,4,3}),34).size()==1);
        // Saved viewer/editor share a position-specific provenance projection.
        using State=SavedStanceBarState;
        auto saved=recorded;saved["legend_codes"]=J::array({1,2,3,4});
        saved["skills"]=J{{"heal",100},{"utilities",J::array({nullptr,0,103})},{"empty_slots",4}};
        auto projection=ProjectSavedStanceBar(saved,34,0,0);
        assert(projection.state==State::Current&&projection.nativeEvidence);
        assert(projection.slots[1].evidence==SlotEvidence::Unrecorded);
        assert(projection.slots[2].evidence==SlotEvidence::Empty);
        assert(ProjectSavedStanceBar(saved,0,0,0).state==State::Retained);
        assert(ProjectSavedStanceBar(saved,60,0,0).state==State::Retained);
        assert(ProjectSavedStanceBar(saved,34,0,1).state==State::InactiveEvidence);
        assert(ProjectSavedStanceBar(saved,34,1,0).slots[0].evidence==SlotEvidence::Unresolved);
        saved["legend_codes"]=J::array({1,2,4,3});
        assert(ProjectSavedStanceBar(saved,34,0,0).state==State::Current);
        assert(ProjectSavedStanceBar(saved,34,1,0).state==State::Retained);
        J sparse={{"legend_codes",J::array({2,3})},{"skills",J{{"heal",0}}}};
        assert(ProjectSavedStanceBar(sparse,34,0,0).state==State::Missing);
        sparse["skills"]["empty_slots"]=1;
        const auto terrestrial=JsonCompanionSlots(sparse.at("legend_codes"),255);
        assert(ProjectSavedStanceBar(sparse,34,0,0).state==State::Current);
        assert(!ProjectSavedStanceBar(sparse,34,0,0).nativeEvidence);
        assert(ProjectSavedStanceBar(sparse,34,1,0).state==State::Missing);
        assert(!SavedStanceEnvironmentVisible(sparse,terrestrial,1));
        sparse["aquatic_skills"]=J{{"heal",0},{"empty_slots",1}};
        assert(SavedStanceEnvironmentVisible(sparse,terrestrial,1));
        sparse.erase("aquatic_skills");sparse["rev_unresolved"]=2;
        assert(ProjectSavedStanceBar(sparse,34,1,0).state==State::Unresolved);
        assert(SavedStanceEnvironmentVisible(sparse,terrestrial,1));
        sparse.erase("rev_unresolved");sparse["rev_stance_archive"]=J::array({J{{"environment",1},{"context",J::array({3,4,34})},{"bar",J{{"heal",10}}}}});
        assert(SavedStanceEnvironmentVisible(sparse,terrestrial,1));
        sparse.erase("rev_stance_archive");sparse["inactive_rev_skills"]=J::array({0,0,0,1,2,3});
        assert(SavedStanceEnvironmentVisible(sparse,terrestrial,1));
        sparse.erase("inactive_rev_skills");
        assert(SavedStanceEnvironmentVisible(sparse,JsonCompanionSlots(J::array({2,3,0,0}),255),1));
        sparse["rev_active_palettes"]=J::array({1});
        assert(ProjectSavedStanceBar(sparse,34,1,0).state==State::Malformed);
        auto typed=J{{"legend_codes",J::array({2,3})},{"rev_second_skills",
            J{{"heal",10},{"utilities",J::array({11,12,13})},{"elite",14},{"context",J::array({2,3,34})}}}};
        assert(ProjectSavedStanceBar(typed,34,0,1).state==State::Current);
        assert(ProjectSavedStanceBar(typed,60,0,1).state==State::Retained);
        // Entity's other equipped stance is part of the context even when
        // Entity stays in the same physical slot. No assumption of alternate IDs.
        auto entity=recorded;
        auto entityActive=active;entityActive[0]={4572,100,8,2,34};
        entity["rev_active_palettes"]=entityActive;
        entity["rev_inactive_context"][0]=J::array({8,2,34});
        assert(RecordedPaletteContextIssues(entity,J::array({8,2,3,4}),34).empty());
        const auto partnerChanged=RecordedPaletteContextIssues(entity,J::array({8,4,3,4}),34);
        assert(partnerChanged.size()==2&&!partnerChanged[0].aquatic&&!partnerChanged[1].aquatic);
        assert(RecordedPaletteContextIssues(entity,J::array({8,2,3,6}),34).size()==1);
        assert(SkillSpecialization(5,5)==V::Compatible);
        assert(SkillSpecialization(5,0)==V::Incompatible);
        assert(SkillSpecialization(5,std::nullopt)==V::Unknown);
        J raw={{"profession","Revenant"},{"specializations",J::array({J{{"id",1}},J{{"id",2}},J{{"id",3}}})},
            {"legend_codes",J::array({13,8,7,2})},{"skills",J{{"heal",9}}},{"aquatic_skills",J{{"utilities",{10,11,12}}}}};
        assert(ThirdSpecialization(raw)==3);
        const auto ids=ContextSpecializations(raw);
        auto known=[](uint32_t id)->EliteContext{return id==3?EliteContext("Conduit"):EliteContext(std::string{});};
        assert(ResolveEliteContext(ids,known)==EliteContext("Conduit"));
        assert(!ResolveEliteContext(std::array<uint32_t,3>{3,2,1},known));
        assert(!ResolveEliteContext(std::array<uint32_t,3>{1,1,3},known));
        assert(!ResolveEliteContext(std::array<uint32_t,3>{0,2,3},known));
        assert(!ResolveEliteContext(ids,[](uint32_t id)->EliteContext{return id==1?std::nullopt:EliteContext(std::string{});}));
        auto facts=J::array({J{{"type","Recharge"},{"value",10}},J{{"type","Damage"},{"text","Damage"},{"hit_count",2},{"dmg_multiplier",99}},J{{"type","Buff"},{"status","Might"},{"duration",5}},J{{"type","Unknown"},{"value",9}},J{{"type","Number"},{"text","Targets"},{"value","bad"}}});
        assert(AlterEgo::TooltipCore::FactLines(facts)==std::vector<std::string>({"Recharge: 10 s","Hits: 2","Might (5 s)"}));
        J extra={{"cost",0u},{"initiative",2u},{"categories",J::array({"Stance"})}};
        assert(AlterEgo::TooltipCore::MetadataLines(extra,{"Revenant"})==std::vector<std::string>({"Energy cost: 0","Initiative cost: 2","Categories: Stance"}));
        assert(AlterEgo::TooltipCore::MetadataLines(extra,{"Warrior"})[0]=="Resource cost (API): 0");
        assert(AlterEgo::TooltipCore::MetadataLines(J::object()).empty());
        auto required=[](uint32_t id)->std::optional<uint32_t>{return id==9?std::optional<uint32_t>(4):std::nullopt;};
        auto water=[](uint32_t id)->std::optional<bool>{return id==10?std::optional<bool>(true):std::nullopt;};
        auto warnings=RevenantContextWarnings(raw,EliteContext("Conduit"),3,canonical,required,water);
        assert(warnings.size()==4);
        assert(warnings[0]=="Terrestrial legend 1: Legend requires Herald");
        assert(warnings[1]=="Aquatic legend 1: Legend requires Vindicator");
        assert(warnings[3]=="Aquatic Utility 1: skill is marked NoUnderwater");
        assert(RevenantContextWarnings(raw,std::nullopt,std::nullopt,canonical,required,water).size()==1);
        raw["profession"]="Ranger";assert(RevenantContextWarnings(raw,EliteContext("Conduit"),3,canonical,required,water).empty());
    }
    assert(AlterEgo::UI::CatalogRowPitch(14,30)==36);
    assert(AlterEgo::UI::CatalogRowPitch(20)==26);
    assert(AlterEgo::UI::CatalogGridColumns(127,40,4)==2);
    assert(AlterEgo::UI::CatalogGridColumns(128,40,4)==3);
    assert(AlterEgo::UI::CatalogWikiSearchUrl("Juvenile A & B/#")==
        "https://wiki.guildwars2.com/wiki/Special:Search?search=Juvenile%20A%20%26%20B%2F%23");
    assert(AlterEgo::UI::CatalogWikiSearchUrl("").empty());
    {
        const auto bar=DisplayBar(TestBar{0,{2,0,4},0},1u|16u);
        assert(bar[0].evidence==SlotEvidence::Empty&&bar[1].id==2);
        assert(bar[2].evidence==SlotEvidence::Unrecorded&&bar[4].evidence==SlotEvidence::Empty);
        // Optional read-only aquatic sections omit absent/empty selections
        // but must display positive and unresolved recorded selections.
        assert(HasSkillSelection(bar));
        std::array<DisplaySlot,5> absent{};
        assert(!HasSkillSelection(absent));
        absent[0]=SlotDisplay(0,true);
        assert(!HasSkillSelection(absent));
        absent[4]={0,SlotEvidence::Unresolved};
        assert(HasSkillSelection(absent));
        absent[4]=SlotDisplay(47);
        assert(HasSkillSelection(absent));
        const auto partial=JsonDisplayBar(J{{"heal",0},{"utilities",J::array({17,-1})}});
        assert(partial[0].evidence==SlotEvidence::Empty&&partial[1].id==17);
        assert(partial[2].evidence==SlotEvidence::Unrecorded&&partial[3].evidence==SlotEvidence::Unrecorded);
        assert(JsonDisplaySlot(J(256),255).evidence==SlotEvidence::Unrecorded);
        assert(JsonDisplayBar(J{{"heal",0}},true)[0].evidence==SlotEvidence::Unrecorded);
        assert(JsonDisplayBar(J{{"heal",0},{"empty_slots",1}},true)[0].evidence==SlotEvidence::Empty);
        assert(RecordedCompanionSlots(J::array({0,3,-1,256}),255)==3);
        assert(RecordedCompanionSlots(J::array({1,0}),255)==3);
        assert(RecordedCompanionSlots(J::object(),255)==0);
        const auto raw=J::array({0,3,256,4,999});
        auto slots=JsonCompanionSlots(raw,255);
        assert(slots.Known(0)&&slots.values[0]==0&&slots.Unresolved(2)&&!slots.Known(2));
        assert(std::string(CompanionMissingLabel(slots,2))=="Unresolved selection");
        assert(std::string(CompanionMissingLabel(JsonCompanionSlots(J::array({1}),255),3))=="Not recorded");
        assert(OverlayCompanionSlots(raw,slots.values,255)==raw);
        slots.Set(1,8);
        assert(OverlayCompanionSlots(raw,slots.values,255)==J::array({0,8,256,4,999}));
        auto partialPair=JsonCompanionSlots(J::array({1,2}),255);
        partialPair.Set(1,9);
        assert(OverlayCompanionSlots(J::array({1,2}),partialPair.values,255)==J::array({1,9}));
        auto clear=raw;SetCompanionPayloadSlot(clear,2,0);
        assert(clear==J::array({0,3,0,4,999}));
        auto sparse=J::array();SetCompanionPayloadSlot(sparse,3,7);
        assert(sparse==J::array({nullptr,nullptr,nullptr,7}));
        auto projected=JsonCompanionSlots(sparse,255);
        assert(!projected.Known(0)&&!projected.Unresolved(0)&&projected.Known(3));
        assert(!CompanionPairsRepresentable(projected));
        SetCompanionPayloadSlot(sparse,2,0);
        assert(CompanionPairsRepresentable(JsonCompanionSlots(sparse,255)));
        assert(OverlayCompanionSlots(J(),std::array<uint32_t,4>{0,4,0,7},255)==J::array({nullptr,4,nullptr,7}));
        auto legendCode=[](const std::string& name){return name=="Legend2"?2u:0u;};
        const std::array<uint32_t,4> petIds{0,7,0,0};
        const std::array<std::string,4> legendNames{"Legend2","","","LegendFuture"};
        const auto petCapture=CaptureCompanionPayload<J>(petIds,legendNames,false,legendCode);
        assert(petCapture==J::array({nullptr,7}));
        const auto legendCapture=CaptureCompanionPayload<J>(petIds,legendNames,true,legendCode,2);
        assert(legendCapture==J::array({2,0,nullptr,"LegendFuture"}));
        const auto legendProjection=JsonCompanionSlots(legendCapture,255);
        assert(legendProjection.Known(1)&&!legendProjection.Known(2)&&legendProjection.Unresolved(3));
        assert(!CompanionPairsRepresentable(legendProjection));
        assert(OverlayCompanionSlots(legendCapture,legendProjection.values,255)==legendCapture);
        assert(ReadRetrievedLegendSlot(J(nullptr),false).explicitlyEmpty);
        assert(!ReadRetrievedLegendSlot(J(nullptr),true).explicitlyEmpty);
        assert(!ReadRetrievedLegendSlot(J(""),true).explicitlyEmpty);
        assert(!ReadRetrievedLegendSlot(J(""),false).explicitlyEmpty);
        const auto marker=EncodeCachedLegendSlot("",true);
        assert(ReadRetrievedLegendSlot(J(marker),true).explicitlyEmpty);
        assert(!ReadRetrievedLegendSlot(J(marker),false).explicitlyEmpty);
        assert(ReadRetrievedLegendSlot(J("LegendFuture"),true).identifier=="LegendFuture");
        auto identity=[](uint32_t id){return id==19?13u:id;};
        assert(CompanionPairContext(JsonCompanionSlots(J::array({13,19}),255),0,identity)==PairContext::Incompatible);
        assert(CompanionPairContext(JsonCompanionSlots(J::array({13,14}),255),0,identity)==PairContext::Unknown);
        assert(CompanionPairContext(JsonCompanionSlots(J::array({13,256}),255),0,identity)==PairContext::Unknown);
        assert(IconColumns(214,40,4,5)==4&&IconColumns(216,40,4,5)==5);
        assert(IconColumns(0,40,4,5)==1&&IconColumns(800,40,4,5)==5);
    }

    assert(!NoUnderwaterFlag(J::object()).has_value());
    assert(!NoUnderwaterFlag(J{{"flags",J::array({"NoUnderwater",4})}}).has_value());
    assert(NoUnderwaterFlag(J{{"flags",J::array()}})==false);
    assert(NoUnderwaterFlag(J{{"flags",J::array({"NoUnderwater","GroundTargeted"})}})==true);
    assert(EnvironmentChoiceAllowed(false,true));
    assert(!EnvironmentChoiceAllowed(true,true));
    assert(EnvironmentChoiceAllowed(true,false)&&EnvironmentChoiceAllowed(true,std::nullopt));
    using namespace AlterEgo::ArtworkRequest;
    const auto skillKey=SkillKey(28085),legendKey=SkillKey(28085),petKey=PetKey(4);
    assert(skillKey==5028085&&legendKey==skillKey&&petKey==9400004);
    assert(!SkillKey(0)&&!SkillKey(UINT32_MAX)&&!PetKey(0)&&!PetKey(256));
    assert(SkinKey(28085)!=skillKey&&SkinKey(4)!=petKey&&!SkinKey(0)&&!SkinKey(UINT32_MAX));
    const auto oldKey=VersionKey(skillKey,std::string(64,'a')),newKey=VersionKey(skillKey,std::string(64,'b'));
    assert(oldKey!=newKey&&VersionOwner(oldKey)==skillKey&&VersionOwner(newKey)==skillKey);
    assert(VersionOwner("0_"+std::string(64,'a'))==0&&VersionOwner("4294967296_"+std::string(64,'a'))==0);
    assert(VersionKey(skillKey,"../bad").empty()&&!VersionOwner("42_../bad"));
    assert(OfflineKey(skillKey,oldKey)==oldKey&&OfflineKey(petKey,oldKey)==std::to_string(petKey));
    std::set<std::string> failed{oldKey},ready{oldKey};
    assert(!failed.count(newKey)&&!ready.count(newKey));
    assert(ready.count(oldKey)); // late old publication cannot satisfy new URL
    int exactTexture=2,exactRequests=0;
    auto exactLookup=[&](uint32_t id,const std::string& url)->int*{
        auto key=VersionKey(id,std::string(64,url=="old"?'a':'b'));
        return ready.count(key)?&exactTexture:nullptr;
    };
    auto exactRequest=[&](uint32_t id,const std::string& url,bool){
        assert(id==skillKey&&url=="new");++exactRequests;
    };
    assert(Resolve(skillKey,"old",false,exactLookup,exactRequest)==&exactTexture);
    assert(Resolve(skillKey,"new",false,exactLookup,exactRequest)==nullptr&&exactRequests==1);
    ready.insert(newKey);
    assert(Resolve(skillKey,"new",false,exactLookup,exactRequest)==&exactTexture&&exactRequests==1);
    int texture=1,lookups=0,requests=0;uint32_t requestedKey=0;bool requestedPriority=false;
    uint32_t cachedKey=skillKey;
    auto lookup=[&](uint32_t key,const std::string&)->int*{++lookups;return key==cachedKey?&texture:nullptr;};
    auto request=[&](uint32_t key,const std::string& url,bool priority){
        assert(url=="artwork");++requests;requestedKey=key;requestedPriority=priority;
    };
    assert(Resolve(skillKey,"",false,lookup,request)==&texture);
    assert(Resolve(legendKey,"artwork",true,lookup,request)==&texture&&requests==0);
    assert(Resolve(petKey,"",false,lookup,request)==nullptr&&requests==0);
    assert(Resolve(petKey,"artwork",true,lookup,request)==nullptr&&requests==1&&requestedKey==petKey&&requestedPriority);
    cachedKey=petKey;
    assert(Resolve(petKey,"",false,lookup,request)==&texture&&requests==1);
    assert(Resolve(skillKey,"artwork",false,lookup,request)==nullptr&&requests==2&&requestedKey==skillKey&&!requestedPriority);
    const int priorLookups=lookups;
    assert(Resolve(0,"artwork",true,lookup,request)==nullptr&&lookups==priorLookups&&requests==2);
    return 0;
}
