#pragma once
#include <nlohmann/json.hpp>
#include <cstdint>
#include <limits>
#include <optional>
#include <set>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
namespace AlterEgo::Cache::PrivateObservations {
using Json=nlohmann::json;
inline int64_t Number(const Json& j){
    if(!j.is_number_integer()||(j.is_number_unsigned()&&j.get<uint64_t>()>uint64_t((std::numeric_limits<int64_t>::max)())))
        throw std::runtime_error("Invalid observation number");
    auto n=j.get<int64_t>();if(n<0)throw std::runtime_error("Negative observation number");return n;
}
inline int64_t Id(const Json& j){auto n=Number(j);if(n>UINT32_MAX)throw std::runtime_error("Invalid observation ID");return n;}
inline std::string Text(const Json& j){
    if(!j.is_string()||j.get_ref<const std::string&>().size()>1024)throw std::runtime_error("Invalid observation text");
    return j.get<std::string>();
}
inline int64_t Bool(const Json& j){if(!j.is_boolean())throw std::runtime_error("Invalid observation boolean");return j.get<bool>()?1:0;}
// Preserve source row order, explicit field/array presence and exact slot/tab
// relationships. These are evidence only: never add them to inventory stock.
struct EquipmentValue {
    int64_t tab=0,row=-1,ordinal=-1;
    std::string key,kind;
    std::optional<int64_t> number;
    std::optional<std::string> text;
};
using EquipmentValues=std::vector<EquipmentValue>;
inline void EquipmentScalar(EquipmentValues& out,int64_t tab,int64_t row,const std::string& key,
                            const Json& j,const std::string& type,int64_t ordinal=-1){
    EquipmentValue v{tab,row,ordinal,key,"null",{},{}};
    if(!j.is_null()){
        if(type=="text"){v.kind="text";v.text=Text(j);}
        else if(type=="boolean"){v.kind="boolean";v.number=Bool(j);}
        else if(type=="signed"){
            if(!j.is_number_integer()||(j.is_number_unsigned()&&j.get<uint64_t>()>uint64_t(INT64_MAX)))
                throw std::runtime_error("Invalid attribute");
            v.kind="number";v.number=j.get<int64_t>();
        }else{v.kind="number";v.number=type=="id"?Id(j):Number(j);}
    }
    out.push_back(std::move(v));
}
inline void EquipmentField(EquipmentValues& out,int64_t tab,int64_t row,const Json& raw,const char* key,const char* type,const std::string& prefix={}){
    if(raw.contains(key))EquipmentScalar(out,tab,row,prefix+key,raw.at(key),type);
}
inline void EquipmentList(EquipmentValues& out,int64_t tab,int64_t row,const Json& raw,const char* key,const std::string& prefix={},const std::string& type="id"){
    if(!raw.contains(key))return;
    const auto& j=raw.at(key);const auto name=prefix+key;
    if(j.is_null()){EquipmentScalar(out,tab,row,name,j,type);return;}
    if(!j.is_array()||j.size()>256)throw std::runtime_error("Invalid observation list");
    out.push_back({tab,row,-1,name,"array",{},{}});
    int64_t ordinal=0;for(const auto& value:j)EquipmentScalar(out,tab,row,name,value,type,ordinal++);
}
// Independent fields of the existing guild detail response. The guild ID
// qualifies the source rather than becoming a redundant value row.
using GuildFields=std::map<std::string,EquipmentValues>;
inline GuildFields ProjectGuild(const Json& raw,const std::string& guild){
    if(guild.empty()||!raw.is_object()||Text(raw.at("id"))!=guild)
        throw std::runtime_error("Guild observation mismatch");
    GuildFields out;
    const auto scalar=[&](const char* key,const char* type){
        if(!raw.contains(key))return;
        try{EquipmentValues values;EquipmentField(values,0,0,raw,key,type);out.emplace(key,std::move(values));}
        catch(const std::exception&){}
    };
    for(auto key:{"name","tag","motd"})scalar(key,"text");
    for(auto key:{"level","influence","aetherium","resonance","favor","member_count","member_capacity"})scalar(key,"number");
    // The unauthenticated detail endpoint supplies emblem layers and flags.
    // Preserve explicit null/empty/object evidence and ordered color/flag arrays.
    if(raw.contains("emblem"))try{
        EquipmentValues values;const auto& emblem=raw.at("emblem");
        if(emblem.is_null())EquipmentScalar(values,0,0,"emblem",emblem,"id");
        else{
            if(!emblem.is_object())throw std::runtime_error("Invalid guild emblem");
            values.push_back({0,0,-1,"emblem","object",{},{}});
            for(auto key:{"background","foreground"})if(emblem.contains(key)){
                const auto& layer=emblem.at(key);const auto prefix=std::string("emblem.")+key;
                if(layer.is_null())EquipmentScalar(values,0,0,prefix,layer,"id");
                else{
                    if(!layer.is_object())throw std::runtime_error("Invalid guild emblem layer");
                    values.push_back({0,0,-1,prefix,"object",{},{}});
                    EquipmentField(values,0,0,layer,"id","id",prefix+".");
                    EquipmentList(values,0,0,layer,"colors",prefix+".");
                }
            }
            if(emblem.contains("flags")){
                const auto& flags=emblem.at("flags");
                if(flags.is_null())EquipmentScalar(values,0,0,"emblem.flags",flags,"text");
                else{
                    if(!flags.is_array()||flags.size()>256)throw std::runtime_error("Invalid guild emblem flags");
                    values.push_back({0,0,-1,"emblem.flags","array",{},{}});
                    int64_t ordinal=0;
                    for(const auto& flag:flags)EquipmentScalar(values,0,0,"emblem.flags",flag,"text",ordinal++);
                }
            }
        }
        out.emplace("emblem",std::move(values));
    }catch(const std::exception&){}
    return out;
}
// Exact appearance/stat evidence shared by physical gear and storage slots.
inline void ItemAppearance(EquipmentValues& out,int64_t tab,int64_t row,const Json& item){
    EquipmentField(out,tab,row,item,"skin","id");
    EquipmentList(out,tab,row,item,"dyes");
    if(item.contains("stats")){
        const auto& stats=item.at("stats");
        if(stats.is_null())EquipmentScalar(out,tab,row,"stats",stats,"id");
        else{
            if(!stats.is_object())throw std::runtime_error("Invalid equipment stats");
            out.push_back({tab,row,-1,"stats","object",{},{}});
            EquipmentField(out,tab,row,stats,"id","id","stats.");
            if(stats.contains("attributes")){
                const auto& attrs=stats.at("attributes");
                if(attrs.is_null())EquipmentScalar(out,tab,row,"stats.attributes",attrs,"id");
                else{
                    if(!attrs.is_object()||attrs.size()>256)throw std::runtime_error("Invalid equipment attributes");
                    out.push_back({tab,row,-1,"stats.attributes","object",{},{}});
                    for(const auto& [key,value]:attrs.items()){
                        if(key.empty()||key.size()>900)throw std::runtime_error("Invalid attribute key");
                        EquipmentScalar(out,tab,row,"stats.attributes."+key,value,"signed");
                    }
                }
            }
        }
    }
}
// The structure is allowlisted, never a generic JSON flattening archive.
inline bool ObjectMarker(EquipmentValues& out,int64_t tab,int64_t row,const std::string& key,const Json& value){
    if(value.is_null()){EquipmentScalar(out,tab,row,key,value,"id");return false;}
    if(!value.is_object())throw std::runtime_error("Invalid observation object");
    out.push_back({tab,row,-1,key,"object",{},{}});
    return true;
}
inline bool ArrayMarker(EquipmentValues& out,int64_t tab,int64_t row,const std::string& key,const Json& value,size_t limit){
    if(value.is_null()){EquipmentScalar(out,tab,row,key,value,"id");return false;}
    if(!value.is_array()||value.size()>limit)throw std::runtime_error("Invalid observation array");
    out.push_back({tab,row,-1,key,"array",{},{}});
    return true;
}
inline EquipmentValues ProjectBuildTabs(const Json& raw){
    EquipmentValues out;
    if(!ArrayMarker(out,0,-1,"build_tabs",raw,256))return out;
    std::set<int64_t> seen;
    int64_t ordinal=0;
    for(const auto& tab:raw){
        if(!tab.is_object())throw std::runtime_error("Invalid build tab");
        const auto id=Id(tab.at("tab"));
        if(!id||!seen.insert(id).second)throw std::runtime_error("Invalid build tab identity");
        EquipmentScalar(out,id,-1,"source_ordinal",ordinal++,"number");
        EquipmentField(out,id,-1,tab,"is_active","boolean");
        if(!tab.contains("build"))continue;
        const auto& build=tab.at("build");
        if(!ObjectMarker(out,id,-1,"build",build))continue;
        for(auto key:{"name","profession"})EquipmentField(out,id,-1,build,key,"text");
        if(build.contains("specializations")){
            const auto& specs=build.at("specializations");
            if(ArrayMarker(out,id,-1,"specializations",specs,16)){
                int64_t row=0;
                for(const auto& spec:specs){
                    if(ObjectMarker(out,id,row,"specialization",spec)){
                        EquipmentField(out,id,row,spec,"id","id");
                        EquipmentList(out,id,row,spec,"traits");
                    }
                    ++row;
                }
            }
        }
        for(auto key:{"skills","aquatic_skills"})if(build.contains(key)){
            const auto& bar=build.at(key);
            if(ObjectMarker(out,id,-1,key,bar)){
                const auto prefix=std::string(key)+".";
                for(auto slot:{"heal","elite"})EquipmentField(out,id,-1,bar,slot,"id",prefix);
                EquipmentList(out,id,-1,bar,"utilities",prefix);
            }
        }
        if(build.contains("pets")){
            const auto& pets=build.at("pets");
            if(ObjectMarker(out,id,-1,"pets",pets))
                for(auto key:{"terrestrial","aquatic"})EquipmentList(out,id,-1,pets,key,"pets.");
        }
        for(auto key:{"legends","aquatic_legends"})EquipmentList(out,id,-1,build,key,{},"text");
        EquipmentList(out,id,-1,build,"weapons");
    }
    return out;
}
inline void ItemSourceFields(EquipmentValues& out,int64_t tab,int64_t row,const Json& item){
    for(auto key:{"id","tab"})EquipmentField(out,tab,row,item,key,"id");
    for(auto key:{"count","charges"})EquipmentField(out,tab,row,item,key,"number");
    for(auto key:{"slot","location","binding","bound_to"})EquipmentField(out,tab,row,item,key,"text");
    for(auto key:{"upgrades","infusions","tabs"})EquipmentList(out,tab,row,item,key);
    ItemAppearance(out,tab,row,item);
}
// Discovery-only bag evidence: same item codec, no derived sockets or stock.
// The bag index is the tab coordinate; the inventory ordinal is the row.
inline EquipmentValues ProjectDiscoveredBags(const Json& raw){
    EquipmentValues out;
    if(!ArrayMarker(out,0,-1,"bags",raw,256))return out;
    int64_t bagIndex=0;size_t total=0;
    for(const auto& bag:raw){
        const auto index=++bagIndex;
        if(!ObjectMarker(out,index,-1,"bag",bag))continue;
        if(!Id(bag.at("id")))throw std::runtime_error("Invalid bag identity");
        EquipmentField(out,index,-1,bag,"id","id");
        EquipmentField(out,index,-1,bag,"size","id");
        if(!bag.contains("inventory"))continue;
        const auto& inventory=bag.at("inventory");
        if(!ArrayMarker(out,index,-1,"inventory",inventory,4096))continue;
        if(inventory.size()>16384-total)throw std::runtime_error("Bag observation bound exceeded");
        total+=inventory.size();
        if(bag.contains("size")&&!bag.at("size").is_null()&&Id(bag.at("size"))!=static_cast<int64_t>(inventory.size()))
            throw std::runtime_error("Incomplete bag observation");
        int64_t row=0;
        for(const auto& item:inventory){
            if(ObjectMarker(out,index,row,"item",item)){
                if(!Id(item.at("id")))throw std::runtime_error("Invalid bag item identity");
                Number(item.at("count"));
                ItemSourceFields(out,index,row,item);
            }
            ++row;
        }
    }
    return out;
}
inline void EquipmentRows(EquipmentValues& out,int64_t tab,const Json& items){
    if(!items.is_array()||items.size()>4096)throw std::runtime_error("Invalid equipment rows");
    int64_t row=0;
    for(const auto& item:items){
        if(!item.is_object()||!Id(item.at("id")))throw std::runtime_error("Invalid equipment identity");
        ItemSourceFields(out,tab,row,item);
        ++row;
    }
}
inline void PvpSourceFields(EquipmentValues& out,int64_t tab,const Json& p){
    if(ObjectMarker(out,tab,-1,"equipment_pvp",p)){
        for(auto key:{"amulet","rune","relic"})EquipmentField(out,tab,-1,p,key,"id","equipment_pvp.");
        EquipmentList(out,tab,-1,p,"sigils","equipment_pvp.");
    }
}
inline EquipmentValues ProjectPvp(const Json& raw){
    EquipmentValues out;PvpSourceFields(out,0,raw);return out;
}
inline EquipmentValues ProjectEquipment(const Json& raw,bool tabs,bool partial=false){
    EquipmentValues out;
    if(!tabs){
        if(partial&&raw.is_null()){EquipmentScalar(out,0,-1,"equipment",raw,"id");return out;}
        EquipmentRows(out,0,raw);return out;
    }
    if(!ArrayMarker(out,0,-1,"equipment_tabs",raw,256)){
        if(!partial)throw std::runtime_error("Invalid complete equipment tabs");
        return out;
    }
    std::set<int64_t> seen;
    int64_t ordinal=0;
    for(const auto& tab:raw){
        const auto id=Id(tab.at("tab"));
        if(!id||!seen.insert(id).second)throw std::runtime_error("Invalid equipment tab identity");
        EquipmentScalar(out,id,-1,"source_ordinal",ordinal++,"number");
        EquipmentField(out,id,-1,tab,"name","text");EquipmentField(out,id,-1,tab,"is_active","boolean");
        if(tab.contains("equipment")&&ArrayMarker(out,id,-1,"equipment",tab.at("equipment"),4096))
            EquipmentRows(out,id,tab.at("equipment"));
        else if(!partial)throw std::runtime_error("Missing complete equipment tab body");
        if(tab.contains("equipment_pvp"))PvpSourceFields(out,id,tab.at("equipment_pvp"));
    }
    return out;
}
}
