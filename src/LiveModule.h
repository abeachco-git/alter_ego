#pragma once
// Owner-thread lifecycle for the authenticated optional benign companion.
// No DllMain, networking, game access or automatic production activation.
#ifdef _WIN32
#include "LiveWindowsFiles.h"
#include "LiveReleaseCng.h"
#include "LiveInterface.h"
#include "CallbackLifetime.h"
#include <memory>

namespace AlterEgo::Live {
class ModuleOwner {
    HMODULE module_=nullptr;
    std::unique_ptr<WindowsFiles::VersionLease> version_;
    std::optional<Identity> identity_;
    GWL_ApiV1_2 api_{};
    GWL_ReadScopedAppearance appearance_=nullptr;
    GWL_ReadLocations locations_=nullptr;
    std::uint32_t token_=0;
    Callbacks::Gate control_; // lifecycle owner only
    Callbacks::Gate calls_;   // admitted runtime callers
    bool retained_=false,running_=false;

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
        control_.Close();control_.Drain();api_={};appearance_=nullptr;locations_=nullptr;token_=0;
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
        return Detail::InvokeRead<Row,Maximum>(api_.observation.*member,token_,issued,capacity,
            std::forward<Current>(current));
    }
public:
    enum class StopResult { Stopped, Busy, Retained };
    ModuleOwner()=default;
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
        const auto manifest=version->Authenticate(store.Current(),VerifyCng,
            Intent::ActivateProcessSelection,selection.selected);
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
                if(manifest.abiMinor==GWL_ABI_LOCATION_MINOR){
                    const auto extended=NegotiateLocationInterface(discover,manifest);
                    api_=extended.appearance.scoped;appearance_=extended.appearance.read_scoped_appearance;
                    locations_=extended.read_locations;
                }else if(manifest.abiMinor==GWL_ABI_APPEARANCE_MINOR){
                    const auto extended=NegotiateAppearanceInterface(discover,manifest);
                    api_=extended.scoped;appearance_=extended.read_scoped_appearance;
                }else api_=NegotiateManifestInterface(discover,manifest);
                Require(OwnsAddress(module_,api_.observation.base.initialize)&&OwnsAddress(module_,api_.observation.base.echo)&&
                    OwnsAddress(module_,api_.observation.base.shutdown),"interface_functions");
                const auto owned=[&](auto pointer){return !pointer||OwnsAddress(module_,pointer);};
                Require(owned(api_.observation.read_build)&&owned(api_.observation.read_equipment)&&owned(api_.observation.read_inventory)&&
                    owned(api_.observation.read_shared_inventory)&&owned(api_.observation.read_bank)&&owned(api_.observation.read_materials)&&
                    owned(api_.observation.read_collections)&&owned(api_.observation.read_wallet)&&owned(api_.observation.read_vault)&&
                    owned(api_.observation.read_pets)&&owned(api_.observation.read_load_roster)&&owned(api_.observation.fast_load)&&
                    owned(api_.read_scoped_build)&&owned(api_.read_scoped_equipment)&&owned(appearance_)&&owned(locations_),"interface_functions");
                initializationAttempted=true;
                std::uint32_t token=0;
                const auto status=api_.observation.base.initialize(&token);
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
        Require(token_!=0&&api_.observation.base.shutdown!=nullptr,"interface_shutdown");
        GWL_Status status=GWL_STOPPING;
        {
            Callbacks::Gate::Lease control(control_);
            Require(bool(control),"interface_admission");
            status=api_.observation.base.shutdown(token_);
        }
        if(status==GWL_BUSY)return StopResult::Busy;
        if(status!=GWL_OK){CloseControls();retained_=true;return StopResult::Retained;}
        return UnmapClosed()?StopResult::Stopped:StopResult::Retained;
    }
    // Shared bounded cooperative retry for revocation and ordinary host
    // shutdown. BUSY is never a license to force-unmap. The runtime gate
    // was closed and drained by Stop before any external shutdown attempt.
    StopResult StopCooperatively(){
        for(unsigned attempt=0;attempt<3;++attempt){
            const auto result=Stop();
            if(result!=StopResult::Busy)return result;
        }
        return StopResult::Busy;
    }
    // Immediately after an authenticated policy change, close admission if
    // eligibility is lost. Never activate a different version.
    bool Revalidate(const AcceptedPolicy& accepted){
        if(!running_||!module_||retained_||!identity_)return false;
        try{
            version_->Authenticate(accepted,VerifyCng,Intent::ActivateProcessSelection,identity_);
            return true;
        }catch(...){
            StopCooperatively();return false;
        }
    }
    // Final host unload may abandon a BUSY/uncertain companion only after all
    // host calls return. No force-unmap or retained callable host pointers.
    void RetainUntilExit(){
        running_=false;calls_.Close();calls_.Drain();CloseControls();
        retained_=module_!=nullptr;
    }
    // Snapshot of the authenticated interface, never the manifest alone.
    uint64_t Capabilities(){
        Callbacks::Gate::Lease call(calls_);
        return call?api_.observation.base.info.capabilities:0;
    }
    const std::optional<Identity>& SelectedIdentity()const{return identity_;}
    template<class Current> GWL_Status ManualLoad(const GWL_Request& roster,const GWL_Request& action,
        std::string_view target,Current&& current){
        Callbacks::Gate::Lease call(calls_);
        if(!call)return GWL_STOPPING;
        return Detail::InvokeManualLoad(api_.observation,token_,roster,action,target,std::forward<Current>(current));
    }
    template<class Current> Observation<GWL_BuildRow> ReadBuild(const GWL_Request& issued,GWL_ConfigurationScope scope,uint32_t capacity,Current&& current){
        Callbacks::Gate::Lease call(calls_);
        if(!call)return {ReadDisposition::Unavailable,GWL_STOPPING,{},{}};
        return Detail::InvokeScopedRead<GWL_BuildRow,GWL_MAX_TEMPLATES>(api_.read_scoped_build,token_,issued,scope,capacity,std::forward<Current>(current));
    }
    template<class Current> Observation<GWL_EquipmentRow> ReadEquipment(const GWL_Request& issued,GWL_ConfigurationScope scope,uint32_t capacity,Current&& current){
        Callbacks::Gate::Lease call(calls_);
        if(!call)return {ReadDisposition::Unavailable,GWL_STOPPING,{},{}};
        return Detail::InvokeScopedRead<GWL_EquipmentRow,GWL_MAX_EQUIPMENT_ROWS>(api_.read_scoped_equipment,token_,issued,scope,capacity,std::forward<Current>(current));
    }
    template<class Current> Observation<GWL_EquipmentAppearanceRow> ReadAppearance(const GWL_Request& issued,GWL_ConfigurationScope scope,uint32_t capacity,Current&& current){
        Callbacks::Gate::Lease call(calls_);
        if(!call)return {ReadDisposition::Unavailable,GWL_STOPPING,{},{}};
        if(appearance_)return Detail::InvokeScopedRead<GWL_EquipmentAppearanceRow,GWL_MAX_EQUIPMENT_ROWS>(
            appearance_,token_,issued,scope,capacity,std::forward<Current>(current));
        const auto legacy=Detail::InvokeScopedRead<GWL_EquipmentRow,GWL_MAX_EQUIPMENT_ROWS>(
            api_.read_scoped_equipment,token_,issued,scope,capacity,std::forward<Current>(current));
        Observation<GWL_EquipmentAppearanceRow> out{legacy.disposition,legacy.status,legacy.result,{},legacy.malformedReply};
        for(const auto& row:legacy.rows)out.rows.push_back({row,{}});
        return out;
    }
    template<class Current> Observation<GWL_ItemRow> ReadInventory(const GWL_Request& issued,uint32_t capacity,Current&& current){
        return Read<GWL_ItemRow,GWL_MAX_ITEMS>(&GWL_ApiV1_1::read_inventory,issued,capacity,std::forward<Current>(current));
    }
    template<class Current> Observation<GWL_ItemRow> ReadSharedInventory(const GWL_Request& issued,uint32_t capacity,Current&& current){
        return Read<GWL_ItemRow,GWL_MAX_ITEMS>(&GWL_ApiV1_1::read_shared_inventory,issued,capacity,std::forward<Current>(current));
    }
    template<class Current> Observation<GWL_ItemRow> ReadBank(const GWL_Request& issued,uint32_t capacity,Current&& current){
        return Read<GWL_ItemRow,GWL_MAX_ITEMS>(&GWL_ApiV1_1::read_bank,issued,capacity,std::forward<Current>(current));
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
    template<class Current> Observation<GWL_VaultRow> ReadVault(const GWL_Request& issued,const std::vector<GWL_VaultExpected>& expected,uint32_t capacity,Current&& current){
        Callbacks::Gate::Lease call(calls_);
        if(!call)return {ReadDisposition::Unavailable,GWL_STOPPING,{},{}};
        return Detail::InvokeVaultRead(api_.observation.read_vault,token_,issued,expected,capacity,std::forward<Current>(current));
    }
    template<class Current> Observation<GWL_LocationRow> ReadLocations(const GWL_Request& issued,uint32_t capacity,Current&& current){
        Callbacks::Gate::Lease call(calls_);
        if(!call)return {ReadDisposition::Unavailable,GWL_STOPPING,{},{}};
        return Detail::InvokeLocationRead(locations_,token_,issued,capacity,std::forward<Current>(current));
    }
    template<class Current> Observation<GWL_PetRow> ReadPets(const GWL_Request& issued,uint32_t capacity,Current&& current){
        return Read<GWL_PetRow,GWL_MAX_PETS>(&GWL_ApiV1_1::read_pets,issued,capacity,std::forward<Current>(current));
    }
#ifdef AE_LIVE_MODULE_QUALIFICATION
    GWL_Status EchoForQualification(std::uint64_t value,std::uint64_t& output){
        Callbacks::Gate::Lease call(calls_);
        if(!call)return GWL_STOPPING;
        return api_.observation.base.echo(token_,value,&output);
    }
#endif
};
} // namespace AlterEgo::Live
#endif
