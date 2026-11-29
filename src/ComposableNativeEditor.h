#pragma once
// Native, lossless v3 component editing controls.
// This header is included *inside* ComposableUI.h's anonymous namespace.
// Editing a field changes only the draft object. All other fields (including
// unknown future extensions) are retained verbatim for a safe round trip.
#include <climits>
#include <cstdint>

// Slot picker state is scoped to the active component draft and reset whenever
// an editor opens. It never lives in canonical v3 component data.
static std::string g_ComponentGearSelectedSlot;
static std::string g_ComponentGearRemovalPending;
static bool g_ComponentGearOpenRequested=false,g_ComponentSlotOpen=false;
static AlterEgo::GearEdit::ComponentSlotDraft g_ComponentSlotDraft;
static std::string g_ComponentGearPickerField,g_ComponentGearPickerSearch;
static uint32_t g_ComponentGearPickerExactInfusion=0;
// The frame retains only transient rendering callbacks; the active field and
// search belong to the child draft, never to the parent Loadout or storage.
struct ComponentGearPickerFrame {
    std::string& active;
    std::string& query;
    std::function<void()> draw;
    bool Select(const std::string& key,bool clicked){
        if(active.empty()||clicked){active=key;query.clear();}
        return active==key;
    }
};

static void ComponentNativeNumber(ComponentJson& data, const char* key,
                                  const char* label, int maximum = INT_MAX) {
    int number = 0;
    auto it = data.find(key);
    if (it != data.end() && it->is_number_integer())
        number = static_cast<int>(std::min<int64_t>(
            std::max<int64_t>(0, it->get<int64_t>()), maximum));
    ImGui::SetNextItemWidth(150.0f);
    if (ImGui::InputInt(label, &number))
        data[key] = std::max(0, std::min(number, maximum));
}

static void ComponentNativeText(ComponentJson& data, const char* key,
                                const char* label) {
    const auto it = data.find(key);
    std::string current = it != data.end() && it->is_string()
        ? it->get<std::string>() : std::string();
    ImGui::SetNextItemWidth(ImMax(160.0f, ImGui::GetContentRegionAvail().x * 0.75f));
    if (AlterEgo::UI::InputText(label, current)) data[key] = current;
}

static std::string ComponentNativeProfession(const std::string& kind,
                                              const std::string& id,
                                              const ComponentJson& data) {
    if (kind == "base_build") return data.value("profession", std::string());
    if(AlterEgo::Composable::IsCompanionKind(kind))return AlterEgo::Composable::CompanionProfession(kind);
    if(kind!="skills")return {};
    const auto stored=AlterEgo::Composable::StoredSkillsProfession(data);
    if(!stored.empty())return stored;
    const auto& doc=ComponentUISnapshot();
    if(g_ComponentEditorMode=="copy_for_loadout"){
        const auto* owner=ComponentUIFindLoadout(doc,g_ComponentEditorPrivateLoadoutId);
        if(owner){
            const auto* base=ComponentUIFind(doc,"base_build",owner->at("refs").value("base_build",std::string()));
            if(base)return base->at("data").value("profession",std::string());
        }
    }
    return ComponentUIProfession(kind,data,id);
}

// Explicit specialization ownership for standalone Skills. Reuse the
// existing cached profession catalog, metadata demand and qualification icon.
static void RenderComponentSkillSpecialization(ComponentJson& data,const std::string& profession){
    using namespace AlterEgo;
    const auto selected=Composable::StoredSkillsElite(data);
    const auto fixed=Composable::StoredSkillsElite(g_ComponentEditorBaseline);
    if(profession.empty())return;
    const auto ids=GW2API::GetProfessionSpecIds(profession);
    GW2API::FetchProfessionInfoAsync(profession);
    if(!ids.empty())GW2API::FetchSpecDetailsAsync(ids);
    if(fixed){
        RenderComponentProfessionLabel(profession,ComponentUIElite("skills",data));
        if(*fixed&&!ComponentUIElite("skills",data))ImGui::TextDisabled("Specialization metadata unavailable");
        else if(!*fixed)ImGui::TextDisabled("Core specialization");
        return;
    }
    const auto spec=ComponentUIElite("skills",data);
    const std::string label=selected?(*selected?(spec?spec->name:"Unverified specialization"):"Core "+profession):"Choose specialization...";
    ImGui::TextUnformatted("Specialization");ImGui::SetNextItemWidth(210);
    if(UI::BeginCombo("##component_skills_elite",label.c_str())){
        if(UI::SelectableOption(("Core "+profession).c_str(),selected&&!*selected))data["skills_elite_id"]=0;
        for(const auto id:ids){
            const auto info=GW2API::GetSpecInfo(id);
            if(!info||!info->elite||info->profession!=profession||info->name.empty())continue;
            auto* icon=IconManager::GetIcon(2000000u+id);
            if(icon&&icon->Resource){const float size=ImGui::GetTextLineHeight();ImGui::Image(icon->Resource,ImVec2(size,size));ImGui::SameLine();}
            if(UI::SelectableOption(info->name.c_str(),selected&&*selected==id))data["skills_elite_id"]=id;
        }
        ImGui::EndCombo();
    }
}
static void ComponentNativeSkillBar(ComponentJson& data, const char* key,
                                    const std::string& profession,
                                    const std::vector<uint32_t>& specs,
                                    bool allowAnySpec,bool sectionHeader=true) {
    namespace SE=AlterEgo::SkillEdit;
    const bool aquatic=std::string(key)=="aquatic_skills";
    ImGui::PushID(key);
    if(sectionHeader)RenderSkillSectionHeader(aquatic);
    const auto evidence=SE::ReadPaletteEvidence(data);
    const bool missing=!data.contains(key);
    if(!missing&&!data[key].is_object()){
        ImGui::TextDisabled("Unsupported skill format; existing value preserved.");
    }else{
        const auto slots=SE::JsonPaletteDisplayBar(data.value(key,ComponentJson::object()),evidence,aquatic);
        RenderSkillEditorBar(slots,ICON_SIZE,profession,specs,allowAnySpec,aquatic,true,[&](int slot,uint32_t next){
            SE::SetJsonSlotWithPaletteEvidence(data,aquatic,slot,next);
        });
    }
    ImGui::PopID();
}

static void ComponentNativeSpecializations(ComponentJson& data,const std::string& profession){
    namespace SE=AlterEgo::SkillEdit;
    const auto lines=SE::JsonSpecializationLines<AlterEgo::SpecLine>(data);
    AlterEgo::GW2API::FetchSpecDetailsAsync({lines[0].spec_id,lines[1].spec_id,lines[2].spec_id});
    if(!profession.empty())AlterEgo::GW2API::FetchProfessionInfoAsync(profession);
    if(data.contains("specializations")&&!data.at("specializations").is_array()){
        ImGui::TextDisabled("Unsupported specialization data; preserved.");return;
    }
    RenderSpecializationGrid(lines.data(),profession,true,[&](int slot,uint32_t next){
        SE::SetJsonSpecialization(data,slot,next,[](uint32_t id){
            const auto info=AlterEgo::GW2API::GetSpecInfo(id);return info&&info->elite;
        });
    },[&](int slot,int tier,int value){SE::SetJsonTrait(data,slot,tier,value);});
}

static void ComponentNativeProfessionPair(ComponentJson& data,const char* key,
                                           const char* label,bool legend,bool eligible,
                                           const std::vector<AlterEgo::SkillEdit::EliteContext>& contexts,
                                           const StancePositionRenderer& configuration={}) {
    if(!eligible&&!data.contains(key))return;
    if(!ImGui::TreeNodeEx(key,ImGuiTreeNodeFlags_DefaultOpen,"%s",label))return;
    if(data.contains(key)&&!data[key].is_array()){
        ImGui::TextDisabled("Unrecognized array format; preserved.");ImGui::TreePop();return;
    }
    ComponentJson values=data.contains(key)?data[key]:ComponentJson::array();
    auto set=[&](size_t i,uint32_t value){
        AlterEgo::SkillEdit::SetCompanionPayloadSlot(values,i,value);data[key]=values;
    };
    if(eligible){
        auto slots=AlterEgo::SkillEdit::JsonCompanionSlots(values,legend?255u:UINT32_MAX);
        if(const auto changed=RenderProfessionPairSection(legend,slots,true,contexts,configuration))
            for(size_t i=0;i<slots.values.size();++i)if(changed&(1u<<i))set(i,slots.values[i]);
    }else ImGui::TextDisabled("Not applicable to this profession; exact fields preserved.");
    if(ImGui::TreeNode("##advanced_ids","Advanced recovery")){
        for(size_t i=0;i<4;++i){
            ImGui::PushID(static_cast<int>(i));
            ComponentJson original=i<values.size()?values[i]:ComponentJson(0);
            ComponentJson one={{"value",original}};
            ComponentNativeNumber(one,"value",("Entry "+std::to_string(i+1)).c_str(),legend?255:INT_MAX);
            if(one["value"]!=original){
                const auto next=AlterEgo::SkillEdit::JsonDisplaySlot(one["value"],legend?255u:UINT32_MAX).id;
                const auto slots=AlterEgo::SkillEdit::JsonCompanionSlots(values,legend?255u:UINT32_MAX);
                if(!legend||AlterEgo::SkillEdit::LegendSlotChoiceAllowed(slots,i,next,contexts,
                    [](uint32_t id){return CanonicalCompanionIdentity(true,id);})){
                    while(values.size()<=i)values.push_back(0);values[i]=one["value"];data[key]=values;
                }else if(APIDefs)APIDefs->GUI_SendAlert("Stance is incompatible or its eligibility is unverified.");
            }
            ImGui::PopID();
        }
        ImGui::TreePop();
    }
    ImGui::TreePop();
}

