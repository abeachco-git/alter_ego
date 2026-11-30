#pragma once
// UI for independently saved Loadout components.
//
// Include from dllmain.cpp after the existing UI globals/helper controls.
// All mutations are queued and applied after the visible panes finish
// rendering: SavedBuild references remain stable for the whole frame.
#include "ComposableSemantics.h"
#include "UntrustedInput.h"
#include "NativeLibraryEditing.h"
#include "ComposableGearPresentation.h"
#include "ComponentBrowseCore.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace {

using ComponentJson = nlohmann::json;

static const struct { const char* kind; const char* label; } kComponentKinds[] = {
    {"base_build", "Base Build"},
    {"skills", "Skills"},
    {"weapons", "Weapons"},
    {"sigils", "Sigils"},
    {"armor", "Armor"},
    {"runes", "Runes"},
    {"trinkets", "Trinkets"},
    {"relic", "Relics"},
    {"infusions", "Infusions"},
    {"aquatic", "Aquatic"},
    {"pets", "Pets"},
    {"legends", AlterEgo::Composable::kStancesLabel}
};

static const char* ComponentLabel(const std::string& kind) {
    for (const auto& entry : kComponentKinds)
        if (kind == entry.kind) return entry.label;
    return "Unknown";
}

struct ComponentUICommand {
    enum Type { None, Assign, CopyEditedForLoadout, SetFashion, Create, Duplicate,
                Rename, EditShared, RemoveUnused, ImportPortableLoadout, ImportPortableComponent, Consolidate, ReuseEdited, ApplySet, RenameSet, RemoveSet, DetachSet, SaveSet, DuplicateSet, AssignSetPart, SaveReferences, SaveSetDraft, CreateSet } type = None;
    std::string loadout_id, kind, component_id, name;
    ComponentJson data = ComponentJson::object();
    uint64_t expected_revision = 0;
    std::string candidate_id;
    AlterEgo::Composable::NameOrigin nameOrigin=AlterEgo::Composable::NameOrigin::Unknown;
    bool generateName=false;
    ComponentJson reviewedBaseStances=ComponentJson::array();
};
static ComponentUICommand g_ComponentCommand;
using ReferenceMap=std::map<std::string,std::string>;
struct ReferenceEditorDraft {
    bool open=false, isSet=false, queued=false, confirmed=false, parentDraft=false, newSet=false;
    bool closeRequested=false;
    uint64_t revision=0;
    std::string id,name,setId,fashionId,error;
    ReferenceMap refs,originalRefs,inherited,originalInherited;
    std::string originalName,originalSet,originalFashion;
};
static ReferenceEditorDraft g_ReferenceEditor;
static std::string g_ComponentSearch;
static bool g_ComponentUnusedOnly = false;
static int g_ComponentSort = 0; // Name, Loadout count
static bool g_ComponentSortAscending=true;
static std::string g_ComponentSelectedId,g_ComponentRevealId;
static std::string g_ComponentSelectedKind;
static std::string g_ComponentEditorId;
static std::string g_ComponentEditorKind;
static std::string g_ComponentEditorName;
static bool g_ComponentEditorAutoName = false;
static bool g_ComponentNameRegenerate=false;
static AlterEgo::Composable::NameOrigin g_ComponentEditorNameOrigin=AlterEgo::Composable::NameOrigin::Unknown,
    g_ComponentEditorInitialNameOrigin=AlterEgo::Composable::NameOrigin::Unknown;
static ComponentJson g_ComponentNameRequestedDraft;
static bool g_ComponentNameRequested=false;
static ComponentJson g_ComponentEditorDraft = ComponentJson::object();
static std::optional<ComponentJson> g_ComponentInfusionSlotDraft,g_ComponentInfusionTotalsDraft;
static std::string g_ComponentEditorError;
static bool g_ComponentEditorOpen = false;
static bool g_ComponentCloseRequested=false;
static ComponentJson g_ComponentEditorBaseline;
static std::string g_ComponentEditorInitialName;
static bool g_ComponentEditorNew = false;
static std::string g_ComponentEditorMode; // create, duplicate, edit, copy_for_loadout
static bool g_ComponentEditorSaveQueued = false;
static std::string g_ComponentEditorPrivateLoadoutId;
static std::string g_ComponentStatus;
static uint64_t g_ComponentEditorRevision = 0;
static AlterEgo::UI::NameActionDraft g_ComponentNameAction;
static AlterEgo::RecordSelection::RevisionTarget g_ComponentNameTarget;
static std::string g_ComponentNameKind;
static std::map<std::pair<std::string,std::string>,int> g_ComponentUsageIndex;
static std::map<std::pair<std::string,std::string>,std::vector<std::string>> g_ComponentEffectiveLoadouts;
static std::map<std::string,AlterEgo::Composable::SkillProfessionEvidence> g_ComponentSkillOwners;


// Revision-scoped derived read projection, not a persistent owner.
// Reuse the graph already parsed for usage/ownership indexes to qualify
// reference candidates against exactly the same saved graph as commit.
static AlterEgo::Composable::Document g_ComponentReferenceGraph;
static const ComponentJson& ComponentUISnapshot() {
    static ComponentJson cached = ComponentJson::object();
    static uint64_t previousRevision = 0;
    const uint64_t revision = AlterEgo::GW2API::GetBuildLibraryRevision();
    if (revision != previousRevision || !cached.contains("loadouts")) {
        ComponentJson latest;
        if (AlterEgo::GW2API::GetComposableLoadouts(latest))
            cached = std::move(latest);
        else cached = ComponentJson::object();
        g_ComponentUsageIndex.clear();g_ComponentEffectiveLoadouts.clear();
        g_ComponentReferenceGraph={};std::string error;
        g_ComponentSkillOwners.clear();
        if(AlterEgo::Composable::FromJson(cached,g_ComponentReferenceGraph,error)){
            const auto& graph=g_ComponentReferenceGraph;
            for(const auto& l:graph.loadouts)for(const auto& [kind,id]:AlterEgo::Composable::EffectiveRefs(graph,l))
                g_ComponentEffectiveLoadouts[{kind,id}].push_back(l.id);
            const auto group=graph.components.find("skills");
            if(group!=graph.components.end())for(const auto& part:group->second)
                g_ComponentSkillOwners[part.id]=AlterEgo::Composable::SkillsOwnerEvidence(graph,part.id);
        }else g_ComponentReferenceGraph={};
        if (cached.contains("loadouts")) for (const auto& l : cached.at("loadouts"))
            if (l.contains("refs") && l.at("refs").is_object())
                for (auto ref=l.at("refs").begin(); ref!=l.at("refs").end(); ++ref)
                    if(ref.value().is_string()) ++g_ComponentUsageIndex[{ref.key(),ref.value().get<std::string>()}];
        if(cached.contains("equipment_sets"))for(const auto& set:cached.at("equipment_sets"))
            for(auto ref=set.at("refs").begin();ref!=set.at("refs").end();++ref)
                ++g_ComponentUsageIndex[{ref.key(),ref.value().get<std::string>()}];
        previousRevision = revision;
    }
    return cached;
}

