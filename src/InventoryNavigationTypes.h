#pragma once
#include "CharacterSelectionCore.h"
#include <cstdint>
#include <set>
#include <string>

namespace AlterEgo::NativeAccounts {
struct InventoryNavigation {
    int freshness=0,minQuantity=0,transfer=0;
    uint32_t item=0;
    bool currency=false;
    std::string query,scope,group;
    std::set<std::string> binding,rarity,type;
    NativeInventory::CharacterSelections characters;
};
}
