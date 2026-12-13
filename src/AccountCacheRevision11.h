#pragma once
#include "Database.h"

namespace AlterEgo::Cache {
// NULL is historical/unknown; never backfill explicit emptiness from zero.
inline void CharacterBuildEvidenceSchema(Database::Connection& db){
    db.Exec(R"SQL(
ALTER TABLE character_build_tabs ADD COLUMN empty_evidence INTEGER CHECK(empty_evidence BETWEEN 0 AND 4194303);
)SQL");
}
}
