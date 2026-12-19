#pragma once
#include "SettingsStore.h"
namespace AlterEgo::AchievementRuntime {class Coordinator;}
namespace AlterEgo::AchievementView {struct State;}
namespace AlterEgo::AchievementTrackerPreferences {
using Writer=bool(*)(const std::string&,const nlohmann::json&,Settings::RestoreState);
bool Save(AchievementRuntime::Coordinator& owner,const AchievementView::State& view,
    Settings::RestoreState restore,Writer write);
Settings::RestoreState Load(AchievementRuntime::Coordinator& owner,AchievementView::State& view);
}
