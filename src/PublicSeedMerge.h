#pragma once
// Local-first seed merge primitives. The caller owns public repository
// serialization and validated private staging. No transport, UI, private
// data, market quotes or active file replacement here.
#include "PublicSeedValidation.h"
namespace AlterEgo::PublicSeed {
// Positive complete snapshot markers come only from the shared exact-index
// writer. Validate the durable typed rows rather than infer readiness from
// age, count alone or a display name. Invalid local evidence fails closed.
inline bool HasLocalAdditionalCatalog(Database::Connection& local,const std::string& dataset){
    return AdditionalCatalog::Read(local,dataset).stamp>0;
}
inline std::set<std::string> MissingAdditionalCatalogs(Database::Connection& local,
                                                        const std::set<std::string>& required){
    std::set<std::string> missing;
    for(const auto& dataset:required)
        if(!HasLocalAdditionalCatalog(local,dataset))missing.insert(dataset);
    return missing;
}
struct AdditionalCandidateObservation {
    std::string dataset;
    Json index,rows;
    int64_t stamp=0;
    bool complete=false;
    std::map<std::string,int64_t> recordStamps;
};
// Call only with a read-only connection to an admitted private stage.
// Decode outside the live owner lock; the canonical writer revalidates the
// exact index and typed rows before committing to the local repository.
inline AdditionalCandidateObservation ReadAdditionalCandidate(Database::Connection& candidate,
    const std::string& dataset,const SeedCancellation& cancel={}){
    RequireSeed(candidate.Scalar("PRAGMA application_id")==Cache::kPublicApplicationId&&
                candidate.Scalar("PRAGMA user_version")==Cache::kPublicSchemaVersion,"Foreign seed identity");
    auto snapshot=AdditionalCatalog::Read(candidate,dataset);
    RequireSeed(snapshot.observed>0,"Missing additional candidate dataset");
    AdditionalCandidateObservation observation{dataset,Json::array(),Json::array(),snapshot.observed,snapshot.stamp>0,snapshot.recordStamps};
    for(const auto& def:snapshot.definitions){
        cancel.Checkpoint();
        auto row=AdditionalCatalog::Decode(dataset,def);
        observation.index.push_back(row.at("id"));
        observation.rows.push_back(std::move(row));
    }
    cancel.Checkpoint();return observation;
}
// Recheck completeness inside the same transaction as the canonical store:
// a local observation published since planning wins even if its clock is
// older than the candidate. An invalid/foreign destination is not replaced.
inline bool CommitMissingAdditionalCatalog(Database::Connection& local,
    const AdditionalCandidateObservation& observation,const SeedCancellation& cancel={}){
    cancel.Checkpoint();
    RequireSeed(local.Scalar("PRAGMA application_id")==Cache::kPublicApplicationId&&
                local.Scalar("PRAGMA user_version")==Cache::kPublicSchemaVersion,"Foreign local public identity");
    Database::Transaction tx(local);
    if(HasLocalAdditionalCatalog(local,observation.dataset)){tx.Commit();return false;}
    if(observation.rows.empty()){tx.Commit();return false;}
    const bool changed=AdditionalCatalog::Store(local,observation.dataset,observation.index,observation.rows,observation.stamp,observation.complete,&observation.recordStamps);
    cancel.Checkpoint();tx.Commit();return changed;
}

// Base catalogs use the same transaction-level writers as direct retrieval.
// A per-ID metadata capture is not evidence of whole-catalog completeness.
// Seed-only complete markers are local (never admissible in a candidate).
inline constexpr std::array<const char*,14> BaseDatasets{{"items","skills","traits","specializations","itemstats","colors","skins","achievements","achievement_groups","pets","legends","professions","currencies","vault"}};
inline bool IsBaseDataset(const std::string& key){
    return std::find(BaseDatasets.begin(),BaseDatasets.end(),key)!=BaseDatasets.end();
}
inline std::string SeedCompleteKey(const std::string& key){return "seed_complete_"+key;}
inline bool PositiveRows(Database::Connection& db,const std::string& key,const char* sql){
    return PublicCatalog::Fresh(db,key)>0&&db.Scalar(sql)>0;
}
// A verified names index is independent of definition coverage. Recheck the
// actual IDs, including newer locally discovered names, on every readiness test.
inline bool HasVerifiedAchievementCoverage(Database::Connection& db){
    return PositiveRows(db,"ach_name_index_verified","SELECT count(*) FROM achievement_names")&&
        db.Scalar("SELECT count(*) FROM achievement_names n WHERE NOT EXISTS(SELECT 1 FROM achievement_definitions d WHERE d.id=n.id)")==0;
}
inline bool HasLocalBaseCatalog(Database::Connection& db,const std::string& key){
    using PublicCatalog::Fresh;
    if(key=="items")return PositiveRows(db,"public_item_discovery","SELECT count(*) FROM public_item_index")&&
        Fresh(db,"public_upgrades")>0&&db.Scalar("SELECT count(DISTINCT kind) FROM public_upgrade_items")==5&&
        PositiveRows(db,"commerce_item_map","SELECT count(*) FROM commerce_skin_items");
    if(key=="pets")return PositiveRows(db,"public_pets","SELECT count(*) FROM public_pets");
    if(key=="legends")return PositiveRows(db,"public_legends","SELECT count(*) FROM public_legends");
    if(key=="vault")return PositiveRows(db,"public_vault","SELECT count(*) FROM public_vault_objectives");
    if(key=="professions"){
        for(const auto& name:ProfessionMetadata::Names())
            if(Fresh(db,ProfessionMetadata::Key(name))<=0||!ProfessionMetadata::Read(db,name))return false;
        return true;
    }
    if(key=="itemstats")return Fresh(db,"public_stats")>0&&db.Scalar("SELECT count(*) FROM reference_itemstats")>0;
    if(key=="colors")return Fresh(db,"public_dyes")>0&&db.Scalar("SELECT count(*) FROM reference_dyes")>0;
    if(key=="skins")return PositiveRows(db,"public_skins","SELECT count(*) FROM skins WHERE catalog=1")&&Fresh(db,"skin_catalog")>0;
    if(key=="achievement_groups")return PositiveRows(db,"ach_groups","SELECT count(*) FROM achievement_groups")&&db.Scalar("SELECT count(*) FROM achievement_categories")>0;
    if(key=="achievements")return HasVerifiedAchievementCoverage(db);
    if(key=="currencies")return PositiveRows(db,SeedCompleteKey(key),"SELECT count(*) FROM native_currencies WHERE icon_known=1");
    if(key=="skills")return PositiveRows(db,SeedCompleteKey(key),"SELECT count(*) FROM reference_skills");
    if(key=="traits")return PositiveRows(db,SeedCompleteKey(key),"SELECT count(*) FROM reference_traits");
    if(key=="specializations")return PositiveRows(db,SeedCompleteKey(key),"SELECT count(*) FROM reference_specializations");
    throw std::runtime_error("Unknown base seed catalog");
}
inline std::set<std::string> MissingCatalogs(Database::Connection& db,const std::set<std::string>& required){
    std::set<std::string> missing;
    for(const auto& key:required){
        const bool ready=AdditionalCatalog::Supported(key)?HasLocalAdditionalCatalog(db,key):HasLocalBaseCatalog(db,key);
        if(!ready)missing.insert(key);
    }
    return missing;
}
inline Cache::ReferenceDataset BaseReference(const std::string& key){
    using D=Cache::ReferenceDataset;
    if(key=="skills")return D::Skills;
    if(key=="traits")return D::Traits;
    if(key=="specializations")return D::Specializations;
    if(key=="itemstats")return D::ItemStats;
    if(key=="colors")return D::Dyes;
    throw std::runtime_error("Unknown base reference catalog");
}
inline std::map<uint32_t,int64_t> CandidateWatermarks(Database::Connection& db,const std::string& key){
    std::map<uint32_t,int64_t> out;
    auto q=db.Prepare("SELECT id,request_at FROM reference_record_watermarks WHERE dataset=?");q.Bind(1,key);
    while(q.Step())out.emplace(Cache::ReferenceId(Json(q.Integer(0))),q.Integer(1));
    return out;
}
struct BaseCandidateObservation {
    std::string dataset;
    bool complete=true;
    int64_t catalogStamp=0;
    Json rows=Json::array(),mapping=Json::object(),index=Json::array();
    std::map<uint32_t,int64_t> stamps;
    std::map<std::string,int64_t> marks;
    std::vector<ProfessionMetadata::Record> professions;
    std::vector<PublicCatalog::Pet> pets;
    std::vector<PublicCatalog::Legend> legends;
    std::map<uint32_t,PublicCatalog::Objective> objectives;
};
// Decode only the requested dataset from the admitted private stage. The
// source has already passed exact coverage/schema/typed validation.
inline BaseCandidateObservation ReadBaseCandidate(Database::Connection& source,const std::string& key,
                                                   const SeedCancellation& cancel={},bool complete=true){
    RequireSeed(IsBaseDataset(key),"Unknown base seed catalog");
    RequireSeed(source.Scalar("PRAGMA application_id")==Cache::kPublicApplicationId&&
        source.Scalar("PRAGMA user_version")==Cache::kPublicSchemaVersion,"Foreign seed identity");
    BaseCandidateObservation out;out.dataset=key;out.complete=complete;
    auto mark=[&](const std::string& name){auto stamp=PublicCatalog::Fresh(source,name);RequireSeed(stamp>0,"Missing candidate success stamp");out.marks.emplace(name,stamp);};
    cancel.Checkpoint();
    if(key=="items"){
        out.rows=Cache::ReadItemRows(source,Cache::ItemDataset::Details,true);
        auto ids=source.Prepare("SELECT id FROM public_item_index ORDER BY id");
        while(ids.Step()){cancel.Checkpoint();out.index.push_back(ids.Integer(0));}
        out.mapping={{"version",2},{"skins",Json::object()},{"names",Json::object()},{"vendors",Json::object()}};
        auto skins=source.Prepare("SELECT skin_id,item_id FROM commerce_skin_items ORDER BY skin_id,ordinal");
        while(skins.Step())out.mapping["skins"][std::to_string(skins.Integer(0))].push_back(skins.Integer(1));
        auto names=source.Prepare("SELECT i.id,i.name FROM commerce_item_name_ids m JOIN reference_items i ON i.id=m.item_id");
        while(names.Step())out.mapping["names"][std::to_string(names.Integer(0))]=names.Text(1);
        auto vendors=source.Prepare("SELECT skin_id,copper FROM commerce_vendor_prices");
        while(vendors.Step())out.mapping["vendors"][std::to_string(vendors.Integer(0))]=vendors.Integer(1);
        if(complete)for(const char* name:{"public_item_discovery","public_upgrades","commerce_item_map"})mark(name);
    }else if(key=="pets"||key=="legends"||key=="vault"){
        auto snapshot=PublicCatalog::Read(source);
        if(key=="pets")out.pets=std::move(snapshot.pets);
        else if(key=="vault")out.objectives=std::move(snapshot.objectives);
        else {
            out.legends=std::move(snapshot.legends);
            std::set<uint32_t> swaps;for(const auto& legend:out.legends)swaps.insert(legend.swap);
            auto rows=Cache::ReadReferenceRows(source,Cache::ReferenceDataset::Skills);
            for(auto& row:rows)if(swaps.count(Cache::ReferenceId(row.at("id"))))out.rows.push_back(std::move(row));
            out.stamps=CandidateWatermarks(source,"skill_cache");
        }
        auto observed=CandidateWatermarks(source,"public_"+key);
        if(!observed.empty())out.catalogStamp=observed.begin()->second;
        if(complete)mark("public_"+key);
    }else if(key=="professions"){
        for(const auto& name:ProfessionMetadata::Names()){
            auto row=ProfessionMetadata::Read(source,name);if(!row){RequireSeed(!complete,"Missing candidate profession");continue;}
            row->extras=ProfessionMetadata::ReadExtras(source,name);
            out.professions.push_back(std::move(*row));mark(ProfessionMetadata::Key(name));
        }
    }else if(key=="currencies"){
        auto q=source.Prepare("SELECT id,name,description,sort_order,icon FROM native_currencies ORDER BY id");
        while(q.Step())out.rows.push_back({{"id",q.Integer(0)},{"name",q.Text(1)},{"description",q.Text(2)},{"order",q.Integer(3)},{"icon",q.Text(4)}});
        out.stamps=CandidateWatermarks(source,"native_currencies");
    }else if(key=="skins"){
        auto q=source.Prepare("SELECT id,common_verified_at FROM skins WHERE catalog=1 ORDER BY id");
        while(q.Step()){
            cancel.Checkpoint();const auto id=Cache::ReferenceId(Json(q.Integer(0)));
            auto row=Cache::CommittedSkin(source,id);ReferenceExtras::Merge(row,Cache::ReadSkinExtras(source,id));
            out.rows.push_back(std::move(row));out.stamps.emplace(id,q.Integer(1));
        }
        if(complete){mark("skin_catalog");mark("public_skins");}
    }else if(key=="achievement_groups"){
        out.mapping=Cache::ReadCatalogRows(source,Cache::AchievementDataset::Groups,0);if(complete)mark("ach_groups");
    }else if(key=="achievements"){
        auto definitions=Cache::ReadCatalogRows(source,Cache::AchievementDataset::Definitions,0);
        for(auto& row:definitions)out.rows.push_back(std::move(row));
        out.stamps=CandidateWatermarks(source,Cache::AchievementDefinitionWatermark);
        if(complete)mark("ach_name_index_verified");
    }else{
        const auto d=BaseReference(key);out.rows=Cache::ReadReferenceRows(source,d);
        out.stamps=CandidateWatermarks(source,Cache::ReferenceName(d));
        if(complete&&key=="itemstats")mark("public_stats");
        if(complete&&key=="colors")mark("public_dyes");
    }
    cancel.Checkpoint();return out;
}
// Group exact original request times to share the writer's batch path.
template<class Writer>
inline void MergeStampedRows(const BaseCandidateObservation& observation,const SeedCancellation& cancel,Writer writer){
    std::map<int64_t,Json> batches;
    for(const auto& row:observation.rows){
        cancel.Checkpoint();const auto stamp=observation.stamps.at(Cache::ReferenceId(row.at("id")));
        auto& batch=batches[stamp];if(batch.is_null())batch=Json::array();
        batch.push_back(row);
        if(batch.size()>=BatchLimit){writer(batch,stamp);batch.clear();}
    }
    for(const auto& [stamp,batch]:batches){cancel.Checkpoint();if(!batch.empty())writer(batch,stamp);}
}
inline void MergeBaseItems(Database::Connection& local,const BaseCandidateObservation& o,const SeedCancellation& cancel){
    using PublicCatalog::Fresh;
    // Independent discovery, upgrade and mapping completeness: never replace
    // one complete local projection just because another is missing.
    const bool indexReady=PositiveRows(local,"public_item_discovery","SELECT count(*) FROM public_item_index");
    const bool upgradesReady=Fresh(local,"public_upgrades")>0&&local.Scalar("SELECT count(DISTINCT kind) FROM public_upgrade_items")==5;
    const bool mapReady=PositiveRows(local,"commerce_item_map","SELECT count(*) FROM commerce_skin_items");
    auto batch=Json::array();Cache::ItemRequestStamps stamps;int64_t latest=0;
    auto flush=[&]{
        if(batch.empty())return;
        Cache::StoreItemSnapshot(local,Cache::ItemDataset::Details,batch,latest,&stamps);
        batch.clear();stamps.clear();latest=0;
    };
    for(const auto& row:o.rows){
        cancel.Checkpoint();const auto stamp=row.at("verified_at").get<int64_t>();
        stamps.emplace(Cache::ReferenceId(row.at("id")),stamp);latest=std::max(latest,stamp);batch.push_back(row);
        if(batch.size()>=BatchLimit)flush();
    }
    flush();
    if(!o.complete)return;
    const auto sourceIds=SeedIds(o.index);
    if(!indexReady){
        local.Exec("DELETE FROM public_item_index");
        auto q=local.Prepare("INSERT INTO public_item_index VALUES(?)");
        for(auto id:sourceIds){cancel.Checkpoint();q.Bind(1,id);q.Execute();q.Reset();}
        PublicCatalog::Mark(local,"public_item_discovery",o.marks.at("public_item_discovery"));
    }
    // A newer complete local opening index may include IDs the seed never
    // observed. Neither upgrade discovery nor Commerce acquisition mapping
    // can claim complete coverage of that local index from the older seed.
    std::set<uint32_t> ids;
    {auto q=local.Prepare("SELECT id FROM public_item_index");
    while(q.Step())ids.insert(Cache::ReferenceId(Json(q.Integer(0))));}
    const bool coversLocalIndex=std::includes(sourceIds.begin(),sourceIds.end(),ids.begin(),ids.end());
    if(!upgradesReady){
        if(coversLocalIndex){
            local.Exec("DELETE FROM public_upgrade_items");
            auto put=local.Prepare("INSERT INTO public_upgrade_items VALUES(?,?)");
            PublicCatalog::StoredKindReader storedKind(local);
            for(auto id:ids){
                cancel.Checkpoint();const auto kind=storedKind.Read(id);
                if(kind.empty())continue;
                put.Bind(1,id);put.Bind(2,kind);put.Execute();put.Reset();
            }
            if(local.Scalar("SELECT count(DISTINCT kind) FROM public_upgrade_items")==5)
                PublicCatalog::Mark(local,"public_upgrades",o.marks.at("public_upgrades"));
        }
    }
    if(!mapReady&&coversLocalIndex)Cache::StoreCommerceMapping(local,o.mapping,o.marks.at("commerce_item_map"));
}
inline bool CommitMissingBaseCatalog(Database::Connection& local,const BaseCandidateObservation& o,
                                     const SeedCancellation& cancel={}){
    cancel.Checkpoint();
    RequireSeed(local.Scalar("PRAGMA application_id")==Cache::kPublicApplicationId&&
        local.Scalar("PRAGMA user_version")==Cache::kPublicSchemaVersion,"Foreign local public identity");
    Database::Transaction tx(local);
    const auto& key=o.dataset;
    if(HasLocalBaseCatalog(local,key)){tx.Commit();return false;}
    auto mark=[&](const std::string& name){PublicCatalog::MarkAttempt(local,name,o.marks.at(name));};
    if(key=="items")MergeBaseItems(local,o,cancel);
    else if(key=="pets"){if(!o.pets.empty())PublicCatalog::StorePets(local,o.pets,o.catalogStamp/1000000,o.complete,o.catalogStamp);}
    else if(key=="vault"){if(!o.objectives.empty())PublicCatalog::StoreObjectives(local,o.objectives,o.catalogStamp/1000000,o.complete,o.catalogStamp);}
    else if(key=="legends"){
        MergeStampedRows(o,cancel,[&](const Json& rows,int64_t stamp){Cache::StoreReferenceObservations(local,Cache::ReferenceDataset::Skills,rows,stamp);});
        auto legends=o.legends;
        auto q=local.Prepare("SELECT name,icon FROM reference_skills WHERE id=?");
        for(auto& legend:legends){
            q.Bind(1,legend.swap);RequireSeed(q.Step(),"Missing committed invocation");
            legend.name=q.Text(0);legend.icon=q.Text(1);q.Reset();
        }
        if(!legends.empty())PublicCatalog::StoreLegends(local,legends,o.catalogStamp/1000000,o.complete,o.catalogStamp);
    }else if(key=="professions"){
        for(const auto& row:o.professions){
            cancel.Checkpoint();const auto name=ProfessionMetadata::Key(row.id);
            if(PublicCatalog::Fresh(local,name)>0&&ProfessionMetadata::Read(local,row.id))continue;
            ProfessionMetadata::Store(local,row,o.marks.at(name));
        }
    }else if(key=="currencies"){
        MergeStampedRows(o,cancel,[&](const Json& rows,int64_t stamp){NativeInventory::StoreCurrencyRows(local,rows,stamp);});
        if(o.complete&&!o.stamps.empty())PublicCatalog::Mark(local,SeedCompleteKey(key),o.stamps.begin()->second/1000000);
    }else if(key=="skins"){
        Cache::SkinRequestStamps stamps(o.stamps.begin(),o.stamps.end());
        auto batch=Json::array();
        for(const auto& row:o.rows){
            cancel.Checkpoint();batch.push_back(row);
            if(batch.size()>=BatchLimit){Cache::StoreSkinRows(local,Cache::SkinProjection::Catalog,batch,&stamps);batch.clear();}
        }
        if(!batch.empty())Cache::StoreSkinRows(local,Cache::SkinProjection::Catalog,batch,&stamps);
        if(o.complete){mark("skin_catalog");mark("public_skins");}
    }else if(key=="achievement_groups"){
        Cache::StoreGroupObservation(local,o.mapping,o.complete?o.marks.at("ach_groups"):0,o.complete,true);
    }else if(key=="achievements"){
        // A verified local name index is independent of definition coverage.
        const auto localIndex=PublicCatalog::Fresh(local,"ach_name_index_verified");
        const auto priorNames=Cache::ReadCatalogRows(local,Cache::AchievementDataset::Names,0);
        const bool newerNames=!o.complete||PublicCatalog::Fresh(local,"ach_name_index")>o.marks.at("ach_name_index_verified");
        MergeStampedRows(o,cancel,[&](const Json& rows,int64_t stamp){
            auto definitions=Json::object();
            for(const auto& row:rows)definitions[std::to_string(Cache::ReferenceId(row.at("id")))]=row;
            Cache::StoreAchievementObservations(local,definitions,stamp);
        });
        if(localIndex>0||newerNames){
            auto names=localIndex>0?priorNames:Cache::ReadCatalogRows(local,Cache::AchievementDataset::Names,0);
            if(!localIndex)names.update(priorNames);
            Cache::WriteCatalogRows(local,Cache::AchievementDataset::Names,names);
        }
        if(o.complete&&!localIndex)mark("ach_name_index_verified");
        if(o.complete&&HasVerifiedAchievementCoverage(local))
            PublicCatalog::Mark(local,SeedCompleteKey(key),o.marks.at("ach_name_index_verified"));
    }else{
        const auto d=BaseReference(key);
        MergeStampedRows(o,cancel,[&](const Json& rows,int64_t stamp){Cache::StoreReferenceObservations(local,d,rows,stamp);});
        if(!o.complete){}
        else if(key=="itemstats")mark("public_stats");
        else if(key=="colors")mark("public_dyes");
        else {
            int64_t oldest=0;for(const auto& [id,stamp]:o.stamps){(void)id;if(!oldest||stamp<oldest)oldest=stamp;}
            PublicCatalog::Mark(local,SeedCompleteKey(key),oldest/1000000);
        }
    }
    cancel.Checkpoint();tx.Commit();return true;
}
}
