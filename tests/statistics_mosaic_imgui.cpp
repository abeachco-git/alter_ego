#include "../src/StatisticsView.h"
#include <cassert>
#include <chrono>
#include <iostream>

namespace S=AlterEgo::Statistics;
namespace V=AlterEgo::StatisticsView;
namespace D=AlterEgo::StatisticsDashboard;
namespace G=AlterEgo::DashboardGrid;
namespace Native=AlterEgo::DashboardGridImGui;
static V::Prepared Fixture(size_t rows,size_t accounts){
    S::Projection p;p.all=accounts>1;
    for(size_t i=0;i<rows;++i){
        S::Row row;row.name="Character "+std::to_string(i)+" with a long name";
        row.account=std::to_string(i%accounts);row.label="Account "+row.account;
        row.profession="Engineer";row.race="Asura";row.seconds=3600;row.deaths=2;
        row.coreStamp=1;row.level=80;row.id=static_cast<int64_t>(i+1);p.rows.push_back(std::move(row));
    }
    for(size_t i=0;i<accounts;++i){
        S::AccountRow account;account.id=std::to_string(i);
        account.label="A deliberately long account name "+std::to_string(i);
        p.accounts.push_back(std::move(account));
    }
    return V::Prepare(std::move(p));
}
static const Native::CardFrame& Card(const Native::Result& r,G::Id id){
    auto i=std::find_if(r.cards.begin(),r.cards.end(),[&](const auto& c){return c.id==id;});
    assert(i!=r.cards.end());return *i;
}
int case_statistics_mosaic_imgui(int,char**){
    // Validate migration independently of native pixels and preserve exact
    // cache reference presence, including a present empty footprint.
    D::Preferences prefs;G::Core model;assert(D::InitialMosaic(model,prefs));
    const auto initial=D::EncodeMosaic(model.PreferredLayouts());
    auto parsed=D::DecodeMosaic(initial);assert(parsed&&D::EncodeMosaic(*parsed)==initial);
    assert(G::Find(model.Committed(),8)->rect.x==G::Find(model.Committed(),9)->rect.x);
    assert(G::Find(model.Committed(),8)->rect.y+G::Find(model.Committed(),8)->rect.h==G::Find(model.Committed(),9)->rect.y);
    auto withFootprint=*parsed;withFootprint.front().footprint=G::Layout{};
    const auto raw=D::EncodeMosaic(withFootprint);
    assert(D::DecodeMosaic(raw)&&D::EncodeMosaic(*D::DecodeMosaic(raw))==raw);
    for(size_t n=0;n<initial.size();++n)
        assert(!D::DecodeMosaic(std::vector<uint32_t>(initial.begin(),initial.begin()+n)));
    auto bad=initial;bad[4]=2;assert(!D::DecodeMosaic(bad));
    bad=initial;bad.push_back(0);assert(!D::DecodeMosaic(bad));
    bad=initial;bad[5]=UINT32_MAX;assert(!D::DecodeMosaic(bad));
    bad=initial;bad[7]=0;assert(!D::DecodeMosaic(bad));
    bad=initial;bad[9]=bad[4];assert(!D::DecodeMosaic(bad));
    auto duplicate=*parsed;duplicate.push_back(duplicate.front());
    assert(!D::DecodeMosaic(D::EncodeMosaic(duplicate)));
    auto custom=D::Preferences::Restore({9,8,4},S::AllSections,1<<8,1<<3,false);
    assert(D::InitialMosaic(model,custom)&&model.Committed().size()==11);
    assert(G::Find(model.Committed(),9)->rect.y==0);
    assert(G::Find(model.Committed(),8)!=nullptr);
    ImGui::CreateContext();
    auto& io=ImGui::GetIO();io.IniFilename=nullptr;io.DisplaySize=ImVec2(1500,1000);
    io.KeyMap[ImGuiKey_Escape]=27;
    unsigned char* atlas=nullptr;int aw=0,ah=0;io.Fonts->GetTexDataAsRGBA32(&atlas,&aw,&ah);
    V::PageEditor page;auto data=Fixture(3,2);
    int writes=0;bool failSave=false;D::Preferences durable=prefs;
    const V::Actions actions{
        [](const S::Row&){},[](const std::string&){return ImVec4(1,1,1,1);},
        [](const std::string&){},[&]{++writes;if(failSave)return false;durable=prefs;return true;},[](const S::Row&){}};
    Native::Result result;const ImVec2 outside(-100,-100);
    double elapsed=0;float scroll=0,forceScroll=-1.f,fontScale=1.f;
    ImVec2 layoutHit{},editHit{};
    auto frame=[&](float width=1260.f,ImVec2 mouse=ImVec2(-100,-100),bool down=false,bool escape=false,bool right=false){
        io.DeltaTime=1.f/60.f;io.MousePos=mouse;io.MouseDown[0]=down;io.MouseDown[1]=right;io.KeysDown[27]=escape;io.FontGlobalScale=fontScale;
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(20,20));ImGui::SetNextWindowSize(ImVec2(width,930));
        ImGui::Begin("Production Statistics fixture",nullptr,ImGuiWindowFlags_NoSavedSettings);
        ImGui::BeginChild("##statistics_page",ImVec2(0,880),false);
        if(forceScroll>=0.f){ImGui::SetScrollY(forceScroll);forceScroll=-1.f;}
        const auto pos=ImGui::GetCursorScreenPos();const auto& style=ImGui::GetStyle();
        const auto ew=ImGui::CalcTextSize(page.editor.Editing()?"Done":"Edit Layout").x+2*style.FramePadding.x;
        editHit=ImVec2(pos.x+ew*.5f,pos.y+ImGui::GetFrameHeight()*.5f);
        layoutHit=ImVec2(pos.x+ew+style.ItemSpacing.x+
            (ImGui::CalcTextSize("Layout").x+2*style.FramePadding.x)*.5f,editHit.y);
        const auto before=std::chrono::steady_clock::now();
        result=V::Render(data,prefs,page,actions);
        elapsed+=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-before).count();
        scroll=ImGui::GetScrollMaxY();
        assert(!result.policyRejected);
        assert(G::Valid(page.editor.Geometry().Committed(),page.editor.Geometry().Columns()));
        int rendered=0;for(size_t i=0;i<result.cards.size();++i){
            const auto& c=result.cards[i];rendered+=c.rendered?1:0;
            for(size_t j=0;j<i;++j){
                assert(!c.bounds.Overlaps(result.cards[j].bounds));
                if(c.submitted&&result.cards[j].submitted)
                    assert(!c.submittedBody.Overlaps(result.cards[j].submittedBody));
            }
        }
        assert(rendered==result.rendered);
        ImGui::EndChild();ImGui::End();ImGui::Render();
    };
    auto settle=[&](float width=1260.f){for(int i=0;i<8;++i)frame(width);};
    settle();assert(writes==1&&prefs.mosaic&&result.cards.size()==11);
    const auto saved=prefs.mosaic;const auto geometry=page.editor.Geometry().Committed();
    page.editor.SetEditing(true);settle();
    assert(page.editor.Geometry().Committed()==geometry&&prefs.mosaic==saved&&writes==1);
    auto source=Card(result,4).move.GetCenter();
    frame(1260.f,source);frame(1260.f,source,true);assert(page.editor.Active());
    const ImVec2 destination(source.x,source.y+2*result.grid.pitchY);
    frame(1260.f,destination,true);assert(page.editor.Active()&&result.validPreview&&writes==1);
    frame(1260.f,destination,true,true);assert(!page.editor.Active()&&prefs.mosaic==saved&&writes==1);
    frame(1260.f,outside);settle();
    source=Card(result,4).move.GetCenter();
    frame(1260.f,source);frame(1260.f,source,true);
    frame(1260.f,ImVec2(source.x,source.y+2*result.grid.pitchY),true);
    assert(result.validPreview&&writes==1);
    frame(1260.f,ImVec2(source.x,source.y+2*result.grid.pitchY),false);
    assert(!page.editor.Active()&&writes==2&&prefs.mosaic!=saved);
    const auto moved=prefs.mosaic;settle();
    page.Leave();settle();assert(prefs.mosaic==moved&&writes==2&&!page.editor.Editing());
    settle(350);settle(200);settle();assert(prefs.mosaic==moved&&writes==2);
    // Large prepared roster and refreshed scope use the same actual body
    // renderers and must not cause a layout write.
    data=Fixture(70,3);page.ContentChanged(true);elapsed=0;
    for(int i=0;i<12;++i)frame();
    assert(writes==2&&prefs.mosaic==moved&&scroll>0.f);
    const double large=elapsed/12.;
    elapsed=0;for(int i=0;i<60;++i)frame();
    std::cout<<"Statistics production large unchanged frame mean us: "<<elapsed/60.
        <<"; first 12 frames mean us: "<<large<<"\n";
    // Reopen from a clean legacy baseline and inject a failed migration.
    page.Leave();page=V::PageEditor{};prefs=D::Preferences{};durable=prefs;data=Fixture(3,2);
    forceScroll=0.f;failSave=true;int attempts=writes;
    settle();assert(writes==attempts+1&&prefs.mosaic&&!durable.mosaic);
    assert(page.saveFailed&&page.Pending(prefs)&&page.durable&&*page.durable==durable);
    const auto migrated=prefs;
    page.Leave();settle();assert(prefs==migrated&&writes==attempts+1&&page.saveFailed);
    // Explicit Retry Save is a real native button; ordinary frames do not
    // retry. Locate it immediately above the grid after the warning.
    failSave=false;
    auto click=[&](ImVec2 p){frame(1260.f,p);frame(1260.f,p,true);frame(1260.f,p);};
    auto retryHit=ImVec2(result.grid.origin.x+25.f,result.grid.origin.y-
        ImGui::GetStyle().ItemSpacing.y-ImGui::GetFrameHeight()*.5f);
    click(retryHit);settle();
    assert(writes==attempts+2&&durable==prefs&&!page.Pending(prefs)&&!page.saveFailed);
    // Move using native input, compare the complete accepted preview, and
    // retain the accepted arrangement when the persistence callback fails.
    click(editHit);settle();assert(page.editor.Editing());
    attempts=writes;failSave=true;
    auto moveStart=Card(result,4).move.GetCenter();
    ImVec2 moveTarget(moveStart.x,moveStart.y+2*result.grid.pitchY);
    frame(1260.f,moveStart);frame(1260.f,moveStart,true);frame(1260.f,moveTarget,true);
    assert(result.validPreview&&page.editor.Geometry().PreviewLayout());
    const auto preview=*page.editor.Geometry().PreviewLayout();
    const auto durableBeforeMove=durable;
    frame(1260.f,moveTarget);
    assert(result.preferenceChanged&&page.editor.Geometry().Committed()==preview&&writes==attempts+1);
    assert(page.Pending(prefs)&&page.saveFailed&&durable==durableBeforeMove);
    const auto acceptedMove=prefs;
    page.Leave();settle();assert(prefs==acceptedMove&&page.Pending(prefs)&&writes==attempts+1);
    // An unrelated qualified SaveSettings completion reconciles the error.
    failSave=false;durable=prefs;page.ObserveSave(prefs,true);
    settle();assert(!page.saveFailed&&!page.Pending(prefs)&&writes==attempts+1);
    // Resize with actual content measurement, including Escape after release.
    click(editHit);settle();assert(page.editor.Editing());
    auto resize=[&](int delta){
        const auto start=Card(result,4).resize.GetCenter();
        const ImVec2 target(start.x+delta*result.grid.pitchX,start.y);
        frame(1260.f,start);frame(1260.f,start,true);assert(page.editor.Active());
        frame(1260.f,target,true);assert(result.validPreview);
        return target;
    };
    const auto resizeBase=page.editor.Geometry();
    const auto beforeResize=prefs;attempts=writes;
    auto target=resize(-2);
    const auto requested=*result.snappedCandidate;
    frame(1260.f,target);assert(page.editor.Settling()&&writes==attempts);
    frame(1260.f,outside,false,true);
    assert(!page.editor.Settling()&&prefs==beforeResize&&writes==attempts);
    settle();assert(page.editor.Geometry().Committed()==resizeBase.Committed());
    target=resize(-2);frame(1260.f,target);assert(page.editor.Settling());
    failSave=true;int settlementFrames=0;
    while(page.editor.Settling()){
        assert(++settlementFrames<=8);frame();
        if(page.editor.Settling())assert(writes==attempts&&prefs==beforeResize);
    }
    assert(settlementFrames>=2&&writes==attempts+1&&page.Pending(prefs)&&page.saveFailed);
    const auto finalGeometry=page.editor.Geometry().Committed();
    const auto actual=G::Find(finalGeometry,4)->rect;
    auto oracle=resizeBase;assert(oracle.Begin(4,G::Operation::Resize)&&oracle.Preview(requested,actual.h));
    assert(*oracle.PreviewLayout()==finalGeometry&&oracle.Commit());
    assert(D::EncodeMosaic(oracle.PreferredLayouts())==*prefs.mosaic);
    assert(actual.w<G::Find(resizeBase.Committed(),4)->rect.w);
    const auto acceptedResize=prefs;
    page.Leave();settle();assert(prefs==acceptedResize&&page.Pending(prefs)&&writes==attempts+1);
    // Simulated restart restores the last durable arrangement, not the
    // unsaved in-memory resize; failure remains observable until restart.
    page.Leave();page=V::PageEditor{};prefs=durable;settle();
    assert(!page.Pending(prefs)&&!page.saveFailed&&prefs==durable&&writes==attempts+1);
    // Disclosure is a disjoint native control and does not begin a drag.
    const auto header=Card(result,4).submittedHeader;
    const ImVec2 disclosure(header.Min.x+8.f*ImGui::GetFontSize()/13.f,header.GetCenter().y);
    failSave=false;attempts=writes;click(disclosure);settle();
    assert(!prefs.Expanded(4)&&!page.editor.Active()&&writes==attempts+1);
    const auto collapsedHeader=Card(result,4).submittedHeader;
    click(ImVec2(collapsedHeader.Min.x+8.f*ImGui::GetFontSize()/13.f,collapsedHeader.GetCenter().y));settle();
    assert(prefs.Expanded(4)&&writes==attempts+2);
    // Default reset is the real Layout popup's last action.
    attempts=writes;failSave=true;click(layoutHit);frame();
    assert(!GImGui->OpenPopupStack.empty());
    auto* popup=GImGui->OpenPopupStack.back().Window;assert(popup&&popup->Active);
    click(popup->DC.LastItemRect.GetCenter());settle();
    assert(writes==attempts+1&&page.saveFailed&&page.Pending(prefs)&&*prefs.mosaic==initial);
    assert(!(durable==prefs));
    failSave=false;durable=prefs;page.ObserveSave(prefs,true);settle();
    assert(!page.Pending(prefs)&&!page.saveFailed);
    // Exercise all-hidden and narrow responsive policies, plus scope and
    // font invalidation during pending native ownership.
    for(auto id:prefs.order)prefs.SetVisible(id,false);
    page.ObserveLoaded(prefs);settle();assert(result.cards.empty());
    click(layoutHit);frame();assert(!GImGui->OpenPopupStack.empty());
    popup=GImGui->OpenPopupStack.back().Window;click(popup->DC.LastItemRect.GetCenter());settle();
    assert(result.cards.size()==11&&prefs.hidden==0);
    attempts=writes;settle(350);settle(125);assert(result.grid.columns==1);
    settle();assert(writes==attempts);
    click(editHit);settle();target=resize(-2);frame(1260.f,target);
    assert(page.editor.Settling());page.ContentChanged(true);settle();
    assert(!page.editor.Settling()&&!page.editor.Editing()&&writes==attempts);
    click(editHit);settle();target=resize(-2);frame(1260.f,target);
    assert(page.editor.Settling());fontScale=1.15f;frame();settle();
    assert(!page.editor.Settling()&&writes==attempts);
    fontScale=1.f;settle();
    std::cout<<"statistics_mosaic_imgui: migration/move/resize/default save failures, native retry, durable reopen, measured settlement oracle, disclosure, all-hidden menu, scope/font cancellation\n";
    // Same compiler, prepared data, native body renderers, and execution
    // environment. Reset per renderer; report mean, median and peak.
    using Clock=std::chrono::steady_clock;
    auto micros=[](Clock::time_point t){return std::chrono::duration<double,std::micro>(Clock::now()-t).count();};
    for(const auto& scale:std::vector<std::pair<size_t,size_t>>{{3,1},{25,2},{70,3}}){
        for(bool legacy:{true,false}){
            const auto preparedAt=Clock::now();auto measured=Fixture(scale.first,scale.second);
            const double preparation=micros(preparedAt);
            D::Preferences localPrefs;V::PageEditor localPage;V::QualificationProfile profile;
            int savedCount=0;V::Actions localActions=actions;localActions.save=[&]{++savedCount;return true;};
            std::vector<double> total,renderer,body;
            int bodies=0,policy=0,columns=0,previews=0;
            auto measure=[&](float width){
                const auto frameAt=Clock::now();io.MousePos=outside;io.MouseDown[0]=false;io.MouseDown[1]=false;
                ImGui::NewFrame();
                ImGui::SetNextWindowPos(ImVec2(20,20));ImGui::SetNextWindowSize(ImVec2(width,930));
                ImGui::Begin(legacy?"Legacy Statistics performance":"Mosaic Statistics performance",nullptr,ImGuiWindowFlags_NoSavedSettings);
                ImGui::BeginChild("##statistics_page",ImVec2(0,880),false);
                const auto renderAt=Clock::now();Native::Result r;
                if(legacy)V::RenderLegacyQualification(measured,localPrefs,localActions,profile);
                else {r=V::Render(measured,localPrefs,localPage,localActions);profile=localPage.profile;}
                const double renderTime=micros(renderAt);
                ImGui::EndChild();ImGui::End();ImGui::Render();
                total.push_back(micros(frameAt));renderer.push_back(renderTime);body.push_back(profile.bodyUs);
                bodies+=profile.bodyCalls;policy+=r.policyUpdates;columns+=r.columnUpdates;previews+=r.previewEvaluations;
            };
            auto report=[&](const char* phase){
                auto stats=[](std::vector<double> values){
                    std::sort(values.begin(),values.end());double sum=0.;for(double x:values)sum+=x;
                    return std::to_string(sum/values.size())+"/"+std::to_string(values[values.size()/2])+"/"+std::to_string(values.back());
                };
                std::cout<<"statistics_mosaic_imgui: "<<(legacy?"legacy":"mosaic")<<" rows="<<scale.first<<" accounts="<<scale.second
                    <<" phase="<<phase<<" frames="<<total.size()<<" prep_us="<<preparation
                    <<" mean/median/max_frame_us="<<stats(total)<<" renderer_us="<<stats(renderer)<<" body_us="<<stats(body)
                    <<" body_calls="<<bodies<<" policy_updates="<<policy<<" column_updates="<<columns
                    <<" preview_evaluations="<<previews<<" writes="<<savedCount<<"\n";
                total.clear();renderer.clear();body.clear();bodies=policy=columns=previews=0;
            };
            for(int i=0;i<8;++i)measure(1260.f);
            report("initial");
            for(int i=0;i<60;++i)measure(1260.f);
            report("unchanged");
            if(!legacy)localPage.editor.SetEditing(true);
            for(int i=0;i<60;++i)measure(1260.f);
            report("idle");
            for(int i=0;i<24;++i)measure(i%2?1260.f:520.f);
            report("responsive");
            io.FontGlobalScale=1.1f;for(int i=0;i<8;++i)measure(1260.f);
            report("font-invalidation");io.FontGlobalScale=1.f;
            localPage.Leave();
        }
    }
    page.Leave();ImGui::DestroyContext();return 0;
}
