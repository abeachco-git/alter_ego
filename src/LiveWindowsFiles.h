#pragma once
// Windows-only filesystem boundary for the optional authenticated companion.
// No trust provisioning or module loading. All operations run on an owner
// worker, under one cross-process installation lock. Local fixed NTFS only.
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "LiveStateStore.h"
#include "CachePathGuard.h"
#include <atomic>
#include <filesystem>
#include <iterator>
#include <utility>
#ifdef AE_LIVE_STANDALONE
#include <iostream>
#endif

namespace AlterEgo::Live::WindowsFiles {
namespace fs=std::filesystem;
class Handle {
    HANDLE h_=INVALID_HANDLE_VALUE;
#ifdef AE_LIVE_MODULE_QUALIFICATION
    static inline std::atomic<unsigned> fixtureLive_{0},fixtureCloseFailures_{0};
#endif
public:
    explicit Handle(HANDLE h=INVALID_HANDLE_VALUE):h_(h){
#ifdef AE_LIVE_MODULE_QUALIFICATION
        if(h_!=INVALID_HANDLE_VALUE)++fixtureLive_;
#endif
    }
    ~Handle(){
        if(h_==INVALID_HANDLE_VALUE)return;
#ifdef AE_LIVE_MODULE_QUALIFICATION
        if(CloseHandle(h_))--fixtureLive_;else ++fixtureCloseFailures_;
#else
        CloseHandle(h_);
#endif
    }
#ifdef AE_LIVE_MODULE_QUALIFICATION
    static unsigned FixtureLive(){return fixtureLive_.load();}
    static unsigned FixtureCloseFailures(){return fixtureCloseFailures_.load();}
#endif
    Handle(const Handle&)=delete;
    Handle& operator=(const Handle&)=delete;
    Handle(Handle&& b)noexcept:h_(std::exchange(b.h_,INVALID_HANDLE_VALUE)){}
    Handle& operator=(Handle&&)=delete;
    HANDLE Get()const{return h_;}
    explicit operator bool()const{return h_!=INVALID_HANDLE_VALUE;}
};
inline bool SamePath(const std::wstring& a,const std::wstring& b){
    return CompareStringOrdinal(a.c_str(),-1,b.c_str(),-1,TRUE)==CSTR_EQUAL;
}
inline void CheckHandle(HANDLE h,const fs::path& path,bool directory){
    BY_HANDLE_FILE_INFORMATION info{};
    Require(GetFileInformationByHandle(h,&info)!=FALSE,"file_handle_information");
    Require((info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)==0,"reparse_path");
    Require(bool(info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)==directory,"file_type");
    if(!directory)Require(info.nNumberOfLinks==1&&GetFileType(h)==FILE_TYPE_DISK,"file_identity");
    std::wstring final(32768,L'\0');
    const DWORD n=GetFinalPathNameByHandleW(h,final.data(),static_cast<DWORD>(final.size()),FILE_NAME_NORMALIZED|VOLUME_NAME_DOS);
    const auto error=n==0?GetLastError():0;
#ifdef AE_LIVE_STANDALONE
    if(!n||n>=final.size())
        std::wcerr<<L"Final path query failed for fixture "<<path.native()<<L" error="<<error<<L'\n';
#else
    (void)error;
#endif
    Require(n!=0&&n<final.size(),"file_final_path");final.resize(n);
    auto expected=L"\\\\?\\"+path.native();
    // Windows may report a volume-root name with or without a trailing
    // separator. This equivalence is restricted to the drive root.
    if(path==path.root_path()){
        if(!final.empty()&&final.back()==L'\\')final.pop_back();
        if(!expected.empty()&&expected.back()==L'\\')expected.pop_back();
    }
#ifdef AE_LIVE_STANDALONE
    if(!SamePath(final,expected))
        std::wcerr<<L"Fixture path mismatch: expected "<<expected<<L" actual "<<final<<L'\n';
#endif
    Require(SamePath(final,expected),"file_path_mismatch");
}
inline fs::path AbsoluteLocal(const fs::path& path){
    Require(!path.empty(),"storage_root");
    auto full=fs::absolute(path).lexically_normal().make_preferred();
    // Deliberately reject UNC, device paths, removable media, alternate
    // filesystems and volume mount/reparse arrangements not yet qualified.
    const auto drive=full.root_name().native();
    Require(drive.size()==2&&drive[1]==L':'&&full.has_root_directory()&&
        full.native().find(L'\0')==std::wstring::npos,"storage_root");
    Require(GetDriveTypeW(full.root_path().c_str())==DRIVE_FIXED,"storage_volume");
    wchar_t filesystem[32]{};
    Require(GetVolumeInformationW(full.root_path().c_str(),nullptr,0,nullptr,nullptr,nullptr,
        filesystem,static_cast<DWORD>(std::size(filesystem)))!=FALSE&&SamePath(filesystem,L"NTFS"),"storage_volume");
    // Trailing slash on a non-root path is not part of its final identity.
    if(full!=full.root_path()&&full.filename().empty())full=full.parent_path();
    return full;
}
inline Handle OpenDirectory(const fs::path& path){
    Handle h(CreateFileW(path.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,
        OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,nullptr));
    Require(bool(h),"directory_open");CheckHandle(h.Get(),path,true);return h;
}
// Every ancestor stays open without delete sharing while the boundary is
// held. The final path must match the original drive-qualified spelling;
// no junctions, mount points, reparse directories or short-name aliases.
class DirectoryChain {
    fs::path path_;
    std::vector<Handle> handles_;
public:
    explicit DirectoryChain(const fs::path& path):path_(AbsoluteLocal(path)){
        auto current=path_.root_path();handles_.push_back(OpenDirectory(current));
        for(const auto& part:path_.relative_path()){
            Require(part!=L"."&&part!=L".."&&!part.empty()&&!part.has_root_path(),"storage_root");
            current/=part;handles_.push_back(OpenDirectory(current));
        }
    }
    const fs::path& Path()const{return path_;}
};
inline bool Exists(const fs::path& path){
    const DWORD attrs=GetFileAttributesW(path.c_str());
    if(attrs!=INVALID_FILE_ATTRIBUTES)return true;
    const auto e=GetLastError();
    Require(e==ERROR_FILE_NOT_FOUND||e==ERROR_PATH_NOT_FOUND,"path_inspection");return false;
}
inline void EnsureDirectory(const fs::path& base,const fs::path& relative){
    Storage::CheckMaintenancePath(base,relative);
    const auto path=base/relative;
    if(!Exists(path)){
        const BOOL made=CreateDirectoryW(path.c_str(),nullptr);
        Require(made||GetLastError()==ERROR_ALREADY_EXISTS,"directory_create");
    }
    auto h=OpenDirectory(path);
}
class ReadFileLease {
    Handle handle_;
public:
    explicit ReadFileLease(const fs::path& path)
        :handle_(CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,
            OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_SEQUENTIAL_SCAN,nullptr)){
        Require(bool(handle_),"file_open");CheckHandle(handle_.Get(),path,false);
    }
    std::string Bytes(std::size_t max){
        LARGE_INTEGER n{};
        Require(GetFileSizeEx(handle_.Get(),&n)!=FALSE&&n.QuadPart>0&&
            static_cast<std::uint64_t>(n.QuadPart)<=max,"file_size");
        LARGE_INTEGER start{};
        Require(SetFilePointerEx(handle_.Get(),start,nullptr,FILE_BEGIN)!=FALSE,"file_read");
        std::string result(static_cast<std::size_t>(n.QuadPart),'\0');
        std::size_t total=0;
        while(total<result.size()){
            DWORD got=0;
            const auto count=static_cast<DWORD>(std::min<std::size_t>(65536,result.size()-total));
            Require(ReadFile(handle_.Get(),result.data()+total,count,&got,nullptr)!=FALSE&&got>0&&got<=count,"file_read");
            total+=got;
        }
        char tail=0;DWORD got=0;
        Require(ReadFile(handle_.Get(),&tail,1,&got,nullptr)!=FALSE&&got==0,"file_size");
        return result;
    }
};
inline void WriteNew(const fs::path& path,std::string_view bytes,std::size_t limit){
    Require(!bytes.empty()&&bytes.size()<=limit,"file_size");
    Handle h(CreateFileW(path.c_str(),GENERIC_WRITE|FILE_READ_ATTRIBUTES,0,nullptr,CREATE_NEW,
        FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,nullptr));
    Require(bool(h),"file_create");CheckHandle(h.Get(),path,false);
    std::size_t total=0;
    while(total<bytes.size()){
        DWORD written=0;
        const auto count=static_cast<DWORD>(std::min<std::size_t>(65536,bytes.size()-total));
        Require(WriteFile(h.Get(),bytes.data()+total,count,&written,nullptr)!=FALSE&&written>0&&written<=count,"file_write");
        total+=written;
    }
    Require(FlushFileBuffers(h.Get())!=FALSE,"file_flush");
}
class VersionLease {
    DirectoryChain directory_;
    ReadFileLease manifest_,signature_,binary_;
public:
    explicit VersionLease(const fs::path& directory):directory_(directory),
        manifest_(directory_.Path()/L"manifest.txt"),signature_(directory_.Path()/L"manifest.sig"),
        binary_(directory_.Path()/L"GW2Live.dll"){
        std::size_t count=0;
        for(const auto& item:fs::directory_iterator(directory_.Path())){
            const auto name=item.path().filename();
            Require(name==L"manifest.txt"||name==L"manifest.sig"||name==L"GW2Live.dll","version_contents");
            ++count;
        }
        Require(count==3,"version_contents");
    }
    SignedMetadata Metadata(){return {manifest_.Bytes(MaxMetadata),signature_.Bytes(64)};}
    std::string Binary(){return binary_.Bytes(MaxBinary);}
    fs::path DllPath()const{return directory_.Path()/L"GW2Live.dll";}
    // Keep this entire object alive through the actual mapping operation.
    // The module owner must separately retain the process lease after mapping.
    Manifest Authenticate(const AcceptedPolicy& policy,VerifySignature verify,Intent intent,
                          const std::optional<Identity>& selection={}){
        auto pair=Metadata();
        auto m=AuthenticateManifest(policy,pair.bytes,pair.signature,verify,intent,selection);
        VerifyBinary(m,Binary());return m;
    }
    void Compare(const Manifest& m,const SignedMetadata& pair){
        auto stored=Metadata();
        Require(stored.bytes==pair.bytes&&stored.signature==pair.signature&&Digest(stored.bytes)==m.exactDigest,"version_metadata");
        VerifyBinary(m,Binary());
    }
};
class InstallLock {
    DirectoryChain root_;
    DirectoryChain live_;
    Handle lock_;
    DirectoryChain versions_,staging_;
    static fs::path Child(const fs::path& parent,const fs::path& relative){
        EnsureDirectory(parent,relative);return parent/relative;
    }
    static Handle Acquire(const fs::path& root){
        // The parent chain is already pinned. Inspect the lock by its own
        // no-reparse handle, not a canonicalization open that could conflict
        // with another process holding the exclusive lock.
        const auto path=root/L"install.lock";
        Handle h(CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,
            FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,nullptr));
        Require(bool(h),"installation_busy");CheckHandle(h.Get(),path,false);return h;
    }
    static void RemoveStage(const fs::path& parent,const fs::path& dir)noexcept{
        // Only the unique directory created by this operation. No recursive
        // sweep, no deletion of unknown names, no following redirected paths.
        try{
            const auto relative=dir.filename();
            Storage::CheckMaintenancePath(parent,relative);
            {
                auto guard=OpenDirectory(dir);
                for(const auto* name:{L"manifest.txt",L"manifest.sig",L"GW2Live.dll"}){
                    const auto path=dir/name;
                    Storage::CheckMaintenancePath(parent,relative/name);
                    if(!Exists(path))continue;
                    {ReadFileLease file(path);}
                    DeleteFileW(path.c_str());
                }
            }
            RemoveDirectoryW(dir.c_str());
        }catch(...){}
    }
