#pragma once
#include "RepositoryTiming.h"
#include <condition_variable>
#include <deque>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>

namespace AlterEgo::Database {
// A repository command must never synchronously enter another owner (or
// re-enter itself). Reject before acquiring any caller-side owner/gate lock.
inline thread_local bool InRepositoryCommand=false;
inline void RequireOutsideRepository(){
    if(InRepositoryCommand)throw std::logic_error("Synchronous repository re-entry is forbidden");
}
class RepositoryCommandScope {
public:
    RepositoryCommandScope(){RequireOutsideRepository();InRepositoryCommand=true;}
    ~RepositoryCommandScope(){InRepositoryCommand=false;}
    RepositoryCommandScope(const RepositoryCommandScope&)=delete;
    RepositoryCommandScope& operator=(const RepositoryCommandScope&)=delete;
};
// Persistent thread-affine resource owner. Unlike the one-shot Background
// worker group, the resource lives on this dedicated thread across commands.
// Commands may only do repository work, never call hosts or another owner.
// Lifecycle owner stops admission and joins before shared state is destroyed.
template<class Resource> class RepositoryWorker {
    using State=std::unique_ptr<Resource>;
    using Command=std::function<void(State&)>;
    // One completion type for every command/result. The typed result is
    // constructed in caller-owned storage before the synchronous signal.
    struct Pending {
        Command invoke;
        std::promise<void> done;
        bool trace=false;
        explicit Pending(Command fn,bool traced):invoke(std::move(fn)),trace(traced){}
    };
    std::mutex mutex_;
    std::condition_variable ready_;
    std::deque<std::shared_ptr<Pending>> commands_;
    bool stopping_=false;
    const char* timingOwner_;
    std::thread thread_;
    void Run(){
        State resource;
        bool first=true,previousOpenAttemptFailed=false,hadResource=false;
        for(;;){
            std::shared_ptr<Pending> command;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                ready_.wait(lock,[&]{return stopping_||!commands_.empty();});
                if(commands_.empty()&&stopping_)break;
                command=std::move(commands_.front());commands_.pop_front();
            }
            // First command may deliberately leave the database unopened (Market).
            // A missing resource after a failed/retired connection is separately timed.
            const bool missing=!resource;
            const bool reopen=missing&&(hadResource||previousOpenAttemptFailed);
            const char* phase=first?"first repository command":
                missing?(reopen?"repository command after connection retirement":"repository command with deferred connection"):nullptr;
            first=false;
            try{
                RepositoryCommandScope scope;
                Timing::Context context(phase?timingOwner_:nullptr,reopen);
                Timing::Span span(phase,phase?timingOwner_:nullptr);
                Timing::Span persistence("persistence repository execution",command->trace?timingOwner_:nullptr);
                command->invoke(resource);
                hadResource=hadResource||bool(resource);
                previousOpenAttemptFailed=false;
            }catch(...){
                if(missing&&!resource)previousOpenAttemptFailed=true;
                command->done.set_exception(std::current_exception());continue;
            }
            command->done.set_value();
        }
        // Resource and its SQLite connection are destroyed on their owner.
    }
    // Caller's callable/result storage remains alive until completion.
    // Keep queue admission, completion and exception transport identical
    // for void and every owned return type.
    void Submit(Command fn){
        RequireOutsideRepository();
        const bool trace=Timing::persistenceTrace;
        Timing::Span persistence("persistence caller round trip",trace?timingOwner_:nullptr);
        auto command=std::make_shared<Pending>(std::move(fn),trace);
        auto future=command->done.get_future();
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if(stopping_)throw std::runtime_error("Repository owner is stopping");
            commands_.push_back(std::move(command));
        }
        ready_.notify_one();
        future.get();
    }
public:
    explicit RepositoryWorker(const char* timingOwner=nullptr):timingOwner_(timingOwner) {
        Timing::Span span("repository worker establishment",timingOwner_);
        thread_=std::thread([this]{Run();});
    }
    RepositoryWorker(const RepositoryWorker&)=delete;
    RepositoryWorker& operator=(const RepositoryWorker&)=delete;
    ~RepositoryWorker(){
        {std::lock_guard<std::mutex> lock(mutex_);stopping_=true;}
        ready_.notify_one();thread_.join();
    }
#ifdef AE_LIFECYCLE_TESTING
    // Test-only observation of actual queued repository work.
    std::size_t PendingCountForTest(){std::lock_guard<std::mutex> lock(mutex_);return commands_.size();}
#endif
    template<class Fn> auto Call(Fn fn)->std::invoke_result_t<Fn,State&>{
        using R=std::invoke_result_t<Fn,State&>;
        static_assert(!std::is_reference_v<R> && !std::is_pointer_v<R>,
                      "Repository commands return owned values");
        if constexpr(std::is_void_v<R>){
            Submit([&fn](State& resource){std::invoke(fn,resource);});
        }else{
            std::optional<R> result;
            Submit([&](State& resource){result.emplace(std::invoke(fn,resource));});
            return std::move(*result);
        }
    }
};
} // namespace AlterEgo::Database
