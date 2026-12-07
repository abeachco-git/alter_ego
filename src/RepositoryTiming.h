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
inline Batch Drain(){
    if(!available.load(std::memory_order_acquire))return {};
    std::lock_guard<std::mutex> lock(mutex);
    auto out=pending;pending={};available.store(false,std::memory_order_release);return out;
}
class Context {
    const char* prior_;
public:
    explicit Context(const char* owner) noexcept:prior_(currentOwner){currentOwner=owner;}
    ~Context(){currentOwner=prior_;}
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
