#pragma once
#include "InventorySearchCore.h"
#include "InventoryPhysicalCore.h"
#include "AcquisitionGraph.h"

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
// Filtered membership and wallet ordering for just the selected destination.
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
}
