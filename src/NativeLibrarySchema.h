#pragma once
#include "Database.h"
#include "StoragePaths.h"

namespace AlterEgo::NativeLibrary {

constexpr int kApplicationId = Storage::Rev1::LibraryApplicationId;
constexpr int kSchemaVersion = Storage::Rev1::SchemaVersion;

// Rev 1 creates the current graph directly. The generic migration framework
// remains for future forward upgrades, not historical experimental rebuilds.
void CreateSchema(Database::Connection& db, int version);

} // namespace AlterEgo::NativeLibrary
