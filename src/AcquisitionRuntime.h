#pragma once
// Selected-entity runtime adapter. The existing background group, reference
// scope registry, connection owners and status controls remain authoritative.
#include "AcquisitionGraph.h"
#include "RefreshStatusCore.h"
namespace AlterEgo::Acquisition {
enum class Surface { Skins, Inventory };
struct Inspection {
    bool selected=false,busy=false,queued=false,canRefresh=false,partial=false;
    RefreshStatus::Aggregate coverage;
    RefreshStatus::DisplayRows freshness,activity;
};
void BeginFrame();
void EndFrame();
void Reset(); // after workers are joined
void Panel(Surface surface,const Target& target,const std::string& account,bool showHeading=true);
void ManualRefresh(Surface surface);
Inspection Inspect(Surface surface);
}
