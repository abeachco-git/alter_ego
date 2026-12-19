#pragma once
// Single, thread-safe policy for background/automatic API refresh requests.
// Manual refresh actions bypass the automatic policy, but a pending retry
// still requires current view demand. Leaving the view ends manual retry consent.
#include <atomic>
#include <functional>
#include <cstdint>
#include <array>
#include <cstddef>
#include "RefreshEngine.h"
namespace AlterEgo::AutoRefreshPolicy {
inline constexpr bool DefaultEnabled=true;
// Preference and eligibility are independent; the account owner alone supplies
// proof of a previously validated, locally available linked credential.
inline std::atomic<bool>& AccountAvailableSwitch(){static std::atomic<bool> available{false};return available;}
inline void SetAccountAvailable(bool available){AccountAvailableSwitch().store(available,std::memory_order_release);}
inline bool AccountAvailable(){return AccountAvailableSwitch().load(std::memory_order_acquire);}
inline std::atomic<bool>& Switch() {
    static std::atomic<bool> enabled{false}; // fail closed until saved preferences are loaded
    return enabled;
}
inline std::atomic<uint64_t>& Revision(){static std::atomic<uint64_t> value{0};return value;}
inline void SetEnabled(bool enabled) {
    if(Switch().exchange(enabled)&&!enabled)++Revision();
}
inline bool PreferenceEnabled(){return Switch().load(std::memory_order_acquire);}
inline bool Enabled(){return PreferenceEnabled()&&AccountAvailable();}
// Explicit public actions require neither a key nor the automatic switch.
inline bool PublicNetworkAllowed(bool manual){return manual||Enabled();}
enum class Dataset : uint32_t { Characters, Achievements, SkinOwnership, PublicCatalog, Clears, Vault,
    Bank, SharedInventory, Materials, Bags, Equipment, Armory, Delivery, Wallet, Guild, TradingPrices, Count };
inline constexpr std::array<const char*,static_cast<size_t>(Dataset::Count)> Labels{
    "Characters","Achievements","Skin ownership","Public catalogs","Clears","Wizard's Vault",
    "Bank","Shared inventory","Material storage","Character bags","Equipment","Legendary Armory",
    "Trading Post delivery","Wallet","Guild bank","Trading Post prices"};
inline constexpr uint32_t AllMask=(1u<<static_cast<uint32_t>(Dataset::Count))-1;
inline std::atomic<uint32_t>& Mask(){static std::atomic<uint32_t> value{AllMask};return value;}
inline uint32_t GetMask(){return Mask().load(std::memory_order_acquire);}
inline auto& DatasetRevisions(){
    static std::array<std::atomic<uint64_t>,Labels.size()> revisions{};return revisions;
}
inline void SetMask(uint32_t value){
    const auto removed=Mask().exchange(value&AllMask)&~value;
    for(size_t i=0;i<Labels.size();++i)if(removed&(1u<<i))++DatasetRevisions()[i];
}
inline bool Included(Dataset d){return (GetMask()&(1u<<static_cast<uint32_t>(d)))!=0;}
inline void SetIncluded(Dataset d,bool included){
    const auto bit=1u<<static_cast<uint32_t>(d);
    if(included)Mask().fetch_or(bit);
    else if(Mask().fetch_and(~bit)&bit)++DatasetRevisions()[static_cast<size_t>(d)];
}
// Preserve explicit dataset exclusions for local demand; the global API switch and
// API credential availability do not control local acquisition.
inline bool LiveIncluded(Dataset d){return Included(d);}
inline bool Enabled(Dataset d){return Enabled()&&Included(d);}
inline bool AllowRequest(bool userInitiated,Dataset d){return userInitiated||Enabled(d);}
inline bool AllowRequest(bool userInitiated) {
    return userInitiated || Enabled();
}
// Copy at worker submission. Disabling and re-enabling while queued cannot
// revive an earlier request. A storage batch binds each endpoint separately.
struct Admission {
    uint64_t revision=Revision().load();
    bool enabled=Enabled();
    uint32_t included=GetMask();
    std::array<uint64_t,Labels.size()> generations{};
    Admission(){for(size_t i=0;i<generations.size();++i)generations[i]=DatasetRevisions()[i].load();}
    bool Allows(Dataset d)const{
        if(!enabled||!Enabled()||revision!=Revision().load())return false;
        if(d==Dataset::Count)return true; // master-only collections
        const auto i=static_cast<size_t>(d);
        return (included&(1u<<i))&&Included(d)&&generations[i]==DatasetRevisions()[i].load();
    }
};
class Dispatch {
    const Admission& admission_;
    Dataset dataset_,alternate_;
    bool manual_;
    const Dispatch* previous_;
    static const Dispatch*& Current(){static thread_local const Dispatch* current=nullptr;return current;}
public:
    Dispatch(const Admission& admission,bool manual,Dataset dataset=Dataset::Count,Dataset alternate=Dataset::Count)
        :admission_(admission),dataset_(dataset),alternate_(alternate),manual_(manual),previous_(Current()){Current()=this;}
    ~Dispatch(){Current()=previous_;}
    Dispatch(const Dispatch&)=delete;
    Dispatch& operator=(const Dispatch&)=delete;
    static bool Allowed(bool manual=false){
        const auto* owner=Current();
        if(!owner)return manual||Enabled();
        return owner->manual_||owner->admission_.Allows(owner->dataset_)||
            (owner->alternate_!=Dataset::Count&&owner->admission_.Allows(owner->alternate_));
    }
};
// Run the memory-only demand check once, after queueing and pacing.
// The transport never owns a domain lock or changes domain attempt state.
class BeforeSend {
    std::function<bool()> needed_;
    BeforeSend* previous_;
    bool retired_=false;
    static BeforeSend*& Current(){static thread_local BeforeSend* current=nullptr;return current;}
public:
    explicit BeforeSend(std::function<bool()> needed):needed_(std::move(needed)),previous_(Current()){Current()=this;}
    ~BeforeSend(){Current()=previous_;}
    BeforeSend(const BeforeSend&)=delete;
    BeforeSend& operator=(const BeforeSend&)=delete;
    bool Retired()const{return retired_;}
    static bool RetiredCurrent(){const auto* owner=Current();return owner&&owner->Retired();}
    static bool Needed(){
        auto* owner=Current();
        if(!owner||owner->needed_())return true;
        owner->retired_=true;return false;
    }
};
// A manual click authorizes retries only while the initiating view stays open.
// Ordinary auto policy applies if the user later returns. This does not cancel
// already-dispatched work or change the domain's retry timing.
struct RetryIntent {
    bool manual=false;
    void EndDemand(){manual=false;}
    bool Allowed(bool visible,Dataset d) const {return visible&&AllowRequest(manual,d);}
};
} // namespace AlterEgo::AutoRefreshPolicy
