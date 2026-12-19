#include "UIControls.h"
#include <windows.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include <nlohmann/json.hpp>
#include "LibraryEditorPresentation.h"
#include "LibrarySkillIcon.h"
#include "GW2API.h"
#include "PublicCatalog.h"
#include "ArtworkRequest.h"
#include "IconManager.h"
#include "SearchCore.h"
#include "CatalogPresentation.h"
#include "AddonShared.h"
#include "TooltipCore.h"
#include "NativeLibraryEditing.h"
#include "ComposableLoadouts.h"
#include "SkillEditCore.h"

namespace AlterEgo::LibraryView {
// Strip GW2 markup tags from description text
// Converts <br> to newline, removes <c=@...> and </c> tags
static std::string StripGW2Markup(const std::string& text) {
    return AlterEgo::TooltipCore::StripGW2Markup(text);
}

// One positive-evidence projection for Characters, Compare, capture and
// native link admission. Cache retains exact positive IDs and legend strings;
// neither zero nor null/omission is treated as a verified API empty.
nlohmann::json LiveCompanionPayload(const AlterEgo::BuildTemplate& bt,bool legend){
    const auto catalog=AlterEgo::PublicCatalog::Get();
    return bt.CompanionPayload(legend,[&](const std::string& name){
        return AlterEgo::PublicCatalog::LegendCode(catalog->legends,name);
    });
}

// Public legend definitions replace the old name-keyword mapping. Known
// protocol labels are retained only for offline display/selection.
struct LegendOption { uint8_t code; std::string name; uint32_t swap=0; std::string icon; };
static std::vector<LegendOption> LegendOptions() {
    const auto catalog=AlterEgo::PublicCatalog::Get();
    std::vector<LegendOption> out;
    for(const auto& l:catalog->legends)out.push_back({l.code,l.name,l.swap,l.icon});
    if(out.empty())out={{1,"Dragon (Herald)",0,{}},{2,"Assassin (Shiro)",0,{}},{3,"Dwarf (Jalis)",0,{}},
        {4,"Demon (Mallyx)",0,{}},{5,"Renegade (Kalla)",0,{}},{6,"Centaur (Ventari)",0,{}},
        {7,"Alliance (Vindicator)",0,{}},{8,"Entity (Conduit)",0,{}}};
    return out;
}
static LegendOption LegendOptionForCode(uint8_t code) {
    const auto catalog=AlterEgo::PublicCatalog::Get();
    if(const auto* l=AlterEgo::PublicCatalog::FindLegend(catalog->legends,code))
        return {l->code,l->name,l->swap,l->icon};
    code=AlterEgo::PublicCatalog::CanonicalLegendCode(code);
    for (const auto& l : LegendOptions()) if (l.code == code) return l;
    return {code,code?"Stance metadata unavailable":"Choose stance",0,{}};
}

// Cache-only presentation resolution shared by slots and Compare. Requests
// remain at the existing visible picker/slot demand boundary.
ProfessionChoiceDisplay ResolveProfessionChoice(bool legend, uint32_t current) {
    ProfessionChoiceDisplay result;
    if(legend){
        const auto option=current<=255?LegendOptionForCode(static_cast<uint8_t>(current)):
            LegendOption{0,"Stance metadata unavailable",0,{}};
        result.name=option.name;result.swap=option.swap;result.icon=option.icon;
        const auto catalog=AlterEgo::PublicCatalog::Get();
        if(const auto* def=AlterEgo::PublicCatalog::FindLegend(catalog->legends,current)){
            result.nameKnown=!def->name.empty();
            result.skills=AlterEgo::PublicCatalog::CompanionSkills(*def);
            result.skillsKnown=def->heal.has_value()&&def->elite.has_value()&&def->utilities.has_value();
        }
        if(const auto skill=result.swap?AlterEgo::GW2API::GetSkillInfo(result.swap):nullptr){
            if(!skill->icon_url.empty())result.icon=skill->icon_url;
            result.description=StripGW2Markup(skill->description);
        }
        result.key=AlterEgo::ArtworkRequest::SkillKey(result.swap);
    }else{
        const auto catalog=AlterEgo::PublicCatalog::Get();
        result.name=current?"Pet metadata unavailable":"Choose pet";
        if(const auto* pet=AlterEgo::PublicCatalog::FindPet(catalog->pets,current)){
            result.name=pet->name;result.icon=pet->icon;result.nameKnown=!pet->name.empty();
            if(pet->description)result.description=StripGW2Markup(*pet->description);
            result.skills=AlterEgo::PublicCatalog::CompanionSkills(*pet);
            result.skillsKnown=pet->skills.has_value();
        }
        result.key=AlterEgo::ArtworkRequest::PetKey(current);
    }
    return result;
}
void ProfessionChoiceActions(bool legend, const ProfessionChoiceDisplay& value){
    using namespace AlterEgo;
    if(value.nameKnown)CopyNameMenuItem(value.name);
    if(legend&&value.swap)CopyEntityChatLink(LINK_SKILL,value.swap,"Copy Invocation Skill Chat Link");
    // The fixed Wiki search endpoint avoids inventing an article title for
    // a verified catalog name (particularly alternate legend names).
    if(value.nameKnown)ReferenceWikiSearchAction(value.name);
}
// Common companion tooltip across icon-and-name, picker, collection and Compare.
// Skill names/roles are cached reference evidence, never actual equipped order.
void RenderCompanionTooltip(const ProfessionChoiceDisplay& choice, const std::string& note){
    using namespace AlterEgo;
    if(choice.name.empty())return;
    ImGui::BeginTooltip();
    UI::TooltipLine(choice.name.c_str(),UI::TooltipTitle);
    if(!choice.description.empty())UI::TooltipLine(choice.description.c_str());
    if(!note.empty())UI::TooltipLine(note.c_str());
    if(!choice.skills.empty()){
        ImGui::Separator();ImGui::TextDisabled("%s",choice.skillsKnown?"Catalog skill references":"Catalog skill references (partial)");
        size_t shown=0,unresolved=0;
        for(const auto& ref:choice.skills){
            const auto skill=GW2API::GetSkillInfo(ref.id);
            if(!skill||skill->name.empty()){++unresolved;continue;}
            if(shown++>=8)continue;
            const auto line=std::string(PublicCatalog::RoleLabel(ref.role))+": "+skill->name;
            UI::TooltipLine(line.c_str());
        }
        if(shown>8)ImGui::TextDisabled("Additional references in details");
        if(unresolved)ImGui::TextDisabled("%zu skill reference(s) not retrieved",unresolved);
    }else if(choice.nameKnown&&!choice.skillsKnown)ImGui::TextDisabled("Associated skills not retrieved");
    ImGui::EndTooltip();
}

// Both native editors use this field-scoped selector. The catalog does not
// record environment eligibility, so never invent an aquatic restriction.
// Selected slots share geometry and exact entity actions in read and edit modes.
static bool RenderProfessionPairChoice(bool legend,uint32_t current,uint32_t other,uint32_t& next,
                                       bool editable,bool known,bool unresolved,
                                       const std::vector<AlterEgo::SkillEdit::EliteContext>& contexts,
                                       const AlterEgo::SkillEdit::CompanionProjection& slots,size_t index) {
    using AlterEgo::SkillEdit::PairChoiceAllowed;
    const auto catalog=AlterEgo::PublicCatalog::Get();
    const auto& pets=catalog->pets;
    auto display=ResolveProfessionChoice(legend,current);
    if(!current)display.name=unresolved?"Unresolved selection":known?"Empty":"Not recorded";
    auto* texture=AlterEgo::IconManager::GetOrRequestIcon(display.key,display.icon);
    // A single hit target spans icon and wrapped label. Center the label
    // against the icon, retaining the existing icon geometry.
    const ImVec2 pos=ImGui::GetCursorScreenPos(), size(ICON_SIZE,ICON_SIZE);
    const float gap=ImGui::GetStyle().ItemInnerSpacing.x;
    const float wrap=std::max(1.0f,ImGui::GetContentRegionAvail().x-size.x-gap);
    const auto labelSize=ImGui::CalcTextSize(display.name.c_str(),nullptr,false,wrap);
    const float rowHeight=std::max(size.y,labelSize.y);
    const bool clicked=ImGui::InvisibleButton("##profession_slot",ImVec2(size.x+gap+std::min(wrap,labelSize.x),rowHeight));
    auto* draw=ImGui::GetWindowDrawList();
    const ImVec2 iconPos(pos.x,pos.y+(rowHeight-size.y)*.5f);
    const ImVec2 end(iconPos.x+size.x,iconPos.y+size.y);
    if(texture&&texture->Resource)draw->AddImage(texture->Resource,iconPos,end);
    else draw->AddRectFilled(iconPos,end,IM_COL32(40,40,60,200));
    if(editable)draw->AddRect(iconPos,end,IM_COL32(90,80,50,200));
    draw->AddText(ImGui::GetFont(),ImGui::GetFontSize(),
        ImVec2(end.x+gap,pos.y+(rowHeight-labelSize.y)*.5f),
        ImGui::GetColorU32(current||editable?ImGuiCol_Text:ImGuiCol_TextDisabled),
        display.name.c_str(),nullptr,wrap);
    if(ImGui::IsItemHovered()){
        RenderCompanionTooltip(display,editable&&display.description.empty()?"Click to choose; right-click for actions.":"");
    }
    if(clicked&&editable)AlterEgo::UI::OpenContainedPopup("##pair_choice");
    bool changed=false;
    AlterEgo::UI::EntityContext("##pair_context",[&]{
        if(current)ProfessionChoiceActions(legend,display);
        if(editable&&AlterEgo::UI::MenuAction("Clear",AlterEgo::UI::MenuIcon::Delete,current!=0||unresolved)){
            next=0;changed=true;
        }
    });
    if(!editable)return false;
    if(ImGui::IsPopupOpen("##pair_choice")){
        namespace UI=AlterEgo::UI;
        float content=UI::PickerSearchWidth(legend?"Search stances...":"Search pets...");
        if(legend)for(const auto& l:LegendOptions())content=std::max(content,UI::CatalogRowIntrinsicWidth(l.name,30.f));
        else for(const auto& p:pets)content=std::max(content,UI::CatalogRowIntrinsicWidth(p.name,30.f));
        UI::SetPickerContentWidth(content,legend?LegendOptions().size()>UI::DefaultPickerRows:pets.size()>UI::DefaultPickerRows);
    }
    if(!AlterEgo::UI::BeginContainedPopup("##pair_choice"))return changed;
    AlterEgo::UI::WrappedColoredText(ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),"Environment eligibility not verified by catalog.");
    if(AlterEgo::UI::SelectableOption("(None)",current==0)){next=0;changed=true;ImGui::CloseCurrentPopup();}
    static std::string query;
    if(ImGui::IsWindowAppearing())query.clear();
    AlterEgo::UI::SearchField("companion_picker_search",legend?"Search stances...":"Search pets...",query);
    const auto words=AlterEgo::Search::Words(query);
    struct Option {uint32_t id;std::string label;uint32_t artwork;std::string url;bool disabled,selected;std::string reason;};
    std::vector<Option> options;
    auto add=[&](uint32_t id,const std::string& label,uint32_t artwork,const std::string& url,bool disabled,bool selected,const std::string& reason={}){
        if(AlterEgo::Search::Matches(label,words))options.push_back({id,label,artwork,url,disabled,selected,reason});
    };
    if(legend){
        AlterEgo::GW2API::FetchLegendsAsync();
        auto canonical=[](uint32_t value){return value<=255?static_cast<uint32_t>(
            AlterEgo::PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(value))):value;};
        for(const auto& l:LegendOptions()){
            const bool selected=canonical(current)==l.code;
            const bool duplicate=!PairChoiceAllowed(canonical(other),l.code);
            const bool incompatible=!AlterEgo::SkillEdit::LegendSlotChoiceAllowed(slots,index,l.code,contexts,canonical);
            const auto* required=AlterEgo::SkillEdit::LegendRequiredElite(l.code);
            const std::string reason=duplicate?"Already selected in the other slot.":
                incompatible&&required?std::string("Requires ")+required+" in every affected Loadout.":"";
            add(l.code,l.name,AlterEgo::ArtworkRequest::SkillKey(l.swap),l.icon,
                duplicate||(!selected&&incompatible),selected,reason);
        }
    }else if(pets.empty()){
        RenderSpinner("Loading pets...");AlterEgo::GW2API::FetchPetsAsync();
    }else for(const auto& p:pets)add(p.id,p.name,AlterEgo::ArtworkRequest::PetKey(p.id),p.icon,
        !PairChoiceAllowed(other,p.id),current==p.id);
    if(!options.empty()){
        namespace UI=AlterEgo::UI;
        const float iconSize=30.f,pitch=UI::CatalogRowHeight(iconSize);
        const float height=UI::PickerResultsHeight(options.size(),pitch,UI::ActionButtonHeight());
        if(AlterEgo::UI::BeginChild("##companion_options",ImVec2(0.f,height),true)){
            UI::CatalogLines(static_cast<int>(options.size()),pitch,0.f,[&](int index){
                const auto& option=options[index];
                ImGui::PushID(static_cast<int>(option.id));
                const auto hit=UI::CatalogRow(index,option.selected,option.artwork,option.url,option.label,"",
                    {},option.disabled,-1,[&]{
                        const auto value=ResolveProfessionChoice(legend,option.id);
                        RenderCompanionTooltip(value,!option.reason.empty()?option.reason:
                            option.disabled?"Already selected in the other slot.":"");
                    },iconSize,true);
                UI::EntityContext("##pair_option_actions",[&]{ProfessionChoiceActions(legend,ResolveProfessionChoice(legend,option.id));});
                if(hit.clicked&&!option.disabled){if(!option.selected){next=option.id;changed=true;}ImGui::CloseCurrentPopup();}
                ImGui::PopID();
            });
        }
        ImGui::EndChild();
    }else if(!query.empty())ImGui::TextDisabled("No matching companions.");
    AlterEgo::UI::EndSelectionPopup();
    return changed;
}

