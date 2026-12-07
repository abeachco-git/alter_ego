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
inline std::optional<Rect> FindEmpty(const Layout& l,Rect r,int cols){
    if(!Valid(l,cols)||r.w<1||r.w>cols||r.h<1||r.h>MaxRows)return std::nullopt;
    std::vector<int> rows{0};for(auto p:l)if(p.rect.y+p.rect.h<=MaxRows-r.h)rows.push_back(p.rect.y+p.rect.h);
    std::sort(rows.begin(),rows.end());rows.erase(std::unique(rows.begin(),rows.end()),rows.end());
    for(int y:rows)for(int x=0;x<=cols-r.w;++x){Rect box{x,y,r.w,r.h};if(std::none_of(l.begin(),l.end(),[&](const auto& p){return Intersects(box,p.rect);}))return box;}
    return std::nullopt;
}
class Core {
public:
    struct Cache {int columns;Layout preferred;std::optional<Layout> footprint=std::nullopt;};
private:
    struct Drag {Id id;Operation operation;std::optional<Rect> last;std::optional<Layout> preview;std::optional<int> contentHeight;};
    int columns_=1;
    std::vector<Widget> widgets_;
    std::vector<Cache> caches_; // deliberate preferences only, one per edited width
    Layout layout_;
    bool temporaryPack_=false; // explicit Compact/remove is not a persisted preference
    std::optional<Drag> drag_;
    const Widget& Get(Id id)const{return *std::find_if(widgets_.begin(),widgets_.end(),[&](const auto& w){return w.id==id;});}
    static bool Before(const Placement& a,const Placement& b){return std::tie(a.rect.y,a.rect.x,a.id)<std::tie(b.rect.y,b.rect.x,b.id);}
    static Placement& At(Layout& l,Id id){return *std::find_if(l.begin(),l.end(),[&](const auto& p){return p.id==id;});}
    bool Fixed(Id id)const{const auto& p=Get(id).policy;return p.locked||p.noMove;}
    // Global top gravity is explicit. Local reclaim compares supporting
    // rectangles before and after a vacancy; keep the original gap above
    // the highest support, and propagate through each moved bridge.
    void Pack(Layout& l,const Layout* before=nullptr,std::optional<Id> skip=std::nullopt)const{
        std::vector<Placement> order=l;std::sort(order.begin(),order.end(),Before);
        for(const auto& p:order){auto& r=At(l,p.id).rect;if((skip&&p.id==*skip)||Fixed(p.id))continue;
            int floor=0;for(const auto& q:l)if(q.id!=p.id&&SharesColumns(r,q.rect)&&q.rect.y+q.rect.h<=r.y)floor=std::max(floor,q.rect.y+q.rect.h);
            if(!before){r.y=floor;continue;}
            const auto* old=Find(*before,p.id);if(!old)continue;
            int oldFloor=0;bool released=false;
            for(const auto& q:*before){if(q.id==p.id||!SharesColumns(old->rect,q.rect)||q.rect.y+q.rect.h>old->rect.y)continue;
                const int bottom=q.rect.y+q.rect.h;
                if(bottom<oldFloor)continue;
                if(bottom>oldFloor){oldFloor=bottom;released=false;}
                const auto* now=Find(l,q.id);
                released|=!now||!SharesColumns(r,now->rect)||now->rect.y+now->rect.h<bottom;
            }
            if(released&&floor<oldFloor)r.y=std::min(r.y,floor+old->rect.y-oldFloor);
        }
    }
    // _fixCollisions: descending grid order, push intersecting neighbors below
    // the proposed rectangle. Iterative stack replaces recursive moveNode;
    // monotone downward moves and explicit work cap guarantee termination.
    bool Push(Layout& l,Id root,bool rootMaySkipFixed=false)const{
        std::vector<Id> stack{root};size_t work=0;
        const size_t limit=MaxWidgets*MaxWidgets;
        while(!stack.empty()){
            if(++work>limit)return false;
            const Id id=stack.back();auto& r=At(l,id).rect;
            const Placement* hit=nullptr;
            for(const auto& p:l)if(p.id!=id&&Intersects(r,p.rect)&&(!hit||Before(*hit,p)))hit=&p;
            if(!hit){stack.pop_back();continue;}
            const Id other=hit->id;
            if(Fixed(other)){
                if((id==root&&!rootMaySkipFixed)||Fixed(id))return false;
                const int next=hit->rect.y+hit->rect.h;if(next<=r.y||next>MaxRows-r.h)return false;r.y=next;
            }else{
                if(std::find(stack.begin(),stack.end(),other)!=stack.end())return false;
                auto& q=At(l,other).rect;const int next=r.y+r.h;if(next<=q.y||next>MaxRows-q.h)return false;q.y=next;stack.push_back(other);
            }
        }
        return Valid(l,columns_);
    }
    // GridStack swap: adjacent equal-size or same-row/same-column pairs.
    // Accept only if the snapped destination matches the resulting position
    // and both rectangles remain valid in the complete layout.
    bool Swap(Layout& l,Id id,Rect wanted)const{
        const auto old=At(l,id).rect;
        for(auto p:l){if(p.id==id||Fixed(p.id)||!Intersects(wanted,p.rect)||!Touches(old,p.rect))continue;
            Rect a=old,b=p.rect;
            if(a.w==b.w&&a.h==b.h&&(a.x==b.x||a.y==b.y)){std::swap(a.x,b.x);std::swap(a.y,b.y);}
            else if(a.w==b.w&&a.x==b.x){if(a.y<b.y){b.y=a.y;a.y=b.y+b.h;}else{a.y=b.y;b.y=a.y+a.h;}}
            else if(a.h==b.h&&a.y==b.y){if(a.x<b.x){b.x=a.x;a.x=b.x+b.w;}else{a.x=b.x;b.x=a.x+a.w;}}
            else continue;
            if(a!=wanted)continue;
            Layout trial=l;At(trial,id).rect=a;At(trial,p.id).rect=b;
            if(Valid(trial,columns_)){l=std::move(trial);return true;}
        }return false;
    }
    const Cache& Source(int cols)const{
        auto it=std::find_if(caches_.begin(),caches_.end(),[&](const auto& c){return c.columns==cols;});
        if(it!=caches_.end())return *it;
        // Restore exact-width edits; otherwise derive from nearest wider
        // explicit layout (or largest available narrower layout).
        const Cache* best=nullptr;
        for(const auto& c:caches_)if(c.columns>cols&&(!best||c.columns<best->columns))best=&c;
        if(!best)for(const auto& c:caches_)if(!best||c.columns>best->columns)best=&c;
        return *best;
    }
    static Layout Project(Layout result,int from,int cols){
        std::sort(result.begin(),result.end(),Before);
        if(cols!=from)for(auto& p:result){auto& r=p.rect;r.x=(r.x*cols+from/2)/from;r.w=std::max(1,(r.w*cols+from/2)/from);}
        for(auto& p:result){auto& r=p.rect;r.w=std::clamp(r.w,1,cols);r.h=std::clamp(r.h,1,MaxRows);r.x=std::clamp(r.x,0,cols-1);r.y=std::clamp(r.y,0,MaxRows-1);}
        return result;
    }
    Layout Anchors(int cols)const{const auto& source=Source(cols);return Project(source.preferred,source.columns,cols);}
    std::optional<Layout> Footprint(int cols)const{
        const auto& source=Source(cols);if(!source.footprint)return std::nullopt;
        auto result=Project(*source.footprint,source.columns,cols);
        for(auto& p:result)p.rect=Normalize(p.rect,Policy{},cols);
        return result;
    }
    Rect Nominal(Rect r,Id id)const{Policy base;base.full=Get(id).policy.full;return Normalize(r,base,columns_);}
    bool Resolve(Layout anchors,Layout& out,bool autoPlacement=false,bool responsive=false,const Layout* footprint=nullptr)const{
        out.clear();
        // Fixed widgets first, then explicit preferred positions in row order.
        // Auto widgets are processed in caller order, not arbitrary hash order.
        std::stable_sort(anchors.begin(),anchors.end(),[&](const auto& a,const auto& b){
            if(Fixed(a.id)!=Fixed(b.id))return Fixed(a.id);
            const bool aa=autoPlacement&&Get(a.id).automatic,bb=autoPlacement&&Get(b.id).automatic;
            if(aa!=bb)return !aa;
            return aa?false:std::tie(a.rect.y,a.rect.x)<std::tie(b.rect.y,b.rect.x);
        });
        bool vacancy=false;
        for(auto p:anchors){const auto& w=Get(p.id);
            if(!w.policy.visible){if(!footprint||Find(*footprint,p.id))vacancy=true;continue;}
            const auto nominal=Nominal(p.rect,p.id);
            p.rect=Normalize(p.rect,w.policy,columns_);
            if(!vacancy){if(footprint){const auto* q=Find(*footprint,p.id);vacancy=q&&(p.rect.w<q->rect.w||p.rect.h<q->rect.h);}
                else vacancy=p.rect.w<nominal.w||p.rect.h<nominal.h;}
            if(autoPlacement&&w.automatic){auto empty=FindEmpty(out,p.rect,columns_);if(!empty)return false;p.rect=*empty;}
            else{
                // Loading branch of _fixCollisions: place below blockers.
                while(true){int bottom=p.rect.y;for(auto q:out)if(Intersects(p.rect,q.rect))bottom=std::max(bottom,q.rect.y+q.rect.h);
                    if(bottom==p.rect.y)break;
                    if((Fixed(p.id)&&!responsive)||bottom>MaxRows-p.rect.h)return false;
                    p.rect.y=bottom;
                }
            }
            out.push_back(p);
        }
        // Reapply current policy vacancies only, not global gravity. A
        // deliberate edit records its effective footprint to prevent a
        // second shrink on reopen when nominal sizes are still larger.
        if(vacancy&&!autoPlacement){
            if(footprint)Pack(out,footprint);
            else {for(auto& p:anchors)p.rect=Nominal(p.rect,p.id);Pack(out,&anchors);}
        }
        std::sort(out.begin(),out.end(),[](const auto& a,const auto& b){return a.id<b.id;});return Valid(out,columns_);
    }
    void Save(Layout anchors,std::optional<Layout> footprint=std::nullopt){auto i=std::find_if(caches_.begin(),caches_.end(),[&](const auto& c){return c.columns==columns_;});if(i==caches_.end())caches_.push_back({columns_,std::move(anchors),std::move(footprint)});else {i->preferred=std::move(anchors);i->footprint=std::move(footprint);}}
public:
    int Columns()const{return columns_;}
    const Layout& Committed()const{return layout_;}
    const Layout* PreviewLayout()const{return drag_&&drag_->preview?&*drag_->preview:nullptr;}
    Layout Preferred()const{return caches_.empty()?Layout{}:Anchors(columns_);}
    const std::vector<Widget>& Widgets()const{return widgets_;}
    const std::vector<Cache>& PreferredLayouts()const{return caches_;}
    bool Active()const{return drag_.has_value();}
    bool Reset(int cols,std::vector<Widget> widgets){
        if(drag_||cols<1||cols>MaxColumns||widgets.size()>MaxWidgets)return false;
        Core next;next.columns_=cols;next.widgets_=std::move(widgets);Layout anchors;
        for(auto& w:next.widgets_){if(!ValidPolicy(w.policy)||Find(anchors,w.id))return false;
            Policy base;w.preferred=Normalize(w.preferred,base,cols);anchors.push_back({w.id,w.preferred});}
        if(!next.Resolve(anchors,next.layout_,true))return false;
        for(auto& p:anchors)if(auto q=Find(next.layout_,p.id);q&&next.Get(p.id).automatic){p.rect.x=q->rect.x;p.rect.y=q->rect.y;}
        // Automatic anchors were just chosen against actual visible geometry;
        // their reference is that geometry, not their nominal input span.
        // Explicit anchors retain nominal support (including hidden cards).
        // Qualify the initial projection using exactly the same reference as
        // a later Restore, so initial policy compaction is applied only once.
        const bool dynamic=std::any_of(next.widgets_.begin(),next.widgets_.end(),[](const auto& w){const auto& p=w.policy;
            return !p.visible||p.full||p.contentH||p.minW!=1||p.maxW!=MaxColumns||p.minH!=1||p.maxH!=MaxRows;});
        std::optional<Layout> footprint;
        if(dynamic){
            Layout reference;
            for(auto p:anchors){if(next.Get(p.id).automatic){if(auto q=Find(next.layout_,p.id))reference.push_back(*q);}
                else {p.rect=next.Nominal(p.rect,p.id);reference.push_back(p);}}
            footprint=std::move(reference);
            if(!next.Resolve(Project(anchors,cols,cols),next.layout_,false,true,&*footprint))return false;
        }
        next.Save(std::move(anchors),std::move(footprint));*this=std::move(next);return true;
    }
    bool Restore(int cols,std::vector<Widget> widgets,std::vector<Cache> preferred){
        if(drag_)return false;
        if(preferred.empty())return Reset(cols,std::move(widgets));
        if(cols<1||cols>MaxColumns||widgets.size()>MaxWidgets||preferred.size()>static_cast<size_t>(MaxColumns))return false;
        Core next;next.columns_=cols;next.widgets_=std::move(widgets);
        for(size_t i=0;i<next.widgets_.size();++i){const auto& w=next.widgets_[i];if(!ValidPolicy(w.policy))return false;
            for(size_t j=0;j<i;++j)if(w.id==next.widgets_[j].id)return false;}
        for(auto& c:preferred){if(c.columns<1||c.columns>MaxColumns||c.preferred.size()!=next.widgets_.size()||std::any_of(next.caches_.begin(),next.caches_.end(),[&](const auto& old){return c.columns==old.columns;}))return false;
            for(const auto& w:next.widgets_){if(std::count_if(c.preferred.begin(),c.preferred.end(),[&](const auto& p){return p.id==w.id;})!=1)return false;}
            for(auto& p:c.preferred)if(!ValidAnchor(p.rect,c.columns))return false;
            if(c.footprint){if(c.footprint->size()>c.preferred.size())return false;
                for(size_t j=0;j<c.footprint->size();++j){const auto& p=(*c.footprint)[j];if(!InBounds(p.rect,c.columns)||!Find(c.preferred,p.id))return false;
                    for(size_t k=0;k<j;++k)if((*c.footprint)[k].id==p.id)return false;}}
            // Initial support references may overlap when nominal explicit
            // rectangles and effective automatic placement differ. They are
            // never accepted render geometry; Resolve validates the result.
            next.caches_.push_back(std::move(c));
        }
        const auto footprint=next.Footprint(cols);
        if(!next.Resolve(next.Anchors(cols),next.layout_,false,true,footprint?&*footprint:nullptr))return false;
        *this=std::move(next);return true;
    }
    bool SetColumns(int cols){
        if(drag_||cols<1||cols>MaxColumns)return false;
        if(cols==columns_)return true;
        if(caches_.empty()){columns_=cols;return true;}
        const int old=columns_;auto anchors=Anchors(cols);columns_=cols;Layout next;
        const auto footprint=Footprint(cols);
        if(!Resolve(std::move(anchors),next,false,true,footprint?&*footprint:nullptr)){columns_=old;return false;}layout_=std::move(next);temporaryPack_=false;return true;
    }
    bool SetPolicy(Id id,Policy policy){
        if(drag_||!ValidPolicy(policy))return false;
        auto i=std::find_if(widgets_.begin(),widgets_.end(),[&](const auto& w){return w.id==id;});if(i==widgets_.end())return false;
        const auto old=i->policy;if(old==policy)return true;
        const auto prior=Find(layout_,id);i->policy=policy;
        if(!prior&&!policy.visible)return true;
        if(prior&&policy.visible&&Normalize(prior->rect,policy,columns_)==prior->rect&&
            old.minW==policy.minW&&old.maxW==policy.maxW&&old.minH==policy.minH&&old.maxH==policy.maxH&&old.contentH==policy.contentH&&old.full==policy.full)return true;
        // Canonical policy projection is independent of the order in which
        // measurements arrive. Preserve explicitly temporary Pack/remove
        // arrangements until the next responsive transition or edit.
        if(!temporaryPack_){
            Layout resolved;const auto footprint=Footprint(columns_);
            if(!Resolve(Anchors(columns_),resolved,false,true,footprint?&*footprint:nullptr)){i->policy=old;return false;}
            for(const auto& p:layout_)if(Fixed(p.id)){
                const auto* q=Find(resolved,p.id);
                if(p.id!=id){if(!q||q->rect!=p.rect){i->policy=old;return false;}}
                else if(policy.visible){const auto expected=Normalize(p.rect,policy,columns_);if(!q||q->rect.x!=expected.x||q->rect.y!=expected.y){i->policy=old;return false;}}
            }
            layout_=std::move(resolved);return true;
        }
        Layout next=layout_;
        if(!policy.visible){
            next.erase(std::remove_if(next.begin(),next.end(),[&](const auto& v){return v.id==id;}),next.end());
            if(prior)Pack(next,&layout_);
        }else{
            const auto anchors=Anchors(columns_);auto wanted=Find(anchors,id)->rect;
            if(prior){wanted.x=prior->rect.x;wanted.y=prior->rect.y;}
            wanted=Normalize(wanted,policy,columns_);
            if(prior)At(next,id).rect=wanted;else next.push_back({id,wanted});
            if(!Push(next,id,true)){i->policy=old;return false;}
            if(prior&&(wanted.h<prior->rect.h||wanted.w<prior->rect.w))Pack(next,&layout_,id);
            std::sort(next.begin(),next.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        }
        layout_=std::move(next);return true;
    }
    bool Add(Widget widget){
        if(drag_||widgets_.size()>=MaxWidgets||!ValidPolicy(widget.policy)||std::any_of(widgets_.begin(),widgets_.end(),[&](const auto& w){return w.id==widget.id;}))return false;
        Core next=*this;Policy base;
        widget.preferred=Normalize(widget.preferred,base,columns_);
        auto anchor=widget.preferred;
        next.widgets_.push_back(widget);
        if(widget.policy.visible){
            auto resolved=Normalize(anchor,widget.policy,columns_);
            if(widget.automatic){auto empty=FindEmpty(next.layout_,resolved,columns_);if(!empty)return false;resolved=*empty;anchor.x=resolved.x;anchor.y=resolved.y;}
            next.layout_.push_back({widget.id,resolved});
            if(!next.Push(next.layout_,widget.id,true))return false;
            std::sort(next.layout_.begin(),next.layout_.end(),[](const auto& a,const auto& b){return a.id<b.id;});
        }
        if(next.caches_.empty())next.Save({{widget.id,anchor}},next.layout_);
        else{
            auto current=Preferred();current.push_back({widget.id,anchor});
            for(auto p:next.layout_){auto& r=At(current,p.id).rect;r.x=p.rect.x;r.y=p.rect.y;}
            for(auto& c:next.caches_){if(c.columns==columns_)continue;Rect r=anchor;r.x=(r.x*c.columns+columns_/2)/columns_;r.w=std::max(1,(r.w*c.columns+columns_/2)/columns_);r=Normalize(r,base,c.columns);c.preferred.push_back({widget.id,r});}
            next.Save(std::move(current),next.layout_);
        }
        next.temporaryPack_=false;*this=std::move(next);return true;
    }
    bool Remove(Id id){
        if(drag_)return false;
        auto i=std::find_if(widgets_.begin(),widgets_.end(),[&](const auto& w){return w.id==id;});if(i==widgets_.end())return false;
        const auto before=layout_;
        widgets_.erase(i);for(auto& c:caches_){c.preferred.erase(std::remove_if(c.preferred.begin(),c.preferred.end(),[&](const auto& v){return v.id==id;}),c.preferred.end());if(c.footprint)c.footprint->erase(std::remove_if(c.footprint->begin(),c.footprint->end(),[&](const auto& v){return v.id==id;}),c.footprint->end());}
        layout_.erase(std::remove_if(layout_.begin(),layout_.end(),[&](const auto& v){return v.id==id;}),layout_.end());if(Find(before,id)){Pack(layout_,&before);temporaryPack_=true;}return true;
    }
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
    bool Preview(Rect wanted,std::optional<int> contentHeight=std::nullopt){
        if(!drag_)return false;
        auto& d=*drag_;const auto old=Find(layout_,d.id)->rect;auto p=Get(d.id).policy;
        const auto reject=[&]{d.preview.reset();d.last.reset();d.contentHeight.reset();return false;};
        if(contentHeight){
            if(d.operation!=Operation::Resize||*contentHeight<1||*contentHeight>MaxRows)return reject();
            p.contentH=*contentHeight;
        }
        if(d.operation==Operation::Move){wanted.w=old.w;wanted.h=old.h;}
        if(p.noMove&&(wanted.x!=old.x||wanted.y!=old.y))return reject();
        wanted=d.operation==Operation::Resize?NormalizeResize(wanted,p,columns_):Normalize(wanted,p,columns_);
        if(p.noMove&&(wanted.x!=old.x||wanted.y!=old.y))return reject();
        if(d.last&&*d.last==wanted&&d.contentHeight==contentHeight)return d.preview.has_value();
        d.last=wanted;d.contentHeight=contentHeight;d.preview.reset();
        Layout trial=layout_;
        if(wanted!=old&&!(d.operation==Operation::Move&&Swap(trial,d.id,wanted))){At(trial,d.id).rect=wanted;if(!Push(trial,d.id))return false;}
        if(d.operation==Operation::Resize&&(wanted.w<old.w||wanted.h<old.h))Pack(trial,&layout_,d.id);
        d.preview=std::move(trial);return true;
    }
    bool Commit(){
        if(!drag_||!drag_->preview)return false;
        auto next=std::move(*drag_->preview);const auto changes=Changes(layout_,next);
        if(drag_->contentHeight){
            auto i=std::find_if(widgets_.begin(),widgets_.end(),[&](const auto& w){return w.id==drag_->id;});
            i->policy.contentH=*drag_->contentHeight;
        }
        if(!changes.empty()){
            auto anchors=Anchors(columns_);
            // Deliberate edit accepts the displayed arrangement at this width.
            // Preserve nominal spans and hidden anchors; never write other widths.
            for(auto p:next){auto& r=At(anchors,p.id).rect;r.x=p.rect.x;r.y=p.rect.y;
                if(p.id==drag_->id&&drag_->operation==Operation::Resize){const auto& policy=Get(p.id).policy;if(!policy.full)r.w=p.rect.w;if(!policy.contentH)r.h=p.rect.h;}

            }
            Save(std::move(anchors),next);layout_=std::move(next);temporaryPack_=false;
        }
        drag_.reset();return true;
    }
    void Cancel(){drag_.reset();}
};
}
