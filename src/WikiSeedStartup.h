#pragma once
#include "PublicSeedStage.h"
#include "WikiDatabase.h"
#include "WikiSeed.h"

namespace AlterEgo::WikiSeed {
inline void StageFile(const std::filesystem::path& root,const std::filesystem::path& source,bool remote,
    const PublicSeed::SeedCancellation& cancel={}){
    PublicSeed::Stage::StageOwnedFile(root,source,remote,PublicSeed::Stage::WikiPolicy,
        [](const auto& file,const auto& token){Verify(file,token);},cancel);
}
inline PublicSeed::InstallResult Initialize(const std::filesystem::path& root,const WikiEvents::Snapshot* embedded,
    const PublicSeed::SeedCancellation& cancel={},PublicSeed::ImportTimings* timings=nullptr){
    using namespace PublicSeed;
    namespace fs=std::filesystem;
    constexpr auto policy=Stage::WikiPolicy;
    auto install=[&](const auto& base,const auto& relative,const auto& token,const auto& digest,bool consume){
        return InstallOwnedSeedFile(base,relative,policy.owner,[&](const auto& target,const auto& staged,bool existing){
            using Connection=Cache::WikiCacheConnection;
            Connection db(target.u8string(),existing?Connection::OpenMode::Existing:Connection::OpenMode::Create,
                existing?Connection::JournalMode::Wal:Connection::JournalMode::Delete);
            const auto before=timings?db.Scalar("SELECT total_changes()"):0;
            const auto generation=timings?Cache::WikiRelationshipGeneration():0;
            try{Import(db,staged,token,embedded);}
            catch(const Database::Error& e){
                if(timings)timings->failure="SQLite "+std::to_string(e.code)+": "+e.what();
                throw;
            }catch(const std::exception& e){
                if(timings)timings->failure=e.what();
                throw;
            }
            if(timings){
                timings->rowChanges=db.Scalar("SELECT total_changes()")-before;
                timings->wikiInvalidations=Cache::WikiRelationshipGeneration()-generation;
            }
        },[](auto){},token,digest,consume);
    };
    try{
        const auto base=Stage::Root(root);
        Stage::PruneOnExit prune{base};
        const auto pending=Stage::ConsumeOwned(base,policy,[&](const auto& dir,const auto& relative,const auto& token,const auto& digest){
            return install(dir,relative,token,digest,false);
        },cancel);
        if(pending!=InstallResult::Absent)return pending;
        // Manual startup inputs use an explicit owner filename. An archive is
        // privately checksum-qualified and staged before any active DB opens.
        const auto zipRelative=fs::path("public-seed")/"wiki-reference.zip";
        const auto zip=base/zipRelative;
        Storage::CheckMaintenancePath(base,zipRelative);
        if(SeedPathPresent(zip)){
            RequireSeed(RegularSeedFile(zip,MaxSeedArchiveBytes),"Invalid Wiki seed ZIP");
            const auto bytes=fs::file_size(zip);
            const auto digest=DigestFile(zip,bytes,MaxSeedArchiveBytes,cancel);
            StageFile(base,zip,true,cancel);
            const auto result=Stage::ConsumeOwned(base,policy,[&](const auto& dir,const auto& relative,const auto& token,const auto& checksum){
                RequireSeed(DigestFile(zip,bytes,MaxSeedArchiveBytes,token)==digest,"Wiki seed ZIP changed");
                return install(dir,relative,token,checksum,false);
            },cancel);
            if(result==InstallResult::Installed)try{
                if(RegularSeedFile(zip,MaxSeedArchiveBytes)&&DigestFile(zip,bytes,MaxSeedArchiveBytes)==digest){
                    std::error_code ec;fs::remove(zip,ec);
                }
            }catch(...){}
            return result;
        }
        const auto relative=fs::path("public-seed")/policy.owner.filename;
        const auto checksum=fs::path(relative.u8string()+".sha256");
        Storage::CheckMaintenancePath(base,checksum);
        const auto digest=SeedPathPresent(base/checksum)?
            ParseSeedChecksum(Stage::ReadSmall(base/checksum),policy.owner.filename):std::string{};
        const auto result=install(base,relative,cancel,digest,true);
        if(result==InstallResult::Installed&&!SeedPathPresent(base/relative)&&!digest.empty()){
            std::error_code ec;fs::remove(base/checksum,ec);
        }
        return result;
    }catch(...){return InstallResult::Rejected;}
}
// A pending or manually supplied input always has priority, including an
// invalid input. Existing caches are not replaced by automatic bootstrap.
template<class Download>
inline PublicSeed::InstallResult InitializeWithDownload(const std::filesystem::path& root,
    const WikiEvents::Snapshot* embedded,bool automatic,Download download,
    const PublicSeed::SeedCancellation& cancel={},PublicSeed::ImportTimings* timings=nullptr){
    using namespace PublicSeed;
    const auto initial=Initialize(root,embedded,cancel,timings);
    if(initial!=InstallResult::Absent||!automatic)return initial;
    cancel.Checkpoint();
    download();
    cancel.Checkpoint();
    return Initialize(root,embedded,cancel,timings);
}
}
