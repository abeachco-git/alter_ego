#pragma once
// One local-first bootstrap attempt, independent of host callbacks and HTTP.
// The caller supplies the existing public owner and, only when authorized,
// a bounded transport. No URL, publisher or distribution trust root here.
#include "PublicSeedMerge.h"
#include "CacheMaintenance.h"
#include <functional>
namespace AlterEgo::PublicSeed {
struct SeedInput {
    std::filesystem::path db,manifest;
    std::string trustedManifestDigest;
    bool rejectedPath=false;
};
enum class BootstrapFailure { None, Retrieval, Admission, Merge, Retention, Owner };
inline const char* FailureKey(BootstrapFailure failure){
    switch(failure){
    case BootstrapFailure::Retrieval:return "public_seed_failure_retrieval";
    case BootstrapFailure::Admission:return "public_seed_failure_admission";
    case BootstrapFailure::Merge:return "public_seed_failure_merge";
    case BootstrapFailure::Retention:return "public_seed_failure_retention";
    case BootstrapFailure::Owner:return "public_seed_failure_owner";
    default:throw std::runtime_error("Invalid seed failure stage");
    }
}
inline constexpr std::array<BootstrapFailure,5> BootstrapFailures{{
    BootstrapFailure::Retrieval,BootstrapFailure::Admission,BootstrapFailure::Merge,BootstrapFailure::Retention,BootstrapFailure::Owner}};
inline void ClearBootstrapFailure(Database::Connection& db){
    auto q=db.Prepare("DELETE FROM reference_freshness WHERE dataset=?");
    for(auto f:BootstrapFailures){q.Bind(1,std::string(FailureKey(f)));q.Execute();q.Reset();}
}
inline BootstrapFailure ReadBootstrapFailure(Database::Connection& db){
    for(auto f:BootstrapFailures)if(PublicCatalog::Fresh(db,FailureKey(f))>0)return f;
    return BootstrapFailure::None;
}
inline void ScheduleBootstrapRetry(Database::Connection& db){
    PublicCatalog::Mark(db,"public_seed_manual",1);
}
inline void RecordBootstrapAttempt(Database::Connection& db,int64_t stamp,BootstrapFailure failure){
    Database::Transaction tx(db);
    PublicCatalog::MarkAttempt(db,"public_seed_attempt",stamp);
    db.Exec("DELETE FROM reference_freshness WHERE dataset='public_seed_manual'");
    ClearBootstrapFailure(db);
    if(failure!=BootstrapFailure::None)PublicCatalog::Mark(db,FailureKey(failure),stamp);
    tx.Commit();
}
inline bool SeedPathPresent(const std::filesystem::path& p){
    std::error_code ec;const auto status=std::filesystem::symlink_status(p,ec);
    if(ec==std::errc::no_such_file_or_directory)return false;
    if(ec)throw std::runtime_error("Cannot inspect seed path");
    return status.type()!=std::filesystem::file_type::not_found;
}
// Inspect explicit input separately from the retained root. An unsafe
// supplied path is an admission failure, not a reason to skip retained data.
inline std::optional<SeedInput> InspectSuppliedSeed(const std::filesystem::path& base){
    try{
        Storage::CheckMaintenancePath(base,"public-seed");
        const auto input=base/"public-seed";
        if(!SeedPathPresent(input))return std::nullopt;
        RequireSeed(std::filesystem::is_directory(std::filesystem::symlink_status(input)),"Invalid supplied seed directory");
        return SeedInput{input/"public.db",input/"manifest.json",{}};
    }catch(...){
        return SeedInput{{},{},{},true};
    }
}
// The two fixed slots are private, rebuildable candidate artifacts, not
// active repositories. Publish only the small pointer atomically after the
// admitted stage has been merged; a failed replacement retains the old slot.
class RetainedSeed {
    std::filesystem::path root_;
    struct Pointer{char slot;std::string digest;};
    std::optional<Pointer> CurrentPointer()const{
        const auto file=root_/"current";
        if(!SeedPathPresent(file))return std::nullopt;
        RequireSeed(RegularSeedFile(file,66)&&std::filesystem::file_size(file)==66,"Invalid retained seed pointer");
        std::ifstream in(file,std::ios::binary);std::string body(66,'\0');
        RequireSeed(bool(in.read(body.data(),66))&&in.peek()==std::char_traits<char>::eof(),"Invalid retained seed pointer");
        RequireSeed((body[0]=='a'||body[0]=='b')&&body[1]=='\n'&&HexDigest(Json(body.substr(2))),"Invalid retained seed pointer");
        return Pointer{body[0],body.substr(2)};
    }
    std::filesystem::path Slot(char slot)const{return root_/std::string(1,slot);}
    static void RemoveInactive(const std::filesystem::path& slot,const SeedCancellation& cancel){
        namespace fs=std::filesystem;
        if(!SeedPathPresent(slot))return;
        RequireSeed(fs::is_directory(fs::symlink_status(slot)),"Invalid inactive seed slot");
        for(const auto& entry:fs::directory_iterator(slot)){
            const auto name=entry.path().filename().u8string();
            RequireSeed((name=="public.db"||name=="manifest.json")&&fs::is_regular_file(entry.symlink_status()),"Unexpected inactive seed file");
        }
        // Even in an inactive classified slot, do not delete damaged or
        // foreign files. Only a fully verified prior candidate may be retired.
        VerifyCandidateFile(slot/"public.db",slot/"manifest.json",AdmissionEvidence{false,{},cancel});
        cancel.Checkpoint();
        // Only remove files belonging to this inactive, explicitly classified
        // candidate slot. Never delete an unknown or active database.
        fs::remove(slot/"public.db");fs::remove(slot/"manifest.json");fs::remove(slot);
    }
public:
    explicit RetainedSeed(std::filesystem::path root):root_(std::move(root)){}
    const std::filesystem::path& Root()const{return root_;}
    std::optional<SeedInput> Current()const{
        const auto p=CurrentPointer();if(!p)return std::nullopt;
        const auto slot=Slot(p->slot);
        RequireSeed(std::filesystem::is_directory(std::filesystem::symlink_status(slot)),"Invalid retained seed slot");
        return SeedInput{slot/"public.db",slot/"manifest.json",p->digest};
    }
    void Publish(const std::filesystem::path& stagedDb,const std::filesystem::path& stagedManifest,const SeedCancellation& cancel){
        namespace fs=std::filesystem;
        cancel.Checkpoint();
        const auto previous=CurrentPointer();
        const auto digest=DigestFile(stagedManifest,fs::file_size(stagedManifest),MaxSeedManifestBytes,cancel);
        if(previous&&previous->digest==digest){
            // The active bytes might have been damaged independently. Do not
            // assume a matching manifest pointer proves the active DB intact.
            const auto slot=Slot(previous->slot);
            try{
                AdmissionEvidence evidence{false,digest,cancel};
                VerifyCandidateFile(slot/"public.db",slot/"manifest.json",evidence);
                return;
            }catch(...){cancel.Checkpoint();}
        }
        const char next=previous&&previous->slot=='a'?'b':'a';
        const auto destination=Slot(next);
        RemoveInactive(destination,cancel);
        cancel.Checkpoint();
        fs::rename(stagedDb.parent_path(),destination);
        cancel.Checkpoint();
        std::string error;
        RequireSeed(Storage::ReplaceFile(root_/"current",std::string(1,next)+"\n"+digest,error),"Cannot publish retained seed pointer");
    }
};
struct BootstrapResult{
    std::set<std::string> missing;
    BootstrapFailure failure=BootstrapFailure::None;
    bool attempted=false,retained=false,cancelled=false,coalesced=false,deferred=false;
};
inline const char* BootstrapStatus(const BootstrapResult& r){
    if(r.coalesced)return "Public seed bootstrap already running";
    if(r.cancelled)return "Public seed bootstrap cancelled; committed data retained";
    if(r.failure==BootstrapFailure::Owner)return "Public seed owner unavailable; existing database retained";
    if(r.failure==BootstrapFailure::Retrieval)return "Public seed retrieval failed; verified data retained; ordinary API fallback available";
    if(r.failure==BootstrapFailure::Admission)return "Public seed rejected; verified data retained; ordinary API fallback available";
    if(r.failure==BootstrapFailure::Merge)return "Public seed merge incomplete; committed data retained; ordinary API fallback available";
    if(r.failure==BootstrapFailure::Retention)return "Public seed retention failed; prior candidate retained";
    if(r.deferred)return "Public seed retry deferred; ordinary API fallback available";
    if(r.missing.empty())return r.attempted||r.retained?"Public seed bootstrap complete":"Required public catalogs already local";
    return r.attempted||r.retained?"Partial public seed coverage; ordinary API fallback available":"No public seed supplied; ordinary API fallback available";
}
// An injected retrieval must honor this cancellation/deadline and the existing
// candidate byte limits. It returns temporary paths and independent manifest
// trust evidence; the actual addon has no remote transport configured.
using SeedTransport=std::function<std::optional<SeedInput>(const SeedCancellation&)>;
class Bootstrapper{
    std::atomic<bool> busy_{false};
    struct Budget{
        SeedCancellation caller;
        std::chrono::steady_clock::time_point deadline;
        static bool Stop(void* value)noexcept{
            auto& self=*static_cast<Budget*>(value);
            return std::chrono::steady_clock::now()>=self.deadline||
                (self.caller.cancelled&&self.caller.cancelled(self.caller.context));
        }
    };
public:
    // WithLocal calls the synchronous command on the existing public owner.
    // Never hold its lock while reading a candidate, copying, or retrieving.
    template<class WithLocal>
    BootstrapResult Run(const std::filesystem::path& retainedRoot,const std::set<std::string>& required,
        WithLocal withLocal,const std::optional<SeedInput>& supplied={},const SeedTransport& retrieve={},
        bool manual=false,const SeedCancellation& caller={},int64_t now=PublicCatalog::Now()){
        BootstrapResult result;result.missing=required;
        if(busy_.exchange(true)){result.coalesced=true;return result;}
        struct Release{std::atomic<bool>& busy;~Release(){busy=false;}} release{busy_};
        Budget budget{caller,std::chrono::steady_clock::now()+std::chrono::minutes(3)};
        const SeedCancellation cancel{Budget::Stop,&budget};
        int64_t lastAttempt=0;bool retry=false;
        auto plan=[&]{withLocal([&](auto& db){result.missing=MissingCatalogs(db,required);});};
        auto callerStopped=[&]{return caller.cancelled&&caller.cancelled(caller.context);};
        try{
            cancel.Checkpoint();
            withLocal([&](auto& db){
                result.missing=MissingCatalogs(db,required);
                lastAttempt=PublicCatalog::Fresh(db,"public_seed_attempt");
                retry=manual||PublicCatalog::Fresh(db,"public_seed_manual")>0;
                result.failure=ReadBootstrapFailure(db);
            });
            if(result.missing.empty()){result.failure=BootstrapFailure::None;return result;}
            if(!supplied&&!retrieve&&!SeedPathPresent(retainedRoot))return result;
            namespace fs=std::filesystem;
            fs::create_directories(retainedRoot);
            RequireSeed(fs::is_directory(fs::symlink_status(retainedRoot)),"Invalid seed staging root");
            RetainedSeed retained(retainedRoot);
            auto apply=[&](const SeedInput& input,bool remote,bool retain){
                BootstrapFailure stage=BootstrapFailure::Admission;
                try{
                    RequireSeed(!input.rejectedPath,"Invalid supplied seed path");
                    AdmissionEvidence evidence{remote,input.trustedManifestDigest,cancel};
                    WithValidatedCandidate(retained.Root(),input.db,input.manifest,evidence,
                        [&](const fs::path& dbPath,const fs::path& manifestPath){
                            stage=BootstrapFailure::Merge;
                            {
                                Database::Connection source(dbPath.u8string(),Database::Connection::OpenMode::ReadOnly);
                                source.BoundUntrustedRead(std::chrono::seconds(90),cancel.cancelled,cancel.context);
                                std::ifstream manifestStream(manifestPath,std::ios::binary);
                                std::string manifestText((std::istreambuf_iterator<char>(manifestStream)),{});
                                const auto coverage=Untrusted::Parse(manifestText,Untrusted::PublicApi).at("coverage");
                                const auto missing=result.missing;
                                for(const auto& key:missing){
                                    cancel.Checkpoint();
                                    if(AdditionalCatalog::Supported(key)){
                                        if(!AdditionalCatalog::Read(source,key).observed)continue;
                                        const auto observation=ReadAdditionalCandidate(source,key,cancel);
                                        withLocal([&](auto& db){(void)CommitMissingAdditionalCatalog(db,observation,cancel);});
                                    }else{
                                        const auto& entry=coverage.at(key);
                                        if(entry.is_null()&&key!="skills")continue;
                                        const auto observation=ReadBaseCandidate(source,key,cancel,!entry.is_null()&&entry.value("complete",true));
                                        withLocal([&](auto& db){(void)CommitMissingBaseCatalog(db,observation,cancel);});
                                    }
                                }
                            } // Close the source before renaming on Windows.
                            plan();
                            if(retain){stage=BootstrapFailure::Retention;retained.Publish(dbPath,manifestPath,cancel);}
                            result.retained=true;
                        });
                    return true;
                }catch(...){
                    if(callerStopped()){result.cancelled=true;return false;}
                    result.failure=stage;return false;
                }
            };
            // Explicit supplied/injected candidates are attempted at most
            // once, only for missing required coverage. Prior retained
            // evidence is still usable when retrieval or admission fails.
            const bool eligible=retry||lastAttempt<=0||now-lastAttempt>=PublicCatalog::Retry;
            if((supplied||retrieve)&&eligible){
                result.attempted=true;result.failure=BootstrapFailure::None;
                if(supplied)(void)apply(*supplied,false,true);
                else {
                    try{
                        auto input=retrieve(cancel);cancel.Checkpoint();
                        if(!input)result.failure=BootstrapFailure::Retrieval;
                        else (void)apply(*input,true,true);
                    }catch(...){
                        if(callerStopped())result.cancelled=true;
                        else result.failure=BootstrapFailure::Retrieval;
                    }
                }
            }else if(supplied||retrieve)result.deferred=true;
            if(!result.cancelled&&!result.missing.empty()){
                const auto failure=result.failure;
                try{
                    if(auto prior=retained.Current()){
                        (void)apply(*prior,false,false);
                        if(failure!=BootstrapFailure::None)result.failure=failure;
                    }
                }catch(...){if(!result.cancelled&&failure==BootstrapFailure::None)result.failure=BootstrapFailure::Admission;}
            }
            if(!result.cancelled){
                plan();
                if(result.attempted||(!result.deferred&&result.failure!=BootstrapFailure::None&&lastAttempt<=0))
                    withLocal([&](auto& db){RecordBootstrapAttempt(db,now,result.failure);});
            }
        }catch(...){
            if(callerStopped())result.cancelled=true;
            else result.failure=BootstrapFailure::Owner;
        }
        return result;
    }
};
}
