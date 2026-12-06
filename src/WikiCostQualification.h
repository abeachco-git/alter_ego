#pragma once
// Portable local qualification. No transport, new owner or raw persistence.
#include "WikiReferenceStore.h"
#include "Database.h"
#include <map>
#include <set>
namespace AlterEgo::WikiReference {
struct LocalCostCandidate {
    int64_t relationship=0;
    std::string vendor,reference,source,catalogueName;
    ScopeIdentity identity;
    int64_t observed=0,multiplier=1;
};
inline bool CurrentVendorOffer(const Relationship& r){
    return r.kind==Kind::Vendor&&ReadAvailability(r,Field::Availability)==Availability::Current&&
        ReadAvailability(r,Field::VendorAvailability)!=Availability::Historical;
}
// A literal name in a qualified current vendor row can be corroborated by
// an independently typed item sold by that SAME vendor. Another vendor or
// an ANet name alone is not proof. Coin has a documented copper convention.
inline std::vector<LocalCostCandidate> GatherLocalCostCandidates(Database::Connection& wiki,
        const std::vector<Relationship>& rows,size_t limit,const std::set<std::string>& reserved={}){
    std::vector<LocalCostCandidate> out;
    std::map<std::pair<std::string,std::string>,VendorResourceWitness> witnesses;
    std::map<std::tuple<std::string,std::string,ScopeIdentity>,bool> conflicts;
    size_t examined=0;
    for(const auto& row:rows){
        if(!row.rowId||!CurrentVendorOffer(row))continue;
        for(const auto& cost:row.costs){
            if(cost.mapped||reserved.count(cost.reference))continue;
            if(++examined>limit)return out;
            LocalCostCandidate c;c.relationship=row.rowId;c.vendor=row.subject.page;
            c.reference=cost.reference;c.observed=cost.observed;
            c.catalogueName=c.reference;
            // Fixed denominations of one currency, not a list of resources.
            // The actual Currency template and Coin article establish these
            // exact literal units for the supported vendor-record contract.
            if(const auto multiplier=MonetaryMultiplier(c.reference);multiplier>0){
                c.identity=ScopeIdentity::Numeric(EntityType::Currency,1);
                c.multiplier=multiplier;c.catalogueName="Coin";
                c.source=std::string(LocalVendorCoinProof)+"Template:Currency@3189602;Coin@3184243;NPC_formatting@3214675";
            }else{
                auto [it,inserted]=witnesses.try_emplace(std::make_pair(c.vendor,c.reference));
                if(inserted)it->second=ReadVendorResourceWitness(wiki,c.vendor,c.reference);
                const auto& witness=it->second;
                if(witness.conflicting||!witness.identity)continue;
                c.identity=*witness.identity;c.observed=std::min(c.observed,witness.observed);
                c.source=std::string(LocalVendorItemProof)+witness.source;
            }
            auto [it,inserted]=conflicts.try_emplace(std::make_tuple(c.vendor,c.reference,c.identity),false);
            if(inserted)it->second=VendorResourceConflict(wiki,c.vendor,c.reference,c.identity);
            if(c.observed>0&&RefreshEngine::ValidExactText(c.source)&&!it->second)out.push_back(std::move(c));
        }
    }
    return out;
}
// Exact indexed ANet name evidence; all matching IDs (even partial names)
// and local aliases are collision vetoes, not independent identity proof.
inline std::vector<LocalCostCandidate> CorroborateLocalCosts(Database::Connection& anet,
        std::vector<LocalCostCandidate> candidates){
    struct Names {std::map<uint32_t,int64_t> items,currencies;bool aliasConflict=false;};
    std::map<std::string,Names> names;
    auto items=anet.Prepare("SELECT id,max(verified_at,coalesce(partial_name_us,0)) FROM reference_items WHERE name=? LIMIT 129");
    auto currencies=anet.Prepare(R"SQL(SELECT c.id,coalesce(w.request_at,0) FROM native_currencies c
        LEFT JOIN reference_record_watermarks w ON w.dataset='native_currencies' AND w.id=c.id WHERE c.name=? LIMIT 129)SQL");
    auto aliases=anet.Prepare("SELECT item_id FROM item_name_aliases WHERE name=?");
    std::vector<LocalCostCandidate> out;
    auto findNames=[&](const std::string& name)->const Names&{
        auto [it,inserted]=names.try_emplace(name);
        auto& n=it->second;
        if(inserted){
            auto read=[&](Database::Statement& q,std::map<uint32_t,int64_t>& dest){
                q.Bind(1,name);
                while(q.Step()){
                    const auto id=q.Integer(0);
                    if(id>0&&id<=UINT32_MAX)dest.emplace(static_cast<uint32_t>(id),q.Integer(1)/1000000);
                    else n.aliasConflict=true;
                }
                q.Reset();
            };
            read(items,n.items);read(currencies,n.currencies);
            aliases.Bind(1,name);
            while(aliases.Step()){
                const auto id=aliases.Integer(0);
                if(id<=0||id>UINT32_MAX||!n.items.count(static_cast<uint32_t>(id)))n.aliasConflict=true;
            }
            aliases.Reset();
        }
        return n;
    };
    for(auto& c:candidates){
        const auto& n=findNames(c.catalogueName.empty()?c.reference:c.catalogueName);
        if(!c.catalogueName.empty()&&c.catalogueName!=c.reference){
            // An unrelated item/currency or alias with the literal monetary
            // name is competing context, not permission to choose Coin.
            const auto& literal=findNames(c.reference);
            if(literal.aliasConflict||!literal.items.empty()||!literal.currencies.empty())continue;
        }
        const auto& expected=c.identity.type==EntityType::Item?n.items:n.currencies;
        const auto& other=c.identity.type==EntityType::Item?n.currencies:n.items;
        if(n.aliasConflict||expected.size()!=1||!other.empty()||expected.begin()->first!=c.identity.id||
            expected.begin()->second<=0)continue;
        c.observed=std::min(c.observed,expected.begin()->second);
        out.push_back(std::move(c));
    }
    return out;
}
// Caller ensures unchanged Wiki snapshot (same owner generation in runtime).
// No price, completeness or scope age is advanced by these associations.
inline size_t PersistLocalCosts(Database::Connection& wiki,const std::vector<LocalCostCandidate>& proofs){
    Database::Transaction tx(wiki);
    size_t count=0;
    for(const auto& c:proofs)
        if(!VendorResourceConflict(wiki,c.vendor,c.reference,c.identity)&&
            AssociateCost(wiki,c.relationship,c.reference,c.identity,c.observed,c.source,c.multiplier))++count;
    tx.Commit();return count;
}
}
