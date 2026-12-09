#pragma once
#include "StatisticsDashboard.h"
#include "DashboardGridCore.h"

namespace AlterEgo::StatisticsDashboard {
namespace G=DashboardGrid;
inline constexpr int LegacyMosaicColumns=12;
// A whole-number expansion preserves every old anchor/footprint edge and
// vertical span exactly. No historical pixel width/font was persisted; the
// ordinary responsive core reflows these nominal anchors to the live grid.
inline constexpr int MosaicHorizontalScale=3;
inline constexpr int MosaicColumns=LegacyMosaicColumns*MosaicHorizontalScale;
inline constexpr uint32_t MosaicVersion=2,LegacyMosaicVersion=1;
// Account-independent nominal anchors. Each lane has independent vertical
// support; actual content heights are owned by the native adapter.
inline G::Rect DefaultAnchor(uint32_t id){
    switch(id){
    case 4:return {0,0,8,8};
    case 1:return {0,8,8,8};
    case 5:return {0,16,8,6};
    case 7:return {0,22,8,8};
    case 8:return {8,0,4,4};
    case 9:return {8,4,4,4};
    case 0:return {8,8,4,4};
    case 10:return {8,12,4,4};
    case 11:return {8,16,4,4};
    case 3:return {8,20,4,5};
    case 6:return {8,25,4,6};
    default:return {};
    }
}
inline G::Policy CardPolicy(const Preferences& p,uint32_t id){
    G::Policy policy;policy.visible=p.Visible(id);policy.full=p.Full(id);
    return policy;
}
inline std::vector<G::Widget> MosaicWidgets(const Preferences& p,bool applyPreferences){
    std::vector<G::Widget> out;out.reserve(p.order.size());
    const bool custom=p.order!=DefaultOrder;
    for(auto id:p.order){
        auto r=DefaultAnchor(id);
        r.x*=MosaicHorizontalScale;r.w*=MosaicHorizontalScale;
        if(custom){r.x=0;r.y=0;}
        out.push_back({id,r,applyPreferences?CardPolicy(p,id):G::Policy{},custom});
    }
    return out;
}
// Typed unsigned scalar sequence in existing Rev 1 settings owner.
// [version, count, (columns, anchor count, id/x/y/w/h..., footprint
// present, [footprint count, id/x/y/w/h...])...].
// Present empty and absent footprint are distinct. No resolved pixels.
inline std::vector<uint32_t> EncodeMosaic(const std::vector<G::Core::Cache>& caches){
    std::vector<uint32_t> out{MosaicVersion,static_cast<uint32_t>(caches.size())};
    auto append=[&](const G::Layout& l){
        out.push_back(static_cast<uint32_t>(l.size()));
        for(const auto& p:l){
            const auto& r=p.rect;
            out.insert(out.end(),{p.id,static_cast<uint32_t>(r.x),static_cast<uint32_t>(r.y),
                static_cast<uint32_t>(r.w),static_cast<uint32_t>(r.h)});
        }
    };
    for(const auto& c:caches){
        out.push_back(static_cast<uint32_t>(c.columns));append(c.preferred);
        out.push_back(c.footprint?1u:0u);if(c.footprint)append(*c.footprint);
    }
    return out;
}
inline std::optional<std::vector<G::Core::Cache>> DecodeMosaic(const std::vector<uint32_t>& raw){
    constexpr size_t n=DefaultOrder.size(),limit=2+G::MaxColumns*(4+10*n);
    if(raw.size()<2||raw.size()>limit||(raw[0]!=MosaicVersion&&raw[0]!=LegacyMosaicVersion)||
        raw[1]==0||raw[1]>static_cast<uint32_t>(G::MaxColumns))return std::nullopt;
    size_t pos=2;std::vector<G::Core::Cache> caches;caches.reserve(raw[1]);
    auto take=[&]()->std::optional<uint32_t>{if(pos>=raw.size())return std::nullopt;return raw[pos++];};
    auto read=[&](int columns,bool footprint)->std::optional<G::Layout>{
        const auto count=take();if(!count||*count>n||(!footprint&&*count!=n))return std::nullopt;
        G::Layout out;out.reserve(*count);int seen=0;
        for(uint32_t i=0;i<*count;++i){
            auto id=take(),x=take(),y=take(),w=take(),h=take();
            if(!id||!x||!y||!w||!h||!Valid(*id)||(seen&(1<<*id))||
                *x>=static_cast<uint32_t>(columns)||*y>=static_cast<uint32_t>(G::MaxRows)||
                *w==0||*w>static_cast<uint32_t>(columns)||*h==0||*h>static_cast<uint32_t>(G::MaxRows))return std::nullopt;
            seen|=1<<*id;
            G::Rect r{static_cast<int>(*x),static_cast<int>(*y),static_cast<int>(*w),static_cast<int>(*h)};
            if(footprint?!G::InBounds(r,columns):!G::ValidAnchor(r,columns))return std::nullopt;
            out.push_back({*id,r});
        }
        return out;
    };
    for(uint32_t i=0;i<raw[1];++i){
        const auto c=take();
        if(!c||!*c||*c>static_cast<uint32_t>(G::MaxColumns)||
            std::any_of(caches.begin(),caches.end(),[&](const auto& old){return old.columns==static_cast<int>(*c);}))return std::nullopt;
        const auto columns=static_cast<int>(*c);
        auto anchors=read(columns,false);const auto present=take();
        if(!anchors||!present||*present>1)return std::nullopt;
        std::optional<G::Layout> reference;
        if(*present){reference=read(columns,true);if(!reference)return std::nullopt;}
        caches.push_back({columns,std::move(*anchors),std::move(reference)});
    }
    if(pos!=raw.size())return std::nullopt;
    // Production v1 used 1..12 columns. Preserve any valid, unusual wider
    // v1 cache set as-is rather than collide or discard its geometry.
    if(raw[0]==LegacyMosaicVersion&&std::all_of(caches.begin(),caches.end(),
        [](const auto& c){return c.columns<=LegacyMosaicColumns;})){
        const auto expand=[](G::Layout& l){
            for(auto& placed:l){placed.rect.x*=MosaicHorizontalScale;placed.rect.w*=MosaicHorizontalScale;}
        };
        for(auto& c:caches){c.columns*=MosaicHorizontalScale;expand(c.preferred);if(c.footprint)expand(*c.footprint);}
    }
    return caches;
}
// Initial placement priority is distinct from legacy order/migration identity.
// The existing grid chooses first-fit positions in the supplied order.
inline constexpr std::array<uint32_t,11> InitialPriority{7,4,1,11,0,8,9,10,5,3,6};
inline bool ContentMosaic(G::Core& core,int columns,const std::array<G::Rect,12>& sizes){
    if(columns<1||columns>G::MaxColumns)return false;
    std::vector<G::Widget> widgets;widgets.reserve(InitialPriority.size());
    for(auto id:InitialPriority){
        auto r=sizes[id];r.x=r.y=0;
        if(r.w<1||r.w>columns||r.h<1||r.h>G::MaxRows)return false;
        widgets.push_back({id,r,{},true});
    }
    return core.Reset(columns,std::move(widgets),true);
}
inline bool InitialMosaic(G::Core& core,const Preferences& p){
    // Seed hidden identities too; visibility/full width remain live policies.
    return core.Reset(MosaicColumns,MosaicWidgets(p,false));
}
} // namespace AlterEgo::StatisticsDashboard
