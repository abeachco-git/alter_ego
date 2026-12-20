#pragma once
#include "NativeInventoryCore.h"
#include "LiveDemandCadence.h"
#include "LiveInterface.h"

namespace AlterEgo::NativeInventory::LiveStorage {
// Geometry must be independently qualified for the current provider read.
// An old API array or the highest returned position cannot prove an extent.
// Canonical positions are zero-based: flat bank/shared rows use container 0;
// bag container rows use container 0 and position=bag index; bag contents
// use container=bag index and position=slot index.
enum class Domain { Bags, Bank, Shared, Materials, Armory };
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
    case Domain::Materials:return "Materials";
    case Domain::Armory:return "Legendary Armory";
    }
    return "";
}
inline bool Known(GWL_U32 v){return v.state==GWL_VALUE_KNOWN;}
inline std::optional<Admission> Qualify(Domain domain,const std::string& account,
    const std::string& character,const Extent& extent,GWL_Status status,
    const std::vector<GWL_ItemRow>& wire){
    const bool bags=domain==Domain::Bags;
    const auto scope=Scope(domain);
    if((domain==Domain::Materials||domain==Domain::Armory)||!*scope||account.empty()||(bags?character.empty():!character.empty())||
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
                if(!Known(row.item_id))continue;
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
            // The typed row independently qualifies its position. Missing
            // capacity limits extent completeness, not the item observation.
            if(!capacity)extentKnown=false;
            else if(row.position>=*capacity)return {};
            if(row.position>=GWL_MAX_ITEMS)return {};
        }else if(row.container||row.position>=extent.flatSlots)return {};
        if(row.state==GWL_SLOT_UNKNOWN)continue;
        Slot slot;slot.account=account;slot.character=character;slot.scope=scope;
        slot.position=bags?std::to_string(row.container)+"/"+std::to_string(row.position):std::to_string(row.position);
        if(row.state==GWL_SLOT_OCCUPIED){
            if(!Known(row.item_id))continue;
            if(Known(row.quantity)&&!row.quantity.value)return {};
            slot.id=row.item_id.value;
            if(Known(row.quantity))slot.count=row.quantity.value;
            // Quantity is independent of the fully observed coordinate.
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
// A qualified provider promises canonical per-row coordinates independently
// of whether its response is complete. OK additionally attests the entire
// independently verified extent, including explicit empty positions.
// PARTIAL uses the wire's bounded canonical coordinates, not a claimed
// storage extent. Capacity is required only to establish full bag coverage.
inline std::optional<Admission> QualifyReply(Domain domain,const std::string& account,
    const std::string& character,GWL_Status status,const std::vector<GWL_ItemRow>& rows){
    if((domain==Domain::Materials||domain==Domain::Armory)||!gwl_contract::successful_read(status)||rows.empty()||rows.size()>GWL_MAX_ITEMS)return {};
    const bool complete=status==GWL_OK;
    Extent extent;extent.complete=complete;
    std::vector<GWL_ItemRow> wire=rows;
    if(domain!=Domain::Bags){
        extent.flatSlots=complete?static_cast<uint32_t>(wire.size()):GWL_MAX_ITEMS;
    }else{
        size_t bagRows=0,lookupSize=0;
        for(const auto& row:wire){
            if(!gwl_contract::row(row)||row.position>=GWL_MAX_ITEMS||row.container>=GWL_MAX_ITEMS)return {};
            if(row.kind==GWL_BAG_POSITION){
                if(row.container)return {};
                ++bagRows;lookupSize=std::max(lookupSize,static_cast<size_t>(row.position)+1);
            }else lookupSize=std::max(lookupSize,static_cast<size_t>(row.container)+1);
        }
        if(complete&&(!bagRows||lookupSize!=bagRows))return {};
        // A sparse lookup in PARTIAL is not a claimed bag count.
        extent.bags.resize(complete?bagRows:lookupSize);
        size_t total=bagRows;
        std::set<uint32_t> seenBags;
        for(auto& row:wire)if(row.kind==GWL_BAG_POSITION){
            if(!seenBags.insert(row.position).second)return {};
            if(row.state==GWL_SLOT_EMPTY)extent.bags[row.position]=0;
            else if(row.state==GWL_SLOT_OCCUPIED&&Known(row.bag_capacity)&&row.bag_capacity.value){
                const auto capacity=row.bag_capacity.value;
                if(capacity>GWL_MAX_ITEMS-total)return {};
                total+=capacity;extent.bags[row.position]=capacity;
            }else if(complete)return {};
            // Canonical bag coordinates and observed item identity are independent of catalog enrichment.
        }
        if(complete&&total!=wire.size())return {};
    }
    return Qualify(domain,account,character,extent,status,wire);
}
// Reuse existing geometry and wire admission. Optional instance
// fields never control admission of an independently valid count.
inline std::optional<Admission> QualifyBoundReply(Domain domain,const std::string& account,
    const std::string& character,GWL_Status status,const std::vector<GWL_BoundItemRow>& rows,
    bool bindingAdvertised){
    if(rows.size()>GWL_MAX_ITEMS)return {};
    std::vector<GWL_ItemRow> base;
    base.reserve(rows.size());
    std::map<std::string,ItemBinding::Facts> facts;
    for(const auto& row:rows){
        if(!gwl_contract::row(row)||(!bindingAdvertised&&!gwl_contract::unknown_binding(row.binding)))return {};
        base.push_back(row.item);
        if(!bindingAdvertised||row.item.state!=GWL_SLOT_OCCUPIED||!Known(row.item.item_id)||!row.item.item_id.value)continue;
        const auto decoded=Live::DecodeBinding(row.binding);
        if(!decoded)return {};
        const auto& r=row.item;
        const auto position=r.kind==GWL_BAG_POSITION?std::string(EquippedBagPrefix)+std::to_string(r.position):
            domain==Domain::Bags?std::to_string(r.container)+"/"+std::to_string(r.position):std::to_string(r.position);
        if(!facts.emplace(position,ItemBinding::FromDecoded(*decoded)).second)return {};
    }
    auto result=QualifyReply(domain,account,character,status,base);
    if(!result)return {};
    for(auto& slot:result->values.slots)if(slot.id){
        const auto it=facts.find(slot.position);if(it!=facts.end())ApplyBinding(slot,it->second);
    }
    for(auto& bag:result->values.containers)if(bag.item){
        const auto it=facts.find(std::string(EquippedBagPrefix)+std::to_string(bag.position));
        if(it!=facts.end())bag.liveBinding=it->second;
    }
    return result;
}
inline constexpr Domain Domains[]={Domain::Bags,Domain::Bank,Domain::Shared,Domain::Materials,Domain::Armory};
inline constexpr uint64_t Capability(Domain domain){
    return domain==Domain::Bags?GWL_CAP_INVENTORY:domain==Domain::Bank?GWL_CAP_BANK:
        domain==Domain::Shared?GWL_CAP_SHARED_INVENTORY:domain==Domain::Materials?GWL_CAP_MATERIALS:domain==Domain::Armory?GWL_CAP_LEGENDARY_ARMORY:0;
}
using PublishedReceipts=std::array<LiveDemand::Receipt,std::size(Domains)>;
struct Cadences {
    LiveDemand::Cadence<RefreshEngine::LiveReadScope::Inventory> bags;
    LiveDemand::Cadence<RefreshEngine::LiveReadScope::Bank> bank;
    LiveDemand::Cadence<RefreshEngine::LiveReadScope::SharedInventory> shared;
    LiveDemand::Cadence<RefreshEngine::LiveReadScope::Materials> materials;
    LiveDemand::Cadence<RefreshEngine::LiveReadScope::Armory> armory;
    using Clock=std::chrono::steady_clock;
    PublishedReceipts Receipts()const{
        return {bags.PublishedReceipt(),bank.PublishedReceipt(),shared.PublishedReceipt(),materials.PublishedReceipt(),armory.PublishedReceipt()};
    }
    uint64_t ObserveDemand(Domain domain,const GWL_Context& context,uint64_t frame){
        switch(domain){
        case Domain::Bags:return bags.ObserveDemand(context,frame);
        case Domain::Bank:return bank.ObserveDemand(context,frame);
        case Domain::Shared:return shared.ObserveDemand(context,frame);
        case Domain::Materials:return materials.ObserveDemand(context,frame);
        case Domain::Armory:return armory.ObserveDemand(context,frame);
        }
        return 0;
    }
    bool DemandCurrent(Domain domain,const GWL_Context& context,uint64_t ticket)const{
        switch(domain){
        case Domain::Bags:return bags.DemandCurrent(context,ticket);
        case Domain::Bank:return bank.DemandCurrent(context,ticket);
        case Domain::Shared:return shared.DemandCurrent(context,ticket);
        case Domain::Materials:return materials.DemandCurrent(context,ticket);
        case Domain::Armory:return armory.DemandCurrent(context,ticket);
        }
        return false;
    }
    void RetireUnseen(uint64_t frame){
        bags.RetireUnseen(frame);bank.RetireUnseen(frame);
        shared.RetireUnseen(frame);materials.RetireUnseen(frame);armory.RetireUnseen(frame);
    }
    bool Due(Domain domain,const GWL_Context& context,bool manual,Clock::time_point now)const{
        switch(domain){
        case Domain::Bags:return bags.Due(context,manual,now);
        case Domain::Bank:return bank.Due(context,manual,now);
        case Domain::Shared:return shared.Due(context,manual,now);
        case Domain::Materials:return materials.Due(context,manual,now);
        case Domain::Armory:return armory.Due(context,manual,now);
        }
        return false;
    }
    void Accepted(Domain domain,const GWL_Context& context,int64_t stamp,Clock::time_point received,size_t completeRows=0){
        switch(domain){
        case Domain::Bags:bags.Accepted(context,stamp,received,completeRows);break;
        case Domain::Bank:bank.Accepted(context,stamp,received,completeRows);break;
        case Domain::Shared:shared.Accepted(context,stamp,received,completeRows);break;
        case Domain::Materials:materials.Accepted(context,stamp,received);break;
        case Domain::Armory:armory.Accepted(context,stamp,received);break;
        }
    }
    std::optional<int64_t> CurrentStamp(Domain domain,const GWL_Context& context,Clock::time_point now)const{
        switch(domain){
        case Domain::Bags:return bags.CurrentStamp(context,now);
        case Domain::Bank:return bank.CurrentStamp(context,now);
        case Domain::Shared:return shared.CurrentStamp(context,now);
        case Domain::Materials:return materials.CurrentStamp(context,now);
        case Domain::Armory:return armory.CurrentStamp(context,now);
        }
        return {};
    }
    size_t CurrentCompleteRows(Domain domain,const GWL_Context& context,Clock::time_point now)const{
        switch(domain){
        case Domain::Bags:return bags.CurrentCompleteRows(context,now);
        case Domain::Bank:return bank.CurrentCompleteRows(context,now);
        case Domain::Shared:return shared.CurrentCompleteRows(context,now);
        case Domain::Materials:return 0; // semantic catalogue coverage is a separate contract
        case Domain::Armory:return 0; // semantic Armory coverage is a separate contract
        }
        return 0;
    }
    bool Current(Domain domain,const GWL_Context& context,int64_t stamp,Clock::time_point now)const{
        const auto current=CurrentStamp(domain,context,now);
        return current&&*current==stamp;
    }
    void Deferred(Domain domain,const GWL_Context& context,Clock::time_point now){
        switch(domain){
        case Domain::Bags:return bags.Deferred(context,now);
        case Domain::Bank:return bank.Deferred(context,now);
        case Domain::Shared:return shared.Deferred(context,now);
        case Domain::Materials:return materials.Deferred(context,now);
        case Domain::Armory:return armory.Deferred(context,now);
        }
        
    }
    bool Demanded(Domain domain,const GWL_Context& context)const{
        switch(domain){
        case Domain::Bags:return bags.Demanded(context);
        case Domain::Bank:return bank.Demanded(context);
        case Domain::Shared:return shared.Demanded(context);
        case Domain::Materials:return materials.Demanded(context);
        case Domain::Armory:return armory.Demanded(context);
        }
        return false;
    }
    bool DemandOverdue(Domain domain,const GWL_Context& context,Clock::time_point now)const{
        switch(domain){
        case Domain::Bags:return bags.DemandOverdue(context,now);
        case Domain::Bank:return bank.DemandOverdue(context,now);
        case Domain::Shared:return shared.DemandOverdue(context,now);
        case Domain::Materials:return materials.DemandOverdue(context,now);
        case Domain::Armory:return armory.DemandOverdue(context,now);
        }
        return false;
    }
    bool Claim(Domain domain,const GWL_Context& context,bool manual,Clock::time_point now){
        switch(domain){
        case Domain::Bags:return bags.Claim(context,manual,now);
        case Domain::Bank:return bank.Claim(context,manual,now);
        case Domain::Shared:return shared.Claim(context,manual,now);
        case Domain::Materials:return materials.Claim(context,manual,now);
        case Domain::Armory:return armory.Claim(context,manual,now);
        }
        return false;
    }
};

}
