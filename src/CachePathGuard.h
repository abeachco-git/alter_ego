#pragma once
#include <filesystem>
#include <stdexcept>

namespace AlterEgo::Storage {
// Reject redirected ancestors before moving a classified path. The root itself
// may be installed via a link; resolve it once and confine operations below it.
inline void CheckMaintenancePath(const std::filesystem::path& base,const std::filesystem::path& relative) {
    namespace fs=std::filesystem;
    auto current=base;
    for(const auto& part:relative) {
        if(part==".."||part=="."||part.empty()||part.has_root_path())
            throw std::runtime_error("Invalid maintenance path");
        current/=part;
        const auto status=fs::symlink_status(current);
        if(fs::is_symlink(status))throw std::runtime_error("Redirected cache path; no maintenance performed there");
        if(!fs::exists(status))break;
        if(fs::canonical(current)!=current)throw std::runtime_error("Redirected cache path");
    }
}
} // namespace AlterEgo::Storage
