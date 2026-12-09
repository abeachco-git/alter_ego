#include "CharacterRosterOrder.h"
#include "CharacterCoordination.h"
#include "CharacterOrderCore.h"
#include "CharacterOrderStore.h"
#include "CharacterActivityRuntime.h"
#include "NativeAccounts.h"
#include "AddonShared.h"
#include "LibraryHost.h"
#include <algorithm>
#include <map>
#include <set>
#include <tuple>

namespace AlterEgo::CharacterRosterOrder {
// Character list sorting
// Append new modes to preserve values already stored in char_sort.json.
static int g_CharSortMode = AlterEgo::CharacterOrder::DefaultMode;
static bool g_CharSortAscending = AlterEgo::CharacterOrder::DefaultDirection;            // true = default direction, false = reversed
static std::vector<int> g_CharDisplayOrder;        // indices into GetCharacters()
static uint64_t g_CharOrderPreferenceRevision=0;
static std::weak_ptr<const std::vector<AlterEgo::Character>> g_CharOrderRoster;
static std::vector<std::string> g_CharOrderAccounts;
static bool g_CharLastLoginSortDirty = false;        // rebuild recency sort after Mumble character change

static AlterEgo::Settings::RestoreState g_CharSortRestore=AlterEgo::Settings::RestoreState::Unavailable;

static AlterEgo::CharacterOrder::Entry CharacterOrderEntry(const AlterEgo::Character& ch){
    AlterEgo::CharacterOrder::Entry entry{{ch.account_name,ch.name},ch.profession,ch.created,ch.level,
        -1,AlterEgo::CharacterActivityRuntime::CharacterLastLogin(ch)};
    if(const auto address=CharacterAddressFor(ch))entry.ref=address->Reference();
    return entry;
}
static std::vector<int> SortCharacterEntries(const std::vector<AlterEgo::CharacterOrder::Entry>& entries){
    const auto ranks=AlterEgo::NativeAccounts::CustomOrderRanks();
    return AlterEgo::CharacterOrder::Indices(entries,g_CharSortMode,g_CharSortAscending,{},
        AlterEgo::GW2API::IsMultiAccount()?OrderedCharacterAccounts():std::vector<std::string>{},&ranks);
}
uint64_t PresentationRevision(){
    using namespace AlterEgo;
    const auto account=NativeAccounts::SelectionRevision();
    const auto key=std::make_tuple(GW2API::GetCharacterDataRevision(),
        account.credentials,account.publication,account.ready,NativeAccounts::CustomOrderRevision(),
        AlterEgo::CharacterActivityRuntime::LoginProjectionRevision(),g_CharSortMode,g_CharSortAscending,GW2API::ActiveCharacterRevision());
    static auto previous=key;
    static uint64_t revision=1;
    if(previous!=key){previous=key;++revision;}
    return revision;
}
std::vector<std::pair<std::string,std::string>> OrderedKeys(
    const std::set<std::pair<std::string,std::string>>& requested){
    using namespace AlterEgo;
    // A bounded value-only cache: no character or account publication ownership.
    static uint64_t memoRevision=0;
    static size_t memoKeys=0;
    static std::map<std::set<CharacterOrder::Key>,std::vector<CharacterOrder::Key>> memo;
    const auto revision=PresentationRevision();
    if(memoRevision!=revision){memo.clear();memoKeys=0;memoRevision=revision;}
    const auto hit=memo.find(requested);
    if(hit!=memo.end())return hit->second;
    auto remaining=requested;
    std::vector<CharacterOrder::Entry> entries;
    const auto chars=GW2API::GetCharacters();
    for(const auto& ch:*chars){
        const CharacterOrder::Key key{ch.account_name,ch.name};
        if(remaining.erase(key))entries.push_back(CharacterOrderEntry(ch));
    }
    // Roster-only identities can still use Name, Custom and Last Login.
    // For metadata-dependent modes they sort after fully retrieved characters.
    for(const auto& key:remaining){
        CharacterOrder::Entry entry;entry.key=key;
        if(const auto address=NativeAccounts::ResolveCharacterAddress(key.first,key.second))entry.ref=address->Reference();
        entry.login=AlterEgo::CharacterActivityRuntime::LastLogin(key.first,key.second);
        entries.push_back(std::move(entry));
    }
    std::vector<CharacterOrder::Key> out;
    for(int i:SortCharacterEntries(entries))out.push_back(entries[i].key);
    if(PresentationRevision()==revision){
        if(memo.size()>=16||memoKeys+requested.size()>2048){memo.clear();memoKeys=0;}
        if(requested.size()<=2048){memo.emplace(requested,out);memoKeys+=requested.size();}
    }
    return out;
}
std::vector<std::string> OrderedNames(const std::vector<std::string>& names){
    using namespace AlterEgo;
    std::set<CharacterOrder::Key> keys;
    const auto chars=GW2API::GetCharacters();
    for(const auto& name:names){
        auto owner=GW2API::GetAccountForCharacter(name);
        if(owner.empty()){
            // Legacy/name-only UI records may not have a verified roster yet.
            // Use a unique cached identity for presentation only.
            std::set<std::string> candidates;
            for(const auto& ch:*chars)if(ch.name==name&&!ch.account_name.empty())candidates.insert(ch.account_name);
            if(candidates.size()==1)owner=*candidates.begin();
        }
        keys.emplace(owner,name);
    }
    std::vector<std::string> out;
    for(const auto& key:OrderedKeys(keys))out.push_back(key.second);
    return out;
}

void Rebuild(const Roster& charsSnapshot) {
    std::vector<AlterEgo::CharacterOrder::Entry> entries;
    entries.reserve(charsSnapshot->size());
    for(const auto& ch:*charsSnapshot)entries.push_back(CharacterOrderEntry(ch));
    g_CharDisplayOrder=SortCharacterEntries(entries);
    g_CharOrderRoster=charsSnapshot;
    g_CharOrderAccounts=OrderedCharacterAccounts();
    g_CharOrderPreferenceRevision=AlterEgo::NativeAccounts::CustomOrderRevision();
    if(g_CharSortMode==CharacterOrder::LastLogin)g_CharLastLoginSortDirty=false;
}

// Numeric indices are valid only for the roster they were built from. A data
// refresh with unchanged identities/sort keys does not require a re-sort.
void Ensure(const Roster& roster){
    const auto previous=g_CharOrderRoster.lock();
    bool changed=!previous||previous->size()!=roster->size()||
        g_CharOrderAccounts!=OrderedCharacterAccounts()||
        (g_CharSortMode==CharacterOrder::Custom&&g_CharOrderPreferenceRevision!=AlterEgo::NativeAccounts::CustomOrderRevision())||
        (g_CharSortMode==CharacterOrder::LastLogin&&g_CharLastLoginSortDirty);
    if(!changed&&previous!=roster){
        for(size_t i=0;i<roster->size();++i){
            const auto& a=(*previous)[i];const auto& b=(*roster)[i];
            if(a.name!=b.name||a.account_name!=b.account_name||
                (g_CharSortMode==CharacterOrder::Custom&&(a.created!=b.created||a.profession!=b.profession||a.race!=b.race))){changed=true;break;}
        }
    }
    if(!changed){g_CharOrderRoster=roster;return;}
    Rebuild(roster);
}


// Character sort persistence
bool SaveConfig(PreferenceWriter write) {
    if(!AlterEgo::Settings::Qualified(g_CharSortRestore))return false;
    const std::string path = "char_sort.json";
    nlohmann::json j;
    j["sort_mode"] = g_CharSortMode;
    j["sort_ascending"] = g_CharSortAscending;
    return write(path,j,g_CharSortRestore);
}

void LoadConfig() {
    g_CharSortMode = AlterEgo::CharacterOrder::DefaultMode;
    g_CharSortAscending = AlterEgo::CharacterOrder::DefaultDirection;
    const std::string path = "char_sort.json";
    g_CharSortRestore=AlterEgo::Settings::RestoreDocument([&]{
        return AlterEgo::Settings::Load(AlterEgo::GW2API::GetDataDirectory(),path);
    },[&](const nlohmann::json& j){
        if (j.contains("sort_mode")) g_CharSortMode = j["sort_mode"].get<int>();
        if (j.contains("sort_ascending")) g_CharSortAscending = j["sort_ascending"].get<bool>();
        AlterEgo::CharacterOrder::NormalizePreference(g_CharSortMode,g_CharSortAscending);
        if(const auto staged=j.find("custom_order_refs");staged!=j.end()){
            const auto ranks=AlterEgo::CharacterOrder::DecodeRanks(*staged);
            if(AlterEgo::NativeAccounts::StageCustomOrder(ranks))
                AlterEgo::Settings::AcknowledgeStagedOrder(AlterEgo::GW2API::GetDataDirectory(),*staged);
        }
    });
}


const std::vector<int>& DisplayOrder(){return g_CharDisplayOrder;}
Roster CurrentRoster(){return g_CharOrderRoster.lock();}
void InvalidateRoster(){g_CharOrderRoster.reset();}
void MarkLoginChanged(){g_CharLastLoginSortDirty=true;}
int Mode(){return g_CharSortMode;}
bool Direction(){return g_CharSortAscending;}
void SetMode(int mode){g_CharSortMode=mode;g_CharSortAscending=CharacterOrder::DefaultDirection;}
void SetDirection(bool direction){g_CharSortAscending=direction;}
void ResetRestoreQualification(){g_CharSortRestore=Settings::RestoreState::Unavailable;}
void MoveCustom(int source,int destination,const std::string& account,const Roster& roster){
    const auto& characters=*roster;
if (source != destination && source >= 0 && source < (int)g_CharDisplayOrder.size()) {
    int movedIdx = g_CharDisplayOrder[source];
    g_CharDisplayOrder.erase(g_CharDisplayOrder.begin() + source);
    int finalPos = (source < destination) ? destination - 1 : destination;
    if (finalPos > (int)g_CharDisplayOrder.size())
        finalPos = (int)g_CharDisplayOrder.size();
    g_CharDisplayOrder.insert(g_CharDisplayOrder.begin() + finalPos, movedIdx);
    // Update custom order
    std::vector<AlterEgo::CharacterIdentity::Address> ordered;
    for(int idx:g_CharDisplayOrder)if(characters[idx].account_name==account)
        if(const auto address=CharacterAddressFor(characters[idx]))ordered.push_back(*address);
    if(!AlterEgo::NativeAccounts::SaveCustomOrder(account,ordered)&&APIDefs)
        APIDefs->GUI_SendAlert("Could not save character order.");
    Rebuild(roster);
}

}
}
uint64_t CharacterPresentationOrderRevision(){return AlterEgo::CharacterRosterOrder::PresentationRevision();}
std::vector<std::pair<std::string,std::string>> OrderedCharacterKeys(const std::set<std::pair<std::string,std::string>>& keys){
    return AlterEgo::CharacterRosterOrder::OrderedKeys(keys);
}
std::vector<std::string> OrderedCharacterNames(const std::vector<std::string>& names){
    return AlterEgo::CharacterRosterOrder::OrderedNames(names);
}
