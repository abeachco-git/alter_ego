// Isolated native qualification only. Never linked into the addon or parser
// sanitizer executable. Count requested C++ allocation bytes, not allocator
// overhead, C allocations, process RSS, or Windows/Nexus resident memory.
#include "../src/InventoryPresentationCore.h"
#include "../src/InventoryPublicationCore.h"
#include "../src/ComponentBrowseCore.h"
#include <cassert>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <new>

namespace {
struct Counters {size_t calls=0,bytes=0,live=0,peak=0;};
Counters counter;
bool track=false; // standalone, single-threaded qualification
struct alignas(std::max_align_t) Header {void* raw;size_t size;bool counted;};
void* Allocate(size_t size,size_t alignment){
    size=std::max(size,size_t{1});
    alignment=std::max(alignment,alignof(Header));
    if(size>std::numeric_limits<size_t>::max()-sizeof(Header)-alignment)throw std::bad_alloc();
    void* raw=std::malloc(size+sizeof(Header)+alignment-1);
    if(!raw)throw std::bad_alloc();
    auto address=reinterpret_cast<std::uintptr_t>(raw)+sizeof(Header);
    address=(address+alignment-1)&~(static_cast<std::uintptr_t>(alignment)-1);
    auto* ptr=reinterpret_cast<void*>(address);
    new(reinterpret_cast<void*>(address-sizeof(Header))) Header{raw,size,track};
    if(track){++counter.calls;counter.bytes+=size;counter.live+=size;counter.peak=std::max(counter.peak,counter.live);}
    return ptr;
}
void Deallocate(void* ptr) noexcept{
    if(!ptr)return;
    const auto header=*reinterpret_cast<const Header*>(reinterpret_cast<std::uintptr_t>(ptr)-sizeof(Header));
    if(header.counted){assert(counter.live>=header.size);counter.live-=header.size;}
    std::free(header.raw);
}
}
void* operator new(size_t n){return Allocate(n,alignof(std::max_align_t));}
void* operator new[](size_t n){return Allocate(n,alignof(std::max_align_t));}
void* operator new(size_t n,std::align_val_t a){return Allocate(n,static_cast<size_t>(a));}
void* operator new[](size_t n,std::align_val_t a){return Allocate(n,static_cast<size_t>(a));}
void operator delete(void* p) noexcept{Deallocate(p);}
void operator delete[](void* p) noexcept{Deallocate(p);}
void operator delete(void* p,size_t) noexcept{Deallocate(p);}
void operator delete[](void* p,size_t) noexcept{Deallocate(p);}
void operator delete(void* p,std::align_val_t) noexcept{Deallocate(p);}
void operator delete[](void* p,std::align_val_t) noexcept{Deallocate(p);}
void operator delete(void* p,size_t,std::align_val_t) noexcept{Deallocate(p);}
void operator delete[](void* p,size_t,std::align_val_t) noexcept{Deallocate(p);}

