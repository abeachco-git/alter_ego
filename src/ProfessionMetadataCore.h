#pragma once
// Schema-pinned public profession metadata; no UI or network dependencies.
#include "PublicCatalogCache.h"
#include <array>
#include <unordered_map>
#include <tuple>
#include "ProfessionMetadataTypes.h"
#include "ReferenceExtras.h"
namespace AlterEgo {
namespace ProfessionMetadata {
using Json=nlohmann::json;
inline constexpr const char* Schema="2019-12-19T00:00:00.000Z";
inline std::string Key(const std::string& profession){return "public_profession_"+profession;}
inline uint32_t Number(const Json& value,bool allowZero=false){
    if(!value.is_number_integer()||(!value.is_number_unsigned()&&value.get<int64_t>()<0))
        throw std::runtime_error("Invalid profession number");
    const auto id=value.get<uint64_t>();
    if(id>UINT32_MAX||(!allowZero&&!id))throw std::runtime_error("Invalid profession number");
    return static_cast<uint32_t>(id);
}
inline std::string Text(const Json& row,const char* key){
    if(!row.contains(key)||row.at(key).is_null())return {};
    return row.at(key).get<std::string>();
}
struct WeaponSkill{uint32_t id=0;std::string slot,offhand,attunement;};
struct Weapon{
    uint32_t specialization=0;
    std::vector<std::string> flags;
    std::vector<WeaponSkill> skills;
};
inline Json ExtraFields(const Json& raw){
    Json out=Json::object();
    for(const char* key:{"flags","skills","training"}){
        if(!raw.contains(key))continue;
        const auto& values=raw.at(key);
        if(!values.is_array()||values.size()>4096)throw std::runtime_error("Invalid profession extra list");
        auto& dst=out[key]=Json::array();
        for(const auto& v:values){
            const std::string field(key);
            if(field=="flags"){dst.push_back(ReferenceExtras::Text(v));continue;}
            Json row={{"id",Number(v.at("id"),true)}};
            auto text=[&](const char* name){if(v.contains(name))row[name]=ReferenceExtras::Text(v.at(name));};
            if(field=="skills"){
                for(const char* name:{"slot","type","source"})text(name);
            }else{
                row["category"]=ReferenceExtras::Text(v.at("category"));
                row["name"]=ReferenceExtras::Text(v.at("name"));
                if(v.contains("track")){
                    const auto& steps=v.at("track");
                    if(!steps.is_array()||steps.size()>4096)throw std::runtime_error("Invalid training track");
                    row["track"]=Json::array();
                    for(const auto& step:steps){
                        Json s={{"cost",Number(step.at("cost"),true)},{"type",ReferenceExtras::Text(step.at("type"))}};
                        for(const char* name:{"skill_id","trait_id"})if(step.contains(name))s[name]=Number(step.at(name),true);
                        row["track"].push_back(std::move(s));
                    }
                }
            }
            dst.push_back(std::move(row));
        }
    }
    return out;
}
struct Record{
    std::string id;
    uint32_t code=0;
    ProfessionInfo info;
    Json extras=Json::object(); // transient validated source fields
    // Ordered raw pairs preserve legitimate aliases and legacy mapping order.
    std::vector<std::pair<uint16_t,uint32_t>> palettes;
    std::map<std::string,Weapon> weaponRows;
    std::map<std::string,ProfessionWeaponData> weapons;
    std::unordered_map<uint16_t,uint32_t> paletteToSkill;
    std::unordered_map<uint32_t,uint16_t> skillToPalette;
    std::set<uint16_t> ambiguousPalettes;
    std::set<uint32_t> ambiguousSkills;
    std::set<std::tuple<std::string,std::string,std::string,int>> ambiguousWeaponSlots;
};
inline void Project(Record& r){
    if(!Code(r.id)||r.code!=Code(r.id)||r.info.specialization_ids.empty()||
       r.palettes.empty()||r.weaponRows.empty())throw std::runtime_error("Incomplete profession");
    std::set<uint32_t> specs;
    for(auto id:r.info.specialization_ids)if(!id||!specs.insert(id).second)throw std::runtime_error("Invalid specialization membership");
    r.paletteToSkill.clear();r.skillToPalette.clear();r.ambiguousPalettes.clear();r.ambiguousSkills.clear();r.ambiguousWeaponSlots.clear();r.weapons.clear();
    for(const auto& [palette,skill]:r.palettes){
        if(!skill)throw std::runtime_error("Invalid skill mapping");
        const auto forward=r.paletteToSkill.find(palette);
        if(forward!=r.paletteToSkill.end()&&forward->second!=skill)r.ambiguousPalettes.insert(palette);
        const auto reverse=r.skillToPalette.find(skill);
        if(reverse!=r.skillToPalette.end()&&reverse->second!=palette)r.ambiguousSkills.insert(skill);
        // Preserve the existing API-order projection. Contextual decoding of
        // underwater/legend aliases is not part of this metadata migration.
        r.paletteToSkill[palette]=skill;r.skillToPalette[skill]=palette;
    }
    for(const auto& [name,w]:r.weaponRows){
        if(name.empty()||w.flags.empty()||w.skills.empty())throw std::runtime_error("Incomplete weapon metadata");
        ProfessionWeaponData d;d.specialization=w.specialization;
        for(const auto& flag:w.flags){
            if(flag=="Mainhand")d.mainhand=true;
            else if(flag=="Offhand")d.offhand=true;
            else if(flag=="TwoHand")d.two_handed=true;
            else if(flag.empty())throw std::runtime_error("Empty weapon flag");
        }
        bool hasSlot=false;
        for(const auto& skill:w.skills){
            if(!skill.id||skill.slot.empty())throw std::runtime_error("Invalid weapon skill");
            const auto& slot=skill.slot;
            if(slot.size()!=8||slot.compare(0,7,"Weapon_")!=0||slot[7]<'1'||slot[7]>'5')continue;
            const int index=slot[7]-'1';hasSlot=true;
            d.slot_candidates[{skill.attunement,skill.offhand,index}].insert(skill.id);
        }
        if(!hasSlot)throw std::runtime_error("Missing weapon slots");
        // Build compatibility projections only after collecting the complete
        // candidate groups. Source order and exact duplicates cannot select a
        // winner. Never erase a qualifier to fit a legacy scalar.
        for(const auto& [key,ids]:d.slot_candidates){
            const auto& [attunement,offhand,index]=key;
            const auto resolved=ResolveExactWeaponSlot(d.slot_candidates,key);
            if(resolved.evidence==WeaponSlotEvidence::Ambiguous)
                r.ambiguousWeaponSlots.emplace(name,attunement,offhand,index);
            const auto id=resolved.UniqueId();
            if(!attunement.empty()&&offhand.empty())d.attunement_skills[attunement][index]=id;
            else if(attunement.empty()&&!offhand.empty()&&index==2)d.dual_wield[offhand]=id;
            else if(attunement.empty()&&offhand.empty())d.skills[index]=id;
        }
        r.weapons.emplace(name,std::move(d));
    }
}
inline Record Parse(const std::string& expected,const Json& raw){
    if(!raw.is_object()||raw.at("id").get<std::string>()!=expected)throw std::runtime_error("Unexpected profession identity");
    Record r;r.id=expected;r.code=Number(raw.at("code"));
    r.info.name=raw.at("name").get<std::string>();r.info.icon_url=Text(raw,"icon");r.info.icon_big_url=Text(raw,"icon_big");
    if(!raw.at("specializations").is_array()||!raw.at("skills_by_palette").is_array()||!raw.at("weapons").is_object())
        throw std::runtime_error("Missing profession scope");
    for(const auto& id:raw.at("specializations"))r.info.specialization_ids.push_back(Number(id));
    for(const auto& pair:raw.at("skills_by_palette")){
        if(!pair.is_array()||pair.size()!=2)throw std::runtime_error("Invalid palette pair");
        const auto palette=Number(pair[0],true);if(palette>UINT16_MAX)throw std::runtime_error("Palette out of range");
        r.palettes.emplace_back(static_cast<uint16_t>(palette),Number(pair[1]));
    }
    for(const auto& [name,row]:raw.at("weapons").items()){
        Weapon w;
        if(row.contains("specialization")&&!row.at("specialization").is_null())w.specialization=Number(row.at("specialization"),true);
        if(!row.at("flags").is_array()||!row.at("skills").is_array())throw std::runtime_error("Incomplete weapon");
        for(const auto& flag:row.at("flags"))w.flags.push_back(flag.get<std::string>());
        for(const auto& skill:row.at("skills"))w.skills.push_back({Number(skill.at("id")),skill.at("slot").get<std::string>(),Text(skill,"offhand"),Text(skill,"attunement")});
        r.weaponRows.emplace(name,std::move(w));
    }
    r.extras=ExtraFields(raw);
    Project(r);return r;
}
struct Stamps{int64_t success=0,attempt=0;};
inline bool Due(const Stamps& s,int64_t now,bool manual){return PublicCatalog::Due(s.success,s.attempt,now,manual,PublicCatalog::BalanceMetadataAge);}
inline Stamps ReadStamps(Database::Connection& db,const std::string& prof){const auto key=Key(prof);return {PublicCatalog::Fresh(db,key),PublicCatalog::Fresh(db,key+"_attempt")};}
inline void StoreExtras(Database::Connection& db,const Record& r,int64_t stamp){
    const auto extras=ExtraFields(r.extras);
    auto mark=db.Prepare("INSERT INTO public_profession_extra_snapshots VALUES(?,?,?) ON CONFLICT(profession,field) DO UPDATE SET observed_at=excluded.observed_at");
    auto flag=db.Prepare("INSERT INTO public_profession_flags VALUES(?,?,?)");
    auto skill=db.Prepare("INSERT INTO public_profession_skills VALUES(?,?,?,?,?,?)");
    auto train=db.Prepare("INSERT INTO public_profession_training VALUES(?,?,?,?,?,?)");
    auto step=db.Prepare("INSERT INTO public_profession_training_steps VALUES(?,?,?,?,?,?,?)");
    for(const auto& [field,rows]:extras.items()){
        auto del=db.Prepare(field=="flags"?"DELETE FROM public_profession_flags WHERE profession=?":
            field=="skills"?"DELETE FROM public_profession_skills WHERE profession=?":"DELETE FROM public_profession_training WHERE profession=?");
        del.Bind(1,r.id);del.Execute();
        mark.Bind(1,r.id);mark.Bind(2,field);mark.Bind(3,stamp);mark.Execute();mark.Reset();
        int ordinal=0;
        for(const auto& row:rows){
            if(field=="flags"){
                flag.Bind(1,r.id);flag.Bind(2,ordinal++);flag.Bind(3,row.get<std::string>());flag.Execute();flag.Reset();
            }else if(field=="skills"){
                skill.Bind(1,r.id);skill.Bind(2,ordinal++);skill.Bind(3,row.at("id").get<uint32_t>());
                int col=4;for(const char* key:{"slot","type","source"}){if(row.contains(key))skill.Bind(col,row.at(key).get<std::string>());else skill.BindNull(col);++col;}
                skill.Execute();skill.Reset();
            }else{
                train.Bind(1,r.id);train.Bind(2,ordinal);train.Bind(3,row.at("id").get<uint32_t>());
                train.Bind(4,row.at("category").get<std::string>());train.Bind(5,row.at("name").get<std::string>());
                train.Bind(6,int(row.contains("track")));train.Execute();train.Reset();
                int index=0;
                for(const auto& s:row.value("track",Json::array())){
                    step.Bind(1,r.id);step.Bind(2,ordinal);step.Bind(3,index++);step.Bind(4,s.at("cost").get<uint32_t>());step.Bind(5,s.at("type").get<std::string>());
                    if(s.contains("skill_id"))step.Bind(6,s.at("skill_id").get<uint32_t>());else step.BindNull(6);
                    if(s.contains("trait_id"))step.Bind(7,s.at("trait_id").get<uint32_t>());else step.BindNull(7);
                    step.Execute();step.Reset();
                }
                ++ordinal;
            }
        }
    }
}
inline Json ReadExtras(Database::Connection& db,const std::string& id){
    Json out=Json::object();
    auto mark=db.Prepare("SELECT field FROM public_profession_extra_snapshots WHERE profession=?");mark.Bind(1,id);
    while(mark.Step())out[mark.Text(0)]=Json::array();
    auto flag=db.Prepare("SELECT flag FROM public_profession_flags WHERE profession=? ORDER BY ordinal");flag.Bind(1,id);
    while(flag.Step())out.at("flags").push_back(flag.Text(0));
    auto skill=db.Prepare("SELECT skill_id,slot,type,source FROM public_profession_skills WHERE profession=? ORDER BY ordinal");skill.Bind(1,id);
    while(skill.Step()){
        Json v={{"id",skill.Integer(0)}};int col=1;
        for(const char* key:{"slot","type","source"}){if(!skill.IsNull(col))v[key]=skill.Text(col);++col;}
        out.at("skills").push_back(std::move(v));
    }
    auto train=db.Prepare("SELECT ordinal,training_id,category,name,track_known FROM public_profession_training WHERE profession=? ORDER BY ordinal");train.Bind(1,id);
    while(train.Step()){
        Json v={{"id",train.Integer(1)},{"category",train.Text(2)},{"name",train.Text(3)}};
        if(train.Integer(4))v["track"]=Json::array();
        out.at("training").push_back(std::move(v));
    }
    auto step=db.Prepare("SELECT training_ordinal,cost,type,skill_id,trait_id FROM public_profession_training_steps WHERE profession=? ORDER BY training_ordinal,ordinal");step.Bind(1,id);
    while(step.Step()){
        Json v={{"cost",step.Integer(1)},{"type",step.Text(2)}};
        if(!step.IsNull(3))v["skill_id"]=step.Integer(3);
        if(!step.IsNull(4))v["trait_id"]=step.Integer(4);
        out.at("training").at(static_cast<size_t>(step.Integer(0))).at("track").push_back(std::move(v));
    }
    return ExtraFields(out);
}
// Call within the cache transaction. Existing snapshots survive any failure.
inline void Store(Database::Connection& db,const Record& record,int64_t stamp,Cache::ObservationWriteOrigin origin=Cache::ObservationWriteOrigin::Live){
    auto r=record;Project(r);
    if(stamp<=0||stamp<ReadStamps(db,r.id).success)throw std::runtime_error("Older profession snapshot");
    // Replace the mandatory projection without cascading away independently
    // retained optional observations missing from this response.
    for(const char* sql:{"DELETE FROM public_profession_specs WHERE profession=?","DELETE FROM public_profession_palettes WHERE profession=?","DELETE FROM public_profession_weapons WHERE profession=?"}){
        auto del=db.Prepare(sql);del.Bind(1,r.id);del.Execute();
    }
    auto p=db.Prepare("INSERT INTO public_professions VALUES(?,?,?,?,?,?) ON CONFLICT(id) DO UPDATE SET code=excluded.code,name=excluded.name,icon=excluded.icon,icon_big=excluded.icon_big,schema_version=excluded.schema_version");
    p.Bind(1,r.id);p.Bind(2,r.code);p.Bind(3,r.info.name);p.Bind(4,r.info.icon_url);p.Bind(5,r.info.icon_big_url);p.Bind(6,std::string(Schema));p.Execute();
    auto spec=db.Prepare("INSERT INTO public_profession_specs VALUES(?,?,?)");int ordinal=0;
    for(auto id:r.info.specialization_ids){spec.Bind(1,r.id);spec.Bind(2,ordinal++);spec.Bind(3,id);spec.Execute();spec.Reset();}
    auto pal=db.Prepare("INSERT INTO public_profession_palettes VALUES(?,?,?,?)");ordinal=0;
    for(const auto& [palette,skill]:r.palettes){pal.Bind(1,r.id);pal.Bind(2,ordinal++);pal.Bind(3,static_cast<int>(palette));pal.Bind(4,skill);pal.Execute();pal.Reset();}
    auto weapon=db.Prepare("INSERT INTO public_profession_weapons VALUES(?,?,?)");
    auto flag=db.Prepare("INSERT INTO public_profession_weapon_flags VALUES(?,?,?,?)");
    auto skill=db.Prepare("INSERT INTO public_profession_weapon_skills VALUES(?,?,?,?,?,?,?)");
    for(const auto& [name,w]:r.weaponRows){
        weapon.Bind(1,r.id);weapon.Bind(2,name);weapon.Bind(3,w.specialization);weapon.Execute();weapon.Reset();ordinal=0;
        for(const auto& f:w.flags){flag.Bind(1,r.id);flag.Bind(2,name);flag.Bind(3,ordinal++);flag.Bind(4,f);flag.Execute();flag.Reset();}
        ordinal=0;
        for(const auto& s:w.skills){skill.Bind(1,r.id);skill.Bind(2,name);skill.Bind(3,ordinal++);skill.Bind(4,s.id);skill.Bind(5,s.slot);skill.Bind(6,s.offhand);skill.Bind(7,s.attunement);skill.Execute();skill.Reset();}
    }
    StoreExtras(db,r,stamp);
    PublicCatalog::Mark(db,Key(r.id),stamp);
    if(origin==Cache::ObservationWriteOrigin::Live){
        auto clearAttempt=db.Prepare("DELETE FROM reference_freshness WHERE dataset=?");
        clearAttempt.Bind(1,Key(r.id)+"_attempt");clearAttempt.Execute();
    }
}
inline std::optional<Record> Read(Database::Connection& db,const std::string& id){
    auto p=db.Prepare("SELECT code,name,icon,icon_big,schema_version FROM public_professions WHERE id=?");p.Bind(1,id);
    if(!p.Step()||p.Text(4)!=Schema)return std::nullopt;
    Record r;r.id=id;r.code=static_cast<uint32_t>(p.Integer(0));r.info.name=p.Text(1);r.info.icon_url=p.Text(2);r.info.icon_big_url=p.Text(3);
    auto spec=db.Prepare("SELECT spec FROM public_profession_specs WHERE profession=? ORDER BY ordinal");spec.Bind(1,id);
    while(spec.Step())r.info.specialization_ids.push_back(static_cast<uint32_t>(spec.Integer(0)));
    auto pal=db.Prepare("SELECT palette,skill FROM public_profession_palettes WHERE profession=? ORDER BY ordinal");pal.Bind(1,id);
    while(pal.Step())r.palettes.emplace_back(static_cast<uint16_t>(pal.Integer(0)),static_cast<uint32_t>(pal.Integer(1)));
    auto w=db.Prepare("SELECT weapon,specialization FROM public_profession_weapons WHERE profession=?");w.Bind(1,id);
    while(w.Step())r.weaponRows[w.Text(0)].specialization=static_cast<uint32_t>(w.Integer(1));
    auto f=db.Prepare("SELECT weapon,flag FROM public_profession_weapon_flags WHERE profession=? ORDER BY weapon,ordinal");f.Bind(1,id);
    while(f.Step())r.weaponRows.at(f.Text(0)).flags.push_back(f.Text(1));
    auto s=db.Prepare("SELECT weapon,skill,slot,offhand,attunement FROM public_profession_weapon_skills WHERE profession=? ORDER BY weapon,ordinal");s.Bind(1,id);
    while(s.Step())r.weaponRows.at(s.Text(0)).skills.push_back({static_cast<uint32_t>(s.Integer(1)),s.Text(2),s.Text(3),s.Text(4)});
    Project(r);return r;
}
} // namespace ProfessionMetadata
} // namespace AlterEgo