// Physical gear stays per slot. Upgrade-only components own only their
// upgrades; base equipment components own item IDs, stats and weapon types.
static const char* kNativeGearSlots[] = {
    "Helm","Shoulders","Coat","Gloves","Leggings","Boots",
    "WeaponA1","WeaponA2","WeaponB1","WeaponB2",
    "Backpack","Accessory1","Accessory2","Amulet","Ring1","Ring2","Relic",
    "HelmAquatic","WeaponAquaticA","WeaponAquaticB"
};

static bool ComponentNativeSlotAllowed(const std::string& kind,
                                       const std::string& slot) {
    if (kind == "runes") return AlterEgo::Composable::SlotKind(slot) == "armor";
    if (kind == "sigils") return AlterEgo::Composable::SlotKind(slot) == "weapons";
    if (kind == "infusions") return AlterEgo::GearEdit::ComponentOwnsField(kind,slot,GearCopyField::Infusions);
    return AlterEgo::Composable::SlotKind(slot) == kind;
}

static AlterEgo::GearEdit::SocketCapacity ComponentInfusionCapacity(const ComponentJson& part,const std::string& kind,const std::string& slot,const std::string& profession){
    // Only Aquatic owns exact item/weapon evidence as well as infusions.
    if(kind!="aquatic")return ResolveGearInfusionCapacity(slot,profession,{},0);
    const auto exact=part.find("item_id");
    const uint32_t id=exact!=part.end()&&exact->is_number_integer()&&*exact>0&&*exact<=UINT32_MAX?exact->get<uint32_t>():0;
    const auto type=part.find("weapon_type");
    return ResolveGearInfusionCapacity(slot,profession,type!=part.end()&&type->is_string()?type->get<std::string>():std::string{},id);
}
static std::vector<std::string> ComponentInfusionGroupTargets(const ComponentJson& data,const std::string& kind,
    const std::string& source,const std::string& profession,const GearClipboard& clip,const std::string& group){
    using namespace AlterEgo::GearEdit;
    std::vector<std::string> slots;
    const auto gear=data.find("gear");
    if(!clip.valid||clip.field!=CopyField::Infusions||gear==data.end()||!gear->is_object())return slots;
    for(auto it=gear->begin();it!=gear->end();++it){
        const auto& slot=it.key();
        if(slot==source||!GearGroupIncludes(group,slot)||!ComponentOwnsField(kind,slot,CopyField::Infusions))continue;
        AlterEgo::BuildGearSlot value;
        if(ReadComponentField(it.value(),CopyField::Infusions,false,value,false)&&
            InfusionGroupTargetCount(value,clip.data,ComponentInfusionCapacity(it.value(),kind,slot,profession))>0)slots.push_back(slot);
    }
    return slots;
}
static void CopyComponentInfusionGroup(ComponentJson& data,const std::string& kind,const std::string& source,
    const std::string& profession,const GearClipboard& clip,const std::string& group){
    const auto slots=ComponentInfusionGroupTargets(data,kind,source,profession,clip,group);
    AlterEgo::GearEdit::EditComponentSlots(data,slots,[&](const auto& slot,auto& part){
        return AlterEgo::GearEdit::ApplyComponentInfusionGroupSlot(part,kind,slot,clip.data,
            ComponentInfusionCapacity(part,kind,slot,profession));
    });
}
static void ComponentNativeInfusionSlots(ComponentJson& part,ComponentJson& data,const std::string& kind,const std::string& slot,const std::string& profession,ComponentGearPickerFrame* panel=nullptr) {
    using namespace AlterEgo;
    using namespace AlterEgo::GearEdit;
    if(!ComponentOwnsField(kind,slot,CopyField::Infusions))return;
    BuildGearSlot value;
    if(!ReadComponentField(part,CopyField::Infusions,false,value,false)){
        ImGui::TextDisabled("Unsupported infusion fields; preserved.");return;
    }
    bool changed=false;
    const auto socketCapacity=ComponentInfusionCapacity(part,kind,slot,profession);
    static std::string query;
    static uint32_t input=0;
    for(size_t i=0;i<InfusionPositionCount(value);++i){
        ImGui::PushID(static_cast<int>(i));
        const auto req=InfusionPositionAt(value,i);
        const auto label="Slot "+std::to_string(i+1)+": "+InfusionPositionLabel(req);
        const auto key="infusion:"+std::to_string(i);
        const bool clicked=RenderInfusionPositionSelect(label,panel&&panel->active==key);
        if(panel){
            const bool newSelection=panel->active.empty()||clicked;
            if(panel->Select(key,clicked)){
                if(newSelection)g_ComponentGearPickerExactInfusion=req.exactId;
                panel->draw=[&part,panel,i,req]{
                    RenderGearPickerSearch(panel->query);
                    RenderInfusionPositionPicker(req,g_ComponentGearPickerExactInfusion,panel->query.c_str(),0,
                        [&part,i](const auto& next){
                            BuildGearSlot current;
                            if(ReadComponentField(part,CopyField::Infusions,false,current,false)&&SetInfusionPosition(current,i,next))
                                WriteComponentField(part,CopyField::Infusions,false,current);
                        });
                };
            }
        }else if(clicked){
            input=req.exactId;query.clear();ImGui::OpenPopup("##component_infusion_picker");
        }
        bool remove=false;
        if(ImGui::BeginPopupContextItem("##component_infusion_context")){
            remove=RenderInfusionPositionMenu(value,i,slot,socketCapacity,[&]{changed=true;},
                [&](const auto& snapshot,const auto& group){
                    return !ComponentInfusionGroupTargets(data,kind,slot,profession,snapshot,group).empty();
                },[&](const auto& snapshot,const auto& group){
                    CopyComponentInfusionGroup(data,kind,slot,profession,snapshot,group);
                });
            ImGui::EndPopup();
        }
        remove=RenderInfusionRemoveButton()||remove;
        ImGui::SetNextWindowSize(ImVec2(340,0),ImGuiCond_Appearing);
        if(!panel&&ImGui::BeginPopup("##component_infusion_picker")){
            RenderGearPickerSearch(query);
            RenderInfusionPositionPicker(InfusionPositionAt(value,i),input,query.c_str(),180,
                [&](const auto& next){changed=SetInfusionPosition(value,i,next)||changed;});
            ImGui::EndPopup();
        }
        if(remove){
            changed=RemoveInfusion(value,i)||changed;
            if(panel){panel->active.clear();panel->draw={};}
            ImGui::PopID();break;
        }
        ImGui::PopID();
    }
    const int capacity=socketCapacity.limit;
    if(capacity>0&&!socketCapacity.verified)ImGui::TextDisabled("Socket capacity unverified (maximum %d).",capacity);
    if(InfusionPositionCount(value)>static_cast<size_t>(capacity))
        ImGui::TextDisabled("Imported requirements exceed known capacity; preserved.");
    if(InfusionPositionCount(value)<static_cast<size_t>(capacity)&&RenderActionButton("+ Add infusion##component"))
        changed=AddInfusionPosition(value,capacity)||changed;
    if(!value.infusion.empty())ImGui::TextDisabled("Legacy infusion: %s",value.infusion.c_str());
    if(changed)WriteComponentField(part,CopyField::Infusions,false,value);
}