namespace {
using namespace AlterEgo;
using namespace AlterEgo::NativeInventory;
namespace P=NativeAccounts::InventorySource;
using Clock=std::chrono::steady_clock;
template<class Work>
Counters Measure(const char* name,size_t count,Work work){
    const auto startLive=counter.live;
    counter.calls=counter.bytes=0;counter.peak=startLive;
    const auto start=Clock::now();
    work();
    const auto elapsed=std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-start).count();
    const auto result=counter;
    std::printf("d2_memory: phase=%s size=%zu calls=%zu allocated_bytes=%zu live_before=%zu live_after=%zu peak=%zu duration_ns=%lld\n",
        name,count,result.calls,result.bytes,startLive,result.live,result.peak,static_cast<long long>(elapsed));
    return result;
}
void Inventory(size_t rows,size_t characters,size_t accounts,size_t selected){
    std::shared_ptr<P::ReadModel> source;
    const auto initialLive=counter.live;
    Measure("source",rows,[&]{
        source=std::make_shared<P::ReadModel>();source->credentialEpoch=17;
        for(size_t i=0;i<accounts;++i)source->accounts.push_back({"Account "+std::to_string(i),"Synthetic account "+std::to_string(i),{},{"account","inventories","characters","wallet"}});
        source->inventory.rows.reserve(rows);
        for(size_t i=0;i<rows;++i){
            Row row;const auto character=i%characters;
            row.slot.account=source->accounts[character%accounts].id;
            row.slot.character="Synthetic character "+std::to_string(character);
            row.slot.scope="Bags";row.slot.position=std::to_string((i/characters)/20)+"/"+std::to_string((i/characters)%20);
            if(i<accounts*150){row.slot.scope="Bank";row.slot.character.clear();row.slot.position=std::to_string(i/accounts);}
            row.slot.id=i%(rows/selected)==0?42:100+static_cast<uint32_t>(i%1000);
            row.slot.count=250;row.slot.binding=Binding::Account;
            row.name="Synthetic item definition "+std::to_string(row.slot.id);row.rarity="Exotic";row.type="Weapon";row.captured=100;
            if(!row.slot.character.empty())source->bindings[row.slot.account][row.slot.character]={static_cast<int64_t>(character+1),{},1};
            source->inventory.rows.push_back(std::move(row));
        }
        for(size_t i=0;i<accounts;++i)for(uint32_t j=1;j<=100;++j)
            source->inventory.wallet.push_back({source->accounts[i].id,"Synthetic currency "+std::to_string(j),{},j,100,0,{},false});
        P::FilterIdentityView(*source);
    });
    assert(source->inventory.rows.size()==rows&&source->index.at(42).size()==selected);
    const auto& ordered=source->index.at(42);
    const auto allowed=[](const std::string&){return true;};
    const std::set<std::string> guilds;
    const SelectedItemKey key{42,{},1,false};
    auto build=[&]{return PrepareSelectedItem(source->inventory,ordered,42,guilds,false,allowed);};
    Measure("selected_repeated_40",selected,[&]{
        for(int i=0;i<40;++i){const auto next=build();assert(next.personalTotal==static_cast<int64_t>(selected)*250);}
    });
    SelectedItemCache detail;
    Measure("selected_cold",selected,[&]{assert(detail.Get(key,build).personalTotal==static_cast<int64_t>(selected)*250);});
    const auto stable=Measure("selected_reuse_120",selected,[&]{for(int i=0;i<120;++i)assert(detail.Get(key,build).personalTotal>0);});
    assert(stable.calls==0);
    detail.Reset();

    InventoryPagePresentation page;
    size_t freshnessCalls=0;
    const auto preparePage=[&](const std::shared_ptr<const P::ReadModel>& model,const std::string& account){
        auto& state=page.Get(model,2,account);
        state.groups=SearchInventory(model->inventory,state.accessibleGuilds,{}, {},{},{},{},{},0,0,false,true,true,
            [&](const std::string& id){return account.empty()||account==id;},
            [&](const Row&){++freshnessCalls;return true;},
            [&](const GuildRow&){++freshnessCalls;return true;},
            [&](const WalletRow&){++freshnessCalls;return true;});
        return &state;
    };
    InventoryPresentationState* state=nullptr;
    Measure("page_open",rows,[&]{state=preparePage(source,{});});
    assert(freshnessCalls==0&&!state->groups.empty());
    const GroupPath path{source->accounts.front().id,{},"Bank"};
    const PhysicalMatchKey physicalKey{1,"bank",false};
    const auto preparePhysical=[&]{return PreparePhysicalMatches(source->inventory,state->groups,path,false);};
    Measure("physical_repeated_40",rows,[&]{for(int i=0;i<40;++i)assert(!preparePhysical().items.empty());});
    Measure("physical_cold",rows,[&]{assert(!state->matches.Get(physicalKey,preparePhysical).items.empty());});
    const auto physical=Measure("physical_reuse_120",rows,[&]{for(int i=0;i<120;++i)assert(!state->matches.Get(physicalKey,preparePhysical).items.empty());});
    assert(physical.calls==0);
    Measure("account_transition",rows,[&]{state=preparePage(source,source->accounts.front().id);});
    Measure("page_departure",rows,[&]{page.Reset();});
    Measure("page_reopen",rows,[&]{state=preparePage(source,{});});
    // Actual page owner is the only additional source owner after publication
    // replacement. Retired data must be released when the page adopts it.
    std::weak_ptr<const P::ReadModel> weak=source;
    std::shared_ptr<P::ReadModel> next;
    Measure("publication_copy",rows,[&]{next=P::PrepareRetainedFailure(*source);});
    source.reset();assert(!weak.expired());
    const auto retired=Measure("publication_adopt",rows,[&]{state=preparePage(next,{});});
    assert(weak.expired()&&retired.live<retired.peak);
    weak.reset();
    Measure("final_page_departure",rows,[&]{page.Reset();});
    next.reset();
    assert(counter.live<=initialLive+4096); // no whole-source retention
}
void Library(size_t count){
    using namespace ComponentBrowse;
    Json doc={{"loadouts",Json::array()},{"equipment_sets",Json::array()},{"components",{{"armor",Json::array()}}}};
    std::vector<std::string> effective;
    struct Loadout {std::string id,profession;};
    std::vector<Loadout> builds;
    for(size_t i=0;i<count;++i){
        const auto id="loadout-"+std::to_string(i);
        const auto set="set-"+std::to_string(i%500);
        const auto part=i%3==0?"armor-0":"armor-"+std::to_string(i%500+1);
        doc["loadouts"].push_back({{"id",id},{"equipment_set_id",set},{"refs",{{"armor",part}}}});
        if(i%3==0||i%10==0)effective.push_back(id);
        builds.push_back({id,"Guardian"});
    }
    for(size_t i=0;i<500;++i){
        const auto id="set-"+std::to_string(i);
        doc["equipment_sets"].push_back({{"id",id},{"name",id},{"refs",{{"armor",i%3==0?"armor-0":"armor-1"}}}});
        doc["components"]["armor"].push_back({{"id","armor-"+std::to_string(i)},{"name","Synthetic armor "+std::to_string(i)},{"data",Json::object()}});
    }
    auto build=[&]{return PrepareComponentUsers(doc,"armor","armor-0",effective);};
    const auto expected=build();assert(expected.loadouts.size()==effective.size()&&!expected.sets.empty());
    assert(expected.directLoadouts.size()==(count+2)/3);
    const auto unavailable=PrepareComponentUsers(doc,"armor","armor-0",{});
    assert(unavailable.loadouts.empty()&&unavailable.directLoadouts==expected.directLoadouts&&unavailable.sets==expected.sets);
    Measure("used_by_repeated_40",count,[&]{for(int i=0;i<40;++i){const auto users=build();assert(users.loadouts==expected.loadouts&&users.sets==expected.sets&&users.directLoadouts==expected.directLoadouts);}});
    Preparation<uint64_t,ComponentUsers> users;
    Measure("used_by_cold",count,[&]{assert(users.Update(1,build));});
    const auto stable=Measure("used_by_reuse_120",count,[&]{for(int i=0;i<120;++i)assert(!users.Update(1,build));});
    assert(stable.calls==0&&users.Get().loadouts==expected.loadouts);
    assert(users.Update(2,build));
    Preparation<uint64_t,LoadoutRows> library;
    auto prepareLoadouts=[&]{return PrepareLoadouts(builds,[](const auto&){return true;},[](const auto&){return true;});};
    Measure("loadouts_cold",count,[&]{assert(library.Update(1,prepareLoadouts));});
    assert(library.Get().visibleIds.size()==count);
    assert(Measure("loadouts_reuse_120",count,[&]{for(int i=0;i<120;++i)assert(!library.Update(1,prepareLoadouts));}).calls==0);
    EquipmentSetProjection sets;
    Measure("sets_cold",count,[&]{assert(sets.Update(1,doc,{}));});
    assert(sets.visible.size()==500);
    assert(Measure("sets_reuse_120",count,[&]{for(int i=0;i<120;++i)assert(!sets.Update(1,doc,{}));}).calls==0);
    Preparation<uint64_t,ComponentRows> components;
    const auto prepareComponents=[&]{return PrepareComponents(doc,std::vector<std::string>{"armor"},{},{},false,false,true,
        [](const auto&,const auto&){return 0;},[](const auto&,const auto&){return 0;},
        [](const auto&,const auto&,const auto&,const auto& name){return std::vector<std::string>{name};});};
    Measure("components_cold",count,[&]{assert(components.Update(1,prepareComponents));});
    assert(components.Get().count==500);
    assert(Measure("components_reuse_120",count,[&]{for(int i=0;i<120;++i)assert(!components.Update(1,prepareComponents));}).calls==0);
}
}
int main(){
    track=true;
    Inventory(1500,10,1,25);
    Inventory(15000,100,1,250);
    Inventory(60000,300,3,1000);
    Library(5000);
    track=false;
    return 0;
}
