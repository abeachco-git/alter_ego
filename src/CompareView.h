#pragma once
#include "GW2API.h"
#include "CharacterSelectionCore.h"
#include "BuildCompareCore.h"
#include "imgui.h"

namespace AlterEgo::Live::RuntimeHost {struct ConfigurationEvidence;}
namespace AlterEgo::CompareView {
// Render-thread selection and navigation state; persisted by the existing
// session owner. The renderer borrows a frame-scoped adapter, never a worker.
struct State {
    std::string savedId;
    AlterEgo::CharacterIdentity::Selection selection; // empty = active (auto)
    bool manual = false;
    AlterEgo::CharacterIdentity::Selection previousSelection;
    int buildTab = -1;    // -1 follows active build tab
    int equipmentTab = 0;     // 0 follows active equipment tab
    bool showMatches = false;
    bool exactItems = false;
    AlterEgo::CharacterIdentity::Selection renderedSelection;
};
using Selection=CharacterIdentity::Selection;
using Roster=std::shared_ptr<const std::vector<Character>>;
struct Context {
    State& state;
    const std::string& currentCharacter;
    uint32_t liveSpecialization;
    const std::vector<int>& (*rosterOrder)(const Roster&);
    bool (*resolveSelection)(Selection&);
    bool (*matchesSelection)(const Selection&,const Character&);
    Selection (*selectIdentity)(const Character&);
    void (*markNavigation)();
    bool (*selectCharacterEntry)(const char*,bool,const std::string&,const std::string&,const char*,ImGuiSelectableFlags,const std::string&);
    void (*drawCharacterEntry)(ImDrawList*,ImVec2,ImVec2,const std::string&,const std::string&,const char*,bool);
    void (*characterActions)(const std::string&,const std::string&);
    bool (*beginSavedCombo)(const char*,const std::string&,const std::string&,uint32_t);
    bool (*selectSavedEntry)(const char*,bool,const std::string&,const std::string&,uint32_t,ImGuiSelectableFlags,const std::string&,bool);
    uint32_t (*savedEliteIcon)(const SavedBuild&);
    const char* (*gameModeLabel)(GameMode);
    void (*savedActions)(const SavedBuild&,const Character*);
    int (*activeBuildIndex)(const Character&);
    int (*activeEquipmentTab)(const Character&);
    int (*equipmentTabCount)(const Character&);
    bool (*hasLiveSpecMismatch)(const Character&);
    const char* (*specName)(uint32_t);
    std::string (*rankCandidate)(const Character&,int,int,const Live::RuntimeHost::ConfigurationEvidence&);
    void (*demandMetadata)(const SavedBuild&,const Character&,const BuildTemplate&,int);
    BuildComparison (*calculate)(const SavedBuild&,const Character&,const BuildTemplate&,int,bool,const Live::RuntimeHost::ConfigurationEvidence&);
    void (*savedWarnings)(const SavedBuild&);
    const EquipmentItem* (*findEquipment)(const Character&,const std::string&,int);
    void (*openInventory)(uint32_t);
    void (*componentMenu)(const std::string&,const std::string&);
    void (*openComponent)(const std::string&,const std::string&);
    void (*renderCompanion)(bool,uint32_t,const std::string&);
    void (*renderSkill)(uint32_t,float);
    void (*renderEntitySubmenu)(const std::string&,ChatLinkType,uint32_t);
    std::string (*encodeBuildLink)(const BuildTemplate&);
};
void Render(const Context& view,uint64_t visit);
}
