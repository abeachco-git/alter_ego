#include "../src/UIControls.h"
#include "../src/CharacterRosterLayout.h"
#include "../src/EquipmentLayout.h"
#include "../src/RefreshUI.h"
#include "../src/CompletionTheme.h"
#include "../src/Clears.h"
#include "../src/VaultAssistanceUI.h"
#include "../src/EntityMenuCore.h"
#include "../src/FastLoadUIState.h"
#include "../src/LiveLocationDemand.h"
#include "../src/LiveInterface.h"
#include "../src/RefreshPolicy.h"
#include "../src/StatisticsDashboardImGui.h"
#include <cassert>
int case_selector_context(int, char**) {
    using namespace AlterEgo::UI;
    using namespace AlterEgo::FastLoadUI;
    {
        using namespace AlterEgo::Live;
        Observation<GWL_EquipmentAppearanceRow> gear;
        gear.disposition=ReadDisposition::ProviderStatus;gear.status=GWL_BUSY;
        assert(ConfigurationReadDeferred(gear));
        gear.disposition=ReadDisposition::Unavailable;gear.status=GWL_UNAVAILABLE;
        assert(ConfigurationReadDeferred(gear));
        gear.malformedReply=true;assert(!ConfigurationReadDeferred(gear));
        gear.malformedReply=false;gear.disposition=ReadDisposition::InvalidPayload;
        assert(!ConfigurationReadDeferred(gear));
        gear.disposition=ReadDisposition::ContextChanged;gear.status=GWL_CONTEXT_CHANGED;
        assert(!ConfigurationReadDeferred(gear));
        gear.disposition=ReadDisposition::ProviderStatus;gear.status=GWL_INCOMPATIBLE_LAYOUT;
        assert(!ConfigurationReadDeferred(gear));
        gear.status=GWL_INCOMPATIBLE_SHARED_LAYOUT;assert(!ConfigurationReadDeferred(gear));
        gear.disposition=ReadDisposition::Accepted;gear.status=GWL_PARTIAL;
        assert(!ConfigurationReadDeferred(gear));
        Observation<GWL_BuildRow> build;build.disposition=ReadDisposition::ProviderStatus;build.status=GWL_BUSY;
        assert(ConfigurationReadDeferred(build));
        using namespace AlterEgo::RefreshEngine;
        const auto received=std::chrono::steady_clock::time_point{}+std::chrono::seconds(100);
        for(auto scope:{LiveReadScope::ActiveBuild,LiveReadScope::ActiveEquipment,
                       LiveReadScope::InactiveBuild,LiveReadScope::InactiveEquipment}){
            assert(LiveObservationFresh(scope,received,received+std::chrono::seconds(9)));
            assert(!LiveObservationFresh(scope,received,received+std::chrono::seconds(10)));
        }
    }
    assert(SubmissionMessage(GWL_OK,"Other")=="Loading Other...");
    assert(SubmissionMessage(GWL_NOT_CONFIRMED,"Other")=="Waiting for character load confirmation.");
    assert(SubmissionMessage(GWL_BUSY,"Other").find("busy")!=std::string::npos);
    assert(SubmissionMessage(GWL_CONTEXT_CHANGED,"Other").find("context changed")!=std::string::npos);
    assert(SubmissionMessage(GWL_STALE_SESSION,"Other")==SubmissionMessage(GWL_CONTEXT_CHANGED,"Other"));
    assert(SubmissionMessage(GWL_STOPPING,"Other").find("stopping")!=std::string::npos);
    assert(SubmissionMessage(GWL_INELIGIBLE,"Other").find("selected character")!=std::string::npos);
    assert(SubmissionMessage(GWL_INCOMPATIBLE_LAYOUT,"Other").find("incompatible")!=std::string::npos);
    assert(SubmissionMessage(GWL_INCOMPATIBLE_SHARED_LAYOUT,"Other")==SubmissionMessage(GWL_INCOMPATIBLE_LAYOUT,"Other"));
    assert(SubmissionMessage(GWL_INCOMPATIBLE_ABI,"Other").find("interface")!=std::string::npos);
    for(auto status:{GWL_INVALID_ARGUMENT,GWL_CAPACITY,GWL_EXHAUSTED})
        assert(SubmissionMessage(status,"Other").find("rejected")!=std::string::npos);
    assert(SubmissionMessage(GWL_UNAVAILABLE,"Other")=="Character load unavailable.");
    assert(SubmissionMessage(99,"Other")=="Character load unavailable.");
    assert(ParseMode("")==Mode::Enabled&&ParseMode("invalid")==Mode::Enabled);
    for(auto mode:{Mode::Disabled,Mode::Enabled,Mode::Confirm})assert(ParseMode(ModeName(mode))==mode);
    assert(*ProviderUnavailableReason(false,true,true,false,GWL_CAP_FAST_LOAD,0,0));
    assert(*ProviderUnavailableReason(true,false,true,false,GWL_CAP_FAST_LOAD,0,0));
    assert(*ProviderUnavailableReason(true,true,false,false,GWL_CAP_FAST_LOAD,0,0));
    assert(*ProviderUnavailableReason(true,true,true,true,GWL_CAP_FAST_LOAD,0,0));
    assert(*ProviderUnavailableReason(true,true,true,false,0,0,0));
    assert(*ProviderUnavailableReason(true,true,true,false,GWL_CAP_FAST_LOAD,GWL_CAP_FAST_LOAD,0));
    assert(*ProviderUnavailableReason(true,true,true,false,GWL_CAP_FAST_LOAD,0,GWL_CAP_FAST_LOAD));
    assert(!*ProviderUnavailableReason(true,true,true,false,GWL_CAP_FAST_LOAD,0,0));
    {
        using AlterEgo::CharacterIdentity::Address;
        Address active{"account","Active",{1,{},1},7},target{"account","Other",{2,{},1},7};
        GWL_Context approved{};approved.size=sizeof(approved);approved.map_id=1;
        approved.session_generation=approved.account_generation=approved.character_generation=1;
        approved.credential_generation=7;
        std::memcpy(approved.character,"Active",6);
        assert(ApprovalMatches(approved,active,target,approved,active,target));
        auto changed=approved;++changed.session_generation;
        assert(!ApprovalMatches(approved,active,target,changed,active,target));
        changed=approved;++changed.map_id;
        assert(!ApprovalMatches(approved,active,target,changed,active,target));
        auto rebound=target;++rebound.binding.revision;
        assert(!ApprovalMatches(approved,active,target,approved,active,rebound));
        rebound=target;++rebound.credentialGeneration;
        assert(!ApprovalMatches(approved,active,target,approved,active,rebound));
        rebound=target;rebound.account="other";
        assert(!ApprovalMatches(approved,active,target,approved,active,rebound));
        assert(!ApprovalMatches(approved,active,active,approved,active,active));
    }
    {
        using namespace AlterEgo::Live;
        using namespace AlterEgo::CharacterIdentity;
        using namespace std::chrono;
        const auto now=GameplayContext::Clock::time_point{}+seconds(1);
        Address active{"account","Active",{1,{},1},7},other{"account","Other",{2,{},1},7},
            third{"account","Third",{3,{},1},7},unknown{"account","Unknown",{4,{},1},7},
            absent{"account","Absent",{5,{},1},7},invalid{"account","Invalid",{6,{},1},7};
        const Bindings bindings{{active.name,active.binding},{other.name,other.binding},{third.name,third.binding},
            {unknown.name,unknown.binding},{absent.name,absent.binding},{invalid.name,invalid.binding}};
        GameplayContext gameplay;
        assert(gameplay.Observe(active,"Active",42,1,1,0,now));
        const auto sample=*gameplay.Current(now);
        auto row=[](const Address& a,uint32_t state,uint32_t map){
            GWL_LocationRow out{};std::memcpy(out.character,a.name.data(),a.name.size());out.state=state;out.map_id=map;return out;
        };
        const std::vector<GWL_LocationRow> rows{row(active,GWL_LOCATION_KNOWN,42),row(other,GWL_LOCATION_KNOWN,5),
            row(third,GWL_LOCATION_KNOWN,8),row(unknown,GWL_LOCATION_UNKNOWN,0),row(invalid,GWL_LOCATION_INVALID,0)};
        LocationDemand demand;
        demand.Renew(other,sample,1,now);
        const auto issued=demand.Issue(sample,1,now);assert(issued);
        // Cursor movement during acquisition doesn't supersede an account-wide reply.
        demand.Renew(active,sample,1,now+milliseconds(50));
        assert(demand.Admits(*issued,sample,1,now+milliseconds(50)));
        assert(demand.Publish(*issued,sample,1,rows,bindings,bindings,now+milliseconds(50)));
        assert(!demand.Admits(*issued,sample,1,now+milliseconds(50)));
        for(const auto& [target,map]:std::vector<std::pair<Address,uint32_t>>{{other,5},{active,42},{third,8},{other,5},{active,42}}){
            const auto t=now+milliseconds(100);
            demand.Renew(target,sample,1,t);
            assert(demand.Map(target,sample,1,t)==map);
            assert(!demand.Issue(sample,1,t)); // no extra provider acquisition
        }
        assert(demand.KnownMaps(sample,1,now+milliseconds(100))==std::set<uint32_t>({5,8,42}));
        const auto unknownRow=demand.Lookup(unknown,sample,1,now+milliseconds(100));
        const auto invalidRow=demand.Lookup(invalid,sample,1,now+milliseconds(100));
        assert(unknownRow&&unknownRow->state==GWL_LOCATION_UNKNOWN);
        assert(invalidRow&&invalidRow->state==GWL_LOCATION_INVALID);
        assert(!demand.Lookup(absent,sample,1,now+milliseconds(100)));
        assert(!demand.Map(unknown,sample,1,now+milliseconds(100))&&!demand.Map(invalid,sample,1,now+milliseconds(100)));
        auto cross=other;cross.account="another";
        assert(!demand.Lookup(cross,sample,1,now+milliseconds(100)));
        cross=other;++cross.credentialGeneration;assert(!demand.Lookup(cross,sample,1,now+milliseconds(100)));
        auto rebound=other;++rebound.binding.revision;assert(!demand.Lookup(rebound,sample,1,now+milliseconds(100)));
        auto renamed=other;renamed.name="Renamed";assert(!demand.Lookup(renamed,sample,1,now+milliseconds(100)));
        auto changed=sample;++changed.wire.session_generation;assert(!demand.Lookup(other,changed,1,now+milliseconds(100)));
        changed=sample;++changed.address.credentialGeneration;++changed.wire.credential_generation;
        assert(!demand.Lookup(other,changed,1,now+milliseconds(100)));
        changed=sample;changed.address.account="another";assert(!demand.Lookup(other,changed,1,now+milliseconds(100)));
        assert(!demand.Lookup(other,sample,2,now+milliseconds(100)));
        // Frame retirement stops acquisition but a quick re-entry reuses data.
        demand.Retire();
        assert(!demand.Issue(sample,1,now+seconds(1)));
        assert(demand.KnownMaps(sample,1,now+seconds(1)).empty());
        demand.Renew(other,sample,1,now+seconds(1));
        assert(demand.Map(other,sample,1,now+seconds(1))==5);
        assert(!demand.Issue(sample,1,now+seconds(1)));
        assert(!demand.Lookup(other,sample,1,now+seconds(10)+milliseconds(50)));
        // Expired hover lease and closed window reject delayed completions.
        demand.Renew(other,sample,1,now+seconds(5));
        auto next=demand.Issue(sample,1,now+seconds(5));assert(next);
        assert(!demand.Admits(*next,sample,1,now+seconds(7)));
        demand.Retire();demand.Renew(third,sample,1,now+seconds(6));
        assert(!demand.Publish(*next,sample,1,rows,bindings,bindings,now+seconds(6)));
        assert(demand.Map(third,sample,1,now+seconds(6))==8);
        demand.Renew(third,sample,1,now+seconds(10));
        auto latest=demand.Issue(sample,1,now+seconds(10));assert(latest);
        Bindings current=bindings;current[other.name]=rebound.binding;current.erase(third.name);
        assert(demand.Publish(*latest,sample,1,rows,bindings,current,now+seconds(10)));
        assert(!demand.Lookup(other,sample,1,now+seconds(10)));
        assert(!demand.Lookup(rebound,sample,1,now+seconds(10)));
        assert(!demand.Lookup(third,sample,1,now+seconds(10)));
        assert(demand.Map(active,sample,1,now+seconds(10))==42);
        assert(!demand.Publish(*next,sample,1,rows,bindings,bindings,now+seconds(10)));
        // Manual action, management/disable and unload use hard cancellation;
        // no delayed response can restore data even on re-entering the view.
        demand.Renew(active,sample,1,now+seconds(15));
        auto pending=demand.Issue(sample,1,now+seconds(15));assert(pending);
        demand.Cancel();demand.Renew(active,sample,1,now+seconds(15));
        assert(!demand.Lookup(active,sample,1,now+seconds(15)));
        assert(!demand.Publish(*pending,sample,1,rows,bindings,bindings,now+seconds(15)));
        assert(!demand.Issue(sample,1,now+seconds(15)));
        demand.Cancel();demand.Renew(active,sample,2,now+seconds(20));
        auto newer=demand.Issue(sample,2,now+seconds(20));assert(newer);
        assert(!demand.Publish(*pending,sample,2,rows,bindings,bindings,now+seconds(20)));
        assert(demand.Publish(*newer,sample,2,rows,bindings,bindings,now+seconds(20)));
        demand.Reconcile(changed,2,now+seconds(20));
        assert(!demand.Lookup(active,sample,2,now+seconds(20)));
        // Batched names can arrive independently of any further roster read.
        LocationMapNames names;
        assert(names.Label(5)=="Map 5"&&names.Label(42)=="Map 42");
        const auto claimed=names.Claim({5,8,42,0},now);
        assert(claimed==std::set<uint32_t>({5,8,42}));
        assert(names.Claim({5,42},now+seconds(1)).empty());
        names.Publish(claimed,{{5,"Other map"},{42,"Active map"},{99,"Unrequested"}});
        assert(names.Label(5)=="Other map"&&names.Label(42)=="Active map"&&names.Label(99)=="Map 99");
        assert(names.Label(8)=="Map 8");
        assert(names.Claim({5,8,42},now+minutes(4)).empty());
        const auto retry=names.Claim({5,8,42},now+minutes(5));assert(retry==std::set<uint32_t>({8}));
        names.Publish(retry,{{8,"Third map"}});assert(names.Label(8)=="Third map");
        assert(names.Claim({11},now)==std::set<uint32_t>({11}));
        names.ReleaseUnstarted(11);
        assert(names.Claim({11},now+seconds(1))==std::set<uint32_t>({11}));
    }
    Confirmation request;assert(!request.Pending());
    request.Begin({"Other","account"},"Active","account","scope");
    assert(request.Pending()&&request.needsOpen);
    assert(request.Matches(Mode::Confirm,"Active","account","scope"));
    assert(!request.Matches(Mode::Disabled,"Active","account","scope"));
    assert(!request.Matches(Mode::Enabled,"Active","account","scope"));
    assert(!request.Matches(Mode::Confirm,"Other","account","scope"));
    assert(!request.Matches(Mode::Confirm,"Active","other-account","scope"));
    assert(!request.Matches(Mode::Confirm,"Active","account","other-scope"));
    request.Clear();assert(!request.Pending()&&!request.needsOpen);
    assert(IsActive("Active","account","Active","account"));
    assert(!IsActive("Other","account","Active","account"));
    assert(!IsActive("Active","other","Active","account"));
    assert(!IsActive("Active","","Active",""));
    {
        using Clock=std::chrono::steady_clock;
        const auto now=Clock::time_point{};
        const auto seconds=[](int n){return std::chrono::seconds(n);};
        AlterEgo::CharacterIdentity::Address target{"account","Other",{4,{},1},7};
        PendingLoad pending;
        pending.Begin(target,now);
        assert(pending.Observe(target,now+seconds(1)).empty());
        auto replaced=target;
        ++replaced.binding.revision;
        assert(pending.Observe(replaced,now+seconds(2)).empty());
        assert(pending.Observe(target,now+seconds(3)).empty());
        assert(pending.Observe({},now+seconds(4)).empty());
        assert(pending.Observe(target,now+seconds(5)).empty());
        assert(pending.Observe(target,now+seconds(8)).empty());
        assert(pending.Observe(target,now+seconds(9))=="Loaded Other.");
        assert(!pending.Pending());
        pending.Begin(target,now);
        assert(pending.Observe(target,now+seconds(59)).empty());
        assert(pending.Observe(target,now+seconds(60))=="Character load not confirmed; no automatic retry.");
        assert(!pending.Pending());
    }
    // Compact/expanded, active match and warning lines, and font scaling
    // all use the same centered block inside the selectable's real bounds.
    for (bool compact : {false, true}) {
        for (float text : {10.f, 13.f, 32.f}) {
            for (int details : {0, 1, 3, 6}) {
                const bool crafting = !compact && details > 0;
                const auto g = MeasureCharacterRoster(compact, text, text + 4.f, details, crafting);
                const float top = g.HeaderTop(100.f, 100.f + g.rowHeight + 4.f);
                assert(g.rowHeight >= g.contentHeight);
                assert(top >= 100.f);
                assert(top - 100.f == 100.f + g.rowHeight + 4.f - (top + g.contentHeight));
                assert(g.TextTop(top) + text * .5f == g.HeaderCenter(top));
                assert(g.headerHeight >= text);
                if (!compact) assert(g.headerHeight >= CharacterRosterLayout::ProfessionIconSize);
            }
        }
    }
    assert(MeasureCharacterRoster(true, 13.f, 17.f, 0, false).rowHeight == 18.f);
    assert(MeasureCharacterRoster(false, 13.f, 17.f, 0, false).rowHeight == 28.f);
    ImGui::CreateContext();
    auto& io=ImGui::GetIO();
    io.IniFilename=nullptr;io.DisplaySize=ImVec2(800,600);
    unsigned char* pixels=nullptr;int width=0,height=0;
    io.Fonts->GetTexDataAsRGBA32(&pixels,&width,&height);
    for(float layoutWidth:{240.f,540.f}){
        ImGui::NewFrame();
        ImGui::SetNextWindowSize(ImVec2(layoutWidth,400.f));
        ImGui::Begin("Aquatic reference callback");
        int callbacks=0;
        EquipmentLayout("aquatic_only",true,[](const char*){ImGui::Dummy(ImVec2(20,20));},
            [](const char*,int){},AquaticSection,[&]{++callbacks;});
        assert(callbacks==1);
        EquipmentLayout("combined",true,[](const char*){ImGui::Dummy(ImVec2(20,20));},
            [](const char*,int){},AllEquipmentSections,[&]{++callbacks;});
        assert(callbacks==2);
        ImGui::End();ImGui::Render();
    }
    // Use actual ImGui windows, not only numerical size helper assertions.
    // The first native auto-fit frame is hidden; verify the visible frames
    // and an independently anchored nested selector against the same root.
    for(bool right:{false,true})for(bool bottom:{false,true}){
        int visible=0,nestedVisible=0;
        for(int frame=0;frame<5;++frame){
            ImGui::NewFrame();
            ImGui::SetNextWindowPos(ImVec2(120,90),ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(300,250),ImGuiCond_Always);
            ImGui::Begin("Contained flyout fixture",nullptr,ImGuiWindowFlags_NoSavedSettings);
            const auto bounds=ContainedFlyoutBounds();
            ImGui::SetCursorScreenPos(ImVec2(right?bounds.Max.x-45.f:bounds.Min.x+12.f,
                bottom?bounds.Max.y-34.f:bounds.Min.y+38.f));
            ImGui::Dummy(ImVec2(30,18));
            if(frame==0)OpenContainedPopup("##outer");
            if(BeginContainedPopup("##outer")){
                if(!ImGui::GetCurrentWindowRead()->Hidden){
                    ++visible;
                    const auto rect=ImGui::GetCurrentWindowRead()->Rect();
                    assert(bounds.Contains(rect));
                }
                ImGui::TextUnformatted("A short option");
                ImGui::Dummy(ImVec2(100,20));
                if(frame==2)OpenContainedPopup("##nested");
                if(BeginContainedPopup("##nested")){
                    if(!ImGui::GetCurrentWindowRead()->Hidden){
                        ++nestedVisible;
                        assert(bounds.Contains(ImGui::GetCurrentWindowRead()->Rect()));
                    }
                    ImGui::TextUnformatted("Nested choice");
                    if(frame==4)ImGui::CloseCurrentPopup();
                    ImGui::EndPopup();
                }
                if(frame==4)ImGui::CloseCurrentPopup();
                ImGui::EndPopup();
            }
            ImGui::End();ImGui::Render();
        }
        assert(visible>0&&nestedVisible>0);
    }
    // Ordinary native combos use the same parent bounds without replacing
    // their item IDs or native input path. Test both edges, oversize explicit
    // constraints, and nesting under an application flyout.
    for(bool nested:{false,true})for(bool right:{false,true})for(bool bottom:{false,true}){
        int visible=0;
        for(int frame=0;frame<7;++frame){
            ImGui::NewFrame();
            ImGui::SetNextWindowPos(ImVec2(120,90),ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(300,250),ImGuiCond_Always);
            ImGui::Begin("Contained combo fixture",nullptr,ImGuiWindowFlags_NoSavedSettings);
            const auto bounds=ContainedFlyoutBounds();
            ImGui::SetCursorScreenPos(ImVec2(right?bounds.Max.x-110.f:bounds.Min.x+12.f,
                bottom?bounds.Max.y-35.f:bounds.Min.y+38.f));
            if(nested){
                ImGui::Dummy(ImVec2(30,18));
                if(frame==0)OpenContainedPopup("##combo_owner");
            }
            const bool owner=!nested||BeginContainedPopup("##combo_owner");
            if(owner){
                if((nested&&frame==2)||(!nested&&frame==0))ImGui::OpenPopup("##bounded_combo");
                ImGui::SetNextWindowSizeConstraints(ImVec2(400,0),ImVec2(600,500));
                if(BeginCombo("##bounded_combo","Choice",0,100.f)){
                    if(!ImGui::GetCurrentWindowRead()->Hidden){
                        ++visible;
                        assert(bounds.Contains(ImGui::GetCurrentWindowRead()->Rect()));
                    }
                    for(int n=0;n<30;++n){
                        ImGui::PushID(n);
                        ImGui::Selectable("A long choice with native selection",n==0);
                        ImGui::PopID();
                    }
                    if(frame==6)ImGui::CloseCurrentPopup();
                    ImGui::EndCombo();
                }
                if(nested){
                    if(frame==6)ImGui::CloseCurrentPopup();
                    ImGui::EndPopup();
                }
            }
            ImGui::End();ImGui::Render();
        }
        assert(visible>0);
    }
    int selected=0,context=-1;
    ImVec2 second,preview;
    const ImVec2 outside(-100,-100);
    auto frame=[&](bool open,ImVec2 mouse,bool right,bool dismiss=false){
        io.DeltaTime=1.f/60.f;io.MousePos=mouse;io.MouseDown[1]=right;
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(40,40));ImGui::SetNextWindowSize(ImVec2(400,300));
        ImGui::Begin("Selector test");
        if(dismiss)ImGui::ClosePopupToLevel(0,true);
        if(open)ImGui::OpenPopup("##selector");
        if(BeginCombo("##selector","Duplicate",0,180)){
            for(int i=0;i<2;++i){
                ImGui::PushID(i+1);
                if(EntityOption("Duplicate",selected==i,[&]{context=i;ImGui::TextUnformatted("Context");}))selected=i;
                if(i==1){auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();second=ImVec2((a.x+b.x)*.5f,(a.y+b.y)*.5f);}
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }else{
            auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();preview=ImVec2((a.x+b.x)*.5f,(a.y+b.y)*.5f);
            ImGui::PushID(selected+1);
            EntityContext("##selected_actions",[&]{context=selected+10;ImGui::TextUnformatted("Selected context");});
            ImGui::PopID();
        }
        ImGui::End();ImGui::Render();
    };
    frame(false,outside,false);frame(false,outside,false);
    frame(true,outside,false);frame(false,outside,false);frame(false,outside,false);
    const auto target=second;
    frame(false,target,true);frame(false,target,false);frame(false,target,false);
    assert(selected==0);assert(context==1);
    frame(false,outside,false,true);frame(false,outside,false);
    context=-1;const auto closed=preview;
    frame(false,closed,true);frame(false,closed,false);frame(false,closed,false);
    assert(selected==0);assert(context==10);
    // The actual native reference row must cover both columns and retain one
    // right-click target, including a wrapped value and the inherited glyph.
    frame(false,outside,false,true);frame(false,outside,false);
    const auto one=MeasureReferenceRow(13,13,13,200);
    const auto wrapped=MeasureReferenceRow(13,39,13,100);
    const auto narrow=MeasureReferenceRow(39,13,13,30);
    assert(one.labelY==one.valueY&&one.linkY==one.height*.5f);
    assert(wrapped.height==39&&wrapped.labelY==13&&wrapped.valueY==0&&wrapped.linkY==19.5f);
    assert(narrow.height==39&&narrow.labelY==0&&narrow.valueY==13);
    ImVec2 labelHit,linkHit,valueHit;int rowContext=0;bool hovered=false,clicked=false;
    auto referenceFrame=[&](ImVec2 mouse,bool right,bool left=false,bool dismiss=false,float w=400.f){
        io.DeltaTime=1.f/60.f;io.MousePos=mouse;io.MouseDown[1]=right;io.MouseDown[0]=left;
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(40,40));ImGui::SetNextWindowSize(ImVec2(w,300));
        ImGui::Begin("Reference test");
        if(dismiss)ImGui::ClosePopupToLevel(0,true);
        if(ImGui::BeginTable("refs",2,ImGuiTableFlags_SizingStretchProp)){
            ImGui::TableSetupColumn("Category",ImGuiTableColumnFlags_WidthFixed,116.f);
            ImGui::TableSetupColumn("Selection",ImGuiTableColumnFlags_WidthStretch);
            clicked=ReferencePreviewRow("##ref","Weapons",
                "Long weapon description with a second and third wrapped line for narrow view",true,"Linked",true,false,
                reinterpret_cast<ImTextureID>(static_cast<intptr_t>(1)),IM_COL32(180,200,220,255));
            const auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();
            const auto* table=ImGui::GetCurrentContext()->CurrentTable;
            assert(a.x<=table->Columns[0].WorkMinX&&b.x>=table->Columns[1].WorkMaxX);
            assert(b.y-a.y>ImGui::GetTextLineHeight());
            labelHit=ImVec2(table->Columns[0].WorkMinX+5,(a.y+b.y)*.5f);
            valueHit=ImVec2(table->Columns[1].WorkMinX+5,(a.y+b.y)*.5f);
            linkHit=ImVec2(table->Columns[1].WorkMaxX-7,(a.y+b.y)*.5f);
            hovered=ImGui::IsItemHovered();
            EntityContext("##ref_actions",[&]{++rowContext;ImGui::TextUnformatted("Actions");});
            ImGui::PushID("missing");
            ReferencePreviewRow("##ref","Fashion","Not set",false,nullptr,false);
            assert(ImGui::GetItemRectMin().y>=b.y-ImGui::GetStyle().ItemSpacing.y);
            ImGui::PopID();
            ImGui::EndTable();
        }
        ImGui::End();ImGui::Render();
    };
    referenceFrame(outside,false);referenceFrame(outside,false);
    referenceFrame(labelHit,false);assert(hovered);
    referenceFrame(valueHit,false);assert(hovered);
    referenceFrame(linkHit,false);assert(hovered);
    referenceFrame(linkHit,true);referenceFrame(linkHit,false);referenceFrame(linkHit,false);
    assert(rowContext>0&&!clicked);
    referenceFrame(outside,false,false,true);referenceFrame(outside,false);
    referenceFrame(labelHit,false,true);referenceFrame(labelHit,false,false);assert(clicked);
    referenceFrame(outside,false,false,false,260.f);referenceFrame(outside,false,false,false,260.f);
    referenceFrame(linkHit,false,false,false,260.f);assert(hovered);
    // Shared equipment target: artwork and wrapped name use one native ID
    // and one context menu; read-only rows never activate an editor.
    ImVec2 equipmentIcon,equipmentName;int equipmentClicks=0,equipmentContexts=0;
    ImGuiID equipmentId=0;
    auto equipmentFrame=[&](ImVec2 mouse,bool left,bool right,bool editable,bool dismiss=false){
        io.DeltaTime=1.f/60.f;io.MousePos=mouse;io.MouseDown[0]=left;io.MouseDown[1]=right;
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(40,40));ImGui::SetNextWindowSize(ImVec2(240,250));
        ImGui::Begin("Equipment row interaction");
        if(dismiss)ImGui::ClosePopupToLevel(0,true);
        const auto pos=ImGui::GetCursorScreenPos();
        EquipmentText text(pos,40.f,ImGui::GetContentRegionAvail().x);
        text.Line("A long equipment name that wraps onto several separate lines",IM_COL32_WHITE);
        text.Line("Stat and upgrade details",IM_COL32_WHITE);
        if(text.HitTarget("##icon",editable))++equipmentClicks;
        const auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();
        assert(a.x==pos.x&&a.y==pos.y&&b.y>=pos.y+40&&b.y>=text.y);
        assert(b.x>=text.x+text.width-1.f);
        if(editable){
            const auto id=ImGui::GetCurrentWindow()->DC.LastItemId;
            if(equipmentId)assert(id==equipmentId);
            equipmentId=id;
        }
        equipmentIcon=ImVec2(a.x+15,a.y+15);
        equipmentName=ImVec2(text.x+8,b.y-5);
        EntityContext("##equipment_menu",[&]{++equipmentContexts;ImGui::TextUnformatted("Equipment");});
        ImGui::TextUnformatted("Next row");
        assert(ImGui::GetItemRectMin().y>=b.y);
        ImGui::End();ImGui::Render();
    };
    equipmentFrame(outside,false,false,true);equipmentFrame(outside,false,false,true);
    for(const auto hit:{equipmentIcon,equipmentName}){
        equipmentFrame(hit,true,false,true);equipmentFrame(hit,false,false,true);
    }
    assert(equipmentClicks==2);
    for(const auto hit:{equipmentIcon,equipmentName}){
        const int before=equipmentContexts;
        equipmentFrame(hit,false,true,true);equipmentFrame(hit,false,false,true);equipmentFrame(hit,false,false,true);
        assert(equipmentContexts>before&&equipmentClicks==2);
        equipmentFrame(outside,false,false,true,true);equipmentFrame(outside,false,false,true);
    }
    equipmentFrame(equipmentName,true,false,false);equipmentFrame(equipmentName,false,false,false);
    assert(equipmentClicks==2);
    // A locked summary and a native selector occupy the same table row
    // even for a long label that would wrap in ordinary browsing.
    auto referenceHeight=[&](bool locked,float width,float scale){
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(40,40));ImGui::SetNextWindowSize(ImVec2(width,300));
        ImGui::Begin(locked?"Locked reference geometry":"Editable reference geometry");
        ImGui::SetWindowFontScale(scale);
        const auto start=ImGui::GetCursorScreenPos().y;
        if(ImGui::BeginTable("refs",2,CompactReferenceTableFlags)){
            CompactReferenceColumns(ImGui::CalcTextSize("Equipment Set").x+8.f);
            if(locked)ReferencePreviewRow("##ref","Weapons",std::string(100,'W'),true,nullptr,true,true);
            else{
                CompactReferenceLabel("Weapons");ImGui::SetNextItemWidth(-1);
                if(BeginCombo("##ref",std::string(100,'W').c_str()))ImGui::EndCombo();
            }
            ImGui::EndTable();
        }
        const auto height=ImGui::GetCursorScreenPos().y-start;
        ImGui::End();ImGui::Render();return height;
    };
    for(float width:{220.f,320.f,700.f})for(float scale:{1.f,22.f/13.f,32.f/13.f}){
        referenceHeight(true,width,scale);referenceHeight(false,width,scale);
        assert(std::abs(referenceHeight(true,width,scale)-referenceHeight(false,width,scale))<1.f);
    }
    // Content measurement counts real native controls and artwork. It
    // does not multiply fixed icon/body dimensions by the font ratio.
    for(float scale:{1.f,22.f/13.f,32.f/13.f}){
        ImGui::NewFrame();ImGui::Begin("Measured editor size");
        ImGui::SetWindowFontScale(scale);
        const auto small=MeasuredEditorSize(300.f,60.f);
        const auto large=MeasuredEditorSize(300.f,120.f);
        assert(small.x==large.x&&std::abs(large.y-small.y-60.f)<.01f);
        const auto pending=MeasuredEditorSize(300.f,60.f,"Save",true,"Error");
        assert(pending.y>small.y);
        ImGui::End();ImGui::Render();
    }
    // Real action-stack geometry must not change between View and Edit.
    for(float width:{60.f,160.f,400.f})for(float scale:{1.f,22.f/13.f,32.f/13.f}){
        ImGui::NewFrame();ImGui::Begin("Header action stack");
        ImGui::SetWindowFontScale(scale);
        const auto stack=HeaderActionStackSize(width);
        const auto origin=ImGui::GetCursorScreenPos();
        ImGui::BeginGroup();
        Button("Edit",ImVec2(stack.x,ActionButtonHeight()),ButtonRole::Compact);
        const auto first=ImGui::GetItemRectMin();
        Button("Share",ImVec2(stack.x,ActionButtonHeight()),ButtonRole::Compact);
        const auto second=ImGui::GetItemRectMin();
        ImGui::EndGroup();
        const auto viewSize=ImGui::GetItemRectSize();
        ImGui::SetCursorScreenPos(ImVec2(origin.x,origin.y+stack.y+20.f));
        ImGui::BeginGroup();
        ActionFooter("stack_test",true,"Save","Cancel",ButtonRole::Standard,nullptr,false,nullptr,false,stack.x);
        ImGui::EndGroup();
        const auto editSize=ImGui::GetItemRectSize();
        assert(std::abs(first.x-second.x)<1.f&&second.y>first.y);
        assert(std::abs(viewSize.x-editSize.x)<1.f&&std::abs(viewSize.y-editSize.y)<1.f);
        assert(std::abs(viewSize.y-stack.y)<1.f&&stack.x<=width);
        ImGui::End();ImGui::Render();
    }
    // Native disclosure identity, hover/context target and expansion are
    // independent of the separately rendered title/status text.
    for(float width:{160.f,340.f,700.f})for(float scale:{1.f,22.f/13.f,32.f/13.f}){
        ImGui::NewFrame();ImGui::SetNextWindowSize(ImVec2(width,400));
        ImGui::Begin("Compare status disclosure");
        ImGui::SetWindowFontScale(scale);
        const auto id=ImGui::GetID("###component_compare_section");
        ImGui::SetNextItemOpen(true,ImGuiCond_Always);
        assert(StatusDisclosureHeader("###component_compare_section","Armor","8 differences",
            ImGui::GetColorU32(DifferenceText),"12 unverified",ImGui::GetColorU32(WarningText),true));
        assert(ImGui::GetCurrentWindow()->DC.LastItemId==id);
        const auto size=ImGui::GetItemRectSize();
        assert(size.x>0.f&&size.y>=ImGui::GetTextLineHeight());
        ImGui::SetNextItemOpen(false,ImGuiCond_Always);
        assert(!StatusDisclosureHeader("###component_compare_section","Armor","Matches",ImGui::GetColorU32(SuccessText),{},0,true));
        assert(ImGui::GetCurrentWindow()->DC.LastItemId==id);
        ImGui::End();ImGui::Render();
    }
    // Same nesting level means identical inline disclosure label positions,
    // irrespective of whether state belongs to a route or a stored group.
    for(float scale:{1.f,22.f/13.f,32.f/13.f}){
        ImGui::NewFrame();ImGui::SetNextWindowSize(ImVec2(420,400));ImGui::Begin("Acquisition disclosure geometry");
        ImGui::SetWindowFontScale(scale);
        const auto key=ImGui::GetID("group");
        ImGui::GetStateStorage()->SetBool(key,true);
        assert(StoredDisclosureHeading("group","Vendor group (3 offers)"));
        const auto groupX=ImGui::GetItemRectMin().x;
        DisclosureHeading("route",false,"Single vendor offer");
        assert(std::abs(groupX-ImGui::GetItemRectMin().x)<.01f);
        const float pitch=ImGui::GetTextLineHeightWithSpacing();
        assert(PickerResultsHeight(1,pitch)<PickerResultsHeight(5,pitch));
        assert(PickerResultsHeight(500,pitch)==PickerResultsHeight(DefaultPickerRows,pitch));
        assert(PickerResultsHeight(3,pitch)<PickerResultsHeight(DefaultPickerRows,pitch));
        ImGui::End();ImGui::Render();
    }
    // Mixed-price overflow must keep a one-line native target across
    // effective fonts and pane widths, and not invoke the unbounded draw.
    for(float scale:{1.f,22.f/13.f,32.f/13.f}){
        ImGui::NewFrame();ImGui::SetNextWindowSize(ImVec2(250,300));
        ImGui::Begin("Shopping bounded price");
        ImGui::SetWindowFontScale(scale);
        int fullDraws=0;
        const auto width=ImGui::GetContentRegionAvail().x;
        BoundedPricePreview(width*4.f,std::string(180,'W'),[&]{++fullDraws;});
        const auto overflowSize=ImGui::GetItemRectSize();
        const float natural=ImGui::CalcTextSize("10g").x;
        BoundedPricePreview(natural,"10g",[&]{++fullDraws;ImGui::TextUnformatted("10g");});
        const auto completeSize=ImGui::GetItemRectSize();
        assert(fullDraws==1&&std::abs(completeSize.y-overflowSize.y)<1.f);
        assert(std::abs(overflowSize.x-width)<1.f&&std::abs(completeSize.x-width)<1.f);
        ImGui::End();ImGui::Render();
    }
    // The price target covers the entire visible cell, even over a
    // spanning selectable and away from the displayed text.
    ImVec2 priceHover;
    bool priceHovered=false;
    const auto priceFrame=[&](ImVec2 mouse){
        io.MousePos=mouse;io.MouseDown[0]=io.MouseDown[1]=false;
        ImGui::NewFrame();ImGui::SetNextWindowPos(ImVec2(40,40));ImGui::SetNextWindowSize(ImVec2(420,260));
        ImGui::Begin("Shopping price hover");
        if(ImGui::BeginTable("prices",2)){
            ImGui::TableNextRow();ImGui::TableNextColumn();
            ImGui::Selectable("Skin",false,ImGuiSelectableFlags_SpanAllColumns);
            ImGui::TableNextColumn();
            const auto pos=ImGui::GetCursorScreenPos();
            const float width=ImGui::GetContentRegionAvail().x;
            priceHover=ImVec2(pos.x+width*.85f,pos.y+ImGui::GetTextLineHeight()*.5f);
            priceHovered=BoundedPricePreview(width*4.f,std::string(180,'W'),[]{assert(false);});
            ImGui::EndTable();
        }
        ImGui::End();ImGui::Render();
    };
    priceFrame(ImVec2(-100,-100));priceFrame(priceHover);priceFrame(priceHover);
    assert(priceHovered);
    priceFrame(ImVec2(-100,-100));assert(!priceHovered);
    // Compare the actual native tab rectangles, including the grouped
    // boundary, at the same style used by an ordinary detail strip.
    auto tabFrame=[&](float w,bool grouped){
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(30,30));ImGui::SetNextWindowSize(ImVec2(w,200));
        ImGui::Begin(grouped?"Grouped tabs":"Ordinary tabs");
        std::vector<ImRect> rects;
        if(ImGui::BeginTabBar("tabs")){
            auto* bar=GImGui->CurrentTabBar;
            const auto next=ImGui::GetID("Third");
            TabGroupGaps gaps(bar,{grouped?next:0u});
            for(const char* name:{"First","Second","Third","Fourth"}){
                const bool visible=ImGui::BeginTabItem(name);
                if(rects.empty())gaps.AfterFirstTab();
                rects.emplace_back(ImGui::GetItemRectMin(),ImGui::GetItemRectMax());
                if(visible)ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::End();ImGui::Render();return rects;
    };
    tabFrame(700,true);tabFrame(700,false);
    tabFrame(700,true);tabFrame(700,false);
    const auto grouped=tabFrame(700,true),ordinary=tabFrame(700,false);
    assert(grouped.size()==4&&ordinary.size()==4);
    for(size_t i=1;i<4;++i){
        const float base=ordinary[i].Min.x-ordinary[i-1].Max.x;
        const float gap=grouped[i].Min.x-grouped[i-1].Max.x;
        assert(std::abs(gap-base-(i==2?TabGroupExtraGap:0.f))<1.f);
    }
    // Exercise the actual grouped-tab handler, not merely its geometry.
    // ImGui's native mouse-down sets ActiveId before our header logic.
    // Clicking the label selects; the chevron opens without selecting;
    // an overlapping window or modal cannot activate the hidden header.
    TabDropdownState dropdown;
    ImVec2 tabLabel{},tabArrow{};
    bool labelPressed=false,arrowOpened=false,headerHovered=false;
    ImGuiID selectedTab=0,nextTab=0,firstTab=0,secondTab=0;
    bool nestedDropdown=false;
    auto dropdownFrame=[&](ImVec2 mouse,bool down,bool cover=false,bool modal=false,bool dismiss=false){
        io.MousePos=mouse;io.MouseDown[0]=down;io.MouseDown[1]=false;io.DeltaTime=1.f/60.f;
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(20,20));ImGui::SetNextWindowSize(ImVec2(760,300));
        ImGui::Begin("Grouped header interaction");
        if(dismiss){if(GImGui->OpenPopupStack.Size>0)ImGui::ClosePopupToLevel(0,true);dropdown={};}
        if(nestedDropdown){
            const bool outer=ImGui::BeginTabBar("outer tabs");assert(outer);
            const bool skin=ImGui::BeginTabItem("Skins");assert(skin);
        }
        if(ImGui::BeginTabBar(nestedDropdown?"skin tabs":"main tabs")){
            auto* bar=GImGui->CurrentTabBar;
            const char* first=nestedDropdown?"Shopping List":"Characters";
            const char* second=nestedDropdown?"Browser    ##ae_skin_browser_dropdown":"Library    ##dropdown";
            firstTab=ImGui::GetID(first);
            secondTab=ImGui::GetID(second);
            if(ImGui::BeginTabItem(first))ImGui::EndTabItem();
            const auto before=bar->SelectedTabId;
            const bool visible=ImGui::BeginTabItem(second);
            const auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();
            tabLabel=ImVec2(a.x+8,(a.y+b.y)*.5f);
            tabArrow=ImVec2(b.x-13,(a.y+b.y)*.5f);
            HandleTabDropdown(dropdown,bar,before,secondTab,a,b);
            labelPressed=dropdown.labelClicked;arrowOpened=dropdown.requestOpen;
            headerHovered=dropdown.headerHovered;
            selectedTab=bar->SelectedTabId;nextTab=bar->NextSelectedTabId;
            if(visible)ImGui::EndTabItem();
            ImGui::EndTabBar();
        }
        if(dropdown.requestOpen)ImGui::OpenPopup("test dropdown");
        ImGui::SetNextWindowPos(dropdown.anchor,ImGuiCond_Appearing);
        if(ImGui::BeginPopup("test dropdown")){
            ImGui::TextUnformatted("Collections");
            FinishTabDropdown(dropdown,false,TabDropdownMenuHovered());
            ImGui::EndPopup();
        }
        SyncTabDropdownOpen(dropdown,"test dropdown");
        if(nestedDropdown){ImGui::EndTabItem();ImGui::EndTabBar();}
        if(modal&&!ImGui::IsPopupOpen("test modal"))ImGui::OpenPopup("test modal");
        if(ImGui::BeginPopupModal("test modal",nullptr,ImGuiWindowFlags_AlwaysAutoResize)){
            ImGui::TextUnformatted("Confirmation");ImGui::EndPopup();
        }
        ImGui::End();
        if(cover){
            ImGui::SetNextWindowPos(ImVec2(20,20));ImGui::SetNextWindowSize(ImVec2(760,140));
            ImGui::SetNextWindowFocus();
            ImGui::Begin("Overlapping editor");ImGui::TextUnformatted("Editor");ImGui::End();
        }
        ImGui::Render();
    };
    dropdownFrame(outside,false);dropdownFrame(outside,false);
    dropdownFrame(tabArrow,false);assert(headerHovered);
    dropdownFrame(tabArrow,true);
    assert(arrowOpened&&!labelPressed&&selectedTab==firstTab&&nextTab==firstTab&&dropdown.popupOpen);
    dropdownFrame(outside,false,false,false,true);
    dropdownFrame(tabLabel,false);
    dropdownFrame(tabLabel,true);
    assert(labelPressed&&!arrowOpened&&nextTab==secondTab);
    dropdownFrame(outside,false);
    assert(selectedTab==secondTab);
    // Opening the dropdown on the already-selected tab is also valid.
    dropdownFrame(tabArrow,false);dropdownFrame(tabArrow,true);
    assert(arrowOpened&&!labelPressed&&dropdown.popupOpen);
    dropdownFrame(outside,false,false,false,true);
    dropdownFrame(outside,false,true);dropdownFrame(tabArrow,false,true);
    dropdownFrame(tabArrow,true,true);
    assert(!headerHovered&&!arrowOpened&&!labelPressed);
    dropdownFrame(outside,false,false,false,true);dropdownFrame(outside,false);
    dropdownFrame(outside,false,false,true);dropdownFrame(tabLabel,false,false,true);
    dropdownFrame(tabLabel,true,false,true);
    assert(!headerHovered&&!arrowOpened&&!labelPressed);
    dropdownFrame(outside,false,false,false,true);dropdownFrame(outside,false);
    // The Browser dropdown uses the same handler one tab-bar level deeper.
    // Its chevron must leave Shopping List selected, while its label navigates.
    nestedDropdown=true;
    dropdownFrame(outside,false,false,false,true);dropdownFrame(outside,false);
    dropdownFrame(tabArrow,false);dropdownFrame(tabArrow,true);
    assert(arrowOpened&&!labelPressed&&selectedTab==firstTab&&nextTab==firstTab&&dropdown.popupOpen);
    dropdownFrame(outside,false,false,false,true);
    dropdownFrame(tabLabel,false);dropdownFrame(tabLabel,true);
    assert(labelPressed&&!arrowOpened&&nextTab==secondTab);
    dropdownFrame(outside,false);assert(selectedTab==secondTab);
    nestedDropdown=false;
    dropdownFrame(outside,false,false,false,true);dropdownFrame(outside,false);
    // Shared frame harness for native scrolling: ordinary split browsing
    // panes and full-width content tabs use the same ImGui input path.
    auto nativeScrollFrame=[&](const char* title,ImVec2 pos,ImVec2 size,ImVec2 mouse,float wheel,auto render){
        io.MousePos=mouse;io.MouseDown[0]=io.MouseDown[1]=false;io.MouseWheel=wheel;
        io.DeltaTime=1.f/60.f;ImGui::NewFrame();
        ImGui::SetNextWindowPos(pos);ImGui::SetNextWindowSize(size);
        ImGui::Begin(title,nullptr,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
        if(!ImGui::GetCurrentContext()->OpenPopupStack.empty())ImGui::ClosePopupToLevel(0,true);
        render();
        ImGui::End();ImGui::Render();
    };
    // A list scrolls independently of its search/filter toolbar.
    ImVec2 toolbarBefore,toolbarAfter,listMouse;
    auto anchoredFrame=[&](bool reveal,ImVec2& toolbar,ImVec2 mouse,float wheel=0.f){
        float y=0.f;
        nativeScrollFrame("Anchored list test",ImVec2(20,20),ImVec2(320,240),mouse,wheel,[&]{
            BeginAnchoredListPane("pane");
            static std::string query;
            SearchField("search","Search...",query);
            toolbar=ImGui::GetItemRectMin();
            auto* pane=ImGui::GetCurrentWindow();
            assert(pane->Flags&ImGuiWindowFlags_NoScrollWithMouse);
            BeginAnchoredListResults();
            auto* results=ImGui::GetCurrentWindow();
            listMouse=results->InnerRect.GetCenter();
            if(reveal)ImGui::SetScrollY(120.f);
            for(int i=0;i<80;++i)ImGui::Text("Result %d",i);
            assert(results!=pane);
            y=ImGui::GetScrollY();
            ImGui::EndChild();ImGui::EndChild();
        });
        return y;
    };
    anchoredFrame(false,toolbarBefore,outside);anchoredFrame(false,toolbarBefore,outside);
    const auto listTarget=listMouse;
    anchoredFrame(false,toolbarAfter,listTarget);
    anchoredFrame(false,toolbarAfter,listTarget,-1.f);
    assert(anchoredFrame(false,toolbarAfter,listTarget)>0.f);
    anchoredFrame(true,toolbarAfter,outside);
    assert(anchoredFrame(false,toolbarAfter,outside)>0.f);
    assert(toolbarBefore.x==toolbarAfter.x&&toolbarBefore.y==toolbarAfter.y);
    // Shared search field: native input and clear action have a stable
    // combined width at narrow/wide sizes, including the owner's 22 px font.
    {
        for(float scale:{1.f,22.f/13.f,32.f/13.f}){
            for(float searchWidth:{100.f,310.f}){
                std::string query(180,'W');
                ImVec2 clearPoint{}, populatedSize{}, emptySize{};
                int changes=0;
                auto searchFrame=[&](ImVec2 mouse,bool down){
                    io.MousePos=mouse;io.MouseDown[0]=down;io.MouseDown[1]=false;
                    io.DeltaTime=1.f/60.f;ImGui::NewFrame();
                    ImGui::SetNextWindowPos(ImVec2(20,20));
                    ImGui::SetNextWindowSize(ImVec2(420,180));
                    ImGui::Begin("Embedded search test");
                    ImGui::SetWindowFontScale(scale);
                    const float height=ImGui::GetFrameHeight();
                    if(SearchField("query","Search...",query,searchWidth))++changes;
                    const auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();
                    const float reserved=std::min(height,searchWidth*.4f);
                    clearPoint=ImVec2(b.x-reserved*.5f,(a.y+b.y)*.5f);
                    if(query.empty())emptySize=ImGui::GetItemRectSize();
                    else populatedSize=ImGui::GetItemRectSize();
                    assert(std::abs((b.x-a.x)-searchWidth)<=2.f);
                    assert(std::abs((b.y-a.y)-height)<=2.f);
                    ImGui::SameLine();
                    FilterButton(2);
                    assert(std::abs(ImGui::GetItemRectSize().y-height)<=1.f);
                    assert(std::abs(ImGui::GetItemRectSize().x-FilterButtonWidth(2))<=1.f);
                    assert(FilterButtonWidth(0)==height);
                    assert(FilterButtonWidth(2)>height);
                    ImGui::SetWindowFontScale(1.f);
                    ImGui::End();ImGui::Render();
                };
                searchFrame(outside,false);searchFrame(outside,false);
                const auto target=clearPoint;
                searchFrame(target,false);searchFrame(target,true);searchFrame(target,false);
                assert(query.empty()&&changes==1);
                searchFrame(outside,false);
                assert(std::abs(populatedSize.x-emptySize.x)<=1.f&&std::abs(populatedSize.y-emptySize.y)<=1.f);
            }
        }
    }
    // Entity grouping deduplicates exact links, not equal display names.
    std::vector<AlterEgo::EntityMenu::Entity> entities;
    using AlterEgo::EntityMenu::AppendUnique;
    AppendUnique(entities,{"Rune","",""});
    assert(entities.empty());
    AppendUnique(entities,{"Rune","","link-a"});
    AppendUnique(entities,{"Rune","Equal","link-a"});
    AppendUnique(entities,{"Sigil","Equal","link-b"});
    AppendUnique(entities,{"Infusion","Stored only",""});
    AppendUnique(entities,{"Infusion","Stored only",""});
    assert(entities.size()==3&&entities[0].name=="Equal"&&entities[1].link=="link-b");
    assert(entities[0].Key()!=entities[1].Key());
    assert(entities[0].Key()==(AlterEgo::EntityMenu::Entity{"Rune","Renamed","link-a"}.Key()));
    assert(entities[2].link.empty()&&entities[2].Label()=="Stored only");
    assert((AlterEgo::EntityMenu::Entity{"Unknown","","link-c"}.Label()=="Unknown"));
    // Native menu IDs are independent of visible name and action label.
    ImGui::NewFrame();
    ImGui::SetNextWindowSize(ImVec2(400,300));
    ImGui::Begin("Menu section test");
    ImGui::OpenPopup("mixed");
    if(ImGui::BeginPopup("mixed")){
        const auto root=ImGui::GetID(MenuIconLabel("Copy Name").c_str());
        ImGuiID characterCopy=0,characterShare=0;
        {
            MenuSection section("character","Character - Duplicate");
            characterCopy=ImGui::GetID(MenuIconLabel("Copy Name").c_str());
            characterShare=ImGui::GetID(MenuIconLabel("Share").c_str());
            MenuAction("Copy Name",MenuIcon::Copy);
            if(BeginActionMenu("Share",MenuIcon::Share))ImGui::EndMenu();
        }
        assert(ImGui::GetID(MenuIconLabel("Copy Name").c_str())==root);
        {
            MenuSection section("loadout","Loadout - Duplicate",true);
            assert(ImGui::GetID(MenuIconLabel("Copy Name").c_str())!=characterCopy);
            assert(ImGui::GetID(MenuIconLabel("Share").c_str())!=characterShare);
            MenuAction("Copy Name",MenuIcon::Copy);
            if(BeginActionMenu("Share",MenuIcon::Share))ImGui::EndMenu();
        }
        {
            MenuSection section("character","Character - Renamed");
            assert(ImGui::GetID(MenuIconLabel("Copy Name").c_str())==characterCopy);
        }
        assert(ImGui::GetID(MenuIconLabel("Copy Name").c_str())==root);
        // Shared configuration scope is separate from entity actions and
        // stable under independently identified field positions.
        int configurationCallbacks=0;
        ImGuiID configCopy[2]{};
        for(int position=0;position<2;++position){
            ImGui::PushID(position);
            const auto parentCopy=ImGui::GetID(MenuIconLabel("Copy").c_str());
            RenderFieldConfigurationMenu(true,false,false,false,
                [&]{++configurationCallbacks;},[&]{++configurationCallbacks;},[&]{
                    configCopy[position]=ImGui::GetID(MenuIconLabel("Copy").c_str());
                    assert(configCopy[position]!=parentCopy);
                },[&]{++configurationCallbacks;});
            assert(ImGui::GetID(MenuIconLabel("Copy").c_str())==parentCopy);
            ImGui::PopID();
        }
        assert(configCopy[0]!=configCopy[1]&&configurationCallbacks==0);
        ImGui::PushID(0);const auto firstSigil=ImGui::GetID("##single_upgrade_edit");ImGui::PopID();
        ImGui::PushID(1);const auto secondSigil=ImGui::GetID("##single_upgrade_edit");ImGui::PopID();
        assert(firstSigil!=secondSigil);
        MenuSectionHeading(std::string(300,'W').c_str());
        assert(ImGui::GetItemRectSize().x<=ImGui::GetFontSize()*24.f+1.f);
        assert(MenuObjectHeading("Loadout","Mixed Case")=="Loadout - Mixed Case");
        ImGui::CloseCurrentPopup();ImGui::EndPopup();
    }else assert(false);
    ImGui::End();ImGui::Render();
    // Shared filter footer: both active and empty filters retain a Close
    // action. Native mouse release must dismiss only the popup, not reset.
    {
        ImVec2 closePoint{};
        int resets=0;
        auto footerFrame=[&](ImVec2 mouse,bool down,bool open,bool active){
            io.MousePos=mouse;io.MouseDown[0]=down;io.MouseDown[1]=false;
            io.DeltaTime=1.f/60.f;ImGui::NewFrame();
            ImGui::SetNextWindowPos(ImVec2(40,40));
            ImGui::SetNextWindowSize(ImVec2(400,300));
            ImGui::Begin("Filter footer test");
            if(open)ImGui::OpenPopup("filter footer");
            if(ImGui::BeginPopup("filter footer")){
                ImGui::Dummy(ImVec2(260,20));
                if(FilterPopupFooter(active))++resets;
                const auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();
                closePoint=ImVec2((a.x+b.x)*.5f,(a.y+b.y)*.5f);
                assert(b.x>a.x&&b.y>a.y);
                ImGui::EndPopup();
            }
            const bool stillOpen=ImGui::IsPopupOpen("filter footer");
            ImGui::End();ImGui::Render();return stillOpen;
        };
        for(bool active:{false,true}){
            footerFrame(outside,false,true,active);
            assert(footerFrame(outside,false,false,active));
            const auto click=closePoint;
            footerFrame(click,false,false,active);
            footerFrame(click,true,false,active);
            assert(!footerFrame(click,false,false,active));
            assert(resets==0);
        }
        io.MousePos=outside;io.MouseDown[0]=false;
    }
    // Optional preview shared by Characters, Skinventory and Fashion.
    // Hidden controls must leave the previous item and layout untouched.
    io.MousePos=outside;io.MouseDown[0]=io.MouseDown[1]=false;
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(40,40));
    ImGui::SetNextWindowSize(ImVec2(400,300));
    ImGui::Begin("Native preview test");
    Button("Copy");
    const auto beforePreview=ImGui::GetCursorScreenPos();
    const auto previousItem=ImGui::GetItemRectMin();
    assert(!NativePreviewButton(false));
    assert(ImGui::GetCursorScreenPos().x==beforePreview.x&&ImGui::GetCursorScreenPos().y==beforePreview.y);
    assert(ImGui::GetItemRectMin().x==previousItem.x&&ImGui::GetItemRectMin().y==previousItem.y);
    NativePreviewButton(true);
    assert(ImGui::GetItemRectMin().x>previousItem.x);
    assert(ImGui::GetItemRectSize().x>=CompactButtonWidth(NativePreviewLabel)-1.f);
    ImGui::OpenPopup("preview actions");
    if(ImGui::BeginPopup("preview actions")){
        MenuAction("Copy",MenuIcon::Copy);
        const auto beforeMenuPreview=ImGui::GetCursorScreenPos();
        for(bool separate:{false,true}){
            assert(!NativePreviewMenuAction(false,separate));
            assert(ImGui::GetCursorScreenPos().x==beforeMenuPreview.x&&ImGui::GetCursorScreenPos().y==beforeMenuPreview.y);
        }
        NativePreviewMenuAction(true,true);
        assert(ImGui::GetCursorScreenPos().y>beforeMenuPreview.y);
        ImGui::CloseCurrentPopup();ImGui::EndPopup();
    }else assert(false);
    ImGui::End();ImGui::Render();
    {
    // Footer reserve follows actual buttons and messages, not a fixed blank band.
    ImGui::NewFrame();
    ImGui::SetNextWindowSize(ImVec2(400,300));
    ImGui::Begin("Footer reserve test");
    const float footerReserve=ActionFooterReserve();
    assert(std::abs(footerReserve-ActionButtonHeight()-ImGui::GetStyle().ItemSpacing.y)<.01f);
    assert(ActionFooterReserve("Save","Cancel",true)>footerReserve);
    assert(ActionFooterReserve("Save","Cancel",false,"A validation error")>footerReserve);
    const float y=ImGui::GetCursorScreenPos().y;
    const float available=ImGui::GetContentRegionAvail().y;
    BeginChild("body",ImVec2(0,-footerReserve),false);ImGui::EndChild();
    SaveCancel("footer-reserve");
    assert(std::abs(ImGui::GetItemRectMax().y-(y+available))<=3.f+ImGui::GetStyle().ItemSpacing.y);
    ImGui::End();ImGui::Render();
    }
    // Inline component detail: keep identity and actions outside the scrolling payload.
    for(float width:{150.f,420.f}){
        ImGui::NewFrame();
        ImGui::SetNextWindowSize(ImVec2(500,340));
        ImGui::Begin("Inline detail test");
        BeginChild("detail",ImVec2(width,300),true);
        ImGui::TextUnformatted("Component | Editing");
        SaveCancel("inline-editor-header");
        const float actionsBottom=ImGui::GetItemRectMax().y;
        ImGui::Separator();
        const float y=ImGui::GetCursorScreenPos().y;
        const float available=ImGui::GetContentRegionAvail().y;
        assert(y>=actionsBottom);
        BeginChild("payload",ImVec2(0,0),false);
        for(int i=0;i<35;++i)ImGui::Text("Field %d",i);
        ImGui::EndChild();
        assert(std::abs(ImGui::GetItemRectMax().y-(y+available))<=3.f+ImGui::GetStyle().ItemSpacing.y);
        ImGui::EndChild();ImGui::End();ImGui::Render();
    }
    // Shared availability must reject mouse input, including pending footers.
    {
        ImVec2 hit{},saveHit{};
        int actions=0,saves=0;
        const auto frame=[&](ImVec2 mouse,bool down,bool available,bool pending){
            io.MousePos=mouse;io.MouseDown[0]=down;io.MouseDown[1]=false;
            ImGui::NewFrame();
            ImGui::SetNextWindowPos(ImVec2(40,40));ImGui::SetNextWindowSize(ImVec2(420,300));
            ImGui::Begin("C3 availability test");
            if(AvailableActionButton("Available action",ButtonRole::Standard,available,"Not available."))++actions;
            const auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();
            hit=ImVec2((a.x+b.x)*.5f,(a.y+b.y)*.5f);
            const auto origin=ImGui::GetCursorScreenPos();
            saveHit=ImVec2(origin.x+ActionButtonWidth("Save")*.5f,origin.y+ActionButtonHeight()*.5f);
            const auto result=ActionFooter("c3_pending",true,"Save","Cancel",ButtonRole::Standard,nullptr,pending);
            if(result!=EditAction::None)++saves;
            ImGui::End();ImGui::Render();
        };
        frame(outside,false,false,true);frame(outside,false,false,true);
        frame(hit,true,false,true);frame(hit,false,false,true);assert(actions==0);
        frame(saveHit,true,false,true);frame(saveHit,false,false,true);assert(saves==0);
        frame(hit,true,true,false);frame(hit,false,true,false);assert(actions==1);
        frame(saveHit,true,true,false);frame(saveHit,false,true,false);assert(saves==1);
        io.MousePos=outside;io.MouseDown[0]=false;
    }
    // A save that begins after a dirty-close confirmation has opened
    // cancels that confirmation without approving discard.
    {
        ImGui::NewFrame();
        BeginWindow("Pending discard test");
        bool kept=false;
        assert(!DiscardRequested("Leave?##pending_discard",true,true,false,"Discard?",&kept));
        assert(ImGui::IsPopupOpen("Leave?##pending_discard")&&!kept);
        ImGui::End();ImGui::Render();
        ImGui::NewFrame();
        BeginWindow("Pending discard test");
        assert(!DiscardRequested("Leave?##pending_discard",false,true,true,"Discard?",&kept));
        assert(kept&&!ImGui::IsPopupOpen("Leave?##pending_discard"));
        ImGui::End();ImGui::Render();
    }
    // Exercise the shared background policy in the native ImGui context.
    assert(ClampWindowTransparency(-1)==0&&ClampWindowTransparency(100)==80);
    assert(ClampWindowTransparency(25)==25);
    {
        ImVec2 resetPoint{};
        int saves=0;
        WindowTransparencyPercent=65;
        auto controlFrame=[&](ImVec2 mouse,bool down){
            io.MousePos=mouse;io.MouseDown[0]=down;io.MouseDown[1]=false;
            io.DeltaTime=1.f/60.f;ImGui::NewFrame();
            ImGui::SetNextWindowPos(ImVec2(20,20));ImGui::SetNextWindowSize(ImVec2(500,160));
            ImGui::Begin("Shared transparency control test");
            if(WindowTransparencyControl())++saves;
            const auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();
            resetPoint=ImVec2((a.x+b.x)*.5f,(a.y+b.y)*.5f);
            ImGui::End();ImGui::Render();
        };
        controlFrame(outside,false);controlFrame(outside,false);
        assert(saves==0&&WindowTransparencyPercent==65);
        const auto target=resetPoint;
        controlFrame(target,false);controlFrame(target,true);controlFrame(target,false);
        assert(saves==1&&WindowTransparencyPercent==0);
        controlFrame(outside,false);assert(saves==1);
    }
    assert(BackgroundAlpha(.96f,0)==.96f);
    assert(std::abs(BackgroundAlpha(.96f,80)-.192f)<.0001f);
    assert(std::abs(BackgroundAlpha(.80f,50)-.4f)<.0001f);
    assert(BackgroundAlpha(.96f,0,BackgroundRole::Protected)==.96f);
    assert(BackgroundAlpha(.96f,50,BackgroundRole::Protected)==ProtectedBackgroundMinimum);
    assert(BackgroundAlpha(.96f,80,BackgroundRole::Protected)==ProtectedBackgroundMinimum);
    assert(BackgroundAlpha(.65f,50,BackgroundRole::Protected)==.65f);
    for(int p:{0,20,80})assert(BackgroundAlpha(.65f,p,BackgroundRole::Editor)==.65f);
    NameActionDraft draft;
    draft.Start("Original",false,NameActionDraft::Mode::Custom);
    assert(!draft.Dirty());
    draft.Regenerate("Original");
    assert(draft.Dirty()&&draft.mode==NameActionDraft::Mode::Automatic);
    draft.ManualEdit();assert(!draft.Dirty());
    draft.Regenerate("Generated");assert(draft.Dirty()&&draft.name=="Generated");
    draft.Start("Original",true);assert(!draft.Dirty()&&draft.name=="Original - Copy"&&draft.open&&draft.pending);
    // A name form is a protected modeless window, not a popup or modal.
    draft.Regenerate("Generated");
    io.MousePos=outside;io.MouseDown[0]=io.MouseDown[1]=false;
    ImGui::NewFrame();
    RenderNameAction("Name editor test",draft,true,"Rename",[](const std::string&,bool){return false;});
    auto* nameWindow=ImGui::FindWindowByName("Name editor test");
    assert(nameWindow&&(nameWindow->Flags&ImGuiWindowFlags_NoCollapse));
    assert(!(nameWindow->Flags&(ImGuiWindowFlags_Modal|ImGuiWindowFlags_Popup)));
    assert(nameWindow->StateStorage.GetBool(EditorBackgroundKey()));
    assert(draft.open&&!draft.pending&&draft.Dirty());
    ImGui::Render();
    draft={};assert(!draft.open&&!draft.pending);
    assert(ProtectedOverlayAlpha(.96f,0)==0.f&&ProtectedOverlayAlpha(.96f,5)==0.f);
    for(int p:{0,5,20,50,80}){
        const float a=BackgroundAlpha(.96f,p),overlay=ProtectedOverlayAlpha(.96f,p);
        assert(std::abs(a+(1.f-a)*overlay-BackgroundAlpha(.96f,p,BackgroundRole::Protected))<.0001f);
    }
    const auto base=ImGui::GetStyleColorVec4(ImGuiCol_WindowBg);
    const auto child=ImGui::GetStyleColorVec4(ImGuiCol_ChildBg);
    WindowTransparencyPercent=50;
    ImGui::NewFrame();
    ImGui::SetNextWindowSize(ImVec2(400,300));
    BeginWindow("Background test");
    assert(!PreserveChildBackground(ImGui::GetCurrentWindowRead()));
    const auto cursor=ImGui::GetCursorScreenPos();
    const auto before=ImGui::GetWindowDrawList()->VtxBuffer.Size;
    DrawProtectedBackground(cursor,ImVec2(cursor.x+100,cursor.y+30));
    assert(ImGui::GetWindowDrawList()->VtxBuffer.Size>before);
    assert(ImGui::GetCursorScreenPos().x==cursor.x&&ImGui::GetCursorScreenPos().y==cursor.y);
    const ImVec4 dim(.2f,.2f,.2f,1.f);
    assert(ReadableMetadataColor(dim,0).x==dim.x);
    assert(ReadableMetadataColor(dim,50).x>dim.x);
    assert(ReadableMetadataColor(dim,50).w==dim.w);
    BeginChild("Panel",ImVec2(100,80),true);
    assert(!PreserveChildBackground(ImGui::GetCurrentWindowRead()));
    ImGui::EndChild();
    ImGui::OpenPopup("Modal");
    if(ImGui::BeginPopupModal("Modal")){
        assert(PreserveChildBackground(ImGui::GetCurrentWindowRead()));
        const auto p=ImGui::GetCursorScreenPos();
        const auto count=ImGui::GetWindowDrawList()->VtxBuffer.Size;
        DrawProtectedBackground(p,ImVec2(p.x+100,p.y+30));
        assert(ImGui::GetWindowDrawList()->VtxBuffer.Size==count);
        BeginChild("Modal panel",ImVec2(100,80),true);
        assert(PreserveChildBackground(ImGui::GetCurrentWindowRead()));
        ImGui::EndChild();
        ImGui::CloseCurrentPopup();ImGui::EndPopup();
    }
    const float footerY=ImGui::GetCursorScreenPos().y;
    const float expectedY=footerY+(ActionButtonHeight()-ImGui::GetTextLineHeight())*.5f;
    AlterEgo::RefreshUI::Row("test_footer",0,"test",AlterEgo::RefreshUI::State::Ready,"");
    assert(std::abs(ImGui::GetItemRectMin().y-expectedY)<=1.f);
    ImGui::End();
    ImGui::SetNextWindowSize(ImVec2(400,300));
    BeginWindow("Editor background test",nullptr,0,BackgroundRole::Editor);
    assert(PreserveChildBackground(ImGui::GetCurrentWindowRead()));
    BeginChild("Editor panel",ImVec2(100,80),true);
    assert(PreserveChildBackground(ImGui::GetCurrentWindowRead()));
    BeginChild("Nested panel",ImVec2(50,40),true);
    assert(PreserveChildBackground(ImGui::GetCurrentWindowRead()));
    ImGui::EndChild();ImGui::EndChild();ImGui::End();
    ImGui::Render();
    assert(ImGui::GetStyleColorVec4(ImGuiCol_WindowBg).w==base.w);
    assert(ImGui::GetStyleColorVec4(ImGuiCol_ChildBg).w==child.w);
    WindowTransparencyPercent=0;
    // Actual ImGui draw-list regression: rotation appends only decorative
    // vertices; the native window, cursor, content and style stay fixed.
    io.MousePos=outside;ImGui::NewFrame();
    ImGui::SetNextWindowSize(ImVec2(380,120));
    const auto borderColor=ImGui::GetStyleColorVec4(ImGuiCol_Border);
    bool attentionOpen=true;
    assert(BeginAttentionWindow("Attention frame test",&attentionOpen,0,BackgroundRole::Protected));
    auto* attentionDraw=ImGui::GetWindowDrawList();
    const auto attentionPos=ImGui::GetWindowPos(),attentionSize=ImGui::GetWindowSize();
    const auto attentionCursor=ImGui::GetCursorScreenPos();
    const auto prefix=attentionDraw->VtxBuffer.Size;
    std::vector<ImDrawVert> original;
    for(int i=0;i<prefix;++i)original.push_back(attentionDraw->VtxBuffer[i]);
    const auto clipBefore=attentionDraw->GetClipRectMin();
    DrawWindowAttentionFrame(.08726646f);
    assert(attentionDraw->VtxBuffer.Size>prefix);
    for(int i=0;i<prefix;++i){
        const auto& v=attentionDraw->VtxBuffer[i];
        assert(v.pos.x==original[i].pos.x&&v.pos.y==original[i].pos.y&&v.col==original[i].col);
    }
    const auto clipAfter=attentionDraw->GetClipRectMin();
    assert(clipBefore.x==clipAfter.x&&clipBefore.y==clipAfter.y);
    assert(ImGui::GetWindowPos().x==attentionPos.x&&ImGui::GetWindowPos().y==attentionPos.y);
    assert(ImGui::GetWindowSize().x==attentionSize.x&&ImGui::GetWindowSize().y==attentionSize.y);
    assert(ImGui::GetCursorScreenPos().x==attentionCursor.x&&ImGui::GetCursorScreenPos().y==attentionCursor.y);
    assert(ImGui::GetStyleColorVec4(ImGuiCol_Border).w==borderColor.w);
    const int urgentFrameStart=attentionDraw->VtxBuffer.Size;
    DrawWindowAttentionFrame(0.f,DestructiveText,true);
    assert(attentionDraw->VtxBuffer.Size>urgentFrameStart);
    const auto red=ImGui::GetColorU32(DestructiveText);
    bool foundUrgentColor=false;
    for(int i=urgentFrameStart;i<attentionDraw->VtxBuffer.Size;++i)
        foundUrgentColor|=attentionDraw->VtxBuffer[i].col==red;
    assert(foundUrgentColor);
    ImGui::Button("Stationary action");
    ImGui::End();ImGui::Render();
    // Exercise the reminder popup's actual link-action renderer and native
    // click admission, including the absence of actions for unlinked events.
    {
        namespace ReminderUI=AlterEgo::VaultReminderUI;
        const std::string location="[&BEcAAAA=]";
        ImVec2 copyHit{},whisperHit{};
        std::vector<std::string> reminderCopies,reminderWhispers;
        auto frame=[&](ImVec2 mouse,bool down,bool linked=true){
            io.MousePos=mouse;io.MouseDown[0]=down;io.MouseDown[1]=false;
            ImGui::NewFrame();
            ImGui::SetNextWindowPos(ImVec2(40,40));ImGui::SetNextWindowSize(ImVec2(450,200));
            ImGui::Begin("Reminder link action test");
            const auto cursor=ImGui::GetCursorScreenPos();
            const float h=ImGui::GetFrameHeight();
            copyHit=ImVec2(cursor.x+h*.5f,cursor.y+h*.5f);
            const bool hasActions=ReminderUI::LocationActions(linked?location:std::string{},
                [&](const std::string& value){reminderCopies.push_back(value);},
                [&](const std::string& value){reminderWhispers.push_back(value);});
            assert(hasActions==linked);
            if(linked){
                const auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();
                whisperHit=ImVec2((a.x+b.x)*.5f,(a.y+b.y)*.5f);
                assert(std::abs(ImGui::GetItemRectMin().y-cursor.y)<1.f);
            }else assert(ImGui::GetCursorScreenPos().y==cursor.y);
            ImGui::End();ImGui::Render();
        };
        frame(outside,false);frame(outside,false);
        const auto copyPoint=copyHit,whisperPoint=whisperHit;
        frame(copyPoint,false);frame(copyPoint,true);frame(copyPoint,false);
        assert(reminderCopies.size()==1&&reminderCopies.front()==location&&reminderWhispers.empty());
        frame(whisperPoint,false);frame(whisperPoint,true);frame(whisperPoint,false);
        assert(reminderCopies.size()==1&&reminderWhispers.size()==1&&reminderWhispers.front()==location);
        frame(outside,false,false);
    }
    // Exercise both real shared footer overloads. Ordinary drawing does
    // not build diagnostics. Hover either indicator to obtain the compact
    // summary, with current page-specific exceptions on the activity side only.
    namespace RU=AlterEgo::RefreshUI;
    namespace RS=AlterEgo::RefreshStatus;
    // Measure real font metrics rather than prescribing cosmetic pixel widths.
    // Ordinary short rows must shrink; larger values grow; long reasons and
    // narrow displays stay within the existing screen-aware wrap ceiling.
    for(float displayWidth:{800.f,220.f}){
        io.DisplaySize=ImVec2(displayWidth,600.f);
        for(float fontScale:{1.f,1.5f}){
            ImGui::NewFrame();
            ImGui::Begin("Refresh summary width test",nullptr,ImGuiWindowFlags_NoSavedSettings);
            ImGui::SetWindowFontScale(fontScale);
            const RS::DisplayRows shortRows{{"Daily Fractals","just now"},{"Daily Raid Bounties","just now"},{"Weekly Raids","just now"},{"Weekly Strikes","just now"}};
            const float cap=TooltipWrapWidth(340.f);
            const float natural=std::max(ImGui::CalcTextSize("Data freshness").x,
                ImGui::CalcTextSize("Daily Raid Bounties").x+RU::SummaryColumnGap()+ImGui::CalcTextSize("just now").x);
            const float compact=RU::SummaryContentWidth("Data freshness",shortRows,shortRows.size());
            assert(std::abs(compact-std::min(natural,cap))<.01f);
            if(natural<cap)assert(compact<cap);
            auto longer=shortRows;longer[0].value="10m ago (due)";
            const float grown=RU::SummaryContentWidth("Data freshness",longer,longer.size());
            assert(grown>=compact&&grown<=cap);
            auto error=shortRows;error.push_back({"Reason",std::string(120,'W'),RS::Tone::Warning});
            assert(std::abs(RU::SummaryContentWidth("Data freshness",error,error.size())-cap)<.01f);
            assert(std::abs(RU::SummaryContentWidth("Ready",{},0)-ImGui::CalcTextSize("Ready").x)<.01f);
            assert(RU::SummaryContentWidth("Data freshness",shortRows,1)>=
                std::min(cap,ImGui::CalcTextSize("Additional summary rows omitted.").x));
            ImGui::SetWindowFontScale(1.f);
            ImGui::End();ImGui::Render();
        }
    }
    io.DisplaySize=ImVec2(800,600);
    int diagnosticBuilds=0,diagnosticValue=0,lastDiagnosticValue=0;
    int freshnessBuilds=0,activityBuilds=0,lastFreshnessValue=0,lastActivityValue=0;
    ImVec2 timestampPoint,activityPoint;
    bool diagnosticsOpen=false;
    const auto diagnosticFrame=[&](ImVec2 mouse,bool multi,bool right=false){
        io.MousePos=mouse;io.MouseDown[0]=false;io.MouseDown[1]=right;io.MouseWheel=0;
        io.DeltaTime=1.f/60.f;ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(40,40));ImGui::SetNextWindowSize(ImVec2(420,150));
        ImGui::Begin("Deferred refresh diagnostics test",nullptr,ImGuiWindowFlags_NoSavedSettings);
        const auto start=ImGui::GetCursorScreenPos();
        const auto buttonWidth=ImGui::CalcTextSize("Refresh").x+2.f*ImGui::GetStyle().FramePadding.x;
        activityPoint=ImVec2(start.x+buttonWidth+9.f+ImGui::CalcTextSize("Ready").x*.5f,
                             start.y+ActionButtonHeight()*.5f);
        const auto build=[&]{
            ++diagnosticBuilds;lastDiagnosticValue=diagnosticValue;
            return std::string("Page-specific diagnostic ")+std::to_string(diagnosticValue);
        };
        const auto freshness=[&]{
            ++freshnessBuilds;lastFreshnessValue=diagnosticValue;
            return RS::DisplayRows{{"Freshness",std::to_string(diagnosticValue)}};
        };
        const auto activity=[&]{
            ++activityBuilds;lastActivityValue=diagnosticValue;
            return RS::DisplayRows{{"Activity",std::to_string(diagnosticValue)}};
        };
        RS::Scope scope;scope.success=100;scope.fresh=true;scope.automatic=true;
        RS::Aggregate aggregate;aggregate.Add(scope,110);
        const bool refreshClicked=multi?RU::Row("deferred",aggregate,"test",RU::State::Ready,{},false,nullptr,nullptr,true,110,
            nullptr,nullptr,nullptr,false,nullptr,RU::LazyDetail::From(build),
            RU::LazyRows::From(freshness),RU::LazyRows::From(activity)):
            RU::Row("deferred",std::time_t(100),"test",RU::State::Ready,{},false,nullptr,nullptr,true,110,
            nullptr,nullptr,nullptr,false,nullptr,nullptr,RU::LazyDetail::From(build),
            RU::LazyRows::From(freshness),nullptr,RU::LazyRows::From(activity));
        assert(!refreshClicked); // inspection and informational context never admit refresh
        const auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();
        timestampPoint=ImVec2((a.x+b.x)*.5f,(a.y+b.y)*.5f);
        ImGui::PushID("deferred");
        diagnosticsOpen=ImGui::IsPopupOpen("##refresh_diagnostics");
        ImGui::PopID();
        ImGui::End();ImGui::Render();
    };
    for(bool multi:{true,false}){
        const int before=diagnosticBuilds,initialFreshness=freshnessBuilds,initialActivity=activityBuilds;
        for(int frame=0;frame<120;++frame)diagnosticFrame(outside,multi);
        assert(diagnosticBuilds==before&&freshnessBuilds==initialFreshness&&activityBuilds==initialActivity);
        const auto point=timestampPoint,activityTarget=activityPoint;
        diagnosticValue=1;diagnosticFrame(point,multi);
        assert(diagnosticBuilds==before&&freshnessBuilds==initialFreshness+1&&lastFreshnessValue==1&&activityBuilds==initialActivity);
        diagnosticValue=2;diagnosticFrame(point,multi);
        assert(diagnosticBuilds==before&&freshnessBuilds==initialFreshness+2&&lastFreshnessValue==2&&activityBuilds==initialActivity);
        diagnosticValue=3;diagnosticFrame(activityTarget,multi);
        assert(diagnosticBuilds==before+1&&lastDiagnosticValue==3&&activityBuilds==initialActivity+1&&lastActivityValue==3&&freshnessBuilds==initialFreshness+2);
        diagnosticFrame(outside,multi);
        assert(diagnosticBuilds==before+1);
        // Informational text must not open a diagnostic popup.
        for(const auto target:{point,activityTarget}){
            const int prior=diagnosticBuilds;
            const bool left=target.x==activityTarget.x&&target.y==activityTarget.y;
            diagnosticFrame(target,multi);
            assert(diagnosticBuilds==prior+(left?1:0)&&!diagnosticsOpen);
            diagnosticValue=4;diagnosticFrame(target,multi,true);
            assert(!diagnosticsOpen&&diagnosticBuilds==prior+(left?2:0));
            if(left)assert(lastDiagnosticValue==4);
            diagnosticFrame(outside,multi);
            assert(!diagnosticsOpen&&diagnosticBuilds==prior+(left?2:0));
        }
    }
    // Native disclosure target and independent heading context, stable
    // across expansion and font changes.
    bool sectionOpen=true;int toggles=0,contextOpens=0;
    ImVec2 disclosure,headingPoint;ImGuiID toggleId=0;
    auto disclosureFrame=[&](ImVec2 mouse,bool left,bool right,bool dismiss=false,float fontScale=1.f){
        io.MousePos=mouse;io.MouseDown[0]=left;io.MouseDown[1]=right;
        io.DeltaTime=1.f/60.f;ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(40,40));ImGui::SetNextWindowSize(ImVec2(400,300));
        ImGui::Begin("Disclosure geometry test");
        if(dismiss)ImGui::ClosePopupToLevel(0,true);
        ImGui::SetWindowFontScale(fontScale);
        ImGui::PushID("daily");
        const auto start=ImGui::GetCursorScreenPos();
        const auto rowHeight=AlterEgo::CompletionTheme::SectionHeadingRowHeight();
        const bool clicked=AlterEgo::CompletionTheme::CenteredSectionToggle(sectionOpen,"Daily Fractals");
        const auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();
        disclosure=ImVec2((a.x+b.x)*.5f,(a.y+b.y)*.5f);
        assert(std::abs(disclosure.y-(start.y+rowHeight*.5f))<=1.f);
        const auto id=ImGui::GetCurrentWindow()->DC.LastItemId;
        if(!toggleId)toggleId=id;else assert(toggleId==id);
        if(clicked){sectionOpen=!sectionOpen;++toggles;}
        AlterEgo::CompletionTheme::SectionHeading("Daily Fractals","reset","3 / 15");
        const auto header=AlterEgo::CompletionTheme::BeginHeadingTarget("##heading");
        headingPoint=ImVec2(header.min.x+10,(header.min.y+header.max.y)*.5f);
        assert(header.min.x>=b.x);
        if(ImGui::IsItemClicked(ImGuiMouseButton_Left)){sectionOpen=!sectionOpen;++toggles;}
        if(ImGui::BeginPopupContextItem("##layout")){++contextOpens;ImGui::TextUnformatted("Layout");ImGui::EndPopup();}
        AlterEgo::CompletionTheme::EndHeadingTarget(header);
        ImGui::PopID();ImGui::End();ImGui::Render();
    };
    disclosureFrame(outside,false,false);disclosureFrame(outside,false,false);
    const auto arrow=disclosure;
    disclosureFrame(arrow,true,false);disclosureFrame(arrow,false,false);
    assert(!sectionOpen&&toggles==1);
    const auto headerClick=headingPoint;
    disclosureFrame(headerClick,true,false);disclosureFrame(headerClick,false,false);
    assert(sectionOpen&&toggles==2);
    disclosureFrame(headerClick,false,true);disclosureFrame(headerClick,false,false);disclosureFrame(headerClick,false,false);
    assert(contextOpens>0&&sectionOpen&&toggles==2);
    disclosureFrame(outside,false,false,true,1.4f);
    disclosureFrame(outside,false,false,false,1.4f);
    // Completion tabs use the same single native content child and reserved
    // footer as other top-level pages. Exercise actual styled forecast groups
    // with native wheel input (no host shim), including after a collapse.
    ImVec2 wheelPoint;float scroll=0,maxScroll=0,groupHeight=0,headerY=0,completionFooterY=0,step=0;
    auto wheelFrame=[&](ImVec2 mouse,float wheel,bool expanded){
        nativeScrollFrame("Completion scroll test",ImVec2(40,40),ImVec2(420,300),mouse,wheel,[&]{
        headerY=ImGui::GetCursorScreenPos().y;
        ImGui::TextUnformatted("GW2 Today");ImGui::Separator();
        // The same visible label and hidden namespaces are used by production.
        namespace IDs=AlterEgo::CompletionUIIds;
        assert(ImGui::GetID(IDs::ClearsTab)!=ImGui::GetID("Wizard's Vault    ##ae_vault_dropdown"));
        assert(ImGui::GetID(IDs::ClearsResults)!=ImGui::GetID("##VaultContentScroll"));
        assert(ImGui::GetID(IDs::ClearsResults)!=ImGui::GetID("##ClearsContentScroll"));
        AlterEgo::UI::BeginChild(IDs::ClearsResults,ImVec2(0,-AlterEgo::RefreshUI::RowHeight()),false);
        step=std::floor(std::min(5.f*ImGui::GetFontSize(),ImGui::GetCurrentWindow()->InnerRect.GetHeight()*.67f));
        const auto p=ImGui::GetCursorScreenPos();
        wheelPoint=ImVec2(p.x+40,p.y+60+ImGui::GetScrollY());
        const auto* owner=ImGui::GetCurrentWindowRead();
        // Repeated child item names must remain independent across sections.
        ImGuiID sectionIds[4]{};
        const char* scopes[]={IDs::DailyFractals,IDs::DailyBounties,IDs::WeeklyStrikes,IDs::WeeklyRaids};
        for(int i=0;i<4;++i){
            ImGui::PushID(scopes[i]);
            sectionIds[i]=ImGui::GetID("##section_heading_target");
            for(int j=0;j<i;++j)assert(sectionIds[i]!=sectionIds[j]);
            ImGui::PopID();
        }
        ImGui::PushID(IDs::DailyFractals);
        AlterEgo::CompletionTheme::RenderContentGroup([&](float pad){
            ImGui::TextUnformatted("Next Reset");
            if(expanded){
                namespace SL=AlterEgo::SectionLayout;
                const float width=ImGui::GetContentRegionAvail().x-pad;
                std::vector<SL::Card> cards;
                for(int i=0;i<35;++i)cards.push_back({static_cast<size_t>(i),width*.45f,false,true});
                const auto packed=SL::Pack(cards,width,3.f,2);
                std::vector<float> heights(packed.rows,24.f);
                for(int i=1;i<packed.rows;i+=2)heights[i]=32.f;
                const auto origin=ImGui::GetCursorScreenPos();
                AlterEgo::CompletionTheme::RenderPackedRows(packed,heights,3.f,0.f,
                    [&](const SL::Placement& cell,size_t,float rowHeight){
                        ImGui::PushID(static_cast<int>(cell.index));
                        ImGui::InvisibleButton("##chip",ImVec2(cell.width,rowHeight-4.f));
                        ImGui::PopID();
                    });
                float measured=0.f;for(float height:heights)measured+=height+3.f;
                assert(std::abs(ImGui::GetCursorScreenPos().y-origin.y-measured)<=2.f);
            }
        },{10.f,3.f,AlterEgo::CompletionTheme::kForecastGroup});
        ImGui::PopID();
        assert(ImGui::GetCurrentWindowRead()==owner);
        groupHeight=ImGui::GetItemRectSize().y;
        scroll=ImGui::GetScrollY();maxScroll=ImGui::GetScrollMaxY();
        ImGui::EndChild();
        completionFooterY=ImGui::GetCursorScreenPos().y;
        AlterEgo::RefreshUI::Row("completion_footer",0,"test",AlterEgo::RefreshUI::State::Ready,"");
        });
    };
    wheelFrame(outside,0,true);wheelFrame(outside,0,true);
    const float expandedHeight=groupHeight,dayY=headerY,refreshY=completionFooterY;
    assert(maxScroll>0);
    const auto mouse=wheelPoint;
    wheelFrame(mouse,0,true);wheelFrame(mouse,-2,true);wheelFrame(mouse,0,true);
    assert(std::abs(scroll-2.f*step)<=1.f&&headerY==dayY&&completionFooterY==refreshY);
    const float nativePos=scroll;
    wheelFrame(mouse,1,true);wheelFrame(mouse,0,true);
    assert(std::abs(scroll-nativePos+step)<=1.f);
    wheelFrame(outside,0,true);const float outsidePos=scroll;
    wheelFrame(outside,-1,true);wheelFrame(outside,0,true);
    assert(scroll==outsidePos);
    wheelFrame(mouse,0,false);wheelFrame(outside,0,false);wheelFrame(outside,0,false);
    assert(groupHeight<expandedHeight&&maxScroll==0);
    wheelFrame(outside,0,true);wheelFrame(outside,0,true);
    wheelFrame(mouse,0,true);wheelFrame(mouse,-1,true);wheelFrame(mouse,0,true);
    assert(scroll>0&&headerY==dayY&&completionFooterY==refreshY);
    // The canonical native ellipsis draws inside the supplied label bounds
    // without creating a second item or moving the cursor.
    io.MousePos=outside;io.MouseWheel=0;ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(40,40));ImGui::SetNextWindowSize(ImVec2(420,300));
    ImGui::Begin("Compact objective geometry test");
    const auto textStart=ImGui::GetCursorScreenPos();
    auto* dl=ImGui::GetWindowDrawList();
    const auto cursorBefore=ImGui::GetCursorScreenPos();
    const float textHeight=ImGui::GetTextLineHeight();
    assert(!DrawEllipsizedText(dl,textStart,ImVec2(textStart.x+220,textStart.y+textHeight),IM_COL32_WHITE,"Short"));
    assert(DrawEllipsizedText(dl,ImVec2(textStart.x,textStart.y+20),ImVec2(textStart.x+100,textStart.y+20+textHeight),IM_COL32_WHITE,"Complete a Meta-Event or Events in Horn of Maguuma or Events in Shiverpeak Mountains"));
    assert(DrawEllipsizedText(dl,textStart,textStart,IM_COL32_WHITE,"No width"));
    // A trailing count takes priority over the label without registering
    // another item or shifting the native row. Test short and long labels.
    const std::string boundedLabel="Component name";
    const float nameWidth=ImGui::CalcTextSize(boundedLabel.c_str()).x;
    const float countWidth=ImGui::CalcTextSize("[123]").x;
    const ImVec2 boundedEnd(textStart.x+nameWidth+1.f,textStart.y+textHeight);
    assert(!DrawBoundedRowLabel(dl,textStart,boundedEnd,IM_COL32_WHITE,boundedLabel));
    assert(DrawBoundedRowLabel(dl,textStart,boundedEnd,IM_COL32_WHITE,boundedLabel,"[123]"));
    assert(!DrawBoundedRowLabel(dl,textStart,
        ImVec2(boundedEnd.x+countWidth+ImGui::GetStyle().ItemInnerSpacing.x,boundedEnd.y),
        IM_COL32_WHITE,boundedLabel,"[123]"));
    assert(DrawBoundedRowLabel(dl,textStart,textStart,IM_COL32_WHITE,boundedLabel,"[123]"));
    // Achievement tree rows use the same trailing geometry with their own
    // metadata color. Known and unknown counts reserve space identically.
    const ImU32 achievementCountColor=IM_COL32(140,132,110,220);
    const float achievementCountWidth=ImGui::CalcTextSize("874/1876").x;
    assert(DrawBoundedRowLabel(dl,textStart,boundedEnd,IM_COL32_WHITE,boundedLabel,
        "874/1876",achievementCountColor));
    assert(!DrawBoundedRowLabel(dl,textStart,
        ImVec2(boundedEnd.x+achievementCountWidth+ImGui::GetStyle().ItemInnerSpacing.x,boundedEnd.y),
        IM_COL32_WHITE,boundedLabel,"874/1876",achievementCountColor));
    assert(DrawBoundedRowLabel(dl,textStart,boundedEnd,IM_COL32_WHITE,boundedLabel,
        "?/1876",achievementCountColor));
    assert(ImGui::GetCursorScreenPos().x==cursorBefore.x&&ImGui::GetCursorScreenPos().y==cursorBefore.y);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,ImVec2(6,4));
    const auto rowStart=ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##one",ImVec2(160,26));
    const float nextRow=ImGui::GetCursorScreenPos().y;
    assert(nextRow-rowStart.y==30.f);
    ImGui::InvisibleButton("##two",ImVec2(160,26));
    ImGui::PopStyleVar();
    ImGui::End();ImGui::Render();
    // Use the production assistance renderer and identity scope in a shared
    // window, including identical source IDs across different periods.
    namespace V=AlterEgo::VaultAssistUI;
    namespace A=AlterEgo::VaultAssist;
    namespace CT=AlterEgo::CompletionTheme;
    assert(V::CountdownColor(1801)==CT::kBountyFuture);
    assert(V::CountdownColor(1800)==CT::kBountyToday);
    assert(V::CountdownColor(421)==CT::kBountyToday);
    assert(V::CountdownColor(420)==ImGui::GetColorU32(DestructiveText));
    assert(V::CountdownColor(0)==ImGui::GetColorU32(DestructiveText));
    assert(V::CountdownColor(-1)==ImGui::GetColorU32(ImGuiCol_TextDisabled));
    ImGuiID vaultIds[3][6]{};
    ImVec2 vaultHint[3],vaultCopy[3],vaultMore[3],vaultObjective[3],vaultTimer[3],vaultBell[3],vaultShare[3];
    bool vaultOpen[3]{};
    std::vector<std::string> copied,whispered;
    ImVec2 vaultContextCopy{},vaultContextWhisper{};
    namespace VR=AlterEgo::VaultReminderUI;
    bool scheduleVault=false, guidanceOnly=false;
    std::vector<std::string> directWhispered;
    const int64_t testUtc=VR::Utc();
    const int scheduleMinute=static_cast<int>((testUtc/60+20)%1440);
    const auto bindingFor=[&](int period){return AlterEgo::EventReminder::ObjectiveBinding{
        "Vault fixture",4294967295u,static_cast<uint32_t>(period),testUtc+86400};};
    auto vaultFrame=[&](ImVec2 mouse,bool left,bool reverse=false,bool dismiss=false,bool right=false){
        io.MousePos=mouse;io.MouseDown[0]=left;io.MouseDown[1]=right;io.MouseWheel=0;
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(40,40));ImGui::SetNextWindowSize(ImVec2(450,350));
        ImGui::Begin("Vault assistance test");
        if(dismiss&&!GImGui->OpenPopupStack.empty())ImGui::ClosePopupToLevel(0,true);
        for(int row=0;row<3;++row){
            const int period=reverse?2-row:row;
            V::ObjectiveScope scope(period,4294967295u);
            const char* labels[]={"##vobj","##assist_hint","##assist_copy","##assist_whisper","##assist_more",V::PopupId};
            for(int k=0;k<6;++k){
                auto id=ImGui::GetID(labels[k]);
                if(vaultIds[period][k])assert(vaultIds[period][k]==id);
                vaultIds[period][k]=id;
            }
            A::Options options={{"Destination "+std::to_string(period),"Map","link"+std::to_string(period),"Note"},
                {"Alternative","Other map",period==0?"":"alternative"+std::to_string(period),"Alternative note"}};
            if(guidanceOnly)options={{"Weekly Rift Hunting","","","Use the current achievement."}};
            const int64_t utc=scheduleVault?testUtc:0;
            if(scheduleVault)for(auto& d:options){d.starts={scheduleMinute};d.scheduleVerified=testUtc-60;}
            A::Sort(options,utc);
            const auto copy=[&](const std::string& link){copied.push_back(link);};
            const auto whisper=[&](const std::string& link){
                // Mirror the injected production menu action; preserve the
                // real Copy target before the additional menu item is drawn.
                vaultContextCopy=ImGui::GetCurrentWindow()->DC.LastItemRect.GetCenter();
                if(MenuAction("Whisper Self",MenuIcon::Share))whispered.push_back(link);
                vaultContextWhisper=ImGui::GetCurrentWindow()->DC.LastItemRect.GetCenter();
            };
            ImGui::InvisibleButton("##vobj",ImVec2(280.f,ImGui::GetTextLineHeight()));
            vaultObjective[period]=ImGui::GetCurrentWindow()->DC.LastItemRect.GetCenter();
            const auto binding=bindingFor(period);
            V::LocationContext("objective",options.front(),utc,copy,whisper,&binding);
            const auto p=ImGui::GetCursorScreenPos();
            const float w=280.f,action=V::ActionWidth(),y=p.y+ImGui::GetTextLineHeight()*.5f;
            vaultHint[period]=ImVec2(p.x+30,y);
            vaultCopy[period]=ImVec2(p.x+w-action*2.5f,y);
            vaultShare[period]=ImVec2(p.x+w-action*1.5f,y);
            vaultMore[period]=ImVec2(p.x+w-action*.5f,y);
            const float timerEnd=p.x+w-action*3;
            vaultTimer[period]=ImVec2(timerEnd-ImGui::GetFontSize()*2.f,y);
            vaultBell[period]=ImVec2(timerEnd-ImGui::GetFontSize()*.5f,y);
            V::Render(options,w,utc,copy,whisper,[&](const std::string& link){directWhispered.push_back(link);},&binding);
            vaultOpen[period]=ImGui::IsPopupOpen(V::PopupId);
        }
        ImGui::End();ImGui::Render();
    };
    vaultFrame(outside,false,false,true);vaultFrame(outside,false);
    for(int i=0;i<3;++i)for(int j=0;j<i;++j)for(int k=0;k<6;++k)assert(vaultIds[i][k]!=vaultIds[j][k]);
    auto targetVault=vaultHint[1];
    vaultFrame(targetVault,false);vaultFrame(targetVault,true);vaultFrame(targetVault,false);
    assert(vaultOpen[1]&&!vaultOpen[0]&&!vaultOpen[2]&&copied.empty());
    vaultFrame(outside,false,true);
    assert(vaultOpen[1]&&!vaultOpen[0]&&!vaultOpen[2]);
    vaultFrame(outside,false,false,true);vaultFrame(outside,false);
    targetVault=vaultCopy[1];
    vaultFrame(targetVault,false);vaultFrame(targetVault,true);vaultFrame(targetVault,false);
    assert(copied.size()==1&&copied[0]=="link1");
    assert(!vaultOpen[0]&&!vaultOpen[1]&&!vaultOpen[2]);
    targetVault=vaultMore[2];
    vaultFrame(targetVault,false);vaultFrame(targetVault,true);vaultFrame(targetVault,false);
    assert(vaultOpen[2]&&!vaultOpen[0]&&!vaultOpen[1]&&copied.size()==1);
    vaultFrame(outside,false,false,true);vaultFrame(outside,false);
    // Exercise actual context popup admission and click its real menu item,
    // not just an injected callback. Opening and dismissing never copies.
    auto popupClickTarget=[&](int depth){
        assert(GImGui->OpenPopupStack.Size==depth);
        auto* window=GImGui->OpenPopupStack.back().Window;
        assert(window&&window->Active);
        return window->DC.LastItemRect.GetCenter();
    };
    auto rightClick=[&](ImVec2 hit){
        vaultFrame(hit,false);vaultFrame(hit,false,false,false,true);
        vaultFrame(hit,false);vaultFrame(hit,false);
    };
    auto leftClick=[&](ImVec2 hit){
        vaultFrame(hit,false);vaultFrame(hit,true);vaultFrame(hit,false);
    };
    leftClick(vaultShare[1]);
    assert(directWhispered.size()==1&&directWhispered.back()=="link1"&&!vaultOpen[1]&&copied.size()==1);
    guidanceOnly=true;
    vaultFrame(outside,false);
    leftClick(vaultHint[1]);leftClick(vaultMore[1]);
    assert(!vaultOpen[1]&&copied.size()==1&&directWhispered.size()==1);
    guidanceOnly=false;
    vaultFrame(outside,false);
    copied.clear();
    rightClick(vaultObjective[0]);
    assert(copied.empty()&&!vaultOpen[0]);
    leftClick(vaultContextCopy);
    assert(copied.size()==1&&copied.back()=="link0"&&whispered.empty());
    vaultFrame(outside,false,false,true);vaultFrame(outside,false);
    rightClick(vaultHint[1]);
    assert(copied.size()==1&&!vaultOpen[1]);
    leftClick(vaultContextCopy);
    assert(copied.size()==2&&copied.back()=="link1"&&whispered.empty());
    vaultFrame(outside,false,false,true);vaultFrame(outside,false);
    leftClick(vaultMore[2]);vaultFrame(outside,false);vaultFrame(outside,false);
    assert(vaultOpen[2]);
    // Last item of the suggestions popup is the alternative destination group,
    // including its note. Its nested menu must copy that exact alternative.
    rightClick(popupClickTarget(1));
    assert(vaultOpen[2]&&copied.size()==2);
    leftClick(vaultContextCopy);
    assert(copied.size()==3&&copied.back()=="alternative2"&&whispered.empty());
    vaultFrame(outside,false,false,true);vaultFrame(outside,false);
    leftClick(vaultMore[0]);vaultFrame(outside,false);vaultFrame(outside,false);
    assert(vaultOpen[0]);
    rightClick(popupClickTarget(1));
    assert(GImGui->OpenPopupStack.Size==1&&vaultOpen[0]&&copied.size()==3);
    vaultFrame(outside,false,false,true);
    // Whisper is separate from Copy and must retain the exact destination
    // on all three menu surfaces, including nested suggested locations.
    vaultFrame(outside,false);
    rightClick(vaultObjective[0]);
    assert(whispered.empty());
    leftClick(vaultContextWhisper);
    assert(whispered.size()==1&&whispered.back()=="link0"&&copied.size()==3);
    vaultFrame(outside,false,false,true);vaultFrame(outside,false);
    rightClick(vaultHint[1]);leftClick(vaultContextWhisper);
    assert(whispered.size()==2&&whispered.back()=="link1"&&copied.size()==3);
    vaultFrame(outside,false,false,true);vaultFrame(outside,false);
    leftClick(vaultMore[2]);vaultFrame(outside,false);vaultFrame(outside,false);
    assert(vaultOpen[2]);
    rightClick(popupClickTarget(1));
    assert(GImGui->OpenPopupStack.Size==2&&whispered.size()==2);
    leftClick(vaultContextWhisper);
    assert(whispered.size()==3&&whispered.back()=="alternative2"&&copied.size()==3);
    vaultFrame(outside,false,false,true);vaultFrame(outside,false);
    // Exercise actual native reminder actions from the same production menu.
    // The chosen UTC occurrence is twenty minutes ahead, with no real wait.
    VR::StartSession();scheduleVault=true;
    const size_t copiesBeforeReminders=copied.size();
    const int64_t occurrence=(testUtc/60+20)*60;
    vaultFrame(outside,false);
    rightClick(vaultObjective[1]);leftClick(popupClickTarget(1));
    assert(VR::Reminders().Has("Destination 1",occurrence));
    assert(VR::Reminders().HasFor("Destination 1",occurrence,bindingFor(1)));
    vaultFrame(outside,false,false,true);vaultFrame(outside,false);
    rightClick(vaultHint[1]);leftClick(popupClickTarget(1));
    assert(!VR::Reminders().Has("Destination 1",occurrence));
    vaultFrame(outside,false,false,true);vaultFrame(outside,false);
    leftClick(vaultTimer[1]);
    assert(VR::Reminders().Has("Destination 1",occurrence)&&!vaultOpen[1]&&copied.size()==copiesBeforeReminders);
    leftClick(vaultBell[1]);
    assert(!VR::Reminders().Has("Destination 1",occurrence)&&!vaultOpen[1]&&copied.size()==copiesBeforeReminders);
    leftClick(vaultMore[2]);vaultFrame(outside,false);vaultFrame(outside,false);
    assert(vaultOpen[2]);
    rightClick(popupClickTarget(1));leftClick(popupClickTarget(2));
    assert(VR::Reminders().Has("Alternative",occurrence));
    assert(copied.size()==copiesBeforeReminders);
    vaultFrame(outside,false);vaultFrame(outside,false);
    auto* reminderPopup=GImGui->OpenPopupStack.back().Window;
    assert(reminderPopup&&reminderPopup->Active);
    const auto reminderRow=reminderPopup->DC.LastItemRect;
    // Use the actual group right edge, which includes the measured timer.
    const auto reminderHit=ImVec2(reminderRow.Max.x-ImGui::GetFontSize()*.5f,reminderRow.Min.y+ImGui::GetTextLineHeight()*.5f);
    leftClick(reminderHit);
    assert(!VR::Reminders().Has("Alternative",occurrence)&&vaultOpen[2]&&copied.size()==copiesBeforeReminders);
    leftClick(reminderHit);
    assert(VR::Reminders().Has("Alternative",occurrence)&&vaultOpen[2]&&copied.size()==copiesBeforeReminders);
    assert(VR::Reminders().HasFor("Alternative",occurrence,bindingFor(2)));
    VR::Reminders().CompleteObjectives({bindingFor(1)},testUtc); // other period with the same ID
    assert(VR::Reminders().Has("Alternative",occurrence));
    VR::Reminders().CompleteObjectives({bindingFor(2)},testUtc);
    assert(VR::Reminders().Empty());
    VR::Shutdown();scheduleVault=false;
    assert(VR::Reminders().Empty());
    vaultFrame(outside,false,false,true);
    // Direct copy on the compact header retains exact alternative identity.
    vaultFrame(outside,false);
    leftClick(vaultMore[2]);vaultFrame(outside,false);vaultFrame(outside,false);
    assert(vaultOpen[2]);
    auto* suggestions=GImGui->OpenPopupStack.back().Window;
    assert(suggestions&&suggestions->Active);
    const auto lastRow=suggestions->DC.LastItemRect;
    const auto headerHit=ImVec2(lastRow.Min.x+25.f,lastRow.Min.y+ImGui::GetTextLineHeight()*.5f);
    leftClick(headerHit);
    assert(copied.size()==copiesBeforeReminders+1&&copied.back()=="alternative2");
    assert(!vaultOpen[2]);
    vaultFrame(outside,false,false,true);vaultFrame(outside,false);
    leftClick(vaultMore[2]);vaultFrame(outside,false);vaultFrame(outside,false);
    assert(vaultOpen[2]);
    auto* sharePopup=GImGui->OpenPopupStack.back().Window;
    assert(sharePopup&&sharePopup->Active);
    const auto shareRow=sharePopup->DC.LastItemRect;
    leftClick(ImVec2(shareRow.Max.x-V::ActionWidth()*.5f,shareRow.Min.y+ImGui::GetTextLineHeight()*.5f));
    assert(directWhispered.size()==2&&directWhispered.back()=="alternative2"&&copied.size()==copiesBeforeReminders+1);
    vaultFrame(outside,false,false,true);
    // Existing entity actions and new expansion actions coexist in the same
    // popup; blank-space actions must not intercept a right-clicked entity.
    ImVec2 entityHit,groupHit,blankHit;
    bool entityMenu=false,groupMenu=false,blankMenu=false;
    int existingActions=0,bulkActions=0;
    auto expansionFrame=[&](ImVec2 mouse,bool right,bool dismiss=false){
        io.MousePos=mouse;io.MouseDown[0]=false;io.MouseDown[1]=right;io.MouseWheel=0;
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(40,40));ImGui::SetNextWindowSize(ImVec2(450,350));
        ImGui::Begin("Collection expansion context test");
        if(dismiss&&!GImGui->OpenPopupStack.empty())ImGui::ClosePopupToLevel(0,true);
        const auto center=[](){const auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();return ImVec2((a.x+b.x)*.5f,(a.y+b.y)*.5f);};
        ImGui::Selectable("Item");
        entityHit=center();
        if(ImGui::BeginPopupContextItem("##entity")){
            ++existingActions;ImGui::MenuItem("Existing item action");ImGui::EndPopup();
        }
        entityMenu=ImGui::IsPopupOpen("##entity");
        // A text-only disclosure label has no hovered item ID. It must
        // still take precedence over the generic window context.
        ImGui::TextUnformatted("Character group");
        groupHit=center();
        if(ImGui::BeginPopupContextItem("##group")){
            ++existingActions;ImGui::MenuItem("Load Character");
            ImGui::Separator();
            ExpansionActions(false,true,[&](bool){++bulkActions;});
            ImGui::EndPopup();
        }
        groupMenu=ImGui::IsPopupOpen("##group");
        const auto cursor=ImGui::GetCursorScreenPos();
        blankHit=ImVec2(cursor.x+30.f,cursor.y+80.f);
        ExpansionWindowContext("##all",true,[&](bool){++bulkActions;});
        blankMenu=ImGui::IsPopupOpen("##all");
        ImGui::End();ImGui::Render();
    };
    expansionFrame(outside,false,true);expansionFrame(outside,false);
    auto hit=entityHit;
    expansionFrame(hit,false);expansionFrame(hit,true);expansionFrame(hit,false);
    assert(entityMenu&&!groupMenu&&!blankMenu&&existingActions>0&&bulkActions==0);
    expansionFrame(outside,false,true);expansionFrame(outside,false);
    hit=groupHit;
    expansionFrame(hit,false);expansionFrame(hit,true);expansionFrame(hit,false);
    assert(groupMenu&&!entityMenu&&!blankMenu&&bulkActions==0);
    expansionFrame(outside,false,true);expansionFrame(outside,false);
    hit=blankHit;
    expansionFrame(hit,false);expansionFrame(hit,true);expansionFrame(hit,false);
    assert(blankMenu&&!entityMenu&&!groupMenu&&bulkActions==0);
    expansionFrame(outside,false,true);
    ImGui::DestroyContext();
    {
        namespace D=AlterEgo::StatisticsDashboard;
        ImGui::CreateContext();
        auto& cardIO=ImGui::GetIO();cardIO.IniFilename=nullptr;cardIO.DisplaySize=ImVec2(800,600);
        unsigned char* atlas=nullptr;int aw=0,ah=0;cardIO.Fonts->GetTexDataAsRGBA32(&atlas,&aw,&ah);
        D::Preferences prefs;for(auto id:prefs.order)prefs.SetVisible(id,id==0||id==4||id==1);
        D::Widths minimums;minimums.fill(200.f);
        std::array<AlterEgo::CompletionTheme::HeadingTarget,12> bounds{};
        std::array<ImGuiID,12> stable{};
        int changes=0;bool context=false;
        const auto cardFrame=[&](ImVec2 mouse,bool down,float w,bool right=false,bool dismiss=false){
            cardIO.DeltaTime=1.f/60.f;cardIO.MousePos=mouse;cardIO.MouseDown[0]=down;cardIO.MouseDown[1]=right;
            ImGui::NewFrame();
            ImGui::SetNextWindowPos(ImVec2(40,40));ImGui::SetNextWindowSize(ImVec2(w,500));
            ImGui::Begin("Statistics card regression",nullptr,ImGuiWindowFlags_NoSavedSettings);
            if(dismiss&&!GImGui->OpenPopupStack.empty())ImGui::ClosePopupToLevel(0,true);
            ImGui::BeginChild("##statistics_page",ImVec2(0,440),false);
            auto next=prefs;std::optional<D::View::Drop> drop;
            D::View::LayoutMenu(prefs,next);
            D::View::RenderMasonry(prefs,minimums,drop,[&](uint32_t id){
                bounds[id]=D::View::Header(id,prefs,next);
                stable[id]=ImGui::GetID("same-table");
                if(id==0)context=ImGui::IsPopupOpen("##stat_card_actions");
                if(prefs.Expanded(id)){
                    if(ImGui::BeginTable("same-table",2,ImGuiTableFlags_Sortable|ImGuiTableFlags_NoSavedSettings)){
                        ImGui::TableSetupColumn("Metric");ImGui::TableSetupColumn("Value");
                        ImGui::TableHeadersRow();
                        ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);ImGui::TextUnformatted("Fixture");
                        ImGui::TableSetColumnIndex(1);ImGui::Dummy(ImVec2(20.f,id==4?150.f:36.f));
                        ImGui::EndTable();
                    }
                }
            });
            if(drop)next.Move(drop->moved,drop->target,drop->after);
            if(!(next==prefs)){prefs=next;++changes;}
            ImGui::EndChild();ImGui::End();ImGui::Render();
        };
        const auto center=[](const AlterEgo::CompletionTheme::HeadingTarget& b){return ImVec2((b.min.x+b.max.x)*.5f,(b.min.y+b.max.y)*.5f);};
        cardFrame(outside,false,500);cardFrame(outside,false,500);
        const auto ids=stable;
        assert(bounds[0].min.y==bounds[4].min.y&&bounds[1].min.x==bounds[0].min.x);
        assert(bounds[1].min.y>bounds[0].max.y&&bounds[1].min.y<bounds[4].max.y+150.f);
        cardFrame(outside,false,300);cardFrame(outside,false,300);
        assert(stable==ids&&bounds[0].min.y>bounds[4].max.y&&changes==0);
        cardFrame(outside,false,500);cardFrame(outside,false,500);
        // Click the independent disclosure chevron, never the draggable title.
        auto toggle=center(bounds[0]);toggle.x=bounds[0].min.x-10.f;
        cardFrame(toggle,false,500);cardFrame(toggle,true,500);cardFrame(toggle,false,500);
        assert(!prefs.Expanded(0)&&changes==1);
        cardFrame(toggle,true,500);cardFrame(toggle,false,500);assert(prefs.Expanded(0)&&changes==2);
        auto hit=center(bounds[0]);cardFrame(hit,false,500);cardFrame(hit,false,500,true);cardFrame(hit,false,500);
        assert(context&&changes==2);cardFrame(outside,false,500,false,true);
        // Abandon a native title drag outside any target, then deliver one
        // to the right half of the adjacent card. No interim preference writes.
        hit=center(bounds[0]);cardFrame(hit,false,500);cardFrame(hit,true,500);
        cardFrame(ImVec2(hit.x+30,hit.y+30),true,500);cardFrame(outside,true,500);cardFrame(outside,false,500);
        assert(changes==2&&prefs.order==D::DefaultOrder);
        hit=center(bounds[0]);auto target=center(bounds[4]);target.x=bounds[4].min.x+4.f;
        cardFrame(hit,false,500);cardFrame(hit,true,500);
        cardFrame(target,true,500);cardFrame(target,true,500);
        assert(ImGui::GetDragDropPayload()&&ImGui::GetDragDropPayload()->IsDataType("AE_STAT_CARD")&&changes==2);
        cardFrame(target,false,500);cardFrame(outside,false,500);
        assert(changes==3&&prefs.order[0]==0&&prefs.order[1]==4&&stable==ids);
        ImGui::DestroyContext();
    }
    return 0;
}
