#pragma once
#include "CharacterSelectionCore.h"
#include "CatalogEquipmentFilters.h"
#include <cstdint>
#include <set>
#include <string>

namespace AlterEgo::NativeAccounts {
struct InventoryNavigation {
    int transfer=0;
    uint32_t item=0;
    bool currency=false;
    std::string query,scope,group;
    std::set<std::string> binding,rarity,type;
    NativeInventory::CharacterSelections characters;
    CatalogEquipment::Filters equipment;
};
}
