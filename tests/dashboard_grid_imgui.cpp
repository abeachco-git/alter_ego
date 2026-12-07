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
    std::array<ImRect,11> toggles{},headers{},tableHeaders{};
    std::array<bool,11> changedDisclosure{};
    std::array<int,11> sortSeen{};
    bool menuSeen=false;int writes=0;float scrollY=0.f,scrollMax=0.f;
    float fontScale=1.f;float forceScroll=-1.f;
    uint64_t scope=1;
    auto frame=[&](ImVec2 mouse,bool down,float width=1150.f,bool escape=false,bool right=false,
                   bool skip=false,bool dismiss=false){
        io.DeltaTime=1.f/60.f;io.MousePos=mouse;io.MouseDown[0]=down;io.MouseDown[1]=right;io.KeysDown[27]=escape;
        io.FontGlobalScale=fontScale;
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(20,20));
        ImGui::SetNextWindowSize(ImVec2(width,790));
        ImGui::Begin("Dashboard grid native fixture",nullptr,ImGuiWindowFlags_NoSavedSettings);
        if(dismiss&&!GImGui->OpenPopupStack.empty())ImGui::ClosePopupToLevel(0,true);
        ImGui::BeginChild("##statistics_host",ImVec2(0,720),false);
        if(forceScroll>=0.f){ImGui::SetScrollY(forceScroll);forceScroll=-1.f;}
        scrollY=ImGui::GetScrollY();scrollMax=ImGui::GetScrollMaxY();
        invokes.fill(0);changedDisclosure.fill(false);
        if(!skip){
            result=editor.Frame("##grid",scope,cards,{},[&](G::Id id){
                ++invokes[id];assert(invokes[id]==1);
                ids[id]=ImGui::GetID("##metrics");
                if(UI::DisclosureToggle("##disclosure",expanded[id],titles[id],ImGui::GetFrameHeight())){
                    expanded[id]=!expanded[id];changedDisclosure[id]=true;
                }
                toggles[id]=ImRect(ImGui::GetItemRectMin(),ImGui::GetItemRectMax());
                ImGui::SameLine();ImGui::TextUnformatted(titles[id]);
                if(ImGui::BeginPopupContextItem("##actions")){
                    if(id==0)menuSeen=true;
                    ImGui::MenuItem("Copy name");ImGui::EndPopup();
                }
                if(!expanded[id])return;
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
                    for(int i=0;i<int(id%3)+1;++i){
                        ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);ImGui::Text("Metric %d",i);
                        ImGui::TableSetColumnIndex(1);ImGui::Text("%d",100+i);
                    }
                    ImGui::EndTable();
                }
            });
            for(size_t id=0;id<changedDisclosure.size();++id)if(changedDisclosure[id])++cards[id].revision;
            writes+=result.preferenceChanged?1:0;
            assert(!result.policyRejected);
            assert(G::Valid(editor.Geometry().Committed(),editor.Geometry().Columns()));
            NoOverlap(result);
            int count=0;for(int n:invokes)count+=n;assert(count==result.rendered);
        }
        ImGui::EndChild();ImGui::End();ImGui::Render();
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
    auto table=tableHeaders[0].GetCenter();
    frame(table,false);frame(table,true);frame(table,false);assert(!editor.Active()&&writes==2);
    auto label=toggles[0].GetCenter();label.x=toggles[0].Max.x+20.f;
    frame(label,false);frame(label,false,1150.f,false,true);frame(label,false);
    assert(!editor.Active()&&writes==2);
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
    // Record complete native frames, not an estimated geometry complexity.
    const auto benchmark=[&](const char* label){
        const auto startTime=std::chrono::steady_clock::now();
        int renders=0,updates=0;
        for(int n=0;n<120;++n){frame(outside,false);renders+=result.rendered;updates+=result.policyUpdates+result.columnUpdates;}
        const auto us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-startTime).count();
        std::cout<<label<<": "<<us/120.0<<" us/frame, "<<renders<<" body calls, "<<updates<<" policy changes\n";
        assert(updates==0);
    };
    settle();benchmark("normal");
    editor.SetEditing(true);settle();benchmark("edit idle");
    editor.Leave();ImGui::DestroyContext();
    (void)normal;(void)headers;(void)sortSeen;(void)menuSeen;
    return 0;
}
