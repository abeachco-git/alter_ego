#pragma once
#include "ReferenceMetadataCache.h"

namespace AlterEgo {
using nlohmann::json;
// Strip HTML-like tags from GW2 API descriptions.
std::string StripHtmlTags(const std::string& input);
// Parse network data to the durable projection before touching live state.
json ReferenceObservation(Cache::ReferenceDataset dataset,const json& raw);
// Public color API projection; missing material RGB uses the base color.
json DyeObservation(const json& raw);
}
