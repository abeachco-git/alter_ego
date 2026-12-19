#pragma once
#include "RuntimeLifetime.h"
#include <atomic>
#include <chrono>
#include <cstddef>
#include <condition_variable>
#include <list>
#include <future>
#include <mutex>
#include <thread>
#include <utility>

namespace AlterEgo::Background {

// Owner-thread lifecycle: Open on addon load, RequestStop before deregistration,
// JoinAll before destroying any worker-accessible state. Never join from a job.
struct Cancelled {};
// A failed/finished operation may record retry state; an abandoned operation
// must not do so. Finalization runs at most once, and is safe during unwinding.
template<class Stop,class Record> class CompletedAttempt {
    Stop stop_;Record record_;bool armed_=true;
public:
    CompletedAttempt(Stop stop,Record record):stop_(std::move(stop)),record_(std::move(record)){}
    CompletedAttempt(const CompletedAttempt&)=delete;
    CompletedAttempt& operator=(const CompletedAttempt&)=delete;
    ~CompletedAttempt(){Finish();}
    void Dismiss() noexcept {armed_=false;}
    void Finish() noexcept {
        if(!armed_)return;
        armed_=false;
        try{if(!stop_())record_();}catch(...){}
    }
};
// Idle queues have no deadline. Admission and shutdown mutate the predicate
// under the same queue mutex and notify; pacing waits remain timed separately.
template<class Signal,class Lock,class Stop,class Work>
bool WaitForQueue(Signal& signal,Lock& lock,Stop stop,Work work){
    signal.wait(lock,[&]{return stop()||work();});
    return !stop();
}

class WorkerGroup {
    struct Entry {
        std::future<void> exited;
        std::thread thread;
    };
    std::mutex mutex_;
    std::list<Entry> jobs_;
    std::condition_variable joined_,stopSignal_;
    bool joining_=false;
    std::atomic<bool> stopping_{true};
    std::atomic<std::size_t> active_{0}, failures_{0};

    std::size_t ReapLocked() {
        std::size_t reclaimed=0;
        for (auto it = jobs_.begin(); it != jobs_.end();) {
            // Thread-exit readiness (including thread-local destruction), not
            // merely the end of the job body. Never wait for running work.
            if (!it->exited.valid() ||
                it->exited.wait_for(std::chrono::seconds(0))!=std::future_status::ready) {
                ++it; continue;
            }
            it->thread.join();
            it = jobs_.erase(it);
            ++reclaimed;
        }
        return reclaimed;
    }
public:
    bool Open() {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!stopping_ || joining_ || !jobs_.empty() || active_.load() != 0) return false;
        stopping_ = false;
        return true;
    }
    // Owner calls on existing bounded maintenance cadence. Same registry
    // lock as launch/shutdown; a joining registry owns its detached nodes.
    std::size_t ReapCompleted() {
        std::lock_guard<std::mutex> lock(mutex_);
        return stopping_||joining_?0:ReapLocked();
    }
    std::size_t RetainedCount() {
        std::lock_guard<std::mutex> lock(mutex_);
        return jobs_.size();
    }
    bool Stopping() const noexcept { return stopping_.load(); }
    std::size_t ActiveCount() const noexcept { return active_.load(); }
    std::size_t FailureCount() const noexcept { return failures_.load(); }
    void Checkpoint() const { if (Stopping()) throw Cancelled{}; }
    void RequestStop() {
        {std::lock_guard<std::mutex> lock(mutex_);stopping_=true;}
        stopSignal_.notify_all();
    }
    // Interrupt only local delays; the current WinINet call still owns its handles.
    template<class Rep,class Period>
    bool WaitFor(const std::chrono::duration<Rep,Period>& duration){
        std::unique_lock<std::mutex> lock(mutex_);
        return !stopSignal_.wait_for(lock,duration,[&]{return stopping_.load();});
    }
    template<class Job, class Failure>
    bool Launch(Job job, Failure failure) {
        // Failure runs without the registry lock, including rejection and
        // thread-creation failure. Domain owners restore their busy markers.
        try {
            std::lock_guard<std::mutex> lock(mutex_);
            if (!stopping_) {
                ReapLocked();
                jobs_.emplace_back();
                auto* entry = &jobs_.back();
                ++active_;
                try {
                    std::promise<void> exited;
                    entry->exited=exited.get_future();
                    entry->thread = std::thread([this, job = std::move(job), failure, exited=std::move(exited)]() mutable {
                        try { job(); }
                        catch (const Cancelled&) {
                            try { failure(); } catch (...) { ++failures_; }
                        }
                        catch (...) {
                            ++failures_;
                            try { failure(); } catch (...) { ++failures_; }
                        }
                        --active_;
                        exited.set_value_at_thread_exit();
                    });
                    return true;
                } catch (...) {
                    --active_;
                    jobs_.pop_back();
                    throw;
                }
            }
        } catch (...) { ++failures_; }
        try { failure(); } catch (...) { ++failures_; }
        return false;
    }
    template<class Job>
    bool Launch(Job job) { return Launch(std::move(job), [] {}); }

    // Only the lifecycle owner calls this, without any domain locks. Moving
    // nodes preserves references held by executing workers.
    void JoinAll() {
        std::list<Entry> joining;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            stopping_ = true;
            if(joining_){joined_.wait(lock,[&]{return !joining_;});return;}
            joining_=true;
            joining.splice(joining.end(), jobs_);
        }
        stopSignal_.notify_all();
        for (auto& entry : joining) entry.thread.join();
        {
            std::lock_guard<std::mutex> lock(mutex_);
            joining_=false;
        }
        joined_.notify_all();
    }
};

inline WorkerGroup& Workers() {
    return AlterEgo::Runtime::Get<&Workers>();
}
inline void Checkpoint() { Workers().Checkpoint(); }
template<class Rep,class Period>
inline void Pause(const std::chrono::duration<Rep,Period>& duration){if(!Workers().WaitFor(duration))throw Cancelled{};}

} // namespace AlterEgo::Background
