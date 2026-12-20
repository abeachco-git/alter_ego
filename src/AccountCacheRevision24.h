#pragma once
#include "Database.h"
namespace AlterEgo::Cache {
inline void LiveArmorySchema(Database::Connection& db){
    db.Exec(R"SQL(
CREATE TABLE private_live_armory_extent(
    account TEXT PRIMARY KEY CHECK(length(account)>0),
    latest_us INTEGER NOT NULL CHECK(latest_us>0),
    complete_us INTEGER NOT NULL CHECK(complete_us>=0 AND complete_us<=latest_us)
) STRICT;
CREATE TABLE private_live_armory_members(
    account TEXT NOT NULL REFERENCES private_live_armory_extent ON DELETE CASCADE,
    item_id INTEGER NOT NULL CHECK(item_id BETWEEN 1 AND 4294967295),
    member_us INTEGER NOT NULL CHECK(member_us>0),
    quantity INTEGER CHECK(quantity BETWEEN 0 AND 4294967295),
    quantity_us INTEGER NOT NULL CHECK(quantity_us>=0 AND quantity_us<=member_us),
    CHECK((quantity IS NULL AND quantity_us=0) OR (quantity IS NOT NULL AND quantity_us>0)),
    PRIMARY KEY(account,item_id)
) STRICT;
)SQL");
}
}
