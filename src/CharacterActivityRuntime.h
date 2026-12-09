#pragma once
#include <cstdint>
#include <string>

namespace AlterEgo {
struct Character;
namespace CharacterActivityRuntime {
enum class ActivityPersistence {Current,PrivateIncomplete,DurableFailed};
void LoadCharacterActivity();
bool SaveCharacterActivity(bool force=false);
void LoadLegacyLoginHistory();
void ImportPortableLoginHistory();
void MigrateLegacyLoginHistory();
// True only when the render-owned projection revision changes.
bool SyncLoginHistory();
uint64_t LoginProjectionRevision();
int64_t LastLogin(const std::string& account,const std::string& name);
int64_t CharacterLastLogin(const Character& ch);
bool ActivityLoadValid();
ActivityPersistence Persistence();
}
}
