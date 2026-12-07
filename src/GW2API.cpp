#include "AccountIdentity.h"
#include "CallbackLifetime.h"
#include "HttpSafety.h"
#include "UntrustedInput.h"
#include "BackgroundWorkers.h"
#include "GW2API.h"
#include "GW2APILibraryState.h"
#include "GW2APIMetadataState.h"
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
#include "ComposableLoadouts.h"
#include "SkillEditCore.h"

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
        std::atomic<uint64_t> g_activeCharacterRevision{1};
    }
    namespace GW2APILibraryState {
        std::atomic<uint64_t> g_buildLibraryRevision{1};
        // Read-only presentation projection of the committed native library.
        Composable::Document g_loadoutDocument;
        bool g_loadoutDocumentLoaded = false;
        std::mutex g_loadoutPersistenceMutex;
    }
    using GW2APILibraryState::g_buildLibraryRevision;
    namespace {
        std::mutex g_characterSaveMutex;

        // A manual character refresh also refreshes crafting; a debounced
        // automatic equipment/spec refresh reuses persisted crafting details.
        // Access only while s_mutex is held.
        std::shared_ptr<const std::vector<Character>> g_charProjection;
        uint64_t g_projectionRevision=0;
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
    namespace GW2APIMetadataState {
        std::map<std::string,ProfessionMetadata::Stamps> s_professionStamps;
        std::set<std::string> s_professionPending;
    }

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
    uint32_t GW2API::GetAccountCount(){return static_cast<uint32_t>(NativeAccounts::LinkedCount());}
    bool GW2API::IsMultiAccount(){return GetAccountCount()>1;}
    bool GW2API::HasAccountsData(){return NativeAccounts::Ready()&&GetAccountCount()>0;}
    std::string GW2API::GetCurrentAccountName(){
        std::string ch;{std::lock_guard<std::mutex> lock(s_mutex);ch=s_active_character;}
        return NativeAccounts::VerifiedAccountForCharacter(ch);
    }
    uint64_t GW2API::ActiveCharacterRevision(){return g_activeCharacterRevision.load();}
    void GW2API::SetCurrentAccountFromCharacter(const std::string& name){
        std::lock_guard<std::mutex> lock(s_mutex);
        if(s_active_character!=name){s_active_character=name;++g_activeCharacterRevision;}
    }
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
    void GW2API::RequestCharacterList(const std::string& account,RefreshStatus::Receipt receipt){RequestNativeCharacters({},true,true,{},account,CharacterScopes::All,true,{},{},receipt);}
    void GW2API::RequestCharacterRefresh(const std::string& priority){RequestNativeCharacters({},false,true,priority);}
    void GW2API::RequestCharacterRefreshSelected(const std::vector<std::string>& names,bool crafting){
        if(!names.empty())RequestNativeCharacters(names,false,crafting,{});
    }
    void GW2API::RequestCharacterRefreshAddresses(const std::vector<CharacterIdentity::Address>& addresses,
            CharacterScopes::Mask demand,bool refreshCrafting,RefreshStatus::Receipt receipt){
        if(addresses.empty()||!demand){RefreshStatus::Finish(receipt,false);return;}
        std::vector<std::string> names;names.reserve(addresses.size());
        for(const auto& address:addresses)names.push_back(address.name);
        RequestNativeCharacters(names,false,refreshCrafting,{},{},demand,true,addresses,{},receipt);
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


    void GW2API::RequestNativeCharacters(const std::vector<std::string>& selected,bool listOnly,bool refreshCrafting,const std::string& priority,const std::string& accountOnly,CharacterScopes::Mask demand,bool manual,const std::vector<CharacterIdentity::Address>& expected,const std::set<CharacterActivity::Key>& automaticSeeds,RefreshStatus::Receipt receipt){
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
            if(accounts.empty()){RefreshStatus::Finish(receipt,false);return;}
        }
        {
            std::lock_guard<std::mutex> lock(s_mutex);
            if(s_fetch_status==FetchStatus::InProgress){RefreshStatus::Finish(receipt,false);return;}
            s_character_work.Reset();
            if(listOnly)s_pending_char_names.clear();
            if(accounts.empty()){
                s_fetch_status=FetchStatus::Error;s_fetch_message=listOnly?"No linked account with character permission in this scope":"Link an account in Nexus options";
                if(listOnly)s_roster_refresh={s_fetch_status,s_fetch_message};
                RefreshStatus::Finish(receipt,false);return;
            }
            s_fetch_status=FetchStatus::InProgress;s_fetch_message="Checking character roster...";
            if(listOnly)s_roster_refresh={s_fetch_status,s_fetch_message};
            s_current_char={};s_chars_fetched=0;s_chars_total=0;
            if(!listOnly&&!accountOnly.empty())for(const auto& a:accounts)
                for(const auto& n:selected)if(a.rosterKnown&&a.characters.count(n))
                    s_character_work.Queue({a.id,n},a.generation,demand);
        }
        Background::Workers().Launch([accounts,selected,listOnly,refreshCrafting,priority,accountOnly,demand,manual,expected,automaticSeeds,receipt]{
            // All early exits, including cancelled/failed admission, resolve the exact receipt.
            struct ReceiptEnd {RefreshStatus::Receipt receipt;bool updated=false;~ReceiptEnd(){RefreshStatus::Finish(receipt,updated);}} receiptEnd{receipt};
            ApiActivity::ReasonScope reason(manual?ApiActivity::Reason::Manual:ApiActivity::Reason::Visible);
            auto fail=[listOnly](const std::string& message){std::lock_guard<std::mutex> lock(s_mutex);s_fetch_status=FetchStatus::Error;s_fetch_message=message;if(listOnly)s_roster_refresh={s_fetch_status,s_fetch_message};s_current_char={};s_character_work.Stop(CharacterActivity::Now(),message);};
            std::vector<std::pair<NativeAccounts::LinkedAccount,std::string>> targets;
            bool partial=false,deferred=false;
            // A manual roster fetch verifies every configured account; selective
            // refresh reuses known ownership and never falls back to a random key.
            size_t rosterOrdinal=0;
            for(const auto& a:accounts){
                Background::Checkpoint();++rosterOrdinal;std::set<std::string> names=a.characters;
                auto targetAccount=a;
                if(listOnly||selected.empty()||!a.rosterKnown){
                    if(!manual){partial=true;continue;} // automatic demand never discovers unrelated rosters
                    {std::lock_guard<std::mutex> lock(s_mutex);s_fetch_message="Checking roster "+std::to_string(rosterOrdinal)+"/"+std::to_string(accounts.size())+(accounts.size()>1?" - "+a.name:"");if(listOnly)s_roster_refresh={s_fetch_status,s_fetch_message};}
                    bool rosterDeferred=false;
                    if(!NativeAccounts::RefreshRoster(a,names,listOnly,&rosterDeferred)){
                        if(rosterDeferred)deferred=true;else partial=true;
                        continue;
                    }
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
                {std::lock_guard<std::mutex> lock(s_mutex);s_fetch_status=partial?FetchStatus::Error:deferred?FetchStatus::Idle:FetchStatus::Success;s_fetch_message=partial?"Some rosters could not be verified or saved":deferred?"Roster request deferred":targets.empty()?"Character list received (empty)":"Character list received";s_roster_refresh={s_fetch_status,s_fetch_message};}
                receiptEnd.updated=!partial&&!deferred;return;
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
            std::set<CharacterActivity::Key> combinedAttempted,narrowRepair,deferredCombined;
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
                    // The owner may decline some queued candidates after
                    // rechecking identity or demand. Unsent is not failed.
                    {std::lock_guard<std::mutex> lock(s_mutex);
                        for(const auto& name:batch)if(!response.dispatched.count(name)){
                            const auto& row=*admitted.at(name);
                            s_character_work.Start(row.key,row.address.credentialGeneration,0);
                        }
                    }
                    if(dispatched.empty())return;
                    if(response.deferred){
                        deferred=true;
                        for(const auto& name:dispatched){
                            auto& row=*admitted.at(name);
                            deferredCombined.insert(row.key);
                            for(auto s:BS::Ordered)CharacterActivity::Defer(row.key,BS::Name(s),row.tickets[BS::Index(s)]);
                            std::lock_guard<std::mutex> lock(s_mutex);
                            s_character_work.Finish(row.key,0,CharacterActivity::Now(),{},BS::All);
                        }
                        return;
                    }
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
                if(deferredCombined.count(key))continue;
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
                bool scopeDeferred=false;
                S::Mask neutralMask=0;
                const json* combinedField=nullptr;
                int64_t narrowObservationUs=0;
                const auto require=[&](const std::string& endpoint,const std::vector<std::string>& perms,const char* label){
                    stage(label);
                    if(combinedField)return *combinedField;
                    auto r=NativeAccounts::Request(a,endpoint,perms,
                        endpoint==path+"/core"?"Cache-Control: no-cache\r\n":"");
                    if(!r){
                        scopeDeferred=r.Neutral();
                        if(endpoint==path+"/core"){
                            if(r.status==404)NativeAccounts::RecoverCharacterAddress(a,*address);
                            else if(r.malformed)(void)NativeAccounts::RecordIdentityObservation(a,*address,{},{},{});
                        }
                        scopeError=r.error;throw std::runtime_error("Character endpoint failed");
                    }narrowObservationUs=r.observedUs;return std::move(r.data);
                };
                bool identityVerified=!needsIdentity;
                Skinventory::HttpDisposition identityDisposition{};
                if(!(requested&S::Core)&&!NativeAccounts::VerifyCharacterAddress(a,*address,&identityDisposition)){
                    if(Skinventory::NeutralHttpDisposition(identityDisposition)){
                        deferred=true;
                        NativeAccounts::CommitIfCharacterCurrent(a,*address,[&]{
                            for(auto scope:S::Ordered)if(requested&scope){
                                const auto ticket=CharacterActivity::Begin(key,S::Name(scope));
                                CharacterActivity::Defer(key,S::Name(scope),ticket);
                            }
                            return true;
                        });
                        std::lock_guard<std::mutex> lock(s_mutex);
                        s_character_work.Finish(key,0,CharacterActivity::Now(),{},requested);continue;
                    }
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
                    if(scope!=S::Core&&!identityVerified){
                        if(neutralMask&S::Core){
                            NativeAccounts::CommitIfCharacterCurrent(a,*address,[&]{
                                const auto ticket=CharacterActivity::Begin(key,S::Name(scope));
                                CharacterActivity::Defer(key,S::Name(scope),ticket);return true;
                            });
                            neutralMask|=scope;
                        }else partial=true;
                        continue;
                    }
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
                        else{
                            // Retire the unused combined reservation before
                            // opening the narrow repair. Its destructor cannot
                            // later overwrite the newer ticket.
                            if(combined&&combined->tickets[si].serial){
                                CharacterActivity::Cancel(key,S::Name(scope),combined->tickets[si]);
                                combined->tickets[si]={};
                            }
                            ticket=attempts.BeginScope(S::Name(scope));
                        }
                        return true;
                    })){partial=true;break;}
                    bool specVerified=true;
                    scopeError.clear();scopeDeferred=false;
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
                            if(!physical.response||!physical.inventoryCommitted){scopeDeferred=physical.response.Neutral();scopeError=physical.response.error;throw std::runtime_error("Physical equipment endpoint failed");}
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
                        if(scopeDeferred){
                            deferred=true;neutralMask|=scope;
                            CharacterActivity::Defer(key,S::Name(scope),ticket);break;
                        }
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
                    if((requested&~neutralMask)||!NativeAccounts::Current(a))partial=true;
                    std::lock_guard<std::mutex> lock(s_mutex);
                    s_character_work.Finish(key,0,CharacterActivity::Now(),(requested&~neutralMask)?"No verified scopes committed":"",neutralMask);continue;
                }
                // A successful full refresh also satisfies bags. Repair only
                // a missing storage field, never a failed whole transport.
                if(combined&&combined->bagPersistenceFailed)partial=true;
                if(demand==S::All&&a.permissions.count("inventories")&&(!combined||(!combined->bagsCommitted&&!combined->bagPersistenceFailed))){
                    stage("Character bags");
                    const auto bags=NativeAccounts::RequestCharacterBags(a,*address,manual);
                    if(bags.response.Neutral())deferred=true;
                    else if(!bags.inventoryCommitted)partial=true;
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
                        persistenceFailed?"Could not save verified data":"Character identity changed or request cancelled",neutralMask);}
                    continue;
                }
                if(!petOwnershipSaved&&s_api)s_api->Log(LOGL_WARNING,"AlterEgo","Verified pet selections could not be persisted to the identity registry.");
                {std::lock_guard<std::mutex> lock(s_mutex);++s_chars_fetched;
                    S::Mask verifiedMask=0;for(const auto& v:verified)verifiedMask|=v.scope;
                    s_character_work.Finish(key,verifiedMask,CharacterActivity::Now(),{},neutralMask);}
            }
            {
                std::lock_guard<std::mutex> lock(s_mutex);s_current_char={};
                s_character_work.Stop(CharacterActivity::Now(),"Refresh stopped before completion");
                s_fetch_status=partial?FetchStatus::Error:deferred?FetchStatus::Idle:FetchStatus::Success;
                receiptEnd.updated=s_chars_fetched>0;
                s_fetch_message=std::to_string(s_chars_fetched)+"/"+std::to_string(s_chars_total)+(partial?" characters refreshed; failed data retained":deferred?" characters refreshed; remaining requests deferred":" characters refreshed");
            }
            // Collect across all admitted characters. The canonical item
            // owner rechecks durable metadata/binding evidence and coalesces
            // any simultaneous tooltip or Inventory demand.
            metadataIds.erase(0);
            if(!metadataIds.empty()&&!Background::Workers().Stopping())try{
                EnrichInventoryItems(std::vector<uint32_t>(metadataIds.begin(),metadataIds.end()),false);
            }catch(...){}
        },[listOnly,receipt]{if(receipt&&receipt->load()==RefreshStatus::Completion::Pending)RefreshStatus::Finish(receipt,false);std::lock_guard<std::mutex> lock(s_mutex);s_fetch_status=FetchStatus::Error;s_fetch_message=listOnly?"Character list refresh cancelled":"Character refresh cancelled";if(listOnly)s_roster_refresh={s_fetch_status,s_fetch_message};s_current_char={};s_character_work.Stop(CharacterActivity::Now(),s_fetch_message);});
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

} // namespace AlterEgo
