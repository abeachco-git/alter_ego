#pragma once
#include "NativeInventoryStore.h"
#include "InventoryGroupCore.h"
#include "CatalogLinkSearch.h"
#include "CatalogEquipmentFilters.h"
namespace AlterEgo::NativeInventory {
// Typed cache inputs for the existing filtered aggregate. Compare the resolved
// selection, not its persistence encoding; unresolved restrictions remain distinct
// from All. Source publication and visible visit are checked by the view owner.
struct InventorySearchKey {
    bool showResults=false,physical=false;
    std::string account;
    std::vector<std::string> tokens;
    std::string scope;
    std::set<std::string> binding,rarity,type;
    CharacterFilter characters;
    int freshness=0,minQuantity=0,transfer=0;
    int64_t freshnessBucket=0;
    Search::CatalogLink link;
    CatalogEquipment::Filters equipment;
    bool hideZero=false;
    bool Matches(bool show,bool phys,const std::string& acct,const std::vector<std::string>& words,
        const std::string& storage,const std::set<std::string>& bindings,const std::set<std::string>& rarities,
        const std::set<std::string>& types,const CharacterFilter& selected,int fresh,int quantity,int transferable,
        int64_t bucket,const Search::CatalogLink& catalogLink={},const CatalogEquipment::Filters& facets={},bool hide=false)const{
        if(hideZero!=hide||link!=catalogLink||!(equipment==facets))return false;
        if(std::tie(showResults,physical,account,tokens,scope,binding,rarity,type,freshness,minQuantity,transfer,freshnessBucket)!=
           std::tie(show,phys,acct,words,storage,bindings,rarities,types,fresh,quantity,transferable,bucket))return false;
        if(characters.restricted!=selected.restricted||characters.addresses.size()!=selected.addresses.size())return false;
        auto old=characters.addresses.begin();
        for(const auto& entry:selected.addresses){
            if(old->first!=entry.first||!CharacterIdentity::SameAddress(old->second,entry.second))return false;
            ++old;
        }
        return true;
    }
};
struct InventorySearchGroup{uint32_t id=0;int64_t count=0;std::string name;std::vector<const Row*> locations;bool currency=false;std::vector<const WalletRow*> balances;
        int64_t shared=0;std::vector<const Row*> guildLocations;
        // Qualified display locations; not a spendable-stock total.
        std::vector<const LiveItemEvidence*> liveLocations{};
        std::string rarity{},type{},chat{};
        std::vector<const LiveItemEvidence*> corroboratingLocations{};
};
// Group the same selected rows as search and detail. Usage contributes
// locations without manufacturing quantities, including in another group.
template<class Path>
std::map<GroupPath,int64_t> InventoryGroupCounts(const InventorySearchGroup& g,Path path){
    std::map<GroupPath,int64_t> counts;
    for(const auto* r:g.locations)counts[path(r->slot)]+=r->slot.count;
    for(const auto* r:g.liveLocations)counts[path(r->slot)]+=LiveQuantityKnown(r->slot)?r->slot.count:0;
    for(const auto* w:g.balances)counts[{w->account,{},"Wallet"}]+=w->value;
    for(const auto* r:g.guildLocations)counts[GuildGroupPath(r->slot.account)]+=r->slot.count;
    return counts;
}
// Pair retained instance metadata only where the common current selection
// has not superseded that occupant/quantity. Materials are semantic balances.
class InventoryDisplaySelection {
    LiveStockSelection selection;
    std::set<const LiveItemEvidence*> paired;
    std::map<const Row*,const LiveItemEvidence*> corroborated;
public:
    InventoryDisplaySelection(const Projection& p,const LiveItemAdmission& admission):
        selection(LiveStockSelection::From(p.liveItems,admission,p.rows)){
        for(const auto& row:p.rows){
            const auto& s=row.slot;
            const auto* match=selection.Position(s);
            if(match&&s.id&&match->slot.id==s.id&&!selection.Supersedes(s)){
                paired.insert(match);
                corroborated.emplace(&row,match);
            }
        }
    }
    const LiveStockSelection& Stock()const{return selection;}
    bool Replaced(const Row& row)const{return selection.Supersedes(row.slot);}
    bool QualifiedLive(const LiveItemEvidence& row)const{return selection.Selected(row);}
    // Equal independently observed quantities do not require API stock.
    bool LiveQuantityCorroborated(const Row& row)const{return selection.Agrees(row.slot);}
    const LiveItemEvidence* Corroboration(const Row& row)const{
        const auto it=corroborated.find(&row);
        return it==corroborated.end()?nullptr:it->second;
    }
    bool DisplayLive(const LiveItemEvidence& row)const{
        return !paired.count(&row)&&QualifiedLive(row);
    }
};
template<class Match>
bool HasLiveItemLocation(const InventorySearchGroup& group,Match match){
    return std::any_of(group.liveLocations.begin(),group.liveLocations.end(),
        [&](const auto* row){return match(row->slot);});
}
template<class Match>
bool HasUnknownItemQuantity(const InventorySearchGroup& group,Match match){
    return std::any_of(group.locations.begin(),group.locations.end(),[&](const auto* row){
        return match(row->slot)&&QuantityIncomplete(row->slot);
    })||std::any_of(group.liveLocations.begin(),group.liveLocations.end(),[&](const auto* row){
        return match(row->slot)&&DisplayOwnershipUnknown(*row,group.count);
    });
}
inline bool InventoryQuantityVisible(bool hideZero,int64_t count,int64_t shared,bool unknown){
    return !hideZero||count!=0||shared!=0||unknown;
}
inline std::string InventoryItemQuantityLabel(int64_t count,int64_t shared,bool guildGroup,bool unknown){
    if(guildGroup)return std::to_string(count)+" shared";
    std::string amount=unknown?(count?std::to_string(count)+" + ?":"?"):std::to_string(count);
    if(shared)amount+=" + "+std::to_string(shared)+" shared";
    return amount;
}
inline bool InventoryNameLess(const InventorySearchGroup& a,const InventorySearchGroup& b){
    const auto an=Lower(a.name),bn=Lower(b.name);
    return an==bn?SearchIdentity{a.currency,a.id}<SearchIdentity{b.currency,b.id}:an<bn;
}
inline std::string InventoryCurrencyName(const WalletRow& w){return w.name.empty()?"Currency #"+std::to_string(w.id):w.name;}
// Shared non-owning result projection for every presentation; qualification and
// freshness are supplied by the runtime owner, never by presentation code.
template<class Allowed,class ItemFresh,class GuildFreshFn,class WalletFresh>
std::vector<InventorySearchGroup> SearchInventory(const Projection& projection,
    const std::set<std::string>& accessibleGuilds,const CharacterFilter& selectedCharacters,
    const std::string& scope,const std::set<std::string>& binding,const std::set<std::string>& rarity,
    const std::set<std::string>& type,const std::vector<std::string>& tokens,int freshness,int minQuantity,
    bool transfer,bool showResults,bool physical,Allowed allowed,ItemFresh itemFresh,GuildFreshFn guildFresh,WalletFresh walletFresh,const Search::CatalogLink& link={},const CatalogEquipment::Filters& equipment={},const LiveItemAdmission& live={},const std::vector<WalletRow>* walletRows=nullptr,const InventoryDisplaySelection* selected=nullptr){
    std::vector<InventorySearchGroup> groups;
    const auto facet=[](const auto& values,const std::string& value){return values.empty()||values.count(value)!=0;};
    const auto currencyName=InventoryCurrencyName;
    const bool guildEligible=GuildMatchesSelection(scope,selectedCharacters.restricted,transfer);
    const bool walletEligible=WalletMatchesSelection(scope,selectedCharacters.restricted,binding,rarity,type,transfer)&&equipment.Matches(type,"Currency");
        std::map<SearchIdentity,size_t> index;
        const auto itemMatches=[&](const auto& row,const Slot& s){
            return MatchesStorageView(scope,{},s.scope,s.character)&&facet(binding,BindingName(s.binding))&&
                facet(rarity,row.rarity)&&equipment.Matches(type,row.type,row.subtype,row.armorWeight)&&link.Matches(LINK_ITEM,s.id)&&Match(row.name,s.id,tokens);
        };
        const auto freshnessMatches=[&](bool fresh){return (freshness!=1||fresh)&&(freshness!=2||!fresh);};
        const auto itemGroup=[&](const auto& row)->InventorySearchGroup&{
            const SearchIdentity key{false,row.slot.id};
            auto [it,inserted]=index.emplace(key,groups.size());
            if(inserted){
                InventorySearchGroup group;group.id=row.slot.id;
                group.name=row.name.empty()?"Item #"+std::to_string(row.slot.id):row.name;
                group.rarity=row.rarity;group.type=row.type;group.chat=row.chat;
                groups.push_back(std::move(group));
            }
            return groups[it->second];
        };
        const auto addItem=[&](const Row& row,bool shared){
            auto& group=itemGroup(row);
            (shared?group.shared:group.count)+=row.slot.count;
            (shared?group.guildLocations:group.locations).push_back(&row);
        };
        std::optional<InventoryDisplaySelection> local;
        if(!selected){local.emplace(projection,live);selected=&*local;}
        const auto& display=*selected;
        if(showResults)for(const auto& row:projection.rows){
            if(display.Replaced(row))continue;
            const auto* agreement=display.Corroboration(row);
            auto override=agreement&&!(transfer&&live.Retained(*agreement))?BindingOverride(row.slot,agreement->slot):live.EquipmentBindingFor(row.slot);
            const auto& s=override?*override:row.slot;
            if(!allowed(s.account)||!itemMatches(row,s))continue;
            if(!selectedCharacters.Matches(s.account,s.character))continue;
            const bool fresh=(freshness!=0||transfer)&&((agreement&&!live.Retained(*agreement)&&LiveQuantityKnown(agreement->slot)&&
                (!transfer||agreement->slot.liveBinding.has_value()))||itemFresh(row));
            if(!freshnessMatches(fresh))continue;
            if(transfer){auto f=projection.flags.find(s.id);if(EquippedBagObservation(s)||!fresh||s.binding!=Binding::Unbound||f==projection.flags.end()||f->second.accountBound||f->second.soulbound||s.scope=="Equipment"||s.scope=="Delivery box")continue;}
            addItem(row,false);
            if(agreement)itemGroup(row).corroboratingLocations.push_back(agreement);
        }
        if(showResults&&guildEligible)for(const auto& id:accessibleGuilds){
            const auto g=projection.guilds.find(id);
            if(g==projection.guilds.end()||(freshness!=0&&!freshnessMatches(guildFresh(g->second))))continue;
            for(const auto& row:g->second.rows)if(itemMatches(row,row.slot))addItem(row,true);
        }
        // Use qualified Live quantities at their independently known
        // coordinates. Unknown quantity is not a zero or a stock grant.
        if(showResults&&live.HasReceipts())
            for(const auto& row:projection.liveItems){
                const auto& s=row.slot;
                // Explicit material or positional zero remains inspectable in the
                // physical view. Do not enumerate zero balances as held items.
                const bool materialZero=(s.scope=="Materials"||s.liveQuantityZero)&&s.id&&s.count==0&&
                    physical;
                if((!LiveDisplayItem(s)&&!materialZero)||!live.Matches(row)||!display.DisplayLive(row)||
                    !freshnessMatches(!live.Retained(row))||
                    !allowed(s.account)||!itemMatches(row,s)||!selectedCharacters.Matches(s.account,s.character))continue;
                if(transfer){auto f=projection.flags.find(s.id);if(live.Retained(row)||!LiveQuantityKnown(s)||s.count<=0||EquippedBagObservation(s)||s.binding!=Binding::Unbound||f==projection.flags.end()||f->second.accountBound||f->second.soulbound||s.scope=="Equipment"||s.scope=="Delivery box")continue;}
                auto& group=itemGroup(row);
                group.liveLocations.push_back(&row);
                if(LiveQuantityKnown(s))group.count+=s.count;
            }
        if(showResults&&walletEligible&&!link.active)for(const auto& w:walletRows?*walletRows:projection.wallet){
            if(!allowed(w.account)||!WalletMatchesBalance(w.value,freshness!=0&&walletFresh(w),freshness,physical)||!Match(currencyName(w),w.id,tokens))continue;
            const SearchIdentity key{true,w.id};
            auto it=index.find(key);
            if(it==index.end()){index.emplace(key,groups.size());InventorySearchGroup group;group.id=w.id;group.name=currencyName(w);group.currency=true;groups.push_back(std::move(group));it=index.find(key);}
            auto& group=groups[it->second];group.count+=w.value;group.balances.push_back(&w);
        }
        if(minQuantity>0)for(auto& g:groups){
            if(g.count<minQuantity){g.count=0;g.locations.clear();g.balances.clear();g.liveLocations.clear();g.corroboratingLocations.clear();}
            if(g.shared<minQuantity){g.shared=0;g.guildLocations.clear();}
        }
        groups.erase(std::remove_if(groups.begin(),groups.end(),[](const InventorySearchGroup& g){return g.locations.empty()&&g.guildLocations.empty()&&g.balances.empty()&&g.liveLocations.empty();}),groups.end());
        std::sort(groups.begin(),groups.end(),[&](const InventorySearchGroup& a,const InventorySearchGroup& b){return InventoryNameLess(a,b);});
    return groups;
}
}
