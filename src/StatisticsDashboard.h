#pragma once
#include "StatisticsCore.h"
#include "SectionLayout.h"

namespace AlterEgo::StatisticsDashboard {
// Stable persisted identifiers are the original Statistics disclosure bits.
// Bit 2 was the old Account Statistics parent, not an independent card.
inline constexpr std::array<uint32_t,11> DefaultOrder{0,4,1,8,9,10,11,3,5,6,7};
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
struct Preferences {
    std::array<uint32_t,11> order=DefaultOrder;
    int expanded=Statistics::AllSections,hidden=0,full=0;
    bool operator==(const Preferences& p)const{
        return order==p.order&&expanded==p.expanded&&hidden==p.hidden&&full==p.full;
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
inline SectionLayout::Layout Pack(const Preferences& prefs,const Widths& minimums,float width,float gap){
    std::vector<SectionLayout::Card> cards;cards.reserve(DefaultOrder.size());
    for(auto id:prefs.order)if(prefs.Visible(id))
        cards.push_back({id,prefs.Full(id)?width:std::min(width,minimums[id]),true,true});
    // Full-width cards use the entire available width. Fixed automatic widths
    // leave unused space at the end of a row instead of stretching tiny cards.
    return SectionLayout::Pack(cards,width,gap);
}
class LayoutCache {
    std::optional<Preferences> prefs_;
    Widths minimums_{};
    float width_=0,gap_=0;
    SectionLayout::Layout layout_;
public:
    const SectionLayout::Layout& Get(const Preferences& prefs,const Widths& minimums,float width,float gap){
        if(!prefs_||!(*prefs_==prefs)||minimums_!=minimums||width_!=width||gap_!=gap){
            layout_=Pack(prefs,minimums,width,gap);
            prefs_=prefs;minimums_=minimums;width_=width;gap_=gap;
        }
        return layout_;
    }
};
}
