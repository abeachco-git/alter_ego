#pragma once
#include <windows.h>
#include "imgui.h"
#include "NavigationHistory.h"
#include "InventoryNavigationTypes.h"
#include "SkinFilters.h"
#include "ShoppingAcquisitionCore.h"
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>

// Typed navigation history and scroll state. The runtime supplies the
// per-page snapshot/restore and editor guard; this module owns history,
// scroll restoration, button presentation and queued input.
inline constexpr int StatisticsPage=8; // append-only session page ID
struct NavigationSnapshot {
    int page=0,collection=0,sub=0,buildTab=0,equipTab=0,category=0,sort=0,view=0;
    uint32_t record=0,achievement=0;
    std::string id,kind,second,search,account;
    AlterEgo::CharacterIdentity::Selection character,comparePrevious;
    bool first=false,other=false,manual=false;
    std::set<std::string> modes,componentKinds;
    Skinventory::SkinFilters skins;
    AlterEgo::Acquisition::PurchaseFilters purchases;
    AlterEgo::NativeAccounts::InventoryNavigation inventory;
    std::map<ImGuiID,float> scroll;
    bool SameDestination(const NavigationSnapshot& o) const;
};

struct NavigationUIState {
    AlterEgo::Navigation::History<NavigationSnapshot> history;
    std::optional<NavigationSnapshot> restore;
    int restoreFrames=0, intentFrames=0, pageRequest=-1;
};
bool MoveNavigationHistory(NavigationUIState& state,int direction,
                           void (*restorePage)(const NavigationSnapshot&));
ImGuiTabItemFlags NavigationDetailFlags(const NavigationUIState& state,int sub);
ImGuiTabItemFlags NavigationTabFlags(const NavigationUIState& state,int page);
void ResetNavigationInputScope();
void ClearNavigationInputRequest();
UINT NavigationWndProc(HWND,UINT,WPARAM,LPARAM);
void RenderNavigationControls(NavigationUIState& state,bool blocked,
                              void (*requestDirection)(int));
void EndNavigationFrame(NavigationUIState& state,int page,int skinTab,int characterTab,
                        bool switchingPage,bool (*blocked)(),NavigationSnapshot (*capture)());
