#pragma once
#include <condition_variable>
#include <deque>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>

namespace AlterEgo::Database {
// Persistent thread-affine resource owner. Unlike the one-shot Background
// worker group, the resource lives on this dedicated thread across commands.
// Commands may only do repository work, never call hosts or another owner.
// Lifecycle owner stops admission and joins before shared state is destroyed.
template<class Resource> class RepositoryWorker {
    using State=std::unique_ptr<Resource>;
    using Command=std::function<void(State&)>;
    std::mutex mutex_;
    std::condition_variable ready_;
    std::deque<Command> commands_;
    bool stopping_=false;
    std::thread thread_;
    void Run(){
        State resource;
        for(;;){
            Command command;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                ready_.wait(lock,[&]{return stopping_||!commands_.empty();});
                if(commands_.empty()&&stopping_)break;
                command=std::move(commands_.front());commands_.pop_front();
            }
            command(resource); // packaged_task captures command exceptions
        }
        // Resource and its SQLite connection are destroyed on their owner.
    }
public:
    RepositoryWorker():thread_([this]{Run();}){}
    RepositoryWorker(const RepositoryWorker&)=delete;
    RepositoryWorker& operator=(const RepositoryWorker&)=delete;
    ~RepositoryWorker(){
        {std::lock_guard<std::mutex> lock(mutex_);stopping_=true;}
        ready_.notify_one();thread_.join();
    }
    template<class Fn> auto Call(Fn fn)->std::invoke_result_t<Fn,State&>{
        using R=std::invoke_result_t<Fn,State&>;
        auto task=std::make_shared<std::packaged_task<R(State&)>>(std::move(fn));
        auto future=task->get_future();
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if(stopping_)throw std::runtime_error("Repository owner is stopping");
            commands_.emplace_back([task](State& resource){(*task)(resource);});
        }
        ready_.notify_one();
        return future.get();
    }
};
} // namespace AlterEgo::Database
