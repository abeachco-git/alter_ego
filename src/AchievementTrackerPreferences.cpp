#include "AchievementTrackerPreferences.h"
#include "AchievementRuntime.h"
#include "AchievementView.h"
#include "GW2API.h"
#include <mutex>
namespace AlterEgo::AchievementTrackerPreferences {
bool Save(AchievementRuntime::Coordinator& owner,const AchievementView::State& view,Settings::RestoreState restore,Writer write) {
    if(!AlterEgo::Settings::Qualified(restore))return false;
    const std::string path = "ach_tracked.json";

    nlohmann::json j;
    {
        std::lock_guard<std::recursive_mutex> lock(owner.progress.mutex);
        j["pinned"] = owner.pinned;
        j["popout_visible"] = view.popoutVisible;
        j["show_completed_steps"] = view.showCompletedSteps;
        j["hide_empty_cats"] = view.hideEmptyCats;
        j["hide_completed_cats"] = view.hideCompletedCats;
        j["detail_filters"] = view.detailFilters;
        j["selected_group"] = view.selectedGroupId;
        j["selected_category"] = view.selectedCatId;
        j["tree_width"] = view.treeWidth;
        j["pinned_height"] = view.pinnedHeight;
        j["tree_scroll_y"] = view.treeScrollY;
        j["list_scroll_y"] = view.listScrollY;

        nlohmann::json expanded = nlohmann::json::array();
        for (const auto& [id, exp] : view.expandedInPopout) {
            if (exp) expanded.push_back(id);
        }
        j["expanded_in_popout"] = expanded;
    }

    return write(path,j,restore);
}


Settings::RestoreState Load(AchievementRuntime::Coordinator& owner,AchievementView::State& view) {
    const std::string path = "ach_tracked.json";
    return AlterEgo::Settings::RestoreDocument([&]{
        return AlterEgo::Settings::Load(AlterEgo::GW2API::GetDataDirectory(),path);
    },[&](const nlohmann::json& j){
        std::lock_guard<std::recursive_mutex> lock(owner.progress.mutex);
        if(j.contains("detail_filters"))AlterEgo::Settings::ValidateValue('u',j.at("detail_filters"));
        if (j.contains("pinned") && j["pinned"].is_array()) {
            owner.pinned.clear();
            for (const auto& id : j["pinned"]) owner.pinned.push_back(id.get<uint32_t>());
        }
        view.popoutVisible = j.value("popout_visible", false);
        view.showCompletedSteps = j.value("show_completed_steps", !j.value("show_remaining", true));
        view.hideEmptyCats = j.value("hide_empty_cats", false);
        view.hideCompletedCats = j.value("hide_completed_cats", false);
        view.detailFilters=j.value("detail_filters",0u)&AlterEgo::AchievementPresentation::AllFilters;
        view.selectedGroupId = j.value("selected_group", "");
        view.selectedCatId = j.value("selected_category", 0u);
        view.treeWidth = j.value("tree_width", 220.0f);
        view.pinnedHeight = j.value("pinned_height", 200.0f);
        view.treeScrollY = j.value("tree_scroll_y", 0.0f);
        view.listScrollY = j.value("list_scroll_y", 0.0f);
        if (j.contains("expanded_in_popout") && j["expanded_in_popout"].is_array()) {
            view.expandedInPopout.clear();
            for (const auto& id : j["expanded_in_popout"]) {
                view.expandedInPopout[id.get<uint32_t>()] = true;
            }
        }
        if (view.selectedCatId > 0) view.restoreScroll = true;
    });
}


}
