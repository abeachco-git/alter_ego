#include "../src/DashboardGridImGui.h"
#include <cassert>
#include <chrono>
#include <iostream>

namespace D=AlterEgo::DashboardGridImGui;
namespace G=AlterEgo::DashboardGrid;
namespace UI=AlterEgo::UI;
static const D::CardFrame& FindCard(const D::Result& r,G::Id id){
    auto i=std::find_if(r.cards.begin(),r.cards.end(),[&](const auto& c){return c.id==id;});
    assert(i!=r.cards.end());return *i;
}
static bool SamePreferences(const std::vector<G::Core::Cache>& a,const std::vector<G::Core::Cache>& b){
    if(a.size()!=b.size())return false;
    for(size_t i=0;i<a.size();++i)
        if(a[i].columns!=b[i].columns||a[i].preferred!=b[i].preferred||a[i].footprint!=b[i].footprint)return false;
    return true;
}
using Clock=std::chrono::steady_clock;
static double Micros(Clock::time_point start){
    return std::chrono::duration<double,std::micro>(Clock::now()-start).count();
}
struct BodyTimer {
    double& elapsed;
    Clock::time_point start=Clock::now();
    ~BodyTimer(){elapsed+=Micros(start);}
};
static void NoOverlap(const D::Result& r){
    for(size_t i=0;i<r.cards.size();++i)
        for(size_t j=0;j<i;++j){
            assert(!r.cards[i].bounds.Overlaps(r.cards[j].bounds));
            if(r.cards[i].submitted&&r.cards[j].submitted)
                assert(!r.cards[i].submittedBody.Overlaps(r.cards[j].submittedBody));
        }
}
int case_dashboard_grid_imgui(int,char**){
    ImGui::CreateContext();
    auto& io=ImGui::GetIO();io.IniFilename=nullptr;io.DisplaySize=ImVec2(1280,900);
    io.KeyMap[ImGuiKey_Escape]=27;
    unsigned char* atlas=nullptr;int aw=0,ah=0;io.Fonts->GetTexDataAsRGBA32(&atlas,&aw,&ah);
    D::Editor editor;
    std::vector<G::Widget> widgets;
    std::vector<D::Card> cards;
    const char* titles[]={"Character statistics","Account profile","Account progression","Overview",
        "Storage and armory","Collections","Character capacity","Crafting","Profession playtime",
        "Profession statistics","Race and gender"};
    const G::Rect placements[]={{0,0,8,8},{8,0,4,4},{8,4,4,4},{0,8,4,4},
        {4,8,4,5},{8,8,4,4},{0,13,8,7},{8,12,4,6},{0,20,4,4},{4,20,4,4},{8,18,4,5}};
    std::array<bool,11> expanded{};expanded.fill(true);
    for(G::Id id=0;id<11;++id){
        widgets.push_back({id,placements[id],{},false});
        cards.push_back({id,titles[id],{},0.f,id==0||id==6?130.f:65.f,0});
    }
    assert(editor.Reset(12,widgets));
    const ImVec2 outside(-100,-100);
    D::Result result;
    std::array<int,11> invokes{};
    std::array<ImGuiID,11> ids{};
    std::array<ImRect,11> toggles{},headers{},tableHeaders{},titleHits{};
    std::array<int,11> extraRows{};
    bool widthProbe=false;
    std::array<bool,11> changedDisclosure{};
    std::array<int,11> sortSeen{};
    bool menuSeen=false;int writes=0;float scrollY=0.f,scrollMax=0.f;
    float fontScale=1.f;float forceScroll=-1.f;
    bool loseOwner=false,loseFocus=false;
    double frameUs=0.,adapterUs=0.,bodyUs=0.;
    uint64_t scope=1;
    auto frame=[&](ImVec2 mouse,bool down,float width=1150.f,bool escape=false,bool right=false,
                   bool skip=false,bool dismiss=false){
        const auto frameStart=Clock::now();
        io.DeltaTime=1.f/60.f;io.MousePos=mouse;io.MouseDown[0]=down;io.MouseDown[1]=right;io.KeysDown[27]=escape;
        io.FontGlobalScale=fontScale;
        ImGui::NewFrame();
        if(loseFocus){
            ImGui::SetNextWindowPos(ImVec2(1200,20));
            ImGui::SetNextWindowSize(ImVec2(70,70));
            ImGui::SetNextWindowFocus();
            ImGui::Begin("Other native root",nullptr,ImGuiWindowFlags_NoSavedSettings);
            ImGui::TextUnformatted("Focus");ImGui::End();
            loseFocus=false;
        }
        ImGui::SetNextWindowPos(ImVec2(20,20));
        ImGui::SetNextWindowSize(ImVec2(width,790));
        ImGui::Begin("Dashboard grid native fixture",nullptr,ImGuiWindowFlags_NoSavedSettings);
        if(dismiss&&!GImGui->OpenPopupStack.empty())ImGui::ClosePopupToLevel(0,true);
        ImGui::BeginChild("##statistics_host",ImVec2(0,720),false);
        if(forceScroll>=0.f){ImGui::SetScrollY(forceScroll);forceScroll=-1.f;}
        scrollY=ImGui::GetScrollY();scrollMax=ImGui::GetScrollMaxY();
        invokes.fill(0);changedDisclosure.fill(false);bodyUs=adapterUs=0.;
        if(loseOwner){ImGui::ClearActiveID();loseOwner=false;}
        if(!skip){
            const auto adapterStart=Clock::now();
            result=editor.Frame("##grid",scope,cards,{},[&](G::Id id){
                BodyTimer timer{bodyUs};
                ++invokes[id];assert(invokes[id]==1);
                ids[id]=ImGui::GetID("##metrics");
                if(UI::DisclosureToggle("##disclosure",expanded[id],titles[id],ImGui::GetFrameHeight())){
                    expanded[id]=!expanded[id];changedDisclosure[id]=true;
                }
                toggles[id]=ImRect(ImGui::GetItemRectMin(),ImGui::GetItemRectMax());
                ImGui::SameLine();ImGui::TextUnformatted(titles[id]);
                titleHits[id]=ImRect(ImGui::GetItemRectMin(),ImGui::GetItemRectMax());
                if(ImGui::BeginPopupContextItem("##actions")){
                    if(id==0)menuSeen=true;
                    ImGui::MenuItem("Copy name");ImGui::EndPopup();
                }
                if(!expanded[id])return;
                if(widthProbe&&id==0){
                    ImGui::TextWrapped("Account profile information with several long wrapped fields: "
                        "character roster, account progression, unlocked equipment, historical achievements, "
                        "shared inventory and legendary armory, current account and selected character. "
                        "Each of these values is a native wrapped label whose height depends on allocated width.");
                }
                if(id==0||id==6){
                    if(ImGui::BeginTable("##metrics",4,ImGuiTableFlags_Sortable|ImGuiTableFlags_ScrollX|
                        ImGuiTableFlags_NoSavedSettings,ImVec2(0,90),500.f)){
                        ImGui::TableSetupColumn("Character");ImGui::TableSetupColumn("Profession");
                        ImGui::TableSetupColumn("Hours");ImGui::TableSetupColumn("Capacity");
                        ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
                        for(int j=0;j<4;++j){
                            ImGui::TableSetColumnIndex(j);
                            ImGui::TableHeader(j==0?"Character":j==1?"Profession":j==2?"Hours":"Capacity");
                            if(j==0)tableHeaders[id]=ImRect(ImGui::GetItemRectMin(),ImGui::GetItemRectMax());
                        }
                        if(auto* specs=ImGui::TableGetSortSpecs();specs&&specs->SpecsDirty){
                            ++sortSeen[id];specs->SpecsDirty=false;
                        }
                        for(int i=0;i<8;++i){
                            ImGui::TableNextRow();for(int j=0;j<4;++j){
                                ImGui::TableSetColumnIndex(j);ImGui::Text("%d",i*4+j);
                            }
                        }
                        ImGui::EndTable();
                    }
                }else if(ImGui::BeginTable("##metrics",2,ImGuiTableFlags_NoSavedSettings)){
                    ImGui::TableSetupColumn("Metric");ImGui::TableSetupColumn("Value");
                    ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);ImGui::TextUnformatted("Account");
                    headers[id]=ImRect(ImGui::GetItemRectMin(),ImGui::GetItemRectMax());
                    ImGui::TableSetColumnIndex(1);ImGui::TextWrapped("Some account data");
                    for(int i=0;i<int(id%3)+1+extraRows[id];++i){
                        ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);ImGui::Text("Metric %d",i);
                        ImGui::TableSetColumnIndex(1);ImGui::Text("%d",100+i);
                    }
                    ImGui::EndTable();
                }
            });
            adapterUs=Micros(adapterStart);
            for(size_t id=0;id<changedDisclosure.size();++id)if(changedDisclosure[id])++cards[id].revision;
            writes+=result.preferenceChanged?1:0;
            assert(!result.policyRejected);
            assert(G::Valid(editor.Geometry().Committed(),editor.Geometry().Columns()));
            NoOverlap(result);
            int count=0;for(int n:invokes)count+=n;assert(count==result.rendered);
        }
        ImGui::EndChild();ImGui::End();ImGui::Render();
        frameUs=Micros(frameStart);
    };
    auto settle=[&](float width=1150.f){for(int n=0;n<6;++n)frame(outside,false,width);};
    settle();
    assert(editor.Geometry().Columns()==12&&result.rendered>=3);
    const auto normal=editor.Geometry().PreferredLayouts();
    const auto normalGeometry=editor.Geometry().Committed();
    assert(std::none_of(result.cards.begin(),result.cards.end(),[](const auto& c){return c.rendered&&c.overflow;}));
    const auto normalRect=FindCard(result,0).bounds;
    frame(normalRect.GetCenter(),false);frame(normalRect.GetCenter(),true);frame(normalRect.GetCenter(),false);
    assert(!editor.Active()&&writes==0);
    // Native edit grip is a distinct item and the body IDs survive its arrival.
    editor.SetEditing(true);settle();
    const auto id0=ids[0];
    assert(result.policyUpdates==0&&result.columnUpdates==0);
    editor.SetEditing(false);settle();assert(editor.Geometry().Committed()==normalGeometry&&writes==0);
    editor.SetEditing(true);settle();
    auto source=FindCard(result,1).move.GetCenter();
    auto target=ImVec2(source.x-result.grid.pitchX*2.f,source.y+result.grid.pitchY*2.f);
    const auto before=editor.Geometry().Committed();
    frame(source,false);frame(source,true);assert(editor.Active());
    auto oracle=editor.Geometry();oracle.Cancel();assert(oracle.Begin(1,G::Operation::Move));
    auto wanted=G::Find(oracle.Committed(),1)->rect;wanted.x-=2;wanted.y+=2;
    const bool expectedPreview=oracle.Preview(wanted);
    frame(target,true);
    if(!editor.Active()||!result.validPreview){
        std::cerr<<"diag active="<<editor.Active()<<" preview="<<result.validPreview
                 <<" reason="<<int(result.cancelled)<<" expectedOwner="<<result.expectedOwner
                 <<" actualOwner="<<result.actualOwner<<" oracle="<<expectedPreview
                 <<" wanted="<<wanted.x<<","<<wanted.y<<","<<wanted.w<<","<<wanted.h
                 <<" mouse="<<target.x<<","<<target.y<<" viewport="
                 <<result.viewport.Min.x<<","<<result.viewport.Min.y<<"-"
                 <<result.viewport.Max.x<<","<<result.viewport.Max.y<<" pitch="
                 <<result.grid.pitchX<<","<<result.grid.pitchY<<" scroll="<<scrollY
                 <<" gridChanged="<<result.gridMetricsChanged<<" measurementChanged="
                 <<result.measurementMetricsChanged<<" mask="<<result.measurementMetricDifferences
                 <<" old/new width="<<result.previousGrid.width<<"/"<<result.grid.width
                 <<" pitchY="<<result.previousGrid.pitchY<<"/"<<result.grid.pitchY
                 <<" strip="<<result.previousGrid.strip<<"/"<<result.grid.strip
                 <<" host="<<result.previousGrid.hostSize.x<<","<<result.previousGrid.hostSize.y
                 <<"/"<<result.grid.hostSize.x<<","<<result.grid.hostSize.y<<"\n";
        if(result.snappedCandidate){auto r=*result.snappedCandidate;
            std::cerr<<"snapped="<<r.x<<","<<r.y<<","<<r.w<<","<<r.h<<"\n";}
        for(const auto& p:editor.Geometry().Committed())
            std::cerr<<p.id<<":"<<p.rect.x<<","<<p.rect.y<<","<<p.rect.w<<","<<p.rect.h<<" ";
        std::cerr<<"\n";
    }
    assert(expectedPreview&&editor.Active()&&result.validPreview);
    assert(*editor.Geometry().PreviewLayout()==*oracle.PreviewLayout());
    const auto preview=*editor.Geometry().PreviewLayout();
    assert(preview!=before&&editor.Geometry().Committed()==before&&writes==0);
    frame(target,true);assert(result.previewEvaluations==0&&*editor.Geometry().PreviewLayout()==preview);
    frame(target,false);assert(!editor.Active()&&writes==1&&editor.Geometry().Committed()==preview);
    settle();assert(ids[0]==id0);
    // Explicit cancel and outside release never adopt a preview.
    auto start=FindCard(result,0).move.GetCenter();
    const auto committed=editor.Geometry().Committed();
    frame(start,false);frame(start,true);
    frame(ImVec2(start.x,start.y+result.grid.pitchY*3),true);assert(editor.Active());
    frame(start,true,1150.f,true);assert(!editor.Active()&&editor.Geometry().Committed()==committed&&writes==1);
    frame(outside,false);
    settle();start=FindCard(result,0).move.GetCenter();
    frame(start,false);frame(start,true);frame(outside,true);frame(outside,false);
    assert(!editor.Active()&&writes==1);
    // Native horizontal resize handle and core transaction, then cancellation.
    settle();auto resize=FindCard(result,0).resize.GetCenter();
    frame(resize,false);frame(resize,true);assert(editor.Active());
    auto shrink=ImVec2(resize.x-result.grid.pitchX*2.f,resize.y);
    frame(shrink,true);assert(result.validPreview);
    auto resized=*editor.Geometry().PreviewLayout();
    assert(G::Find(resized,0)->rect.w<G::Find(editor.Geometry().Committed(),0)->rect.w);
    frame(shrink,false);assert(writes==2&&editor.Geometry().Committed()==resized);
    settle();
    auto grip=FindCard(result,0).move.GetCenter();
    frame(grip,false);frame(grip,true);assert(editor.Active());
    frame(grip,true,560.f);assert(!editor.Active()&&writes==2);
    settle(560.f);assert(editor.Geometry().Columns()<12);
    settle();assert(editor.Geometry().Columns()==12&&writes==2);
    // Disclosure, table/body and context target remain native, not grips.
    auto toggle=toggles[0].GetCenter();
    frame(toggle,false);frame(toggle,true);frame(toggle,false);assert(!editor.Active()&&!expanded[0]);
    settle();
    assert(!expanded[0]);
    toggle=toggles[0].GetCenter();
    frame(toggle,false);frame(toggle,true);frame(toggle,false);assert(expanded[0]&&!editor.Active());
    settle();
    auto content=FindCard(result,0).body.GetCenter();
    frame(content,false);frame(content,true);frame(content,false);assert(!editor.Active()&&writes==2);
    // Native sortable table header and a separate right-click content action.
    const int sortBefore=sortSeen[0];
    auto table=tableHeaders[0].GetCenter();
    frame(table,false);frame(table,true);frame(table,false);frame(table,false);
    assert(sortSeen[0]>sortBefore&&!editor.Active()&&writes==2);
    auto label=titleHits[0].GetCenter();
    frame(label,false);frame(label,false,1150.f,false,true);frame(label,false);
    assert(menuSeen&&!editor.Active()&&writes==2);
    frame(outside,false,1150.f,false,false,false,true);
    // Leaving the host, skipped frames, and scope changes fence ownership.
    grip=FindCard(result,0).move.GetCenter();frame(grip,false);frame(grip,true);assert(editor.Active());
    editor.Leave();assert(!editor.Active()&&!editor.Editing());
    frame(outside,false);editor.SetEditing(true);settle();
    grip=FindCard(result,0).move.GetCenter();frame(grip,false);frame(grip,true);assert(editor.Active());
    frame(outside,true,1150.f,false,false,true);frame(outside,false);assert(!editor.Active()&&!editor.Editing()&&writes==2);
    editor.SetEditing(true);settle();grip=FindCard(result,0).move.GetCenter();
    frame(grip,false);frame(grip,true);assert(editor.Active());++scope;frame(grip,true);
    assert(!editor.Active()&&!editor.Editing());frame(outside,false);
    // Responsive and measured state changes must never persist geometry.
    cards[1].policy.visible=false;settle();assert(!G::Find(editor.Geometry().Committed(),1));
    cards[1].policy.visible=true;settle();assert(G::Find(editor.Geometry().Committed(),1));
    settle(260.f);assert(editor.Geometry().Columns()<12);
    settle();assert(editor.Geometry().Columns()==12&&writes==2);
    // Restore a deliberate width-specific anchor plus its support footprint.
    const auto durable=editor.Geometry().PreferredLayouts();
    assert(!durable.empty());
    const auto expected=editor.Geometry().Committed();
    assert(editor.Restore(12,widgets,durable));
    settle();assert(editor.Geometry().Committed()==expected&&writes==2);
    // Font and visibility interruption: no settings writes.
    editor.SetEditing(true);settle();grip=FindCard(result,0).move.GetCenter();
    frame(grip,false);frame(grip,true);assert(editor.Active());
    fontScale=1.1f;frame(grip,true);assert(!editor.Active()&&writes==2);
    frame(outside,false);fontScale=1.f;settle();
    grip=FindCard(result,0).move.GetCenter();frame(grip,false);frame(grip,true);assert(editor.Active());
    cards[1].policy.visible=false;frame(grip,true);assert(!editor.Active()&&writes==2);
    frame(outside,false);cards[1].policy.visible=true;settle();
    // Full-width and min/max policies are native core constraints.
    editor.SetEditing(false);cards[0].policy.full=true;settle();
    assert(G::Find(editor.Geometry().Committed(),0)->rect.w==editor.Geometry().Columns());
    editor.SetEditing(true);settle();
    assert(FindCard(result,0).resize.GetWidth()==0.f);
    editor.SetEditing(false);cards[0].policy.full=false;settle();
    // At a narrower viewport exercise parent scroll and logical conversion.
    settle(520.f);assert(scrollMax>0.f);
    forceScroll=std::min(100.f,scrollMax);frame(outside,false,520.f);frame(outside,false,520.f);
    assert(scrollY>0.f);
    for(const auto& c:result.cards){
        const auto* p=G::Find(editor.Geometry().Committed(),c.id);assert(p);
        assert(result.grid.X(c.bounds.Min.x)==p->rect.x&&result.grid.Y(c.bounds.Min.y)==p->rect.y);
    }
    forceScroll=0.f;frame(outside,false,520.f);frame(outside,false,520.f);
    settle();assert(writes==2);
    // Variable native body content: deliberately underestimate, observe
    // overflow inside its clipped child, then converge without overlap.
    const auto measuredBefore=editor.Geometry().Committed();
    const auto oldHeight=G::Find(measuredBefore,1)->rect.h;
    const auto measurementPreferences=editor.Geometry().PreferredLayouts();
    extraRows[1]=12;++cards[1].revision;
    frame(outside,false);
    assert(FindCard(result,1).rendered&&FindCard(result,1).overflow);
    settle();
    assert(G::Find(editor.Geometry().Committed(),1)->rect.h>oldHeight);
    assert(FindCard(result,1).rendered&&!FindCard(result,1).overflow);
    assert(result.policyUpdates==0&&SamePreferences(measurementPreferences,editor.Geometry().PreferredLayouts()));
    extraRows[1]=0;++cards[1].revision;settle();
    assert(G::Find(editor.Geometry().Committed(),1)->rect.h==oldHeight);
    const float spacing=ImGui::GetStyle().ItemSpacing.y;
    ImGui::GetStyle().ItemSpacing.y=spacing+3.f;settle();
    assert(std::none_of(result.cards.begin(),result.cards.end(),[](const auto& c){return c.rendered&&c.overflow;}));
    ImGui::GetStyle().ItemSpacing.y=spacing;settle();
    assert(SamePreferences(measurementPreferences,editor.Geometry().PreferredLayouts())&&writes==2);

    // Use the same eleven native card bodies for a deterministic geometry
    // stress layout. Fixed row spans here isolate input/collision evidence
    // from the separately qualified width-dependent content measurement.
    const G::Rect stressRects[]={{0,0,4,8},{4,0,4,8},{8,0,4,8},
        {0,16,4,8},{4,16,4,8},{8,16,4,8},{0,24,8,8},{8,24,4,8},
        {0,32,4,8},{4,32,4,8},{8,32,4,8}};
    std::vector<G::Widget> stress=widgets;
    const auto variableCards=cards;
    auto resetStress=[&](bool locked=false,bool constrained=false){
        cards=variableCards;
        for(size_t i=0;i<stress.size();++i){
            auto p=G::Policy{};p.minH=p.maxH=8;
            if(i==1&&locked)p.locked=true;
            if(i==0&&constrained){p.minW=3;p.maxW=6;}
            stress[i]={G::Id(i),stressRects[i],p,false};
            cards[i].policy=p;++cards[i].revision;
        }
        assert(editor.Reset(12,stress));forceScroll=0.f;
        settle();editor.SetEditing(true);settle();
        assert(editor.Geometry().Columns()==12&&scrollY==0.f);
    };
    auto begin=[&](G::Id id,G::Operation op,float width=1150.f){
        const auto& c=FindCard(result,id);
        const auto hit=op==G::Operation::Move?c.move:c.resize;
        const auto point=hit.GetCenter();assert(hit.GetWidth()>0.f&&result.viewport.Contains(point));
        frame(point,false,width);frame(point,true,width);
        assert(editor.Active()&&editor.Geometry().Active());
        return point;
    };
    auto dropPoint=[&](ImVec2 point,G::Rect initial,G::Rect requested,G::Operation op){
        if(op==G::Operation::Move){
            point.x+=(requested.x-initial.x)*result.grid.pitchX;
            point.y+=(requested.y-initial.y)*result.grid.pitchY;
        }else point.x+=(requested.w-initial.w)*result.grid.pitchX;
        assert(result.viewport.Contains(point));return point;
    };
    auto nativeOperation=[&](G::Id id,G::Operation op,G::Rect wanted,bool accepted,bool commit,
                             float width=1150.f){
        const auto old=editor.Geometry().Committed();
        const auto prefs=editor.Geometry().PreferredLayouts();
        const auto initial=G::Find(old,id)->rect;
        const auto start=begin(id,op,width);
        auto expectedCore=editor.Geometry();expectedCore.Cancel();
        assert(expectedCore.Begin(id,op));
        assert(expectedCore.Preview(wanted)==accepted);
        const auto target=dropPoint(start,initial,wanted,op);
        const int oldWrites=writes;
        frame(target,true,width);
        assert(editor.Active()&&result.validPreview==accepted);
        assert(editor.Geometry().Committed()==old&&SamePreferences(prefs,editor.Geometry().PreferredLayouts()));
        if(accepted)assert(*editor.Geometry().PreviewLayout()==*expectedCore.PreviewLayout());
        else assert(!editor.Geometry().PreviewLayout());
        frame(target,true,width);
        assert(result.previewEvaluations==0&&writes==oldWrites);
        if(commit){
            frame(target,false,width);
            if(accepted){
                const auto expectedPreview=*expectedCore.PreviewLayout();
                assert(editor.Geometry().Committed()==expectedPreview);
                assert(writes==oldWrites+(expectedPreview!=old?1:0));
                assert(expectedCore.Commit());
                assert(SamePreferences(expectedCore.PreferredLayouts(),editor.Geometry().PreferredLayouts()));
            }else assert(result.cancelled==D::CancelReason::Rejected&&writes==oldWrites&&editor.Geometry().Committed()==old);
        }else{
            frame(target,true,width,true);
            assert(result.cancelled==D::CancelReason::Escape&&writes==oldWrites&&editor.Geometry().Committed()==old);
            frame(outside,false,width);
        }
        assert(!editor.Active());
        settle(width);
    };
    resetStress();
    // Exact equal-size horizontal swap, then vertical movement into the gap.
    nativeOperation(0,G::Operation::Move,{4,0,4,8},true,true);
    assert((G::Find(editor.Geometry().Committed(),1)->rect==G::Rect{0,0,4,8}));
    nativeOperation(0,G::Operation::Move,{4,8,4,8},true,true);
    assert((G::Find(editor.Geometry().Committed(),0)->rect==G::Rect{4,8,4,8}));
    // No-op release creates no durable preference.
    nativeOperation(0,G::Operation::Move,{4,8,4,8},true,true);

    // A wider target displaces multiple neighbors. Compare every rectangle
    // with the independent core oracle, and prove both cancel and commit.
    resetStress();
    nativeOperation(0,G::Operation::Resize,{0,0,8,8},true,false);
    nativeOperation(0,G::Operation::Resize,{0,0,8,8},true,true);
    nativeOperation(0,G::Operation::Resize,{0,0,4,8},true,true);
    resetStress(true);
    nativeOperation(0,G::Operation::Move,{4,0,4,8},false,true);
    nativeOperation(0,G::Operation::Resize,{0,0,8,8},false,true);
    resetStress(false,true);
    nativeOperation(0,G::Operation::Resize,{0,0,1,8},true,true);
    assert(G::Find(editor.Geometry().Committed(),0)->rect.w==3);
    nativeOperation(0,G::Operation::Resize,{0,0,9,8},true,true);
    assert(G::Find(editor.Geometry().Committed(),0)->rect.w==6);

    // Native owner loss and a different focused root must cancel immediately.
    resetStress();
    auto p=begin(0,G::Operation::Move);const int beforeLoss=writes;
    loseOwner=true;frame(p,true);assert(!editor.Active()&&result.cancelled==D::CancelReason::Ownership&&writes==beforeLoss);
    frame(outside,false);settle();
    p=begin(0,G::Operation::Move);loseFocus=true;frame(p,true);
    assert(!editor.Active()&&(result.cancelled==D::CancelReason::Focus||result.cancelled==D::CancelReason::Ownership)&&writes==beforeLoss);
    frame(outside,false);settle();

    // Scroll through a real parent child-window while the source becomes
    // clipped. Logical candidate follows the changed origin, not the old
    // screen-space position; ImGui native ownership is retained.
    resetStress();
    assert(scrollMax>0.f);
    p=begin(0,G::Operation::Move);
    const auto scrollPrefs=editor.Geometry().PreferredLayouts();
    const ImVec2 edge(p.x,result.viewport.Max.y-3.f);
    const auto initialScroll=scrollY;
    const auto startY=result.grid.Y(edge.y-(p.y-FindCard(result,0).bounds.Min.y));
    for(int n=0;n<28;++n){frame(edge,true);assert(editor.Active());}
    assert(scrollY>initialScroll&&result.validPreview&&result.snappedCandidate);
    assert(result.snappedCandidate->y>startY);
    assert(SamePreferences(scrollPrefs,editor.Geometry().PreferredLayouts()));
    frame(edge,true,1150.f,true);assert(!editor.Active());
    frame(outside,false);
    forceScroll=0.f;settle();

    // Deliberate edit at a derived width creates only that width's cache.
    // Wider preferences and their support footprint must survive unchanged.
    resetStress();
    const auto widePrefs=editor.Geometry().PreferredLayouts();
    const auto wideGeometry=editor.Geometry().Committed();
    settle(520.f);
    const int narrowCols=editor.Geometry().Columns();
    assert(narrowCols>1&&narrowCols<12);
    const auto narrowInitial=G::Find(editor.Geometry().Committed(),0)->rect;
    auto narrowWanted=narrowInitial;narrowWanted.y+=1;
    nativeOperation(0,G::Operation::Move,narrowWanted,true,true,520.f);
    const auto narrowPrefs=editor.Geometry().PreferredLayouts();
    assert(narrowPrefs.size()==widePrefs.size()+1);
    for(const auto& cache:widePrefs){
        const auto it=std::find_if(narrowPrefs.begin(),narrowPrefs.end(),[&](const auto& c){return c.columns==cache.columns;});
        assert(it!=narrowPrefs.end()&&it->preferred==cache.preferred&&it->footprint==cache.footprint);
    }
    const auto editedNarrow=editor.Geometry().Committed();
    settle();assert(editor.Geometry().Committed()==wideGeometry);
    settle(115.f);assert(editor.Geometry().Columns()==1);
    settle(520.f);assert(editor.Geometry().Committed()==editedNarrow);
    assert(SamePreferences(narrowPrefs,editor.Geometry().PreferredLayouts()));
    settle();

    // Return to the actual content-derived eleven-widget fixture for the
    // timing probes, rather than benchmarking fixed rectangles.
    cards=variableCards;
    assert(editor.Restore(12,widgets,durable));forceScroll=0.f;settle();

    // Record complete native frames, not an estimated geometry complexity.
    const auto benchmark=[&](const char* label,auto tick,int count,bool stable){
        int renders=0,updates=0,previews=0;
        double total=0.,adapter=0.,body=0.;
        for(int n=0;n<count;++n){
            tick(n);renders+=result.rendered;updates+=result.policyUpdates+result.columnUpdates;
            previews+=result.previewEvaluations;total+=frameUs;adapter+=adapterUs;body+=bodyUs;
        }
        std::cout<<"dashboard_grid_imgui: "<<label<<" frames="<<count
                 <<" frame_us="<<total/count<<" adapter_inclusive_us="<<adapter/count
                 <<" body_us="<<body/count<<" adapter_exclusive_us="<<(adapter-body)/count
                 <<" body_calls="<<renders<<" geometry_updates="<<updates
                 <<" preview_evaluations="<<previews<<"\n";
        if(stable)assert(updates==0&&previews==0);
        assert(renders>0);
    };
    settle();benchmark("normal",[&](int){frame(outside,false);},120,true);
    editor.SetEditing(true);settle();
    benchmark("edit-idle",[&](int){frame(outside,false);},120,true);
    auto dragStart=begin(0,G::Operation::Move);
    const auto dy=result.grid.pitchY;
    benchmark("active-drag",[&](int n){
        frame(ImVec2(dragStart.x,dragStart.y+dy*(1+n%3)),true);assert(editor.Active());
    },120,false);
    const auto held=ImVec2(dragStart.x,dragStart.y+dy*2.f);
    frame(held,true);
    benchmark("unchanged-preview",[&](int){frame(held,true);assert(editor.Active());},120,true);
    frame(held,true,1150.f,true);frame(outside,false);settle();
    auto resizeStart=begin(0,G::Operation::Resize);
    const auto dx=result.grid.pitchX;
    benchmark("active-resize",[&](int n){
        frame(ImVec2(resizeStart.x-dx*(1+n%2),resizeStart.y),true);assert(editor.Active());
    },120,false);
    frame(resizeStart,true,1150.f,true);frame(outside,false);settle();
    benchmark("responsive-reflow",[&](int n){frame(outside,false,n%2?1150.f:520.f);},60,false);
    settle();
    benchmark("measurement-change",[&](int n){
        extraRows[1]=n%4;++cards[1].revision;frame(outside,false);
    },60,false);
    extraRows[1]=0;++cards[1].revision;settle();
    // Independently observe the two B1 lead findings on the unmodified
    // audited adapter before the corrective implementation is introduced.
    cards=variableCards;widthProbe=true;
    assert(editor.Reset(12,widgets));forceScroll=0.f;settle();
    const auto b1Normal=editor.Geometry().Committed();
    const auto b1Prefs=editor.Geometry().PreferredLayouts();
    const auto b1Body=FindCard(result,0).body;
    editor.SetEditing(true);settle();
    const auto b1Edit=editor.Geometry().Committed();
    std::cout<<"dashboard_grid_imgui: B1 baseline mode changed_rects="
             <<G::Changes(b1Normal,b1Edit).size()<<" normal_body="<<b1Body.GetHeight()
             <<" edit_body="<<FindCard(result,0).body.GetHeight()<<"\n";
    assert(b1Normal!=b1Edit&&SamePreferences(b1Prefs,editor.Geometry().PreferredLayouts()));
    editor.SetEditing(false);settle();assert(editor.Geometry().Committed()==b1Normal);
    editor.SetEditing(true);settle();
    const auto b2Start=begin(0,G::Operation::Resize);
    const ImVec2 b2Target(b2Start.x-5*result.grid.pitchX,b2Start.y);
    const auto b2Before=editor.Geometry().Committed();
    const int b2Writes=writes;
    frame(b2Target,true);assert(result.validPreview);
    const auto b2Preview=*editor.Geometry().PreviewLayout();
    assert(G::Find(b2Preview,0)->rect.w==3);
    frame(b2Target,false);assert(writes==b2Writes+1&&editor.Geometry().Committed()==b2Preview);
    const auto b2TemporaryPrefs=editor.Geometry().PreferredLayouts();
    settle();
    const auto b2Settled=editor.Geometry().Committed();
    std::cout<<"dashboard_grid_imgui: B2 baseline old_h="<<G::Find(b2Before,0)->rect.h
             <<" preview_h="<<G::Find(b2Preview,0)->rect.h
             <<" settled_h="<<G::Find(b2Settled,0)->rect.h
             <<" changed_rects="<<G::Changes(b2Preview,b2Settled).size()
             <<" persisted_before_measurement="<<(writes==b2Writes+1)<<"\n";
    assert(G::Find(b2Settled,0)->rect.h>G::Find(b2Preview,0)->rect.h);
    assert(b2Preview!=b2Settled&&SamePreferences(b2TemporaryPrefs,editor.Geometry().PreferredLayouts()));
    editor.Leave();ImGui::DestroyContext();
    (void)normal;(void)headers;(void)sortSeen;(void)menuSeen;
    return 0;
}
