#pragma once
#include "CharacterBuildTypes.h"
#include <set>
#include "SkillEditCore.h"
#include "BuildSourcePage.h"
#include "AddonShared.h"
#include <optional>

namespace AlterEgo::LibraryRuntime {
// Session-only loadout editor and its child gear draft. Persistence and
// revision admission remain exclusively with the canonical library API.
struct LoadoutDraft {
    AlterEgo::SavedBuild draft;   // working copy while editing a build's definition
    AlterEgo::SkillEdit::DraftSkillPruning automaticSkillPruning;
    uint64_t draftRevision = 0;
    bool refsReady=false;
    std::string setId,fashionId;
    std::map<std::string,std::string> refs,inheritedRefs;
    std::set<std::string> sharedKinds,sharedReferenceKinds;
    std::string draftId;          // id the draft currently mirrors
    bool dirty = false;           // edit activity; reconciled against exact baseline
    nlohmann::json baseline;
    std::map<std::string,std::string> baselineRefs;
    std::string baselineSet,baselineFashion,error;
    uint64_t discardNewBuildRevision=0;
    bool isNewBuild = false;      // true while editing a freshly-created build (cancel discards it)
    std::string discardNewBuildId;    // deferred: id of a new build to delete after the render pass
    bool mode = false;
    bool sourceRefreshDraft=false;
    nlohmann::json sourceRefreshSkillEvidence;
    std::vector<std::string> sourceRefreshNotes;
    std::optional<std::vector<AlterEgo::SnowCrows::InfusionTotal>> sourceInfusionOffer;
    std::string name;
    std::string notes;
    std::optional<AlterEgo::SavedBuild> infusionSlotDraft, infusionTotalsDraft;
    bool savePending = false;
    bool reviewPending=false;
    nlohmann::json reviewedSkillPlan;
    std::string buildId;   // which build is being edited
    bool gearDialogOpen = false;
    AlterEgo::SavedBuild gearDialogDraft;
    bool gearDialogDirty=false;
    bool gearDialogInsertedSlot=false,gearSwitchRequested=false;
    std::string gearSwitchSlot;
    nlohmann::json gearDialogBaseline;
    AddonWindowFocusRequest gearDialogFocus;
    std::string gearDialogSlot;          // Which slot is being edited
    uint32_t gearExactItemCandidate=0;
    std::string gearDialogBuildId;       // Which saved build
    char gearStatSearch[128] = "";       // Search filter for stat combos
    uint32_t gearSelectedStatId = 0;     // Currently selected stat in dialog
    int gearSelectorTab = 0;             // 0 = Stats, 1 = Rune/Sigil, 2 = Weapon Type
    bool gearEditingSigil2 = false;      // true = editing second sigil slot (two-handed)
    int gearEditingInfusionIndex = 0;
    uint32_t gearExactInfusionId = 0;
    void Begin(const SavedBuild& build);
    void MarkDirty();
    bool Dirty() const;
    SavedBuild GearResult() const;
    bool GearDirty() const;
    void Close();
    bool DiscardProvisional(const std::string& id,uint64_t revision);
    void CommitPending();
};
LoadoutDraft& Draft();
}
