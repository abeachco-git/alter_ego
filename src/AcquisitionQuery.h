#pragma once
// Read-only selected-entity discovery over the existing public owner.
// No new schema, persistent projection, fetching, pricing or account policy.
#include "PublicCacheSchema.h"
#include "AdditionalCatalogStore.h"
#include "CommerceMappingCore.h"
#include "AcquisitionGraph.h"
#include "WikiIdentityQualification.h"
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
    std::optional<int64_t> outputQuantity;
    std::vector<Component> ingredients;
    bool ingredientsComplete=false;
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
    WikiReference::SkinPageProofs skinPages;
};
// Read only the selected output's typed recipe facts. A missing list or
// malformed/unsupported component is not a zero-cost recipe.
inline void ReadRecipeComponents(Database::Connection& db,RecipeRoute& route){
    auto q=db.Prepare("SELECT field,ordinal,kind,number_value,text_value FROM public_additional_values WHERE dataset='recipes' AND id=? ORDER BY field,ordinal");
    q.Bind(1,route.recipeId);
    struct Ingredient {bool object=false;std::string type;std::optional<int64_t> id,count;};
    std::map<std::pair<std::string,int64_t>,Ingredient> parts;
    std::map<std::string,int64_t> expected;
    bool valid=true;
    while(q.Step()){
        const auto field=q.Text(0);const auto ordinal=q.Integer(1);const auto kind=q.Text(2);
        const std::optional<int64_t> number=q.IsNull(3)?std::nullopt:std::optional<int64_t>(q.Integer(3));
        if(field=="output_item_count"&&ordinal==-1&&kind=="number"&&number&&*number>0)
            route.outputQuantity=number;
        const auto split=field.find('.');
        const auto list=field.substr(0,split);
        if(list!="ingredients"&&list!="guild_ingredients")continue;
        if(ordinal==-1){
            if(kind=="array"&&number&&*number>=0&&*number<=4096)expected[list]=*number;
            else valid=false;
            continue;
        }
        if(ordinal<0||ordinal>=4096){valid=false;continue;}
        auto& part=parts[{list,ordinal}];
        if(split==std::string::npos){part.object=kind=="object";continue;}
        const auto name=field.substr(split+1);
        if(name=="type"&&kind=="text"&&!q.IsNull(4))part.type=q.Text(4);
        else if((name=="id"||name=="upgrade_id")&&kind=="number"&&number&&*number>0&&*number<=UINT32_MAX)part.id=number;
        else if(name=="count"&&kind=="number"&&number&&*number>0)part.count=number;
    }
    std::map<std::string,int64_t> seen;
    for(const auto& [key,part]:parts){
        const auto& list=key.first;
        const auto ordinal=key.second;
        ++seen[list];
        Component c;
        c.key=list+":"+std::to_string(ordinal);c.quantity=part.count;c.observed=route.observedUs/1000000;
        const auto type=part.type=="Item"?EntityType::Item:part.type=="Currency"?EntityType::Currency:EntityType::Count;
        if(list=="ingredients"&&part.id&&type!=EntityType::Count){
            c.target=Target{ScopeIdentity::Numeric(type,static_cast<uint32_t>(*part.id)),type,{}};
            c.label=(type==EntityType::Item?"Item #":"Currency #")+std::to_string(*part.id);
        }else{
            c.label=list=="guild_ingredients"?"Guild upgrade":"Unresolved ingredient";
            if(part.id)c.label+=" #"+std::to_string(*part.id);
        }
        if(!part.object||!part.count||!c.target||!expected.count(list)||ordinal>=expected[list])valid=false;
        route.ingredients.push_back(std::move(c));
    }
    route.ingredientsComplete=valid&&expected.count("ingredients")&&
        std::all_of(expected.begin(),expected.end(),[&](const auto& kv){return seen[kv.first]==kv.second;});
}
// Session-local compact reverse keys. Build once per public owner generation;
// target reads then use primary-key lookups, not repeated catalog scans.
struct ReverseIndex {
    struct Recipe {uint32_t item;std::string id;int64_t stamp;};
    struct Reward {uint32_t item,id;int64_t ordinal;};
    struct Skin {uint32_t skin,item;bool direct;};
    std::vector<Recipe> recipes;
    std::vector<Reward> rewards;
    std::vector<Skin> skins;
    int64_t recipeCoverage=0;
    bool recipeRowsPresent=false;
};
// Shared typed association scan, used by selected-entity indexing and the
// Shopping worker. No names, market inference, or per-skin catalogue scans.
inline std::vector<ReverseIndex::Skin> ReadSkinAssociations(Database::Connection& db){
    std::vector<ReverseIndex::Skin> out;
    auto skins=db.Prepare("SELECT id,default_skin,type,details FROM reference_items WHERE default_skin>0 OR (type='Consumable' AND details IS NOT NULL)");
    while(skins.Step()){
        const auto id=static_cast<uint32_t>(skins.Integer(0));
        if(!skins.IsNull(1)&&skins.Integer(1)>0&&skins.Integer(1)<=UINT32_MAX)
            out.push_back({static_cast<uint32_t>(skins.Integer(1)),id,true});
        if(skins.Text(2)=="Consumable"&&!skins.IsNull(3)){
            const auto details=CommerceMapping::Json::parse(skins.Text(3),nullptr,false);
            if(details.is_object())try{CommerceMapping::VisitUnlockSkins(details,[&](uint32_t skin){if(skin)out.push_back({skin,id,false});});}
            catch(const CommerceMapping::Json::exception&){}
        }
    }
    return out;
}
inline std::map<uint32_t,std::set<uint32_t>> ReadDeterministicSkinItems(Database::Connection& db){
    std::map<uint32_t,std::set<uint32_t>> out;
    for(const auto& link:ReadSkinAssociations(db))if(link.item&&link.skin)out[link.item].insert(link.skin);
    for(auto it=out.begin();it!=out.end();)
        if(it->second.size()!=1)it=out.erase(it);else ++it;
    return out;
}
inline ReverseIndex BuildReverseIndex(Database::Connection& db){
    ReverseIndex result;
    result.recipeCoverage=AdditionalCatalog::Stamp(db,"recipes");
    result.recipeRowsPresent=db.Scalar("SELECT EXISTS(SELECT 1 FROM public_additional_definitions WHERE dataset='recipes')")!=0;
    auto recipes=db.Prepare("SELECT v.id,v.number_value,d.observed_us FROM public_additional_values v JOIN public_additional_definitions d ON d.dataset=v.dataset AND d.id=v.id WHERE v.dataset='recipes' AND v.field='output_item_id' AND v.ordinal=-1 AND v.kind='number' AND v.number_value BETWEEN 1 AND 4294967295");
    while(recipes.Step())result.recipes.push_back({static_cast<uint32_t>(recipes.Integer(1)),recipes.Text(0),recipes.Integer(2)});
    auto rewards=db.Prepare("SELECT reward_id,id,ordinal FROM achievement_rewards WHERE type='Item' AND reward_id BETWEEN 1 AND 4294967295");
    while(rewards.Step())result.rewards.push_back({static_cast<uint32_t>(rewards.Integer(0)),static_cast<uint32_t>(rewards.Integer(1)),rewards.Integer(2)});
    result.skins=ReadSkinAssociations(db);
    std::sort(result.recipes.begin(),result.recipes.end(),[](const auto& a,const auto& b){return std::tie(a.item,a.id)<std::tie(b.item,b.id);});
    std::sort(result.rewards.begin(),result.rewards.end(),[](const auto& a,const auto& b){return std::tie(a.item,a.id,a.ordinal)<std::tie(b.item,b.id,b.ordinal);});
    std::sort(result.skins.begin(),result.skins.end(),[](const auto& a,const auto& b){return std::tie(a.skin,a.item,a.direct)<std::tie(b.skin,b.item,b.direct);});
    return result;
}
inline void ReadIndexedRoutes(Database::Connection& db,Discovery& out,const ReverseIndex& index){
    out.recipeCoverage=index.recipeCoverage;out.recipeRowsPresent=index.recipeRowsPresent;
    auto reward=db.Prepare("SELECT d.name,r.quantity FROM achievement_rewards r JOIN achievement_definitions d ON d.id=r.id WHERE r.id=? AND r.ordinal=? AND r.type='Item' AND r.reward_id=?");
    for(const auto& [id,item]:out.items){
        (void)item;
        auto first=std::lower_bound(index.recipes.begin(),index.recipes.end(),id,[](const auto& a,uint32_t key){return a.item<key;});
        for(;first!=index.recipes.end()&&first->item==id;++first){
            RecipeRoute recipe{first->id,id,first->stamp,{}, {},false};
            ReadRecipeComponents(db,recipe);out.recipes.push_back(std::move(recipe));
        }
        auto next=std::lower_bound(index.rewards.begin(),index.rewards.end(),id,[](const auto& a,uint32_t key){return a.item<key;});
        for(;next!=index.rewards.end()&&next->item==id;++next){
            reward.Bind(1,next->id);reward.Bind(2,next->ordinal);reward.Bind(3,id);
            if(reward.Step()){
                RewardRoute row{next->id,id,next->ordinal,reward.Text(0),{}};
                if(!reward.IsNull(1))row.quantity=reward.Integer(1);
                out.rewards.push_back(std::move(row));
            }
            reward.Reset();
        }
    }
    std::sort(out.recipes.begin(),out.recipes.end(),[](const auto& a,const auto& b){return a.recipeId<b.recipeId;});
    std::sort(out.rewards.begin(),out.rewards.end(),[](const auto& a,const auto& b){return std::tie(a.achievementId,a.ordinal)<std::tie(b.achievementId,b.ordinal);});
}
// Shared item-output and reward evidence for both skin and item selections.
inline void ReadAssociatedRoutes(Database::Connection& db,Discovery& out,const ReverseIndex* index=nullptr){
    if(index){ReadIndexedRoutes(db,out,*index);return;}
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
            if(out.items.count(id)){
                RecipeRoute recipe{q.Text(0),id,q.Integer(2),{}, {},false};
                ReadRecipeComponents(db,recipe);
                out.recipes.push_back(std::move(recipe));
            }
        }
    }
    if(!out.items.empty()){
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
}
inline Discovery ReadItemRows(Database::Connection& db,uint32_t id,const ReverseIndex* index=nullptr){
    Discovery out;if(!id)return out;
    auto& item=out.items[id];item.id=id;
    auto q=db.Prepare("SELECT name,type,rarity,chat_link FROM reference_items WHERE id=?");
    q.Bind(1,id);
    if(q.Step()){item.name=q.Text(0);item.type=q.Text(1);item.rarity=q.Text(2);item.chatLink=q.Text(3);}
    q.Reset();
    ReadAssociatedRoutes(db,out,index);return out;
}
// Caller owns a coherent read transaction. Independently known facts remain
// useful without complete item, recipe or achievement coverage.
inline Discovery ReadRows(Database::Connection& db,uint32_t skin,const ReverseIndex* index=nullptr){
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
    if(index){
        auto q=db.Prepare("SELECT id,name,type,rarity,chat_link FROM reference_items WHERE id=?");
        auto first=std::lower_bound(index->skins.begin(),index->skins.end(),skin,[](const auto& a,uint32_t key){return a.skin<key;});
        for(;first!=index->skins.end()&&first->skin==skin;++first){
            q.Bind(1,first->item);if(q.Step())add(q,first->direct,!first->direct);q.Reset();
        }
    }else{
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
    }
    {
        auto q=db.Prepare("SELECT item_id FROM commerce_skin_items WHERE skin_id=? ORDER BY item_id");
        q.Bind(1,skin);
        while(q.Step())out.marketCandidates.insert(static_cast<uint32_t>(q.Integer(0)));
    }
    ReadAssociatedRoutes(db,out,index);
    return out;
}
// Reverse the same typed deterministic association rules for a bounded
// set of known sold items. No catalog-wide item scan or name matching.
inline std::set<uint32_t> AssociatedSkins(uint32_t defaultSkin,const std::string& type,const CommerceMapping::Json& details){
    std::set<uint32_t> out;
    if(defaultSkin)out.insert(defaultSkin);
    if(type=="Consumable")try{CommerceMapping::VisitUnlockSkins(details,[&](uint32_t skin){if(skin)out.insert(skin);});}
    catch(const CommerceMapping::Json::exception&){}
    return out;
}
inline std::set<uint32_t> ReadAssociatedSkins(Database::Connection& db,uint32_t item){
    std::set<uint32_t> out;if(!item)return out;
    auto q=db.Prepare("SELECT default_skin,type,details FROM reference_items WHERE id=?");
    q.Bind(1,item);
    if(q.Step()){
        const auto id=!q.IsNull(0)&&q.Integer(0)>0&&q.Integer(0)<=UINT32_MAX?static_cast<uint32_t>(q.Integer(0)):0;
        return AssociatedSkins(id,q.Text(1),q.IsNull(2)?CommerceMapping::Json{}:CommerceMapping::Json::parse(q.Text(2),nullptr,false));
    }
    return out;
}
// Bounded bulk ID lookup. Compile once, bind in fixed-size batches;
 // only known sold items are read, no per-skin query or graph traversal.
