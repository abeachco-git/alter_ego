#pragma once
// Allowlisted typed public source fields; JSON is only a boundary codec.
#include "ReferenceExtras.h"
#include <array>
#include <map>
#include <optional>
#include <algorithm>
namespace AlterEgo::AdditionalCatalog {
using Json=nlohmann::json;
inline constexpr std::array<const char*,16> Datasets{{"mount_types","mount_skins","gliders","minis","outfits","titles","novelties","jadebots","skiffs","finishers","mailcarriers","emotes","home_nodes","home_cats","homestead_glyphs","dailycrafting"}};
inline bool Supported(const std::string& d){return std::find(Datasets.begin(),Datasets.end(),d)!=Datasets.end();}
enum class Shape {Number,Text,Numbers,Texts,Skills,Dyes};
using Rules=std::map<std::string,Shape>;
inline const Rules& Fields(const std::string& d){
    static const Rules types{{"name",Shape::Text},{"default_skin",Shape::Number},{"skills",Shape::Skills},{"skins",Shape::Numbers}};
    static const Rules skins{{"name",Shape::Text},{"mount",Shape::Text},{"icon",Shape::Text},{"dye_slots",Shape::Dyes}};
    static const Rules gliders{{"name",Shape::Text},{"description",Shape::Text},{"icon",Shape::Text},{"order",Shape::Number},{"unlock_items",Shape::Numbers},{"default_dyes",Shape::Numbers}};
    static const Rules minis{{"name",Shape::Text},{"icon",Shape::Text},{"order",Shape::Number},{"item_id",Shape::Number}};
    static const Rules outfits{{"name",Shape::Text},{"icon",Shape::Text},{"unlock_items",Shape::Numbers}};
    static const Rules titles{{"name",Shape::Text},{"achievement",Shape::Number},{"achievements",Shape::Numbers}};
    static const Rules novelties{{"name",Shape::Text},{"description",Shape::Text},{"icon",Shape::Text},{"slot",Shape::Text},{"unlock_item",Shape::Numbers}};
    static const Rules jadebots{{"name",Shape::Text},{"description",Shape::Text},{"unlock_item",Shape::Number}};
    static const Rules skiffs{{"name",Shape::Text},{"icon",Shape::Text},{"dye_slots",Shape::Dyes}};
    static const Rules finishers{{"name",Shape::Text},{"icon",Shape::Text},{"order",Shape::Number},{"unlock_details",Shape::Text},{"unlock_items",Shape::Numbers}};
    static const Rules mailcarriers{{"name",Shape::Text},{"icon",Shape::Text},{"order",Shape::Number},{"flags",Shape::Texts},{"unlock_items",Shape::Numbers}};
    static const Rules emotes{{"commands",Shape::Texts},{"unlock_items",Shape::Numbers}};
    static const Rules homeNodes{};
    static const Rules homeCats{{"hint",Shape::Text}};
    static const Rules homesteadGlyphs{{"item_id",Shape::Number},{"slot",Shape::Text}};
    static const Rules dailyCrafting{};
    if(d=="home_nodes")return homeNodes;
    if(d=="home_cats")return homeCats;
    if(d=="homestead_glyphs")return homesteadGlyphs;
    if(d=="dailycrafting")return dailyCrafting;
    if(d=="skiffs")return skiffs;
    if(d=="finishers")return finishers;
    if(d=="mailcarriers")return mailcarriers;
    if(d=="emotes")return emotes;
    if(d=="outfits")return outfits;
    if(d=="titles")return titles;
    if(d=="novelties")return novelties;
    if(d=="jadebots")return jadebots;
    if(d=="mount_types")return types;
    if(d=="mount_skins")return skins;
    if(d=="gliders")return gliders;
    if(d=="minis")return minis;
    throw std::runtime_error("Unknown additional public catalog");
}
inline std::string Text(const Json& v){
    if(!v.is_string()||v.get_ref<const std::string&>().size()>8192||v.get_ref<const std::string&>().find('\0')!=std::string::npos)throw std::runtime_error("Invalid catalog text");
    return v.get<std::string>();
}
inline uint32_t Number(const Json& v){return ReferenceExtras::Unsigned(v);}
inline bool StringIdentity(const std::string& d){return d=="mount_types"||d=="emotes"||d=="home_nodes"||d=="homestead_glyphs"||d=="dailycrafting";}
inline std::string Id(const std::string& d,const Json& v){
    (void)Fields(d);
    if(StringIdentity(d)){auto id=Text(v);if(id.empty()||id.size()>128)throw std::runtime_error("Invalid string catalog ID");return id;}
    auto n=Number(v);if(!n)throw std::runtime_error("Invalid catalog ID");return std::to_string(n);
}
inline Json SourceId(const std::string& d,const std::string& id){
    if(StringIdentity(d)){(void)Id(d,id);return id;}
    if(id.empty()||id.size()>10||id.front()=='0'||!std::all_of(id.begin(),id.end(),[](char c){return c>='0'&&c<='9';}))throw std::runtime_error("Invalid stored catalog ID");
    auto n=std::stoull(id);if(n>UINT32_MAX||!n)throw std::runtime_error("Invalid stored catalog ID");return static_cast<uint32_t>(n);
}
inline std::set<std::string> Index(const std::string& d,const Json& index){
    if(!index.is_array()||index.empty()||index.size()>250000)throw std::runtime_error("Invalid catalog index");
    std::set<std::string> out;for(const auto& v:index)if(!out.insert(Id(d,v)).second)throw std::runtime_error("Duplicate catalog ID");return out;
}
// List markers carry exact cardinality; pairs carry independent field masks.
struct Value{
    std::string field;int64_t ordinal;std::string kind;std::optional<int64_t> number;std::optional<std::string> text;int64_t mask=0;
    bool operator==(const Value& v)const{return field==v.field&&ordinal==v.ordinal&&kind==v.kind&&number==v.number&&text==v.text&&mask==v.mask;}
};
struct Definition{std::string id;std::vector<Value> values;};
inline Value Scalar(const std::string& field,int64_t ordinal,Shape shape,const Json& j){
    Value v{field,ordinal,"null",{},{},0};
    if(!j.is_null()){if(shape==Shape::Text){v.kind="text";v.text=Text(j);}else{v.kind="number";v.number=Number(j);}}return v;
}
inline Value Pair(const std::string& field,int64_t ordinal,Shape shape,const Json& j){
    if(j.is_null())return Scalar(field,ordinal,Shape::Number,j);
    if(!j.is_object())throw std::runtime_error("Invalid catalog member");
    const std::string n=shape==Shape::Skills?"id":"color_id",t=shape==Shape::Skills?"slot":"material";
    for(const auto& [key,value]:j.items())if(key!=n&&key!=t)throw std::runtime_error("Unknown catalog member field");
    Value v{field,ordinal,"pair",{},{},0};
    if(j.contains(n)){v.mask|=1;if(!j.at(n).is_null())v.number=Number(j.at(n));}
    if(j.contains(t)){v.mask|=2;if(!j.at(t).is_null())v.text=Text(j.at(t));}return v;
}
inline Definition Project(const std::string& d,const Json& row){
    const auto& rules=Fields(d);
    if(!row.is_object()||(rules.count("name")&&(!row.contains("name")||!row.at("name").is_string())))throw std::runtime_error("Invalid catalog definition");
    Definition out{Id(d,row.at("id")),{}};
    for(const auto& [field,j]:row.items()){
        if(field=="id")continue;
        auto rule=rules.find(field);
        if(rule==rules.end())throw std::runtime_error("Unknown catalog field");
        auto shape=rule->second;
        if(shape==Shape::Number||shape==Shape::Text||j.is_null()){out.values.push_back(Scalar(field,-1,shape,j));continue;}
        if(!j.is_array()||j.size()>4096)throw std::runtime_error("Invalid catalog list");
        out.values.push_back({field,-1,"array",static_cast<int64_t>(j.size()),{},0});
        int64_t ordinal=0;for(const auto& m:j){
            if(shape==Shape::Numbers||shape==Shape::Texts)out.values.push_back(Scalar(field,ordinal++,shape==Shape::Texts?Shape::Text:Shape::Number,m));
            else out.values.push_back(Pair(field,ordinal++,shape,m));
        }
    }return out;
}
inline std::vector<Definition> ProjectCatalog(const std::string& d,const Json& index,const Json& rows){
    auto remaining=Index(d,index);if(!rows.is_array()||rows.size()!=remaining.size())throw std::runtime_error("Incomplete catalog coverage");
    std::vector<Definition> out;out.reserve(rows.size());for(const auto& row:rows){auto def=Project(d,row);if(!remaining.erase(def.id))throw std::runtime_error("Unexpected catalog ID");out.push_back(std::move(def));}return out;
}
inline Json Decode(const std::string& d,const Definition& def){
    Json row={{"id",SourceId(d,def.id)}};const auto& rules=Fields(d);std::map<std::string,int64_t> counts;
    auto scalar=[](const Value& v)->Json{
        if(v.kind=="null"&&!v.number&&!v.text&&!v.mask)return nullptr;
        if(v.kind=="number"&&v.number&&!v.text&&!v.mask)return *v.number;
        if(v.kind=="text"&&!v.number&&v.text&&!v.mask)return *v.text;
        throw std::runtime_error("Invalid stored scalar");
    };
    for(const auto& v:def.values){
        auto rule=rules.find(v.field);if(rule==rules.end())throw std::runtime_error("Unknown stored field");
        if(v.ordinal==-1){
            if(row.contains(v.field))throw std::runtime_error("Duplicate stored field");
            if(v.kind=="array"){if(!v.number||*v.number<0||*v.number>4096||v.text||v.mask)throw std::runtime_error("Invalid stored list marker");row[v.field]=Json::array();counts[v.field]=*v.number;}
            else row[v.field]=scalar(v);
        }else{
            if(!counts.count(v.field)||v.ordinal!=static_cast<int64_t>(row.at(v.field).size())||v.ordinal>=counts.at(v.field))throw std::runtime_error("Invalid stored ordinal");
            if(v.kind=="pair"){
                if((rule->second!=Shape::Skills&&rule->second!=Shape::Dyes)||v.mask<0||v.mask>3||(!(v.mask&1)&&v.number)||(!(v.mask&2)&&v.text))throw std::runtime_error("Invalid stored pair");
                Json m=Json::object();
                if(v.mask&1)m[rule->second==Shape::Skills?"id":"color_id"]=v.number?Json(*v.number):Json(nullptr);
                if(v.mask&2)m[rule->second==Shape::Skills?"slot":"material"]=v.text?Json(*v.text):Json(nullptr);
                row[v.field].push_back(std::move(m));
            }else row[v.field].push_back(scalar(v));
        }
    }
    for(const auto& [field,count]:counts)if(static_cast<int64_t>(row.at(field).size())!=count)throw std::runtime_error("Incomplete stored list");
    if(Project(d,row).values!=def.values)throw std::runtime_error("Noncanonical stored definition");
    return row;
}
}
