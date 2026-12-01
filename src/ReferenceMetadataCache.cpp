#include "ReferenceMetadataCache.h"
#include "UntrustedInput.h"

namespace AlterEgo::Cache {
void WriteReferenceRows(Database::Connection& db,ReferenceDataset d,const ReferenceJson& rows,bool replaceAll) {
    if(!rows.is_array()||rows.empty())throw std::runtime_error("Empty metadata snapshot");
    // These are full projections of cumulative in-memory maps. Replacing a
    // single dataset atomically prevents mixing rows from different captures.
    // Tooltip facts are the only opaque fields: their API-defined shape is
    // heterogeneous and the existing tooltip adapter consumes them verbatim.
    switch(d) {
    case ReferenceDataset::Specializations: {
        if(replaceAll)db.Exec("DELETE FROM reference_specializations");
        auto erase=db.Prepare("DELETE FROM reference_specializations WHERE id=?");
        auto q=db.Prepare("INSERT INTO reference_specializations VALUES(?,?,?,?,?,?,?,?,?,?)");
        auto minor_traits=db.Prepare("INSERT INTO reference_specializations_minor_traits VALUES(?,?,?)");
        auto major_traits=db.Prepare("INSERT INTO reference_specializations_major_traits VALUES(?,?,?)");
        for(const auto& row:rows) {
            if(!row.is_object())throw std::runtime_error("Invalid metadata row");
            const auto id=ReferenceId(row.at("id"));
            if(!replaceAll){erase.Bind(1,id);erase.Execute();erase.Reset();}
            q.Bind(1,id);
            q.Bind(2,row.value("name",std::string()));
            q.Bind(3,row.value("icon",std::string()));
            q.Bind(4,row.value("background",std::string()));
            q.Bind(5,row.value("profession",std::string()));
            q.Bind(6,row.value("profession_icon",std::string()));
            q.Bind(7,row.value("profession_icon_big",std::string()));
            q.Bind(8,row.value("elite",false));
            const auto weaponTrait=row.contains("weapon_trait")?SpecializationWeaponTrait(row.at("weapon_trait")):ReferenceJson(nullptr);
            if(weaponTrait.is_null())q.BindNull(9);else q.Bind(9,weaponTrait.get<uint32_t>());
            q.Bind(10,int(row.contains("weapon_trait")));
            q.Execute();q.Reset();
            if(row.contains("minor_traits")) {
                const auto& values=row.at("minor_traits");
                if(!values.is_array())throw std::runtime_error("Invalid metadata child list");
                int ordinal=0;
                for(const auto& value:values) {
                    minor_traits.Bind(1,id);minor_traits.Bind(2,ordinal++);minor_traits.Bind(3,ReferenceId(value));
                    minor_traits.Execute();minor_traits.Reset();
                }
            }
            if(row.contains("major_traits")) {
                const auto& values=row.at("major_traits");
                if(!values.is_array())throw std::runtime_error("Invalid metadata child list");
                int ordinal=0;
                for(const auto& value:values) {
                    major_traits.Bind(1,id);major_traits.Bind(2,ordinal++);major_traits.Bind(3,ReferenceId(value));
                    major_traits.Execute();major_traits.Reset();
                }
            }
        }
        if(db.Scalar("SELECT count(*) FROM reference_specializations")==0)throw std::runtime_error("No usable metadata rows");
        break;
    }
    case ReferenceDataset::Traits: {
        if(replaceAll)db.Exec("DELETE FROM reference_traits");
        auto erase=db.Prepare("DELETE FROM reference_traits WHERE id=?");
        auto q=db.Prepare("INSERT INTO reference_traits VALUES(?,?,?,?,?,?,?,?,?)");
        for(const auto& row:rows) {
            if(!row.is_object())throw std::runtime_error("Invalid metadata row");
            const auto id=ReferenceId(row.at("id"));
            if(!replaceAll){erase.Bind(1,id);erase.Execute();erase.Reset();}
            q.Bind(1,id);
            q.Bind(2,row.value("name",std::string()));
            q.Bind(3,row.value("icon",std::string()));
            q.Bind(4,row.value("description",std::string()));
            q.Bind(5,ReferenceInteger(row,"tier"));
            q.Bind(6,ReferenceInteger(row,"order"));
            q.Bind(7,row.value("slot",std::string()));
            if(row.contains("facts")&&!row.at("facts").is_null())q.Bind(8,row.at("facts").dump());else q.BindNull(8);
            const auto extras=ReferenceExtras::Project(row,false);
            if(extras.empty())q.BindNull(9);else q.Bind(9,extras.dump());
            q.Execute();q.Reset();
        }
        if(db.Scalar("SELECT count(*) FROM reference_traits")==0)throw std::runtime_error("No usable metadata rows");
        break;
    }
    case ReferenceDataset::Skills: {
        if(replaceAll)db.Exec("DELETE FROM reference_skills");
        auto erase=db.Prepare("DELETE FROM reference_skills WHERE id=?");
        auto q=db.Prepare("INSERT INTO reference_skills VALUES(?,?,?,?,?,?,?,?,?)");
        auto professions=db.Prepare("INSERT INTO reference_skills_professions VALUES(?,?,?)");
        for(const auto& row:rows) {
            if(!row.is_object())throw std::runtime_error("Invalid metadata row");
            // Older cache rows without profession metadata must refetch on demand.
            if(!row.contains("professions"))continue;
            const auto id=ReferenceId(row.at("id"));
            if(!replaceAll){erase.Bind(1,id);erase.Execute();erase.Reset();}
            q.Bind(1,id);
            q.Bind(2,row.value("name",std::string()));
            q.Bind(3,row.value("icon",std::string()));
            q.Bind(4,row.value("description",std::string()));
            q.Bind(5,row.value("type",std::string()));
            q.Bind(6,ReferenceInteger(row,"specialization"));
            if(row.contains("facts")&&!row.at("facts").is_null())q.Bind(7,row.at("facts").dump());else q.BindNull(7);
            if(row.contains("no_underwater")){
                if(!row.at("no_underwater").is_boolean())throw std::runtime_error("Invalid underwater flag");
                q.Bind(8,row.at("no_underwater").get<bool>()?1:0);
            }else q.BindNull(8);
            const auto extras=ReferenceExtras::Project(row,true);
            if(extras.empty())q.BindNull(9);else q.Bind(9,extras.dump());
            q.Execute();q.Reset();
            if(row.contains("professions")) {
                const auto& values=row.at("professions");
                if(!values.is_array())throw std::runtime_error("Invalid metadata child list");
                int ordinal=0;
                for(const auto& value:values) {
                    professions.Bind(1,id);professions.Bind(2,ordinal++);professions.Bind(3,value.get<std::string>());
                    professions.Execute();professions.Reset();
                }
            }
        }
        if(db.Scalar("SELECT count(*) FROM reference_skills")==0)throw std::runtime_error("No usable metadata rows");
        break;
    }
    case ReferenceDataset::ItemStats: {
        if(replaceAll)db.Exec("DELETE FROM reference_itemstats");
        auto erase=db.Prepare("DELETE FROM reference_itemstats WHERE id=?");
        auto q=db.Prepare("INSERT INTO reference_itemstats(id,name,formula_kind) VALUES(?,?,?)");
        auto attributes=db.Prepare("INSERT INTO reference_itemstats_attributes VALUES(?,?,?,?,?,?)");
        for(const auto& row:rows) {
            if(!row.is_object())throw std::runtime_error("Invalid metadata row");
            const auto id=ReferenceId(row.at("id"));
            if(!replaceAll){erase.Bind(1,id);erase.Execute();erase.Reset();}
            q.Bind(1,id);
            q.Bind(2,row.value("name",std::string()));
            const auto formulas=ReferenceExtras::ProjectStatSource(row);
            q.Bind(3,formulas.is_null()?0:row.contains("source_formulas")?2:1);
            q.Execute();q.Reset();
            if(row.contains("attributes")) {
                const auto& values=row.at("attributes");
                if(!values.is_array()||values.size()>128)throw std::runtime_error("Invalid metadata child list");
                int ordinal=0;std::set<std::string> seen;
                for(const auto& value:values) {
                    const auto name=ReferenceExtras::Text(value);
                    if(name.empty()||!seen.insert(name).second)throw std::runtime_error("Invalid metadata attribute");
                    attributes.Bind(1,id);attributes.Bind(2,ordinal);attributes.Bind(3,name);
                    int mask=0;
                    for(int k=0;k<2;++k){
                        const char* key=k?"value":"multiplier";
                        if(!formulas.is_null()&&formulas.at(ordinal).contains(key)){
                            mask|=1<<k;const auto& coefficient=formulas.at(ordinal).at(key);
                            if(coefficient.is_null())attributes.BindNull(4+k);
                            else attributes.BindReal(4+k,coefficient.get<double>());
                        }else attributes.BindNull(4+k);
                    }
                    attributes.Bind(6,mask);attributes.Execute();attributes.Reset();++ordinal;
                }
            }
        }
        if(db.Scalar("SELECT count(*) FROM reference_itemstats")==0)throw std::runtime_error("No usable metadata rows");
        break;
    }
    case ReferenceDataset::Dyes: {
        if(replaceAll)db.Exec("DELETE FROM reference_dyes");
        auto erase=db.Prepare("DELETE FROM reference_dyes WHERE id=?");
        auto q=db.Prepare("INSERT INTO reference_dyes VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)");
        auto categories=db.Prepare("INSERT INTO reference_dye_categories VALUES(?,?,?)");
        auto materials=db.Prepare("INSERT INTO reference_dye_materials VALUES(?,?,?,?,?,?,?,?,?,?)");
        for(const auto& row:rows) {
            if(!row.is_object())throw std::runtime_error("Invalid metadata row");
            const auto id=ReferenceId(row.at("id"));
            if(!replaceAll){erase.Bind(1,id);erase.Execute();erase.Reset();}
            q.Bind(1,id);
            q.Bind(2,row.value("name",std::string()));
            q.Bind(3,ReferenceChannel(row,"base",0));
            q.Bind(4,ReferenceChannel(row,"base",1));
            q.Bind(5,ReferenceChannel(row,"base",2));
            q.Bind(6,ReferenceChannel(row,"cloth",0));
            q.Bind(7,ReferenceChannel(row,"cloth",1));
            q.Bind(8,ReferenceChannel(row,"cloth",2));
            q.Bind(9,ReferenceChannel(row,"leather",0));
            q.Bind(10,ReferenceChannel(row,"leather",1));
            q.Bind(11,ReferenceChannel(row,"leather",2));
            q.Bind(12,ReferenceChannel(row,"metal",0));
            q.Bind(13,ReferenceChannel(row,"metal",1));
            q.Bind(14,ReferenceChannel(row,"metal",2));
            const auto extras=ReferenceExtras::ProjectDye(row);
            if(extras.contains("item"))q.Bind(15,extras.at("item").get<uint32_t>());else q.BindNull(15);
            q.Bind(16,int(extras.contains("categories")));q.Bind(17,int(extras.contains("material_properties")));
            q.Execute();q.Reset();
            int ordinal=0;
            for(const auto& c:extras.value("categories",ReferenceJson::array())){
                categories.Bind(1,id);categories.Bind(2,ordinal++);categories.Bind(3,c.get<std::string>());categories.Execute();categories.Reset();
            }
            if(extras.contains("material_properties"))for(const auto& [name,m]:extras.at("material_properties").items()){
                materials.Bind(1,id);materials.Bind(2,name);int col=3;
                for(const char* key:{"brightness","contrast","hue","saturation","lightness"}){
                    if(m.contains(key))materials.BindReal(col,m.at(key).get<double>());else materials.BindNull(col);++col;
                }
                for(int i=0;i<3;++i){if(m.contains("rgb"))materials.Bind(col,m.at("rgb").at(i).get<int>());else materials.BindNull(col);++col;}
                materials.Execute();materials.Reset();
            }
        }
        if(db.Scalar("SELECT count(*) FROM reference_dyes")==0)throw std::runtime_error("No usable metadata rows");
        break;
    }
    }
}

ReferenceJson ReadReferenceRows(Database::Connection& db,ReferenceDataset d,const ReferenceReadRange& range) {
    ReferenceJson out=ReferenceJson::array();
    switch(d) {
    case ReferenceDataset::Specializations: {
        auto q=db.Prepare(ReferenceRangeSql("SELECT id,name,icon,background,profession,profession_icon,profession_icon_big,elite,weapon_trait,weapon_trait_known FROM reference_specializations ORDER BY id",range).c_str());
        std::map<int64_t,size_t> indexes;
        while(q.Step()) {
            ReferenceJson row={{"id",q.Integer(0)}};
            indexes.emplace(q.Integer(0),out.size());
            row["name"]=q.Text(1);
            row["icon"]=q.Text(2);
            row["background"]=q.Text(3);
            row["profession"]=q.Text(4);
            row["profession_icon"]=q.Text(5);
            row["profession_icon_big"]=q.Text(6);
            row["elite"]=q.Integer(7)!=0;
            if(q.Integer(9))row["weapon_trait"]=q.IsNull(8)?ReferenceJson(nullptr):ReferenceJson(q.Integer(8));
            row["minor_traits"]=ReferenceJson::array();
            row["major_traits"]=ReferenceJson::array();
            out.push_back(std::move(row));
        }
        {
            auto child=db.Prepare(ReferenceRangeSql("SELECT id,value FROM reference_specializations_minor_traits ORDER BY id,ordinal",range).c_str());
            while(child.Step())out.at(indexes.at(child.Integer(0)))["minor_traits"].push_back(child.Integer(1));
        }
        {
            auto child=db.Prepare(ReferenceRangeSql("SELECT id,value FROM reference_specializations_major_traits ORDER BY id,ordinal",range).c_str());
            while(child.Step())out.at(indexes.at(child.Integer(0)))["major_traits"].push_back(child.Integer(1));
        }
        break;
    }
    case ReferenceDataset::Traits: {
        auto q=db.Prepare(ReferenceRangeSql("SELECT id,name,icon,description,tier,\"order\",slot,facts,optional_metadata FROM reference_traits ORDER BY id",range).c_str());
        while(q.Step()) {
            ReferenceJson row={{"id",q.Integer(0)}};
            row["name"]=q.Text(1);
            row["icon"]=q.Text(2);
            row["description"]=q.Text(3);
            row["tier"]=q.Integer(4);
            row["order"]=q.Integer(5);
            row["slot"]=q.Text(6);
            if(!q.IsNull(7))row["facts"]=Untrusted::Parse(q.Text(7),Untrusted::PublicApi);
            if(!q.IsNull(8))ReferenceExtras::Merge(row,ReferenceExtras::Project(Untrusted::Parse(q.Text(8),Untrusted::PublicApi),false));
            out.push_back(std::move(row));
        }
        break;
    }
    case ReferenceDataset::Skills: {
        auto q=db.Prepare(ReferenceRangeSql("SELECT id,name,icon,description,type,specialization,facts,no_underwater,optional_metadata FROM reference_skills ORDER BY id",range).c_str());
        std::map<int64_t,size_t> indexes;
        while(q.Step()) {
            ReferenceJson row={{"id",q.Integer(0)}};
            indexes.emplace(q.Integer(0),out.size());
            row["name"]=q.Text(1);
            row["icon"]=q.Text(2);
            row["description"]=q.Text(3);
            row["type"]=q.Text(4);
            row["specialization"]=q.Integer(5);
            if(!q.IsNull(6))row["facts"]=Untrusted::Parse(q.Text(6),Untrusted::PublicApi);
            row["professions"]=ReferenceJson::array();
            if(!q.IsNull(7))row["no_underwater"]=q.Integer(7)!=0;
            if(!q.IsNull(8))ReferenceExtras::Merge(row,ReferenceExtras::Project(Untrusted::Parse(q.Text(8),Untrusted::PublicApi),true));
            out.push_back(std::move(row));
        }
        {
            auto child=db.Prepare(ReferenceRangeSql("SELECT id,value FROM reference_skills_professions ORDER BY id,ordinal",range).c_str());
            while(child.Step())out.at(indexes.at(child.Integer(0)))["professions"].push_back(child.Text(1));
        }
        break;
    }
    case ReferenceDataset::ItemStats: {
        auto q=db.Prepare(ReferenceRangeSql("SELECT id,name,formula_kind FROM reference_itemstats ORDER BY id",range).c_str());
        std::map<int64_t,size_t> indexes;
        while(q.Step()) {
            ReferenceJson row={{"id",q.Integer(0)}};
            indexes.emplace(q.Integer(0),out.size());
            row["name"]=q.Text(1);
            row["attributes"]=ReferenceJson::array();
            if(q.Integer(2)==1)row["formulas"]=ReferenceJson::array();
            else if(q.Integer(2)==2)row["source_formulas"]=ReferenceJson::array();
            out.push_back(std::move(row));
        }
        {
            auto child=db.Prepare(ReferenceRangeSql("SELECT id,ordinal,value,multiplier,offset_value,present_mask FROM reference_itemstats_attributes ORDER BY id,ordinal",range).c_str());
            while(child.Step()){
                auto& row=out.at(indexes.at(child.Integer(0)));
                if(child.Integer(1)!=static_cast<int64_t>(row.at("attributes").size()))throw std::runtime_error("Invalid stat ordinal");
                row["attributes"].push_back(child.Text(2));
                const char* key=row.contains("formulas")?"formulas":row.contains("source_formulas")?"source_formulas":nullptr;
                const auto mask=child.Integer(5);
                if(!key){if(mask)throw std::runtime_error("Unexpected stat coefficients");continue;}
                ReferenceJson formula={{"attribute",child.Text(2)}};
                for(int k=0;k<2;++k)if(mask&(1<<k)){
                    formula[k?"value":"multiplier"]=child.IsNull(3+k)?ReferenceJson(nullptr):ReferenceJson(child.Real(3+k));
                }
                row[key].push_back(std::move(formula));
            }
        }
        for(auto& row:out){
            if(row.contains("formulas"))row["formulas"]=ReferenceExtras::ProjectStatFormulas(row);
            if(row.contains("source_formulas"))row["source_formulas"]=ReferenceExtras::ProjectStatSource(row);
        }
        break;
    }
    case ReferenceDataset::Dyes: {
        auto q=db.Prepare(ReferenceRangeSql("SELECT id,name,base_r,base_g,base_b,cloth_r,cloth_g,cloth_b,leather_r,leather_g,leather_b,metal_r,metal_g,metal_b,item_id,categories_known,materials_known FROM reference_dyes ORDER BY id",range).c_str());
        std::map<int64_t,size_t> indexes;
        while(q.Step()) {
            indexes.emplace(q.Integer(0),out.size());
            ReferenceJson row={{"id",q.Integer(0)}};
            row["name"]=q.Text(1);
            row["base"]=ReferenceJson::array({q.Integer(2),q.Integer(3),q.Integer(4)});
            row["cloth"]=ReferenceJson::array({q.Integer(5),q.Integer(6),q.Integer(7)});
            row["leather"]=ReferenceJson::array({q.Integer(8),q.Integer(9),q.Integer(10)});
            row["metal"]=ReferenceJson::array({q.Integer(11),q.Integer(12),q.Integer(13)});
            if(!q.IsNull(14))row["item"]=q.Integer(14);
            if(q.Integer(15))row["categories"]=ReferenceJson::array();
            if(q.Integer(16))row["material_properties"]=ReferenceJson::object();
            out.push_back(std::move(row));
        }
        auto c=db.Prepare(ReferenceRangeSql("SELECT id,value FROM reference_dye_categories ORDER BY id,ordinal",range).c_str());
        while(c.Step())out.at(indexes.at(c.Integer(0))).at("categories").push_back(c.Text(1));
        auto m=db.Prepare(ReferenceRangeSql("SELECT id,material,brightness,contrast,hue,saturation,lightness,r,g,b FROM reference_dye_materials ORDER BY id,material",range).c_str());
        while(m.Step()){
            ReferenceJson v=ReferenceJson::object();int col=2;
            for(const char* key:{"brightness","contrast","hue","saturation","lightness"}){if(!m.IsNull(col))v[key]=m.Real(col);++col;}
            if(!m.IsNull(7))v["rgb"]=ReferenceJson::array({m.Integer(7),m.Integer(8),m.Integer(9)});
            out.at(indexes.at(m.Integer(0))).at("material_properties")[m.Text(1)]=std::move(v);
        }
        for(auto& row:out)ReferenceExtras::Merge(row,ReferenceExtras::ProjectDye(row));
        break;
    }
    }
    return out;
}

ReferenceJson StoreReferenceObservations(Database::Connection& db,ReferenceDataset d,
                                               const ReferenceJson& rows,int64_t stamp,ObservationWriteOrigin origin){
    if(stamp<=0||!rows.is_array()||rows.empty())throw std::runtime_error("Invalid reference observations");
    const auto dataset=std::string(ReferenceName(d));
    auto watermark=db.Prepare(RecordWatermarkSql);
    auto accepted=ReferenceJson::array();std::set<uint32_t> seen;
    for(const auto& row:rows){
        const auto id=ReferenceId(row.at("id"));
        (void)row.at("name").get<std::string>();
        if((!id&&d!=ReferenceDataset::Dyes)||!seen.insert(id).second||
           (d==ReferenceDataset::Skills&&(!row.contains("professions")||!row.at("professions").is_array())))
            throw std::runtime_error("Invalid reference observation");
        if(ClaimRecordWatermark(watermark,dataset,id,stamp))accepted.push_back(row);
    }
    if(!accepted.empty())WriteReferenceRows(db,d,accepted,false);
    if(origin==ObservationWriteOrigin::Live&&(d==ReferenceDataset::Skills||d==ReferenceDataset::Traits||d==ReferenceDataset::Specializations)){
        const std::string endpoint=d==ReferenceDataset::Skills?"skills":d==ReferenceDataset::Traits?"traits":"specializations";
        auto clear=db.Prepare(PublicRetry::ClearSql);
        for(const auto& row:rows)PublicRetry::Clear(clear,endpoint,ReferenceId(row.at("id")),stamp);
    }
    MarkReferenceSnapshot(db,d,stamp);
    return accepted;
}
}
