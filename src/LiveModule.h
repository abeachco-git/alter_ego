#pragma once
// Owner-thread lifecycle for the optional user-trusted companion.
// No DllMain, networking, game access or automatic production activation.
#ifdef _WIN32
#include "LiveWindowsFiles.h"
#include "LiveInterface.h"
#include "CallbackLifetime.h"
#include <memory>

namespace AlterEgo::Live {
class ModuleOwner {
    HMODULE module_=nullptr;
    std::unique_ptr<WindowsFiles::VersionLease> version_;
    std::optional<Identity> identity_;
    GWL_ApiV1_9 interface_{};
    const GWL_ApiV1_2& Scoped()const{return interface_.achievements.instances.vault.extended.location.appearance.scoped;}
    const GWL_ApiV1_1& Legacy()const{return Scoped().observation;}
    std::uint32_t token_=0;
    Callbacks::Gate control_; // lifecycle owner only
    Callbacks::Gate calls_;   // admitted runtime callers
    bool retained_=false,running_=false;
#ifdef AE_LIVE_MODULE_QUALIFICATION
    uint32_t maxMinor_;
#endif

    template<class Pointer>
    static bool OwnsAddress(HMODULE module,Pointer pointer){
        if(!pointer)return false;
        LPCWSTR address=nullptr;
        static_assert(sizeof(address)==sizeof(pointer));
        std::memcpy(&address,&pointer,sizeof(address));
        HMODULE owner=nullptr;
        return GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|
            GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,address,&owner)!=FALSE&&owner==module;
    }
    static bool LoadedPath(HMODULE module,const std::filesystem::path& expected){
        std::wstring name(32768,L'\0');
        const DWORD n=GetModuleFileNameW(module,name.data(),static_cast<DWORD>(name.size()));
        if(!n||n>=name.size())return false;
        name.resize(n);
        return WindowsFiles::SamePath(name,expected.native())||
            WindowsFiles::SamePath(name,L"\\\\?\\"+expected.native());
    }
    void CloseControls(){
        control_.Close();control_.Drain();interface_={};token_=0;
    }
    bool UnmapClosed(){
        // Only before initialization or after cooperative shutdown.
        CloseControls();
        if(module_&&!FreeLibrary(module_)){retained_=true;return false;}
        module_=nullptr;version_.reset();identity_.reset();retained_=false;return true;
    }
    template<class Row,uint32_t Maximum,class Pointer,class Current>
    Observation<Row> Read(Pointer member,const GWL_Request& issued,uint32_t capacity,Current&& current){
        Callbacks::Gate::Lease call(calls_);
        if(!call)return {ReadDisposition::Unavailable,GWL_STOPPING,{},{}};
        // API and token are immutable for the lifetime of the call lease.
        // No read of the lifecycle owner's mutable running_ flag is needed.
        return Detail::InvokeRead<Row,Maximum>(Legacy().*member,token_,issued,capacity,
            std::forward<Current>(current));
    }
public:
    enum class StopResult { Stopped, Busy, Retained };
#ifdef AE_LIVE_MODULE_QUALIFICATION
    explicit ModuleOwner(uint32_t maxMinor=GWL_ABI_ARMORY_MINOR):maxMinor_(maxMinor){}
#else
    ModuleOwner()=default;
#endif
    ModuleOwner(const ModuleOwner&)=delete;
    ModuleOwner& operator=(const ModuleOwner&)=delete;
    // Never implicitly call external code or FreeLibrary from destruction.
    // The Runtime::Slot owner must explicitly drain before release.
    ~ModuleOwner()=default;

