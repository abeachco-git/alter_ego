#pragma once
#include <condition_variable>
#include <cstdint>
#include <list>
#include <mutex>
namespace AlterEgo::Live {
// Existing workers queue only around provider access, not API transport or publication.
// A render-thread action never waits or bypasses an already queued worker.
class CaptureQueue {
    std::mutex mutex_;
    std::condition_variable changed_;
    std::list<uint64_t> waiting_;
    bool active_=false;
public:
    class Lease {
        CaptureQueue* owner_=nullptr;
    public:
        Lease(CaptureQueue& q,uint64_t bit,bool wait=true){
            std::unique_lock lock(q.mutex_,std::defer_lock);
            if(!wait){
                if(!lock.try_lock()||q.active_||!q.waiting_.empty())return;
            }else{
                lock.lock();
                auto pos=q.waiting_.insert(q.waiting_.end(),bit);
                try{q.changed_.wait(lock,[&]{return !q.active_&&pos==q.waiting_.begin();});}
                catch(...){q.waiting_.erase(pos);q.changed_.notify_all();throw;}
                q.waiting_.erase(pos);
            }
            q.active_=true;owner_=&q;
        }
        Lease(const Lease&)=delete;
        Lease& operator=(const Lease&)=delete;
        explicit operator bool()const{return owner_!=nullptr;}
        ~Lease(){if(owner_){{std::lock_guard lock(owner_->mutex_);owner_->active_=false;}owner_->changed_.notify_all();}}
    };
    uint64_t WaitingMask(){std::lock_guard lock(mutex_);uint64_t mask=0;for(auto bit:waiting_)mask|=bit;return mask;}
};
struct Continuity {
    uint64_t tracked=0,demanded=0,committed=0,published=0,starved=0;
    void Add(uint64_t bit,bool demand,bool commit,bool publish,bool overdue){
        tracked|=bit;if(demand)demanded|=bit;if(commit)committed|=bit;if(publish)published|=bit;
        if(demand&&!publish&&overdue)starved|=bit;
    }
    void Merge(const Continuity& other){tracked|=other.tracked;demanded|=other.demanded;committed|=other.committed;published|=other.published;starved|=other.starved;}
    bool Missing(uint64_t bit)const{return (demanded&bit)&&!(published&bit);}
};
}