// The catalog defines associated skills, not the equipped bar or active
// stance. No synthesis of character-specific utility order or missing variants.
// The same read-only skill renderer retains tooltips and native links.
void RenderCompanionAssociatedSkills(const ProfessionChoiceDisplay& choice, float size){
    if(choice.skills.empty()){
        ImGui::TextDisabled("%s",choice.skillsKnown?"No associated skills reported":"Associated skills not retrieved");
        return;
    }
    ImGui::TextDisabled("%s",choice.skillsKnown?"Catalog skills (reference)":"Catalog skills (partial)");
    ImGui::PushID("associated_skills");
    const int columns=AlterEgo::SkillEdit::IconColumns(ImGui::GetContentRegionAvail().x,size,ImGui::GetStyle().ItemSpacing.x,static_cast<int>(choice.skills.size()));
    for(size_t i=0;i<choice.skills.size();++i){
        if(i%static_cast<size_t>(columns))ImGui::SameLine();
        ImGui::PushID(static_cast<int>(i));
        const auto& ref=choice.skills[i];
        RenderSkillIconCore(ref.id,size,false,true,{},AlterEgo::PublicCatalog::RoleLabel(ref.role));
        ImGui::PopID();
    }
    ImGui::PopID();
}
// Four positional values: terrestrial 1/2, aquatic 1/2. Each caller owns
// its source projection and commit boundary; rendering does not save data.
uint32_t CanonicalCompanionIdentity(bool legend, uint32_t id){
    return legend&&id<=255?static_cast<uint32_t>(AlterEgo::PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(id))):id;
}
bool CompanionPairConflict(bool legend, const AlterEgo::SkillEdit::CompanionProjection& slots, int env){
    return AlterEgo::SkillEdit::CompanionPairContext(slots,env,[&](uint32_t id){return CanonicalCompanionIdentity(legend,id);})==
        AlterEgo::SkillEdit::PairContext::Incompatible;
}
AlterEgo::SkillEdit::CompanionProjection LiveCompanionSlots(const AlterEgo::BuildTemplate& bt, bool legend){
    return AlterEgo::SkillEdit::JsonCompanionSlots(LiveCompanionPayload(bt,legend),legend?255u:UINT32_MAX);
}
// The optional recorded-configuration renderer belongs inside the same
// position and environment ID scope as its stance, never in a detached bar.
uint8_t RenderProfessionPairSection(bool legend,AlterEgo::SkillEdit::CompanionProjection& slots,
                                        bool editable,const std::vector<AlterEgo::SkillEdit::EliteContext>& contexts,
                                        const StancePositionRenderer& configuration,bool authoritativeLive,bool showAquatic) {
    auto& values=slots.values;
    ImGui::PushID(legend?"legend_pairs":"pet_pairs");
    if(legend)AlterEgo::GW2API::FetchLegendsAsync();
    else AlterEgo::GW2API::FetchPetsAsync();
    // Demand only the selected companions' skills; the canonical skill owner
    // handles cache hits, deduplication, existing claims and retry policy.
    std::vector<uint32_t> missing;
    for(auto id:values)if(id){
        const auto choice=ResolveProfessionChoice(legend,id);
        for(const auto& skill:choice.skills)if(skill.id)missing.push_back(skill.id);
    }
    if(!missing.empty()){
        std::sort(missing.begin(),missing.end());missing.erase(std::unique(missing.begin(),missing.end()),missing.end());
        AlterEgo::GW2API::FetchSkillDetailsAsync(missing);
    }
    uint8_t changed=0;
    for(int env=0;env<2;++env){
        if(env&&!showAquatic&&!editable&&!authoritativeLive)continue;
        ImGui::TextDisabled("%s",env?"Aquatic":"Terrestrial");
        if(!authoritativeLive&&CompanionPairConflict(legend,slots,env))
            ImGui::TextColored(AlterEgo::UI::WarningText,"Duplicate companion choices");
        for(int i=0;i<2;++i){
            const int slot=env*2+i,other=env*2+1-i;
            ImGui::PushID(slot);
            auto next=values[slot];
            const auto otherId=CanonicalCompanionIdentity(legend,values[other]);
            if(RenderProfessionPairChoice(legend,values[slot],values[other],next,editable,slots.Known(slot),slots.Unresolved(slot),contexts,slots,static_cast<size_t>(slot))&&
                AlterEgo::SkillEdit::PairChoiceAllowed(otherId,CanonicalCompanionIdentity(legend,next))&&
                (!legend||AlterEgo::SkillEdit::LegendSlotChoiceAllowed(slots,slot,next,contexts,
                    [](uint32_t id){return CanonicalCompanionIdentity(true,id);}))&&
                (values[slot]!=next||!slots.Known(slot)||slots.Unresolved(slot))){
                slots.Set(slot,next);changed|=static_cast<uint8_t>(1u<<slot);
            }
            if(values[slot]||(legend&&configuration)){
                ImGui::Indent(8.0f);
                if(values[slot])RenderCompanionAssociatedSkills(ResolveProfessionChoice(legend,values[slot]),30.0f);
                if(legend&&configuration)configuration(static_cast<size_t>(env),static_cast<size_t>(i));
                ImGui::Unindent(8.0f);
            }
            ImGui::PopID();
        }
    }
    ImGui::PopID();
    return changed;
}

