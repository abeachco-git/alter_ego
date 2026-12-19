#pragma once
#include <algorithm>

namespace AlterEgo::UI {
// One measured content block for both compact and expanded roster entries.
// Selectable extends its hit rectangle by half the vertical item spacing;
// center against that actual rectangle, not the submitted height alone.
struct CharacterRosterLayout {
    static constexpr float ProfessionIconSize = 20.f;
    static constexpr float CraftingIconSize = 14.f;
    float textHeight, headerHeight, contentHeight, rowHeight;
    float HeaderTop(float minY, float maxY) const {
        return minY + std::max(0.f, (maxY - minY - contentHeight) * .5f);
    }
    float HeaderCenter(float top) const { return top + headerHeight * .5f; }
    float TextTop(float top) const { return HeaderCenter(top) - textHeight * .5f; }
};

inline CharacterRosterLayout MeasureCharacterRoster(bool compact, float textHeight,
        float lineHeight, int detailLines, bool crafting, float wrappedExtra=0.f) {
    const float header = compact ? textHeight : std::max(textHeight, CharacterRosterLayout::ProfessionIconSize);
    const float craftingExtra = !compact && crafting
        ? std::max(0.f, CharacterRosterLayout::CraftingIconSize - textHeight) : 0.f;
    const float detailHeight = detailLines * lineHeight + std::max(0.f,wrappedExtra);
    const float content = header + detailHeight + craftingExtra;
    const float minimum = (compact ? std::max(18.f, lineHeight) : 28.f) + detailHeight;
    return {textHeight, header, content, std::max(content, minimum)};
}
}
