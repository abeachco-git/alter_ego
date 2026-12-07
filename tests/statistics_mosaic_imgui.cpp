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
    auto custom=D::Preferences::Restore({9,8,4},S::AllSections,1<<8,1<<3,false);
    assert(D::InitialMosaic(model,custom)&&model.Committed().size()==11);
    assert(G::Find(model.Committed(),9)->rect.y==0);
    assert(G::Find(model.Committed(),8)!=nullptr);
    ImGui::CreateContext();
    auto& io=ImGui::GetIO();io.IniFilename=nullptr;io.DisplaySize=ImVec2(1500,1000);
    io.KeyMap[ImGuiKey_Escape]=27;
    unsigned char* atlas=nullptr;int aw=0,ah=0;io.Fonts->GetTexDataAsRGBA32(&atlas,&aw,&ah);
    V::PageEditor page;auto data=Fixture(3,2);
    int writes=0;const V::Actions actions{
        [](const S::Row&){},[](const std::string&){return ImVec4(1,1,1,1);},
        [](const std::string&){},[&]{++writes;return true;},[](const S::Row&){}};
    Native::Result result;const ImVec2 outside(-100,-100);
    double elapsed=0;float scroll=0;
    auto frame=[&](float width=1260.f,ImVec2 mouse=ImVec2(-100,-100),bool down=false,bool escape=false){
        io.DeltaTime=1.f/60.f;io.MousePos=mouse;io.MouseDown[0]=down;io.KeysDown[27]=escape;
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(20,20));ImGui::SetNextWindowSize(ImVec2(width,930));
        ImGui::Begin("Production Statistics fixture",nullptr,ImGuiWindowFlags_NoSavedSettings);
        ImGui::BeginChild("##statistics_page",ImVec2(0,880),false);
        const auto before=std::chrono::steady_clock::now();
        result=V::Render(data,prefs,page,actions);
        elapsed+=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-before).count();
        scroll=ImGui::GetScrollMaxY();
        assert(!result.policyRejected);
        assert(G::Valid(page.editor.Geometry().Committed(),page.editor.Geometry().Columns()));
        int rendered=0;for(size_t i=0;i<result.cards.size();++i){
            const auto& c=result.cards[i];rendered+=c.rendered?1:0;
            for(size_t j=0;j<i;++j)assert(!c.bounds.Overlaps(result.cards[j].bounds));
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
    page.Leave();ImGui::DestroyContext();return 0;
}
