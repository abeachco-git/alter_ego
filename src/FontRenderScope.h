#pragma once
#include "FontResolve.h"
#include "imgui.h"

namespace AlterEgo::Font {
// ImGui 1.80 / Nexus owns the font atlas and the shared context. Change only
// the effective size for this add-on's synchronous render callback. PushFont
// recomputes FontBaseSize, including the current host scale; restoring the
// scale BEFORE PopFont recomputes the exact host state again. Never mutate
// a host-owned ImFont, rebuild the atlas, or change persistent window scales.
// Every window, child, menu and popup opened within this scope uses the same
// effective font. Construct only inside an active, balanced render callback.
class RenderScope {
    float hostScale_ = 1.0f;
    bool scaled_ = false;
    bool pushed_ = false;
public:
    explicit RenderScope(const Config& cfg, ImFont* custom = nullptr) {
        if (IsDefault(cfg)) {
            const int percent = ClampDefaultScale(cfg.defaultScalePercent);
            if (percent == DefaultScalePercent) return;
            auto& io = ImGui::GetIO();
            hostScale_ = io.FontGlobalScale;
            ImFont* hostFont = ImGui::GetFont();
            io.FontGlobalScale = hostScale_ * (percent / 100.0f);
            scaled_ = true;
            ImGui::PushFont(hostFont);
            pushed_ = true;
        } else if (custom) {
            ImGui::PushFont(custom);
            pushed_ = true;
        }
    }
    ~RenderScope() {
        if (scaled_) ImGui::GetIO().FontGlobalScale = hostScale_;
        if (pushed_) ImGui::PopFont();
    }
    RenderScope(const RenderScope&) = delete;
    RenderScope& operator=(const RenderScope&) = delete;
};
} // namespace AlterEgo::Font
