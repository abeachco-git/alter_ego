#pragma once
#include "StatisticsCore.h"
#include "StatisticsMosaicImGui.h"
#include "UIContentMeasurement.h"
#include "imgui.h"
#include <functional>
namespace AlterEgo::StatisticsView {
inline constexpr int AllSections=Statistics::AllSections;
struct Actions {
    std::function<void(const Statistics::Row&)> open;
    std::function<ImVec4(const std::string&)> color;
    std::function<void(const std::string&)> professionIcon;
    std::function<bool()> save;
    std::function<void(const Statistics::Row&)> characterActions;
    std::function<void(ImDrawList*,ImVec2,ImVec2,const std::string&,const std::string&)> drawCharacter;
    float characterReserve=0.f;
};
struct Metric {std::string label,value,detail{};int64_t stamp=0;std::string total{};};
struct AccountDisplay {
    std::string id,label;
    std::vector<Metric> profile,progression,storage,collections;
    mutable UI::MeasurementCache<std::array<float,2>> widths;
    mutable UI::MeasurementCache<std::array<float,3>> collectionWidths;
};
struct SortOrder {
    int column=-1;bool ascending=false;
    std::vector<const Statistics::Row*> rows;
};
struct BarDisplay {std::string name,value;float share=0;};
struct ProfessionDisplay {Statistics::Group group;std::array<std::string,4> cells;};
struct CraftDisplay {size_t row=0,craft=0;std::array<std::string,2> cells;};
struct DashboardMeasurements {StatisticsDashboard::Widths header{},body{},height{};};
struct Prepared {
    std::vector<Statistics::Row> rows;
    std::vector<AccountDisplay> accounts;
    Statistics::Report report;
    size_t unknownAccounts=0;
    bool all=false;
    float characterReserve=0.f;
    std::vector<std::array<std::string,9>> characterCells;
    std::vector<std::array<std::string,7>> capacityCells;
    std::array<std::string,5> capacityTotals;
    std::array<size_t,5> capacityKnown{};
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
    int professionColumn=-1,craftColumn=-1;
    bool professionAscending=false,craftAscending=false;
};
Prepared Prepare(Statistics::Projection input);
#ifdef AE_STATISTICS_QUALIFICATION
struct QualificationProfile {
    double bodyUs=0.;int bodyCalls=0;uint32_t activeCard=2;
    std::array<ImGuiID,12> headerIds{},bodyIds{};
    ImRect characterRow{},characterSort{};
    int64_t characterId=0;
    bool characterScroll=false;float characterScrollMax=0.f;
};
void RenderLegacyQualification(Prepared&,StatisticsDashboard::Preferences&,const Actions&,QualificationProfile&);
#endif
struct TableColumnSession {
    ImGuiID nativeId=0;
    int frame=-1;
    StatisticsDashboard::TableColumnOrder applied{};
};
struct PageEditor {
#ifdef AE_STATISTICS_QUALIFICATION
    QualificationProfile profile;
#endif
    DashboardGridImGui::Editor editor;
    std::array<TableColumnSession,4> tableSessions{};
    std::optional<std::vector<uint32_t>> loaded;
    std::array<uint32_t,11> legacyOrder=StatisticsDashboard::DefaultOrder;
    uint64_t scope=0,revision=0;
    bool ready=false,invalidSaved=false,saveFailed=false;
    std::optional<StatisticsDashboard::Preferences> durable;
    void ObserveLoaded(const StatisticsDashboard::Preferences& p){durable=p;saveFailed=false;}
    bool Pending(const StatisticsDashboard::Preferences& p)const{return !durable||!(*durable==p);}
    void ObserveSave(const StatisticsDashboard::Preferences& p,bool success){
        if(success)ObserveLoaded(p);else if(Pending(p))saveFailed=true;
    }
    void Leave(){if(ready)editor.Leave();ready=false;tableSessions={};}
    void ContentChanged(bool scopeChanged){
        if(scopeChanged){Leave();++scope;}
        ++revision;
    }
    // After callback drain: discard native ownership without accessing a
    // potentially retired host ImGui context from the unload thread.
    void Shutdown(){*this=PageEditor{};}
};
DashboardGridImGui::Result Render(Prepared& data,StatisticsDashboard::Preferences& preferences,
    PageEditor& page,const Actions& actions);
}
