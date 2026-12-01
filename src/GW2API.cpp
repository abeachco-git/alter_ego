#include "AccountIdentity.h"
#include "CallbackLifetime.h"
#include "HttpSafety.h"
#include "UntrustedInput.h"
#include "BackgroundWorkers.h"
#include "GW2API.h"
#include "CharacterRequest.h"
#include "CharacterBatchCore.h"
#include "NativeInventoryCore.h"
#include "SkinDataCache.h"
#include "SkinCache.h"
#include "ReferenceMetadataCache.h"
#include "ReferenceObservation.h"
#include "ItemMetadataCache.h"
#include "ItemMetadataOwner.h"
#include "PublicCatalog.h"
#include "ProfessionMetadataCore.h"
#include "CharacterCache.h"
#include "PrivateObservations.h"
#include "AutoRefreshPolicy.h"
#include "RefreshEngine.h"
#include "CharacterActivity.h"
#include "NativeAccounts.h"
#include "PetOwnership.h"
#include "CharacterToolsCore.h"
#include "RefreshProgress.h"
#include "OwnedSkins.h"
#include "HttpClient.h"
#include "ChatLink.h"
#include "BuildGroupOrder.h"
#include "NativeLibraryStore.h"
#include "NativeLibraryEditing.h"
#include "InfusionTotalsCore.h"
#include "SkillEditCore.h"
#include "LibraryBackup.h"

#include <windows.h>
#include <wininet.h>
#include <fstream>
#include <sstream>
#include <thread>
#include <algorithm>
#include <filesystem>
#include <cctype>
#include <unordered_set>
#include <set>
#include <atomic>
#include <chrono>
#include <memory>
#include <climits>

using json = nlohmann::json;

namespace AlterEgo {

nlohmann::json BuildTemplate::CompanionPayload(bool legend,const std::function<uint32_t(const std::string&)>& code)const {
        return SkillEdit::CaptureCompanionPayload<nlohmann::json>(
            {pets.terrestrial[0],pets.terrestrial[1],pets.aquatic[0],pets.aquatic[1]},
            {legends.terrestrial[0],legends.terrestrial[1],legends.aquatic[0],legends.aquatic[1]},
            legend,code,legends_empty_slots);
    }

nlohmann::json SavedBuild::CompanionPayload(bool legend)const {
        const auto& source=legend?legends_source_slots:pets_source_slots;
        if(!source.is_array()&&(legend?legends_recorded:pets_recorded))
            return nlohmann::json(CompanionValues(legend)); // complete decoded native pair block
        return SkillEdit::OverlayCompanionSlots(source,CompanionValues(legend),legend?255u:UINT32_MAX);
    }

SkillEdit::CompanionProjection SavedBuild::CompanionSlots(bool legend)const {
        const auto& source=legend?legends_source_slots:pets_source_slots;
        if(source.is_array()||(legend?legends_recorded:pets_recorded))
            return SkillEdit::JsonCompanionSlots(CompanionPayload(legend),legend?255u:UINT32_MAX);
        SkillEdit::CompanionProjection result;
        const auto values=CompanionValues(legend);
        for(std::size_t i=0;i<values.size();++i)if(values[i])result.Set(i,values[i]);
        return result;
    }


    // --- Single-shot backoff retry when H&S returns HOARD_STATUS_BUSY ---
    // (proxy queue full / per-addon rate limit). We record a future time and an
    // action; PollRetries() (driven once per frame from AddonRender) fires it
    // exactly once rather than spinning. Action 1 = re-request character list,
    // 2 = re-issue the current per-character fetch phase.
    namespace {
        std::atomic<uint64_t> g_characterDataRevision{1};
        std::atomic<uint64_t> g_buildLibraryRevision{1};
        // Read-only presentation projection of the committed native library.
        Composable::Document g_loadoutDocument;
        bool g_loadoutDocumentLoaded = false;
        std::mutex g_loadoutPersistenceMutex;
        std::mutex g_characterSaveMutex;

        // A manual character refresh also refreshes crafting; a debounced
        // automatic equipment/spec refresh reuses persisted crafting details.
        // Access only while s_mutex is held.
        std::shared_ptr<const std::vector<Character>> g_charProjection;
        uint64_t g_projectionRevision=0;
    }

    template<class Iterator>
    static json ReferenceBatch(Cache::ReferenceDataset dataset,const std::string& response,Iterator first,Iterator last){
        auto raw=Untrusted::Parse(response,Untrusted::PublicApi);
        const std::set<uint32_t> expected(first,last);
        return PublicSource::Normalize("reference",&expected,raw,[](const json& id){return Cache::ReferenceId(id);},
            [&](const json& row){return ReferenceObservation(dataset,row);}).rows;
    }

