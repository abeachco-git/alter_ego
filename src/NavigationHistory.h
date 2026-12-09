#pragma once
#include <vector>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace AlterEgo::Navigation {
inline const char* MoveUnavailableReason(bool restoring,bool blocked,bool hasHistory,int direction){
    if(restoring)return "Navigation restoration is in progress.";
    if(blocked)return "Finish or cancel the current edit/dialog first.";
    if(!hasHistory)return direction<0?"No previous navigation history.":"No subsequent navigation history.";
    return nullptr;
}
// Render-thread visit lifetime, independent of retained navigation selection.
// Observe only actual rendered pages; EndFrame also runs on hidden/early returns.
class VisiblePageVisit {
    int page_=-1;
    uint64_t generation_=0;
    bool rendered_=false;
public:
    bool Observe(int page){
        rendered_=true;
        if(page_==page)return false;
        page_=page;++generation_;return true;
    }
    uint64_t Generation()const{return generation_;}
    int Page()const noexcept{return page_;}
    void EndFrame(bool visible=true){
        if(!visible||!rendered_)page_=-1;
        rendered_=false;
    }
};
template<class State> class History {
    std::vector<State> entries_;
    std::size_t cursor_=0;
    static constexpr std::size_t Limit=64;
public:
    bool Empty() const {return entries_.empty();}
    const State* Current() const {return Empty()?nullptr:&entries_[cursor_];}
    bool CanMove(int direction) const {
        return !Empty()&&(direction<0?cursor_>0:direction>0&&cursor_+1<entries_.size());
    }
    void Observe(State state,bool deliberate) {
        if(Empty()){entries_.push_back(std::move(state));return;}
        if(!deliberate||entries_[cursor_].SameDestination(state)) {
            entries_[cursor_]=std::move(state);return;
        }
        entries_.erase(entries_.begin()+cursor_+1,entries_.end());
        entries_.push_back(std::move(state));
        if(entries_.size()>Limit)entries_.erase(entries_.begin());
        cursor_=entries_.size()-1;
    }
    const State* Move(int direction) {
        if(!CanMove(direction))return nullptr;
        if(direction<0)--cursor_;else ++cursor_;
        return Current();
    }
    void Clear(){entries_.clear();cursor_=0;}
};
}
