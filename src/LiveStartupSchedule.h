#pragma once
#include <chrono>
namespace AlterEgo::Live {
// In-memory, per-addon-session scheduling. No persisted last-check timestamp
// and no periodic success polling. Core readiness is supplied by the host.
class StartupSchedule {
public:
    using Clock=std::chrono::steady_clock;
private:
    Clock::time_point due_{};
    bool checked_=false;
public:
    explicit StartupSchedule(Clock::time_point launch):due_(launch+std::chrono::seconds(20)){}
    bool Ready(Clock::time_point now,bool coreReady,bool prepared)const{
        return coreReady&&prepared&&!checked_&&now>=due_;
    }
    void Complete(Clock::time_point now,bool success){
        checked_=success;
        if(!success)due_=now+std::chrono::minutes(5);
    }
    bool InitialDelayElapsed(Clock::time_point now,bool coreReady,bool prepared)const{
        return coreReady&&prepared&&now>=due_;
    }
};
}
