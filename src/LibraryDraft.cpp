#include <windows.h>
#include "LibraryDraft.h"
#include "GW2API.h"
#include "GearEditCore.h"
namespace AlterEgo::LibraryRuntime {
LoadoutDraft& Draft(){static LoadoutDraft draft;return draft;}
void LoadoutDraft::Begin(const AlterEgo::SavedBuild& build) {
    infusionSlotDraft.reset();infusionTotalsDraft.reset();
    sourceRefreshDraft=false;captureUpdateDraft=false;sourceRefreshSkillEvidence.clear();sourceRefreshNotes.clear();sourceInfusionOffer.reset();
    draft = build;
    automaticSkillPruning={};
    draftId = build.id;
    draftRevision = AlterEgo::GW2API::GetBuildLibraryRevision();
    refsReady=false;refs.clear();inheritedRefs.clear();setId.clear();fashionId.clear();sharedKinds.clear();sharedReferenceKinds.clear();
    nlohmann::json graph;
    if(AlterEgo::GW2API::GetComposableLoadouts(graph)&&graph.contains("loadouts")){
        for(const auto& owner:graph.at("loadouts"))if(owner.value("id",std::string())==build.id){
            refs=owner.at("refs").get<std::map<std::string,std::string>>();
            setId=owner.value("equipment_set_id",std::string());
            fashionId=owner.value("fashion_id",std::string());
            refsReady=true;break;
        }
    }
    name = build.name;
    notes = build.notes;
    baseline=AlterEgo::GW2API::EditorBuildSnapshot(build);
    baselineRefs=refs;baselineSet=setId;baselineFashion=fashionId;
    error.clear();dirty = false;
    mode = true;
}
void LoadoutDraft::MarkDirty() { dirty = true;error.clear(); }
bool LoadoutDraft::Dirty() const{
    if(!mode)return false;
    auto current=AlterEgo::GW2API::EditorBuildSnapshot(draft);
    current["name"]=name;current["notes"]=notes;
    return current!=baseline||refs!=baselineRefs||!inheritedRefs.empty()||
        setId!=baselineSet||fashionId!=baselineFashion;
}
SavedBuild LoadoutDraft::GearResult() const{
    auto result=gearDialogDraft;
    // Inspection creates a provisional slot for the controls. Preserve real
    // recorded empty slots and explicit infusion observations.
    GearEdit::RemoveProvisionalGearSlot(result.gear,gearDialogSlot,gearDialogInsertedSlot);
    return result;
}
bool LoadoutDraft::GearDirty() const{
    return gearDialogOpen&&AlterEgo::GW2API::EditorBuildSnapshot(GearResult())!=gearDialogBaseline;
}
void LoadoutDraft::Close(){
    mode=false;dirty=false;isNewBuild=false;draftId.clear();error.clear();
    gearDialogOpen=false;gearSwitchSlot.clear();gearSwitchRequested=false;
}
bool LoadoutDraft::DiscardProvisional(const std::string& id,uint64_t revision){
    if(!AlterEgo::GW2API::RemoveSavedBuild(id,revision)){
        error="Could not discard the provisional Loadout. Library changed; draft retained.";
        return false;
    }
    Close();return true;
}
void LoadoutDraft::CommitPending(){
    if (savePending) {
        savePending = false;
        std::string saveError;
        if (mode && refsReady && AlterEgo::GW2API::SaveUnifiedLoadout(draft,setId,fashionId,refs,sharedKinds,draftRevision,inheritedRefs,sharedReferenceKinds,sourceRefreshSkillEvidence,baselineRefs,&saveError,&reviewedSkillPlan)) {
            draftId.clear();
            mode = false; dirty = false;
            isNewBuild = false;
            gearDialogOpen = false;
        } else {
            error=saveError.empty()?"Could not save Loadout. Check the library revision or component compatibility. Draft retained.":saveError+" Draft retained.";
            if(APIDefs)APIDefs->GUI_SendAlert(error.c_str());
        }
    }
}

}
