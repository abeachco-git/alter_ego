#pragma once
#include "BuildCompareCore.h"
#include "CharacterLoadoutExpectation.h"
#include <string>
#include <vector>

namespace AlterEgo {
struct Character;
struct SavedBuild;
struct BuildTemplate;
namespace CharacterLoadoutRuntime {
// Shared read-only recognition and revision-scoped memo. Assignment and UI navigation stay with their owners.
int GetActiveBuildIndex(const Character& ch);
int GetActiveEquipmentTab(const Character& ch);
BuildComparison CalculateSavedVsLiveComparison(const SavedBuild& saved,const Character& liveCharacter,const BuildTemplate& live,int equipmentTab,bool compareExactItems);
const SavedBuild* FindCompatibleLoadout(const Character& ch,const std::string& id);
CharacterLoadout::Choice ExpectedLoadout(const Character& ch);
std::string BestCharacterLoadout(const Character& ch,int buildIndex,int equipTab);
struct ActiveSavedBuildMatch {
    std::string id,name,matchedId,tooltip;
    std::vector<std::string> warnings;
    bool show=false,full=false,explicitChoice=false;
    AlterEgo::RecognitionEvidence evidence;
};
const ActiveSavedBuildMatch& GetLoggedInSavedBuildMatch(const Character& ch);
}
}
