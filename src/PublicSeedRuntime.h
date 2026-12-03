#pragma once
#include "PublicCatalog.h"
#include "PublicSeedBootstrap.h"
namespace AlterEgo::PublicCatalog {
inline std::string InstallInitialPublicSeed(const std::string& root){
    using namespace PublicSeed;
    ImportReport report;
    switch(InstallSuppliedSeed(std::filesystem::u8path(root),{},&report)){
    case InstallResult::Installed:return DescribeImport(report);
    case InstallResult::Rejected:return "Public seed rejected or import failed; existing cache retained, normal retrieval available.";
    default:return {};
    }
}
}
