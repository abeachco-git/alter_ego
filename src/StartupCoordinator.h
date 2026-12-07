#pragma once
#include "BackgroundWorkers.h"

// Startup preparation uses the existing joined worker registry. Independently
// qualified immutable state may be published before global preparation. The host
// never waits for preparation or runs a fallback import on first render.
namespace AlterEgo::Startup {
enum class Phase { Idle, Preparing, Prepared, Activating, Ready, Failed, Cancelled };
enum class ShortcutPhase { Pending, Prepared, Activating, Active, Failed, Cancelled };
struct ShortcutPreferences {bool main=true,inventory=true;};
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
class Coordinator {
    std::atomic<Phase> phase_{Phase::Idle};
    std::atomic<Step> step_{Step::Storage};
    std::atomic<ShortcutPhase> shortcutPhase_{ShortcutPhase::Pending};
    // Single preparation writer, immutable after release publication. Reset
    // is legal only after callback drain and worker join.
    ShortcutPreferences shortcutPreferences_{};
public:
    Phase Current() const noexcept {return phase_.load(std::memory_order_acquire);}
    bool Ready() const noexcept {return Current()==Phase::Ready;}
    Step CurrentStep() const noexcept {return step_.load();}
    void Enter(Step step) noexcept {step_.store(step);}
    // Only the lifecycle owner resets, after callback drain and worker join.
    void Reset() noexcept {shortcutPreferences_={};shortcutPhase_=ShortcutPhase::Pending;step_=Step::Storage;phase_=Phase::Idle;}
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
            phase_.store(workers.Stopping()?Phase::Cancelled:Phase::Failed,std::memory_order_release);
        });
    }
    // Host-only, once. Finalize is restricted to bounded host registration;
    // no database, network, worker join or projection is allowed here.
    template<class Finalize>
    bool Activate(Background::WorkerGroup& workers,Finalize finalize){
        if(workers.Stopping())return false;
        auto expected=Phase::Prepared;
        if(!phase_.compare_exchange_strong(expected,Phase::Activating))return false;
        try{
            if(workers.Stopping()){phase_=Phase::Cancelled;return false;}
            finalize();
            if(workers.Stopping()){phase_=Phase::Cancelled;return false;}
            phase_.store(Phase::Ready,std::memory_order_release);
            return true;
        }catch(...){phase_=Phase::Failed;return false;}
    }
};
}
