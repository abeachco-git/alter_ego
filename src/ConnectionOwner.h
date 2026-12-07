#pragma once
#include "Database.h"
#include "RepositoryWorker.h"

namespace AlterEgo::Database {
// A runtime session owns one lazily opened, thread-affine SQLite connection.
// Offline fixtures and startup maintenance may use direct connections before
// a runtime session starts. Once started (even if startup fails), commands
// must never fall back to opening a connection on the caller's thread.
template<class Resource> class ConnectionOwner {
    using Mode=Connection::OpenMode;
    enum class State { Offline, Active, Closed };
    std::mutex mutex_;
    State state_=State::Offline;
    std::filesystem::path path_;
    std::unique_ptr<RepositoryWorker<Resource>> worker_;
    template<class Fn> static auto InvokeIdle(Resource& db,Fn& fn)->std::invoke_result_t<Fn,Resource&>{
        using R=std::invoke_result_t<Fn,Resource&>;
        db.RequireIdle();
        if constexpr(std::is_void_v<R>){fn(db);db.RequireIdle();}
        else{auto result=fn(db);db.RequireIdle();return result;}
    }
public:
    // Reserve an owner before a startup-only exclusive seed operation. The
    // offline fixture path must not create a runtime database during that gap.
    bool Reserve(){
        RequireOutsideRepository();
        std::lock_guard<std::mutex> lock(mutex_);
        if(state_==State::Active)return false;
        state_=State::Closed;return true;
    }
    bool Start(const std::filesystem::path& path){
        RequireOutsideRepository();
        std::lock_guard<std::mutex> lock(mutex_);
        if(state_==State::Active)return false;
        state_=State::Closed;
        try{
            if(path.empty())return false;
            path_=path.lexically_normal();
            worker_=std::make_unique<RepositoryWorker<Resource>>(Timing::Owner(path_));
            state_=State::Active;return true;
        }catch(...){return false;}
    }
    template<class Fn> auto Call(const std::filesystem::path& path,Mode mode,Fn fn)
        ->std::invoke_result_t<Fn,Resource&>{
        using R=std::invoke_result_t<Fn,Resource&>;
        static_assert(!std::is_reference_v<R> && !std::is_pointer_v<R>,
                      "Repository commands return owned values");
        RequireOutsideRepository();
        std::lock_guard<std::mutex> lock(mutex_);
        if(state_==State::Offline){
            RepositoryCommandScope scope;
            Resource db(path.u8string(),mode);
            return InvokeIdle(db,fn);
        }
        if(state_!=State::Active||path.lexically_normal()!=path_||mode==Mode::ReadOnly)
            throw Error(SQLITE_MISUSE,"Repository session unavailable or wrong path");
        return worker_->Call([&](auto& db)->R{
            if(!db)db=std::make_unique<Resource>(path_.u8string(),mode);
            try{Timing::Span execution("repository command body (excludes connection construction)");return InvokeIdle(*db,fn);}
            catch(...){
                // Statement/transaction locals have unwound before reset.
                // Retain committed frames and revalidate on the next command.
                db.reset();throw;
            }
        });
    }
    bool Close(){
        RequireOutsideRepository();
        std::lock_guard<std::mutex> lock(mutex_);
        state_=State::Closed;
        bool ok=true;
        if(worker_){
            try{ok=worker_->Call([](auto& db){return !db||db->Checkpoint();});}
            catch(...){ok=false;}
            worker_.reset();
        }
        path_.clear();return ok;
    }
    ~ConnectionOwner(){Close();}
};
} // namespace AlterEgo::Database