// Reuse the same database-backed upgrade catalogs as the traditional
// customization panel. The text/ID pair is updated together; unfamiliar
// imported items remain editable via the exact-ID fallback fields.
static std::string g_ComponentCatalogSearch;
static std::string g_ComponentStatSearch;
// Same current-field card as Gear Customize. The standalone popup owns
// its catalog and retains native JSON-only mutation and clipboard actions.
static bool RenderNativeGearFieldCard(const std::string& label,uint32_t icon,bool selected,bool interactive,bool reserveIcon){
    const auto pos=ImGui::GetCursorScreenPos();
    const float width=std::max(1.f,ImGui::GetContentRegionAvail().x);
    const float iconSize=(icon||reserveIcon)?24.f:0.f;
    const float wrap=std::max(1.f,width-12.f-(iconSize?iconSize+6.f:0.f));
    const float height=std::max(30.f,std::max(iconSize,ImGui::CalcTextSize(label.c_str(),nullptr,false,wrap).y)+8.f);
    const bool clicked=RenderGearFieldCard("##native_field",pos,width,height,selected,interactive);
    auto* draw=ImGui::GetWindowDrawList();
    if(iconSize>0.f){
        const auto info=icon?AlterEgo::GW2API::GetItemInfo(icon):nullptr;
        auto* texture=info?AlterEgo::IconManager::GetOrRequestIcon(icon,info->icon_url):nullptr;
        const ImVec2 at(pos.x+4.f,pos.y+(height-iconSize)*.5f);
        if(texture&&texture->Resource)draw->AddImage(texture->Resource,at,ImVec2(at.x+iconSize,at.y+iconSize));
        else draw->AddRectFilled(at,ImVec2(at.x+iconSize,at.y+iconSize),IM_COL32(55,55,65,220));
    }
    draw->AddText(ImGui::GetFont(),ImGui::GetFontSize(),ImVec2(pos.x+6.f+(iconSize?iconSize+6.f:0.f),pos.y+4.f),
        IM_COL32(220,200,170,255),label.c_str(),nullptr,wrap);
    return clicked;
}
static bool BeginNativeGearField(const char* popup,const std::string& label,uint32_t icon){
    if(RenderNativeGearFieldCard(label,icon,ImGui::IsPopupOpen(popup)))ImGui::OpenPopup(popup);
    if(ImGui::IsPopupOpen(popup)){
        const auto display=ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowSize(ImVec2(std::min(360.f,std::max(1.f,display.x-24.f)),std::min(380.f,std::max(1.f,display.y-24.f))),ImGuiCond_Appearing);
    }
    return ImGui::BeginPopup(popup);
}
// The same field choice renders into the active right-hand catalog or a
// bounded field popup on narrow displays and single-object editors.
template<class Draw> static bool RenderComponentChoiceField(const char* popup,const char* key,
        const std::string& label,uint32_t icon,std::string& fallback,ComponentGearPickerFrame* panel,Draw draw){
    if(panel){
        const bool clicked=RenderNativeGearFieldCard(label,icon,panel->active==key);
        if(panel->Select(key,clicked))panel->draw=[panel,draw]{draw(panel->query,false);};
        return false;
    }
    if(!BeginNativeGearField(popup,label,icon))return false;
    draw(fallback,true);
    ImGui::EndPopup();
    return true;
}
static bool ComponentCatalogFieldsValid(const ComponentJson& item,const char* idField,const char* nameField){
    return item.is_object()&&
        (!item.contains(idField)||(item.at(idField).is_number_integer()&&item.at(idField)>=0&&item.at(idField)<=UINT32_MAX))&&
        (!item.contains(nameField)||item.at(nameField).is_string());
}
static void RenderComponentCatalogPicker(ComponentJson& item,const char* idField,const char* nameField,
        const char* family,std::string& query,bool popup){
    if(!ComponentCatalogFieldsValid(item,idField,nameField))return;
    const auto selected=item.value(nameField,std::string());
    const auto selectedId=item.value(idField,0u);
        RenderGearPickerSearch(query);
        if(ImGui::Selectable("(none)")){
            item.erase(idField);item.erase(nameField);
            if(popup)ImGui::CloseCurrentPopup();
        }
        const char* kind=std::strcmp(family,"runes")==0?"Rune":std::strcmp(family,"sigils")==0?"Sigil":"Relic";
        RenderGearPickerList("##choices",[&]{
            RenderGearCatalogChoices(kind,query,selectedId,selected,true,
                [&](uint32_t id,const std::string& name){
                    if(id!=selectedId||!selectedId){item[idField]=id;item[nameField]=name;}
                    if(popup){query.clear();ImGui::CloseCurrentPopup();}
                });
        });
}
static void RenderComponentCatalogContext(ComponentJson& item,const char* idField,const char* nameField,const char* family){
    if(!ComponentCatalogFieldsValid(item,idField,nameField))return;
    const auto selected=item.value(nameField,std::string());
    const auto selectedId=item.value(idField,0u);
        using AlterEgo::UI::MenuAction;
        using AlterEgo::UI::MenuIcon;
        const bool rune=std::strcmp(family,"runes")==0,sigil=std::strcmp(family,"sigils")==0;
        const auto entity=ItemMenuEntity(rune?"Rune":sigil?"Sigil":"Relic",selectedId,selected);
        const bool entities=RenderGearEntityMenu(entity,{}, {},{}, {},true);
    const auto field=rune||sigil?GearCopyField::Upgrade:GearCopyField::Relic;
    const bool recorded=item.contains(idField)||item.contains(nameField);
    const auto& clip=g_GearClipboard;
    const bool compatible=clip.valid&&clip.field==field&&
        (rune?IsArmorSlot(clip.slot):sigil?IsWeaponSlot(clip.slot):clip.slot=="Relic");
    AlterEgo::UI::RenderFieldConfigurationMenu(entities,recorded,compatible,recorded,
        [&]{
            GearClipboard next;next.valid=true;next.field=field;
            next.slot=rune?"Helm":sigil?"WeaponA1":"Relic";
            if(rune){next.data.rune_id=selectedId;next.data.rune=selected;}
            else if(sigil){next.data.sigil_id=selectedId;next.data.sigil=selected;}
            else{next.relicId=selectedId;next.relicName=selected;}
            g_GearClipboard=std::move(next);
        },[&]{
            const uint32_t nextId=rune?clip.data.rune_id:sigil?clip.data.sigil_id:clip.relicId;
            const auto& name=rune?clip.data.rune:sigil?clip.data.sigil:clip.relicName;
            if(nextId)item[idField]=nextId;else item.erase(idField);
            if(!name.empty())item[nameField]=name;else item.erase(nameField);
        },[]{},[&]{item.erase(idField);item.erase(nameField);});

}
static void ComponentNativeCatalogChoice(ComponentJson& item,const char* idField,const char* nameField,
        const char* family,ComponentGearPickerFrame* panel=nullptr){
    if(!ComponentCatalogFieldsValid(item,idField,nameField)){
        ImGui::TextDisabled("Unrecognized imported selection; retained.");return;
    }
    ImGui::PushID(idField);
    const auto selected=item.value(nameField,std::string());
    const auto selectedId=item.value(idField,0u);
    const auto info=selectedId?AlterEgo::GW2API::GetItemInfo(selectedId):nullptr;
    const std::string shown=info&&!info->name.empty()?info->name:!selected.empty()?selected:selectedId?"Item metadata pending":"Choose item";
    auto draw=[&item,idField,nameField,family](std::string& query,bool popup){
        RenderComponentCatalogPicker(item,idField,nameField,family,query,popup);
    };
    if(!RenderComponentChoiceField("##catalog",idField,shown,selectedId,g_ComponentCatalogSearch,panel,draw)){
        if(info&&ImGui::IsItemHovered())RenderItemDefinitionTooltip(*info);
        if(ImGui::BeginPopupContextItem("##native_upgrade_context")){
            RenderComponentCatalogContext(item,idField,nameField,family);
            ImGui::EndPopup();
        }
    }
    ImGui::PopID();
}

