#pragma once
#include "SeedChecksum.h"
#include <stdexcept>

namespace AlterEgo::PublicSeed {
inline void RequireSeed(bool ok,const char* reason){
    if(!ok)throw std::runtime_error(reason);
}
inline constexpr uintmax_t MaxSeedDatabaseBytes=256ull*1024*1024;
inline constexpr uintmax_t MaxSeedManifestBytes=32ull*1024*1024;
inline bool RegularSeedFile(const std::filesystem::path& path,uintmax_t max){
    namespace fs=std::filesystem;
    return fs::is_regular_file(fs::symlink_status(path))&&fs::file_size(path)>0&&fs::file_size(path)<=max;
}
inline void RequireStandaloneSeedFile(const std::filesystem::path& file){
    namespace fs=std::filesystem;
    for(const auto* suffix:{"-wal","-shm","-journal"}){
        auto side=file;side+=suffix;
        const auto status=fs::symlink_status(side);
        RequireSeed(!fs::exists(status)&&!fs::is_symlink(status),"Unexpected seed sidecar");
    }
}
}
