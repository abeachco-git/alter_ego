#include <windows.h>
#include "NativeAccounts.h"
#include "InventorySource.h"
#include "LiveSourceUI.h"
#include "InventoryPublicationCore.h"
#include "StartupPersonalCore.h"
#include "PublicCurrencyOwner.h"
#include "InventoryPhysicalCore.h"
#include "InventorySearchCore.h"
#include "InventoryPresentationCore.h"
#include "InventoryLocations.h"
#include "CharacterOrderCore.h"
#include "AddonShared.h"
#include "ItemDefinitionTypes.h"
#include "TooltipCore.h"
#include "ItemPresentation.h"
#include "UIControls.h"
#include "InventoryGroupCore.h"
#include "CatalogPresentation.h"
#include "CatalogEquipmentFilters.h"
#include "GW2API.h"
#include "AutoRefreshPolicy.h"
#include "CharacterActivity.h"
#include "RefreshUI.h"
#include "AcquisitionRuntime.h"
#include "AcquisitionView.h"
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
InventoryPagePresentation inventoryPresentation;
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
using InventoryLocations::GuildLabel;
using InventoryLocations::InventoryItemCopyActions;
using InventoryLocations::ItemMenu;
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
void ResetInventoryPresentation(){inventoryPresentation.Reset();locationOrderMemo={};}
void RevealItem(uint32_t id){inventoryView.revealItem=id;}
void RenderItemAvailability(uint32_t id,const std::string& account,const std::string& character,int64_t stat){
    auto v=InventorySource::ReadDisplay();if(account.empty()){ImGui::TextDisabled("Target account not verified");return;}
    const auto f=v->inventory.flags.count(id)?v->inventory.flags.at(id):ItemFlags{};
    const auto admission=InventorySource::DisplayLiveItemAdmission(*v,account);
    const auto liveStock=LiveStockSelection::From(v->inventory.liveItems,admission,v->inventory.rows);
    const InventoryDisplaySelection display(v->inventory,liveStock.admission);
    const auto& current=v->inventory.liveItems;
    const auto first=std::lower_bound(current.begin(),current.end(),id,[](const auto& row,uint32_t wanted){return row.slot.id<wanted;});
    if(v->index.find(id)==v->index.end()&&(first==current.end()||first->slot.id!=id)){
        ImGui::TextDisabled("No cached locations (not proof of absence)");return;
    }
    for(auto i:CachedOrderedLocationRows(v,id,CharacterPresentationOrderRevision())){
        const auto& r=v->inventory.rows[i];if(display.Replaced(r))continue;
        const auto binding=liveStock.BindingFor(r.slot);
        const auto& s=binding?*binding:r.slot;
        const auto a=std::find_if(v->accounts.begin(),v->accounts.end(),[&](const Account& a){return a.id==s.account;});
        if(a==v->accounts.end())continue;
        if(v->accounts.size()==1&&s.account!=account)continue;
        std::string label=LocationLabel(s);
        if(v->accounts.size()>1)label=Display(*a)+" / "+label;
        std::string status;
        const auto warning=InventorySource::RetainedWarning(*v,s.account,s.scope,s.character,r.captured,s.id);
        if(SelectedLegendaryEffect(r)||s.armoryReference)status="Equipment usage; not an additional owned copy";
        else if(s.armoryQuantityUnknown)status="Armory membership (Live); quantity unknown";
        else if(s.physicalLiveArmory)status="Armory ownership (Live)";
        else if(PhysicalLiveQuantity(s))status=s.physicalLiveSocket?"Installed (Live)":
            s.equipmentQuantityIncomplete?"Equipped (Live; quantity incomplete)":"Equipped (Live)";
        else if(liveStock.Agrees(s)){
            const auto* observed=liveStock.Position(s);
            status=observed&&!admission.Retained(*observed)&&(UsableLoose(observed->slot,account,character,f,true,stat)||
                UsableLoose(s,account,character,f,InventorySource::IsFresh(*v,r),stat))?"In loose stock (Live)":"Live observation";
        }else if(const auto* observed=display.Corroboration(r);observed&&observed->slot.equipmentReference)
            status="Equipped observation (Live); API quantity";
        else if(*warning)status=warning;
        else if(InventorySource::HasStorageConflict(*v,s))status="Storage changed since API retrieval";
        else if(!InventorySource::IsFresh(*v,r))status="Stock eligibility unverified";
        else if(UsableLoose(s,account,character,f,true,stat))status="In loose stock";
        else if(EquippedBagObservation(s))status="Equipped bag / verify reuse";
        else if(s.account!=account&&s.binding==Binding::Unbound&&f.known&&!f.accountBound&&!f.soulbound&&s.scope!="Equipment"&&s.scope!="Delivery box")status="Potentially transferable";
        else if(s.scope=="Legendary Armory")status="Armory ownership; check eligibility";
        else if(InstalledObservation(s))status="Installed observation; verify reuse";
        else if(s.scope=="Equipment")status="Equipped elsewhere / verify reuse";
        else if(s.binding==Binding::Account||s.binding==Binding::Character)status="Restricted or stat mismatch";
        else status="Accessibility unverified";
        if(s.armoryQuantityUnknown)ImGui::TextWrapped("%s - %s",label.c_str(),status.c_str());
        else ImGui::TextWrapped("%s x%lld - %s",label.c_str(),static_cast<long long>(s.count),status.c_str());
        if(!s.character.empty()){
            ImGui::PushID(static_cast<int>(i));
            UI::EntityContext("##item_location_character",[&]{
                RenderCharacterIdentityMenuActions(s.character,s.account,true,"Copy Character Name");
            });
            ImGui::PopID();
        }
    }
    for(auto it=first;it!=current.end()&&it->slot.id==id;++it){
        if(!display.DisplayLive(*it))continue;
        const auto& slot=it->slot;
        const auto label=LocationLabel(slot);
        if(SelectedLegendaryEffect(*it)||slot.armoryReference)ImGui::TextWrapped("%s - Equipment usage; not an additional owned copy",label.c_str());
        else if(LiveQuantityKnown(slot))ImGui::TextWrapped("%s x%s - %s",label.c_str(),UI::GroupDigits(std::to_string(slot.count)).c_str(),
            slot.count>0&&!admission.Retained(*it)&&UsableLoose(slot,account,character,f,true,stat)?"In loose stock (Live)":"Live observation");
        else ImGui::TextWrapped("%s - Live observation",label.c_str());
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
    auto v=InventorySource::ReadDisplay();if(v->accounts.size()<2||selectedAccount.empty())return selectedAccount;
    auto it=v->index.find(id);
    bool selectedHas=false,otherHas=false;
    const auto mark=[&](const std::string& owner){
        if(owner==selectedAccount)selectedHas=true;
        else if(std::any_of(v->accounts.begin(),v->accounts.end(),[&](const Account& a){return a.id==owner;}))otherHas=true;
    };
    const auto admission=InventorySource::DisplayLiveItemAdmission(*v,{});
    const auto live=LiveStockSelection::From(v->inventory.liveItems,admission,v->inventory.rows);
    if(it!=v->index.end())for(auto n:it->second){const auto& slot=v->inventory.rows[n].slot;
        if(!live.Supersedes(slot))mark(slot.account);}
    for(const auto& row:v->inventory.liveItems)
        if(row.slot.id==id&&live.Selected(row)&&LiveDisplayItem(row.slot))mark(row.slot.account);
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
    auto v=InventorySource::ReadDisplay(selectedAccount);
    if(!Ready()){ResetInventoryPresentation();RenderSpinner("Loading linked accounts...");return;}
    if(v->accounts.empty()){ResetInventoryPresentation();ImGui::TextDisabled("Link an account in Nexus > Alter Ego options to browse Inventory.");return;}
    auto& prepared=inventoryPresentation.Get(v,inventoryView.inventoryPreferences.presentation,selectedAccount);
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
    auto& hideZero=inventoryView.inventoryPreferences.hideZero;
    inventoryView.physicalContextStorage.clear();
    auto& transfer=nav.transfer;
    if(inventoryView.revealItem){
        nav.item=inventoryView.revealItem;nav.currency=false;nav.group.clear();inventoryView.groupRevealPending=grouped;query=std::to_string(inventoryView.revealItem);inventoryView.revealItem=0;
        scope.clear();binding.clear();rarity.clear();type.clear();characterFilter.clear();
        equipment={};transfer=0;
    }
    const bool multi=v->accounts.size()>1,all=multi&&selectedAccount.empty();
    const auto& accounts=prepared.accounts;
    const auto allowed=[&](const std::string& id){return std::any_of(accounts.begin(),accounts.end(),[&](const Account& a){return a.id==id;});};
    if(accounts.empty()){ResetInventoryPresentation();ImGui::TextDisabled("Select a linked account to browse.");return;}
    const auto& accessibleGuilds=prepared.accessibleGuilds;
    const auto liveAdmission=InventorySource::DisplayLiveItemAdmission(*v,selectedAccount);
    if(scope=="Guild bank"&&accessibleGuilds.empty())scope.clear();
    const auto liveCharacters=ProjectCharacters(characterFilter,v->bindings,v->credentialEpoch);
    InventorySource::PollVisibleDemand(selectedAccount,scope.empty()?"Items":scope,
        WalletMatchesSelection(scope,!characterFilter.empty(),binding,rarity,type,transfer!=0)&&equipment.Matches(type,"Currency"),
        GuildMatchesSelection(scope,!characterFilter.empty(),transfer!=0),scope,liveCharacters,{},
        RefreshEngine::InventoryBrowseUse(!binding.empty()||transfer!=0));
    const UI::SplitPanel split(listWidth,420.f,200.f,240.f);
    AlterEgo::UI::BeginChild("InventoryList",ImVec2(split.left,0),true);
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
            if(!physical&&!hideZero)c.push_back({"show_zero","Show zero",[&]{hideZero=true;saveSettings();}});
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
            for(const auto& r:v->inventory.liveItems)if(liveAdmission.Matches(r)&&LiveDisplayItem(r.slot)&&allowed(r.slot.account)&&!r.type.empty())types.insert(r.type);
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
            const auto collect=[&](const auto& r){
                if(r.type=="Armor"){weights.insert(r.armorWeight);armorTypes.insert(r.subtype);}
                if(r.type=="Weapon")weapons.insert(CatalogEquipment::TypeKey(r.type,r.subtype));
            };
            for(const auto& r:v->inventory.rows)if(allowed(r.slot.account))collect(r);
            for(const auto& r:v->inventory.liveItems)if(liveAdmission.Matches(r)&&LiveDisplayItem(r.slot)&&allowed(r.slot.account))collect(r);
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
            if(!physical&&ImGui::Checkbox("Hide Zero",&hideZero))saveSettings();
        },
        [&]{scope.clear();binding.clear();rarity.clear();type.clear();characterFilter.clear();equipment={};transfer=0;if(!physical&&!hideZero){hideZero=true;saveSettings();}},nullptr,nullptr,focusSearch);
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
    // Sample once per account. Receipt expiry is itself a presentation
    // change, even when the immutable private snapshot has not changed.
    std::map<std::string,int64_t> walletReceipts;
    std::set<std::string> walletAccounts;
    for(const auto& w:v->inventory.wallet)
        if(w.source==WalletEvidence::Live&&allowed(w.account))walletAccounts.insert(w.account);
    for(const auto& account:walletAccounts)
        if(auto stamp=InventorySource::CurrentLiveWalletStamp(*v,account))walletReceipts.emplace(account,*stamp);
    const bool walletEnabled=Live::RuntimeHost::Status().enabled;
    const bool walletChanged=!prepared.walletRowsInitialized||prepared.walletLiveEnabled!=walletEnabled||prepared.walletReceipts!=walletReceipts;
    if(walletChanged){
        prepared.walletLiveEnabled=walletEnabled;prepared.walletReceipts=std::move(walletReceipts);
        prepared.walletRows=LiveWallet::DisplayRows(v->inventory.wallet,walletEnabled,v->blockedCredentials);
        prepared.freshnessObservations.Reset();
        prepared.walletRowsInitialized=true;
        prepared.selectedCurrency=0;
        prepared.currencyRows.clear();
    }
    const auto walletFresh=[&](const WalletRow& w){
        if(w.source!=WalletEvidence::Live)return InventorySource::IsWalletFresh(*v,w);
        const auto stamp=prepared.walletReceipts.find(w.account);
        return stamp!=prepared.walletReceipts.end()&&stamp->second==w.observedUs;
    };
    const auto currencyName=InventoryCurrencyName;
    const auto quantityText=[](uint32_t id,bool currency,int64_t count){if(currency&&id==1)return std::to_string(count/10000)+"g "+std::to_string(count/100%100)+"s "+std::to_string(count%100)+"c";return std::to_string(count);};
    auto& prevKey=prepared.prevKey;auto& groups=prepared.groups;
    auto& projectionRevision=prepared.projectionRevision;auto& lastVisit=prepared.lastVisit;
    const int64_t freshnessBucket=transfer?Now()/10:0;
    const bool admissionChanged=!prepared.displaySelection||prepared.liveAdmission!=liveAdmission;
    if(admissionChanged){
        prepared.displaySelection.emplace(v->inventory,liveAdmission);
        prepared.freshnessObservations.Reset();
    }
    const auto& display=*prepared.displaySelection;
    const auto& liveStock=display.Stock();
    if(walletChanged||lastVisit!=visit||admissionChanged||!prevKey.Matches(showResults,physical,selectedAccount,tokens,scope,
        binding,rarity,type,selectedCharacters,0,0,transfer,freshnessBucket,catalogLink,equipment,!physical&&hideZero)){
        // Source is held by the page owner for every borrowed row.
        auto next=SearchInventory(v->inventory,accessibleGuilds,selectedCharacters,scope,binding,rarity,type,
            tokens,0,0,transfer!=0,showResults,physical,allowed,
            [&](const Row& row){return !liveStock.Supersedes(row.slot)&&InventorySource::IsFresh(*v,row);},InventorySource::IsGuildFresh,walletFresh,catalogLink,equipment,liveAdmission,&prepared.walletRows,&display);
        if(admissionChanged){prepared.layoutKey.clear();prepared.selectedItem.Reset();}
        prepared.liveAdmission=liveAdmission;
        prevKey={showResults,physical,selectedAccount,tokens,scope,binding,rarity,type,selectedCharacters,
            0,0,transfer,freshnessBucket,catalogLink,equipment,!physical&&hideZero};
        if(!physical&&hideZero)next.erase(std::remove_if(next.begin(),next.end(),[&](const Group& g){
            // A nonzero or genuinely unknown location keeps the item in the aggregate.
            return !InventoryQuantityVisible(true,g.count,g.shared,HasUnknownItemQuantity(g,[](const Slot&){return true;}));
        }),next.end());
        groups=std::move(next);lastVisit=visit;++projectionRevision;
    }
    const auto metaFor=[&](uint32_t id)->const ItemPresentation*{
        const auto it=v->inventory.metadata.find(id);return it==v->inventory.metadata.end()?nullptr:&it->second;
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
            for(const auto& g:groups){
                const auto add=[&](const auto* r){
                    if(!r->slot.character.empty())candidateCharacters.emplace(r->slot.account,r->slot.character);
                };
                for(const auto* r:g.locations)add(r);
                for(const auto* r:g.liveLocations)add(r);
            }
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
                const auto& g=groups[i];
                const auto counts=InventoryGroupCounts(g,[&](const Slot& s){
                    return IdentityGroupPath(*v,s.account,s.character,s.scope);
                });
                for(const auto& [path,count]:counts){
                    const bool unknown=HasUnknownItemQuantity(g,[&](const Slot& s){return GroupKey(IdentityGroupPath(*v,s.account,s.character,s.scope))==GroupKey(path);});
                    if(InventoryQuantityVisible(!physical&&hideZero,count,0,unknown))buckets[path].push_back({i,count});
                }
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
        const auto name=group.name.empty()?"Item #"+std::to_string(group.id):group.name;
        const auto* meta=metaFor(group.id);
        const auto current=GW2API::GetItemInfo(group.id);
        ImGui::PushID(static_cast<int>(group.id));
        const bool guildGroup=grouped&&std::any_of(group.guildLocations.begin(),group.guildLocations.end(),[&](const Row* r){return GroupKey(GuildGroupPath(r->slot.account))==path;});
        const bool unknown=HasUnknownItemQuantity(group,[&](const Slot& s){
            return !grouped||GroupKey(IdentityGroupPath(*v,s.account,s.character,s.scope))==path;
        });
        const auto amount=InventoryItemQuantityLabel(count,grouped?0:group.shared,guildGroup,unknown);
        auto hit=UI::CatalogRow(rowIndex,on,group.id,current?current->icon_url:meta?meta->icon:"",name,group.rarity,amount,false,-1,[&]{if(!group.name.empty())UI::DetailTooltip(name.c_str(),meta?PlainItemDescription(meta->description).c_str():nullptr,GetSkinRarityColor(group.rarity));});
        select(hit.clicked);
        const bool popup=ImGui::IsPopupOpen("##inventory_item_actions")||ImGui::IsItemClicked(ImGuiMouseButton_Right);
        std::map<std::pair<std::string,std::string>,int64_t> targets;
        if(popup&&FastLoadActionsEnabled()){
            const auto add=[&](const Slot& slot){
                if(!slot.character.empty()&&(!grouped||GroupKey(IdentityGroupPath(*v,slot.account,slot.character,slot.scope))==path))
                    targets[{slot.account,slot.character}]+=slot.count;
            };
            for(const auto* location:group.locations)add(location->slot);
            for(const auto* location:group.liveLocations)if(LiveQuantityKnown(location->slot))add(location->slot);
        }
        ItemMenu(group.id,name,group.chat,targets);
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
            prepared.matches.Reset();std::vector<PhysicalSection>{}.swap(prepared.layout);prepared.layoutKey.clear();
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
        const auto walletReceipt=prepared.walletReceipts.find(path.account);
        const auto walletStamp=path.storage=="Wallet"&&walletReceipt!=prepared.walletReceipts.end()?std::optional<int64_t>(walletReceipt->second):std::nullopt;
        const auto sampledNow=Now();
        const auto& evidence=prepared.freshnessObservations.Get(sampledNow,[&]{
            return InventorySource::StorageDisplayObservations(*v,display,prepared.walletRows,sampledNow);
        });
        const auto account=std::find_if(accounts.begin(),accounts.end(),[&](const auto& a){return a.id==path.account;});
        ScopeState guildState;
        if(guild)guildState={guildRow->id,"Guild bank",{},guildRow->status,guildRow->attempted,guildRow->success};
        const auto* stored=guild?&guildState:state!=v->scopes.end()?&state->second:nullptr;
        const ScopeKey key{guild?guildState.account:path.account,path.storage,path.character};
        const auto apiFreshness=InventorySource::InspectPublishedScope(std::get<0>(key),path.storage,path.character,
            stored,nullptr,guild||(account!=accounts.end()&&ScopePermitted(*account,path.storage)),sampledNow,RefreshStatus::Phase::Idle,{});
        const auto selectedEvidence=InventorySource::ResolveStorageFreshness(evidence,key,stored,apiFreshness,sampledNow);
        const bool liveObserved=selectedEvidence.live.count;
        if(!selectedEvidence.HasEvidence()){ImGui::TextDisabled("Storage has not been retrieved.");ImGui::EndChild();return;}
        const auto warning=guild?InventorySource::RetainedWarning(*guildRow):InventorySource::RetainedWarning(*v,path.account,path.storage,path.character);
        const bool selectedApi=selectedEvidence.api.count;
        if(*warning&&selectedApi&&(!liveObserved||std::string_view(warning)!="Storage changed since API retrieval"))
            ImGui::TextDisabled("%s%s",liveObserved?"API: ":"",warning);
        if(guild){ImGui::TextUnformatted("Shared coins:");ImGui::SameLine();RenderCoins(guildRow->coins);}
        // Filter matches reuse the same aggregate as List/Groups. All reported
        // physical slots remain present, including nonmatching items.
        const auto& destination=prepared.matches.Get(
            {projectionRevision,nav.group,inventoryView.inventoryPreferences.walletAlphabetical},[&]{
                return PreparePhysicalMatches(v->inventory,groups,path,inventoryView.inventoryPreferences.walletAlphabetical,&prepared.walletRows);
            });
        const auto& matches=destination.items;
        const bool filtering=catalogLink.active||!tokens.empty()||!binding.empty()||!rarity.empty()||!type.empty()||equipment.Active()||transfer;
        ImGui::PushID(nav.group.c_str());
        if(path.storage=="Wallet"){
            if(!prepared.layoutKey.empty()){std::vector<PhysicalSection>{}.swap(prepared.layout);prepared.layoutKey.clear();}
            const auto& visible=destination.wallet;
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
                if(w.source==WalletEvidence::Live&&ImGui::IsItemHovered())
                    UI::Hint(walletStamp&&*walletStamp==w.observedUs?"Live balance":"Retained Live balance; current value unverified");
                ImGui::PopID();
            });
            if(visible.empty())ImGui::TextDisabled("No matching reported currencies.");
        }else{
            auto& layoutKey=prepared.layoutKey;
            auto& layout=prepared.layout;
            const auto key=GroupBrowse::PathKey({nav.group,inventoryView.inventoryPreferences.combineBags?"1":"0",inventoryView.inventoryPreferences.combineBank?"1":"0"});
            if(layoutKey!=key){
                layoutKey=key;
                prepared.layoutLiveComplete=liveAdmission.CompleteScope(v->inventory.liveItems,path.account,path.storage,path.character);
                layout=PhysicalSections(v->inventory,path,inventoryView.inventoryPreferences.combineBags,inventoryView.inventoryPreferences.combineBank,liveAdmission,&liveStock);
            }
            // Source provenance is available on individual cell tooltips.
            const float size=36.f,gap=3.f,pitch=UI::CatalogGridPitch(size,gap);
            const auto drawCell=[&](const Row* row,const LiveItemEvidence* live,size_t ordinal,const EquipmentGridEvidence* equipmentCell){
                ImGui::PushID(static_cast<int>(ordinal));
                if((live&&!live->slot.id)||(!live&&(!row||!row->slot.id))){
                    UI::CatalogTile("##slot",size,0,"",false,IM_COL32(0,0,0,125),IM_COL32(120,110,90,100));
                    if(!live&&!row)UI::CatalogTileCount("?");
                    if(ImGui::IsItemHovered())UI::Hint(live?"Empty slot (Live)":row?"Empty slot (reported)":"Slot contents not reported");
                    ImGui::PopID();return;
                }
                const auto& slot=live?live->slot:row->slot;
                const auto current=GW2API::GetItemInfo(slot.id);
                const auto* meta=metaFor(slot.id);
                const auto& reportedName=live?live->name:row->name;
                const auto name=current&&!current->name.empty()?current->name:reportedName.empty()?"Item #"+std::to_string(slot.id):reportedName;
                const auto rarity=current?current->rarity:live?live->rarity:row->rarity;
                const auto color=GetSkinRarityColor(rarity);
                const bool matching=equipmentCell?
                    std::any_of(equipmentCell->retrieved.begin(),equipmentCell->retrieved.end(),[&](const Row* r){return matches.count(r)!=0;})||
                    std::any_of(equipmentCell->observed.begin(),equipmentCell->observed.end(),[&](const LiveItemEvidence* r){return destination.liveItems.count(r)!=0;}):
                    live?destination.liveItems.count(live)||(row&&row->slot.id==live->slot.id&&matches.count(row)):matches.count(row)!=0;
                const bool dim=filtering&&!matching,active=!nav.currency&&nav.item==slot.id;
                const auto bg=ImGui::ColorConvertFloat4ToU32(ImVec4(color.x*.18f,color.y*.18f,color.z*.18f,1.f));
                const auto border=ImGui::ColorConvertFloat4ToU32(dim?ImVec4(color.x*.55f,color.y*.55f,color.z*.55f,.85f):color);
                const auto url=current?current->icon_url:meta?meta->icon:std::string{};
                const auto hit=UI::CatalogTile("##slot",size,slot.count>0||slot.armoryQuantityUnknown||(live&&(LiveDisplayItem(slot)||slot.liveQuantityZero))||!url.empty()?slot.id:0,url,active,bg,border,
                    dim?IM_COL32(160,160,160,110):IM_COL32_WHITE);
                const auto count=equipmentCell?equipmentCell->RetrievedQuantity():PhysicalItemQuantity(row,live);
                // Armory ownership is account-wide, not a character stack.
                const auto badge=equipmentCell&&!count?std::string{}:
                    equipmentCell&&equipmentCell->IncompleteQuantity()?std::to_string(*count)+"+":PhysicalQuantityBadge(slot.scope,count);
                if(!badge.empty())UI::CatalogTileCount(badge);
                if(hit.hovered){
                    ImGui::BeginTooltip();
                    ImGui::TextColored(color,"%s",name.c_str());
                    const bool material=slot.scope=="Materials";
                    if(equipmentCell){
                        if(equipmentCell->armoryOwned)
                            ImGui::Text("Legendary Armory: %lld owned",static_cast<long long>(*equipmentCell->armoryOwned));
                        if(equipmentCell->SelectedEffect())ImGui::TextUnformatted("Legendary selection; no additional owned copy");
                        else if(count)ImGui::Text("%s quantity: %s%lld",equipmentCell->QuantitySource(),
                            equipmentCell->IncompleteQuantity()?"at least ":"",static_cast<long long>(*count));
                        else if(!equipmentCell->armoryOwned)ImGui::TextUnformatted("Observed equipment; quantity not established");
                        for(size_t i=0;i<equipmentCell->observed.size()&&i<8;++i)
                            ImGui::TextDisabled("%s",LocationLabel(equipmentCell->observed[i]->slot).c_str());
                        if(equipmentCell->observed.size()>8)
                            ImGui::TextDisabled("Additional locations: %zu",equipmentCell->observed.size()-8);
                    }else ImGui::TextUnformatted((slot.equipmentReference&&!count?std::string("Equipped reference; physical quantity not established"):PhysicalQuantityTooltip(count)).c_str());
                    const auto bagCapacity=EquippedBagObservation(slot)?slot.bagCapacity:std::nullopt;
                    const auto definitionCapacity=current&&current->type=="Bag"?TooltipCore::BagDefinitionCapacity(current->details):std::nullopt;
                    // Keep conflicting observed capacity visible; otherwise the shared item details show it once.
                    const bool showLocationCapacity=bagCapacity&&(current&&current->type=="Bag"?
                        definitionCapacity&&*definitionCapacity!=*bagCapacity:
                        !TooltipCore::BagNameStatesCapacity(name,*bagCapacity));
                    if(!material&&(!equipmentCell||equipmentCell->observed.empty()))ImGui::TextDisabled("%s",LocationLabel(slot,true,showLocationCapacity).c_str());
                    if(guild)ImGui::TextDisabled("Reported section/slot: %s",slot.position.c_str());
                    else{
                        const uint64_t capability=slot.scope=="Legendary Armory"?GWL_CAP_LEGENDARY_ARMORY:slot.scope=="Materials"?GWL_CAP_MATERIALS:
                            slot.scope=="Bank"?GWL_CAP_BANK:slot.scope=="Shared inventory"?GWL_CAP_SHARED_INVENTORY:
                            slot.scope=="Equipment"?GWL_CAP_EQUIPMENT:slot.scope=="Bags"?GWL_CAP_INVENTORY:0;
                        const bool accountScope=slot.character.empty();
                        const bool applicable=accountScope?Live::SourceUI::CurrentAccount(slot.account):
                            Live::SourceUI::CurrentCharacter(slot.account,slot.character);
                        const bool selectedEffect=equipmentCell?equipmentCell->SelectedEffect():
                            live?SelectedLegendaryEffect(*live):SelectedLegendaryEffect(*row);
                        const bool armoryLive=slot.physicalLiveArmory||slot.armoryQuantityUnknown;
                        auto source=Live::SourceUI::Label(Live::RuntimeHost::Status(),capability,
                            applicable,live!=nullptr||armoryLive,(!live&&!armoryLive)||(!selectedEffect&&!LiveQuantityKnown(slot)&&count.has_value()&&
                                (!equipmentCell||equipmentCell->HasApiQuantity())));
                        if(live&&!selectedEffect&&!LiveQuantityKnown(slot)&&count)
                            source.text=equipmentCell?equipmentCell->QuantitySource(true):"Live location; API quantity";
                        if(live&&liveAdmission.Retained(*live))source.text=!selectedEffect&&count&&!LiveQuantityKnown(slot)?
                            (equipmentCell?equipmentCell->QuantitySource(true):"Live (retained) location; API quantity"):"Live (retained)";
                        Live::SourceUI::Text(source);
                    }
                    const auto equipmentBinding=live?std::nullopt:liveAdmission.EquipmentBindingFor(slot);
                    const bool retainedBinding=live&&row&&row->slot.id==slot.id&&
                        (row->slot.count==slot.count||!LiveQuantityKnown(slot))&&!slot.liveBinding;
                    const auto* instanceBinding=equipmentBinding?&*equipmentBinding:retainedBinding?&row->slot:&slot;
                    const bool individual=!equipmentCell||
                        (equipmentCell->observed.size()+equipmentCell->retrieved.size()<=1)||
                        (equipmentCell->observed.size()==1&&equipmentCell->retrieved.size()==1&&live&&row&&live->slot.position==row->slot.position);
                    if(individual&&instanceBinding->binding!=Binding::Unknown)ImGui::TextDisabled("%s%s",
                        retainedBinding?"API: ":equipmentBinding?"Live: ":"",BindingName(instanceBinding->binding));
                    if(individual&&instanceBinding->binding==Binding::Character&&!instanceBinding->boundTo.empty())
                        ImGui::TextWrapped("%sBound to %s",retainedBinding?"API: ":"",instanceBinding->boundTo.c_str());
                    if(individual&&instanceBinding->liveBinding){
                        const auto policy=ItemBinding::PolicySummary(*instanceBinding->liveBinding);
                        if(!policy.empty())ImGui::TextDisabled("%s",policy.c_str());
                    }
                    if(individual&&slot.charges>=0)ImGui::Text("Charges: %lld",static_cast<long long>(slot.charges));
                    if(material){
                        const auto type=current?current->type:live?live->type:row->type;
                        if(!type.empty()&&type!="Unknown")ImGui::TextUnformatted(CatalogEquipment::CategoryDisplayLabel(type).c_str());
                    }
                    if(current)RenderItemDefinitionDetails(*current,material?TooltipCore::ItemAll&~TooltipCore::ItemType:TooltipCore::ItemAll,true,material,bagCapacity);
                    else if(meta&&!meta->description.empty()){
                        const auto description=PlainItemDescription(bagCapacity?TooltipCore::BagDescriptionWithoutCapacity(meta->description,*bagCapacity):meta->description);
                        if(!description.empty())ImGui::TextWrapped("%s",description.c_str());
                    }
                    ImGui::EndTooltip();
                }
                std::map<std::pair<std::string,std::string>,int64_t> targets;
                if(equipmentCell&&count&&*count>0&&!slot.character.empty()&&
                   !EquipmentSocketReference(slot)&&!InstalledObservation(slot))
                    targets[{slot.account,slot.character}]=*count;
                else if(!equipmentCell&&!live&&!guild&&!slot.character.empty()&&slot.count>0&&!InstalledObservation(slot))targets[{slot.account,slot.character}]=slot.count;
                ItemMenu(slot.id,name,live?live->chat:row->chat,targets);
                if(hit.clicked&&!active){MarkInventoryNavigation();nav.item=slot.id;nav.currency=false;}
                ImGui::PopID();
            };
            bool scrollPending=physicalReveal;
            for(const auto& section:layout){
                ImGui::PushID(section.key.c_str());
                const auto label=section.label+(section.capacity?" ("+std::to_string(*section.capacity)+" slots)":"");
                const auto expansion=GroupBrowse::PathKey({"physical",nav.group,section.key});
                size_t found=section.cells.size();
                if(scrollPending&&!nav.currency&&nav.item)
                    for(size_t i=0;i<section.cells.size();++i)if(section.ItemAt(i)==nav.item){found=i;break;}
                if(found!=section.cells.size())GroupBrowse::Reveal(inventoryView.expandedInventoryGroups,expansion,true);
                const bool open=GroupBrowse::Expanded(inventoryView.expandedInventoryGroups,expansion,true);
                if(UI::DisclosureHeading("##section",open,label.c_str())&&GroupBrowse::Toggle(inventoryView.expandedInventoryGroups,expansion))saveSettings();
                UI::ExpansionItemContext("##physical_group_expansion",false,true,[&](bool value){
                    if(GroupBrowse::SetExpanded(inventoryView.expandedInventoryGroups,expansion,true,value))saveSettings();
                });
                if(open){
                    const int cols=UI::CatalogGridColumns(ImGui::GetContentRegionAvail().x,size,gap);
                    const int rows=(static_cast<int>(section.cells.size())+cols-1)/cols;
                    if(found!=section.cells.size()){
                        const float y=ImGui::GetCursorPosY()+static_cast<float>(found/static_cast<size_t>(cols))*pitch;
                        ImGui::SetScrollY(ImMax(0.f,y-ImGui::GetWindowHeight()*.5f));scrollPending=false;
                    }
                    UI::CatalogLines(rows,pitch,gap,[&](int r){
                        for(int c=0;c<cols;++c){
                            const size_t i=static_cast<size_t>(r)*cols+c;if(i>=section.cells.size())break;
                            if(c)ImGui::SameLine(0,gap);drawCell(section.cells[i],section.LiveAt(i),i,section.EquipmentAt(i));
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
    if(selected==groups.end()){prepared.selectedItem.Reset();prepared.selectedCurrency=0;std::vector<const WalletRow*>{}.swap(prepared.currencyRows);ImGui::TextWrapped("Select an item or currency to view details.");ImGui::EndChild();return;}
    const auto& group=*selected;
    const auto groupQuantity=grouped?groupCounts.find({static_cast<size_t>(selected-groups.begin()),nav.group}):groupCounts.end();
    if(group.currency){
        prepared.selectedItem.Reset();
        const auto& w=*group.balances.front();
        UI::CatalogBanner(group.name,"Currency","");
        ImGui::PushID("currency_details");ImGui::PushID(static_cast<int>(group.id));
        ItemMenu(group.id,group.name,{}, {},true);
        ImGui::TextDisabled("Currency ID: %u",group.id);
        if(prepared.selectedCurrency!=group.id||prepared.currencyAccount!=selectedAccount){
            prepared.currencyRows.clear();prepared.currencyTotal=0;
            for(const auto& balance:prepared.walletRows)
                if(balance.id==group.id&&allowed(balance.account)&&balance.value>=0){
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
            ImGui::SameLine();
            if(balance.source==WalletEvidence::Live)
                Live::SourceUI::Text({walletFresh(balance)?"Live":"Live (retained)",false},"| ");
            else{
                Live::SourceUI::Text({LiveWallet::ApiEvidence(balance)?"API":"Source unknown",!LiveWallet::ApiEvidence(balance)},"| ");
                const auto warning=InventorySource::RetainedWarning(*v,balance.account,"Wallet");
                if(*warning)ImGui::TextDisabled("%s",warning);
            }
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
    if(prepared.selectedCurrency){prepared.selectedCurrency=0;std::vector<const WalletRow*>{}.swap(prepared.currencyRows);}
    const auto definition=GW2API::GetItemInfo(group.id);
    const auto name=definition&&!definition->name.empty()?definition->name:group.name.empty()?"Item #"+std::to_string(group.id):group.name;
    const auto* meta=metaFor(group.id);
    const auto& itemRarity=definition?definition->rarity:group.rarity;
    const auto& itemType=definition?definition->type:group.type;
    const auto locations=v->index.find(group.id);
    const auto& detail=prepared.selectedItem.Get({group.id,selectedAccount,orderRevision,guildEligible},[&]{
        return PrepareSelectedItem(v->inventory,CachedOrderedLocationRows(v,group.id,orderRevision),
            group.id,accessibleGuilds,guildEligible,allowed,liveAdmission,&display);
    });
    const auto total=detail.personalTotal,observed=detail.observedTotal;
    std::string subtitle;
    if(!itemRarity.empty()&&itemRarity!="Unknown")subtitle=itemRarity;
    if(!itemType.empty()&&itemType!="Unknown"){if(!subtitle.empty())subtitle+=" / ";subtitle+=CatalogEquipment::CategoryDisplayLabel(itemType);}
    const auto quantity=std::string("Qty owned: ")+
        (detail.unknownQuantity?InventoryItemQuantityLabel(total,0,false,true):UI::GroupDigits(std::to_string(total)));
    UI::CatalogBanner(name,subtitle,itemRarity,quantity,group.id,definition?definition->icon_url:std::string{},ImGui::GetStyleColorVec4(ImGuiCol_Text));
    ImGui::PushID(static_cast<int>(group.id));ItemMenu(group.id,name,group.chat,detail.loadTargets);ImGui::PopID();
    // Template-instance and socket-reference counts are not owned quantities.
    if(observed){
        const auto loose=detail.unknownQuantity?InventoryItemQuantityLabel(total-observed,0,false,true):UI::GroupDigits(std::to_string(total-observed));
        const auto installed=UI::GroupDigits(std::to_string(observed));
        ImGui::TextDisabled("%s loose · %s installed",loose.c_str(),installed.c_str());
        if(ImGui::IsItemHovered())UI::Hint("Socket IDs may represent shared template references or selected legendary effects. Installed observations are not verified physical ownership or loose stock.");
    }
    if(total!=group.count||detail.unknownQuantity!=HasUnknownItemQuantity(group,[](const Slot&){return true;}))
        ImGui::TextDisabled("Matching personal quantity: %s",InventoryItemQuantityLabel(group.count,0,false,HasUnknownItemQuantity(group,[](const Slot&){return true;})).c_str());
    const auto sharedTotal=detail.sharedTotal;
    if(sharedTotal||group.shared)ImGui::Text("Shared guild quantity: %lld",static_cast<long long>(sharedTotal));
    if(sharedTotal!=group.shared)ImGui::TextDisabled("Matching shared quantity: %lld",static_cast<long long>(group.shared));
    if(groupQuantity!=groupCounts.end()&&groupQuantity->second!=total&&groupQuantity->second!=group.count){
        const bool unknown=HasUnknownItemQuantity(group,[&](const Slot& slot){
            return GroupKey(IdentityGroupPath(*v,slot.account,slot.character,slot.scope))==nav.group;
        });
        ImGui::TextDisabled("Selected group: %s",InventoryItemQuantityLabel(groupQuantity->second,0,false,unknown).c_str());
    }
    InventoryLocations::Render(*v,detail,group.id,name,group.chat,multi,guildEligible,professionForKey);
    auto flags=v->inventory.flags.find(group.id);
    constexpr unsigned detailParts=TooltipCore::ItemAll;
    const bool bound=flags!=v->inventory.flags.end()&&(flags->second.accountBound||flags->second.soulbound||flags->second.bindOnUse);
    ItemInfo prior;
    const bool fallback=!definition&&meta&&meta->complete;
    if(fallback){prior.name=name;prior.type=itemType;prior.rarity=itemRarity;prior.description=meta->description;prior.details=meta->details;}
    const bool info=definition?HasItemDefinitionDetails(*definition,detailParts,true)||TooltipCore::VendorValue(definition->optional_metadata).has_value():
        fallback?HasItemDefinitionDetails(prior,detailParts,true):true;
    if(bound||info)RenderSectionHeader("Item Information",UI::SectionGold);
    std::string bindingText;
    const auto appendBinding=[&](const std::string& text){
        if(!bindingText.empty())bindingText+=" · ";
        bindingText+=text;
    };
    // Only summarize actual binding when every displayed instance agrees.
    std::optional<std::pair<Binding,std::string>> commonBinding;
    bool uniform=true;
    for(const auto& location:detail.locations)for(auto i:location.rows){
        const auto& slot=detail.RowAt(v->inventory,i).slot;
        if(InstalledObservation(slot)||slot.equipmentReference)continue;
        if(slot.binding==Binding::Unknown){uniform=false;continue;}
        const auto value=std::make_pair(slot.binding,slot.boundTo);
        if(!commonBinding)commonBinding=value;
        else if(*commonBinding!=value)uniform=false;
    }
    if(uniform&&commonBinding&&commonBinding->first==Binding::Character)
        appendBinding(commonBinding->second.empty()?"Soulbound":"Soulbound to "+commonBinding->second);
    else if(uniform&&commonBinding&&commonBinding->first==Binding::Account)
        appendBinding("Account bound");
    else if(flags!=v->inventory.flags.end()){
        if(flags->second.accountBound)appendBinding("Account bound on acquire");
        if(flags->second.soulbound)appendBinding("Character bound on acquire");
        if(flags->second.bindOnUse)appendBinding("Binds on use");
    }
    if(!bindingText.empty())ImGui::TextWrapped("%s",bindingText.c_str());
    if(definition){
        RenderCompactItemInformation(*definition);
    }
    else if(fallback){
        // Retain a verified snapshot fallback without making it a competing owner.
        RenderCompactItemInformation(prior);
    }else ImGui::TextDisabled("Detailed metadata not retrieved.");
    {
        using Skinventory::Commerce;
        const auto status=Commerce::GetItemPriceStatus(group.id);
        RenderSectionHeaderAction("Acquisition",UI::SectionGold,[&]{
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
            const auto balance=quote->buyFromTP?Acquisition::InspectCoinBalance(quote->buyFromTP,selectedAccount,*v):Acquisition::StockProgress{};
            Acquisition::View::DrawInventoryMarketQuote(*quote,balance);
            SellableQuantity all,matching;
            const auto f=v->inventory.flags.find(group.id);
            if(f!=v->inventory.flags.end()){
                const auto add=[&](SellableQuantity& quantity,const Row& row){
                    if(!liveStock.Supersedes(row.slot)){
                        const auto binding=liveStock.BindingFor(row.slot);
                        const auto* current=liveStock.Position(row.slot);
                        const bool currentBinding=current&&!liveAdmission.Retained(*current)&&liveStock.Agrees(row.slot)&&current->slot.liveBinding.has_value();
                        quantity.Add(binding&&(!current||!liveAdmission.Retained(*current))?*binding:row.slot,f->second,currentBinding||InventorySource::IsFresh(*v,row),allowed(row.slot.account));
                    }
                };
                if(locations!=v->index.end())for(auto idx:locations->second)
                    add(all,v->inventory.rows[idx]);
                // Reuse the exact rows already selected by the local filter
                // projection; do not reimplement its predicates or use its
                // unqualified total (which can include unsellable stock).
                for(const auto* row:group.locations)add(matching,*row);
                for(const auto& row:v->inventory.liveItems){
                    if(row.slot.id!=group.id||!display.DisplayLive(row)||!LiveQuantityKnown(row.slot)||liveAdmission.Retained(row))continue;
                    all.Add(row.slot,f->second,true,allowed(row.slot.account));
                    if(std::find(group.liveLocations.begin(),group.liveLocations.end(),&row)!=group.liveLocations.end())
                        matching.Add(row.slot,f->second,true,allowed(row.slot.account));
                }
            }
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
            renderEstimate("Net sale - all locations",all);
            if(all.count!=matching.count)renderEstimate("Net sale - matching filters",matching);
            ImGui::TextDisabled("%s",quote->age.c_str());
        }else if(status.price&&Skinventory::HasExactPriceObservation(*status.price,group.id)&&!status.price->tradeable)ImGui::TextDisabled("Not tradeable");
        else ImGui::TextDisabled("Price not retrieved");
        if(status.pending||status.retry_at>now||(status.price&&(now<status.price->fetched_at_unix||now-status.price->fetched_at_unix>=Commerce::PriceTTL)))
            ImGui::TextDisabled("%s",Skinventory::DescribePriceStatus(status.price,status.pending,status.retry_at,now,Commerce::PriceTTL).c_str());
        if(!quote&&status.price)
            RefreshUI::Timestamp(static_cast<std::time_t>(status.price->fetched_at_unix),"Trading Post price");
    }
    Acquisition::Panel(Acquisition::Surface::Inventory,
        {Acquisition::ScopeIdentity::Numeric(Acquisition::EntityType::Item,group.id),
            Acquisition::EntityType::Item,name},selectedAccount,false);
    ImGui::EndChild();
}
void RenderInventoryStatusRow(const std::string& selectedAccount){
    // Called after RenderInventory in the same frame. Do not re-read the
    // background publication or resample Live admission behind the page.
    auto* presented=inventoryPresentation.Current(selectedAccount);
    auto v=presented?presented->source:InventorySource::ReadDisplay(selectedAccount);
    const auto accounts=SelectedAccounts(*v,selectedAccount);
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
    const auto displayAdmission=presented?presented->liveAdmission:InventorySource::DisplayLiveItemAdmission(*v,selectedAccount);
    const auto storageUse=RefreshEngine::InventoryBrowseUse(!nav.binding.empty()||nav.transfer!=0);
    using Observations=InventoryPresentationState::ScopeObservations;
    Observations fallback;
    const Observations* observations=nullptr;
    if(presented){
        observations=&presented->freshnessObservations.Get(now,[&]{
            return InventorySource::StorageDisplayObservations(*v,*presented->displaySelection,presented->walletRows,now);
        });
    }else{
        const InventoryDisplaySelection display(v->inventory,displayAdmission);
        const auto walletRows=LiveWallet::DisplayRows(v->inventory.wallet,Live::RuntimeHost::Status().enabled,v->blockedCredentials);
        fallback=InventorySource::StorageDisplayObservations(*v,display,walletRows,now);
        observations=&fallback;
    }
    const auto phaseFor=[&](const ScopeKey& key){
        const auto shared=sharedWork.Get({v->credentialEpoch,key});
        if(shared!=R::Phase::Idle)return shared;
        return active&&*active==key?R::Phase::Working:pending&&*pending==key?R::Phase::Queued:R::Phase::Idle;
    };
    // Selected source/age and refresh activity are independent projections
    // of the same publication. Provenance is cached with the page selection.
    const auto inspect=[&](R::DisplayRows* summaries=nullptr,R::DisplayRows* failures=nullptr,R::DisplayRows* waits=nullptr,R::Aggregate* displayed=nullptr){
        R::Aggregate aggregate;
        std::map<std::string,InventorySource::StorageFreshnessSummary> summary;
        const auto mark=[&](const Account& a,const std::string& dataset,const std::string& ch={}){
            const ScopeKey key{a.id,dataset,ch};
            // Coverage and rows must describe the same immutable publication.
            // Live activity is supplied independently by phaseFor.
            const auto it=v->scopes.find(key),live=work.scopes.find(key);
            const auto coverage=InventorySource::AutomaticCoverage(*v,a.id,dataset,ch,storageUse);
            auto inspected=InventorySource::InspectPublishedScope(a.id,dataset,ch,it!=v->scopes.end()?&it->second:nullptr,
                live!=work.scopes.end()?&live->second:nullptr,ScopePermitted(a,dataset),now,phaseFor(key),coverage);
            inspected.demandAllowed=allAuto||(!autoAccount.empty()&&a.id==autoAccount);
            aggregate.Add(inspected,now);
            const auto label=dataset=="Equipment"?std::string("Equipment (API)"):dataset;
            if(summaries||displayed){
                const auto* stored=it!=v->scopes.end()?&it->second:nullptr;
                const auto apiFreshness=InventorySource::InspectPublishedScope(a.id,dataset,ch,
                    stored,nullptr,ScopePermitted(a,dataset),now,R::Phase::Idle,{});
                const auto selected=InventorySource::ResolveStorageFreshness(*observations,key,stored,apiFreshness,now);
                if(displayed)selected.AppendTo(*displayed,now);
                if(summaries)summary[dataset].Merge(selected);
            }
            if(waits&&waits->size()<12&&R::Project(inspected,now)==R::Kind::Sync){
                const auto owner=Display(a)+(ch.empty()?std::string{}:" / "+ch);
                const auto demand=InventorySource::PollingDemand(*v,displayAdmission,a.id,dataset,ch,InventorySource::StorageRequiredFields(storageUse));
                const auto fields=dataset=="Bags"||dataset=="Equipment"||dataset=="Bank"||dataset=="Shared inventory"?
                    " / "+InventorySource::StorageApiFields(demand.remainder):std::string{};
                waits->push_back({owner+" / "+dataset+fields,"API eligible in "+R::Duration(inspected.eligibility.at-now)});
            }
            if(failures&&inspected.failed&&failures->size()<12){
                auto row=R::ScopeActivityRow(label,inspected,now);
                if(inspected.success>0&&inspected.success<=now)row.value+="; prior data retained";
                failures->push_back(std::move(row));
            }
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
                    mark(a,"Roster");aggregate.missing=true;if(displayed)displayed->missing=true;continue;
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
            if(displayed||summaries){
                const auto selected=InventorySource::ResolveStorageFreshness(*observations,{id,"Guild bank",{}},&state,
                    InventorySource::InspectScope(id,"Guild bank",{},&state,access.access==R::Access::Allowed,now,R::Phase::Idle),now);
                if(displayed)selected.AppendTo(*displayed,now);
                if(summaries)summary["Guild bank"].Merge(selected);
            }
            if(failures&&inspected.failed&&failures->size()<12){
                auto row=R::ScopeActivityRow("Guild bank",inspected,now);
                if(inspected.success>0&&inspected.success<=now)row.value+="; prior data retained";
                failures->push_back(std::move(row));
            }
        }
        if(summaries)for(const auto& [name,group]:summary)summaries->push_back(group.Row(name,now));
        return aggregate;
    };
    const auto acquisition=Acquisition::Inspect(Acquisition::Surface::Inventory);
    R::Aggregate displayed;
    const auto aggregate=inspect(nullptr,nullptr,nullptr,&displayed);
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
        R::DisplayRows failures,waits;inspect(nullptr,&failures,&waits);
        rows.insert(rows.end(),waits.begin(),waits.end());
        rows.insert(rows.end(),failures.begin(),failures.end());
        if(aggregate.failed>failures.size())
            rows.push_back({"Additional failures",std::to_string(aggregate.failed-failures.size()),R::Tone::Warning});
        if(operationBusy&&!work.current.empty())
            rows.push_back({"Storage operation",work.current});
        else if(operationBusy&&active)
            rows.push_back({"Storage operation",std::get<1>(*active)});
        else if(operationBusy&&!aggregate.working&&!aggregate.queued)
            rows.push_back({"Storage operation","Background storage or account work"});
        if(!v->inventory.privateReadFailed&&v->inventory.metadataError.empty()&&
           v->inventory.NeedsLocalProjection(Cache::InventoryPublicGeneration()))
            rows.push_back({"Local metadata","Reconciliation pending; no API request"});
        const auto detail=Acquisition::Inspect(Acquisition::Surface::Inventory,true);
        rows.insert(rows.end(),detail.activity.begin(),detail.activity.end());return rows;
    };
    const bool incompatible=(characterFiltered&&(characters.addresses.empty()||(scope!="Items"&&scope!="Bags"&&scope!="Equipment")))||(scope=="Wallet"&&!includeWallet)||(scope=="Guild bank"&&!includeGuild);
    const auto label=kind!=primary?(acquisition.busy?std::string("Refreshing acquisition"):std::string("Acquisition queued")):
        kind==R::Kind::Sync?std::string("Awaiting API sync"):R::ActivityLabel(kind,now,aggregate.retryAt);
    const char* disabledReason=accounts.empty()?"Link or select an account.":incompatible?"The current storage and character filters are incompatible.":
        operationBusy?"A storage or account operation is already in progress.":nullptr;
    const bool storageAction=!operationBusy&&!accounts.empty()&&!incompatible;
    const auto freshnessLabel=R::RetainedFreshnessLabel(displayed);
    if(RefreshUI::Row("native_inventory_refresh",displayed,"inventory scope",
        RefreshUI::StatusState(kind),{},!storageAction&&!acquisition.canRefresh,nullptr,label.c_str(),true,now,
        acquisition.canRefresh?nullptr:disabledReason,
        nullptr,nullptr,false,nullptr,RefreshUI::LazyDetail::From(detailProvider),RefreshUI::LazyRows::From(freshnessProvider),
        RefreshUI::LazyRows::From(activityProvider),freshnessLabel.c_str(),R::FreshnessStyle::Retained)){
        if(storageAction)InventorySource::RequestManualRefresh(accounts,v->credentialEpoch,scope,characters,includeWallet,includeGuild);
        Acquisition::ManualRefresh(Acquisition::Surface::Inventory);
    }
}
}
