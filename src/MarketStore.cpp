#include "MarketStore.h"

namespace AlterEgo::Market {
void CreateSchema(Database::Connection& db,int version){
    if(version!=1)throw Database::Error(SQLITE_ERROR,"Unknown market schema");
    db.Exec(R"SQL(
CREATE TABLE commerce_latest_prices(
 item_id INTEGER PRIMARY KEY CHECK(item_id BETWEEN 1 AND 4294967295),
 fetched_at INTEGER NOT NULL CHECK(fetched_at>0),
 buy INTEGER NOT NULL CHECK(buy BETWEEN 0 AND 2147483647),
 sell INTEGER NOT NULL CHECK(sell BETWEEN 0 AND 2147483647),
 buy_quantity INTEGER NOT NULL CHECK(buy_quantity BETWEEN 0 AND 2147483647),
 sell_quantity INTEGER NOT NULL CHECK(sell_quantity BETWEEN 0 AND 2147483647),
 tradeable INTEGER NOT NULL CHECK(tradeable IN (0,1))) STRICT;
)SQL");
}
}
