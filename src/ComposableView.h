#pragma once
// Private composable editor and collection boundary. Existing GW2API owns commits.
#include "LibraryView.h"
namespace AlterEgo::LibraryView {
using ComponentJson=nlohmann::json;
const ComponentJson& ComponentUISnapshot(bool renew=false);
const ComponentJson* ComponentUIFind(const ComponentJson& doc,
                                            const std::string& kind,
                                            const std::string& id);
std::string ComponentUIProfession(const std::string& kind,const ComponentJson& data,const std::string& id={});
std::shared_ptr<const AlterEgo::SpecializationInfo> ComponentUIElite(const std::string& kind,const ComponentJson& data);
std::string ComponentUIProfessionName(const std::string& kind,const ComponentJson& item);
bool ComponentUISelectable(const std::string& kind,const ComponentJson& item,
    const std::string& trailing,const std::string& stableId,bool selected,bool defaultFocus=false);
int ComponentUIEffectiveLoadoutCount(const std::string& kind,const std::string& id);
int ComponentUIUsage(const ComponentJson& doc, const std::string& kind,
                             const std::string& id);
void ComponentRowMenu(const ComponentJson& doc,const std::string& kind,const ComponentJson& item,bool reference=false,bool mutableActions=true);
void ComponentUIOpenLibrary(const std::string& kind,const std::string& id,bool preserveFilters=false);
void PastePortableLoadout();
void CopyPortableLoadout(const std::string& loadoutId);
void RenderLoadoutComponentSelectors(const std::string& loadoutId);
void RenderComponentNameEditor();
void RenderComponentSlotEditor();
void RenderReferenceEditor();
void RenderLoadoutSaveReview();
void RenderComponentLibrary();
void RenderEquipmentSetNameEditor();
void RenderSeparateEquipmentSetEditor();
void RenderEquipmentSetLibrary();
void ProcessComponentUICommand();
bool ComposableEditorOpen();
bool ComposableBeforeWindowVisualDemand();
bool ComposableEditorSaving();
bool ComposableEditorDirty();
void DiscardComposableEditors();
void RevealCapturedComponent(int kind,const std::string& id,bool clearName);
void CaptureComposableNavigation(NavigationSnapshot& s);
void RestoreComposableNavigation(const NavigationSnapshot& s);
}
