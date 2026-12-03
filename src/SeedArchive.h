#pragma once
#include "SeedChecksum.h"
#include <filesystem>
#include <string>
namespace AlterEgo::PublicSeed {
inline constexpr size_t MaxSeedArchiveBytes=64u*1024u*1024u;
inline constexpr uintmax_t MaxSeedPayloadBytes=256ull*1024*1024;
// The caller owns a fresh private destination, not an active cache.
std::string ExtractSeedArchive(const std::filesystem::path& archive,
    const std::filesystem::path& database,bool requireChecksum,const SeedCancellation& cancel={});
std::string ParseSeedChecksum(const std::string& contents,const std::string& filename);
}
