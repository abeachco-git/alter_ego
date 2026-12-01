#include "AchievementCatalogCache.h"

namespace AlterEgo::Cache {
void WriteCatalogRows(Database::Connection& db, AchievementDataset d,const Json& data,bool replaceAll) {
    if(!data.is_object()) throw std::runtime_error("Invalid catalog snapshot");
    if(d==AchievementDataset::Names) {
        db.Exec("DELETE FROM achievement_names");
        auto q=db.Prepare("INSERT INTO achievement_names VALUES(?,?)");
        for(const auto& [key,v]:data.items()) {
            const auto id=CatalogId(key);const auto name=v.get<std::string>();
            if(!id) throw std::runtime_error("Invalid achievement name");
            q.Bind(1,id);q.Bind(2,name);q.Execute();q.Reset();
        }
    } else if(d==AchievementDataset::Definitions) {
        if(replaceAll) db.Exec("DELETE FROM achievement_definitions");
        auto remove=db.Prepare("DELETE FROM achievement_definitions WHERE id=?");
        auto q=db.Prepare("INSERT INTO achievement_definitions(id,name,description,requirement,icon_url,type,max_count,total_ap,locked_text,point_cap,tiers_known,rewards_known,bits_state) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?)");
        auto tier=db.Prepare("INSERT INTO achievement_tiers VALUES(?,?,?,?)");
        auto reward=db.Prepare("INSERT INTO achievement_rewards VALUES(?,?,?,?,?,?)");
        auto flag=db.Prepare("INSERT INTO achievement_definition_flags VALUES(?,?,?)");
        auto pre=db.Prepare("INSERT INTO achievement_prerequisites VALUES(?,?,?)");
        auto bit=db.Prepare("INSERT INTO achievement_bits VALUES(?,?,?,?,?,?)");
        for(const auto& [key,v]:data.items()) {
            const auto id=CatalogId(key);
            if(id==0 || v.at("id").get<uint32_t>()!=id) throw std::runtime_error("Invalid definition identity");
            if(!replaceAll){remove.Bind(1,id);remove.Execute();remove.Reset();}
            q.Bind(1,id);q.Bind(2,v.value("name",""));q.Bind(3,v.value("description",""));
            q.Bind(4,v.value("requirement",""));q.Bind(5,v.value("icon_url",""));q.Bind(6,v.value("type",""));
            const auto extras=AchievementDefinitions::ExtraFields(v);
            const auto maxCount=AchievementDefinitions::Nonnegative(v.value("max_count",Json(0))),totalAp=AchievementDefinitions::Nonnegative(v.value("total_ap",Json(0)));
            if(extras.contains("tiers")){
                int count=0,points=0;
                for(const auto& t:extras.at("tiers")){count=t.at("count").get<int>();points+=t.at("points").get<int>();}
                if(count!=maxCount||points!=totalAp)throw std::runtime_error("Inconsistent achievement tier totals");
            }
            q.Bind(7,maxCount);q.Bind(8,totalAp);
            if(extras.contains("locked_text"))q.Bind(9,extras.at("locked_text").get<std::string>());else q.BindNull(9);
            if(extras.contains("point_cap"))q.Bind(10,extras.at("point_cap").get<int>());else q.BindNull(10);
            const auto bits=v.contains("bits")?AchievementDefinitions::ProjectBits(v.at("bits"),false):Json(nullptr);
            q.Bind(11,int(extras.contains("tiers")));q.Bind(12,int(extras.contains("rewards")));
            q.Bind(13,bits.is_array()?1:(v.contains("bits")?2:0));q.Execute();q.Reset();
            int ordinal=0;
            for(const auto& t:extras.value("tiers",Json::array())){
                tier.Bind(1,id);tier.Bind(2,ordinal++);tier.Bind(3,t.at("count").get<int>());tier.Bind(4,t.at("points").get<int>());tier.Execute();tier.Reset();
            }
            ordinal=0;
            for(const auto& v:extras.value("rewards",Json::array())){
                reward.Bind(1,id);reward.Bind(2,ordinal++);reward.Bind(3,v.at("type").get<std::string>());
                if(v.contains("id"))reward.Bind(4,v.at("id").get<uint32_t>());else reward.BindNull(4);
                if(v.contains("count"))reward.Bind(5,v.at("count").get<int>());else reward.BindNull(5);
                if(v.contains("region"))reward.Bind(6,v.at("region").get<std::string>());else reward.BindNull(6);
                reward.Execute();reward.Reset();
            }
            ordinal=0;
            for(const auto& f:v.value("flags",Json::array())) {
                flag.Bind(1,id);flag.Bind(2,ordinal++);flag.Bind(3,f.get<std::string>());
                flag.Execute();flag.Reset();
            }
            ordinal=0;
            for(const auto& p:v.value("prerequisites",Json::array())) {
                pre.Bind(1,id);pre.Bind(2,ordinal++);pre.Bind(3,p.get<uint32_t>());
                pre.Execute();pre.Reset();
            }
            ordinal=0;
            if(bits.is_array())for(const auto& b:bits) {
                bit.Bind(1,id);bit.Bind(2,ordinal++);
                if(b.contains("type")&&!b.at("type").is_null())bit.Bind(3,b.at("type").get<std::string>());else bit.BindNull(3);
                if(b.contains("item_id")&&!b.at("item_id").is_null())bit.Bind(4,b.at("item_id").get<uint32_t>());else bit.BindNull(4);
                if(b.contains("text")&&!b.at("text").is_null())bit.Bind(5,b.at("text").get<std::string>());else bit.BindNull(5);
                bit.Bind(6,int(b.contains("type"))+2*int(b.contains("item_id"))+4*int(b.contains("text")));
                bit.Execute();bit.Reset();
            }
        }
    } else if(d==AchievementDataset::Groups) {
        if(!data.at("groups").is_array() || !data.at("categories").is_object())
            throw std::runtime_error("Invalid group/category snapshot");
        db.Exec("DELETE FROM achievement_groups; DELETE FROM achievement_categories;");
        auto group=db.Prepare("INSERT INTO achievement_groups VALUES(?,?,?,?,?)");
        auto cat=db.Prepare("INSERT INTO achievement_categories VALUES(?,?,?,?,?)");
        auto gc=db.Prepare("INSERT INTO achievement_group_categories VALUES(?,?,?)");
        auto member=db.Prepare("INSERT INTO achievement_category_members VALUES(?,?,?)");
        int order=0;
        for(const auto& g:data.at("groups")) {
            const auto id=g.at("id").get<std::string>();
            group.Bind(1,id);group.Bind(2,order++);group.Bind(3,g.value("name",""));
            group.Bind(4,g.value("description",""));group.Bind(5,g.value("order",0));group.Execute();group.Reset();
            int ordinal=0;
            for(const auto& cid:g.value("categories",Json::array())) {
                gc.Bind(1,id);gc.Bind(2,ordinal++);gc.Bind(3,cid.get<uint32_t>());gc.Execute();gc.Reset();
            }
        }
        for(const auto& [key,v]:data.at("categories").items()) {
            const auto id=CatalogId(key);
            if(v.at("id").get<uint32_t>()!=id) throw std::runtime_error("Invalid category identity");
            cat.Bind(1,id);cat.Bind(2,v.value("name",""));cat.Bind(3,v.value("description",""));
            cat.Bind(4,v.value("order",0));cat.Bind(5,v.value("icon_url",""));cat.Execute();cat.Reset();
            int ordinal=0;
            for(const auto& aid:v.value("achievements",Json::array())) {
                member.Bind(1,id);member.Bind(2,ordinal++);member.Bind(3,aid.get<uint32_t>());member.Execute();member.Reset();
            }
        }
    }
}

Json ReadCatalogRows(Database::Connection& db,AchievementDataset d,int64_t stamp,const ReferenceReadRange& range) {
    Json out=Json::object();
    if(d==AchievementDataset::Names) {
        auto q=db.Prepare(ReferenceRangeSql("SELECT id,name FROM achievement_names",range).c_str());
        while(q.Step()) out[std::to_string(q.Integer(0))]=q.Text(1);
    } else if(d==AchievementDataset::Definitions) {
        auto q=db.Prepare(ReferenceRangeSql("SELECT id,name,description,requirement,icon_url,type,max_count,total_ap,locked_text,point_cap,tiers_known,rewards_known,bits_state FROM achievement_definitions",range).c_str());
        while(q.Step()){
            auto& row=out[std::to_string(q.Integer(0))];
            row={{"id",q.Integer(0)},{"name",q.Text(1)},
                {"description",q.Text(2)},{"requirement",q.Text(3)},{"icon_url",q.Text(4)},{"type",q.Text(5)},
                {"max_count",q.Integer(6)},{"total_ap",q.Integer(7)},{"flags",Json::array()},
                {"prerequisites",Json::array()}};
            if(q.Integer(12)==1)row["bits"]=Json::array();
            else if(q.Integer(12)==2)row["bits"]=nullptr;
            if(!q.IsNull(8))row["locked_text"]=q.Text(8);
            if(!q.IsNull(9))row["point_cap"]=q.Integer(9);
            if(q.Integer(10))row["tiers"]=Json::array();
            if(q.Integer(11))row["rewards"]=Json::array();
        }
        auto tiers=db.Prepare(ReferenceRangeSql("SELECT id,required_count,points FROM achievement_tiers ORDER BY id,ordinal",range).c_str());
        while(tiers.Step())out.at(std::to_string(tiers.Integer(0))).at("tiers").push_back({{"count",tiers.Integer(1)},{"points",tiers.Integer(2)}});
        auto rewards=db.Prepare(ReferenceRangeSql("SELECT id,type,reward_id,quantity,region FROM achievement_rewards ORDER BY id,ordinal",range).c_str());
        while(rewards.Step()){
            Json row={{"type",rewards.Text(1)}};
            if(!rewards.IsNull(2))row["id"]=rewards.Integer(2);
            if(!rewards.IsNull(3))row["count"]=rewards.Integer(3);
            if(!rewards.IsNull(4))row["region"]=rewards.Text(4);
            out.at(std::to_string(rewards.Integer(0))).at("rewards").push_back(std::move(row));
        }
        auto flags=db.Prepare(ReferenceRangeSql("SELECT id,flag FROM achievement_definition_flags ORDER BY id,ordinal",range).c_str());
        while(flags.Step()) out.at(std::to_string(flags.Integer(0)))["flags"].push_back(flags.Text(1));
        auto pre=db.Prepare(ReferenceRangeSql("SELECT id,prerequisite FROM achievement_prerequisites ORDER BY id,ordinal",range).c_str());
        while(pre.Step()) out.at(std::to_string(pre.Integer(0)))["prerequisites"].push_back(pre.Integer(1));
        auto bits=db.Prepare(ReferenceRangeSql("SELECT id,type,item_id,text,present_mask FROM achievement_bits ORDER BY id,ordinal",range).c_str());
        while(bits.Step()){
            Json row=Json::object();const auto mask=bits.Integer(4);
            if(mask&1)row["type"]=bits.IsNull(1)?Json(nullptr):Json(bits.Text(1));
            if(mask&2)row["item_id"]=bits.IsNull(2)?Json(nullptr):Json(bits.Integer(2));
            if(mask&4)row["text"]=bits.IsNull(3)?Json(nullptr):Json(bits.Text(3));
            out.at(std::to_string(bits.Integer(0))).at("bits").push_back(std::move(row));
        }
    } else if(d==AchievementDataset::Groups) {
        out["fetch_time"]=stamp;out["groups"]=Json::array();out["categories"]=Json::object();
        std::map<std::string,size_t> groupIndex;
        auto groups=db.Prepare("SELECT id,name,description,display_order FROM achievement_groups ORDER BY ordinal");
        while(groups.Step()) {
            groupIndex.emplace(groups.Text(0),out["groups"].size());
            out["groups"].push_back({{"id",groups.Text(0)},{"name",groups.Text(1)},
                {"description",groups.Text(2)},{"order",groups.Integer(3)},{"categories",Json::array()}});
        }
        auto cats=db.Prepare("SELECT id,name,description,display_order,icon_url FROM achievement_categories");
        while(cats.Step()) out["categories"][std::to_string(cats.Integer(0))]={{"id",cats.Integer(0)},
            {"name",cats.Text(1)},{"description",cats.Text(2)},{"order",cats.Integer(3)},
            {"icon_url",cats.Text(4)},{"achievements",Json::array()}};
        auto gc=db.Prepare("SELECT group_id,category_id FROM achievement_group_categories ORDER BY group_id,ordinal");
        while(gc.Step()) out["groups"].at(groupIndex.at(gc.Text(0)))["categories"].push_back(gc.Integer(1));
        auto members=db.Prepare("SELECT category_id,achievement_id FROM achievement_category_members ORDER BY category_id,ordinal");
        while(members.Step()) out["categories"].at(std::to_string(members.Integer(0)))["achievements"].push_back(members.Integer(1));
    }
    return out;
}

Json StoreAchievementObservations(Database::Connection& db,const Json& rows,int64_t stamp) {
    if(!rows.is_object()||rows.empty()||stamp<=0) throw std::runtime_error("Invalid achievement observations");
    auto watermark=db.Prepare(RecordWatermarkSql);
    auto names=db.Prepare("INSERT INTO achievement_names VALUES(?,?) ON CONFLICT(id) DO UPDATE SET name=excluded.name");
    Json accepted=Json::object();
    for(const auto& [key,row]:rows.items()){
        const auto id=CatalogId(key);
        const auto name=row.at("name").get<std::string>();
        if(!id||row.at("id").get<uint32_t>()!=id)throw std::runtime_error("Invalid achievement observation");
        if(ClaimRecordWatermark(watermark,AchievementDefinitionWatermark,id,stamp)){
            accepted[key]=row;
            names.Bind(1,id);names.Bind(2,name);names.Execute();names.Reset();
        }
    }
    if(!accepted.empty()){
        WriteCatalogRows(db,AchievementDataset::Definitions,accepted,false);
        auto freshness=db.Prepare("INSERT INTO reference_freshness VALUES(?,?) ON CONFLICT(dataset) DO UPDATE SET saved_at=max(saved_at,excluded.saved_at)");
        for(auto dataset:{AchievementDataset::Definitions,AchievementDataset::Names}){
            freshness.Bind(1,std::string(DatasetName(dataset)));freshness.Bind(2,stamp/1000000);freshness.Execute();freshness.Reset();
        }
    }
    return accepted;
}
}