public:
    explicit InstallLock(const fs::path& storageRoot):root_(storageRoot),
        live_(Child(root_.Path(),L"live")),lock_(Acquire(live_.Path())),
        versions_(Child(live_.Path(),L"versions")),staging_(Child(live_.Path(),L"staging")){}
    fs::path StatePath()const{
        for(const auto* name:{L"state",L"state-journal",L"state-wal",L"state-shm"}){
            Storage::CheckMaintenancePath(live_.Path(),name);
            const auto p=live_.Path()/name;
            if(Exists(p)){
                // Check identity without retaining a share-denying handle
                // that would interfere with the SQLite transaction itself.
                Handle h(CreateFileW(p.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE,
                    nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr));
                Require(bool(h),"state_path");CheckHandle(h.Get(),p,false);
            }
        }
        return live_.Path()/L"state";
    }
    bool CanInitialize()const{
        if(Exists(StatePath()))return false;
        // Absent state alongside version or staging evidence is not a fresh
        // installation. Preserve evidence for explicitly authorized recovery.
        LARGE_INTEGER bytes{};
        Require(GetFileSizeEx(lock_.Get(),&bytes)!=FALSE,"installation_marker");
        if(bytes.QuadPart!=0)return false;
        for(const auto* name:{L"state-journal",L"state-wal",L"state-shm"})
            if(Exists(live_.Path()/name))return false;
        return fs::is_empty(versions_.Path())&&fs::is_empty(staging_.Path());
    }
    // Persist the fact of a successfully initialized ledger in the existing
    // exclusive lock file. This is not a trust root, nor an alternate ledger.
    // A missing DB after removal/cleanup must never reset high watermarks.
    void RecordInitialized(){
        constexpr std::string_view marker="AEL1-initialized\n";
        LARGE_INTEGER size{},start{};
        Require(GetFileSizeEx(lock_.Get(),&size)!=FALSE,"installation_marker");
        Require(SetFilePointerEx(lock_.Get(),start,nullptr,FILE_BEGIN)!=FALSE,"installation_marker");
        if(size.QuadPart!=0){
            Require(size.QuadPart==static_cast<LONGLONG>(marker.size()),"installation_marker");
            std::string saved(marker.size(),'\0');DWORD read=0;
            Require(ReadFile(lock_.Get(),saved.data(),static_cast<DWORD>(saved.size()),&read,nullptr)!=FALSE&&
                read==saved.size()&&saved==marker,"installation_marker");
            return;
        }
        DWORD written=0;
        Require(WriteFile(lock_.Get(),marker.data(),static_cast<DWORD>(marker.size()),&written,nullptr)!=FALSE&&
            written==marker.size()&&FlushFileBuffers(lock_.Get())!=FALSE,"installation_marker");
    }
    VersionLease Open(const Identity& id)const{
        const auto name=fs::u8path(VersionDirectory(id));
        Storage::CheckMaintenancePath(versions_.Path(),name);
        return VersionLease(versions_.Path()/name);
    }
    // Caller holds the same installation lock across protection enumeration
    // and deletion. Only complete recognized immutable directories qualify.
    // Unknown, corrupt, incomplete, busy or redirected paths are preserved.
    std::size_t CleanupUnprotected(StateStore& store){
        const auto protectedIds=store.ProtectedVersions();
        std::vector<fs::path> candidates;
        for(const auto& item:fs::directory_iterator(versions_.Path())){
            // Bound work and preserve everything on excessive enumeration.
            if(candidates.size()>=1024)return 0;
            candidates.push_back(item.path().filename());
        }
        std::size_t removed=0;
        for(const auto& name:candidates){
            try{
                const auto id=ParseVersionDirectory(name.u8string());
                if(std::find(protectedIds.begin(),protectedIds.end(),id)!=protectedIds.end())continue;
                const auto dir=versions_.Path()/name;
                // Validate complete recognized content under read leases first.
                {
                    auto lease=Open(id);
                    const auto pair=lease.Metadata();
                    const auto m=ParseManifest(pair.bytes);
                    Require(Identify(m)==id,"version_metadata");
                    lease.Compare(m,pair);
                }
                // Acquire a no-delete-sharing directory handle with DELETE
                // access. Existing version leases prevent acquiring it.
                Handle directory(CreateFileW(dir.c_str(),DELETE|FILE_READ_ATTRIBUTES,
                    FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,
                    FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,nullptr));
                Require(bool(directory),"cleanup_busy");CheckHandle(directory.Get(),dir,true);
                // Qualify every file before requesting any deletion.
                std::vector<Handle> files;
                std::size_t count=0;
                for(const auto& item:fs::directory_iterator(dir)){
                    const auto file=item.path().filename();
                    Require(file==L"manifest.txt"||file==L"manifest.sig"||file==L"GW2Live.dll","version_contents");
                    Require(++count<=3,"version_contents");
                    const auto path=dir/file;
                    Handle h(CreateFileW(path.c_str(),DELETE|FILE_READ_ATTRIBUTES,0,nullptr,
                        OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr));
                    Require(bool(h),"cleanup_busy");CheckHandle(h.Get(),path,false);
                    files.push_back(std::move(h));
                }
                Require(count==3,"version_contents");
                FILE_DISPOSITION_INFO disposition{TRUE};
                for(auto& file:files)
                    Require(SetFileInformationByHandle(file.Get(),FileDispositionInfo,&disposition,sizeof(disposition))!=FALSE,"cleanup_file");
                files.clear();
                Require(SetFileInformationByHandle(directory.Get(),FileDispositionInfo,&disposition,sizeof(disposition))!=FALSE,"cleanup_directory");
                ++removed;
            }catch(const std::exception&){
                // Cleanup is best effort and is never an installation gate.
                // A partial cleanup cannot create a usable version.
            }
        }
        return removed;
    }
    void Promote(const Manifest& m,const SignedMetadata& pair,std::string_view bytes){
        Require(Digest(pair.bytes)==m.exactDigest&&pair.signature.size()==64,"version_metadata");
        VerifyBinary(m,bytes);
        const auto target=versions_.Path()/fs::u8path(VersionDirectory(Identify(m)));
        if(Exists(target)){
            auto existing=Open(Identify(m));existing.Compare(m,pair);return;
        }
        static std::atomic<std::uint64_t> serial{0};
        fs::path stage;
        for(unsigned attempt=0;attempt<100;++attempt){
            const auto token="candidate-"+std::to_string(GetCurrentProcessId())+"-"+
                std::to_string(GetTickCount64())+"-"+std::to_string(++serial);
            const auto path=staging_.Path()/fs::u8path(token);
            if(CreateDirectoryW(path.c_str(),nullptr)){stage=path;break;}
            Require(GetLastError()==ERROR_ALREADY_EXISTS,"stage_create");
        }
        Require(!stage.empty(),"stage_create");
        struct Cleanup {
            fs::path parent,stage;
            ~Cleanup(){if(!stage.empty())RemoveStage(parent,stage);}
        } cleanup{staging_.Path(),stage};
        {
            DirectoryChain guard(stage);
            WriteNew(stage/L"manifest.txt",pair.bytes,MaxMetadata);
            WriteNew(stage/L"manifest.sig",pair.signature,64);
            WriteNew(stage/L"GW2Live.dll",bytes,MaxBinary);
            VersionLease staged(stage);staged.Compare(m,pair);
        }
        // Same-volume directory promotion, never replace an existing version.
        // StateStore commits the selection only after this succeeds and the
        // promoted bytes are checked again. Startup must requalify selected
        // files; no claim of atomic multi-file power-loss durability.
        Require(MoveFileExW(stage.c_str(),target.c_str(),MOVEFILE_WRITE_THROUGH)!=FALSE,"stage_promote");
        cleanup.stage.clear();
        auto promoted=Open(Identify(m));promoted.Compare(m,pair);
    }
};
inline std::optional<std::uint64_t> ProcessCreation(HANDLE process){
    FILETIME creation{},exit{},kernel{},user{};
    if(!GetProcessTimes(process,&creation,&exit,&kernel,&user))return {};
    ULARGE_INTEGER value{};value.LowPart=creation.dwLowDateTime;value.HighPart=creation.dwHighDateTime;
    if(!value.QuadPart)return {};
    return value.QuadPart;
}
inline ProcessIdentity CurrentProcess(){
    const auto creation=ProcessCreation(GetCurrentProcess());
    Require(bool(creation),"process_identity");return {GetCurrentProcessId(),*creation};
}
enum class ProcessLiveness { Alive, Exited, Unknown };
inline ProcessLiveness CheckProcessLiveness(ProcessIdentity process){
    Require(process.pid!=0&&process.creation!=0,"process_identity");
    // Query and wait on an actual kernel process object, not solely a PID.
    // Access denied or any ambiguous result must preserve the process record.
    const auto raw=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,process.pid);
    if(!raw){
        return GetLastError()==ERROR_INVALID_PARAMETER?ProcessLiveness::Exited:ProcessLiveness::Unknown;
    }
    Handle handle(raw);
    const auto created=ProcessCreation(handle.Get());
    if(!created)return ProcessLiveness::Unknown;
    if(*created!=process.creation)return ProcessLiveness::Exited;
    const auto wait=WaitForSingleObject(handle.Get(),0);
    if(wait==WAIT_OBJECT_0)return ProcessLiveness::Exited;
    if(wait==WAIT_TIMEOUT)return ProcessLiveness::Alive;
    return ProcessLiveness::Unknown;
}
// Invoked under the same InstallLock as state selection and future cleanup.
// This retires only process records; physical version deletion remains a
// separate operation with its own protected-version and filesystem checks.
inline std::size_t PruneExitedProcesses(StateStore& store){
    return store.PruneExitedProcesses([](ProcessIdentity process){
        return CheckProcessLiveness(process)==ProcessLiveness::Exited;
    });
}
} // namespace AlterEgo::Live::WindowsFiles
#endif
