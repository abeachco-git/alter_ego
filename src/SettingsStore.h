#pragma once
#include "ConnectionOwner.h"
#include "StoragePaths.h"
#include "UntrustedInput.h"
#include "CharacterSelectionCore.h"
#include <cmath>
#include <map>

namespace AlterEgo::Settings {
using Json=nlohmann::json;
using Documents=std::map<std::string,std::optional<Json>>;
using Fields=std::map<std::string,char>;
inline constexpr Untrusted::Limits Limits{4u*1024u*1024u,200000,256u*1024u,32};
// Explicit portable field contract. b/i/u/l/r/s = bool/int32/uint32/int64/
// real/string; uppercase = ordered scalar collection; o = typed object;
// x = bounded inert evidence or portable staging. Ordinary saves preserve it;
// explicit exact-value acknowledgement consumes qualified portable staging.
inline const std::map<std::string,Fields>& Schema(){
    static const auto schema=[]{
        std::map<std::string,Fields> groups;
        auto add=[&](const char* group,char kind,std::initializer_list<const char*> names){
            for(auto name:names)groups[group].emplace(name,kind);
        };
        const char* g="settings.json";
        add(g,'b',{"show_qa_icon","compact_char_list","show_crafting_icons","show_age","show_playtime","show_last_login","auto_refresh_enabled","inventory_grouped","inventory_wallet_alphabetical","inventory_combine_bags","inventory_combine_bank","auto_refresh_on_specialization","warn_stale_specialization","chat_build_detection"});
        add(g,'i',{"birthday_mode","library_collection","objective_tracking_minutes","inventory_presentation"});
        add(g,'u',{"auto_refresh_datasets","auto_refresh_dataset_count"});
        add(g,'r',{"window_transparency","char_list_width","lib_list_width","skin_list_width","inventory_list_width","fashion_list_width","component_list_width","equipment_set_list_width","toast_pos_x","toast_pos_y"});
        add(g,'s',{"fast_load_mode"});add(g,'U',{"wallet_pins","wallet_favorites"});
        add(g,'S',{"inventory_expanded_groups","guild_expanded_groups"});
        add(g,'o',{"font"});add(g,'i',{"font.face"});add(g,'s',{"font.path"});add(g,'r',{"font.px"});
        g="session.json";
        add(g,'i',{"main_tab","detail_tab","equip_tab","build_tab","compare_build_tab","compare_equip_tab","skin_active_tab","skin_view_mode","lib_filter"});
        add(g,'u',{"skin_selected_id"});add(g,'b',{"compare_manual","skin_show_owned","skin_show_unowned"});
        add(g,'s',{"lib_selected_id","compare_saved_id","selected_account","selected_char","selected_char_account"});
        add(g,'S',{"lib_filter_modes","lib_collapsed_professions","component_collapsed_kinds","lib_detail_section_overrides"});
        add(g,'o',{"selected_character_ref","compare_character_ref","compare_previous_ref","skin_filters"});
        for(const std::string prefix:{"selected_character_ref","compare_character_ref","compare_previous_ref"}){
            for(auto key:{"account","character","created","profession","race"})groups[g].emplace(prefix+"."+key,'s');
            groups[g].emplace(prefix+".local_id",'l');
        }
        add(g,'S',{"skin_filters.category","skin_filters.weight","skin_filters.slot","skin_filters.weapon","skin_filters.rarity"});
        add(g,'x',{"legacy_selected_character"});
        g="char_sort.json";add(g,'i',{"sort_mode"});add(g,'b',{"sort_ascending"});
        // Original name-only order is an inert extension; only qualified
        // current portable ranks are consumed by runtime staging.
        add(g,'x',{"custom_order_refs"});
        g="ach_tracked.json";add(g,'U',{"pinned","expanded_in_popout"});
        add(g,'b',{"popout_visible","show_completed_steps","show_remaining","hide_empty_cats","hide_completed_cats"});
        add(g,'s',{"selected_group"});add(g,'u',{"selected_category"});
        add(g,'r',{"tree_width","pinned_height","tree_scroll_y","list_scroll_y"});
        g="clears_ui.json";add(g,'B',{"expanded","vault_expanded"});
        add(g,'b',{"hide_vault_complete","show_vault_assistance","hide_clears_complete","show_fractal_next_resets","show_bounty_next_reset","fractal_forecast_expanded","bounty_forecast_expanded"});
        add(g,'o',{"clears_layouts","vault_layouts"});
        add(g,'s',{"clears_layouts.daily_fractals","clears_layouts.daily_bounties","clears_layouts.weekly_strikes","clears_layouts.weekly_raids","vault_layouts.daily","vault_layouts.weekly","vault_layouts.special"});
        return groups;
    }();return schema;
}
inline bool IsGroup(const std::string& name){return Schema().count(name)!=0;}
inline void Create(Database::Connection& db,int version){
    if(version!=Storage::Rev1::SchemaVersion)throw std::runtime_error("Unknown settings schema");
    db.Exec(R"SQL(
CREATE TABLE preference_groups(name TEXT PRIMARY KEY) STRICT;
CREATE TABLE preference_fields(group_name TEXT NOT NULL REFERENCES preference_groups(name) ON DELETE CASCADE,
 path TEXT NOT NULL,kind TEXT NOT NULL CHECK(kind IN('b','i','u','l','r','s','B','U','S','o')),
 PRIMARY KEY(group_name,path)) STRICT;
CREATE TABLE preference_values(group_name TEXT NOT NULL,path TEXT NOT NULL,ordinal INTEGER NOT NULL CHECK(ordinal>=0),
 integer_value INTEGER,real_value REAL,text_value TEXT,
 CHECK((integer_value IS NOT NULL)+(real_value IS NOT NULL)+(text_value IS NOT NULL)=1),
 PRIMARY KEY(group_name,path,ordinal),
 FOREIGN KEY(group_name,path) REFERENCES preference_fields(group_name,path) ON DELETE CASCADE) STRICT;
CREATE TABLE preference_extensions(group_name TEXT NOT NULL REFERENCES preference_groups(name) ON DELETE CASCADE,
 parent TEXT NOT NULL,name TEXT NOT NULL,bytes TEXT NOT NULL,PRIMARY KEY(group_name,parent,name)) STRICT;
)SQL");
}
class Connection final:public Database::Connection{
public:
    Connection(const std::string& path,OpenMode mode):Database::Connection(path,mode,
        ExpectedSchema{Storage::Rev1::SettingsApplicationId,Storage::Rev1::SchemaVersion},JournalMode::Wal){
        if(Scalar("PRAGMA application_id")==0)
            Database::Migrate(*this,Storage::Rev1::SettingsApplicationId,Storage::Rev1::SchemaVersion,Create);
    }
};
inline Database::ConnectionOwner<Connection>& Owner(){static Database::ConnectionOwner<Connection> owner;return owner;}
inline bool Collection(char kind){return kind=='B'||kind=='U'||kind=='S';}
inline char Element(char kind){return kind=='B'?'b':kind=='U'?'u':kind=='S'?'s':kind;}
inline void ValidateValue(char kind,const Json& value){
    if(kind=='b'){if(value.is_boolean())return;}
    else if(kind=='s'){if(value.is_string()&&value.get_ref<const std::string&>().size()<=Limits.stringBytes)return;}
    else if(kind=='r'){if(value.is_number()&&std::isfinite(value.get<double>())&&std::abs(value.get<double>())<=std::numeric_limits<float>::max())return;}
    else if(kind=='i'||kind=='u'||kind=='l'){
        if(value.is_number_integer()){
            if(value.is_number_unsigned()&&value.get<uint64_t>()>uint64_t(INT64_MAX))throw std::runtime_error("Preference integer exceeds range");
            const auto v=value.get<int64_t>();
            if((kind=='i'&&v>=INT32_MIN&&v<=INT32_MAX)||(kind=='u'&&v>=0&&v<=UINT32_MAX)||(kind=='l'&&v>=0))return;
        }
    }
    throw std::runtime_error("Invalid typed preference value");
}
inline std::string Path(const std::string& parent,const std::string& key){return parent.empty()?key:parent+"."+key;}
inline char Kind(const Fields& fields,const std::string& parent,const std::string& key){
    const auto i=key.find('.')==std::string::npos?fields.find(Path(parent,key)):fields.end();
    return i==fields.end()?0:i->second;
}
inline void ValidateObject(const Fields& fields,const Json& doc,const std::string& parent={}){
    if(!doc.is_object()||doc.size()>4096)throw std::runtime_error("Invalid preference object");
    for(const auto& [key,value]:doc.items()){
        if(key.size()>1024)throw std::runtime_error("Preference key too long");
        const auto kind=Kind(fields,parent,key);
        if(!kind||kind=='x')continue;
        if(kind=='o')ValidateObject(fields,value,Path(parent,key));
        else if(Collection(kind)){
            if(!value.is_array()||value.size()>65536)throw std::runtime_error("Invalid preference collection");
            for(const auto& v:value)ValidateValue(Element(kind),v);
        }else ValidateValue(kind,value);
    }
}
inline void Validate(const std::string& group,const Json& doc){
    (void)Untrusted::Parse(doc.dump(),Limits);
    ValidateObject(Schema().at(group),doc);
}
inline void MergeUnknown(const Fields& fields,Json& target,const Json& prior,const std::string& parent={}){
    if(!target.is_object()||!prior.is_object())return;
    for(const auto& [key,value]:prior.items()){
        const auto kind=Kind(fields,parent,key);
        if(!kind||kind=='x'){if(!target.contains(key))target[key]=value;}
        else if(kind=='o'){
            if(target.contains(key))MergeUnknown(fields,target[key],value,Path(parent,key));
            else {
                // The current UI may intentionally clear an optional typed object.
                // Retain only its unknown descendants, never the old typed values.
                Json retained=Json::object();
                MergeUnknown(fields,retained,value,Path(parent,key));
                if(!retained.empty())target[key]=std::move(retained);
            }
        }
    }
}
// Inactive original selections never become live character identities.
// Archive invalid prior selection evidence during the same ordinary save;
// no long-lived JSON mirror or additional render-side persistence is needed.
inline void PreserveSessionEvidence(Json& target,const Json& prior){
    if(prior.contains("selected_char")&&!target.contains("selected_char"))
        target["selected_char"]=prior.at("selected_char");
    if(prior.contains("selected_char_account")&&!target.contains("selected_char_account"))
        target["selected_char_account"]=prior.at("selected_char_account");
    const auto old=prior.find("selected_character_ref");
    if(old!=prior.end()&&!CharacterIdentity::DecodeSelection(*old)){
        // An extension-only shell left by MergeUnknown is not a new
        // selection; do not let it overwrite archived identity evidence.
        bool typed=false;
        if(old->is_object())for(const auto& [key,value]:old->items()){
            (void)value;
            if(Kind(Schema().at("session.json"),"selected_character_ref",key))typed=true;
        }
        if(typed||!target.contains("legacy_selected_character"))
            target["legacy_selected_character"]=*old;
    }
}
inline Json& ObjectAt(Json& doc,const std::string& path){
    if(path.empty())return doc;
    auto* obj=&doc;size_t start=0;
    for(;;){
        const auto end=path.find('.',start);const auto key=path.substr(start,end==std::string::npos?end:end-start);
        obj=&obj->at(key);
        if(!obj->is_object())throw std::runtime_error("Invalid settings object path");
        if(end==std::string::npos)return *obj;
        start=end+1;
    }
}
inline std::optional<Json> Read(Database::Connection& db,const std::string& group){
    const auto& fields=Schema().at(group);
    auto exists=db.Prepare("SELECT name FROM preference_groups WHERE name=?");
    exists.Bind(1,group);if(!exists.Step())return std::nullopt;
    Json doc=Json::object();
    auto q=db.Prepare("SELECT path,kind FROM preference_fields WHERE group_name=? ORDER BY path");
    q.Bind(1,group);
    auto values=db.Prepare("SELECT ordinal,integer_value,real_value,text_value FROM preference_values WHERE group_name=? AND path=? ORDER BY ordinal");
    while(q.Step()){
        const auto path=q.Text(0),kindText=q.Text(1);
        const auto i=fields.find(path);
        if(i==fields.end()||kindText!=std::string(1,i->second)||i->second=='x')throw std::runtime_error("Unknown stored preference field");
        const char kind=i->second,element=Element(kind);
        const auto dot=path.rfind('.');auto& obj=ObjectAt(doc,dot==std::string::npos?"":path.substr(0,dot));
        const auto key=dot==std::string::npos?path:path.substr(dot+1);
        Json out=kind=='o'?Json::object():Collection(kind)?Json::array():Json();
        values.Bind(1,group);values.Bind(2,path);size_t count=0;
        while(values.Step()){
            if(kind=='o'||values.Integer(0)!=int64_t(count)||count>=65536||(!Collection(kind)&&count))throw std::runtime_error("Invalid preference ordinal");
            Json v;
            if(element=='s'&&!values.IsNull(3))v=values.Text(3);
            else if(element=='r'&&!values.IsNull(2))v=values.Real(2);
            else if(element!='s'&&element!='r'&&!values.IsNull(1)){
                const auto n=values.Integer(1);
                if(element=='b'){if(n!=0&&n!=1)throw std::runtime_error("Invalid boolean");v=bool(n);}
                else if(element=='u'){if(n<0||n>UINT32_MAX)throw std::runtime_error("Invalid unsigned preference");v=uint32_t(n);}
                else v=n;
            }else throw std::runtime_error("Invalid preference storage type");
            ValidateValue(element,v);
            if(Collection(kind))out.push_back(std::move(v));else out=std::move(v);
            ++count;
        }values.Reset();
        if(kind!='o'&&!Collection(kind)&&count!=1)throw std::runtime_error("Missing preference scalar");
        obj[key]=std::move(out);
    }
    auto ext=db.Prepare("SELECT parent,name,bytes FROM preference_extensions WHERE group_name=? ORDER BY parent,name");ext.Bind(1,group);
    while(ext.Step()){
        const auto parent=ext.Text(0),key=ext.Text(1);auto& obj=ObjectAt(doc,parent);
        const auto kind=Kind(fields,parent,key);
        if(obj.contains(key)||(kind&&kind!='x'))throw std::runtime_error("Preference extension shadows known field");
        obj[key]=Untrusted::Parse(ext.Text(2),Limits);
    }
    Validate(group,doc);return doc;
}
inline void Put(Database::Connection& db,const std::string& group,const std::optional<Json>& doc){
    const auto& fields=Schema().at(group);
    if(doc)Validate(group,*doc);
    auto del=db.Prepare("DELETE FROM preference_groups WHERE name=?");del.Bind(1,group);del.Execute();
    if(!doc)return;
    auto marker=db.Prepare("INSERT INTO preference_groups VALUES(?)");marker.Bind(1,group);marker.Execute();
    auto field=db.Prepare("INSERT INTO preference_fields VALUES(?,?,?)");
    auto value=db.Prepare("INSERT INTO preference_values VALUES(?,?,?,?,?,?)");
    auto ext=db.Prepare("INSERT INTO preference_extensions VALUES(?,?,?,?)");
    auto writeValue=[&](const std::string& path,char kind,size_t ordinal,const Json& v){
        value.Bind(1,group);value.Bind(2,path);value.Bind(3,int64_t(ordinal));
        if(kind=='s'){value.BindNull(4);value.BindNull(5);value.Bind(6,v.get<std::string>());}
        else if(kind=='r'){value.BindNull(4);value.BindReal(5,v.get<double>());value.BindNull(6);}
        else{value.Bind(4,kind=='b'?int64_t(v.get<bool>()):v.get<int64_t>());value.BindNull(5);value.BindNull(6);}
        value.Execute();value.Reset();
    };
    auto walk=[&](auto&& self,const Json& obj,const std::string& parent)->void{
        for(const auto& [key,v]:obj.items()){
            const auto path=Path(parent,key);const auto kind=Kind(fields,parent,key);
            if(!kind||kind=='x'){
                ext.Bind(1,group);ext.Bind(2,parent);ext.Bind(3,key);ext.Bind(4,v.dump());ext.Execute();ext.Reset();continue;
            }
            field.Bind(1,group);field.Bind(2,path);field.Bind(3,std::string(1,kind));field.Execute();field.Reset();
            if(kind=='o')self(self,v,path);
            else if(Collection(kind)){size_t ordinal=0;for(const auto& item:v)writeValue(path,Element(kind),ordinal++,item);}
            else writeValue(path,kind,0,v);
        }
    };walk(walk,*doc,"");
}
inline std::optional<Json> Load(const std::string& root,const std::string& group){
    if(root.empty())throw std::runtime_error("Missing settings root");
    const auto path=Storage::Paths(root).Settings();
    if(!std::filesystem::exists(path))return std::nullopt;
    return Owner().Call(path,Database::Connection::OpenMode::Existing,[&](Database::Connection& db){
        Database::Transaction tx(db,Database::Transaction::Mode::Read);auto result=Read(db,group);tx.Commit();return result;
    });
}
// Normal saves preserve unknown extensions and unconsumed staging; only
// explicit restore or exact acknowledgement can remove staged evidence.
inline void Save(const std::string& root,const std::string& group,Json doc){
    if(root.empty())throw std::runtime_error("Missing settings root");
    const auto path=Storage::Paths(root).Settings();std::filesystem::create_directories(path.parent_path());
    Owner().Call(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db){
        Database::Transaction tx(db);if(auto old=Read(db,group)){
            MergeUnknown(Schema().at(group),doc,*old);
            if(group=="session.json")PreserveSessionEvidence(doc,*old);
        }
        Put(db,group,doc);tx.Commit();
    });
}
// The registry transaction is complete before acknowledgement. If the process
// stops between owners, its idempotent pending-rank insertion can replay.
// Never clear a newer restore or malformed input because an earlier stage succeeded.
inline bool AcknowledgeStagedOrder(const std::string& root,const Json& expected){
    if(root.empty())throw std::runtime_error("Missing settings root");
    const auto path=Storage::Paths(root).Settings();
    if(!std::filesystem::exists(path))return false;
    return Owner().Call(path,Database::Connection::OpenMode::Existing,[&](Database::Connection& db){
        Database::Transaction tx(db);
        auto doc=Read(db,"char_sort.json");
        if(!doc||!doc->contains("custom_order_refs")||doc->at("custom_order_refs")!=expected)return false;
        doc->erase("custom_order_refs");Put(db,"char_sort.json",*doc);tx.Commit();return true;
    });
}
// Exact multi-group restore/rollback. Never silently replace a foreign DB.
inline void Replace(const std::string& root,const Documents& groups){
    if(groups.empty())return;
    if(root.empty())throw std::runtime_error("Missing settings root");
    for(const auto& [group,doc]:groups){if(!IsGroup(group))throw std::runtime_error("Unknown preference group");if(doc)Validate(group,*doc);}
    const auto path=Storage::Paths(root).Settings();std::filesystem::create_directories(path.parent_path());
    Owner().Call(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db){
        Database::Transaction tx(db);for(const auto& [group,doc]:groups)Put(db,group,doc);tx.Commit();
    });
}
} // namespace AlterEgo::Settings
