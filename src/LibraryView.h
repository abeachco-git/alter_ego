#pragma once
#include "GW2API.h"
#include "BuildInterchange.h"
#include "CharacterDetailView.h"
#include "NavigationUI.h"
#include "PublicCatalog.h"
#include "GearEditCore.h"
#include "SkillEditTypes.h"
#include "AddonShared.h"
#include "UIControlTypes.h"
#include <unordered_set>
#include <optional>
namespace AlterEgo::LibraryView {
struct BrowseState {
    float loadoutWidth=220.f, componentWidth=270.f, equipmentSetWidth=220.f;
    int collection=0;
    std::string selectedId,revealId,setSelectedId;
    char search[128]{};
    bool detailsFetched=false;
    std::set<std::string> modes,collapsedKinds,detailOverrides;
    std::unordered_set<std::string> collapsedProfessions;
};
BrowseState& Browse();
struct ProfessionChoiceDisplay {
    std::string name,icon,description;
    uint32_t key=0,swap=0;
    std::vector<AlterEgo::PublicCatalog::CompanionSkillReference> skills;
    bool skillsKnown=false, nameKnown=false;
};
void RenderSaveLiveBuildAction(const AlterEgo::Character& ch, AlterEgo::CharacterDetailView::State& characterDetail, int preferredEquipTab = 0,
    bool stacked = false, float buttonWidth = 0.0f);
int GetRetrievedEquipmentTabCount(const AlterEgo::Character& ch);
void OpenSaveLiveBuildDialog(const AlterEgo::Character& ch,
                                    const AlterEgo::BuildTemplate& bt,
                                    int equipmentTab = 0, int componentKind = -1);
void RenderWeaponSkillSection(const std::string& profession,
        const std::array<std::string,6>& types,const SpecLine* lines=nullptr,
        const SkillBar* land=nullptr,const SkillBar* water=nullptr);
void RenderSkillIcon(uint32_t skill_id, float size);
std::string EncodeBuildTabChatLink(const AlterEgo::BuildTemplate& bt);
void RenderLiveBuildLinkCopy(const AlterEgo::Character& ch,const AlterEgo::BuildTemplate& bt);
int ActiveBuildIndex(const AlterEgo::Character& ch);
int ActiveEquipmentTab(const AlterEgo::Character& ch);
AlterEgo::SavedBuild MakeLiveShareSnapshot(
    const AlterEgo::Character& ch, int buildIndex, int equipmentTab,std::string* equipmentFailure);
void RenderLiveShareMenuItems(AlterEgo::SavedBuild& snapshot,const AlterEgo::Character* source,int buildIndex,
    const std::string& equipmentFailure);
void RenderLiveProfessionPairs(const AlterEgo::BuildTemplate& bt);
const char* GameModeLabel(AlterEgo::GameMode m);
void DemandBuildReferenceMetadata(const AlterEgo::BuildTemplate& build);
void DemandSavedGearMetadata(const AlterEgo::SavedBuild& build);
void SeedItemNameCache();
const char* GearSlotDisplayName(const std::string& slot);
ProfessionChoiceDisplay ResolveProfessionChoice(bool legend,uint32_t current);
void ProfessionChoiceActions(bool legend,const ProfessionChoiceDisplay& value);
void RenderCompanionTooltip(const ProfessionChoiceDisplay& choice,const std::string& note={});
// Decorative icon on an existing row; returns the exact horizontal reserve.
float DrawProfessionCharacterIcon(ImDrawList* draw,ImVec2 min,float height,const std::string& profession,
    bool compact,float iconSize,float leading,float gap,uint32_t iconOverride=0);
float ProfessionCharacterEntryReserve(bool compact,bool tableRow);
bool DrawProfessionCharacterEntry(ImDrawList* draw,
    ImVec2 min, ImVec2 max, const std::string& profession,
    const std::string& name, const char* prefix = nullptr,
    bool preview = false,uint32_t iconOverride=0,
    bool bounded=false,const std::string& trailing={},bool compact=false,bool tableRow=false);
std::shared_ptr<const AlterEgo::SpecializationInfo> SavedBuildIdentityElite(const AlterEgo::SavedBuild& build,
    std::optional<uint32_t>* qualification=nullptr);
uint32_t IdentityEliteIcon(const std::shared_ptr<const AlterEgo::SpecializationInfo>& elite);
bool BeginProfessionIdentityCombo(const char* id,const std::string& label,const std::string& profession,
    uint32_t icon=0,float width=-1.f,AlterEgo::UI::ComboRole role=AlterEgo::UI::ComboRole::Native);
bool SelectProfessionIdentityEntry(const char* id,bool selected,const std::string& profession,
    const std::string& name,uint32_t icon=0,ImGuiSelectableFlags flags=ImGuiSelectableFlags_None,
    const std::string& trailing={},bool focus=false);
void OpenNewBuildDialog();
void RenderCompanionAssociatedSkills(const ProfessionChoiceDisplay& choice,float size);
uint32_t CanonicalCompanionIdentity(bool legend,uint32_t id);
bool CompanionPairConflict(bool legend,const AlterEgo::SkillEdit::CompanionProjection& slots,int env);
AlterEgo::SkillEdit::CompanionProjection LiveCompanionSlots(const AlterEgo::BuildTemplate& bt,bool legend);
nlohmann::json RevenantTypedContext(const AlterEgo::SavedBuild& build,const AlterEgo::SkillEdit::CompanionProjection& slots);
void RenderRevenantContextWarnings(const nlohmann::json& raw,const std::string& owner={});
AlterEgo::GearEdit::SocketCapacity ResolveGearInfusionCapacity(
    const std::string& slot,const std::string& profession,const std::string& weaponType,
    uint32_t itemId,bool blocked=false);
void PollBuildSource();
void SavedLoadoutSelectorActions(const AlterEgo::SavedBuild& saved,const AlterEgo::Character* ch,bool separateNavigation=true);
bool OtherLibraryEditorOpen();
bool LibraryDraftOpen();
void RenderLibraryImportDialog();
bool EditorNavigationSaving();
bool NavigationDraftDirty();
bool DiscardNavigationDrafts();
void RenderComponentOpenAction(const std::string& kind,const std::string& id);
ImVec4 GetProfessionColor(const std::string& prof);
void RenderProfessionCharacterName(const std::string& name,
                                          const std::string& profession);
void DrawProfessionCharacterName(ImDrawList* draw, ImVec2 pos,
                                        const std::string& name,
                                        const std::string& profession);
const char* GetProfessionIconUrl(const std::string& prof);
uint32_t GetProfessionIconId(const std::string& prof);
uint32_t GetProfessionBigIconId(const std::string& prof);
void RenderLiveSpecializations(const BuildTemplate& bt);
void RenderLiveSkills(const BuildTemplate& bt,bool aquatic);
nlohmann::json RevenantTypedContext(const BuildTemplate& build,const SkillEdit::CompanionProjection& slots);
void DemandBuildReferenceMetadata(const SavedBuild& build);
bool CaptureOpen();
void CaptureLibraryNavigation(NavigationSnapshot& s);
void RestoreLibraryNavigation(const NavigationSnapshot& s);
bool LibraryRecordExists(int collection,const std::string& kind,const std::string& id);
void OpenLibraryRecord(int collection,const std::string& kind,const std::string& id,bool preserveComponentFilters=false);
void OpenLibraryImport();
bool LibraryBeforeWindowVisualDemand();
void RenderLibraryDialogsBeforeWindow();
void RenderLibraryCollection(uint64_t parentVisit);
// Immutable durable startup snapshot; no metadata demand, writes or editors.
std::vector<SavedBuild> CaptureStartupLoadouts(const std::vector<SavedBuild>& builds);
void RenderStartupLoadouts(const std::vector<SavedBuild>& builds,BrowseState& browse,bool referenceFailed);
void RenderLibraryEditorsAfterWindow();
}
