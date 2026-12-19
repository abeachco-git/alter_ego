#include "../src/NavigationHistory.h"
#include "../src/EditorLifecycle.h"
#include "../src/RecordSelectionCore.h"
#include <vector>
#include <algorithm>
#include <utility>
#include <cassert>
#include <string>
#include <tuple>
struct NavTestState {
    std::string page,id,filter;
    bool SameDestination(const NavTestState& o)const{return page==o.page&&id==o.id;}
};
int case_navigation_history(int,char**){
    // Active-character following is conditional on verified browsing intent,
    // not page visibility, name equality, or a loading-screen observation.
    {
        using namespace AlterEgo::CharacterIdentity;
        const Evidence evidence{"2020-01-01T00:00:00Z","Guardian","Human"};
        const Address a{"account-a","Nul Sul",{1,evidence,1},1};
        const Address b{"account-a","Nuly",{2,evidence,1},1};
        const Address c{"account-a","Other",{3,evidence,1},1};
        const Address otherAccount{"account-b","Nuly",{2,evidence,1},1};
        const auto select=[](const Address& x){return Selection{x.Reference(),x.binding.evidence,x.name,false};};
        ActiveCharacterFollowing follow;
        auto selected=select(a);
        const auto ready=[](){return true;};
        const auto blocked=[](){return false;};
        assert(!follow.Observe(a,selected,{},ready));
        assert(!follow.Observe(std::nullopt,selected,{},ready)&&selected.Matches(a));
        assert(follow.Observe(b,selected,{},ready)&&selected.Matches(b));
        selected=select(c); // inspecting a different character
        assert(!follow.Observe(a,selected,{},ready)&&selected.Matches(c));
        selected=select(a); // selecting active resumes following
        assert(!follow.Observe(a,selected,{},ready));
        assert(!follow.Observe(b,selected,{},blocked)&&selected.Matches(a));
        assert(!follow.Observe(std::nullopt,selected,{},ready)&&selected.Matches(a));
        assert(follow.Observe(b,selected,{},ready)&&selected.Matches(b));
        assert(!follow.Observe(a,selected,{},blocked));
        follow.CancelPending(); // explicit selection of the old character
        assert(!follow.Observe(a,selected,{},ready)&&selected.Matches(b));
        selected=select(a);
        assert(!follow.Observe(otherAccount,selected,"account-a",ready)&&selected.Matches(a));
        assert(!follow.Observe(otherAccount,selected,{},ready)&&selected.Matches(a));
        selected=select(otherAccount);
        assert(follow.Observe(c,selected,{},ready)&&selected.Matches(c));
        auto renamed=c;renamed.name="Renamed";++renamed.binding.revision;
        assert(!follow.Observe(renamed,selected,{},ready)&&selected.Matches(renamed));
        assert(!follow.Observe(a,selected,{},blocked));
        selected=select(b); // navigation changed while deferred
        assert(!follow.Observe(a,selected,{},ready)&&selected.Matches(b));
        selected=select(a);
        assert(!follow.Observe(b,selected,{},blocked));
        assert(follow.Observe(c,selected,{},ready)&&selected.Matches(c));
    }
    // All page IDs: same-tab reopen, continuous rendering and no-tab frames.
    {
        AlterEgo::Navigation::VisiblePageVisit visits;
        for(int page=0;page<9;++page){
            assert(visits.Page()==(page==0?-1:page-1));assert(visits.Observe(page));assert(visits.Page()==page);const auto first=visits.Generation();
            visits.EndFrame();assert(!visits.Observe(page));
            assert(visits.Generation()==first);visits.EndFrame();
            visits.EndFrame(false);assert(visits.Page()==-1);assert(visits.Observe(page));
            assert(visits.Generation()==first+1);visits.EndFrame();
            assert(!visits.Observe(page));visits.EndFrame(false);
            assert(visits.Observe(page));visits.EndFrame();
            visits.EndFrame();assert(visits.Observe(page));visits.EndFrame();
        }
        assert(visits.Observe(2));visits.EndFrame();
        assert(visits.Observe(1));visits.EndFrame();
        assert(visits.Observe(2));visits.EndFrame();
    }
    using AlterEgo::Navigation::MoveUnavailableReason;
    assert(!MoveUnavailableReason(false,false,true,-1));
    assert(std::string(MoveUnavailableReason(false,false,false,-1))=="No previous navigation history.");
    assert(std::string(MoveUnavailableReason(false,false,false,1))=="No subsequent navigation history.");
    assert(std::string(MoveUnavailableReason(false,true,true,1))=="Finish or cancel the current edit/dialog first.");
    assert(std::string(MoveUnavailableReason(true,true,false,-1))=="Navigation restoration is in progress.");
    AlterEgo::Navigation::History<NavTestState> h;
    assert(!h.CanMove(-1)&&!h.CanMove(1));
    h.Observe({"library","loadout-a",""},false);
    h.Observe({"library","loadout-a","PvE"},false);
    h.Observe({"component","relic-x",""},true);
    assert(h.CanMove(-1)&&!h.CanMove(1));
    assert(h.Move(-1)->id=="loadout-a"&&h.Current()->filter=="PvE");
    assert(h.Move(1)->id=="relic-x");
    h.Move(-1);h.Observe({"library","loadout-a","WvW"},true);
    assert(h.CanMove(1));
    h.Observe({"characters","hero",""},true);
    assert(!h.CanMove(1)&&h.Move(-1)->filter=="WvW");
    h.Observe({"library","deleted-fallback",""},false);
    assert(h.CanMove(1)&&h.Move(1)->id=="hero");
    for(int i=0;i<100;++i)h.Observe({"skins",std::to_string(i),""},true);
    int count=0;while(h.Move(-1))++count;assert(count==63);
    h.Clear();assert(h.Empty());
    // A Compare destination carries the selected account/name pair separately
    // from the last resolved target (including Automatic), saved selection,
    // template tabs and display preferences. History must retain each snapshot.
    {
        struct CompareSnapshot {
            std::string id,kind,second,compareTarget,compareAccount,account;
            int buildTab=0,equipTab=0;
            bool manual=false,showMatches=false,exactItems=false;
            bool SameDestination(const CompareSnapshot& o)const {
                return std::tie(id,kind,second,buildTab,equipTab)==
                       std::tie(o.id,o.kind,o.second,o.buildTab,o.equipTab);
            }
        };
        AlterEgo::Navigation::History<CompareSnapshot> compare;
        CompareSnapshot a;
        a.id="Hero";a.kind="account-a";a.second="saved-a";a.manual=true;
        a.compareTarget=a.id;a.compareAccount=a.kind;a.account="account-a";
        a.buildTab=1;a.equipTab=2;a.showMatches=true;
        auto b=a;b.kind="account-b";b.compareAccount=b.kind;b.account=b.kind;
        b.exactItems=true;
        compare.Observe(a,true);compare.Observe(b,true);
        assert(compare.CanMove(-1));
        const auto* back=compare.Move(-1);
        assert(back&&back->id=="Hero"&&back->kind=="account-a"&&back->compareAccount=="account-a");
        assert(back->compareTarget=="Hero"&&back->account=="account-a"&&back->second=="saved-a");
        assert(back->manual&&back->showMatches&&!back->exactItems&&back->buildTab==1&&back->equipTab==2);
        const auto* forward=compare.Move(1);
        assert(forward&&forward->id=="Hero"&&forward->kind=="account-b"&&forward->compareAccount=="account-b");
        assert(forward->compareTarget=="Hero"&&forward->account=="account-b"&&forward->exactItems);
        auto automatic=b;automatic.id.clear();automatic.kind.clear();automatic.second.clear();automatic.manual=false;
        compare.Observe(automatic,true);
        // Automatic resolution changes are observation updates, not navigation.
        automatic.compareTarget="Other";automatic.compareAccount="account-a";
        compare.Observe(automatic,false);
        back=compare.Move(-1);
        assert(back&&back->id=="Hero"&&back->kind=="account-b"&&back->manual);
        forward=compare.Move(1);
        assert(forward&&forward->id.empty()&&forward->kind.empty()&&!forward->manual&&forward->second.empty());
        assert(forward->compareTarget=="Other"&&forward->compareAccount=="account-a");
        compare.Move(-1);
        b.second="saved-b";compare.Observe(b,true);
        assert(!compare.CanMove(1));
        back=compare.Move(-1);
        assert(back&&back->second=="saved-a"&&back->kind=="account-b");
    }
    using namespace AlterEgo::RecordSelection;
    struct Row{std::string id,name;};
    std::vector<Row> rows={{"a","Duplicate"},{"b","Duplicate"},{"c","Other"}};
    const RevisionTarget target{"b","Duplicate",42};
    assert(ById(rows,target.id)==1&&target.Current(42)&&!target.Current(43));
    std::reverse(rows.begin(),rows.end());rows.erase(rows.begin());
    assert(ById(rows,target.id)==0);
    rows[0].name="Renamed";assert(ById(rows,target.id)==0);
    rows.erase(rows.begin());assert(ById(rows,target.id)==-1);
    std::vector<std::pair<std::string,std::string>> chars={{"account-a","Hero"},{"account-b","Hero"}};
    const auto key=chars[1];assert(IndexOf(chars,key,[](const auto& row){return row;})==1);
    std::reverse(chars.begin(),chars.end());assert(IndexOf(chars,key,[](const auto& row){return row;})==0);
    using namespace AlterEgo::EditorLifecycle;
    assert(RequestClose(false,true)==CloseDecision::KeepOpen);
    assert(RequestClose(true,false)==CloseDecision::Close);
    assert(RequestClose(true,true)==CloseDecision::ConfirmDiscard);
    assert(RequestClose(true,true,true)==CloseDecision::KeepOpen);
    assert(!CanSave(true,false)&&CanSave(true,true)&&CanSave(true,false,true));
    assert(!CanSave(false,true)&&!CanSave(true,true,false,true));
    assert(!CanReplaceEditor(true)&&!CanReplaceEditor(false,true)&&CanReplaceEditor(false));
    const Submission<std::string> submitted{7,"submitted URL and name"};
    assert(submitted.Current(7,"submitted URL and name",true));
    assert(!submitted.Current(8,"submitted URL and name",true));
    assert(!submitted.Current(7,"changed name",true));
    assert(!submitted.Current(7,"submitted URL and name",false));
    // The runtime uses the same pending navigation for editor replacement.
    // Validation is evaluated again at consumption, and callback ownership is
    // cleared before opening the successor (which may submit another launch).
    {
        int opened=0;bool available=true;
        PendingEditorAction launch{[&]{return available;},[&]{++opened;}};
        PendingNavigation switchPending;
        const auto request=NavigationIntent::SwitchEditor();
        assert(request.Valid()&&!switchPending.Queue(request,true));
        assert(switchPending.Queue(request,false)&&!switchPending.Queue({7},false));
        assert(switchPending.TakeRequest()&&RequestClose(true,true)==CloseDecision::ConfirmDiscard);
        switchPending.Clear();launch={}; // Keep editing
        assert(!launch.Run()&&opened==0);
        launch={[&]{return available;},[&]{++opened;}};
        assert(switchPending.Queue(request,false));
        available=false;
        assert(!launch.Available()&&!launch.Run()&&opened==0);
        switchPending.Clear();
        available=true;launch={[&]{return available;},[&]{++opened;}};
        assert(switchPending.Queue(request,false)&&RequestClose(true,false)==CloseDecision::Close);
        assert(switchPending.TakeDestination()==request&&launch.Run()&&opened==1&&!launch.Run());
    }
    {
        const ReferenceLaunch ordinary{false,"L","","",ReferenceAction::Open};
        const ReferenceLaunch assign{false,"L","armor","A",ReferenceAction::AssignComponent};
        const ReferenceLaunch otherPart{false,"L","armor","B",ReferenceAction::AssignComponent};
        const ReferenceLaunch otherKind{false,"L","weapons","A",ReferenceAction::AssignComponent};
        const ReferenceLaunch apply{false,"L","","S",ReferenceAction::ApplySet};
        const ReferenceLaunch detach{false,"L","","S",ReferenceAction::DetachSet};
        const ReferenceLaunch otherSet{false,"L","","T",ReferenceAction::ApplySet};
        const ReferenceLaunch setOwner{true,"L","","",ReferenceAction::Open};
        assert(ordinary.Valid()&&assign.Valid()&&apply.Valid()&&detach.Valid());
        assert(ordinary.Focuses(assign)&&assign.Focuses(assign)&&!assign.Focuses(ordinary));
        assert(!otherPart.Focuses(assign)&&!otherKind.Focuses(assign)&&!otherSet.Focuses(apply));
        assert(!apply.Focuses(assign)&&!detach.Focuses(apply)&&!ordinary.Focuses(setOwner));
        assert(!(ReferenceLaunch{false,"L","armor","",ReferenceAction::AssignComponent}).Valid());
        assert(!(ReferenceLaunch{true,"L","","S",ReferenceAction::ApplySet}).Valid());
        bool parentDirty=true,childDirty=true,childOpen=true,targetExists=true;
        int opened=0;
        PendingEditorAction launch{[&]{return targetExists;},[&]{++opened;},
            {[&]{return childDirty;},[&]{childOpen=false;return true;}}};
        assert(launch.scope.ChildOnly()&&launch.scope.dirty());
        assert(RequestClose(true,launch.scope.dirty(),true)==CloseDecision::KeepOpen);
        assert(RequestClose(true,launch.scope.dirty())==CloseDecision::ConfirmDiscard);
        assert(childOpen&&parentDirty&&opened==0); // cancellation never invokes discard
        targetExists=false;assert(!launch.Available()&&childOpen&&parentDirty);
        targetExists=true;childDirty=false;
        assert(RequestClose(true,launch.scope.dirty())==CloseDecision::Close);
        assert(launch.Available()&&launch.scope.discard()&&launch.Run()&&!launch.Run());
        assert(!childOpen&&parentDirty&&opened==1);
    }
    PendingNavigation pending;
    assert(!pending.Queue({5},true));
    const NavigationIntent destination{1,2};
    const NavigationIntent inventoryMode{7,-1,0,2};
    assert(inventoryMode.Valid()&&inventoryMode.inventoryPresentation==2&&!(inventoryMode==NavigationIntent{7,-1,0,1}));
    assert(pending.Queue(destination,false)&&!pending.Queue({7},false));
    assert(pending.TakeRequest()&&!pending.TakeRequest()&&pending.destination==destination);
    pending.Clear();assert(!pending.destination.Valid());
    assert(pending.Queue({-1,-1,-1},false));
    assert(pending.TakeDestination().history==-1&&!pending.destination.Valid());
    const auto record=NavigationIntent::LibraryRecord(2,"sigils-1","sigils");
    assert(record.Valid()&&!NavigationIntent::LibraryRecord(2,"sigils-1").Valid());
    assert(pending.Queue(record,false));
    assert(!pending.Queue(NavigationIntent::Account("account-b"),false));
    assert(pending.TakeRequest()&&pending.TakeDestination()==record);
    // Inline Components row selection retains the originating list context.
    const auto inlineSelection=NavigationIntent::LibraryRecord(2,"sigils-1","sigils",true);
    assert(inlineSelection.Valid()&&inlineSelection.preserveComponentFilters&&!(inlineSelection==record));
    assert(!NavigationIntent::LibraryRecord(0,"loadout","",true).preserveComponentFilters);
    assert(!pending.Queue(inlineSelection,true)&&pending.Queue(inlineSelection,false));
    assert(pending.TakeRequest()&&RequestClose(true,true)==CloseDecision::ConfirmDiscard);
    pending.Clear(); // Keep editing leaves the current selection untouched.
    assert(!pending.destination.Valid());
    assert(pending.Queue(inlineSelection,false)&&RequestClose(true,false)==CloseDecision::Close);
    assert(pending.TakeDestination()==inlineSelection);
    // Both additional inline collections use exact saved IDs and the same
    // pending navigation contract; filters survive an accepted row switch.
    for(int collection:{1,3}){
        const auto row=NavigationIntent::LibraryRecord(collection,"other-id","",true);
        assert(row.Valid()&&row.preserveComponentFilters);
        assert(!(row==NavigationIntent::LibraryRecord(collection,"other-id")));
        assert(!pending.Queue(row,true)&&pending.Queue(row,false));
        assert(pending.TakeRequest()&&RequestClose(true,true)==CloseDecision::ConfirmDiscard);
        assert(!pending.Queue(record,false)&&pending.destination==row);
        pending.Clear(); // keep editing
        assert(!pending.destination.Valid());
        assert(pending.Queue(row,false)&&RequestClose(true,false)==CloseDecision::Close);
        assert(pending.TakeDestination()==row);
    }
    const auto shortcut=NavigationIntent::InventorySearch();
    assert(shortcut.Valid()&&shortcut.page==7&&!(shortcut==NavigationIntent{7}));
    assert(!pending.Queue(shortcut,true)&&pending.Queue(shortcut,false));
    assert(pending.TakeRequest()&&!pending.Queue({0},false));
    assert(pending.TakeDestination()==shortcut);
    {
        AlterEgo::Navigation::History<NavTestState> quick;
        quick.Observe({"characters","hero","guardian"},false);
        quick.Observe({"inventory","","old search"},true);
        quick.Observe({"inventory","","new search"},false);
        assert(quick.CanMove(-1)&&quick.Move(-1)->filter=="guardian");
        assert(quick.CanMove(1)&&quick.Move(1)->filter=="new search");
        quick.Observe({"inventory","","new search"},true);
        assert(quick.Move(-1)->page=="characters"&&!quick.CanMove(-1));
    }
    const auto item=NavigationIntent::Entity(NavigationTarget::InventoryItem,42);
    assert(item.Valid()&&!NavigationIntent::Entity(NavigationTarget::Skin,0).Valid());
    assert(pending.Queue(item,false));
    pending.Clear();assert(!pending.destination.Valid());
    const auto all=NavigationIntent::Account({});
    assert(all.Valid()&&pending.Queue(all,false)&&pending.TakeDestination()==all);
    AlterEgo::CharacterIdentity::Selection hero{{"account-a",123},{"2020-01-01T00:00:00Z","Guardian","Human"},"Hero",false};
    const auto compareIntent=NavigationIntent::Compare("loadout-a",hero);
    assert(compareIntent.Valid()&&pending.Queue(compareIntent,false));
    hero.name="Renamed";assert(pending.destination.character.name=="Hero");
    assert(pending.TakeDestination().character.ref.id==123);
    assert(!NavigationIntent::Compare("").Valid());
    // A parent close must account for a dirty child, even if the parent itself is clean.
    assert(RequestClose(true,false||true)==CloseDecision::ConfirmDiscard);
    return 0;
}