// Cache-only context projection for saved configurations and manual edits.
template<class Build>
static nlohmann::json RevenantContextFor(const Build& build,const AlterEgo::SkillEdit::CompanionProjection& slots){
    using J=nlohmann::json;
    auto bar=[](const auto& b){return AlterEgo::SkillEdit::EncodeSavedSkillBar(b);};
    return J{{"profession",build.profession},{"specializations",J::array({J{{"id",build.specializations[0].spec_id}},
        J{{"id",build.specializations[1].spec_id}},J{{"id",build.specializations[2].spec_id}}})},
        {"legend_codes",slots.values},{"skills",bar(build.terrestrial_skills)},{"aquatic_skills",bar(build.aquatic_skills)}};
}
nlohmann::json RevenantTypedContext(const AlterEgo::SavedBuild& build, const AlterEgo::SkillEdit::CompanionProjection& slots){
    auto result=RevenantContextFor<AlterEgo::SavedBuild>(build,slots);
    result["legend_codes"]=AlterEgo::SkillEdit::OverlayCompanionSlots(build.CompanionPayload(true),slots.values,255);
    if(build.rev_active_palettes)result["rev_active_palettes"]=*build.rev_active_palettes;
    if(build.inactive_rev_skills)result["inactive_rev_skills"]=*build.inactive_rev_skills;
    if(build.rev_inactive_context)result["rev_inactive_context"]=*build.rev_inactive_context;
    for(const auto* key:{"rev_stance_archive","rev_unresolved","rev_second_skills","rev_second_aquatic_skills"})
        if(build.rev_stance_source.contains(key))result[key]=build.rev_stance_source.at(key);
    for(size_t env=0;env<2;++env){
        const auto key=AlterEgo::SkillEdit::StanceBarKey(env,0);
        if(!build.rev_stance_source.is_object())continue;
        if(!build.rev_stance_source.contains(key)){
            if(!AlterEgo::SkillEdit::HasSkillSelection(AlterEgo::SkillEdit::JsonDisplayBar(result.at(key)))&&
                !AlterEgo::SkillEdit::DecodeSavedSkillBar(result.at(key)).empty_slots)result.erase(key);
            continue;
        }
        const auto& raw=build.rev_stance_source.at(key);
        result[key]=AlterEgo::NativeLibrary::OverlayRecordedStanceBar(raw,result.at(key));
    }
    return result;
}
void RenderRevenantContextWarnings(const nlohmann::json& raw, const std::string& owner){
    for(const auto& issue:AlterEgo::GW2API::RevenantContextWarnings(raw)){
        ImGui::PushStyleColor(ImGuiCol_Text,AlterEgo::UI::WarningText);
        ImGui::TextWrapped("%s%s%s",owner.c_str(),owner.empty()?"":": ",issue.c_str());
        ImGui::PopStyleColor();
    }
}
// Shared explicit reorder action for the Loadout and native Stances
// editors. Evaluate cached membership only while the action menu is open.
std::optional<uint32_t> QualifiedStanceOwnerThird(const std::array<uint32_t,3>& specs,
    const AlterEgo::SkillEdit::CompanionProjection& slots){
    using namespace AlterEgo;
    const auto elite=GW2API::RevenantEliteContext(specs);
    if(!elite)return std::nullopt;
    const auto canonical=[](uint32_t id){return CanonicalCompanionIdentity(true,id);};
    if(SkillEdit::QualifyLegends(slots,canonical).conflict)return std::nullopt;
    for(size_t i=0;i<slots.values.size();++i)
        if(slots.values[i]&&!SkillEdit::LegendSlotChoiceAllowed(slots,i,slots.values[i],{elite},canonical))return std::nullopt;
    return specs[2];
}
// Both manual editors use the same explicit configuration menu. Catalog
// membership supplies candidates; no order is selected until the user acts.
std::optional<uint32_t> CommonStanceOwnerThird(const std::vector<std::optional<uint32_t>>& thirds){
    if(thirds.empty()||!thirds.front()||!std::all_of(thirds.begin(),thirds.end(),[&](const auto& value){return value==thirds.front();}))
        return std::nullopt;
    return thirds.front();
}
bool RenderConfigureStanceBar(nlohmann::json& data,size_t env,size_t position,
    const std::vector<std::optional<uint32_t>>& ownerThirds,bool editable){
    using namespace AlterEgo;
    const auto* key=SkillEdit::StanceBarKey(env,position);
    if(position==0){
        if(SkillEdit::HasSkillSelection(SkillEdit::JsonDisplayBar(data.value(key,nlohmann::json::object())))||
           SkillEdit::HasPaletteBarEvidence(SkillEdit::ReadPaletteEvidence(data),env!=0))return false;
    }else{
        const auto inactive=SkillEdit::ReadInactivePalettes(data);
        if(data.contains(key)||(inactive&&HasInactivePaletteGroup(*inactive,env)))return false;
    }
    if(!CommonStanceOwnerThird(ownerThirds))return false;
    const auto pair=SkillEdit::JsonCompanionSlots(data.value("legend_codes",nlohmann::json::array()),255);
    const auto first=pair.values[env*2],second=pair.values[env*2+1];
    if(!IndependentlyResolvableStance({first,second,*ownerThirds.front()},position,
        [](uint32_t id){return CanonicalCompanionIdentity(true,id);}))return false;
    const auto catalog=PublicCatalog::Get();
    const auto* definition=PublicCatalog::FindLegend(catalog->legends,position?second:first);
    if(!definition||!definition->heal||!definition->elite||!definition->utilities||definition->utilities->size()!=3)return false;
    ImGui::PushID("configure_stance");
    if(UI::AvailableActionButton("Configure utility order",UI::ButtonRole::Standard,editable,"Edit the Loadout to configure utilities."))AlterEgo::UI::OpenContainedPopup("##configure_order");
    if(!editable){ImGui::PopID();return false;}
    bool changed=false;
    if(AlterEgo::UI::BeginContainedPopup("##configure_order")){
        std::array<uint32_t,3> order={definition->utilities->at(0),definition->utilities->at(1),definition->utilities->at(2)};
        std::sort(order.begin(),order.end());
        auto name=[](uint32_t id){
            const auto skill=GW2API::GetSkillInfo(id);
            return skill&&!skill->name.empty()?skill->name:std::string("#")+std::to_string(id);
        };
        bool any=false;
        do{
            auto candidate=data;
            const std::array<uint32_t,5> ids={*definition->heal,order[0],order[1],order[2],*definition->elite};
            if(!SkillEdit::ConfigureStanceBar(candidate,env,position,ids,GW2API::ResolveEditableRevenantPalette,
                [](uint32_t id){return CanonicalCompanionIdentity(true,id);},GW2API::ResolveRevenantSkillPalette,*ownerThirds.front()))continue;
            any=true;
            const auto label=name(order[0])+" / "+name(order[1])+" / "+name(order[2]);
            if(UI::SelectableOption(label.c_str(),false)){data=std::move(candidate);changed=true;ImGui::CloseCurrentPopup();break;}
        }while(std::next_permutation(order.begin(),order.end()));
        if(!any)ImGui::TextDisabled("No complete context-qualified utility order available.");
        AlterEgo::UI::EndSelectionPopup();
    }
    ImGui::PopID();return changed;
}
bool RenderRecordedStanceUtilityActions(nlohmann::json& data,size_t env,bool inactive,
    const std::vector<std::optional<uint32_t>>& ownerThirds,bool editable){
    using namespace AlterEgo;
    if(inactive){
        const auto values=SkillEdit::ReadInactivePalettes(data);
        if(!data.contains(SkillEdit::StanceBarKey(env,1))&&(!values||!HasInactivePaletteGroup(*values,env)))return false;
    }else if(!SkillEdit::HasPaletteBarEvidence(SkillEdit::ReadPaletteEvidence(data),env!=0)){
        const auto slots=SkillEdit::JsonDisplayBar(data.value(env?"aquatic_skills":"skills",nlohmann::json::object()));
        if(!slots[1].id||!slots[2].id||!slots[3].id)return false;
    }
    const auto ownerThird=CommonStanceOwnerThird(ownerThirds);
    ImGui::PushID(static_cast<int>(env));ImGui::PushID(inactive?"inactive_order":"active_order");
    const auto label="Reorder utilities";
    if(UI::AvailableActionButton(label,UI::ButtonRole::Standard,editable,"Edit the Loadout to reorder utilities."))AlterEgo::UI::OpenContainedPopup("##utility_order");
    if(!editable){ImGui::PopID();ImGui::PopID();return false;}
    bool changed=false;
    if(AlterEgo::UI::BeginContainedPopup("##utility_order")){
        bool any=false;
        for(size_t swap=0;swap<2;++swap){
            auto candidate=data;
            std::array<size_t,3> order={0,1,2};std::swap(order[swap],order[swap+1]);
            const auto qualified=SkillEdit::ReorderRecordedStanceUtilities(candidate,env,inactive,order,
                GW2API::ResolveEditableRevenantPalette,[](uint32_t id){return CanonicalCompanionIdentity(true,id);},
                GW2API::ResolveRevenantSkillPalette,ownerThird);
            const bool allowed=qualified&&!ownerThirds.empty()&&std::all_of(ownerThirds.begin(),ownerThirds.end(),
                [&](const auto& third){return third&&*third==(*qualified)[2];});
            if(!allowed)continue;
            any=true;
            if(UI::SelectableOption(swap?"Swap utility 2 and 3":"Swap utility 1 and 2",false)){
                data=std::move(candidate);changed=true;ImGui::CloseCurrentPopup();break;
            }
        }
        if(!any)ImGui::TextDisabled("Utility order or owner context is not verified.");
        AlterEgo::UI::EndSelectionPopup();
    }
    ImGui::PopID();ImGui::PopID();return changed;
}
void RenderLiveProfessionPairs(const AlterEgo::BuildTemplate& bt) {
    if(bt.profession!="Ranger"&&bt.profession!="Revenant")return;
    const bool legend=bt.profession=="Revenant";
    ImGui::Spacing();RenderSectionHeader(legend?AlterEgo::Composable::kStancesLabel:"Pets",AlterEgo::UI::SectionGold);
    auto slots=LiveCompanionSlots(bt,legend);
    RenderProfessionPairSection(legend,slots,false,{},[&](size_t env,size_t position){
        if(position==0){
            ImGui::TextDisabled("Recorded template skills");
            RenderSkillBarPreview(AlterEgo::GW2API::ProjectLiveSkills(bt,env!=0).slots,ICON_SIZE,env!=0);
        }else ImGui::TextDisabled("Utility order not reported");
    },true);
}


nlohmann::json RevenantTypedContext(const AlterEgo::BuildTemplate& build,const AlterEgo::SkillEdit::CompanionProjection& slots){
    return RevenantContextFor(build,slots);
}
} // namespace AlterEgo::LibraryView
