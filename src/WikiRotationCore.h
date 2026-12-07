#pragma once
#include "WikiRotationStore.h"
#include <memory>
#include <mutex>
namespace AlterEgo::WikiRotations {
#include "WikiRotationMetadata.inc"
struct Snapshot {
    Raid raid;
    Fractals fractals;
    std::array<std::string,101> displayScales{};
    bool raidForecastSafe=true,fractalForecastSafe=true;
    std::array<std::array<std::string,4>,12> normalizedBounties{},sortedBounties{};
    std::array<std::array<std::string,3>,15> sortedFractals{};
    Snapshot(Raid r,Fractals f):raid(std::move(r)),fractals(std::move(f)),displayScales(fractals.scales){
        for(size_t s=0;s<12;++s){
            for(size_t c=0;c<4;++c)normalizedBounties[s][c]=ClearsRotation::Normalize(raid.names[c][s]);
            sortedBounties[s]=normalizedBounties[s];std::sort(sortedBounties[s].begin(),sortedBounties[s].end());
        }
        for(size_t s=0;s<15;++s){
            for(size_t c=0;c<3;++c)sortedFractals[s][c]=ClearsRotation::Normalize(fractals.sets[s].dailies[c]);
            std::sort(sortedFractals[s].begin(),sortedFractals[s].end());
        }
    }
};
inline const Snapshot& Embedded(){
    static const Snapshot result=[]{
        Raid r;
        const char* bosses[4][12]={
#include "WikiRaidBounties.inc"
        };
        for(int c=0;c<4;++c)for(int s=0;s<12;++s)r.names[c][s]=bosses[c][s];
        r.observed=RaidVerifiedAt;r.anchorUtc=1795219200;r.anchorObserved=r.anchorUtc;r.anchorSet=1;r.embedded=true;
        Fractals f;
        const FractalSet sets[15]={
#include "WikiFractalSets.inc"
        };
        const char* names[101]={nullptr,
#include "WikiFractalScales.inc"
        };
        std::copy(std::begin(sets),std::end(sets),f.sets.begin());
        for(int s=1;s<=100;++s)f.scales[s]=names[s];
        f.observed=FractalVerifiedAt;f.embedded=true;
        if(!Valid(r,INT64_MAX)||!Valid(f,INT64_MAX))throw std::runtime_error("Invalid generated rotation fallback");
        return Snapshot(std::move(r),std::move(f));
    }();
    return result;
}
inline std::mutex& StateMutex(){static std::mutex m;return m;}
inline std::shared_ptr<const Snapshot>& State(){
    static auto value=std::make_shared<const Snapshot>(Embedded());return value;
}
inline std::shared_ptr<const Snapshot> Get(){
    std::lock_guard<std::mutex> lock(StateMutex());return State();
}
inline void Publish(Snapshot snapshot){
    auto next=std::make_shared<const Snapshot>(std::move(snapshot));
    std::lock_guard<std::mutex> lock(StateMutex());State()=std::move(next);
}
inline void Publish(Raid raid,Fractals fractals){Publish(Snapshot(std::move(raid),std::move(fractals)));}
// Legacy reference/pointer-returning helpers remain safe: each consumer
// captures one immutable snapshot for its complete operation. Unscoped
// portable compatibility helpers read the permanent generated fallback.
// Constant-initialized TLS pointer only: the root scope owns the snapshot.
inline const Snapshot*& Active(){static thread_local const Snapshot* active=nullptr;return active;}
class ReadScope {
    const Snapshot* prior_;
    std::shared_ptr<const Snapshot> owned_;
public:
    ReadScope():prior_(Active()){if(!prior_){owned_=Get();Active()=owned_.get();}}
    ~ReadScope(){Active()=prior_;}
    ReadScope(const ReadScope&)=delete;
    ReadScope& operator=(const ReadScope&)=delete;
};
inline const Snapshot& Current(){const auto* active=Active();return active?*active:Embedded();}
}
