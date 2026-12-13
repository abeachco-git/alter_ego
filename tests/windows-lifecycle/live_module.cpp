// Actual Windows mapping qualification. All signing keys are ephemeral
// test-process keys; no private key or production trust is persisted.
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
std::string Hex(std::string_view bytes){
    constexpr char digits[]="0123456789abcdef";
    std::string result;result.reserve(bytes.size()*2);
    for(unsigned char c:bytes){result.push_back(digits[c>>4]);result.push_back(digits[c&15]);}
    return result;
}
class Signer {
    BCRYPT_ALG_HANDLE algorithm_=nullptr;
    BCRYPT_KEY_HANDLE key_=nullptr;
public:
    Signer(){
        Require(BCryptOpenAlgorithmProvider(&algorithm_,BCRYPT_ECDSA_P256_ALGORITHM,nullptr,0)==0,"fixture_algorithm");
        try{
            Require(BCryptGenerateKeyPair(algorithm_,&key_,256,0)==0,"fixture_key");
            Require(BCryptFinalizeKeyPair(key_,0)==0,"fixture_key");
        }catch(...){
            if(key_)BCryptDestroyKey(key_);
            BCryptCloseAlgorithmProvider(algorithm_,0);throw;
        }
    }
    ~Signer(){if(key_)BCryptDestroyKey(key_);if(algorithm_)BCryptCloseAlgorithmProvider(algorithm_,0);}
    Signer(const Signer&)=delete;
    Signer& operator=(const Signer&)=delete;
    std::string Public(){
        std::array<UCHAR,sizeof(BCRYPT_ECCKEY_BLOB)+64> blob{};ULONG n=0;
        Require(BCryptExportKey(key_,nullptr,BCRYPT_ECCPUBLIC_BLOB,blob.data(),
            static_cast<ULONG>(blob.size()),&n,0)==0&&n==blob.size(),"fixture_public");
        BCRYPT_ECCKEY_BLOB header{};std::memcpy(&header,blob.data(),sizeof(header));
        Require(header.dwMagic==BCRYPT_ECDSA_PUBLIC_P256_MAGIC&&header.cbKey==32,"fixture_public");
        return {reinterpret_cast<const char*>(blob.data()+sizeof(header)),64};
    }
    SignedMetadata Sign(std::string bytes){
        auto digest=DecodeHex(Digest(bytes),64);
        std::string signature(64,'\0');ULONG n=0;
        Require(BCryptSignHash(key_,nullptr,reinterpret_cast<PUCHAR>(digest.data()),
            static_cast<ULONG>(digest.size()),reinterpret_cast<PUCHAR>(signature.data()),
            static_cast<ULONG>(signature.size()),&n,0)==0&&n==64,"fixture_signature");
        return {std::move(bytes),std::move(signature)};
    }
};
std::string PolicyText(std::uint64_t revision,const std::string& releaseKey,std::string_view revoked){
    return "schema=1\nproduct=GW2Live-policy\nrevision="+std::to_string(revision)+
        "\nepoch=1\nminimum_sequence=1\nkeys="+Hex(releaseKey)+"\nrevoked="+std::string(revoked)+"\n";
}
std::string ManifestText(std::uint64_t sequence,const std::string& key,std::string_view binary,std::string_view commit,unsigned minor=0,bool configuration=false,bool initial=false,bool storage=false,bool material=false,bool pets=false,bool wallet=false,bool vault=false){
    Require(minor<=4&&(!(configuration||initial||storage||material||pets||wallet||vault)||minor==2)&&unsigned(configuration)+unsigned(initial)+unsigned(storage)+unsigned(material)+unsigned(pets)+unsigned(wallet)+unsigned(vault)<=1,"fixture_abi");
    return std::string("schema=1\nproduct=GW2Live\nversion=0.1.0\nabi=1.")+std::to_string(minor)+
        "\narchitecture=windows-x64\ncapability="+(minor==4?"location-1-16255":minor==3?"appearance-1-8063":minor==2?(vault?"scoped-1-3967":wallet?"scoped-1-3455":pets?"scoped-1-3199":material?"scoped-1-2175":storage?"scoped-1-2111":initial?"scoped-1-2063":configuration?"scoped-1-7":"scoped-1-1"):minor==1?"typed-1-1":"benign-1")+"\nfilename=GW2Live.dll\nsize="+std::to_string(binary.size())+
        "\nsha256="+Digest(binary)+"\ncommit="+std::string(commit)+
        "\nepoch=1\nsequence="+std::to_string(sequence)+"\nkey="+Digest(key)+"\npolicy=1\n";
}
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
std::wstring WideAscii(std::string_view value){
    std::wstring result;for(unsigned char c:value){Require(c<128,"fixture_ascii");result.push_back(static_cast<wchar_t>(c));}return result;
}
std::string NarrowAscii(std::wstring_view value){
    std::string result;for(wchar_t c:value){Require(static_cast<std::uint32_t>(c)<128,"fixture_ascii");result.push_back(static_cast<char>(c));}return result;
}
std::wstring Quote(const std::wstring& value){
    Require(value.find(L'"')==std::wstring::npos&&!value.empty()&&value.back()!=L'\\',"fixture_argument");
    return L"\""+value+L"\"";
}
Handle SpawnChild(const fs::path& root,const TrustFloor& trust,std::wstring_view mode,std::uint64_t sequence,bool synthetic){
    Require(mode==L"--child"||mode==L"--crash"||mode==L"--overlap","fixture_mode");
    const auto exe=ExecutablePath();
    std::wstring command=Quote(exe)+L" "+std::wstring(mode)+L" "+Quote(root.native())+L" "+
        WideAscii(Hex(trust.root))+L" "+WideAscii(trust.floor.policyDigest)+L" "+std::to_wstring(sequence)+
        (synthetic?L" synthetic":L" qualified");
    STARTUPINFOW startup{};startup.cb=sizeof(startup);PROCESS_INFORMATION process{};
    Require(CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&startup,&process)!=FALSE,"fixture_child");
    Handle child(process.hProcess),thread(process.hThread);
    return child;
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
void RunChild(const fs::path& root,const TrustFloor& trust,std::uint64_t sequence,bool synthetic){
    auto child=SpawnChild(root,trust,L"--child",sequence,synthetic);
    AwaitChild(child,0);
}
void CrashAfterPromotion(const fs::path& root,const TrustFloor& trust){
    InstallLock lock(root);StateStore store(lock.StatePath(),trust);
    SignedMetadata next{ReadFixture(root/L"next.txt"),ReadFixture(root/L"next.sig")};
    const auto binary=ReadFixture(root/L"fixture.bin");
    store.Select(next,binary,Intent::Install,[&](const Manifest& m){
        lock.Promote(m,next,binary);
        // Simulate abrupt process loss before the durable selected-state
        // transaction commits, without invoking C++ stack unwinding.
        ExitProcess(73);
    });
    throw std::runtime_error("fixture_crash_not_reached");
}
void Exercise(ModuleOwner& owner,bool synthetic){
    std::uint64_t result=0;
    assert(owner.EchoForQualification(123,result)==GWL_OK&&result==123);
    // Unadvertised reads must not inspect gameplay context. An authenticated
    // configuration candidate must fail closed outside the game.
    auto forbidden=[]()->std::optional<GWL_Context>{assert(false&&"unadvertised read");return {};};
    GWL_Request request{};
    const auto mask=owner.Capabilities();
    // The fixture exercises both authenticated scoped and appearance contracts.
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
void Overlap(const fs::path& root,const TrustFloor& trust,std::uint64_t sequence,bool synthetic){
    ModuleOwner owner;
    {
        InstallLock lock(root);StateStore store(lock.StatePath(),trust);
        assert(owner.Start(lock,store)&&owner.SelectedIdentity()->sequence==sequence);
    }
    const auto suffix=std::to_string(sequence);
    WriteNew(root/fs::u8path("ready-"+suffix),"ready",16);
    WaitMarker(root/fs::u8path("exit-"+suffix));
    // Removal must not disturb an existing process selection or mapping.
    std::uint64_t result=0;
    assert(owner.EchoForQualification(19,result)==GWL_OK&&result==19);
    Exercise(owner,synthetic);
    {
        InstallLock lock(root);StateStore store(lock.StatePath(),trust);
        assert(!store.Current().state.selected);
        assert(owner.Start(lock,store)&&owner.SelectedIdentity()->sequence==sequence);
    }
    Exercise(owner,synthetic);
}
void ConcurrentProcesses(const fs::path& root,const TrustFloor& trust,const SignedMetadata& bootstrap,
                         const SignedMetadata& first,const SignedMetadata& next,std::string_view binary,bool synthetic){
    Require(fs::create_directory(root),"fixture_root");
    const auto id1=Identify(ParseManifest(first.bytes)),id2=Identify(ParseManifest(next.bytes));
    const auto path1=root/"live"/"versions"/fs::u8path(VersionDirectory(id1));
    const auto path2=root/"live"/"versions"/fs::u8path(VersionDirectory(id2));
    {
        InstallLock lock(root);StateStore store(lock.StatePath(),trust,bootstrap);
        store.Select(first,binary,Intent::Install,[&](const Manifest& m){lock.Promote(m,first,binary);});
    }
    auto old=SpawnChild(root,trust,L"--overlap",1,synthetic);
    WaitMarker(root/"ready-1");
    {
        InstallLock lock(root);StateStore store(lock.StatePath(),trust);
        // Real independent child is using sequence 1 while this process
        // commits sequence 2. No replacing a mapped DLL.
        store.Select(next,binary,Intent::Install,[&](const Manifest& m){lock.Promote(m,next,binary);});
        assert(PruneExitedProcesses(store)==0);
        assert(lock.CleanupUnprotected(store)==0);
    }
    auto fresh=SpawnChild(root,trust,L"--overlap",2,synthetic);
    WaitMarker(root/"ready-2");
    {
        InstallLock lock(root);StateStore store(lock.StatePath(),trust);
        store.Remove();
        assert(PruneExitedProcesses(store)==0);
        assert(store.ProtectedVersions().size()==2);
        assert(lock.CleanupUnprotected(store)==0&&Exists(path1)&&Exists(path2));
        // An unknown directory is not a cleanup target.
        const auto unknown=root/"live"/"versions"/"unrecognized";
        Require(fs::create_directory(unknown),"fixture_root");
        WriteNew(unknown/"keep.txt","preserve",32);
    }
    WriteNew(root/"exit-1","exit",16);AwaitChild(old,0);
    {
        InstallLock lock(root);StateStore store(lock.StatePath(),trust);
        assert(PruneExitedProcesses(store)==1);
        assert(lock.CleanupUnprotected(store)==1&&!Exists(path1)&&Exists(path2));
    }
    WriteNew(root/"exit-2","exit",16);AwaitChild(fresh,0);
    {
        InstallLock lock(root);StateStore store(lock.StatePath(),trust);
        assert(PruneExitedProcesses(store)==1);
        assert(lock.CleanupUnprotected(store)==1&&!Exists(path2));
        assert(Exists(root/"live"/"versions"/"unrecognized"/"keep.txt"));
        const auto saved=store.Current().state;
        assert(!saved.selected&&!saved.previous&&saved.highSequence==2&&saved.highDigest==id2.digest);
    }
    std::cout<<"Concurrent mapped versions, pending removal, process restart and protected cleanup passed\n";
}
struct Resources {
    DWORD handles=0,threads=0;SIZE_T privateBytes=0;
    unsigned ownedHandles=0,algorithms=0,keys=0,closeFailures=0;
    std::vector<DWORD> threadIds;
};
Resources SampleResources(){
    Resources sample;
    sample.ownedHandles=Handle::FixtureLive();
    sample.algorithms=CngQualification::algorithms.load();
    sample.keys=CngQualification::keys.load();
    sample.closeFailures=Handle::FixtureCloseFailures()+CngQualification::closeFailures.load();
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
        <<" cng_algorithms="<<sample.algorithms<<" cng_keys="<<sample.keys
        <<" close_failures="<<sample.closeFailures<<" thread_ids=";
    for(const auto id:sample.threadIds)std::cerr<<id<<',';
    std::cerr<<'\n'<<std::flush;
}
long long ElapsedUs(std::chrono::steady_clock::time_point began){
    return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-began).count();
}
void Child(const fs::path& root,const TrustFloor& trust,std::uint64_t sequence,bool synthetic){
    const SignedMetadata bootstrap{ReadFixture(root/L"bootstrap.txt"),ReadFixture(root/L"bootstrap.sig")};
    const SignedMetadata current=sequence==1?bootstrap:
        SignedMetadata{ReadFixture(root/L"revoke.txt"),ReadFixture(root/L"revoke.sig")};
    const Manager::Cancel running=[] {return false;};
    enum class PolicyResponse { Invalid,Rejected,Offline,Valid };
    auto mode=PolicyResponse::Invalid;
    unsigned requests=0;
    auto fetch=[&](const std::string& url,const Manager::Cancel& cancel){
        ++requests;
        assert(!GetModuleHandleW(L"GW2Live.dll"));
        if(cancel())return Skinventory::HttpResponse{}.CancelledResult();
        if(mode==PolicyResponse::Rejected)return Skinventory::HttpResponse{};
        if(mode==PolicyResponse::Offline){
            Skinventory::HttpResponse response;response.networkUnavailable=true;return response;
        }
        const auto asset=Distribution::Parse(url).asset;
        if(asset==Distribution::Asset::Policy)return Skinventory::HttpResponse{200,current.bytes};
        if(asset==Distribution::Asset::PolicySignature){
            auto sig=current.signature;
            if(mode==PolicyResponse::Invalid)sig[0]^=1;
            return Skinventory::HttpResponse{200,std::move(sig)};
        }
        return Skinventory::HttpResponse{404,{}};
    };
    {
        Manager manager(root,trust,bootstrap,fetch);
        const auto prepareBegan=std::chrono::steady_clock::now();
        manager.Prepare();
        std::cout<<"Installed local preparation: "<<ElapsedUs(prepareBegan)<<" us\n";
        assert(requests==0&&!manager.Status().active&&!GetModuleHandleW(L"GW2Live.dll"));
        try{manager.Check(running);assert(false);}catch(const std::runtime_error& ex){assert(std::string_view(ex.what())=="policy_signature");}
        assert(!manager.Status().active&&!GetModuleHandleW(L"GW2Live.dll"));
        mode=PolicyResponse::Rejected;
        try{manager.Check(running);assert(false);}catch(const std::runtime_error& ex){assert(std::string_view(ex.what())=="distribution_rejected");}
        assert(!manager.Status().active&&!GetModuleHandleW(L"GW2Live.dll"));
        mode=PolicyResponse::Offline;
        const auto checkBegan=std::chrono::steady_clock::now();
        try{manager.Check(running);assert(false);}catch(const std::runtime_error& ex){assert(std::string_view(ex.what())=="distribution_unavailable");}
        assert(manager.Status().active&&manager.Status().offline&&GetModuleHandleW(L"GW2Live.dll"));
        std::cout<<"Offline authenticated activation: "<<ElapsedUs(checkBegan)<<" us\n";
        const auto shutdownBegan=std::chrono::steady_clock::now();
        manager.Shutdown();assert(!GetModuleHandleW(L"GW2Live.dll"));
        std::cout<<"Cooperative manager shutdown: "<<ElapsedUs(shutdownBegan)<<" us\n";
    }
    {
        mode=PolicyResponse::Valid;
        Manager manager(root,trust,bootstrap,fetch);manager.Prepare();
        assert(!manager.Status().active&&!GetModuleHandleW(L"GW2Live.dll"));
        try{manager.Check(running);assert(false);}catch(const std::runtime_error& ex){assert(std::string_view(ex.what())=="distribution_unavailable");}
        assert(manager.Status().active&&GetModuleHandleW(L"GW2Live.dll"));
        manager.Shutdown();assert(!GetModuleHandleW(L"GW2Live.dll"));
    }
    const auto before=SampleResources();
    const auto cyclesBegan=std::chrono::steady_clock::now();
    for(unsigned cycle=0;cycle<10;++cycle){
        ModuleOwner owner;
        {
            InstallLock lock(root);StateStore store(lock.StatePath(),trust);
            assert(owner.Start(lock,store));
            assert(owner.SelectedIdentity()&&owner.SelectedIdentity()->sequence==sequence);
        }
        Exercise(owner,synthetic);
    }
    const auto elapsed=ElapsedUs(cyclesBegan);
    const auto after=SampleResources();
    const bool ownedBalanced=before.ownedHandles==0&&after.ownedHandles==0&&
        before.algorithms==0&&after.algorithms==0&&before.keys==0&&after.keys==0&&
        before.closeFailures==0&&after.closeFailures==0;
    if(before.handles!=after.handles||before.threads!=after.threads||!ownedBalanced){
        // Preserve the first failing comparison. Subsequent observations are
        // diagnostic only: no retries, waits, or changed acceptance threshold.
        std::cerr<<"Resource mismatch: sequence="<<sequence<<" synthetic="<<synthetic
            <<" cycles=10 elapsed_us="<<elapsed<<'\n'<<std::flush;
        ReportResources("before",before);
        ReportResources("after",after);
        for(unsigned sample=0;sample<3;++sample){
            ReportResources("immediate diagnostic",SampleResources());
        }
    }
    assert(before.handles==after.handles&&before.threads==after.threads);
    assert(ownedBalanced);
    std::cout<<"Owned resource balance: Win32 "<<before.ownedHandles<<" -> "<<after.ownedHandles
        <<"; CNG algorithms "<<before.algorithms<<" -> "<<after.algorithms
        <<"; CNG keys "<<before.keys<<" -> "<<after.keys<<"; close failures "<<after.closeFailures<<'\n';
    std::cout<<"Ten verified map/echo/unmap cycles: "<<elapsed<<" us; handles "<<before.handles<<" -> "<<after.handles
        <<"; threads "<<before.threads<<" -> "<<after.threads<<"; private bytes "<<before.privateBytes<<" -> "<<after.privateBytes<<'\n';
    if(sequence==1){
        ModuleOwner owner;
        {
            InstallLock lock(root);StateStore store(lock.StatePath(),trust);
            assert(owner.Start(lock,store));
            SignedMetadata next{ReadFixture(root/L"next.txt"),ReadFixture(root/L"next.sig")};
            const auto binary=ReadFixture(root/L"fixture.bin");
            store.Select(next,binary,Intent::Install,[&](const Manifest& m){lock.Promote(m,next,binary);});
            assert(store.Current().state.selected->sequence==2);
            assert(owner.SelectedIdentity()->sequence==1);
        }
        Exercise(owner,synthetic);
        {
            InstallLock lock(root);StateStore store(lock.StatePath(),trust);
            assert(owner.Start(lock,store)&&owner.SelectedIdentity()->sequence==1);
            SignedMetadata revoked{ReadFixture(root/L"revoke.txt"),ReadFixture(root/L"revoke.sig")};
            const auto policy=store.UpdatePolicy(revoked);
            assert(!owner.Revalidate(policy));
            // Forced first BUSY from synthetic fixture must be cooperatively
            // retried now, not on a future network check.
            assert(!GetModuleHandleW(L"GW2Live.dll"));
            std::uint64_t out=0;
            assert(owner.EchoForQualification(1,out)==GWL_STOPPING);
        }
        assert(owner.Stop()==ModuleOwner::StopResult::Stopped);
        assert(!GetModuleHandleW(L"GW2Live.dll"));
        {
            InstallLock lock(root);StateStore store(lock.StatePath(),trust);
            try{owner.Start(lock,store);assert(false&&"revoked selection mapped");}
            catch(const std::runtime_error& e){assert(std::string_view(e.what())=="revoked_release");}
            assert(!GetModuleHandleW(L"GW2Live.dll"));
        }
    }
    if(sequence==2){
        // A real mapped module drains on disable; updates remain independent.
        // Enabling again cannot reactivate on this process or Nexus reload.
        mode=PolicyResponse::Offline;
        Manager manager(root,trust,bootstrap,fetch);manager.Prepare();
        try{manager.Check(running);assert(false);}catch(const std::runtime_error& ex){assert(std::string_view(ex.what())=="distribution_unavailable");}
        assert(manager.Status().active&&GetModuleHandleW(L"GW2Live.dll"));
        const auto selected=manager.Status().selected;
        manager.SetEnabled(false);
        assert(!manager.Status().enabled&&!manager.Status().active&&manager.Status().installed&&manager.Status().selected==selected);
        assert(!GetModuleHandleW(L"GW2Live.dll"));
        const auto previousRequests=requests;
        try{manager.Check(running);assert(false);}catch(const std::runtime_error& ex){assert(std::string_view(ex.what())=="distribution_unavailable");}
        assert(requests>previousRequests&&!manager.Status().active&&!GetModuleHandleW(L"GW2Live.dll"));
        manager.SetEnabled(true);
        assert(manager.Status().enabled&&manager.Status().restartRequired&&!manager.Status().active);
        manager.Shutdown();
        Manager reloaded(root,trust,bootstrap,fetch);reloaded.Prepare();
        try{reloaded.Check(running);assert(false);}catch(const std::runtime_error& ex){assert(std::string_view(ex.what())=="distribution_unavailable");}
        assert(reloaded.Status().enabled&&reloaded.Status().restartRequired&&!reloaded.Status().active&&!GetModuleHandleW(L"GW2Live.dll"));
        reloaded.Shutdown();
    }
    std::cout<<"Actual module process sequence "<<sequence<<" passed\n";
}
// Exercise the real Windows loader boundary with exact signed bytes, then
// corrupt only our isolated test installation. No damaged code is mapped.
void NegativeMapping(const fs::path& root,const TrustFloor& trust,const SignedMetadata& bootstrap,
                     Signer& signer,const std::string& release,std::string_view binary,std::string_view commit){
    Require(fs::create_directory(root),"fixture_root");
    const auto good=signer.Sign(ManifestText(1,release,binary,commit));
    std::string wrongCommit(commit);wrongCommit[0]=wrongCommit[0]=='0'?'1':'0';
    const auto wrong=signer.Sign(ManifestText(1,release,binary,wrongCommit));
    auto exercise=[&](const char* name,const SignedMetadata& pair,const char* expected,auto damage){
        const auto dir=root/name;Require(fs::create_directory(dir),"fixture_root");
        InstallLock lock(dir);StateStore store(lock.StatePath(),trust,bootstrap);
        const auto id=Identify(ParseManifest(pair.bytes));
        store.Select(pair,binary,Intent::Install,[&](const Manifest& m){lock.Promote(m,pair,binary);});
        const auto installed=dir/"live"/"versions"/fs::u8path(VersionDirectory(id));
        damage(installed);
        ModuleOwner owner;bool rejected=false;
        try{owner.Start(lock,store);}catch(const std::runtime_error& e){
            rejected=std::string_view(e.what())==expected;
            if(!rejected)throw;
        }
        assert(rejected&&!GetModuleHandleW(L"GW2Live.dll"));
        assert(owner.Stop()==ModuleOwner::StopResult::Stopped);
        assert(store.Current().state.selected==id);
    };
    const auto noDamage=[](const fs::path&){};
    exercise("wrong-interface-identity",wrong,"interface_identity",noDamage);
    exercise("tampered-binary",good,"binary_digest",[&](const fs::path& installed){
        auto damaged=std::string(binary);damaged.back()^=1;
        const auto file=installed/L"GW2Live.dll";
        Require(DeleteFileW(file.c_str())!=FALSE,"fixture_damage");
        WriteNew(file,damaged,MaxBinary);
    });
    exercise("tampered-signature",good,"signature",[&](const fs::path& installed){
        auto damaged=good.signature;damaged.front()^=1;
        const auto file=installed/L"manifest.sig";
        Require(DeleteFileW(file.c_str())!=FALSE,"fixture_damage");
        WriteNew(file,damaged,64);
    });
    exercise("incomplete-version",good,"file_open",[](const fs::path& installed){
        Require(DeleteFileW((installed/L"GW2Live.dll").c_str())!=FALSE,"fixture_damage");
    });
    std::cout<<"Actual mapping rejects incompatible identity, damaged binary/signature and missing file\n";
}
void Parent(const fs::path& source,bool synthetic,std::string_view commit,std::string_view expectedDigest,unsigned minor=0,bool configuration=false,bool initial=false,bool storage=false,bool material=false,bool pets=false,bool wallet=false,bool vault=false){
    auto temp=fs::temp_directory_path();
    std::wstring longPath(32768,L'\0');
    const DWORD n=GetLongPathNameW(temp.c_str(),longPath.data(),static_cast<DWORD>(longPath.size()));
    Require(n>0&&n<longPath.size(),"fixture_temp");longPath.resize(n);
    const auto root=fs::path(longPath)/(L"ae-live-module-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
    Require(fs::create_directory(root),"fixture_root");
    struct Cleanup {fs::path path;~Cleanup(){std::error_code ec;fs::remove_all(path,ec);}} cleanup{root};
    const auto binary=ReadFixture(source);
    if(!synthetic)Require(Digest(binary)==expectedDigest,"qualified_binary_digest");
    Signer rootSigner,releaseSigner;const auto release=releaseSigner.Public();
    const auto policy=rootSigner.Sign(PolicyText(1,release,"-"));
    const TrustFloor trust{BootstrapFloor(1,1,Digest(policy.bytes)),rootSigner.Public(),VerifyCng};
    const auto first=releaseSigner.Sign(ManifestText(1,release,binary,commit,minor,configuration,initial,storage,material,pets,wallet,vault));
    const auto next=releaseSigner.Sign(ManifestText(2,release,binary,commit,minor,configuration,initial,storage,material,pets,wallet,vault));
    const auto revoked=rootSigner.Sign(PolicyText(2,release,"1"));
    WriteNew(root/L"bootstrap.txt",policy.bytes,MaxMetadata);WriteNew(root/L"bootstrap.sig",policy.signature,64);
    WriteNew(root/L"next.txt",next.bytes,MaxMetadata);WriteNew(root/L"next.sig",next.signature,64);
    WriteNew(root/L"fixture.bin",binary,MaxBinary);
    WriteNew(root/L"revoke.txt",revoked.bytes,MaxMetadata);WriteNew(root/L"revoke.sig",revoked.signature,64);
    {
        InstallLock lock(root);StateStore store(lock.StatePath(),trust,policy);
        ModuleOwner absent;assert(!absent.Start(lock,store));
        assert(!GetModuleHandleW(L"GW2Live.dll"));
        store.Select(first,binary,Intent::Install,[&](const Manifest& m){lock.Promote(m,first,binary);});
        assert(!absent.Start(lock,store)); // installation cannot change this process
    }
    {
        auto crashed=SpawnChild(root,trust,L"--crash",2,synthetic);
        AwaitChild(crashed,73);
        InstallLock lock(root);StateStore store(lock.StatePath(),trust);
        // Atomic DB rollback preserves prior selected identity and high
        // watermark. Promoted orphan must be exact and reusable, not selected.
        const auto state=store.Current().state;
        assert(state.selected&&state.selected->sequence==1&&state.highSequence==1&&!state.previous);
        const auto m=ParseManifest(next.bytes);auto orphan=lock.Open(Identify(m));
        orphan.Compare(m,next);
    }
    RunChild(root,trust,1,synthetic);
    {
        InstallLock lock(root);StateStore store(lock.StatePath(),trust);
        assert(store.Current().state.selected->sequence==2);
        assert(PruneExitedProcesses(store)==1);
        ModuleOwner absent;assert(!absent.Start(lock,store));
    }
    RunChild(root,trust,2,synthetic);
    {
        InstallLock lock(root);StateStore store(lock.StatePath(),trust);
        assert(PruneExitedProcesses(store)==1);
        assert(store.Current().state.highSequence==2);
    }
    // A newly created game-process identity may activate after re-enable.
    RunChild(root,trust,2,synthetic);
    {
        InstallLock lock(root);StateStore store(lock.StatePath(),trust);
        assert(PruneExitedProcesses(store)==1&&store.Current().state.highSequence==2);
    }
    ConcurrentProcesses(root/"overlap",trust,policy,first,next,binary,synthetic);
    NegativeMapping(root/"negative",trust,policy,releaseSigner,release,binary,commit);
    // Isolated discovery/installation orchestration with the same exact
    // signed bytes and no production endpoint, network, or persisted key.
    const auto managerRoot=root/"manager";assert(fs::create_directory(managerRoot));
    const auto base=std::string(Distribution::Origin)+"download/";
    std::map<std::string,std::string> assets;
    auto setPair=[&](const std::string& tag,const std::string& stem,const SignedMetadata& pair){
        assets[base+tag+"/"+stem+".txt"]=pair.bytes;
        assets[base+tag+"/"+stem+".sig"]=pair.signature;
    };
    setPair("security-policy","policy",policy);setPair("binary-channel","manifest",first);
    setPair("e1-s1","manifest",first);assets[base+"e1-s1/GW2Live.dll"]=binary;
    bool cancelRequested=false,cancelOnBinary=false;
    const auto fetch=[&](const std::string& url,const Manager::Cancel& cancel){
        if(cancel())return Skinventory::HttpResponse{}.CancelledResult();
        if(cancelOnBinary&&Distribution::Parse(url).asset==Distribution::Asset::Binary)
            cancelRequested=true;
        auto it=assets.find(url);
        if(it==assets.end())return Skinventory::HttpResponse{404,{}};
        return Skinventory::HttpResponse{200,it->second};
    };
    const Manager::Cancel running=[] {return false;};
    Manager manager(managerRoot,trust,policy,fetch);
    const auto prepareBegan=std::chrono::steady_clock::now();
    manager.Prepare();
    std::cout<<"Uninstalled local preparation: "<<ElapsedUs(prepareBegan)<<" us\n";
    // A second installer can select a version before the first network
    // check. The original process must still reload as absent.
    {
        InstallLock lock(managerRoot);StateStore store(lock.StatePath(),trust);
        assert(!store.CaptureProcess(CurrentProcess()).selected);
    }
    assert(!manager.Status().installed&&!manager.Status().active);
    assert(!GetModuleHandleW(L"GW2Live.dll"));
    manager.Check(running);assert(manager.Status().updateAvailable&&!manager.Status().installed&&!manager.Status().active);
    const auto approved=*manager.Status().candidate;
    // A changed discovery signature/pair cannot silently select another DLL.
    setPair("binary-channel","manifest",next);setPair("e1-s2","manifest",next);
    assets[base+"e1-s2/GW2Live.dll"]=binary;
    try{manager.Install(approved,running);assert(false);}catch(const std::runtime_error& ex){assert(std::string_view(ex.what())=="candidate_changed");}
    setPair("binary-channel","manifest",first);
    manager.Install(approved,running);
    assert(manager.Status().installed&&manager.Status().restartRequired&&!manager.Status().active);
    setPair("binary-channel","manifest",next);
    manager.Check(running);assert(manager.Status().updateAvailable);
    const auto second=*manager.Status().candidate;
    assets.erase(base+"e1-s2/GW2Live.dll");
    try{manager.Install(second,running);assert(false);}catch(const std::runtime_error& ex){assert(std::string_view(ex.what())=="distribution_unavailable");}
    assert(manager.Status().selected==approved);
    assets[base+"e1-s2/GW2Live.dll"]=binary;
    cancelOnBinary=true;
    const Manager::Cancel cancelling=[&]{return cancelRequested;};
    try{manager.Install(second,cancelling);assert(false);}catch(const std::runtime_error& ex){assert(std::string_view(ex.what())=="cancelled");}
    assert(cancelRequested&&manager.Status().selected==approved&&!manager.Status().active);
    {
        InstallLock lock(managerRoot);StateStore store(lock.StatePath(),trust);
        assert(store.Current().state.selected==approved&&store.Current().state.highSequence==1);
    }
    cancelOnBinary=false;cancelRequested=false;
    manager.Install(second,running);
    assert(manager.Status().selected==second&&manager.Status().rollbackAvailable);
    assert(manager.Status().rollbackIdentity==approved);
    // Another installation owner changes the previous selection after the UI
    // has captured its approval. A stale approval must not roll back to second.
    {
        InstallLock lock(managerRoot);StateStore store(lock.StatePath(),trust);
        auto version=lock.Open(approved);const auto pair=version.Metadata();
        store.Select(pair,version.Binary(),Intent::ExplicitRollback,[&](const Manifest& m){version.Compare(m,pair);});
    }
    try{manager.Rollback(approved);assert(false);}catch(const std::runtime_error& ex){assert(std::string_view(ex.what())=="rollback_changed");}
    assert(manager.Status().selected==approved&&manager.Status().rollbackIdentity==second);
    {
        InstallLock lock(managerRoot);StateStore store(lock.StatePath(),trust);
        assert(store.Current().state.selected==approved&&store.Current().state.previous==second&&store.Current().state.highSequence==2);
    }
    manager.Rollback(second);assert(manager.Status().selected==second);
    manager.Rollback(approved);assert(manager.Status().selected==approved);
    manager.Remove();assert(!manager.Status().installed);
    manager.Shutdown();
    // Simulate loss of only the ledger after successful removal and cleanup.
    // The durable initialization marker must forbid bootstrap reset.
    fs::path ledger;
    {
        InstallLock lock(managerRoot);ledger=lock.StatePath();
        StateStore store(ledger,trust);assert(store.Current().state.highSequence==2);
        assert(lock.CleanupUnprotected(store)==0);
        assert(fs::is_empty(managerRoot/"live"/"versions"));
    }
    Require(DeleteFileW(ledger.c_str())!=FALSE,"fixture_missing_state");
    {
        InstallLock lock(managerRoot);assert(!lock.CanInitialize());
    }
    bool resetRejected=false;
    try{
        Manager reopened(managerRoot,trust,policy,fetch);reopened.Prepare();
    }catch(const std::exception&){resetRejected=true;}
    assert(resetRejected&&!Exists(ledger));
    std::cout<<"Authenticated Windows mapping, BUSY drainage, restart-only update, revocation and management passed\n";
}
}
int wmain(int argc,wchar_t** argv){
    try{
        if(argc==7&&(std::wstring_view(argv[1])==L"--child"||std::wstring_view(argv[1])==L"--crash"||std::wstring_view(argv[1])==L"--overlap")){
            const auto publicRoot=DecodeHex(NarrowAscii(argv[3]),128);
            const TrustFloor trust{BootstrapFloor(1,1,NarrowAscii(argv[4])),publicRoot,VerifyCng};
            const std::wstring_view kind=argv[6];
            Require(kind==L"synthetic"||kind==L"qualified","fixture_arguments");
            if(std::wstring_view(argv[1])==L"--crash")CrashAfterPromotion(fs::path(argv[2]),trust);
            else if(std::wstring_view(argv[1])==L"--overlap")Overlap(fs::path(argv[2]),trust,Number(NarrowAscii(argv[5])),kind==L"synthetic");
            else Child(fs::path(argv[2]),trust,Number(NarrowAscii(argv[5])),kind==L"synthetic");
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
