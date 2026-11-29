#pragma once
#include <cassert>
#include <chrono>
#include <future>
#include <thread>

namespace TestSupport {
template<class Predicate>
void WaitUntil(Predicate ready) {
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while(!ready()){
        assert(std::chrono::steady_clock::now()<deadline);
        std::this_thread::yield();
    }
}
template<class Future>
void WaitReady(Future&& future) {
    assert(future.wait_for(std::chrono::seconds(5))==std::future_status::ready);
}
}
