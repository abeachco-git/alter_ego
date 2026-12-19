#include "../src/DashboardGridCore.h"
#include <cassert>
#include <chrono>
#include <climits>
#include <iostream>
#include <random>
using namespace AlterEgo::DashboardGrid;
static Rect R(const Layout& l,Id id){auto p=Find(l,id);assert(p);return p->rect;}
static Widget W(Id id,int x,int y,int w,int h,bool automatic=false){return {id,{x,y,w,h},{},automatic};}
static std::vector<Widget> Stats(){return {W(4,0,0,8,8),W(8,8,0,4,3),W(9,8,3,4,5),W(0,0,8,4,3),W(10,4,8,4,4),W(11,8,8,4,3),W(1,0,12,8,5),W(7,8,11,4,5),W(3,0,17,4,3),W(5,4,17,4,4),W(6,8,16,4,5)};}
static void PlacementTests(){
    Core g;assert(g.Reset(4,{}));assert(g.Committed().empty());assert(g.SetColumns(1));assert(g.Add(W(0,0,0,1,3)));assert(Extent(g.Committed())==3);assert(g.Remove(0));assert(g.Committed().empty());
    assert(g.Reset(4,{W(1,0,0,2,4),W(2,2,0,2,2),W(3,0,0,2,2,true)}));
    assert((R(g.Committed(),3)==Rect{2,2,2,2}));assert(Valid(g.Committed(),4));
    auto full=W(4,3,0,1,1,true);full.policy.full=true;assert(g.Add(full));assert((R(g.Committed(),4)==Rect{0,4,4,1}));
    auto old=g.Committed();assert(!g.Add(W(4,0,0,1,1)));assert(!g.Reset(4,{W(1,0,0,1,1),W(1,1,0,1,1)}));assert(g.Committed()==old);
    assert(g.Reset(4,{W(1,INT_MAX,INT_MIN,INT_MAX,INT_MIN)}));assert((R(g.Committed(),1)==Rect{0,0,4,1}));
    auto bad=W(2,0,0,1,1);bad.policy.minW=5;bad.policy.maxW=4;assert(!g.Add(bad));assert(!g.SetColumns(0));
    assert(g.Reset(1,{W(1,0,0,1,MaxRows)}));assert(!g.Add(W(2,0,0,1,1,true)));assert(g.Committed().size()==1);
}
static void MoveTests(){
    Core g;assert(g.Reset(4,{W(1,0,0,2,2),W(2,2,0,2,2),W(3,2,2,2,2),W(4,0,4,2,1)}));
    const auto before=g.Committed(),preferred=g.Preferred();assert(g.Begin(1,Operation::Move));assert(g.Preview({2,0,1,1}));const auto swap=*g.PreviewLayout();assert((R(swap,2)==Rect{0,0,2,2}));assert((swap==Layout{{1,{2,0,2,2}},{2,{0,0,2,2}},{3,{2,2,2,2}},{4,{0,4,2,1}}}));assert(g.Preview({2,0,1,1}));assert(*g.PreviewLayout()==swap);assert(g.Committed()==before&&g.Preferred()==preferred);assert(g.Preview({2,1,2,2}));const auto cascade=*g.PreviewLayout();assert(R(cascade,2).y==3&&R(cascade,3).y==5);assert(R(cascade,4)==R(before,4));assert((cascade==Layout{{1,{2,1,2,2}},{2,{2,3,2,2}},{3,{2,5,2,2}},{4,{0,4,2,1}}}));assert(g.Preview({2,0,2,2}));assert(*g.PreviewLayout()==swap);g.Cancel();assert(g.Committed()==before);assert(g.Begin(1,Operation::Move)&&g.Preview({2,0,2,2})&&g.Commit());assert(g.Committed()==swap);
    assert(g.Begin(1,Operation::Resize)&&g.Preview({1,0,3,3})&&g.Commit());assert(Valid(g.Committed(),4));
    auto fixed=W(1,2,0,2,2);fixed.policy.locked=true;assert(g.Reset(4,{fixed,W(2,0,0,2,2)}));auto prior=g.Committed();assert(!g.Begin(1,Operation::Move));assert(g.Begin(2,Operation::Move));assert(g.Preview({0,0,2,2}));assert(!g.Preview({2,0,2,2}));assert(!g.PreviewLayout());assert(!g.Commit());g.Cancel();assert(g.Committed()==prior);fixed=W(1,0,0,2,2);fixed.policy.locked=true;auto fixed2=W(2,2,0,2,2);fixed2.policy.locked=true;assert(g.Reset(4,{fixed,fixed2}));assert(g.SetColumns(1)&&Valid(g.Committed(),1));assert(g.SetColumns(4)&&R(g.Committed(),2).x==2);
    assert(g.Reset(4,{W(1,0,0,2,1),W(2,0,1,2,3),W(3,2,0,2,8)}));assert(g.Begin(1,Operation::Move)&&g.Preview({0,3,2,1})&&g.Commit());assert((R(g.Committed(),2)==Rect{0,0,2,3}));assert((R(g.Committed(),3)==Rect{2,0,2,8}));
}
static void DynamicTests(){
    {
        Core base;assert(base.Reset(4,{W(1,0,0,2,4),W(2,0,5,2,3),W(3,2,0,2,8)}));
        Core stats;assert(stats.Restore(4,base.Widgets(),base.PreferredLayouts(),true));
        const auto preferred=stats.Preferred();Policy hidden;hidden.visible=false;
        assert(stats.SetPolicy(1,hidden));assert(R(stats.Committed(),2).y==0&&R(stats.Committed(),3).y==0);
        assert(stats.Preferred()==preferred);Core reopened;
        assert(reopened.Restore(4,stats.Widgets(),stats.PreferredLayouts(),true));assert(reopened.Committed()==stats.Committed());
        assert(stats.SetPolicy(1,Policy{}));assert(R(stats.Committed(),2).y==5&&stats.Preferred()==preferred);
    }
    Core g;assert(g.Reset(4,{W(1,0,0,2,4),W(2,0,4,2,3),W(3,2,0,2,8)}));auto pref=g.Preferred();Policy p;p.contentH=7;assert(g.SetPolicy(1,p));assert(R(g.Committed(),2).y==7);assert(g.Preferred()==pref);p.contentH=1;assert(g.SetPolicy(1,p));assert(R(g.Committed(),2).y==1);assert(R(g.Committed(),3).y==0);p.visible=false;assert(g.SetPolicy(1,p));assert(!Find(g.Committed(),1));assert(R(g.Committed(),2).y==0);p.visible=true;assert(g.SetPolicy(1,p));assert(R(g.Committed(),2).y==1);assert(g.Preferred()==pref);p.contentH=0;assert(g.SetPolicy(1,p));assert(R(g.Committed(),2).y==4);assert(g.SetColumns(2));assert(Valid(g.Committed(),2));assert(g.SetColumns(1));assert(Valid(g.Committed(),1));assert(g.SetColumns(4));assert(g.Preferred()==pref);assert(R(g.Committed(),1).h==4);assert(R(g.Committed(),2).y==4);
    assert(g.SetColumns(1));assert(g.Begin(2,Operation::Move)&&g.Preview({0,10,1,3})&&g.Commit());auto narrow=g.Committed();assert(g.SetColumns(4));assert(g.Preferred()==pref);assert(g.SetColumns(1));assert(g.Committed()==narrow);Core restored;assert(restored.Restore(1,g.Widgets(),g.PreferredLayouts()));assert(restored.Committed()==narrow);assert(restored.SetColumns(4)&&restored.Preferred()==pref);auto invalid=g.PreferredLayouts();invalid.push_back(invalid.front());assert(!restored.Restore(4,g.Widgets(),invalid));
    assert(g.Reset(4,{W(1,0,0,2,3),W(2,0,7,2,3),W(3,2,5,2,2)}));pref=g.Preferred();assert(g.Compact());assert(R(g.Committed(),2).y==3);assert(R(g.Committed(),3).y==0);assert(g.Preferred()==pref);assert(g.Compact());assert(g.Preferred()==pref);
}
static void RandomTests(){
    Core g;auto fixture=Stats();assert(g.Reset(12,fixture));std::mt19937 rng(0xAE120402);unsigned accepted=0;for(unsigned n=0;n<4000;++n){Id id=fixture[rng()%fixture.size()].id;const auto before=g.Committed();auto op=rng()%5;bool ok=false;
        if(op==0){ok=g.SetColumns(1+int(rng()%12));}
        else if(op==1){Policy p;auto it=std::find_if(g.Widgets().begin(),g.Widgets().end(),[&](auto w){return w.id==id;});p=it->policy;p.visible=bool(rng()%2);p.contentH=1+int(rng()%10);p.minW=1+int(rng()%6);ok=g.SetPolicy(id,p);}
        else if(op==2){ok=g.Compact();}
        else if(g.Begin(id,op==3?Operation::Move:Operation::Resize)){Rect r{int(rng()%16)-2,int(rng()%60)-4,1+int(rng()%12),1+int(rng()%15)};const auto pref=g.Preferred();if(g.Preview(r)){auto next=*g.PreviewLayout();assert(Valid(next,g.Columns()));assert(g.Preview(r)&&*g.PreviewLayout()==next);assert(g.Committed()==before&&g.Preferred()==pref);if(rng()%2){ok=g.Commit();assert(ok&&g.Committed()==next);}else{g.Cancel();assert(g.Committed()==before);}}else g.Cancel();}
        if(ok)++accepted;else assert(g.Committed()==before);assert(Valid(g.Committed(),g.Columns()));
    }std::cout<<"random accepted "<<accepted<<" / 4000\n";
}
// Regression fixtures transcribed from GridStackEngine v12.4.2
// spec/gridstack-engine-spec.ts: _packNodes and columnChanged.
static void UpstreamSpecTests(){
    Core g;assert(g.Reset(12,{W(1,0,5,1,1),W(2,0,1,1,1)}));assert(g.Compact());assert((R(g.Committed(),1)==Rect{0,1,1,1}));assert((R(g.Committed(),2)==Rect{0,0,1,1}));assert((g.Committed()==Layout{{1,{0,1,1,1}},{2,{0,0,1,1}}}));
    auto fixed=W(1,0,1,1,1);fixed.policy.locked=true;assert(g.Reset(12,{fixed,W(2,0,5,1,1)}));assert(g.Compact());assert((R(g.Committed(),1)==Rect{0,1,1,1}));assert((R(g.Committed(),2)==Rect{0,2,1,1}));assert((g.Committed()==Layout{{1,{0,1,1,1}},{2,{0,2,1,1}}}));
    for(int cols:{12,24}){assert(g.Reset(cols,{W(1,0,0,cols/2,1),W(2,cols/2,0,cols/2,1)}));auto before=g.Committed();assert(g.SetColumns(1));assert((R(g.Committed(),1)==Rect{0,0,1,1}));assert((R(g.Committed(),2)==Rect{0,1,1,1}));assert(g.SetColumns(cols)&&g.Committed()==before);}
    assert((Normalize({4,0,10,1},Policy{},12)==Rect{2,0,10,1}));
    assert(g.Reset(12,{W(1,4,0,2,1)}));assert(g.Begin(1,Operation::Resize)&&g.Preview({4,0,10,1}));assert((R(*g.PreviewLayout(),1)==Rect{4,0,8,1}));g.Cancel();
    auto locked=W(0,0,1,12,1);locked.policy.locked=true;assert(g.Reset(12,{locked}));assert(g.Add(W(1,1,0,2,3)));assert((R(g.Committed(),1)==Rect{1,2,2,3}));assert((g.Committed()==Layout{{0,{0,1,12,1}},{1,{1,2,2,3}}}));
    assert(g.Reset(12,{W(9,0,0,6,1),W(1,6,0,6,1)}));assert(g.SetColumns(1));assert(R(g.Committed(),9).y==0&&R(g.Committed(),1).y==1);assert((g.Committed()==Layout{{1,{0,1,1,1}},{9,{0,0,1,1}}}));
    assert(g.Reset(4,{W(1,0,0,2,2),W(2,2,0,2,2),W(3,2,2,2,2)}));assert(g.Begin(1,Operation::Resize)&&g.Preview({0,0,3,2}));assert((R(*g.PreviewLayout(),2)==Rect{2,2,2,2}));assert((R(*g.PreviewLayout(),3)==Rect{2,4,2,2}));assert((*g.PreviewLayout()==Layout{{1,{0,0,3,2}},{2,{2,2,2,2}},{3,{2,4,2,2}}}));g.Cancel();
    assert(g.Reset(4,{W(1,0,0,2,2)}));assert(g.Add(W(2,0,0,2,1)));auto inserted=g.Committed();Core reopened;assert(reopened.Restore(4,g.Widgets(),g.PreferredLayouts())&&reopened.Committed()==inserted);
}
static void RoundTripTests(){std::mt19937 rng(0x1234);for(int k=0;k<10000;++k){Core g;std::vector<Widget> widgets;for(unsigned i=0;i<11;++i)widgets.push_back(W(i,0,0,1+int(rng()%5),1+int(rng()%5),true));assert(g.Reset(12,widgets)&&g.SetColumns(3));Id id=rng()%11;assert(g.Begin(id,Operation::Move));if(g.Preview({int(rng()%3),int(rng()%30),1,1})){assert(g.Commit());const auto old=g.Committed();assert(g.SetColumns(12)&&g.SetColumns(3)&&g.Committed()==old);Core reopened;assert(reopened.Restore(3,g.Widgets(),g.PreferredLayouts())&&reopened.Committed()==old);}else g.Cancel();}}
// Lead-audit fixtures compare complete ID-ordered layouts, including unrelated
// columns. The nominal cache and current effective geometry are independent.
static void Expect(const Layout& actual,const Layout& expected){assert(actual==expected);}
static void Reopen(Core& g,const Layout& expected){
    Core fresh;assert(fresh.Restore(g.Columns(),g.Widgets(),g.PreferredLayouts()));Expect(fresh.Committed(),expected);
    const auto cols=g.Columns();assert(g.SetColumns(cols==1?4:1)&&g.SetColumns(cols));Expect(g.Committed(),expected);
}
static void AuditA1Tests(){
    Core g;const std::vector<Widget> widgets{W(1,0,0,2,4),W(2,0,4,2,3),W(3,2,0,2,8)};
    const Layout original{{1,{0,0,2,4}},{2,{0,4,2,3}},{3,{2,0,2,8}}};
    const Layout collapsed{{1,{0,0,2,1}},{2,{0,1,2,3}},{3,{2,0,2,8}}};
    const Layout hidden{{2,{0,0,2,3}},{3,{2,0,2,8}}};
    assert(g.Reset(4,widgets));const auto pref=g.Preferred();Expect(g.Committed(),original);
    Policy p;p.contentH=1;assert(g.SetPolicy(1,p));Expect(g.Committed(),collapsed);Reopen(g,collapsed);Expect(g.Preferred(),pref);
    p.visible=false;assert(g.SetPolicy(1,p));Expect(g.Committed(),hidden);Reopen(g,hidden);p.visible=true;assert(g.SetPolicy(1,p));Expect(g.Committed(),collapsed);Reopen(g,collapsed);
    assert(g.SetColumns(2));p.contentH=2;assert(g.SetPolicy(1,p));auto narrow=g.Committed();Reopen(g,narrow);assert(g.SetColumns(4));Expect(g.Committed(),{{1,{0,0,2,2}},{2,{0,2,2,3}},{3,{2,0,2,8}}});Expect(g.Preferred(),pref);
    p.contentH=0;assert(g.SetPolicy(1,p));Expect(g.Committed(),original);
    // The gap of six rows is intentional, not part of the vacated height.
    assert(g.Reset(4,{W(1,0,0,2,4),W(2,0,10,2,3),W(3,2,7,2,2)}));p.contentH=1;assert(g.SetPolicy(1,p));const Layout gap{{1,{0,0,2,1}},{2,{0,7,2,3}},{3,{2,7,2,2}}};Expect(g.Committed(),gap);Reopen(g,gap);
    // Deliberately edit while collapsed: the effective footprint must be
    // serialized alongside nominal anchors or reopening shrinks twice.
    assert(g.Begin(2,Operation::Move)&&g.Preview({0,9,2,3})&&g.Commit());const auto edited=g.Committed();Reopen(g,edited);
    assert(g.SetColumns(2));assert(g.Begin(2,Operation::Move)&&g.Preview({0,12,1,3})&&g.Commit());const auto narrowEdit=g.Committed();Reopen(g,narrowEdit);assert(g.SetColumns(4));Expect(g.Committed(),edited);
    auto invalid=g.PreferredLayouts();invalid.front().footprint=Layout{{999,{0,0,1,1}}};Core rejected;assert(!rejected.Restore(4,g.Widgets(),invalid));
    // A growth/shrink cycle must use the authored gap, not the prior collision
    // displacement. Multiple measurements in either order resolve identically.
    assert(g.Reset(4,{W(1,0,0,2,4),W(2,0,10,2,3),W(3,0,13,2,2)}));p.contentH=12;assert(g.SetPolicy(1,p));p.contentH=1;assert(g.SetPolicy(1,p));Policy q;q.contentH=1;assert(g.SetPolicy(2,q));const Layout multi{{1,{0,0,2,1}},{2,{0,7,2,1}},{3,{0,8,2,2}}};Expect(g.Committed(),multi);Reopen(g,multi);
    Core reverse;assert(reverse.Reset(4,{W(1,0,0,2,4),W(2,0,10,2,3),W(3,0,13,2,2)}));assert(reverse.SetPolicy(2,q)&&reverse.SetPolicy(1,p));Expect(reverse.Committed(),multi);
}
static void AuditA2Tests(){
    Core g;auto fixed=W(6,4,7,2,2);fixed.policy.locked=true;
    const std::vector<Widget> widgets{W(1,0,0,2,4),W(2,0,4,4,2),W(3,2,6,2,2),W(4,2,8,4,2),W(5,6,11,2,2),fixed,W(7,4,10,2,2)};
    assert(g.Reset(8,widgets));Policy p;p.contentH=1;assert(g.SetPolicy(1,p));
    const Layout expected{{1,{0,0,2,1}},{2,{0,1,4,2}},{3,{2,3,2,2}},{4,{2,9,4,2}},{5,{6,11,2,2}},{6,{4,7,2,2}},{7,{4,11,2,2}}};
    // Fixed barrier remains at row 7; it limits the bridge's rise. Use a
    // separate fixture for the unconstrained multi-bridge cascade.
    Expect(g.Committed(),expected);Reopen(g,expected);
    assert(g.Reset(8,{W(1,0,0,2,4),W(2,0,4,4,2),W(3,2,6,2,2),W(4,2,8,4,2),W(5,4,10,2,2),W(6,6,15,2,2)}));assert(g.SetPolicy(1,p));const Layout chain{{1,{0,0,2,1}},{2,{0,1,4,2}},{3,{2,3,2,2}},{4,{2,5,4,2}},{5,{4,7,2,2}},{6,{6,15,2,2}}};Expect(g.Committed(),chain);Reopen(g,chain);
    // Full width may be much wider than the stored nominal span. Its
    // occupied footprint must remain the support reference on hide/off.
    auto full=W(1,0,0,1,4);full.policy.full=true;assert(g.Reset(4,{full,W(2,2,4,2,2)}));auto fp=full.policy;fp.visible=false;assert(g.SetPolicy(1,fp));const Layout fullHidden{{2,{2,0,2,2}}};Expect(g.Committed(),fullHidden);Reopen(g,fullHidden);fp.visible=true;assert(g.SetPolicy(1,fp));Expect(g.Committed(),{{1,{0,0,4,4}},{2,{2,4,2,2}}});fp.full=false;assert(g.SetPolicy(1,fp));const Layout fullOff{{1,{0,0,1,4}},{2,{2,0,2,2}}};Expect(g.Committed(),fullOff);Reopen(g,fullOff);
    // Explicit global compaction is still top gravity and stable, not the
    // vacancy-specific policy; a full-width locked barrier is never crossed.
    auto barrier=W(1,0,2,4,1);barrier.policy.full=true;barrier.policy.noMove=true;
    assert(g.Reset(4,{barrier,W(2,0,5,2,2),W(3,2,6,2,2)}));assert(g.Compact());const Layout packed{{1,{0,2,4,1}},{2,{0,3,2,2}},{3,{2,3,2,2}}};Expect(g.Committed(),packed);assert(g.Compact());Expect(g.Committed(),packed);
}
static void AuditA3Tests(){
    Core g;const std::vector<Widget> widgets{W(1,0,0,2,4),W(2,0,4,4,2),W(3,2,6,2,2),W(4,4,9,2,2)};
    assert(g.Reset(6,widgets));const auto old=g.Committed(),pref=g.Preferred();const Layout vertical{{1,{0,0,2,1}},{2,{0,1,4,2}},{3,{2,3,2,2}},{4,{4,9,2,2}}};
    assert(g.Begin(1,Operation::Resize)&&g.Preview({0,0,2,1}));Expect(*g.PreviewLayout(),vertical);assert(g.Preview({0,0,2,1}));Expect(*g.PreviewLayout(),vertical);Expect(g.Committed(),old);Expect(g.Preferred(),pref);g.Cancel();Expect(g.Committed(),old);
    assert(g.Begin(1,Operation::Resize)&&g.Preview({0,0,2,1})&&g.Commit());Expect(g.Committed(),vertical);Reopen(g,vertical);
    // Trailing-edge width reduction, leading-edge width reduction, both
    // dimensions, and a resize that pushes one column while freeing another.
    const std::vector<Widget> wide{W(1,0,0,4,4),W(2,0,4,2,2),W(3,2,4,2,2),W(4,4,8,2,2)};
    assert(g.Reset(6,wide));assert(g.Begin(1,Operation::Resize)&&g.Preview({0,0,2,4}));Expect(*g.PreviewLayout(),{{1,{0,0,2,4}},{2,{0,4,2,2}},{3,{2,0,2,2}},{4,{4,8,2,2}}});
    assert(g.Preview({2,0,2,4}));Expect(*g.PreviewLayout(),{{1,{2,0,2,4}},{2,{0,0,2,2}},{3,{2,4,2,2}},{4,{4,8,2,2}}});
    assert(g.Preview({0,0,2,2}));Expect(*g.PreviewLayout(),{{1,{0,0,2,2}},{2,{0,2,2,2}},{3,{2,0,2,2}},{4,{4,8,2,2}}});
    assert(g.Preview({2,0,2,6}));const Layout mixed{{1,{2,0,2,6}},{2,{0,0,2,2}},{3,{2,6,2,2}},{4,{4,8,2,2}}};Expect(*g.PreviewLayout(),mixed);assert(g.Commit());Expect(g.Committed(),mixed);Reopen(g,mixed);
    assert(g.Reset(6,wide));assert(g.Begin(1,Operation::Resize)&&g.Preview({0,2,4,2}));Expect(*g.PreviewLayout(),{{1,{0,2,4,2}},{2,{0,4,2,2}},{3,{2,4,2,2}},{4,{4,8,2,2}}});g.Cancel();
    auto constrained=wide;constrained.front().policy.contentH=4;constrained.front().policy.minW=3;assert(g.Reset(6,constrained));assert(g.Begin(1,Operation::Resize)&&g.Preview({0,0,1,1}));Expect(*g.PreviewLayout(),{{1,{0,0,3,4}},{2,{0,4,2,2}},{3,{2,4,2,2}},{4,{4,8,2,2}}});g.Cancel();
}
// Additional upstream gravity comparisons with no unrelated gaps; the
// independent reference runs the same geometry through GridStackEngine.
static void AuditUpstreamTests(){
    Core g;assert(g.Reset(4,{W(1,0,0,2,4),W(2,0,4,4,2),W(3,2,6,2,2)}));assert(g.Begin(1,Operation::Resize)&&g.Preview({0,0,2,1}));Expect(*g.PreviewLayout(),{{1,{0,0,2,1}},{2,{0,1,4,2}},{3,{2,3,2,2}}});g.Cancel();
    assert(g.Reset(4,{W(1,0,0,4,4),W(2,0,4,2,2),W(3,2,4,2,2)}));assert(g.Begin(1,Operation::Resize)&&g.Preview({0,0,2,4}));Expect(*g.PreviewLayout(),{{1,{0,0,2,4}},{2,{0,4,2,2}},{3,{2,0,2,2}}});g.Cancel();
    auto fixed=W(2,0,4,2,2);fixed.policy.locked=true;assert(g.Reset(4,{W(1,0,0,2,4),fixed,W(3,0,6,2,2)}));assert(g.Begin(1,Operation::Resize)&&g.Preview({0,0,2,1}));Expect(*g.PreviewLayout(),{{1,{0,0,2,1}},{2,{0,4,2,2}},{3,{0,6,2,2}}});g.Cancel();
}
static void AuditInitialTests(){
    // Initial auto positions were selected against the actual policy size,
    // not the nominal span. Do not reclaim an imaginary nominal vacancy.
    Core g;auto automatic=W(1,0,0,2,4,true);automatic.policy.contentH=1;
    assert(g.Reset(4,{automatic,W(2,0,5,2,2)}));const Layout initial{{1,{0,0,2,1}},{2,{0,5,2,2}}};Expect(g.Committed(),initial);Reopen(g,initial);
    auto p=automatic.policy;p.visible=false;assert(g.SetPolicy(1,p));const Layout hidden{{2,{0,4,2,2}}};Expect(g.Committed(),hidden);Reopen(g,hidden);
    // Initial explicit and auto support references may overlap nominally;
    // they are not accepted geometry. Reopen the actual projection exactly.
    std::mt19937 rng(1928);unsigned passed=0;
    for(int k=0;k<2000;++k){std::vector<Widget> w;
        for(unsigned i=0;i<11;++i){Policy policy;policy.visible=rng()%3!=0;policy.contentH=1+int(rng()%7);policy.full=rng()%6==0;const bool autoPlace=rng()%3!=0;
            w.push_back({i,{autoPlace?0:int(rng()%12),autoPlace?0:int(rng()%20),1+int(rng()%5),1+int(rng()%5)},policy,autoPlace});}
        std::shuffle(w.begin(),w.end(),rng);assert(g.Reset(12,w));const auto expected=g.Committed();assert(Valid(expected,12));Reopen(g,expected);++passed;
    }std::cout<<"audit mixed initial policy layouts/reopen "<<passed<<" passed\n";
}
static void AuditRandomTests(){
    std::mt19937 rng(9271);unsigned accepted=0;
    for(int k=0;k<1000;++k){Core g;std::vector<Widget> w;for(unsigned i=0;i<11;++i)w.push_back(W(i,0,0,1+int(rng()%5),1+int(rng()%5),true));assert(g.Reset(12,w)&&g.SetColumns(3));
        for(int j=0;j<4;++j){Id id=rng()%11;auto p=g.Widgets()[id].policy;p.contentH=1+int(rng()%8);p.visible=rng()%3!=0;assert(g.SetPolicy(id,p));++accepted;const auto expected=g.Committed();assert(Valid(expected,3));Reopen(g,expected);
            if(!Find(expected,id))continue;
            assert(g.Begin(id,Operation::Resize));auto r=R(expected,id);r.w=1+int(rng()%3);r.h=1+int(rng()%8);
            if(g.Preview(r)){auto preview=*g.PreviewLayout();assert(Valid(preview,3)&&g.Preview(r)&&*g.PreviewLayout()==preview);Expect(g.Committed(),expected);if(rng()%2){assert(g.Commit());Expect(g.Committed(),preview);Reopen(g,preview);}else{g.Cancel();Expect(g.Committed(),expected);}}
            else {g.Cancel();Expect(g.Committed(),expected);}
        }
    }std::cout<<"audit dynamic updates/reopen/round-trip "<<accepted<<" passed\n";
}
static void WidthMeasurementTransactionTests(){
    Core g;
    auto root=W(1,0,0,4,4);root.policy.contentH=4;
    const std::vector<Widget> widgets{root,W(2,0,4,2,2),W(3,2,4,2,2),W(4,4,8,2,2)};
    assert(g.Reset(6,widgets));
    const auto old=g.Committed(),anchors=g.Preferred();
    const auto originalCache=g.PreferredLayouts();
    assert(g.Begin(1,Operation::Resize)&&g.Preview({0,0,2,4},6));
    const Layout tall{{1,{0,0,2,6}},{2,{0,6,2,2}},{3,{2,0,2,2}},{4,{4,8,2,2}}};
    Expect(*g.PreviewLayout(),tall);Expect(g.Committed(),old);Expect(g.Preferred(),anchors);
    assert(g.Widgets()[0].policy.contentH==4&&g.PreferredLayouts()[0].footprint==originalCache[0].footprint);
    assert(g.Preview({0,0,2,4},6)&&*g.PreviewLayout()==tall);
    assert(g.Preview({0,0,2,4},2));
    const Layout shortLayout{{1,{0,0,2,2}},{2,{0,2,2,2}},{3,{2,0,2,2}},{4,{4,8,2,2}}};
    Expect(*g.PreviewLayout(),shortLayout);
    g.Cancel();Expect(g.Committed(),old);Expect(g.Preferred(),anchors);assert(g.Widgets()[0].policy.contentH==4);
    assert(g.Begin(1,Operation::Resize)&&g.Preview({0,0,2,4},6)&&g.Commit());
    Expect(g.Committed(),tall);assert(g.Widgets()[0].policy.contentH==6);
    assert(R(g.Preferred(),1).w==2&&R(g.Preferred(),1).h==4);
    assert(g.PreferredLayouts()[0].footprint&&*g.PreferredLayouts()[0].footprint==tall);Reopen(g,tall);
    assert(g.Begin(1,Operation::Move)&&!g.Preview({0,1,2,6},2));g.Cancel();
    assert(g.Begin(1,Operation::Resize)&&!g.Preview({0,0,4,6},0));g.Cancel();
    Expect(g.Committed(),tall);assert(g.Widgets()[0].policy.contentH==6);
    auto fixed=W(2,0,4,2,2);fixed.policy.locked=true;
    assert(g.Reset(6,{root,fixed,W(3,4,8,2,2)}));
    const auto fixedBefore=g.Committed();assert(g.Begin(1,Operation::Resize));
    assert(!g.Preview({0,0,2,4},6)&&!g.PreviewLayout());g.Cancel();
    Expect(g.Committed(),fixedBefore);assert(g.Widgets()[0].policy.contentH==4);
}
static void Bench(){
    using clock=std::chrono::steady_clock;
    auto run=[](unsigned count,unsigned reps){
        std::vector<Widget> widgets=count==11?Stats():std::vector<Widget>{};
        if(count!=11)for(unsigned i=0;i<count;++i)widgets.push_back(W(i,0,0,1+int(i%4),1+int(i%5),true));
        Core g;double placement=0,move=0,resize=0,pack=0,reflow=0;unsigned accepted=0;
        auto measure=[](auto f){auto start=clock::now();f();return std::chrono::duration<double,std::micro>(clock::now()-start).count();};
        for(unsigned n=0;n<reps;++n){
            placement+=measure([&]{assert(g.Reset(12,widgets));});Id id=widgets[n%count].id;
            move+=measure([&]{assert(g.Begin(id,Operation::Move));accepted+=g.Preview({int(n%12),int(n%8),1,1})?1:0;g.Cancel();});
            resize+=measure([&]{assert(g.Begin(id,Operation::Resize));accepted+=g.Preview({0,0,2,5})?1:0;g.Cancel();});
            pack+=measure([&]{assert(g.Compact());});
            reflow+=measure([&]{assert(g.SetColumns(6)&&g.SetColumns(1)&&g.SetColumns(12));});
        }
        std::cout<<count<<" widgets us/operation: placement="<<placement/reps<<" move="<<move/reps<<" resize="<<resize/reps<<" pack="<<pack/reps<<" 6-1-12 reflow="<<reflow/reps<<"; "<<accepted<<" accepted previews\n";
    };run(11,3000);run(128,100);
}
int case_dashboard_grid(int, char**){PlacementTests();MoveTests();DynamicTests();RandomTests();UpstreamSpecTests();RoundTripTests();AuditA1Tests();AuditA2Tests();AuditA3Tests();AuditUpstreamTests();AuditInitialTests();AuditRandomTests();WidthMeasurementTransactionTests();Bench();std::cout<<"dashboard grid PASS\n";return 0;}
