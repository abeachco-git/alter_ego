#pragma once
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <iterator>
#include <vector>
namespace AlterEgo::ArtworkScheduling {
// Local work is never paced by remote transport. Each owner has a single
// serial remote lane and an independently waiting local lane.
inline constexpr std::size_t LocalBatch=64,IconFrame=16,PreviewFrame=4,CurrencyFrame=8;
inline constexpr auto IconDelay=std::chrono::milliseconds(100);
inline constexpr auto WikiDelay=std::chrono::milliseconds(500);
inline constexpr auto HostPending=std::chrono::seconds(15);
template<class T> std::vector<T> Take(std::vector<T>& queue,std::size_t limit){
    const auto count=std::min(limit,queue.size());
    auto end=queue.begin()+count;
    std::vector<T> result(std::make_move_iterator(queue.begin()),std::make_move_iterator(end));
    queue.erase(queue.begin(),end);return result;
}
template<class Clock> bool PendingExpired(typename Clock::time_point start,typename Clock::time_point now){
    return now-start>=HostPending;
}
}
