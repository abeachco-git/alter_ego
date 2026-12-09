#pragma once

namespace AlterEgo::UI {
// Render-thread host style scope; Build captures the current Nexus defaults.
void BuildGW2Theme();
struct ThemeGuard {
    ThemeGuard();
    ~ThemeGuard();
};
}
