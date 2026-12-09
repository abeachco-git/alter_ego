#pragma once
#include "StartupCoordinator.h"
#include "NavigationHistory.h"
#include <string>

namespace AlterEgo::AccountScope {class Normalizer;}
namespace AlterEgo::AchievementRuntime {class Coordinator;}
namespace AlterEgo::RuntimeFrame {
// Frame scopes preserve reverse destruction order across hidden/collapsed returns.
struct MainPageFrame {
    MainPageFrame(Navigation::VisiblePageVisit& visit,Startup::Coordinator& startup,
        const bool& windowVisible,const bool& popoutVisible,const std::string& currentCharacter);
    MainPageFrame(const MainPageFrame&)=delete;
    MainPageFrame& operator=(const MainPageFrame&)=delete;
    int page=-1;
    bool entered=false;
    void Observe(int p,bool ready=true);
    ~MainPageFrame();
private:
    Navigation::VisiblePageVisit& visit;
    Startup::Coordinator& startup;
    const bool& windowVisible;
    const bool& popoutVisible;
    const std::string& currentCharacter;
    bool admitted=false,statisticsTouched,inventoryTouched,completionTouched;
    Startup::Domain Demand(int p) const;
};
struct AcquisitionFrame {
    explicit AcquisitionFrame(Startup::Readiness wiki);
    ~AcquisitionFrame();
};
struct AchievementDemandFrameEnd {
    bool admitted;
    bool& rendered;
    AchievementRuntime::Coordinator& owner;
    AchievementDemandFrameEnd(bool admitted,bool& rendered,AchievementRuntime::Coordinator& owner);
    ~AchievementDemandFrameEnd();
};
struct VaultDemandFrame {
    bool visible=false;
    ~VaultDemandFrame();
};
void ResetPublicBatch();
// Settings invokes the same paced public admission path as frame maintenance.
void TickAutomaticPublicCatalogs(Startup::Coordinator& startup);
// Exactly one nonvisual pass before any main-window visibility decision.
// The observation callback may update the borrowed current-character string.
void Maintain(Startup::Coordinator& startup,AccountScope::Normalizer& accountNormalizer,
    std::string& selectedAccount,const std::string& currentCharacter,const bool& chatDetection,
    AchievementRuntime::Coordinator& achievements,bool achievementsAvailable,
    void (*observeCharacter)(),void (*pollAchievementPersistence)());
}
