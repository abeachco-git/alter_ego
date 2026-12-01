#pragma once
#include <algorithm>
#include <cstddef>
#include <vector>
#include <string>

namespace AlterEgo::SectionLayout {
enum class Mode { Wide, Narrow, Medium }; // Wide is the default, including zero-initialized preferences.
inline constexpr const char* Name(Mode mode){
    switch(mode){case Mode::Narrow:return "Narrow";case Mode::Medium:return "Medium";case Mode::Wide:return "Wide";default:return "Wide";}
}
inline Mode Parse(const std::string& value){
    if(value=="Narrow")return Mode::Narrow;
    if(value=="Medium")return Mode::Medium;
    if(value=="Wide")return Mode::Wide;
    return Mode::Wide; // includes legacy Automatic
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
// Compact single-line grids can reserve a more generous width for three
// columns than for two. Title length is deliberately not an input.
inline int CompactColumns(Mode mode,float width,float minTwo,float minThree,float gap){
    if(mode==Mode::Wide&&Columns(mode,width,std::max(minTwo,minThree),gap,3)==3)return 3;
    return Columns(mode,width,minTwo,gap,2);
}
struct Card {
    std::size_t index;
    float minimum;
    bool fixed;
    bool visible;
};
// One consistent accumulation order for measuring exact-fit chip rows.
inline float RequiredWidth(const std::vector<Card>& cards,float gap){
    double width=0;bool first=true;
    for(const auto& c:cards)if(c.visible){width+=double(c.minimum)+(first?0.0:double(gap));first=false;}
    return static_cast<float>(width);
}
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
inline Layout Pack(const std::vector<Card>& input, float width, float gap, int maxColumns=0, bool alignRight=false, float firstRowReserve=0.f) {
    Layout out;
    if (width <= 0) return out;
    std::vector<Card> row;
    double used = 0;
    const auto reserve=[&]{return out.rows==0?double(std::clamp(firstRowReserve,0.f,width)):0.0;};
    const auto available=[&]{return double(width)-reserve();};
    auto flush = [&] {
        if (row.empty()) return;
        int flexible = 0;
        for (const auto& c : row) if (!c.fixed) ++flexible;
        const double spare=std::max(0.0,available()-used);
        const double extra=flexible?spare/flexible:0.0;
        double x=reserve()+((alignRight&&!flexible)?spare:0.0);
        for (const auto& c : row) {
            const float left=static_cast<float>(std::min(x,double(width)));
            const float w=static_cast<float>(std::clamp(double(c.minimum)+(c.fixed?0.0:extra),0.0,std::max(0.0,double(width)-left)));
            out.cards.push_back({c.index,out.rows,left,w});
            x += w + gap;
        }
        ++out.rows;
        row.clear();
        used = 0;
    };
    for (auto c : input) {
        if (!c.visible) continue;
        c.minimum = std::clamp(c.minimum, 0.0f, width);
        if (!row.empty() && (used + gap + c.minimum > available()+0.001 || (maxColumns>0 && static_cast<int>(row.size())>=maxColumns))) flush();
        // Row zero can contain the label alone when even one chip will not
        // fit beside it. Later rows use the full width.
        if(row.empty()&&reserve()>0.0&&c.minimum>available()+0.001)++out.rows;
        used += double(row.empty() ? 0.0f : gap) + c.minimum;
        row.push_back(c);
    }
    flush();
    return out;
}
}
