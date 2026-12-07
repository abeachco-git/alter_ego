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
const std::map<std::string,Fields>& Schema();
inline bool IsGroup(const std::string& name){return Schema().count(name)!=0;}
void Create(Database::Connection& db,int version);
class Connection final:public Database::Connection{
public:
    Connection(const std::string& path,OpenMode mode):Database::Connection(path,mode,
        ExpectedSchema{Storage::Rev1::SettingsApplicationId,Storage::Rev1::SchemaVersion},JournalMode::Wal){
        if(Scalar("PRAGMA application_id")==0)
            Database::Migrate(*this,Storage::Rev1::SettingsApplicationId,Storage::Rev1::SchemaVersion,Create);
    }
};
Database::ConnectionOwner<Connection>& Owner();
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
std::optional<Json> Read(Database::Connection& db,const std::string& group);
void Put(Database::Connection& db,const std::string& group,const std::optional<Json>& doc);
inline std::optional<Json> Load(const std::string& root,const std::string& group){
    if(root.empty())throw std::runtime_error("Missing settings root");
    const auto path=Storage::Paths(root).Settings();
    // A dangling link or an orphaned recovery sidecar is not a verified
    // absent preference database. Never authorize first-install defaults
    // from either case; the classified connection also rejects them.
    const auto status=std::filesystem::symlink_status(path);
    if(!std::filesystem::exists(status)){
        for(const auto* suffix:{"-wal","-shm","-journal"}){
            auto sidecar=path;sidecar+=suffix;
            if(std::filesystem::exists(std::filesystem::symlink_status(sidecar)))
                throw std::runtime_error("Settings recovery sidecar retained");
        }
        return std::nullopt;
    }
    if(!std::filesystem::is_regular_file(status))throw std::runtime_error("Settings database is not a regular file");
    return Owner().Call(path,Database::Connection::OpenMode::Existing,[&](Database::Connection& db){
        Database::Transaction tx(db,Database::Transaction::Mode::Read);auto result=Read(db,group);tx.Commit();return result;
    });
}
// A verified absent document permits ordinary default persistence; a failed
// read or partial application does not. Retrying a full restore requalifies.
enum class RestoreState { Unavailable, Absent, Restored, Partial };
inline bool Qualified(RestoreState state) noexcept {
    return state==RestoreState::Absent||state==RestoreState::Restored;
}
template<class Apply> RestoreState RestoreLoaded(const std::optional<Json>& doc,Apply apply) noexcept {
    if(!doc)return RestoreState::Absent;
    try{apply(*doc);return RestoreState::Restored;}
    catch(...){return RestoreState::Partial;}
}
template<class ReadDocument,class Apply> RestoreState RestoreDocument(ReadDocument read,Apply apply) noexcept {
    try{return RestoreLoaded(read(),std::move(apply));}
    catch(...){return RestoreState::Unavailable;}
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
inline bool SaveRestored(const std::string& root,const std::string& group,Json doc,RestoreState state){
    if(!Qualified(state))return false;
    Save(root,group,std::move(doc));return true;
}
// Update only the two independently qualified shortcut preferences. The
// transaction reads the latest typed document and preserves every other key.
inline bool SaveShortcutPreferences(const std::string& root,bool main,bool inventory){
    if(root.empty())return false;
    const auto path=Storage::Paths(root).Settings();
    std::filesystem::create_directories(path.parent_path());
    return Owner().Call(path,Database::Connection::OpenMode::Create,[&](Database::Connection& db){
        Database::Transaction tx(db);
        auto doc=Read(db,"settings.json").value_or(Json::object());
        doc["show_qa_icon"]=main;doc["show_inventory_qa_icon"]=inventory;
        Put(db,"settings.json",doc);tx.Commit();return true;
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
