#pragma once
#include "StatisticsCore.h"
#include <cmath>

namespace AlterEgo::StatisticsDashboard {
// Stable persisted identifiers are the original Statistics disclosure bits.
// Bit 2 was the old Account Statistics parent, not an independent card.
inline constexpr std::array<uint32_t,11> PreviousDefault{0,4,1,8,9,10,11,3,5,6,7};
inline constexpr std::array<uint32_t,11> DefaultOrder{4,0,8,9,10,11,1,7,3,5,6};
inline constexpr int CardMask=(Statistics::LegacySections|Statistics::AccountSections)&~(1<<2);
inline constexpr bool Valid(uint32_t id){return id<12&&id!=2;}
inline constexpr const char* Title(uint32_t id){
    switch(id){
    case 0:return "Overview";case 4:return "Character Statistics";case 1:return "Character Capacity";
    case 8:return "Account Profile";case 9:return "Account Progression";case 10:return "Storage & Armory";
    case 11:return "Collections";case 3:return "Playtime by Profession";case 5:return "Profession Statistics";
    case 6:return "Race and Gender Distribution";case 7:return "Crafting Disciplines";default:return "";
    }
}
// Stable column user IDs, not visual positions. Zero pads shorter tables.
using TableColumnOrder=std::array<uint32_t,9>;
using TableColumnOrders=std::array<TableColumnOrder,4>;
inline constexpr TableColumnOrders DefaultTableColumns{{
    {Statistics::Name+1,Statistics::Profession+1,Statistics::Level+1,Statistics::Age+1,
     Statistics::Birthday+1,Statistics::Playtime+1,Statistics::Deaths+1,Statistics::DeathRate+1,Statistics::LastLogin+1},
    {Statistics::Name+1,Statistics::Level+1,Statistics::BagSlots+1,Statistics::InventorySlots+1,
     Statistics::FreeSlots+1,Statistics::BuildTabs+1,Statistics::EquipmentTabs+1,0,0},
    {1,2,3,4,5,0,0,0,0},{1,2,3,4,0,0,0,0,0}
}};
inline bool ValidTableColumns(const TableColumnOrders& orders){
    for(size_t i=0;i<orders.size();++i){
        const auto& expected=DefaultTableColumns[i];const auto& actual=orders[i];
        const auto count=std::count_if(expected.begin(),expected.end(),[](auto id){return id!=0;});
        if(!std::is_permutation(actual.begin(),actual.begin()+count,expected.begin())||
            std::any_of(actual.begin()+count,actual.end(),[](auto id){return id!=0;}))return false;
    }
    return true;
}
struct Preferences {
    std::array<uint32_t,11> order=DefaultOrder;
    int expanded=Statistics::AllSections,hidden=0,full=0;
    // Absent is legacy; an invalid present payload is retained until explicit replacement.
    std::optional<std::vector<uint32_t>> mosaic;
    // Malformed non-uint payload is retained by the settings extension owner.
    // Do not replace it with the runtime fallback until an explicit edit/reset.
    bool mosaicOpaque=false;
    TableColumnOrders tableColumns=DefaultTableColumns;
    bool tableColumnsOpaque=false;
    bool operator==(const Preferences& p)const{
        return order==p.order&&expanded==p.expanded&&hidden==p.hidden&&full==p.full&&mosaic==p.mosaic&&mosaicOpaque==p.mosaicOpaque&&
            tableColumns==p.tableColumns&&tableColumnsOpaque==p.tableColumnsOpaque;
    }
    bool Visible(uint32_t id)const{return Valid(id)&&!(hidden&(1<<id));}
    bool Expanded(uint32_t id)const{return Valid(id)&&(expanded&(1<<id));}
    bool Full(uint32_t id)const{return Valid(id)&&(full&(1<<id));}
    void SyncLegacyParent(){
        expanded=(expanded&(CardMask|Statistics::SectionMarker))|Statistics::SectionMarker;
        if(expanded&Statistics::AccountSections)expanded|=1<<2;
    }
    void SetVisible(uint32_t id,bool value){if(Valid(id)){if(value)hidden&=~(1<<id);else hidden|=1<<id;}}
    void SetExpanded(uint32_t id,bool value){
        if(!Valid(id))return;
        if(value)expanded|=1<<id;else expanded&=~(1<<id);
        SyncLegacyParent();
    }
    void SetFull(uint32_t id,bool value){if(Valid(id)){if(value)full|=1<<id;else full&=~(1<<id);}}
    void ExpandAll(bool value){expanded=value?Statistics::AllSections:Statistics::SectionMarker;}
    static Preferences Restore(const std::vector<uint32_t>& saved,int expansion,int hiddenMask,int fullMask,bool legacy){
        Preferences out;size_t n=0;int seen=0;
        const auto append=[&](uint32_t id){if(Valid(id)&&!(seen&(1<<id))){out.order[n++]=id;seen|=1<<id;}};
        for(auto id:saved)append(id);
        for(auto id:DefaultOrder)append(id);
        if(out.order==PreviousDefault)out.order=DefaultOrder;
        out.expanded=Statistics::NormalizeSections(expansion);
        // The previous parent could conceal otherwise expanded children.
        // Migrate its effective disclosure state once, then cards are independent.
        if(legacy&&!(out.expanded&(1<<2)))out.expanded&=~Statistics::AccountSections;
        out.SyncLegacyParent();
        out.hidden=hiddenMask&CardMask;out.full=fullMask&CardMask;
        return out;
    }
    std::optional<uint32_t> Neighbor(uint32_t id,bool later)const{
        auto it=std::find(order.begin(),order.end(),id);
        if(it==order.end()||!Visible(id))return std::nullopt;
        if(later){for(++it;it!=order.end();++it)if(Visible(*it))return *it;}
        else {while(it!=order.begin()){--it;if(Visible(*it))return *it;}}
        return std::nullopt;
    }
    // Reorder only the visible subsequence. Hidden cards retain their actual
    // saved slots even when a visible card crosses several hidden cards.
    bool Move(uint32_t moved,uint32_t target,bool after){
        if(moved==target||!Visible(moved)||!Visible(target))return false;
        std::array<uint32_t,11> visible{};size_t count=0;
        for(auto id:order)if(Visible(id))visible[count++]=id;
        auto end=visible.begin()+count;
        auto a=std::find(visible.begin(),end,moved),b=std::find(visible.begin(),end,target);
        if(a==end||b==end)return false;
        auto before=order;
        if(a<b)std::rotate(a,a+1,after?b+1:b);
        else std::rotate(after?b+1:b,a,a+1);
        size_t i=0;for(auto& id:order)if(Visible(id))id=visible[i++];
        return order!=before;
    }
};
using Widths=std::array<float,12>;
struct Placement {uint32_t id=0;float x=0,y=0,width=0,height=0;};
// Ordered skyline, rather than synchronized rows. Each card is measured once
// during its normal render and committed before finding the next position.
// No persisted pixel coordinates, speculative heights or second UI pass.
class Masonry {
    float width_,gap_,bottom_=0;
    std::array<Placement,DefaultOrder.size()> placed_{};
    size_t count_=0;
public:
    Masonry(float width,float gap):width_(std::max(1.f,width)),gap_(std::max(0.f,gap)){}
    Placement Next(uint32_t id,float minimum,bool full)const{
        const float w=full?width_:std::clamp(std::ceil(minimum),1.f,width_);
        Placement best{id,0,0,w,0};
        bool found=false;
        const auto tryX=[&](float x){
            if(x+w>width_+.001f)return;
            float y=0;
            for(size_t i=0;i<count_;++i){
                const auto& p=placed_[i];
                if(x<p.x+p.width+gap_-.001f&&x+w+gap_>p.x+.001f)
                    y=std::max(y,p.y+p.height+gap_);
            }
            if(!found||y<best.y||(y==best.y&&x<best.x)){best.x=x;best.y=y;found=true;}
        };
        tryX(0);
        if(!full)for(size_t i=0;i<count_;++i)tryX(placed_[i].x+placed_[i].width+gap_);
        return best;
    }
    void Commit(Placement p,float height){
        if(count_>=placed_.size())return;
        p.height=std::max(1.f,std::ceil(height));placed_[count_++]=p;
        bottom_=std::max(bottom_,p.y+p.height);
    }
    float Bottom()const{return bottom_;}
};
}
