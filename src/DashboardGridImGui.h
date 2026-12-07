#pragma once
#include "DashboardGridCore.h"
#include "SectionLayout.h"
#include "UIControls.h"
#include "UIContentMeasurementImGui.h"
#include <cmath>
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
        return static_cast<int>(std::ceil(std::clamp((body+strip+gapY)/pitchY,1.f,float(G::MaxRows))));
    }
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
};
struct CardFrame {
    G::Id id=0;
    ImRect bounds{},body{},move{},resize{},submittedBody{};
    bool submitted=false,rendered=false,overflow=false;
};
enum class CancelReason { None,InvalidRegistration,Lifecycle,Metrics,Policy,Ownership,NotHeld,Escape,Focus,Outside,Rejected };
struct Result {
    Grid grid;
    ImRect viewport{};
    std::vector<CardFrame> cards;
    int rendered=0,policyUpdates=0,columnUpdates=0,previewEvaluations=0;
    bool preferenceChanged=false,active=false,validPreview=false,policyRejected=false;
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
        int lastSpan=0,changes=0;
        bool valid=false;
    };
    struct Drag {
        G::Id id;
        G::Operation op;
        ImGuiID handle;
        G::Rect initial;
        ImVec2 offset;
        std::optional<G::Rect> candidate;
        bool valid=false;
    };
    G::Core core_;
    std::map<G::Id,UI::MeasurementCache<Sample>> heights_;
    std::optional<Drag> drag_;
    std::optional<Grid> lastGrid_;
    std::optional<UI::MeasurementKey> lastKey_;
    std::array<float,6> lastExtra_{};
    std::vector<std::pair<G::Id,G::Policy>> policies_;
    ImGuiContext* context_=nullptr; // comparison token only
    ImGuiID window_=0;
    int lastFrame_=-1;
    uint64_t scope_=0;
    bool editing_=false;
    static float Positive(float v,float fallback){
        return std::isfinite(v)&&v>0.f?v:fallback;
    }
    static Grid MakeGrid(Options options,bool edit,int fixed=0){
        const auto& style=ImGui::GetStyle();
        Grid g;
        const auto* host=ImGui::GetCurrentWindowRead();
        g.origin=ImGui::GetCursorScreenPos();
        g.hostSize=host->Size;
        // Reserve the vertical scrollbar lane even when ImGui has not
        // materialized a scrollbar yet. A taller preview or a newly measured
        // body must not change the horizontal snapping pitch mid-transaction.
        // Current avail already excludes an existing scrollbar.
        const float reserve=(host->Flags&ImGuiWindowFlags_NoScrollbar)?0.f:
            std::max(0.f,style.ScrollbarSize-host->ScrollbarSizes.x);
        g.width=std::max(1.f,std::floor(ImGui::GetContentRegionAvail().x-reserve));
        g.gapX=std::max(0.f,std::min(std::ceil(style.ItemSpacing.x),g.width*.25f));
        g.gapY=std::max(0.f,std::ceil(style.ItemSpacing.y));
        const float font=ImGui::GetFontSize();
        g.columns=fixed?fixed:SectionLayout::Columns(SectionLayout::Mode::Wide,g.width,
            font*Positive(options.minimumCellEm,4.5f),g.gapX,
            std::clamp(options.maxColumns,1,G::MaxColumns));
        g.pitchX=(g.width+g.gapX)/g.columns;
        g.pitchY=std::max(4.f,std::ceil(font*Positive(options.rowEm,1.25f)))+g.gapY;
        // The edit strip is a separate native hit region, never a content
        // header, disclosure button, table header or context-menu target.
        g.strip=edit?std::ceil(ImGui::GetFrameHeight()+g.gapY):0.f;
        return g;
    }
    static UI::MeasurementKey Key(uint64_t revision){
        return UI::CurrentMeasurementKey(revision);
    }
    Sample& SampleAt(G::Id id,const UI::MeasurementKey& key,float width){
        auto& s=heights_[id].Get(key,[]{return Sample{};});
        if(s.width!=width){s=Sample{};s.width=width;}
        return s;
    }
    void Observe(G::Id id,const UI::MeasurementKey& key,const Grid& g,float width,float body){
        auto& s=SampleAt(id,key,width);
        // A renderer may exhibit width/scrollbar-dependent height jitter.
        // After three differing spans at the same width and revision, retain
        // the largest observed body until that measurement key changes.
        const int span=g.Height(body);
        if(s.valid&&s.lastSpan!=span)++s.changes;
        s.valid=true;s.lastSpan=span;s.maximum=std::max(s.maximum,body);
        s.height=s.changes>=3?s.maximum:body;
    }
    static const Card* Spec(const std::vector<Card>& cards,G::Id id){
        auto i=std::find_if(cards.begin(),cards.end(),[&](const auto& c){return c.id==id;});
        return i==cards.end()?nullptr:&*i;
    }
    static G::Policy PolicyOf(const G::Core& core,G::Id id){
        auto i=std::find_if(core.Widgets().begin(),core.Widgets().end(),[&](const auto& w){return w.id==id;});
        return i==core.Widgets().end()?G::Policy{}:i->policy;
    }
    bool Registered(const std::vector<Card>& cards)const{
        if(cards.size()!=core_.Widgets().size())return false;
        for(const auto& w:core_.Widgets())
            if(std::count_if(cards.begin(),cards.end(),[&](const auto& c){return c.id==w.id;})!=1)return false;
        for(const auto& c:cards)
            if(!G::ValidPolicy(c.policy)||!std::isfinite(c.minimumWidth)||!std::isfinite(c.estimatedHeight)||
                c.minimumWidth<0.f||c.estimatedHeight<0.f)return false;
        return true;
    }
    bool Apply(const std::vector<Card>& cards,const Grid& g,Result& out){
        // Stage all changed inputs together; do not copy or reconstruct the
        // core on unchanged frames. Rejected policy batches leave it intact.
        std::optional<G::Core> trial;
        const auto read=[&]()->const G::Core&{return trial?*trial:core_;};
        const auto write=[&]()->G::Core&{if(!trial)trial=core_;return *trial;};
        const auto policy=[&](G::Id id,G::Policy p){
            if(PolicyOf(read(),id)==p)return true;
            if(!write().SetPolicy(id,p))return false;
            ++out.policyUpdates;return true;
        };
        if(g.columns!=read().Columns()){
            if(!write().SetColumns(g.columns))return false;
            ++out.columnUpdates;
        }
        // Width, visibility and constraints first; actual width is needed
        // for the body-height cache. Core computes every resulting rectangle.
        for(const auto& c:cards){
            auto p=c.policy;
            p.minW=std::min(p.maxW,std::max(p.minW,g.Width(c.minimumWidth)));
            p.contentH=PolicyOf(read(),c.id).contentH;
            if(!policy(c.id,p))return false;
        }
        for(const auto& c:cards){
            auto p=PolicyOf(read(),c.id);
            const auto* placed=G::Find(read().Committed(),c.id);
            if(!placed)continue;
            auto& s=SampleAt(c.id,Key(c.revision),g.BodyWidth(placed->rect.w));
            const float estimate=s.valid?s.height:c.estimatedHeight;
            p.contentH=estimate>0.f?g.Height(estimate):c.policy.contentH;
            // Even a tiny estimate must leave space for the native edit strip.
            if(editing_)p.contentH=std::max(p.contentH,g.Height(4.f));
            if(!policy(c.id,p))return false;
        }
        if(trial)core_=std::move(*trial);
        return true;
    }
    static ImRect Viewport(const Grid& g){
        ImRect r=ImGui::GetCurrentWindowRead()->ClipRect;
        r.Min.x=std::max(r.Min.x,g.origin.x);r.Max.x=std::min(r.Max.x,g.origin.x+g.width);
        r.Min.y=std::max(r.Min.y,g.origin.y);
        return r;
    }
    static bool Area(const ImRect& r){return r.Max.x>r.Min.x&&r.Max.y>r.Min.y;}
    static void Guides(const Grid& g,const ImRect& view,ImDrawList* draw){
        if(!Area(view))return;
        draw->PushClipRect(view.Min,view.Max,true);
        const auto color=ImGui::GetColorU32(ImGuiCol_Border,.35f);
        for(int x=0;x<=g.columns;++x){
            const float sx=std::min(g.origin.x+g.width,g.origin.x+x*g.pitchX);
            draw->AddLine(ImVec2(sx,view.Min.y),ImVec2(sx,view.Max.y),color);
        }
        const int first=std::max(0,int(std::floor((view.Min.y-g.origin.y)/g.pitchY)));
        const int end=std::min(G::MaxRows,int(std::ceil((view.Max.y-g.origin.y)/g.pitchY)));
        for(int y=first;y<=end;++y){
            const float sy=g.origin.y+y*g.pitchY;
            draw->AddLine(ImVec2(view.Min.x,sy),ImVec2(view.Max.x,sy),color);
        }
        draw->PopClipRect();
    }
    ImRect Handle(const char* name,G::Id id,G::Operation op,G::Rect logical,
                  const ImRect& box,ImVec2 pos,ImVec2 size){
        ImGui::SetCursorScreenPos(pos);
        const ImGuiID native=ImGui::GetID(name);
        ImGui::InvisibleButton(name,size);
        const ImRect hit(ImGui::GetItemRectMin(),ImGui::GetItemRectMax());
        const bool hot=ImGui::IsItemHovered(),active=ImGui::IsItemActive();
        if(hot||active){
            ImGui::SetMouseCursor(op==G::Operation::Move?ImGuiMouseCursor_ResizeAll:ImGuiMouseCursor_ResizeEW);
            if(hot&&!active)UI::Hint(op==G::Operation::Move?"Drag to move card":"Drag to resize card");
        }
        auto* draw=ImGui::GetWindowDrawList();
        const ImU32 color=ImGui::GetColorU32(hot||active?ImGuiCol_Text:ImGuiCol_TextDisabled);
        const ImVec2 center=hit.GetCenter();
        const float unit=std::max(1.f,ImGui::GetFontSize()/13.f);
        if(op==G::Operation::Move){
            for(int y=-1;y<=1;++y)for(int x=0;x<2;++x)
                draw->AddCircleFilled(ImVec2(center.x+(x-.5f)*4.f*unit,center.y+y*4.f*unit),unit,color,6);
        }else{
            draw->AddLine(ImVec2(center.x-6*unit,center.y),ImVec2(center.x+6*unit,center.y),color,1.5f);
            draw->AddLine(ImVec2(center.x-6*unit,center.y),ImVec2(center.x-2*unit,center.y-4*unit),color);
            draw->AddLine(ImVec2(center.x-6*unit,center.y),ImVec2(center.x-2*unit,center.y+4*unit),color);
            draw->AddLine(ImVec2(center.x+6*unit,center.y),ImVec2(center.x+2*unit,center.y-4*unit),color);
            draw->AddLine(ImVec2(center.x+6*unit,center.y),ImVec2(center.x+2*unit,center.y+4*unit),color);
        }
        if(!drag_&&active&&ImGui::IsMouseClicked(0)&&core_.Begin(id,op)){
            const auto m=ImGui::GetMousePos();
            const auto anchor=op==G::Operation::Move?box.Min:box.Max;
            drag_=Drag{id,op,native,logical,ImVec2(m.x-anchor.x,m.y-anchor.y),std::nullopt,false};
        }
        return hit;
    }
    static void Solid(ImDrawList* draw,ImVec2 a,ImVec2 b,ImGuiCol col,float rounding=0.f){
        auto color=ImGui::GetStyleColorVec4(col);color.w=1.f;
        draw->AddRectFilled(a,b,ImGui::ColorConvertFloat4ToU32(color),rounding);
    }
    void PreviewOverlay(const std::vector<Card>& cards,const Grid& g,const ImRect& view){
        if(!drag_||!Area(view))return;
        auto* draw=ImGui::GetForegroundDrawList();
        draw->PushClipRect(view.Min,view.Max,true);
        Solid(draw,view.Min,view.Max,ImGuiCol_WindowBg);
        Guides(g,view,draw);
        const auto* preview=drag_->valid?core_.PreviewLayout():nullptr;
        const auto& layout=preview?*preview:core_.Committed();
        for(const auto& p:layout){
            const auto box=g.Pixels(p.rect);
            if(!box.Overlaps(view))continue;
            const bool selected=p.id==drag_->id;
            const auto* old=G::Find(core_.Committed(),p.id);
            const bool moved=old&&old->rect!=p.rect;
            Solid(draw,box.Min,box.Max,selected?ImGuiCol_HeaderActive:ImGuiCol_ChildBg,3.f);
            draw->AddRect(box.Min,box.Max,selected||moved?ImGui::GetColorU32(ImGuiCol_DragDropTarget):
                ImGui::GetColorU32(ImGuiCol_Border),3.f,0,selected?2.f:1.f);
            if(const auto* c=Spec(cards,p.id)){
                draw->PushClipRect(box.Min,box.Max,true);
                draw->AddText(ImVec2(box.Min.x+4.f,box.Min.y+3.f),ImGui::GetColorU32(ImGuiCol_Text),c->title?c->title:"");
                draw->PopClipRect();
            }
        }
        if(!drag_->valid){
            if(drag_->candidate){
                const auto box=g.Pixels(*drag_->candidate);
                draw->AddRect(box.Min,box.Max,ImGui::GetColorU32(UI::DestructiveText),3.f,0,2.f);
            }
            draw->AddText(ImVec2(view.Min.x+6.f,view.Min.y+6.f),ImGui::GetColorU32(UI::DestructiveText),"Cannot place card here");
        }
        draw->PopClipRect();
    }
    void Advance(const std::vector<Card>& cards,const Grid& g,const ImRect& view,Result& out){
        if(!drag_)return;
        const auto m=ImGui::GetMousePos();
        const bool released=ImGui::IsMouseReleased(0);
        const ImGuiID active=ImGui::GetActiveID();
        const bool owned=active==drag_->handle||
            (released&&active==0&&GImGui->ActiveIdPreviousFrame==drag_->handle);
        out.expectedOwner=drag_->handle;out.actualOwner=active;
        if(!editing_)out.cancelled=CancelReason::Lifecycle;
        else if(!owned)out.cancelled=CancelReason::Ownership;
        else if(!released&&!ImGui::IsMouseDown(0))out.cancelled=CancelReason::NotHeld;
        else if(ImGui::IsKeyPressedMap(ImGuiKey_Escape,false))out.cancelled=CancelReason::Escape;
        else if(!ImGui::IsWindowFocused(ImGuiFocusedFlags_RootWindow|ImGuiFocusedFlags_ChildWindows))out.cancelled=CancelReason::Focus;
        if(out.cancelled!=CancelReason::None){Cancel();return;}
        const bool inside=Area(view)&&view.Contains(m);
        if(inside){
            auto wanted=drag_->initial;
            if(drag_->op==G::Operation::Move){
                wanted.x=g.X(m.x-drag_->offset.x);wanted.y=g.Y(m.y-drag_->offset.y);
            }else{
                wanted.w=std::max(1,g.X(m.x-drag_->offset.x+g.gapX)-wanted.x);
            }
            // Cache snapped input; the Core also caches its normalized
            // candidate. Core alone owns resize normalization and collision.
            out.snappedCandidate=wanted;
            if(!drag_->candidate||*drag_->candidate!=wanted){
                drag_->candidate=wanted;drag_->valid=core_.Preview(wanted);++out.previewEvaluations;
            }
            if(!released){
                const float edge=std::min((view.Max.y-view.Min.y)*.25f,2.f*g.pitchY);
                if(edge>0.f){
                    float amount=0.f;
                    if(m.y<view.Min.y+edge)amount=-(view.Min.y+edge-m.y)/edge;
                    else if(m.y>view.Max.y-edge)amount=(m.y-view.Max.y+edge)/edge;
                    const float oldScroll=ImGui::GetScrollY();
                    const float next=std::max(0.f,oldScroll+amount*g.pitchY*12.f*ImGui::GetIO().DeltaTime);
                    if(next!=oldScroll)ImGui::SetScrollY(next);
                }
            }
        }
        if(released){
            if(inside&&drag_->valid&&core_.PreviewLayout()){
                const bool changed=*core_.PreviewLayout()!=core_.Committed();
                if(core_.Commit()){out.preferenceChanged=changed;drag_.reset();return;}
            }
            out.cancelled=inside?CancelReason::Rejected:CancelReason::Outside;
            Cancel();return;
        }
        // An outside cursor is not a valid candidate. Keep the last core
        // transaction intact for re-entry; show rejection rather than commit it.
        if(!inside){
            drag_->valid=false;drag_->candidate.reset();
        }
        out.active=true;out.validPreview=inside&&drag_->valid;
        PreviewOverlay(cards,g,view);
    }