static const ComponentJson* ComponentUIFindLoadout(const ComponentJson& doc,
                                                    const std::string& id) {
    if (!doc.contains("loadouts") || !doc["loadouts"].is_array()) return nullptr;
    for (const auto& item : doc["loadouts"])
        if (item.is_object() && item.value("id", std::string()) == id) return &item;
    return nullptr;
}
static const ComponentJson* ComponentUIFind(const ComponentJson& doc,
                                            const std::string& kind,
                                            const std::string& id) {
    if (!doc.contains("components") || !doc["components"].is_object()) return nullptr;
    auto collection = doc["components"].find(kind);
    if (collection == doc["components"].end() || !collection->is_array())
        return nullptr;
    for (const auto& item : *collection)
        if (item.is_object() && item.value("id", std::string()) == id) return &item;
    return nullptr;
}
// Build references are always direct. Only the three contextual Build
// payloads are needed for preview; no gear or database access.
static ComponentJson ComponentUIRevenantContext(const ComponentJson& doc,const ComponentJson& refs,
    const std::string& overrideKind={},const ComponentJson* overrideData=nullptr){
    ComponentJson raw=ComponentJson::object();
    if(!refs.is_object())return raw;
    for(const auto* kind:{"base_build","skills","legends"}){
        const ComponentJson* payload=nullptr;
        if(overrideData&&overrideKind==kind)payload=overrideData;
        else if(const auto* part=ComponentUIFind(doc,kind,refs.value(kind,std::string())))payload=&part->at("data");
        if(payload&&payload->is_object())for(auto field=payload->begin();field!=payload->end();++field)
            if(std::string(kind)!="skills"||!AlterEgo::Composable::SkillOwnershipField(field.key()))raw[field.key()]=field.value();
    }
    return raw;
}
static std::vector<std::array<uint32_t,3>> ComponentUIStanceOwnerSpecs(const std::string& kind,const std::string& id,bool forEditor=true){
    std::vector<std::array<uint32_t,3>> out;
    if(kind!="legends"||id.empty()||(forEditor&&g_ComponentEditorMode!="edit"&&g_ComponentEditorMode!="copy_for_loadout"))return out;
    const auto& doc=ComponentUISnapshot();
    if(!doc.contains("loadouts"))return out;
    for(const auto& owner:doc.at("loadouts")){
        if(forEditor&&g_ComponentEditorMode=="copy_for_loadout"&&owner.value("id",std::string())!=g_ComponentEditorPrivateLoadoutId)continue;
        const auto refs=owner.value("refs",ComponentJson::object());
        if(refs.value(kind,std::string())!=id)continue;
        const auto* base=ComponentUIFind(doc,"base_build",refs.value("base_build",std::string()));
        out.push_back(base?AlterEgo::SkillEdit::ContextSpecializations(base->at("data")):std::array<uint32_t,3>{});
    }
    return out;
}
static std::vector<AlterEgo::SkillEdit::EliteContext> ComponentUIEliteContexts(const std::string& kind,const std::string& id){
    std::vector<AlterEgo::SkillEdit::EliteContext> out;
    for(const auto& specs:ComponentUIStanceOwnerSpecs(kind,id))out.push_back(AlterEgo::GW2API::RevenantEliteContext(specs));
    return out;
}
// Compute the same exact owner plan using the cached UI graph. No SQL,
// network requests, or whole-Library copy during rendering.
static ComponentJson ComponentBaseStanceReviewPlan(std::string& error){
    using namespace AlterEgo;
    ComponentJson plan=ComponentJson::array();
    if(g_ComponentEditorKind!="base_build"||
       (g_ComponentEditorMode!="edit"&&g_ComponentEditorMode!="copy_for_loadout")||
       SkillEdit::ContextSpecializations(g_ComponentEditorBaseline)[2]==SkillEdit::ContextSpecializations(g_ComponentEditorDraft)[2])return plan;
    const auto& doc=ComponentUISnapshot();
    if(!doc.contains("loadouts"))return plan;
    for(const auto& owner:doc.at("loadouts")){
        const auto id=owner.value("id",std::string());
        if(g_ComponentEditorMode=="copy_for_loadout"&&id!=g_ComponentEditorPrivateLoadoutId)continue;
        const auto refs=owner.value("refs",ComponentJson::object());
        if(refs.value("base_build",std::string())!=g_ComponentEditorId)continue;
        const auto* part=ComponentUIFind(doc,"legends",refs.value("legends",std::string()));
        if(!part)continue;
        if(!NativeLibrary::AppendBaseStanceTransition(plan,id,part->at("id").get<std::string>(),
            g_ComponentEditorBaseline,g_ComponentEditorDraft,part->at("data"),GW2API::RevenantEliteContext,
            [](uint32_t code){return CanonicalCompanionIdentity(true,code);},error)){
            error="Loadout '"+owner.at("metadata").value("name",id)+"': "+error;
            return ComponentJson();
        }
    }
    return plan;
}
static void RenderComponentContextImpact(const ComponentJson& stancePlan,const std::string& stanceError){
    if(!AlterEgo::Composable::IsRevenantContextKind(g_ComponentEditorKind)||
       (g_ComponentEditorMode!="edit"&&g_ComponentEditorMode!="copy_for_loadout")||
       g_ComponentEditorDraft==g_ComponentEditorBaseline)return;
    const auto& doc=ComponentUISnapshot();
    if(!stanceError.empty())AlterEgo::UI::WrappedColoredText(AlterEgo::UI::WarningText,stanceError);
    if(!doc.contains("loadouts"))return;
    for(const auto& owner:doc.at("loadouts")){
        if(g_ComponentEditorMode=="copy_for_loadout"&&owner.value("id",std::string())!=g_ComponentEditorPrivateLoadoutId)continue;
        const auto refs=owner.value("refs",ComponentJson::object());
        if(refs.value(g_ComponentEditorKind,std::string())!=g_ComponentEditorId)continue;
        auto raw=ComponentUIRevenantContext(doc,refs,g_ComponentEditorKind,&g_ComponentEditorDraft);
        const auto id=owner.value("id",std::string()),name=owner.at("metadata").value("name",id);
        if(stancePlan.is_array())for(const auto& row:stancePlan){
            if(row.at("owner")!=id)continue;
            const auto old=AlterEgo::SkillEdit::StancePayload(raw);
            for(auto it=old.begin();it!=old.end();++it)raw.erase(it.key());
            for(auto it=row.at("after").begin();it!=row.at("after").end();++it)raw[it.key()]=it.value();
            AlterEgo::UI::WrappedColoredText(AlterEgo::UI::WarningText,name+
                ": Stances will be requalified; previous context retained. Unaffected owners keep their Stances.");
        }
        RenderRevenantContextWarnings(raw,name);
    }
}
static int ComponentUIUsage(const ComponentJson& doc, const std::string& kind,
                             const std::string& id) {
    (void)doc;
    const auto it=g_ComponentUsageIndex.find({kind,id});
    return it==g_ComponentUsageIndex.end()?0:it->second;
}
static const std::vector<std::string>& ComponentUIEffectiveLoadoutIds(const std::string& kind,const std::string& id) {
    static const std::vector<std::string> empty;
    const auto it=g_ComponentEffectiveLoadouts.find({kind,id});
    return it==g_ComponentEffectiveLoadouts.end()?empty:it->second;
}
static int ComponentUIEffectiveLoadoutCount(const std::string& kind,const std::string& id) {
    return static_cast<int>(ComponentUIEffectiveLoadoutIds(kind,id).size());
}
static std::string ComponentUIProfession(const std::string& kind,const ComponentJson& data,const std::string& id={}){
    if(AlterEgo::Composable::IsCompanionKind(kind))return AlterEgo::Composable::CompanionProfession(kind);
    if(kind=="base_build")return data.value("profession",std::string());
    if(kind!="skills")return {};
    const auto stored=AlterEgo::Composable::StoredSkillsProfession(data);
    if(!stored.empty())return stored;
    const auto it=g_ComponentSkillOwners.find(id);
    return it==g_ComponentSkillOwners.end()?std::string{}:it->second.profession;
}
static AlterEgo::SkillEdit::LegendQualification ComponentUILegendQualification(const ComponentJson& data){
    return AlterEgo::SkillEdit::QualifyLegends(
        AlterEgo::SkillEdit::JsonCompanionSlots(data.value("legend_codes",ComponentJson::array()),255),
        [](uint32_t id){return CanonicalCompanionIdentity(true,id);});
}
static std::shared_ptr<const AlterEgo::SpecializationInfo> ComponentUIElite(const std::string& kind,const ComponentJson& data){
    if(kind=="legends"){
        const auto qualified=ComponentUILegendQualification(data);
        if(!qualified.required||qualified.required->empty())return nullptr;
        for(const auto id:AlterEgo::GW2API::GetProfessionSpecIds("Revenant")){
            const auto spec=AlterEgo::GW2API::GetSpecInfo(id);
            if(spec&&spec->elite&&spec->profession=="Revenant"&&spec->name==*qualified.required)return spec;
        }
        return nullptr;
    }
    const auto profession=data.value("profession",std::string());
    const auto id=kind=="skills"?AlterEgo::Composable::StoredSkillsElite(data):
        kind=="base_build"?AlterEgo::GW2API::QualifiedEliteId(profession,AlterEgo::SkillEdit::ContextSpecializations(data)):std::nullopt;
    const auto spec=id&&*id?AlterEgo::GW2API::GetSpecInfo(*id):nullptr;
    return spec&&spec->elite&&spec->profession==profession?spec:nullptr;
}
static std::string ComponentUIProfessionName(const std::string& kind,const ComponentJson& item) {
    const auto name=item.value("name",item.value("id",std::string()));
    if(kind!="skills"&&kind!="base_build"&&!AlterEgo::Composable::IsCompanionKind(kind))return name;
    const auto profession=ComponentUIProfession(kind,item.at("data"),item.value("id",std::string()));
    const auto elite=ComponentUIElite(kind,item.at("data"));
    const auto stored=kind=="skills"?AlterEgo::Composable::StoredSkillsElite(item.at("data")):std::nullopt;
    const auto legends=kind=="legends"?ComponentUILegendQualification(item.at("data")):AlterEgo::SkillEdit::LegendQualification{};
    const auto qualifier=elite?elite->name:profession.empty()?std::string("Unknown profession"):
        kind=="skills"?profession+(stored?(*stored?" / Unverified":" / Core"):" / Unresolved"):
        kind=="legends"?legends.conflict?profession+" / Conflict":!legends.required?profession+" / Unresolved":
            legends.required->empty()?profession:*legends.required:profession;
    const auto prefix="["+qualifier+"]";
    const auto corePrefix="["+(profession.empty()?std::string("Base Build"):profession)+"]";
    if(name.rfind(prefix+" ",0)==0||name==prefix)return name;
    // A pending automatic name may retain its old core prefix until metadata
    // repair. Present one qualifier without changing the saved name.
    AlterEgo::Composable::NameOrigin origin=AlterEgo::Composable::NameOrigin::Unknown;
    AlterEgo::Composable::DecodeNameOrigin(item,origin);
    if(kind=="base_build"&&AlterEgo::Composable::IsAutomaticName(origin)&&name.rfind(corePrefix+" ",0)==0)
        return prefix+name.substr(corePrefix.size());
    return prefix+" "+name;
}
// Native selectable owns keyboard, click and context-menu behavior. The
// profession artwork and name use the existing shared entry renderer.
static bool ComponentUISelectable(const std::string& kind,const ComponentJson& item,
    const std::string& trailing,const std::string& stableId,bool selected,bool defaultFocus=false){
    const auto profession=ComponentUIProfession(kind,item.at("data"),item.value("id",std::string()));
    return SelectProfessionIdentityEntry(stableId.c_str(),selected,profession,ComponentUIProfessionName(kind,item),
        IdentityEliteIcon(ComponentUIElite(kind,item.at("data"))),ImGuiSelectableFlags_None,trailing,defaultFocus);
}
static void RenderComponentProfessionLabel(const std::string& profession,const std::shared_ptr<const AlterEgo::SpecializationInfo>& elite={}){
    if(profession.empty()){ImGui::TextDisabled("Profession unknown");return;}
    const auto icon=elite?2000000u+elite->id:GetProfessionIconId(profession);
    auto* texture=icon?AlterEgo::IconManager::GetIcon(icon):nullptr;
    if(texture&&texture->Resource){const float size=ImGui::GetTextLineHeight();ImGui::Image(texture->Resource,ImVec2(size,size));ImGui::SameLine();}
    RenderProfessionCharacterName(elite?elite->name:profession,profession);
}
template<class Choose> static void RenderComponentProfessionChoice(const std::string& profession,Choose choose,bool ordinarySkills=false){
    ImGui::TextUnformatted("Profession");
    const float width=std::min(210.f,ImGui::GetContentRegionAvail().x);
    if(BeginProfessionIdentityCombo("##component_profession",profession.empty()?"Choose profession...":profession,profession,0,width)){
        for(const auto& candidate:AlterEgo::ProfessionMetadata::Names()){
            if(ordinarySkills&&candidate=="Revenant")continue;
            ImGui::PushID(candidate.c_str());
            if(SelectProfessionIdentityEntry("##profession",profession==candidate,candidate,candidate,0,ImGuiSelectableFlags_None,{},true))choose(candidate);
            NameOptionContext(candidate);
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
}
static bool ComponentBaseDraftReady(const ComponentJson& data){
    const auto profession=data.value("profession",std::string());
    const auto baseline=g_ComponentEditorBaseline.value("profession",std::string());
    if(!baseline.empty())return profession==baseline;
    const auto names=AlterEgo::ProfessionMetadata::Names();
    return std::find(names.begin(),names.end(),profession)!=names.end();
}
static bool ComponentSkillsDraftReady(const ComponentJson& data){
    const auto profession=AlterEgo::Composable::StoredSkillsProfession(data);
    const auto owner=g_ComponentSkillOwners.find(g_ComponentEditorId);
    if(g_ComponentEditorMode=="edit"&&owner!=g_ComponentSkillOwners.end()&&
       (owner->second.conflict||owner->second.incomplete||
        (!owner->second.profession.empty()&&owner->second.profession!=profession)))return false;
    const auto elite=AlterEgo::Composable::StoredSkillsElite(data);
    return !profession.empty()&&profession!="Revenant"&&elite&&(*elite==0||ComponentUIElite("skills",data))&&
        !AlterEgo::Composable::InferSkillsProfession(data,AlterEgo::GW2API::CachedSkillProfessions,profession).conflict;
}
static std::string ComponentUIShortDescription(const std::string& kind,
                                                const ComponentJson& data) {
    if (!data.is_object()) return "Invalid data";
    if (kind == "relic")
        return data.value("relic_name", std::string("Relic")) +
               (data.contains("relic_id") ? " (#" + data["relic_id"].dump() + ")" : "");
    if (kind == "base_build") {
        const std::string profession = data.value("profession", std::string());
        return profession.empty() ? "Specializations and traits" : profession;
    }
    if (kind == "skills") return "Heal, utility and elite skills";
    if (AlterEgo::Composable::IsCompanionKind(kind)) return "Terrestrial and aquatic selections";
    if(kind=="infusions"){
        const auto mode=AlterEgo::Composable::InfusionPayloadMode(data);
        return mode==AlterEgo::InfusionMode::Conflict?"Mixed legacy requirements":
            mode==AlterEgo::InfusionMode::Totals?"Aggregate AR / stat targets":"Per-slot infusion requirements";
    }
    if (kind == "runes") {
        auto summary = AlterEgo::Composable::Semantics::Runes(data);
        if (summary.known) {
            int count = 0;
            for (const auto& entry : summary.counts) count += entry.second;
            return std::to_string(count) + " recorded runes";
        }
        return data.contains("rune_name") ? data.value("rune_name", std::string("Rune"))
                                           : "Rune requirements unknown";
    }
    if (kind == "sigils") {
        auto summary = AlterEgo::Composable::Semantics::Sigils(data);
        if (summary.known) {
            int count = 0;
            for (const auto& entry : summary.counts) count += entry.second;
            return std::to_string(count) + " sigils in weapon sets";
        }
        return "No recorded sigils";
    }
    if (data.contains("gear") && data["gear"].is_object())
        return std::to_string(data["gear"].size()) + " equipment slots";
    return "No saved fields";
}
// Human-readable inventory before the advanced JSON representation. This
// remains deliberately lossless: it reads the same component payload, without
// interpreting missing item names as empty slots.
static bool ComponentStoredNameActions(const ComponentJson& item,bool configuration=false);
static bool ComponentInfusionProjection(const ComponentJson& data,AlterEgo::SavedBuild& b);
static void DemandComponentItemMetadata(const std::string& kind,const ComponentJson& data){
    const auto ids=AlterEgo::Composable::Presentation::ComponentItemIds(kind,data);
    if(!ids.empty())AlterEgo::GW2API::FetchItemDetailsAsync(ids);
    const auto stats=AlterEgo::Composable::Presentation::ComponentStatIds(kind,data);
    if(!stats.empty())AlterEgo::GW2API::FetchItemStatDetailsAsync(stats);
}
static AlterEgo::SavedBuild ComponentGearDisplay(const std::string& kind,const ComponentJson& data,const std::string& profession={}){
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
static bool RenderNativeGearFieldCard(const std::string& label,uint32_t icon,bool selected,bool interactive=true,bool reserveIcon=false);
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
static void RenderComponentGearCards(const std::string& kind,const ComponentJson& data,const std::string& profession,
        const std::function<void(const std::string&)>& choose={},const std::function<void(const std::string&)>& context={},
        const std::string& selected={},const std::function<void(const std::string&,int)>& chooseSigil={}){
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
        if(kind=="weapons"&&!profession.empty())RenderWeaponSkillSection(profession,SavedWeaponTypes(build));
    });
}

static void RenderComponentInventory(const std::string& kind, const ComponentJson& data,const std::string& id) {
    if (!data.is_object()) return;
    DemandComponentItemMetadata(kind,data);
    if(kind=="infusions"){
        AlterEgo::SavedBuild projection;
        if(ComponentInfusionProjection(data,projection)){
            const auto mode=AlterEgo::GetInfusionMode(projection);
            if(mode==AlterEgo::InfusionMode::Conflict)ImGui::TextWrapped("Mixed legacy requirements: resolve in Edit before comparing.");
            else if(mode==AlterEgo::InfusionMode::Totals)RenderInfusionTotals(GetSavedInfusionSummary(projection));
            else RenderSlotInfusionSummaries(projection);
        }else ImGui::TextDisabled("Unsupported infusion data; exact fields preserved.");
    }
    if(kind=="runes"||kind=="sigils"){
        const auto summary=kind=="runes"?AlterEgo::Composable::Semantics::Runes(data):AlterEgo::Composable::Semantics::Sigils(data);
        ImGui::TextDisabled("%s",summary.known?"Functional totals (slot independent where applicable)":"Totals cannot be verified from saved fields");
        for(const auto& entry:summary.counts)ImGui::BulletText("%d x %s",entry.second,entry.first.c_str());
    }
    if(kind=="relic")RenderComponentGearCards(kind,data,{});
    if(kind=="base_build"){
        const auto lines=AlterEgo::SkillEdit::JsonSpecializationLines<AlterEgo::SpecLine>(data);
        AlterEgo::GW2API::FetchSpecDetailsAsync({lines[0].spec_id,lines[1].spec_id,lines[2].spec_id});
        RenderSpecializationGrid(lines.data(),data.value("profession",std::string()),false,[](int,uint32_t){},[](int,int,int){});
    }
    if(AlterEgo::Composable::IsCompanionKind(kind)){
        const bool legend=kind=="legends";
        const auto field=data.find(AlterEgo::Composable::CompanionField(kind));
        const auto payload=field==data.end()?nlohmann::json():*field;
        auto slots=AlterEgo::SkillEdit::JsonCompanionSlots(payload,legend?255u:UINT32_MAX);
        RenderSectionHeader(legend?AlterEgo::Composable::kStancesLabel:"Pets",AlterEgo::UI::SectionGold);
        std::vector<std::optional<uint32_t>> ownerThirds;
        if(legend)for(const auto& specs:ComponentUIStanceOwnerSpecs(kind,id,false))ownerThirds.push_back(QualifiedStanceOwnerThird(specs,slots));
        const auto third=CommonStanceOwnerThird(ownerThirds);
        RenderProfessionPairSection(legend,slots,false,{},[&](size_t env,size_t position){
            RenderSavedStancePosition(data,env,position,ICON_SIZE,third);
        },false,!legend||AlterEgo::SkillEdit::SavedStanceEnvironmentVisible(data,slots,1));
        if(legend&&data.contains("rev_active_palettes"))ImGui::TextDisabled("Original Revenant palette evidence retained");
        if(legend&&data.contains("inactive_rev_skills")&&!AlterEgo::SkillEdit::ReadInactivePalettes(data))
            ImGui::TextDisabled("Unrecognized inactive utility order; retained");
    }
    if (kind == "skills") {
        namespace SE=AlterEgo::SkillEdit;
        const auto evidence=SE::ReadPaletteEvidence(data);
        for (const auto* bar : {"skills", "aquatic_skills"}) {
            const bool aquatic=std::string(bar)=="aquatic_skills";
            const bool malformed=data.contains(bar)&&!data[bar].is_object();
            const auto slots=SE::JsonPaletteDisplayBar(
                malformed?ComponentJson::object():data.value(bar,ComponentJson::object()),evidence,aquatic);
            // An absent/empty aquatic selection may be omitted in a read-only
            // view; unresolved wire or malformed stored evidence remains visible.
            if(aquatic&&!malformed&&!SE::HasSkillSelection(slots))continue;
            ImGui::PushID(bar);
            RenderSkillSectionHeader(aquatic);
            if(malformed)ImGui::TextDisabled("Unrecognized skill data");
            else RenderSkillBarPreview(slots,ICON_SIZE,aquatic);
            ImGui::PopID();
        }
        if(data.contains("rev_active_palettes"))ImGui::TextDisabled("Original Revenant palette evidence retained");
        if(const auto inactive=SE::ReadInactivePalettes(data))
            RenderInactiveRevenantOrder(*inactive,SE::ReadInactiveLegendContext(data),ICON_SIZE);
        else if(data.contains("inactive_rev_skills"))ImGui::TextDisabled("Unrecognized inactive utility order; retained");
    }
    if(AlterEgo::EquipmentChoice::ComponentSections(kind)&&kind!="relic"&&
       (kind!="infusions"||AlterEgo::Composable::InfusionPayloadMode(data)!=AlterEgo::InfusionMode::Totals)){
        RenderComponentGearCards(kind,data,ComponentUIProfession(kind,data));
        if(data.contains("gear")&&!data.at("gear").is_object())ImGui::TextDisabled("Unsupported recorded gear; retained.");
    }
}

#include "ComposableNativeEditor.h"

static bool ComponentUIStartEditor(const std::string& mode,
                                   const std::string& kind,
                                   const std::string& id,
                                   const ComponentJson* component) {
    if(AlterEgo::LibraryRuntime::Draft().mode||OtherLibraryEditorOpen()){
        if(APIDefs)APIDefs->GUI_SendAlert("Finish the current Library editor first.");
        return false;
    }
    g_ComponentCloseRequested=false;
    g_ComponentEditorMode = mode;
    g_ComponentEditorRevision = AlterEgo::GW2API::GetBuildLibraryRevision();
    using AlterEgo::Composable::NameOrigin;
    g_ComponentEditorNameOrigin=NameOrigin::Unknown;
    if(component)AlterEgo::Composable::DecodeNameOrigin(*component,g_ComponentEditorNameOrigin);
    if(mode=="create")g_ComponentEditorNameOrigin=NameOrigin::Automatic;
    else if(mode=="duplicate"||mode=="copy_for_loadout")g_ComponentEditorNameOrigin=NameOrigin::Manual;
    g_ComponentEditorInitialNameOrigin=g_ComponentEditorNameOrigin;
    g_ComponentEditorAutoName=AlterEgo::Composable::IsAutomaticName(g_ComponentEditorNameOrigin);
    g_ComponentNameRegenerate=(mode=="create");
    g_ComponentNameRequested=false;
    g_ComponentEditorKind = kind;
    g_ComponentEditorId = id;
    g_ComponentEditorPrivateLoadoutId.clear();
    g_ComponentCatalogSearch.clear();
    g_ComponentStatSearch.clear();
    g_ComponentGearSelectedSlot.clear();
    g_ComponentGearRemovalPending.clear();
    g_ComponentGearOpenRequested=false;g_ComponentSlotOpen=false;g_ComponentSlotDraft={};
    g_ComponentInfusionSlotDraft.reset();g_ComponentInfusionTotalsDraft.reset();
    g_ComponentEditorSaveQueued = false;
    g_ComponentEditorName = component
        ? component->value("name", std::string()) : std::string("New ") + ComponentLabel(kind);
    if (mode == "duplicate") g_ComponentEditorName += " (Copy)";
    if (mode == "copy_for_loadout") g_ComponentEditorName += " (Private)";
    g_ComponentEditorDraft = component && component->contains("data") &&
        component->at("data").is_object()
        ? component->at("data") : ComponentJson::object();
    g_ComponentEditorInitialName=g_ComponentEditorName;
    g_ComponentEditorBaseline=g_ComponentEditorDraft;
    g_ComponentEditorError.clear();
    g_ComponentEditorOpen = true;
    return true;
}
static void ComponentUIStartPrivateEditor(const std::string& loadoutId,
                                           const std::string& kind,
                                           const std::string& componentId,
                                           const ComponentJson* component) {
    if(ComponentUIStartEditor("copy_for_loadout", kind, componentId, component))
        g_ComponentEditorPrivateLoadoutId = loadoutId;
}

static void ComponentUIOpenLibrary(const std::string& kind, const std::string& id);
static bool ComponentUIEditorCanCommit() {
    if(g_ComponentEditorMode!="create" && g_ComponentEditorRevision!=AlterEgo::GW2API::GetBuildLibraryRevision()) {
        g_ComponentEditorError="Library changed. Cancel and reopen this editor before saving.";return false;
    }
    if (AlterEgo::Composable::ComponentNameKey(g_ComponentEditorName).empty()) {
        g_ComponentEditorError = "Give the component a name.";
        return false;
    }
    if (!g_ComponentEditorDraft.is_object()) {
        g_ComponentEditorError = "Component data must be an object.";
        return false;
    }
    if(g_ComponentEditorKind=="base_build"&&!ComponentBaseDraftReady(g_ComponentEditorDraft)){
        g_ComponentEditorError="Choose a profession for this Base Build.";return false;
    }
    if(g_ComponentEditorKind=="skills"&&!ComponentSkillsDraftReady(g_ComponentEditorDraft)){
        g_ComponentEditorError="Choose a profession and specialization compatible with the recorded skills and Loadout owners.";return false;
    }
    if(g_ComponentEditorMode=="edit"&&(g_ComponentEditorKind=="infusions"||g_ComponentEditorKind=="aquatic")){
        AlterEgo::Composable::Document before;
        std::string error;
        if(!AlterEgo::Composable::FromJson(ComponentUISnapshot(),before,error)){
            g_ComponentEditorError="Library changed or is unavailable.";return false;
        }
        auto next=before;
        auto* part=AlterEgo::Composable::Find(next,g_ComponentEditorKind,g_ComponentEditorId);
        if(!part){g_ComponentEditorError="Component is no longer available.";return false;}
        part->data=g_ComponentEditorDraft;
        if(!AlterEgo::Composable::ValidateNoNewInfusionConflicts(before,next,error)){
            g_ComponentEditorError=error;return false;
        }
    }
    return true;
}
// Both name-only actions share a revision-qualified draft and generator.
static std::string ComponentUIRegeneratedName(const std::string& kind,const std::string& id,const ComponentJson& item){
    const auto proposed=AlterEgo::GW2API::SuggestLibraryComponentName(kind,item.at("data"),true);
    AlterEgo::Composable::Document doc;std::string error;
    return AlterEgo::Composable::FromJson(ComponentUISnapshot(),doc,error)?
        AlterEgo::Composable::UniqueComponentName(doc,kind,proposed,id):proposed;
}
static bool ComponentEditorDirty(){
    const bool creating=g_ComponentEditorMode=="create"||g_ComponentEditorMode=="duplicate"||g_ComponentEditorMode=="copy_for_loadout";
    return g_ComponentEditorNameOrigin!=g_ComponentEditorInitialNameOrigin||
        g_ComponentEditorDraft!=g_ComponentEditorBaseline||
        (!g_ComponentEditorAutoName&&g_ComponentEditorName!=g_ComponentEditorInitialName)||
        (!creating&&g_ComponentEditorName!=g_ComponentEditorInitialName)||
        (g_ComponentSlotOpen&&g_ComponentSlotDraft.Changed());
}
static void RenderComponentNameEditor() {
    using API=AlterEgo::GW2API;
    if(!g_ComponentNameTarget.id.empty()){
        const auto* item=ComponentUIFind(ComponentUISnapshot(),g_ComponentNameKind,g_ComponentNameTarget.id);
        const bool valid=g_ComponentNameTarget.Current(API::GetBuildLibraryRevision())&&item;
        using Mode=AlterEgo::UI::NameActionDraft::Mode;
        using Origin=AlterEgo::Composable::NameOrigin;
        std::function<std::string()> generate;
        if(!g_ComponentNameAction.duplicate)generate=[&]{
            return item?ComponentUIRegeneratedName(g_ComponentNameKind,g_ComponentNameTarget.id,*item):g_ComponentNameAction.name;
        };
        AlterEgo::UI::RenderNameAction("Name Component##component_name_action",g_ComponentNameAction,valid,
            g_ComponentNameAction.duplicate?"Create an independent exact copy. Existing references stay with the original.":"Only the name will change.",
            [&](const std::string& name,bool duplicate){
                std::string savedId;
                const bool ok=duplicate?API::DuplicateLoadoutComponent(g_ComponentNameKind,g_ComponentNameTarget.id,name,&savedId,g_ComponentNameTarget.revision):
                    API::RenameLoadoutComponent(g_ComponentNameKind,g_ComponentNameTarget.id,name,g_ComponentNameTarget.revision,
                        g_ComponentNameAction.mode==Mode::Automatic?Origin::Automatic:Origin::Manual);
                if(ok&&duplicate)ComponentUIOpenLibrary(g_ComponentNameKind,savedId);
                if(ok)g_ComponentNameTarget={};
                return ok;
            },generate,ComponentLabel(g_ComponentNameKind));
        if(!g_ComponentNameAction.open)g_ComponentNameTarget={};
    }
}
static void RenderComponentUIEditor() {
    using API=AlterEgo::GW2API;
    if(!g_ComponentEditorOpen)return;
    const auto display=ImGui::GetIO().DisplaySize;
    const ImVec2 maxSize(std::max(1.f,display.x-24.f),std::max(1.f,display.y-24.f));
    // Skills now use compact icon strips; retain resizable workspaces for every category.
    const auto& kind=g_ComponentEditorKind;
    // Initial size targets reflect the full visible graphical editor and
    // shared-owner header. Preserve manual resizing and display bounds.
    const ImVec2 base=kind=="relic"?ImVec2(400,390):kind=="skills"?ImVec2(560,410):
        kind=="pets"||kind=="legends"?ImVec2(520,580):kind=="base_build"?ImVec2(700,700):
        kind=="infusions"?ImVec2(670,690):kind=="weapons"||kind=="sigils"?ImVec2(560,530):
        kind=="aquatic"?ImVec2(560,500):ImVec2(480,620);
    const float scale=std::max(1.f,ImGui::GetFontSize()/13.f);
    const ImVec2 natural(base.x*scale,base.y*scale);
    ImGui::SetNextWindowSize(ImVec2(std::min(natural.x,maxSize.x),std::min(natural.y,maxSize.y)),ImGuiCond_Appearing);
    ImGui::SetNextWindowSizeConstraints(ImVec2(std::min(340.f,maxSize.x),std::min(240.f,maxSize.y)),maxSize);
    bool windowOpen=true;
    const bool childOpen=g_ComponentSlotOpen;
    if (!AlterEgo::UI::BeginEditorWindow("Component editor##ae_components",&windowOpen,childOpen?ImGuiWindowFlags_NoInputs:0)){
        if(!windowOpen)g_ComponentCloseRequested=true;
        ImGui::End();
        RenderComponentSlotEditor(g_ComponentEditorDraft,g_ComponentEditorKind,ComponentNativeProfession(g_ComponentEditorKind,g_ComponentEditorId,g_ComponentEditorDraft));
        return;
    }
    if(childOpen)ImGui::PushItemFlag(ImGuiItemFlags_Disabled,true);

    std::string stanceReviewError;
    const auto stanceReview=ComponentBaseStanceReviewPlan(stanceReviewError);
    const int uses = ComponentUIUsage(ComponentUISnapshot(), g_ComponentEditorKind,g_ComponentEditorId);
    const int effective=ComponentUIEffectiveLoadoutCount(g_ComponentEditorKind,g_ComponentEditorId);
    const bool shared=uses>1||effective>1;
    ImGui::Text("%s - %s", ComponentLabel(g_ComponentEditorKind),
                g_ComponentEditorMode == "edit" ? (shared?"Edit shared data":"Edit") :
                g_ComponentEditorMode == "duplicate" ? "Duplicate & edit" :
                g_ComponentEditorMode == "copy_for_loadout" ? "Edit private copy" :
                "Create");
    if (g_ComponentEditorMode == "edit") {
        if(shared)AlterEgo::UI::WrappedColoredText(ImVec4(.95f,.78f,.40f,1.f),
            "SHARED EDIT: "+std::to_string(uses)+" direct owner(s), "+std::to_string(effective)+
            " affected Loadout(s). Make a private copy for an independent edit.");
        else if(uses==0&&effective==0)ImGui::TextDisabled("Unused");
        else if(effective==1)ImGui::TextDisabled("Used by 1 Loadout");
        else ImGui::TextDisabled("Used by 1 Equipment Set");
        if (uses > 0 && ImGui::TreeNode("Affected Loadouts / equipment sets##component_shared_users")) {
            const auto& snapshot = ComponentUISnapshot();
            if (snapshot.contains("loadouts") && snapshot["loadouts"].is_array())
                for (const auto& loadout : snapshot["loadouts"]) {
                    if (!loadout.is_object() || !loadout.contains("refs") ||
                        !loadout["refs"].is_object()) continue;
                    const auto& refs = loadout["refs"];
                    if (refs.value(g_ComponentEditorKind, std::string()) !=
                        g_ComponentEditorId) continue;
                    const auto meta = loadout.value("metadata", ComponentJson::object());
                    const std::string label = meta.is_object()
                        ? meta.value("name", loadout.value("id", std::string()))
                        : loadout.value("id", std::string());
                    ImGui::BulletText("%s", label.c_str());
                }
            if(snapshot.contains("equipment_sets"))for(const auto& set:snapshot.at("equipment_sets"))
                if(set.at("refs").value(g_ComponentEditorKind,std::string())==g_ComponentEditorId) {
                    ImGui::BulletText("%s (Equipment Set)",set.value("name",std::string()).c_str());
                    for(const auto& l:snapshot.at("loadouts"))if(l.value("equipment_set_id",std::string())==set.value("id",std::string()))
                        ImGui::TextDisabled("  %s (via set)",l.at("metadata").value("name",l.value("id",std::string())).c_str());
                }
            ImGui::TreePop();
        }
    } else if (g_ComponentEditorMode == "copy_for_loadout") {
        AlterEgo::UI::WrappedColoredText(ImVec4(.73f,.92f,.76f,1.f),
            "PRIVATE COPY: Save creates a detached component for one Loadout.");
        ImGui::TextDisabled("Cancel keeps the original shared reference unchanged.");
    } else if (g_ComponentEditorMode == "duplicate") {
        ImGui::TextDisabled("Creates an independent component; the source remains unchanged.");
    } else {
        ImGui::TextDisabled("Components may be reused by multiple Loadouts.");
    }
    if(g_ComponentEditorAutoName&&(g_ComponentNameRegenerate||g_ComponentEditorDraft!=g_ComponentEditorBaseline)){
        const bool changed=!g_ComponentNameRequested||g_ComponentNameRequestedDraft!=g_ComponentEditorDraft;
        g_ComponentEditorName=AlterEgo::GW2API::SuggestLibraryComponentName(g_ComponentEditorKind,g_ComponentEditorDraft,changed);
        if(changed){g_ComponentNameRequestedDraft=g_ComponentEditorDraft;g_ComponentNameRequested=true;}
    }
    ImGui::TextUnformatted("Name");
    ImGui::SetNextItemWidth(-1);
    if (AlterEgo::UI::InputText("##component_name", g_ComponentEditorName)){
        g_ComponentEditorAutoName=false;
        g_ComponentEditorNameOrigin=AlterEgo::Composable::NameOrigin::Manual;
    }
    if (RenderActionButton("Regenerate Name##component_editor")) {
        g_ComponentEditorAutoName=true;g_ComponentNameRegenerate=true;
        g_ComponentEditorNameOrigin=AlterEgo::Composable::NameOrigin::Automatic;
        g_ComponentNameRequested=false;
        g_ComponentEditorName = AlterEgo::GW2API::SuggestLibraryComponentName(
            g_ComponentEditorKind, g_ComponentEditorDraft);
    }
    if(ImGui::GetContentRegionAvail().x>180.f){
        ImGui::SameLine();
        ImGui::TextDisabled(g_ComponentEditorAutoName?"Automatic":
            g_ComponentEditorNameOrigin==AlterEgo::Composable::NameOrigin::Manual?"Custom name":"Existing name");
    }
    // Cache candidate results by draft and committed revision. All match
    // checks use native exact equality and verified profession context.
    {
        using namespace AlterEgo;
        static ComponentJson matchedDraft;
        static std::string matchedKind, matchedId, matchedMode, matchedLoadout, similarName;
        static uint64_t matchedRevision = 0;
        static std::vector<NativeLibrary::Match> matches;
        static Composable::Document matchedDocument;
        const auto revision = GW2API::GetBuildLibraryRevision();
        if (revision != matchedRevision || matchedKind != g_ComponentEditorKind ||
            matchedId != g_ComponentEditorId || matchedMode != g_ComponentEditorMode ||
            matchedLoadout != g_ComponentEditorPrivateLoadoutId ||
            !NativeLibrary::ExactContent(matchedDraft, g_ComponentEditorDraft)) {
            matchedRevision = revision;
            matchedKind = g_ComponentEditorKind;
            matchedId = g_ComponentEditorId;
            matchedMode = g_ComponentEditorMode;
            matchedLoadout = g_ComponentEditorPrivateLoadoutId;
            matchedDraft = g_ComponentEditorDraft;
            matches.clear();
            similarName.clear();
            matchedDocument=Composable::Document{};
            auto& document=matchedDocument;
            std::string error;
            if (!matchedDraft.empty() &&
                Composable::FromJson(ComponentUISnapshot(), document, error)) {
                std::string profession;
                if (matchedMode == "copy_for_loadout") {
                    if (const auto* l = Composable::FindLoadout(document, matchedLoadout))
                        profession = Composable::ProfessionOf(document, *l);
                } else if (matchedKind == "skills") {
                    profession = Composable::StoredSkillsProfession(matchedDraft);
                    if(profession.empty())profession=NativeLibrary::VerifiedSkillsProfession(document, matchedId);
                }
                matches = NativeLibrary::EditIndex(document).Matches(matchedKind, matchedDraft, profession,true);
                matches.erase(std::remove_if(matches.begin(), matches.end(),
                    [&](const auto& m){ return m.id == matchedId; }), matches.end());
                if (matches.empty() && matchedMode == "create") {
                    auto group = document.components.find(matchedKind);
                    if (group != document.components.end())
                        for (const auto& item : group->second)
                            if (!NativeLibrary::ExactContent(item.data, matchedDraft) &&
                                Composable::Semantics::SimilarRequirements(matchedKind, item.data, matchedDraft)) {
                                similarName = item.name; break;
                            }
                }
            }
        }
        auto visibleMatches=matches;
        if(matchedMode=="copy_for_loadout"&&(matchedKind=="skills"||matchedKind=="legends"))
            NativeLibrary::FilterCurrentLoadoutMatches(matchedDocument,
                Composable::FindLoadout(matchedDocument,matchedLoadout),matchedKind,visibleMatches,GW2API::QualifiedEliteId);
        if (!visibleMatches.empty()) {
            ImGui::TextDisabled("Exact existing component%s", visibleMatches.size() == 1 ? "" : "s");
            if (AlterEgo::UI::BeginChild("##component_matches", ImVec2(0, std::min(96.0f,
                    ImGui::GetFrameHeightWithSpacing() * static_cast<float>(visibleMatches.size()) + 4.0f)), false)) {
                for (const auto& match : visibleMatches) {
                    ImGui::PushID(match.id.c_str());
                    const auto* part=ComponentUIFind(ComponentUISnapshot(),matchedKind,match.id);
                    const auto label=part?ComponentUIProfessionName(matchedKind,*part):match.name;
                    ImGui::TextWrapped("%s [%d Loadouts]",label.c_str(),ComponentUIEffectiveLoadoutCount(matchedKind,match.id));
                    if(part)NameOptionContext(part->value("name",match.name));
                    if (g_ComponentEditorMode == "create" || g_ComponentEditorMode == "copy_for_loadout") {
                        // Keep the action below the wrapped identity at narrow widths.
                        if (RenderActionButton("Use Existing##component_editor") && !childOpen && stanceReview.is_array() && ComponentUIEditorCanCommit()) {
                            if (g_ComponentEditorMode == "create") {
                                ComponentUIOpenLibrary(g_ComponentEditorKind, match.id);
                            } else {
                                ComponentUICommand cmd;
                                cmd.type = ComponentUICommand::ReuseEdited;
                                cmd.kind = g_ComponentEditorKind;
                                cmd.component_id = g_ComponentEditorId;
                                cmd.loadout_id = g_ComponentEditorPrivateLoadoutId;
                                cmd.candidate_id = match.id;
                                cmd.data = g_ComponentEditorDraft;
                                cmd.expected_revision = g_ComponentEditorRevision;
                                cmd.reviewedBaseStances=stanceReview;
                                g_ComponentCommand = std::move(cmd);
                                g_ComponentEditorSaveQueued = true;
                            }
                            g_ComponentEditorOpen = false;
                            ImGui::PopID();
                            ImGui::EndChild();
                            ImGui::End();
                            return;
                        }
                    }
                    ImGui::PopID();
                }
            }
            ImGui::EndChild();
            if (g_ComponentEditorMode == "edit")
                AlterEgo::UI::WrappedColoredText(ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),"Save keeps this component independent. Consolidate explicitly after saving.");
            else if (g_ComponentEditorMode == "duplicate" || g_ComponentEditorMode == "copy_for_loadout")
                AlterEgo::UI::WrappedColoredText(ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),"Save creates a separate component instead of reusing a match.");
        } else if (!similarName.empty()) {
            ImGui::TextDisabled("Similar functional totals: %s", similarName.c_str());
            if (ImGui::IsItemHovered())
                AlterEgo::UI::Hint("Exact saved fields differ. Both records remain independent.");
        }
    }
    const bool editorStale=g_ComponentEditorMode!="create"&&g_ComponentEditorRevision!=AlterEgo::GW2API::GetBuildLibraryRevision();
    const std::string footerError=editorStale?"Library changed. Cancel and reopen this editor before saving.":g_ComponentEditorError;
    {
        ImGui::Separator();
        AlterEgo::UI::BeginChild("##component_native_editor", ImVec2(0,-AlterEgo::UI::ActionFooterReserve("Save","Cancel",g_ComponentEditorSaveQueued,footerError.c_str())), false);
        RenderComponentNativeEditor(g_ComponentEditorKind, g_ComponentEditorId,
                                    g_ComponentEditorDraft);
        RenderComponentContextImpact(stanceReview,stanceReviewError);
        ImGui::EndChild();
    }
    const bool creating=g_ComponentEditorMode=="create"||g_ComponentEditorMode=="duplicate"||g_ComponentEditorMode=="copy_for_loadout";
    const bool dirty=ComponentEditorDirty();
    const bool named=!AlterEgo::Composable::ComponentNameKey(g_ComponentEditorName).empty();
    const bool skillReady=(g_ComponentEditorKind!="skills"||ComponentSkillsDraftReady(g_ComponentEditorDraft))&&
        (g_ComponentEditorKind!="base_build"||ComponentBaseDraftReady(g_ComponentEditorDraft));
    const bool canSave=AlterEgo::EditorLifecycle::CanSave(!childOpen&&!editorStale&&named&&g_ComponentEditorDraft.is_object()&&skillReady&&stanceReview.is_array(),dirty,creating,g_ComponentEditorSaveQueued);
    const auto editAction=AlterEgo::UI::SaveCancel("component_editor",canSave,"Save",
        editorStale?"Library changed. Cancel and reopen.":!named?"Enter a component name.":!skillReady?"Choose a profession compatible with the recorded component and owners.":"No changes to save.",
        g_ComponentEditorSaveQueued,footerError.c_str());
    if (editAction==AlterEgo::UI::EditAction::Save) {
        if (ComponentUIEditorCanCommit()) {
            ComponentUICommand cmd;
            cmd.kind = g_ComponentEditorKind;
            cmd.expected_revision = g_ComponentEditorMode=="create" ? 0 : g_ComponentEditorRevision;
            cmd.component_id = g_ComponentEditorId;
            cmd.name = g_ComponentEditorName;
            cmd.nameOrigin=g_ComponentEditorNameOrigin;
            cmd.generateName=g_ComponentEditorAutoName;
            cmd.reviewedBaseStances=stanceReview;
            if (g_ComponentEditorMode == "copy_for_loadout") {
                cmd.type = ComponentUICommand::CopyEditedForLoadout;
                cmd.loadout_id = g_ComponentEditorPrivateLoadoutId;
                cmd.data = g_ComponentEditorDraft;
            } else if (g_ComponentEditorMode == "create" ||
                g_ComponentEditorMode == "duplicate") {
                cmd.type = ComponentUICommand::Create;
                cmd.data = g_ComponentEditorDraft;
            } else {
                cmd.type = ComponentUICommand::EditShared;
                cmd.data = g_ComponentEditorDraft;
            }
            g_ComponentCommand = std::move(cmd);
            g_ComponentEditorSaveQueued = true;
            g_ComponentEditorOpen = false;
        }
    }
    if(childOpen)ImGui::PopItemFlag();
    const bool closeRequested=!childOpen&&(!windowOpen||g_ComponentCloseRequested||editAction==AlterEgo::UI::EditAction::Cancel||AlterEgo::UI::EditorEscape());
    g_ComponentCloseRequested=false;
    if(g_ComponentEditorOpen&&AlterEgo::UI::DiscardRequested("Discard component changes?",closeRequested,dirty,g_ComponentEditorSaveQueued)){
        g_ComponentEditorOpen=false;g_ComponentSlotOpen=false;
    }
    ImGui::End();
    if(g_ComponentEditorOpen&&g_ComponentSlotOpen)
        RenderComponentSlotEditor(g_ComponentEditorDraft,g_ComponentEditorKind,ComponentNativeProfession(g_ComponentEditorKind,g_ComponentEditorId,g_ComponentEditorDraft));
}
static bool ComponentUICompatible(const ComponentJson& doc,
                                  const ComponentJson& target,
                                  const std::string& kind,
                                  const ComponentJson& candidate,const AlterEgo::SavedBuild* draft=nullptr) {
    // Restrict cross-profession Build and Skills selection using the same
    // persisted or legacy owner evidence as the native assignment guard.
    const auto& refs = target["refs"];
    auto current = refs.find("base_build");
    if (current == refs.end() || !current->is_string()) return true;
    const auto* base = ComponentUIFind(doc, "base_build", current->get<std::string>());
    if (!base || !base->contains("data")) return true;
    const std::string profession =
        (*base)["data"].value("profession", std::string());
    if(!AlterEgo::Composable::KindApplies(kind,profession))return false;
    if(AlterEgo::Composable::IsCompanionKind(kind)){
        if(kind!="legends")return true;
        const auto* part=AlterEgo::Composable::Find(g_ComponentReferenceGraph,kind,candidate.value("id",std::string()));
        if(!part)return false;
        auto destination=base->at("data");
        if(draft)destination["specializations"]=AlterEgo::GW2API::EditorBuildSnapshot(*draft).value("specializations",ComponentJson::array());
        return AlterEgo::Composable::StancesReferenceAllowed(g_ComponentReferenceGraph,*part,destination,
            AlterEgo::GW2API::RevenantEliteContext,[](uint32_t id){return CanonicalCompanionIdentity(true,id);});
    }
    if (profession.empty()) return true;
    if (kind == "base_build")
        return candidate.contains("data") &&
               candidate["data"].value("profession", std::string()) == profession;
    if (kind != "skills") return true;
    const auto owner=g_ComponentSkillOwners.find(candidate.value("id",std::string()));
    if(owner==g_ComponentSkillOwners.end()||owner->second.conflict||owner->second.incomplete||owner->second.profession!=profession)return false;
    const auto elite=draft?AlterEgo::GW2API::QualifiedEliteId(draft->profession,
        {draft->specializations[0].spec_id,draft->specializations[1].spec_id,draft->specializations[2].spec_id}):
        AlterEgo::Composable::BaseElite(base->at("data"),AlterEgo::GW2API::QualifiedEliteId);
    if(!elite||AlterEgo::Composable::StoredSkillsElite(candidate.at("data"))!=elite)return false;
    if(profession=="Revenant"){
        auto projected=ComponentUIRevenantContext(doc,refs,kind,&candidate.at("data"));
        if(draft){
            projected["specializations"]=AlterEgo::GW2API::EditorBuildSnapshot(*draft).value("specializations",ComponentJson::array());
            const auto currentLegend=AlterEgo::LibraryRuntime::Draft().refs.find("legends");
            if(refs.value("legends",std::string())==(currentLegend==AlterEgo::LibraryRuntime::Draft().refs.end()?std::string{}:currentLegend->second))
                projected["legend_codes"]=draft->CompanionPayload(true);
        }
        if(AlterEgo::SkillEdit::HasDifferentRecordedPaletteContext(candidate.at("data"),
                projected.value("legend_codes",ComponentJson::array()),
                AlterEgo::SkillEdit::ThirdSpecialization(projected)))return false;
    }
    return true;
}