    // Called under the installation lock on the lifecycle owner worker.
    // An absent process selection is a successful dormant result.
    bool Start(WindowsFiles::InstallLock& lock,StateStore& store){
        Require(!module_&&!retained_,"module_already_owned");
        auto selection=store.CaptureProcess(WindowsFiles::CurrentProcess());
        if(!selection.enabled||!selection.activationAllowed||!selection.selected)return false;
        auto version=std::make_unique<WindowsFiles::VersionLease>(lock.Open(*selection.selected));
        version->Verify(*selection.selected);
        Require(!GetModuleHandleW(L"GW2Live.dll"),"module_already_mapped");
        const auto path=version->DllPath();
        // Protected ancestry and exact verified file handles remain alive
        // across mapping. No process-wide search-path modification.
        module_=LoadLibraryExW(path.c_str(),nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        Require(module_!=nullptr,"module_map");
        version_=std::move(version);identity_=std::move(selection.selected);
        bool initializationAttempted=false;
        try{
            Require(LoadedPath(module_,path),"module_path");
            auto exported=GetProcAddress(module_,"GW2Live_GetInterface");
            Require(OwnsAddress(module_,exported),"interface_export");
            GWL_Discover discover=nullptr;
            static_assert(sizeof(discover)==sizeof(exported));
            std::memcpy(&discover,&exported,sizeof(discover));
            control_.Open();
            {
                Callbacks::Gate::Lease control(control_);
                Require(bool(control),"interface_admission");
                interface_=NegotiateArmoryInterface(discover
#ifdef AE_LIVE_MODULE_QUALIFICATION
                    ,maxMinor_
#endif
                );
                const auto& ext=interface_.achievements.instances.vault.extended;
                Require(OwnsAddress(module_,Legacy().base.initialize)&&OwnsAddress(module_,Legacy().base.echo)&&
                    OwnsAddress(module_,Legacy().base.shutdown),"interface_functions");
                const auto owned=[&](auto pointer){return !pointer||OwnsAddress(module_,pointer);};
                Require(owned(Legacy().read_build)&&owned(Legacy().read_equipment)&&owned(Legacy().read_inventory)&&
                    owned(Legacy().read_shared_inventory)&&owned(Legacy().read_bank)&&owned(Legacy().read_materials)&&
                    owned(Legacy().read_collections)&&owned(Legacy().read_wallet)&&owned(Legacy().read_vault)&&
                    owned(Legacy().read_pets)&&owned(Legacy().read_load_roster)&&owned(Legacy().fast_load)&&
                    owned(Scoped().read_scoped_build)&&owned(Scoped().read_scoped_equipment)&&
                    owned(ext.location.appearance.read_scoped_appearance)&&owned(ext.location.read_locations)&&
                    owned(ext.read_extended_build)&&owned(ext.read_extended_pets)&&owned(ext.read_extended_equipment)&&
                    owned(ext.read_bound_inventory)&&owned(ext.read_bound_shared_inventory)&&owned(ext.read_bound_bank)&&
                    owned(interface_.achievements.instances.vault.read_independent_vault)&&owned(interface_.achievements.instances.read_equipment_instances)&&owned(interface_.achievements.read_achievements)&&owned(interface_.read_armory),"interface_functions");
                initializationAttempted=true;
                std::uint32_t token=0;
                const auto status=Legacy().base.initialize(&token);
                Require(status==GWL_OK&&token!=0,"interface_initialize");
                token_=token;
            }
            calls_.Open();running_=true;return true;
        }catch(...){
            running_=false;calls_.Close();calls_.Drain();
            if(initializationAttempted){
                // Failed/ambiguous initialization is not proof of quiescence.
                CloseControls();retained_=true;
            }else UnmapClosed();
            throw;
        }
    }
    // Owner only. Runtime callers drain before shutdown. BUSY preserves the
    // mapped module and token for a later retry, with admission closed.
    StopResult Stop(){
        running_=false;calls_.Close();calls_.Drain();
        if(!module_)return StopResult::Stopped;
        if(retained_)return StopResult::Retained;
        Require(token_!=0&&Legacy().base.shutdown!=nullptr,"interface_shutdown");
        GWL_Status status=GWL_STOPPING;
        {
            Callbacks::Gate::Lease control(control_);
            Require(bool(control),"interface_admission");
            status=Legacy().base.shutdown(token_);
        }
        if(status==GWL_BUSY)return StopResult::Busy;
        if(status!=GWL_OK){CloseControls();retained_=true;return StopResult::Retained;}
        return UnmapClosed()?StopResult::Stopped:StopResult::Retained;
    }
    // Shared bounded cooperative retry for disable and ordinary host
    // shutdown. BUSY is never a license to force-unmap. The runtime gate
    // was closed and drained by Stop before any external shutdown attempt.
    StopResult StopCooperatively(){
        for(unsigned attempt=0;attempt<3;++attempt){
            const auto result=Stop();
            if(result!=StopResult::Busy)return result;
        }
        return StopResult::Busy;
    }
    // Final host unload may abandon a BUSY/uncertain companion only after all
    // host calls return. No force-unmap or retained callable host pointers.
    void RetainUntilExit(){
        running_=false;calls_.Close();calls_.Drain();CloseControls();
        retained_=module_!=nullptr;
    }
    // Snapshot of the negotiated and initialized interface.
    uint64_t Capabilities(){
        Callbacks::Gate::Lease call(calls_);
        return call?Legacy().base.info.capabilities:0;
    }
    const std::optional<Identity>& SelectedIdentity()const{return identity_;}
    // Lifecycle owner only; return negotiated metadata, never a provider call.
    std::optional<uint32_t> RunningAbiMinor()const{
        if(!running_)return {};
        return Legacy().base.abi_minor;
    }
    std::optional<GWL_Info> RunningInfo()const{
        if(!running_)return {};
        return Legacy().base.info;
    }
    template<class Current> GWL_Status ManualLoad(const GWL_Request& roster,const GWL_Request& action,
        std::string_view target,Current&& current){
        Callbacks::Gate::Lease call(calls_);
        if(!call)return GWL_STOPPING;
        return Detail::InvokeManualLoad(Legacy(),token_,roster,action,target,std::forward<Current>(current));
    }
    template<class Current> Observation<GWL_ExtendedBuildRow> ReadExtendedBuild(const GWL_Request& issued,GWL_ConfigurationScope scope,uint32_t capacity,Current&& current){
        Callbacks::Gate::Lease call(calls_);
        if(!call)return {ReadDisposition::Unavailable,GWL_STOPPING,{},{}}; 
        return Detail::ReadBuildSelected(interface_.achievements.instances.vault,token_,issued,scope,capacity,std::forward<Current>(current));
    }
    template<class Current> Observation<GWL_BuildRow> ReadBuild(const GWL_Request& issued,GWL_ConfigurationScope scope,uint32_t capacity,Current&& current){
        return ProjectObservation<GWL_BuildRow>(ReadExtendedBuild(issued,scope,capacity,std::forward<Current>(current)),
            [](const auto& row){return row.build;});
    }
    template<class Current> Observation<GWL_EquipmentInstanceRow> ReadEquipmentInstances(const GWL_Request& issued,GWL_ConfigurationScope scope,uint32_t capacity,Current&& current){
        Callbacks::Gate::Lease call(calls_);
        if(!call)return {ReadDisposition::Unavailable,GWL_STOPPING,{},{}};
        return Detail::ReadEquipmentInstancesSelected(interface_.achievements.instances,token_,issued,scope,capacity,std::forward<Current>(current));
    }
    template<class Current> Observation<GWL_ExtendedEquipmentRow> ReadExtendedEquipment(const GWL_Request& issued,GWL_ConfigurationScope scope,uint32_t capacity,Current&& current){
        Callbacks::Gate::Lease call(calls_);
        if(!call)return {ReadDisposition::Unavailable,GWL_STOPPING,{},{}};
        return Detail::ReadEquipmentSelected(interface_.achievements.instances.vault,token_,issued,scope,capacity,std::forward<Current>(current));
    }
    template<class Current> Observation<GWL_EquipmentRow> ReadEquipment(const GWL_Request& issued,GWL_ConfigurationScope scope,uint32_t capacity,Current&& current){
        return ProjectObservation<GWL_EquipmentRow>(ReadExtendedEquipment(issued,scope,capacity,std::forward<Current>(current)),
            [](const auto& row){return row.appearance.equipment;});
    }
    template<class Current> Observation<GWL_EquipmentAppearanceRow> ReadAppearance(const GWL_Request& issued,GWL_ConfigurationScope scope,uint32_t capacity,Current&& current){
        return ProjectObservation<GWL_EquipmentAppearanceRow>(ReadExtendedEquipment(issued,scope,capacity,std::forward<Current>(current)),
            [](const auto& row){return row.appearance;});
    }
    template<class Current> Observation<GWL_BoundItemRow> ReadBoundInventory(const GWL_Request& issued,uint32_t capacity,Current&& current){
        Callbacks::Gate::Lease call(calls_);
        if(!call)return {ReadDisposition::Unavailable,GWL_STOPPING,{},{}};
        return Detail::ReadItemsSelected(interface_.achievements.instances.vault,token_,GWL_CAP_INVENTORY_BINDING,interface_.achievements.instances.vault.extended.read_bound_inventory,Legacy().read_inventory,
            issued,capacity,std::forward<Current>(current));
    }
    template<class Current> Observation<GWL_ItemRow> ReadInventory(const GWL_Request& issued,uint32_t capacity,Current&& current){
        return ProjectObservation<GWL_ItemRow>(ReadBoundInventory(issued,capacity,std::forward<Current>(current)),
            [](const auto& row){return row.item;});
    }
    template<class Current> Observation<GWL_BoundItemRow> ReadBoundSharedInventory(const GWL_Request& issued,uint32_t capacity,Current&& current){
        Callbacks::Gate::Lease call(calls_);
        if(!call)return {ReadDisposition::Unavailable,GWL_STOPPING,{},{}};
        return Detail::ReadItemsSelected(interface_.achievements.instances.vault,token_,GWL_CAP_SHARED_BINDING,interface_.achievements.instances.vault.extended.read_bound_shared_inventory,Legacy().read_shared_inventory,
            issued,capacity,std::forward<Current>(current));
    }
    template<class Current> Observation<GWL_ItemRow> ReadSharedInventory(const GWL_Request& issued,uint32_t capacity,Current&& current){
        return ProjectObservation<GWL_ItemRow>(ReadBoundSharedInventory(issued,capacity,std::forward<Current>(current)),
            [](const auto& row){return row.item;});
    }
    template<class Current> Observation<GWL_BoundItemRow> ReadBoundBank(const GWL_Request& issued,uint32_t capacity,Current&& current){
        Callbacks::Gate::Lease call(calls_);
        if(!call)return {ReadDisposition::Unavailable,GWL_STOPPING,{},{}};
        return Detail::ReadItemsSelected(interface_.achievements.instances.vault,token_,GWL_CAP_BANK_BINDING,interface_.achievements.instances.vault.extended.read_bound_bank,Legacy().read_bank,
            issued,capacity,std::forward<Current>(current));
    }
    template<class Current> Observation<GWL_ItemRow> ReadBank(const GWL_Request& issued,uint32_t capacity,Current&& current){
        return ProjectObservation<GWL_ItemRow>(ReadBoundBank(issued,capacity,std::forward<Current>(current)),
            [](const auto& row){return row.item;});
    }
    template<class Current> Observation<GWL_ArmoryRow> ReadArmory(const GWL_Request& issued,uint32_t capacity,Current&& current){
        Callbacks::Gate::Lease call(calls_);
        if(!call)return {ReadDisposition::Unavailable,GWL_STOPPING,{},{}};
        return Detail::InvokeArmoryRead(interface_.read_armory,token_,issued,capacity,std::forward<Current>(current));
    }
    template<class Current> Observation<GWL_MaterialRow> ReadMaterials(const GWL_Request& issued,uint32_t capacity,Current&& current){
        return Read<GWL_MaterialRow,GWL_MAX_ITEMS>(&GWL_ApiV1_1::read_materials,issued,capacity,std::forward<Current>(current));
    }
    template<class Current> Observation<GWL_CollectionRow> ReadCollections(const GWL_Request& issued,uint32_t capacity,Current&& current){
        return Read<GWL_CollectionRow,GWL_MAX_COLLECTION_ROWS>(&GWL_ApiV1_1::read_collections,issued,capacity,std::forward<Current>(current));
    }
    template<class Current> Observation<GWL_WalletRow> ReadWallet(const GWL_Request& issued,uint32_t capacity,Current&& current){
        return Read<GWL_WalletRow,GWL_MAX_CURRENCIES>(&GWL_ApiV1_1::read_wallet,issued,capacity,std::forward<Current>(current));
    }
    template<class Current> Observation<GWL_AchievementPage> ReadAchievements(const GWL_Request& issued,const GWL_AchievementQuery& query,Current&& current){
        Callbacks::Gate::Lease call(calls_);
        if(!call)return {ReadDisposition::Unavailable,GWL_STOPPING,{},{}};
        return Detail::InvokeAchievementRead(interface_.achievements.read_achievements,token_,issued,query,std::forward<Current>(current));
    }
    template<class Current> Observation<GWL_VaultRow> ReadVault(const GWL_Request& issued,const std::vector<GWL_VaultExpected>& expected,uint32_t capacity,Current&& current){
        Callbacks::Gate::Lease call(calls_);
        if(!call)return {ReadDisposition::Unavailable,GWL_STOPPING,{},{}};
        return Detail::ReadVaultCompatible(interface_.achievements.instances.vault,token_,issued,expected,capacity,std::forward<Current>(current));
    }
    // D13.4.4 migrates the legacy consumer to this selected read.
    template<class Current> Observation<VaultReadRow> ReadVaultSelected(const GWL_Request& issued,const std::vector<GWL_VaultExpected>& expected,Current&& current){
        Callbacks::Gate::Lease call(calls_);
        if(!call)return {ReadDisposition::Unavailable,GWL_STOPPING,{},{}};
        return Detail::ReadVaultSelected(interface_.achievements.instances.vault,token_,issued,expected,std::forward<Current>(current));
    }
    template<class Current> Observation<GWL_LocationRow> ReadLocations(const GWL_Request& issued,uint32_t capacity,Current&& current){
        Callbacks::Gate::Lease call(calls_);
        if(!call)return {ReadDisposition::Unavailable,GWL_STOPPING,{},{}};
        return Detail::InvokeLocationRead(interface_.achievements.instances.vault.extended.location.read_locations,token_,issued,capacity,std::forward<Current>(current));
    }
    template<class Current> Observation<GWL_PetRow> ReadPets(const GWL_Request& issued,uint32_t capacity,Current&& current){
        Callbacks::Gate::Lease call(calls_);
        if(!call)return {ReadDisposition::Unavailable,GWL_STOPPING,{},{}};
        return Detail::ReadPetsSelected(interface_.achievements.instances.vault,token_,issued,capacity,std::forward<Current>(current));
    }
#ifdef AE_LIVE_MODULE_QUALIFICATION
    GWL_Api InterfaceForQualification(){
        Callbacks::Gate::Lease call(calls_);return call?Legacy().base:GWL_Api{};
    }
    GWL_Status EchoForQualification(std::uint64_t value,std::uint64_t& output){
        Callbacks::Gate::Lease call(calls_);
        if(!call)return GWL_STOPPING;
        return Legacy().base.echo(token_,value,&output);
    }
#endif
};
} // namespace AlterEgo::Live
#endif
