// Actual Windows mapping, ordinary local import and managed selection qualification.
// No production endpoint or independent signing fixture.
#include "../../src/LiveManager.h"
#include <map>
#include <algorithm>
#include <vector>
#include <cassert>
#include <fstream>
#include <iostream>
#include <chrono>
#include <psapi.h>
#include <tlhelp32.h>

using namespace AlterEgo::Live;
using namespace AlterEgo::Live::WindowsFiles;

namespace {
std::string ReadFixture(const fs::path& path){
    const auto size=fs::file_size(path);Require(size>0&&size<=MaxBinary,"fixture_size");
    std::ifstream f(path,std::ios::binary);
    std::string result(static_cast<std::size_t>(size),'\0');
    Require(bool(f.read(result.data(),static_cast<std::streamsize>(result.size()))),"fixture_read");
    Require(f.peek()==std::char_traits<char>::eof(),"fixture_read");return result;
}
std::wstring ExecutablePath(){
    std::wstring result(32768,L'\0');
    const DWORD n=GetModuleFileNameW(nullptr,result.data(),static_cast<DWORD>(result.size()));
    Require(n>0&&n<result.size(),"fixture_executable");result.resize(n);return result;
}
std::string NarrowAscii(std::wstring_view value){
    std::string result;for(wchar_t c:value){Require(static_cast<std::uint32_t>(c)<128,"fixture_ascii");result.push_back(static_cast<char>(c));}return result;
}
std::wstring Quote(const std::wstring& value){
    Require(value.find(L'"')==std::wstring::npos&&!value.empty()&&value.back()!=L'\\',"fixture_argument");
    return L"\""+value+L"\"";
}

struct Expected {
    uint32_t minor;
    uint64_t mask;
    std::string commit;
};
Expected ReadExpected(const fs::path& root){
    const auto json=nlohmann::json::parse(ReadFixture(root/"expected.json"));
    return {json.at("minor").get<uint32_t>(),json.at("mask").get<uint64_t>(),json.at("commit").get<std::string>()};
}
Identity FixtureIdentity(uint64_t sequence,std::string_view binary){
    // First selection is manual; second is a managed identity over the same
    // fixture bytes. A separate replacement test changes the local digest.
    return sequence==1?Identity{0,0,Digest(binary)}:Identity{2,3,Digest(binary)};
}
template<class F>void Reject(const char* reason,F f){
    try{f();}catch(const std::runtime_error& e){assert(std::string_view(e.what())==reason);return;}
    assert(false&&"unexpected acceptance");
}
Handle SpawnChild(const fs::path& root,std::wstring_view mode,uint64_t sequence,bool synthetic){
    Require(mode==L"--child"||mode==L"--crash"||mode==L"--overlap","fixture_mode");
    const auto exe=ExecutablePath();
    std::wstring command=Quote(exe)+L" "+std::wstring(mode)+L" "+Quote(root.native())+L" "+std::to_wstring(sequence)+
        (synthetic?L" synthetic":L" qualified");
    STARTUPINFOW startup{};startup.cb=sizeof(startup);PROCESS_INFORMATION process{};
    Require(CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&startup,&process)!=FALSE,"fixture_child");
    Handle child(process.hProcess),thread(process.hThread);return child;
}
void AwaitChild(Handle& child,DWORD expected){
    if(WaitForSingleObject(child.Get(),30000)!=WAIT_OBJECT_0){
        // This is only a disposable standalone test child, never a game or
        // production provider. Do not leave a timed-out fixture running.
        TerminateProcess(child.Get(),1);
        WaitForSingleObject(child.Get(),5000);
        throw std::runtime_error("fixture_child_timeout");
    }
    DWORD code=1;Require(GetExitCodeProcess(child.Get(),&code)!=FALSE&&code==expected,"fixture_child_exit");
}
void RunChild(const fs::path& root,uint64_t sequence,bool synthetic){
    auto child=SpawnChild(root,L"--child",sequence,synthetic);AwaitChild(child,0);
}
void CrashAfterPromotion(const fs::path& root){
    InstallLock lock(root);StateStore store(lock.StatePath());
    const auto binary=ReadFixture(root/"fixture.bin");const auto id=FixtureIdentity(2,binary);
    store.Select(id,binary,Intent::Install,[&](const Identity& selected){
        lock.Promote(selected,binary);
        ExitProcess(73); // deliberately interrupted SQLite transaction in test child
    });
    throw std::runtime_error("fixture_crash_not_reached");
}
void ValidateExpected(ModuleOwner& owner,const Expected& expected){
    const auto api=owner.InterfaceForQualification();
    assert(api.abi_minor==expected.minor&&api.info.capabilities==expected.mask);
    assert(std::string_view(api.info.commit)==expected.commit);
    const auto running=owner.RunningInfo();
    assert(running&&std::string_view(running->commit)==expected.commit&&
        running->product_major==api.info.product_major&&running->product_minor==api.info.product_minor&&
        running->product_patch==api.info.product_patch);
}
void Exercise(ModuleOwner& owner,bool synthetic){
    std::uint64_t result=0;
    assert(owner.EchoForQualification(123,result)==GWL_OK&&result==123);
    // Unadvertised reads must not inspect gameplay context. An admitted
    // configuration candidate must fail closed outside the game.
    auto forbidden=[]()->std::optional<GWL_Context>{assert(false&&"unadvertised read");return {};};
    GWL_Request request{};
    const auto mask=owner.Capabilities();
    // The fixture exercises both admitted scoped and appearance contracts.
    // Do not broaden the ABI 1.2 production mask allowlist.
    assert(ScopedAdmittedMask(mask)||mask==AppearanceMask||mask==LocationMask);
    const std::vector<GWL_VaultExpected> expected{{GWL_VAULT_DAILY,133,1,0,1797120000000ull}};
    if(!(mask&GWL_CAP_CHARACTER_LOCATION)){
        auto unavailable=owner.ReadLocations(request,2,forbidden);
        assert(unavailable.disposition==ReadDisposition::Unavailable&&unavailable.status==GWL_UNAVAILABLE);
    }
    if(!(mask&GWL_CAP_VAULT)){
        auto unavailable=owner.ReadVault(request,expected,2,forbidden);
        assert(unavailable.disposition==ReadDisposition::Unavailable&&unavailable.status==GWL_UNAVAILABLE);
    }
    if(!(mask&GWL_CAP_WALLET)){
        auto unavailable=owner.ReadWallet(request,2,forbidden);
        assert(unavailable.disposition==ReadDisposition::Unavailable&&unavailable.status==GWL_UNAVAILABLE);
    }
    if(mask==ScopedConfigurationMask||mask==ScopedInitialMask||mask==ScopedStorageMask||mask==ScopedMaterialMask||mask==ScopedPetMask||mask==ScopedWalletMask||(mask==ScopedVaultMask||mask==AppearanceMask||mask==LocationMask)){
        assert(!synthetic);
        request.size=sizeof(request);request.request_id=1;request.context.size=sizeof(request.context);
        request.context.map_id=1;request.context.session_generation=1;request.context.account_generation=2;
        request.context.character_generation=3;request.context.credential_generation=4;
        std::memcpy(request.context.character,"Fixture",8);
        unsigned samples=0;
        auto current=[&]()->std::optional<GWL_Context>{++samples;return request.context;};
        if(mask&GWL_CAP_CHARACTER_LOCATION){
            samples=0;auto locations=owner.ReadLocations(request,2,current);
            assert(samples==2&&locations.disposition==ReadDisposition::ProviderStatus&&locations.status==GWL_UNAVAILABLE&&locations.rows.empty());
        }
        for(auto scope:{GWL_CONFIGURATION_ACTIVE,GWL_CONFIGURATION_ALL}){
            samples=0;auto build=owner.ReadBuild(request,scope,1,current);
            assert(samples==2&&build.disposition==ReadDisposition::ProviderStatus&&build.status==GWL_UNAVAILABLE&&build.rows.empty());
            samples=0;auto gear=owner.ReadAppearance(request,scope,20,current);
            assert(samples==2&&gear.disposition==ReadDisposition::ProviderStatus&&gear.status==GWL_UNAVAILABLE&&gear.rows.empty());
        }
        if(mask==ScopedInitialMask||mask==ScopedStorageMask||mask==ScopedMaterialMask||mask==ScopedPetMask||mask==ScopedWalletMask||(mask==ScopedVaultMask||mask==AppearanceMask||mask==LocationMask)){
            samples=0;auto inventory=owner.ReadInventory(request,2,current);
            assert(samples==2&&inventory.disposition==ReadDisposition::ProviderStatus&&inventory.status==GWL_UNAVAILABLE&&inventory.rows.empty());
            if(mask==ScopedStorageMask||mask==ScopedMaterialMask||mask==ScopedPetMask||mask==ScopedWalletMask||(mask==ScopedVaultMask||mask==AppearanceMask||mask==LocationMask)){
                samples=0;auto bank=owner.ReadBank(request,2,current);
                assert(samples==2&&bank.disposition==ReadDisposition::ProviderStatus&&bank.status==GWL_UNAVAILABLE&&bank.rows.empty());
                samples=0;auto shared=owner.ReadSharedInventory(request,2,current);
                assert(samples==2&&shared.disposition==ReadDisposition::ProviderStatus&&shared.status==GWL_UNAVAILABLE&&shared.rows.empty());
                // A failed flat-storage read does not close independent inventory admission.
                samples=0;inventory=owner.ReadInventory(request,2,current);
                assert(samples==2&&inventory.disposition==ReadDisposition::ProviderStatus&&inventory.status==GWL_UNAVAILABLE);
            }else{
                assert(owner.ReadBank(request,2,forbidden).disposition==ReadDisposition::Unavailable);
                assert(owner.ReadSharedInventory(request,2,forbidden).disposition==ReadDisposition::Unavailable);
            }
            if(mask==ScopedMaterialMask||mask==ScopedPetMask||mask==ScopedWalletMask||(mask==ScopedVaultMask||mask==AppearanceMask||mask==LocationMask)){
                samples=0;auto materials=owner.ReadMaterials(request,2,current);
                assert(samples==2&&materials.disposition==ReadDisposition::ProviderStatus&&materials.status==GWL_UNAVAILABLE&&materials.rows.empty());
                samples=0;inventory=owner.ReadInventory(request,2,current);
                assert(samples==2&&inventory.disposition==ReadDisposition::ProviderStatus&&inventory.status==GWL_UNAVAILABLE);
            }else assert(owner.ReadMaterials(request,2,forbidden).disposition==ReadDisposition::Unavailable);
            if(mask==ScopedPetMask||mask==ScopedWalletMask||(mask==ScopedVaultMask||mask==AppearanceMask||mask==LocationMask)){
                request.context.profession=4;
                samples=0;auto pets=owner.ReadPets(request,2,current);
                assert(samples==2&&pets.disposition==ReadDisposition::ProviderStatus&&pets.status==GWL_UNAVAILABLE&&pets.rows.empty());
                request.context.profession=1;
                samples=0;pets=owner.ReadPets(request,2,current);
                assert(samples==2&&pets.disposition==ReadDisposition::ProviderStatus&&pets.status==GWL_INELIGIBLE&&pets.rows.empty());
                request.context.profession=0;
            }else assert(owner.ReadPets(request,2,forbidden).disposition==ReadDisposition::Unavailable);
            if(mask==ScopedWalletMask||(mask==ScopedVaultMask||mask==AppearanceMask||mask==LocationMask)){
                samples=0;auto walletRead=owner.ReadWallet(request,2,current);
                assert(samples==2&&walletRead.disposition==ReadDisposition::ProviderStatus&&walletRead.status==GWL_UNAVAILABLE&&walletRead.rows.empty());
                samples=0;inventory=owner.ReadInventory(request,2,current);
                assert(samples==2&&inventory.disposition==ReadDisposition::ProviderStatus&&inventory.status==GWL_UNAVAILABLE);
            }
            if((mask==ScopedVaultMask||mask==AppearanceMask||mask==LocationMask)){
                samples=0;auto vaultRead=owner.ReadVault(request,expected,2,current);
                assert(samples==2&&vaultRead.disposition==ReadDisposition::ProviderStatus&&vaultRead.status==GWL_UNAVAILABLE&&vaultRead.rows.empty());
                auto invalid=expected;invalid[0].required=0;
                samples=0;vaultRead=owner.ReadVault(request,invalid,2,current);
                assert(samples==0&&vaultRead.disposition==ReadDisposition::InvalidPayload);
            }
            auto action=request;++action.request_id;
            // No valid roster exists in this standalone fixture; no native action can run.
            assert(owner.ManualLoad(request,action,"Another",current)==GWL_UNAVAILABLE);
        }else{
            assert(owner.ReadInventory(request,2,forbidden).disposition==ReadDisposition::Unavailable);
        }
        auto changed=[&]()->std::optional<GWL_Context>{auto c=request.context;++c.character_generation;return c;};
        assert(owner.ReadBuild(request,GWL_CONFIGURATION_ACTIVE,1,changed).disposition==ReadDisposition::ContextChanged);
        assert(owner.ReadAppearance(request,GWL_CONFIGURATION_ACTIVE,20,changed).disposition==ReadDisposition::ContextChanged);
    }else{
        assert(owner.ReadBuild(request,GWL_CONFIGURATION_ACTIVE,1,forbidden).disposition==ReadDisposition::Unavailable);
        assert(owner.ReadAppearance(request,GWL_CONFIGURATION_ACTIVE,20,forbidden).disposition==ReadDisposition::Unavailable);
    }
    auto stopped=owner.Stop();
    // Preserve the stronger deterministic synthetic BUSY assertion.
    // Real benign Live may return OK immediately once callers have drained.
    if(synthetic)assert(stopped==ModuleOwner::StopResult::Busy);
    else assert(stopped==ModuleOwner::StopResult::Busy||stopped==ModuleOwner::StopResult::Stopped);
    result=42;
    assert(owner.EchoForQualification(123,result)==GWL_STOPPING&&result==42);
    assert(owner.Capabilities()==0);
    assert(owner.ReadBuild(request,GWL_CONFIGURATION_ACTIVE,1,forbidden).status==GWL_STOPPING);
    assert(owner.ReadAppearance(request,GWL_CONFIGURATION_ACTIVE,20,forbidden).status==GWL_STOPPING);
    assert(owner.ReadInventory(request,2,forbidden).status==GWL_STOPPING);
    assert(owner.ReadBank(request,2,forbidden).status==GWL_STOPPING);
    assert(owner.ReadMaterials(request,2,forbidden).status==GWL_STOPPING);
    assert(owner.ReadPets(request,2,forbidden).status==GWL_STOPPING);
    assert(owner.ReadSharedInventory(request,2,forbidden).status==GWL_STOPPING);
    assert(owner.ManualLoad(request,request,"Another",forbidden)==GWL_STOPPING);
    assert(owner.ReadVault(request,expected,2,forbidden).status==GWL_STOPPING);
    assert(owner.ReadLocations(request,2,forbidden).status==GWL_STOPPING);
    auto closed=owner.ReadWallet(request,2,forbidden);
    assert(closed.disposition==ReadDisposition::Unavailable&&closed.status==GWL_STOPPING);
    for(unsigned retry=0;retry<10&&stopped==ModuleOwner::StopResult::Busy;++retry)stopped=owner.Stop();
    assert(stopped==ModuleOwner::StopResult::Stopped);
    assert(!GetModuleHandleW(L"GW2Live.dll"));
}

