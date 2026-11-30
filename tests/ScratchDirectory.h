#pragma once
#include <chrono>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>

namespace TestSupport {
class ScratchDirectory {
public:
    std::filesystem::path dir;
    explicit ScratchDirectory(const std::string& prefix="ae-test") {
        const auto base=std::filesystem::temp_directory_path();
        const auto tick=std::chrono::steady_clock::now().time_since_epoch().count();
        for(unsigned attempt=0;attempt<100;++attempt) {
            auto candidate=base/(prefix+"-"+std::to_string(tick)+"-"+std::to_string(attempt));
            if(std::filesystem::create_directory(candidate)){dir=std::move(candidate);return;}
        }
        throw std::runtime_error("Cannot reserve unique test directory");
    }
    ~ScratchDirectory(){std::error_code ec;std::filesystem::remove_all(dir,ec);}
    ScratchDirectory(const ScratchDirectory&)=delete;
    ScratchDirectory& operator=(const ScratchDirectory&)=delete;
    std::string path(const char* name)const{return (dir/name).u8string();}
    std::string db()const{return path("library.db");}
};
}
