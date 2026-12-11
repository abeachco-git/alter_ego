#include "LibraryEditorPresentation.h"
#include "LibrarySkillIcon.h"
#include "WeaponSkillRuntime.h"
#include "WeaponSkillPresentation.h"
#include "GW2API.h"
#include "AddonShared.h"
#include "UIControls.h"
#include "imgui.h"
#include <algorithm>
#include <array>
#include <set>
#include <vector>

namespace AlterEgo::LibraryView {
namespace {
namespace WS=AlterEgo::WeaponSkills;
namespace WP=WS::Presentation;
const char* ReferenceEvidenceLabel(WS::Evidence e){
    switch(e){
    case WS::Evidence::Conditional:return "Conditional reference";
    case WS::Evidence::Ambiguous:return "Conflicting reference identities";
    case WS::Evidence::Missing:return "Incomplete reference evidence";
    case WS::Evidence::Inapplicable:return "No applicable skill";
    default:return "Resolved reference";
    }
}
std::string ReferenceCandidateLabel(const WS::Candidate& c){
    std::string label;
    const auto add=[&](const std::string& value){if(value.empty())return;if(!label.empty())label+=" / ";label+=value;};
    if(!c.attunement.empty())add(c.attunement+(c.secondaryAttunement.empty()?std::string{}:" + "+c.secondaryAttunement));
    if(!c.offhand.empty())add("Offhand: "+c.offhand);
    if(!c.elites.empty()){
        std::string names=c.excludesElites?"Except ":"";
        bool first=true;
        for(auto id:c.elites){
            if(!first)names+=" or ";
            first=false;
            const auto spec=GW2API::GetSpecInfo(id);
            names+=spec&&!spec->name.empty()?spec->name:id?"Specialization #"+std::to_string(id):"Core";
        }
        add(names);
    }
    if(c.hammerUnleashed)add(*c.hammerUnleashed?"Unleashed reference":"Non-unleashed reference");
    if(c.trait){
        const auto trait=GW2API::GetTraitInfo(*c.trait);
        const auto name=trait&&!trait->name.empty()?trait->name:"Trait #"+std::to_string(*c.trait);
        add(std::string(c.excludesTrait?"Without ":"With ")+name);
    }
    if(c.environment)add(*c.environment==WS::Environment::Aquatic?"Aquatic":"Terrestrial");
    return label;
}
bool ReferenceDisclosure(const char* id,const char* title){
    auto* storage=ImGui::GetStateStorage();
    const auto key=ImGui::GetID(id);
    bool expanded=storage->GetBool(key,false);
    if(UI::DisclosureHeading(id,expanded,title)){expanded=!expanded;storage->SetBool(key,expanded);}
    return expanded;
}
int ReferenceChoice(const char* id,const char* label,const char* const* items,int count){
    auto* storage=ImGui::GetStateStorage();
    const auto key=ImGui::GetID(id);
    int selected=storage->GetInt(key,0);
    if(selected<0||selected>=count)selected=0;
    ImGui::TextDisabled("%s",label);
    ImGui::SetNextItemWidth(std::max(1.f,std::min(170.f,ImGui::GetContentRegionAvail().x)));
    if(UI::Combo(id,&selected,items,count))storage->SetInt(key,selected);
    return selected;
}
void RenderRelatedReferences(const WS::Definition* definition){
    if(!definition)return;
    const std::array<std::pair<const char*,uint32_t>,3> links={{{"Flip skill",definition->flip},
        {"Next in chain",definition->next},{"Previous in chain",definition->previous}}};
    if(std::none_of(links.begin(),links.end(),[](const auto& e){return e.second!=0;}))return;
    ImGui::Separator();
    for(size_t i=0;i<links.size();++i){
        const auto& link=links[i];if(!link.second)continue;
        ImGui::PushID(static_cast<int>(i));
        if(ImGui::BeginMenu(link.first)){
            GW2API::FetchSkillDetailsAsync({link.second},true);
            const auto skill=GW2API::GetSkillInfo(link.second);
            RenderSkillIconCore(link.second,ICON_SIZE,false,false);
            ImGui::SameLine();ImGui::TextUnformatted(skill&&!skill->name.empty()?skill->name.c_str():"Skill reference");
            ReferenceEntityActions(skill?skill->name:std::string{},LINK_SKILL,link.second);
            ImGui::EndMenu();
        }
        ImGui::PopID();
    }
}
void DrawReferenceCycleMarker(ImVec2 pos,float size){
    auto* draw=ImGui::GetWindowDrawList();
    const float badge=std::min(15.f,size*.42f);
    const ImVec2 a(pos.x+size-badge,pos.y+size-badge),b(pos.x+size,pos.y+size);
    draw->AddRectFilled(a,b,IM_COL32(20,20,20,230));
    const ImVec2 center((a.x+b.x)*.5f,(a.y+b.y)*.5f);
    const float r=badge*.29f;
    const auto color=ImGui::GetColorU32(ImGuiCol_Text);
    // A compact clockwise arrow drawn with host ImGui primitives, no font glyph dependency.
    const ImVec2 points[]={{center.x+r,center.y},{center.x+r*.7f,center.y-r*.7f},
        {center.x,center.y-r},{center.x-r*.7f,center.y-r*.7f},{center.x-r,center.y},
        {center.x-r*.7f,center.y+r*.7f},{center.x,center.y+r},{center.x+r*.7f,center.y+r*.7f}};
    for(size_t i=1;i<sizeof(points)/sizeof(points[0]);++i)draw->AddLine(points[i-1],points[i],color,1.2f);
    draw->AddTriangleFilled(ImVec2(center.x+r,center.y+r*.15f),
        ImVec2(center.x+r*1.2f,center.y+r*1.05f),ImVec2(center.x+r*.2f,center.y+r*.75f),color);
}
void RenderReferenceBar(const WS::Bar& bar,std::vector<uint32_t>& demand){
    const auto columns=SkillEdit::IconColumns(ImGui::GetContentRegionAvail().x,
        ICON_SIZE,ImGui::GetStyle().ItemSpacing.x,5);
    for(size_t i=0;i<bar.size();++i){
        if(i%columns)ImGui::SameLine();
        ImGui::PushID(static_cast<int>(i));
        const auto& slot=bar[i];
        const auto unique=slot.UniqueId();
        const auto root=unique?unique:WP::ConditionalArtworkId(slot);
        const WS::Definition* rootDefinition=nullptr;
        for(const auto& c:slot.candidates)if(c.id==root&&c.reference){rootDefinition=&*c.reference;break;}
        WS::Definitions related;
        const auto lookup=[&](uint32_t id)->std::optional<WS::Definition>{
            if(id==root&&rootDefinition)return *rootDefinition;
            auto defs=WS::ReadCachedDefinitions({id});
            const auto it=defs.find(id);
            if(it==defs.end())return std::nullopt;
            related.emplace(id,it->second);return it->second;
        };
        const auto cycle=root?WP::BuildReferenceCycle(root,lookup):WP::ReferenceCycle{};
        const bool canCycle=cycle.ids.size()>1;
        if(canCycle)WP::MergeDemand(demand,cycle.ids);
        auto* storage=ImGui::GetStateStorage();
        const auto stageKey=ImGui::GetID("##reference_stage"),rootKey=ImGui::GetID("##reference_root");
        const auto frameKey=ImGui::GetID("##reference_frame");
        const int frame=ImGui::GetFrameCount();
        int stage=storage->GetInt(stageKey,0);
        if(static_cast<uint32_t>(storage->GetInt(rootKey,0))!=root||
            storage->GetInt(frameKey,-2)<frame-1||stage<0||static_cast<size_t>(stage)>=cycle.ids.size())stage=0;
        storage->SetInt(rootKey,static_cast<int>(root));storage->SetInt(frameKey,frame);
        storage->SetInt(stageKey,stage);
        const auto icon=canCycle?cycle.ids[static_cast<size_t>(stage)]:root;
        const WS::Definition* definition=rootDefinition;
        if(icon!=root){const auto it=related.find(icon);definition=it==related.end()?nullptr:&it->second;}
        auto idLabel="Weapon skill "+std::to_string(i+1)+(icon&&!unique?" (conditional reference)":"");
        if(canCycle)idLabel+=" - Preview "+std::to_string(stage+1)+" / "+std::to_string(cycle.ids.size())+
            (cycle.pending?"+":"")+" (click to cycle)";
        const bool inspect=!unique&&!slot.candidates.empty();
        bool inspectRequested=false;
        const auto pos=ImGui::GetCursorScreenPos();
        const bool clicked=RenderSkillIconCore(icon,ICON_SIZE,false,true,{},icon?idLabel.c_str():nullptr,
            false,false,inspect||canCycle,[&]{
                if(inspect&&canCycle&&ImGui::MenuItem("Inspect reference candidates"))inspectRequested=true;
                RenderRelatedReferences(definition);
            });
        if(canCycle){
            DrawReferenceCycleMarker(pos,ICON_SIZE);
            if(clicked)storage->SetInt(stageKey,static_cast<int>(cycle.Next(static_cast<size_t>(stage))));
        }
        if(!unique){
            const char* marker=slot.evidence==WS::Evidence::Inapplicable?"-":
                slot.evidence==WS::Evidence::Ambiguous?"!":slot.evidence==WS::Evidence::Missing?"...":"?";
            UI::DrawTileBadge(ImGui::GetWindowDrawList(),pos,ImVec2(pos.x+ICON_SIZE,pos.y+ICON_SIZE),marker,
                icon?UI::TileBadgeCorner::TopRight:UI::TileBadgeCorner::Center,
                ImGui::GetColorU32(icon?ImGuiCol_Text:ImGuiCol_TextDisabled),icon?IM_COL32(20,20,20,230):0);
            if(!icon&&ImGui::IsItemHovered())UI::DetailTooltip(ReferenceEvidenceLabel(slot.evidence),
                inspect?"Inspect reference candidates":nullptr);
            if((clicked&&!canCycle)||inspectRequested)UI::OpenContainedPopup("##reference_candidates",ImRect(pos,ImVec2(pos.x+ICON_SIZE,pos.y+ICON_SIZE)));
            if(UI::BeginContainedPopup("##reference_candidates")){
                ImGui::TextDisabled("%s",ReferenceEvidenceLabel(slot.evidence));
                const auto ids=WP::CandidateIds(slot);
                for(auto candidateId:ids){
                    ImGui::PushID(static_cast<int>(candidateId));
                    const auto info=GW2API::GetSkillInfo(candidateId);
                    const WS::Definition* candidateDefinition=nullptr;
                    std::set<std::string> qualifications;
                    for(const auto& candidate:slot.candidates)if(candidate.id==candidateId){
                        if(candidate.reference)candidateDefinition=&*candidate.reference;
                        const auto q=ReferenceCandidateLabel(candidate);if(!q.empty())qualifications.insert(q);
                    }
                    RenderSkillIconCore(candidateId,ICON_SIZE,false,true,{},nullptr,false,false,false,
                        [&]{RenderRelatedReferences(candidateDefinition);});
                    ImGui::SameLine();ImGui::BeginGroup();
                    const auto name=info&&!info->name.empty()?info->name:"Skill #"+std::to_string(candidateId);
                    ImGui::TextWrapped("%s",name.c_str());
                    ImGui::PushStyleColor(ImGuiCol_Text,ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                    for(const auto& q:qualifications)ImGui::TextWrapped("%s",q.c_str());
                    ImGui::PopStyleColor();
                    ImGui::EndGroup();ImGui::PopID();
                }
                UI::EndSelectionPopup();
            }
        }
        ImGui::PopID();
    }
}
const char* ConditionalReferenceLabel(WS::ConditionalKind kind){
    switch(kind){
    case WS::ConditionalKind::StealthAttack:return "Stealth attack reference";
    case WS::ConditionalKind::MirageAmbush:return "Mirage ambush reference";
    case WS::ConditionalKind::UnleashedAmbush:return "Unleashed ambush reference";
    case WS::ConditionalKind::Shroud:return "Shroud reference";
    }
    return "Conditional reference";
}
}
void RenderWeaponSkillSection(const std::string& profession,const std::array<std::string,6>& types,
        const SpecLine* lines,const SkillBar* land,const SkillBar* water){
    if(profession.empty()||!WP::HasWeapon(types))return;
    const char* disclosureId="Weapon Skills##reference";
    if(!ReferenceDisclosure(disclosureId,"Weapon Skills"))return;
    ImGui::PushID(disclosureId);ImGui::Indent();
    const auto elite=lines?GW2API::QualifiedEliteId(profession,
        {lines[0].spec_id,lines[1].spec_id,lines[2].spec_id}):std::nullopt;
    if(lines&&!elite)GW2API::FetchSpecDetailsAsync({lines[0].spec_id,lines[1].spec_id,lines[2].spec_id});
    const auto traits=WP::SelectedTraits(lines,[&](uint32_t id)->std::optional<std::vector<uint32_t>>{
        const auto spec=GW2API::GetSpecInfo(id);
        if(!spec||spec->verified_at<=0||spec->profession!=profession)return std::nullopt;
        return spec->major_traits;
    });
    const auto weapons=GW2API::GetProfessionWeapons(profession);
    if(!weapons)GW2API::FetchProfessionPaletteAsync(profession);
    const WS::Weapons empty;
    const auto& source=weapons?*weapons:empty;
    ImGui::PushID(profession.c_str());
    const auto eliteKey=elite?std::to_string(*elite):"unknown";ImGui::PushID(eliteKey.c_str());
    const auto configuration=WP::ConfigurationScope(types);ImGui::PushID(configuration.c_str());
    int primary=0,secondary=0;
    if(!elite)ImGui::TextDisabled("Specialization unverified");
    if(profession=="Elementalist"){
        primary=ReferenceChoice("##primary_attunement",elite==WP::WeaverElite?"Primary attunement reference":"Attunement reference",WP::Attunements,4);
        secondary=elite==WP::WeaverElite?ReferenceChoice("##secondary_attunement","Secondary attunement reference",WP::Attunements,4):primary;
    }
    constexpr const char* setNames[]={"Set I","Set II","Aquatic A","Aquatic B"};
    std::vector<uint32_t> demand;
    const auto supplementary=[&](const WS::Context& context,bool weaponScoped,const SkillBar* parentBar){
        const auto conditionalIds=WS::ConditionalReferenceIds(context);
        WS::ConditionalState state;state.selectedTraits=traits;
        const auto conditional=WS::ResolveConditional(context,state,WS::ReadCachedDefinitions(conditionalIds));
        const bool hasConditional=std::any_of(conditional.begin(),conditional.end(),[&](const auto& bar){
            return WP::WeaponScoped(bar.kind)==weaponScoped;
        });
        const auto parents=WP::ExplicitParents(parentBar);
        const auto parentDefs=WS::ReadCachedDefinitions(parents);
        WP::MergeDemand(demand,parents);
        std::vector<uint32_t> bundleParents;
        for(auto parent:parents)if(!WS::BundleReferenceIds(parent,parentDefs).empty())bundleParents.push_back(parent);
        const char* heading=weaponScoped?"Conditional skills":
            context.environment==WS::Environment::Aquatic?"Aquatic conditional skills":"Terrestrial conditional skills";
        if(!(hasConditional||!bundleParents.empty())||!ReferenceDisclosure("##supplementary",heading))return;
        ImGui::Indent();
        if(hasConditional){
            WP::MergeDemand(demand,conditionalIds);
            for(const auto& bar:conditional){
                if(WP::WeaponScoped(bar.kind)!=weaponScoped)continue;
                ImGui::PushID(static_cast<int>(bar.kind));
                ImGui::TextDisabled("%s",ConditionalReferenceLabel(bar.kind));
                RenderReferenceBar(bar.slots,demand);ImGui::PopID();
            }
        }
        for(auto parent:bundleParents){
            ImGui::PushID(static_cast<int>(parent));
            const auto children=WS::BundleReferenceIds(parent,parentDefs);
            WP::MergeDemand(demand,children);
            auto defs=WS::ReadCachedDefinitions(children);
            defs.insert(parentDefs.begin(),parentDefs.end());
            const auto& parentDef=parentDefs.at(parent);
            const auto name=(parentDef.name.empty()?"Skill #"+std::to_string(parent):parentDef.name)+" reference";
            ImGui::TextDisabled("%s",name.c_str());
            RenderReferenceBar(WS::ResolveBundle(context,parent,std::nullopt,defs),demand);
            ImGui::PopID();
        }
        ImGui::Unindent();
    };
    for(size_t env=0;env<2;++env){
        std::optional<WS::Context> environment;
        for(size_t set=env*2;set<env*2+2;++set){
            auto context=WP::EquipmentContext(profession,types,set,elite);
            if(context.mainhand.empty()&&context.offhand.empty())continue;
            ImGui::PushID(static_cast<int>(set));
            std::string label;
            if(!context.mainhand.empty())label=WeaponDisplayName(context.mainhand);
            if(!context.offhand.empty()){if(!label.empty())label+=" / ";label+=WeaponDisplayName(context.offhand);}
            ImGui::TextColored(UI::SectionGold,"%s - %s",setNames[set],label.c_str());
            WP::SelectAttunements(context,primary,secondary);
            if(profession=="Ranger"&&context.mainhand=="Hammer"){
                const char* choices[]={"Alternatives",elite==WP::UntamedElite?"Untamed / non-unleashed":elite?"Ordinary":"Non-unleashed","Unleashed"};
                if(ReferenceDisclosure("##hammer_variants","Hammer reference")){
                    ImGui::Indent();
                    for(int slot=1;slot<5;++slot){
                        ImGui::PushID(slot);
                        const auto title="Skill "+std::to_string(slot+1);
                        (void)ReferenceChoice("##hammer_slot",title.c_str(),choices,3);
                        ImGui::PopID();
                    }
                    ImGui::Unindent();
                }
                for(int slot=1;slot<5;++slot){
                    ImGui::PushID(slot);
                    WP::SelectHammer(context,slot,ImGui::GetStateStorage()->GetInt(ImGui::GetID("##hammer_slot"),0));
                    ImGui::PopID();
                }
            }
            auto ids=WS::ReferenceIds(source,context);
            WP::MergeDemand(demand,ids);
            RenderReferenceBar(WS::Resolve(source,context,WS::ReadCachedDefinitions(ids)),demand);
            environment=WP::EnvironmentReferenceContext(context);
            supplementary(context,true,nullptr);
            ImGui::PopID();
        }
        if(environment){
            ImGui::PushID(env?"aquatic_reference":"terrestrial_reference");
            supplementary(*environment,false,env?water:land);
            ImGui::PopID();
        }
    }
    WP::Deduplicate(demand);
    if(!demand.empty())GW2API::FetchSkillDetailsAsync(demand,true);
    ImGui::PopID();
    ImGui::PopID();ImGui::PopID();ImGui::Unindent();ImGui::PopID();
}

}
