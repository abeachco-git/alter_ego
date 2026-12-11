// Actual Windows mapping qualification. All signing keys are ephemeral
// test-process keys; no private key or production trust is persisted.
#include "../../src/LiveManager.h"
#include <map>
#include <cassert>
#include <fstream>
#include <iostream>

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
std::string ManifestText(std::uint64_t sequence,const std::string& key,std::string_view binary){
    return "schema=1\nproduct=GW2Live\nversion=0.1.0\nabi=1.0\narchitecture=windows-x64\n"
        "capability=benign-1\nfilename=GW2Live.dll\nsize="+std::to_string(binary.size())+
        "\nsha256="+Digest(binary)+"\ncommit="+std::string(40,'0')+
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
void RunChild(const fs::path& root,const TrustFloor& trust,std::uint64_t sequence){
    const auto exe=ExecutablePath();
    std::wstring command=Quote(exe)+L" --child "+Quote(root.native())+L" "+
        WideAscii(Hex(trust.root))+L" "+WideAscii(trust.floor.policyDigest)+L" "+std::to_wstring(sequence);
    STARTUPINFOW startup{};startup.cb=sizeof(startup);PROCESS_INFORMATION process{};
    Require(CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&startup,&process)!=FALSE,"fixture_child");
    Handle child(process.hProcess),thread(process.hThread);
    Require(WaitForSingleObject(child.Get(),30000)==WAIT_OBJECT_0,"fixture_child_timeout");
    DWORD code=1;Require(GetExitCodeProcess(child.Get(),&code)!=FALSE&&code==0,"fixture_child_exit");
}
void Exercise(ModuleOwner& owner){
    std::uint64_t result=0;
    assert(owner.EchoForQualification(123,result)==GWL_OK&&result==123);
    assert(owner.Stop()==ModuleOwner::StopResult::Busy);
    result=42;
    assert(owner.EchoForQualification(123,result)==GWL_STOPPING&&result==42);
    assert(owner.Stop()==ModuleOwner::StopResult::Stopped);
    assert(!GetModuleHandleW(L"GW2Live.dll"));
}
void Child(const fs::path& root,const TrustFloor& trust,std::uint64_t sequence){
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
        Manager manager(root,trust,bootstrap,fetch);manager.Prepare();
        assert(requests==0&&!manager.Status().active&&!GetModuleHandleW(L"GW2Live.dll"));
        try{manager.Check(running);assert(false);}catch(const std::runtime_error& ex){assert(std::string_view(ex.what())=="policy_signature");}
        assert(!manager.Status().active&&!GetModuleHandleW(L"GW2Live.dll"));
        mode=PolicyResponse::Rejected;
        try{manager.Check(running);assert(false);}catch(const std::runtime_error& ex){assert(std::string_view(ex.what())=="distribution_rejected");}
        assert(!manager.Status().active&&!GetModuleHandleW(L"GW2Live.dll"));
        mode=PolicyResponse::Offline;
        try{manager.Check(running);assert(false);}catch(const std::runtime_error& ex){assert(std::string_view(ex.what())=="distribution_unavailable");}
        assert(manager.Status().active&&manager.Status().offline&&GetModuleHandleW(L"GW2Live.dll"));
        manager.Shutdown();assert(!GetModuleHandleW(L"GW2Live.dll"));
    }
    {
        mode=PolicyResponse::Valid;
        Manager manager(root,trust,bootstrap,fetch);manager.Prepare();
        assert(!manager.Status().active&&!GetModuleHandleW(L"GW2Live.dll"));
        try{manager.Check(running);assert(false);}catch(const std::runtime_error& ex){assert(std::string_view(ex.what())=="distribution_unavailable");}
        assert(manager.Status().active&&GetModuleHandleW(L"GW2Live.dll"));
        manager.Shutdown();assert(!GetModuleHandleW(L"GW2Live.dll"));
    }
    for(unsigned cycle=0;cycle<10;++cycle){
        ModuleOwner owner;
        {
            InstallLock lock(root);StateStore store(lock.StatePath(),trust);
            assert(owner.Start(lock,store));
            assert(owner.SelectedIdentity()&&owner.SelectedIdentity()->sequence==sequence);
        }
        Exercise(owner);
    }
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
        Exercise(owner);
        {
            InstallLock lock(root);StateStore store(lock.StatePath(),trust);
            assert(owner.Start(lock,store)&&owner.SelectedIdentity()->sequence==1);
            SignedMetadata revoked{ReadFixture(root/L"revoke.txt"),ReadFixture(root/L"revoke.sig")};
            const auto policy=store.UpdatePolicy(revoked);
            assert(!owner.Revalidate(policy));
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
    std::cout<<"Actual module process sequence "<<sequence<<" passed\n";
}
void Parent(const fs::path& source){
    auto temp=fs::temp_directory_path();
    std::wstring longPath(32768,L'\0');
    const DWORD n=GetLongPathNameW(temp.c_str(),longPath.data(),static_cast<DWORD>(longPath.size()));
    Require(n>0&&n<longPath.size(),"fixture_temp");longPath.resize(n);
    const auto root=fs::path(longPath)/(L"ae-live-module-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
    Require(fs::create_directory(root),"fixture_root");
    struct Cleanup {fs::path path;~Cleanup(){std::error_code ec;fs::remove_all(path,ec);}} cleanup{root};
    const auto binary=ReadFixture(source);
    Signer rootSigner,releaseSigner;const auto release=releaseSigner.Public();
    const auto policy=rootSigner.Sign(PolicyText(1,release,"-"));
    const TrustFloor trust{BootstrapFloor(1,1,Digest(policy.bytes)),rootSigner.Public(),VerifyCng};
    const auto first=releaseSigner.Sign(ManifestText(1,release,binary));
    const auto next=releaseSigner.Sign(ManifestText(2,release,binary));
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
    RunChild(root,trust,1);
    {
        InstallLock lock(root);StateStore store(lock.StatePath(),trust);
        assert(store.Current().state.selected->sequence==2);
        assert(PruneExitedProcesses(store)==1);
        ModuleOwner absent;assert(!absent.Start(lock,store));
    }
    RunChild(root,trust,2);
    {
        InstallLock lock(root);StateStore store(lock.StatePath(),trust);
        assert(PruneExitedProcesses(store)==1);
        assert(store.Current().state.highSequence==2);
    }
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
    const auto fetch=[&](const std::string& url,const Manager::Cancel& cancel){
        if(cancel())return Skinventory::HttpResponse{}.CancelledResult();
        auto it=assets.find(url);
        if(it==assets.end())return Skinventory::HttpResponse{404,{}};
        return Skinventory::HttpResponse{200,it->second};
    };
    const Manager::Cancel running=[] {return false;};
    Manager manager(managerRoot,trust,policy,fetch);manager.Prepare();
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
    assets[base+"e1-s2/GW2Live.dll"]=binary;manager.Install(second,running);
    assert(manager.Status().selected==second&&manager.Status().rollbackAvailable);
    manager.Rollback();assert(manager.Status().selected==approved);
    manager.Remove();assert(!manager.Status().installed);
    manager.Shutdown();
    std::cout<<"Authenticated Windows mapping, BUSY drainage, restart-only update, revocation and management passed\n";
}
}
int wmain(int argc,wchar_t** argv){
    try{
        if(argc==6&&std::wstring_view(argv[1])==L"--child"){
            const auto publicRoot=DecodeHex(NarrowAscii(argv[3]),128);
            const TrustFloor trust{BootstrapFloor(1,1,NarrowAscii(argv[4])),publicRoot,VerifyCng};
            Child(fs::path(argv[2]),trust,Number(NarrowAscii(argv[5])));
        }else{
            Require(argc==2,"fixture_arguments");Parent(fs::path(argv[1]));
        }
        return 0;
    }catch(const std::exception& e){std::cerr<<"Live module qualification: "<<e.what()<<'\n';return 1;}
}
