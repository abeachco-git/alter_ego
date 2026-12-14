#pragma once
#include "Database.h"

namespace AlterEgo::Cache {
// Preserve every predecessor row and exact binding sidecar. New typed
// coordinates share the existing configuration owner, identity and clocks.
// Neither migration nor retained evidence asserts a current observation.
inline void LiveExtendedConfigurationSchema(Database::Connection& db){
    db.Exec(R"SQL(
CREATE TEMP TABLE saved_equipment_binding_v20 AS SELECT * FROM private_live_equipment_binding;
DROP TABLE private_live_equipment_binding;
ALTER TABLE private_live_configuration_values RENAME TO private_live_configuration_values_v20;
CREATE TABLE private_live_configuration_values(
    account TEXT NOT NULL REFERENCES cache_character_identity_state(account) ON DELETE CASCADE,
    character TEXT NOT NULL CHECK(length(character)>0),
    binding_id INTEGER NOT NULL CHECK(binding_id>0),
    binding_revision INTEGER NOT NULL CHECK(binding_revision>=0),
    kind INTEGER NOT NULL CHECK(kind BETWEEN 1 AND 24),
    tab INTEGER NOT NULL CHECK(tab BETWEEN 0 AND 16),
    position INTEGER NOT NULL CHECK(position BETWEEN 0 AND 20),
    dependency INTEGER NOT NULL CHECK(dependency BETWEEN 0 AND 4294967295),
    observed_us INTEGER NOT NULL CHECK(observed_us>0),
    value_count INTEGER NOT NULL CHECK(value_count BETWEEN 0 AND 4),
    value1 INTEGER NOT NULL CHECK(value1 BETWEEN 0 AND 4294967295),
    value2 INTEGER NOT NULL CHECK(value2 BETWEEN 0 AND 4294967295),
    value3 INTEGER NOT NULL CHECK(value3 BETWEEN 0 AND 4294967295),
    value4 INTEGER NOT NULL CHECK(value4 BETWEEN 0 AND 4294967295),
    trait1_us INTEGER NOT NULL CHECK(trait1_us BETWEEN 0 AND observed_us),
    trait2_us INTEGER NOT NULL CHECK(trait2_us BETWEEN 0 AND observed_us),
    trait3_us INTEGER NOT NULL CHECK(trait3_us BETWEEN 0 AND observed_us),
    CHECK((kind IN (3,16) AND (
          (kind=3 AND value_count=0 AND value1=0 AND value2=0 AND value3=0 AND value4=0
           AND trait1_us=0 AND trait2_us=0 AND trait3_us=0)
       OR (value_count=4 AND ((kind=3 AND value1>0) OR (kind=16 AND value1=0 AND value2=0 AND value3=0 AND value4=0
           AND (trait1_us>0 OR trait2_us>0 OR trait3_us>0)))
           AND (value2=0 OR trait1_us>0) AND (value3=0 OR trait2_us>0) AND (value4=0 OR trait3_us>0)
           AND value2<=2147483647 AND value3<=2147483647 AND value4<=2147483647)))
      OR (kind NOT IN (3,16) AND trait1_us=0 AND trait2_us=0 AND trait3_us=0
        AND (value_count>=1 AND value1>0 OR value_count=0 AND value1=0)
        AND (value_count>=2 AND value2>0 OR value_count<2 AND value2=0)
        AND (value_count>=3 AND value3>0 OR value_count<3 AND value3=0)
        AND (value_count=4 AND value4>0 OR value_count<4 AND value4=0))),
    CHECK((kind IN (1,2) AND tab=0 AND position=0 AND dependency=0 AND value_count=1 AND value1<=16)
      OR (kind IN (3,16) AND tab>0 AND position BETWEEN 0 AND 2 AND dependency=0 AND value_count IN (0,4))
      OR (kind IN (4,6) AND tab>0 AND position=0 AND dependency=0 AND value_count<=1)
      OR (kind=5 AND tab>0 AND position BETWEEN 0 AND 2 AND dependency=0 AND value_count<=1)
      OR (kind=7 AND tab>0 AND position BETWEEN 1 AND 20 AND dependency=0 AND value_count<=1)
      OR (kind=8 AND tab>0 AND position BETWEEN 1 AND 20 AND dependency>0 AND value_count=1)
      OR (kind=9 AND tab>0 AND position BETWEEN 1 AND 20 AND dependency>0 AND value_count<=2)
      OR (kind=10 AND tab>0 AND position BETWEEN 1 AND 20 AND dependency>0 AND value_count<=3)
      OR (kind=11 AND tab>0 AND (position BETWEEN 1 AND 8 OR position BETWEEN 14 AND 19) AND dependency>0 AND value_count=1)
      OR (kind BETWEEN 12 AND 15 AND tab>0 AND position BETWEEN 1 AND 8 AND dependency>0
          AND ((value_count=2 AND value2=1) OR (value_count=3 AND value2=2 AND value3<=2147483647)))
      OR (kind=17 AND tab>0 AND position BETWEEN 0 AND 4 AND dependency=0 AND value_count<=1)
      OR (kind=18 AND tab>0 AND position BETWEEN 0 AND 3 AND dependency=0 AND value_count<=1)
      OR (kind=19 AND tab>0 AND position BETWEEN 0 AND 1 AND dependency=0 AND value_count=3
          AND value1 BETWEEN 1 AND 3 AND value2 BETWEEN 1 AND 256 AND value3 BETWEEN 1 AND 256
          AND ((value1&1)<>0 OR value2=1) AND ((value1&2)<>0 OR value3=1))
      OR (kind BETWEEN 20 AND 24 AND tab>0 AND position BETWEEN 1 AND 20 AND dependency>0
          AND ((value_count=1 AND value1 IN (1,2,4)) OR (value_count=2 AND value1=3)))),
    PRIMARY KEY(account,character,kind,tab,position)
) STRICT;
INSERT INTO private_live_configuration_values SELECT * FROM private_live_configuration_values_v20;
DROP TABLE private_live_configuration_values_v20;
CREATE TABLE private_live_equipment_binding(
    account TEXT NOT NULL,character TEXT NOT NULL,
    kind INTEGER NOT NULL CHECK(kind=7),tab INTEGER NOT NULL,position INTEGER NOT NULL,
    observed_us INTEGER NOT NULL CHECK(observed_us>0),
    item_id INTEGER NOT NULL CHECK(item_id BETWEEN 1 AND 4294967295),
    account_bound INTEGER CHECK(account_bound IN (0,1)),
    character_bound INTEGER CHECK(character_bound IN (0,1)),
    acquire_policy INTEGER CHECK(acquire_policy BETWEEN 0 AND 2),
    use_policy INTEGER CHECK(use_policy BETWEEN 0 AND 2),
    owner TEXT CHECK(owner IS NULL OR (character_bound IS 1 AND length(owner)>0)),
    PRIMARY KEY(account,character,kind,tab,position),
    FOREIGN KEY(account,character,kind,tab,position)
        REFERENCES private_live_configuration_values ON DELETE CASCADE
) STRICT;
INSERT INTO private_live_equipment_binding SELECT * FROM saved_equipment_binding_v20;
DROP TABLE saved_equipment_binding_v20;
)SQL");
}
}
