#pragma once
#include <nlohmann/json_fwd.hpp>
namespace AlterEgo::LibraryView {struct BrowseState;}
namespace AlterEgo::CompareView {struct State;}
struct SkinventoryViewState;
namespace AlterEgo::SessionPreferences {
// Per-feature codecs borrow the existing session owners. No persistence,
// navigation or default-write admission occurs here.
void WriteLibrary(nlohmann::json& j,const LibraryView::BrowseState& browse);
void ApplyLibrarySession(const nlohmann::json& j,LibraryView::BrowseState& browse);
void WriteCompare(nlohmann::json& j,const CompareView::State& state);
void ReadCompare(const nlohmann::json& j,CompareView::State& state);
void WriteSkins(nlohmann::json& j,const SkinventoryViewState& state);
void ReadSkins(const nlohmann::json& j,SkinventoryViewState& state);
}
