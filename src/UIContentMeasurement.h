#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <utility>
#include <cstddef>
#include <map>
#include <string>
#include <string_view>

namespace AlterEgo::UI {
// Render-thread, caller-owned intrinsic measurements. No global text cache,
// font ownership or available-width key: packing and clipping remain live.
// Content revision must change when the caller mutates measured content;
// immutable visit/projection owners can instead replace the cache itself.
struct MeasurementKey {
    const void* context=nullptr;
    const void* font=nullptr;
    const void* glyphs=nullptr;
    const void* atlasTexture=nullptr;
    int glyphCount=0;
    uint64_t contentRevision=0;
    std::array<float,12> metrics{};
    bool operator==(const MeasurementKey& other)const{
        return context==other.context&&font==other.font&&glyphs==other.glyphs&&
            atlasTexture==other.atlasTexture&&glyphCount==other.glyphCount&&
            contentRevision==other.contentRevision&&metrics==other.metrics;
    }
};
template<class Value> class MeasurementCache {
    std::optional<MeasurementKey> key_;
    std::optional<Value> value_;
public:
    void Reset(){key_.reset();value_.reset();}
    template<class Build> Value& Get(const MeasurementKey& key,Build&& build){
        if(!key_||!value_||!(*key_==key)){
            Reset();value_.emplace(std::forward<Build>(build)());key_=key;
        }
        return *value_;
    }
};
// Exact, unwrapped text metrics, bounded and owned by the visible consumer.
// A changed string selects a different measurement without needing a source
// generation or trusting timestamps. No layout or completion state is stored.
template<class Value,size_t Capacity=512> class TextMeasurementCache {
    static_assert(Capacity>0,"Text measurement cache must have capacity");
    using Entries=std::map<std::string,Value,std::less<>>;
    MeasurementCache<Entries> entries_;
public:
    void Reset(){entries_.Reset();}
    template<class Build> Value Get(const MeasurementKey& key,std::string_view text,Build&& measure){
        auto& entries=entries_.Get(key,[]{return Entries{};});
        const auto found=entries.find(text);
        if(found!=entries.end())return found->second;
        // Avoid unbounded retention or repeated eviction of hot labels.
        // New labels at capacity still receive exact native measurements.
        auto measured=std::forward<Build>(measure)();
        if(entries.size()<Capacity)entries.emplace(std::string(text),measured);
        return measured;
    }
};
}
