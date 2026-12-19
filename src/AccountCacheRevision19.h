#pragma once
#include "Database.h"

namespace AlterEgo::Cache {
inline void LiveStorageBindingSchema(Database::Connection& db){
    db.Exec(R"SQL(
CREATE TABLE private_live_storage_binding(
    account TEXT NOT NULL,scope TEXT NOT NULL,character TEXT NOT NULL,
    kind INTEGER NOT NULL,container INTEGER NOT NULL,position INTEGER NOT NULL,
    observed_us INTEGER NOT NULL CHECK(observed_us>0),
    item_id INTEGER NOT NULL CHECK(item_id BETWEEN 1 AND 4294967295),
    account_bound INTEGER CHECK(account_bound IN (0,1)),
    character_bound INTEGER CHECK(character_bound IN (0,1)),
    acquire_policy INTEGER CHECK(acquire_policy BETWEEN 0 AND 2),
    use_policy INTEGER CHECK(use_policy BETWEEN 0 AND 2),
    owner TEXT CHECK(owner IS NULL OR (character_bound IS 1 AND length(owner)>0)),
    PRIMARY KEY(account,scope,character,kind,container,position),
    FOREIGN KEY(account,scope,character,kind,container,position)
        REFERENCES private_live_storage_values ON DELETE CASCADE
) STRICT;
)SQL");
}
}
