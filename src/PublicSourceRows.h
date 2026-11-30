#pragma once
#include <nlohmann/json.hpp>
#include <map>
#include <set>
#include <vector>
#include <string>
#include <string_view>
#include <stdexcept>
#include <type_traits>
namespace AlterEgo::PublicSource {
using Json=nlohmann::json;
// A bulk definition response may carry independently qualified records even
// when the server reports partial content. Index responses must be complete.
inline constexpr bool ResponseStatus(int status,bool definitionBatch){
    return status==200||(definitionBatch&&status==206);
}
inline bool ResponseStatusForRequest(int status,std::string_view path){
    const bool batch=path.find("?ids=")!=std::string_view::npos||path.find("&ids=")!=std::string_view::npos;
    return ResponseStatus(status,batch);
}
struct Normalized {Json rows=Json::array();bool complete=false;std::vector<std::string> issues;};
// Compare full source objects before any lossy projection. A conflict
// contributes no record; independent records remain usable.
template<class Id,class Identify,class Project>
Normalized Normalize(const std::string& dataset,const std::set<Id>* expected,const Json& rows,Identify identify,Project project){
    if(!rows.is_array()||rows.size()>250000)throw std::runtime_error("Invalid catalog response envelope");
    Normalized out;std::map<Id,const Json*> unique;std::set<Id> conflicts;
    auto issue=[&](const std::string& id,const std::string& why){if(out.issues.size()<32)out.issues.push_back(dataset+" ID "+id+": "+why);};
    auto label=[](const Id& id){if constexpr(std::is_same_v<Id,std::string>)return id;else return std::to_string(id);};
    bool invalid=false;
    for(const auto& row:rows){
        Id id;
        try{id=identify(row.at("id"));}catch(const std::exception& e){invalid=true;issue("unknown",e.what());continue;}
        if(expected&&!expected->count(id)){invalid=true;issue(label(id),"Unexpected identity");continue;}
        auto [it,inserted]=unique.emplace(id,&row);
        if(!inserted&&*it->second!=row){conflicts.insert(id);invalid=true;issue(label(id),"Conflicting duplicate definitions");}
    }
    for(const auto& [id,row]:unique){
        if(conflicts.count(id))continue;
        try{out.rows.push_back(project(*row));}catch(const std::exception& e){invalid=true;issue(label(id),e.what());}
    }
    out.complete=!invalid&&(!expected||out.rows.size()==expected->size())&&!out.rows.empty();
    if(expected&&out.rows.size()!=expected->size())issue("*","Incomplete definition coverage");
    return out;
}
}