static void ComponentNativeStatChoice(ComponentJson& item,ComponentGearPickerFrame* panel=nullptr) {
    AlterEgo::BuildGearSlot validated;
    if(!AlterEgo::GearEdit::ReadComponentField(item,GearCopyField::Stats,true,validated,false)){
        ImGui::TextDisabled("Unrecognized imported stats; retained.");return;
    }
    ImGui::PushID("##native_stats");
    const uint32_t id = AlterEgo::TooltipCore::FieldId(item,"stat_id");
    const auto info = AlterEgo::GW2API::GetItemStatInfo(id);
    const std::string storedName = item.value("stat_name", std::string());
    const std::string shown = !storedName.empty() ? storedName :
        info ? info->name : id ? "Stat metadata pending" : "(choose stats)";
    auto draw=[&item,id](std::string& query,bool popup){
        RenderGearPickerSearch(query);
        if(ImGui::Selectable("(none)")){item.erase("stat_id");item.erase("stat_name");if(popup)ImGui::CloseCurrentPopup();}
        RenderGearPickerList("##choices",[&]{
            RenderGearStatChoices(query.c_str(),id,true,[&](uint32_t next,const std::string& name){
                if(next!=id||!id){item["stat_id"]=next;item["stat_name"]=name;}
                if(popup){query.clear();ImGui::CloseCurrentPopup();}
            });
        });
    };
    if(!RenderComponentChoiceField("##stats","stats",shown,0,g_ComponentStatSearch,panel,draw)&&
       ImGui::BeginPopupContextItem("##native_stat_context")){
        using AlterEgo::UI::MenuAction;
        using AlterEgo::UI::MenuIcon;
        const MenuEntity entity{"Stats",info&&!info->name.empty()?info->name:storedName,{}};
        const bool entities=RenderGearEntityMenu(entity,{}, {},{}, {},true);
        AlterEgo::BuildGearSlot checked,target;
        using namespace AlterEgo::GearEdit;
        const bool recorded=ReadComponentField(item,CopyField::Stats,true,checked);
        const bool compatible=g_GearClipboard.valid&&g_GearClipboard.field==GearCopyField::Stats&&
            ReadComponentField(item,CopyField::Stats,true,target,false);
        AlterEgo::UI::RenderFieldConfigurationMenu(entities,recorded,compatible,recorded,
            [&]{
                GearClipboard clip;clip.valid=true;clip.field=GearCopyField::Stats;clip.slot="Helm";clip.data=checked;
                g_GearClipboard=std::move(clip);
            },[&]{ApplyComponentField(item,CopyField::Stats,true,g_GearClipboard.data,1);},
            []{},[&]{item.erase("stat_id");item.erase("stat_name");});
        ImGui::EndPopup();
    }
    ImGui::PopID();
}

static void ComponentNativeWeaponChoice(ComponentJson& item,ComponentJson& gear,
                                        const std::string& profession,
                                        const std::string& slot,ComponentGearPickerFrame* panel=nullptr) {
    if(item.contains("weapon_type")&&!item.at("weapon_type").is_string()){
        ImGui::TextDisabled("Unrecognized imported weapon type; retained.");return;
    }
    if(!profession.empty())AlterEgo::GW2API::FetchProfessionPaletteAsync(profession);
    const auto weapons=AlterEgo::GW2API::GetProfessionWeapons(profession);
    if(!profession.empty()&&(!weapons||weapons->empty())){
        ImGui::TextDisabled("Weapon definitions not available.");
        if (RenderActionButton("Fetch weapon data##component"))
            AlterEgo::GW2API::FetchProfessionInfoAsync(profession,true);
        return;
    }
    const std::string current = item.value("weapon_type", std::string());
    ImGui::TextUnformatted("Weapon type");
    if(profession.empty())ImGui::TextDisabled("Profession eligibility not verified");
    auto draw=[&gear,slot,profession,current](std::string& query,bool popup){
        auto apply=[&](const std::string& next,bool twoHanded){
            AlterEgo::GearEdit::ApplyComponentWeaponChange(gear,slot,next,twoHanded);
        };
        if(popup&&ImGui::IsWindowAppearing())query.clear();
        RenderGearPickerSearch(query);
        if(ImGui::Selectable("(none)",current.empty())&&!current.empty()){
            apply("",false);if(popup)ImGui::CloseCurrentPopup();
        }
        RenderGearPickerList("##choices",[&]{
            RenderWeaponTypeChoices(profession,slot,current,query,true,[&](const auto& name,const auto& wd){
                apply(name,wd.two_handed);if(!profession.empty())FetchChosenWeaponMetadata(wd);
                if(popup)ImGui::CloseCurrentPopup();
            });
        });
    };
    if(!RenderComponentChoiceField("##native_weapon","weapon",current.empty()?"Choose weapon type":WeaponDisplayName(current),0,
        g_ComponentStatSearch,panel,draw)&&!current.empty())NameOptionContext(WeaponDisplayName(current));
}

// Field-level clipboard adapters use the same typed clipboard and mutation
// functions as the parent Loadout. Exact raw slot copy remains a separate
// same-component/same-position action so extensions cannot cross slot types.
static bool ComponentGearCanPaste(const ComponentJson& part,const std::string& kind,
    const std::string& slot,const GearClipboard& clip,const std::string& profession){
    using namespace AlterEgo::GearEdit;
    if(!clip.valid||!ComponentOwnsField(kind,slot,clip.field))return false;
    if(clip.field==CopyField::Infusions&&ComponentInfusionCapacity(part,kind,slot,profession).limit<=0)return false;
    if(clip.field==GearCopyField::Upgrade&&
       ((IsArmorSlot(slot)!=IsArmorSlot(clip.slot))||(!IsArmorSlot(slot)&&!IsWeaponSlot(slot))))return false;
    AlterEgo::BuildGearSlot checked;
    return ReadComponentField(part,clip.field,IsArmorSlot(slot),checked,false);
}
static GearClipboard ComponentGearCapture(const ComponentJson& part,const std::string& kind,
    const std::string& slot,GearCopyField field){
    using namespace AlterEgo::GearEdit;
    GearClipboard clip;clip.field=field;clip.slot=slot;
    clip.valid=ComponentOwnsField(kind,slot,field)&&ReadComponentField(part,field,IsArmorSlot(slot),clip.data);
    return clip;
}
static bool ComponentGearApply(ComponentJson& part,const std::string& kind,const std::string& slot,
    const std::string& profession,const GearClipboard& clip){
    using namespace AlterEgo::GearEdit;
    if(!ComponentGearCanPaste(part,kind,slot,clip,profession))return false;
    const std::string type=part.contains("weapon_type")&&part["weapon_type"].is_string()?part["weapon_type"].get<std::string>():std::string{};
    const bool weapon=IsWeaponSlot(slot);
    const bool knownWeapon=weapon&&kind=="aquatic"&&AlterEgo::EquipmentChoice::KnownPhysicalWeaponType(type)&&AlterEgo::EquipmentChoice::WeaponEnvironmentAllowed(slot,type);
    const bool knownTwo=knownWeapon&&IsWeaponTwoHanded(profession,type);
    int capacity=1;
    bool capacityVerified=false;
    if(clip.field==GearCopyField::Upgrade&&weapon){
        const bool second=clip.data.sigil2_id||!clip.data.sigil2.empty();
        capacity=SigilCapacity(slot,knownWeapon?knownTwo:second);
        if(!capacity)return false;
    }
    if(clip.field==GearCopyField::Infusions){
        const auto sockets=ComponentInfusionCapacity(part,kind,slot,profession);
        capacity=sockets.limit;capacityVerified=sockets.verified;
    }
    return ApplyComponentField(part,clip.field,IsArmorSlot(slot),clip.data,capacity,capacityVerified);
}

// Standalone weapon drafts own physical main-hand evidence; independent
// Sigils/Infusions do not. Reuse the Loadout blocked-slot policy without
// consulting other components or discarding imported offhand extensions.
static bool ComponentGearSlotBlocked(const ComponentJson& data,const std::string& kind,
    const std::string& slot,const std::string& profession){
    return IsOffhandSlot(slot)&&AlterEgo::GearEdit::ComponentPhysicalSlotBlocked(kind,[&]{
        return GearSlotBlocked(ComponentGearDisplay(kind,data,profession),slot);
    });
}

static void ComponentGearApplyGroup(ComponentJson& data,const std::string& kind,const std::string& source,
    const std::string& profession,const GearClipboard& clip,bool recordedOnly){
    if(clip.field==GearCopyField::Infusions){CopyComponentInfusionGroup(data,kind,source,profession,clip,"All");return;}
    std::vector<std::string> slots;
    if(recordedOnly){
        if(data.contains("gear")&&data.at("gear").is_object())
            for(auto it=data.at("gear").begin();it!=data.at("gear").end();++it)
                if(it.key()!=source)slots.push_back(it.key());
    }else for(const char* slot:kNativeGearSlots)
        if(slot!=source&&ComponentNativeSlotAllowed(kind,slot))slots.emplace_back(slot);
    AlterEgo::GearEdit::EditComponentSlots(data,slots,[&](const auto& slot,auto& item){
        return !ComponentGearSlotBlocked(data,kind,slot,profession)&&ComponentGearApply(item,kind,slot,profession,clip);
    });
}

