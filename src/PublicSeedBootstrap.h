#pragma once
// Adopt a verified standalone public cache before its normal owner opens it.
#include "PublicSeedValidation.h"
#include "CacheMaintenance.h"
namespace AlterEgo::PublicSeed {
enum class InstallResult { Existing, Absent, Installed, Rejected };
inline bool SeedPathPresent(const std::filesystem::path& p){
    std::error_code ec;const auto status=std::filesystem::symlink_status(p,ec);
    if(ec==std::errc::no_such_file_or_directory)return false;
    if(ec)throw std::runtime_error("Cannot inspect seed path");
    return std::filesystem::exists(status)||std::filesystem::is_symlink(status);
}
inline InstallResult InstallSuppliedSeed(const std::filesystem::path& root,const SeedCancellation& cancel={}){
    namespace fs=std::filesystem;
    try{
        cancel.Checkpoint();
        fs::create_directories(root);
        const auto base=fs::canonical(root),target=base/"cache"/"public.db",source=base/"public-seed"/"public.db";
        Storage::CheckMaintenancePath(base,"cache/public.db");
        if(SeedPathPresent(target))return InstallResult::Existing;
        RequireStandaloneSeedFile(target);
        Storage::CheckMaintenancePath(base,"public-seed/public.db");
        if(!SeedPathPresent(source))return InstallResult::Absent;
        RequireSeed(RegularSeedFile(source,MaxSeedDatabaseBytes),"Invalid supplied seed");
        RequireStandaloneSeedFile(source);
        fs::create_directories(target.parent_path());
        fs::path stage;
        for(unsigned i=0;i<100;++i){
            auto p=target.parent_path()/(".ae-install-seed-"+std::to_string(Cache::ReferenceSnapshotTime())+"-"+std::to_string(i));
            if(fs::create_directory(p)){stage=p;break;}
        }
        RequireSeed(!stage.empty(),"Cannot reserve seed installation stage");
        struct Cleanup{fs::path dir;~Cleanup(){std::error_code ec;fs::remove(dir/"public.db",ec);fs::remove(dir,ec);}} cleanup{stage};
#ifndef _WIN32
        fs::permissions(stage,fs::perms::owner_all,fs::perm_options::replace);
#endif
        const auto staged=stage/"public.db";
        const auto size=fs::file_size(source);
        RequireSeed(size>0&&size<=MaxSeedDatabaseBytes,"Invalid seed size");
        {
            std::ifstream in(source,std::ios::binary);std::ofstream out(staged,std::ios::binary);
            RequireSeed(bool(in)&&bool(out),"Cannot open seed installation stage");
            std::array<char,64*1024> buffer{};
            uintmax_t remaining=size;
            while(remaining){
                cancel.Checkpoint();
                const auto count=static_cast<std::streamsize>(std::min<uintmax_t>(remaining,buffer.size()));
                RequireSeed(bool(in.read(buffer.data(),count))&&bool(out.write(buffer.data(),count)),"Incomplete seed copy");
                remaining-=static_cast<uintmax_t>(count);
            }
            RequireSeed(in.peek()==std::char_traits<char>::eof()&&!in.bad(),"Source seed changed");
            out.close();RequireSeed(bool(out),"Cannot close staged seed");
        }
        RequireStandaloneSeedFile(source);
        VerifyStandaloneCandidate(staged,cancel);
        cancel.Checkpoint();
        RequireStandaloneSeedFile(target);
        // Atomic no-clobber installation, even if another creator wins.
        if(SeedPathPresent(target))return InstallResult::Existing;
        fs::create_hard_link(staged,target);
        // Consume only the explicitly supplied file if its bytes still match.
        try{
            if(RegularSeedFile(source,MaxSeedDatabaseBytes)&&fs::file_size(source)==size&&
                DigestFile(source,size,MaxSeedDatabaseBytes)==DigestFile(staged,size,MaxSeedDatabaseBytes)){
                std::error_code ec;fs::remove(source,ec);
                fs::remove(source.parent_path(),ec);
            }
        }catch(...){}
        return InstallResult::Installed;
    }catch(...){return InstallResult::Rejected;}
}
}