    // URL-encode helper
    static std::string UrlEncode(const std::string& name) {
        std::string encoded;
        for (char c : name) {
            if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
                encoded += c;
            } else {
                char hex[4];
                snprintf(hex, sizeof(hex), "%%%02X", (unsigned char)c);
                encoded += hex;
            }
        }
        return encoded;
    }

    // Static member initialization
    AddonAPI_t* GW2API::s_api = nullptr;
    FetchStatus GW2API::s_fetch_status = FetchStatus::Idle;
    std::string GW2API::s_fetch_message;
    RefreshStatus::CharacterBatch GW2API::s_character_work;
    // Later character-data requests must not overwrite roster progress or completion.
    static GW2API::RosterRefreshInspection s_roster_refresh;
    std::string GW2API::s_active_character;
    std::vector<Character> GW2API::s_characters;
    bool GW2API::s_has_character_data = false;
    time_t GW2API::s_last_updated = 0;
    std::vector<std::string> GW2API::s_pending_char_names;
    int GW2API::s_chars_fetched = 0;
    int GW2API::s_chars_total = 0;
    Character GW2API::s_current_char;
    std::unordered_map<uint32_t, std::shared_ptr<const ItemInfo>> GW2API::s_item_cache;
    std::unordered_map<uint32_t, std::shared_ptr<const SkinInfo>> GW2API::s_skin_cache;
    std::unordered_map<uint32_t, std::shared_ptr<const SpecializationInfo>> GW2API::s_spec_cache;
    std::unordered_map<uint32_t, std::shared_ptr<const TraitInfo>> GW2API::s_trait_cache;
    std::unordered_map<uint32_t, std::shared_ptr<const SkillInfo>> GW2API::s_skill_cache;
    std::unordered_map<int, std::shared_ptr<const DyeColor>> GW2API::s_dye_cache;
    std::unordered_map<uint32_t, std::shared_ptr<const ItemStatInfo>> GW2API::s_itemstat_cache;
    std::unordered_map<std::string, std::shared_ptr<const ProfessionInfo>> GW2API::s_profession_cache;
    std::unordered_map<std::string, std::shared_ptr<const std::map<std::string, ProfessionWeaponData>>> GW2API::s_profession_weapons;
    std::vector<SavedBuild> GW2API::s_saved_builds;
    std::unordered_map<std::string, uint32_t> GW2API::s_item_name_id_cache;
    bool GW2API::s_item_name_cache_dirty = false;
    std::unordered_map<std::string, std::unordered_map<uint16_t, uint32_t>> GW2API::s_palette_to_skill;
    PalettePairs GW2API::s_revenant_palette_pairs;
    std::unordered_map<std::string, std::unordered_map<uint32_t, uint16_t>> GW2API::s_skill_to_palette;
    // Both public entry points share this per-profession owner, protected by s_mutex.
    static std::map<std::string,ProfessionMetadata::Stamps> s_professionStamps;
    static std::set<std::string> s_professionPending;

    std::mutex GW2API::s_mutex;

    // --- Nexus integration ---

    void GW2API::Initialize(AddonAPI_t* api) {
        s_api = api;
    }

    void GW2API::Shutdown() {
        s_api = nullptr;
    }

    // Helper: get the DLL directory
    static std::string GetDllDir() {
        char dllPath[MAX_PATH];
        HMODULE hModule = NULL;
        if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               (LPCSTR)GetDllDir, &hModule)) {
            if (GetModuleFileNameA(hModule, dllPath, MAX_PATH)) {
                std::string path(dllPath);
                size_t lastSlash = path.find_last_of("\\/");
                if (lastSlash != std::string::npos) {
                    return path.substr(0, lastSlash);
                }
            }
        }
        return "";
    }

    std::string GW2API::GetDataDirectory() {
        std::string dir = GetDllDir();
        if (!dir.empty()) {
            std::replace(dir.begin(), dir.end(), '\\', '/');
        }
        return dir + "/AlterEgo";
    }

    bool GW2API::EnsureDataDirectory() {
        std::string dir = GetDataDirectory();
        try {
            std::filesystem::create_directories(dir);
            return true;
        } catch (...) {
            return false;
        }
    }

    // =========================================================================
    // Native account identity and retrieval
    // =========================================================================
    AccountStatus GW2API::GetAccountStatus(){
        if(!NativeAccounts::Ready())return AccountStatus::Unknown;
        return NativeAccounts::HasLinkedAccounts()?AccountStatus::Ready:AccountStatus::Unavailable;
    }
    std::vector<AccountInfo> GW2API::GetAccounts(){
        std::vector<AccountInfo> out;
        for(const auto& a:NativeAccounts::Linked()){
            AccountInfo row;row.name=a.id;row.label=a.label;row.display_name=a.label.empty()?a.name:a.label;
            row.validated=true;row.characters.assign(a.characters.begin(),a.characters.end());out.push_back(std::move(row));
        }
        return out;
    }
    uint32_t GW2API::GetAccountCount(){return static_cast<uint32_t>(NativeAccounts::Linked().size());}
    bool GW2API::IsMultiAccount(){return GetAccountCount()>1;}
    bool GW2API::HasAccountsData(){return NativeAccounts::Ready()&&GetAccountCount()>0;}
    std::string GW2API::GetCurrentAccountName(){
        std::string ch;{std::lock_guard<std::mutex> lock(s_mutex);ch=s_active_character;}
        return NativeAccounts::VerifiedAccountForCharacter(ch);
    }
    void GW2API::SetCurrentAccountFromCharacter(const std::string& name){std::lock_guard<std::mutex> lock(s_mutex);s_active_character=name;}
    std::string GW2API::GetAccountForCharacter(const std::string& name){return NativeAccounts::VerifiedAccountForCharacter(name);}
    std::vector<std::string> GW2API::GetAllCharacterNamesFromAccounts(const std::string& filter){
        std::vector<std::string> out;
        for(const auto& a:NativeAccounts::Linked())if(filter.empty()||a.id==filter)
            out.insert(out.end(),a.characters.begin(),a.characters.end());
        return out;
    }
    void GW2API::QuerySkinUnlocks(const std::vector<uint32_t>&){ /* OwnedSkins owns the full account snapshot. */ }
    bool GW2API::HasSkinUnlockData(uint32_t){return Skinventory::OwnedSkins::HasDataForAccount(GetCurrentAccountName());}
    bool GW2API::IsSkinUnlocked(uint32_t id){return Skinventory::OwnedSkins::IsOwnedForAccount(GetCurrentAccountName(),id);}
    void GW2API::MarkSkinUnlocked(uint32_t){ /* The shared alert handler calls OwnedSkins::MarkOwned. */ }
    void GW2API::QueryItemLocation(uint32_t){ /* Inventory locations are local, not network queries. */ }
    const ItemLocationResult* GW2API::GetItemLocation(uint32_t id){
        thread_local ItemLocationResult result;result={};result.item_id=id;
        const auto locations=NativeAccounts::Locations(id);if(locations.empty())return nullptr;
        for(const auto& x:locations){
            ItemLocationEntry e;e.location=x.character.empty()?x.scope:x.character;
            e.sublocation=x.scope+" / "+x.binding;e.account_name=x.account;
            e.count=static_cast<int>(std::min<int64_t>(x.count,INT_MAX));result.total_count+=e.count;
            result.locations.push_back(std::move(e));
        }
        return &result;
    }
    void GW2API::RequestCharacterList(const std::string& account){RequestNativeCharacters({},true,true,{},account);}
    void GW2API::RequestCharacterRefresh(const std::string& priority){RequestNativeCharacters({},false,true,priority);}
    void GW2API::RequestCharacterRefreshSelected(const std::vector<std::string>& names,bool crafting){
        if(!names.empty())RequestNativeCharacters(names,false,crafting,{});
    }
    void GW2API::RequestCharacterRefreshAddresses(const std::vector<CharacterIdentity::Address>& addresses,
            CharacterScopes::Mask demand,bool refreshCrafting){
        if(addresses.empty()||!demand)return;
        std::vector<std::string> names;names.reserve(addresses.size());
        for(const auto& address:addresses)names.push_back(address.name);
        RequestNativeCharacters(names,false,refreshCrafting,{},{},demand,true,addresses);
    }
    void GW2API::RequestCharacterActivityRefreshAddresses(const std::vector<CharacterIdentity::Address>& addresses,CharacterScopes::Mask demand){
        namespace S=CharacterScopes;
        demand &= S::All;
        if(addresses.empty()||!demand)return;
        using Key=CharacterActivity::Key;
        const auto accounts=NativeAccounts::Linked();
        std::map<Key,CharacterIdentity::Address> exact;
        std::vector<Key> seeds,eligible;
        std::set<std::string> batchAccounts;
        for(const auto& address:addresses){
            const auto owner=std::find_if(accounts.begin(),accounts.end(),[&](const auto& a){
                return a.id==address.account&&a.generation==address.credentialGeneration&&a.rosterKnown&&
                    a.characters.count(address.name)&&CharacterIdentity::AdmittedBinding(a.bindings,address.name,address.binding);
            });
            if(owner==accounts.end()||!(demand&S::Permitted(owner->permissions.count("characters"),
                    owner->permissions.count("builds"),owner->permissions.count("inventories"))))continue;
            const Key key{address.account,address.name};
            if(!exact.emplace(key,address).second)continue;
            seeds.push_back(key);
            if(S::OpportunisticSummary(demand)&&S::Permitted(owner->permissions.count("characters"),owner->permissions.count("builds"),
                            owner->permissions.count("inventories"))==S::All)batchAccounts.insert(owner->id);
        }
        if(seeds.empty())return;
        // Only existing verified character data is opportunistically
        // revalidated; do not bootstrap every unvisited roster member.
        std::map<Key,std::pair<CharacterIdentity::Address,S::Stamps>> candidates;
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            if(s_fetch_status==FetchStatus::InProgress)return;
            for(const auto& ch:s_characters){
                if(!batchAccounts.count(ch.account_name)||
                   std::none_of(ch.scope_stamps.begin(),ch.scope_stamps.end(),[](auto stamp){return stamp>0;}))continue;
                const Key key{ch.account_name,ch.name};
                if(exact.count(key))continue;
                const auto owner=std::find_if(accounts.begin(),accounts.end(),[&](const auto& a){return a.id==key.first;});
                if(owner==accounts.end()||!owner->characters.count(key.second))continue;
                const auto binding=owner->bindings.find(key.second);
                const auto evidence=CharacterIdentity::Normalize({ch.created,ch.profession,ch.race});
                if(binding==owner->bindings.end()||!evidence||!(*evidence==binding->second.evidence))continue;
                candidates.emplace(key,std::make_pair(CharacterIdentity::Address{key.first,key.second,binding->second,owner->generation},ch.scope_stamps));
            }
        }
        {
            const auto now=CharacterActivity::Now();const auto spec=CharacterActivity::SpecSignal().load();
            std::lock_guard<std::mutex> lock(CharacterActivity::Mutex());
            for(const auto& [key,candidate]:candidates)
                if(S::Due(CharacterActivity::State(),key,candidate.second,S::All,now,spec)){
                    eligible.push_back(key);exact.emplace(key,candidate.first);
                }
        }
        std::vector<CharacterIdentity::Address> admitted;
        std::vector<std::string> names;
        for(const auto& key:CharacterBatch::OpportunisticTargets(seeds,eligible,batchAccounts)){
            admitted.push_back(exact.at(key));names.push_back(key.second);
        }
        RequestNativeCharacters(names,false,true,{},{},demand,false,admitted,std::set<Key>(seeds.begin(),seeds.end()));
    }
    void GW2API::RequestCharacterActivityRefresh(const std::string& account,const std::string& name,CharacterScopes::Mask demand,bool manual){
        if(name.empty()||!demand)return;
        std::string owner=account;
        if(manual){
            // Legacy character rows may contain an account display name or
            // no account at all. Only explicit manual retrieval can discover
            // their ownership; never broaden an automatic request.
            for(const auto& linked:NativeAccounts::Linked())
                if(!owner.empty()&&linked.name==owner){owner=linked.id;break;}
            if(owner.empty())owner=NativeAccounts::VerifiedAccountForCharacter(name);
        }
        if(!owner.empty()||manual)RequestNativeCharacters({name},false,true,{},owner,demand,manual);
    }
    // Safe helpers: get value from JSON, return default if null or missing
    static int SafeInt(const json& j, const char* key, int def = 0) {
        if (!j.contains(key) || j[key].is_null()) return def;
        return j[key].get<int>();
    }
    static uint32_t SafeUint(const json& j, const char* key, uint32_t def = 0) {
        if (!j.contains(key) || j[key].is_null()) return def;
        return j[key].get<uint32_t>();
    }
    static bool SafeBool(const json& j, const char* key, bool def = false) {
        if (!j.contains(key) || j[key].is_null()) return def;
        return j[key].get<bool>();
    }
    static std::string SafeStr(const json& j, const char* key, const std::string& def = "") {
        if (!j.contains(key) || j[key].is_null()) return def;
        return j[key].get<std::string>();
    }


    void GW2API::RequestNativeCharacters(const std::vector<std::string>& selected,bool listOnly,bool refreshCrafting,const std::string& priority,const std::string& accountOnly,CharacterScopes::Mask demand,bool manual,const std::vector<CharacterIdentity::Address>& expected,const std::set<CharacterActivity::Key>& automaticSeeds){
        auto accounts=NativeAccounts::Linked();
        if(!accountOnly.empty())accounts.erase(std::remove_if(accounts.begin(),accounts.end(),[&](const auto& a){return a.id!=accountOnly;}),accounts.end());
        if(listOnly)accounts.erase(std::remove_if(accounts.begin(),accounts.end(),[](const auto& a){return !a.permissions.count("characters");}),accounts.end());
        if(!expected.empty()){
            // Freeze only the exact addresses selected in the UI. A newly
            // bound character with a matching name is not an admitted target.
            for(auto& a:accounts){
                CharacterIdentity::Bindings retained;
                for(const auto& address:expected)if(address.account==a.id&&address.credentialGeneration==a.generation&&
                    CharacterIdentity::AdmittedBinding(a.bindings,address.name,address.binding))
                    retained.emplace(address.name,address.binding);
                a.bindings=std::move(retained);
            }
            accounts.erase(std::remove_if(accounts.begin(),accounts.end(),[](const auto& a){return a.bindings.empty();}),accounts.end());
            if(accounts.empty())return;
        }
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            if(s_fetch_status==FetchStatus::InProgress)return;
            s_character_work.Reset();
            if(listOnly)s_pending_char_names.clear();
            if(accounts.empty()){
                s_fetch_status=FetchStatus::Error;s_fetch_message=listOnly?"No linked account with character permission in this scope":"Link an account in Nexus options";
                if(listOnly)s_roster_refresh={s_fetch_status,s_fetch_message};
                return;
            }
            s_fetch_status=FetchStatus::InProgress;s_fetch_message="Checking character roster...";
            if(listOnly)s_roster_refresh={s_fetch_status,s_fetch_message};
            s_current_char={};s_chars_fetched=0;s_chars_total=0;
            if(!listOnly&&!accountOnly.empty())for(const auto& a:accounts)
                for(const auto& n:selected)if(a.rosterKnown&&a.characters.count(n))
                    s_character_work.Queue({a.id,n},a.generation,demand);
        }
        Background::Workers().Launch([accounts,selected,listOnly,refreshCrafting,priority,accountOnly,demand,manual,expected,automaticSeeds]{
            ApiActivity::ReasonScope reason(manual?ApiActivity::Reason::Manual:ApiActivity::Reason::Visible);
            auto fail=[listOnly](const std::string& message){std::lock_guard<std::mutex> lock(s_mutex);s_fetch_status=FetchStatus::Error;s_fetch_message=message;if(listOnly)s_roster_refresh={s_fetch_status,s_fetch_message};s_current_char={};s_character_work.Stop(CharacterActivity::Now(),message);};
            std::vector<std::pair<NativeAccounts::LinkedAccount,std::string>> targets;
            bool partial=false;
            // A manual roster fetch verifies every configured account; selective
            // refresh reuses known ownership and never falls back to a random key.
            size_t rosterOrdinal=0;
            for(const auto& a:accounts){
                Background::Checkpoint();++rosterOrdinal;std::set<std::string> names=a.characters;
                auto targetAccount=a;
                if(listOnly||selected.empty()||!a.rosterKnown){
                    if(!manual){partial=true;continue;} // automatic demand never discovers unrelated rosters
                    {std::lock_guard<std::mutex> lock(s_mutex);s_fetch_message="Checking roster "+std::to_string(rosterOrdinal)+"/"+std::to_string(accounts.size())+(accounts.size()>1?" - "+a.name:"");if(listOnly)s_roster_refresh={s_fetch_status,s_fetch_message};}
                    if(!NativeAccounts::RefreshRoster(a,names,listOnly)){partial=true;continue;}
                    // A whole-roster operation targets the newly verified roster;
                    // an individual selection must retain its admitted binding.
                    if(selected.empty())targetAccount=NativeAccounts::FindLinked(a.id);
                }
                for(const auto& n:names)if((selected.empty()||std::find(selected.begin(),selected.end(),n)!=selected.end())&&
                    (expected.empty()||targetAccount.bindings.count(n)))
                    targets.emplace_back(targetAccount,n);
            }
            std::map<std::string,int> counts;for(const auto& x:targets)++counts[x.second];
            targets.erase(std::remove_if(targets.begin(),targets.end(),[&](const auto& x){if(!listOnly&&expected.empty()&&counts[x.second]>1){partial=true;return true;}return false;}),targets.end());
            if(!selected.empty())for(const auto& n:selected)if(!counts.count(n))partial=true;
            if(!expected.empty()&&targets.size()!=expected.size())partial=true;
            if(!priority.empty())std::stable_partition(targets.begin(),targets.end(),[&](const auto& x){return x.second==priority;});
            const auto automaticDue=[&](const NativeAccounts::LinkedAccount& owner,const std::string& name,
                    std::array<CharacterActivity::Ticket,5>* tickets=nullptr){
                namespace S=CharacterScopes;
                const CharacterActivity::Key key{owner.id,name};
                const auto address=NativeAccounts::ResolveCharacterAddress(owner.id,name);
                if(!address||address->credentialGeneration!=owner.generation||
                   !CharacterIdentity::AdmittedBinding(owner.bindings,name,address->binding))return false;
                S::Stamps stamps{};
                {
                    std::lock_guard<std::mutex> lock(s_mutex);
                    for(const auto& ch:s_characters)if(ch.account_name==owner.id&&ch.name==name){
                        const auto evidence=CharacterIdentity::Normalize({ch.created,ch.profession,ch.race});
                        if(evidence&&*evidence==address->binding.evidence)stamps=ch.scope_stamps;
                        break;
                    }
                }
                std::lock_guard<std::mutex> lock(CharacterActivity::Mutex());
                const auto now=CharacterActivity::Now();
                auto& tracker=CharacterActivity::State();
                const bool due=S::Due(tracker,key,stamps,
                    demand&S::Permitted(owner.permissions.count("characters"),owner.permissions.count("builds"),
                        owner.permissions.count("inventories")),
                    now,CharacterActivity::SpecSignal().load())!=0;
                if(due&&tickets)for(auto s:S::Ordered)if(demand&s)(*tickets)[S::Index(s)]=tracker.Begin(key,S::Name(s),now);
                return due;
            };
            if(!manual&&!automaticSeeds.empty()){
                std::map<CharacterActivity::Key,size_t> rank;
                for(size_t i=0;i<expected.size();++i)rank.emplace(CharacterActivity::Key{expected[i].account,expected[i].name},i);
                // Preserve selected/active demand before opportunistic rows.
                std::stable_sort(targets.begin(),targets.end(),[&](const auto& x,const auto& y){
                    return rank.at({x.first.id,x.second})<rank.at({y.first.id,y.second});
                });
                std::set<std::string> triggered;
                for(const auto& [owner,name]:targets)
                    if(automaticSeeds.count({owner.id,name})&&automaticDue(owner,name))triggered.insert(owner.id);
                targets.erase(std::remove_if(targets.begin(),targets.end(),[&](const auto& x){
                    return !triggered.count(x.first.id)||!automaticDue(x.first,x.second);
                }),targets.end());
            }
            if(std::any_of(accounts.begin(),accounts.end(),[](const auto& a){return !NativeAccounts::Current(a);})){fail("Account configuration changed; refresh again.");return;}
            {
                std::lock_guard<std::mutex> lock(s_mutex);
                s_pending_char_names.clear();for(const auto& x:targets)s_pending_char_names.push_back(x.second);
                s_chars_total=static_cast<int>(targets.size());
                s_character_work.Reset();
                if(!listOnly)for(const auto& x:targets)s_character_work.Queue({x.first.id,x.second},x.first.generation,demand);
            }
            // The shared roster owner adopts both caches before publication.
            // No second name-only pruning pass.
            if(listOnly){
                {std::lock_guard<std::mutex> lock(s_mutex);s_fetch_status=partial?FetchStatus::Error:FetchStatus::Success;s_fetch_message=partial?"Some rosters could not be verified or saved":targets.empty()?"Character list received (empty)":"Character list received";s_roster_refresh={s_fetch_status,s_fetch_message};}
                return;
            }
            namespace BS=CharacterScopes;
            // Complete automatic/manual refreshes share bounded same-account
            // summaries with the Inventory storage owner. Narrow manual
            // requests retain the existing endpoint granularity.
            struct CombinedRow {
                CharacterActivity::Key key;
                CharacterIdentity::Address address;
                std::array<CharacterActivity::Ticket,5> tickets{};
                std::array<bool,5> used{};
                json data;
                NativeAccounts::PhysicalEquipmentResult physical;
                bool bagsCommitted=false,bagPersistenceFailed=false;
                std::string failure;
                int64_t stamp=0,observedUs=0;
                std::chrono::steady_clock::time_point received{};
                ~CombinedRow(){
                    for(auto s:BS::Ordered){const auto i=BS::Index(s);
                        if(tickets[i].serial&&(!used[i]||Background::Workers().Stopping()))
                            CharacterActivity::Cancel(key,BS::Name(s),tickets[i]);
                    }
                }
            };
            std::map<CharacterActivity::Key,std::unique_ptr<CombinedRow>> combinedRows;
            std::set<CharacterActivity::Key> combinedAttempted,narrowRepair;
            std::set<std::string> combinedUnavailable;
            const bool restrictedAutomatic=!manual&&!automaticSeeds.empty();
            std::set<uint32_t> metadataIds;
            const auto prepareCombined=[&](size_t start){
                const auto& account=targets[start].first;
                if(demand!=BS::All||!refreshCrafting||!account.permissions.count("builds")||
                   !account.permissions.count("inventories")||combinedUnavailable.count(account.id))return;
                const CharacterActivity::Key first{account.id,targets[start].second};
                if(combinedAttempted.count(first))return;
                std::vector<std::string> names;
                std::map<std::string,std::unique_ptr<CombinedRow>> admitted;
                for(size_t i=start;i<targets.size()&&names.size()<CharacterBatch::Limit;++i){
                    const auto& [owner,name]=targets[i];
                    if(owner.id!=account.id||owner.generation!=account.generation)continue;
                    const CharacterActivity::Key key{owner.id,name};
                    if(!combinedAttempted.insert(key).second)continue;
                    const auto address=NativeAccounts::ResolveCharacterAddress(owner.id,name);
                    if(!address||!CharacterIdentity::AdmittedBinding(owner.bindings,name,address->binding)||
                       address->credentialGeneration!=owner.generation)continue;
                    if(!manual&&!automaticDue(owner,name))continue;
                    auto row=std::make_unique<CombinedRow>();
                    row->key=key;row->address=*address;
                    names.push_back(name);admitted.emplace(name,std::move(row));
                }
                if(names.empty())return;
                std::function<void(const std::vector<std::string>&)> send;
                send=[&](const std::vector<std::string>& batch){
                    std::vector<CharacterIdentity::Address> addresses;
                    for(const auto& name:batch)addresses.push_back(admitted.at(name)->address);
                    {std::lock_guard<std::mutex> lock(s_mutex);
                        for(const auto& address:addresses){
                            const CharacterActivity::Key key{address.account,address.name};
                            s_character_work.Start(key,address.credentialGeneration,BS::All);
                            s_character_work.Activate(key,BS::All);
                        }
                        s_fetch_message="Retrieving combined character data ("+std::to_string(batch.size())+")";}
                    std::set<std::string> original;
                    for(const auto& name:batch)if(automaticSeeds.count({account.id,name}))original.insert(name);
                    auto response=NativeAccounts::RequestCharacterSummaries(account,addresses,original,restrictedAutomatic,
                        [&](const auto& address){
                            auto& row=*admitted.at(address.name);
                            if(!manual)return automaticDue(account,address.name,&row.tickets);
                            for(auto s:BS::Ordered)row.tickets[BS::Index(s)]=CharacterActivity::Begin(row.key,BS::Name(s));
                            return true;
                        });
                    Background::Checkpoint();
                    std::vector<std::string> dispatched;
                    for(const auto& name:batch)if(response.dispatched.count(name))dispatched.push_back(name);
                    if(dispatched.empty())return;
                    if(CharacterBatch::SplitRequired(response.status)&&dispatched.size()>1){
                        // Size rejection yielded no usable observations.
                        // Retire only our own unused tickets before rechecking
                        // demand in each actual child admission.
                        for(const auto& name:dispatched){
                            auto& row=*admitted.at(name);
                            for(auto s:BS::Ordered){auto& ticket=row.tickets[BS::Index(s)];
                                if(ticket.serial)CharacterActivity::Cancel(row.key,BS::Name(s),ticket);
                                ticket={};
                            }
                        }
                        const auto mid=dispatched.begin()+dispatched.size()/2;
                        send(std::vector<std::string>(dispatched.begin(),mid));
                        send(std::vector<std::string>(mid,dispatched.end()));
                        return;
                    }
                    if(CharacterBatch::NarrowFallback(response.status)){
                        combinedUnavailable.insert(account.id);
                        for(const auto& name:dispatched)if(original.count(name))narrowRepair.insert({account.id,name});
                        return;
                    }
                    if(response.status!=200){
                        for(const auto& name:dispatched){
                            auto& row=admitted.at(name);
                            row->failure=response.error.empty()?"Combined character request failed":response.error;
                            combinedRows.emplace(row->key,std::move(row));
                        }
                        return;
                    }
                    // Missing rows in an actual successful/partial response
                    // may be repaired. Unsent candidates never inherit this.
                    for(const auto& name:dispatched)narrowRepair.insert({account.id,name});
                    metadataIds.insert(response.itemIds.begin(),response.itemIds.end());
                    for(auto& [name,data]:response.rows){
                        auto& row=admitted.at(name);
                        try{(void)ParseVerifiedCore(name,data);}catch(...){continue;}
                        row->data=std::move(data);row->stamp=response.stamp;row->observedUs=response.observedUs;row->received=response.received;
                        if(auto physical=response.physical.find(name);physical!=response.physical.end())row->physical=std::move(physical->second);
                        row->bagsCommitted=response.bags.count(name)!=0;
                        row->bagPersistenceFailed=response.bagPersistenceFailures.count(name)!=0;
                        combinedRows.emplace(row->key,std::move(row));
                    }
                };
                send(names);
            };
            size_t ordinal=0;
            for(const auto& [a,name]:targets){
                Background::Checkpoint();++ordinal;
                if(!NativeAccounts::Current(a)){partial=true;break;}
                {
                    std::lock_guard<std::mutex> lock(s_mutex);s_current_char.name=name;
                    s_fetch_message=RefreshProgress::Character(ordinal,targets.size(),name,"Starting refresh");
                }
                namespace S=CharacterScopes;
                const CharacterActivity::Key key{a.id,name};
                prepareCombined(ordinal-1);
                std::unique_ptr<CombinedRow> combined;
                if(auto it=combinedRows.find(key);it!=combinedRows.end()){
                    combined=std::move(it->second);combinedRows.erase(it);
                }
                // Only original narrow demand or a dispatched repair may
                // use targeted requests. A skipped candidate has no such right.
                if(!combined&&!CharacterBatch::NarrowRepairAllowed(restrictedAutomatic,automaticSeeds.count(key)!=0,
                    combinedAttempted.count(key)!=0,narrowRepair.count(key)!=0)){
                    std::lock_guard<std::mutex> lock(s_mutex);
                    s_character_work.Start(key,a.generation,0);continue;
                }
                const auto address=NativeAccounts::EnsureCharacterAddress(a,name);
                if(combined&&(!address||!CharacterIdentity::SameAddress(combined->address,*address)))combined.reset();
                if(!address){
                    partial=true;std::lock_guard<std::mutex> lock(s_mutex);
                    s_character_work.Finish(key,0,CharacterActivity::Now(),"Character identity unresolved or changed");continue;
                }
                std::optional<Character> old;
                {std::lock_guard<std::mutex> lock(s_mutex);
                    for(const auto& existing:s_characters)
                        if(existing.name==name&&existing.account_name==a.id){
                            const auto e=CharacterIdentity::Normalize({existing.created,existing.profession,existing.race});
                            if(e&&*e==address->binding.evidence)old=existing;
                            break;
                        }
                }
                Character ch=old.value_or(Character{});
                const bool needsIdentity=!old;
                ch.name=name;ch.account_name=a.id;
                auto requested=demand;
                if(needsIdentity)requested|=S::Core;
                if(!refreshCrafting&&ch.crafting_cached)requested&=~S::Crafting;
                if(!manual&&!combined){
                    std::lock_guard<std::mutex> lock(CharacterActivity::Mutex());
                    requested=S::Due(CharacterActivity::State(),key,ch.scope_stamps,requested&
                        S::Permitted(a.permissions.count("characters"),a.permissions.count("builds"),a.permissions.count("inventories")),
                        CharacterActivity::Now(),CharacterActivity::SpecSignal().load());
                }
                {std::lock_guard<std::mutex> lock(s_mutex);s_character_work.Start(key,a.generation,requested);}
                if(!requested)continue;
                if(combined&&!combined->failure.empty()){
                    partial=true;
                    NativeAccounts::CommitIfCharacterCurrent(a,*address,[&]{
                        std::lock_guard<std::mutex> lock(CharacterActivity::Mutex());
                        for(auto scope:S::Ordered){
                            const auto i=S::Index(scope);
                            if(!combined->tickets[i].serial)continue;
                            CharacterActivity::State().Failure(key,S::Name(scope),combined->tickets[i],combined->failure);
                            combined->used[i]=true;
                        }
                        return true;
                    });
                    std::lock_guard<std::mutex> lock(s_mutex);
                    s_character_work.Finish(key,0,CharacterActivity::Now(),combined->failure);continue;
                }
                struct Verified { S::Scope scope; CharacterActivity::Ticket ticket; int64_t stamp; bool specVerified; };
                std::vector<Verified> verified;
                CharacterActivity::CancelOnShutdown attempts(key);
                const std::string path="/v2/characters/"+UrlEncode(name);
                const auto stage=[&](const std::string& label){
                    std::lock_guard<std::mutex> lock(s_mutex);
                    s_fetch_message=RefreshProgress::Character(ordinal,targets.size(),name,label);
                };
                std::string scopeError;
                const json* combinedField=nullptr;
                int64_t narrowObservationUs=0;
                const auto require=[&](const std::string& endpoint,const std::vector<std::string>& perms,const char* label){
                    stage(label);
                    if(combinedField)return *combinedField;
                    auto r=NativeAccounts::Request(a,endpoint,perms,
                        endpoint==path+"/core"?"Cache-Control: no-cache\r\n":"");
                    if(!r){
                        if(endpoint==path+"/core"){
                            if(r.status==404)NativeAccounts::RecoverCharacterAddress(a,*address);
                            else if(r.malformed)(void)NativeAccounts::RecordIdentityObservation(a,*address,{},{},{});
                        }
                        scopeError=r.error;throw std::runtime_error("Character endpoint failed");
                    }narrowObservationUs=r.observedUs;return std::move(r.data);
                };
                bool identityVerified=!needsIdentity;
                if(!(requested&S::Core)&&!NativeAccounts::VerifyCharacterAddress(a,*address)){
                    partial=true;
                    // Apply the ordinary per-scope retry policy rather than
                    // repeatedly admitting identity-only network requests.
                    NativeAccounts::CommitIfCharacterCurrent(a,*address,[&]{
                        std::lock_guard<std::mutex> lock(CharacterActivity::Mutex());
                        for(auto scope:S::Ordered)if(requested&scope){
                            const auto stamp=CharacterActivity::Now();
                            const auto ticket=CharacterActivity::State().Begin(key,S::Name(scope),stamp);
                            CharacterActivity::State().Failure(key,S::Name(scope),ticket,"Character identity not verified");
                        }
                        return true;
                    });
                    std::lock_guard<std::mutex> lock(s_mutex);
                    s_character_work.Finish(key,0,CharacterActivity::Now(),"Character identity not verified");continue;
                }
                for(auto scope:S::Ordered){
                    if(!(requested&scope))continue;
                    Background::Checkpoint();
                    if(!NativeAccounts::CommitIfCharacterCurrent(a,*address,[]{return true;})){partial=true;break;}
                    if(scope!=S::Core&&!identityVerified){partial=true;continue;}
                    {std::lock_guard<std::mutex> lock(s_mutex);s_character_work.Activate(key,scope);}
                    const auto si=S::Index(scope);
                    // A valid combined storage response already failed to
                    // persist. Do not immediately repair it by another HTTP call.
                    if(scope==S::Physical&&combined&&combined->physical.persistenceFailed){
                        partial=true;
                        if(combined->tickets[si].serial){
                            if(NativeAccounts::CommitIfCharacterCurrent(a,*address,[&]{
                                CharacterActivity::PersistenceFailure(key,S::Name(scope),combined->tickets[si]);return true;
                            }))combined->used[si]=true;
                        }
                        continue;
                    }
                    combinedField=combined&&combined->stamp>=ch.scope_stamps[si]&&combined->tickets[si].serial?
                        (scope==S::Physical?(combined->physical.inventoryCommitted?&combined->physical.response.data:nullptr):
                            CharacterBatch::Field(combined->data,scope)):nullptr;
                    // Parse through exactly the existing validators. Invalid
                    // or incomplete combined fields fall back to their narrow
                    // endpoint with a fresh attempt, not a fabricated stamp.
                    for(;;){
                    CharacterActivity::Ticket ticket;
                    if(!NativeAccounts::CommitIfCharacterCurrent(a,*address,[&]{
                        if(combinedField){ticket=combined->tickets[si];combined->used[si]=true;}
                        else ticket=attempts.BeginScope(S::Name(scope));
                        return true;
                    })){partial=true;break;}
                    bool specVerified=true;
                    scopeError.clear();
                    try{
                        // Stage each scope against the current candidate. A
                        // malformed response cannot erase its previous fields.
                        Character next=ch;
                        switch(scope){
                        case S::Core:{
                            identityVerified=false;
                            auto core=require(path+"/core",{"characters"},"Character details");
                            Character c;
                            try{c=ParseVerifiedCore(name,core);}
                            catch(...){
                                // A malformed successful core response cannot
                                // leave a previously verified address usable.
                                if(!combinedField)(void)NativeAccounts::RecordIdentityObservation(a,*address,{},{},{});
                                throw;
                            }
                            if(!NativeAccounts::RecordIdentityObservation(a,*address,c.created,c.profession,c.race,
                                combinedField?combined->received:std::chrono::steady_clock::time_point{},combinedField?nullptr:&core,narrowObservationUs))
                                throw std::runtime_error("Character identity evidence changed");
                            next.race=c.race;next.gender=c.gender;next.profession=c.profession;
                            next.level=c.level;next.age=c.age;next.created=c.created;next.deaths=c.deaths;
                            next.last_modified=SafeStr(core,"last_modified");
                            break;
                        }
                        case S::Builds:{
                            const auto builds=require(path+"/buildtabs?tabs=all&v=2021-07-15T13:00:00.000Z",{"characters","builds"},"Build tabs");
                            if(!builds.is_array()||builds.empty())throw std::runtime_error("Invalid build tabs");
                            next.build_tabs.clear();std::set<int> ids;int active=0;
                            for(const auto& row:builds){
                                if(!row.at("build").is_object())throw std::runtime_error("Invalid build body");
                                auto b=ParseBuildTemplate(row);
                                if(b.tab<=0||!ids.insert(b.tab).second)throw std::runtime_error("Invalid build tab");
                                if(b.is_active){if(active)throw std::runtime_error("Multiple active build tabs");active=b.tab;}
                                next.build_tabs.push_back(std::move(b));
                            }
                            if(!active)throw std::runtime_error("Missing active build tab");
                            next.active_build_tab=active;
                            NativeAccounts::CommitIfCharacterCurrent(a,*address,[&]{
                                (void)Cache::PrivateObservations::CaptureBuildTabs(GetDataDirectory(),*address,builds,
                                    combinedField?combined->observedUs:narrowObservationUs);return true;
                            });
                            if(ticket.active&&ticket.specChanged){
                                for(const auto& b:next.build_tabs)if(b.is_active){
                                    std::lock_guard<std::mutex> lock(CharacterActivity::Mutex());
                                    specVerified=CharacterActivity::State().SpecMatches(key,b.specializations[2].spec_id);break;
                                }
                            }
                            break;
                        }
                        case S::Tabs:{
                            const auto eq=require(path+"/equipmenttabs?tabs=all&v=2024-04-01T00:00:00.000Z",{"characters","builds"},"Equipment tabs");
                            if(!eq.is_array()||eq.empty())throw std::runtime_error("Invalid equipment tabs");
                            next.equipment.clear();next.equipment_tab_names.clear();std::set<int> tabs;int active=0;
                            for(const auto& tab:eq){
                                const auto id=SafeInt(tab,"tab");
                                if(id<=0||!tabs.insert(id).second||!tab.at("equipment").is_array())throw std::runtime_error("Invalid equipment tab");
                                next.equipment_tab_names[id]=SafeStr(tab,"name");
                                if(SafeBool(tab,"is_active")){if(active)throw std::runtime_error("Multiple active equipment tabs");active=id;}
                                for(const auto& raw:tab.at("equipment")){
                                    auto item=ParseEquipmentItem(raw);if(!item.id)throw std::runtime_error("Invalid equipment ID");
                                    if(CharacterTools::Utility(item.slot))continue; // physical endpoint owns character-wide tools
                                    item.tab=id;next.equipment.push_back(std::move(item));
                                }
                            }
                            if(!active)throw std::runtime_error("Missing active equipment tab");
                            next.active_equipment_tab=active;
                            NativeAccounts::CommitIfCharacterCurrent(a,*address,[&]{
                                (void)Cache::PrivateObservations::CaptureEquipment(GetDataDirectory(),*address,eq,true,
                                    combinedField?combined->observedUs:narrowObservationUs);return true;
                            });
                            // Preserve independently retrieved physical fields.
                            // Legacy utilities were never tab-specific.
                            for(auto item:ch.equipment){
                                if(CharacterTools::Utility(item.slot)){item.tab=0;item.physical_supplement=true;}
                                else if(!item.physical_supplement){
                                    if(item.slot!="Relic"||ch.scope_stamps[S::Index(S::Tabs)]>0)continue;
                                    // Legacy composite relic provenance was unknown.
                                    item.physical_supplement=true;
                                }
                                if(item.tab&&!tabs.count(item.tab))continue;
                                if(std::none_of(next.equipment.begin(),next.equipment.end(),[&](const EquipmentItem& e){return e.tab==item.tab&&e.slot==item.slot;}))
                                    next.equipment.push_back(std::move(item));
                            }
                            break;
                        }
                        case S::Physical:{
                            stage("Physical equipment");
                            auto physical=combinedField?combined->physical:NativeAccounts::RequestPhysicalEquipment(a,*address,manual);
                            if(physical.persistenceFailed){
                                partial=true;
                                if(!NativeAccounts::CommitIfCharacterCurrent(a,*address,[&]{
                                    CharacterActivity::PersistenceFailure(key,S::Name(scope),ticket);return true;
                                }))CharacterActivity::Cancel(key,S::Name(scope),ticket);
                                break;
                            }
                            if(!physical.response||!physical.inventoryCommitted){scopeError=physical.response.error;throw std::runtime_error("Physical equipment endpoint failed");}
                            const auto& supplement=physical.response.data;
                            if(!supplement.at("equipment").is_array())throw std::runtime_error("Invalid supplemental equipment");
                            next.equipment.erase(std::remove_if(next.equipment.begin(),next.equipment.end(),[](const EquipmentItem& e){
                                return e.physical_supplement||CharacterTools::Utility(e.slot);
                            }),next.equipment.end());
                            for(const auto& raw:supplement.at("equipment")){
                                const auto slot=SafeStr(raw,"slot");if(slot!="Relic"&&!CharacterTools::Utility(slot))continue;
                                auto item=ParseEquipmentItem(raw);if(!item.id)throw std::runtime_error("Invalid supplemental equipment ID");
                                item.physical_supplement=true;
                                const auto add=[&](int tab){auto copy=item;copy.tab=tab;
                                    if(std::none_of(next.equipment.begin(),next.equipment.end(),[&](const EquipmentItem& e){return e.tab==tab&&e.slot==slot;}))
                                        next.equipment.push_back(std::move(copy));};
                                if(CharacterTools::Utility(slot)){add(0);continue;}
                                if(raw.contains("tabs")&&raw.at("tabs").is_array()&&!raw.at("tabs").empty()){
                                    for(const auto& t:raw.at("tabs"))if(!t.is_null()){
                                        const int id=t.get<int>();
                                        if(id>0)add(id); // retain associations even when tabs have not been retrieved yet
                                    }
                                }else add(0);
                            }
                            // A reused physical response must not advance this
                            // scope past the actual retrieval or cover a later logout.
                            const auto stamp=physical.success;
                            if(stamp<=0||stamp<ch.scope_stamps[S::Index(scope)])throw std::runtime_error("Invalid physical verification");
                            next.scope_stamps[S::Index(scope)]=stamp;
                            auto actual=ticket;actual.verificationStarted=physical.started;
                            verified.push_back({scope,actual,stamp,true});
                            ch=std::move(next);break;
                        }
                        case S::Crafting:{
                            auto craft=require(path+"/crafting",{"characters"},"Crafting");
                            if(craft.is_object())craft=craft.at("crafting").get<json>();
                            if(!craft.is_array())throw std::runtime_error("Invalid crafting");
                            for(const auto& row:craft)if(!row.is_object()||!row.contains("discipline")||!row.contains("rating")||!row.contains("active"))
                                throw std::runtime_error("Incomplete crafting row");
                            if(!combinedField)NativeAccounts::CommitIfCharacterCurrent(a,*address,[&]{
                                (void)Cache::PrivateObservations::CaptureCrafting(GetDataDirectory(),*address,craft,narrowObservationUs);return true;
                            });
                            auto c=ParseCharacterJson(json{{"crafting",craft}});
                            next.crafting=std::move(c.crafting);next.crafting_levels=std::move(c.crafting_levels);
                            next.crafting_active=std::move(c.crafting_active);next.crafting_cached=true;break;
                        }
                        }
                        if(scope==S::Physical)break;
                        const auto stamp=combinedField?combined->stamp:CharacterActivity::Now();
                        next.scope_stamps[S::Index(scope)]=stamp;
                        verified.push_back({scope,ticket,stamp,specVerified});
                        ch=std::move(next);
                        if(scope==S::Core)identityVerified=true;
                        break;
                    }catch(const Background::Cancelled&){throw;}catch(...){
                        if(combinedField){
                            CharacterActivity::Cancel(key,S::Name(scope),ticket);
                            combinedField=nullptr;
                            continue;
                        }
                        partial=true;
                        if(!Background::Workers().Stopping()){
                            if(!NativeAccounts::CommitIfCharacterCurrent(a,*address,[&]{
                                std::lock_guard<std::mutex> lock(CharacterActivity::Mutex());
                                CharacterActivity::State().Failure(key,S::Name(scope),ticket,
                                    scopeError.empty()?"Invalid or incomplete endpoint response":scopeError);return true;
                            }))CharacterActivity::Cancel(key,S::Name(scope),ticket);
                        }
                        break;
                    }
                    }
                    combinedField=nullptr;
                }
                Background::Checkpoint();
                if(verified.empty()||!identityVerified||!NativeAccounts::Current(a)){
                    partial=true;
                    std::lock_guard<std::mutex> lock(s_mutex);s_character_work.Finish(key,0,CharacterActivity::Now(),"No verified scopes committed");continue;
                }
                // A successful full refresh also satisfies bags. Repair only
                // a missing storage field, never a failed whole transport.
                if(combined&&combined->bagPersistenceFailed)partial=true;
                if(demand==S::All&&a.permissions.count("inventories")&&(!combined||(!combined->bagsCommitted&&!combined->bagPersistenceFailed))){
                    stage("Character bags");
                    const auto bags=NativeAccounts::RequestCharacterBags(a,*address,manual);
                    if(!bags.inventoryCommitted)partial=true;
                    else try{
                        const auto snapshot=NativeInventory::ParseBags(bags.response.data,a.id,name);
                        NativeInventory::CollectItemIds(metadataIds,snapshot);
                    }catch(...){}
                }
                for(const auto& item:ch.equipment){
                    metadataIds.insert(item.id);metadataIds.insert(item.upgrades.begin(),item.upgrades.end());
                    metadataIds.insert(item.infusions.begin(),item.infusions.end());
                }
                ch.data_refreshed=std::time(nullptr);
                {std::lock_guard<std::mutex> lock(s_mutex);S::Mask saving=0;
                    for(const auto& v:verified)saving|=v.scope;s_character_work.Activate(key,saving);}
                stage("Saving verified scopes");
                bool petOwnershipSaved=true,persistenceFailed=false;
                if(!NativeAccounts::CommitIfCharacterCurrent(a,*address,[&]{
                    bool saved=false;
                    try{saved=SaveCharacterData(a.id,name,&ch,a.name);}
                    catch(const Background::Cancelled&){throw;}catch(...){}
                    if(!saved){
                        if(!Background::Workers().Stopping()){
                            for(const auto& v:verified)CharacterActivity::PersistenceFailure(key,S::Name(v.scope),v.ticket);
                            persistenceFailed=true;
                        }
                        return false;
                    }
                    // Ownership observations are monotonic and durable but
                    // never manufacture a success stamp for the Builds scope.
                    if(ch.profession=="Ranger"&&std::any_of(verified.begin(),verified.end(),[](const auto& v){return v.scope==S::Builds;}))
                        petOwnershipSaved=NativeAccounts::RecordCommittedPets(*address,PetOwnership::Selected(ch.build_tabs));
                    for(const auto& v:verified)CharacterActivity::Success(key,S::Name(v.scope),v.ticket,v.stamp,v.specVerified);
                    return true;
                })){ 
                    partial=true;
                    if(!persistenceFailed)for(const auto& v:verified)CharacterActivity::Cancel(key,S::Name(v.scope),v.ticket);
                    {std::lock_guard<std::mutex> lock(s_mutex);s_character_work.Finish(key,0,CharacterActivity::Now(),
                        persistenceFailed?"Could not save verified data":"Character identity changed or request cancelled");}
                    continue;
                }
                if(!petOwnershipSaved&&s_api)s_api->Log(LOGL_WARNING,"AlterEgo","Verified pet selections could not be persisted to the identity registry.");
                {std::lock_guard<std::mutex> lock(s_mutex);++s_chars_fetched;
                    S::Mask verifiedMask=0;for(const auto& v:verified)verifiedMask|=v.scope;
                    s_character_work.Finish(key,verifiedMask,CharacterActivity::Now());}
            }
            {
                std::lock_guard<std::mutex> lock(s_mutex);s_current_char={};
                s_character_work.Stop(CharacterActivity::Now(),"Refresh stopped before completion");
                s_fetch_status=partial?FetchStatus::Error:FetchStatus::Success;
                s_fetch_message=std::to_string(s_chars_fetched)+"/"+std::to_string(s_chars_total)+(partial?" characters refreshed; failed data retained":" characters refreshed");
            }
            // Collect across all admitted characters. The canonical item
            // owner rechecks durable metadata/binding evidence and coalesces
            // any simultaneous tooltip or Inventory demand.
            metadataIds.erase(0);
            if(!metadataIds.empty()&&!Background::Workers().Stopping())try{
                EnrichInventoryItems(std::vector<uint32_t>(metadataIds.begin(),metadataIds.end()),false);
            }catch(...){}
        },[listOnly]{std::lock_guard<std::mutex> lock(s_mutex);s_fetch_status=FetchStatus::Error;s_fetch_message=listOnly?"Character list refresh cancelled":"Character refresh cancelled";if(listOnly)s_roster_refresh={s_fetch_status,s_fetch_message};s_current_char={};s_character_work.Stop(CharacterActivity::Now(),s_fetch_message);});
    }

    // --- Parse helpers ---

    EquipmentItem GW2API::ParseEquipmentItem(const json& item_json) {
        EquipmentItem eq;
        eq.id = SafeUint(item_json, "id");
        eq.slot = SafeStr(item_json, "slot");
        eq.skin = SafeUint(item_json, "skin");
        eq.binding = SafeStr(item_json, "binding");
        eq.bound_to = SafeStr(item_json, "bound_to");
        eq.binding_known = item_json.contains("binding");
        eq.bound_to_known = item_json.contains("bound_to");
        if(item_json.contains("charges")&&item_json["charges"].is_number_integer()){
            const auto value=item_json["charges"].get<int64_t>();if(value>=0)eq.charges=value;
        }

        if (item_json.contains("upgrades") && item_json["upgrades"].is_array()) {
            eq.upgrades_observed=true;
            for (const auto& u : item_json["upgrades"])
                eq.upgrades.push_back(u.get<uint32_t>());
        }
        if (item_json.contains("infusions") && item_json["infusions"].is_array()) {
            eq.infusions_observed=true;
            for (const auto& inf : item_json["infusions"])
                eq.infusions.push_back(inf.get<uint32_t>());
        }
        if (item_json.contains("dyes") && item_json["dyes"].is_array()) {
            for (const auto& d : item_json["dyes"])
                eq.dyes.push_back(d.is_null() ? 0 : d.get<int>());
        }

        if (item_json.contains("tabs") && item_json["tabs"].is_array() && !item_json["tabs"].empty()) {
            eq.tab = item_json["tabs"][0].get<int>();
        } else {
            eq.tab = item_json.value("tab", 0);
        }

        // Parse stats (selected stat set for legendary/ascended items)
        if (item_json.contains("stats") && item_json["stats"].is_object()) {
            const auto& stats = item_json["stats"];
            eq.stat_id = SafeUint(stats, "id");
            if (stats.contains("attributes") && stats["attributes"].is_object()) {
                for (auto it = stats["attributes"].begin(); it != stats["attributes"].end(); ++it) {
                    eq.attributes[it.key()] = it.value().get<int>();
                }
            }
        }

        return eq;
    }

    BuildTemplate GW2API::ParseBuildTemplate(const json& tab_json) {
        BuildTemplate bt;
        bt.tab = SafeInt(tab_json, "tab");
        bt.is_active = SafeBool(tab_json, "is_active");

        if (tab_json.contains("build") && !tab_json["build"].is_null()) {
            const auto& build = tab_json["build"];
            bt.name = SafeStr(build, "name");
            bt.profession = SafeStr(build, "profession");

            if (build.contains("specializations") && build["specializations"].is_array()) {
                int idx = 0;
                for (const auto& spec : build["specializations"]) {
                    if (idx >= 3) break;
                    if (spec.is_null()) { bt.specializations[idx].explicitly_empty=true;idx++;continue; }
                    bt.specializations[idx].spec_id = SafeUint(spec, "id");
                    if (spec.contains("traits") && spec["traits"].is_array()) {
                        int ti = 0;
                        for (const auto& t : spec["traits"]) {
                            if (ti >= 3) break;
                            if(t.is_null())bt.specializations[idx].empty_traits|=uint8_t(1u<<ti);
                            bt.specializations[idx].traits[ti] = t.is_null() ? 0 : t.get<int>();
                            ti++;
                        }
                    }
                    idx++;
                }
            }

            auto parseSkillBar = [](const json& skills_json) -> SkillBar {
                SkillBar sb;
                if (skills_json.is_null()) return sb;
                sb.heal = SafeUint(skills_json, "heal");
                if(skills_json.contains("heal")&&skills_json["heal"].is_null())sb.empty_slots|=1;
                if (skills_json.contains("utilities") && skills_json["utilities"].is_array()) {
                    int i = 0;
                    for (const auto& u : skills_json["utilities"]) {
                        if (i >= 3) break;
                        if(u.is_null())sb.empty_slots|=uint8_t(2u<<i);
                        sb.utilities[i] = u.is_null() ? 0 : u.get<uint32_t>();
                        i++;
                    }
                }
                sb.elite = SafeUint(skills_json, "elite");
                if(skills_json.contains("elite")&&skills_json["elite"].is_null())sb.empty_slots|=16;
                return sb;
            };

            if (build.contains("skills"))
                bt.terrestrial_skills = parseSkillBar(build["skills"]);
            if (build.contains("aquatic_skills"))
                bt.aquatic_skills = parseSkillBar(build["aquatic_skills"]);

            if (build.contains("pets") && build["pets"].is_object()) {
                bt.pets_known = true;
                const auto& pets = build["pets"];
                if (pets.contains("terrestrial") && pets["terrestrial"].is_array()) {
                    int i = 0;
                    for (const auto& p : pets["terrestrial"]) {
                        if (i >= 2) break;
                        bt.pets.terrestrial[i] = p.is_null()||(p.is_number_integer()&&p==0) ? 0 : PublicCatalog::Id(p);
                        i++;
                    }
                }
                if (pets.contains("aquatic") && pets["aquatic"].is_array()) {
                    int i = 0;
                    for (const auto& p : pets["aquatic"]) {
                        if (i >= 2) break;
                        bt.pets.aquatic[i] = p.is_null()||(p.is_number_integer()&&p==0) ? 0 : PublicCatalog::Id(p);
                        i++;
                    }
                }
            }

            // API:2/characters/:id/buildtabs documents explicit null legend
            // positions as unselected. Omitted elements/arrays and empty
            // strings are not equivalent evidence. Pet nulls remain unknown.
            for(int env=0;env<2;++env){
                const char* key=env?"aquatic_legends":"legends";
                if(!build.contains(key)||!build[key].is_array())continue;
                bt.legends_known=true;
                auto* pair=env?bt.legends.aquatic:bt.legends.terrestrial;
                for(size_t i=0;i<2&&i<build[key].size();++i){
                    const auto slot=SkillEdit::ReadRetrievedLegendSlot(build[key][i],false);
                    pair[i]=slot.identifier;
                    if(slot.explicitlyEmpty)bt.legends_empty_slots|=static_cast<uint8_t>(1u<<(env*2+i));
                }
            }
        }

        // The API may omit weapon selections entirely; do not turn that into verified empty data.
        if (tab_json.contains("build") && tab_json["build"].is_object()) {
            const auto& build=tab_json["build"];
            if (build.contains("weapons") && build["weapons"].is_array()) {
                const auto& weapons=build["weapons"];
                bt.weapons_known=std::all_of(weapons.begin(),weapons.end(),[](const auto& weapon){
                    return weapon.is_number_integer()&&weapon.template get<int64_t>()>=0&&
                           weapon.template get<int64_t>()<=UINT32_MAX;
                });
                if(bt.weapons_known)bt.weapons=weapons.get<std::vector<uint32_t>>();
            }
        }
        return bt;
    }

    Character GW2API::ParseVerifiedCore(const std::string& name,const json& core){
        if(!core.is_object()||core.value("name",std::string{})!=name||
            !core.contains("profession")||!core.contains("race")||!core.contains("gender")||
            !core.contains("level")||!core.contains("age")||!core.contains("created")||!core.contains("deaths"))
            throw std::runtime_error("Invalid character core");
        // Only the core endpoint's fields are authoritative. Do not let
        // unexpected extra fields populate unverified build/equipment data.
        Character c;
        c.name=name;c.profession=core.at("profession").get<std::string>();
        c.race=core.at("race").get<std::string>();c.gender=core.at("gender").get<std::string>();
        c.created=core.at("created").get<std::string>();c.level=core.at("level").get<int>();
        c.age=core.at("age").get<int>();c.deaths=core.at("deaths").get<int>();
        c.last_modified=SafeStr(core,"last_modified");
        if(!CharacterIdentity::Normalize({c.created,c.profession,c.race})||
            c.gender.empty()||c.level<1||c.level>80||c.age<0||c.deaths<0)
            throw std::runtime_error("Incomplete character core");
        return c;
    }

    Character GW2API::ParseCharacterJson(const json& cj) {
        Character ch;
        ch.name = cj.value("name", "");
        ch.race = cj.value("race", "");
        ch.gender = cj.value("gender", "");
        ch.profession = cj.value("profession", "");
        ch.level = cj.value("level", 0);
        ch.age = cj.value("age", 0);
        ch.created = cj.value("created", "");
        ch.deaths = cj.value("deaths", 0);
        ch.active_build_tab = cj.value("active_build_tab", 0);
        ch.active_equipment_tab = cj.value("active_equipment_tab", 0);

        if (cj.contains("crafting") && cj["crafting"].is_array()) {
            ch.crafting_cached = true;
            std::vector<std::tuple<std::string, int, bool>> allCrafts;
            for (const auto& craft : cj["crafting"]) {
                int rating = craft.value("rating", 0);
                if (rating >= 1) {
                    allCrafts.emplace_back(
                        craft.value("discipline", ""),
                        rating,
                        craft.value("active", false));
                }
            }
            std::sort(allCrafts.begin(), allCrafts.end(),
                [](const auto& a, const auto& b) {
                    return std::get<2>(a) > std::get<2>(b);
                });
            for (const auto& [disc, lvl, active] : allCrafts) {
                ch.crafting.push_back(disc);
                ch.crafting_levels.push_back(lvl);
                ch.crafting_active.push_back(active);
            }
        }

        if (cj.contains("equipment") && cj["equipment"].is_array()) {
            for (const auto& eq_json : cj["equipment"]) {
                ch.equipment.push_back(ParseEquipmentItem(eq_json));
            }
        }

        if (cj.contains("build_tabs") && cj["build_tabs"].is_array()) {
            for (const auto& tab : cj["build_tabs"]) {
                ch.build_tabs.push_back(ParseBuildTemplate(tab));
            }
        }

        return ch;
    }

    // =========================================================================
    // Query helpers
    // =========================================================================

    FetchStatus GW2API::GetFetchStatus() {
        std::lock_guard<std::mutex> lock(s_mutex);
        return s_fetch_status;
    }

    GW2API::RosterRefreshInspection GW2API::InspectRosterRefresh(){
        std::lock_guard<std::mutex> lock(s_mutex);return s_roster_refresh;
    }

    GW2API::CharacterRefreshInspection GW2API::InspectCharacterRefresh(const std::string& account,const std::string& name,uint64_t generation) {
        std::lock_guard<std::mutex> lock(s_mutex);
        return {s_fetch_status==FetchStatus::InProgress,s_character_work.Get({account,name},generation),s_fetch_message};
    }

    std::string GW2API::GetFetchStatusMessage() {
        std::lock_guard<std::mutex> lock(s_mutex);return s_fetch_message;
    }

    std::string GW2API::GetCurrentFetchCharName() {
        std::lock_guard<std::mutex> lock(s_mutex);
        if (s_fetch_status == FetchStatus::InProgress)
            return s_current_char.name;
        return "";
    }

    bool GW2API::HasCharacterData() {
        std::lock_guard<std::mutex> lock(s_mutex);
        return s_has_character_data;
    }

    time_t GW2API::GetLastUpdated() {
        std::lock_guard<std::mutex> lock(s_mutex);
        return s_last_updated;
    }

    uint64_t GW2API::GetCharacterDataRevision() {
        return g_characterDataRevision.load();
    }

    uint64_t GW2API::GetBuildLibraryRevision() {
        return g_buildLibraryRevision.load();
    }

    std::shared_ptr<const std::vector<Character>> GW2API::GetCharacters() {
        std::lock_guard<std::mutex> lock(s_mutex);
        const auto revision=g_characterDataRevision.load();
        if(!g_charProjection || g_projectionRevision!=revision) {
            g_charProjection=std::make_shared<const std::vector<Character>>(s_characters);
            g_projectionRevision=revision;
        }
        return g_charProjection;
    }

    std::optional<Character> GW2API::GetCharacter(const std::string& name) {
        std::lock_guard<std::mutex> lock(s_mutex);
        const Character* match=nullptr;
        for(const auto& c:s_characters) {
            if(c.name!=name)continue;
            if(!match || (match->account_name.empty() && !c.account_name.empty()))match=&c;
            else if(!c.account_name.empty() && !match->account_name.empty() && match->account_name!=c.account_name)
                return std::nullopt;
        }
        return match?std::optional<Character>(*match):std::nullopt;
    }

    std::vector<std::string> GW2API::GetPendingCharNames() {
        std::lock_guard<std::mutex> lock(s_mutex);
        return s_pending_char_names;
    }

    bool GW2API::PublishDiscoveredCore(const std::string& account,const std::string& name,
        const json& core,int64_t verifiedAt){
        try{
            if(verifiedAt<=0)return false;
            {
                std::lock_guard<std::mutex> lock(s_mutex);
                if(std::any_of(s_characters.begin(),s_characters.end(),[&](const Character& c){
                    return c.account_name==account&&c.name==name;
                }))return true; // do not overwrite unaffected independently retrieved scopes
            }
            auto c=ParseVerifiedCore(name,core);
            c.account_name=account;c.data_refreshed=verifiedAt;
            c.scope_stamps[CharacterScopes::Index(CharacterScopes::Core)]=verifiedAt;
            return SaveCharacterData(account,name,&c);
        }catch(...){return false;}
    }

    void GW2API::DiscardIdentityCache(const std::string& account,const std::set<std::string>& names,bool all){
        std::lock_guard<std::mutex> saveLock(g_characterSaveMutex);
        std::lock_guard<std::mutex> lock(s_mutex);
        const auto count=s_characters.size();
        s_characters.erase(std::remove_if(s_characters.begin(),s_characters.end(),[&](const Character& c){
            return (account.empty()||c.account_name==account)&&(all||names.count(c.name));
        }),s_characters.end());
        if(count!=s_characters.size()){
            s_has_character_data=!s_characters.empty();++g_characterDataRevision;
        }
    }

    // =========================================================================
    // Cache accessors
    // =========================================================================

    std::shared_ptr<const ItemInfo> GW2API::GetItemInfo(uint32_t item_id) {
        std::lock_guard<std::mutex> lock(s_mutex);
        auto it = s_item_cache.find(item_id);
        return (it != s_item_cache.end()) ? it->second : nullptr;
    }

    uint32_t GW2API::FindItemIdByName(const std::string& name) {
        if (name.empty()) return 0;
        std::lock_guard<std::mutex> lock(s_mutex);
        // The validated catalog wins over legacy seed aliases. If duplicate
        // public names exist, keep a known exact alias only if it is a candidate.
        const auto catalog=PublicCatalog::Get();
        uint32_t match=0;bool ambiguous=false;
        const auto alias=s_item_name_id_cache.find(name);
        for(const auto& e:catalog->entries)if(e.name==name) {
            if(alias!=s_item_name_id_cache.end()&&alias->second==e.item_id)return e.item_id;
            if(match&&match!=e.item_id)ambiguous=true;
            match=e.item_id;
        }
        if(match)return ambiguous?0:match;
        // Check full item cache first
        for (const auto& [id, row] : s_item_cache) {
                const auto& info=*row;
            if (info.name == name) return id;
        }
        // Fallback to persistent name→ID cache
        auto it = s_item_name_id_cache.find(name);
        if (it != s_item_name_id_cache.end()) return it->second;
        return 0;
    }

    std::vector<std::pair<std::string, uint32_t>> GW2API::SearchKnownInfusions(
        const std::string& query, size_t maxResults, bool enrichment) {
        std::vector<std::pair<std::string, uint32_t>> results;
        if (query.empty() || maxResults == 0) return results;
        auto lower = [](std::string str) {
            std::transform(str.begin(), str.end(), str.begin(),
                [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return str;
        };
        const std::string needle = lower(query);
        const auto catalog=PublicCatalog::Get();
        if(catalog->upgrades) {
            for(const auto& e:catalog->entries)if(e.kind==(enrichment?"Enrichment":"Infusion")&&
                (lower(e.name).find(needle)!=std::string::npos||std::to_string(e.item_id).find(needle)!=std::string::npos))
                results.emplace_back(e.name,e.item_id);
            if(results.size()>maxResults)results.resize(maxResults);
            return results;
        }
        std::lock_guard<std::mutex> lock(s_mutex);
        for (const auto& [name, id] : s_item_name_id_cache) {
            const std::string folded = lower(name);
            // Do not treat arbitrary item names as eligible infusions.
            if (folded.find(enrichment?"enrichment":"infusion") == std::string::npos)
                continue;
            if (folded.find(needle) != std::string::npos ||
                std::to_string(id).find(needle) != std::string::npos)
                results.emplace_back(name, id);
        }
        std::sort(results.begin(), results.end(),
            [](const auto& a, const auto& b) {
                if (a.first != b.first) return a.first < b.first;
                return a.second < b.second;
            });
        if (results.size() > maxResults) results.resize(maxResults);
        return results;
    }

    void GW2API::CacheItemNameId(const std::string& name, uint32_t id) {
        if (name.empty() || id == 0) return;
        std::lock_guard<std::mutex> lock(s_mutex);
        auto it = s_item_name_id_cache.find(name);
        if (it == s_item_name_id_cache.end() || it->second != id) {
            s_item_name_id_cache[name] = id;
            s_item_name_cache_dirty = true;
        }
    }

    bool GW2API::LoadItemNameCache() {
        auto snapshot=Cache::ReadItems(GetDataDirectory(),Cache::ItemDataset::Aliases);
        if(!snapshot)return false;
        std::lock_guard<std::mutex> lock(s_mutex);
        for(const auto& [name,id]:snapshot->items())
            s_item_name_id_cache.emplace(name,id.get<uint32_t>());
        return true;
    }

    bool GW2API::SaveItemNameCache() {
        // Serialize saves without holding the API mutex during SQL. A failed
        // write or a concurrent change must leave the dirty flag set.
        static std::mutex saveMutex;
        std::lock_guard<std::mutex> persist(saveMutex);
        std::unordered_map<std::string,uint32_t> snapshot;
        int64_t captured=0;
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            if(!s_item_name_cache_dirty)return true;
            snapshot=s_item_name_id_cache;
            captured=Cache::ReferenceSnapshotTime();
        }
        json data=json::object();
        for(const auto& [name,id]:snapshot)data[name]=id;
        if(!Cache::WriteItems(GetDataDirectory(),Cache::ItemDataset::Aliases,data,captured))
            return false;
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            if(s_item_name_id_cache==snapshot)s_item_name_cache_dirty=false;
        }
        return true;
    }

    std::shared_ptr<const SkinInfo> GW2API::GetSkinInfo(uint32_t skin_id) {
        std::lock_guard<std::mutex> lock(s_mutex);
        auto it = s_skin_cache.find(skin_id);
        return (it != s_skin_cache.end()) ? it->second : nullptr;
    }

    std::shared_ptr<const SpecializationInfo> GW2API::GetSpecInfo(uint32_t spec_id) {
        std::lock_guard<std::mutex> lock(s_mutex);
        auto it = s_spec_cache.find(spec_id);
        return (it != s_spec_cache.end()) ? it->second : nullptr;
    }

    std::shared_ptr<const TraitInfo> GW2API::GetTraitInfo(uint32_t trait_id) {
        std::lock_guard<std::mutex> lock(s_mutex);
        auto it = s_trait_cache.find(trait_id);
        return (it != s_trait_cache.end()) ? it->second : nullptr;
    }

    std::shared_ptr<const SkillInfo> GW2API::GetSkillInfo(uint32_t skill_id) {
        std::lock_guard<std::mutex> lock(s_mutex);
        auto it = s_skill_cache.find(skill_id);
        return (it != s_skill_cache.end()) ? it->second : nullptr;
    }

    std::shared_ptr<const DyeColor> GW2API::GetDyeColor(int color_id) {
        std::lock_guard<std::mutex> lock(s_mutex);
        auto it = s_dye_cache.find(color_id);
        return (it != s_dye_cache.end()) ? it->second : nullptr;
    }

    std::shared_ptr<const ItemStatInfo> GW2API::GetItemStatInfo(uint32_t stat_id) {
        std::lock_guard<std::mutex> lock(s_mutex);
        auto it = s_itemstat_cache.find(stat_id);
        return (it != s_itemstat_cache.end()) ? it->second : nullptr;
    }

    std::unordered_map<uint32_t, std::shared_ptr<const ItemStatInfo>> GW2API::GetAllItemStats() {
        std::lock_guard<std::mutex> lock(s_mutex);
        return s_itemstat_cache;
    }

    void GW2API::FetchAllItemStatsAsync(bool manual) {
        bool missing;{std::lock_guard<std::mutex> lock(s_mutex);missing=s_itemstat_cache.empty();}
        if(!PublicCatalog::BeginDataset("public_stats",manual,missing))return;
        const auto root=GetDataDirectory();
        Background::Workers().Launch([root,manual]{
            ApiActivity::ReasonScope reason(manual?ApiActivity::Reason::Manual:ApiActivity::Reason::Background);
            PublicCatalog::DatasetAttempt attempt(root,"public_stats");
            const std::string path="/v2/itemstats";
            auto index=PublicCatalog::TrySourceIndex<uint32_t>(path,PublicCatalog::Id);
            const auto requestStamp=Cache::ReferenceSnapshotTime();
            auto normalized=PublicSource::Normalize("itemstats",index?&*index:nullptr,PublicCatalog::Fetch(path+"?ids=all"),
                PublicCatalog::Id,[](const json& row){return ReferenceObservation(Cache::ReferenceDataset::ItemStats,row);});
            const bool complete=normalized.complete&&PublicCatalog::StableIndex(path,index,PublicCatalog::Id);
            auto& rows=normalized.rows;
            Background::Checkpoint();
            std::lock_guard<std::mutex> publication(Cache::ReferencePublicationMutex());
            Background::Checkpoint();auto accepted=json::array();
            PublicCatalog::WithDb(root,[&](auto& db){
                Database::Transaction tx(db);
                if(!rows.empty())accepted=Cache::StoreReferenceObservations(db,Cache::ReferenceDataset::ItemStats,rows,requestStamp);
                PublicCatalog::CatalogReadiness(db,"public_stats",requestStamp/1000000,complete);tx.Commit();PublicCatalog::Publish(db);
            });
            AdoptReferenceObservations(static_cast<int>(Cache::ReferenceDataset::ItemStats),accepted);
            attempt.Finish();
            PublicCatalog::EndDataset("public_stats",complete);
        },[]{PublicCatalog::EndDataset("public_stats",false);});
    }

    std::shared_ptr<const ProfessionInfo> GW2API::GetProfessionInfo(const std::string& profession) {
        std::lock_guard<std::mutex> lock(s_mutex);
        auto it = s_profession_cache.find(profession);
        return (it != s_profession_cache.end()) ? it->second : nullptr;
    }

    std::shared_ptr<const std::map<std::string, ProfessionWeaponData>> GW2API::GetProfessionWeapons(const std::string& profession) {
        std::lock_guard<std::mutex> lock(s_mutex);
        auto it = s_profession_weapons.find(profession);
        return (it != s_profession_weapons.end()) ? it->second : nullptr;
    }

    void GW2API::RefreshProfessionMetadataAsync(){
        for(const auto& prof:ProfessionMetadata::Names())FetchProfessionInfoAsync(prof,true);
    }
    std::string GW2API::ProfessionMetadataStatus(){
        std::lock_guard<std::mutex> lock(s_mutex);
        size_t cached=0,failed=0;
        for(const auto& prof:ProfessionMetadata::Names()){
            if(s_profession_cache.count(prof))++cached;
            const auto it=s_professionStamps.find(prof);
            if(it!=s_professionStamps.end()&&it->second.attempt>0&&
               it->second.attempt>=it->second.success&&!s_professionPending.count(prof))++failed;
        }
        std::string out=std::to_string(cached)+"/9 professions cached";
        if(!s_professionPending.empty())out+="; "+std::to_string(s_professionPending.size())+" refreshing";
        if(failed)out+="; "+std::to_string(failed)+" refresh failed";
        return out;
    }
    void GW2API::FetchProfessionInfoAsync(const std::string& profession,bool manual) {
        namespace P=ProfessionMetadata;
        if(!P::Code(profession)||!AutoRefreshPolicy::AllowRequest(manual,AutoRefreshPolicy::Dataset::PublicCatalog))return;
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            auto& stamp=s_professionStamps[profession];
            if(!P::Due(stamp,PublicCatalog::Now(),manual)||!s_professionPending.insert(profession).second)return;
        }
        const auto prof=profession;
        Background::Workers().Launch([prof,manual]{
            ApiActivity::ReasonScope reason(manual?ApiActivity::Reason::Manual:ApiActivity::Reason::Visible);
            const auto started=PublicCatalog::Now();
            bool attempted=false,committed=false;
            try{
                const auto response=HttpGet("https://api.guildwars2.com/v2/professions/"+prof+"?v="+P::Schema,&attempted);
                Background::Checkpoint();
                auto record=P::Parse(prof,Untrusted::Parse(response,Untrusted::PublicApi));
                const auto info=std::make_shared<const ProfessionInfo>(record.info);
                const auto weapons=std::make_shared<const std::map<std::string,ProfessionWeaponData>>(record.weapons);
                PublicCatalog::WithDb(GetDataDirectory(),[&](auto& db){
                    Background::Checkpoint();Database::Transaction tx(db);P::Store(db,record,started);tx.Commit();
                });
                {
                    std::lock_guard<std::mutex> lock(s_mutex);
                    s_profession_cache[prof]=info;s_profession_weapons[prof]=weapons;
                    s_palette_to_skill[prof]=std::move(record.paletteToSkill);s_skill_to_palette[prof]=std::move(record.skillToPalette);
                    if(prof=="Revenant")s_revenant_palette_pairs=std::move(record.palettes);
                    s_professionStamps[prof]={started,0};
                }
                committed=true;
                if(!info->specialization_ids.empty()&&!Background::Workers().Stopping())FetchSpecDetailsAsync(info->specialization_ids);
            }catch(const Background::Cancelled&){throw;}catch(...){}
            if(!committed&&attempted&&!Background::Workers().Stopping()){
                try{PublicCatalog::WithDb(GetDataDirectory(),[&](auto& db){
                    Background::Checkpoint();PublicCatalog::MarkAttempt(db,P::Key(prof)+"_attempt",started);
                });}catch(const Background::Cancelled&){throw;}catch(...){}
                std::lock_guard<std::mutex> lock(s_mutex);
                s_professionStamps[prof].attempt=started;
            }
            {std::lock_guard<std::mutex> lock(s_mutex);s_professionPending.erase(prof);}
        },[prof]{std::lock_guard<std::mutex> lock(s_mutex);s_professionPending.erase(prof);});
    }

    // =========================================================================
    // Public endpoint fetching (direct HTTP, no auth needed)
    // =========================================================================

    std::string GW2API::HttpGet(const std::string& url,bool* attempted) {
        auto response=Skinventory::HttpClient::GetEx(url);if(attempted)*attempted=response.attempted;
        return PublicSource::ResponseStatusForRequest(response.status_code,url)?std::move(response.body):std::string{};
    }

    // --- Batch fetch: items ---

    void GW2API::AdoptPublicItems(const nlohmann::json& rows,bool recordAliases) {
        decltype(s_item_cache) staged;
        staged.reserve(rows.size());
        for(const auto& item:rows) {
            ItemInfo info;info.id=item.at("id").get<uint32_t>();
            info.verified_at=item.value("verified_at",int64_t(0));
            info.name=item.value("name",std::string{});
            info.icon_url=item.value("icon",std::string{});
            info.rarity=item.value("rarity",std::string{});
            info.type=item.value("type",std::string{});
            info.chat_link=item.value("chat_link",std::string{});
            info.default_skin=item.value("default_skin",0u);
            info.description=StripHtmlTags(item.value("description",std::string{}));
            if(item.contains("details"))info.details=item.at("details");
            info.optional_metadata=ReferenceExtras::ProjectItem(item);
            staged[info.id]=std::make_shared<const ItemInfo>(std::move(info));
        }
        std::lock_guard<std::mutex> lock(s_mutex);
        for(auto& [id,row]:staged){
            if(recordAliases&&!row->name.empty()){s_item_name_id_cache[row->name]=id;s_item_name_cache_dirty=true;}
            s_item_cache[id]=std::move(row);
        }
    }

    // One transport/validation/publication path for direct, Inventory and
    // Commerce detail consumers. The bootstrap catalog retains only upgrades
    // plus ordinary rows explicitly requested by a simultaneous detail consumer.
    static void FetchOwnedItems(ItemMetadata::Work& job){
        const auto root=GW2API::GetDataDirectory();
        ItemMetadata::Fetch(job,
            [](const std::string& path){return ArenaNet::Get(path);},
            [&](const json& rows,int64_t stamp,json& accepted){return Cache::WriteItemObservations(root,rows,stamp,accepted);},
            [](const json& rows,bool aliases){GW2API::AdoptPublicItems(rows,aliases);},
            [&](const auto& requested,const auto& successful,int64_t stamp){
                if(!Background::Workers().Stopping())(void)Cache::PublicRetry::WriteOutcome(root,"items",requested,successful,stamp);
            });
    }
    static bool ItemDefinitionDue(uint32_t id,bool force,bool allowStale){
        if(!id)return false;
        const auto info=GW2API::GetItemInfo(id);
        return PublicCatalog::ReferenceNeedsRefresh(info?info->verified_at:0,static_cast<bool>(info),
            PublicCatalog::Now(),force,allowStale&&AutoRefreshPolicy::Enabled(AutoRefreshPolicy::Dataset::PublicCatalog));
    }
    void GW2API::FetchItemDetails(const std::vector<uint32_t>& item_ids, bool forceRefetch) {
        ApiActivity::ReasonScope reason(ApiActivity::Reason::Manual);
        // A synchronous import only waits for missing/explicitly requested details.
        // Visible asynchronous demand handles ordinary age revalidation.
        std::vector<uint32_t> due;
        for(auto id:item_ids)if(ItemDefinitionDue(id,forceRefetch,false))due.push_back(id);
        if(due.empty())return;
        auto job=ItemMetadata::Admit(due,ItemMetadata::Demand::Details,forceRefetch,
            [forceRefetch](uint32_t id){return ItemDefinitionDue(id,forceRefetch,false);});
        FetchOwnedItems(*job);(void)ItemMetadata::Await(*job);
    }
    void GW2API::EnrichInventoryItems(const std::vector<uint32_t>& ids,bool manual){
        // Recheck the durable full-detail AND binding evidence before each
        // small worker batch; prior batches/other consumers may have filled it.
        const auto missing=Cache::MissingInventoryItemMetadata(GetDataDirectory(),ids);
        auto job=ItemMetadata::Admit(missing,ItemMetadata::Demand::Inventory,manual);
        FetchOwnedItems(*job);(void)ItemMetadata::Await(*job);
    }
    nlohmann::json GW2API::AcquireCatalogItemBatch(const std::vector<uint32_t>& ids,bool incremental,
                                                   std::map<uint32_t,int64_t>& stamps){
        // Catalog cadence already governs this scan. A missing ID must not
        // silently become a completed discovery because a tooltip is cooling down.
        auto job=ItemMetadata::Admit(ids,incremental?ItemMetadata::Demand::Discovery:ItemMetadata::Demand::InitialDiscovery,true);
        FetchOwnedItems(*job);auto result=ItemMetadata::Await(*job);
        if(result.failure.empty())PublicCatalog::ValidateBatch(result.rows,std::set<uint32_t>(ids.begin(),ids.end()));
        stamps.insert(result.stamps.begin(),result.stamps.end());
        return std::move(result.rows);
    }

    void GW2API::FetchSkinDetails(RefreshEngine::IdBatch& claim) {
        const auto& skin_ids=claim.ids;
        if (skin_ids.empty()) return;

        std::vector<uint32_t> to_fetch;
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            for (uint32_t id : skin_ids) {
                // Re-fetch legacy cached armor entries missing the new weight metadata.
                // Otherwise a user updating from older Alter Ego builds could never
                // determine Light/Medium/Heavy for imported wardrobe links.
                if (id == 0) continue;
                auto found = s_skin_cache.find(id);
                if (found == s_skin_cache.end() ||
                    (found->second->type == "Armor" && found->second->weight_class.empty()))
                    to_fetch.push_back(id);
            }
        }
        if (to_fetch.empty()) return;

        std::sort(to_fetch.begin(), to_fetch.end());
        to_fetch.erase(std::unique(to_fetch.begin(), to_fetch.end()), to_fetch.end());

        const size_t BATCH_SIZE = 200;
        for (size_t i = 0; i < to_fetch.size(); i += BATCH_SIZE) {
            if (AlterEgo::Background::Workers().Stopping()) return;
            std::string ids_param;
            size_t end = std::min(i + BATCH_SIZE, to_fetch.size());
            for (size_t j = i; j < end; j++) {
                if (!ids_param.empty()) ids_param += ",";
                ids_param += std::to_string(to_fetch[j]);
            }

            std::string url = "https://api.guildwars2.com/v2/skins?ids=" + ids_param;
            const auto requestStamp=Cache::ReferenceSnapshotTime();
            bool attempted=false;
            std::string response = HttpGet(url,&attempted);
            if (Background::Workers().Stopping()) return;
            if(attempted)claim.MarkAttempted(to_fetch.begin()+i,to_fetch.begin()+end);
            if (response.empty()) continue;

            try {
                auto j=Untrusted::Parse(response,Untrusted::PublicApi);
                if(!j.is_array())continue;
                auto rows=json::array();Cache::SkinRequestStamps stamps;
                for(const auto& raw:j){
                    auto row=Cache::SkinObservation(raw);const auto id=row.at("id").get<uint32_t>();
                    if(!std::binary_search(to_fetch.begin()+i,to_fetch.begin()+end,id)||
                       !stamps.emplace(id,requestStamp).second)throw std::runtime_error("Unexpected skin response");
                    rows.push_back(std::move(row));
                }
                if(rows.empty())continue;
                std::lock_guard<std::mutex> publication(Cache::SkinPublicationMutex());
                if(Background::Workers().Stopping())return;
                auto committed=json::array();
                if(Cache::WriteSkins(GetDataDirectory(),Cache::SkinProjection::Fashion,rows,&stamps,&committed)){
                    AdoptCommittedSkins(committed);
                    Skinventory::SkinCache::AdoptCommittedSkins(committed);
                }
            }catch(...) {}

            if(!Background::Workers().WaitFor(std::chrono::milliseconds(200)))return;
        }
    }

    // --- Async wrappers ---

    void GW2API::FetchItemDetailsAsync(const std::vector<uint32_t>& item_ids, bool forceRefetch) {
        if(!AutoRefreshPolicy::AllowRequest(forceRefetch,AutoRefreshPolicy::Dataset::PublicCatalog))return;
        std::vector<uint32_t> due;
        for(auto id:item_ids)if(ItemDefinitionDue(id,forceRefetch,true))due.push_back(id);
        if(due.empty())return;
        auto job=ItemMetadata::Admit(due,ItemMetadata::Demand::Details,forceRefetch,
            [forceRefetch](uint32_t id){return ItemDefinitionDue(id,forceRefetch,true);});
        // Coalesced asynchronous consumers merge persistence demand into the
        // active observation. They do not need an additional waiting worker.
        if(job->owned.empty())return;
        Background::Workers().Launch([job,forceRefetch]{
            ApiActivity::ReasonScope reason(forceRefetch?ApiActivity::Reason::Manual:ApiActivity::Reason::Visible);
            FetchOwnedItems(*job);
        });
    }

    void GW2API::FetchSkinDetailsAsync(const std::vector<uint32_t>& skin_ids) {
        if(!AutoRefreshPolicy::Enabled(AutoRefreshPolicy::Dataset::PublicCatalog))return;
        std::vector<uint32_t> missing;
        {std::lock_guard<std::mutex> lock(s_mutex);for(auto id:skin_ids){auto it=s_skin_cache.find(id);
            if(id&&(it==s_skin_cache.end()||(it->second->type=="Armor"&&it->second->weight_class.empty())))missing.push_back(id);}}
        auto claim=RefreshEngine::ClaimIds("skins",missing);
        if(claim->ids.empty())return;
        AlterEgo::Background::Workers().Launch([claim]() { ApiActivity::ReasonScope reason(ApiActivity::Reason::Visible);FetchSkinDetails(*claim); });
    }

    // Shared age/completeness policy, used before claim and again on the worker.
    // Immutable payload and request watermark are adopted together; no render SQL.
    std::vector<uint32_t> GW2API::BalanceReferenceDemand(const std::vector<uint32_t>& ids,int dataset,bool environment){
        using D=Cache::ReferenceDataset;
        const auto now=PublicCatalog::Now();
        const bool automatic=AutoRefreshPolicy::Enabled(AutoRefreshPolicy::Dataset::PublicCatalog);
        std::vector<uint32_t> out;
        std::lock_guard<std::mutex> lock(s_mutex);
        auto collect=[&](const auto& cache,auto complete){
            for(auto id:ids)if(id){
                const auto it=cache.find(id);
                if(it==cache.end()||PublicCatalog::ReferenceNeedsRefresh(it->second->verified_at,complete(*it->second),now,false,automatic))
                    out.push_back(id);
            }
        };
        switch(static_cast<D>(dataset)){
        case D::Specializations:collect(s_spec_cache,[](const auto&){return true;});break;
        case D::Traits:collect(s_trait_cache,[](const auto&){return true;});break;
        case D::Skills:collect(s_skill_cache,[environment](const auto& s){return !environment||s.no_underwater.has_value();});break;
        default:break;
        }
        std::sort(out.begin(),out.end());out.erase(std::unique(out.begin(),out.end()),out.end());
        return out;
    }
    void GW2API::DemandSpecializationTraits(const std::vector<uint32_t>& ids){
        std::vector<uint32_t> traits;
        {std::lock_guard<std::mutex> lock(s_mutex);
            for(auto id:ids){auto it=s_spec_cache.find(id);if(it==s_spec_cache.end())continue;
                traits.insert(traits.end(),it->second->minor_traits.begin(),it->second->minor_traits.end());
                traits.insert(traits.end(),it->second->major_traits.begin(),it->second->major_traits.end());
            }
        }
        if(!traits.empty())FetchTraitDetailsAsync(traits);
    }
    void GW2API::FetchClaimedReferenceDetails(RefreshEngine::IdBatch& claim,const std::vector<uint32_t>& ids,int dataset){
        const auto kind=static_cast<Cache::ReferenceDataset>(dataset);
        constexpr size_t batchSize=RefreshEngine::PublicBulkIdLimit;
        for(size_t i=0;i<ids.size();i+=batchSize){
            Background::Checkpoint();
            const size_t end=std::min(i+batchSize,ids.size());
            std::string query;
            for(size_t j=i;j<end;++j){if(!query.empty())query+=",";query+=std::to_string(ids[j]);}
            const auto requestStamp=Cache::ReferenceSnapshotTime();
            bool attempted=false;
            const auto response=HttpGet("https://api.guildwars2.com/v2/"+claim.dataset+"?ids="+query,&attempted);
            Background::Checkpoint();
            if(attempted)claim.MarkAttempted(ids.begin()+i,ids.begin()+end);
            std::set<uint32_t> successful;
            if(!response.empty())try{
                auto rows=ReferenceBatch(kind,response,ids.begin()+i,ids.begin()+end);
                if(!rows.empty()){
                    std::lock_guard<std::mutex> publication(Cache::ReferencePublicationMutex());
                    Background::Checkpoint();
                    auto accepted=json::array();
                    if(Cache::WriteReferenceObservations(GetDataDirectory(),kind,rows,requestStamp,accepted)){
                        for(const auto& row:rows)successful.insert(Cache::ReferenceId(row.at("id")));
                        AdoptReferenceObservations(dataset,accepted,requestStamp);
                    }
                }
            }catch(const Background::Cancelled&){throw;}catch(...){}
            if(attempted&&!Background::Workers().Stopping())
                (void)Cache::PublicRetry::WriteOutcome(GetDataDirectory(),claim.dataset,
                    std::vector<uint32_t>(ids.begin()+i,ids.begin()+end),successful,requestStamp);
            if(!response.empty())Background::Pause(std::chrono::milliseconds(200));
        }
    }
    void GW2API::FetchBalanceReferenceAsync(const std::vector<uint32_t>& ids,int dataset,bool environment,bool manual){
        if(!AutoRefreshPolicy::AllowRequest(manual,AutoRefreshPolicy::Dataset::PublicCatalog))return;
        using D=Cache::ReferenceDataset;
        const auto kind=static_cast<D>(dataset);
        const char* endpoint=kind==D::Skills?"skills":kind==D::Traits?"traits":"specializations";
        auto due=manual?ids:BalanceReferenceDemand(ids,dataset,environment);
        if(due.empty())return;
        auto claim=RefreshEngine::ClaimIds(endpoint,due,manual,PublicCatalog::Retry);
        if(claim->ids.empty())return;
        Background::Workers().Launch([claim,dataset,environment,kind,manual]{
            ApiActivity::ReasonScope reason(manual?ApiActivity::Reason::Manual:ApiActivity::Reason::Visible);
            auto toFetch=manual?claim->ids:BalanceReferenceDemand(claim->ids,dataset,environment);
            FetchClaimedReferenceDetails(*claim,toFetch,dataset);
            if(kind==D::Specializations&&!Background::Workers().Stopping())DemandSpecializationTraits(claim->ids);
        });
    }
    void GW2API::RetryFailedPublicMetadataAsync(){
        Background::Workers().Launch([]{
            std::map<std::string,std::vector<uint32_t>> targets;
            try{PublicCatalog::WithDb(GetDataDirectory(),[&](auto& db){
                for(const auto& failure:Cache::PublicRetry::Read(db)){
                    auto& ids=targets[failure.dataset];
                    if(ids.size()<RefreshEngine::PublicBulkIdLimit)ids.push_back(failure.id);
                }
            });}catch(...){return;}
            Background::Checkpoint();
            using D=Cache::ReferenceDataset;
            FetchItemDetailsAsync(targets["items"],true);
            FetchBalanceReferenceAsync(targets["skills"],static_cast<int>(D::Skills),false,true);
            FetchBalanceReferenceAsync(targets["traits"],static_cast<int>(D::Traits),false,true);
            FetchBalanceReferenceAsync(targets["specializations"],static_cast<int>(D::Specializations),false,true);
        });
    }
    void GW2API::FetchSpecDetailsAsync(const std::vector<uint32_t>& ids){
        FetchBalanceReferenceAsync(ids,static_cast<int>(Cache::ReferenceDataset::Specializations));
        DemandSpecializationTraits(ids);
    }
    void GW2API::FetchTraitDetailsAsync(const std::vector<uint32_t>& ids){
        FetchBalanceReferenceAsync(ids,static_cast<int>(Cache::ReferenceDataset::Traits));
    }
    void GW2API::FetchSkillDetailsAsync(const std::vector<uint32_t>& ids,bool environment){
        FetchBalanceReferenceAsync(ids,static_cast<int>(Cache::ReferenceDataset::Skills),environment);
    }
    nlohmann::json GW2API::AcquireLegendSwapSkills(const std::vector<uint32_t>& skillIds,bool manual){
        // Read coherent durable verification + immutable skill handles. This
        // method is worker-only, never a getter or a render-path SQL query.
        struct Evidence{int64_t stamp=0;std::shared_ptr<const SkillInfo> skill;};
        using EvidenceMap=std::map<uint32_t,Evidence>;
        const auto capture=[&]{
            EvidenceMap result;
            std::lock_guard<std::mutex> publication(Cache::ReferencePublicationMutex());
            Background::Checkpoint();
            {
                std::lock_guard<std::mutex> lock(s_mutex);
                for(auto id:skillIds){
                    auto& value=result[id];
                    auto it=s_skill_cache.find(id);
                    if(it!=s_skill_cache.end()){value.skill=it->second;value.stamp=value.skill->verified_at;}
                }
            }
            return result;
        };
        const auto complete=[](const Evidence& e){return e.skill&&e.stamp>0;};
        const auto before=capture();const auto now=PublicCatalog::Now();
        std::vector<uint32_t> needed;
        for(const auto& [id,e]:before)
            if(PublicCatalog::LegendSkillNeedsRefresh(e.stamp,complete(e),now,manual))needed.push_back(id);
        auto claim=RefreshEngine::ClaimIds("skills",needed,manual,PublicCatalog::Retry);
        if(!claim->ids.empty()){
            const auto current=capture();std::vector<uint32_t> toFetch;
            for(auto id:claim->ids)
                if(!PublicCatalog::LegendSkillCovered(before.at(id).stamp,current.at(id).stamp,complete(current.at(id))))
                    toFetch.push_back(id);
            FetchClaimedReferenceDetails(*claim,toFetch,static_cast<int>(Cache::ReferenceDataset::Skills));
        }
        claim.reset();
        (void)RefreshEngine::WaitForIds("skills",needed,[]{return Background::Workers().Stopping();});
        Background::Checkpoint();
        const auto final=capture();
        auto rows=json::array();
        for(const auto& [id,e]:final){
            const bool requested=std::find(needed.begin(),needed.end(),id)!=needed.end();
            if(!PublicCatalog::LegendSkillUsable(before.at(id).stamp,e.stamp,complete(e),requested))continue;
            rows.push_back({{"id",id},{"name",e.skill->name},{"icon",e.skill->icon_url}});
        }
        return rows;
    }

    void GW2API::FetchItemStatDetailsAsync(const std::vector<uint32_t>& stat_ids) {
        if(!AutoRefreshPolicy::Enabled(AutoRefreshPolicy::Dataset::PublicCatalog))return;
        std::vector<uint32_t> missing;
        {std::lock_guard<std::mutex> lock(s_mutex);for(auto id:stat_ids)if(id&&!s_itemstat_cache.count(id))missing.push_back(id);}
        auto claim=RefreshEngine::ClaimIds("itemstats",missing);
        if(claim->ids.empty())return;
        auto ids=claim->ids;
        AlterEgo::Background::Workers().Launch([ids,claim]() {
            ApiActivity::ReasonScope reason(ApiActivity::Reason::Visible);
            if (ids.empty()) return;
            std::vector<uint32_t> to_fetch;
            {
                std::lock_guard<std::mutex> lock(s_mutex);
                for (uint32_t id : ids) {
                    if (id != 0 && s_itemstat_cache.find(id) == s_itemstat_cache.end())
                        to_fetch.push_back(id);
                }
            }
            if (to_fetch.empty()) return;

            std::sort(to_fetch.begin(), to_fetch.end());
            to_fetch.erase(std::unique(to_fetch.begin(), to_fetch.end()), to_fetch.end());

            const size_t BATCH_SIZE = 200;
            for (size_t i = 0; i < to_fetch.size(); i += BATCH_SIZE) {
            if (AlterEgo::Background::Workers().Stopping()) return;
                std::string ids_param;
                size_t end = std::min(i + BATCH_SIZE, to_fetch.size());
                for (size_t j = i; j < end; j++) {
                    if (!ids_param.empty()) ids_param += ",";
                    ids_param += std::to_string(to_fetch[j]);
                }

                const auto requestStamp=Cache::ReferenceSnapshotTime();
            bool attempted=false;
            std::string response = HttpGet("https://api.guildwars2.com/v2/itemstats?ids=" + ids_param,&attempted);
            if (Background::Workers().Stopping()) return;
            if(attempted)claim->MarkAttempted(to_fetch.begin()+i,to_fetch.begin()+end);
                if (response.empty()) continue;

                try {
                const auto dataset=Cache::ReferenceDataset::ItemStats;
                auto rows=ReferenceBatch(dataset,response,to_fetch.begin()+i,to_fetch.begin()+end);
                if(!rows.empty()){
                    std::lock_guard<std::mutex> publication(Cache::ReferencePublicationMutex());
                    if(Background::Workers().Stopping())return;
                    auto accepted=json::array();
                    if(Cache::WriteReferenceObservations(GetDataDirectory(),dataset,rows,requestStamp,accepted))
                        AdoptReferenceObservations(static_cast<int>(dataset),accepted);
                }
            } catch (...) {}

                if(!Background::Workers().WaitFor(std::chrono::milliseconds(200)))return;
            }
        });
    }

    void GW2API::FetchDyeColorsAsync(bool manual) {
        bool missing;{std::lock_guard<std::mutex> lock(s_mutex);missing=s_dye_cache.empty();}
        if(!PublicCatalog::BeginDataset("public_dyes",manual,missing))return;
        const auto root=GetDataDirectory();
        Background::Workers().Launch([root,manual]{
            ApiActivity::ReasonScope reason(manual?ApiActivity::Reason::Manual:ApiActivity::Reason::Background);
            PublicCatalog::DatasetAttempt attempt(root,"public_dyes");
            const std::string path="/v2/colors";
            auto index=PublicCatalog::TrySourceIndex<uint32_t>(path,Cache::ReferenceId);
            const auto requestStamp=Cache::ReferenceSnapshotTime();
            auto normalized=PublicSource::Normalize("colors",index?&*index:nullptr,PublicCatalog::Fetch(path+"?ids=all"),
                Cache::ReferenceId,[](const json& row){return DyeObservation(row);});
            const bool complete=normalized.complete&&PublicCatalog::StableIndex(path,index,Cache::ReferenceId);
            std::map<int,DyeColor> staged;auto& rows=normalized.rows;
            for(const auto& row:rows){
                DyeColor dc;dc.id=row.at("id").get<int>();dc.name=row.at("name").get<std::string>();
                auto rgb=[&](const char* key,int& x,int& y,int& z){
                    const auto& a=row.at(key);x=a.at(0).get<int>();y=a.at(1).get<int>();z=a.at(2).get<int>();
                };
                rgb("base",dc.r,dc.g,dc.b);
                rgb("cloth",dc.cloth_r,dc.cloth_g,dc.cloth_b);
                rgb("leather",dc.leather_r,dc.leather_g,dc.leather_b);
                rgb("metal",dc.metal_r,dc.metal_g,dc.metal_b);
                staged.emplace(dc.id,dc);
            }
            Background::Checkpoint();
            std::lock_guard<std::mutex> publication(Cache::ReferencePublicationMutex());
            Background::Checkpoint();auto accepted=json::array();
            PublicCatalog::WithDb(root,[&](auto& db){
                Database::Transaction tx(db);
                if(!rows.empty())accepted=Cache::StoreReferenceObservations(db,Cache::ReferenceDataset::Dyes,rows,requestStamp);
                PublicCatalog::CatalogReadiness(db,"public_dyes",requestStamp/1000000,complete);tx.Commit();PublicCatalog::Publish(db);
            });
            {std::lock_guard<std::mutex> lock(s_mutex);for(const auto& row:accepted){
                const auto id=row.at("id").get<int>();
                s_dye_cache[id]=std::make_shared<const DyeColor>(std::move(staged.at(id)));
            }}
            attempt.Finish();
            PublicCatalog::EndDataset("public_dyes",complete);
        },[]{PublicCatalog::EndDataset("public_dyes",false);});
    }

    // =========================================================================
    // Persistence
    // =========================================================================

    bool GW2API::SaveCharacterData(const std::string& account,const std::string& name,
        const Character* replacement,const std::string& legacyAccount,const std::function<bool()>& current) {
        EnsureDataDirectory();
        // Serialize snapshot capture and persistence in the same order. No Nexus calls under this lock.
        std::lock_guard<std::mutex> saveLock(g_characterSaveMutex);
        const auto native=Cache::HasCharacterSnapshot(GetDataDirectory());
        if(!native)return false;
        bool incremental=!name.empty() && *native;
        if(current&&!current())return false;
        std::vector<Character> candidate;
        time_t stamp=0;
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            candidate=s_characters;stamp=s_last_updated;
        }
        if(replacement){
            const auto before=candidate.size();
            candidate.erase(std::remove_if(candidate.begin(),candidate.end(),[&](const Character& c){
                return c.name==name&&c.account_name!=account&&(c.account_name.empty()||c.account_name==legacyAccount);
            }),candidate.end());
            if(before!=candidate.size())incremental=false;
            auto it=std::find_if(candidate.begin(),candidate.end(),[&](const Character& c){return c.name==name&&c.account_name==account;});
            if(it==candidate.end())candidate.push_back(*replacement);else *it=*replacement;
            stamp=std::max(stamp,replacement->data_refreshed);
        }
        json j;
        {
            j["last_updated"] = (int64_t)stamp;
            json chars_arr = json::array();
            for (const auto& ch : candidate) {
                if(incremental && (ch.name!=name || ch.account_name!=account))continue;
                json cj;
                cj["name"] = ch.name;
                cj["race"] = ch.race;
                cj["gender"] = ch.gender;
                cj["profession"] = ch.profession;
                cj["level"] = ch.level;
                cj["age"] = ch.age;
                cj["created"] = ch.created;
                cj["last_modified"] = ch.last_modified;
                cj["data_refreshed"] = (int64_t)ch.data_refreshed;
                static constexpr const char* stamps[]={"core_verified","builds_verified","tabs_verified","physical_verified","crafting_verified"};
                for(size_t i=0;i<ch.scope_stamps.size();++i)cj[stamps[i]]=ch.scope_stamps[i];
                cj["deaths"] = ch.deaths;
                cj["crafting_cached"] = ch.crafting_cached;
                if (!ch.crafting.empty()) {
                    json craft_arr = json::array();
                    for (size_t ci = 0; ci < ch.crafting.size(); ci++) {
                        json craft;
                        craft["discipline"] = ch.crafting[ci];
                        craft["rating"] = (ci < ch.crafting_levels.size()) ? ch.crafting_levels[ci] : 0;
                        craft["active"] = (ci < ch.crafting_active.size()) ? ch.crafting_active[ci] : true;
                        craft_arr.push_back(craft);
                    }
                    cj["crafting"] = craft_arr;
                }
                cj["active_build_tab"] = ch.active_build_tab;
                cj["active_equipment_tab"] = ch.active_equipment_tab;

                json eq_arr = json::array();
                for (const auto& eq : ch.equipment) {
                    json ej;
                    ej["id"] = eq.id;
                    ej["slot"] = eq.slot;
                    ej["skin"] = eq.skin;
                    ej["tab"] = eq.tab;
                    if(eq.binding_known||!eq.binding.empty())ej["binding"]=eq.binding;
                    if(eq.bound_to_known||!eq.bound_to.empty())ej["bound_to"]=eq.bound_to;
                    if(eq.charges>=0)ej["charges"]=eq.charges;
                    ej["physical_supplement"]=eq.physical_supplement;
                    if (!eq.upgrades.empty()) ej["upgrades"] = eq.upgrades;
                    if (!eq.infusions.empty()) ej["infusions"] = eq.infusions;
                    if (!eq.dyes.empty()) ej["dyes"] = eq.dyes;
                    if (eq.stat_id != 0) ej["stat_id"] = eq.stat_id;
                    if (!eq.attributes.empty()) {
                        json attrs;
                        for (const auto& [k, v] : eq.attributes) attrs[k] = v;
                        ej["attributes"] = attrs;
                    }
                    eq_arr.push_back(ej);
                }
                cj["equipment"] = eq_arr;

                if (!ch.equipment_tab_names.empty()) {
                    json etn;
                    for (const auto& [tab, name] : ch.equipment_tab_names) {
                        etn[std::to_string(tab)] = name;
                    }
                    cj["equipment_tab_names"] = etn;
                }

                json bt_arr = json::array();
                for (const auto& bt : ch.build_tabs) {
                    json bj;
                    bj["tab"] = bt.tab;
                    bj["is_active"] = bt.is_active;
                    bj["name"] = bt.name;
                    bj["profession"] = bt.profession;

                    json specs = json::array();
                    for (int i = 0; i < 3; i++) {
                        json sj;
                        sj["id"] = bt.specializations[i].spec_id;
                        sj["traits"] = {bt.specializations[i].traits[0],
                                        bt.specializations[i].traits[1],
                                        bt.specializations[i].traits[2]};
                        specs.push_back(sj);
                    }
                    bj["specializations"] = specs;

                    auto skillBarToJson = [](const SkillBar& sb) -> json {
                        json sj;
                        sj["heal"] = sb.heal;
                        sj["utilities"] = {sb.utilities[0], sb.utilities[1], sb.utilities[2]};
                        sj["elite"] = sb.elite;
                        return sj;
                    };
                    bj["skills"] = skillBarToJson(bt.terrestrial_skills);
                    bj["aquatic_skills"] = skillBarToJson(bt.aquatic_skills);
                    if(bt.pets_known)bj["pets"]={bt.pets.terrestrial[0],bt.pets.terrestrial[1],bt.pets.aquatic[0],bt.pets.aquatic[1]};
                    if(bt.legends_known){
                        auto values=json::array();
                        for(int i=0;i<4;++i){
                            const auto& id=i<2?bt.legends.terrestrial[i]:bt.legends.aquatic[i-2];
                            values.push_back(SkillEdit::EncodeCachedLegendSlot(id,(bt.legends_empty_slots&(1u<<i))!=0));
                        }
                        bj["legends"]=std::move(values);
                    }
                    if(bt.weapons_known||!bt.weapons.empty())bj["weapons"]=bt.weapons;

                    bt_arr.push_back(bj);
                }
                cj["build_tabs"] = bt_arr;

                if (!ch.account_name.empty()) {
                    cj["account_name"] = ch.account_name;
                }

                chars_arr.push_back(cj);
            }
            j["characters"] = chars_arr;
        }

        if(incremental && j["characters"].size()!=1)return false;
        if(current&&!current())return false;
        if(!Cache::WriteCharacters(GetDataDirectory(),j,incremental))return false;
        if(current&&!current())return false;
        if(replacement){
            std::lock_guard<std::mutex> lock(s_mutex);
            s_characters=std::move(candidate);s_has_character_data=!s_characters.empty();
            s_last_updated=stamp;++g_characterDataRevision;
        }
        return true;
    }

    bool GW2API::LoadCharacterData() {
        try {
            auto loaded=Cache::ReadCharacters(GetDataDirectory());
            if(!loaded)return false;
            const auto& j=*loaded;

            std::lock_guard<std::mutex> lock(s_mutex);
            if (!j.contains("characters") || !j["characters"].is_array())
                return false;
            std::vector<Character> restored;
            const int64_t loadedAt = j.value("last_updated", (int64_t)0);
            {
                for (const auto& cj : j["characters"]) {
                    Character ch;
                    ch.name = cj.value("name", "");
                    ch.race = cj.value("race", "");
                    ch.gender = cj.value("gender", "");
                    ch.profession = cj.value("profession", "");
                    ch.level = cj.value("level", 0);
                    ch.age = cj.value("age", 0);
                    ch.created = cj.value("created", "");
                    ch.last_modified = cj.value("last_modified", "");
                    ch.data_refreshed = (time_t)cj.value("data_refreshed", (int64_t)0);
                    static constexpr const char* stamps[]={"core_verified","builds_verified","tabs_verified","physical_verified","crafting_verified"};
                    for(size_t i=0;i<ch.scope_stamps.size();++i)ch.scope_stamps[i]=cj.value(stamps[i],int64_t(0));
                    ch.deaths = cj.value("deaths", 0);
                    // Older character caches contain crafting arrays but no
                    // explicit fetched marker. Keep them valid automatically.
                    ch.crafting_cached = cj.value("crafting_cached", cj.contains("crafting"));
                    if (cj.contains("crafting") && cj["crafting"].is_array()) {
                        for (const auto& craft : cj["crafting"]) {
                            ch.crafting.push_back(craft.value("discipline", ""));
                            ch.crafting_levels.push_back(craft.value("rating", 0));
                            ch.crafting_active.push_back(craft.value("active", true));
                        }
                    }
                    ch.active_build_tab = cj.value("active_build_tab", 0);
                    ch.active_equipment_tab = cj.value("active_equipment_tab", 0);

                    if (cj.contains("equipment_tab_names") && cj["equipment_tab_names"].is_object()) {
                        for (auto it = cj["equipment_tab_names"].begin(); it != cj["equipment_tab_names"].end(); ++it) {
                            ch.equipment_tab_names[std::stoi(it.key())] = it.value().get<std::string>();
                        }
                    }

                    if (cj.contains("equipment") && cj["equipment"].is_array()) {
                        for (const auto& ej : cj["equipment"]) {
                            EquipmentItem eq;
                            eq.id = ej.value("id", (uint32_t)0);
                            eq.slot = ej.value("slot", "");
                            eq.skin = ej.value("skin", (uint32_t)0);
                            eq.tab = ej.value("tab", 0);
                            eq.binding_known=ej.contains("binding");
                            eq.bound_to_known=ej.contains("bound_to");
                            eq.binding=ej.value("binding",std::string());
                            eq.bound_to=ej.value("bound_to",std::string());
                            eq.charges=ej.value("charges",int64_t(-1));
                            eq.physical_supplement=ej.value("physical_supplement",false);
                            if (ej.contains("upgrades")) {
                                for (const auto& u : ej["upgrades"])
                                    eq.upgrades.push_back(u.get<uint32_t>());
                            }
                            if (ej.contains("infusions")) {
                                for (const auto& inf : ej["infusions"])
                                    eq.infusions.push_back(inf.get<uint32_t>());
                            }
                            if (ej.contains("dyes")) {
                                for (const auto& d : ej["dyes"])
                                    eq.dyes.push_back(d.get<int>());
                            }
                            eq.stat_id = ej.value("stat_id", (uint32_t)0);
                            if (ej.contains("attributes") && ej["attributes"].is_object()) {
                                for (auto it = ej["attributes"].begin(); it != ej["attributes"].end(); ++it) {
                                    eq.attributes[it.key()] = it.value().get<int>();
                                }
                            }
                            ch.equipment.push_back(eq);
                        }
                    }

                    if (cj.contains("build_tabs") && cj["build_tabs"].is_array()) {
                        for (const auto& bj : cj["build_tabs"]) {
                            BuildTemplate bt;
                            bt.tab = bj.value("tab", 0);
                            bt.is_active = bj.value("is_active", false);
                            bt.name = bj.value("name", "");
                            bt.profession = bj.value("profession", "");

                            if (bj.contains("specializations") && bj["specializations"].is_array()) {
                                int idx = 0;
                                for (const auto& sj : bj["specializations"]) {
                                    if (idx >= 3) break;
                                    bt.specializations[idx].spec_id = sj.value("id", (uint32_t)0);
                                    if (sj.contains("traits") && sj["traits"].is_array()) {
                                        int ti = 0;
                                        for (const auto& t : sj["traits"]) {
                                            if (ti >= 3) break;
                                            bt.specializations[idx].traits[ti] = t.get<int>();
                                            ti++;
                                        }
                                    }
                                    idx++;
                                }
                            }

                            auto parseSkillBarJson = [](const json& sj) -> SkillBar {
                                SkillBar sb;
                                sb.heal = sj.value("heal", (uint32_t)0);
                                if (sj.contains("utilities") && sj["utilities"].is_array()) {
                                    int i = 0;
                                    for (const auto& u : sj["utilities"]) {
                                        if (i >= 3) break;
                                        sb.utilities[i] = u.get<uint32_t>();
                                        i++;
                                    }
                                }
                                sb.elite = sj.value("elite", (uint32_t)0);
                                return sb;
                            };

                            if (bj.contains("skills"))
                                bt.terrestrial_skills = parseSkillBarJson(bj["skills"]);
                            if (bj.contains("aquatic_skills"))
                                bt.aquatic_skills = parseSkillBarJson(bj["aquatic_skills"]);

                            if(bj.contains("pets")&&bj["pets"].is_array()) {
                                bt.pets_known=true;
                                for(size_t i=0;i<4&&i<bj["pets"].size();++i){
                                    const auto slot=SkillEdit::JsonDisplaySlot(bj["pets"][i]);
                                    if(i<2)bt.pets.terrestrial[i]=slot.id;else bt.pets.aquatic[i-2]=slot.id;
                                }
                            }
                            if(bj.contains("legends")&&bj["legends"].is_array()) {
                                bt.legends_known=true;
                                for(size_t i=0;i<4&&i<bj["legends"].size();++i){
                                    const auto slot=SkillEdit::ReadRetrievedLegendSlot(bj["legends"][i],true);
                                    auto& id=i<2?bt.legends.terrestrial[i]:bt.legends.aquatic[i-2];
                                    id=slot.identifier;
                                    if(slot.explicitlyEmpty)bt.legends_empty_slots|=static_cast<uint8_t>(1u<<i);
                                }
                            }
                            if(bj.contains("weapons")&&bj["weapons"].is_array()) {
                                bt.weapons_known=true;bt.weapons=bj["weapons"].get<std::vector<uint32_t>>();
                            }
                            ch.build_tabs.push_back(bt);
                        }
                    }

                    ch.account_name = cj.value("account_name", "");

                    if (!ch.name.empty()) restored.push_back(std::move(ch));
                }
            }

            // Do not mutate the previous working cache until the entire file
            // parses successfully. Also reconstruct account ownership before
            // H&S sends a fresh accounts response.
            s_characters = std::move(restored);
            s_has_character_data = !s_characters.empty();
            s_last_updated = loadedAt;
            g_characterDataRevision.fetch_add(1);
            return true;
        } catch (...) {
            return false;
        }
    }

    // =========================================================================
    // Build Library
    // =========================================================================

    static const char* GameModeToStr(GameMode m) {
        switch (m) {
            case GameMode::PvE:     return "PvE";
            case GameMode::WvW:     return "WvW";
            case GameMode::PvP:     return "PvP";
            case GameMode::Raid:    return "Raid";
            case GameMode::Fractal: return "Fractal";
            default:                return "Other";
        }
    }

    static GameMode StrToGameMode(const std::string& s) {
        if (s == "PvE")     return GameMode::PvE;
        if (s == "WvW")     return GameMode::WvW;
        if (s == "PvP")     return GameMode::PvP;
        if (s == "Raid")    return GameMode::Raid;
        if (s == "Fractal") return GameMode::Fractal;
        return GameMode::Other;
    }

    const std::vector<SavedBuild>& GW2API::GetSavedBuilds() {
        return s_saved_builds;
    }

    static json SerializeSavedBuild(const SavedBuild& b);
    static bool DeserializeSavedBuild(const json& j,SavedBuild& b);
    static std::string LookupComponentDisplayName(const std::string&,uint32_t);

    int GW2API::AddSavedBuild(SavedBuild build,const std::string& setId,const std::string& newSetName,const std::set<std::string>& kinds) {
        int position=-1;
        const bool ok=CommitComposableEdit([&](Composable::Document& doc,std::string& error){
            if(build.id.empty()) {
                const auto prefix=std::to_string(std::time(nullptr))+"_";
                unsigned n=static_cast<unsigned>(doc.loadouts.size());
                do {build.id=prefix+std::to_string(n++);}while(Composable::FindLoadout(doc,build.id));
            }
            if(Composable::FindLoadout(doc,build.id))return false;
            if(!build.created)build.created=std::time(nullptr);
            position=static_cast<int>(doc.loadouts.size());
            for(int i=position-1;i>=0;--i)if(Composable::ProfessionOf(doc,doc.loadouts[i])==build.profession){position=i+1;break;}
            if(!NativeLibrary::PutLoadout(doc,SerializeSavedBuild(build),error,LookupComponentDisplayName,GW2API::QualifiedEliteId))return false;
            if(!setId.empty()) {
                const auto matches=NativeLibrary::ExactEquipmentSets(doc,SerializeSavedBuild(build));
                if(std::none_of(matches.begin(),matches.end(),[&](const auto& m){return m.id==setId;}))
                    return Composable::Fail(error,"Selected equipment set no longer matches the capture.");
                if(!NativeLibrary::ApplyEquipmentSet(doc,build.id,setId,error))return false;
            } else if(!newSetName.empty()) {
                std::string id="equipment-set:"+build.id;
                for(unsigned n=1;Composable::FindEquipmentSet(doc,id);++n)id="equipment-set:"+build.id+":"+std::to_string(n);
                if(!NativeLibrary::SaveSetFromLoadout(doc,build.id,id,newSetName,error,kinds))return false;
            }
            auto item=std::move(doc.loadouts.back());doc.loadouts.pop_back();
            doc.loadouts.insert(doc.loadouts.begin()+position,std::move(item));
            return true;
        });
        return ok?position:-1;
    }
    bool GW2API::RemoveSavedBuild(const std::string& id,uint64_t expectedRevision) {
        return CommitComposableEdit([&](Composable::Document& doc,std::string& error){if(expectedRevision&&expectedRevision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed; review again.");return Composable::RemoveLoadout(doc,id,error);});
    }
    bool GW2API::RenameSavedLoadout(const std::string& id,const std::string& name,uint64_t expectedRevision){
        return CommitComposableEdit([&](Composable::Document& doc,std::string& error){
            if(expectedRevision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed; review again.");
            return Composable::RenameLoadout(doc,id,name,error);
        });
    }
    bool GW2API::DuplicateSavedLoadout(const std::string& id,const std::string& name,uint64_t expectedRevision,std::string* savedId){
        std::string newId;
        const bool ok=CommitComposableEdit([&](Composable::Document& doc,std::string& error){
            if(expectedRevision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed; review again.");
            const auto now=std::time(nullptr);
            const auto prefix=std::to_string(now)+"_copy_";
            unsigned n=0;do{newId=prefix+std::to_string(n++);}while(Composable::FindLoadout(doc,newId));
            return Composable::DuplicateLoadout(doc,id,newId,name,static_cast<int64_t>(now),error);
        });
        if(ok&&savedId)*savedId=newId;
        return ok;
    }
    bool GW2API::UpdateSavedBuild(const std::string& id,const std::string& name,const std::string& notes) {
        return CommitComposableEdit([&](Composable::Document& doc,std::string&){
            auto* l=Composable::FindLoadout(doc,id);if(!l)return false;
            l->metadata["name"]=name;l->metadata["notes"]=notes;return true;
        });
    }

    std::string GW2API::EncodeSavedBuildToChatLink(const SavedBuild& b) {
        if(b.profession=="Revenant"&&SkillEdit::UnresolvedStanceEnvironments(b.rev_stance_source))return {};
        if((b.profession=="Ranger"&&(!SkillEdit::CompanionPairsRepresentable(b.CompanionSlots(false))||b.CompanionPayload(false).size()>4))||
           (b.profession=="Revenant"&&(!SkillEdit::CompanionPairsRepresentable(b.CompanionSlots(true))||b.CompanionPayload(true).size()>4)))return {};
        auto inactive=b.inactive_rev_skills;
        auto inactiveContext=b.rev_inactive_context;
        if(b.profession=="Revenant"&&SkillEdit::HasManualSecondStance(b.rev_stance_source)){
            auto stance=SkillEdit::StancePayload(SerializeSavedBuild(b));
            for(size_t env=0;env<2;++env)if(stance.contains(SkillEdit::StanceBarKey(env,1))&&
                !SkillEdit::HasSkillSelection(SkillEdit::JsonDisplayBar(stance.value(SkillEdit::StanceBarKey(env,0),json::object())))&&
                !SkillEdit::HasPaletteBarEvidence(SkillEdit::ReadPaletteEvidence(stance),env!=0))return {};
            if(!SkillEdit::ProjectManualSecondStancePalettes(stance,b.specializations[2].spec_id,
                ResolveEditableRevenantPalette,[](uint32_t id){return id<=255?uint32_t(PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(id))):id;},
                ResolveRevenantSkillPalette,inactive,inactiveContext))return {};
        }
        const auto link=ProjectDerivedBuildLink(b,
            [](uint32_t specId,int tier,int traitId)->std::optional<int>{
                if(!traitId)return 0;
                // Imported unresolved trait placeholders store wire choices.
                if(traitId<0)return traitId>=-3?std::optional<int>(-traitId):std::nullopt;
                const auto si=GetSpecInfo(specId);
                if(si&&si->major_traits.size()>=9)
                    for(int r=0;r<3;++r)
                        if(si->major_traits[tier*3+r]==static_cast<uint32_t>(traitId))return r+1;
                return std::nullopt;
            },
            [&](uint32_t id,int env,int slot,const DecodedBuildLink& decoded)->std::optional<uint32_t>{
                if(b.profession=="Revenant")return ProjectRevenantPalette(b.rev_active_palettes,id,env,slot,decoded,
                    [&](uint32_t skill){return ResolveContextualRevenantSkillPalette(skill,WireLegendPaletteContext(decoded,env),env,slot);});
                if(!id)return 0u;
                const auto value=GetPaletteIdFromSkill(b.profession,id);
                return value?std::optional<uint32_t>(value):std::nullopt;
            },
            [&](int i)->std::optional<uint32_t>{return b.legend_codes[i];},
            inactive,inactiveContext);
        return link?ChatLink::EncodeBuild(*link):std::string{};
    }

    std::vector<uint32_t> GW2API::GetProfessionSpecIds(const std::string& profession) {
        std::lock_guard<std::mutex> lock(s_mutex);
        auto it = s_profession_cache.find(profession);
        return it != s_profession_cache.end() ? it->second->specialization_ids
                                              : std::vector<uint32_t>{};
    }

    std::vector<uint32_t> GW2API::GetProfessionSkillIds(const std::string& profession) {
        std::lock_guard<std::mutex> lock(s_mutex);
        std::vector<uint32_t> out;
        auto it = s_palette_to_skill.find(profession);
        if (it == s_palette_to_skill.end()) return out;
        out.reserve(it->second.size());
        if(profession=="Revenant")for(const auto& pair:s_revenant_palette_pairs)out.push_back(pair.second);
        else for (const auto& kv : it->second) out.push_back(kv.second);
        std::sort(out.begin(), out.end());
        out.erase(std::unique(out.begin(), out.end()), out.end());
        return out;
    }

    std::vector<PetInfo> GW2API::GetPets() {
        auto catalog=PublicCatalog::Get();std::vector<PetInfo> out;
        for(const auto& p:catalog->pets)out.push_back({p.id,p.name,p.icon});
        return out;
    }

    void GW2API::FetchPetsAsync() {
        PublicCatalog::RefreshPets(GetDataDirectory(),false,PublicCatalog::Get()->pets.empty());
    }

    uint32_t GW2API::GetLegendSwapSkill(uint8_t code) {
        auto catalog=PublicCatalog::Get();
        if(const auto* legend=PublicCatalog::FindLegend(catalog->legends,code))return legend->swap;
        return 0;
    }

    void GW2API::FetchLegendsAsync() {
        PublicCatalog::RefreshLegends(GetDataDirectory(),false,PublicCatalog::Get()->legends.empty());
    }



    SavedBuild GW2API::CreateBlankBuild(const std::string& profession, GameMode mode) {
        SavedBuild b;
        b.profession = profession;
        b.game_mode = mode;
        b.game_modes = {mode};
        b.name = profession + " Build";
        b.created = time(nullptr);
        return b;
    }

    bool GW2API::ReplaceSavedBuildDefinition(const std::string& id,const SavedBuild& def) {
        SavedBuild draft=def;draft.id=id;return SaveEditedLoadout(draft);
    }
    bool GW2API::SetSavedBuildGameMode(const std::string& id,GameMode mode) {
        return SetSavedBuildGameModes(id,{mode});
    }
    bool GW2API::SetSavedBuildGameModes(const std::string& id,const std::vector<GameMode>& modes) {
        if(modes.empty())return false;
        return CommitComposableEdit([&](Composable::Document& doc,std::string&){
            auto* l=Composable::FindLoadout(doc,id);if(!l)return false;
            json values=json::array();
            for(auto mode:modes)if(std::find(values.begin(),values.end(),json(GameModeToStr(mode)))==values.end())values.push_back(GameModeToStr(mode));
            l->metadata["game_modes"]=values;l->metadata["game_mode"]=values.front();return true;
        });
    }
    bool GW2API::ReorderSavedBuild(int fromIdx,int toIdx) {
        return CommitComposableEdit([&](Composable::Document& doc,std::string&){
            int n=static_cast<int>(doc.loadouts.size());
            if(fromIdx<0||fromIdx>=n||toIdx<0||toIdx>n)return false;
            auto item=std::move(doc.loadouts[fromIdx]);doc.loadouts.erase(doc.loadouts.begin()+fromIdx);
            doc.loadouts.insert(doc.loadouts.begin()+(fromIdx<toIdx?toIdx-1:toIdx),std::move(item));return true;
        });
    }
    struct OrderedLoadout {std::string id,profession;};
    static bool ReorderGraph(Composable::Document& doc,const std::function<bool(std::vector<OrderedLoadout>&)>& operation) {
        std::vector<OrderedLoadout> order;
        for(const auto& l:doc.loadouts)order.push_back({l.id,Composable::ProfessionOf(doc,l)});
        if(!operation(order))return false;
        std::vector<Composable::Loadout> next;
        for(const auto& l:order)next.push_back(*Composable::FindLoadout(doc,l.id));
        doc.loadouts=std::move(next);return true;
    }
    bool GW2API::ReorderSavedBuildGroup(const std::string& from,const std::string& to,bool after) {
        return CommitComposableEdit([&](Composable::Document& doc,std::string&){return ReorderGraph(doc,[&](auto& order){return BuildGroupOrder::MoveGroup(order,from,to,after);});});
    }
    bool GW2API::ReorderSavedBuildInGroup(const std::string& from,const std::string& to,bool after) {
        return CommitComposableEdit([&](Composable::Document& doc,std::string&){return ReorderGraph(doc,[&](auto& order){return BuildGroupOrder::MoveWithinGroup(order,from,to,after);});});
    }

    // Serialize a single SavedBuild to JSON. Used by SaveBuildLibrary and
    // ExportBuildLibraryToFile so the on-disk format stays in lockstep.
    static json SerializeSavedBuild(const SavedBuild& b) {
        json bj;
        bj["id"] = b.id;
        bj["name"] = b.name;
        if (!b.source_character.empty()) bj["source_character"] = b.source_character;
        if(b.source_identity&&b.source_identity->Valid())
            bj["source_identity"]=CharacterIdentity::EncodeProvenance(*b.source_identity);
        if (!b.source_url.empty()) bj["source_url"] = b.source_url;
        bj["chat_link"] = b.chat_link;
        if (!b.ae2_code.empty()) bj["ae2_code"] = b.ae2_code;
        if (!b.original_chat_link.empty()) bj["original_chat_link"]=b.original_chat_link;
        if (!b.original_ae2_code.empty()) bj["original_ae2_code"]=b.original_ae2_code;
        bj["profession"] = b.profession;
        bj["game_mode"] = GameModeToStr(b.game_mode); // Legacy compatibility
        bj["game_modes"] = json::array();
        for (auto mode : (b.game_modes.empty() ? std::vector<GameMode>{b.game_mode} : b.game_modes))
            bj["game_modes"].push_back(GameModeToStr(mode));
        bj["notes"] = b.notes;
        if (!b.import_warning.empty()) bj["import_warning"] = b.import_warning;
        bj["created"] = (int64_t)b.created;

        json specs = json::array();
        for (int i = 0; i < 3; i++) {
            json sj;
            sj["id"] = b.specializations[i].spec_id;
            sj["traits"] = {b.specializations[i].traits[0],
                            b.specializations[i].traits[1],
                            b.specializations[i].traits[2]};
            specs.push_back(sj);
        }
        bj["specializations"] = specs;

        auto skillBarToJson = [](const SkillBar& sb) -> json {
            json sj;
            sj["heal"] = sb.heal;
            sj["utilities"] = {sb.utilities[0], sb.utilities[1], sb.utilities[2]};
            sj["elite"] = sb.elite;
            return sj;
        };
        bj["skills"] = skillBarToJson(b.terrestrial_skills);
        bj["aquatic_skills"] = skillBarToJson(b.aquatic_skills);

        const std::array<uint32_t,4> pets={b.pets.terrestrial[0],b.pets.terrestrial[1],b.pets.aquatic[0],b.pets.aquatic[1]};
        const std::array<uint32_t,4> legends={b.legend_codes[0],b.legend_codes[1],b.legend_codes[2],b.legend_codes[3]};
        if(b.pets_recorded||b.pets_source_slots.is_array()||Composable::HasCompanionSelection(pets))bj["pets"]=b.CompanionPayload(false);
        if(b.legends_recorded||b.legends_source_slots.is_array()||Composable::HasCompanionSelection(legends))bj["legend_codes"]=b.CompanionPayload(true);
        if(b.inactive_rev_skills)bj["inactive_rev_skills"]=*b.inactive_rev_skills;
        if(b.rev_inactive_context)bj["rev_inactive_context"]=*b.rev_inactive_context;
        if(b.rev_active_palettes)bj["rev_active_palettes"]=*b.rev_active_palettes;
        if(b.profession=="Revenant"&&b.rev_stance_source.is_object()){
            // Overlay exact raw evidence for omitted/trailing fields while
            // retaining deliberate typed utility edits in the current bar.
            for(const auto* key:{"skills","aquatic_skills"}){
                if(!b.rev_stance_source.contains(key)){
                    if(!SkillEdit::HasSkillSelection(SkillEdit::JsonDisplayBar(bj.at(key))))bj.erase(key);
                    continue;
                }
                const auto& raw=b.rev_stance_source.at(key);
                if(!raw.is_object())continue;
                bj[key]=NativeLibrary::OverlayRecordedStanceBar(raw,bj.at(key));
            }
            for(const auto* key:{"rev_stance_archive","rev_unresolved","rev_second_skills","rev_second_aquatic_skills"})
                if(b.rev_stance_source.contains(key))bj[key]=b.rev_stance_source.at(key);
        }
        if (!b.weapons.empty()) bj["weapons"] = b.weapons;

        if (!b.gear.empty()) {
            json gearJ = json::object();
            for (const auto& [slot, gs] : b.gear) {
                json gsj;
                if (gs.item_id != 0) gsj["item_id"] = gs.item_id;
                if (gs.infusion_snapshot) gsj["infusion_snapshot"] = true;
                if (!gs.infusion_ids.empty()) gsj["infusion_ids"] = gs.infusion_ids;
                if (!gs.infusion_attributes.empty())
                    gsj["infusion_attributes"] = gs.infusion_attributes;
                gsj["stat_id"] = gs.stat_id;
                gsj["stat_name"] = gs.stat_name;
                if (!gs.rune.empty()) gsj["rune"] = gs.rune;
                if (gs.rune_id != 0) gsj["rune_id"] = gs.rune_id;
                if (!gs.sigil.empty()) gsj["sigil"] = gs.sigil;
                if (gs.sigil_id != 0) gsj["sigil_id"] = gs.sigil_id;
                if (!gs.sigil2.empty()) gsj["sigil2"] = gs.sigil2;
                if (gs.sigil2_id != 0) gsj["sigil2_id"] = gs.sigil2_id;
                if (!gs.infusion.empty()) gsj["infusion"] = gs.infusion;
                if (!gs.weapon_type.empty()) gsj["weapon_type"] = gs.weapon_type;
                gearJ[slot] = gsj;
            }
            bj["gear"] = gearJ;
        }
        if (!b.infusion_totals.empty()) {
            json requirements = json::array();
            for (const auto& inf : b.infusion_totals)
                requirements.push_back({{"item_id", inf.item_id}, {"count", inf.count},
                                        {"attribute", inf.attribute}});
            bj["infusion_totals"] = requirements;
        }
        if (b.infusion_summary_present) {
            bj["infusion_summary_present"] = true;
            bj["infusion_ar_total"] = b.infusion_ar_total;
            bj["infusion_stat_totals"] = b.infusion_stat_totals;
        }
        if (!b.rune_name.empty()) bj["rune_name"] = b.rune_name;
        if (b.rune_id != 0) bj["rune_id"] = b.rune_id;
        if (!b.relic_name.empty()) bj["relic_name"] = b.relic_name;
        if (b.relic_id != 0) bj["relic_id"] = b.relic_id;
        return bj;
    }

    nlohmann::json GW2API::EditorBuildSnapshot(const SavedBuild& draft) {
        auto snapshot=SerializeSavedBuild(draft);
        // Codes are derived from editable fields, not separate user edits.
        snapshot.erase("chat_link");snapshot.erase("ae2_code");
        return snapshot;
    }

    static std::string LookupComponentDisplayName(const std::string& category, uint32_t id) {
        if (category == "spec" || category == "spec_class") {
            if (const auto info = GW2API::GetSpecInfo(id)) {
                if(category=="spec")return info->name;
                if(!info->profession.empty()&&!info->name.empty())
                    return info->profession+(info->elite?":elite":":core");
            }
        } else if (category == "skill") {
            if (const auto info = GW2API::GetSkillInfo(id)) return info->name;
        } else if(category=="pet"){
            const auto catalog=PublicCatalog::Get();
            if(const auto* pet=PublicCatalog::FindPet(catalog->pets,id))return pet->name;
        } else if(category=="legend"){
            const auto catalog=PublicCatalog::Get();
            if(const auto* legend=PublicCatalog::FindLegend(catalog->legends,id))return legend->name;
        } else if (category == "stat") {
            if (const auto info = GW2API::GetItemStatInfo(id)) return info->name;
        } else {
            if (const auto info = GW2API::GetItemInfo(id)) return info->name;
        }
        return {};
    }

    // Parse one build entry. Returns false if the entry is missing required fields.
    static bool DeserializeSavedBuild(const json& bj, SavedBuild& b) {
        if (!bj.is_object()) return false;
        b.id = bj.value("id", "");
        b.name = bj.value("name", "");
        b.source_character = bj.value("source_character", "");
        b.source_identity.reset();
        if(bj.contains("source_identity")){
            b.source_identity=CharacterIdentity::DecodeProvenance(bj.at("source_identity"));
            if(!b.source_identity)return false;
        }
        b.source_url = bj.value("source_url", "");
        b.chat_link = bj.value("chat_link", "");
        b.ae2_code = bj.value("ae2_code", "");
        b.original_chat_link=bj.value("original_chat_link",std::string());
        b.original_ae2_code=bj.value("original_ae2_code",std::string());
        b.profession = bj.value("profession", "");
        b.game_mode = StrToGameMode(bj.value("game_mode", "PvE"));
        if (bj.contains("game_modes") && bj["game_modes"].is_array()) {
            for (const auto& entry : bj["game_modes"]) {
                if (!entry.is_string()) continue;
                auto mode = StrToGameMode(entry.get<std::string>());
                if (std::find(b.game_modes.begin(), b.game_modes.end(), mode) == b.game_modes.end())
                    b.game_modes.push_back(mode);
            }
        }
        if (b.game_modes.empty()) b.game_modes.push_back(b.game_mode);
        b.game_mode = b.game_modes.front();
        b.notes = bj.value("notes", "");
        b.import_warning = bj.value("import_warning", "");
        b.created = bj.value("created", (int64_t)0);

        if (bj.contains("specializations") && bj["specializations"].is_array()) {
            int idx = 0;
            for (const auto& sj : bj["specializations"]) {
                if (idx >= 3) break;
                b.specializations[idx].spec_id = sj.value("id", (uint32_t)0);
                if (sj.contains("traits") && sj["traits"].is_array()) {
                    int ti = 0;
                    for (const auto& t : sj["traits"]) {
                        if (ti >= 3) break;
                        b.specializations[idx].traits[ti] = t.get<int>();
                        ti++;
                    }
                }
                idx++;
            }
        }

        auto parseSkillBarJson = [](const json& sj) -> SkillBar {
            SkillBar sb;
            sb.heal = sj.value("heal", (uint32_t)0);
            if (sj.contains("utilities") && sj["utilities"].is_array()) {
                int i = 0;
                for (const auto& u : sj["utilities"]) {
                    if (i >= 3) break;
                    sb.utilities[i] = u.is_null()?0:u.get<uint32_t>();
                    i++;
                }
            }
            sb.elite = sj.value("elite", (uint32_t)0);
            return sb;
        };

        if (bj.contains("skills"))
            b.terrestrial_skills = parseSkillBarJson(bj["skills"]);
        if (bj.contains("aquatic_skills"))
            b.aquatic_skills = parseSkillBarJson(bj["aquatic_skills"]);

        b.pets_recorded=bj.contains("pets")&&bj["pets"].is_array();
        b.legends_recorded=bj.contains("legend_codes")&&bj["legend_codes"].is_array();
        b.pets_source_slots=bj.value("pets",json());
        b.legends_source_slots=bj.value("legend_codes",json());
        const auto pets=Composable::ProjectCompanionSlots(b.pets_source_slots,UINT32_MAX);
        const auto legends=Composable::ProjectCompanionSlots(b.legends_source_slots,UINT8_MAX);
        for(size_t i=0;i<4;++i){
            if(i<2)b.pets.terrestrial[i]=pets[i];else b.pets.aquatic[i-2]=pets[i];
            b.legend_codes[i]=static_cast<uint8_t>(legends[i]);
        }
        b.rev_active_palettes=SkillEdit::ReadPaletteEvidence(bj);
        // An anomalous extension is preserved in the native graph,
        // but cannot become a typed protocol value by truncation.
        b.inactive_rev_skills=SkillEdit::ReadInactivePalettes(bj);
        b.rev_inactive_context=SkillEdit::ReadInactiveLegendContext(bj);
        if(b.profession=="Revenant")b.rev_stance_source=SkillEdit::StancePayload(bj);
        if (bj.contains("weapons") && bj["weapons"].is_array()) {
            for (const auto& w : bj["weapons"])
                b.weapons.push_back(w.get<uint32_t>());
        }

        if (bj.contains("gear") && bj["gear"].is_object()) {
            for (auto it = bj["gear"].begin(); it != bj["gear"].end(); ++it) {
                BuildGearSlot gs;
                gs.slot = it.key();
                gs.item_id = it.value().value("item_id", (uint32_t)0);
                gs.infusion_snapshot = it.value().value("infusion_snapshot", false);
                if (it.value().contains("infusion_ids") && it.value()["infusion_ids"].is_array()) {
                    for (const auto& infusion : it.value()["infusion_ids"]) {
                        uint32_t id=0;
                        if(Composable::ReadItemId(infusion,id))gs.infusion_ids.push_back(id);
                        else return false; // Never silently drop a slot or shift its attributes.
                    }
                }
                if (it.value().contains("infusion_attributes") &&
                    it.value()["infusion_attributes"].is_array()) {
                    for (const auto& attr : it.value()["infusion_attributes"])
                        gs.infusion_attributes.push_back(attr.is_string() ? attr.get<std::string>() : "");
                    // Never trust mismatched lengths in hand-edited or older JSON.
                    // Attribute-only requirements are valid; pad the shorter array, never truncate.
                    const auto positions=std::max(gs.infusion_ids.size(),gs.infusion_attributes.size());
                    gs.infusion_ids.resize(positions);gs.infusion_attributes.resize(positions);
                }
                gs.stat_id = it.value().value("stat_id", (uint32_t)0);
                gs.stat_name = it.value().value("stat_name", "");
                gs.rune = it.value().value("rune", "");
                gs.rune_id = it.value().value("rune_id", (uint32_t)0);
                gs.sigil = it.value().value("sigil", "");
                gs.sigil_id = it.value().value("sigil_id", (uint32_t)0);
                gs.sigil2 = it.value().value("sigil2", "");
                gs.sigil2_id = it.value().value("sigil2_id", (uint32_t)0);
                gs.infusion = it.value().value("infusion", "");
                gs.weapon_type = it.value().value("weapon_type", "");
                b.gear[gs.slot] = gs;
            }
        }
        if (bj.contains("infusion_totals") && bj["infusion_totals"].is_array()) {
            for (const auto& inf : bj["infusion_totals"]) {
                if (!inf.is_object()) continue;
                BuildInfusionTotal requirement;
                requirement.item_id = inf.value("item_id", (uint32_t)0);
                requirement.count = inf.value("count", 0);
                requirement.attribute = inf.value("attribute", "");
                if ((requirement.item_id != 0 || !requirement.attribute.empty()) && requirement.count > 0 && requirement.count <= 25)
                    b.infusion_totals.push_back(std::move(requirement));
            }
        }
        b.infusion_summary_present = bj.value("infusion_summary_present", false);
        if (b.infusion_summary_present) {
            b.infusion_ar_total = std::max(0, bj.value("infusion_ar_total", 0));
            if (bj.contains("infusion_stat_totals") && bj["infusion_stat_totals"].is_object()) {
                for (auto it = bj["infusion_stat_totals"].begin();
                     it != bj["infusion_stat_totals"].end(); ++it)
                    if (it.value().is_number_integer())
                        b.infusion_stat_totals[it.key()] = std::max(0, it.value().get<int>());
            }
        }
        b.rune_name = bj.value("rune_name", "");
        b.rune_id = bj.value("rune_id", (uint32_t)0);
        b.relic_name = bj.value("relic_name", "");
        b.relic_id = bj.value("relic_id", (uint32_t)0);
        return true;
    }

    bool GW2API::LoadBuildLibrary() {
        std::lock_guard<std::mutex> persist(g_loadoutPersistenceMutex);
        NativeLibrary::Snapshot state;
        std::string error;
        auto& store=NativeLibrary::RuntimeStore();
        if(!store.Open(GetDataDirectory(),error)||!store.Read(state,error)) {
            if(s_api){s_api->Log(LOGL_WARNING,"AlterEgo",error.c_str());s_api->GUI_SendAlert(error.c_str());}
            return false;
        }
        auto loaded=std::move(state.loadouts);

        json legacy;
        if (!Composable::ToLegacy(loaded, legacy, error)) return false;
        std::vector<SavedBuild> parsed;
        try {
            for (const auto& entry : legacy.at("builds")) {
                SavedBuild saved;
                if (!DeserializeSavedBuild(entry, saved))
                    return false; // Do not silently discard incomplete entries.
                parsed.push_back(std::move(saved));
            }
        } catch (...) { return false; }
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            s_saved_builds = std::move(parsed);
            g_loadoutDocument = std::move(loaded);
            g_loadoutDocumentLoaded = true;
            g_buildLibraryRevision.fetch_add(1);
        }
        return true;
    }

    static std::optional<uint32_t> CachedSkillEliteRequirement(const std::string& profession,uint32_t id){
        const auto skill=GW2API::GetSkillInfo(id);
        if(!skill||std::find(skill->professions.begin(),skill->professions.end(),profession)==skill->professions.end())
            return std::nullopt;
        if(skill->specialization){
            const auto spec=GW2API::GetSpecInfo(skill->specialization);
            if(!spec||!spec->elite||spec->profession!=profession)return std::nullopt;
        }
        return skill->specialization;
    }

    static SkillEdit::ContextVerdict CachedOrdinarySkillAdmission(const std::string& profession,const char* role,
        std::optional<uint32_t> elite,bool aquatic,uint32_t id){
        const auto info=GW2API::GetSkillInfo(id);
        return info?SkillEdit::OrdinarySkillContextVerdict(profession,role,elite,aquatic,id,
            info->type,info->professions,info->specialization,info->no_underwater):SkillEdit::ContextVerdict::Unknown;
    }
    // Apply native commands atomically; publish only after the durable commit.
    bool GW2API::CommitComposableEdit(
        const std::function<bool(Composable::Document&, std::string&)>& edit,bool validateSkillEdit,
        const json* sourceEvidence,std::string* editError,const Composable::StagedRevenantReference* stagedStances) {
        std::lock_guard<std::mutex> persist(g_loadoutPersistenceMutex);
        NativeLibrary::Snapshot snapshot;
        std::string error;
        // The caller owns the synchronous error output; it is never stored
        // globally or shared across transactions.
        struct ErrorOutput{std::string& error;std::string* output;~ErrorOutput(){if(output)*output=error;}} report{error,editError};
        auto& store=NativeLibrary::RuntimeStore();
        if(!store.Read(snapshot,error))return false;
        auto& before=snapshot.loadouts;
        Composable::Document next=before;
        if (!edit(next, error) || !Composable::Validate(next, error))
            return false;
        if(validateSkillEdit){
            const auto group=next.components.find("skills");
            if(group!=next.components.end())for(const auto& part:group->second){
                const auto* prior=Composable::Find(before,"skills",part.id);
                if(prior&&prior->data==part.data)continue;
                const auto elite=Composable::StoredSkillsElite(part.data);
                const auto profession=Composable::StoredSkillsProfession(part.data);
                if(!elite||profession.empty())return Composable::Fail(error,"Skills profession or specialization ownership is unresolved.");
                if(*elite){
                    const auto spec=GW2API::GetSpecInfo(*elite);
                    if(!spec||!spec->elite||spec->profession!=profession)return Composable::Fail(error,"Skills specialization metadata is incompatible or unavailable.");
                }
            }
        }
        if(validateSkillEdit&&!Composable::ValidateEditedSkillsOwnership(before,next,GW2API::QualifiedEliteId,error)){
            if(s_api)s_api->Log(LOGL_WARNING,"AlterEgo",error.c_str());
            return false;
        }
        // A private recorded provider refresh may retain unknown exact
        // physical slots, not newly known-incompatible ordinary choices.
        if((validateSkillEdit||sourceEvidence)&&!Composable::ValidateEditedOrdinarySkills(before,next,GW2API::QualifiedEliteId,
            CachedOrdinarySkillAdmission,error,sourceEvidence)){
            if(s_api)s_api->Log(LOGL_WARNING,"AlterEgo",error.c_str());
            return false;
        }
        if(validateSkillEdit&&!Composable::ValidateEditedRevenantWithStagedReference(before,next,
            stagedStances?*stagedStances:Composable::StagedRevenantReference{},GW2API::RevenantEliteContext,
            [](uint32_t id){return id<=255?uint32_t(PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(id))):id;},error,
            GW2API::ResolveEditableRevenantPalette,GW2API::ResolveRevenantSkillPalette)){
            if(s_api)s_api->Log(LOGL_WARNING,"AlterEgo",error.c_str());
            return false;
        }
        // Already an explicit library transaction: name-only metadata changes
        // share its revision, durable commit and publication. No new SQL/HTTP
        // is triggered by ordinary rendering.
        Composable::RepairSkillsProfessions(next,GW2API::CachedSkillProfessions);
        Composable::RepairSkillsSpecializations(next,GW2API::QualifiedEliteId,CachedSkillEliteRequirement);
        Composable::RefreshEditedAutomaticNames(before,next,LookupComponentDisplayName);
        Composable::RepairPendingNames(next,LookupComponentDisplayName);
        Composable::RepairAutomaticBaseBuildNames(next,LookupComponentDisplayName);
        if(!Composable::ValidateNoNewInfusionConflicts(before,next,error)){
            if(s_api)s_api->Log(LOGL_WARNING,"AlterEgo",error.c_str());
            return false;
        }

        // The game chat link is derived from specialization/skill selection.
        // AE2 embeds both skills and gear; invalidate it whenever a component
        // changes, instead of leaving an authoritative-looking stale code.
        std::set<std::string> affected;
        for (auto& loadout : next.loadouts) {
            auto* previous = Composable::FindLoadout(before, loadout.id);
            if (!previous) { affected.insert(loadout.id); continue; }
            bool changed = false, buildChanged = false;
            const auto oldRefs=Composable::EffectiveRefs(before,*previous);
            const auto newRefs=Composable::EffectiveRefs(next,loadout);
            for (const auto& kind : Composable::Kinds()) {
                auto oldRef = oldRefs.find(kind);
                auto newRef = newRefs.find(kind);
                if(oldRef==oldRefs.end()&&newRef==newRefs.end())continue;
                if (oldRef == oldRefs.end() || newRef == newRefs.end()) {
                    changed = true;
                    if(!Composable::IsEquipmentKind(kind))buildChanged=true;
                    continue;
                }
                const auto* oldPart = Composable::Find(before, kind, oldRef->second);
                const auto* newPart = Composable::Find(next, kind, newRef->second);
                // Reassignment/copy of an identical component does not
                // invalidate cached codes or require palette re-encoding.
                // Only a semantic payload change does.
                if (!oldPart || !newPart || (!NativeLibrary::ExactContent(oldPart->data,newPart->data)&&
                    (kind!="skills"||!NativeLibrary::ExactContent(Composable::SkillSelectionPayload(oldPart->data),
                                                                 Composable::SkillSelectionPayload(newPart->data))))) {
                    changed = true;
                    if (!Composable::IsEquipmentKind(kind)) buildChanged = true;
                }
            }
            if(previous->equipment_set_id!=loadout.equipment_set_id||previous->fashion_id!=loadout.fashion_id||oldRefs!=newRefs)affected.insert(loadout.id);
            if (changed) loadout.metadata.erase("ae2_code");
            if (changed || !NativeLibrary::ExactContent(previous->metadata,loadout.metadata)) affected.insert(loadout.id);
            if (buildChanged) {
                json recomposed;
                if (!Composable::Resolve(next, loadout, recomposed, error)) return false;
                SavedBuild saved;
                if (!DeserializeSavedBuild(recomposed, saved)) return false;
                const auto link = GW2API::EncodeSavedBuildToChatLink(saved);
                if (link.empty()) loadout.metadata.erase("chat_link");
                else loadout.metadata["chat_link"] = link;
            }
        }
        std::map<std::string,SavedBuild> cached;
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            for(const auto& b:s_saved_builds)cached.emplace(b.id,b);
        }
        std::vector<SavedBuild> projected;projected.reserve(next.loadouts.size());
        try {
            for(const auto& l:next.loadouts) {
                auto existing=cached.find(l.id);
                if(!affected.count(l.id)&&existing!=cached.end()) {
                    projected.push_back(std::move(existing->second));continue;
                }
                json entry;SavedBuild record;
                if(!Composable::Resolve(next,l,entry,error)||!DeserializeSavedBuild(entry,record))return false;
                projected.push_back(std::move(record));
            }
        } catch(...) {return false;}
        auto proposed=snapshot;proposed.loadouts=next;
        if (!store.Commit(snapshot,std::move(proposed),error)) {
            if(s_api)s_api->Log(LOGL_WARNING,"AlterEgo",error.c_str());
            return false;
        }

        {
            std::lock_guard<std::mutex> lock(GW2API::s_mutex);
            GW2API::s_saved_builds = std::move(projected);
            g_loadoutDocument = std::move(next);
            g_loadoutDocumentLoaded = true;
            g_buildLibraryRevision.fetch_add(1);
        }
        return true;
    }

    bool GW2API::SaveEditedLoadout(const SavedBuild& draft, uint64_t expectedRevision) {
        return CommitComposableEdit([&](Composable::Document& doc,std::string& error){
            if(expectedRevision && expectedRevision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed while editing.");
            auto* l=Composable::FindLoadout(doc,draft.id);json raw;SavedBuild old;
            if(!l||!Composable::Resolve(doc,*l,raw,error)||!DeserializeSavedBuild(raw,old))return false;
            return NativeLibrary::PutLoadout(doc,NativeLibrary::PatchDraft(raw,SerializeSavedBuild(old),SerializeSavedBuild(draft)),error,LookupComponentDisplayName,GW2API::QualifiedEliteId);
        },true);
    }

    bool GW2API::RebaseLoadoutDraft(SavedBuild& draft,const std::string& oldSet,const std::string& oldFashion,
        const std::map<std::string,std::string>& oldRefs,const std::string& newSet,const std::string& newFashion,
        const std::map<std::string,std::string>& newRefs,uint64_t revision,std::string& error,
        const std::map<std::string,std::string>& oldInherited,const std::map<std::string,std::string>& newInherited,
        unsigned* clearedSkills,SkillEdit::DraftSkillPruning* automaticPruning){
        if(clearedSkills)*clearedSkills=0;
        auto pruning=automaticPruning?*automaticPruning:SkillEdit::DraftSkillPruning{};
        json snapshot;Composable::Document doc;
        if(revision!=GetBuildLibraryRevision()||!GetComposableLoadouts(snapshot)||
           revision!=GetBuildLibraryRevision()||!Composable::FromJson(snapshot,doc,error))
            return Composable::Fail(error,"Library changed or could not be loaded.");
        const auto originalGraph=doc;
        if(!NativeLibrary::SaveParentReferenceDraft(doc,draft.id,oldSet,oldFashion,oldRefs,oldInherited,{},error))return false;
        auto* l=Composable::FindLoadout(doc,draft.id);
        json before;SavedBuild baseline;
        if(!l||!Composable::Resolve(doc,*l,before,error)||!DeserializeSavedBuild(before,baseline))return false;
        const auto previousRefs=Composable::EffectiveRefs(doc,*l);
        auto edited=NativeLibrary::PatchDraft(before,SerializeSavedBuild(baseline),SerializeSavedBuild(draft));
        doc=originalGraph;
        if(!NativeLibrary::SaveParentReferenceDraft(doc,draft.id,newSet,newFashion,newRefs,newInherited,{},error))return false;
        l=Composable::FindLoadout(doc,draft.id);
        json replacement;if(!l||!Composable::Resolve(doc,*l,replacement,error))return false;
        const auto afterRefs=Composable::EffectiveRefs(doc,*l);
        const auto oldParts=Composable::Split(before),editedParts=Composable::Split(edited);
        for(const auto& [kind,data]:editedParts){
            const auto old=previousRefs.find(kind),now=afterRefs.find(kind);
            const auto oldId=old==previousRefs.end()?std::string{}:old->second;
            const auto newId=now==afterRefs.end()?std::string{}:now->second;
            if(oldId!=newId&&!NativeLibrary::ExactContent(oldParts.at(kind),data)){
                if(kind=="legends"&&draft.profession=="Revenant"){
                    const auto sourceSpecs=draft.staged_stance_selection?
                        draft.staged_stance_selection->specs:SkillEdit::ContextSpecializations(oldParts.at("base_build"));
                    if(NativeLibrary::DiscardAutomaticStanceReplacement(edited,before,sourceSpecs,GW2API::RevenantEliteContext,
                        [](uint32_t id){return id<=255?uint32_t(PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(id))):id;}))
                        continue;
                }
                if(kind=="skills"){
                    // Use actual transient slot-removal evidence, not a
                    // reconstruction from the final elite. Preserve raw
                    // extensions in the comparison just as for manual edits.
                    auto pruned=baseline;
                    pruning.ApplyToBaseline(pruned.terrestrial_skills,false);
                    pruning.ApplyToBaseline(pruned.aquatic_skills,true);
                    const auto prunedParts=Composable::Split(NativeLibrary::PatchDraft(before,
                        SerializeSavedBuild(baseline),SerializeSavedBuild(pruned)));
                    if(NativeLibrary::ExactContent(Composable::SkillSelectionPayload(prunedParts.at(kind)),
                        Composable::SkillSelectionPayload(data))){
                        // Discard only the automatic clearing diff so that
                        // it cannot overwrite the newly selected skill bar.
                        for(const auto& [field,owner]:Composable::RootOwnership()){
                            if(owner!="skills")continue;
                            if(before.contains(field))edited[field]=before.at(field);
                            else edited.erase(field);
                        }
                        continue;
                    }
                }
                return Composable::Fail(error,"Cannot replace "+kind+" while it has unsaved content edits. Undo those edits or save first.");
            }
        }
        SavedBuild rebased;
        if(!DeserializeSavedBuild(NativeLibrary::PatchDraft(replacement,before,edited),rebased))
            return Composable::Fail(error,"Selected components cannot be projected.");
        const auto previous=QualifiedEliteId(draft.profession,{draft.specializations[0].spec_id,
            draft.specializations[1].spec_id,draft.specializations[2].spec_id});
        const bool baseChanged=previousRefs.at("base_build")!=afterRefs.at("base_build");
        // Explicit reference replacement rechecks the resulting bar, even if
        // the elite identity did not change or Skills was selected in tandem.
        const auto selectionKind=draft.profession=="Revenant"?"legends":"skills";
        const bool skillsChanged=previousRefs.at(selectionKind)!=afterRefs.at(selectionKind);
        if(skillsChanged)pruning={};
        if(rebased.profession=="Revenant"){
            // A reference rebase materializes a new projection, so carry the
            // editor-only selection context explicitly. Capture it only
            // after the new reference is qualified against the durable graph.
            rebased.staged_stance_selection=draft.staged_stance_selection;
            if(skillsChanged){
                SkillEdit::StanceReferenceContext selected{afterRefs.at("base_build"),afterRefs.at("legends"),
                    {rebased.specializations[0].spec_id,rebased.specializations[1].spec_id,rebased.specializations[2].spec_id}};
                const auto* owner=Composable::FindLoadout(originalGraph,draft.id);
                const auto* original=owner?Composable::DirectComponent(originalGraph,*owner,"legends"):nullptr;
                if(!original)return Composable::Fail(error,"Original Stances reference is unavailable.");
                Composable::StagedRevenantReference source{draft.id,selected.base,selected.stances,selected.specs};
                Composable::Document qualified;
                if(!Composable::QualifyStagedRevenantReference(originalGraph,source,qualified,GW2API::RevenantEliteContext,
                    [](uint32_t id){return id<=255?uint32_t(PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(id))):id;},error,
                    GW2API::ResolveEditableRevenantPalette,GW2API::ResolveRevenantSkillPalette))return false;
                if(original->id==selected.stances)rebased.staged_stance_selection.reset();
                else rebased.staged_stance_selection=std::move(selected);
            }
        }
        if(rebased.profession=="Revenant"&&baseChanged&&!skillsChanged&&
           !ReconcileDraftStanceSpecialization(rebased,draft.specializations[2].spec_id))
            return Composable::Fail(error,"The new Base Build stance context could not be qualified.");
        const auto cleared=ReconcileDraftSkillSpecialization(rebased,previous,baseChanged||skillsChanged,&pruning);
        if(clearedSkills)*clearedSkills=cleared;
        if(automaticPruning)*automaticPruning=pruning;
        draft=std::move(rebased);return true;
    }

    std::optional<std::string> GW2API::QualifiedEliteContext(const std::string& profession,const std::array<uint32_t,3>& specs){
        if(!ProfessionMetadata::Code(profession))return std::nullopt;
        return SkillEdit::ResolveEliteContext(specs,[&](uint32_t id)->SkillEdit::EliteContext{
            const auto spec=GetSpecInfo(id);
            if(!spec||spec->profession!=profession||spec->name.empty())return std::nullopt;
            return spec->elite?spec->name:std::string{};
        });
    }
    std::optional<uint32_t> GW2API::QualifiedEliteId(const std::string& profession,const std::array<uint32_t,3>& specs){
        const auto context=QualifiedEliteContext(profession,specs);
        if(!context)return std::nullopt;
        return context->empty()?0u:specs[2];
    }
    bool GW2API::TransitionDraftStances(SavedBuild& draft,const json& pairs,uint32_t previousThird){
        if(draft.profession!="Revenant"||!RevenantEliteContext({draft.specializations[0].spec_id,
            draft.specializations[1].spec_id,draft.specializations[2].spec_id}))return false;
        auto raw=SerializeSavedBuild(draft);
        auto stance=SkillEdit::StancePayload(raw);
        // A missing raw source bar is not an explicit empty configuration.
        if(draft.rev_stance_source.is_object())for(const auto* key:{"skills","aquatic_skills"})
            if(!draft.rev_stance_source.contains(key)&&!SkillEdit::HasSkillSelection(SkillEdit::JsonDisplayBar(stance.value(key,json::object()))))stance.erase(key);
        if(!SkillEdit::TransitionStanceContext(stance,pairs,previousThird,draft.specializations[2].spec_id))return false;
        SkillEdit::ApplyStancePayload(draft,stance);
        return true;
    }
    bool GW2API::ReconcileDraftStanceSpecialization(SavedBuild& draft,uint32_t previousThird){
        if(draft.profession!="Revenant")return false;
        if(previousThird==draft.specializations[2].spec_id)return true;
        const auto elite=RevenantEliteContext({draft.specializations[0].spec_id,draft.specializations[1].spec_id,draft.specializations[2].spec_id});
        const auto pairs=SkillEdit::ReconcileStanceChoices(draft.CompanionPayload(true),elite,
            [](uint32_t id){return id<=255?uint32_t(PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(id))):id;});
        // A fresh empty Base Build needs no historical context. Its first
        // specialization selections must be editable in any order.
        if(!Composable::HasContextualStanceConfiguration(SkillEdit::StancePayload(SerializeSavedBuild(draft)))){
            if(pairs!=draft.CompanionPayload(true)){
                const auto slots=SkillEdit::JsonCompanionSlots(pairs,255);
                for(size_t i=0;i<4;++i)draft.legend_codes[i]=static_cast<uint8_t>(slots.values[i]);
                draft.legends_source_slots=pairs;draft.legends_recorded=true;
            }
            return true;
        }
        if(!elite)return false;
        return TransitionDraftStances(draft,pairs,previousThird);
    }
    unsigned GW2API::ReconcileDraftSkillSpecialization(SavedBuild& draft,std::optional<uint32_t> previous,bool explicitReferenceChange,
        SkillEdit::DraftSkillPruning* automaticPruning){
        if(draft.profession=="Revenant")return 0; // retain exact legend/palette evidence
        const auto next=QualifiedEliteId(draft.profession,{draft.specializations[0].spec_id,
            draft.specializations[1].spec_id,draft.specializations[2].spec_id});
        auto requirement=[&](uint32_t id){return CachedSkillEliteRequirement(draft.profession,id);};
        auto reconcile=[&](auto& bar,bool aquatic){
            const auto old=SkillEdit::DisplayBar(bar);
            const auto cleared=SkillEdit::ClearIncompatibleEliteSkills(bar,previous,next,requirement,explicitReferenceChange,
                automaticPruning?&automaticPruning->pending[aquatic?1:0]:nullptr);
            if(cleared&&automaticPruning)automaticPruning->RecordAutomatic(aquatic,old,SkillEdit::DisplayBar(bar));
            return cleared;
        };
        return reconcile(draft.terrestrial_skills,false)+reconcile(draft.aquatic_skills,true);
    }
    unsigned GW2API::ResolvePendingDraftSkillPruning(SavedBuild& draft,SkillEdit::DraftSkillPruning& automaticPruning){
        if(draft.profession=="Revenant"||!automaticPruning.HasPending())return 0;
        const auto next=QualifiedEliteId(draft.profession,{draft.specializations[0].spec_id,
            draft.specializations[1].spec_id,draft.specializations[2].spec_id});
        auto requirement=[&](uint32_t id){return CachedSkillEliteRequirement(draft.profession,id);};
        auto reconcile=[&](auto& bar,bool aquatic){
            const auto old=SkillEdit::DisplayBar(bar);
            const auto cleared=SkillEdit::ResolvePendingEliteSkills(bar,next,requirement,automaticPruning.pending[aquatic?1:0]);
            if(cleared)automaticPruning.RecordAutomatic(aquatic,old,SkillEdit::DisplayBar(bar));
            return cleared;
        };
        return reconcile(draft.terrestrial_skills,false)+reconcile(draft.aquatic_skills,true);
    }
    std::optional<std::string> GW2API::RevenantEliteContext(const std::array<uint32_t,3>& specs){
        return QualifiedEliteContext("Revenant",specs);
    }
    std::vector<std::string> GW2API::RevenantContextWarnings(const json& raw){
        if(!raw.is_object()||raw.value("profession",std::string())!="Revenant")return {};
        const auto specs=SkillEdit::ContextSpecializations(raw);
        const auto context=RevenantEliteContext(specs);
        const auto elite=context?std::optional<uint32_t>(context->empty()?0:specs[2]):std::nullopt;
        auto warnings=SkillEdit::RevenantContextWarnings(raw,context,elite,
            [](uint32_t id){return id<=255?uint32_t(PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(id))):id;},
            [](uint32_t id)->std::optional<uint32_t>{
                const auto skill=GetSkillInfo(id);
                if(!skill||!skill->specialization)return std::nullopt;
                const auto spec=GetSpecInfo(skill->specialization);
                if(!spec||!spec->elite||spec->profession!="Revenant")return std::nullopt;
                return spec->id;
            },
            [](uint32_t id)->std::optional<bool>{const auto skill=GetSkillInfo(id);return skill?skill->no_underwater:std::nullopt;});
        const auto unresolved=SkillEdit::UnresolvedStanceEnvironments(raw);
        for(size_t env=0;env<2;++env)if(unresolved&(1u<<env))
            warnings.push_back(std::string(env?"Aquatic":"Terrestrial")+" stance configuration unresolved; previous source context retained.");
        return warnings;
    }
    bool GW2API::ReviewUnifiedLoadout(const SavedBuild& draft,const std::string& setId,const std::string& fashionId,
        const std::map<std::string,std::string>& refs,uint64_t revision,json& review,std::string& error,bool includeAll,
        const std::map<std::string,std::string>& inherited,json* reviewedSkillPlan){
        if(reviewedSkillPlan)reviewedSkillPlan->clear();
        json snapshot;Composable::Document doc;
        review=json::array();
        if(revision!=GetBuildLibraryRevision()||!GetComposableLoadouts(snapshot)||
           revision!=GetBuildLibraryRevision()||!Composable::FromJson(snapshot,doc,error))
            return Composable::Fail(error,"Library changed or could not be loaded.");
        const auto* original=Composable::FindLoadout(doc,draft.id);
        if(GetInfusionMode(draft)==InfusionMode::Conflict&&original&&
            Composable::InfusionReferenceMode(doc,Composable::EffectiveRefs(doc,*original))!=InfusionMode::Conflict)
            return Composable::Fail(error,"Resolve the mixed infusion requirements in the Loadout draft before saving.");
        if(!inherited.empty()){
            const auto* set=Composable::FindEquipmentSet(doc,setId);
            if(!set)return Composable::Fail(error,"Linked Equipment Set no longer exists.");
            const auto owners=Composable::EquipmentSetUsers(doc,setId).size();
            for(const auto& [kind,id]:inherited){
                const auto old=set->refs.find(kind);
                const auto* prior=old==set->refs.end()?nullptr:Composable::Find(doc,kind,old->second);
                const auto* selected=Composable::Find(doc,kind,id);
                if(!prior||!selected)return Composable::Fail(error,"Inherited reference no longer exists.");
                json affected=json::array();
                for(const auto& owner:doc.loadouts)if(owner.equipment_set_id==setId&&owner.id!=draft.id)
                    affected.push_back(owner.metadata.value("name",owner.id));
                review.push_back({{"kind",kind},{"name",prior->name+" -> "+selected->name},
                    {"reference",true},{"shared",owners+(original&&original->equipment_set_id!=setId?1:0)>1},
                    {"owners",1},{"loadouts",owners+(original&&original->equipment_set_id!=setId?1:0)},
                    {"set_users",owners},{"affected",affected}});
            }
        }
        const bool baseReferenceChanged=original&&refs.count("base_build")&&original->refs.at("base_build")!=refs.at("base_build");
        const auto source=Composable::StagedRevenantSource(doc,draft.id,refs,draft.staged_stance_selection);
        Composable::Document qualified;
        if(!source.owner.empty()){
            if(!Composable::QualifyStagedRevenantReference(doc,source,qualified,GW2API::RevenantEliteContext,
                [](uint32_t id){return id<=255?uint32_t(PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(id))):id;},error,
                GW2API::ResolveEditableRevenantPalette,GW2API::ResolveRevenantSkillPalette))return false;
        }
        if(!NativeLibrary::SaveParentReferenceDraft(doc,draft.id,setId,fashionId,refs,inherited,{},error))return false;
        const auto* l=Composable::FindLoadout(doc,draft.id);
        json raw;SavedBuild baseline;
        if(!l||!Composable::Resolve(doc,*l,raw,error)||!DeserializeSavedBuild(raw,baseline))return false;
        const auto edited=NativeLibrary::PatchDraft(raw,SerializeSavedBuild(baseline),SerializeSavedBuild(draft));
        const auto changes=NativeLibrary::UnifiedChanges(doc,*l,raw,edited,GW2API::QualifiedEliteId,baseReferenceChanged);
        const auto skillPlan=NativeLibrary::UnifiedSkillReviewPlan(doc,changes,edited,GW2API::RevenantContextWarnings,
            GW2API::RevenantEliteContext,[](uint32_t id){return id<=255?uint32_t(PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(id))):id;},GW2API::ResolveEditableRevenantPalette,GW2API::ResolveRevenantSkillPalette,
            source.owner.empty()?nullptr:&qualified,source.Token());
        if(skillPlan.is_null())return Composable::Fail(error,"Could not review the affected skill contexts.");
        if(reviewedSkillPlan)*reviewedSkillPlan=skillPlan;
        const auto& warnings=skillPlan.at("warnings");
        if(!warnings.empty())review.push_back({{"kind","revenant_context"},{"warnings",warnings}});
        for(const auto& change:changes){
            if(inherited.count(change.kind))return Composable::Fail(error,"Save the selected "+change.kind+" reference before editing its contents.");
            const bool shared=!change.oldId.empty()&&(change.owners>1||change.loadouts>1||change.setUsers>1);
            const auto* oldPart=Composable::Find(doc,change.kind,change.oldId);
            const bool privateOnly=change.kind=="skills"&&oldPart&&
                Composable::StoredSkillsElite(oldPart->data)!=Composable::StoredSkillsElite(change.data);
            if(!includeAll&&!shared&&change.matches.empty()&&!privateOnly)continue;
            std::string reuse;
            if(!change.matches.empty())reuse=change.matches.front().name;
            json row={{"kind",change.kind},{"name",change.name},{"shared",shared},
                {"owners",change.owners},{"loadouts",change.loadouts},{"set_users",change.setUsers},{"reuse",reuse},{"private_only",privateOnly}};
            if(change.kind=="base_build")for(const auto& planRow:skillPlan.at("changes"))
                if(planRow.value("kind",std::string())==change.kind&&!planRow.value("stance_error",std::string()).empty())
                    row["shared_blocked"]=planRow.at("stance_error");
            if(shared){
                json affected=json::array();
                for(const auto& id:Composable::EffectiveComponentUsers(doc,change.kind,change.oldId)){
                    if(id==draft.id)continue;
                    const auto* owner=Composable::FindLoadout(doc,id);
                    if(!owner)continue;
                    auto label=owner->metadata.value("name",id);
                    if(Composable::IsRevenantContextKind(change.kind)){
                        for(const auto& planRow:skillPlan.at("changes")){
                            if(planRow.value("kind",std::string())!=change.kind)continue;
                            const auto& ownerWarnings=planRow.at("owner_warnings");
                            if(ownerWarnings.contains(id))for(const auto& issue:ownerWarnings.at(id))
                                label+="; "+issue.get<std::string>();
                        }
                    }
                    affected.push_back(label);
                }
                row["affected"]=std::move(affected);
            }
            review.push_back(std::move(row));
        }
        return true;
    }

    bool GW2API::SaveUnifiedLoadout(const SavedBuild& draft,const std::string& setId,const std::string& fashionId,
        const std::map<std::string,std::string>& refs,const std::set<std::string>& sharedKinds,uint64_t revision,
        const std::map<std::string,std::string>& inherited,const std::set<std::string>& sharedReferences,
        const json& recordedSource,const std::map<std::string,std::string>& recordedSourceRefs,std::string* editError,
        const json* reviewedSkillPlan){
        const auto draftSnapshot=EditorBuildSnapshot(draft);
        const bool recordedEvidence=NativeLibrary::RecordedSourceSkillContextUnchanged(
            recordedSource,draftSnapshot,recordedSourceRefs,refs,sharedKinds);
        const bool retainedSourceSlots=NativeLibrary::RecordedSourceContextUnchanged(
            recordedSource,draftSnapshot,recordedSourceRefs,refs,sharedKinds)&&draft.profession!="Revenant";
        Composable::StagedRevenantReference stagedStances;
        return CommitComposableEdit([&](Composable::Document& doc,std::string& error){
            if(revision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed while editing.");
            const auto* original=Composable::FindLoadout(doc,draft.id);
            const bool baseReferenceChanged=original&&refs.count("base_build")&&original->refs.at("base_build")!=refs.at("base_build");
            stagedStances=Composable::StagedRevenantSource(doc,draft.id,refs,draft.staged_stance_selection);
            Composable::Document qualified;
            if(!stagedStances.owner.empty()&&!Composable::QualifyStagedRevenantReference(doc,stagedStances,qualified,GW2API::RevenantEliteContext,
                [](uint32_t id){return id<=255?uint32_t(PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(id))):id;},error,
                GW2API::ResolveEditableRevenantPalette,GW2API::ResolveRevenantSkillPalette))return false;
            if(!NativeLibrary::SaveParentReferenceDraft(doc,draft.id,setId,fashionId,refs,inherited,sharedReferences,error))return false;
            auto* l=Composable::FindLoadout(doc,draft.id);
            json raw;SavedBuild baseline;
            if(!l||!Composable::Resolve(doc,*l,raw,error)||!DeserializeSavedBuild(raw,baseline))return false;
            const auto edited=NativeLibrary::PatchDraft(raw,SerializeSavedBuild(baseline),SerializeSavedBuild(draft));
            for(const auto& change:NativeLibrary::UnifiedChanges(doc,*l,raw,edited,GW2API::QualifiedEliteId,baseReferenceChanged))
                if(inherited.count(change.kind))return Composable::Fail(error,"Save the selected "+change.kind+" reference before editing its contents.");
            return NativeLibrary::PutUnifiedLoadout(doc,edited,sharedKinds,error,LookupComponentDisplayName,GW2API::QualifiedEliteId,baseReferenceChanged,reviewedSkillPlan,GW2API::RevenantContextWarnings,
                GW2API::RevenantEliteContext,[](uint32_t id){return id<=255?uint32_t(PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(id))):id;},GW2API::ResolveEditableRevenantPalette,GW2API::ResolveRevenantSkillPalette,
                stagedStances.owner.empty()?nullptr:&qualified,stagedStances.Token());
        },!recordedEvidence,retainedSourceSlots?&recordedSource:nullptr,editError,&stagedStances);
    }

    bool GW2API::GetComposableLoadouts(nlohmann::json& snapshot) {
        std::lock_guard<std::mutex> lock(s_mutex);
        if (!g_loadoutDocumentLoaded) return false;
        snapshot = Composable::ToJson(g_loadoutDocument);
        return true;
    }

    bool GW2API::AssignLoadoutComponent(const std::string& loadoutId,
                                        const std::string& kind,
                                        const std::string& componentId) {
        return CommitComposableEdit([&](Composable::Document& doc, std::string& error) {
            return Composable::Assign(doc, loadoutId, kind, componentId, error);
        },true);
    }

    bool GW2API::CopyLoadoutComponent(const std::string& loadoutId,
                                      const std::string& kind,
                                      const std::string& newComponentName) {
        return CommitComposableEdit([&](Composable::Document& doc, std::string& error) {
            static std::atomic<uint64_t> counter{0};
            const std::string prefix = kind + ":" + loadoutId + ":copy:";
            const std::string id = prefix + std::to_string(std::time(nullptr)) +
                ":" + std::to_string(counter.fetch_add(1));
            return Composable::CopyForLoadout(doc, loadoutId, kind, id,
                                               newComponentName, error);
        });
    }

    bool GW2API::CopyEditedLoadoutComponent(const std::string& loadoutId,
                                            const std::string& kind,
                                            const std::string& sourceComponentId,
                                            const std::string& name,
                                            const nlohmann::json& data,uint64_t expectedRevision,Composable::NameOrigin nameOrigin,const json* reviewedBaseStances) {
        return CommitComposableEdit([&](Composable::Document& doc, std::string& error) {
            if(expectedRevision&&expectedRevision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed while editing.");
            if(!Composable::ValidNameOrigin(nameOrigin))return false;
            json stancePlan=json::array();
            if(kind=="base_build"&&!NativeLibrary::ReviewedBaseStanceTransitions(doc,sourceComponentId,data,loadoutId,
                GW2API::RevenantEliteContext,[](uint32_t id){return id<=255?uint32_t(PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(id))):id;},reviewedBaseStances,stancePlan,error))return false;
            static std::atomic<uint64_t> counter{0};
            std::string id;
            do {
                id = kind + ":" + loadoutId + ":private:" +
                    std::to_string(std::time(nullptr)) + ":" +
                    std::to_string(counter.fetch_add(1));
            } while (Composable::Find(doc, kind, id));
            if(!Composable::CopyEditedForLoadout(doc,loadoutId,kind,id,name,data,error,sourceComponentId))return false;
            auto* part=Composable::Find(doc,kind,id);part->nameOrigin=nameOrigin;
            if(Composable::IsAutomaticName(nameOrigin))Composable::ApplyGeneratedName(doc,kind,*part,LookupComponentDisplayName);
            return NativeLibrary::ApplyBaseStanceTransitions(doc,stancePlan,error,LookupComponentDisplayName);
        },true);
    }

    bool GW2API::ReuseEditedLoadoutComponent(const std::string& loadoutId,
        const std::string& kind,const std::string& sourceId,
        const std::string& candidateId,const nlohmann::json& draft,
        uint64_t expectedRevision,const json* reviewedBaseStances) {
        return CommitComposableEdit([&](Composable::Document& doc,std::string& error) {
            if(expectedRevision!=g_buildLibraryRevision.load())
                return Composable::Fail(error,"Library changed since reuse was selected.");
            json stancePlan=json::array();
            if(kind=="base_build"&&!NativeLibrary::ReviewedBaseStanceTransitions(doc,sourceId,draft,loadoutId,
                GW2API::RevenantEliteContext,[](uint32_t id){return id<=255?uint32_t(PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(id))):id;},reviewedBaseStances,stancePlan,error))return false;
            if(!NativeLibrary::ReuseEditedForLoadout(doc,loadoutId,kind,sourceId,
                candidateId,draft,error,GW2API::QualifiedEliteId))return false;
            return NativeLibrary::ApplyBaseStanceTransitions(doc,stancePlan,error,LookupComponentDisplayName);
        },true);
    }

    bool GW2API::EditSharedLoadoutComponent(const std::string& kind,
                                             const std::string& componentId,
                                             const nlohmann::json& data) {
        return CommitComposableEdit([&](Composable::Document& doc, std::string& error) {
            return Composable::UpdateShared(doc, kind, componentId, data, error);
        },true);
    }

    bool GW2API::EditAndRenameLoadoutComponent(const std::string& kind,
                                               const std::string& componentId,
                                               const std::string& name,
                                               const nlohmann::json& data,uint64_t expectedRevision,Composable::NameOrigin nameOrigin,const json* reviewedBaseStances) {
        return CommitComposableEdit([&](Composable::Document& doc, std::string& error) {
            if(expectedRevision&&expectedRevision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed while editing.");
            json stancePlan=json::array();
            if(kind=="base_build"&&!NativeLibrary::ReviewedBaseStanceTransitions(doc,componentId,data,{},
                GW2API::RevenantEliteContext,[](uint32_t id){return id<=255?uint32_t(PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(id))):id;},reviewedBaseStances,stancePlan,error))return false;
            const auto* previous=Composable::Find(doc,kind,componentId);
            if(!previous||!Composable::ValidNameOrigin(nameOrigin))return false;
            auto target=*previous;target.name=name;target.data=data;target.nameOrigin=nameOrigin;
            if(Composable::IsAutomaticName(nameOrigin)&&
                (previous->name!=name||previous->nameOrigin!=nameOrigin||!NativeLibrary::ExactContent(previous->data,data)))
                Composable::ApplyGeneratedName(doc,kind,target,LookupComponentDisplayName);
            if(!Composable::UpdateSharedNamed(doc,kind,componentId,target.name,data,error))return false;
            Composable::Find(doc,kind,componentId)->nameOrigin=target.nameOrigin;
            return NativeLibrary::ApplyBaseStanceTransitions(doc,stancePlan,error,LookupComponentDisplayName);
        },true);
    }

    bool GW2API::SetLoadoutFashion(const std::string& loadoutId,
                                   const std::string& fashionId) {
        return CommitComposableEdit([&](Composable::Document& doc, std::string& error) {
            return Composable::LinkFashion(doc, loadoutId, fashionId, error);
        });
    }


    bool GW2API::ConsolidateLoadoutComponent(const std::string& kind,const std::string& source,const std::string& survivor,uint64_t expectedRevision) {
        return CommitComposableEdit([&](Composable::Document& doc,std::string& error){
            if(expectedRevision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed since confirmation.");
            return NativeLibrary::ConsolidateExact(doc,kind,source,survivor,error,GW2API::QualifiedEliteId,
                GW2API::RevenantEliteContext,[](uint32_t id){return id<=255?uint32_t(PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(id))):id;});
        },true);
    }

    bool GW2API::CreateLoadoutComponent(const std::string& kind,
                                         const std::string& name,
                                         const nlohmann::json& data,
                                         std::string* savedId, bool reuseExact, const std::string& profession,
                                         Composable::NameOrigin nameOrigin,bool generateName,bool validateSkillEdit,
                                         const json& captureContext) {
        if (Composable::ComponentNameKey(name).empty() || !data.is_object() || !Composable::IsKind(kind)||!Composable::ValidNameOrigin(nameOrigin))
            return false;
        std::string resultId;
        const bool ok = CommitComposableEdit([&](Composable::Document& doc, std::string& error) {
            if(kind=="skills"&&Composable::StoredSkillsProfession(data)=="Revenant")
                return Composable::Fail(error,"Revenant uses Stances, not ordinary Skills.");
            if(kind=="skills"&&validateSkillEdit&&!Composable::StoredSkillsElite(data))
                return Composable::Fail(error,"Choose a Skills specialization.");
            if(reuseExact)for(const auto& match:NativeLibrary::EditIndex(doc).Matches(kind,data,profession,true)){
                if(kind=="skills"&&!captureContext.empty()){
                    const auto* candidate=Composable::Find(doc,kind,match.id);
                    if(!candidate||!Composable::CurrentSkillsReuseAllowed(doc,*candidate,captureContext,
                        captureContext.value("legend_codes",json::array()),GW2API::QualifiedEliteId))continue;
                }
                if(kind=="legends"&&Composable::HasContextualStanceConfiguration(data)){
                    const auto* candidate=Composable::Find(doc,kind,match.id);
                    if(captureContext.empty()||!candidate||!Composable::CurrentStancesReuseAllowed(doc,*candidate,captureContext))continue;
                }
                resultId=match.id;return true;
            }
            static std::atomic<uint64_t> counter{0};
            std::string id;
            do {
                id = kind + ":created:" + std::to_string(std::time(nullptr)) +
                     ":" + std::to_string(counter.fetch_add(1));
            } while (Composable::Find(doc, kind, id));
            Composable::Component part{id,Composable::UniqueComponentName(doc,kind,name),data,nameOrigin};
            if(generateName&&Composable::IsAutomaticName(nameOrigin))Composable::ApplyGeneratedName(doc,kind,part,LookupComponentDisplayName);
            doc.components[kind].push_back(std::move(part));
            resultId = id;
            return Composable::Validate(doc, error);
        },validateSkillEdit);
        if (ok && savedId) *savedId = resultId;
        return ok;
    }

    bool GW2API::DuplicateLoadoutComponent(const std::string& kind,
                                            const std::string& componentId,
                                            const std::string& name,std::string* savedId,uint64_t expectedRevision) {
        if (!Composable::IsKind(kind) || Composable::ComponentNameKey(name).empty()) return false;
        std::string resultId;
        const bool ok=CommitComposableEdit([&](Composable::Document& doc, std::string& error) {
            if(expectedRevision&&expectedRevision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed; review again.");
            const auto* original = Composable::Find(doc, kind, componentId);
            if (!original) return Composable::Fail(error, "Component not found.");
            Composable::Component copy = *original;
            static std::atomic<uint64_t> counter{0};
            do {
                copy.id = kind + ":copy:" + std::to_string(std::time(nullptr)) +
                          ":" + std::to_string(counter.fetch_add(1));
            } while (Composable::Find(doc, kind, copy.id));
            copy.name = Composable::UniqueComponentName(doc, kind, name);
            copy.nameOrigin=Composable::NameOrigin::Manual;
            resultId=copy.id;
            doc.components[kind].push_back(std::move(copy));
            return true;
        });
        if(ok&&savedId)*savedId=resultId;
        return ok;
    }

    bool GW2API::RenameLoadoutComponent(const std::string& kind,
                                         const std::string& componentId,
                                         const std::string& name,uint64_t expectedRevision,Composable::NameOrigin nameOrigin) {
        if (!Composable::IsKind(kind) || name.empty()||!Composable::ValidNameOrigin(nameOrigin)) return false;
        return CommitComposableEdit([&](Composable::Document& doc, std::string& error) {
            if(expectedRevision&&expectedRevision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed; review again.");
            auto* component = Composable::Find(doc, kind, componentId);
            if (!component) return Composable::Fail(error, "Component not found.");
            if(Composable::IsAutomaticName(nameOrigin)){
                Composable::ApplyGeneratedName(doc,kind,*component,LookupComponentDisplayName);
                return true;
            }
            if (Composable::ComponentNameKey(name).empty() ||
                (Composable::ComponentNameKey(name) != Composable::ComponentNameKey(component->name) &&
                 !Composable::ComponentNameAvailable(doc, kind, name, componentId)))
                return Composable::Fail(error, "A component with this name already exists.");
            component->name = name;
            component->nameOrigin=nameOrigin;
            return true;
        });
    }

    bool GW2API::DeleteUnusedLoadoutComponent(const std::string& kind,
                                               const std::string& componentId,uint64_t expectedRevision) {
        return CommitComposableEdit([&](Composable::Document& doc, std::string& error) {
            if(expectedRevision&&expectedRevision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed; review again.");
            return Composable::RemoveUnreferenced(doc, kind, componentId, error);
        });
    }


    std::string GW2API::SuggestLibraryComponentName(const std::string& kind,
                                                      const nlohmann::json& data,bool requestMissing) {
        if(!requestMissing)return Composable::SuggestComponentName(kind,data,LookupComponentDisplayName);
        std::vector<uint32_t> specs,skills,items;
        auto name=Composable::SuggestComponentName(kind,data,[&](const std::string& category,uint32_t id){
            auto resolved=LookupComponentDisplayName(category,id);
            if(resolved.empty()){
                if(category=="spec"||category=="spec_class")specs.push_back(id);
                else if(category=="skill")skills.push_back(id);
                else if(category=="item")items.push_back(id);
            }
            return resolved;
        });
        auto dedup=[](auto& ids){std::sort(ids.begin(),ids.end());ids.erase(std::unique(ids.begin(),ids.end()),ids.end());};
        dedup(specs);dedup(skills);dedup(items);
        if(!specs.empty())FetchSpecDetailsAsync(specs);
        if(!skills.empty())FetchSkillDetailsAsync(skills);
        if(!items.empty())FetchItemDetailsAsync(items);
        return name;
    }

    void GW2API::RepairPendingLibraryNames(){
        // Called after cached metadata is loaded, before runtime callbacks.
        // The existing persistence owner revalidates the current durable graph.
        // A no-op does not publish a revision or write the database.
        CommitComposableEdit([&](Composable::Document& doc,std::string&){
            const bool skills=Composable::RepairSkillsProfessions(doc,GW2API::CachedSkillProfessions);
            const bool elite=Composable::RepairSkillsSpecializations(doc,GW2API::QualifiedEliteId,CachedSkillEliteRequirement);
            const bool names=Composable::RepairPendingNames(doc,LookupComponentDisplayName);
            const bool baseNames=Composable::RepairAutomaticBaseBuildNames(doc,LookupComponentDisplayName);
            return names||baseNames||skills||elite;
        });
    }

    std::string GW2API::SuggestCapturedComponentName(const SavedBuild& capture,
                                                      const std::string& kind) {
        const auto fields = Composable::Split(SerializeSavedBuild(capture),GW2API::QualifiedEliteId);
        auto selected = fields.find(kind);
        if (selected == fields.end()) return "Component";
        const auto proposed = SuggestLibraryComponentName(kind, selected->second);
        nlohmann::json snapshot;
        Composable::Document doc;
        std::string error;
        if (!GetComposableLoadouts(snapshot) || !Composable::FromJson(snapshot, doc, error))
            return proposed;
        const auto context=SerializeSavedBuild(capture);
        for(const auto& match:NativeLibrary::EditIndex(doc).Matches(kind,selected->second,capture.profession,true)){
            if(kind=="skills"){
                const auto* candidate=Composable::Find(doc,kind,match.id);
                if(!candidate||!Composable::CurrentSkillsReuseAllowed(doc,*candidate,context,
                    context.value("legend_codes",json::array()),GW2API::QualifiedEliteId))continue;
            }
            if(kind=="legends"){
                const auto* candidate=Composable::Find(doc,kind,match.id);
                if(!candidate||!Composable::CurrentStancesReuseAllowed(doc,*candidate,context))continue;
            }
            return match.name;
        }
        return Composable::UniqueComponentName(doc, kind, proposed);
    }

    bool GW2API::SaveCapturedLoadoutComponent(const SavedBuild& capture,
                                               const std::string& kind,
                                               const std::string& name,
                                               std::string* savedId, bool reuseExact) {
        if (!Composable::IsKind(kind) || name.empty()) return false;
        const auto fields = Composable::Split(SerializeSavedBuild(capture),GW2API::QualifiedEliteId);
        auto selected = fields.find(kind);
        if (selected == fields.end()||!Composable::KindApplies(kind,capture.profession)||
            (Composable::IsOptionalKind(kind)&&selected->second.empty())) return false;
        return CreateLoadoutComponent(kind,name,selected->second,savedId,reuseExact,capture.profession,
            reuseExact?Composable::NameOrigin::Automatic:Composable::NameOrigin::Manual,reuseExact,false,SerializeSavedBuild(capture));
    }

    bool GW2API::SaveCapturedEquipmentSet(const SavedBuild& capture,const std::string& name,std::string* savedId,const std::set<std::string>& kinds) {
        if(capture.gear.empty()||Composable::ComponentNameKey(name).empty())return false;
        std::string id;
        const bool ok=CommitComposableEdit([&](Composable::Document& doc,std::string& error) {
            const std::string prefix="equipment-set:"+std::to_string(std::time(nullptr))+":";
            unsigned n=0;
            do{id=prefix+std::to_string(n++);}while(Composable::FindEquipmentSet(doc,id));
            return NativeLibrary::PutEquipmentSet(doc,id,name,SerializeSavedBuild(capture),error,LookupComponentDisplayName,kinds);
        });
        if(ok&&savedId)*savedId=id;
        return ok;
    }
    bool GW2API::ApplyEquipmentSet(const std::string& loadoutId,const std::string& setId) {
        return CommitComposableEdit([&](Composable::Document& doc,std::string& error) {
            return NativeLibrary::ApplyEquipmentSet(doc,loadoutId,setId,error);
        });
    }
    bool GW2API::DetachEquipmentSet(const std::string& loadoutId) {
        return CommitComposableEdit([&](Composable::Document& doc,std::string& error){
            return NativeLibrary::DetachEquipmentSet(doc,loadoutId,error);
        });
    }
    bool GW2API::SaveLoadoutAsEquipmentSet(const std::string& loadoutId,const std::string& name,std::string* savedId,const std::set<std::string>& kinds) {
        std::string id;
        const bool ok=CommitComposableEdit([&](Composable::Document& doc,std::string& error){
            const std::string prefix="equipment-set:"+loadoutId+":";
            unsigned n=0;do{id=prefix+std::to_string(n++);}while(Composable::FindEquipmentSet(doc,id));
            return NativeLibrary::SaveSetFromLoadout(doc,loadoutId,id,name,error,kinds);
        });
        if(ok&&savedId)*savedId=id;
        return ok;
    }
    bool GW2API::DuplicateEquipmentSet(const std::string& setId,const std::string& name,std::string* savedId,uint64_t expectedRevision) {
        std::string id;
        const bool ok=CommitComposableEdit([&](Composable::Document& doc,std::string& error){
            if(expectedRevision&&expectedRevision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed; review again.");
            const auto* source=Composable::FindEquipmentSet(doc,setId);
            if(!source||Composable::ComponentNameKey(name).empty())return Composable::Fail(error,"Invalid equipment set.");
            auto copy=*source;
            unsigned n=0;do{id=setId+":copy:"+std::to_string(n++);}while(Composable::FindEquipmentSet(doc,id));
            copy.id=id;copy.name=name;doc.equipment_sets.push_back(std::move(copy));return true;
        });
        if(ok&&savedId)*savedId=id;
        return ok;
    }
    bool GW2API::CreateEquipmentSet(const std::string& name,const std::map<std::string,std::string>& refs,uint64_t revision,std::string* savedId) {
        std::string id;
        const bool ok=CommitComposableEdit([&](Composable::Document& doc,std::string& error){
            if(revision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed while editing.");
            unsigned n=0;do{id="equipment-set:manual:"+std::to_string(n++);}while(Composable::FindEquipmentSet(doc,id));
            return NativeLibrary::CreateEquipmentSet(doc,id,name,refs,error);
        });
        if(ok&&savedId)*savedId=id;
        return ok;
    }
    bool GW2API::SaveEquipmentSetDraft(const std::string& id,const std::string& name,const std::map<std::string,std::string>& refs,uint64_t revision) {
        return CommitComposableEdit([&](Composable::Document& doc,std::string& error){
            if(revision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed while editing.");
            return NativeLibrary::SaveEquipmentSetDraft(doc,id,name,refs,error);
        });
    }
    bool GW2API::SaveLoadoutReferenceDraft(const std::string& id,const std::string& setId,const std::string& fashionId,const std::map<std::string,std::string>& refs,uint64_t revision) {
        return CommitComposableEdit([&](Composable::Document& doc,std::string& error){
            if(revision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed while editing.");
            const auto* original=Composable::FindLoadout(doc,id);
            const auto* originalBase=original?Composable::DirectComponent(doc,*original,"base_build"):nullptr;
            const auto previousThird=originalBase?SkillEdit::ThirdSpecialization(originalBase->data):0u;
            const bool stanceChanged=original&&refs.count("legends")&&original->refs.count("legends")&&
                original->refs.at("legends")!=refs.at("legends");
            const bool baseChanged=original&&refs.count("base_build")&&
                original->refs.at("base_build")!=refs.at("base_build");
            if(!NativeLibrary::SaveLoadoutReferenceDraft(doc,id,setId,fashionId,refs,error))return false;
            if(!baseChanged)return true;
            const auto* selected=Composable::FindLoadout(doc,id);
            json raw;SavedBuild draft;
            if(!selected||!Composable::Resolve(doc,*selected,raw,error)||!DeserializeSavedBuild(raw,draft))return false;
            const auto baseline=SerializeSavedBuild(draft);
            if(draft.profession=="Revenant"&&!stanceChanged&&
               !ReconcileDraftStanceSpecialization(draft,previousThird))
                return Composable::Fail(error,"The new Base Build stance context could not be qualified.");
            ReconcileDraftSkillSpecialization(draft,std::nullopt,true);
            // Use the same private replacement and exact round-trip policy as
            // the graphical editor; never rewrite the old shared Skills.
            return NativeLibrary::PutUnifiedLoadout(doc,
                NativeLibrary::PatchDraft(raw,baseline,SerializeSavedBuild(draft)),{},error,
                LookupComponentDisplayName,GW2API::QualifiedEliteId,true);
        },true);
    }
    bool GW2API::AssignEquipmentSetComponent(const std::string& setId,const std::string& kind,const std::string& componentId,uint64_t revision) {
        return CommitComposableEdit([&](Composable::Document& doc,std::string& error){
            if(revision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed; reopen set editor.");
            return NativeLibrary::AssignSetComponent(doc,setId,kind,componentId,error);
        });
    }
    std::vector<std::pair<std::string,std::string>> GW2API::FindCapturedEquipmentSets(const SavedBuild& capture) {
        json raw;Composable::Document doc;std::string error;
        std::vector<std::pair<std::string,std::string>> result;
        if(GetComposableLoadouts(raw)&&Composable::FromJson(raw,doc,error))
            for(const auto& match:NativeLibrary::ExactEquipmentSets(doc,SerializeSavedBuild(capture)))
                result.emplace_back(match.id,match.name);
        return result;
    }
    bool GW2API::RenameEquipmentSet(const std::string& setId,const std::string& name,uint64_t expectedRevision) {
        if(Composable::ComponentNameKey(name).empty())return false;
        return CommitComposableEdit([&](Composable::Document& doc,std::string& error) {
            if(expectedRevision&&expectedRevision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed; review again.");
            auto* set=Composable::FindEquipmentSet(doc,setId);
            if(!set)return false;
            set->name=name;return true;
        });
    }
    bool GW2API::RemoveEquipmentSet(const std::string& setId,uint64_t expectedRevision) {
        return CommitComposableEdit([&](Composable::Document& doc,std::string& error) {
            if(expectedRevision&&expectedRevision!=g_buildLibraryRevision.load())return Composable::Fail(error,"Library changed; review again.");
            auto it=std::find_if(doc.equipment_sets.begin(),doc.equipment_sets.end(),
                [&](const auto& set){return set.id==setId;});
            if(it==doc.equipment_sets.end()||!Composable::EquipmentSetUsers(doc,setId).empty())return false;
            doc.equipment_sets.erase(it);return true;
        });
    }

    bool GW2API::ReplaceCapturedLoadoutComponent(const SavedBuild& capture,
                                                  const std::string& kind,
                                                  const std::string& componentId,std::string* editError) {
        if (!Composable::IsKind(kind) || componentId.empty()) return false;
        const auto parts = Composable::Split(SerializeSavedBuild(capture),GW2API::QualifiedEliteId);
        const auto selected = parts.find(kind);
        if (selected == parts.end()||!Composable::KindApplies(kind,capture.profession)||
            (Composable::IsCompanionKind(kind)&&selected->second.empty())) return false;
        return CommitComposableEdit([&](Composable::Document& doc, std::string& error) {
            const auto* existing = Composable::Find(doc, kind, componentId);
            if (!existing) return Composable::Fail(error, "Component not found.");
            if (!Composable::CaptureProfessionCompatible(doc, kind, componentId,
                    capture.profession, error)) return false;
            if(kind=="skills"&&!Composable::ValidateCapturedSkillsReplacement(doc,componentId,selected->second,
                parts.at("base_build"),GW2API::QualifiedEliteId,error))return false;
            auto replacement=Composable::ReplaceCapturedFieldsPreservingExtensions(existing->data,selected->second);
            if(kind=="legends"){
                // Replace known source fields as one authoritative snapshot.
                // Do not relabel old inactive/active evidence as newly retrieved.
                for(const auto* field:{"rev_active_palettes","inactive_rev_skills","rev_inactive_context","rev_stance_archive","rev_unresolved","rev_second_skills","rev_second_aquatic_skills"})
                    if(!selected->second.contains(field))replacement.erase(field);
                if(!Composable::ValidateCapturedStancesReplacement(doc,componentId,selected->second,replacement,
                    parts.at("base_build"),error))return false;
            }
            // Ranger pair capture is likewise a snapshot, not a manual
            // selection or a merge with unrelated older companion slots.
            return Composable::UpdateShared(doc,kind,componentId,replacement,error);
        },kind=="base_build",nullptr,editError);
    }

    bool GW2API::ImportPortableComponent(const json& packet,std::string* savedId){
        std::string kind,error;
        Composable::Component imported;
        if(!Composable::ImportComponent(packet,kind,imported,error))return false;
        // A portable record is retained independently, without certifying
        // eligibility or assigning it to an existing owner. Manual editing
        // and future assignment still use their ordinary graph guards.
        return CreateLoadoutComponent(kind,imported.name,imported.data,savedId,false,{},
            imported.nameOrigin,false,false);
    }

    bool GW2API::ImportPortableLoadout(const nlohmann::json& packet) {
        return CommitComposableEdit([&](Composable::Document& doc, std::string& error) {
            static std::atomic<uint64_t> counter{0};
            std::string id;
            do {
                id = "portable:" + std::to_string(std::time(nullptr)) + ":" +
                    std::to_string(counter.fetch_add(1));
            } while (Composable::FindLoadout(doc, id));
            if(!Composable::ImportPortableLoadout(doc,packet,id,error,GW2API::QualifiedEliteId))return false;
            auto* imported=Composable::FindLoadout(doc,id);
            if(imported)imported->fashion_id.clear(); // Portable single-loadout links do not carry Fashion data.
            return true;
        });
    }

    bool GW2API::ExportBuildLibraryToFile(const std::string& path) {
        std::string error;return Backup::Export(GetDataDirectory(),Backup::Builds,path,false,error);
    }
    bool GW2API::ImportBuildLibraryFromFile(const std::string& path,bool replaceAll,
                                            int& addedOut,int& skippedOut,std::string& errOut) {
        addedOut=skippedOut=0;
        Backup::Package p;Backup::Plan plan;std::string recovery;
        if(!Backup::ReadPackage(path,p,errOut)||!Backup::Prepare(GetDataDirectory(),p,Backup::Builds,replaceAll,plan,errOut)||
           !Backup::Apply(GetDataDirectory(),plan,recovery,errOut))return false;
        addedOut=static_cast<int>(plan.buildAdded);skippedOut=static_cast<int>(plan.buildSkipped);
        return LoadBuildLibrary();
    }

    // =========================================================================
    // Reference data cache persistence
    //
    // Items, skins, specs, traits, skills, itemstats and dye colors are public
    // GW2 API data that changes rarely. We persist these caches to disk so
    // equipment, builds and skinventory render instantly on startup without
    // re-hitting the API, even if the API is rate-limited or unavailable.
    // Saves happen at the end of each fetch batch; loads happen at startup.
    // =========================================================================

    void GW2API::AdoptCommittedSkins(const nlohmann::json& rows) {
        decltype(s_skin_cache) staged;
        for(const auto& row:rows){
            if(!row.value("fashion",false))continue;
            SkinInfo info;
            info.id=row.at("id").get<uint32_t>();
            info.name=row.value("name",std::string{});
            info.type=row.value("type",std::string{});
            info.rarity=row.value("rarity",std::string{});
            info.icon_url=row.value("icon",std::string{});
            info.weight_class=row.value("weight_class",std::string{});
            info.dye_slot_count=row.value("dye_slot_count",-1);
            if(row.contains("dye_slot_materials"))
                info.dye_slot_materials=row.at("dye_slot_materials").get<std::vector<std::string>>();
            staged[info.id]=std::make_shared<const SkinInfo>(std::move(info));
        }
        std::lock_guard<std::mutex> lock(s_mutex);
        for(auto& [id,row]:staged)s_skin_cache[id]=std::move(row);
    }

    void GW2API::AdoptReferenceObservations(int dataset,const json& rows,int64_t stamp) {
        using D=Cache::ReferenceDataset;
        // Rows have passed typed validation and the durable watermark check.
        // No parsing of untrusted network bytes occurs under the domain lock.
        std::lock_guard<std::mutex> lock(s_mutex);
        for(const auto& row:rows){
            const auto id=row.at("id").get<uint32_t>();
            const auto name=row.at("name").get<std::string>();
            switch(static_cast<D>(dataset)){
            case D::Specializations: {
                SpecializationInfo v;v.id=id;v.verified_at=stamp;v.name=name;v.icon_url=row.value("icon",std::string{});
                v.background_url=row.value("background",std::string{});v.profession=row.value("profession",std::string{});
                v.profession_icon_url=row.value("profession_icon",std::string{});
                v.profession_icon_big_url=row.value("profession_icon_big",std::string{});v.elite=row.value("elite",false);
                v.minor_traits=row.at("minor_traits").get<std::vector<uint32_t>>();
                v.major_traits=row.at("major_traits").get<std::vector<uint32_t>>();
                s_spec_cache[id]=std::make_shared<const SpecializationInfo>(std::move(v));break;
            }
            case D::Traits: {
                TraitInfo v;v.id=id;v.verified_at=stamp;v.name=name;v.icon_url=row.value("icon",std::string{});
                v.description=row.value("description",std::string{});v.tier=row.value("tier",0);v.order=row.value("order",0);
                v.slot=row.value("slot",std::string{});if(row.contains("facts"))v.facts=row.at("facts");
                v.optional_metadata=ReferenceExtras::Project(row,false);
                s_trait_cache[id]=std::make_shared<const TraitInfo>(std::move(v));break;
            }
            case D::Skills: {
                SkillInfo v;v.id=id;v.verified_at=stamp;v.name=name;v.icon_url=row.value("icon",std::string{});
                v.description=row.value("description",std::string{});v.type=row.value("type",std::string{});
                v.specialization=row.value("specialization",0u);v.professions=row.at("professions").get<std::vector<std::string>>();
                if(row.contains("facts"))v.facts=row.at("facts");
                if(row.contains("no_underwater")&&row.at("no_underwater").is_boolean())v.no_underwater=row.at("no_underwater").get<bool>();
                v.optional_metadata=ReferenceExtras::Project(row,true);
                s_skill_cache[id]=std::make_shared<const SkillInfo>(std::move(v));break;
            }
            case D::ItemStats: {
                ItemStatInfo v;v.id=id;v.name=name;v.attributes=row.at("attributes").get<std::vector<std::string>>();
                v.formulas=ReferenceExtras::ProjectStatFormulas(row);
                s_itemstat_cache[id]=std::make_shared<const ItemStatInfo>(std::move(v));break;
            }
            default:break;
            }
        }
    }

    bool GW2API::LoadReferenceCaches() {
        // Restore the nine small durable records without any startup HTTP.
        try{PublicCatalog::WithDb(GetDataDirectory(),[&](auto& db){
            std::map<std::string,ProfessionMetadata::Record> records;
            std::map<std::string,ProfessionMetadata::Stamps> stamps;
            for(const auto& prof:ProfessionMetadata::Names()){
                stamps[prof]=ProfessionMetadata::ReadStamps(db,prof);
                try{if(auto record=ProfessionMetadata::Read(db,prof))records.emplace(prof,std::move(*record));else stamps[prof].success=0;}
                catch(...){stamps[prof].success=0;}
            }
            std::lock_guard<std::mutex> lock(s_mutex);
            s_profession_cache.clear();s_profession_weapons.clear();s_palette_to_skill.clear();s_skill_to_palette.clear();s_revenant_palette_pairs.clear();
            s_professionStamps=std::move(stamps);s_professionPending.clear();
            for(auto& [prof,record]:records){
                s_profession_cache[prof]=std::make_shared<const ProfessionInfo>(std::move(record.info));
                s_profession_weapons[prof]=std::make_shared<const std::map<std::string,ProfessionWeaponData>>(std::move(record.weapons));
                s_palette_to_skill[prof]=std::move(record.paletteToSkill);s_skill_to_palette[prof]=std::move(record.skillToPalette);
                    if(prof=="Revenant")s_revenant_palette_pairs=std::move(record.palettes);
            }
        });}catch(...){}

        auto readReference = [](Cache::ReferenceDataset dataset, json& out) {
            auto snapshot=Cache::ReadReference(GetDataDirectory(),dataset,true);
            if(!snapshot)return false;
            out=std::move(*snapshot);return out.is_array();
        };
        json j;
        if (auto items=Cache::ReadItems(GetDataDirectory(),Cache::ItemDataset::Details,true);items&&items->is_array()) {
            j=std::move(*items);
            std::lock_guard<std::mutex> lock(s_mutex);
            for (const auto& it : j) {
                if (!it.contains("id")) continue;
                ItemInfo info;
                info.verified_at=it.value("verified_at",int64_t(0));
                info.id = it["id"].get<uint32_t>();
                info.name = it.value("name", "");
                info.icon_url = it.value("icon", "");
                info.rarity = it.value("rarity", "");
                info.type = it.value("type", "");
                info.description = it.value("description", "");
                info.chat_link = it.value("chat_link", "");
                info.default_skin = it.value("default_skin", 0u);
                if (it.contains("details")) info.details = it["details"];
                info.optional_metadata=ReferenceExtras::ProjectItem(it);
                if(!info.name.empty())s_item_name_id_cache.emplace(info.name,info.id);
                s_item_cache[info.id]=std::make_shared<const ItemInfo>(std::move(info));
            }
        }
        if ([&]() {
            try {
                auto snapshot=Cache::ReadSkins(GetDataDirectory(),Cache::SkinProjection::Fashion);
                if(!snapshot)return false;
                j=std::move(*snapshot);return j.is_array();
            } catch(...) { return false; }
        }()) {
            std::lock_guard<std::mutex> lock(s_mutex);
            for (const auto& it : j) {
                if (!it.contains("id")) continue;
                SkinInfo info;
                info.id = it["id"].get<uint32_t>();
                info.name = it.value("name", "");
                info.icon_url = it.value("icon", "");
                info.type = it.value("type", "");
                info.rarity = it.value("rarity", "");
                info.weight_class = it.value("weight_class", "");
                info.dye_slot_count = it.value("dye_slot_count", -1);
                if (it.contains("dye_slot_materials") && it["dye_slot_materials"].is_array()) {
                    for (const auto& m : it["dye_slot_materials"])
                        info.dye_slot_materials.push_back(m.get<std::string>());
                }
                s_skin_cache[info.id]=std::make_shared<const SkinInfo>(std::move(info));
            }
        }
        if (readReference(Cache::ReferenceDataset::Specializations, j)) {
            std::lock_guard<std::mutex> lock(s_mutex);
            for (const auto& it : j) {
                if (!it.contains("id")) continue;
                SpecializationInfo info;
                info.verified_at=it.value("verified_at",int64_t(0));
                info.id = it["id"].get<uint32_t>();
                info.name = it.value("name", "");
                info.icon_url = it.value("icon", "");
                info.background_url = it.value("background", "");
                info.profession = it.value("profession", "");
                info.profession_icon_url = it.value("profession_icon", "");
                info.profession_icon_big_url = it.value("profession_icon_big", "");
                info.elite = it.value("elite", false);
                if (it.contains("minor_traits"))
                    for (const auto& t : it["minor_traits"]) info.minor_traits.push_back(t.get<uint32_t>());
                if (it.contains("major_traits"))
                    for (const auto& t : it["major_traits"]) info.major_traits.push_back(t.get<uint32_t>());
                s_spec_cache[info.id]=std::make_shared<const SpecializationInfo>(std::move(info));
            }
        }
        if (readReference(Cache::ReferenceDataset::Traits, j)) {
            std::lock_guard<std::mutex> lock(s_mutex);
            for (const auto& it : j) {
                if (!it.contains("id")) continue;
                TraitInfo info;
                info.verified_at=it.value("verified_at",int64_t(0));
                info.id = it["id"].get<uint32_t>();
                info.name = it.value("name", "");
                info.icon_url = it.value("icon", "");
                info.description = it.value("description", "");
                info.tier = it.value("tier", 0);
                info.order = it.value("order", 0);
                info.slot = it.value("slot", "");
                if (it.contains("facts")) info.facts = it["facts"];
                info.optional_metadata=ReferenceExtras::Project(it,false);
                s_trait_cache[info.id]=std::make_shared<const TraitInfo>(std::move(info));
            }
        }
        if (readReference(Cache::ReferenceDataset::Skills, j)) {
            std::lock_guard<std::mutex> lock(s_mutex);
            for (const auto& it : j) {
                if (!it.contains("id")) continue;
                // Legacy cache (pre-professions/specialization) is skipped so the skill
                // re-fetches on demand with the new fields — needed for racial filtering
                // and elite-spec gating.
                if (!it.contains("professions")) continue;
                SkillInfo info;
                info.verified_at=it.value("verified_at",int64_t(0));
                info.id = it["id"].get<uint32_t>();
                info.name = it.value("name", "");
                info.icon_url = it.value("icon", "");
                info.description = it.value("description", "");
                info.type = it.value("type", "");
                info.specialization = it.value("specialization", 0u);
                if (it.contains("professions") && it["professions"].is_array())
                    for (const auto& p : it["professions"])
                        if (p.is_string()) info.professions.push_back(p.get<std::string>());
                if (it.contains("facts")) info.facts = it["facts"];
                if(it.contains("no_underwater")&&it.at("no_underwater").is_boolean())info.no_underwater=it.at("no_underwater").get<bool>();
                info.optional_metadata=ReferenceExtras::Project(it,true);
                s_skill_cache[info.id]=std::make_shared<const SkillInfo>(std::move(info));
            }
        }
        if (readReference(Cache::ReferenceDataset::ItemStats, j)) {
            std::lock_guard<std::mutex> lock(s_mutex);
            for (const auto& it : j) {
                if (!it.contains("id")) continue;
                ItemStatInfo info;
                info.id = it["id"].get<uint32_t>();
                info.name = it.value("name", "");
                if (it.contains("attributes") && it["attributes"].is_array())
                    for (const auto& a : it["attributes"]) info.attributes.push_back(a.get<std::string>());
                info.formulas=ReferenceExtras::ProjectStatFormulas(it);
                s_itemstat_cache[info.id]=std::make_shared<const ItemStatInfo>(std::move(info));
            }
        }
        if (readReference(Cache::ReferenceDataset::Dyes, j)) {
            std::lock_guard<std::mutex> lock(s_mutex);
            for (const auto& it : j) {
                if (!it.contains("id")) continue;
                DyeColor dc;
                dc.id = it["id"].get<int>();
                dc.name = it.value("name", "");
                auto readRGB = [&](const char* key, int& r, int& g, int& b) {
                    if (it.contains(key) && it[key].is_array() && it[key].size() >= 3) {
                        r = it[key][0].get<int>(); g = it[key][1].get<int>(); b = it[key][2].get<int>();
                    }
                };
                readRGB("base", dc.r, dc.g, dc.b);
                readRGB("cloth", dc.cloth_r, dc.cloth_g, dc.cloth_b);
                readRGB("leather", dc.leather_r, dc.leather_g, dc.leather_b);
                readRGB("metal", dc.metal_r, dc.metal_g, dc.metal_b);
                s_dye_cache[dc.id]=std::make_shared<const DyeColor>(std::move(dc));
            }
        }
        return true;
    }

    // =========================================================================
    // Palette ID Mapping
    // =========================================================================

    static const std::unordered_map<std::string, uint8_t> PROFESSION_CODES = {
        {"Guardian", 1}, {"Warrior", 2}, {"Engineer", 3}, {"Ranger", 4},
        {"Thief", 5}, {"Elementalist", 6}, {"Mesmer", 7}, {"Necromancer", 8},
        {"Revenant", 9}
    };

    static std::string ProfessionFromCode(uint8_t code) {
        for (const auto& [name, c] : PROFESSION_CODES) {
            if (c == code) return name;
        }
        return "";
    }

    bool GW2API::HasPaletteData(const std::string& profession) {
        std::lock_guard<std::mutex> lock(s_mutex);
        return s_palette_to_skill.find(profession) != s_palette_to_skill.end();
    }

    uint32_t GW2API::GetSkillIdFromPalette(const std::string& profession, uint16_t palette_id) {
        std::lock_guard<std::mutex> lock(s_mutex);
        auto pit = s_palette_to_skill.find(profession);
        if (pit == s_palette_to_skill.end()) return 0;
        auto it = pit->second.find(palette_id);
        return (it != pit->second.end()) ? it->second : 0;
    }

    uint32_t GW2API::ResolveRevenantPalette(uint16_t palette,uint32_t legend,int environment,int slot){
        if(!palette||!legend||legend>255||slot<0||slot>4||environment<0||environment>1)return 0;
        if(IsRevenantSharedRolePalette(palette)&&RevenantSharedRole(palette,slot)<0)return 0;
        const auto catalog=PublicCatalog::Get();
        const auto* def=PublicCatalog::FindLegend(catalog->legends,legend);
        if(!def)return 0;
        std::vector<uint32_t> candidates;
        if(slot==0&&def->heal)candidates.push_back(*def->heal);
        else if(slot==4&&def->elite)candidates.push_back(*def->elite);
        else if(slot>0&&slot<4&&def->utilities)candidates=*def->utilities;
        // The public legend list does not enumerate all aquatic and
        // Alliance/Entity variants. Do not infer a default from membership
        // when the palette still has multiple published skill candidates.
        const auto canonical=PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(legend));
        uint32_t resolved=0;
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            resolved=ResolveLegendPalette(s_revenant_palette_pairs,palette,candidates,
                environment!=0||canonical==7||canonical==8);
            if(!resolved&&environment==0&&canonical>=1&&canonical<=6){
                const auto* anchor=PublicCatalog::FindLegend(catalog->legends,8);
                if(anchor)resolved=ResolveSharedTerrestrialLegendRole(s_revenant_palette_pairs,palette,canonical,environment,slot,
                    CompleteLegendRoles(def->heal,def->utilities,def->elite),
                    CompleteLegendRoles(anchor->heal,anchor->utilities,anchor->elite));
            }
        }
        if(environment&&resolved){
            const auto skill=GetSkillInfo(resolved);
            if(skill&&skill->no_underwater.value_or(false))return 0;
        }
        return resolved;
    }

    uint32_t GW2API::ResolveEditableRevenantPalette(uint16_t palette,uint32_t legend,int environment,int slot){
        const auto id=ResolveRevenantPalette(palette,legend,environment,slot);
        if(!id)return 0;
        if(environment){
            const auto skill=GetSkillInfo(id);
            if(!skill||!skill->no_underwater||*skill->no_underwater)return 0;
        }
        return id;
    }

    uint16_t GW2API::ResolveRevenantSkillPalette(uint32_t skill,uint32_t legend,int environment,int slot){
        if(!skill||!legend||legend>255||slot<0||slot>4||environment<0||environment>1)return 0;
        const auto catalog=PublicCatalog::Get();
        if(!PublicCatalog::FindLegend(catalog->legends,legend))return 0;
        const auto direct=GetPaletteIdFromSkill("Revenant",skill);
        if(environment&&skill){
            const auto info=GetSkillInfo(skill);
            if(info&&info->no_underwater.value_or(false))return 0;
        }
        return ContextualRevenantReverse(skill,direct,[&](uint16_t palette){
            return ResolveRevenantPalette(palette,legend,environment,slot);
        });
    }

    // Contextual protocol resolution is separate from authenticated
    // retrieval/display and manual eligibility. Preserve opaque original
    // packets for exceptional selected stances rather than guessing variants.
    uint32_t GW2API::ResolveContextualRevenantPalette(uint16_t palette,const LegendPaletteContext& context,int environment,int slot){
        if(!IndependentlyResolvableStance(context,0,[](uint32_t id){return PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(id));}))return 0;
        return ResolveRevenantPalette(palette,context[0],environment,slot);
    }
    uint16_t GW2API::ResolveContextualRevenantSkillPalette(uint32_t skill,const LegendPaletteContext& context,int environment,int slot){
        if(!IndependentlyResolvableStance(context,0,[](uint32_t id){return PublicCatalog::CanonicalLegendCode(static_cast<uint8_t>(id));}))return 0;
        return ResolveRevenantSkillPalette(skill,context[0],environment,slot);
    }

    SkillEdit::RetrievedSkillProjection GW2API::ProjectLiveSkills(const BuildTemplate& build,bool aquatic){
        const auto catalog=PublicCatalog::Get();
        const auto& legends=aquatic?build.legends.aquatic:build.legends.terrestrial;
        const auto legend=PublicCatalog::LegendCode(catalog->legends,legends[0]);
        return SkillEdit::ProjectRetrievedSkillBar(aquatic?build.aquatic_skills:build.terrestrial_skills,
            build.profession=="Revenant",legend,aquatic?1:0,ResolveRevenantPalette);
    }

    void GW2API::CaptureLiveSkills(const BuildTemplate& build,SavedBuild& saved){
        // Raw authenticated IDs remain in the character snapshot/cache. Capture
        // uses the same cache-only projection as display and comparison.
        saved.terrestrial_skills=build.terrestrial_skills;
        saved.aquatic_skills=build.aquatic_skills;
        for(int env=0;env<2;++env){
            const auto projection=ProjectLiveSkills(build,env!=0);
            auto& bar=env?saved.aquatic_skills:saved.terrestrial_skills;
            SkillEdit::ApplyRetrievedSkillProjection(bar,projection);
            if(build.profession!="Revenant")continue;
            for(size_t i=0;i<5;++i){
                if(projection.slots[i].evidence!=SkillEdit::SlotEvidence::Unresolved||!projection.sharedPalettes[i])continue;
                if(!saved.rev_active_palettes)saved.rev_active_palettes=RevenantActivePaletteEvidence{};
                // An unresolved API role is not a verified native export.
                // Keep its role evidence but deliberately prohibit regeneration
                // until explicitly replaced; do not fabricate an empty slot.
                (*saved.rev_active_palettes)[env*5+i]={projection.sharedPalettes[i],0,256,256,
                    build.specializations[2].spec_id<=255?build.specializations[2].spec_id:0};
            }
        }
    }

    bool GW2API::HasRevenantPalettePair(uint16_t palette,uint32_t skill){
        std::lock_guard<std::mutex> lock(s_mutex);
        return ContainsPalettePair(s_revenant_palette_pairs,palette,skill);
    }

    uint16_t GW2API::GetPaletteIdFromSkill(const std::string& profession, uint32_t skill_id) {
        std::lock_guard<std::mutex> lock(s_mutex);
        if(profession=="Revenant")return UniqueSkillPalette(s_revenant_palette_pairs,skill_id);
        auto pit = s_skill_to_palette.find(profession);
        if (pit == s_skill_to_palette.end()) return 0;
        auto it = pit->second.find(skill_id);
        return (it != pit->second.end()) ? it->second : 0;
    }

    void GW2API::FetchProfessionPaletteAsync(const std::string& profession,bool manual) {
        FetchProfessionInfoAsync(profession,manual);
    }

} // namespace AlterEgo
