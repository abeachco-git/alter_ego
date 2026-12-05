#pragma once
// Read-only selected-entity discovery over the existing public owner.
// No new schema, persistent projection, fetching, pricing or account policy.
#include "PublicCacheSchema.h"
#include "AdditionalCatalogStore.h"
#include "CommerceMappingCore.h"
#include <map>
#include <set>
#include <optional>
#include <vector>
namespace AlterEgo::Acquisition {
struct AssociatedItem {
    uint32_t id=0;
    std::string name,type,rarity,chatLink;
    bool defaultSkin=false,explicitUnlock=false;
};
struct RecipeRoute {
    std::string recipeId;
    uint32_t itemId=0;
    int64_t observedUs=0;
};
struct RewardRoute {
    uint32_t achievementId=0,itemId=0;
    int64_t ordinal=0;
    std::string name;
    std::optional<int64_t> quantity;
};
struct Discovery {
    std::map<uint32_t,AssociatedItem> items;
    // Separate market mapping evidence; never infer price or sale availability.
    std::set<uint32_t> marketCandidates;
    std::vector<RecipeRoute> recipes;
    std::vector<RewardRoute> rewards;
    int64_t recipeCoverage=0;
    bool recipeRowsPresent=false;
};
// Caller owns a coherent read transaction. Independently known facts remain
// useful without complete item, recipe or achievement coverage.
inline Discovery ReadRows(Database::Connection& db,uint32_t skin){
    Discovery out;
    if(!skin)return out;
    const auto add=[&](auto& q,bool direct,bool unlock){
        const auto id=static_cast<uint32_t>(q.Integer(0));
        if(!id)return;
        auto& item=out.items[id];
        item.id=id;item.name=q.Text(1);item.type=q.Text(2);
        item.rarity=q.Text(3);item.chatLink=q.Text(4);
        item.defaultSkin|=direct;item.explicitUnlock|=unlock;
    };
    {
        auto q=db.Prepare("SELECT id,name,type,rarity,chat_link FROM reference_items WHERE default_skin=?");
        q.Bind(1,skin);
        while(q.Step())add(q,true,false);
    }
    {
        auto q=db.Prepare("SELECT id,name,type,rarity,chat_link,details FROM reference_items WHERE type='Consumable' AND details IS NOT NULL");
        while(q.Step()){
            const auto details=CommerceMapping::Json::parse(q.Text(5),nullptr,false);
            if(details.is_discarded()||!details.is_object())continue;
            bool match=false;
            try{CommerceMapping::VisitUnlockSkins(details,[&](uint32_t id){match|=id==skin;});}
            catch(const CommerceMapping::Json::exception&){continue;}
            if(match)add(q,false,true);
        }
    }
    {
        auto q=db.Prepare("SELECT item_id FROM commerce_skin_items WHERE skin_id=? ORDER BY item_id");
        q.Bind(1,skin);
        while(q.Step())out.marketCandidates.insert(static_cast<uint32_t>(q.Integer(0)));
    }
    // Full and Standard have the same schema, but Standard omits recipes.
    // A zero coverage stamp does not discard independently stored recipe rows.
    out.recipeCoverage=AdditionalCatalog::Stamp(db,"recipes");
    out.recipeRowsPresent=db.Scalar("SELECT EXISTS(SELECT 1 FROM public_additional_definitions WHERE dataset='recipes')")!=0;
    if(!out.items.empty()&&out.recipeRowsPresent){
        auto q=db.Prepare(R"SQL(
SELECT v.id,v.number_value,d.observed_us
FROM public_additional_values v
JOIN public_additional_definitions d ON d.dataset=v.dataset AND d.id=v.id
WHERE v.dataset='recipes' AND v.field='output_item_id'
AND v.ordinal=-1 AND v.kind='number' AND v.number_value>0
ORDER BY v.id
)SQL");
        while(q.Step()){
            const auto id=static_cast<uint32_t>(q.Integer(1));
            if(out.items.count(id))out.recipes.push_back({q.Text(0),id,q.Integer(2)});
        }
    }
    if(!out.items.empty()){
        // Collection objectives are NOT rewards. Other reward types may have
        // overlapping numeric IDs and are deliberately excluded.
        auto q=db.Prepare(R"SQL(
SELECT r.id,r.reward_id,r.ordinal,d.name,r.quantity
FROM achievement_rewards r JOIN achievement_definitions d ON d.id=r.id
WHERE r.type='Item' AND r.reward_id IS NOT NULL
ORDER BY r.id,r.ordinal
)SQL");
        while(q.Step()){
            const auto id=static_cast<uint32_t>(q.Integer(1));
            if(!out.items.count(id))continue;
            RewardRoute reward;
            reward.achievementId=static_cast<uint32_t>(q.Integer(0));reward.itemId=id;
            reward.ordinal=q.Integer(2);reward.name=q.Text(3);
            if(!q.IsNull(4))reward.quantity=q.Integer(4);
            out.rewards.push_back(std::move(reward));
        }
    }
    return out;
}
// For background/explicit demand consumers only; never call from ordinary
// rendering. Absence is distinct from an observed empty set. Exceptions
// remain visible to the caller; no failed read can become successful evidence.
inline std::optional<Discovery> ReadCached(const std::string& root,uint32_t skin){
    if(root.empty()||!skin)return std::nullopt;
    std::lock_guard<std::mutex> lock(Cache::PublicCacheMutex());
    const auto path=Storage::Paths(root).PublicCache();
    if(!std::filesystem::exists(path))return std::nullopt;
    return Cache::WithPublicCache(path,Database::Connection::OpenMode::Existing,[&](Database::Connection& db){
        Database::Transaction tx(db,Database::Transaction::Mode::Read);
        auto out=ReadRows(db,skin);
        tx.Commit();return out;
    });
}
}
