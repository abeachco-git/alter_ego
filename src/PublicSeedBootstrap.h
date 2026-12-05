#pragma once
// Merge a manually supplied public seed before the normal owner opens it.
#include "PublicSeedValidation.h"
#include "PublicSeedImport.h"
#include "CachePathGuard.h"
namespace AlterEgo::PublicSeed {
enum class InstallResult { Existing, Absent, Installed, Rejected };
inline bool SeedPathPresent(const std::filesystem::path& p){
    std::error_code ec;const auto status=std::filesystem::symlink_status(p,ec);
    if(ec==std::errc::no_such_file_or_directory)return false;
    if(ec)throw std::runtime_error("Cannot inspect seed path");
    return std::filesystem::exists(status)||std::filesystem::is_symlink(status);
}
inline InstallResult InstallSeedFile(const std::filesystem::path& root,const std::filesystem::path& relative,
    const SeedCancellation& cancel={},ImportReport* diagnostics=nullptr,ImportTimings* timings=nullptr,
    const std::string& expectedDigest={},bool consume=true){
    namespace fs=std::filesystem;
    try{
        const auto stagingStarted=ImportTimings::Clock::now();
        cancel.Checkpoint();
        fs::create_directories(root);
        const auto base=fs::canonical(root),target=base/"cache"/"public_anet.db",source=base/relative;
        Storage::CheckMaintenancePath(base,"cache/public_anet.db");
        const bool existing=SeedPathPresent(target);
        if(!existing)RequireStandaloneSeedFile(target);
        Storage::CheckMaintenancePath(base,relative);
        if(!SeedPathPresent(source))return existing?InstallResult::Existing:InstallResult::Absent;
        RequireSeed(RegularSeedFile(source,MaxSeedDatabaseBytes),"Invalid supplied seed");
        RequireStandaloneSeedFile(source);
        fs::create_directories(target.parent_path());
        fs::path stage;
        for(unsigned i=0;i<100;++i){
            auto p=target.parent_path()/(".ae-install-seed-"+std::to_string(Cache::ReferenceSnapshotTime())+"-"+std::to_string(i));
            if(fs::create_directory(p)){stage=p;break;}
        }
        RequireSeed(!stage.empty(),"Cannot reserve seed installation stage");
        struct Cleanup{fs::path dir;~Cleanup(){
            std::error_code ec;
            for(const auto* name:{"public_anet.db","imported.db","imported.db-journal","imported.db-wal","imported.db-shm"})fs::remove(dir/name,ec);
            fs::remove(dir,ec);
        }} cleanup{stage};
#ifndef _WIN32
        fs::permissions(stage,fs::perms::owner_all,fs::perm_options::replace);
#endif
        const auto staged=stage/"public_anet.db";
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
        if(!expectedDigest.empty())RequireSeed(DigestFile(staged,size,MaxSeedDatabaseBytes,cancel)==expectedDigest,"Staged seed checksum mismatch");
        if(timings)timings->Record("staging",stagingStarted);
        ImportReport report;
        if(existing){
            // Startup is before PublicCacheOwner::Start. Use its canonical
            // connection contract, including WAL recovery and current schema.
            // No destructive reset or adoption of an incompatible local DB.
            Cache::PublicCacheConnection db(target.u8string(),Database::Connection::OpenMode::Existing);
            report=ImportCompatibleSeed(db,staged,cancel,timings);
            RequireSeed(HasQualifiedImport(report),"No compatible seed observations");
        }else{
            const auto imported=stage/"imported.db";
            {
                Database::Connection db(imported.u8string(),Database::Connection::OpenMode::Create);
                Database::Migrate(db,Cache::kPublicApplicationId,Cache::kPublicSchemaVersion,Cache::CreatePublicCacheSchema);
                report=ImportCompatibleSeed(db,staged,cancel,timings);
                RequireSeed(HasQualifiedImport(report),"No compatible seed observations");
                db.Verify();
            }
            cancel.Checkpoint();
            RequireStandaloneSeedFile(imported);RequireStandaloneSeedFile(target);
            // Publish only the new canonical database; never adopt incoming
            // SQLite schema objects or clobber another existing cache.
            if(SeedPathPresent(target))return InstallResult::Existing;
            fs::create_hard_link(imported,target);
        }
        if(diagnostics)*diagnostics=report;
        // Consume only the explicitly supplied file if its bytes still match.
        if(consume)try{
            if(RegularSeedFile(source,MaxSeedDatabaseBytes)&&fs::file_size(source)==size&&
                DigestFile(source,size,MaxSeedDatabaseBytes)==DigestFile(staged,size,MaxSeedDatabaseBytes)){
                std::error_code ec;fs::remove(source,ec);
                Storage::RemoveEmptyMaintenanceDirectory(base,relative.parent_path());
            }
        }catch(...){}
        return InstallResult::Installed;
    }catch(...){return InstallResult::Rejected;}
}
inline InstallResult InstallSuppliedSeed(const std::filesystem::path& root,const SeedCancellation& cancel={},ImportReport* diagnostics=nullptr,ImportTimings* timings=nullptr){
    return InstallSeedFile(root,"public-seed/public_anet.db",cancel,diagnostics,timings);
}
}
