#pragma once
#include <string>
#include <vector>

struct ImVec2;
namespace AlterEgo {
struct Character;
namespace CharacterIdentity { struct Selection; }
namespace CharacterRefreshPicker {
// Render-thread-only picker state; canonical roster, identity and request owners unchanged.
ImVec2* Anchor();
void Open(const std::string& accountFilter,int (*selectedIndex)(const std::vector<Character>&));
void Render(const CharacterIdentity::Selection& selection,bool rosterFetching,bool& detailsFetched);
}
}
