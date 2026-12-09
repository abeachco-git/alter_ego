#pragma once
#include <nlohmann/json_fwd.hpp>
#include <string>
namespace AlterEgo::LibraryView::ComponentGearEditor {
// Parent editor owns the component draft and exact edit identity. Child
// slot state, picker state and unsaved infusion mode alternatives are private.
struct Context {const std::string& mode;const std::string& id;const std::string& privateOwner;};
void ResetForEditor();
void Discard();
void CloseSlot();
bool SlotOpen();
bool Dirty();
void Render(nlohmann::json& data,const std::string& kind,const std::string& profession,const Context& context);
void RenderSlot(nlohmann::json& data,const std::string& kind,const std::string& profession,const Context& context);
}
