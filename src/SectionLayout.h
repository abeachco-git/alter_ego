#pragma once
#include <algorithm>
#include <cstddef>
#include <vector>
#include <string>

namespace AlterEgo::SectionLayout {
enum class Mode { Automatic, Narrow, Medium, Wide };
inline constexpr const char* Name(Mode mode){
    switch(mode){case Mode::Narrow:return "Narrow";case Mode::Medium:return "Medium";case Mode::Wide:return "Wide";default:return "Automatic";}
}
inline Mode Parse(const std::string& value){
    if(value=="Narrow")return Mode::Narrow;
    if(value=="Medium")return Mode::Medium;
    if(value=="Wide")return Mode::Wide;
    return Mode::Automatic;
}
inline int Limit(Mode mode,int wideLimit=4){
    return mode==Mode::Narrow?1:mode==Mode::Medium?2:std::max(1,wideLimit);
}
inline int Columns(Mode mode,float width,float minimum,float gap,int wideLimit=4){
    const int cap=Limit(mode,wideLimit);
    int count=1;
    while(count<cap && (count+1)*minimum+count*gap<=width)++count;
    return count;
}
struct Card {
    std::size_t index;
    float minimum;
    bool fixed;
    bool visible;
};
struct Placement {
    std::size_t index;
    int row;
    float x, width;
};
struct Layout {
    int rows = 0;
    std::vector<Placement> cards;
};
// Pack visible cards in their original order. Give spare row space only
// to flexible daily cards; the recommended card never grows.
inline Layout Pack(const std::vector<Card>& input, float width, float gap, int maxColumns=0) {
    Layout out;
    if (width <= 0) return out;
    std::vector<Card> row;
    float used = 0;
    auto flush = [&] {
        if (row.empty()) return;
        int flexible = 0;
        for (const auto& c : row) if (!c.fixed) ++flexible;
        const float extra = flexible ? std::max(0.0f, width - used) / flexible : 0.0f;
        float x = 0;
        for (const auto& c : row) {
            const float w = c.minimum + (c.fixed ? 0.0f : extra);
            out.cards.push_back({c.index, out.rows, x, w});
            x += w + gap;
        }
        ++out.rows;
        row.clear();
        used = 0;
    };
    for (auto c : input) {
        if (!c.visible) continue;
        c.minimum = std::clamp(c.minimum, 0.0f, width);
        if (!row.empty() && (used + gap + c.minimum > width || (maxColumns>0 && static_cast<int>(row.size())>=maxColumns))) flush();
        used += (row.empty() ? 0.0f : gap) + c.minimum;
        row.push_back(c);
    }
    flush();
    return out;
}
}
