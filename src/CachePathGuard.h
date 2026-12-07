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
// Best-effort removal of an empty, classified directory only. Preserve files,
// nonempty directories and redirected paths, including legacy user data.
inline void RemoveEmptyMaintenanceDirectory(const std::filesystem::path& root,
    const std::filesystem::path& relative) noexcept {
    namespace fs=std::filesystem;
    try {
        if(root.empty()||relative.empty())return;
        const auto base=fs::canonical(root);
        CheckMaintenancePath(base,relative);
        std::error_code ec;
        const auto target=base/relative;
        if(fs::is_directory(fs::symlink_status(target,ec))&&!ec)
            fs::remove(target,ec); // Nonrecursive: fails if anything remains.
    }catch(...){}
}
} // namespace AlterEgo::Storage
