#pragma once
#include <atomic>
#include <memory>
#include <thread>
#include <type_traits>

namespace AlterEgo::Runtime {
// Static storage must never own an implicit blocking destructor. Release
// explicitly after cooperative admission closure and complete quiescence.
// On host termination Windows reclaims the allocation without C++ teardown.
// Scoped local owners retain ordinary RAII.
template<class T> class Slot {
    std::atomic<T*> value_{nullptr};
    std::atomic_flag initializing_=ATOMIC_FLAG_INIT;
public:
    Slot()=default;
    Slot(const Slot&)=delete;
    Slot& operator=(const Slot&)=delete;
    T* Peek() const noexcept {return value_.load(std::memory_order_acquire);}
    T& Get(){
        if(auto* current=Peek())return *current;
        // Cold initialization only; never construct competing owners.
        while(initializing_.test_and_set(std::memory_order_acquire))
            std::this_thread::yield();
        struct Unlock {
            std::atomic_flag& flag;
            ~Unlock(){flag.clear(std::memory_order_release);}
        } unlock{initializing_};
        if(auto* current=Peek())return *current;
        auto fresh=std::make_unique<T>();
        auto* current=fresh.release();
        value_.store(current,std::memory_order_release);
        return *current;
    }
    // Lifecycle owner only; no concurrent Get/Peek or outstanding borrowers.
    void Release(){delete value_.exchange(nullptr,std::memory_order_acq_rel);}
};
template<auto Getter> using OwnerType=std::remove_reference_t<decltype(Getter())>;
template<auto Getter> inline Slot<OwnerType<Getter>> ownerSlot;
template<auto Getter> OwnerType<Getter>& Get(){
    static_assert(std::is_trivially_destructible_v<Slot<OwnerType<Getter>>>,
                  "Runtime slot must never register implicit cleanup");
    return ownerSlot<Getter>.Get();
}
template<auto Getter> void Release(){ownerSlot<Getter>.Release();}
} // namespace AlterEgo::Runtime
