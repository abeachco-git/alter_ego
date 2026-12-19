#include "RuntimeLifetime.h"
#include "SettingsStore.h"

namespace AlterEgo::Settings {
const std::map<std::string,Fields>& Schema(){
    static const auto schema=[]{
        std::map<std::string,Fields> groups;
        auto add=[&](const char* group,char kind,std::initializer_list<const char*> names){
            for(auto name:names)groups[group].emplace(name,kind);
        };
        const char* g="settings.json";
        add(g,'b',{"show_qa_icon","compact_char_list","show_crafting_icons","show_age","show_playtime","show_last_login","auto_refresh_enabled","seed_auto_bootstrap","inventory_grouped","inventory_wallet_alphabetical","inventory_combine_bags","inventory_combine_bank","auto_refresh_on_specialization","warn_stale_specialization","chat_build_detection"});
        add(g,'i',{"birthday_mode","library_collection","objective_tracking_minutes","inventory_presentation","statistics_expanded","statistics_card_hidden","statistics_card_full"});
        add(g,'u',{"auto_refresh_datasets","auto_refresh_dataset_count"});
        add(g,'r',{"window_transparency","char_list_width","lib_list_width","skin_list_width","inventory_list_width","fashion_list_width","component_list_width","equipment_set_list_width","toast_pos_x","toast_pos_y"});
        add(g,'s',{"fast_load_mode","seed_profile"});add(g,'U',{"wallet_pins","wallet_favorites","statistics_card_order"});
        // Versioned consumer-owned extension: pre-mosaic readers retain it on ordinary saves.
        add(g,'x',{"statistics_grid_layout_v1","statistics_table_columns_v1","event_reminders_v1","vault_auto_alarm_v1"});
        add(g,'S',{"inventory_expanded_groups","guild_expanded_groups"});
        add(g,'o',{"font"});add(g,'i',{"font.face"});add(g,'s',{"font.path"});add(g,'r',{"font.px"});
        // Consumer-owned bounded preference; old readers retain it on normal saves.
        add(g,'x',{"font.default_scale_percent"});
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

void Create(Database::Connection& db,int version){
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

std::optional<Json> Read(Database::Connection& db,const std::string& group){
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
        // Only the experimental #1433 typed layout representation can be
        // read as an extension and converted on the next qualified save.
        const bool oldMosaic=group=="settings.json"&&path=="statistics_grid_layout_v1"&&
            kindText=="U"&&i!=fields.end()&&i->second=='x';
        if(!oldMosaic&&(i==fields.end()||kindText!=std::string(1,i->second)||i->second=='x'))
            throw std::runtime_error("Unknown stored preference field");
        const char kind=oldMosaic?'U':i->second,element=Element(kind);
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

void Put(Database::Connection& db,const std::string& group,const std::optional<Json>& doc){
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

Database::ConnectionOwner<Connection>& Owner(){return AlterEgo::Runtime::Get<&Owner>();}
}
