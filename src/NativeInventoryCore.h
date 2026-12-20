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
#include <array>
#include <memory>
#include <utility>
#include <string_view>
#include <charconv>
#include "SkinSearchCore.h"
#include "RefreshPolicy.h"
#include "PrivateObservationCore.h"
#include "PublicItemFields.h"
#include "ItemBindingCore.h"

namespace AlterEgo::NativeInventory {
using Binding=ItemBinding::State;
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
    // Engaged only for a selected binding-capable instance observation.
    std::optional<ItemBinding::Facts> liveBinding{};
    // Derived display only. A configuration reference is not another
    // owned physical copy, and a changed API location is historical.
    bool equipmentReference=false,priorEquipmentLocation=false,armoryReference=false;
    uint32_t equipmentTemplate=0; // one-based, display only
    bool physicalLiveSocket=false; // derived installed contribution, never loose
    bool equipmentTemplateActive=false; // active at the observation, not a gameplay lease
    bool physicalLiveEquipment=false; // derived ordinary instance, never loose
    bool physicalLiveArmory=false; // derived account unlock quantity, never loose stock
    bool armoryQuantityUnknown=false; // identified member, no qualified quantity
    bool equipmentQuantityIncomplete=false; // known contribution, unresolved additional instances
};
inline bool PhysicalLiveQuantity(const Slot& s){return s.physicalLiveSocket||s.physicalLiveEquipment||s.physicalLiveArmory;}
inline void ApplyBinding(Slot& s,const ItemBinding::Facts& f){
    s.liveBinding=f;s.binding=ItemBinding::Current(f);s.boundTo=ItemBinding::Owner(f);
}
// Coordinates corroborate stock, not persistent instance identity. Never
// borrow an older owner for an unqualified field on a binding-capable read.
inline std::optional<Slot> BindingOverride(const Slot& api,const Slot& live){
    if(!live.liveBinding||!api.id||api.id!=live.id||api.account!=live.account||
       api.scope!=live.scope||api.character!=live.character||api.position!=live.position||
       (live.count>0&&api.count!=live.count))return {};
    Slot out=api;ApplyBinding(out,*live.liveBinding);return out;
}
// The positional Live wire has no known-zero occupied item. A zero count
// with a nonzero item in this display-only projection means unavailable,
// never zero stock. Material observations retain genuine zero balances.
inline bool LivePositionScope(const Slot& s){return s.scope=="Bags"||s.scope=="Bank"||s.scope=="Shared inventory";}
inline bool QuantityIncomplete(const Slot& s){return s.equipmentQuantityIncomplete||s.armoryQuantityUnknown;}
inline bool LiveQuantityKnown(const Slot& s){return !s.armoryQuantityUnknown&&!(s.id&&s.count==0&&(LivePositionScope(s)||s.equipmentReference));}
inline bool LiveUsageOnly(const Slot& s){return s.equipmentReference;}
// Usage alone leaves ownership unestablished, but does not add unknown stock.
inline bool LiveOwnershipUnknown(const Slot& s,int64_t known){
    return !LiveQuantityKnown(s)&&(!LiveUsageOnly(s)||known==0);
}
inline bool LiveDisplayItem(const Slot& s){return s.id&&(s.count>0||!LiveQuantityKnown(s));}
// Display-only observation, not a member of the canonical physical-stock
// vector or ownership index. The runtime must still qualify its receipt.
struct LiveItemEvidence {
    Slot slot;int64_t observedUs=0;
    // Public catalogue presentation only; never instance or stock metadata.
    std::string name{},rarity{},type{},chat{},subtype{},armorWeight{};
    // Physical placement only: a semantic Live balance supersedes the item
    // quantity independently of whether an API coordinate can be identified.
    bool materialComparable=true;
    // Exact ArenaNetApi request start for equivalent evidence, independent of receipt lifetime.
    int64_t apiUs=0;
    // Immutable derived configuration publication identity, separate from
    // the original field observation stamp. Zero keeps legacy receipts.
    int64_t equipmentPublicationUs=0;
    // A positive list can be partial. Only complete collections establish absence.
    bool upgradesComplete=false,infusionsComplete=false;
    // Comparable same-coordinate quantity sidecar. Only display projections
    // materialize it, never a receipt or transaction input.
    int64_t priorCount=0,priorCountUs=0;
    // Volatile optional fields are historical coordinate evidence only.
    // Never feed an older owner into a current binding or stock decision.
    struct Details {
        ItemBinding::Facts binding;
        std::optional<uint32_t> capacity;
        std::array<int64_t,6> ages{};
    };
    std::shared_ptr<const Details> priorDetails{};
    bool browsingDetails=false;
    bool UsingHistory()const{return browsingDetails||(priorCountUs>0&&slot.count>0);}
};
// Historical bag display evidence is not an active gameplay receipt.
using BagOwner=std::pair<std::string,std::string>;
struct RetainedBagAdmission {
    int64_t login=0,extentUs=0;
    size_t extentRows=0;
    bool operator==(const RetainedBagAdmission& o)const{
        return login==o.login&&extentUs==o.extentUs&&extentRows==o.extentRows;
    }
};
struct LiveItemAdmission {
    std::string account,character;
    std::map<std::string,int64_t> receipts;
    std::map<std::string,size_t> completeRows{};
    // Exact active physical API coordinates corroborated by the current
    // admitted Live equipment template. Binding only, not stock rows.
    std::map<std::string,std::pair<uint32_t,ItemBinding::Facts>> equipmentBindings{};
    std::map<BagOwner,RetainedBagAdmission> retainedBags{};
    std::map<BagOwner,int64_t> equipmentReferences{};
    // Only the display owner adds these identity-qualified scopes. The
    // extent is independent of current completeness and may be absent.
    using HistoryKey=std::tuple<std::string,std::string,std::string>;
    std::map<HistoryKey,std::pair<int64_t,size_t>> history{};
    std::map<BagOwner,int64_t> historyLogin{};
    bool HasReceipts()const{return !history.empty()||!receipts.empty()||!retainedBags.empty()||!equipmentReferences.empty();}
    bool HasScope(const std::string& owner,const std::string& scope,const std::string& name)const{
        if(history.count({owner,scope,name}))return true;
        if(scope=="Bags"&&retainedBags.count({owner,name}))return true;
        if(scope=="Equipment"&&equipmentReferences.count({owner,name}))return true;
        return owner==account&&!owner.empty()&&(name.empty()||name==character)&&receipts.count(scope);
    }
    bool Retained(const LiveItemEvidence& e)const{
        const auto& s=e.slot;
        if(e.UsingHistory()){
            return history.count({s.account,s.scope,s.character})!=0;
        }
        if(e.observedUs>0&&history.count({s.account,s.scope,s.character})){
            const auto login=historyLogin.find({s.account,s.character});
            if(s.scope=="Bags"&&login!=historyLogin.end()&&e.observedUs/1000000<login->second)return false;
            const auto stamp=receipts.find(s.scope);
            return s.account!=account||(!s.character.empty()&&s.character!=character)||
                stamp==receipts.end()||stamp->second!=e.observedUs;
        }
        if(s.scope!="Bags"||s.character.empty())return false;
        const auto it=retainedBags.find({s.account,s.character});
        return it!=retainedBags.end()&&e.observedUs>0&&e.observedUs/1000000>=it->second.login;
    }
    std::optional<Slot> EquipmentBindingFor(const Slot& s)const{
        if(s.scope!="Equipment"||s.account!=account||s.character!=character||s.count!=1||!s.id)return {};
        const auto it=equipmentBindings.find(s.position);
        if(it==equipmentBindings.end()||it->second.first!=s.id)return {};
        auto out=s;ApplyBinding(out,it->second.second);return out;
    }
    bool Matches(const LiveItemEvidence& e)const{
        if(e.observedUs>0&&!RefreshEngine::PreferInGame(e.observedUs,e.apiUs))return false;
        const auto& s=e.slot;
        if(s.equipmentReference){
            const auto it=equipmentReferences.find({s.account,s.character});
            return s.scope=="Equipment"&&it!=equipmentReferences.end()&&it->second>0&&
                (e.equipmentPublicationUs?e.equipmentPublicationUs:e.observedUs)==it->second&&s.count==0;
        }
        if(e.UsingHistory())return Retained(e);
        const auto stamp=receipts.find(s.scope);
        const bool explicitEmpty=!s.id&&s.count==0&&(s.scope=="Bags"||s.scope=="Bank"||s.scope=="Shared inventory");
        if(!(s.id||explicitEmpty)||s.count<0)return false;
        return Retained(e)||(!account.empty()&&s.account==account&&
            (s.character.empty()||s.character==character)&&stamp!=receipts.end()&&
            stamp->second>0&&e.observedUs==stamp->second);
    }
    // Confirm that the immutable publication contains the exact current
    // committed extent. Delayed publication or missing positions invalidate
    // completeness rather than implying zero; API chronology is independent.
    bool CompleteScope(const std::vector<LiveItemEvidence>& rows,const std::string& owner,
        const std::string& scope,const std::string& name)const{
        if(owner.empty()||(scope!="Bags"&&scope!="Bank"&&scope!="Shared inventory"))return false;
        size_t expected=0;int64_t retainedExtent=0;
        const auto historical=retainedBags.find({owner,name});
        const auto display=history.find({owner,scope,name});
        if(display!=history.end()&&display->second.first>0){
            retainedExtent=display->second.first;expected=display->second.second;
        }else if(scope=="Bags"&&historical!=retainedBags.end()){
            expected=historical->second.extentRows;retainedExtent=historical->second.extentUs;
            if(!retainedExtent)return false;
        }else{
            if(owner!=account||(scope=="Bags"?name.empty()||name!=character:!name.empty()))return false;
            const auto it=completeRows.find(scope);
            if(it!=completeRows.end())expected=it->second;
        }
        if(!expected&&!retainedExtent)return false;
        size_t found=0;
        std::set<std::string> positions;
        for(const auto& row:rows){
            const auto& s=row.slot;
            if(s.account!=owner||s.scope!=scope||s.character!=name||!Matches(row))continue;
            if((retainedExtent&&(display==history.end()?row.observedUs!=retainedExtent:row.observedUs<retainedExtent))||s.position.empty()||!positions.insert(s.position).second)return false;
            ++found;
        }
        return found==expected;
    }
    // Complete quantities require complete positions AND every admitted
    // occupied position's quantity. Neither proves binding or usable stock.
    bool CompleteQuantities(const std::vector<LiveItemEvidence>& rows,const std::string& owner,
        const std::string& scope,const std::string& name)const{
        if(!CompleteScope(rows,owner,scope,name))return false;
        return std::none_of(rows.begin(),rows.end(),[&](const auto& row){
            const auto& s=row.slot;
            return s.account==owner&&s.scope==scope&&s.character==name&&Matches(row)&&!LiveQuantityKnown(s);
        });
    }
    std::optional<int64_t> RetainedBagStamp(const std::vector<LiveItemEvidence>& rows,const std::string& owner,const std::string& name)const{
        const auto it=retainedBags.find({owner,name});
        if(it==retainedBags.end()||!CompleteQuantities(rows,owner,"Bags",name))return {};
        return it->second.extentUs/1000000;
    }
    bool operator==(const LiveItemAdmission& o)const{
        return historyLogin==o.historyLogin&&history==o.history&&account==o.account&&character==o.character&&receipts==o.receipts&&completeRows==o.completeRows&&equipmentBindings==o.equipmentBindings&&retainedBags==o.retainedBags&&equipmentReferences==o.equipmentReferences;
    }
    bool operator!=(const LiveItemAdmission& o)const{return !(*this==o);}
};
struct BagContainer {
    uint32_t position=0;
    std::optional<uint32_t> item,capacity;
    std::optional<ItemBinding::Facts> liveBinding{};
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
    s.id=*bag.item;s.count=1;s.bagCapacity=bag.capacity;
    if(bag.liveBinding)ApplyBinding(s,*bag.liveBinding);
    return s;
}
// Installed observations use a reserved position namespace, never an API
// position. They share the parent scope's verification stamp but are not loose
// stock and do not establish exact ownership (legendary effects can reuse IDs).
inline constexpr std::string_view InstalledPrefix="@installed/";
inline bool InstalledObservation(const Slot& s){
    return std::string_view(s.position).substr(0,InstalledPrefix.size())==InstalledPrefix;
}
// Active legendary parents are not physical inventory rows. Preserve the
// component's parent separately without creating a second Armory item.
inline constexpr std::string_view ArmorySocketPrefix="@installed/active/";
inline Slot InstalledSlot(const Slot& parent,uint32_t id,int64_t count,std::string position){
    Slot s;s.account=parent.account;s.scope=parent.scope;s.character=parent.character;
    s.position=std::string(InstalledPrefix)+std::move(position);s.id=id;s.count=count;
    return s;
}
inline std::optional<uint32_t> PositionIndex(std::string_view value){
    if(value.empty())return std::nullopt;
    uint32_t index=0;
    const auto result=std::from_chars(value.data(),value.data()+value.size(),index);
    // Leave room for one-based display; malformed cached values stay unknown.
    if(result.ec!=std::errc{}||result.ptr!=value.data()+value.size()||
       index==std::numeric_limits<uint32_t>::max())return std::nullopt;
    return index;
}
inline std::optional<std::pair<uint32_t,uint32_t>> BagContentCoordinate(std::string_view position){
    const auto slash=position.find('/');
    if(slash==std::string_view::npos)return {};
    const auto bag=PositionIndex(position.substr(0,slash)),slot=PositionIndex(position.substr(slash+1));
    if(!bag||!slot)return {};
    return std::pair<uint32_t,uint32_t>{*bag,*slot};
}
// Storage sockets retain the coordinate of their API parent, not its ID.
// Equipment uses its own template-specific installed observation contract.
inline std::optional<std::string_view> StorageParentPosition(const Slot& s){
    if(!LivePositionScope(s)||EquippedBagObservation(s))return {};
    std::string_view position=s.position;
    if(InstalledObservation(s)){
        position.remove_prefix(InstalledPrefix.size());
        const auto separator=position.find('/');
        if(separator==std::string_view::npos)return {};
        position.remove_prefix(separator+1);
    }
    if(s.scope=="Bags"? !BagContentCoordinate(position):!PositionIndex(position))return {};
    return position;
}
inline bool BagExcludesPosition(std::string_view position,uint32_t bag,uint32_t capacity){
    const auto coord=BagContentCoordinate(position);
    return coord&&coord->first==bag&&coord->second>=capacity;
}
// One current immutable receipt selection for every inventory consumer.
// Positional supersession is independent of complete extent or usability;
// semantic material quantities are independent of physical placement.
struct LiveStockSelection {
    LiveItemAdmission admission;
    using ScopeKey=std::tuple<std::string,std::string,std::string>;
    std::set<ScopeKey> fullScopes; // positional only
    std::set<ScopeKey> quantityScopes;
    // References belong to the same immutable publication. A duplicate
    // material ID invalidates only the Live quantity; it cannot supersede
    // independently qualified API evidence.
    std::map<std::pair<std::string,uint32_t>,const LiveItemEvidence*> materials;
    using PositionKey=std::tuple<std::string,std::string,std::string,std::string>;
    std::map<PositionKey,const LiveItemEvidence*> positions;
    std::set<PositionKey> replacedParents; // identity, never quantity, contradicts a socket parent
    const LiveItemEvidence* At(const std::string& owner,const std::string& scope,const std::string& character,std::string_view position)const{
        const auto it=positions.find({owner,scope,character,std::string(position)});
        return it==positions.end()?nullptr:it->second;
    }
    const LiveItemEvidence* Position(const Slot& slot)const{
        if(InstalledObservation(slot)){
            // Only derived contributions have a selected template coordinate.
            if(slot.scope!="Equipment"||!slot.equipmentTemplate)return nullptr;
            return At(slot.account,slot.scope,slot.character,"@equipped/"+slot.position.substr(InstalledPrefix.size()));
        }
        if(!LivePositionScope(slot)&&slot.scope!="Equipment")return nullptr;
        return At(slot.account,slot.scope,slot.character,slot.position);
    }
    // Independently observed contents take precedence over inferred geometry.
    // Unknown or omitted containers/capacities do not retire any coordinates.
    bool RetiresDependency(const Slot& slot)const{
        if(!admission.HasScope(slot.account,slot.scope,slot.character)||
           (slot.scope!="Bags"&&!InstalledObservation(slot)))return false;
        const auto parent=StorageParentPosition(slot);
        if(!parent)return false;
        const auto* observed=At(slot.account,slot.scope,slot.character,*parent);
        if(InstalledObservation(slot)){
            if(observed)return !observed->slot.id||
                replacedParents.count({slot.account,slot.scope,slot.character,std::string(*parent)})!=0;
            if(Replaces(slot.account,slot.scope,slot.character))return true;
        }else if(observed&&observed->slot.id)return false;
        if(slot.scope!="Bags")return false;
        const auto coord=BagContentCoordinate(*parent);
        if(!coord)return false;
        const auto* container=At(slot.account,slot.scope,slot.character,std::string(EquippedBagPrefix)+std::to_string(coord->first));
        if(!container)return false;
        return !container->slot.id||(container->slot.bagCapacity&&
            BagExcludesPosition(*parent,coord->first,*container->slot.bagCapacity));
    }
    bool Selected(const LiveItemEvidence& row)const{
        const auto& slot=row.slot;
        return (slot.scope=="Materials"&&slot.character.empty()?Material(slot.account,slot.id):Position(slot))==&row;
    }
    template<class RetainedRows>
    static LiveStockSelection From(const std::vector<LiveItemEvidence>& rows,LiveItemAdmission admission,
        const RetainedRows& retained){
        LiveStockSelection out;
        out.admission=std::move(admission);
        if(!out.admission.HasReceipts())return out;
        const auto qualify=[&](const std::string& owner,const std::string& scope,const std::string& name){
            if(out.admission.CompleteScope(rows,owner,scope,name))out.fullScopes.emplace(owner,scope,name);
            if(out.admission.CompleteQuantities(rows,owner,scope,name))out.quantityScopes.emplace(owner,scope,name);
        };
        for(const auto* scope:{"Bank","Shared inventory","Bags"})
            qualify(out.admission.account,scope,std::string(scope)=="Bags"?out.admission.character:std::string{});
        for(const auto& [key,evidence]:out.admission.retainedBags)qualify(key.first,"Bags",key.second);
        for(const auto& entry:out.admission.history){
            const auto& [owner,scope,name]=entry.first;
            if(entry.second.first>0)qualify(owner,scope,name);
        }
        for(const auto& row:rows){
            const auto& slot=row.slot;
            if(!out.admission.Matches(row)||InstalledObservation(slot))continue;
            if((LivePositionScope(slot)||slot.equipmentReference)&&!slot.position.empty()){
                auto [it,inserted]=out.positions.emplace(std::make_tuple(slot.account,slot.scope,slot.character,slot.position),&row);
                if(!inserted)it->second=nullptr;
            }else if(slot.scope=="Materials"&&slot.character.empty()&&slot.id){
                auto [it,inserted]=out.materials.emplace(std::make_pair(slot.account,slot.id),&row);
                if(!inserted)it->second=nullptr;
            }
        }
        if(!out.positions.empty())for(const auto& row:retained){
            const auto& slot=row.slot;
            if(!slot.id||EquippedBagObservation(slot)||InstalledObservation(slot))continue;
            const auto* observed=out.Position(slot);
            if(observed&&observed->slot.id!=slot.id)
                out.replacedParents.emplace(slot.account,slot.scope,slot.character,slot.position);
        }
        return out;
    }
    bool Agrees(const Slot& slot)const{
        const auto it=positions.find({slot.account,slot.scope,slot.character,slot.position});
        return slot.count>0&&it!=positions.end()&&it->second&&
            it->second->slot.id==slot.id&&it->second->slot.count==slot.count;
    }
    std::optional<Slot> BindingFor(const Slot& slot)const{
        if(auto equipment=admission.EquipmentBindingFor(slot))return equipment;
        const auto it=positions.find({slot.account,slot.scope,slot.character,slot.position});
        return it!=positions.end()&&it->second?
            BindingOverride(slot,it->second->slot):std::nullopt;
    }
    bool Replaces(const std::string& owner,const std::string& scope,const std::string& character)const{
        return fullScopes.count({owner,scope,character})!=0;
    }
    bool Replaces(const std::string& scope,const std::string& character)const{
        return Replaces(admission.account,scope,character);
    }
    bool CompleteQuantities(const std::string& scope,const std::string& character)const{
        return quantityScopes.count({admission.account,scope,character})!=0;
    }
    bool Supersedes(const Slot& slot)const{
        if(!admission.HasScope(slot.account,slot.scope,slot.character)||slot.scope=="Equipment")return false;
        if(RetiresDependency(slot))return true;
        if(InstalledObservation(slot))return false;
        if(slot.scope=="Materials"&&slot.character.empty())return Material(slot.account,slot.id)!=nullptr;
        if(const auto* evidence=Position(slot)){
            const auto& current=evidence->slot;
            if(!current.id)return true; // explicit empty, even in a partial reply
            // An unknown quantity is not an observed zero. Retain the
            // independently retrieved quantity of a matching occupant.
            if(current.id!=slot.id)return true;
            if(!LiveQuantityKnown(current))return false;
            return current.count!=slot.count;
        }
        return Replaces(slot.account,slot.scope,slot.character);
    }
    const LiveItemEvidence* Material(uint32_t id)const{
        return Material(admission.account,id);
    }
    const LiveItemEvidence* Material(const std::string& owner,uint32_t id)const{
        const auto it=materials.find({owner,id});return it==materials.end()?nullptr:it->second;
    }
};
// Physical positions are zero-based API indices, including empty entries.
inline constexpr uint32_t BankSlotsPerTab=30;
using PhysicalPosition=std::pair<uint32_t,uint32_t>;
inline std::optional<PhysicalPosition> DecodePhysicalPosition(const Slot& s){
    const auto parent=StorageParentPosition(s);
    if(!parent)return {};
    const auto position=*parent;
    if(s.scope=="Bank"||s.scope=="Shared inventory"){
        auto index=PositionIndex(position);if(!index)return std::nullopt;
        if(s.scope=="Bank")return PhysicalPosition{*index/BankSlotsPerTab+1,*index%BankSlotsPerTab+1};
        return PhysicalPosition{0,*index+1};
    }
    if(s.scope=="Bags"){
        if(const auto coord=BagContentCoordinate(position))
            return PhysicalPosition{coord->first+1,coord->second+1};
    }
    return std::nullopt;
}
// A template number is useful only for template-specific equipment.
inline std::string TemplateLocationLabel(const Slot& s){
    if(s.scope!="Equipment"||!s.equipmentTemplate||s.priorEquipmentLocation)return {};
    const auto slash=s.position.find('/');
    if(slash==std::string::npos)return {};
    auto location=s.position.substr(slash+1);
    if(location.rfind("Template ",0)==0){
        const auto next=location.find('/');
        if(next==std::string::npos)return {};
        location=location.substr(next+1);
    }
    const auto parent=location.substr(0,location.find('/'));
    if(parent=="Pick"||parent=="Axe"||parent=="Sickle")return {};
    return "Template "+std::to_string(s.equipmentTemplate)+" / "+location;
}
inline std::string LocationLabel(const Slot& s,bool qualifyInstalled=true,bool includeBagCapacity=true){
    if(const auto location=TemplateLocationLabel(s);!location.empty())
        return s.character.empty()?location:s.character+" / "+location;
    std::string label=s.scope;
    if(!s.character.empty())label+=" / "+s.character;
    if(EquippedBagObservation(s)){
        const auto index=PositionIndex(std::string_view(s.position).substr(EquippedBagPrefix.size()));
        if(index)label+=" / Bag "+std::to_string(*index+1);
        label+=" / Equipped";if(includeBagCapacity&&s.bagCapacity)label+=" ("+std::to_string(*s.bagCapacity)+" slots)";
        return label;
    }
    if(const auto p=DecodePhysicalPosition(s)){
        if(s.scope=="Bank")label+=" / Tab "+std::to_string(p->first);
        else if(s.scope=="Bags")label+=" / Bag "+std::to_string(p->first);
        label+=" / Slot "+std::to_string(p->second);
    }
    if(s.priorEquipmentLocation){
        const auto slash=s.position.find('/');
        label+=" / Prior API location";
        if(slash!=std::string::npos)label+=" ("+s.position.substr(slash+1)+")";
        return label;
    }
    if(InstalledObservation(s))label+=qualifyInstalled?" / Installed (observed)":" / Installed";
    else if(s.scope=="Equipment"){
        const auto slash=s.position.find('/');
        if(slash!=std::string::npos){
            const auto location=s.position.substr(slash+1);
            const auto next=location.rfind("Template ",0)==0?location.find('/'):std::string::npos;
            label+=" / "+(next==std::string::npos?location:location.substr(next+1));
        }
    }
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
Binding ParseBinding(const Json& j,bool reportsBinding);
inline Access Accessibility(const Slot& s,const std::string& account,const std::string& character,
                            bool transferVerified) {
    if(EquippedBagObservation(s)||InstalledObservation(s)||account.empty()||s.account.empty()||s.binding==Binding::Unknown)return Access::Unknown;
    if(s.binding==Binding::Character) {
        if(s.account!=account)return Access::Restricted;
        if(s.boundTo.empty()||character.empty())return Access::Unknown;
        return s.boundTo==character?Access::Available:Access::Restricted;
    }
    if(s.liveBinding&&s.liveBinding->characterBound!=false)return Access::Unknown;
    if(s.scope=="Delivery box"||s.scope=="Equipment")return Access::Unknown;
    if(s.account==account)return Access::Available;
    if(s.binding==Binding::Account)return Access::Restricted;
    return transferVerified?Access::Transferable:Access::Unknown;
}
inline const char* BindingName(Binding b) {
    return ItemBinding::Name(b);
}
Slot ParseSlot(const Json& row,const std::string& account,const std::string& scope,
                     const std::string& character,const std::string& position,bool reportsBinding);
// Stored gear has its own physical stack; expose each reported socket without
// copying the parent's binding, stats or accessibility to the upgrade.
void AppendStorageSockets(std::vector<Slot>& out,const Slot& parent);
// Only positional sources report null as a physical slot observation.
inline bool PositionalSource(const std::string& scope){
    return scope=="Bank"||scope=="Shared inventory"||scope=="Bags"||scope=="Delivery box"||scope=="Guild bank";
}
std::vector<Slot> ParseArray(const Json& j,const std::string& account,const std::string& scope,
                                  const std::string& character={},const std::string& prefix={},
                                  bool reportsBinding=true);
BagSnapshot ParseBags(const Json& j,const std::string& account,const std::string& character);
// One ordinary physical equipment record may refer to several templates.
// Legendary parent references are not stock, but their sockets are evidence.
// Ordinary physical parent sockets and active legendary parent sockets are
// distinct from explicitly reported inactive Armory stacks. Real equipment
// responses contain both simultaneously, even for the same upgrade ID.
// Inactive legendary socket references, if present, lack physical identity:
// only retain a conservative excess over active sockets and standalone stock.
using SocketCounts=std::map<uint32_t,int64_t>;
void AddSocketCount(SocketCounts& counts,uint32_t id,int64_t count);
SocketCounts SocketObservations(const Slot& parent);
std::vector<Slot> ParseEquipment(const Json& j,const std::string& account,const std::string& character);
std::vector<Slot> ParseArmory(const Json& j,const std::string& account);
struct CurrencyBalance {uint32_t id=0;int64_t value=0;};
int64_t Nonnegative(const Json& j);
std::vector<CurrencyBalance> ParseWallet(const Json& j);
// Independent delivery balance evidence; absence does not assert zero.
struct DeliveryCoins {int64_t observedUs=0;std::optional<int64_t> value;};
std::optional<DeliveryCoins> ParseDeliveryCoins(const Json& raw,int64_t stamp);
struct GuildSection {std::string id;int64_t capacity=0,coins=0;};
struct GuildStock {std::vector<Slot> slots;std::vector<GuildSection> sections;};
GuildStock ParseGuild(const Json& j,const std::string& guid);
inline int64_t FreshSeconds(const std::string& scope){
    return RefreshEngine::InventorySeconds(scope);
}
inline bool Due(const std::string& scope,int64_t attempted,int64_t success,int64_t now){
    return RefreshEngine::TimedEligibility(success,attempted,now,FreshSeconds(scope)).due;
}
inline bool UsableLoose(const Slot& s,const std::string& account,const std::string& character,
                       const ItemFlags& f,bool fresh,int64_t requestedStat=-1){
    if(EquippedBagObservation(s)||InstalledObservation(s)||!fresh||account.empty()||s.account!=account)return false;
    if(s.scope!="Bank"&&s.scope!="Shared inventory"&&s.scope!="Bags"&&s.scope!="Materials")return false;
    if(requestedStat>0&&requestedStat!=s.stat)return false;
    if(s.binding==Binding::Character)return !character.empty()&&s.boundTo==character;
    // Same-account reuse needs the independently observed character
    // restriction, not an answer to the separate account-bound predicate.
    // Selling/transfer still require explicit unbound and definition policy.
    if(s.liveBinding)return s.liveBinding->characterBound==false;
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
        if(slot.scope=="Materials"&&slot.id&&slot.count==0)return; // known semantic zero, not positional unknown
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
