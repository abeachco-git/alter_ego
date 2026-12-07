#pragma once
#include "StatisticsCore.h"
#include "StatisticsDashboard.h"
#include "UIContentMeasurement.h"
#include "imgui.h"
#include <functional>
namespace AlterEgo::StatisticsView {
inline constexpr int AllSections=Statistics::AllSections;
struct Actions {
    std::function<void(const Statistics::Row&)> open;
    std::function<ImVec4(const std::string&)> color;
    std::function<void(const std::string&)> professionIcon;
    std::function<void()> save;
    std::function<void(const Statistics::Row&)> characterActions;
};
struct Metric {std::string label,value,detail;int64_t stamp=0;};
struct AccountDisplay {
    std::string id,label;
    std::vector<Metric> profile,progression,storage,collections;
    mutable UI::MeasurementCache<std::array<float,2>> widths;
};
struct SortOrder {
    int column=-1;bool ascending=false;
    std::vector<const Statistics::Row*> rows;
};
struct BarDisplay {std::string name,value;float share=0;};
struct ProfessionDisplay {Statistics::Group group;std::array<std::string,4> cells;};
struct CraftDisplay {size_t row=0,craft=0;std::array<std::string,2> cells;};
struct DashboardMeasurements {StatisticsDashboard::Widths header{},body{};};
struct Prepared {
    std::vector<Statistics::Row> rows;
    std::vector<AccountDisplay> accounts;
    Statistics::Report report;
    size_t unknownAccounts=0;
    bool all=false;
    std::vector<std::array<std::string,9>> characterCells;
    std::vector<std::array<std::string,7>> capacityCells;
    std::array<std::string,6> capacityTotals;
    std::array<size_t,6> capacityKnown{};
    std::vector<Metric> overview;
    SortOrder characterOrder,capacityOrder;
    UI::MeasurementCache<std::array<float,9>> characterWidths;
    UI::MeasurementCache<std::array<float,7>> capacityWidths;
    UI::MeasurementCache<std::array<float,5>> professionWidths;
    UI::MeasurementCache<std::array<float,4>> craftWidths;
    std::vector<BarDisplay> playtimeBars,raceBars,genderBars;
    std::vector<ProfessionDisplay> professions;
    std::vector<CraftDisplay> crafts;
    UI::MeasurementCache<std::array<float,2>> overviewWidths;
    std::array<UI::MeasurementCache<std::array<float,3>>,3> barWidths;
    UI::MeasurementCache<DashboardMeasurements> dashboardWidths;
    StatisticsDashboard::LayoutCache dashboardLayout;
    int professionColumn=-1,craftColumn=-1;
    bool professionAscending=false,craftAscending=false;
};
Prepared Prepare(Statistics::Projection input);
void Render(Prepared& data,StatisticsDashboard::Preferences& preferences,const Actions& actions);
}
