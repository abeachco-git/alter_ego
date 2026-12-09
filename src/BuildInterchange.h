#pragma once
#include <cstdint>
#include <string>

namespace AlterEgo {
struct SavedBuild;
enum class GameMode;
namespace LibraryView {
// Wire conversion uses existing qualified metadata; no editor or UI ownership.
const char* ProfessionFromCode(uint8_t code);
bool DecodeBuildLink(const std::string& link,const std::string& name,GameMode mode,SavedBuild& out);
std::string ExportBuildToAE2(const SavedBuild& build);
bool ImportBuildFromAE2(const std::string& ae2code,SavedBuild& out,std::string& error);
// Shared input interpretation and explicit external import commit.
bool ImportSharedBuild(const std::string& input,SavedBuild& out,std::string& error);
int SaveImportedBuild(SavedBuild build,std::string& error);
}
}
