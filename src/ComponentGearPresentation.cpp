#include "ComponentGearPresentation.h"
#include "GW2API.h"
#include "LibraryEditorPresentation.h"
#include "ComponentGearEditCore.h"
#include "ComposableGearPresentation.h"
#include "EquipmentChoiceCore.h"
#include "EquipmentLayout.h"
#include "InfusionTotalsView.h"
#include "ItemPresentation.h"
#include "TooltipCore.h"
#include "UIControls.h"
#include "imgui_internal.h"

namespace AlterEgo::LibraryView {
void ComponentNativeNumber(ComponentJson& data, const char* key,
                                  const char* label, int maximum) {
    int number = 0;
    auto it = data.find(key);
    if (it != data.end() && it->is_number_integer())
        number = static_cast<int>(std::min<int64_t>(
            std::max<int64_t>(0, it->get<int64_t>()), maximum));
    ImGui::SetNextItemWidth(150.0f);
    if (ImGui::InputInt(label, &number))
        data[key] = std::max(0, std::min(number, maximum));
}

void ComponentNativeText(ComponentJson& data, const char* key,
                                const char* label) {
    const auto it = data.find(key);
    std::string current = it != data.end() && it->is_string()
        ? it->get<std::string>() : std::string();
    ImGui::SetNextItemWidth(ImMax(160.0f, ImGui::GetContentRegionAvail().x * 0.75f));
    if (AlterEgo::UI::InputText(label, current)) data[key] = current;
}


bool ComponentStoredNameActions(const ComponentJson& item,bool configuration){
    if(!item.is_object())return false;
    const auto text=[&](const char* field){
        auto it=item.find(field);
        return it!=item.end()&&it->is_string()?it->get<std::string>():std::string{};
    };
    const auto id=[&](const char* field){return AlterEgo::TooltipCore::FieldId(item,field);};
    std::vector<MenuEntity> upgrades;
    AddMenuUpgrade(upgrades,"Rune",id("rune_id"),text("rune"));
    AddMenuUpgrade(upgrades,"Sigil",id("sigil_id"),text("sigil"));
    AddMenuUpgrade(upgrades,"Second sigil",id("sigil2_id"),text("sigil2"));
    const auto infusions=item.find("infusion_ids");
    if(infusions!=item.end()&&infusions->is_array()){
        for(const auto& value:*infusions)if(value.is_number_integer()&&value>0&&value<=UINT32_MAX)
            AddMenuUpgrade(upgrades,"Infusion",value.get<uint32_t>());
    }
    return RenderGearEntityMenu(ItemMenuEntity("Item",id("item_id"),text("item_name")),{},upgrades,{}, {},configuration);
}

bool ComponentInfusionProjection(const ComponentJson& data,AlterEgo::SavedBuild& b) {
    try{
        b.infusion_summary_present=data.value("infusion_summary_present",false);
        b.infusion_ar_total=data.value("infusion_ar_total",0);
        if(data.contains("infusion_stat_totals"))b.infusion_stat_totals=data.at("infusion_stat_totals").get<std::map<std::string,int>>();
        if(data.contains("infusion_totals")){
            if(!data.at("infusion_totals").is_array())return false;
            for(const auto& entry:data.at("infusion_totals"))
                b.infusion_totals.push_back({entry.value("item_id",0u),entry.value("count",0),entry.value("attribute",std::string())});
        }
        if(data.contains("gear")){
            if(!data.at("gear").is_object())return false;
            for(auto it=data.at("gear").begin();it!=data.at("gear").end();++it){
                AlterEgo::BuildGearSlot slot;
                if(!AlterEgo::GearEdit::ReadComponentField(it.value(),AlterEgo::GearEdit::CopyField::Infusions,false,slot,false))return false;
                b.gear.emplace(it.key(),std::move(slot));
            }
        }
        return true;
    }catch(...){return false;}
}

bool RenderNativeGearFieldCard(const std::string& label,uint32_t icon,bool selected,bool interactive,bool reserveIcon){
    return RenderGearIdentityCard("##native_field",label,icon,selected,interactive,reserveIcon);
}

void DemandComponentItemMetadata(const std::string& kind,const ComponentJson& data){
    const auto ids=AlterEgo::Composable::Presentation::ComponentItemIds(kind,data);
    if(!ids.empty())AlterEgo::GW2API::FetchItemDetailsAsync(ids);
    const auto stats=AlterEgo::Composable::Presentation::ComponentStatIds(kind,data);
    if(!stats.empty())AlterEgo::GW2API::FetchItemStatDetailsAsync(stats);
}
AlterEgo::SavedBuild ComponentGearDisplay(const std::string& kind,const ComponentJson& data,const std::string& profession){
    AlterEgo::SavedBuild build;build.profession=profession;
    if(kind=="relic"){
        build.relic_id=AlterEgo::TooltipCore::FieldId(data,"relic_id");
        if(data.contains("relic_name")&&data.at("relic_name").is_string())build.relic_name=data.at("relic_name").get<std::string>();
        if(build.relic_name.empty()&&build.relic_id){const auto info=AlterEgo::GW2API::GetItemInfo(build.relic_id);if(info)build.relic_name=info->name;}
    }
    if(data.contains("gear")&&data.at("gear").is_object())
        for(auto it=data.at("gear").begin();it!=data.at("gear").end();++it){
            if(!it.value().is_object())continue;
            auto& slot=build.gear[it.key()];slot.slot=it.key();
            const auto& item=it.value();
            using namespace AlterEgo::GearEdit;
            const bool armor=AlterEgo::Composable::SlotKind(it.key())=="armor"||it.key()=="HelmAquatic";
            if(ComponentOwnsField(kind,it.key(),CopyField::Stats)){
                slot.item_id=AlterEgo::TooltipCore::FieldId(item,"item_id");
                if(item.contains("weapon_type")&&item.at("weapon_type").is_string())slot.weapon_type=item.at("weapon_type").get<std::string>();
                ReadComponentField(item,CopyField::Stats,armor,slot,false);
            }
            if(ComponentOwnsField(kind,it.key(),CopyField::Upgrade))ReadComponentField(item,CopyField::Upgrade,armor,slot,false);
            if(ComponentOwnsField(kind,it.key(),CopyField::Infusions))ReadComponentField(item,CopyField::Infusions,armor,slot,false);
            auto name=[](uint32_t id,std::string& value){if(value.empty()&&id){const auto info=AlterEgo::GW2API::GetItemInfo(id);if(info)value=info->name;}};
            name(slot.rune_id,slot.rune);name(slot.sigil_id,slot.sigil);name(slot.sigil2_id,slot.sigil2);
            if(slot.stat_name.empty()&&slot.stat_id){const auto info=AlterEgo::GW2API::GetItemStatInfo(slot.stat_id);if(info)slot.stat_name=info->name;}
        }
    return build;
}
static void RenderComponentSigilPositions(const std::string& slot,const ComponentJson* part,
    const AlterEgo::BuildGearSlot* item,bool ownsWeapon,const std::string& profession,
    const std::function<void(int)>& choose,bool selected){
    using namespace AlterEgo;
    if(part&&!part->is_object()){ImGui::TextDisabled("Unrecognized recorded positions; retained.");return;}
    const auto has=[&](const char* id,const char* name){return part&&(part->contains(id)||part->contains(name));};
    const auto type=ownsWeapon&&item?item->weapon_type:std::string{};
    const bool known=EquipmentChoice::KnownPhysicalWeaponType(type)&&EquipmentChoice::WeaponEnvironmentAllowed(slot,type);
    const auto layout=GearEdit::PlanSigilPositions(slot,known,known&&IsWeaponTwoHanded(profession,type),
        has("sigil_id","sigil"),has("sigil2_id","sigil2"));
    for(int i=0;i<layout.displayed;++i){
        ImGui::PushID(i);
        const char* idField=i?"sigil2_id":"sigil_id";
        const char* nameField=i?"sigil2":"sigil";
        const bool recorded=has(idField,nameField);
        const bool valid=!part||
            ((!part->contains(idField)||(part->at(idField).is_number_integer()&&part->at(idField)>=0&&part->at(idField)<=UINT32_MAX))&&
             (!part->contains(nameField)||part->at(nameField).is_string()));
        const uint32_t id=valid&&part?TooltipCore::FieldId(*part,idField):0;
        const std::string stored=valid&&part?part->value(nameField,std::string{}):std::string{};
        const auto info=id?GW2API::GetItemInfo(id):nullptr;
        const auto name=info&&!info->name.empty()?info->name:stored;
        const bool possible=i<layout.possible;
        std::string label="Sigil "+std::to_string(i+1);
        if(!possible)label+=" (outside capacity)";
        else if(!layout.verified)label+=" (possible)";
        label+=": "+(!valid?std::string("Unresolved stored position"):!name.empty()?name:id?std::string("Item metadata pending"):recorded?std::string("No item recorded"):std::string("Not recorded"));
        const bool editable=possible&&valid&&bool(choose);
        if(RenderNativeGearFieldCard(label,id,selected,editable,true)&&editable)choose(i);
        if(ImGui::IsItemHovered()){
            if(info)RenderInstalledUpgradeTooltip(*info);
            else UI::Hint(!possible?"Recorded outside the physical bound; retained.":!layout.verified?
                "Possible position; equipped weapon capacity is not verified.":label.c_str());
        }
        UI::EntityContext("##sigil_position_actions",[&]{
            const auto entity=ItemMenuEntity(i?"Sigil 2":"Sigil 1",id,stored);
            if(entity.Visible())RenderGearEntityMenu(entity,{}, {},{}, {},editable);
            if(editable&&UI::MenuAction("Edit Position",UI::MenuIcon::Edit))choose(i);
        });
        ImGui::PopID();
    }
}
void RenderComponentGearCards(const std::string& kind,const ComponentJson& data,const std::string& profession,
        const std::function<void(const std::string&)>& choose,const std::function<void(const std::string&)>& context,
        const std::string& selected,const std::function<void(const std::string&,int)>& chooseSigil,
        const AlterEgo::SavedBuild* reference){
    auto build=ComponentGearDisplay(kind,data,profession);
    AlterEgo::UI::EquipmentLayout("##component_cards",true,[&](const char* raw){
        std::string slot=raw;
        if(kind=="infusions"&&slot=="Amulet"){ImGui::TextDisabled("No infusion slot");return;}
        const auto gear=data.find("gear");
        if(gear!=data.end()&&gear->is_object()&&!gear->contains(slot)){
            if(slot=="WeaponAquaticA"&&gear->contains("AquaticA"))slot="AquaticA";
            if(slot=="WeaponAquaticB"&&gear->contains("AquaticB"))slot="AquaticB";
        }
        const bool recorded=gear!=data.end()&&gear->is_object()&&gear->contains(slot);
        ComponentGearCardActions actions;
        actions.recorded=recorded;actions.selected=slot==selected;
        actions.upgradeOnly=kind=="runes"||kind=="sigils"||kind=="infusions";
        const auto found=build.gear.find(slot);
        if(found!=build.gear.end()){
            const auto& item=found->second;
            if(kind=="runes")actions.icon=item.rune_id;
            else if(kind=="infusions"&&!item.infusion_ids.empty())actions.icon=item.infusion_ids.front();
            else actions.icon=item.item_id;
        }
        const bool blocked=AlterEgo::GearEdit::ComponentPhysicalSlotBlocked(kind,[&]{return GearSlotBlocked(build,slot);});
        if(choose&&!blocked)actions.choose=[&]{choose(slot);};
        if(context)actions.context=[&]{context(slot);};
        else if(recorded)actions.context=[&]{ComponentStoredNameActions(data.at("gear").at(slot));};
        if(actions.upgradeOnly)actions.label=GearSlotDisplayName(slot);
        if(found!=build.gear.end()){
            const auto& item=found->second;
            if(item.item_id&&!item.stat_id&&item.stat_name.empty()&&item.weapon_type.empty()){
                const auto info=AlterEgo::GW2API::GetItemInfo(item.item_id);
                if(info&&!info->name.empty())actions.lines.push_back(info->name);
                else if(recorded&&gear->at(slot).is_object()&&gear->at(slot).contains("item_name")&&gear->at(slot).at("item_name").is_string())
                    actions.lines.push_back(gear->at(slot).at("item_name").get<std::string>());
                else actions.lines.push_back("Item metadata pending");
            }
            if(kind=="infusions")for(size_t i=0;i<AlterEgo::GearEdit::InfusionPositionCount(item);++i)
                actions.lines.push_back(InfusionPositionLabel(AlterEgo::GearEdit::InfusionPositionAt(item,i)));
        }
        if(recorded&&!gear->at(slot).is_object())actions.label=std::string(GearSlotDisplayName(slot))+" (unresolved)";
        if(kind=="relic"){
            actions.icon=build.relic_id;
            if(!context&&(build.relic_id||!build.relic_name.empty()))actions.context=[&]{RenderSavedGearEntityMenu(nullptr,true,build.relic_id,build.relic_name);};
        }
        const bool sigilPositions=kind=="sigils"||(kind=="aquatic"&&AlterEgo::EquipmentChoice::IsAquaticWeaponSlot(slot));
        actions.separateSigils=sigilPositions;
        if(kind=="sigils"){
            ImGui::PushID(slot.c_str());
            ImGui::TextColored(AlterEgo::UI::SectionGold,"%s",actions.label.c_str());
            if(actions.context)AlterEgo::UI::EntityContext("##component_slot_context",actions.context);
            ImGui::PopID();
        }else RenderBuildGearSlot(build,slot.c_str(),false,&actions);
        if(sigilPositions){
            ImGui::PushID(slot.c_str());
            std::function<void(int)> onChoose;
            if(chooseSigil&&!blocked)onChoose=[&](int i){chooseSigil(slot,i);};
            else if(choose&&!blocked)onChoose=[&](int){choose(slot);};
            RenderComponentSigilPositions(slot,recorded?&gear->at(slot):nullptr,
                found!=build.gear.end()?&found->second:nullptr,kind=="aquatic",profession,onChoose,actions.selected);
            ImGui::PopID();
        }
    },[](const char* title,int){RenderSectionHeader(title,AlterEgo::UI::SectionGold);},AlterEgo::EquipmentChoice::ComponentSections(kind),[&]{
        // Weapons are normally profession-neutral standalone components.
        // Only an explicit caller context permits the derived preview.
        if(kind=="weapons"||kind=="aquatic"){
            if(reference)RenderWeaponSkillSection(reference->profession,SavedWeaponReferenceTypes(build),reference->specializations,
                &reference->terrestrial_skills,&reference->aquatic_skills);
            else if(!profession.empty())RenderWeaponSkillSection(profession,SavedWeaponReferenceTypes(build));
        }
    });
}


} // namespace AlterEgo::LibraryView
