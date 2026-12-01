#pragma once
// DLL-private state declarations. Definitions remain in GW2API.cpp in their
// original initialization order; there is no additional Library owner.
#include <atomic>
#include <cstdint>
#include <mutex>
namespace AlterEgo::Composable { struct Document; }
namespace AlterEgo::GW2APILibraryState {
extern std::atomic<uint64_t> g_buildLibraryRevision;
extern Composable::Document g_loadoutDocument;
extern bool g_loadoutDocumentLoaded;
extern std::mutex g_loadoutPersistenceMutex;
}