// Same canonical slot order and readable details as Components > Inventory.
// Graphical choice controls below reuse the original Loadout's profession,
// stat, item, rune/sigil and relic metadata; all writes target only the draft.
// Read-only presentation action, shared by the editor and component viewer.
// Resolve exact stored names without mutating imported data or inventing IDs.
static bool ComponentStoredNameActions(const ComponentJson& item,bool configuration){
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
static void ComponentNativeGear(ComponentJson& data, const std::string& kind,
                                const std::string& profession) {
    if(data.contains("gear")&&!data.at("gear").is_object()){
        ImGui::TextDisabled("Unrecognized gear data; preserved without alteration.");return;
    }
    static ComponentJson copiedSlot;
    static std::string copiedKind,copiedFrom;
    auto choose=[&](const std::string& slot){
        if(g_ComponentSlotOpen||ComponentGearSlotBlocked(data,kind,slot,profession))return;
        if(!ComponentNativeSlotAllowed(kind,slot)&&!(data.contains("gear")&&data.at("gear").contains(slot)))return;
        g_ComponentGearSelectedSlot=slot;g_ComponentGearRemovalPending.clear();g_ComponentGearOpenRequested=true;
        g_ComponentCatalogSearch.clear();g_ComponentStatSearch.clear();
        g_ComponentGearPickerField.clear();g_ComponentGearPickerSearch.clear();
    };
    auto menu=[&](const std::string& slot){
            if(g_ComponentSlotOpen)return;
            const bool present=data.contains("gear")&&data.at("gear").contains(slot);
            const auto empty=ComponentJson::object();
            const auto& recorded=present?data.at("gear").at(slot):empty;
            const bool blocked=ComponentGearSlotBlocked(data,kind,slot,profession);
            const bool entities=present&&ComponentStoredNameActions(recorded,!blocked);
            if(blocked){ImGui::TextDisabled("Offhand unavailable: two-handed weapon equipped.");return;}
            {
            AlterEgo::UI::MenuSection config("configuration",entities?"Configuration":nullptr,entities);
            auto capture=[&](GearCopyField field){return ComponentGearCapture(recorded,kind,slot,field);};
            if(AlterEgo::UI::BeginActionMenu("Copy",AlterEgo::UI::MenuIcon::Copy)){
                if(ImGui::MenuItem("Exact slot",nullptr,false,present)){
                    copiedSlot=recorded;copiedKind=kind;copiedFrom=slot;
                }
                for(const auto& choice:std::array<std::pair<GearCopyField,const char*>,3>{{
                    {GearCopyField::Stats,"Stats"},{GearCopyField::Upgrade,"Rune / Sigils"},{GearCopyField::Infusions,"Infusions"}}}){
                    auto clip=capture(choice.first);
                    if(ImGui::MenuItem(choice.second,nullptr,false,clip.valid))g_GearClipboard=clip;
                }
                ImGui::EndMenu();
            }
            if(AlterEgo::UI::MenuAction("Paste",AlterEgo::UI::MenuIcon::Paste,ComponentGearCanPaste(recorded,kind,slot,g_GearClipboard,profession))){
                AlterEgo::GearEdit::EditComponentSlots(data,{slot},[&](const auto& target,auto& item){
                    return ComponentGearApply(item,kind,target,profession,g_GearClipboard);
                });
            }
            if(AlterEgo::UI::MenuAction("Paste Exact Slot",AlterEgo::UI::MenuIcon::Paste,copiedKind==kind&&copiedFrom==slot&&copiedSlot.is_object()))
                data["gear"][slot]=copiedSlot;
            if(AlterEgo::UI::BeginActionMenu("Copy to All Recorded Slots",AlterEgo::UI::MenuIcon::Copy)){
                for(const auto& choice:std::array<std::pair<GearCopyField,const char*>,3>{{
                    {GearCopyField::Stats,"Stats"},{GearCopyField::Upgrade,"Rune / Sigils"},{GearCopyField::Infusions,"Infusions"}}}){
                    auto clip=capture(choice.first);
                    if(ImGui::MenuItem(choice.second,nullptr,false,clip.valid)){
                        ComponentGearApplyGroup(data,kind,slot,profession,clip,true);
                    }
                }
                ImGui::EndMenu();
            }
            if (AlterEgo::UI::MenuAction("Remove Recorded Slot...",AlterEgo::UI::MenuIcon::Delete,present)) {
                choose(slot);
                g_ComponentGearRemovalPending = slot;
            }
            } // configuration ID scope

    };
    ImGui::TextDisabled("Select a slot to customize; right-click for actions.");
    RenderComponentGearCards(kind,data,profession,choose,menu,g_ComponentGearSelectedSlot,[&](const std::string& slot,int i){
        choose(slot);
        if(g_ComponentGearOpenRequested)g_ComponentGearPickerField=i?"sigil2_id":"sigil_id";
    });
    if(data.contains("gear")&&data.at("gear").is_object())
        for(const auto& slot:AlterEgo::Composable::Presentation::SortedGearSlots(data.at("gear"))){
            if(std::find(std::begin(kNativeGearSlots),std::end(kNativeGearSlots),slot)!=std::end(kNativeGearSlots))continue;
            ImGui::PushID(slot.c_str());
            if(ImGui::Selectable(slot.c_str(),g_ComponentGearSelectedSlot==slot))choose(slot);
            ImGui::PopID();
        }
    if(g_ComponentGearOpenRequested){
        g_ComponentGearOpenRequested=false;
        if(!ComponentGearSlotBlocked(data,kind,g_ComponentGearSelectedSlot,profession)&&g_ComponentSlotDraft.Begin(data,g_ComponentGearSelectedSlot)){
            g_ComponentSlotOpen=true;
            ImGui::SetWindowFocus("Customize equipment##component_slot");
        }
    }
}
static void RenderComponentSlotEditor(ComponentJson& data,const std::string& kind,const std::string& profession){
    if(!g_ComponentSlotOpen)return;
    const auto display=ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowSize(ImVec2(std::min(540.f,std::max(1.f,display.x-24.f)),std::min(440.f,std::max(1.f,display.y-24.f))),ImGuiCond_Appearing);
    bool windowOpen=true;
    if(!AlterEgo::UI::BeginEditorWindow("Customize equipment##component_slot",&windowOpen)){ImGui::End();return;}
    auto& parent=data;
    {
    auto& data=g_ComponentSlotDraft.working;
    const std::string slot=g_ComponentSlotDraft.slot;
    ImGui::TextColored(AlterEgo::UI::SectionGold,"%s",GearSlotDisplayName(slot));
    ImGui::TextDisabled("Apply updates the component draft; Save persists it.");
    AlterEgo::UI::BeginChild("##component_customize_body",ImVec2(0,-AlterEgo::UI::ActionFooterReserve("Apply")),false);
    ImGui::PushID(slot.c_str());
    float columnsHeight=0.f;
    const bool split=ImGui::GetContentRegionAvail().x>=460.f&&BeginGearCustomizeColumns(columnsHeight);
    ComponentGearPickerFrame picker{g_ComponentGearPickerField,g_ComponentGearPickerSearch,{}};
    auto* panel=split?&picker:nullptr;
    const bool blocked=ComponentGearSlotBlocked(parent,kind,slot,profession);
    if(blocked){
        ImGui::TextDisabled("Offhand unavailable: two-handed weapon equipped.");
        picker.draw={};picker.active.clear();
    }else if(!data.at("gear").contains(slot)){
        ImGui::TextDisabled("Slot removed from draft.");
    }else if (!data.at("gear").at(slot).is_object()) {
        ImGui::TextDisabled("Unknown imported slot representation; retained as-is.");
    } else {
        auto& item = data["gear"][slot];
        const bool water=kind=="aquatic";
        const bool weapon=kind=="weapons"||(water&&AlterEgo::EquipmentChoice::IsAquaticWeaponSlot(slot));
        if (kind == "armor" || kind == "weapons" || kind == "trinkets" || water) {
            const uint32_t id = AlterEgo::TooltipCore::FieldId(item,"item_id");
            const auto info = id ? AlterEgo::GW2API::GetItemInfo(id) : nullptr;
            const std::string stored=item.contains("item_name")&&item.at("item_name").is_string()?item.at("item_name").get<std::string>():std::string{};
            if(id||!stored.empty()){
                const auto pos=ImGui::GetCursorScreenPos();
                constexpr float size=40.f;
                AlterEgo::UI::EquipmentText header(pos,size,ImGui::GetContentRegionAvail().x);
                auto* texture=info&&!info->icon_url.empty()?AlterEgo::IconManager::GetOrRequestIcon(id,info->icon_url):nullptr;
                auto* draw=ImGui::GetWindowDrawList();
                const ImVec2 end(pos.x+size,pos.y+size);
                if(texture&&texture->Resource)draw->AddImage(texture->Resource,pos,end);
                else draw->AddRectFilled(pos,end,IM_COL32(55,55,65,220));
                const auto name=info&&!info->name.empty()?info->name:!stored.empty()?stored:std::string("Item metadata pending");
                header.Line(name,ImGui::GetColorU32(ImGuiCol_Text));
                header.HitTarget("##native_exact_item_row",false);
                const bool hovered=ImGui::IsItemHovered();
                AlterEgo::UI::EntityContext("##native_exact_item",[&]{
                    CopyEntityMenu(info&&!info->name.empty()?info->name:stored,AlterEgo::LINK_ITEM,id);
                });
                if(hovered&&info)RenderSavedItemTooltip(id,AlterEgo::TooltipCore::FieldId(item,"stat_id"));
            }
            if (weapon)
                ComponentNativeWeaponChoice(item,data["gear"],profession,slot,panel);
            ImGui::TextUnformatted("Stats");
            ComponentNativeStatChoice(item,panel);
            RenderSelectedItemStatDetails(AlterEgo::TooltipCore::FieldId(item,"item_id"),AlterEgo::TooltipCore::FieldId(item,"stat_id"),false);
        }
        if (kind == "runes" || (water&&slot=="HelmAquatic")) {
            ImGui::TextUnformatted("Rune");
            ComponentNativeCatalogChoice(item, "rune_id", "rune", "runes",panel);
        }
        if (kind == "sigils" || (water&&weapon)) {
            ImGui::TextUnformatted("Sigil 1");
            ComponentNativeCatalogChoice(item, "sigil_id", "sigil", "sigils",panel);
            const auto type=item.contains("weapon_type")&&item.at("weapon_type").is_string()?item.at("weapon_type").get<std::string>():std::string{};
            const bool known=water&&AlterEgo::EquipmentChoice::KnownPhysicalWeaponType(type)&&AlterEgo::EquipmentChoice::WeaponEnvironmentAllowed(slot,type);
            const int capacity=AlterEgo::GearEdit::PlanSigilPositions(slot,known,known&&IsWeaponTwoHanded(profession,type),false,false).possible;
            if(capacity>=2){
                ImGui::TextUnformatted(!known?"Sigil 2 (capacity unverified)":"Sigil 2");
                ComponentNativeCatalogChoice(item,"sigil2_id","sigil2","sigils",panel);
            }else if(item.contains("sigil2_id")||item.contains("sigil2")){
                ImGui::TextDisabled("Recorded second sigil exceeds known capacity; retained.");
                if(RenderActionButton("Clear second sigil")){item.erase("sigil2_id");item.erase("sigil2");}
            }
        }
        if (kind == "infusions" || water) {
            ComponentNativeInfusionSlots(item,data,kind,slot,profession,panel);
        }
        if(kind=="armor"||kind=="trinkets"||kind=="runes"){
            const auto field=kind=="runes"?GearCopyField::Upgrade:GearCopyField::Stats;
            const auto clip=ComponentGearCapture(item,kind,slot,field);
            const char* label=kind=="runes"?"Apply Rune to All Armor":kind=="armor"?"Apply Stat to All Armor":"Apply Stat to All Trinkets";
            if(clip.valid&&RenderActionButton(label))ComponentGearApplyGroup(data,kind,slot,profession,clip,false);
        }
        if(ImGui::TreeNode("##advanced_recovery","Advanced recovery")){
            if(kind=="armor"||kind=="weapons"||kind=="trinkets"||water){
                const auto id=AlterEgo::TooltipCore::FieldId(item,"item_id");
                uint32_t exact=id;ImGui::SetNextItemWidth(150);
                if(ImGui::InputScalar("Item ID",ImGuiDataType_U32,&exact)){
                    if(exact!=id){item["item_id"]=exact;item.erase("item_name");}
                }

                ComponentNativeNumber(item, "stat_id", "Stat ID");
                ComponentNativeText(item, "stat_name", "Stat name");
                if(weapon){
                    // Advanced input is a deliberate Enter-confirmed transition,
                    // not a raw mutation that leaves a stale exact item identity.
                    const auto existing=item.find("weapon_type");
                    if(existing!=item.end()&&!existing->is_string())ImGui::TextDisabled("Unknown weapon type representation; retained.");
                    else{
                        auto entered=existing==item.end()?std::string{}:existing->get<std::string>();
                        ImGui::SetNextItemWidth(180);
                        if(AlterEgo::UI::InputText("Weapon type (Enter to apply)",entered,ImGuiInputTextFlags_EnterReturnsTrue)){
                            bool valid=AlterEgo::EquipmentChoice::WeaponEnvironmentAllowed(slot,entered);
                            bool two=IsWeaponTwoHanded(profession,entered);
                            const auto defs=AlterEgo::GW2API::GetProfessionWeapons(profession);
                            if(defs&&!entered.empty()){
                                const auto it=defs->find(entered);
                                valid=valid&&it!=defs->end()&&AlterEgo::EquipmentChoice::WeaponTypeEligible(slot,entered,it->second.mainhand,it->second.offhand,it->second.two_handed);
                                if(it!=defs->end())two=it->second.two_handed;
                            }
                            if(valid)AlterEgo::GearEdit::ApplyComponentWeaponChange(data["gear"],slot,entered,two);
                        }
                        ImGui::TextDisabled("Known profession/hand restrictions apply; unknown definitions are unverified.");
                    }
                }

            }
            if(kind=="runes"||(water&&slot=="HelmAquatic")){
                ComponentNativeNumber(item, "rune_id", "Rune ID");
                ComponentNativeText(item, "rune", "Rune name");

            }
            if(kind=="sigils"||(water&&weapon)){
                const auto type=item.contains("weapon_type")&&item.at("weapon_type").is_string()?item.at("weapon_type").get<std::string>():std::string{};
                const bool known=water&&AlterEgo::EquipmentChoice::KnownPhysicalWeaponType(type)&&AlterEgo::EquipmentChoice::WeaponEnvironmentAllowed(slot,type);
            const int capacity=AlterEgo::GearEdit::PlanSigilPositions(slot,known,known&&IsWeaponTwoHanded(profession,type),false,false).possible;
                ComponentNativeNumber(item, "sigil_id", "Sigil 1 ID");
                ComponentNativeText(item, "sigil", "Sigil 1 name");
                if(capacity>=2){
                    ComponentNativeNumber(item,"sigil2_id","Sigil 2 ID");
                    ComponentNativeText(item,"sigil2","Sigil 2 name");
                }

            }
            ImGui::TreePop();
        }
    }
    ImGui::Separator();
    if (!blocked&&g_ComponentGearRemovalPending == slot) {
        ImGui::TextColored(ImVec4(1.0f, 0.67f, 0.47f, 1.0f),
                           "Remove %s from this component draft?", slot.c_str());
        if (RenderActionButton("Confirm remove##component_gear")) {
            data["gear"].erase(slot);
            picker.draw={};picker.active.clear();
            g_ComponentGearRemovalPending.clear();
        }
        ImGui::SameLine();
        if (RenderActionButton("Keep slot##component_gear"))
            g_ComponentGearRemovalPending.clear();
    } else if (!blocked&&data.at("gear").contains(slot)&&!g_ComponentSlotDraft.insertedSlot&&RenderActionButton("Remove recorded slot...##component_gear")) {
        g_ComponentGearRemovalPending = slot;
    }
    if(split){
        NextGearCustomizeColumn(columnsHeight);
        if(picker.draw)picker.draw();
        else{picker.active.clear();ImGui::TextDisabled("Choose a field to customize.");}
        EndGearCustomizeColumns();
    }
    ImGui::PopID();
    ImGui::EndChild();
    }
    const bool dirty=g_ComponentSlotDraft.Changed();
    const bool blocked=ComponentGearSlotBlocked(parent,kind,g_ComponentSlotDraft.slot,profession);
    const auto action=AlterEgo::UI::SaveCancel("component_slot",dirty&&!blocked,"Apply",blocked?"Offhand unavailable.":"No changes to apply.");
    if(action==AlterEgo::UI::EditAction::Save){
        parent=g_ComponentSlotDraft.Result();
        g_ComponentGearSelectedSlot.clear();g_ComponentGearRemovalPending.clear();
        g_ComponentSlotOpen=false;
    }else if(AlterEgo::UI::DiscardRequested("Discard slot changes?",!windowOpen||action==AlterEgo::UI::EditAction::Cancel||AlterEgo::UI::EditorEscape(),dirty)){
        g_ComponentGearSelectedSlot.clear();g_ComponentGearRemovalPending.clear();
        g_ComponentSlotOpen=false;
    }
    ImGui::End();
}

static bool ComponentInfusionProjection(const ComponentJson& data,AlterEgo::SavedBuild& b) {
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
static bool ComponentNativeInfusionRequirements(ComponentJson& data) {
    using namespace AlterEgo;
    SavedBuild projection;
    if(!ComponentInfusionProjection(data,projection)){
        ImGui::TextDisabled("Unsupported imported infusion fields; preserved. Inspect exact stored fields.");
        return false;
    }
    const auto mode=GetInfusionMode(projection);
    ImGui::TextUnformatted(mode==InfusionMode::Slots?"Infusions: By Equipment Slot":
        mode==InfusionMode::Totals?"Infusions: By Totals":"Infusions: Mixed legacy requirements");
    if(mode==InfusionMode::Conflict)
        ImGui::TextWrapped("Choose which existing requirements are authoritative; neither is discarded until Save.");
    if(mode!=InfusionMode::Slots&&RenderActionButton("Use equipment slots...##component"))
        ImGui::OpenPopup("##component_slot_mode");
    if(mode!=InfusionMode::Totals){
        if(mode==InfusionMode::Conflict)ImGui::SameLine();
        if(RenderActionButton("Use totals...##component"))ImGui::OpenPopup("##component_total_mode");
    }
    if(UI::BeginConfirmationModal("##component_slot_mode","Switch to slots")){
        ImGui::TextWrapped("Aggregate targets will be removed on Save. No automatic slot assignment.");
        const auto action=UI::SaveCancel("infusion_slot_mode",true,"Switch to slots");
        if(action==UI::EditAction::Save){
            g_ComponentInfusionTotalsDraft=data;
            GearEdit::ClearComponentInfusionTotals(data);
            if(g_ComponentInfusionSlotDraft)
                GearEdit::RestoreComponentInfusionSlots(data,*g_ComponentInfusionSlotDraft);
            ImGui::CloseCurrentPopup();ImGui::EndPopup();
            return false; // render a fresh projection on the next frame
        }
        if(action==UI::EditAction::Cancel)ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if(UI::BeginConfirmationModal("##component_total_mode","Switch to totals")){
        ImGui::TextWrapped("Individual terrestrial infusion requirements will be removed on Save. A linked Aquatic component is not modified here.");
        auto configs=SavedInfusionConfigurations(projection);
        configs.erase(std::remove_if(configs.begin(),configs.end(),[](auto c){
            return c==InfusionConfig::WaterA||c==InfusionConfig::WaterB;
        }),configs.end());
        static int selected=-1;
        if(ImGui::IsWindowAppearing())selected=configs.size()==1?static_cast<int>(configs.front()):-1;
        const bool restore=mode==InfusionMode::Conflict||g_ComponentInfusionTotalsDraft.has_value();
        if(!restore){
            for(auto config:configs)
                if(ImGui::RadioButton(InfusionConfigurationLabel(config),selected==static_cast<int>(config)))selected=static_cast<int>(config);
        }
        const bool picked=std::any_of(configs.begin(),configs.end(),[&](auto c){return static_cast<int>(c)==selected;});
        auto total=picked?ComputeSavedSlotInfusions(projection,static_cast<InfusionConfig>(selected)):InfusionSummary{false,false,0,{}};
        if(!restore&&picked&&!total.complete)ImGui::TextDisabled("Exact amounts or metadata are incomplete.");
        const auto action=UI::SaveCancel("infusion_total_mode",restore||(picked&&total.complete),"Switch to totals","Choose a complete configuration or start blank.");
        const bool calculatedSwitch=action==UI::EditAction::Save;
        const bool blankSwitch=!restore&&RenderActionButton("Start blank manual totals");
        if(calculatedSwitch||blankSwitch){
            g_ComponentInfusionSlotDraft=data;
            GearEdit::ClearComponentInfusionSlots(data);
            if(mode!=InfusionMode::Conflict){
                GearEdit::ClearComponentInfusionTotals(data);
                if(g_ComponentInfusionTotalsDraft){
                    for(const char* key:{"infusion_totals","infusion_summary_present","infusion_ar_total","infusion_stat_totals"})
                        if(g_ComponentInfusionTotalsDraft->contains(key))data[key]=g_ComponentInfusionTotalsDraft->at(key);
                }else{
                    if(blankSwitch)total={true,true,0,{}};
                    data["infusion_summary_present"]=true;data["infusion_ar_total"]=total.agonyResistance;
                    data["infusion_stat_totals"]=total.stats;
                }
            }
            ImGui::CloseCurrentPopup();ImGui::EndPopup();
            return false;
        }
        if(action==UI::EditAction::Cancel)ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if(mode==InfusionMode::Slots){
        ImGui::TextDisabled("Calculated from this terrestrial component only; aquatic upgrades belong to Aquatic.");
        RenderSlotInfusionSummaries(projection);
        if(g_ComponentInfusionTotalsDraft&&ImGui::CollapsingHeader("Previous aggregate targets (unsaved reference)")){
            SavedBuild previous;
            if(ComponentInfusionProjection(*g_ComponentInfusionTotalsDraft,previous)){
                ForgetSlotInfusions(previous);
                ImGui::PushID("previous_targets");RenderInfusionTotals(GetSavedInfusionSummary(previous));ImGui::PopID();
            }
        }
    }else if(mode==InfusionMode::Totals){
        const auto total=GetSavedInfusionSummary(projection);
        std::function<void(const InfusionSummary&)> update;
        if(total.complete)update=[&](const InfusionSummary& next){
            GearEdit::ClearComponentInfusionTotals(data);
            data["infusion_summary_present"]=true;data["infusion_ar_total"]=next.agonyResistance;
            data["infusion_stat_totals"]=next.stats;
        };
        if(!total.complete&&RenderActionButton("Replace with blank manual totals..."))
            ImGui::OpenPopup("##component_manual_targets");
        if(UI::BeginConfirmationModal("##component_manual_targets","Start manual totals")){
            ImGui::TextWrapped("Imported amounts cannot be verified. Starting blank replaces them on Save.");
            const auto action=UI::SaveCancel("infusion_manual_targets",true,"Start manual totals");
            if(action==UI::EditAction::Save){
                GearEdit::ClearComponentInfusionTotals(data);data["infusion_summary_present"]=true;
                data["infusion_ar_total"]=0;data["infusion_stat_totals"]=ComponentJson::object();
                ImGui::CloseCurrentPopup();ImGui::EndPopup();
                return false;
            }
            if(action==UI::EditAction::Cancel)ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        RenderInfusionTotals(total,update);
        if(!projection.infusion_totals.empty())ImGui::TextDisabled("Imported aggregate recommendations; editing converts to numeric targets.");
    }
    return mode==InfusionMode::Slots;
}

static void RenderComponentNativeEditor(const std::string& kind,
                                        const std::string& id,
                                        ComponentJson& data) {
    if (!data.is_object()) data = ComponentJson::object();
    DemandComponentItemMetadata(kind,data);
    std::string profession = ComponentNativeProfession(kind, id, data);
    if (kind == "skills") {
        using namespace AlterEgo;
        const auto owner=g_ComponentSkillOwners.find(id);
        const bool conflictingOwner=g_ComponentEditorMode=="edit"&&owner!=g_ComponentSkillOwners.end()&&
            (owner->second.conflict||owner->second.incomplete);
        const auto fixed=ComponentNativeProfession(kind,id,g_ComponentEditorBaseline);
        const auto inferred=Composable::InferSkillsProfession(data,GW2API::CachedSkillProfessions);
        if(!conflictingOwner&&!data.contains("profession")){
            const auto resolved=!fixed.empty()?fixed:inferred.profession;
            if(!resolved.empty()){profession=resolved;data["profession"]=resolved;}
        }
        const bool editable=fixed.empty()&&(inferred.profession.empty()||inferred.profession!=profession);
        if(conflictingOwner)ImGui::TextWrapped("Conflicting or unknown Loadout ownership. Review the affected Loadouts first.");
        if(editable)RenderComponentProfessionChoice(profession,[&](const std::string& choice){
            if(profession!=choice)data.erase("skills_elite_id");
            profession=choice;data["profession"]=choice;
        },true);
        RenderComponentSkillSpecialization(data,profession);
        if(Composable::InferSkillsProfession(data,GW2API::CachedSkillProfessions,profession).conflict)
            ImGui::TextWrapped("Recorded skills disagree with the selected profession. Review the skill selections.");
        if(!profession.empty())AlterEgo::GW2API::FetchProfessionPaletteAsync(profession);
        if (!profession.empty() &&
            AlterEgo::GW2API::GetProfessionSkillIds(profession).empty()) {
            ImGui::SameLine();
            if (RenderActionButton("Fetch skill options##component"))
                AlterEgo::GW2API::FetchProfessionInfoAsync(profession,true);
        }
    }
    if (kind == "base_build") {
        const auto fixed=ComponentNativeProfession(kind,id,g_ComponentEditorBaseline);
        const bool referenced=(g_ComponentEditorMode=="edit"||g_ComponentEditorMode=="copy_for_loadout")&&
            !id.empty()&&ComponentUIUsage(ComponentUISnapshot(),kind,id)>0;
        if(fixed.empty()&&!referenced&&(!data.contains("specializations")||data.at("specializations").empty())){
            RenderComponentProfessionChoice(profession,[&](const std::string& choice){profession=choice;data["profession"]=choice;});
        }else RenderComponentProfessionLabel(profession,ComponentUIElite(kind,data));
        if(profession.empty())ImGui::TextDisabled("Profession unresolved; recorded fields retained.");
        ComponentNativeSpecializations(data,profession);
    } else if (AlterEgo::Composable::IsCompanionKind(kind)) {
        RenderComponentProfessionLabel(profession,ComponentUIElite(kind,data));
        if(kind=="legends"){
            const auto qualification=ComponentUILegendQualification(data);
            if(qualification.conflict)ImGui::TextDisabled("Conflicting stance requirements");
            else if(!qualification.required)ImGui::TextDisabled("Stance specialization unresolved");
            else if(!qualification.required->empty())ImGui::TextDisabled("Requires %s",qualification.required->c_str());
            else ImGui::TextDisabled("Compatible with all Revenant specializations");
        }
        if(kind=="legends"){
            std::vector<std::optional<uint32_t>> ownerThirds;
            const auto ownerSlots=AlterEgo::SkillEdit::JsonCompanionSlots(data.value("legend_codes",ComponentJson::array()),255);
            for(const auto& specs:ComponentUIStanceOwnerSpecs(kind,id))ownerThirds.push_back(QualifiedStanceOwnerThird(specs,ownerSlots));
            const auto configuration=[&](size_t env,size_t position){
                if(AlterEgo::SkillEdit::UnresolvedStanceEnvironments(data)&(1u<<env)){
                    ImGui::TextDisabled("Configuration unresolved; previous context retained.");
                    RenderConfigureStanceBar(data,env,position,ownerThirds);
                    return;
                }
                if(position==0){
                    ImGui::TextDisabled("Recorded template skills");
                    ComponentNativeSkillBar(data,env?"aquatic_skills":"skills","Revenant",{},false,false);
                    RenderConfigureStanceBar(data,env,0,ownerThirds);
                    RenderRecordedStanceUtilityActions(data,env,false,ownerThirds);
                }else if(RenderManualSecondStanceBar(data,env,ICON_SIZE)){
                    RenderRecordedStanceUtilityActions(data,env,true,ownerThirds);
                }else if(const auto inactive=AlterEgo::SkillEdit::ReadInactivePalettes(data);inactive&&AlterEgo::HasInactivePaletteGroup(*inactive,env)){
                    RenderInactiveRevenantOrder(*inactive,AlterEgo::SkillEdit::ReadInactiveLegendContext(data),ICON_SIZE,std::nullopt,env);
                    RenderRecordedStanceUtilityActions(data,env,true,ownerThirds);
                }else{
                    ImGui::TextDisabled("Skill configuration not recorded");
                    RenderConfigureStanceBar(data,env,1,ownerThirds);
                }
            };
            const auto third=!ownerThirds.empty()&&ownerThirds.front()&&std::all_of(ownerThirds.begin(),ownerThirds.end(),
                [&](const auto& value){return value==ownerThirds.front();})?ownerThirds.front():std::nullopt;
            if(third){
                auto slots=ownerSlots;
                if(const auto changed=RenderProfessionPairSection(true,slots,true,ComponentUIEliteContexts(kind,id),configuration)){
                    auto pairs=data.value("legend_codes",ComponentJson::array());
                    for(size_t i=0;i<4;++i)if(changed&(1u<<i))AlterEgo::SkillEdit::SetCompanionPayloadSlot(pairs,i,slots.values[i]);
                    if(!AlterEgo::SkillEdit::TransitionStanceContext(data,pairs,*third,*third)&&APIDefs)
                        APIDefs->GUI_SendAlert("Stance context could not be preserved; draft unchanged.");
                }
            }else if(AlterEgo::Composable::HasRecordedStanceSkills(data)||data.contains("rev_stance_archive")||data.contains("rev_unresolved")){
                auto slots=ownerSlots;RenderProfessionPairSection(true,slots,false,{},configuration);
                ImGui::TextDisabled("A verified common owner context is required for recorded stance changes.");
            }else ComponentNativeProfessionPair(data,"legend_codes",AlterEgo::Composable::kStancesLabel,true,true,ComponentUIEliteContexts(kind,id),configuration);
            if(data.contains("inactive_rev_skills")&&!AlterEgo::SkillEdit::ReadInactivePalettes(data))
                ImGui::TextDisabled("Unrecognized inactive utility order; retained");
        }else ComponentNativeProfessionPair(data,AlterEgo::Composable::CompanionField(kind),"Pets",false,true,ComponentUIEliteContexts(kind,id));
    } else if (kind == "skills") {
        if (profession.empty())
            ImGui::TextDisabled("Choose the profession to enable its skill choices.");
        if(profession=="Revenant")
            ImGui::TextDisabled("Skills are determined by Stances; recorded selections are read-only.");
        const auto elite=AlterEgo::Composable::StoredSkillsElite(data);
        const bool qualified=elite&&(!*elite||ComponentUIElite("skills",data));
        if(!qualified)ImGui::TextDisabled("Choose a verified specialization to edit skills.");
        const auto specs=AlterEgo::SkillEdit::EligibleEliteIds(qualified?elite:std::nullopt);
        ComponentNativeSkillBar(data, "skills",
                                qualified?profession:std::string{}, specs, false);
        ComponentNativeSkillBar(data, "aquatic_skills",
                                qualified?profession:std::string{}, specs, false);
        if(const auto inactive=AlterEgo::SkillEdit::ReadInactivePalettes(data))
            RenderInactiveRevenantOrder(*inactive,AlterEgo::SkillEdit::ReadInactiveLegendContext(data),ICON_SIZE);
        else if(data.contains("inactive_rev_skills"))ImGui::TextDisabled("Unrecognized inactive utility order; retained");
    } else if (kind == "relic") {
        bool open=false;
        const bool valid=ComponentCatalogFieldsValid(data,"relic_id","relic_name");
        RenderComponentGearCards(kind,data,{},[&](const std::string&){
            if(valid){open=true;g_ComponentCatalogSearch.clear();}
        },[&](const std::string&){
            RenderComponentCatalogContext(data,"relic_id","relic_name","relic");
        },{});
        if(open)ImGui::OpenPopup("Choose relic##component_relic");
        if(ImGui::IsPopupOpen("Choose relic##component_relic")){
            const auto display=ImGui::GetIO().DisplaySize;
            ImGui::SetNextWindowSize(ImVec2(std::min(360.f,std::max(1.f,display.x-24.f)),std::min(380.f,std::max(1.f,display.y-24.f))),ImGuiCond_Appearing);
        }
        if(ImGui::BeginPopup("Choose relic##component_relic")){
            RenderComponentCatalogPicker(data,"relic_id","relic_name","relic",g_ComponentCatalogSearch,true);
            ImGui::EndPopup();
        }
        if(!valid)ImGui::TextDisabled("Unrecognized imported relic; retained.");
        if (ImGui::TreeNode("##advanced_relic", "Advanced recovery")) {
            ComponentNativeNumber(data, "relic_id", "Relic item ID");
            ComponentNativeText(data, "relic_name", "Relic name");
            ImGui::TreePop();
        }
    } else {
        if(kind=="runes"&&(data.contains("rune_id")||data.contains("rune_name"))&&
           ImGui::TreeNode("##legacy_rune","Legacy shared rune (positions unverified)")){
            ComponentNativeCatalogChoice(data,"rune_id","rune_name","runes");
            if(ImGui::TreeNode("##shared_rune_advanced","Advanced recovery")){
                ComponentNativeNumber(data,"rune_id","Shared rune ID");
                ComponentNativeText(data,"rune_name","Shared rune name");
                ImGui::TreePop();
            }
            ImGui::TreePop();
        }
        if(kind!="infusions"||ComponentNativeInfusionRequirements(data))
            ComponentNativeGear(data,kind,profession);
    }
}
