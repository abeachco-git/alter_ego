#pragma once
#include "StatisticsCore.h"
#include "imgui.h"
#include <functional>
namespace AlterEgo::StatisticsView {
inline constexpr int AllSections=Statistics::AllSections;
struct Actions {
    std::function<void(const Statistics::Row&)> open;
    std::function<ImVec4(const std::string&)> color;
    std::function<void(const std::string&)> professionIcon;
    std::function<void()> save;
};
void Render(const std::vector<Statistics::Row>& rows,const std::vector<Statistics::AccountRow>& accounts,size_t unknownAccounts,bool allAccounts,int& expanded,const Actions& actions);
}
