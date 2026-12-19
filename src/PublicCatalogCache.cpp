#include "PublicCatalogCache.h"
#include "AdditionalCatalogStore.h"
#include "UntrustedInput.h"

namespace AlterEgo::PublicCatalog {
PublicSource::Normalized NormalizeItems(const Json& rows,const std::set<uint32_t>& expected,bool requireFlags){
    return PublicSource::Normalize("items",&expected,rows,[](const Json& id){return Id(id);},[&](const Json& row){
        (void)ItemIdentity(row);
        for(const auto* key:{"icon","rarity","type","description","chat_link"})if(row.contains(key))(void)row.at(key).get<std::string>();
        if(row.contains("default_skin"))(void)Cache::ReferenceId(row.at("default_skin"));
        if(row.contains("details")&&!row.at("details").is_null()&&!row.at("details").is_object())
            throw std::runtime_error("Invalid item details");
        (void)ReferenceExtras::ProjectItem(row);
        if(requireFlags||row.contains("flags"))(void)NativeInventory::ParseFlags(row.at("flags"));
        if(requireFlags||row.contains("type"))(void)Kind(row);
        return row;
    });
}

void StoreUpgrades(Database::Connection& db,const std::set<uint32_t>& ids,const Json& rows,int64_t stamp,
                          const Cache::ItemRequestStamps* requestStamps,Json* accepted) {
    if(ids.empty()||!rows.is_array()||rows.empty())throw std::runtime_error("Empty upgrade catalog");
    const auto previousCount=db.Scalar("SELECT count(*) FROM public_item_index");
    if(previousCount>0&&static_cast<int64_t>(ids.size())<previousCount*9/10)
        throw std::runtime_error("Unexpectedly truncated item index");
    if(stamp<Fresh(db,"public_upgrades"))throw std::runtime_error("Older upgrade catalog");
    std::set<uint32_t> seen;std::set<std::string> kinds;
    for(const auto& row:rows) {
        auto id=ItemIdentity(row);auto kind=Kind(row);
        if(!ids.count(id)||kind.empty()||!seen.insert(id).second)
            throw std::runtime_error("Invalid upgrade catalog row");
        kinds.insert(kind);
    }
    if(kinds.size()!=5)throw std::runtime_error("Incomplete upgrade categories");
    Cache::StoreItemSnapshot(db,Cache::ItemDataset::Details,rows,requestStamps?Cache::ReferenceSnapshotTime():stamp*1000000,requestStamps,accepted);
    db.Exec("DELETE FROM public_upgrade_items; DELETE FROM public_item_index;");
    auto item=db.Prepare("INSERT INTO public_upgrade_items VALUES(?,?)");
    StoredKindReader storedKind(db);
    for(const auto& row:rows){const auto id=Id(row.at("id"));const auto kind=storedKind.Read(id);if(kind.empty())continue;item.Bind(1,id);item.Bind(2,kind);item.Execute();item.Reset();}
    if(db.Scalar("SELECT count(DISTINCT kind) FROM public_upgrade_items")!=5)throw std::runtime_error("Incomplete durable upgrade categories");
    auto index=db.Prepare("INSERT INTO public_item_index VALUES(?)");
    for(auto id:ids){index.Bind(1,id);index.Execute();index.Reset();}
    Mark(db,"public_upgrades",stamp);
    Mark(db,"public_item_discovery",stamp);
}

void StoreIncrementalItems(Database::Connection& db,const std::set<uint32_t>& index,
                                  const Json& rows,bool discover,bool refresh,int64_t stamp,
                                  const Cache::ItemRequestStamps* requestStamps,Json* accepted) {
    std::set<uint32_t> previous,known;
    auto old=db.Prepare("SELECT id FROM public_item_index");
    while(old.Step())previous.insert(static_cast<uint32_t>(old.Integer(0)));
    auto up=db.Prepare("SELECT id FROM public_upgrade_items");
    while(up.Step())known.insert(static_cast<uint32_t>(up.Integer(0)));
    if(previous.empty()||index.empty()||index.size()<previous.size()*9/10)
        throw std::runtime_error("Incomplete public item index");
    if((discover&&stamp<Fresh(db,"public_item_discovery"))||(refresh&&stamp<Fresh(db,"public_upgrades")))
        throw std::runtime_error("Older item refresh");
    ValidateBatch(rows,PlanItems(index,previous,known,discover,refresh));
    if(!rows.empty())Cache::StoreItemSnapshot(db,Cache::ItemDataset::Details,rows,Cache::ReferenceSnapshotTime(),requestStamps,accepted);
    auto put=db.Prepare("INSERT INTO public_upgrade_items VALUES(?,?) ON CONFLICT(id) DO UPDATE SET kind=excluded.kind");
    auto remove=db.Prepare("DELETE FROM public_upgrade_items WHERE id=?");
    StoredKindReader storedKind(db);
    for(const auto& row:rows){
        const auto id=Id(row.at("id"));const auto kind=storedKind.Read(id);
        if(kind.empty()){remove.Bind(1,id);remove.Execute();remove.Reset();}
        else{put.Bind(1,id);put.Bind(2,kind);put.Execute();put.Reset();}
    }
    if(discover){
        db.Exec("DELETE FROM public_item_index");
        auto add=db.Prepare("INSERT INTO public_item_index VALUES(?)");
        for(auto id:index){add.Bind(1,id);add.Execute();add.Reset();}
        db.Exec("DELETE FROM public_upgrade_items WHERE id NOT IN (SELECT id FROM public_item_index)");
        Mark(db,"public_item_discovery",stamp);
    }
    if(db.Scalar("SELECT count(DISTINCT kind) FROM public_upgrade_items")!=5)
        throw std::runtime_error("Incomplete upgrade categories");
    if(refresh)Mark(db,"public_upgrades",stamp);
}

bool StoreImportedItemCoverage(Database::Connection& db,const std::set<uint32_t>& index,
    int64_t discovery,int64_t upgrades){
    if(index.empty()||discovery<=0||upgrades<=0||upgrades>discovery)
        throw std::runtime_error("Invalid imported item coverage");
    const auto oldDiscovery=Fresh(db,"public_item_discovery"),oldUpgrades=Fresh(db,"public_upgrades");
    std::set<uint32_t> prior;
    auto old=db.Prepare("SELECT id FROM public_item_index");while(old.Step())prior.insert(Id(Json(old.Integer(0))));
    // The exact index is a snapshot. Retain a newer/equal local membership;
    // an older seed cannot claim completeness for different newer IDs.
    if(!prior.empty()&&oldDiscovery>=discovery&&prior!=index)return false;
    // Require every member's complete definition before publishing readiness.
    auto exists=db.Prepare("SELECT complete FROM reference_items WHERE id=?");
    for(auto id:index){exists.Bind(1,id);const bool valid=exists.Step()&&exists.Integer(0)==1;exists.Reset();
        if(!valid)throw std::runtime_error("Missing committed item definition");}
    // Reconcile derived upgrade membership from the committed definitions,
    // including fresher local records. This never rewrites those definitions.
    std::map<uint32_t,std::string> kinds;
    auto rows=db.Prepare("SELECT id,type,details FROM reference_items WHERE complete=1 AND type IN ('Relic','UpgradeComponent')");
    while(rows.Step()){
        const auto id=Id(Json(rows.Integer(0)));if(!index.count(id))continue;
        Json row={{"type",rows.Text(1)}};
        if(row.at("type")=="UpgradeComponent"&&!rows.IsNull(2))row["details"]=Untrusted::Parse(rows.Text(2),Untrusted::PublicApi);
        auto kind=Kind(row);if(!kind.empty())kinds.emplace(id,std::move(kind));
    }
    std::set<std::string> categories;for(const auto& [id,kind]:kinds){(void)id;categories.insert(kind);}
    if(categories.size()!=5)throw std::runtime_error("Incomplete durable upgrade categories");
    if(prior!=index){
        db.Exec("DELETE FROM public_item_index");
        auto put=db.Prepare("INSERT INTO public_item_index VALUES(?)");for(auto id:index){put.Bind(1,id);put.Execute();put.Reset();}
    }
    std::map<uint32_t,std::string> priorKinds;
    auto oldKinds=db.Prepare("SELECT id,kind FROM public_upgrade_items");
    while(oldKinds.Step())priorKinds.emplace(Id(Json(oldKinds.Integer(0))),oldKinds.Text(1));
    if(priorKinds!=kinds){
        db.Exec("DELETE FROM public_upgrade_items");
        auto put=db.Prepare("INSERT INTO public_upgrade_items VALUES(?,?)");
        for(const auto& [id,kind]:kinds){put.Bind(1,id);put.Bind(2,kind);put.Execute();put.Reset();}
    }
    Mark(db,"public_item_discovery",std::max(oldDiscovery,discovery));
    Mark(db,"public_upgrades",std::max(oldUpgrades,upgrades));
    return true;
}

std::map<uint32_t,Objective> ParseObjectives(const Json& rows) {
    if(!rows.is_array()||rows.empty())throw std::runtime_error("Empty Vault catalog");
    std::map<uint32_t,Objective> out;
    for(const auto& row:rows) {
        Objective o{row.at("title").get<std::string>(),row.at("track").get<std::string>(),row.at("acclaim").get<int64_t>()};
        if(!row.at("acclaim").is_number_integer()||o.acclaim<0||
           !out.emplace(Id(row.at("id")),std::move(o)).second)throw std::runtime_error("Invalid Vault definition");
    }
    return out;
}

void StoreObjectives(Database::Connection& db,const std::map<uint32_t,Objective>& rows,int64_t stamp,bool complete,int64_t observedUs,Cache::ObservationWriteOrigin origin,bool retainCoverage) {
    if((complete&&rows.empty())||stamp<=0)throw std::runtime_error("Invalid Vault snapshot");
    if(!observedUs)observedUs=stamp*1000000;
    auto water=db.Prepare(Cache::RecordWatermarkSql);
    auto q=db.Prepare("INSERT INTO public_vault_objectives VALUES(?,?,?,?) ON CONFLICT(id) DO UPDATE SET title=excluded.title,track=excluded.track,acclaim=excluded.acclaim");
    for(const auto& [id,o]:rows){if(!Cache::ClaimRecordWatermark(water,"public_vault",id,observedUs))continue;q.Bind(1,id);q.Bind(2,o.title);q.Bind(3,o.track);q.Bind(4,o.acclaim);q.Execute();q.Reset();}
    if(origin==Cache::ObservationWriteOrigin::Live)CatalogReadiness(db,"public_vault",stamp,complete,retainCoverage);
}

std::vector<Pet> ParsePets(const Json& rows) {
    if(!rows.is_array()||rows.empty())throw std::runtime_error("Empty pet catalog");
    std::set<uint32_t> seen;std::vector<Pet> out;
    for(const auto& r:rows){
        auto id=Id(r.at("id"));auto name=r.at("name").get<std::string>();
        if(id>255||!seen.insert(id).second)throw std::runtime_error("Invalid pet");
        Pet pet{id,name,r.value("icon",std::string{})};
        const auto description=r.find("description");
        if(description!=r.end()&&!description->is_null()){
            if(!description->is_string()||description->get_ref<const std::string&>().size()>8192)
                throw std::runtime_error("Invalid pet description");
            pet.description=description->get<std::string>();
        }
        pet.skills=CompanionSkillList(r,"skills",true);
        out.push_back(std::move(pet));
    }
    return out;
}

Legend ParseLegendSource(const Json& r){
    auto code=Id(r.at("code"));auto id=r.at("id").get<std::string>();auto swap=Id(r.at("swap"));
    if(code>255||id.empty())throw std::runtime_error("Invalid legend identity");
    Legend legend{static_cast<uint8_t>(code),id,{}, {},swap};
    legend.heal=CompanionSkill(r,"heal");legend.elite=CompanionSkill(r,"elite");
    legend.utilities=CompanionSkillList(r,"utilities",false);
    return legend;
}
std::vector<Legend> ParseLegends(const Json& rows,const Json& skills) {
    if(!rows.is_array()||rows.empty()||!skills.is_array())throw std::runtime_error("Empty legend catalog");
    std::map<uint32_t,std::pair<std::string,std::string>> names;
    for(const auto& s:skills){
        auto id=Id(s.at("id"));auto name=s.at("name").get<std::string>();
        if(!names.emplace(id,std::make_pair(name,s.value("icon",std::string{}))).second)
            throw std::runtime_error("Invalid legend skill");
    }
    std::set<uint32_t> codes;std::set<std::string> ids;std::vector<Legend> out;
    for(const auto& r:rows){
        auto legend=ParseLegendSource(r);
        auto it=names.find(legend.swap);
        if(!codes.insert(legend.code).second||!ids.insert(legend.apiId).second||it==names.end())
            throw std::runtime_error("Invalid legend identity");
        legend.name=it->second.first;legend.icon=it->second.second;
        out.push_back(std::move(legend));
    }
    return out;
}

void StorePets(Database::Connection& db,const std::vector<Pet>& rows,int64_t stamp,bool complete,int64_t observedUs,Cache::ObservationWriteOrigin origin,bool retainCoverage) {
    if((complete&&rows.empty())||stamp<=0)throw std::runtime_error("Invalid pet snapshot");
    if(!observedUs)observedUs=stamp*1000000;
    auto water=db.Prepare(Cache::RecordWatermarkSql);
    auto erase=db.Prepare("DELETE FROM public_pets WHERE id=?");
    auto q=db.Prepare("INSERT INTO public_pets(id,name,icon,description,skills_known) VALUES(?,?,?,?,?)");
    auto skill=db.Prepare("INSERT INTO public_pet_skills VALUES(?,?,?)");
    for(const auto& r:rows){
        if(!Cache::ClaimRecordWatermark(water,"public_pets",r.id,observedUs))continue;
        erase.Bind(1,r.id);erase.Execute();erase.Reset();
        q.Bind(1,r.id);q.Bind(2,r.name);q.Bind(3,r.icon);
        if(r.description)q.Bind(4,*r.description);else q.BindNull(4);
        q.Bind(5,r.skills.has_value());q.Execute();q.Reset();
        if(r.skills)for(size_t i=0;i<r.skills->size();++i){
            skill.Bind(1,r.id);skill.Bind(2,static_cast<int64_t>(i));skill.Bind(3,(*r.skills)[i]);skill.Execute();skill.Reset();
        }
    }
    if(origin==Cache::ObservationWriteOrigin::Live)CatalogReadiness(db,"public_pets",stamp,complete,retainCoverage);
}

bool StoreLegends(Database::Connection& db,const std::vector<Legend>& rows,int64_t stamp,bool complete,int64_t observedUs,Cache::ObservationWriteOrigin origin,bool retainCoverage) {
    if((complete&&rows.empty())||stamp<=0)throw std::runtime_error("Invalid legend snapshot");
    if(!observedUs)observedUs=stamp*1000000;
    auto water=db.Prepare(Cache::RecordWatermarkSql);
    auto prior=db.Prepare("SELECT code,api_id FROM public_legends WHERE code=? OR api_id=?");
    auto erase=db.Prepare("DELETE FROM public_legends WHERE code=?");
    auto q=db.Prepare("INSERT INTO public_legends(code,api_id,swap_skill,name,icon,heal,elite,utilities_known) VALUES(?,?,?,?,?,?,?,?)");
    auto utility=db.Prepare("INSERT INTO public_legend_utilities VALUES(?,?,?)");
    bool conflicted=false;
    for(const auto& r:rows){
        prior.Bind(1,static_cast<int>(r.code));prior.Bind(2,r.apiId);bool conflict=false;
        while(prior.Step())if(prior.Integer(0)!=r.code||prior.Text(1)!=r.apiId)conflict=true;
        prior.Reset();if(conflict){complete=false;conflicted=true;continue;}
        if(!Cache::ClaimRecordWatermark(water,"public_legends",r.code,observedUs))continue;
        erase.Bind(1,static_cast<int>(r.code));erase.Execute();erase.Reset();
        q.Bind(1,static_cast<int>(r.code));q.Bind(2,r.apiId);q.Bind(3,r.swap);q.Bind(4,r.name);q.Bind(5,r.icon);
        if(r.heal)q.Bind(6,*r.heal);else q.BindNull(6);
        if(r.elite)q.Bind(7,*r.elite);else q.BindNull(7);
        q.Bind(8,r.utilities.has_value());q.Execute();q.Reset();
        if(r.utilities)for(size_t i=0;i<r.utilities->size();++i){
            utility.Bind(1,static_cast<int>(r.code));utility.Bind(2,static_cast<int64_t>(i));
            utility.Bind(3,(*r.utilities)[i]);utility.Execute();utility.Reset();
        }
    }
    if(origin==Cache::ObservationWriteOrigin::Live)CatalogReadiness(db,"public_legends",stamp,complete,retainCoverage&&!conflicted);
    return !conflicted;
}

Snapshot Read(Database::Connection& db) {
    Snapshot out;
    auto failures=db.Prepare("SELECT dataset,attempted_us,stage,batch_first_id FROM public_catalog_failures");
    while(failures.Step()){
        ItemCatalogFailure f{failures.Integer(1),static_cast<ItemFailureStage>(failures.Integer(2)),{}};
        if(!failures.IsNull(3))f.firstId=static_cast<uint32_t>(failures.Integer(3));
        out.itemFailures.emplace(failures.Text(0),std::move(f));
    }
    out.upgrades=Fresh(db,"public_upgrades");out.upgradeAttempt=Fresh(db,"public_upgrades_attempt");
    out.vault=Fresh(db,"public_vault");out.vaultAttempt=Fresh(db,"public_vault_attempt");
    auto ids=db.Prepare("SELECT id FROM public_item_index");while(ids.Step())out.index.insert(static_cast<uint32_t>(ids.Integer(0)));
    auto items=db.Prepare("SELECT i.id,i.name,i.description,i.details,u.kind,i.rarity,i.type FROM public_upgrade_items u JOIN reference_items i ON i.id=u.id ORDER BY i.name,i.id");
    while(items.Step()){
        const auto id=static_cast<uint32_t>(items.Integer(0));out.upgradeIds.insert(id);
        if(items.Text(1).empty())continue; // Keep discovery membership, not a blank picker entry.
        auto details=items.IsNull(3)?Json::object():Json::parse(items.Text(3));
        out.entries.push_back({items.Text(1),Summary(details,items.Text(2),items.Text(6),items.Text(5)),items.Text(4),items.Text(5),id});
    }
    auto q=db.Prepare("SELECT id,title,track,acclaim FROM public_vault_objectives");
    while(q.Step())out.objectives.emplace(static_cast<uint32_t>(q.Integer(0)),Objective{q.Text(1),q.Text(2),q.Integer(3)});
    auto pets=db.Prepare("SELECT id,name,icon,description,skills_known FROM public_pets ORDER BY name,id");
    std::map<uint32_t,std::vector<uint32_t>> petSkills,legendUtilities;
    auto ps=db.Prepare("SELECT pet_id,skill_id FROM public_pet_skills ORDER BY pet_id,ordinal");
    while(ps.Step())petSkills[static_cast<uint32_t>(ps.Integer(0))].push_back(static_cast<uint32_t>(ps.Integer(1)));
    auto ls=db.Prepare("SELECT code,skill_id FROM public_legend_utilities ORDER BY code,ordinal");
    while(ls.Step())legendUtilities[static_cast<uint32_t>(ls.Integer(0))].push_back(static_cast<uint32_t>(ls.Integer(1)));
    while(pets.Step()){
        Pet pet{static_cast<uint32_t>(pets.Integer(0)),pets.Text(1),pets.Text(2)};
        if(!pets.IsNull(3))pet.description=pets.Text(3);
        if(pets.Integer(4))pet.skills=std::move(petSkills[pet.id]);
        out.pets.push_back(std::move(pet));
    }
    auto legends=db.Prepare("SELECT code,api_id,name,icon,swap_skill,heal,elite,utilities_known FROM public_legends ORDER BY code");
    while(legends.Step()){
        Legend legend{static_cast<uint8_t>(legends.Integer(0)),legends.Text(1),legends.Text(2),legends.Text(3),static_cast<uint32_t>(legends.Integer(4))};
        if(!legends.IsNull(5))legend.heal=static_cast<uint32_t>(legends.Integer(5));
        if(!legends.IsNull(6))legend.elite=static_cast<uint32_t>(legends.Integer(6));
        if(legends.Integer(7))legend.utilities=std::move(legendUtilities[legend.code]);
        out.legends.push_back(std::move(legend));
    }
    for(const char* name:{"public_pets","public_legends","public_stats","public_dyes","public_item_discovery","public_skins"})
        out.freshness.emplace(name,std::make_pair(Fresh(db,name),Fresh(db,std::string(name)+"_attempt")));
    // Additional definitions stay SQL-owned. Publish only their successful
    // age and local attempt evidence, not a second catalog mirror.
    for(const auto& spec:AdditionalCatalog::AcquisitionSpecs)
        out.freshness.emplace(AdditionalCatalog::OwnerKey(spec.dataset),std::make_pair(AdditionalCatalog::Stamp(db,spec.dataset)/1000000,0LL));
    auto attempts=db.Prepare("SELECT dataset,saved_at FROM reference_freshness WHERE dataset LIKE 'public_additional_%_attempt'");
    while(attempts.Step()){
        const auto key=attempts.Text(0);
        constexpr size_t suffix=8;
        if(key.size()<=suffix||key.substr(key.size()-suffix)!="_attempt")continue;
        auto it=out.freshness.find(key.substr(0,key.size()-suffix));
        if(it!=out.freshness.end())it->second.second=attempts.Integer(1);
    }
    return out;
}
}
