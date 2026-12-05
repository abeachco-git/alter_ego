#pragma once

namespace AlterEgo::Storage::Rev1 {
inline constexpr int SchemaVersion=1;

struct PublicDatabaseIdentity {
    int applicationId;
    int schemaVersion;
    const char* filename;
};

inline constexpr PublicDatabaseIdentity ArenaNet{0x4145314e,SchemaVersion,"public_anet.db"};
inline constexpr PublicDatabaseIdentity Wiki{0x4145314b,SchemaVersion,"public_wiki.db"};
}
