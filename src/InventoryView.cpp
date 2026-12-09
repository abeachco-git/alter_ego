#include <windows.h>
#include "NativeAccounts.h"
#include "InventorySource.h"
#include "StartupPersonalCore.h"
#include "PublicCurrencyOwner.h"
#include "InventoryPhysicalCore.h"
#include "InventorySearchCore.h"
#include "InventoryPresentationCore.h"
#include "CharacterOrderCore.h"
#include "AddonShared.h"
#include "ItemDefinitionTypes.h"
#include "TooltipCore.h"
#include "UIControls.h"
#include "InventoryGroupCore.h"
#include "CatalogPresentation.h"
#include "CatalogEquipmentFilters.h"
#include "GW2API.h"
#include "AutoRefreshPolicy.h"
#include "CharacterActivity.h"
#include "RefreshUI.h"
#include "AcquisitionRuntime.h"
#include "Commerce.h"
#include "CommercePriceCore.h"
#include "ChatLink.h"
#include <algorithm>
#include <chrono>
#include <memory>
#include <map>
#include <sstream>
#include <utility>

namespace AlterEgo::NativeAccounts {
namespace {
using namespace NativeInventory;
using View=InventorySource::ReadModel;
using InventorySource::Account;
using InventorySource::ScopeKey;
using InventorySource::Now;
using InventorySource::ScopePermitted;
using InventorySource::Display;
using InventorySource::SelectedAccounts;
// Render-thread state, distinct from the account owner's immutable publication.
struct InventoryViewState {
    uint32_t revealItem=0;
    InventoryNavigation navigation;
    std::set<std::string> expandedInventoryGroups;
    bool groupRevealPending=false;
    int searchFocusFrames=0;
    // Render-thread preferences, persisted in the ordinary settings file.
    InventoryPreferences inventoryPreferences;
    std::string physicalContextStorage;
};
InventoryViewState inventoryView;
// Source declared first: borrowed rows/layouts retire before their owner.
struct InventoryPresentationState {
    std::shared_ptr<const View> source;
    InventorySearchKey prevKey;
    std::vector<InventorySearchGroup> groups;
    uint64_t projectionRevision=0,lastVisit=0;
    GroupTree tree;
    uint64_t treeProjection=0,treeRevision=0,treeOrderRevision=0,candidateProjection=0;
    std::vector<CharacterOrder::Key> treeCharacterOrder;
    std::vector<std::string> treeAccountOrder;
    std::set<CharacterOrder::Key> candidateCharacters;
    std::map<std::pair<size_t,std::string>,int64_t> groupCounts;
    std::map<size_t,std::string> firstGroup;
    std::map<std::string,GroupPath> physicalPaths;
    std::vector<std::string> storageOrder;
    std::vector<GroupLine> visibleLines;
    uint64_t visibleRevision=0;
    std::set<std::string> visibleExpansion;
    bool visibleForced=false;
    std::string layoutKey,matchPath;
    std::vector<PhysicalSection> layout;
    uint64_t matchRevision=0;
    bool walletAlphabetical=false;
    PhysicalMatchProjection matches;
    uint32_t locationItem=0;
    uint64_t locationOrder=0;
    std::string locationAccount;
    std::vector<PreparedCharacterLocations> locations;
    int64_t personalTotal=0,observedTotal=0,sharedTotal=0;
    bool locationGuildEligible=false;
    std::map<std::string,int64_t> selectedGuildCounts;
    std::map<CharacterOrder::Key,int64_t> selectedLoadTargets;
    uint32_t selectedCurrency=0;
    std::string currencyAccount;
    int64_t currencyTotal=0;
    std::vector<const WalletRow*> currencyRows;
    uint64_t professionRevision=~uint64_t(0);
    std::map<CharacterOrder::Key,std::string> professions;
    int mode=-1;
};
std::optional<InventoryPresentationState> inventoryPresentation;
// Index-only reuse shared by selected Inventory and Compare availability.
// Keep no strong ownership and bound the number of retained item projections.
struct LocationOrderMemo {
    std::weak_ptr<const View> source;
    uint64_t revision=0;
    size_t indices=0;
    std::map<uint32_t,std::vector<size_t>> items;
};
LocationOrderMemo locationOrderMemo;

GroupPath IdentityGroupPath(const View& v,const std::string& account,const std::string& name,const std::string& scope){
    GroupPath path{account,name,scope};
    if(name.empty())return path;
    const auto a=v.bindings.find(account);
    if(a!=v.bindings.end()){
        const auto b=a->second.find(name);
        if(b!=a->second.end())path.identity=GroupIdentity(b->second);
    }
    return path;
}
std::string CharacterFilterLabel(const View& v,const CharacterIdentity::Selection& selection){
    std::string label=selection.name;
    if(v.accounts.size()>1)for(const auto& a:v.accounts)if(a.id==selection.ref.account){
        label+=" ("+(a.label.empty()?a.name:a.label)+")";break;
    }
    return label;
}
// Keep the published index immutable. Order only the requested presentation
// subset, with numeric stack order retained inside each storage group.
static std::vector<size_t> OrderedLocationRows(const View& v,const std::vector<size_t>& indices){
    std::set<CharacterOrder::Key> keys;
    for(auto i:indices){const auto& s=v.inventory.rows[i].slot;if(!s.character.empty())keys.emplace(s.account,s.character);}
    const auto ranks=CharacterOrder::Ranks(OrderedCharacterKeys(keys));
    std::map<std::string,size_t> accounts;
    for(const auto& id:OrderedCharacterAccounts())accounts.emplace(id,accounts.size());
    for(const auto& a:v.accounts)accounts.emplace(a.id,accounts.size());
    auto rank=[&](const std::string& id){auto it=accounts.find(id);return it==accounts.end()?accounts.size():it->second;};
    auto out=indices;
    std::stable_sort(out.begin(),out.end(),[&](size_t i,size_t j){
        const auto& a=v.inventory.rows[i].slot;const auto& b=v.inventory.rows[j].slot;
        if(a.account!=b.account){auto ar=rank(a.account),br=rank(b.account);return ar!=br?ar<br:a.account<b.account;}
        if(a.character.empty()!=b.character.empty())return a.character.empty();
        if(a.character!=b.character)return ranks.at({a.account,a.character})<ranks.at({b.account,b.character});
        return LocationLess(a,b);
    });
    return out;
}
const std::vector<size_t>& CachedOrderedLocationRows(const std::shared_ptr<const View>& source,
    uint32_t id,uint64_t revision){
    auto& memo=locationOrderMemo;
    const bool same=!memo.source.owner_before(source)&&!source.owner_before(memo.source);
    if(!same||memo.revision!=revision){memo={};memo.source=source;memo.revision=revision;}
    const auto hit=memo.items.find(id);
    if(hit!=memo.items.end())return hit->second;
    const auto found=source->index.find(id);
    static const std::vector<size_t> empty;
    if(found==source->index.end())return empty;
    if(memo.items.size()>=32||memo.indices+found->second.size()>16384){
        memo.items.clear();memo.indices=0;
    }
    auto ordered=OrderedLocationRows(*source,found->second);
    memo.indices+=ordered.size();
    return memo.items.emplace(id,std::move(ordered)).first->second;
}
std::set<std::string> AccessibleGuilds(const View& v,const std::vector<Account>& accounts){
    std::set<std::string> permitted;
    for(const auto& a:accounts)
        if(ScopePermitted(a,"Guild access")&&!v.blockedCredentials.count(a.id))permitted.insert(a.id);
    return VerifiedGuildIds(v.inventory,permitted);
}
std::string GuildLabel(const GuildRow& g){
    return (g.name.empty()?g.id:g.name)+(g.tag.empty()?"":" ["+g.tag+"]");
}
void InventoryItemCopyActions(uint32_t id,const std::string& name,const std::string& chat,bool currency=false){
    CopyNameMenuItem(name);
    if(!currency){
        if(!chat.empty())CopyNativeLinkMenuItem(chat);
        else CopyEntityChatLink(AlterEgo::LINK_ITEM,id);
    }
}
void ItemMenu(uint32_t id,const std::string& name,const std::string& chat,const std::map<std::pair<std::string,std::string>,int64_t>& targets={},bool currency=false){
    if(!ImGui::BeginPopupContextItem("##inventory_item_actions"))return;
    UI::MenuSectionHeading(name.c_str());ImGui::Separator();
    InventoryItemCopyActions(id,name,chat,currency);
    ReferenceWikiSearchAction(name);
    if(FastLoadActionsEnabled()&&!targets.empty()){
        ImGui::Separator();
        if(targets.size()==1){
            const auto& [key,count]=*targets.begin();(void)count;
            RenderCharacterLoadMenu(("Load Character - "+key.second).c_str(),key.second,key.first);
        }else if(UI::BeginActionMenu("Load Character",UI::MenuIcon::Open)){
            std::set<CharacterOrder::Key> keys;
            for(const auto& target:targets)keys.insert(target.first);
            for(const auto& key:OrderedCharacterKeys(keys)){
                const auto count=targets.at(key);
                ImGui::PushID(key.first.c_str());ImGui::PushID(key.second.c_str());
                RenderCharacterLoadMenu((key.second+" x"+std::to_string(count)).c_str(),key.second,key.first);
                ImGui::PopID();ImGui::PopID();
            }
            ImGui::EndMenu();
        }
    }
    ImGui::EndPopup();
}
void AddFacetChips(UI::FilterChips& chips,const std::string& key,std::set<std::string>& values){
    auto* target=&values;
    for(const auto& value:values)chips.push_back({key+"/"+value,value,[target,value]{target->erase(value);}});
}
std::vector<std::pair<std::string,std::string>> Choices(const std::set<std::string>& values){
    std::vector<std::pair<std::string,std::string>> out;
    for(const auto& value:values)out.emplace_back(value,value);
    return out;
}
}
void ResetInventoryPresentation(){inventoryPresentation.reset();locationOrderMemo={};}
void RevealItem(uint32_t id){inventoryView.revealItem=id;}
void RenderItemAvailability(uint32_t id,const std::string& account,const std::string& character,int64_t stat){
    auto v=InventorySource::Read();if(account.empty()){ImGui::TextDisabled("Target account not verified");return;}
    const auto it=v->index.find(id);if(it==v->index.end()){ImGui::TextDisabled("No cached locations (not proof of absence)");return;}
    const auto f=v->inventory.flags.count(id)?v->inventory.flags.at(id):ItemFlags{};
    for(auto i:CachedOrderedLocationRows(v,id,CharacterPresentationOrderRevision())){
        const auto& r=v->inventory.rows[i];const auto& s=r.slot;
        const auto a=std::find_if(v->accounts.begin(),v->accounts.end(),[&](const Account& a){return a.id==s.account;});
        if(a==v->accounts.end())continue;
        if(v->accounts.size()==1&&s.account!=account)continue;
        std::string label=LocationLabel(s);
        if(v->accounts.size()>1)label=Display(*a)+" / "+label;
        std::string status;
        const auto warning=InventorySource::RetainedWarning(*v,s.account,s.scope,s.character,r.captured);
        if(*warning)status=warning;
        else if(!InventorySource::IsFresh(*v,r))status="Stock eligibility unverified";
        else if(UsableLoose(s,account,character,f,true,stat))status="In loose stock";
        else if(EquippedBagObservation(s))status="Equipped bag / verify reuse";
        else if(s.account!=account&&s.binding==Binding::Unbound&&f.known&&!f.accountBound&&!f.soulbound&&s.scope!="Equipment"&&s.scope!="Delivery box")status="Potentially transferable";
        else if(s.scope=="Legendary Armory")status="Armory ownership; check eligibility";
        else if(InstalledObservation(s))status="Installed observation; verify reuse";
        else if(s.scope=="Equipment")status="Equipped elsewhere / verify reuse";
        else if(s.binding==Binding::Account||s.binding==Binding::Character)status="Restricted or stat mismatch";
        else status="Accessibility unverified";
        ImGui::TextWrapped("%s x%lld - %s",label.c_str(),static_cast<long long>(s.count),status.c_str());
        if(!s.character.empty()){
            ImGui::PushID(static_cast<int>(i));
            UI::EntityContext("##item_location_character",[&]{
                RenderCharacterIdentityMenuActions(s.character,s.account,true,"Copy Character Name");
            });
            ImGui::PopID();
        }
    }
}
InventoryPreferences GetInventoryPreferences(){return inventoryView.inventoryPreferences;}
void SetInventoryPreferences(const InventoryPreferences& value){
    if(!ValidInventoryPresentation(value.presentation))return;
    if(inventoryView.inventoryPreferences.presentation!=value.presentation){
        inventoryView.groupRevealPending=inventoryView.navigation.item!=0;inventoryView.physicalContextStorage.clear();
    }
    inventoryView.inventoryPreferences=value;
}
std::string InventoryContextStorage(){return inventoryView.inventoryPreferences.presentation==2?inventoryView.physicalContextStorage:std::string{};}
void RequestInventorySearchFocus(){inventoryView.searchFocusFrames=2;}
void CancelInventorySearchFocus(){inventoryView.searchFocusFrames=0;}
InventoryNavigation CaptureInventoryNavigation(){return inventoryView.navigation;}
void RestoreInventoryNavigation(const InventoryNavigation& state){inventoryView.navigation=state;inventoryView.revealItem=0;inventoryView.groupRevealPending=state.item!=0;}
std::set<std::string> InventoryExpandedGroups(){return inventoryView.expandedInventoryGroups;}
void SetInventoryExpandedGroups(const std::set<std::string>& value){
    inventoryView.expandedInventoryGroups.clear();
    for(const auto& key:value)if(!key.empty()&&key.size()<=1024&&inventoryView.expandedInventoryGroups.size()<4096)inventoryView.expandedInventoryGroups.insert(key);
}
std::string RevealAccount(uint32_t id,const std::string& selectedAccount){
    auto v=InventorySource::Read();if(v->accounts.size()<2||selectedAccount.empty())return selectedAccount;
    auto it=v->index.find(id);if(it==v->index.end())return selectedAccount;
    bool selectedHas=false,otherHas=false;
    for(auto n:it->second){
        const auto& owner=v->inventory.rows[n].slot.account;
        if(owner==selectedAccount)selectedHas=true;
        else if(std::any_of(v->accounts.begin(),v->accounts.end(),[&](const Account& a){return a.id==owner;}))otherHas=true;
    }
    return !selectedHas&&otherHas?std::string{}:selectedAccount;
}
// This read-only loading-state panel uses the same search field and location
// labels as Inventory. It deliberately never enters ownership/price logic.
void RenderStartupInventory(const StartupPersonalSnapshot& snapshot,const std::string& selectedAccount,StartupInventoryBrowse& browse,bool focus){
    if(snapshot.accounts.empty()){
        ImGui::TextDisabled("Link an account in Nexus > Alter Ego options to browse Inventory.");return;
    }
    ImGui::TextWrapped("Cached observations only. Item names, equipment, stock eligibility and prices initialize separately.");
    UI::SearchField("startup_inventory","Search cached item or currency ID",browse.query,
        ImGui::GetContentRegionAvail().x,focus?1:0);
    browse.Prepare(snapshot,selectedAccount);
    ImGui::Text("%zu recorded locations / balances",browse.matches.size());
    if(browse.matches.empty()){
        ImGui::TextDisabled("No matching recorded observations. Unretrieved scopes are not verified empty.");
        return;
    }
    const int64_t now=Now();
    if(ImGui::BeginTable("startup_inventory_rows",4,ImGuiTableFlags_Resizable|ImGuiTableFlags_RowBg|
        ImGuiTableFlags_BordersInnerV|ImGuiTableFlags_ScrollY)){
        ImGui::TableSetupColumn("ID");ImGui::TableSetupColumn("Location");
        ImGui::TableSetupColumn("Recorded");ImGui::TableSetupColumn("Last retrieval");
        ImGui::TableHeadersRow();
        ImGuiListClipper clipper;clipper.Begin(static_cast<int>(browse.matches.size()));
        while(clipper.Step())for(int i=clipper.DisplayStart;i<clipper.DisplayEnd;++i){
            const auto& row=snapshot.observations[browse.matches[i]];
            ImGui::TableNextRow();ImGui::TableNextColumn();
            ImGui::Text("%s #%u",row.currency?"Currency":"Item",row.id);
            ImGui::TableNextColumn();
            if(snapshot.accounts.size()>1&&selectedAccount.empty()){
                const auto a=std::find_if(snapshot.accounts.begin(),snapshot.accounts.end(),[&](const auto& entry){return entry.id==row.account;});
                if(a!=snapshot.accounts.end())ImGui::Text("%s / %s",Display(*a).c_str(),row.location.c_str());
                else ImGui::TextUnformatted(row.location.c_str());
            }else ImGui::TextUnformatted(row.location.c_str());
            ImGui::TableNextColumn();
            if(row.currency&&row.id==1)ImGui::Text("%lldg %llds %lldc",static_cast<long long>(row.count/10000),
                static_cast<long long>(row.count/100%100),static_cast<long long>(row.count%100));
            else ImGui::Text("%lld",static_cast<long long>(row.count));
            ImGui::TableNextColumn();
            const auto age=RefreshStatus::Age(row.captured,now);
            if(row.warning.empty())ImGui::TextUnformatted(age.c_str());
            else ImGui::Text("%s (%s)",age.c_str(),row.warning.c_str());
            if(!row.warning.empty()&&ImGui::IsItemHovered())UI::Hint(row.warning.c_str());
        }
        ImGui::EndTable();
    }
}
void RenderInventory(const std::string& selectedAccount,const std::function<void()>& saveSettings,float& listWidth,uint64_t visit){
    auto v=InventorySource::Read();
    if(!Ready()){ResetInventoryPresentation();RenderSpinner("Loading linked accounts...");return;}
    if(v->accounts.empty()){ResetInventoryPresentation();ImGui::TextDisabled("Link an account in Nexus > Alter Ego options to browse Inventory.");return;}
    if(!inventoryPresentation||inventoryPresentation->source!=v||
       inventoryPresentation->mode!=inventoryView.inventoryPreferences.presentation){
        inventoryPresentation.reset();
        inventoryPresentation.emplace();
        inventoryPresentation->source=v;
        inventoryPresentation->mode=inventoryView.inventoryPreferences.presentation;
    }
    auto& prepared=*inventoryPresentation;
    const auto orderRevision=CharacterPresentationOrderRevision();
    const auto professionRevision=GW2API::GetCharacterDataRevision();
    if(prepared.professionRevision!=professionRevision){
        prepared.professions.clear();
        const auto roster=GW2API::GetCharacters();
        for(const auto& ch:*roster)prepared.professions.emplace(CharacterOrder::Key{ch.account_name,ch.name},ch.profession);
        prepared.professionRevision=professionRevision;
    }
    const auto professionForKey=[&](const std::string& account,const std::string& name)->std::string{
        const auto it=prepared.professions.find({account,name});
        return it==prepared.professions.end()?std::string{}:it->second;
    };
    auto& nav=inventoryView.navigation;
    auto& query=nav.query;auto& scope=nav.scope;auto& binding=nav.binding;
    auto& rarity=nav.rarity;auto& type=nav.type;auto& characterFilter=nav.characters;
    const bool physical=inventoryView.inventoryPreferences.presentation==2,grouped=inventoryView.inventoryPreferences.presentation!=0;
    auto& equipment=nav.equipment;
    inventoryView.physicalContextStorage.clear();
    auto& transfer=nav.transfer;
    if(inventoryView.revealItem){
        nav.item=inventoryView.revealItem;nav.currency=false;nav.group.clear();inventoryView.groupRevealPending=grouped;query=std::to_string(inventoryView.revealItem);inventoryView.revealItem=0;
        scope.clear();binding.clear();rarity.clear();type.clear();characterFilter.clear();
        equipment={};transfer=0;
    }
    const bool multi=v->accounts.size()>1,all=multi&&selectedAccount.empty();
    const auto accounts=SelectedAccounts(*v,selectedAccount);
    const auto allowed=[&](const std::string& id){return std::any_of(accounts.begin(),accounts.end(),[&](const Account& a){return a.id==id;});};
    if(accounts.empty()){ResetInventoryPresentation();ImGui::TextDisabled("Select a linked account to browse.");return;}
    const auto accessibleGuilds=AccessibleGuilds(*v,accounts);
    if(scope=="Guild bank"&&accessibleGuilds.empty())scope.clear();
    InventorySource::PollVisibleDemand(selectedAccount,scope=="Guild bank"?"Guild bank":"Items",
        WalletMatchesSelection(scope,!characterFilter.empty(),binding,rarity,type,transfer!=0)&&equipment.Matches(type,"Currency"),
        GuildMatchesSelection(scope,!characterFilter.empty(),transfer!=0));
    const UI::SplitPanel split(listWidth,420.f,200.f,240.f);
    AlterEgo::UI::BeginChild("InventoryList",ImVec2(split.left,0),true);
    ProjectCharacters(characterFilter,v->bindings,v->credentialEpoch);
    const auto previousQuery=query;
    const int focusSearch=inventoryView.searchFocusFrames;
    if(focusSearch>0)--inventoryView.searchFocusFrames;
    UI::SearchToolbar("native_inventory","Search items, currencies, ID or link",query,
        [&]{
            UI::FilterChips c;
            for(const auto& [ref,selection]:characterFilter)
                c.push_back({"character/"+ref.account+"/"+std::to_string(ref.id),CharacterFilterLabel(*v,selection),
                    [ref]{inventoryView.navigation.characters.erase(ref);}});
            if(!scope.empty())c.push_back({"scope",scope,[&]{scope.clear();}});
            AddFacetChips(c,"binding",binding);
            for(const auto& value:type)c.push_back({"type/"+value,CatalogEquipment::CategoryDisplayLabel(value),[&type,&equipment,value]{type.erase(value);equipment.Prune(type);}});
            AddFacetChips(c,"armor_weight",equipment.weight);
            AddFacetChips(c,"armor_type",equipment.armorType);
            AddFacetChips(c,"weapon_type",equipment.weaponType);
            AddFacetChips(c,"rarity",rarity);
            if(transfer)c.push_back({"transfer","Potentially transferable",[&]{transfer=0;}});
            return c;
        },
        [&]{
            std::vector<CharacterIdentity::Address> candidates;
            for(const auto& a:accounts){
                const auto it=v->bindings.find(a.id);
                if(it!=v->bindings.end())for(const auto& [name,b]:it->second)
                    candidates.push_back({a.id,name,b,v->credentialEpoch});
            }
            RenderCharacterMultiFilter("Character",characterFilter,candidates);
            std::vector<std::string> storageOptions={"Bank","Shared inventory","Materials","Bags","Equipment","Legendary Armory","Delivery box","Wallet"};
            if(!accessibleGuilds.empty())storageOptions.push_back("Guild bank");
            UI::FilterChoice("Storage",scope,storageOptions);
            UI::MultiFilterChoice("Binding",binding,Choices({"Unknown","Unbound","Account bound","Character bound"}));
            std::set<std::string> types=type;types.insert("Currency");
            for(const auto& r:v->inventory.rows)if(allowed(r.slot.account)&&!r.type.empty())types.insert(r.type);
            for(const auto& id:accessibleGuilds){auto g=v->inventory.guilds.find(id);if(g!=v->inventory.guilds.end())for(const auto& r:g->second.rows)if(!r.type.empty())types.insert(r.type);}
            auto categoryOptions=Choices(types);
            for(auto& option:categoryOptions)option.second=CatalogEquipment::CategoryDisplayLabel(option.first);
            if(UI::MultiFilterChoice("Category",type,categoryOptions))equipment.Prune(type);
            const auto options=[](const std::vector<std::string>& ordered,const std::set<std::string>& observed){
                std::vector<std::pair<std::string,std::string>> result;
                for(const auto& value:ordered)result.emplace_back(value,value);
                for(const auto& value:observed)if(!value.empty()&&std::find(ordered.begin(),ordered.end(),value)==ordered.end())result.emplace_back(value,value);
                return result;
            };
            std::set<std::string> weights=equipment.weight,armorTypes=equipment.armorType,weapons=equipment.weaponType;
            const auto collect=[&](const Row& r){
                if(r.type=="Armor"){weights.insert(r.armorWeight);armorTypes.insert(r.subtype);}
                if(r.type=="Weapon")weapons.insert(CatalogEquipment::TypeKey(r.type,r.subtype));
            };
            for(const auto& r:v->inventory.rows)if(allowed(r.slot.account))collect(r);
            for(const auto& id:accessibleGuilds){auto g=v->inventory.guilds.find(id);if(g!=v->inventory.guilds.end())for(const auto& r:g->second.rows)collect(r);}
            if(CatalogEquipment::Allows(type,"Armor")){
                UI::MultiFilterChoice("Armor weight",equipment.weight,options(CatalogEquipment::ArmorWeights(),weights));
                UI::MultiFilterChoice("Armor type",equipment.armorType,options(CatalogEquipment::ArmorTypes(),armorTypes));
            }
            if(CatalogEquipment::Allows(type,"Weapon"))
                UI::MultiFilterChoice("Weapon type",equipment.weaponType,options(CatalogEquipment::WeaponTypes(),weapons));
            UI::MultiFilterChoice("Rarity",rarity,{{"Junk","Junk"},{"Basic","Basic"},{"Fine","Fine"},{"Masterwork","Masterwork"},{"Rare","Rare"},{"Exotic","Exotic"},{"Ascended","Ascended"},{"Legendary","Legendary"}});
            const char* transferOptions[]={"All","Potentially transferable"};
            UI::FilterChoice("Transferability",transfer,transferOptions,2);
        },
        [&]{scope.clear();binding.clear();rarity.clear();type.clear();characterFilter.clear();equipment={};transfer=0;},nullptr,nullptr,focusSearch);
    // Preserve typed selection while it still matches the rebuilt projection.
    if(query!=previousQuery)inventoryView.groupRevealPending=false;
    const auto catalogLink=AlterEgo::Search::ParseCatalogLink(query);
    auto tokens=catalogLink.active?std::vector<std::string>{}:Skinventory::Search::Words(query);
    // Explicit Find in Inventory inventoryView.navigation can reveal even an unusually short ID.
    const bool canSearch=catalogLink.active||Skinventory::Search::HasMinimumQuery(tokens)||
        (nav.item!=0&&query==std::to_string(nav.item));
    const auto selectedCharacters=ProjectCharacters(characterFilter,v->bindings,v->credentialEpoch);
    const bool canBrowse=CanBrowseItems(selectedCharacters.restricted,!scope.empty(),
        !binding.empty(),!rarity.empty(),!type.empty()||equipment.Active(),false,false,transfer!=0);
    const bool guildEligible=GuildMatchesSelection(scope,selectedCharacters.restricted,transfer!=0);
    const bool showResults=grouped||canSearch||canBrowse;
    if(!showResults)ImGui::TextWrapped("Enter at least 3 characters or select a filter to browse inventory.");
    if(!canSearch){
        if(showResults&&!tokens.empty())ImGui::TextDisabled("Enter 3 characters to narrow these results.");
        tokens.clear();
    }
    // Cache the filtered aggregate: rebuild only on a new projection or changed controls.
    using Group=InventorySearchGroup;
    const auto walletFresh=[&](const WalletRow& w){return InventorySource::IsStoredScopeUsable(*v,w.account,"Wallet");};
    const auto currencyName=InventoryCurrencyName;
    const auto quantityText=[](uint32_t id,bool currency,int64_t count){if(currency&&id==1)return std::to_string(count/10000)+"g "+std::to_string(count/100%100)+"s "+std::to_string(count%100)+"c";return std::to_string(count);};
    auto& prevKey=prepared.prevKey;auto& groups=prepared.groups;
    auto& projectionRevision=prepared.projectionRevision;auto& lastVisit=prepared.lastVisit;
    const int64_t freshnessBucket=transfer?Now()/10:0;
    if(lastVisit!=visit||!prevKey.Matches(showResults,physical,selectedAccount,tokens,scope,
        binding,rarity,type,selectedCharacters,0,0,transfer,freshnessBucket,catalogLink,equipment)){
        // Source is held by the page owner for every borrowed row.
        auto next=SearchInventory(v->inventory,accessibleGuilds,selectedCharacters,scope,binding,rarity,type,
            tokens,0,0,transfer!=0,showResults,physical,allowed,
            [&](const Row& row){return InventorySource::IsFresh(*v,row);},InventorySource::IsGuildFresh,walletFresh,catalogLink,equipment);
        prevKey={showResults,physical,selectedAccount,tokens,scope,binding,rarity,type,selectedCharacters,
            0,0,transfer,freshnessBucket,catalogLink,equipment};
        groups=std::move(next);lastVisit=visit;++projectionRevision;
    }
    const auto metaFor=[&](uint32_t id)->const ItemPresentation*{
        const auto it=v->inventory.metadata.find(id);return it==v->inventory.metadata.end()?nullptr:&it->second;
    };
    const auto loadTargets=[&](uint32_t id){
        std::map<std::pair<std::string,std::string>,int64_t> out;
        const auto it=v->index.find(id);if(it!=v->index.end())for(auto idx:it->second){
            const auto& slot=v->inventory.rows[idx].slot;
            if(allowed(slot.account)&&!slot.character.empty())out[{slot.account,slot.character}]+=slot.count;
        }
        return out;
    };
    int bulkExpansion=-1;
    const bool forceExpand=catalogLink.active||!tokens.empty();
    if(showResults){
        ImGui::Text("%zu matching results",groups.size());
        if(grouped)UI::ExpansionItemContext("##inventory_count_expansion",true,!forceExpand,[&](bool open){bulkExpansion=open?1:0;});
        ImGui::Separator();
        if(groups.empty())ImGui::TextDisabled("%s",InventorySource::Busy()?"Refreshing inventory...":"No matching cached items or currencies.");
    }
    auto selected=std::find_if(groups.begin(),groups.end(),[&](const Group& x){return x.id==nav.item&&x.currency==nav.currency;});
    // A temporarily missing identity group is not permission to select another owner.
    if(!physical&&selected==groups.end()&&nav.group.rfind("identity:",0)!=0){nav.item=0;nav.currency=false;nav.group.clear();inventoryView.groupRevealPending=false;}

    // Derive group buckets from the same filtered aggregate, not a second scan
    // or filter implementation. Rebuild only on a projection/character-order change.
    auto& tree=prepared.tree;
    auto& treeProjection=prepared.treeProjection;auto& treeRevision=prepared.treeRevision;
    auto& treeCharacterOrder=prepared.treeCharacterOrder;auto& treeAccountOrder=prepared.treeAccountOrder;
    auto& candidateProjection=prepared.candidateProjection;auto& candidateCharacters=prepared.candidateCharacters;
    auto& groupCounts=prepared.groupCounts;auto& firstGroup=prepared.firstGroup;
    auto& physicalPaths=prepared.physicalPaths;auto& storageOrder=prepared.storageOrder;
    auto& visibleLines=prepared.visibleLines;auto& visibleRevision=prepared.visibleRevision;
    auto& visibleExpansion=prepared.visibleExpansion;auto& visibleForced=prepared.visibleForced;
    const auto eligibleBranch=[&](const GroupNode& node){return !physical||!physicalPaths.count(node.key);};
    const auto setAllGroups=[&](bool open){if(tree.SetAll(inventoryView.expandedInventoryGroups,open,eligibleBranch))saveSettings();};
    if(grouped){
        if(candidateProjection!=projectionRevision){
            candidateProjection=projectionRevision;candidateCharacters.clear();
            for(const auto& g:groups)for(const auto* r:g.locations)
                if(!r->slot.character.empty())candidateCharacters.emplace(r->slot.account,r->slot.character);
            if(physical)for(const auto& a:accounts){
                const auto it=v->bindings.find(a.id);
                if(it!=v->bindings.end())for(const auto& [name,b]:it->second)
                    if(selectedCharacters.Matches(a.id,name))candidateCharacters.emplace(a.id,name);
            }
        }
        if(treeProjection!=projectionRevision||prepared.treeOrderRevision!=orderRevision){
            const auto characterOrder=OrderedCharacterKeys(candidateCharacters);
            const auto accountOrderKeys=OrderedCharacterAccounts();
            prepared.treeOrderRevision=orderRevision;
            if(treeProjection!=projectionRevision||treeCharacterOrder!=characterOrder||treeAccountOrder!=accountOrderKeys){
            treeProjection=projectionRevision;treeCharacterOrder=characterOrder;treeAccountOrder=accountOrderKeys;++treeRevision;
            visibleLines.clear();tree.Clear();groupCounts.clear();firstGroup.clear();physicalPaths.clear();storageOrder.clear();
            std::map<GroupPath,std::vector<GroupLeaf>> buckets;
            for(size_t i=0;i<groups.size();++i){
                const auto& g=groups[i];std::map<GroupPath,int64_t> counts;
                for(const auto* r:g.locations){const auto& s=r->slot;counts[IdentityGroupPath(*v,s.account,s.character,s.scope)]+=s.count;}
                for(const auto* w:g.balances)counts[{w->account,{},"Wallet"}]+=w->value;
                for(const auto* r:g.guildLocations)counts[GuildGroupPath(r->slot.account)]+=r->slot.count;
                for(const auto& [path,count]:counts)buckets[path].push_back({i,count});
            }
            if(physical){
                for(const auto& a:accounts){
                    for(const auto* dataset:{"Bank","Shared inventory","Materials","Legendary Armory","Delivery box","Wallet"})
                        if(MatchesStorageView(scope,{},dataset,{})&&selectedCharacters.Matches(a.id,{}))
                            buckets.try_emplace(GroupPath{a.id,{},dataset});
                    const auto it=v->bindings.find(a.id);
                    if(it!=v->bindings.end())for(const auto& [name,b]:it->second)
                        for(const auto* dataset:{"Equipment","Bags"})
                            if(MatchesStorageView(scope,{},dataset,name)&&selectedCharacters.Matches(a.id,name))
                                buckets.try_emplace(IdentityGroupPath(*v,a.id,name,dataset));
                }
            }
            std::map<std::string,size_t> accountOrder;
            std::map<std::string,std::string> accountLabels;
            for(const auto& id:accountOrderKeys)accountOrder.emplace(id,accountOrder.size());
            for(const auto& a:accounts){accountOrder.emplace(a.id,accountOrder.size());accountLabels[a.id]=Display(a);}
            std::map<std::string,std::string> guildLabels;
            if(guildEligible)for(const auto& id:accessibleGuilds){
                auto g=v->inventory.guilds.find(id);
                const auto path=GuildGroupPath(id);
                if(g==v->inventory.guilds.end())continue;
                guildLabels[path.account]="Guild Bank / "+GuildLabel(g->second);
                if(physical||(!catalogLink.active&&tokens.empty()&&binding.empty()&&rarity.empty()&&type.empty()&&!equipment.Active()))
                    buckets.try_emplace(path);
            }
            for(const auto& [key,label]:guildLabels){accountOrder.emplace(key,accountOrder.size());accountLabels[key]=label;}
            const auto characterRank=CharacterOrder::Ranks(characterOrder);
            std::vector<GroupPath> paths;
            for(const auto& [path,leaves]:buckets)paths.push_back(path);
            std::sort(paths.begin(),paths.end(),[&](const GroupPath& a,const GroupPath& b){
                if(a.account!=b.account)return accountOrder.at(a.account)<accountOrder.at(b.account);
                if(a.character.empty()!=b.character.empty())return a.character.empty();
                if(a.character!=b.character){
                    return characterRank.at({a.account,a.character})<characterRank.at({b.account,b.character});
                }
                const auto ar=StorageRank(a.storage),br=StorageRank(b.storage);
                return ar!=br?ar<br:a.storage<b.storage;
            });
            for(const auto& path:paths){
                auto& leaves=buckets.at(path);
                std::sort(leaves.begin(),leaves.end(),[&](const GroupLeaf& a,const GroupLeaf& b){
                    const auto& x=groups[a.item];const auto& y=groups[b.item];
                    return InventoryNameLess(x,y);
                });
                const auto key=GroupKey(path);
                for(const auto& leaf:leaves){groupCounts[{leaf.item,key}]=leaf.count;firstGroup.emplace(leaf.item,key);}
                const bool guild=path.storage=="Guild bank";
                if(physical){
                    physicalPaths.emplace(key,path);storageOrder.push_back(key);
                    tree.Add(path,accountLabels.at(path.account),all&&!guild,{},guild?accountLabels.at(path.account):std::string{},true);
                }else tree.Add(path,accountLabels.at(path.account),all&&!guild,std::move(leaves),guild?accountLabels.at(path.account):std::string{},guild);
            }
        }
        }
        if(!physical&&nav.item&&selected!=groups.end()){
            const size_t i=static_cast<size_t>(selected-groups.begin());
            if(!groupCounts.count({i,nav.group})&&nav.group.rfind("identity:",0)!=0){
                const auto it=firstGroup.find(i);nav.group=it==firstGroup.end()?std::string{}:it->second;
            }
            // A search reveals matching branches without changing saved expansion.
            if(inventoryView.groupRevealPending&&!forceExpand&&!nav.group.empty())tree.Expand(nav.group,inventoryView.expandedInventoryGroups);
        }
        if(physical){
            const auto previousGroup=nav.group;
            if(inventoryView.groupRevealPending&&nav.item&&selected!=groups.end()){
                const auto i=static_cast<size_t>(selected-groups.begin());
                const auto first=firstGroup.find(i);
                if(!groupCounts.count({i,nav.group})&&first!=firstGroup.end())nav.group=first->second;
            }
            if(!physicalPaths.count(nav.group))nav.group=storageOrder.empty()?std::string{}:storageOrder.front();
            if(!nav.group.empty()&&(inventoryView.groupRevealPending||nav.group!=previousGroup||visibleRevision!=treeRevision))
                tree.Expand(nav.group,inventoryView.expandedInventoryGroups);
        }
        if(bulkExpansion>=0&&!forceExpand)setAllGroups(bulkExpansion!=0);
        if(visibleRevision!=treeRevision||visibleExpansion!=inventoryView.expandedInventoryGroups||visibleForced!=forceExpand){
            visibleRevision=treeRevision;visibleExpansion=inventoryView.expandedInventoryGroups;visibleForced=forceExpand;
            visibleLines=tree.Flatten(inventoryView.expandedInventoryGroups,forceExpand);
        }
    }
    AlterEgo::UI::BeginChild("InventoryListScroll",ImVec2(0,0),false);
    if(grouped&&!physical&&inventoryView.groupRevealPending&&nav.item&&selected!=groups.end()){
        const size_t i=static_cast<size_t>(selected-groups.begin());
        for(size_t n=0;n<visibleLines.size();++n){
            const auto& line=visibleLines[n];
            if(line.leaf&&line.leaf->item==i&&line.node->key==nav.group){UI::CatalogScrollToRow(static_cast<int>(n),UI::CatalogRowHeight());break;}
        }
    }
    const bool physicalReveal=physical&&inventoryView.groupRevealPending;
    inventoryView.groupRevealPending=false;
    const auto renderItem=[&](int rowIndex,const Group& group,int64_t count,const std::string& path){
        const bool on=nav.currency==group.currency&&nav.item==group.id&&(!grouped||nav.group==path);
        const auto select=[&](bool clicked){
            if(clicked&&!on){MarkInventoryNavigation();nav.item=group.id;nav.currency=group.currency;nav.group=path;}
        };
        if(group.currency){
            const auto& w=*group.balances.front();
            ImGui::PushID("currency");ImGui::PushID(static_cast<int>(group.id));
            auto hit=UI::CatalogRow(rowIndex,on,0x40000000u|group.id,w.icon,group.name,"",quantityText(group.id,true,count),false,-1,[&]{if(!w.name.empty())UI::DetailTooltip(w.name.c_str(),PlainItemDescription(w.description).c_str());});
            select(hit.clicked);ItemMenu(group.id,group.name,{}, {},true);
            ImGui::PopID();ImGui::PopID();return;
        }
        const auto& row=*(group.locations.empty()?group.guildLocations.front():group.locations.front());
        const auto name=group.name.empty()?"Item #"+std::to_string(group.id):group.name;
        const auto* meta=metaFor(group.id);
        const auto current=GW2API::GetItemInfo(group.id);
        ImGui::PushID(static_cast<int>(group.id));
        const bool guildGroup=grouped&&std::any_of(group.guildLocations.begin(),group.guildLocations.end(),[&](const Row* r){return GroupKey(GuildGroupPath(r->slot.account))==path;});
        const auto amount=grouped?(std::to_string(count)+(guildGroup?" shared":"")):
            (group.shared?std::to_string(count)+" + "+std::to_string(group.shared)+" shared":std::to_string(count));
        auto hit=UI::CatalogRow(rowIndex,on,group.id,current?current->icon_url:meta?meta->icon:"",name,row.rarity,amount,false,-1,[&]{if(!group.name.empty())UI::DetailTooltip(name.c_str(),meta?PlainItemDescription(meta->description).c_str():nullptr,GetSkinRarityColor(row.rarity));});
        select(hit.clicked);
        const bool popup=ImGui::IsPopupOpen("##inventory_item_actions")||ImGui::IsItemClicked(ImGuiMouseButton_Right);
        std::map<std::pair<std::string,std::string>,int64_t> targets;
        if(popup&&FastLoadActionsEnabled()){
            if(!grouped&&group.count>0)targets=loadTargets(group.id);
            else for(const auto* location:group.locations){
                const auto& slot=location->slot;
                if(!slot.character.empty()&&GroupKey(IdentityGroupPath(*v,slot.account,slot.character,slot.scope))==path)
                    targets[{slot.account,slot.character}]+=slot.count;
            }
        }
        ItemMenu(group.id,name,row.chat,targets);
        ImGui::PopID();
    };
    if(!grouped){
        UI::CatalogRows(static_cast<int>(groups.size()),[&](int i){renderItem(i,groups[i],groups[i].count,{});});
    }else{
        bool expansionChanged=false;
        UI::CatalogRows(static_cast<int>(visibleLines.size()),[&](int i){
            const auto& line=visibleLines[i];const auto& node=*line.node;
            const float indent=static_cast<float>(line.depth)*14.f;
            if(indent>0)ImGui::Indent(indent);
            ImGui::PushID(node.key.c_str());
            if(line.leaf)renderItem(i,groups[line.leaf->item],line.leaf->count,node.key);
            else if(physical&&physicalPaths.count(node.key)){
                if(UI::CatalogBranchRow(i,false,node.label,{},true,nav.group==node.key)&&nav.group!=node.key){
                    MarkInventoryNavigation();nav.group=node.key;nav.item=0;nav.currency=false;
                }
            }else{
                const auto profession=node.character.empty()?std::string{}:professionForKey(node.account,node.character);
                std::function<void(ImDrawList*,ImVec2,ImVec2)> decorate;
                if(!profession.empty())decorate=[&](ImDrawList* d,ImVec2 a,ImVec2 b){DrawInventoryCharacterLabel(d,a,b,profession,node.label);};
                const bool open=GroupBrowse::Expanded(inventoryView.expandedInventoryGroups,node.key,false,forceExpand);
                if(UI::CatalogBranchRow(i,open,node.label,decorate)&&GroupBrowse::Toggle(inventoryView.expandedInventoryGroups,node.key,forceExpand))expansionChanged=true;
                UI::EntityContext("##inventory_character_group",[&]{
                    if(!node.character.empty()){
                        RenderCharacterIdentityMenuActions(node.character,node.account,true,"Copy Character Name");
                        ImGui::Separator();
                    }
                    UI::ExpansionActions(false,!forceExpand,[&](bool open){
                        expansionChanged=GroupBrowse::SetBranch(inventoryView.expandedInventoryGroups,node,open,eligibleBranch)||expansionChanged;
                    });
                });
            }
            ImGui::PopID();
            if(indent>0)ImGui::Unindent(indent);
        });
        if(expansionChanged)saveSettings();
        UI::ExpansionWindowContext("##inventory_groups_expansion",!forceExpand,setAllGroups);
    }
    ImGui::EndChild();ImGui::EndChild();
    if(split.Divider("##inventory_split",listWidth))saveSettings();
    AlterEgo::UI::BeginChild("InventoryDetailPanel",ImVec2(0,0),true);
    if(physical){
        const auto storage=physicalPaths.find(nav.group);
        if(storage==physicalPaths.end()){
            ImGui::TextDisabled("No storage location matches this account/character selection.");
            ImGui::EndChild();return;
        }
        const auto& path=storage->second;inventoryView.physicalContextStorage=path.storage;
        const bool guild=path.storage=="Guild bank";
        const GuildRow* guildRow=nullptr;
        if(guild){
            const auto it=v->inventory.guilds.find(path.account.substr(6));
            if(it!=v->inventory.guilds.end()&&accessibleGuilds.count(it->first))guildRow=&it->second;
            if(!guildRow){ImGui::TextDisabled("Guild access or stash has not been verified.");ImGui::EndChild();return;}
        }
        RenderSectionHeader(guild?GuildLabel(*guildRow).c_str():StorageGroupLabel(path.storage).c_str(),UI::SectionGold);
        const auto state=v->scopes.find({path.account,path.storage,path.character});
        const bool observed=guild?guildRow->success>0:state!=v->scopes.end()&&state->second.success>0;
        if(!observed){ImGui::TextDisabled("Storage has not been retrieved.");ImGui::EndChild();return;}
        const auto warning=guild?InventorySource::RetainedWarning(*guildRow):InventorySource::RetainedWarning(*v,path.account,path.storage,path.character);
        if(*warning)ImGui::TextDisabled("%s",warning);
        if(guild){ImGui::TextUnformatted("Shared coins:");ImGui::SameLine();RenderCoins(guildRow->coins);}
        // Filter matches reuse the same aggregate as List/Groups. All reported
        // physical slots remain present, including nonmatching items.
        if(prepared.matchRevision!=projectionRevision||prepared.matchPath!=nav.group||
           prepared.walletAlphabetical!=inventoryView.inventoryPreferences.walletAlphabetical){
            prepared.matches=PreparePhysicalMatches(v->inventory,groups,path,inventoryView.inventoryPreferences.walletAlphabetical);
            prepared.matchRevision=projectionRevision;prepared.matchPath=nav.group;
            prepared.walletAlphabetical=inventoryView.inventoryPreferences.walletAlphabetical;
        }
        const auto& matches=prepared.matches.items;
        const bool filtering=catalogLink.active||!tokens.empty()||!binding.empty()||!rarity.empty()||!type.empty()||equipment.Active()||transfer;
        ImGui::PushID(nav.group.c_str());
        if(path.storage=="Wallet"){
            if(!prepared.layoutKey.empty()){std::vector<PhysicalSection>{}.swap(prepared.layout);prepared.layoutKey.clear();}
            const auto& visible=prepared.matches.wallet;
            const float pitch=UI::WalletRowHeight();
            UI::CatalogLines(static_cast<int>(visible.size()),pitch,0.f,[&](int i){
                const auto& w=*visible[i];ImGui::PushID(static_cast<int>(w.id));
                const auto p=ImGui::GetCursorScreenPos();
                UI::CatalogRowBackground(i,p,ImVec2(p.x+ImGui::GetContentRegionAvail().x,p.y+pitch),nav.currency&&nav.item==w.id);
                const auto balance=std::to_string(w.value);
                const float width=w.id==1?CoinAmountWidth(w.value):ImGui::CalcTextSize(balance.c_str()).x;
                UI::WalletCatalogLabel(0x40000000u|w.id,w.icon,currencyName(w),PlainItemDescription(w.description),width);
                if(ImGui::IsItemClicked(ImGuiMouseButton_Left)&&(!nav.currency||nav.item!=w.id)){
                    MarkInventoryNavigation();nav.currency=true;nav.item=w.id;
                }
                ItemMenu(w.id,currencyName(w),{}, {},true);
                ImGui::SameLine(0,4.f);ImGui::AlignTextToFramePadding();
                if(w.id==1)RenderCoins(w.value);else ImGui::TextUnformatted(balance.c_str());
                ImGui::PopID();
            });
            if(visible.empty())ImGui::TextDisabled("No matching reported currencies.");
        }else{
            auto& layoutKey=prepared.layoutKey;
            auto& layout=prepared.layout;
            const auto key=GroupBrowse::PathKey({nav.group,inventoryView.inventoryPreferences.combineBags?"1":"0",inventoryView.inventoryPreferences.combineBank?"1":"0"});
            if(layoutKey!=key){
                layoutKey=key;
                layout=PhysicalSections(v->inventory,path,inventoryView.inventoryPreferences.combineBags,inventoryView.inventoryPreferences.combineBank);
            }
            const float size=36.f,gap=3.f,pitch=UI::CatalogGridPitch(size,gap);
            const auto drawCell=[&](const Row* row,size_t ordinal){
                ImGui::PushID(static_cast<int>(ordinal));
                if(!row||!row->slot.id){
                    UI::CatalogTile("##slot",size,0,"",false,IM_COL32(0,0,0,125),IM_COL32(120,110,90,100));
                    if(!row)UI::CatalogTileCount("?");
                    if(ImGui::IsItemHovered())UI::Hint(row?"Empty slot (reported)":"Slot contents not reported");
                    ImGui::PopID();return;
                }
                const auto& slot=row->slot;
                const auto current=GW2API::GetItemInfo(slot.id);
                const auto* meta=metaFor(slot.id);
                const auto name=current&&!current->name.empty()?current->name:row->name.empty()?"Item #"+std::to_string(slot.id):row->name;
                const auto rarity=current?current->rarity:row->rarity;
                const auto color=GetSkinRarityColor(rarity);
                const bool dim=filtering&&!matches.count(row),active=!nav.currency&&nav.item==slot.id;
                const auto bg=ImGui::ColorConvertFloat4ToU32(ImVec4(color.x*.18f,color.y*.18f,color.z*.18f,1.f));
                const auto border=ImGui::ColorConvertFloat4ToU32(dim?ImVec4(color.x*.55f,color.y*.55f,color.z*.55f,.85f):color);
                const auto url=current?current->icon_url:meta?meta->icon:std::string{};
                const auto hit=UI::CatalogTile("##slot",size,slot.count>0||!url.empty()?slot.id:0,url,active,bg,border,
                    dim?IM_COL32(160,160,160,110):IM_COL32_WHITE);
                if(slot.count!=1)UI::CatalogTileCount(std::to_string(slot.count));
                if(hit.hovered){
                    ImGui::BeginTooltip();
                    ImGui::TextColored(color,"%s",name.c_str());
                    ImGui::TextDisabled("%s / x%lld",LocationLabel(slot).c_str(),static_cast<long long>(slot.count));
                    if(guild)ImGui::TextDisabled("Reported section/slot: %s",slot.position.c_str());
                    else ImGui::TextDisabled("%s",BindingName(slot.binding));
                    if(slot.charges>=0)ImGui::Text("Charges: %lld",static_cast<long long>(slot.charges));
                    if(current)RenderItemDefinitionDetails(*current,TooltipCore::ItemAll,true);
                    else if(meta&&!meta->description.empty())ImGui::TextWrapped("%s",PlainItemDescription(meta->description).c_str());
                    ImGui::EndTooltip();
                }
                std::map<std::pair<std::string,std::string>,int64_t> targets;
                if(!guild&&!slot.character.empty()&&slot.count>0&&!InstalledObservation(slot))targets[{slot.account,slot.character}]=slot.count;
                ItemMenu(slot.id,name,row->chat,targets);
                if(hit.clicked&&!active){MarkInventoryNavigation();nav.item=slot.id;nav.currency=false;}
                ImGui::PopID();
            };
            bool scrollPending=physicalReveal;
            for(const auto& section:layout){
                ImGui::PushID(section.key.c_str());
                const auto label=section.label+(section.capacity?" ("+std::to_string(*section.capacity)+" slots)":"");
                const auto expansion=GroupBrowse::PathKey({"physical",nav.group,section.key});
                const auto found=scrollPending&&!nav.currency?std::find_if(section.cells.begin(),section.cells.end(),[&](const Row* row){return row&&row->slot.id==nav.item;}):section.cells.end();
                if(found!=section.cells.end())GroupBrowse::Reveal(inventoryView.expandedInventoryGroups,expansion,true);
                const bool open=GroupBrowse::Expanded(inventoryView.expandedInventoryGroups,expansion,true);
                if(UI::DisclosureHeading("##section",open,label.c_str())&&GroupBrowse::Toggle(inventoryView.expandedInventoryGroups,expansion))saveSettings();
                UI::ExpansionItemContext("##physical_group_expansion",false,true,[&](bool value){
                    if(GroupBrowse::SetExpanded(inventoryView.expandedInventoryGroups,expansion,true,value))saveSettings();
                });
                if(open){
                    const int cols=UI::CatalogGridColumns(ImGui::GetContentRegionAvail().x,size,gap);
                    const int rows=(static_cast<int>(section.cells.size())+cols-1)/cols;
                    if(found!=section.cells.end()){
                        const float y=ImGui::GetCursorPosY()+static_cast<float>((found-section.cells.begin())/cols)*pitch;
                        ImGui::SetScrollY(ImMax(0.f,y-ImGui::GetWindowHeight()*.5f));scrollPending=false;
                    }
                    UI::CatalogLines(rows,pitch,gap,[&](int r){
                        for(int c=0;c<cols;++c){
                            const size_t i=static_cast<size_t>(r)*cols+c;if(i>=section.cells.size())break;
                            if(c)ImGui::SameLine(0,gap);drawCell(section.cells[i],i);
                        }
                    });
                    if(section.cells.empty())ImGui::TextDisabled("No reported slots or items.");
                }
                ImGui::PopID();
            }
            if(layout.empty())ImGui::TextDisabled("No reported slots or items.");
            if(!layout.empty())UI::ExpansionWindowContext("##physical_all_expansion",true,[&](bool open){
                bool changed=false;
                for(const auto& section:layout)changed=GroupBrowse::SetExpanded(inventoryView.expandedInventoryGroups,
                    GroupBrowse::PathKey({"physical",nav.group,section.key}),true,open)||changed;
                if(changed)saveSettings();
            });
        }
        ImGui::PopID();ImGui::EndChild();return;
    }
    selected=std::find_if(groups.begin(),groups.end(),[&](const Group& x){return x.id==nav.item&&x.currency==nav.currency;});
    if(selected==groups.end()){ImGui::TextWrapped("Select an item or currency to view details.");ImGui::EndChild();return;}
    const auto& group=*selected;
    const auto groupQuantity=grouped?groupCounts.find({static_cast<size_t>(selected-groups.begin()),nav.group}):groupCounts.end();
    if(group.currency){
        const auto& w=*group.balances.front();
        UI::CatalogBanner(group.name,"Currency","");
        ImGui::PushID("currency_details");ImGui::PushID(static_cast<int>(group.id));
        ItemMenu(group.id,group.name,{}, {},true);
        ImGui::TextDisabled("Currency ID: %u",group.id);
        if(prepared.selectedCurrency!=group.id||prepared.currencyAccount!=selectedAccount){
            prepared.currencyRows.clear();prepared.currencyTotal=0;
            for(const auto& balance:v->inventory.wallet)
                if(balance.id==group.id&&allowed(balance.account)&&balance.value>0){
                    prepared.currencyRows.push_back(&balance);prepared.currencyTotal+=balance.value;
                }
            prepared.selectedCurrency=group.id;prepared.currencyAccount=selectedAccount;
        }
        const auto total=prepared.currencyTotal;
        ImGui::Text("Total in account scope:");ImGui::SameLine();
        if(group.id==1)RenderCoins(total);else ImGui::Text("%lld",static_cast<long long>(total));
        if(total!=group.count)ImGui::TextDisabled("Matching filters: %s",quantityText(group.id,true,group.count).c_str());
        if(groupQuantity!=groupCounts.end())ImGui::TextDisabled("Selected group: %s",quantityText(group.id,true,groupQuantity->second).c_str());
        RenderSectionHeader("Locations",UI::SectionGold);
        for(const auto* balanceRow:prepared.currencyRows){
            const auto& balance=*balanceRow;
            ImGui::PushID(balance.account.c_str());
            std::string label="Account Wallet";
            if(multi)for(const auto& a:accounts)if(a.id==balance.account){label=Display(a)+" / "+label;break;}
            ImGui::TextUnformatted(label.c_str());ImGui::SameLine();
            if(group.id==1)RenderCoins(balance.value);else ImGui::Text("%lld",static_cast<long long>(balance.value));
            const auto warning=InventorySource::RetainedWarning(*v,balance.account,"Wallet");
            if(*warning)ImGui::TextDisabled("%s",warning);
            ImGui::Separator();ImGui::PopID();
        }
        if(!w.description.empty()){
            RenderSectionHeader("Currency Information",UI::SectionGold);
            ImGui::TextWrapped("%s",PlainItemDescription(w.description).c_str());
        }
        Acquisition::Panel(Acquisition::Surface::Inventory,
            {Acquisition::ScopeIdentity::Numeric(Acquisition::EntityType::Currency,group.id),
                Acquisition::EntityType::Currency,group.name},selectedAccount);
        ImGui::PopID();ImGui::PopID();ImGui::EndChild();return;
    }
    const auto& representative=*(group.locations.empty()?group.guildLocations.front():group.locations.front());
    const auto definition=GW2API::GetItemInfo(group.id);
    const auto name=definition&&!definition->name.empty()?definition->name:group.name.empty()?"Item #"+std::to_string(group.id):group.name;
    const auto* meta=metaFor(group.id);
    const auto& itemRarity=definition?definition->rarity:representative.rarity;
    const auto& itemType=definition?definition->type:representative.type;
    std::vector<uint32_t> definitionDemand{group.id},statDemand;
    if(prepared.locationItem!=group.id||prepared.locationAccount!=selectedAccount||
       prepared.locationOrder!=orderRevision||prepared.locationGuildEligible!=guildEligible){
        std::vector<size_t> rows;
        prepared.personalTotal=prepared.observedTotal=prepared.sharedTotal=0;
        prepared.selectedGuildCounts.clear();
        for(auto idx:CachedOrderedLocationRows(v,group.id,orderRevision)){
            const auto& slot=v->inventory.rows[idx].slot;
            if(!allowed(slot.account))continue;
            rows.push_back(idx);prepared.personalTotal+=slot.count;
            if(InstalledObservation(slot))prepared.observedTotal+=slot.count;
        }
        prepared.locations=PrepareLocationGroups(rows,[&](size_t i)->const Slot&{return v->inventory.rows[i].slot;});
        prepared.selectedLoadTargets=loadTargets(group.id);
        if(guildEligible)for(const auto& id:accessibleGuilds){
            const auto g=v->inventory.guilds.find(id);
            if(g==v->inventory.guilds.end())continue;
            int64_t count=0;
            for(const auto& row:g->second.rows)if(row.slot.id==group.id)count+=row.slot.count;
            if(count){prepared.selectedGuildCounts.emplace(id,count);prepared.sharedTotal+=count;}
        }
        prepared.locationItem=group.id;prepared.locationAccount=selectedAccount;
        prepared.locationOrder=orderRevision;prepared.locationGuildEligible=guildEligible;
    }
    const auto total=prepared.personalTotal,observed=prepared.observedTotal;
    std::string subtitle;
    if(!itemRarity.empty()&&itemRarity!="Unknown")subtitle=itemRarity;
    if(!itemType.empty()&&itemType!="Unknown"){if(!subtitle.empty())subtitle+=" / ";subtitle+=CatalogEquipment::CategoryDisplayLabel(itemType);}
    const auto quantity=std::string(observed?"Personal reported: ":"Personal: ")+UI::GroupDigits(std::to_string(total));
    UI::CatalogBanner(name,subtitle,itemRarity,quantity,group.id,definition?definition->icon_url:std::string{},ImGui::GetStyleColorVec4(ImGuiCol_Text));
    static const std::map<CharacterOrder::Key,int64_t> noTargets;
    ImGui::PushID(static_cast<int>(group.id));ItemMenu(group.id,name,representative.chat,group.count>0?prepared.selectedLoadTargets:noTargets);ImGui::PopID();
    if(observed){
        ImGui::TextDisabled("Includes %lld installed observations",static_cast<long long>(observed));
        if(ImGui::IsItemHovered())UI::Hint("Socket IDs may represent shared template references or selected legendary effects. Installed observations are not verified physical ownership or loose stock.");
    }
    if(total!=group.count)ImGui::TextDisabled("Matching personal quantity: %lld",static_cast<long long>(group.count));
    const auto sharedTotal=prepared.sharedTotal;
    if(sharedTotal||group.shared)ImGui::Text("Shared guild quantity: %lld",static_cast<long long>(sharedTotal));
    if(sharedTotal!=group.shared)ImGui::TextDisabled("Matching shared quantity: %lld",static_cast<long long>(group.shared));
    if(groupQuantity!=groupCounts.end()&&groupQuantity->second!=total&&groupQuantity->second!=group.count)
        ImGui::TextDisabled("Selected group: %lld",static_cast<long long>(groupQuantity->second));
    RenderSectionHeader("Locations",UI::SectionGold);
    const auto professionFor=[&](const Slot& slot){return professionForKey(slot.account,slot.character);};
    const auto renderBinding=[](const LocationBindingEvidence& binding){
        ImGui::TextDisabled("%s",binding.binding==Binding::Unknown?"Binding unknown":BindingName(binding.binding));
        if(!binding.boundTo.empty())ImGui::TextWrapped("Bound to %s",binding.boundTo.c_str());
    };
    const auto renderLocation=[&](size_t idx,bool groupedCharacter,bool hideBinding=false,bool groupedBag=false){
        const auto& row=v->inventory.rows[idx];const auto& slot=row.slot;
        ImGui::PushID(static_cast<int>(idx));
        const auto exactLabel=LocationLabel(slot);
        auto label=exactLabel;
        if(label=="Materials")label=StorageGroupLabel(slot.scope);
        if(groupedCharacter&&!slot.character.empty()){
            const auto marker=" / "+slot.character;
            const auto offset=slot.scope.size();
            if(label.compare(offset,marker.size(),marker)==0)label.erase(offset,marker.size());
        }
        if(groupedCharacter)if(const auto p=CharacterStorageStack(slot))
            label=(groupedBag?std::string{}:"Bag "+std::to_string(p->first)+" / ")+"Slot "+std::to_string(p->second);
        if(!groupedCharacter&&multi)for(const auto& a:v->accounts)if(a.id==slot.account){label=Display(a)+" / "+label;break;}
        const auto amount=UI::GroupDigits(std::to_string(slot.count));
        const auto pos=ImGui::GetCursorScreenPos();
        const auto width=std::max(1.f,ImGui::GetContentRegionAvail().x);
        const float amountWidth=ImGui::CalcTextSize(amount.c_str()).x;
        if(width>=amountWidth+ImGui::GetFontSize()*5.f){
            ImGui::Selectable("###location",false,0,ImVec2(width,ImGui::GetTextLineHeight()));
            const auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();
            auto* draw=ImGui::GetWindowDrawList();
            const auto right=ImVec2(pos.x+width,b.y);
            const auto left=ImVec2(pos.x,a.y);
            const auto profession=groupedCharacter||slot.character.empty()?std::string{}:professionFor(slot);
            if(!profession.empty()){
                DrawInventoryCharacterLabel(draw,left,ImVec2(right.x-amountWidth-ImGui::GetStyle().ItemSpacing.x,b.y),profession,label);
                UI::DrawBoundedRowLabel(draw,ImVec2(right.x-amountWidth,a.y),right,ImGui::GetColorU32(ImGuiCol_Text),amount);
            }else{
                const float icon=ImGui::GetFontSize();
                UI::DrawMenuIcon(draw,ImVec2(pos.x,a.y+(b.y-a.y-icon)*.5f),
                    slot.scope=="Equipment"||EquippedBagObservation(slot)?UI::MenuIcon::Link:UI::MenuIcon::Open,
                    ImGui::GetColorU32(ImGuiCol_TextDisabled),icon);
                UI::DrawBoundedRowLabel(draw,ImVec2(pos.x+icon+ImGui::GetStyle().ItemInnerSpacing.x,a.y),right,
                    ImGui::GetColorU32(ImGuiCol_Text),label,amount);
            }
        }else{
            ImGui::Selectable("###location",false,0,ImVec2(width,ImGui::GetTextLineHeight()));
            const auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();
            UI::DrawBoundedRowLabel(ImGui::GetWindowDrawList(),ImVec2(pos.x,a.y),ImVec2(pos.x+width,b.y),
                ImGui::GetColorU32(ImGuiCol_Text),label,amount);
        }
        if(ImGui::IsItemHovered()){
            auto detail=exactLabel;
            if(multi)for(const auto& a:v->accounts)if(a.id==slot.account){detail=Display(a)+" / "+detail;break;}
            UI::DetailTooltip(detail.c_str(),amount.c_str());
        }
        if(ImGui::BeginPopupContextItem("##location_actions")){
            if(!slot.character.empty()){
                const auto heading=UI::MenuObjectHeading("Character",slot.character);
                UI::MenuSection characterSection("character",heading.c_str());
                RenderCharacterIdentityMenuActions(slot.character,slot.account);
            }
            {
                const auto heading=UI::MenuObjectHeading("Item",name);
                UI::MenuSection itemSection("item",slot.character.empty()?nullptr:heading.c_str(),!slot.character.empty());
                InventoryItemCopyActions(group.id,name,row.chat);
            }
            ImGui::EndPopup();
        }
        const auto warning=InventorySource::RetainedWarning(*v,slot.account,slot.scope,slot.character,row.captured);
        if(!hideBinding){
            const std::string binding=InstalledObservation(slot)?"Installed / ownership unverified":
                slot.binding==Binding::Unknown&&groupedCharacter?"Binding unknown":BindingName(slot.binding);
            if(binding!="Unknown"&&binding!="")ImGui::TextDisabled("%s%s%s",binding.c_str(),*warning?" | ":"",warning);
            else if(*warning)ImGui::TextDisabled("%s",warning);
            if(!slot.boundTo.empty())ImGui::TextWrapped("Bound to %s",slot.boundTo.c_str());
        }else if(*warning)ImGui::TextDisabled("%s",warning);
        if(slot.charges>=0)ImGui::Text("Remaining charges: %lld",static_cast<long long>(slot.charges));
        if(slot.stat>0&&slot.stat<=UINT32_MAX){
            const auto id=static_cast<uint32_t>(slot.stat);statDemand.push_back(id);
            const auto stat=GW2API::GetItemStatInfo(id);
            if(stat&&!stat->name.empty())ImGui::TextWrapped("Selected stat: %s",stat->name.c_str());
            else ImGui::TextDisabled("Selected stat ID: %u",id);
            if(ImGui::IsItemHovered()&&stat){
                ImGui::BeginTooltip();RenderSelectedItemStatDetails(group.id,id);ImGui::EndTooltip();
            }
        }
        const bool glyph=!InstalledObservation(slot)&&slot.scope=="Equipment"&&(slot.position.find("/Pick")!=std::string::npos||slot.position.find("/Axe")!=std::string::npos||slot.position.find("/Sickle")!=std::string::npos);
        if(glyph&&slot.upgrades.empty())ImGui::TextDisabled("Glyph: Unknown (not reported)");
        const auto socket=[&](const char* label,uint32_t id,int index){
            if(!id)return;
            definitionDemand.push_back(id);const auto item=GW2API::GetItemInfo(id);
            const auto name=item&&!item->name.empty()?item->name:std::to_string(id);
            ImGui::PushID(label);ImGui::PushID(index);
            ImGui::TextWrapped("%s: %s",label,name.c_str());
            if(item&&ImGui::IsItemHovered())RenderInstalledUpgradeTooltip(*item);
            UI::EntityContext("##inventory_socket",[&]{CopyEntityMenu(item?item->name:std::string{},LINK_ITEM,id);});
            ImGui::PopID();ImGui::PopID();
        };
        for(size_t i=0;i<slot.upgrades.size();++i)socket(glyph?"Glyph":"Upgrade",slot.upgrades[i],static_cast<int>(i));
        for(size_t i=0;i<slot.infusions.size();++i)socket("Infusion",slot.infusions[i],static_cast<int>(i));
        ImGui::Separator();ImGui::PopID();
    };
    // Stable location grouping and binding summaries are prepared once.
    // Retained-data warnings are evaluated live from the same source.
    const auto warningsFor=[&](const std::vector<size_t>& rows){
        return SummarizeLocationWarnings(rows,[&](size_t idx){
            const auto& row=v->inventory.rows[idx];const auto& slot=row.slot;
            return InventorySource::RetainedWarning(*v,slot.account,slot.scope,slot.character,row.captured);
        });
    };
    const auto stackLabel=[](size_t n){return UI::GroupDigits(std::to_string(n))+(n==1?" stack":" stacks");};
    const auto heading=[&](const char* id,const std::string& title,const std::string& amount,
                           const std::string& profession,bool small,bool bag,
                           const LocationPresentationSummary& summary,const std::vector<size_t>& rows){
        const bool open=ImGui::TreeNodeEx(id,ImGuiTreeNodeFlags_SpanAvailWidth|
            (small?ImGuiTreeNodeFlags_DefaultOpen:0));
        if(ImGui::IsItemVisible()){
            const auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();
            const auto start=ImVec2(a.x+ImGui::GetTreeNodeToLabelSpacing(),a.y);
            const float tail=ImGui::CalcTextSize(amount.c_str()).x;
            const float tailX=std::max(start.x,b.x-tail);
            const float gap=ImGui::GetStyle().ItemInnerSpacing.x;
            const auto warnings=warningsFor(rows);
            const float markerWidth=ImGui::CalcTextSize("!").x;
            const bool marker=!warnings.empty()&&tailX-start.x>=markerWidth+2.f*gap;
            const float titleRight=std::max(start.x,tailX-gap-(marker?markerWidth+gap:0.f));
            auto* draw=ImGui::GetWindowDrawList();
            const auto textColor=ImGui::GetColorU32(ImGuiCol_Text);
            const auto warningColor=ImGui::GetColorU32(UI::WarningText);
            if(!profession.empty()){
                DrawInventoryCharacterLabel(draw,start,ImVec2(titleRight,b.y),profession,title);
            }else{
                auto left=start;
                const float icon=ImGui::GetFontSize();
                if(bag&&(marker?titleRight:tailX)-left.x>2*icon){
                    UI::DrawMenuIcon(draw,ImVec2(left.x,a.y+(b.y-a.y-icon)*.5f),UI::MenuIcon::Open,
                        ImGui::GetColorU32(ImGuiCol_TextDisabled),icon);
                    left.x+=icon+gap;
                }
                UI::DrawBoundedRowLabel(draw,left,ImVec2(titleRight,b.y),textColor,title);
            }
            if(marker)UI::DrawBoundedRowLabel(draw,ImVec2(tailX-gap-markerWidth,a.y),
                ImVec2(tailX-gap,b.y),warningColor,"!");
            UI::DrawBoundedRowLabel(draw,ImVec2(tailX,a.y),b,textColor,"",amount,
                !warnings.empty()&&!marker?warningColor:textColor);
            if(ImGui::IsItemHovered()){
                auto detail=amount;
                if(summary.commonBinding){
                    detail+="\n";detail+=summary.commonBinding->binding==Binding::Unknown?"Binding unknown":BindingName(summary.commonBinding->binding);
                    if(!summary.commonBinding->boundTo.empty())detail+="\nBound to "+summary.commonBinding->boundTo;
                }else detail+="\nExpand to inspect individual binding evidence.";
                if(summary.includesInstalled)detail+="\nIncludes installed observations; ownership unverified.";
                for(const auto& warning:warnings)
                    detail+="\n"+UI::GroupDigits(std::to_string(warning.second))+
                        (warning.second==1?" location: ":" locations: ")+warning.first;
                if(!bag)detail+="\nRight-click for character actions.";
                UI::DetailTooltip(title.c_str(),detail.c_str());
            }
        }
        return open;
    };
    ImGui::PushID(static_cast<int>(group.id));
    for(const auto& characterGroup:prepared.locations){
        const auto& rows=characterGroup.rows;
        if(rows.size()==1){renderLocation(rows.front(),false);continue;}
        const auto& slot=v->inventory.rows[rows.front()].slot;
        const auto& summary=characterGroup.summary;
        ImGui::PushID(slot.account.c_str());ImGui::PushID(slot.character.c_str());
        auto title=slot.character;
        if(summary.stacks)title+=" · "+stackLabel(summary.stacks);
        if(summary.otherLocations)title+=" · "+UI::GroupDigits(std::to_string(summary.otherLocations))+
            (summary.otherLocations==1?" other location":" other locations");
        if(summary.includesInstalled)title+=" (reported)";
        if(multi)for(const auto& a:v->accounts)if(a.id==slot.account){title=Display(a)+" / "+title;break;}
        const bool open=heading("###character_locations",title,UI::GroupDigits(std::to_string(summary.quantity)),
            professionFor(slot),rows.size()<=3,false,summary,rows);
        UI::EntityContext("##storage_character",[&]{RenderCharacterIdentityMenuActions(slot.character,slot.account);});
        if(open){
            if(summary.commonBinding)renderBinding(*summary.commonBinding);
            for(const auto& bagGroup:characterGroup.bags){
                const auto& bagRows=bagGroup.rows;
                if(bagRows.size()==1){
                    renderLocation(bagRows.front(),true,summary.commonBinding.has_value());
                    continue;
                }
                const auto& bagSummary=bagGroup.summary;
                ImGui::PushID(static_cast<int>(bagGroup.bag));
                const auto bagTitle="Bag "+std::to_string(bagGroup.bag)+" · "+stackLabel(bagSummary.stacks);
                const bool bagOpen=heading("###bag_locations",bagTitle,UI::GroupDigits(std::to_string(bagSummary.quantity)),
                    {},bagRows.size()<=3,true,bagSummary,bagRows);
                if(bagOpen){
                    if(!summary.commonBinding&&bagSummary.commonBinding)renderBinding(*bagSummary.commonBinding);
                    for(auto idx:bagRows)renderLocation(idx,true,summary.commonBinding.has_value()||bagSummary.commonBinding.has_value(),true);
                    ImGui::TreePop();
                }
                ImGui::PopID();
            }
            ImGui::TreePop();
        }
        ImGui::PopID();ImGui::PopID();
    }
    ImGui::PopID();
    if(guildEligible&&sharedTotal){
        RenderSectionHeader("Shared Guild Stock",UI::SectionGold);
        for(const auto& [id,n]:prepared.selectedGuildCounts){
            const auto it=v->inventory.guilds.find(id);if(it==v->inventory.guilds.end())continue;
            const auto& guild=it->second;
            ImGui::PushID(id.c_str());ImGui::TextWrapped("%s x%lld",GuildLabel(guild).c_str(),static_cast<long long>(n));
            ItemMenu(group.id,name,representative.chat);
            const auto warning=InventorySource::RetainedWarning(guild);
            if(*warning)ImGui::TextDisabled("%s",warning);
            ImGui::PopID();
        }
    }
    // Only the selected item and its displayed sockets demand public definitions.
    // Do not refresh authenticated storage or list/filter results.
    std::sort(definitionDemand.begin(),definitionDemand.end());
    definitionDemand.erase(std::unique(definitionDemand.begin(),definitionDemand.end()),definitionDemand.end());
    GW2API::FetchItemDetailsAsync(definitionDemand);
    if(!statDemand.empty())GW2API::FetchItemStatDetailsAsync(statDemand);
    {
        using Skinventory::Commerce;
        const auto status=Commerce::GetItemPriceStatus(group.id);
        RenderSectionHeaderAction("Trading Post",UI::SectionGold,[&]{
            if(UI::IconButton("##refresh_item_price",UI::MenuIcon::Regenerate,"Refresh price",!status.pending,"Price request queued or refreshing."))
                Commerce::RequestItemPrices({group.id},true);
        });
        const auto now=Now();
        // A selected-item demand is independent of the inventory search and
        // inventory storage refresh. No result-list or per-row price requests.
        static uint32_t priceDemandId=0;
        static auto priceDemandSince=std::chrono::steady_clock::time_point{};
        static auto priceDemandPoll=std::chrono::steady_clock::time_point{};
        static auto lastVisible=std::chrono::steady_clock::time_point{};
        const auto tick=std::chrono::steady_clock::now();
        if(priceDemandId!=group.id||tick-lastVisible>std::chrono::seconds(2)){
            priceDemandId=group.id;priceDemandSince=tick;priceDemandPoll={};
        }
        lastVisible=tick;
        if(!status.pending&&status.retry_at<=now&&
            (!status.price||RefreshEngine::Due(status.price->fetched_at_unix,0,now,Commerce::PriceTTL))&&
            AutoRefreshPolicy::Enabled(AutoRefreshPolicy::Dataset::TradingPrices)&&
            tick-priceDemandSince>=std::chrono::milliseconds(500)&&
            (priceDemandPoll==std::chrono::steady_clock::time_point{}||tick-priceDemandPoll>=std::chrono::seconds(5))){
            Commerce::RequestItemPrices({group.id});priceDemandPoll=tick;
        }
        const auto quote=status.price?Skinventory::ProjectItemMarketQuote(*status.price,group.id,now,Commerce::PriceTTL):std::nullopt;
        if(quote){
            RenderItemMarketQuote(*quote,false,true);
            SellableQuantity all,matching;
            const auto f=v->inventory.flags.find(group.id);
            if(f!=v->inventory.flags.end()){
                const auto add=[&](SellableQuantity& quantity,const Row& row){
                    quantity.Add(row.slot,f->second,InventorySource::IsFresh(*v,row),allowed(row.slot.account));
                };
                if(locations!=v->index.end())for(auto idx:locations->second)
                    add(all,v->inventory.rows[idx]);
                // Reuse the exact rows already selected by the local filter
                // projection; do not reimplement its predicates or use its
                // unqualified total (which can include unsellable stock).
                for(const auto* row:group.locations)add(matching,*row);
            }
            ImGui::TextColored(UI::SectionGold,"Estimated instant sale after fees");
            const auto renderEstimate=[&](const char* label,const SellableQuantity& quantity){
                ImGui::BeginGroup();
                if(quantity.count){
                    const auto count=*quantity.count;
                    ImGui::Text("%s (%lld):",label,static_cast<long long>(count));ImGui::SameLine();
                    const auto net=quote->sellToTP?Skinventory::EstimateInstantSale(count,static_cast<int>(*quote->sellToTP)):std::nullopt;
                    if(count==0)ImGui::TextDisabled("No verified sellable quantity");
                    else if(net)RenderCoins(*net);
                    else ImGui::TextDisabled("Estimate unavailable");
                }else{
                    ImGui::Text("%s:",label);ImGui::SameLine();ImGui::TextDisabled("Estimate unavailable");
                }
                ImGui::EndGroup();
                if(ImGui::IsItemHovered())UI::Hint("Potentially sellable items in fresh storage at the best cached buy price. Bound and unverified stock excluded. Order depth and actual fees may differ.");
            };
            renderEstimate("All locations",all);
            if(all.count!=matching.count)renderEstimate("Matching filters",matching);
        }else if(status.price&&Skinventory::HasExactPriceObservation(*status.price,group.id)&&!status.price->tradeable)ImGui::TextDisabled("Not tradeable");
        else ImGui::TextDisabled("Price not retrieved");
        if(status.pending||status.retry_at>now||(status.price&&(now<status.price->fetched_at_unix||now-status.price->fetched_at_unix>=Commerce::PriceTTL)))
            ImGui::TextDisabled("%s",Skinventory::DescribePriceStatus(status.price,status.pending,status.retry_at,now,Commerce::PriceTTL).c_str());
        if(!quote&&status.price)
            RefreshUI::Timestamp(static_cast<std::time_t>(status.price->fetched_at_unix),"Trading Post price");
    }
    auto flags=v->inventory.flags.find(group.id);
    constexpr unsigned detailParts=TooltipCore::ItemAll&~TooltipCore::ItemType;
    const bool bound=flags!=v->inventory.flags.end()&&(flags->second.accountBound||flags->second.soulbound||flags->second.bindOnUse);
    ItemInfo prior;
    const bool fallback=!definition&&meta&&meta->complete;
    if(fallback){prior.type=itemType;prior.rarity=itemRarity;prior.description=meta->description;prior.details=meta->details;}
    const bool info=definition?HasItemDefinitionDetails(*definition,detailParts,true)||TooltipCore::VendorValue(definition->optional_metadata).has_value():
        fallback?HasItemDefinitionDetails(prior,detailParts,true):true;
    if(bound||info)RenderSectionHeader("Item Information",UI::SectionGold);
    if(flags!=v->inventory.flags.end()){
        if(flags->second.accountBound)ImGui::TextUnformatted("Account bound on acquire");
        if(flags->second.soulbound)ImGui::TextUnformatted("Character bound on acquire");
        if(flags->second.bindOnUse)ImGui::TextUnformatted("Binds on use");
    }
    if(definition){
        RenderItemDefinitionDetails(*definition,detailParts,false,true);
        RenderItemVendorValue(*definition);
    }
    else if(fallback){
        // Retain a verified snapshot fallback without making it a competing owner.
        RenderItemDefinitionDetails(prior,detailParts,false,true);
    }else ImGui::TextDisabled("Detailed metadata not retrieved.");
    Acquisition::Panel(Acquisition::Surface::Inventory,
        {Acquisition::ScopeIdentity::Numeric(Acquisition::EntityType::Item,group.id),
            Acquisition::EntityType::Item,name},selectedAccount);
    ImGui::EndChild();
}
void RenderInventoryStatusRow(const std::string& selectedAccount){
    auto v=InventorySource::Read();const auto accounts=SelectedAccounts(*v,selectedAccount);
    const auto& nav=inventoryView.navigation;
    const auto scope=nav.scope.empty()?std::string("Items"):nav.scope;
    const bool characterFiltered=!nav.characters.empty();
    const bool includeWallet=WalletMatchesSelection(nav.scope,characterFiltered,nav.binding,nav.rarity,nav.type,nav.transfer!=0)&&nav.equipment.Matches(nav.type,"Currency");
    const bool includeGuild=GuildMatchesSelection(nav.scope,characterFiltered,nav.transfer!=0);
    auto selections=nav.characters;
    const auto characters=characterFiltered?ProjectCharacters(selections,v->bindings,v->credentialEpoch):CharacterFilter{};
    const auto matches=[&](const std::string& account,const std::string& dataset,const std::string& name){
        return MatchesStorageView(scope,{},dataset,name)&&characters.Matches(account,name);
    };
    namespace R=RefreshStatus;
    const auto now=Now();
    const auto activeAccount=CharacterActivity::ActiveKey().first;
    const auto autoAccount=selectedAccount.empty()&&v->accounts.size()>1?activeAccount:selectedAccount;
    const bool allAuto=!(selectedAccount.empty()&&v->accounts.size()>1);
    const auto work=InventorySource::ReadProgress(v->credentialEpoch);
    const auto& active=work.active;const auto& pending=work.pending;
    const auto& sharedWork=work.sharedWork;
    const bool operationBusy=work.busy;
    const auto phaseFor=[&](const ScopeKey& key){
        const auto shared=sharedWork.Get({v->credentialEpoch,key});
        if(shared!=R::Phase::Idle)return shared;
        return active&&*active==key?R::Phase::Working:pending&&*pending==key?R::Phase::Queued:R::Phase::Idle;
    };
    // Live coverage and hover-only group rows use the same immutable scope
    // projection. No diagnostic text or group aggregation on ordinary frames.
    const auto inspect=[&](R::DisplayRows* summaries=nullptr){
        R::Aggregate aggregate;
        std::map<std::string,R::Aggregate> summary;
        const auto mark=[&](const Account& a,const std::string& dataset,const std::string& ch={}){
            const ScopeKey key{a.id,dataset,ch};
            // Coverage and rows must describe the same immutable publication.
            // Live activity is supplied independently by phaseFor.
            const auto it=v->scopes.find(key),live=work.scopes.find(key);
            auto inspected=InventorySource::InspectPublishedScope(a.id,dataset,ch,it!=v->scopes.end()?&it->second:nullptr,
                live!=work.scopes.end()?&live->second:nullptr,ScopePermitted(a,dataset),now,phaseFor(key));
            inspected.demandAllowed=allAuto||(!autoAccount.empty()&&a.id==autoAccount);
            aggregate.Add(inspected,now);
            if(summaries)summary[dataset].Add(inspected,now);
            return inspected;
        };
        std::map<std::string,R::Scope> guilds;
        for(const auto& a:accounts){
            if(scope=="Wallet"){if(includeWallet)mark(a,"Wallet");continue;}
            if(scope=="Items"&&includeWallet)mark(a,"Wallet");
            if(scope=="Guild bank"||(scope=="Items"&&includeGuild&&ScopePermitted(a,"Guild access")&&!v->blockedCredentials.count(a.id))){
                const auto accessStatus=mark(a,"Guild access");
                for(const auto& id:AccessibleGuilds(*v,std::vector<Account>{a})){
                    auto it=guilds.find(id);
                    if(it==guilds.end()||(it->second.access!=R::Access::Allowed&&accessStatus.access==R::Access::Allowed)||
                       (accessStatus.access==R::Access::Allowed&&accessStatus.demandAllowed&&
                       (!it->second.demandAllowed||accessStatus.eligibility.due||
                        (accessStatus.eligibility.at&&accessStatus.eligibility.at<it->second.eligibility.at))))
                        guilds[id]=accessStatus;
                }
                if(scope=="Guild bank")continue;
            }
            for(const auto* dataset:{"Bank","Shared inventory","Materials","Legendary Armory","Delivery box"})
                if(matches(a.id,dataset,{}))mark(a,dataset);
            if(scope=="Items"||scope=="Bags"||scope=="Equipment"){
                auto roster=v->inventory.rosters.find(a.id);
                if(roster==v->inventory.rosters.end()){
                    mark(a,"Roster");aggregate.missing=true;continue;
                }
                for(const auto* dataset:{"Bags","Equipment"}){
                    if(scope!="Items"&&scope!=dataset)continue;
                    for(const auto& ch:roster->second)
                        if(matches(a.id,dataset,ch))mark(a,dataset,ch);
                }
            }
        }
        for(const auto& [id,access]:guilds){
            auto it=v->inventory.guilds.find(id);
            ScopeState state{id,"Guild bank",{},"Not retrieved",0,0};
            if(it!=v->inventory.guilds.end()){
                state.status=it->second.status;state.success=it->second.success;state.attempted=it->second.attempted;
            }
            auto inspected=InventorySource::InspectScope(id,"Guild bank",{},&state,access.access==R::Access::Allowed,now,
                phaseFor(ScopeKey{id,"Guild bank",{}}));
            inspected.demandAllowed=access.demandAllowed;
            // Guild access is the admission gate for a subsequent stash retrieval.
            if(inspected.eligibility.due&&!access.eligibility.due){
                inspected.eligibility=access.eligibility;
                if(inspected.eligibility.reason==R::WaitReason::Current)inspected.eligibility.reason=R::WaitReason::ActiveInterval;
            }
            aggregate.Add(inspected,now);
            if(summaries)summary["Guild bank"].Add(inspected,now);
        }
        if(summaries)for(const auto& [name,group]:summary)summaries->push_back(R::GroupRow(name,group,now));
        return aggregate;
    };
    const auto acquisition=Acquisition::Inspect(Acquisition::Surface::Inventory);
    const auto aggregate=inspect();
    const auto primary=accounts.empty()?R::Kind::NoAPI:aggregate.Status();
    const auto kind=R::IndependentActivity(primary,acquisition.busy,acquisition.queued);
    const auto detailProvider=[&]() -> std::string {
        if(v->inventory.privateReadFailed)return "Private cache read failed; committed database retained.";
        return v->inventory.metadataError;
    };
    const auto freshnessProvider=[&]{R::DisplayRows rows;inspect(&rows);
        const auto detail=Acquisition::Inspect(Acquisition::Surface::Inventory,true);
        rows.insert(rows.end(),detail.freshness.begin(),detail.freshness.end());return rows;};
    const auto activityProvider=[&]{
        auto rows=R::ActivityRows(aggregate,now,kind==R::Kind::Ready);
        if(operationBusy&&!aggregate.working&&!aggregate.queued)
            rows.push_back({"Storage operation","No matching active scope"});
        if(!v->inventory.privateReadFailed&&v->inventory.metadataError.empty()&&
           v->inventory.NeedsLocalProjection(Cache::InventoryPublicGeneration()))
            rows.push_back({"Local metadata","Reconciliation pending; no API request"});
        const auto detail=Acquisition::Inspect(Acquisition::Surface::Inventory,true);
        rows.insert(rows.end(),detail.activity.begin(),detail.activity.end());return rows;
    };
    const bool incompatible=(characterFiltered&&(characters.addresses.empty()||(scope!="Items"&&scope!="Bags"&&scope!="Equipment")))||(scope=="Wallet"&&!includeWallet)||(scope=="Guild bank"&&!includeGuild);
    const auto label=kind!=primary?(acquisition.busy?std::string("Refreshing acquisition"):std::string("Acquisition queued")):
        R::ActivityLabel(kind,now,aggregate.retryAt);
    const char* disabledReason=accounts.empty()?"Link or select an account.":incompatible?"The current storage and character filters are incompatible.":
        operationBusy?"A storage or account operation is already in progress.":nullptr;
    const bool storageAction=!operationBusy&&!accounts.empty()&&!incompatible;
    if(RefreshUI::Row("native_inventory_refresh",aggregate,"inventory scope",
        RefreshUI::StatusState(kind),{},!storageAction&&!acquisition.canRefresh,nullptr,label.c_str(),true,now,
        acquisition.canRefresh?nullptr:disabledReason,
        nullptr,nullptr,false,nullptr,RefreshUI::LazyDetail::From(detailProvider),RefreshUI::LazyRows::From(freshnessProvider),
        RefreshUI::LazyRows::From(activityProvider))){
        if(storageAction)InventorySource::RequestManualRefresh(accounts,v->credentialEpoch,scope,characters,includeWallet,includeGuild);
        Acquisition::ManualRefresh(Acquisition::Surface::Inventory);
    }
}
}
