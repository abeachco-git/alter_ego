#pragma once
#include "BackgroundWorkers.h"
#include <array>
#include <optional>

// Startup preparation uses the existing joined worker registry. Independently
// qualified immutable state may be published before global preparation. The host
// never waits for preparation or runs a fallback import on first render.
namespace AlterEgo::Startup {
enum class Phase { Idle, Preparing, Prepared, Activating, Ready, Failed, Cancelled };
enum class CorePhase { Pending, Activating, Active, Failed, Cancelled };
enum class ShortcutPhase { Pending, Prepared, Activating, Active, Failed, Cancelled };
struct ShortcutPreferences {bool main=true,inventory=true;};
// Startup admission is distinct from freshness and dataset coverage. Partial
// means safe to enter with the owning runtime's existing unknown states.
enum class Domain { Shell, Library, Personal, ArenaNet, Core, Achievements, Wiki, WikiFallback, Skinventory, Count };
enum class Readiness { NotStarted, Initializing, Ready, Partial, Unavailable, Cancelled };
inline bool Usable(Readiness value) noexcept {return value==Readiness::Ready||value==Readiness::Partial;}
inline bool Pending(Readiness value) noexcept {return value==Readiness::NotStarted||value==Readiness::Initializing;}
enum class Step { Storage, DurableOwners, ShortcutPreferences, Artwork, ArenaNet, Wiki, PrivateOwner,
    ArtworkCaches, CharacterLibrary, PublicReferences, WikiReferences, AccountState,
    Preferences, Achievements, Skinventory };
inline const char* Label(Step step) noexcept {
    switch(step){
    case Step::Storage:return "Storage maintenance";
    case Step::DurableOwners:return "Settings and account registry";
    case Step::ShortcutPreferences:return "Shortcut preferences";
    case Step::Artwork:return "Artwork database";
    case Step::ArenaNet:return "ArenaNet seed and database";
    case Step::Wiki:return "Wiki seed and database";
    case Step::PrivateOwner:return "Private account database";
    case Step::ArtworkCaches:return "Artwork cache";
    case Step::CharacterLibrary:return "Character and Library data";
    case Step::PublicReferences:return "ArenaNet references";
    case Step::WikiReferences:return "Wiki references";
    case Step::AccountState:return "Account and character history";
    case Step::Preferences:return "Saved preferences";
    case Step::Achievements:return "Achievements and completion";
    case Step::Skinventory:return "Skinventory and Commerce";
    }
    return "Initialization";
}
// Host-owned one-shot public maintenance checks. A check is not a request:
// each canonical consumer still decides freshness, consent and worker admission.
// No delayed closure, extra worker or retry loop is retained by this scheduler.
class PublicBatch {
public:
    enum class Task { VaultMetadata, ItemStats, Dyes, UpgradeCatalog, Skins, WikiTimers, Count };
    static constexpr size_t Count=static_cast<size_t>(Task::Count);
    using Clock=std::chrono::steady_clock;
    using Eligibility=std::array<bool,Count>;
    static constexpr auto Spacing=std::chrono::seconds(1);
private:
    Eligibility checked_{};
    Clock::time_point next_{};
public:
    void Reset() noexcept {checked_={};next_={};}
    std::optional<Task> Take(const Eligibility& eligible,Clock::time_point now,bool stopping) noexcept {
        if(stopping){Reset();return {};}
        bool any=false;
        for(size_t i=0;i<Count;++i){
            if(!eligible[i])checked_[i]=false;
            else any=true;
        }
        if(!any){Reset();return {};}
        if(now<next_)return {};
        for(size_t i=0;i<Count;++i)if(eligible[i]&&!checked_[i]){
            checked_[i]=true;
            next_=now+Spacing; // no catch-up burst after a blocked or absent frame
            return static_cast<Task>(i);
        }
        return {};
    }
};
class Coordinator {
    std::atomic<Phase> phase_{Phase::Idle};
    std::atomic<Step> step_{Step::Storage};
    std::atomic<ShortcutPhase> shortcutPhase_{ShortcutPhase::Pending};
    // Single preparation writer, immutable after release publication. Reset
    // is legal only after callback drain and worker join.
    ShortcutPreferences shortcutPreferences_{};
    std::array<std::atomic<Readiness>,static_cast<size_t>(Domain::Count)> domains_{};
    std::atomic<CorePhase> corePhase_{CorePhase::Pending};
    std::atomic<Domain> optionalDemand_{Domain::Count};
    void FinishPending(Readiness terminal) noexcept {
        for(auto& domain:domains_){auto old=domain.load();while(Pending(old)&&!domain.compare_exchange_weak(old,terminal)){} }
    }
public:
    Coordinator() noexcept {Reset();}
    Readiness State(Domain domain) const noexcept {return domains_[static_cast<size_t>(domain)].load(std::memory_order_acquire);}
    bool Available(Domain domain) const noexcept {return Usable(State(domain));}
    bool CompletionAvailable() const noexcept {return CoreActive()&&Available(Domain::Achievements)&&Available(Domain::WikiFallback);}
    // Host publishes visible demand only; it never starts or interrupts work.
    // The single preparation writer selects at stage boundaries, preserving
    // the default order when no optional feature is currently demanded.
    void RequestOptional(Domain domain) noexcept {
        if(domain!=Domain::Achievements&&domain!=Domain::Wiki&&domain!=Domain::Skinventory)domain=Domain::Count;
        optionalDemand_.store(domain,std::memory_order_release);
    }
    Domain NextOptional() const noexcept {
        const auto pending=[&](Domain domain){return State(domain)==Readiness::Initializing;};
        const auto demand=optionalDemand_.load(std::memory_order_acquire);
        if(demand==Domain::Skinventory&&pending(Domain::Wiki))return Domain::Wiki;
        if(demand!=Domain::Count&&pending(demand))return demand;
        for(auto domain:{Domain::Achievements,Domain::Wiki,Domain::Skinventory})if(pending(domain))return domain;
        return Domain::Count;
    }
    // Single preparation writer; terminal publication is irreversible for
    // this session. Subsequent live coverage remains with domain owners.
    bool Begin(Domain domain) noexcept {
        if(Current()!=Phase::Preparing)return false;
        auto expected=Readiness::NotStarted;
        return domains_[static_cast<size_t>(domain)].compare_exchange_strong(expected,Readiness::Initializing);
    }
    bool Publish(Domain domain,Readiness value) noexcept {
        if(Current()!=Phase::Preparing||Pending(value))return false;
        auto expected=Readiness::Initializing;
        return domains_[static_cast<size_t>(domain)].compare_exchange_strong(expected,value);
    }
    CorePhase CoreActivation() const noexcept {return corePhase_.load(std::memory_order_acquire);}
    bool CoreActive() const noexcept {return CoreActivation()==CorePhase::Active;}
    template<class Finalize>
    bool ActivateCore(Background::WorkerGroup& workers,Finalize finalize){
        if(workers.Stopping()||!Available(Domain::Core))return false;
        auto expected=CorePhase::Pending;
        if(!corePhase_.compare_exchange_strong(expected,CorePhase::Activating))return false;
        try{
            if(workers.Stopping()){corePhase_=CorePhase::Cancelled;return false;}
            finalize();
            if(workers.Stopping()){corePhase_=CorePhase::Cancelled;return false;}
            corePhase_.store(CorePhase::Active,std::memory_order_release);
            return true;
        }catch(...){
            corePhase_=workers.Stopping()?CorePhase::Cancelled:CorePhase::Failed;
            return false;
        }
    }
    Phase Current() const noexcept {return phase_.load(std::memory_order_acquire);}
    bool Ready() const noexcept {return Current()==Phase::Ready;}
    bool PreparationSettled() const noexcept {
        const auto phase=Current();
        return phase==Phase::Prepared||phase==Phase::Activating||phase==Phase::Ready||phase==Phase::Failed;
    }
    // Preserve the post-preparation batch timing while independently fencing
    // owners. Full external integration readiness remains a stricter contract.
    bool PublicRefreshAvailable(Domain domain) const noexcept {
        if(!CoreActive()||(Current()!=Phase::Ready&&Current()!=Phase::Failed))return false;
        if(domain==Domain::Wiki)return Available(domain);
        return Available(Domain::ArenaNet)&&(domain==Domain::ArenaNet||(domain==Domain::Skinventory&&Available(domain)));
    }
    Step CurrentStep() const noexcept {return step_.load();}
    void Enter(Step step) noexcept {step_.store(step);}
    // Only the lifecycle owner resets, after callback drain and worker join.
    void Reset() noexcept {
        for(auto& domain:domains_)domain.store(Readiness::NotStarted,std::memory_order_relaxed);
        optionalDemand_=Domain::Count;corePhase_=CorePhase::Pending;shortcutPreferences_={};shortcutPhase_=ShortcutPhase::Pending;step_=Step::Storage;phase_=Phase::Idle;
    }
    ShortcutPhase Shortcuts() const noexcept {return shortcutPhase_.load(std::memory_order_acquire);}
    // Preparation worker only; the preference snapshot never grants data access.
    bool PublishShortcuts(ShortcutPreferences preferences) noexcept {
        if(Current()!=Phase::Preparing||Shortcuts()!=ShortcutPhase::Pending)return false;
        shortcutPreferences_=preferences;
        shortcutPhase_.store(ShortcutPhase::Prepared,std::memory_order_release);
        return true;
    }
    // Same host-only contract as Activate, but independent of data preparation.
    template<class Finalize>
    bool ActivateShortcuts(Background::WorkerGroup& workers,Finalize finalize){
        if(workers.Stopping())return false;
        auto expected=ShortcutPhase::Prepared;
        if(!shortcutPhase_.compare_exchange_strong(expected,ShortcutPhase::Activating))return false;
        try{
            if(workers.Stopping()){shortcutPhase_=ShortcutPhase::Cancelled;return false;}
            finalize(shortcutPreferences_);
            if(workers.Stopping()){shortcutPhase_=ShortcutPhase::Cancelled;return false;}
            shortcutPhase_.store(ShortcutPhase::Active,std::memory_order_release);
            return true;
        }catch(...){shortcutPhase_=ShortcutPhase::Failed;return false;}
    }
    template<class Prepare>
    bool Start(Background::WorkerGroup& workers,Prepare prepare){
        auto expected=Phase::Idle;
        if(!phase_.compare_exchange_strong(expected,Phase::Preparing))return false;
        return workers.Launch([this,&workers,prepare=std::move(prepare)]() mutable {
            workers.Checkpoint();
            prepare();
            workers.Checkpoint();
            phase_.store(Phase::Prepared,std::memory_order_release);
        },[this,&workers]{
            FinishPending(workers.Stopping()?Readiness::Cancelled:Readiness::Unavailable);
            phase_.store(workers.Stopping()?Phase::Cancelled:Phase::Failed,std::memory_order_release);
        });
    }
    // Host-only, once. Finalize is restricted to bounded host registration;
    // no database, network, worker join or projection is allowed here.
    template<class Finalize>
    bool Activate(Background::WorkerGroup& workers,Finalize finalize){
        if(workers.Stopping()||!CoreActive())return false;
        auto expected=Phase::Prepared;
        if(!phase_.compare_exchange_strong(expected,Phase::Activating))return false;
        try{
            if(workers.Stopping()){phase_=Phase::Cancelled;return false;}
            finalize();
            if(workers.Stopping()){phase_=Phase::Cancelled;return false;}
            phase_.store(Phase::Ready,std::memory_order_release);
            return true;
        }catch(...){phase_=workers.Stopping()?Phase::Cancelled:Phase::Failed;return false;}
    }
    // Shared host admission: publication alone never grants access. A core
    // publication racing this callback is finalized on a subsequent callback.
    template<class Core,class Global,class Announce>
    bool AdmitHost(Background::WorkerGroup& workers,Core core,Global global,Announce announce){
        // A host registration or global finalizer may synchronously reenter.
        // Never let that nested callback activate core or run ordinary UI.
        if(Shortcuts()==ShortcutPhase::Activating||Current()==Phase::Activating)return false;
        if(!CoreActive()&&!ActivateCore(workers,std::move(core)))return false;
        if(workers.Stopping())return false;
        if(Activate(workers,std::move(global))&&!workers.Stopping())announce();
        return CoreActive()&&!workers.Stopping();
    }
};
}
