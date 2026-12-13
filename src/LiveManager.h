#pragma once
// Serialized host-side operations. The caller supplies an independently
// pinned trust floor and bounded asset transport. No thread owned here.
// Production provisioning is deliberately absent.
#ifdef _WIN32
#include "LiveModule.h"
#include "LiveDistribution.h"
#include "HttpClient.h"
#include <functional>
#include <exception>

namespace AlterEgo::Live {
struct ManagerStatus {
    bool installed=false,active=false,restartRequired=false,rollbackAvailable=false;
    bool updateAvailable=false,offline=false,revoked=false;
    bool enabled=true,activationAllowed=true;
    std::optional<Identity> selected,process,candidate,rollbackIdentity;
    std::string version,availableVersion,message;
};
class Manager {
public:
    using Cancel=std::function<bool()>;
    using Fetch=std::function<Skinventory::HttpResponse(const std::string&,const Cancel&)>;
private:
    std::filesystem::path root_;
    TrustFloor trust_;
    SignedMetadata bootstrap_;
    Fetch fetch_;
    ModuleOwner module_;
    ManagerStatus status_;
    bool activationAttempted_=false,processCaptured_=false;
    struct Candidate {Manifest manifest;SignedMetadata pair;};
    std::optional<Candidate> candidate_;

