#pragma once
// Synchronous component gear projection and presentation, shared by inventory
// and editing. The caller owns all draft data and selection state.
#include <nlohmann/json.hpp>
#include <cstdint>
#include <climits>
#include <functional>
#include <string>
namespace AlterEgo { struct SavedBuild; }
namespace AlterEgo::LibraryView {
using ComponentJson=nlohmann::json;
void ComponentNativeNumber(ComponentJson& data,const char* key,const char* label,int maximum=INT_MAX);
void ComponentNativeText(ComponentJson& data,const char* key,const char* label);

void DemandComponentItemMetadata(const std::string& kind,const ComponentJson& data);
SavedBuild ComponentGearDisplay(const std::string& kind,const ComponentJson& data,const std::string& profession={});
bool ComponentStoredNameActions(const ComponentJson& item,bool configuration=false);
bool ComponentInfusionProjection(const ComponentJson& data,SavedBuild& b);
bool RenderNativeGearFieldCard(const std::string& label,uint32_t icon,bool selected,bool interactive=true,bool reserveIcon=false);
void RenderComponentGearCards(const std::string& kind,const ComponentJson& data,const std::string& profession,
    const std::function<void(const std::string&)>& choose={},const std::function<void(const std::string&)>& context={},
    const std::string& selected={},const std::function<void(const std::string&,int)>& chooseSigil={},
    const SavedBuild* reference=nullptr);
}
