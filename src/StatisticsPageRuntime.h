#pragma once
#include "RefreshStatusCore.h"
#include <nlohmann/json.hpp>

namespace AlterEgo::StatisticsPageRuntime {
// Called synchronously by the application render owner. The existing shared
// roster notice is borrowed for this frame; no source ownership is transferred.
void Render(uint64_t visit,const std::string& selectedAccount,bool autoOnSpec,
    RefreshStatus::RosterNotice& rosterNotice,void (*contextMenu)(),bool compact);
void RecordReceipt(RefreshStatus::Receipt receipt);
void WritePreferences(nlohmann::json& j);
void RestorePreferences(const nlohmann::json& j);
void ObserveSave(bool success);
void Reset();
void Shutdown();
}
