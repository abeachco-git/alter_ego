#pragma once
#include "Database.h"

namespace AlterEgo::Cache {
// Absence of a collection-observation marker in old caches cannot establish
// completeness, even when historical positive socket IDs survive.
inline void CharacterSocketEvidenceSchema(Database::Connection& db){
    db.Exec(R"SQL(
ALTER TABLE character_equipment ADD COLUMN upgrades_observed INTEGER CHECK(upgrades_observed IN (0,1));
ALTER TABLE character_equipment ADD COLUMN infusions_observed INTEGER CHECK(infusions_observed IN (0,1));
)SQL");
}
}
