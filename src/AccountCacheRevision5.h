#pragma once
#include "Database.h"

namespace AlterEgo::Cache {
// Materials have semantic item IDs and 64-bit quantities, not positional
// coordinates. Preserve exact revision-4 geometry and add a distinct key.
inline void LiveMaterialsSchema(Database::Connection& db){
    db.Exec(R"SQL(
CREATE TABLE private_live_material_values(
    account TEXT NOT NULL CHECK(length(account)>0),
    item_id INTEGER NOT NULL CHECK(item_id BETWEEN 1 AND 4294967295),
    quantity INTEGER NOT NULL CHECK(quantity>=0),
    observed_us INTEGER NOT NULL CHECK(observed_us>0),
    PRIMARY KEY(account,item_id)
) STRICT;
)SQL");
}
}
