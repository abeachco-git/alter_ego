#include "../src/StatisticsView.h"
#include "../src/StatisticsMosaicSettings.h"
#include "ScratchDirectory.h"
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
    {
        S::Projection p;S::AccountRow account;
        account.facts["minis"]={1,0,{}};
        account.facts["novelties"]={1,2,{}};
        account.facts["skin_ownership"]={1,350,{}};
        account.collectionCompletion={{"minis",{0,0,10}},{"skin_ownership",{350,345,500}}};
        p.accounts.push_back(account);
        const auto data=V::Prepare(std::move(p));const auto& metrics=data.accounts.front().collections;
        const auto metric=[&](const std::string& label)->const V::Metric&{
            const auto it=std::find_if(metrics.begin(),metrics.end(),[&](const auto& m){return m.label==label;});
            assert(it!=metrics.end());return *it;
        };
        assert(metric("Miniatures").value=="0"&&metric("Miniatures").total=="10");
        assert(metric("Miniatures").detail.find("0.0%")!=std::string::npos);
        assert(metric("Mount skins").value=="Unknown"&&metric("Mount skins").total.empty());
        const auto& wardrobe=metric("Wardrobe skins");
        assert(wardrobe.value=="345"&&wardrobe.total=="500");
        assert(wardrobe.detail.find("69.0%")!=std::string::npos);
        assert(wardrobe.detail.find("5 outside")!=std::string::npos);
        assert(metric("Novelties").value=="2"&&metric("Novelties").total.empty());
        assert(metric("Dyes").value=="Unknown"&&metric("Dyes").total.empty());
        assert(metric("Finishers").detail.find("Permanent finishers only")!=std::string::npos);
        assert(metric("Decorations").detail.find("Distinct placed decoration types")!=std::string::npos);
        assert(metric("Recipes").total.empty());
    }
    // Capacity uses the existing core-qualified level and numeric ordering,
    // but only the five storage/tab quantities contribute to Known total.
    {
        S::Projection p;
        S::Row a;a.name="A";a.coreStamp=1;a.level=80;a.capacity={8,7,160,151,3,2};
        S::Row b;b.name="B";b.coreStamp=1;b.level=12;b.capacity={5,4,100,0,4,3};
        S::Row c;c.name="C";c.level=80;c.capacity.bagSlots=6;
        p.rows={a,b,c};
        auto data=V::Prepare(std::move(p));
        assert((data.capacityCells[0]==std::array<std::string,7>{"A","80","8","160","151","3","2"}));
        assert((data.capacityCells[1]==std::array<std::string,7>{"B","12","5","100","0","4","3"}));
        assert((data.capacityCells[2]==std::array<std::string,7>{"C","Unknown","6","Unknown","Unknown","Unknown","Unknown"}));
        assert((data.capacityTotals==std::array<std::string,5>{"19","260","151","7","5"}));
        assert((data.capacityKnown==std::array<size_t,5>{3,2,2,2,2}));
        for(bool asc:{true,false}){
            const auto ordered=S::Ordered(data.rows,S::Level,asc);
            assert(ordered[0]->name==(asc?"B":"A")&&ordered[1]->name==(asc?"A":"B")&&ordered[2]->name=="C");
        }
    }
    // Stable IDs survive a preference round trip; malformed or duplicate
    // column identities cannot replace the default permutation.
    {
        D::Preferences p;
        std::swap(p.tableColumns[0][0],p.tableColumns[0][2]);
        AlterEgo::Settings::Json doc;
        D::WritePreferences(doc,p);
        assert(D::ReadPreferences(doc)==p);
        doc[D::TableColumnsPreferenceKey][0][0]=doc[D::TableColumnsPreferenceKey][0][1];
        const auto invalid=D::ReadPreferences(doc);
        assert(invalid.tableColumnsOpaque&&invalid.tableColumns==D::DefaultTableColumns);
    }
    // Measured first-fit placement is deterministic, bounded and uses the
    // existing geometry engine. Test narrow and wide layouts independently
    // of the rendering adapter and retain the real generation timing.
    for(int columns:{1,12,36,64}){
        std::array<G::Rect,12> sizes{};
        for(auto id:D::InitialPriority)sizes[id]={0,0,std::min(columns,int(id==4?26:id==7?17:10)),int(id==11?23:5)};
        G::Core first;assert(D::ContentMosaic(first,columns,sizes));
        assert(G::Valid(first.Committed(),columns)&&first.Committed().size()==11);
        assert(G::Find(first.Committed(),7)->rect.x==0&&G::Find(first.Committed(),7)->rect.y==0);
        for(auto id:D::InitialPriority)assert(G::Find(first.Committed(),id)->rect.w==sizes[id].w);
        const auto start=std::chrono::steady_clock::now();
        for(int n=0;n<100;++n){G::Core repeat;assert(D::ContentMosaic(repeat,columns,sizes));assert(repeat.Committed()==first.Committed());}
        std::cout<<"Statistics initial layout columns="<<columns<<" mean us: "
            <<std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count()/100.<<"\n";
    }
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
    // Real v1 coordinates, including separate cached widths, hidden
    // identities and present footprints, migrate without changing y/h.
    auto legacyWidgets=D::MosaicWidgets(prefs,false);
    for(auto& w:legacyWidgets){w.preferred.x/=D::MosaicHorizontalScale;w.preferred.w/=D::MosaicHorizontalScale;}
    G::Core oldModel;assert(oldModel.Reset(D::LegacyMosaicColumns,legacyWidgets));
    auto oldCaches=oldModel.PreferredLayouts();
    auto narrowCache=oldCaches.front();narrowCache.columns/=2;
    for(auto& placed:narrowCache.preferred){placed.rect.x/=2;placed.rect.w/=2;}
    narrowCache.footprint=G::Layout{};
    oldCaches.push_back(narrowCache);
    auto legacyRaw=D::EncodeMosaic(oldCaches);legacyRaw.front()=D::LegacyMosaicVersion;
    const auto converted=D::DecodeMosaic(legacyRaw);assert(converted&&converted->size()==oldCaches.size());
    for(size_t i=0;i<oldCaches.size();++i){
        const auto& before=oldCaches[i];const auto& after=(*converted)[i];
        assert(after.columns==before.columns*D::MosaicHorizontalScale);
        assert(after.footprint.has_value()==before.footprint.has_value());
        const auto check=[](const G::Layout& a,const G::Layout& b){
            assert(a.size()==b.size());
            for(const auto& placed:a){const auto* x=G::Find(b,placed.id);assert(x);
                assert(x->rect.x==placed.rect.x*D::MosaicHorizontalScale&&x->rect.w==placed.rect.w*D::MosaicHorizontalScale);
                assert(x->rect.y==placed.rect.y&&x->rect.h==placed.rect.h);}
        };
        check(before.preferred,after.preferred);
        if(before.footprint)check(*before.footprint,*after.footprint);
    }
    assert(D::DecodeMosaic(D::EncodeMosaic(*converted)));
    G::Core reflow;assert(reflow.Restore(D::MosaicColumns,D::MosaicWidgets(prefs,true),*converted));
    for(int columns:{1,4,17,36,64,19,36}){assert(reflow.SetColumns(columns));assert(G::Valid(reflow.Committed(),columns));}
    auto custom=D::Preferences::Restore({9,8,4},S::AllSections,1<<8,1<<3,false);
    assert(D::InitialMosaic(model,custom)&&model.Committed().size()==11);
    assert(G::Find(model.Committed(),9)->rect.y==0);
    assert(G::Find(model.Committed(),8)!=nullptr);
    ImGui::CreateContext();
    auto& io=ImGui::GetIO();io.IniFilename=nullptr;io.DisplaySize=ImVec2(1500,1000);
    io.KeyMap[ImGuiKey_Escape]=27;
    unsigned char* atlas=nullptr;int aw=0,ah=0;io.Fonts->GetTexDataAsRGBA32(&atlas,&aw,&ah);
    V::PageEditor page;auto data=Fixture(3,2);
    namespace Store=AlterEgo::Settings;
    TestSupport::ScratchDirectory scratch("ae-statistics-mosaic");
    const auto root=scratch.dir.u8string(),settingsPath=AlterEgo::Storage::Paths(root).Settings().u8string();
    assert(Store::Owner().Start(AlterEgo::Storage::Paths(root).Settings()));
    const auto persist=[&]{
        Store::Json doc={{"show_age",true},{"future_layout_test",{{"value",17}}}};
        D::WritePreferences(doc,prefs);Store::Save(root,"settings.json",doc);
        const auto savedDoc=Store::Load(root,"settings.json");
        assert(savedDoc&&savedDoc->at("show_age")==true&&savedDoc->at("future_layout_test").at("value")==17);
        return D::ReadPreferences(*savedDoc);
    };
    auto readDurable=[&]{return D::ReadPreferences(*Store::Load(root,"settings.json"));};
    int writes=0;bool failSave=false;D::Preferences durable=prefs;
    int64_t opened=0,contextAction=0;int decoratedNames=0;
    const V::Actions actions{
        [&](const S::Row& r){opened=r.id;},[](const std::string&){return ImVec4(1,1,1,1);},
        [](const std::string&){},[&]{++writes;if(failSave)return false;durable=persist();assert(durable==prefs);return true;},
        [&](const S::Row& r){if(ImGui::MenuItem("Load Character"))contextAction=r.id;},
        [&](ImDrawList*,ImVec2 min,ImVec2 max,const std::string& profession,const std::string& label){
            assert(!profession.empty()&&!label.empty()&&max.x>=min.x);++decoratedNames;
        },18.f};
    (void)settingsPath;
    Native::Result result;const ImVec2 outside(-100,-100);
    double elapsed=0,frameUs=0,rendererUs=0;float scroll=0,scrollY=0,forceScroll=-1.f,fontScale=1.f;
    ImVec2 layoutHit{},editHit{};
    auto frame=[&](float width=1260.f,ImVec2 mouse=ImVec2(-100,-100),bool down=false,bool escape=false,bool right=false){
        const auto frameAt=std::chrono::steady_clock::now();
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
        rendererUs=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-before).count();elapsed+=rendererUs;
        scroll=ImGui::GetScrollMaxY();scrollY=ImGui::GetScrollY();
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
        frameUs=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-frameAt).count();
    };
    auto settle=[&](float width=1260.f){for(int i=0;i<8;++i)frame(width);};
    settle();assert(writes==1&&prefs.mosaic&&result.cards.size()==11);
    assert(decoratedNames>0&&data.characterReserve==18.f);
    const auto firstGenerated=*prefs.mosaic;
    const auto generated=D::DecodeMosaic(firstGenerated);assert(generated);
    const auto* crafting=G::Find(generated->front().preferred,7);
    assert(crafting&&crafting->rect.x==0&&crafting->rect.y==0);
    // A generated layout stays stable across ordinary frames.
    for(int i=0;i<8;++i){frame();assert(!result.policyUpdates&&!result.columnUpdates&&writes==1&&*prefs.mosaic==firstGenerated);}
    const auto squareColumns=[](const Native::Grid& g){
        return std::max(1,Native::Grid::Round((g.width+g.gapX)/g.pitchY,G::MaxColumns));
    };
    const int wideColumns=result.grid.columns;
    assert(wideColumns>D::LegacyMosaicColumns&&wideColumns==squareColumns(result.grid));
    assert(std::abs(result.grid.pitchX-result.grid.pitchY)<result.grid.pitchY*.15f||wideColumns==G::MaxColumns);
    // A later table can relocate ImGui's single-sort record. Model the
    // obsolete pointer with valid storage containing an unrelated record.
    const ImGuiTableColumnSortSpecs unrelatedSort;
    const auto characterTableId=ImHashStr("##character_statistics_measured",0,page.profile.bodyIds[4]);
    auto* characterTable=GImGui->Tables.GetByKey(characterTableId);
    assert(characterTable&&characterTable->SortSpecs.SpecsCount==1);
    characterTable->SortSpecs.Specs=&unrelatedSort;
    frame();
    assert(data.characterOrder.column==S::Playtime&&!data.characterOrder.ascending);
    assert(data.characterOrder.rows.size()==data.rows.size()&&page.profile.characterId>0);
    characterTable=GImGui->Tables.GetByKey(characterTableId);
    assert(characterTable);
    characterTable->SortSpecs.Specs=&characterTable->SortSpecsSingle;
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
    const auto moved=prefs.mosaic;assert(readDurable()==prefs);settle();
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
    Store::Json legacyDoc={{"show_age",true},{"future_layout_test",{{"value",17}}}};D::WritePreferences(legacyDoc,prefs);
    Store::Replace(root,{{"settings.json",legacyDoc}});
    forceScroll=0.f;failSave=true;int attempts=writes;
    settle();assert(writes==attempts+1&&prefs.mosaic&&!durable.mosaic);
    assert(page.saveFailed&&page.Pending(prefs)&&page.durable&&*page.durable==durable&&readDurable()==durable);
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
    failSave=false;durable=persist();page.ObserveSave(prefs,true);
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
    page.Leave();page=V::PageEditor{};assert(Store::Owner().Close());
    assert(Store::Owner().Start(AlterEgo::Storage::Paths(root).Settings()));prefs=readDurable();settle();
    assert(!page.Pending(prefs)&&!page.saveFailed&&prefs==durable&&writes==attempts+1);
    // Disclosure is a disjoint native control and does not begin a drag.
    const auto header=Card(result,4).submittedHeader;
    const ImVec2 disclosure(header.Min.x+8.f*ImGui::GetFontSize()/13.f,header.GetCenter().y);
    failSave=false;attempts=writes;click(disclosure);settle();
    assert(!prefs.Expanded(4)&&!page.editor.Active()&&writes==attempts+1);
    assert(!Card(result,4).submitted&&!Card(result,4).rendered);
    assert(Card(result,4).bounds.GetHeight()<=result.grid.pitchY);
    const auto collapsedHeader=Card(result,4).submittedHeader;
    click(ImVec2(collapsedHeader.Min.x+8.f*ImGui::GetFontSize()/13.f,collapsedHeader.GetCenter().y));settle();
    assert(prefs.Expanded(4)&&writes==attempts+2);
    // Default reset is the real Layout popup's last action.
    attempts=writes;failSave=true;click(layoutHit);frame();
    assert(!GImGui->OpenPopupStack.empty());
    auto* popup=GImGui->OpenPopupStack.back().Window;assert(popup&&popup->Active);
    click(popup->DC.LastItemRect.GetCenter());settle();
    assert(writes==attempts+1&&page.saveFailed&&page.Pending(prefs)&&*prefs.mosaic==firstGenerated);
    assert(!(durable==prefs));
    failSave=false;durable=persist();page.ObserveSave(prefs,true);settle();
    assert(!page.Pending(prefs)&&!page.saveFailed);
    // Exercise all-hidden and narrow responsive policies, plus scope and
    // font invalidation during pending native ownership.
    for(auto id:prefs.order)prefs.SetVisible(id,false);
    page.ObserveLoaded(prefs);settle();assert(result.cards.empty());
    click(layoutHit);frame();assert(!GImGui->OpenPopupStack.empty());
    popup=GImGui->OpenPopupStack.back().Window;click(popup->DC.LastItemRect.GetCenter());settle();
    assert(result.cards.size()==11&&prefs.hidden==0);
    attempts=writes;settle(350);settle(125);assert(result.grid.columns==squareColumns(result.grid)&&result.grid.columns<wideColumns);
    settle();assert(writes==attempts);
    click(editHit);settle();target=resize(-2);frame(1260.f,target);
    assert(page.editor.Settling());page.ContentChanged(true);settle();
    assert(!page.editor.Settling()&&!page.editor.Editing()&&writes==attempts);
    click(editHit);settle();target=resize(-2);frame(1260.f,target);
    assert(page.editor.Settling());fontScale=1.15f;frame();settle();
    assert(!page.editor.Settling()&&writes==attempts);
    fontScale=1.f;settle();
    // Actual native menu inputs. Discover item hit regions by native hovered
    // ID (including the pushed stable card ID), not by assumed row spacing.
    auto popupItem=[&](const char* label,std::optional<uint32_t> card=std::nullopt){
        assert(!GImGui->OpenPopupStack.empty());
        auto* w=GImGui->OpenPopupStack.back().Window;assert(w&&w->Active);
        ImGuiID seed=w->IDStack[0];
        if(card){const int id=static_cast<int>(*card);seed=ImHashData(&id,sizeof(id),seed);}
        const ImGuiID expected=ImHashStr(label,0,seed);
        const auto pos=w->Pos,size=w->Size;
        for(float y=pos.y+3.f;y<pos.y+size.y-2.f;y+=3.f){
            const ImVec2 hit(pos.x+size.x*.5f,y);frame(1260.f,hit);
            if(GImGui->HoveredId==expected){click(hit);return;}
        }
        std::cerr<<"missing native menu item "<<label<<"\n";assert(false);
    };
    auto openLayout=[&]{click(layoutHit);frame();assert(!GImGui->OpenPopupStack.empty());};
    auto titleContext=[&](uint32_t id){
        const auto h=Card(result,id).submittedHeader;
        const ImVec2 hit(h.Min.x+38.f,h.GetCenter().y);
        frame(1260.f,hit);frame(1260.f,hit,false,false,true);frame(1260.f,hit);frame();
        assert(!GImGui->OpenPopupStack.empty());
    };
    page.editor.SetEditing(false);settle();
    attempts=writes;
    openLayout();popupItem("Collapse All");settle();
    assert(writes==attempts+1);
    for(auto id:prefs.order)assert(!prefs.Expanded(id));
    openLayout();popupItem("Expand All");settle();
    for(auto id:prefs.order)assert(prefs.Expanded(id));
    assert(writes==attempts+2);
    titleContext(4);popupItem("Full Width");settle();
    assert(prefs.Full(4)&&G::Find(page.editor.Geometry().Committed(),4)->rect.w==result.grid.columns);
    titleContext(4);popupItem("Automatic");settle();assert(!prefs.Full(4));
    titleContext(4);popupItem("Hide Card");settle();assert(!prefs.Visible(4)&&!G::Find(page.editor.Geometry().Committed(),4));
    openLayout();popupItem(D::Title(4),4);settle();assert(prefs.Visible(4)&&result.cards.size()==11);
    assert(writes==attempts+6&&readDurable()==prefs);
    // Sort through the actual table header and use the actual selectable
    // character row and contextual action, with stable host IDs.
    const auto oldSort=data.characterOrder.column;
    assert(page.profile.characterSort.GetWidth()>0.f&&page.profile.characterSort.GetHeight()>0.f);
    click(page.profile.characterSort.GetCenter());settle();
    assert(oldSort!=S::Name&&data.characterOrder.column==S::Name&&writes==attempts+6);
    assert(page.profile.characterId>0);
    auto rowId=page.profile.characterId;
    click(page.profile.characterRow.GetCenter());assert(opened==rowId);
    settle();const auto hit=page.profile.characterRow.GetCenter();rowId=page.profile.characterId;
    frame(1260.f,hit);frame(1260.f,hit,false,false,true);frame(1260.f,hit);frame();
    assert(!GImGui->OpenPopupStack.empty());popupItem("Load Character");
    assert(contextAction==rowId&&writes==attempts+6&&!page.editor.Active());settle();
    const auto headerId=page.profile.headerIds[4],bodyId=page.profile.bodyIds[4];
    assert(headerId&&bodyId);
    // Deliberate width-specific edit, durable close/reopen, and return to
    // the original wide cache. Use the exact core preview as the oracle.
    settle(520.f);const int narrowColumns=result.grid.columns;assert(narrowColumns<wideColumns&&narrowColumns==squareColumns(result.grid));
    page.editor.SetEditing(true);settle(520.f);
    // Content-aware defaults can put this specific card below the visible
    // viewport at narrow widths. Exercise the same native drag after a real
    // scroll, not an InvisibleButton whose returned rectangle is clipped.
    attempts=writes;
    auto narrowSource=Card(result,4).move.GetCenter();
    ImVec2 narrowTarget(narrowSource.x,narrowSource.y+2*result.grid.pitchY);
    if(!result.viewport.Contains(narrowSource)||!result.viewport.Contains(narrowTarget)){
        const float desired=result.viewport.Min.y+3*result.grid.pitchY;
        forceScroll=std::clamp(scrollY+narrowSource.y-desired,0.f,scroll);
        std::cout<<"Statistics narrow drag scroll "<<scrollY<<" -> "<<forceScroll
            <<"; grip y="<<narrowSource.y<<"; viewport="
            <<result.viewport.Min.y<<".."<<result.viewport.Max.y<<std::endl;
        settle(520.f);
        narrowSource=Card(result,4).move.GetCenter();
        narrowTarget=ImVec2(narrowSource.x,narrowSource.y+2*result.grid.pitchY);
    }
    assert(result.viewport.Contains(narrowSource)&&result.viewport.Contains(narrowTarget));
    frame(520.f,narrowSource);frame(520.f,narrowSource,true);
    assert(page.editor.Active());
    frame(520.f,narrowTarget,true);
    assert(result.validPreview&&page.editor.Geometry().PreviewLayout());
    const auto narrowPreview=*page.editor.Geometry().PreviewLayout();
    frame(520.f,narrowTarget);assert(writes==attempts+1&&page.editor.Geometry().Committed()==narrowPreview);
    const auto narrowSaved=prefs;
    auto caches=D::DecodeMosaic(*narrowSaved.mosaic);assert(caches&&caches->size()>=2);
    assert(std::any_of(caches->begin(),caches->end(),[&](const auto& c){return c.columns==narrowColumns&&c.footprint.has_value();}));
    page.Leave();page=V::PageEditor{};assert(Store::Owner().Close());
    assert(Store::Owner().Start(AlterEgo::Storage::Paths(root).Settings()));prefs=readDurable();
    settle(520.f);assert(prefs==narrowSaved&&writes==attempts+1);
    // Return to the original wide viewport before exercising its native
    // card/header controls. Scrolling never changes the saved anchors.
    forceScroll=0.f;settle();
    assert(page.profile.headerIds[4]==headerId&&page.profile.bodyIds[4]==bodyId&&prefs==narrowSaved);
    // Cancel on content change, viewport change and actual departure, not
    // merely by toggling the mode. No extra persistence is authorized.
    page.editor.SetEditing(true);settle();attempts=writes;target=resize(-2);frame(1260.f,target);
    assert(page.editor.Settling());page.ContentChanged(false);frame();settle();
    assert(!page.editor.Settling()&&writes==attempts);
    target=resize(-2);frame(1260.f,target);assert(page.editor.Settling());
    frame(520.f);settle(520.f);assert(!page.editor.Settling()&&writes==attempts);
    settle();auto dragStart=Card(result,4).move.GetCenter();
    frame(1260.f,dragStart);frame(1260.f,dragStart,true);assert(page.editor.Active());
    page.Leave();assert(!page.editor.Active()&&!page.editor.Editing());frame();settle();
    assert(writes==attempts&&prefs==narrowSaved);
    // Native scroll access to the final card in a large fixture; no
    // permanent overflow in submitted visible bodies after convergence.
    data=Fixture(70,3);page.ContentChanged(true);settle();assert(scroll>0.f);
    forceScroll=scroll;settle();assert(scrollY>0.f);
    auto last=std::max_element(result.cards.begin(),result.cards.end(),[](const auto& a,const auto& b){return a.bounds.Max.y<b.bounds.Max.y;});
    assert(last!=result.cards.end()&&last->rendered);
    for(const auto& card:result.cards)if(card.rendered)assert(!card.overflow);
    assert(writes==attempts);
    // Malformed opaque data survives ordinary saves exactly, then an actual
    // explicit Restore Default Layout replaces it and the next restart opens.
    page.Leave();page=V::PageEditor{};auto damaged=*Store::Load(root,"settings.json");
    damaged[D::MosaicPreferenceKey]={-1,"future",1.5};
    Store::Save(root,"settings.json",damaged);prefs=readDurable();assert(prefs.mosaicOpaque);
    forceScroll=0.f;data=Fixture(3,2);settle();assert(page.invalidSaved&&writes==attempts);
    (void)persist();assert(Store::Load(root,"settings.json")->at(D::MosaicPreferenceKey)==damaged.at(D::MosaicPreferenceKey));
    openLayout();popupItem("Restore Default Layout");settle();
    assert(writes==attempts+1&&!prefs.mosaicOpaque&&!page.invalidSaved&&readDurable()==prefs);
    // Keep timing samples for actual production native drag, resize and
    // measurement-settlement frames, in addition to the comparative phases.
    page.editor.SetEditing(true);settle();attempts=writes;
    auto timing=[&](const char* phase,const std::vector<double>& samples,int count,int previews,int writesBefore){
        double sum=0.,peak=0.;for(auto x:samples){sum+=x;peak=std::max(peak,x);}
        std::cout<<"statistics_mosaic_imgui: production "<<phase<<" frames="<<samples.size()
            <<" mean_frame_us="<<sum/samples.size()<<" peak_frame_us="<<peak<<" body_calls="<<count
            <<" preview_evaluations="<<previews<<" writes="<<writes-writesBefore<<"\n";
    };
    std::vector<double> samples;int calls=0,previews=0;
    dragStart=Card(result,4).move.GetCenter();frame(1260.f,dragStart);frame(1260.f,dragStart,true);
    for(int i=0;i<60;++i){frame(1260.f,ImVec2(dragStart.x,dragStart.y+(1+i%3)*result.grid.pitchY),true);
        assert(page.editor.Active());samples.push_back(frameUs);calls+=result.rendered;previews+=result.previewEvaluations;}
    timing("active-drag",samples,calls,previews,attempts);
    frame(1260.f,dragStart,true,true);frame();settle();assert(writes==attempts);
    samples.clear();calls=previews=0;
    auto rs=Card(result,4).resize.GetCenter();frame(1260.f,rs);frame(1260.f,rs,true);
    for(int i=0;i<60;++i){frame(1260.f,ImVec2(rs.x-(1+i%2)*result.grid.pitchX,rs.y),true);
        assert(page.editor.Active());samples.push_back(frameUs);calls+=result.rendered;previews+=result.previewEvaluations;}
    timing("active-resize",samples,calls,previews,attempts);
    frame(1260.f,ImVec2(rs.x-2*result.grid.pitchX,rs.y));assert(page.editor.Settling());
    samples.clear();calls=previews=0;
    while(page.editor.Settling()){frame();samples.push_back(frameUs);calls+=result.rendered;previews+=result.previewEvaluations;assert(samples.size()<=8);}
    timing("resize-settlement",samples,calls,previews,attempts);
    assert(writes==attempts+1&&readDurable()==prefs);
    page.Leave();page=V::PageEditor{};assert(Store::Owner().Close());
    assert(Store::Owner().Start(AlterEgo::Storage::Paths(root).Settings()));prefs=readDurable();settle();
    assert(writes==attempts+1&&prefs==durable);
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
    page.Leave();ImGui::DestroyContext();assert(Store::Owner().Close());return 0;
}
