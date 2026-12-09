#include "UIControls.h"
#include "AccountIdentity.h"
#include "RecordSelectionCore.h"
#include "CallbackLifetime.h"
#include "UiCallbackInbox.h"
#include "BackgroundWorkers.h"
#include "StartupCoordinator.h"
#include "StartupPersonalCore.h"
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <string>
#include <vector>
#include <deque>
#include <cstring>
#include <sstream>
#include <algorithm>
#include <numeric>
#include <unordered_set>
#include <set>
#include <mutex>
#include <thread>
#include <fstream>
#include <filesystem>
#include <stdexcept>
#include <chrono>
#include <ctime>
#include <cctype>
#include <atomic>
#include <functional>
#include <memory>

#include "nexus/Nexus.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "GW2API.h"
#include "FashionModel.h"
#include "BuildCompareCore.h"
#include "LoadoutAlertCore.h"
#include "CharacterLoadoutExpectation.h"
#include "ComposableSemantics.h"
#include "NativeLibraryEditing.h"
#include "InfusionMatchCore.h"
#include "InfusionTotalsCore.h"
#include "SnowCrowsImport.h"
#include "MetaBattleImport.h"
#include "BuildRelayPolicy.h"
#include "CharacterActivityStore.h"
#include "BackupZip.h"
#include "CharacterOrderCore.h"
#include "CharacterRosterSearch.h"
#include "CharacterRosterLayout.h"
#include "StatisticsView.h"
#include "StatisticsMosaicSettings.h"
#include "InventorySource.h"
#include "CharacterSelectionCore.h"
#include "CharacterCoordination.h"
#include "EditorLifecycle.h"
#include "AutoRefreshPolicy.h"
#include "FontResolve.h"
#include "FontManager.h"
#include "FontRenderScope.h"
#include "IconManager.h"
#include "ChatLink.h"
#include "NativeProgress.h"
#include "SpecDescriptions.h"
#include "SkinCache.h"
#include "OwnedSkins.h"
#include "Commerce.h"
#include "CommercePriceCore.h"
#include "PublicCatalog.h"
#include "PublicSeedRuntime.h"
#include "WikiSeedStartup.h"
#include "WikiEventRuntime.h"
#include "WikiConsumerRuntime.h"
#include "AcquisitionRuntime.h"
#include "SkinSearchCore.h"
#include "SkinFilters.h"
#include "SkinventoryView.h"
#include "NavigationUI.h"
#include "SettingsView.h"
#include "ComparisonRuntime.h"
#include "CharacterDetailView.h"
#include "LibraryDraft.h"
#include "LibraryView.h"
#include "LibraryHost.h"
using namespace AlterEgo::LibraryView;
using AlterEgo::CharacterDetailView::FindEquipment;
using AlterEgo::CharacterDetailView::BuildWardrobeLink;
using AlterEgo::CharacterDetailView::DemandVisibleEquipmentMetadata;
#include "CompareView.h"
#include "LibraryModeFilter.h"
#include "WikiImage.h"
#include "HttpClient.h"
#include "ApiActivity.h"
#include "ArenaNetTransport.h"
#include <nlohmann/json.hpp>
#include "AddonShared.h"
#include "ItemPresentation.h"
#include "InfusionTotalsView.h"
#include "EquipmentLayout.h"
#include "CatalogPresentation.h"
#include "CharacterToolsCore.h"
#include "Clears.h"
#include "VaultReminderUI.h"
#include "CompletionTheme.h"
#include "EquipmentTabCore.h"
#include "EquipmentChoiceCore.h"
#include "GearEditCore.h"
#include "ComponentGearEditCore.h"
#include "SkillEditCore.h"
#include "SourceRefreshCore.h"
#include "RefreshUI.h"
#include "CacheDatabase.h"
#include "AchievementCatalogCache.h"
#include "AchievementNamesCore.h"
#include "AchievementDefinitionOwner.h"
#include "AchievementView.h"
#include "AchievementRuntime.h"
#include "AdditionalCatalogStore.h"
#include "UntrustedInput.h"
#include "RevisionSnapshot.h"
#include "WikiFreshness.h"
#include "WikiMetadataCache.h"
#include "StoragePaths.h"
#include "SettingsStore.h"
#include "RetrievalPreferences.h"
#include "GameMemory.h"
#include "FastLoadUIState.h"
#include "NativeAccounts.h"
#include "CharacterPreferenceStore.h"
#include "CharacterOrderStore.h"
#include "PetOwnership.h"
#include "BuildInfo.h"

// Version constants
#define V_MAJOR 1
#define V_MINOR 1
#define V_BUILD 2
#define V_REVISION 1 // Local saved-vs-live comparison build

// Quick Access icon identifiers
#define QA_ID "QA_ALTER_EGO"
#define TEX_ICON "TEX_ALTER_EGO_ICON"
#define TEX_ICON_HOVER "TEX_ALTER_EGO_ICON_HOVER"
#define TEX_ICON_ALERT "TEX_ALTER_EGO_ICON_ALERT"
#define TEX_ICON_ALERT_HOVER "TEX_ALTER_EGO_ICON_ALERT_HOVER"
#define QA_INVENTORY_ID "QA_ALTER_EGO_INVENTORY"
#define TEX_INVENTORY_ICON "TEX_ALTER_EGO_INVENTORY"
#define TEX_INVENTORY_HOVER "TEX_ALTER_EGO_INVENTORY_HOVER"
#include "InventoryShortcutArtwork.h"
#include "AlterEgoAlertArtwork.h"

// --- Normal icon ---
static const unsigned char ICON_NORMAL[] = {
    0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52,
    0x00, 0x00, 0x00, 0x20, 0x00, 0x00, 0x00, 0x20, 0x08, 0x06, 0x00, 0x00, 0x00, 0x73, 0x7a, 0x7a,
    0xf4, 0x00, 0x00, 0x08, 0x78, 0x49, 0x44, 0x41, 0x54, 0x78, 0xda, 0xed, 0x96, 0x5b, 0x6c, 0x23,
    0x57, 0x19, 0xc7, 0xff, 0xe7, 0xcc, 0xdd, 0x63, 0x8f, 0xed, 0xd8, 0xb1, 0x1d, 0xc7, 0x4e, 0x9c,
    0xd8, 0xd9, 0x26, 0xe9, 0x36, 0xd9, 0xdd, 0xb6, 0xbb, 0xa5, 0x2d, 0x65, 0x5b, 0xd4, 0x0b, 0x6a,
    0x41, 0x2a, 0x05, 0x04, 0x68, 0x5b, 0x84, 0xc4, 0x22, 0x24, 0x24, 0x78, 0x40, 0x45, 0x08, 0xf1,
    0x80, 0x90, 0x50, 0x79, 0x00, 0xfa, 0x80, 0xe0, 0x89, 0x4a, 0x54, 0x3c, 0x70, 0x95, 0x0a, 0x2b,
    0x54, 0xa9, 0x52, 0x8b, 0xba, 0xec, 0xb6, 0xdd, 0xed, 0xb6, 0x6c, 0xb3, 0xbb, 0xb9, 0x27, 0x76,
    0xe2, 0x24, 0xbe, 0xdf, 0x62, 0x3b, 0xe3, 0x99, 0xf1, 0xcc, 0x19, 0x1e, 0x96, 0x4a, 0xed, 0xb2,
    0xc9, 0x8a, 0x27, 0x78, 0xe8, 0xf7, 0x76, 0x8e, 0x66, 0xce, 0xf7, 0xd3, 0xff, 0xfb, 0xce, 0x77,
    0xfe, 0xc0, 0x47, 0xf1, 0x3f, 0x0e, 0xee, 0x56, 0x1f, 0x04, 0xfd, 0x5e, 0x5e, 0x12, 0x79, 0xea,
    0x51, 0x24, 0xaa, 0xf9, 0x3c, 0x3e, 0x9f, 0x2a, 0x7b, 0x3c, 0x1e, 0xc9, 0xde, 0xd3, 0x4d, 0x06,
    0x00, 0xb2, 0x2c, 0x8a, 0x87, 0x6f, 0x1b, 0x19, 0x7e, 0xec, 0xe4, 0xd1, 0xd3, 0x3d, 0xc3, 0x6a,
    0x70, 0x1c, 0x75, 0x27, 0xd3, 0x89, 0x87, 0x3e, 0xf5, 0xe0, 0xb1, 0xaf, 0x0d, 0x45, 0x07, 0xdc,
    0x72, 0x75, 0x77, 0xeb, 0xbe, 0xe3, 0x93, 0xf7, 0xe5, 0xf2, 0x95, 0x3c, 0x25, 0x04, 0xee, 0x0d,
    0xe7, 0x93, 0xfd, 0x12, 0x4b, 0xa2, 0x40, 0x9e, 0x7c, 0xf4, 0xc4, 0x23, 0x9f, 0x7e, 0xf8, 0xc4,
    0x73, 0x94, 0x77, 0x25, 0x66, 0xbb, 0xbc, 0xa6, 0xa9, 0x23, 0x9a, 0x2a, 0x8b, 0xbb, 0x5d, 0x3d,
    0xf7, 0xe6, 0x3b, 0x2b, 0x3f, 0x7b, 0xf7, 0xca, 0xda, 0xb9, 0xc9, 0x74, 0xfc, 0xd4, 0x68, 0x22,
    0x3a, 0x3d, 0x3c, 0x14, 0xf2, 0x67, 0x46, 0xa3, 0x0f, 0xd8, 0x36, 0x43, 0xb1, 0xd2, 0x28, 0x67,
    0xf3, 0x65, 0x26, 0x09, 0xbc, 0x5a, 0x69, 0xb4, 0x5f, 0x64, 0x8c, 0xe5, 0x7f, 0xfc, 0x8b, 0x3f,
    0xff, 0x94, 0xa3, 0x14, 0x0e, 0x63, 0x07, 0x03, 0x10, 0x42, 0x20, 0x0a, 0x1c, 0xfd, 0xfa, 0x97,
    0x1e, 0xfb, 0xd6, 0x57, 0xbf, 0xf8, 0xe0, 0xf3, 0x5d, 0xdd, 0x84, 0x6d, 0xdb, 0xf0, 0x79, 0x3d,
    0x20, 0x04, 0x70, 0x6c, 0xc6, 0xda, 0xdd, 0x1e, 0xa5, 0x94, 0x82, 0xe7, 0x28, 0x33, 0xad, 0x7e,
    0xdb, 0xb4, 0xfa, 0x81, 0xc4, 0x50, 0x18, 0x00, 0xb1, 0x15, 0x59, 0x84, 0xa2, 0x08, 0x7c, 0xb7,
    0x63, 0x60, 0x6e, 0x29, 0x87, 0x7b, 0xef, 0x9a, 0x42, 0x4f, 0x37, 0x97, 0x4e, 0x7f, 0xef, 0x97,
    0x4f, 0x9c, 0x7f, 0x7b, 0x71, 0x9d, 0x10, 0x02, 0xd7, 0x75, 0x6f, 0x0e, 0xc0, 0x71, 0x14, 0x8e,
    0xc3, 0x70, 0xf7, 0x6c, 0x26, 0xfd, 0x83, 0x6f, 0x7f, 0x61, 0x6d, 0x30, 0x1c, 0xb0, 0x2f, 0x5f,
    0xcd, 0x32, 0xc7, 0x61, 0xbc, 0x57, 0x95, 0xe0, 0xf7, 0xa9, 0x68, 0x77, 0x74, 0xba, 0x53, 0xae,
    0xb3, 0x5e, 0xaf, 0x6f, 0xa9, 0xaa, 0x24, 0x06, 0x7c, 0x0a, 0xcd, 0xa4, 0xe2, 0x4c, 0x51, 0x44,
    0x48, 0xa2, 0x40, 0x8b, 0x95, 0x16, 0xbc, 0x1e, 0x89, 0x4d, 0x4d, 0x24, 0x21, 0xf0, 0x1c, 0xcd,
    0xef, 0x54, 0xad, 0x63, 0x77, 0xa4, 0xc5, 0x2b, 0x0b, 0x1b, 0x2b, 0x4f, 0x9e, 0x7e, 0xee, 0x48,
    0x36, 0x5f, 0xee, 0x7d, 0x30, 0x27, 0xbd, 0x99, 0xfc, 0x1e, 0x45, 0xf6, 0x74, 0xbb, 0x86, 0x05,
    0xc6, 0xa8, 0x2a, 0x4b, 0x7c, 0x24, 0xa4, 0xd1, 0xc3, 0x87, 0x46, 0x68, 0x50, 0x53, 0x69, 0x3c,
    0x36, 0x80, 0x07, 0x8e, 0xdf, 0x4e, 0x63, 0x83, 0x7e, 0xd9, 0x30, 0x2c, 0x94, 0xab, 0x2d, 0x76,
    0x75, 0x69, 0x93, 0xf6, 0x6d, 0x46, 0x05, 0x9e, 0x43, 0xbf, 0x6f, 0xa3, 0xdd, 0xe9, 0xd1, 0xbf,
    0xbe, 0x72, 0x91, 0xb6, 0x76, 0xf7, 0x10, 0x09, 0x07, 0xc4, 0x5a, 0xb3, 0xa3, 0xcf, 0xcc, 0x4e,
    0x1c, 0x9a, 0x99, 0x4a, 0x1d, 0xbd, 0x31, 0x17, 0xff, 0xa1, 0xd5, 0xbf, 0x95, 0xd1, 0x0d, 0xb3,
    0x76, 0xe4, 0x8e, 0x71, 0x63, 0x22, 0x93, 0xd4, 0xee, 0x39, 0x71, 0x3b, 0x5b, 0x58, 0xc8, 0xe1,
    0xec, 0x5b, 0xf3, 0x38, 0x7e, 0x64, 0x02, 0x5d, 0xdd, 0x40, 0x30, 0xe0, 0xc5, 0x54, 0x26, 0x89,
    0xde, 0x7c, 0x96, 0xba, 0x8c, 0x21, 0x14, 0xf0, 0x61, 0x7e, 0x39, 0x0f, 0x59, 0x12, 0x90, 0x4a,
    0x44, 0x70, 0xe7, 0x4c, 0x06, 0xf5, 0x46, 0x07, 0x8b, 0x6b, 0x79, 0x3c, 0x78, 0xef, 0x0c, 0x4a,
    0x95, 0x26, 0x78, 0x8e, 0x32, 0x55, 0x91, 0x71, 0x20, 0x00, 0xa1, 0x14, 0x60, 0x0c, 0xc7, 0xef,
    0x48, 0xa7, 0xa6, 0x8f, 0x4f, 0x69, 0xcc, 0x72, 0x6c, 0x18, 0x16, 0x3f, 0x96, 0x88, 0x62, 0x3d,
    0x5e, 0xc6, 0x4a, 0xb6, 0x80, 0xc1, 0x90, 0x86, 0x42, 0xa9, 0x8e, 0x80, 0x5f, 0xc5, 0xf4, 0x44,
    0x02, 0x3d, 0xc3, 0x84, 0xcf, 0xeb, 0x41, 0x46, 0x55, 0xd0, 0x68, 0xb5, 0x51, 0xaa, 0x34, 0xb1,
    0x55, 0xa8, 0x42, 0x91, 0x25, 0xa8, 0x1e, 0x05, 0xc5, 0x4a, 0x83, 0xa9, 0x1e, 0x45, 0xce, 0xe6,
    0x4b, 0x74, 0xa7, 0x5c, 0xcf, 0xde, 0x08, 0xf0, 0xa1, 0x12, 0x38, 0x8e, 0x03, 0x42, 0x08, 0xb9,
    0xff, 0xfe, 0x99, 0x27, 0x20, 0x49, 0x70, 0xac, 0x3e, 0x23, 0x0e, 0x43, 0xbb, 0xab, 0x23, 0x16,
    0xf6, 0x23, 0x16, 0x09, 0x82, 0x10, 0x80, 0x52, 0x82, 0xd5, 0x5c, 0x11, 0xdb, 0xc5, 0x1a, 0x34,
    0x9f, 0x17, 0xb5, 0x7a, 0x1b, 0xd7, 0x96, 0x36, 0xb0, 0xb9, 0x55, 0xc5, 0x7b, 0x0b, 0x39, 0x54,
    0xeb, 0x6d, 0x24, 0xe3, 0x61, 0xc4, 0x06, 0x03, 0x98, 0x5f, 0xd9, 0xa2, 0xae, 0xcb, 0xac, 0xd5,
    0x6c, 0x11, 0xdb, 0xc5, 0x3a, 0x39, 0x10, 0xc0, 0x75, 0x5d, 0xf8, 0x54, 0x99, 0xf6, 0x0d, 0x33,
    0xb9, 0x70, 0x7e, 0x0e, 0x9d, 0x6a, 0x13, 0x2e, 0x01, 0xf6, 0x74, 0x13, 0xad, 0xf6, 0x1e, 0x14,
    0x59, 0x02, 0x63, 0x2e, 0x08, 0xa1, 0x08, 0x68, 0x2a, 0x8a, 0x95, 0x26, 0x28, 0x05, 0xee, 0x39,
    0x76, 0x08, 0xd1, 0x48, 0x10, 0xc9, 0x78, 0x18, 0xcf, 0x3c, 0x75, 0x12, 0x43, 0xd1, 0x01, 0x2c,
    0xad, 0x6d, 0xc3, 0x61, 0x0c, 0xb3, 0x53, 0x29, 0x56, 0x2c, 0x37, 0x44, 0xb8, 0x6e, 0x2b, 0xa0,
    0xa9, 0xc6, 0x81, 0x00, 0x00, 0x20, 0x08, 0x3c, 0xf6, 0xba, 0x86, 0xd2, 0xa8, 0xb5, 0xb0, 0xbd,
    0x53, 0x45, 0xdf, 0xb4, 0x90, 0x1e, 0x1f, 0x86, 0xc3, 0x5c, 0x5c, 0xbc, 0xbc, 0x8c, 0x64, 0x7c,
    0x10, 0xa1, 0xa0, 0x0f, 0xe5, 0x6a, 0x0b, 0x7e, 0x4d, 0x45, 0xa1, 0xd4, 0x80, 0x2c, 0x8b, 0x48,
    0x8f, 0xc4, 0x90, 0x4a, 0x46, 0xb1, 0xba, 0x51, 0xc2, 0x5b, 0xef, 0x2e, 0x61, 0x6b, 0xa7, 0x06,
    0x91, 0xe7, 0x51, 0xa9, 0xef, 0x62, 0x6d, 0xb3, 0x44, 0x25, 0x99, 0x6f, 0x52, 0x8e, 0x5a, 0x07,
    0x37, 0x21, 0x80, 0x93, 0x1f, 0x3b, 0x3c, 0xf9, 0x95, 0x2f, 0x3f, 0xf2, 0xb9, 0x76, 0x47, 0x67,
    0x03, 0x61, 0xbf, 0x28, 0x08, 0x3c, 0x2c, 0xdd, 0x04, 0x47, 0x09, 0xc6, 0x92, 0x11, 0x10, 0x42,
    0x10, 0x8b, 0x04, 0x50, 0xac, 0x36, 0xd1, 0x6c, 0x75, 0xb1, 0x9a, 0x2d, 0x60, 0x2a, 0x93, 0x80,
    0xcd, 0x1c, 0x98, 0xa6, 0x0d, 0x4a, 0x29, 0xa6, 0x32, 0x09, 0xa4, 0x92, 0x51, 0x38, 0x94, 0x60,
    0x25, 0xb7, 0x63, 0x25, 0xa2, 0x21, 0x79, 0x61, 0x2d, 0xff, 0x97, 0xb9, 0xf9, 0x9c, 0x7e, 0x20,
    0x40, 0x34, 0xec, 0xe7, 0x7e, 0xf4, 0xec, 0xa9, 0x17, 0x14, 0xaf, 0x02, 0xc9, 0xeb, 0x61, 0x84,
    0x23, 0xb4, 0x5b, 0x6b, 0xa3, 0x5e, 0x6b, 0x62, 0x63, 0xab, 0x82, 0x99, 0xe9, 0x14, 0x82, 0x7e,
    0x2f, 0x36, 0xb7, 0x2b, 0x28, 0x94, 0x1a, 0xb0, 0xac, 0x3e, 0xac, 0xbe, 0x83, 0xd7, 0xde, 0xb8,
    0x82, 0xc7, 0x3f, 0x79, 0x17, 0x14, 0x89, 0x61, 0x4f, 0x37, 0x30, 0x10, 0xf4, 0x22, 0x1c, 0x09,
    0x40, 0x0c, 0x07, 0x10, 0x0c, 0xf8, 0xa8, 0x20, 0x09, 0x00, 0xc7, 0xc5, 0x14, 0x59, 0x24, 0xa6,
    0xd5, 0x77, 0xf7, 0x7d, 0x0b, 0x24, 0x51, 0xa4, 0xc1, 0x80, 0xfa, 0xb8, 0x4a, 0xe9, 0xa1, 0x78,
    0x6c, 0x80, 0x30, 0xcb, 0x26, 0xa5, 0x42, 0x1d, 0x9b, 0x85, 0x1a, 0xea, 0xcd, 0x36, 0x08, 0x21,
    0x38, 0x34, 0x3e, 0x8c, 0x6c, 0xbe, 0x84, 0xad, 0x42, 0x15, 0xbb, 0x1d, 0x1d, 0x84, 0x10, 0xb4,
    0xdb, 0x3a, 0xea, 0xad, 0x0e, 0x06, 0x43, 0x1a, 0xbc, 0xaa, 0x8c, 0x9e, 0x61, 0x41, 0xa4, 0x1c,
    0x04, 0x81, 0x87, 0xa2, 0xca, 0x84, 0x12, 0xea, 0x24, 0xe3, 0xa1, 0xd9, 0x37, 0x2e, 0x2c, 0xfc,
    0x76, 0x35, 0x57, 0x68, 0xee, 0x0b, 0xd0, 0x33, 0x2c, 0xd7, 0xb2, 0xfa, 0xf5, 0x13, 0xc7, 0x6e,
    0x7b, 0xc6, 0x23, 0xf2, 0x26, 0x25, 0x94, 0x5f, 0xdf, 0x2c, 0xc1, 0x75, 0x19, 0x7a, 0x86, 0x85,
    0x6c, 0xbe, 0x84, 0x9e, 0x69, 0x21, 0x1a, 0x0e, 0x40, 0xf3, 0x29, 0x48, 0x25, 0x63, 0xb8, 0xba,
    0xb8, 0x81, 0xe3, 0xb3, 0x19, 0x88, 0xb2, 0x88, 0xb7, 0xde, 0x5d, 0xc6, 0x64, 0x7a, 0x18, 0x82,
    0xc0, 0xc3, 0xe7, 0xf5, 0xc0, 0x31, 0x2c, 0x78, 0x14, 0xc9, 0x75, 0x4c, 0xdb, 0x3d, 0x77, 0x7e,
    0xee, 0xf2, 0x99, 0x57, 0x2f, 0xfd, 0x6e, 0xa7, 0x54, 0xdf, 0x3d, 0xb0, 0x07, 0x98, 0x8b, 0x6b,
    0xf1, 0xd8, 0x00, 0x36, 0xb7, 0x2b, 0x54, 0x14, 0x05, 0x66, 0xf4, 0x4c, 0x4a, 0xf9, 0xeb, 0xbd,
    0x5a, 0xa9, 0xed, 0x42, 0xf3, 0x2a, 0x00, 0x21, 0x88, 0x84, 0x03, 0x08, 0x6a, 0x2a, 0xfa, 0x76,
    0x1f, 0x96, 0x69, 0x83, 0x17, 0x38, 0xf8, 0x35, 0x0f, 0x96, 0xd6, 0xb6, 0x31, 0x35, 0x91, 0x84,
    0x69, 0xf5, 0xb1, 0xa7, 0x9b, 0x76, 0x30, 0xe4, 0x47, 0xa7, 0xd3, 0xb5, 0x7e, 0xfe, 0xc2, 0x99,
    0x6f, 0xbe, 0xfd, 0xde, 0x4a, 0x9e, 0x52, 0x0a, 0xf6, 0x81, 0x07, 0xe9, 0x3f, 0x6e, 0x81, 0xcf,
    0x2b, 0x87, 0x24, 0x49, 0x84, 0xed, 0x38, 0xa8, 0x35, 0xda, 0xb4, 0x6b, 0x98, 0x68, 0xed, 0xea,
    0xa8, 0x35, 0xdb, 0xd0, 0x7c, 0x1e, 0xf8, 0x7d, 0x2a, 0xc2, 0x41, 0x1f, 0x06, 0x43, 0x7e, 0xb4,
    0x3b, 0x3a, 0x08, 0x08, 0x24, 0x49, 0x40, 0x72, 0x28, 0x84, 0x87, 0xef, 0x9f, 0x85, 0x69, 0xf6,
    0xf1, 0xca, 0xd9, 0xcb, 0x58, 0x5c, 0xdd, 0x82, 0xeb, 0x32, 0x9e, 0xf7, 0xab, 0xfc, 0xe5, 0xab,
    0xeb, 0x2f, 0xff, 0xe3, 0xc2, 0xc2, 0x25, 0x8e, 0xa3, 0x60, 0xae, 0x7b, 0xf0, 0x2d, 0x48, 0x0c,
    0x85, 0x0e, 0xc1, 0x65, 0xac, 0x58, 0x69, 0xb2, 0x7a, 0xa3, 0xcb, 0x40, 0x09, 0x7c, 0x1e, 0x99,
    0xf2, 0x94, 0xc3, 0xdd, 0x33, 0x13, 0x08, 0x0f, 0x68, 0xb0, 0xfb, 0x0e, 0x38, 0x4a, 0xb0, 0x53,
    0xaa, 0xe3, 0xea, 0xd2, 0x06, 0x1e, 0xfd, 0xc4, 0x51, 0xc8, 0x92, 0x88, 0x91, 0xf8, 0x20, 0xa2,
    0x83, 0x01, 0xbc, 0x76, 0x7e, 0x0e, 0x7f, 0xfa, 0xdb, 0x79, 0x3b, 0x1a, 0x09, 0xfe, 0xfe, 0x14,
    0x73, 0x3f, 0x93, 0xdb, 0xac, 0x6c, 0xb6, 0xbb, 0x3a, 0xe3, 0x79, 0x0e, 0x70, 0xd9, 0xc1, 0x00,
    0xf3, 0x2b, 0x5b, 0x5b, 0x85, 0x72, 0x93, 0x96, 0x6a, 0xbb, 0x46, 0xbf, 0x6f, 0xcb, 0x3c, 0xcf,
    0x61, 0xb3, 0xd8, 0x65, 0x1f, 0xbf, 0x6b, 0x92, 0x8e, 0x26, 0xa3, 0xb0, 0xcc, 0x3e, 0x5c, 0xb8,
    0x58, 0xc9, 0x16, 0x30, 0xb7, 0xb0, 0x81, 0x63, 0x87, 0xd3, 0x48, 0x0c, 0x85, 0x01, 0x42, 0xd0,
    0x68, 0x75, 0x20, 0x8a, 0x02, 0xee, 0x3c, 0x9c, 0xd6, 0x4b, 0xd5, 0x96, 0xe7, 0xf9, 0x5f, 0x9f,
    0xf9, 0xce, 0x8b, 0x7f, 0xf8, 0xfb, 0xe9, 0xf4, 0xd8, 0xd0, 0x30, 0x21, 0x04, 0x8e, 0xc3, 0x70,
    0xcb, 0x41, 0xb4, 0x9e, 0x2b, 0x2c, 0x2c, 0xae, 0x6f, 0xb7, 0x7c, 0xaa, 0x12, 0xd8, 0x29, 0xd4,
    0x2a, 0xaf, 0x9d, 0xbb, 0xf2, 0x8d, 0xc5, 0x95, 0xed, 0x9f, 0xc4, 0x63, 0x21, 0x50, 0x4a, 0xac,
    0x9e, 0xd9, 0xc7, 0xdb, 0x73, 0x6b, 0x38, 0x7b, 0x61, 0x1e, 0x99, 0xb1, 0x38, 0x92, 0xf1, 0x30,
    0x24, 0x51, 0x40, 0x2c, 0x12, 0x00, 0xaf, 0x48, 0xa8, 0x54, 0x9b, 0xcc, 0xb2, 0xfb, 0xfc, 0x54,
    0x26, 0x09, 0x8e, 0x52, 0xa3, 0x5c, 0xdf, 0x35, 0xde, 0x7c, 0x67, 0x69, 0xdd, 0x75, 0xdd, 0x0f,
    0xf9, 0x80, 0x7d, 0x15, 0xa8, 0x36, 0x3a, 0x7b, 0xbf, 0xfa, 0xcd, 0xcb, 0xb3, 0xe1, 0x01, 0xed,
    0xc4, 0xda, 0x46, 0xf1, 0xf5, 0xcd, 0xed, 0x6a, 0xf5, 0xf3, 0x8f, 0xdf, 0xfb, 0x6c, 0xb7, 0xab,
    0xa3, 0x58, 0x32, 0xd8, 0x5a, 0xbe, 0x84, 0x73, 0x17, 0xe7, 0xaf, 0xcf, 0xfa, 0x48, 0x10, 0xb1,
    0x48, 0x00, 0x94, 0x52, 0x58, 0x7d, 0x07, 0xb7, 0x4f, 0xa7, 0x60, 0x8c, 0xc7, 0xe9, 0xa5, 0x0b,
    0xf3, 0x18, 0x1f, 0x8d, 0x62, 0x66, 0x72, 0x74, 0xe0, 0xf5, 0x0b, 0xf3, 0xed, 0x1b, 0x1b, 0xef,
    0x96, 0x9e, 0xb0, 0x5c, 0x6d, 0xed, 0xe6, 0xf2, 0xe5, 0x85, 0xdd, 0xb6, 0xae, 0x27, 0x86, 0x42,
    0xa3, 0x4f, 0x7f, 0xf6, 0xa1, 0x97, 0x5c, 0xd7, 0x75, 0x96, 0x73, 0x45, 0x61, 0x7e, 0x79, 0x83,
    0xc8, 0xb2, 0x8c, 0xc9, 0x74, 0x02, 0x92, 0xc8, 0x63, 0x65, 0xbd, 0x80, 0xf9, 0x95, 0x3c, 0xd6,
    0x37, 0x8a, 0xc8, 0xae, 0x6d, 0xa3, 0xb3, 0x67, 0x22, 0x93, 0x8a, 0xb9, 0x91, 0xb0, 0x9f, 0xba,
    0xae, 0x6b, 0xbd, 0x7a, 0x7e, 0xee, 0x55, 0xdb, 0x76, 0x40, 0xf6, 0x31, 0x7f, 0xfc, 0xcd, 0x36,
    0x29, 0xa5, 0xb8, 0x6e, 0x9d, 0x18, 0xd2, 0xa3, 0xb1, 0x23, 0x63, 0x23, 0x11, 0xbe, 0x58, 0x6d,
    0x58, 0x9d, 0xee, 0x1e, 0xd5, 0xbc, 0x2a, 0x42, 0x03, 0x1a, 0x6a, 0x8d, 0x36, 0xe6, 0x97, 0xf3,
    0xa0, 0x1c, 0x81, 0x24, 0x0a, 0x70, 0xe1, 0xa2, 0xdf, 0x77, 0xa0, 0x65, 0x77, 0x70, 0x6d, 0xc0,
    0x6f, 0x25, 0xe3, 0xe1, 0x2e, 0xa5, 0x64, 0x8c, 0xe3, 0x38, 0x02, 0xd8, 0xee, 0x7e, 0xde, 0x73,
    0x5f, 0x53, 0x4a, 0x09, 0x01, 0x73, 0x5d, 0x8c, 0x25, 0xa3, 0xfe, 0x53, 0x4f, 0x3e, 0x70, 0xa9,
    0xa3, 0x1b, 0x13, 0x84, 0x10, 0xbb, 0xd7, 0x33, 0x79, 0xcb, 0xb2, 0x91, 0x1c, 0x0e, 0x63, 0x30,
    0xe4, 0x07, 0xcf, 0x71, 0xa0, 0x94, 0x40, 0x91, 0x44, 0x10, 0x4a, 0x59, 0xbb, 0xb3, 0x47, 0x8b,
    0x95, 0xe6, 0xfa, 0xb5, 0xa5, 0x8d, 0x1f, 0xbe, 0x72, 0xf6, 0xbd, 0x3f, 0xea, 0x86, 0x65, 0xdd,
    0xe8, 0x03, 0x6f, 0xa9, 0xc0, 0xf5, 0x81, 0xe4, 0x42, 0x96, 0x04, 0xf2, 0xf4, 0x53, 0x27, 0xbf,
    0x3b, 0x3d, 0x91, 0x48, 0xe6, 0xb6, 0x2b, 0x8c, 0xe7, 0x38, 0x6a, 0x33, 0xc6, 0x42, 0x9a, 0x97,
    0x8e, 0xa5, 0x62, 0x10, 0x28, 0x07, 0xc6, 0x1c, 0x10, 0x42, 0x40, 0x39, 0x0a, 0x91, 0xe7, 0x21,
    0x4a, 0x82, 0xad, 0x79, 0x95, 0xb1, 0x52, 0xab, 0xfb, 0xf4, 0xb5, 0xe5, 0xad, 0x33, 0xab, 0x1b,
    0x45, 0x8b, 0x10, 0x60, 0x9f, 0xfc, 0x37, 0x07, 0x78, 0xff, 0x07, 0x49, 0x12, 0xb9, 0x63, 0x87,
    0xc7, 0xbf, 0x9f, 0x4e, 0x0d, 0x61, 0x7a, 0x62, 0x04, 0x7d, 0xdb, 0x81, 0x61, 0x5a, 0xf0, 0xfb,
    0x3c, 0x88, 0x46, 0x02, 0x60, 0xce, 0xf5, 0x53, 0x65, 0x49, 0x80, 0xe6, 0xf5, 0x00, 0x94, 0x50,
    0x08, 0x1c, 0x05, 0xcf, 0x21, 0x23, 0xf0, 0x8f, 0x0c, 0xc7, 0xc3, 0x23, 0xab, 0x1b, 0xc5, 0x6b,
    0xd7, 0x85, 0x76, 0xff, 0xbb, 0x12, 0xbc, 0x6f, 0xd1, 0xe3, 0x91, 0xa0, 0x6f, 0x76, 0x7a, 0xec,
    0xce, 0xb1, 0x64, 0xf4, 0xee, 0x58, 0x24, 0x70, 0xd4, 0xa3, 0x88, 0xf1, 0xf1, 0x64, 0x74, 0x72,
    0x78, 0x38, 0x12, 0x62, 0x8c, 0x81, 0xb9, 0x0c, 0x22, 0xcf, 0xe9, 0xc4, 0x25, 0xeb, 0xcd, 0xdd,
    0x4e, 0x61, 0xab, 0xd8, 0xb8, 0xb2, 0xb0, 0x9c, 0xff, 0xe7, 0xeb, 0x17, 0xaf, 0xbe, 0x39, 0xb7,
    0xb8, 0x59, 0xb4, 0xac, 0xfd, 0xeb, 0xff, 0x51, 0xfc, 0x5f, 0xc4, 0xbf, 0x00, 0x84, 0xd2, 0xe3,
    0x91, 0xda, 0xe1, 0x80, 0x39, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60,
    0x82,
};
static const unsigned int ICON_NORMAL_size = 2225;

// --- Hover icon ---
static const unsigned char ICON_HOVER[] = {
    0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52,
    0x00, 0x00, 0x00, 0x20, 0x00, 0x00, 0x00, 0x20, 0x08, 0x06, 0x00, 0x00, 0x00, 0x73, 0x7a, 0x7a,
    0xf4, 0x00, 0x00, 0x09, 0x0e, 0x49, 0x44, 0x41, 0x54, 0x78, 0xda, 0xed, 0x57, 0x59, 0x6c, 0x5c,
    0xd5, 0x19, 0xfe, 0xce, 0xb9, 0xcb, 0xdc, 0xd9, 0xf7, 0xeb, 0x19, 0x7b, 0xc6, 0x1e, 0x6f, 0x71,
    0x9a, 0xd8, 0x69, 0x82, 0x03, 0x34, 0x90, 0x14, 0xd2, 0x20, 0x40, 0x90, 0x46, 0x42, 0xa2, 0x21,
    0xaa, 0xda, 0x2a, 0x50, 0x55, 0xa2, 0x02, 0x95, 0x3e, 0xb4, 0x95, 0x8a, 0x54, 0xb5, 0xaa, 0x78,
    0x40, 0x95, 0x78, 0x40, 0x42, 0x7d, 0x40, 0xad, 0x9a, 0x96, 0xa5, 0x0a, 0x2d, 0x4b, 0x25, 0x42,
    0x49, 0x20, 0x69, 0x44, 0x48, 0x69, 0x36, 0x87, 0x2c, 0xc6, 0x8e, 0x1d, 0xdb, 0xf1, 0x36, 0x63,
    0x8f, 0x67, 0x9f, 0x3b, 0x77, 0xbf, 0xe7, 0xf6, 0xa1, 0xa2, 0x4a, 0x1c, 0x0c, 0x8f, 0xed, 0x03,
    0xff, 0xdb, 0x39, 0x2f, 0xff, 0x77, 0xbe, 0xef, 0x3b, 0xff, 0xf9, 0x0e, 0xf0, 0x65, 0xfd, 0x8f,
    0x8b, 0xac, 0xde, 0xa0, 0x84, 0x80, 0xb9, 0x2e, 0xbc, 0x92, 0x48, 0xf6, 0x7e, 0x73, 0xfb, 0x8e,
    0x9d, 0xdb, 0x06, 0xf7, 0x36, 0x1a, 0xad, 0x86, 0xe0, 0x11, 0x43, 0xc9, 0x68, 0xa8, 0x57, 0xf2,
    0x09, 0x94, 0x59, 0xf6, 0xf2, 0x91, 0x13, 0x17, 0x0f, 0xbc, 0x7d, 0xec, 0xdc, 0xe9, 0xb0, 0xdf,
    0x9b, 0xd9, 0xbb, 0x67, 0xfb, 0xbe, 0x70, 0xd0, 0xe7, 0x76, 0x66, 0xe4, 0x3b, 0x83, 0x61, 0x5f,
    0xae, 0x56, 0x51, 0x96, 0x55, 0x45, 0x65, 0xad, 0x96, 0xee, 0x97, 0xfc, 0x12, 0x3d, 0x7d, 0x6e,
    0xfc, 0x37, 0xd9, 0x8e, 0x44, 0xf7, 0xef, 0xfe, 0x7c, 0xec, 0xf9, 0xab, 0xb3, 0x05, 0xd5, 0x75,
    0xdd, 0xcf, 0x06, 0x40, 0x29, 0x05, 0x63, 0x0c, 0xf1, 0x48, 0x40, 0xf8, 0xf9, 0x93, 0x0f, 0xff,
    0x6c, 0xff, 0xb7, 0x76, 0x3d, 0xc3, 0xf3, 0x14, 0x3e, 0xaf, 0x00, 0xca, 0x09, 0x70, 0x01, 0xf0,
    0x3e, 0x11, 0x46, 0x43, 0x85, 0xa2, 0xe8, 0x28, 0xd6, 0x94, 0x53, 0xa6, 0x69, 0xea, 0xc5, 0x95,
    0xca, 0x50, 0x6f, 0xb6, 0x4d, 0xec, 0xe9, 0xed, 0x08, 0xd8, 0xa1, 0x00, 0x78, 0xc2, 0x01, 0x9a,
    0x86, 0x0b, 0x17, 0x27, 0x90, 0x9f, 0x5f, 0x61, 0xeb, 0x37, 0xf6, 0xd8, 0x52, 0x30, 0xb0, 0xf8,
    0xc4, 0x8f, 0x9f, 0x7b, 0xf0, 0xcd, 0xbf, 0x9f, 0x1a, 0x5b, 0x93, 0x01, 0x42, 0x08, 0x44, 0x81,
    0x23, 0x4f, 0x3c, 0xfa, 0xc0, 0xe3, 0xcf, 0xfc, 0xe4, 0xbb, 0xbf, 0x6d, 0xe9, 0xba, 0xfe, 0xc9,
    0xe4, 0x3c, 0xef, 0x58, 0x0c, 0xe1, 0x80, 0x0f, 0xd1, 0x88, 0x8f, 0xd6, 0x1a, 0x2a, 0x16, 0x0a,
    0x15, 0x30, 0xd8, 0x2c, 0xe8, 0xf3, 0xf3, 0xe1, 0x90, 0x17, 0xc9, 0x58, 0x84, 0x79, 0x3d, 0x3c,
    0x65, 0x8e, 0x03, 0xdb, 0x21, 0xcc, 0x75, 0x1d, 0xc8, 0x99, 0x24, 0x84, 0xf6, 0x4e, 0xe4, 0xc7,
    0x27, 0x41, 0x79, 0x9e, 0xa5, 0xfb, 0xfb, 0xf8, 0xe9, 0x4b, 0xa3, 0xe7, 0x1e, 0x7d, 0xec, 0xd7,
    0xbb, 0x3f, 0x38, 0x3b, 0xbe, 0xf4, 0x69, 0x4f, 0x6e, 0xb5, 0x04, 0x99, 0xb6, 0xb8, 0xe7, 0xdb,
    0x7b, 0xee, 0x7a, 0xae, 0x5d, 0x0e, 0x77, 0xac, 0x14, 0xab, 0xd6, 0xf8, 0xe4, 0x9c, 0x27, 0x14,
    0xf2, 0xd3, 0x58, 0x3c, 0x44, 0xd5, 0x96, 0x4e, 0x0c, 0xcb, 0x22, 0xa6, 0xed, 0x90, 0x7c, 0xa1,
    0x86, 0xe5, 0x95, 0x8a, 0x53, 0x58, 0xae, 0xb0, 0x52, 0xb5, 0xc9, 0xc5, 0xa3, 0x41, 0x96, 0xce,
    0xb4, 0x11, 0x49, 0x12, 0xc9, 0xd4, 0xec, 0x12, 0x69, 0x95, 0x6b, 0x64, 0x69, 0x61, 0x89, 0xa4,
    0x87, 0x36, 0x10, 0xde, 0x54, 0x60, 0xe8, 0xb6, 0x95, 0xea, 0x19, 0xca, 0x66, 0x93, 0x7c, 0xe0,
    0xa5, 0x83, 0x47, 0x0f, 0xad, 0x09, 0x40, 0x10, 0x78, 0xb2, 0x7d, 0xeb, 0xba, 0xdb, 0x87, 0xb6,
    0x0e, 0x0c, 0xfb, 0x12, 0x49, 0xc7, 0x1f, 0x89, 0xf2, 0x61, 0x9f, 0x80, 0x90, 0xcf, 0x8b, 0xa4,
    0x1c, 0x83, 0x47, 0x14, 0x70, 0xcb, 0x50, 0x2f, 0xbc, 0x02, 0x4f, 0xca, 0x35, 0x85, 0xba, 0x20,
    0xd4, 0x76, 0x1c, 0xe8, 0x86, 0x45, 0x0c, 0xdd, 0x84, 0x61, 0x98, 0x20, 0xb6, 0x03, 0x9f, 0x2c,
    0x63, 0x61, 0xa9, 0x0c, 0x5e, 0x6b, 0x21, 0x3d, 0x90, 0x23, 0x1c, 0x1c, 0x17, 0x30, 0x99, 0xe3,
    0x97, 0xb8, 0x17, 0x9e, 0x3f, 0xf8, 0xe2, 0x7f, 0x65, 0xbf, 0xd9, 0x84, 0xae, 0xdb, 0xdd, 0x9f,
    0x53, 0x12, 0x7d, 0xb7, 0x21, 0xd6, 0xb9, 0x11, 0x5f, 0xbd, 0xe3, 0x6e, 0x24, 0x3a, 0x64, 0x9c,
    0x1b, 0xb9, 0x02, 0xcb, 0xb2, 0xc0, 0x81, 0xa2, 0x56, 0x6f, 0xa1, 0xa7, 0xbb, 0x1d, 0x5d, 0xed,
    0x49, 0x78, 0x44, 0x0e, 0xb9, 0x8c, 0x0c, 0x39, 0x11, 0x46, 0x61, 0xb9, 0x82, 0x7c, 0xbe, 0x84,
    0x74, 0x56, 0x46, 0x6e, 0xf3, 0x00, 0xee, 0xbe, 0x6b, 0x18, 0xa4, 0x59, 0x47, 0xb3, 0xae, 0xc3,
    0x25, 0x12, 0xec, 0x72, 0x81, 0xb7, 0x35, 0x75, 0xe5, 0xfa, 0x7e, 0xfc, 0x6a, 0x00, 0xe9, 0x0e,
    0x59, 0xda, 0x74, 0xe7, 0x5d, 0xf7, 0x02, 0x7e, 0xb8, 0x4e, 0x85, 0x3a, 0x54, 0x47, 0xb2, 0x33,
    0x8d, 0x81, 0x81, 0x2c, 0xc6, 0xae, 0xcc, 0xa1, 0xb3, 0x3d, 0x81, 0x7a, 0xb1, 0x85, 0x70, 0xc8,
    0x8f, 0xfe, 0x9e, 0x76, 0xa4, 0xe4, 0x28, 0x98, 0xeb, 0x22, 0x18, 0xf0, 0xa2, 0xa7, 0xb3, 0x0d,
    0x53, 0xd7, 0x0a, 0x38, 0x79, 0x6e, 0x1c, 0x5f, 0xa7, 0x04, 0x61, 0x39, 0x0a, 0x49, 0x4e, 0xa2,
    0xb5, 0x50, 0x80, 0xb4, 0xae, 0x8b, 0x32, 0x07, 0xb8, 0xfc, 0xe1, 0xf9, 0xcb, 0x9f, 0x0b, 0x60,
    0xd3, 0xc6, 0xbe, 0xbe, 0x44, 0x5b, 0x7a, 0x1d, 0xb3, 0x5b, 0x36, 0x2f, 0xba, 0x3c, 0x21, 0x04,
    0xfa, 0x52, 0x1d, 0x19, 0x39, 0x8a, 0x48, 0x38, 0x08, 0x5d, 0xd7, 0x11, 0xf4, 0x49, 0x58, 0x29,
    0x55, 0x31, 0x76, 0x35, 0x8f, 0xfe, 0xae, 0x76, 0x04, 0x43, 0x5e, 0x5c, 0xfa, 0x64, 0x06, 0x96,
    0xc3, 0x50, 0x57, 0x54, 0x34, 0x6a, 0x0a, 0x8c, 0x5b, 0x06, 0x80, 0x58, 0x0a, 0x71, 0xc3, 0xc5,
    0xd5, 0x0b, 0x63, 0xf0, 0xb7, 0x47, 0x99, 0x56, 0x6f, 0xd1, 0xcb, 0x17, 0xa6, 0x53, 0x9f, 0x0b,
    0x20, 0x15, 0xf1, 0xcb, 0x64, 0xf1, 0x22, 0xdf, 0x84, 0x68, 0xfa, 0xd2, 0x69, 0x2a, 0x88, 0x02,
    0x14, 0x45, 0x85, 0x5e, 0x53, 0xe0, 0x0b, 0xf9, 0xa1, 0xa9, 0x80, 0xcd, 0x1c, 0xc8, 0x89, 0x28,
    0x46, 0xaf, 0xcc, 0x61, 0x79, 0xa5, 0x84, 0xa1, 0xaf, 0x7d, 0x1d, 0x71, 0x39, 0x82, 0xf9, 0xa9,
    0x3c, 0x42, 0x91, 0x2e, 0xc8, 0xdd, 0x69, 0x80, 0x31, 0x34, 0x26, 0x26, 0x21, 0x70, 0x14, 0x7d,
    0x5b, 0x37, 0x30, 0xc7, 0x64, 0x58, 0x2e, 0x94, 0x90, 0xea, 0x4c, 0xad, 0xcd, 0x00, 0xa5, 0x14,
    0x86, 0x61, 0xba, 0xc5, 0x95, 0x12, 0x04, 0x9e, 0x32, 0xc1, 0x47, 0x20, 0x24, 0xb2, 0x48, 0xac,
    0xeb, 0xc3, 0xa9, 0xc3, 0xc7, 0x50, 0xb8, 0x38, 0x85, 0xfb, 0xee, 0xbb, 0x0d, 0x26, 0xe5, 0x31,
    0x36, 0x32, 0x8e, 0x60, 0xc0, 0x0b, 0xd3, 0x76, 0x50, 0x2f, 0x57, 0x91, 0xcc, 0xca, 0xf0, 0x50,
    0x02, 0x17, 0x04, 0x97, 0xce, 0x8e, 0x43, 0x6f, 0xe9, 0xc8, 0x26, 0xc3, 0xe8, 0xde, 0xd8, 0x0d,
    0x55, 0xd5, 0x31, 0x37, 0xb1, 0x00, 0xd3, 0xb2, 0x99, 0x14, 0x09, 0x94, 0x6e, 0xe8, 0x79, 0xfd,
    0x22, 0x19, 0x0d, 0xf2, 0x8f, 0xff, 0xe8, 0x91, 0x9f, 0xb6, 0x0f, 0x0e, 0x22, 0xd6, 0xd5, 0x43,
    0x7d, 0x89, 0x1e, 0xea, 0xba, 0x22, 0xe0, 0x12, 0x78, 0x44, 0x11, 0xb9, 0x4c, 0x12, 0x1c, 0xcf,
    0x23, 0xdc, 0x99, 0x84, 0x69, 0x59, 0x18, 0x9d, 0x98, 0xc7, 0xe4, 0x4c, 0x01, 0x27, 0x8e, 0x9f,
    0x87, 0xcb, 0x71, 0x98, 0x9c, 0x5d, 0x82, 0x06, 0x17, 0x84, 0x31, 0xe4, 0x7a, 0x3b, 0x90, 0xdd,
    0xd0, 0x0f, 0x4a, 0xbd, 0x98, 0x9f, 0x5e, 0x64, 0xae, 0x6b, 0xf0, 0xd1, 0x64, 0xac, 0xf0, 0xc6,
    0xeb, 0xff, 0x38, 0xba, 0x26, 0x03, 0x4f, 0x3f, 0xbd, 0xff, 0x91, 0xf5, 0x9b, 0xb6, 0xdd, 0xe3,
    0xc0, 0x62, 0xd4, 0x23, 0xf1, 0x2e, 0x71, 0x40, 0x48, 0x1d, 0x4e, 0x65, 0x19, 0xe5, 0x42, 0x19,
    0xb7, 0x6e, 0x59, 0x07, 0x5e, 0x12, 0xd1, 0x58, 0xae, 0x63, 0x66, 0x76, 0x09, 0x4d, 0x45, 0x83,
    0x6e, 0x5a, 0xd0, 0x0d, 0x13, 0x9b, 0x3f, 0x99, 0x45, 0x6e, 0xa0, 0x0b, 0xcd, 0x42, 0x09, 0xf1,
    0x48, 0x10, 0xdd, 0xeb, 0x3a, 0x80, 0x70, 0x16, 0x40, 0x04, 0xfd, 0xbe, 0x20, 0xa8, 0xa9, 0x43,
    0xe1, 0x44, 0x66, 0xe9, 0x86, 0xb5, 0x26, 0x03, 0x6d, 0x89, 0xc8, 0x8e, 0xb9, 0xb1, 0xcb, 0x36,
    0x75, 0x14, 0xb8, 0x84, 0x51, 0x38, 0x55, 0xa0, 0x55, 0x46, 0xe1, 0x6a, 0x01, 0xaa, 0x66, 0xa0,
    0xdc, 0x68, 0x81, 0x26, 0xda, 0x51, 0x2f, 0xd7, 0xb1, 0x52, 0x6b, 0xa2, 0x5c, 0x53, 0xc0, 0x71,
    0x14, 0x4a, 0xcb, 0xc0, 0x2b, 0x2f, 0xbd, 0x8b, 0x85, 0x42, 0x05, 0xed, 0xa9, 0x38, 0xfc, 0x7e,
    0x09, 0xf5, 0xa5, 0x0a, 0xa0, 0x96, 0x00, 0x47, 0x05, 0x1f, 0x90, 0x79, 0x12, 0xe9, 0xb0, 0x43,
    0x21, 0xb9, 0xe3, 0xf1, 0xa7, 0xf6, 0x7d, 0xe7, 0xfa, 0x9e, 0x37, 0x0c, 0xa2, 0xc9, 0xf1, 0x6b,
    0xb3, 0x83, 0x99, 0xc0, 0xf7, 0xfa, 0xfa, 0xd2, 0x22, 0xa4, 0xb0, 0x6b, 0x37, 0xea, 0x44, 0xcf,
    0x17, 0xd0, 0x68, 0xe9, 0x30, 0x4c, 0x0b, 0xf3, 0xf9, 0x0a, 0x44, 0xb8, 0x48, 0x08, 0x80, 0xe4,
    0xf5, 0x20, 0xe8, 0xf3, 0x62, 0xa9, 0x58, 0x43, 0xb5, 0xae, 0xe0, 0xfe, 0x5d, 0xc3, 0x38, 0x79,
    0xfc, 0x3c, 0x5c, 0x00, 0xd9, 0x54, 0x0c, 0x3a, 0x38, 0x04, 0xc2, 0x12, 0x40, 0x6c, 0x10, 0xce,
    0x03, 0xc6, 0x6c, 0x9b, 0xd9, 0x55, 0x54, 0x16, 0x0a, 0xca, 0x1f, 0x5e, 0x39, 0xfc, 0xda, 0x67,
    0x32, 0x50, 0xac, 0x36, 0xaf, 0xc8, 0xa9, 0xf4, 0x35, 0xb3, 0x54, 0xa3, 0xd6, 0xe2, 0x24, 0xe3,
    0xd4, 0x3a, 0xaa, 0xf5, 0x16, 0x22, 0x21, 0x3f, 0x18, 0x73, 0x71, 0x6d, 0x2e, 0x0f, 0xad, 0xb4,
    0x0c, 0xaf, 0xdf, 0x07, 0x39, 0x1a, 0xc6, 0x43, 0xbb, 0xb7, 0x61, 0xf7, 0xbd, 0xb7, 0xa2, 0xb7,
    0x2b, 0x05, 0x39, 0x1e, 0x86, 0x2f, 0x20, 0x61, 0x64, 0x74, 0x1a, 0xf5, 0xa6, 0x06, 0x8f, 0xc8,
    0x01, 0x8c, 0x80, 0x69, 0x75, 0x38, 0xa6, 0x66, 0x72, 0x1c, 0x27, 0x4e, 0x5f, 0xba, 0x74, 0xfe,
    0x57, 0xbf, 0x7c, 0xf1, 0xa9, 0x35, 0x3d, 0xc0, 0x6c, 0xdb, 0xf1, 0x87, 0xbc, 0x35, 0x21, 0xe0,
    0x47, 0xa5, 0xb0, 0xcc, 0x78, 0x51, 0x80, 0x6a, 0xd8, 0x00, 0x34, 0x68, 0xba, 0x09, 0x45, 0xd3,
    0xd1, 0x96, 0x6e, 0x03, 0xa1, 0x80, 0x9c, 0x8a, 0x81, 0x17, 0x45, 0xf4, 0x64, 0x64, 0x50, 0x97,
    0xc0, 0x30, 0x2c, 0x6c, 0x1b, 0x1e, 0xc0, 0x62, 0xa1, 0x84, 0x93, 0x67, 0xc7, 0x30, 0xb4, 0xa1,
    0x1b, 0x41, 0x49, 0x04, 0xe5, 0xc0, 0x5c, 0x0f, 0x85, 0xa6, 0xa9, 0xea, 0xc1, 0xd7, 0x8e, 0x3d,
    0x7b, 0xec, 0xcc, 0xf8, 0xc2, 0x9a, 0x1e, 0x08, 0x87, 0x03, 0xa1, 0x44, 0x2c, 0x90, 0xd5, 0x55,
    0x1d, 0x2b, 0x35, 0x8d, 0x2e, 0xe4, 0x2b, 0x50, 0x35, 0x83, 0xe5, 0x57, 0x6a, 0x28, 0x55, 0x1b,
    0x58, 0xdf, 0x93, 0x41, 0x30, 0xe8, 0x07, 0x89, 0x47, 0x10, 0x88, 0x06, 0x40, 0x2d, 0x07, 0x73,
    0x0b, 0x25, 0x14, 0x4b, 0x35, 0x48, 0x1e, 0x1e, 0x9d, 0xed, 0x49, 0xec, 0xba, 0xe7, 0x56, 0xc8,
    0xc9, 0x08, 0x0e, 0x1d, 0x3d, 0x8d, 0x77, 0x8e, 0x9c, 0x65, 0xa5, 0x62, 0x05, 0x9c, 0xe4, 0x11,
    0x1b, 0xd5, 0xe6, 0xc2, 0xdf, 0x0e, 0x7f, 0x74, 0x84, 0x92, 0x1b, 0x23, 0xc8, 0x0d, 0x0c, 0x04,
    0x03, 0x3e, 0x3f, 0xc7, 0x09, 0xbe, 0x66, 0x53, 0xb5, 0x67, 0x66, 0xf3, 0x70, 0x1c, 0xd7, 0x04,
    0x05, 0x1f, 0x0d, 0xfb, 0x91, 0x6d, 0x8b, 0x61, 0x60, 0x43, 0x37, 0x84, 0x64, 0x18, 0x4c, 0xd1,
    0x40, 0x79, 0x8a, 0xd9, 0xc5, 0x22, 0x3e, 0x3a, 0x37, 0x86, 0x2d, 0x43, 0x7d, 0x58, 0x3f, 0xd4,
    0x8f, 0xca, 0x4a, 0x0d, 0xde, 0xb6, 0x38, 0x76, 0xdd, 0x7b, 0x3b, 0x24, 0x51, 0x60, 0x07, 0xdf,
    0x3e, 0x49, 0xff, 0xfa, 0xf6, 0x89, 0xa7, 0x1f, 0xda, 0x33, 0x13, 0xeb, 0xc9, 0xb5, 0x0d, 0x37,
    0x6a, 0xba, 0xc5, 0xae, 0x0b, 0x23, 0x37, 0x99, 0x50, 0xd3, 0x0c, 0x7b, 0xc7, 0xd6, 0x81, 0x7d,
    0x14, 0x24, 0x3a, 0x3e, 0x99, 0xd7, 0xc3, 0x21, 0xaf, 0xaf, 0x52, 0x6f, 0x91, 0x66, 0x5d, 0x55,
    0x77, 0xed, 0x1a, 0x16, 0xe2, 0x19, 0x19, 0xd0, 0x0d, 0x50, 0x42, 0x30, 0x73, 0x75, 0x11, 0xc7,
    0xff, 0x79, 0x09, 0x7d, 0x5d, 0x29, 0xdc, 0x3e, 0xd4, 0x0b, 0x29, 0x1e, 0x80, 0x8f, 0x03, 0xf4,
    0x4a, 0x03, 0x8e, 0x6e, 0x23, 0x99, 0x08, 0x6b, 0x86, 0x61, 0x0a, 0x2f, 0xfc, 0xe9, 0xdd, 0xfd,
    0xbf, 0x7f, 0xf5, 0xf0, 0xeb, 0xa7, 0x47, 0xc6, 0xdf, 0x5b, 0x5c, 0xaa, 0xd4, 0x57, 0xdd, 0xc2,
    0x1b, 0x25, 0x50, 0x54, 0x4d, 0x3b, 0x72, 0xe2, 0xfc, 0x1b, 0x5e, 0x49, 0x94, 0x40, 0x11, 0xfa,
    0xf0, 0xec, 0xd8, 0x5b, 0x7f, 0xfc, 0xcb, 0xb1, 0x9d, 0x4b, 0xa5, 0xea, 0xab, 0xfe, 0x64, 0x0c,
    0x0e, 0x73, 0x4d, 0x5b, 0x33, 0x70, 0x61, 0x64, 0x1c, 0x6f, 0x1d, 0x3a, 0x89, 0x70, 0xc8, 0x8f,
    0x75, 0xfd, 0x59, 0xd8, 0x21, 0x3f, 0x88, 0x3f, 0x04, 0x44, 0xdb, 0x61, 0x10, 0x1f, 0xca, 0xd5,
    0x32, 0x6c, 0xcb, 0xa0, 0xeb, 0x7b, 0x3b, 0x10, 0x0e, 0x78, 0x01, 0x00, 0x23, 0x97, 0xa6, 0xf3,
    0xb5, 0x46, 0xcb, 0x5d, 0x3d, 0xfa, 0x6f, 0x90, 0xc0, 0xb6, 0x99, 0xfb, 0xf2, 0x1b, 0x27, 0x9e,
    0x9d, 0x5b, 0x2c, 0x9f, 0x2e, 0x96, 0xea, 0xad, 0x8b, 0xe3, 0xb3, 0xa7, 0x2a, 0xd5, 0xa6, 0x73,
    0xff, 0xce, 0xcd, 0x3f, 0xb0, 0x2a, 0x75, 0x2c, 0x57, 0xea, 0x6c, 0x71, 0xbe, 0x88, 0x43, 0xef,
    0x9f, 0x81, 0x47, 0x12, 0x91, 0xcb, 0xc8, 0x48, 0xa7, 0xe3, 0xe0, 0xa3, 0x21, 0x58, 0x0d, 0x0d,
    0x62, 0x20, 0x82, 0x68, 0xcf, 0x20, 0x7c, 0xa9, 0x76, 0x4c, 0x9d, 0x3b, 0x8b, 0xce, 0x5c, 0x8a,
    0x0d, 0xdf, 0xf6, 0x95, 0xf8, 0xc4, 0x4c, 0x7e, 0x81, 0xe7, 0x38, 0xd8, 0x8e, 0x73, 0x53, 0x28,
    0xbd, 0x29, 0x90, 0x28, 0x2d, 0xdd, 0x19, 0x9d, 0x98, 0xbf, 0x7a, 0x6d, 0xa1, 0x38, 0xab, 0xe9,
    0xa6, 0x73, 0xc7, 0xf0, 0xc0, 0x3d, 0xfb, 0x1f, 0xfe, 0xc6, 0xb3, 0x2d, 0x45, 0x35, 0x26, 0xa7,
    0xf2, 0xd2, 0xe9, 0x0b, 0x93, 0x50, 0x75, 0x13, 0xb7, 0x0c, 0xf6, 0x22, 0x9b, 0x8e, 0xa3, 0x52,
    0x69, 0x62, 0xe2, 0xe3, 0x49, 0x2c, 0xce, 0xcc, 0xa1, 0xb6, 0xb4, 0x88, 0xf2, 0xf2, 0x22, 0x28,
    0xe5, 0x91, 0xe9, 0x91, 0xe1, 0x4f, 0xc5, 0x39, 0xc9, 0x65, 0xfa, 0xfb, 0xc7, 0x47, 0x8e, 0x36,
    0x5b, 0x1a, 0xa3, 0x94, 0x60, 0x95, 0x05, 0x6e, 0x7e, 0x0d, 0x09, 0x21, 0xe0, 0x38, 0x0a, 0xdb,
    0x76, 0x40, 0x29, 0xe5, 0xef, 0xbf, 0x7b, 0xcb, 0x43, 0x7d, 0xb9, 0x34, 0xbd, 0x3c, 0x31, 0x47,
    0x2b, 0xf5, 0x26, 0x3c, 0x02, 0x8f, 0x2d, 0x1b, 0x7b, 0x20, 0x08, 0x1c, 0xde, 0xfb, 0xe0, 0x63,
    0x28, 0x2d, 0x0d, 0x1e, 0x49, 0x04, 0x21, 0x04, 0xb6, 0xc3, 0x40, 0x19, 0x43, 0x67, 0x3a, 0x86,
    0x5c, 0x5f, 0x86, 0x75, 0xe6, 0x32, 0x7a, 0x7f, 0x5b, 0xec, 0xc1, 0xb4, 0x1c, 0xf9, 0x45, 0xb1,
    0x54, 0x57, 0x28, 0xa1, 0x60, 0x70, 0x3e, 0x3f, 0x96, 0xaf, 0x4e, 0xc8, 0x7b, 0x77, 0xdf, 0xb9,
    0xfd, 0xe1, 0x07, 0xee, 0x38, 0x5a, 0x6b, 0xaa, 0xa2, 0x69, 0x99, 0xd0, 0x54, 0x13, 0x2d, 0xdd,
    0x40, 0x38, 0xe0, 0x43, 0x32, 0x16, 0x82, 0x47, 0x12, 0xc1, 0xf1, 0x14, 0x1e, 0x5e, 0x80, 0x20,
    0xf0, 0xb0, 0x6c, 0x9b, 0x29, 0x2d, 0x8d, 0x4e, 0xcd, 0x2c, 0x7e, 0x5c, 0x2c, 0x56, 0x5f, 0x3e,
    0x33, 0x7a, 0xed, 0xcd, 0x91, 0xd1, 0xe9, 0x19, 0x4d, 0x33, 0x5d, 0x02, 0xc0, 0xc5, 0x17, 0x30,
    0xf0, 0x29, 0x0b, 0xae, 0xcb, 0x10, 0x09, 0x05, 0xf8, 0xcd, 0x1b, 0x73, 0x83, 0x0d, 0xa5, 0x45,
    0xa7, 0x67, 0x0b, 0x66, 0x30, 0x18, 0xe0, 0x6d, 0xcb, 0xa6, 0x1e, 0x81, 0x47, 0x6f, 0x77, 0x1a,
    0x6d, 0x72, 0x0c, 0x60, 0x0c, 0xcc, 0x65, 0x10, 0x04, 0x1e, 0x5e, 0x49, 0x04, 0xcf, 0x51, 0xa8,
    0x86, 0x6d, 0x6f, 0xde, 0xd4, 0x97, 0x3b, 0x73, 0x61, 0x2a, 0xf2, 0xca, 0x3b, 0xff, 0x9a, 0xd7,
    0x34, 0xd3, 0xfd, 0xf4, 0x40, 0x5f, 0xf8, 0x31, 0x01, 0x00, 0x81, 0xe7, 0x60, 0xd9, 0x0e, 0xf6,
    0xed, 0xd9, 0xb1, 0xf5, 0xc0, 0x73, 0x4f, 0x9e, 0xb2, 0xfe, 0x93, 0x13, 0xe0, 0x9a, 0x0e, 0xd5,
    0x0d, 0x13, 0x92, 0x57, 0x42, 0xb8, 0xab, 0x0d, 0x8c, 0xe7, 0xe0, 0x5a, 0x0e, 0x40, 0x09, 0xc0,
    0xf1, 0x20, 0xe0, 0x40, 0x28, 0x0f, 0x42, 0xfc, 0x4c, 0x10, 0x3d, 0x14, 0x6e, 0x08, 0x8f, 0x7d,
    0xff, 0x87, 0x3b, 0x0f, 0x1c, 0x78, 0xeb, 0x38, 0x08, 0x81, 0xeb, 0xba, 0x5f, 0x7e, 0x05, 0xff,
    0xff, 0xea, 0xdf, 0xa6, 0x4e, 0x39, 0xd5, 0x7d, 0x7c, 0x57, 0xa5, 0x00, 0x00, 0x00, 0x00, 0x49,
    0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82,
};
static const unsigned int ICON_HOVER_size = 2375;

// Global variables
HMODULE hSelf;
AddonDefinition_t AddonDef{};
AddonAPI_t* APIDefs = nullptr;
bool g_WindowVisible = false;
static AlterEgo::Startup::Coordinator g_Startup;
static std::chrono::steady_clock::time_point g_StartupOrigin;
// Restored before core publication; subsequent changes are host-owned.
static bool g_SettingsOwnerRegistered=false; // worker publishes before core
static AlterEgo::Settings::RestoreState g_SettingsRestore=AlterEgo::Settings::RestoreState::Unavailable,
    g_SessionRestore=AlterEgo::Settings::RestoreState::Unavailable,
    g_TrackerRestore=AlterEgo::Settings::RestoreState::Unavailable,
    g_CharSortRestore=AlterEgo::Settings::RestoreState::Unavailable;
static std::string g_StartupLibraryAlert;
// Worker publishes the saved shell intent and immutable Library snapshot;
// early browsing is host-owned, separate from the still-restoring core UI.
static int g_StartupSavedPage=0;
static std::optional<int> g_StartupPageIntent;
static bool g_StartupShellPresented=false,g_StartupLibraryVisited=false,g_StartupInventoryFocus=false;
static bool g_StartupLibraryPreferencesQualified=false;
static std::string g_StartupInitialLibrarySelection;
static AlterEgo::LibraryView::BrowseState g_StartupLibraryBrowse;
static std::shared_ptr<const std::vector<AlterEgo::SavedBuild>> g_StartupLoadouts;
static std::optional<AlterEgo::Startup::ShortcutPreferences> g_StartupOptionShortcuts;
static bool g_StartupOptionEdits=false; // host owned until callback drain
static std::shared_ptr<const AlterEgo::NativeAccounts::StartupPersonalSnapshot> g_StartupPersonal;
static AlterEgo::AccountScope::Normalizer g_StartupAccountNormalizer;
static std::string g_StartupSelectedAccount;
static bool g_StartupAccountTouched=false,g_StartupInventorySearchPresented=false,g_StartupShellLogged=false;
static AlterEgo::CharacterIdentity::Selection g_StartupSavedCharacter;
static std::optional<AlterEgo::CharacterIdentity::Address> g_StartupCharacterIntent;
static AlterEgo::NativeAccounts::StartupInventoryBrowse g_StartupInventoryBrowse;

// UI State
static AlterEgo::CharacterIdentity::Selection g_SelectedCharacter;
static int g_SelectedTab = 0;          // Equipment, Build, Tools, Ranger Pets
static AlterEgo::CharacterDetailView::State g_CharacterDetail;

// A pet membership link targets a verified character and physical build tab.
// Apply at the existing detail tab bar, after the current panel unwinds.
struct PetBuildNavigation {AlterEgo::CharacterIdentity::Ref character;int tab=0;};
static std::optional<PetBuildNavigation> g_PetBuildNavigation;
static bool g_ShowQAIcon = true;
static bool g_LoadoutAlertEnabled = true;
// Nexus API 6 can add/remove a shortcut, but cannot set/clear a persistent
// notification. Keep the same shortcut ID and bind; swap artwork only on a
// state transition. The normal and hover textures are fixed embedded PNGs.
enum class MainShortcutState { Hidden, Normal, Alert };
static MainShortcutState g_MainShortcutState=MainShortcutState::Hidden;
// UI-owner transition; the unload owner never touches this state until
// all admitted callbacks have drained. No locks across Nexus calls.
static void UpdateMainShortcut(bool visible,bool alert){
    if(!APIDefs||AlterEgo::Background::Workers().Stopping())return;
    if(alert&&visible){
        const auto* normal=APIDefs->Textures_Get(TEX_ICON_ALERT);
        const auto* hover=APIDefs->Textures_Get(TEX_ICON_ALERT_HOVER);
        if(!normal||!normal->Resource||!hover||!hover->Resource)alert=false;
    }
    const auto next=!visible?MainShortcutState::Hidden:alert?MainShortcutState::Alert:MainShortcutState::Normal;
    if(next==g_MainShortcutState||AlterEgo::Background::Workers().Stopping())return;
    if(g_MainShortcutState!=MainShortcutState::Hidden)APIDefs->QuickAccess_Remove(QA_ID);
    g_MainShortcutState=MainShortcutState::Hidden;
    if(next==MainShortcutState::Hidden||AlterEgo::Background::Workers().Stopping())return;
    APIDefs->QuickAccess_Add(QA_ID,
        alert?TEX_ICON_ALERT:TEX_ICON,alert?TEX_ICON_ALERT_HOVER:TEX_ICON_HOVER,
        "KB_ALTER_EGO_TOGGLE",alert?"Alter Ego: Loadout differences (last verified)":"Alter Ego");
    g_MainShortcutState=next;
}
static bool g_InventoryShortcutVisible=false; // host owner, reset after callback drain
static void UpdateInventoryShortcut(bool visible){
    if(!APIDefs||AlterEgo::Background::Workers().Stopping()||visible==g_InventoryShortcutVisible)return;
    if(visible)APIDefs->QuickAccess_Add(QA_INVENTORY_ID, TEX_INVENTORY_ICON, TEX_INVENTORY_HOVER, "KB_ALTER_EGO_INVENTORY", "Alter Ego: Inventory search");
    else APIDefs->QuickAccess_Remove(QA_INVENTORY_ID);
    g_InventoryShortcutVisible=visible;
}
static bool g_ShowInventoryQAIcon = true;
static std::atomic<bool> g_InventoryShortcutRequested{false};
static AlterEgo::Font::Config g_FontConfig; // default = {NexusDefault, "", 16}
static bool g_CompactCharList = false;
static AlterEgo::FastLoadUI::Mode g_FastLoadMode=AlterEgo::FastLoadUI::Mode::Enabled;
static bool g_ShowCraftingIcons = false;
static bool g_ShowAge = false;
static bool g_ShowPlaytime = false;
static bool g_ShowLastLogin = false;
// Explicit opt-in: no additional API requests unless enabled in Nexus options.
static bool g_AutoRefreshEnabled = AlterEgo::AutoRefreshPolicy::DefaultEnabled;
static AlterEgo::Startup::PublicBatch g_PublicAutoBatch;
// Login is observed locally; it never independently requests data.
static bool g_AutoRefreshOnSpecialization = true;
static bool g_WarnStaleSpecialization = true;
static int g_BirthdayMode = 1;         // 0 = Always, 1 = A week out, 2 = Never
static float g_CharListWidth = 200.0f; // Resizable character list column width
static bool g_DetailsFetched = false;  // Track if we've requested details for current character
// Render-thread navigation intent. Ordinary filter/refresh changes do not branch history.
static NavigationUIState g_NavigationView;
void MarkNavigation(){g_NavigationView.intentFrames=3;}
void MarkInventoryNavigation(){MarkNavigation();}
static AlterEgo::StatisticsDashboard::Preferences g_StatisticsLayout;
static void RecordStatisticsSave(bool success);
static void RecordStatisticsLoad();
static int g_MainTab = 0;             // Stable session IDs: 0=Characters, 1=Build Library, 2=Skinventory, 3=Vault, 4=Achievements, 5=Compare

// Skinventory render-thread state; the cross-thread list invalidation remains atomic.
static SkinventoryViewState g_SkinView;
static float g_InventoryListWidth=420.f;
static float g_FashionListWidth=220.f;
static bool g_SwitchToInventory = false;
using NavigationIntent=AlterEgo::EditorLifecycle::NavigationIntent;
using NavigationTarget=AlterEgo::EditorLifecycle::NavigationTarget;
// Host-only exact navigation retained while an optional destination initializes.
struct StartupFeatureIntent {NavigationIntent intent;std::string account;uint64_t credentials=0;int page=-1;bool visited=false;};
static std::optional<StartupFeatureIntent> g_StartupFeatureIntent;
bool RequestUserNavigation(NavigationIntent intent);
void OpenInventoryItem(uint32_t id);
void RequestLibraryRecord(int collection, const std::string& id, const std::string& kind){
    RequestUserNavigation(NavigationIntent::LibraryRecord(collection,id,kind));
}
static bool g_SwitchToSkinventory = false; // set by achievements tab to navigate to Skinventory
static bool g_ForceCharactersTab = false;
static bool g_SwitchToCompare = false;     // set by Build Library to open Compare with its selected build

// Portrait cache (for character screenshots in equipment panel)
struct PortraitEntry {
    std::string path;
    int64_t modTime; // file last-write time for cache busting
};
static std::unordered_map<std::string, PortraitEntry> s_portraitPathCache;
static std::unordered_set<std::string> s_portraitMissing;

static int64_t GetFileModTime(const std::string& path) {
    try {
        auto ftime = std::filesystem::last_write_time(std::filesystem::u8path(path));
        return ftime.time_since_epoch().count();
    } catch (...) { return 0; }
}

// =========================================================================
// Achievement Tracker
// =========================================================================

using AlterEgo::AchievementView::AchGroupDef;
using AlterEgo::AchievementView::AchCategoryDef;
using AlterEgo::AchievementView::AchBitDef;
using AlterEgo::AchievementView::AchDef;
using AlterEgo::AchievementView::AchProgress;
using AlterEgo::AchievementView::AchRelatedName;
using AlterEgo::AchievementView::AchCatalogFrame;
using AlterEgo::AchievementView::AchGroupsFrame;
using AlterEgo::AchievementView::AchFrame;
using AlterEgo::AchievementView::VerifiedAchievementDetails;
using AlterEgo::AchievementView::AchievementNameContextMenu;

// Achievement catalog, account progress and rendered demand share one runtime owner.
static AlterEgo::AchievementRuntime::Coordinator g_Achievements;
static AlterEgo::AchievementView::State g_AchView;
static std::string GetAchievementCacheAccount();
static bool g_AchBrowserRendered=false;

// Persistence & caching

static bool SaveAchTrackerState();
static void LoadAchTrackerState();
static void TickAutomaticPublicCatalogs();
static void FetchAchCategoryDefs(uint32_t catId, bool automatic = false);
static void SendAchProgressQuery(const std::vector<uint32_t>& ids, bool automatic = false,
                                 uint32_t categoryId = 0, const AlterEgo::AchievementNames::CategoryDemand* demand = nullptr);

// Character search
static char g_CharSearchBuf[128] = "";

// MumbleLink identity for current character indicator
struct MumbleIdentity {
    char Name[20];
    unsigned Profession;
    unsigned Specialization;
    unsigned Race;
    unsigned MapID;
    unsigned WorldID;
    unsigned TeamColorID;
    bool IsCommander;
    float FOV;
    unsigned UISize;
};
static std::string g_CurrentCharName; // render-owned gameplay identity
static uint32_t g_LiveSpecialization=0;
// Read-only presentation projection; CharacterActivity is the sole login writer.
static std::map<AlterEgo::CharacterActivity::Key,int64_t> g_LoginHistory;
static std::map<std::string,int64_t> g_LegacyLoginHistory;
static bool g_LegacyLoginArchivePending=false;
static bool g_ActivityLoadValid=true;
enum class ActivityPersistence {Current,PrivateIncomplete,DurableFailed};
static std::atomic<ActivityPersistence> g_ActivityPersistence{ActivityPersistence::Current};
static uint64_t g_LoginProjectionRevision=0;
static void LoadLegacyLoginHistory();
static void ImportPortableLoginHistory();
static void MigrateLegacyLoginHistory();
static void SyncLoginHistory();
static void LoadCharacterActivity();
static bool SaveCharacterActivity(bool force=false);
static void ObserveCharacterActivity();
static int64_t CharacterLastLogin(const AlterEgo::Character& ch){
    auto it=g_LoginHistory.find({ch.account_name,ch.name});
    return it==g_LoginHistory.end()?0:it->second;
}
static std::optional<AlterEgo::CharacterIdentity::Address> DueCharacterAddress(const std::string& account,const std::string& name,const AlterEgo::CharacterScopes::Stamps& stamps,AlterEgo::CharacterScopes::Mask demand);

// Build Library UI state


static bool g_SwitchToLibrary = false; // select Library after creation/import/navigation


// Build editor: "+ New Loadout" dialog state

// Build editor: working draft + spec picker state

// Right-pane edit mode: by default the Name/Mode/Notes inputs are hidden
// behind an Edit button to keep the preview clean.

// Explicit presentation overrides, shared across all Loadouts and View/Edit.

// Inline edit buffers — std::string + ImGui resize callback so long names
// or notes are never silently truncated by a fixed buffer size.

// Seed the editing draft + name/notes buffers from a build and clear the dirty flag.
// The on-disk build is itself the pre-edit snapshot (nothing persists until Save), so
// Cancel just discards the draft. Defined here (before the pickers/New-Build call sites).
// Alternate infusion mode values are session-only and reset with the owner draft.

// Defined after the editor headers; use the same protection in launchers,
// backup/restore and navigation without introducing a global draft owner.

// =========================================================================
// Events: Chat integration — detect build links in game chat
// Struct definitions from jsantorek/GW2-Chat (used by "Events: Chat" addon)
// =========================================================================
#define EV_CHAT_MESSAGE "EV_CHAT:Message"

typedef char* ChatStringUTF8;

typedef struct {
    uint32_t Data1;
    uint16_t Data2;
    uint16_t Data3;
    uint8_t  Data4[8];
} ChatGUID;

typedef struct {
    uint32_t Low;
    uint32_t High;
} ChatTimestamp;

enum ChatMessageType {
    ChatMsg_Error = 0,
    ChatMsg_Guild,
    ChatMsg_GuildMotD,
    ChatMsg_Local,
    ChatMsg_Map,
    ChatMsg_Party,
    ChatMsg_Squad,
    ChatMsg_SquadMessage,
    ChatMsg_SquadBroadcast,
    ChatMsg_TeamPvP,
    ChatMsg_TeamWvW,
    ChatMsg_Whisper,
    ChatMsg_Emote,
    ChatMsg_EmoteCustom
};

enum ChatMetadataFlags {
    ChatFlag_None = 0,
    ChatFlag_Whisper_IsFromMe = 1 << 4,
};

typedef struct {
    ChatGUID       Account;
    ChatStringUTF8 CharacterName;
    ChatStringUTF8 AccountName;
    ChatStringUTF8 Content;
} ChatGenericMessage;

typedef struct {
    ChatTimestamp       DateTime;
    ChatMessageType     Type;
    ChatMetadataFlags   Flags;
    union {
        ChatGenericMessage Whisper;
        ChatGenericMessage Local;
        ChatGenericMessage Map;
        ChatGenericMessage Party;
        ChatGenericMessage Squad;
        ChatStringUTF8     SquadMessage;
        ChatGenericMessage TeamPvP;
        ChatGenericMessage ErrorGeneric;
    };
} EvChatMessage;

// =========================================================================
// Events: Alerts integration — real-time skin unlock detection
// Struct definitions from jsantorek/GW2-Alerts (used by "Events: Alerts" addon)
// =========================================================================
#define EV_ALERT_UNLOCKED_SKIN "EV_ALERT:UnlockedSkin"

struct AlertUnlockPayload {
    unsigned int ID;
};

static void OnEvAlertSkinUnlocked(void* eventArgs) {
    AlterEgo::Callbacks::Gate::Lease callbackLease(AlterEgo::Callbacks::Runtime());
    if (!callbackLease||!g_Startup.CoreActive()) return;
    if (!eventArgs) return;
    auto* payload = (AlertUnlockPayload*)eventArgs;
    if (payload->ID != 0) {
        AlterEgo::GW2API::MarkSkinUnlocked(payload->ID);
        Skinventory::OwnedSkins::MarkOwned(payload->ID);
        g_SkinView.shopListDirty = true;
    }
}

#define EV_ALERT_ACHIEVEMENT_COMPLETED "EV_ALERT:AchievementCompleted"

// When native API becomes available, signal render thread to query progress + clears.
// This handler may run on native API's thread — never call Events_Raise here.

static void OnEvAlertAchievementCompleted(void* eventArgs) {
    AlterEgo::Callbacks::Gate::Lease callbackLease(AlterEgo::Callbacks::Runtime());
    if (!callbackLease||!g_Startup.CoreActive()||!g_Startup.Available(AlterEgo::Startup::Domain::Achievements)) return;
    if (!eventArgs) return;
    // This alert describes the logged-in character, not necessarily the
    // account selected in the Achievements view. Never apply it to another
    // account's progress file.
    // The selected-account UI filter is render-owned. The cached account
    // identity is checked under the progress mutex below; the outgoing
    // account's final valid alert will be flushed before switching.
    const std::string loggedIn = AlterEgo::GW2API::GetCurrentAccountName();
    if (loggedIn.empty())return;
    auto* payload = (AlertUnlockPayload*)eventArgs;
    g_Achievements.ObserveCompleted(loggedIn,payload->ID);
}

// Build toast notification state
struct BuildToast {
    bool active = false;
    std::string sender;         // Character name of who sent it
    std::string chat_link;      // The [&...] build template link
    std::string ae2_code;       // Full AE2: code if detected (empty = plain chat link)
    std::string profession;     // Decoded profession name
    std::string spec_name;      // Elite spec if available
    std::string channel;        // "Party", "Squad", "Whisper", etc.
    bool has_gear = false;      // True if AE2 with gear data
};
static BuildToast g_BuildToast;
// Toast and settings are render-owned. Callbacks only publish copied input.
static bool g_ChatBuildDetection = true;  // master toggle
static bool g_EventReminderSound = true;
static std::atomic<bool> g_ChatDetectionEnabled{true};
struct ChatBuildInput {ChatMessageType type;std::string content,sender;};
static AlterEgo::Callbacks::UiInbox<ChatBuildInput,128> g_ChatBuildInbox;
static AlterEgo::Callbacks::UiInbox<std::string,16> g_PieBuildInbox;
static AlterEgo::Callbacks::UiToggles g_UiToggles;
static float g_ToastPosX = -1.0f;        // -1 = auto-center
static float g_ToastPosY = 100.0f;
static bool g_ToastPosInitialized = false;
static bool g_ToastNeedsFocus = false;
static std::atomic<bool> g_ChatAddonConnected{false}; // true once we receive any EV_CHAT:Message
bool ChatAddonConnected(){return g_ChatAddonConnected.load();}

// =========================================================================
// Pie UI inter-addon bridge — presence handshake + explicit build import
// Mirror side of ../pie_ui/src/chat/AlterEgoBridge. When Pie UI is present it
// renders chat build codes as clickable links, so AE suppresses its own
// auto-toast on detection; an explicit click in Pie raises IMPORT_BUILD, which
// AE surfaces as the same toast for confirmation.
// =========================================================================
#define EV_PIE_UI_READY            "EV_PIE_UI_READY"
#define EV_PIE_UI_PING             "EV_PIE_UI_PING"
#define EV_ALTER_EGO_READY         "EV_ALTER_EGO_READY"
#define EV_ALTER_EGO_PING          "EV_ALTER_EGO_PING"
#define EV_ALTER_EGO_IMPORT_BUILD  "EV_ALTER_EGO_IMPORT_BUILD"
// Pie UI generic action: hand it a NUL-terminated "[&...]" chatcode and it
// performs the link's native action on the game thread. For a wardrobe-template
// link that opens the native Wardrobe Template preview window (read-only).
#define EV_PIEUI_OPEN_CHATLINK     "EV_PIEUI_OPEN_CHATLINK"

static std::atomic<bool> g_PieUIPresent{false};
static void OnPieUIReady(void* eventArgs);

// Ask Pie UI to preview a chatcode natively. No-op if Pie isn't loaded or the
// code is empty. Nexus dispatches synchronously, so c_str() is valid for the
// raise; Pie copies the string immediately.
bool CanPreviewInGame() {
    return APIDefs && APIDefs->Events_Raise && g_PieUIPresent.load();
}
void PieUI_PreviewChatLink(const std::string& chatCode) {
    if (!CanPreviewInGame() || chatCode.empty()) return;
    APIDefs->Events_Raise(EV_PIEUI_OPEN_CHATLINK, (void*)chatCode.c_str());
}
static void OnAlterEgoPing(void* eventArgs);
static void OnPieImportBuild(void* eventArgs);

static void OnEvChatMessage(void* eventArgs);
static void PushGW2Theme();
static void PopGW2Theme();
struct ThemeGuard {
    ThemeGuard()  { PushGW2Theme(); }
    ~ThemeGuard() { PopGW2Theme(); }
};

// Character list sorting
// Append new modes to preserve values already stored in char_sort.json.
enum CharSortMode { Sort_Custom = AlterEgo::CharacterOrder::Custom, Sort_Name = AlterEgo::CharacterOrder::Name, Sort_LastLogin = AlterEgo::CharacterOrder::LastLogin };
static int g_CharSortMode = AlterEgo::CharacterOrder::DefaultMode;
static bool g_CharSortAscending = AlterEgo::CharacterOrder::DefaultDirection;            // true = default direction, false = reversed
static std::vector<int> g_CharDisplayOrder;        // indices into GetCharacters()
static uint64_t g_CharOrderPreferenceRevision=0;
static AlterEgo::CharacterIdentity::Selection g_CharDragSelection;
static std::weak_ptr<const std::vector<AlterEgo::Character>> g_CharOrderRoster;
static std::vector<std::string> g_CharOrderAccounts;
static bool g_CharLastLoginSortDirty = false;        // rebuild recency sort after Mumble character change

static bool SaveCharSortConfig();
static void LoadCharSortConfig();
static int DaysUntilBirthday(const std::string& created);

static AlterEgo::CharacterOrder::Entry CharacterOrderEntry(const AlterEgo::Character& ch){
    AlterEgo::CharacterOrder::Entry entry{{ch.account_name,ch.name},ch.profession,ch.created,ch.level,
        -1,CharacterLastLogin(ch)};
    if(const auto address=CharacterAddressFor(ch))entry.ref=address->Reference();
    return entry;
}
static std::vector<int> SortCharacterEntries(const std::vector<AlterEgo::CharacterOrder::Entry>& entries){
    const auto ranks=AlterEgo::NativeAccounts::CustomOrderRanks();
    return AlterEgo::CharacterOrder::Indices(entries,g_CharSortMode,g_CharSortAscending,{},
        AlterEgo::GW2API::IsMultiAccount()?OrderedCharacterAccounts():std::vector<std::string>{},&ranks);
}
uint64_t CharacterPresentationOrderRevision(){
    using namespace AlterEgo;
    const auto account=NativeAccounts::SelectionRevision();
    const auto key=std::make_tuple(GW2API::GetCharacterDataRevision(),
        account.credentials,account.publication,account.ready,NativeAccounts::CustomOrderRevision(),
        g_LoginProjectionRevision,g_CharSortMode,g_CharSortAscending,GW2API::ActiveCharacterRevision());
    static auto previous=key;
    static uint64_t revision=1;
    if(previous!=key){previous=key;++revision;}
    return revision;
}
std::vector<std::pair<std::string,std::string>> OrderedCharacterKeys(
    const std::set<std::pair<std::string,std::string>>& requested){
    using namespace AlterEgo;
    // A bounded value-only cache: no character or account publication ownership.
    static uint64_t memoRevision=0;
    static size_t memoKeys=0;
    static std::map<std::set<CharacterOrder::Key>,std::vector<CharacterOrder::Key>> memo;
    const auto revision=CharacterPresentationOrderRevision();
    if(memoRevision!=revision){memo.clear();memoKeys=0;memoRevision=revision;}
    const auto hit=memo.find(requested);
    if(hit!=memo.end())return hit->second;
    auto remaining=requested;
    std::vector<CharacterOrder::Entry> entries;
    const auto chars=GW2API::GetCharacters();
    for(const auto& ch:*chars){
        const CharacterOrder::Key key{ch.account_name,ch.name};
        if(remaining.erase(key))entries.push_back(CharacterOrderEntry(ch));
    }
    // Roster-only identities can still use Name, Custom and Last Login.
    // For metadata-dependent modes they sort after fully retrieved characters.
    for(const auto& key:remaining){
        CharacterOrder::Entry entry;entry.key=key;
        if(const auto address=NativeAccounts::ResolveCharacterAddress(key.first,key.second))entry.ref=address->Reference();
        auto login=g_LoginHistory.find(key);if(login!=g_LoginHistory.end())entry.login=login->second;
        entries.push_back(std::move(entry));
    }
    std::vector<CharacterOrder::Key> out;
    for(int i:SortCharacterEntries(entries))out.push_back(entries[i].key);
    if(CharacterPresentationOrderRevision()==revision){
        if(memo.size()>=16||memoKeys+requested.size()>2048){memo.clear();memoKeys=0;}
        if(requested.size()<=2048){memo.emplace(requested,out);memoKeys+=requested.size();}
    }
    return out;
}
std::vector<std::string> OrderedCharacterNames(const std::vector<std::string>& names){
    using namespace AlterEgo;
    std::set<CharacterOrder::Key> keys;
    const auto chars=GW2API::GetCharacters();
    for(const auto& name:names){
        auto owner=GW2API::GetAccountForCharacter(name);
        if(owner.empty()){
            // Legacy/name-only UI records may not have a verified roster yet.
            // Use a unique cached identity for presentation only.
            std::set<std::string> candidates;
            for(const auto& ch:*chars)if(ch.name==name&&!ch.account_name.empty())candidates.insert(ch.account_name);
            if(candidates.size()==1)owner=*candidates.begin();
        }
        keys.emplace(owner,name);
    }
    std::vector<std::string> out;
    for(const auto& key:OrderedCharacterKeys(keys))out.push_back(key.second);
    return out;
}
static void ReconcileSelectedCharacter(){
    const auto old=g_SelectedCharacter.name;
    if(ResolveSelection(g_SelectedCharacter)&&old!=g_SelectedCharacter.name)g_DetailsFetched=false;
}
static int SelectedCharacterIndex(const std::vector<AlterEgo::Character>& chars){
    ReconcileSelectedCharacter();
    for(size_t i=0;i<chars.size();++i)if(MatchesSelection(g_SelectedCharacter,chars[i]))return static_cast<int>(i);
    return -1;
}
static int SelectedCharacterDisplayIndex(){
    const auto roster=g_CharOrderRoster.lock();
    if(!roster)return -1;
    const int index=SelectedCharacterIndex(*roster);
    if(index<0)return -1;
    const auto it=std::find(g_CharDisplayOrder.begin(),g_CharDisplayOrder.end(),index);
    return it==g_CharDisplayOrder.end()?-1:static_cast<int>(it-g_CharDisplayOrder.begin());
}
static void SelectCharacterAt(int displayIndex){
    g_SelectedCharacter={};
    const auto roster=g_CharOrderRoster.lock();
    if(!roster||displayIndex<0||displayIndex>=(int)g_CharDisplayOrder.size())return;
    const int i=g_CharDisplayOrder[displayIndex];
    if(i>=0&&i<(int)roster->size())g_SelectedCharacter=SelectCharacterIdentity((*roster)[i]);
}
static void RebuildCharDisplayOrder(const std::shared_ptr<const std::vector<AlterEgo::Character>>& charsSnapshot = AlterEgo::GW2API::GetCharacters()) {
    std::vector<AlterEgo::CharacterOrder::Entry> entries;
    entries.reserve(charsSnapshot->size());
    for(const auto& ch:*charsSnapshot)entries.push_back(CharacterOrderEntry(ch));
    g_CharDisplayOrder=SortCharacterEntries(entries);
    g_CharOrderRoster=charsSnapshot;
    g_CharOrderAccounts=OrderedCharacterAccounts();
    g_CharOrderPreferenceRevision=AlterEgo::NativeAccounts::CustomOrderRevision();
    if(g_CharSortMode==Sort_LastLogin)g_CharLastLoginSortDirty=false;
}

// Numeric indices are valid only for the roster they were built from. A data
// refresh with unchanged identities/sort keys does not require a re-sort.
static void EnsureCharDisplayOrder(const std::shared_ptr<const std::vector<AlterEgo::Character>>& roster){
    const auto previous=g_CharOrderRoster.lock();
    bool changed=!previous||previous->size()!=roster->size()||
        g_CharOrderAccounts!=OrderedCharacterAccounts()||
        (g_CharSortMode==Sort_Custom&&g_CharOrderPreferenceRevision!=AlterEgo::NativeAccounts::CustomOrderRevision())||
        (g_CharSortMode==Sort_LastLogin&&g_CharLastLoginSortDirty);
    if(!changed&&previous!=roster){
        for(size_t i=0;i<roster->size();++i){
            const auto& a=(*previous)[i];const auto& b=(*roster)[i];
            if(a.name!=b.name||a.account_name!=b.account_name||
                (g_CharSortMode==Sort_Custom&&(a.created!=b.created||a.profession!=b.profession||a.race!=b.race))){changed=true;break;}
        }
    }
    if(!changed){g_CharOrderRoster=roster;return;}
    RebuildCharDisplayOrder(roster);
}

// Character refresh selection popup state
static bool g_RefreshPopupOpen = false;
static AlterEgo::RefreshStatus::RosterNotice g_RosterNotice;
static ImVec2 g_RefreshPopupAnchor{};
static bool g_AutoCharListRequested = false;   // auto-fetched char list on native API connect
static std::vector<std::string> g_RefreshNames; // display labels at admission
static std::vector<AlterEgo::CharacterIdentity::Address> g_RefreshAddresses;
static std::vector<bool> g_RefreshSelection;    // parallel checkbox state

// Multi-account selector state
static std::string g_SelectedAccountFilter;    // empty = "All Accounts", else specific account GUID
static AlterEgo::AccountScope::Normalizer g_AccountNormalizer;
void OpenInventoryItem(uint32_t id){if(id)RequestUserNavigation(NavigationIntent::Entity(NavigationTarget::InventoryItem,id));}

// Returns the account name to use for per-account queries (dropdown selection only)
std::string GetEffectiveAccountName() {
    return AlterEgo::NativeAccounts::EffectiveBrowsingAccount(g_SelectedAccountFilter);
}

// Achievement and completion consumers share the same browsing scope.
static std::string GetAchievementCacheAccount() {
    return GetEffectiveAccountName();
}

static bool SavePreferenceFile(const std::string& group,const nlohmann::json& data,AlterEgo::Settings::RestoreState state) {
    try{return AlterEgo::Settings::SaveRestored(AlterEgo::GW2API::GetDataDirectory(),group,data,state);}
    catch(...){if(APIDefs)APIDefs->Log(LOGL_WARNING,"AlterEgo","Could not save preferences; previous database state retained.");return false;}
}

// Gear customization dialog state

// Save to Library dialog state

// Render-owned Compare selection shared with session and navigation adapters.
static AlterEgo::CompareView::State g_CompareView;

// Shared date arithmetic, independent of elapsed seconds and DST.
static int DaysUntilBirthday(const std::string& created){
    namespace C=AlterEgo::CharacterCalendar;return C::Evaluate(C::Parse(created),C::LocalToday()).until;
}
static int CharacterAgeYears(const std::string& created){
    namespace C=AlterEgo::CharacterCalendar;return C::Evaluate(C::Parse(created),C::LocalToday()).years;
}

// Crafting discipline icon helpers (wiki tango icons, stable IDs 9100001+)
static uint32_t GetCraftingIconId(const std::string& disc) {
    static const std::unordered_map<std::string, uint32_t> ids = {
        {"Armorsmith", 9100001}, {"Artificer", 9100002}, {"Chef", 9100003},
        {"Huntsman", 9100004}, {"Jeweler", 9100005}, {"Leatherworker", 9100006},
        {"Scribe", 9100007}, {"Tailor", 9100008}, {"Weaponsmith", 9100009}
    };
    auto it = ids.find(disc);
    return it != ids.end() ? it->second : 0;
}

static const char* GetCraftingIconUrl(const std::string& disc) {
    static const std::unordered_map<std::string, std::string> urls = {
        {"Armorsmith",    "https://wiki.guildwars2.com/images/3/32/Armorsmith_tango_icon_20px.png"},
        {"Artificer",     "https://wiki.guildwars2.com/images/b/b7/Artificer_tango_icon_20px.png"},
        {"Chef",          "https://wiki.guildwars2.com/images/8/8f/Chef_tango_icon_20px.png"},
        {"Huntsman",      "https://wiki.guildwars2.com/images/f/f3/Huntsman_tango_icon_20px.png"},
        {"Jeweler",       "https://wiki.guildwars2.com/images/f/f2/Jeweler_tango_icon_20px.png"},
        {"Leatherworker", "https://wiki.guildwars2.com/images/e/e5/Leatherworker_tango_icon_20px.png"},
        {"Scribe",        "https://wiki.guildwars2.com/images/0/0b/Scribe_tango_icon_20px.png"},
        {"Tailor",        "https://wiki.guildwars2.com/images/4/4d/Tailor_tango_icon_20px.png"},
        {"Weaponsmith",   "https://wiki.guildwars2.com/images/4/46/Weaponsmith_tango_icon_20px.png"}
    };
    auto it = urls.find(disc);
    return it != urls.end() ? it->second.c_str() : nullptr;
}

// Explicit user copy actions use the Nexus-owned ImGui callbacks.
void CopyToClipboard(const std::string& text) {
    if(!ImGui::GetCurrentContext()||!ImGui::GetIO().SetClipboardTextFn){
        if(APIDefs)APIDefs->GUI_SendAlert("Clipboard unavailable.");
        return;
    }
    ImGui::SetClipboardText(text.c_str());
}

// Settings persistence
bool SaveSettings() {
    // A failed startup restoration must not turn default UI fields into a
    // replacement for the previously committed settings document.
    if(!AlterEgo::Settings::Qualified(g_SettingsRestore))return false;
    const std::string path = "settings.json";
    nlohmann::json j;
    j["window_transparency"] = AlterEgo::UI::WindowTransparencyPercent;
    j["show_qa_icon"] = g_ShowQAIcon;
    j["loadout_alert_enabled"] = g_LoadoutAlertEnabled;
    j["show_inventory_qa_icon"] = g_ShowInventoryQAIcon;
    j["compact_char_list"] = g_CompactCharList;
    j["fast_load_mode"] = AlterEgo::FastLoadUI::ModeName(g_FastLoadMode);
    j["show_crafting_icons"] = g_ShowCraftingIcons;
    j["show_age"] = g_ShowAge;
    j["show_playtime"] = g_ShowPlaytime;
    j["show_last_login"] = g_ShowLastLogin;
    j["auto_refresh_enabled"] = g_AutoRefreshEnabled;
    const auto seedPrefs=AlterEgo::PublicSeedRuntime::Preference();
    j["seed_auto_bootstrap"]=seedPrefs.automatic;
    j["seed_profile"]=seedPrefs.full?"full":"standard";
    j["auto_refresh_datasets"] = AlterEgo::AutoRefreshPolicy::GetMask();
    j["auto_refresh_dataset_count"] = static_cast<uint32_t>(AlterEgo::AutoRefreshPolicy::Dataset::Count);
    j["objective_tracking_minutes"] = AlterEgo::RefreshEngine::ObjectiveMinutes();
    const auto inventoryPrefs=AlterEgo::NativeAccounts::GetInventoryPreferences();
    j["inventory_presentation"]=inventoryPrefs.presentation;
    j["inventory_wallet_alphabetical"]=inventoryPrefs.walletAlphabetical;
    j["inventory_combine_bags"]=inventoryPrefs.combineBags;
    j["inventory_combine_bank"]=inventoryPrefs.combineBank;
    j["inventory_expanded_groups"]=AlterEgo::NativeAccounts::InventoryExpandedGroups();
    j["auto_refresh_on_specialization"] = g_AutoRefreshOnSpecialization;
    j["warn_stale_specialization"] = g_WarnStaleSpecialization;
    j["birthday_mode"] = g_BirthdayMode;
    AlterEgo::StatisticsDashboard::WritePreferences(j,g_StatisticsLayout);
    j["char_list_width"] = g_CharListWidth;
    j["lib_list_width"] = Browse().loadoutWidth;
    j["skin_list_width"]=g_SkinView.listWidth;
    j["inventory_list_width"]=g_InventoryListWidth;
    j["fashion_list_width"]=g_FashionListWidth;
    j["component_list_width"]=Browse().componentWidth;
    j["equipment_set_list_width"]=Browse().equipmentSetWidth;
    j["library_collection"] = Browse().collection;
    j["chat_build_detection"] = g_ChatBuildDetection;
    j["event_reminder_sound"] = g_EventReminderSound;
    j["toast_pos_x"] = g_ToastPosX;
    j["toast_pos_y"] = g_ToastPosY;
    j["font"] = {
        {"face", (int)g_FontConfig.face},
        {"path", g_FontConfig.windowsFile},
        {"px",   g_FontConfig.px},
        {"default_scale_percent", AlterEgo::Font::ClampDefaultScale(g_FontConfig.defaultScalePercent)},
    };
    const bool saved=SavePreferenceFile(path,j,g_SettingsRestore);
    if(saved)g_StartupOptionEdits=false;
    RecordStatisticsSave(saved);
    return saved;
}

static AlterEgo::Startup::ShortcutPreferences ReadShortcutPreferences(const nlohmann::json* doc,AlterEgo::Startup::ShortcutPreferences preferences={}){
    if(doc){
        for(auto key:{"show_qa_icon","show_inventory_qa_icon"})
            if(doc->contains(key))AlterEgo::Settings::ValidateValue('b',doc->at(key));
        if(doc->contains("show_qa_icon")&&doc->at("show_qa_icon").is_boolean())preferences.main=doc->at("show_qa_icon").get<bool>();
        if(doc->contains("show_inventory_qa_icon")&&doc->at("show_inventory_qa_icon").is_boolean())preferences.inventory=doc->at("show_inventory_qa_icon").get<bool>();
    }
    return preferences;
}
static void ApplyShortcutPreferences(AlterEgo::Startup::ShortcutPreferences preferences){
    g_ShowQAIcon=preferences.main;g_ShowInventoryQAIcon=preferences.inventory;
}
static void ApplySettings(const nlohmann::json& j) {
    auto getBool = [&](const char* k, bool& dst) {
        if (j.contains(k) && j[k].is_boolean()) dst = j[k].get<bool>();
    };
    auto getInt = [&](const char* k, int& dst) {
        if (j.contains(k) && j[k].is_number_integer()) dst = j[k].get<int>();
    };
    auto getFloat = [&](const char* k, float& dst) {
        if (j.contains(k) && j[k].is_number()) dst = j[k].get<float>();
    };
    AlterEgo::UI::WindowTransparencyPercent=0;
    if(j.contains("window_transparency")&&j["window_transparency"].is_number())
        AlterEgo::UI::WindowTransparencyPercent=AlterEgo::UI::ClampWindowTransparency(j["window_transparency"].get<double>());
    ApplyShortcutPreferences(ReadShortcutPreferences(&j,{g_ShowQAIcon,g_ShowInventoryQAIcon}));
    if(j.contains("loadout_alert_enabled"))AlterEgo::Settings::ValidateValue('b',j.at("loadout_alert_enabled"));
    getBool("loadout_alert_enabled", g_LoadoutAlertEnabled);
    getBool("compact_char_list", g_CompactCharList);
    if(j.contains("fast_load_mode")&&j["fast_load_mode"].is_string())
        g_FastLoadMode=AlterEgo::FastLoadUI::ParseMode(j["fast_load_mode"].get<std::string>());
    getBool("show_crafting_icons", g_ShowCraftingIcons);
    getBool("show_age", g_ShowAge);
    getBool("show_playtime", g_ShowPlaytime);
    getBool("show_last_login", g_ShowLastLogin);
    const auto automatic=AlterEgo::RetrievalPreferences::ReadAutomatic(j);
    const auto seed=AlterEgo::RetrievalPreferences::ReadSeed(j);
    AlterEgo::RetrievalPreferences::StageAutomatic(automatic,g_AutoRefreshEnabled);
    AlterEgo::PublicSeedRuntime::Preference()=seed;
    if(j.contains("objective_tracking_minutes")&&j["objective_tracking_minutes"].is_number_integer())
        AlterEgo::RefreshEngine::SetObjectiveMinutes(j["objective_tracking_minutes"].get<int>());
    AlterEgo::NativeAccounts::InventoryPreferences inventoryPrefs;
    bool oldGrouped=false;getBool("inventory_grouped",oldGrouped);
    inventoryPrefs.presentation=oldGrouped?1:0;
    getInt("inventory_presentation",inventoryPrefs.presentation);
    getBool("inventory_wallet_alphabetical",inventoryPrefs.walletAlphabetical);
    getBool("inventory_combine_bags",inventoryPrefs.combineBags);
    getBool("inventory_combine_bank",inventoryPrefs.combineBank);
    AlterEgo::NativeAccounts::SetInventoryPreferences(inventoryPrefs);
    if(j.contains("inventory_expanded_groups")){
        if(j["inventory_expanded_groups"].size()>4096)throw std::runtime_error("Inventory expansion preference exceeds runtime bounds");
        AlterEgo::NativeAccounts::SetInventoryExpandedGroups(j["inventory_expanded_groups"].get<std::set<std::string>>());
    }
    getBool("auto_refresh_on_specialization", g_AutoRefreshOnSpecialization);
    AlterEgo::CharacterActivity::SpecSignal()=g_AutoRefreshOnSpecialization;
    getBool("warn_stale_specialization", g_WarnStaleSpecialization);
    getInt("birthday_mode", g_BirthdayMode);
    g_StatisticsLayout=AlterEgo::StatisticsDashboard::ReadPreferences(j);
    RecordStatisticsLoad();
    getFloat("char_list_width", g_CharListWidth);
    getFloat("lib_list_width", Browse().loadoutWidth);
    getFloat("skin_list_width",g_SkinView.listWidth);
    getFloat("inventory_list_width",g_InventoryListWidth);
    getFloat("fashion_list_width",g_FashionListWidth);
    getFloat("component_list_width",Browse().componentWidth);
    getFloat("equipment_set_list_width",Browse().equipmentSetWidth);
    getInt("library_collection", Browse().collection);
    if (Browse().collection < 0 || Browse().collection > 3) Browse().collection = 0;
    getBool("chat_build_detection", g_ChatBuildDetection);
    g_EventReminderSound=true;
    getBool("event_reminder_sound",g_EventReminderSound);
    g_ChatDetectionEnabled.store(g_ChatBuildDetection);
    getFloat("toast_pos_x", g_ToastPosX);
    getFloat("toast_pos_y", g_ToastPosY);
    g_FontConfig.defaultScalePercent = AlterEgo::Font::DefaultScalePercent;
    if (j.contains("font") && j["font"].is_object()) {
        const auto& f = j["font"];
        if (f.contains("face") && f["face"].is_number_integer()) {
            int face = f["face"].get<int>();
            g_FontConfig.face = AlterEgo::Font::DecodeFace(face);
        }
        g_FontConfig.windowsFile.clear();
        if(g_FontConfig.face==AlterEgo::Font::Face::Windows && f.contains("path") && f["path"].is_string())
            g_FontConfig.windowsFile=AlterEgo::Font::WindowsFontKey(f["path"].get<std::string>());
        if(g_FontConfig.face==AlterEgo::Font::Face::Windows && g_FontConfig.windowsFile.empty())
            g_FontConfig.face=AlterEgo::Font::Face::NexusDefault;
        if (f.contains("default_scale_percent") && f["default_scale_percent"].is_number())
            g_FontConfig.defaultScalePercent = AlterEgo::Font::ClampDefaultScale(f["default_scale_percent"].get<double>());
        if (f.contains("px") && f["px"].is_number()) {
            const auto size=f["px"].get<double>();
            if(std::isfinite(size))g_FontConfig.px=static_cast<float>(std::max(10.0,std::min(32.0,size)));
        }
    }
}
static void FinishRetrievalRestore(){
    using namespace AlterEgo;
    RetrievalPreferences::FinishAutomatic(g_SettingsRestore,g_AutoRefreshEnabled);
    if(g_SettingsRestore==Settings::RestoreState::Absent)PublicSeedRuntime::Preference()={};
    else if(!Settings::Qualified(g_SettingsRestore))PublicSeedRuntime::Preference()={false,false};
}
static void LoadSettings(){
    AlterEgo::RetrievalPreferences::ResetAutomatic(g_AutoRefreshEnabled);
    AlterEgo::PublicSeedRuntime::Preference()={false,false};
    g_SettingsRestore=AlterEgo::Settings::RestoreDocument([]{
        if(!g_SettingsOwnerRegistered)throw std::runtime_error("Settings owner unavailable");
        return AlterEgo::Settings::Load(AlterEgo::GW2API::GetDataDirectory(),"settings.json");
    },ApplySettings);
    FinishRetrievalRestore();
}

// Portable restores are staged separately from ordinary settings saves. The
// registry is authoritative; a stale settings file cannot reapply a choice.
static void ImportPortableRegistryPreferences(){
    auto import=[](const char* name,auto decode,auto stage){
        const auto path=AlterEgo::Storage::CanonicalFile(AlterEgo::GW2API::GetDataDirectory(),name);
        try{
            std::string bytes,error;
            if(!AlterEgo::BackupZip::ReadBytes(path,bytes,error,AlterEgo::BackupZip::kMaxEntryBytes))return;
            const auto records=decode(AlterEgo::Untrusted::Parse(bytes,AlterEgo::Untrusted::Library));
            if(stage(records)){
                std::error_code ec;std::filesystem::remove(std::filesystem::u8path(path),ec);
            }
        }catch(...){/* preserve pending file */}
    };
    import("character_loadouts.json",AlterEgo::CharacterLoadout::DecodePortable,AlterEgo::NativeAccounts::StageLoadoutPreferences);
    import("character_pets.json",AlterEgo::PetOwnership::DecodePortable,AlterEgo::NativeAccounts::StagePetOwnership);
}

// Character sort persistence
static bool SaveCharSortConfig() {
    if(!AlterEgo::Settings::Qualified(g_CharSortRestore))return false;
    const std::string path = "char_sort.json";
    nlohmann::json j;
    j["sort_mode"] = g_CharSortMode;
    j["sort_ascending"] = g_CharSortAscending;
    return SavePreferenceFile(path,j,g_CharSortRestore);
}

static void LoadCharSortConfig() {
    g_CharSortMode = AlterEgo::CharacterOrder::DefaultMode;
    g_CharSortAscending = AlterEgo::CharacterOrder::DefaultDirection;
    const std::string path = "char_sort.json";
    g_CharSortRestore=AlterEgo::Settings::RestoreDocument([&]{
        return AlterEgo::Settings::Load(AlterEgo::GW2API::GetDataDirectory(),path);
    },[&](const nlohmann::json& j){
        if (j.contains("sort_mode")) g_CharSortMode = j["sort_mode"].get<int>();
        if (j.contains("sort_ascending")) g_CharSortAscending = j["sort_ascending"].get<bool>();
        AlterEgo::CharacterOrder::NormalizePreference(g_CharSortMode,g_CharSortAscending);
        if(const auto staged=j.find("custom_order_refs");staged!=j.end()){
            const auto ranks=AlterEgo::CharacterOrder::DecodeRanks(*staged);
            if(AlterEgo::NativeAccounts::StageCustomOrder(ranks))
                AlterEgo::Settings::AcknowledgeStagedOrder(AlterEgo::GW2API::GetDataDirectory(),*staged);
        }
    });
}

// Session restore persistence

bool SaveSession() {
    if(!AlterEgo::Settings::Qualified(g_SessionRestore))return false;
    const std::string path = "session.json";

    nlohmann::json j;
    j["main_tab"] = g_MainTab;

    const auto selection=AlterEgo::CharacterIdentity::EncodeSelection(g_SelectedCharacter);
    if(!selection.is_null())j["selected_character_ref"]=selection;
    j["detail_tab"] = g_SelectedTab;
    j["equip_tab"] = g_CharacterDetail.equipmentTab;
    j["build_tab"] = g_CharacterDetail.buildTab;

    if(!Browse().selectedId.empty())j["lib_selected_id"]=Browse().selectedId;
    j["lib_filter_modes"] = Browse().modes;
    j["lib_collapsed_professions"] = Browse().collapsedProfessions;
    j["component_collapsed_kinds"] = Browse().collapsedKinds;
    j["lib_detail_section_overrides"] = Browse().detailOverrides;
    if (!g_CompareView.savedId.empty()) j["compare_saved_id"] = g_CompareView.savedId;
    const auto compare=AlterEgo::CharacterIdentity::EncodeSelection(g_CompareView.selection);
    const auto previous=AlterEgo::CharacterIdentity::EncodeSelection(g_CompareView.previousSelection);
    if(!compare.is_null())j["compare_character_ref"]=compare;
    if(!previous.is_null())j["compare_previous_ref"]=previous;
    j["compare_manual"]=g_CompareView.manual;
    j["compare_build_tab"]=g_CompareView.buildTab;
    j["compare_equip_tab"]=g_CompareView.equipmentTab;

    // Account selector
    j["selected_account"] = g_SelectedAccountFilter;

    // Skinventory state
    j["skin_active_tab"] = g_SkinView.activeTab;
    j["skin_filters"]={{"category",g_SkinView.browserFilters.category},{"weight",g_SkinView.browserFilters.weight},
        {"slot",g_SkinView.browserFilters.slot},{"weapon",g_SkinView.browserFilters.weapon},{"rarity",g_SkinView.browserFilters.rarity}};
    j["skin_selected_id"] = g_SkinView.selectedId;
    j["skin_show_owned"] = g_SkinView.showOwned;
    j["skin_show_unowned"] = g_SkinView.showUnowned;
    j["skin_view_mode"] = g_SkinView.viewMode;
    // Retain as a bounded session extension so older builds can still read
    // the session; no storage-schema or typed registry revision is needed.
    j["skin_expanded_groups"] = g_SkinView.expandedGroups;

    return SavePreferenceFile(path,j,g_SessionRestore);
}

static void ApplyLibrarySession(const nlohmann::json& j,AlterEgo::LibraryView::BrowseState& browse){
        if(j.contains("lib_selected_id"))browse.selectedId=j["lib_selected_id"].get<std::string>();
        if(j.contains("lib_filter_modes")&&j["lib_filter_modes"].is_array()) {
            browse.modes.clear();
            for(const auto& value:j["lib_filter_modes"])if(value.is_string())browse.modes.insert(value.get<std::string>());
            AlterEgo::LibraryFilter::Validate(browse.modes);
        } else if(j.contains("lib_filter")&&j["lib_filter"].is_number_integer())
            browse.modes=AlterEgo::LibraryFilter::Legacy(j["lib_filter"].get<int>());
        if (j.contains("lib_collapsed_professions") &&
            j["lib_collapsed_professions"].is_array()) {
            browse.collapsedProfessions.clear();
            for (const auto& prof : j["lib_collapsed_professions"])
                if (prof.is_string())
                    browse.collapsedProfessions.insert(prof.get<std::string>());
        }
        if(j.contains("component_collapsed_kinds")){
            const auto& kinds=j.at("component_collapsed_kinds");
            if(kinds.size()>32)throw std::runtime_error("Library preference exceeds runtime bounds");
            browse.collapsedKinds.clear();
            for(const auto& kind:kinds){
                const auto value=kind.get<std::string>();
                if(value.size()>64)throw std::runtime_error("Library preference exceeds runtime bounds");
                browse.collapsedKinds.insert(value);
            }
        }
        browse.detailOverrides.clear();
        if(j.contains("lib_detail_section_overrides")&&j["lib_detail_section_overrides"].is_array()){
            for(const auto& key:j["lib_detail_section_overrides"])
                if(key.is_string()&&(key=="components"||key=="loadout"))browse.detailOverrides.insert(key.get<std::string>());
        }
}
static void ApplySession(const nlohmann::json& j){

        // g_WindowVisible intentionally not restored — always start closed
        if (j.contains("main_tab")) {
            g_MainTab = j["main_tab"].get<int>();
            if (g_MainTab == 1) g_SwitchToLibrary = true;
            if (g_MainTab == StatisticsPage) g_NavigationView.pageRequest=StatisticsPage;
        }

        // Only qualified selections become live UI intent; the settings
        // owner preserves inactive original evidence without a runtime mirror.
        g_SelectedCharacter={};
        if(j.contains("selected_character_ref")){
            const auto selected=AlterEgo::CharacterIdentity::DecodeSelection(j["selected_character_ref"]);
            if(selected)g_SelectedCharacter=*selected;
        }
        if (j.contains("detail_tab")) g_SelectedTab = j["detail_tab"].get<int>();
        if (j.contains("equip_tab")) g_CharacterDetail.equipmentTab = j["equip_tab"].get<int>();
        if (j.contains("build_tab")) g_CharacterDetail.buildTab = j["build_tab"].get<int>();

        ApplyLibrarySession(j,Browse());
        if (j.contains("compare_saved_id"))
            g_CompareView.savedId = j["compare_saved_id"].get<std::string>();
        g_CompareView.selection={};g_CompareView.previousSelection={};
        if(j.contains("compare_character_ref"))if(const auto v=AlterEgo::CharacterIdentity::DecodeSelection(j["compare_character_ref"]))g_CompareView.selection=*v;
        if(j.contains("compare_previous_ref"))if(const auto v=AlterEgo::CharacterIdentity::DecodeSelection(j["compare_previous_ref"]))g_CompareView.previousSelection=*v;
        g_CompareView.manual=j.value("compare_manual",false);
        g_CompareView.buildTab=std::clamp(j.value("compare_build_tab",-1),-1,100);
        g_CompareView.equipmentTab=std::clamp(j.value("compare_equip_tab",0),0,100);

        // Account selector
        if (j.contains("selected_account"))
            g_SelectedAccountFilter = j["selected_account"].get<std::string>();

        // Skinventory
        if (j.contains("skin_active_tab")) g_SkinView.activeTab = j["skin_active_tab"].get<int>();
        if(j.contains("skin_filters")&&j["skin_filters"].is_object()) {
            const auto& sf=j["skin_filters"];
            g_SkinView.browserFilters.category=sf.value("category",Skinventory::Choices{});
            g_SkinView.browserFilters.weight=sf.value("weight",Skinventory::Choices{});
            g_SkinView.browserFilters.slot=sf.value("slot",Skinventory::Choices{});
            g_SkinView.browserFilters.weapon=sf.value("weapon",Skinventory::Choices{});
            g_SkinView.browserFilters.rarity=sf.value("rarity",Skinventory::Choices{});
            g_SkinView.browserFilters.Prune();
        } // Old mandatory category navigation is intentionally not a new filter.
        if (j.contains("skin_selected_id")) g_SkinView.selectedId = j["skin_selected_id"].get<uint32_t>();
        if (j.contains("skin_show_owned")) g_SkinView.showOwned = j["skin_show_owned"].get<bool>();
        if (j.contains("skin_show_unowned")) g_SkinView.showUnowned = j["skin_show_unowned"].get<bool>();
        if (j.contains("skin_view_mode")) g_SkinView.viewMode = Skinventory::Browser::NormalizeMode(j["skin_view_mode"].get<int>());
        if(j.contains("skin_expanded_groups")){
            const auto& groups=j.at("skin_expanded_groups");
            if(!groups.is_array()||groups.size()>4096)throw std::runtime_error("Malformed skin expansion preferences");
            const auto keys=groups.get<std::set<std::string>>();
            for(const auto& key:keys){
                if(key.empty()||key.size()>1024)throw std::runtime_error("Malformed skin expansion key");
                g_SkinView.expandedGroups.insert(key);
            }
        }
}
static void LoadSession(){
    g_SessionRestore=AlterEgo::Settings::RestoreDocument([]{
        return AlterEgo::Settings::Load(AlterEgo::GW2API::GetDataDirectory(),"session.json");
    },ApplySession);
}


// =========================================================================
// Achievement Tracker — Persistence
// =========================================================================

static bool SaveAchTrackerState() {
    if(!AlterEgo::Settings::Qualified(g_TrackerRestore))return false;
    const std::string path = "ach_tracked.json";

    nlohmann::json j;
    {
        std::lock_guard<std::recursive_mutex> lock(g_Achievements.progress.mutex);
        j["pinned"] = g_Achievements.pinned;
        j["popout_visible"] = g_AchView.popoutVisible;
        j["show_completed_steps"] = g_AchView.showCompletedSteps;
        j["hide_empty_cats"] = g_AchView.hideEmptyCats;
        j["hide_completed_cats"] = g_AchView.hideCompletedCats;
        j["detail_filters"] = g_AchView.detailFilters;
        j["selected_group"] = g_AchView.selectedGroupId;
        j["selected_category"] = g_AchView.selectedCatId;
        j["tree_width"] = g_AchView.treeWidth;
        j["pinned_height"] = g_AchView.pinnedHeight;
        j["tree_scroll_y"] = g_AchView.treeScrollY;
        j["list_scroll_y"] = g_AchView.listScrollY;

        nlohmann::json expanded = nlohmann::json::array();
        for (const auto& [id, exp] : g_AchView.expandedInPopout) {
            if (exp) expanded.push_back(id);
        }
        j["expanded_in_popout"] = expanded;
    }

    return SavePreferenceFile(path,j,g_TrackerRestore);
}

static void LoadAchTrackerState() {
    const std::string path = "ach_tracked.json";
    g_TrackerRestore=AlterEgo::Settings::RestoreDocument([&]{
        return AlterEgo::Settings::Load(AlterEgo::GW2API::GetDataDirectory(),path);
    },[&](const nlohmann::json& j){
        std::lock_guard<std::recursive_mutex> lock(g_Achievements.progress.mutex);
        if(j.contains("detail_filters"))AlterEgo::Settings::ValidateValue('u',j.at("detail_filters"));
        if (j.contains("pinned") && j["pinned"].is_array()) {
            g_Achievements.pinned.clear();
            for (const auto& id : j["pinned"]) g_Achievements.pinned.push_back(id.get<uint32_t>());
        }
        g_AchView.popoutVisible = j.value("popout_visible", false);
        g_AchView.showCompletedSteps = j.value("show_completed_steps", !j.value("show_remaining", true));
        g_AchView.hideEmptyCats = j.value("hide_empty_cats", false);
        g_AchView.hideCompletedCats = j.value("hide_completed_cats", false);
        g_AchView.detailFilters=j.value("detail_filters",0u)&AlterEgo::AchievementPresentation::AllFilters;
        g_AchView.selectedGroupId = j.value("selected_group", "");
        g_AchView.selectedCatId = j.value("selected_category", 0u);
        g_AchView.treeWidth = j.value("tree_width", 220.0f);
        g_AchView.pinnedHeight = j.value("pinned_height", 200.0f);
        g_AchView.treeScrollY = j.value("tree_scroll_y", 0.0f);
        g_AchView.listScrollY = j.value("list_scroll_y", 0.0f);
        if (j.contains("expanded_in_popout") && j["expanded_in_popout"].is_array()) {
            g_AchView.expandedInPopout.clear();
            for (const auto& id : j["expanded_in_popout"]) {
                g_AchView.expandedInPopout[id.get<uint32_t>()] = true;
            }
        }
        if (g_AchView.selectedCatId > 0) g_AchView.restoreScroll = true;
    });
}

// Render-thread adapters resolve the current account and selection explicitly.
static void FetchAchCategoryDefs(uint32_t catId,bool automatic){
    if(!g_Startup.Available(AlterEgo::Startup::Domain::Achievements))return;
    g_Achievements.FetchAchCategoryDefs(GetEffectiveAccountName,catId,automatic);
}
static void SendAchProgressQuery(const std::vector<uint32_t>& ids,bool automatic,uint32_t categoryId,const AlterEgo::AchievementNames::CategoryDemand* demand){
    if(!g_Startup.Available(AlterEgo::Startup::Domain::Achievements))return;
    g_Achievements.SendAchProgressQuery(GetEffectiveAccountName,g_AchView.selectedCatId,ids,automatic,categoryId,demand);
}

// DLL entry point
BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved) {
    switch (ul_reason_for_call) {
    case DLL_PROCESS_ATTACH: hSelf = hModule; break;
    case DLL_PROCESS_DETACH: break;
    case DLL_THREAD_ATTACH: break;
    case DLL_THREAD_DETACH: break;
    }
    return TRUE;
}

// Forward declarations
void AddonLoad(AddonAPI_t* aApi);
void AddonUnload();
static void ShutdownStatisticsPage();
void ProcessKeybind(const char* aIdentifier, bool aIsRelease);
void AddonRender();
void AddonOptions();
void OnMumbleIdentityUpdated(void* eventArgs);

// Fetch item/skin detail data for selected character on-demand
// PNG/JPG/JPEG assets are ordinary user-managed files, not cache records.
static Texture_t* GetCharacterPortraitTexture(const AlterEgo::Character& ch) {
    const auto stem=AlterEgo::Storage::PortraitStem(ch.name);
    if(stem.empty())return nullptr;
    auto cacheIt = s_portraitPathCache.find(stem);
    if (cacheIt == s_portraitPathCache.end()) {
        if (s_portraitMissing.find(stem) != s_portraitMissing.end()) return nullptr;
        std::string portraitDir = AlterEgo::GW2API::GetDataDirectory() + "/portraits";
        std::filesystem::create_directories(portraitDir);
        static const char* exts[] = { ".png", ".jpg", ".jpeg" };
        bool found = false;
        for (const char* ext : exts) {
            std::string path = portraitDir + "/" + stem + ext;
            std::error_code ec;
            if (std::filesystem::is_regular_file(std::filesystem::u8path(path), ec)) {
                int64_t modTime = GetFileModTime(path);
                s_portraitPathCache[stem] = { path, modTime };
                found = true;
                break;
            }
        }
        if (!found) {
            s_portraitMissing.insert(stem);
            return nullptr;
        }
        cacheIt = s_portraitPathCache.find(stem);
    }
    std::string texId = "AE_PORTRAIT_" + stem + "_" + std::to_string(cacheIt->second.modTime)+"_"+cacheIt->second.path.substr(cacheIt->second.path.find_last_of('.')+1);
    Texture_t* tex = APIDefs->Textures_Get(texId.c_str());
    if (!tex || !tex->Resource) {
        try {
            std::string bytes;
            if(AlterEgo::ExternalResource::ReadBoundedFile(std::filesystem::u8path(cacheIt->second.path),bytes,
                    AlterEgo::ExternalResource::ArtworkBytes)&&AlterEgo::ExternalResource::ImageContainer(bytes)){
                tex=APIDefs->Textures_GetOrCreateFromMemory(texId.c_str(),bytes.data(),static_cast<uint64_t>(bytes.size()));
            }else{
                // Avoid repeated decoding attempts until explicit portrait
                // rediscovery (selection/reload). Never remove the user's file.
                s_portraitPathCache.erase(stem);s_portraitMissing.insert(stem);
                return nullptr;
            }
        } catch (...) {}
    }
    return (tex && tex->Resource) ? tex : nullptr;
}


// Render a circular character avatar (size px). Uses per-character portrait if available,
// falls back to the profession icon. Draws a gold ring around it.
static void RenderCharacterAvatar(const AlterEgo::Character& ch, float size) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 pos = ImGui::GetCursorScreenPos();
    ImVec2 center(pos.x + size * 0.5f, pos.y + size * 0.5f);
    float r = size * 0.5f;

    // Background
    dl->AddCircleFilled(center, r, IM_COL32(20, 20, 26, 255), 32);

    Texture_t* tex = GetCharacterPortraitTexture(ch);
    bool drewImage = false;
    if (tex && tex->Resource) {
        // Use AddImageRounded with rounding == radius for circular crop
        dl->AddImageRounded(tex->Resource,
            ImVec2(center.x - r, center.y - r),
            ImVec2(center.x + r, center.y + r),
            ImVec2(0, 0), ImVec2(1, 1),
            IM_COL32_WHITE, r, ImDrawCornerFlags_All);
        drewImage = true;
    } else {
        // Fallback: profession icon
        const auto prof = AlterEgo::GW2API::GetProfessionInfo(ch.profession);
        if (GetProfessionIconId(ch.profession)) {
            uint32_t profIconId = GetProfessionIconId(ch.profession);
            Texture_t* ptex = AlterEgo::IconManager::GetOrRequestIcon(profIconId,prof?prof->icon_url:"");
            if (ptex && ptex->Resource) {
                // Tinted, inset slightly so the gold ring shows
                float ir = r * 0.78f;
                dl->AddImageRounded(ptex->Resource,
                    ImVec2(center.x - ir, center.y - ir),
                    ImVec2(center.x + ir, center.y + ir),
                    ImVec2(0, 0), ImVec2(1, 1),
                    IM_COL32(230, 220, 180, 255), ir, ImDrawCornerFlags_All);
                drewImage = true;
            }
        }
    }

    if (!drewImage) {
        // Initial placeholder — first letter
        std::string initial = ch.name.empty() ? "?" : ch.name.substr(0, 1);
        ImVec2 ts = ImGui::CalcTextSize(initial.c_str());
        dl->AddText(ImVec2(center.x - ts.x * 0.5f, center.y - ts.y * 0.5f),
            IM_COL32(180, 160, 110, 220), initial.c_str());
    }

    // Gold ring
    dl->AddCircle(center, r, IM_COL32(197, 161, 85, 220), 32, 1.5f);
    dl->AddCircle(center, r - 1.5f, IM_COL32(0, 0, 0, 90), 32, 1.0f);

    ImGui::Dummy(ImVec2(size, size));
}


// Truncate a string with "..." so its rendered width fits maxW.
static std::string TruncateToWidth(const std::string& s, float maxW) {
    if (ImGui::CalcTextSize(s.c_str()).x <= maxW) return s;
    const char* ell = "..."; // …
    float ellW = ImGui::CalcTextSize(ell).x;
    int lo = 0, hi = (int)s.size();
    while (lo < hi) {
        int mid = (lo + hi + 1) / 2;
        if (ImGui::CalcTextSize(s.substr(0, mid).c_str()).x + ellW <= maxW) lo = mid;
        else hi = mid - 1;
    }
    return s.substr(0, lo) + ell;
}


// Shared action for both Characters detail sub-tabs. Implemented after the
// save-dialog opener, so the Equipment view can call it without duplicating
// build-selection logic.
// One navigation path for the Library menu, saved Fashion and imported builds.
void NavigateToLibraryCollection(int collection) {
    // Inline editing owns the selected Loadout until Save/Discard.
    if(AlterEgo::LibraryRuntime::Draft().mode&&collection!=0){if(APIDefs)APIDefs->GUI_SendAlert("Save or cancel the current Loadout edit first.");return;}
    MarkNavigation();
    Browse().collection = (collection >= 0 && collection <= 3) ? collection : 0;
    g_SwitchToLibrary = true;
    g_WindowVisible = true;
    SaveSettings();
}

#include "FashionUI.h"

static bool SelectProfessionCharacterEntry(const char*,bool,const std::string&,const std::string&,
    const char*,ImGuiSelectableFlags,const std::string&);
using FashionAction=AlterEgo::FashionView::FashionAction;
static AlterEgo::FashionView::Controller g_FashionView({
    g_FashionListWidth,[]{return AlterEgo::LibraryRuntime::Draft().mode;},OtherLibraryEditorOpen,LibraryDraftOpen,
    BuildWardrobeLink,CharacterAddressFor,ResolveSourceIdentity,NavigateToLibraryCollection,
    SelectProfessionCharacterEntry,PieUI_PreviewChatLink,CanPreviewInGame,MarkNavigation,SaveSettings
});
AlterEgo::FashionView::Controller& FashionController(){return g_FashionView;}

// Character-wide actions live in the header, not in either detail tab.
// Keep character metadata in the identity column beside the avatar, rather than
// orphaned beneath the Save / Share / Fashion action column. Wrap complete
// icon/value pairs to another line when the identity column gets narrow.
static void RenderCharacterHeaderMetadata(const AlterEgo::Character& ch, float width) {
    const int birthdayDays = DaysUntilBirthday(ch.created);
    const int age = CharacterAgeYears(ch.created);
    if (birthdayDays == 0 && age >= 0) {
        ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.0f, 1.0f),
            "Happy Birthday! Turning %d today!", age);
        return;
    }

    const ImVec4 dim(0.50f, 0.47f, 0.40f, 1.0f);
    const ImVec4 separatorColor(0.40f, 0.37f, 0.30f, 1.0f);
    const float iconSize = ImGui::GetTextLineHeight();
    const float rowHeight = ImGui::GetTextLineHeightWithSpacing() + 2.0f;
    const float left = ImGui::GetCursorScreenPos().x;
    const float top = ImGui::GetCursorScreenPos().y;
    const float right = left + ImMax(1.0f, width);
    const float itemGap = 8.0f;
    const float separatorWidth = ImGui::CalcTextSize("-").x + 12.0f;
    float nextX = left;
    float rowY = top;
    ImGui::BeginGroup();

    auto drawPair = [&](uint32_t iconId, const char* url, const char* tooltip,
                        const std::string& value, bool separate) {
        Texture_t* tex = AlterEgo::IconManager::GetOrRequestIcon(iconId,url?url:"");
        const float imageWidth = tex && tex->Resource ? iconSize :
            ImGui::CalcTextSize(tooltip).x;
        const float pairWidth = imageWidth + 4.0f +
            ImGui::CalcTextSize(value.c_str()).x;
        bool hasPrevious = nextX > left + 0.5f;
        float leading = hasPrevious && separate ? separatorWidth : 0.0f;
        if (hasPrevious && nextX + leading + pairWidth > right) {
            nextX = left;
            rowY += rowHeight;
            hasPrevious = false;
            leading = 0.0f;
        }
        ImGui::SetCursorScreenPos(ImVec2(nextX, rowY));
        ImGui::BeginGroup();
        if (hasPrevious && separate) {
            ImGui::TextColored(separatorColor, "-");
            ImGui::SameLine(0.0f, 6.0f);
        }
        if (tex && tex->Resource) {
            ImGui::Image(tex->Resource, ImVec2(iconSize, iconSize));
        } else {
            ImGui::TextColored(dim, "%s", tooltip);
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tooltip);
        ImGui::SameLine(0.0f, 4.0f);
        ImGui::TextColored(dim, "%s", value.c_str());
        ImGui::EndGroup();
        nextX = ImGui::GetItemRectMax().x + itemGap;
    };

    if (age >= 0) {
        drawPair(43766,
            "https://render.guildwars2.com/file/1932B731E2F70F2F1E3D453A4B7C26B24CF647C0/603246.png",
            "Age", std::to_string(age) + "y", true);
    }
    if (birthdayDays > 0) {
        drawPair(98501,
            "https://render.guildwars2.com/file/5C759EC1C95F3BE53C167A7D9F0D27BF3AE56277/625611.png",
            "Birthday", std::to_string(birthdayDays) + "d away", true);
    }
    const auto login = CharacterLastLogin(ch);
    if (login > 0) {
        const int elapsed = (int)difftime(std::time(nullptr), (time_t)login);
        const std::string ago = elapsed < 60 ? "Just now" :
            elapsed < 3600 ? std::to_string(elapsed / 60) + "m ago" :
            elapsed < 86400 ? std::to_string(elapsed / 3600) + "h ago" :
            std::to_string(elapsed / 86400) + "d ago";
        drawPair(68326,
            "https://render.guildwars2.com/file/01E7C8B0EB04F6E0CB25AA0403C96E0355B63A39/924581.png",
            "Last login", ago, true);
    }
    for (size_t i = 0; i < ch.crafting.size(); ++i) {
        const auto& craft = ch.crafting[i];
        const int level = i < ch.crafting_levels.size() ? ch.crafting_levels[i] : 0;
        drawPair(GetCraftingIconId(craft), GetCraftingIconUrl(craft),
                 craft.c_str(), std::to_string(level), i == 0);
    }
    ImGui::EndGroup();
}

static void RenderCharacterHeaderActions(const AlterEgo::Character& ch, float buttonWidth) {
    ImGui::PushID("##character_header_actions");
    // GroupOffset preserves the manually positioned header X across multiple
    // ImGui::Button calls. Without this, only Save stays right-aligned and the
    // following Share button jumps to the left margin.
    ImGui::BeginGroup();
    RenderSaveLiveBuildAction(ch, g_CharacterDetail, 0, true, buttonWidth);
    ImGui::EndGroup();
    ImGui::PopID();
}

static AlterEgo::CharacterDetailView::Actions CharacterDetailActions(){
    return {OpenInventoryItem,OpenSaveLiveBuildDialog,[]{MarkNavigation();g_DetailsFetched=false;},
        CanPreviewInGame,PieUI_PreviewChatLink,RenderWeaponSkillSection,EncodeBuildTabChatLink,
        RenderLiveSpecializations,
        RenderLiveProfessionPairs,
        RenderLiveSkills};
}

// =========================================================================
// Chat Build Detection — event handler + toast notification
// =========================================================================

static const char* ChatChannelName(ChatMessageType type) {
    switch (type) {
        case ChatMsg_Party:         return "Party";
        case ChatMsg_Squad:         return "Squad";
        case ChatMsg_Whisper:       return "Whisper";
        case ChatMsg_Local:         return "Local";
        case ChatMsg_Map:           return "Map";
        case ChatMsg_Guild:         return "Guild";
        case ChatMsg_TeamPvP:       return "PvP";
        case ChatMsg_TeamWvW:       return "WvW";
        default:                    return "Chat";
    }
}

static void OnEvChatMessage(void* eventArgs) {
    AlterEgo::Callbacks::Gate::Lease callbackLease(AlterEgo::Callbacks::Runtime());
    if (!callbackLease||!g_Startup.CoreActive()) return;
    if (!eventArgs) return;
    g_ChatAddonConnected = true;
    if (!g_ChatDetectionEnabled.load()) return;

    EvChatMessage* msg = (EvChatMessage*)eventArgs;

    // Only process message types that have ChatGenericMessage with Content
    if (msg->Type != ChatMsg_Party && msg->Type != ChatMsg_Squad &&
        msg->Type != ChatMsg_Whisper && msg->Type != ChatMsg_Local &&
        msg->Type != ChatMsg_Map && msg->Type != ChatMsg_Guild &&
        msg->Type != ChatMsg_TeamPvP && msg->Type != ChatMsg_TeamWvW)
        return;

    // Skip our own outgoing whispers
    if (msg->Type == ChatMsg_Whisper && (msg->Flags & ChatFlag_Whisper_IsFromMe))
        return;

    // All GenericMessage types share the same union offset
    ChatGenericMessage* gm = &msg->Whisper;
    if (!gm->Content) return;

    // The host owns eventArgs and all pointers inside it; do not retain them.
    // Chat is short; bound copying before allocating or parsing.
    try {
        auto copy=[](const char* p,size_t limit)->std::string{
            if(!p)return {};
            size_t n=0;while(n<limit && p[n])++n;
            if(n==limit)return {};
            return std::string(p,n);
        };
        auto content=copy(gm->Content,16384);
        if(content.find("AE2:")==std::string::npos&&content.find("[&")==std::string::npos)return;
        auto sender=gm->CharacterName?copy(gm->CharacterName,256):std::string("Unknown");
        g_ChatBuildInbox.Push({msg->Type,std::move(content),std::move(sender)});
    }catch(...){ /* Never unwind into the event dispatcher. */ }
}

static void HandleChatBuildInput(const ChatBuildInput& input) {
    if(!g_ChatBuildDetection)return;
    const auto& content=input.content;
    const auto& sender=input.sender;
    // Skip our own messages (no toast for builds we posted ourselves)
    if (!g_CurrentCharName.empty() && sender == g_CurrentCharName)
        return;

    // --- Priority 1: Detect AE2: compact build codes (includes gear) ---
    {
        size_t ae2pos = content.find("AE2:");
        if (ae2pos != std::string::npos) {
            // Extract the AE2 code (runs until whitespace or end of string)
            size_t ae2end = content.find_first_of(" \t\n\r", ae2pos);
            std::string ae2code = (ae2end != std::string::npos)
                ? content.substr(ae2pos, ae2end - ae2pos)
                : content.substr(ae2pos);

            // Quick-decode to extract profession info for the toast
            auto ae2data = AlterEgo::ChatLink::Base64Decode(ae2code.substr(4));
            if (ae2data.size() >= 4 && (ae2data[0] == 2 || ae2data[0] == 3)) {
                uint8_t ae2flags = ae2data[1];
                bool ae2hasGear = (ae2flags >> 3) & 1;
                uint8_t linkLen = ae2data[2];
                if (3 + linkLen <= ae2data.size()) {
                    std::vector<uint8_t> linkBytes(ae2data.begin() + 3, ae2data.begin() + 3 + linkLen);
                    std::string b64 = AlterEgo::ChatLink::Base64Encode(linkBytes.data(), linkBytes.size());
                    std::string chatLink = "[&" + b64 + "]";

                    AlterEgo::DecodedBuildLink decoded;
                    if (AlterEgo::ChatLink::DecodeBuild(chatLink, decoded)) {
                        std::string profession = ProfessionFromCode(decoded.profession);
                        if (profession != "Unknown") {
                            std::string specName;
                            for (int i = 2; i >= 0; i--) {
                                if (decoded.specs[i].spec_id != 0) {
                                    const auto si = AlterEgo::GW2API::GetSpecInfo(decoded.specs[i].spec_id);
                                    if (si && si->elite) specName = si->name;
                                    break;
                                }
                            }

                            // Suppress the auto-toast when Pie UI is present — it renders
                            // chat build codes as clickable links and imports explicitly.
                            if (!g_PieUIPresent.load()) {
                                g_BuildToast.active = true;
                                g_BuildToast.sender = sender;
                                g_BuildToast.chat_link = chatLink;
                                g_BuildToast.ae2_code = ae2code;
                                g_BuildToast.profession = profession;
                                g_BuildToast.spec_name = specName;
                                g_BuildToast.channel = ChatChannelName(input.type);
                                g_BuildToast.has_gear = ae2hasGear;
                                g_ToastNeedsFocus = true;
                            }

                            // Pre-fetch palette data so import is instant
                            if (!AlterEgo::GW2API::HasPaletteData(profession)) {
                                AlterEgo::GW2API::FetchProfessionPaletteAsync(profession);
                            }

                            if (APIDefs) {
                                std::string log = "AE2 build detected in " + std::string(ChatChannelName(input.type))
                                    + " from " + sender + ": " + profession;
                                if (!specName.empty()) log += " (" + specName + ")";
                                if (ae2hasGear) log += " [with gear]";
                                APIDefs->Log(LOGL_DEBUG, "AlterEgo", log.c_str());
                            }
                            return; // AE2 found, done
                        }
                    }
                }
            }
        }
    }

    // --- Priority 2: Detect native GW2 build chat links [&...] ---
    {
        size_t pos = 0;
        while ((pos = content.find("[&", pos)) != std::string::npos) {
            size_t end = content.find(']', pos);
            if (end == std::string::npos) break;

            std::string link = content.substr(pos, end - pos + 1);
            // GW2 internal chat format escapes ] as \] — strip the backslash
            size_t bs = link.size() - 2; // position before ]
            if (bs > 0 && link[bs] == '\\') link.erase(bs, 1);
            pos = end + 1;

            auto linkType = AlterEgo::ChatLink::DetectType(link);
            if (linkType != AlterEgo::LINK_BUILD) continue;

            AlterEgo::DecodedBuildLink decoded;
            if (!AlterEgo::ChatLink::DecodeBuild(link, decoded)) continue;

            std::string profession = ProfessionFromCode(decoded.profession);
            if (profession == "Unknown") continue;

            std::string specName;
            for (int i = 2; i >= 0; i--) {
                if (decoded.specs[i].spec_id != 0) {
                    const auto si = AlterEgo::GW2API::GetSpecInfo(decoded.specs[i].spec_id);
                    if (si && si->elite) specName = si->name;
                    break;
                }
            }

            // Suppress the auto-toast when Pie UI is present (see AE2 branch above).
            if (!g_PieUIPresent.load()) {
                g_BuildToast.active = true;
                g_BuildToast.sender = sender;
                g_BuildToast.chat_link = link;
                g_BuildToast.ae2_code.clear();
                g_BuildToast.profession = profession;
                g_BuildToast.spec_name = specName;
                g_BuildToast.channel = ChatChannelName(input.type);
                g_BuildToast.has_gear = false;
                g_ToastNeedsFocus = true;
            }

            // Pre-fetch palette data so import is instant
            if (!AlterEgo::GW2API::HasPaletteData(profession)) {
                AlterEgo::GW2API::FetchProfessionPaletteAsync(profession);
            }

            if (APIDefs) {
                std::string log = "Build link detected in " + std::string(ChatChannelName(input.type))
                                + " from " + sender + ": " + profession;
                if (!specName.empty()) log += " (" + specName + ")";
                APIDefs->Log(LOGL_DEBUG, "AlterEgo", log.c_str());
            }

            break;
        }
    }
}

static void RenderBuildToast() {
    if (!g_BuildToast.active) return;

    ThemeGuard themeGuard;

    namespace UI=AlterEgo::UI;
    const float actionWidth=std::max(UI::ActionButtonWidth("Import to Library"),UI::ActionButtonWidth("Dismiss"));
    const float toastWidth=std::max(1.f,std::min(ImGui::GetIO().DisplaySize.x-24.f,
        std::max(380.f,2.f*actionWidth+36.f)));

    // Position: use saved position, or auto-center horizontally
    ImVec2 displaySize = ImGui::GetIO().DisplaySize;
    float posX = (g_ToastPosX < 0) ? (displaySize.x - toastWidth) * 0.5f : g_ToastPosX;
    float posY = g_ToastPosY;

    if (!g_ToastPosInitialized) {
        ImGui::SetNextWindowPos(ImVec2(posX, posY), ImGuiCond_Always);
        g_ToastPosInitialized = true;
    } else {
        ImGui::SetNextWindowPos(ImVec2(posX, posY), ImGuiCond_Appearing);
    }
    ImGui::SetNextWindowSize(ImVec2(toastWidth, 0), ImGuiCond_Always);
    if (g_ToastNeedsFocus) {
        ImGui::SetNextWindowFocus();
        g_ToastNeedsFocus = false;
    }

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize
        | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_AlwaysAutoResize
        | ImGuiWindowFlags_NoSavedSettings;

    // Gold highlight border for attention
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.90f, 0.75f, 0.25f, 0.90f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 2.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14, 12));

    bool open = true;
    if (AlterEgo::UI::BeginWindow("Build Detected##AE_Toast", &open, flags, AlterEgo::UI::BackgroundRole::Protected)) {
        // Track position for drag-to-reposition
        ImVec2 wp = ImGui::GetWindowPos();
        if (wp.x != posX || wp.y != posY) {
            g_ToastPosX = wp.x;
            g_ToastPosY = wp.y;
        }

        // Header — gold accent bar
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 winPos = ImGui::GetWindowPos();
        ImVec2 winSize = ImGui::GetWindowSize();
        dl->AddRectFilled(
            ImVec2(winPos.x + 1, winPos.y + 1),
            ImVec2(winPos.x + winSize.x - 1, winPos.y + 5),
            IM_COL32(230, 190, 65, 220));

        ImGui::Spacing();

        // Wrap notification text rather than allowing it to leave the window.
        ImGui::PushTextWrapPos(0.f);
        // Title line
        ImGui::TextColored(ImVec4(0.90f, 0.75f, 0.25f, 1.0f), "BUILD SHARED");
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.5f, 0.47f, 0.40f, 1.0f), "via %s", g_BuildToast.channel.c_str());

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        // Sender + profession info (no sender on an explicit Pie UI hand-off)
        if (!g_BuildToast.sender.empty()) {
            ImGui::Text("From:");
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "%s", g_BuildToast.sender.c_str());
        }

        ImGui::Text("Build:");
        ImGui::SameLine();
        if (!g_BuildToast.spec_name.empty()) {
            ImGui::TextColored(ImVec4(0.9f, 0.87f, 0.78f, 1.0f), "%s (%s)",
                g_BuildToast.spec_name.c_str(), g_BuildToast.profession.c_str());
        } else {
            ImGui::TextColored(ImVec4(0.9f, 0.87f, 0.78f, 1.0f), "%s",
                g_BuildToast.profession.c_str());
        }

        if (g_BuildToast.has_gear) {
            ImGui::TextColored(ImVec4(0.35f, 0.82f, 0.35f, 1.0f), "Includes gear, runes & sigils");
        } else {
            ImGui::TextColored(ImVec4(0.5f, 0.47f, 0.40f, 1.0f), "Traits & skills only");
        }

        ImGui::Spacing();
        ImGui::Spacing();

        ImGui::PopTextWrapPos();
        // Action buttons — same measured minimum as the other action footers.
        const float available=std::max(1.f,ImGui::GetContentRegionAvail().x);
        const float half=(available-ImGui::GetStyle().ItemSpacing.x)*.5f;
        const bool sideBySide=half>=UI::ActionButtonWidth("Import to Library")&&half>=UI::ActionButtonWidth("Dismiss");
        const float buttonWidth=sideBySide?half:available;
        const float buttonHeight=std::max(32.f,UI::ActionButtonHeight());
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.45f, 0.18f, 0.90f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.25f, 0.60f, 0.25f, 0.95f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.30f, 0.70f, 0.30f, 1.00f));
        if (AlterEgo::UI::AvailableActionButton("Import to Library",AlterEgo::UI::ButtonRole::Standard,!LibraryDraftOpen(),
                "Finish the current Library editor first.",ImVec2(buttonWidth,buttonHeight))) {
            std::string buildName = g_BuildToast.spec_name.empty()
                ? g_BuildToast.profession
                : g_BuildToast.spec_name;
            if (!g_BuildToast.sender.empty())
                buildName += " (" + g_BuildToast.sender + ")";

            AlterEgo::SavedBuild sb;
            bool imported = false;

            if (!g_BuildToast.ae2_code.empty()) {
                // AE2 import — includes gear data
                std::string ae2err;
                if (ImportBuildFromAE2(g_BuildToast.ae2_code, sb, ae2err)) {
                    sb.name = buildName;
                    imported = SaveImportedBuild(std::move(sb),ae2err)>=0;
                    if (APIDefs) APIDefs->GUI_SendAlert(imported?"Full build imported from chat!":ae2err.c_str());
                } else if (ae2err.find("Loading") != std::string::npos) {
                    // Palette data still loading — don't dismiss, let user retry
                    if (APIDefs) APIDefs->GUI_SendAlert("Loading skill data... click Import again.");
                } else {
                    if (APIDefs) {
                        std::string alertMsg = "AE2 import failed: " + ae2err;
                        APIDefs->GUI_SendAlert(alertMsg.c_str());
                    }
                }
            } else {
                // Plain chat link — traits & skills only
                std::string profession = g_BuildToast.profession;
                if (!profession.empty() && !AlterEgo::GW2API::HasPaletteData(profession)) {
                    AlterEgo::GW2API::FetchProfessionPaletteAsync(profession,true);
                    if (APIDefs) APIDefs->GUI_SendAlert("Loading skill data... click Import again.");
                } else if (DecodeBuildLink(g_BuildToast.chat_link, buildName, AlterEgo::GameMode::PvE, sb)) {
                    std::string error;
                    imported = SaveImportedBuild(std::move(sb),error)>=0;
                    if (APIDefs) APIDefs->GUI_SendAlert(imported?"Build imported from chat!":error.c_str());
                } else {
                    if (APIDefs) APIDefs->GUI_SendAlert("Failed to import build. Try again.");
                }
            }

            if (imported) g_BuildToast.active = false;
        }
        ImGui::PopStyleColor(3);

        if(sideBySide)ImGui::SameLine();

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.22f, 0.20f, 0.12f, 0.80f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.35f, 0.30f, 0.14f, 0.90f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.45f, 0.38f, 0.16f, 1.00f));
        if (RenderActionButton("Dismiss", ImVec2(buttonWidth, buttonHeight))) {
            g_BuildToast.active = false;
        }
        ImGui::PopStyleColor(3);

        ImGui::Spacing();
    }
    ImGui::End();

    // X button also dismisses
    if (!open) {
        g_BuildToast.active = false;
    }

    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(1);
}

// =========================================================================
// Pie UI bridge handlers
// =========================================================================

// Pie UI announced itself (on its load, or replying to our ping).
static void OnPieUIReady(void* /*eventArgs*/) {
    AlterEgo::Callbacks::Gate::Lease callbackLease(AlterEgo::Callbacks::Runtime());
    if (!callbackLease) return;
    g_PieUIPresent.store(true);
}

// Pie UI (or any addon) is probing for Alter Ego — reply with our presence.
static void OnAlterEgoPing(void* /*eventArgs*/) {
    AlterEgo::Callbacks::Gate::Lease callbackLease(AlterEgo::Callbacks::Runtime());
    if (!callbackLease||!g_Startup.Ready()) return;
    if (APIDefs && APIDefs->Events_Raise)
        APIDefs->Events_Raise(EV_ALTER_EGO_READY, nullptr);
}

// User clicked a build link in Pie UI's chat. Payload is the full "AE2:..." code
// (or a bare "[&...]" build link). Surface it via the build toast for confirmation —
// the toast's Import button does the actual import. Runs on Pie UI's thread (Nexus
// dispatches synchronously), so copy the payload immediately.
static void OnPieImportBuild(void* eventArgs) {
    AlterEgo::Callbacks::Gate::Lease callbackLease(AlterEgo::Callbacks::Runtime());
    if (!callbackLease||!g_Startup.CoreActive()) return;
    if (!eventArgs) return;
    try {
        const auto* p=static_cast<const char*>(eventArgs);
        size_t n=0;while(n<4096 && p[n])++n;
        if(n==0||n==4096)return;
        g_PieBuildInbox.Push(std::string(p,n));
    }catch(...){ /* Never unwind into the event dispatcher. */ }
}

static void HandlePieBuildInput(const std::string& payload) {
    std::string ae2code, chatLink;
    bool hasGear = false;

    if (payload.rfind("AE2:", 0) == 0) {
        ae2code = payload;
        auto ae2data = AlterEgo::ChatLink::Base64Decode(payload.substr(4));
        if (ae2data.size() >= 4 && (ae2data[0] == 2 || ae2data[0] == 3)) {
            uint8_t flags = ae2data[1];
            hasGear = (flags >> 3) & 1;
            uint8_t linkLen = ae2data[2];
            if (3 + (size_t)linkLen <= ae2data.size()) {
                std::vector<uint8_t> linkBytes(ae2data.begin() + 3, ae2data.begin() + 3 + linkLen);
                chatLink = "[&" + AlterEgo::ChatLink::Base64Encode(linkBytes.data(), linkBytes.size()) + "]";
            }
        }
    } else if (payload.rfind("[&", 0) == 0) {
        chatLink = payload;
    } else {
        return; // unrecognized payload
    }
    if (chatLink.empty()) return;

    AlterEgo::DecodedBuildLink decoded;
    if (!AlterEgo::ChatLink::DecodeBuild(chatLink, decoded)) return;

    std::string profession = ProfessionFromCode(decoded.profession);
    if (profession == "Unknown") return;

    std::string specName;
    for (int i = 2; i >= 0; i--) {
        if (decoded.specs[i].spec_id != 0) {
            const auto si = AlterEgo::GW2API::GetSpecInfo(decoded.specs[i].spec_id);
            if (si && si->elite) specName = si->name;
            break;
        }
    }

    {
        g_BuildToast.active = true;
        g_BuildToast.sender.clear();        // no chat sender on an explicit Pie hand-off
        g_BuildToast.chat_link = chatLink;
        g_BuildToast.ae2_code = ae2code;    // empty if a bare [&...] link
        g_BuildToast.profession = profession;
        g_BuildToast.spec_name = specName;
        g_BuildToast.channel = "Pie UI";
        g_BuildToast.has_gear = hasGear;
        g_ToastNeedsFocus = true;
    }

    // Pre-fetch palette data so the import is instant when the user confirms.
    if (!AlterEgo::GW2API::HasPaletteData(profession))
        AlterEgo::GW2API::FetchProfessionPaletteAsync(profession);
}

void DrawInventoryCharacterLabel(ImDrawList* draw,ImVec2 min,ImVec2 max,const std::string& profession,const std::string& name){
    DrawProfessionCharacterEntry(draw,min,max,profession,name);
}

static void CharacterSelectorActions(const std::string& name,const std::string& account);
// Shared selectable row for single-target and multi-target character pickers.
// Keep the native ImGui control responsible for selection, hover and keyboard focus.
static bool SelectProfessionCharacterEntry(const char* id, bool selected,
    const std::string& profession, const std::string& name,
    const char* prefix = nullptr, ImGuiSelectableFlags flags = ImGuiSelectableFlags_None,const std::string& account={}) {
    const ImVec2 size(0.0f, ImMax(24.0f, ImGui::GetTextLineHeightWithSpacing()+3.0f));
    const bool clicked=ImGui::Selectable(id,selected,flags,size);
    DrawProfessionCharacterEntry(ImGui::GetWindowDrawList(),
        ImGui::GetItemRectMin(),ImGui::GetItemRectMax(),profession,name,prefix);
    AlterEgo::UI::EntityContext("##character_name",[&]{CharacterSelectorActions(name,account.empty()?AlterEgo::NativeAccounts::VerifiedAccountForCharacter(name):account);});
    return clicked;
}

bool RenderCharacterMultiFilter(const char* label,AlterEgo::NativeInventory::CharacterSelections& selected,
                                const std::vector<AlterEgo::CharacterIdentity::Address>& candidates) {
    using namespace AlterEgo;
    ImGui::PushID(label);UI::FilterFieldLabel(label);
    std::map<CharacterOrder::Key,CharacterIdentity::Address> available;
    std::set<CharacterOrder::Key> keys;
    for(const auto& address:candidates){
        const CharacterOrder::Key key{address.account,address.name};
        available.emplace(key,address);keys.insert(key);
    }
    const auto order=OrderedCharacterKeys(keys);
    const bool single=selected.size()==1;
    const auto preview=selected.empty()?std::string("All"):
        single?selected.begin()->second.name:std::to_string(selected.size())+" selected";
    const auto profession=single?selected.begin()->second.evidence.profession:std::string{};
    const bool decorated=!profession.empty();
    const auto pos=ImGui::GetCursorScreenPos();
    const float width=UI::FilterFieldWidth(),height=ImGui::GetFrameHeight();
    auto* draw=ImGui::GetWindowDrawList();
    bool changed=false;
    if(UI::BeginCombo("##value",decorated?"":preview.c_str(),0,width)){
        if(ImGui::Selectable("All",selected.empty(),ImGuiSelectableFlags_DontClosePopups)&&!selected.empty()){
            selected.clear();changed=true;
        }
        std::set<CharacterIdentity::Ref> visible;
        for(const auto& key:order){
            const auto& address=available.at(key);
            const auto ref=address.Reference();visible.insert(ref);
            ImGui::PushID(ref.account.c_str());ImGui::PushID(std::to_string(ref.id).c_str());
            const auto prior=selected.find(ref);
            const bool on=prior!=selected.end()&&prior->second.Matches(address);
            if(SelectProfessionCharacterEntry("##character",on,address.binding.evidence.profession,
                address.name,nullptr,ImGuiSelectableFlags_DontClosePopups,address.account)){
                if(on)selected.erase(ref);
                else selected[ref]={ref,address.binding.evidence,address.name,false};
                changed=true;
            }
            ImGui::PopID();ImGui::PopID();
        }
        for(auto it=selected.begin();it!=selected.end();){
            if(visible.count(it->first)){++it;continue;}
            ImGui::PushID(it->first.account.c_str());ImGui::PushID(std::to_string(it->first.id).c_str());
            const auto name=it->second.name+" (unavailable)";
            const bool remove=ImGui::Selectable(name.c_str(),true,ImGuiSelectableFlags_DontClosePopups);
            ImGui::PopID();ImGui::PopID();
            if(remove){it=selected.erase(it);changed=true;}else ++it;
        }
        ImGui::EndCombo();
    }else if(single){
        const auto& selection=selected.begin()->second;
        const auto current=NativeAccounts::ResolveCharacterAddress(selection.ref);
        if(current&&selection.Matches(*current)){
            ImGui::PushID(preview.c_str());UI::EntityContext("##character_filter_actions",[&]{CharacterSelectorActions(current->name,current->account);});ImGui::PopID();
        }
    }
    if(decorated)DrawProfessionCharacterEntry(draw,pos,ImVec2(pos.x+width,pos.y+height),profession,preview,nullptr,true);
    ImGui::PopID();return changed;
}


static void ActivateSavedBuildCompare(const AlterEgo::SavedBuild& build) {
    g_CompareView.selection={};g_CompareView.previousSelection={};
    g_CompareView.buildTab=-1;g_CompareView.equipmentTab=0;
    // A portable association can be resolved only by unique retained
    // evidence, never by the original capture name. Keep an unresolved
    // source selected so it cannot silently substitute another character.
    if(build.source_identity){
        const auto& source=*build.source_identity;
        g_CompareView.selection={{source.account,0},source.evidence,source.name,false};
        if(const auto address=ResolveSourceIdentity(source))g_CompareView.selection.Accept(*address);
        g_CompareView.previousSelection=g_CompareView.selection;
    }
    g_CompareView.savedId=build.id;g_CompareView.manual=true;
    MarkNavigation();g_SwitchToCompare=true;
}

// Render the full Build Library tab
// Read-only saved-vs-retrieved comparison. Only checks gear fields that were
// actually recorded in the saved set, so legacy builds don't produce false
// mismatches for unknown infusions or exact item IDs.
static int GetActiveBuildIndex(const AlterEgo::Character& ch) {
    for (int i = 0; i < (int)ch.build_tabs.size(); ++i)
        if (ch.build_tabs[i].is_active) return i;
    for (int i = 0; i < (int)ch.build_tabs.size(); ++i)
        if (ch.build_tabs[i].tab == ch.active_build_tab) return i;
    return ch.build_tabs.empty() ? -1 : 0;
}
// Search only positively identified cached active specialization metadata.
static bool MatchesCharacterRoster(const AlterEgo::Character& ch,const std::vector<std::string>& words){
    if(words.empty())return true;
    std::string elite;
    const int index=GetActiveBuildIndex(ch);
    if(index>=0){
        const auto& build=ch.build_tabs[index];
        if(build.is_active||(ch.active_build_tab>0&&build.tab==ch.active_build_tab)){
            for(const auto& line:build.specializations){
                if(!line.spec_id)continue;
                const auto spec=AlterEgo::GW2API::GetSpecInfo(line.spec_id);
                if(spec&&spec->elite&&spec->profession==ch.profession&&!spec->name.empty()){
                    elite=spec->name;break;
                }
            }
        }
    }
    return AlterEgo::CharacterRosterSearch::Matches(words,ch.name,ch.profession,ch.race,elite,ch.crafting);
}
static bool HasLiveSpecCacheMismatch(const AlterEgo::Character& ch) {
    if (!g_WarnStaleSpecialization) return false;
    const int index = GetActiveBuildIndex(ch);
    if (index < 0) return false;
    const auto cached=ch.build_tabs[index].specializations[2].spec_id;
    return ch.name==g_CurrentCharName&&g_LiveSpecialization!=0&&cached!=0&&g_LiveSpecialization!=cached;
}
static const char* GetSpecNameForWarning(uint32_t id) {
    const auto info = AlterEgo::GW2API::GetSpecInfo(id);
    return info && !info->name.empty() ? info->name.c_str() : "Unknown";
}
static int GetActiveEquipmentTab(const AlterEgo::Character& ch) {
    return ch.active_equipment_tab > 0 ? ch.active_equipment_tab : 1;
}
static AlterEgo::BuildComparison CalculateSavedVsLiveComparison(
    const AlterEgo::SavedBuild& saved, const AlterEgo::Character& liveCharacter,
    const AlterEgo::BuildTemplate& live, int equipmentTab, bool compareExactItems) {
    return AlterEgo::ComparisonRuntime::Calculate(saved,liveCharacter,live,equipmentTab,compareExactItems,{
        LiveCompanionSlots,RevenantTypedContext,CanonicalCompanionIdentity,
        [](bool legend,uint32_t id){return ResolveProfessionChoice(legend,id).name;},
        GearSlotDisplayName,ResolveGearInfusionCapacity});
}

// Expected identity, actual recognition and evidence are distinct. Both
// Characters and automatic Compare consume the same ranked candidate results.
static const AlterEgo::SavedBuild* FindCompatibleLoadout(const AlterEgo::Character& ch,const std::string& id){
    for(const auto& saved:AlterEgo::GW2API::GetSavedBuilds())
        if(saved.id==id&&saved.profession==ch.profession)return &saved;
    return nullptr;
}
static AlterEgo::CharacterLoadout::Choice ExpectedLoadout(const AlterEgo::Character& ch){
    using namespace AlterEgo::CharacterLoadout;
    const auto address=CharacterAddressFor(ch);
    if(!address)return {};
    return Resolve(AlterEgo::NativeAccounts::ExpectedLoadout(address->Reference()),[&](const auto& id){
        return FindCompatibleLoadout(ch,id)!=nullptr;
    });
}
static void SetExpectedLoadout(const AlterEgo::Character& ch,const AlterEgo::CharacterLoadout::Choice& choice){
    const auto address=CharacterAddressFor(ch);
    if(!address){if(APIDefs)APIDefs->GUI_SendAlert("Character identity unavailable. Refresh and try again.");return;}
    if(AlterEgo::NativeAccounts::ExpectedLoadout(address->Reference())==choice)return;
    if(choice.mode==AlterEgo::CharacterLoadout::Mode::Explicit&&!FindCompatibleLoadout(ch,choice.id))return;
    if(!AlterEgo::NativeAccounts::SetExpectedLoadout(*address,choice))
        if(APIDefs)APIDefs->GUI_SendAlert("Could not save Loadout assignment.");
}
struct RankedRecognition {
    std::string candidateId,matchedId;
    AlterEgo::ConfigurationHealth health;
    bool source=false,credible=false;
};
static RankedRecognition RankCharacterLoadouts(const AlterEgo::Character& ch,int buildIndex,int equipTab,bool credibleOnly){
    RankedRecognition best;
    if(buildIndex<0||buildIndex>=static_cast<int>(ch.build_tabs.size()))return best;
    const auto address=CharacterAddressFor(ch);
    const auto unique=address?AlterEgo::NativeAccounts::ResolveCharacterEvidence(address->account,address->binding.evidence):std::nullopt;
    const bool verifiedSource=address&&unique&&AlterEgo::CharacterIdentity::SameAddress(*address,*unique);
    for(const auto& saved:AlterEgo::GW2API::GetSavedBuilds()){
        if(saved.profession!=ch.profession)continue;
        const auto compared=CalculateSavedVsLiveComparison(saved,ch,ch.build_tabs[buildIndex],equipTab,false);
        auto health=AlterEgo::SummarizeHealth(compared);
        const auto& e=health.evidence;
        const bool source=verifiedSource&&saved.source_identity&&saved.source_identity->Matches(*address);
        const auto type=AlterEgo::ClassifyTemplateMatch(compared);
        bool gearVerified=compared.EquipmentCovered();
        for(const auto& row:compared.Rows())
            if(AlterEgo::IsCharacterEquipmentMatchGroup(row.group)&&(!row.verified||!row.matches))gearVerified=false;
        const bool credible=e.Full()||(type==AlterEgo::TemplateMatchStatus::Exact&&e.buildMatches>=3)||
            (type==AlterEgo::TemplateMatchStatus::SkillsDiffer&&gearVerified)||
            (source&&e.buildMatches>=3&&e.buildMatches>e.buildDifferences);
        if(e.Full()&&best.matchedId.empty())best.matchedId=saved.id;
        if(!e.Meaningful()||(credibleOnly&&!credible))continue;
        if(best.candidateId.empty()||AlterEgo::PreferRecognition(e,best.health.evidence,source,best.source)){
            best.candidateId=saved.id;best.health=std::move(health);best.source=source;best.credible=credible;
        }
    }
    return best;
}
struct ActiveSavedBuildMatch {
    std::string id,name,matchedId,tooltip;
    std::vector<std::string> warnings;
    bool show=false,full=false,explicitChoice=false;
    AlterEgo::RecognitionEvidence evidence;
};
static const ActiveSavedBuildMatch& GetLoggedInSavedBuildMatch(const AlterEgo::Character& ch) {
    static ActiveSavedBuildMatch cached;
    static std::pair<std::string,std::string> key;
    static uint64_t charRevision=0,libraryRevision=0,assignmentRevision=0;
    static int buildTab=-99,equipTab=-99;
    static std::chrono::steady_clock::time_point updated{};
    const auto currentKey=std::make_pair(ch.account_name,ch.name);
    const auto cr=AlterEgo::GW2API::GetCharacterDataRevision(),lr=AlterEgo::GW2API::GetBuildLibraryRevision();
    const auto ar=AlterEgo::NativeAccounts::LoadoutPreferenceRevision();
    const int bi=GetActiveBuildIndex(ch),et=GetActiveEquipmentTab(ch);
    const auto now=std::chrono::steady_clock::now();
    if(key==currentKey&&charRevision==cr&&libraryRevision==lr&&assignmentRevision==ar&&
        buildTab==bi&&equipTab==et&&now-updated<std::chrono::milliseconds(500))return cached;
    key=currentKey;charRevision=cr;libraryRevision=lr;assignmentRevision=ar;
    buildTab=bi;equipTab=et;updated=now;cached={};
    using Mode=AlterEgo::CharacterLoadout::Mode;
    const auto choice=ExpectedLoadout(ch);
    if(choice.mode==Mode::None)return cached;
    cached.show=true;
    cached.explicitChoice=choice.mode==Mode::Explicit;
    const auto ranked=RankCharacterLoadouts(ch,bi,et,true);
    cached.matchedId=ranked.matchedId;
    const auto* expected=FindCompatibleLoadout(ch,cached.explicitChoice?choice.id:ranked.candidateId);
    if(!expected){cached.name="No matching Loadout";cached.tooltip="Automatic recognition found no credible candidate in retrieved data.";return cached;}
    cached.id=expected->id;cached.name=expected->name;
    AlterEgo::ConfigurationHealth health;
    if(cached.explicitChoice){
        if(bi>=0)health=AlterEgo::SummarizeHealth(CalculateSavedVsLiveComparison(*expected,ch,ch.build_tabs[bi],et,false));
        else health=AlterEgo::SummarizeHealth(AlterEgo::BuildComparison{});
    }else health=ranked.health;
    cached.evidence=health.evidence;
    cached.full=health.evidence.Full();
    if(cached.full)cached.matchedId=cached.id;
    cached.warnings=health.warnings;
    cached.tooltip=(cached.explicitChoice?"Expected: ":"Automatic candidate: ")+cached.name;
    if(cached.full)cached.tooltip+="\nVerified functional match";
    else for(const auto& detail:health.details)cached.tooltip+="\n"+detail;
    if(!cached.matchedId.empty()&&cached.matchedId!=cached.id)
        if(const auto* match=FindCompatibleLoadout(ch,cached.matchedId))cached.tooltip+="\nMatched: "+match->name;
    cached.tooltip+="\nBased on retrieved API data.";
    return cached;
}
void NavigateToCharacterLoadoutCompare(const AlterEgo::Character& ch, const AlterEgo::SavedBuild& saved){
    const auto selected=SelectCharacterIdentity(ch);
    if(!selected.Empty())RequestUserNavigation(NavigationIntent::Compare(saved.id,selected));
}

static void RenderCharacterLoadoutContext(const AlterEgo::Character& ch,const AlterEgo::SavedBuild* saved,bool preferenceActions){
    using namespace AlterEgo::UI;
    if(saved){
        const auto heading=MenuObjectHeading("Loadout",saved->name);
        MenuSection section("loadout",preferenceActions?heading.c_str():nullptr);
        SavedLoadoutSelectorActions(*saved,&ch,!preferenceActions);
    }
    if(preferenceActions){
        const auto heading=MenuObjectHeading("Assignment",ch.name);
        MenuSection section("assignment",saved?heading.c_str():nullptr,saved!=nullptr);
        using namespace AlterEgo::CharacterLoadout;
        if(MenuAction("Reset to Automatic",MenuIcon::Regenerate))SetExpectedLoadout(ch,{});
        if(MenuAction("None",MenuIcon::Detach))SetExpectedLoadout(ch,{Mode::None,{}});
        if(const auto address=CharacterAddressFor(ch)){
            const auto pending=AlterEgo::NativeAccounts::RecoverableLoadoutPreferences(*address);
            if(!pending.empty()){
                if(BeginActionMenu("Recover Previous Assignment",MenuIcon::Regenerate)){
                    int index=0;
                    for(const auto& record:pending){
                        const auto* target=FindCompatibleLoadout(ch,record.choice.id);
                        const bool available=record.choice.mode==Mode::None||target;
                        std::string label=record.name+" / "+(record.choice.mode==Mode::None?"None":target?target->name:"Unavailable Loadout");
                        ImGui::PushID(index++);
                        if(MenuAction(label.c_str(),MenuIcon::Open,available,"The referenced Loadout is missing or incompatible.")){
                            if(!AlterEgo::NativeAccounts::RecoverLoadoutPreference(*address,record)&&APIDefs)
                                APIDefs->GUI_SendAlert("Could not recover Loadout assignment.");
                        }
                        ImGui::PopID();
                    }
                    ImGui::EndMenu();
                }
            }
        }
    }
}
static const AlterEgo::SavedBuild* CharacterContextLoadout(const AlterEgo::Character& ch){
    const auto choice=ExpectedLoadout(ch);
    if(choice.mode==AlterEgo::CharacterLoadout::Mode::Explicit)return FindCompatibleLoadout(ch,choice.id);
    if(choice.mode==AlterEgo::CharacterLoadout::Mode::Automatic&&ch.name==g_CurrentCharName&&
        ch.account_name==AlterEgo::GW2API::GetCurrentAccountName()&&!ch.account_name.empty())
        return FindCompatibleLoadout(ch,GetLoggedInSavedBuildMatch(ch).id);
    return nullptr;
}
static void CharacterSelectorActions(const std::string& name,const std::string& account){
    using namespace AlterEgo;
    using namespace AlterEgo::UI;
    if(account.empty()){RenderCharacterIdentityMenuActions(name,account,false,"Copy Name",false);return;}
    const auto roster=GW2API::GetCharacters();
    const auto target=std::find_if(roster->begin(),roster->end(),[&](const auto& ch){return ch.name==name&&ch.account_name==account;});
    if(target==roster->end()){RenderCharacterIdentityMenuActions(name,account,false,"Copy Name",false);return;}
    RenderCharacterIdentityMenuActions(name,account,true,"Copy Name",!LibraryDraftOpen()&&!CaptureOpen());
    const bool inScope=g_SelectedAccountFilter.empty()||g_SelectedAccountFilter==account;
    const bool canNavigate=inScope;
    ImGui::Separator();
    if(MenuAction("Open in Characters",MenuIcon::Open,canNavigate,"Finish the current draft or select the character's account first.")){
        RequestUserNavigation(NavigationIntent::Character(SelectCharacterIdentity(*target)));
    }
    if(const auto* loadout=CharacterContextLoadout(*target)){
        if(MenuAction("Compare",MenuIcon::Compare,canNavigate,"Finish the current draft or select the character's account first."))NavigateToCharacterLoadoutCompare(*target,*loadout);
    }else if(MenuAction("Compare",MenuIcon::Compare,canNavigate&&!target->build_tabs.empty(),"Requires retrieved build data and no open draft.")){
        RequestUserNavigation(NavigationIntent::Compare({},SelectCharacterIdentity(*target)));
    }
}
static void RenderCharacterLoadoutSelector(const AlterEgo::Character& ch){
    using namespace AlterEgo::CharacterLoadout;
    if(!ValidKey({ch.account_name,ch.name}))return;
    if(!CharacterAddressFor(ch)){
        ImGui::TextDisabled("Loadout: Unavailable");
        if(ImGui::IsItemHovered())AlterEgo::UI::DetailTooltip("Expected Loadout","Character identity is not verified yet.");
        return;
    }
    const auto choice=ExpectedLoadout(ch);
    const auto* assigned=FindCompatibleLoadout(ch,choice.id);
    const std::string preview=assigned?assigned->name:choice.mode==Mode::None?"None":"Automatic";
    ImGui::PushID("character_expected_loadout");
    ImGui::PushID(ch.account_name.c_str());ImGui::PushID(ch.name.c_str());
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Loadout");ImGui::SameLine();
    const float preferred=std::max(ImGui::GetFontSize()*22.f,
        ImGui::CalcTextSize(preview.c_str()).x+ImGui::GetFrameHeight()+2.f*ImGui::GetStyle().FramePadding.x);
    ImGui::SetNextItemWidth(std::max(1.f,std::min(preferred,ImGui::GetContentRegionAvail().x)));
    const bool open=AlterEgo::UI::BeginCombo("##expected",preview.c_str());
    if(open){
        if(AlterEgo::UI::SelectableOption("Automatic",choice.mode==Mode::Automatic))SetExpectedLoadout(ch,{});
        if(AlterEgo::UI::SelectableOption("None",choice.mode==Mode::None))SetExpectedLoadout(ch,{Mode::None,{}});
        ImGui::Separator();
        for(const auto& saved:AlterEgo::GW2API::GetSavedBuilds()){
            if(saved.profession!=ch.profession)continue;
            const auto label=saved.name+" ("+GameModeLabel(saved.game_mode)+")##"+saved.id;
            ImGui::PushID(saved.id.c_str());
            if(AlterEgo::UI::EntityOption(label.c_str(),assigned&&assigned->id==saved.id,[&]{SavedLoadoutSelectorActions(saved,&ch);}))
                SetExpectedLoadout(ch,{Mode::Explicit,saved.id});
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }else{
    if(ImGui::IsItemHovered())AlterEgo::UI::DetailTooltip("Expected Loadout","Independent of in-game tabs. Automatic recognizes a saved Loadout; None disables warnings. Right-click for actions.");
    const auto* contextLoadout=CharacterContextLoadout(ch);
    ImGui::PushID(static_cast<int>(choice.mode));ImGui::PushID(contextLoadout?contextLoadout->id.c_str():"");
    AlterEgo::UI::EntityContext("##expected_context",[&]{RenderCharacterLoadoutContext(ch,contextLoadout,true);});
    ImGui::PopID();ImGui::PopID();
    }
    ImGui::PopID();ImGui::PopID();ImGui::PopID();
}

static void RenderCompareTab(uint64_t visit) {
    AlterEgo::CompareView::Render({
        g_CompareView,g_CurrentCharName,g_LiveSpecialization,
        [](const AlterEgo::CompareView::Roster& roster)->const std::vector<int>&{
            EnsureCharDisplayOrder(roster);return g_CharDisplayOrder;
        },
        ResolveSelection,MatchesSelection,SelectCharacterIdentity,MarkNavigation,
        SelectProfessionCharacterEntry,
        [](ImDrawList* draw,ImVec2 min,ImVec2 max,const std::string& profession,const std::string& name,const char* prefix,bool preview){
            DrawProfessionCharacterEntry(draw,min,max,profession,name,prefix,preview);
        },
        CharacterSelectorActions,
        [](const char* id,const std::string& label,const std::string& profession,uint32_t icon){
            return BeginProfessionIdentityCombo(id,label,profession,icon);
        },
        SelectProfessionIdentityEntry,
        [](const AlterEgo::SavedBuild& saved){return IdentityEliteIcon(SavedBuildIdentityElite(saved));},
        GameModeLabel,
        [](const AlterEgo::SavedBuild& saved,const AlterEgo::Character* ch){SavedLoadoutSelectorActions(saved,ch);},
        GetActiveBuildIndex,GetActiveEquipmentTab,GetRetrievedEquipmentTabCount,HasLiveSpecCacheMismatch,GetSpecNameForWarning,
        [](const AlterEgo::Character& ch,int build,int equip){return RankCharacterLoadouts(ch,build,equip,false).candidateId;},
        [](const AlterEgo::SavedBuild& saved,const AlterEgo::Character& character,const AlterEgo::BuildTemplate& live,int equipmentTab){
            DemandBuildReferenceMetadata(saved);
            DemandBuildReferenceMetadata(live);
            DemandSavedGearMetadata(saved);
            DemandVisibleEquipmentMetadata(character,equipmentTab,false);
        },
        CalculateSavedVsLiveComparison,
        [](const AlterEgo::SavedBuild& saved){
            if(saved.profession=="Ranger"||saved.profession=="Revenant"){
                const bool legend=saved.profession=="Revenant";
                const auto expected=saved.CompanionSlots(legend);
                if(legend)RenderRevenantContextWarnings(RevenantTypedContext(saved,expected),"Saved");
                for(int env=0;env<2;++env)
                    if(CompanionPairConflict(legend,expected,env))
                        ImGui::TextColored(AlterEgo::UI::WarningText,"%s duplicate companion choices (saved)",env?"Aquatic":"Terrestrial");
            }
        },
        FindEquipment,OpenInventoryItem,RenderComponentOpenAction,
        [](const std::string& kind,const std::string& id){RequestLibraryRecord(2,id,kind);},
        [](bool legend,uint32_t companion,const std::string& label){
            const auto choice=ResolveProfessionChoice(legend,companion);
            const auto hit=AlterEgo::UI::CatalogRow(0,false,choice.key,choice.icon,label,"",{},false,-1,
            [&]{RenderCompanionTooltip(choice);},24.f,true);
            (void)hit;
            AlterEgo::UI::EntityContext("##companion_compare",[&]{ProfessionChoiceActions(legend,choice);});
        },
        RenderSkillIcon,
        [](const std::string& name,AlterEgo::ChatLinkType type,uint32_t id){
            const MenuEntity entity{"#"+std::to_string(id),name,AlterEgo::ChatLink::EncodeEntity(type,id)};
            RenderMenuEntitySubmenu(entity,[&]{ReferenceEntityActions(name,type,id);});
        },
        EncodeBuildTabChatLink
    },visit);
}

#include "LibraryBackupUI.h"
static void LibraryBackupRestoreCurrentState(bool librarySelected, bool otherSelected) {
    // Updating the in-memory state is essential: otherwise normal addon unload
    // can overwrite restored settings, pinned achievements, or login dates.
    if (librarySelected) {
        AlterEgo::GW2API::LoadBuildLibrary();
        if(AlterEgo::RecordSelection::ById(AlterEgo::GW2API::GetSavedBuilds(),Browse().selectedId)<0)Browse().selectedId.clear();
        AlterEgo::LibraryRuntime::Draft().draftId.clear();
        Browse().detailsFetched = false;
    }
    if (librarySelected) {
        g_FashionView.Reload(AlterEgo::GW2API::GetDataDirectory());
        if(AlterEgo::RecordSelection::ById(g_FashionView.Looks(),g_FashionView.view.selectedId)<0)g_FashionView.view.selectedId.clear();
        g_FashionView.view.dialog = false;
    }
    if (otherSelected) {
        LoadSettings();
        LoadAchTrackerState();
        LoadLegacyLoginHistory();
        MigrateLegacyLoginHistory();
        ImportPortableLoginHistory();
        SyncLoginHistory();
        LoadCharSortConfig();
        RebuildCharDisplayOrder();
        LoadSession();
        ReloadClearUiSettings();
        s_portraitPathCache.clear();
        s_portraitMissing.clear();
        // Installed Windows fonts are fully reloaded when the addon restarts.
    }
}

#include "CacheMaintenance.h"
#include "ArtworkIndex.h"
static AlterEgo::Storage::MaintenanceResult g_StorageMaintenanceResult;
static bool g_StorageMaintenancePending=false;
static std::string g_StorageMaintenanceMessage;

// --- GW2-Themed UI Style ---

static ImGuiStyle g_GW2Style;
static std::vector<ImGuiStyle> g_StyleStack;

static void PushGW2Theme() {
    g_StyleStack.push_back(ImGui::GetStyle());
    ImGui::GetStyle() = g_GW2Style;
}

static void PopGW2Theme() {
    if (!g_StyleStack.empty()) {
        ImGui::GetStyle() = g_StyleStack.back();
        g_StyleStack.pop_back();
    }
}

static void BuildGW2Theme() {
    // Start from the current (Nexus default) style so we inherit base values
    g_GW2Style = ImGui::GetStyle();
    ImGuiStyle& s = g_GW2Style;

    // Rounding
    s.WindowRounding    = 6.0f;
    s.ChildRounding     = 4.0f;
    s.FrameRounding     = 4.0f;
    s.PopupRounding     = 5.0f;
    s.ScrollbarRounding = 6.0f;
    s.GrabRounding      = 3.0f;
    s.TabRounding       = 4.0f;

    // Spacing & padding
    s.WindowPadding     = ImVec2(10, 10);
    // Tabs, buttons and combos share a font-responsive baseline.
    // Toolbars use RenderActionButton instead of SmallButton (which drops Y padding).
    s.FramePadding      = ImVec2(8, 7);
    s.ItemSpacing       = ImVec2(8, 6);
    s.ItemInnerSpacing  = ImVec2(6, 4);
    s.ScrollbarSize     = 12.0f;
    s.GrabMinSize       = 8.0f;
    s.WindowBorderSize  = 1.0f;
    s.ChildBorderSize   = 1.0f;
    s.PopupBorderSize   = 1.5f;
    s.FrameBorderSize   = 0.0f;
    s.TabBorderSize     = 0.0f;

    // Colors — dark slate base with warm gold accents
    ImVec4* c = s.Colors;

    // Backgrounds
    c[ImGuiCol_WindowBg]             = ImVec4(0.08f, 0.08f, 0.10f, 0.96f);
    c[ImGuiCol_ChildBg]              = ImVec4(0.07f, 0.07f, 0.09f, 0.80f);
    c[ImGuiCol_PopupBg]              = ImVec4(0.085f, 0.075f, 0.06f, 0.97f);

    // Borders
    c[ImGuiCol_Border]               = ImVec4(0.28f, 0.25f, 0.18f, 0.50f);
    c[ImGuiCol_BorderShadow]         = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);

    // Frames (input boxes, combos)
    c[ImGuiCol_FrameBg]              = ImVec4(0.14f, 0.13f, 0.11f, 0.80f);
    c[ImGuiCol_FrameBgHovered]       = ImVec4(0.22f, 0.20f, 0.14f, 0.80f);
    c[ImGuiCol_FrameBgActive]        = ImVec4(0.28f, 0.25f, 0.16f, 0.90f);

    // Title bar
    c[ImGuiCol_TitleBg]              = ImVec4(0.10f, 0.09f, 0.07f, 1.00f);
    c[ImGuiCol_TitleBgActive]        = ImVec4(0.16f, 0.14f, 0.08f, 1.00f);
    c[ImGuiCol_TitleBgCollapsed]     = ImVec4(0.08f, 0.07f, 0.05f, 0.75f);

    // Menu bar
    c[ImGuiCol_MenuBarBg]            = ImVec4(0.12f, 0.11f, 0.09f, 1.00f);

    // Scrollbar
    c[ImGuiCol_ScrollbarBg]          = ImVec4(0.06f, 0.06f, 0.07f, 0.60f);
    c[ImGuiCol_ScrollbarGrab]        = ImVec4(0.30f, 0.27f, 0.18f, 0.80f);
    c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.40f, 0.36f, 0.22f, 0.90f);
    c[ImGuiCol_ScrollbarGrabActive]  = ImVec4(0.50f, 0.44f, 0.26f, 1.00f);

    // Checkmark, slider
    c[ImGuiCol_CheckMark]            = ImVec4(0.90f, 0.75f, 0.25f, 1.00f);
    c[ImGuiCol_SliderGrab]           = ImVec4(0.70f, 0.58f, 0.20f, 1.00f);
    c[ImGuiCol_SliderGrabActive]     = ImVec4(0.85f, 0.70f, 0.25f, 1.00f);

    // Buttons — warm gold
    c[ImGuiCol_Button]               = ImVec4(0.22f, 0.20f, 0.12f, 0.80f);
    c[ImGuiCol_ButtonHovered]        = ImVec4(0.35f, 0.30f, 0.14f, 0.90f);
    c[ImGuiCol_ButtonActive]         = ImVec4(0.45f, 0.38f, 0.16f, 1.00f);

    // Headers (selectables, collapsing headers)
    c[ImGuiCol_Header]               = ImVec4(0.18f, 0.16f, 0.10f, 0.70f);
    c[ImGuiCol_HeaderHovered]        = ImVec4(0.28f, 0.24f, 0.12f, 0.80f);
    c[ImGuiCol_HeaderActive]         = ImVec4(0.35f, 0.30f, 0.14f, 0.90f);

    // Separator
    c[ImGuiCol_Separator]            = ImVec4(0.28f, 0.25f, 0.18f, 0.40f);
    c[ImGuiCol_SeparatorHovered]     = ImVec4(0.50f, 0.42f, 0.20f, 0.70f);
    c[ImGuiCol_SeparatorActive]      = ImVec4(0.65f, 0.55f, 0.25f, 1.00f);

    // Resize grip
    c[ImGuiCol_ResizeGrip]           = ImVec4(0.30f, 0.27f, 0.18f, 0.30f);
    c[ImGuiCol_ResizeGripHovered]    = ImVec4(0.50f, 0.44f, 0.26f, 0.60f);
    c[ImGuiCol_ResizeGripActive]     = ImVec4(0.65f, 0.55f, 0.25f, 0.90f);

    // Tabs — gold accent for active
    c[ImGuiCol_Tab]                  = ImVec4(0.14f, 0.13f, 0.10f, 0.86f);
    c[ImGuiCol_TabHovered]           = ImVec4(0.35f, 0.30f, 0.14f, 0.90f);
    c[ImGuiCol_TabActive]            = ImVec4(0.28f, 0.24f, 0.10f, 1.00f);
    c[ImGuiCol_TabUnfocused]         = ImVec4(0.10f, 0.09f, 0.07f, 0.97f);
    c[ImGuiCol_TabUnfocusedActive]   = ImVec4(0.18f, 0.16f, 0.10f, 1.00f);

    // Text
    c[ImGuiCol_Text]                 = ImVec4(0.90f, 0.87f, 0.78f, 1.00f);
    c[ImGuiCol_TextDisabled]         = ImVec4(0.50f, 0.47f, 0.40f, 1.00f);

    // Modal dim background
    c[ImGuiCol_ModalWindowDimBg]     = ImVec4(0.00f, 0.00f, 0.00f, 0.60f);

    // Nav highlight
    c[ImGuiCol_NavHighlight]         = ImVec4(0.70f, 0.58f, 0.20f, 1.00f);

    // Table
    c[ImGuiCol_TableHeaderBg]        = ImVec4(0.14f, 0.13f, 0.10f, 1.00f);
    c[ImGuiCol_TableBorderStrong]    = ImVec4(0.28f, 0.25f, 0.18f, 0.60f);
    c[ImGuiCol_TableBorderLight]     = ImVec4(0.22f, 0.20f, 0.15f, 0.40f);
    c[ImGuiCol_TableRowBg]           = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    c[ImGuiCol_TableRowBgAlt]        = ImVec4(0.10f, 0.10f, 0.08f, 0.30f);

    // Plot (progress bars)
    c[ImGuiCol_PlotHistogram]        = ImVec4(0.65f, 0.55f, 0.15f, 1.00f);
    c[ImGuiCol_PlotHistogramHovered] = ImVec4(0.80f, 0.68f, 0.20f, 1.00f);
}

// --- Addon Lifecycle ---

// All storage, seed and projection work stays on the joined startup worker.
// Nothing here may touch ImGui or register a Nexus UI callback.
static void DrainRepositoryTimings(bool wait=true){
    if(!AlterEgo::Database::Timing::available.load(std::memory_order_acquire))return;
    const auto batch=AlterEgo::Database::Timing::Drain(wait);
    if(!APIDefs)return;
    for(size_t i=0;i<batch.count;++i){
        const auto& e=batch.events[i];
        const auto message=std::string("Repository timing: ")+e.owner+" / "+e.phase+" ("+
            std::to_string(e.microseconds/1000.0)+" ms; "+(e.success?"completed":"failed")+")";
        APIDefs->Log(LOGL_INFO,"AlterEgo",message.c_str());
    }
    if(batch.dropped)APIDefs->Log(LOGL_WARNING,"AlterEgo","Repository timing buffer overflow; some samples omitted.");
}
template<class Work>
static void StartupTimed(const char* label,Work work){
    AlterEgo::Background::Checkpoint();
    const auto began=std::chrono::steady_clock::now();
    work();
    const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now()-began).count();
    const auto message=std::string("Startup: ")+label+" ("+std::to_string(elapsed)+" ms)";
    if(APIDefs)APIDefs->Log(LOGL_INFO,"AlterEgo",message.c_str());
    DrainRepositoryTimings();
    AlterEgo::Background::Checkpoint();
}
template<class Work>
static void StartupStep(AlterEgo::Startup::Step step,Work work){
    AlterEgo::Background::Checkpoint();
    g_Startup.Enter(step);
    StartupTimed(AlterEgo::Startup::Label(step),std::move(work));
}
static void PrepareStartup(){
    using AlterEgo::Startup::Domain;using AlterEgo::Startup::Readiness;
    g_Startup.Begin(Domain::Shell);
    g_Startup.Begin(Domain::Library);
    g_Startup.Begin(Domain::Personal);
    g_Startup.Begin(Domain::Core);
    g_Startup.Begin(Domain::ArenaNet);
    g_Startup.Begin(Domain::Wiki);
    g_Startup.Begin(Domain::WikiFallback);
    bool charactersRestored=false,libraryRestored=false,marketRestored=false;
    const auto maintenanceRoot=AlterEgo::GW2API::GetDataDirectory();
    std::optional<nlohmann::json> startupSettings,startupSession;
    bool settingsRead=false,sessionRead=false;
    AlterEgo::Startup::ShortcutPreferences startupShortcuts;
    // No host/UI fields are written here. The same qualified document is
    // applied to the remaining preferences at their original safe boundary.
    const auto readStartupSettings=[&]{
        try{
            if(!g_SettingsOwnerRegistered)throw std::runtime_error("Settings owner unavailable");
            startupSettings=AlterEgo::Settings::Load(maintenanceRoot,"settings.json");
            startupShortcuts=ReadShortcutPreferences(startupSettings?&*startupSettings:nullptr);
            settingsRead=true;
        }catch(...){settingsRead=false;if(APIDefs)APIDefs->Log(LOGL_WARNING,"AlterEgo","Startup shortcut preferences unavailable; deferring shortcut registration.");return;}
        g_Startup.PublishShortcuts(startupShortcuts);
    };
    StartupStep(AlterEgo::Startup::Step::Storage,[&]{
        g_StorageMaintenanceResult=AlterEgo::Storage::RunStartupMaintenance(maintenanceRoot);
        g_StorageMaintenancePending=AlterEgo::Storage::MaintenancePending(maintenanceRoot);
        g_StorageMaintenanceMessage.clear();
    });
    StartupStep(AlterEgo::Startup::Step::DurableOwners,[&]{
        StartupTimed("Settings worker registration request",[&]{
            g_SettingsOwnerRegistered=AlterEgo::Settings::Owner().Start(AlterEgo::Storage::Paths(maintenanceRoot).Settings());
            if(!g_SettingsOwnerRegistered)APIDefs->Log(LOGL_WARNING,"AlterEgo","Settings owner unavailable; existing database retained.");
        });
        StartupTimed("Account registry worker registration request",[&]{if(!AlterEgo::CharacterIdentity::RegistryOwner().Start(AlterEgo::Storage::Paths(maintenanceRoot).Accounts()))
            APIDefs->Log(LOGL_WARNING,"AlterEgo","Account registry owner unavailable; existing database retained.");});
    });
    StartupStep(AlterEgo::Startup::Step::ShortcutPreferences,readStartupSettings);
    // Read the session once. The core applies the same document later, while
    // the shell owns only a separate early browsing/navigation projection.
    try{
        startupSession=AlterEgo::Settings::Load(maintenanceRoot,"session.json");sessionRead=true;
        if(startupSession){
            g_StartupSavedPage=std::clamp(startupSession->value("main_tab",0),0,8);
            g_StartupSelectedAccount=startupSession->value("selected_account",std::string{});
            if(startupSession->contains("selected_character_ref"))
                if(const auto selection=AlterEgo::CharacterIdentity::DecodeSelection(startupSession->at("selected_character_ref")))g_StartupSavedCharacter=*selection;
            ApplyLibrarySession(*startupSession,g_StartupLibraryBrowse);
        }
        if(startupSettings&&startupSettings->contains("lib_list_width")&&startupSettings->at("lib_list_width").is_number())
            g_StartupLibraryBrowse.loadoutWidth=startupSettings->at("lib_list_width").get<float>();
    }catch(...){sessionRead=false;}
    g_StartupLibraryPreferencesQualified=settingsRead&&sessionRead;
    g_StartupInitialLibrarySelection=g_StartupLibraryBrowse.selectedId;
    AlterEgo::Background::Checkpoint();
    g_Startup.Publish(Domain::Shell,g_StartupLibraryPreferencesQualified?Readiness::Ready:Readiness::Partial);
    const auto logMilestone=[](const char* label){
        const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-g_StartupOrigin).count();
        if(APIDefs){const auto message=std::string("Startup milestone: ")+label+" ("+std::to_string(elapsed)+" ms since addon load)";APIDefs->Log(LOGL_INFO,"AlterEgo",message.c_str());}
    };
    logMilestone(g_StartupLibraryPreferencesQualified?"shell ready":"shell partially ready");
    // Library migration/restoration is independent of ArenaNet definitions.
    // The immutable copy deliberately survives later startup name repair.
    StartupStep(AlterEgo::Startup::Step::CharacterLibrary,[&]{
        StartupTimed("Library restoration",[&]{libraryRestored=AlterEgo::GW2API::LoadBuildLibrary(&g_StartupLibraryAlert);});
        if(libraryRestored){
            try{g_StartupLoadouts=std::make_shared<const std::vector<AlterEgo::SavedBuild>>(
                AlterEgo::LibraryView::CaptureStartupLoadouts(AlterEgo::GW2API::GetSavedBuilds()));}
            catch(...){g_StartupLoadouts.reset();}
        }
    });
    g_Startup.Publish(Domain::Library,g_StartupLoadouts?Readiness::Ready:Readiness::Unavailable);
    logMilestone(g_StartupLoadouts?"saved Library ready":"saved Library unavailable");
    StartupStep(AlterEgo::Startup::Step::Artwork,[&]{
        // Migrate local artwork observations before seed adoption can replace public data.
        if(!AlterEgo::ArtworkIndex::Start(std::filesystem::u8path(maintenanceRoot)))
            APIDefs->Log(LOGL_WARNING,"AlterEgo","Artwork index owner unavailable; cached files retained.");
        else try{
            if(!AlterEgo::ArtworkIndex::ImportLegacyWiki(std::filesystem::u8path(maintenanceRoot),static_cast<int64_t>(std::time(nullptr))))
                APIDefs->Log(LOGL_WARNING,"AlterEgo","Legacy Wiki artwork migration incomplete; source retained.");
        }catch(...){APIDefs->Log(LOGL_WARNING,"AlterEgo","Legacy Wiki artwork migration incomplete; source retained.");}
    });
    // Private restoration precedes any public runtime open. The reservation
    // makes an accidental reference read during identity recovery fail closed.
    const bool arenaReserved=AlterEgo::Cache::PublicCacheOwner().Reserve();
    bool arenaQualified=false;
    if(!arenaReserved&&APIDefs)APIDefs->Log(LOGL_WARNING,"AlterEgo","ArenaNet owner reservation unavailable; unrelated startup continues.");
    StartupStep(AlterEgo::Startup::Step::PrivateOwner,[&]{
        StartupTimed("Private account worker registration request",[&]{if(!AlterEgo::Cache::AccountCacheOwner().Start(AlterEgo::Storage::Paths(maintenanceRoot).AccountCache()))
            APIDefs->Log(LOGL_WARNING,"AlterEgo","Private account cache owner unavailable; existing database retained.");});
    });
    StartupStep(AlterEgo::Startup::Step::CharacterLibrary,[&]{
        StartupTimed("Character restoration",[&]{charactersRestored=AlterEgo::GW2API::LoadCharacterData();});
    });
    StartupStep(AlterEgo::Startup::Step::AccountState,[&]{
        LoadCharacterActivity();
        StartupTimed("Private identity and observations",[&]{g_StartupPersonal=AlterEgo::NativeAccounts::PrepareStartupPersonal(maintenanceRoot);});
    });
    g_Startup.Publish(Domain::Personal,g_StartupPersonal?Readiness::Partial:Readiness::Unavailable);
    logMilestone(g_StartupPersonal?"retained personal observations ready":"retained personal observations unavailable");
    if(arenaReserved)try{StartupStep(AlterEgo::Startup::Step::ArenaNet,[&]{
        // Startup-only seed acquisition and merge precede all public consumers.
        StartupTimed("ArenaNet seed check/install",[&]{AlterEgo::PublicSeedRuntime::Initialize(maintenanceRoot,g_StorageMaintenanceResult.publicReset,g_SettingsOwnerRegistered);});
        AlterEgo::Background::Checkpoint();
        const auto seed=AlterEgo::PublicSeedRuntime::Status().message;
        if(!seed.empty())APIDefs->Log(LOGL_INFO,"AlterEgo",seed.c_str());
        const auto path=AlterEgo::Storage::Paths(maintenanceRoot).PublicCache();
        StartupTimed("ArenaNet worker registration request",[&]{
            if(!AlterEgo::Cache::PublicCacheOwner().Start(path))throw std::runtime_error("Public cache owner unavailable");
        });
        StartupTimed("ArenaNet owner qualification",[&]{
            AlterEgo::Cache::WithPublicCache(path,AlterEgo::Database::Connection::OpenMode::Create,[](auto& db){db.RequireIdle();});
        });
        arenaQualified=true;
    });}catch(const AlterEgo::Background::Cancelled&){throw;}
    catch(...){if(APIDefs)APIDefs->Log(LOGL_WARNING,"AlterEgo","ArenaNet owner unavailable; existing database retained.");}
    g_Startup.Publish(Domain::ArenaNet,arenaQualified?Readiness::Ready:Readiness::Unavailable);
    // Preserve the startup preference before the host takes ownership. A
    // later settings change affects the next startup, never an in-flight install.
    // The Wiki bootstrap uses the final qualified preference snapshot below.
    const bool wikiReserved=AlterEgo::Cache::WikiCacheOwner().Reserve();
    if(!wikiReserved&&APIDefs)APIDefs->Log(LOGL_WARNING,"AlterEgo","Wiki owner reservation unavailable; unrelated startup continues.");
    StartupStep(AlterEgo::Startup::Step::ArtworkCaches,[&]{
        AlterEgo::IconManager::Initialize(APIDefs);
    });
    StartupStep(AlterEgo::Startup::Step::CharacterLibrary,[&]{
        // Fashion keeps the normal fully restored Library boundary.
        StartupTimed("Fashion account restoration",[&]{g_FashionView.Reload(AlterEgo::GW2API::GetDataDirectory());});
    });
    StartupStep(AlterEgo::Startup::Step::PublicReferences,[&]{
        StartupTimed("Item aliases",[&]{AlterEgo::GW2API::LoadItemNameCache();});
        StartupTimed("Native reference projections",[&]{AlterEgo::GW2API::LoadReferenceCaches();});
        StartupTimed("Public catalog projection",[&]{AlterEgo::PublicCatalog::Load(AlterEgo::GW2API::GetDataDirectory());});
    });
    // Library name repair uses ArenaNet projections, not Wiki references.
    StartupStep(AlterEgo::Startup::Step::PublicReferences,[&]{
        if(!AlterEgo::PublicCatalog::Get()->upgrades)SeedItemNameCache();
        AlterEgo::GW2API::RepairPendingLibraryNames();
    });
    StartupStep(AlterEgo::Startup::Step::AccountState,[&]{
        // Complete the staged private projection using the now-installed
        // ArenaNet metadata, without rereading private rows on the healthy path.
        StartupTimed("Private/public join",[&]{AlterEgo::NativeAccounts::FinishStartupPersonal(maintenanceRoot);});
        LoadLegacyLoginHistory();
        MigrateLegacyLoginHistory();
        ImportPortableLoginHistory();
        SyncLoginHistory();
        LoadCharSortConfig();
        RebuildCharDisplayOrder();
    });
    StartupStep(AlterEgo::Startup::Step::Preferences,[&]{
        // Retry an unavailable settings read without guessing shortcut visibility.
        if(!settingsRead)readStartupSettings();
        if(settingsRead){
            g_SettingsRestore=AlterEgo::Settings::RestoreLoaded(startupSettings,ApplySettings);
            ApplyShortcutPreferences(startupShortcuts);
            startupSettings.reset();
        }else{
            // Unknown visibility is not permission to expose a shortcut.
            // SaveSettings remains fenced until a qualified restore succeeds.
            ApplyShortcutPreferences({false,false});
        }
        ImportPortableRegistryPreferences();
        FinishRetrievalRestore();
        if(sessionRead)g_SessionRestore=AlterEgo::Settings::RestoreLoaded(startupSession,ApplySession);
        else LoadSession();
        startupSession.reset();
        ReloadClearUiSettings();
    });
    const bool wikiAuto=AlterEgo::PublicSeedRuntime::Preference().automatic;
    // Restore all mutable account/session/host-owned state before publishing
    // core admission. Optional preparation below must not read UI selection
    // or write those fields after ownership passes to the host.
    g_Startup.Begin(Domain::Achievements);
    StartupStep(AlterEgo::Startup::Step::Achievements,[&]{
        const std::string startupAchAccount=GetAchievementCacheAccount();
        if(!startupAchAccount.empty())g_Achievements.progress.Load(startupAchAccount);
        SyncCompletionAccountCaches();
        LoadAchTrackerState();
    });
    g_Startup.Begin(Domain::Skinventory);
    StartupStep(AlterEgo::Startup::Step::Skinventory,[&]{
        const auto dataDir=AlterEgo::GW2API::GetDataDirectory();
        AlterEgo::Storage::RemoveEmptyMaintenanceDirectory(std::filesystem::u8path(dataDir),"Skinventory");
        Skinventory::SkinCache::SetDataDirectory(dataDir);
        Skinventory::Commerce::SetDataDirectory(dataDir);
        Skinventory::OwnedSkins::SetDataDirectory(dataDir);
        Skinventory::OwnedSkins::Initialize(APIDefs);
        // Item prices are also Inventory/Library dependencies. Wiki artwork
        // has a separate publication boundary after its seed installation.
        StartupTimed("Commerce market owner and prices",[&]{marketRestored=Skinventory::Commerce::LoadPriceCache();});
    });
    AlterEgo::Background::Checkpoint();
    g_Startup.Publish(Domain::Core,arenaQualified&&charactersRestored&&libraryRestored&&marketRestored&&
        AlterEgo::NativeAccounts::Ready()&&AlterEgo::Settings::Qualified(g_SettingsRestore)&&
        AlterEgo::Settings::Qualified(g_SessionRestore)&&AlterEgo::Settings::Qualified(g_TrackerRestore)?Readiness::Ready:Readiness::Partial);
    // Existing joined startup lane continues optional work. Preserve the
    // existing automatic public batch admission at global activation.
    // Unexpected optional failures must not suppress the other domain.
    bool optionalFailure=!arenaQualified;
    const auto optional=[&](Domain domain,AlterEgo::Startup::Step step,auto work){
        try{
            Readiness result=Readiness::Partial;
            StartupStep(step,[&]{result=work();});
            g_Startup.Publish(domain,result);
            if(result==Readiness::Unavailable)optionalFailure=true;
            const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-g_StartupOrigin).count();
            const auto message=std::string("Startup milestone: ")+AlterEgo::Startup::Label(step)+
                (result==Readiness::Ready?" ready (":result==Readiness::Partial?" partial (":" unavailable (")+std::to_string(elapsed)+" ms since addon load)";
            if(APIDefs)APIDefs->Log(LOGL_INFO,"AlterEgo",message.c_str());
        }catch(const AlterEgo::Background::Cancelled&){throw;}
        catch(...){
            optionalFailure=true;g_Startup.Publish(domain,Readiness::Unavailable);
            if(APIDefs)APIDefs->Log(LOGL_WARNING,"AlterEgo","Optional startup domain failed; core remains available.");
        }
    };
    const auto prepareAchievements=[&]{optional(Domain::Achievements,AlterEgo::Startup::Step::Achievements,[&]{
        g_Achievements.Restore();
        return g_Achievements.GroupsFetched()&&g_Achievements.NameIndexReady().load()?Readiness::Ready:Readiness::Partial;
    });};
    const auto prepareWiki=[&]{optional(Domain::Wiki,AlterEgo::Startup::Step::Wiki,[&]{
        bool ownerQualified=false;
        if(wikiReserved)try{
        bool ownerStarted=false;
        StartupTimed("Wiki seed check/install",[&]{AlterEgo::PublicSeedRuntime::InitializeWiki(maintenanceRoot,&AlterEgo::WikiEvents::Embedded(),wikiAuto);});
        AlterEgo::Background::Checkpoint();
        const auto wikiSeed=AlterEgo::PublicSeedRuntime::Status().message;
        if(!wikiSeed.empty())APIDefs->Log(LOGL_INFO,"AlterEgo",wikiSeed.c_str());
        StartupTimed("Wiki worker registration request",[&]{
            ownerStarted=AlterEgo::Cache::WikiCacheOwner().Start(AlterEgo::Storage::Paths(maintenanceRoot).WikiCache());
            if(!ownerStarted)APIDefs->Log(LOGL_WARNING,"AlterEgo","Wiki cache owner unavailable; existing database retained.");
        });
        if(ownerStarted){
            StartupTimed("Wiki owner qualification",[&]{AlterEgo::Cache::Wiki::WithDb(maintenanceRoot,[](auto& db){db.RequireIdle();});});
            ownerQualified=true;
        }
        }catch(const AlterEgo::Background::Cancelled&){throw;}
        catch(...){if(APIDefs)APIDefs->Log(LOGL_WARNING,"AlterEgo","Wiki owner qualification failed; existing fallback retained.");}
        g_Startup.Enter(AlterEgo::Startup::Step::WikiReferences);
        bool persistent=false;
        StartupTimed("Wiki consumer projection",[&]{persistent=AlterEgo::WikiReferenceStartup::RestoreAndPublish(g_Startup,maintenanceRoot,ownerQualified);});
        if(APIDefs)APIDefs->Log(LOGL_INFO,"AlterEgo",persistent?"Startup milestone: Wiki references published":"Startup milestone: embedded Wiki fallback published; durable retrieval unavailable");
        if(!persistent)return Readiness::Unavailable;
        // Artwork has its own publication fence. Its failure cannot retire
        // qualified references or local skin and Commerce projections.
        try{
            StartupTimed("Wiki artwork setup",[&]{Skinventory::WikiImage::Initialize(APIDefs,AlterEgo::Storage::Paths(maintenanceRoot).WikiImages().u8string());});
        }catch(const AlterEgo::Background::Cancelled&){throw;}
        catch(...){optionalFailure=true;}
        if(!Skinventory::WikiImage::Ready())optionalFailure=true;
        AlterEgo::Background::Checkpoint();
        return Readiness::Ready;
    });};
    const auto prepareSkins=[&]{optional(Domain::Skinventory,AlterEgo::Startup::Step::Skinventory,[&]{
        bool catalog=false,mapping=false;
        StartupTimed("Skin catalog and index",[&]{catalog=Skinventory::SkinCache::LoadFromDisk();});
        StartupTimed("Commerce mapping",[&]{mapping=Skinventory::Commerce::LoadItemMap();});
        // Local catalog, Commerce and ownership do not require Wiki artwork
        // or references. Their consumers independently fence those owners.
        return catalog&&mapping&&marketRestored?Readiness::Ready:Readiness::Partial;
    });};
    // Choose only between complete stages. No new lane, wait, preemption,
    // page-triggered install or transport permission is introduced.
    while(true){
        AlterEgo::Background::Checkpoint();
        switch(g_Startup.NextOptional()){
        case Domain::Achievements:prepareAchievements();continue;
        case Domain::Wiki:prepareWiki();continue;
        case Domain::Skinventory:prepareSkins();continue;
        default:break;
        }
        break;
    }
    if(optionalFailure)throw std::runtime_error("Optional startup domain failed");
}
static void ActivateStartupShortcuts(){
    using namespace AlterEgo;
    if(g_Startup.ActivateShortcuts(Background::Workers(),[](Startup::ShortcutPreferences preferences){
        g_StartupOptionShortcuts=preferences;
        UpdateMainShortcut(preferences.main,false);
        UpdateInventoryShortcut(preferences.inventory);
    })){
        const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-g_StartupOrigin).count();
        const auto message=std::string("Startup milestone: Quick Access preferences applied (")+std::to_string(elapsed)+" ms since addon load)";
        if(APIDefs)APIDefs->Log(LOGL_INFO,"AlterEgo",message.c_str());
    }
}
static void ApplyAccountScope(const std::string& account);
static bool StartupUiReady(){
    using namespace AlterEgo;
    if(g_Startup.Shortcuts()==Startup::ShortcutPhase::Activating||
       g_Startup.CoreActivation()==Startup::CorePhase::Activating||
       g_Startup.Current()==Startup::Phase::Activating)return false;
    ActivateStartupShortcuts();
    return g_Startup.AdmitHost(Background::Workers(),[]{
        // Only the host merges early navigation after core's release boundary.
        if(g_StartupOptionEdits&&g_StartupOptionShortcuts)ApplyShortcutPreferences(*g_StartupOptionShortcuts);
        if(g_StartupLibraryVisited){
            const bool selected=g_StartupLibraryBrowse.selectedId!=g_StartupInitialLibrarySelection;
            if(selected)Browse().selectedId=g_StartupLibraryBrowse.selectedId;
            if(g_StartupLibraryPreferencesQualified){
                Browse().modes=g_StartupLibraryBrowse.modes;
                Browse().collapsedProfessions=g_StartupLibraryBrowse.collapsedProfessions;
                Browse().loadoutWidth=g_StartupLibraryBrowse.loadoutWidth;
            }
            snprintf(Browse().search,sizeof(Browse().search),"%s",g_StartupLibraryBrowse.search);
            Browse().detailsFetched=false;
            if(selected&&g_StartupPageIntent.value_or(g_StartupSavedPage)==1)Browse().collection=0;
        }
        if(g_StartupPageIntent){
            const int page=*g_StartupPageIntent;
            g_NavigationView.pageRequest=page;g_SwitchToLibrary=false;
            if(page==7&&g_StartupInventoryFocus&&g_WindowVisible)g_InventoryShortcutRequested=true;
        }
        if(g_StartupPersonal&&NativeAccounts::Ready()&&
           g_StartupPersonal->credentialEpoch==NativeAccounts::SelectionRevision().credentials){
            const auto registry=NativeAccounts::BrowsingRegistry();
            if(g_StartupAccountTouched&&registry.available&&(g_StartupSelectedAccount.empty()||
                std::any_of(registry.accounts.begin(),registry.accounts.end(),[](const auto& account){return account.id==g_StartupSelectedAccount;})))
            {
                ApplyAccountScope(g_StartupSelectedAccount);
                auto revision=NativeAccounts::SelectionRevision();
                revision.identity=GW2API::ActiveCharacterRevision();
                g_AccountNormalizer.Update(revision,g_SelectedAccountFilter,
                    []{return NativeAccounts::BrowsingRegistry();},[]{return std::string{};});
            }
            if(g_StartupCharacterIntent){
                const auto& requested=*g_StartupCharacterIntent;
                const auto current=NativeAccounts::ResolveCharacterAddress(requested.Reference());
                if(current&&CharacterIdentity::SameAddress(*current,requested)){
                    g_SelectedCharacter={current->Reference(),current->binding.evidence,current->name,false};
                    g_DetailsFetched=false;g_CharacterDetail.buildTab=-1;g_CharacterDetail.equipmentTab=0;
                }
            }
            if(!g_StartupInventoryBrowse.query.empty()){
                auto nav=NativeAccounts::CaptureInventoryNavigation();
                nav.query=g_StartupInventoryBrowse.query;
                NativeAccounts::RestoreInventoryNavigation(nav);
            }
        }
        if(!g_StartupLibraryAlert.empty())APIDefs->GUI_SendAlert(g_StartupLibraryAlert.c_str());
        const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-g_StartupOrigin).count();
        const auto message=std::string("Startup milestone: core UI available (")+std::to_string(elapsed)+" ms since addon load)";
        if(APIDefs)APIDefs->Log(LOGL_INFO,"AlterEgo",message.c_str());
        // Release early projections only after all fallible host work. A
        // failed activation remains terminal and never replays side effects.
        g_StartupPersonal.reset();g_StartupCharacterIntent.reset();g_StartupInventoryBrowse={};
        g_StartupLoadouts.reset();g_StartupLibraryBrowse={};g_StartupPageIntent.reset();
    },[]{
        // Catch a preference publication racing the previous host check.
        // Early activation is idempotent; global readiness remains separate.
        const auto began=std::chrono::steady_clock::now();
        ActivateStartupShortcuts();
        const auto shortcuts=g_Startup.Shortcuts();
        if(shortcuts==Startup::ShortcutPhase::Failed||shortcuts==Startup::ShortcutPhase::Cancelled||shortcuts==Startup::ShortcutPhase::Activating)
            throw std::runtime_error("Quick Access host activation failed");
        const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now()-began).count();
        const auto message=std::string("Startup host activation: ")+std::to_string(elapsed)+" ms";
        if(APIDefs)APIDefs->Log(LOGL_INFO,"AlterEgo",message.c_str());
    },[]{
        // Publish readiness before announcing it to synchronous event receivers.
        APIDefs->Events_Raise(EV_ALTER_EGO_READY,nullptr);
        APIDefs->Events_Raise(EV_PIE_UI_PING,nullptr);
        const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-g_StartupOrigin).count();
        const auto message=std::string("Addon initialization complete (")+std::to_string(elapsed)+" ms since addon load)";
        APIDefs->Log(LOGL_INFO,"AlterEgo",message.c_str());
    });
}
static void RenderStartupDomainStatus(AlterEgo::Startup::Domain domain,const char* label){
    using namespace AlterEgo::Startup;
    const auto state=g_Startup.State(domain);
    // A publication may have arrived after the frame's admission snapshot.
    if(Pending(state)||Usable(state)){const auto message=std::string("Initializing: ")+label;RenderSpinner(message.c_str());}
    else ImGui::TextWrapped("%s initialization unavailable. Existing committed data is retained.",label);
}
static void RenderStartupStatus(){
    using namespace AlterEgo::Startup;
    const auto phase=g_Startup.Current();
    if(phase==Phase::Failed||phase==Phase::Cancelled||g_Startup.CoreActivation()==CorePhase::Failed||g_Startup.CoreActivation()==CorePhase::Cancelled){
        ImGui::TextWrapped("Alter Ego initialization did not complete. See the Nexus log; reload the addon to retry.");
        return;
    }
    const auto step=g_Startup.CurrentStep();
    const auto label=std::string("Initializing: ")+Label(step);
    RenderSpinner(label.c_str());
    if(step==Step::ArenaNet||step==Step::Wiki){
        const auto seed=AlterEgo::PublicSeedRuntime::Status();
        if(seed.busy&&!seed.message.empty())ImGui::TextWrapped("%s",seed.message.c_str());
    }
}
void AddonLoad(AddonAPI_t* aApi) {
    const auto began=std::chrono::steady_clock::now();
    g_StartupOrigin=began;
    g_EventReminderSound=true;
    g_SettingsRestore=g_SessionRestore=g_TrackerRestore=g_CharSortRestore=AlterEgo::Settings::RestoreState::Unavailable;
    APIDefs=aApi;
    g_Startup.Reset();
    AlterEgo::WikiReferenceStartup::Reset();
    g_SettingsOwnerRegistered=false;
    AlterEgo::RetrievalPreferences::ResetAutomatic(g_AutoRefreshEnabled);
    AlterEgo::AutoRefreshPolicy::SetAccountAvailable(false);
    AlterEgo::PublicSeedRuntime::Preference()={false,false};
    g_StartupSavedPage=0;g_StartupPageIntent.reset();g_StartupShellPresented=false;
    g_StartupLibraryVisited=false;g_StartupInventoryFocus=false;g_StartupLibraryPreferencesQualified=false;
    g_StartupInitialLibrarySelection.clear();g_StartupLibraryBrowse={};g_StartupLoadouts.reset();
    g_StartupOptionShortcuts.reset();g_StartupOptionEdits=false;
    g_StartupPersonal.reset();g_StartupAccountNormalizer={};g_StartupSelectedAccount.clear();
    g_StartupAccountTouched=false;g_StartupInventorySearchPresented=false;g_StartupShellLogged=false;
    g_StartupSavedCharacter={};g_StartupCharacterIntent.reset();g_StartupInventoryBrowse={};
    g_StartupLibraryAlert.clear();
    ResetNavigationInputScope();
    ClearNavigationInputRequest();
    g_WindowVisible=false;
    g_PublicAutoBatch.Reset();
    g_StartupFeatureIntent.reset();
    AlterEgo::Background::Workers().Open();
    g_AccountNormalizer={};
    g_Achievements.ResetEventCheck();
    ImGui::SetCurrentContext((ImGuiContext*)APIDefs->ImguiContext);
    ImGui::SetAllocatorFunctions((void* (*)(size_t, void*))APIDefs->ImguiMalloc,
                                 (void(*)(void*, void*))APIDefs->ImguiFree);

    BuildGW2Theme();

    // Initialize subsystems
    AlterEgo::GW2API::Initialize(APIDefs);
    AlterEgo::FontManager::Initialize(APIDefs);
    // Load icon textures from embedded PNG data
    APIDefs->Textures_LoadFromMemory(TEX_ICON, (void*)ICON_NORMAL, ICON_NORMAL_size, nullptr);
    APIDefs->Textures_LoadFromMemory(TEX_ICON_HOVER, (void*)ICON_HOVER, ICON_HOVER_size, nullptr);
    APIDefs->Textures_LoadFromMemory(TEX_ICON_ALERT, (void*)AlterEgoAlertNormal, sizeof(AlterEgoAlertNormal), nullptr);
    APIDefs->Textures_LoadFromMemory(TEX_ICON_ALERT_HOVER, (void*)AlterEgoAlertHover, sizeof(AlterEgoAlertHover), nullptr);
    APIDefs->Textures_LoadFromMemory(TEX_INVENTORY_ICON, (void*)InventoryShortcutNormal, sizeof(InventoryShortcutNormal), nullptr);
    APIDefs->Textures_LoadFromMemory(TEX_INVENTORY_HOVER, (void*)InventoryShortcutHover, sizeof(InventoryShortcutHover), nullptr);

    // The early callbacks render only initialization status or enqueue intent.
    // Domain event handlers independently fence on the coordinator's Ready phase.
    AlterEgo::VaultReminderUI::StartSession();
    AlterEgo::Callbacks::Runtime().Open();
    // Subscribe to MumbleLink identity for current character indicator
    APIDefs->Events_Subscribe("EV_MUMBLE_IDENTITY_UPDATED", OnMumbleIdentityUpdated);

    // Subscribe to Events: Chat for build link detection
    APIDefs->Events_Subscribe(EV_CHAT_MESSAGE, OnEvChatMessage);

    // Subscribe to Events: Alerts for real-time skin unlock + achievement completion
    APIDefs->Events_Subscribe(EV_ALERT_UNLOCKED_SKIN, OnEvAlertSkinUnlocked);
    APIDefs->Events_Subscribe(EV_ALERT_ACHIEVEMENT_COMPLETED, OnEvAlertAchievementCompleted);

    // Pie UI inter-addon bridge — subscribe before announcing so we catch Pie's
    // synchronous reply to our ping.
    APIDefs->Events_Subscribe(EV_ALTER_EGO_PING, OnAlterEgoPing);
    APIDefs->Events_Subscribe(EV_ALTER_EGO_IMPORT_BUILD, OnPieImportBuild);
    APIDefs->Events_Subscribe(EV_PIE_UI_READY, OnPieUIReady);
    // Register keybind
    APIDefs->InputBinds_RegisterWithString("KB_ALTER_EGO_TOGGLE", ProcessKeybind, "CTRL+SHIFT+E");
    APIDefs->InputBinds_RegisterWithString("KB_ALTER_EGO_TRACKER", ProcessKeybind, "(null)");
    APIDefs->InputBinds_RegisterWithString("KB_ALTER_EGO_INVENTORY", ProcessKeybind, "(null)");
    // Register close-on-escape
    APIDefs->GUI_RegisterCloseOnEscape("Alter Ego", &g_WindowVisible);

    // Register render functions
    APIDefs->GUI_Register(RT_Render, AddonRender);
    APIDefs->WndProc_Register(NavigationWndProc);
    APIDefs->GUI_Register(RT_OptionsRender, AddonOptions);

    g_Startup.Start(AlterEgo::Background::Workers(),[]{
        try{StartupTimed("Total background preparation",[]{PrepareStartup();});}
        catch(const AlterEgo::Background::Cancelled&){throw;}
        catch(...){
            DrainRepositoryTimings();
            if(APIDefs)APIDefs->Log(LOGL_WARNING,"AlterEgo","Startup preparation failed; existing committed data retained.");
            throw;
        }
    });
    const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now()-began).count();
    const auto message=std::string("AddonLoad host duration: ")+std::to_string(elapsed)+" ms; preparation queued";
    APIDefs->Log(LOGL_INFO,"AlterEgo",message.c_str());
}

void AddonUnload() {
    AlterEgo::VaultReminderUI::BeginShutdown();
    const auto shutdownAt=AlterEgo::CharacterActivity::Now();
    // Stop worker admission first; an already-admitted UI callback may
    // still reach a demand entry while the callback gate is closing.
    AlterEgo::Background::Workers().RequestStop();
    AlterEgo::Callbacks::Runtime().Close();
    // Each published domain certifies its dedicated artwork queue has
    // completed setup. For an unpublished lane, join startup before touching it.
    if(g_Startup.Available(AlterEgo::Startup::Domain::Core))AlterEgo::IconManager::RequestStop();
    if(g_Startup.Available(AlterEgo::Startup::Domain::Wiki))Skinventory::WikiImage::RequestStop();
    APIDefs->GUI_DeregisterCloseOnEscape("Alter Ego");
    APIDefs->GUI_Deregister(AddonOptions);
    APIDefs->GUI_Deregister(AddonRender);
    APIDefs->WndProc_Deregister(NavigationWndProc);
    // Unsubscribe MumbleLink identity
    APIDefs->Events_Unsubscribe("EV_MUMBLE_IDENTITY_UPDATED", OnMumbleIdentityUpdated);

    // Unsubscribe chat events
    APIDefs->Events_Unsubscribe(EV_CHAT_MESSAGE, OnEvChatMessage);

    // Unsubscribe Events: Alerts
    APIDefs->Events_Unsubscribe(EV_ALERT_UNLOCKED_SKIN, OnEvAlertSkinUnlocked);
    APIDefs->Events_Unsubscribe(EV_ALERT_ACHIEVEMENT_COMPLETED, OnEvAlertAchievementCompleted);

    // Pie UI inter-addon bridge
    APIDefs->Events_Unsubscribe(EV_ALTER_EGO_PING, OnAlterEgoPing);
    APIDefs->Events_Unsubscribe(EV_ALTER_EGO_IMPORT_BUILD, OnPieImportBuild);
    APIDefs->Events_Unsubscribe(EV_PIE_UI_READY, OnPieUIReady);


    // No new callback body can enter; drain admitted work before teardown.
    // Do not hold a subsystem lock while waiting (events may reenter synchronously).
    AlterEgo::Callbacks::Runtime().Drain();
    ShutdownStatisticsPage();
    AlterEgo::VaultReminderUI::Shutdown();
    const bool startupReady=g_Startup.CoreActive();
    // An admitted UI callback may have crossed its last stop check before
    // shutdown. Remove both shortcuts unconditionally after it returns;
    // no retired callback can now re-register them. Do not use the
    // stop-gated normal transition path for final host cleanup.
    APIDefs->QuickAccess_Remove(QA_ID);
    APIDefs->QuickAccess_Remove(QA_INVENTORY_ID);
    g_MainShortcutState=MainShortcutState::Hidden;
    g_InventoryShortcutVisible=false;
    APIDefs->InputBinds_Deregister("KB_ALTER_EGO_TOGGLE");
    APIDefs->InputBinds_Deregister("KB_ALTER_EGO_TRACKER");
    APIDefs->InputBinds_Deregister("KB_ALTER_EGO_INVENTORY");
    // Preserve a final tracker toggle in settings; do not import or notify during unload.
    const auto pendingToggles=g_UiToggles.Take();
    g_InventoryShortcutRequested=false;
    (void)g_ChatBuildInbox.Take();(void)g_PieBuildInbox.Take();
    // Only a successfully activated core can have admitted ordinary UI actions. Preserve
    // its restored session and preferences even if optional preparation stops.
    if(startupReady){
        if(pendingToggles&2)g_AchView.popoutVisible=!g_AchView.popoutVisible;
        AlterEgo::NativeAccounts::CancelInventorySearchFocus();
        std::lock_guard<std::mutex> lock(AlterEgo::CharacterActivity::Mutex());
        AlterEgo::CharacterActivity::State().Finish(shutdownAt);
    }

    // All one-shot jobs must finish before their state/API is destroyed.
    AlterEgo::Background::Workers().JoinAll();
    DrainRepositoryTimings();
    // If core has not yet admitted a render, only the early preference
    // override is qualified. Persist that exact patch after the worker joins.
    if(g_StartupOptionEdits&&g_StartupOptionShortcuts){
        try{
            const auto preferences=*g_StartupOptionShortcuts;
            if(AlterEgo::Settings::SaveShortcutPreferences(AlterEgo::GW2API::GetDataDirectory(),preferences.main,preferences.inventory))
                g_StartupOptionEdits=false;
            if(startupReady)ApplyShortcutPreferences(preferences);
        }catch(...){if(APIDefs)APIDefs->Log(LOGL_WARNING,"AlterEgo","Early shortcut preference save incomplete; prior preferences retained.");}
    }
    AlterEgo::Acquisition::Reset();
    // Dedicated artwork workers also finish before shared cache/state reset.
    Skinventory::WikiImage::Shutdown();
    AlterEgo::IconManager::Shutdown();
    if(!AlterEgo::ArtworkIndex::Owner().Close()&&APIDefs)
        APIDefs->Log(LOGL_WARNING,"AlterEgo","Artwork checkpoint incomplete; committed cache/WAL retained.");

    // Persist achievement progress before shutting down the data subsystem,
    // including updates received while the Achievements tab was not visible.
    if(startupReady){
        if (g_Achievements.progress.dirty && !g_Achievements.progress.cachedAccount.empty())
            g_Achievements.progress.Save(g_Achievements.progress.cachedAccount);
        if(!SaveCharacterActivity(true)&&APIDefs)
            APIDefs->Log(LOGL_WARNING,"AlterEgo","Activity history save incomplete; previously committed history retained.");
        else if(g_ActivityPersistence.load()==ActivityPersistence::PrivateIncomplete&&APIDefs)
            APIDefs->Log(LOGL_WARNING,"AlterEgo","Activity verification unavailable; durable login history retained.");
    }
    AlterEgo::NativeProgress::Reset();
    AlterEgo::RefreshEngine::ResetMetadata();
    ResetClearsPublicEpochCache();

    // Shutdown Skinventory subsystems
    Skinventory::OwnedSkins::Shutdown();
    if(!Skinventory::Commerce::Shutdown()&&APIDefs)
        APIDefs->Log(LOGL_WARNING,"AlterEgo","Market checkpoint incomplete; committed cache/WAL retained.");
    AlterEgo::NativeAccounts::Shutdown();
    AlterEgo::GW2API::Shutdown();

    if(startupReady){
        SaveSession();
        SaveSettings();
        SaveAchTrackerState();
        AlterEgo::GW2API::SaveItemNameCache();
    }
    AlterEgo::FontManager::Shutdown();
    if(!AlterEgo::Settings::Owner().Close()&&APIDefs)
        APIDefs->Log(LOGL_WARNING,"AlterEgo","Settings checkpoint incomplete; committed database/WAL retained.");
    if(!AlterEgo::CharacterIdentity::RegistryOwner().Close()&&APIDefs)
        APIDefs->Log(LOGL_WARNING,"AlterEgo","Account registry checkpoint incomplete; committed database/WAL retained.");
    if(!AlterEgo::Cache::PublicCacheOwner().Close()&&APIDefs)
        APIDefs->Log(LOGL_WARNING,"AlterEgo","Public checkpoint incomplete; committed cache/WAL retained.");
    if(!AlterEgo::Cache::WikiCacheOwner().Close()&&APIDefs)
        APIDefs->Log(LOGL_WARNING,"AlterEgo","Wiki checkpoint incomplete; committed cache/WAL retained.");
    if(!AlterEgo::Cache::AccountCacheOwner().Close()&&APIDefs)
        APIDefs->Log(LOGL_WARNING,"AlterEgo","Private account checkpoint incomplete; committed cache/WAL retained.");
    if(!AlterEgo::NativeLibrary::RuntimeStore().Close()&&APIDefs)
        APIDefs->Log(LOGL_WARNING,"AlterEgo","Library checkpoint incomplete; committed database/WAL retained.");
    g_StartupFeatureIntent.reset();
    g_StartupLoadouts.reset();g_StartupLibraryBrowse={};g_StartupPageIntent.reset();
    g_StartupPersonal.reset();g_StartupCharacterIntent.reset();g_StartupInventoryBrowse={};
    AlterEgo::WikiReferenceStartup::Reset();
    g_Startup.Reset();
    APIDefs = nullptr;
}

static void LoadCharacterActivity(){
    namespace A=AlterEgo::CharacterActivity;
    g_ActivityLoadValid=true;
    g_ActivityPersistence=ActivityPersistence::Current;
    A::Tracker restored;
    try{
        bool matched=false;
        restored=A::RestoreFromDisk(AlterEgo::GW2API::GetDataDirectory(),&matched);
        if(!matched)g_ActivityPersistence=ActivityPersistence::PrivateIncomplete;
    }catch(...){g_ActivityLoadValid=false;g_ActivityPersistence=ActivityPersistence::DurableFailed;}
    {
        std::lock_guard<std::mutex> lock(A::Mutex());
        A::State()=std::move(restored);
    }
    g_LoginProjectionRevision=~uint64_t(0);
}
static bool FlushCharacterActivity(){
    namespace A=AlterEgo::CharacterActivity;
    if(!g_ActivityLoadValid)return false;
    static std::mutex saveMutex;
    std::lock_guard<std::mutex> saving(saveMutex);
    A::Snapshot snapshot;uint64_t revision=0;
    {
        std::lock_guard<std::mutex> lock(A::Mutex());
        if(!A::State().DirtyState())return true;
        snapshot=A::State().Capture();revision=A::State().Revision();
    }
    const auto result=A::Persist(AlterEgo::GW2API::GetDataDirectory(),snapshot);
    g_ActivityPersistence=result.complete?ActivityPersistence::Current:
        result.durable?ActivityPersistence::PrivateIncomplete:ActivityPersistence::DurableFailed;
    if(result.complete){
        std::lock_guard<std::mutex> lock(A::Mutex());A::State().Saved(revision);
    }
    // Explicit export and staging acknowledgement require durable history.
    // The captured revision remains dirty until BOTH owners commit.
    return result.durable;
}
static bool SaveCharacterActivity(bool force){
    if(force)return FlushCharacterActivity();
    if(!g_ActivityLoadValid)return false;
    static auto last=std::chrono::steady_clock::time_point{};
    static std::atomic<bool> pending{false};
    const auto now=std::chrono::steady_clock::now();
    if(now-last<std::chrono::seconds(30)||pending.exchange(true))return false;
    last=now;
    return AlterEgo::Background::Workers().Launch([]{
        (void)FlushCharacterActivity();pending=false;
    },[]{pending=false;});
}
static void LoadLegacyLoginHistory(){
    g_LegacyLoginHistory.clear();g_LegacyLoginArchivePending=false;
    const auto path=AlterEgo::Storage::OriginalLoginHistoryPath(AlterEgo::GW2API::GetDataDirectory());
    try{
        if(!std::filesystem::exists(std::filesystem::u8path(path)))return;
        const auto j=AlterEgo::Untrusted::Parse(AlterEgo::Storage::ReadMigrationBytes(std::filesystem::u8path(path)),AlterEgo::Untrusted::Library);if(!j.is_object())return;
        bool valid=true;
        for(auto it=j.begin();it!=j.end();++it){
            if(!it.key().empty()&&it.value().is_number_integer()&&it.value().get<int64_t>()>0)
                g_LegacyLoginHistory.emplace(it.key(),it.value().get<int64_t>());
            else valid=false;
        }
        g_LegacyLoginArchivePending=valid&&g_ActivityLoadValid;
    }catch(...){g_LegacyLoginArchivePending=false;}
}
static void MigrateLegacyLoginHistory(){
    namespace A=AlterEgo::CharacterActivity;
    if(!g_ActivityLoadValid)return;
    for(auto it=g_LegacyLoginHistory.begin();it!=g_LegacyLoginHistory.end();){
        // Name-only history has no verified owner. Keep the original file
        // available for portable backup and retain the unresolved timestamp.
        {std::lock_guard<std::mutex> lock(A::Mutex());
            A::State().RetainUnresolvedLogin({{},it->first},it->second);}
        g_LegacyLoginArchivePending=false;
        it=g_LegacyLoginHistory.erase(it);
    }
    if(g_LegacyLoginArchivePending&&g_LegacyLoginHistory.empty()&&SaveCharacterActivity(true)){
        const auto path=AlterEgo::Storage::OriginalLoginHistoryPath(AlterEgo::GW2API::GetDataDirectory());
        std::error_code ec;
        const auto archive=path+".migrated";
        if(!std::filesystem::exists(archive,ec)&&!ec)std::filesystem::rename(path,archive,ec);
        // If archival fails, leave the original intact; the import is idempotent.
        g_LegacyLoginArchivePending=false;
    }
}
static void ImportPortableLoginHistory(){
    namespace A=AlterEgo::CharacterActivity;
    if(!g_ActivityLoadValid)return;
    const auto path=AlterEgo::Storage::CanonicalFile(AlterEgo::GW2API::GetDataDirectory(),"character_logins.json");
    try{
        A::PortableLogins logins;
        if(!std::filesystem::exists(std::filesystem::u8path(path)))return;
        const auto bytes=AlterEgo::Storage::ReadMigrationBytes(std::filesystem::u8path(path));
        logins=A::DecodePortableLogins(AlterEgo::Untrusted::Parse(bytes,AlterEgo::Untrusted::Library));
        {std::lock_guard<std::mutex> lock(A::Mutex());A::State().StagePortableHistory(logins);}
        AlterEgo::NativeAccounts::AdoptPendingLoginHistory();
        if(SaveCharacterActivity(true)&&AlterEgo::Storage::ReadMigrationBytes(std::filesystem::u8path(path))==bytes){
            std::error_code ec;std::filesystem::remove(std::filesystem::u8path(path),ec);
        } // on a failed write, leave the staged file for the next startup
    }catch(...){/* retain invalid input; do not overwrite activity */}
}
static void SyncLoginHistory(){
    namespace A=AlterEgo::CharacterActivity;
    std::lock_guard<std::mutex> lock(A::Mutex());
    const auto revision=A::State().LoginRevision();
    if(revision==g_LoginProjectionRevision)return;
    g_LoginHistory=A::State().LoginTimes();g_LoginProjectionRevision=revision;
    g_CharLastLoginSortDirty=true;
}

void OnMumbleIdentityUpdated(void* eventArgs) {
    AlterEgo::Callbacks::Gate::Lease callbackLease(AlterEgo::Callbacks::Runtime());
    if (!callbackLease||!g_Startup.CoreActive()) return;
    if (!eventArgs) return;
    const MumbleIdentity* id = (const MumbleIdentity*)eventArgs;
    char buf[20] = {};
    memcpy(buf, id->Name, 19);
    std::string newName(buf);
    // Validate: GW2 character names contain only letters, spaces, hyphens, accented chars
    for (unsigned char c : newName) {
        if (c == ' ' || c == '-' || isalpha(c) || c >= 0x80) continue;
        return; // invalid — likely garbage data from uninitialized MumbleLink
    }
    if(newName.empty())return;
    // The event publishes verified account context immediately for alert
    // callbacks. Gameplay sampling is the sole owner of activity and UI state.
    AlterEgo::GW2API::SetCurrentAccountFromCharacter(newName);
}

void ProcessKeybind(const char* aIdentifier, bool aIsRelease) {
    AlterEgo::Callbacks::Gate::Lease callbackLease(AlterEgo::Callbacks::Runtime());
    if (!callbackLease) return;
    if (aIsRelease || !aIdentifier) return;
    if (strcmp(aIdentifier, "KB_ALTER_EGO_TOGGLE") == 0) g_UiToggles.Toggle(1);
    else if (strcmp(aIdentifier, "KB_ALTER_EGO_TRACKER") == 0) g_UiToggles.Toggle(2);
    else if (strcmp(aIdentifier, "KB_ALTER_EGO_INVENTORY") == 0) g_InventoryShortcutRequested.store(true);
}


// =========================================================================
// Skinventory UI
// =========================================================================


// Shared Fast Load entry points. All UI actions enqueue exact account/name;
// only execute after the active page and its popup have unwound.
static std::pair<std::string,std::string> g_QueuedCharacterLoad;
static AlterEgo::FastLoadUI::Confirmation g_FastLoadConfirmation;
bool FastLoadActionsEnabled(){return g_FastLoadMode!=AlterEgo::FastLoadUI::Mode::Disabled;}
static void CancelFastLoadUI(){g_QueuedCharacterLoad={};g_FastLoadConfirmation.Clear();}
std::string CharacterLoadUnavailable(const std::string& character,const std::string& account){
    using namespace AlterEgo;
    if(!g_CurrentCharName.empty()&&character==g_CurrentCharName)return "Character already active.";
    const auto active=NativeAccounts::VerifiedAccountForCharacter(g_CurrentCharName);
    const auto target=NativeAccounts::VerifiedAccountForCharacter(character);
    if(active.empty()||target.empty()||active!=target||(!account.empty()&&account!=target))
        return "Character ownership is unknown or belongs to another linked account.";
    return GameMemory::LoadUnavailableReason(g_CurrentCharName,character,GW2API::GetCurrentAccountName(),target);
}
bool RenderCharacterLoadMenu(const char* label,const std::string& character,const std::string& account){
    if(!FastLoadActionsEnabled())return false;
    const auto reason=CharacterLoadUnavailable(character,account);
    const bool clicked=AlterEgo::UI::MenuAction(label,AlterEgo::UI::MenuIcon::Open,reason.empty(),reason.c_str());
    if(clicked){
        const auto verified=AlterEgo::NativeAccounts::VerifiedAccountForCharacter(character);
        if(g_FastLoadMode==AlterEgo::FastLoadUI::Mode::Confirm){
            if(!g_FastLoadConfirmation.Pending())
                g_FastLoadConfirmation.Begin({character,verified},g_CurrentCharName,
                    AlterEgo::GW2API::GetCurrentAccountName(),g_SelectedAccountFilter);
        }else g_QueuedCharacterLoad={character,verified};
    }
    return clicked;
}
static void TickCharacterLoad(){
    const auto notice=AlterEgo::GameMemory::Tick(g_CurrentCharName);
    if(!notice.empty()&&APIDefs)APIDefs->GUI_SendAlert(notice.c_str());
}
void ProcessCharacterLoad(){
    auto request=std::move(g_QueuedCharacterLoad);g_QueuedCharacterLoad={};
    if(request.first.empty())return;
    auto reason=CharacterLoadUnavailable(request.first,request.second);
    if(reason.empty())reason=AlterEgo::GameMemory::Load(g_CurrentCharName,request.first,AlterEgo::GW2API::GetCurrentAccountName(),request.second);
    if(APIDefs)APIDefs->GUI_SendAlert(reason.c_str());
}
// Stable root-window modal after the page and its popup have unwound.
static void RenderFastLoadConfirmation(){
    using namespace AlterEgo;
    constexpr const char* popup="Load Character?##fast_load_confirm";
    auto& request=g_FastLoadConfirmation;
    const auto currentAccount=GW2API::GetCurrentAccountName();
    if(!request.Matches(g_FastLoadMode,g_CurrentCharName,currentAccount,g_SelectedAccountFilter)||
       LibraryDraftOpen()||CaptureOpen())request.Clear();
    if(request.needsOpen){ImGui::OpenPopup(popup);request.needsOpen=false;}
    bool submit=false;
    if(UI::BeginConfirmationModal(popup,"Load")){
        if(!request.Pending())ImGui::CloseCurrentPopup();
        else{
            ImGui::TextWrapped("Switch to %s?",request.target.first.c_str());
            const auto reason=CharacterLoadUnavailable(request.target.first,request.target.second);
            const auto action=UI::ConfirmCancel("fast_load",reason.empty(),"Load",reason.c_str());
            if(action==UI::EditAction::Cancel||UI::EditorEscape()){request.Clear();ImGui::CloseCurrentPopup();}
            else if(action==UI::EditAction::Save&&reason.empty()){
                g_QueuedCharacterLoad=request.target;
                request.Clear();submit=true;ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndPopup();
    }else if(request.Pending())request.Clear();
    if(submit)ProcessCharacterLoad();
}

// Helper: draw a gradient-backed section header with colored accent underline
// Shared indicator for the currently active character or in-game template.
// Keep geometry and color identical; callers choose the center position.


// Render a scrollable chip strip (used for equipment & build tab selectors).
// Returns true if the user clicked a different chip (selectedIdx is updated in place).


// =========================================================================
// Achievement Tracker — UI
// =========================================================================

static AchFrame CaptureAchFrame(){return g_Achievements.CaptureFrame();}


// Navigate to a specific achievement: find its category, select it, fetch defs, expand it
static uint32_t g_NavAchievementId=0;
static void ApplyAchievementNavigation(const AchFrame& frame,uint32_t achId) {
    MarkNavigation();g_NavAchievementId=achId;
    g_AchView.search[0]='\0';
    // A deliberate exact reveal may clear incompatible filters only.
    if(!AlterEgo::AchievementView::MatchesFilters(g_AchView.detailFilters,frame,achId))g_AchView.detailFilters=0;
    const auto selectedProgress=frame.progress->find(achId);
    if(selectedProgress!=frame.progress->end()&&selectedProgress->second.done)g_AchView.hideCompletedCats=false;
    // Find which category contains this achievement
    auto catIt = frame.groups->idToCategory.find(achId);
    if (catIt != frame.groups->idToCategory.end()) {
        uint32_t catId = catIt->second;
        if (g_AchView.selectedCatId != catId) {
            g_AchView.selectedCatId = catId;
            // Find which group owns this category
            for (const auto& group : frame.groups->groups) {
                for (uint32_t gCatId : group.categories) {
                    if (gCatId == catId) {
                        g_AchView.selectedGroupId = group.id;
                        break;
                    }
                }
            }
            FetchAchCategoryDefs(catId, true);
        }
    }
    // Mark this achievement as expanded and set scroll target
    g_AchView.expandedInList.insert(achId);
    g_AchView.navigateToId = achId;
}
void RequestAchievementNavigation(uint32_t achId){
    if(achId) RequestUserNavigation(NavigationIntent::Entity(NavigationTarget::Achievement,achId));
}

static bool IsAchPinned(uint32_t id) {
    std::lock_guard<std::recursive_mutex> lock(g_Achievements.progress.mutex);
    return std::find(g_Achievements.pinned.begin(), g_Achievements.pinned.end(), id) != g_Achievements.pinned.end();
}

static void ToggleAchPin(uint32_t id) {
    {
        std::lock_guard<std::recursive_mutex> lock(g_Achievements.progress.mutex);
        auto it = std::find(g_Achievements.pinned.begin(), g_Achievements.pinned.end(), id);
        if (it != g_Achievements.pinned.end()) g_Achievements.pinned.erase(it);
        else if (g_Achievements.pinned.size() < 20) g_Achievements.pinned.push_back(id);
    }
    SaveAchTrackerState();
}

static void MoveAchPin(uint32_t from,uint32_t to) {
    {
        std::lock_guard<std::recursive_mutex> lock(g_Achievements.progress.mutex);
        auto a=std::find(g_Achievements.pinned.begin(),g_Achievements.pinned.end(),from);
        auto b=std::find(g_Achievements.pinned.begin(),g_Achievements.pinned.end(),to);
        if(a==g_Achievements.pinned.end()||b==g_Achievements.pinned.end()||a==b)return;
        std::iter_swap(a,b);
    }
    SaveAchTrackerState();
}


// Keep selection, navigation history and refresh admission in the runtime coordinator.
static void SelectAchievementCategory(uint32_t category,const std::string& group){
    MarkNavigation();g_NavAchievementId=0;
    g_AchView.selectedCatId=category;
    g_AchView.selectedGroupId=group;
    FetchAchCategoryDefs(category,true);
}
static void ObserveAchievementPopoutDemand(bool demand){g_Achievements.ObservePopoutDemand(demand,GetEffectiveAccountName,g_AchView.selectedCatId);}
static void RefreshPinnedAchievementProgress(){g_Achievements.RefreshPinnedProgress(GetEffectiveAccountName,g_AchView.selectedCatId);}

// Borrow one render-thread view scope; callbacks keep navigation and pin
// persistence with their existing coordinator and never escape the frame.
static AlterEgo::AchievementView::Context MakeAchievementViewContext(){
    return {g_AchView,g_Achievements.TitleNames(),g_Achievements.MiniNames(),IsAchPinned,ToggleAchPin,
        OpenInventoryItem,[](uint32_t id){RequestUserNavigation(NavigationIntent::Entity(NavigationTarget::Skin,id));},
        GetAchievementCacheAccount,g_Achievements.NameIndexReady(),g_Achievements.NameIndexFetching(),g_Achievements.CategoryFetching(),g_Achievements.progress.fetching,
        SaveAchTrackerState,SelectAchievementCategory,MoveAchPin,ObserveAchievementPopoutDemand,RefreshPinnedAchievementProgress,[](int64_t now){
            const auto resetEpoch=std::chrono::duration_cast<std::chrono::seconds>(CalcLastDailyReset(std::chrono::system_clock::now()).time_since_epoch()).count();
            return g_Achievements.ReadStatus(GetEffectiveAccountName(),now,resetEpoch).account;
        }};
}


static void RenderAchievements(uint64_t visit) {
    g_AchBrowserRendered=true;
    const int64_t resetEpoch=std::chrono::duration_cast<std::chrono::seconds>(CalcLastDailyReset(std::chrono::system_clock::now()).time_since_epoch()).count();
    g_Achievements.PollBrowser(GetEffectiveAccountName,g_AchView.selectedCatId,resetEpoch);

    namespace AP=AlterEgo::AchievementPresentation;
    AlterEgo::UI::SearchToolbar("achievements", "Search achievements...", g_AchView.search,
        [] {
            AlterEgo::UI::FilterChips chips;
            for(const auto& option:AP::FilterOptions){
                if(g_AchView.detailFilters&option.flag)
                    chips.push_back({option.id,option.label,[flag=option.flag]{
                        g_AchView.detailFilters&=~flag;
                        SaveAchTrackerState();
                    }});
            }
            return chips;
        },
        [] {
            static const auto options=[]{
                std::vector<std::pair<std::string,std::string>> values;
                for(const auto& option:AP::FilterOptions)values.emplace_back(option.id,option.label);
                return values;
            }();
            auto selected=AP::SelectedFilterIds(g_AchView.detailFilters);
            if(AlterEgo::UI::MultiFilterChoice("Properties",selected,options)){
                g_AchView.detailFilters=AP::FilterMaskForIds(selected);
                SaveAchTrackerState();
            }
        },
        [] {g_AchView.detailFilters=0;SaveAchTrackerState();});

    if(!g_Achievements.GroupsFetched())return;
    g_Achievements.ObserveBrowserSelection(GetEffectiveAccountName,GetAchievementCacheAccount,g_AchView.selectedCatId,AlterEgo::Search::Words(g_AchView.search).empty());

    const auto frame=CaptureAchFrame();
    const auto view=MakeAchievementViewContext();

    AlterEgo::AchievementView::RenderBrowser(view,frame,visit);
}
static void RenderAchPopout(){
    if(!g_AchView.popoutVisible||g_CurrentCharName.empty()){
        ObserveAchievementPopoutDemand(false);
        return;
    }
    const auto frame=CaptureAchFrame();
    const auto view=MakeAchievementViewContext();
    AlterEgo::AchievementView::RenderPopout(view,frame);
}

static void TickAutomaticPublicCatalogs(){
    using namespace AlterEgo;
    using Batch=Startup::PublicBatch;
    using Task=Batch::Task;
    const bool enabled=AutoRefreshPolicy::Enabled(AutoRefreshPolicy::Dataset::PublicCatalog);
    const bool arena=enabled&&g_Startup.PublicRefreshAvailable(Startup::Domain::ArenaNet);
    const bool skins=enabled&&g_Startup.PublicRefreshAvailable(Startup::Domain::Skinventory);
    const bool wiki=enabled&&g_Startup.PublicRefreshAvailable(Startup::Domain::Wiki);
    const auto task=g_PublicAutoBatch.Take({arena,arena,arena,arena,skins,wiki},
        Batch::Clock::now(),Background::Workers().Stopping());
    if(!task)return;
    const char* label=nullptr;bool launched=false;
    switch(*task){
    case Task::VaultMetadata:label="Vault metadata";launched=PublicCatalog::RefreshVault(GW2API::GetDataDirectory(),false);break;
    case Task::ItemStats:label="Item stats";launched=GW2API::FetchAllItemStatsAsync();break;
    case Task::Dyes:label="Dyes";launched=GW2API::FetchDyeColorsAsync();break;
    case Task::UpgradeCatalog:label="Upgrades";launched=Skinventory::Commerce::RefreshUpgradeCatalogAsync(false);break;
    case Task::Skins:label="Skins";launched=Skinventory::SkinCache::UpdateCacheAsync();break;
    case Task::WikiTimers:label="Wiki timers";launched=WikiEvents::Refresh(GW2API::GetDataDirectory());break;
    default:return;
    }
    // Fixed labels only. This is worker admission evidence, not HTTP
    // evidence (the transport's ApiActivity recorder owns actual attempts).
    if(APIDefs){
        const auto message=std::string("Startup public check: ")+label+
            (launched?" (worker launched)":" (no worker admitted)");
        APIDefs->Log(LOGL_INFO,"AlterEgo",message.c_str());
    }
}
static void RenderSkinventory(uint64_t visit) {
    // Keep OwnedSkins account in sync with dropdown selection
    Skinventory::OwnedSkins::SetAccountName(GetEffectiveAccountName());
    if(!Skinventory::Commerce::IsItemMapReady())Skinventory::Commerce::BuildItemMapAsync();
    if(Skinventory::SkinCache::GetStatus()==Skinventory::CacheStatus::Empty||Skinventory::SkinCache::GetStatus()==Skinventory::CacheStatus::Error)Skinventory::SkinCache::FetchAllSkinsAsync();

    RenderSkinventoryView(g_SkinView,{MarkNavigation,SaveSession,SaveSettings,CanPreviewInGame,
        PieUI_PreviewChatLink,OpenInventoryItem,
        [](uint32_t id){RequestUserNavigation(NavigationIntent::Entity(NavigationTarget::Skin,id));},
        GetEffectiveAccountName},visit);
}

// Read-only projection of the existing scheduler and exact request evidence.
struct CharacterFooterInspection {
    AlterEgo::RefreshStatus::Aggregate aggregate;
    AlterEgo::RefreshStatus::Kind kind=AlterEgo::RefreshStatus::Kind::NoData;
    AlterEgo::RefreshStatus::DisplayRows freshness;
    bool busy=false;
};
static CharacterFooterInspection DescribeCharacterRefresh(const std::string& account,const std::string& name,const AlterEgo::CharacterScopes::Stamps& stamps,AlterEgo::CharacterScopes::Mask demand,int64_t now,bool qualified=true,bool includeFreshness=false){
    namespace A=AlterEgo::CharacterActivity;
    namespace S=AlterEgo::CharacterScopes;
    namespace R=AlterEgo::RefreshStatus;
    CharacterFooterInspection out;
    const bool enabled=AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::Characters);
    const bool linked=AlterEgo::GW2API::GetAccountStatus()==AlterEgo::AccountStatus::Ready;
    const auto access=AlterEgo::NativeAccounts::InspectCharacterAccess(account,name);
    const auto request=AlterEgo::GW2API::InspectCharacterRefresh(account,name,access.generation);
    const auto& work=request.work;out.busy=request.busy;
    std::array<A::Inspection,5> rows{};
    {
        std::lock_guard<std::mutex> lock(A::Mutex());
        for(auto s:S::Ordered)if(demand&s)rows[S::Index(s)]=A::State().Inspect(
            {account,name},S::Name(s),stamps[S::Index(s)],now,
            g_AutoRefreshOnSpecialization&&S::SpecSensitive(s));
    }
    const auto scopeLabel=[](S::Scope s)->const char*{
        switch(s){case S::Core:return "Character details";case S::Builds:return "Build tabs";
        case S::Tabs:return "Equipment tabs";case S::Physical:return "Physical equipment";
        default:return "Crafting";}
    };
    const auto scopeAccess=[&](S::Scope s){
        if(!linked)return R::Access::NoAPI;
        if(!qualified||!access.linked||!access.verified)return R::Access::Unverified;
        if(!access.characters||((s==S::Builds||s==S::Tabs)&&!access.builds)||(s==S::Physical&&!access.inventories))
            return R::Access::Denied;
        return R::Access::Allowed;
    };
    for(auto s:S::Ordered)if(demand&s){
        const auto& row=rows[S::Index(s)];
        R::Scope scope;scope.success=row.success;scope.attempt=row.attempt;scope.fresh=row.fresh;
        scope.automatic=enabled;scope.access=scopeAccess(s);scope.eligibility=row.eligibility;
        scope.error=row.error;scope.failed=!scope.error.empty();
        if((work.failed&s)&&work.finished>=scope.success){
            scope.failed=true;if(scope.error.empty())scope.error=work.detail.empty()?"Scope did not complete":work.detail;
        }
        if(work.requested&s){
            if(work.phase==R::Phase::Working)scope.phase=(work.active&s)?R::Phase::Working:R::Phase::Queued;
            else scope.phase=work.phase;
        }
        out.aggregate.Add(scope,now);
        if(includeFreshness)out.freshness.push_back(R::ScopeRow(scopeLabel(s),scope,now));
    }
    out.kind=out.aggregate.Status();
    if(work.finished>0&&now>=work.finished&&now-work.finished<4&&
       (work.verified&demand)==demand&&out.kind==R::Kind::Ready)out.kind=R::Kind::Complete;
    return out;
}

static CharacterFooterInspection DescribeCharacterRefresh(const AlterEgo::Character& ch,AlterEgo::CharacterScopes::Mask demand,int64_t now,bool includeFreshness=false){
    return DescribeCharacterRefresh(ch.account_name,ch.name,ch.scope_stamps,demand,now,true,includeFreshness);
}

// Build the picker from the immutable, already verified roster/binding
// projection. Opening a selection control never initiates HTTP or SQL.
static void PopulateCharacterRefreshPicker(){
    using namespace AlterEgo;
    g_RefreshNames.clear();g_RefreshAddresses.clear();g_RefreshSelection.clear();
    std::set<CharacterOrder::Key> keys;
    std::map<CharacterOrder::Key,CharacterIdentity::Address> addresses;
    for(const auto& account:NativeAccounts::Linked()){
        if(!account.rosterKnown||!account.permissions.count("characters")||
           (!g_SelectedAccountFilter.empty()&&account.id!=g_SelectedAccountFilter))continue;
        for(const auto& [name,binding]:account.bindings)if(account.characters.count(name)){
            const CharacterOrder::Key key{account.id,name};
            keys.insert(key);addresses.emplace(key,CharacterIdentity::Address{account.id,name,binding,account.generation});
        }
    }
    const auto chars=GW2API::GetCharacters();
    const int ri=SelectedCharacterIndex(*chars);
    const auto current=ri>=0?CharacterAddressFor((*chars)[ri]):std::nullopt;
    for(const auto& key:OrderedCharacterKeys(keys)){
        const auto& address=addresses.at(key);
        g_RefreshNames.push_back(key.second);g_RefreshAddresses.push_back(address);
        const bool checked=current&&CharacterIdentity::SameAddress(*current,address);
        g_RefreshSelection.push_back(checked);
    }
}

// Roster-level command, independent of selected-character data refresh.
static void RenderCharacterRosterContextImpl(AlterEgo::RefreshStatus::Receipt* receipt=nullptr){
    using namespace AlterEgo;
    const bool ready=GW2API::GetAccountStatus()==AccountStatus::Ready;
    const bool busy=GW2API::GetFetchStatus()==FetchStatus::InProgress||g_RosterNotice.fetching;
    const auto accounts=NativeAccounts::Linked();
    const bool permitted=std::any_of(accounts.begin(),accounts.end(),[](const auto& account){
        return (g_SelectedAccountFilter.empty()||account.id==g_SelectedAccountFilter)&&account.permissions.count("characters");
    });
    const char* reason=!ready?"Link or verify an API account in Nexus options.":
        busy?"A character or roster request is already in progress.":
        "No linked account with character permission in this scope.";
    if(UI::MenuAction("Refresh Character List",UI::MenuIcon::Regenerate,ready&&!busy&&permitted,reason,
        "Check the account roster for new, renamed or removed characters and verify their identities.")){
        g_RosterNotice.Begin(g_SelectedAccountFilter);
        if(receipt)*receipt=RefreshStatus::NewReceipt();
        GW2API::RequestCharacterList(g_RosterNotice.account,receipt?*receipt:RefreshStatus::Receipt{});
    }
}
static void RenderCharacterRosterContext(){RenderCharacterRosterContextImpl();}
static void RenderCharacterRosterBlankContext(){
    if(ImGui::BeginPopupContextWindow("##character_roster_actions",ImGuiPopupFlags_MouseButtonRight|ImGuiPopupFlags_NoOpenOverItems)){
        RenderCharacterRosterContext();ImGui::EndPopup();
    }
}

// Shared completion state for any page hosting the roster refresh action.
template<class Inspection> static void SyncCharacterRosterRefresh(const Inspection& roster,int64_t now){
    g_RosterNotice.Sync(roster.status,roster.message,now);
}

static void RenderCharactersStatusRow() {
    const auto charsSnapshot=AlterEgo::GW2API::GetCharacters();
    const auto& chars=*charsSnapshot;
    const int selectedIndex=SelectedCharacterIndex(chars);
    const auto* selected=selectedIndex>=0?&chars[selectedIndex]:nullptr;
    namespace S=AlterEgo::CharacterScopes;
    namespace R=AlterEgo::RefreshStatus;
    const auto demand=S::Visible(g_SelectedTab);
    const auto roster=AlterEgo::GW2API::InspectRosterRefresh();
    const auto now=AlterEgo::CharacterActivity::Now();
    SyncCharacterRosterRefresh(roster,now);
    // Keep an open selection stable; roster results never open the picker.
    const bool pickerPending=g_RosterNotice.fetching||ImGui::IsPopupOpen("Select Characters to Refresh");
    std::vector<AlterEgo::CharacterIdentity::Address> due;
    if(selected&&!pickerPending)if(const auto address=DueCharacterAddress(selected->account_name,selected->name,selected->scope_stamps,S::All))due.push_back(*address);
    const auto active=AlterEgo::CharacterActivity::ActiveKey();
    if(!pickerPending&&!active.first.empty()&&(g_SelectedAccountFilter.empty()||g_SelectedAccountFilter==active.first)&&
       (!selected||selected->name!=active.second||selected->account_name!=active.first)){
        S::Stamps stamps{};for(const auto& ch:chars)if(ch.account_name==active.first&&ch.name==active.second){stamps=ch.scope_stamps;break;}
        if(const auto address=DueCharacterAddress(active.first,active.second,stamps,S::All))due.push_back(*address);
    }
    if(!due.empty())AlterEgo::GW2API::RequestCharacterActivityRefreshAddresses(due);
    const bool ready=AlterEgo::GW2API::GetAccountStatus()==AlterEgo::AccountStatus::Ready;
    CharacterFooterInspection inspection;
    if(selected)inspection=DescribeCharacterRefresh(*selected,S::All,now);
    else{
        const auto fetch=AlterEgo::GW2API::GetFetchStatus();
        inspection.busy=fetch==AlterEgo::FetchStatus::InProgress;
        inspection.kind=!ready?R::Kind::NoAPI:inspection.busy?R::Kind::Working:
            fetch==AlterEgo::FetchStatus::Error?R::Kind::Failed:R::Kind::NoData;
    }
    const auto rosterScope=selected?selected->account_name:g_SelectedAccountFilter;
    const auto rosterPresentation=R::ProjectRosterNotice(inspection.kind,g_RosterNotice,rosterScope,now,true);
    inspection.kind=rosterPresentation.kind;
    const auto label=rosterPresentation.label?std::string(rosterPresentation.label):R::ActivityLabel(inspection.kind,now,inspection.aggregate.retryAt);
    const bool blocked=!ready||inspection.busy||g_RosterNotice.fetching;
    const auto address=selected?CharacterAddressFor(*selected):std::nullopt;
    const char* disabledReason=!ready?"Link or verify an API account in Nexus options.":
        g_RosterNotice.fetching?"The character list is being retrieved.":
        inspection.busy?"A character or roster request is already in progress.":
        !address?"Select a verified character. Use ... to select characters or right-click to refresh the list.":nullptr;
    const auto detailProvider=[&]() -> std::string {
        return rosterPresentation.label&&inspection.kind==R::Kind::Failed?g_RosterNotice.notice:std::string{};
    };
    const auto freshnessProvider=[&]{return selected?DescribeCharacterRefresh(*selected,S::All,now,true).freshness:R::DisplayRows{};};
    const auto activityProvider=[&]{auto rows=R::ActivityRows(inspection.aggregate,now,inspection.kind==R::Kind::Ready);
        R::AppendRosterActivity(rows,g_RosterNotice,rosterScope,now);return rows;};
    bool more=false;
    if(AlterEgo::RefreshUI::Row("characters",inspection.aggregate,"selected character",
        AlterEgo::RefreshUI::StatusState(inspection.kind),{},blocked||!address,&more,label.c_str(),true,now,disabledReason,&g_RefreshPopupAnchor,
        RenderCharacterRosterContext,!blocked,"Refresh the selected character's visible data.",AlterEgo::RefreshUI::LazyDetail::From(detailProvider),AlterEgo::RefreshUI::LazyRows::From(freshnessProvider),AlterEgo::RefreshUI::LazyRows::From(activityProvider))){
        if(address){AlterEgo::GW2API::RequestCharacterRefreshAddresses({*address},demand);g_DetailsFetched=false;}
    }
    if(more&&!blocked&&!g_RosterNotice.fetching){
        PopulateCharacterRefreshPicker();
        g_RefreshPopupOpen=true;
    }
}

static void RenderCompareStatusRow() {
    const auto charsSnapshot=AlterEgo::GW2API::GetCharacters();
    const AlterEgo::Character* target=nullptr;
    for(const auto& ch:*charsSnapshot)if(MatchesSelection(g_CompareView.renderedSelection,ch)){
        target=&ch;break;
    }
    namespace S=AlterEgo::CharacterScopes;
    namespace R=AlterEgo::RefreshStatus;
    if(target){
        if(const auto address=DueCharacterAddress(target->account_name,target->name,target->scope_stamps,S::All))
            AlterEgo::GW2API::RequestCharacterActivityRefreshAddresses({*address});
        AlterEgo::NativeAccounts::PollItemDemand(target->account_name);}
    const auto now=AlterEgo::CharacterActivity::Now();
    const bool ready=AlterEgo::GW2API::GetAccountStatus()==AlterEgo::AccountStatus::Ready;
    CharacterFooterInspection inspection;
    if(target)inspection=DescribeCharacterRefresh(*target,S::Compare,now);
    else{
        inspection.busy=AlterEgo::GW2API::GetFetchStatus()==AlterEgo::FetchStatus::InProgress;
        inspection.kind=ready?R::Kind::NoData:R::Kind::NoAPI;
    }
    const auto label=target?R::ActivityLabel(inspection.kind,now,inspection.aggregate.retryAt):ready?std::string("No character"):R::ActivityLabel(inspection.kind);
    const char* disabledReason=!ready?"Link or verify an API account in Nexus options.":
        !target?"Select a retrieved character.":inspection.busy?"A character or roster request is already in progress.":nullptr;
    const auto freshnessProvider=[&]{return target?DescribeCharacterRefresh(*target,S::Compare,now,true).freshness:R::DisplayRows{};};
    if(AlterEgo::RefreshUI::Row("compare",inspection.aggregate,"character build/equipment",
        AlterEgo::RefreshUI::StatusState(inspection.kind),{},inspection.busy||!target||!ready,nullptr,label.c_str(),true,now,disabledReason,
        nullptr,nullptr,false,nullptr,{},AlterEgo::RefreshUI::LazyRows::From(freshnessProvider))){
        if(target)if(const auto address=CharacterAddressFor(*target))AlterEgo::GW2API::RequestCharacterRefreshAddresses({*address},S::Compare);
    }
}

static void RenderSkinventoryStatusRow() {
    namespace R=AlterEgo::RefreshStatus;
    namespace P=AlterEgo::AutoRefreshPolicy;
    namespace U=AlterEgo::RefreshUI;
    using Skinventory::OwnedSkins;using Skinventory::Commerce;using Skinventory::ItemMapState;
    using Skinventory::CacheStatus;using Skinventory::SkinQuoteCoverage;
    static R::Receipt receipt;
    static auto successUntil=std::chrono::steady_clock::time_point{};
    static std::string statusAccount;
    const auto account=GetEffectiveAccountName();
    if(statusAccount!=account){statusAccount=account;receipt.reset();successUntil={};}
    OwnedSkins::SetAccountName(account);
    const auto now=static_cast<int64_t>(std::time(nullptr));
    const auto ownershipAutomatic=P::Enabled(P::Dataset::SkinOwnership);
    auto ownership=OwnedSkins::InspectRefresh(now,ownershipAutomatic);
    const auto request=[&](bool manual){
        receipt=R::NewReceipt();OwnedSkins::RequestOwnedSkinsViaApi(manual,receipt);
    };
    if(receipt&&receipt->load()!=R::Completion::Pending){
        if(receipt->load()==R::Completion::Updated)successUntil=std::chrono::steady_clock::now()+std::chrono::seconds(4);
        receipt.reset();
    }
    bool canRefresh=ownership.access==R::Access::Allowed&&ownership.phase==R::Phase::Idle;
    // Preserve the existing visible ownership demand; status inspection itself is read-only.
    if(ownershipAutomatic&&canRefresh&&!receipt&&ownership.eligibility.due){
        request(false);ownership=OwnedSkins::InspectRefresh(now,ownershipAutomatic);
        canRefresh=ownership.access==R::Access::Allowed&&ownership.phase==R::Phase::Idle;
    }
    const auto catalog=AlterEgo::PublicCatalog::InspectSkinCatalog(now);
    const auto catalogState=Skinventory::SkinCache::GetStatus();
    const bool catalogMissing=catalogState==CacheStatus::Empty||catalogState==CacheStatus::Error;
    const auto map=Commerce::GetItemMapStatus(false);
    const bool mapBusy=map.state==ItemMapState::Building;
    const bool mapMissing=map.state==ItemMapState::Missing||map.state==ItemMapState::Waiting;
    const bool shop=g_SkinView.activeTab==1;
    const bool selected=!shop&&g_SkinView.selectedId&&!OwnedSkins::IsOwned(g_SkinView.selectedId);
    const auto price=selected?Commerce::InspectSkinPrice(g_SkinView.selectedId,false):Skinventory::SkinPriceStatus{};
    const bool priceBusy=shop?g_SkinView.shopPriceActivity.queued>0:price.pending;
    const bool priceMissing=shop?g_SkinView.shopMissingPrices>0:price.coverage==SkinQuoteCoverage::Missing;
    const bool priceStale=shop?g_SkinView.shopStalePrices>0:price.coverage==SkinQuoteCoverage::Stale;
    const auto surface=shop?AlterEgo::Acquisition::Surface::Shopping:AlterEgo::Acquisition::Surface::Skins;
    const auto acquisition=AlterEgo::Acquisition::Inspect(surface);
    R::Aggregate required;required.Add(catalog,now);required.Add(ownership,now);
    auto primary=required.Status();
    if(primary==R::Kind::Ready&&std::chrono::steady_clock::now()<successUntil)primary=R::Kind::Complete;
    const auto kind=R::IndependentActivity(primary,mapBusy||acquisition.busy,priceBusy||acquisition.queued);
    const auto label=R::ActivityLabel(kind,now,required.retryAt);
    const auto freshnessProvider=[&]{
        R::DisplayRows rows{R::ScopeRow("Skin catalog",catalog,now),R::ScopeRow("Ownership",ownership,now)};
        if(!catalog.success&&(catalogState==CacheStatus::Ready||catalogState==CacheStatus::Updating))
            rows.push_back({"Catalog coverage","Partial or unverified",R::Tone::Warning});
        rows.push_back({"Item-to-skin mapping",map.available?"Available":"Not available",map.available?R::Tone::Normal:R::Tone::Warning});
        if(shop)rows.push_back({"Shopping prices",!map.available?"Mapping unavailable":ownership.success<=0||ownership.success>now?"Ownership not retrieved":!g_SkinView.shopPriceActivity.count?"Not applicable":priceMissing||priceStale?
            std::to_string(g_SkinView.shopMissingPrices)+" missing, "+std::to_string(g_SkinView.shopStalePrices)+" due":"Available",
            !map.available||ownership.success<=0||ownership.success>now||priceMissing||priceStale?R::Tone::Warning:R::Tone::Normal});
        else if(selected)rows.push_back({"Selected skin price",!map.available?"Mapping unavailable":priceMissing?"Not retrieved":priceStale?"Refresh due":
            price.coverage==SkinQuoteCoverage::NoMapping?"Not applicable":price.price?R::Age(price.price->fetched_at_unix,now):"Available",
            priceMissing||priceStale?R::Tone::Warning:R::Tone::Normal});
        if(shop){const auto& resources=g_SkinView.shopResourceCoverage;
            rows.push_back({"Mapped resource balances",resources.complete||resources.partial||resources.unknown?
                std::to_string(resources.complete)+" complete, "+std::to_string(resources.partial)+" partial, "+std::to_string(resources.unknown)+" unknown":"No mapped balances evaluated",
                resources.partial||resources.unknown?R::Tone::Warning:R::Tone::Normal});}
        const auto detail=AlterEgo::Acquisition::Inspect(surface,true);
        rows.insert(rows.end(),detail.freshness.begin(),detail.freshness.end());
        return rows;
    };
    const auto activityProvider=[&]{
        auto rows=R::ActivityRows(required,now,kind==R::Kind::Ready);
        rows.push_back(R::ScopeActivityRow("Skin catalog",catalog,now));
        rows.push_back(R::ScopeActivityRow("Ownership",ownership,now));
        if(shop||selected){
            const bool automatic=P::Enabled(P::Dataset::TradingPrices);
            rows.push_back({"Automatic prices",automatic?"Enabled":"Off"});
            if(shop)rows.push_back(R::AggregateActivityRow("Shopping Trading Post",g_SkinView.shopPriceActivity,now));
            else if(price.mapped){
                auto pricing=R::IdScope(price.price?price.price->fetched_at_unix:0,now,Commerce::PriceTTL,
                    automatic,price.pending,price.failed,std::max<int64_t>(0,price.retry_at-now),"Trading Post price retrieval failed");
                rows.push_back(R::ScopeActivityRow("Selected Trading Post price",pricing,now));
            }else rows.push_back({"Selected Trading Post price",map.available?"Not applicable":"Mapping unavailable"});
        }
        rows.push_back(R::AvailabilityActivityRow("Item mapping",map.available,mapBusy,map.failed,
            P::Enabled(P::Dataset::PublicCatalog),map.retry_at,now,map.failed?Commerce::GetItemMapStatus().detail:std::string{}));
        const auto detail=AlterEgo::Acquisition::Inspect(surface,true);
        rows.insert(rows.end(),detail.activity.begin(),detail.activity.end());
        return rows;
    };
    const bool priceAction=map.state==ItemMapState::Ready&&!(shop?Commerce::IsFetching():priceBusy)&&(shop||(selected&&price.mapped));
    const bool disabled=!(catalogMissing||mapMissing||canRefresh||priceAction||acquisition.canRefresh);
    if(U::Row("skinventory",required,"Skin catalog and ownership",U::StatusState(kind),{},disabled,nullptr,label.c_str(),false,now,
        nullptr,nullptr,nullptr,false,nullptr,{},U::LazyRows::From(freshnessProvider),U::LazyRows::From(activityProvider))){
        AlterEgo::Acquisition::ManualRefresh(surface);
        if(catalogMissing)Skinventory::SkinCache::UpdateCacheAsync(true);
        if(mapMissing)Commerce::BuildItemMapAsync(true);
        if(canRefresh)request(true);
        if(priceAction){
            if(shop){g_SkinView.shopNeedsPrices=true;g_SkinView.shopForcePrices=true;g_SkinView.shopListDirty=true;}
            else Commerce::FetchPriceForSkin(g_SkinView.selectedId,true);
        }
    }
}

static void RenderAchievementsStatusRow() {
    namespace R=AlterEgo::RefreshStatus;
    namespace U=AlterEgo::RefreshUI;
    const auto now=static_cast<int64_t>(std::time(nullptr));
    const auto resetEpoch=std::chrono::duration_cast<std::chrono::seconds>(CalcLastDailyReset(std::chrono::system_clock::now()).time_since_epoch()).count();
    const auto status=g_Achievements.ReadStatus(GetEffectiveAccountName(),now,resetEpoch);
    R::Aggregate required;required.Add(status.account,now);
    auto primary=required.Status();
    if(primary==R::Kind::Ready&&std::chrono::steady_clock::now()<status.successUntil)primary=R::Kind::Complete;
    const auto kind=R::IndependentActivity(primary,status.names.phase==R::Phase::Working||status.groups.phase==R::Phase::Working||
        status.eventWorking,status.definitionsWorking||status.pinnedDefinitionsPending);
    const auto label=R::ActivityLabel(kind,now,required.retryAt);
    const auto activityProvider=[&]{
        auto rows=R::ActivityRows(required,now,kind==R::Kind::Ready);
        rows.push_back(R::ScopeActivityRow("Account progress",status.account,now));
        rows.push_back(R::ScopeActivityRow("Name index",status.names,now));
        rows.push_back(R::ScopeActivityRow("Group/category catalog",status.groups,now));
        rows.push_back(R::AggregateActivityRow("Selected category definitions",g_Achievements.InspectDefinitions(g_AchView.selectedCatId,now),now));
        rows.push_back(R::AggregateActivityRow("Pinned definitions",g_Achievements.InspectDefinitions(0,now,true),now));
        rows.push_back(R::ScopeActivityRow("Wiki special event",status.event,now));
        return rows;
    };
    const auto freshnessProvider=[&]{
        R::DisplayRows rows{R::ScopeRow("Achievement progress",status.account,now),R::ScopeRow("Verified name index",status.names,now),
            R::ScopeRow("Achievement categories",status.groups,now),R::ScopeRow("Wiki special event",status.event,now)};
        if(status.groupsAvailable&&!status.groups.success)rows.push_back({"Category coverage","Partial or unverified",R::Tone::Warning});
        rows.push_back(R::GroupRow("Selected category definitions",g_Achievements.InspectDefinitions(g_AchView.selectedCatId,now),now));
        rows.push_back(R::GroupRow("Pinned definitions",g_Achievements.InspectDefinitions(0,now,true),now));
        return rows;
    };
    if(U::Row("achievements",required,"achievement progress",U::StatusState(kind),{},false,nullptr,label.c_str(),false,now,
        nullptr,nullptr,nullptr,false,nullptr,{},U::LazyRows::From(freshnessProvider),U::LazyRows::From(activityProvider))){
        g_Achievements.ManualRefresh(GetEffectiveAccountName,g_AchView.selectedCatId);
    }
}


static void PollAchievementCachePersistence() {
    g_Achievements.PollPersistence(GetAchievementCacheAccount());
}

// --- Main Render ---

// The shortcut is an independent demand consumer, not a separate timer or
// comparison engine. Use the same verified activity/address and full summary
// admission as the Characters page, regardless of browsing account or tab.
static void PollActiveLoadoutShortcut(bool gameplay,const std::optional<AlterEgo::CharacterIdentity::Address>& address){
    using namespace AlterEgo;
    if(Background::Workers().Stopping())return;
    namespace A=CharacterActivity;
    namespace S=CharacterScopes;
    namespace L=LoadoutAlert;
    static std::optional<CharacterIdentity::Address> previousAddress;
    static CharacterLoadout::Choice previousChoice;
    static uint64_t previousLibrary=0;
    static bool lastAlert=false;
    const auto reset=[&]{
        previousAddress.reset();lastAlert=false;
        UpdateMainShortcut(g_ShowQAIcon,false);
    };
    if(!g_ShowQAIcon||!g_LoadoutAlertEnabled||!gameplay||!address||
        GW2API::GetAccountStatus()!=AccountStatus::Ready||A::ActiveKey()!=A::Key{address->account,address->name}){
        reset();return;
    }
    const auto access=NativeAccounts::InspectCharacterAccess(address->account,address->name);
    if(!access.linked||!access.verified||!access.characters||!access.builds||
       access.generation!=address->credentialGeneration){reset();return;}
    const auto choice=NativeAccounts::ExpectedLoadout(address->Reference());
    if(choice.mode==CharacterLoadout::Mode::None||GW2API::GetSavedBuilds().empty()){reset();return;}
    const auto library=GW2API::GetBuildLibraryRevision();
    const bool same=previousAddress&&CharacterIdentity::SameAddress(*previousAddress,*address)&&
        choice==previousChoice&&library==previousLibrary;
    previousAddress=address;previousChoice=choice;previousLibrary=library;
    const auto snapshot=GW2API::GetCharacters();
    const Character* ch=nullptr;
    for(const auto& row:*snapshot)if(row.account_name==address->account&&row.name==address->name){
        const auto rowAddress=CharacterAddressFor(row);
        if(rowAddress&&CharacterIdentity::SameAddress(*rowAddress,*address))ch=&row;
        break;
    }
    const S::Stamps stamps=ch?ch->scope_stamps:S::Stamps{};
    const bool automatic=AutoRefreshPolicy::Enabled(AutoRefreshPolicy::Dataset::Characters);
    // Ordinary due predicate/worker admission apply 10-minute cadence, retries,
    // specialization debounce, permission gates and opportunistic cached peers.
    if(automatic)if(const auto due=DueCharacterAddress(address->account,address->name,stamps,S::All))
        GW2API::RequestCharacterActivityRefreshAddresses({*due},S::All);
    bool fresh=false;
    if(ch){
        std::lock_guard<std::mutex> lock(A::Mutex());
        fresh=S::Fresh(A::State(),{address->account,address->name},stamps,
            S::Compare&S::Permitted(access.characters,access.builds,access.inventories),
            A::Now(),g_AutoRefreshOnSpecialization);
    }
    auto observation=automatic&&!fresh?L::Observation::Awaiting:L::Observation::Unavailable;
    if(ch&&fresh){
        const int bi=GetActiveBuildIndex(*ch);
        // The view can display fallback tabs; the shortcut must not claim
        // differences against a fallback that is not the actual active tab.
        const bool verifiedBuild=bi>=0&&bi<static_cast<int>(ch->build_tabs.size())&&
            (ch->build_tabs[bi].is_active||(ch->active_build_tab>0&&ch->build_tabs[bi].tab==ch->active_build_tab));
        if(verifiedBuild&&ch->active_equipment_tab>0){
            const auto& match=GetLoggedInSavedBuildMatch(*ch);
            if(match.show&&!match.id.empty()){
                const bool different=access.inventories?match.evidence.differences>0:match.evidence.buildDifferences>0;
                observation=different?L::Observation::Difference:match.full?L::Observation::Match:L::Observation::Unverified;
            }
        }
    }
    lastAlert=L::Next(lastAlert,same,observation);
    UpdateMainShortcut(true,lastAlert);
}

// Local gameplay observations run while the addon window is hidden. The
// Nexus gameplay flag avoids treating an old identity as active at selection.
static void ObserveCharacterActivity(){
    if(AlterEgo::Background::Workers().Stopping())return;
    namespace A=AlterEgo::CharacterActivity;
    static auto last=std::chrono::steady_clock::time_point{};
    const auto now=std::chrono::steady_clock::now();
    if(now-last<std::chrono::seconds(1))return;
    last=now;
    // Existing one-second owner cadence, independent of window visibility.
    AlterEgo::Background::Workers().ReapCompleted();
    const auto* nexus=APIDefs?static_cast<const NexusLinkData_t*>(APIDefs->DataLink_Get(DL_NEXUS_LINK)):nullptr;
    if(!nexus){PollActiveLoadoutShortcut(false,std::nullopt);return;} // no reliable gameplay signal
    const auto* identity=static_cast<const MumbleIdentity*>(APIDefs->DataLink_Get(DL_MUMBLE_LINK_IDENTITY));
    std::string name;uint32_t spec=0;
    if(identity){
        char buf[20]={};memcpy(buf,identity->Name,19);name=buf;spec=identity->Specialization;
        for(unsigned char c:name)if(c!=' '&&c!='-'&&!isalpha(c)&&c<0x80){name.clear();break;}
    }
    if(nexus->IsGameplay&&!name.empty())AlterEgo::GW2API::SetCurrentAccountFromCharacter(name);
    const auto address=AlterEgo::NativeAccounts::ResolveObservedCharacter(name);
    {
        std::lock_guard<std::mutex> lock(A::Mutex());
        A::State().ObserveBound(address,spec,nexus->IsGameplay,A::Now());
    }
    const auto active=A::ActiveKey();
    // The live identity remains useful without an API key, but unverified
    // ownership must never create account-scoped login history.
    static auto lastIdentity=std::chrono::steady_clock::time_point{};
    if(nexus->IsGameplay&&!name.empty()){
        if(g_CurrentCharName!=name){g_CurrentCharName=name;g_LiveSpecialization=spec;}
        else if(spec)g_LiveSpecialization=spec;
        lastIdentity=now;
    }else if(active.first.empty()&&now-lastIdentity>=std::chrono::seconds(12)){
        g_CurrentCharName.clear();g_LiveSpecialization=0;
    }
    MigrateLegacyLoginHistory();
    SyncLoginHistory();
    SaveCharacterActivity();
    PollActiveLoadoutShortcut(nexus->IsGameplay,address);
}
static std::optional<AlterEgo::CharacterIdentity::Address> DueCharacterAddress(const std::string& account,const std::string& name,const AlterEgo::CharacterScopes::Stamps& stamps,AlterEgo::CharacterScopes::Mask demand){
    namespace A=AlterEgo::CharacterActivity;
    namespace S=AlterEgo::CharacterScopes;
    if(AlterEgo::Background::Workers().Stopping()||account.empty()||name.empty()||!AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::Characters)||
       AlterEgo::GW2API::GetAccountStatus()!=AlterEgo::AccountStatus::Ready||
       AlterEgo::GW2API::GetFetchStatus()==AlterEgo::FetchStatus::InProgress)return std::nullopt;
    const auto access=AlterEgo::NativeAccounts::InspectCharacterAccess(account,name);
    if(!access.linked||!access.verified||AlterEgo::NativeAccounts::VerifiedAccountForCharacter(name)!=account)return std::nullopt;
    const auto address=AlterEgo::NativeAccounts::ResolveCharacterAddress(account,name);
    if(!address)return std::nullopt;
    std::lock_guard<std::mutex> lock(A::Mutex());
    if(!S::Due(A::State(),{account,name},stamps,demand&S::Permitted(access.characters,access.builds,access.inventories),
        A::Now(),g_AutoRefreshOnSpecialization))return std::nullopt;
    return address;
}

using AlterEgo::UI::TabDropdownState;
using AlterEgo::UI::HandleTabDropdown;
using AlterEgo::UI::TabDropdownMenuHovered;
using AlterEgo::UI::FinishTabDropdown;
using AlterEgo::UI::SyncTabDropdownOpen;

// Runtime navigation adapters. Each capture/restore and action continues
// to use the existing page owners; the history and input module sees only
// typed snapshots and scoped synchronous callbacks.
static AlterEgo::EditorLifecycle::PendingNavigation g_EditorNavigation;
static AlterEgo::EditorLifecycle::PendingEditorAction g_EditorSwitch;
static bool g_AccountFallbackNavigation=false;
static NavigationSnapshot CaptureNavigation() {
    NavigationSnapshot s;
    s.page=g_MainTab;s.account=g_SelectedAccountFilter;
    switch(s.page) {
        case 0: {
            s.character=g_SelectedCharacter;
            s.sub=g_SelectedTab;s.buildTab=g_CharacterDetail.buildTab;s.equipTab=g_CharacterDetail.equipmentTab;
            s.search=g_CharSearchBuf;break; // Character ordering is a global preference, not history.
        }
        case 1: CaptureLibraryNavigation(s); break;

        case 2:s.sub=g_SkinView.activeTab;s.record=g_SkinView.selectedId;
            if(s.sub==0){
                s.search=g_SkinView.search;s.skins=g_SkinView.browserFilters;
                s.first=g_SkinView.showOwned;s.other=g_SkinView.showUnowned;s.view=g_SkinView.viewMode;
            }else{
                s.search=g_SkinView.shopQuery;s.skins=g_SkinView.shopFilters;
                s.category=g_SkinView.shopSource;s.sort=g_SkinView.shopMaxGold;s.purchases=g_SkinView.shopPurchases;
            }
            break;
        case 4:s.id=g_AchView.selectedGroupId;s.record=g_AchView.selectedCatId;s.achievement=g_NavAchievementId;
            s.search=g_AchView.search;s.first=g_AchView.hideEmptyCats;s.other=g_AchView.hideCompletedCats;s.sort=int(g_AchView.detailFilters);break;
        case 7:s.inventory=AlterEgo::NativeAccounts::CaptureInventoryNavigation();s.record=s.inventory.item;s.kind=s.inventory.currency?"currency":"item";s.second=s.inventory.group;break;
        case 5:s.character=g_CompareView.selection;s.manual=g_CompareView.manual;
            if(s.manual)s.second=g_CompareView.savedId;
            s.comparePrevious=g_CompareView.previousSelection;s.buildTab=g_CompareView.buildTab;s.equipTab=g_CompareView.equipmentTab;
            s.first=g_CompareView.showMatches;s.other=g_CompareView.exactItems;break;
    }
    return s;
}

static bool NavigationBlocked(){
    return EditorNavigationSaving()||
        g_EditorNavigation.destination.Valid()||
        ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel)||
        ImGui::GetIO().WantTextInput;
}

static void ApplyAccountScope(const std::string& account){
    if(g_SelectedAccountFilter==account)return;
    g_StartupFeatureIntent.reset();
    g_SelectedAccountFilter=account;
    if(!account.empty()){
        Skinventory::OwnedSkins::SetAccountName(GetEffectiveAccountName());
        g_ClearsNeedRequery=true;g_VaultNeedRequery=true;g_Achievements.progress.needRequery=true;
    }
}
static void RestoreNavigation(const NavigationSnapshot& s){
    ApplyAccountScope(s.account);
    switch(s.page){
        case 0:{
            // Preserve the current global sort and direction, including Custom.
            g_SelectedCharacter=s.character;ResolveSelection(g_SelectedCharacter);RebuildCharDisplayOrder();
            g_DetailsFetched=false;
            g_CharacterDetail.buildTab=s.buildTab;g_CharacterDetail.equipmentTab=s.equipTab;
            snprintf(g_CharSearchBuf,sizeof(g_CharSearchBuf),"%s",s.search.c_str());break;
        }
        case 1: RestoreLibraryNavigation(s); break;

        case 2:g_SkinView.selectedId=s.record;
            if(s.sub==0){
                g_SkinView.browserFilters=s.skins;g_SkinView.showOwned=s.first;g_SkinView.showUnowned=s.other;g_SkinView.viewMode=Skinventory::Browser::NormalizeMode(s.view);
                snprintf(g_SkinView.search,sizeof(g_SkinView.search),"%s",s.search.c_str());
            }else{
                g_SkinView.shopQuery=s.search;g_SkinView.shopFilters=s.skins;
                g_SkinView.shopSource=s.category;g_SkinView.shopMaxGold=s.sort;g_SkinView.shopPurchases=s.purchases;
                g_SkinView.shopFilterDirty=true;
            }
            g_SkinView.scrollToSkin=s.sub==0&&s.record!=0;break;
        case 4:{
            const bool changed=g_AchView.selectedCatId!=s.record;
            g_AchView.selectedCatId=s.record;g_AchView.selectedGroupId=s.id;g_NavAchievementId=s.achievement;
            g_AchView.hideEmptyCats=s.first;g_AchView.hideCompletedCats=s.other;
            g_AchView.detailFilters=unsigned(s.sort)&AlterEgo::AchievementPresentation::AllFilters;
            snprintf(g_AchView.search,sizeof(g_AchView.search),"%s",s.search.c_str());
            if(s.achievement){g_AchView.expandedInList.insert(s.achievement);g_AchView.navigateToId=s.achievement;}
            else g_AchView.navigateToId=0;
            if(changed&&s.record)FetchAchCategoryDefs(s.record,true);
            break;
        }
        case 7:AlterEgo::NativeAccounts::RestoreInventoryNavigation(s.inventory);break;
        case 5:g_CompareView.selection=s.character;ResolveSelection(g_CompareView.selection);g_CompareView.savedId=s.second;
            g_CompareView.manual=s.manual;g_CompareView.previousSelection=s.comparePrevious;ResolveSelection(g_CompareView.previousSelection);
            g_CompareView.buildTab=s.buildTab;g_CompareView.equipmentTab=s.equipTab;
            g_CompareView.showMatches=s.first;g_CompareView.exactItems=s.other;break;
    }
}
static void BeginNavigationFrame(){
    if(g_NavigationView.restore&&g_NavigationView.restore->page==2){
        g_SkinView.switchToBrowser=g_NavigationView.restore->sub==0;
        g_SkinView.switchToShopping=g_NavigationView.restore->sub==1;
    }
}
static void MoveNavigation(int direction){
    if(MoveNavigationHistory(g_NavigationView,direction,RestoreNavigation)){
        g_SwitchToLibrary=false;g_SwitchToCompare=false;g_SwitchToSkinventory=false;g_SwitchToInventory=false;
    }
}
static const AlterEgo::SavedBuild* NavigationSavedBuild(const std::string& id){
    for(const auto& build:AlterEgo::GW2API::GetSavedBuilds())if(build.id==id)return &build;
    return nullptr;
}
static bool NavigationTargetAvailable(const AlterEgo::EditorLifecycle::NavigationIntent& intent){
    using Target=AlterEgo::EditorLifecycle::NavigationTarget;
    if(!intent.Valid())return false;
    if(intent.target==Target::EditorSwitch)return g_EditorSwitch.Available();
    if(intent.target==Target::Account){
        if(intent.id.empty())return true;
        const auto accounts=AlterEgo::NativeAccounts::LinkedAccountIds();
        return std::find(accounts.begin(),accounts.end(),intent.id)!=accounts.end();
    }
    if(intent.target==Target::LibraryRecord){
        return LibraryRecordExists(intent.collection,intent.kind,intent.id);

    }
    if(intent.target==Target::Compare&&!intent.id.empty()&&!NavigationSavedBuild(intent.id))return false;
    if(intent.target==Target::Character||intent.target==Target::Compare){
        if(intent.character.Empty())return intent.target==Target::Compare;
        auto selected=intent.character;
        if(ResolveSelection(selected))return true;
        const auto roster=AlterEgo::GW2API::GetCharacters();
        return std::any_of(roster->begin(),roster->end(),[&](const auto& ch){return MatchesSelection(selected,ch);});
    }
    if(intent.target==Target::Skin||intent.target==Target::Achievement)
        return !AlterEgo::GW2API::IsMultiAccount()||!g_SelectedAccountFilter.empty();
    return true;
}
static void ApplyUserNavigation(const AlterEgo::EditorLifecycle::NavigationIntent& intent){
    using Target=AlterEgo::EditorLifecycle::NavigationTarget;
    using AlterEgo::Startup::Domain;
    // Keep the exact destination without consulting partially initialized
    // projections. Replay only in the destination page and credential scope.
    if(intent.target==Target::Skin||intent.target==Target::Achievement){
        const bool skin=intent.target==Target::Skin;
        const auto domain=skin?Domain::Skinventory:Domain::Achievements;
        if(!g_Startup.Available(domain)){
            MarkNavigation();const int page=skin?2:4;g_NavigationView.pageRequest=page;
            g_StartupFeatureIntent=StartupFeatureIntent{intent,GetEffectiveAccountName(),AlterEgo::NativeAccounts::SelectionRevision().credentials,page,false};
            return;
        }
    }
    g_StartupFeatureIntent.reset();
    switch(intent.target){
    case Target::EditorSwitch:{
        if(!g_EditorSwitch.Run()&&APIDefs)APIDefs->GUI_SendAlert("Editor target is no longer available.");
        return;
    }
    case Target::Account:
        ApplyAccountScope(intent.id);
        if(intent.id.empty()&&((g_MainTab>=2&&g_MainTab<=4)||g_MainTab==6)){
            g_ForceCharactersTab=true;g_AccountFallbackNavigation=true;
        }
        return;
    case Target::InventorySearch:
        if(g_MainTab!=7)MarkNavigation();
        g_NavigationView.pageRequest=7;
        AlterEgo::NativeAccounts::RequestInventorySearchFocus();return;
    case Target::InventoryItem:
        MarkNavigation();ApplyAccountScope(AlterEgo::NativeAccounts::RevealAccount(intent.record,g_SelectedAccountFilter));
        AlterEgo::NativeAccounts::RevealItem(intent.record);g_SwitchToInventory=true;return;
    case Target::Skin:
        MarkNavigation();g_SkinView.selectedId=intent.record;RevealSkinInBrowser(g_SkinView,intent.record);
        g_SkinView.switchToBrowser=true;g_SkinView.scrollToSkin=true;g_SwitchToSkinventory=true;
        if(const auto skin=Skinventory::SkinCache::GetSkin(intent.record))
            Skinventory::WikiImage::RequestImage(intent.record,skin->name,skin->weight_class);
        Skinventory::Commerce::FetchPriceForSkin(intent.record);return;
    case Target::Achievement:
        ApplyAchievementNavigation(CaptureAchFrame(),intent.record);return;
    case Target::LibraryRecord:
        OpenLibraryRecord(intent.collection,intent.kind,intent.id);

        NavigateToLibraryCollection(intent.collection);return;
    case Target::Character:
        g_SelectedCharacter=intent.character;ResolveSelection(g_SelectedCharacter);
        g_CharSearchBuf[0]=0;g_DetailsFetched=false;g_CharacterDetail.buildTab=-1;g_CharacterDetail.equipmentTab=0;
        MarkNavigation();g_ForceCharactersTab=true;return;
    case Target::Compare:
        if(const auto* build=NavigationSavedBuild(intent.id)){
            Browse().selectedId=build->id;ActivateSavedBuildCompare(*build);
        }else{
            g_CompareView.manual=false;g_CompareView.savedId.clear();g_CompareView.buildTab=-1;g_CompareView.equipmentTab=0;
            MarkNavigation();g_SwitchToCompare=true;
        }
        if(!intent.character.Empty()){
            g_CompareView.selection=intent.character;ResolveSelection(g_CompareView.selection);
            g_CompareView.previousSelection=g_CompareView.selection;
        }
        return;
    default:break;
    }
    if(intent.history){MoveNavigation(intent.history);return;}
    if(intent.page<0)return;
    if(intent.page==1&&intent.collection>=0)NavigateToLibraryCollection(intent.collection);
    else{
        if(intent.page==7&&intent.inventoryPresentation>=0){
            auto prefs=AlterEgo::NativeAccounts::GetInventoryPreferences();prefs.presentation=intent.inventoryPresentation;
            AlterEgo::NativeAccounts::SetInventoryPreferences(prefs);SaveSettings();
        }
        MarkNavigation();g_NavigationView.pageRequest=intent.page;
    }
}
bool RequestUserNavigation(AlterEgo::EditorLifecycle::NavigationIntent intent){
    using Target=AlterEgo::EditorLifecycle::NavigationTarget;
    if(intent.target==Target::Account&&intent.id==g_SelectedAccountFilter)return false;
    if(intent.target==Target::Page&&intent.page==g_MainTab&&(!intent.history)&&
        (intent.collection<0||intent.collection==Browse().collection)&&
        (intent.inventoryPresentation<0||intent.inventoryPresentation==AlterEgo::NativeAccounts::GetInventoryPreferences().presentation))return false;
    if(EditorNavigationSaving()){if(APIDefs)APIDefs->GUI_SendAlert("An editor operation is pending. Finish or cancel it before switching.");return false;}
    if(ImGui::GetTopMostPopupModal()||g_EditorNavigation.destination.Valid()||!NavigationTargetAvailable(intent))return false;
    if(LibraryDraftOpen()){
        if(!g_EditorNavigation.Queue(intent,false))return false;
        g_WindowVisible=true;return true;
    }
    ApplyUserNavigation(intent);return true;
}
bool RequestLibraryEditorSwitch(std::function<bool()> available,std::function<void()> open,
    AlterEgo::EditorLifecycle::EditorSwitchScope scope){
    if(g_EditorNavigation.destination.Valid())return false;
    g_EditorSwitch={std::move(available),std::move(open),std::move(scope)};
    if(RequestUserNavigation(NavigationIntent::SwitchEditor()))return true;
    g_EditorSwitch={};return false;
}
static void ReplayStartupFeatureIntent(int page){
    if(!g_StartupFeatureIntent||g_StartupFeatureIntent->page!=page)return;
    auto& pending=*g_StartupFeatureIntent;pending.visited=true;
    if(pending.account!=GetEffectiveAccountName()||pending.credentials!=AlterEgo::NativeAccounts::SelectionRevision().credentials){g_StartupFeatureIntent.reset();return;}
    const auto domain=page==2?AlterEgo::Startup::Domain::Skinventory:AlterEgo::Startup::Domain::Achievements;
    if(!g_Startup.Available(domain))return;
    const auto intent=pending.intent;g_StartupFeatureIntent.reset();
    if(NavigationTargetAvailable(intent)&&!LibraryDraftOpen())ApplyUserNavigation(intent);
}
static void RenderEditorNavigationConfirmation(){
    if(!g_EditorNavigation.destination.Valid())return;
    bool keepEditing=false;
    const bool requested=g_EditorNavigation.TakeRequest();
    const bool childOnly=g_EditorNavigation.destination.target==AlterEgo::EditorLifecycle::NavigationTarget::EditorSwitch&&
        g_EditorSwitch.scope.ChildOnly();
    const bool dirty=childOnly?g_EditorSwitch.scope.dirty():NavigationDraftDirty();
    if(AlterEgo::UI::DiscardRequested("Leave editor?##ae_navigation",requested,dirty,EditorNavigationSaving(),
        childOnly?"Unsaved reference changes will be lost. The parent Loadout draft will be retained.":
        "Unsaved changes in the current editor and its nested drafts will be lost.",&keepEditing)){
        if(!NavigationTargetAvailable(g_EditorNavigation.destination)){
            g_EditorNavigation.Clear();
            if(APIDefs)APIDefs->GUI_SendAlert("Navigation target is no longer available. Draft retained.");
        }else if(childOnly?g_EditorSwitch.scope.discard():DiscardNavigationDrafts())ApplyUserNavigation(g_EditorNavigation.TakeDestination());
        else g_EditorNavigation.Clear();
    }else if(keepEditing||EditorNavigationSaving())g_EditorNavigation.Clear();
    if(!g_EditorNavigation.destination.Valid())g_EditorSwitch={};
}

// Read-only projection of the current roster and existing cached scopes.
// The Statistics view keeps only compact derived data, not source snapshots.
struct StatisticsStatusSample {
    AlterEgo::RefreshStatus::Aggregate aggregate,accountCoverage,storageCoverage,characterCoverage;
    std::vector<AlterEgo::CharacterIdentity::Address> refresh,automatic;
    std::vector<AlterEgo::NativeAccounts::InventorySource::Account> accountRefresh;
    bool recentCompletion=false;
};
// Time is in scheduler seconds, not frames. Read-model publications and
// admission/policy changes invalidate immediately; intermediate worker
// progress is sampled at the next second if no other key changes.
struct StatisticsPageState {
    AlterEgo::StatisticsView::PageEditor mosaic;
    AlterEgo::Statistics::VisitProjection<AlterEgo::StatisticsView::Prepared> data;
    AlterEgo::Statistics::VisitKeyMemo<AlterEgo::NativeAccounts::InventorySource::ReadModel> visitKey;
    std::vector<AlterEgo::RefreshStatus::Receipt> receipts;
    // Only the live freshness footer uses this index. It never invalidates
    // the displayed visit projection or owns a character source snapshot.
    std::weak_ptr<const std::vector<AlterEgo::Character>> statusSource;
    std::map<AlterEgo::CharacterOrder::Key,size_t> statusIndex;
    std::weak_ptr<const AlterEgo::NativeAccounts::InventorySource::ReadModel> statusInventory;
    AlterEgo::RefreshStatus::SampleCache<AlterEgo::Statistics::FooterKey,StatisticsStatusSample> footer;
    void Reset(){mosaic.Leave();data.Reset();visitKey.Reset();receipts.clear();statusSource.reset();statusIndex.clear();statusInventory.reset();footer.Reset();}
};
static StatisticsPageState g_StatisticsPage;
static AlterEgo::Navigation::VisiblePageVisit g_MainPageVisit;
static void RecordStatisticsSave(bool success){g_StatisticsPage.mosaic.ObserveSave(g_StatisticsLayout,success);}
static void RecordStatisticsLoad(){g_StatisticsPage.mosaic.Leave();g_StatisticsPage.mosaic.ObserveLoaded(g_StatisticsLayout);}
static void ShutdownStatisticsPage(){g_StatisticsPage.mosaic.Shutdown();g_StatisticsPage.Reset();g_MainPageVisit.EndFrame(false);ResetCompletionMeasurements();AlterEgo::NativeAccounts::ResetInventoryPresentation();}
static void RenderStatisticsRosterContext(){
    AlterEgo::RefreshStatus::Receipt receipt;
    RenderCharacterRosterContextImpl(&receipt);
    if(receipt)g_StatisticsPage.receipts.push_back(std::move(receipt));
}
static AlterEgo::StatisticsView::Prepared PrepareStatistics(
    const std::vector<AlterEgo::Character>& snapshotRows,
    const std::shared_ptr<const AlterEgo::NativeAccounts::InventorySource::ReadModel>& inventory,
    int64_t now){
    namespace S=AlterEgo::CharacterScopes;
    namespace C=AlterEgo::CharacterCalendar;
    namespace R=AlterEgo::Statistics;
    using namespace AlterEgo;
    const auto* snapshot=&snapshotRows;
    const auto& accounts=inventory->accounts;
    const auto today=C::LocalToday();
    R::Projection projection;
    projection.all=g_SelectedAccountFilter.empty()&&GW2API::IsMultiAccount();
    auto& rows=projection.rows;auto& accountRows=projection.accounts;
    std::map<CharacterOrder::Key,const Character*> cache;
    for(const auto& ch:*snapshot)cache.emplace(CharacterOrder::Key{ch.account_name,ch.name},&ch);
    using InvKey=std::pair<std::string,std::string>;
    struct BagEvidence {
        R::SlotEvidence containers;
        std::map<uint32_t,std::optional<uint32_t>> equipped;
        std::map<uint32_t,R::SlotEvidence> contents;
    };
    std::map<InvKey,BagEvidence> bags;
    std::map<InvKey,R::SlotEvidence> accountStorage;
    std::map<std::string,std::map<uint32_t,int64_t>> armory;
    for(const auto& bag:inventory->inventory.bags){
        auto& evidence=bags[{bag.account,bag.character}];
        evidence.containers.Add(bag.container.position,!bag.container.item);
        if(bag.container.item)evidence.equipped.emplace(bag.container.position,bag.container.capacity);
    }
    const auto recordSlots=[&](const auto& source){
        for(const auto& raw:source){
            const auto& slot=raw.slot;
            if(NativeInventory::EquippedBagObservation(slot)||NativeInventory::InstalledObservation(slot))continue;
            if(slot.character.empty()){
                if(slot.scope=="Bank"||slot.scope=="Shared inventory"){
                    auto& evidence=accountStorage[{slot.account,slot.scope}];
                    const auto position=NativeInventory::PositionIndex(slot.position);
                    if(position)evidence.Add(*position,slot.id==0);else evidence.valid=false;
                }else if(slot.scope=="Legendary Armory"&&slot.id&&slot.count>0)
                    armory[slot.account].emplace(slot.id,slot.count);
            }
            if(slot.scope!="Bags")continue;
            auto& evidence=bags[{slot.account,slot.character}];
            const auto position=NativeInventory::DecodePhysicalPosition(slot);
            if(!position){evidence.containers.valid=false;continue;}
            evidence.contents[position->first-1].Add(position->second-1,slot.id==0);
        }
    };
    recordSlots(inventory->inventory.rows);recordSlots(inventory->inventory.nonStock);
    for(const auto& account:accounts){
        if(!g_SelectedAccountFilter.empty()&&account.id!=g_SelectedAccountFilter)continue;
        if(inventory->blockedCredentials.count(account.id))continue;
        const auto roster=inventory->inventory.rosters.find(account.id);
        R::AccountRow profile;profile.id=account.id;profile.label=account.label.empty()?account.name:account.label;
        profile.rosterKnown=roster!=inventory->inventory.rosters.end();
        {
            const auto facts=inventory->inventory.accountFacts.find(account.id);
            if(facts!=inventory->inventory.accountFacts.end())for(const auto& [field,value]:facts->second){
                const auto stamp=value.observedUs/1000000;
                if(stamp>0&&stamp<=now)profile.facts.emplace(field,R::AccountValue{stamp,value.number,value.text});
            }
            for(const char* scope:{"Bank","Shared inventory","Legendary Armory"}){
                const auto state=inventory->scopes.find({account.id,scope,{}});
                if(state==inventory->scopes.end()||state->second.success<=0||state->second.success>now)continue;
                const auto stamp=state->second.success;
                if(std::string(scope)=="Legendary Armory"){
                    const auto entries=armory.find(account.id);
                    int64_t types=0,copies=0;bool valid=true;
                    if(entries!=armory.end())for(const auto& [id,count]:entries->second){
                        if(count>INT64_MAX-copies){valid=false;break;}++types;copies+=count;
                    }
                    if(valid){profile.armoryTypes=types;profile.armoryCopies=copies;profile.armoryStamp=stamp;}
                    continue;
                }
                const auto slots=accountStorage.find({account.id,scope});
                const auto counts=slots==accountStorage.end()?std::make_pair(int64_t(0),int64_t(0)):slots->second.Counts();
                if(std::string(scope)=="Bank"){profile.bank=counts.first;profile.bankFree=counts.second;profile.bankStamp=stamp;
                    if(profile.bank>=0&&profile.bank%NativeInventory::BankSlotsPerTab==0)profile.bankTabs=profile.bank/NativeInventory::BankSlotsPerTab;}
                else {profile.shared=counts.first;profile.sharedFree=counts.second;profile.sharedStamp=stamp;}
            }
        }
        accountRows.push_back(std::move(profile));
        if(roster==inventory->inventory.rosters.end()){++projection.unknownAccounts;continue;}
        const auto accountBindings=inventory->bindings.find(account.id);
        static const CharacterIdentity::Bindings noBindings;
        const auto& bindings=accountBindings==inventory->bindings.end()?noBindings:accountBindings->second;
        for(const auto& name:roster->second){
            R::Row row;row.account=account.id;row.label=account.label.empty()?account.name:account.label;row.name=name;
            S::Stamps stamps{};
            const auto binding=bindings.find(name);
            if(binding!=bindings.end()){
                row.id=binding->second.id;
                const auto found=cache.find({account.id,name});
                if(found!=cache.end()){
                    const auto& ch=*found->second;
                    const auto evidence=CharacterIdentity::Normalize({ch.created,ch.profession,ch.race});
                    if(evidence&&*evidence==binding->second.evidence){
                        const auto core=ch.scope_stamps[S::Index(S::Core)],craft=ch.scope_stamps[S::Index(S::Crafting)];
                        if(core>0&&core<=now){
                            row.coreStamp=core;row.created=ch.created;row.profession=ch.profession;row.race=ch.race;row.gender=ch.gender;row.level=ch.level;
                            row.seconds=ch.age>=0?ch.age:-1;row.deaths=ch.deaths>=0?ch.deaths:-1;row.birthday=C::Evaluate(C::Parse(ch.created),today);
                        }
                        for(auto scope:S::Ordered){
                            const auto stamp=ch.scope_stamps[S::Index(scope)];
                            if(stamp>0&&stamp<=now)stamps[S::Index(scope)]=stamp;
                        }
                        if(stamps[S::Index(S::Builds)]>0)row.capacity.buildTabs=static_cast<int64_t>(ch.build_tabs.size());
                        if(stamps[S::Index(S::Tabs)]>0)row.capacity.equipmentTabs=static_cast<int64_t>(ch.equipment_tab_names.size());
                        if(craft>0&&craft<=now&&ch.crafting_cached){
                            row.craftStamp=craft;
                            for(size_t i=0;i<ch.crafting.size();++i)if(!ch.crafting[i].empty())row.crafts.push_back({ch.crafting[i],i<ch.crafting_levels.size()?ch.crafting_levels[i]:-1,i<ch.crafting_active.size()?std::optional<bool>(ch.crafting_active[i]):std::nullopt});
                        }
                        const auto login=CharacterLastLogin(ch);if(login>0&&login<=now)row.login=login;
                    }
                }
            }
            if(binding!=bindings.end()){
                const auto state=inventory->scopes.find({account.id,"Bags",name});
                const auto b=bags.find({account.id,name});
                if(CharacterIdentity::AdmittedBinding(bindings,name,binding->second)&&
                   state!=inventory->scopes.end()&&state->second.success>0&&state->second.success<=now&&b!=bags.end()){
                    const auto& evidence=b->second;
                    const auto [count,empty]=evidence.containers.Counts();
                    if(count>=0){
                        row.capacity.bagSlots=count;row.capacity.equippedBags=count-empty;
                        int64_t total=0,free=0;bool complete=true;
                        for(const auto& [position,capacity]:evidence.equipped){
                            const auto contents=evidence.contents.find(position);
                            if(contents==evidence.contents.end()){
                                if(!capacity||*capacity!=0)complete=false;
                                continue;
                            }
                            const auto [slots,available]=contents->second.Counts(capacity);
                            if(slots<0){complete=false;break;}
                            total+=slots;free+=available;
                        }
                        for(const auto& [position,contents]:evidence.contents)
                            if(!evidence.equipped.count(position))complete=false;
                        if(complete){row.capacity.inventory=total;row.capacity.free=free;}
                    }
                }
            }
            rows.push_back(std::move(row));
        }
    }
    return StatisticsView::Prepare(std::move(projection));
}
static void RenderStatisticsPage(uint64_t visit){
    namespace S=AlterEgo::CharacterScopes;
    namespace R=AlterEgo::Statistics;
    using namespace AlterEgo;
    // Observe exact completion before acquiring the immutable publications.
    // Otherwise completion could race an earlier, obsolete source capture.
    bool refreshed=RefreshStatus::ConsumeUpdated(g_StatisticsPage.receipts);
    const auto snapshot=GW2API::GetCharacters();
    const auto inventory=NativeAccounts::InventorySource::Read();
    const auto& accounts=inventory->accounts;
    const auto now=CharacterActivity::Now();
    const auto roster=GW2API::InspectRosterRefresh();
    SyncCharacterRosterRefresh(roster,now);
    const auto& key=g_StatisticsPage.visitKey.Resolve(visit,g_SelectedAccountFilter,inventory);
    const bool scopeChanged=!g_StatisticsPage.data.Matches(key);
    if(scopeChanged){g_StatisticsPage.receipts.clear();g_StatisticsPage.footer.Reset();refreshed=false;}
    if(refreshed)g_StatisticsPage.footer.Reset();
    if(scopeChanged||refreshed)g_StatisticsPage.mosaic.ContentChanged(scopeChanged);
    auto& prepared=g_StatisticsPage.data.Ensure(key,refreshed,[&]{return PrepareStatistics(*snapshot,inventory,now);});
    // Freshness and request admission remain live; only displayed statistics
    // are frozen. Reindex just the live status source on publication, not every frame.
    if(g_StatisticsPage.statusSource.lock()!=snapshot){
        g_StatisticsPage.footer.Reset();
        auto& index=g_StatisticsPage.statusIndex;index.clear();
        for(size_t i=0;i<snapshot->size();++i){const auto& ch=(*snapshot)[i];index.emplace(CharacterOrder::Key{ch.account_name,ch.name},i);}
        g_StatisticsPage.statusSource=snapshot;
    }
    const auto currentCharacter=[&](const std::string& account,const std::string& name)->const Character*{
        const auto& index=g_StatisticsPage.statusIndex;
        const auto found=index.find({account,name});
        return found==index.end()?nullptr:&(*snapshot)[found->second];
    };
    namespace I=NativeAccounts::InventorySource;
    if(g_StatisticsPage.statusInventory.lock()!=inventory){
        g_StatisticsPage.footer.Reset();g_StatisticsPage.statusInventory=inventory;
    }
    const bool ready=GW2API::GetAccountStatus()==AccountStatus::Ready;
    const bool autoEnabled=AutoRefreshPolicy::Enabled(AutoRefreshPolicy::Dataset::Characters);
    const bool busy=GW2API::GetFetchStatus()==FetchStatus::InProgress||g_RosterNotice.fetching;
    const bool storageBusy=I::Busy();
    uint64_t activityRevision=0;
    {
        std::lock_guard<std::mutex> lock(CharacterActivity::Mutex());
        activityRevision=CharacterActivity::State().Revision();
    }
    const R::FooterKey statusKey{now,activityRevision,AutoRefreshPolicy::GetMask(),
        ready,AutoRefreshPolicy::Enabled(),busy,storageBusy,g_AutoRefreshOnSpecialization};
    const auto inspect=[&]{
        StatisticsStatusSample sample;
        const auto storageWork=I::ReadProgress(inventory->credentialEpoch);
        const auto storageInspection=[&](const I::Account& account,const std::string& scope,const std::string& name,bool qualified){
            const I::ScopeKey key{account.id,scope,name};
            // Use retained evidence from the same snapshot as the Statistics cards.
            const auto stored=inventory->scopes.find(key),live=storageWork.scopes.find(key);
            auto phase=storageWork.sharedWork.Get({inventory->credentialEpoch,key});
            if(phase==RefreshStatus::Phase::Idle)phase=storageWork.active&&*storageWork.active==key?RefreshStatus::Phase::Working:
                storageWork.pending&&*storageWork.pending==key?RefreshStatus::Phase::Queued:RefreshStatus::Phase::Idle;
            auto inspected=I::InspectPublishedScope(account.id,scope,name,stored!=inventory->scopes.end()?&stored->second:nullptr,
                live!=storageWork.scopes.end()?&live->second:nullptr,RefreshEngine::InventoryPermitted(account.permissions,scope),now,phase);
            if(!ready)inspected.access=RefreshStatus::Access::NoAPI;
            else if(!qualified){inspected.access=RefreshStatus::Access::Unverified;inspected.success=0;inspected.fresh=false;}
            sample.aggregate.Add(inspected,now);
            (scope==RefreshEngine::AccountProfile?sample.accountCoverage:sample.storageCoverage).Add(inspected,now);
        };
        for(const auto& account:accounts){
            if(!g_SelectedAccountFilter.empty()&&account.id!=g_SelectedAccountFilter)continue;
            const bool qualified=!inventory->blockedCredentials.count(account.id);
            if(qualified&&(account.permissions.count("account")||account.permissions.count("inventories")))
                sample.accountRefresh.push_back({account.id,account.name,account.label,account.permissions});
            for(const char* scope:{RefreshEngine::AccountProfile,"Bank","Shared inventory","Legendary Armory"})
                storageInspection(account,scope,{},qualified);
            const auto accountRoster=inventory->inventory.rosters.find(account.id);
            if(accountRoster==inventory->inventory.rosters.end()){
                RefreshStatus::Scope missing;missing.automatic=autoEnabled;
                missing.access=!ready?RefreshStatus::Access::NoAPI:!account.permissions.count("characters")?RefreshStatus::Access::Denied:RefreshStatus::Access::Unverified;
                sample.aggregate.Add(missing,now);sample.characterCoverage.Add(missing,now);
                continue;
            }
            const auto accountBindings=inventory->bindings.find(account.id);
            static const CharacterIdentity::Bindings noBindings;
            const auto& bindings=accountBindings==inventory->bindings.end()?noBindings:accountBindings->second;
            for(const auto& name:accountRoster->second){
                S::Stamps stamps{};
                const auto binding=bindings.find(name);
                const bool bound=qualified&&binding!=bindings.end();
                if(bound){
                    if(account.permissions.count("characters"))sample.refresh.push_back({account.id,name,binding->second,inventory->credentialEpoch});
                    if(const auto* ch=currentCharacter(account.id,name)){
                        const auto evidence=CharacterIdentity::Normalize({ch->created,ch->profession,ch->race});
                        if(evidence&&*evidence==binding->second.evidence){
                            for(auto scope:S::Ordered){const auto stamp=ch->scope_stamps[S::Index(scope)];
                                if(stamp>0&&stamp<=now)stamps[S::Index(scope)]=stamp;}
                            if(!ch->crafting_cached)stamps[S::Index(S::Crafting)]=0;
                        }
                    }
                }
                storageInspection(account,"Bags",name,bound);
                const auto inspection=DescribeCharacterRefresh(account.id,name,stamps,S::Statistics,now,bound);
                sample.aggregate.Merge(inspection.aggregate);
                sample.characterCoverage.Merge(inspection.aggregate);
                sample.recentCompletion=sample.recentCompletion||inspection.kind==RefreshStatus::Kind::Complete;
                if(!busy&&autoEnabled&&bound){
                    if(const auto due=DueCharacterAddress(account.id,name,stamps,S::Statistics))
                        sample.automatic.push_back(*due);
                }
            }
        }
        return sample;
    };
    const bool newSample=!g_StatisticsPage.footer.Matches(statusKey);
    auto& sample=g_StatisticsPage.footer.Get(statusKey,inspect);
    const auto& aggregate=sample.aggregate;
    // A visit projection can outlive a roster publication. Requalify its
    // stable identity against the current roster for both explicit actions.
    const auto qualifiedCharacter=[&](const R::Row& row)->const Character*{
        const auto address=NativeAccounts::ResolveCharacterAddress(CharacterIdentity::Ref{row.account,row.id});
        const auto* found=currentCharacter(row.account,row.name);
        if(!address||address->name!=row.name||!found)return nullptr;
        const auto actual=CharacterAddressFor(*found);
        return actual&&CharacterIdentity::SameAddress(*actual,*address)?found:nullptr;
    };
    const auto open=[&](const R::Row& row){
        if(const auto* found=qualifiedCharacter(row))
            RequestUserNavigation(NavigationIntent::Character(SelectCharacterIdentity(*found)));
    };
    const auto characterActions=[&](const R::Row& row){
        const auto* found=qualifiedCharacter(row);
        RenderCharacterIdentityMenuActions(row.name,row.account,false,"Copy Name",
            found&&!LibraryDraftOpen()&&!CaptureOpen());
    };
    const bool statisticsVisible=UI::BeginChild("##statistics_page",ImVec2(0,-RefreshUI::RowHeight()),false);
    if(statisticsVisible)StatisticsView::Render(prepared,g_StatisticsLayout,g_StatisticsPage.mosaic,
        {open,[](const std::string& p){return GetProfessionColor(p);},
         [](const std::string& p){const auto id=GetProfessionIconId(p);if(!id)return;const auto* icon=IconManager::GetIcon(id);
            if(icon&&icon->Resource){const float h=ImGui::GetTextLineHeight();ImGui::Image(icon->Resource,ImVec2(h,h));ImGui::SameLine();}},
         []{return SaveSettings();},characterActions});
    else g_StatisticsPage.mosaic.Leave();
    ImGui::EndChild();
    const auto& coverage=prepared.report;
    // The same scoped roster notice projection serves Characters and Statistics.
    // Global fetch busy is only an admission guard, never evidence that
    // another account's request failed or is refreshing this scope.
    auto kind=aggregate.Status();
    if(!ready&&kind==RefreshStatus::Kind::NoScopes)kind=RefreshStatus::Kind::NoAPI;
    if(kind==RefreshStatus::Kind::Ready&&sample.recentCompletion)kind=RefreshStatus::Kind::Complete;
    const auto rosterPresentation=RefreshStatus::ProjectRosterNotice(kind,g_RosterNotice,g_SelectedAccountFilter,now,false);
    kind=rosterPresentation.kind;
    const auto label=rosterPresentation.label?std::string(rosterPresentation.label):RefreshStatus::ActivityLabel(kind,now,aggregate.retryAt);
    const auto detailProvider=[&]() -> std::string {
        return rosterPresentation.label&&kind==RefreshStatus::Kind::Failed?g_RosterNotice.notice:std::string{};
    };
    const auto activityProvider=[&]{auto rows=RefreshStatus::ActivityRows(aggregate,now,kind==RefreshStatus::Kind::Ready);
        RefreshStatus::AppendRosterActivity(rows,g_RosterNotice,g_SelectedAccountFilter,now);return rows;};
    const auto freshnessProvider=[&]{
        namespace RS=AlterEgo::RefreshStatus;
        return RS::DisplayRows{
            RS::GroupRow("Account data",sample.accountCoverage),
            RS::GroupRow("Character data",sample.characterCoverage),
            {"Characters verified",std::to_string(coverage.totals.known)+"/"+std::to_string(prepared.rows.size())},
            {"Crafting verified",std::to_string(coverage.craftKnown)+"/"+std::to_string(prepared.rows.size())},
            RS::GroupRow("Storage",sample.storageCoverage),
            {"Retrieval age",aggregate.newest?RS::Age(aggregate.newest,now)+(aggregate.oldest==aggregate.newest?"":" - "+RS::Age(aggregate.oldest,now)):"Not retrieved"}};
    };
    const char* why=!ready?"Link or verify an API account in Nexus options.":busy||storageBusy?"A character, roster or account request is already in progress.":"No eligible account or character data in this scope.";
    if(RefreshUI::Row("statistics",aggregate,"account and character data",RefreshUI::StatusState(kind),{},
        !ready||busy||storageBusy||(sample.refresh.empty()&&sample.accountRefresh.empty()),nullptr,label.c_str(),true,now,why,nullptr,RenderStatisticsRosterContext,false,
        "Refresh account and character statistics in the selected scope.",RefreshUI::LazyDetail::From(detailProvider),RefreshUI::LazyRows::From(freshnessProvider),RefreshUI::LazyRows::From(activityProvider))){
        if(!sample.refresh.empty()){
            auto receipt=RefreshStatus::NewReceipt();g_StatisticsPage.receipts.push_back(receipt);
            GW2API::RequestCharacterRefreshAddresses(sample.refresh,S::Statistics,true,receipt);
        }
        if(!sample.accountRefresh.empty()){
            auto receipt=RefreshStatus::NewReceipt();g_StatisticsPage.receipts.push_back(receipt);
            I::RequestManualRefresh(sample.accountRefresh,inventory->credentialEpoch,RefreshEngine::StatisticsDemand,{},false,false,receipt);
        }
    }else if(newSample&&!sample.automatic.empty()&&!g_RosterNotice.fetching&&GW2API::GetFetchStatus()!=FetchStatus::InProgress){
        // Explicit visible roster demand, not opportunistic expansion.
        // Preserve active character priority and cap each automatic job.
        auto& automatic=sample.automatic;
        const auto active=CharacterActivity::ActiveKey();
        std::stable_partition(automatic.begin(),automatic.end(),[&](const auto& address){
            return address.account==active.first&&address.name==active.second;
        });
        if(automatic.size()>20)automatic.resize(20);
        GW2API::RequestCharacterActivityRefreshAddresses(automatic,S::Statistics);
    }else if(newSample&&!busy){
        // Full character summaries already provide bags. The existing storage
        // owner may repair independently due bag observations or account scopes.
        I::PollVisibleDemand(g_SelectedAccountFilter,RefreshEngine::StatisticsDemand,false,false);
    }
}

// Keep the same application window, tab bar and destination IDs. Do not
// touch core session fields while the worker owns them. No live demand
// originates from this shell; a visible page only requests startup priority.
static void RenderEarlyAccountSelector(const AlterEgo::NativeAccounts::StartupPersonalSnapshot& personal){
    using namespace AlterEgo;
    g_StartupAccountNormalizer.Update({personal.credentialEpoch,1,0,true},g_StartupSelectedAccount,[&]{
        AccountScope::Registry registry;registry.available=true;
        for(const auto& account:personal.accounts)registry.accounts.push_back({account.id,account.name});
        return registry;
    },[]{return std::string{};});
    if(personal.accounts.size()<2)return;
    std::string currentLabel="All Accounts";
    for(const auto& account:personal.accounts)if(account.id==g_StartupSelectedAccount)
        currentLabel=NativeAccounts::InventorySource::Display(account);
    if(RenderThemedCombo("##AccountSelect",currentLabel.c_str(),180.f)){
        const auto select=[&](std::string account){
            g_StartupSelectedAccount=std::move(account);g_StartupAccountTouched=true;g_StartupCharacterIntent.reset();
        };
        if(UI::SelectableOption("All Accounts",g_StartupSelectedAccount.empty()))select({});
        for(const auto& account:personal.accounts){
            ImGui::PushID(account.id.c_str());
            if(UI::SelectableOption(NativeAccounts::InventorySource::Display(account).c_str(),account.id==g_StartupSelectedAccount))select(account.id);
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
}
static void RenderEarlyCharacters(const AlterEgo::NativeAccounts::StartupPersonalSnapshot& personal){
    using namespace AlterEgo;
    if(personal.accounts.empty()){
        ImGui::TextWrapped("Link your GW2 API key in Nexus > Alter Ego options. Saved Library data remains available.");return;
    }
    ImGui::TextDisabled("Verified cached character identities");
    bool found=false;
    for(const auto& address:personal.characters){
        if(!g_StartupSelectedAccount.empty()&&address.account!=g_StartupSelectedAccount)continue;
        found=true;ImGui::PushID(address.account.c_str());ImGui::PushID(address.name.c_str());
        const auto& selected=g_StartupCharacterIntent;
        const bool active=selected?CharacterIdentity::SameAddress(*selected,address):g_StartupSavedCharacter.Matches(address);
        std::string label=address.name+" ("+address.binding.evidence.profession+")";
        if(personal.accounts.size()>1&&g_StartupSelectedAccount.empty())
            for(const auto& a:personal.accounts)if(a.id==address.account){label+=" — "+NativeAccounts::InventorySource::Display(a);break;}
        if(UI::SelectableOption(label.c_str(),active))g_StartupCharacterIntent=address;
        ImGui::PopID();ImGui::PopID();
    }
    if(!found)ImGui::TextDisabled("No qualified cached character identities in this scope.");
    ImGui::Separator();RenderStartupDomainStatus(Startup::Domain::Core,"character details and actions");
}
static void RenderEarlyStartupShell(){
    using namespace AlterEgo::Startup;
    if(!g_Startup.Available(Domain::Shell)){RenderStartupStatus();return;}
    const char* names[]={"Characters    ##ae_characters_dropdown","Library    ##ae_library_dropdown","Skins",
        "Wizard's Vault    ##ae_vault_dropdown","Achievements    ##ae_achievements_dropdown","Compare",
        AlterEgo::CompletionUIIds::ClearsTab,"Inventory    ##ae_inventory_dropdown","Statistics"};
    static constexpr int order[]={0,1,5,7,2,3,6,4,8};
    const auto personal=g_Startup.Available(Domain::Personal)?g_StartupPersonal:nullptr;
    if(personal)RenderEarlyAccountSelector(*personal);
    const int wanted=g_StartupPageIntent.value_or(g_StartupSavedPage);
    if(ImGui::BeginTabBar("##main_tabs")){
        for(int page:order){
            const auto flags=!g_StartupShellPresented&&page==wanted?ImGuiTabItemFlags_SetSelected:ImGuiTabItemFlags_None;
            const bool visible=ImGui::BeginTabItem(names[page],nullptr,flags);
            if(!visible)continue;
            if(g_StartupShellPresented&&page!=wanted){
                g_StartupPageIntent=page;g_StartupInventoryFocus=false;
            }
            g_Startup.RequestOptional(page==2?Domain::Skinventory:page==3||page==4||page==6?Domain::Achievements:
                page==7?Domain::Wiki:Domain::Count);
            if(page==1&&g_Startup.Available(Domain::Library)&&g_StartupLoadouts){
                g_StartupLibraryVisited=true;
                AlterEgo::LibraryView::RenderStartupLoadouts(*g_StartupLoadouts,g_StartupLibraryBrowse,
                    g_Startup.State(Domain::Core)==Readiness::Unavailable||g_Startup.State(Domain::Core)==Readiness::Cancelled);
            }else if(page==1)RenderStartupDomainStatus(Domain::Library,"saved Library");
            else if(page==0&&personal)RenderEarlyCharacters(*personal);
            else if(page==7&&personal){
                AlterEgo::NativeAccounts::RenderStartupInventory(*personal,g_StartupSelectedAccount,g_StartupInventoryBrowse,
                    g_StartupInventoryFocus&&!g_StartupInventorySearchPresented);
                g_StartupInventorySearchPresented=true;
            }else if(page==0||page==7)RenderStartupDomainStatus(Domain::Personal,"private account observations");
            else RenderStartupStatus();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
        if(!g_StartupShellLogged&&APIDefs){
            g_StartupShellLogged=true;
            const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-g_StartupOrigin).count();
            const auto message=std::string("Startup milestone: shell first visible (")+std::to_string(elapsed)+" ms since addon load)";
            APIDefs->Log(LOGL_INFO,"AlterEgo",message.c_str());
        }
        g_StartupShellPresented=true;
    }
}
void AddonRender() {
    AlterEgo::Callbacks::Gate::Lease callbackLease(AlterEgo::Callbacks::Runtime());
    if (!callbackLease||AlterEgo::Background::Workers().Stopping()) return;
    if(!StartupUiReady()){
        if(AlterEgo::Background::Workers().Stopping()||g_Startup.CoreActivation()==AlterEgo::Startup::CorePhase::Activating||g_Startup.Shortcuts()==AlterEgo::Startup::ShortcutPhase::Activating||g_Startup.Current()==AlterEgo::Startup::Phase::Activating)return;
        // Only host-owned input and window state are touched here. The startup
        // worker owns all other mutable restored data until publication.
        const auto toggles=g_UiToggles.Take();
        if(toggles&1)g_WindowVisible=!g_WindowVisible;
        if(toggles&2)g_UiToggles.Toggle(2);
        if(g_InventoryShortcutRequested.exchange(false)){
            g_WindowVisible=true;g_StartupPageIntent=7;g_StartupInventoryFocus=true;g_StartupShellPresented=false;
            g_StartupInventorySearchPresented=false;
        }
        if(g_WindowVisible){
            ThemeGuard themeGuard;
            ImGui::SetNextWindowSizeConstraints(ImVec2(400,300),ImVec2(FLT_MAX,FLT_MAX));
            if(ImGui::Begin("Alter Ego",&g_WindowVisible,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse)){
                if(g_Startup.CoreActivation()==AlterEgo::Startup::CorePhase::Failed||g_Startup.CoreActivation()==AlterEgo::Startup::CorePhase::Cancelled)RenderStartupStatus();
                else RenderEarlyStartupShell();
            }else g_Startup.RequestOptional(AlterEgo::Startup::Domain::Count);
            ImGui::End();
        }else g_Startup.RequestOptional(AlterEgo::Startup::Domain::Count);
        if(!g_WindowVisible){g_StartupInventoryFocus=false;g_Startup.RequestOptional(AlterEgo::Startup::Domain::Count);}
        return;
    }
    DrainRepositoryTimings(false); // try-lock only: never wait for a diagnostic producer
    const bool achievementsAvailable=g_Startup.Available(AlterEgo::Startup::Domain::Achievements);
    const bool skinventoryAvailable=g_Startup.Available(AlterEgo::Startup::Domain::Skinventory);
    const auto wikiState=g_Startup.State(AlterEgo::Startup::Domain::Wiki);
    const bool completionAvailable=g_Startup.CompletionAvailable();
    const auto globalPhase=g_Startup.Current();
    const bool preparationSettled=globalPhase==AlterEgo::Startup::Phase::Ready||globalPhase==AlterEgo::Startup::Phase::Failed;
    // Track actual rendered page visits even on hidden-window and collapsed
    // early returns; retain the navigation destination independently.
    // Clear priority when demand departs; a still-visible tracker is a
    // legitimate independent demand even while the main window is hidden.
    auto& mainPageVisit=g_MainPageVisit;
    struct MainPageFrame {
        AlterEgo::Navigation::VisiblePageVisit& visit;
        int page=-1;
        bool entered=false,admitted=false;
        bool statisticsTouched=visit.Page()==StatisticsPage;
        bool inventoryTouched=visit.Page()==7;
        bool completionTouched=visit.Page()==3||visit.Page()==6;
        static AlterEgo::Startup::Domain Demand(int p){
            using namespace AlterEgo::Startup;
            if(p==2)return Domain::Skinventory;
            if(p==4)return Domain::Achievements;
            if(p==3||p==6)return Pending(g_Startup.State(Domain::Achievements))?Domain::Achievements:Domain::Wiki;
            if(p==7)return Domain::Wiki;
            return g_AchView.popoutVisible&&!g_CurrentCharName.empty()?Domain::Achievements:Domain::Count;
        }
        void Observe(int p,bool ready=true){
            page=p;admitted=ready;entered=ready&&visit.Observe(p);
            statisticsTouched=statisticsTouched||(ready&&p==StatisticsPage);
            inventoryTouched=inventoryTouched||(ready&&p==7);
            completionTouched=completionTouched||(ready&&(p==3||p==6));
            AlterEgo::WikiConsumers::SetDemand(ready?p:-1);
            g_Startup.RequestOptional(Demand(g_WindowVisible?p:-1));
            if(entered&&(p==3||p==6))ResetCompletionMeasurements();
        }
        ~MainPageFrame(){
            const bool visible=g_WindowVisible&&admitted;
            if(statisticsTouched&&(!visible||page!=StatisticsPage))g_StatisticsPage.Reset();
            if(inventoryTouched&&(!visible||page!=7))AlterEgo::NativeAccounts::ResetInventoryPresentation();
            if(completionTouched&&(!visible||(page!=3&&page!=6)))ResetCompletionMeasurements();
            AlterEgo::WikiConsumers::SetDemand(g_WindowVisible&&admitted?page:-1);
            g_Startup.RequestOptional(Demand(g_WindowVisible?page:-1));
            visit.EndFrame(g_WindowVisible&&admitted);
        }
    } pageFrame{mainPageVisit};
    struct AcquisitionFrame {
        explicit AcquisitionFrame(AlterEgo::Startup::Readiness wiki){AlterEgo::Acquisition::BeginFrame(wiki);}
        ~AcquisitionFrame(){AlterEgo::Acquisition::EndFrame();}
    } acquisitionFrame{wikiState};
    g_AchBrowserRendered=false;
    struct AchievementDemandFrameEnd{
        bool admitted;
        ~AchievementDemandFrameEnd(){
            if(admitted&&!g_AchBrowserRendered){
                g_Achievements.EndBrowserDemand();
            }
        }
    } achievementDemandFrameEnd{achievementsAvailable};
    // Track actual rendered demand, including hidden-window early returns.
    // Ending demand only revokes manual retry permission; no retrieval here.
    struct VaultDemandFrame {
        bool visible=false;
        ~VaultDemandFrame(){
            static bool wasVisible=false;
            if(wasVisible&&!visible)EndVaultViewDemand();
            wasVisible=visible;
        }
    } vaultDemand;
    const bool inventoryShortcut=g_InventoryShortcutRequested.exchange(false);
    const auto toggles=g_UiToggles.Take();
    if(toggles&1){
        g_WindowVisible=!g_WindowVisible;
        if(APIDefs)APIDefs->Log(LOGL_INFO,"AlterEgo",g_WindowVisible?"Window shown":"Window hidden");
    }
    if(toggles&2){g_AchView.popoutVisible=!g_AchView.popoutVisible;SaveAchTrackerState();}
    // Process icon download queue every frame
    AlterEgo::IconManager::Tick();
    if(Skinventory::WikiImage::Ready())Skinventory::WikiImage::Tick();
    Skinventory::OwnedSkins::Tick();
    // Normalize legacy saved account names to the registry GUID. The active
    // character and the selected browsing account are independent.
    auto accountRevision=AlterEgo::NativeAccounts::SelectionRevision();
    accountRevision.identity=AlterEgo::GW2API::ActiveCharacterRevision();
    g_AccountNormalizer.Update(accountRevision,g_SelectedAccountFilter,
        []{return AlterEgo::NativeAccounts::BrowsingRegistry();},
        []{return AlterEgo::GW2API::GetCurrentAccountName();});
    ObserveCharacterActivity(); // local activity plus approved active-shortcut demand while hidden
    for(const auto& notice:AlterEgo::NativeAccounts::TakeRenameNotices())
        if(APIDefs&&notice.before!=notice.after){
            const auto message="Character renamed: "+notice.before+" -> "+notice.after+". Preferences preserved.";
            APIDefs->GUI_SendAlert(message.c_str());
        }
    // No host callback or inbox lock is held while decoding, fetching or drawing.
    g_ChatBuildInbox.Drain([](const auto& input){HandleChatBuildInput(input);});
    // Explicit Pie clicks take precedence over automatic notifications.
    g_PieBuildInbox.Drain([](const auto& input){HandlePieBuildInput(input);});
    // Active-character and explicit inbox work has first admission opportunity.
    // Remaining public startup maintenance is paced and keeps its normal consent.
    TickAutomaticPublicCatalogs();
    if(achievementsAvailable)PollAchievementCachePersistence(); // load/save progress even while hidden
    SyncCompletionAccountCaches(true); // selected-account Clears/Vault snapshots, even with UI hidden
    Skinventory::OwnedSkins::SetAccountName(GetEffectiveAccountName());

    if(achievementsAvailable)g_Achievements.PollTimeout();

    // Establish host scopes lazily, after nonvisual work can open a surface.
    // Library retirement and achievement demand revocation still run when
    // hidden. Destruction restores theme before the enclosing font scope.
    AlterEgo::Font::VisualFrameScope<ThemeGuard> visual;
    const auto ensureVisual=[&]{
        visual.Ensure(g_FontConfig,[]{return AlterEgo::FontManager::ResolveDefault(g_FontConfig);});
    };
    if(g_WindowVisible||LibraryBeforeWindowVisualDemand())ensureVisual();
    RenderLibraryDialogsBeforeWindow();

    if(g_BuildToast.active){ensureVisual();RenderBuildToast();}
    const auto reminderNow=AlterEgo::VaultReminderUI::Poll(g_EventReminderSound,
        []{return MessageBeep(MB_ICONINFORMATION)!=FALSE;});
    if(reminderNow){ensureVisual();AlterEgo::VaultReminderUI::RenderVisible(reminderNow,[](const std::string& link){
        CopyToClipboard(link);
        if(APIDefs)APIDefs->GUI_SendAlert("Location chat link copied.");
    });}

    if(achievementsAvailable){
        if(g_AchView.popoutVisible&&!g_CurrentCharName.empty())ensureVisual();
        RenderAchPopout();
    }

    ResetNavigationInputScope();
    if(inventoryShortcut){g_WindowVisible=true;ensureVisual();ImGui::SetNextWindowFocus();}
    if (!g_WindowVisible) { g_StartupFeatureIntent.reset();AlterEgo::NativeAccounts::CancelInventorySearchFocus();CancelFastLoadUI();ClearNavigationInputRequest(); return; }
    ensureVisual();

    if(inventoryShortcut||g_EditorNavigation.destination.Valid())ImGui::SetNextWindowCollapsed(false,ImGuiCond_Always);
    ImGui::SetNextWindowSizeConstraints(ImVec2(400, 300), ImVec2(FLT_MAX, FLT_MAX));
    const bool mainWindowContents=AlterEgo::UI::BeginWindow("Alter Ego", &g_WindowVisible,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    // Restrict the context action to the native title bar, not the tab strip
    // or ordinary content. Native popup ownership respects other modals.
    if(ImGui::IsWindowHovered()&&ImGui::GetCurrentWindow()->TitleBarRect().Contains(ImGui::GetIO().MousePos)
        &&ImGui::IsMouseReleased(ImGuiMouseButton_Right))
        ImGui::OpenPopup("##ae_title_appearance");
    if(ImGui::IsPopupOpen("##ae_title_appearance")){
        const float width=std::min(ImGui::GetFontSize()*30.f,
            std::max(1.f,ImGui::GetIO().DisplaySize.x-2.f*ImGui::GetStyle().DisplaySafeAreaPadding.x));
        ImGui::SetNextWindowSizeConstraints(ImVec2(width,0),ImVec2(width,FLT_MAX));
    }
    if(ImGui::BeginPopup("##ae_title_appearance")){
        if(AlterEgo::UI::WindowTransparencyControl())SaveSettings();
        ImGui::EndPopup();
    }
    if(!mainWindowContents){
        CancelFastLoadUI();ImGui::End();
        return;
    }

    if(inventoryShortcut&&!g_NavigationView.restore)
        RequestUserNavigation(NavigationIntent::InventorySearch());

    // native API status
    auto hoardStatus = AlterEgo::GW2API::GetAccountStatus();
    auto fetchStatus = AlterEgo::GW2API::GetFetchStatus();
    bool scanning = (fetchStatus == AlterEgo::FetchStatus::InProgress);
    bool hoardReady = (hoardStatus == AlterEgo::AccountStatus::Ready);

    // No separate addon is needed for character and inventory retrieval.
    if(!AlterEgo::NativeAccounts::Ready())RenderSpinner("Loading linked accounts...");
    else if(!AlterEgo::NativeAccounts::HasLinkedAccounts())
        ImGui::TextWrapped("Link your GW2 API key in Nexus > Alter Ego options. Saved Library data remains available.");

    // Global account scope, shown only for multiple linked accounts.
    RenderNavigationControls(g_NavigationView,NavigationBlocked(),
        [](int direction){RequestUserNavigation({-1,-1,direction});});
    BeginNavigationFrame();
        // Account selector shares the navigation header, never overlays main tabs.
        if (AlterEgo::GW2API::IsMultiAccount()) {
            const auto& accounts = AlterEgo::GW2API::GetAccounts(false);
            std::string currentLabel = "All Accounts";
            for (const auto& acct : accounts) {
                if (acct.name == g_SelectedAccountFilter) {
                    currentLabel = acct.display_name;
                    break;
                }
            }
            const float available=ImGui::GetContentRegionAvail().x;
            if(available<ImGui::GetFontSize()*9.f)ImGui::NewLine();
            const float comboWidth=std::min(180.f,std::max(1.f,ImGui::GetContentRegionAvail().x));
            ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(),ImGui::GetWindowContentRegionMax().x-comboWidth));
            if (RenderThemedCombo("##AccountSelect", currentLabel.c_str(), comboWidth)) {
                if (AlterEgo::UI::SelectableOption("All Accounts", g_SelectedAccountFilter.empty()))
                    RequestUserNavigation(NavigationIntent::Account({}));
                for (const auto& acct : accounts) {
                    bool selected = (g_SelectedAccountFilter == acct.name);
                    ImGui::PushID(acct.name.c_str());
                    if (AlterEgo::UI::EntityOption(acct.display_name.c_str(), selected,[&]{CopyNameMenuItem(acct.display_name,acct.label.empty()?"Copy Account ID":"Copy Account Label",true);})) RequestUserNavigation(NavigationIntent::Account(acct.name));
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }else if(!g_SelectedAccountFilter.empty()){
                ImGui::PushID(g_SelectedAccountFilter.c_str());AlterEgo::UI::EntityContext("##account_copy",[&]{for(const auto& acct:accounts)if(acct.name==g_SelectedAccountFilter){CopyNameMenuItem(acct.display_name,acct.label.empty()?"Copy Account ID":"Copy Account Label",true);break;}});ImGui::PopID();
            }
        }


    // Top-level tab bar: Characters | Build Library
    PollBuildSource();
    if (ImGui::BeginTabBar("##main_tabs")) {
        AlterEgo::UI::TabGroupGaps groupGaps(GImGui->CurrentTabBar,{
            ImGui::GetID("Inventory    ##ae_inventory_dropdown"),
            ImGui::GetID("Wizard's Vault    ##ae_vault_dropdown"),
            ImGui::GetID("Wizard's Vault"),ImGui::GetID("Statistics")});
        static TabDropdownState characterMenu, libraryMenu, vaultMenu, clearsMenu, achievementsMenu, inventoryMenu;

        ImGuiTabItemFlags charTabFlags = NavigationTabFlags(g_NavigationView,0);
        if (g_ForceCharactersTab) {
            charTabFlags = ImGuiTabItemFlags_SetSelected;
            g_ForceCharactersTab = false;
        }
        ImGuiTabBar* characterBar=GImGui->CurrentTabBar;
        const ImGuiID beforeCharacter=characterBar?characterBar->SelectedTabId:0;
        const bool charactersTabVisible = ImGui::BeginTabItem("Characters    ##ae_characters_dropdown", nullptr, charTabFlags);
        const ImGuiID characterId=characterBar&&characterBar->LastTabItemIdx>=0?characterBar->Tabs[characterBar->LastTabItemIdx].ID:0;
        HandleTabDropdown(characterMenu,characterBar,beforeCharacter,characterId,ImGui::GetItemRectMin(),ImGui::GetItemRectMax());
        groupGaps.AfterFirstTab(); // only the two group boundaries get extra width
        if (charactersTabVisible) {
            g_MainTab = 0;pageFrame.Observe(0);
            if(pageFrame.entered)g_CharOrderRoster.reset();
            const std::string memoryAccount=AlterEgo::GW2API::GetCurrentAccountName();
            TickCharacterLoad();
            AlterEgo::UI::BeginChild("##characters_page",
                ImVec2(0, -AlterEgo::RefreshUI::RowHeight()), false);

            // Re-trigger detail fetch when character data finishes loading
            {
                static AlterEgo::FetchStatus lastFetchStatus = AlterEgo::FetchStatus::Idle;
                if (fetchStatus == AlterEgo::FetchStatus::Success && lastFetchStatus != AlterEgo::FetchStatus::Success) {
                    g_DetailsFetched = false;
                }
                lastFetchStatus = fetchStatus;
            }

            const auto charactersSnapshot = AlterEgo::GW2API::GetCharacters();
            const auto& characters = *charactersSnapshot;
            // Also check pending names from a list-only fetch (new user, no full data yet)
            const auto pendingNames = characters.empty()?OrderedCharacterNames(AlterEgo::GW2API::GetPendingCharNames()):AlterEgo::GW2API::GetPendingCharNames();

            // Auto-fetch character list when native API first becomes ready and we have no data
            // Wait for accounts data so we get characters from ALL accounts
            if (AlterEgo::AutoRefreshPolicy::Enabled(AlterEgo::AutoRefreshPolicy::Dataset::Characters) &&
                !g_AutoCharListRequested && hoardReady && !scanning &&
                characters.empty() && pendingNames.empty() &&
                AlterEgo::GW2API::HasAccountsData()) {
                g_AutoCharListRequested = true;
                AlterEgo::GW2API::RequestCharacterList();
            }

            if (!characters.empty()) {
                EnsureCharDisplayOrder(charactersSnapshot);

                if(SelectedCharacterDisplayIndex()<0&&
                    (g_SelectedCharacter.Empty()||g_SelectedCharacter.preview||SelectionRetired(g_SelectedCharacter)||
                     (AlterEgo::NativeAccounts::Ready()&&!g_SelectedCharacter.ref.account.empty()&&
                      !AlterEgo::NativeAccounts::CharacterAccountLinked(g_SelectedCharacter.ref.account)))){
                    const int chosen=g_CharDisplayOrder.empty()?-1:0;
                    g_CharacterDetail.buildTab=-1;SelectCharacterAt(chosen);g_DetailsFetched=false;
                }
                // Character list (left) + Detail panel (right)
                // Clamp width to reasonable bounds
                const AlterEgo::UI::SplitPanel split(g_CharListWidth,200.f);

                AlterEgo::UI::BeginAnchoredListPane("CharList", ImVec2(split.left, 0));

                // Character search bar
                {
                    AlterEgo::UI::SearchField("characters", "Search characters...", g_CharSearchBuf);
                }

                AlterEgo::UI::BeginAnchoredListResults();
                // Collect item rects for insertion-line drag-and-drop
                struct CharItemRect { float yMin, yMax; int di; std::string acctName; };
                std::vector<CharItemRect> itemRects;
                itemRects.reserve(g_CharDisplayOrder.size());

                // Cache which character is currently being fetched
                std::string fetchingCharName = AlterEgo::GW2API::GetCurrentFetchCharName();

                // Prepare lowercase search string
                const auto charSearchWords=AlterEgo::Search::Words(g_CharSearchBuf);

                static AlterEgo::CharacterRosterSearch::PreparedMatches<AlterEgo::Character> rosterMatches;
                rosterMatches.Update(charactersSnapshot,AlterEgo::GW2API::GetSpecializationNameRevision(),
                    charSearchWords,MatchesCharacterRoster);
                // Build account display name lookup for headers
                bool showAcctHeaders = AlterEgo::GW2API::IsMultiAccount();
                std::unordered_map<std::string, std::string> acctDisplayNames;
                if (showAcctHeaders) {
                    for (const auto& acct : AlterEgo::GW2API::GetAccounts(false))
                        acctDisplayNames[acct.name] = acct.display_name;
                }
                std::string lastAcctHeader;
                bool seenKnownLogin=false,shownUnknownLogin=false;

                for (int di = 0; di < (int)g_CharDisplayOrder.size(); di++) {
                    int realIdx = g_CharDisplayOrder[di];
                    if (realIdx < 0 || realIdx >= (int)characters.size()) continue;
                    const auto& ch = characters[realIdx];

                    // Apply account filter
                    if (!g_SelectedAccountFilter.empty() && ch.account_name != g_SelectedAccountFilter)
                        continue;

                    // Apply search filter
                    if(!rosterMatches.Matches(static_cast<size_t>(realIdx)))continue;

                    // Account group header
                    if (showAcctHeaders && ch.account_name != lastAcctHeader) {
                        lastAcctHeader = ch.account_name;
                        seenKnownLogin=false;shownUnknownLogin=false;
                        auto it = acctDisplayNames.find(ch.account_name);
                        const char* label = it != acctDisplayNames.end() ? it->second.c_str() : ch.account_name.c_str();
                        if (di > 0) ImGui::Spacing();
                        ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.5f, 1.0f), "%s", label);
                        ImGui::Separator();
                    }

                    const auto lastLogin=CharacterLastLogin(ch);
                    if(g_CharSortMode==Sort_LastLogin){
                        if(lastLogin>0)seenKnownLogin=true;
                        else if(seenKnownLogin&&!shownUnknownLogin){
                            ImGui::Spacing();ImGui::Separator();ImGui::TextDisabled("No recorded login");
                            shownUnknownLogin=true;
                        }
                    }
                    const auto rowIdentity=ch.account_name+"\x1f"+ch.name;
                    ImGui::PushID(rowIdentity.c_str());

                    bool selected=MatchesSelection(g_SelectedCharacter,ch);
                    bool isLoggedIn = (!g_CurrentCharName.empty() && ch.name == g_CurrentCharName);
                    ImVec4 profColor = GetProfessionColor(ch.profession);

                    // Count extra lines for dynamic row height
                    int extraLines = 0;
                    namespace Calendar = AlterEgo::CharacterCalendar;
                    const auto displayAge = !g_CompactCharList && g_ShowAge
                        ? Calendar::Evaluate(Calendar::Parse(ch.created), Calendar::LocalToday()) : Calendar::Milestone{};
                    const bool showCrafting = !g_CompactCharList && g_ShowCraftingIcons && !ch.crafting.empty();
                    if (!g_CompactCharList) {
                        if (showCrafting) extraLines++;
                        if (displayAge.days >= 0) extraLines++;
                        if (g_ShowPlaytime && ch.age > 0) extraLines++;
                        if (g_ShowLastLogin && lastLogin>0) extraLines++;
                        if (g_BirthdayMode != 2) {
                            int bdays = DaysUntilBirthday(ch.created);
                            bool showBday = (g_BirthdayMode == 0 && bdays >= 0) ||
                                            (g_BirthdayMode == 1 && bdays >= 0 && bdays <= 7);
                            if (showBday) extraLines++;
                        }
                    }
                    const float textHeight = ImGui::GetTextLineHeight();
                    const float lineH = ImGui::GetTextLineHeightWithSpacing();
                    // Show mismatch even when no library build happens to match.
                    const bool recognizeActive=!memoryAccount.empty()&&ch.account_name==memoryAccount&&ch.name==g_CurrentCharName;
                    const auto* activeMatch = recognizeActive ? &GetLoggedInSavedBuildMatch(ch) : nullptr;
                    const bool specMismatch = recognizeActive && HasLiveSpecCacheMismatch(ch);
                    const int detailLines = extraLines + (specMismatch ? 1 : 0) +
                        (activeMatch && activeMatch->show ? 1 + static_cast<int>(activeMatch->warnings.size()) : 0);
                    const auto rosterLayout = AlterEgo::UI::MeasureCharacterRoster(
                        g_CompactCharList, textHeight, lineH, detailLines, showCrafting);
                    const float rowHeight = rosterLayout.rowHeight;

                    // Profession-tinted selection highlight
                    ImVec4 selCol(profColor.x * 0.35f, profColor.y * 0.35f, profColor.z * 0.35f, 0.65f);
                    ImVec4 hovCol(profColor.x * 0.25f, profColor.y * 0.25f, profColor.z * 0.25f, 0.50f);
                    ImVec4 actCol(profColor.x * 0.40f, profColor.y * 0.40f, profColor.z * 0.40f, 0.75f);
                    ImGui::PushStyleColor(ImGuiCol_Header, selCol);
                    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, hovCol);
                    ImGui::PushStyleColor(ImGuiCol_HeaderActive, actCol);

                    // Character entry
                    if (ImGui::Selectable("##char", selected, 0, ImVec2(0, rowHeight))) {
                        MarkNavigation();
                        SelectCharacterAt(di);
                        g_DetailsFetched = false;
                        g_CharacterDetail.equipmentTab = 0;
                        g_CharacterDetail.buildTab = -1;
                        // Refresh portrait detection for this character
                        if(const auto stem=AlterEgo::Storage::PortraitStem(ch.name);!stem.empty()){
                            s_portraitPathCache.erase(stem);s_portraitMissing.erase(stem);
                        }
                    }

                    // Context actions resolve against the right-clicked character, not
                    // the character whose details happen to be selected.
                    const bool characterHovered=ImGui::IsItemHovered();
                    if (ImGui::BeginPopupContextItem("##character_actions")) {
                        using namespace AlterEgo::UI;
                        const auto* loadout=CharacterContextLoadout(ch);
                        const auto characterHeading=MenuObjectHeading("Character",ch.name);
                        {
                            MenuSection characterSection("character",loadout?characterHeading.c_str():nullptr);
                            RenderCharacterIdentityMenuActions(ch.name,ch.account_name);
                            const int activeBuild = ActiveBuildIndex(ch);
                            const int activeEquip = ActiveEquipmentTab(ch);
                            const auto refreshAddress=CharacterAddressFor(ch);
                            const bool refreshBusy=AlterEgo::GW2API::GetFetchStatus()==AlterEgo::FetchStatus::InProgress;
                            const bool refreshReady=AlterEgo::GW2API::GetAccountStatus()==AlterEgo::AccountStatus::Ready;
                            if(AlterEgo::UI::MenuAction("Refresh Character",AlterEgo::UI::MenuIcon::Regenerate,
                                refreshReady&&!refreshBusy&&bool(refreshAddress),
                                !refreshReady?"Link or verify an API account in Nexus options.":
                                refreshBusy?"A character or roster request is already in progress.":"Character identity is not verified.",
                                "Retrieve the latest details, builds, equipment and crafting data for this character.")){
                                AlterEgo::GW2API::RequestCharacterRefreshAddresses({*refreshAddress});
                                if(MatchesSelection(g_SelectedCharacter,ch))g_DetailsFetched=false;
                            }
                            if(MenuAction("Save to Library...",MenuIcon::Save,activeBuild>=0||!ch.equipment.empty(),
                                "No retrieved build or equipment available."))
                                OpenSaveLiveBuildDialog(ch,activeBuild>=0?ch.build_tabs[activeBuild]:AlterEgo::BuildTemplate{},
                                    activeEquip,activeBuild>=0?-1:AlterEgo::CharacterDetailView::SaveEntireEquipmentSet);
                            if(BeginActionMenu("Share",MenuIcon::Share,activeBuild>=0,"No retrieved build available.")){
                                static AlterEgo::SavedBuild contextSnapshot;
                                static std::optional<AlterEgo::Character> contextSource;
                                static int contextBuild=-1,contextEquip=0;
                                if(ImGui::IsWindowAppearing()||!contextSource||
                                    contextSource->account_name!=ch.account_name||contextSource->name!=ch.name||
                                    contextBuild!=activeBuild||contextEquip!=activeEquip){
                                    contextSnapshot=MakeLiveShareSnapshot(ch,activeBuild,activeEquip);
                                    contextSource=ch;contextBuild=activeBuild;contextEquip=activeEquip;
                                }
                                RenderLiveShareMenuItems(contextSnapshot,&*contextSource,contextBuild);
                                ImGui::EndMenu();
                            }
                        }
                        if(loadout){
                            const auto heading=MenuObjectHeading("Loadout",loadout->name);
                            MenuSection loadoutSection("loadout",heading.c_str(),true);
                            SavedLoadoutSelectorActions(*loadout,&ch,false);
                        }
                        ImGui::EndPopup();
                    }

                    if (characterHovered && !ImGui::IsPopupOpen("##character_actions")) {
                        // The sampled roster includes inactive same-account characters.
                        const std::string location=AlterEgo::GameMemory::Location(g_CurrentCharName,ch.name,memoryAccount,ch.account_name);
                        if (!location.empty()) AlterEgo::UI::Hint(("Location: "+location).c_str());
                    }

                    // Draw profession-colored left accent bar (non-compact only)
                    if (!g_CompactCharList) {
                        ImVec2 rMin = ImGui::GetItemRectMin();
                        ImVec2 rMax = ImGui::GetItemRectMax();
                        ImDrawList* dl = ImGui::GetWindowDrawList();
                        float barW = 3.0f;
                        ImU32 barCol = ImGui::ColorConvertFloat4ToU32(
                            ImVec4(profColor.x, profColor.y, profColor.z,
                                   selected ? 1.0f : (ImGui::IsItemHovered() ? 0.7f : 0.35f)));
                        dl->AddRectFilled(
                            ImVec2(rMin.x, rMin.y + 1), ImVec2(rMin.x + barW, rMax.y - 1),
                            barCol, 1.0f);
                        // Subtle glow on selected items
                        if (selected) {
                            ImU32 glowCol = ImGui::ColorConvertFloat4ToU32(
                                ImVec4(profColor.x, profColor.y, profColor.z, 0.08f));
                            dl->AddRectFilledMultiColor(
                                ImVec2(rMin.x + barW, rMin.y),
                                ImVec2(rMin.x + barW + 30.0f, rMax.y),
                                glowCol, IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0), glowCol);
                        }
                    }

                    // Record item rect for insertion line calculation
                    ImVec2 rMin = ImGui::GetItemRectMin();
                    ImVec2 rMax = ImGui::GetItemRectMax();

                    itemRects.push_back({ rMin.y, rMax.y, di, ch.account_name });

                    // Drag source for Custom sort mode
                    if (g_CharSortMode == Sort_Custom) {
                        if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_None)) {
                            g_CharDragSelection=SelectCharacterIdentity(ch);
                            ImGui::SetDragDropPayload("CHAR_REORDER",rowIdentity.c_str(),rowIdentity.size()+1);
                            RenderProfessionCharacterName(ch.name, ch.profession);
                            ImGui::EndDragDropSource();
                        }
                    }

                    // Draw character details on top of the selectable, with an
                    // inset that keeps the profession icon clear of the accent.
                    // SetCursorScreenPos jumps back to the top of the card,
                    // so save the original layout position for the next row.
                    const ImVec2 nextCharacterPos = ImGui::GetCursorScreenPos();
                    const float contentX = rMin.x + 8.0f;
                    const float headerTop = rosterLayout.HeaderTop(rMin.y, rMax.y);
                    const float headerCenter = rosterLayout.HeaderCenter(headerTop);
                    const float textTop = rosterLayout.TextTop(headerTop);
                    ImGui::SetCursorScreenPos(ImVec2(contentX, headerTop));
                    ImGui::BeginGroup();
                    float nameX = contentX;
                    if (!g_CompactCharList) {
                        const float iconSz = AlterEgo::UI::CharacterRosterLayout::ProfessionIconSize;
                        const uint32_t profIconId = GetProfessionIconId(ch.profession);
                        const char* profIconUrl = GetProfessionIconUrl(ch.profession);
                        const ImVec2 iconPos(contentX, headerCenter - iconSz * 0.5f);
                        if (profIconId) {
                            if (!profIconUrl)
                                AlterEgo::GW2API::FetchProfessionInfoAsync(ch.profession);
                            auto* tex = AlterEgo::IconManager::GetOrRequestIcon(profIconId,profIconUrl?profIconUrl:"");
                            if (tex && tex->Resource)
                                ImGui::GetWindowDrawList()->AddImage(tex->Resource, iconPos,
                                    ImVec2(iconPos.x + iconSz, iconPos.y + iconSz));
                        }
                        // The selectable owns the hit target. Drawing the decorative
                        // icon without an item keeps its taller line size from shifting text.
                        nameX += iconSz + 4.f;
                    }
                    ImGui::SetCursorScreenPos(ImVec2(nameX, textTop));
                    // First line: name + level + green dot
                    RenderProfessionCharacterName(ch.name, ch.profession);
                    ImGui::SameLine();
                    ImGui::TextColored(selected ? ImVec4(0.75f, 0.75f, 0.75f, 1.0f) : ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "Lv%d", ch.level);
                    if (isLoggedIn) {
                        ImGui::SameLine();
                        const float dotY = headerCenter;
                        float dotX = ImGui::GetCursorScreenPos().x;
                        AlterEgo::UI::ActiveIndicator(ImGui::GetWindowDrawList(),
                            ImVec2(dotX + AlterEgo::UI::ActiveRadius, dotY));
                        ImGui::Dummy(ImVec2(8, 0));
                    }
                    // Spinning refresh icon for the character currently being fetched
                    if (!fetchingCharName.empty() && ch.name == fetchingCharName) {
                        ImGui::SameLine();
                        ImDrawList* dl = ImGui::GetWindowDrawList();
                        float iconR = 5.0f;
                        ImVec2 scrPos = ImGui::GetCursorScreenPos();
                        float cx = scrPos.x + iconR + 1.0f;
                        const float cy = headerCenter;
                        float angle = (float)ImGui::GetTime() * 3.0f; // spin speed
                        ImU32 col = IM_COL32(255, 220, 60, 220);
                        // Draw two arcs with arrowheads
                        for (int arc = 0; arc < 2; arc++) {
                            float arcStart = angle + arc * 3.14159f;
                            int segments = 8;
                            float arcSpan = 2.4f; // ~137 degrees per arc
                            for (int s = 0; s < segments; s++) {
                                float a0 = arcStart + (arcSpan * s / segments);
                                float a1 = arcStart + (arcSpan * (s + 1) / segments);
                                dl->AddLine(
                                    ImVec2(cx + cosf(a0) * iconR, cy + sinf(a0) * iconR),
                                    ImVec2(cx + cosf(a1) * iconR, cy + sinf(a1) * iconR),
                                    col, 1.5f);
                            }
                            // Arrowhead at end of arc
                            float aEnd = arcStart + arcSpan;
                            float tx = cosf(aEnd); // tangent direction (perpendicular to radius)
                            float ty = sinf(aEnd);
                            ImVec2 tip(cx + tx * iconR, cy + ty * iconR);
                            // Arrow points along the arc direction (tangent)
                            float tanX = -ty; // tangent = perpendicular to radial
                            float tanY = tx;
                            float arrSz = 3.0f;
                            // Two sides of the arrowhead
                            ImVec2 p1(tip.x - tanX * arrSz + tx * arrSz * 0.5f,
                                      tip.y - tanY * arrSz + ty * arrSz * 0.5f);
                            ImVec2 p2(tip.x - tanX * arrSz - tx * arrSz * 0.5f,
                                      tip.y - tanY * arrSz - ty * arrSz * 0.5f);
                            dl->AddTriangleFilled(tip, p1, p2, col);
                        }
                        ImGui::Dummy(ImVec2(iconR * 2.0f + 2.0f, 0));
                    }
                    if (detailLines > 0)
                        ImGui::SetCursorScreenPos(ImVec2(contentX, headerTop + rosterLayout.headerHeight + ImGui::GetStyle().ItemSpacing.y));
                    if (recognizeActive) {
                        if (specMismatch) {
                            ImGui::TextColored(ImVec4(1.0f, 0.80f, 0.34f, 1.0f),
                                "Live spec differs - refresh");
                            if (ImGui::IsItemHovered())
                                ImGui::SetTooltip("MumbleLink reports %s, cached active build reports %s.",
                                    GetSpecNameForWarning(g_LiveSpecialization),
                                    GetSpecNameForWarning(ch.build_tabs[GetActiveBuildIndex(ch)].specializations[2].spec_id));
                        }
                        if(activeMatch){
                            const auto& match=*activeMatch;
                            if(match.show){
                                const auto color=match.full?ImVec4(.55f,.88f,.58f,1.f):
                                    match.id.empty()?ImVec4(.65f,.65f,.65f,1.f):
                                    AlterEgo::UI::WarningText;
                                const auto draw=[&](const std::string& label,ImVec4 tint){
                                    const float width=ImMax(0.f,rMax.x-ImGui::GetCursorScreenPos().x-6.f);
                                    ImGui::TextColored(tint,"%s",width>=ImGui::CalcTextSize("...").x?TruncateToWidth(label,width).c_str():label.c_str());
                                    if(ImGui::IsItemHovered())AlterEgo::UI::DetailTooltip("Configuration health",match.tooltip.c_str());
                                };
                                draw(match.full?"Matches - "+match.name:match.name,color);
                                for(const auto& warning:match.warnings)draw(warning,color);
                            }
                        }
                    }
                    // Extra lines (each on its own line with prefix)
                    if (!g_CompactCharList) {
                        ImGui::Indent(6.0f);
                        ImVec4 dimCol = selected ? ImVec4(0.8f, 0.8f, 0.8f, 1.0f) : ImVec4(0.55f, 0.55f, 0.55f, 1.0f);
                        ImVec4 labelCol = selected ? ImVec4(0.7f, 0.7f, 0.7f, 1.0f) : ImVec4(0.45f, 0.45f, 0.45f, 1.0f);

                        // 1. Crafting icons (no prefix, inactive dimmed)
                        if (showCrafting) {
                            const float craftIconSz = AlterEgo::UI::CharacterRosterLayout::CraftingIconSize;
                            for (size_t ci = 0; ci < ch.crafting.size(); ci++) {
                                if (ci > 0) ImGui::SameLine(0, 2);
                                const std::string& disc = ch.crafting[ci];
                                bool isActive = (ci < ch.crafting_active.size()) ? ch.crafting_active[ci] : true;
                                float iconAlpha = isActive ? 1.0f : 0.35f;
                                uint32_t cIconId = GetCraftingIconId(disc);
                                const char* cIconUrl = GetCraftingIconUrl(disc);
                                bool rendered = false;
                                if (cIconId && cIconUrl) {
                                    auto* tex = AlterEgo::IconManager::GetOrRequestIcon(cIconId,cIconUrl);
                                    if (tex && tex->Resource) {
                                        ImGui::Image(tex->Resource, ImVec2(craftIconSz, craftIconSz),
                                            ImVec2(0, 0), ImVec2(1, 1),
                                            ImVec4(1, 1, 1, iconAlpha));
                                        rendered = true;
                                    }
                                }
                                if (!rendered) ImGui::Dummy(ImVec2(craftIconSz, craftIconSz));
                                if (ImGui::IsItemHovered()) {
                                    ImGui::BeginTooltip();
                                    int lvl = (ci < ch.crafting_levels.size()) ? ch.crafting_levels[ci] : 0;
                                    ImGui::Text("%s %d%s", disc.c_str(), lvl,
                                        isActive ? "" : " (inactive)");
                                    ImGui::EndTooltip();
                                }
                            }
                        }

                        // 2. Age: shared calendar projection
                        if(g_ShowAge){
                            const auto& age=displayAge;
                            if(age.days>=0){
                                ImGui::TextColored(labelCol,"Age:");ImGui::SameLine();
                                if(age.years>0)ImGui::TextColored(dimCol,"%dy %dd",age.years,age.remainder);
                                else ImGui::TextColored(dimCol,"%dd",age.days);
                            }
                        }

                        // 3. Next Birthday: (right after Age)
                        if (g_BirthdayMode != 2) {
                            int bdays = DaysUntilBirthday(ch.created);
                            bool showBday = (g_BirthdayMode == 0 && bdays >= 0) ||
                                            (g_BirthdayMode == 1 && bdays >= 0 && bdays <= 7);
                            if (showBday) {
                                ImGui::TextColored(labelCol, "Next Birthday:");
                                ImGui::SameLine();
                                if (bdays == 0)
                                    ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.0f, 1.0f), "Today!");
                                else
                                    ImGui::TextColored(ImVec4(0.8f, 0.7f, 0.3f, 1.0f), "%dd", bdays);
                            }
                        }

                        // 4. Playtime:
                        if (g_ShowPlaytime && ch.age > 0) {
                            int hours = ch.age / 3600;
                            ImGui::TextColored(labelCol, "Playtime:");
                            ImGui::SameLine();
                            if (hours >= 24)
                                ImGui::TextColored(dimCol, "%dd %dh", hours / 24, hours % 24);
                            else
                                ImGui::TextColored(dimCol, "%dh", hours);
                        }

                        // 5. Last Login (from the shared gameplay activity history):
                        if (g_ShowLastLogin) {
                            if (lastLogin>0) {
                                time_t now_t = std::time(nullptr);
                                int elapsed = (int)difftime(now_t, (time_t)lastLogin);
                                std::string ago;
                                if (elapsed < 60) ago = "Just Now";
                                else if (elapsed < 3600) ago = std::to_string(elapsed / 60) + "m ago";
                                else if (elapsed < 86400) ago = std::to_string(elapsed / 3600) + "h ago";
                                else ago = std::to_string(elapsed / 86400) + "d ago";
                                ImGui::TextColored(labelCol, "Last Login:");
                                ImGui::SameLine();
                                ImGui::TextColored(dimCol, "%s", ago.c_str());
                            }
                        }
                        ImGui::Unindent(6.0f);
                    }
                    ImGui::EndGroup();
                    // Keep the next character below BOTH the selectable and
                    // the overlay content. Without restoring this position,
                    // short overlays cause later entries to overlap vertically.
                    const float overlayNextY = ImGui::GetCursorScreenPos().y;
                    ImGui::SetCursorScreenPos(ImVec2(nextCharacterPos.x,
                        ImMax(nextCharacterPos.y, overlayNextY)));

                    ImGui::PopStyleColor(3);

                    ImGui::PopID();
                }

                // Custom sort: draw insertion line and handle drop
                int dragIndex=-1;
                if(ResolveSelection(g_CharDragSelection))for(int di=0;di<(int)g_CharDisplayOrder.size();++di)
                    if(MatchesSelection(g_CharDragSelection,characters[g_CharDisplayOrder[di]])){dragIndex=di;break;}
                if(g_CharSortMode==Sort_Custom&&dragIndex>=0&&ImGui::GetDragDropPayload()!=nullptr&&
                    ImGui::GetDragDropPayload()->IsDataType("CHAR_REORDER")){
                    const std::string& srcAcct=g_CharDragSelection.ref.account;

                    // Find the range of itemRects indices belonging to the same account
                    int acctFirst = -1, acctLast = -1;
                    for (int i = 0; i < (int)itemRects.size(); i++) {
                        if (itemRects[i].acctName == srcAcct) {
                            if (acctFirst < 0) acctFirst = i;
                            acctLast = i;
                        }
                    }

                    float mouseY = ImGui::GetMousePos().y;
                    int insertIdx = -1;
                    float bestLineY = 0;

                    if (acctFirst >= 0) {
                        // Clamp insertion to within the account group
                        insertIdx = acctLast + 1; // default: end of account group
                        for (int i = acctFirst; i <= acctLast; i++) {
                            float midY = (itemRects[i].yMin + itemRects[i].yMax) * 0.5f;
                            if (mouseY < midY) {
                                insertIdx = i;
                                bestLineY = itemRects[i].yMin;
                                break;
                            }
                        }
                        if (insertIdx == acctLast + 1)
                            bestLineY = itemRects[acctLast].yMax;
                    }

                    // Draw insertion line
                    if (insertIdx >= 0) {
                        ImDrawList* dl = ImGui::GetWindowDrawList();
                        float xMin = ImGui::GetWindowPos().x + 2;
                        float xMax = xMin + ImGui::GetWindowContentRegionMax().x - 4;
                        dl->AddLine(ImVec2(xMin, bestLineY), ImVec2(xMax, bestLineY),
                            IM_COL32(100, 180, 255, 220), 2.0f);
                    }

                    // Handle drop
                    if (ImGui::IsMouseReleased(0)) {
                        if (insertIdx >= 0) {
                            // Map itemRects indices back to display-order indices
                            int srcDi=dragIndex;
                            int dstDi = (insertIdx < (int)itemRects.size()) ? itemRects[insertIdx].di
                                : (itemRects[acctLast].di + 1);

                            if (srcDi != dstDi && srcDi >= 0 && srcDi < (int)g_CharDisplayOrder.size()) {
                                int movedIdx = g_CharDisplayOrder[srcDi];
                                g_CharDisplayOrder.erase(g_CharDisplayOrder.begin() + srcDi);
                                int finalPos = (srcDi < dstDi) ? dstDi - 1 : dstDi;
                                if (finalPos > (int)g_CharDisplayOrder.size())
                                    finalPos = (int)g_CharDisplayOrder.size();
                                g_CharDisplayOrder.insert(g_CharDisplayOrder.begin() + finalPos, movedIdx);
                                // Update custom order
                                std::vector<AlterEgo::CharacterIdentity::Address> ordered;
                                for(int idx:g_CharDisplayOrder)if(characters[idx].account_name==srcAcct)
                                    if(const auto address=CharacterAddressFor(characters[idx]))ordered.push_back(*address);
                                if(!AlterEgo::NativeAccounts::SaveCustomOrder(srcAcct,ordered)&&APIDefs)
                                    APIDefs->GUI_SendAlert("Could not save character order.");
                                RebuildCharDisplayOrder(charactersSnapshot);
                            }
                        }
                        g_CharDragSelection={};
                    }
                } else if (ImGui::IsMouseReleased(0)) {
                    g_CharDragSelection={};
                }

                RenderCharacterRosterBlankContext();
                ImGui::EndChild(); // results
                ImGui::EndChild(); // anchored pane

                if(split.Divider("##charlist_splitter",g_CharListWidth))SaveSettings();

                // Detail panel — resolve through display order
                const int selRealIdx=SelectedCharacterIndex(characters);

                AlterEgo::UI::BeginChild("CharDetail", ImVec2(0, 0), true);
                if (selRealIdx >= 0 && selRealIdx < (int)characters.size()) {
                    const auto& ch = characters[selRealIdx];

                    // Fetch details on-demand when character is selected
                    if (!g_DetailsFetched) {
                        FetchDetailsForCharacter(ch);
                        g_DetailsFetched = true;
                    }

                    // Character header — avatar + name + meta (no duplicate emblem at right)
                    {
                        ImVec4 profColor = GetProfessionColor(ch.profession);
                        const float avatarSize = 46.0f;
                        const ImVec2 headerStart = ImGui::GetCursorScreenPos();
                        const float startY = ImGui::GetCursorPosY();
                        const float availW = ImGui::GetContentRegionAvail().x;
                        const float actionWidth = ImMax(ImGui::CalcTextSize("Save").x,ImGui::CalcTextSize("Share").x) +
                            2.0f * ImGui::GetStyle().FramePadding.x + 12.0f;
                        const bool actionsOnRight = availW >= avatarSize + actionWidth + 205.0f;

                        // Avatar (left)
                        ImGui::BeginGroup();
                        RenderCharacterAvatar(ch, avatarSize);
                        ImGui::EndGroup();
                        ImGui::SameLine(0, 10);

                        // Use the available space; the left avatar already
                        // identifies the profession and makes a second emblem redundant.
                        const float middleW = ImMax(1.0f, availW - avatarSize - 18.0f -
                            (actionsOnRight ? actionWidth + 10.0f : 0.0f));
                        ImGui::BeginGroup();
                        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + middleW);
                        ImGui::SetCursorPosY(startY + 2.0f);
                        RenderProfessionCharacterName(ch.name, ch.profession);
                        ImGui::PushID(ch.account_name.c_str());ImGui::PushID(ch.name.c_str());
                        AlterEgo::UI::EntityContext("##character_header_actions",[&]{
                            RenderCharacterIdentityMenuActions(ch.name,ch.account_name,true);
                        });
                        ImGui::PopID();ImGui::PopID();

                        char meta[160];
                        std::string raceUp = ch.race;
                        std::string profUp = ch.profession;
                        for (auto& c : raceUp) c = (char)toupper((unsigned char)c);
                        for (auto& c : profUp) c = (char)toupper((unsigned char)c);
                        snprintf(meta, sizeof(meta), "LV %d  -  %s  -  %s",
                            ch.level, raceUp.c_str(), profUp.c_str());
                        ImGui::TextColored(ImVec4(0.55f, 0.50f, 0.40f, 1.0f), "%s", meta);
                        RenderCharacterHeaderMetadata(ch, middleW);
                        ImGui::PopTextWrapPos();
                        ImGui::EndGroup();

                        // Position the three actions at the top-right, as marked
                        // in the screenshot. In narrow layouts they fall below
                        // the name instead of overlapping or clipping it.
                        const float textBottom = ImGui::GetCursorScreenPos().y;
                        const float actionX = actionsOnRight
                            ? headerStart.x + availW - actionWidth : headerStart.x;
                        const float actionY = actionsOnRight
                            ? headerStart.y : ImMax(textBottom, headerStart.y + avatarSize) + 4.0f;
                        ImGui::SetCursorScreenPos(ImVec2(actionX, actionY));
                        RenderCharacterHeaderActions(ch, actionsOnRight
                            ? actionWidth : ImMin(actionWidth, availW));
                        const float actionsBottom = ImGui::GetCursorScreenPos().y;
                        ImGui::SetCursorScreenPos(ImVec2(headerStart.x,
                            ImMax(ImMax(textBottom, actionsBottom),
                                  headerStart.y + avatarSize) + 4.0f));
                    }

                    RenderCharacterLoadoutSelector(ch);
                    ImGui::Spacing();
                    ImGui::Separator();

                    // Resolve the requested physical build tab against the
                    // current verified identity, not a stale vector position.
                    int petBuildIndex=-1;
                    if(g_PetBuildNavigation){
                        const auto address=CharacterAddressFor(ch);
                        if(address&&address->Reference()==g_PetBuildNavigation->character&&
                            ch.scope_stamps[AlterEgo::CharacterScopes::Index(AlterEgo::CharacterScopes::Builds)]>0)
                            petBuildIndex=AlterEgo::PetOwnership::TabIndex(ch.build_tabs,g_PetBuildNavigation->tab);
                        if(petBuildIndex<0)g_PetBuildNavigation.reset();
                    }
                    // Tab bar: Equipment | Build | Tools | Ranger Pets
                    if (ImGui::BeginTabBar("##detail_tabs")) {
                        if (ImGui::BeginTabItem("Equipment",nullptr,NavigationDetailFlags(g_NavigationView,0))) {
                            if(g_SelectedTab!=0)MarkNavigation();g_SelectedTab = 0;
                            AlterEgo::UI::BeginChild("EquipScroll", ImVec2(0, 0), false);
                            AlterEgo::CharacterDetailView::RenderEquipmentPanel(ch,g_CharacterDetail,CharacterDetailActions());
                            ImGui::EndChild();
                            ImGui::EndTabItem();
                        }
                        if (ImGui::BeginTabItem("Build",nullptr,NavigationDetailFlags(g_NavigationView,1)|(petBuildIndex>=0?ImGuiTabItemFlags_SetSelected:0))) {
                            if(petBuildIndex>=0){
                                MarkNavigation();g_CharacterDetail.buildTab=petBuildIndex;g_PetBuildNavigation.reset();
                            }
                            if(g_SelectedTab!=1)MarkNavigation();g_SelectedTab = 1;
                            AlterEgo::UI::BeginChild("BuildScroll", ImVec2(0, 0), false);
                            AlterEgo::CharacterDetailView::RenderBuildPanel(ch,g_CharacterDetail,CharacterDetailActions());
                            ImGui::EndChild();
                            ImGui::EndTabItem();
                        }
                        if (ImGui::BeginTabItem("Tools",nullptr,NavigationDetailFlags(g_NavigationView,2))) {
                            if(g_SelectedTab!=2)MarkNavigation();g_SelectedTab=2;
                            AlterEgo::UI::BeginChild("ToolsScroll", ImVec2(0, 0), false);
                            AlterEgo::CharacterDetailView::RenderCharacterToolsPanel(ch,CharacterDetailActions());
                            ImGui::EndChild();
                            ImGui::EndTabItem();
                        }
                        if(ch.profession=="Ranger"&&ImGui::BeginTabItem("Pets",nullptr,NavigationDetailFlags(g_NavigationView,3))){
                            if(g_SelectedTab!=3)MarkNavigation();g_SelectedTab=3;
                            AlterEgo::UI::BeginChild("PetsScroll",ImVec2(0,0),false);
                            AlterEgo::CharacterDetailView::RenderCharacterPetsPanel(ch,g_CharacterDetail,CharacterAddressFor(ch),[](const AlterEgo::CharacterIdentity::Ref& character,int tab){g_PetBuildNavigation=PetBuildNavigation{character,tab};});
                            ImGui::EndChild();ImGui::EndTabItem();
                        }
                        ImGui::EndTabBar();
                    }
                } else {
                    if(!g_SelectedCharacter.Empty())ImGui::TextDisabled("Selected character temporarily unavailable.");
                    else ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "Select a character from the list.");
                }
                ImGui::EndChild();
            } else {
                // Empty state: no cached character data yet (new user)
                // Use same width as normal character list panel
                const AlterEgo::UI::SplitPanel split(g_CharListWidth,200.f);

                AlterEgo::UI::BeginAnchoredListPane("CharList", ImVec2(split.left, 0));
                AlterEgo::UI::SearchField("characters", "Search characters...", g_CharSearchBuf);
                const auto charSearchWords=AlterEgo::Search::Words(g_CharSearchBuf);
                AlterEgo::UI::BeginAnchoredListResults();

                // Show pending character names grouped by account
                if (!pendingNames.empty() && AlterEgo::GW2API::IsMultiAccount()) {
                    ImGui::Separator();
                    const auto& accounts = AlterEgo::GW2API::GetAccounts(false);
                    // Sort so current account appears first
                    const std::string& currentAcct = AlterEgo::GW2API::GetCurrentAccountName();
                    std::vector<int> acctOrder(accounts.size());
                    std::iota(acctOrder.begin(), acctOrder.end(), 0);
                    std::stable_partition(acctOrder.begin(), acctOrder.end(),
                        [&](int i) { return accounts[i].name == currentAcct; });
                    for (int ai : acctOrder) {
                        const auto& acct = accounts[ai];
                        if (!g_SelectedAccountFilter.empty() && acct.name != g_SelectedAccountFilter)
                            continue;
                        // Collect chars for this account
                        bool hasChars = false;
                        for (size_t i = 0; i < pendingNames.size(); i++) {
                            if (AlterEgo::GW2API::GetAccountForCharacter(pendingNames[i]) == acct.name &&
                                AlterEgo::CharacterRosterSearch::Matches(charSearchWords,pendingNames[i])) {
                                if (!hasChars) {
                                    hasChars = true;
                                    ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.5f, 1.0f), "%s", acct.display_name.c_str());
                                }
                                ImGui::PushID((int)i);
                                ImGui::Selectable(pendingNames[i].c_str(), false, 0, ImVec2(0, ImMax(20.0f, ImGui::GetTextLineHeight())));
                                ImGui::PopID();
                            }
                        }
                    }
                } else if (!pendingNames.empty()) {
                    for (size_t i = 0; i < pendingNames.size(); i++) {
                        if(!AlterEgo::CharacterRosterSearch::Matches(charSearchWords,pendingNames[i]))continue;
                        ImGui::PushID((int)i);
                        ImGui::Selectable(pendingNames[i].c_str(), false, 0, ImVec2(0, ImMax(20.0f, ImGui::GetTextLineHeight())));
                        ImGui::PopID();
                    }
                }

                RenderCharacterRosterBlankContext();
                ImGui::EndChild(); // results
                ImGui::EndChild(); // anchored pane

                // Detail panel placeholder (right side)
                if(split.Divider("##charlist_empty_splitter",g_CharListWidth))SaveSettings();
                AlterEgo::UI::BeginChild("CharDetailEmpty", ImVec2(0, 0), true);
                if (!pendingNames.empty()) {
                    ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f),
                        "Click ... to select characters to refresh.");
                } else {
                    ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f),
                        "Waiting for character list...");
                }
                ImGui::EndChild();
            }

            ImGui::EndChild();
            RenderCharactersStatusRow();
            // Character refresh selection popup: OpenPopup and BeginPopup share
            // the same parent window scope after the content child has ended.
            if (g_RefreshPopupOpen) {
                ImGui::OpenPopup("Select Characters to Refresh");
                // Top-left of the footer button is the bottom-left pivot of
                // the picker; ImGui clamps it to the available viewport.
                ImGui::SetNextWindowPos(g_RefreshPopupAnchor,ImGuiCond_Appearing,ImVec2(0.f,1.f));
                g_RefreshPopupOpen = false;
            }
            if (ImGui::BeginPopup("Select Characters to Refresh")) {
                ImGui::Text("Select characters to refresh:");
                ImGui::Spacing();
                if(g_RefreshNames.empty()){
                    ImGui::TextWrapped("No verified characters are available. Right-click the character list or footer to refresh the character list.");
                    if(RenderActionButton("Close"))ImGui::CloseCurrentPopup();
                }else{

                if (RenderActionButton("All")) {
                    for (size_t i = 0; i < g_RefreshSelection.size(); i++)
                        g_RefreshSelection[i] = true;
                }
                ImGui::SameLine();
                if (RenderActionButton("None")) {
                    for (size_t i = 0; i < g_RefreshSelection.size(); i++)
                        g_RefreshSelection[i] = false;
                }
                ImGui::SameLine();
                if (RenderActionButton("Lv80")) {
                    const auto cachedCharsSnapshot = AlterEgo::GW2API::GetCharacters();
                    const auto& cachedChars = *cachedCharsSnapshot;
                    for (size_t i = 0; i < g_RefreshNames.size(); i++) {
                        g_RefreshSelection[i] = false;
                        for (const auto& cc : cachedChars) {
                            const auto address=CharacterAddressFor(cc);
                            if(address&&AlterEgo::CharacterIdentity::SameAddress(*address,g_RefreshAddresses[i])&&cc.level==80){
                                g_RefreshSelection[i] = true;
                                break;
                            }
                        }
                    }
                }

                ImGui::Separator();

                AlterEgo::UI::BeginChild("##charCheckList", ImVec2(280, 300), true);
                const auto cachedCharsSnapshot = AlterEgo::GW2API::GetCharacters();
                const auto& cachedChars = *cachedCharsSnapshot;
                for (size_t i = 0; i < g_RefreshNames.size(); i++) {
                    ImGui::PushID((int)i);
                    bool checked = g_RefreshSelection[i];

                    const AlterEgo::Character* cached = nullptr;
                    for (const auto& cc : cachedChars) {
                        const auto address=CharacterAddressFor(cc);
                        if(address&&AlterEgo::CharacterIdentity::SameAddress(*address,g_RefreshAddresses[i])){cached=&cc;break;}
                    }

                    const auto current=AlterEgo::NativeAccounts::ResolveCharacterAddress(g_RefreshAddresses[i].Reference());
                    const bool valid=current&&AlterEgo::CharacterIdentity::SameAddress(*current,g_RefreshAddresses[i]);
                    if(!valid){checked=false;g_RefreshSelection[i]=false;}
                    if(ImGui::Checkbox("##cb",&checked)&&valid)g_RefreshSelection[i]=checked;
                    ImGui::SameLine();
                    if (cached) {
                        ImGui::TextColored(GetProfessionColor(cached->profession), "%s", g_RefreshNames[i].c_str());
                        NameOptionContext(g_RefreshNames[i]);
                        ImGui::SameLine();
                        ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "Lv%d", cached->level);
                    } else {
                        ImGui::Text("%s%s",g_RefreshNames[i].c_str(),valid?"":" (unavailable)");
                        NameOptionContext(g_RefreshNames[i]);
                    }
                    ImGui::PopID();
                }
                ImGui::EndChild();

                int selCount = 0;
                for (bool b : g_RefreshSelection) { if (b) selCount++; }

                ImGui::Spacing();
                char btnLabel[64];
                snprintf(btnLabel, sizeof(btnLabel), "Refresh Selected (%d)", selCount);
                const bool busy=AlterEgo::GW2API::GetFetchStatus()==AlterEgo::FetchStatus::InProgress;
                const bool ready=AlterEgo::GW2API::GetAccountStatus()==AlterEgo::AccountStatus::Ready;
                const bool canRefresh=selCount>0&&!busy&&ready&&!g_RosterNotice.fetching;
                const char* why=!ready?"Link or verify an API account in Nexus options.":
                    (busy||g_RosterNotice.fetching)?"A character or roster request is already in progress.":"Select at least one verified character.";
                if (AlterEgo::UI::AvailableActionButton(btnLabel,AlterEgo::UI::ButtonRole::Standard,canRefresh,why)) {
                    std::vector<AlterEgo::CharacterIdentity::Address> selected;
                    for(size_t i=0;i<g_RefreshAddresses.size();++i)if(g_RefreshSelection[i])
                        selected.push_back(g_RefreshAddresses[i]);
                    std::stable_partition(selected.begin(),selected.end(),[&](const auto& address){
                        return g_SelectedCharacter.Matches(address);
                    });
                    AlterEgo::GW2API::RequestCharacterRefreshAddresses(selected);
                    g_DetailsFetched = false;
                    g_RefreshPopupOpen = false;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (RenderActionButton("Cancel")) {
                    g_RefreshPopupOpen = false;
                    ImGui::CloseCurrentPopup();
                }
                }

                ImGui::EndPopup();
            }

            ImGui::EndTabItem();
            ProcessCharacterLoad();
        }


        // Library, Vault, Clears and Achievements share the same tab dropdown.
        ImGuiTabBar* libraryTabBar = GImGui->CurrentTabBar;
        const ImGuiID previousSelectedTab = libraryTabBar ? libraryTabBar->SelectedTabId : 0;
        ImGuiTabItemFlags libraryFlags = NavigationTabFlags(g_NavigationView,1);
        if(AlterEgo::LibraryRuntime::Draft().mode)Browse().collection=0;
        if (g_SwitchToLibrary) {
            libraryFlags |= ImGuiTabItemFlags_SetSelected;
            g_SwitchToLibrary = false;
        }
        const bool libraryVisible = ImGui::BeginTabItem("Library    ##ae_library_dropdown", nullptr, libraryFlags);
        const ImGuiTabItem* libItem = (libraryTabBar && libraryTabBar->LastTabItemIdx >= 0)
            ? &libraryTabBar->Tabs[libraryTabBar->LastTabItemIdx] : nullptr;
        const ImGuiID libraryTabId = libItem ? libItem->ID : 0;
        HandleTabDropdown(libraryMenu, libraryTabBar, previousSelectedTab,
            libraryTabId, ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
        const bool libraryDirectNavigationClick = libraryMenu.labelClicked;
        if(libraryDirectNavigationClick){
            if(LibraryDraftOpen()){
                if(g_MainTab!=1||Browse().collection!=0){
                    RequestUserNavigation({1,0});
                    if(libraryTabBar)libraryTabBar->NextSelectedTabId=previousSelectedTab;
                }
            }else NavigateToLibraryCollection(0);
        }
        if (libraryVisible) {
            g_MainTab = 1;pageFrame.Observe(1);
            RenderLibraryCollection(mainPageVisit.Generation());

            ImGui::EndTabItem();
        }
        ImGuiTabItemFlags compareTabFlags = NavigationTabFlags(g_NavigationView,5);
        if (g_SwitchToCompare) {
            compareTabFlags = ImGuiTabItemFlags_SetSelected;
            g_SwitchToCompare = false;
        }
        if (ImGui::BeginTabItem("Compare", nullptr, compareTabFlags)) {
            g_MainTab = 5;pageFrame.Observe(5); // Do not renumber existing session tab IDs.
            TickCharacterLoad();
            AlterEgo::UI::BeginChild("##compare_page", ImVec2(0, -AlterEgo::RefreshUI::RowHeight()), false);
            RenderCompareTab(mainPageVisit.Generation());
            ImGui::EndChild();
            RenderCompareStatusRow();
            ImGui::EndTabItem();
            ProcessCharacterLoad();
        }

        auto inventoryFlags=NavigationTabFlags(g_NavigationView,7);
        if(g_SwitchToInventory){inventoryFlags|=ImGuiTabItemFlags_SetSelected;g_SwitchToInventory=false;}
        ImGuiTabBar* inventoryBar=GImGui->CurrentTabBar;
        const ImGuiID beforeInventory=inventoryBar?inventoryBar->SelectedTabId:0;
        const bool inventoryVisible=ImGui::BeginTabItem("Inventory    ##ae_inventory_dropdown",nullptr,inventoryFlags);
        const ImGuiID inventoryId=inventoryBar&&inventoryBar->LastTabItemIdx>=0?inventoryBar->Tabs[inventoryBar->LastTabItemIdx].ID:0;
        HandleTabDropdown(inventoryMenu,inventoryBar,beforeInventory,inventoryId,ImGui::GetItemRectMin(),ImGui::GetItemRectMax());
        if(inventoryMenu.labelClicked){
            if(LibraryDraftOpen()){
                RequestUserNavigation({7});
                if(inventoryBar)inventoryBar->NextSelectedTabId=beforeInventory;
            }else{MarkNavigation();g_SwitchToInventory=true;}
        }
        if(inventoryVisible){
            g_MainTab=7;pageFrame.Observe(7);
            AlterEgo::UI::BeginChild("##inventory_page",ImVec2(0,-AlterEgo::RefreshUI::RowHeight()),false);
            TickCharacterLoad();
            AlterEgo::NativeAccounts::RenderInventory(g_SelectedAccountFilter,SaveSettings,g_InventoryListWidth,mainPageVisit.Generation());
            ImGui::EndChild();
            AlterEgo::NativeAccounts::RenderInventoryStatusRow(g_SelectedAccountFilter);
            ImGui::EndTabItem();
            ProcessCharacterLoad();
        }

        // Disable account-scoped tabs when viewing "All Accounts"
        bool acctTabsDisabled = AlterEgo::GW2API::IsMultiAccount() && g_SelectedAccountFilter.empty();
        const char* acctTabTooltip = "Select a specific account to use this tab.";

        ImGuiTabItemFlags skinTabFlags = NavigationTabFlags(g_NavigationView,2);
        if (g_SwitchToSkinventory && !acctTabsDisabled) {
            skinTabFlags = ImGuiTabItemFlags_SetSelected;
            g_SwitchToSkinventory = false;
        }
        if (acctTabsDisabled) {
            AlterEgo::UI::UnavailableTabButton("Skins",acctTabTooltip);
        } else {
            if(ImGui::BeginTabItem("Skins",nullptr,skinTabFlags)) {
                g_MainTab = 2;pageFrame.Observe(2,skinventoryAvailable);
                ReplayStartupFeatureIntent(2);
                if(skinventoryAvailable){
                    AlterEgo::UI::BeginChild("##skinventory_page", ImVec2(0, -AlterEgo::RefreshUI::RowHeight()), false);
                    RenderSkinventory(mainPageVisit.Generation());
                    ImGui::EndChild();
                    RenderSkinventoryStatusRow();
                }else RenderStartupDomainStatus(AlterEgo::Startup::Domain::Skinventory,"Skins");
                ImGui::EndTabItem();
            }
        }

        if (acctTabsDisabled) {
            AlterEgo::UI::UnavailableTabButton("Wizard's Vault",acctTabTooltip);
            AlterEgo::UI::UnavailableTabButton("Clears",acctTabTooltip);
        } else {
            ImGuiTabBar* accountTabBar = GImGui->CurrentTabBar;
            ImGuiID beforeVault = accountTabBar ? accountTabBar->SelectedTabId : 0;
            const bool vaultVisible = ImGui::BeginTabItem("Wizard's Vault    ##ae_vault_dropdown",nullptr,NavigationTabFlags(g_NavigationView,3));
            const ImGuiID vaultId = accountTabBar && accountTabBar->LastTabItemIdx >= 0
                ? accountTabBar->Tabs[accountTabBar->LastTabItemIdx].ID : 0;
            if(completionAvailable)HandleTabDropdown(vaultMenu, accountTabBar, beforeVault, vaultId,
                ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
            if (vaultVisible) {
                g_MainTab = 3;pageFrame.Observe(3,completionAvailable); // Keep original session tab ID.
                if(completionAvailable){
                    vaultDemand.visible=g_WindowVisible;
                    RenderVault();
                    RenderVaultStatusRow();
                }else RenderStartupDomainStatus(!achievementsAvailable?AlterEgo::Startup::Domain::Achievements:AlterEgo::Startup::Domain::WikiFallback,!achievementsAvailable?"Completion definitions":"Wiki references");
                ImGui::EndTabItem();
            }
            ImGuiID beforeClears = accountTabBar ? accountTabBar->SelectedTabId : 0;
            const bool clearsVisible = ImGui::BeginTabItem(AlterEgo::CompletionUIIds::ClearsTab,nullptr,NavigationTabFlags(g_NavigationView,6));
            const ImGuiID clearsId = accountTabBar && accountTabBar->LastTabItemIdx >= 0
                ? accountTabBar->Tabs[accountTabBar->LastTabItemIdx].ID : 0;
            if(completionAvailable)HandleTabDropdown(clearsMenu, accountTabBar, beforeClears, clearsId,
                ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
            if (clearsVisible) {
                g_MainTab = 6;pageFrame.Observe(6,completionAvailable); // New session ID; do not renumber older tabs.
                if(completionAvailable){RenderClears();RenderClearsStatusRow();}
                else RenderStartupDomainStatus(!achievementsAvailable?AlterEgo::Startup::Domain::Achievements:AlterEgo::Startup::Domain::WikiFallback,!achievementsAvailable?"Completion definitions":"Wiki references");
                ImGui::EndTabItem();
            }
        }

        if (acctTabsDisabled) {
            AlterEgo::UI::UnavailableTabButton("Achievements",acctTabTooltip);
        } else {
            ImGuiTabBar* achTabBar = GImGui->CurrentTabBar;
            const ImGuiID beforeAchievements = achTabBar ? achTabBar->SelectedTabId : 0;
            const bool achievementsVisible = ImGui::BeginTabItem("Achievements    ##ae_achievements_dropdown",nullptr,NavigationTabFlags(g_NavigationView,4));
            const ImGuiID achievementsId = achTabBar && achTabBar->LastTabItemIdx >= 0
                ? achTabBar->Tabs[achTabBar->LastTabItemIdx].ID : 0;
            if(achievementsAvailable)HandleTabDropdown(achievementsMenu, achTabBar, beforeAchievements,
                achievementsId, ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
            if (achievementsVisible) {
                g_MainTab = 4;pageFrame.Observe(4,achievementsAvailable);
                ReplayStartupFeatureIntent(4);
                if(achievementsAvailable){
                    AlterEgo::UI::BeginChild("##achievements_page", ImVec2(0, -AlterEgo::RefreshUI::RowHeight()), false);
                    RenderAchievements(mainPageVisit.Generation());
                    ImGui::EndChild();
                    RenderAchievementsStatusRow();
                }else RenderStartupDomainStatus(AlterEgo::Startup::Domain::Achievements,"Achievements");
                ImGui::EndTabItem();
            }
        }

        if(ImGui::BeginTabItem("Statistics",nullptr,NavigationTabFlags(g_NavigationView,StatisticsPage))){
            g_MainTab=StatisticsPage;pageFrame.Observe(StatisticsPage);
            TickCharacterLoad();
            RenderStatisticsPage(mainPageVisit.Generation());ImGui::EndTabItem();
            ProcessCharacterLoad();
        }

        // Native tab selection is queued by ImGui until the following frame.
        // Hold that selection while a draft owns the current destination.
        if(LibraryDraftOpen()&&GImGui->CurrentTabBar){
            auto* bar=GImGui->CurrentTabBar;
            const ImGuiID next=bar->NextSelectedTabId;
            if(next&&bar->SelectedTabId&&next!=bar->SelectedTabId){
                const char* names[]={"Characters    ##ae_characters_dropdown","Library    ##ae_library_dropdown","Skins",
                    "Wizard's Vault    ##ae_vault_dropdown","Achievements    ##ae_achievements_dropdown",
                    "Compare",AlterEgo::CompletionUIIds::ClearsTab,"Inventory    ##ae_inventory_dropdown","Statistics"};
                for(int page=0;page<9;++page)if(next==ImGui::GetID(names[page])){
                    // Creation/import may intentionally enter the new inline
                    // draft from another page; do not cancel its launch.
                    if(!(page==1&&AlterEgo::LibraryRuntime::Draft().mode&&g_MainTab!=1&&!ImGui::IsMouseClicked(ImGuiMouseButton_Left))){
                        RequestUserNavigation({page,page==1?0:-1});
                        bar->NextSelectedTabId=bar->SelectedTabId;
                    }
                    break;
                }
            }
        }
        // Group boundaries are drawn in existing tab gaps, never as tabs.
        // The Vault ID differs in All Accounts mode (nonselecting tab button).
        const ImGuiID vaultGroupId=ImGui::GetID(acctTabsDisabled?"Wizard's Vault":"Wizard's Vault    ##ae_vault_dropdown");
        AlterEgo::UI::TabGroupDividerBefore(GImGui->CurrentTabBar,inventoryId);
        AlterEgo::UI::TabGroupDividerBefore(GImGui->CurrentTabBar,vaultGroupId);
        AlterEgo::UI::TabGroupDividerBefore(GImGui->CurrentTabBar,ImGui::GetID("Statistics"));

        // Navigation history preserves the selected destination across closure.
        // Freshness entry is instead driven by actual visible page visits.
        // Trigger after rendering so reset and account-switch checks run first.
        static int s_previousNavigatedMainTab = -1;
        if (pageFrame.page>=0&&g_WindowVisible) {
            if(pageFrame.page!=s_previousNavigatedMainTab){
                if(s_previousNavigatedMainTab>=0&&!g_NavigationView.restore&&!g_AccountFallbackNavigation)MarkNavigation();
                if(pageFrame.page==0)g_AccountFallbackNavigation=false;
                s_previousNavigatedMainTab=pageFrame.page;
            }
            if(pageFrame.entered){
                if(pageFrame.page==3)RefreshVaultOnEntry();
                else if(pageFrame.page==6)RefreshClearsOnEntry();
            }
        }
        ImGui::EndTabBar();
        // Live identity discovery is visible-window demand, independent of
        // which page is open. Retain the existing opt-in and retry gate.
        if(g_MainTab==7)
            AlterEgo::NativeAccounts::PollObservedIdentity(g_CurrentCharName,true);
        AlterEgo::NativeAccounts::PollObservedIdentity(g_CurrentCharName);

        if(characterMenu.requestOpen)ImGui::OpenPopup("Characters menu##ae_main");
        ImGui::SetNextWindowPos(characterMenu.anchor,ImGuiCond_Appearing);
        if(ImGui::BeginPopup("Characters menu##ae_main")){
            namespace Order=AlterEgo::CharacterOrder;
            bool chosen=false;
            const bool hovered=TabDropdownMenuHovered();
            ImGui::TextDisabled("Sort by");
            const std::pair<int,const char*> modes[]={{Sort_LastLogin,"Last Login"},{Sort_Name,"Alphabetical"},{Sort_Custom,"Custom"}};
            for(const auto& [mode,label]:modes){
                if(ImGui::MenuItem(label,nullptr,g_CharSortMode==mode)){
                    if(g_CharSortMode!=mode){
                        g_CharSortMode=mode;g_CharSortAscending=Order::DefaultDirection;
                        RebuildCharDisplayOrder();SaveCharSortConfig();
                    }
                    chosen=true;
                }
            }
            ImGui::Separator();
            const bool directionEnabled=g_CharSortMode!=Sort_Custom;
            const bool ascending=Order::Ascending(g_CharSortMode,g_CharSortAscending);
            for(const bool asc:{true,false}){
                if(ImGui::MenuItem(asc?"Ascending":"Descending",nullptr,directionEnabled&&ascending==asc,directionEnabled)){
                    if(ascending!=asc){
                        g_CharSortAscending=Order::DirectionForAscending(g_CharSortMode,asc);
                        RebuildCharDisplayOrder();SaveCharSortConfig();
                    }
                    chosen=true;
                }
            }
            ImGui::Separator();
            bool rosterHovered=false;
            if(ImGui::BeginMenu("Roster Appearance")){
                rosterHovered=TabDropdownMenuHovered();
                if(AlterEgo::SettingsView::RenderRosterAppearance({g_CompactCharList,g_ShowCraftingIcons,
                    g_ShowAge,g_ShowPlaytime,g_ShowLastLogin,g_BirthdayMode},true)){
                    SaveSettings();chosen=true;
                }
                ImGui::EndMenu();
            }
            FinishTabDropdown(characterMenu,chosen,hovered,rosterHovered);ImGui::EndPopup();
        }
        SyncTabDropdownOpen(characterMenu,"Characters menu##ae_main");

        if(inventoryMenu.requestOpen)ImGui::OpenPopup("Inventory menu##ae_main");
        ImGui::SetNextWindowPos(inventoryMenu.anchor,ImGuiCond_Appearing);
        if(ImGui::BeginPopup("Inventory menu##ae_main")){
            bool chosen=false,subHovered=false;const bool hovered=TabDropdownMenuHovered();
            namespace Inventory=AlterEgo::NativeAccounts;
            auto prefs=Inventory::GetInventoryPreferences();
            const char* modes[]={"View as List","View as Groups","View as Inventory"};
            for(int mode=0;mode<3;++mode)if(ImGui::MenuItem(modes[mode],nullptr,prefs.presentation==mode)){
                if(g_MainTab!=7&&LibraryDraftOpen())RequestUserNavigation({7,-1,0,mode});
                else{
                    if(g_MainTab!=7){MarkNavigation();g_SwitchToInventory=true;}
                    prefs.presentation=mode;Inventory::SetInventoryPreferences(prefs);SaveSettings();
                }
                chosen=true;
            }
            if(g_MainTab==7&&prefs.presentation==2){
                const auto storage=Inventory::InventoryContextStorage();
                if(storage=="Wallet"){
                    ImGui::Separator();
                    if(ImGui::MenuItem("In-game order",nullptr,!prefs.walletAlphabetical)){prefs.walletAlphabetical=false;Inventory::SetInventoryPreferences(prefs);SaveSettings();chosen=true;}
                    if(ImGui::MenuItem("Alphabetical",nullptr,prefs.walletAlphabetical)){prefs.walletAlphabetical=true;Inventory::SetInventoryPreferences(prefs);SaveSettings();chosen=true;}
                }else if(storage=="Bags"||storage=="Bank"){
                    ImGui::Separator();
                    auto& combined=storage=="Bags"?prefs.combineBags:prefs.combineBank;
                    if(ImGui::MenuItem(storage=="Bags"?"Separate bags":"Separate bank sections",nullptr,!combined)){
                        combined=false;Inventory::SetInventoryPreferences(prefs);SaveSettings();chosen=true;
                    }
                    if(ImGui::MenuItem(storage=="Bags"?"Combined bags":"Combined bank sections",nullptr,combined)){
                        combined=true;Inventory::SetInventoryPreferences(prefs);SaveSettings();chosen=true;
                    }
                }
            }
            FinishTabDropdown(inventoryMenu,chosen,hovered,subHovered);ImGui::EndPopup();
        }
        SyncTabDropdownOpen(inventoryMenu,"Inventory menu##ae_main");

        // Render OpenPopup and BeginPopup together in the stable main-window
        // scope, *after* EndTabBar. This works when Library itself is selected.
        if (libraryMenu.requestOpen)
            ImGui::OpenPopup("Library menu##ae_main");
        ImGui::SetNextWindowPos(libraryMenu.anchor, ImGuiCond_Appearing);
        if (ImGui::BeginPopup("Library menu##ae_main")) {
            bool libraryActionSelected = false;
            bool libraryMouseOverSubmenu = false;
            const ImVec2 menuPos = ImGui::GetWindowPos();
            const ImVec2 menuSize = ImGui::GetWindowSize();
            const bool libraryMouseOverMenu = ImGui::IsMouseHoveringRect(
                menuPos, ImVec2(menuPos.x + menuSize.x, menuPos.y + menuSize.y), false);
            AlterEgo::UI::MenuSectionHeading("COLLECTIONS");
            // Only the actually visible collection is checked. Merely opening
            // this dropdown from another tab does not select either collection.
            const bool onBuilds = g_MainTab == 1 && Browse().collection == 0;
            const bool onFashion = g_MainTab == 1 && Browse().collection == 1;
            const bool onComponents = g_MainTab == 1 && Browse().collection == 2;

            // The Builds label is a navigation target; its separate, right-
            // hand arrow opens a collection-specific flyout. Do not turn the
            // entire row into a submenu, or direct navigation stops working.
            const auto buildsFlyout=AlterEgo::UI::TabFlyoutRow("Loadouts##ae_library_collection",
                onBuilds,"##ae_builds_actions","Builds actions##ae_library");
            const bool buildsClicked=buildsFlyout.clicked;
            if (buildsClicked) {
                libraryActionSelected = true;
                if(LibraryDraftOpen())RequestUserNavigation({1,0});
                else{NavigateToLibraryCollection(0);if(libraryTabBar)libraryTabBar->NextSelectedTabId=libraryTabId;}
                ImGui::CloseCurrentPopup();
            }

            ImGui::SetNextWindowPos(buildsFlyout.anchor,ImGuiCond_Appearing);
            if (ImGui::BeginPopup("Builds actions##ae_library")) {
                const ImVec2 subPos = ImGui::GetWindowPos();
                libraryMouseOverSubmenu = ImGui::IsMouseHoveringRect(subPos,
                    ImVec2(subPos.x + ImGui::GetWindowSize().x,
                           subPos.y + ImGui::GetWindowSize().y), false);
                if (ImGui::MenuItem("New",nullptr,false)) {
                    OpenNewBuildDialog();
                    libraryActionSelected = true;
                    // The parent menu should also close when launching New.
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
            const auto selectCollection=[&](int collection){
                libraryActionSelected=true;
                if(LibraryDraftOpen())RequestUserNavigation({1,collection});
                else{NavigateToLibraryCollection(collection);if(libraryTabBar)libraryTabBar->NextSelectedTabId=libraryTabId;}
            };
            if(ImGui::MenuItem("Components",nullptr,onComponents))selectCollection(2);
            if(ImGui::MenuItem("Equipment Sets",nullptr,g_MainTab==1&&Browse().collection==3))selectCollection(3);
            if(ImGui::MenuItem("Fashion",nullptr,onFashion))selectCollection(1);

            ImGui::Separator();
            AlterEgo::UI::MenuSectionHeading("TEMPLATE IMPORT");
            if (ImGui::MenuItem("Import from Link / URL",nullptr,false)) {
                libraryActionSelected = true;
                OpenLibraryImport();

            }
            if (ImGui::IsItemHovered())
                AlterEgo::UI::Hint(AlterEgo::BuildRelay::ImportTooltip());

            ImGui::Separator();
            AlterEgo::UI::MenuSectionHeading("LIBRARIES");
            if (ImGui::MenuItem("Import",nullptr,false,preparationSettled)) {
                libraryActionSelected = true;
                BeginLibraryBackupImport();
            }
            if (ImGui::MenuItem("Export",nullptr,false,preparationSettled)) {
                libraryActionSelected = true;
                BeginLibraryBackupExport();
            }
            FinishTabDropdown(libraryMenu, libraryActionSelected,
                libraryMouseOverMenu, libraryMouseOverSubmenu);
            ImGui::EndPopup();
        }
        SyncTabDropdownOpen(libraryMenu, "Library menu##ae_main");

        if (!acctTabsDisabled&&completionAvailable) {
            if (vaultMenu.requestOpen) ImGui::OpenPopup("Vault menu##ae_main");
            ImGui::SetNextWindowPos(vaultMenu.anchor, ImGuiCond_Appearing);
            if (ImGui::BeginPopup("Vault menu##ae_main")) {
                bool chosen = false;
                const bool hovered = TabDropdownMenuHovered();
                if (ImGui::MenuItem("Hide Complete", nullptr, VaultHideComplete())) {
                    ToggleVaultHideComplete();
                    chosen = true;
                }
                if (ImGui::MenuItem("Hide Objective Assistance", nullptr, !ShowVaultAssistance())) {
                    ToggleVaultAssistance();
                    chosen = true;
                }
                ImGui::Separator();
                bool layoutHovered=false;
                chosen=RenderCompletionLayoutMenu(true,layoutHovered)||chosen;
                FinishTabDropdown(vaultMenu, chosen, hovered,layoutHovered);
                ImGui::EndPopup();
            }
            SyncTabDropdownOpen(vaultMenu, "Vault menu##ae_main");

            if (clearsMenu.requestOpen) ImGui::OpenPopup(AlterEgo::CompletionUIIds::ClearsMenu);
            ImGui::SetNextWindowPos(clearsMenu.anchor, ImGuiCond_Appearing);
            if (ImGui::BeginPopup(AlterEgo::CompletionUIIds::ClearsMenu)) {
                bool chosen = false;
                const bool hovered = TabDropdownMenuHovered();
                if (ImGui::MenuItem("Hide Complete", nullptr, ClearsHideComplete())) {
                    ToggleClearsHideComplete();
                    chosen = true;
                }
                if (ImGui::MenuItem("Hide Fractal Next Resets", nullptr, !ShowFractalNextResets())) {
                    ToggleFractalNextResets();
                    chosen = true;
                }
                if(ImGui::MenuItem("Hide Raid Bounty Next Reset",nullptr,!ShowBountyNextReset())){ToggleBountyNextReset();chosen=true;}
                ImGui::Separator();
                bool layoutHovered=false;
                chosen=RenderCompletionLayoutMenu(false,layoutHovered)||chosen;
                FinishTabDropdown(clearsMenu, chosen, hovered,layoutHovered);
                ImGui::EndPopup();
            }
            SyncTabDropdownOpen(clearsMenu, AlterEgo::CompletionUIIds::ClearsMenu);
        }
        if (!acctTabsDisabled&&achievementsAvailable) {
            if (achievementsMenu.requestOpen) ImGui::OpenPopup("Achievements menu##ae_main");
            ImGui::SetNextWindowPos(achievementsMenu.anchor, ImGuiCond_Appearing);
            if (ImGui::BeginPopup("Achievements menu##ae_main")) {
                bool chosen = false;
                const bool hovered = TabDropdownMenuHovered();
                if (ImGui::MenuItem("Show Popout Tracker", nullptr, g_AchView.popoutVisible)) {
                    g_AchView.popoutVisible = !g_AchView.popoutVisible;
                    SaveAchTrackerState();
                    chosen = true;
                }
                if (ImGui::MenuItem("Hide Complete", nullptr, g_AchView.hideCompletedCats)) {
                    g_AchView.hideCompletedCats = !g_AchView.hideCompletedCats;
                    SaveAchTrackerState();
                    chosen = true;
                }
                ImGui::Separator();
                if (ImGui::MenuItem("Refresh Achievement Definitions", nullptr, false, !g_Achievements.NameIndexFetching().load())) {
                    g_Achievements.FetchAchNameIndex(true);
                    chosen = true;
                }
                FinishTabDropdown(achievementsMenu, chosen, hovered);
                ImGui::EndPopup();
            }
            SyncTabDropdownOpen(achievementsMenu, "Achievements menu##ae_main");
        }

    }
    // Backup import/export remains available from every top-level tab.
    if(preparationSettled)RenderLibraryBackupUI({LibraryDraftOpen,
        [] { return SaveSettings() && SaveSession() && SaveAchTrackerState() && SaveCharSortConfig(); },
        [] { return SaveCharacterActivity(true); }, LibraryBackupRestoreCurrentState});
    RenderLibraryEditorsAfterWindow();

    RenderEditorNavigationConfirmation();
    if(g_MainTab!=7&&g_NavigationView.pageRequest!=7)AlterEgo::NativeAccounts::CancelInventorySearchFocus();
    EndNavigationFrame(g_NavigationView,g_MainTab,g_SkinView.activeTab,g_SelectedTab,
        g_SwitchToLibrary||g_SwitchToCompare||g_SwitchToSkinventory||g_SwitchToInventory,
        NavigationBlocked,CaptureNavigation);
    if(g_StartupFeatureIntent&&g_StartupFeatureIntent->visited&&g_MainTab!=g_StartupFeatureIntent->page)g_StartupFeatureIntent.reset();
    if(g_WindowVisible)RenderFastLoadConfirmation();else CancelFastLoadUI();

    ImGui::End();
    AlterEgo::LibraryRuntime::Draft().CommitPending();
}

// --- Options/Settings Render ---

void AddonOptions() {
    AlterEgo::Callbacks::Gate::Lease callbackLease(AlterEgo::Callbacks::Runtime());
    if (!callbackLease||AlterEgo::Background::Workers().Stopping()) return;
    ThemeGuard themeGuard;
    if(!StartupUiReady()){
        if(g_Startup.CoreActivation()==AlterEgo::Startup::CorePhase::Activating||g_Startup.Shortcuts()==AlterEgo::Startup::ShortcutPhase::Activating||g_Startup.Current()==AlterEgo::Startup::Phase::Activating)return;
        if(!AlterEgo::Background::Workers().Stopping()){
            if(g_StartupOptionShortcuts&&g_Startup.Shortcuts()==AlterEgo::Startup::ShortcutPhase::Active){
                ImGui::TextDisabled("Quick Access");
                auto& prefs=*g_StartupOptionShortcuts;
                AlterEgo::SettingsView::RenderShortcutControl("Alter Ego icon",prefs.main,"Toggle the main window.",
                    [](bool visible){g_StartupOptionEdits=true;UpdateMainShortcut(visible,false);});
                AlterEgo::SettingsView::RenderShortcutControl("Inventory icon",prefs.inventory,"Open Inventory and focus search.",
                    [](bool visible){g_StartupOptionEdits=true;UpdateInventoryShortcut(visible);});
                if(g_StartupOptionEdits)ImGui::TextDisabled("Changes applied; saved at normal shutdown or the next settings save.");
                ImGui::Separator();
            }
            RenderStartupStatus();
        }
        return;
    }
    // Options are embedded in a host window: scope only default-face scaling;
    // keep the host options presentation and startup fencing for Windows fonts.
    AlterEgo::Font::RenderScope _fontScope(g_FontConfig);
    if(!AlterEgo::Settings::Qualified(g_SettingsRestore))ImGui::TextWrapped("Saved preferences could not be restored. Preference changes will not be saved until settings are restored.");
    AlterEgo::SettingsView::Render({
        g_AutoRefreshEnabled, g_AutoRefreshOnSpecialization, g_WarnStaleSpecialization,
        g_FastLoadMode, g_ShowQAIcon, g_LoadoutAlertEnabled, g_ShowInventoryQAIcon, g_ChatBuildDetection, g_EventReminderSound, g_CompactCharList,
        g_ShowCraftingIcons, g_ShowAge, g_ShowPlaytime, g_ShowLastLogin,
        g_BirthdayMode, g_FontConfig,
        SaveSettings, TickAutomaticPublicCatalogs, CancelFastLoadUI,
        [](bool visible){if(g_StartupOptionEdits&&g_StartupOptionShortcuts)g_StartupOptionShortcuts->main=visible;UpdateMainShortcut(visible,false);},
        [](bool visible){if(g_StartupOptionEdits&&g_StartupOptionShortcuts)g_StartupOptionShortcuts->inventory=visible;UpdateInventoryShortcut(visible);},
        [](bool enabled){g_ChatDetectionEnabled.store(enabled);},
        []{g_ToastPosX=-1.0f;g_ToastPosY=100.0f;g_ToastPosInitialized=false;},
        {g_StorageMaintenanceResult,g_StorageMaintenancePending,g_StorageMaintenanceMessage,
            []() -> const char* {
                if(!g_ActivityLoadValid)
                    return "Login history could not be loaded from the account registry. The existing database is preserved; recover it with the addon unloaded.";
                if(g_ActivityPersistence.load()==ActivityPersistence::DurableFailed)
                    return "Activity history save failed. Previously committed history is retained; unsaved activity will be retried.";
                if(g_ActivityPersistence.load()==ActivityPersistence::PrivateIncomplete)
                    return "Private activity verification is unavailable or incomplete. Durable login history is retained; unverified scopes will reconcile as required.";
                return nullptr;
            },
            [](AlterEgo::Storage::CacheOperation operation){
                std::string error;
                g_StorageMaintenancePending=AlterEgo::Storage::ScheduleMaintenance(AlterEgo::GW2API::GetDataDirectory(),operation,error);
                g_StorageMaintenanceMessage=g_StorageMaintenancePending?
                    "Scheduled. Restart the game to apply.":error;
            }},g_Startup.State(AlterEgo::Startup::Domain::Skinventory),g_Startup.State(AlterEgo::Startup::Domain::Wiki),g_Startup.State(AlterEgo::Startup::Domain::WikiFallback)
    });
}

// --- Export: GetAddonDef ---

extern "C" __declspec(dllexport) AddonDefinition_t* GetAddonDef() {
    AddonDef.Signature = 0xA17E3E90;  // Unique ID for Alter Ego
    AddonDef.APIVersion = NEXUS_API_VERSION;
    AddonDef.Name = "Alter Ego";
    AddonDef.Version.Major = V_MAJOR;
    AddonDef.Version.Minor = V_MINOR;
    AddonDef.Version.Build = V_BUILD;
    AddonDef.Version.Revision = V_REVISION;
    AddonDef.Author = "PieOrCake.7635";
    AddonDef.Description = "Manage characters, builds, skins, clears, achievements. Native account API key required for authenticated data. Optional - Events:Chat and Events:Alerts";
    AddonDef.Load = AddonLoad;
    AddonDef.Unload = AddonUnload;
    AddonDef.Flags = AF_None;
    AddonDef.Provider = UP_GitHub;
    AddonDef.UpdateLink = "https://github.com/PieOrCake/alter_ego";

    return &AddonDef;
}
