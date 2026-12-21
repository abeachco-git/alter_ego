#pragma once
#include "Database.h"
namespace AlterEgo::Cache {
// Preserve qualified zero separately from historical zero-as-unknown rows.
// The prior quantity evidence table has no dependent children.
inline void LiveStorageKnownZeroSchema(Database::Connection& db){
    db.Exec(R"SQL(
ALTER TABLE private_live_storage_values ADD COLUMN quantity_zero INTEGER NOT NULL DEFAULT 0
    CHECK(quantity_zero IN (0,1) AND (quantity_zero=0 OR (kind=1 AND item_id>0 AND quantity=0)));
ALTER TABLE private_live_storage_quantity_evidence RENAME TO private_live_storage_quantity_evidence_v24;
CREATE TABLE private_live_storage_quantity_evidence(
    account TEXT NOT NULL,scope TEXT NOT NULL,character TEXT NOT NULL,
    kind INTEGER NOT NULL CHECK(kind=1),container INTEGER NOT NULL,position INTEGER NOT NULL,
    item_id INTEGER NOT NULL CHECK(item_id BETWEEN 1 AND 4294967295),
    quantity INTEGER CHECK(quantity BETWEEN 0 AND 4294967295),
    observed_us INTEGER NOT NULL CHECK(observed_us>0),
    PRIMARY KEY(account,scope,character,kind,container,position),
    FOREIGN KEY(account,scope,character,kind,container,position)
        REFERENCES private_live_storage_values ON DELETE CASCADE
) STRICT;
INSERT INTO private_live_storage_quantity_evidence SELECT * FROM private_live_storage_quantity_evidence_v24;
DROP TABLE private_live_storage_quantity_evidence_v24;
)SQL");
}
}
