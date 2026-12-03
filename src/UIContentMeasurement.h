#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <utility>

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
    template<class Build> const Value& Get(const MeasurementKey& key,Build&& build){
        if(!key_||!value_||!(*key_==key)){
            Reset();value_.emplace(std::forward<Build>(build)());key_=key;
        }
        return *value_;
    }
};
}
