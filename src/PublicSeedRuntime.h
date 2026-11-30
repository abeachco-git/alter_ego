#pragma once
#include "PublicCatalog.h"
#include "PublicSeedBootstrap.h"
namespace AlterEgo::PublicCatalog {
inline const char* InstallInitialPublicSeed(const std::string& root){
    using namespace PublicSeed;
    switch(InstallSuppliedSeed(std::filesystem::u8path(root))){
    case InstallResult::Installed:return "Verified public seed installed; normal cache freshness applies.";
    case InstallResult::Rejected:return "Public seed rejected or installation failed; normal API fallback available.";
    default:return nullptr;
    }
}
}
