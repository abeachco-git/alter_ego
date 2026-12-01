#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>
namespace AlterEgo::Cache {
// Request-start watermark shared by public and private observations.
inline int64_t ObservationTime(){
    static std::atomic<int64_t> last{0};
    const auto wall=std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    auto previous=last.load(std::memory_order_relaxed);
    for(;;){
        const int64_t next=wall>previous?wall:previous+1;
        if(last.compare_exchange_weak(previous,next,std::memory_order_relaxed))return next;
    }
}
}
