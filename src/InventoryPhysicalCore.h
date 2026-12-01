#pragma once
#include "NativeInventoryStore.h"
#include "InventoryGroupCore.h"
namespace AlterEgo::NativeInventory {
// References into the immutable qualified projection, never additional stock.
// nullptr denotes missing evidence; a Row with id==0 is a reported empty slot.
struct PhysicalSection {
    std::string key,label;
    std::vector<const Row*> cells;
    std::optional<uint32_t> capacity;
};
inline constexpr uint32_t MaxPhysicalSpan=100000;
inline std::vector<PhysicalSection> PhysicalSections(const Projection& p,const GroupPath& path,
    bool combineBags=false,bool combineBank=false){
    std::vector<PhysicalSection> sections;
    std::vector<const Row*> unplaced,rows,installed,containers;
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
            if(InstalledObservation(s))installed.push_back(&row);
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
    if(path.storage=="Bags"){
        for(const auto& bag:p.bags)if(bag.account==path.account&&bag.character==path.character){
            auto title="Bag "+std::to_string(bag.container.position+1);
            if(!bag.container.item)title+=" (not equipped)";
            section(std::to_string(bag.container.position),title,bag.container.capacity);
        }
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
            place(sections[it->second],pos->second-1,row);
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
        }else if(path.storage=="Legendary Armory"||path.storage=="Equipment"){
            const auto type=row->type.empty()?"Unknown type":row->type;
            section(type,type).cells.push_back(row);
        }else section("reported","Reported order").cells.push_back(row);
    }
    // Only explicit capacity or reported ordinal establishes a cell. Holes
    // are unknown, not fabricated empty slots. Bound malformed extents.
    for(auto& part:sections)if(part.capacity&&*part.capacity<=MaxPhysicalSpan&&part.cells.size()<*part.capacity)
        part.cells.resize(*part.capacity,nullptr);
    if(path.storage=="Bags"&&combineBags){
        PhysicalSection combined{"combined","Combined bags",{},{}};
        for(const auto& part:sections)combined.cells.insert(combined.cells.end(),part.cells.begin(),part.cells.end());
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
