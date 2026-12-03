#pragma once
#include "UIContentMeasurement.h"
#include "imgui.h"

namespace AlterEgo::UI {
// Sample actual effective font and style, not a preference ID.
// Nexus owns font/atlas memory; addresses are comparison tokens only.
inline MeasurementKey CurrentMeasurementKey(uint64_t contentRevision=0){
    const auto* font=ImGui::GetFont();const auto& style=ImGui::GetStyle();
    const auto scale=ImGui::GetIO().DisplayFramebufferScale;
    MeasurementKey key;
    key.context=ImGui::GetCurrentContext();key.font=font;
    key.glyphs=font->Glyphs.Data;key.glyphCount=font->Glyphs.Size;
    key.atlasTexture=font->ContainerAtlas?font->ContainerAtlas->TexID:nullptr;
    key.contentRevision=contentRevision;
    key.metrics={ImGui::GetFontSize(),font->FontSize,font->Scale,ImGui::GetTextLineHeight(),
        scale.x,scale.y,style.ItemSpacing.x,style.ItemSpacing.y,
        style.ItemInnerSpacing.x,style.ItemInnerSpacing.y,style.CellPadding.x,style.CellPadding.y};
    return key;
}
// Raw CalcTextSize depends on the effective font, not card padding or
// item spacing. Ignore those style inputs for text-only measurements; the
// caller recomputes padding, minimum widths, packing and clipping live.
inline ImVec2 MeasureIntrinsicText(TextMeasurementCache<ImVec2>& cache,const char* text){
    auto key=CurrentMeasurementKey();
    for(size_t i=6;i<key.metrics.size();++i)key.metrics[i]=0.f;
    return cache.Get(key,text,[&]{return ImGui::CalcTextSize(text);});
}
}
