#include "LoadoutGearEditor.h"
#include "LibraryEditorPresentation.h"
#include "LibraryDraft.h"
#include "LibraryView.h"
#include "UIControls.h"
#include "AddonShared.h"
#include "GW2API.h"
#include "IconManager.h"
#include "GearEditCore.h"
#include "EquipmentChoiceCore.h"
#include "EquipmentLayout.h"
#include "ItemPresentation.h"
#include "TooltipCore.h"
#include "InfusionTotalsView.h"
#include "ChatLink.h"
#include "imgui_internal.h"
#include <algorithm>
#include <cstring>
#include <cstdio>

namespace AlterEgo::LibraryView {
static void MarkEditDirty(){LibraryRuntime::Draft().MarkDirty();}
static bool GearDraftDirty(){return LibraryRuntime::Draft().GearDirty();}
// Open the gear customize dialog for a specific slot
static void OpenGearDialog(const std::string& buildId, const std::string& slot,
                           const AlterEgo::BuildGearSlot& current,const ImRect& anchor) {
    if(!AlterEgo::LibraryRuntime::Draft().mode||AlterEgo::LibraryRuntime::Draft().draft.id!=buildId||GearSlotBlocked(AlterEgo::LibraryRuntime::Draft().draft,slot))return;
    auto& owner=AlterEgo::LibraryRuntime::Draft();
    if(owner.gearDialogOpen&&owner.gearDialogSlot==slot)return;
    if(EditorNavigationSaving()||owner.draftRevision!=AlterEgo::GW2API::GetBuildLibraryRevision()){
        if(APIDefs)APIDefs->GUI_SendAlert("Finish the pending save or reopen the changed Loadout first.");return;
    }
    if(owner.gearDialogOpen){
        if(owner.gearSwitchSlot.empty()&&!ImGui::GetTopMostPopupModal()){
            owner.gearSwitchSlot=slot;owner.gearSwitchRequested=true;
            AlterEgo::UI::RequestDraftFlyout(owner.gearSwitchFlyout,anchor);
        }
        return;
    }
    owner.gearSwitchSlot.clear();owner.gearSwitchRequested=false;
    AlterEgo::UI::RequestDraftFlyout(owner.gearFlyout,anchor);
    owner.gearDialogDraft=owner.draft;
    owner.gearDialogBaseline=AlterEgo::GW2API::EditorBuildSnapshot(owner.gearDialogDraft);
    owner.gearDialogInsertedSlot=!owner.gearDialogDraft.gear.count(slot);
    owner.gearDialogDirty=false;
    AlterEgo::LibraryRuntime::Draft().gearDialogOpen = true;
    AlterEgo::LibraryRuntime::Draft().gearDialogSlot = slot;
    AlterEgo::LibraryRuntime::Draft().gearExactItemCandidate=current.item_id;
    AlterEgo::LibraryRuntime::Draft().gearDialogBuildId = buildId;
    AlterEgo::LibraryRuntime::Draft().gearExactInfusionId = current.infusion_ids.empty()
        ? 0 : current.infusion_ids.front();
    memset(AlterEgo::LibraryRuntime::Draft().gearStatSearch, 0, sizeof(AlterEgo::LibraryRuntime::Draft().gearStatSearch));
}



static bool GearCanPaste(const AlterEgo::SavedBuild& b,const std::string& slot,const GearClipboard& c) {
    if (!c.valid || GearSlotBlocked(b,slot)) return false;
    // These deliberate identity edits use field adapters, not whole-slot paste.
    if(c.field==GearCopyField::WeaponType||c.field==GearCopyField::ExactItem)return false;
    if (c.field == GearCopyField::Relic) return slot == "Relic";
    if (!IsArmorSlot(slot) && !IsTrinketSlot(slot) && !IsWeaponSlot(slot)) return false;
    if (c.field == GearCopyField::Stats) return !IsWeaponSlot(slot) || GearSigilCapacity(b,slot) > 0;
    if (c.field == GearCopyField::Infusions) return AlterEgo::GetInfusionMode(b)==AlterEgo::InfusionMode::Slots && GearInfusionCapacity(b,slot) > 0 &&
        (!IsWeaponSlot(slot) || GearSigilCapacity(b,slot) > 0);
    if (c.field == GearCopyField::Upgrade)
        return (IsArmorSlot(c.slot) && IsArmorSlot(slot)) ||
            (IsWeaponSlot(c.slot) && GearSigilCapacity(b,slot) > 0);
    if (!GearSameGroup(slot,c.slot)) return false;
    if (!IsWeaponSlot(slot) || GearSigilCapacity(b,slot) > 0) return true;
    if (c.data.weapon_type.empty()) return false;
    const auto weapons = AlterEgo::GW2API::GetProfessionWeapons(b.profession);
    if (!weapons) return false;
    using namespace AlterEgo::EquipmentChoice;
    const auto family=CanonicalWeaponType(c.data.weapon_type);
    return std::any_of(weapons->begin(),weapons->end(),[&](const auto& entry){
        return CanonicalWeaponType(entry.first)==family&&WeaponTypeEligible(
            slot,entry.first,entry.second.mainhand,entry.second.offhand,entry.second.two_handed);
    });
}
static void ExpandSharedRune(AlterEgo::SavedBuild& b) {
    if (!b.rune_id && b.rune_name.empty()) return;
    bool explicitRunes = false;
    for (const auto& entry : b.gear)
        if (IsArmorSlot(entry.first) && (entry.second.rune_id || !entry.second.rune.empty()))
            explicitRunes = true;
    if (!explicitRunes) for (auto& entry : b.gear) if (IsArmorSlot(entry.first)) {
        entry.second.rune = b.rune_name; entry.second.rune_id = b.rune_id;
    }
    b.rune_id = 0; b.rune_name.clear();
}
static void MarkGearEditDirty(const AlterEgo::SavedBuild& b) {
    if(&b==&AlterEgo::LibraryRuntime::Draft().gearDialogDraft)AlterEgo::LibraryRuntime::Draft().gearDialogDirty=true;
    else MarkEditDirty();
}
static void ApplyGearClipboard(AlterEgo::SavedBuild& b,const std::string& slot,const GearClipboard& c,bool groupCopy=false) {
    if (!GearCanPaste(b,slot,c)) return;
    if (c.field == GearCopyField::Relic) {
        b.relic_id = c.relicId; b.relic_name = c.relicName;
        auto it = b.gear.find("Relic");
        if (it != b.gear.end()) it->second.item_id = c.relicId;
        MarkGearEditDirty(b); return;
    }
    if ((c.field == GearCopyField::All || c.field == GearCopyField::Upgrade) && IsArmorSlot(slot))
        ExpandSharedRune(b);
    auto& dest = b.gear[slot]; dest.slot = slot;
    if (c.field == GearCopyField::All && IsWeaponSlot(slot) && dest.weapon_type.empty()) {
        dest.weapon_type = c.data.weapon_type;
        dest.item_id = 0;
        if (IsMainhandSlot(slot) && IsWeaponTwoHanded(b.profession,dest.weapon_type)) {
            b.gear.erase(slot == "WeaponA1" ? "WeaponA2" : "WeaponB2");
        }
    }
    if (c.field == GearCopyField::All || c.field == GearCopyField::Stats) {
        AlterEgo::GearEdit::CopyStats(dest,c.data);
    }
    if (c.field == GearCopyField::All || c.field == GearCopyField::Upgrade) {
        if (IsArmorSlot(slot)) AlterEgo::GearEdit::CopyRune(dest,c.data);
        if (IsWeaponSlot(slot)) AlterEgo::GearEdit::CopySigils(dest,c.data,GearSigilCapacity(b,slot));
    }
    if ((c.field == GearCopyField::All || c.field == GearCopyField::Infusions) &&
        AlterEgo::GetInfusionMode(b)==AlterEgo::InfusionMode::Slots) {
        bool capacityVerified=false;
        const int capacity=GearInfusionCapacity(b,slot,&capacityVerified);
        if(capacity>0){
            if(groupCopy)AlterEgo::GearEdit::CopyInfusionGroupSlot(dest,c.data,{capacity,capacityVerified});
            else AlterEgo::GearEdit::CopyInfusions(dest,c.data,capacity,capacityVerified);
        }
    }
    MarkGearEditDirty(b);
}
static void ClearGearSlot(AlterEgo::SavedBuild& b,const std::string& slot,GearCopyField field) {
    if(GearSlotBlocked(b,slot))return;
    if (slot == "Relic") { b.relic_id = 0; b.relic_name.clear(); b.gear.erase(slot); MarkGearEditDirty(b); return; }
    if (IsArmorSlot(slot) && (field == GearCopyField::All || field == GearCopyField::Upgrade)) ExpandSharedRune(b);
    auto it = b.gear.find(slot);
    if (it == b.gear.end()) return;
    if (field == GearCopyField::All) {
        // Do not invalidate a pending child draft through an outside clear.
        if (&b!=&AlterEgo::LibraryRuntime::Draft().gearDialogDraft && AlterEgo::LibraryRuntime::Draft().gearDialogOpen && AlterEgo::LibraryRuntime::Draft().gearDialogBuildId == b.id)return;
        b.gear.erase(it);
    } else {
        auto& item = it->second;
        if (field == GearCopyField::Stats) { item.stat_id = 0; item.stat_name.clear(); }
        if (field == GearCopyField::Upgrade) {
            item.rune_id = item.sigil_id = item.sigil2_id = 0;
            item.rune.clear(); item.sigil.clear(); item.sigil2.clear();
        }
        if (field == GearCopyField::Infusions && AlterEgo::GetInfusionMode(b)==AlterEgo::InfusionMode::Slots) {
            AlterEgo::GearEdit::ClearInfusions(item);
        }
    }
    MarkGearEditDirty(b);
}
static GearClipboard CaptureGearClipboard(const AlterEgo::SavedBuild& b,const std::string& slot,GearCopyField field) {
    GearClipboard c; c.valid = true; c.slot = slot; c.field = field;
    auto it = b.gear.find(slot); if (it != b.gear.end()) c.data = it->second;
    if (IsArmorSlot(slot) && c.data.rune.empty() && !c.data.rune_id) {
        bool any = false;
        for (const auto& entry : b.gear) if (IsArmorSlot(entry.first) &&
            (entry.second.rune_id || !entry.second.rune.empty())) any = true;
        if (!any) { c.data.rune = b.rune_name; c.data.rune_id = b.rune_id; }
    }
    c.relicId = b.relic_id; c.relicName = b.relic_name;
    if(field==GearCopyField::Infusions)
        c.valid=AlterEgo::GearEdit::HasInfusionRequirements(c.data);
    return c;
}
static bool GearInfusionGroupEligible(const AlterEgo::SavedBuild& b,const std::string& slot,const GearClipboard& c,const std::string& group){
    if(slot==c.slot||!GearGroupIncludes(group,slot)||!GearCanPaste(b,slot,c))return false;
    const auto it=b.gear.find(slot);if(it==b.gear.end())return false;
    bool verified=false;const int limit=GearInfusionCapacity(b,slot,&verified);
    return AlterEgo::GearEdit::InfusionGroupTargetCount(it->second,c.data,{limit,verified})>0;
}
static bool GearInfusionGroupAvailable(const AlterEgo::SavedBuild& b,const GearClipboard& c,const std::string& group){
    for(const auto& slot:AlterEgo::GearEdit::BulkSlots(b.gear))if(GearInfusionGroupEligible(b,slot,c,group))return true;
    return false;
}
static void CopyGearToGroup(AlterEgo::SavedBuild& b,const GearClipboard& c,const std::string& group) {
    // Terrestrial planning may populate armor/trinkets; optional aquatic
    // slots participate only when they already have recorded equipment.
    std::vector<std::string> slots;
    for (const auto& s : AlterEgo::GearEdit::BulkSlots(b.gear)) {
        if ((c.field == GearCopyField::Infusions || IsWeaponSlot(s)) &&
            !b.gear.count(s)) continue;
        if (IsWeaponSlot(s) && GearSigilCapacity(b,s) == 0) continue;
        if(c.field==GearCopyField::Infusions){
            if(GearInfusionGroupEligible(b,s,c,group))slots.push_back(s);
        }else if(s!=c.slot&&GearGroupIncludes(group,s))slots.push_back(s);
    }
    for (const auto& slot : slots) ApplyGearClipboard(b,slot,c,true);
}
static void CopySingleUpgradeToGroup(AlterEgo::SavedBuild& b,const GearClipboard& clip,size_t index){
    const bool armor=IsArmorSlot(clip.slot);
    if(armor)ExpandSharedRune(b);
    for(const auto& slot:AlterEgo::GearEdit::BulkSlots(b.gear)){
        if(slot==clip.slot||!GearSameGroup(slot,clip.slot)||GearSlotBlocked(b,slot))continue;
        if(!armor&&!b.gear.count(slot))continue;
        const int capacity=armor?1:GearSigilCapacity(b,slot);
        if(capacity<=static_cast<int>(index))continue;
        auto& dest=b.gear[slot];dest.slot=slot;
        if(AlterEgo::GearEdit::CopyUpgradePosition(dest,clip.data,armor,index,capacity))MarkGearEditDirty(b);
    }
}
static void CopyWeaponSetSigils(AlterEgo::SavedBuild& b,const std::string& source) {
    if (!IsWeaponSlot(source)||AlterEgo::EquipmentChoice::IsAquaticWeaponSlot(source)) return;
    const std::string from = source.substr(0,7), to = from == "WeaponA" ? "WeaponB" : "WeaponA";
    std::vector<std::pair<uint32_t,std::string>> pattern;
    for (const auto& suffix : {"1","2"}) {
        const auto slot = from + suffix;
        auto it = b.gear.find(slot);
        if (it == b.gear.end() || !GearSigilCapacity(b,slot)) continue;
        const auto& s = it->second;
        pattern.push_back({s.sigil_id,s.sigil});
        if (GearSigilCapacity(b,slot) == 2) pattern.push_back({s.sigil2_id,s.sigil2});
    }
    if (pattern.empty()) return;
    size_t index = 0;
    for (const auto& suffix : {"1","2"}) {
        const auto slot = to + suffix;
        const int capacity = GearSigilCapacity(b,slot);
        if (!capacity) continue;
        auto& s = b.gear.at(slot);
        auto first = pattern[index++ % pattern.size()];
        s.sigil_id = first.first; s.sigil = first.second;
        s.sigil2_id = 0; s.sigil2.clear();
        if (capacity == 2) {
            auto second = pattern[index++ % pattern.size()];
            s.sigil2_id = second.first; s.sigil2 = second.second;
        }
    }
    MarkGearEditDirty(b);
}
static void RenderGearEditContext(AlterEgo::SavedBuild& b,const std::string& slot,bool& clearAfter) {
    const auto anchor=AlterEgo::UI::LastItemRect();
    if (!ImGui::BeginPopupContextItem("##gear_edit_context")) return;
    const bool relic = slot == "Relic";
    const auto saved=b.gear.find(slot);
    const bool entities=RenderSavedGearEntityMenu(saved!=b.gear.end()?&saved->second:nullptr,
        relic,b.relic_id,b.relic_name,true);
    {
    AlterEgo::UI::MenuSection config("configuration",entities?"Configuration":nullptr,entities);
    auto capture = [&](GearCopyField field) { return CaptureGearClipboard(b,slot,field); };
    if (AlterEgo::UI::MenuAction("Edit",AlterEgo::UI::MenuIcon::Edit)) {
        auto c = capture(GearCopyField::All); c.data.slot = slot;
        OpenGearDialog(b.id,slot,c.data,anchor);
    }
    if (AlterEgo::UI::BeginActionMenu("Copy",AlterEgo::UI::MenuIcon::Copy)) {
        if (ImGui::MenuItem(relic ? "Relic" : "Configuration")) Clipboard() = capture(relic ? GearCopyField::Relic : GearCopyField::All);
        if (!relic) {
            if (ImGui::MenuItem("Stats")) Clipboard() = capture(GearCopyField::Stats);
            if ((IsArmorSlot(slot) || IsWeaponSlot(slot)) && ImGui::MenuItem("Rune / Sigils")) Clipboard() = capture(GearCopyField::Upgrade);
            if (GearInfusionCapacity(b,slot) && ImGui::MenuItem("Infusions")) Clipboard() = capture(GearCopyField::Infusions);
        }
        ImGui::EndMenu();
    }
    if (AlterEgo::UI::MenuAction("Paste",AlterEgo::UI::MenuIcon::Paste,GearCanPaste(b,slot,Clipboard())))
        ApplyGearClipboard(b,slot,Clipboard());
    if (!relic) {
        if (AlterEgo::UI::BeginActionMenu("Copy to all slots",AlterEgo::UI::MenuIcon::Copy)) {
            const std::string group = IsArmorSlot(slot) ? "Armor" : IsWeaponSlot(slot) ? "Weapons" : "Trinkets";
            if (ImGui::MenuItem("Configuration")) CopyGearToGroup(b,capture(GearCopyField::All),group);
            if (ImGui::MenuItem("Stats")) CopyGearToGroup(b,capture(GearCopyField::Stats),group);
            if ((IsArmorSlot(slot) || IsWeaponSlot(slot)) && ImGui::MenuItem("Rune / Sigils")) CopyGearToGroup(b,capture(GearCopyField::Upgrade),group);
            if (GearInfusionCapacity(b,slot) && ImGui::BeginMenu("Infusions")) {
                auto clip=capture(GearCopyField::Infusions);
                bool verified=false;const int limit=GearInfusionCapacity(b,slot,&verified);
                const bool canFill=verified&&saved!=b.gear.end()&&AlterEgo::GearEdit::InfusionGroupTargetCount(saved->second,clip.data,{limit,verified})>0;
                if(AlterEgo::UI::MenuAction("This item (fill slots)",AlterEgo::UI::MenuIcon::Copy,canFill,"Requires verified socket capacity and compatible recorded requirements."))
                    ApplyGearClipboard(b,slot,clip,true);
                RenderInfusionGroupActions(clip.valid,[&](const auto& group){return GearInfusionGroupAvailable(b,clip,group);},
                    [&](const auto& group){CopyGearToGroup(b,clip,group);});
                ImGui::EndMenu();
            }
            if (IsWeaponSlot(slot) && !AlterEgo::EquipmentChoice::IsAquaticWeaponSlot(slot) && ImGui::MenuItem("Sigils to other weapon set")) CopyWeaponSetSigils(b,slot);
            ImGui::EndMenu();
        }
    }
    if (AlterEgo::UI::BeginActionMenu("Clear",AlterEgo::UI::MenuIcon::Delete)) {
        if (ImGui::MenuItem(relic ? "Relic" : "Entire slot")) clearAfter = true;
        if (!relic) {
            if (ImGui::MenuItem("Stats")) ClearGearSlot(b,slot,GearCopyField::Stats);
            if ((IsArmorSlot(slot) || IsWeaponSlot(slot)) && ImGui::MenuItem("Rune / Sigils")) ClearGearSlot(b,slot,GearCopyField::Upgrade);
            if (GearInfusionCapacity(b,slot) && ImGui::MenuItem("Infusions")) ClearGearSlot(b,slot,GearCopyField::Infusions);
        }
        ImGui::EndMenu();
    }
    } // configuration ID scope
    ImGui::EndPopup();
}


void RenderGearCustomizeDialog() {
    if (!AlterEgo::LibraryRuntime::Draft().gearDialogOpen) return;
    if (!AlterEgo::LibraryRuntime::Draft().mode || AlterEgo::LibraryRuntime::Draft().gearDialogBuildId != AlterEgo::LibraryRuntime::Draft().draft.id) {
        AlterEgo::LibraryRuntime::Draft().gearDialogOpen = false;
        return;
    }

    namespace UI=AlterEgo::UI;
    auto& flyout=AlterEgo::LibraryRuntime::Draft().gearFlyout;
    const auto& slotName=AlterEgo::LibraryRuntime::Draft().gearDialogSlot;
    if(!UI::BeginDraftFlyout("##loadout_gear_customize",flyout,
            MeasureGearCustomizeWidth(AlterEgo::LibraryRuntime::Draft().gearDialogDraft,slotName)))return;

    // The child owns a separate equipment draft; Cancel or the window close
    // button cannot modify the parent Loadout draft.
    AlterEgo::SavedBuild* editBuild=&AlterEgo::LibraryRuntime::Draft().gearDialogDraft;
    auto commitGear = [&]() { MarkGearEditDirty(*editBuild); };

    auto& gs = editBuild->gear[AlterEgo::LibraryRuntime::Draft().gearDialogSlot];
    gs.slot = AlterEgo::LibraryRuntime::Draft().gearDialogSlot;
    bool isArmor = IsArmorSlot(AlterEgo::LibraryRuntime::Draft().gearDialogSlot);
    bool isWeapon = IsWeaponSlot(AlterEgo::LibraryRuntime::Draft().gearDialogSlot);
    bool isRelic = (AlterEgo::LibraryRuntime::Draft().gearDialogSlot == "Relic");

    UI::BeginDraftFlyoutBody("##gear_customize_body",flyout);
    {
        auto& search=AlterEgo::LibraryRuntime::Draft().gearStatSearch;
        const auto openField=[&](const char* popup){memset(search,0,sizeof(search));UI::OpenContainedPopup(popup);};
        const auto pickField=[&](const char* popup,const std::function<void()>& draw,float contentWidth=0.f,bool scroll=false){
            if(!BeginGearFieldPopup(popup,contentWidth,scroll))return;
            RenderGearPickerSearch(search);
            draw();
            UI::EndSelectionPopup();
        };
        ImGui::TextColored(ImVec4(0.7f, 0.85f, 1.0f, 1.0f), "%s", GearSlotDisplayName(AlterEgo::LibraryRuntime::Draft().gearDialogSlot));
        ImGui::Separator();

        const auto changeWeapon=[&](const std::string& next,bool twoHanded){
            const auto plan=AlterEgo::EquipmentChoice::PlanWeaponChange(AlterEgo::LibraryRuntime::Draft().gearDialogSlot,gs.weapon_type,next,twoHanded);
            if(!plan.changed)return;
            AlterEgo::GearEdit::ApplyWeaponChange(gs,next,plan);
            if(!plan.displacedOffhand.empty())editBuild->gear.erase(plan.displacedOffhand);
            const auto id=GetLegendaryWeaponId(next);
            if(id)AlterEgo::GW2API::FetchItemDetailsAsync({id});
            commitGear();
        };
        if(isWeapon){
            if(RenderGearIdentityCard("##weaponTypeArea",GearWeaponLabel(gs.weapon_type),GetLegendaryWeaponId(gs.weapon_type),ImGui::IsPopupOpen("##weapon_picker"),true,true)){
                openField("##weapon_picker");
            }
            RenderGearWeaponContext(editBuild->profession,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,gs.weapon_type,changeWeapon);
            pickField("##weapon_picker",[&]{
                AlterEgo::GW2API::FetchProfessionPaletteAsync(editBuild->profession);
                const auto weapons=AlterEgo::GW2API::GetProfessionWeapons(editBuild->profession);
                if(!weapons){RenderSpinner("Loading weapon data...");return;}
                if(ImGui::Selectable("(none)",gs.weapon_type.empty())){changeWeapon("",false);ImGui::CloseCurrentPopup();}
                RenderWeaponTypeChoices(editBuild->profession,slotName,gs.weapon_type,search,false,
                    [&](const std::string& name,const auto& wd){changeWeapon(name,wd.two_handed);FetchChosenWeaponMetadata(wd);ImGui::CloseCurrentPopup();});
            });
            ImGui::PushID(editBuild->id.c_str());ImGui::PushID(AlterEgo::LibraryRuntime::Draft().gearDialogSlot.c_str());
            RenderWeaponSkillSection(editBuild->profession,SavedWeaponReferenceTypes(*editBuild),editBuild->specializations,
                &editBuild->terrestrial_skills,&editBuild->aquatic_skills);
            ImGui::PopID();ImGui::PopID();
        }
        if(!isRelic)RenderExactGearField(AlterEgo::LibraryRuntime::Draft().gearDialogSlot,editBuild->profession,gs.weapon_type,
            gs.item_id,gs.stat_id,{},AlterEgo::LibraryRuntime::Draft().gearExactItemCandidate,[&](uint32_t next){
                if(gs.item_id!=next){gs.item_id=next;commitGear();}
            });

        if (isRelic) {
            if(RenderGearIdentityCard("##relicArea",GearCatalogFieldLabel("Relic",editBuild->relic_id,editBuild->relic_name),
                    editBuild->relic_id,ImGui::IsPopupOpen("##relic_picker"),true,true)){
                openField("##relic_picker");
            }
            const bool relicHovered=ImGui::IsItemHovered();
            if(ImGui::BeginPopupContextItem("##relic_name")){
                const auto entity=ItemMenuEntity("Relic",editBuild->relic_id,editBuild->relic_name);
                const bool entities=RenderGearEntityMenu(entity,{}, {},{}, {},true);
                auto snapshot=CaptureGearClipboard(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,GearCopyField::Relic);
                const bool recorded=snapshot.relicId||!snapshot.relicName.empty();
                const bool compatible=Clipboard().field==GearCopyField::Relic&&
                    GearCanPaste(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,Clipboard());
                AlterEgo::UI::RenderFieldConfigurationMenu(entities,recorded,compatible,recorded,
                    [&]{Clipboard()=snapshot;},
                    [&]{ApplyGearClipboard(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,Clipboard());},[]{},[&]{
                        // Keep the child slot reference alive while clearing.
                        GearClipboard empty;empty.valid=true;empty.field=GearCopyField::Relic;empty.slot="Relic";
                        ApplyGearClipboard(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,empty);
                    });
                ImGui::EndPopup();
            }
            if(relicHovered)if(auto info=AlterEgo::GW2API::GetItemInfo(editBuild->relic_id))RenderInstalledUpgradeTooltip(*info);
            pickField("##relic_picker",[&]{
                if(ImGui::Selectable("(none)")){editBuild->relic_id=0;editBuild->relic_name.clear();gs.item_id=0;commitGear();ImGui::CloseCurrentPopup();}
                RenderGearCatalogChoices("Relic",search,editBuild->relic_id,editBuild->relic_name,false,
                    [&](uint32_t id,const std::string& name){editBuild->relic_id=id;editBuild->relic_name=name;commitGear();ImGui::CloseCurrentPopup();});
            },ImGui::IsPopupOpen("##relic_picker")?MeasureGearCatalogWidth("Relic"):0.f,true);
        } else {
            if(RenderGearIdentityCard("##statArea",GearStatFieldLabel(gs.stat_id,gs.stat_name),0,ImGui::IsPopupOpen("##stats_picker"))){
                openField("##stats_picker");
            }
            if(ImGui::BeginPopupContextItem("##stat_configuration")){
                const auto info=AlterEgo::GW2API::GetItemStatInfo(gs.stat_id);
                const MenuEntity entity{"Stats",info&&!info->name.empty()?info->name:gs.stat_name,{}};
                const bool entities=RenderGearEntityMenu(entity,{}, {},{}, {},true);
                const auto snapshot=CaptureGearClipboard(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,GearCopyField::Stats);
                const bool recorded=gs.stat_id||!gs.stat_name.empty();
                const bool compatible=Clipboard().field==GearCopyField::Stats&&
                    GearCanPaste(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,Clipboard());
                const bool editable=!GearSlotBlocked(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot);
                AlterEgo::UI::RenderFieldConfigurationMenu(entities,recorded&&editable,compatible,recorded&&editable,
                    [&]{Clipboard()=snapshot;},
                    [&]{ApplyGearClipboard(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,Clipboard());},
                    [&]{if(AlterEgo::UI::MenuAction("Copy to All Compatible Slots",AlterEgo::UI::MenuIcon::Copy,recorded&&editable))
                        CopyGearToGroup(*editBuild,snapshot,isArmor?"Armor":isWeapon?"Weapons":"Trinkets");},
                    [&]{ClearGearSlot(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,GearCopyField::Stats);});
                ImGui::EndPopup();
            }

            pickField("##stats_picker",[&]{
                if(ImGui::Selectable("(none)")){gs.stat_id=0;gs.stat_name.clear();commitGear();ImGui::CloseCurrentPopup();}
                RenderGearStatChoices(search,gs.stat_id,false,[&](uint32_t id,const std::string& name){
                    gs.stat_id=id;gs.stat_name=name;commitGear();ImGui::CloseCurrentPopup();
                });
            },ImGui::IsPopupOpen("##stats_picker")?MeasureGearStatWidth():0.f,true);
            RenderSelectedItemStatDetails(gs.item_id,gs.stat_id,false);
        }

        // Each physical upgrade position has its own native picker.
        if (isArmor || isWeapon) {
            const bool known=isWeapon&&AlterEgo::EquipmentChoice::KnownPhysicalWeaponType(gs.weapon_type)&&
                AlterEgo::EquipmentChoice::WeaponEnvironmentAllowed(AlterEgo::LibraryRuntime::Draft().gearDialogSlot,gs.weapon_type);
            const bool two=known&&IsWeaponTwoHanded(editBuild->profession,gs.weapon_type);
            const int sigilCount=isWeapon?AlterEgo::GearEdit::PlanSigilPositions(AlterEgo::LibraryRuntime::Draft().gearDialogSlot,known,two,
                gs.sigil_id||!gs.sigil.empty(),gs.sigil2_id||!gs.sigil2.empty()).possible:1;
            if(isWeapon&&sigilCount<2&&(gs.sigil2_id||!gs.sigil2.empty())){
                ImGui::TextWrapped("Recorded second sigil exceeds known capacity; retained.");
                if(RenderActionButton("Clear second sigil")){gs.sigil2_id=0;gs.sigil2.clear();commitGear();}
            }

            for (int sigilIdx = 0; sigilIdx < sigilCount; sigilIdx++) {
                const char* upgradeLabel;
                const std::string* upgradeName;
                if (isArmor) {
                    upgradeLabel = "Rune";
                    upgradeName = &gs.rune;
                } else if (sigilIdx == 0) {
                    upgradeLabel = "Sigil 1";
                    upgradeName = &gs.sigil;
                } else {
                    upgradeLabel = known?"Sigil 2":"Sigil 2 (capacity unverified)";
                    upgradeName = &gs.sigil2;
                }

                const uint32_t upgradeId=isArmor?gs.rune_id:sigilIdx==1?gs.sigil2_id:gs.sigil_id;
                ImGui::PushID(sigilIdx);
                if(RenderGearIdentityCard("##upgradeArea",GearCatalogFieldLabel(upgradeLabel,upgradeId,*upgradeName),upgradeId,ImGui::IsPopupOpen("##upgrade_picker"),true,true)){
                    openField("##upgrade_picker");
                }

                const bool upgradeHovered=ImGui::IsItemHovered();
                // The two physical sigil positions own separate native popup IDs.
                if (ImGui::BeginPopupContextItem("##single_upgrade_edit")) {
                    const auto entity=ItemMenuEntity(upgradeLabel,isArmor?gs.rune_id:sigilIdx==1?gs.sigil2_id:gs.sigil_id,
                        upgradeName?*upgradeName:std::string{});
                    const bool entities=RenderGearEntityMenu(entity,{}, {},{}, {},true);
                    auto snapshot=CaptureGearClipboard(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,GearCopyField::Upgrade);
                    if(isWeapon){
                        if(sigilIdx==1){snapshot.data.sigil=gs.sigil2;snapshot.data.sigil_id=gs.sigil2_id;}
                        snapshot.data.sigil2.clear();snapshot.data.sigil2_id=0;
                    }
                    const bool recorded=isArmor?(snapshot.data.rune_id||!snapshot.data.rune.empty()):
                        (snapshot.data.sigil_id||!snapshot.data.sigil.empty());
                    const bool editable=!GearSlotBlocked(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot);
                    const bool compatible=editable&&Clipboard().valid&&
                        Clipboard().field==GearCopyField::Upgrade&&
                        GearSameGroup(Clipboard().slot,AlterEgo::LibraryRuntime::Draft().gearDialogSlot);
                    AlterEgo::UI::RenderFieldConfigurationMenu(entities,recorded&&editable,compatible,recorded&&editable,
                        [&]{Clipboard()=snapshot;},[&]{
                            if(isArmor){
                                ExpandSharedRune(*editBuild);
                                gs.rune=Clipboard().data.rune;gs.rune_id=Clipboard().data.rune_id;
                            }else if(sigilIdx==1){
                                gs.sigil2=Clipboard().data.sigil;gs.sigil2_id=Clipboard().data.sigil_id;
                            }else{
                                gs.sigil=Clipboard().data.sigil;gs.sigil_id=Clipboard().data.sigil_id;
                            }
                            commitGear();
                        },[&]{
                            if(AlterEgo::UI::MenuAction("Copy to All Compatible Slots",AlterEgo::UI::MenuIcon::Copy,recorded&&editable))
                                CopySingleUpgradeToGroup(*editBuild,snapshot,static_cast<size_t>(sigilIdx));
                        },[&]{
                            if(isArmor){ExpandSharedRune(*editBuild);gs.rune.clear();gs.rune_id=0;}
                            else if(sigilIdx==1){gs.sigil2.clear();gs.sigil2_id=0;}
                            else{gs.sigil.clear();gs.sigil_id=0;}
                            commitGear();
                        });
                    ImGui::EndPopup();
                }
                if(upgradeHovered)if(auto info=AlterEgo::GW2API::GetItemInfo(upgradeId))RenderInstalledUpgradeTooltip(*info);
                pickField("##upgrade_picker",[&]{
                    const auto assign=[&](uint32_t id,const std::string& name){
                        if(isArmor){ExpandSharedRune(*editBuild);gs.rune_id=id;gs.rune=name;}
                        else if(sigilIdx==1){gs.sigil2_id=id;gs.sigil2=name;}
                        else{gs.sigil_id=id;gs.sigil=name;}
                        commitGear();ImGui::CloseCurrentPopup();
                    };
                    if(ImGui::Selectable("(none)"))assign(0,"");
                    RenderGearCatalogChoices(isArmor?"Rune":"Sigil",search,upgradeId,*upgradeName,false,assign);
                },ImGui::IsPopupOpen("##upgrade_picker")?MeasureGearCatalogWidth(isArmor?"Rune":"Sigil"):0.f,true);
                ImGui::PopID();
            }
        }

        // Infusion requirements are per physical equipment slot. Captured
        // infusions remain exact by default; newly added requirements default
        // to a stat and leave the exact ID empty.
        if (!isRelic && AlterEgo::LibraryRuntime::Draft().gearDialogSlot != "Amulet" &&
            AlterEgo::GetInfusionMode(*editBuild)==AlterEgo::InfusionMode::Slots) {
            ImGui::Spacing();
            ImGui::TextUnformatted("Infusions");
            for(size_t i=0;i<AlterEgo::GearEdit::InfusionPositionCount(gs);++i){
                const auto req=AlterEgo::GearEdit::InfusionPositionAt(gs,i);
                const auto& attr=req.attribute;const auto id=req.exactId;
                const auto item=id?AlterEgo::GW2API::GetItemInfo(id):nullptr;
                const auto label="Slot "+std::to_string(i+1)+": "+InfusionPositionLabel(req);
                ImGui::PushID(static_cast<int>(i));
                if(RenderInfusionPositionSelect(label,ImGui::IsPopupOpen("##infusion_picker"),req)){
                    AlterEgo::LibraryRuntime::Draft().gearExactInfusionId = id;
                    openField("##infusion_picker");
                }
                bool removeInfusion = false;
                if (ImGui::BeginPopupContextItem("##single_infusion_edit")) {
                    bool verified=false;
                    const int limit=GearInfusionCapacity(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,&verified);
                    removeInfusion=RenderInfusionPositionMenu(gs,i,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,{limit,verified},commitGear,
                        [&](const auto& snapshot,const auto& group){return GearInfusionGroupAvailable(*editBuild,snapshot,group);},
                        [&](const auto& snapshot,const auto& group){CopyGearToGroup(*editBuild,snapshot,group);});
                    ImGui::EndPopup();
                }
                const bool clickedRemove=RenderInfusionRemoveButton();
                if(!clickedRemove&&!removeInfusion&&BeginGearFieldPopup("##infusion_picker")){
                    RenderGearPickerSearch(search);
                    RenderInfusionPositionPicker(req,AlterEgo::LibraryRuntime::Draft().gearExactInfusionId,search,[&](const auto& next){
                            if(AlterEgo::GearEdit::SetInfusionPosition(gs,i,next))commitGear();
                        });
                    UI::EndSelectionPopup();
                }
                if (clickedRemove || removeInfusion) {
                    if(AlterEgo::GearEdit::RemoveInfusion(gs,i)){
                        commitGear();
                    }
                    ImGui::PopID();
                    break;
                }
                ImGui::PopID();
            }
            bool socketCountVerified=false;
            const int maxSlots = GearInfusionCapacity(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,&socketCountVerified);
            if(maxSlots>0&&!socketCountVerified)ImGui::TextDisabled("Socket capacity unverified (maximum %d).",maxSlots);
            if(AlterEgo::GearEdit::InfusionPositionCount(gs)>static_cast<size_t>(maxSlots))ImGui::TextDisabled("Recorded requirements exceed capacity; retained.");
            if (AlterEgo::GearEdit::InfusionPositionCount(gs)<static_cast<size_t>(maxSlots)&&
                RenderActionButton("+ Add infusion")&&AlterEgo::GearEdit::AddInfusionPosition(gs,maxSlots)) {
                commitGear();
            }
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        // Visible bulk buttons and context menus share the same operations.
        if (gs.stat_id != 0 && IsArmorSlot(AlterEgo::LibraryRuntime::Draft().gearDialogSlot) &&
            RenderActionButton("Apply Stat to All Armor"))
            CopyGearToGroup(*editBuild,CaptureGearClipboard(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,GearCopyField::Stats),"Armor");
        if (IsArmorSlot(AlterEgo::LibraryRuntime::Draft().gearDialogSlot) && (!gs.rune.empty()||gs.rune_id) &&
            RenderActionButton("Apply Rune to All Armor"))
            CopyGearToGroup(*editBuild,CaptureGearClipboard(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,GearCopyField::Upgrade),"Armor");
        if ((gs.stat_id||!gs.stat_name.empty())&&isWeapon&&RenderActionButton("Apply Stat to All Weapons"))
            CopyGearToGroup(*editBuild,CaptureGearClipboard(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,GearCopyField::Stats),"Weapons");
        if ((gs.stat_id||!gs.stat_name.empty()) && IsTrinketSlot(AlterEgo::LibraryRuntime::Draft().gearDialogSlot) &&
            RenderActionButton("Apply Stat to All Trinkets"))
            CopyGearToGroup(*editBuild,CaptureGearClipboard(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,GearCopyField::Stats),"Trinkets");

    }
    UI::EndDraftFlyoutBody(flyout);
    auto& owner=AlterEgo::LibraryRuntime::Draft();
    const bool dirty=GearDraftDirty();
    const auto action=AlterEgo::UI::SaveCancel("gear_customize",dirty,"Apply","No equipment changes to apply.");
    std::string nextSlot;
    if(action==AlterEgo::UI::EditAction::Save){
        AlterEgo::GearEdit::ApplyEquipmentDraft(owner.draft,owner.GearResult());
        MarkEditDirty();
        owner.gearDialogOpen=false;owner.gearSwitchSlot.clear();owner.gearSwitchRequested=false;
    }else{
        const bool requested=owner.gearSwitchRequested;owner.gearSwitchRequested=false;
        bool keepEditing=false;
        const bool closing=flyout.dismissRequested||action==AlterEgo::UI::EditAction::Cancel||AlterEgo::UI::EditorEscape();
        flyout.dismissRequested=false;
        const bool pending=EditorNavigationSaving();
        if(AlterEgo::UI::DiscardRequested("Discard gear changes?",requested||closing,dirty,pending,
            "Unsaved equipment changes will be lost.",&keepEditing)){
            if(!owner.gearSwitchSlot.empty()&&(owner.draftRevision!=AlterEgo::GW2API::GetBuildLibraryRevision()||
                GearSlotBlocked(owner.draft,owner.gearSwitchSlot))){
                if(APIDefs)APIDefs->GUI_SendAlert("Equipment target is no longer available. Draft retained.");
            }else{
                nextSlot=owner.gearSwitchSlot;owner.gearDialogOpen=false;
            }
            owner.gearSwitchSlot.clear();
        }else if(keepEditing||pending)owner.gearSwitchSlot.clear();
    }
    if(!owner.gearDialogOpen)ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
    if(!nextSlot.empty()){
        AlterEgo::BuildGearSlot current;
        const auto it=owner.draft.gear.find(nextSlot);if(it!=owner.draft.gear.end())current=it->second;
        current.slot=nextSlot;OpenGearDialog(owner.draft.id,nextSlot,current,UI::DraftFlyoutAnchor(owner.gearSwitchFlyout));
    }
}


// Render a single gear slot with icon for the build gear panel
// Native component callers provide their own actions; a display projection
// never becomes an aggregate Loadout editing target.
void RenderBuildGearSlot(AlterEgo::SavedBuild& build,const char* slot,bool editable,
        const ComponentGearCardActions* component) {
    const bool disabled=GearSlotBlocked(build,slot);

    auto it = build.gear.find(slot);
    // Source builds can have an explicit, usable stat name before the item
    // details cache resolves its numeric ID. Don't show an imported trinket
    // as an empty slot just because its itemstat metadata is still loading.
    bool hasStat = it != build.gear.end() &&
        (it->second.stat_id != 0 || !it->second.stat_name.empty());
    bool hasWeaponType = (it != build.gear.end() && !it->second.weapon_type.empty());
    bool hasRelic = (strcmp(slot, "Relic") == 0 &&
                     (build.relic_id != 0 || !build.relic_name.empty() ||
                      (it != build.gear.end() && it->second.item_id != 0)));
    bool hasData = hasStat || hasWeaponType || hasRelic || (component&&component->recorded) || (it!=build.gear.end()&&it->second.item_id);
    const auto* gearSlot = it != build.gear.end() ? &it->second : nullptr;
    size_t infusionCount = 0;
    if (gearSlot) {
        for(size_t i=0;i<AlterEgo::GearEdit::InfusionPositionCount(*gearSlot);++i){
            const auto req=AlterEgo::GearEdit::InfusionPositionAt(*gearSlot,i);
            if(req.exactId||!req.attribute.empty())++infusionCount;
        }
    }

    ImGui::PushID(slot);

    // Draw icon (same size as equipment panel)
    float iconSz = ICON_SIZE;
    ImVec2 pos = ImGui::GetCursorScreenPos();
    AlterEgo::UI::EquipmentText text(pos,iconSz,ImGui::GetContentRegionAvail().x);

    // Try to render a real item icon
    uint32_t iconItemId = component&&(component->icon||component->upgradeOnly||
        (build.profession.empty()&&IsArmorSlot(slot)))?component->icon:GetGearSlotIconItemId(build, slot);
    Texture_t* tex = nullptr;
    if (iconItemId != 0) {
        // The display icon's representative item is not the saved exact item.
        // Let the existing owner retry and revalidate rather than a permanent UI latch.
        AlterEgo::GW2API::FetchItemDetailsAsync({iconItemId});
        const auto itemInfo = AlterEgo::GW2API::GetItemInfo(iconItemId);
        if (itemInfo && !itemInfo->icon_url.empty()) {
            tex = AlterEgo::IconManager::GetOrRequestIcon(iconItemId,itemInfo->icon_url);
        }
    }

    if (tex && tex->Resource) {
        // Render real icon with legendary border (drawn on the icon edge, not outside it,
        // so a flush-left layout doesn't clip the border pixel)
        ImVec4 borderColor = hasData ? ImVec4(1.0f, 0.8f, 0.2f, 1.0f) : ImVec4(0.5f, 0.3f, 0.6f, 0.8f);
        ImGui::GetWindowDrawList()->AddRect(
            pos,
            ImVec2(pos.x + iconSz, pos.y + iconSz),
            ImGui::ColorConvertFloat4ToU32(borderColor), 0.0f, 0, 1.5f);
        ImGui::GetWindowDrawList()->AddImage(tex->Resource,pos,ImVec2(pos.x+iconSz,pos.y+iconSz));
    } else {
        // Fallback: colored placeholder with slot initial
        ImU32 bgCol = disabled ? IM_COL32(30, 30, 30, 120) : (hasData ? IM_COL32(50, 45, 30, 200) : IM_COL32(40, 40, 40, 180));
        ImU32 borderCol = disabled ? IM_COL32(50, 50, 50, 120) : (hasData ? IM_COL32(255, 200, 60, 200) : IM_COL32(80, 80, 80, 200));
        ImGui::GetWindowDrawList()->AddRectFilled(
            pos, ImVec2(pos.x + iconSz, pos.y + iconSz), bgCol);
        ImGui::GetWindowDrawList()->AddRect(
            pos, ImVec2(pos.x + iconSz, pos.y + iconSz), borderCol, 0.0f, 0, 1.5f);

        const char* initial = slot;
        if (strcmp(slot, "Helm") == 0) initial = "H";
        else if (strcmp(slot, "Shoulders") == 0) initial = "S";
        else if (strcmp(slot, "Coat") == 0) initial = "C";
        else if (strcmp(slot, "Gloves") == 0) initial = "G";
        else if (strcmp(slot, "Leggings") == 0) initial = "L";
        else if (strcmp(slot, "Boots") == 0) initial = "B";
        else if (strcmp(slot, "WeaponA1") == 0 || strcmp(slot, "WeaponB1") == 0) initial = "M";
        else if (strcmp(slot, "WeaponA2") == 0 || strcmp(slot, "WeaponB2") == 0) initial = "O";
        else if (strcmp(slot, "Backpack") == 0) initial = "Bk";
        else if (strcmp(slot, "Accessory1") == 0 || strcmp(slot, "Accessory2") == 0) initial = "A";
        else if (strcmp(slot, "Amulet") == 0) initial = "Am";
        else if (strcmp(slot, "Ring1") == 0 || strcmp(slot, "Ring2") == 0) initial = "R";
        else if (strcmp(slot, "Relic") == 0) initial = "Re";
        else if (strcmp(slot, "HelmAquatic") == 0) initial = "AH";
        else if (strcmp(slot, "WeaponAquaticA") == 0) initial = "A";
        else if (strcmp(slot, "WeaponAquaticB") == 0) initial = "B";

        ImVec2 textSz = ImGui::CalcTextSize(initial);
        ImU32 textCol = disabled ? IM_COL32(60, 60, 60, 120) : (hasData ? IM_COL32(255, 210, 80, 200) : IM_COL32(100, 100, 100, 180));
        ImGui::GetWindowDrawList()->AddText(
            ImVec2(pos.x + (iconSz - textSz.x) * 0.5f, pos.y + (iconSz - textSz.y) * 0.5f),
            textCol, initial);
    }

    // Text is wrapped by the same responsive helper as live equipment.
    const bool isRelicSlot = strcmp(slot,"Relic")==0;

    // Line 1: stat/slot name
    char line1[256] = {};
    ImU32 line1Col;
    if(component&&!component->label.empty()){
        snprintf(line1,sizeof(line1),"%s",component->label.c_str());line1Col=hasData?IM_COL32(255,204,51,255):IM_COL32(128,128,128,255);
    }else if (isRelicSlot) {
        if (!build.relic_name.empty()) {
            snprintf(line1, sizeof(line1), "%s", build.relic_name.c_str());
            line1Col = IM_COL32(128, 204, 204, 255);
        } else {
            snprintf(line1, sizeof(line1), "Relic");
            line1Col = IM_COL32(128, 128, 128, 255);
        }
    } else if (hasStat && hasWeaponType) {
        snprintf(line1, sizeof(line1), "%s %s", it->second.stat_name.c_str(), WeaponDisplayName(it->second.weapon_type));
        line1Col = IM_COL32(255, 204, 51, 255);
    } else if (hasStat) {
        snprintf(line1, sizeof(line1), "%s %s", it->second.stat_name.c_str(), GearSlotDisplayName(slot));
        line1Col = IM_COL32(255, 204, 51, 255);
    } else if (hasWeaponType) {
        snprintf(line1, sizeof(line1), "%s %s", WeaponDisplayName(it->second.weapon_type), GearSlotDisplayName(slot));
        line1Col = IM_COL32(204, 191, 128, 255);
    } else if (disabled) {
        snprintf(line1, sizeof(line1), "%s (2H equipped)", GearSlotDisplayName(slot));
        line1Col = IM_COL32(89, 89, 89, 153);
    } else {
        snprintf(line1, sizeof(line1), "%s", GearSlotDisplayName(slot));
        line1Col = IM_COL32(128, 128, 128, 255);
    }
    text.Line(line1,line1Col);
    if (!isRelicSlot && it != build.gear.end()) {
        text.Line(it->second.rune,IM_COL32(153,153,255,255));
        if(!component||!component->separateSigils){
            text.Line(it->second.sigil,IM_COL32(153,153,255,255));
            text.Line(it->second.sigil2,IM_COL32(153,153,255,255));
        }
    }
    if(component)for(const auto& line:component->lines)text.Line(line,IM_COL32(160,225,255,255));
    // One hit target for artwork, placeholder and every wrapped text line.
    const auto& owner=AlterEgo::LibraryRuntime::Draft();
    const bool canSwitchChild=!component&&owner.mode&&owner.gearDialogOpen&&owner.refsReady&&
        &build==&owner.draft&&AlterEgo::GetInfusionMode(build)!=AlterEgo::InfusionMode::Conflict;
    const bool canEdit=component?bool(component->choose):(editable||canSwitchChild)&&!disabled;
    const bool activated=text.HitTarget("##icon",canEdit);
    const bool hovered=(component||!disabled)&&ImGui::IsItemHovered();
    if(component&&canEdit&&(component->selected||hovered))
        ImGui::GetWindowDrawList()->AddRect(pos,ImVec2(pos.x+iconSz,pos.y+iconSz),IM_COL32(227,196,122,255),0.f,0,2.f);
    if(activated){
        if(component)component->choose();
        else{
            AlterEgo::BuildGearSlot current;
            if(gearSlot)current=*gearSlot;
            current.slot=slot;OpenGearDialog(build.id,slot,current,AlterEgo::UI::LastItemRect());
        }
    }
    // Keep the native row as the context owner, and do not retain iterators
    // across an action which may erase or replace the recorded slot.
    bool clearAfter=false;
    if(component&&component->context)AlterEgo::UI::EntityContext("##component_slot_context",component->context);
    else if(!component&&!disabled&&editable)RenderGearEditContext(build,slot,clearAfter);
    else if(!component&&!disabled&&(hasData||infusionCount||(gearSlot&&AlterEgo::GearEdit::HasRecordedGear(*gearSlot))))
        AlterEgo::UI::EntityContext("##saved_gear_name",[&]{
            RenderSavedGearEntityMenu(gearSlot,isRelicSlot,build.relic_id,build.relic_name);
        });
    if(clearAfter)ClearGearSlot(build,slot,GearCopyField::All);
    it=build.gear.find(slot);gearSlot=it==build.gear.end()?nullptr:&it->second;
    hasStat=gearSlot&&(gearSlot->stat_id||!gearSlot->stat_name.empty());
    hasWeaponType=gearSlot&&!gearSlot->weapon_type.empty();

    // Tooltip
    if (hovered && isRelicSlot && (!build.relic_name.empty()||build.relic_id)) {
        const auto info=AlterEgo::GW2API::GetItemInfo(build.relic_id);
        const auto label=AlterEgo::TooltipCore::EntityName(info?info->name:std::string{},build.relic_name);
        if(!label.empty()){
        ImGui::BeginTooltipEx(ImGuiWindowFlags_None,ImGuiTooltipFlags_OverridePreviousTooltip);
        AlterEgo::UI::TooltipLine(label.c_str(),ImVec4(.5f,.8f,.8f,1.f));
        if(info){RenderInstalledUpgradeDetails(*info);RenderItemPriceFooter(*info,true);}
        // A name-only catalog entry cannot verify a relic effect.
        ImGui::EndTooltip();
        }
    } else if (hovered && (hasData || infusionCount > 0 || (gearSlot&&gearSlot->item_id))) {
        ImGui::BeginTooltipEx(ImGuiWindowFlags_None,ImGuiTooltipFlags_OverridePreviousTooltip);
        const auto cachedItem=gearSlot&&gearSlot->item_id?AlterEgo::GW2API::GetItemInfo(gearSlot->item_id):nullptr;
        if(cachedItem&&!cachedItem->name.empty())AlterEgo::UI::TooltipLine(cachedItem->name.c_str(),GetRarityColor(cachedItem->rarity));
        else AlterEgo::UI::TooltipLine(GearSlotDisplayName(slot),AlterEgo::UI::TooltipTitle);
        RenderEquipmentTooltipBody(cachedItem.get(),false,[&]{
            if(hasWeaponType)AlterEgo::UI::TooltipLine(WeaponDisplayName(it->second.weapon_type),ImVec4(.8f,.75f,.5f,1.f));
            if(hasStat){
                AlterEgo::UI::TooltipLine(it->second.stat_name.c_str(),ImVec4(1.f,.8f,.2f,1.f));
                RenderSelectedItemStatDetails(it->second.item_id,it->second.stat_id);
            }
        },[&]{
            if(gearSlot)RenderSavedGearUpgradeGroups(*gearSlot,cachedItem.get());
        },[]{},true);
        ImGui::EndTooltip();
    } else if (hovered) {
        ImGui::BeginTooltip();
        ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f),
            "%s%s", GearSlotDisplayName(slot),
            editable||(component&&component->choose) ? " (click to customize)" : "");
        ImGui::EndTooltip();
    }

