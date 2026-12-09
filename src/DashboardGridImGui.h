#pragma once
#include "DashboardGridCore.h"
#include "SectionLayout.h"
#include "UIControls.h"
#include "UIContentMeasurementImGui.h"
#include <cmath>
#include <functional>
#include <map>

namespace AlterEgo::DashboardGridImGui {
namespace G=DashboardGrid;

// Logical pitches include the trailing gutter. The outer right/bottom edge
// does not. The origin is in screen coordinates and already includes scroll.
struct Grid {
    int columns=1;
    float width=1.f,gapX=0.f,gapY=0.f,pitchX=1.f,pitchY=1.f,strip=0.f;
    ImVec2 hostSize{};
    ImVec2 origin{};
    ImRect Pixels(G::Rect r)const {
        const ImVec2 a(origin.x+r.x*pitchX,origin.y+r.y*pitchY);
        return ImRect(a,ImVec2(a.x+std::max(1.f,r.w*pitchX-gapX),
                              a.y+std::max(1.f,r.h*pitchY-gapY)));
    }
    static int Round(float n,int maximum){
        if(!std::isfinite(n))return 0;
        return static_cast<int>(std::floor(std::clamp(n,0.f,float(maximum))+.5f));
    }
    int X(float screen)const{return Round((screen-origin.x)/pitchX,columns);}
    int Y(float screen)const{return Round((screen-origin.y)/pitchY,G::MaxRows);}
    int Width(float pixels)const {
        return static_cast<int>(std::ceil(std::clamp((pixels+gapX)/pitchX,1.f,float(G::MaxColumns))));
    }
    int Height(float body)const {
        return static_cast<int>(std::ceil(std::clamp((std::max(4.f,body)+strip+gapY)/pitchY,1.f,float(G::MaxRows))));
    }
    // Restrictive external heights may clip content, but the shared header
    // can never consume more than half the card. Keep a body to measure.
    float HeaderStrip(float cardHeight)const{return std::min({strip,std::floor(cardHeight*.5f),std::max(0.f,cardHeight-4.f)});}
    float BodyWidth(int span)const{return std::max(1.f,span*pitchX-gapX);}
    bool SameMetrics(const Grid& b)const {
        return columns==b.columns&&width==b.width&&gapX==b.gapX&&gapY==b.gapY&&
            pitchX==b.pitchX&&pitchY==b.pitchY&&strip==b.strip&&
            hostSize.x==b.hostSize.x&&hostSize.y==b.hostSize.y;
    }
};
struct Options {
    int maxColumns=12;
    float minimumCellEm=4.5f,rowEm=1.25f;
    bool squarePitch=false;
};
struct Card {
    G::Id id=0;
    const char* title="";
    G::Policy policy{};
    // Outer body width/height in current pixels (including child padding).
    // Consumers supply natural content estimates and change revision when
    // content, disclosure or intrinsic measurements change.
    float minimumWidth=0.f,estimatedHeight=0.f;
    uint64_t revision=0;
    // Cheap frame-local lookup of an outer BODY height at an exact outer
    // body width (header excluded). No native rendering/projection here.
    // Estimates are provisional; actual native measurement always wins.
    std::function<std::optional<float>(float)> estimateAtWidth{};
    bool headerOnly=false;
};
struct CardFrame {
    G::Id id=0;
    ImRect bounds{},header{},body{},move{},resize{},submittedHeader{},submittedBody{};
    bool submitted=false,rendered=false,overflow=false,headerRendered=false;
};
enum class CancelReason { None,InvalidRegistration,Lifecycle,Metrics,Policy,Ownership,NotHeld,Escape,Focus,Outside,Rejected,MeasurementUnavailable };
enum class HeightEvidence { None,Unchanged,Fixed,Measured,Estimated,Retained };
struct Result {
    Grid grid;
    ImRect viewport{};
    std::vector<CardFrame> cards;
    int rendered=0,policyUpdates=0,columnUpdates=0,previewEvaluations=0;
    bool preferenceChanged=false,active=false,validPreview=false,policyRejected=false;
    bool provisionalPreview=false,settling=false;
    HeightEvidence heightEvidence=HeightEvidence::None;
    int contentRows=0,scrollRows=0;
    CancelReason cancelled=CancelReason::None;
    ImGuiID expectedOwner=0,actualOwner=0;
    std::optional<G::Rect> snappedCandidate;
    bool gridMetricsChanged=false,measurementMetricsChanged=false;
    Grid previousGrid;
    uint32_t measurementMetricDifferences=0;
};

// Render-thread, page-owned adapter. Core remains the only layout authority.
// No host pointers, callbacks, strings or layout views survive a frame.
class Editor {
    struct Sample {
        float width=-1.f,height=0.f,maximum=0.f;
        int lastSpan=0,changes=0,stable=0;
        bool valid=false,estimateChecked=false;
        std::optional<float> estimate;
    };
    struct Drag {
        G::Id id;
        G::Operation op;
        ImGuiID handle;
        G::Rect initial;
        ImVec2 offset;
        std::optional<G::Rect> candidate;
        bool valid=false;
        HeightEvidence evidence=HeightEvidence::None;
        std::optional<int> candidateHeight;
        bool needsSettlement=false;
    };
    struct Settlement {
        G::Id id;
        G::Rect wanted;
        std::optional<int> previewHeight;
        int frames=0,lastHeight=0,stable=0;
    };
    G::Core core_;
    // Bounded, exact-width samples per card and measurement revision.
    std::map<G::Id,UI::MeasurementCache<std::vector<Sample>>> heights_;
    std::optional<Drag> drag_;
    std::optional<Settlement> settlement_;
    std::optional<Grid> lastGrid_;
    std::optional<UI::MeasurementKey> lastKey_;
    std::array<float,6> lastExtra_{};
    std::vector<std::tuple<G::Id,G::Policy,float,float,uint64_t,bool>> policies_;
    ImGuiContext* context_=nullptr; // comparison token only
    ImGuiID window_=0,gridScope_=0;
    int lastFrame_=-1;
    uint64_t scope_=0;
    bool editing_=false;
    static float Positive(float v,float fallback){
        return std::isfinite(v)&&v>0.f?v:fallback;
    }
    static Grid MakeGrid(Options options,int fixed=0);
    static UI::MeasurementKey Key(uint64_t revision){
        return UI::CurrentMeasurementKey(revision);
    }
    Sample& SampleAt(G::Id id,const UI::MeasurementKey& key,float width);
    static std::optional<float> Estimate(const Card& c,Sample& s);
    void Observe(G::Id id,const UI::MeasurementKey& key,const Grid& g,float width,float body);
    static const Card* Spec(const std::vector<Card>& cards,G::Id id);
    static G::Policy PolicyOf(const G::Core& core,G::Id id);
    bool Registered(const std::vector<Card>& cards)const;
    bool Apply(const std::vector<Card>& cards,const Grid& g,Result& out);
    static ImRect Viewport(const Grid& g);
    static bool Area(const ImRect& r){return r.Max.x>r.Min.x&&r.Max.y>r.Min.y;}
    static void Guides(const Grid& g,const ImRect& view,ImDrawList* draw);
    ImRect Handle(const char* name,G::Id id,G::Operation op,G::Rect logical,
                  const ImRect& box,ImVec2 pos,ImVec2 size);
    static void Solid(ImDrawList* draw,ImVec2 a,ImVec2 b,ImGuiCol col,float rounding=0.f);
    void PreviewOverlay(const std::vector<Card>& cards,const Grid& g,const ImRect& view);
    void Evaluate(const std::vector<Card>& cards,const Grid& g,G::Rect wanted,Result& out);
    static bool Provisional(HeightEvidence evidence){
        return evidence==HeightEvidence::Estimated||evidence==HeightEvidence::Retained;
    }
    bool Commit(Result& out);
    void AdvanceSettlement(const std::vector<Card>& cards,const Grid& g,Result& out);
    void Advance(const std::vector<Card>& cards,const Grid& g,const ImRect& view,Result& out);
public:
    // Reuse the exact native sizing policy for one-time consumer initialization.
    static Grid MeasureGrid(Options options){return MakeGrid(options);}
    const G::Core& Geometry()const{return core_;}
    bool Editing()const{return editing_;}
    bool Active()const{return drag_.has_value();}
    bool Settling()const{return settlement_.has_value();}
    void Cancel();
    void Leave();
    bool Reset(int columns,std::vector<G::Widget> widgets);
    bool Restore(int columns,std::vector<G::Widget> widgets,std::vector<G::Core::Cache> preferred,bool reclaimLeadingHiddenGap=false);
    void SetEditing(bool enabled){if(!enabled)Cancel();editing_=enabled;}
    void EditButton();
    // Host must call Leave at page/window departure, scope replacement and
    // shutdown. A missed render frame independently cancels on next visit.
    // The consuming page calls this once per frame in its scrolling child;
    // header(id,height) draws one bounded native disclosure/title/action
    // row; render(id) draws the body exactly once for submitted cards.
    // Header control slots and body allocation are identical in both modes.
    template<class Header,class Render>
    Result Frame(const char* stableScope,uint64_t scope,const std::vector<Card>& cards,
                 Options options,Header header,Render render){
        Result out;
        if(!Registered(cards)){Cancel();out.policyRejected=true;out.cancelled=CancelReason::InvalidRegistration;return out;}
        const int now=ImGui::GetFrameCount();
        const auto* ctx=ImGui::GetCurrentContext();
        const auto window=ImGui::GetCurrentWindowRead()->ID;
        const auto gridScope=ImGui::GetID(stableScope);
        if(lastFrame_>=0&&(now!=lastFrame_+1||context_!=ctx||window_!=window||gridScope_!=gridScope||scope_!=scope)){
            if(drag_||settlement_)out.cancelled=CancelReason::Lifecycle;
            Leave();
        }
        context_=ImGui::GetCurrentContext();window_=window;gridScope_=gridScope;scope_=scope;lastFrame_=now;
        ImGui::PushID(stableScope);
        auto g=MakeGrid(options);
        const auto key=Key(0);
        // Keep all canonical text/spacing metrics and also account for child
        // padding and scrollbar/border metrics not in the intrinsic key.
        const auto& style=ImGui::GetStyle();
        const std::array<float,6> extra{style.WindowPadding.x,style.WindowPadding.y,
            style.FramePadding.x,style.FramePadding.y,style.ScrollbarSize,style.ChildBorderSize};
        const bool metricsChanged=lastKey_&&(!(*lastKey_==key)||lastExtra_!=extra);
        std::vector<std::tuple<G::Id,G::Policy,float,float,uint64_t,bool>> signatures;
        for(const auto& c:cards)signatures.emplace_back(c.id,c.policy,c.minimumWidth,c.estimatedHeight,c.revision,c.headerOnly);
        std::sort(signatures.begin(),signatures.end(),[](const auto& a,const auto& b){return std::get<0>(a)<std::get<0>(b);});
        out.gridMetricsChanged=lastGrid_&&!lastGrid_->SameMetrics(g);
        out.measurementMetricsChanged=metricsChanged;
        if(lastGrid_)out.previousGrid=*lastGrid_;
        if(lastKey_){
            for(size_t i=0;i<key.metrics.size();++i)
                if(key.metrics[i]!=lastKey_->metrics[i])out.measurementMetricDifferences|=1u<<i;
            if(key.context!=lastKey_->context||key.font!=lastKey_->font||
               key.glyphs!=lastKey_->glyphs||key.glyphCount!=lastKey_->glyphCount||
               key.atlasTexture!=lastKey_->atlasTexture)out.measurementMetricDifferences|=1u<<12;
            for(size_t i=0;i<extra.size();++i)
                if(extra[i]!=lastExtra_[i])out.measurementMetricDifferences|=1u<<(13+i);
        }
        if((drag_||settlement_)&&(out.gridMetricsChanged||metricsChanged)){
            out.cancelled=CancelReason::Metrics;Cancel();
        }
        if((drag_||settlement_)&&signatures!=policies_){out.cancelled=CancelReason::Policy;Cancel();}
        if(settlement_){
            if(ImGui::IsKeyPressedMap(ImGuiKey_Escape,false))out.cancelled=CancelReason::Escape;
            else if(!ImGui::IsWindowFocused(ImGuiFocusedFlags_RootWindow|ImGuiFocusedFlags_ChildWindows))out.cancelled=CancelReason::Focus;
            else if(ImGui::IsMouseClicked(0)||ImGui::IsMouseClicked(1))out.cancelled=CancelReason::Ownership;
            if(out.cancelled!=CancelReason::None)Cancel();
        }
        if(metricsChanged)heights_.clear();
        lastGrid_=g;lastKey_=key;lastExtra_=extra;policies_=std::move(signatures);
        if(!drag_&&!settlement_&&!Apply(cards,g,out)){
            out.policyRejected=true;out.policyUpdates=0;out.columnUpdates=0;
            g=MakeGrid(options,core_.Columns());
        }
        out.grid=g;out.viewport=Viewport(g);
        if(editing_)Guides(g,out.viewport,ImGui::GetWindowDrawList());
        ImGui::BeginGroup();
        // Committed bodies stay in place while a native grip owns input.
        // After a variable-height resize release, submit the candidate
        // geometry instead (never a second body pass) to qualify its width.
        const bool settlingFrame=settlement_.has_value();
        const auto* pendingLayout=settlingFrame?core_.PreviewLayout():nullptr;
        const auto& submittedLayout=pendingLayout?*pendingLayout:core_.Committed();
        for(const auto& p:submittedLayout){
            const auto* c=Spec(cards,p.id);
            if(!c)continue;
            CardFrame frame;frame.id=p.id;frame.bounds=g.Pixels(p.rect);
            const auto& box=frame.bounds;
            ImGui::PushID(static_cast<int>(p.id));
            const auto policy=PolicyOf(core_,p.id);
            const float strip=c->headerOnly?std::min(g.strip,box.GetHeight()):g.HeaderStrip(box.GetHeight());
            const float h=std::min(ImGui::GetFrameHeight(),strip);
            const float w=std::max(1.f,std::min(1.5f*ImGui::GetFontSize(),box.GetWidth()*.20f));
            if(h>=1.f&&box.GetWidth()-2*w>=3.f){
                // Permanent disjoint slots flank a real native header child.
                // The title/disclosure/menu never overlaps either hit target.
                if(editing_&&!settlingFrame){
                    if(!policy.locked&&!policy.noMove)
                        frame.move=Handle("##move",p.id,G::Operation::Move,p.rect,box,box.Min,ImVec2(w,h));
                    if(!policy.locked&&!policy.noResize&&!policy.full)
                        frame.resize=Handle("##resize",p.id,G::Operation::Resize,p.rect,box,
                            ImVec2(box.Max.x-w,box.Min.y),ImVec2(w,h));
                }
                // One-pixel separation also accounts for native child
                // position truncation at fractional grid boundaries.
                frame.header=ImRect(ImVec2(box.Min.x+w+1.f,box.Min.y),ImVec2(box.Max.x-w-1.f,box.Min.y+h));
                ImGui::SetCursorScreenPos(frame.header.Min);
                ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(0,0));
                const bool visible=UI::BeginChild("##header",ImVec2(frame.header.GetWidth(),h),false,
                    ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse|ImGuiWindowFlags_AlwaysUseWindowPadding);
                const auto* nativeHeader=ImGui::GetCurrentWindowRead();
                frame.submittedHeader=ImRect(nativeHeader->Pos,ImVec2(nativeHeader->Pos.x+nativeHeader->Size.x,nativeHeader->Pos.y+nativeHeader->Size.y));
                if(visible){header(p.id,h);frame.headerRendered=true;}
                ImGui::EndChild();ImGui::PopStyleVar();
            }
            if(c->headerOnly){ImGui::PopID();out.cards.push_back(frame);continue;}
            const float top=std::min(box.Max.y-1.f,box.Min.y+strip);
            frame.body=ImRect(ImVec2(box.Min.x,top),box.Max);
            ImGui::SetCursorScreenPos(frame.body.Min);
            // The finite child clips overflow (including native inputs) to
            // its allocated rectangle. Its content extent is measured below,
            // never by letting a larger submitted window overlap neighbors.
            // NoScrollWithMouse alone forwards ordinary wheel to the parent;
            // nested scrolling tables retain their own native scrollbars.
            const auto contentKey=Key(c->revision);
            if(frame.body.GetWidth()>=4.f&&frame.body.GetHeight()>=4.f){
                const bool visible=UI::BeginChild("##body",ImVec2(frame.body.GetWidth(),frame.body.GetHeight()),true,
                    ImGuiWindowFlags_NoScrollWithMouse|ImGuiWindowFlags_AlwaysUseWindowPadding);
                const auto* child=ImGui::GetCurrentWindowRead();
                frame.submitted=true;
                frame.submittedBody=ImRect(child->Pos,ImVec2(child->Pos.x+child->Size.x,child->Pos.y+child->Size.y));
                if(visible){
                    const auto start=ImGui::GetCursorScreenPos();
                    ImGui::BeginGroup();render(p.id);ImGui::EndGroup();
                    const float actual=std::max(1.f,std::ceil(child->DC.CursorMaxPos.y-start.y+
                        2.f*child->WindowPadding.y+1.f));
                    // Exact same key and canonical width as Apply; screen
                    // coordinate subtraction can differ by float rounding.
                    Observe(p.id,contentKey,g,g.BodyWidth(p.rect.w),actual);
                    frame.rendered=true;++out.rendered;
                    frame.overflow=actual>frame.body.GetHeight()+.5f;
                }
                ImGui::EndChild();
            }else frame.overflow=true;
            ImGui::PopID();
            out.cards.push_back(frame);
        }
        const int submittedExtent=G::Extent(submittedLayout);
        if(settlingFrame)AdvanceSettlement(cards,g,out);
        else Advance(cards,g,out.viewport,out);
        if(settlement_&&Area(out.viewport)){
            auto* draw=ImGui::GetForegroundDrawList();
            draw->PushClipRect(out.viewport.Min,out.viewport.Max,true);
            const ImVec2 pos(out.viewport.Min.x+6.f,out.viewport.Min.y+6.f);
            const char* hint="Measuring resized card...";
            const auto size=ImGui::CalcTextSize(hint);
            Solid(draw,pos,ImVec2(pos.x+size.x+6.f,pos.y+size.y+4.f),ImGuiCol_PopupBg,2.f);
            draw->AddText(ImVec2(pos.x+3.f,pos.y+2.f),ImGui::GetColorU32(ImGuiCol_Text),hint);
            draw->PopClipRect();
        }
        // Only assigned rectangles and the intentional edit tail contribute
        // to the outer scroll extent. Active previews can extend that tail.
        int extent=std::max(submittedExtent,G::Extent(core_.Committed()));
        if(auto preview=core_.PreviewLayout())extent=std::max(extent,G::Extent(*preview));
        out.contentRows=extent;
        if(editing_)extent=std::min(G::MaxRows,extent+3);
        out.scrollRows=extent;
        const float bottom=std::max(0.f,extent*g.pitchY-g.gapY);
        ImGui::SetCursorScreenPos(g.origin);ImGui::Dummy(ImVec2(g.width,bottom));
        ImGui::EndGroup();
        ImGui::PopID();
        out.active=Active();out.settling=Settling();
        return out;
    }
};
} // namespace AlterEgo::DashboardGridImGui