inline std::map<uint32_t,std::set<uint32_t>> ReadAssociatedSkins(Database::Connection& db,const std::set<uint32_t>& items){
    std::map<uint32_t,std::set<uint32_t>> out;
    if(items.empty())return out;
    constexpr size_t batchSize=128;
    std::string sql="SELECT id,default_skin,type,details FROM reference_items WHERE id IN (";
    for(size_t i=0;i<batchSize;++i){if(i)sql+=",";sql+="?";}sql+=")";
    auto q=db.Prepare(sql.c_str());
    auto it=items.begin();
    while(it!=items.end()){
        for(size_t i=0;i<batchSize;++i){
            q.Bind(static_cast<int>(i+1),it==items.end()?0:*it++);
        }
        while(q.Step()){
            const auto id=static_cast<uint32_t>(q.Integer(0));
            const auto skin=!q.IsNull(1)&&q.Integer(1)>0&&q.Integer(1)<=UINT32_MAX?static_cast<uint32_t>(q.Integer(1)):0;
            out.emplace(id,AssociatedSkins(skin,q.Text(2),q.IsNull(3)?CommerceMapping::Json{}:CommerceMapping::Json::parse(q.Text(3),nullptr,false)));
        }
        q.Reset();
    }
    return out;
}
// A complete exact-name candidate group can establish a skin-level route
// without asserting which equipment variant is sold.
inline WikiReference::SkinPageProofs ReadSkinPageProofs(Database::Connection& db,const std::set<std::string>& names,
        const std::map<uint32_t,std::set<uint32_t>>* known=nullptr,uint32_t selected=0){
    WikiReference::CataloguePageResolver resolver(db);
    std::map<std::string,WikiReference::CataloguePageProof> groups;
    std::set<uint32_t> ids;
    for(const auto& name:names){
        auto proof=resolver.Read(EntityType::Item,name);
        if(proof.ids.empty()||proof.observed<=0)continue;
        if(!known)ids.insert(proof.ids.begin(),proof.ids.end());
        groups.emplace(name,std::move(proof));
    }
    auto local=known?std::map<uint32_t,std::set<uint32_t>>{}:ReadAssociatedSkins(db,ids);
    const auto& links=known?*known:local;
    WikiReference::SkinPageProofs out;
    for(auto& [name,proof]:groups){
        uint32_t skin=0;bool valid=true;
        for(auto id:proof.ids){
            const auto it=links.find(id);
            if(it==links.end()||it->second.size()!=1||(skin&&skin!=*it->second.begin())){
                valid=false;break;
            }
            skin=*it->second.begin();
        }
        if(valid&&skin&&(!selected||selected==skin))out.emplace(name,WikiReference::SkinPageProof{skin,std::move(proof.ids),proof.observed});
    }
    return out;
}
inline WikiReference::SkinPageProofs ReadShoppingSkinPages(Database::Connection& db,
        const std::map<uint32_t,std::set<uint32_t>>& links){
    std::set<std::string> names;
    auto q=db.Prepare("SELECT id,name FROM reference_items WHERE complete=1 AND verified_at>0");
    while(q.Step())if(links.count(static_cast<uint32_t>(q.Integer(0))))names.insert(q.Text(1));
    return ReadSkinPageProofs(db,names,&links);
}
// For background/explicit demand consumers only; never call from ordinary
// rendering. Absence is distinct from an observed empty set. Exceptions
// remain visible to the caller; no failed read can become successful evidence.
inline std::optional<Discovery> ReadCached(const std::string& root,uint32_t id,bool skin=true){
    if(root.empty()||!id)return std::nullopt;
    std::lock_guard<std::mutex> lock(Cache::PublicCacheMutex());
    const auto path=Storage::Paths(root).PublicCache();
    if(!std::filesystem::exists(path))return std::nullopt;
    return Cache::WithPublicCache(path,Database::Connection::OpenMode::Existing,[&](Database::Connection& db){
        Database::Transaction tx(db,Database::Transaction::Mode::Read);
        struct Prepared {std::string root;uint64_t generation=0;ReverseIndex index;};
        static Prepared prepared;
        const auto generation=Cache::AcquisitionPublicGeneration();
        if(prepared.root!=root||prepared.generation!=generation)
            prepared={root,generation,BuildReverseIndex(db)};
        auto out=skin?ReadRows(db,id,&prepared.index):ReadItemRows(db,id,&prepared.index);
        if(skin){
            std::set<std::string> names;
            for(const auto& entry:out.items)if(!entry.second.name.empty())names.insert(entry.second.name);
            out.skinPages=ReadSkinPageProofs(db,names,nullptr,id);
        }
        tx.Commit();return out;
    });
}
}
