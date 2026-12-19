#pragma once
#include <condition_variable>
#include <mutex>
#include <type_traits>
#ifdef _WIN32
#include <windows.h>
#endif

namespace AlterEgo::Callbacks {
// Tracks locally admitted callback bodies. Never hold the gate mutex while
// running external code. Host deregistration must still prevent invocation
// of the DLL's code after it has been unloaded.
class Gate {
#ifdef _WIN32
    // Windows SRW locks and condition variables require no destruction.
    // The closed gate stays address-stable until module unmapping, including
    // callbacks which reach the gate late during deregistration.
    struct Mutex {
        SRWLOCK native=SRWLOCK_INIT;
        void lock() noexcept {AcquireSRWLockExclusive(&native);}
        void unlock() noexcept {ReleaseSRWLockExclusive(&native);}
    };
    Mutex mutex_;
    CONDITION_VARIABLE drained_=CONDITION_VARIABLE_INIT;
    void NotifyDrained() noexcept {WakeAllConditionVariable(&drained_);}
#else
    using Mutex=std::mutex;
    Mutex mutex_;
    std::condition_variable drained_;
    void NotifyDrained() noexcept {drained_.notify_all();}
#endif
    bool open_ = false;
    unsigned active_ = 0;
public:
    void Open() {
        std::lock_guard<Mutex> lock(mutex_);
        // Reopening a retired session before its admitted callbacks drain
        // would mix two lifetimes. Only the lifecycle owner may reopen.
        if (active_ == 0) open_ = true;
    }
    void Close() {
        std::lock_guard<Mutex> lock(mutex_);
        open_ = false;
    }
    void Drain() {
        std::unique_lock<Mutex> lock(mutex_);
#ifdef _WIN32
        while(active_!=0)SleepConditionVariableSRW(&drained_,&mutex_.native,INFINITE,0);
#else
        drained_.wait(lock, [&] { return active_ == 0; });
#endif
    }
    class Lease {
        Gate* gate_ = nullptr;
    public:
        explicit Lease(Gate& gate) {
            std::lock_guard<Mutex> lock(gate.mutex_);
            if (gate.open_) {
                ++gate.active_;
                gate_ = &gate;
            }
        }
        Lease(const Lease&) = delete;
        Lease& operator=(const Lease&) = delete;
        ~Lease() {
            if (!gate_) return;
            std::lock_guard<Mutex> lock(gate_->mutex_);
            if (--gate_->active_ == 0) gate_->NotifyDrained();
        }
        explicit operator bool() const { return gate_ != nullptr; }
    };
};
#ifdef _WIN32
static_assert(std::is_trivially_destructible_v<Gate>,"Callback gate must not tear down at process exit");
#endif
inline Gate& Runtime() { static Gate gate; return gate; }
}
