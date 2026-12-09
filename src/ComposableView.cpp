#include "UIControls.h"
#include "AccountIdentity.h"
#include "RecordSelectionCore.h"
#include "CallbackLifetime.h"
#include "UiCallbackInbox.h"
#include "BackgroundWorkers.h"
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <string>
#include <vector>
#include <deque>
#include <cstring>
#include <sstream>
#include <algorithm>
#include <numeric>
#include <unordered_set>
#include <set>
#include <mutex>
#include <thread>
#include <fstream>
#include <filesystem>
#include <stdexcept>
#include <chrono>
#include <ctime>
#include <cctype>
#include <atomic>
#include <functional>
#include <memory>

#include "nexus/Nexus.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "GW2API.h"
#include "FashionModel.h"
#include "BuildCompareCore.h"
#include "CharacterLoadoutExpectation.h"
#include "ComposableSemantics.h"
#include "NativeLibraryEditing.h"
#include "InfusionMatchCore.h"
#include "InfusionTotalsCore.h"
#include "SnowCrowsImport.h"
#include "MetaBattleImport.h"
#include "BuildRelayPolicy.h"
#include "CharacterActivityStore.h"
#include "BackupZip.h"
#include "CharacterOrderCore.h"
#include "CharacterSelectionCore.h"
#include "EditorLifecycle.h"
#include "AutoRefreshPolicy.h"
#include "FontResolve.h"
#include "FontManager.h"
#include "IconManager.h"
#include "ChatLink.h"
#include "NativeProgress.h"
#include "SpecDescriptions.h"
#include "SkinCache.h"
#include "OwnedSkins.h"
#include "Commerce.h"
#include "CommercePriceCore.h"
#include "PublicCatalog.h"
#include "PublicSeedRuntime.h"
#include "WikiEventRuntime.h"
#include "SkinSearchCore.h"
#include "SkinFilters.h"
#include "SkinventoryView.h"
#include "NavigationUI.h"
#include "SettingsView.h"
#include "ComparisonRuntime.h"
#include "CharacterDetailView.h"
#include "LibraryDraft.h"
#include "LibraryView.h"
#include "LibraryHost.h"
using AlterEgo::CharacterDetailView::FindEquipment;
using AlterEgo::CharacterDetailView::BuildWardrobeLink;
using AlterEgo::CharacterDetailView::DemandVisibleEquipmentMetadata;
#include "CompareView.h"
#include "LibraryModeFilter.h"
#include "WikiImage.h"
#include "HttpClient.h"
#include "ApiActivity.h"
#include "ArenaNetTransport.h"
#include <nlohmann/json.hpp>
#include "AddonShared.h"
#include "ItemPresentation.h"
#include "TooltipCore.h"
#include "InfusionTotalsView.h"
#include "EquipmentLayout.h"
#include "CatalogPresentation.h"
#include "CharacterToolsCore.h"
#include "Clears.h"
#include "CompletionTheme.h"
#include "EquipmentTabCore.h"
#include "EquipmentChoiceCore.h"
#include "GearEditCore.h"
#include "ComponentGearEditCore.h"
#include "SkillEditCore.h"
#include "SourceRefreshCore.h"
#include "RefreshUI.h"
#include "CacheDatabase.h"
#include "AchievementCatalogCache.h"
#include "AchievementNamesCore.h"
#include "AchievementDefinitionOwner.h"
#include "AchievementView.h"
#include "AchievementRuntime.h"
#include "AdditionalCatalogStore.h"
#include "UntrustedInput.h"
#include "RevisionSnapshot.h"
#include "WikiFreshness.h"
#include "WikiMetadataCache.h"
#include "StoragePaths.h"
#include "SettingsStore.h"
#include "ComposableGearPresentation.h"
#include "ComponentBrowseCore.h"
#include <climits>
#include "LibraryEditorPresentation.h"
#include "ComposableView.h"
namespace AlterEgo::LibraryView {
using FashionAction=AlterEgo::FashionView::FashionAction;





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

using ReferenceMap=std::map<std::string,std::string>;
struct ReferenceEditorDraft {
    AddonWindowFocusRequest focus;
    bool open=false, isSet=false, queued=false, confirmed=false, parentDraft=false, newSet=false;
    bool closeRequested=false;
    uint64_t revision=0;
    std::string id,name,setId,fashionId,error;
    AlterEgo::EditorLifecycle::ReferenceLaunch launch;
    ReferenceMap refs,originalRefs,inherited,originalInherited;
    std::string originalName,originalSet,originalFashion;
};
struct SeparateSetDraft {
    bool open=false,queued=false;
    uint64_t revision=0;
    std::string loadoutId,sourceSetId,name,initialName,error;
    std::set<std::string> kinds,initialKinds;
    AddonWindowFocusRequest focus;
    bool Dirty()const{return name!=initialName||kinds!=initialKinds;}
};
// Transient composable view/editor state, never a second persistence owner.
struct ComposableSession {
    ComponentJson ComponentEditorDraft = ComponentJson::object();
    std::string ComponentSelectIdPending;
    std::set<std::string> ComponentKindFilters;
    int ComponentPendingKind = -1;
    std::string ComponentSelectNamePending;
    ComponentUICommand ComponentCommand;
    ReferenceEditorDraft ReferenceEditor;
    SeparateSetDraft SeparateSet;
    std::string ComponentSearch;
    bool ComponentUnusedOnly = false;
    int ComponentSort = 0;
    bool ComponentSortAscending=true;
    std::string ComponentSelectedId,ComponentRevealId;
    std::string ComponentSelectedKind;
    std::string ComponentEditorId;
    std::string ComponentEditorKind;
    std::string ComponentEditorName;
    bool ComponentEditorAutoName = false;
    bool ComponentNameRegenerate=false;
    AlterEgo::Composable::NameOrigin ComponentEditorNameOrigin=AlterEgo::Composable::NameOrigin::Unknown,
    ComponentEditorInitialNameOrigin=AlterEgo::Composable::NameOrigin::Unknown;
    ComponentJson ComponentNameRequestedDraft;
    bool ComponentNameRequested=false;
    std::optional<ComponentJson> ComponentInfusionSlotDraft,ComponentInfusionTotalsDraft;
    std::string ComponentEditorError;
    AddonWindowFocusRequest ComponentEditorFocus;
    bool ComponentEditorOpen = false;
    bool ComponentCloseRequested=false;
    ComponentJson ComponentEditorBaseline;
    std::string ComponentEditorInitialName;
    bool ComponentEditorNew = false;
    std::string ComponentEditorMode;
    bool ComponentEditorSaveQueued = false;
    std::string ComponentEditorPrivateLoadoutId;
    std::string ComponentStatus;
    uint64_t ComponentEditorRevision = 0;
    AlterEgo::UI::NameActionDraft ComponentNameAction;
    AlterEgo::RecordSelection::RevisionTarget ComponentNameTarget;
    std::string ComponentNameKind;
    std::map<std::pair<std::string,std::string>,int> ComponentUsageIndex;
    std::map<std::pair<std::string,std::string>,std::vector<std::string>> ComponentEffectiveLoadouts;
    std::map<std::string,AlterEgo::Composable::SkillProfessionEvidence> ComponentSkillOwners;
    AlterEgo::Composable::Document ComponentReferenceGraph;
    bool ComponentReferenceGraphValid=false;
    uint64_t ComponentProjectionGeneration=0;
    std::string ComponentGearSelectedSlot;
    std::string ComponentGearRemovalPending;
    bool ComponentGearOpenRequested=false,ComponentSlotOpen=false;
    AlterEgo::GearEdit::ComponentSlotDraft ComponentSlotDraft;
    std::string ComponentGearPickerField,ComponentGearPickerSearch;
    uint32_t ComponentGearPickerExactInfusion=0,ComponentExactItemCandidate=0;
    std::string ComponentCatalogSearch;
    std::string ComponentStatSearch;
    std::string EquipmentSetSearch;
    AlterEgo::UI::NameActionDraft SetNameAction;
    AlterEgo::RecordSelection::RevisionTarget SetNameTarget,SetDeleteTarget;
    bool SetDeletePending=false;
    std::string SetDeleteError;
};
static ComposableSession session;




































// Revision-scoped derived read projection, not a persistent owner.
// Reuse the graph already parsed for usage/ownership indexes to qualify
// reference candidates against exactly the same saved graph as commit.

const ComponentJson& ComponentUISnapshot(bool renew) {
    static ComponentJson cached = ComponentJson::object();
    static uint64_t previousRevision = 0;
    const uint64_t revision = AlterEgo::GW2API::GetBuildLibraryRevision();
    if (renew || revision != previousRevision || !cached.contains("loadouts")) {
        ComponentJson latest;
        if (AlterEgo::GW2API::GetComposableLoadouts(latest))
            cached = std::move(latest);
        else cached = ComponentJson::object();
        session.ComponentUsageIndex.clear();session.ComponentEffectiveLoadouts.clear();
        session.ComponentReferenceGraph={};std::string error;
        session.ComponentSkillOwners.clear();
        session.ComponentReferenceGraphValid=AlterEgo::Composable::FromJson(cached,session.ComponentReferenceGraph,error);
        if(session.ComponentReferenceGraphValid){
            const auto& graph=session.ComponentReferenceGraph;
            for(const auto& l:graph.loadouts)for(const auto& [kind,id]:AlterEgo::Composable::EffectiveRefs(graph,l))
                session.ComponentEffectiveLoadouts[{kind,id}].push_back(l.id);
            const auto group=graph.components.find("skills");
            if(group!=graph.components.end())for(const auto& part:group->second)
                session.ComponentSkillOwners[part.id]=AlterEgo::Composable::SkillsOwnerEvidence(graph,part.id);
        }else session.ComponentReferenceGraph={};
        if (cached.contains("loadouts")) for (const auto& l : cached.at("loadouts"))
            if (l.contains("refs") && l.at("refs").is_object())
                for (auto ref=l.at("refs").begin(); ref!=l.at("refs").end(); ++ref)
                    if(ref.value().is_string()) ++session.ComponentUsageIndex[{ref.key(),ref.value().get<std::string>()}];
        if(cached.contains("equipment_sets"))for(const auto& set:cached.at("equipment_sets"))
            for(auto ref=set.at("refs").begin();ref!=set.at("refs").end();++ref)
                ++session.ComponentUsageIndex[{ref.key(),ref.value().get<std::string>()}];
        previousRevision = revision;
        ++session.ComponentProjectionGeneration;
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
const ComponentJson* ComponentUIFind(const ComponentJson& doc,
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
    if(kind!="legends"||id.empty()||(forEditor&&session.ComponentEditorMode!="edit"&&session.ComponentEditorMode!="copy_for_loadout"))return out;
    const auto& doc=ComponentUISnapshot();
    if(!doc.contains("loadouts"))return out;
    for(const auto& owner:doc.at("loadouts")){
        if(forEditor&&session.ComponentEditorMode=="copy_for_loadout"&&owner.value("id",std::string())!=session.ComponentEditorPrivateLoadoutId)continue;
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
    if(session.ComponentEditorKind!="base_build"||
       (session.ComponentEditorMode!="edit"&&session.ComponentEditorMode!="copy_for_loadout")||
       SkillEdit::ContextSpecializations(session.ComponentEditorBaseline)[2]==SkillEdit::ContextSpecializations(session.ComponentEditorDraft)[2])return plan;
    const auto& doc=ComponentUISnapshot();
    if(!doc.contains("loadouts"))return plan;
    for(const auto& owner:doc.at("loadouts")){
        const auto id=owner.value("id",std::string());
        if(session.ComponentEditorMode=="copy_for_loadout"&&id!=session.ComponentEditorPrivateLoadoutId)continue;
        const auto refs=owner.value("refs",ComponentJson::object());
        if(refs.value("base_build",std::string())!=session.ComponentEditorId)continue;
        const auto* part=ComponentUIFind(doc,"legends",refs.value("legends",std::string()));
        if(!part)continue;
        if(!NativeLibrary::AppendBaseStanceTransition(plan,id,part->at("id").get<std::string>(),
            session.ComponentEditorBaseline,session.ComponentEditorDraft,part->at("data"),GW2API::RevenantEliteContext,
            [](uint32_t code){return CanonicalCompanionIdentity(true,code);},error)){
            error="Loadout '"+owner.at("metadata").value("name",id)+"': "+error;
            return ComponentJson();
        }
    }
    return plan;
}
static void RenderComponentContextImpact(const ComponentJson& stancePlan,const std::string& stanceError){
    if(!AlterEgo::Composable::IsRevenantContextKind(session.ComponentEditorKind)||
       (session.ComponentEditorMode!="edit"&&session.ComponentEditorMode!="copy_for_loadout")||
       session.ComponentEditorDraft==session.ComponentEditorBaseline)return;
    const auto& doc=ComponentUISnapshot();
    if(!stanceError.empty())AlterEgo::UI::WrappedColoredText(AlterEgo::UI::WarningText,stanceError);
    if(!doc.contains("loadouts"))return;
    for(const auto& owner:doc.at("loadouts")){
        if(session.ComponentEditorMode=="copy_for_loadout"&&owner.value("id",std::string())!=session.ComponentEditorPrivateLoadoutId)continue;
        const auto refs=owner.value("refs",ComponentJson::object());
        if(refs.value(session.ComponentEditorKind,std::string())!=session.ComponentEditorId)continue;
        auto raw=ComponentUIRevenantContext(doc,refs,session.ComponentEditorKind,&session.ComponentEditorDraft);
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
int ComponentUIUsage(const ComponentJson& doc, const std::string& kind,
                             const std::string& id) {
    (void)doc;
    const auto it=session.ComponentUsageIndex.find({kind,id});
    return it==session.ComponentUsageIndex.end()?0:it->second;
}
static const std::vector<std::string>& ComponentUIEffectiveLoadoutIds(const std::string& kind,const std::string& id) {
    static const std::vector<std::string> empty;
    const auto it=session.ComponentEffectiveLoadouts.find({kind,id});
    return it==session.ComponentEffectiveLoadouts.end()?empty:it->second;
}
int ComponentUIEffectiveLoadoutCount(const std::string& kind,const std::string& id) {
    return static_cast<int>(ComponentUIEffectiveLoadoutIds(kind,id).size());
}
std::string ComponentUIProfession(const std::string& kind,const ComponentJson& data,const std::string& id){
    if(AlterEgo::Composable::IsCompanionKind(kind))return AlterEgo::Composable::CompanionProfession(kind);
    if(kind=="base_build")return data.value("profession",std::string());
    if(kind!="skills")return {};
    const auto stored=AlterEgo::Composable::StoredSkillsProfession(data);
    if(!stored.empty())return stored;
    const auto it=session.ComponentSkillOwners.find(id);
    return it==session.ComponentSkillOwners.end()?std::string{}:it->second.profession;
}
static AlterEgo::SkillEdit::LegendQualification ComponentUILegendQualification(const ComponentJson& data){
    return AlterEgo::SkillEdit::QualifyLegends(
        AlterEgo::SkillEdit::JsonCompanionSlots(data.value("legend_codes",ComponentJson::array()),255),
        [](uint32_t id){return CanonicalCompanionIdentity(true,id);});
}
std::shared_ptr<const AlterEgo::SpecializationInfo> ComponentUIElite(const std::string& kind,const ComponentJson& data){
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
std::string ComponentUIProfessionName(const std::string& kind,const ComponentJson& item) {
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
bool ComponentUISelectable(const std::string& kind,const ComponentJson& item,
    const std::string& trailing,const std::string& stableId,bool selected,bool defaultFocus){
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
    const auto baseline=session.ComponentEditorBaseline.value("profession",std::string());
    if(!baseline.empty())return profession==baseline;
    const auto names=AlterEgo::ProfessionMetadata::Names();
    return std::find(names.begin(),names.end(),profession)!=names.end();
}
static bool ComponentSkillsDraftReady(const ComponentJson& data){
    const auto profession=AlterEgo::Composable::StoredSkillsProfession(data);
    const auto owner=session.ComponentSkillOwners.find(session.ComponentEditorId);
    if(session.ComponentEditorMode=="edit"&&owner!=session.ComponentSkillOwners.end()&&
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
        const std::string& selected={},const std::function<void(const std::string&,int)>& chooseSigil={},
        const AlterEgo::SavedBuild* reference=nullptr){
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
        // Player-facing cards below show the recorded positions and names.
        // Keep the semantic projection for qualification, not its raw keys.
        if(!summary.known)ImGui::TextDisabled("Totals cannot be verified from saved fields");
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
        ImGui::PushID(id.c_str());
        RenderComponentGearCards(kind,data,ComponentUIProfession(kind,data));
        ImGui::PopID();
        if(data.contains("gear")&&!data.at("gear").is_object())ImGui::TextDisabled("Unsupported recorded gear; retained.");
    }
}


// Slot picker state is scoped to the active component draft and reset whenever
// an editor opens. It never lives in canonical v3 component data.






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
    if(session.ComponentEditorMode=="copy_for_loadout"){
        const auto* owner=ComponentUIFindLoadout(doc,session.ComponentEditorPrivateLoadoutId);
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
    const auto fixed=Composable::StoredSkillsElite(session.ComponentEditorBaseline);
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
    ImGui::TextUnformatted("Specialization");
    const float width=std::min(210.f,ImGui::GetContentRegionAvail().x);
    if(BeginProfessionIdentityCombo("##component_skills_elite",label,profession,IdentityEliteIcon(spec),width)){
        UI::MenuSectionHeading("CORE");
        if(SelectProfessionIdentityEntry("##core",selected&&!*selected,profession,"Core "+profession,0,ImGuiSelectableFlags_None,{},true))data["skills_elite_id"]=0;
        ImGui::Separator();UI::MenuSectionHeading("ELITE SPECIALIZATIONS");
        for(const auto id:ids){
            const auto info=GW2API::GetSpecInfo(id);
            if(!info||!info->elite||info->profession!=profession||info->name.empty())continue;
            ImGui::PushID(static_cast<int>(id));
            if(SelectProfessionIdentityEntry("##elite",selected&&*selected==id,profession,info->name,
                IdentityEliteIcon(info),ImGuiSelectableFlags_None,{},true))data["skills_elite_id"]=id;
            NameOptionContext(info->name);
            ImGui::PopID();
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
        const bool clicked=RenderInfusionPositionSelect(label,panel&&panel->active==key,req);
        if(panel){
            const bool newSelection=panel->active.empty()||clicked;
            if(panel->Select(key,clicked)){
                if(newSelection)session.ComponentGearPickerExactInfusion=req.exactId;
                panel->draw=[&part,panel,i,req]{
                    RenderGearPickerSearch(panel->query);
                    RenderInfusionPositionPicker(req,session.ComponentGearPickerExactInfusion,panel->query.c_str(),0,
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
        if(!panel&&ImGui::IsPopupOpen("##component_infusion_picker"))
            AlterEgo::UI::InitialCatalogSize(ImGui::CalcTextSize("Exact item / By Attribute / Set exact ID").x,8,4);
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


// Same current-field card as Gear Customize. The standalone popup owns
// its catalog and retains native JSON-only mutation and clipboard actions.
static bool RenderNativeGearFieldCard(const std::string& label,uint32_t icon,bool selected,bool interactive,bool reserveIcon){
    return RenderGearIdentityCard("##native_field",label,icon,selected,interactive,reserveIcon);
}
static bool BeginNativeGearField(const char* popup,const std::string& label,uint32_t icon,bool reserveIcon=false){
    if(RenderNativeGearFieldCard(label,icon,ImGui::IsPopupOpen(popup),true,reserveIcon))ImGui::OpenPopup(popup);
    if(ImGui::IsPopupOpen(popup)){
        AlterEgo::UI::InitialCatalogSize(std::max(ImGui::CalcTextSize("Choose equipment stats").x,
            std::min(ImGui::CalcTextSize(label.c_str()).x,ImGui::GetFontSize()*24.f))+ICON_SIZE,7,2,ICON_SIZE);
    }
    return ImGui::BeginPopup(popup);
}
// The same field choice renders into the active right-hand catalog or a
// bounded field popup on narrow displays and single-object editors.
template<class Draw> static bool RenderComponentChoiceField(const char* popup,const char* key,
        const std::string& label,uint32_t icon,std::string& fallback,ComponentGearPickerFrame* panel,Draw draw,bool reserveIcon=false){
    if(panel){
        const bool clicked=RenderNativeGearFieldCard(label,icon,panel->active==key,true,reserveIcon);
        if(panel->Select(key,clicked))panel->draw=[panel,draw]{draw(panel->query,false);};
        return false;
    }
    if(!BeginNativeGearField(popup,label,icon,reserveIcon))return false;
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
static void RenderComponentCatalogContext(ComponentJson& item,const char* idField,const char* nameField,const char* family,
        const std::function<void(GearClipboard)>& bulk={}){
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
    const auto& clip=Clipboard();
    const bool compatible=clip.valid&&clip.field==field&&
        (rune?IsArmorSlot(clip.slot):sigil?IsWeaponSlot(clip.slot):clip.slot=="Relic");
    GearClipboard snapshot;snapshot.valid=true;snapshot.field=field;
    snapshot.slot=rune?"Helm":sigil?"WeaponA1":"Relic";
    if(rune){snapshot.data.rune_id=selectedId;snapshot.data.rune=selected;}
    else if(sigil){snapshot.data.sigil_id=selectedId;snapshot.data.sigil=selected;}
    else{snapshot.relicId=selectedId;snapshot.relicName=selected;}
    AlterEgo::UI::RenderFieldConfigurationMenu(entities,recorded,compatible,recorded,
        [&]{Clipboard()=snapshot;},[&]{
            const uint32_t nextId=rune?clip.data.rune_id:sigil?clip.data.sigil_id:clip.relicId;
            const auto& name=rune?clip.data.rune:sigil?clip.data.sigil:clip.relicName;
            if(nextId)item[idField]=nextId;else item.erase(idField);
            if(!name.empty())item[nameField]=name;else item.erase(nameField);
        },[&]{if(bulk&&MenuAction("Copy to All Compatible Slots",MenuIcon::Copy,selectedId||!selected.empty()))bulk(snapshot);},
        [&]{item.erase(idField);item.erase(nameField);});

}
static void ComponentNativeCatalogChoice(ComponentJson& item,const char* idField,const char* nameField,
        const char* family,ComponentGearPickerFrame* panel=nullptr,const std::function<void(GearClipboard)>& bulk={},
        const char* fieldLabel=nullptr){
    if(!ComponentCatalogFieldsValid(item,idField,nameField)){
        ImGui::TextDisabled("Unrecognized imported selection; retained.");return;
    }
    ImGui::PushID(idField);
    const auto selected=item.value(nameField,std::string());
    const auto selectedId=item.value(idField,0u);
    const auto info=selectedId?AlterEgo::GW2API::GetItemInfo(selectedId):nullptr;
    const char* role=fieldLabel?fieldLabel:std::strcmp(family,"runes")==0?"Rune":std::strcmp(family,"sigils")==0?"Sigil 1":"Relic";
    const auto shown=GearCatalogFieldLabel(role,selectedId,selected);
    auto draw=[&item,idField,nameField,family](std::string& query,bool popup){
        RenderComponentCatalogPicker(item,idField,nameField,family,query,popup);
    };
    if(!RenderComponentChoiceField("##catalog",idField,shown,selectedId,session.ComponentCatalogSearch,panel,draw,true)){
        if(info&&ImGui::IsItemHovered())RenderInstalledUpgradeTooltip(*info);
        if(ImGui::BeginPopupContextItem("##native_upgrade_context")){
            RenderComponentCatalogContext(item,idField,nameField,family,bulk);
            ImGui::EndPopup();
        }
    }
    ImGui::PopID();
}

static void ComponentNativeStatChoice(ComponentJson& item,ComponentGearPickerFrame* panel=nullptr,
        const std::function<void(GearClipboard)>& bulk={}) {
    AlterEgo::BuildGearSlot validated;
    if(!AlterEgo::GearEdit::ReadComponentField(item,GearCopyField::Stats,true,validated,false)){
        ImGui::TextDisabled("Unrecognized imported stats; retained.");return;
    }
    ImGui::PushID("##native_stats");
    const uint32_t id = AlterEgo::TooltipCore::FieldId(item,"stat_id");
    const auto info = AlterEgo::GW2API::GetItemStatInfo(id);
    const std::string storedName = item.value("stat_name", std::string());
    const auto shown=GearStatFieldLabel(id,storedName);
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
    if(!RenderComponentChoiceField("##stats","stats",shown,0,session.ComponentStatSearch,panel,draw)&&
       ImGui::BeginPopupContextItem("##native_stat_context")){
        using AlterEgo::UI::MenuAction;
        using AlterEgo::UI::MenuIcon;
        const MenuEntity entity{"Stats",info&&!info->name.empty()?info->name:storedName,{}};
        const bool entities=RenderGearEntityMenu(entity,{}, {},{}, {},true);
        AlterEgo::BuildGearSlot checked,target;
        using namespace AlterEgo::GearEdit;
        const bool recorded=ReadComponentField(item,CopyField::Stats,true,checked);
        const bool compatible=Clipboard().valid&&Clipboard().field==GearCopyField::Stats&&
            ReadComponentField(item,CopyField::Stats,true,target,false);
        GearClipboard snapshot;snapshot.valid=recorded;snapshot.field=GearCopyField::Stats;snapshot.slot="Helm";snapshot.data=checked;
        AlterEgo::UI::RenderFieldConfigurationMenu(entities,recorded,compatible,recorded,
            [&]{Clipboard()=snapshot;},[&]{ApplyComponentField(item,CopyField::Stats,true,Clipboard().data,1);},
            [&]{if(bulk&&MenuAction("Copy to All Compatible Slots",MenuIcon::Copy,recorded))bulk(snapshot);},
            [&]{item.erase("stat_id");item.erase("stat_name");});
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
    }
    const std::string current = item.value("weapon_type", std::string());
    if(profession.empty())ImGui::TextDisabled("Profession eligibility not verified");
    auto apply=[&gear,slot](const std::string& next,bool twoHanded){
        if(AlterEgo::GearEdit::ApplyComponentWeaponChange(gear,slot,next,twoHanded)){
            const auto id=GetLegendaryWeaponId(next);
            if(id)AlterEgo::GW2API::FetchItemDetailsAsync({id});
        }
    };
    auto draw=[apply,slot,profession,current](std::string& query,bool popup){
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
    if(!RenderComponentChoiceField("##native_weapon","weapon",GearWeaponLabel(current),GetLegendaryWeaponId(current),
        session.ComponentStatSearch,panel,draw,true))RenderGearWeaponContext(profession,slot,current,apply);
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
        return GearSameGroup(source,slot)&&!ComponentGearSlotBlocked(data,kind,slot,profession)&&ComponentGearApply(item,kind,slot,profession,clip);
    });
}

static void ComponentCopySingleUpgradeToGroup(ComponentJson& data,const std::string& kind,const std::string& source,
        const std::string& profession,const GearClipboard& clip,size_t index){
    using namespace AlterEgo::GearEdit;
    const bool armor=IsArmorSlot(source);
    std::vector<std::string> slots;
    if(armor&&kind=="runes"){
        for(const char* slot:kNativeGearSlots)if(slot!=source&&ComponentNativeSlotAllowed(kind,slot))slots.emplace_back(slot);
    }else if(data.contains("gear")&&data.at("gear").is_object()){
        for(auto it=data.at("gear").begin();it!=data.at("gear").end();++it)
            if(it.key()!=source&&GearSameGroup(source,it.key()))slots.push_back(it.key());
    }
    EditComponentSlots(data,slots,[&](const auto& slot,auto& item){
        if(!item.is_object()||ComponentGearSlotBlocked(data,kind,slot,profession))return false;
        const auto type=item.contains("weapon_type")&&item.at("weapon_type").is_string()?item.at("weapon_type").template get<std::string>():std::string{};
        const bool known=kind=="aquatic"&&AlterEgo::EquipmentChoice::KnownPhysicalWeaponType(type)&&
            AlterEgo::EquipmentChoice::WeaponEnvironmentAllowed(slot,type);
        const bool recordedSecond=item.contains("sigil2_id")||item.contains("sigil2");
        const int capacity=armor?1:PlanSigilPositions(slot,known,known&&IsWeaponTwoHanded(profession,type),true,recordedSecond).possible;
        if(!armor&&index==1&&!known&&!recordedSecond)return false;
        return ApplyComponentUpgradePosition(item,kind,slot,clip.data,armor,index,capacity);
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
// Only an explicitly selected Loadout supplies a reference for a neutral
// weapon component. This does not change the component's physical choices.
static const AlterEgo::SavedBuild* ComponentWeaponReferenceOwner(const std::string& kind){
    if((kind!="weapons"&&kind!="aquatic")||session.ComponentEditorMode!="copy_for_loadout")return nullptr;
    for(const auto& build:AlterEgo::GW2API::GetSavedBuilds())
        if(build.id==session.ComponentEditorPrivateLoadoutId&&!build.profession.empty())return &build;
    return nullptr;
}
static void ComponentNativeGear(ComponentJson& data, const std::string& kind,
                                const std::string& profession) {
    if(data.contains("gear")&&!data.at("gear").is_object()){
        ImGui::TextDisabled("Unrecognized gear data; preserved without alteration.");return;
    }
    static ComponentJson copiedSlot;
    static std::string copiedKind,copiedFrom;
    auto choose=[&](const std::string& slot){
        if(session.ComponentSlotOpen||ComponentGearSlotBlocked(data,kind,slot,profession))return;
        if(!ComponentNativeSlotAllowed(kind,slot)&&!(data.contains("gear")&&data.at("gear").contains(slot)))return;
        session.ComponentGearSelectedSlot=slot;session.ComponentGearRemovalPending.clear();session.ComponentGearOpenRequested=true;
        session.ComponentCatalogSearch.clear();session.ComponentStatSearch.clear();
        session.ComponentGearPickerField.clear();session.ComponentGearPickerSearch.clear();
    };
    auto menu=[&](const std::string& slot){
            if(session.ComponentSlotOpen)return;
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
                    if(ImGui::MenuItem(choice.second,nullptr,false,clip.valid))Clipboard()=clip;
                }
                ImGui::EndMenu();
            }
            if(AlterEgo::UI::MenuAction("Paste",AlterEgo::UI::MenuIcon::Paste,ComponentGearCanPaste(recorded,kind,slot,Clipboard(),profession))){
                AlterEgo::GearEdit::EditComponentSlots(data,{slot},[&](const auto& target,auto& item){
                    return ComponentGearApply(item,kind,target,profession,Clipboard());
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
                session.ComponentGearRemovalPending = slot;
            }
            } // configuration ID scope

    };
    ImGui::TextDisabled("Select a slot to customize; right-click for actions.");
    ImGui::PushID(session.ComponentEditorId.c_str());ImGui::PushID(session.ComponentEditorPrivateLoadoutId.c_str());
    RenderComponentGearCards(kind,data,profession,choose,menu,session.ComponentGearSelectedSlot,[&](const std::string& slot,int i){
        choose(slot);
        if(session.ComponentGearOpenRequested)session.ComponentGearPickerField=i?"sigil2_id":"sigil_id";
    },ComponentWeaponReferenceOwner(kind));
    ImGui::PopID();ImGui::PopID();
    if(data.contains("gear")&&data.at("gear").is_object())
        for(const auto& slot:AlterEgo::Composable::Presentation::SortedGearSlots(data.at("gear"))){
            if(std::find(std::begin(kNativeGearSlots),std::end(kNativeGearSlots),slot)!=std::end(kNativeGearSlots))continue;
            ImGui::PushID(slot.c_str());
            if(ImGui::Selectable(slot.c_str(),session.ComponentGearSelectedSlot==slot))choose(slot);
            ImGui::PopID();
        }
    if(session.ComponentGearOpenRequested){
        session.ComponentGearOpenRequested=false;
        if(!ComponentGearSlotBlocked(data,kind,session.ComponentGearSelectedSlot,profession)&&session.ComponentSlotDraft.Begin(data,session.ComponentGearSelectedSlot)){
            session.ComponentSlotOpen=true;
            ImGui::SetWindowFocus("Customize equipment##component_slot");
        }
    }
}
static void RenderComponentSlotEditor(ComponentJson& data,const std::string& kind,const std::string& profession){
    if(!session.ComponentSlotOpen)return;
    namespace UI=AlterEgo::UI;
    const float font=ImGui::GetFontSize(),line=ImGui::GetTextLineHeightWithSpacing();
    const float width=std::max(460.f,ImGui::CalcTextSize("Customize equipment").x+2.f*(ICON_SIZE+font*12.f));
    const int fields=kind=="infusions"?5:kind=="sigils"||kind=="aquatic"?6:3;
    const float body=std::max(ICON_SIZE*5.f,fields*(std::max(ICON_SIZE,2.f*line)+ImGui::GetStyle().ItemSpacing.y));
    UI::InitialEditorSize(UI::MeasuredEditorSize(width,body+line*2.f,"Apply"),
        ImVec2(font*16.f,line*7.f));
    bool windowOpen=true;
    if(!AlterEgo::UI::BeginEditorWindow("Customize equipment##component_slot",&windowOpen)){ImGui::End();return;}
    auto& parent=data;
    {
    auto& data=session.ComponentSlotDraft.working;
    const std::string slot=session.ComponentSlotDraft.slot;
    ImGui::TextColored(AlterEgo::UI::SectionGold,"%s",GearSlotDisplayName(slot));
    ImGui::TextDisabled("Apply updates the component draft; Save persists it.");
    AlterEgo::UI::BeginChild("##component_customize_body",ImVec2(0,-AlterEgo::UI::ActionFooterReserve("Apply")),false);
    ImGui::PushID(slot.c_str());
    float columnsHeight=0.f;
    const bool split=ImGui::GetContentRegionAvail().x>=460.f&&BeginGearCustomizeColumns(columnsHeight);
    ComponentGearPickerFrame picker{session.ComponentGearPickerField,session.ComponentGearPickerSearch,{}};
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
            if(weapon)ComponentNativeWeaponChoice(item,data["gear"],profession,slot,panel);
            if(AlterEgo::GearEdit::ComponentExactItemEditable(item)){
                const auto type=item.contains("weapon_type")&&item.at("weapon_type").is_string()?item.at("weapon_type").get<std::string>():std::string{};
                RenderExactGearField(slot,profession,type,AlterEgo::TooltipCore::FieldId(item,"item_id"),
                    AlterEgo::TooltipCore::FieldId(item,"stat_id"),item.value("item_name",std::string{}),
                    session.ComponentExactItemCandidate,[&](uint32_t next){AlterEgo::GearEdit::ApplyComponentExactItem(item,next);});
            }else ImGui::TextDisabled("Unrecognized imported exact item; retained.");
            ComponentNativeStatChoice(item,panel,[&](GearClipboard clip){
                clip.slot=slot;ComponentGearApplyGroup(data,kind,slot,profession,clip,water||weapon);
            });
            RenderSelectedItemStatDetails(AlterEgo::TooltipCore::FieldId(item,"item_id"),AlterEgo::TooltipCore::FieldId(item,"stat_id"),false);
        }
        if (kind == "runes" || (water&&slot=="HelmAquatic")) {
            ComponentNativeCatalogChoice(item,"rune_id","rune","runes",panel,[&](GearClipboard clip){
                ComponentCopySingleUpgradeToGroup(data,kind,slot,profession,clip,0);
            });
        }
        if (kind == "sigils" || (water&&weapon)) {
            ComponentNativeCatalogChoice(item,"sigil_id","sigil","sigils",panel,[&](GearClipboard clip){
                ComponentCopySingleUpgradeToGroup(data,kind,slot,profession,clip,0);
            },"Sigil 1");
            const auto type=item.contains("weapon_type")&&item.at("weapon_type").is_string()?item.at("weapon_type").get<std::string>():std::string{};
            const bool known=water&&AlterEgo::EquipmentChoice::KnownPhysicalWeaponType(type)&&AlterEgo::EquipmentChoice::WeaponEnvironmentAllowed(slot,type);
            const int capacity=AlterEgo::GearEdit::PlanSigilPositions(slot,known,known&&IsWeaponTwoHanded(profession,type),false,false).possible;
            if(capacity>=2){
                ComponentNativeCatalogChoice(item,"sigil2_id","sigil2","sigils",panel,[&](GearClipboard clip){
                    ComponentCopySingleUpgradeToGroup(data,kind,slot,profession,clip,1);
                },known?"Sigil 2":"Sigil 2 (capacity unverified)");
            }else if(item.contains("sigil2_id")||item.contains("sigil2")){
                ImGui::TextDisabled("Recorded second sigil exceeds known capacity; retained.");
                if(RenderActionButton("Clear second sigil")){item.erase("sigil2_id");item.erase("sigil2");}
            }
        }
        if (kind == "infusions" || water) {
            ComponentNativeInfusionSlots(item,data,kind,slot,profession,panel);
        }
        if(kind=="armor"||kind=="trinkets"||kind=="runes"||kind=="weapons"||water){
            const auto field=kind=="runes"?GearCopyField::Upgrade:GearCopyField::Stats;
            const auto clip=ComponentGearCapture(item,kind,slot,field);
            const char* label=kind=="runes"?"Apply Rune to All Armor":IsArmorSlot(slot)?"Apply Stat to All Armor":
                IsWeaponSlot(slot)?"Apply Stat to All Weapons":"Apply Stat to All Trinkets";
            if(clip.valid&&RenderActionButton(label))ComponentGearApplyGroup(data,kind,slot,profession,clip,water||weapon);
        }
        if(ImGui::TreeNode("##advanced_recovery","Advanced recovery")){
            if(kind=="armor"||kind=="weapons"||kind=="trinkets"||water){
                ComponentNativeNumber(item, "stat_id", "Stat ID");
                ComponentNativeText(item, "stat_name", "Stat name");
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
    if (!blocked&&session.ComponentGearRemovalPending == slot) {
        ImGui::TextColored(ImVec4(1.0f, 0.67f, 0.47f, 1.0f),
                           "Remove %s from this component draft?", slot.c_str());
        if (RenderActionButton("Confirm remove##component_gear")) {
            data["gear"].erase(slot);
            picker.draw={};picker.active.clear();
            session.ComponentGearRemovalPending.clear();
        }
        ImGui::SameLine();
        if (RenderActionButton("Keep slot##component_gear"))
            session.ComponentGearRemovalPending.clear();
    } else if (!blocked&&data.at("gear").contains(slot)&&!session.ComponentSlotDraft.insertedSlot&&RenderActionButton("Remove recorded slot...##component_gear")) {
        session.ComponentGearRemovalPending = slot;
    }
    if(const auto* reference=ComponentWeaponReferenceOwner(kind)){
        ImGui::PushID(session.ComponentEditorId.c_str());ImGui::PushID(reference->id.c_str());
        const auto preview=ComponentGearDisplay(kind,data,profession);
        RenderWeaponSkillSection(reference->profession,SavedWeaponReferenceTypes(preview),reference->specializations,
            &reference->terrestrial_skills,&reference->aquatic_skills);
        ImGui::PopID();ImGui::PopID();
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
    const bool dirty=session.ComponentSlotDraft.Changed();
    const bool blocked=ComponentGearSlotBlocked(parent,kind,session.ComponentSlotDraft.slot,profession);
    const auto action=AlterEgo::UI::SaveCancel("component_slot",dirty&&!blocked,"Apply",blocked?"Offhand unavailable.":"No changes to apply.");
    if(action==AlterEgo::UI::EditAction::Save){
        parent=session.ComponentSlotDraft.Result();
        session.ComponentGearSelectedSlot.clear();session.ComponentGearRemovalPending.clear();
        session.ComponentSlotOpen=false;
    }else if(AlterEgo::UI::DiscardRequested("Discard slot changes?",!windowOpen||action==AlterEgo::UI::EditAction::Cancel||AlterEgo::UI::EditorEscape(),dirty)){
        session.ComponentGearSelectedSlot.clear();session.ComponentGearRemovalPending.clear();
        session.ComponentSlotOpen=false;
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
            session.ComponentInfusionTotalsDraft=data;
            GearEdit::ClearComponentInfusionTotals(data);
            if(session.ComponentInfusionSlotDraft)
                GearEdit::RestoreComponentInfusionSlots(data,*session.ComponentInfusionSlotDraft);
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
        const bool restore=mode==InfusionMode::Conflict||session.ComponentInfusionTotalsDraft.has_value();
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
            session.ComponentInfusionSlotDraft=data;
            GearEdit::ClearComponentInfusionSlots(data);
            if(mode!=InfusionMode::Conflict){
                GearEdit::ClearComponentInfusionTotals(data);
                if(session.ComponentInfusionTotalsDraft){
                    for(const char* key:{"infusion_totals","infusion_summary_present","infusion_ar_total","infusion_stat_totals"})
                        if(session.ComponentInfusionTotalsDraft->contains(key))data[key]=session.ComponentInfusionTotalsDraft->at(key);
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
        if(session.ComponentInfusionTotalsDraft&&ImGui::CollapsingHeader("Previous aggregate targets (unsaved reference)")){
            SavedBuild previous;
            if(ComponentInfusionProjection(*session.ComponentInfusionTotalsDraft,previous)){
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
        const auto owner=session.ComponentSkillOwners.find(id);
        const bool conflictingOwner=session.ComponentEditorMode=="edit"&&owner!=session.ComponentSkillOwners.end()&&
            (owner->second.conflict||owner->second.incomplete);
        const auto fixed=ComponentNativeProfession(kind,id,session.ComponentEditorBaseline);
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
        const auto fixed=ComponentNativeProfession(kind,id,session.ComponentEditorBaseline);
        const bool referenced=(session.ComponentEditorMode=="edit"||session.ComponentEditorMode=="copy_for_loadout")&&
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
            const auto third=CommonStanceOwnerThird(ownerThirds);
            const auto configuration=[&](size_t env,size_t position){
                using State=AlterEgo::SkillEdit::SavedStanceBarState;
                const auto state=RenderSavedStancePosition(data,env,position,ICON_SIZE,third);
                if(state==State::Missing||state==State::Unresolved||state==State::Current)
                    RenderConfigureStanceBar(data,env,position,ownerThirds);
                if(state==State::Current||state==State::InactiveEvidence)
                    RenderRecordedStanceUtilityActions(data,env,position!=0,ownerThirds);
            };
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
            if(valid){open=true;session.ComponentCatalogSearch.clear();}
        },[&](const std::string&){
            RenderComponentCatalogContext(data,"relic_id","relic_name","relic");
        },{});
        if(open)ImGui::OpenPopup("Choose relic##component_relic");
        if(ImGui::IsPopupOpen("Choose relic##component_relic")){
            AlterEgo::UI::InitialCatalogSize(ImGui::CalcTextSize("Superior Rune of the Elementalist").x+ICON_SIZE,7,2,ICON_SIZE);
        }
        if(ImGui::BeginPopup("Choose relic##component_relic")){
            RenderComponentCatalogPicker(data,"relic_id","relic_name","relic",session.ComponentCatalogSearch,true);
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


static bool ComponentUIStartEditor(const std::string& mode,
                                   const std::string& kind,
                                   const std::string& id,
                                   const ComponentJson* component,const std::string& privateOwner={}) {
    if(session.ComponentEditorOpen&&session.ComponentEditorMode==mode&&session.ComponentEditorKind==kind&&
        session.ComponentEditorId==id&&session.ComponentEditorPrivateLoadoutId==privateOwner){
        if(session.ComponentSlotOpen)ImGui::SetWindowFocus("Customize equipment##component_slot");
        else session.ComponentEditorFocus.Request();
        return false;
    }
    if(LibraryDraftOpen()){
        RequestLibraryEditorSwitch([kind,id,privateOwner]{
            const auto& doc=ComponentUISnapshot();
            return (id.empty()||ComponentUIFind(doc,kind,id))&&(privateOwner.empty()||ComponentUIFindLoadout(doc,privateOwner));
        },[mode,kind,id,privateOwner]{
            const auto& doc=ComponentUISnapshot();
            ComponentUIStartEditor(mode,kind,id,id.empty()?nullptr:ComponentUIFind(doc,kind,id),privateOwner);
        });return false;
    }
    session.ComponentEditorFocus.Request();
    session.ComponentCloseRequested=false;
    session.ComponentEditorMode = mode;
    session.ComponentEditorRevision = AlterEgo::GW2API::GetBuildLibraryRevision();
    using AlterEgo::Composable::NameOrigin;
    session.ComponentEditorNameOrigin=NameOrigin::Unknown;
    if(component)AlterEgo::Composable::DecodeNameOrigin(*component,session.ComponentEditorNameOrigin);
    if(mode=="create")session.ComponentEditorNameOrigin=NameOrigin::Automatic;
    else if(mode=="duplicate"||mode=="copy_for_loadout")session.ComponentEditorNameOrigin=NameOrigin::Manual;
    session.ComponentEditorInitialNameOrigin=session.ComponentEditorNameOrigin;
    session.ComponentEditorAutoName=AlterEgo::Composable::IsAutomaticName(session.ComponentEditorNameOrigin);
    session.ComponentNameRegenerate=(mode=="create");
    session.ComponentNameRequested=false;
    session.ComponentEditorKind = kind;
    session.ComponentEditorId = id;
    session.ComponentEditorPrivateLoadoutId=privateOwner;
    session.ComponentCatalogSearch.clear();
    session.ComponentStatSearch.clear();
    session.ComponentGearSelectedSlot.clear();
    session.ComponentGearRemovalPending.clear();
    session.ComponentGearOpenRequested=false;session.ComponentSlotOpen=false;session.ComponentSlotDraft={};
    session.ComponentInfusionSlotDraft.reset();session.ComponentInfusionTotalsDraft.reset();
    session.ComponentEditorSaveQueued = false;
    session.ComponentEditorName = component
        ? component->value("name", std::string()) : std::string("New ") + ComponentLabel(kind);
    if (mode == "duplicate") session.ComponentEditorName += " (Copy)";
    if (mode == "copy_for_loadout") session.ComponentEditorName += " (Private)";
    session.ComponentEditorDraft = component && component->contains("data") &&
        component->at("data").is_object()
        ? component->at("data") : ComponentJson::object();
    session.ComponentEditorInitialName=session.ComponentEditorName;
    session.ComponentEditorBaseline=session.ComponentEditorDraft;
    session.ComponentEditorError.clear();
    session.ComponentEditorOpen = true;
    return true;
}
static void ComponentUIStartPrivateEditor(const std::string& loadoutId,
                                           const std::string& kind,
                                           const std::string& componentId,
                                           const ComponentJson* component) {
    ComponentUIStartEditor("copy_for_loadout", kind, componentId, component,loadoutId);
}

void ComponentUIOpenLibrary(const std::string& kind, const std::string& id);
static bool ComponentUIEditorCanCommit() {
    if(session.ComponentEditorMode!="create" && session.ComponentEditorRevision!=AlterEgo::GW2API::GetBuildLibraryRevision()) {
        session.ComponentEditorError="Library changed. Cancel and reopen this editor before saving.";return false;
    }
    if (AlterEgo::Composable::ComponentNameKey(session.ComponentEditorName).empty()) {
        session.ComponentEditorError = "Give the component a name.";
        return false;
    }
    if (!session.ComponentEditorDraft.is_object()) {
        session.ComponentEditorError = "Component data must be an object.";
        return false;
    }
    if(session.ComponentEditorKind=="base_build"&&!ComponentBaseDraftReady(session.ComponentEditorDraft)){
        session.ComponentEditorError="Choose a profession for this Base Build.";return false;
    }
    if(session.ComponentEditorKind=="skills"&&!ComponentSkillsDraftReady(session.ComponentEditorDraft)){
        session.ComponentEditorError="Choose a profession and specialization compatible with the recorded skills and Loadout owners.";return false;
    }
    if(session.ComponentEditorMode=="edit"&&(session.ComponentEditorKind=="infusions"||session.ComponentEditorKind=="aquatic")){
        AlterEgo::Composable::Document before;
        std::string error;
        if(!AlterEgo::Composable::FromJson(ComponentUISnapshot(),before,error)){
            session.ComponentEditorError="Library changed or is unavailable.";return false;
        }
        auto next=before;
        auto* part=AlterEgo::Composable::Find(next,session.ComponentEditorKind,session.ComponentEditorId);
        if(!part){session.ComponentEditorError="Component is no longer available.";return false;}
        part->data=session.ComponentEditorDraft;
        if(!AlterEgo::Composable::ValidateNoNewInfusionConflicts(before,next,error)){
            session.ComponentEditorError=error;return false;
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
    const bool creating=session.ComponentEditorMode=="create"||session.ComponentEditorMode=="duplicate"||session.ComponentEditorMode=="copy_for_loadout";
    return session.ComponentEditorNameOrigin!=session.ComponentEditorInitialNameOrigin||
        session.ComponentEditorDraft!=session.ComponentEditorBaseline||
        (!session.ComponentEditorAutoName&&session.ComponentEditorName!=session.ComponentEditorInitialName)||
        (!creating&&session.ComponentNameRegenerate&&session.ComponentEditorName!=session.ComponentEditorInitialName)||
        (session.ComponentSlotOpen&&session.ComponentSlotDraft.Changed());
}
void RenderComponentNameEditor() {
    using API=AlterEgo::GW2API;
    if(!session.ComponentNameTarget.id.empty()){
        const auto* item=ComponentUIFind(ComponentUISnapshot(),session.ComponentNameKind,session.ComponentNameTarget.id);
        const bool valid=session.ComponentNameTarget.Current(API::GetBuildLibraryRevision())&&item;
        using Mode=AlterEgo::UI::NameActionDraft::Mode;
        using Origin=AlterEgo::Composable::NameOrigin;
        std::function<std::string()> generate;
        if(!session.ComponentNameAction.duplicate)generate=[&]{
            return item?ComponentUIRegeneratedName(session.ComponentNameKind,session.ComponentNameTarget.id,*item):session.ComponentNameAction.name;
        };
        AlterEgo::UI::RenderNameAction("Name Component##component_name_action",session.ComponentNameAction,valid,
            session.ComponentNameAction.duplicate?"Create an independent exact copy. Existing references stay with the original.":"Only the name will change.",
            [&](const std::string& name,bool duplicate){
                std::string savedId;
                const bool ok=duplicate?API::DuplicateLoadoutComponent(session.ComponentNameKind,session.ComponentNameTarget.id,name,&savedId,session.ComponentNameTarget.revision):
                    API::RenameLoadoutComponent(session.ComponentNameKind,session.ComponentNameTarget.id,name,session.ComponentNameTarget.revision,
                        session.ComponentNameAction.mode==Mode::Automatic?Origin::Automatic:Origin::Manual);
                if(ok&&duplicate)ComponentUIOpenLibrary(session.ComponentNameKind,savedId);
                if(ok)session.ComponentNameTarget={};
                return ok;
            },generate,ComponentLabel(session.ComponentNameKind));
        if(!session.ComponentNameAction.open)session.ComponentNameTarget={};
    }
}
static ImVec2 ComponentEditorPreferredSize(const std::string& kind,const ComponentJson& data){
    namespace UI=AlterEgo::UI;
    namespace EC=AlterEgo::EquipmentChoice;
    const auto& style=ImGui::GetStyle();
    const float font=ImGui::GetFontSize(),line=ImGui::GetTextLineHeightWithSpacing(),frame=ImGui::GetFrameHeightWithSpacing();
    const float header=std::max(UI::ActionButtonHeight(),line+8.f)+style.ItemSpacing.y;
    const float skillWidth=5.f*ICON_SIZE+4.f*style.ItemSpacing.x;
    float width=std::max(UI::ActionPairWidth("Save","Cancel"),ImGui::CalcTextSize("Regenerate Name").x+font*12.f);
    float body=0.f;
    if(kind=="base_build"){
        const auto lines=AlterEgo::SkillEdit::JsonSpecializationLines<AlterEgo::SpecLine>(data);
        const auto spec=MeasureSpecializationEditor(lines.data());
        width=std::max(width,spec.x);body=spec.y+frame+line;
    }else if(kind=="skills"){
        width=std::max(width,skillWidth);
        body=2.f*(header+ICON_SIZE+style.ItemSpacing.y)+2.f*frame+line*2.f;
    }else if(kind=="pets"||kind=="legends"){
        width=std::max(width,kind=="legends"?skillWidth:2.f*(ICON_SIZE+font*9.f)+style.ItemSpacing.x);
        body=2.f*(header+std::max(ICON_SIZE,line*2.f)+style.ItemSpacing.y);
        if(kind=="legends")body+=4.f*(ICON_SIZE+frame+line);
    }else{
        const auto sections=EC::ComponentSections(kind);
        float labelWidth=font*10.f;
        const auto gear=data.find("gear");
        if(gear!=data.end()&&gear->is_object())for(const auto& slot:*gear)if(slot.is_object())
            for(const char* field:{"item_name","stat_name","rune","sigil","sigil2"}){
                const auto v=slot.find(field);
                if(v!=slot.end()&&v->is_string())labelWidth=std::max(labelWidth,std::min(font*22.f,ImGui::CalcTextSize(v->get_ref<const std::string&>().c_str()).x));
            }
        const float card=ICON_SIZE+6.f+labelWidth+2.f*style.CellPadding.x;
        const float row=std::max(ICON_SIZE,2.f*line)+style.ItemSpacing.y+2.f*style.CellPadding.y;
        const bool totals=kind=="infusions"&&AlterEgo::Composable::InfusionPayloadMode(data)==AlterEgo::InfusionMode::Totals;
        if(totals){width=std::max(width,font*23.f);body=header+6.f*frame+line*2.f;}
        else{
            const bool paired=(sections&EC::WeaponSection)||((sections&EC::ArmorSection)&&(sections&EC::TrinketSection))||(sections&EC::AquaticSection);
            width=std::max(width,paired?std::max(360.f,2.f*card+ImGui::CalcTextSize("Set II").x):card);
            if(sections&EC::WeaponSection)body+=header+2.f*row+8.f+(kind=="sigils"?2.f*(row+line):0.f);
            if(sections&(EC::ArmorSection|EC::TrinketSection))body+=header+6.f*row;
            if(sections&EC::RelicSection)body+=header+row+line;
            if(sections&EC::AquaticSection)body+=header+2.f*row+line*2.f;
            if(kind=="infusions")body+=header+4.f*line+frame;
        }
    }
    // Name, ownership evidence, regeneration action and its caption.
    // Additional disclosure/duplicate evidence scrolls in the same body.
    const float nameWidth=std::min(font*26.f,ImGui::CalcTextSize(session.ComponentEditorName.c_str()).x+style.FramePadding.x*2.f);
    width=std::max(width,nameWidth);
    const float form=3.f*line+frame+UI::ActionButtonHeight()+3.f*style.ItemSpacing.y;
    return UI::MeasuredEditorSize(width,form+body,"Save",session.ComponentEditorSaveQueued,session.ComponentEditorError.c_str());
}
void RenderComponentUIEditor() {
    using API=AlterEgo::GW2API;
    if(!session.ComponentEditorOpen)return;
    namespace UI=AlterEgo::UI;
    const auto preferred=ComponentEditorPreferredSize(session.ComponentEditorKind,session.ComponentEditorDraft);
    UI::InitialEditorSize(preferred,ImVec2(ImGui::GetFontSize()*15.f,ImGui::GetFrameHeightWithSpacing()*6.f));
    bool windowOpen=true;
    const bool childOpen=session.ComponentSlotOpen;
    session.ComponentEditorFocus.ApplyBeforeBegin();
    if (!AlterEgo::UI::BeginEditorWindow("Component editor##ae_components",&windowOpen,childOpen?ImGuiWindowFlags_NoInputs:0)){
        if(!windowOpen)session.ComponentCloseRequested=true;
        ImGui::End();
        RenderComponentSlotEditor(session.ComponentEditorDraft,session.ComponentEditorKind,ComponentNativeProfession(session.ComponentEditorKind,session.ComponentEditorId,session.ComponentEditorDraft));
        return;
    }
    if(childOpen)ImGui::PushItemFlag(ImGuiItemFlags_Disabled,true);
    const bool editorStale=session.ComponentEditorMode!="create"&&session.ComponentEditorRevision!=API::GetBuildLibraryRevision();
    const std::string footerError=editorStale?"Library changed. Cancel and reopen this editor before saving.":session.ComponentEditorError;
    UI::BeginChild("##component_form_scroll",ImVec2(0,-UI::ActionFooterReserve("Save","Cancel",session.ComponentEditorSaveQueued,footerError.c_str())),false);

    std::string stanceReviewError;
    const auto stanceReview=ComponentBaseStanceReviewPlan(stanceReviewError);
    const int uses = ComponentUIUsage(ComponentUISnapshot(), session.ComponentEditorKind,session.ComponentEditorId);
    const int effective=ComponentUIEffectiveLoadoutCount(session.ComponentEditorKind,session.ComponentEditorId);
    const bool shared=uses>1||effective>1;
    ImGui::Text("%s - %s", ComponentLabel(session.ComponentEditorKind),
                session.ComponentEditorMode == "edit" ? (shared?"Edit shared data":"Edit") :
                session.ComponentEditorMode == "duplicate" ? "Duplicate & edit" :
                session.ComponentEditorMode == "copy_for_loadout" ? "Edit private copy" :
                "Create");
    if (session.ComponentEditorMode == "edit") {
        if(shared)AlterEgo::UI::WrappedColoredText(ImVec4(.95f,.78f,.40f,1.f),
            "SHARED EDIT: "+std::to_string(uses)+" direct owner(s), "+std::to_string(effective)+
            " affected Loadout(s). Make a private copy for an independent edit.");
        else if(uses==0&&effective==0)ImGui::TextDisabled("Unused");
        else if(effective==1)ImGui::TextDisabled("Used by 1 Loadout");
        else ImGui::TextDisabled("Used by 1 Equipment Set");
        if (uses > 0 && ImGui::TreeNode("Affected Loadouts / equipment sets##component_shared_users")) {
            std::vector<std::pair<std::string,bool>> ownerRows;
            const auto& snapshot = ComponentUISnapshot();
            if (snapshot.contains("loadouts") && snapshot["loadouts"].is_array())
                for (const auto& loadout : snapshot["loadouts"]) {
                    if (!loadout.is_object() || !loadout.contains("refs") ||
                        !loadout["refs"].is_object()) continue;
                    const auto& refs = loadout["refs"];
                    if (refs.value(session.ComponentEditorKind, std::string()) !=
                        session.ComponentEditorId) continue;
                    const auto meta = loadout.value("metadata", ComponentJson::object());
                    const std::string label = meta.is_object()
                        ? meta.value("name", loadout.value("id", std::string()))
                        : loadout.value("id", std::string());
                    ownerRows.emplace_back(label,false);
                }
            if(snapshot.contains("equipment_sets"))for(const auto& set:snapshot.at("equipment_sets"))
                if(set.at("refs").value(session.ComponentEditorKind,std::string())==session.ComponentEditorId) {
                    ownerRows.emplace_back(set.value("name",std::string())+" (Equipment Set)",false);
                    for(const auto& l:snapshot.at("loadouts"))if(l.value("equipment_set_id",std::string())==set.value("id",std::string()))
                        ownerRows.emplace_back("  "+l.at("metadata").value("name",l.value("id",std::string()))+" (via set)",true);
                }
            if(!ownerRows.empty()){
                const float pitch=ImGui::GetTextLineHeightWithSpacing();
                const float wrap=std::max(1.f,ImGui::GetContentRegionAvail().x-ImGui::GetStyle().ScrollbarSize-2.f*ImGui::GetFontSize());
                float height=4.f;
                for(const auto& row:ownerRows)height+=ImGui::CalcTextSize(row.first.c_str(),nullptr,false,wrap).y+ImGui::GetStyle().ItemSpacing.y;
                const float cap=std::max(pitch*2.f,std::min(pitch*8.f,ImGui::GetWindowHeight()*.26f));
                if(AlterEgo::UI::BeginChild("##component_owner_rows",ImVec2(0,std::min(height,cap)),false)){
                    for(const auto& row:ownerRows){
                        if(row.second)AlterEgo::UI::WrappedColoredText(ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),row.first);
                        else{ImGui::Bullet();ImGui::TextWrapped("%s",row.first.c_str());}
                    }
                }
                ImGui::EndChild();
            }
            ImGui::TreePop();
        }
    } else if (session.ComponentEditorMode == "copy_for_loadout") {
        AlterEgo::UI::WrappedColoredText(ImVec4(.73f,.92f,.76f,1.f),
            "PRIVATE COPY: Save creates a detached component for one Loadout.");
        AlterEgo::UI::WrappedColoredText(ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),"Cancel keeps the original shared reference unchanged.");
    } else if (session.ComponentEditorMode == "duplicate") {
        AlterEgo::UI::WrappedColoredText(ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),"Creates an independent component; the source remains unchanged.");
    } else {
        ImGui::TextDisabled("Components may be reused by multiple Loadouts.");
    }
    if(session.ComponentEditorAutoName&&(session.ComponentNameRegenerate||session.ComponentEditorDraft!=session.ComponentEditorBaseline)){
        const bool changed=!session.ComponentNameRequested||session.ComponentNameRequestedDraft!=session.ComponentEditorDraft;
        session.ComponentEditorName=AlterEgo::GW2API::SuggestLibraryComponentName(session.ComponentEditorKind,session.ComponentEditorDraft,changed);
        if(changed){session.ComponentNameRequestedDraft=session.ComponentEditorDraft;session.ComponentNameRequested=true;}
    }else if(session.ComponentEditorAutoName)session.ComponentEditorName=session.ComponentEditorInitialName;
    ImGui::TextUnformatted("Name");
    ImGui::SetNextItemWidth(-1);
    if (AlterEgo::UI::InputText("##component_name", session.ComponentEditorName)){
        session.ComponentEditorAutoName=false;
        session.ComponentEditorNameOrigin=AlterEgo::Composable::NameOrigin::Manual;
    }
    if (RenderActionButton("Regenerate Name##component_editor")) {
        session.ComponentEditorAutoName=true;session.ComponentNameRegenerate=true;
        session.ComponentEditorNameOrigin=AlterEgo::Composable::NameOrigin::Automatic;
        session.ComponentNameRequested=false;
        session.ComponentEditorName = AlterEgo::GW2API::SuggestLibraryComponentName(
            session.ComponentEditorKind, session.ComponentEditorDraft);
    }
    if(ImGui::GetContentRegionAvail().x>180.f){
        ImGui::SameLine();
        ImGui::TextDisabled(session.ComponentEditorAutoName?"Automatic":
            session.ComponentEditorNameOrigin==AlterEgo::Composable::NameOrigin::Manual?"Custom name":"Existing name");
    }
    // Cache candidate results by draft and committed revision. All match
    // checks use native exact equality and verified profession context.
    {
        using namespace AlterEgo;
        static ComponentJson matchedDraft;
        static std::string matchedKind, matchedId, matchedMode, matchedLoadout, similarName;
        static uint64_t matchedRevision = 0;
        static std::vector<NativeLibrary::Match> matches;
        ComponentUISnapshot();
        const auto revision = session.ComponentProjectionGeneration;
        const auto& document=session.ComponentReferenceGraph;
        if (revision != matchedRevision || matchedKind != session.ComponentEditorKind ||
            matchedId != session.ComponentEditorId || matchedMode != session.ComponentEditorMode ||
            matchedLoadout != session.ComponentEditorPrivateLoadoutId ||
            !NativeLibrary::ExactContent(matchedDraft, session.ComponentEditorDraft)) {
            matchedRevision = revision;
            matchedKind = session.ComponentEditorKind;
            matchedId = session.ComponentEditorId;
            matchedMode = session.ComponentEditorMode;
            matchedLoadout = session.ComponentEditorPrivateLoadoutId;
            matchedDraft = session.ComponentEditorDraft;
            matches.clear();
            similarName.clear();
            if (!matchedDraft.empty() && session.ComponentReferenceGraphValid) {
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
            NativeLibrary::FilterCurrentLoadoutMatches(document,
                Composable::FindLoadout(document,matchedLoadout),matchedKind,visibleMatches,GW2API::QualifiedEliteId);
        if (!visibleMatches.empty()) {
            ImGui::TextDisabled("Exact existing component%s", visibleMatches.size() == 1 ? "" : "s");
            const bool reuseAction=session.ComponentEditorMode=="create"||session.ComponentEditorMode=="copy_for_loadout";
            const float pitch=ImGui::GetTextLineHeightWithSpacing()+(reuseAction?AlterEgo::UI::ActionButtonHeight()+ImGui::GetStyle().ItemSpacing.y:0.f);
            const float cap=std::max(pitch,std::min(pitch*4.f,ImGui::GetWindowHeight()*.25f));
            if (AlterEgo::UI::BeginChild("##component_matches", ImVec2(0,std::min(cap,pitch*static_cast<float>(visibleMatches.size())+4.f)), false)) {
                for (const auto& match : visibleMatches) {
                    ImGui::PushID(match.id.c_str());
                    const auto* part=ComponentUIFind(ComponentUISnapshot(),matchedKind,match.id);
                    const auto label=part?ComponentUIProfessionName(matchedKind,*part):match.name;
                    ImGui::TextWrapped("%s [%d Loadouts]",label.c_str(),ComponentUIEffectiveLoadoutCount(matchedKind,match.id));
                    if(part)NameOptionContext(part->value("name",match.name));
                    if (session.ComponentEditorMode == "create" || session.ComponentEditorMode == "copy_for_loadout") {
                        // Keep the action below the wrapped identity at narrow widths.
                        if (RenderActionButton("Use Existing##component_editor") && !childOpen && stanceReview.is_array() && ComponentUIEditorCanCommit()) {
                            if (session.ComponentEditorMode == "create") {
                                ComponentUIOpenLibrary(session.ComponentEditorKind, match.id);
                            } else {
                                ComponentUICommand cmd;
                                cmd.type = ComponentUICommand::ReuseEdited;
                                cmd.kind = session.ComponentEditorKind;
                                cmd.component_id = session.ComponentEditorId;
                                cmd.loadout_id = session.ComponentEditorPrivateLoadoutId;
                                cmd.candidate_id = match.id;
                                cmd.data = session.ComponentEditorDraft;
                                cmd.expected_revision = session.ComponentEditorRevision;
                                cmd.reviewedBaseStances=stanceReview;
                                session.ComponentCommand = std::move(cmd);
                                session.ComponentEditorSaveQueued = true;
                            }
                            session.ComponentEditorOpen = false;
                            ImGui::PopID();
                            ImGui::EndChild();
                            ImGui::EndChild(); // entire component form
                            ImGui::End();
                            return;
                        }
                    }
                    ImGui::PopID();
                }
            }
            ImGui::EndChild();
            if (session.ComponentEditorMode == "edit")
                AlterEgo::UI::WrappedColoredText(ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),"Save keeps this component independent. Consolidate explicitly after saving.");
            else if (session.ComponentEditorMode == "duplicate" || session.ComponentEditorMode == "copy_for_loadout")
                AlterEgo::UI::WrappedColoredText(ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),"Save creates a separate component instead of reusing a match.");
        } else if (!similarName.empty()) {
            AlterEgo::UI::WrappedColoredText(ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),"Similar functional totals: "+similarName);
            if (ImGui::IsItemHovered())
                AlterEgo::UI::Hint("Exact saved fields differ. Both records remain independent.");
        }
    }
    ImGui::Separator();
    RenderComponentNativeEditor(session.ComponentEditorKind,session.ComponentEditorId,session.ComponentEditorDraft);
    RenderComponentContextImpact(stanceReview,stanceReviewError);
    ImGui::EndChild(); // entire component form; actions always outside
    const bool creating=session.ComponentEditorMode=="create"||session.ComponentEditorMode=="duplicate"||session.ComponentEditorMode=="copy_for_loadout";
    const bool dirty=ComponentEditorDirty();
    const bool named=!AlterEgo::Composable::ComponentNameKey(session.ComponentEditorName).empty();
    const bool skillReady=(session.ComponentEditorKind!="skills"||ComponentSkillsDraftReady(session.ComponentEditorDraft))&&
        (session.ComponentEditorKind!="base_build"||ComponentBaseDraftReady(session.ComponentEditorDraft));
    const bool canSave=AlterEgo::EditorLifecycle::CanSave(!childOpen&&!editorStale&&named&&session.ComponentEditorDraft.is_object()&&skillReady&&stanceReview.is_array(),dirty,creating,session.ComponentEditorSaveQueued);
    const auto editAction=AlterEgo::UI::SaveCancel("component_editor",canSave,"Save",
        editorStale?"Library changed. Cancel and reopen.":!named?"Enter a component name.":!skillReady?"Choose a profession compatible with the recorded component and owners.":"No changes to save.",
        session.ComponentEditorSaveQueued,footerError.c_str());
    if (editAction==AlterEgo::UI::EditAction::Save) {
        if (ComponentUIEditorCanCommit()) {
            ComponentUICommand cmd;
            cmd.kind = session.ComponentEditorKind;
            cmd.expected_revision = session.ComponentEditorMode=="create" ? 0 : session.ComponentEditorRevision;
            cmd.component_id = session.ComponentEditorId;
            cmd.name = session.ComponentEditorName;
            cmd.nameOrigin=session.ComponentEditorNameOrigin;
            cmd.generateName=session.ComponentEditorAutoName;
            cmd.reviewedBaseStances=stanceReview;
            if (session.ComponentEditorMode == "copy_for_loadout") {
                cmd.type = ComponentUICommand::CopyEditedForLoadout;
                cmd.loadout_id = session.ComponentEditorPrivateLoadoutId;
                cmd.data = session.ComponentEditorDraft;
            } else if (session.ComponentEditorMode == "create" ||
                session.ComponentEditorMode == "duplicate") {
                cmd.type = ComponentUICommand::Create;
                cmd.data = session.ComponentEditorDraft;
            } else {
                cmd.type = ComponentUICommand::EditShared;
                cmd.data = session.ComponentEditorDraft;
            }
            session.ComponentCommand = std::move(cmd);
            session.ComponentEditorSaveQueued = true;
            session.ComponentEditorOpen = false;
        }
    }
    if(childOpen)ImGui::PopItemFlag();
    const bool closeRequested=!childOpen&&(!windowOpen||session.ComponentCloseRequested||editAction==AlterEgo::UI::EditAction::Cancel||AlterEgo::UI::EditorEscape());
    session.ComponentCloseRequested=false;
    if(session.ComponentEditorOpen&&AlterEgo::UI::DiscardRequested("Discard component changes?",closeRequested,dirty,session.ComponentEditorSaveQueued)){
        session.ComponentEditorOpen=false;session.ComponentSlotOpen=false;
    }
    ImGui::End();
    if(session.ComponentEditorOpen&&session.ComponentSlotOpen)
        RenderComponentSlotEditor(session.ComponentEditorDraft,session.ComponentEditorKind,ComponentNativeProfession(session.ComponentEditorKind,session.ComponentEditorId,session.ComponentEditorDraft));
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
        const auto* part=AlterEgo::Composable::Find(session.ComponentReferenceGraph,kind,candidate.value("id",std::string()));
        if(!part)return false;
        auto destination=base->at("data");
        if(draft)destination["specializations"]=AlterEgo::GW2API::EditorBuildSnapshot(*draft).value("specializations",ComponentJson::array());
        return AlterEgo::Composable::StancesReferenceAllowed(session.ComponentReferenceGraph,*part,destination,
            AlterEgo::GW2API::RevenantEliteContext,[](uint32_t id){return CanonicalCompanionIdentity(true,id);});
    }
    if (profession.empty()) return true;
    if (kind == "base_build")
        return candidate.contains("data") &&
               candidate["data"].value("profession", std::string()) == profession;
    if (kind != "skills") return true;
    const auto owner=session.ComponentSkillOwners.find(candidate.value("id",std::string()));
    if(owner==session.ComponentSkillOwners.end()||owner->second.conflict||owner->second.incomplete||owner->second.profession!=profession)return false;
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

void ComponentUIOpenLibrary(const std::string& kind, const std::string& id) {
    if(AlterEgo::LibraryRuntime::Draft().mode){if(APIDefs)APIDefs->GUI_SendAlert("Finish the current Loadout edit first.");return;}
    MarkNavigation();
    session.ComponentKindFilters.clear();
    if(AlterEgo::GroupBrowse::Reveal(Browse().collapsedKinds,kind,true))SaveSession();
    session.ComponentPendingKind=-1;
    session.ComponentSelectedKind = kind;
    session.ComponentSelectedId = id;
    session.ComponentRevealId=AlterEgo::GroupBrowse::PathKey({kind,id});
    session.ComponentSearch.clear();session.ComponentUnusedOnly=false;
    Browse().collection = 2;
}

void PastePortableLoadout() {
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
                    session.ComponentCommand = {ComponentUICommand::ImportPortableLoadout,
                        "", "", "", "", incoming};
                }
            } catch (...) {
                if (APIDefs) APIDefs->GUI_SendAlert("Invalid clipboard JSON.");
            }
        }
    }

}

void CopyPortableLoadout(const std::string& loadoutId) {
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
using AlterEgo::EditorLifecycle::ReferenceAction;
using AlterEgo::EditorLifecycle::ReferenceLaunch;
static bool ReferenceEditorDirty(const ReferenceEditorDraft& e);
static void SelectDraftEquipmentSet(ReferenceEditorDraft& e,const ComponentJson& doc,const std::string& id);
static bool ReferenceParent(const ReferenceLaunch& launch){
    const auto& parent=AlterEgo::LibraryRuntime::Draft();
    return !launch.isSet&&parent.mode&&parent.refsReady&&parent.draftId==launch.owner;
}
static bool ReferenceLaunchAvailable(const ReferenceLaunch& launch){
    if(!launch.Valid())return false;
    const auto& doc=ComponentUISnapshot();
    const auto* owner=launch.isSet?ComponentUIFindSet(doc,launch.owner):ComponentUIFindLoadout(doc,launch.owner);
    if(!owner)return false;
    if(launch.action==ReferenceAction::Open)return true;
    const auto& parent=AlterEgo::LibraryRuntime::Draft();
    const bool nested=ReferenceParent(launch);
    const auto setId=nested?parent.setId:owner->value("equipment_set_id",std::string());
    if(launch.action==ReferenceAction::ApplySet)return ComponentUIFindSet(doc,launch.target)!=nullptr;
    if(launch.action==ReferenceAction::DetachSet)return setId==launch.target&&ComponentUIFindSet(doc,launch.target)!=nullptr;
    const auto* part=ComponentUIFind(doc,launch.kind,launch.target);
    if(!part)return false;
    if(const auto* set=ComponentUIFindSet(doc,setId))if(set->at("refs").contains(launch.kind))return false;
    if(!nested)return ComponentUICompatible(doc,*owner,launch.kind,*part);
    auto projected=*owner;projected["refs"]=parent.refs;
    return ComponentUICompatible(doc,projected,launch.kind,*part,&parent.draft);
}
static bool BeginReferenceEditor(const ComponentJson& owner,bool isSet,ReferenceAction action=ReferenceAction::Open,
                                 const std::string& kind={},const std::string& target={}){
    const ReferenceLaunch launch{isSet,owner.value("id",std::string()),kind,target,action};
    if(!ReferenceLaunchAvailable(launch)){if(APIDefs)APIDefs->GUI_SendAlert("Reference owner or target is no longer available.");return false;}
    auto& current=session.ReferenceEditor;
    if(current.open&&!current.newSet&&launch.Focuses(current.launch)){
        current.focus.Request();return false;
    }
    const bool parent=ReferenceParent(launch);
    const bool sibling=parent&&current.open&&current.parentDraft&&current.id==launch.owner;
    if(parent&&(OtherLibraryEditorOpen()||AlterEgo::LibraryRuntime::Draft().gearDialogOpen)&&!sibling){
        if(APIDefs)APIDefs->GUI_SendAlert("Finish the nested editor before opening references.");return false;
    }
    if(sibling||(!parent&&LibraryDraftOpen())){
        const auto revision=AlterEgo::LibraryRuntime::Draft().draftRevision;
        const auto available=[launch,sibling,revision]{
            return ReferenceLaunchAvailable(launch)&&(!sibling||(ReferenceParent(launch)&&
                AlterEgo::LibraryRuntime::Draft().draftRevision==revision&&
                revision==AlterEgo::GW2API::GetBuildLibraryRevision()&&!AlterEgo::LibraryRuntime::Draft().gearDialogOpen));
        };
        AlterEgo::EditorLifecycle::EditorSwitchScope scope;
        if(sibling){
            const auto original=current.launch;
            const auto sameChild=[original,revision]{
                const auto& e=session.ReferenceEditor;
                return e.open&&e.parentDraft&&e.launch==original&&e.revision==revision;
            };
            scope.dirty=[sameChild]{return sameChild()&&ReferenceEditorDirty(session.ReferenceEditor);};
            scope.discard=[sameChild]{
                if(!sameChild())return false;
                session.ReferenceEditor={};return true;
            };
        }
        RequestLibraryEditorSwitch(available,[launch]{
            const auto& doc=ComponentUISnapshot();
            if(const auto* next=launch.isSet?ComponentUIFindSet(doc,launch.owner):ComponentUIFindLoadout(doc,launch.owner))
                BeginReferenceEditor(*next,launch.isSet,launch.action,launch.kind,launch.target);
        },std::move(scope));
        return false;
    }
    if(EditorNavigationSaving()){if(APIDefs)APIDefs->GUI_SendAlert("An editor operation is pending. Finish or cancel it before switching.");return false;}
    auto& e=session.ReferenceEditor;e={};
    e.focus.Request();e.open=true;e.isSet=isSet;e.revision=AlterEgo::GW2API::GetBuildLibraryRevision();
    e.launch=launch;e.id=launch.owner;e.refs=e.originalRefs=ComponentUIRefs(owner);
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
    if(action==ReferenceAction::AssignComponent)e.refs[kind]=target;
    else if(action==ReferenceAction::ApplySet||action==ReferenceAction::DetachSet)
        SelectDraftEquipmentSet(e,ComponentUISnapshot(),action==ReferenceAction::DetachSet?std::string():target);
    return true;
}
static void BeginNewEquipmentSet(){
    if(session.ReferenceEditor.open&&session.ReferenceEditor.newSet){session.ReferenceEditor.focus.Request();return;}
    if(LibraryDraftOpen()){RequestLibraryEditorSwitch([]{return true;},[]{BeginNewEquipmentSet();});return;}
    auto& e=session.ReferenceEditor;e={};
    e.focus.Request();e.open=true;e.isSet=true;e.newSet=true;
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
static void RenderReferenceGroupLabel(const char* label) {
    ImGui::Spacing();ImGui::TextColored(AlterEgo::UI::SectionGold,"%s",label);ImGui::Separator();
}
void ComponentRowMenu(const ComponentJson& doc,const std::string& kind,const ComponentJson& item,bool reference,bool mutableActions);
static void ReferenceComponentActions(const ComponentJson& doc,const std::string& kind,const std::string& id,bool mutableActions){
    if(const auto* part=ComponentUIFind(doc,kind,id))
        if(ImGui::BeginPopupContextItem("##ref_actions")){
            ComponentRowMenu(doc,kind,*part,true,mutableActions);
            ImGui::EndPopup();
        }
}
static void RenderReferenceValue(const ComponentJson& doc,const std::string& kind,const std::string& id,bool inherited,bool mutableActions,const char* empty="Not set",bool frameAligned=true){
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
    for(const auto& look:FashionController().Looks())if(look.id==id)return look.name;
    return "(missing saved appearance)";
}
static constexpr int kEquipmentReferenceOrder[]={2,4,6,5,3,8,7,9};
static constexpr int kBuildReferenceOrder[]={0,1,10,11};
static void ReferenceTableColumns(){
    float width=std::max(ImGui::CalcTextSize("Equipment Set").x,ImGui::CalcTextSize("Fashion").x);
    for(const auto& kind:kComponentKinds)width=std::max(width,ImGui::CalcTextSize(kind.label).x);
    AlterEgo::UI::CompactReferenceColumns(width+ImGui::GetStyle().FramePadding.x*2.f);
}
static void ReferenceLabel(const char* label){
    AlterEgo::UI::CompactReferenceLabel(label);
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
        for(const auto& look:FashionController().Looks()){
            ImGui::PushID(look.id.c_str());
            if(AlterEgo::UI::EntityOption((look.name+"##"+look.id).c_str(),look.id==e.fashionId,[&]{FashionController().RenderFashionClipboardActions(look);}))e.fashionId=look.id;
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }else if(!e.fashionId.empty()){
        ImGui::PushID(e.fashionId.c_str());AlterEgo::UI::EntityContext("##fashion_ref_copy",[&]{for(const auto& look:FashionController().Looks())if(look.id==e.fashionId){FashionController().RenderFashionClipboardActions(look);break;}ImGui::Separator();if(AlterEgo::UI::MenuAction("None",AlterEgo::UI::MenuIcon::Detach))e.fashionId.clear();});ImGui::PopID();
    }
}
static void RenderEditableReferences(const ComponentJson& doc,const ComponentJson* owner,ReferenceEditorDraft& e,bool locked=false){
    if(!e.isSet){
        RenderReferenceGroupLabel("Build");
        if(ImGui::BeginTable("##draft_build",2,AlterEgo::UI::CompactReferenceTableFlags)){
            ReferenceTableColumns();RenderEditableReferenceRows(doc,owner,e,kBuildReferenceOrder,IM_ARRAYSIZE(kBuildReferenceOrder),locked);ImGui::EndTable();
        }
    }
    RenderReferenceGroupLabel("Equipment");
    if(ImGui::BeginTable("##draft_equipment",2,AlterEgo::UI::CompactReferenceTableFlags)){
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
    AlterEgo::LibraryRuntime::Draft().sharedKinds.clear();AlterEgo::LibraryRuntime::Draft().sharedReferenceKinds.clear();Browse().detailsFetched=false;AlterEgo::LibraryRuntime::Draft().MarkDirty();return true;
}
static bool ReferenceEditorDirty(const ReferenceEditorDraft& e){
    return e.refs!=e.originalRefs||e.inherited!=e.originalInherited||(e.isSet?e.name!=e.originalName:e.setId!=e.originalSet||e.fashionId!=e.originalFashion);
}
void RenderReferenceEditor(){
    using namespace AlterEgo;
    auto& e=session.ReferenceEditor;
    if(!e.open)return;
    const char* popup=e.newSet?"New Equipment Set###ae_reference_editor":e.isSet?"Edit Equipment Set###ae_reference_editor":"Edit Loadout Components###ae_reference_editor";
    UI::ContentSizedWindow(std::max(ImGui::GetFontSize()*32.f,UI::ActionPairWidth(e.parentDraft?"Apply":"Save","Cancel")+4.f*ImGui::GetStyle().WindowPadding.x));
    bool windowOpen=true;
    e.focus.ApplyBeforeBegin();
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
            session.ComponentCommand={e.newSet?ComponentUICommand::CreateSet:e.isSet?ComponentUICommand::SaveSetDraft:ComponentUICommand::SaveReferences,e.id,"",e.setId,e.name,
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
static void BeginSeparateEquipmentSet(const std::string& loadoutId,const std::string& expectedSet){
    using namespace AlterEgo;
    const auto available=[loadoutId,expectedSet]{
        const auto& doc=ComponentUISnapshot();
        const auto* source=ComponentUIFindLoadout(doc,loadoutId);
        return source&&source->value("equipment_set_id",std::string())==expectedSet&&
            (expectedSet.empty()||ComponentUIFindSet(doc,expectedSet));
    };
    if(!available()){if(APIDefs)APIDefs->GUI_SendAlert("Source Loadout or Equipment Set changed.");return;}
    if(session.SeparateSet.open&&session.SeparateSet.loadoutId==loadoutId&&session.SeparateSet.sourceSetId==expectedSet){session.SeparateSet.focus.Request();return;}
    if(LibraryDraftOpen()){
        RequestLibraryEditorSwitch(available,[loadoutId,expectedSet]{BeginSeparateEquipmentSet(loadoutId,expectedSet);});return;
    }
    const auto& doc=ComponentUISnapshot();
    const auto* source=ComponentUIFindLoadout(doc,loadoutId);
    const auto* linked=expectedSet.empty()?nullptr:ComponentUIFindSet(doc,expectedSet);
    if(!source||(!expectedSet.empty()&&!linked))return;
    auto& e=session.SeparateSet;e={};e.loadoutId=loadoutId;e.sourceSetId=expectedSet;
    e.name=(linked?linked->value("name",expectedSet):source->at("metadata").value("name",loadoutId))+(linked?" - Copy":" - Equipment");
    for(const auto& entry:ComponentUIRefs(linked?*linked:*source))if(Composable::IsEquipmentKind(entry.first))e.kinds.insert(entry.first);
    e.initialName=e.name;e.initialKinds=e.kinds;
    e.revision=GW2API::GetBuildLibraryRevision();e.open=true;e.focus.Request();
}
void RenderLoadoutComponentSelectors(const std::string& loadoutId) {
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
    bool expanded=GroupBrowse::Expanded(Browse().detailOverrides,"components",false);
    bool toggle=CompletionTheme::CenteredSectionToggle(expanded,"Loadout Components");
    CompletionTheme::SectionHeading("Loadout Components",nullptr);
    const auto heading=CompletionTheme::BeginHeadingTarget("##section_heading_target");
    toggle=ImGui::IsItemClicked(ImGuiMouseButton_Left)||toggle;
    CompletionTheme::EndHeadingTarget(heading);
    ImGui::PopID();
    if(toggle&&GroupBrowse::Toggle(Browse().detailOverrides,"components")){
        expanded=GroupBrowse::Expanded(Browse().detailOverrides,"components",false);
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
    if(ImGui::BeginTable("##loadout_build_refs",2,AlterEgo::UI::CompactReferenceTableFlags)){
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
    if(ImGui::BeginTable("##loadout_equipment_refs",2,AlterEgo::UI::CompactReferenceTableFlags)){
        ReferenceTableColumns();
        ImGui::PushID("equipment_set");
        const std::string setLabel=linked?linked->value("name",linkedId):"Independent components";
        if(UI::ReferencePreviewRow("##reference","Equipment Set",setLabel,false,"Right-click for Equipment Set actions.",true,true)&&actions&&linked){
            RequestLibraryRecord(3,linkedId);
        }
        if(ImGui::BeginPopupContextItem("##set_actions")){
            if(linked){
                if(actions&&AlterEgo::UI::MenuAction("Open in Equipment Sets",AlterEgo::UI::MenuIcon::Open)){RequestLibraryRecord(3,linkedId);}
                if(actions&&AlterEgo::UI::MenuAction("Edit Shared Set",AlterEgo::UI::MenuIcon::Edit))BeginReferenceEditor(*linked,true);
                if(actions&&AlterEgo::UI::MenuAction("Detach Set",AlterEgo::UI::MenuIcon::Detach)){BeginReferenceEditor(*l,false,ReferenceAction::DetachSet,"",linkedId);}
                CopyNameMenuItem(setLabel,"Copy Name",true);
            }
            if(actions&&AlterEgo::UI::MenuAction(linked?"Create Separate Set":"Save as Equipment Set",AlterEgo::UI::MenuIcon::Duplicate))
                BeginSeparateEquipmentSet(loadoutId,linkedId);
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
        for(int i=0;i<(int)FashionController().Looks().size();++i)if(FashionController().Looks()[i].id==fashionId){index=i;break;}
        if(index<0)UI::ReferencePreviewRow("##reference","Fashion",ComponentUIFashionName(fashionId),false,nullptr,false,true);
        else{
            const auto& look=FashionController().Looks()[index];
            if(UI::ReferencePreviewRow("##reference","Fashion",look.name,false,"Right-click for Fashion actions.",true,true)&&actions){RequestLibraryRecord(1,look.id);}
            if(ImGui::BeginPopupContextItem("##fashion_actions")){
                if(actions&&AlterEgo::UI::MenuAction("Open in Fashion",AlterEgo::UI::MenuIcon::Open)){RequestLibraryRecord(1,look.id);}
                if(actions&&AlterEgo::UI::MenuAction("Edit Fashion",AlterEgo::UI::MenuIcon::Edit))FashionController().RunFashionAction(FashionAction::Edit,look);
                FashionController().RenderFashionClipboardActions(look);ImGui::EndPopup();
            }
        }
        ImGui::PopID();ImGui::EndTable();
    }
    ImGui::PopID();
}

void RenderSeparateEquipmentSetEditor(){
    using namespace AlterEgo;
    auto& e=session.SeparateSet;
    if(!e.open)return;
    UI::ContentSizedWindow(std::max(420.f,ImGui::GetFontSize()*30.f));
    e.focus.ApplyBeforeBegin();
    bool windowOpen=true;
    if(UI::BeginEditorWindow("Name equipment set##loadout",&windowOpen,ImGuiWindowFlags_AlwaysAutoResize)){
        const auto& doc=ComponentUISnapshot();
        const auto* source=ComponentUIFindLoadout(doc,e.loadoutId);
        const bool stale=!source||e.revision!=GW2API::GetBuildLibraryRevision();
        if(source)ImGui::TextWrapped("Loadout: %s",source->at("metadata").value("name",e.loadoutId).c_str());
        if(stale)ImGui::TextWrapped("Source Loadout changed. Cancel and reopen to avoid overwriting newer changes.");
        ImGui::TextUnformatted("Name");
        ImGui::SetNextItemWidth(-1);UI::InputText("##separate_set_name",e.name);
        for(const auto& entry:kComponentKinds)if(Composable::IsEquipmentKind(entry.kind)){
            bool included=e.kinds.count(entry.kind)!=0;
            if(ImGui::Checkbox(entry.label,&included)){if(included)e.kinds.insert(entry.kind);else e.kinds.erase(entry.kind);}
        }
        ImGui::TextWrapped("Save creates and links a separate named set. Existing component payloads remain shared.");
        const bool valid=!stale&&!e.kinds.empty()&&!Composable::ComponentNameKey(e.name).empty();
        const auto action=UI::SaveCancel("new_set",valid,"Save",stale?"Source changed. Cancel and reopen.":"Enter a name and include equipment categories.",e.queued,e.error.c_str());
        if(windowOpen&&action==UI::EditAction::Save){
            if(session.ComponentCommand.type==ComponentUICommand::None){
                session.ComponentCommand={ComponentUICommand::SaveSet,e.loadoutId,"","",e.name,ComponentJson(e.kinds),e.revision};
                e.queued=true;
            }else e.error="Another component change is pending. Try again.";
        }
        if(UI::DiscardRequested("Discard equipment set changes?",!windowOpen||action==UI::EditAction::Cancel||UI::EditorEscape(),e.Dirty(),e.queued))e={};
    }
    ImGui::End();
    // Outside the collection traversal, including when the main window is
    // hidden. Preserve the common command dispatcher and transaction result.
    if(e.queued)ProcessComponentUICommand();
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
void RenderLoadoutSaveReview(){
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
            AlterEgo::LibraryRuntime::Draft().MarkDirty();
            if(APIDefs)APIDefs->GUI_SendAlert("Newly verified incompatible skills cleared before review.");
        }
        if(AlterEgo::LibraryRuntime::Draft().sourceRefreshDraft)SourceReviewChanges(AlterEgo::LibraryRuntime::Draft().baseline,GW2API::EditorBuildSnapshot(AlterEgo::LibraryRuntime::Draft().draft),"",sourceChanges);
        if(!GW2API::ReviewUnifiedLoadout(AlterEgo::LibraryRuntime::Draft().draft,AlterEgo::LibraryRuntime::Draft().setId,AlterEgo::LibraryRuntime::Draft().fashionId,AlterEgo::LibraryRuntime::Draft().refs,AlterEgo::LibraryRuntime::Draft().draftRevision,review,error,AlterEgo::LibraryRuntime::Draft().sourceRefreshDraft,AlterEgo::LibraryRuntime::Draft().inheritedRefs,&AlterEgo::LibraryRuntime::Draft().reviewedSkillPlan)){
            if(error.empty())error="Could not review the Loadout draft.";
            ImGui::OpenPopup("Review Loadout changes##ae_unified_review");
        }else if(review.empty()&&!AlterEgo::LibraryRuntime::Draft().sourceRefreshDraft)AlterEgo::LibraryRuntime::Draft().savePending=true;
        else ImGui::OpenPopup("Review Loadout changes##ae_unified_review");
    }
    if(ImGui::IsPopupOpen("Review Loadout changes##ae_unified_review"))UI::ContentSizedWindow(std::max(580.f,ImGui::GetFontSize()*40.f));
    if(!ImGui::BeginPopupModal("Review Loadout changes##ae_unified_review",nullptr,ImGuiWindowFlags_AlwaysAutoResize))return;
    const bool valid=AlterEgo::LibraryRuntime::Draft().mode&&AlterEgo::LibraryRuntime::Draft().refsReady&&!AlterEgo::LibraryRuntime::Draft().gearDialogOpen&&
        AlterEgo::LibraryRuntime::Draft().draftRevision==GW2API::GetBuildLibraryRevision()&&error.empty();
    if(!error.empty())ImGui::TextWrapped("%s",error.c_str());
    else if(!valid)ImGui::TextWrapped("Library changed. Cancel this review and reopen the Loadout editor.");
    else{
        if(AlterEgo::LibraryRuntime::Draft().sourceRefreshDraft){
            ImGui::TextWrapped("Confirm the staged source refresh. Omitted fields are retained; no data has been saved yet.");
            ImGui::Text("%zu changed fields",sourceChanges.size());
            if(AlterEgo::UI::BeginChild("##source_review_diff",ImVec2(0,std::max(ImGui::GetTextLineHeightWithSpacing(),std::min(180.f,ImGui::GetIO().DisplaySize.y*.3f))),true)){
                for(const auto& row:sourceChanges){
                    ImGui::TextWrapped("%s",row[0].c_str());
                    UI::WrappedColoredText(ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),"Before: "+row[1]);ImGui::TextWrapped("After: %s",row[2].c_str());
                    ImGui::Separator();
                }
                for(const auto& note:AlterEgo::LibraryRuntime::Draft().sourceRefreshNotes){ImGui::Bullet();ImGui::TextWrapped("%s",note.c_str());}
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
                    UI::WrappedColoredText(ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),"Private changes may copy the linked Equipment Set.");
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
    const bool naming=action==ComponentAction::Rename||action==ComponentAction::Regenerate||action==ComponentAction::Duplicate;
    if(naming&&session.ComponentNameAction.open&&session.ComponentNameKind==kind&&session.ComponentNameTarget.id==id&&session.ComponentNameAction.duplicate==(action==ComponentAction::Duplicate)){
        session.ComponentNameAction.pending=true;return;
    }
    if(naming&&LibraryDraftOpen()){
        RequestLibraryEditorSwitch([kind,id]{return ComponentUIFind(ComponentUISnapshot(),kind,id)!=nullptr;},
            [action,kind,id]{if(const auto* current=ComponentUIFind(ComponentUISnapshot(),kind,id))RunComponentAction(action,kind,*current);});return;
    }
    if(action==ComponentAction::Delete&&LibraryDraftOpen()){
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
        session.ComponentNameKind=kind;session.ComponentNameTarget={id,name,AlterEgo::GW2API::GetBuildLibraryRevision()};
        session.ComponentNameAction.Start(name,action==ComponentAction::Duplicate,mode);
        if(action==ComponentAction::Regenerate)session.ComponentNameAction.Regenerate(ComponentUIRegeneratedName(kind,id,item));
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
    session.ComponentStatus.clear();
    if(!clipboard||!*clipboard){session.ComponentStatus="Clipboard is empty.";return;}
    try{
        const auto packet=AlterEgo::Untrusted::ParseClipboard(clipboard);
        std::string kind,error;AlterEgo::Composable::Component imported;
        if(!AlterEgo::Composable::ImportComponent(packet,kind,imported,error))session.ComponentStatus=error;
        else{
            session.ComponentCommand={ComponentUICommand::ImportPortableComponent,"",kind,"",imported.name,packet};
        }
    }catch(const std::exception& e){session.ComponentStatus="Invalid or oversized component clipboard.";}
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
void ComponentRowMenu(const ComponentJson& doc,const std::string& kind,const ComponentJson& item,bool reference,bool mutableActions){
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
            if(session.ComponentSelectedKind==d.kind&&session.ComponentSelectedId==d.id)session.ComponentSelectedId.clear();
            d={};ImGui::CloseCurrentPopup();
        }else d.error="Could not delete the component. Original data retained.";
    }else if(action==AlterEgo::UI::EditAction::Cancel||AlterEgo::UI::EditorEscape()){d={};ImGui::CloseCurrentPopup();}
    ImGui::EndPopup();
}
static void OwnerLoadoutContext(const std::string& targetId){
    AlterEgo::UI::EntityContext("##owner_loadout_actions",[&]{
        for(const auto& b:AlterEgo::GW2API::GetSavedBuilds())if(b.id==targetId){SavedLoadoutSelectorActions(b,nullptr);break;}
    });
}
static bool SelectComponentOwnerLoadout(const char* id,const ComponentJson& doc,const ComponentJson& loadout,
    const std::string& name,const std::string& trailing={}){
    const auto* base=ComponentUIFind(doc,"base_build",loadout.at("refs").value("base_build",std::string()));
    const auto profession=base?ComponentUIProfession("base_build",base->at("data"),base->value("id",std::string())):std::string{};
    const auto elite=base?ComponentUIElite("base_build",base->at("data")):nullptr;
    const bool clicked=SelectProfessionIdentityEntry(id,false,profession,name,IdentityEliteIcon(elite),ImGuiSelectableFlags_None,trailing);
    OwnerLoadoutContext(loadout.value("id",std::string()));
    return clicked;
}
void RenderComponentLibrary() {
    using namespace AlterEgo;
    const auto& doc=ComponentUISnapshot();
    if(!doc.contains("components")||!doc["components"].is_object()){
        ImGui::TextDisabled("Component library is not available.");return;
    }
    if(session.ComponentPendingKind>=0&&session.ComponentPendingKind<IM_ARRAYSIZE(kComponentKinds)){
        const std::string kind=kComponentKinds[session.ComponentPendingKind].kind;
        session.ComponentPendingKind=-1;
        auto id=session.ComponentSelectIdPending;
        if(id.empty()&&!session.ComponentSelectNamePending.empty()){
            const auto group=doc["components"].find(kind);
            if(group!=doc["components"].end())for(auto it=group->rbegin();it!=group->rend();++it)
                if(it->value("name",std::string())==session.ComponentSelectNamePending){id=it->value("id",std::string());break;}
        }
        if(!id.empty())ComponentUIOpenLibrary(kind,id);
        session.ComponentSelectIdPending.clear();session.ComponentSelectNamePending.clear();
    }
    const UI::SplitPanel split(Browse().componentWidth,270.f,160.f,220.f);
    UI::BeginAnchoredListPane("##component_list",ImVec2(split.left,0));
    UI::SearchToolbar("components","Search components...",session.ComponentSearch,
        [&]{
            UI::FilterChips chips;
            for(const auto& kind:session.ComponentKindFilters)
                chips.push_back({"kind/"+kind,ComponentLabel(kind),[kind]{session.ComponentKindFilters.erase(kind);}});
            if(session.ComponentUnusedOnly)chips.push_back({"usage","Unused only",[]{session.ComponentUnusedOnly=false;}});
            return chips;
        },
        [&]{
            std::vector<std::pair<std::string,std::string>> kinds;
            for(int n:kComponentGroupOrder)kinds.emplace_back(kComponentKinds[n].kind,kComponentKinds[n].label);
            UI::MultiFilterChoice("Component type",session.ComponentKindFilters,kinds);
        },
        [&]{session.ComponentKindFilters.clear();session.ComponentUnusedOnly=false;});
    const char* sorts[]={"Name","Loadout count"};
    const float gap=ImGui::GetStyle().ItemSpacing.x;
    const float checkboxWidth=ImGui::GetFrameHeight()+ImGui::CalcTextSize("Unused only").x+ImGui::GetStyle().ItemInnerSpacing.x;
    const float available=ImGui::GetContentRegionAvail().x;
    const bool oneRow=available>=checkboxWidth+24.f+2*gap+75.f;
    ImGui::SetNextItemWidth(std::max(50.f,std::min(120.f,available-24.f-gap-(oneRow?checkboxWidth+gap:0.f))));
    if(UI::Combo("##component_sort",&session.ComponentSort,sorts,IM_ARRAYSIZE(sorts)))session.ComponentSortAscending=true;
    if(ImGui::IsItemHovered()&&session.ComponentSort==1)UI::Hint("Sort by the number of Loadouts using each component.");
    ImGui::SameLine();UI::SortDirectionButton("##component_sortdir",session.ComponentSortAscending);
    if(oneRow)ImGui::SameLine();
    ImGui::Checkbox("Unused only",&session.ComponentUnusedOnly);
    if(ImGui::IsItemHovered())UI::Hint("Only components not used by any Loadout or Equipment Set.");
    if(!session.ComponentStatus.empty())ImGui::TextWrapped("%s",session.ComponentStatus.c_str());
    ImGui::Separator();
    const auto searchWords=AlterEgo::Search::Words(session.ComponentSearch);
    const bool searching=!searchWords.empty();
    using Key=std::tuple<uint64_t,std::vector<std::string>,std::set<std::string>,bool,int,bool>;
    static ComponentBrowse::Preparation<Key,ComponentBrowse::ComponentRows> preparation;
    const Key key{session.ComponentProjectionGeneration,searchWords,session.ComponentKindFilters,
        session.ComponentUnusedOnly,session.ComponentSort,session.ComponentSortAscending};
    preparation.Update(key,[&]{
        std::vector<std::string> kinds;
        for(int n:kComponentGroupOrder)kinds.emplace_back(kComponentKinds[n].kind);
        return ComponentBrowse::PrepareComponents(doc,kinds,session.ComponentKindFilters,searchWords,
            session.ComponentUnusedOnly,session.ComponentSort==1,session.ComponentSortAscending,
            [&](const auto& kind,const auto& id){return ComponentUIUsage(doc,kind,id);},
            ComponentUIEffectiveLoadoutCount,
            [&](const auto& kind,const auto& item,const auto& id,const auto& name){
                return std::vector<std::string>{name,id,ComponentUIProfession(kind,item["data"],id),ComponentUIShortDescription(kind,item["data"])};
            });
    });
    const auto& prepared=preparation.Get();
    const auto& groups=prepared.groups;
    const auto count=prepared.count;
    bool selectedMatches=prepared.visibleIds.count({session.ComponentSelectedKind,session.ComponentSelectedId})!=0;
    const auto setAllGroups=[&](bool open){
        bool changed=false;
        for(const auto& g:groups)changed=AlterEgo::GroupBrowse::SetExpanded(Browse().collapsedKinds,g.kind,true,open)||changed;
        if(changed)SaveSession();
    };
    ImGui::TextDisabled("%zu matching component%s",count,count==1?"":"s");
    UI::ExpansionItemContext("##component_count_expansion",true,!searching,setAllGroups);
    UI::BeginAnchoredListResults();
    bool first=true;
    const auto revealId=session.ComponentRevealId;
    for(const auto& g:groups){
        const auto& kind=g.kind;ImGui::PushID(kind.c_str());
        if(!first)ImGui::Spacing();
        first=false;
        const bool expanded=AlterEgo::GroupBrowse::Expanded(Browse().collapsedKinds,kind,true,searching);
        const auto summary=std::to_string(g.items.size());
        bool toggle=CompletionTheme::CenteredSectionToggle(expanded,ComponentLabel(kind));
        CompletionTheme::SectionHeading(ComponentLabel(kind),nullptr,summary.c_str(),CompletionTheme::kAvailableText);
        // The canonical heading is drawn with a dummy; add a transparent
        // hit target only over that heading, leaving the chevron alone.
        const auto heading=CompletionTheme::BeginHeadingTarget("##category_actions");
        toggle=ImGui::IsItemClicked(ImGuiMouseButton_Left)||toggle;
        if(ImGui::BeginPopupContextItem("##category_menu")){
            ComponentCreationMenu(kind);ImGui::Separator();
            UI::ExpansionActions(false,!searching,[&](bool open){
                if(AlterEgo::GroupBrowse::SetExpanded(Browse().collapsedKinds,kind,true,open))SaveSession();
            });
            ImGui::EndPopup();
        }
        CompletionTheme::EndHeadingTarget(heading);
        if(toggle&&AlterEgo::GroupBrowse::Toggle(Browse().collapsedKinds,kind,searching))SaveSession();
        if(expanded)for(const auto& entry:g.items){
            const auto* item=&doc.at("components").at(kind).at(entry.index);
            const auto id=item->value("id",std::string()),name=item->value("name",id);
            const int users=entry.key.loadouts;
            ImGui::PushID(id.c_str());
            const bool selected=session.ComponentSelectedKind==kind&&session.ComponentSelectedId==id;
            const bool clicked=ComponentUISelectable(kind,*item,"["+std::to_string(users)+"]","###row",selected);
            if(selected&&AlterEgo::GroupBrowse::ConsumeReveal(session.ComponentRevealId,AlterEgo::GroupBrowse::PathKey({kind,id})))ImGui::SetScrollHereY(.5f);
            if((clicked||(!LibraryDraftOpen()&&ImGui::IsItemClicked(ImGuiMouseButton_Right)))&&!selected){
                MarkNavigation();session.ComponentSelectedKind=kind;session.ComponentSelectedId=id;selectedMatches=true;
            }
            if(ImGui::BeginPopupContextItem("##component_actions")){ComponentRowMenu(doc,kind,*item);ImGui::EndPopup();}
            ImGui::PopID();
        }
        ImGui::PopID();
    }
    if(session.ComponentRevealId==revealId)session.ComponentRevealId.clear();
    if(ImGui::BeginPopupContextWindow("##component_empty_actions",ImGuiPopupFlags_MouseButtonRight|ImGuiPopupFlags_NoOpenOverItems)){
        ComponentCreationMenu();ImGui::Separator();
        UI::ExpansionActions(true,!searching,setAllGroups);ImGui::EndPopup();
    }
    ImGui::EndChild(); // results
    ImGui::EndChild(); // anchored pane
    if(split.Divider("##component_split",Browse().componentWidth))SaveSettings();
    AlterEgo::UI::BeginChild("##component_detail",ImVec2(0,0),true);
    const std::string kind=session.ComponentSelectedKind;
    const auto* item=ComponentUIFind(doc,kind,session.ComponentSelectedId);
    const auto group=doc["components"].find(kind);
    if(!item){session.ComponentSelectedKind.clear();session.ComponentSelectedId.clear();ImGui::TextDisabled("Choose a saved component to view or edit.");}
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
            const auto owner=session.ComponentSkillOwners.find(id);
            if(profession.empty()&&owner!=session.ComponentSkillOwners.end()&&!owner->second.conflict&&!owner->second.incomplete){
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
            const auto& duplicateGraph=session.ComponentReferenceGraph;
            const bool duplicateGraphReady=session.ComponentReferenceGraphValid;
            static uint64_t duplicateProjection=0;
            static std::string pendingSource,pendingSurvivor,pendingKind;
            static uint64_t pendingRevision=0;
            const auto revision=AlterEgo::GW2API::GetBuildLibraryRevision();
            if(duplicateRevision!=revision||duplicateProjection!=session.ComponentProjectionGeneration||duplicateKind!=kind||duplicateId!=id) {
                duplicates.clear();
                if(group!=doc["components"].end()&&group->is_array())
                    for(const auto& candidate:*group) {
                        const auto other=candidate.value("id",std::string());
                        if(other!=id&&candidate.contains("data")&&
                            AlterEgo::NativeLibrary::ExactContent(candidate.at("data"),item->at("data"))&&
                            (kind!="skills"||AlterEgo::Composable::StoredSkillsElite(item->at("data"))))
                            duplicates.push_back(other);
                    }
                duplicateRevision=revision;duplicateProjection=session.ComponentProjectionGeneration;duplicateKind=kind;duplicateId=id;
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
                        session.ComponentCommand={ComponentUICommand::Consolidate,pendingSurvivor,pendingKind,pendingSource,"",ComponentJson::object(),pendingRevision};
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
        using UsersKey=std::tuple<uint64_t,std::string,std::string>;
        static ComponentBrowse::Preparation<UsersKey,ComponentBrowse::ComponentUsers> usedBy;
        usedBy.Update({session.ComponentProjectionGeneration,kind,id},[&]{
            return ComponentBrowse::PrepareComponentUsers(doc,kind,id,effectiveIds);
        });
        const auto& users=usedBy.Get();
        if(!effectiveIds.empty()){
            ImGui::TextUnformatted("Loadouts");
            for(const auto& [index,inherited]:users.loadouts){
                const auto& loadout=doc.at("loadouts")[index];
                const auto loadoutId=loadout.value("id",std::string());
                anyUsage=true;
                const auto name=loadout.at("metadata").value("name",loadoutId);
                ImGui::PushID("usage_loadout");ImGui::PushID(loadoutId.c_str());
                if(SelectComponentOwnerLoadout("###usage",doc,loadout,name,inherited?"via set":""))
                    RequestLibraryRecord(0,loadoutId);
                ImGui::PopID();ImGui::PopID();
            }
        }
        bool setHeading=false;
        for(auto index:users.sets){
            const auto& set=doc.at("equipment_sets")[index];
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
                        BeginReferenceEditor(loadout,false,ReferenceAction::AssignComponent,kind,id);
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






enum class EquipmentSetAction {Edit,Rename,Duplicate,Delete};
static void RunEquipmentSetAction(EquipmentSetAction action,const ComponentJson& set,int users){
    const auto id=set.value("id",std::string()),name=set.value("name",id);
    const bool naming=action==EquipmentSetAction::Rename||action==EquipmentSetAction::Duplicate;
    if(naming&&session.SetNameAction.open&&session.SetNameTarget.id==id&&session.SetNameAction.duplicate==(action==EquipmentSetAction::Duplicate)){session.SetNameAction.pending=true;return;}
    if(naming&&LibraryDraftOpen()){
        RequestLibraryEditorSwitch([id]{return ComponentUIFindSet(ComponentUISnapshot(),id)!=nullptr;},
            [id,action]{if(const auto* current=ComponentUIFindSet(ComponentUISnapshot(),id))RunEquipmentSetAction(action,*current,0);});return;
    }
    if(action==EquipmentSetAction::Delete&&LibraryDraftOpen()){if(APIDefs)APIDefs->GUI_SendAlert("Finish the current Library editor first.");return;}
    const AlterEgo::RecordSelection::RevisionTarget target{id,name,AlterEgo::GW2API::GetBuildLibraryRevision()};
    switch(action){
    case EquipmentSetAction::Edit:BeginReferenceEditor(set,true);break;
    case EquipmentSetAction::Rename:
    case EquipmentSetAction::Duplicate:
        session.SetNameTarget=target;session.SetNameAction.Start(name,action==EquipmentSetAction::Duplicate);break;
    case EquipmentSetAction::Delete:
        if(!users){session.SetDeleteTarget=target;session.SetDeletePending=true;session.SetDeleteError.clear();}break;
    }
}
static void EquipmentSetCreationMenu(){
    using namespace AlterEgo::UI;
    if(MenuAction("New",MenuIcon::New))BeginNewEquipmentSet();
}
void RenderEquipmentSetNameEditor(){
    using namespace AlterEgo;
    if(!session.SetNameTarget.id.empty()){
        const auto& doc=ComponentUISnapshot();
        const auto sets=doc.find("equipment_sets");
        const bool valid=session.SetNameTarget.Current(GW2API::GetBuildLibraryRevision())&&sets!=doc.end()&&sets->is_array()&&
            std::any_of(sets->begin(),sets->end(),[&](const auto& set){return set.value("id",std::string())==session.SetNameTarget.id;});
        UI::RenderNameAction("Name Equipment Set##set_name_action",session.SetNameAction,valid,
            session.SetNameAction.duplicate?"Create a separate set with the same component references.":"Only the name will change.",
            [&](const std::string& name,bool duplicate){
                std::string savedId;
                const bool ok=duplicate?GW2API::DuplicateEquipmentSet(session.SetNameTarget.id,name,&savedId,session.SetNameTarget.revision):
                    GW2API::RenameEquipmentSet(session.SetNameTarget.id,name,session.SetNameTarget.revision);
                if(ok&&duplicate){Browse().setSelectedId=savedId;NavigateToLibraryCollection(3);}
                if(ok)session.SetNameTarget={};
                return ok;
            });
        if(!session.SetNameAction.open)session.SetNameTarget={};
    }
}
void RenderEquipmentSetLibrary() {
    using namespace AlterEgo;
    const auto& doc=ComponentUISnapshot();
    auto& search=session.EquipmentSetSearch;
    if(!doc.contains("equipment_sets")){ImGui::TextDisabled("Equipment set library unavailable.");return;}
    const ComponentJson* selected=nullptr;
    const auto& sets=doc.at("equipment_sets");
    static ComponentBrowse::EquipmentSetProjection projection;
    const UI::SplitPanel split(Browse().equipmentSetWidth,220.f,130.f,220.f);
    UI::BeginAnchoredListPane("##equipment_set_list",ImVec2(split.left,0));
    UI::SearchField("equipment_sets_search","Search equipment sets...",search);ImGui::Separator();
    UI::BeginAnchoredListResults();
    bool selectedVisible=false;
    if(sets.empty())ImGui::TextDisabled("No equipment sets. Right-click to create one.");
    const auto searchWords=AlterEgo::Search::Words(search);
    projection.Update(session.ComponentProjectionGeneration,doc,searchWords);
    auto& usage=projection.usage;
    const auto selectedIndex=projection.byId.find(Browse().setSelectedId);
    if(selectedIndex!=projection.byId.end())selected=&sets[selectedIndex->second];
    for(const auto index:projection.visible) {
        const auto& set=sets[index];
        const auto id=set.value("id",std::string()),name=set.value("name",id);
        ImGui::PushID(id.c_str());
        const bool clicked=UI::SelectableOption((name+"###set_row").c_str(),id==Browse().setSelectedId);
        if((clicked||(!LibraryDraftOpen()&&ImGui::IsItemClicked(ImGuiMouseButton_Right)))&&id!=Browse().setSelectedId) {
            MarkNavigation();Browse().setSelectedId=id;selected=&set;
        }
        if(id==Browse().setSelectedId)selectedVisible=true;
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
    if(split.Divider("##equipment_set_split",Browse().equipmentSetWidth))SaveSettings();
    AlterEgo::UI::BeginChild("##equipment_set_detail",ImVec2(0,0),true);
    if(!selected){Browse().setSelectedId.clear();ImGui::TextDisabled("Select an equipment set.");}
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
    const auto usersIt=projection.users.find(id);
    if(usersIt!=projection.users.end()&&!usersIt->second.empty()&&
        ImGui::BeginTable("##equipment_set_used_by",2,UI::CompactReferenceTableFlags)){
        ReferenceTableColumns();
        for(auto index:usersIt->second){
            const auto& l=doc.at("loadouts")[index];
            const auto target=l.value("id",std::string());
            const auto name=l.at("metadata").value("name",target);
            const bool available=!target.empty()&&LibraryRecordExists(0,"",target);
            const auto label=available?name:name+" (unavailable)";
            ImGui::PushID(target.c_str());
            if(UI::ReferencePreviewRow("##used_by","Loadout",label,false,
                available?"Open Loadout; right-click for actions.":nullptr,available)&&available)
                RequestLibraryRecord(0,target);
            if(available)OwnerLoadoutContext(target);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if(ImGui::BeginTable("##equipment_set_refs",2,AlterEgo::UI::CompactReferenceTableFlags)) {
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
                BeginReferenceEditor(loadout,false,ReferenceAction::ApplySet,"",id);
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    ImGui::EndChild();
    }
    ImGui::EndChild();
    auto findSet=[&](const std::string& key){return std::find_if(sets.begin(),sets.end(),[&](const auto& set){return set.value("id",std::string())==key;});};
    if(session.SetDeletePending){session.SetDeletePending=false;ImGui::OpenPopup("Delete equipment set?");}
    if(UI::BeginConfirmationModal("Delete equipment set?","Delete")){
        const bool valid=session.SetDeleteTarget.Current(GW2API::GetBuildLibraryRevision())&&usage[session.SetDeleteTarget.id]==0&&findSet(session.SetDeleteTarget.id)!=sets.end();
        ImGui::TextWrapped("Delete unused set '%s'? Its components are retained.",session.SetDeleteTarget.name.c_str());
        if(!valid)ImGui::TextWrapped("Library changed or the set is referenced. Cancel and review again.");
        const auto action=UI::ConfirmCancel("set_delete",valid,"Delete","Library changed or referenced.",session.SetDeleteError.c_str());
        if(action==UI::EditAction::Save){
            if(GW2API::RemoveEquipmentSet(session.SetDeleteTarget.id,session.SetDeleteTarget.revision)){
                if(Browse().setSelectedId==session.SetDeleteTarget.id)Browse().setSelectedId.clear();
                session.SetDeleteTarget={};ImGui::CloseCurrentPopup();
            }else session.SetDeleteError="Could not delete the Equipment Set. Original data retained.";
        }else if(action==UI::EditAction::Cancel||UI::EditorEscape()){session.SetDeleteTarget={};ImGui::CloseCurrentPopup();}
        ImGui::EndPopup();
    }
}

void ProcessComponentUICommand() {
    if (session.ComponentCommand.type == ComponentUICommand::None) return;
    const auto command = session.ComponentCommand;
    session.ComponentCommand = ComponentUICommand{};
    const bool fromSeparateSet=session.SeparateSet.queued&&command.type==ComponentUICommand::SaveSet;
    if(fromSeparateSet)session.SeparateSet.queued=false;
    const bool fromReferenceEditor=session.ReferenceEditor.queued;
    session.ReferenceEditor.queued=false;
    const bool fromEditor = session.ComponentEditorSaveQueued;
    session.ComponentEditorSaveQueued = false;
    bool success = false;
    using API = AlterEgo::GW2API;
    if (command.expected_revision && command.expected_revision!=API::GetBuildLibraryRevision()) {
        session.ComponentStatus="Library changed; reopen the editor or review duplicates again.";
        if(fromEditor) {session.ComponentEditorError=session.ComponentStatus;session.ComponentEditorOpen=true;}
        if(fromReferenceEditor){session.ReferenceEditor.error=session.ComponentStatus;session.ReferenceEditor.open=true;}
        if(fromSeparateSet)session.SeparateSet.error=session.ComponentStatus;
        if(APIDefs) APIDefs->GUI_SendAlert(session.ComponentStatus.c_str());
        return;
    }
    switch (command.type) {
    case ComponentUICommand::CreateSet:
        success=API::CreateEquipmentSet(command.name,command.data.at("refs").get<ReferenceMap>(),command.expected_revision,&Browse().setSelectedId);
        if(success){session.EquipmentSetSearch.clear();MarkNavigation();}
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
        success=API::SaveLoadoutAsEquipmentSet(command.loadout_id,command.name,&Browse().setSelectedId,command.data.get<std::set<std::string>>(),command.expected_revision);
        if(success){Browse().collection=3;MarkNavigation();}
        break;
    case ComponentUICommand::DuplicateSet:
        success=API::DuplicateEquipmentSet(command.component_id,command.name,&Browse().setSelectedId,command.expected_revision);
        break;
    case ComponentUICommand::AssignSetPart:
        success=API::AssignEquipmentSetComponent(command.loadout_id,command.kind,command.component_id,command.expected_revision);
        break;
    case ComponentUICommand::RenameSet:
        success=API::RenameEquipmentSet(command.component_id,command.name);
        break;
    case ComponentUICommand::RemoveSet:
        success=API::RemoveEquipmentSet(command.component_id,command.expected_revision);
        if(success&&Browse().setSelectedId==command.component_id)Browse().setSelectedId.clear();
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
        if (success && Browse().collection == 2) {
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
            Browse().collection = 0;MarkNavigation();
            const auto& builds = API::GetSavedBuilds();
            if (!builds.empty()) Browse().selectedId=builds.back().id;
            Browse().detailsFetched = false;
        }
        break;
    case ComponentUICommand::RemoveUnused:
        success=API::DeleteUnusedLoadoutComponent(command.kind,command.component_id,command.expected_revision);
        if (success && session.ComponentSelectedKind==command.kind && session.ComponentSelectedId == command.component_id)
            session.ComponentSelectedId.clear();
        break;
    default: break;
    }
    if (success) {
        if(fromReferenceEditor)session.ReferenceEditor={};
        if(fromSeparateSet)session.SeparateSet={};
        Browse().detailsFetched = false;
        AlterEgo::LibraryRuntime::Draft().draftId.clear();
        session.ComponentStatus.clear();
    } else {
        session.ComponentStatus = "Could not apply component change. Check component compatibility or data fields.";
        // Preserve the draft on a rejected transaction (e.g. the source
        // Loadout was reassigned while Make Private & Edit was open).
        if(fromReferenceEditor){session.ReferenceEditor.error=session.ComponentStatus;session.ReferenceEditor.open=true;}
        if(fromSeparateSet)session.SeparateSet.error=session.ComponentStatus;
        if (fromEditor) {
            session.ComponentEditorError = session.ComponentStatus;
            session.ComponentEditorOpen = true;
        }
    }
    if (APIDefs) APIDefs->GUI_SendAlert(success
        ? "Loadout component updated." : session.ComponentStatus.c_str());
}




bool ComposableBeforeWindowVisualDemand(){
    return session.SeparateSet.open||
        (!session.ComponentNameTarget.id.empty()&&session.ComponentNameAction.open)||
        (!session.SetNameTarget.id.empty()&&session.SetNameAction.open);
}
bool ComposableEditorOpen(){return session.ComponentEditorOpen||session.ComponentEditorSaveQueued||!session.ComponentNameTarget.id.empty()||!session.SetNameTarget.id.empty()||session.ReferenceEditor.open||session.ReferenceEditor.queued||session.SeparateSet.open||session.SeparateSet.queued;}
bool ComposableEditorSaving(){return session.ComponentEditorSaveQueued||session.ReferenceEditor.queued||session.SeparateSet.queued||session.ComponentCommand.type!=ComponentUICommand::None;}
bool ComposableEditorDirty(){return (session.ComponentEditorOpen&&ComponentEditorDirty())||(session.ReferenceEditor.open&&ReferenceEditorDirty(session.ReferenceEditor))||(session.ComponentNameAction.open&&session.ComponentNameAction.Dirty())||(session.SetNameAction.open&&session.SetNameAction.Dirty())||(session.SeparateSet.open&&session.SeparateSet.Dirty());}
void DiscardComposableEditors(){
    session.ComponentEditorOpen=false;session.ComponentSlotOpen=false;session.ComponentGearOpenRequested=false;
    session.ComponentCloseRequested=false;session.ComponentGearSelectedSlot.clear();session.ComponentGearRemovalPending.clear();
    session.ReferenceEditor={};session.SeparateSet={};session.ComponentNameTarget={};session.ComponentNameAction={};session.SetNameTarget={};session.SetNameAction={};
}
void RevealCapturedComponent(int kind,const std::string& id,bool clearName){session.ComponentPendingKind=kind;session.ComponentSelectIdPending=id;if(clearName)session.ComponentSelectNamePending.clear();}
void CaptureComposableNavigation(NavigationSnapshot& s){
    if(s.collection==2){
        s.id=session.ComponentSelectedId;s.kind=session.ComponentSelectedKind;s.search=session.ComponentSearch;
        s.componentKinds=session.ComponentKindFilters;s.sort=session.ComponentSort;s.first=session.ComponentUnusedOnly;s.other=session.ComponentSortAscending;
    }else{s.id=Browse().setSelectedId;s.search=session.EquipmentSetSearch;}
}
void RestoreComposableNavigation(const NavigationSnapshot& s){
    if(s.collection==2){
        session.ComponentSelectedId=s.id;session.ComponentRevealId.clear();session.ComponentSelectedKind=s.kind;session.ComponentKindFilters=s.componentKinds;
        session.ComponentSearch=s.search;session.ComponentSort=s.sort;session.ComponentUnusedOnly=s.first;session.ComponentSortAscending=s.other;
        session.ComponentSelectIdPending.clear();session.ComponentSelectNamePending.clear();session.ComponentPendingKind=-1;
    }else{Browse().setSelectedId=s.id;session.EquipmentSetSearch=s.search;}
}

}
