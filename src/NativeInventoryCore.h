#pragma once
#include <nlohmann/json.hpp>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>
#include <algorithm>
#include <cctype>
#include <set>
#include <map>
#include <tuple>
#include <string_view>
#include <charconv>
#include "SkinSearchCore.h"
#include "RefreshPolicy.h"
#include "PrivateObservationCore.h"

namespace AlterEgo::NativeInventory {
using Json=nlohmann::json;
enum class Binding { Unknown, Unbound, Account, Character };
enum class Access { Unknown, Available, Transferable, Restricted };
struct Slot {
    std::string account, scope, character, position, boundTo;
    uint32_t id=0;
    int64_t count=0;
    Binding binding=Binding::Unknown;
    int64_t stat=-1, charges=-1;
    std::vector<uint32_t> upgrades, infusions;
    std::optional<uint32_t> bagCapacity; // only equipped bag projection
    // Retrieval-only source evidence; not rehydrated into the Inventory UI.
    Cache::PrivateObservations::EquipmentValues sourceDetails;
};
struct BagContainer {
    uint32_t position=0;
    std::optional<uint32_t> item,capacity;
};
struct BagSnapshot {std::vector<Slot> slots;std::vector<BagContainer> containers;};
inline void CollectItemIds(std::set<uint32_t>& ids,const std::vector<Slot>& slots,const std::vector<BagContainer>& bags={}){
    for(const auto& bag:bags)if(bag.item)ids.insert(*bag.item);
    for(const auto& slot:slots)if(slot.count>0){ids.insert(slot.id);ids.insert(slot.upgrades.begin(),slot.upgrades.end());ids.insert(slot.infusions.begin(),slot.infusions.end());}
}
inline void CollectItemIds(std::set<uint32_t>& ids,const BagSnapshot& snapshot){CollectItemIds(ids,snapshot.slots,snapshot.containers);}
inline constexpr std::string_view EquippedBagPrefix="@bag/";
inline bool EquippedBagObservation(const Slot& s){
    return s.scope=="Bags"&&std::string_view(s.position).substr(0,EquippedBagPrefix.size())==EquippedBagPrefix;
}
inline Slot EquippedBagSlot(const std::string& account,const std::string& character,const BagContainer& bag){
    if(!bag.item)throw std::runtime_error("Cannot project an empty bag slot");
    Slot s;s.account=account;s.character=character;s.scope="Bags";
    s.position=std::string(EquippedBagPrefix)+std::to_string(bag.position);
    s.id=*bag.item;s.count=1;s.bagCapacity=bag.capacity;return s;
}
// Installed observations use a reserved position namespace, never an API
// position. They share the parent scope's verification stamp but are not loose
// stock and do not establish exact ownership (legendary effects can reuse IDs).
inline constexpr std::string_view InstalledPrefix="@installed/";
inline bool InstalledObservation(const Slot& s){
    return std::string_view(s.position).substr(0,InstalledPrefix.size())==InstalledPrefix;
}
inline Slot InstalledSlot(const Slot& parent,uint32_t id,int64_t count,std::string position){
    Slot s;s.account=parent.account;s.scope=parent.scope;s.character=parent.character;
    s.position=std::string(InstalledPrefix)+std::move(position);s.id=id;s.count=count;
    return s;
}
// Physical positions are zero-based API indices, including empty entries.
inline constexpr uint32_t BankSlotsPerTab=30;
inline std::optional<uint32_t> PositionIndex(std::string_view value){
    if(value.empty())return std::nullopt;
    uint32_t index=0;
    const auto result=std::from_chars(value.data(),value.data()+value.size(),index);
    // Leave room for one-based display; malformed cached values stay unknown.
    if(result.ec!=std::errc{}||result.ptr!=value.data()+value.size()||
       index==std::numeric_limits<uint32_t>::max())return std::nullopt;
    return index;
}
using PhysicalPosition=std::pair<uint32_t,uint32_t>;
inline std::optional<PhysicalPosition> DecodePhysicalPosition(const Slot& s){
    std::string_view position=s.position;
    if(InstalledObservation(s)){
        position.remove_prefix(InstalledPrefix.size());
        const auto separator=position.find('/');
        if(separator==std::string_view::npos)return std::nullopt;
        position.remove_prefix(separator+1);
    }
    if(s.scope=="Bank"||s.scope=="Shared inventory"){
        auto index=PositionIndex(position);if(!index)return std::nullopt;
        if(s.scope=="Bank")return PhysicalPosition{*index/BankSlotsPerTab+1,*index%BankSlotsPerTab+1};
        return PhysicalPosition{0,*index+1};
    }
    if(s.scope=="Bags"){
        const auto slash=position.find('/');
        if(slash==std::string_view::npos)return std::nullopt;
        const auto bag=PositionIndex(position.substr(0,slash)),slot=PositionIndex(position.substr(slash+1));
        if(bag&&slot)return PhysicalPosition{*bag+1,*slot+1};
    }
    return std::nullopt;
}
inline std::string LocationLabel(const Slot& s){
    std::string label=s.scope;
    if(!s.character.empty())label+=" / "+s.character;
    if(EquippedBagObservation(s)){
        const auto index=PositionIndex(std::string_view(s.position).substr(EquippedBagPrefix.size()));
        if(index)label+=" / Bag "+std::to_string(*index+1);
        label+=" / Equipped";if(s.bagCapacity)label+=" ("+std::to_string(*s.bagCapacity)+" slots)";
        return label;
    }
    if(const auto p=DecodePhysicalPosition(s)){
        if(s.scope=="Bank")label+=" / Tab "+std::to_string(p->first);
        else if(s.scope=="Bags")label+=" / Bag "+std::to_string(p->first);
        label+=" / Slot "+std::to_string(p->second);
    }
    if(InstalledObservation(s))label+=" / Installed (observed)";
    else if(s.scope=="Equipment"){const auto slash=s.position.find('/');if(slash!=std::string::npos)label+=" / "+s.position.substr(slash+1);}
    if(s.scope=="Legendary Armory")label+=" (unlocked count)";
    if(s.scope=="Delivery box")label+=" (not collected)";
    return label;
}
inline bool LocationLess(const Slot& a,const Slot& b){
    const auto groupA=std::tie(a.account,a.scope,a.character),groupB=std::tie(b.account,b.scope,b.character);
    if(groupA!=groupB)return groupA<groupB;
    const auto pa=DecodePhysicalPosition(a),pb=DecodePhysicalPosition(b);
    if(pa.has_value()!=pb.has_value())return pa.has_value();
    if(pa&&pb&&*pa!=*pb)return *pa<*pb;
    return a.position<b.position;
}
inline uint32_t ItemId(const Json& j) {
    if(!j.is_number_integer()) throw std::runtime_error("Invalid item ID");
    const auto n=j.get<int64_t>();
    if(n<=0||n>4294967295LL)throw std::runtime_error("Invalid item ID");
    return static_cast<uint32_t>(n);
}
inline Binding ParseBinding(const Json& j,bool reportsBinding) {
    if(j.contains("binding")) {
        if(!j.at("binding").is_string())return Binding::Unknown;
        const auto b=j.at("binding").get<std::string>();
        if(b=="Account")return Binding::Account;
        if(b=="Character")return Binding::Character;
        return Binding::Unknown;
    }
    return reportsBinding?Binding::Unbound:Binding::Unknown;
}
inline Access Accessibility(const Slot& s,const std::string& account,const std::string& character,
                            bool transferVerified) {
    if(EquippedBagObservation(s)||InstalledObservation(s)||account.empty()||s.account.empty()||s.binding==Binding::Unknown)return Access::Unknown;
    if(s.binding==Binding::Character) {
        if(s.account!=account)return Access::Restricted;
        if(s.boundTo.empty()||character.empty())return Access::Unknown;
        return s.boundTo==character?Access::Available:Access::Restricted;
    }
    if(s.scope=="Delivery box"||s.scope=="Equipment")return Access::Unknown;
    if(s.account==account)return Access::Available;
    if(s.binding==Binding::Account)return Access::Restricted;
    return transferVerified?Access::Transferable:Access::Unknown;
}
inline const char* BindingName(Binding b) {
    switch(b){case Binding::Unbound:return "Unbound";case Binding::Account:return "Account bound";
    case Binding::Character:return "Character bound";default:return "Unknown";}
}
inline Slot ParseSlot(const Json& row,const std::string& account,const std::string& scope,
                     const std::string& character,const std::string& position,bool reportsBinding) {
    if(!row.is_object()||account.empty()||position.empty())throw std::runtime_error("Invalid inventory slot");
    Slot s; s.account=account;s.scope=scope;s.character=character;s.position=position;
    s.id=ItemId(row.at("id"));
    s.count=Cache::PrivateObservations::Number(row.at("count"));
    s.binding=ParseBinding(row,reportsBinding);
    s.boundTo=row.value("bound_to",std::string{});
    if(row.contains("stats")&&!row.at("stats").is_null())s.stat=ItemId(row.at("stats").at("id"));
    if(row.contains("charges"))s.charges=Cache::PrivateObservations::Number(row.at("charges"));
    for(const auto* kind:{"upgrades","infusions"})if(row.contains(kind)){
        const auto& values=row.at(kind);
        if(!values.is_array())throw std::runtime_error("Invalid socket list");
        auto& dest=std::string(kind)=="upgrades"?s.upgrades:s.infusions;
        for(const auto& id:values)dest.push_back(ItemId(id));
    }
    if(scope=="Bank"||scope=="Shared inventory"||scope=="Bags"){
        namespace Source=Cache::PrivateObservations;
        Source::ItemAppearance(s.sourceDetails,0,0,row);
        // The UI projection normalizes these fields; retain exact optional
        // binding strings, explicit empty socket lists and reported charges.
        if(row.contains("binding")&&(row.at("binding").is_string()||row.at("binding").is_null()))
            Source::EquipmentField(s.sourceDetails,0,0,row,"binding","text");
        Source::EquipmentField(s.sourceDetails,0,0,row,"bound_to","text");
        Source::EquipmentField(s.sourceDetails,0,0,row,"charges","number");
        Source::EquipmentList(s.sourceDetails,0,0,row,"upgrades");
        Source::EquipmentList(s.sourceDetails,0,0,row,"infusions");
    }
    if(scope=="Materials")Cache::PrivateObservations::EquipmentField(s.sourceDetails,0,0,row,"category","id");
    return s;
}
// Stored gear has its own physical stack; expose each reported socket without
// copying the parent's binding, stats or accessibility to the upgrade.
inline void AppendStorageSockets(std::vector<Slot>& out,const Slot& parent){
    if(parent.scope!="Bank"&&parent.scope!="Shared inventory"&&parent.scope!="Bags")return;
    for(int kind=0;kind<2;++kind){
        const auto& ids=kind?parent.infusions:parent.upgrades;
        for(size_t i=0;i<ids.size();++i)
            out.push_back(InstalledSlot(parent,ids[i],parent.count,
                std::to_string(kind)+"-"+std::to_string(i)+"/"+parent.position));
    }
}
// Only positional sources report null as a physical slot observation.
inline bool PositionalSource(const std::string& scope){
    return scope=="Bank"||scope=="Shared inventory"||scope=="Bags"||scope=="Delivery box"||scope=="Guild bank";
}
inline std::vector<Slot> ParseArray(const Json& j,const std::string& account,const std::string& scope,
                                  const std::string& character={},const std::string& prefix={},
                                  bool reportsBinding=true) {
    if(!j.is_array()||j.size()>UINT32_MAX||account.empty())throw std::runtime_error("Invalid inventory array");
    std::vector<Slot> out;size_t i=0;
    for(const auto& row:j){const auto pos=prefix+std::to_string(i++);
        if(row.is_null()){
            if(PositionalSource(scope)){
                Slot empty;empty.account=account;empty.scope=scope;empty.character=character;empty.position=pos;
                out.push_back(std::move(empty)); // ID zero is an in-memory null marker, never an item ID.
            }
            continue;
        }
        auto s=ParseSlot(row,account,scope,character,pos,reportsBinding);
        if(s.count)AppendStorageSockets(out,s);
        if(s.count||PositionalSource(scope)||scope=="Materials"||scope=="Legendary Armory")
            out.push_back(std::move(s));
    }
    return out;
}
inline BagSnapshot ParseBags(const Json& j,const std::string& account,const std::string& character){
    const auto& bags=j.at("bags");if(!bags.is_array()||bags.size()>UINT32_MAX||account.empty()||character.empty())throw std::runtime_error("Invalid bags");
    BagSnapshot out;
    for(const auto& bag:bags){
        BagContainer container;container.position=static_cast<uint32_t>(out.containers.size());
        if(!bag.is_null()){
            if(!bag.is_object())throw std::runtime_error("Invalid bag container");
            container.item=ItemId(bag.at("id"));
            const auto& inventory=bag.at("inventory");
            if(!inventory.is_array())throw std::runtime_error("Invalid bag contents");
            if(bag.contains("size")&&!bag.at("size").is_null()){
                container.capacity=ItemId(bag.at("size"));
                if(*container.capacity!=inventory.size())throw std::runtime_error("Incomplete bag contents");
            }
            auto rows=ParseArray(inventory,account,"Bags",character,std::to_string(container.position)+"/");
            out.slots.insert(out.slots.end(),rows.begin(),rows.end());
        }
        out.containers.push_back(container);
    }
    return out;
}
// One ordinary physical equipment record may refer to several templates.
// Legendary parent references are not stock, but their sockets are evidence.
// Ordinary physical parent sockets and active legendary parent sockets are
// distinct from explicitly reported inactive Armory stacks. Real equipment
// responses contain both simultaneously, even for the same upgrade ID.
// Inactive legendary socket references, if present, lack physical identity:
// only retain a conservative excess over active sockets and standalone stock.
using SocketCounts=std::map<uint32_t,int64_t>;
inline void AddSocketCount(SocketCounts& counts,uint32_t id,int64_t count){
    auto& n=counts[id];
    if(count<0||count>std::numeric_limits<int64_t>::max()-n)throw std::runtime_error("Socket count overflow");
    n+=count;
}
inline SocketCounts SocketObservations(const Slot& parent){
    SocketCounts counts;
    for(auto id:parent.upgrades)AddSocketCount(counts,id,parent.count);
    for(auto id:parent.infusions)AddSocketCount(counts,id,parent.count);
    return counts;
}
inline std::vector<Slot> ParseEquipment(const Json& j,const std::string& account,const std::string& character){
    const auto& equipment=j.at("equipment");
    if(!equipment.is_array())throw std::runtime_error("Invalid equipment response");
    std::vector<Slot> out;size_t i=0;
    SocketCounts ordinary,standalone,activeLegendary,unqualified;
    std::map<uint32_t,SocketCounts> legendaryTabs;
    for(const auto& raw:equipment){
        if(!raw.is_object())throw std::runtime_error("Invalid equipment row");
        const auto location=raw.value("location",std::string{});
        const bool legendary=location=="LegendaryArmory"||location=="EquippedFromLegendaryArmory";
        const auto slot=raw.value("slot",std::string{});
        const bool tool=slot=="Sickle"||slot=="Axe"||slot=="Pick"||slot=="FishingRod"||slot=="FishingLure"||slot=="FishingBait";
        // Some character-wide tools omit the location field. For ordinary
        // gear an unknown location cannot establish physical ownership.
        if(!legendary&&location!="Equipped"&&location!="Armory"&&!(tool&&location.empty()))
            throw std::runtime_error("Unknown physical equipment location");
        auto row=raw;
        // An explicit count on a non-legendary slotless record is stock
        // evidence; a legendary parent unlock count is not socket multiplicity.
        if(legendary||!slot.empty()||!row.contains("count"))row["count"]=1;
        const auto pos=std::to_string(i++)+"/"+(slot.empty()?location:slot);
        auto parsed=ParseSlot(row,account,"Equipment",character,pos,true);
        if(!parsed.count)continue;
        const auto counts=SocketObservations(parsed);
        if(legendary){
            std::set<uint32_t> tabs;
            if(raw.contains("tabs")){
                const auto& list=raw.at("tabs");
                if(!list.is_array())throw std::runtime_error("Invalid equipment tabs");
                for(const auto& tab:list)tabs.insert(ItemId(tab));
            }
            if(location=="EquippedFromLegendaryArmory"){
                for(const auto& [id,n]:counts)AddSocketCount(activeLegendary,id,n);
                continue;
            }
            if(tabs.empty()){
                // No template identity: a single row is evidence, but rows
                // cannot safely be presumed to be simultaneous.
                for(const auto& [id,n]:counts)unqualified[id]=std::max(unqualified[id],n);
            }else for(auto tab:tabs)for(const auto& [id,n]:counts)
                AddSocketCount(legendaryTabs[tab],id,n);
            continue;
        }
        for(const auto& [id,n]:counts)AddSocketCount(ordinary,id,n);
        if(location=="Armory"&&slot.empty())AddSocketCount(standalone,parsed.id,parsed.count);
        out.push_back(std::move(parsed));
    }
    for(const auto& [tab,counts]:legendaryTabs){
        (void)tab;
        for(const auto& [id,n]:counts)unqualified[id]=std::max(unqualified[id],n);
    }
    for(const auto& [id,n]:unqualified){
        // Inactive legendary configurations may refer to upgrades already
        // represented in active gear or standalone Armory stacks. Never let
        // that ambiguity reduce the independently observed physical counts.
        const auto active=activeLegendary[id];
        const auto remaining=n>active?n-active:0;
        const auto separate=standalone[id];
        if(remaining>separate)AddSocketCount(ordinary,id,remaining-separate);
    }
    for(const auto& [id,n]:activeLegendary)AddSocketCount(ordinary,id,n);
    Slot parent;parent.account=account;parent.scope="Equipment";parent.character=character;
    for(const auto& [id,n]:ordinary){
        if(n>0)out.push_back(InstalledSlot(parent,id,n,"equipment/"+std::to_string(id)));
    }
    return out;
}
inline std::vector<Slot> ParseArmory(const Json& j,const std::string& account){
    auto rows=ParseArray(j,account,"Legendary Armory",{},{},false);
    std::set<uint32_t> seen;
    for(auto& row:rows){if(!seen.insert(row.id).second)throw std::runtime_error("Duplicate armory ID");row.binding=Binding::Account;}
    return rows;
}
struct CurrencyBalance {uint32_t id=0;int64_t value=0;};
inline int64_t Nonnegative(const Json& j){
    return Cache::PrivateObservations::Number(j);
}
inline std::vector<CurrencyBalance> ParseWallet(const Json& j){
    if(!j.is_array())throw std::runtime_error("Invalid wallet");
    std::vector<CurrencyBalance> out;std::set<uint32_t> seen;
    for(const auto& r:j){auto id=ItemId(r.at("id"));if(!seen.insert(id).second)throw std::runtime_error("Duplicate currency");out.push_back({id,Nonnegative(r.at("value"))});}
    return out;
}
// Independent delivery balance evidence; absence does not assert zero.
struct DeliveryCoins {int64_t observedUs=0;std::optional<int64_t> value;};
inline std::optional<DeliveryCoins> ParseDeliveryCoins(const Json& raw,int64_t stamp){
    if(!raw.is_object()||stamp<=0)throw std::runtime_error("Invalid delivery observation");
    if(!raw.contains("coins"))return std::nullopt;
    DeliveryCoins out{stamp,{}};
    if(!raw.at("coins").is_null())out.value=Nonnegative(raw.at("coins"));
    return out;
}
struct GuildSection {std::string id;int64_t capacity=0,coins=0;};
struct GuildStock {std::vector<Slot> slots;std::vector<GuildSection> sections;};
inline GuildStock ParseGuild(const Json& j,const std::string& guid){
    if(!j.is_array()||j.size()>UINT32_MAX||guid.empty())throw std::runtime_error("Invalid guild stash");
    GuildStock out;std::set<std::string> sections;int64_t totalCoins=0;
    for(const auto& r:j){
        auto section=std::to_string(ItemId(r.at("upgrade_id")));
        if(!sections.insert(section).second)throw std::runtime_error("Duplicate stash section");
        const auto& inv=r.at("inventory");
        if(!inv.is_array()||Nonnegative(r.at("size"))!=static_cast<int64_t>(inv.size()))throw std::runtime_error("Incomplete stash");
        auto slots=ParseArray(inv,guid,"Guild bank",{},section+"/",false);
        out.slots.insert(out.slots.end(),slots.begin(),slots.end());
        const auto coins=Nonnegative(r.at("coins"));
        if(coins>std::numeric_limits<int64_t>::max()-totalCoins)throw std::runtime_error("Guild coin total overflow");
        totalCoins+=coins;
        out.sections.push_back({section,Nonnegative(r.at("size")),coins});
    }
    return out;
}
inline int64_t FreshSeconds(const std::string& scope){
    return RefreshEngine::InventorySeconds(scope);
}
inline bool Due(const std::string& scope,int64_t attempted,int64_t success,int64_t now){
    return RefreshEngine::TimedEligibility(success,attempted,now,FreshSeconds(scope)).due;
}
struct ItemFlags {bool known=false,accountBound=false,soulbound=false,bindOnUse=false;};
inline ItemFlags ParseFlags(const Json& flags){
    if(!flags.is_array())throw std::runtime_error("Invalid flags");
    ItemFlags f;f.known=true;
    for(const auto& v:flags){auto s=v.get<std::string>();
        if(s=="AccountBound")f.accountBound=true;
        if(s=="SoulbindOnAcquire"||s=="SoulBindOnAcquire")f.soulbound=true;
        if(s=="AccountBindOnUse"||s=="SoulBindOnUse"||s=="SoulbindOnUse")f.bindOnUse=true;
    }return f;
}
inline bool UsableLoose(const Slot& s,const std::string& account,const std::string& character,
                       const ItemFlags& f,bool fresh,int64_t requestedStat=-1){
    if(EquippedBagObservation(s)||InstalledObservation(s)||!fresh||account.empty()||s.account!=account)return false;
    if(s.scope!="Bank"&&s.scope!="Shared inventory"&&s.scope!="Bags"&&s.scope!="Materials")return false;
    if(requestedStat>0&&requestedStat!=s.stat)return false;
    if(s.binding==Binding::Character)return !character.empty()&&s.boundTo==character;
    if(s.binding==Binding::Unknown)return f.known&&!f.soulbound&&s.scope=="Materials";
    if(f.known&&f.soulbound&&s.binding==Binding::Unbound)return false;
    return true;
}
inline bool PotentiallySellable(const Slot& s,const ItemFlags& f,bool fresh){
    if(!f.known||f.accountBound||f.soulbound)return false;
    if(s.binding!=Binding::Unbound&&!(s.scope=="Materials"&&s.binding==Binding::Unknown))return false;
    return UsableLoose(s,s.account,{},f,fresh);
}
// Count only eligible physical stock; unknown denotes arithmetic overflow,
// not an empty inventory. Use this same accumulator for both UI scopes.
struct SellableQuantity {
    std::optional<int64_t> count{0};
    void Add(const Slot& slot,const ItemFlags& flags,bool fresh,bool accountAllowed){
        if(!count||!accountAllowed||!PotentiallySellable(slot,flags,fresh))return;
        if(slot.count<=0||slot.count>std::numeric_limits<int64_t>::max()-*count){
            count.reset();return;
        }
        *count+=slot.count;
    }
};
inline std::string Lower(std::string s){for(auto& c:s)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));return s;}
// Character is one facet, regardless of the number of selected names.
// Account scope is a navigation context, not an additional item filter.
// Match the storage and character facets of the displayed Items view.
// Account-level storage has no character and is excluded by a character facet.
// Text, rarity and other item filters do not change the verified storage scope.
inline bool MatchesStorageView(const std::string& selectedScope,const std::set<std::string>& characters,
                               const std::string& scope,const std::string& character){
    return (selectedScope.empty()||selectedScope=="Items"||selectedScope==scope)&&
        (characters.empty()||(!character.empty()&&characters.count(character)!=0));
}
// Guild stock is never a character's stock or personally transferable.
inline bool GuildMatchesSelection(const std::string& scope,bool restricted,bool transfer){
    return (scope.empty()||scope=="Items"||scope=="Guild bank")&&!restricted&&!transfer;
}
// Wallet balances are not physical items: inapplicable facets exclude them.
inline bool WalletMatchesSelection(const std::string& scope,bool restricted,
                                const std::set<std::string>& binding,const std::set<std::string>& rarity,
                                const std::set<std::string>& type,bool transfer) {
    return (scope.empty()||scope=="Items"||scope=="Wallet")&&!restricted&&
        binding.empty()&&rarity.empty()&&(type.empty()||type.count("Currency"))&&!transfer;
}
inline bool WalletMatchesFacets(const std::string& scope,const std::set<std::string>& characters,
                                const std::set<std::string>& binding,const std::set<std::string>& rarity,
                                const std::set<std::string>& type,bool transfer) {
    return WalletMatchesSelection(scope,!characters.empty(),binding,rarity,type,transfer);
}
inline bool WalletMatchesBalance(int64_t value,bool fresh,int freshness,bool includeZero=false) {
    return (value>0||(includeZero&&value==0))&&(freshness!=1||fresh)&&(freshness!=2||!fresh);
}
// Search identity must never collide between ArenaNet item and currency IDs.
using SearchIdentity=std::pair<bool,uint32_t>;
inline bool CanBrowseItems(bool character, bool storage, bool binding, bool rarity,
                           bool type, bool freshness, bool quantity, bool transfer) {
    // Any real facet permits local browsing; account context and sort do not.
    return character||storage||binding||rarity||type||freshness||quantity||transfer;
}
inline bool Match(const std::string& name,uint32_t id,const std::vector<std::string>& words){
    return AlterEgo::Search::MatchesId(name,id,words);
}
inline bool Match(const std::string& name,uint32_t id,const std::string& query){
    return Match(name,id,Skinventory::Search::Words(query));
}
} // namespace AlterEgo::NativeInventory
