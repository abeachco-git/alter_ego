#pragma once
// Synchronous shared editor presentation; no persistence or draft ownership.
#include "LibraryView.h"
#include <functional>
namespace AlterEgo::LibraryView {
inline constexpr float ICON_SIZE=40.0f;
using GearCopyField=AlterEgo::GearEdit::CopyField;
using StancePositionRenderer=std::function<void(size_t,size_t)>;
struct GearClipboard {
    bool valid = false;
    GearCopyField field = GearCopyField::All;
    std::string slot;
    AlterEgo::BuildGearSlot data;
    uint32_t relicId = 0;
    std::string relicName;
};

struct ComponentGearCardActions {
    std::function<void()> choose,context;
    uint32_t icon=0;
    std::string label;
    std::vector<std::string> lines;
    bool recorded=false,selected=false,upgradeOnly=false,separateSigils=false;
};

GearClipboard& Clipboard();
void RenderInactiveRevenantOrder(const AlterEgo::InactiveLegendPalettes& values,
        const std::optional<AlterEgo::InactiveLegendContext>& provenance,float size,
        const std::optional<AlterEgo::InactiveLegendContext>& current=std::nullopt,
        std::optional<size_t> onlyEnvironment=std::nullopt);
AlterEgo::SkillEdit::SavedStanceBarState RenderSavedStancePosition(const nlohmann::json& data,
    size_t env,size_t position,float size,std::optional<uint32_t> third);
ImVec2 MeasureSpecializationEditor(const AlterEgo::SpecLine* lines);
void RenderSpecializationGrid(const AlterEgo::SpecLine* lines,const std::string& profession,
        bool editable,const std::function<void(int,uint32_t)>& specEdit,const std::function<void(int,int,int)>& traitEdit,
        bool stableEditorGeometry=false,bool observedEvidence=false);
void RenderSkillSectionHeader(bool aquatic);
void RenderGearCatalogChoices(const std::string& family,const std::string& filter,
    uint32_t currentId,const std::string& currentName,bool cards,const std::function<void(uint32_t,const std::string&)>& choose);
bool IsArmorSlot(const std::string& s);
bool IsWeaponSlot(const std::string& s);
bool IsOffhandSlot(const std::string& s);
void RenderWeaponTypeChoices(const std::string& profession,const std::string& slot,
    const std::string& current,const std::string& filter,bool cards,const std::function<void(const std::string&,const AlterEgo::ProfessionWeaponData&)>& choose);
void FetchChosenWeaponMetadata(const AlterEgo::ProfessionWeaponData& wd);
uint32_t GetLegendaryWeaponId(const std::string& rawType);
bool GearSlotBlocked(const AlterEgo::SavedBuild& b, const std::string& slot);
uint8_t RenderProfessionPairSection(bool legend,AlterEgo::SkillEdit::CompanionProjection& slots,
                                        bool editable,const std::vector<AlterEgo::SkillEdit::EliteContext>& contexts={},
                                        const StancePositionRenderer& configuration={},bool authoritativeLive=false,bool showAquatic=true);
std::optional<uint32_t> QualifiedStanceOwnerThird(const std::array<uint32_t,3>& specs,
    const AlterEgo::SkillEdit::CompanionProjection& slots);
std::optional<uint32_t> CommonStanceOwnerThird(const std::vector<std::optional<uint32_t>>& thirds);
bool RenderConfigureStanceBar(nlohmann::json& data,size_t env,size_t position,
    const std::vector<std::optional<uint32_t>>& ownerThirds,bool editable=true);
bool RenderRecordedStanceUtilityActions(nlohmann::json& data,size_t env,bool inactive,
    const std::vector<std::optional<uint32_t>>& ownerThirds,bool editable=true);
std::string InfusionPositionLabel(const AlterEgo::GearEdit::InfusionPosition& requirement);
bool RenderInfusionPositionSelect(const std::string& label,bool selected,const AlterEgo::GearEdit::InfusionPosition& requirement);
bool RenderInfusionRemoveButton();
void RenderInfusionPositionPicker(AlterEgo::GearEdit::InfusionPosition requirement,
        uint32_t& exactInput,const char* query,
        const std::function<void(const AlterEgo::GearEdit::InfusionPosition&)>& apply);
bool GearGroupIncludes(const std::string& group,const std::string& slot);
bool RenderInfusionPositionMenu(AlterEgo::BuildGearSlot& value,size_t index,
    const std::string& slot,AlterEgo::GearEdit::SocketCapacity capacity,
    const std::function<void()>& changed,const std::function<bool(const GearClipboard&,const std::string&)>& canGroup,const std::function<void(const GearClipboard&,const std::string&)>& applyGroup);
bool GearSameGroup(const std::string& a,const std::string& b);
bool RenderGearIdentityCard(const char* id,const std::string& label,uint32_t icon,bool selected,
        bool interactive=true,bool reserveIcon=false);
std::string GearCatalogFieldLabel(const std::string& role,uint32_t id,const std::string& stored);
std::string GearStatFieldLabel(uint32_t id,const std::string& stored);
std::string GearWeaponLabel(const std::string& type);
float MeasureGearCustomizeWidth(const AlterEgo::SavedBuild& build,const std::string& slot,
    const std::string& componentKind={});
bool BeginGearFieldPopup(const char* popup,float contentWidth=0.f,bool resultsScroll=false);
float MeasureGearCatalogWidth(const std::string& family);
float MeasureGearStatWidth();
void RenderBuildGearSlot(AlterEgo::SavedBuild& build,const char* slot,bool editable,
        const ComponentGearCardActions* component=nullptr);
std::array<std::string,4> SavedWeaponTypes(const AlterEgo::SavedBuild& build);
std::array<std::string,6> SavedWeaponReferenceTypes(const AlterEgo::SavedBuild& build);
void RenderGearStatChoices(const char* filter,
    uint32_t current,bool cards,const std::function<void(uint32_t,const std::string&)>& choose);
void RenderSkillEditorBar(
    const std::array<AlterEgo::SkillEdit::DisplaySlot,5>& slots,float size,
    const std::string& profession,const std::vector<uint32_t>& specs,
    bool allowAnySpec,bool aquatic,bool advanced,const std::function<void(int,uint32_t)>& apply);
void RenderGearWeaponContext(const std::string& profession,const std::string& slot,
        const std::string& current,const std::function<void(const std::string&,bool)>& apply);
void RenderExactGearField(const std::string& slot,const std::string& profession,
        const std::string& weapon,uint32_t id,uint32_t stat,const std::string& stored,
        uint32_t& candidate,const std::function<void(uint32_t)>& apply);
void RenderGearPickerRows(const char* id,size_t count,float rowHeight,const std::function<void()>& draw);
void RenderSkillBarPreview(const std::array<AlterEgo::SkillEdit::DisplaySlot,5>& slots,float size,bool aquatic=false,size_t firstSlot=0);
void RenderGearPickerSearch(std::string& query);
const char* WeaponDisplayName(const std::string& apiName);
void DrawDottedLine(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 color, float thickness = 1.5f, float dashLen = 4.0f, float gapLen = 3.0f);
nlohmann::json LiveCompanionPayload(const AlterEgo::BuildTemplate& bt,bool legend);
bool IsMainhandSlot(const std::string& s);
bool IsTrinketSlot(const std::string& s);
uint32_t GetGearSlotIconItemId(const AlterEgo::SavedBuild& build, const std::string& slot);
int GearInfusionCapacity(const AlterEgo::SavedBuild& b,const std::string& slot,
    bool* capacityVerified=nullptr);
int GearSigilCapacity(const AlterEgo::SavedBuild& b,const std::string& slot);
void RenderInfusionGroupActions(bool valid,const std::function<bool(const char*)>& can,const std::function<void(const char*)>& apply);
void RenderGearPickerSearch(char (&query)[128]);
}
