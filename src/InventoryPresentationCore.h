#pragma once
#include "InventorySearchCore.h"
#include "InventoryPhysicalCore.h"
#include "AcquisitionGraph.h"
#include "RefreshStatusCore.h"

namespace AlterEgo::NativeInventory {
// Prepared indices only; all evidence and live freshness belong to the source.
struct PreparedBagLocations {
    uint32_t bag=0;
    std::vector<size_t> rows;
    LocationPresentationSummary summary;
};
struct PreparedCharacterLocations {
    std::vector<size_t> rows;
    LocationPresentationSummary summary;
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
        if(next.rows.size()>1){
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
    int64_t personalTotal=0,observedTotal=0,sharedTotal=0;
    std::map<std::string,int64_t> guildCounts;
    std::map<std::pair<std::string,std::string>,int64_t> loadTargets;
};
template<class Allowed>
SelectedItemProjection PrepareSelectedItem(const Projection& source,
    const std::vector<size_t>& ordered,uint32_t item,const std::set<std::string>& guilds,
    bool guildEligible,Allowed allowed){
    SelectedItemProjection out;
    std::vector<size_t> rows;
    rows.reserve(ordered.size());
    for(auto idx:ordered){
        const auto& slot=source.rows[idx].slot;
        if(!allowed(slot.account))continue;
        rows.push_back(idx);
        out.personalTotal+=slot.count;
        if(InstalledObservation(slot))out.observedTotal+=slot.count;
        if(!slot.character.empty())out.loadTargets[{slot.account,slot.character}]+=slot.count;
    }
    out.locations=PrepareLocationGroups(rows,[&](size_t i)->const Slot&{return source.rows[i].slot;});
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
    std::vector<const WalletRow*> wallet;
};
inline PhysicalMatchProjection PreparePhysicalMatches(const Projection& source,
    const std::vector<InventorySearchGroup>& groups,const GroupPath& path,bool alphabetical){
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
        }
    }
    if(wallet){
        for(const auto& row:source.wallet)if(balances.count(&row))out.wallet.push_back(&row);
        if(alphabetical)std::stable_sort(out.wallet.begin(),out.wallet.end(),
            [](const auto* a,const auto* b){return CurrencyAlphabeticalLess(*a,*b);});
    }
    return out;
}
using PhysicalMatchCache=RefreshStatus::SampleCache<PhysicalMatchKey,PhysicalMatchProjection>;
}
