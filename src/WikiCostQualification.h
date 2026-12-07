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
    bool walletClass=false;
    std::vector<std::string> walletNames;
};
inline bool CurrentVendorOffer(const Relationship& r){
    return r.kind==Kind::Vendor&&ReadAvailability(r,Field::Availability)==Availability::Current&&
        ReadAvailability(r,Field::VendorAvailability)!=Availability::Historical;
}
// A literal name in a qualified current vendor row can be corroborated by
// an independently typed item sold by that SAME vendor. Another vendor or
// an ANet name alone is not proof. Coin has a documented copper convention.
// A deterministic cursor belongs to one unchanged, row-ID ordered host page.
// The runtime's existing bounded selected-detail call need not supply one.
struct LocalCostScan {
    size_t row=0,component=0,examined=0,skipped=0,deferred=0;
};
inline std::vector<LocalCostCandidate> GatherLocalCostCandidates(Database::Connection& wiki,
        const std::vector<Relationship>& rows,size_t limit,const std::set<std::string>& reserved={},LocalCostScan* progress=nullptr){
    std::vector<LocalCostCandidate> out;
    std::map<std::pair<std::string,std::string>,VendorResourceWitness> witnesses;
    std::map<std::tuple<std::string,std::string,ScopeIdentity>,bool> conflicts;
    // Read once for the bounded selection or seed batch. Class facts
    // are independent of the offer and carry their original revision/age.
    std::map<std::string,std::vector<WalletResource>> wallet;
    for(auto f:ReadWalletResources(wiki,std::numeric_limits<int64_t>::max()))
        wallet[f.reference].push_back(std::move(f));
    std::map<std::string,std::vector<const WalletResource*>> walletAliases;
    for(const auto& entry:wallet)for(const auto& fact:entry.second)
        walletAliases[fact.canonical].push_back(&fact);
    LocalCostScan local;
    auto& scan=progress?*progress:local;
    scan.examined=scan.skipped=scan.deferred=0;
    if(scan.row>=rows.size())return out;
    for(size_t n=scan.row;n<rows.size();++n)
        scan.deferred+=rows[n].costs.size()-(n==scan.row?scan.component:0);
    for(;scan.row<rows.size();++scan.row,scan.component=0){
        const auto& row=rows[scan.row];
        const bool eligible=row.rowId&&CurrentVendorOffer(row);
        for(;scan.component<row.costs.size();++scan.component){
            const auto& cost=row.costs[scan.component];
            if(!eligible||cost.mapped||reserved.count(cost.reference)){
                ++scan.skipped;--scan.deferred;continue;
            }
            if(scan.examined>=limit)return out;
            ++scan.examined;--scan.deferred;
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
            }else if(auto found=wallet.find(c.reference);found!=wallet.end()){
                if(found->second.size()!=1)continue;
                const auto& f=found->second.front();
                c.walletClass=true;c.catalogueName=f.canonical;c.observed=std::min(c.observed,f.observed);
                c.source=std::string(LocalWalletProof)+"Currency@"+std::to_string(f.revision)+":"+f.canonical;
                // The API may use an explicitly captured alias rather than the canonical title.
                c.walletNames.push_back(f.canonical);
                bool ambiguous=false;
                for(const auto* alias:walletAliases.at(f.canonical)){
                    if(wallet.at(alias->reference).size()!=1){ambiguous=true;break;}
                    c.walletNames.push_back(alias->reference);
                    c.observed=std::min(c.observed,alias->observed);
                }
                if(ambiguous)continue;
                std::sort(c.walletNames.begin(),c.walletNames.end());
                c.walletNames.erase(std::unique(c.walletNames.begin(),c.walletNames.end()),c.walletNames.end());
                // Resolve the wallet ID only under the ArenaNet owner's
                // verified definition snapshot; never guess it here.
                if(c.observed>0&&RefreshEngine::ValidExactText(c.source))out.push_back(std::move(c));
                continue;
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
    struct Names {
        std::map<uint32_t,int64_t> items,currencies;
        std::set<uint32_t> walletGrants;
        bool aliasConflict=false;
    };
    std::map<std::string,Names> names;
    auto items=anet.Prepare(R"SQL(SELECT id,max(verified_at,coalesce(partial_name_us,0)),complete,type,
        CASE WHEN json_valid(details) THEN coalesce(json_extract(details,'$.type'),'') ELSE '' END,
        description FROM reference_items WHERE name=? LIMIT 129)SQL");
    auto currencies=anet.Prepare(R"SQL(SELECT c.id,coalesce(w.request_at,0) FROM native_currencies c
        LEFT JOIN reference_record_watermarks w ON w.dataset='native_currencies' AND w.id=c.id WHERE c.name=? LIMIT 129)SQL");
    auto aliases=anet.Prepare("SELECT item_id FROM item_name_aliases WHERE name=?");
    std::vector<LocalCostCandidate> out;
    auto findNames=[&](const std::string& name)->const Names&{
        auto [it,inserted]=names.try_emplace(name);
        auto& n=it->second;
        if(inserted){
            auto read=[&](Database::Statement& q,std::map<uint32_t,int64_t>& dest,bool itemRows){
                q.Bind(1,name);
                while(q.Step()){
                    const auto id=q.Integer(0);
                    if(id>0&&id<=UINT32_MAX){
                        const auto typed=static_cast<uint32_t>(id);
                        dest.emplace(typed,q.Integer(1)/1000000);
                        if(itemRows&&q.Integer(2)==1&&q.Text(3)=="Consumable"){
                            const auto subtype=q.Text(4),description=q.Text(5);
                            // Currency and Immediate consumables are not
                            // stored exchange stock. A generic consumable
                            // needs explicit wallet-credit description.
                            if(subtype=="Currency"||subtype=="Immediate"||
                                (description.rfind("Double-click to add ",0)==0&&description.find(" to your wallet.")!=std::string::npos))
                                n.walletGrants.insert(typed);
                        }
                    }else n.aliasConflict=true;
                }
                q.Reset();
            };
            read(items,n.items,true);read(currencies,n.currencies,false);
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
        if(c.walletClass){
            // Every source-linked name is a collision veto; never guess a plural.
            std::map<uint32_t,int64_t> currencyIds;
            bool conflict=false;
            auto group=c.walletNames;
            if(group.empty())group={c.catalogueName,c.reference};
            for(const auto& name:group){
                const auto& n=findNames(name);
                if(n.aliasConflict||n.currencies.size()>1||n.walletGrants.size()!=n.items.size()){
                    conflict=true;break;
                }
                for(const auto& [id,stamp]:n.currencies){
                    auto [it,inserted]=currencyIds.emplace(id,stamp);
                    if(!inserted)it->second=std::min(it->second,stamp);
                }
                for(const auto& item:n.items)c.observed=std::min(c.observed,item.second);
            }
            if(conflict||currencyIds.size()!=1||currencyIds.begin()->second<=0)continue;
            c.identity=ScopeIdentity::Numeric(EntityType::Currency,currencyIds.begin()->first);
            c.observed=std::min(c.observed,currencyIds.begin()->second);
            if(c.observed>0)out.push_back(std::move(c));
            continue;
        }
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
    std::map<std::string,bool> classes;
    std::map<std::tuple<std::string,std::string,ScopeIdentity>,bool> conflicts;
    for(const auto& c:proofs){
        if(c.walletClass){
            auto [it,inserted]=classes.try_emplace(c.reference,false);
            if(inserted)it->second=WalletClassConflict(wiki,c.reference);
            if(it->second)continue;
        }
        auto [it,inserted]=conflicts.try_emplace(std::make_tuple(c.vendor,c.reference,c.identity),false);
        if(inserted)it->second=VendorResourceConflict(wiki,c.vendor,c.reference,c.identity);
        if(!it->second&&AssociateCost(wiki,c.relationship,c.reference,c.identity,c.observed,c.source,c.multiplier))++count;
    }
    tx.Commit();return count;
}
}
