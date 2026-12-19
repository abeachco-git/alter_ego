#pragma once
#include "Database.h"

namespace AlterEgo::Cache {
// Append-only revision definition. Rev 1 and the Rev 2 wallet layout
// remain exact predecessors; do not fold this into their DDL.
inline void LiveConfigurationSchema(Database::Connection& db){
    db.Exec(R"SQL(
CREATE TABLE private_live_configuration_values(
    account TEXT NOT NULL REFERENCES cache_character_identity_state(account) ON DELETE CASCADE,
    character TEXT NOT NULL CHECK(length(character)>0),
    binding_id INTEGER NOT NULL CHECK(binding_id>0),
    binding_revision INTEGER NOT NULL CHECK(binding_revision>=0),
    kind INTEGER NOT NULL CHECK(kind BETWEEN 1 AND 10),
    tab INTEGER NOT NULL CHECK(tab BETWEEN 0 AND 16),
    position INTEGER NOT NULL CHECK(position BETWEEN 0 AND 20),
    dependency INTEGER NOT NULL CHECK(dependency BETWEEN 0 AND 4294967295),
    observed_us INTEGER NOT NULL CHECK(observed_us>0),
    value_count INTEGER NOT NULL CHECK(value_count BETWEEN 1 AND 4),
    value1 INTEGER NOT NULL CHECK(value1 BETWEEN 1 AND 4294967295),
    value2 INTEGER NOT NULL CHECK(value2 BETWEEN 0 AND 4294967295),
    value3 INTEGER NOT NULL CHECK(value3 BETWEEN 0 AND 4294967295),
    value4 INTEGER NOT NULL CHECK(value4 BETWEEN 0 AND 4294967295),
    CHECK((value_count>=2 AND value2>0 OR value_count<2 AND value2=0)
      AND (value_count>=3 AND value3>0 OR value_count<3 AND value3=0)
      AND (value_count=4 AND value4>0 OR value_count<4 AND value4=0)),
    CHECK((kind IN (1,2) AND tab=0 AND position=0 AND dependency=0 AND value_count=1 AND value1<=16)
      OR (kind=3 AND tab>0 AND position BETWEEN 0 AND 2 AND dependency=0 AND value_count=4)
      OR (kind IN (4,6) AND tab>0 AND position=0 AND dependency=0 AND value_count=1)
      OR (kind=5 AND tab>0 AND position BETWEEN 0 AND 2 AND dependency=0 AND value_count=1)
      OR (kind=7 AND tab>0 AND position BETWEEN 1 AND 20 AND dependency=0 AND value_count=1)
      OR (kind=8 AND tab>0 AND position BETWEEN 1 AND 20 AND dependency>0 AND value_count=1)
      OR (kind=9 AND tab>0 AND position BETWEEN 1 AND 20 AND dependency>0 AND value_count<=2)
      OR (kind=10 AND tab>0 AND position BETWEEN 1 AND 20 AND dependency>0 AND value_count<=3)),
    PRIMARY KEY(account,character,kind,tab,position)
) STRICT;
)SQL");
}
}
