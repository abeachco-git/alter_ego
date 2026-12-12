#pragma once
#include "NativeInventoryCore.h"
#include "../include/gw2live_validation.hpp"

namespace AlterEgo::NativeInventory::LiveStorage {
// Geometry must be independently qualified for the current provider read.
// An old API array or the highest returned position cannot prove an extent.
// Canonical positions are zero-based: flat bank/shared rows use container 0;
// bag container rows use container 0 and position=bag index; bag contents
// use container=bag index and position=slot index.
enum class Domain { Bags, Bank, Shared };
struct Extent {
    uint32_t flatSlots=0;
    // nullopt: known bag position, capacity/occupancy extent unknown;
    // zero: independently qualified empty container; positive: slot extent.
    std::vector<std::optional<uint32_t>> bags;
    bool complete=false;
};
struct Admission {
    BagSnapshot values; // reuse the canonical domain representation
    bool completePositions=false; // not API completeness or usable stock
};
inline const char* Scope(Domain d){
    switch(d){
    case Domain::Bags:return "Bags";
    case Domain::Bank:return "Bank";
    case Domain::Shared:return "Shared inventory";
    }
    return "";
}
inline bool Known(GWL_U32 v){return v.state==GWL_VALUE_KNOWN;}
inline std::optional<Admission> Qualify(Domain domain,const std::string& account,
    const std::string& character,const Extent& extent,GWL_Status status,
    const std::vector<GWL_ItemRow>& wire,const std::set<uint32_t>& publicIds){
    const bool bags=domain==Domain::Bags;
    const auto scope=Scope(domain);
    if(!*scope||account.empty()||(bags?character.empty():!character.empty())||
       !gwl_contract::successful_read(status)||wire.size()>GWL_MAX_ITEMS)return {};
    if((bags&&extent.flatSlots)||(!bags&&!extent.bags.empty())||
       extent.flatSlots>GWL_MAX_ITEMS||extent.bags.size()>GWL_MAX_ITEMS)return {};
    size_t expected=bags?extent.bags.size():extent.flatSlots;
    bool extentKnown=extent.complete;
    for(const auto capacity:extent.bags){
        if(!capacity){extentKnown=false;continue;}
        if(*capacity>GWL_MAX_ITEMS-expected)return {};
        expected+=*capacity;
    }
    // A zero-row reply is not independent evidence of empty storage.
    if(!expected)extentKnown=false;
    Admission out;
    std::set<std::tuple<uint32_t,uint32_t,uint32_t>> positions;
    for(const auto& row:wire){
        if(!gwl_contract::row(row)||!positions.emplace(row.kind,row.container,row.position).second)return {};
        if(row.kind==GWL_BAG_POSITION){
            if(!bags||row.container||row.position>=extent.bags.size())return {};
            const auto capacity=extent.bags[row.position];
            if(row.state==GWL_SLOT_UNKNOWN)continue;
            BagContainer bag;bag.position=row.position;
            if(row.state==GWL_SLOT_EMPTY){
                if(capacity&&*capacity)return {};
            }else{
                if((capacity&&!*capacity)||(Known(row.quantity)&&row.quantity.value!=1)||
                   (Known(row.bag_capacity)&&(!row.bag_capacity.value||
                       row.bag_capacity.value>GWL_MAX_ITEMS||
                       (capacity&&*capacity!=row.bag_capacity.value))))return {};
                if(!Known(row.item_id)||!publicIds.count(row.item_id.value))continue;
                bag.item=row.item_id.value;
                if(Known(row.bag_capacity))bag.capacity=row.bag_capacity.value;
                if(!bag.capacity)extentKnown=false;
            }
            out.values.containers.push_back(std::move(bag));
            continue;
        }
        if(bags){
            if(row.container>=extent.bags.size())return {};
            const auto capacity=extent.bags[row.container];
            if(!capacity)continue; // no verified coordinates inside this bag
            if(row.position>=*capacity)return {};
        }else if(row.container||row.position>=extent.flatSlots)return {};
        if(row.state==GWL_SLOT_UNKNOWN)continue;
        Slot slot;slot.account=account;slot.character=character;slot.scope=scope;
        slot.position=bags?std::to_string(row.container)+"/"+std::to_string(row.position):std::to_string(row.position);
        if(row.state==GWL_SLOT_OCCUPIED){
            if(!Known(row.item_id)||!Known(row.quantity)||!publicIds.count(row.item_id.value))continue;
            slot.id=row.item_id.value;slot.count=row.quantity.value;
        }
        // No binding, stat, charge, socket or instance identity is available
        // on this wire. Do not borrow those fields from a previous occupant.
        out.values.slots.push_back(std::move(slot));
    }
    out.completePositions=status==GWL_OK&&extentKnown&&
        out.values.slots.size()+out.values.containers.size()==expected;
    std::sort(out.values.containers.begin(),out.values.containers.end(),
        [](const auto& a,const auto& b){return a.position<b.position;});
    std::sort(out.values.slots.begin(),out.values.slots.end(),LocationLess);
    return out;
}
}
