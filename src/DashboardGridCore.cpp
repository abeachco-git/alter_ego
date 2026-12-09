#include "DashboardGridCore.h"

namespace AlterEgo::DashboardGrid {
std::optional<Rect> FindEmpty(const Layout& l,Rect r,int cols){
    if(!Valid(l,cols)||r.w<1||r.w>cols||r.h<1||r.h>MaxRows)return std::nullopt;
    std::vector<int> rows{0};for(auto p:l)if(p.rect.y+p.rect.h<=MaxRows-r.h)rows.push_back(p.rect.y+p.rect.h);
    std::sort(rows.begin(),rows.end());rows.erase(std::unique(rows.begin(),rows.end()),rows.end());
    for(int y:rows)for(int x=0;x<=cols-r.w;++x){Rect box{x,y,r.w,r.h};if(std::none_of(l.begin(),l.end(),[&](const auto& p){return Intersects(box,p.rect);}))return box;}
    return std::nullopt;
}

void Core::Pack(Layout& l,const Layout* before,std::optional<Id> skip)const{
        std::vector<Placement> order=l;std::sort(order.begin(),order.end(),Before);
        for(const auto& p:order){auto& r=At(l,p.id).rect;if((skip&&p.id==*skip)||Fixed(p.id))continue;
            int floor=0;for(const auto& q:l)if(q.id!=p.id&&SharesColumns(r,q.rect)&&q.rect.y+q.rect.h<=r.y)floor=std::max(floor,q.rect.y+q.rect.h);
            if(!before){r.y=floor;continue;}
            const auto* old=Find(*before,p.id);if(!old)continue;
            int oldFloor=0;bool released=false,hiddenSupport=false;
            for(const auto& q:*before){if(q.id==p.id||!SharesColumns(old->rect,q.rect)||q.rect.y+q.rect.h>old->rect.y)continue;
                const int bottom=q.rect.y+q.rect.h;
                if(bottom<oldFloor)continue;
                if(bottom>oldFloor){oldFloor=bottom;released=false;hiddenSupport=false;}
                const auto* now=Find(l,q.id);
                hiddenSupport|=!now;
                released|=!now||!SharesColumns(r,now->rect)||now->rect.y+now->rect.h<bottom;
            }
            if(released&&floor<oldFloor){
                // Statistics can reclaim the leading gap after a hidden support;
                // ordinary grid users retain intentionally authored gaps.
                if(reclaimLeadingHiddenGap_&&hiddenSupport&&floor==0)r.y=0;
                else r.y=std::min(r.y,floor+old->rect.y-oldFloor);
            }
        }
    }

bool Core::Push(Layout& l,Id root,bool rootMaySkipFixed)const{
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

bool Core::Swap(Layout& l,Id id,Rect wanted)const{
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

const Core::Cache& Core::Source(int cols)const{
        auto it=std::find_if(caches_.begin(),caches_.end(),[&](const auto& c){return c.columns==cols;});
        if(it!=caches_.end())return *it;
        // Restore exact-width edits; otherwise derive from nearest wider
        // explicit layout (or largest available narrower layout).
        const Cache* best=nullptr;
        for(const auto& c:caches_)if(c.columns>cols&&(!best||c.columns<best->columns))best=&c;
        if(!best)for(const auto& c:caches_)if(!best||c.columns>best->columns)best=&c;
        return *best;
    }

Layout Core::Project(Layout result,int from,int cols){
        std::sort(result.begin(),result.end(),Before);
        if(cols!=from)for(auto& p:result){auto& r=p.rect;r.x=(r.x*cols+from/2)/from;r.w=std::max(1,(r.w*cols+from/2)/from);}
        for(auto& p:result){auto& r=p.rect;r.w=std::clamp(r.w,1,cols);r.h=std::clamp(r.h,1,MaxRows);r.x=std::clamp(r.x,0,cols-1);r.y=std::clamp(r.y,0,MaxRows-1);}
        return result;
    }

std::optional<Layout> Core::Footprint(int cols)const{
        const auto& source=Source(cols);if(!source.footprint)return std::nullopt;
        auto result=Project(*source.footprint,source.columns,cols);
        for(auto& p:result)p.rect=Normalize(p.rect,Policy{},cols);
        return result;
    }

bool Core::Resolve(Layout anchors,Layout& out,bool autoPlacement,bool responsive,const Layout* footprint)const{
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

void Core::Save(Layout anchors,std::optional<Layout> footprint){auto i=std::find_if(caches_.begin(),caches_.end(),[&](const auto& c){return c.columns==columns_;});if(i==caches_.end())caches_.push_back({columns_,std::move(anchors),std::move(footprint)});else {i->preferred=std::move(anchors);i->footprint=std::move(footprint);}}

bool Core::Reset(int cols,std::vector<Widget> widgets,bool reclaimLeadingHiddenGap){
        if(drag_||cols<1||cols>MaxColumns||widgets.size()>MaxWidgets)return false;
        Core next;next.reclaimLeadingHiddenGap_=reclaimLeadingHiddenGap;next.columns_=cols;next.widgets_=std::move(widgets);Layout anchors;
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

bool Core::Restore(int cols,std::vector<Widget> widgets,std::vector<Cache> preferred,bool reclaimLeadingHiddenGap){
        if(drag_)return false;
        if(preferred.empty())return Reset(cols,std::move(widgets),reclaimLeadingHiddenGap);
        if(cols<1||cols>MaxColumns||widgets.size()>MaxWidgets||preferred.size()>static_cast<size_t>(MaxColumns))return false;
        Core next;next.reclaimLeadingHiddenGap_=reclaimLeadingHiddenGap;next.columns_=cols;next.widgets_=std::move(widgets);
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

bool Core::SetColumns(int cols){
        if(drag_||cols<1||cols>MaxColumns)return false;
        if(cols==columns_)return true;
        if(caches_.empty()){columns_=cols;return true;}
        const int old=columns_;auto anchors=Anchors(cols);columns_=cols;Layout next;
        const auto footprint=Footprint(cols);
        if(!Resolve(std::move(anchors),next,false,true,footprint?&*footprint:nullptr)){columns_=old;return false;}layout_=std::move(next);temporaryPack_=false;return true;
    }

bool Core::SetPolicy(Id id,Policy policy){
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

bool Core::Add(Widget widget){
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

bool Core::Remove(Id id){
        if(drag_)return false;
        auto i=std::find_if(widgets_.begin(),widgets_.end(),[&](const auto& w){return w.id==id;});if(i==widgets_.end())return false;
        const auto before=layout_;
        widgets_.erase(i);for(auto& c:caches_){c.preferred.erase(std::remove_if(c.preferred.begin(),c.preferred.end(),[&](const auto& v){return v.id==id;}),c.preferred.end());if(c.footprint)c.footprint->erase(std::remove_if(c.footprint->begin(),c.footprint->end(),[&](const auto& v){return v.id==id;}),c.footprint->end());}
        layout_.erase(std::remove_if(layout_.begin(),layout_.end(),[&](const auto& v){return v.id==id;}),layout_.end());if(Find(before,id)){Pack(layout_,&before);temporaryPack_=true;}return true;
    }

bool Core::Preview(Rect wanted,std::optional<int> contentHeight){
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

bool Core::Commit(){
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
}
