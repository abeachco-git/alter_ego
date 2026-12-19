#pragma once
#include "Database.h"
#include <array>
#include <vector>

namespace AlterEgo::Database {
// Cache only canonical DDL, never a live SQLite handle or user data.
template<void (*CreateSchema)(Connection&, int)> void VerifyLayout(Connection& db) {
    constexpr const char* query = "SELECT type,name,tbl_name,coalesce(sql,'') FROM sqlite_schema ORDER BY type,name";
    static const auto expected = [] {
        Timing::Context internal(nullptr); // included in outer schema validation, not a runtime owner open
        Connection canonical(":memory:", Connection::OpenMode::Create);
        CreateSchema(canonical, 1);
        std::vector<std::array<std::string,4>> rows;
        auto q = canonical.Prepare(query);
        while (q.Step()) rows.push_back({q.Text(0),q.Text(1),q.Text(2),q.Text(3)});
        return rows;
    }();
    auto actual = db.Prepare(query);
    for (const auto& row : expected) {
        if (!actual.Step()) throw Error(SQLITE_SCHEMA,"Missing database schema object");
        for (int i=0;i<4;++i)
            if (actual.Text(i)!=row[i]) throw Error(SQLITE_SCHEMA,"Incompatible database schema object");
    }
    if (actual.Step()) throw Error(SQLITE_SCHEMA,"Unexpected database schema object");
}
}
