#pragma once
#include "Database.h"

namespace AlterEgo::Cache {
// Only occupied positional observations may carry an unknown quantity (0).
// Known positive counts and explicit empty positions retain their old
// encoding; semantic material balances remain in their independent table.
inline void LiveStorageOptionalQuantitySchema(Database::Connection& db){
    db.Exec(R"SQL(
ALTER TABLE private_live_storage_values RENAME TO private_live_storage_values_v6;
CREATE TABLE private_live_storage_values(
    account TEXT NOT NULL CHECK(length(account)>0),
    scope TEXT NOT NULL CHECK(scope IN ('Bags','Bank','Shared inventory')),
    character TEXT NOT NULL,
    binding_id INTEGER NOT NULL CHECK(binding_id>=0),
    binding_revision INTEGER NOT NULL CHECK(binding_revision>=0),
    kind INTEGER NOT NULL CHECK(kind IN (1,2)),
    container INTEGER NOT NULL CHECK(container BETWEEN 0 AND 4095),
    position INTEGER NOT NULL CHECK(position BETWEEN 0 AND 4095),
    observed_us INTEGER NOT NULL CHECK(observed_us>0),
    item_id INTEGER NOT NULL CHECK(item_id BETWEEN 0 AND 4294967295),
    quantity INTEGER NOT NULL CHECK(quantity BETWEEN 0 AND 4294967295),
    capacity INTEGER NOT NULL CHECK(capacity BETWEEN 0 AND 4096),
    CHECK((scope='Bags' AND character<>'' AND binding_id>0)
       OR (scope<>'Bags' AND character='' AND binding_id=0 AND binding_revision=0 AND kind=1 AND container=0)),
    CHECK((kind=1 AND capacity=0 AND (item_id>0 OR quantity=0))
       OR (kind=2 AND scope='Bags' AND container=0 AND quantity=0 AND (item_id>0 OR capacity=0))),
    PRIMARY KEY(account,scope,character,kind,container,position)
) STRICT;
INSERT INTO private_live_storage_values SELECT * FROM private_live_storage_values_v6;
DROP TABLE private_live_storage_values_v6;
)SQL");
}
}
