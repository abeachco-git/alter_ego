#pragma once
#include "SectionLayout.h"
#include <chrono>
namespace AlterEgo::NativeProgress {struct Period;}
namespace AlterEgo::VaultView {
// Layout is borrowed so a heading context-menu change applies within this
// render call. The existing preferences owner remains authoritative.
using SectionToggle=bool(*)(int,const char*,const char*,const char*,bool,std::chrono::system_clock::time_point);
void RenderPeriod(int sectionIndex,const char* title,const char* resetLabel,
                  const NativeProgress::Period& period,std::chrono::system_clock::time_point seasonEnd,
                  bool hideComplete,bool showAssistance,const SectionLayout::Mode& layout,SectionToggle toggle);
}
