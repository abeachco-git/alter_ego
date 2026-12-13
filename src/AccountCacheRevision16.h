#pragma once
#include "Database.h"

namespace AlterEgo::Cache {
// Append-only revision. Previously overwritten API values are unrecoverable;
// never seed a fallback from a Live winner or assume its omission.
inline void WalletApiFallbackSchema(Database::Connection& db){
    db.Exec(R"SQL(
CREATE TABLE native_wallet_api_fallback(
    account TEXT NOT NULL,currency_id INTEGER NOT NULL CHECK(currency_id BETWEEN 1 AND 4294967295),
    value INTEGER CHECK(value>=0),
    source TEXT NOT NULL CHECK(source IN ('api','api-legacy')),
    observed_us INTEGER NOT NULL CHECK(observed_us>0),
    PRIMARY KEY(account,currency_id),
    FOREIGN KEY(account,currency_id) REFERENCES native_wallet ON DELETE CASCADE
) STRICT;
)SQL");
}
}
