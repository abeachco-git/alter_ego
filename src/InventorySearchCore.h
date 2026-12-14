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
    bool Matches(bool show,bool phys,const std::string& acct,const std::vector<std::string>& words,
        const std::string& storage,const std::set<std::string>& bindings,const std::set<std::string>& rarities,
        const std::set<std::string>& types,const CharacterFilter& selected,int fresh,int quantity,int transferable,
        int64_t bucket,const Search::CatalogLink& catalogLink={},const CatalogEquipment::Filters& facets={})const{
        if(link!=catalogLink||!(equipment==facets))return false;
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
// Display reconciliation is independent of spendable/sellable stock.
// Exact current coordinates replace stale occupants; material balances
// replace only comparable semantic rows. Keep matching API rows for their
// independent instance metadata, including an API quantity when Live has
// only the same occupant's identity. Never sum two views of one coordinate.
class InventoryDisplaySelection {
    using Coordinate=std::tuple<std::string,std::string,std::string,std::string>;
    std::map<Coordinate,const LiveItemEvidence*> positions;
    std::map<std::pair<std::string,uint32_t>,const LiveItemEvidence*> materials;
    std::set<std::pair<std::string,std::string>> complete;
    std::set<const LiveItemEvidence*> paired;
    std::map<const Row*,const LiveItemEvidence*> corroborated;
    std::set<const Row*> replaced;
    static Coordinate Key(const Slot& s){return {s.account,s.scope,s.character,s.position};}
public:
    InventoryDisplaySelection(const Projection& p,const LiveItemAdmission& admission){
        if(admission.receipts.empty())return;
        for(const auto& row:p.liveItems){
            const auto& s=row.slot;
            if(!admission.Matches(row))continue;
            if(LivePositionScope(s)&&!s.position.empty()&&!InstalledObservation(s)){
                auto [it,inserted]=positions.emplace(Key(s),&row);
                if(!inserted)it->second=nullptr;
            }else if(s.scope=="Materials"&&row.materialComparable){
                auto [it,inserted]=materials.emplace(std::make_pair(s.account,s.id),&row);
                if(!inserted)it->second=nullptr;
            }
        }
        for(const auto* scope:{"Bags","Bank","Shared inventory"}){
            const std::string name=std::string(scope)=="Bags"?admission.character:std::string{};
            if(admission.CompleteScope(p.liveItems,admission.account,scope,name))
                complete.emplace(scope,name);
        }
        for(const auto& row:p.rows){
            const auto& s=row.slot;
            if(s.account!=admission.account||InstalledObservation(s))continue;
            const LiveItemEvidence* match=nullptr;
            if(s.scope=="Materials"){
                const auto it=materials.find({s.account,s.id});
                if(it!=materials.end())match=it->second;
            }else if(LivePositionScope(s)){
                const auto it=positions.find(Key(s));
                if(it!=positions.end())match=it->second;
            }
            if(match&&match->slot.id==s.id&&
               (match->slot.count==s.count||!LiveQuantityKnown(match->slot))){
                paired.insert(match); // retain exactly matching API row and metadata
                corroborated.emplace(&row,match);
            }else if(match||complete.count({s.scope,s.character}))
                replaced.insert(&row);
        }
    }
    bool Replaced(const Row& row)const{return replaced.count(&row)!=0;}
    const LiveItemEvidence* Corroboration(const Row& row)const{
        const auto it=corroborated.find(&row);
        return it==corroborated.end()?nullptr:it->second;
    }
    bool DisplayLive(const LiveItemEvidence& row)const{
        const auto& s=row.slot;
        if(paired.count(&row))return false;
        if(s.scope=="Materials"){
            const auto it=materials.find({s.account,s.id});
            return it!=materials.end()&&it->second==&row;
        }
        const auto it=positions.find(Key(s));
        return it!=positions.end()&&it->second==&row;
    }
};
template<class Match>
bool HasLiveItemLocation(const InventorySearchGroup& group,Match match){
    return std::any_of(group.liveLocations.begin(),group.liveLocations.end(),
        [&](const auto* row){return match(row->slot);});
}
template<class Match>
bool HasUnknownItemQuantity(const InventorySearchGroup& group,Match match){
    return HasLiveItemLocation(group,[&](const Slot& s){return match(s)&&!LiveQuantityKnown(s);});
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
    bool transfer,bool showResults,bool physical,Allowed allowed,ItemFresh itemFresh,GuildFreshFn guildFresh,WalletFresh walletFresh,const Search::CatalogLink& link={},const CatalogEquipment::Filters& equipment={},const LiveItemAdmission& live={},const std::vector<WalletRow>* walletRows=nullptr){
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
        const InventoryDisplaySelection display(projection,live);
        if(showResults)for(const auto& row:projection.rows){
            if(!transfer&&display.Replaced(row))continue;
            const auto* agreement=display.Corroboration(row);
            auto override=agreement?BindingOverride(row.slot,agreement->slot):live.EquipmentBindingFor(row.slot);
            const auto& s=override?*override:row.slot;
            if(!allowed(s.account)||!itemMatches(row,s))continue;
            if(!selectedCharacters.Matches(s.account,s.character))continue;
            const bool fresh=(freshness!=0||transfer)&&itemFresh(row);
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
        if(showResults&&!transfer&&freshness!=2&&!live.receipts.empty())
            for(const auto& row:projection.liveItems){
                const auto& s=row.slot;
                // Explicit semantic material zero remains inspectable in the
                // physical view. Do not enumerate zero balances as held items.
                const bool materialZero=s.scope=="Materials"&&s.id&&s.count==0&&
                    physical;
                if((!LiveDisplayItem(s)&&!materialZero)||!live.Matches(row)||!display.DisplayLive(row)||
                    !allowed(s.account)||!itemMatches(row,s)||!selectedCharacters.Matches(s.account,s.character))continue;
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
