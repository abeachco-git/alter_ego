#include "../src/FontResolve.h"
#include "../src/FontRenderScope.h"
#include "../src/UIContentMeasurementImGui.h"
#include <limits>
#include <cstdio>
#include <cstdlib>
using namespace AlterEgo::Font;

static int g_fail = 0;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL: %s (line %d)\n", #cond, __LINE__); ++g_fail; } } while (0)

int case_font_resolve_test(int, char**) {
    // Default face -> empty id, IsDefault true.
    Config d; // {NexusDefault, "", 16}
    CHECK(Identifier(d).empty());
    CHECK(IsDefault(d));
    CHECK(d.defaultScalePercent == 100);
    CHECK(ClampDefaultScale(-100) == 100);
    CHECK(ClampDefaultScale(100) == 100);
    CHECK(ClampDefaultScale(124.6) == 125);
    CHECK(ClampDefaultScale(150) == 150);
    CHECK(ClampDefaultScale(1e100) == 150);
    CHECK(ClampDefaultScale(std::numeric_limits<double>::infinity()) == 100);
    CHECK(ClampDefaultScale(std::numeric_limits<double>::quiet_NaN()) == 100);

    // Original persisted face 1 (bundled Inter) now resolves to Nexus default;
    // face 2 is still a custom font. Unknown values also fall back safely.
    CHECK(DecodeFace(0)==Face::NexusDefault);
    CHECK(DecodeFace(1)==Face::NexusDefault);
    CHECK(DecodeFace(2)==Face::Custom);
    CHECK(DecodeFace(99)==Face::NexusDefault);
    Config old{DecodeFace(1), "", 16.0f};
    CHECK(Identifier(old).empty());
    CHECK(IsDefault(old));

    // Custom id depends on path; same path+px -> same id, different path -> different id.
    Config ca{Face::Custom, "/x/a.ttf", 16.0f};
    Config ca2{Face::Custom, "/x/a.ttf", 16.0f};
    Config cb{Face::Custom, "/x/b.ttf", 16.0f};
    CHECK(Identifier(ca) == Identifier(ca2));
    CHECK(Identifier(ca) != Identifier(cb));
    CHECK(Identifier(ca).rfind("AlterEgo_F_C", 0) == 0);
    Config c18{Face::Custom, "/x/a.ttf", 18.0f};
    Config c1799{Face::Custom, "/x/a.ttf", 17.99f};
    CHECK(Identifier(c18)==Identifier(c1799));
    CHECK(Identifier(ca)!=Identifier(c18));

    // Exercise the actual production scope against the pinned ImGui 1.80
    // context, including a non-unit host scale and an existing host font stack.
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(1000,800);
    ImFont* defaultFont = io.Fonts->AddFontDefault();
    ImFontConfig hostCfg; hostCfg.SizePixels = 16.0f;
    ImFont* hostFont = io.Fonts->AddFontDefault(&hostCfg);
    ImFontConfig customCfg; customCfg.SizePixels = 21.0f;
    ImFont* customFont = io.Fonts->AddFontDefault(&customCfg);
    unsigned char* pixels = nullptr; int w=0,h=0;
    io.Fonts->GetTexDataAsRGBA32(&pixels,&w,&h);
    io.FontGlobalScale = 1.2f;
    const auto equal=[](float a,float b){return std::fabs(a-b)<0.01f;};
    for (int percent : {100,110,125,150,100}) {
        d.defaultScalePercent = percent;
        ImGui::NewFrame();
        ImGui::PushFont(hostFont);
        const float before=ImGui::GetFontSize();
        const auto oldKey=AlterEgo::UI::CurrentMeasurementKey();
        const auto originalStyle=ImGui::GetStyle().FramePadding;
        const auto beforeWidth=ImGui::CalcTextSize("Account progression").x;
        {
            RenderScope scope(d);
            CHECK(ImGui::GetFont()==hostFont);
            CHECK(equal(ImGui::GetFontSize(),before*percent/100.0f));
            CHECK(equal(io.FontGlobalScale,1.2f*percent/100.0f));
            CHECK(AlterEgo::UI::CurrentMeasurementKey().metrics[0] ==
                  ImGui::GetFontSize());
            if(percent>100) {
                CHECK(AlterEgo::UI::CurrentMeasurementKey().metrics[0] != oldKey.metrics[0]);
                CHECK(ImGui::CalcTextSize("Account progression").x>beforeWidth);
            }
            ImGui::SetNextWindowSize(ImVec2(500,300));
            ImGui::Begin("Alter Ego font fixture");
            CHECK(equal(ImGui::GetFontSize(),before*percent/100.0f));
            ImGui::TextUnformatted("Account progression");
            ImGui::BeginChild("child",ImVec2(200,100),true);
            CHECK(equal(ImGui::GetFontSize(),before*percent/100.0f));
            ImGui::TextUnformatted("Inventory");
            ImGui::EndChild();
            ImGui::OpenPopup("menu");
            if(ImGui::BeginPopup("menu")){
                CHECK(equal(ImGui::GetFontSize(),before*percent/100.0f));
                ImGui::TextUnformatted("Search Wiki");
                ImGui::EndPopup();
            }
            ImGui::BeginTooltip();
            CHECK(equal(ImGui::GetFontSize(),before*percent/100.0f));
            ImGui::TextUnformatted("Up to date");
            ImGui::EndTooltip();
            ImGui::End();
        }
        CHECK(equal(io.FontGlobalScale,1.2f));
        CHECK(ImGui::GetFont()==hostFont);
        CHECK(equal(ImGui::GetFontSize(),before));
        CHECK(ImGui::GetStyle().FramePadding.x==originalStyle.x);
        CHECK(ImGui::GetStyle().FramePadding.y==originalStyle.y);
        // Custom faces retain existing absolute pixel-size and fallback policy.
        ca.defaultScalePercent=150;
        {
            RenderScope scope(ca,customFont);
            CHECK(ImGui::GetFont()==customFont);
            CHECK(equal(io.FontGlobalScale,1.2f));
        }
        {
            RenderScope scope(ca);
            CHECK(ImGui::GetFont()==hostFont);
            CHECK(equal(ImGui::GetFontSize(),before));
        }
        // Early return restores state before another add-on renders.
        d.defaultScalePercent=150;
        [&]{ RenderScope scope(d); return; }();
        CHECK(equal(io.FontGlobalScale,1.2f));
        CHECK(ImGui::GetFont()==hostFont);
        CHECK(equal(ImGui::GetFontSize(),before));
        ImGui::PopFont();
        CHECK(ImGui::GetFont()==defaultFont);
        ImGui::Render();
    }
    ImGui::DestroyContext();

    // Minimal bounded directory fixtures, not decoder-ready glyph programs.
    const auto fixture=[](bool cff){
        std::string s=cff?"OTTO":std::string("\0\1\0\0",4);
        s.resize(12,0);const unsigned n=cff?6:7;s[5]=static_cast<char>(n);
        s.resize(12+16*n,0);
        const std::pair<const char*,unsigned> tables[]={{"head",54},{"cmap",4},{"maxp",6},{"hhea",36},{"hmtx",4},{cff?"CFF ":"glyf",4},{"loca",2}};
        auto put=[&](size_t pos,unsigned v){for(int i=3;i>=0;--i){s[pos+i]=static_cast<char>(v&255);v>>=8;}};
        for(unsigned i=0;i<n;++i){auto p=12+16*i;s.replace(p,4,tables[i].first,4);put(p+8,static_cast<unsigned>(s.size()));put(p+12,tables[i].second);s.resize(s.size()+tables[i].second,0);}
        return s;
    };
    using AlterEgo::ExternalResource::FontContainer;
    for(bool cff:{false,true}){
        auto font=fixture(cff);CHECK(FontContainer(font));
        CHECK(!FontContainer(font.substr(0,font.size()-1)));
        auto invalid=font;invalid[20]=static_cast<char>(0xff);CHECK(!FontContainer(invalid));
        invalid=font;invalid.replace(28,4,"head");CHECK(!FontContainer(invalid));
    }
    CHECK(!FontContainer(std::string(AlterEgo::ExternalResource::FontBytes+1,'x')));
    if (g_fail == 0) { printf("ALL PASS\n"); return 0; }
    printf("%d FAILURE(S)\n", g_fail); return 1;
}
