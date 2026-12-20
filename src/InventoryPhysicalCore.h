#pragma once
#include "NativeInventoryStore.h"
#include "InventoryGroupCore.h"
#include <iterator>
namespace AlterEgo::NativeInventory {
// A character equipment grid groups definitions, not template references.
// The reconciled physical quantities and all displayed Live locations remain
// independent. Neither a group nor a reference adds an owned copy.
struct EquipmentGridEvidence {
    std::vector<const Row*> retrieved{};
    std::vector<const LiveItemEvidence*> observed{};
    std::optional<int64_t> armoryOwned{};
    bool SelectedEffect()const{
        return std::any_of(retrieved.begin(),retrieved.end(),[](const auto* row){return SelectedLegendaryEffect(*row);})||
            std::any_of(observed.begin(),observed.end(),[](const auto* row){return SelectedLegendaryEffect(*row);});
    }
    bool HasApiQuantity()const{
        return std::any_of(retrieved.begin(),retrieved.end(),[](const Row* r){return !PhysicalLiveQuantity(r->slot)&&!r->slot.armoryReference&&!SelectedLegendaryEffect(*r);});
    }
    bool IncompleteQuantity()const{
        return std::any_of(retrieved.begin(),retrieved.end(),[](const Row* r){return r->slot.equipmentQuantityIncomplete;});
    }
    const char* QuantitySource(bool location=false)const{
        const bool api=HasApiQuantity();
        const bool live=std::any_of(retrieved.begin(),retrieved.end(),[](const Row* r){return PhysicalLiveQuantity(r->slot);});
        if(location)return live?(api?"Live location; Live + API quantity":"Live"):"Live location; API quantity";
        return live?(api?"Live + API":"Live"):"API";
    }
    std::optional<int64_t> RetrievedQuantity()const{
        if(SelectedEffect())return int64_t{0};
        if(retrieved.empty())return {};
        int64_t count=0;bool physical=false;
        for(const auto* row:retrieved){
            if(row->slot.armoryReference)continue;
            physical=true;
            if(row->slot.count<0||row->slot.count>std::numeric_limits<int64_t>::max()-count)return {};
            count+=row->slot.count;
        }
        return physical?std::optional<int64_t>(count):std::nullopt;
    }
};
inline bool EquipmentSocketReference(const Slot& s){
    return s.equipmentReference&&
        (s.position.find("/Installed upgrade ")!=std::string::npos||
         s.position.find("/Installed infusion ")!=std::string::npos);
}
// References into the immutable qualified projection, never additional stock.
// nullptr denotes missing evidence; a Row with id==0 is a reported empty slot.
struct PhysicalSection {
    std::string key,label;
    std::vector<const Row*> cells;
    std::optional<uint32_t> capacity;
    // Positive or explicit zero current observations at independently known
    // positions. The API pointer is retained separately, never used as the
    // Live occupant's instance metadata.
    std::map<size_t,const LiveItemEvidence*> liveCells{};
    std::map<size_t,EquipmentGridEvidence> equipmentCells{};
    const EquipmentGridEvidence* EquipmentAt(size_t index)const{
        const auto it=equipmentCells.find(index);return it==equipmentCells.end()?nullptr:&it->second;
    }
    const LiveItemEvidence* LiveAt(size_t index)const{
        const auto it=liveCells.find(index);return it==liveCells.end()?nullptr:it->second;
    }
    uint32_t ItemAt(size_t index)const{
        if(const auto* live=LiveAt(index))return live->slot.id;
        return index<cells.size()&&cells[index]?cells[index]->slot.id:0;
    }
};
// One display quantity feeds both the cell overlay and hover. Material
// zero is a real balance; a positional Live item can lack a quantity.
inline std::optional<int64_t> PhysicalItemQuantity(const Row* api,const LiveItemEvidence* live){
    if((live&&SelectedLegendaryEffect(*live))||(!live&&api&&SelectedLegendaryEffect(*api)))return int64_t{0};
    if(!live)return api&&!api->slot.armoryQuantityUnknown?std::optional<int64_t>(api->slot.count):std::nullopt;
    const auto& slot=live->slot;
    if(LiveQuantityKnown(slot))return slot.count;
    if(api&&api->slot.id==slot.id&&!api->slot.armoryQuantityUnknown)return api->slot.count;
    return std::nullopt;
}
inline std::string PhysicalQuantityBadge(const std::string& scope,std::optional<int64_t> count){
    if(!count)return "?";
    // Material storage is a catalogue of balances, including zero and one.
    // Ordinary bag/bank grids retain the compact singleton convention.
    return scope!="Materials"&&*count==1?std::string{}:std::to_string(*count);
}
inline std::string PhysicalQuantityTooltip(std::optional<int64_t> count){
    return count?"Quantity: "+std::to_string(*count):"Quantity: not reported";
}
// Equipment is an inventory overview, not another equipment-template
// editor. Present one tile per item definition and role. In particular a
// Legendary Armory item used by many templates is one catalogue entry,
// and an installed component must not appear in both equipment sections.
inline std::vector<PhysicalSection> ReconciledEquipmentGrid(const Projection& p,
    const GroupPath& path,const LiveStockSelection& selection){
    using Key=std::pair<bool,uint32_t>;
    std::map<Key,EquipmentGridEvidence> items;
    std::map<uint32_t,int64_t> armory;
    std::vector<const LiveItemEvidence*> empty;
    const auto belongs=[&](const Slot& s){return s.account==path.account&&
        s.scope=="Equipment"&&s.character==path.character;};
    for(const auto& row:p.rows){
        const auto& s=row.slot;
        if(s.account==path.account&&s.scope=="Legendary Armory"&&s.id&&s.count>0)
            armory.emplace(s.id,s.count);
        if(belongs(s)&&s.id&&!selection.Supersedes(s))
            items[{InstalledObservation(s),s.id}].retrieved.push_back(&row);
    }
    for(const auto& row:p.liveItems){
        const auto& s=row.slot;
        if(!belongs(s)||!selection.Selected(row))continue;
        if(!s.id){empty.push_back(&row);continue;}
        items[{EquipmentSocketReference(s),s.id}].observed.push_back(&row);
    }
    std::vector<PhysicalSection> sections;
    std::map<std::string,size_t> indices;
    const auto section=[&](const std::string& key,const std::string& label)->PhysicalSection&{
        const auto [it,inserted]=indices.emplace(key,sections.size());
        if(inserted)sections.push_back({key,label,{},{}});
        return sections[it->second];
    };
    for(auto& [key,evidence]:items){
        const auto [installed,id]=key;
        const Row* api=evidence.retrieved.empty()?nullptr:evidence.retrieved.front();
        const LiveItemEvidence* live=evidence.observed.empty()?nullptr:evidence.observed.front();
        // Prefer the directly corroborated coordinate when one exists.
        for(const auto* row:evidence.retrieved){
            const auto* match=selection.Position(row->slot);
            if(match&&match->slot.id==id){api=row;live=match;break;}
        }
        if(!installed){
            const auto found=armory.find(id);
            if(found!=armory.end())evidence.armoryOwned=found->second;
        }
        const auto type=live&&!live->type.empty()?live->type:api&&!api->type.empty()?api->type:"Unknown type";
        // An independently contradicted API location is history, not an
        // ordinary equipped tile. Keep an unresolved physical observation
        // visible separately when the remaining template extent is partial.
        const bool priorOnly=!live&&!evidence.retrieved.empty()&&std::all_of(
            evidence.retrieved.begin(),evidence.retrieved.end(),[](const Row* row){return row->slot.priorEquipmentLocation;});
        auto& part=priorOnly?section("prior-equipment","Prior API equipment locations"):
            installed?section("installed","Installed observations"):section(type,type);
        const auto index=part.cells.size();part.cells.push_back(api);
        if(live)part.liveCells.emplace(index,live);
        part.equipmentCells.emplace(index,std::move(evidence));
    }
    // Valid empty positions remain distinct from a missing observation.
    if(!empty.empty()){
        auto& part=section("empty-equipment","Empty equipment slots");
        for(const auto* row:empty){const auto index=part.cells.size();
            part.cells.push_back(nullptr);part.liveCells.emplace(index,row);}
    }
    return sections;
}
inline constexpr uint32_t MaxPhysicalSpan=100000;
inline std::vector<PhysicalSection> PhysicalSections(const Projection& p,const GroupPath& path,
    bool combineBags=false,bool combineBank=false,const LiveItemAdmission& admission={},const LiveStockSelection* selected=nullptr){
    std::vector<PhysicalSection> sections;
    std::vector<const Row*> unplaced,rows,installed,containers;
    std::vector<const LiveItemEvidence*> liveRows,liveContainers;
    std::optional<LiveStockSelection> local;
    if(!selected){local.emplace(LiveStockSelection::From(p.liveItems,admission,p.rows));selected=&*local;}
    const auto& selection=*selected;
    if(path.storage=="Equipment"&&admission.equipmentReferences.count({path.account,path.character}))
        return ReconciledEquipmentGrid(p,path,selection);
    std::map<uint32_t,size_t> materialPlacements;
    if(path.storage=="Materials"){
        const auto count=[&](const std::vector<Row>& source){for(const auto& row:source){const auto& s=row.slot;
            if(s.account==path.account&&s.scope==path.storage&&s.character==path.character&&s.id)++materialPlacements[s.id];}};
        count(p.rows);count(p.nonStock);
    }
    const auto materialPlaced=[&](const LiveItemEvidence& row){
        const auto it=materialPlacements.find(row.slot.id);
        return row.materialComparable&&it!=materialPlacements.end()&&it->second==1;
    };
    if(admission.HasReceipts())for(const auto& row:p.liveItems){
        const auto& s=row.slot;
        if(!selection.Selected(row)||s.account!=path.account||s.scope!=path.storage||s.character!=path.character)continue;
        if(EquippedBagObservation(s))liveContainers.push_back(&row);
        else liveRows.push_back(&row);
    }
    const bool complete=selection.Replaces(path.account,path.storage,path.character);
    // Preserve independently retrieved quantity for a matching unknown-count
    // occupant without allowing API rows to extend complete Live geometry.
    std::map<std::string,const Row*> quantityFallback;
    if(complete){
        const auto collect=[&](const std::vector<Row>& source){
            for(const auto& row:source){
                const auto& s=row.slot;
                if(s.account!=path.account||s.character!=path.character||s.scope!=path.storage||
                   !s.id||s.count<=0||InstalledObservation(s)||EquippedBagObservation(s))continue;
                auto [it,inserted]=quantityFallback.emplace(s.position,&row);
                if(!inserted)it->second=nullptr;
            }
        };
        collect(p.rows);collect(p.nonStock);
    }
    std::map<std::string,size_t> byKey;
    const auto section=[&](const std::string& key,const std::string& label,
                           std::optional<uint32_t> capacity=std::nullopt)->PhysicalSection&{
        auto [it,inserted]=byKey.emplace(key,sections.size());
        if(inserted)sections.push_back({key,label,{},capacity});
        return sections[it->second];
    };
    const auto place=[&](PhysicalSection& dest,uint32_t ordinal,const Row* row){
        if(ordinal>=MaxPhysicalSpan||(dest.capacity&&ordinal>=*dest.capacity)){unplaced.push_back(row);return;}
        if(dest.cells.size()<=ordinal)dest.cells.resize(static_cast<size_t>(ordinal)+1,nullptr);
        if(dest.cells[ordinal]){unplaced.push_back(row);return;}
        dest.cells[ordinal]=row;
    };
    const auto append=[&](const std::vector<Row>& source){
        for(const auto& row:source){
            const auto& s=row.slot;
            if(s.account!=path.account||s.character!=path.character||s.scope!=path.storage)continue;
            if(path.storage=="Materials"){
                const auto* material=selection.Material(path.account,s.id);
                if(material&&!materialPlaced(*material))continue; // superseded quantity, no unique physical placement
            }
            if(selection.RetiresDependency(s))continue;
            if(InstalledObservation(s))installed.push_back(&row);
            else if(complete)continue; // complete current positions supersede retained geometry
            else if(EquippedBagObservation(s))containers.push_back(&row);
            else rows.push_back(&row);
        }
    };
    const bool guild=path.storage=="Guild bank";
    if(guild){
        if(path.account.rfind("guild:",0)!=0)return {};
        const auto it=p.guilds.find(path.account.substr(6));
        if(it==p.guilds.end())return {};
        for(const auto& g:it->second.sections){
            const auto cap=g.capacity>=0&&g.capacity<=MaxPhysicalSpan?std::optional<uint32_t>(static_cast<uint32_t>(g.capacity)):std::nullopt;
            section(g.id,"Section "+g.id,cap);
        }
        for(const auto& row:it->second.rows)rows.push_back(&row);
        for(const auto& row:it->second.nonStock)rows.push_back(&row);
    }else{append(p.rows);append(p.nonStock);}
    if(path.storage=="Bags"&&!complete){
        for(const auto& bag:p.bags)if(bag.account==path.account&&bag.character==path.character){
            auto title="Bag "+std::to_string(bag.container.position+1);
            if(!bag.container.item)title+=" (not equipped)";
            section(std::to_string(bag.container.position),title,bag.container.capacity);
        }
    }
    // A current independently qualified container may replace retained API
    // geometry for this display. Contradicted dependent API coordinates are
    // retired from current presentation, not moved to unplaced observations.
    if(path.storage=="Bags")for(const auto* row:liveContainers){
        const auto& s=row->slot;
        const auto bag=PositionIndex(std::string_view(s.position).substr(EquippedBagPrefix.size()));
        if(!bag)continue;
        auto& part=section(std::to_string(*bag),"Bag "+std::to_string(*bag+1));
        part.label="Bag "+std::to_string(*bag+1)+(s.id?"":" (not equipped)");
        part.capacity=s.id?s.bagCapacity:std::optional<uint32_t>(0);
    }
    // Numeric source order where reported, before categorization.
    std::stable_sort(rows.begin(),rows.end(),[](const Row* a,const Row* b){
        const auto pa=PositionIndex(a->slot.position),pb=PositionIndex(b->slot.position);
        if(pa.has_value()!=pb.has_value())return pa.has_value();
        if(pa&&pb)return *pa<*pb;
        return LocationLess(a->slot,b->slot);
    });
    for(const auto* row:rows){
        const auto& s=row->slot;
        if(path.storage=="Bags"){
            const auto pos=DecodePhysicalPosition(s);
            if(!pos){unplaced.push_back(row);continue;}
            const auto it=byKey.find(std::to_string(pos->first-1));
            if(it==byKey.end()){unplaced.push_back(row);continue;}
            auto& part=sections[it->second];
            // An independently observed occupied position can establish its
            // own coordinate even when the container's geometry disagrees.
            if(const auto* current=selection.Position(s);current&&current->slot.id&&
               part.capacity&&pos->second>*part.capacity)part.capacity.reset();
            place(part,pos->second-1,row);
        }else if(path.storage=="Bank"||path.storage=="Shared inventory"){
            const auto pos=DecodePhysicalPosition(s);const auto raw=PositionIndex(s.position);
            if(!pos||!raw){unplaced.push_back(row);continue;}
            if(path.storage=="Bank"&&!combineBank)
                place(section(std::to_string(pos->first),"Bank tab "+std::to_string(pos->first)),pos->second-1,row);
            else place(section("slots",path.storage=="Bank"?"Bank":"Shared Inventory"),*raw,row);
        }else if(guild){
            const auto slash=s.position.find('/');
            if(slash==std::string::npos){unplaced.push_back(row);continue;}
            const auto it=byKey.find(s.position.substr(0,slash));
            const auto pos=PositionIndex(std::string_view(s.position).substr(slash+1));
            if(it==byKey.end()||!pos){unplaced.push_back(row);continue;}
            place(sections[it->second],*pos,row);
        }else if(path.storage=="Materials"){
            const auto id=row->materialCategory;
            const auto key=id?"material:"+std::to_string(*id):"material:unknown";
            const auto definition=id?p.materialCategories.find(*id):p.materialCategories.end();
            const auto label=definition!=p.materialCategories.end()&&!definition->second.name.empty()?definition->second.name:
                id?"Material category "+std::to_string(*id):"Unreported category";
            section(key,label).cells.push_back(row);
        }else if(path.storage=="Equipment"&&s.priorEquipmentLocation){
            section("prior-equipment","Prior API equipment locations").cells.push_back(row);
        }else if(path.storage=="Legendary Armory"||path.storage=="Equipment"){
            const auto type=row->type.empty()?"Unknown type":row->type;
            section(type,type).cells.push_back(row);
        }else section("reported","Reported order").cells.push_back(row);
    }
    // Current occupied or explicitly empty observations use their own coordinates.
    // Do not infer a complete extent from a highest occupied slot.
    const auto placeLive=[&](PhysicalSection& part,uint32_t ordinal,const LiveItemEvidence* row){
        if(ordinal>=MaxPhysicalSpan)return;
        if(part.capacity&&ordinal>=*part.capacity)part.capacity.reset(); // retained geometry is no longer reliable
        if(part.cells.size()<=ordinal)part.cells.resize(static_cast<size_t>(ordinal)+1,nullptr);
        part.liveCells.emplace(ordinal,row);
        if(complete&&!LiveQuantityKnown(row->slot)){
            const auto it=quantityFallback.find(row->slot.position);
            if(it!=quantityFallback.end()&&it->second&&it->second->slot.id==row->slot.id)
                part.cells[ordinal]=it->second;
        }
    };
    for(const auto* row:liveRows){
        const auto& s=row->slot;
        if(path.storage=="Bags"){
            const auto pos=DecodePhysicalPosition(s);if(!pos)continue;
            const auto bag=pos->first-1;
            placeLive(section(std::to_string(bag),"Bag "+std::to_string(bag+1)),pos->second-1,row);
        }else if(path.storage=="Equipment"){
            bool paired=false;
            for(auto& part:sections){
                const auto found=std::find_if(part.cells.begin(),part.cells.end(),[&](const Row* api){
                    return api&&api->slot.position==s.position&&api->slot.id==s.id&&!api->slot.priorEquipmentLocation;
                });
                if(found!=part.cells.end()){
                    part.liveCells.emplace(static_cast<size_t>(found-part.cells.begin()),row);
                    paired=true;break;
                }
            }
            if(!paired){
                auto& part=section("live-equipment","Equipped observations (Live)");
                const auto index=part.cells.size();part.cells.push_back(nullptr);part.liveCells.emplace(index,row);
            }
        }else if(path.storage=="Bank"||path.storage=="Shared inventory"){
            const auto pos=DecodePhysicalPosition(s);const auto raw=PositionIndex(s.position);
            if(!pos||!raw)continue;
            if(path.storage=="Bank"&&!combineBank)
                placeLive(section(std::to_string(pos->first),"Bank tab "+std::to_string(pos->first)),pos->second-1,row);
            else placeLive(section("slots",path.storage=="Bank"?"Bank":"Shared Inventory"),*raw,row);
        }
    }
    // Only explicit capacity or reported ordinal establishes a cell. Holes
    // are unknown, not fabricated empty slots. Bound malformed extents.
    for(auto& part:sections)if(part.capacity&&*part.capacity<=MaxPhysicalSpan&&part.cells.size()<*part.capacity)
        part.cells.resize(*part.capacity,nullptr);
    if(path.storage=="Bags"&&combineBags){
        PhysicalSection combined{"combined","Combined bags",{},{}};
        for(const auto& part:sections){
            const auto offset=combined.cells.size();
            combined.cells.insert(combined.cells.end(),part.cells.begin(),part.cells.end());
            for(const auto& [index,row]:part.liveCells)combined.liveCells.emplace(offset+index,row);
        }
        sections.clear();sections.push_back(std::move(combined));
    }
    if(path.storage=="Materials"){
        const auto categoryFor=[&](const PhysicalSection& part)->const MaterialCategoryPresentation*{
            if(part.cells.empty()||!part.cells.front()->materialCategory)return nullptr;
            const auto it=p.materialCategories.find(*part.cells.front()->materialCategory);
            return it==p.materialCategories.end()?nullptr:&it->second;
        };
        for(auto& part:sections)if(const auto* category=categoryFor(part)){
            std::stable_sort(part.cells.begin(),part.cells.end(),[&](const Row* a,const Row* b){
                const auto ia=category->itemOrder.find(a->slot.id),ib=category->itemOrder.find(b->slot.id);
                if((ia!=category->itemOrder.end())!=(ib!=category->itemOrder.end()))return ia!=category->itemOrder.end();
                return ia!=category->itemOrder.end()&&ia->second<ib->second;
            });
        }
        std::stable_sort(sections.begin(),sections.end(),[&](const auto& a,const auto& b){
            const auto* ca=categoryFor(a);const auto* cb=categoryFor(b);
            const auto oa=ca?ca->order:std::nullopt,ob=cb?cb->order:std::nullopt;
            if(oa.has_value()!=ob.has_value())return oa.has_value();
            return oa&&ob&&*oa<*ob;
        });
    }
    // Live material identity is semantic, not an API array offset. Overlay
    // only a uniquely comparable API row. Retire superseded duplicate
    // balances and show the one current amount separately without guessing.
    if(path.storage=="Materials")for(const auto* row:liveRows){
        bool placed=false;
        if(materialPlaced(*row))for(auto& part:sections){
            const auto found=std::find_if(part.cells.begin(),part.cells.end(),[&](const auto* api){
                return api&&api->slot.id==row->slot.id;
            });
            if(found!=part.cells.end()){
                part.liveCells.emplace(static_cast<size_t>(found-part.cells.begin()),row);
                placed=true;break;
            }
        }
        if(!placed){
            auto it=std::find_if(sections.begin(),sections.end(),[](const auto& part){return part.key=="material:unknown";});
            if(it==sections.end()){sections.push_back({"material:unknown","Unreported category",{},{}});it=std::prev(sections.end());}
            const auto index=it->cells.size();it->cells.push_back(nullptr);it->liveCells.emplace(index,row);
        }
    }
    if(!unplaced.empty())sections.push_back({"unplaced","Unplaced observations (position unavailable)",std::move(unplaced),{}});
    // Explicit non-slot observations are separate, never inserted into bag
    // contents or counted as additional loose stock; reveal can still find them.
    if(!containers.empty()){
        std::sort(containers.begin(),containers.end(),[](const Row* a,const Row* b){
            return PositionIndex(std::string_view(a->slot.position).substr(EquippedBagPrefix.size())).value_or(UINT32_MAX)<
                   PositionIndex(std::string_view(b->slot.position).substr(EquippedBagPrefix.size())).value_or(UINT32_MAX);
        });
        sections.push_back({"equipped-bags","Equipped bag containers",std::move(containers),{}});
    }
    if(!liveContainers.empty()){
        auto it=std::find_if(sections.begin(),sections.end(),[](const auto& part){return part.key=="equipped-bags";});
        if(it==sections.end()){sections.push_back({"equipped-bags","Equipped bag containers",{},{}});it=std::prev(sections.end());}
        for(const auto* row:liveContainers){
            const auto found=std::find_if(it->cells.begin(),it->cells.end(),[&](const auto* api){
                return api&&api->slot.position==row->slot.position;
            });
            size_t index=0;
            if(found==it->cells.end()){index=it->cells.size();it->cells.push_back(nullptr);}
            else index=static_cast<size_t>(found-it->cells.begin());
            it->liveCells.emplace(index,row);
        }
    }
    if(!installed.empty())sections.push_back({"installed","Installed observations (ownership unverified)",std::move(installed),{}});
    return sections;
}
inline bool ValidInventoryPresentation(int mode){return mode>=0&&mode<=2;}
inline bool CurrencyAlphabeticalLess(const WalletRow& a,const WalletRow& b){
    const auto name=[](const WalletRow& w){return Lower(w.name.empty()?"Currency #"+std::to_string(w.id):w.name);};
    const auto an=name(a),bn=name(b);
    if(an!=bn)return an<bn;
    return a.id!=b.id?a.id<b.id:a.account<b.account;
}
}