    static std::string Url(std::string_view tag,std::string_view asset){
        auto url=std::string(Distribution::Origin)+"download/"+std::string(tag)+"/"+std::string(asset);
        Require(Distribution::Limit(url)>0,"distribution_asset");return url;
    }
    static void Checkpoint(const Cancel& cancel){
        Require(bool(cancel)&&!cancel(),"cancelled");
    }
    std::string Asset(std::string_view tag,std::string_view asset,const Cancel& cancel){
        Checkpoint(cancel);const auto url=Url(tag,asset);
        auto response=fetch_(url,cancel);Checkpoint(cancel);
        if(response.Neutral())throw std::runtime_error("cancelled");
        if(response.status_code!=200){
            const bool unavailable=response.networkUnavailable||response.status_code==404||
                response.status_code==429||(response.status_code>=500&&response.status_code<=599);
            throw std::runtime_error(unavailable?"distribution_unavailable":"distribution_rejected");
        }
        Require(!response.body.empty()&&response.body.size()<=Distribution::Limit(url),"distribution_size");
        return std::move(response.body);
    }
    SignedMetadata Pair(std::string_view tag,std::string_view stem,const Cancel& cancel){
        return {Asset(tag,std::string(stem)+".txt",cancel),Asset(tag,std::string(stem)+".sig",cancel)};
    }
    static std::string VersionText(const Manifest& manifest){
        return std::to_string(manifest.version[0])+"."+std::to_string(manifest.version[1])+"."+std::to_string(manifest.version[2]);
    }
    void RetryShutdown(){
        // Runtime caller owns the retry cadence. No force-unmapping.
        if(!status_.active&&module_.SelectedIdentity())module_.StopCooperatively();
    }
    void Observe(StateStore& store){
        const auto accepted=store.Current();
        const auto process=store.CaptureProcess(WindowsFiles::CurrentProcess());
        status_.selected=accepted.state.selected;status_.process=process.selected;
        status_.installed=bool(status_.selected);status_.enabled=process.enabled;
        status_.activationAllowed=process.activationAllowed;
        status_.restartRequired=!(status_.selected==status_.process)||
            (status_.enabled&&status_.installed&&!status_.activationAllowed);
        status_.rollbackIdentity=accepted.state.previous;
        status_.rollbackAvailable=bool(status_.rollbackIdentity);
    }
    void DrainDisabled(){
        if(status_.enabled&&status_.activationAllowed)return;
        activationAttempted_=true;status_.active=false;
        module_.StopCooperatively();
    }
    void RefreshLocalActivation(){
        {WindowsFiles::InstallLock lock(root_);StateStore store(lock.StatePath(),trust_);Observe(store);}
        DrainDisabled();
    }
    AcceptedPolicy ApplyPolicy(const SignedMetadata& pair){
        auto accepted=[&]{
            WindowsFiles::InstallLock lock(root_);
            Require(processCaptured_,"process_selection_unavailable");
            StateStore store(lock.StatePath(),trust_);
            // Capture has already completed locally, before any network operation.
            store.CaptureProcess(WindowsFiles::CurrentProcess());
            auto policy=store.UpdatePolicy(pair);
            if(status_.active&&!module_.Revalidate(policy)){
                status_.active=false;status_.revoked=true;
            }
            Observe(store);return policy;
        }();
        DrainDisabled();return accepted;
    }
    void ActivateCaptured(const Cancel& cancel){
        Checkpoint(cancel);
        if(activationAttempted_)return;
        WindowsFiles::InstallLock lock(root_);StateStore store(lock.StatePath(),trust_);
        Observe(store);
        activationAttempted_=true;
        if(!status_.enabled||!status_.activationAllowed)return;
        try{status_.active=module_.Start(lock,store);}
        catch(const std::exception& e){
            const std::string_view reason=e.what();
            if(reason=="revoked_release"||reason=="release_epoch"||reason=="unknown_key"||reason=="policy_required")
                status_.revoked=true;
            throw;
        }
    }
    static void Cleanup(WindowsFiles::InstallLock& lock,StateStore& store)noexcept{
        // Best-effort only; never turn a successful selection into a
        // failed install or delete a process-protected version.
        try{WindowsFiles::PruneExitedProcesses(store);lock.CleanupUnprotected(store);}catch(...){}
    }
    void ClearCandidate(){
        candidate_.reset();status_.candidate.reset();status_.updateAvailable=false;status_.availableVersion.clear();
    }
    Candidate Discover(const AcceptedPolicy& policy,const Cancel& cancel){
        // Fixed candidate tag, not GitHub latest. Re-fetch immutable
        // metadata before offering or downloading anything.
        const auto discovery=Pair("binary-channel","manifest",cancel);
        auto manifest=AuthenticateManifest(policy,discovery.bytes,discovery.signature,trust_.verify,Intent::Install);
        auto immutable=Pair(Distribution::ImmutableTag(manifest.epoch,manifest.sequence),"manifest",cancel);
        Require(immutable.bytes==discovery.bytes&&immutable.signature==discovery.signature,"publication_changed");
        return {std::move(manifest),std::move(immutable)};
    }
public:
    Manager(std::filesystem::path root,TrustFloor trust,SignedMetadata bootstrap,Fetch fetch)
        :root_(std::move(root)),trust_(std::move(trust)),bootstrap_(std::move(bootstrap)),fetch_(std::move(fetch)){
        Require(trust_.root.size()==64&&trust_.verify&&fetch_,"trust_unavailable");
        ValidateState(trust_.floor);
    }
    Manager(const Manager&)=delete;
    Manager& operator=(const Manager&)=delete;
    const ManagerStatus& Status()const{return status_;} // serialized owner only
    // Observations use the module call gate; they do not read mutable
    // management state or retain provider function pointers.
    uint64_t Capabilities(){return module_.Capabilities();}
    template<class Current> GWL_Status ManualLoad(const GWL_Request& roster,const GWL_Request& action,
        std::string_view target,Current&& current){
        return module_.ManualLoad(roster,action,target,std::forward<Current>(current));
    }
    template<class Current> Observation<GWL_BuildRow> ReadBuild(const GWL_Request& issued,GWL_ConfigurationScope scope,uint32_t capacity,Current&& current){
        return module_.ReadBuild(issued,scope,capacity,std::forward<Current>(current));
    }
    template<class Current> Observation<GWL_EquipmentRow> ReadEquipment(const GWL_Request& issued,GWL_ConfigurationScope scope,uint32_t capacity,Current&& current){
        return module_.ReadEquipment(issued,scope,capacity,std::forward<Current>(current));
    }
    template<class Current> Observation<GWL_EquipmentAppearanceRow> ReadAppearance(const GWL_Request& issued,GWL_ConfigurationScope scope,uint32_t capacity,Current&& current){
        return module_.ReadAppearance(issued,scope,capacity,std::forward<Current>(current));
    }
    template<class Current> Observation<GWL_ItemRow> ReadInventory(const GWL_Request& issued,uint32_t capacity,Current&& current){
        return module_.ReadInventory(issued,capacity,std::forward<Current>(current));
    }
    template<class Current> Observation<GWL_ItemRow> ReadSharedInventory(const GWL_Request& issued,uint32_t capacity,Current&& current){
        return module_.ReadSharedInventory(issued,capacity,std::forward<Current>(current));
    }
    template<class Current> Observation<GWL_ItemRow> ReadBank(const GWL_Request& issued,uint32_t capacity,Current&& current){
        return module_.ReadBank(issued,capacity,std::forward<Current>(current));
    }
    template<class Current> Observation<GWL_MaterialRow> ReadMaterials(const GWL_Request& issued,uint32_t capacity,Current&& current){
        return module_.ReadMaterials(issued,capacity,std::forward<Current>(current));
    }
    template<class Current> Observation<GWL_CollectionRow> ReadCollections(const GWL_Request& issued,uint32_t capacity,Current&& current){
        return module_.ReadCollections(issued,capacity,std::forward<Current>(current));
    }
    template<class Current> Observation<GWL_WalletRow> ReadWallet(const GWL_Request& issued,uint32_t capacity,Current&& current){
        return module_.ReadWallet(issued,capacity,std::forward<Current>(current));
    }
    template<class Current> Observation<GWL_VaultRow> ReadVault(const GWL_Request& issued,const std::vector<GWL_VaultExpected>& expected,uint32_t capacity,Current&& current){
        return module_.ReadVault(issued,expected,capacity,std::forward<Current>(current));
    }
    template<class Current> Observation<GWL_LocationRow> ReadLocations(const GWL_Request& issued,uint32_t capacity,Current&& current){
        return module_.ReadLocations(issued,capacity,std::forward<Current>(current));
    }
    template<class Current> Observation<GWL_PetRow> ReadPets(const GWL_Request& issued,uint32_t capacity,Current&& current){
        return module_.ReadPets(issued,capacity,std::forward<Current>(current));
    }
    // Early optional local preparation: capture the exact process selection
    // before another instance can install, but never map any module here.
    void Prepare(){
        if(processCaptured_)return;
        const auto initial=Live::AcceptPolicy(trust_.floor,bootstrap_.bytes,bootstrap_.signature,trust_.root,trust_.verify);
        Require(initial.state.revision==trust_.floor.revision&&initial.state.epoch==trust_.floor.epoch&&
            initial.state.policyDigest==trust_.floor.policyDigest,"bootstrap_policy");
        WindowsFiles::InstallLock lock(root_);
        const bool fresh=lock.CanInitialize();
        StateStore store(lock.StatePath(),trust_,fresh?std::optional<SignedMetadata>(bootstrap_):std::nullopt);
        lock.RecordInitialized();
        Observe(store);
        Cleanup(lock,store);
        processCaptured_=true;
        status_.message="Waiting for startup update check";
    }
    // Policy acceptance is independent of release discovery: an authentic
    // newer epoch/revocation survives a later manifest/download failure.
    void Check(const Cancel& cancel){
        Require(processCaptured_,"process_selection_unavailable");
        ClearCandidate();status_.offline=false;
        try{
            RefreshLocalActivation();RetryShutdown();
            std::optional<AcceptedPolicy> policy;
            try{policy=ApplyPolicy(Pair("security-policy","policy",cancel));}
            catch(const std::exception& e){
                // Only a genuine transport outage permits offline activation
                // against the last durable authenticated policy. Bad signatures,
                // replay, conflicts, local errors and cancellation fail closed.
                if(std::string_view(e.what())=="distribution_unavailable"){
                    status_.offline=true;
                    ActivateCaptured(cancel);
                }
                throw;
            }
            // A valid policy is already durable. Failure to discover a release
            // cannot undo it or prevent a still-authorized selected version
            // from activating. Do not activate on cancellation.
            std::exception_ptr discoveryFailure;
            try{
                auto next=Discover(*policy,cancel);
                const auto id=Identify(next.manifest);
                if(!status_.selected||!(*status_.selected==id)){
                    status_.candidate=id;status_.updateAvailable=true;
                    status_.availableVersion=VersionText(next.manifest);candidate_=std::move(next);
                    status_.message="Verified release available";
                }else status_.message="Selected release is current";
            }catch(...){discoveryFailure=std::current_exception();}
            ActivateCaptured(cancel);
            if(discoveryFailure)std::rethrow_exception(discoveryFailure);
        }catch(const std::exception& e){
            status_.offline=std::string_view(e.what())=="distribution_unavailable";
            status_.message=e.what();throw;
        }
    }
    // Only an explicit action may call this, with the exact candidate
    // observed by the user. Do not silently select a newly published release.
    void Install(const Identity& approved,const Cancel& cancel){
        Require(processCaptured_,"process_selection_unavailable");
        Require(candidate_&&Identify(candidate_->manifest)==approved,"candidate_changed");
        const auto policy=ApplyPolicy(Pair("security-policy","policy",cancel));
        const auto next=Discover(policy,cancel);
        Require(Identify(next.manifest)==approved&&next.pair.bytes==candidate_->pair.bytes&&
            next.pair.signature==candidate_->pair.signature,"candidate_changed");
        const auto binary=Asset(Distribution::ImmutableTag(approved.epoch,approved.sequence),"GW2Live.dll",cancel);
        VerifyBinary(next.manifest,binary);Checkpoint(cancel);
        WindowsFiles::InstallLock lock(root_);StateStore store(lock.StatePath(),trust_);
        store.CaptureProcess(WindowsFiles::CurrentProcess());
        store.Select(next.pair,binary,Intent::Install,[&](const Manifest& manifest){
            Checkpoint(cancel);lock.Promote(manifest,next.pair,binary);
        });
        Observe(store);Cleanup(lock,store);status_.version=VersionText(next.manifest);ClearCandidate();
        status_.message=status_.enabled?"Installed; restart the game to activate":"Installed; capabilities disabled";
    }
    void SetEnabled(bool enabled){
        Require(processCaptured_,"process_selection_unavailable");
        // Close and drain local admission even if preference persistence fails.
        // Report failure rather than claiming the durable choice was saved.
        if(!enabled){activationAttempted_=true;status_.active=false;module_.StopCooperatively();}
        {
            WindowsFiles::InstallLock lock(root_);StateStore store(lock.StatePath(),trust_);
            Observe(store);store.SetEnabled(enabled);Observe(store);
        }
        // The transaction is complete; never hold InstallLock across drainage.
        DrainDisabled();
        status_.message=enabled?(status_.restartRequired?"Enabled; restart the game to activate":"Capabilities enabled"):
            "Capabilities disabled; installed release retained";
    }
    void Remove(){
        Require(processCaptured_,"process_selection_unavailable");
        WindowsFiles::InstallLock lock(root_);StateStore store(lock.StatePath(),trust_);
        store.CaptureProcess(WindowsFiles::CurrentProcess());store.Remove();Observe(store);Cleanup(lock,store);
        ClearCandidate();status_.message="Removal selected; restart the game";
    }
    void Rollback(const Identity& approved){
        Require(processCaptured_,"process_selection_unavailable");
        WindowsFiles::InstallLock lock(root_);StateStore store(lock.StatePath(),trust_);
        store.CaptureProcess(WindowsFiles::CurrentProcess());
        Observe(store);
        Require(status_.rollbackIdentity&&*status_.rollbackIdentity==approved,"rollback_changed");
        auto version=lock.Open(approved);const auto pair=version.Metadata();const auto binary=version.Binary();
        store.Select(pair,binary,Intent::ExplicitRollback,[&](const Manifest& manifest){version.Compare(manifest,pair);});
        Observe(store);Cleanup(lock,store);ClearCandidate();status_.message="Rollback selected; restart the game";
    }
    void Shutdown(){
        status_.active=false;
        // Bounded retry count is not a force-unload deadline. The companion
        // is retained if it cannot confirm successful shutdown.
        if(module_.StopCooperatively()!=ModuleOwner::StopResult::Stopped)module_.RetainUntilExit();
    }
};
} // namespace AlterEgo::Live
#endif
