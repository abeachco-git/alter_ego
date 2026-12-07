#pragma once
// Shared exact typed catalogue corroboration. No transport or UI dependency.
#include "WikiReferenceStore.h"
#include "Database.h"
namespace AlterEgo::WikiReference {
struct CataloguePageProof {std::set<uint32_t> ids;int64_t observed=0;};
class CataloguePageResolver {
    Database::Connection& db_;
    Database::Statement items_,aliases_;
    std::optional<std::map<std::string,CataloguePageProof>> skins_;
public:
    explicit CataloguePageResolver(Database::Connection& db):db_(db),
        items_(db.Prepare("SELECT id,complete,verified_at FROM reference_items WHERE name=? LIMIT 513")),
        aliases_(db.Prepare("SELECT item_id FROM item_name_aliases WHERE name=?")){}
    CataloguePageProof Read(EntityType type,const std::string& page){
        if(!RefreshEngine::ValidExactText(page))return {};
        CataloguePageProof result;
        auto add=[&](uint32_t id,int64_t stamp){
            result.observed=result.ids.empty()?stamp:std::min(result.observed,stamp);
            result.ids.insert(id);
        };
        if(type==EntityType::Item){
            items_.Bind(1,page);bool invalid=false;
            while(items_.Step()){
                const auto id=items_.Integer(0);
                if(id<=0||id>UINT32_MAX||items_.Integer(1)!=1||items_.Integer(2)/1000000<=0)invalid=true;
                else add(static_cast<uint32_t>(id),items_.Integer(2)/1000000);
            }
            items_.Reset();aliases_.Bind(1,page);
            while(aliases_.Step())if(!result.ids.count(static_cast<uint32_t>(aliases_.Integer(0))))invalid=true;
            aliases_.Reset();
            if(invalid||result.ids.size()>512)return {};
            return result;
        }
        if(type!=EntityType::Skin)return {};
        if(!skins_){
            skins_.emplace();
            auto q=db_.Prepare("SELECT id,name,common_verified_at,catalog FROM skins");
            while(q.Step()){
                auto& entry=(*skins_)[q.Text(1)];
                const auto stamp=q.Integer(3)==1?q.Integer(2)/1000000:0;
                const auto id=q.Integer(0);
                if(id<=0||id>UINT32_MAX){entry.observed=0;continue;}
                entry.observed=entry.ids.empty()?stamp:std::min(entry.observed,stamp);
                entry.ids.insert(static_cast<uint32_t>(id));
            }
        }
        auto found=skins_->find(page);
        const std::string suffix=" (skin)";
        if(found==skins_->end()&&page.size()>suffix.size()&&page.compare(page.size()-suffix.size(),suffix.size(),suffix)==0)
            found=skins_->find(page.substr(0,page.size()-suffix.size()));
        if(found==skins_->end()||found->second.observed<=0)return {};
        return found->second;
    }
};
inline size_t ReconcileCataloguePages(Database::Connection& wiki,Database::Connection& anet,
        const std::string& source,const std::function<void()>& checkpoint={}){
    PageEvidence evidence;
    {Database::Transaction read(wiki,Database::Transaction::Mode::Read);evidence=ReadPageEvidence(wiki);read.Commit();}
    std::vector<PageEndpointProof> proofs;
    {
        CataloguePageResolver resolver(anet);
        for(const auto& [key,prior]:evidence){
            if(checkpoint)checkpoint();
            if(!prior.missing)continue;
            auto proof=resolver.Read(key.first,key.second);
            if(proof.ids.size()!=1||proof.observed<=0)continue;
            const auto id=*proof.ids.begin();
            if(std::any_of(prior.ids.begin(),prior.ids.end(),[&](auto candidate){return candidate!=id;}))continue;
            proofs.push_back({key,id,proof.observed});
        }
    }
    return PersistMissingEndpoints(wiki,proofs,source,checkpoint);
}
}
