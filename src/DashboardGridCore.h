#pragma once
// Native adaptation of GridStackEngine v12.4.2 (MIT), Alain Dumesny et al.
// See THIRD_PARTY_NOTICES.txt and docs/dashboard-grid.md for provenance/policy.
#include <algorithm>
#include <cstdint>
#include <cstddef>
#include <optional>
#include <tuple>
#include <vector>
#include <utility>

namespace AlterEgo::DashboardGrid {
using Id=uint32_t;
inline constexpr int MaxColumns=64, MaxRows=4096;
inline constexpr std::size_t MaxWidgets=128;
struct Rect {
    int x=0,y=0,w=1,h=1;
    bool operator==(const Rect& r)const{return x==r.x&&y==r.y&&w==r.w&&h==r.h;}
    bool operator!=(const Rect& r)const{return !(*this==r);}
};
struct Policy {
    int minW=1,maxW=MaxColumns,minH=1,maxH=MaxRows,contentH=0;
    bool visible=true,full=false,locked=false,noMove=false,noResize=false;
    bool operator==(const Policy& p)const{return std::tie(minW,maxW,minH,maxH,contentH,visible,full,locked,noMove,noResize)==std::tie(p.minW,p.maxW,p.minH,p.maxH,p.contentH,p.visible,p.full,p.locked,p.noMove,p.noResize);}
};
struct Widget {Id id=0;Rect preferred;Policy policy;bool automatic=false;};
struct Placement {
    Id id=0;Rect rect;
    bool operator==(const Placement& p)const{return id==p.id&&rect==p.rect;}
};
using Layout=std::vector<Placement>;
enum class Operation {Move,Resize};
// Rect operations mirror Utils.isIntercepted/isTouching on half-open cells.
inline bool Intersects(Rect a,Rect b){return int64_t(a.x)<int64_t(b.x)+b.w&&int64_t(b.x)<int64_t(a.x)+a.w&&int64_t(a.y)<int64_t(b.y)+b.h&&int64_t(b.y)<int64_t(a.y)+a.h;}
inline bool SharesColumns(Rect a,Rect b){return int64_t(a.x)<int64_t(b.x)+b.w&&int64_t(b.x)<int64_t(a.x)+a.w;}
inline bool Touches(Rect a,Rect b){return (SharesColumns(a,b)&&(int64_t(a.y)+a.h==b.y||int64_t(b.y)+b.h==a.y))||((int64_t(a.y)<int64_t(b.y)+b.h&&int64_t(b.y)<int64_t(a.y)+a.h)&&(int64_t(a.x)+a.w==b.x||int64_t(b.x)+b.w==a.x));}
inline bool InBounds(Rect r,int cols){return cols>=1&&cols<=MaxColumns&&r.w>=1&&r.w<=cols&&r.h>=1&&r.h<=MaxRows&&r.x>=0&&r.x<=cols-r.w&&r.y>=0&&r.y<=MaxRows-r.h;}
// Preferences can retain an anchor whose nominal size differs from current content constraints.
inline bool ValidAnchor(Rect r,int cols){return cols>=1&&cols<=MaxColumns&&r.x>=0&&r.x<cols&&r.y>=0&&r.y<MaxRows&&r.w>=1&&r.w<=cols&&r.h>=1&&r.h<=MaxRows;}
inline const Placement* Find(const Layout& l,Id id){auto i=std::find_if(l.begin(),l.end(),[&](const auto& p){return p.id==id;});return i==l.end()?nullptr:&*i;}
inline bool Valid(const Layout& l,int cols){
    if(cols<1||cols>MaxColumns||l.size()>MaxWidgets)return false;
    for(size_t i=0;i<l.size();++i){if(!InBounds(l[i].rect,cols))return false;for(size_t j=0;j<i;++j)if(l[i].id==l[j].id||Intersects(l[i].rect,l[j].rect))return false;}return true;
}
inline int Extent(const Layout& l){int64_t bottom=0;for(const auto& p:l)bottom=std::max(bottom,int64_t(p.rect.y)+p.rect.h);return static_cast<int>(std::min<int64_t>(bottom,MaxRows));}
inline Layout Changes(const Layout& before,const Layout& after){Layout out;for(auto p:after){auto q=Find(before,p.id);if(!q||q->rect!=p.rect)out.push_back(p);}return out;}
inline std::vector<Id> Removed(const Layout& before,const Layout& after){std::vector<Id> out;for(auto p:before)if(!Find(after,p.id))out.push_back(p.id);return out;}
inline bool ValidPolicy(const Policy& p){return p.minW>=1&&p.minW<=p.maxW&&p.maxW<=MaxColumns&&p.minH>=1&&p.minH<=p.maxH&&p.maxH<=MaxRows&&p.contentH>=0&&p.contentH<=MaxRows;}
// nodeBoundFix: clamp size before position. Responsive width is capped by
// columns even when content's measured minimum is wider. Full width wins.
inline Rect Normalize(Rect r,const Policy& p,int cols){
    if(cols<1||cols>MaxColumns||!ValidPolicy(p))return {};
    r.w=p.full?cols:std::min(cols,std::clamp(r.w,p.minW,p.maxW));
    r.h=std::clamp(p.contentH?p.contentH:r.h,p.minH,p.maxH);
    r.x=std::clamp(r.x,0,cols-r.w);r.y=std::clamp(r.y,0,MaxRows-r.h);return r;
}
// Normalize a resize with the same leading-edge rule used by the transaction.
// Consumers may query the candidate width before supplying a content height.
inline Rect NormalizeResize(Rect wanted,const Policy& p,int cols){
    if(cols<1||cols>MaxColumns||!ValidPolicy(p))return {};
    if(!p.full){
        wanted.x=std::clamp(wanted.x,0,cols-std::min(cols,p.minW));
        wanted.w=std::min(wanted.w,cols-wanted.x);
    }
    return Normalize(wanted,p,cols);
}
// findEmptyPosition: row-major first fit. Only row zero or a blocker bottom
// can be the first feasible row; skipping other rows preserves that result.
std::optional<Rect> FindEmpty(const Layout& l,Rect r,int cols);
class Core {
public:
    struct Cache {int columns;Layout preferred;std::optional<Layout> footprint=std::nullopt;};
private:
    struct Drag {Id id;Operation operation;std::optional<Rect> last;std::optional<Layout> preview;std::optional<int> contentHeight;};
    int columns_=1;
    std::vector<Widget> widgets_;
    std::vector<Cache> caches_; // deliberate preferences only, one per edited width
    Layout layout_;
    bool reclaimLeadingHiddenGap_=false;
    bool temporaryPack_=false; // explicit Compact/remove is not a persisted preference
    std::optional<Drag> drag_;
    const Widget& Get(Id id)const{return *std::find_if(widgets_.begin(),widgets_.end(),[&](const auto& w){return w.id==id;});}
    static bool Before(const Placement& a,const Placement& b){return std::tie(a.rect.y,a.rect.x,a.id)<std::tie(b.rect.y,b.rect.x,b.id);}
    static Placement& At(Layout& l,Id id){return *std::find_if(l.begin(),l.end(),[&](const auto& p){return p.id==id;});}
    bool Fixed(Id id)const{const auto& p=Get(id).policy;return p.locked||p.noMove;}
    // Global top gravity is explicit. Local reclaim compares supporting
    // rectangles before and after a vacancy; keep the original gap above
    // the highest support, and propagate through each moved bridge.
    void Pack(Layout& l,const Layout* before=nullptr,std::optional<Id> skip=std::nullopt)const;
    // _fixCollisions: descending grid order, push intersecting neighbors below
    // the proposed rectangle. Iterative stack replaces recursive moveNode;
    // monotone downward moves and explicit work cap guarantee termination.
    bool Push(Layout& l,Id root,bool rootMaySkipFixed=false)const;
    // GridStack swap: adjacent equal-size or same-row/same-column pairs.
    // Accept only if the snapped destination matches the resulting position
    // and both rectangles remain valid in the complete layout.
    bool Swap(Layout& l,Id id,Rect wanted)const;
    const Cache& Source(int cols)const;
    static Layout Project(Layout result,int from,int cols);
    Layout Anchors(int cols)const{const auto& source=Source(cols);return Project(source.preferred,source.columns,cols);}
    std::optional<Layout> Footprint(int cols)const;
    Rect Nominal(Rect r,Id id)const{Policy base;base.full=Get(id).policy.full;return Normalize(r,base,columns_);}
    bool Resolve(Layout anchors,Layout& out,bool autoPlacement=false,bool responsive=false,const Layout* footprint=nullptr)const;
    void Save(Layout anchors,std::optional<Layout> footprint=std::nullopt);
public:
    int Columns()const{return columns_;}
    const Layout& Committed()const{return layout_;}
    const Layout* PreviewLayout()const{return drag_&&drag_->preview?&*drag_->preview:nullptr;}
    Layout Preferred()const{return caches_.empty()?Layout{}:Anchors(columns_);}
    const std::vector<Widget>& Widgets()const{return widgets_;}
    const std::vector<Cache>& PreferredLayouts()const{return caches_;}
    bool Active()const{return drag_.has_value();}
    bool Reset(int cols,std::vector<Widget> widgets,bool reclaimLeadingHiddenGap=false);
    bool Restore(int cols,std::vector<Widget> widgets,std::vector<Cache> preferred,bool reclaimLeadingHiddenGap=false);
    bool SetColumns(int cols);
    bool SetPolicy(Id id,Policy policy);
    bool Add(Widget widget);
    bool Remove(Id id);
    bool Compact(){if(drag_)return false;Pack(layout_);temporaryPack_=true;return true;}
    bool Begin(Id id,Operation op){
        if(drag_||!Find(layout_,id))return false;
        const auto& p=Get(id).policy;if(p.locked||(op==Operation::Move?p.noMove:p.noResize))return false;
        drag_=Drag{id,op,std::nullopt,std::nullopt,std::nullopt};return true;
    }
    // Optional content height is a transaction-local resize policy, not a
    // committed preference. All candidates still resolve against layout_.
    // Commit adopts it atomically with the accepted arrangement; cancellation
    // and rejected previews never mutate the original policy or anchors.
    bool Preview(Rect wanted,std::optional<int> contentHeight=std::nullopt);
    bool Commit();
    void Cancel(){drag_.reset();}
};
}
