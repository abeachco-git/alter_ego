#pragma once
#include "Database.h"

namespace AlterEgo::Cache {
// Independent protective quantity evidence for an occupied coordinate whose
// latest quantity is unavailable. NULL records a proven occupancy transition,
// not a quantity. Never publish this table as current item data.
inline void LiveStorageQuantityEvidenceSchema(Database::Connection& db){
    db.Exec(R"SQL(
CREATE TABLE private_live_storage_quantity_evidence(
    account TEXT NOT NULL,scope TEXT NOT NULL,character TEXT NOT NULL,
    kind INTEGER NOT NULL CHECK(kind=1),container INTEGER NOT NULL,position INTEGER NOT NULL,
    item_id INTEGER NOT NULL CHECK(item_id BETWEEN 1 AND 4294967295),
    quantity INTEGER CHECK(quantity BETWEEN 1 AND 4294967295),
    observed_us INTEGER NOT NULL CHECK(observed_us>0),
    PRIMARY KEY(account,scope,character,kind,container,position),
    FOREIGN KEY(account,scope,character,kind,container,position)
        REFERENCES private_live_storage_values ON DELETE CASCADE
) STRICT;
)SQL");
}
}
