#pragma once
#include "SnowCrowsImport.h"
#include <cstdint>
#include <optional>
#include <string>

namespace AlterEgo::BuildSourceRuntime {
// Provider download state; all editor admission and library mutation stay on the UI owner.
struct Result {
    bool ready = false;
    bool refresh = false;
    std::string targetId;
    uint64_t revision=0;
    SnowCrows::Page page;
    std::string error;
};

bool Busy();
bool ImportBusy();
std::string NormalizeUrl(const std::string& url);
void Start(const std::string& url,const std::string& refreshId,uint64_t revision);
std::optional<Result> Take();
}
