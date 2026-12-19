#pragma once
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <iterator>
#include <mutex>
#include <optional>
#include <utility>
#include <vector>
namespace AlterEgo::ArtworkScheduling {
// Local work is never paced by remote transport. Each owner has a single
// serial remote lane and an independently waiting local lane.
inline constexpr std::size_t LocalBatch=64,IconFrame=16,PreviewFrame=4,CurrencyFrame=8;
inline constexpr auto IconDelay=std::chrono::milliseconds(100);
inline constexpr auto WikiDelay=std::chrono::milliseconds(500);
inline constexpr auto HostPending=std::chrono::seconds(15);
inline constexpr auto IconFrameTime=std::chrono::milliseconds(2);
inline constexpr auto WikiFrameTime=std::chrono::milliseconds(1);
inline constexpr unsigned UrgentBurst=8;
// Urgent work normally leads. After a bounded urgent burst admit the oldest
// queued request so continuously visible work cannot indefinitely starve it.
template<class T> T PopFair(std::vector<T>& queue,unsigned& urgent){
    auto next=queue.begin();
    if(urgent>=UrgentBurst){
        next=std::min_element(queue.begin(),queue.end(),[](const auto& a,const auto& b){return a.order<b.order;});
        urgent=0;
    }else if(next->priority)++urgent;
    else urgent=0;
    T item=std::move(*next);queue.erase(next);return item;
}
// The owner mutex still protects all entries and their identity/order checks.
// The pending hint is updated only under that same lock; a publication racing
// an empty observation is eligible on the next frame, just as before.
template<class T> class ReadyQueue {
    std::vector<T> entries_;
    std::atomic<bool> pending_{false};
public:
    bool Pending() const noexcept {return pending_.load(std::memory_order_acquire);}
    // All other operations require the existing owner mutex.
    bool empty() const noexcept {return entries_.empty();}
    std::size_t size() const noexcept {return entries_.size();}
    auto begin() const {return entries_.cbegin();}
    auto end() const {return entries_.cend();}
    template<class... Args> void emplace_back(Args&&... args){
        entries_.emplace_back(std::forward<Args>(args)...);
        pending_.store(true,std::memory_order_release);
    }
    void push_back(T value){emplace_back(std::move(value));}
    void clear(){entries_.clear();pending_.store(false,std::memory_order_release);}
    void PopFront(std::optional<T>& entry){
        if(entries_.empty())return;
        entry.emplace(std::move(entries_.front()));entries_.erase(entries_.begin());
        if(entries_.empty())pending_.store(false,std::memory_order_release);
    }
};
// Time is checked between host calls; one host call cannot be interrupted.
// The count cap still applies when host calls complete very quickly.
template<class T,class Mutex,class Stop,class Publish,class Now>
std::size_t PublishFrame(ReadyQueue<T>& queue,Mutex& mutex,std::size_t limit,
    std::chrono::milliseconds budget,Stop stop,Publish publish,Now now){
    if(!queue.Pending())return 0;
    const auto start=now();
    std::size_t count=0;
    while(count<limit&&!stop()&&queue.Pending()&&(count==0||now()-start<budget)){
        std::optional<T> entry;
        {
            std::lock_guard<Mutex> lock(mutex);
            queue.PopFront(entry);
        }
        if(!entry)break;
        publish(*entry);++count;
    }
    return count;
}
// Caller holds its queue lock. Preserve visible-request promotion without
// duplicating the queued request or losing its updated source metadata.
template<class T,class Match,class Update> bool Promote(std::vector<T>& queue,Match match,Update update,bool priority){
    auto it=std::find_if(queue.begin(),queue.end(),match);
    if(it==queue.end())return false;
    update(*it);
    if(priority)std::rotate(queue.begin(),it,it+1);
    return true;
}
template<class T> std::vector<T> Take(std::vector<T>& queue,std::size_t limit){
    const auto count=std::min(limit,queue.size());
    auto end=queue.begin()+count;
    std::vector<T> result(std::make_move_iterator(queue.begin()),std::make_move_iterator(end));
    queue.erase(queue.begin(),end);return result;
}
// Process at most one bounded local batch before yielding. The callback
// owns the queue lock and returns false when there is no work.
template<class Stop,class Process> void DrainLocal(Stop stop,Process process){
    for(std::size_t n=0;n<LocalBatch&&!stop();++n)if(!process())break;
}
template<class Signal,class Lock,class Stop>
bool WaitRemote(Signal& signal,Lock& lock,std::chrono::milliseconds interval,Stop stop){
    return !signal.wait_for(lock,interval,stop);
}
template<class Clock> bool PendingExpired(typename Clock::time_point start,typename Clock::time_point now){
    return now-start>=HostPending;
}
}
