#pragma once
#include <memory>
#include <string>
#include <vector>
#include "SettingsStore.h"
namespace AlterEgo {
struct Character;
namespace CharacterRosterOrder {
using Roster=std::shared_ptr<const std::vector<Character>>;
using PreferenceWriter=bool(*)(const std::string&,const nlohmann::json&,Settings::RestoreState);
// Render-owned order derived from the immutable roster publication.
const std::vector<int>& DisplayOrder();
Roster CurrentRoster();
void InvalidateRoster();
void MarkLoginChanged();
int Mode();
bool Direction();
void SetMode(int mode);
void SetDirection(bool direction);
void Rebuild(const Roster& roster);
void Ensure(const Roster& roster);
void MoveCustom(int source,int destination,const std::string& account,const Roster& roster);
bool SaveConfig(PreferenceWriter write);
void LoadConfig();
void ResetRestoreQualification();
}
}
