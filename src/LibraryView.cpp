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
#include "LibraryEditorPresentation.h"
#include "ComposableView.h"
#include "NavigationHistory.h"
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
namespace AlterEgo::LibraryView {
using FashionAction=AlterEgo::FashionView::FashionAction;
BrowseState& Browse(){static BrowseState state;return state;}
// Equipment slot display order (paper doll layout)
static const char* EQUIPMENT_SLOTS_LEFT[] = {
    "Helm", "Shoulders", "Coat", "Gloves", "Leggings", "Boots"
};
static const char* EQUIPMENT_SLOTS_RIGHT[] = {
    "Backpack", "Accessory1", "Accessory2", "Amulet", "Ring1", "Ring2"
};
static const char* EQUIPMENT_SLOTS_WEAPONS[] = {
    "WeaponA1", "WeaponA2", "WeaponB1", "WeaponB2",
    "WeaponAquaticA", "WeaponAquaticB"
};
static bool g_NewBuildDialogOpen = false;
static AddonWindowFocusRequest g_NewBuildDialogFocus;
static std::string g_NewBuildError;
static std::string g_NewBuildProfessionPending;
static std::vector<AlterEgo::GameMode> g_NewBuildModes{AlterEgo::GameMode::PvE};
static char g_LibImportBuf[4096] = "";
static char g_LibImportName[128] = "";
// The retry belongs to an exact submitted editor payload, not mutable input.
static void SelectLoadoutAt(int index){
    if(AlterEgo::LibraryRuntime::Draft().mode)return;
    const auto& builds=AlterEgo::GW2API::GetSavedBuilds();
    Browse().selectedId=index>=0&&index<(int)builds.size()?builds[index].id:std::string{};
    Browse().revealId=Browse().selectedId;
}
static std::vector<AlterEgo::GameMode> g_LibImportModes{AlterEgo::GameMode::PvE};
static bool g_LibShowImport = false;
static AddonWindowFocusRequest g_LibImportFocus;
static std::string g_LibImportError;
struct ImportForm {
    std::string input,name;
    std::vector<AlterEgo::GameMode> modes;
    bool operator==(const ImportForm& other)const{return input==other.input&&name==other.name&&modes==other.modes;}
};
using ImportSubmission=AlterEgo::EditorLifecycle::Submission<ImportForm>;
static uint64_t g_LibImportGeneration=0;
static std::optional<ImportSubmission> g_LibPaletteSubmission,g_LibSourceSubmission;
static std::string g_LibImportPendingProfession;
static ImportForm ImportFormSnapshot(){return {g_LibImportBuf,g_LibImportName,g_LibImportModes};}
static bool ImportDraftDirty(){return g_LibShowImport&&(g_LibImportBuf[0]||g_LibImportName[0]||g_LibImportModes!=std::vector<AlterEgo::GameMode>{AlterEgo::GameMode::PvE});}
static void ClearPaletteRetry(){g_LibPaletteSubmission.reset();g_LibImportPendingProfession.clear();}
static void CloseLibraryImport(){g_LibShowImport=false;ClearPaletteRetry();g_LibImportBuf[0]=0;g_LibImportName[0]=0;g_LibImportError.clear();}
// A Snow Crows page is fetched and parsed on a worker; the library is only
// mutated by the main/UI thread after a complete, validated result arrives.
struct BuildSourceFetchResult {
    bool ready = false;
    bool refresh = false;
    std::string targetId;
    uint64_t revision=0;
    AlterEgo::SnowCrows::Page page;
    std::string error;
};
static bool g_BuildSourceBusy = false; // Main thread only
static bool g_BuildSourceImportBusy=false; // drain retired import results even with the main window hidden
static std::mutex g_BuildSourceResultMutex;
static BuildSourceFetchResult g_BuildSourceResult;
static std::string g_BuildSourceRefreshError;
static void EnterBuildEditMode(const AlterEgo::SavedBuild& build){AlterEgo::LibraryRuntime::Draft().Begin(build);}
static void MarkEditDirty(){AlterEgo::LibraryRuntime::Draft().MarkDirty();}
static bool LoadoutDraftDirty(){return AlterEgo::LibraryRuntime::Draft().Dirty();}
static AlterEgo::RecordSelection::RevisionTarget g_LibDeleteTarget;
static bool g_LibDeletePending=false;
static std::string g_LibDeleteError;
static AlterEgo::UI::NameActionDraft g_LibNameAction;
static AlterEgo::RecordSelection::RevisionTarget g_LibNameTarget;
static std::atomic<bool> g_RelaySending{false};    // relay POST in progress
static std::string g_RelayResultCode;  // 4-char code on success
static std::string g_RelayResultError; // error message on failure
static bool GearDraftDirty(){return AlterEgo::LibraryRuntime::Draft().GearDirty();}
static void CloseLoadoutDraft(){AlterEgo::LibraryRuntime::Draft().Close();}
static bool DiscardProvisionalLoadout(const std::string& id,uint64_t revision){
    if(!AlterEgo::LibraryRuntime::Draft().DiscardProvisional(id,revision))return false;
    Browse().selectedId.clear();return true;
}
static bool g_SaveLibDialogOpen = false;
static std::string g_SaveLibError;
static nlohmann::json g_SaveLibBaseline;
static AddonWindowFocusRequest g_SaveLibDialogFocus;
static char g_SaveLibName[128] = "";
static std::vector<AlterEgo::GameMode> g_SaveLibModes{AlterEgo::GameMode::PvE};
static bool g_SaveLibNameManuallyEdited = false;
static constexpr int kSaveEntireEquipmentSet = AlterEgo::CharacterDetailView::SaveEntireEquipmentSet;
static std::string g_SaveLibAccount;
static constexpr int kSaveFashionTarget=3;
static int g_SaveLibEquipmentMode=0; // offer exact match, independent, new named set
static std::string g_SaveLibSetName;
static std::set<std::string> g_SaveLibSetKinds;
static std::vector<std::pair<std::string,std::string>> g_SaveLibExactSets;
static std::string g_SaveLibSelectedSet;
static int g_SaveLibTarget = 0; // 0 Loadout, 1 new component, 2 replace existing, 3 Fashion
static AlterEgo::Fashion::Look g_SaveLibPendingFashion;
static std::string g_SaveLibFashionError;
static std::string g_SaveLibUpdateId;
static AlterEgo::SavedBuild g_SaveLibPendingCapture;
static std::string g_SaveLibPendingKind, g_SaveLibPendingId, g_SaveLibPendingName;
static bool g_SaveLibUpdateConfirmPending = false;
static int g_SaveLibComponentKind = 0;

static int g_SaveLibEquipTab = 0;          // Selected equipment tab number (1-based)
static std::string g_SaveLibCharName;      // Original capture label
static std::optional<AlterEgo::CharacterIdentity::Address> g_SaveLibAddress;
static int g_SaveLibBuildTab = 0;       // Live build tab ID being captured
static nlohmann::json CaptureFormSnapshot(){
    return {{"target",g_SaveLibTarget},{"kind",g_SaveLibComponentKind},{"update",g_SaveLibUpdateId},
        {"modes",g_SaveLibModes},{"build",g_SaveLibBuildTab},{"equipment",g_SaveLibEquipTab},
        {"equipment_mode",g_SaveLibEquipmentMode},{"set_name",g_SaveLibSetName},
        {"set_kinds",g_SaveLibSetKinds},{"name",g_SaveLibNameManuallyEdited?std::string(g_SaveLibName):std::string{}}};
}
void RenderSaveLiveBuildAction(const AlterEgo::Character& ch, AlterEgo::CharacterDetailView::State& characterDetail, int preferredEquipTab, bool stacked, float buttonWidth);
// Shared by Characters, Save, and Compare. Saved library data is irrelevant.
int GetRetrievedEquipmentTabCount(const AlterEgo::Character& ch) {
    return AlterEgo::EquipmentTabCore::Count(ch);
}


void OpenSaveLiveBuildDialog(const AlterEgo::Character& ch, const AlterEgo::BuildTemplate& bt, int equipmentTab, int componentKind);
// Shared reference preview; callers supply only observed/configured types.
// The shared declaration is in LibraryView.h.

bool DecodeBuildLink(const std::string& link, const std::string& name, AlterEgo::GameMode mode, AlterEgo::SavedBuild& out);

static std::string EncodeBuildTabChatLinkChecked(const AlterEgo::BuildTemplate& bt,std::string* failure) {
    if(failure)failure->clear();
    if(bt.profession=="Ranger"||bt.profession=="Revenant"){
        const bool legend=bt.profession=="Revenant";
        const auto slots=AlterEgo::SkillEdit::JsonCompanionSlots(LiveCompanionPayload(bt,legend),legend?255u:UINT32_MAX);
        if(!AlterEgo::SkillEdit::CompanionPairsRepresentable(slots)){
            if(failure)*failure=legend?"Legend selection is incomplete or unresolved.":"Pet selection is incomplete or unresolved.";
            return {};
        }
    }
    const auto catalog=AlterEgo::PublicCatalog::Get();
    auto projected=bt;
    for(int env=0;env<2;++env){
        const auto skills=AlterEgo::GW2API::ProjectLiveSkills(bt,env!=0);
        for(size_t i=0;i<skills.slots.size();++i)
            if(skills.slots[i].evidence==AlterEgo::SkillEdit::SlotEvidence::Unresolved){
                if(failure)*failure=std::string(env?"Aquatic ":"Terrestrial ")+AlterEgo::SkillEdit::SlotLabel(i)+" selection is unresolved.";
                return {};
            }
        AlterEgo::SkillEdit::ApplyRetrievedSkillProjection(env?projected.aquatic_skills:projected.terrestrial_skills,skills);
    }
    const auto link=AlterEgo::ProjectDerivedBuildLink(projected,
        [](uint32_t specId,int tier,int traitId){
            return AlterEgo::GW2API::ResolveBuildTraitChoice(specId,tier,traitId);
        },
        [&](uint32_t id,int env,int slot,const AlterEgo::DecodedBuildLink& decoded)->std::optional<uint32_t>{
            if(!id)return 0u;
            const auto value=bt.profession=="Revenant"?
                AlterEgo::GW2API::ResolveContextualRevenantSkillPalette(id,AlterEgo::WireLegendPaletteContext(decoded,env),env,slot):
                AlterEgo::GW2API::GetPaletteIdFromSkill(bt.profession,id);
            return value?std::optional<uint32_t>(value):std::nullopt;
        },
        [&](int i)->std::optional<uint32_t>{
            const auto& name=i<2?bt.legends.terrestrial[i]:bt.legends.aquatic[i-2];
            if(name.empty())return 0;
            const auto id=AlterEgo::PublicCatalog::LegendCode(catalog->legends,name);
            if(!id)return std::nullopt;
            return id;
        },std::nullopt,std::nullopt,failure);
    return link?AlterEgo::ChatLink::EncodeBuild(*link):std::string{};
}

std::string EncodeBuildTabChatLink(const AlterEgo::BuildTemplate& bt){
    return EncodeBuildTabChatLinkChecked(bt,nullptr);
}

// Demand only missing metadata through the established public reference owners.
// Both live and saved sharing use the same cache-only checked projection.
template<class Build>
static bool PrepareBuildLinkMetadata(const Build& build,std::string* failure){
    std::vector<uint32_t> missing;
    for(const auto& spec:build.specializations){
        if(!spec.spec_id||!(spec.traits[0]>0||spec.traits[1]>0||spec.traits[2]>0))continue;
        const auto info=AlterEgo::GW2API::GetSpecInfo(spec.spec_id);
        if(!info||info->major_traits.size()<9)missing.push_back(spec.spec_id);
    }
    if(!missing.empty())AlterEgo::GW2API::FetchSpecDetailsAsync(missing);
    if(!AlterEgo::GW2API::HasPaletteData(build.profession)){
        AlterEgo::GW2API::FetchProfessionPaletteAsync(build.profession);
        if(failure)*failure="Profession skill-palette metadata unavailable: "+build.profession+".";
        return false;
    }
    if(!missing.empty()){
        if(failure)*failure="Specialization metadata unavailable: ID "+std::to_string(missing.front())+".";
        return false;
    }
    return true;
}

static std::string ResolveLiveBuildLink(const AlterEgo::Character& ch,const AlterEgo::BuildTemplate& bt,
    std::string* failure){
    auto build=bt;
    if(build.profession.empty())build.profession=ch.profession;
    if(!PrepareBuildLinkMetadata(build,failure))return {};
    return EncodeBuildTabChatLinkChecked(build,failure);
}

static std::string ResolveSavedBuildLink(const AlterEgo::SavedBuild& build,std::string* failure){
    if(failure)failure->clear();
    // A current recorded link is distinct from archived import provenance.
    // Recover missing current links from the exact selected Loadout only.
    if(!build.chat_link.empty())return build.chat_link;
    if(!PrepareBuildLinkMetadata(build,failure))return {};
    return AlterEgo::GW2API::EncodeSavedBuildToChatLink(build,failure);
}

static void RenderBuildLinkFailure(const std::string& failure){
    if(!failure.empty())ImGui::TextDisabled("%s",failure.c_str());
}

static void RenderBuildLinkCopy(const std::string& link,const std::string& failure,const char* label){
    if(AlterEgo::UI::MenuAction(label,AlterEgo::UI::MenuIcon::Link,!link.empty())){
        CopyToClipboard(link);
        if(APIDefs)APIDefs->GUI_SendAlert("Build link copied to clipboard!");
    }
    if(link.empty())RenderBuildLinkFailure(failure);
}

void RenderLiveBuildLinkCopy(const AlterEgo::Character& ch,const AlterEgo::BuildTemplate& bt){
    std::string failure;
    const auto link=ResolveLiveBuildLink(ch,bt,&failure);
    RenderBuildLinkCopy(link,failure,"Copy Build Chat Link");
}

// Capture an native API build tab directly rather than round-tripping through a chat link.
// A link is still recorded when the profession palette is available, but missing
// palette data cannot prevent saving the real skill/trait IDs already in memory.
void OpenSaveLiveBuildDialog(const AlterEgo::Character& ch, const AlterEgo::BuildTemplate& bt, int equipmentTab, int componentKind) {
    const int requestedEquipment = equipmentTab > 0 ? equipmentTab :
        (ch.active_equipment_tab > 0 ? ch.active_equipment_tab : 1);
    // Compare the original launch context, not the user's edited form fields.
    // Reopening the same dialog should reveal it without discarding its draft.
    const auto address=CharacterAddressFor(ch);
    static int launchBuildTab = 0, launchEquipmentTab = 0, launchKind = -1;
    if(!address){if(APIDefs)APIDefs->GUI_SendAlert("Character identity unavailable. Refresh and try again.");return;}
    namespace Source=AlterEgo::CaptureSource;
    const auto required=Source::Required(componentKind>=0?1:0,componentKind);
    const int tab=bt.tab;
    if(g_SaveLibDialogOpen&&g_SaveLibAddress&&AlterEgo::CharacterIdentity::SameAddress(*address,*g_SaveLibAddress)&&
        launchKind==componentKind&&Source::SameTabs(required,launchBuildTab,launchEquipmentTab,tab,requestedEquipment)){
        g_SaveLibDialogFocus.Request();return;
    }
    const auto source=BoundCharacter(address);
    if(!source||!Source::Qualified(*source,required,tab,requestedEquipment)){
        if(APIDefs)APIDefs->GUI_SendAlert("Requested character, build tab or equipment tab is unavailable. Current draft retained.");
        return;
    }
    if(LibraryDraftOpen()){
        const auto available=[address,tab,requestedEquipment,required]{
            const auto current=BoundCharacter(address);
            return current&&Source::Qualified(*current,required,tab,requestedEquipment);
        };
        RequestLibraryEditorSwitch(available,[address,tab,requestedEquipment,componentKind,required]{
            const auto current=BoundCharacter(address);
            if(!current||!Source::Qualified(*current,required,tab,requestedEquipment))return;
            const auto* build=Source::FindBuild(*current,tab);
            OpenSaveLiveBuildDialog(*current,build?*build:AlterEgo::BuildTemplate{},requestedEquipment,componentKind);
        });return;
    }
    g_SaveLibDialogFocus.Request();
    g_SaveLibAddress=address;
    g_SaveLibAccount=source->account_name;
    launchBuildTab = tab;
    launchEquipmentTab = requestedEquipment;
    launchKind = componentKind;
    g_SaveLibCharName = source->name;
    g_SaveLibBuildTab = tab;
    const auto* selectedBuild=Source::FindBuild(*source,tab);
    const auto profession=selectedBuild&&!selectedBuild->profession.empty()?selectedBuild->profession:source->profession;
    if(selectedBuild&&componentKind<2&&!AlterEgo::GW2API::HasPaletteData(profession))
        AlterEgo::GW2API::FetchProfessionPaletteAsync(profession,true);
    std::string defaultName = source->name + " - " +
        (selectedBuild&&!selectedBuild->name.empty()?selectedBuild->name:("Tab "+std::to_string(tab)));
    snprintf(g_SaveLibName, sizeof(g_SaveLibName), "%s", defaultName.c_str());
    g_SaveLibModes = {AlterEgo::GameMode::PvE};
    g_SaveLibNameManuallyEdited = false;
    g_SaveLibEquipmentMode=0;g_SaveLibSetName.clear();g_SaveLibSetKinds={"weapons","armor","trinkets","runes","sigils","infusions","relic","aquatic"};g_SaveLibExactSets.clear();g_SaveLibSelectedSet.clear();
    g_SaveLibTarget = componentKind >= 0 ? 1 : 0;
    g_SaveLibComponentKind = componentKind >= 0 ? componentKind : 0;
    g_SaveLibUpdateId.clear();
    g_SaveLibFashionError.clear();
    g_SaveLibEquipTab = requestedEquipment;
    g_SaveLibError.clear();g_SaveLibBaseline=CaptureFormSnapshot();
    g_SaveLibDialogOpen = true;
}

// Capture the same retrieved data for both Save and Share. This is a temporary
// in-memory snapshot; only the Save dialog calls AddSavedBuild and persists it.
static AlterEgo::SavedBuild CaptureRetrievedBuildSnapshot(
    const AlterEgo::Character& character,
    const AlterEgo::BuildTemplate& buildTab,
    int equipTab, bool includeGear, const std::string& name,
    AlterEgo::GameMode gameMode, const std::string& chatLink) {
    AlterEgo::SavedBuild sb;
    const auto* capturedChar = &character;
    const auto* capturedTab = &buildTab;
            sb.name = name;
            sb.source_character = capturedChar->name;
            if(const auto address=CharacterAddressFor(*capturedChar))
                sb.source_identity=AlterEgo::CharacterIdentity::CaptureProvenance(*address);
            sb.profession = capturedTab->profession.empty() ? capturedChar->profession : capturedTab->profession;
            sb.game_mode = gameMode;
            sb.chat_link = chatLink;
            for (int i = 0; i < 3; ++i) sb.specializations[i] = capturedTab->specializations[i];
            AlterEgo::GW2API::CaptureLiveSkills(*capturedTab,sb);
            sb.pets = capturedTab->pets;
            sb.weapons = capturedTab->weapons;
            if(sb.profession=="Ranger"){
                auto payload=LiveCompanionPayload(*capturedTab,false);
                if(!payload.empty())sb.pets_source_slots=std::move(payload);
            }else if(sb.profession=="Revenant"){
                auto payload=LiveCompanionPayload(*capturedTab,true);
                const auto slots=AlterEgo::SkillEdit::JsonCompanionSlots(payload,255u);
                for(size_t i=0;i<4;++i)sb.legend_codes[i]=static_cast<uint8_t>(slots.values[i]);
                if(!payload.empty())sb.legends_source_slots=std::move(payload);
            }
            // Optionally populate gear from character equipment
            if (includeGear) {
                const auto* ch = capturedChar;
                if (ch) {
                    // Pre-fetch any item details not yet cached (weapons, upgrades)
                    std::vector<uint32_t> missingIds;
                    for (const auto& eq : ch->equipment) {
                        if (!AlterEgo::IsEquipmentInCapturedBuild(
                                eq.slot, eq.tab, equipTab)) continue;
                        if (eq.id != 0 && !AlterEgo::GW2API::GetItemInfo(eq.id))
                            missingIds.push_back(eq.id);
                        for (auto uid : eq.upgrades) {
                            if (uid != 0 && !AlterEgo::GW2API::GetItemInfo(uid))
                                missingIds.push_back(uid);
                        }
                    }
                    if (!missingIds.empty())
                        AlterEgo::GW2API::FetchItemDetails(missingIds);

                    std::string sharedRune;
                    for (const auto& eq : ch->equipment) {
                        if (!AlterEgo::IsEquipmentInCapturedBuild(
                                eq.slot, eq.tab, equipTab)) continue;

                        AlterEgo::BuildGearSlot gs;
                        gs.slot = eq.slot;
                        gs.item_id = eq.id;
                        gs.infusion_ids = eq.infusions;
                        gs.infusion_snapshot = true;

                        // Resolve stat name
                        gs.stat_id = eq.stat_id;
                        if (!gs.stat_id && eq.id) {
                            const auto item = AlterEgo::GW2API::GetItemInfo(eq.id);
                            if(item)gs.stat_id=AlterEgo::TooltipCore::FixedStatId(item->details);
                        }
                        if (gs.stat_id) {
                            const auto statInfo = AlterEgo::GW2API::GetItemStatInfo(gs.stat_id);
                            if (statInfo) gs.stat_name = statInfo->name;
                        }

                        // Determine if this is an armor or weapon slot for rune/sigil
                        bool isArmor = (eq.slot == "Helm" || eq.slot == "Shoulders" ||
                                        eq.slot == "Coat" || eq.slot == "Gloves" ||
                                        eq.slot == "Leggings" || eq.slot == "Boots");
                        bool isWeapon = (eq.slot.find("Weapon") == 0);

                        // Resolve upgrades (runes for armor, sigils for weapons)
                        for (size_t ui = 0; ui < eq.upgrades.size(); ui++) {
                            if (eq.upgrades[ui] == 0) continue;
                            const auto upInfo = AlterEgo::GW2API::GetItemInfo(eq.upgrades[ui]);
                            std::string upName = upInfo?upInfo->name:std::string();
                            if(!upName.empty())AlterEgo::GW2API::CacheItemNameId(upName, eq.upgrades[ui]);
                            if (isArmor && ui == 0) {
                                gs.rune = upName;
                                gs.rune_id = eq.upgrades[ui];
                                if (sharedRune.empty()) sharedRune = upName;
                            } else if (isWeapon && ui == 0) {
                                gs.sigil = upName;
                                gs.sigil_id = eq.upgrades[ui];
                            } else if (isWeapon && ui == 1) {
                                gs.sigil2 = upName;
                                gs.sigil2_id = eq.upgrades[ui];
                            }
                        }

                        // Resolve weapon type from item details
                        if (isWeapon && eq.id != 0) {
                            const auto itemInfo = AlterEgo::GW2API::GetItemInfo(eq.id);
                            if (itemInfo && itemInfo->details.contains("type"))
                                gs.weapon_type = itemInfo->details["type"].get<std::string>();
                        }

                        sb.gear[eq.slot] = gs;
                    }
                    sb.rune_name = sharedRune;
                    // Store shared rune ID from first armor piece
                    for (const auto& eq2 : ch->equipment) {
                        if (eq2.tab != equipTab) continue;
                        bool isArmor2 = (eq2.slot == "Helm" || eq2.slot == "Shoulders" ||
                                         eq2.slot == "Coat" || eq2.slot == "Gloves" ||
                                         eq2.slot == "Leggings" || eq2.slot == "Boots");
                        if (isArmor2 && !eq2.upgrades.empty() && eq2.upgrades[0] != 0) {
                            sb.rune_id = eq2.upgrades[0];
                            break;
                        }
                    }

                    // Relics from /equipment can be shared (tab 0) even when
                    // displayed in a numbered tab. Keep the original item ID
                    // if public item details have not loaded yet.
                    for (const auto& eq : ch->equipment) {
                        if (eq.slot == "Relic" &&
                            AlterEgo::IsEquipmentInCapturedBuild(
                                eq.slot, eq.tab, equipTab) &&
                            eq.id != 0) {
                            const auto relicInfo = AlterEgo::GW2API::GetItemInfo(eq.id);
                            if (relicInfo) {
                                sb.relic_name = relicInfo->name;
                                // Use exotic relic ID from name cache (legendary relic has a shared ID)
                                sb.relic_id = AlterEgo::GW2API::FindItemIdByName(relicInfo->name);
                            }
                            if (sb.relic_id == 0) sb.relic_id = eq.id; // fallback
                            break;
                        }
                    }
                }
            }

    return sb;
}

// One Save action, rendered in the same place in both character detail views.
// It always captures the selected build tab (or the currently active build if
// nothing has been selected). Equipment view additionally preselects its
// currently displayed equipment set; the dialog can still change that choice.
static void RenderBuildShareMenuItems(const AlterEgo::SavedBuild& build,
    const AlterEgo::Character* liveCharacter = nullptr);

// Resolve the same live snapshot regardless of which UI entry point was used.
int ActiveBuildIndex(const AlterEgo::Character& ch) {
    for (int i = 0; i < (int)ch.build_tabs.size(); ++i)
        if (ch.build_tabs[i].is_active) return i;
    return ch.build_tabs.empty() ? -1 : 0;
}
int ActiveEquipmentTab(const AlterEgo::Character& ch) {
    return ch.active_equipment_tab > 0 ? ch.active_equipment_tab : 1;
}
AlterEgo::SavedBuild MakeLiveShareSnapshot(const AlterEgo::Character& ch, int buildIndex, int equipmentTab) {
    if (buildIndex < 0 || buildIndex >= (int)ch.build_tabs.size()) return {};
    const auto& bt = ch.build_tabs[buildIndex];
    const std::string link=ResolveLiveBuildLink(ch,bt,nullptr);
    return CaptureRetrievedBuildSnapshot(ch, bt, equipmentTab, true,
        ch.name + " - " + (bt.name.empty() ? "Tab " + std::to_string(bt.tab) : bt.name),
        AlterEgo::GameMode::PvE, link);
}
// Header and row share the same immutable captured source and export contents.
// Late palette availability can resolve the link without replacing the captured build.
void RenderLiveShareMenuItems(AlterEgo::SavedBuild& snapshot, const AlterEgo::Character* source, int buildIndex){
    std::string failure="No retrieved build tab.";
    if(snapshot.chat_link.empty()&&source&&buildIndex>=0&&buildIndex<static_cast<int>(source->build_tabs.size()))
        snapshot.chat_link=ResolveLiveBuildLink(*source,source->build_tabs[buildIndex],&failure);
    if(snapshot.chat_link.empty())RenderBuildLinkFailure(failure);
    RenderBuildShareMenuItems(snapshot,source);
}
void RenderSaveLiveBuildAction(const AlterEgo::Character& ch, AlterEgo::CharacterDetailView::State& characterDetail, int preferredEquipTab, bool stacked, float buttonWidth) {
    // Keep a snapshot for the Share popup so it never accidentally uses a
    // similarly named entry from the saved library.
    static AlterEgo::SavedBuild shareSnapshot;
    static int shareBuildIdx = -1;
    static std::optional<AlterEgo::Character> shareSource;

    const bool hasBuilds = !ch.build_tabs.empty();
    int buildIdx = characterDetail.buildTab;
    if (hasBuilds && (buildIdx < 0 || buildIdx >= static_cast<int>(ch.build_tabs.size()))) {
        buildIdx = 0;
        for (int i = 0; i < static_cast<int>(ch.build_tabs.size()); ++i) {
            if (ch.build_tabs[i].is_active) { buildIdx = i; break; }
        }
        MarkNavigation();characterDetail.buildTab = buildIdx;
    }

    if (!hasBuilds) {
        if(!ch.equipment.empty()) {
            if(RenderActionButton("Save##live_save",ImVec2(buttonWidth,0)))
                OpenSaveLiveBuildDialog(ch,AlterEgo::BuildTemplate{},preferredEquipTab,kSaveEntireEquipmentSet);
            if(ImGui::IsItemHovered())ImGui::SetTooltip("Save retrieved equipment to Library.");
        } else ImGui::TextDisabled("No retrieved build or equipment available.");
        return;
    }

    if (RenderActionButton("Save##live_save", ImVec2(buttonWidth, 0))) {
        OpenSaveLiveBuildDialog(ch, ch.build_tabs[ActiveBuildIndex(ch)], preferredEquipTab);
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Save Current Build + Gear to Library...\n"
            "Save a complete Loadout, equipment set, individual component, or Fashion.");

    if (!stacked) ImGui::SameLine();
    if (RenderActionButton("Share##live_share", ImVec2(buttonWidth, 0))) {
        const int equipTab = preferredEquipTab > 0 ? preferredEquipTab :
            (characterDetail.equipmentTab > 0 ? characterDetail.equipmentTab : ActiveEquipmentTab(ch));
        shareSnapshot = MakeLiveShareSnapshot(ch, buildIdx, equipTab);
        shareSource=ch;
        shareBuildIdx = buildIdx;
        ImGui::OpenPopup("##live_share_menu");
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Share the selected character's retrieved build and equipment, not a saved build.");

    if (ImGui::BeginPopup("##live_share_menu")) {
        RenderLiveShareMenuItems(shareSnapshot,shareSource?&*shareSource:nullptr,shareBuildIdx);
        ImGui::EndPopup();
    }
}

// --- Build Library helpers ---

// Profession code to name mapping
const char* ProfessionFromCode(uint8_t code) {
    switch (code) {
        case 1: return "Guardian";
        case 2: return "Warrior";
        case 3: return "Engineer";
        case 4: return "Ranger";
        case 5: return "Thief";
        case 6: return "Elementalist";
        case 7: return "Mesmer";
        case 8: return "Necromancer";
        case 9: return "Revenant";
        default: return "Unknown";
    }
}


const char* GameModeLabel(AlterEgo::GameMode m);
// Shared across New, Import, Save and saved-build Edit. Always retain at least one mode.

static constexpr AlterEgo::GameMode kGameModes[]={
    AlterEgo::GameMode::PvE,AlterEgo::GameMode::WvW,AlterEgo::GameMode::PvP,
    AlterEgo::GameMode::Raid,AlterEgo::GameMode::Fractal,AlterEgo::GameMode::Other};
static void SameLineGameMode(const char* label){
    const float right=ImGui::GetWindowPos().x+ImGui::GetContentRegionMax().x;
    if(right-ImGui::GetItemRectMax().x>=CompactGameModeChipWidth(label)+ImGui::GetStyle().ItemSpacing.x)ImGui::SameLine();
}
template<class Modes> static float GameModeRowsHeight(float width,const Modes& modes){
    float used=0.f;int rows=1;
    const float gap=ImGui::GetStyle().ItemSpacing.x;
    for(const auto mode:modes){
        const float w=CompactGameModeChipWidth(GameModeLabel(mode));
        if(used>0.f&&used+gap+w>width){++rows;used=0.f;}
        used+=used>0.f?gap+w:w;
    }
    return rows*(CompactGameModeChipHeight()+ImGui::GetStyle().ItemSpacing.y);
}
static bool RenderGameModeSelector(const char* id, std::vector<AlterEgo::GameMode>& chosen, bool wrap=false) {
    const auto& modes=kGameModes;
    if (chosen.empty()) chosen.push_back(AlterEgo::GameMode::PvE);
    bool changed = false;
    ImGui::PushID(id);
    for (int i = 0; i < IM_ARRAYSIZE(modes); ++i) {
        const auto mode = modes[i];
        if(i){if(wrap)SameLineGameMode(GameModeLabel(mode));else ImGui::SameLine(0.0f,4.0f);}
        const bool active = std::find(chosen.begin(), chosen.end(), mode) != chosen.end();
        if (RenderChipButton(GameModeLabel(mode), active, ImVec4(0,0,0,0), true)) {
            if (active) {
                if (chosen.size() > 1)
                    chosen.erase(std::remove(chosen.begin(), chosen.end(), mode), chosen.end());
            } else chosen.push_back(mode);
            changed = true;
        }
    }
    ImGui::PopID();
    return changed;
}

static bool GameModeMatchesFilter(const AlterEgo::SavedBuild& build,const std::set<std::string>& filters) {
    return AlterEgo::LibraryFilter::Matches(filters,build.game_modes,build.game_mode,GameModeLabel);
}

const char* GameModeLabel(AlterEgo::GameMode m) {
    switch (m) {
        case AlterEgo::GameMode::PvE:     return "PvE";
        case AlterEgo::GameMode::WvW:     return "WvW";
        case AlterEgo::GameMode::PvP:     return "PvP";
        case AlterEgo::GameMode::Raid:    return "Raid";
        case AlterEgo::GameMode::Fractal: return "Fractal";
        default:                          return "Other";
    }
}

// =========================================================================
// AE2: Compact binary build format — fits in GW2 chat (~130-150 chars)
// =========================================================================
//
// Format (all multi-byte values are little-endian):
//   [0]     uint8   version = 2
//   [1]     uint8   flags: bits 0-2 = game_mode (0-5), bit 3 = has_gear,
//                          bit 4 = has_rune, bit 5 = has_relic
//   [2]     uint8   build_link_len (N)
//   [3..3+N-1]     raw build link bytes (base64 payload of [&...])
//   If has_gear:
//     uint16  gear_mask (bitmask of populated slots, see AE2_SLOT_*)
//     For each set bit in gear_mask (in bit order):
//       uint16  stat_id
//   If has_rune:
//     uint32  rune_id (GW2 item ID)
//   If has_relic:
//     uint32  relic_id (GW2 item ID)
//   For each weapon slot set in gear_mask (bits 6-9):
//     uint32  sigil_id (0 if none)
//     uint16  weapon_type_id (see WeaponTypeId enum)

static const int AE2_SLOT_Helm        = 0;
static const int AE2_SLOT_Shoulders   = 1;
static const int AE2_SLOT_Coat        = 2;
static const int AE2_SLOT_Gloves      = 3;
static const int AE2_SLOT_Leggings    = 4;
static const int AE2_SLOT_Boots       = 5;
static const int AE2_SLOT_WeaponA1    = 6;
static const int AE2_SLOT_WeaponA2    = 7;
static const int AE2_SLOT_WeaponB1    = 8;
static const int AE2_SLOT_WeaponB2    = 9;
static const int AE2_SLOT_Back        = 10;
static const int AE2_SLOT_Accessory1  = 11;
static const int AE2_SLOT_Accessory2  = 12;
static const int AE2_SLOT_Amulet      = 13;
static const int AE2_SLOT_Ring1       = 14;
static const int AE2_SLOT_Ring2       = 15;

static int AE2SlotIndex(const std::string& slot) {
    if (slot == "Helm")        return AE2_SLOT_Helm;
    if (slot == "Shoulders")   return AE2_SLOT_Shoulders;
    if (slot == "Coat")        return AE2_SLOT_Coat;
    if (slot == "Gloves")      return AE2_SLOT_Gloves;
    if (slot == "Leggings")    return AE2_SLOT_Leggings;
    if (slot == "Boots")       return AE2_SLOT_Boots;
    if (slot == "WeaponA1")    return AE2_SLOT_WeaponA1;
    if (slot == "WeaponA2")    return AE2_SLOT_WeaponA2;
    if (slot == "WeaponB1")    return AE2_SLOT_WeaponB1;
    if (slot == "WeaponB2")    return AE2_SLOT_WeaponB2;
    if (slot == "Backpack")    return AE2_SLOT_Back;
    if (slot == "Accessory1")  return AE2_SLOT_Accessory1;
    if (slot == "Accessory2")  return AE2_SLOT_Accessory2;
    if (slot == "Amulet")      return AE2_SLOT_Amulet;
    if (slot == "Ring1")       return AE2_SLOT_Ring1;
    if (slot == "Ring2")       return AE2_SLOT_Ring2;
    return -1;
}

static const char* AE2SlotName(int idx) {
    static const char* names[] = {
        "Helm", "Shoulders", "Coat", "Gloves", "Leggings", "Boots",
        "WeaponA1", "WeaponA2", "WeaponB1", "WeaponB2",
        "Backpack", "Accessory1", "Accessory2", "Amulet", "Ring1", "Ring2"
    };
    if (idx >= 0 && idx < 16) return names[idx];
    return "";
}

static uint16_t WeaponTypeToId(const std::string& wtype) {
    if (wtype == "Axe")        return 5;
    if (wtype == "Longbow")    return 35;
    if (wtype == "Dagger")     return 47;
    if (wtype == "Focus")      return 49;
    if (wtype == "Greatsword") return 50;
    if (wtype == "Hammer")     return 51;
    if (wtype == "Mace")       return 53;
    if (wtype == "Pistol")     return 54;
    if (wtype == "Rifle")      return 85;
    if (wtype == "Scepter")    return 86;
    if (wtype == "Shield")     return 87;
    if (wtype == "Staff")      return 89;
    if (wtype == "Sword")      return 90;
    if (wtype == "Torch")      return 102;
    if (wtype == "Warhorn")    return 103;
    if (wtype == "Shortbow")   return 107;
    if (wtype == "Spear")      return 265;
    return 0;
}

static const char* WeaponTypeFromId(uint16_t id) {
    switch (id) {
        case 5:   return "Axe";
        case 35:  return "Longbow";
        case 47:  return "Dagger";
        case 49:  return "Focus";
        case 50:  return "Greatsword";
        case 51:  return "Hammer";
        case 53:  return "Mace";
        case 54:  return "Pistol";
        case 85:  return "Rifle";
        case 86:  return "Scepter";
        case 87:  return "Shield";
        case 89:  return "Staff";
        case 90:  return "Sword";
        case 102: return "Torch";
        case 103: return "Warhorn";
        case 107: return "Shortbow";
        case 265: return "Spear";
        default:  return "";
    }
}

static void PushU16LE(std::vector<uint8_t>& buf, uint16_t v) {
    buf.push_back(v & 0xFF);
    buf.push_back((v >> 8) & 0xFF);
}

static void PushU32LE(std::vector<uint8_t>& buf, uint32_t v) {
    buf.push_back(v & 0xFF);
    buf.push_back((v >> 8) & 0xFF);
    buf.push_back((v >> 16) & 0xFF);
    buf.push_back((v >> 24) & 0xFF);
}

static uint16_t ReadU16LE(const uint8_t* p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t ReadU32LE(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8)
         | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static std::string ExportBuildToAE2(const AlterEgo::SavedBuild& build) {
    std::vector<uint8_t> buf;

    // Extract raw build link bytes from chat link
    std::string payload;
    if (!AlterEgo::ChatLink::ExtractPayload(build.chat_link, payload))
        return "";
    auto linkBytes = AlterEgo::ChatLink::Base64Decode(payload);
    if (linkBytes.empty()) return "";

    // Resolve relic ID from persistent name→ID cache
    uint32_t relicId = build.relic_id;
    if (relicId == 0 && !build.relic_name.empty())
        relicId = AlterEgo::GW2API::FindItemIdByName(build.relic_name);

    // Resolve rune/sigil IDs — try stored IDs first, then persistent name→ID cache
    uint32_t runeId = build.rune_id;
    if (runeId == 0 && !build.rune_name.empty())
        runeId = AlterEgo::GW2API::FindItemIdByName(build.rune_name);

    std::map<std::string, uint32_t> resolvedSigilIds;
    std::map<std::string, uint32_t> resolvedSigil2Ids;
    for (const auto& [slot, gs] : build.gear) {
        if (slot.find("Weapon") == 0) {
            uint32_t sid = gs.sigil_id;
            if (sid == 0 && !gs.sigil.empty())
                sid = AlterEgo::GW2API::FindItemIdByName(gs.sigil);
            resolvedSigilIds[slot] = sid;
            uint32_t sid2 = gs.sigil2_id;
            if (sid2 == 0 && !gs.sigil2.empty())
                sid2 = AlterEgo::GW2API::FindItemIdByName(gs.sigil2);
            resolvedSigil2Ids[slot] = sid2;
        }
    }

    // Determine flags
    bool hasGear = !build.gear.empty();
    bool hasRune = (runeId != 0);
    bool hasRelic = (relicId != 0);
    uint8_t gameMode = (uint8_t)build.game_mode;
    if (gameMode > 5) gameMode = 0;

    uint8_t flags = (gameMode & 0x07);
    if (hasGear)  flags |= (1 << 3);
    if (hasRune)  flags |= (1 << 4);
    if (hasRelic) flags |= (1 << 5);

    // Header
    buf.push_back(3); // version (3 = added sigil2 per weapon slot)
    buf.push_back(flags);
    buf.push_back((uint8_t)linkBytes.size());
    buf.insert(buf.end(), linkBytes.begin(), linkBytes.end());

    // Gear
    if (hasGear) {
        uint16_t gearMask = 0;
        // First pass: determine which slots are present
        for (const auto& [slot, gs] : build.gear) {
            int idx = AE2SlotIndex(slot);
            if (idx >= 0 && gs.stat_id != 0) gearMask |= (1 << idx);
        }
        PushU16LE(buf, gearMask);

        // Second pass: write stat IDs in bit order
        for (int i = 0; i < 16; i++) {
            if (!(gearMask & (1 << i))) continue;
            const char* slotName = AE2SlotName(i);
            auto it = build.gear.find(slotName);
            uint16_t statId = (it != build.gear.end()) ? (uint16_t)it->second.stat_id : 0;
            PushU16LE(buf, statId);
        }
    }

    // Rune
    if (hasRune) PushU32LE(buf, runeId);

    // Relic
    if (hasRelic) PushU32LE(buf, relicId);

    // Sigils + weapon types — for each weapon slot present in gear_mask
    if (hasGear) {
        for (int i = AE2_SLOT_WeaponA1; i <= AE2_SLOT_WeaponB2; i++) {
            const char* slotName = AE2SlotName(i);
            auto it = build.gear.find(slotName);
            if (it != build.gear.end() && it->second.stat_id != 0) {
                auto sigilIt = resolvedSigilIds.find(slotName);
                uint32_t sigilId = (sigilIt != resolvedSigilIds.end()) ? sigilIt->second : 0;
                PushU32LE(buf, sigilId);
                PushU16LE(buf, WeaponTypeToId(it->second.weapon_type));
                // Second sigil for two-handed weapons
                auto sigil2It = resolvedSigil2Ids.find(slotName);
                uint32_t sigil2Id = (sigil2It != resolvedSigil2Ids.end()) ? sigil2It->second : 0;
                PushU32LE(buf, sigil2Id);
            }
        }
    }

    std::string b64 = AlterEgo::ChatLink::Base64Encode(buf.data(), buf.size());
    return "AE2:" + b64;
}

bool ImportBuildFromAE2(const std::string& ae2code, AlterEgo::SavedBuild& out, std::string& error) {
    if (ae2code.size() < 5 || ae2code.size()>4096 || ae2code.substr(0, 4) != "AE2:") {
        error = "Not an AE2 code.";
        return false;
    }

    auto data = AlterEgo::ChatLink::Base64Decode(ae2code.substr(4));
    if (data.size() < 4) { error = "AE2 code too short."; return false; }

    size_t pos = 0;
    uint8_t version = data[pos++];
    if (version != 2 && version != 3) { error = "Unsupported AE2 version."; return false; }

    uint8_t flags = data[pos++];
    uint8_t gameMode = flags & 0x07;
    bool hasGear  = (flags >> 3) & 1;
    bool hasRune  = (flags >> 4) & 1;
    bool hasRelic = (flags >> 5) & 1;

    uint8_t linkLen = data[pos++];
    if (pos + linkLen > data.size()) { error = "AE2 build link truncated."; return false; }

    // Validate the complete AE2 envelope before any metadata lookup or fetch.
    if (gameMode>5 || (flags&0xC0) || linkLen<2) { error="Invalid AE2 flags or build length."; return false; }
    size_t expected=pos+linkLen;
    if(hasGear){
        if(expected+2>data.size()){error="AE2 gear data truncated.";return false;}
        const auto mask=ReadU16LE(&data[expected]);expected+=2;
        for(int i=0;i<16;++i)if(mask&(1u<<i)){
            expected+=2;
            if(i>=AE2_SLOT_WeaponA1&&i<=AE2_SLOT_WeaponB2)expected+=version>=3?10:6;
        }
    }
    if(hasRune)expected+=4;
    if(hasRelic)expected+=4;
    if(expected!=data.size()){error="AE2 payload length does not match its fields.";return false;}

    // Reconstruct chat link from raw bytes
    std::vector<uint8_t> linkBytes(data.begin() + pos, data.begin() + pos + linkLen);
    pos += linkLen;

    std::string b64 = AlterEgo::ChatLink::Base64Encode(linkBytes.data(), linkBytes.size());
    std::string chatLink = "[&" + b64 + "]";

    // Decode build
    AlterEgo::DecodedBuildLink decoded;
    if (!AlterEgo::ChatLink::DecodeBuild(chatLink, decoded)) {
        error = "Failed to decode build from AE2.";
        return false;
    }

    std::string profession = ProfessionFromCode(decoded.profession);
    if (profession == "Unknown") { error = "Unknown profession in AE2."; return false; }

    // Ensure palette data is available
    if (!AlterEgo::GW2API::HasPaletteData(profession)) {
        AlterEgo::GW2API::FetchProfessionPaletteAsync(profession,true);
        error = "Loading " + profession + " skill data... try again in a moment.";
        return false;
    }

    // Use DecodeBuildLink to populate the SavedBuild
    AlterEgo::GameMode mode = (AlterEgo::GameMode)gameMode;
    std::string buildName = profession; // placeholder, caller should set
    if (!DecodeBuildLink(chatLink, buildName, mode, out)) {
        error = "Failed to decode AE2 build data.";
        return false;
    }

    // Preserve the original AE2 code so we can re-resolve missing data later
    // if the GW2 API was unavailable or rate-limited during this import.
    out.ae2_code = ae2code;
    out.original_ae2_code=ae2code;

    // Parse gear
    if (hasGear) {
        if (pos + 2 > data.size()) { error = "AE2 gear data truncated."; return false; }
        uint16_t gearMask = ReadU16LE(&data[pos]); pos += 2;

        int slotCount = 0;
        for (int i = 0; i < 16; i++) {
            if (gearMask & (1 << i)) slotCount++;
        }
        if (pos + slotCount * 2 > data.size()) { error = "AE2 gear stats truncated."; return false; }

        for (int i = 0; i < 16; i++) {
            if (!(gearMask & (1 << i))) continue;
            uint16_t statId = ReadU16LE(&data[pos]); pos += 2;

            AlterEgo::BuildGearSlot gs;
            gs.slot = AE2SlotName(i);
            gs.stat_id = statId;

            // Resolve stat name from cache
            const auto statInfo = AlterEgo::GW2API::GetItemStatInfo(statId);
            if (statInfo) gs.stat_name = statInfo->name;

            out.gear[gs.slot] = gs;
        }

        // Read rune
        if (hasRune) {
            if (pos + 4 > data.size()) { error = "AE2 rune data truncated."; return false; }
            out.rune_id = ReadU32LE(&data[pos]); pos += 4;
            // Resolve rune name from item cache
            const auto runeInfo = AlterEgo::GW2API::GetItemInfo(out.rune_id);
            if (runeInfo) out.rune_name = runeInfo->name;
        }

        // Read relic
        if (hasRelic) {
            if (pos + 4 > data.size()) { error = "AE2 relic data truncated."; return false; }
            out.relic_id = ReadU32LE(&data[pos]); pos += 4;
            const auto relicInfo = AlterEgo::GW2API::GetItemInfo(out.relic_id);
            if (relicInfo) out.relic_name = relicInfo->name;
        }

        // Read sigils + weapon types for weapon slots
        for (int i = AE2_SLOT_WeaponA1; i <= AE2_SLOT_WeaponB2; i++) {
            if (!(gearMask & (1 << i))) continue;
            size_t needed = (version >= 3) ? 10 : 6; // v3: +4 for sigil2
            if (pos + needed > data.size()) break;
            uint32_t sigilId = ReadU32LE(&data[pos]); pos += 4;
            uint16_t weaponTypeId = ReadU16LE(&data[pos]); pos += 2;
            uint32_t sigil2Id = 0;
            if (version >= 3) { sigil2Id = ReadU32LE(&data[pos]); pos += 4; }
            const char* slotName = AE2SlotName(i);
            auto it = out.gear.find(slotName);
            if (it != out.gear.end()) {
                it->second.sigil_id = sigilId;
                it->second.sigil2_id = sigil2Id;
                const char* wt = WeaponTypeFromId(weaponTypeId);
                if (wt[0]) it->second.weapon_type = wt;
            }
        }

        // Fetch item details for rune/relic/sigils synchronously so names are available
        std::vector<uint32_t> fetchIds;
        if (out.rune_id != 0) fetchIds.push_back(out.rune_id);
        if (out.relic_id != 0) fetchIds.push_back(out.relic_id);
        for (const auto& [slot, gs] : out.gear) {
            if (gs.sigil_id != 0) fetchIds.push_back(gs.sigil_id);
            if (gs.sigil2_id != 0) fetchIds.push_back(gs.sigil2_id);
        }
        if (!fetchIds.empty()) AlterEgo::GW2API::FetchItemDetails(fetchIds);

        // Now resolve names from the cache (after sync fetch) and populate name→ID cache
        if (out.rune_id != 0 && out.rune_name.empty()) {
            const auto runeInfo = AlterEgo::GW2API::GetItemInfo(out.rune_id);
            if (runeInfo) out.rune_name = runeInfo->name;
        }
        if (out.rune_id != 0 && !out.rune_name.empty())
            AlterEgo::GW2API::CacheItemNameId(out.rune_name, out.rune_id);
        if (out.relic_id != 0 && out.relic_name.empty()) {
            const auto relicInfo = AlterEgo::GW2API::GetItemInfo(out.relic_id);
            if (relicInfo) out.relic_name = relicInfo->name;
        }
        if (out.relic_id != 0 && !out.relic_name.empty())
            AlterEgo::GW2API::CacheItemNameId(out.relic_name, out.relic_id);
        for (auto& [slot, gs] : out.gear) {
            if (gs.sigil_id != 0 && gs.sigil.empty()) {
                const auto sigilInfo = AlterEgo::GW2API::GetItemInfo(gs.sigil_id);
                if (sigilInfo) gs.sigil = sigilInfo->name;
            }
            if (gs.sigil_id != 0 && !gs.sigil.empty())
                AlterEgo::GW2API::CacheItemNameId(gs.sigil, gs.sigil_id);
            if (gs.sigil2_id != 0 && gs.sigil2.empty()) {
                const auto sigil2Info = AlterEgo::GW2API::GetItemInfo(gs.sigil2_id);
                if (sigil2Info) gs.sigil2 = sigil2Info->name;
            }
            if (gs.sigil2_id != 0 && !gs.sigil2.empty())
                AlterEgo::GW2API::CacheItemNameId(gs.sigil2, gs.sigil2_id);
        }
        // Set rune name on armor gear slots
        if (!out.rune_name.empty()) {
            const char* armorSlots[] = {"Helm","Shoulders","Coat","Gloves","Leggings","Boots"};
            for (const char* s : armorSlots) {
                auto ait = out.gear.find(s);
                if (ait != out.gear.end()) {
                    ait->second.rune = out.rune_name;
                    ait->second.rune_id = out.rune_id;
                }
            }
        }
    } else {
        // No gear — still parse rune/relic if flags set
        if (hasRune && pos + 4 <= data.size()) {
            out.rune_id = ReadU32LE(&data[pos]); pos += 4;
        }
        if (hasRelic && pos + 4 <= data.size()) {
            out.relic_id = ReadU32LE(&data[pos]); pos += 4;
        }
    }

    return true;
}

static AlterEgo::GameMode GameModeFromLabel(const std::string& label) {
    if (label == "PvE")     return AlterEgo::GameMode::PvE;
    if (label == "WvW")     return AlterEgo::GameMode::WvW;
    if (label == "PvP")     return AlterEgo::GameMode::PvP;
    if (label == "Raid")    return AlterEgo::GameMode::Raid;
    if (label == "Fractal") return AlterEgo::GameMode::Fractal;
    return AlterEgo::GameMode::Other;
}

// ---- Mobile relay import ----

static bool IsRelayCode(const std::string& s) {
    return AlterEgo::BuildRelay::AcceptsCode(s);
}

// Cache the last relay response so a retry (e.g. waiting for palette data) doesn't
// consume another single-use code.
static std::string g_RelayCache_Code;
static std::string g_RelayCache_Body;

static bool ImportBuildFromRelay(const std::string& code, AlterEgo::SavedBuild& out, std::string& error) {
    if constexpr (!AlterEgo::BuildRelay::Enabled) {
        error = "Not a recognized build or wardrobe format.";
        return false;
    }
    // Defense in depth: callers validate via IsRelayCode, but reject anything
    // unexpected here too before splicing it into the URL.
    if (!IsRelayCode(code)) {
        error = "Invalid code format.";
        return false;
    }

    std::string body;

    // Use cached response if this is a retry for the same code
    if (code == g_RelayCache_Code && !g_RelayCache_Body.empty()) {
        body = g_RelayCache_Body;
    } else {
        std::string url = "https://pie.rocks.cc/relay.php?code=" + code;
        std::string headers = "X-App-Secret: ae-relay-v1\r\n";
        auto resp = Skinventory::HttpClient::GetEx(url, headers);

        if (resp.status_code == 0) {
            error = "Network error — could not reach relay server.";
            return false;
        }
        if (resp.status_code == 400) { error = "Invalid code format."; return false; }
        if (resp.status_code == 403) { error = "Relay server rejected the request."; return false; }
        if (resp.status_code == 404) { error = "Code not found or expired."; return false; }
        if (resp.status_code != 200) {
            error = "Relay error (HTTP " + std::to_string(resp.status_code) + ")";
            return false;
        }

        body = resp.body;
        // Cache for potential retry
        g_RelayCache_Code = code;
        g_RelayCache_Body = body;
    }

    try {
        auto j = AlterEgo::Untrusted::Parse(body,AlterEgo::Untrusted::Library);

        std::string name = j.value("name", "Mobile Build");
        std::string profession = j.value("profession", "");
        std::string gameMode = j.value("gameMode", "PvE");
        std::string chatLink = j.value("chatLink", "");

        if (chatLink.empty()) {
            error = "Relay response missing chat link.";
            return false;
        }

        // Need palette data to resolve skills — kick off async fetch and ask user to retry
        if (!profession.empty() && !AlterEgo::GW2API::HasPaletteData(profession)) {
            AlterEgo::GW2API::FetchProfessionPaletteAsync(profession,true);
            error = "Loading " + profession + " skill data... click Import again in a moment.";
            return false;
        }

        AlterEgo::GameMode mode = GameModeFromLabel(gameMode);
        if (!DecodeBuildLink(chatLink, name, mode, out)) {
            error = "Failed to decode build from relay.";
            return false;
        }

        // Parse gear from gearJson (JSON string within the response)
        std::string gearJsonStr = j.value("gearJson", "");
        if (!gearJsonStr.empty()) {
            try {
                auto gj = nlohmann::json::parse(gearJsonStr);

                if (gj.contains("slots") && gj["slots"].is_object()) {
                    for (auto& [slot, slotData] : gj["slots"].items()) {
                        AlterEgo::BuildGearSlot gs;
                        gs.slot = slot;
                        gs.stat_id = slotData.value("statId", 0u);
                        gs.stat_name = slotData.value("statName", "");
                        gs.weapon_type = slotData.value("weaponType", "");
                        gs.sigil_id = slotData.value("sigilId", 0u);
                        gs.sigil2_id = slotData.value("sigil2Id", 0u);
                        gs.rune_id = slotData.value("runeId", 0u);
                        out.gear[slot] = gs;
                    }
                }

                // Top-level rune/relic
                out.rune_name = gj.value("rune", "");
                out.rune_id = gj.value("runeId", 0u);
                out.relic_name = gj.value("relic", "");
                out.relic_id = gj.value("relicId", 0u);

                // Fetch item details for rune/relic/sigils so names resolve
                std::vector<uint32_t> fetchIds;
                if (out.rune_id != 0) fetchIds.push_back(out.rune_id);
                if (out.relic_id != 0) fetchIds.push_back(out.relic_id);
                for (const auto& [slot, gs] : out.gear) {
                    if (gs.sigil_id != 0) fetchIds.push_back(gs.sigil_id);
                    if (gs.sigil2_id != 0) fetchIds.push_back(gs.sigil2_id);
                }
                if (!fetchIds.empty()) AlterEgo::GW2API::FetchItemDetails(fetchIds);

                // Resolve names and populate name→ID cache
                if (out.rune_id != 0 && out.rune_name.empty()) {
                    const auto info = AlterEgo::GW2API::GetItemInfo(out.rune_id);
                    if (info) out.rune_name = info->name;
                }
                if (out.rune_id != 0 && !out.rune_name.empty())
                    AlterEgo::GW2API::CacheItemNameId(out.rune_name, out.rune_id);
                if (out.relic_id != 0 && out.relic_name.empty()) {
                    const auto info = AlterEgo::GW2API::GetItemInfo(out.relic_id);
                    if (info) out.relic_name = info->name;
                }
                if (out.relic_id != 0 && !out.relic_name.empty())
                    AlterEgo::GW2API::CacheItemNameId(out.relic_name, out.relic_id);
                for (auto& [slot, gs] : out.gear) {
                    if (gs.sigil_id != 0 && gs.sigil.empty()) {
                        const auto info = AlterEgo::GW2API::GetItemInfo(gs.sigil_id);
                        if (info) gs.sigil = info->name;
                    }
                    if (gs.sigil_id != 0 && !gs.sigil.empty())
                        AlterEgo::GW2API::CacheItemNameId(gs.sigil, gs.sigil_id);
                    if (gs.sigil2_id != 0 && gs.sigil2.empty()) {
                        const auto info = AlterEgo::GW2API::GetItemInfo(gs.sigil2_id);
                        if (info) gs.sigil2 = info->name;
                    }
                    if (gs.sigil2_id != 0 && !gs.sigil2.empty())
                        AlterEgo::GW2API::CacheItemNameId(gs.sigil2, gs.sigil2_id);
                }

                // Set rune name on armor gear slots
                if (!out.rune_name.empty()) {
                    const char* armorSlots[] = {"Helm","Shoulders","Coat","Gloves","Leggings","Boots"};
                    for (const char* s : armorSlots) {
                        auto ait = out.gear.find(s);
                        if (ait != out.gear.end()) {
                            ait->second.rune = out.rune_name;
                            ait->second.rune_id = out.rune_id;
                        }
                    }
                }
            } catch (...) {
                // Gear parsing failed — build still usable without gear
            }
        }

        // Clear cache on successful import
        g_RelayCache_Code.clear();
        g_RelayCache_Body.clear();

        return true;
    } catch (const std::exception& e) {
        error = std::string("Failed to parse relay response: ") + e.what();
        return false;
    }
}

// Send a saved build to the relay server, returning the 4-char code or an error.
static void SendBuildToRelay(const AlterEgo::SavedBuild& build) {
    if constexpr (!AlterEgo::BuildRelay::Enabled) return;
    g_RelaySending = true;
    g_RelayResultCode.clear();
    g_RelayResultError.clear();

    AlterEgo::Background::Workers().Launch([build]() {
        // Build the buildJson string (matches mobile app schema)
        nlohmann::json bj;
        {
            nlohmann::json specs = nlohmann::json::array();
            for (int i = 0; i < 3; i++) {
                if (build.specializations[i].spec_id == 0) continue;
                nlohmann::json s;
                s["specId"] = build.specializations[i].spec_id;
                nlohmann::json traits = nlohmann::json::array();
                for (int t = 0; t < 3; t++)
                    traits.push_back(build.specializations[i].traits[t]);
                s["selectedTraitIds"] = traits;
                specs.push_back(s);
            }
            bj["specializations"] = specs;

            // Skills: reverse-resolve to palette IDs for mobile app compatibility
            auto toPalette = [&](uint32_t skill_id) -> int {
                if (skill_id == 0) return 0;
                uint16_t p = AlterEgo::GW2API::GetPaletteIdFromSkill(build.profession, skill_id);
                return (p != 0) ? (int)p : (int)skill_id;
            };
            bj["healSkillId"] = toPalette(build.terrestrial_skills.heal);
            nlohmann::json utils = nlohmann::json::array();
            for (int i = 0; i < 3; i++)
                utils.push_back(toPalette(build.terrestrial_skills.utilities[i]));
            bj["utilitySkillIds"] = utils;
            bj["eliteSkillId"] = toPalette(build.terrestrial_skills.elite);
        }

        // Build the gearJson string (matches mobile app schema)
        nlohmann::json gj;
        {
            nlohmann::json slots = nlohmann::json::object();
            for (const auto& [slot, gs] : build.gear) {
                nlohmann::json s;
                if (gs.stat_id != 0) s["statId"] = gs.stat_id;
                if (!gs.stat_name.empty()) s["statName"] = gs.stat_name;
                if (!gs.weapon_type.empty()) s["weaponType"] = gs.weapon_type;
                if (gs.sigil_id != 0) s["sigilId"] = gs.sigil_id;
                if (gs.sigil2_id != 0) s["sigil2Id"] = gs.sigil2_id;
                if (gs.rune_id != 0) s["runeId"] = gs.rune_id;
                if (!s.empty()) slots[slot] = s;
            }
            gj["slots"] = slots;
            if (!build.rune_name.empty()) gj["rune"] = build.rune_name;
            if (build.rune_id != 0) gj["runeId"] = build.rune_id;
            if (!build.relic_name.empty()) gj["relic"] = build.relic_name;
            if (build.relic_id != 0) gj["relicId"] = build.relic_id;
        }

        // Assemble relay payload
        nlohmann::json payload;
        payload["name"] = build.name;
        payload["profession"] = build.profession;
        payload["gameMode"] = GameModeLabel(build.game_mode);
        payload["chatLink"] = build.chat_link;
        payload["buildJson"] = bj.dump();
        payload["gearJson"] = gj.dump();

        std::string url = "https://pie.rocks.cc/relay.php";
        std::string headers = "X-App-Secret: ae-relay-v1\r\n";
        auto resp = Skinventory::HttpClient::PostJson(url, payload.dump(), headers);

        if (resp.status_code == 200) {
            try {
                auto r = AlterEgo::Untrusted::Parse(resp.body,AlterEgo::Untrusted::Clipboard);
                std::string code = r.value("code", "");
                if (!code.empty()) {
                    g_RelayResultCode = code;
                } else {
                    g_RelayResultError = "Server returned no code.";
                }
            } catch (...) {
                g_RelayResultError = "Failed to parse server response.";
            }
        } else if (resp.status_code == 0) {
            g_RelayResultError = "Network error — could not reach relay server.";
        } else if (resp.status_code == 429) {
            g_RelayResultError = "Rate limited — try again in a minute.";
        } else if (resp.status_code == 413) {
            g_RelayResultError = "Build data too large to send.";
        } else {
            g_RelayResultError = "Relay error (HTTP " + std::to_string(resp.status_code) + ")";
        }
        g_RelaySending = false;
    }, [] { g_RelayResultError = "Relay request interrupted."; g_RelaySending = false; });
}

// Both saved-library builds and retrieved character snapshots share the same
// export actions. The caller owns the popup and supplies the exact build data.
static void RenderBuildShareMenuItems(const AlterEgo::SavedBuild& sourceBuild,
    const AlterEgo::Character* liveCharacter) {
                std::optional<AlterEgo::SavedBuild> recovered;
                if(!liveCharacter&&sourceBuild.chat_link.empty()){
                    std::string failure;
                    const auto link=ResolveSavedBuildLink(sourceBuild,&failure);
                    if(link.empty())RenderBuildLinkFailure(failure);
                    else{recovered=sourceBuild;recovered->chat_link=link;}
                }
                const auto& build=recovered?*recovered:sourceBuild;
                if(build.profession=="Revenant"&&(AlterEgo::SkillEdit::HasManualSecondStance(build.rev_stance_source)||
                    build.rev_stance_source.contains("rev_stance_archive"))){
                    ImGui::TextDisabled("GW2 / AE2 codes omit second stance heal/elite and archived contexts.");
                    ImGui::TextDisabled("Use native Loadout export to preserve the full configuration.");
                }
                if(!liveCharacter&&!build.original_chat_link.empty()&&build.original_chat_link!=build.chat_link){
                    AlterEgo::DecodedBuildLink original{};
                    if(AlterEgo::ChatLink::DecodeBuild(build.original_chat_link,original)&&
                       build.profession==AlterEgo::ChatLink::ProfessionName(original.profession)){
                        ImGui::TextDisabled("Original imported packet may differ from this Loadout.");
                        CopyNativeLinkMenuItem(build.original_chat_link,"Copy Original Imported Build Link");
                        ImGui::Separator();
                    }
                }
                RenderBuildLinkCopy(build.chat_link,{},"Copy build-only chat link");
                if (AlterEgo::UI::MenuAction("Copy entire build + equipment code",AlterEgo::UI::MenuIcon::Copy,!build.chat_link.empty())) {
                    std::string ae2 = ExportBuildToAE2(build);
                    if (!ae2.empty()) {
                        CopyToClipboard(ae2);
                        char info[196];
                        snprintf(info, sizeof(info), "Build code copied to clipboard (%d chars). Paste in GW2 chat to share!", (int)ae2.size());
                        if (APIDefs) APIDefs->GUI_SendAlert(info);
                    } else {
                        if (APIDefs) APIDefs->GUI_SendAlert("Failed to generate build code. Build may be missing a chat link.");
                    }
                }
                if (liveCharacter) {
                    if (AlterEgo::UI::MenuAction("Copy active fashion chat link",AlterEgo::UI::MenuIcon::Link)) {
                        // "Active Fashion" is always the active in-game tab,
                        // independent of the equipment tab being viewed.
                        const int tab = liveCharacter->active_equipment_tab > 0
                            ? liveCharacter->active_equipment_tab : 1;
                        const std::string link = BuildWardrobeLink(*liveCharacter, tab);
                        if (!link.empty()) {
                            CopyToClipboard(link);
                            if (APIDefs) APIDefs->GUI_SendAlert("Active fashion chat link copied.");
                        } else if (APIDefs) APIDefs->GUI_SendAlert("Fashion link unavailable; refresh character data.");
                    }
                }
                if constexpr (AlterEgo::BuildRelay::Enabled) {
                    if (!g_RelaySending && AlterEgo::UI::MenuAction("Share complete build via one-time code",AlterEgo::UI::MenuIcon::Share,!build.chat_link.empty())) {
                        if (build.chat_link.empty()) {
                            if (APIDefs) APIDefs->GUI_SendAlert("Cannot send: build has no chat link.");
                        } else {
                            SendBuildToRelay(build);
                        }
                    }
                    if (g_RelaySending) {
                        ImGui::TextColored(ImVec4(0.6f, 0.6f, 0.6f, 1.0f), "Sending...");
                    }
                }
 }

// Returns true if input is a shared build (AE2, chat link, or relay code)
// On success, populates 'out' with the imported build
static bool ImportSharedBuild(const std::string& input, AlterEgo::SavedBuild& out, std::string& error) {
    // AE2 compact binary format
    if (input.size() > 4 && input.substr(0, 4) == "AE2:") {
        return ImportBuildFromAE2(input, out, error);
    }
    // 4-character alphanumeric code — mobile relay import
    if (AlterEgo::BuildRelay::HasCodeShape(input)) {
        if (IsRelayCode(input)) return ImportBuildFromRelay(input, out, error);
        error = "Not a recognized build or wardrobe format.";
        return false;
    }
    // Chat link
    if (input.size() > 4 && input[0] == '[' && input[1] == '&') {
        std::string name = "Imported Build";
        AlterEgo::GameMode mode = AlterEgo::GameMode::PvE;
        // Detect profession for palette data
        AlterEgo::DecodedBuildLink peek;
        if (AlterEgo::ChatLink::DecodeBuild(input, peek)) {
            std::string prof = ProfessionFromCode(peek.profession);
            if (!prof.empty() && prof != "Unknown" && !AlterEgo::GW2API::HasPaletteData(prof)) {
                AlterEgo::GW2API::FetchProfessionPaletteAsync(prof,true);
                error = "Loading " + prof + " skill data... try again in a moment.";
                return false;
            }
        }
        if (!DecodeBuildLink(input, name, mode, out)) {
            error = "Failed to decode build chat link.";
            return false;
        }
        return true;
    }
    return false; // Not a recognized format
}

// Explicit external imports share the same admission and commit-result check.
// Capture and ordinary Library creation continue to use AddSavedBuild directly.
int SaveImportedBuild(AlterEgo::SavedBuild build, std::string& error) {
    error.clear();
    if(!AlterEgo::Composable::ValidateImportedProfession(build.profession,error))return -1;
    const int idx=AlterEgo::GW2API::AddSavedBuild(std::move(build));
    if(idx<0)error="Could not save imported build.";
    return idx;
}

// Decode a build chat link and create a SavedBuild
bool DecodeBuildLink(const std::string& link, const std::string& name, AlterEgo::GameMode mode, AlterEgo::SavedBuild& out) {
    AlterEgo::DecodedBuildLink decoded;
    if (!AlterEgo::ChatLink::DecodeBuild(link, decoded)) return false;

    std::string profession = ProfessionFromCode(decoded.profession);
    if (profession == "Unknown") return false;

    out.name = name;
    out.chat_link = link;
    out.original_chat_link=link;
    out.profession = profession;
    out.game_mode = mode;

    // Copy specializations — trait choices stored as indices (1=top, 2=mid, 3=bot)
    // Need to resolve to actual trait IDs using spec info
    for (int i = 0; i < 3; i++) {
        out.specializations[i].spec_id = decoded.specs[i].spec_id;
        // Store trait choices temporarily as indices; resolve to trait IDs below
        out.specializations[i].traits[0] = 0;
        out.specializations[i].traits[1] = 0;
        out.specializations[i].traits[2] = 0;
    }

    // Resolve trait choices to trait IDs using spec cache
    for (int i = 0; i < 3; i++) {
        if (decoded.specs[i].spec_id == 0) continue;
        const auto specInfo = AlterEgo::GW2API::GetSpecInfo(decoded.specs[i].spec_id);
        if (specInfo && specInfo->major_traits.size() >= 9) {
            for (int tier = 0; tier < 3; tier++) {
                uint8_t choice = decoded.specs[i].traits[tier]; // 1=top, 2=mid, 3=bot
                if (choice >= 1 && choice <= 3) {
                    int majorIdx = tier * 3 + (choice - 1);
                    out.specializations[i].traits[tier] = (int)specInfo->major_traits[majorIdx];
                }
            }
        } else {
            // Spec info not loaded yet — store choice indices negated as placeholder
            for (int tier = 0; tier < 3; tier++) {
                out.specializations[i].traits[tier] = -(int)decoded.specs[i].traits[tier];
            }
        }
    }

    // Preserve the exact original Revenant palette per physical slot.
    // The catalog may not yet resolve a contextual alias; never substitute
    // a skill from an unrelated legend just because its palette matches.
    out.rev_active_palettes=AlterEgo::RecordRevenantActivePalettes(decoded,
        AlterEgo::GW2API::ResolveContextualRevenantPalette);
    auto resolveSkill = [&](uint16_t palette,int env,int slot) -> uint32_t {
        if(!palette)return 0;
        if(profession=="Revenant")
            return out.rev_active_palettes?(*out.rev_active_palettes)[env*5+slot][1]:0;
        return AlterEgo::GW2API::GetSkillIdFromPalette(profession,palette);
    };
    auto bar=[&](AlterEgo::SkillBar& target,const uint16_t (&palettes)[5],int env){
        target.heal=resolveSkill(palettes[0],env,0);
        for(int i=0;i<3;++i)target.utilities[i]=resolveSkill(palettes[i+1],env,i+1);
        target.elite=resolveSkill(palettes[4],env,4);
    };
    bar(out.terrestrial_skills,decoded.terrestrial_skills,0);
    bar(out.aquatic_skills,decoded.aquatic_skills,1);

    // Pets (Ranger)
    out.pets.terrestrial[0] = decoded.pets[0];
    out.pets.terrestrial[1] = decoded.pets[1];
    out.pets.aquatic[0] = decoded.pets[2];
    out.pets.aquatic[1] = decoded.pets[3];

    // Legends (Revenant)
    for (int i = 0; i < 4; i++)
        out.legend_codes[i] = decoded.legends[i];
    out.pets_recorded=decoded.profession==AlterEgo::PROF_RANGER&&decoded.companion_choices_known;
    out.legends_recorded=decoded.profession==AlterEgo::PROF_REVENANT&&decoded.companion_choices_known;
    out.inactive_rev_skills=AlterEgo::RecordedInactiveLegendPalettes(decoded);
    out.rev_inactive_context=AlterEgo::RecordedInactiveLegendContext(decoded);

    // Weapons
    out.weapons.clear();
    for (auto w : decoded.weapons)
        out.weapons.push_back((uint32_t)w);

    return true;
}

// Open the gear customize dialog for a specific slot
bool GearSlotBlocked(const AlterEgo::SavedBuild& b,const std::string& slot);
static void OpenGearDialog(const std::string& buildId, const std::string& slot,
                           const AlterEgo::BuildGearSlot& current) {
    if(!AlterEgo::LibraryRuntime::Draft().mode||AlterEgo::LibraryRuntime::Draft().draft.id!=buildId||GearSlotBlocked(AlterEgo::LibraryRuntime::Draft().draft,slot))return;
    auto& owner=AlterEgo::LibraryRuntime::Draft();
    if(owner.gearDialogOpen&&owner.gearDialogSlot==slot){owner.gearDialogFocus.Request();return;}
    if(EditorNavigationSaving()||owner.draftRevision!=AlterEgo::GW2API::GetBuildLibraryRevision()){
        if(APIDefs)APIDefs->GUI_SendAlert("Finish the pending save or reopen the changed Loadout first.");return;
    }
    if(owner.gearDialogOpen){
        if(owner.gearSwitchSlot.empty()&&!ImGui::GetTopMostPopupModal()){
            owner.gearSwitchSlot=slot;owner.gearSwitchRequested=true;owner.gearDialogFocus.Request();
        }
        return;
    }
    owner.gearSwitchSlot.clear();owner.gearSwitchRequested=false;
    owner.gearDialogFocus.Request();
    owner.gearDialogDraft=owner.draft;
    owner.gearDialogBaseline=AlterEgo::GW2API::EditorBuildSnapshot(owner.gearDialogDraft);
    owner.gearDialogInsertedSlot=!owner.gearDialogDraft.gear.count(slot);
    owner.gearDialogDirty=false;
    AlterEgo::LibraryRuntime::Draft().gearDialogOpen = true;
    AlterEgo::LibraryRuntime::Draft().gearDialogSlot = slot;
    AlterEgo::LibraryRuntime::Draft().gearExactItemCandidate=current.item_id;
    AlterEgo::LibraryRuntime::Draft().gearDialogBuildId = buildId;
    AlterEgo::LibraryRuntime::Draft().gearSelectedStatId = current.stat_id;
    bool isWeaponSlot = (slot.find("Weapon") == 0);
    AlterEgo::LibraryRuntime::Draft().gearSelectorTab = isWeaponSlot ? 2 : 0;
    AlterEgo::LibraryRuntime::Draft().gearEditingSigil2 = false;
    AlterEgo::LibraryRuntime::Draft().gearEditingInfusionIndex = 0;
    AlterEgo::LibraryRuntime::Draft().gearExactInfusionId = current.infusion_ids.empty()
        ? 0 : current.infusion_ids.front();
    memset(AlterEgo::LibraryRuntime::Draft().gearStatSearch, 0, sizeof(AlterEgo::LibraryRuntime::Draft().gearStatSearch));
}


// Render the Customize popup dialog
// Profession names in GW2 build-link order (1..9). Shared by the build editor.
static const char* kBuildProfessions[9] = {
    "Guardian", "Warrior", "Engineer", "Ranger", "Thief",
    "Elementalist", "Mesmer", "Necromancer", "Revenant"
};


// New Loadout owns a compact protected form until profession selection
// creates the provisional Loadout and hands ownership to the inline editor.
static bool NewBuildFormDirty(){
    return g_NewBuildDialogOpen&&(g_NewBuildModes.size()!=1||g_NewBuildModes.front()!=AlterEgo::GameMode::PvE);
}
void OpenNewBuildDialog(){
    if(g_NewBuildDialogOpen){g_NewBuildDialogFocus.Request();return;}
    if(LibraryDraftOpen()){RequestLibraryEditorSwitch([]{return true;},[]{OpenNewBuildDialog();});return;}
    g_NewBuildModes={AlterEgo::GameMode::PvE};g_NewBuildError.clear();
    g_NewBuildDialogOpen=true;g_NewBuildDialogFocus.Request();
}
static void RenderNewBuildDialog() {
    if(!g_NewBuildDialogOpen)return;
    AlterEgo::UI::ContentSizedWindow(std::max(500.f,ImGui::GetFontSize()*38.f));
    g_NewBuildDialogFocus.ApplyBeforeBegin();
    bool windowOpen=true;
    if(AlterEgo::UI::BeginEditorWindow("New Loadout###newbuild",&windowOpen,ImGuiWindowFlags_AlwaysAutoResize)){
        ImGui::TextUnformatted("Game modes");
        RenderGameModeSelector("new-build-modes",g_NewBuildModes,true);

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextUnformatted("Choose a profession");
        // Select a column count using measured labels and icon padding.
        float cellWidth=0.f;
        for(const auto* profession:kBuildProfessions)
            cellWidth=std::max(cellWidth,ImGui::CalcTextSize(profession).x+46.f+2.f*ImGui::GetStyle().FramePadding.x);
        const int columns=std::max(1,std::min(3,static_cast<int>(ImGui::GetContentRegionAvail().x/std::max(1.f,cellWidth))));
        if (ImGui::BeginTable("##newBuildProfessions",columns,ImGuiTableFlags_SizingStretchSame)) {
            for (int i = 0; i < 9; ++i) {
                ImGui::TableNextColumn();
                ImGui::PushID(i);
                const char* profession = kBuildProfessions[i];
                const float width = ImGui::GetContentRegionAvail().x;
                const bool clicked = RenderActionButton("##newProfession",
                    ImVec2(width, ImMax(32.0f, ImGui::GetFrameHeight())));
                DrawProfessionCharacterEntry(ImGui::GetWindowDrawList(),
                    ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                    profession, profession);
                if (clicked) {
                    AlterEgo::SavedBuild blank = AlterEgo::GW2API::CreateBlankBuild(
                        profession, g_NewBuildModes.front());
                    blank.game_modes = g_NewBuildModes;
                    int idx = AlterEgo::GW2API::AddSavedBuild(std::move(blank));
                    if (idx >= 0) {
                        const auto& builds = AlterEgo::GW2API::GetSavedBuilds();
                        SelectLoadoutAt(idx);
                        NavigateToLibraryCollection(0);
                        AlterEgo::LibraryRuntime::Draft().buildId = builds[idx].id;
                        EnterBuildEditMode(builds[idx]);
                        AlterEgo::LibraryRuntime::Draft().isNewBuild = true;
                        AlterEgo::GW2API::FetchProfessionInfoAsync(profession);
                        AlterEgo::GW2API::FetchProfessionPaletteAsync(profession);
                        g_NewBuildDialogOpen=false;
                    }else g_NewBuildError="Could not create Loadout. Try again.";
                }
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        if(g_NewBuildDialogOpen){
            if(!g_NewBuildError.empty())ImGui::TextWrapped("%s",g_NewBuildError.c_str());
            ImGui::Separator();
            const bool cancel=RenderActionButton("Cancel##newBuild");
            if(AlterEgo::UI::DiscardRequested("Discard changes?##new_loadout",
                cancel||!windowOpen||AlterEgo::UI::EditorEscape(),NewBuildFormDirty()))
                g_NewBuildDialogOpen=false;
        }
    }
    ImGui::End();
}

static void RenderLoadoutConfigureStance(AlterEgo::SavedBuild& draft,size_t env,size_t position,bool editable){
    using namespace AlterEgo;
    auto raw=RevenantTypedContext(draft,draft.CompanionSlots(true));
    raw["legend_codes"]=draft.CompanionPayload(true);
    if(!RenderConfigureStanceBar(raw,env,position,{QualifiedStanceOwnerThird(
        {draft.specializations[0].spec_id,draft.specializations[1].spec_id,draft.specializations[2].spec_id},draft.CompanionSlots(true))},editable))return;
    const auto* key=SkillEdit::StanceBarKey(env,position);
    if(position==0){
        const auto slots=SkillEdit::JsonDisplayBar(raw.at(key));
        auto& bar=env?draft.aquatic_skills:draft.terrestrial_skills;
        bar.heal=slots[0].id;bar.elite=slots[4].id;
        for(size_t i=0;i<3;++i)bar.utilities[i]=slots[i+1].id;
    }
    if(!draft.rev_stance_source.is_object())draft.rev_stance_source=nlohmann::json::object();
    draft.rev_stance_source[key]=raw.at(key);
    if(position==1&&!raw.contains(SkillEdit::StanceBarKey(env,0)))draft.rev_stance_source.erase(SkillEdit::StanceBarKey(env,0));
    if(raw.contains("rev_unresolved"))draft.rev_stance_source["rev_unresolved"]=raw.at("rev_unresolved");
    else draft.rev_stance_source.erase("rev_unresolved");
    MarkEditDirty();
}
static void RenderLoadoutStanceUtilityActions(AlterEgo::SavedBuild& draft,size_t env,bool inactive,bool editable){
    using namespace AlterEgo;
    if(inactive&&!draft.rev_stance_source.contains(SkillEdit::StanceBarKey(env,1))&&(!draft.inactive_rev_skills||!HasInactivePaletteGroup(*draft.inactive_rev_skills,env)))return;
    auto raw=RevenantTypedContext(draft,draft.CompanionSlots(true));
    raw["legend_codes"]=draft.CompanionPayload(true);
    if(!RenderRecordedStanceUtilityActions(raw,env,inactive,{QualifiedStanceOwnerThird(
        {draft.specializations[0].spec_id,draft.specializations[1].spec_id,draft.specializations[2].spec_id},draft.CompanionSlots(true))},editable))return;
    if(inactive){
        const auto key=SkillEdit::StanceBarKey(env,1);
        if(raw.contains(key))draft.rev_stance_source[key]=raw.at(key);
        else draft.inactive_rev_skills=SkillEdit::ReadInactivePalettes(raw);
    }
    else{
        const auto slots=SkillEdit::JsonDisplayBar(raw.at(env?"aquatic_skills":"skills"));
        auto& bar=env?draft.aquatic_skills:draft.terrestrial_skills;
        for(size_t i=0;i<3;++i)bar.utilities[i]=slots[i+1].id;
        draft.rev_active_palettes=SkillEdit::ReadPaletteEvidence(raw);
    }
    MarkEditDirty();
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
    const auto it = weapons->find(c.data.weapon_type);
    return it != weapons->end() && AlterEgo::EquipmentChoice::WeaponTypeEligible(
        slot,it->first,it->second.mainhand,it->second.offhand,it->second.two_handed);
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
        OpenGearDialog(b.id,slot,c.data);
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


static void RenderGearCustomizeDialog() {
    if (!AlterEgo::LibraryRuntime::Draft().gearDialogOpen) return;
    if (!AlterEgo::LibraryRuntime::Draft().mode || AlterEgo::LibraryRuntime::Draft().gearDialogBuildId != AlterEgo::LibraryRuntime::Draft().draft.id) {
        AlterEgo::LibraryRuntime::Draft().gearDialogOpen = false;
        return;
    }

    namespace UI=AlterEgo::UI;
    const float font=ImGui::GetFontSize(),line=ImGui::GetTextLineHeightWithSpacing();
    const float width=std::max(460.f,2.f*(ICON_SIZE+font*12.f));
    const float height=6.f*std::max(ICON_SIZE,2.f*line)+4.f*line;
    UI::InitialEditorSize(UI::MeasuredEditorSize(width,height,"Apply"),ImVec2(font*16.f,line*7.f),24.f,ImGuiCond_FirstUseEver);
    AlterEgo::LibraryRuntime::Draft().gearDialogFocus.ApplyBeforeBegin();
    bool windowOpen=true;
    if (!AlterEgo::UI::BeginEditorWindow("Customize##GearDialog", &windowOpen)) {
        ImGui::End();
        return;
    }

    // The child owns a separate equipment draft; Cancel or the window close
    // button cannot modify the parent Loadout draft.
    AlterEgo::SavedBuild* editBuild=&AlterEgo::LibraryRuntime::Draft().gearDialogDraft;
    auto commitGear = [&]() { MarkGearEditDirty(*editBuild); };

    auto& gs = editBuild->gear[AlterEgo::LibraryRuntime::Draft().gearDialogSlot];
    gs.slot = AlterEgo::LibraryRuntime::Draft().gearDialogSlot;
    bool isArmor = IsArmorSlot(AlterEgo::LibraryRuntime::Draft().gearDialogSlot);
    bool isWeapon = IsWeaponSlot(AlterEgo::LibraryRuntime::Draft().gearDialogSlot);
    bool isRelic = (AlterEgo::LibraryRuntime::Draft().gearDialogSlot == "Relic");

    AlterEgo::UI::WrappedColoredText(ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),"Save applies to the Loadout draft; save the Loadout to persist.");
    AlterEgo::UI::BeginChild("##gear_customize_body",ImVec2(0,-AlterEgo::UI::ActionFooterReserve("Apply")),false);
    // Two-column layout: left = current item, right = selector
    float columnsHeight=0.f;
    if (BeginGearCustomizeColumns(columnsHeight)) {
        // === LEFT: Current slot info ===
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
            if(RenderGearIdentityCard("##weaponTypeArea",GearWeaponLabel(gs.weapon_type),GetLegendaryWeaponId(gs.weapon_type),AlterEgo::LibraryRuntime::Draft().gearSelectorTab==2,true,true)){
                AlterEgo::LibraryRuntime::Draft().gearSelectorTab=2;memset(AlterEgo::LibraryRuntime::Draft().gearStatSearch,0,sizeof(AlterEgo::LibraryRuntime::Draft().gearStatSearch));
            }
            RenderGearWeaponContext(editBuild->profession,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,gs.weapon_type,changeWeapon);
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
                    editBuild->relic_id,AlterEgo::LibraryRuntime::Draft().gearSelectorTab==0,true,true)){
                AlterEgo::LibraryRuntime::Draft().gearSelectorTab=0;memset(AlterEgo::LibraryRuntime::Draft().gearStatSearch,0,sizeof(AlterEgo::LibraryRuntime::Draft().gearStatSearch));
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
        } else {
            if(RenderGearIdentityCard("##statArea",GearStatFieldLabel(gs.stat_id,gs.stat_name),0,AlterEgo::LibraryRuntime::Draft().gearSelectorTab==0)){
                AlterEgo::LibraryRuntime::Draft().gearSelectorTab=0;memset(AlterEgo::LibraryRuntime::Draft().gearStatSearch,0,sizeof(AlterEgo::LibraryRuntime::Draft().gearStatSearch));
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
                    [&]{ApplyGearClipboard(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,Clipboard());AlterEgo::LibraryRuntime::Draft().gearSelectedStatId=gs.stat_id;},
                    [&]{if(AlterEgo::UI::MenuAction("Copy to All Compatible Slots",AlterEgo::UI::MenuIcon::Copy,recorded&&editable))
                        CopyGearToGroup(*editBuild,snapshot,isArmor?"Armor":isWeapon?"Weapons":"Trinkets");},
                    [&]{ClearGearSlot(*editBuild,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,GearCopyField::Stats);AlterEgo::LibraryRuntime::Draft().gearSelectedStatId=0;});
                ImGui::EndPopup();
            }

            RenderSelectedItemStatDetails(gs.item_id,gs.stat_id,false);
        }

        // Rune/Sigil area (clickable to switch to rune/sigil tab)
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

                bool isActiveCard = (AlterEgo::LibraryRuntime::Draft().gearSelectorTab == 1) &&
                    (isArmor || (!AlterEgo::LibraryRuntime::Draft().gearEditingSigil2 && sigilIdx == 0) || (AlterEgo::LibraryRuntime::Draft().gearEditingSigil2 && sigilIdx == 1));

                const uint32_t upgradeId=isArmor?gs.rune_id:sigilIdx==1?gs.sigil2_id:gs.sigil_id;
                ImGui::PushID(sigilIdx);
                if(RenderGearIdentityCard("##upgradeArea",GearCatalogFieldLabel(upgradeLabel,upgradeId,*upgradeName),upgradeId,isActiveCard,true,true)){
                    AlterEgo::LibraryRuntime::Draft().gearSelectorTab = 1;
                    AlterEgo::LibraryRuntime::Draft().gearEditingSigil2 = (sigilIdx == 1);
                    memset(AlterEgo::LibraryRuntime::Draft().gearStatSearch, 0, sizeof(AlterEgo::LibraryRuntime::Draft().gearStatSearch));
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
                if(RenderInfusionPositionSelect(label,AlterEgo::LibraryRuntime::Draft().gearSelectorTab==3&&AlterEgo::LibraryRuntime::Draft().gearEditingInfusionIndex==static_cast<int>(i),req)){
                    AlterEgo::LibraryRuntime::Draft().gearSelectorTab = 3;
                    AlterEgo::LibraryRuntime::Draft().gearEditingInfusionIndex = static_cast<int>(i);
                    AlterEgo::LibraryRuntime::Draft().gearExactInfusionId = id;
                    memset(AlterEgo::LibraryRuntime::Draft().gearStatSearch, 0, sizeof(AlterEgo::LibraryRuntime::Draft().gearStatSearch));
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
                if (clickedRemove || removeInfusion) {
                    if(AlterEgo::GearEdit::RemoveInfusion(gs,i)){
                        AlterEgo::LibraryRuntime::Draft().gearEditingInfusionIndex=AlterEgo::GearEdit::InfusionSelectionAfterRemoval(
                            AlterEgo::LibraryRuntime::Draft().gearEditingInfusionIndex,i,AlterEgo::GearEdit::InfusionPositionCount(gs));
                        AlterEgo::LibraryRuntime::Draft().gearExactInfusionId=AlterEgo::LibraryRuntime::Draft().gearEditingInfusionIndex>=0
                            ?AlterEgo::GearEdit::InfusionPositionAt(gs,AlterEgo::LibraryRuntime::Draft().gearEditingInfusionIndex).exactId:0;
                        if(AlterEgo::LibraryRuntime::Draft().gearEditingInfusionIndex<0&&AlterEgo::LibraryRuntime::Draft().gearSelectorTab==3)AlterEgo::LibraryRuntime::Draft().gearSelectorTab=0;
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
                AlterEgo::LibraryRuntime::Draft().gearEditingInfusionIndex=static_cast<int>(AlterEgo::GearEdit::InfusionPositionCount(gs)-1);
                AlterEgo::LibraryRuntime::Draft().gearExactInfusionId = 0;
                AlterEgo::LibraryRuntime::Draft().gearSelectorTab = 3;
                memset(AlterEgo::LibraryRuntime::Draft().gearStatSearch, 0, sizeof(AlterEgo::LibraryRuntime::Draft().gearStatSearch));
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

        // === RIGHT: Selector panel ===
        NextGearCustomizeColumn(columnsHeight);

        // Search bar (shared between tabs)
        RenderGearPickerSearch(AlterEgo::LibraryRuntime::Draft().gearStatSearch);

        if (AlterEgo::LibraryRuntime::Draft().gearSelectorTab == 0 && isRelic) {
            RenderGearPickerList("##relicList",[&]{
            if(ImGui::Selectable("(none)")){editBuild->relic_id=0;editBuild->relic_name.clear();gs.item_id=0;commitGear();}
            RenderGearCatalogChoices("Relic",AlterEgo::LibraryRuntime::Draft().gearStatSearch,editBuild->relic_id,editBuild->relic_name,true,
                [&](uint32_t id,const std::string& name){editBuild->relic_id=id;editBuild->relic_name=name;commitGear();});
            });
        } else if (AlterEgo::LibraryRuntime::Draft().gearSelectorTab == 0) {
            RenderGearPickerList("##statList",[&]{
            if(ImGui::Selectable("(none)")){gs.stat_id=0;gs.stat_name.clear();AlterEgo::LibraryRuntime::Draft().gearSelectedStatId=0;commitGear();}
            RenderGearStatChoices(AlterEgo::LibraryRuntime::Draft().gearStatSearch,AlterEgo::LibraryRuntime::Draft().gearSelectedStatId,true,[&](uint32_t id,const std::string& name){
                AlterEgo::LibraryRuntime::Draft().gearSelectedStatId=id;gs.stat_id=id;gs.stat_name=name;commitGear();
            });
            });
        } else if (AlterEgo::LibraryRuntime::Draft().gearSelectorTab == 1) {
            RenderGearPickerList("##upgradeList",[&]{
            if(ImGui::Selectable("(none)")){
                if(isArmor){ExpandSharedRune(*editBuild);gs.rune_id=0;gs.rune.clear();}
                else if(AlterEgo::LibraryRuntime::Draft().gearEditingSigil2){gs.sigil2_id=0;gs.sigil2.clear();}
                else {gs.sigil_id=0;gs.sigil.clear();}
                commitGear();
            }
            if(isArmor)RenderGearCatalogChoices("Rune",AlterEgo::LibraryRuntime::Draft().gearStatSearch,gs.rune_id,gs.rune,true,
                [&](uint32_t id,const std::string& name){ExpandSharedRune(*editBuild);gs.rune_id=id;gs.rune=name;commitGear();});
            else if(isWeapon&&(!AlterEgo::LibraryRuntime::Draft().gearEditingSigil2||
                AlterEgo::GearEdit::PlanSigilPositions(AlterEgo::LibraryRuntime::Draft().gearDialogSlot,
                    AlterEgo::EquipmentChoice::KnownPhysicalWeaponType(gs.weapon_type),
                    IsWeaponTwoHanded(editBuild->profession,gs.weapon_type),false,false).possible>=2))
                RenderGearCatalogChoices("Sigil",AlterEgo::LibraryRuntime::Draft().gearStatSearch,
                AlterEgo::LibraryRuntime::Draft().gearEditingSigil2?gs.sigil2_id:gs.sigil_id,AlterEgo::LibraryRuntime::Draft().gearEditingSigil2?gs.sigil2:gs.sigil,true,
                [&](uint32_t id,const std::string& name){
                    if(AlterEgo::LibraryRuntime::Draft().gearEditingSigil2){gs.sigil2_id=id;gs.sigil2=name;}
                    else{gs.sigil_id=id;gs.sigil=name;}
                    commitGear();
                });
            });
        } else if (AlterEgo::LibraryRuntime::Draft().gearSelectorTab == 2 && isWeapon) {
            // --- Weapon type selector ---
            AlterEgo::GW2API::FetchProfessionPaletteAsync(editBuild->profession);
            const auto profWeapons = AlterEgo::GW2API::GetProfessionWeapons(editBuild->profession);
            if (!profWeapons) {
                RenderSpinner("Loading weapon data...");
            } else {
                RenderGearPickerList("##weaponTypeList",[&]{
                if(ImGui::Selectable("(none)",gs.weapon_type.empty()))changeWeapon("",false);
                RenderWeaponTypeChoices(editBuild->profession,AlterEgo::LibraryRuntime::Draft().gearDialogSlot,gs.weapon_type,AlterEgo::LibraryRuntime::Draft().gearStatSearch,true,
                    [&](const std::string& name,const auto& wd){
                        changeWeapon(name,wd.two_handed);FetchChosenWeaponMetadata(wd);
                    });
                });
            }
        }

        else if(AlterEgo::LibraryRuntime::Draft().gearSelectorTab==3&&!isRelic&&AlterEgo::LibraryRuntime::Draft().gearEditingInfusionIndex>=0&&
                static_cast<size_t>(AlterEgo::LibraryRuntime::Draft().gearEditingInfusionIndex)<AlterEgo::GearEdit::InfusionPositionCount(gs)){
            const auto index=static_cast<size_t>(AlterEgo::LibraryRuntime::Draft().gearEditingInfusionIndex);
            ImGui::Text("Infusion slot %d",AlterEgo::LibraryRuntime::Draft().gearEditingInfusionIndex+1);
            RenderInfusionPositionPicker(AlterEgo::GearEdit::InfusionPositionAt(gs,index),
                AlterEgo::LibraryRuntime::Draft().gearExactInfusionId,AlterEgo::LibraryRuntime::Draft().gearStatSearch,0,[&](const auto& req){
                    if(AlterEgo::GearEdit::SetInfusionPosition(gs,index,req))commitGear();
                });
        }

        EndGearCustomizeColumns();
    }
    ImGui::EndChild();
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
        const bool closing=!windowOpen||action==AlterEgo::UI::EditAction::Cancel||AlterEgo::UI::EditorEscape();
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
    ImGui::End();
    if(!nextSlot.empty()){
        AlterEgo::BuildGearSlot current;
        const auto it=owner.draft.gear.find(nextSlot);if(it!=owner.draft.gear.end())current=it->second;
        current.slot=nextSlot;OpenGearDialog(owner.draft.id,nextSlot,current);
    }
}

// Save to Library: destination and name precede the relevant source selectors.








static void RenderSaveToLibraryDialog() {
    if (!g_SaveLibDialogOpen) return;

    AlterEgo::UI::ContentSizedWindow(std::max(420.f,ImGui::GetFontSize()*30.f));
    g_SaveLibDialogFocus.ApplyBeforeBegin();
    bool windowOpen=true;
    if (!AlterEgo::UI::BeginEditorWindow("Save to Library##SaveLibDialog", &windowOpen,ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::End();
        return;
    }

    using namespace AlterEgo;
    auto sourceChar=BoundCharacter(g_SaveLibAddress);
    ImGui::TextWrapped("Character: %s (%s)",g_SaveLibCharName.c_str(),
        sourceChar?sourceChar->profession.c_str():"unavailable");
    auto field=[](const char* label) {
        const float labelWidth=std::max(130.f,ImGui::GetFontSize()*10.f);
        ImGui::AlignTextToFramePadding();ImGui::TextUnformatted(label);
        if(ImGui::GetContentRegionMax().x>=labelWidth+ImGui::GetFontSize()*12.f)ImGui::SameLine(labelWidth);
    };
    auto width=[](){return ImMax(1.0f,ImGui::GetContentRegionAvail().x);};
    field("Save as");
    const char* targets[]={"Complete Loadout","New component","Update existing component","Fashion"};
    if(RenderThemedCombo("##save_target",targets[g_SaveLibTarget],width())) {
        for(int i=0;i<IM_ARRAYSIZE(targets);++i)if(UI::SelectableOption(targets[i],g_SaveLibTarget==i)) {
            if(g_SaveLibTarget!=i){g_SaveLibUpdateId.clear();g_SaveLibFashionError.clear();}
            g_SaveLibTarget=i;
            if(i==2&&g_SaveLibComponentKind==kSaveEntireEquipmentSet)g_SaveLibComponentKind=0;
        }
        ImGui::EndCombo();
    }
    static const char* kinds[]={"Base Build","Skills","Weapons","Sigils","Armor","Runes",
        "Trinkets","Relic","Infusions","Aquatic","Pets",AlterEgo::Composable::kStancesLabel,"Equipment Set"};
    static const char* keys[]={"base_build","skills","weapons","sigils","armor","runes",
        "trinkets","relic","infusions","aquatic","pets","legends"};
    const bool fashion=g_SaveLibTarget==kSaveFashionTarget;
    if(g_SaveLibTarget!=0&&!fashion) {
        if(sourceChar&&sourceChar->profession=="Revenant"&&g_SaveLibComponentKind==1){
            g_SaveLibComponentKind=11;g_SaveLibUpdateId.clear();
        }
        field("Component");
        if(RenderThemedCombo("##save_component_type",kinds[g_SaveLibComponentKind],width())) {
            auto option=[&](int i) {
                if(UI::SelectableOption(kinds[i],g_SaveLibComponentKind==i)) {
                    if(i!=g_SaveLibComponentKind)g_SaveLibUpdateId.clear();
                    g_SaveLibComponentKind=i;
                }
            };
            AlterEgo::UI::MenuSectionHeading("BUILD COMPONENTS");option(0);
            if(!sourceChar||Composable::KindApplies("skills",sourceChar->profession))option(1);
            if(sourceChar&&Composable::KindApplies("pets",sourceChar->profession))option(10);
            if(sourceChar&&Composable::KindApplies("legends",sourceChar->profession))option(11);
            ImGui::Separator();AlterEgo::UI::MenuSectionHeading("EQUIPMENT COMPONENTS");
            if(g_SaveLibTarget==1)option(kSaveEntireEquipmentSet);
            for(int i:{2,4,6,5,3,8,7,9})option(i);
            ImGui::EndCombo();
        }
    }
    const bool entireSet=g_SaveLibTarget==1&&g_SaveLibComponentKind==kSaveEntireEquipmentSet;
    const auto required=CaptureSource::Required(g_SaveLibTarget,g_SaveLibComponentKind);
    const bool needsBuild=required.build,needsEquipment=required.equipment;
    auto nameForBuild=[](const BuildTemplate& bt) {
        return bt.name.empty()?"Tab "+std::to_string(bt.tab):bt.name;
    };
    auto equipName=[&](int tab) {
        if(sourceChar) {
            const auto it=sourceChar->equipment_tab_names.find(tab);
            if(it!=sourceChar->equipment_tab_names.end()&&!it->second.empty())return it->second;
        }
        return "Tab "+std::to_string(tab);
    };
    auto currentBuild=[&]() -> const BuildTemplate* {
        return sourceChar?CaptureSource::FindBuild(*sourceChar,g_SaveLibBuildTab):nullptr;
    };
    auto hasEquipment=[&](int tab) {
        return sourceChar&&CaptureSource::HasEquipment(*sourceChar,tab);
    };
    if(needsBuild&&sourceChar&&g_SaveLibBuildTab==0&&!sourceChar->build_tabs.empty())
        g_SaveLibBuildTab=sourceChar->build_tabs[ActiveBuildIndex(*sourceChar)].tab;
    // Explicitly distinguish creating an independent object from updating a
    // shared one. Display reference usage before allowing replacement.
    std::string existingComponentName;
    int existingComponentUses = 0,existingDirectOwners=0;
    if (g_SaveLibTarget == 2) {
        const auto& snapshot=ComponentUISnapshot();
        if (snapshot.contains("components") && snapshot["components"].is_object()) {
            const std::string kind = keys[g_SaveLibComponentKind];
            auto components = snapshot["components"].find(kind);
            if (components != snapshot["components"].end() && components->is_array()) {
                const nlohmann::json* selectedComponent=nullptr;
                for(const auto& comp:*components)if(comp.value("id",std::string())==g_SaveLibUpdateId){
                    selectedComponent=&comp;
                    existingComponentName=ComponentUIProfessionName(kind,comp);
                    break;
                }
                if(selectedComponent){
                    existingComponentUses=ComponentUIEffectiveLoadoutCount(kind,g_SaveLibUpdateId);
                    existingDirectOwners=ComponentUIUsage(snapshot,kind,g_SaveLibUpdateId);
                }
                const auto selectedProfession=selectedComponent?ComponentUIProfession(kind,selectedComponent->at("data"),g_SaveLibUpdateId):std::string{};
                const auto selectedElite=selectedComponent?ComponentUIElite(kind,selectedComponent->at("data")):nullptr;
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted("Replace");
                ImGui::SameLine(130);
                ImGui::SetNextItemWidth(ImMax(140.f, ImGui::GetContentRegionAvail().x));
                if (BeginProfessionIdentityCombo("##replace_saved_component",
                    existingComponentName.empty()?"(select component)":existingComponentName,selectedProfession,
                    IdentityEliteIcon(selectedElite),ImMax(140.f,ImGui::GetContentRegionAvail().x),UI::ComboRole::Gold)) {
                    for (const auto& component : *components) {
                        if (!component.is_object()) continue;
                        const std::string candidateId = component.value("id", std::string());
                        const std::string candidateName = ComponentUIProfessionName(kind,component);
                        bool compatible = true;
                        const std::string profession = sourceChar ? sourceChar->profession : "";
                        if (kind == "base_build" && component.contains("data") &&
                            component["data"].is_object()) {
                            const std::string prior = component["data"].value(
                                "profession", std::string());
                            if (!prior.empty() && !profession.empty() &&
                                prior != profession) compatible = false;
                        }
                        if (kind == "skills" && !profession.empty() &&
                            snapshot.contains("loadouts") && snapshot["loadouts"].is_array()) {
                            for (const auto& loadout : snapshot["loadouts"]) {
                                if (!loadout.is_object() ||
                                    !loadout.contains("refs") ||
                                    !loadout["refs"].is_object()) continue;
                                const auto& refs = loadout["refs"];
                                if (refs.value("skills", std::string()) != candidateId) continue;
                                const auto base = snapshot["components"].find("base_build");
                                if (base == snapshot["components"].end() || !base->is_array())
                                    continue;
                                for (const auto& item : *base)
                                    if (item.is_object() &&
                                        item.value("id", std::string()) ==
                                            refs.value("base_build", std::string()) &&
                                        item.contains("data") && item["data"].is_object()) {
                                        const std::string prior = item["data"].value(
                                            "profession", std::string());
                                        if (!prior.empty() && prior != profession)
                                            compatible = false;
                                    }
                            }
                        }
                        if (!compatible) continue;
                        ImGui::PushID(candidateId.c_str());
                        const bool clicked=ComponentUISelectable(kind,component,
                            "["+std::to_string(ComponentUIEffectiveLoadoutCount(kind,candidateId))+"]","##capture_component",
                            candidateId==g_SaveLibUpdateId,true);
                        UI::EntityContext("##capture_component_actions",[&]{ComponentRowMenu(snapshot,kind,component,true,false);});
                        if(clicked){
                            g_SaveLibUpdateId=candidateId;
                            existingComponentName=candidateName;
                            existingComponentUses=ComponentUIEffectiveLoadoutCount(kind,candidateId);
                            existingDirectOwners=ComponentUIUsage(snapshot,kind,candidateId);
                        }
                        ImGui::PopID();
                    }
                    ImGui::EndCombo();
                }else if(selectedComponent)UI::EntityContext("##capture_selected_actions",[&]{ComponentRowMenu(snapshot,kind,*selectedComponent,true,false);});
            }
        }
        UI::WrappedColoredText(ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),"Updates the stored fields without changing its existing name or ID.");
        if(existingComponentUses>0)
            ImGui::TextColored(ImVec4(.95f,.78f,.40f,1),"Affects %d Loadout%s.",existingComponentUses,existingComponentUses==1?"":"s");
        else if(existingDirectOwners>0)
            ImGui::TextDisabled("Used by an Equipment Set; no linked Loadouts.");
    } else {
        if(sourceChar&&!g_SaveLibNameManuallyEdited) {
            const auto* bt=currentBuild();
            const std::string source=needsBuild?(bt?nameForBuild(*bt):"Build"):equipName(g_SaveLibEquipTab);
            std::string suggested=sourceChar->name+" - "+source;
            if(g_SaveLibTarget==1)suggested+=" - "+std::string(entireSet?"Equipment Set":kinds[g_SaveLibComponentKind]);
            else if(fashion)suggested+=" - Fashion";
            snprintf(g_SaveLibName,sizeof(g_SaveLibName),"%s",suggested.c_str());
        }
        field("Name");
        ImGui::SetNextItemWidth(width());
        if(UI::InputText("##savelib_name",g_SaveLibName,sizeof(g_SaveLibName)))g_SaveLibNameManuallyEdited=true;
    }
    if(g_SaveLibTarget==0) {
        ImGui::TextUnformatted("Game modes");RenderGameModeSelector("live-save-modes",g_SaveLibModes);
    }
    ImGui::Spacing();ImGui::Separator();
    if(needsBuild) {
        field("Build tab");
        const auto* bt=currentBuild();
        const std::string shown=bt?nameForBuild(*bt):"(unavailable)";
        if(RenderThemedCombo("##save_build_tab",shown.c_str(),width())) {
            if(sourceChar)for(const auto& candidate:sourceChar->build_tabs) {
                const std::string label=nameForBuild(candidate)+(candidate.is_active?" (Active)":"")+
                    "##build_"+std::to_string(candidate.tab);
                ImGui::PushID(candidate.tab);
                if(UI::EntityOption(label.c_str(),candidate.tab==g_SaveLibBuildTab,[&]{CopyNameMenuItem(candidate.name,"Copy Name",true);RenderLiveBuildLinkCopy(*sourceChar,candidate);}))g_SaveLibBuildTab=candidate.tab;
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }else if(bt){ImGui::PushID(bt->tab);UI::EntityContext("##save_build_context",[&]{CopyNameMenuItem(bt->name);RenderLiveBuildLinkCopy(*sourceChar,*bt);});ImGui::PopID();}
    }
    if(needsEquipment) {
        field("Equipment tab");
        const std::string shown=equipName(g_SaveLibEquipTab);
        if(RenderThemedCombo("##save_equip_tab",shown.c_str(),width())) {
            if(sourceChar)for(int t=1;t<=GetRetrievedEquipmentTabCount(*sourceChar);++t) {
                const std::string label=equipName(t)+(t==sourceChar->active_equipment_tab?" (Active)":"")+
                    "##equip_"+std::to_string(t);
                ImGui::PushID(t);
                if(UI::EntityOption(label.c_str(),t==g_SaveLibEquipTab,[&]{CopyNameMenuItem(equipName(t),"Copy Name",true);}))g_SaveLibEquipTab=t;
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }else if(sourceChar&&g_SaveLibEquipTab>0)NameOptionContext(shown);
    }
    if(g_SaveLibTarget==0) {
        field("Equipment storage");
        const char* storageModes[]={"Offer matching set","Independent components","Create named set"};
        if(RenderThemedCombo("##equipment_storage",storageModes[g_SaveLibEquipmentMode],width())) {
            for(int i=0;i<3;++i)if(UI::SelectableOption(storageModes[i],g_SaveLibEquipmentMode==i))g_SaveLibEquipmentMode=i;
            ImGui::EndCombo();
        }
        if(g_SaveLibEquipmentMode==2) {
            if(g_SaveLibSetName.empty())g_SaveLibSetName=std::string(g_SaveLibName)+" - Equipment";
            field("Set name");ImGui::SetNextItemWidth(width());UI::InputText("##new_set_name",g_SaveLibSetName);
        }
    }
    if(entireSet||(g_SaveLibTarget==0&&g_SaveLibEquipmentMode==2)) {
        ImGui::TextUnformatted("Included categories");
        for(int i=2;i<10;++i) {
            bool included=g_SaveLibSetKinds.count(keys[i])!=0;
            if(ImGui::Checkbox(kinds[i],&included)){if(included)g_SaveLibSetKinds.insert(keys[i]);else g_SaveLibSetKinds.erase(keys[i]);}
        }
    }
    auto finishLoadout=[&](SavedBuild capture,const std::string& setId,const std::string& newName) {
        const int idx=GW2API::AddSavedBuild(std::move(capture),setId,newName,g_SaveLibSetKinds);
        if(idx>=0){SelectLoadoutAt(idx);Browse().detailsFetched=false;NavigateToLibraryCollection(0);g_SaveLibDialogOpen=false;}
        if(idx<0)g_SaveLibError="Could not save Loadout; review equipment selection. Draft retained.";
        if(APIDefs&&idx>=0)APIDefs->GUI_SendAlert("Loadout saved to library!");
        return idx>=0;
    };
    const bool ready=sourceChar&&CaptureSource::Qualified(*sourceChar,required,g_SaveLibBuildTab,g_SaveLibEquipTab)&&
        (g_SaveLibTarget==2?!existingComponentName.empty():!Composable::ComponentNameKey(g_SaveLibName).empty())&&
        (g_SaveLibTarget!=0||g_SaveLibEquipmentMode!=2||!Composable::ComponentNameKey(g_SaveLibSetName).empty())&&
        (!(entireSet||(g_SaveLibTarget==0&&g_SaveLibEquipmentMode==2))||!g_SaveLibSetKinds.empty());
    if(!sourceChar)UI::WrappedColoredText(ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),"Character source changed or is unavailable. Cancel and reopen capture.");
    else if(needsBuild&&!currentBuild())ImGui::TextDisabled("Select a retrieved build tab.");
    else if(needsEquipment&&!hasEquipment(g_SaveLibEquipTab))ImGui::TextDisabled("No retrieved equipment in this tab.");
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    const auto captureAction=UI::SaveCancel("capture",ready,g_SaveLibTarget==2?"Review Update":"Save",
        "Complete the required capture fields.",false,g_SaveLibError.c_str());
    const bool saveClicked=captureAction==UI::EditAction::Save;
    if(saveClicked&&ready&&fashion) {
        g_SaveLibFashionError.clear();
        if(!FashionController().CaptureLiveFashion(*sourceChar,g_SaveLibEquipTab,g_SaveLibName,g_SaveLibPendingFashion))
            g_SaveLibFashionError="No loaded equipment skins for that tab. Refresh character data and try again.";
        else if(FashionController().FindExact(g_SaveLibPendingFashion.wardrobe_link)>=0)
            ImGui::OpenPopup("Existing Fashion##save_library");
        else if(FashionController().SaveNewFashion(g_SaveLibPendingFashion))g_SaveLibDialogOpen=false;
        else g_SaveLibFashionError="Could not save Fashion. Original library data is preserved.";
    }
    if(saveClicked&&ready&&!fashion) {
        g_SaveLibError.clear();
        std::string name = g_SaveLibName;
        if (name.empty()) name = g_SaveLibTarget == 0 ? "Unnamed Loadout" : "Unnamed Component";

        const auto* capturedTab=currentBuild();
        const BuildTemplate emptyBuild{};
        if(sourceChar&&(!needsBuild||capturedTab)) {
            const std::string chatLink=needsBuild&&capturedTab?
                ResolveLiveBuildLink(*sourceChar,*capturedTab,nullptr):std::string();
            SavedBuild sb=CaptureRetrievedBuildSnapshot(*sourceChar,needsBuild?*capturedTab:emptyBuild,
                g_SaveLibEquipTab,needsEquipment,name,g_SaveLibModes.front(),chatLink);
            sb.game_modes = g_SaveLibModes;

            if (g_SaveLibTarget == 2) {
                if (g_SaveLibUpdateId.empty()) {
                    if (APIDefs) APIDefs->GUI_SendAlert("Select a component to update.");
                } else {
                    g_SaveLibPendingCapture = std::move(sb);
                    g_SaveLibPendingKind = keys[g_SaveLibComponentKind];
                    g_SaveLibPendingId = g_SaveLibUpdateId;
                    g_SaveLibPendingName = existingComponentName;
                    g_SaveLibUpdateConfirmPending = true;
                }
            } else if(entireSet) {
                std::string savedId;
                if(GW2API::SaveCapturedEquipmentSet(sb,name,&savedId,g_SaveLibSetKinds)) {
                    Browse().setSelectedId=savedId;
                    NavigateToLibraryCollection(3);
                    g_SaveLibDialogOpen=false;
                    if(APIDefs)APIDefs->GUI_SendAlert("Equipment set saved.");
                } else if(APIDefs)APIDefs->GUI_SendAlert("Could not save equipment set.");
            } else if (g_SaveLibTarget == 1) {
                std::string savedId;
                const bool saved = AlterEgo::GW2API::SaveCapturedLoadoutComponent(
                    sb, keys[g_SaveLibComponentKind], name, &savedId,
                    !g_SaveLibNameManuallyEdited);
                if (saved) {
                    RevealCapturedComponent(g_SaveLibComponentKind,savedId,true);
                    NavigateToLibraryCollection(2);
                    g_SaveLibDialogOpen = false;
                    if (APIDefs) APIDefs->GUI_SendAlert("Component saved or existing identical component reused.");
                } else g_SaveLibError="Could not save the selected component. Draft retained.";
            } else {
                if(g_SaveLibEquipmentMode==0) {
                    g_SaveLibExactSets=GW2API::FindCapturedEquipmentSets(sb);
                    if(g_SaveLibExactSets.empty()) {
                        finishLoadout(std::move(sb),"","");
                    } else {
                        g_SaveLibPendingCapture=std::move(sb);
                        g_SaveLibSelectedSet=g_SaveLibExactSets.front().first;
                        ImGui::OpenPopup("Link matching equipment set");
                    }
                } else finishLoadout(std::move(sb),"",g_SaveLibEquipmentMode==2?g_SaveLibSetName:std::string());

            }
        } else {
            ImGui::OpenPopup("Live build unavailable##save");
        }
    }
    if(g_SaveLibDialogOpen&&UI::DiscardRequested("Discard capture changes?",
        !windowOpen||captureAction==UI::EditAction::Cancel||UI::EditorEscape(),
        CaptureFormSnapshot()!=g_SaveLibBaseline))g_SaveLibDialogOpen=false;
    if(ImGui::IsPopupOpen("Link matching equipment set"))UI::ContentSizedWindow(std::max(550.f,ImGui::GetFontSize()*36.f));
    if(ImGui::BeginPopupModal("Link matching equipment set",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
        const float pitch=ImGui::GetTextLineHeightWithSpacing();
        const float cap=std::max(pitch,std::min(pitch*9.f,ImGui::GetIO().DisplaySize.y*.32f));
        if(UI::BeginChild("##matching_equipment_sets",ImVec2(0,std::min(cap,pitch*static_cast<float>(g_SaveLibExactSets.size())+8.f)),true)){
            for(const auto& set:g_SaveLibExactSets){ImGui::PushID(set.first.c_str());
                if(UI::EntityOption((set.second+"##"+set.first).c_str(),set.first==g_SaveLibSelectedSet,[&]{CopyNameMenuItem(set.second,"Copy Name",true);}))g_SaveLibSelectedSet=set.first;
                if(ImGui::IsItemHovered())ImGui::SetTooltip("%s",set.second.c_str());
                ImGui::PopID();
            }
        }
        ImGui::EndChild();
        if(UI::AvailableActionButton("Link & Save",UI::ButtonRole::Standard,sourceChar.has_value(),"Character source changed; reopen capture.")&&finishLoadout(g_SaveLibPendingCapture,g_SaveLibSelectedSet,""))ImGui::CloseCurrentPopup();
        UI::SameLineIfActionFits("Use independent components");
        if(UI::AvailableActionButton("Use independent components",UI::ButtonRole::Standard,sourceChar.has_value(),"Character source changed; reopen capture.")&&finishLoadout(g_SaveLibPendingCapture,"",""))ImGui::CloseCurrentPopup();
        UI::SameLineIfActionFits("Cancel");if(RenderActionButton("Cancel"))ImGui::CloseCurrentPopup();
        if(!g_SaveLibError.empty())UI::ActionMessage(g_SaveLibError.c_str(),true);
        ImGui::EndPopup();
    }
    if(ImGui::BeginPopupModal("Existing Fashion##save_library",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
        const int duplicate=FashionController().FindExact(g_SaveLibPendingFashion.wardrobe_link);
        if(duplicate>=0) {
            ImGui::TextWrapped("Same appearance saved as '%s'.",FashionController().Looks()[duplicate].name.c_str());
            if(UI::AvailableActionButton("Select Existing",UI::ButtonRole::Standard,sourceChar.has_value(),"Character source changed; reopen capture.")) {
                if(FashionController().SelectExistingFashion(duplicate,g_SaveLibPendingFashion))g_SaveLibDialogOpen=false;
                else g_SaveLibFashionError="Could not save character association.";
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
        }
        if(UI::AvailableActionButton("Save Separate Copy",UI::ButtonRole::Standard,sourceChar.has_value(),"Character source changed; reopen capture.")) {
            if(FashionController().SaveNewFashion(g_SaveLibPendingFashion))g_SaveLibDialogOpen=false;
            else g_SaveLibFashionError="Could not save Fashion.";
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();if(RenderActionButton("Cancel##fashion_duplicate"))ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if(fashion&&!g_SaveLibFashionError.empty())
        ImGui::TextWrapped("%s",g_SaveLibFashionError.c_str());
    if (g_SaveLibUpdateConfirmPending) {
        ImGui::OpenPopup("Replace shared component?##save_component");
        g_SaveLibUpdateConfirmPending = false;
    }
    if (UI::BeginConfirmationModal("Replace shared component?##save_component","Confirm Update")) {
        ImGui::TextWrapped("Replace saved %s: %s",
            g_SaveLibPendingKind.c_str(), g_SaveLibPendingName.c_str());
        ImGui::TextWrapped("This updates saved fields for ALL Loadouts and equipment sets using "
                           "the component. It does not create a private copy.");
        if(Composable::IsCompanionKind(g_SaveLibPendingKind))
            UI::WrappedColoredText(ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),"Only reported selections replace slots; omitted slots are retained.");
        const auto action=UI::ConfirmCancel("replace_shared",sourceChar.has_value()&&!g_SaveLibPendingId.empty(),"Confirm Update",sourceChar?"Select the component to replace.":"Character source changed; reopen capture.",g_SaveLibError.c_str());
        if (action==UI::EditAction::Save) {
            std::string captureError;
            const bool applied = AlterEgo::GW2API::ReplaceCapturedLoadoutComponent(
                g_SaveLibPendingCapture, g_SaveLibPendingKind, g_SaveLibPendingId,&captureError);
            if (applied) {
                RevealCapturedComponent(g_SaveLibComponentKind,g_SaveLibPendingId,false);
                NavigateToLibraryCollection(2);
                g_SaveLibDialogOpen = false;
                if (APIDefs) APIDefs->GUI_SendAlert("Saved component replaced.");
                ImGui::CloseCurrentPopup();
            } else g_SaveLibError=captureError.empty()?"Component update failed. Original data is preserved.":captureError+" Original data is preserved.";
        }else if(action==UI::EditAction::Cancel||UI::EditorEscape())ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopup("Live build unavailable##save")) {
        ImGui::TextWrapped("The character's retrieved build tab is no longer available. Refresh character data and try again.");
        ImGui::EndPopup();
    }

    ImGui::End();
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
            current.slot=slot;OpenGearDialog(build.id,slot,current);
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
static void RenderBuildGearPanel(AlterEgo::SavedBuild& build,bool editable) {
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

// Re-resolve item names (rune, relic, sigils, stats) for a saved build from
// the GW2 API cache. If IDs are present but names are missing, queues async
// fetches so the next render attempt can fill them in. Handles the case where
// the GW2 API was unavailable or rate-limited at import time.
static void ResolveBuildItemNames(AlterEgo::SavedBuild& build) {
    bool changed = false;
    std::vector<uint32_t> missingItems;
    std::vector<uint32_t> missingStats;

    auto tryItem = [&](uint32_t id, std::string& name) {
        if (id == 0 || !name.empty()) return;
        const auto info = AlterEgo::GW2API::GetItemInfo(id);
        if (info && !info->name.empty()) {
            name = info->name;
            changed = true;
        } else {
            missingItems.push_back(id);
        }
    };

    tryItem(build.rune_id, build.rune_name);
    tryItem(build.relic_id, build.relic_name);
    // Imported builds specify infusions across the entire equipment set.
    // Resolve their display names after a restart even if the item cache
    // was missing when the build was first imported.
    for (const auto& inf : build.infusion_totals)
        if (inf.item_id && !AlterEgo::GW2API::GetItemInfo(inf.item_id))
            missingItems.push_back(inf.item_id);

    for (auto& [slot, gs] : build.gear) {
        tryItem(gs.sigil_id, gs.sigil);
        tryItem(gs.sigil2_id, gs.sigil2);
        for (uint32_t infId : gs.infusion_ids) {
            if (infId != 0 && !AlterEgo::GW2API::GetItemInfo(infId))
                missingItems.push_back(infId);
        }
        if (gs.rune_id == 0 && build.rune_id != 0) {
            // Propagate shared rune to armor slot if not yet set
            static const char* armorSlots[] = {"Helm","Shoulders","Coat","Gloves","Leggings","Boots"};
            for (const char* s : armorSlots) {
                if (slot == s) { gs.rune_id = build.rune_id; changed = true; break; }
            }
        }
        if (gs.rune_id != 0 && gs.rune.empty() && !build.rune_name.empty()) {
            gs.rune = build.rune_name;
            changed = true;
        }
        if (gs.stat_id == 0 && gs.item_id != 0) {
            const auto item = AlterEgo::GW2API::GetItemInfo(gs.item_id);
            if (!item) {
                missingItems.push_back(gs.item_id);
            } else if (const auto id=AlterEgo::TooltipCore::FixedStatId(item->details)) {
                const auto info = AlterEgo::GW2API::GetItemStatInfo(id);
                if (!info) missingStats.push_back(id);
                // A fixed item's public stats verify the text prefix. If the
                // source requested a different selected stat, do not silently
                // replace it with the item's default.
                if (info && (gs.stat_name.empty() ||
                    AlterEgo::NamedStats::SameCanonicalStat(gs.stat_name, info->name))) {
                    gs.stat_id = id;
                    gs.stat_name = info->name;
                    changed = true;
                }
            }
        }
        if (gs.stat_id != 0 && gs.stat_name.empty()) {
            const auto si = AlterEgo::GW2API::GetItemStatInfo(gs.stat_id);
            if (si && !si->name.empty()) {
                gs.stat_name = si->name;
                changed = true;
            } else {
                missingStats.push_back(gs.stat_id);
            }
        }
    }

    if (!missingItems.empty())
        AlterEgo::GW2API::FetchItemDetailsAsync(missingItems);
    if (!missingStats.empty())
        AlterEgo::GW2API::FetchItemStatDetailsAsync(missingStats);

    (void)changed; // display-only enrichment
}

// Resolve negative trait placeholders in a saved build once spec data is available
static void ResolveBuildTraitPlaceholders(AlterEgo::SavedBuild& build) {
    bool changed = false;
    for (int i = 0; i < 3; i++) {
        if (build.specializations[i].spec_id == 0) continue;
        const auto specInfo = AlterEgo::GW2API::GetSpecInfo(build.specializations[i].spec_id);
        if (!specInfo || specInfo->major_traits.size() < 9) continue;
        for (int tier = 0; tier < 3; tier++) {
            if (build.specializations[i].traits[tier] >= 0) continue;
            int choice = -(build.specializations[i].traits[tier]);
            if (choice >= 1 && choice <= 3) {
                int mIdx = tier * 3 + (choice - 1);
                build.specializations[i].traits[tier] = (int)specInfo->major_traits[mIdx];
                changed = true;
            }
        }
    }
    if (!build.source_url.empty()) {
        // Correct partially specified Snow Crows lines using the canonical
        // specialization metadata once it has arrived from the GW2 API.
        for (int i = 0; i < 3; ++i) {
            const auto spec = AlterEgo::GW2API::GetSpecInfo(build.specializations[i].spec_id);
            if (!spec || spec->major_traits.size() < 9) continue;
            std::array<int, 3> arranged{};
            bool allKnown = true;
            for (int trait : build.specializations[i].traits) {
                if (!trait) continue;
                auto pos = std::find(spec->major_traits.begin(), spec->major_traits.end(), (uint32_t)trait);
                if (pos == spec->major_traits.end()) { allKnown = false; break; }
                arranged[(pos - spec->major_traits.begin()) / 3] = trait;
            }
            if (allKnown)
                for (int tier = 0; tier < 3; ++tier)
                    if (build.specializations[i].traits[tier] != arranged[tier]) {
                        build.specializations[i].traits[tier] = arranged[tier];
                        changed = true;
                    }
        }
    }
    if (!build.source_url.empty() && build.chat_link.empty() &&
        AlterEgo::GW2API::HasPaletteData(build.profession)) {
        build.chat_link = AlterEgo::GW2API::EncodeSavedBuildToChatLink(build);
        changed = true;
    }
    (void)changed; // display-only enrichment
}

// Heal/Utility/Elite icon row for a build. When `editable`, each icon opens the skill
// picker for its slot (0=heal, 1-3=util, 4=elite) and draws a gold hover outline.
static void RenderBuildSkillRow(const AlterEgo::SavedBuild& src,float sz,bool editable,bool aquatic=false) {
    namespace SE=AlterEgo::SkillEdit;
    const auto& bar=aquatic?src.aquatic_skills:src.terrestrial_skills;
    ImGui::PushID(aquatic?"aquatic_bar":"terrestrial_bar");
    const auto slots=SE::WithPaletteBar(SE::DisplayBar(bar),src.rev_active_palettes,aquatic);
    if(!editable){
        RenderSkillBarPreview(slots,sz,aquatic);
    }else{
        const auto specs=SE::EligibleEliteIds(AlterEgo::GW2API::QualifiedEliteId(src.profession,
            {src.specializations[0].spec_id,src.specializations[1].spec_id,src.specializations[2].spec_id}));
        RenderSkillEditorBar(slots,sz,src.profession,specs,false,aquatic,false,[&](int slot,uint32_t next){
            auto& draft=aquatic?AlterEgo::LibraryRuntime::Draft().draft.aquatic_skills:AlterEgo::LibraryRuntime::Draft().draft.terrestrial_skills;
            const auto before=SE::DisplayBar(draft);
            if(SE::SetSlotWithPaletteEvidence(draft,AlterEgo::LibraryRuntime::Draft().draft.rev_active_palettes,aquatic,slot,next)){
                AlterEgo::LibraryRuntime::Draft().automaticSkillPruning.RecordManual(aquatic,before,SE::DisplayBar(draft));
                MarkEditDirty();
            }
        });
    }
    ImGui::PopID();
}

// The saved-build game mode should be legible against both dark and bright
// profession-tinted header backgrounds, without turning it into a button.
static void RenderBuildModeBadge(const char* mode) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float padX=8.f,padY=(CompactGameModeChipHeight()-ImGui::GetTextLineHeight())*.5f;
    const ImVec2 size(CompactGameModeChipWidth(mode),CompactGameModeChipHeight());
    const ImVec2 end(start.x + size.x, start.y + size.y);
    dl->AddRectFilled(start, end, IM_COL32(54, 65, 62, 235), 3.0f);
    dl->AddRect(start, end, IM_COL32(129, 157, 142, 220), 3.0f);
    dl->AddText(ImVec2(start.x + padX, start.y + padY),
        IM_COL32(237, 240, 233, 255), mode);
    ImGui::Dummy(size);
}

// Render the build preview panel for a saved build (reuses spec/trait rendering logic)
// Fixed build identity and actions; kept outside the scrolling detail child.
// One provider-neutral patch for initial import and later refresh. Initial
// imports can keep unresolved trait IDs in their published order (there is
// no local choice to overwrite); refreshes require known tiers for partial lines.
static int SourceTraitTier(uint32_t specId,uint32_t trait){
    using namespace AlterEgo;
    const auto spec=GW2API::GetSpecInfo(specId);
    if(spec&&spec->major_traits.size()>=9){
        const auto pos=std::find(spec->major_traits.begin(),spec->major_traits.end(),trait);
        return pos==spec->major_traits.end()?-2:static_cast<int>((pos-spec->major_traits.begin())/3);
    }
    const auto info=GW2API::GetTraitInfo(trait);
    return info&&info->tier>=1&&info->tier<=3?info->tier-1:-1;
}
static AlterEgo::SourceRefresh::ItemCompatibility SourceItemCompatibility(const AlterEgo::BuildGearSlot& old,const AlterEgo::SourceRefresh::GearPatch& next){
    using namespace AlterEgo;
    using C=SourceRefresh::ItemCompatibility;
    const auto item=GW2API::GetItemInfo(old.item_id);
    if(!item||!item->details.is_object())return C::Unknown;
    const auto& details=item->details;
    const auto choices=details.find("stat_choices");
    if(choices!=details.end()&&choices->is_array()&&!choices->empty()){
        if(next.stat&&std::find(choices->begin(),choices->end(),nlohmann::json(*next.stat))!=choices->end())return C::Compatible;
        return C::Unknown; // alternate itemstat IDs may represent the same family
    }
    const auto id=TooltipCore::FixedStatId(details);
    if(!id)return C::Unknown;
    if(next.stat&&id==*next.stat)return C::Compatible;
    const auto info=GW2API::GetItemStatInfo(id);
    const auto target=next.stat?GW2API::GetItemStatInfo(*next.stat):nullptr;
    const auto name=next.statName.value_or(target?target->name:std::string{});
    if(info&&!name.empty()&&!NamedStats::CanonicalStatName(info->name).empty()&&!NamedStats::CanonicalStatName(name).empty())
        return NamedStats::SameCanonicalStat(info->name,name)?C::Compatible:C::Incompatible;
    return C::Unknown;
}
static AlterEgo::SourceRefresh::Patch ProjectSourcePage(const AlterEgo::SnowCrows::Page& page,bool initial=false){
    using namespace AlterEgo;
    const auto catalog=PublicCatalog::Get();
    return SourceRefresh::FromPage(page,SourceTraitTier,initial,
        GW2API::ResolveContextualRevenantPalette,GW2API::HasRevenantPalettePair,
        [&](uint32_t code)->uint32_t{
            const auto* legend=PublicCatalog::FindLegend(catalog->legends,code);
            return legend?legend->swap:0;
        });
}
static bool SourcePageToSavedBuild(const AlterEgo::SnowCrows::Page& page,AlterEgo::SavedBuild& result,std::string& error){
    using namespace AlterEgo;
    GameMode mode=page.gameMode=="Raid"?GameMode::Raid:page.gameMode=="Fractal"?GameMode::Fractal:
        page.gameMode=="WvW"?GameMode::WvW:page.gameMode=="PvP"?GameMode::PvP:GameMode::PvE;
    auto blank=GW2API::CreateBlankBuild(page.profession,mode);
    blank.name=page.name;blank.source_url=page.sourceUrl;
    const auto patch=ProjectSourcePage(page,true);
    // Revenant current links are derived from the accepted composition;
    // the original packet is preserved independently even when filtered.
    if(page.profession!="Revenant")blank.chat_link=patch.verifiedTemplate;
    blank.original_chat_link=patch.verifiedTemplate;
    SourceRefresh::Report report;
    return SourceRefresh::Apply(blank,patch,result,report,error,
        [&](const auto& type){return IsWeaponTwoHanded(page.profession,type);},SourceItemCompatibility,true);
}
static void FetchBuildSource(const std::string& url, const std::string& refreshId = "") {
    if (g_BuildSourceBusy) return;
    if(!refreshId.empty()&&LibraryDraftOpen()){g_BuildSourceRefreshError="Finish the current Library editor first.";return;}
    const uint64_t revision=AlterEgo::GW2API::GetBuildLibraryRevision();
    g_BuildSourceBusy = true;g_BuildSourceImportBusy=refreshId.empty();
    if(g_BuildSourceImportBusy)g_LibSourceSubmission=ImportSubmission{g_LibImportGeneration,ImportFormSnapshot()};
    g_BuildSourceRefreshError.clear();
    std::string normalized = AlterEgo::SnowCrows::NormalizeUrl(url);
    if (normalized.empty()) normalized = AlterEgo::MetaBattle::NormalizeUrl(url);
    AlterEgo::Background::Workers().Launch([normalized, refreshId,revision]() {
        BuildSourceFetchResult result;
        result.refresh = !refreshId.empty();
        result.targetId = refreshId;result.revision=revision;
        if (normalized.empty()) {
            result.error = "Unsupported build URL. Use Snow Crows or MetaBattle.";
        } else {
            const bool metaBattle = normalized.find("https://metabattle.com/") == 0;
            const char* source = metaBattle ? "MetaBattle" : "Snow Crows";
            const auto response = Skinventory::HttpClient::GetEx(normalized,
                "User-Agent: Mozilla/5.0 (compatible; AlterEgo/1.0)\r\n"
                "Accept: text/html\r\n");
            if (response.status_code != 200) {
                result.error = std::string(source) + " download failed (HTTP " +
                    std::to_string(response.status_code) + ").";
            } else {
                // All providers produce one common, validated Page structure.
                // Never write an incomplete result to the build library.
                const bool parsed = metaBattle
                    ? AlterEgo::MetaBattle::Parse(normalized, response.body, result.page, result.error)
                    : AlterEgo::SnowCrows::Parse(normalized, response.body, result.page, result.error);
                (void)parsed; // parser provides the actionable error on failure
            }
        }
        result.ready = true;
        std::lock_guard<std::mutex> lock(g_BuildSourceResultMutex);
        g_BuildSourceResult = std::move(result);
    }, [refreshId,revision] { BuildSourceFetchResult result; result.revision=revision; result.refresh = !refreshId.empty(); result.targetId = refreshId; result.error = "Build download interrupted."; result.ready = true; std::lock_guard<std::mutex> lock(g_BuildSourceResultMutex); g_BuildSourceResult = std::move(result); });
}

void PollBuildSource() {
    // A discard decision owns the draft until the user answers it.
    if(g_LibShowImport&&ImGui::GetTopMostPopupModal())return;
    BuildSourceFetchResult received;
    {
        std::lock_guard<std::mutex> lock(g_BuildSourceResultMutex);
        if (!g_BuildSourceResult.ready) return;
        received = std::move(g_BuildSourceResult);
        g_BuildSourceResult = {};
    }
    g_BuildSourceBusy = false;g_BuildSourceImportBusy=false;
    std::optional<ImportSubmission> submitted;
    if(!received.refresh){
        submitted=std::move(g_LibSourceSubmission);g_LibSourceSubmission.reset();
        if(!submitted||!submitted->Current(g_LibImportGeneration,ImportFormSnapshot(),g_LibShowImport))return;
    }
    if (!received.error.empty()) {
        if (received.refresh) g_BuildSourceRefreshError = received.error;
        else g_LibImportError = received.error;
        return;
    }
    AlterEgo::SavedBuild build;
    std::string projectionError;
    if(!SourcePageToSavedBuild(received.page,build,projectionError)){
        if(received.refresh)g_BuildSourceRefreshError=projectionError;else g_LibImportError=projectionError;
        return;
    }
    // Opportunistic name/icon resolution; public API calls run asynchronously.
    std::vector<uint32_t> items, stats, traits, specs, skills;
    for (const auto& [slot, gs] : build.gear) {
        if (gs.item_id) items.push_back(gs.item_id);
        if (gs.stat_id) stats.push_back(gs.stat_id);
        if (gs.rune_id) items.push_back(gs.rune_id);
        if (gs.sigil_id) items.push_back(gs.sigil_id);
        if (gs.sigil2_id) items.push_back(gs.sigil2_id);
    }
    if (build.relic_id) items.push_back(build.relic_id);
    if (build.rune_id) items.push_back(build.rune_id);
    for (const auto& req : build.infusion_totals) items.push_back(req.item_id);
    for (const auto& spec : received.page.specs) {
        specs.push_back(spec.id);
        for (auto id : spec.traits) traits.push_back(id);
    }
    for (auto id : received.page.skills) skills.push_back(id);
    AlterEgo::GW2API::FetchItemDetailsAsync(items);
    AlterEgo::GW2API::FetchItemStatDetailsAsync(stats);
    AlterEgo::GW2API::FetchSpecDetailsAsync(specs);
    AlterEgo::GW2API::FetchTraitDetailsAsync(traits);
    AlterEgo::GW2API::FetchSkillDetailsAsync(skills);
    AlterEgo::GW2API::FetchProfessionPaletteAsync(build.profession);
    if (build.chat_link.empty() && AlterEgo::GW2API::HasPaletteData(build.profession))
        build.chat_link = AlterEgo::GW2API::EncodeSavedBuildToChatLink(build);
    if (received.refresh) {
        using namespace AlterEgo;
        auto reject=[&](const std::string& why){g_BuildSourceRefreshError=why;if(APIDefs)APIDefs->GUI_SendAlert(why.c_str());};
        if(received.revision!=GW2API::GetBuildLibraryRevision()||LibraryDraftOpen()){
            reject("Library changed or another editor opened during download. Refresh Source again.");return;
        }
        const auto& builds=GW2API::GetSavedBuilds();
        const auto it=std::find_if(builds.begin(),builds.end(),[&](const auto& b){return b.id==received.targetId;});
        if(it==builds.end()){reject("The source Loadout no longer exists.");return;}
        const auto old=*it;
        const auto patch=ProjectSourcePage(received.page);
        SavedBuild merged;SourceRefresh::Report report;std::string error;
        if(!SourceRefresh::Apply(old,patch,merged,report,error,[&](const auto& type){return IsWeaponTwoHanded(old.profession,type);},SourceItemCompatibility)){
            reject(error);return;
        }
        if(received.revision!=GW2API::GetBuildLibraryRevision()){
            reject("Library changed during source review. Refresh Source again.");return;
        }
        if(GW2API::EditorBuildSnapshot(old)==GW2API::EditorBuildSnapshot(merged)&&!report.offerInfusions){
            if(APIDefs)APIDefs->GUI_SendAlert("No supplied source fields changed this Loadout.");return;
        }
        Browse().selectedId=old.id;AlterEgo::LibraryRuntime::Draft().buildId=old.id;AlterEgo::LibraryRuntime::Draft().isNewBuild=false;
        EnterBuildEditMode(old);
        if(!AlterEgo::LibraryRuntime::Draft().refsReady||AlterEgo::LibraryRuntime::Draft().draftRevision!=received.revision){
            AlterEgo::LibraryRuntime::Draft().mode=false;AlterEgo::LibraryRuntime::Draft().draftId.clear();reject("Source review could not open at the original revision.");return;
        }
        AlterEgo::LibraryRuntime::Draft().draft=std::move(merged);AlterEgo::LibraryRuntime::Draft().sourceRefreshDraft=true;AlterEgo::LibraryRuntime::Draft().sourceRefreshNotes=std::move(report.notes);
        AlterEgo::LibraryRuntime::Draft().sourceRefreshSkillEvidence=GW2API::EditorBuildSnapshot(AlterEgo::LibraryRuntime::Draft().draft);
        if(report.offerInfusions)AlterEgo::LibraryRuntime::Draft().sourceInfusionOffer=patch.infusions;
        MarkEditDirty();Browse().detailsFetched=false;NavigateToLibraryCollection(0);
        if(APIDefs)APIDefs->GUI_SendAlert("Source changes staged. Review the Loadout and Save or Cancel.");
    } else {
        // Optional user-provided import name overrides the page's full title.
        if (!submitted->payload.name.empty()) build.name = submitted->payload.name;
        int idx = SaveImportedBuild(std::move(build),g_LibImportError);
        if (idx >= 0) {
            SelectLoadoutAt(idx);
            NavigateToLibraryCollection(0);
            Browse().detailsFetched = false;
            CloseLibraryImport();
            if (APIDefs) APIDefs->GUI_SendAlert(
                received.page.sourceUrl.find("metabattle.com") != std::string::npos
                    ? "MetaBattle build imported." : "Snow Crows build imported.");
        }
    }
}



// Shared domain action wiring for header and context menu.
enum class SavedLoadoutAction { Copy, Compare, Edit, Rename, Duplicate, Delete };
static void ExecuteSavedLoadoutAction(SavedLoadoutAction action,
                                      const AlterEgo::SavedBuild& build) {
    const bool edit=action==SavedLoadoutAction::Edit;
    const bool naming=action==SavedLoadoutAction::Rename||action==SavedLoadoutAction::Duplicate;
    if(edit&&AlterEgo::LibraryRuntime::Draft().mode&&AlterEgo::LibraryRuntime::Draft().draftId==build.id){NavigateToLibraryCollection(0);return;}
    if(naming&&g_LibNameAction.open&&g_LibNameTarget.id==build.id&&g_LibNameAction.duplicate==(action==SavedLoadoutAction::Duplicate)){g_LibNameAction.pending=true;return;}
    if(naming&&AlterEgo::LibraryRuntime::Draft().mode&&AlterEgo::LibraryRuntime::Draft().isNewBuild&&AlterEgo::LibraryRuntime::Draft().draftId==build.id){
        if(APIDefs)APIDefs->GUI_SendAlert("Save the new Loadout before renaming or duplicating it.");return;
    }
    if((edit||naming)&&LibraryDraftOpen()){
        const auto id=build.id;
        RequestLibraryEditorSwitch([id]{return LibraryRecordExists(0,"",id);},[id,action]{
            const auto& builds=AlterEgo::GW2API::GetSavedBuilds();
            const int i=AlterEgo::RecordSelection::ById(builds,id);
            if(i>=0)ExecuteSavedLoadoutAction(action,builds[i]);
        });return;
    }
    switch (action) {
    case SavedLoadoutAction::Copy:
        CopyPortableLoadout(build.id);
        break;
    case SavedLoadoutAction::Compare:
        RequestUserNavigation(NavigationIntent::Compare(build.id));
        break;
    case SavedLoadoutAction::Edit:
        NavigateToLibraryCollection(0);
        Browse().selectedId=build.id;
        AlterEgo::LibraryRuntime::Draft().buildId = build.id;
        EnterBuildEditMode(build);
        break;
    case SavedLoadoutAction::Rename:
    case SavedLoadoutAction::Duplicate:
        if(LibraryDraftOpen()){if(APIDefs)APIDefs->GUI_SendAlert("Finish the current Library editor first.");break;}
        g_LibNameTarget={build.id,build.name,AlterEgo::GW2API::GetBuildLibraryRevision()};
        g_LibNameAction.Start(build.name,action==SavedLoadoutAction::Duplicate);
        break;
    case SavedLoadoutAction::Delete:
        if(LibraryDraftOpen()){if(APIDefs)APIDefs->GUI_SendAlert("Finish the current Library editor first.");break;}
        g_LibDeleteTarget={build.id,build.name,AlterEgo::GW2API::GetBuildLibraryRevision()};g_LibDeletePending=true;g_LibDeleteError.clear();
        break;
    }
}
static void RenderSavedLoadoutClipboardActions(const AlterEgo::SavedBuild& saved);
static void RenderSavedBuildHeader(const AlterEgo::SavedBuild& build, bool showEditButton = true) {
    const auto& display=AlterEgo::LibraryRuntime::Draft().mode&&AlterEgo::LibraryRuntime::Draft().draftId==build.id?AlterEgo::LibraryRuntime::Draft().draft:build;
    const bool editing=AlterEgo::LibraryRuntime::Draft().mode;
    namespace UI=AlterEgo::UI;
    ImVec4 profColor = GetProfessionColor(display.profession);
    {
        // Use the same qualified current context as component selectors;
        // an unsaved change must not display the original elite's emblem.
        std::optional<uint32_t> elite;
        const auto eliteSpec=SavedBuildIdentityElite(display,&elite);

        // Build header card: gold accent bar, name in profession color, sub-line with prof + mode
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 pos = ImGui::GetCursorScreenPos();
        float w = ImGui::GetContentRegionAvail().x;
        const float headerIconSz=std::min(std::max(44.f,ImGui::GetFontSize()*2.f),std::max(1.f,w*.2f));
        const float titleRowH=std::max(ImGui::GetFrameHeight(),UI::ActionButtonHeight()),modeRowH=ImGui::GetTextLineHeight();
        const float headerTextGap=3.f;
        const float gap=ImGui::GetStyle().ItemSpacing.x,vgap=ImGui::GetStyle().ItemSpacing.y;
        const auto stack=UI::HeaderActionStackSize(w-20.f);
        const bool inlineActions=showEditButton&&w>=headerIconSz+30.f+stack.x+ImGui::GetFontSize()*6.f;
        const float rightEdge=pos.x+w-10.f-(inlineActions?stack.x+gap:0.f);
        const float identityH=std::max({headerIconSz+10.f,titleRowH+modeRowH+headerTextGap+10.f,
            inlineActions?stack.y+10.f:0.f});
        const float h=identityH+(showEditButton&&!inlineActions?stack.y+vgap+5.f:0.f);
        const auto actions=[&]{
            if(UI::Button("Edit##headerBuild",ImVec2(stack.x,UI::ActionButtonHeight()),UI::ButtonRole::Compact))
                ExecuteSavedLoadoutAction(SavedLoadoutAction::Edit,build);
            if(UI::Button("Share##headerBuild",ImVec2(stack.x,UI::ActionButtonHeight()),UI::ButtonRole::Compact))
                ImGui::OpenPopup("##share_menu");
            if(ImGui::BeginPopup("##share_menu")){RenderBuildShareMenuItems(build);ImGui::EndPopup();}
        };
        const auto context=[&]{
            if(!editing&&ImGui::BeginPopupContextItem("##loadout_header_context")){
                if(UI::MenuAction("Edit",UI::MenuIcon::Edit))ExecuteSavedLoadoutAction(SavedLoadoutAction::Edit,build);
                if(UI::MenuAction("Rename",UI::MenuIcon::Rename))ExecuteSavedLoadoutAction(SavedLoadoutAction::Rename,build);
                if(UI::MenuAction("Duplicate",UI::MenuIcon::Duplicate))ExecuteSavedLoadoutAction(SavedLoadoutAction::Duplicate,build);
                ImGui::Separator();RenderSavedLoadoutClipboardActions(build);ImGui::Separator();
                if(UI::MenuAction("Compare",UI::MenuIcon::Compare))ExecuteSavedLoadoutAction(SavedLoadoutAction::Compare,build);
                ImGui::Separator();
                if(UI::MenuAction("Delete",UI::MenuIcon::Delete))ExecuteSavedLoadoutAction(SavedLoadoutAction::Delete,build);
                ImGui::EndPopup();
            }
        };
        // Gradient bg using profession color
        ImU32 left = ImGui::ColorConvertFloat4ToU32(
            ImVec4(profColor.x * 0.24f, profColor.y * 0.24f, profColor.z * 0.24f, 0.55f));
        ImU32 right = IM_COL32(0, 0, 0, 0);
        dl->AddRectFilledMultiColor(
            ImVec2(pos.x + 4, pos.y), ImVec2(pos.x + w, pos.y + h),
            left, right, right, left);
        // Gold left bar
        ImU32 barTop = IM_COL32(227, 196, 122, 255);
        ImU32 barBot = IM_COL32(140, 113, 55, 255);
        dl->AddRectFilledMultiColor(
            ImVec2(pos.x, pos.y + 2),
            ImVec2(pos.x + 3, pos.y + h - 2),
            barTop, barTop, barBot, barBot);
        // Underline
        dl->AddLine(
            ImVec2(pos.x + 4, pos.y + h),
            ImVec2(pos.x + w, pos.y + h),
            ImGui::ColorConvertFloat4ToU32(ImVec4(UI::SuccessText.x,UI::SuccessText.y,UI::SuccessText.z,0.55f)), 1.0f);

        // Class icon on the left — prefer elite-spec emblem, fall back to profession
        float iconLeft = pos.x + 10.0f;
        float iconTop = pos.y + (identityH - headerIconSz) * 0.5f;
        Texture_t* iconTex = nullptr;
        if (eliteSpec) {
            uint32_t specIconId = 2000000u + eliteSpec->id;
            iconTex = AlterEgo::IconManager::GetOrRequestIcon(specIconId,eliteSpec->profession_icon_big_url,true);
        }
        if (!iconTex || !iconTex->Resource) {
            uint32_t profIconId = GetProfessionBigIconId(build.profession);
            const auto prof = AlterEgo::GW2API::GetProfessionInfo(build.profession);
            iconTex = AlterEgo::IconManager::GetOrRequestIcon(profIconId,prof?prof->icon_big_url:"",true);
        }
        if (iconTex && iconTex->Resource) {
            dl->AddImage(iconTex->Resource,
                ImVec2(iconLeft, iconTop),
                ImVec2(iconLeft + headerIconSz, iconTop + headerIconSz),
                ImVec2(0,0), ImVec2(1,1), IM_COL32(255, 255, 255, 255));
        }

        // Title + subtitle to the right of the icon. Use elite spec name as the
        // primary identifier when present; profession name as a subtitle line.
        float textX = iconLeft + headerIconSz + 10.0f;
        // An editable name is an input frame (taller than a text line).
        // Calculate both row heights explicitly so its bottom never overlaps
        // the game-mode chips when action controls gain vertical padding.

        float textTop = pos.y + (identityH - titleRowH - modeRowH - headerTextGap) * 0.5f;

        // Title: build name (editable input while editing). Subtitle: elite spec +
        // profession + mode (mode becomes clickable chips bound to the draft).
        ImGui::SetCursorScreenPos(ImVec2(textX, textTop));
        if (editing) {
            const float nameWidth=std::max(1.f,rightEdge-textX);
            ImGui::SetNextItemWidth(nameWidth);
            ImGui::PushStyleColor(ImGuiCol_Text, profColor);
            if (AlterEgo::UI::InputText("##edit_name", AlterEgo::LibraryRuntime::Draft().name)) MarkEditDirty();
            ImGui::PopStyleColor();

        } else {
            const float nameWidth=std::max(1.f,rightEdge-textX);
            ImGui::InvisibleButton("##header_name",ImVec2(nameWidth,titleRowH));
            const auto min=ImGui::GetItemRectMin(),max=ImGui::GetItemRectMax();
            UI::DrawBoundedRowLabel(dl,min,max,ImGui::GetColorU32(profColor),build.name);
            if(ImGui::IsItemHovered())UI::DetailTooltip(build.name.c_str(),"Right-click for Loadout actions.");
            context();
        }

        ImGui::SetCursorScreenPos(ImVec2(textX, textTop + titleRowH + headerTextGap));
        std::string sub;
        if (eliteSpec) { sub = eliteSpec->name; sub += " "; }
        sub += display.profession;
        if(!elite)sub+=" / Specialization unverified";
        // Brighten the specialization/profession text. Show the read-only mode
        // in a compact high-contrast badge; editing keeps its existing chips.
        UI::DrawEllipsizedText(dl,ImVec2(textX,textTop+titleRowH+headerTextGap),
            ImVec2(std::max(textX+1.f,rightEdge),textTop+titleRowH+headerTextGap+modeRowH),
            ImGui::GetColorU32(UI::TooltipBody),sub);
        if(showEditButton){
            ImGui::SetCursorScreenPos(ImVec2(std::max(pos.x,pos.x+w-10.f-stack.x),inlineActions?pos.y+5.f:pos.y+identityH));
            // Like Characters, keep both native buttons at the right-hand X.
            ImGui::BeginGroup();
        }
        // Top-right header buttons. Editing: Save / Cancel. Otherwise: Share / Edit / Delete.
        if (showEditButton) {
            if (editing) {
                // Compare the actual editable fields and reference IDs, not sticky activity flags.
                AlterEgo::LibraryRuntime::Draft().dirty=LoadoutDraftDirty();
                const bool stale=AlterEgo::LibraryRuntime::Draft().draftRevision!=AlterEgo::GW2API::GetBuildLibraryRevision();
                const bool valid=AlterEgo::LibraryRuntime::Draft().refsReady&&!stale&&!AlterEgo::LibraryRuntime::Draft().gearDialogOpen&&!AlterEgo::LibraryRuntime::Draft().name.empty();
                const bool canSave=AlterEgo::EditorLifecycle::CanSave(valid,AlterEgo::LibraryRuntime::Draft().dirty,AlterEgo::LibraryRuntime::Draft().isNewBuild,AlterEgo::LibraryRuntime::Draft().savePending);
                const char* why=stale?"Library changed. Reopen the Loadout before saving.":AlterEgo::LibraryRuntime::Draft().gearDialogOpen?"Apply or cancel gear customization first.":!AlterEgo::LibraryRuntime::Draft().refsReady?"References unavailable.":AlterEgo::LibraryRuntime::Draft().name.empty()?"Enter a name.":"No changes to save.";
                const auto action=UI::ActionFooter("loadout_header",canSave,"Save","Cancel",UI::ButtonRole::Standard,why,AlterEgo::LibraryRuntime::Draft().savePending,nullptr,false,stack.x);
                if(action==AlterEgo::UI::EditAction::Save){
                    AlterEgo::LibraryRuntime::Draft().draft.name=AlterEgo::LibraryRuntime::Draft().name;AlterEgo::LibraryRuntime::Draft().draft.notes=AlterEgo::LibraryRuntime::Draft().notes;
                    if(AlterEgo::LibraryRuntime::Draft().draft.game_modes.empty())AlterEgo::LibraryRuntime::Draft().draft.game_modes={AlterEgo::LibraryRuntime::Draft().draft.game_mode};
                    AlterEgo::LibraryRuntime::Draft().draft.game_mode=AlterEgo::LibraryRuntime::Draft().draft.game_modes.front();
                    AlterEgo::LibraryRuntime::Draft().reviewPending=true;
                }
                if(AlterEgo::UI::DiscardRequested("Discard changes?##editcancel",
                    action==AlterEgo::UI::EditAction::Cancel,AlterEgo::LibraryRuntime::Draft().dirty||GearDraftDirty(),AlterEgo::LibraryRuntime::Draft().savePending,
                    "Unsaved Loadout and gear changes will be lost.")){
                    if(AlterEgo::LibraryRuntime::Draft().isNewBuild){
                        AlterEgo::LibraryRuntime::Draft().discardNewBuildId=build.id;AlterEgo::LibraryRuntime::Draft().discardNewBuildRevision=AlterEgo::LibraryRuntime::Draft().draftRevision;
                    }else{
                        CloseLoadoutDraft();
                    }
                }
            } else {
            actions();

            } // end else (non-edit Edit / Share stack)
            ImGui::EndGroup();
        }

        // Pending/error evidence is real content, not a mode-dependent spacer.
        ImGui::SetCursorScreenPos(ImVec2(pos.x,pos.y+h+4.f));
        if(editing){
            if(AlterEgo::LibraryRuntime::Draft().savePending)UI::ActionMessage("Working...");
            if(!AlterEgo::LibraryRuntime::Draft().error.empty())UI::ActionMessage(AlterEgo::LibraryRuntime::Draft().error.c_str(),true);
        }
        const float modeStart=ImGui::GetCursorScreenPos().y;
        const auto displayModes=build.game_modes.empty()?std::vector<AlterEgo::GameMode>{build.game_mode}:build.game_modes;
        const float modeHeight=std::max(GameModeRowsHeight(std::max(1.f,w),kGameModes),
            GameModeRowsHeight(std::max(1.f,w),displayModes));
        if(!editing){
            for(size_t m=0;m<displayModes.size();++m){
                if(m)SameLineGameMode(GameModeLabel(displayModes[m]));
                RenderBuildModeBadge(GameModeLabel(displayModes[m]));
            }
        }else{
            if(AlterEgo::LibraryRuntime::Draft().draft.game_modes.empty())AlterEgo::LibraryRuntime::Draft().draft.game_modes={AlterEgo::LibraryRuntime::Draft().draft.game_mode};
            if(RenderGameModeSelector("saved-build-edit",AlterEgo::LibraryRuntime::Draft().draft.game_modes,true)){
                AlterEgo::LibraryRuntime::Draft().draft.game_mode=AlterEgo::LibraryRuntime::Draft().draft.game_modes.front();MarkEditDirty();
            }
        }


        // Reserve the same native mode-control rows, including wrapping.
        // A content change may grow the header but merely toggling Edit does not.
        const float modeEnd=modeStart+modeHeight;
        if(ImGui::GetCursorScreenPos().y<modeEnd)
            ImGui::SetCursorScreenPos(ImVec2(pos.x,modeEnd));

    }

}


static void RenderSavedBuildPreview(const AlterEgo::SavedBuild& source) {
    RenderLoadoutComponentSelectors(source.id);
    ImGui::Spacing();
    // Same heading, row metrics and full-label hit target as Clears/Vault.
    namespace CT=AlterEgo::CompletionTheme;
    namespace GB=AlterEgo::GroupBrowse;
    ImGui::PushID("##loadout_visual_section");
    bool expanded=GB::Expanded(Browse().detailOverrides,"loadout",true);
    bool toggle=CT::CenteredSectionToggle(expanded,"Loadout");
    CT::SectionHeading("Loadout",nullptr);
    const auto heading=CT::BeginHeadingTarget("##section_heading_target");
    toggle=ImGui::IsItemClicked(ImGuiMouseButton_Left)||toggle;
    CT::EndHeadingTarget(heading);
    ImGui::PopID();
    if(toggle&&GB::Toggle(Browse().detailOverrides,"loadout")){
        expanded=GB::Expanded(Browse().detailOverrides,"loadout",true);
        SaveSession();
    }
    if(!expanded)return;
    auto build=source;
    // Try to resolve any placeholder traits (negative values from import without spec cache)
    // Safe to cast: we only mutate trait values from negative to positive
    ResolveBuildTraitPlaceholders(build);
    // Re-resolve any item/stat names that weren't available at import time
    // (e.g. API rate-limited or offline). Queues async fetches for missing IDs.
    ResolveBuildItemNames(build);
    const auto& metadataSource=AlterEgo::LibraryRuntime::Draft().mode?AlterEgo::LibraryRuntime::Draft().draft:build;
    DemandSavedGearMetadata(metadataSource);
    AlterEgo::GW2API::FetchSpecDetailsAsync({metadataSource.specializations[0].spec_id,metadataSource.specializations[1].spec_id,metadataSource.specializations[2].spec_id});
    AlterEgo::GW2API::FetchProfessionInfoAsync(metadataSource.profession);
    ImGui::Spacing();

    const auto& specSource=AlterEgo::LibraryRuntime::Draft().mode?AlterEgo::LibraryRuntime::Draft().draft:build;
    RenderSpecializationGrid(specSource.specializations,specSource.profession,AlterEgo::LibraryRuntime::Draft().mode,
        [&](int slot,uint32_t next){
            const auto previous=AlterEgo::GW2API::QualifiedEliteId(AlterEgo::LibraryRuntime::Draft().draft.profession,
                {AlterEgo::LibraryRuntime::Draft().draft.specializations[0].spec_id,AlterEgo::LibraryRuntime::Draft().draft.specializations[1].spec_id,AlterEgo::LibraryRuntime::Draft().draft.specializations[2].spec_id});
            if(AlterEgo::LibraryRuntime::Draft().draft.profession=="Revenant"){
                auto candidate=AlterEgo::LibraryRuntime::Draft().draft;
                const auto priorThird=candidate.specializations[2].spec_id;
                if(AlterEgo::SkillEdit::SetSpecialization(candidate.specializations,slot,next,
                    [](uint32_t id){const auto info=AlterEgo::GW2API::GetSpecInfo(id);return info&&info->elite;})){
                    if(AlterEgo::GW2API::ReconcileDraftStanceSpecialization(candidate,priorThird)){
                        AlterEgo::LibraryRuntime::Draft().draft=std::move(candidate);MarkEditDirty();
                    }else if(APIDefs)APIDefs->GUI_SendAlert("Stance context could not be qualified; specialization unchanged.");
                }
                return;
            }
            if(AlterEgo::SkillEdit::SetSpecialization(AlterEgo::LibraryRuntime::Draft().draft.specializations,slot,next,
                [](uint32_t id){const auto info=AlterEgo::GW2API::GetSpecInfo(id);return info&&info->elite;})){
                const auto cleared=AlterEgo::GW2API::ReconcileDraftSkillSpecialization(AlterEgo::LibraryRuntime::Draft().draft,previous,!previous,&AlterEgo::LibraryRuntime::Draft().automaticSkillPruning);
                if(cleared&&APIDefs)APIDefs->GUI_SendAlert("Incompatible skills cleared from the Loadout draft. Choose replacements.");
                MarkEditDirty();
            }
        },[&](int slot,int tier,int next){
            auto& prior=AlterEgo::LibraryRuntime::Draft().draft.specializations[slot].traits[tier];
            if(prior!=next){prior=next;MarkEditDirty();}
        },true);
    if(AlterEgo::LibraryRuntime::Draft().mode&&AlterEgo::LibraryRuntime::Draft().automaticSkillPruning.HasPending())
        AlterEgo::UI::WrappedColoredText(ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),"Some recorded skills have unverified eligibility; rechecked before Save.");

    ImGui::Spacing();
    ImGui::Separator();

    const float skillSz=ICON_SIZE;
    auto& skillSrc=AlterEgo::LibraryRuntime::Draft().mode?AlterEgo::LibraryRuntime::Draft().draft:build;
    const bool skillEditable=AlterEgo::LibraryRuntime::Draft().mode&&skillSrc.profession!="Revenant";
    if(skillSrc.profession=="Ranger"||skillSrc.profession=="Revenant"){
        const bool legend=skillSrc.profession=="Revenant";
        ImGui::Spacing();RenderSectionHeader(legend?AlterEgo::Composable::kStancesLabel:"Pets",AlterEgo::UI::SectionGold);
        auto slots=skillSrc.CompanionSlots(legend);
        const std::vector<AlterEgo::SkillEdit::EliteContext> contexts=legend?
            std::vector<AlterEgo::SkillEdit::EliteContext>{AlterEgo::GW2API::RevenantEliteContext({skillSrc.specializations[0].spec_id,skillSrc.specializations[1].spec_id,skillSrc.specializations[2].spec_id})}:
            std::vector<AlterEgo::SkillEdit::EliteContext>{};
        const bool stanceContextKnown=!legend||contexts.front().has_value();
        const auto stanceData=legend?RevenantTypedContext(skillSrc,slots):nlohmann::json::object();
        const auto ownerThird=legend?QualifiedStanceOwnerThird(
            {skillSrc.specializations[0].spec_id,skillSrc.specializations[1].spec_id,skillSrc.specializations[2].spec_id},slots):std::nullopt;
        const auto renderConfiguration=[&](size_t env,size_t position){
            const auto originalSlots=skillSrc.CompanionSlots(true);
            if(slots.values[env*2]!=originalSlots.values[env*2]||slots.values[env*2+1]!=originalSlots.values[env*2+1]){
                ImGui::TextDisabled("Requalifying configuration");return;
            }
            const auto state=RenderSavedStancePosition(stanceData,env,position,skillSz,ownerThird);
            const bool editable=AlterEgo::LibraryRuntime::Draft().mode;
            using State=AlterEgo::SkillEdit::SavedStanceBarState;
            // Evaluate the same context-qualified affordances in both modes;
            // only an editable draft can execute them.
            if(state==State::Missing||state==State::Unresolved||state==State::Current)
                RenderLoadoutConfigureStance(skillSrc,env,position,editable);
            if(state==State::Current||state==State::InactiveEvidence)
                RenderLoadoutStanceUtilityActions(skillSrc,env,position!=0,editable);
        };
        const bool aquatic=true; // same recorded/empty slot geometry in View and Edit
        if(const auto changed=RenderProfessionPairSection(legend,slots,AlterEgo::LibraryRuntime::Draft().mode&&stanceContextKnown,contexts,renderConfiguration,false,aquatic)){
            auto payload=skillSrc.CompanionPayload(legend);
            for(int i=0;i<4;++i)if(changed&(1u<<i)){
                const auto id=slots.values[i];
                AlterEgo::SkillEdit::SetCompanionPayloadSlot(payload,i,id);
                if(!legend&&i<2)AlterEgo::LibraryRuntime::Draft().draft.pets.terrestrial[i]=id;
                else if(!legend)AlterEgo::LibraryRuntime::Draft().draft.pets.aquatic[i-2]=id;
            }
            if(legend){
                if(AlterEgo::GW2API::TransitionDraftStances(AlterEgo::LibraryRuntime::Draft().draft,payload,AlterEgo::LibraryRuntime::Draft().draft.specializations[2].spec_id))MarkEditDirty();
                else if(APIDefs)APIDefs->GUI_SendAlert("Stance context could not be preserved; draft unchanged.");
            }else{AlterEgo::LibraryRuntime::Draft().draft.pets_recorded=true;AlterEgo::LibraryRuntime::Draft().draft.pets_source_slots=std::move(payload);MarkEditDirty();}
        }
        if(legend)RenderRevenantContextWarnings(RevenantTypedContext(skillSrc,slots));
    }

    if(skillSrc.profession!="Revenant"){
        RenderSkillSectionHeader(false);
        RenderBuildSkillRow(skillSrc,skillSz,skillEditable);
        RenderSkillSectionHeader(true);
        RenderBuildSkillRow(skillSrc,skillSz,skillEditable,true);
    }

    ImGui::Spacing();
    ImGui::Spacing();

    // Shared equipment layout begins with Weapons and their derived reference.
    if(AlterEgo::LibraryRuntime::Draft().gearDialogOpen)ImGui::TextDisabled("Select another slot to switch customization; other equipment edits remain locked.");
    RenderBuildGearPanel(AlterEgo::LibraryRuntime::Draft().mode ? AlterEgo::LibraryRuntime::Draft().draft : build,AlterEgo::LibraryRuntime::Draft().mode&&AlterEgo::LibraryRuntime::Draft().refsReady&&!AlterEgo::LibraryRuntime::Draft().gearDialogOpen&&
        AlterEgo::GetInfusionMode(AlterEgo::LibraryRuntime::Draft().draft)!=AlterEgo::InfusionMode::Conflict);

    // One shared footer for Saved and Edit; notes always follow infusion totals.
    const auto& snapshot = AlterEgo::LibraryRuntime::Draft().mode ? AlterEgo::LibraryRuntime::Draft().draft : build;
    RenderSavedInfusionMode(snapshot,
        AlterEgo::LibraryRuntime::Draft().mode&&AlterEgo::LibraryRuntime::Draft().refsReady&&!AlterEgo::LibraryRuntime::Draft().gearDialogOpen ? &AlterEgo::LibraryRuntime::Draft().draft : nullptr,
        {AlterEgo::LibraryRuntime::Draft().infusionSlotDraft,AlterEgo::LibraryRuntime::Draft().infusionTotalsDraft,MarkEditDirty});
    ImGui::Spacing();
    // The same native notes region in both modes. Read-only remains
    // selectable/copyable without acquiring draft ownership.
    ImGui::TextUnformatted("Notes");
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
    const bool editNotes=AlterEgo::LibraryRuntime::Draft().mode;
    auto& notes=editNotes?AlterEgo::LibraryRuntime::Draft().notes:build.notes;
    if(AlterEgo::UI::InputTextMultiline("##edit_notes",notes,ImVec2(0,AlterEgo::UI::MultilineHeight(50.f,2)),
        editNotes?0:ImGuiInputTextFlags_ReadOnly)&&editNotes)MarkEditDirty();
    if(editNotes&&ImGui::IsItemDeactivatedAfterEdit())MarkEditDirty();

}

static void RenderSavedLoadoutClipboardActions(const AlterEgo::SavedBuild& saved){
    using namespace AlterEgo::UI;
    CopyNameMenuItem(saved.name,"Copy Name",true);
    std::string failure;
    const auto link=ResolveSavedBuildLink(saved,&failure);
    RenderBuildLinkCopy(link,failure,"Copy Build Chat Link");
    if(MenuAction("Copy Portable Loadout",MenuIcon::Copy))ExecuteSavedLoadoutAction(SavedLoadoutAction::Copy,saved);
    if(BeginActionMenu("Share",MenuIcon::Share)){RenderBuildShareMenuItems(saved);ImGui::EndMenu();}
}
void SavedLoadoutSelectorActions(const AlterEgo::SavedBuild& saved, const AlterEgo::Character* ch, bool separateNavigation){
    using namespace AlterEgo::UI;
    RenderSavedLoadoutClipboardActions(saved);
    if(separateNavigation)ImGui::Separator();
    if(MenuAction("Compare",MenuIcon::Compare)){
        if(ch)NavigateToCharacterLoadoutCompare(*ch,saved);else ExecuteSavedLoadoutAction(SavedLoadoutAction::Compare,saved);
    }
    if(MenuAction("Open in Library",MenuIcon::Open)){
        RequestLibraryRecord(0,saved.id);
    }
}


static void RenderLoadoutNameEditor(){
    if(!g_LibNameTarget.id.empty()){
        using API=AlterEgo::GW2API;
        const bool valid=g_LibNameTarget.Current(API::GetBuildLibraryRevision())&&
            AlterEgo::RecordSelection::ById(API::GetSavedBuilds(),g_LibNameTarget.id)>=0;
        AlterEgo::UI::RenderNameAction("Name Loadout##loadout_name_action",g_LibNameAction,valid,
            g_LibNameAction.duplicate?"Create a separate Loadout with the same component, Equipment Set and Fashion references.":"Only the name will change.",
            [&](const std::string& name,bool duplicate){
                std::string savedId;
                const bool ok=duplicate?API::DuplicateSavedLoadout(g_LibNameTarget.id,name,g_LibNameTarget.revision,&savedId):
                    API::RenameSavedLoadout(g_LibNameTarget.id,name,g_LibNameTarget.revision);
                if(ok){
                    if(duplicate){Browse().selectedId=savedId;Browse().revealId=savedId;NavigateToLibraryCollection(0);}
                    Browse().detailsFetched=false;AlterEgo::LibraryRuntime::Draft().draftId.clear();g_LibNameTarget={};
                }
                return ok;
            });
        if(!g_LibNameAction.open)g_LibNameTarget={};
    }
}
bool OtherLibraryEditorOpen(){
    return FashionController().view.dialog||FashionController().CreationOpen()||FashionController().NameEditorOpen()||ComposableEditorOpen()||!g_LibNameTarget.id.empty()||g_SaveLibDialogOpen||g_NewBuildDialogOpen||g_LibShowImport;
}
bool LibraryDraftOpen(){
    return AlterEgo::LibraryRuntime::Draft().mode||AlterEgo::LibraryRuntime::Draft().gearDialogOpen||OtherLibraryEditorOpen();
}

void RenderLibraryImportDialog() {
    if(!g_LibShowImport)return;
    using namespace AlterEgo::UI;
    ContentSizedWindow(std::max(ImGui::CalcTextSize("Build, wardrobe chat link, or URL").x+4.f*ImGui::GetStyle().WindowPadding.x,
        std::max(ActionPairWidth("Import","Cancel")+4.f*ImGui::GetStyle().WindowPadding.x,ImGui::GetFontSize()*25.f)));
    g_LibImportFocus.ApplyBeforeBegin();
    bool windowOpen=true;
    if(BeginEditorWindow("Import to Library##lib",&windowOpen,ImGuiWindowFlags_AlwaysAutoResize)){
        const auto beforeInput=ImportFormSnapshot();
        ImGui::TextUnformatted("Build, wardrobe chat link, or URL");
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
        AlterEgo::UI::InputTextMultiline("##import_link", g_LibImportBuf,
            sizeof(g_LibImportBuf), ImVec2(-1.0f, AlterEgo::UI::MultilineHeight(75.f,4)));
        if (g_LibImportBuf[0] == '\0') {
            // ImGui 1.80 has no InputTextMultilineWithHint. Draw the hint on
            // top of the *empty* multiline input, with the normal disabled-text
            // color and font; the native input remains the only hit target.
            const ImVec2 from = ImGui::GetItemRectMin();
            const ImVec2 to = ImGui::GetItemRectMax();
            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->PushClipRect(from, to, true);
            const ImVec2 pad = ImGui::GetStyle().FramePadding;
            dl->AddText(ImVec2(from.x + pad.x + 2.0f, from.y + pad.y + 1.0f),
                ImGui::GetColorU32(ImGuiCol_TextDisabled),
                AlterEgo::BuildRelay::ImportHint());
            dl->PopClipRect();
        }

        ImGui::TextUnformatted(AlterEgo::BuildRelay::ImportNameLabel());
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
        AlterEgo::UI::InputText("##import_name", g_LibImportName, sizeof(g_LibImportName));
        const std::string importInput(g_LibImportBuf);
        const bool sourceUrl = importInput.find("://") != std::string::npos;
        const bool wardrobe = AlterEgo::ChatLink::DetectType(importInput) == AlterEgo::LINK_WARDROBE_TMPL;
        if (!sourceUrl && !wardrobe) {
            ImGui::TextUnformatted("Game modes");
            RenderGameModeSelector("import-modes", g_LibImportModes,true);
        }
        ImGui::Spacing();
        ImGui::TextDisabled("Chat: %s (optional)",
            ChatAddonConnected() ? "Connected" : "Not detected");
        if (ImGui::IsItemHovered())
            AlterEgo::UI::Hint("Events: Chat integration is optional. Install it from the Nexus addon library to import links shared in GW2 chat.");

        // Any edit invalidates the outstanding submission, even if the
        // user later returns to identical input in this editor.
        const auto current=ImportFormSnapshot();
        if(!(beforeInput==current)){
            if(g_LibPaletteSubmission||(g_LibSourceSubmission&&g_LibSourceSubmission->generation==g_LibImportGeneration)){
                ClearPaletteRetry();
                if(g_LibSourceSubmission&&g_LibSourceSubmission->generation==g_LibImportGeneration)g_LibSourceSubmission.reset();
                g_LibImportError="Input changed. Submit again when ready.";
            }
        }
        if(g_BuildSourceBusy)ImGui::TextDisabled("Build source download in progress...");
        else if(g_LibPaletteSubmission)ImGui::TextDisabled("Waiting for profession data...");
        const auto action=SaveCancel("library_import",!g_BuildSourceBusy&&!current.input.empty(),"Import",
            g_BuildSourceBusy?"Wait for the current download.":"Enter a link or URL.",false,g_LibImportError.c_str());
        const bool closing=!windowOpen||action==EditAction::Cancel||EditorEscape();
        const bool modal=ImGui::GetTopMostPopupModal()!=nullptr;
        const bool autoRetry=!closing&&!modal&&!g_BuildSourceBusy&&g_LibPaletteSubmission&&
            g_LibPaletteSubmission->Current(g_LibImportGeneration,current,g_LibShowImport)&&
            AlterEgo::GW2API::HasPaletteData(g_LibImportPendingProfession);
        if(!closing&&!modal&&(action==EditAction::Save||autoRetry)&&!g_BuildSourceBusy){
            const auto submitted=autoRetry?g_LibPaletteSubmission->payload:current;
            ClearPaletteRetry();
            const auto& input=submitted.input;
            const auto& name=submitted.name;
            if (input.empty()) {
                g_LibImportError = AlterEgo::BuildRelay::EmptyImportError();
            } else if (input.find("://") != std::string::npos) {
                std::string url = AlterEgo::SnowCrows::NormalizeUrl(input);
                if (url.empty()) url = AlterEgo::MetaBattle::NormalizeUrl(input);
                if (url.empty())
                    g_LibImportError = "Use a Snow Crows or MetaBattle build-page URL.";
                else {
                    FetchBuildSource(url);
                    g_LibImportError.clear();
                }
            } else if (AlterEgo::ChatLink::DetectType(input) == AlterEgo::LINK_WARDROBE_TMPL) {
                // The successor Fashion draft acquires the common editor
                // guard only after the import form releases its ownership.
                g_LibShowImport=false;
                if(FashionController().StartFashionImport(input,name)){
                    CloseLibraryImport();NavigateToLibraryCollection(1);
                }else{
                    g_LibShowImport=true;
                    g_LibImportError="Invalid or truncated Wardrobe Template chat link, or another editor is open.";
                }
            } else {
                // Try shared build format (AE2, relay code, or chat link)
                AlterEgo::SavedBuild sharedBuild;
                std::string sharedError;
                if (ImportSharedBuild(input, sharedBuild, sharedError)) {
                    // If the user entered a name, honour it (AE2/relay imports
                    // fall back to the profession as a placeholder otherwise).
                    if (!name.empty()) sharedBuild.name = name;
                    sharedBuild.game_modes = submitted.modes;
                    sharedBuild.game_mode = submitted.modes.front();
                    int newIdx = SaveImportedBuild(std::move(sharedBuild),g_LibImportError);
                    if(newIdx>=0){
                        CloseLibraryImport();
                        SelectLoadoutAt(newIdx); NavigateToLibraryCollection(0);
                        Browse().detailsFetched = false;
                        if (APIDefs) APIDefs->GUI_SendAlert("Shared build imported!");
                    }
                } else if (!sharedError.empty()) {
                    // Shared format detected but failed. If the failure is just
                    // that the palette is still loading, arm an auto-retry so
                    // the import happens once the data arrives.
                    if (sharedError.rfind("Loading ", 0) == 0) {
                        // Extract profession from "Loading <Prof> skill data..."
                        size_t end = sharedError.find(' ', 8);
                        if (end != std::string::npos) {
                            g_LibImportPendingProfession = sharedError.substr(8, end - 8);
                            g_LibPaletteSubmission=ImportSubmission{g_LibImportGeneration,submitted};
                        }
                    }
                    g_LibImportError = sharedError;
                } else {
                    // Not a shared format — try as chat link
                    if (name.empty()) {
                        g_LibImportError = "Enter a build name (required for chat links).";
                    } else {
                        auto linkType = AlterEgo::ChatLink::DetectType(input);
                        if (linkType != AlterEgo::LINK_BUILD) {
                            g_LibImportError = "Not a recognized build or wardrobe format.";
                        } else {
                            AlterEgo::DecodedBuildLink raw;
                            if (!AlterEgo::ChatLink::DecodeBuild(input, raw)) {
                                g_LibImportError = "Failed to decode build link.";
                            } else {
                                std::string prof = ProfessionFromCode(raw.profession);
                                if (prof == "Unknown") {
                                    g_LibImportError = "Unknown profession in link.";
                                } else if (!AlterEgo::GW2API::HasPaletteData(prof)) {
                                    AlterEgo::GW2API::FetchProfessionPaletteAsync(prof,true);
                                    g_LibImportError = "Loading " + prof + " skill data... try again in a moment.";
                                } else {
                                    AlterEgo::SavedBuild build;
                                    if (DecodeBuildLink(input, name,
                                            submitted.modes.front(), build)) {
                                        build.game_modes = submitted.modes;
                                        int newIdx = SaveImportedBuild(std::move(build),g_LibImportError);
                                        if(newIdx>=0){
                                            CloseLibraryImport();
                                            SelectLoadoutAt(newIdx); NavigateToLibraryCollection(0);
                                            Browse().detailsFetched = false;
                                            if (APIDefs) APIDefs->GUI_SendAlert("Build imported!");
                                        }
                                    } else {
                                        g_LibImportError = "Failed to decode build.";
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        if(g_LibShowImport&&DiscardRequested("Discard import input?",closing,ImportDraftDirty()))
            CloseLibraryImport();
    }
    ImGui::End();
}

static void LoadoutCreationMenu(){
    using namespace AlterEgo::UI;
    const bool ready=!LibraryDraftOpen();
    if(MenuAction("New",MenuIcon::New)){
        OpenNewBuildDialog();
    }
    if(MenuAction("Paste",MenuIcon::Paste,ready,"Finish the current Library editor first."))PastePortableLoadout();
}
static void RenderBuildLibrary(uint64_t visit,const std::vector<SavedBuild>& builds,BrowseState& browse,bool early=false,bool referenceFailed=false) {
    const auto persistSession=[&]{if(!early)SaveSession();};
    const auto persistSettings=[&]{if(!early)SaveSettings();};

    // Left panel: build list, Right panel: preview
    const AlterEgo::UI::SplitPanel split(browse.loadoutWidth,220.f);

    // Defer drag operations until neither pane holds a reference to a build.
    std::string pendingGroup, pendingGroupTarget;
    std::string pendingItemId, pendingItemTarget;
    bool pendingGroupAfter = false, pendingItemAfter = false;
    bool selectedMatches=false;
    AlterEgo::UI::BeginAnchoredListPane("LibList", ImVec2(split.left, 0));
    {
        AlterEgo::UI::SearchToolbar("loadouts", "Search loadouts...", browse.search,
            [&] {
                AlterEgo::UI::FilterChips chips;
                for(const auto& mode:browse.modes)
                    chips.push_back({"mode:"+mode,mode,[&,mode]{browse.modes.erase(mode);persistSession();}});
                return chips;
            },
            [&] {
                std::vector<std::pair<std::string,std::string>> options;
                for(const auto& mode:AlterEgo::LibraryFilter::Modes())options.emplace_back(mode,mode);
                if(AlterEgo::UI::MultiFilterChoice("Game mode",browse.modes,options))persistSession();
            },
            [&] {browse.modes.clear();persistSession();});
        ImGui::Separator();
        AlterEgo::UI::BeginAnchoredListResults();

        if (builds.empty()) {
            ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f),
                early?"No saved Loadouts.":"No saved Loadouts.\nUse Library > New or\nImport from Link / URL\nto add one.");
        }
        // Cache group membership only; all existing row/heading hit targets
        // and deferred reorder operations are still submitted exactly as before.
        auto searchWords=AlterEgo::Search::Words(browse.search);
        const auto matchesSearch=[&](const auto& b){
            if(searchWords.empty())return true;
            std::vector<std::string> fields{b.name,b.profession};
            if(!early)for(const auto& specialization:b.specializations){
                const auto info=AlterEgo::GW2API::GetSpecInfo(specialization.spec_id);
                if(info)fields.push_back(info->name);
            }
            return AlterEgo::Search::MatchesFields(searchWords,fields);
        };
        // Explicit open/create/duplicate reveals the selected record, but
        // Back/Forward restores the captured scroll and filters instead.
        const auto revealId=browse.revealId;
        if(!revealId.empty()&&revealId==browse.selectedId){
            const auto index=AlterEgo::RecordSelection::ById(builds,revealId);
            if(index>=0){
                const auto& target=builds[index];
                bool changed=AlterEgo::GroupBrowse::Reveal(browse.collapsedProfessions,target.profession,true);
                if(!GameModeMatchesFilter(target,browse.modes)){browse.modes.clear();changed=true;}
                if(!matchesSearch(target)){browse.search[0]='\0';searchWords.clear();}
                if(changed)persistSession();
            }
        }
        const bool searching=!searchWords.empty();
        using Key=std::tuple<bool,uint64_t,uint64_t,uint64_t,std::vector<std::string>,std::set<std::string>>;
        static AlterEgo::ComponentBrowse::Preparation<Key,AlterEgo::ComponentBrowse::LoadoutRows> preparation;
        const Key key{early,visit,AlterEgo::GW2API::GetBuildLibraryRevision(),
            !early&&searching?AlterEgo::GW2API::GetSpecializationNameRevision():0,searchWords,browse.modes};
        preparation.Update(key,[&]{
            return AlterEgo::ComponentBrowse::PrepareLoadouts(builds,
                [&](const auto& b){return GameModeMatchesFilter(b,browse.modes);},matchesSearch);
        });
        const auto& prepared=preparation.Get();
        const auto& groups=prepared.groups;
        selectedMatches=prepared.visibleIds.count(browse.selectedId)!=0;

        bool anyGroupDrawn = false;
        for (const auto& group : groups) {
            if (group.visible.empty()) continue;
            const std::string& profession = group.profession;
            ImGui::PushID(profession.c_str());
            if (anyGroupDrawn) ImGui::Spacing();
            anyGroupDrawn = true;
            const bool expanded = AlterEgo::GroupBrowse::Expanded(browse.collapsedProfessions,profession,true,searching);

            // No sidebar font override: same heading scale, disclosure chevron,
            // and vertical metrics as Vault and Clears.
            if (AlterEgo::CompletionTheme::CenteredSectionToggle(
                    expanded, profession.c_str()) && AlterEgo::GroupBrowse::Toggle(browse.collapsedProfessions,profession,searching)) persistSession();
            const std::string displayName =
                profession == "Necromancer" ? "Necro" : profession;
            const std::string count = std::to_string(group.visible.size());
            const uint32_t iconId = early?0:GetProfessionIconId(profession);
            const char* iconUrl = early?nullptr:GetProfessionIconUrl(profession);
            if (!early&&iconId && !iconUrl)
                AlterEgo::GW2API::FetchProfessionInfoAsync(profession);
            Texture_t* tex = early?nullptr:AlterEgo::IconManager::GetOrRequestIcon(iconId,iconUrl?iconUrl:"",true);
            AlterEgo::CompletionTheme::SectionHeading(displayName.c_str(), nullptr,
                count.c_str(), AlterEgo::CompletionTheme::kAvailableText,
                tex && tex->Resource ? tex->Resource : nullptr, 18.0f);

            // SectionHeading lays out the real row. This overlay makes the
            // title draggable while leaving the disclosure chevron fully clickable.
            const auto heading=AlterEgo::CompletionTheme::BeginHeadingTarget("##moveProfession");
            const auto headerMin=heading.min,headerMax=heading.max;
            if (!early&&ImGui::IsItemHovered())
                ImGui::SetTooltip("Drag to reorder %s and all its builds. Right-click to create a build.",
                    profession.c_str());
            if (!early && ImGui::BeginPopupContextItem("##profession_actions")) {
                if (AlterEgo::UI::MenuAction("New",AlterEgo::UI::MenuIcon::New)){
                    if(LibraryDraftOpen())RequestLibraryEditorSwitch([]{return true;},[profession]{g_NewBuildProfessionPending=profession;});
                    else g_NewBuildProfessionPending=profession;
                }
                ImGui::Separator();
                AlterEgo::UI::ExpansionActions(false,!searching,[&](bool open){
                    if(AlterEgo::GroupBrowse::SetExpanded(browse.collapsedProfessions,profession,true,open))persistSession();
                });
                ImGui::EndPopup();
            }
            if (!early&&!AlterEgo::LibraryRuntime::Draft().mode && ImGui::BeginDragDropSource(ImGuiDragDropFlags_None)) {
                ImGui::SetDragDropPayload("AE_BUILD_GROUP",
                    profession.c_str(), profession.size()+1);
                ImGui::Text("Move %s (%d builds)", profession.c_str(), group.total);
                ImGui::EndDragDropSource();
            }
            if (!early&&!AlterEgo::LibraryRuntime::Draft().mode && ImGui::BeginDragDropTarget()) {
                const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(
                    "AE_BUILD_GROUP", ImGuiDragDropFlags_AcceptBeforeDelivery |
                                      ImGuiDragDropFlags_AcceptNoDrawDefaultRect);
                if (payload && payload->Data && payload->DataSize > 0) {
                    const std::string moved(static_cast<const char*>(payload->Data));
                    if (moved != profession) {
                        const bool after = ImGui::GetMousePos().y >=
                            (headerMin.y+headerMax.y)*0.5f;
                        const float y = after ? headerMax.y : headerMin.y;
                        ImGui::GetWindowDrawList()->AddLine(
                            ImVec2(headerMin.x,y), ImVec2(headerMax.x,y),
                            IM_COL32(100,180,255,240), 2.0f);
                        if (payload->IsDelivery()) {
                            pendingGroup = moved;
                            pendingGroupTarget = profession;
                            pendingGroupAfter = after;
                        }
                    }
                }
                ImGui::EndDragDropTarget();
            }
            AlterEgo::CompletionTheme::EndHeadingTarget(heading);
            if (!expanded) { ImGui::PopID(); continue; }

            for (const int i : group.visible) {
                const auto& b = builds[i];
            ImGui::PushID(b.id.c_str());
            bool selected=(browse.selectedId==b.id);
            ImVec4 bProfColor = GetProfessionColor(b.profession);

            // ===== Compact row card =====
            const char* mode = GameModeLabel(b.game_mode);
            const int extraModes = b.game_modes.size() > 1 ? (int)b.game_modes.size() - 1 : 0;
            const std::string modeText = extraModes ? std::string(mode) + " +" + std::to_string(extraModes) : std::string(mode);
            const auto chipSize=AlterEgo::UI::TextBadgeSize(modeText.c_str(),ImVec2(6.f,2.f));
            ImVec2 cmin=ImGui::GetCursorScreenPos();
            const float availW=std::max(1.f,ImGui::GetContentRegionAvail().x);
            const auto rowLayout=AlterEgo::UI::MeasureRowBadges(availW,30.f,34.f,8.f,
                std::max(48.f,ImGui::GetFontSize()*3.f),chipSize,ImVec2(0,0),18.f,3.f,8.f);
            const float rowH=rowLayout.height;
            ImVec2 cmax(cmin.x + availW, cmin.y + rowH);

            ImGui::InvisibleButton("##buildrow", ImVec2(availW, rowH));
            if(selected&&AlterEgo::GroupBrowse::ConsumeReveal(browse.revealId,b.id))ImGui::SetScrollHereY(.5f);
            bool hovered = ImGui::IsItemHovered();
            bool clicked = ImGui::IsItemClicked()||ImGui::IsItemClicked(ImGuiMouseButton_Right);

            ImDrawList* dl = ImGui::GetWindowDrawList();

            // Background
            if (selected) {
                dl->AddRectFilled(cmin, cmax, IM_COL32(80, 64, 28, 70), 3.0f);
            } else if (hovered) {
                dl->AddRectFilled(cmin, cmax, IM_COL32(255, 255, 255, 18), 3.0f);
            }
            // Selection outline
            if (selected) {
                dl->AddRect(cmin, cmax, IM_COL32(232, 196, 122, 180), 3.0f, 0, 1.0f);
            }

            // Profession-coloured 2px left accent
            ImU32 accentCol = ImGui::ColorConvertFloat4ToU32(
                ImVec4(bProfColor.x, bProfColor.y, bProfColor.z,
                    selected ? 1.0f : (hovered ? 0.8f : 0.55f)));
            dl->AddRectFilled(ImVec2(cmin.x, cmin.y + 2),
                              ImVec2(cmin.x + 2, cmax.y - 2), accentCol);

            // Same qualified saved identity as header and Compare.
            const auto eliteSpec=early?std::shared_ptr<const SpecializationInfo>{}:SavedBuildIdentityElite(b);
            const uint32_t eliteSpecId=eliteSpec?eliteSpec->id:0;
            // If we have a spec id but no info yet, kick off a fetch so we can
            // tell whether it's elite next frame.
            if(!early){
                std::vector<uint32_t> toFetch;
                for (int s = 0; s < 3; s++) {
                    uint32_t sid = b.specializations[s].spec_id;
                    if (sid && !AlterEgo::GW2API::GetSpecInfo(sid)) toFetch.push_back(sid);
                }
                if (!toFetch.empty()) AlterEgo::GW2API::FetchSpecDetailsAsync(toFetch);
            }

            // Icon (18px), priority-loaded. Prefer the elite spec's emblem
            // when present; fall back to the profession icon.
            const float iconSz = 18.0f;
            float iconX = cmin.x + 8.0f;
            float iconY=cmin.y+(rowLayout.titleHeight-iconSz)*.5f;
            Texture_t* iconTex = nullptr;
            if (eliteSpecId) {
                uint32_t specIconId = 2000000u + eliteSpecId;
                iconTex = AlterEgo::IconManager::GetOrRequestIcon(specIconId,eliteSpec?eliteSpec->profession_icon_big_url:"",true);
            }
            if (!early&&(!iconTex || !iconTex->Resource)) {
                uint32_t profIconId = GetProfessionBigIconId(b.profession);
                const auto prof = AlterEgo::GW2API::GetProfessionInfo(b.profession);
                iconTex = AlterEgo::IconManager::GetOrRequestIcon(profIconId,prof?prof->icon_big_url:"",true);
            }
            if (iconTex && iconTex->Resource) {
                dl->AddImage(iconTex->Resource,
                    ImVec2(iconX, iconY), ImVec2(iconX + iconSz, iconY + iconSz),
                    ImVec2(0,0), ImVec2(1,1),
                    selected ? IM_COL32(255, 255, 255, 255) : IM_COL32(220, 220, 220, 220));
            } else {
                // Fallback: profession-coloured tile with a dim ring
                dl->AddRectFilled(ImVec2(iconX, iconY), ImVec2(iconX + iconSz, iconY + iconSz),
                    ImGui::ColorConvertFloat4ToU32(ImVec4(bProfColor.x * 0.25f, bProfColor.y * 0.25f, bProfColor.z * 0.25f, 0.7f)), 2.0f);
                dl->AddRect(ImVec2(iconX, iconY), ImVec2(iconX + iconSz, iconY + iconSz),
                    accentCol, 2.0f, 0, 1.0f);
            }

            // Game-mode chip (right side), measured before submitting the row.
            ImU32 chipFg, chipBg, chipBorder;
            switch (b.game_mode) {
                case AlterEgo::GameMode::PvE:
                    chipFg = IM_COL32(160, 220, 170, 255);
                    chipBg = IM_COL32(40, 70, 45, 200);
                    chipBorder = IM_COL32(120, 200, 130, 200);
                    break;
                case AlterEgo::GameMode::WvW:
                    chipFg = IM_COL32(230, 160, 160, 255);
                    chipBg = IM_COL32(70, 30, 30, 200);
                    chipBorder = IM_COL32(200, 110, 110, 200);
                    break;
                case AlterEgo::GameMode::PvP:
                    chipFg = IM_COL32(240, 220, 130, 255);
                    chipBg = IM_COL32(70, 60, 18, 200);
                    chipBorder = IM_COL32(220, 190, 90, 200);
                    break;
                case AlterEgo::GameMode::Raid:
                    chipFg = IM_COL32(232, 196, 122, 255);
                    chipBg = IM_COL32(60, 44, 18, 200);
                    chipBorder = IM_COL32(200, 160, 90, 200);
                    break;
                case AlterEgo::GameMode::Fractal:
                    chipFg = IM_COL32(140, 220, 240, 255);
                    chipBg = IM_COL32(20, 60, 75, 200);
                    chipBorder = IM_COL32(100, 180, 220, 200);
                    break;
                default:
                    chipFg = IM_COL32(190, 180, 160, 230);
                    chipBg = IM_COL32(40, 40, 44, 180);
                    chipBorder = IM_COL32(120, 110, 90, 170);
                    break;
            }
            const float chipPadX=6.f;
            const float chipW=std::min(chipSize.x,std::max(0.f,availW-16.f));
            const float chipH=chipSize.y;
            ImVec2 chipMin(cmax.x-8.f-chipW,cmin.y+rowLayout.firstBadgeY-chipH*.5f);
            ImVec2 chipMax(chipMin.x + chipW, chipMin.y + chipH);
            dl->AddRectFilled(chipMin, chipMax, chipBg, 3.0f);
            dl->AddRect(chipMin, chipMax, chipBorder, 3.0f, 0, 1.0f);
            AlterEgo::UI::DrawBoundedRowLabel(dl,ImVec2(chipMin.x+chipPadX,chipMin.y),
                ImVec2(chipMax.x-chipPadX,chipMax.y),chipFg,modeText);

            // Build name (clipped between icon and chip)
            float nameX = iconX + iconSz + 8.0f;
            const float nameEndX=cmin.x+rowLayout.titleRight;
            ImU32 nameCol = selected ? IM_COL32(245, 220, 150, 255)
                          : hovered  ? IM_COL32(245, 240, 220, 255)
                                     : IM_COL32(225, 220, 205, 255);
            const bool nameOverflowed=AlterEgo::UI::DrawBoundedRowLabel(dl,
                ImVec2(nameX,cmin.y),ImVec2(nameEndX,cmin.y+rowLayout.titleHeight),nameCol,b.name);

            // Hover tooltip: full name (if clipped) + elite spec (if any)
            if (hovered) {
                bool hasSpec = eliteSpec && !eliteSpec->name.empty();
                if (nameOverflowed || hasSpec || chipW<chipSize.x) {
                    ImGui::BeginTooltip();
                    ImGui::TextUnformatted(b.name.c_str());
                    if(chipW<chipSize.x)ImGui::TextUnformatted(modeText.c_str());
                    if (hasSpec) {
                        ImGui::TextColored(ImVec4(bProfColor.x, bProfColor.y, bProfColor.z, 1.0f),
                            "%s %s", eliteSpec->name.c_str(), b.profession.c_str());
                    } else {
                        ImGui::TextColored(ImVec4(bProfColor.x, bProfColor.y, bProfColor.z, 1.0f),
                            "%s", b.profession.c_str());
                    }
                    ImGui::EndTooltip();
                }
            }

            if (clicked && (early||!AlterEgo::LibraryRuntime::Draft().mode)) {
                if(!early)MarkNavigation();
                browse.selectedId=b.id;selectedMatches=true;
                browse.detailsFetched = false;
            }
            if (!early && ImGui::BeginPopupContextItem("##build_actions")) {
                using namespace AlterEgo::UI;
                LoadoutCreationMenu();ImGui::Separator();
                if(MenuAction("Edit",MenuIcon::Edit))ExecuteSavedLoadoutAction(SavedLoadoutAction::Edit,b);
                if(MenuAction("Rename",MenuIcon::Rename))ExecuteSavedLoadoutAction(SavedLoadoutAction::Rename,b);
                if(MenuAction("Duplicate",MenuIcon::Duplicate))ExecuteSavedLoadoutAction(SavedLoadoutAction::Duplicate,b);
                ImGui::Separator();RenderSavedLoadoutClipboardActions(b);
                ImGui::Separator();
                if(MenuAction("Compare",MenuIcon::Compare))ExecuteSavedLoadoutAction(SavedLoadoutAction::Compare,b);
                ImGui::Separator();
                if(MenuAction("Delete",MenuIcon::Delete))ExecuteSavedLoadoutAction(SavedLoadoutAction::Delete,b);
                ImGui::EndPopup();
            }

            // Drag an item within its own profession only. A completed drop
            // is applied after the preview pane finishes drawing.
            if (!early&&!AlterEgo::LibraryRuntime::Draft().mode && ImGui::BeginDragDropSource(ImGuiDragDropFlags_None)) {
                ImGui::SetDragDropPayload("AE_BUILD_ITEM", b.id.c_str(), b.id.size() + 1);
                ImGui::Text("%s", b.name.c_str());
                ImGui::EndDragDropSource();
            }
            if (!early&&!AlterEgo::LibraryRuntime::Draft().mode && ImGui::BeginDragDropTarget()) {
                const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(
                    "AE_BUILD_ITEM", ImGuiDragDropFlags_AcceptBeforeDelivery |
                                     ImGuiDragDropFlags_AcceptNoDrawDefaultRect);
                if (payload && payload->Data && payload->DataSize > 0) {
                    const std::string movedId(static_cast<const char*>(payload->Data));
                    const auto dragged = std::find_if(builds.begin(), builds.end(),
                        [&](const AlterEgo::SavedBuild& item) { return item.id == movedId; });
                    if (movedId != b.id && dragged != builds.end() &&
                        dragged->profession == b.profession) {
                        const bool after = ImGui::GetMousePos().y >= (cmin.y+cmax.y)*0.5f;
                        const float y = after ? cmax.y : cmin.y;
                        dl->AddLine(ImVec2(cmin.x, y), ImVec2(cmax.x, y),
                            IM_COL32(100, 180, 255, 240), 2.0f);
                        if (payload->IsDelivery()) {
                            pendingItemId = movedId;
                            pendingItemTarget = b.id;
                            pendingItemAfter = after;
                        }
                    }
                }
                ImGui::EndDragDropTarget();
            }


            ImGui::PopID();
            } // within the profession
            ImGui::PopID();
        } // profession groups
        if(browse.revealId==revealId)browse.revealId.clear();
        if (!early&&!AlterEgo::LibraryRuntime::Draft().mode&&ImGui::BeginPopupContextWindow("##loadout_empty_actions",
                ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems)) {
            LoadoutCreationMenu();ImGui::Separator();
            AlterEgo::UI::ExpansionActions(true,!searching,[&](bool open){
                bool changed=false;
                for(const auto& group:groups)if(!group.visible.empty())
                    changed=AlterEgo::GroupBrowse::SetExpanded(browse.collapsedProfessions,group.profession,true,open)||changed;
                if(changed)persistSession();
            });
            ImGui::EndPopup();
        }
    }

    ImGui::EndChild(); // results
    ImGui::EndChild(); // anchored pane

    if(split.Divider("##liblist_splitter",browse.loadoutWidth))persistSettings();

    // Right panel: preview
    AlterEgo::UI::BeginChild("LibDetail", ImVec2(0, 0), true);
    const int selectedIndex=AlterEgo::RecordSelection::ById(builds,browse.selectedId);
    if(early){
        // The exact saved record is qualified; reference labels, previews and
        // editing remain unavailable until the normal publication boundary.
        if(selectedIndex>=0){
            const auto& build=builds[selectedIndex];
            ImGui::TextUnformatted(build.name.c_str());
            ImGui::TextColored(GetProfessionColor(build.profession),"%s",build.profession.c_str());
            ImGui::TextUnformatted(GameModeLabel(build.game_mode));
            if(!build.notes.empty())ImGui::TextWrapped("%s",build.notes.c_str());
        }else ImGui::TextDisabled("Select a Loadout from the list.");
        ImGui::Separator();
        if(referenceFailed)ImGui::TextWrapped("Reference initialization unavailable; saved Loadouts remain accessible.");
        else RenderSpinner("Initializing: loadout reference details and editing");
        ImGui::EndChild();return;
    }
    if(selectedIndex>=0){
        const auto& build=builds[selectedIndex];

        // A change of record identity invalidates the existing detail demand.
        static std::string detailsForId;
        if(detailsForId!=build.id){detailsForId=build.id;browse.detailsFetched=false;}
        // Fetch details on-demand
        if (!browse.detailsFetched) {
            DemandBuildReferenceMetadata(build);
            // Ensure palette data for this profession
            if (!AlterEgo::GW2API::HasPaletteData(build.profession)) {
                AlterEgo::GW2API::FetchProfessionPaletteAsync(build.profession);
            }
            // Prefetch all gear-slot icons up front so the preview doesn't
            // sit on letter-badge placeholders waiting for per-slot fetches.
            {
                const char* slots[] = {
                    "Helm","Shoulders","Coat","Gloves","Leggings","Boots",
                    "WeaponA1","WeaponA2","WeaponB1","WeaponB2",
                    "Backpack","Accessory1","Accessory2","Amulet","Ring1","Ring2","Relic"
                };
                std::vector<uint32_t> gearItemIds;
                for (const char* s : slots) {
                    uint32_t id = GetGearSlotIconItemId(build, s);
                    if (id != 0) gearItemIds.push_back(id);
                }
                if (!gearItemIds.empty())
                    AlterEgo::GW2API::FetchItemDetailsAsync(gearItemIds);
            }
            browse.detailsFetched = true;
        }

        // Inline rename + notes editing
        if (AlterEgo::LibraryRuntime::Draft().buildId != build.id) {
            AlterEgo::LibraryRuntime::Draft().buildId = build.id;
            AlterEgo::LibraryRuntime::Draft().name = build.name;
            AlterEgo::LibraryRuntime::Draft().notes = build.notes;
            // Exit edit mode when switching to a different build
            AlterEgo::LibraryRuntime::Draft().mode = false;
        }
        // Keep the editor draft in sync with the selected build, but never re-seed
        // while actively editing (that would clobber unsaved changes).
        if (!early&&!AlterEgo::LibraryRuntime::Draft().mode && AlterEgo::LibraryRuntime::Draft().draftId != build.id) { AlterEgo::LibraryRuntime::Draft().draft = build; AlterEgo::LibraryRuntime::Draft().draftId = build.id; }

        // Build identity and actions never scroll away. Only the detail
        // section below has a scroll bar.
        if(!selectedMatches)ImGui::TextDisabled("Selected Loadout is outside current filters.");
        RenderSavedBuildHeader(build, /*showEditButton=*/true);
        if(AlterEgo::LibraryRuntime::Draft().mode&&AlterEgo::LibraryRuntime::Draft().sourceRefreshDraft){
            ImGui::TextWrapped("Source refresh: proposed changes only. Review this draft before Save.");
            if(ImGui::CollapsingHeader("Source refresh details"))for(const auto& note:AlterEgo::LibraryRuntime::Draft().sourceRefreshNotes)ImGui::BulletText("%s",note.c_str());
            if(AlterEgo::LibraryRuntime::Draft().sourceInfusionOffer&&!AlterEgo::LibraryRuntime::Draft().gearDialogOpen&&RenderActionButton("Use guide infusion totals..."))ImGui::OpenPopup("##source_infusion_offer");
            if(ImGui::BeginPopup("##source_infusion_offer")){
                ImGui::TextWrapped("Replace local infusion requirements with these guide-wide terrestrial targets? Slot placement, including aquatic infusions, is removed only on Save.");
                if(AlterEgo::LibraryRuntime::Draft().sourceInfusionOffer)for(const auto& inf:*AlterEgo::LibraryRuntime::Draft().sourceInfusionOffer){
                    const auto item=AlterEgo::GW2API::GetItemInfo(inf.itemId);
                    ImGui::BulletText("%d x %s",inf.count,item&&!item->name.empty()?item->name.c_str():"Metadata pending");
                    AlterEgo::UI::EntityContext("##guide_infusion_identity",[&]{CopyEntityMenu(item?item->name:std::string{},AlterEgo::LINK_ITEM,inf.itemId);});
                }
                if(AlterEgo::LibraryRuntime::Draft().sourceInfusionOffer&&RenderActionButton("Adopt guide totals")){
                    if(AlterEgo::SourceRefresh::HasLocalInfusions(AlterEgo::LibraryRuntime::Draft().draft)&&AlterEgo::GetInfusionMode(AlterEgo::LibraryRuntime::Draft().draft)!=AlterEgo::InfusionMode::Totals)
                        AlterEgo::LibraryRuntime::Draft().infusionSlotDraft=AlterEgo::LibraryRuntime::Draft().draft;
                    AlterEgo::SourceRefresh::AdoptInfusions(AlterEgo::LibraryRuntime::Draft().draft,*AlterEgo::LibraryRuntime::Draft().sourceInfusionOffer);
                    AlterEgo::LibraryRuntime::Draft().infusionTotalsDraft=AlterEgo::LibraryRuntime::Draft().draft;
                    AlterEgo::LibraryRuntime::Draft().sourceInfusionOffer.reset();AlterEgo::LibraryRuntime::Draft().sourceRefreshNotes.push_back("Guide infusion targets explicitly selected.");MarkEditDirty();ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
        }
        if (!early && !build.import_warning.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.98f, 0.76f, 0.38f, 1.0f));
            ImGui::TextWrapped("Import needs review: %s", build.import_warning.c_str());
            ImGui::PopStyleColor();
        }
        ImGui::Separator();
        if (!early && !build.source_url.empty()) {
            // Fixed-width adjacent actions. Only the URL consumes flexible
            // space; if the pair cannot physically fit beside it, move the
            // entire pair down together rather than resizing either button.
            const float gap=ImGui::GetStyle().ItemSpacing.x;
            const float buttonWidth=std::max(AlterEgo::UI::ActionButtonWidth("Open Source"),
                AlterEgo::UI::ActionButtonWidth("Refresh Source"));
            const float available=ImGui::GetContentRegionAvail().x;
            const float pairWidth=2*buttonWidth+gap;
            const bool inlineActions=available>=pairWidth+gap+ImGui::CalcTextSize("Source: ...").x;
            const float textWidth=std::max(1.f,inlineActions?available-pairWidth-gap:available);
            const float rowHeight=AlterEgo::UI::ActionButtonHeight();
            const auto pos=ImGui::GetCursorScreenPos();
            const float textY=pos.y+std::max(0.f,(rowHeight-ImGui::GetTextLineHeight())*.5f);
            AlterEgo::UI::DrawEllipsizedText(ImGui::GetWindowDrawList(),ImVec2(pos.x,textY),
                ImVec2(pos.x+textWidth,pos.y+rowHeight),ImGui::GetColorU32(ImGuiCol_Text),
                "Source: "+build.source_url);
            ImGui::InvisibleButton("##source_url",ImVec2(textWidth,rowHeight));
            if(ImGui::IsItemHovered())AlterEgo::UI::Hint(build.source_url.c_str());
            if(ImGui::BeginPopupContextItem("##source_url_menu")){
                if(AlterEgo::UI::MenuAction("Copy Source",AlterEgo::UI::MenuIcon::Copy))
                    CopyToClipboard(build.source_url);
                ImGui::EndPopup();
            }
            if(inlineActions)ImGui::SameLine();
            if (AlterEgo::UI::AvailableActionButton("Open Source##snow",AlterEgo::UI::ButtonRole::Standard,true,nullptr,ImVec2(buttonWidth,0)))
                ShellExecuteA(NULL, "open", build.source_url.c_str(), NULL, NULL, SW_SHOWNORMAL);
            if(available>=pairWidth)ImGui::SameLine();
            if (AlterEgo::UI::AvailableActionButton("Refresh Source##snow",AlterEgo::UI::ButtonRole::Standard,
                !AlterEgo::LibraryRuntime::Draft().mode&&!g_BuildSourceBusy,"Finish the current edit or source refresh first.",ImVec2(buttonWidth,0)))
                FetchBuildSource(build.source_url, build.id);
            if (g_BuildSourceBusy) ImGui::TextDisabled("Fetching...");
            if (!g_BuildSourceRefreshError.empty())
                ImGui::TextColored(ImVec4(1, 0.4f, 0.4f, 1), "%s", g_BuildSourceRefreshError.c_str());
            ImGui::Separator();
        }
        // The animated edit outline sits just inside the viewport boundary.
        // Keep a persistent inner gutter so labels, icons and input controls
        // never run under that outline, including in the read-only view.
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 10.0f));
        AlterEgo::UI::BeginChild("##LibDetailScroll", ImVec2(0, 0), false,
                          ImGuiWindowFlags_AlwaysUseWindowPadding);
        ImGui::PopStyleVar();

        if (AlterEgo::LibraryRuntime::Draft().mode) {
            // Resolve draft reference data for the in-place editors.
            if (AlterEgo::GW2API::GetProfessionSpecIds(AlterEgo::LibraryRuntime::Draft().draft.profession).empty())
                AlterEgo::GW2API::FetchProfessionInfoAsync(AlterEgo::LibraryRuntime::Draft().draft.profession);
            std::vector<uint32_t> cur = {
                AlterEgo::LibraryRuntime::Draft().draft.terrestrial_skills.heal,
                AlterEgo::LibraryRuntime::Draft().draft.terrestrial_skills.utilities[0],
                AlterEgo::LibraryRuntime::Draft().draft.terrestrial_skills.utilities[1],
                AlterEgo::LibraryRuntime::Draft().draft.terrestrial_skills.utilities[2],
                AlterEgo::LibraryRuntime::Draft().draft.terrestrial_skills.elite,
            };
            std::vector<uint32_t> need;
            for (uint32_t id : cur)
                if (id) need.push_back(id);
            if (!need.empty()) AlterEgo::GW2API::FetchSkillDetailsAsync(need);
        }

        ImGui::Separator();
        RenderSavedBuildPreview(build);
        ImGui::EndChild(); // ##LibDetailScroll
        // Paint the edit-state outline around the fixed viewport instead of
        // inside its scrolling contents. The 12px inner padding above reserves
        // space, so the dashes cannot overlap section labels or input text.
        if (AlterEgo::LibraryRuntime::Draft().mode) {
            ImVec2 a = ImGui::GetItemRectMin();
            ImVec2 b = ImGui::GetItemRectMax();
            a.x += 2.0f; a.y += 2.0f;
            b.x -= 2.0f; b.y -= 2.0f;
            ImDrawList* outline = ImGui::GetWindowDrawList();
            const ImU32 gold = IM_COL32(227, 196, 122, 255);
            DrawDottedLine(outline, ImVec2(a.x, a.y), ImVec2(b.x, a.y), gold, 2.0f, 6.0f, 4.0f);
            DrawDottedLine(outline, ImVec2(b.x, a.y), ImVec2(b.x, b.y), gold, 2.0f, 6.0f, 4.0f);
            DrawDottedLine(outline, ImVec2(b.x, b.y), ImVec2(a.x, b.y), gold, 2.0f, 6.0f, 4.0f);
            DrawDottedLine(outline, ImVec2(a.x, b.y), ImVec2(a.x, a.y), gold, 2.0f, 6.0f, 4.0f);
        }


        // Deferred: a cancelled brand-new build is removed here, after the preview
        // has finished using `build` (removing it mid-draw would dangle the ref).
        if (!AlterEgo::LibraryRuntime::Draft().discardNewBuildId.empty()) {
            DiscardProvisionalLoadout(AlterEgo::LibraryRuntime::Draft().discardNewBuildId,AlterEgo::LibraryRuntime::Draft().discardNewBuildRevision);
            AlterEgo::LibraryRuntime::Draft().discardNewBuildId.clear();
        }
    } else {
        browse.selectedId.clear();
        ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "Select a Loadout from the list.");
    }
    ImGui::EndChild();

    if(g_LibDeletePending){g_LibDeletePending=false;ImGui::OpenPopup("Delete Loadout?##ctx");}
    if(AlterEgo::UI::BeginConfirmationModal("Delete Loadout?##ctx","Delete","Cancel",ImGuiWindowFlags_NoMove)){
        const auto target=g_LibDeleteTarget;
        const bool valid=target.Current(AlterEgo::GW2API::GetBuildLibraryRevision())&&AlterEgo::RecordSelection::ById(AlterEgo::GW2API::GetSavedBuilds(),target.id)>=0;
        ImGui::TextWrapped("Delete \"%s\"?",target.name.c_str());
        if(!valid)ImGui::TextWrapped("Library changed. Cancel and review again.");
        const auto action=AlterEgo::UI::ConfirmCancel("loadout_delete",valid,"Delete","Library changed; review again.",g_LibDeleteError.c_str());
        if(action==AlterEgo::UI::EditAction::Save){
            if(AlterEgo::GW2API::RemoveSavedBuild(target.id,target.revision)){
                if(browse.selectedId==target.id)browse.selectedId.clear();
                g_LibDeleteTarget={};ImGui::CloseCurrentPopup();
            }else g_LibDeleteError="Could not delete the selected Loadout. Original data retained.";
        }else if(action==AlterEgo::UI::EditAction::Cancel||AlterEgo::UI::EditorEscape()){
            g_LibDeleteTarget={};ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    // Post-render insertion avoids invalidating the list's references.
    if (!g_NewBuildProfessionPending.empty()&&!OtherLibraryEditorOpen()&&!AlterEgo::LibraryRuntime::Draft().mode) {
        const std::string profession = g_NewBuildProfessionPending;
        g_NewBuildProfessionPending.clear();
        auto blank = AlterEgo::GW2API::CreateBlankBuild(profession, AlterEgo::GameMode::PvE);
        const int idx = AlterEgo::GW2API::AddSavedBuild(std::move(blank));
        if (idx >= 0) {
            const auto& updated = AlterEgo::GW2API::GetSavedBuilds();
            SelectLoadoutAt(idx);
            AlterEgo::LibraryRuntime::Draft().buildId = updated[idx].id;
            EnterBuildEditMode(updated[idx]);
            AlterEgo::LibraryRuntime::Draft().isNewBuild = true;
            browse.detailsFetched = false;
            AlterEgo::GW2API::FetchProfessionInfoAsync(profession);
            AlterEgo::GW2API::FetchProfessionPaletteAsync(profession);
        }
    }

    if (!pendingGroup.empty() || !pendingItemId.empty()) {
        const bool moved = !pendingGroup.empty()
            ? AlterEgo::GW2API::ReorderSavedBuildGroup(
                pendingGroup, pendingGroupTarget, pendingGroupAfter)
            : AlterEgo::GW2API::ReorderSavedBuildInGroup(
                pendingItemId, pendingItemTarget, pendingItemAfter);
        if(moved)persistSession();
    }
    ProcessComponentUICommand();
}

// Do not duplicate the native component graph, equipment, skills or raw
// protocol evidence just to render the existing list before reference repair.
// This projection is never used for editing or persistence.
std::vector<SavedBuild> CaptureStartupLoadouts(const std::vector<SavedBuild>& builds){
    std::vector<SavedBuild> result;result.reserve(builds.size());
    for(const auto& build:builds){
        SavedBuild row;row.id=build.id;row.name=build.name;row.profession=build.profession;
        row.game_mode=build.game_mode;row.game_modes=build.game_modes;row.notes=build.notes;
        result.push_back(std::move(row));
    }
    return result;
}
void RenderStartupLoadouts(const std::vector<SavedBuild>& builds,BrowseState& browse,bool referenceFailed){
    RenderBuildLibrary(0,builds,browse,true,referenceFailed);
}

// Share relay progress/result popups must render regardless of the selected
// main tab, because Share is now also available from Characters.
static void RenderShareRelayPopups() {
    if constexpr (!AlterEgo::BuildRelay::Enabled) return;
    // Relay code result popup (triggered by SendBuildToRelay)
    // The worker publishes strings before clearing the atomic busy flag.
    // Do not read or mutate them while a worker owns the result.
    const bool sending = g_RelaySending.load();
    if (sending) {
        ImGui::OpenPopup("Sending to Mobile...##relay");
    }
    if (!sending && !g_RelayResultCode.empty()) {
        ImGui::OpenPopup("Build Sent##relay_ok");
    }
    if (!sending && !g_RelayResultError.empty()) {
        ImGui::OpenPopup("Send Failed##relay_err");
    }

    // "Sending..." spinner popup
    if (ImGui::BeginPopupModal("Sending to Mobile...##relay", nullptr,
            ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        ImGui::Text("Uploading build to relay...");
        if (!sending) ImGui::CloseCurrentPopup(); // closes when done
        ImGui::EndPopup();
    }

    if (sending) return;
    // Success popup — show the code
    if (ImGui::BeginPopupModal("Build Sent##relay_ok", nullptr,
            ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        ImGui::Text("Enter this code in the Alter Ego mobile app,\nor share it with another player.");
        ImGui::Spacing();

        // Large centered code display
        float codeW = ImGui::CalcTextSize("W").x * 8.0f; // generous width for 4 chars with spacing
        float avail = ImGui::GetContentRegionAvail().x;
        if (avail > codeW) ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (avail - codeW) * 0.5f);
        ImGui::PushFont(nullptr); // default font, scaled below
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.9f, 0.8f, 0.5f, 1.0f));
        ImGui::SetWindowFontScale(2.0f);
        ImGui::Text("  %s", g_RelayResultCode.c_str());
        ImGui::SetWindowFontScale(1.0f);
        ImGui::PopStyleColor();
        ImGui::PopFont();

        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "Code expires in 15 minutes. Single use.");

        ImGui::Spacing();
        if (RenderGoldButton("Copy Code", ImVec2(100, 0))) {
            CopyToClipboard(g_RelayResultCode);
            if (APIDefs) APIDefs->GUI_SendAlert("Relay code copied!");
        }
        ImGui::SameLine();
        if (RenderChipButton("Done", false)) {
            g_RelayResultCode.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    // Error popup
    if (ImGui::BeginPopupModal("Send Failed##relay_err", nullptr,
            ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", g_RelayResultError.c_str());
        ImGui::Spacing();
        if (RenderChipButton("OK", false)) {
            g_RelayResultError.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

bool EditorNavigationSaving(){
    return AlterEgo::LibraryRuntime::Draft().savePending||AlterEgo::LibraryRuntime::Draft().reviewPending||ComposableEditorSaving()||
        (g_LibShowImport&&(g_LibPaletteSubmission.has_value()||g_LibSourceSubmission.has_value()));
}

bool NavigationDraftDirty(){
    return LoadoutDraftDirty()||GearDraftDirty()||
        ComposableEditorDirty()||
        (FashionController().view.dialog&&FashionController().Dirty())||FashionController().CreationDirty()||FashionController().NameEditorDirty()||ImportDraftDirty()||
        (g_SaveLibDialogOpen&&CaptureFormSnapshot()!=g_SaveLibBaseline)||
        NewBuildFormDirty()||
        (g_LibNameAction.open&&g_LibNameAction.Dirty());
}
bool DiscardNavigationDrafts(){
    // Commit/removal is deferred until the page has finished rendering.
    if(EditorNavigationSaving())return false;
    if(AlterEgo::LibraryRuntime::Draft().mode){
        if(AlterEgo::LibraryRuntime::Draft().isNewBuild&&!DiscardProvisionalLoadout(AlterEgo::LibraryRuntime::Draft().draftId,AlterEgo::LibraryRuntime::Draft().draftRevision))return false;
        CloseLoadoutDraft();
    }
    DiscardComposableEditors();FashionController().view.dialog=false;FashionController().DiscardCreation();FashionController().DiscardNameEditor();g_SaveLibDialogOpen=false;
    if(g_LibShowImport)CloseLibraryImport();
    g_NewBuildDialogOpen=false;g_NewBuildError.clear();
    g_LibNameTarget={};g_LibNameAction={};
    return true;
}
void RenderComponentOpenAction(const std::string& kind, const std::string& id){
    if(AlterEgo::UI::MenuAction("Open in Components",AlterEgo::UI::MenuIcon::Open))
        RequestLibraryRecord(2,id,kind);
}
bool CaptureOpen(){return g_SaveLibDialogOpen;}
void CaptureLibraryNavigation(NavigationSnapshot& s){
    s.collection=Browse().collection;
    if(s.collection==0){
        s.id=Browse().selectedId;
        s.search=Browse().search;s.modes=Browse().modes;
    }else if(s.collection==1){
        s.id=FashionController().view.selectedId;
        s.search=FashionController().view.search;s.category=FashionController().view.filter;
    }else CaptureComposableNavigation(s);
}
void RestoreLibraryNavigation(const NavigationSnapshot& s){
    Browse().collection=s.collection;
    if(s.collection==0){
        Browse().selectedId=s.id;Browse().revealId.clear();
        Browse().detailsFetched=false;Browse().modes=s.modes;
        snprintf(Browse().search,sizeof(Browse().search),"%s",s.search.c_str());
    }else if(s.collection==1){
        FashionController().view.selectedId=s.id;
        FashionController().view.filter=s.category;snprintf(FashionController().view.search,sizeof(FashionController().view.search),"%s",s.search.c_str());
    }else RestoreComposableNavigation(s);
}
bool LibraryRecordExists(int collection,const std::string& kind,const std::string& id){
    if(collection==0)return AlterEgo::RecordSelection::ById(AlterEgo::GW2API::GetSavedBuilds(),id)>=0;
    if(collection==1)return std::any_of(FashionController().Looks().begin(),FashionController().Looks().end(),[&](const auto& look){return look.id==id;});
    const auto& doc=ComponentUISnapshot();
    if(collection==2)return ComponentUIFind(doc,kind,id)!=nullptr;
    const auto sets=doc.find("equipment_sets");
    return sets!=doc.end()&&sets->is_array()&&std::any_of(sets->begin(),sets->end(),[&](const auto& set){return set.value("id",std::string{})==id;});
}
void OpenLibraryRecord(int collection,const std::string& kind,const std::string& id){
    if(collection==0){Browse().selectedId=id;Browse().revealId=id;Browse().detailsFetched=false;}
    else if(collection==1){FashionController().view.selectedId=id;FashionController().view.search[0]=0;}
    else if(collection==2)ComponentUIOpenLibrary(kind,id);
    else if(collection==3)Browse().setSelectedId=id;
}
void OpenLibraryImport(){
    if(g_LibShowImport){g_LibImportFocus.Request();return;}
    if(LibraryDraftOpen()){RequestLibraryEditorSwitch([]{return true;},[]{OpenLibraryImport();});return;}
    ++g_LibImportGeneration;
    g_LibShowImport=true;g_LibImportFocus.Request();
    g_LibImportBuf[0]=0;g_LibImportName[0]=0;
    g_LibImportModes={AlterEgo::GameMode::PvE};
    g_LibImportError.clear();ClearPaletteRetry();
}
void RenderLibraryDialogsBeforeWindow(){
    RenderLibraryImportDialog();
    // Import results also retire when the main window is hidden or collapsed;
    // the ordinary source-refresh poll remains on its existing path.
    if(g_LibShowImport||g_BuildSourceImportBusy)PollBuildSource();
    FashionController().RenderFashionCreationDialog();
    FashionController().RenderFashionNameDialog();
    RenderSeparateEquipmentSetEditor();
    RenderGearCustomizeDialog();
    RenderNewBuildDialog();
    RenderLoadoutNameEditor();
    RenderComponentNameEditor();
    RenderEquipmentSetNameEditor();
    RenderSaveToLibraryDialog();
    FashionController().RenderFashionDialog();
}
void RenderLibraryCollection(uint64_t parentVisit){
    static Navigation::VisiblePageVisit collectionVisit;
    static uint64_t previousParent=0;
    if(previousParent!=parentVisit){collectionVisit.EndFrame(false);previousParent=parentVisit;}
    const int collection=Browse().collection;
    const bool entered=collectionVisit.Observe(collection);
    collectionVisit.EndFrame();
    // Fashion reads its current saved model during rendering; the composable
    // collections share a derived graph, renewed on entry from the local owner.
    if(entered&&collection!=1)ComponentUISnapshot(true);
    if (Browse().collection == 0) RenderBuildLibrary(collectionVisit.Generation(),GW2API::GetSavedBuilds(),Browse());
    else if (Browse().collection == 1) FashionController().RenderFashionLibrary(collectionVisit.Generation());
    else if(Browse().collection==2) { RenderComponentLibrary(); ProcessComponentUICommand(); }
    else { RenderEquipmentSetLibrary(); ProcessComponentUICommand(); }
}
void RenderLibraryEditorsAfterWindow(){
    if constexpr (AlterEgo::BuildRelay::Enabled) RenderShareRelayPopups();
    RenderComponentUIEditor();
    RenderReferenceEditor();
    RenderLoadoutSaveReview();
    ProcessComponentUICommand();
}


}
