#pragma once
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <iterator>
#include <mutex>
#include <vector>
namespace AlterEgo::ArtworkScheduling {
// Local work is never paced by remote transport. Each owner has a single
// serial remote lane and an independently waiting local lane.
inline constexpr std::size_t LocalBatch=64,IconFrame=16,PreviewFrame=4,CurrencyFrame=8;
inline constexpr auto IconDelay=std::chrono::milliseconds(100);
inline constexpr auto WikiDelay=std::chrono::milliseconds(500);
inline constexpr auto HostPending=std::chrono::seconds(15);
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
