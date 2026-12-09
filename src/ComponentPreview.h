#pragma once
#include <nlohmann/json.hpp>
#include <string>
namespace AlterEgo::LibraryView {
using ComponentJson=nlohmann::json;
// Read-only component display; caller owns editor state, navigation and transactions.
std::string ComponentUIShortDescription(const std::string& kind,const ComponentJson& data);
void RenderComponentInventory(const std::string& kind,const ComponentJson& data,const std::string& id);
}