static void ComponentUIOpenLibrary(const std::string& kind, const std::string& id) {
    if(AlterEgo::LibraryRuntime::Draft().mode){if(APIDefs)APIDefs->GUI_SendAlert("Finish the current Loadout edit first.");return;}
    MarkNavigation();
    g_ComponentKindFilters.clear();
    if(AlterEgo::GroupBrowse::Reveal(g_ComponentCollapsedKinds,kind,true))SaveSession();
    g_ComponentPendingKind=-1;
    g_ComponentSelectedKind = kind;
    g_ComponentSelectedId = id;
    g_ComponentRevealId=AlterEgo::GroupBrowse::PathKey({kind,id});
    g_ComponentSearch.clear();g_ComponentUnusedOnly=false;
    g_LibraryCollection = 2;
}

static void PastePortableLoadout() {
    {
        const char* clipboard = ImGui::GetClipboardText();
        if (!clipboard || !*clipboard) {
            if (APIDefs) APIDefs->GUI_SendAlert("Clipboard is empty.");
        } else {
            try {
                const ComponentJson incoming = AlterEgo::Untrusted::ParseClipboard(clipboard);
                if (!incoming.is_object() ||
                    incoming.value("format", std::string()) !=
                        AlterEgo::Composable::kPortableLoadoutFormat) {
                    if (APIDefs) APIDefs->GUI_SendAlert(
                        "Clipboard is not an Alter Ego portable Loadout.");
                } else {
                    g_ComponentCommand = {ComponentUICommand::ImportPortableLoadout,
                        "", "", "", "", incoming};
                }
            } catch (...) {
                if (APIDefs) APIDefs->GUI_SendAlert("Invalid clipboard JSON.");
            }
        }
    }

}