public:
    const G::Core& Geometry()const{return core_;}
    bool Editing()const{return editing_;}
    bool Active()const{return drag_.has_value();}
    void Cancel(){
        if(drag_&&ImGui::GetCurrentContext()&&ImGui::GetCurrentContext()==context_&&
            ImGui::GetActiveID()==drag_->handle)ImGui::ClearActiveID();
        core_.Cancel();drag_.reset();
    }
    void Leave(){
        Cancel();editing_=false;lastFrame_=-1;lastGrid_.reset();lastKey_.reset();
        policies_.clear();heights_.clear();context_=nullptr;window_=0;
    }
    bool Reset(int columns,std::vector<G::Widget> widgets){
        Leave();return core_.Reset(columns,std::move(widgets));
    }
    bool Restore(int columns,std::vector<G::Widget> widgets,std::vector<G::Core::Cache> preferred){
        Leave();return core_.Restore(columns,std::move(widgets),std::move(preferred));
    }
    void SetEditing(bool enabled){if(!enabled)Cancel();editing_=enabled;}
    void EditButton(){
        if(UI::Button(editing_?"Done":"Edit Layout",ImVec2(0,0),UI::ButtonRole::Compact))SetEditing(!editing_);
    }
    // Host must call Leave at page/window departure, scope replacement and
    // shutdown. A missed render frame independently cancels on next visit.
    // The consuming page calls this once per frame in its scrolling child;
    // render(id) draws native body content exactly once for submitted cards.
    template<class Render>
    Result Frame(const char* stableScope,uint64_t scope,const std::vector<Card>& cards,
                 Options options,Render render){
        Result out;
        if(!Registered(cards)){Cancel();out.policyRejected=true;out.cancelled=CancelReason::InvalidRegistration;return out;}
        const int now=ImGui::GetFrameCount();
        const auto* ctx=ImGui::GetCurrentContext();
        const auto window=ImGui::GetCurrentWindowRead()->ID;
        if(lastFrame_>=0&&(now!=lastFrame_+1||context_!=ctx||window_!=window||scope_!=scope)){
            if(drag_)out.cancelled=CancelReason::Lifecycle;
            Leave();
        }
        context_=ImGui::GetCurrentContext();window_=window;scope_=scope;lastFrame_=now;
        ImGui::PushID(stableScope);
        auto g=MakeGrid(options,editing_);
        const auto key=Key(0);
        // Keep all canonical text/spacing metrics and also account for child
        // padding and scrollbar/border metrics not in the intrinsic key.
        const auto& style=ImGui::GetStyle();
        const std::array<float,6> extra{style.WindowPadding.x,style.WindowPadding.y,
            style.FramePadding.x,style.FramePadding.y,style.ScrollbarSize,style.ChildBorderSize};
        const bool metricsChanged=lastKey_&&(!(*lastKey_==key)||lastExtra_!=extra);
        std::vector<std::pair<G::Id,G::Policy>> signatures;
        for(const auto& c:cards)signatures.emplace_back(c.id,c.policy);
        std::sort(signatures.begin(),signatures.end(),[](const auto& a,const auto& b){return a.first<b.first;});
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
        if(drag_&&(out.gridMetricsChanged||metricsChanged)){
            out.cancelled=CancelReason::Metrics;Cancel();
        }
        if(drag_&&signatures!=policies_){out.cancelled=CancelReason::Policy;Cancel();}
        if(metricsChanged)heights_.clear();
        lastGrid_=g;lastKey_=key;lastExtra_=extra;policies_=std::move(signatures);
        if(!drag_&&!Apply(cards,g,out)){
            out.policyRejected=true;out.policyUpdates=0;out.columnUpdates=0;
            g=MakeGrid(options,editing_,core_.Columns());
        }
        out.grid=g;out.viewport=Viewport(g);
        if(editing_)Guides(g,out.viewport,ImGui::GetWindowDrawList());
        ImGui::BeginGroup();
        // Committed body windows remain in place during input ownership.
        // The complete core preview is drawn above them, not as a second
        // interactive content render. Native child IDs remain stable.
        for(const auto& p:core_.Committed()){
            const auto* c=Spec(cards,p.id);
            if(!c)continue;
            CardFrame frame;frame.id=p.id;frame.bounds=g.Pixels(p.rect);
            const auto& box=frame.bounds;
            ImGui::PushID(static_cast<int>(p.id));
            const auto policy=PolicyOf(core_,p.id);
            if(editing_){
                const float h=std::max(1.f,std::min(ImGui::GetFrameHeight(),box.GetHeight()));
                const float w=std::max(1.f,std::min(1.5f*ImGui::GetFontSize(),box.GetWidth()*.45f));
                if(!policy.locked&&!policy.noMove)
                    frame.move=Handle("##move",p.id,G::Operation::Move,p.rect,box,box.Min,ImVec2(w,h));
                if(!policy.locked&&!policy.noResize&&!policy.full)
                    frame.resize=Handle("##resize",p.id,G::Operation::Resize,p.rect,box,
                        ImVec2(box.Max.x-w,box.Min.y),ImVec2(w,h));
            }
            const float top=std::min(box.Max.y-1.f,box.Min.y+g.strip);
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
        const int submittedExtent=G::Extent(core_.Committed());
        Advance(cards,g,out.viewport,out);
        // Only assigned rectangles and the intentional edit tail contribute
        // to the outer scroll extent. Active previews can extend that tail.
        int extent=std::max(submittedExtent,G::Extent(core_.Committed()));
        if(auto preview=core_.PreviewLayout())extent=std::max(extent,G::Extent(*preview));
        if(editing_)extent=std::min(G::MaxRows,extent+3);
        const float bottom=std::max(0.f,extent*g.pitchY-g.gapY);
        ImGui::SetCursorScreenPos(g.origin);ImGui::Dummy(ImVec2(g.width,bottom));
        ImGui::EndGroup();
        ImGui::PopID();
        out.active=Active();
        return out;
    }
};
} // namespace AlterEgo::DashboardGridImGui
