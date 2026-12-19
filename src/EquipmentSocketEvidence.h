#pragma once
#include <algorithm>
#include <cstddef>
#include <optional>
#include "CharacterBuildTypes.h"
// Source-independent exact socket coverage. A retained positive vector is
// useful evidence but cannot prove absence of any additional component.
namespace AlterEgo::SocketEvidence {
template<class Positions> size_t UnusedPositions(const Positions& positions,std::optional<size_t> capacity,size_t installed,bool complete){
    using State=SocketPositionState;
    size_t unused=0,possible=0;bool exact=true;
    for(const auto& p:positions){
        if(p.state==State::Unused)++unused;
        if(p.state!=State::Inapplicable)++possible;
        if(p.state==State::Unknown||p.state==State::ApplicableUnknown)exact=false;
    }
    // Positional evidence survives partial collections. Definition capacity
    // can supplement only a complete list and a compatible physical bound.
    if(exact||!complete||!capacity||*capacity>possible||installed>*capacity)return unused;
    return std::max(unused,*capacity-installed);
}

// ArenaNet's retrieved installed-ID lists are the historical application
// contract. A verified retrieved body can report zero installed IDs even
// when the physical item has sockets. Partial Live receipts must not use
// this rule. Actual nonpositive IDs in a list remain invalid.
template<class Values> bool ValidInstalledIds(const Values& ids){
    return std::all_of(ids.begin(),ids.end(),[](auto id){return id>0;});
}
template<class Values> bool RetrievedListKnown(const Values& ids,bool retrievedBody){
    return retrievedBody&&ValidInstalledIds(ids);
}
// A separately verified capacity can prove a collection complete when
// every position is occupied. Zero capacity proves only an empty vector.
// This is not a rule that a missing optional source array means empty.
template<class Values> bool CompleteAtCapacity(const Values& values,std::optional<std::size_t> capacity){
    return capacity&&values.size()==*capacity&&
        std::all_of(values.begin(),values.end(),[](auto id){return id>0;});
}
template<class Item> bool UpgradesComplete(const Item& item,std::optional<std::size_t> capacity=std::nullopt){
    return item.explicitly_empty||item.upgrades_observed||CompleteAtCapacity(item.upgrades,capacity);
}
template<class Item> bool InfusionsComplete(const Item& item,bool verifiedZeroCapacity=false){
    return item.explicitly_empty||item.infusions_observed||
        (verifiedZeroCapacity&&item.infusions.empty());
}
template<class Item> bool InfusionsComplete(const Item& item,std::optional<std::size_t> capacity){
    return InfusionsComplete(item)||CompleteAtCapacity(item.infusions,capacity);
}
}
