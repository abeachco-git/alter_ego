#pragma once
#include "Database.h"
namespace AlterEgo::Cache {
inline void LiveWalletCoverageSchema(Database::Connection& db){
    db.Exec(R"SQL(
CREATE TABLE native_wallet_live_coverage(
    account TEXT PRIMARY KEY CHECK(length(account)>0),
    observed_us INTEGER NOT NULL CHECK(observed_us>0),
    complete INTEGER NOT NULL CHECK(complete IN (0,1))
) STRICT;
)SQL");
}
}
