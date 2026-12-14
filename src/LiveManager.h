#pragma once
// Serialized host-side installation and activation. No thread owned here.
#ifdef _WIN32
#include "LiveModule.h"
#include "LiveDistribution.h"
#include "HttpClient.h"
#include <functional>

namespace AlterEgo::Live {
struct ManagerStatus {
    bool installed=false,active=false,restartRequired=false,rollbackAvailable=false;
    bool updateAvailable=false,offline=false,enabled=false,activationAllowed=false;
    std::optional<Identity> selected,process,rollbackIdentity;
    std::optional<ReleaseOffer> candidate;
    std::string availableVersion,message,activationFailure;
};
class Manager {
public:
    using Cancel=std::function<bool()>;
    using Fetch=std::function<Skinventory::HttpResponse(const std::string&,const Cancel&)>;
private:
    std::filesystem::path root_;
    Fetch fetch_;
    ModuleOwner module_;
    ManagerStatus status_;
    bool activationAttempted_=false,processCaptured_=false;
    std::optional<Identity> candidateBase_;

    static void Checkpoint(const Cancel& cancel){Require(bool(cancel)&&!cancel(),"cancelled");}
    std::string Asset(const std::string& url,const Cancel& cancel){
        Checkpoint(cancel);const auto limit=Distribution::Limit(url);Require(limit>0,"distribution_asset");
        auto response=fetch_(url,cancel);Checkpoint(cancel);
        if(response.Neutral())throw std::runtime_error("cancelled");
        if(response.status_code!=200){
            const bool unavailable=response.networkUnavailable||response.status_code==404||
                response.status_code==429||(response.status_code>=500&&response.status_code<=599);
            throw std::runtime_error(unavailable?"distribution_unavailable":"distribution_rejected");
        }
        Require(!response.body.empty()&&response.body.size()<=limit,"distribution_size");
        return std::move(response.body);
    }
    ReleaseOffer Discover(const Cancel& cancel){
        auto offer=Distribution::ParseRelease(Asset(std::string(Distribution::LatestApi),cancel));
        const auto checksum=Asset(Distribution::Url(offer.tag,"GW2Live.dll.sha256"),cancel);
        return Distribution::CompleteOffer(std::move(offer),checksum);
    }
    void Observe(StateStore& store){
        const auto state=store.Current();
        const auto process=store.CaptureProcess(WindowsFiles::CurrentProcess());
        status_.selected=state.selected;status_.process=process.selected;
        status_.installed=bool(status_.selected);status_.enabled=process.enabled;
        status_.activationAllowed=process.activationAllowed;
        status_.restartRequired=!(status_.selected==status_.process)||
            (status_.enabled&&status_.installed&&!status_.activationAllowed);
        status_.rollbackIdentity=state.previous;status_.rollbackAvailable=bool(state.previous);
    }
    void DrainDisabled(){
        if(status_.enabled&&status_.activationAllowed)return;
        activationAttempted_=true;status_.active=false;module_.StopCooperatively();
    }
    void RefreshLocal(){
        {WindowsFiles::InstallLock lock(root_);StateStore store(lock.StatePath());Observe(store);}
        DrainDisabled();
        if(!status_.active&&module_.SelectedIdentity())module_.StopCooperatively();
    }
    static void Cleanup(WindowsFiles::InstallLock& lock,StateStore& store)noexcept{
        try{WindowsFiles::PruneExitedProcesses(store);lock.CleanupUnprotected(store);}catch(...){}
    }
    void ClearCandidate(){
        status_.candidate.reset();candidateBase_.reset();status_.updateAvailable=false;status_.availableVersion.clear();
    }
    void InstallBytes(WindowsFiles::InstallLock& lock,StateStore& store,const Identity& id,
        std::string_view bytes,const Cancel& cancel){
        Checkpoint(cancel);
        store.Select(id,bytes,Intent::Install,[&](const Identity& selected){
            Checkpoint(cancel);lock.Promote(selected,bytes);
        });
        Observe(store);Cleanup(lock,store);ClearCandidate();
        status_.message=status_.enabled?"Installed; restart the game to activate":"Installed; enable Live and restart to activate";
    }
public:
    Manager(std::filesystem::path root,Fetch fetch):root_(std::move(root)),fetch_(std::move(fetch)){
        Require(bool(fetch_),"distribution_unavailable");
    }
    Manager(const Manager&)=delete;
    Manager& operator=(const Manager&)=delete;
    const ManagerStatus& Status()const{return status_;}
    // Read on the serialized management worker, not from the UI thread.
    const std::optional<Identity>& MappedIdentity()const{return module_.SelectedIdentity();}
    std::optional<GWL_Info> RunningInfo()const{return module_.RunningInfo();}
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
    // Capture the process selection locally before any network work.
    void Prepare(){
        if(processCaptured_)return;
        WindowsFiles::InstallLock lock(root_);
        StateStore store(lock.StatePath(),lock.CanInitialize());lock.RecordInitialized();
        Observe(store);Cleanup(lock,store);processCaptured_=true;
        status_.message="Local companion ready";
    }
    void Activate(const Cancel& cancel){
        Require(processCaptured_,"process_selection_unavailable");Checkpoint(cancel);
        if(activationAttempted_)return;
        activationAttempted_=true;
        try{
            WindowsFiles::InstallLock lock(root_);StateStore store(lock.StatePath());Observe(store);
            if(!status_.enabled||!status_.activationAllowed)return;
            status_.active=module_.Start(lock,store);
            if(status_.active)status_.message="Companion active";
        }catch(const std::exception& e){
            // Activation is a process-session outcome, not an update-check
            // message. Keep it until restart even when selection changes.
            status_.active=false;status_.activationFailure=e.what();
            throw;
        }
    }
    std::filesystem::path CompanionFolder(){
        WindowsFiles::InstallLock lock(root_);return lock.CompanionPath();
    }
    void ImportManual(const Cancel& cancel){
        Require(processCaptured_,"process_selection_unavailable");
        WindowsFiles::InstallLock lock(root_);StateStore store(lock.StatePath());Observe(store);
        Require(status_.enabled,"enable_live_first");Checkpoint(cancel);
        const auto bytes=lock.ManualBinary();Require(bool(bytes),"manual_dll_missing");
        const Identity id{0,0,Digest(*bytes)};
        InstallBytes(lock,store,id,*bytes,cancel);
    }
    void Check(const Cancel& cancel){
        Require(processCaptured_,"process_selection_unavailable");
        ClearCandidate();status_.offline=false;
        try{
            RefreshLocal();
            auto offer=Discover(cancel);
            if(!status_.selected||*status_.selected!=offer.id){
                candidateBase_=status_.selected;status_.availableVersion=offer.tag;
                status_.candidate=std::move(offer);status_.updateAvailable=true;
                status_.message="GitHub release available";
            }else status_.message="Selected release is current";
        }catch(const std::exception& e){
            status_.offline=std::string_view(e.what())=="distribution_unavailable";
            status_.message=e.what();throw;
        }
    }
    void Install(const ReleaseOffer& approved,const Cancel& cancel){
        Require(processCaptured_,"process_selection_unavailable");
        try{
            Require(status_.candidate&&*status_.candidate==approved,"candidate_changed");
            Require(Discover(cancel)==approved,"candidate_changed");
            const auto binary=Asset(Distribution::Url(approved.tag,"GW2Live.dll"),cancel);
            Require(binary.size()==approved.size,"binary_size");
            VerifyBinary(approved.id,binary);
            // Recheck identity after transfer as well as before it.
            Require(Discover(cancel)==approved,"candidate_changed");Checkpoint(cancel);
            WindowsFiles::InstallLock lock(root_);StateStore store(lock.StatePath());Observe(store);
            Require(status_.selected==candidateBase_,"candidate_changed");
            InstallBytes(lock,store,approved.id,binary,cancel);
        }catch(...){ClearCandidate();throw;}
    }
    void SetEnabled(bool enabled){
        Require(processCaptured_,"process_selection_unavailable");
        if(!enabled){activationAttempted_=true;status_.active=false;module_.StopCooperatively();}
        {
            WindowsFiles::InstallLock lock(root_);StateStore store(lock.StatePath());
            Observe(store);store.SetEnabled(enabled);Observe(store);
        }
        DrainDisabled();
        status_.message=enabled?(status_.restartRequired?"Enabled; restart the game to activate":"Live enabled"):
            "Live disabled; installed DLL retained";
    }
    void Remove(){
        Require(processCaptured_,"process_selection_unavailable");
        WindowsFiles::InstallLock lock(root_);StateStore store(lock.StatePath());
        Observe(store);store.Remove();Observe(store);Cleanup(lock,store);
        ClearCandidate();status_.message="Removal selected; restart the game";
    }
    void Rollback(const Identity& approved){
        Require(processCaptured_,"process_selection_unavailable");
        WindowsFiles::InstallLock lock(root_);StateStore store(lock.StatePath());Observe(store);
        Require(status_.rollbackIdentity&&*status_.rollbackIdentity==approved,"rollback_changed");
        auto version=lock.Open(approved);const auto binary=version.Binary();
        store.Select(approved,binary,Intent::ExplicitRollback,[&](const Identity& id){version.Verify(id);});
        Observe(store);Cleanup(lock,store);ClearCandidate();status_.message="Rollback selected; restart the game";
    }
    void Shutdown(){
        status_.active=false;
        if(module_.StopCooperatively()!=ModuleOwner::StopResult::Stopped)module_.RetainUntilExit();
    }
};
} // namespace AlterEgo::Live
#endif
