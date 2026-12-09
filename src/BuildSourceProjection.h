#pragma once
#include <string>

namespace AlterEgo {
struct BuildGearSlot;
struct SavedBuild;
namespace SnowCrows { struct Page; }
namespace SourceRefresh { struct GearPatch; struct Patch; enum class ItemCompatibility; }
namespace BuildSourceProjection {
// Metadata qualification only; caller owns import generation, drafts and commit admission.
SourceRefresh::ItemCompatibility SourceItemCompatibility(const BuildGearSlot& old,const SourceRefresh::GearPatch& next);
SourceRefresh::Patch ProjectSourcePage(const SnowCrows::Page& page,bool initial=false);
bool SourcePageToSavedBuild(const SnowCrows::Page& page,SavedBuild& result,std::string& error);
}
}