void WaitMarker(const fs::path& path){
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(15);
    while(!Exists(path)){
        Require(std::chrono::steady_clock::now()<deadline,"fixture_marker_timeout");
        Sleep(10);
    }
}
void Overlap(const fs::path& root,uint64_t sequence,bool synthetic){
    const auto expected=ReadExpected(root);
    const auto binary=ReadFixture(root/"fixture.bin");const auto id=FixtureIdentity(sequence,binary);
    ModuleOwner owner(expected.minor);
    {
        InstallLock lock(root);StateStore store(lock.StatePath());
        assert(owner.Start(lock,store)&&owner.SelectedIdentity()==id);ValidateExpected(owner,expected);
    }
    const auto suffix=std::to_string(sequence);
    WriteNew(root/fs::u8path("ready-"+suffix),"ready",16);
    WaitMarker(root/fs::u8path("exit-"+suffix));
    // Removal cannot disturb an existing process selection or mapping.
    std::uint64_t result=0;assert(owner.EchoForQualification(19,result)==GWL_OK&&result==19);
    Exercise(owner,synthetic);
    {
        InstallLock lock(root);StateStore store(lock.StatePath());
        assert(!store.Current().selected);
        assert(owner.Start(lock,store)&&owner.SelectedIdentity()==id);ValidateExpected(owner,expected);
    }
    Exercise(owner,synthetic);
}
void ConcurrentProcesses(const fs::path& root,std::string_view binary,const Expected& expected,bool synthetic){
    Require(fs::create_directory(root),"fixture_root");
    WriteNew(root/"fixture.bin",binary,MaxBinary);
    WriteNew(root/"expected.json",nlohmann::json{{"minor",expected.minor},{"mask",expected.mask},{"commit",expected.commit}}.dump(),MaxMetadata);
    const auto id1=FixtureIdentity(1,binary),id2=FixtureIdentity(2,binary);
    const auto path1=root/"live"/"installed"/fs::u8path(VersionDirectory(id1));
    const auto path2=root/"live"/"installed"/fs::u8path(VersionDirectory(id2));
    {
        InstallLock lock(root);StateStore store(lock.StatePath(),true);lock.RecordInitialized();store.SetEnabled(true);
        store.Select(id1,binary,Intent::Install,[&](const Identity& id){lock.Promote(id,binary);});
    }
    auto old=SpawnChild(root,L"--overlap",1,synthetic);WaitMarker(root/"ready-1");
    {
        InstallLock lock(root);StateStore store(lock.StatePath());
        store.Select(id2,binary,Intent::Install,[&](const Identity& id){lock.Promote(id,binary);});
        assert(PruneExitedProcesses(store)==0&&lock.CleanupUnprotected(store)==0);
    }
    auto fresh=SpawnChild(root,L"--overlap",2,synthetic);WaitMarker(root/"ready-2");
    {
        InstallLock lock(root);StateStore store(lock.StatePath());store.Remove();
        assert(PruneExitedProcesses(store)==0&&store.ProtectedVersions().size()==2);
        assert(lock.CleanupUnprotected(store)==0&&Exists(path1)&&Exists(path2));
        const auto unknown=root/"live"/"installed"/"unrecognized";
        Require(fs::create_directory(unknown),"fixture_root");WriteNew(unknown/"keep.txt","preserve",32);
    }
    WriteNew(root/"exit-1","exit",16);AwaitChild(old,0);
    {
        InstallLock lock(root);StateStore store(lock.StatePath());
        assert(PruneExitedProcesses(store)==1&&lock.CleanupUnprotected(store)==1&&!Exists(path1)&&Exists(path2));
    }
    WriteNew(root/"exit-2","exit",16);AwaitChild(fresh,0);
    {
        InstallLock lock(root);StateStore store(lock.StatePath());
        assert(PruneExitedProcesses(store)==1&&lock.CleanupUnprotected(store)==1&&!Exists(path2));
        assert(Exists(root/"live"/"installed"/"unrecognized"/"keep.txt"));
        const auto saved=store.Current();assert(!saved.selected&&!saved.previous);
    }
    std::cout<<"Concurrent mapped versions, pending removal, process restart and protected cleanup passed\n";
}
struct Resources {
    DWORD handles=0,threads=0;SIZE_T privateBytes=0;
    unsigned ownedHandles=0,closeFailures=0;
    std::vector<DWORD> threadIds;
};
Resources SampleResources(){
    Resources sample;
    sample.ownedHandles=Handle::FixtureLive();
    sample.closeFailures=Handle::FixtureCloseFailures();
    Require(GetProcessHandleCount(GetCurrentProcess(),&sample.handles)!=FALSE,"fixture_handle_count");
    PROCESS_MEMORY_COUNTERS_EX counters{};
    counters.cb=sizeof(counters);
    Require(K32GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters),
        sizeof(counters))!=FALSE,"fixture_memory");
    sample.privateBytes=counters.PrivateUsage;
    Handle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0));
    Require(bool(snapshot),"fixture_threads");
    THREADENTRY32 thread{};thread.dwSize=sizeof(thread);
    Require(Thread32First(snapshot.Get(),&thread)!=FALSE,"fixture_threads");
    do{
        if(thread.th32OwnerProcessID==GetCurrentProcessId()){
            ++sample.threads;sample.threadIds.push_back(thread.th32ThreadID);
        }
    }while(Thread32Next(snapshot.Get(),&thread));
    Require(GetLastError()==ERROR_NO_MORE_FILES&&sample.threads>0,"fixture_threads");
    std::sort(sample.threadIds.begin(),sample.threadIds.end());
    return sample;
}
void ReportResources(const char* phase,const Resources& sample){
    std::cerr<<phase<<": handles="<<sample.handles<<" threads="<<sample.threads
        <<" private_bytes="<<sample.privateBytes<<" owned_handles="<<sample.ownedHandles
        <<" close_failures="<<sample.closeFailures<<" thread_ids=";
    for(const auto id:sample.threadIds)std::cerr<<id<<',';
    std::cerr<<'\n'<<std::flush;
}
long long ElapsedUs(std::chrono::steady_clock::time_point began){
    return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-began).count();
}
void Child(const fs::path& root,uint64_t sequence,bool synthetic){
    const auto expected=ReadExpected(root);
    const auto binary=ReadFixture(root/"fixture.bin");const auto id=FixtureIdentity(sequence,binary);
    const Manager::Cancel running=[] {return false;};
    unsigned requests=0;
    auto offline=[&](const std::string&,const Manager::Cancel& cancel){
        ++requests;if(cancel())return Skinventory::HttpResponse{}.CancelledResult();
        Skinventory::HttpResponse response;response.networkUnavailable=true;return response;
    };
    {
        Manager manager(root,offline);
        const auto prepareBegan=std::chrono::steady_clock::now();manager.Prepare();
        std::cout<<"Installed local preparation: "<<ElapsedUs(prepareBegan)<<" us\n";
        assert(requests==0&&!manager.Status().active&&!GetModuleHandleW(L"GW2Live.dll"));
        assert(!manager.MappedIdentity()&&!manager.RunningInfo());
        const auto activateBegan=std::chrono::steady_clock::now();manager.Activate(running);
        assert(requests==0&&manager.Status().active&&GetModuleHandleW(L"GW2Live.dll"));
        assert(manager.MappedIdentity()==id&&manager.RunningInfo()&&
            std::string_view(manager.RunningInfo()->commit)==expected.commit);
        std::cout<<"Local activation without network: "<<ElapsedUs(activateBegan)<<" us\n";
        Reject("distribution_unavailable",[&]{manager.Check(running);});
        assert(manager.Status().active&&manager.Status().offline&&GetModuleHandleW(L"GW2Live.dll"));
        assert(manager.MappedIdentity()==id&&manager.RunningInfo());
        manager.Shutdown();assert(!GetModuleHandleW(L"GW2Live.dll"));
        assert(!manager.MappedIdentity()&&!manager.RunningInfo());
    }
    const auto before=SampleResources();const auto cyclesBegan=std::chrono::steady_clock::now();
    for(unsigned cycle=0;cycle<10;++cycle){
        ModuleOwner owner(expected.minor);
        {
            InstallLock lock(root);StateStore store(lock.StatePath());
            assert(owner.Start(lock,store)&&owner.SelectedIdentity()==id);
            ValidateExpected(owner,expected);
        }
        Exercise(owner,synthetic);
    }
    const auto elapsed=ElapsedUs(cyclesBegan);const auto after=SampleResources();
    const bool ownedBalanced=before.ownedHandles==0&&after.ownedHandles==0&&before.closeFailures==0&&after.closeFailures==0;
    if(before.handles!=after.handles||before.threads!=after.threads||!ownedBalanced){
        std::cerr<<"Resource mismatch: selection="<<sequence<<" synthetic="<<synthetic<<" cycles=10 elapsed_us="<<elapsed<<'\n';
        ReportResources("before",before);ReportResources("after",after);
        for(unsigned sample=0;sample<3;++sample)ReportResources("immediate diagnostic",SampleResources());
    }
    assert(before.handles==after.handles&&before.threads==after.threads&&ownedBalanced);
    std::cout<<"Ten verified map/echo/unmap cycles: "<<elapsed<<" us; handles "<<before.handles<<" -> "<<after.handles
        <<"; threads "<<before.threads<<" -> "<<after.threads<<"; private bytes "<<before.privateBytes<<" -> "<<after.privateBytes<<'\n';
    if(sequence==1){
        ModuleOwner owner(expected.minor);
        {
            InstallLock lock(root);StateStore store(lock.StatePath());
            assert(owner.Start(lock,store));
            const auto next=FixtureIdentity(2,binary);
            store.Select(next,binary,Intent::Install,[&](const Identity& selected){lock.Promote(selected,binary);});
            assert(store.Current().selected==next&&owner.SelectedIdentity()==id);
            ValidateExpected(owner,expected);
        }
        Exercise(owner,synthetic);
        {
            InstallLock lock(root);StateStore store(lock.StatePath());
            assert(owner.Start(lock,store)&&owner.SelectedIdentity()==id);ValidateExpected(owner,expected);
        }
        Exercise(owner,synthetic);
    }else{
        Manager manager(root,offline);manager.Prepare();manager.Activate(running);
        assert(manager.Status().active&&GetModuleHandleW(L"GW2Live.dll"));
        const auto selected=manager.Status().selected;manager.SetEnabled(false);
        assert(!manager.Status().enabled&&!manager.Status().active&&manager.Status().installed&&manager.Status().selected==selected);
        assert(!manager.MappedIdentity()&&!manager.RunningInfo());
        assert(!GetModuleHandleW(L"GW2Live.dll"));
        Reject("distribution_unavailable",[&]{manager.Check(running);});
        assert(!manager.Status().active&&!GetModuleHandleW(L"GW2Live.dll"));
        manager.SetEnabled(true);assert(manager.Status().enabled&&manager.Status().active&&GetModuleHandleW(L"GW2Live.dll"));
        manager.Shutdown();
        Manager reloaded(root,offline);reloaded.Prepare();reloaded.Activate(running);
        assert(reloaded.Status().enabled&&reloaded.Status().active&&GetModuleHandleW(L"GW2Live.dll"));
        reloaded.Shutdown();
    }
    std::cout<<"Actual module process selection "<<sequence<<" passed\n";
}
void NegativeMapping(const fs::path& root,std::string_view binary){
    Require(fs::create_directory(root),"fixture_root");
    auto exercise=[&](const char* name,const char* reason,auto damage){
        const auto dir=root/name;Require(fs::create_directory(dir),"fixture_root");
        const auto id=FixtureIdentity(1,binary);
        {
            InstallLock lock(dir);StateStore store(lock.StatePath(),true);lock.RecordInitialized();store.SetEnabled(true);
            store.Select(id,binary,Intent::Install,[&](const Identity& selected){lock.Promote(selected,binary);});
            const auto installed=dir/"live"/"installed"/fs::u8path(VersionDirectory(id));
            damage(installed);
            ModuleOwner owner;Reject(reason,[&]{owner.Start(lock,store);});
            assert(!GetModuleHandleW(L"GW2Live.dll")&&owner.Stop()==ModuleOwner::StopResult::Stopped);
            assert(store.Current().selected==id);
        }
        bool offline=false;
        const auto fetch=[&](const std::string& url,const Manager::Cancel&){
            Skinventory::HttpResponse response;
            if(offline){response.networkUnavailable=true;return response;}
            response.status_code=200;
            if(url==Distribution::LatestApi){
                response.body=nlohmann::json{{"id",10},{"tag_name","v1"},{"draft",false},{"prerelease",false},
                    {"assets",nlohmann::json::array({
                        {{"name","GW2Live.dll"},{"id",20},{"size",binary.size()},{"state","uploaded"}},
                        {{"name","GW2Live.dll.sha256"},{"id",21},{"size",ChecksumBytes},{"state","uploaded"}}
                    })}}.dump();
            }else{
                assert(url==Distribution::Url("v1","GW2Live.dll.sha256"));
                response.body=Digest(binary)+"  GW2Live.dll\n";
            }
            return response;
        };
        const Manager::Cancel running=[] {return false;};
        Manager manager(dir,fetch);manager.Prepare();
        Reject(reason,[&]{manager.Activate(running);});
        assert(manager.Status().activationFailure==reason&&!manager.Status().active);
        manager.Check(running);
        assert(manager.Status().activationFailure==reason&&manager.Status().updateAvailable&&!manager.Status().active);
        offline=true;
        Reject("distribution_unavailable",[&]{manager.Check(running);});
        assert(manager.Status().activationFailure==reason&&manager.Status().offline&&!manager.Status().active);
        assert(manager.Status().selected==id);
        manager.Shutdown();
    };
    exercise("tampered-binary","binary_digest",[&](const fs::path& installed){
        auto damaged=std::string(binary);damaged.back()^=1;
        const auto file=installed/L"GW2Live.dll";Require(DeleteFileW(file.c_str())!=FALSE,"fixture_damage");
        WriteNew(file,damaged,MaxBinary);
    });
    exercise("incomplete-version","file_open",[](const fs::path& installed){
        Require(DeleteFileW((installed/L"GW2Live.dll").c_str())!=FALSE,"fixture_damage");
    });
    std::cout<<"Actual mapping rejects damaged binary and missing file\n";
}
void Parent(const fs::path& source,bool synthetic,std::string_view commit,std::string_view expectedDigest,unsigned minor=0,bool configuration=false,bool initial=false,bool storage=false,bool material=false,bool pets=false,bool wallet=false,bool vault=false){
    auto temp=fs::temp_directory_path();
    std::wstring longPath(32768,L'\0');
    const DWORD n=GetLongPathNameW(temp.c_str(),longPath.data(),static_cast<DWORD>(longPath.size()));
    Require(n>0&&n<longPath.size(),"fixture_temp");longPath.resize(n);
    const auto root=fs::path(longPath)/(L"ae-live-module-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
    Require(fs::create_directory(root),"fixture_root");
    struct Cleanup {fs::path path;~Cleanup(){std::error_code ec;fs::remove_all(path,ec);}} cleanup{root};
    const auto binary=ReadFixture(source);ValidatePe(binary);
    if(!synthetic)Require(Digest(binary)==expectedDigest,"qualified_binary_digest");
    const Expected expected{minor,minor==4?LocationMask:minor==3?AppearanceMask:minor==2?
        (vault?ScopedVaultMask:wallet?ScopedWalletMask:pets?ScopedPetMask:material?ScopedMaterialMask:storage?ScopedStorageMask:initial?ScopedInitialMask:configuration?ScopedConfigurationMask:std::uint64_t(GWL_CAP_BENIGN_ECHO)):std::uint64_t(GWL_CAP_BENIGN_ECHO),std::string(commit)};
    const auto first=FixtureIdentity(1,binary),next=FixtureIdentity(2,binary);
    WriteNew(root/"fixture.bin",binary,MaxBinary);
    WriteNew(root/"expected.json",nlohmann::json{{"minor",expected.minor},{"mask",expected.mask},{"commit",expected.commit}}.dump(),MaxMetadata);
    const Manager::Cancel running=[] {return false;};
    auto offline=[](const std::string&,const Manager::Cancel&){Skinventory::HttpResponse r;r.networkUnavailable=true;return r;};
    {
        // The ordinary manager path, with no private qualification trust.
        Manager manager(root,offline);manager.Prepare();manager.SetEnabled(true);
        Reject("manual_dll_missing",[&]{manager.ImportManual(running);});
        WriteNew(manager.CompanionFolder()/"GW2Live.dll",binary,MaxBinary);
        manager.ImportManual(running);manager.Activate(running);
        assert(manager.Status().selected==first&&manager.Status().active&&GetModuleHandleW(L"GW2Live.dll"));
        manager.Shutdown();
    }
    {
        auto crashed=SpawnChild(root,L"--crash",2,synthetic);AwaitChild(crashed,73);
        InstallLock lock(root);StateStore store(lock.StatePath());const auto state=store.Current();
        assert(state.selected==first&&!state.previous);
        auto orphan=lock.Open(next);orphan.Verify(next);
    }
    RunChild(root,1,synthetic);
    {
        InstallLock lock(root);StateStore store(lock.StatePath());
        assert(store.Current().selected==next&&PruneExitedProcesses(store)==1);
        ModuleOwner current;assert(current.Start(lock,store)&&current.SelectedIdentity()==next);assert(current.StopCooperatively()==ModuleOwner::StopResult::Stopped);store.ReleaseUnmappedProcess(CurrentProcess());
    }
    for(unsigned run=0;run<2;++run){
        RunChild(root,2,synthetic);
        InstallLock lock(root);StateStore store(lock.StatePath());
        assert(PruneExitedProcesses(store)==0&&store.Current().selected==next);
    }
    ConcurrentProcesses(root/"overlap",binary,expected,synthetic);
    NegativeMapping(root/"negative",binary);

    const auto managerRoot=root/"manager";assert(fs::create_directory(managerRoot));
    std::map<std::string,std::string> assets;
    auto publish=[&](uint64_t release,uint64_t asset,const std::string& tag){
        const auto checksum=Digest(binary)+"  GW2Live.dll\n";
        assets[std::string(Distribution::LatestApi)]=nlohmann::json{{"id",release},{"tag_name",tag},{"draft",false},{"prerelease",false},
            {"assets",nlohmann::json::array({
                {{"name","GW2Live.dll"},{"id",asset},{"size",binary.size()},{"state","uploaded"}},
                {{"name","GW2Live.dll.sha256"},{"id",asset+1},{"size",ChecksumBytes},{"state","uploaded"}}
            })}}.dump();
        assets[Distribution::Url(tag,"GW2Live.dll")]=binary;
        assets[Distribution::Url(tag,"GW2Live.dll.sha256")]=checksum;
    };
    publish(10,20,"v1");
    bool cancelRequested=false,cancelOnBinary=false;unsigned binaryRequests=0;
    const auto fetch=[&](const std::string& url,const Manager::Cancel& cancel){
        if(cancel())return Skinventory::HttpResponse{}.CancelledResult();
        if(Distribution::Parse(url)==Distribution::Asset::Binary){++binaryRequests;if(cancelOnBinary)cancelRequested=true;}
        auto it=assets.find(url);
        if(it==assets.end())return Skinventory::HttpResponse{404,{}};
        return Skinventory::HttpResponse{200,it->second};
    };
    Manager manager(managerRoot,fetch);manager.Prepare();manager.SetEnabled(true);
    const auto inbox=manager.CompanionFolder()/"GW2Live.dll";
    WriteNew(inbox,"not a PE",MaxBinary);
    Reject("binary_pe",[&]{manager.ImportManual(running);});assert(!manager.Status().installed);
    Require(DeleteFileW(inbox.c_str())!=FALSE,"fixture_damage");WriteNew(inbox,binary,MaxBinary);
    manager.ImportManual(running);
    assert(manager.Status().selected==first&&manager.Status().active);
    // Change the local bytes without changing the executable's mapped sections.
    auto replacement=binary+"fixture-overlay";
    Require(DeleteFileW(inbox.c_str())!=FALSE,"fixture_damage");WriteNew(inbox,replacement,MaxBinary);
    manager.ImportManual(running);const Identity localReplacement{0,0,Digest(replacement)};
    assert(manager.Status().selected==localReplacement&&manager.Status().active);
    assert(!Exists(managerRoot/"live"/"installed"/fs::u8path(VersionDirectory(first))));
    manager.Check(running);assert(manager.Status().updateAvailable&&manager.Status().selected==localReplacement&&manager.Status().active&&binaryRequests==0);
    const auto approved=*manager.Status().candidate;
    publish(11,22,"v2");Reject("candidate_changed",[&]{manager.Install(approved,running);});
    assert(binaryRequests==0&&manager.Status().selected==localReplacement&&manager.Status().active);
    publish(10,20,"v1");manager.Check(running);manager.Install(*manager.Status().candidate,running);
    assert(manager.Status().selected==approved.id&&manager.Status().active&&manager.MappedIdentity()==approved.id);
    publish(11,22,"v2");manager.Check(running);const auto second=*manager.Status().candidate;
    assets.erase(Distribution::Url("v2","GW2Live.dll"));
    Reject("distribution_unavailable",[&]{manager.Install(second,running);});
    assert(manager.Status().selected==approved.id);
    publish(11,22,"v2");manager.Check(running);cancelOnBinary=true;
    const Manager::Cancel cancelling=[&]{return cancelRequested;};
    Reject("cancelled",[&]{manager.Install(second,cancelling);});
    assert(cancelRequested&&manager.Status().selected==approved.id&&manager.Status().active);
    cancelRequested=false;cancelOnBinary=false;manager.Check(running);
    assets[Distribution::Url("v2","GW2Live.dll")].back()^=1;
    Reject("binary_digest",[&]{manager.Install(second,running);});
    assert(manager.Status().selected==approved.id);
    publish(11,22,"v2");manager.Check(running);manager.Install(second,running);
    assert(manager.Status().selected==second.id&&manager.Status().active&&manager.MappedIdentity()==second.id);
    assert(!Exists(managerRoot/"live"/"installed"/fs::u8path(VersionDirectory(approved.id))));
    for(unsigned cycle=0;cycle<10;++cycle){
        manager.SetEnabled(false);assert(!manager.Status().active&&!GetModuleHandleW(L"GW2Live.dll"));
        manager.SetEnabled(true);assert(manager.Status().active&&manager.MappedIdentity()==second.id);
    }
    manager.Remove();assert(!manager.Status().installed&&!manager.Status().active&&!GetModuleHandleW(L"GW2Live.dll"));manager.Shutdown();
    fs::path ledger;
    {
        InstallLock lock(managerRoot);ledger=lock.StatePath();StateStore store(ledger);
        assert(!store.Current().selected&&lock.CleanupUnprotected(store)==0);
        assert(fs::is_empty(managerRoot/"live"/"installed")&&Exists(inbox));
    }
    Require(DeleteFileW(ledger.c_str())!=FALSE,"fixture_missing_state");
    {InstallLock lock(managerRoot);assert(!lock.CanInitialize());}
    bool resetRejected=false;
    try{Manager reopened(managerRoot,fetch);reopened.Prepare();}catch(const std::exception&){resetRejected=true;}
    assert(resetRejected&&!Exists(ledger));
    std::cout<<"Ordinary local and GitHub installation, protected mapping, BUSY drainage and dynamic lifecycle passed\n";
}
}
int wmain(int argc,wchar_t** argv){
    try{
        if(argc==5&&(std::wstring_view(argv[1])==L"--child"||std::wstring_view(argv[1])==L"--crash"||std::wstring_view(argv[1])==L"--overlap")){
            const std::wstring_view kind=argv[4];
            Require(kind==L"synthetic"||kind==L"qualified","fixture_arguments");
            const auto sequence=Number(NarrowAscii(argv[3]));
            if(std::wstring_view(argv[1])==L"--crash")CrashAfterPromotion(fs::path(argv[2]));
            else if(std::wstring_view(argv[1])==L"--overlap")Overlap(fs::path(argv[2]),sequence,kind==L"synthetic");
            else Child(fs::path(argv[2]),sequence,kind==L"synthetic");
        }else if(argc==5&&(std::wstring_view(argv[1])==L"--qualified"||std::wstring_view(argv[1])==L"--qualified-typed"||std::wstring_view(argv[1])==L"--qualified-scoped"||std::wstring_view(argv[1])==L"--qualified-configuration"||std::wstring_view(argv[1])==L"--qualified-initial"||std::wstring_view(argv[1])==L"--qualified-storage"||std::wstring_view(argv[1])==L"--qualified-material"||std::wstring_view(argv[1])==L"--qualified-pets"||std::wstring_view(argv[1])==L"--qualified-wallet"||std::wstring_view(argv[1])==L"--qualified-vault"||std::wstring_view(argv[1])==L"--qualified-appearance"||std::wstring_view(argv[1])==L"--qualified-location")){
            // Only for a separately authorized private execution using
            // independently pinned qualified binary bytes and commit.
            const auto commit=NarrowAscii(argv[3]),digest=NarrowAscii(argv[4]);
            Require(commit.size()==40&&digest.size()==64,"fixture_arguments");
            const std::wstring_view mode=argv[1];
            const bool configuration=mode==L"--qualified-configuration";
            const bool initial=mode==L"--qualified-initial";
            const bool storage=mode==L"--qualified-storage";
            const bool material=mode==L"--qualified-material";
            const bool pets=mode==L"--qualified-pets";
            const bool wallet=mode==L"--qualified-wallet";
            const bool vault=mode==L"--qualified-vault";
            Parent(fs::path(argv[2]),false,commit,digest,mode==L"--qualified-location"?4u:mode==L"--qualified-appearance"?3u:(vault||wallet||pets||material||storage||initial||configuration||mode==L"--qualified-scoped")?2u:mode==L"--qualified-typed"?1u:0u,configuration,initial,storage,material,pets,wallet,vault);
        }else if(argc==3&&(std::wstring_view(argv[1])==L"--typed-fixture"||std::wstring_view(argv[1])==L"--scoped-fixture")){
            Parent(fs::path(argv[2]),true,std::string(40,'0'),{},std::wstring_view(argv[1])==L"--scoped-fixture"?2u:1u);
        }else{
            Require(argc==2,"fixture_arguments");Parent(fs::path(argv[1]),true,std::string(40,'0'),{});
        }
        return 0;
    }catch(const std::exception& e){std::cerr<<"Live module qualification: "<<e.what()<<'\n';return 1;}
}
