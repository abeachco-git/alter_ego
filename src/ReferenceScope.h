#pragma once
// Shared exact reference identity vocabulary; independent of runtime claims.
#include <algorithm>
#include <cstdint>
#include <string>
#include <tuple>
#include <utility>
#include <vector>
namespace AlterEgo::RefreshEngine {
enum class ReferenceSource : uint8_t { ArenaNet, Wiki };
enum class ReferenceDataset : uint8_t {
    Vendors, Containers, Collections, SkinItemAcquisition, EventSchedules,
    RaidBounties, DailyFractals, RecommendedFractals, FractalScales,
    VaultReference, SpecialEvents, Count
};
enum class EntityType : uint8_t {
    Item, Skin, Achievement, Currency, Vendor, Container, Collection, Set,
    Skill, Trait, Specialization, Pet, Map, WikiPage, ReferenceContext, Count
};
enum class ScopeKind : uint8_t { Dataset, Entity, Relationship, Dependent, Compound };
// A relationship query's role is part of its identity: e.g. an item sold
// by a vendor is not the same query as that item being a cost component.
enum class ScopeRole : uint8_t { Default, SoldItem, Cost, Vendor, Parent, Child, Member, Group, Association, Count };
inline bool ValidExactText(const std::string& text){
    if(text.empty()||text.size()>1024)return false;
    for(unsigned char c:text)if(c<32||c==127)return false;
    return true;
}
struct ScopeIdentity {
    EntityType type=EntityType::Item;
    uint32_t id=0;
    std::string text;
    static ScopeIdentity Numeric(EntityType type,uint32_t id){return {type,id,{}};}
    static ScopeIdentity Page(std::string page){return {EntityType::WikiPage,0,std::move(page)};}
    // Exact qualified source context (period/track/variant), not a guessed
    // ArenaNet identity or an assumed canonical Wiki page.
    static ScopeIdentity Context(std::string text){return {EntityType::ReferenceContext,0,std::move(text)};}
    bool Valid() const {
        if(type>=EntityType::Count)return false;
        if(type==EntityType::WikiPage||type==EntityType::ReferenceContext)return id==0&&ValidExactText(text);
        return id!=0&&text.empty();
    }
    bool operator<(const ScopeIdentity& b) const {
        return std::tie(type,id,text)<std::tie(b.type,b.id,b.text);
    }
};
struct ReferenceScope {
    ReferenceSource source=ReferenceSource::Wiki;
    ReferenceDataset dataset=ReferenceDataset::Vendors;
    ScopeKind kind=ScopeKind::Dataset;
    // Ordered identities: compound and dependent scopes preserve roles.
    std::vector<ScopeIdentity> identities{};
    ScopeRole role=ScopeRole::Default;
    bool Valid() const {
        if(source>ReferenceSource::Wiki||dataset>=ReferenceDataset::Count||kind>ScopeKind::Compound||role>=ScopeRole::Count)return false;
        const auto count=identities.size();
        const bool shape=kind==ScopeKind::Dataset?count==0:kind==ScopeKind::Compound?count>=2&&count<=4:
            kind==ScopeKind::Dependent?count==2:count==1;
        return shape&&std::all_of(identities.begin(),identities.end(),[](const auto& i){return i.Valid();});
    }
    bool operator<(const ReferenceScope& b) const {
        return std::tie(source,dataset,kind,role,identities)<std::tie(b.source,b.dataset,b.kind,b.role,b.identities);
    }
};
}
