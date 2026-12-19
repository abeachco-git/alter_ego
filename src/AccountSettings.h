#pragma once
#include "RefreshUI.h"
#include <string>
#include <utility>
#include <vector>
namespace AlterEgo::NativeAccounts::InventorySource {struct ReadModel;}
namespace AlterEgo::NativeAccounts::AccountSettings {
// Internal synchronous form contract. Link consumes and wipes the current
// typed buffer; no persisted credential is returned to the presentation.
struct Actions {
    bool (*busy)();
    void (*link)(char (&key)[256],const std::string& label,const std::string& expected);
    void (*remove)(const std::string& account);
    std::pair<RefreshUI::State,std::string> (*status)();
};
void Render(const InventorySource::ReadModel& view,const std::vector<std::string>& recommended,const Actions& actions);
}