    ImGui::PopID();
}

// Render the full gear section for a saved build
void RenderBuildGearPanel(AlterEgo::SavedBuild& build,bool editable) {
    AlterEgo::UI::EquipmentLayout("##saved_gear",true,
        [&](const char* slot){
            // Keep exact historical slot keys until a deliberate data edit.
            if(!build.gear.count(slot)&&std::strcmp(slot,"WeaponAquaticA")==0&&build.gear.count("AquaticA"))
                RenderBuildGearSlot(build,"AquaticA",editable);
            else if(!build.gear.count(slot)&&std::strcmp(slot,"WeaponAquaticB")==0&&build.gear.count("AquaticB"))
                RenderBuildGearSlot(build,"AquaticB",editable);
            else RenderBuildGearSlot(build,slot,editable);
        },
        [](const char* label,int){RenderSectionHeader(label,AlterEgo::UI::SectionGold);},
        AlterEgo::UI::AllEquipmentSections,[&]{
            const auto types=SavedWeaponTypes(build);
            ImGui::PushID(build.id.c_str());
            RenderWeaponSkillSection(build.profession,SavedWeaponReferenceTypes(build),build.specializations,
                &build.terrestrial_skills,&build.aquatic_skills);
            ImGui::PopID();
            if(std::none_of(types.begin(),types.end(),[](const auto& t){return !t.empty();})&&!build.weapons.empty()){
                std::string names;
                for(auto id:build.weapons){
                    if(!names.empty())names+=", ";
                    names+=AlterEgo::ChatLink::WeaponName(static_cast<uint16_t>(id));
                }
                ImGui::TextWrapped("Template weapon picks: %s",names.c_str());
            }
        });
}

}
