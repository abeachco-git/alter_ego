#pragma once
#include "Database.h"

namespace AlterEgo::Cache {
// A complete independently qualified positional extent is protective
// evidence, not a current receipt or an API scope success.
inline void LiveStorageCoverageSchema(Database::Connection& db){
    db.Exec(R"SQL(
CREATE TABLE private_live_storage_coverage(
    account TEXT NOT NULL CHECK(length(account)>0),
    scope TEXT NOT NULL CHECK(scope IN ('Bags','Bank','Shared inventory')),
    character TEXT NOT NULL,
    binding_id INTEGER NOT NULL CHECK(binding_id>=0),
    binding_revision INTEGER NOT NULL CHECK(binding_revision>=0),
    observed_us INTEGER NOT NULL CHECK(observed_us>0),
    positions INTEGER NOT NULL CHECK(positions BETWEEN 1 AND 4096),
    CHECK((scope='Bags' AND character<>'' AND binding_id>0)
       OR (scope<>'Bags' AND character='' AND binding_id=0 AND binding_revision=0)),
    PRIMARY KEY(account,scope,character)
) STRICT;
)SQL");
}
}
