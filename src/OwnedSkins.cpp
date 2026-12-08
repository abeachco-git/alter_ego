#include "AccountIdentity.h"
#include "CallbackLifetime.h"
#include "BackgroundWorkers.h"
#include "OwnedSkins.h"
#include "SkinDataCache.h"
#include "SkinCache.h"
#include "NativeAccounts.h"
#include "PrivateObservations.h"
#include "RefreshPolicy.h"
#include <map>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <filesystem>
#include <memory>
#include <chrono>
#include <ctime>
#include <windows.h>
#include "GW2API.h"

using json = nlohmann::json;

namespace Skinventory {

    AddonAPI_t* OwnedSkins::s_API = nullptr;
    std::string OwnedSkins::s_data_dir;
    std::unordered_set<uint32_t> OwnedSkins::s_owned_skins;
    std::unordered_set<uint32_t> OwnedSkins::s_queried_skins;
    std::mutex OwnedSkins::s_mutex;
    std::atomic<bool> OwnedSkins::s_has_data{false};
    std::atomic<bool> OwnedSkins::s_querying{false};
    std::atomic<bool> OwnedSkins::s_data_updated{false};
    std::string OwnedSkins::s_status_message = "Link an account in Nexus options";
    std::time_t OwnedSkins::s_last_success_time = 0;
    std::atomic<uint64_t> OwnedSkins::s_generation{0};
    std::unordered_set<uint32_t> OwnedSkins::s_locally_marked;
    std::string OwnedSkins::s_account_name;

