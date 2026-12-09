#pragma once
// Shared synchronous skill-icon drawing; internal to editor and weapon reference views.
#include <cstdint>
#include <string>
#include <functional>
namespace AlterEgo::LibraryView {
bool RenderSkillIconCore(uint32_t skill_id, float size, bool editable,bool nameMenu=true,
                                const std::string& fallbackIconUrl={},
                                const char* slotLabel=nullptr,bool emptyKnown=false,bool unresolved=false,
                                bool inspectable=false,const std::function<void()>& related={});
}
