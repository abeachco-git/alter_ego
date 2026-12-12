#pragma once
#include "Database.h"

namespace AlterEgo::Cache {
// Independent positional evidence. No foreign key to an API success row:
// local observations may precede an API retrieval. Account-wide rows are
// independent of character resets; character identity adoption prunes bags.
inline void LiveStorageSchema(Database::Connection& db){
    db.Exec(R"SQL(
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
    CHECK((kind=1 AND capacity=0 AND (item_id=0 AND quantity=0 OR item_id>0 AND quantity>0))
       OR (kind=2 AND scope='Bags' AND container=0 AND quantity=0 AND (item_id>0 OR capacity=0))),
    PRIMARY KEY(account,scope,character,kind,container,position)
) STRICT;
)SQL");
}
}
