#pragma once
// Bounded, secret-free lifecycle diagnostics. Never invoke a host callback
// on a repository thread or while a connection/transaction is owned.
#include <array>
#include <atomic>
#include <chrono>
#include <exception>
#include <filesystem>
#include <mutex>

namespace AlterEgo::Database::Timing {
using Clock=std::chrono::steady_clock;
struct Event {const char* owner=nullptr;const char* phase=nullptr;long long microseconds=0;bool success=false;};
struct Batch {std::array<Event,128> events{};size_t count=0,dropped=0;};
inline std::mutex mutex;
inline Batch pending;
inline std::atomic<bool> available{false};
inline thread_local const char* currentOwner=nullptr;
inline thread_local bool reopening=false;
inline const char* Owner(const std::filesystem::path& path){
    const auto name=path.filename();
    if(name=="accounts.db")return "Accounts";
    if(name=="settings.db")return "Settings";
    if(name=="library.db")return "Library";
    if(name=="public_anet.db")return "ArenaNet";
    if(name=="public_wiki.db")return "Wiki";
    if(name=="private.db")return "Private";
    if(name=="market.db")return "Market";
    if(name=="artwork.db")return "Artwork";
    return nullptr;
}
inline void Record(Event event) noexcept {
    if(!event.owner)return;
    try{
        std::lock_guard<std::mutex> lock(mutex);
        if(pending.count<pending.events.size())pending.events[pending.count++]=event;
        else ++pending.dropped;
        available.store(true,std::memory_order_release);
    }catch(...){} // Diagnostics must never change database behavior.
}
inline Batch Drain(bool wait=true){
    if(!available.load(std::memory_order_acquire))return {};
    std::unique_lock<std::mutex> lock(mutex,std::defer_lock);
    if(wait)lock.lock();else if(!lock.try_lock())return {};
    auto out=pending;pending={};available.store(false,std::memory_order_release);return out;
}
// Opt-in attribution for the already synchronous private persistence paths.
// Ordinary repository commands keep their existing startup-only timing.
inline thread_local bool persistenceTrace=false;
class PersistenceTrace {
    bool prior_;
public:
    explicit PersistenceTrace(bool enable=true) noexcept:prior_(persistenceTrace){persistenceTrace=enable;}
    ~PersistenceTrace(){persistenceTrace=prior_;}
    PersistenceTrace(const PersistenceTrace&)=delete;
};
// Measure only a traced lock. Publish the wait and hold samples after
// releasing it; diagnostics never invoke host code under the data lock.
template<class Mutex> class TimedLock {
    std::unique_lock<Mutex> lock_;
    const char* owner_;
    const char* wait_;
    const char* hold_;
    Clock::time_point began_{},acquired_{};
public:
    TimedLock(Mutex& mutex,const char* owner,const char* wait,const char* hold)
        :lock_(mutex,std::defer_lock),owner_(persistenceTrace?owner:nullptr),wait_(wait),hold_(hold){
        if(owner_)began_=Clock::now();
        lock_.lock();
        if(owner_)acquired_=Clock::now();
    }
    ~TimedLock(){
        if(!owner_)return;
        const auto ended=Clock::now();
        lock_.unlock();
        Record({owner_,wait_,std::chrono::duration_cast<std::chrono::microseconds>(acquired_-began_).count(),true});
        Record({owner_,hold_,std::chrono::duration_cast<std::chrono::microseconds>(ended-acquired_).count(),true});
    }
    TimedLock(const TimedLock&)=delete;
};
class Context {
    const char* prior_;bool priorReopening_;
public:
    explicit Context(const char* owner,bool reopen=false) noexcept:prior_(currentOwner),priorReopening_(reopening){currentOwner=owner;reopening=reopen;}
    ~Context(){currentOwner=prior_;reopening=priorReopening_;}
    Context(const Context&)=delete;
};
class Span {
    const char* owner_;const char* phase_;Clock::time_point start_;int exceptions_;
public:
    explicit Span(const char* phase,const char* owner=currentOwner) noexcept
        :owner_(owner),phase_(phase),start_(owner?Clock::now():Clock::time_point{}),exceptions_(std::uncaught_exceptions()){}
    ~Span(){if(owner_)Record({owner_,phase_,std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-start_).count(),std::uncaught_exceptions()==exceptions_});}
    Span(const Span&)=delete;
};
}
