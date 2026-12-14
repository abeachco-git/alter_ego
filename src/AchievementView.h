#pragma once
#include "RefreshStatusCore.h"
// Runtime-only achievement presentation. No acquisition or storage ownership.
#include "AchievementPresentationCore.h"
#include "VisibleItemDemand.h"
#include "CacheDatabase.h"
#include <atomic>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace AlterEgo::AchievementRuntime { class Coordinator; }
namespace AlterEgo::AchievementView {
struct AchGroupDef {
    std::string id;            // UUID string
    std::string name;
    std::string description;
    int order = 0;
    std::vector<uint32_t> categories; // category IDs in this group
};

struct AchCategoryDef {
    uint32_t id = 0;
    std::string name;
    std::string description;
    int order = 0;
    std::string icon_url;
    std::vector<uint32_t> achievements; // achievement IDs in this category
};

using AchBitDef = AlterEgo::AchievementDefinitions::Bit;
using AchDef = AlterEgo::AchievementDefinitions::Definition;

using AchProgress = AlterEgo::Cache::AchievementProgress;
struct AchRelatedName { std::string name,icon; };
// Immutable presentation ownership. Definition payloads are shared with the
// canonical catalog; the pointer/name index, group tree and account progress
// are independently revision cached, captured together under the domain lock.
// No renderer keeps a reference to a mutable map or holds the mutex over UI.
struct AchCatalogFrame {
    std::unordered_map<uint32_t,std::shared_ptr<const AchDef>> defs;
    std::unordered_map<uint32_t,std::string> names;
    std::unordered_map<std::string,uint32_t> reverseNames;
};
struct AchGroupsFrame {
    std::vector<AchGroupDef> groups;
    std::unordered_map<uint32_t,AchCategoryDef> categories;
    std::unordered_map<uint32_t,uint32_t> idToCategory;
    std::unordered_set<uint32_t> hiddenCats;
};
struct AchFrame {
    std::shared_ptr<const AchCatalogFrame> catalog;
    std::shared_ptr<const AchGroupsFrame> groups;
    std::shared_ptr<const std::unordered_map<uint32_t,AchProgress>> progress;
    std::shared_ptr<const AlterEgo::Cache::AchievementSnapshot> verifiedProgress;
    uint64_t catalogRevision=0,groupsRevision=0,progressRevision=0;
    std::vector<uint32_t> pinned,activeMain,activeDaily;
    std::string activeEvent;
};

// One resolved account-progress interpretation for all presentation consumers.
inline AchievementPresentation::Progress ResolvedAchievementProgress(const AchFrame& frame,uint32_t id){
    using P=AlterEgo::Cache::AchievementProgress;
    using Progress=AchievementPresentation::Progress;
    Progress source,projection;
    const Progress* verified=nullptr;
    const Progress* projected=nullptr;
    if(frame.verifiedProgress){
        const auto it=frame.verifiedProgress->entries.find(id);
        if(it!=frame.verifiedProgress->entries.end()){
            const auto& p=it->second;source.done=p.done;
            if(p.sourceFields){
                if(*p.sourceFields&P::Current)source.current=p.current;
                if(*p.sourceFields&P::Repeated)source.repeated=p.repeated;
                if(*p.sourceFields&P::Unlocked)source.unlocked=p.unlocked;
            }
            verified=&source;
        }
    }
    if(frame.progress){
        const auto it=frame.progress->find(id);
        if(it!=frame.progress->end()){
            const auto& p=it->second;
            if(p.sourceFields){
                projection.done=p.done;
                if(*p.sourceFields&P::Current)projection.current=p.current;
                if(*p.sourceFields&P::Repeated)projection.repeated=p.repeated;
            }else if(!frame.verifiedProgress){
                // Preserve legacy positive display without inventing zero.
                if(p.done)projection.done=true;
                if(p.current>0)projection.current=p.current;
                if(p.repeated>0)projection.repeated=p.repeated;
            }
            projected=&projection;
        }
    }
    return AchievementPresentation::ResolveProgress(frame.verifiedProgress&&frame.verifiedProgress->fetchedAt>0,verified,projected);
}
// Render-thread-owned controls; preference persistence and navigation remain
// with the application coordinator. Render scopes borrow these references.
struct State {
    bool showCompletedSteps=false;
    std::unordered_set<uint32_t> expandedInList;
    uint32_t navigateToId=0;
    std::string selectedGroupId;
    uint32_t selectedCatId=0;
    char search[128]="";
    bool popoutVisible=false,hideEmptyCats=false,hideCompletedCats=false;
    unsigned detailFilters=0;
    std::unordered_map<uint32_t,bool> expandedInPopout;
    float treeWidth=220.0f,pinnedHeight=200.0f,treeScrollY=0.0f,listScrollY=0.0f;
    bool restoreScroll=false;
};
struct Context {
    State& state;
    const std::map<uint32_t,AchRelatedName>& titleNames;
    const std::map<uint32_t,AchRelatedName>& miniNames;
    bool (*isPinned)(uint32_t);
    void (*togglePin)(uint32_t);
    void (*openInventory)(uint32_t);
    void (*openSkin)(uint32_t);
    std::string (*account)();
    const std::atomic<bool>& nameIndexReady;
    const std::atomic<bool>& nameIndexFetching;
    const std::atomic<bool>& categoryFetching;
    const std::atomic<bool>& progressFetching;
    bool (*savePreferences)();
    void (*selectCategory)(uint32_t,const std::string&);
    void (*movePin)(uint32_t,uint32_t);
    void (*popoutDemand)(bool);
    void (*refreshPinned)();
    RefreshStatus::Scope (*inspectProgress)(int64_t)=nullptr;
};
AchievementPresentation::Progress VerifiedAchievementDetails(const AchFrame& frame,uint32_t id);
bool MatchesFilters(unsigned filters,const AchFrame& frame,uint32_t id);
void RenderStatusRow(AchievementRuntime::Coordinator& coordinator,const State& state,std::string (*accountProvider)());
void RenderBrowser(const Context& view,const AchFrame& frame,uint64_t visit);
void RenderPopout(const Context& view,const AchFrame& frame);
void AchievementNameContextMenu(const std::string& name);
void RenderAchievementObjective(const Context& view,const AchFrame& frame,const AchDef& def,size_t ordinal,bool compact,VisibleItemDemand& itemDemand);
void RenderAchEntry(const Context& view,const AchFrame& frame,uint32_t achId,bool showPinButton,VisibleItemDemand& itemDemand);
}
