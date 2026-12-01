#pragma once
#include "WeaponSkillResolution.h"
namespace AlterEgo::WeaponSkills {
// One immutable-cache adapter shared by existing and future presentation.
// Does not perform I/O; caller uses the existing public definition demand.
Definitions ReadCachedDefinitions(const std::vector<uint32_t>& ids);
}