static void CopyPortableLoadout(const std::string& loadoutId) {
    const auto& doc = ComponentUISnapshot();
        AlterEgo::Composable::Document current;
        std::string error;
        ComponentJson packet;
        if (AlterEgo::Composable::FromJson(doc, current, error) &&
            AlterEgo::Composable::ExportPortableLoadout(current, loadoutId,
                                                       packet, error)) {
            const std::string text = packet.dump(2);
            CopyToClipboard(text);
            if (APIDefs) APIDefs->GUI_SendAlert(
                "Portable Loadout copied with all referenced components.");
        } else if (APIDefs) APIDefs->GUI_SendAlert(
            "Could not export portable Loadout.");
}

static const ComponentJson* ComponentUIFindSet(const ComponentJson& doc,const std::string& id) {
    if(!id.empty()&&doc.contains("equipment_sets"))
        for(const auto& s:doc.at("equipment_sets"))if(s.value("id",std::string())==id)return &s;
    return nullptr;
}
static ReferenceMap ComponentUIRefs(const ComponentJson& owner) {
    return owner.at("refs").get<ReferenceMap>();
}
static std::string ComponentUIRef(const ReferenceMap& refs,const std::string& kind) {
    const auto it=refs.find(kind);return it==refs.end()?std::string():it->second;
}
static std::string ComponentUIRefName(const ComponentJson& doc,const std::string& kind,const std::string& id,const char* empty="Not set") {
    if(id.empty())return empty;
    const auto* part=ComponentUIFind(doc,kind,id);
    return part?ComponentUIProfessionName(kind,*part):"(missing)";
}
static bool BeginReferenceEditor(const ComponentJson& owner,bool isSet) {
    const bool parent=AlterEgo::LibraryRuntime::Draft().mode&&!isSet&&AlterEgo::LibraryRuntime::Draft().refsReady&&owner.value("id",std::string())==AlterEgo::LibraryRuntime::Draft().draftId;
    if(OtherLibraryEditorOpen()||(AlterEgo::LibraryRuntime::Draft().mode&&!parent)||AlterEgo::LibraryRuntime::Draft().gearDialogOpen){
        if(APIDefs)APIDefs->GUI_SendAlert("Finish the current Library editor first.");
        return false;
    }
    auto& e=g_ReferenceEditor;e={};
    e.open=true;e.isSet=isSet;e.revision=AlterEgo::GW2API::GetBuildLibraryRevision();
    e.id=owner.value("id",std::string());e.refs=e.originalRefs=ComponentUIRefs(owner);
    if(isSet)e.name=e.originalName=owner.value("name",e.id);
    else {
        e.name=owner.at("metadata").value("name",e.id);
        e.setId=e.originalSet=owner.value("equipment_set_id",std::string());
        e.fashionId=e.originalFashion=owner.value("fashion_id",std::string());
        if(AlterEgo::LibraryRuntime::Draft().mode&&AlterEgo::LibraryRuntime::Draft().refsReady&&e.id==AlterEgo::LibraryRuntime::Draft().draftId){
            e.parentDraft=true;e.revision=AlterEgo::LibraryRuntime::Draft().draftRevision;
            e.refs=e.originalRefs=AlterEgo::LibraryRuntime::Draft().refs;e.inherited=e.originalInherited=AlterEgo::LibraryRuntime::Draft().inheritedRefs;
            e.setId=e.originalSet=AlterEgo::LibraryRuntime::Draft().setId;
            e.fashionId=e.originalFashion=AlterEgo::LibraryRuntime::Draft().fashionId;
        }
    }
    return true;
}
static void BeginNewEquipmentSet(){
    if(LibraryDraftOpen()){if(APIDefs)APIDefs->GUI_SendAlert("Finish the current Library editor first.");return;}
    auto& e=g_ReferenceEditor;e={};
    e.open=true;e.isSet=true;e.newSet=true;
    e.revision=AlterEgo::GW2API::GetBuildLibraryRevision();
}
static void SelectDraftEquipmentSet(ReferenceEditorDraft& e,const ComponentJson& doc,const std::string& id) {
    if(e.setId==id)return;
    if(const auto* old=ComponentUIFindSet(doc,e.setId))
        for(const auto& [kind,ref]:ComponentUIRefs(*old)){
            const auto replacement=e.inherited.find(kind);
            e.refs[kind]=replacement==e.inherited.end()?ref:replacement->second;
        }
    e.inherited.clear();
    if(const auto* next=ComponentUIFindSet(doc,id))
        for(const auto& [kind,ref]:ComponentUIRefs(*next))e.refs.erase(kind);
    e.setId=id;e.confirmed=false;
}
static void DraftSelectEquipmentSet(const ComponentJson& doc,const std::string& id){SelectDraftEquipmentSet(g_ReferenceEditor,doc,id);}
static void RenderReferenceGroupLabel(const char* label) {
    ImGui::Spacing();ImGui::TextUnformatted(label);ImGui::Separator();
}
static void ComponentRowMenu(const ComponentJson& doc,const std::string& kind,const ComponentJson& item,bool reference=false,bool mutableActions=true);
static void ReferenceComponentActions(const ComponentJson& doc,const std::string& kind,const std::string& id,bool mutableActions){
    if(const auto* part=ComponentUIFind(doc,kind,id))
        if(ImGui::BeginPopupContextItem("##ref_actions")){
            ComponentRowMenu(doc,kind,*part,true,mutableActions);
            ImGui::EndPopup();
        }
}
static void RenderReferenceValue(const ComponentJson& doc,const std::string& kind,const std::string& id,bool inherited,bool mutableActions,const char* empty="Not set",bool frameAligned=false){
    const auto name=ComponentUIRefName(doc,kind,id,empty);
    const auto* part=ComponentUIFind(doc,kind,id);
    const bool exists=part!=nullptr;
    const auto profession=part?ComponentUIProfession(kind,part->at("data"),id):std::string{};
    const auto elite=part?ComponentUIElite(kind,part->at("data")):nullptr;
    auto* icon=profession.empty()?nullptr:AlterEgo::IconManager::GetIcon(elite?IdentityEliteIcon(elite):GetProfessionIconId(profession));
    const char* hint=inherited?"From Equipment Set. Right-click for actions.":"Right-click for actions.";
    if(AlterEgo::UI::ReferencePreviewRow("##reference",ComponentLabel(kind),name,inherited&&exists,hint,exists,frameAligned,
        icon&&icon->Resource?icon->Resource:nullptr,profession.empty()?0:ImGui::ColorConvertFloat4ToU32(GetProfessionColor(profession)))&&mutableActions)
        RequestLibraryRecord(2,id,kind);
    if(!exists)return;
    ReferenceComponentActions(doc,kind,id,mutableActions);
}
static bool RenderReferencePicker(const ComponentJson& doc,const ComponentJson* loadout,
    const std::string& kind,ReferenceMap& refs,bool allowOmit,bool inherited=false,bool parentDraft=false) {
    const auto ref=ComponentUIRef(refs,kind);
    auto label=(inherited?std::string("[Linked] "):std::string{})+ComponentUIRefName(doc,kind,ref,allowOmit?"Not included":"Not set");
    const auto* previewDraft=parentDraft&&loadout&&loadout->at("refs").value("base_build",std::string())==
        ComponentUIRef(AlterEgo::LibraryRuntime::Draft().refs,"base_build")?&AlterEgo::LibraryRuntime::Draft().draft:nullptr;
    bool showDraftIdentity=false;
    if((kind=="skills"||kind=="legends")&&loadout&&!ref.empty()){
        const auto* selected=ComponentUIFind(doc,kind,ref);
        const auto* draft=parentDraft&&loadout->at("refs").value("base_build",std::string())==
            ComponentUIRef(AlterEgo::LibraryRuntime::Draft().refs,"base_build")?&AlterEgo::LibraryRuntime::Draft().draft:nullptr;
        if(selected&&!ComponentUICompatible(doc,*loadout,kind,*selected,draft)){
            const auto elite=draft?AlterEgo::GW2API::QualifiedEliteId(draft->profession,
                {draft->specializations[0].spec_id,draft->specializations[1].spec_id,draft->specializations[2].spec_id}):std::nullopt;
            if(kind=="skills"&&draft&&draft->profession!="Revenant"&&elite&&
                ref==ComponentUIRef(AlterEgo::LibraryRuntime::Draft().refs,"skills")){
                // The selected source remains intact; the aggregate draft
                // already contains the pruned bar that will be requalified.
                const auto spec=*elite?AlterEgo::GW2API::GetSpecInfo(*elite):nullptr;
                label="Draft Skills ["+(spec?spec->name:draft->profession+" / Core")+"] (private on Save)";
                showDraftIdentity=true;
            }else if(kind=="legends"&&draft&&draft->profession=="Revenant"&&elite&&ref==ComponentUIRef(AlterEgo::LibraryRuntime::Draft().refs,"legends")&&
                !AlterEgo::NativeLibrary::ExactContent(AlterEgo::SkillEdit::StancePayload(AlterEgo::GW2API::EditorBuildSnapshot(*draft)),selected->at("data"))){
                label="Draft Stances (review on Save)";
                showDraftIdentity=true;
            }else label="Replacement required: "+label;
        }
    }
    bool changed=false;
    const auto* selectedPart=ComponentUIFind(doc,kind,ref);
    const auto profession=selectedPart?ComponentUIProfession(kind,selectedPart->at("data"),ref):std::string{};
    const auto elite=showDraftIdentity&&previewDraft?SavedBuildIdentityElite(*previewDraft):
        selectedPart?ComponentUIElite(kind,selectedPart->at("data")):nullptr;
    ImGui::SetNextItemWidth(-1);
    if(BeginProfessionIdentityCombo("##ref",label,profession,IdentityEliteIcon(elite))){
        if(allowOmit&&AlterEgo::UI::SelectableOption("Not included",ref.empty())&&!ref.empty()){
            refs.erase(kind);changed=true;
        }
        const auto group=doc.at("components").find(kind);
        if(group!=doc.at("components").end())for(const auto& part:*group){
            const auto* draft=parentDraft&&loadout&&loadout->at("refs").value("base_build",std::string())==
                ComponentUIRef(AlterEgo::LibraryRuntime::Draft().refs,"base_build")?&AlterEgo::LibraryRuntime::Draft().draft:nullptr;
            if(loadout&&!ComponentUICompatible(doc,*loadout,kind,part,draft))continue;
            const auto id=part.value("id",std::string());
            ImGui::PushID(id.c_str());
            const bool clicked=ComponentUISelectable(kind,part,"["+std::to_string(ComponentUIEffectiveLoadoutCount(kind,id))+"]","##"+id,id==ref,true);
            AlterEgo::UI::EntityContext("##entity_option_actions",[&]{ComponentRowMenu(doc,kind,part,true,false);});
            if(clicked&&id!=ref){
                refs[kind]=id;changed=true;
            }
            if(loadout&&AlterEgo::Composable::IsRevenantContextKind(kind)&&part.contains("data")&&ImGui::IsItemHovered()){
                auto projected=ComponentUIRevenantContext(doc,loadout->at("refs"),kind,&part.at("data"));
                if(draft&&kind!="base_build")projected["specializations"]=AlterEgo::GW2API::EditorBuildSnapshot(*draft).value("specializations",ComponentJson::array());
                if(draft&&kind!="legends"&&loadout->at("refs").value("legends",std::string())==ComponentUIRef(AlterEgo::LibraryRuntime::Draft().refs,"legends")){
                    const auto current=RevenantTypedContext(*draft,draft->CompanionSlots(true));
                    for(auto it=current.begin();it!=current.end();++it)
                        if(AlterEgo::Composable::RootFieldOwner(it.key(),current)=="legends")projected[it.key()]=it.value();
                }
                const auto warnings=AlterEgo::GW2API::RevenantContextWarnings(projected);
                if(!warnings.empty()){
                    std::string detail;for(const auto& warning:warnings){if(!detail.empty())detail+="\n";detail+=warning;}
                    AlterEgo::UI::DetailTooltip("Context warning",detail.c_str());
                }
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }else if(!ref.empty()){
        ImGui::PushID(ref.c_str());AlterEgo::UI::EntityContext("##ref_actions",[&]{
            if(const auto* part=ComponentUIFind(doc,kind,ref))ComponentRowMenu(doc,kind,*part,true,false);
            if(allowOmit){ImGui::Separator();if(AlterEgo::UI::MenuAction("Not Included",AlterEgo::UI::MenuIcon::Detach)){refs.erase(kind);changed=true;}}
        });ImGui::PopID();
    }
    return changed;
}
static std::string ComponentUIFashionName(const std::string& id){
    if(id.empty())return "None";
    for(const auto& look:g_FashionView.Looks())if(look.id==id)return look.name;
    return "(missing saved appearance)";
}
static constexpr int kEquipmentReferenceOrder[]={2,4,6,5,3,8,7,9};
static constexpr int kBuildReferenceOrder[]={0,1,10,11};
static void ReferenceTableColumns(){
    ImGui::TableSetupColumn("Category",ImGuiTableColumnFlags_WidthFixed,116.f);
    ImGui::TableSetupColumn("Selection",ImGuiTableColumnFlags_WidthStretch);
}
static void ReferenceLabel(const char* label){
    ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);
    ImGui::AlignTextToFramePadding();ImGui::TextUnformatted(label);
    ImGui::TableSetColumnIndex(1);
}
static void RenderEditableReferenceRows(const ComponentJson& doc,const ComponentJson* owner,ReferenceEditorDraft& e,const int* kinds,int count,bool locked=false){
    const auto* linked=e.isSet?nullptr:ComponentUIFindSet(doc,e.setId);
    ComponentJson candidate=owner?*owner:ComponentJson::object();
    for(int j=0;j<count;++j){
        const std::string kind=kComponentKinds[kinds[j]].kind;
        if(AlterEgo::Composable::IsCompanionKind(kind)){
            const auto* base=ComponentUIFind(doc,"base_build",ComponentUIRef(e.refs,"base_build"));
            if(!base||!AlterEgo::Composable::KindApplies(kind,base->at("data").value("profession",std::string())))continue;
        }
        ImGui::PushID(kind.c_str());
        if(linked&&linked->at("refs").contains(kind)){
            const auto original=linked->at("refs").value(kind,std::string());
            if(locked){
                const auto staged=e.inherited.find(kind);
                RenderReferenceValue(doc,kind,staged==e.inherited.end()?original:staged->second,true,false,"Not set",true);
            }else if(e.parentDraft){
                ReferenceLabel(ComponentLabel(kind));
                const auto staged=e.inherited.find(kind);
                ReferenceMap selection{{kind,staged==e.inherited.end()?original:staged->second}};
                candidate["refs"]=e.refs;
                if(RenderReferencePicker(doc,&candidate,kind,selection,false,true)){
                    if(selection.at(kind)==original)e.inherited.erase(kind);
                    else e.inherited[kind]=selection.at(kind);
                    e.confirmed=false;
                }
            }else RenderReferenceValue(doc,kind,original,true,false);
        }else if(locked){
            RenderReferenceValue(doc,kind,ComponentUIRef(e.refs,kind),false,false,
                e.isSet||AlterEgo::Composable::IsCompanionKind(kind)?"Not included":"Not set",true);
        }else{
            ReferenceLabel(ComponentLabel(kind));
            candidate["refs"]=e.refs;
            if(RenderReferencePicker(doc,e.isSet?nullptr:&candidate,kind,e.refs,e.isSet||AlterEgo::Composable::IsCompanionKind(kind),false,e.parentDraft))e.confirmed=false;
        }
        ImGui::PopID();
    }
}
static void RenderSetReferencePicker(const ComponentJson& doc,ReferenceEditorDraft& e){
    const auto* linked=ComponentUIFindSet(doc,e.setId);
    const auto label=linked?linked->value("name",e.setId):std::string("Independent components");
    ImGui::SetNextItemWidth(-1);
    if(AlterEgo::UI::BeginCombo("##draft_set",label.c_str())){
        if(AlterEgo::UI::SelectableOption("Independent components",e.setId.empty()))SelectDraftEquipmentSet(e,doc,"");
        if(doc.contains("equipment_sets"))for(const auto& set:doc.at("equipment_sets")){
            const auto id=set.value("id",std::string());
            ImGui::PushID(id.c_str());
            if(AlterEgo::UI::EntityOption((set.value("name",id)+"##"+id).c_str(),id==e.setId,[&]{CopyNameMenuItem(set.value("name",std::string{}),"Copy Name",true);}))SelectDraftEquipmentSet(e,doc,id);
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }else if(linked){ImGui::PushID(e.setId.c_str());AlterEgo::UI::EntityContext("##set_ref_copy",[&]{CopyNameMenuItem(label,"Copy Name",true);ImGui::Separator();if(AlterEgo::UI::MenuAction("Detach Set",AlterEgo::UI::MenuIcon::Detach))SelectDraftEquipmentSet(e,doc,"");});ImGui::PopID();}
}
static void RenderFashionReferencePicker(ReferenceEditorDraft& e){
    ImGui::SetNextItemWidth(-1);
    if(AlterEgo::UI::BeginCombo("##draft_fashion",ComponentUIFashionName(e.fashionId).c_str())){
        if(AlterEgo::UI::SelectableOption("None",e.fashionId.empty()))e.fashionId.clear();
        for(const auto& look:g_FashionView.Looks()){
            ImGui::PushID(look.id.c_str());
            if(AlterEgo::UI::EntityOption((look.name+"##"+look.id).c_str(),look.id==e.fashionId,[&]{g_FashionView.RenderFashionClipboardActions(look);}))e.fashionId=look.id;
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }else if(!e.fashionId.empty()){
        ImGui::PushID(e.fashionId.c_str());AlterEgo::UI::EntityContext("##fashion_ref_copy",[&]{for(const auto& look:g_FashionView.Looks())if(look.id==e.fashionId){g_FashionView.RenderFashionClipboardActions(look);break;}ImGui::Separator();if(AlterEgo::UI::MenuAction("None",AlterEgo::UI::MenuIcon::Detach))e.fashionId.clear();});ImGui::PopID();
    }
}
static void RenderEditableReferences(const ComponentJson& doc,const ComponentJson* owner,ReferenceEditorDraft& e,bool locked=false){
    if(!e.isSet){
        RenderReferenceGroupLabel("Build");
        if(ImGui::BeginTable("##draft_build",2,ImGuiTableFlags_SizingStretchProp)){
            ReferenceTableColumns();RenderEditableReferenceRows(doc,owner,e,kBuildReferenceOrder,IM_ARRAYSIZE(kBuildReferenceOrder),locked);ImGui::EndTable();
        }
    }
    RenderReferenceGroupLabel("Equipment");
    if(ImGui::BeginTable("##draft_equipment",2,ImGuiTableFlags_SizingStretchProp)){
        ReferenceTableColumns();
        if(!e.isSet){
            if(locked){
                const auto* set=ComponentUIFindSet(doc,e.setId);
                AlterEgo::UI::ReferencePreviewRow("##locked_set","Equipment Set",set?set->value("name",e.setId):"Independent components",false,nullptr,false,true);
            }else{ReferenceLabel("Equipment Set");RenderSetReferencePicker(doc,e);}
        }
        RenderEditableReferenceRows(doc,owner,e,kEquipmentReferenceOrder,IM_ARRAYSIZE(kEquipmentReferenceOrder),locked);
        if(!e.isSet){
            if(locked)AlterEgo::UI::ReferencePreviewRow("##locked_fashion","Fashion",ComponentUIFashionName(e.fashionId),false,nullptr,false,true);
            else{ReferenceLabel("Fashion");RenderFashionReferencePicker(e);}
        }
        ImGui::EndTable();
    }
}
static bool ApplyParentReferenceDraft(ReferenceEditorDraft& e){
    if(!AlterEgo::LibraryRuntime::Draft().mode||!AlterEgo::LibraryRuntime::Draft().refsReady||e.id!=AlterEgo::LibraryRuntime::Draft().draftId||AlterEgo::LibraryRuntime::Draft().gearDialogOpen){
        e.error="Parent Loadout draft is unavailable. Close gear editing first.";return false;
    }
    unsigned cleared=0;
    if(!AlterEgo::GW2API::RebaseLoadoutDraft(AlterEgo::LibraryRuntime::Draft().draft,AlterEgo::LibraryRuntime::Draft().setId,AlterEgo::LibraryRuntime::Draft().fashionId,AlterEgo::LibraryRuntime::Draft().refs,e.setId,e.fashionId,e.refs,e.revision,e.error,AlterEgo::LibraryRuntime::Draft().inheritedRefs,e.inherited,&cleared,&AlterEgo::LibraryRuntime::Draft().automaticSkillPruning))return false;
    if(cleared&&APIDefs)APIDefs->GUI_SendAlert("Incompatible skills cleared from the Loadout draft. Choose replacements.");
    AlterEgo::LibraryRuntime::Draft().refs=e.refs;AlterEgo::LibraryRuntime::Draft().inheritedRefs=e.inherited;AlterEgo::LibraryRuntime::Draft().setId=e.setId;AlterEgo::LibraryRuntime::Draft().fashionId=e.fashionId;
    AlterEgo::LibraryRuntime::Draft().infusionSlotDraft.reset();AlterEgo::LibraryRuntime::Draft().infusionTotalsDraft.reset();
    AlterEgo::LibraryRuntime::Draft().sharedKinds.clear();AlterEgo::LibraryRuntime::Draft().sharedReferenceKinds.clear();g_LibDetailsFetched=false;MarkEditDirty();return true;
}
static bool ReferenceEditorDirty(const ReferenceEditorDraft& e){
    return e.refs!=e.originalRefs||e.inherited!=e.originalInherited||(e.isSet?e.name!=e.originalName:e.setId!=e.originalSet||e.fashionId!=e.originalFashion);
}
static void RenderReferenceEditor(){
    using namespace AlterEgo;
    auto& e=g_ReferenceEditor;
    if(!e.open)return;
    const char* popup=e.newSet?"New Equipment Set###ae_reference_editor":e.isSet?"Edit Equipment Set###ae_reference_editor":"Edit Loadout Components###ae_reference_editor";
    UI::ContentSizedWindow(580.f);
    bool windowOpen=true;
    if(!UI::BeginEditorWindow(popup,&windowOpen,ImGuiWindowFlags_AlwaysAutoResize)){
        if(!windowOpen)e.closeRequested=true;
        ImGui::End();return;
    }
    const auto& doc=ComponentUISnapshot();
    const auto* owner=e.isSet?ComponentUIFindSet(doc,e.id):ComponentUIFindLoadout(doc,e.id);
    const bool stale=e.revision!=GW2API::GetBuildLibraryRevision()||(!e.newSet&&!owner);
    if(!e.isSet)ImGui::TextWrapped("%s",e.name.c_str());
    if(stale)ImGui::TextWrapped("Library changed. Cancel and reopen to avoid overwriting newer changes.");
    if(e.isSet){ImGui::SetNextItemWidth(-1);UI::InputText("Name",e.name);}
    if((owner||e.newSet)&&doc.contains("components"))RenderEditableReferences(doc,owner,e);
    if(!e.isSet)RenderRevenantContextWarnings(ComponentUIRevenantContext(doc,ComponentJson(e.refs)));
    int users=0;bool adding=false;
    if(e.isSet&&owner){
        for(const auto& l:doc.at("loadouts"))if(l.value("equipment_set_id",std::string())==e.id)++users;
        for(const auto& [kind,id]:e.refs)if(!e.originalRefs.count(kind))adding=true;
        ImGui::Spacing();ImGui::TextWrapped("Save changes the shared set for %d linked Loadout(s). Removing a category preserves its previous selection on each Loadout.",users);
        if(adding&&users)ImGui::Checkbox("Replace independent selections in linked Loadouts",&e.confirmed);
    }
    const bool dirty=ReferenceEditorDirty(e);
    const bool valid=!stale&&dirty&&(!e.isSet||(!e.refs.empty()&&!Composable::ComponentNameKey(e.name).empty()&&(!adding||!users||e.confirmed)));
    if(e.isSet&&e.refs.empty())ImGui::TextDisabled("Include at least one equipment category.");
    if(e.parentDraft)ImGui::TextWrapped("Apply stages selections in the Loadout draft. The top Save commits all changes; Cancel discards them.");
    else if(!e.isSet&&ComponentUIRef(e.refs,"base_build")!=ComponentUIRef(e.originalRefs,"base_build"))
        ImGui::TextWrapped("Changing Base Build clears verified incompatible skills and privately replaces Skills when necessary. Existing saved Skills are preserved.");
    const auto action=UI::SaveCancel("reference_editor",valid,e.parentDraft?"Apply":"Save",
        stale?"Library changed. Cancel and reopen.":!dirty?"No changes to save.":!e.refs.size()&&e.isSet?"Include an equipment category.":"Review the required fields and shared replacement consent.",
        e.queued,e.error.c_str());
    if(action==UI::EditAction::Save){
        if(e.parentDraft){
            if(ApplyParentReferenceDraft(e))e.open=false;
        }else{
            g_ComponentCommand={e.newSet?ComponentUICommand::CreateSet:e.isSet?ComponentUICommand::SaveSetDraft:ComponentUICommand::SaveReferences,e.id,"",e.setId,e.name,
                ComponentJson{{"refs",e.refs},{"fashion",e.fashionId}},e.revision};
            e.queued=true;e.open=false;
        }
    }
    const bool closeRequested=!windowOpen||e.closeRequested||action==UI::EditAction::Cancel||UI::EditorEscape();e.closeRequested=false;
    if(e.open&&UI::DiscardRequested("Discard reference changes?",closeRequested,dirty,e.queued))e={};
    ImGui::End();
}
// Read-only references share the same menu/action dispatcher as the Components collection.
static void RenderReferencePreviewRow(const ComponentJson& doc,const std::string& kind,const std::string& ref,
    const std::string&,bool inherited,bool actions,const char* empty="Not set"){
    ImGui::PushID(kind.c_str());
    RenderReferenceValue(doc,kind,ref,inherited,actions,empty);
    ImGui::PopID();
}
static void RenderLoadoutComponentSelectors(const std::string& loadoutId) {
    using namespace AlterEgo;
    const auto& doc=ComponentUISnapshot();
    const auto* l=ComponentUIFindLoadout(doc,loadoutId);if(!l)return;
    static bool wasEditing=false;
    static std::string lastId,inlineError;
    const bool editing=AlterEgo::LibraryRuntime::Draft().mode&&AlterEgo::LibraryRuntime::Draft().refsReady&&loadoutId==AlterEgo::LibraryRuntime::Draft().draftId;
    if(editing&&(!wasEditing||lastId!=loadoutId))inlineError.clear();
    if(lastId!=loadoutId)inlineError.clear();
    lastId=loadoutId;wasEditing=editing;
    ImGui::PushID(loadoutId.c_str());
    ImGui::PushID("##loadout_selector");
    bool expanded=GroupBrowse::Expanded(g_LibDetailSectionOverrides,"components",false);
    bool toggle=CompletionTheme::CenteredSectionToggle(expanded,"Loadout Components");
    CompletionTheme::SectionHeading("Loadout Components",nullptr);
    const auto heading=CompletionTheme::BeginHeadingTarget("##section_heading_target");
    toggle=ImGui::IsItemClicked(ImGuiMouseButton_Left)||toggle;
    CompletionTheme::EndHeadingTarget(heading);
    ImGui::PopID();
    if(toggle&&GroupBrowse::Toggle(g_LibDetailSectionOverrides,"components")){
        expanded=GroupBrowse::Expanded(g_LibDetailSectionOverrides,"components",false);
        SaveSession();
    }
    if(!expanded){ImGui::PopID();return;}
    if(editing){
        const bool locked=AlterEgo::LibraryRuntime::Draft().gearDialogOpen;
        ReferenceEditorDraft e;e.parentDraft=true;e.id=loadoutId;e.revision=AlterEgo::LibraryRuntime::Draft().draftRevision;e.refs=AlterEgo::LibraryRuntime::Draft().refs;e.inherited=AlterEgo::LibraryRuntime::Draft().inheritedRefs;e.setId=AlterEgo::LibraryRuntime::Draft().setId;e.fashionId=AlterEgo::LibraryRuntime::Draft().fashionId;
        RenderEditableReferences(doc,l,e,locked);
        if(!locked&&(e.refs!=AlterEgo::LibraryRuntime::Draft().refs||e.inherited!=AlterEgo::LibraryRuntime::Draft().inheritedRefs||e.setId!=AlterEgo::LibraryRuntime::Draft().setId||e.fashionId!=AlterEgo::LibraryRuntime::Draft().fashionId)){
            if(ApplyParentReferenceDraft(e))inlineError.clear();
            else inlineError=e.error.empty()?"Cannot apply reference change; review the selected component.":e.error;
        }
        if(AlterEgo::LibraryRuntime::Draft().draft.profession=="Revenant")RenderRevenantContextWarnings(RevenantTypedContext(AlterEgo::LibraryRuntime::Draft().draft,AlterEgo::LibraryRuntime::Draft().draft.CompanionSlots(true)));
        if(!inlineError.empty())ImGui::TextWrapped("%s",inlineError.c_str());
        ImGui::PopID();return;
    }
    const auto direct=editing?AlterEgo::LibraryRuntime::Draft().refs:ComponentUIRefs(*l);
    const auto linkedId=editing?AlterEgo::LibraryRuntime::Draft().setId:l->value("equipment_set_id",std::string());
    const auto* linked=ComponentUIFindSet(doc,linkedId);
    auto inherited=linked?ComponentUIRefs(*linked):ReferenceMap{};
    if(editing)for(const auto& [kind,id]:AlterEgo::LibraryRuntime::Draft().inheritedRefs)inherited[kind]=id;
    const bool actions=!AlterEgo::LibraryRuntime::Draft().mode;
    if(AlterEgo::LibraryRuntime::Draft().mode)ImGui::TextDisabled("Close gear editing or reopen the Loadout draft to change references.");
    RenderReferenceGroupLabel("Build");
    if(ImGui::BeginTable("##loadout_build_refs",2,ImGuiTableFlags_SizingStretchProp)){
        ReferenceTableColumns();
        for(int i:kBuildReferenceOrder){
            const std::string kind=kComponentKinds[i].kind;
            if(AlterEgo::Composable::IsCompanionKind(kind)){
                const auto* base=ComponentUIFind(doc,"base_build",ComponentUIRef(direct,"base_build"));
                if(!base||!AlterEgo::Composable::KindApplies(kind,base->at("data").value("profession",std::string())))continue;
            }
            RenderReferencePreviewRow(doc,kind,ComponentUIRef(direct,kind),loadoutId,false,actions);
        }
        ImGui::EndTable();
    }
    RenderReferenceGroupLabel("Equipment");
    static std::string setName;
    static std::set<std::string> setKinds;
    static uint64_t setDraftRevision=0;
    bool nameSet=false;
    if(ImGui::BeginTable("##loadout_equipment_refs",2,ImGuiTableFlags_SizingStretchProp)){
        ReferenceTableColumns();
        ImGui::PushID("equipment_set");
        const std::string setLabel=linked?linked->value("name",linkedId):"Independent components";
        if(UI::ReferencePreviewRow("##reference","Equipment Set",setLabel,false,"Right-click for Equipment Set actions.")&&actions&&linked){
            RequestLibraryRecord(3,linkedId);
        }
        if(ImGui::BeginPopupContextItem("##set_actions")){
            if(linked){
                if(actions&&AlterEgo::UI::MenuAction("Open in Equipment Sets",AlterEgo::UI::MenuIcon::Open)){RequestLibraryRecord(3,linkedId);}
                if(actions&&AlterEgo::UI::MenuAction("Edit Shared Set",AlterEgo::UI::MenuIcon::Edit))BeginReferenceEditor(*linked,true);
                if(actions&&AlterEgo::UI::MenuAction("Detach Set",AlterEgo::UI::MenuIcon::Detach)){if(BeginReferenceEditor(*l,false))DraftSelectEquipmentSet(doc,"");}
                CopyNameMenuItem(setLabel,"Copy Name",true);
            }
            if(actions&&AlterEgo::UI::MenuAction(linked?"Create Separate Set":"Save as Equipment Set",AlterEgo::UI::MenuIcon::Duplicate)){
                setName=(linked?setLabel:l->at("metadata").value("name",loadoutId))+(linked?" - Copy":" - Equipment");
                setKinds.clear();
                for(const auto& [kind,id]:(linked?inherited:direct))if(Composable::IsEquipmentKind(kind))setKinds.insert(kind);
                setDraftRevision=GW2API::GetBuildLibraryRevision();nameSet=true;
            }
            ImGui::EndPopup();
        }
        ImGui::PopID();
        for(int i:kEquipmentReferenceOrder){
            const std::string kind=kComponentKinds[i].kind;
            const bool shared=inherited.count(kind)!=0;
            RenderReferencePreviewRow(doc,kind,ComponentUIRef(shared?inherited:direct,kind),loadoutId,shared,actions);
        }
        ImGui::PushID("fashion_ref");
        const auto fashionId=editing?AlterEgo::LibraryRuntime::Draft().fashionId:l->value("fashion_id",std::string());
        int index=-1;
        for(int i=0;i<(int)g_FashionView.Looks().size();++i)if(g_FashionView.Looks()[i].id==fashionId){index=i;break;}
        if(index<0)UI::ReferencePreviewRow("##reference","Fashion",ComponentUIFashionName(fashionId),false,nullptr,false);
        else{
            const auto& look=g_FashionView.Looks()[index];
            if(UI::ReferencePreviewRow("##reference","Fashion",look.name,false,"Right-click for Fashion actions.")&&actions){RequestLibraryRecord(1,look.id);}
            if(ImGui::BeginPopupContextItem("##fashion_actions")){
                if(actions&&AlterEgo::UI::MenuAction("Open in Fashion",AlterEgo::UI::MenuIcon::Open)){RequestLibraryRecord(1,look.id);}
                if(actions&&AlterEgo::UI::MenuAction("Edit Fashion",AlterEgo::UI::MenuIcon::Edit,!g_FashionView.view.dialog,"Save or cancel the current Fashion draft first."))g_FashionView.RunFashionAction(FashionAction::Edit,look);
                g_FashionView.RenderFashionClipboardActions(look);ImGui::EndPopup();
            }
        }
        ImGui::PopID();ImGui::EndTable();
    }
    if(nameSet)ImGui::OpenPopup("Name equipment set##loadout");
    if(ImGui::BeginPopupModal("Name equipment set##loadout",nullptr,ImGuiWindowFlags_AlwaysAutoResize)){
        UI::InputText("Name",setName);
        for(const auto& entry:kComponentKinds)if(Composable::IsEquipmentKind(entry.kind)){
            bool included=setKinds.count(entry.kind)!=0;
            if(ImGui::Checkbox(entry.label,&included)){if(included)setKinds.insert(entry.kind);else setKinds.erase(entry.kind);}
        }
        ImGui::TextWrapped("Save creates and links a separate named set. Existing component payloads remain shared.");
        const auto action=UI::SaveCancel("new_set",actions&&!setKinds.empty()&&!Composable::ComponentNameKey(setName).empty()&&setDraftRevision==GW2API::GetBuildLibraryRevision());
        if(action==UI::EditAction::Save){
            g_ComponentCommand={ComponentUICommand::SaveSet,loadoutId,"","",setName,ComponentJson(setKinds),setDraftRevision};
            ImGui::CloseCurrentPopup();
        }else if(action==UI::EditAction::Cancel)ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::PopID();
}

static void SourceReviewChanges(const ComponentJson& before,const ComponentJson& after,
    const std::string& path,std::vector<std::array<std::string,3>>& rows){
    if(before==after)return;
    if(before.is_object()&&after.is_object()){
        std::set<std::string> keys;
        for(auto it=before.begin();it!=before.end();++it)keys.insert(it.key());
        for(auto it=after.begin();it!=after.end();++it)keys.insert(it.key());
        for(const auto& key:keys){
            if(key=="chat_link"||key=="ae2_code")continue;
            SourceReviewChanges(before.contains(key)?before.at(key):ComponentJson(),
                after.contains(key)?after.at(key):ComponentJson(),path.empty()?key:path+" / "+key,rows);
        }
        return;
    }
    auto value=[](const ComponentJson& v){return v.is_null()?std::string("(not recorded)"):v.is_string()?v.get<std::string>():v.dump();};
    rows.push_back({path,value(before),value(after)});
}
static void RenderLoadoutSaveReview(){
    using namespace AlterEgo;
    static ComponentJson review=ComponentJson::array();
    static std::string error;
    static std::vector<std::array<std::string,3>> sourceChanges;
    if(AlterEgo::LibraryRuntime::Draft().reviewPending){
        AlterEgo::LibraryRuntime::Draft().reviewPending=false;
        error.clear();sourceChanges.clear();AlterEgo::LibraryRuntime::Draft().reviewedSkillPlan.clear();
        AlterEgo::LibraryRuntime::Draft().sharedKinds.clear();AlterEgo::LibraryRuntime::Draft().sharedReferenceKinds.clear(); // no implicit consent from an earlier attempt
        if(!AlterEgo::LibraryRuntime::Draft().mode||!AlterEgo::LibraryRuntime::Draft().refsReady||AlterEgo::LibraryRuntime::Draft().gearDialogOpen)return;
        // Resolve late-arriving metadata once at the review boundary, not
        // during the modal or after explicit shared-owner consent.
        if(GW2API::ResolvePendingDraftSkillPruning(AlterEgo::LibraryRuntime::Draft().draft,AlterEgo::LibraryRuntime::Draft().automaticSkillPruning)){
            MarkEditDirty();
            if(APIDefs)APIDefs->GUI_SendAlert("Newly verified incompatible skills cleared before review.");
        }
        if(AlterEgo::LibraryRuntime::Draft().sourceRefreshDraft)SourceReviewChanges(AlterEgo::LibraryRuntime::Draft().baseline,GW2API::EditorBuildSnapshot(AlterEgo::LibraryRuntime::Draft().draft),"",sourceChanges);
        if(!GW2API::ReviewUnifiedLoadout(AlterEgo::LibraryRuntime::Draft().draft,AlterEgo::LibraryRuntime::Draft().setId,AlterEgo::LibraryRuntime::Draft().fashionId,AlterEgo::LibraryRuntime::Draft().refs,AlterEgo::LibraryRuntime::Draft().draftRevision,review,error,AlterEgo::LibraryRuntime::Draft().sourceRefreshDraft,AlterEgo::LibraryRuntime::Draft().inheritedRefs,&AlterEgo::LibraryRuntime::Draft().reviewedSkillPlan)){
            if(error.empty())error="Could not review the Loadout draft.";
            ImGui::OpenPopup("Review Loadout changes##ae_unified_review");
        }else if(review.empty()&&!AlterEgo::LibraryRuntime::Draft().sourceRefreshDraft)AlterEgo::LibraryRuntime::Draft().savePending=true;
        else ImGui::OpenPopup("Review Loadout changes##ae_unified_review");
    }
    if(!ImGui::BeginPopupModal("Review Loadout changes##ae_unified_review",nullptr,ImGuiWindowFlags_AlwaysAutoResize))return;
    const bool valid=AlterEgo::LibraryRuntime::Draft().mode&&AlterEgo::LibraryRuntime::Draft().refsReady&&!AlterEgo::LibraryRuntime::Draft().gearDialogOpen&&
        AlterEgo::LibraryRuntime::Draft().draftRevision==GW2API::GetBuildLibraryRevision()&&error.empty();
    if(!error.empty())ImGui::TextWrapped("%s",error.c_str());
    else if(!valid)ImGui::TextWrapped("Library changed. Cancel this review and reopen the Loadout editor.");
    else{
        if(AlterEgo::LibraryRuntime::Draft().sourceRefreshDraft){
            ImGui::TextWrapped("Confirm the staged source refresh. Omitted fields are retained; no data has been saved yet.");
            ImGui::Text("%zu changed fields",sourceChanges.size());
            if(AlterEgo::UI::BeginChild("##source_review_diff",ImVec2(520,180),true)){
                for(const auto& row:sourceChanges){
                    ImGui::TextWrapped("%s",row[0].c_str());
                    ImGui::TextDisabled("Before: %s",row[1].c_str());ImGui::TextWrapped("After: %s",row[2].c_str());
                    ImGui::Separator();
                }
                for(const auto& note:AlterEgo::LibraryRuntime::Draft().sourceRefreshNotes)ImGui::BulletText("%s",note.c_str());
            }
            ImGui::EndChild();
        }
        ImGui::TextWrapped("Private changes affect only this Loadout. Choose shared editing only if every listed owner should change.");
        for(const auto& row:review){
            const auto kind=row.value("kind",std::string()),name=row.value("name",std::string()),reuse=row.value("reuse",std::string());
            if(kind=="revenant_context"){
                for(const auto& warning:row.at("warnings")){
                    ImGui::PushStyleColor(ImGuiCol_Text,UI::WarningText);
                    ImGui::TextWrapped("%s",warning.get<std::string>().c_str());
                    ImGui::PopStyleColor();
                }
                continue;
            }
            const bool shared=row.value("shared",false);
            ImGui::PushID(kind.c_str());
            RenderSectionHeader(ComponentLabel(kind),UI::SectionGold);
            if(!name.empty())ImGui::TextWrapped("%s",name.c_str());
            const bool reference=row.value("reference",false);
            auto& sharedChoices=reference?AlterEgo::LibraryRuntime::Draft().sharedReferenceKinds:AlterEgo::LibraryRuntime::Draft().sharedKinds;
            const bool useShared=sharedChoices.count(kind)!=0;
            const std::string privateLabel=reference||reuse.empty()?"Only this Loadout":"Reuse "+reuse;
            if(!row.value("shared_blocked",std::string()).empty()){
                sharedChoices.erase(kind);
                ImGui::TextWrapped("Only this Loadout: %s",row.at("shared_blocked").get<std::string>().c_str());
            }else if(row.value("private_only",false)){
                sharedChoices.erase(kind);
                ImGui::TextWrapped("Specialization changed. %s; the original Skills component is preserved.",privateLabel.c_str());
            }else if(shared){
                if(ImGui::RadioButton((privateLabel+"##private").c_str(),!useShared))sharedChoices.erase(kind);
                const auto label=reference
                    ?"Replace shared set reference ("+std::to_string(row.value("loadouts",0))+" Loadouts)"
                    :"Edit shared ("+std::to_string(row.value("loadouts",0))+" Loadouts)";
                if(ImGui::RadioButton((label+"##shared").c_str(),useShared))sharedChoices.insert(kind);
                if(useShared&&row.contains("affected"))for(const auto& owner:row.at("affected")){
                    ImGui::Bullet();ImGui::TextWrapped("%s",owner.get<std::string>().c_str());
                }
                if(row.value("set_users",0)>1&&!useShared)
                    ImGui::TextDisabled("Private changes may copy the linked Equipment Set.");
            }else if(reference)ImGui::TextWrapped("Replace reference for this Loadout.");
            else if(!reuse.empty())ImGui::TextWrapped("Reuse identical component: %s",reuse.c_str());
            ImGui::PopID();
        }
    }
    const auto action=UI::SaveCancel("unified_review",valid,"Save","Resolve the review before saving.");
    if(action==UI::EditAction::Save){AlterEgo::LibraryRuntime::Draft().savePending=true;ImGui::CloseCurrentPopup();}
    else if(action==UI::EditAction::Cancel||UI::EditorEscape()){AlterEgo::LibraryRuntime::Draft().sharedKinds.clear();AlterEgo::LibraryRuntime::Draft().sharedReferenceKinds.clear();ImGui::CloseCurrentPopup();}
    ImGui::EndPopup();
}

// Both surfaces invoke one action dispatcher; destructive confirmation is
// owned by the page rather than a row popup or a transient item pointer.
enum class ComponentAction { Edit, Rename, Regenerate, Duplicate, Copy, Delete };
struct ComponentDeleteDraft {std::string kind,id,name;uint64_t revision=0;bool pending=false;std::string error;};
static ComponentDeleteDraft g_ComponentDelete;
static void RunComponentAction(ComponentAction action,const std::string& kind,const ComponentJson& item){
    const auto id=item.value("id",std::string()),name=item.value("name",id);
    if(action!=ComponentAction::Copy&&LibraryDraftOpen()){
        if(APIDefs)APIDefs->GUI_SendAlert("Finish the current Library editor first.");return;
    }
    switch(action){
    case ComponentAction::Edit:ComponentUIStartEditor("edit",kind,id,&item);break;
    case ComponentAction::Rename:
    case ComponentAction::Regenerate:
    case ComponentAction::Duplicate:{
        using Mode=AlterEgo::UI::NameActionDraft::Mode;
        using Origin=AlterEgo::Composable::NameOrigin;
        auto origin=Origin::Unknown;AlterEgo::Composable::DecodeNameOrigin(item,origin);
        const auto mode=AlterEgo::Composable::IsAutomaticName(origin)?Mode::Automatic:
            origin==Origin::Manual?Mode::Custom:Mode::Existing;
        g_ComponentNameKind=kind;g_ComponentNameTarget={id,name,AlterEgo::GW2API::GetBuildLibraryRevision()};
        g_ComponentNameAction.Start(name,action==ComponentAction::Duplicate,mode);
        if(action==ComponentAction::Regenerate)g_ComponentNameAction.Regenerate(ComponentUIRegeneratedName(kind,id,item));
        break;
    }
    case ComponentAction::Copy:{
        AlterEgo::Composable::Component exported;
        exported.name=name;exported.data=item.at("data");
        AlterEgo::Composable::DecodeNameOrigin(item,exported.nameOrigin);
        const auto portable=AlterEgo::Composable::ExportComponent(kind,exported).dump(2);
        CopyToClipboard(portable);break;
    }
    case ComponentAction::Delete:
        if(!ComponentUIUsage(ComponentUISnapshot(),kind,id))
            g_ComponentDelete={kind,id,name,AlterEgo::GW2API::GetBuildLibraryRevision(),true};
        break;
    }
}
static void ImportComponentClipboard(){
    if(LibraryDraftOpen()){if(APIDefs)APIDefs->GUI_SendAlert("Finish the current Library editor first.");return;}
    const char* clipboard=ImGui::GetClipboardText();
    g_ComponentStatus.clear();
    if(!clipboard||!*clipboard){g_ComponentStatus="Clipboard is empty.";return;}
    try{
        const auto packet=AlterEgo::Untrusted::ParseClipboard(clipboard);
        std::string kind,error;AlterEgo::Composable::Component imported;
        if(!AlterEgo::Composable::ImportComponent(packet,kind,imported,error))g_ComponentStatus=error;
        else{
            g_ComponentCommand={ComponentUICommand::ImportPortableComponent,"",kind,"",imported.name,packet};
        }
    }catch(const std::exception& e){g_ComponentStatus="Invalid or oversized component clipboard.";}
}
static constexpr int kComponentGroupOrder[]={0,1,10,11,4,2,6,5,3,8,7,9};
static void ComponentCreationMenu(const std::string& category={}){
    using namespace AlterEgo::UI;
    if(category.empty()){
        if(BeginActionMenu("New",MenuIcon::New)){
            for(int i:kComponentGroupOrder)if(ImGui::MenuItem(kComponentKinds[i].label))
                ComponentUIStartEditor("create",kComponentKinds[i].kind,"",nullptr);
            ImGui::EndMenu();
        }
    }else if(MenuAction("New",MenuIcon::New))ComponentUIStartEditor("create",category,"",nullptr);
    if(MenuAction("Paste",MenuIcon::Paste))ImportComponentClipboard();
}
static void ComponentRowMenu(const ComponentJson& doc,const std::string& kind,const ComponentJson& item,bool reference,bool mutableActions){
    using namespace AlterEgo::UI;
    const auto id=item.value("id",std::string()),name=item.value("name",id);
    if(!reference&&mutableActions){ComponentCreationMenu(kind);ImGui::Separator();}
    if(mutableActions){
        if(reference)RenderComponentOpenAction(kind,id);
        if(MenuAction(reference?"Edit Shared":"Edit",MenuIcon::Edit))RunComponentAction(ComponentAction::Edit,kind,item);
        if(MenuAction("Rename",MenuIcon::Rename))RunComponentAction(ComponentAction::Rename,kind,item);
        if(MenuAction("Duplicate",MenuIcon::Duplicate))RunComponentAction(ComponentAction::Duplicate,kind,item);
        ImGui::Separator();
    }
    CopyNameMenuItem(name,"Copy Name",true);
    if(MenuAction("Copy Component",MenuIcon::Copy))RunComponentAction(ComponentAction::Copy,kind,item);
    if(mutableActions){
        ImGui::Separator();
        if(MenuAction("Regenerate Name",MenuIcon::Regenerate))RunComponentAction(ComponentAction::Regenerate,kind,item);
    }
    if(!reference&&mutableActions){
        ImGui::Separator();
        const char* reason="Used by a Loadout or Equipment Set. Remove or replace it there first.";
        if(MenuAction("Delete",MenuIcon::Delete,ComponentUIUsage(doc,kind,id)==0,reason))RunComponentAction(ComponentAction::Delete,kind,item);
    }
}
static void RenderComponentDeleteConfirm(const ComponentJson& doc){
    auto& d=g_ComponentDelete;
    if(d.pending){d.pending=false;ImGui::OpenPopup("Delete unused component##ae");}
    if(!AlterEgo::UI::BeginConfirmationModal("Delete unused component##ae","Delete"))return;
    const bool valid=d.revision==AlterEgo::GW2API::GetBuildLibraryRevision()&&
        ComponentUIFind(doc,d.kind,d.id)&&ComponentUIUsage(doc,d.kind,d.id)==0;
    ImGui::TextWrapped("Delete %s?",d.name.c_str());
    if(!valid)ImGui::TextWrapped("Library changed or the component is referenced. Cancel and review again.");
    const auto action=AlterEgo::UI::ConfirmCancel("component_delete",valid,"Delete","Library changed or referenced.",d.error.c_str());
    if(action==AlterEgo::UI::EditAction::Save){
        if(AlterEgo::GW2API::DeleteUnusedLoadoutComponent(d.kind,d.id,d.revision)){
            if(g_ComponentSelectedKind==d.kind&&g_ComponentSelectedId==d.id)g_ComponentSelectedId.clear();
            d={};ImGui::CloseCurrentPopup();
        }else d.error="Could not delete the component. Original data retained.";
    }else if(action==AlterEgo::UI::EditAction::Cancel||AlterEgo::UI::EditorEscape()){d={};ImGui::CloseCurrentPopup();}
    ImGui::EndPopup();
}
static bool SelectComponentOwnerLoadout(const char* id,const ComponentJson& doc,const ComponentJson& loadout,
    const std::string& name,const std::string& trailing={}){
    const auto* base=ComponentUIFind(doc,"base_build",loadout.at("refs").value("base_build",std::string()));
    const auto profession=base?ComponentUIProfession("base_build",base->at("data"),base->value("id",std::string())):std::string{};
    const auto elite=base?ComponentUIElite("base_build",base->at("data")):nullptr;
    const bool clicked=SelectProfessionIdentityEntry(id,false,profession,name,IdentityEliteIcon(elite),ImGuiSelectableFlags_None,trailing);
    const auto targetId=loadout.value("id",std::string());
    AlterEgo::UI::EntityContext("##owner_loadout_actions",[&]{
        for(const auto& b:AlterEgo::GW2API::GetSavedBuilds())if(b.id==targetId){SavedLoadoutSelectorActions(b,nullptr);break;}
    });
    return clicked;
}
static void RenderComponentLibrary() {
    using namespace AlterEgo;
    const auto& doc=ComponentUISnapshot();
    if(!doc.contains("components")||!doc["components"].is_object()){
        ImGui::TextDisabled("Component library is not available.");return;
    }
    if(g_ComponentPendingKind>=0&&g_ComponentPendingKind<IM_ARRAYSIZE(kComponentKinds)){
        const std::string kind=kComponentKinds[g_ComponentPendingKind].kind;
        g_ComponentPendingKind=-1;
        auto id=g_ComponentSelectIdPending;
        if(id.empty()&&!g_ComponentSelectNamePending.empty()){
            const auto group=doc["components"].find(kind);
            if(group!=doc["components"].end())for(auto it=group->rbegin();it!=group->rend();++it)
                if(it->value("name",std::string())==g_ComponentSelectNamePending){id=it->value("id",std::string());break;}
        }
        if(!id.empty())ComponentUIOpenLibrary(kind,id);
        g_ComponentSelectIdPending.clear();g_ComponentSelectNamePending.clear();
    }
    const UI::SplitPanel split(g_ComponentListWidth,270.f,160.f,220.f);
    UI::BeginAnchoredListPane("##component_list",ImVec2(split.left,0));
    UI::SearchToolbar("components","Search components...",g_ComponentSearch,
        [&]{
            UI::FilterChips chips;
            for(const auto& kind:g_ComponentKindFilters)
                chips.push_back({"kind/"+kind,ComponentLabel(kind),[kind]{g_ComponentKindFilters.erase(kind);}});
            if(g_ComponentUnusedOnly)chips.push_back({"usage","Unused only",[]{g_ComponentUnusedOnly=false;}});
            return chips;
        },
        [&]{
            std::vector<std::pair<std::string,std::string>> kinds;
            for(int n:kComponentGroupOrder)kinds.emplace_back(kComponentKinds[n].kind,kComponentKinds[n].label);
            UI::MultiFilterChoice("Component type",g_ComponentKindFilters,kinds);
        },
        [&]{g_ComponentKindFilters.clear();g_ComponentUnusedOnly=false;});
    const char* sorts[]={"Name","Loadout count"};
    const float gap=ImGui::GetStyle().ItemSpacing.x;
    const float checkboxWidth=ImGui::GetFrameHeight()+ImGui::CalcTextSize("Unused only").x+ImGui::GetStyle().ItemInnerSpacing.x;
    const float available=ImGui::GetContentRegionAvail().x;
    const bool oneRow=available>=checkboxWidth+24.f+2*gap+75.f;
    ImGui::SetNextItemWidth(std::max(50.f,std::min(120.f,available-24.f-gap-(oneRow?checkboxWidth+gap:0.f))));
    if(UI::Combo("##component_sort",&g_ComponentSort,sorts,IM_ARRAYSIZE(sorts)))g_ComponentSortAscending=true;
    if(ImGui::IsItemHovered()&&g_ComponentSort==1)UI::Hint("Sort by the number of Loadouts using each component.");
    ImGui::SameLine();UI::SortDirectionButton("##component_sortdir",g_ComponentSortAscending);
    if(oneRow)ImGui::SameLine();
    ImGui::Checkbox("Unused only",&g_ComponentUnusedOnly);
    if(ImGui::IsItemHovered())UI::Hint("Only components not used by any Loadout or Equipment Set.");
    if(!g_ComponentStatus.empty())ImGui::TextWrapped("%s",g_ComponentStatus.c_str());
    ImGui::Separator();
    struct Entry {const ComponentJson* item;ComponentBrowse::SortKey key;};
    struct Group {std::string kind;std::vector<Entry> items;};
    std::vector<Group> groups;size_t count=0;
    const auto searchWords=AlterEgo::Search::Words(g_ComponentSearch);
    const bool searching=!searchWords.empty();
    const bool filtered=searching||g_ComponentUnusedOnly||!g_ComponentKindFilters.empty();
    for(int n:kComponentGroupOrder){
        const std::string kind=kComponentKinds[n].kind;
        if(!ComponentBrowse::MatchesKind(g_ComponentKindFilters,kind))continue;
        Group g{kind,{}};
        const auto group=doc["components"].find(kind);
        if(group!=doc["components"].end()&&group->is_array())for(const auto& item:*group){
            if(!item.is_object()||!item.contains("data")||!item["data"].is_object())continue;
            const auto id=item.value("id",std::string()),name=item.value("name",id);
            const int references=ComponentUIUsage(doc,kind,id);
            if(g_ComponentUnusedOnly&&references>0)continue;
            if(!AlterEgo::Search::MatchesFields(searchWords,{name,id,ComponentUIProfession(kind,item["data"],id),ComponentUIShortDescription(kind,item["data"])}))continue;
            g.items.push_back({&item,ComponentBrowse::Key(name,id,ComponentUIEffectiveLoadoutCount(kind,id))});
        }
        if(filtered&&g.items.empty())continue;
        std::stable_sort(g.items.begin(),g.items.end(),[&](const Entry& a,const Entry& b){
            return ComponentBrowse::Less(a.key,b.key,g_ComponentSort==1,g_ComponentSortAscending);
        });
        count+=g.items.size();groups.push_back(std::move(g));
    }
    bool selectedMatches=false;
    for(const auto& group:groups)if(group.kind==g_ComponentSelectedKind)for(const auto& entry:group.items)
        if(entry.item->value("id",std::string())==g_ComponentSelectedId)selectedMatches=true;
    ImGui::TextDisabled("%zu matching component%s",count,count==1?"":"s");
    UI::BeginAnchoredListResults();
    bool first=true;
    const auto revealId=g_ComponentRevealId;
    for(const auto& g:groups){
        const auto& kind=g.kind;ImGui::PushID(kind.c_str());
        if(!first)ImGui::Spacing();
        first=false;
        const bool expanded=AlterEgo::GroupBrowse::Expanded(g_ComponentCollapsedKinds,kind,true,searching);
        const auto summary=std::to_string(g.items.size());
        bool toggle=CompletionTheme::CenteredSectionToggle(expanded,ComponentLabel(kind));
        CompletionTheme::SectionHeading(ComponentLabel(kind),nullptr,summary.c_str(),CompletionTheme::kAvailableText);
        // The canonical heading is drawn with a dummy; add a transparent
        // hit target only over that heading, leaving the chevron alone.
        const auto heading=CompletionTheme::BeginHeadingTarget("##category_actions");
        toggle=ImGui::IsItemClicked(ImGuiMouseButton_Left)||toggle;
        if(ImGui::BeginPopupContextItem("##category_menu")){ComponentCreationMenu(kind);ImGui::EndPopup();}
        CompletionTheme::EndHeadingTarget(heading);
        if(toggle&&AlterEgo::GroupBrowse::Toggle(g_ComponentCollapsedKinds,kind,searching))SaveSession();
        if(expanded)for(const auto& entry:g.items){
            const auto* item=entry.item;
            const auto id=item->value("id",std::string()),name=item->value("name",id);
            const int users=entry.key.loadouts;
            ImGui::PushID(id.c_str());
            const bool selected=g_ComponentSelectedKind==kind&&g_ComponentSelectedId==id;
            const bool clicked=ComponentUISelectable(kind,*item,"["+std::to_string(users)+"]","###row",selected);
            if(selected&&AlterEgo::GroupBrowse::ConsumeReveal(g_ComponentRevealId,AlterEgo::GroupBrowse::PathKey({kind,id})))ImGui::SetScrollHereY(.5f);
            if((clicked||ImGui::IsItemClicked(ImGuiMouseButton_Right))&&!selected){
                MarkNavigation();g_ComponentSelectedKind=kind;g_ComponentSelectedId=id;selectedMatches=true;
            }
            if(ImGui::BeginPopupContextItem("##component_actions")){ComponentRowMenu(doc,kind,*item);ImGui::EndPopup();}
            ImGui::PopID();
        }
        ImGui::PopID();
    }
    if(g_ComponentRevealId==revealId)g_ComponentRevealId.clear();
    if(ImGui::BeginPopupContextWindow("##component_empty_actions",ImGuiPopupFlags_MouseButtonRight|ImGuiPopupFlags_NoOpenOverItems)){
        ComponentCreationMenu();ImGui::EndPopup();
    }
    ImGui::EndChild(); // results
    ImGui::EndChild(); // anchored pane
    if(split.Divider("##component_split",g_ComponentListWidth))SaveSettings();
    AlterEgo::UI::BeginChild("##component_detail",ImVec2(0,0),true);
    const std::string kind=g_ComponentSelectedKind;
    const auto* item=ComponentUIFind(doc,kind,g_ComponentSelectedId);
    const auto group=doc["components"].find(kind);
    if(!item){g_ComponentSelectedKind.clear();g_ComponentSelectedId.clear();ImGui::TextDisabled("Choose a saved component to view or edit.");}
    else{
        const auto id=item->value("id",std::string()),name=item->value("name",id);
        const int usage=ComponentUIUsage(doc,kind,id);
        if(!selectedMatches)ImGui::TextDisabled("Selected component is outside current filters.");
        ImGui::TextWrapped("%s",name.c_str());
        const int loadoutCount=ComponentUIEffectiveLoadoutCount(kind,id);
        ImGui::TextDisabled("%s | Used by %d Loadout%s",ComponentLabel(kind),loadoutCount,loadoutCount==1?"":"s");
        if(kind=="base_build"||AlterEgo::Composable::IsCompanionKind(kind))RenderComponentProfessionLabel(ComponentUIProfession(kind,item->at("data"),id),ComponentUIElite(kind,item->at("data")));
        if(kind=="skills"){
            auto profession=ComponentUIProfession(kind,item->at("data"),id);
            const auto owner=g_ComponentSkillOwners.find(id);
            if(profession.empty()&&owner!=g_ComponentSkillOwners.end()&&!owner->second.conflict&&!owner->second.incomplete){
                const auto inferred=AlterEgo::Composable::InferSkillsProfession(item->at("data"),AlterEgo::GW2API::CachedSkillProfessions);
                profession=inferred.profession;
                if(!profession.empty())ImGui::TextDisabled("Inferred from cached skills; open Edit to confirm.");
            }
            RenderComponentProfessionLabel(profession,ComponentUIElite(kind,item->at("data")));
            if(!AlterEgo::Composable::StoredSkillsElite(item->at("data")))ImGui::TextDisabled("Specialization unresolved");
        }
        ImGui::TextWrapped("%s",ComponentUIShortDescription(kind,item->at("data")).c_str());
        ImGui::Separator();
        const auto action=[&](const char* label,ComponentAction command,bool sameLine){
            if(sameLine)UI::SameLineIfActionFits(label);
            if(UI::Button(label,ImVec2(0,0),UI::ButtonRole::Compact))RunComponentAction(command,kind,*item);
        };
        action("Edit",ComponentAction::Edit,false);
        action("Rename",ComponentAction::Rename,true);
        action("Duplicate",ComponentAction::Duplicate,true);
        action("Copy",ComponentAction::Copy,true);
        if(ImGui::IsItemHovered())ImGui::SetTooltip("Copy portable component including preserved imported fields.");
        UI::SameLineIfActionFits("Delete");
        const char* reason="Used by a Loadout or Equipment Set. Remove or replace it there first.";
        if(UI::AvailableActionButton("Delete",UI::ButtonRole::CompactDestructive,usage==0,reason))
            RunComponentAction(ComponentAction::Delete,kind,*item);
        ImGui::Separator();
        AlterEgo::UI::BeginChild("##component_detail_scroll",ImVec2(0,0),false);
        if (ImGui::CollapsingHeader("Exact duplicates##component_duplicates")) {
            static uint64_t duplicateRevision=0;
            static std::string duplicateKind,duplicateId;
            static std::vector<std::string> duplicates;
            static AlterEgo::Composable::Document duplicateGraph;
            static bool duplicateGraphReady=false;
            static std::string pendingSource,pendingSurvivor,pendingKind;
            static uint64_t pendingRevision=0;
            const auto revision=AlterEgo::GW2API::GetBuildLibraryRevision();
            if(duplicateRevision!=revision||duplicateKind!=kind||duplicateId!=id) {
                duplicates.clear();
                std::string graphError;
                duplicateGraphReady=AlterEgo::Composable::FromJson(doc,duplicateGraph,graphError);
                if(group!=doc["components"].end()&&group->is_array())
                    for(const auto& candidate:*group) {
                        const auto other=candidate.value("id",std::string());
                        if(other!=id&&candidate.contains("data")&&
                            AlterEgo::NativeLibrary::ExactContent(candidate.at("data"),item->at("data"))&&
                            (kind!="skills"||AlterEgo::Composable::StoredSkillsElite(item->at("data"))))
                            duplicates.push_back(other);
                    }
                duplicateRevision=revision;duplicateKind=kind;duplicateId=id;
            }
            ImGui::TextWrapped("Keep the selected component; explicitly replace references to an exact duplicate and remove that duplicate.");
            if(kind=="skills") ImGui::TextDisabled("Skills require matching, verified profession and specialization on both components.");
            if(duplicates.empty()) ImGui::TextDisabled("No exact duplicates.");
            for(const auto& other:duplicates) {
                const auto* candidate=ComponentUIFind(doc,kind,other);
                if(!candidate)continue;
                ImGui::PushID(other.c_str());
                const int count=ComponentUIEffectiveLoadoutCount(kind,other);
                ImGui::TextWrapped("%s (%d Loadout%s)",candidate->value("name",other).c_str(),count,count==1?"":"s");
                std::string admissionError;
                const bool allowed=duplicateGraphReady&&AlterEgo::NativeLibrary::ConsolidationAllowed(duplicateGraph,kind,other,id,admissionError,
                    AlterEgo::GW2API::QualifiedEliteId,AlterEgo::GW2API::RevenantEliteContext,
                    [](uint32_t code){return CanonicalCompanionIdentity(true,code);});
                if(!duplicateGraphReady)admissionError="Library context unavailable.";
                if(AlterEgo::UI::AvailableActionButton("Consolidate into selected",AlterEgo::UI::ButtonRole::Destructive,allowed,admissionError.c_str())) {
                    pendingSource=other;pendingSurvivor=id;pendingKind=kind;pendingRevision=revision;
                    ImGui::OpenPopup("Confirm consolidation");
                }
                if(AlterEgo::UI::BeginConfirmationModal("Confirm consolidation","Confirm")) {
                    ImGui::TextWrapped("Remove %s and keep %s?",candidate->value("name",other).c_str(),name.c_str());
                    ImGui::TextDisabled("Affected Loadouts / equipment sets:");
                    for(const auto& l:doc.at("loadouts")) {
                        if(!l.contains("refs")||l.at("refs").value(kind,std::string())!=other)continue;
                        ImGui::BulletText("%s",l.value("metadata",ComponentJson::object()).value("name",l.value("id",std::string())).c_str());
                    }
                    if(doc.contains("equipment_sets"))for(const auto& set:doc.at("equipment_sets"))
                        if(set.at("refs").value(kind,std::string())==other)
                            ImGui::BulletText("%s (Equipment Set)",set.value("name",std::string()).c_str());
                    if(pendingRevision!=revision) ImGui::TextDisabled("Library changed; cancel and review again.");
                    if(!allowed)ImGui::TextWrapped("%s",admissionError.c_str());
                    const auto action=AlterEgo::UI::ConfirmCancel("consolidate",pendingRevision==revision&&allowed,"Confirm","Library or owner context changed; review again.");
                    if(action==AlterEgo::UI::EditAction::Save) {
                        g_ComponentCommand={ComponentUICommand::Consolidate,pendingSurvivor,pendingKind,pendingSource,"",ComponentJson::object(),pendingRevision};
                        ImGui::CloseCurrentPopup();
                    }
                    if(action==AlterEgo::UI::EditAction::Cancel)ImGui::CloseCurrentPopup();
                    ImGui::EndPopup();
                }
                ImGui::PopID();
            }
        }
        ImGui::Spacing();
        RenderComponentInventory(kind, item->at("data"),id);
        ImGui::Spacing();
        ImGui::TextDisabled("Used by (select to open):");
        bool anyUsage=false;
        const auto& effectiveIds=ComponentUIEffectiveLoadoutIds(kind,id);
        if(!effectiveIds.empty()){
            ImGui::TextUnformatted("Loadouts");
            for(const auto& loadout:doc.at("loadouts")){
                const auto loadoutId=loadout.value("id",std::string());
                if(std::find(effectiveIds.begin(),effectiveIds.end(),loadoutId)==effectiveIds.end())continue;
                anyUsage=true;
                const bool inherited=loadout.at("refs").value(kind,std::string())!=id;
                const auto name=loadout.at("metadata").value("name",loadoutId);
                ImGui::PushID("usage_loadout");ImGui::PushID(loadoutId.c_str());
                if(SelectComponentOwnerLoadout("###usage",doc,loadout,name,inherited?"via set":""))
                    RequestLibraryRecord(0,loadoutId);
                ImGui::PopID();ImGui::PopID();
            }
        }
        bool setHeading=false;
        if(doc.contains("equipment_sets"))for(const auto& set:doc.at("equipment_sets")){
            if(set.at("refs").value(kind,std::string())!=id)continue;
            anyUsage=true;
            if(!setHeading){ImGui::TextUnformatted("Equipment Sets");setHeading=true;}
            const auto setId=set.value("id",std::string());
            ImGui::PushID("usage_set");ImGui::PushID(setId.c_str());
            if(UI::SelectableOption((set.value("name",setId)+"###usage").c_str()))
                RequestLibraryRecord(3,setId);
            ImGui::PopID();ImGui::PopID();
        }
        if(!anyUsage)ImGui::TextDisabled("No Loadouts or Equipment Sets use this component.");
        ImGui::Separator();
        if (AlterEgo::UI::BeginCombo("Assign to Loadout##component_attach",
                              "Select Loadout...")) {
            bool offered = false;
            if (doc.contains("loadouts") && doc["loadouts"].is_array())
                for (const auto& loadout : doc["loadouts"]) {
                    if (!loadout.is_object() || !loadout.contains("refs") ||
                        !loadout["refs"].is_object()) continue;
                    bool inherited=false;
                    if(doc.contains("equipment_sets"))for(const auto& set:doc.at("equipment_sets"))
                        if(set.value("id",std::string())==loadout.value("equipment_set_id",std::string())&&set.at("refs").contains(kind))inherited=true;
                    if(inherited)continue;
                    if (!ComponentUICompatible(doc, loadout, kind, *item)) continue;
                    const std::string targetId = loadout.value("id", std::string());
                    if (targetId.empty() ||
                        loadout["refs"].value(kind, std::string()) == id) continue;
                    const auto& meta = loadout.value("metadata", ComponentJson::object());
                    const std::string targetName = meta.is_object()
                        ? meta.value("name", targetId) : targetId;
                    offered = true;
                    ImGui::PushID(targetId.c_str());
                    if(SelectComponentOwnerLoadout("##attach",doc,loadout,targetName)){
                        if(BeginReferenceEditor(loadout,false))g_ReferenceEditor.refs[kind]=id;
                    }
                    ImGui::PopID();
                }
            if (!offered) ImGui::TextDisabled("Already assigned or no compatible Loadouts.");
            ImGui::EndCombo();
        }
        if (usage > 0 &&
            AlterEgo::UI::BeginCombo("Make Private & Edit##component_detach", "Select Loadout...")) {
            for (const auto& loadout : doc["loadouts"]) {
                if (!loadout.is_object() || !loadout.contains("refs") ||
                    !loadout["refs"].is_object() ||
                    loadout["refs"].value(kind, std::string()) != id) continue;
                const std::string targetId = loadout.value("id", std::string());
                const auto& meta = loadout.value("metadata", ComponentJson::object());
                const std::string targetName = meta.is_object()
                    ? meta.value("name", targetId) : targetId;
                ImGui::PushID(targetId.c_str());
                if(SelectComponentOwnerLoadout("##detach",doc,loadout,targetName)) {
                    ComponentUIStartPrivateEditor(targetId, kind, id, item);
                }
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Create a detached copy for one Loadout and edit it immediately.");
        ImGui::EndChild();
    }
    ImGui::EndChild();
    RenderComponentDeleteConfirm(doc);
}

static std::string g_EquipmentSetSearch;
static AlterEgo::UI::NameActionDraft g_SetNameAction;
static AlterEgo::RecordSelection::RevisionTarget g_SetNameTarget,g_SetDeleteTarget;
static bool g_SetDeletePending=false;
static std::string g_SetDeleteError;
enum class EquipmentSetAction {Edit,Rename,Duplicate,Delete};
static void RunEquipmentSetAction(EquipmentSetAction action,const ComponentJson& set,int users){
    const auto id=set.value("id",std::string()),name=set.value("name",id);
    if(LibraryDraftOpen()){if(APIDefs)APIDefs->GUI_SendAlert("Finish the current Library editor first.");return;}
    const AlterEgo::RecordSelection::RevisionTarget target{id,name,AlterEgo::GW2API::GetBuildLibraryRevision()};
    switch(action){
    case EquipmentSetAction::Edit:BeginReferenceEditor(set,true);break;
    case EquipmentSetAction::Rename:
    case EquipmentSetAction::Duplicate:
        g_SetNameTarget=target;g_SetNameAction.Start(name,action==EquipmentSetAction::Duplicate);break;
    case EquipmentSetAction::Delete:
        if(!users){g_SetDeleteTarget=target;g_SetDeletePending=true;g_SetDeleteError.clear();}break;
    }
}
static void EquipmentSetCreationMenu(){
    using namespace AlterEgo::UI;
    if(MenuAction("New",MenuIcon::New))BeginNewEquipmentSet();
}
static void RenderEquipmentSetNameEditor(){
    using namespace AlterEgo;
    if(!g_SetNameTarget.id.empty()){
        const auto& doc=ComponentUISnapshot();
        const auto sets=doc.find("equipment_sets");
        const bool valid=g_SetNameTarget.Current(GW2API::GetBuildLibraryRevision())&&sets!=doc.end()&&sets->is_array()&&
            std::any_of(sets->begin(),sets->end(),[&](const auto& set){return set.value("id",std::string())==g_SetNameTarget.id;});
        UI::RenderNameAction("Name Equipment Set##set_name_action",g_SetNameAction,valid,
            g_SetNameAction.duplicate?"Create a separate set with the same component references.":"Only the name will change.",
            [&](const std::string& name,bool duplicate){
                std::string savedId;
                const bool ok=duplicate?GW2API::DuplicateEquipmentSet(g_SetNameTarget.id,name,&savedId,g_SetNameTarget.revision):
                    GW2API::RenameEquipmentSet(g_SetNameTarget.id,name,g_SetNameTarget.revision);
                if(ok&&duplicate){g_EquipmentSetSelectedId=savedId;NavigateToLibraryCollection(3);}
                if(ok)g_SetNameTarget={};
                return ok;
            });
        if(!g_SetNameAction.open)g_SetNameTarget={};
    }
}
static void RenderEquipmentSetLibrary() {
    using namespace AlterEgo;
    const auto& doc=ComponentUISnapshot();
    auto& search=g_EquipmentSetSearch;
    if(!doc.contains("equipment_sets")){ImGui::TextDisabled("Equipment set library unavailable.");return;}
    const ComponentJson* selected=nullptr;
    const auto& sets=doc.at("equipment_sets");
    std::map<std::string,int> usage;
    for(const auto& l:doc.at("loadouts"))++usage[l.value("equipment_set_id",std::string())];
    const UI::SplitPanel split(g_EquipmentSetListWidth,220.f,130.f,220.f);
    UI::BeginAnchoredListPane("##equipment_set_list",ImVec2(split.left,0));
    UI::SearchField("equipment_sets_search","Search equipment sets...",search);ImGui::Separator();
    UI::BeginAnchoredListResults();
    bool selectedVisible=false;
    if(sets.empty())ImGui::TextDisabled("No equipment sets. Right-click to create one.");
    const auto searchWords=AlterEgo::Search::Words(search);
    for(const auto& set:sets) {
        const auto id=set.value("id",std::string()),name=set.value("name",id);
        if(id==g_EquipmentSetSelectedId)selected=&set;
        if(!AlterEgo::Search::Matches(name,searchWords))continue;
        ImGui::PushID(id.c_str());
        const bool clicked=UI::SelectableOption((name+"###set_row").c_str(),id==g_EquipmentSetSelectedId);
        if((clicked||ImGui::IsItemClicked(ImGuiMouseButton_Right))&&id!=g_EquipmentSetSelectedId) {
            MarkNavigation();g_EquipmentSetSelectedId=id;selected=&set;
        }
        if(id==g_EquipmentSetSelectedId)selectedVisible=true;
        if(ImGui::BeginPopupContextItem("##set_name")){
            using namespace UI;
            EquipmentSetCreationMenu();ImGui::Separator();
            if(MenuAction("Edit",MenuIcon::Edit))RunEquipmentSetAction(EquipmentSetAction::Edit,set,usage[id]);
            if(MenuAction("Rename",MenuIcon::Rename))RunEquipmentSetAction(EquipmentSetAction::Rename,set,usage[id]);
            if(MenuAction("Duplicate",MenuIcon::Duplicate))RunEquipmentSetAction(EquipmentSetAction::Duplicate,set,usage[id]);
            ImGui::Separator();CopyNameMenuItem(name,"Copy Name",true);ImGui::Separator();
            const auto reason="Used by "+std::to_string(usage[id])+" Loadout(s). Detach references first.";
            if(MenuAction("Delete",MenuIcon::Delete,usage[id]==0,reason.c_str()))RunEquipmentSetAction(EquipmentSetAction::Delete,set,usage[id]);
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }
    if(ImGui::BeginPopupContextWindow("##set_empty_actions",ImGuiPopupFlags_MouseButtonRight|ImGuiPopupFlags_NoOpenOverItems)){
        EquipmentSetCreationMenu();ImGui::EndPopup();
    }
    ImGui::EndChild(); // results
    ImGui::EndChild(); // anchored pane
    if(split.Divider("##equipment_set_split",g_EquipmentSetListWidth))SaveSettings();
    AlterEgo::UI::BeginChild("##equipment_set_detail",ImVec2(0,0),true);
    if(!selected){g_EquipmentSetSelectedId.clear();ImGui::TextDisabled("Select an equipment set.");}
    else{
    const auto id=selected->value("id",std::string()),name=selected->value("name",id);
    if(!selectedVisible)ImGui::TextDisabled("Selected set is outside current search.");
    ImGui::TextWrapped("%s",name.c_str());
    const int users=usage[id];
    ImGui::TextDisabled("Used by %d Loadout(s)",users);
    if(RenderActionButton("Edit##equipment_set"))RunEquipmentSetAction(EquipmentSetAction::Edit,*selected,users);
    UI::SameLineIfActionFits("Rename");
    if(RenderActionButton("Rename##equipment_set"))RunEquipmentSetAction(EquipmentSetAction::Rename,*selected,users);
    UI::SameLineIfActionFits("Duplicate");
    if(RenderActionButton("Duplicate##equipment_set"))RunEquipmentSetAction(EquipmentSetAction::Duplicate,*selected,users);
    UI::SameLineIfActionFits("Delete");
    const auto reason="Used by "+std::to_string(users)+" Loadout(s). Detach references first.";
    if(UI::AvailableActionButton("Delete##equipment_set",UI::ButtonRole::Destructive,users==0,reason.c_str()))
        RunEquipmentSetAction(EquipmentSetAction::Delete,*selected,users);
    ImGui::Separator();
    AlterEgo::UI::BeginChild("##equipment_set_detail_scroll",ImVec2(0,0),false);
    for(const auto& l:doc.at("loadouts"))if(l.value("equipment_set_id",std::string())==id)
        ImGui::BulletText("%s",l.at("metadata").value("name",l.value("id",std::string())).c_str());
    if(ImGui::BeginTable("##equipment_set_refs",2,ImGuiTableFlags_SizingStretchProp)) {
        ReferenceTableColumns();
        const auto refs=ComponentUIRefs(*selected);
        for(int i:kEquipmentReferenceOrder){
            const std::string kind=kComponentKinds[i].kind;
            RenderReferencePreviewRow(doc,kind,ComponentUIRef(refs,kind),"",false,true,"Not included");
        }
        ImGui::EndTable();
    }
    ImGui::TextWrapped("Not included: linked Loadouts keep their own selections.");
    if(UI::BeginCombo("##equipment_set_apply","Apply to Loadout...")) {
        for(const auto& loadout:doc.at("loadouts")) {
            const auto target=loadout.value("id",std::string());
            ImGui::PushID(target.c_str());
            if(UI::EntityOption((loadout.at("metadata").value("name",target)+"##"+target).c_str(),false,[&]{for(const auto& b:AlterEgo::GW2API::GetSavedBuilds())if(b.id==target){SavedLoadoutSelectorActions(b,nullptr);break;}})){
                if(BeginReferenceEditor(loadout,false))DraftSelectEquipmentSet(doc,id);
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    ImGui::EndChild();
    }
    ImGui::EndChild();
    auto findSet=[&](const std::string& key){return std::find_if(sets.begin(),sets.end(),[&](const auto& set){return set.value("id",std::string())==key;});};
    if(g_SetDeletePending){g_SetDeletePending=false;ImGui::OpenPopup("Delete equipment set?");}
    if(UI::BeginConfirmationModal("Delete equipment set?","Delete")){
        const bool valid=g_SetDeleteTarget.Current(GW2API::GetBuildLibraryRevision())&&usage[g_SetDeleteTarget.id]==0&&findSet(g_SetDeleteTarget.id)!=sets.end();
        ImGui::TextWrapped("Delete unused set '%s'? Its components are retained.",g_SetDeleteTarget.name.c_str());
        if(!valid)ImGui::TextWrapped("Library changed or the set is referenced. Cancel and review again.");
        const auto action=UI::ConfirmCancel("set_delete",valid,"Delete","Library changed or referenced.",g_SetDeleteError.c_str());
        if(action==UI::EditAction::Save){
            if(GW2API::RemoveEquipmentSet(g_SetDeleteTarget.id,g_SetDeleteTarget.revision)){
                if(g_EquipmentSetSelectedId==g_SetDeleteTarget.id)g_EquipmentSetSelectedId.clear();
                g_SetDeleteTarget={};ImGui::CloseCurrentPopup();
            }else g_SetDeleteError="Could not delete the Equipment Set. Original data retained.";
        }else if(action==UI::EditAction::Cancel||UI::EditorEscape()){g_SetDeleteTarget={};ImGui::CloseCurrentPopup();}
        ImGui::EndPopup();
    }
}

static void ProcessComponentUICommand() {
    if (g_ComponentCommand.type == ComponentUICommand::None) return;
    const auto command = g_ComponentCommand;
    g_ComponentCommand = ComponentUICommand{};
    const bool fromReferenceEditor=g_ReferenceEditor.queued;
    g_ReferenceEditor.queued=false;
    const bool fromEditor = g_ComponentEditorSaveQueued;
    g_ComponentEditorSaveQueued = false;
    bool success = false;
    using API = AlterEgo::GW2API;
    if (command.expected_revision && command.expected_revision!=API::GetBuildLibraryRevision()) {
        g_ComponentStatus="Library changed; reopen the editor or review duplicates again.";
        if(fromEditor) {g_ComponentEditorError=g_ComponentStatus;g_ComponentEditorOpen=true;}
        if(fromReferenceEditor){g_ReferenceEditor.error=g_ComponentStatus;g_ReferenceEditor.open=true;}
        if(APIDefs) APIDefs->GUI_SendAlert(g_ComponentStatus.c_str());
        return;
    }
    switch (command.type) {
    case ComponentUICommand::CreateSet:
        success=API::CreateEquipmentSet(command.name,command.data.at("refs").get<ReferenceMap>(),command.expected_revision,&g_EquipmentSetSelectedId);
        if(success){g_EquipmentSetSearch.clear();MarkNavigation();}
        break;
    case ComponentUICommand::SaveSetDraft:
        success=API::SaveEquipmentSetDraft(command.loadout_id,command.name,command.data.at("refs").get<ReferenceMap>(),command.expected_revision);
        break;
    case ComponentUICommand::SaveReferences:
        success=API::SaveLoadoutReferenceDraft(command.loadout_id,command.component_id,command.data.at("fashion").get<std::string>(),command.data.at("refs").get<ReferenceMap>(),command.expected_revision);
        break;
    case ComponentUICommand::ApplySet:
        success=API::ApplyEquipmentSet(command.loadout_id,command.component_id);
        break;
    case ComponentUICommand::DetachSet:
        success=API::DetachEquipmentSet(command.loadout_id);
        break;
    case ComponentUICommand::SaveSet:
        success=API::SaveLoadoutAsEquipmentSet(command.loadout_id,command.name,&g_EquipmentSetSelectedId,command.data.get<std::set<std::string>>());
        if(success){g_LibraryCollection=3;MarkNavigation();}
        break;
    case ComponentUICommand::DuplicateSet:
        success=API::DuplicateEquipmentSet(command.component_id,command.name,&g_EquipmentSetSelectedId,command.expected_revision);
        break;
    case ComponentUICommand::AssignSetPart:
        success=API::AssignEquipmentSetComponent(command.loadout_id,command.kind,command.component_id,command.expected_revision);
        break;
    case ComponentUICommand::RenameSet:
        success=API::RenameEquipmentSet(command.component_id,command.name);
        break;
    case ComponentUICommand::RemoveSet:
        success=API::RemoveEquipmentSet(command.component_id,command.expected_revision);
        if(success&&g_EquipmentSetSelectedId==command.component_id)g_EquipmentSetSelectedId.clear();
        break;
    case ComponentUICommand::Consolidate:
        success=API::ConsolidateLoadoutComponent(command.kind,command.component_id,command.loadout_id,command.expected_revision);
        break;
    case ComponentUICommand::Assign:
        success = API::AssignLoadoutComponent(
            command.loadout_id, command.kind, command.component_id);
        break;
    case ComponentUICommand::ReuseEdited:
    case ComponentUICommand::CopyEditedForLoadout:
        if (command.type == ComponentUICommand::ReuseEdited)
            success = API::ReuseEditedLoadoutComponent(command.loadout_id, command.kind,
                command.component_id, command.candidate_id, command.data, command.expected_revision,&command.reviewedBaseStances);
        else
            success = API::CopyEditedLoadoutComponent(
                command.loadout_id, command.kind, command.component_id,
                command.name, command.data,command.expected_revision,command.nameOrigin,&command.reviewedBaseStances);
        if (success && g_LibraryCollection == 2) {
            const auto& latest = ComponentUISnapshot();
            const auto* target = ComponentUIFindLoadout(latest, command.loadout_id);
            if (target && target->contains("refs"))
                ComponentUIOpenLibrary(command.kind,
                    target->at("refs").value(command.kind, std::string()));
        }
        break;
    case ComponentUICommand::SetFashion:
        success = API::SetLoadoutFashion(command.loadout_id, command.component_id);
        break;
    case ComponentUICommand::Create: {
        std::string savedId;
        success = API::CreateLoadoutComponent(command.kind, command.name, command.data,
                                              &savedId,false,{},command.nameOrigin,command.generateName);
        if (success && !savedId.empty()) ComponentUIOpenLibrary(command.kind, savedId);
        break;
    }
    case ComponentUICommand::Duplicate:
        success = API::DuplicateLoadoutComponent(
            command.kind, command.component_id, command.name);
        break;
    case ComponentUICommand::Rename:
        success = API::RenameLoadoutComponent(
            command.kind, command.component_id, command.name,command.expected_revision,command.nameOrigin);
        break;
    case ComponentUICommand::EditShared:
        success = API::EditAndRenameLoadoutComponent(
            command.kind, command.component_id, command.name, command.data,command.expected_revision,command.nameOrigin,&command.reviewedBaseStances);
        break;
    case ComponentUICommand::ImportPortableComponent: {
        std::string savedId;
        success=API::ImportPortableComponent(command.data,&savedId);
        if(success&&!savedId.empty())ComponentUIOpenLibrary(command.kind,savedId);
        break;
    }
    case ComponentUICommand::ImportPortableLoadout:
        success = API::ImportPortableLoadout(command.data);
        if (success) {
            g_LibraryCollection = 0;MarkNavigation();
            const auto& builds = API::GetSavedBuilds();
            if (!builds.empty()) g_LibSelectedId=builds.back().id;
            g_LibDetailsFetched = false;
        }
        break;
    case ComponentUICommand::RemoveUnused:
        success=API::DeleteUnusedLoadoutComponent(command.kind,command.component_id,command.expected_revision);
        if (success && g_ComponentSelectedKind==command.kind && g_ComponentSelectedId == command.component_id)
            g_ComponentSelectedId.clear();
        break;
    default: break;
    }
    if (success) {
        if(fromReferenceEditor)g_ReferenceEditor={};
        g_LibDetailsFetched = false;
        AlterEgo::LibraryRuntime::Draft().draftId.clear();
        g_ComponentStatus.clear();
    } else {
        g_ComponentStatus = "Could not apply component change. Check component compatibility or data fields.";
        // Preserve the draft on a rejected transaction (e.g. the source
        // Loadout was reassigned while Make Private & Edit was open).
        if(fromReferenceEditor){g_ReferenceEditor.error=g_ComponentStatus;g_ReferenceEditor.open=true;}
        if (fromEditor) {
            g_ComponentEditorError = g_ComponentStatus;
            g_ComponentEditorOpen = true;
        }
    }
    if (APIDefs) APIDefs->GUI_SendAlert(success
        ? "Loadout component updated." : g_ComponentStatus.c_str());
}

} // anonymous namespace
