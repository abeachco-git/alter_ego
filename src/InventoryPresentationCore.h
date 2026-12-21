#pragma once
#include "InventorySearchCore.h"
#include "InventoryPhysicalCore.h"
#include "AcquisitionGraph.h"
#include "RefreshStatusCore.h"
#include "InventorySource.h"
#include "InventoryPublicationCore.h"
#include "LiveWalletPolicy.h"
#include "CharacterOrderCore.h"
#include <string_view>

namespace AlterEgo::NativeInventory {
// Prepared indices only; all evidence and live freshness belong to the source.
using WarningInputs=std::vector<std::pair<size_t,size_t>>;
// Identical account/scope/character/captured inputs have the same live
// retained-warning policy. Preserve their exact multiplicity, not a cached
// warning string or a cached freshness verdict.
template<class RowAt>
WarningInputs PrepareWarningInputs(const std::vector<size_t>& rows,RowAt rowAt){
    using Key=std::tuple<std::string_view,std::string_view,std::string_view,int64_t>;
    std::map<Key,size_t> positions;
    WarningInputs result;
    for(auto i:rows){
        const auto& row=rowAt(i);const auto& s=row.slot;
        const auto [entry,inserted]=positions.emplace(Key{s.account,s.scope,s.character,row.captured},result.size());
        if(inserted)result.emplace_back(i,1);
        else ++result[entry->second].second;
    }
    return result;
}
template<class Warning>
std::map<std::string,size_t> SummarizePreparedWarnings(const WarningInputs& inputs,Warning warning){
    std::map<std::string,size_t> counts;
    for(const auto& [row,count]:inputs){
        const auto* reason=warning(row);
        if(reason&&*reason)counts[reason]+=count;
    }
    return counts;
}
struct PreparedBagLocations {
    uint32_t bag=0;
    std::vector<size_t> rows;
    LocationPresentationSummary summary;
    WarningInputs warningInputs;
};
struct PreparedCharacterLocations {
    std::vector<size_t> rows;
    LocationPresentationSummary summary;
    WarningInputs warningInputs;
    std::vector<PreparedBagLocations> bags;
};
template<class SlotAt>
std::vector<PreparedCharacterLocations> PrepareLocationGroups(const std::vector<size_t>& ordered,SlotAt slotAt){
    using StorageKey=std::tuple<std::string,std::string,size_t>;
    std::vector<StorageKey> keys;
    keys.reserve(ordered.size());
    for(auto i:ordered){
        const auto& slot=slotAt(i);
        keys.emplace_back(slot.account,slot.character,slot.character.empty()?i:0u);
    }
    const auto summarize=[&](const std::vector<size_t>& indices){
        std::vector<const Slot*> slots;
        slots.reserve(indices.size());
        for(auto i:indices)slots.push_back(&slotAt(i));
        return SummarizeLocations(slots);
    };
    std::vector<PreparedCharacterLocations> out;
    for(const auto& group:Acquisition::GroupPresentationSources(keys,1)){
        PreparedCharacterLocations next;
        next.rows.reserve(group.indices.size());
        for(auto i:group.indices)next.rows.push_back(ordered[i]);
        if(!next.rows.empty()){
            next.summary=summarize(next.rows);
            std::vector<std::pair<uint32_t,size_t>> bagKeys;
            bagKeys.reserve(next.rows.size());
            for(auto i:next.rows){
                const auto pos=CharacterStorageStack(slotAt(i));
                bagKeys.emplace_back(pos?pos->first:0u,pos?0u:i);
            }
            for(const auto& bag:Acquisition::GroupPresentationSources(bagKeys,1)){
                PreparedBagLocations prepared;
                prepared.bag=bag.key.first;
                prepared.rows.reserve(bag.indices.size());
                for(auto i:bag.indices)prepared.rows.push_back(next.rows[i]);
                if(prepared.rows.size()>1)prepared.summary=summarize(prepared.rows);
                next.bags.push_back(std::move(prepared));
            }
        }
        out.push_back(std::move(next));
    }
    return out;
}
// Selected detail includes reported quantities, never verified sellable stock.
// The caller owns the immutable source for the complete cache lifetime.
using SelectedItemKey=std::tuple<uint32_t,std::string,uint64_t,bool>;
struct SelectedItemProjection {
    std::vector<PreparedCharacterLocations> locations;
    std::vector<Row> liveRows; // presentation-only adapter, never a stock row
    std::set<size_t> corroborated,retainedLive;
    std::set<size_t> currentQuantity; // matched API row, but its amount is independently current
    std::map<size_t,Row> bindingOverrides;
    bool unknownQuantity=false;
    const Row& RowAt(const Projection& source,size_t i)const{
        const auto override=bindingOverrides.find(i);
        if(override!=bindingOverrides.end())return override->second;
        return i<source.rows.size()?source.rows.at(i):liveRows.at(i-source.rows.size());
    }
    bool IsLive(const Projection& source,size_t i)const{return i>=source.rows.size();}
    bool UnknownAt(const Projection& source,size_t i)const{
        return RowAt(source,i).slot.armoryQuantityUnknown||(IsLive(source,i)&&!LiveQuantityKnown(RowAt(source,i).slot));
    }
    // Configuration locations are usage evidence, not an additional stack.
    // Keep UnknownAt for true unknown ownership and quantity calculations.
    bool UsageOnlyAt(const Projection& source,size_t i)const{
        const auto& row=RowAt(source,i);
        return SelectedLegendaryEffect(row)||row.slot.armoryReference||(IsLive(source,i)&&LiveUsageOnly(row.slot));
    }
    struct LocationAmount {
        bool hasQuantity=false,unknown=false;
        int64_t quantity=0;
        size_t usageLocations=0,otherLocations=0;
    };
    LocationAmount LocationAmounts(const Projection& source,const std::vector<size_t>& rows)const{
        LocationAmount amount;
        for(auto i:rows){
            if(UsageOnlyAt(source,i)){++amount.usageLocations;continue;}
            const auto& s=RowAt(source,i).slot;
            if(s.equipmentTemplate&&corroborated.count(i))++amount.usageLocations;
            else if(!CharacterStorageStack(s))++amount.otherLocations;
            amount.hasQuantity=true;
            if(UnknownAt(source,i))amount.unknown=true;
            else amount.quantity+=RowAt(source,i).slot.count;
        }
        return amount;
    }
    int64_t personalTotal=0,observedTotal=0,sharedTotal=0;
    std::map<std::string,int64_t> guildCounts;
    std::map<std::pair<std::string,std::string>,int64_t> loadTargets;
};
template<class Allowed>
SelectedItemProjection PrepareSelectedItem(const Projection& source,
    const std::vector<size_t>& ordered,uint32_t item,const std::set<std::string>& guilds,
    bool guildEligible,Allowed allowed,const LiveItemAdmission& admission={},const InventoryDisplaySelection* selected=nullptr){
    SelectedItemProjection out;
    std::optional<InventoryDisplaySelection> local;
    if(!selected){local.emplace(source,admission);selected=&*local;}
    const auto& display=*selected;
    std::vector<size_t> rows;
    rows.reserve(ordered.size());
    for(auto idx:ordered){
        const auto& slot=source.rows[idx].slot;
        if(!allowed(slot.account)||display.Replaced(source.rows[idx]))continue;
        rows.push_back(idx);
        if(PhysicalLiveQuantity(slot))out.currentQuantity.insert(idx);
        if(QuantityIncomplete(slot))out.unknownQuantity=true;
        const auto* match=display.Corroboration(source.rows[idx]);
        if(match){
            out.corroborated.insert(idx);
            if(admission.Retained(*match))out.retainedLive.insert(idx);
            else if(PhysicalLiveQuantity(slot)||LiveQuantityKnown(match->slot))out.currentQuantity.insert(idx);
        }
        auto effective=match?BindingOverride(slot,match->slot):admission.EquipmentBindingFor(slot);
        if(effective||(match&&match->slot.equipmentReference)){
            auto row=source.rows[idx];if(effective)row.slot=std::move(*effective);
            if(match&&match->slot.equipmentReference){
                row.slot.equipmentTemplate=match->slot.equipmentTemplate;
                row.slot.equipmentTemplateActive=match->slot.equipmentTemplateActive;
                if(match->slot.stat>=0)row.slot.stat=match->slot.stat;
            }
            out.bindingOverrides.emplace(idx,std::move(row));
        }
        out.personalTotal+=slot.count;
        if(InstalledObservation(slot))out.observedTotal+=slot.count;
        if(!slot.character.empty()&&!slot.armoryReference&&!SelectedLegendaryEffect(source.rows[idx]))out.loadTargets[{slot.account,slot.character}]+=slot.count;
    }
    for(const auto& row:source.liveItems){
        const auto& slot=row.slot;
        if(slot.id!=item||!allowed(slot.account)||!admission.Matches(row)||
           !display.DisplayLive(row)||(!LiveDisplayItem(slot)&&!slot.liveQuantityZero))continue;
        Row visual;
        visual.slot=slot;visual.name=row.name;visual.rarity=row.rarity;visual.type=row.type;visual.chat=row.chat;
        visual.subtype=row.subtype;visual.armorWeight=row.armorWeight;
        rows.push_back(source.rows.size()+out.liveRows.size());
        if(admission.Retained(row))out.retainedLive.insert(rows.back());
        out.liveRows.push_back(std::move(visual));
        if(LiveQuantityKnown(slot)){
            out.personalTotal+=slot.count;
            if(!slot.character.empty())out.loadTargets[{slot.account,slot.character}]+=slot.count;
        }
    }
    for(const auto& row:out.liveRows){
        if(DisplayOwnershipUnknown(row,out.personalTotal))out.unknownQuantity=true;
    }
    // Preserve the existing caller's configured account/character order.
    // The shared location grouper joins new Live coordinates into those
    // groups; wholly new groups follow the retained groups.
    out.locations=PrepareLocationGroups(rows,[&](size_t i)->const Slot&{return out.RowAt(source,i).slot;});
    const auto rowAt=[&](size_t i)->const Row&{return out.RowAt(source,i);};
    for(auto& group:out.locations){
        if(group.rows.size()>1)group.warningInputs=PrepareWarningInputs(group.rows,rowAt);
        for(auto& bag:group.bags)if(bag.rows.size()>1)bag.warningInputs=PrepareWarningInputs(bag.rows,rowAt);
    }
    if(guildEligible)for(const auto& id:guilds){
        const auto g=source.guilds.find(id);
        if(g==source.guilds.end())continue;
        int64_t count=0;
        for(const auto& row:g->second.rows)if(row.slot.id==item)count+=row.slot.count;
        if(count){out.guildCounts.emplace(id,count);out.sharedTotal+=count;}
    }
    return out;
}
using SelectedItemCache=RefreshStatus::SampleCache<SelectedItemKey,SelectedItemProjection>;
// Filtered membership and wallet ordering for just the selected destination.
using PhysicalMatchKey=std::tuple<uint64_t,std::string,bool>;
struct PhysicalMatchProjection {
    std::set<const Row*> items;
    std::set<const LiveItemEvidence*> liveItems;
    std::vector<const WalletRow*> wallet;
};
inline PhysicalMatchProjection PreparePhysicalMatches(const Projection& source,
    const std::vector<InventorySearchGroup>& groups,const GroupPath& path,bool alphabetical,
    const std::vector<WalletRow>* walletRows=nullptr){
    PhysicalMatchProjection out;
    const bool guild=path.storage=="Guild bank";
    const bool wallet=path.storage=="Wallet";
    std::set<const WalletRow*> balances;
    const auto guildId=guild&&path.account.rfind("guild:",0)==0?path.account.substr(6):std::string{};
    for(const auto& group:groups){
        if(guild){
            if(guildId.empty())continue;
            for(const auto* row:group.guildLocations)
                if(row->slot.account==guildId)out.items.insert(row);
        }else if(wallet){
            for(const auto* row:group.balances)if(row->account==path.account)balances.insert(row);
        }else{
            for(const auto* row:group.locations)
                if(row->slot.account==path.account&&row->slot.scope==path.storage&&row->slot.character==path.character)
                    out.items.insert(row);
            for(const auto* row:group.liveLocations)
                if(row->slot.account==path.account&&row->slot.scope==path.storage&&row->slot.character==path.character)
                    out.liveItems.insert(row);
            for(const auto* row:group.corroboratingLocations)
                if(row->slot.account==path.account&&row->slot.scope==path.storage&&row->slot.character==path.character)
                    out.liveItems.insert(row);
        }
    }
    if(wallet){
        for(const auto& row:walletRows?*walletRows:source.wallet)if(balances.count(&row))out.wallet.push_back(&row);
        if(alphabetical)std::stable_sort(out.wallet.begin(),out.wallet.end(),
            [](const auto* a,const auto* b){return CurrencyAlphabeticalLess(*a,*b);});
    }
    return out;
}
using PhysicalMatchCache=RefreshStatus::SampleCache<PhysicalMatchKey,PhysicalMatchProjection>;
// Source declared first: borrowed rows/layouts retire before their owner.
struct InventoryPresentationState {
    std::shared_ptr<const NativeAccounts::InventorySource::ReadModel> source;
    InventorySearchKey prevKey;
    LiveItemAdmission liveAdmission;
    // One selected item publication for search, physical cells, detail and
    // freshness; its pointers borrow the immutable source above.
    std::optional<InventoryDisplaySelection> displaySelection;
    using ScopeObservations=std::map<NativeAccounts::InventorySource::ScopeKey,NativeAccounts::InventorySource::StorageFreshnessSummary>;
    RefreshStatus::SampleCache<int64_t,ScopeObservations> freshnessObservations;
    // One effective row per currency, borrowed by all dependent views.
    // Rebuilt on source or receipt changes, never by copying item storage.
    std::map<std::string,int64_t> walletReceipts;
    std::vector<WalletRow> walletRows;
    bool walletRowsInitialized=false,walletLiveEnabled=false;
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
    std::string layoutKey;
    bool layoutLiveComplete=false;
    std::vector<PhysicalSection> layout;
    PhysicalMatchCache matches;
    SelectedItemCache selectedItem;
    uint32_t selectedCurrency=0;
    std::string currencyAccount;
    int64_t currencyTotal=0;
    std::vector<const WalletRow*> currencyRows;
    uint64_t professionRevision=~uint64_t(0);
    std::map<CharacterOrder::Key,std::string> professions;
    int mode=-1;
    std::string accountScope;
    std::vector<NativeAccounts::InventorySource::Account> accounts;
    std::set<std::string> accessibleGuilds;
};

inline std::set<std::string> AccessibleGuilds(const NativeAccounts::InventorySource::ReadModel& source,
    const std::vector<NativeAccounts::InventorySource::Account>& accounts){
    std::set<std::string> permitted;
    for(const auto& a:accounts)
        if(NativeAccounts::InventorySource::ScopePermitted(a,"Guild access")&&!source.blockedCredentials.count(a.id))
            permitted.insert(a.id);
    return VerifiedGuildIds(source.inventory,permitted);
}
// The renderer owns exactly one qualified source plus its dependent data.
class InventoryPagePresentation {
    std::optional<InventoryPresentationState> state_;
public:
    void Reset(){state_.reset();}
    InventoryPresentationState* Current(const std::string& account){
        return state_&&state_->accountScope==account&&state_->displaySelection&&state_->walletRowsInitialized?&*state_:nullptr;
    }
    InventoryPresentationState& Get(const std::shared_ptr<const NativeAccounts::InventorySource::ReadModel>& source,
                                    int mode,const std::string& account){
        if(!state_||state_->source!=source||state_->mode!=mode||state_->accountScope!=account){
            Reset();
            state_.emplace();
            state_->source=source;
            state_->mode=mode;
            state_->accountScope=account;
            state_->accounts=NativeAccounts::InventorySource::SelectedAccounts(*source,account);
            state_->accessibleGuilds=AccessibleGuilds(*source,state_->accounts);
        }
        return *state_;
    }
};
}
