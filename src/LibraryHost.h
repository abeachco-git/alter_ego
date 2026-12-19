#pragma once
#include "GW2API.h"
#include "EditorLifecycle.h"
#include "FashionUI.h"
#include <optional>
#include <functional>
using NavigationIntent=AlterEgo::EditorLifecycle::NavigationIntent;
// Application integration only: navigation, preference persistence and identity
// qualification. The Library owns its own browse state and all editing drafts.
void MarkNavigation();
bool RequestUserNavigation(NavigationIntent intent);
// Callbacks own stable target identities, never borrowed draft/row references.
bool RequestLibraryEditorSwitch(std::function<bool()> available,std::function<void()> open,
    AlterEgo::EditorLifecycle::EditorSwitchScope scope={});
void RequestLibraryRecord(int collection,const std::string& id,const std::string& kind={});
std::optional<AlterEgo::CharacterIdentity::Address> CharacterAddressFor(const AlterEgo::Character& ch);
std::optional<AlterEgo::CharacterIdentity::Address> ResolveSourceIdentity(
    const AlterEgo::CharacterIdentity::Provenance& provenance);
std::optional<AlterEgo::Character> BoundCharacter(const std::optional<AlterEgo::CharacterIdentity::Address>& target);
bool SaveSettings();
bool SaveSession();
void NavigateToLibraryCollection(int collection);
void NavigateToCharacterLoadoutCompare(const AlterEgo::Character& ch,const AlterEgo::SavedBuild& saved);
bool CanPreviewInGame();
void PieUI_PreviewChatLink(const std::string& chatCode);
void OpenInventoryItem(uint32_t id);
AlterEgo::FashionView::Controller& FashionController();
bool ChatAddonConnected();
