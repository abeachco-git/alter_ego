#pragma once
#include "Database.h"

namespace AlterEgo::Cache {
// Separate anonymous tier observations from historical parent identity.
// Previously overwritten parent identities cannot be reconstructed.
inline void LiveConfigurationIndependentBuildSchema(Database::Connection& db){
    db.Exec(R"SQL(
ALTER TABLE private_live_configuration_values RENAME TO private_live_configuration_values_v16;
CREATE TABLE private_live_configuration_values(
    account TEXT NOT NULL REFERENCES cache_character_identity_state(account) ON DELETE CASCADE,
    character TEXT NOT NULL CHECK(length(character)>0),
    binding_id INTEGER NOT NULL CHECK(binding_id>0),
    binding_revision INTEGER NOT NULL CHECK(binding_revision>=0),
    kind INTEGER NOT NULL CHECK(kind BETWEEN 1 AND 16),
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
          AND ((value_count=2 AND value2=1) OR (value_count=3 AND value2=2 AND value3<=2147483647)))),
    PRIMARY KEY(account,character,kind,tab,position)
) STRICT;
INSERT INTO private_live_configuration_values
SELECT account,character,binding_id,binding_revision,
    CASE WHEN kind=3 AND value_count=4 AND value1=0 THEN 16 ELSE kind END,
    tab,position,dependency,observed_us,value_count,value1,value2,value3,value4,
    trait1_us,trait2_us,trait3_us FROM private_live_configuration_values_v16;
DROP TABLE private_live_configuration_values_v16;
)SQL");
}
}