    namespace {
    uint64_t accountEpoch=0;
    // Per-account failed attempts belong to the credential generation, not
    // the currently selected account. Protected by OwnedSkins::s_mutex.
    struct OwnershipAttempt {uint64_t generation=0;int64_t attempted=0,deferredUntil=0;std::string error;};
    std::map<std::string,OwnershipAttempt> attempts;
    // Serialize capture and persistence of updates, not browsing-account changes.
    // A write must keep the identity and IDs captured together at publication.
    std::mutex ownershipSaveMutex;
    bool PersistOwnership(const std::string& dir,const std::string& account,
                          const AlterEgo::Cache::OwnershipSnapshot& snapshot) {
        if(dir.empty()||account.empty())return false;
        try{return AlterEgo::Cache::WriteOwnership(
            dir,account,snapshot);}
        catch(...){return false;}
    }
    }
    void OwnedSkins::Tick(){}
    void OwnedSkins::SetDataDirectory(const std::string& dir){s_data_dir=dir;}
    void OwnedSkins::Initialize(AddonAPI_t* api){s_API=api;}
    void OwnedSkins::Shutdown(){std::lock_guard<std::mutex> lock(s_mutex);attempts.clear();s_API=nullptr;}
    void OwnedSkins::SetAccountName(const std::string& name){
        uint64_t epoch=0;
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            if(s_account_name==name)return;
            s_account_name=name;epoch=++accountEpoch;s_querying=false;s_has_data=false;
            s_owned_skins.clear();s_queried_skins.clear();s_locally_marked.clear();
            s_last_success_time=0;++s_generation;
            s_status_message="No ownership data - click Refresh";
        }
        // Native GUID snapshots only; never adopt an unscoped H&S cache.
        if(name.empty())return;
        const auto dir=s_data_dir;
        AlterEgo::Background::Workers().Launch([name,epoch,dir]{
            try{
                std::lock_guard<std::mutex> saving(ownershipSaveMutex);
                auto snapshot=AlterEgo::Cache::ReadOwnership(dir,name);
                if(!snapshot)return;
                std::lock_guard<std::mutex> lock(s_mutex);
                if(epoch!=accountEpoch||s_account_name!=name||s_has_data||AlterEgo::Background::Workers().Stopping())return;
                s_owned_skins=std::unordered_set<uint32_t>(snapshot->ids.begin(),snapshot->ids.end());
                s_owned_skins.insert(s_locally_marked.begin(),s_locally_marked.end());
                s_last_success_time=static_cast<std::time_t>(snapshot->fetchedAt);s_has_data=true;++s_generation;
                s_status_message="Owned: "+std::to_string(s_owned_skins.size())+" (cached)";
            }catch(...){}
        });
    }
    bool OwnedSkins::ConsumeDataUpdatedFlag(){return s_data_updated.exchange(false);}
    AlterEgo::RefreshStatus::Scope OwnedSkins::InspectRefresh(int64_t now,bool automatic){
        namespace R=AlterEgo::RefreshStatus;
        namespace F=AlterEgo::RefreshEngine;
        std::string account;
        {std::lock_guard<std::mutex> lock(s_mutex);account=s_account_name;}
        const auto credential=AlterEgo::NativeAccounts::FindLinked(account);
        const bool ready=AlterEgo::NativeAccounts::Ready();
        std::lock_guard<std::mutex> lock(s_mutex);
        const auto it=attempts.find(account);
        const bool same=account==s_account_name&&it!=attempts.end()&&it->second.generation==credential.generation;
        auto scope=R::TimedScope(account==s_account_name?s_last_success_time:0,same?it->second.attempted:0,now,F::SkinOwnershipSeconds,automatic);
        scope.access=account.empty()?R::Access::NoAPI:
            account!=s_account_name||credential.id!=account?(ready?R::Access::Unverified:R::Access::NoAPI):
            !credential.permissions.count("unlocks")?R::Access::Denied:R::Access::Allowed;
        scope.phase=account==s_account_name&&s_querying?R::Phase::Working:R::Phase::Idle;
        scope.failed=same&&!it->second.error.empty();
        if(scope.failed)scope.error=it->second.error;
        scope.eligibility=F::PaceDeferred(scope.eligibility,same?it->second.deferredUntil:0,now);
        return scope;
    }
    bool OwnedSkins::RefreshDue(){
        const auto scope=InspectRefresh(std::time(nullptr),true);
        return scope.access==AlterEgo::RefreshStatus::Access::Allowed&&
            scope.phase==AlterEgo::RefreshStatus::Phase::Idle&&scope.eligibility.due;
    }
    void OwnedSkins::RequestOwnedSkinsViaApi(bool manual,AlterEgo::RefreshStatus::Receipt receipt){
        namespace R=AlterEgo::RefreshStatus;
        std::string account;uint64_t epoch;
        {std::lock_guard<std::mutex> lock(s_mutex);account=s_account_name;}
        const auto credential=AlterEgo::NativeAccounts::FindLinked(account);
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            if(s_querying||account.empty()||account!=s_account_name||credential.id!=account||!credential.permissions.count("unlocks")){R::Finish(receipt,false);return;}
            auto& attempt=attempts[account];
            if(attempt.generation!=credential.generation)attempt={credential.generation,0,0,{}};
            const auto now=std::time(nullptr);
            namespace F=AlterEgo::RefreshEngine;
            if(!F::PaceDeferred(F::TimedEligibility(s_last_success_time,attempt.attempted,now,
                F::SkinOwnershipSeconds,manual),attempt.deferredUntil,now,manual).due){R::Finish(receipt,false);return;}
            epoch=++accountEpoch;s_querying=true;
        }
        AlterEgo::Background::Workers().Launch([account,epoch,credential,receipt]{
            auto result=AlterEgo::NativeAccounts::Request(credential,"/v2/account/skins",{"unlocks"});
            AlterEgo::Background::Checkpoint();
            std::unordered_set<uint32_t> parsed;bool valid=false;
            try{
                if(result&&result.data.is_array()){
                    for(const auto& value:result.data){
                        if(!value.is_number_integer())throw std::runtime_error("Invalid skin ID");
                        const auto id=value.get<int64_t>();if(id<=0||id>UINT32_MAX)throw std::runtime_error("Invalid skin ID");parsed.insert(static_cast<uint32_t>(id));
                    }valid=true;
                }
            }catch(...){}
            bool published=false;
            const bool accepted=AlterEgo::NativeAccounts::CommitIfCurrent(credential,[&]{
            std::lock_guard<std::mutex> saving(ownershipSaveMutex);
            AlterEgo::Cache::OwnershipSnapshot snapshot;
            {
                std::lock_guard<std::mutex> lock(s_mutex);
                if(accountEpoch!=epoch||s_account_name!=account||AlterEgo::Background::Workers().Stopping())return true;
                s_querying=false;
                auto& attempt=attempts[account];
                if(result.Neutral()){
                    if(attempt.generation==credential.generation)attempt.deferredUntil=AlterEgo::RefreshEngine::AddSeconds(std::time(nullptr),5);
                    return true;
                }
                if(!valid){
                    if(attempt.generation==credential.generation){attempt.attempted=std::time(nullptr);attempt.deferredUntil=0;}
                    s_status_message=result.error.empty()?"Invalid skin ownership response":result.error;
                    if(attempt.generation==credential.generation)attempt.error=s_status_message;
                    return true;
                }
                parsed.insert(s_locally_marked.begin(),s_locally_marked.end());s_owned_skins=std::move(parsed);
                s_has_data=true;s_last_success_time=std::time(nullptr);++s_generation;
                if(attempt.generation==credential.generation){attempt.attempted=0;attempt.deferredUntil=0;attempt.error.clear();}
                s_status_message="Owned: "+std::to_string(s_owned_skins.size());
                snapshot.fetchedAt=static_cast<int64_t>(s_last_success_time);
                snapshot.ids.insert(s_owned_skins.begin(),s_owned_skins.end());
            }
            // Retain the exact authenticated response separately from the
            // UI's optimistic local unlock marks. The existing account/epoch
            // gate above qualified this response; no new retrieval or age.
            (void)AlterEgo::Cache::PrivateObservations::CaptureAccountCollection(
                s_data_dir,account,
                AlterEgo::Cache::PrivateObservations::VerifiedSkinOwnership.field,result.data,result.observedUs);
            if(!PersistOwnership(s_data_dir,account,snapshot)){
                std::lock_guard<std::mutex> lock(s_mutex);
                if(accountEpoch==epoch&&s_account_name==account){
                    s_status_message="Ownership retrieved; cache write failed.";
                    auto& attempt=attempts[account];if(attempt.generation==credential.generation)attempt.error=s_status_message;
                }
            }else{
                std::lock_guard<std::mutex> lock(s_mutex);
                published=accountEpoch==epoch&&s_account_name==account;
            }
            return true;
            });
            if(!accepted){std::lock_guard<std::mutex> lock(s_mutex);if(accountEpoch==epoch&&s_account_name==account){s_querying=false;s_status_message="Account changed; refresh again.";}}
            R::Finish(receipt,accepted&&published);
        },[epoch,receipt]{std::lock_guard<std::mutex> lock(s_mutex);if(accountEpoch==epoch){s_querying=false;}R::Finish(receipt,false);});
    }
    void OwnedSkins::RequestOwnedSkins(const std::vector<uint32_t>&){RequestOwnedSkinsViaApi();}
    bool OwnedSkins::HasDataForAccount(const std::string& account){
        std::lock_guard<std::mutex> lock(s_mutex);return !account.empty()&&account==s_account_name&&s_has_data;
    }
    bool OwnedSkins::IsOwnedForAccount(const std::string& account,uint32_t id){
        std::lock_guard<std::mutex> lock(s_mutex);return !account.empty()&&account==s_account_name&&s_owned_skins.count(id)>0;
    }

    bool OwnedSkins::IsOwned(uint32_t skin_id) {
        std::lock_guard<std::mutex> lock(s_mutex);
        return s_owned_skins.count(skin_id) > 0;
    }

    void OwnedSkins::MarkOwned(uint32_t skin_id) {
        // Alerts are from the logged-in character, which may be on a different
        // account than the one the user has selected in Skinventory.
        const std::string loggedIn = AlterEgo::GW2API::GetCurrentAccountName();
        std::lock_guard<std::mutex> saving(ownershipSaveMutex);
        bool persist = false;
        AlterEgo::Cache::OwnershipSnapshot snapshot;
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            if (s_account_name.empty() || loggedIn != s_account_name) return;
            s_owned_skins.insert(skin_id);
            s_locally_marked.insert(skin_id);
            ++s_generation;
            persist = s_has_data.load();
            if(persist){
                snapshot.fetchedAt=static_cast<int64_t>(s_last_success_time);
                snapshot.ids.insert(s_owned_skins.begin(),s_owned_skins.end());
            }
        }
        // Never re-read the browsing account after publication: switching
        // accounts must not lose the outgoing account's verified update.
        if (persist) PersistOwnership(s_data_dir,loggedIn,snapshot);
    }

    bool OwnedSkins::HasData() {
        return s_has_data;
    }

    bool OwnedSkins::IsAccountAvailable() {
        std::string account;
        {std::lock_guard<std::mutex> lock(s_mutex);account=s_account_name;}
        const auto credential=AlterEgo::NativeAccounts::FindLinked(account);
        return !account.empty()&&credential.id==account&&credential.permissions.count("unlocks");
    }

    bool OwnedSkins::IsQuerying() {
        return s_querying;
    }

    std::string OwnedSkins::GetStatusMessage() {
        std::lock_guard<std::mutex> lock(s_mutex);
        return s_querying?"Retrieving skin ownership...":s_status_message;
    }

    bool OwnedSkins::LastAttemptFailed(){
        return InspectRefresh(std::time(nullptr),true).failed;
    }

    std::time_t OwnedSkins::GetLastSuccessTime() {
        std::lock_guard<std::mutex> lock(s_mutex);
        return s_last_success_time;
    }

    size_t OwnedSkins::GetOwnedCount() {
        std::lock_guard<std::mutex> lock(s_mutex);
        return s_owned_skins.size();
    }

    size_t OwnedSkins::GetQueriedCount() {
        std::lock_guard<std::mutex> lock(s_mutex);
        return s_queried_skins.size();
    }

    std::unordered_set<uint32_t> OwnedSkins::GetOwnedSnapshot() {
        std::lock_guard<std::mutex> lock(s_mutex);return s_owned_skins;
    }
    uint64_t OwnedSkins::GetGeneration() {
        return s_generation;
    }

    // --- Disk Cache ---

}
