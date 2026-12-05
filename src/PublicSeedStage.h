#pragma once
#include "PublicSeedBootstrap.h"
#include "SeedArchive.h"
#include "AtomicFile.h"
#include <atomic>
#include <chrono>
#include <cctype>
#include <system_error>

namespace AlterEgo::PublicSeed {
namespace Stage {
namespace fs=std::filesystem;
inline constexpr const char* Pointer="public-seed/pending-anet.seed";
inline constexpr auto DatabaseFilename=Storage::Rev1::ArenaNet.filename;
struct Pending {std::string digest,token;fs::path Relative()const{return fs::path("public-seed")/token/DatabaseFilename;}};
inline bool Token(const std::string& value){
    return value.rfind("candidate-",0)==0&&value.size()>10&&value.size()<=80&&
        std::all_of(value.begin()+10,value.end(),[](char c){return (c>='0'&&c<='9')||c=='-';});
}
inline std::string ReadSmall(const fs::path& path){
    RequireSeed(RegularSeedFile(path,1024),"Invalid seed metadata");
    const auto size=fs::file_size(path);std::string bytes(static_cast<size_t>(size),'\0');
    std::ifstream file(path,std::ios::binary);
    RequireSeed(bool(file.read(bytes.data(),static_cast<std::streamsize>(bytes.size())))&&
        file.peek()==std::char_traits<char>::eof()&&!file.bad(),"Cannot read seed metadata");
    return bytes;
}
inline fs::path Root(const fs::path& root){
    RequireSeed(!root.empty(),"Missing seed data directory");
    fs::create_directories(root);const auto base=fs::canonical(root);
    Storage::CheckMaintenancePath(base,"public-seed");
    return base;
}
// Root inspection must not create the transient directory.
inline void Ensure(const fs::path& base){
    Storage::CheckMaintenancePath(base,"public-seed");
    fs::create_directories(base/"public-seed");
}
inline void Prune(const fs::path& base) noexcept{
    Storage::RemoveEmptyMaintenanceDirectory(base,"public-seed");
}
struct PruneOnExit{
    fs::path base;
    ~PruneOnExit(){Prune(base);}
};
// Startup exclusively owns interrupted download remnants; never sweep an
// active download from StageFile or delete unknown files.
inline void RemoveInterruptedDownload(const fs::path& base) noexcept{
    try{
        const auto relative=fs::path("public-seed")/"download.tmp";
        Storage::CheckMaintenancePath(base,relative);
        std::error_code ec;
        if(fs::is_regular_file(fs::symlink_status(base/relative,ec))&&!ec)
            fs::remove(base/relative,ec);
    }catch(...){}
    Prune(base);
}
inline std::optional<Pending> ReadPending(const fs::path& base){
    Storage::CheckMaintenancePath(base,Pointer);
    if(!SeedPathPresent(base/Pointer))return std::nullopt;
    auto value=ReadSmall(base/Pointer);
    RequireSeed(value.size()>65&&value[64]==' ',"Invalid pending seed metadata");
    Pending p{ParseSeedChecksum(value.substr(0,64),DatabaseFilename),value.substr(65)};
    RequireSeed(Token(p.token),"Invalid pending seed identifier");
    Storage::CheckMaintenancePath(base,p.Relative());return p;
}
inline void RemoveCandidate(const fs::path& base,const std::string& token) noexcept{
    if(!Token(token))return;
    try{
        const auto dir=fs::path("public-seed")/token;
        Storage::CheckMaintenancePath(base,dir);
        Storage::CheckMaintenancePath(base,dir/DatabaseFilename);
        std::error_code ec;fs::remove(base/dir/DatabaseFilename,ec);
        fs::remove(base/dir,ec);
    }catch(...){}
}
inline void Sweep(const fs::path& base,const std::string& keep={}) noexcept{
    // Startup or exclusive staging owner only. Delete only known files inside
    // our token directories, never arbitrary directory contents.
    try{
        Storage::CheckMaintenancePath(base,"public-seed");
        for(const auto& entry:fs::directory_iterator(base/"public-seed")){
            const auto name=entry.path().filename().u8string();
            if(name!=keep&&Token(name))RemoveCandidate(base,name);
        }
    }catch(...){}
    Prune(base);
}
inline std::string CopyLocal(const fs::path& source,const fs::path& target,const SeedCancellation& cancel){
    RequireSeed(RegularSeedFile(source,MaxSeedDatabaseBytes),"Invalid local seed database");
    RequireStandaloneSeedFile(source);
    const auto size=fs::file_size(source);
    auto side=source;side+=".sha256";
    const auto expected=SeedPathPresent(side)?ParseSeedChecksum(ReadSmall(side),source.filename().u8string()):std::string{};
    std::ifstream in(source,std::ios::binary);std::ofstream out(target,std::ios::binary);
    RequireSeed(bool(in)&&bool(out),"Cannot open seed staging files");
    Sha256 hash;std::array<char,64*1024> buffer{};uintmax_t remaining=size;
    while(remaining){
        cancel.Checkpoint();
        const auto n=static_cast<std::streamsize>(std::min<uintmax_t>(remaining,buffer.size()));
        RequireSeed(bool(in.read(buffer.data(),n))&&bool(out.write(buffer.data(),n)),"Incomplete seed copy");
        hash.Update(buffer.data(),static_cast<size_t>(n));remaining-=static_cast<uintmax_t>(n);
    }
    RequireSeed(in.peek()==std::char_traits<char>::eof()&&!in.bad(),"Local seed changed");
    out.close();RequireSeed(bool(out),"Cannot close staged seed");
    RequireStandaloneSeedFile(source);const auto digest=hash.Finish();
    RequireSeed(expected.empty()||expected==digest,"Local seed checksum mismatch");return digest;
}
inline void StageFile(const fs::path& root,const fs::path& source,bool remote,const SeedCancellation& cancel={}){
    const auto base=Root(root);PruneOnExit prune{base};cancel.Checkpoint();
    Ensure(base);
    std::optional<Pending> previous;
    try{previous=ReadPending(base);}catch(...){} // only a successful replacement supersedes it
    static std::atomic<uint64_t> seq{0};
    std::string token;
    for(unsigned i=0;i<100;++i){
        auto value="candidate-"+std::to_string(static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count()))+"-"+std::to_string(++seq);
        if(fs::create_directory(base/"public-seed"/value)){token=std::move(value);break;}
    }
    RequireSeed(!token.empty(),"Cannot allocate pending seed stage");
    struct Cleanup{fs::path root;std::string token;bool keep=false;~Cleanup(){if(!keep)RemoveCandidate(root,token);}} cleanup{base,token};
#ifndef _WIN32
    fs::permissions(base/"public-seed"/token,fs::perms::owner_all,fs::perm_options::replace);
#endif
    const auto target=base/"public-seed"/token/DatabaseFilename;
    RequireSeed(RegularSeedFile(source,MaxSeedDatabaseBytes),"Invalid seed source file");
    std::ifstream head(source,std::ios::binary);char magic[4]{};
    RequireSeed(bool(head.read(magic,4)),"Cannot inspect seed file");
    const bool zip=std::string(magic,4)==std::string("PK\x03\x04",4);
    head.close();
    RequireSeed(!remote||zip,"Expected production seed ZIP");
    const auto digest=zip?ExtractSeedArchive(source,target,remote,cancel):CopyLocal(source,target,cancel);
    VerifyCompatibleSeedContainer(target,cancel);
    RequireSeed(DigestFile(target,fs::file_size(target),MaxSeedDatabaseBytes,cancel)==digest,"Staged seed changed");
    cancel.Checkpoint();
    std::string error;
    Storage::CheckMaintenancePath(base,Pointer);
    RequireSeed(Storage::ReplaceFile(base/Pointer,digest+" "+token,error),"Cannot commit pending seed");
    cleanup.keep=true;
    if(previous&&previous->token!=token)RemoveCandidate(base,previous->token);
    Sweep(base,token);
}
// The legacy source is consumed by the canonical importer only after a
// successful merge. Remove its checksum before pruning the parent.
inline InstallResult InstallLegacy(const fs::path& base,const SeedCancellation& cancel,
    ImportReport* report=nullptr){
    PruneOnExit prune{base};
    const auto relative=fs::path("public-seed")/DatabaseFilename;
    const auto source=base/relative;
    auto checksumRelative=relative;checksumRelative+=".sha256";
    const auto checksum=base/checksumRelative;
    Storage::CheckMaintenancePath(base,checksumRelative);
    const auto expected=SeedPathPresent(checksum)?ParseSeedChecksum(ReadSmall(checksum),DatabaseFilename):std::string{};
    const auto result=InstallSeedFile(base,relative,cancel,report,nullptr,expected,true);
    if(result==InstallResult::Installed&&!SeedPathPresent(source)){
        std::error_code ec;
        if(fs::is_regular_file(fs::symlink_status(checksum,ec))&&!ec)fs::remove(checksum,ec);
    }
    return result;
}
inline bool HasPending(const fs::path& root) noexcept{
    try{return SeedPathPresent(root/Pointer);}catch(...){return false;}
}
// Startup only, before the public owner starts. The pointer stays intact
// during import, so interrupted initialization can safely replay. A completed
// failure is consumed to prevent endless retry; no active data is replaced.
inline InstallResult Consume(const fs::path& root,const SeedCancellation& cancel={},ImportReport* report=nullptr){
    fs::path base;std::optional<Pending> pending;
    try{
        base=Root(root);
        pending=ReadPending(base);
        if(!pending){Sweep(base);return InstallResult::Absent;}
        cancel.Checkpoint();
        RequireSeed(RegularSeedFile(base/pending->Relative(),MaxSeedDatabaseBytes),"Missing staged seed database");
        const auto result=InstallSeedFile(base,pending->Relative(),cancel,report,nullptr,pending->digest,false);
        cancel.Checkpoint();
        std::error_code ec;fs::remove(base/Pointer,ec);
        if(!ec){RemoveCandidate(base,pending->token);Sweep(base);}
        return result==InstallResult::Absent?InstallResult::Rejected:result;
    }catch(...){
        if(cancel.cancelled&&cancel.cancelled(cancel.context))return InstallResult::Rejected;
        if(!base.empty())try{
            Storage::CheckMaintenancePath(base,Pointer);std::error_code ec;fs::remove(base/Pointer,ec);
            if(!ec)Sweep(base);
        }catch(...){}
        return InstallResult::Rejected;
    }
}
}
}
